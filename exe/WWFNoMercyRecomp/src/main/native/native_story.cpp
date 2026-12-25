// native_story.cpp -- native Story Mode & custom match caption text lookup overrides
// migrated from mod/src/story.c, mod/src/lumberjack.c, and mod/src/teams.c:
//   story_card_text  (func_800DD740): match card, menu, Lumberjack/Survivor captions, custom story text
//   story_scene_text (func_8010CC38): Story Mode scene dialogue text with variant & voice token expansion
//
// Registered in tools/lift/native_overrides.json ("tier": "native").
// Groups: roster/variant/group helpers, story-pack string lookup and voice-token expansion, Lumberjack
// and Survivor caption overrides, the shared-address export, story state setup (roles, recasting, cast
// slots), the condition and set interpreters, Titantron and camera helpers, and the native::
// overrides.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_career_engine.h"
#include "nm_story_state.h"
#include "native_story_rt.h"
#include "native_story_scene_slots.h"
#include "native_tron.h"

namespace arcade_view {
bool arena_screen_bounds(float xyz[3], float* width);
}  // namespace arcade_view

extern "C" {
void func_800EDE48(uint8_t* rdram, recomp_context* ctx);
void func_8011723C(uint8_t* rdram, recomp_context* ctx);
void func_80117438(uint8_t* rdram, recomp_context* ctx);
void func_80118A20(uint8_t* rdram, recomp_context* ctx);
}

int arcade_removed_count_native();
uint16_t arcade_removed_get_native(int i);
void arcade_removal_text_native(const char* text);
int32_t arcade_family_of_native(uint32_t id);
int32_t arcade_family_size_native(int32_t f);
uint32_t arcade_family_variant_native(int32_t f, int32_t k);
uint32_t arcade_hidden_native(uint32_t id);
u16 native_bigshow_roster_stand_in(u32 id, s32 nth);
int arcade_announce_where_native(float xyz[3]);
int32_t arcade_choice_current_native(uint8_t venue_byte);
int32_t arcade_choice_picked_native();
int32_t arcade_choice_venue_native(int32_t a);
namespace native { void arena_choose_direct(int32_t a); }
bool arcade_arenas_no_stage();
bool arcade_arenas_entrance_start(float* x, float* z);
namespace rs {
bool entrance_stage(f32* x, f32* front);
bool walkable_x_span(f32 z, f32* out_min_x, f32* out_max_x);
f32 ground_here(f32 x, f32 z);
}  // namespace rs

