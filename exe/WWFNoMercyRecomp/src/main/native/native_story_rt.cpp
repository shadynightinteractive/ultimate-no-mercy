// native_story_rt.cpp -- native Custom Story pack runner, overlay installer, save swapper, and match script engine
// migrated from mod/src/story.c.
//
// Overview:
//   - A story "pack" is a binary blob (header + node/part/scene/command tables + extension
//     tables) that replaces the game's championship story data for one belt.
//   - Install/stop: pack tables are copied over the game's story tables whenever the story
//     overlays are loaded, with the originals backed up on the host and restored on stop.
//   - Casting: story roles are filled from the pack, avoiding duplicates and removed wrestlers.
//   - Match scripts: per-node rules (time, health, outside, hold, finisher) that can end the
//     match, trigger a run-in or relax the rules.
//   - Story list queries for the menu (count, title, belt, error) and the save-record swap.
#include "native_story_rt.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_career_engine.h"
#include "nm_show_opening.h"
#include "nm_story_state.h"
#include "nm_views.h"
#include "native_roster.h"
#include "native_logic_rumble.h"
#include "native_tron.h"
#include "native_variants.h"

extern "C" {
void func_80117438(uint8_t* rdram, recomp_context* ctx);
void func_80118A20(uint8_t* rdram, recomp_context* ctx);
}

int arcade_stories_scan_native();
int arcade_stories_menu_native(int i, char* buf, int len);
int arcade_stories_error_native(int i, char* buf, int len);
int arcade_stories_pack_native(int i, uint8_t* rdram, uint32_t dst_addr, int maxlen);
bool arcade_stories_load_runtime_native(int i, nm::state::StoryRuntimeState& out);
bool arcade_stories_compile_json_native(const nlohmann::json& st,
                                        nm::state::StoryRuntimeState& out,
                                        std::vector<uint8_t>& out_pack,
                                        std::string& err);

namespace {

constexpr u32 PACK_MAGIC      = 0x4E4D5350u;
constexpr u32 SCRATCH_RESERVE = 0x1000u;  // 4 KB at end of rt_pack_addr for zero-overlay-overwrite scratch mirrors
constexpr int STORY_VARS      = 32;
constexpr u32 EXP_N           = 24u;
constexpr u32 G_NODES         = nm::addr::nodes;
constexpr u32 G_PARTS         = nm::addr::story_cast_parts;
constexpr u32 G_SCENES        = nm::addr::scene_cast_part_starts;
constexpr u32 G_STARTS        = nm::addr::story_championship_first_nodes;
constexpr u32 G_SCRIPTS       = nm::addr::scene_script_commands;
constexpr u32 SAVE_STORY      = static_cast<u32>(nm::field::SaveImage::story_in_progress);
constexpr u32 SAVE_STORY_N    = 0xC4u;
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);

enum { X_RECAST = 1, X_GROUPDEF, X_GROUPMEM, X_VARIANT, X_VOICE, X_SCENEOP, X_MSCRIPT, X_KINDS };
constexpr u8 x_size[X_KINDS] = { 0, 4, 4, 4, 8, 8, 8, 12 };
enum { MS_TIME = 1, MS_HEALTH, MS_OUTSIDE, MS_HOLD, MS_FINISHER };
enum { MA_END = 1, MA_RUNIN, MA_NODQ, MA_NOCOUNT };
constexpr u16 lost_by[8] = { 0, 0x0008, 0x0020, 0x0040, 0x0400, 0x0010, 0x0800, 0x1000 };
constexpr u8 taunt_at[5] = { 18, 19, 20, 21, 24 };
constexpr u16 taunt_entry[5] = { 227, 228, 229, 230, 235 };

// Typed reference to scene animation table entry k.
inline Ref<u32> scene_anim(u32 k) { return nm::ptr<u32>(nm::addr::scene_animation_values)[static_cast<s32>(k)]; }
// Typed view of wrestler slot s's record.
inline nm::view::WrestlerView wrestler_of(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }

struct StoryRtShare {
    // Shared RDRAM state with native_story.cpp & story.c:
    u32 pk_addr;
    u32 ph_addr;
    u32 pk_nodes_addr;
    u32 pk_parts_addr;
    u32 pk_scenes_addr;
    u32 pk_cmds_addr;
    u32 pk_branches_addr;
    u32 pk_conds_addr;
    u32 pk_sets_addr;
    u32 pk_vars_addr;
    u32 pk_roles_addr;
    u32 pk_xarena_addr;
    u32 pk_strings_addr;
    u32 pk_x_addr;
    u32 pk_xn_addr;
    u32 exp_id_addr;
    u32 st_vseed_addr;
    u32 st_armed_addr;
    u32 st_launch_vi_addr;
    u32 st_var_addr;
    u32 st_seed_addr;
    u32 dbg_story_cast_addr;
    u32 dbg_story_scene_addr;
    u32 st_how_addr;
    u32 dbg_story_installs_addr;
    u32 dbg_story_ninst_addr;
    u32 dbg_story_ms_addr;
    u32 scratch_wl_addr;  // 8 u32s in RDRAM for func_80118A20(w[4], l[4], ...)
    // Mod callbacks:
    u32 rt_pack_addr;
    u32 rt_pack_size;
    u32 builtin_packs_addr;
    u32 builtin_packs_n;
};

int g_rt_n = -1;
std::vector<std::string> g_rt_menu;
std::vector<u8> g_rt_belt;
char g_builtin_title_buf[64]{};
u32 g_part_ring = 0u;
u32 g_scene_ring = 0u;
u32 g_cmd_ring = 0u;
u32 g_str_ring = 0u;
bool g_rt_preloaded = false;
bool g_career_cutscene_mode = false;
bool g_stage_promo_mode = false;

StoryRtShare g_sh{};
bool g_sh_ready = false;
nm::RemovalLog g_log;

// True when `a` is a usable guest pointer (inside RDRAM).
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }
// Append text to the roster-removal log line.
inline void removal_s(const char* s) { g_log.s(s); }
// Append a wrestler's name (by id) to the roster-removal log line.
inline void removal_who(u32 id) { g_log.who(id); }
// Append a number to the roster-removal log line.
inline void removal_num(s32 v) { g_log.num(v); }
// Emit the pending roster-removal log line.
inline void removal_say() { g_log.say(); }

// Shared RDRAM state accessors:
inline Ref<u32> pk() { return nm::ref<u32>(g_sh.pk_addr); }
inline Ref<u32> ph() { return nm::ref<u32>(g_sh.ph_addr); }
inline Ref<u32> pk_nodes() { return nm::ref<u32>(g_sh.pk_nodes_addr); }
inline Ref<u32> pk_parts() { return nm::ref<u32>(g_sh.pk_parts_addr); }
inline Ref<u32> pk_scenes() { return nm::ref<u32>(g_sh.pk_scenes_addr); }
inline Ref<u32> pk_cmds() { return nm::ref<u32>(g_sh.pk_cmds_addr); }
inline Ref<u32> pk_branches() { return nm::ref<u32>(g_sh.pk_branches_addr); }
inline Ref<u32> pk_conds() { return nm::ref<u32>(g_sh.pk_conds_addr); }
inline Ref<u32> pk_sets() { return nm::ref<u32>(g_sh.pk_sets_addr); }
inline Ref<u32> pk_vars() { return nm::ref<u32>(g_sh.pk_vars_addr); }
inline Ref<u32> pk_roles() { return nm::ref<u32>(g_sh.pk_roles_addr); }
inline Ref<u32> pk_xarena() { return nm::ref<u32>(g_sh.pk_xarena_addr); }
inline Ref<u32> pk_strings() { return nm::ref<u32>(g_sh.pk_strings_addr); }
inline Ref<u32> pk_x(u32 k) { return nm::ref<u32>(g_sh.pk_x_addr + 4u * k); }
inline Ref<u32> pk_xn(u32 k) { return nm::ref<u32>(g_sh.pk_xn_addr + 4u * k); }
inline Ref<u32> st_vseed() { return nm::ref<u32>(g_sh.st_vseed_addr); }
inline Ref<s32> st_armed() { return nm::ref<s32>(g_sh.st_armed_addr); }
inline Ref<u32> st_launch_vi() { return nm::ref<u32>(g_sh.st_launch_vi_addr); }
inline Ref<s32> st_var(int i) { return nm::ref<s32>(g_sh.st_var_addr + 4u * static_cast<u32>(i)); }
inline Ref<u32> st_seed() { return nm::ref<u32>(g_sh.st_seed_addr); }
inline Ref<u8>  st_how() { return nm::ref<u8>(g_sh.st_how_addr); }
inline Ref<u32> dbg_story_installs() { return nm::ref<u32>(g_sh.dbg_story_installs_addr); }
inline Ref<u32> dbg_story_ninst() { return nm::ref<u32>(g_sh.dbg_story_ninst_addr); }
inline Ref<u32> dbg_story_ms() { return nm::ref<u32>(g_sh.dbg_story_ms_addr); }

// PackHeader layout (64 bytes, big-endian in RDRAM at `ph`):
// +0x00 u32 magic
// +0x04 u16 version, +0x06 u16 belt, +0x08 u16 start, +0x0A u16 n_nodes,
// +0x0C u16 n_parts, +0x0E u16 n_scenes, +0x10 u16 n_cmds, +0x12 u16 n_branches,
// +0x14 u16 n_conds, +0x16 u16 n_sets, +0x18 u16 n_strings, +0x1A u16 n_vars,
// +0x1C u16 chapters[14] (28 bytes), +0x38 u16 pad[3]
// PackHeader field accessors; h is the guest address of the header.
// Magic word identifying a story pack.
inline u32 ph_magic(u32 h)      { return nm::ref<u32>(h + 0x00u); }
// Pack format version.
inline u16 ph_version(u32 h)    { return nm::ref<u16>(h + 0x04u); }
// Championship (belt) the story is played on.
inline u16 ph_belt(u32 h)       { return nm::ref<u16>(h + 0x06u); }
// Number of story nodes.
inline u16 ph_n_nodes(u32 h)    { return nm::ref<u16>(h + 0x0Au); }
// Number of cast parts.
inline u16 ph_n_parts(u32 h)    { return nm::ref<u16>(h + 0x0Cu); }
// Number of scenes.
inline u16 ph_n_scenes(u32 h)   { return nm::ref<u16>(h + 0x0Eu); }
// Number of scene script commands.
inline u16 ph_n_cmds(u32 h)     { return nm::ref<u16>(h + 0x10u); }
// Number of branch records.
inline u16 ph_n_branches(u32 h) { return nm::ref<u16>(h + 0x12u); }
// Number of condition records.
inline u16 ph_n_conds(u32 h)    { return nm::ref<u16>(h + 0x14u); }
// Number of variable-set records.
inline u16 ph_n_sets(u32 h)     { return nm::ref<u16>(h + 0x16u); }
// Number of story variables with initial values.
inline u16 ph_n_vars(u32 h)     { return nm::ref<u16>(h + 0x1Au); }
// Address of the 28-byte chapter table inside the header.
inline u32 ph_chapters_addr(u32 h) { return h + 0x1Cu; }
// First pad word, reused as the number of per-node arena overrides.
inline u16 ph_pad0(u32 h)       { return nm::ref<u16>(h + 0x38u); }
// Second pad word, reused as the number of extension tables.
inline u16 ph_pad1(u32 h)       { return nm::ref<u16>(h + 0x3Au); }

// Local native backup buffers & match script state:
int sv_anim_ok = 0;
u32 sv_anim[5]{};
u8 sv_rec[SAVE_STORY_N]{};
u8 sv_tmp[SAVE_STORY_N]{};
u32 sv_rec_img = 0u;
int sv_swapped = 0;
int ms_live = 0;
u16 ms_move[nm::consts::Slots::kMaxWideSlots]{};
s8 ms_co_win = 0, ms_co_lose = 0;

// Number of wrestlers currently removed from the roster.
int call_roster_removed_n() {
    return native::roster_removed_n();
}

// Non-zero when wrestler `id` has been removed from the roster.
int call_roster_id_removed(u32 id) {
    return native::roster_id_removed(id);
}

// nth stand-in for a removed wrestler (0 when none).
u16 call_roster_stand_in(u32 id, int nth) {
    return native::roster_stand_in(id, nth);
}

// Offer a match decision to the Royal Rumble logic; -1 when it does not handle it.
s32 call_arcade_rr_co_call(u32 how, s32 forced) {
    return native::logic_rr_co_call(how, forced);
}

// 1 when two wrestler ids are both set and refer to the same person (costume variants included).
inline int same_man(u16 a, u16 b) { return (a && b && native::variant_same_man(a, b)) ? 1 : 0; }
// Wrestler id currently cast in story role k (unbounded via Career Engine v2).
inline u16 role_id(u32 k) {
    return native::career_role_get(k);
}
// Round an address up to a multiple of four.
inline u32 align4(u32 a) { return (a + 3u) & ~3u; }

// Story random number: advances the shared seed (LCG mixed with the VI counter) and returns
// its upper 24 bits.
u32 rng() {
    const u32 next = static_cast<u32>(st_seed()) * 1664525u + 1013904223u + static_cast<u32>(static_cast<s32>(nm::vi_count()));
    st_seed() = next;
    return next >> 8;
}

// Clear the shared table of exported ids.
void exp_clear() {
    if (!g_sh_ready || !is_mod_ptr(g_sh.exp_id_addr)) return;
    for (u32 k = 0; k < EXP_N; k++) nm::ref<u16>(g_sh.exp_id_addr + 2u * k) = 0u;
}

// Validate a pack at guest address p (magic, version 1) and record the address of each of its
// tables in the shared state: the fixed tables in order, then the tagged extension tables,
// then the string area. Returns 1 on success, 0 if the pack is not usable.
int pack_parse(u32 p) {
    if (!is_mod_ptr(p) || ph_magic(p) != PACK_MAGIC || ph_version(p) != 1u) return 0;
    u32 a = p + 64u;
    pk_nodes()    = a; a = align4(a + 18u * ph_n_nodes(p));
    pk_parts()    = a; a = align4(a + 12u * ph_n_parts(p));
    pk_scenes()   = a; a = align4(a + 6u  * ph_n_scenes(p));
    pk_cmds()     = a; a = align4(a + 4u  * ph_n_cmds(p));
    pk_branches() = a; a = align4(a + 20u * ph_n_branches(p));
    pk_conds()    = a; a = align4(a + 8u  * ph_n_conds(p));
    pk_sets()     = a; a = align4(a + 4u  * ph_n_sets(p));
    pk_vars()     = a; a = align4(a + 4u  * ph_n_vars(p));
    pk_roles()    = a; a += 16u;
    pk_xarena()   = a; a += 4u * ph_pad0(p);
    for (u32 k = 0; k < X_KINDS; k++) { pk_x(k) = 0u; pk_xn(k) = 0u; }
    const u16 nx = ph_pad1(p);
    for (u32 k = 0; k < nx; k++) {
        const u32 kind = nm::ref<u16>(a), n = nm::ref<u16>(a + 2u);
        if (kind == 0u || kind >= X_KINDS) return 0;
        pk_x(kind) = a + 4u;
        pk_xn(kind) = n;
        a += 4u + x_size[kind] * n;
    }
    pk_strings() = a;
    ph() = p;
    pk() = p;
    return 1;
}