namespace {

constexpr u32 RDRAM_MIN      = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX      = nm::consts::Memory::kReadableEnd;
constexpr u32 G_NODES        = nm::addr::nodes;
constexpr u32 G_PARTS        = nm::addr::story_cast_parts;
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
constexpr u32 STORY_TEXT0    = 0xE000u;
constexpr u32 STORY_LABEL_ID = 0xF1CBu;
constexpr u32 STORY_VARS     = 32u;
constexpr u8  VX_ESC         = 0x1Bu;
constexpr u16 BIG_SHOW       = 0x0201u;
constexpr u32 X_RECAST       = 1u;
constexpr u32 X_GROUPDEF     = 2u;
constexpr u32 X_GROUPMEM     = 3u;
constexpr u32 X_VARIANT      = 4u;
constexpr u32 X_VOICE        = 5u;
constexpr u32 X_SCENEOP      = 6u;
constexpr u32 SO_COND        = 1u;
constexpr u32 SO_SET         = 2u;
constexpr u32 SO_STORE       = 3u;
constexpr u32 SO_TRON        = 4u;
constexpr u32 SO_CAM         = 5u;
constexpr u32 SO_BIND        = 6u;
constexpr u32 SO_CAM_FOCUS   = 7u;
constexpr u32 C_VAR          = 1u;
constexpr u32 C_CHOICE       = 2u;
constexpr u32 C_CHANCE       = 3u;
constexpr u32 C_ROLE_IS      = 4u;
constexpr u32 C_GAME         = 5u;
constexpr u32 C_HOW          = 6u;
constexpr u32 C_ROLE_IN      = 7u;
constexpr u32 C_AND          = 0x10u;
constexpr u32 C_OR           = 0x11u;
constexpr u32 C_NOT          = 0x12u;
constexpr u32 OP_EQ          = 0u;
constexpr u32 OP_NE          = 1u;
constexpr u32 OP_LT          = 2u;
constexpr u32 OP_LE          = 3u;
constexpr u32 OP_GT          = 4u;
constexpr u32 OP_GE          = 5u;
constexpr u32 S_SET          = 1u;
constexpr u32 S_ADD          = 2u;
constexpr u32 S_ROLE_COPY    = 3u;
constexpr u32 S_ROLE_SET     = 4u;
// PackHeader field offsets (mod/src/story.c PackHeader)
constexpr u32 PH_N_NODES     = 0x0Au;
constexpr u32 PH_N_PARTS     = 0x0Cu;
constexpr u32 PH_N_SCENES    = 0x0Eu;
constexpr u32 PH_N_CMDS      = 0x10u;
constexpr u32 PH_N_BRANCHES  = 0x12u;
constexpr u32 PH_N_VARS      = 0x1Au;
constexpr u32 PH_PAD0        = 0x38u;

struct StoryShare {
    // story.c
    u32 st_label_addr;
    u32 pk_addr;
    u32 ph_addr;
    u32 pk_strings_addr;
    u32 pk_x_addr;
    u32 pk_xn_addr;
    u32 exp_id_addr;
    u32 exp_buf_addr;
    u32 exp_next_addr;
    u32 st_vseed_addr;
    u32 st_empty_addr;
    u32 exp_n;
    u32 exp_len;
    u32 ph_n_strings_off;
    // lumberjack.c
    u32 lj_armed_addr;
    u32 lj_qa_n_addr;
    u32 lj_c_addr;
    u32 lj_m_variant_addr;
    u32 lj_variant_addr;
    u32 q_caption_addr;
    u32 lj_cap_single_addr;
    u32 lj_cap_triple_addr;
    u32 lj_cap_tag_addr;
    // teams.c
    u32 sv_result_addr;
    u32 sv_sole_addr;
    u32 sv_caption_text_addr;
    u32 sv_sole_name_addr;
    u32 sv_result_text_addr;
    u32 tm_live_addr;
    u32 tm_elim_addr;
    u32 sv_armed_addr;
    u32 tm_pending_n_addr;
    u32 tm_pending_elim_addr;
    u32 sv_cap_default_addr;
    // bigshow.c / roster.c
    u32 bs_on_addr;
    u32 seat_probe_addr;
    u32 st_tron_v_addr;
    // story.c extended pack & state (Batch 17)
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
    u32 st_armed_addr;
    u32 st_launch_vi_addr;
    u32 st_var_addr;
    u32 st_seed_addr;
    u32 dbg_story_cast_addr;
    u32 dbg_story_branch_addr;
    u32 dbg_story_scene_addr;
    u32 st_res_addr;
    u32 st_how_addr;
    u32 so_latch_addr;
    u32 st_rec_addr;
    u32 st_retry_node_addr;
    u32 st_retries_addr;
    u32 sbranch_size;
    u32 rm_qa_addr;
    // tron.c story Titantron state
    u32 story_v_addr;
    u32 story_a_addr;
    u32 tron_v_addr;
    u32 vid_k_addr;
    u32 vid_left_addr;
    u32 vid_ready_addr;
    u32 story_co_call_fn;
};

// Small adaptor that stores any plain value or pointer wrapper into a MIPS register.
struct LiftAbiOut {
    gpr& r;
    template <class T> const LiftAbiOut& operator=(T value) const {
        auto v = lift_plain(value);
        u32 word;
        if constexpr (std::is_class_v<decltype(v)>) word = v.a;
        else word = static_cast<u32>(v);
        r = static_cast<gpr>(static_cast<int64_t>(static_cast<s32>(word)));
        return *this;
    }
};

StoryShare g_share{};
std::atomic<bool> g_shared{false};

// True when the address lies inside the emulated game RAM window.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }

// Typed view of wrestler slot s in the wrestler record array.
inline nm::view::WrestlerView wrestler_of(s32 s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }

// Wrestler id (low 12 bits) currently cast in story role k (unbounded: roles 0..7 mirror
// story_champion[0..7], roles 8+ live in StoryRuntimeState::roles).
inline u16 role_id_native(u32 k) {
    return native::career_role_get(k);
}

// True when the Big Show toggle shared by the mod is on.
inline bool bs_is_on() {
    return static_cast<u32>(nm::ref<u32>(g_share.bs_on_addr)) != 0u;
}

// True when the wrestler id is on the arcade removed list.
inline bool id_is_removed(u32 id) {
    const int n = arcade_removed_count_native();
    for (int k = 0; k < n; k++) {
        if (arcade_removed_get_native(k) == static_cast<u16>(id)) return true;
    }
    return false;
}

// True when the id has a roster ordinal (looked up with the seat probe temporarily forced on) and is
// not removed.
inline bool roster_id_on_native(u32 id) {
    const u32 saved_probe = nm::ref<u32>(g_share.seat_probe_addr);
    nm::ref<u32>(g_share.seat_probe_addr) = 1u;
    const s32 o = native::roster_id_to_ord(id);
    nm::ref<u32>(g_share.seat_probe_addr) = saved_probe;
    return o > 0 && !id_is_removed(id);
}

// True when a wrestler may be used by the story: Big Show only while his toggle is on, not fully
// hidden, and on the roster.
inline bool member_on_native(u16 id) {
    if (id == BIG_SHOW && !bs_is_on()) return false;
    if (id != 0u && id < 0x1000u && arcade_hidden_native(id) == 0xFu) return false;
    return roster_id_on_native(id);
}

// For a wrestler in a variant family, returns the first family member that is available, or 0 if the
// wrestler has no family, is unavailable, or is that member himself.
u16 variant_base_of_native(u16 id) {
    const s32 f = (id != 0u && id < 0x1000u) ? arcade_family_of_native(id) : -1;
    if (f < 0 || !member_on_native(id)) return 0u;
    const s32 n = arcade_family_size_native(f);
    u16 h = 0u;
    for (s32 k = 0; k < n; k++) {
        const u16 vid = static_cast<u16>(arcade_family_variant_native(f, k) & 0xFFFFu);
        if (member_on_native(vid)) {
            h = vid;
            break;
        }
    }
    return (h != 0u && h != id) ? h : 0u;
}

// True when two ids are the same man once variants are reduced to their family base.
bool variant_same_man_native(u16 a, u16 b) {
    if (!a || !b) return false;
    if (a == b) return true;
    const u16 ba = variant_base_of_native(a);
    const u16 bb = variant_base_of_native(b);
    return (ba ? ba : a) == (bb ? bb : b);
}

// Adjusts a group member id for the Big Show toggle: with it off, id 0x0201 drops out and 0x0205
// counts as 0x0201.
inline u16 group_member_native(u16 m) {
    if (bs_is_on()) return m;
    if (m == 0x0201u) return 0u;
    if (m == 0x0205u) return 0x0201u;
    return m;
}

// True when wrestler `id` (or a variant of him) belongs to story-pack group g.
bool in_group_native(u16 id, u32 g) {
    const u32 n_defs = nm::ref<u32>(g_share.pk_xn_addr + 4u * X_GROUPDEF);
    if (g >= n_defs) return false;
    const u32 d = static_cast<u32>(nm::ref<u32>(g_share.pk_x_addr + 4u * X_GROUPDEF)) + 4u * g;
    const u32 first = nm::ref<u16>(d);
    const u32 n = nm::ref<u16>(d + 2u);
    const u32 mem_base = nm::ref<u32>(g_share.pk_x_addr + 4u * X_GROUPMEM);
    const u32 mem_n = nm::ref<u32>(g_share.pk_xn_addr + 4u * X_GROUPMEM);
    for (u32 k = 0; k < n && first + k < mem_n; k++) {
        const u16 m = group_member_native(nm::ref<u16>(mem_base + 4u * (first + k)));
        if (variant_same_man_native(id, m)) return true;
    }
    return false;
}

// Address of string i in the loaded story, or 0 if there is no active story or out of range.
u32 pack_string_native(u32 i) {
    if (const u32 s = native::story_string_addr(i)) return s;
    const u32 pk = nm::ref<u32>(g_share.pk_addr);
    if (!pk) return 0u;
    const u32 ph = nm::ref<u32>(g_share.ph_addr);
    if (!is_game_ptr(ph)) return 0u;
    const u32 n_strings = nm::ref<u16>(ph + g_share.ph_n_strings_off);
    if (i >= n_strings) return 0u;
    const u32 pk_strings = nm::ref<u32>(g_share.pk_strings_addr);
    return pk_strings + 2u * n_strings + static_cast<u16>(nm::ref<u16>(pk_strings + 2u * i));
}

// Picks a voice line for a wrestler and field from the pack's voice table: an exact id row first, then
// his variant base, then the default row; `pick` selects among the row's lines.
u32 voice_line_native(u16 id, u32 field, u32 pick) {
    u32 best = 0u, base = 0u, dflt = 0u;
    const u16 b = variant_base_of_native(id);
    const u32 vn = nm::ref<u32>(g_share.pk_xn_addr + 4u * X_VOICE);
    const u32 vbase = nm::ref<u32>(g_share.pk_x_addr + 4u * X_VOICE);
    for (u32 k = 0; k < vn; k++) {
        const u32 r = vbase + 8u * k;
        if (static_cast<u8>(nm::ref<u8>(r + 2u)) != field) continue;
        const u16 v = nm::ref<u16>(r);
        if (v == id) { best = r; break; }
        if (b && v == b) base = r;
        if (v == 0u) dflt = r;
    }
    if (!best) best = base ? base : dflt;
    if (!best) return 0u;
    const u32 n = nm::ref<u8>(best + 3u);
    return n ? pack_string_native(static_cast<u16>(nm::ref<u16>(best + 4u)) + (pick % n)) : 0u;
}

// Returns the expanded copy of pack string i (text at p), building it if not cached: escape tokens are
// replaced by the voice line of the named wrestler or story role. Expansions live in a small
// round-robin cache.
u32 expand_native(u32 i, u32 p) {
    // Already expanded? Reuse the cached buffer.
    for (u32 k = 0; k < g_share.exp_n; k++) {
        if (static_cast<u16>(nm::ref<u16>(g_share.exp_id_addr + 2u * k)) == static_cast<u16>(i + 1u)) {
            return g_share.exp_buf_addr + k * g_share.exp_len;
        }
    }
    const u32 next_val = nm::ref<u32>(g_share.exp_next_addr);
    nm::ref<u32>(g_share.exp_next_addr) = next_val + 1u;
    const u32 e = next_val % g_share.exp_n;
    const u32 out = g_share.exp_buf_addr + e * g_share.exp_len;
    const u32 vseed = nm::ref<u32>(g_share.st_vseed_addr);
    u32 o = 0u, tok = 0u;
    // Copy the text, replacing each escape token (explicit id, or a role number) with its voice line.
    for (u32 q = p; static_cast<u8>(nm::ref<u8>(q)) != 0u && o < g_share.exp_len - 1u; q++) {
        const u8 c = nm::ref<u8>(q);
        if (c != VX_ESC) {
            nm::ref<u8>(out + o++) = c;
            continue;
        }
        const u8 f = nm::ref<u8>(q + 1u);
        if (!f) break;
        u16 id = 0u;
        if (f & 0x40u) {
            const u8 b2 = nm::ref<u8>(q + 2u);
            const u8 b3 = nm::ref<u8>(q + 3u);
            if (!b2 || !b3) break;
            id = static_cast<u16>(((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu));
            q += 3u;
        } else {
            const u8 b2 = nm::ref<u8>(q + 2u);
            if (!b2) break;
            id = role_id_native(b2 & 0x3Fu);
            q += 2u;
        }
        const u32 w = voice_line_native(id, f & 0x3Fu, vseed + i * 31u + (tok++) * 7u);
        if (w) {
            for (u32 wp = w; static_cast<u8>(nm::ref<u8>(wp)) != 0u && o < g_share.exp_len - 1u; wp++) {
                nm::ref<u8>(out + o++) = nm::ref<u8>(wp);
            }
        }
    }
    nm::ref<u8>(out + o) = 0u;
    nm::ref<u16>(g_share.exp_id_addr + 2u * e) = static_cast<u16>(i + 1u);
    return out;
}

// Text of pack string i for the current story: applies a variant row when the lead wrestler (or his
// group) matches, and expands voice tokens if the string has any.
u32 pack_text_native(u32 i) {
    const u32 pk = nm::ref<u32>(g_share.pk_addr);
    if (!pk) return 0u;
    const u32 ph = nm::ref<u32>(g_share.ph_addr);
    if (!is_game_ptr(ph)) return 0u;
    const u32 n_strings = nm::ref<u16>(ph + g_share.ph_n_strings_off);
    if (i >= n_strings) return 0u;
    u32 j = i;
    const u32 vn = nm::ref<u32>(g_share.pk_xn_addr + 4u * X_VARIANT);
    if (vn) {
        const u16 me = role_id_native(0u);
        const u32 vbase = nm::ref<u32>(g_share.pk_x_addr + 4u * X_VARIANT);
        for (u32 k = 0; k < vn; k++) {
            const u32 r = vbase + 8u * k;
            if (static_cast<u16>(nm::ref<u16>(r)) != static_cast<u16>(i)) continue;
            const u16 key = nm::ref<u16>(r + 2u);
            const bool match = (key & 0x8000u)
                ? in_group_native(me, key & 0x7FFFu)
                : variant_same_man_native(me, key);
            if (match) {
                j = nm::ref<u16>(r + 4u);
                break;
            }
        }
    }
    const u32 p = pack_string_native(j);
    if (!p) return 0u;
    for (u32 q = p; static_cast<u8>(nm::ref<u8>(q)) != 0u; q++) {
        if (static_cast<u8>(nm::ref<u8>(q)) == VX_ESC) return expand_native(j, p);
    }
    return p;
}

// Story-pack text for a text id: the story label, or pack string (id - 0xE000); the shared empty
// string when a pack is loaded but has no such string; 0 when the id is not ours.
u32 ours_native(s32 id) {
    const u32 st_label = nm::ref<u32>(g_share.st_label_addr);
    if (st_label && static_cast<u32>(id) == STORY_LABEL_ID) return st_label;
    const u32 i = static_cast<u32>(id) - STORY_TEXT0;
    if (i >= 0x1000u) return 0u;
    const u32 p = pack_text_native(i);
    if (p) return p;
    if (static_cast<u32>(nm::ref<u32>(g_share.pk_addr)) == 0u) return 0u;
    return g_share.st_empty_addr;
}

// Lumberjack match caption override: returns the single, triple or tag caption for the matching
// caption id and current Lumberjack variant, counting each use; 0 otherwise.
u32 lumberjack_caption_native(s32 id) {
    if (static_cast<u32>(nm::ref<u32>(g_share.lj_armed_addr)) == 0u) return 0u;
    const s32 qa_n = nm::ref<s32>(g_share.lj_qa_n_addr);
    s32 v = 0;
    if (qa_n) {
        const s32 lj_c = nm::ref<s32>(g_share.lj_c_addr);
        v = (lj_c == 3) ? 1 : (lj_c == 4) ? 2 : 0;
    } else {
        const s32 mv = nm::ref<s32>(g_share.lj_m_variant_addr);
        v = (mv >= 0) ? mv : static_cast<s32>(nm::ref<s32>(g_share.lj_variant_addr));
        if (v < 0 || v > 2) v = 0;
    }
    if (id == 0xF0F0 && v == 0) {
        nm::ref<u32>(g_share.q_caption_addr) += 1u;
        return g_share.lj_cap_single_addr;
    }
    if (id == 0xF0F2 && v == 1) {
        nm::ref<u32>(g_share.q_caption_addr) += 1u;
        return g_share.lj_cap_triple_addr;
    }
    if (id == 0xF0F1 && v == 2) {
        nm::ref<u32>(g_share.q_caption_addr) += 1u;
        return g_share.lj_cap_tag_addr;
    }
    return 0u;
}

// Survivor results headline for the results screen (screen 29): builds "Sole Survivor" plus the
// survivor's name, or "Survivor Series" plus the first line of the game's own text for that id.
u32 survivor_results_text_native(s32 id) {
    if (static_cast<u32>(nm::ref<u32>(g_share.sv_result_addr)) == 0u ||
        static_cast<s16>(nm::menu_screen()) != 29 ||
        id < 0xF1AF || id >= 0xF1C6) {
        return 0u;
    }
    const bool sole = static_cast<u32>(nm::ref<u32>(g_share.sv_sole_addr)) != 0u;
    const char* a = sole ? "Sole Survivor\n" : "Survivor Series\n";
    const u32 dst = g_share.sv_result_text_addr;
    u32 k = 0u;
    while (a[k] && k < 40u) {
        nm::ref<u8>(dst + k) = static_cast<u8>(a[k]);
        k++;
    }
    if (sole) {
        for (u32 i = 0; k < 62u; i++) {
            const u8 c = nm::ref<u8>(g_share.sv_sole_name_addr + i);
            if (!c) break;
            nm::ref<u8>(dst + k++) = c;
        }
    } else {
        const u32 o = nm::ref<u32>(0x800B0000u + static_cast<u32>(id) * 4u + 0x6F58u);
        if (o >= nm::consts::Memory::kRdramBase && o < nm::consts::Memory::kRdramWatchEnd) {
            for (u32 i = 0; i < 20u && k < 62u; i++) {
                const u8 c = nm::ref<u8>(o + i);
                if (!c || c == '\n') break;
                nm::ref<u8>(dst + k++) = c;
            }
        }
    }
    nm::ref<u8>(dst + k) = 0u;
    return dst;
}

// Survivor caption override: the results text when it applies, else for caption 0xF0F1 the
// sole-survivor caption or the default Survivor caption while a Survivor match is armed, pending or
// live.
u32 survivor_caption_native(s32 id) {
    if (const u32 r = survivor_results_text_native(id)) return r;
    if (id != 0xF0F1) return 0u;
    const bool tm_live = static_cast<u32>(nm::ref<u32>(g_share.tm_live_addr)) != 0u;
    if (static_cast<u32>(nm::ref<u32>(g_share.sv_sole_addr)) != 0u && !tm_live) {
        return g_share.sv_caption_text_addr;
    }
    const bool sv_armed = static_cast<u32>(nm::ref<u32>(g_share.sv_armed_addr)) == 1u;
    const s32 pending_n = nm::ref<s32>(g_share.tm_pending_n_addr);
    const bool pending_elim = static_cast<u32>(nm::ref<u32>(g_share.tm_pending_elim_addr)) != 0u;
    const bool tm_elim = static_cast<u32>(nm::ref<u32>(g_share.tm_elim_addr)) != 0u;
    if (!(sv_armed || (pending_n >= 2 && pending_elim) || (tm_live && tm_elim))) return 0u;
    return g_share.sv_cap_default_addr;
}

// Export called by the mod with a table of 69 values; caches them once the key addresses validate.
void story_bind_impl(const u32* ptrs) {
    auto rd = [&](u32 idx) -> u32 { return ptrs[idx]; };
    StoryShare s{};
    s.st_label_addr        = rd(0);
    s.pk_addr              = rd(1);
    s.ph_addr              = rd(2);
    s.pk_strings_addr      = rd(3);
    s.pk_x_addr            = rd(4);
    s.pk_xn_addr           = rd(5);
    s.exp_id_addr          = rd(6);
    s.exp_buf_addr         = rd(7);
    s.exp_next_addr        = rd(8);
    s.st_vseed_addr        = rd(9);
    s.st_empty_addr        = rd(10);
    s.exp_n                = rd(11);
    s.exp_len              = rd(12);
    s.ph_n_strings_off     = rd(13);
    s.lj_armed_addr        = rd(14);
    s.lj_qa_n_addr         = rd(15);
    s.lj_c_addr            = rd(16);
    s.lj_m_variant_addr    = rd(17);
    s.lj_variant_addr      = rd(18);
    s.q_caption_addr       = rd(19);
    s.lj_cap_single_addr   = rd(20);
    s.lj_cap_triple_addr   = rd(21);
    s.lj_cap_tag_addr      = rd(22);
    s.sv_result_addr       = rd(23);
    s.sv_sole_addr         = rd(24);
    s.sv_caption_text_addr = rd(25);
    s.sv_sole_name_addr    = rd(26);
    s.sv_result_text_addr  = rd(27);
    s.tm_live_addr         = rd(28);
    s.tm_elim_addr         = rd(29);
    s.sv_armed_addr        = rd(30);
    s.tm_pending_n_addr    = rd(31);
    s.tm_pending_elim_addr = rd(32);
    s.sv_cap_default_addr  = rd(33);
    s.bs_on_addr            = rd(34);
    s.seat_probe_addr       = rd(35);
    s.st_tron_v_addr        = rd(36);
    s.pk_nodes_addr         = rd(37);
    s.pk_parts_addr         = rd(38);
    s.pk_scenes_addr        = rd(39);
    s.pk_cmds_addr          = rd(40);
    s.pk_branches_addr      = rd(41);
    s.pk_conds_addr         = rd(42);
    s.pk_sets_addr          = rd(43);
    s.pk_vars_addr          = rd(44);
    s.pk_roles_addr         = rd(45);
    s.pk_xarena_addr        = rd(46);
    s.st_armed_addr         = rd(47);
    s.st_launch_vi_addr     = rd(48);
    s.st_var_addr           = rd(49);
    s.st_seed_addr          = rd(50);
    s.dbg_story_cast_addr   = rd(51);
    s.dbg_story_branch_addr = rd(52);
    s.dbg_story_scene_addr  = rd(53);
    s.st_res_addr           = rd(54);
    s.st_how_addr           = rd(55);
    s.so_latch_addr         = rd(56);
    s.st_rec_addr           = rd(57);
    s.st_retry_node_addr    = rd(58);
    s.st_retries_addr       = rd(59);
    s.sbranch_size          = rd(60);
    s.rm_qa_addr            = rd(61);
    s.story_v_addr          = rd(62);
    s.story_a_addr          = rd(63);
    s.tron_v_addr           = rd(64);
    s.vid_k_addr            = rd(65);
    s.vid_left_addr         = rd(66);
    s.vid_ready_addr        = rd(67);
    s.story_co_call_fn      = rd(68);

    if (!is_game_ptr(s.st_label_addr) || !is_game_ptr(s.pk_addr) ||
        !is_game_ptr(s.lj_armed_addr) || !is_game_ptr(s.sv_result_addr) ||
        !is_game_ptr(s.bs_on_addr) || !is_game_ptr(s.seat_probe_addr)) {
        return;
    }
    g_share = s;
    g_shared.store(true, std::memory_order_release);
}

// Story random number: steps the shared seed (mixed with the VI counter) and returns its upper 24
// bits.
inline u32 story_rng_native() {
    u32 seed = nm::ref<u32>(g_share.st_seed_addr);
    seed = seed * 1664525u + 1013904223u + static_cast<u32>(nm::ref<u32>(nm::addr::nm_vi_count));
    nm::ref<u32>(g_share.st_seed_addr) = seed;
    return seed >> 8;
}

// Empties the expanded-text cache.
inline void exp_clear_native() {
    for (u32 k = 0; k < g_share.exp_n; k++) {
        nm::ref<u16>(g_share.exp_id_addr + 2u * k) = 0u;
    }
}

// True when the overlay holding the UI text-bank routine is loaded (checks its first two
// instructions).
inline bool ovl_a_here_native() {
    return static_cast<u32>(nm::ref<u32>(nm::addr::fn_ui_text_bank_string)) == 0x27BDFFE8u &&
           static_cast<u32>(nm::ref<u32>(nm::addr::fn_ui_text_bank_string + 4u)) == 0xAFB00010u;
}

// True when the pack's recast table has an entry for role r.
inline bool role_listed_native(u32 r) {
    const u32 n = nm::ref<u32>(g_share.pk_xn_addr + 4u * X_RECAST);
    const u32 base = nm::ref<u32>(g_share.pk_x_addr + 4u * X_RECAST);
    for (u32 k = 0; k < n; k++) {
        if (static_cast<u8>(nm::ref<u8>(base + 4u * k)) == r) return true;
    }
    return false;
}

// True when wrestler `id` already plays another role, ignoring role r itself and later roles that will
// be recast. Supports all dynamic story roles (not just the original 8).
inline bool role_taken_native(u16 id, u32 r) {
    const auto& rt = nm::state::story_rt();
    const u32 n_roles = rt.active ? static_cast<u32>(std::max<size_t>(8u, rt.roles.size())) : 8u;
    for (u32 k = 0; k < n_roles; k++) {
        if (k == r || (k > r && role_listed_native(k))) continue;
        if (variant_same_man_native(role_id_native(k), id)) return true;
    }
    return false;
}

// Recasts each role that has recast entries: takes the first listed wrestler not already playing
// another role (falling back to the first listed) while preserving each candidate's explicit attire
// across all dynamic story roles (QA-22).
void story_recast_native(void) {
    const u32 n = nm::ref<u32>(g_share.pk_xn_addr + 4u * X_RECAST);
    const u32 base = nm::ref<u32>(g_share.pk_x_addr + 4u * X_RECAST);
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
            if (!pick_id && !role_taken_native(id, r)) { pick_id = id; pick_cos = cos; }
        }
        if (!first_id) continue;
        const u16 chosen_id  = pick_id ? pick_id  : first_id;
        const u8  chosen_cos = pick_id ? pick_cos : first_cos;
        native::career_role_set(r, chosen_id, chosen_cos);
    }
}