// Copy n bytes within guest memory.
void copy_rdram(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) nm::ref<u8>(dst + i) = nm::ref<u8>(src + i); }
// Copy n bytes from guest memory to a host buffer.
void copy_to_host(u8* dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) dst[i] = nm::ref<u8>(src + i); }
// Copy n bytes from a host buffer into guest memory.
void copy_from_host(u32 dst, const u8* src, u32 n) { for (u32 i = 0; i < n; i++) nm::ref<u8>(dst + i) = src[i]; }

// Base address of the 4 KB scratch mirror window at the tail of rt_pack_addr.
inline u32 scratch_base() {
    return (g_sh_ready && is_mod_ptr(g_sh.rt_pack_addr) && g_sh.rt_pack_size >= SCRATCH_RESERVE)
        ? (g_sh.rt_pack_addr + g_sh.rt_pack_size - SCRATCH_RESERVE)
        : 0u;
}

// Populates the pure C++ StoryRuntimeState from a binary pack in RDRAM (used for built-in packs).
void populate_rt_from_pack(u32 p) {
    auto& rt = nm::state::story_rt();
    rt.clear();
    rt.active = true;
    rt.belt = ph_belt(p);
    rt.start_node = nm::ref<u16>(p + 0x08u);
    const u16 nn = ph_n_nodes(p), np = ph_n_parts(p), ns = ph_n_scenes(p), nc = ph_n_cmds(p);
    const u16 nstr = nm::ref<u16>(p + 0x18u), nxa = ph_pad0(p), nv = ph_n_vars(p);
    rt.nodes.resize(nn);
    for (u32 i = 0; i < nn; i++) copy_to_host(rt.nodes[i].bytes, pk_nodes() + 18u * i, 18u);
    rt.parts_orig.resize(np);
    for (u32 i = 0; i < np; i++) copy_to_host(rt.parts_orig[i].bytes, pk_parts() + 12u * i, 12u);
    rt.parts_live = rt.parts_orig;
    rt.scenes.resize(ns);
    for (u32 i = 0; i < ns; i++) copy_to_host(rt.scenes[i].bytes, pk_scenes() + 6u * i, 6u);
    rt.cmds.resize(nc);
    for (u32 i = 0; i < nc; i++) copy_to_host(rt.cmds[i].bytes, pk_cmds() + 4u * i, 4u);
    const u32 ch_addr = ph_chapters_addr(p);
    for (u32 k = 2u; k < 13u; k++) {
        const u16 cf = nm::ref<u16>(ch_addr + 2u * k);
        if (cf >= 1u && cf <= nn) rt.chapter_first_nodes.push_back(cf);
    }
    const u32 ps = pk_strings();
    rt.strings.resize(nstr);
    for (u32 i = 0; i < nstr; i++) {
        const u32 sa = ps + 2u * nstr + static_cast<u16>(nm::ref<u16>(ps + 2u * i));
        std::string s;
        for (u32 k = 0; k < 760u; k++) {
            const u8 c = nm::ref<u8>(sa + k);
            if (!c) break;
            s.push_back(static_cast<char>(c));
        }
        rt.strings[i] = std::move(s);
    }
    rt.xarena.reserve(nxa);
    for (u32 k = 0; k < nxa; k++) {
        rt.xarena.push_back({ nm::ref<u16>(pk_xarena() + 4u * k), nm::ref<u16>(pk_xarena() + 4u * k + 2u) });
    }
    rt.vars.resize(nv);
    for (u32 k = 0; k < nv; k++) rt.vars[k] = static_cast<s32>(nm::ref<s32>(pk_vars() + 4u * k));
}

// 1 when the first story overlay is loaded (checks two instruction words of a known function).
int ovl_a_here() {
    return (static_cast<u32>(nm::ref<u32>(nm::addr::fn_ui_text_bank_string)) == 0x27BDFFE8u &&
            static_cast<u32>(nm::ref<u32>(nm::addr::fn_ui_text_bank_string + 4u)) == 0xAFB00010u) ? 1 : 0;
}
// 1 when the scene-script overlay is loaded (same kind of signature check).
int ovl_b_here() {
    return (static_cast<u32>(nm::ref<u32>(nm::addr::fn_run_scene_commands)) == 0x27BDFFC8u &&
            static_cast<u32>(nm::ref<u32>(nm::addr::fn_run_scene_commands + 4u)) == 0xAFBE0030u) ? 1 : 0;
}

inline u16 be16(const u8* b) { return static_cast<u16>((static_cast<u16>(b[0]) << 8) | b[1]); }
inline void put_be16(u8* b, u16 v) { b[0] = static_cast<u8>(v >> 8); b[1] = static_cast<u8>(v & 0xFFu); }

// Cast the open slots of the current story node's match directly inside StoryRuntimeState::parts_live
// without ever overwriting stock RDRAM overlay memory.
void resolve_slots() {
    auto& rt = nm::state::story_rt();
    if (!rt.active) return;
    const u32 n = nm::story_node();
    if (n < 1u || n > rt.nodes.size()) return;
    const u8* node = rt.nodes[n - 1u].bytes;
    const u32 first = be16(node + 6u);
    const u32 count = nm::ptr<u8>(nm::addr::story_match_kind_man_counts)[static_cast<s32>(node[0xDu])];
    const auto mex_it = rt.match_ext.find(static_cast<u16>(n));
    const u32 eff_count = (mex_it != rt.match_ext.end() && mex_it->second.extra_slots.size() > count)
        ? static_cast<u32>(std::min<size_t>(mex_it->second.extra_slots.size(), nm::consts::Slots::kMaxWideSlots))
        : std::min<u32>(count, static_cast<u32>(nm::consts::Slots::kMaxWideSlots));
    if (eff_count == 0u) return;
    u16 used[nm::consts::Slots::kMaxWideSlots]{};
    u32 nu = 0u;
    const u32 belt = nm::story_championship();
    const u32 np = static_cast<u32>(rt.parts_orig.size());
    // Restore original candidate lists for this node's parts before resolving.
    for (u32 i = 0; i < eff_count && first + i <= np; i++) {
        rt.parts_live[first + i - 1u] = rt.parts_orig[first + i - 1u];
    }
    // Collect the wrestlers already committed through fixed role references.
    for (u32 i = 0; i < eff_count && first + i <= np; i++) {
        const u16 c0 = be16(rt.parts_orig[first + i - 1u].bytes);
        if ((c0 & 0x8F00u) == 0x8000u && role_id(c0 & 0xFFu) && nu < nm::consts::Slots::kMaxWideSlots) used[nu++] = role_id(c0 & 0xFFu);
    }
    // Pick one candidate for every open part and collapse parts_live to that single choice.
    for (u32 i = 0; i < eff_count && first + i <= np; i++) {
        const u8* src = rt.parts_orig[first + i - 1u].bytes;
        u8* dst = rt.parts_live[first + i - 1u].bytes;
        if (be16(src) & 0x8000u) continue;
        u16 pick = 0u;
        for (u32 k = 0; k < 5u; k++) {
            const u16 raw = be16(src + 2u * k);
            const u16 id = raw & 0x0FFFu;
            if (!id) continue;
            int out = same_man(id, role_id(0u)) || (belt < 7u && same_man(id, role_id(2u))) ||
                      (belt == 1u && (same_man(id, role_id(1u)) || same_man(id, role_id(3u))));
            for (u32 u = 0; u < nu && !out; u++) out = same_man(id, used[u]);
            if (!out) { pick = raw; break; }
        }
        if (!pick) continue;
        put_be16(dst, pick);
        for (u32 k = 1u; k < 5u; k++) put_be16(dst + 2u * k, 0u);
        if (nu < nm::consts::Slots::kMaxWideSlots) used[nu++] = pick & 0x0FFFu;
    }
}

// Pure C++ Story Runtime install: NEVER overwrites stock RDRAM story tables (G_NODES/G_PARTS/
// G_SCENES/G_STARTS/G_SCRIPTS). Resolves live cast slots and redirects the 5 taunt scene animations.
void story_install_impl() {
    if (!g_sh_ready || !nm::state::story_rt().active) return;
    if (ovl_a_here()) {
        resolve_slots();
        dbg_story_installs() |= 1u;
        dbg_story_ninst() += 1u;
    }
    if (ovl_b_here()) {
        if (!sv_anim_ok) {
            for (u32 k = 0; k < 5u; k++) sv_anim[k] = scene_anim(taunt_at[k]);
            sv_anim_ok = 1;
        }
        for (u32 k = 0; k < 5u; k++) scene_anim(taunt_at[k]) = static_cast<u32>(taunt_entry[k]) << 16;
        dbg_story_installs() |= 2u;
        dbg_story_ninst() += 0x10000u;
    }
}

// Arena override for the current story node, or -1 if the story defines none for it.
int story_xarena_impl() {
    const auto& rt = nm::state::story_rt();
    if (!rt.active) return -1;
    const u16 cur_node = nm::story_node();
    for (const auto& xa : rt.xarena) {
        if (xa.first == cur_node) return static_cast<int>(xa.second);
    }
    return -1;
}

// Guest pointer to the loaded save image, or 0 if there is none.
u32 save_image() {
    const u32 img = static_cast<u32>(static_cast<s32>(nm::flash_save_image()));
    return is_mod_ptr(img) ? img : 0u;
}

// Set the game's own story save record aside on the host and blank it in the save image.
void rec_keep() {
    const u32 img = save_image();
    sv_rec_img = img;
    if (!img) return;
    const u32 story_rec = nm::view::SaveImageView(img).field_ptr<u8>(nm::field::SaveImage::story_in_progress).a;
    copy_to_host(sv_rec, story_rec, SAVE_STORY_N);
    nm::ref<u16>(story_rec) = 0u;
}

// Put the set-aside story record back, if the same save image is still loaded.
void rec_back() {
    if (sv_rec_img && save_image() == sv_rec_img) copy_from_host(sv_rec_img + SAVE_STORY, sv_rec, SAVE_STORY_N);
    sv_rec_img = 0u;
}

// Around a save write: before = 1 swaps the real story record back into the image so the
// custom story's progress is not saved; before = 0 restores the working copy afterwards.
void story_save_swap_impl(int before) {
    if (!g_sh_ready) return;
    const u32 img = save_image();
    if (before) {
        sv_swapped = 0;
        if (static_cast<u32>(pk()) == 0u || !sv_rec_img || img != sv_rec_img) return;
        copy_to_host(sv_tmp, img + SAVE_STORY, SAVE_STORY_N);
        copy_from_host(img + SAVE_STORY, sv_rec, SAVE_STORY_N);
        sv_swapped = 1;
    } else if (sv_swapped) {
        if (img) copy_from_host(img + SAVE_STORY, sv_tmp, SAVE_STORY_N);
        sv_swapped = 0;
    }
}

// Stop the running custom story: restore taunt animations and save record, and clear all runtime state.
void story_stop_impl() {
    if (!g_sh_ready) return;
    if (static_cast<u32>(pk()) != 0u || nm::state::story_rt().active) {
        if (sv_anim_ok && ovl_b_here()) {
            for (u32 k = 0; k < 5u; k++) scene_anim(taunt_at[k]) = sv_anim[k];
        }
        rec_back();
    }
    sv_anim_ok = 0;
    native::career_disarm_node_match();
    native::show_opening_clear();
    nm::state::story_rt().clear();
    g_rt_preloaded = false;
    g_career_cutscene_mode = false;
    st_armed() = 0;
    st_launch_vi() = 0u;
    pk() = 0u;
    ph() = 0u;
    exp_clear();
    native::tron_story_scene_reset();
    native::tron_story_direct(0);
}

// 1 when the pack's recast table has an entry for role r.
int role_listed(u32 r) {
    const u32 n = pk_xn(X_RECAST), base = pk_x(X_RECAST);
    for (u32 k = 0; k < n; k++) if (static_cast<u8>(nm::ref<u8>(base + 4u * k)) == r) return 1;
    return 0;
}

// 1 when wrestler `id` is already cast in another role that takes precedence over role r
// (every role except r itself and later roles that are still to be recast).
int role_taken(u16 id, u32 r) {
    const auto& rt = nm::state::story_rt();
    const u32 n_roles = rt.active ? static_cast<u32>(std::max<size_t>(8u, rt.roles.size())) : 8u;
    for (u32 k = 0; k < n_roles; k++) {
        if (k == r || (k > r && role_listed(k))) continue;
        if (same_man(role_id(k), id)) return 1;
    }
    return 0;
}

// Apply the recast table across all dynamic roles while preserving each candidate's explicit attire (QA-22).
void story_recast() {
    const u32 n = pk_xn(X_RECAST), base = pk_x(X_RECAST);
    const auto& rt = nm::state::story_rt();
    const u32 n_roles = rt.active ? static_cast<u32>(std::max<size_t>(8u, rt.roles.size())) : 8u;
    for (u32 r = 0; r < n_roles; r++) {
        u16 first_id = 0u, pick_id = 0u;
        u8 first_cos = 0u, pick_cos = 0u;
        for (u32 k = 0; k < n; k++) {
            const u32 e = base + 4u * k;
            if (static_cast<u8>(nm::ref<u8>(e)) != r) continue;
            const u8 cos_byte = static_cast<u8>(nm::ref<u8>(e + 1u));
            const u16 raw = nm::ref<u16>(e + 2u);
            const u16 id = static_cast<u16>(raw & 0x0FFFu);
            const u8 cos = static_cast<u8>((cos_byte ? cos_byte : ((raw >> 12) & 3u)) & 3u);
            if (!first_id) { first_id = id; first_cos = cos; }
            if (!pick_id && !role_taken(id, r)) { pick_id = id; pick_cos = cos; }
        }
        if (!first_id) continue;
        const u16 chosen_id  = pick_id ? pick_id  : first_id;
        const u8  chosen_cos = pick_id ? pick_cos : first_cos;
        native::career_role_set(r, chosen_id, chosen_cos);
    }
}

// Start-of-story setup: load the initial variables, cast the fixed roles from the pack,
// apply recasting, clear exports, pick the variant seed and publish the cast for debugging.
void story_begin() {
    const u16 nv = ph_n_vars(ph());
    const u32 pv = pk_vars();
    for (int i = 0; i < STORY_VARS; i++) {
        const s32 v = (i < nv) ? static_cast<s32>(nm::ref<s32>(pv + 4u * static_cast<u32>(i))) : 0;
        native::career_var_set(static_cast<u32>(i), v, g_sh.st_var_addr);
    }
    const u32 pr = pk_roles();
    const auto& rt_init = nm::state::story_rt();
    const size_t n_roles = rt_init.active ? std::max<size_t>(8u, rt_init.roles.size()) : 8u;
    for (size_t k = 0; k < n_roles; k++) {
        const u16 id = (rt_init.active && k < rt_init.roles.size())
            ? rt_init.roles[k]
            : (k < 8u ? nm::ref<u16>(pr + 2u * static_cast<u32>(k)) : 0u);
        if (!id) continue;
        const u8 cos = (rt_init.active && k < rt_init.role_costumes.size()) ? rt_init.role_costumes[k] : 0u;
        native::career_role_set(static_cast<u32>(k), id, cos);
    }
    story_recast();
    exp_clear();
    st_vseed() = rng();
    nm::ref<u32>(g_sh.dbg_story_cast_addr + 0u) = role_id(4u) | (static_cast<u32>(role_id(5u)) << 16);
    nm::ref<u32>(g_sh.dbg_story_cast_addr + 4u) = role_id(6u) | (static_cast<u32>(role_id(7u)) << 16);
}