// Starts a story-pack run: loads the initial variables and roles (preserving explicit role attires
// from StoryRuntimeState instead of wiping story_cast_costumes to 0!), recasts, clears the text
// cache, reseeds the voice picks and publishes four role ids for debugging.
void story_begin_native(void) {
    const u32 ph = nm::ref<u32>(g_share.ph_addr);
    const u32 n_vars = nm::ref<u16>(ph + PH_N_VARS);
    const u32 pk_vars = nm::ref<u32>(g_share.pk_vars_addr);
    for (u32 i = 0; i < STORY_VARS; i++) {
        const u32 val = (i < n_vars) ? static_cast<u32>(nm::ref<u32>(pk_vars + 4u * i)) : 0u;
        native::career_var_set(i, static_cast<s32>(val), g_share.st_var_addr);
    }
    const u32 pk_roles = nm::ref<u32>(g_share.pk_roles_addr);
    const auto& rt = nm::state::story_rt();
    const u32 n_roles = rt.active ? static_cast<u32>(std::max<size_t>(8u, rt.roles.size())) : 8u;
    for (u32 k = 0; k < n_roles; k++) {
        const u16 id = (rt.active && k < rt.roles.size())
            ? rt.roles[k]
            : (k < 8u ? nm::ref<u16>(pk_roles + 2u * k) : 0u);
        if (!id) continue;
        const u8 cos = (rt.active && k < rt.role_costumes.size()) ? static_cast<u8>(rt.role_costumes[k] & 3u) : 0u;
        native::career_role_set(k, id, cos);
    }
    story_recast_native();
    exp_clear_native();
    nm::ref<u32>(g_share.st_vseed_addr) = story_rng_native();
    nm::ref<u32>(g_share.dbg_story_cast_addr + 0u) =
        static_cast<u32>(role_id_native(4u)) | (static_cast<u32>(role_id_native(5u)) << 16);
    nm::ref<u32>(g_share.dbg_story_cast_addr + 4u) =
        static_cast<u32>(role_id_native(6u)) | (static_cast<u32>(role_id_native(7u)) << 16);
}

// Fills the current node's free cast slots from the pack: for each non-role part picks the first
// candidate who is not the lead, a belt-relevant role or someone already used, and writes him as that
// part's only choice.
void resolve_slots_native(void) {
    native::story_resolve_slots_rt();
    return;
    const u32 pk = nm::ref<u32>(g_share.pk_addr);
    if (!pk || !ovl_a_here_native()) return;
    const u32 ph = nm::ref<u32>(g_share.ph_addr);
    const u32 n = nm::story_node();
    if (n < 1u || n > static_cast<u16>(nm::ref<u16>(ph + PH_N_NODES))) return;
    const u32 pk_nodes = nm::ref<u32>(g_share.pk_nodes_addr);
    const u32 pk_parts = nm::ref<u32>(g_share.pk_parts_addr);
    const u32 n_parts = nm::ref<u16>(ph + PH_N_PARTS);
    const u32 node = pk_nodes + 18u * (n - 1u);
    const u32 first = nm::ref<u16>(node + 6u);
    const u32 count = nm::ptr<u8>(nm::addr::story_match_kind_man_counts)[static_cast<s32>(static_cast<u8>(nm::ref<u8>(node + 0xDu)))];
    if (count > 4u) return;
    u16 used[4]{};
    u32 nu = 0u;
    const u32 belt = nm::story_championship();
    // First note which role-bound parts are already taken.
    for (u32 i = 0; i < count && first + i <= n_parts; i++) {
        const u16 c0 = nm::ref<u16>(pk_parts + 12u * (first + i - 1u));
        if ((c0 & 0x8F00u) == 0x8000u && role_id_native(c0 & 7u)) {
            used[nu++] = role_id_native(c0 & 7u);
        }
    }
    // Then choose one candidate for every other part.
    for (u32 i = 0; i < count && first + i <= n_parts; i++) {
        const u32 src = pk_parts + 12u * (first + i - 1u);
        const u32 dst = G_PARTS + 12u * (first + i);
        if (static_cast<u16>(nm::ref<u16>(src)) & 0x8000u) continue;
        u16 pick = 0u;
        for (u32 k = 0; k < 5u; k++) {
            const u16 id = static_cast<u16>(nm::ref<u16>(src + 2u * k)) & 0x0FFFu;
            if (!id) continue;
            bool out = variant_same_man_native(id, role_id_native(0u)) ||
                       (belt < 7u && variant_same_man_native(id, role_id_native(2u))) ||
                       (belt == 1u && (variant_same_man_native(id, role_id_native(1u)) ||
                                       variant_same_man_native(id, role_id_native(3u))));
            for (u32 u = 0; u < nu && !out; u++) {
                out = variant_same_man_native(id, used[u]);
            }
            if (!out) {
                pick = nm::ref<u16>(src + 2u * k);
                break;
            }
        }
        if (!pick) continue;
        nm::ref<u16>(dst) = pick;
        for (u32 k = 1; k < 5u; k++) nm::ref<u16>(dst + 2u * k) = 0u;
        used[nu++] = pick & 0x0FFFu;
    }
}

// Replaces any removed wrestler holding roles 1..7 with a roster stand-in who is not already in the
// cast, and reports what was done.
void story_removed_roles_native(void) {
    if (arcade_removed_count_native() <= 0) return;
    const auto& rt = nm::state::story_rt();
    const u32 n_roles = rt.active ? static_cast<u32>(std::max<size_t>(8u, rt.roles.size())) : 8u;
    for (u32 k = 1; k < n_roles; k++) {
        const u16 was = role_id_native(k);
        if (!id_is_removed(was)) continue;
        u16 s = 0u;
        for (s32 nth = 0; nth < 8 && !s; nth++) {
            const u16 c = native_bigshow_roster_stand_in(was, nth);
            if (!c) break;
            bool taken = false;
            for (u32 j = 0; j < n_roles; j++) {
                if (j != k && variant_same_man_native(role_id_native(j), c)) taken = true;
            }
            if (!taken) s = c;
        }
        char msg[160];
        if (s) {
            native::career_role_set(k, s, 0u);
            std::snprintf(msg, sizeof msg, "story: @%04X is removed: @%04X stands in, role %u",
                          unsigned(was), unsigned(s), unsigned(k));
            arcade_removal_text_native(msg);
        } else {
            std::snprintf(msg, sizeof msg, "story: @%04X is removed and nobody can stand in: he keeps role %u",
                          unsigned(was), unsigned(k));
            arcade_removal_text_native(msg);
        }
    }
}

// QA: when enabled, logs the current node, belt and all eight role ids.
void story_qa_roles_native() {
    if (!is_game_ptr(g_share.rm_qa_addr)) return;
    if ((static_cast<s32>(nm::ref<s32>(g_share.rm_qa_addr)) & 2) == 0) return;
    char msg[200];
    std::snprintf(msg, sizeof msg,
                  "qa story node %u belt %u roles: @%04X @%04X @%04X @%04X @%04X @%04X @%04X @%04X",
                  unsigned(static_cast<u16>(nm::story_node())), unsigned(static_cast<u8>(nm::story_championship())),
                  unsigned(role_id_native(0u)), unsigned(role_id_native(1u)),
                  unsigned(role_id_native(2u)), unsigned(role_id_native(3u)),
                  unsigned(role_id_native(4u)), unsigned(role_id_native(5u)),
                  unsigned(role_id_native(6u)), unsigned(role_id_native(7u)));
    arcade_removal_text_native(msg);
}

// Evaluates a game condition mask by calling the game's own checks for each condition family present.
// Returns 0 as soon as one check returns 1; otherwise 1 only if the last check returned a negative
// value.
s32 game_cond_native(u32 mask, s32 rating) {
    static constexpr u32 fmask[5] = { 7u, 0x3000u, 0x70u, 0xF00u, 0x70000u };
    s32 a = 0;
    for (u32 f = 0; f < 32u; f++) {
        const u32 fm = (f < 5u) ? fmask[f] : (f < 20u ? 0u : (1u << f));
        if ((mask & fm) == 0u) continue;
        if (f == 2u) a = native::hfs_story_rank_condition(mask & 0x70u);
        else if (f == 3u) a = game::challenge_hits_condition(nm_arg<s32>(mask & 0xF00u));
        else a = native::gce_story_condition_holds(mask & fm, rating);
        if (a == 1) return 0;
    }
    return a < 0 ? 1 : 0;
}

// Compares x and y with one of the six comparison operators; 1 when true.
inline s32 cmp_native(s32 x, u32 op, s32 y) {
    switch (op) {
        case OP_EQ: return x == y ? 1 : 0;
        case OP_NE: return x != y ? 1 : 0;
        case OP_LT: return x < y ? 1 : 0;
        case OP_LE: return x <= y ? 1 : 0;
        case OP_GT: return x > y ? 1 : 0;
        default:    return x >= y ? 1 : 0;
    }
}

// Evaluates one pack condition term (variable, scene choice, chance, role identity, role in group,
// game result or finish type). `br` selects live game checks over the stored result bits.
s32 term_native(u32 c_addr, bool br, s32 rating) {
    const u32 kind = nm::ref<u8>(c_addr + 0u);
    const u32 op   = nm::ref<u8>(c_addr + 1u);
    const u16 a    = nm::ref<u16>(c_addr + 2u);
    const s32 b    = nm::ref<s32>(c_addr + 4u);
    switch (kind) {
        case C_VAR:
            return cmp_native(static_cast<s32>(native::career_var_get(a, g_share.st_var_addr)), op, b);
        case C_CHOICE:
            return cmp_native(static_cast<s32>(static_cast<u8>(nm::scene_choice())), op, b);
        case C_CHANCE:
            return (static_cast<s32>(story_rng_native() % 100u) < b) ? 1 : 0;
        case C_ROLE_IS: {
            const bool s = variant_same_man_native(role_id_native(a), static_cast<u16>(b));
            return (op == OP_NE) ? (!s ? 1 : 0) : (s ? 1 : 0);
        }
        case C_ROLE_IN:
            return in_group_native(role_id_native(a), static_cast<u32>(b)) ? 1 : 0;
        case C_GAME:
            return br ? game_cond_native(static_cast<u32>(b), rating)
                      : (((static_cast<u32>(b) & ~static_cast<u32>(nm::ref<u32>(g_share.st_res_addr))) == 0u) ? 1 : 0);
        case C_HOW:
            return cmp_native(static_cast<s32>(static_cast<u8>(nm::ref<u8>(g_share.st_how_addr))), op, b);
        default:
            return 0;
    }
}

// Runs n condition terms. As a plain list every term must hold; as a program (prog) the terms are
// postfix with AND/OR/NOT on a small stack. Returns 1 when satisfied.
s32 run_conds_native(u32 first, u32 n, bool prog, bool br, s32 rating) {
    u8 stk[16]{};
    u32 sp = 0u;
    const u32 pk_conds = nm::ref<u32>(g_share.pk_conds_addr);
    for (u32 i = 0; i < n; i++) {
        const u32 c = pk_conds + 8u * (first + i);
        const u32 kind = nm::ref<u8>(c);
        if (!prog) {
            if (!term_native(c, br, rating)) return 0;
            continue;
        }
        if (kind == C_AND || kind == C_OR) {
            if (sp < 2u) return 0;
            sp--;
            stk[sp - 1u] = (kind == C_AND)
                ? static_cast<u8>((stk[sp - 1u] && stk[sp]) ? 1 : 0)
                : static_cast<u8>((stk[sp - 1u] || stk[sp]) ? 1 : 0);
        } else if (kind == C_NOT) {
            if (sp < 1u) return 0;
            stk[sp - 1u] = static_cast<u8>(!stk[sp - 1u]);
        } else {
            if (sp >= 16u) return 0;
            stk[sp++] = static_cast<u8>(term_native(c, br, rating));
        }
    }
    return prog ? ((sp == 1u && stk[0] != 0u) ? 1 : 0) : 1;
}

// Applies n pack "set" records: set or add to a story variable, copy one role to another, or set a
// role's wrestler (role changes also clear the text cache and re-resolve cast slots).
void apply_sets_native(u32 first, u32 n) {
    const u32 pk_sets = nm::ref<u32>(g_share.pk_sets_addr);
    for (u32 i = 0; i < n; i++) {
        const u32 t = pk_sets + 4u * (first + i);
        const u32 kind = nm::ref<u8>(t + 0u);
        const u32 a = nm::ref<u8>(t + 1u);
        const s32 b = nm::ref<s16>(t + 2u);
        switch (kind) {
            case S_SET:
                native::career_var_set(a, static_cast<int64_t>(b), g_share.st_var_addr);
                break;
            case S_ADD: {
                const int64_t cur = native::career_var_get(a, g_share.st_var_addr);
                native::career_var_set(a, cur + static_cast<int64_t>(b), g_share.st_var_addr);
                break;
            }
            case S_ROLE_COPY:
                native::career_role_copy(a, static_cast<u32>(b));
                exp_clear_native();
                resolve_slots_native();
                break;
            case S_ROLE_SET: {
                const u16 raw = static_cast<u16>(b);
                const u16 id  = static_cast<u16>(raw & 0x0FFFu);
                const u8  cos = static_cast<u8>((raw >> 12) & 3u);
                native::career_role_set(a, id, cos);
                exp_clear_native();
                resolve_slots_native();
                break;
            }
        }
    }
}

// Sets the story Titantron video (0 or less turns it off) and resets the video playback state for a
// new one.
struct SavedTronPlace {
    float x, y, z;
    s32 facing;
};
SavedTronPlace g_saved_tron_place[native::kStorySceneMaxSlots]{};
u32 g_saved_tron_mask = 0u;
u32 g_saved_tron_temp_mask = 0u;
bool g_stage_promo_active_now = false;

void tron_story_live_restore_native() {
    native::tron_story_live_clear();
    g_stage_promo_active_now = false;
    if (g_saved_tron_temp_mask != 0u) {
        nm::scene_onscreen_mask() = static_cast<u16>(static_cast<u16>(nm::scene_onscreen_mask()) & ~g_saved_tron_temp_mask);
        g_saved_tron_temp_mask = 0u;
    }
    if (g_saved_tron_mask != 0u) {
        const u32 actors_base = static_cast<u32>(nm::ref<u32>(nm::addr::scene_actors));
        for (u32 s = 0; s < static_cast<u32>(native::kStorySceneMaxSlots); s++) {
            if (((g_saved_tron_mask >> s) & 1u) == 0u) continue;
            native::scene_place_set(static_cast<s32>(s), {
                g_saved_tron_place[s].x, g_saved_tron_place[s].y,
                g_saved_tron_place[s].z, g_saved_tron_place[s].facing
            });
            if (actors_base >= RDRAM_MIN && actors_base < RDRAM_MAX) {
                const auto act = nm::view::SceneActorView(actors_base + s * 0x318u);
                act.x() = g_saved_tron_place[s].x;
                act.y() = g_saved_tron_place[s].y;
                act.z() = g_saved_tron_place[s].z;
                act.facing() = g_saved_tron_place[s].facing;
            }
        }
        g_saved_tron_mask = 0u;
    }
}

// Rewrites Titantron-specific references to stage-appropriate phrasing when a stage promo replaces a Titantron cut.
u32 rewrite_tron_text_for_stage(u32 src_addr) {
    if (!g_stage_promo_active_now || !src_addr || !g_share.exp_buf_addr || g_share.exp_len < 16u || g_share.exp_n == 0u) {
        return src_addr;
    }
    char raw[256]{};
    u32 n = 0u;
    for (; n + 1u < sizeof(raw) && n + 1u < g_share.exp_len; n++) {
        const u8 c = nm::ref<u8>(src_addr + n);
        raw[n] = static_cast<char>(c);
        if (c == 0u) break;
    }
    raw[n] = '\0';
    auto eq_ci = [](const char* p, const char* needle, size_t len) -> bool {
        for (size_t i = 0; i < len; i++) {
            unsigned char a = static_cast<unsigned char>(p[i]);
            unsigned char b = static_cast<unsigned char>(needle[i]);
            if (a >= 'A' && a <= 'Z') a = static_cast<unsigned char>(a + 32);
            if (b >= 'A' && b <= 'Z') b = static_cast<unsigned char>(b + 32);
            if (a != b) return false;
        }
        return true;
    };
    struct Repl { const char* from; size_t from_len; const char* to; };
    static constexpr Repl kRepls[] = {
        { "the titantron", 13, "the stage" },
        { "titantron",      9, "stage" },
        { "the big screen", 14, "the stage" },
        { "big screen",     10, "stage" },
        { "the screen",     10, "the stage" },
    };
    char out_buf[256]{};
    u32 out_len = 0u;
    bool changed = false;
    for (u32 i = 0; i < n && out_len + 1u < sizeof(out_buf) && out_len + 1u < g_share.exp_len; ) {
        bool hit = false;
        for (const auto& r : kRepls) {
            if (i + r.from_len <= n && eq_ci(raw + i, r.from, r.from_len)) {
                const bool upper = (raw[i] >= 'A' && raw[i] <= 'Z');
                for (size_t k = 0; r.to[k] && out_len + 1u < sizeof(out_buf) && out_len + 1u < g_share.exp_len; k++) {
                    char ch = r.to[k];
                    if (k == 0 && upper && ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 32);
                    out_buf[out_len++] = ch;
                }
                i += static_cast<u32>(r.from_len);
                changed = true;
                hit = true;
                break;
            }
        }
        if (!hit) out_buf[out_len++] = raw[i++];
    }
    if (!changed) return src_addr;
    out_buf[out_len] = '\0';
    const u32 next_val = nm::ref<u32>(g_share.exp_next_addr);
    nm::ref<u32>(g_share.exp_next_addr) = next_val + 1u;
    const u32 slot = next_val % g_share.exp_n;
    const u32 dst = g_share.exp_buf_addr + slot * g_share.exp_len;
    nm::ref<u16>(g_share.exp_id_addr + 2u * slot) = 0u;
    for (u32 i = 0; i <= out_len; i++) nm::ref<u8>(dst + i) = static_cast<u8>(out_buf[i]);
    return dst;
}