// Replace removed roster members in the story's cast parts with stand-ins not already in the
// same part, logging the first substitution and the total count.
void rm_pack_parts() {
    auto& rt = nm::state::story_rt();
    if (call_roster_removed_n() <= 0 || !rt.active) return;
    int n = 0;
    for (size_t i = 0; i < rt.parts_orig.size(); i++) {
        u8* part = rt.parts_orig[i].bytes;
        for (u32 k = 0; k < 5u; k++) {
            const u16 v = be16(part + 2u * k), id = v & 0x0FFFu;
            if ((v & 0x8000u) || !id || !call_roster_id_removed(id)) continue;
            u16 s = 0u;
            for (int nth = 0; nth < 8 && !s; nth++) {
                const u16 c = call_roster_stand_in(id, nth);
                if (!c) break;
                int there = 0;
                for (u32 j = 0; j < 5u; j++) {
                    if (j != k) {
                        const u16 vj = be16(part + 2u * j);
                        if (!(vj & 0x8000u) && same_man(vj & 0x0FFFu, c)) there = 1;
                    }
                }
                if (!there) s = c;
            }
            if (!s) continue;
            put_be16(part + 2u * k, static_cast<u16>((v & 0xF000u) | s));
            if (!n) {
                removal_s("story of ours: "); removal_who(id); removal_s(" is removed: ");
                removal_who(s); removal_s(" stands in for him in its matches and scenes"); removal_say();
            }
            n++;
        }
    }
    rt.parts_live = rt.parts_orig;
    if (n) { removal_s("story of ours: "); removal_num(n); removal_s(" places of removed men given to stand-ins"); removal_say(); }
}

// Start a story from a pack at a guest address. Stops any running story, validates the pack,
// populates StoryRuntimeState (if not already loaded directly from arcade_stories), then casts
// and activates it with zero overlay overwrites and no 8 KB size limits. Returns 1 on success.
int story_start_impl(u32 pack) {
    if (!g_sh_ready) return 0;
    const bool keep_preloaded = g_rt_preloaded;
    if (!keep_preloaded) story_stop_impl();
    else {
        if (sv_anim_ok && ovl_b_here()) {
            for (u32 k = 0; k < 5u; k++) scene_anim(taunt_at[k]) = sv_anim[k];
        }
        sv_anim_ok = 0;
        rec_back();
        st_armed() = 0;
        st_launch_vi() = 0u;
        pk() = 0u; ph() = 0u;
        exp_clear();
        native::tron_story_scene_reset();
        native::tron_story_direct(0);
    }
    g_rt_preloaded = false;
    if (!pack_parse(pack)) { nm::state::story_rt().clear(); return 0; }
    if (!keep_preloaded) populate_rt_from_pack(pack);
    st_armed() = 1;
    st_launch_vi() = static_cast<u32>(static_cast<s32>(nm::vi_count())) | 1u;
    rec_keep();
    rm_pack_parts();
    story_begin();
    story_install_impl();
    return 1;
}

// Number of wrestler slots in the match (current count when between 5 and 32, else 4).
inline int nm_slots() {
    const s32 n = nm::six_current_count();
    return (n > nm::consts::Slots::kStockSlotCount && n <= nm::consts::Slots::kMaxWideSlots)
        ? n
        : nm::consts::Slots::kStockSlotCount;
}

// Translate the match result bits into a compact "how it ended" code (0 = none of the known ways).
u8 how_of(u32 w) {
    if (w & 0x1000u) return 8u;
    if (w & 0x4000u) return 1u;
    if (w & 0x2000u) return 2u;
    if (w & 0x20000u) return 3u;
    if (w & 0x80000u) return 4u;
    if (w & 0x10000u) return 5u;
    if (w & 0x40000u) return 6u;
    if (w & 0x2000000u) return 7u;
    if (w & 0x1000000u) return 9u;
    return 0u;
}

// Match slot (0..31) holding the wrestler cast in a story role, or -1 if not in the match.
int slot_of(u32 role) {
    const u16 id = role_id(role);
    if (!id) return -1;
    const int ns = nm_slots();
    for (int s = 0; s < ns && s < nm::consts::Slots::kMaxWideSlots; s++) {
        const s16 v = wrestler_of(s).superstar_s();
        if (v >= 0 && same_man(static_cast<u16>(v) & 0x0FFFu, id)) return s;
    }
    return -1;
}

// Per-frame match script engine. While a story match runs, records how it ended once a
// result is up; otherwise evaluates this node's script rules, each firing at most once.
void story_match_frame() {
    if (!g_sh_ready || static_cast<u32>(pk()) == 0u) { ms_live = 0; return; }
    if (static_cast<s32>(nm::front_end_mode()) != -2 || static_cast<u16>(nm::match_frames()) == 0xFFFFu) { ms_live = 0; return; }
    // First frame of a match: reset the script state.
    if (!ms_live) {
        ms_live = 1; dbg_story_ms() = 0u; st_how() = 0u; ms_co_win = ms_co_lose = 0;
        for (int s = 0; s < nm::consts::Slots::kMaxWideSlots; s++) ms_move[s] = 0u;
    }
    const u32 w = static_cast<u32>(static_cast<s32>(nm::match_result_bits()));
    if (static_cast<s16>(nm::result_up()) != 0 && (w & nm::consts::MatchResultBits::kArchiveRecords) != 0u) {
        st_how() = how_of(w);
        return;
    }
    // Detect finishers: a move id change while the slot's special flag is set.
    const int n = nm_slots();
    int fin[nm::consts::Slots::kMaxWideSlots]{};
    for (int s = 0; s < n && s < nm::consts::Slots::kMaxWideSlots; s++) {
        const auto wr = wrestler_of(s);
        const u16 m = static_cast<u16>(static_cast<s16>(wr.move()));
        fin[s] = (m != ms_move[s] && (static_cast<u16>(wr.flags_8c()) & 1u)) ? 1 : 0;
        ms_move[s] = m;
    }
    // Evaluate the rules of the current node (up to 16 are tracked by a fired-bits mask).
    const u32 node = nm::story_node();
    const u32 nm = pk_xn(X_MSCRIPT), base = pk_x(X_MSCRIPT);
    u32 kk = 0u;
    for (u32 k = 0; k < nm; k++) {
        const u32 r = base + 12u * k;
        if (static_cast<u16>(nm::ref<u16>(r)) != node) continue;
        const u32 bit = (kk < 16u) ? (1u << kk) : 0u;
        kk++;
        if (!bit || (static_cast<u32>(dbg_story_ms()) & bit)) continue;
        const u32 ck = nm::ref<u8>(r + 2u), cr = nm::ref<u8>(r + 3u), cv = nm::ref<u16>(r + 4u);
        const u32 ak = nm::ref<u8>(r + 6u), a1 = nm::ref<u8>(r + 7u), a2 = nm::ref<u8>(r + 8u), a3 = nm::ref<u8>(r + 9u);
        if (ak == MA_RUNIN) nm::ptr<u32>(nm::addr::run_in_conditions)[static_cast<s32>(a1 & 1u)] = 0x1FFu;
        const int s = (ck == MS_TIME) ? 0 : slot_of(cr);
        if (s < 0) continue;
        const auto wr = wrestler_of(s);
        int hit = 0;
        switch (ck) {
        case MS_TIME:     hit = (static_cast<s32>(nm::match_minutes()) * 60 + static_cast<s32>(nm::match_seconds()) >= static_cast<s32>(cv)) ? 1 : 0; break;
        case MS_HEALTH:   hit = (static_cast<s16>(wr.stamina()) * 100 < static_cast<s32>(cv) * 255) ? 1 : 0; break;
        case MS_OUTSIDE:  hit = (static_cast<u16>(wr.area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0u ? 1 : 0; break;
        case MS_HOLD:     hit = (static_cast<s32>(wr.state()) == 73) ? 1 : 0; break;
        case MS_FINISHER: hit = fin[s]; break;
        }
        if (!hit) continue;
        dbg_story_ms() |= bit;
        // Fire the rule's action: end the match, send a run-in, or drop the DQ / count-out rule.
        if (ak == MA_END) {
            const int ws = slot_of(a1);
            if (ws < 0) continue;
            const int ls = (a2 == 0xFFu) ? ((ws == 0 || ws == 2) ? 1 : 0) : slot_of(a2);
            if (ls < 0 || ls == ws || a3 < 1u || a3 > 7u) continue;
            const auto lwr = wrestler_of(ls);
            if (a3 == 4u) lwr.fouled_slot() = ws; else lwr.link_slot() = ws;
            lwr.match_flags() |= lost_by[a3];
            if (a3 == 5u) { ms_co_win = static_cast<s8>(ws + 1); ms_co_lose = static_cast<s8>(ls + 1); }
        } else if (ak == MA_RUNIN) {
            nm::ptr<u32>(nm::addr::run_in_conditions)[static_cast<s32>(a1 & 1u)] = 0x100u;
        } else if (ak == MA_NODQ) {
            nm::match_rules() &= static_cast<s32>(~0x2000u);
        } else if (ak == MA_NOCOUNT) {
            nm::count_out_kind() = 0;
        }
    }
}

// Per-frame story service: run the match script, turn the story TitanTron off away from the
// story card, and stop the story once the player is back on the title or championship page
// (with a grace period right after launch). `keep` suppresses the automatic stop.
void story_frame_impl(int keep) {
    story_match_frame();
    if (!g_career_cutscene_mode && static_cast<s16>(nm::menu_screen()) != 23) native::tron_story_direct(0);
    if (!g_sh_ready || static_cast<u32>(pk()) == 0u || static_cast<s32>(nm::front_end_mode()) != 0 || keep || g_career_cutscene_mode) return;
    const s32 scr = static_cast<s16>(nm::menu_screen());
    if (static_cast<u32>(st_launch_vi()) != 0u) {
        if (scr == 22 && static_cast<u32>(static_cast<s32>(nm::vi_count())) - static_cast<u32>(st_launch_vi()) < 300u) return;
        if (scr != 22 && scr != 0) { st_launch_vi() = 0u; return; }
    }
    if (scr == 0 || scr == 22) story_stop_impl();
}

// Write a QA snapshot at q: cast of roles 4-7, last scene, how the match ended, the first
// three variables, fired script bits and the DQ / count-out rule state.
void story_qa_impl(u32 q) {
    if (!g_sh_ready || static_cast<u32>(pk()) == 0u) return;
    nm::ref<u32>(q) = role_id(4u) | (static_cast<u32>(role_id(5u)) << 16);
    nm::ref<u32>(q + 4u) = role_id(6u) | (static_cast<u32>(role_id(7u)) << 16);
    nm::ref<u32>(q + 8u) = nm::ref<u32>(g_sh.dbg_story_scene_addr);
    nm::ref<u32>(q + 0xCu) = static_cast<u32>(static_cast<u8>(st_how())) |
                             ((static_cast<u32>(static_cast<s32>(st_var(0))) & 0xFFu) << 8) |
                             ((static_cast<u32>(static_cast<s32>(st_var(1))) & 0xFFFFu) << 16);
    nm::ref<u32>(q + 0x10u) = (static_cast<u32>(static_cast<s32>(st_var(2))) & 0xFFFFu) |
                              ((static_cast<u32>(dbg_story_ms()) & 0x3FFFu) << 16) |
                              ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & 0x2000u ? 1u : 0u) << 30) |
                              ((static_cast<s8>(nm::count_out_kind()) != 0 ? 1u : 0u) << 31);
}

// Match-decision hook. Team and Rumble logic get first refusal; a scripted count-out ending
// is then delivered through the game's match-end routine; otherwise the game's own decision runs.
s32 story_co_call_impl(u32 how, s32 a1) {
    if (native::teams_co_call_direct()) return 1;
    const s32 r = call_arcade_rr_co_call(how, a1);
    if (r >= 0) return r;
    if (ms_co_win && g_sh_ready && is_mod_ptr(g_sh.scratch_wl_addr)) {
        const auto wb = nm::ptr<s32>(g_sh.scratch_wl_addr);
        const auto lb = nm::ptr<s32>(g_sh.scratch_wl_addr + 16u);
        wb[0] = ms_co_win - 1;
        wb[1] = nm::consts::Slots::kNoSlot;
        wb[2] = nm::consts::Slots::kNoSlot;
        wb[3] = nm::consts::Slots::kNoSlot;
        lb[0] = ms_co_lose - 1;
        lb[1] = nm::consts::Slots::kNoSlot;
        lb[2] = nm::consts::Slots::kNoSlot;
        lb[3] = nm::consts::Slots::kNoSlot;
        ms_co_win = 0;
        const s32 co_end_how = 0x80000 | static_cast<s32>(nm::consts::MatchResultBits::kArchiveRecords);
        native::crowd_match_end(nm_arg<s32>(static_cast<s32>(wb.a)), nm_arg<s32>(static_cast<s32>(lb.a)), nm_arg<s32>(co_end_how), nm_arg<s32>(0));
        return 1;
    }
    return native::nm_match_decision(static_cast<s32>(how), a1);
}

// ---- Mod-callable exports ----

// Export: receive the 32-word table of shared state addresses and mark the runtime ready.
void story_rt_bind_impl(const u32* ptrs) {
    auto rd = [&](u32 idx) -> u32 { return ptrs[idx]; };
    g_sh.pk_addr                 = rd(0u);
    g_sh.ph_addr                 = rd(1u);
    g_sh.pk_nodes_addr           = rd(2u);
    g_sh.pk_parts_addr           = rd(3u);
    g_sh.pk_scenes_addr          = rd(4u);
    g_sh.pk_cmds_addr            = rd(5u);
    g_sh.pk_branches_addr        = rd(6u);
    g_sh.pk_conds_addr           = rd(7u);
    g_sh.pk_sets_addr            = rd(8u);
    g_sh.pk_vars_addr            = rd(9u);
    g_sh.pk_roles_addr           = rd(10u);
    g_sh.pk_xarena_addr          = rd(11u);
    g_sh.pk_strings_addr         = rd(12u);
    g_sh.pk_x_addr               = rd(13u);
    g_sh.pk_xn_addr              = rd(14u);
    g_sh.exp_id_addr             = rd(15u);
    g_sh.st_vseed_addr           = rd(16u);
    g_sh.st_armed_addr           = rd(17u);
    g_sh.st_launch_vi_addr       = rd(18u);
    g_sh.st_var_addr             = rd(19u);
    g_sh.st_seed_addr            = rd(20u);
    g_sh.dbg_story_cast_addr     = rd(21u);
    g_sh.dbg_story_scene_addr    = rd(22u);
    g_sh.st_how_addr             = rd(23u);
    g_sh.dbg_story_installs_addr = rd(24u);
    g_sh.dbg_story_ninst_addr    = rd(25u);
    g_sh.dbg_story_ms_addr       = rd(26u);
    g_sh.scratch_wl_addr         = rd(27u);
    g_sh.rt_pack_addr            = rd(28u);
    g_sh.rt_pack_size            = rd(29u);
    g_sh.builtin_packs_addr      = rd(30u);
    g_sh.builtin_packs_n         = rd(31u);
    g_sh_ready = true;
}