// Places speaker(s) physically on the active arena's entrance stage (or ringside aisle if ring-only)
// and computes a clean promo camera framing them (in menu-camera coordinates where cam_x = -actor_x).
void place_actors_on_stage_native(u32 live_mask, int count, float eye[3], float look[3]) {
    const u32 actors_base = static_cast<u32>(nm::ref<u32>(nm::addr::scene_actors));
    const bool no_stage = arcade_arenas_no_stage();
    f32 sx = 0.0f, front = 0.0f;
    const bool has_stage = !no_stage && rs::entrance_stage(&sx, &front);

    f32 base_x = 0.0f, base_y = 0.0f, base_z = 0.0f;
    f32 spacing = 84.0f;
    bool face_neg_z = true;

    if (has_stage) {
        base_x = sx;
        base_z = front + 96.0f;
        base_y = rs::ground_here(base_x, base_z);
        f32 min_x = -240.0f, max_x = 240.0f;
        if (rs::walkable_x_span(base_z, &min_x, &max_x)) {
            const f32 usable = (max_x - min_x) - 64.0f;
            if (count > 1 && usable > 40.0f) {
                const f32 max_sp = usable / static_cast<f32>(count - 1);
                if (max_sp < spacing) spacing = max_sp;
            }
            const f32 mid_x = 0.5f * (min_x + max_x);
            if (base_x < min_x + 32.0f || base_x > max_x - 32.0f) base_x = mid_x;
        }
        face_neg_z = true;

        int idx = 0;
        f32 max_actor_y = base_y;
        for (u32 s = 0; s < static_cast<u32>(native::kStorySceneMaxSlots); s++) {
            if (((live_mask >> s) & 1u) == 0u) continue;
            const f32 offset = (static_cast<f32>(idx) - 0.5f * static_cast<f32>(count - 1)) * spacing;
            const f32 px = base_x + offset;
            const f32 py = rs::ground_here(px, base_z);
            if (py > max_actor_y) max_actor_y = py;
            // No Mercy actor facing is a 12-bit angle (0..4095, masked & 0xFFF in scene_actor_frame):
            // 0x000 = +Z (toward stage), 0x800 = -Z (toward ring and promo camera).
            const s32 base_yaw = 0x800;
            s32 yaw = base_yaw;
            if (count > 1) {
                const f32 norm = (static_cast<f32>(idx) - 0.5f * static_cast<f32>(count - 1));
                yaw = (base_yaw + static_cast<s32>(-norm * 128.0f)) & 0xFFF;
            }
            native::scene_place_set(static_cast<s32>(s), { px, py, base_z, yaw });
            if (actors_base >= RDRAM_MIN && actors_base < RDRAM_MAX) {
                const auto act = nm::view::SceneActorView(actors_base + s * 0x318u);
                act.x() = px; act.y() = py; act.z() = base_z; act.facing() = yaw;
            }
            idx++;
        }

        // Menu-camera X is negated relative to actor world X (cam_x = -actor_x).
        const f32 cam_d = 275.0f + static_cast<f32>(count > 1 ? (count - 1) * 70 : 0);
        const f32 cam_x_world = base_x - 18.0f;
        const f32 cam_z = base_z - cam_d;
        const f32 cam_floor = rs::ground_here(cam_x_world, cam_z);
        eye[0]  = -cam_x_world;
        eye[1]  = std::max(max_actor_y + 172.0f, cam_floor + 65.0f);
        eye[2]  = cam_z;
        look[0] = -base_x;
        look[1] = max_actor_y + 172.0f;
        look[2] = base_z;
        return;
    }

    // Ring-only arena (no entrance stage): place speakers in the entrance aisle and position the camera
    // strictly on the aisle side outside the ring apron/ropes (|cam_z| >= 282) so ring ropes never cut across faces.
    f32 ex = 0.0f, ez = 440.0f;
    (void)arcade_arenas_entrance_start(&ex, &ez);
    base_x = ex;
    face_neg_z = (ez >= 0.0f);
    base_z = face_neg_z ? std::max(ez, 420.0f) : std::min(ez, -420.0f);
    base_y = rs::ground_here(base_x, base_z);
    spacing = 72.0f;

    const f32 ring_clear_z = face_neg_z ? 282.0f : -282.0f;
    const f32 dz_clear = std::max(125.0f, std::fabs(base_z - ring_clear_z));
    const f32 desired_d = 235.0f + static_cast<f32>(count > 1 ? (count - 1) * 62 : 0);
    const f32 side_x = (desired_d > dz_clear)
        ? std::sqrt(desired_d * desired_d - dz_clear * dz_clear)
        : 36.0f;
    // Camera position in actor-world space: shifted laterally along the aisle so sightline stays clear of ring ropes.
    const f32 cam_ax = base_x - side_x;
    const f32 cam_az = face_neg_z ? (base_z - dz_clear) : (base_z + dz_clear);
    const f32 to_cam_x = cam_ax - base_x;
    const f32 to_cam_z = cam_az - base_z;
    const f32 to_cam_len = std::max(1.0f, std::sqrt(to_cam_x * to_cam_x + to_cam_z * to_cam_z));
    // Perpendicular horizontal axis for multi-speaker lineup so speakers never overlap along the angled sightline.
    const f32 line_rx = to_cam_z / to_cam_len;
    const f32 line_rz = -to_cam_x / to_cam_len;

    int idx = 0;
    f32 max_actor_y = base_y;
    f32 sum_px = 0.0f, sum_pz = 0.0f;
    for (u32 s = 0; s < static_cast<u32>(native::kStorySceneMaxSlots); s++) {
        if (((live_mask >> s) & 1u) == 0u) continue;
        const f32 offset = (static_cast<f32>(idx) - 0.5f * static_cast<f32>(count - 1)) * spacing;
        const f32 px = base_x + line_rx * offset;
        f32 pz = base_z + line_rz * offset;
        if (face_neg_z && pz < 355.0f) pz = 355.0f;
        if (!face_neg_z && pz > -355.0f) pz = -355.0f;
        const f32 py = rs::ground_here(px, pz);
        if (py > max_actor_y) max_actor_y = py;
        // Turn each speaker directly toward the aisle camera eye so every face is cleanly front-lit.
        const f32 dx_a = cam_ax - px;
        const f32 dz_a = cam_az - pz;
        const f32 ang_rad = std::atan2(dx_a, dz_a);
        const s32 yaw = static_cast<s32>(std::lround(ang_rad * (4096.0f / 6.2831853f))) & 0xFFF;
        native::scene_place_set(static_cast<s32>(s), { px, py, pz, yaw });
        if (actors_base >= RDRAM_MIN && actors_base < RDRAM_MAX) {
            const auto act = nm::view::SceneActorView(actors_base + s * 0x318u);
            act.x() = px; act.y() = py; act.z() = pz; act.facing() = yaw;
        }
        sum_px += px;
        sum_pz += pz;
        idx++;
    }

    const f32 look_ax = (idx > 0) ? (sum_px / static_cast<f32>(idx)) : base_x;
    const f32 look_az = (idx > 0) ? (sum_pz / static_cast<f32>(idx)) : base_z;
    const f32 cam_floor = rs::ground_here(cam_ax, cam_az);
    eye[0]  = -cam_ax;
    eye[1]  = std::max(max_actor_y + 158.0f, cam_floor + 65.0f);
    eye[2]  = cam_az;
    look[0] = -look_ax;
    look[1] = max_actor_y + 158.0f;
    look[2] = look_az;
}

void tron_story_native(s32 v) {
    if (v <= 0) tron_story_live_restore_native();
    nm::ref<s32>(g_share.story_v_addr) = v;
    if (v <= 0) nm::ref<s32>(g_share.story_a_addr) = -1;
    if (v > 0) {
        native::tron_story_live_clear();
        nm::ref<s32>(g_share.tron_v_addr) = v;
        nm::ref<s32>(g_share.vid_k_addr) = -1;
        nm::ref<u32>(g_share.vid_left_addr) = 0u;
        nm::ref<u32>(g_share.vid_ready_addr) = 0u;
    }
}

// Looks up where the Titantron screen is in an arena: centre position and width. False if the arena
// has no entry.
bool tron_screen_place_native(s32 a, float xyz[3], float* width) {
    struct Place { s16 arena, x, y, z, w; };
    static constexpr Place places[] = {
        { 0, 0, 710, 2695, 1160 },
        { 1, 0, 508, 2656, 1024 },
        { 2, -990, 450, 2434, 500 },
        { 3, 0, 1240, 2652, 720 },
        { 7, 776, 200, 2380, 496 },
        { 8, 0, 620, 2716, 600 },
        { 12, 277, 135, 1375, 254 },
        { 13, 0, 682, 1880, 808 },
        { 17, 0, 682, 1880, 808 },
    };
    for (const auto& p : places) {
        if (p.arena == a) {
            xyz[0] = static_cast<float>(p.x);
            xyz[1] = static_cast<float>(p.y);
            xyz[2] = static_cast<float>(p.z);
            *width = static_cast<float>(p.w);
            return true;
        }
    }
    return false;
}

// Arena of the current story node: active Career arena when in a career cutscene, else per-node arena override, else node nibble.
s32 story_arena_now_native() {
    if (native::story_in_career_cutscene_mode()) {
        return arcade_choice_current_native(static_cast<u8>(nm::venue()));
    }
    if (const int xa = native::story_xarena_direct(); xa >= 0) return xa;
    const u16 cur_node = nm::story_node();
    if (cur_node >= 1u) {
        const u32 node_addr = native::story_node_addr(cur_node);
        return static_cast<s32>(static_cast<u8>(nm::view::StoryNodeFlagsView(node_addr).value_code()) & 0xFu);
    }
    return 0;
}

// Square root by 20 Newton iterations (0 for non-positive input).
float cam_sqrt_native(float v) {
    if (v <= 0.0f) return 0.0f;
    float x = (v > 1.0f) ? v : 1.0f;
    for (int i = 0; i < 20; i++) x = 0.5f * (x + v / x);
    return x;
}

// Polynomial atan2 returning degrees.
float cam_atan2_deg_native(float y, float x) {
    const float ax = (x < 0.0f) ? -x : x;
    const float ay = (y < 0.0f) ? -y : y;
    if (ax < 1e-6f && ay < 1e-6f) return 0.0f;
    const bool swap = ay > ax;
    const float t = swap ? (ax / ay) : (ay / ax);
    const float t2 = t * t;
    float a = t * (0.9998660f + t2 * (-0.3302995f + t2 * (0.1801410f + t2 * (-0.0851330f + t2 * 0.0208351f))));
    if (swap) a = 1.5707963f - a;
    if (x < 0.0f) a = 3.1415927f - a;
    if (y < 0.0f) a = -a;
    return a * 57.29578f;
}

// Cuts the menu camera to look from the eye point to the look-at point: writes position and pitch/yaw
// into all menu camera copies, clears the path motion and resets the shot state.
void story_cam_cut_native(float ex, float ey, float ez, float lx, float ly, float lz) {
    const float dx = lx - ex, dy = ly - ey, dz = lz - ez;
    const float n = cam_sqrt_native(dx * dx + dy * dy + dz * dz);
    if (n < 1.0f) return;
    const float h = cam_sqrt_native(dx * dx + dz * dz);
    const float v[6] = { ex, ey, ez, cam_atan2_deg_native(-dy, h), cam_atan2_deg_native(dx, dz), 0.0f };
    const float look[3] = { ex + dx / n * 500.0f, ey + dy / n * 500.0f, ez + dz / n * 500.0f };
    for (u32 k = 0; k < 6u; k++) {
        nm::ptr<f32>(nm::addr::menu_camera)[static_cast<s32>(k)] = v[k];
        nm::ptr<f32>(nm::addr::menu_camera_values)[static_cast<s32>(k)] = v[k];
        nm::ptr<u32>(nm::addr::menu_camera_path_directions)[static_cast<s32>(k)] = 0u;
    }
    auto& cam_mode = nm::state::tier1().camera_mode;
    for (u32 k = 0; k < 3u; k++) {
        cam_mode.menu_eye[k] = v[k];
        cam_mode.menu_target[k] = look[k];
        nm::ptr<f32>(nm::addr::menu_camera_kept_turn)[static_cast<s32>(k)] = v[k];
    }
    nm::menu_camera_fov() = 0x21;
    nm::camera_shot_memory() = -1;
    nm::scene_shot() = 0x100;
    nm::camera_focus_blend() = 0;
}

}  // namespace

// Registers the share export with the overlay system.
void arcade_story_native_register_exports() {}

namespace native {
void bind_story_share(const unsigned int* ptrs) {
    story_bind_impl(ptrs);
}
}  // namespace native