// Rescan the story folder on the host and cache every valid story's menu title and belt (unbounded).
void story_rescan_impl() {
    const int n = arcade_stories_scan_native();
    g_rt_menu.clear();
    g_rt_belt.clear();
    g_rt_menu.reserve(n > 0 ? static_cast<size_t>(n) : 0u);
    g_rt_belt.reserve(n > 0 ? static_cast<size_t>(n) : 0u);
    char buf[64]{};
    for (int i = 0; i < n; i++) {
        const int b = arcade_stories_menu_native(i, buf, static_cast<int>(sizeof(buf)));
        if (b < 0 || b > 7) continue;
        buf[sizeof(buf) - 1] = 0;
        g_rt_menu.emplace_back(buf);
        g_rt_belt.push_back(static_cast<u8>(b));
    }
    g_rt_n = static_cast<int>(g_rt_menu.size());
}

// 1 when at least one story was found on disk (scans on first use).
int rt_on_impl() {
    if (g_rt_n < 0) story_rescan_impl();
    return g_rt_n > 0 ? 1 : 0;
}

// Number of selectable stories: scanned stories if any, otherwise the built-in packs.
int story_count_impl() {
    if (rt_on_impl()) return g_rt_n;
    return g_sh_ready ? static_cast<int>(g_sh.builtin_packs_n) : 0;
}

// Menu title of story i (scanned title, or the built-in pack's guest string copied to a host
// buffer); "" when out of range.
const char* story_title_impl(int i) {
    if (rt_on_impl()) return (i >= 0 && i < g_rt_n) ? g_rt_menu[static_cast<size_t>(i)].c_str() : "";
    if (!g_sh_ready || i < 0 || static_cast<u32>(i) >= g_sh.builtin_packs_n) return "";
    const u32 str_addr = nm::ref<u32>(g_sh.builtin_packs_addr + 12u * static_cast<u32>(i) + 4u);
    if (!is_mod_ptr(str_addr)) return "";
    int k = 0;
    for (; k < static_cast<int>(sizeof(g_builtin_title_buf)) - 1; k++) {
        const u8 c = nm::ref<u8>(str_addr + static_cast<u32>(k));
        g_builtin_title_buf[k] = static_cast<char>(c);
        if (!c) break;
    }
    g_builtin_title_buf[k] = 0;
    return g_builtin_title_buf;
}

// Belt index of story i (7 marks a story that cannot be started); 0 when out of range.
int story_belt_impl(int i) {
    if (rt_on_impl()) return (i >= 0 && i < g_rt_n) ? static_cast<int>(g_rt_belt[static_cast<size_t>(i)]) : 0;
    if (!g_sh_ready || i < 0 || static_cast<u32>(i) >= g_sh.builtin_packs_n) return 0;
    return static_cast<int>(static_cast<u8>(nm::ref<u8>(g_sh.builtin_packs_addr + 12u * static_cast<u32>(i) + 8u)));
}

// Fill buf with the reason scanned story i cannot start. Returns 0 with an empty string when
// the story has no error.
int story_error_impl(int i, char* buf, int len) {
    if (len > 0) buf[0] = 0;
    if (!rt_on_impl() || i < 0 || i >= g_rt_n || g_rt_belt[static_cast<size_t>(i)] != 7) return 0;
    return arcade_stories_error_native(i, buf, len);
}

// Compile and start an in-memory Story JSON directly for Career Mode 3D cutscenes.
int story_start_json_impl(const nlohmann::json& st, std::string* err_out) {
    if (!g_sh_ready || !g_sh.rt_pack_addr || g_sh.rt_pack_size <= SCRATCH_RESERVE) {
        if (err_out) *err_out = "story runtime pack buffer not ready";
        return 0;
    }
    std::vector<uint8_t> pack_bytes;
    std::string err;
    nm::state::StoryRuntimeState compiled;
    if (!arcade_stories_compile_json_native(st, compiled, pack_bytes, err)) {
        if (err_out) *err_out = err;
        std::fprintf(stderr, "[career_cutscene] JSON compile failed: %s\n", err.c_str());
        return 0;
    }
    const size_t max_pack = static_cast<size_t>(g_sh.rt_pack_size - SCRATCH_RESERVE);
    if (pack_bytes.empty() || pack_bytes.size() > max_pack) {
        if (err_out) *err_out = "compiled story pack exceeds RDRAM buffer";
        std::fprintf(stderr, "[career_cutscene] pack size %zu exceeds cap %zu\n", pack_bytes.size(), max_pack);
        return 0;
    }
    // Keep story_id empty so Career Mode dynamic scenes never overwrite custom story autosaves.
    compiled.story_id.clear();
    nm::state::story_rt() = std::move(compiled);
    copy_from_host(g_sh.rt_pack_addr, pack_bytes.data(), static_cast<u32>(pack_bytes.size()));
    g_rt_preloaded = true;
    const int ok = story_start_impl(g_sh.rt_pack_addr);
    if (!ok) {
        nm::state::story_rt().clear();
        if (err_out) *err_out = "story_start_impl rejected compiled pack";
    }
    return ok;
}

// Start story i: populates the unbounded C++ StoryRuntimeState directly and loads the
// pack header/extensions into the shared pack buffer (leaving SCRATCH_RESERVE at the tail).
int story_start_builtin_impl(int i) {
    if (!g_sh_ready) return 0;
    if (rt_on_impl()) {
        if (i < 0 || i >= g_rt_n || !g_sh.rt_pack_addr || g_sh.rt_pack_size <= SCRATCH_RESERVE) return 0;
        const int max_pack = static_cast<int>(g_sh.rt_pack_size - SCRATCH_RESERVE);
        if (!arcade_stories_load_runtime_native(i, nm::state::story_rt())) return 0;
        if (arcade_stories_pack_native(i, lift_rdram, g_sh.rt_pack_addr, max_pack) <= 0) {
            nm::state::story_rt().clear();
            return 0;
        }
        g_rt_preloaded = true;
        return story_start_impl(g_sh.rt_pack_addr);
    }
    if (i < 0 || static_cast<u32>(i) >= g_sh.builtin_packs_n) return 0;
    const u32 data_addr = nm::ref<u32>(g_sh.builtin_packs_addr + 12u * static_cast<u32>(i));
    return data_addr ? story_start_impl(data_addr) : 0;
}

// Export wrapper: install the active pack into the loaded overlays.
void exp_story_install(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); story_install_impl(); }
// Export wrapper: returns the arena override for the current node.
void exp_story_xarena(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, story_xarena_impl()); }
// Export wrapper: save-record swap around a save write (arg0 = before).
void exp_story_save_swap(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); story_save_swap_impl(_arg<0, s32>(rdram, ctx)); }
// Export wrapper: stop the custom story.
void exp_story_stop(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); story_stop_impl(); }
// Export wrapper: start a story from the pack at arg0; returns 1 on success.
void exp_story_start(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); const s32 r = story_start_impl(_arg<0, u32>(rdram, ctx)); _return<s32>(ctx, r); }
// Export wrapper: per-frame story service (arg0 = keep).
void exp_story_frame(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); story_frame_impl(_arg<0, s32>(rdram, ctx)); }
// Export wrapper: write the QA snapshot at arg0.
void exp_story_qa(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); story_qa_impl(_arg<0, u32>(rdram, ctx)); }
// Export wrapper: match-decision hook; returns the decision result.
void exp_story_co_call(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); const s32 r = story_co_call_impl(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx)); _return<s32>(ctx, r); }

}  // namespace