// Takes (and clears) the pending story Titantron video number; 0 when nothing is shared or no pack is
// loaded.
s32 native_story_tron_video() {
    if (!g_shared.load(std::memory_order_acquire)) return 0;
    const s32 v = nm::ref<s32>(g_share.st_tron_v_addr);
    nm::ref<u32>(g_share.st_tron_v_addr) = 0u;
    return static_cast<u32>(nm::ref<u32>(g_share.pk_addr)) != 0u ? v : 0;
}

namespace native {

// func_800DD740 replacement: text for a card/menu text id. Tries the Lumberjack, Survivor and
// story-pack overrides, then the game's direct pointer table, then the text-bank ranges; falls back to
// the empty text.
s32 story_card_text(s32 id) {
    if (g_shared.load(std::memory_order_acquire)) {
        if (const u32 lc = lumberjack_caption_native(id)) return static_cast<s32>(lc);
        if (const u32 sc = survivor_caption_native(id)) return static_cast<s32>(sc);
        if (const u32 o = ours_native(id)) return static_cast<s32>(o);
    }
    if (static_cast<u32>(id - 0xF0CE) < 0xFDu) {
        return nm::ref<s32>(0x800B0000u + static_cast<u32>(id) * 4u + 0x6F58u);
    }
    for (u32 i = 0; i < 15u; i++) {
        const u32 e = nm::addr::story_card_text_entries + i * 6u;
        const s32 first = static_cast<u16>(nm::ref<u16>(e));
        if (id < first || static_cast<s32>(static_cast<u16>(nm::ref<u16>(e + 2u))) < id) continue;
        return static_cast<s32>(static_cast<u32>(native::ui_text_bank_string(static_cast<u16>(nm::ref<u16>(e + 4u)), id - first)));
    }
    return static_cast<s32>(nm::addr::front_end_empty_text);
}

// func_8010CC38 replacement: story scene dialogue text. Story-pack text wins; otherwise the game's own
// string when the id's range matches the current text bank, else the fallback text.
s32 story_scene_text(s32 id) {
    if (g_shared.load(std::memory_order_acquire)) {
        if (const u32 o = ours_native(id)) return static_cast<s32>(rewrite_tron_text_for_stage(o));
    }
    for (s32 i = 0; i < 8; i++) {
        const u32 e = nm::addr::story_scene_text_entries + static_cast<u32>(i) * 6u;
        const s32 first = static_cast<u16>(nm::ref<u16>(e));
        if (id < first || static_cast<s32>(static_cast<u16>(nm::ref<u16>(e + 2u))) < id) continue;
        if (i != static_cast<s32>(static_cast<s16>(nm::story_text_bank()))) break;
        const u32 s = static_cast<u32>(native::ui_scene_text_string(id - first));
        return static_cast<s32>(rewrite_tron_text_for_stage(s));
    }
    return static_cast<s32>(nm::addr::story_scene_text_fallback);
}

// Sets the current story node. With a pack loaded this also starts the run when it was armed, swaps
// out removed wrestlers, resolves the node's cast slots and logs the roles for QA.
void story_set_node(s32 n) {
    nm::story_node() = static_cast<u16>(n);
    nm::story_node_now() = static_cast<s32>(native::story_node_addr(static_cast<u32>(n)));
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (static_cast<u32>(nm::ref<u32>(g_share.pk_addr)) != 0u &&
        static_cast<u32>(nm::ref<u32>(g_share.st_armed_addr)) != 0u) {
        nm::ref<u32>(g_share.st_armed_addr) = 0u;
        nm::ref<u32>(g_share.st_launch_vi_addr) = 0u;
        story_begin_native();
    }
    story_removed_roles_native();
    resolve_slots_native();
    // Synchronize the node's installed custom/imported arena immediately so pre-match cutscenes,
    // Titantron/stage callouts, show openings, entrances, matches, and post-match scenes all use it.
    if (!native::story_in_career_cutscene_mode()) {
        const int xa = native::story_xarena_direct();
        const int32_t prev_pick = arcade_choice_picked_native();
        if (xa >= 10) {
            if (prev_pick != xa) {
                native::arena_choose_direct(xa);
                nm::built_stage() = -1;
            }
            const int32_t v = arcade_choice_venue_native(xa);
            if (v >= 0 && v < 10) nm::venue() = static_cast<u8>(v);
        } else {
            if (prev_pick >= 10) {
                native::arena_choose_direct(-1);
                nm::built_stage() = -1;
            }
            const u32 node_addr = static_cast<u32>(static_cast<s32>(nm::story_node_now()));
            if (node_addr >= RDRAM_MIN && node_addr < RDRAM_MAX) {
                nm::venue() = static_cast<u8>(static_cast<u8>(nm::view::StoryNodeFlagsView(node_addr).value_code()) & 0xFu);
            }
        }
    }
    native::career_arm_node_match(static_cast<u16>(n));
    native::career_autosave_story_node(n, g_share.st_var_addr);
    story_qa_roles_native();
}

// Scene command condition. Pack scene ops (parameter 0xFxxx) run sets, camera cuts, Titantron videos,
// choice stores and latched conditions; other commands keep the game's meaning (scene choice equals,
// or a cast member's id equals). Returns -1 or 0 as the scene script expects.
s32 story_scene_cond(P<void> c_ptr) {
    const nm::view::SceneCommandView cmd(c_ptr);
    const u8 f = cmd.opcode();
    const u16 prm = cmd.word_2();
    const bool ready = g_shared.load(std::memory_order_acquire);
    if (ready && static_cast<u32>(nm::ref<u32>(g_share.pk_addr)) != 0u && (f & 8u) == 0u && (prm & 0xF000u) == 0xF000u) {
        const u32 k = prm & 0xFFFu;
        if (k >= static_cast<u32>(nm::ref<u32>(g_share.pk_xn_addr + 4u * X_SCENEOP))) return 0;
        const u32 r = static_cast<u32>(nm::ref<u32>(g_share.pk_x_addr + 4u * X_SCENEOP)) + 8u * k;
        const u32 kind = nm::ref<u8>(r);
        const u32 n = nm::ref<u8>(r + 1u);
        const u32 first = nm::ref<u16>(r + 2u);
        const u32 a = nm::ref<u16>(r + 4u);
        const u32 dbg = nm::ref<u32>(g_share.dbg_story_scene_addr);
        nm::ref<u32>(g_share.dbg_story_scene_addr) = ((dbg + 1u) & 0xFFFFu) | (dbg & 0xFFFF0000u);
        // Variable sets.
        if (kind == SO_SET) {
            apply_sets_native(first, n);
            return 0;
        }
        // Dynamic actor slot binding for >8 unique Superstars across multi-room cutscenes.
        if (kind == SO_BIND) {
            const s32 slot = static_cast<s32>(n & 7u);
            const s32 part_id = static_cast<s32>(first);
            if (part_id > 0) {
                native::hooks_story_part(part_id, slot);
                const u16 sup = static_cast<u16>(nm::ref<u16>(nm::addr::entrant_ids + static_cast<u32>(slot * 2)) & 0xFFFu);
                const u8 cos = nm::ref<u8>(nm::addr::entrant_costumes + static_cast<u32>(slot));
                const u16 packed = static_cast<u16>(sup | (static_cast<u16>(cos & 3u) << 12));
                nm::ptr<u16>(nm::addr::text_cast_names)[slot] = packed;
                native::gta_fill_match_record_from_superstar(
                    static_cast<s32>(sup), static_cast<s32>(cos),
                    static_cast<s32>(nm::addr::entrant_match_records + static_cast<u32>(slot * 0x114)));
                const u32 part_addr = native::story_part_addr(static_cast<u32>(part_id));
                native::scene_cast_belt_set(slot, static_cast<u8>(nm::ref<u16>(part_addr + 0xAu)));
                native::scene_men_superstar_set(slot, static_cast<s16>(sup));
                native::scene_men_costume_set(slot, static_cast<s16>(cos & 3u));
                native::scene_cast_value_set(slot, 0);
                native::scene_walk_path_set(slot, -1);
                native::scene_stream_restart_set(slot, 1);
                const u32 actors_base = static_cast<u32>(nm::ref<u32>(nm::addr::scene_actors));
                if (actors_base >= RDRAM_MIN && actors_base < RDRAM_MAX) {
                    nm::view::SceneActorView(actors_base + static_cast<u32>(slot) * 0x318u).draw_flags() = 0x80;
                }
                exp_clear_native();
            }
            return 0;
        }
        // Extended 8-slot camera focus mask (mirrors opcode 0x60 for slots 0..7).
        if (kind == SO_CAM_FOCUS) {
            native::cam_reset_shot_memory();
            const u16 focus_mask = static_cast<u16>(n & 0xFFu);
            const s32 cam_arg = static_cast<s32>(first);
            if (cam_arg == 0x008A) {
                native::story_scene_set_speaker_slot(-1);
            } else if (focus_mask != 0u && (focus_mask & (focus_mask - 1u)) == 0u) {
                for (s32 s = 0; s < native::kStorySceneMaxSlots; ++s) {
                    if (focus_mask == static_cast<u16>(1u << s)) {
                        native::story_scene_set_speaker_slot(s);
                        break;
                    }
                }
            }
            nm::scene_shot() = static_cast<s32>(focus_mask & 0xFu);
            native::scene_ext_state().cam_focus_mask = focus_mask;
            nm::camera_focus_blend() = 0;
            nm::scene_shot_camera_arg() = cam_arg;
            return 0;
        }
        // Camera cut to the announce position.
        if (kind == SO_CAM) {
            float xyz[3];
            if (!arcade_announce_where_native(xyz)) return 0;
            story_cam_cut_native(xyz[0], xyz[1] + 110.0f, xyz[2] + 330.0f, xyz[0], xyz[1] + 104.0f, xyz[2]);
            return -1;
        }
        // Titantron: bit 0x80 turns it off; bit 0x100 activates live backstage 3D model camera on
        // the actor slots in `first` (`n` = temporary actor bits to hide again on turn-off).
        // Legacy pre-built packs lacking 0x100 are also promoted to live 3D backstage mode for cast slots 0..7.
        if (kind == SO_TRON && (a & 0x80u) != 0u) {
            if (n != 0u) g_saved_tron_temp_mask |= n;
            tron_story_native(0);
            return 0;
        }
        const bool is_live_tron = (kind == SO_TRON) && ((a & 0x200u) == 0u) && ((a & 0x100u) != 0u || (a & 7u) < 8u);
        if (is_live_tron) {
            u32 live_mask = ((a & 0x100u) != 0u) ? (first & 0xFFu) : (1u << (a & 7u));
            u32 temp_mask = ((a & 0x100u) != 0u) ? (n & 0xFFu) : 0u;
            if ((a & 0x100u) == 0u) {
                const u16 onscreen = static_cast<u16>(nm::scene_onscreen_mask());
                if ((onscreen & live_mask) == 0u) {
                    nm::scene_onscreen_mask() = static_cast<u16>(onscreen | live_mask);
                    temp_mask |= live_mask;
                }
            }
            if (live_mask != 0u) {
                // Save original placement per-slot (not only when mask==0) so consecutive speaker swaps restore cleanly.
                for (u32 s = 0; s < static_cast<u32>(native::kStorySceneMaxSlots); s++) {
                    if (((live_mask >> s) & 1u) == 0u) continue;
                    if (((g_saved_tron_mask >> s) & 1u) != 0u) continue;
                    const auto pl = native::scene_place_get(static_cast<s32>(s));
                    g_saved_tron_place[s] = { pl.x, pl.y, pl.z, pl.facing };
                    g_saved_tron_mask |= (1u << s);
                }
                g_saved_tron_temp_mask |= temp_mask;
                int count = 0;
                for (u32 s = 0; s < static_cast<u32>(native::kStorySceneMaxSlots); s++) if ((live_mask >> s) & 1u) count++;

                const s32 arena = story_arena_now_native();
                float xyz[3], sw = 0.0f;
                const bool has_screen = arcade_view::arena_screen_bounds(xyz, &sw) || tron_screen_place_native(arena, xyz, &sw);

                if ((a & 0x40u) != 0u && (a & 0x400u) == 0u) {
                    // On stage without explicit tron_mode="stage", the Titantron is already visible behind the actors: enable live backstage feed if screen exists.
                    if (has_screen) {
                        constexpr float kBackstageZ = -3200.0f;
                        constexpr float kSpacing = 88.0f;
                        const u32 actors_base = static_cast<u32>(nm::ref<u32>(nm::addr::scene_actors));
                        int idx = 0;
                        for (u32 s = 0; s < static_cast<u32>(native::kStorySceneMaxSlots); s++) {
                            if (((live_mask >> s) & 1u) == 0u) continue;
                            const float px = (static_cast<float>(idx) - 0.5f * static_cast<float>(count - 1)) * kSpacing;
                            s32 yaw = 0;
                            if (count > 1) {
                                const float norm = (static_cast<float>(idx) - 0.5f * static_cast<float>(count - 1));
                                yaw = static_cast<s32>(-norm * 128.0f) & 0xFFF;
                            }
                            native::scene_place_set(static_cast<s32>(s), { px, 0.0f, kBackstageZ, yaw });
                            if (actors_base >= RDRAM_MIN && actors_base < RDRAM_MAX) {
                                const auto act = nm::view::SceneActorView(actors_base + s * 0x318u);
                                act.x() = px; act.y() = 0.0f; act.z() = kBackstageZ; act.facing() = yaw;
                            }
                            idx++;
                        }
                        native::tron_story_live_set(live_mask, arena);
                    }
                    return -1;
                }

                // Decide stage vs Titantron presentation:
                // - Without a usable Titantron screen: ALWAYS appear physically on the entrance stage.
                // - Explicit "tron_mode": "stage" (bit 0x400): ALWAYS appear on the entrance stage.
                // - Career Mode: passes its ~50/50 choice via story_stage_promo_mode().
                // - Custom Story with "tron_mode": "live" and a Titantron screen: deterministically use Titantron!
                bool use_stage = !has_screen || ((a & 0x400u) != 0u);
                if (!use_stage) {
                    if (native::story_in_career_cutscene_mode()) {
                        use_stage = native::story_stage_promo_mode();
                    } else if (g_stage_promo_active_now) {
                        use_stage = true;
                    } else {
                        use_stage = false;
                    }
                }

                if (!use_stage && has_screen) {
                    g_stage_promo_active_now = false;
                    constexpr float kBackstageZ = -3200.0f;
                    constexpr float kSpacing = 88.0f;
                    const u32 actors_base = static_cast<u32>(nm::ref<u32>(nm::addr::scene_actors));
                    int idx = 0;
                    for (u32 s = 0; s < static_cast<u32>(native::kStorySceneMaxSlots); s++) {
                        if (((live_mask >> s) & 1u) == 0u) continue;
                        const float px = (static_cast<float>(idx) - 0.5f * static_cast<float>(count - 1)) * kSpacing;
                        s32 yaw = 0;
                        if (count > 1) {
                            const float norm = (static_cast<float>(idx) - 0.5f * static_cast<float>(count - 1));
                            yaw = static_cast<s32>(-norm * 128.0f) & 0xFFF;
                        }
                        native::scene_place_set(static_cast<s32>(s), { px, 0.0f, kBackstageZ, yaw });
                        if (actors_base >= RDRAM_MIN && actors_base < RDRAM_MAX) {
                            const auto act = nm::view::SceneActorView(actors_base + s * 0x318u);
                            act.x() = px; act.y() = 0.0f; act.z() = kBackstageZ; act.facing() = yaw;
                        }
                        idx++;
                    }
                    const float d = sw * 1.45f;
                    native::tron_story_live_set(live_mask, arena);
                    story_cam_cut_native(xyz[0] - xyz[0] * 0.20f, xyz[1] - d * 0.08f, xyz[2] - d, xyz[0], xyz[1], xyz[2]);
                } else {
                    // Stage-based cinematic presentation: place speaker(s) physically on the arena's entrance stage.
                    // In Career Mode stage cinematics, if a valet/companion was also placed on stage in the scene
                    // cast (onscreen_mask), keep them standing beside the speaker on stage too!
                    u32 stage_mask = live_mask;
                    int stage_count = count;
                    if (native::story_in_career_cutscene_mode()) {
                        const u32 onscr = static_cast<u32>(static_cast<u16>(nm::scene_onscreen_mask()));
                        for (u32 s = 0; s < static_cast<u32>(native::kStorySceneMaxSlots); ++s) {
                            const u32 bit = 1u << s;
                            if ((onscr & bit) != 0u && (stage_mask & bit) == 0u) {
                                stage_mask |= bit;
                                stage_count++;
                            }
                        }
                    }
                    g_stage_promo_active_now = true;
                    native::tron_story_live_clear();
                    float eye[3]{}, look[3]{};
                    place_actors_on_stage_native(stage_mask, stage_count, eye, look);
                    story_cam_cut_native(eye[0], eye[1], eye[2], look[0], look[1], look[2]);
                }
                return -1;
            }
        }
        if (kind == SO_TRON && (a & 0x40u) != 0u) {
            const u16 w = nm::ptr<u16>(nm::addr::text_cast_names)[static_cast<s32>(a & 7u)];
            const s32 v = (w & 0xFFFu) ? static_cast<s32>(native::misc_entrance_video(w & 0xFFFu, static_cast<s32>((w >> 12) & 3u))) : 0;
            tron_story_native(v > 0 ? v : 0);
            return -1;
        }
        if (kind == SO_TRON) {
            const u16 w = nm::ptr<u16>(nm::addr::text_cast_names)[static_cast<s32>(a & 7u)];
            const s32 v = (w & 0xFFFu) ? static_cast<s32>(native::misc_entrance_video(w & 0xFFFu, static_cast<s32>((w >> 12) & 3u))) : 0;
            float xyz[3], sw = 0.0f;
            const s32 arena = story_arena_now_native();
            const bool has_screen = arcade_view::arena_screen_bounds(xyz, &sw) || tron_screen_place_native(arena, xyz, &sw);
            if (v > 0 && has_screen) {
                const float d = sw * 1.5f;
                tron_story_native(v);
                nm::ref<s32>(g_share.story_a_addr) = arena;
                story_cam_cut_native(xyz[0] - xyz[0] * 0.25f, xyz[1] - d * 0.10f, xyz[2] - d, xyz[0], xyz[1], xyz[2]);
                return -1;
            }
            if (!has_screen && (a & 7u) < static_cast<u32>(native::kStorySceneMaxSlots)) {
                const u32 slot = a & 7u;
                const u32 mask = 1u << slot;
                const u16 onscreen = static_cast<u16>(nm::scene_onscreen_mask());
                if ((onscreen & mask) == 0u) {
                    nm::scene_onscreen_mask() = static_cast<u16>(onscreen | mask);
                    g_saved_tron_temp_mask |= mask;
                }
                if (((g_saved_tron_mask >> slot) & 1u) == 0u) {
                    const auto pl = native::scene_place_get(static_cast<s32>(slot));
                    g_saved_tron_place[slot] = { pl.x, pl.y, pl.z, pl.facing };
                    g_saved_tron_mask |= mask;
                }
                g_stage_promo_active_now = true;
                native::tron_story_live_clear();
                float eye[3]{}, look[3]{};
                place_actors_on_stage_native(mask, 1, eye, look);
                story_cam_cut_native(eye[0], eye[1], eye[2], look[0], look[1], look[2]);
                return -1;
            }
            const s32 tv = v > 0 ? v : 0;
            nm::ref<s32>(g_share.st_tron_v_addr) = tv;
            return tv ? 0 : -1;
        }
        // Store the scene choice (plus one) in a variable.
        if (kind == SO_STORE) {
            native::career_var_set(a, static_cast<int64_t>(static_cast<u8>(nm::scene_choice())) + 1, g_share.st_var_addr);
            return 0;
        }
        // Condition: use the latched result when flagged, else evaluate and latch it.
        if (kind != SO_COND) return 0;
        s32 v = 0;
        if (f & 4u) {
            v = (static_cast<u8>(nm::ref<u8>(g_share.so_latch_addr + (k >> 3))) >> (k & 7u)) & 1;
        } else {
            v = run_conds_native(first, n, true, false, 0);
            const u32 ba = g_share.so_latch_addr + (k >> 3);
            const u8 cur = nm::ref<u8>(ba);
            nm::ref<u8>(ba) = v ? static_cast<u8>(cur | (1u << (k & 7u)))
                                : static_cast<u8>(cur & ~(1u << (k & 7u)));
            const u32 d2 = nm::ref<u32>(g_share.dbg_story_scene_addr);
            nm::ref<u32>(g_share.dbg_story_scene_addr) =
                (d2 & 0xFFFFu) | (static_cast<u32>(v & 1) << 16) | ((k & 0xFFFu) << 20);
        }
        return (f & 1u) ? (v ? 0 : -1) : (v ? -1 : 0);
    }
    // Stock commands: compare the scene choice, or one cast id, with the parameter.
    s32 hit = 0;
    if (f & 8u) {
        hit = (static_cast<u8>(nm::scene_choice()) == prm) ? -1 : 0;
    } else {
        const u32 top = prm & 0xF000u;
        const u16 v = (top == 0u) ? static_cast<u16>(nm::story_champion())
                    : (top == 0x1000u) ? static_cast<u16>(nm::story_participant())
                    : static_cast<u16>(nm::ref<u16>(nm::addr::text_cast_names + ((top - 0x2000u) >> 11)));
        if (v == (prm & 0xFFFu)) hit = -1;
    }
    if (hit) return (f & 1u) ? 0 : -1;
    return (f & 1u) ? -1 : 0;
}

// Picks the story branch after a match and returns its 8-byte record. Records the match rating (or
// Rumble history), then either walks the game's own branch list or, with a pack loaded, takes the
// first pack branch whose game mask and conditions hold, applies its sets and fills the shared result
// record (effect, money, next node, scene). A branch with no next node retries the current node while
// retries remain.
u32 story_branch(void) {
    const u32 node = static_cast<u32>(static_cast<s32>(nm::story_node_now()));
    const u32 first = nm::ref<u16>(node + 8u);
    const u32 hist = nm::addr::story_chapter + 0x3Eu + static_cast<u32>(static_cast<u8>(nm::story_chapter())) * 10u;
    const s32 rating = native::ssd_story_match_rating();
    if ((static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kRoyalRumble) != 0u) {
        native::ama_record_rumble_history(hist);
    } else {
        nm::ref<u8>(hist + 9u) = static_cast<u8>(rating);
    }
    const bool ready = g_shared.load(std::memory_order_acquire);
    const u32 pk = ready ? static_cast<u32>(nm::ref<u32>(g_share.pk_addr)) : 0u;
    // No pack: the game's branch table decides.
    if (!pk) {
        u32 r = nm::addr::story_branches + first * 8u;
        for (; static_cast<u8>(nm::ref<u8>(r)) != 0u; r += 8u) {
            const u32 cond_mask = nm::ptr<u32>(nm::addr::story_branch_cond_table)[static_cast<s32>(static_cast<u8>(nm::ref<u8>(r)))];
            if (game_cond_native(cond_mask, rating)) {
                return r;
            }
        }
        return r;
    }
    // Pack: remember the three basic result bits, then test each branch in order.
    const u32 st_res = (game_cond_native(1u, rating) ? 1u : 0u) |
                       (game_cond_native(2u, rating) ? 2u : 0u) |
                       (game_cond_native(4u, rating) ? 4u : 0u);
    nm::ref<u32>(g_share.st_res_addr) = st_res;
    const u32 ph = nm::ref<u32>(g_share.ph_addr);
    const u32 n_branches = nm::ref<u16>(ph + PH_N_BRANCHES);
    const u32 n_scenes = nm::ref<u16>(ph + PH_N_SCENES);
    const u32 n_cmds = nm::ref<u16>(ph + PH_N_CMDS);
    const u32 pk_branches = nm::ref<u32>(g_share.pk_branches_addr);
    const u32 pk_scenes = nm::ref<u32>(g_share.pk_scenes_addr);
    const u32 pk_cmds = nm::ref<u32>(g_share.pk_cmds_addr);
    const u32 sb_size = g_share.sbranch_size;
    const u32 rec = g_share.st_rec_addr;

    for (u32 i = first; i < n_branches; i++) {
        const u32 b = pk_branches + sb_size * i;
        const u32 game_mask  = nm::ref<u32>(b + 0u);
        const u16 cond_first = nm::ref<u16>(b + 4u);
        const u8  cond_n     = nm::ref<u8>(b + 6u);
        const u8  effect     = nm::ref<u8>(b + 7u);
        const u16 money      = nm::ref<u16>(b + 8u);
        const u16 b_next     = nm::ref<u16>(b + 10u);
        const u16 b_scene    = nm::ref<u16>(b + 12u);
        const u16 set_first  = nm::ref<u16>(b + 14u);
        const u8  set_n      = nm::ref<u8>(b + 16u);
        const u8  flags      = nm::ref<u8>(b + 17u);
        const bool last = (game_mask == 0u && cond_n == 0u);
        const s32 gok = (!last && game_mask != 0u) ? game_cond_native(game_mask, rating) : 1;
        if (!last && game_mask != 0u && !gok) continue;
        if (!last && !run_conds_native(cond_first, cond_n, (flags & 1u) != 0u, true, rating)) continue;
        apply_sets_native(set_first, set_n);
        nm::ref<u32>(g_share.dbg_story_branch_addr) = i;
        native::career_on_story_match_end(nm::story_node(), (st_res & 1u) != 0u, (st_res & 3u) == 0u, b_next);
        // No explicit scene: point the victory scene at the end of the node's scene commands.
        if (b_scene == 0u) {
            const u32 sc = nm::ref<u16>(node + 2u);
            if (sc != 0u && sc <= n_scenes) {
                u32 q = nm::ref<u16>(pk_scenes + 6u * (sc - 1u) + 2u);
                while (q < n_cmds && static_cast<u8>(nm::ref<u8>(pk_cmds + 4u * q)) != 0u) q++;
                if (q < n_cmds) nm::story_scene_victory_scene() = static_cast<u16>(q);
            }
        }
        nm::ref<u8>(rec + 0u) = 1u;
        nm::ref<u8>(rec + 1u) = effect;
        nm::ref<u16>(rec + 2u) = money;
        // Next node 0 means "retry this node" until the node's retry allowance is used up.
        u16 nx = b_next;
        if (nx == 0u) {
            const u16 cur = nm::story_node();
            if (static_cast<u16>(nm::ref<u16>(g_share.st_retry_node_addr)) != cur) {
                nm::ref<u16>(g_share.st_retry_node_addr) = cur;
                nm::ref<u16>(g_share.st_retries_addr) = 0u;
            }
            const u16 retries = nm::ref<u16>(g_share.st_retries_addr);
            if (retries < (static_cast<u8>(nm::view::StoryNodeFlagsView(node).retry_byte()) & 0xFu)) {
                nm::ref<u16>(g_share.st_retries_addr) = static_cast<u16>(retries + 1u);
                nx = cur;
            } else {
                nm::story_retries_used() = 0xFFu;
            }
        } else {
            nm::ref<u16>(g_share.st_retry_node_addr) = 0u;
        }
        nm::ref<u16>(rec + 4u) = nx;
        nm::ref<u16>(rec + 6u) = b_scene;
        return rec;
    }
    for (u32 k = 0; k < 8u; k++) nm::ref<u8>(rec + k) = 0u;
    return rec;
}

// Match-end check for one wrestler flag mask (count-out, foul and similar events). Maps the mask to a
// finish event code, then for the wrestlers carrying the flag clears it and ends the match, awards a
// fall or records an elimination as that event requires. Returns 1 when the match was decided.
s32 story_count_out_check(s32 arg0) {
    s32 winners[2];
    s32 losers[3];

    // Translate the flag mask into the finish event code.
    const s32 slot_count = nm_slot_count();
    const s32 flag_mask = arg0 & 0xFFFF;
    s32 event_code = 0;
    if (flag_mask == 8)          event_code = 0x4000;
    if (flag_mask == 0x40)       event_code = 0x10000;
    if (flag_mask == 0x20)       event_code = 0x2000;
    if (flag_mask == 0x1000)     event_code = 0x02000000;
    if (flag_mask == 0x10)       event_code = 0x80000;
    if (flag_mask == 0x100)      event_code = 0x800;
    if (flag_mask == 0x200)      event_code = static_cast<s32>(nm::consts::MatchResultBits::kDecisionRequest800000);
    if (flag_mask == 0x400)      event_code = 0x20000;
    if (flag_mask == 0x800)      event_code = 0x40000;

    // Event 0x800: the first flagged wrestler is declared the winner outright.
    if (event_code == 0x800) {
        for (s32 dq_slot_idx = 0; dq_slot_idx < slot_count; ++dq_slot_idx) {
            const auto w = wrestler_of(dq_slot_idx);
            const s32 dq_flags = static_cast<u16>(w.match_flags());
            if ((arg0 & dq_flags) != 0) {
                const s32 dq_finish_code = event_code | static_cast<s32>(nm::consts::MatchResultBits::kArchiveRecords);
                w.match_flags() = static_cast<u16>(dq_flags & ~arg0);
                winners[0] = dq_slot_idx;
                winners[1] = nm::consts::Slots::kNoSlot;
                losers[0] = nm::consts::Slots::kNoSlot;
                losers[1] = nm::consts::Slots::kNoSlot;
                losers[2] = nm::consts::Slots::kNoSlot;
                native::crowd_match_end_native(winners, losers, dq_finish_code, 0);
                return 1;
            }
        }
        return 0;
    }

    // Event 0x80000: wait until no wrestler under control flag 0x10 can still act, then tally the
    // result, end the match against each flagged wrestler and ask for the match decision.
    if (event_code == 0x80000) {
        bool co_any_flagged = false;
        for (s32 i = 0; i < slot_count; ++i) {
            const s32 f = static_cast<u16>(wrestler_of(i).match_flags());
            if ((arg0 & f) != 0) {
                co_any_flagged = true;
                break;
            }
        }
        if (!co_any_flagged) {
            return 0;
        }

        // Hold the decision while such a wrestler is still active.
        for (s32 i = 0; i < slot_count; ++i) {
            const auto w = wrestler_of(i);
            const u8 ctrl_flags = w.control_flags();
            if ((ctrl_flags & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0u) {
                const u16 mflags = w.match_flags();
                if ((mflags & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u) {
                    const u16 area_bits = w.area_bits();
                    if ((area_bits & nm::consts::WrestlerFlags::AreaBits::kSideAMask) == 0u) {
                        const u8 state_byte = w.run_in_bits();
                        if ((state_byte & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) == 0u) {
                            const s32 action_id = w.state();
                            if (action_id != static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn) && (mflags & 0x10u) == 0u) {
                                return 0;
                            }
                        }
                    } else {
                        const s32 sub_state = static_cast<u8>(w.end_level());
                        if (sub_state == 2) {
                            return 0;
                        }
                    }
                }
            }
        }

        // Tally the result for every flagged wrestler against his linked opponent.
        for (s32 i = 0; i < slot_count; ++i) {
            const auto w = wrestler_of(i);
            const s32 f = static_cast<u16>(w.match_flags());
            if ((arg0 & f) != 0) {
                const s32 opp = w.link_slot();
                winners[0] = opp;
                winners[1] = nm::consts::Slots::kNoSlot;
                losers[0] = i;
                losers[1] = nm::consts::Slots::kNoSlot;
                losers[2] = nm::consts::Slots::kNoSlot;
                native::gwm_tally_match_result_native(winners, losers, event_code);
            }
        }

        // Clear the flags and end the match for each; losing slot 0 under the slot-0 rules forces the
        // end.
        s32 co_last_slot = nm::consts::Slots::kNoSlot;
        s32 co_force_end = 0;
        for (s32 i = 0; i < slot_count; ++i) {
            const auto w = wrestler_of(i);
            const u32 co_raw_flags = static_cast<u16>(w.match_flags());
            if ((static_cast<u32>(arg0) & co_raw_flags) != 0u) {
                w.flags_90() = static_cast<u16>(co_raw_flags);
                w.match_flags() = static_cast<u16>(static_cast<u16>(w.match_flags()) & ~static_cast<u32>(arg0));
                const s32 co_opp_slot = w.link_slot();
                winners[0] = co_opp_slot;
                winners[1] = nm::consts::Slots::kNoSlot;
                losers[0] = i;
                losers[1] = nm::consts::Slots::kNoSlot;
                losers[2] = nm::consts::Slots::kNoSlot;
                native::crowd_match_end_native(winners, losers, event_code, 0);
                const u32 mflags_now = static_cast<u32>(static_cast<s32>(nm::match_flags()));
                co_last_slot = i;
                const bool elim_p0_end = ((mflags_now & nm::consts::MatchFlags::kEntrantRotation) != 0u) &&
                                         ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u) &&
                                         (i == 0);
                const bool flag_p0_end = ((mflags_now & nm::consts::MatchFlags::kBit400000) != 0u) && (i == 0);
                if (elim_p0_end || flag_p0_end) {
                    co_force_end = 1;
                }
            }
        }

        if (co_last_slot == nm::consts::Slots::kNoSlot) {
            return 0;
        }
        if ((co_force_end == 1) || (native::rumble_elim_check(co_last_slot) != 0)) {
            const s32 co_decision_ret = g_shared.load(std::memory_order_acquire)
                ? native::story_co_call(0x80000u, co_force_end)
                : native::nm_match_decision(0x80000, co_force_end);
            if (co_decision_ret == 1) {
                native::aud_play_menu_sound(1);
            }
            return co_decision_ret;
        }
        return 0;
    }

    // Event 0x800000: any flagged wrestler ends the match at once.
    if (event_code == static_cast<s32>(nm::consts::MatchResultBits::kDecisionRequest800000)) {
        for (s32 i = 0; i < slot_count; ++i) {
            const s32 ko_flags = static_cast<u16>(wrestler_of(i).match_flags());
            if ((arg0 & ko_flags) != 0) {
                (void)native::nm_match_decision(static_cast<s32>(nm::consts::MatchResultBits::kDecisionRequest800000), 0);
                native::aud_play_menu_sound(1);
                return 1;
            }
        }
        return 0;
    }

    // All other events: the winner is the fouled or targeted slot; under falls rules a fall is
    // awarded, otherwise the loser is eliminated and the match ends once the elimination check says
    // so.
    for (s32 slot_idx = 0; slot_idx < slot_count; ++slot_idx) {
        const auto w = wrestler_of(slot_idx);
        const u32 raw_flags = static_cast<u16>(w.match_flags());
        if ((static_cast<u32>(arg0) & raw_flags) != 0u) {
            w.flags_90() = static_cast<u16>(raw_flags);
            w.match_flags() = static_cast<u16>(static_cast<u16>(w.match_flags()) & ~static_cast<u32>(arg0));
            const s32 win_slot = (event_code == 0x20000) ? static_cast<s32>(w.fouled_slot()) : static_cast<s32>(w.link_slot());
            if ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kFallsRule) != 0u) {
                if (event_code == 0x20000) {
                    native::eng_award_fall(P<void>(0u), win_slot);
                } else {
                    w.match_flags() |= nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated;
                    native::eng_award_fall(w.ptr(), win_slot);
                }
            } else {
                winners[0] = win_slot;
                winners[1] = nm::consts::Slots::kNoSlot;
                losers[0] = slot_idx;
                losers[1] = nm::consts::Slots::kNoSlot;
                losers[2] = nm::consts::Slots::kNoSlot;
                if (native::rumble_elim_check(slot_idx) != 0) {
                    const s32 finish_flags = event_code | static_cast<s32>(nm::consts::MatchResultBits::kArchiveRecords);
                    native::crowd_match_end_native(winners, losers, finish_flags, 1);
                    if (event_code != 0x02000000) {
                        native::gam_start_finish_replay(win_slot, slot_idx, static_cast<u32>(event_code));
                    }
                    return 1;
                }
                native::crowd_match_end_native(winners, losers, event_code, 1);
            }
        }
    }
    return 0;
}
}  // namespace native