namespace native {

// Install the active pack.
void story_install_direct(void) {
    story_install_impl();
}

// Stop the custom story.
void story_stop_direct(void) {
    story_stop_impl();
}

// 1 while a custom story pack is active.
int story_active_direct() {
    if (!g_sh_ready) return 0;
    return static_cast<u32>(pk()) != 0u ? 1 : 0;
}

// Rescan the stories on disk.
void story_rescan_direct() { story_rescan_impl(); }
// Number of selectable stories.
int story_count_direct() { return story_count_impl(); }
// Menu title of story i.
const char* story_title_direct(int i) { return story_title_impl(i); }
// Belt index of story i.
int story_belt_direct(int i) { return story_belt_impl(i); }
// Error text for story i; returns 0 when there is none.
int story_error_direct(int i, char* buf, int len) { return story_error_impl(i, buf, len); }
// Start story i; returns 1 on success.
int story_start_builtin_direct(int i) {
    return story_start_builtin_impl(i);
}
// Compile and start an in-memory Story JSON (Career Mode 3D cutscenes).
int story_start_json_direct(const nlohmann::json& st, std::string* err_out) {
    return story_start_json_impl(st, err_out);
}
void story_set_career_cutscene_mode(bool on) { g_career_cutscene_mode = on; if (!on) g_stage_promo_mode = false; }
bool story_in_career_cutscene_mode() { return g_career_cutscene_mode; }
void story_set_stage_promo_mode(bool on) { g_stage_promo_mode = on; }
bool story_stage_promo_mode() { return g_stage_promo_mode; }
// Per-frame story service.
void story_frame_direct(int keep) {
    story_frame_impl(keep);
}
// Arena override for the current story node, or -1.
int story_xarena_direct() { return story_xarena_impl(); }
// Write the QA snapshot at guest address q.
void story_qa_direct(uint32_t q) { story_qa_impl(q); }

// Save-record swap around a save write.
void story_save_swap(int before) { story_save_swap_impl(before); }

// Match-decision hook.
int32_t story_co_call(uint32_t how, int32_t a1) {
    return story_co_call_impl(how, a1);
}

uint32_t story_node_addr(uint32_t node_index) {
    const auto& rt = nm::state::story_rt();
    const u32 sb = scratch_base();
    if (rt.active && sb != 0u && node_index >= 1u && node_index <= rt.nodes.size()) {
        copy_from_host(sb + 0x000u, rt.nodes[node_index - 1u].bytes, 18u);
        return sb + 0x000u;
    }
    return G_NODES + 18u * node_index;
}

uint32_t story_part_addr(uint32_t part_index) {
    const auto& rt = nm::state::story_rt();
    const u32 sb = scratch_base();
    if (rt.active && sb != 0u && part_index >= 1u && part_index <= rt.parts_live.size()) {
        const u32 slot = (g_part_ring++) & 15u;
        const u32 dst = sb + 0x020u + slot * 16u;
        copy_from_host(dst, rt.parts_live[part_index - 1u].bytes, 12u);
        return dst;
    }
    return G_PARTS + 12u * part_index;
}

uint32_t story_scene_addr(uint32_t scene_index) {
    const auto& rt = nm::state::story_rt();
    const u32 sb = scratch_base();
    if (rt.active && sb != 0u && scene_index >= 1u && scene_index <= rt.scenes.size()) {
        const u32 slot = (g_scene_ring++) & 7u;
        const u32 dst = sb + 0x120u + slot * 8u;
        copy_from_host(dst, rt.scenes[scene_index - 1u].bytes, 6u);
        return dst;
    }
    return G_SCENES + 6u * scene_index;
}

uint32_t story_cmd_addr(uint32_t cmd_index) {
    const auto& rt = nm::state::story_rt();
    const u32 sb = scratch_base();
    if (rt.active && sb != 0u) {
        const u32 slot = (g_cmd_ring++) & 7u;
        const u32 dst = sb + 0x160u + slot * 8u;
        static const u8 kZeroCmd[4] = { 0, 0, 0, 0 };
        copy_from_host(dst, cmd_index < rt.cmds.size() ? rt.cmds[cmd_index].bytes : kZeroCmd, 4u);
        copy_from_host(dst + 4u, (cmd_index + 1u) < rt.cmds.size() ? rt.cmds[cmd_index + 1u].bytes : kZeroCmd, 4u);
        return dst;
    }
    return G_SCRIPTS + 4u * cmd_index;
}

uint32_t story_string_addr(uint32_t string_index) {
    const auto& rt = nm::state::story_rt();
    const u32 sb = scratch_base();
    if (rt.active && sb != 0u && string_index < rt.strings.size()) {
        const u32 slot = (g_str_ring++) & 3u;
        const u32 dst = sb + 0x1A0u + slot * 768u;
        const std::string& s = rt.strings[string_index];
        const u32 len = static_cast<u32>(s.size() < 767u ? s.size() : 767u);
        for (u32 k = 0; k < len; k++) nm::ref<u8>(dst + k) = static_cast<u8>(s[k]);
        nm::ref<u8>(dst + len) = 0u;
        return dst;
    }
    return 0u;
}

uint16_t story_first_node_for_belt(int32_t belt) {
    const auto& rt = nm::state::story_rt();
    if (rt.active && belt == static_cast<int32_t>(rt.belt)) {
        return rt.start_node;
    }
    return static_cast<u16>(nm::ref<u16>(G_STARTS + static_cast<u32>(belt) * 28u));
}

bool story_node_chapter_override(int32_t node, int32_t* out_val) {
    const auto& rt = nm::state::story_rt();
    if (!rt.active) return false;
    if (node <= 0 || static_cast<size_t>(node) > rt.nodes.size()) {
        if (out_val) *out_val = 0;
        return true;
    }
    int32_t ch = 0;
    for (size_t i = 0; i < rt.chapter_first_nodes.size(); i++) {
        if (static_cast<int32_t>(rt.chapter_first_nodes[i]) <= node) ch = static_cast<int32_t>(i);
        else break;
    }
    if (out_val) *out_val = static_cast<int32_t>(rt.belt) * 0x10 + ch;
    return true;
}

bool story_percent_seen_override(int32_t belt, int32_t* out_val) {
    const auto& rt = nm::state::story_rt();
    if (!rt.active || belt != static_cast<int32_t>(rt.belt)) return false;
    const size_t total = rt.nodes.size();
    if (total == 0) {
        if (out_val) *out_val = 0;
        return true;
    }
    size_t seen = 0;
    for (size_t id = 1; id <= total && id < 392u; id++) {
        if (native::save_story_node_seen(static_cast<s32>(id)) != 0) seen++;
    }
    if (out_val) *out_val = static_cast<int32_t>((seen * 100u) / total);
    return true;
}

void story_resolve_slots_rt() {
    resolve_slots();
}

void bind_story_rt_share(const unsigned int* ptrs) {
    story_rt_bind_impl(ptrs);
}

}  // namespace native

// Register the guest-callable exports of this file with the recompiled overlay runtime.
void arcade_story_rt_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_story_install", exp_story_install);
    recomp::overlays::register_base_export("recomp_arcade_story_xarena", exp_story_xarena);
    recomp::overlays::register_base_export("recomp_arcade_story_save_swap", exp_story_save_swap);
    recomp::overlays::register_base_export("recomp_arcade_story_stop", exp_story_stop);
    recomp::overlays::register_base_export("recomp_arcade_story_start", exp_story_start);
    recomp::overlays::register_base_export("recomp_arcade_story_frame", exp_story_frame);
    recomp::overlays::register_base_export("recomp_arcade_story_qa", exp_story_qa);
    recomp::overlays::register_base_export("recomp_arcade_story_co_call", exp_story_co_call);
}
