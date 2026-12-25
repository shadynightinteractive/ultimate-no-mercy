// native_tron.cpp -- native Titantron video/hard-camera pipeline & screen panel patcher migrated from mod/src/tron.c.
//
// Builds the hard-camera display list & matrices, patches arena screen materials/UVs, composes masked screens,
// drives entrance Titantron videos & folder media hooks, and clears the native depth buffer for announcers/HD.
#include "native_tron.h"
#include "native_hiac.h"
#include "native_story_scene_slots.h"
#include "native_logic_core.h"

int32_t arcade_choice_current_native(uint8_t venue_byte);

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "lift_bases.h"
#include "lift_call.h"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "native_fullent_plan.h"
#include "nm_views.h"
#include "native_hd.h"
#include "native_roster.h"
#include "../six_layout.h"
#include "../wwe13/wwe13_wrestler.h"

namespace arcade_view {
void set_tron(uint32_t vp, uint32_t items);
bool arena_has_screens();
}  // namespace arcade_view

int32_t arcade_entrance_media_native(int32_t id, int32_t variant, int32_t on);
bool arcade_media_pre_entrance_active();
uint32_t arcade_announce_owner_native(uint32_t node);
int32_t arcade_announce_free_native();
int32_t arcade_announce_zbuf_wanted_native();
uint32_t arcade_announce_zdl_orig_native(uint32_t dl);

namespace native {
s32 media_tron_frame_direct(s32 v, s32 k, u32 dest, s32 rom, s32* time_out);
s32 media_entrance_song_plays_direct(u32 id, s32 c);
void close_scene_build(s32 arg0, s32 arg1, P<void> arg2);
void close_scene_rebuild(u32 arg0, s32 arg1, P<void> arg2);
void close_scene_free(void);
void close_scene_show(s32 arg0);
}

namespace {

constexpr u32 GAME_RAM_TOP     = nm::consts::Memory::kReadableEnd;
constexpr u32 NM_SLOTS_CAP     = static_cast<u32>(nm::consts::Slots::kMaxWideSlots);
constexpr u32 kBoneWorldMtxOff = 0x5Cu;
constexpr s16 kEntranceScreen  = static_cast<s16>(nm::consts::MenuScreenId::kEntrance);

// Strips the segment bits to obtain a physical RDRAM address.
inline u32 phys_addr(u32 a) { return a & nm::consts::Memory::kPhysicalMask; }
// True when `p` lies inside the emulated game RAM window.
inline bool is_game_ptr(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < GAME_RAM_TOP; }
// Appends one two-word F3DEX2 display-list command at `o` and advances `o`.
inline void emit_gfx(u32& o, u32 a, u32 b) {
    const nm::view::GfxView cmd(o);
    cmd.w0_u() = a;
    cmd.w1_u() = b;
    o += nm::view::GfxView::kStride;
}

constexpr u32 SIXA_80091CC0    = nm::addr::model_slot_bones;
constexpr u32 ANN_ZBUF         = 0x80700000u;

constexpr u32 TRON_IMG         = 0x806C0000u;
constexpr u32 TRON_IMG_BYTES   = 0x4000u;
constexpr u32 TRON_W           = 64u;
constexpr u32 TRON_H           = 32u;
constexpr u32 TRON_MASKED      = TRON_IMG + TRON_IMG_BYTES;
constexpr u32 TRON_FRAME       = nm::addr::tron_frame;
constexpr u32 TRON_FRAME_B     = nm::addr::tron_frame_b;
constexpr u32 PANEL_COPY       = nm::addr::panel_copy;
constexpr u32 PANEL_COPY_BYTES = 0x400u;
constexpr u32 TRON_MX          = 6u;
constexpr u32 TRON_MY          = 10u;
constexpr u32 IN_X0            = TRON_W * 4u * TRON_MX / 100u;
constexpr u32 IN_X1            = TRON_W * 4u - IN_X0;
constexpr u32 IN_Y0            = TRON_H * 4u * TRON_MY / 100u;
constexpr u32 IN_Y1            = TRON_H * 4u - IN_Y0;

constexpr u32 HC_MTX           = 0x80680000u;
constexpr u32 HC_MTX_N         = 1024u;
constexpr u32 HC_DL            = 0x806A0000u;
constexpr u32 HC_DL_BYTES      = 0xC000u;
constexpr u32 HC_VPORT         = nm::addr::hc_vport;
constexpr u32 HC_VPORT_IN      = HC_VPORT + 0x10u;
constexpr int HC_ITEMS         = 640;
constexpr float HC_COT         = 3.7320508f;
constexpr float HC_NEAR        = 16.0f;
constexpr float HC_FAR         = 32768.0f;
constexpr u32 MASK_BYTES       = 0x300u;
constexpr u32 VID_DL           = nm::addr::vid_dl;
constexpr u32 VID_DL_BYTES     = 0x1000u;
constexpr int SIDED_N          = 512;

constexpr u8 TP_FRAMED = 1u;
constexpr u8 TP_TWIN   = 2u;
constexpr u8 TP_ANIM   = 4u;
constexpr u8 TP_MASK   = 8u;
constexpr int PATCH_MAX  = 12;
constexpr u32 PATCH_CMDS = 16u;
constexpr u32 PATCH_VTX  = 32u;

constexpr int TM_NONE  = 0;
constexpr int TM_LIVE  = 1;
constexpr int TM_VIDEO = 2;
constexpr int NATIVE_THEME = 1;
constexpr int NATIVE_VIDEO = 2;

struct TronPanel {
    u8 venue;
    s16 gx0, gx1, gy0, gy1;
    u32 sig0, sig1;
    u8 framed;
};

struct TronShare {
    u32 tron_live_addr;
    u32 tron_screens_addr;
    u32 dbg_tron_addr;
    u32 dbg_tron_any_addr;
    u32 dbg_zclears_addr;
    u32 dbg_zfill_addr;
    u32 tron_v_addr;
    u32 vid_k_addr;
    u32 vid_left_addr;
    u32 vid_ready_addr;
    u32 music_on_addr;
    u32 native_bits_addr;
    u32 ring_song_bits_addr;
    u32 tron_stop_fade_addr;
    u32 story_v_addr;
    u32 story_a_addr;
    u32 hc_vp_all_addr;
    u32 hc_vp_in_addr;
    u32 hc_item_of_addr;
    u32 panels_addr;
    u32 panels_count;
    u32 scratch_t_addr;  // 4 bytes in RDRAM for media_tron_frame(&t)
    u32 fn_arena_current;
    u32 fn_roster_folder_number;
    u32 fn_arcade_entrant_video;
    u32 fn_media_entrance_song_plays;
    u32 fn_media_tron_frame;
};

TronShare g_sh{};
bool g_sh_ready = false;

// True if `a` lies inside the (extended) guest RAM range used by the mod.
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < GAME_RAM_TOP; }

// Shared RDRAM state accessors (keeps native_media.cpp, native_story.cpp, logic.c in lockstep):
inline Ref<s32> tron_live()        { return nm::ref<s32>(g_sh.tron_live_addr); }
inline Ref<s32> tron_screens()     { return nm::ref<s32>(g_sh.tron_screens_addr); }
inline Ref<u32> dbg_tron_at(u32 i) { return nm::ref<u32>(g_sh.dbg_tron_addr + 4u * i); }
inline Ref<u32> dbg_tron_any()     { return nm::ref<u32>(g_sh.dbg_tron_any_addr); }
inline Ref<u32> dbg_zclears()      { return nm::ref<u32>(g_sh.dbg_zclears_addr); }
inline Ref<u32> dbg_zfill()        { return nm::ref<u32>(g_sh.dbg_zfill_addr); }
inline Ref<s32> tron_v()           { return nm::ref<s32>(g_sh.tron_v_addr); }
inline Ref<s32> vid_k()            { return nm::ref<s32>(g_sh.vid_k_addr); }
inline Ref<s32> vid_left()         { return nm::ref<s32>(g_sh.vid_left_addr); }
inline Ref<s32> vid_ready()        { return nm::ref<s32>(g_sh.vid_ready_addr); }
inline Ref<s32> music_on()         { return nm::ref<s32>(g_sh.music_on_addr); }
inline Ref<s32> native_bits()      { return nm::ref<s32>(g_sh.native_bits_addr); }
inline Ref<s32> ring_song_bits()   { return nm::ref<s32>(g_sh.ring_song_bits_addr); }
inline Ref<s32> tron_stop_fade()   { return nm::ref<s32>(g_sh.tron_stop_fade_addr); }
inline Ref<s32> story_v()          { return nm::ref<s32>(g_sh.story_v_addr); }
inline Ref<s16> story_a()          { return nm::ref<s16>(g_sh.story_a_addr); }

// Mod callback helpers:
// Index of the arena currently in use, resolved from the match venue byte.
int call_arena_current() {
    return static_cast<int>(arcade_choice_current_native(static_cast<u8>(nm::match_venue())));
}

// Roster folder number for a wrestler id.
u32 call_roster_folder_number(u32 id) {
    return native::roster_folder_number(id);
}

// Video id chosen for the entering wrestler.
s32 call_arcade_entrant_video() {
    return native::logic_entrant_video();
}

// Non-zero if the wrestler's own entrance song plays for this costume.
int call_media_entrance_song_plays(u32 id, s32 costume) {
    return static_cast<int>(native::media_entrance_song_plays_direct(id, costume));
}

// Decodes frame `frame` of `video` into the guest buffer at `dst`; writes the frame's hold
// time to `out_t` and returns 1 on success.
int call_media_tron_frame(s32 video, int frame, u32 dst, int fast, int* out_t) {
    s32 t = 0;
    const s32 r = native::media_tron_frame_direct(video, frame, dst, fast, &t);
    if (out_t) *out_t = static_cast<int>(t);
    return static_cast<int>(r);
}

// Reads one 24-byte screen-panel definition (venue, bounds, texture signature, flags).
inline TronPanel read_panel(u32 idx) {
    const u32 a = g_sh.panels_addr + 24u * idx;
    TronPanel p{};
    p.venue  = nm::ref<u8>(a + 0u);
    p.gx0    = nm::ref<s16>(a + 2u);
    p.gx1    = nm::ref<s16>(a + 4u);
    p.gy0    = nm::ref<s16>(a + 6u);
    p.gy1    = nm::ref<s16>(a + 8u);
    p.sig0   = nm::ref<u32>(a + 12u);
    p.sig1   = nm::ref<u32>(a + 16u);
    p.framed = nm::ref<u8>(a + 20u);
    return p;
}

// Local runtime state:
u32 scene_head = 0u;
s32 layer_first = 0, layer_next = 0, layer_slot = 0, layer_n = 0;
u32 frame_pic = 0u;
s32 last_first = 0, last_first_was = 0;

struct Patch {
    u32 mat = 0u;
    u32 orig[PATCH_CMDS * 2]{};
    u32 cmd[PATCH_CMDS * 2]{};
    u32 n = 0u, settimg = 0u, vtx = 0u, nv = 0u, v0 = 0u, geo = 0u;
    u8 framed = 0u, applied = 0u;
    TronPanel pp{};
    u32 st[PATCH_VTX]{}, rgba[PATCH_VTX]{};
    u32 pin_node = 0u, pin_dl = 0u;
};
Patch patch[PATCH_MAX]{};
int img_passes = 0, img_ready = 0;
u32 seen_mask = 0u, seen_last = 0u;
int n_patch = 0;
u32 shown_img = 0u;
u32 seg_base[nm::consts::Memory::kSegmentCount]{};
int tron_framed = 1;
u32 seen_mat[256]{};
int seen_n = 0, seen_at = 0;
s32 songless_who = -1;
int vid_front = 0;
int vid_buf = 0;

constexpr float hc_eye[3] = { 820.0f, 420.0f, 0.0f };
constexpr float hc_at[3]  = { 0.0f, 150.0f, 0.0f };
float hc_cur_eye[3] = { 820.0f, 420.0f, 0.0f };
float hc_hiac_eye[3] = { 880.0f, 430.0f, 0.0f };
float hc_hiac_at[3]  = { 0.0f, 155.0f, 0.0f };
bool  hc_hiac_init   = false;
float hc_vp_all_local[16]{};
float hc_vp_in_local[16]{};
float* hc_vp = hc_vp_in_local;
int hc_made = 0, hc_slot = -1;
u32 hc_pic_word = 0u;
struct HcItem { u32 item; float key; u8 group, kind; };
HcItem hc_it[HC_ITEMS]{};
constexpr u8 hc_passes[8][2] = { {0,0}, {0,1}, {6,0}, {3,0}, {4,1}, {4,0}, {5,1}, {5,0} };
u8 hc_side[4]{};
u32 sided_node[SIDED_N]{};
u8 sided_seen[SIDED_N]{};
std::atomic<u32> g_story_live_mask{ 0u };

// Returns slot (0..NM_SLOTS_CAP-1) if `node` is a body bone (1..27) of a WWE '13 native 3D wrestler slot; else -1.
int hc_w13_wrestler_node(u32 node, u32& out_bone, u32& out_tag) {
    if (node < SIXA_80091CC0 || node >= SIXA_80091CC0 + NM_SLOTS_CAP * 0x1810u) return -1;
    const u32 rel = node - SIXA_80091CC0;
    const u32 slot = rel / 0x1810u;
    const u32 in_slot = rel % 0x1810u;
    if (in_slot % 0xDCu != 0u) return -1;
    const u32 bone = in_slot / 0xDCu;
    if (bone < 1u || bone > 27u) return -1;
    const u32 desc = SIX_800A8980 + slot * 0x270u;
    if (static_cast<u32>(nm::ref<u32>(desc + 0x268u)) != wwe13_wrestler::W13W_MAGIC) return -1;
    out_bone = bone;
    out_tag = static_cast<u32>(nm::ref<u32>(desc + 0x264u));
    return static_cast<int>(slot);
}

// Camera word of draw group `k`, or 0xFFFFFFFF if the group pointer is not valid.
u32 group_cam(s32 k) {
    const u32 it = static_cast<u32>(nm::ptr<u32>(nm::addr::draw_build_queue)[k]);
    return is_game_ptr(it) ? static_cast<u32>(nm::ref<u32>(it)) : 0xFFFFFFFFu;
}

// Remembers this frame's colour picture (framebuffer) address for later render passes.
void tron_frame_begin_impl(u32 picture) {
    if (is_game_ptr(picture)) frame_pic = nm::ref<u32>(picture);
}

// Appends display-list commands that clear the separate depth buffer used for announcers
// and HD rendering, then restore the colour image. Reuses the fill colour of the game's
// own most recent screen clear, found by scanning back through the list.
void ann_zclear(u32 gfxp) {
    if ((!arcade_announce_zbuf_wanted_native() && !native::hd_zbuf_wanted()) || !frame_pic || !is_game_ptr(gfxp)) return;
    const nm::view::GfxCursorView cursor(gfxp);
    u32 o = P<void>(cursor.next()).a;
    if (!is_game_ptr(o)) return;
    u32 fill = 0x00010001u;
    // Search backwards for the last fill-colour command with matching halves.
    for (u32 p = o - nm::view::GfxView::kStride, n = 0; p >= nm::consts::Memory::kRdramMin && n < 4096u;
         p -= nm::view::GfxView::kStride, n++) {
        const nm::view::GfxView cmd(p);
        if ((static_cast<u32>(cmd.w0_u()) >> 24) != 0xF7u) continue;
        const u32 w = cmd.w1_u();
        if ((w >> 16) == (w & 0xFFFFu)) { fill = w; break; }
    }
    if (g_sh_ready) dbg_zfill() = fill;
    // Point the colour image at the depth buffer, fill it, then switch back.
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xFE000000u, phys_addr(ANN_ZBUF));
    emit_gfx(o, 0xFF1001DFu, phys_addr(ANN_ZBUF));
    emit_gfx(o, 0xEF300000u, 0u);
    emit_gfx(o, 0xF7000000u, 0xFFFCFFFCu);
    emit_gfx(o, 0xF6000000u | (479u * 4u << 12) | (239u * 4u), 0u);
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xFF1001DFu, phys_addr(frame_pic));
    emit_gfx(o, 0xF7000000u, fill);
    emit_gfx(o, 0xDE000000u, 0x01000010u);
    cursor.next() = P<void>(o);
    if (g_sh_ready) dbg_zclears() += 1u;
}

// Marks the start of a scene layer: records the list head, slot and group range, clears
// the depth buffer on the first layer, and finds where the next camera's groups begin.
void tron_scene_begin_impl(u32 gfxp, s32 slot, s32 first) {
    scene_head = is_game_ptr(gfxp) ? P<void>(nm::view::GfxCursorView(gfxp).next()).a : 0u;
    const s32 n = static_cast<s16>(nm::draw_group_count());
    layer_first = first;
    layer_slot = slot;
    layer_n = n;
    if (first == 0) { last_first_was = last_first; last_first = 0; ann_zclear(gfxp); }
    if (first > last_first) last_first = first;
    layer_next = first + 1;
    const u32 cam = group_cam(first);
    while (layer_next < n && group_cam(layer_next) == cam) layer_next++;
}

// Resolves a display-list address (segmented or not) to a KSEG0 pointer using the segment
// bases seen so far.
u32 dl_addr(u32 a) {
    const u32 sg = (a >> 24) & 15u;
    if ((a >> 24) < 0x10u && sg) a = seg_base[sg] + (a & 0x00FFFFFFu);
    return nm::consts::Memory::kRdramBase | phys_addr(a);
}

// Converts a float 4x4 matrix to the N64 fixed-point layout (integer halves, then fractions)
// at `dst`, clamping to the s32 range.
void mtx_fixed(const float* m, u32 dst) {
    for (u32 i = 0; i < 16u; i += 2u) {
        float fa = m[i] * 65536.0f, fb = m[i + 1u] * 65536.0f;
        if (fa > 2.1e9f) fa = 2.1e9f; else if (fa < -2.1e9f) fa = -2.1e9f;
        if (fb > 2.1e9f) fb = 2.1e9f; else if (fb < -2.1e9f) fb = -2.1e9f;
        const u32 a = static_cast<u32>(static_cast<s32>(fa));
        const u32 b = static_cast<u32>(static_cast<s32>(fb));
        nm::ref<u32>(dst + 2u * i) = (a & 0xFFFF0000u) | (b >> 16);
        nm::ref<u32>(dst + 0x20u + 2u * i) = (a << 16) | (b & 0xFFFFu);
    }
}

// Index of the patch record for material `mat`, or -1.
int patched(u32 mat) {
    for (int i = 0; i < n_patch; i++) if (patch[i].mat == mat) return i;
    return -1;
}

// True if the patched material still holds our texture-image command (nobody overwrote it).
int panel_ours(int i) {
    return static_cast<u32>(nm::view::GfxView(patch[i].settimg).w0_u()) == (0xFD100000u | (TRON_W - 1u)) ? 1 : 0;
}
// True if the panel uses the masked (irregularly shaped) screen image.
int panel_masked(int i) { return (patch[i].pp.framed & TP_MASK) != 0u ? 1 : 0; }
// Image a panel should sample: the masked composite, or `img` for plain panels.
u32 panel_img(int i, u32 img) { return panel_masked(i) ? TRON_MASKED : img; }
// True if the material is still usable: our patch is intact, or (unapplied) the original
// first command is unchanged.
int panel_alive(int i) {
    if (patch[i].applied) return panel_ours(i);
    const nm::view::GfxView mat_cmd(patch[i].mat);
    return (static_cast<u32>(mat_cmd.w0_u()) == patch[i].orig[0] &&
            static_cast<u32>(mat_cmd.w1_u()) == patch[i].orig[1]) ? 1 : 0;
}

// Restores every applied patch's original material commands and vertex UV/colour words,
// then forgets all patches.
void unpatch_all() {
    for (int i = 0; i < n_patch; i++) {
        if (!patch[i].applied || !panel_ours(i)) continue;
        const P<u32> m = nm::ptr<u32>(patch[i].mat);
        for (u32 k = 0; k < patch[i].n * 2u; k++) m[static_cast<s32>(k)] = patch[i].orig[k];
        const nm::view::VertexView verts(patch[i].vtx);
        for (u32 v = 0; v < patch[i].nv; v++) {
            const nm::view::VertexView vx = verts[v];
            if (static_cast<u32>(vx.at<u32>(nm::field::Vertex::r)) != 0xFFFFFFFFu) continue;
            vx.at<u32>(nm::field::Vertex::s) = patch[i].st[v];
            vx.at<u32>(nm::field::Vertex::r) = patch[i].rgba[v];
        }
    }
    n_patch = 0;
}

// For an animated screen, finds which arena animation node cycles through display lists
// that call `mat`, and records the node and frame list so the screen can be pinned.
void anim_find(int i, u32 mat) {
    const s32 idx = static_cast<s16>(nm::closeup_scene_index());
    if (idx < 0 || idx > 14) return;
    static constexpr u32 node[2] = { nm::addr::tron_anim_node_0, nm::addr::tron_anim_node_1 };
    static constexpr u32 frames[2] = { nm::addr::tron_anim_frames_0, nm::addr::tron_anim_frames_1 };
    static constexpr u32 count[2] = { nm::addr::arena_list_count_a, nm::addr::arena_list_count_b };
    for (u32 p = 0; p < 2u; p++) {
        const u32 n = static_cast<u16>(nm::ptr<u16>(count[p])[idx]);
        const P<u32> frame_list = nm::ptr<u32>(frames[p]);
        for (u32 k = 0; k < n && k < 32u; k++) {
            const u32 f = frame_list[static_cast<s32>(k)];
            if (!is_game_ptr(f)) continue;
            const nm::view::GfxView f_dl(f);
            for (u32 q = 0; q < 8u; q++) {
                const u32 w0 = f_dl[q].w0_u();
                if ((w0 >> 24) == 0xDFu) break;
                if ((w0 >> 24) == nm::consts::Gbi::kOpDE && dl_addr(f_dl[q].w1_u()) == mat) {
                    patch[i].pin_node = node[p];
                    patch[i].pin_dl = f;
                    return;
                }
            }
        }
    }
}

// Pins each animated screen to the frame that carries our patch so it does not flip away.
void tron_hold_anim() {
    for (int i = 0; i < n_patch; i++) {
        if (patch[i].pin_node && patch[i].applied && panel_ours(i)) {
            nm::view::BoneView(patch[i].pin_node).display_list() = static_cast<s32>(patch[i].pin_dl);
        }
    }
}

// Rewrites a screen material in place to sample the Titantron image: saves and remaps each
// vertex UV across the panel bounds (mirroring twin screens), then overwrites the material
// commands with a 64x32 RGBA16 texture load followed by the original geometry call.
void panel_apply(int i) {
    const TronPanel& pp = patch[i].pp;
    const u32 vtx = patch[i].vtx, nv = patch[i].nv, mat = patch[i].mat, n = patch[i].n;
    const u32 geo = patch[i].orig[2u * (n - 1u) + 1u];
    patch[i].applied = 1u;
    // Save each vertex's UV/colour and replace them with UVs spanning the panel, full white.
    const nm::view::VertexView verts(vtx);
    for (u32 v = 0; v < nv; v++) {
        const nm::view::VertexView vx = verts[v];
        patch[i].st[v] = vx.at<u32>(nm::field::Vertex::s);
        patch[i].rgba[v] = vx.at<u32>(nm::field::Vertex::r);
        s32 x = static_cast<s16>(vx.x());
        const s32 y = static_cast<s16>(vx.y());
        if ((pp.framed & TP_TWIN) && x < 0) x += pp.gx0 + pp.gx1;
        s32 ss = (pp.gx1 - x) * static_cast<s32>(TRON_W) * 32 / (pp.gx1 - pp.gx0);
        s32 tt = (pp.gy1 - y) * static_cast<s32>(TRON_H) * 32 / (pp.gy1 - pp.gy0);
        if (ss < 0) ss = 0; if (ss > static_cast<s32>(TRON_W * 32u)) ss = static_cast<s32>(TRON_W * 32u);
        if (tt < 0) tt = 0; if (tt > static_cast<s32>(TRON_H * 32u)) tt = static_cast<s32>(TRON_H * 32u);
        vx.at<u32>(nm::field::Vertex::s) = (static_cast<u32>(static_cast<u16>(ss)) << 16) | static_cast<u32>(static_cast<u16>(tt));
        vx.at<u32>(nm::field::Vertex::r) = 0xFFFFFFFFu;
    }
    // Emit the replacement material commands, padding the rest with no-ops.
    const u32 line = (TRON_W * 2u + 7u) / 8u;
    u32 o = mat;
    emit_gfx(o, 0xE3001001u, 0x00000000u);
    emit_gfx(o, 0xD7000002u, 0xFFFFFFFFu);
    patch[i].settimg = o;
    emit_gfx(o, 0xFD100000u | (TRON_W - 1u), phys_addr(panel_img(i, shown_img ? shown_img : TRON_IMG)));
    emit_gfx(o, 0xF5100000u | (line << 9), 0x07000000u);
    emit_gfx(o, 0xE6000000u, 0u);
    emit_gfx(o, 0xF4000000u, 0x07000000u | ((TRON_W - 1u) << 14) | ((TRON_H - 1u) << 2));
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xF5100000u | (line << 9), 0x00080200u);
    emit_gfx(o, 0xF2000000u, ((TRON_W - 1u) * 4u << 12) | ((TRON_H - 1u) * 4u));
    emit_gfx(o, 0xDE000000u, geo);
    emit_gfx(o, 0xDF000000u, 0u);
    while (o < mat + nm::view::GfxView::kStride * n) emit_gfx(o, 0u, 0u);
    if (g_sh_ready) dbg_tron_at(13) += 1u;
}

// Registers a newly matched screen material: validates it, snapshots its commands and
// vertices, builds a private copy of the geometry list and an orthographic matrix for
// redrawing the panel into the Titantron image, and applies the patch once an image exists.
void panel_patch(const TronPanel& pp, u32 mat, u32 vw0, u32 vtx, u32 nv) {
    if (n_patch >= PATCH_MAX || nv == 0u || nv > PATCH_VTX || pp.gx1 == pp.gx0 || pp.gy1 == pp.gy0) return;
    const u32 v0 = ((vw0 >> 1) & 0x7Fu) - nv;
    if (v0 + nv > 32u) return;
    u32 n = 0u, geo = 0u;
    const nm::view::GfxView mat_dl(mat);
    // Find the geometry call that ends the material; bail out on short or odd materials.
    for (; n < PATCH_CMDS; n++) {
        const u32 w0 = mat_dl[n].w0_u(), w1 = mat_dl[n].w1_u();
        if ((w0 >> 24) == nm::consts::Gbi::kOpDE && ((w0 >> 16) & 0xFFu) == 1u) { geo = w1; n++; break; }
        if ((w0 >> 24) == 0xDFu) return;
    }
    if (!geo || n < 12u) return;
    const int i = n_patch++;
    patch[i].mat = mat; patch[i].n = n; patch[i].vtx = vtx; patch[i].nv = nv; patch[i].v0 = v0;
    patch[i].framed = pp.framed & TP_FRAMED;
    patch[i].pp = pp; patch[i].applied = 0u;
    patch[i].pin_node = 0u; patch[i].pin_dl = 0u;
    // Animated screens must be pinned to a node, one patch per node.
    if (pp.framed & TP_ANIM) {
        anim_find(i, mat);
        if (!patch[i].pin_node) { n_patch--; return; }
        for (int k = 0; k < i; k++) if (patch[k].pin_node == patch[i].pin_node) { n_patch--; return; }
    }
    seen_mask |= (1u << i);
    // Copy the geometry list with addresses made physical and geometry-mode changes removed.
    const u32 gc = PANEL_COPY + PANEL_COPY_BYTES * static_cast<u32>(i) + 0x240u;
    const nm::view::GfxView ga_dl(dl_addr(geo));
    const nm::view::GfxView gc_dl(gc);
    for (u32 k = 0; k < 56u; k++) {
        u32 w0 = ga_dl[k].w0_u(), w1 = ga_dl[k].w1_u();
        const u32 op = w0 >> 24;
        if (op == 0xD9u) { w0 = 0u; w1 = 0u; }
        else if (op == nm::consts::Gbi::kOpDE || op == 0x01u || op == 0xFDu) w1 = phys_addr(dl_addr(w1));
        gc_dl[k].w0_u() = w0; gc_dl[k].w1_u() = w1;
        if (op == 0xDFu || (op == nm::consts::Gbi::kOpDE && ((w0 >> 16) & 0xFFu) == 1u)) break;
        if (k == 55u) { gc_dl[k].w0_u() = 0xDF000000u; gc_dl[k].w1_u() = 0u; }
    }
    patch[i].geo = phys_addr(gc);
    // Snapshot the original material commands (and a physical-address version for replay).
    const P<u32> mat_words = nm::ptr<u32>(mat);
    for (u32 k = 0; k < n * 2u; k++) patch[i].orig[k] = mat_words[static_cast<s32>(k)];
    for (u32 k = 0; k < n; k++) {
        const u32 w0 = patch[i].orig[2u * k];
        u32 w1 = patch[i].orig[2u * k + 1u];
        const u32 op = w0 >> 24;
        if (op == 0xFDu || op == nm::consts::Gbi::kOpDE || op == 0x01u || op == nm::consts::Gbi::kOpMtx || op == 0xDCu) {
            w1 = phys_addr(dl_addr(w1));
        }
        patch[i].cmd[2u * k] = w0; patch[i].cmd[2u * k + 1u] = w1;
    }
    // Copy the vertices and build the panel-space projection matrix.
    const u32 c = PANEL_COPY + PANEL_COPY_BYTES * static_cast<u32>(i);
    const P<u32> copy_words = nm::ptr<u32>(c);
    const P<u32> vtx_words = nm::ptr<u32>(vtx);
    for (u32 k = 0; k < nv * 4u; k++) copy_words[static_cast<s32>(k)] = vtx_words[static_cast<s32>(k)];
    const float w = static_cast<float>(pp.gx1 - pp.gx0);
    const float h = static_cast<float>(pp.gy1 - pp.gy0);
    const float m[16] = { -2.0f / w, 0, 0, 0,  0, 2.0f / h, 0, 0,  0, 0, 0, 0,
                          static_cast<float>(pp.gx1 + pp.gx0) / w, -static_cast<float>(pp.gy1 + pp.gy0) / h, 0, 1.0f };
    mtx_fixed(m, c + 0x200u);
    if (img_ready) panel_apply(i);
}

// Emits commands that redraw panels with their original artwork into the current target:
// with `whole` set, the panels matching the current framed mode; otherwise framed ones only.
u32 panels_draw(u32 o, u32 end, int whole) {
    for (int i = 0; i < n_patch; i++) {
        const int want = whole ? (patch[i].framed == static_cast<u8>(tron_framed)) : patch[i].framed;
        if (!panel_alive(i) || !want || o + nm::view::GfxView::kStride * (patch[i].n + 12u) > end) continue;
        const u32 c = PANEL_COPY + PANEL_COPY_BYTES * static_cast<u32>(i);
        emit_gfx(o, 0xE7000000u, 0u);
        for (u32 k = 0; k + 1u < patch[i].n; k++) emit_gfx(o, patch[i].cmd[2u * k], patch[i].cmd[2u * k + 1u]);
        emit_gfx(o, 0xD9FEF9FFu, 0u);
        emit_gfx(o, 0xE200001Cu, 0x0F0A4000u);
        emit_gfx(o, 0xFCFFFFFFu, 0xFFFCF279u);
        emit_gfx(o, 0xDC38000Eu, phys_addr(c + 0x200u));
        emit_gfx(o, 0xDB0C0000u, 0x00010000u);
        emit_gfx(o, 0x01000000u | (patch[i].nv << 12) | ((patch[i].v0 + patch[i].nv) << 1), phys_addr(c));
        emit_gfx(o, 0xDE000000u, patch[i].geo);
    }
    return o;
}

// True if every vertex lies within the panel's bounds (8-unit tolerance, twin screens folded).
int panel_inside(const TronPanel& pp, u32 vtx, u32 nv) {
    if (nv == 0u || nv > PATCH_VTX) return 0;
    const nm::view::VertexView verts(vtx);
    for (u32 v = 0; v < nv; v++) {
        const nm::view::VertexView vx = verts[v];
        s32 x = static_cast<s16>(vx.x());
        const s32 y = static_cast<s16>(vx.y());
        if ((pp.framed & TP_TWIN) && x < 0) x = -x;
        if (x < pp.gx0 - 8 || x > pp.gx1 + 8 || y < pp.gy0 - 8 || y > pp.gy1 + 8) return 0;
    }
    return 1;
}

// Returns 1 if `mat` was already examined recently; otherwise remembers it (ring of 256).
int checked(u32 mat) {
    for (int i = 0; i < seen_n; i++) if (seen_mat[i] == mat) return 1;
    seen_mat[seen_at] = mat;
    seen_at = (seen_at + 1) & 255;
    if (seen_n < 256) seen_n++;
    return 0;
}

// Examines one material: if it loads an RGBA16 texture whose checksum pair and vertex
// bounds match a known panel for this venue, registers a patch for it.
void material_check(u32 mat, u32 vw0, u32 vtx, u32 nv, u32 venue) {
    if (!is_game_ptr(mat)) return;
    { const int k = patched(mat); if (k >= 0) { seen_mask |= (1u << k); return; } }
    const nm::view::GfxView mat_dl(mat);
    // Look for the texture-image command and the size of its load.
    for (u32 q = 0; q < 12u; q++) {
        const u32 c0 = mat_dl[q].w0_u(), c1 = mat_dl[q].w1_u();
        if ((c0 >> 24) == nm::consts::Gbi::kOpDE || (c0 >> 24) == 0xDFu) return;
        if ((c0 >> 24) != 0xFDu || ((c0 >> 21) & 7u) != 2u) continue;
        const u32 tex = dl_addr(c1);
        u32 words = 512u;
        for (u32 r = q + 1u; r < q + 6u && r < PATCH_CMDS; r++) {
            const u32 l0 = mat_dl[r].w0_u(), l1 = mat_dl[r].w1_u();
            if ((l0 >> 24) != 0xF3u) continue;
            const u32 siz = (c0 >> 19) & 3u, texels = ((l1 >> 12) & 0xFFFu) + 1u;
            const u32 bytes = (siz == 3u) ? (texels * 4u) : ((texels << siz) >> 1);
            if (bytes / 4u < words) words = bytes / 4u;
            break;
        }
        if (!is_game_ptr(tex)) return;
        if (checked(mat)) return;
        // Checksum the texture words (sum and rotating xor) and compare with the panel table.
        u32 a = 0u, b = 0u;
        const P<u32> tex_words = nm::ptr<u32>(tex);
        for (u32 i = 0; i < words; i++) {
            const u32 w = tex_words[static_cast<s32>(i)];
            a += w;
            b = ((b << 1) | (b >> 31)) ^ w;
        }
        if (g_sh_ready && is_mod_ptr(g_sh.panels_addr)) {
            for (u32 i = 0; i < g_sh.panels_count; i++) {
                const TronPanel pp = read_panel(i);
                if ((pp.venue == venue || pp.venue == 0xFEu) && pp.sig0 == a && pp.sig1 == b && panel_inside(pp, vtx, nv)) {
                    panel_patch(pp, mat, vw0, vtx, nv);
                    break;
                }
            }
        }
        return;
    }
}

// Walks a display list (and one level of called lists), tracking segment bases and vertex
// loads, and runs material_check on every called list.
void list_scan(u32 p, u32 end, int depth, u32 venue) {
    u32 vtx = 0u, nv = 0u, vw0 = 0u;
    for (u32 n = 0; n < 4096u && (end ? p < end : true); n++, p += nm::view::GfxView::kStride) {
        if (!is_game_ptr(p)) return;
        const nm::view::GfxView cmd(p);
        const u32 w0 = cmd.w0_u(), w1 = cmd.w1_u(), op = w0 >> 24;
        if (op == 0xDFu) return;
        if (op == 0xDBu && ((w0 >> 16) & 0xFFu) == nm::consts::Gbi::kMoveWordSegmentIndex) {
            if (depth == 0) seg_base[((w0 & 0xFFFFu) >> 2) & 15u] = w1 & nm::consts::Memory::kPhysicalMask;
            continue;
        }
        if (op == 0x01u) {
            nv = (w0 >> 12) & 0xFFu;
            vtx = dl_addr(w1);
            vw0 = w0;
            if (vtx > GAME_RAM_TOP - nm::consts::RecordSize::kVertex * 64u) nv = 0u;
            continue;
        }
        if (op != nm::consts::Gbi::kOpDE) continue;
        const u32 t = dl_addr(w1);
        material_check(t, vw0, vtx, nv, venue);
        if (depth == 0 && ((w0 >> 16) & 0xFFu) == 0u) list_scan(t, 0u, 1, venue);
        if (((w0 >> 16) & 0xFFu) != 0u) return;
    }
}

// Scans the scene just built for screen materials, using the story arena when a story
// video is active, otherwise the current arena.
void panels_find(u32 end) {
    for (u32 k = 0; k < nm::consts::Memory::kSegmentCount; k++) seg_base[k] = 0u;
    const s32 sv = g_sh_ready ? static_cast<s32>(story_v()) : 0;
    const s16 sa = g_sh_ready ? static_cast<s16>(story_a()) : -1;
    const bool story_active = (sv > 0 || g_story_live_mask.load(std::memory_order_relaxed) != 0u);
    const u32 venue = (story_active && sa >= 0) ? static_cast<u32>(sa) : static_cast<u32>(call_arena_current());
    list_scan(scene_head, end, 0, venue);
}

// Points all live patches at `img`, applies pending ones, and drops patches whose material
// was overwritten by the game.
void panels_show(u32 img) {
    shown_img = img;
    for (int i = 0; i < n_patch; i++) {
        if (!patch[i].applied && panel_alive(i)) { if (img_ready) panel_apply(i); continue; }
        if (patch[i].applied && panel_ours(i)) nm::view::GfxView(patch[i].settimg).w1_u() = phys_addr(panel_img(i, img));
        else { patch[i] = patch[--n_patch]; i--; }
    }
}

// Stops host-side entrance media (with the pending fade) and clears the music state.
void music_off() {
    if (!g_sh_ready) return;
    if (static_cast<s32>(native_bits()) || static_cast<s32>(ring_song_bits())) {
        arcade_entrance_media_native(static_cast<s32>(tron_stop_fade()), 0, 0);
        native_bits() = 0;
        ring_song_bits() = 0;
    } else {
        // Still clear host-side entrant ID so secondary WWE '13 stage screens (walltron/banner)
        // revert to stock arena graphics even when the entrant had no native theme/video.
        arcade_entrance_media_native(0, 0, 0);
    }
    tron_stop_fade() = 0;
    music_on() = 0;
}

// Cancels host-side entrance media immediately without touching the music-on flag.
void tron_native_cancel_impl() {
    if (!g_sh_ready) return;
    if (static_cast<s32>(native_bits()) || static_cast<s32>(ring_song_bits())) {
        arcade_entrance_media_native(0, 0, 0);
        native_bits() = 0;
        ring_song_bits() = 0;
    }
}

// Starts the in-ring theme for wrestler `id` from its roster folder; returns the theme bit.
int tron_ring_song_impl(u32 id) {
    if (!g_sh_ready) return 0;
    const s32 bits = arcade_entrance_media_native(static_cast<s32>(call_roster_folder_number(id & 0xFFFFu)), 1, 1) & NATIVE_THEME;
    ring_song_bits() = bits;
    return bits;
}

// Returns the active entrance step (1..29) for a match entrance (screen 42) or a Championship/Story
// cutscene entrance (screen 23, actor_mode == 1, sequence 0x2B or 1..29), or 0 when not in an entrance.
inline s32 active_entrance_step() {
    const s16 scr = static_cast<s16>(nm::menu_screen());
    const s32 seq = static_cast<s32>(nm::front_end_sequence());
    if (scr == kEntranceScreen) {
        return (seq >= 1 && seq <= 29) ? seq : 0;
    }
    if (scr == 23 && static_cast<s32>(nm::front_end_actor_mode()) == 1) {
        const s32 sseq = (seq == 0x2B) ? static_cast<s32>(nm::scene_entrance_sequence()) : seq;
        return (sseq >= 1 && sseq <= 29) ? sseq : 0;
    }
    return 0;
}

// Entrance music switch. On during an entrance: picks the entrant's video, resets video
// playback and starts host media for the entering wrestler. Off: stops everything.
int tron_music_impl(int on) {
    if (!g_sh_ready) return 0;
    if (on && fullent::career_stage_rush_active()) return 0;
    const int ent = active_entrance_step() > 0 ? 1 : 0;
    if (on && ent) {
        const s32 v = call_arcade_entrant_video();
        tron_v() = v > 0 ? v : 0;
        music_on() = 1; vid_k() = -1; vid_left() = 0; vid_ready() = 0;
        const s32 who = static_cast<s32>(nm::entering_entrant());
        const s32 nb = (who >= 0 && who < nm::consts::Slots::kStockSlotCount)
            ? arcade_entrance_media_native(
                  static_cast<s32>(call_roster_folder_number(
                      static_cast<u32>(static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_superstars)[who])) & 0xFFFFu)),
                  0, 1)
            : 0;
        native_bits() = nb;
        return nb;
    } else if (!on) {
        music_off();
    }
    return 0;
}

// During an entrance, starts host media and video for an entrant whose own song does not
// play, once per entrant and only on the walking steps of the sequence.
void tron_songless_entrance() {
    if (!g_sh_ready) return;
    if (arcade_media_pre_entrance_active()) return;
    const s32 st = active_entrance_step(), who = static_cast<s32>(nm::entering_entrant());
    if (st == 0 || who < 0 || who >= nm::consts::Slots::kStockSlotCount) {
        songless_who = -1;
        return;
    }
    if (who == songless_who || st < 3 || st > 25 || (st - 3) % 6 > 4) return;
    const u32 slot_id = static_cast<u32>(static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_superstars)[who]));
    const s32 slot_cos = static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_costumes)[who]);
    // On sub-step 1 (stage intro), respect special delayed-music entrances (Kane fire burst < 0x5A, Jericho post-countdown < 0x18).
    if ((st - 3) % 6 == 0) {
        const s32 t = nm::front_end_timer();
        const u32 style = nm::entrance_stage_style_bits() & 0x70u;
        if (style == 0x20u && t < 0x5A) return;
        if (static_cast<s32>(native::misc_entrance_video(slot_id, slot_cos)) == 0x16 && t < 0x18) return;
    }
    songless_who = who;
    if (call_media_entrance_song_plays(slot_id, slot_cos)) return;
    if (static_cast<s32>(native_bits()) || static_cast<s32>(ring_song_bits())) music_off();
    const s32 v = call_arcade_entrant_video();
    tron_v() = v > 0 ? v : 0;
    vid_k() = -1; vid_left() = 0; vid_ready() = 0;
    const s32 nb = arcade_entrance_media_native(static_cast<s32>(call_roster_folder_number(slot_id & 0xFFFFu)), 0, 1);
    native_bits() = nb;
    music_on() = nb != 0 ? 1 : 0;
}

// Switches the Titantron to video `v` and restarts playback if it differs from the current.
void tron_video_picked_impl(s32 v) {
    if (!g_sh_ready) return;
    if (v >= 0 && v != static_cast<s32>(tron_v())) {
        tron_v() = v; vid_k() = -1; vid_left() = 0; vid_ready() = 0;
    }
}

void tron_bg_free();

// Sets or clears the story-mode video; a positive id also restarts playback with it.
void tron_story_impl(s32 v) {
    if (v <= 0) {
        if (g_story_live_mask.exchange(0u, std::memory_order_acq_rel) != 0u) hc_made = 0;
        tron_bg_free();
    }
    if (!g_sh_ready) return;
    story_v() = v;
    if (v <= 0) story_a() = -1;
    if (v > 0) {
        g_story_live_mask.store(0u, std::memory_order_release);
        tron_bg_free();
        tron_v() = v; vid_k() = -1; vid_left() = 0; vid_ready() = 0;
    }
}

// Randomized backstage studio room loaded ONLY during live Titantron callout cutscenes
// (hidden from the main arena camera; shifted behind the backstage speaker at z = -3200 in the Titantron pass).
constexpr u32 kCloseRootBoneAddr    = nm::addr::arena_frame_count + 0x10u;
constexpr u32 kCloseOverlayBoneAddr = nm::addr::stage_quintet_bones - 0x3F8u;
constexpr float kTronBackstageZ     = -3200.0f;

struct TronBackstageRoom {
    s32 close_idx;
    const char* name;
    float anchor_x;
    float anchor_z;
    float yaw_deg;
};
// WWF No Mercy close_scene backstage indices (area 20..24 -> close_idx 10..14):
//   10 = Hallway, 11 = Pool Hall (APA Bar), 12 = Parking Lot, 13 = Boiler Room, 14 = Locker Room.
// Anchors place the speaker on open floor with camera (+200Z) inside the room looking down -Z.
constexpr TronBackstageRoom kTronBackstageRooms[5] = {
    { 10, "Hallway",      -65.0f,    80.0f,   0.0f },
    { 11, "Pool Hall",    -40.0f,   120.0f,   0.0f },
    { 12, "Parking Lot",   20.0f,  -120.0f, 180.0f },
    { 13, "Boiler Room",  -80.0f,  -120.0f, 180.0f },
    { 14, "Locker Room", -160.0f,   -60.0f, 180.0f },
};

bool  g_tron_bg_loaded     = false;
s32   g_tron_bg_close_idx  = -1;
s32   g_tron_bg_last_pick  = -1;
s32   g_tron_bg_scene_pick = -1;
u32   g_tron_bg_bag_mask   = 0u;
u32   g_tron_bg_seq        = 0u;
float g_tron_bg_anchor[2] = { 0.0f, 0.0f };
float g_tron_bg_cs[2]     = { 1.0f, 0.0f };

bool is_tron_bg_node(u32 node_addr) {
    if (!g_tron_bg_loaded || g_tron_bg_close_idx < 10) return false;
    const u32 close_base = lift_bases.arena_close;
    const s32 idx = g_tron_bg_close_idx;
    if (node_addr == kCloseRootBoneAddr) return true;
    if (node_addr == kCloseOverlayBoneAddr) {
        return nm::ref<s32>(close_base + 0x2354u + static_cast<u32>(idx * 4)) != 0;
    }
    const u32 prop_count = static_cast<u32>(
        static_cast<u16>(nm::ref<u16>(close_base + 0x2518u + static_cast<u32>(idx * 2))));
    if (prop_count > 0u &&
        node_addr >= nm::addr::stage_quintet_bones &&
        node_addr < nm::addr::stage_quintet_bones + prop_count * 0xDCu &&
        ((node_addr - nm::addr::stage_quintet_bones) % 0xDCu) == 0u) {
        return true;
    }
    const u32 break_count = static_cast<u32>(
        static_cast<u16>(nm::ref<u16>(close_base + 0x25B0u + static_cast<u32>(idx * 2))));
    if (break_count > 0u &&
        node_addr >= nm::addr::backstage_break_piece_bones &&
        node_addr < nm::addr::backstage_break_piece_bones + break_count * 0xDCu &&
        ((node_addr - nm::addr::backstage_break_piece_bones) % 0xDCu) == 0u) {
        return true;
    }
    return false;
}

void tron_bg_free() {
    if (!g_tron_bg_loaded) return;
    g_tron_bg_loaded = false;
    g_tron_bg_close_idx = -1;
    // Only tear down if the main scene is still in a ring arena (never touch an active backstage scene).
    if (nm::camera_area() < nm::consts::Area::kFirstBackstageArea &&
        nm::scene_stage() < nm::consts::Area::kFirstBackstageArea &&
        nm::close_scene_built() != 0) {
        native::close_scene_show(0);
        native::misc_wait_for_graphics_thread();
        native::close_scene_free();
        nm::close_scene_built() = 0;
    }
}

void tron_bg_ensure_loaded(u32 actor_mask) {
    if (g_tron_bg_loaded) return;
    // Only load a temporary backstage backdrop when the main cutscene is in a ring arena.
    if (nm::camera_area() >= nm::consts::Area::kFirstBackstageArea ||
        nm::scene_stage() >= nm::consts::Area::kFirstBackstageArea) {
        return;
    }
    const u32 close_base = lift_bases.arena_close;
    if (!is_game_ptr(close_base)) return;

    int pick = g_tron_bg_scene_pick;
    if (pick < 0 || pick >= 5) {
        const u32 vi = nm::ref<u32>(nm::addr::nm_vi_count);
        const u32 h = (vi * 1664525u + 1013904223u) ^ (actor_mask * 2654435761u) ^ (++g_tron_bg_seq * 2246822519u);
        if ((g_tron_bg_bag_mask & 0x1Fu) == 0x1Fu) g_tron_bg_bag_mask = 0u;
        int cands[5];
        int ncand = 0;
        const s32 cur_close = (nm::close_scene_built() != 0) ? static_cast<s32>(static_cast<s16>(nm::closeup_scene_index())) : -1;
        for (int i = 0; i < 5; ++i) {
            if ((g_tron_bg_bag_mask & (1u << i)) != 0u) continue;
            if (i == g_tron_bg_last_pick) continue;
            if (kTronBackstageRooms[i].close_idx == cur_close) continue;
            cands[ncand++] = i;
        }
        if (ncand == 0) {
            g_tron_bg_bag_mask = 0u;
            for (int i = 0; i < 5; ++i) {
                if (i == g_tron_bg_last_pick) continue;
                if (kTronBackstageRooms[i].close_idx == cur_close) continue;
                cands[ncand++] = i;
            }
        }
        pick = (ncand > 0) ? cands[h % static_cast<u32>(ncand)] : 0;
        g_tron_bg_bag_mask |= (1u << pick);
        g_tron_bg_last_pick = pick;
        g_tron_bg_scene_pick = pick;
    }

    const auto& room = kTronBackstageRooms[pick];
    const u32 vec_base = close_base + 0x690u + static_cast<u32>(room.close_idx * 0x10);
    if (nm::close_scene_built() == 0) {
        nm::close_scene_built() = 1;
        native::close_scene_build(room.close_idx, 0x3F800000 /* 1.0f */, P<void>(vec_base));
    } else {
        native::close_scene_rebuild(static_cast<u32>(room.close_idx), 0x3F800000 /* 1.0f */, P<void>(vec_base));
    }
    // Keep all backstage room bones hidden from the main arena camera; only the Titantron pass draws them.
    native::close_scene_show(0);

    const float rad = room.yaw_deg * (3.14159265f / 180.0f);
    g_tron_bg_close_idx = room.close_idx;
    g_tron_bg_anchor[0] = room.anchor_x;
    g_tron_bg_anchor[1] = room.anchor_z;
    g_tron_bg_cs[0]     = cosf(rad);
    g_tron_bg_cs[1]     = sinf(rad);
    g_tron_bg_loaded    = true;
    std::fprintf(stderr, "[tron] loaded backstage studio '%s' (close_idx=%d) for Titantron callout\n",
                 room.name, room.close_idx);
}

void tron_story_live_set_impl(u32 actor_mask, s32 arena) {
    g_story_live_mask.store(actor_mask, std::memory_order_release);
    hc_made = 0;
    if (!g_sh_ready) return;
    // Cancel any lingering cutscene entrance native media/video so the live backstage 3D feed takes over cleanly.
    if (static_cast<s32>(native_bits()) || static_cast<s32>(ring_song_bits())) music_off();
    story_v() = 0;
    story_a() = static_cast<s16>(arena);
    if (actor_mask != 0u) {
        tron_bg_ensure_loaded(actor_mask);
    }
}

void tron_story_live_clear_impl() {
    if (g_story_live_mask.exchange(0u, std::memory_order_acq_rel) != 0u) hc_made = 0;
    tron_bg_free();
    if (g_sh_ready && static_cast<s32>(story_v()) <= 0) story_a() = -1;
}

void tron_story_scene_reset_impl() {
    g_tron_bg_scene_pick = -1;
    if (g_story_live_mask.load(std::memory_order_acquire) == 0u) {
        tron_bg_free();
    }
}

// True if the arena has screens and a story video is active.
int tron_story_on_impl() {
    if (!g_sh_ready) return 0;
    return (static_cast<s32>(tron_screens()) && static_cast<s32>(story_v()) > 0) ? 1 : 0;
}

// Looks up the fixed world position and width of the big screen for arena `a`; writes them
// to the guest floats and returns 1, or 0 for arenas without an entry.
int tron_screen_place_impl(int a, u32 xyz_addr, u32 width_addr) {
    struct Place { s16 arena, x, y, z, w; };
    static constexpr Place tron_place[] = {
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
    for (const auto& p : tron_place) {
        if (p.arena != a) continue;
        const nm::view::Vec3fView xyz(xyz_addr);
        xyz.x() = static_cast<float>(p.x);
        xyz.y() = static_cast<float>(p.y);
        xyz.z() = static_cast<float>(p.z);
        nm::ref<f32>(width_addr) = static_cast<float>(p.w);
        return 1;
    }
    return 0;
}

// Decides what the screens show this frame: nothing, the live hard camera (during matches
// when enabled), or a video (story video, or an entrance with media running).
int tron_mode() {
    if (!g_sh_ready) return TM_NONE;
    const s32 mode = static_cast<s32>(nm::front_end_mode());
    if (static_cast<u32>(dbg_tron_any())) return static_cast<int>(static_cast<u32>(dbg_tron_any()));
    if (g_story_live_mask.load(std::memory_order_acquire) != 0u) {
        return (static_cast<s32>(tron_screens()) || arcade_view::arena_has_screens() || n_patch > 0) ? TM_LIVE : TM_NONE;
    }
    if (tron_story_on_impl()) return TM_VIDEO;
    const s32 st = active_entrance_step();
    if ((mode == 0 || mode == -2) && st > 0) {
        return (static_cast<s32>(tron_screens()) &&
                (static_cast<s32>(tron_v()) > 0 || (static_cast<s32>(native_bits()) & NATIVE_VIDEO)) &&
                static_cast<s32>(music_on()) &&
                static_cast<u32>(static_cast<s32>(nm::entering_entrant())) < 4u)
            ? TM_VIDEO
            : TM_NONE;
    }
    if (static_cast<s32>(native_bits())) music_off(); else music_on() = 0;
    if (mode == -2 || mode == -6) return static_cast<s32>(tron_live()) ? TM_LIVE : TM_NONE;
    return TM_NONE;
}

// Packs video id, mode, music flag and entering entrant into one word for QA readouts.
u32 tron_qa_impl() {
    if (!g_sh_ready) return 0u;
    return (static_cast<u32>(static_cast<s32>(tron_v())) & 0xFFFFu) |
           (static_cast<u32>(tron_mode()) << 16) |
           (static_cast<u32>(static_cast<s32>(music_on())) << 20) |
           ((static_cast<u32>(static_cast<s32>(nm::entering_entrant())) & 0xFu) << 24);
}

// Address of video frame buffer 0 or 1.
inline u32 vid_buf_at(int k) { return k ? TRON_FRAME_B : TRON_FRAME; }

// Per-frame video driver: handles songless entrances, then decodes the next video frame
// into the back buffer when its hold time has elapsed (looping at the end). When the host
// plays the video itself, only prepares a blank placeholder frame.
void tron_main_impl() {
    tron_songless_entrance();
    if (tron_mode() != TM_VIDEO) return;
    if ((static_cast<s32>(native_bits()) & NATIVE_VIDEO) && static_cast<s32>(music_on()) && !tron_story_on_impl()) {
        // Host-rendered video: fill the palette and pixels with a blank frame once.
        if (!static_cast<s32>(vid_ready())) {
            const P<u16> pal = nm::ptr<u16>(TRON_FRAME + 16u);
            for (u32 i = 0; i < 256u; i++) pal[static_cast<s32>(i)] = 0x0001u;
            const P<u32> pix = nm::ptr<u32>(TRON_FRAME + 16u + 512u);
            for (u32 i = 0; i < 1024u; i++) pix[static_cast<s32>(i)] = 0u;
            vid_front = 0; vid_ready() = 1;
        }
        return;
    }
    if (static_cast<s32>(vid_left()) > 0) { vid_left() -= 1; return; }
    // Decode the next frame; on failure wrap to frame 0.
    int t = 0;
    const u32 back = vid_buf_at(vid_front ^ 1);
    int r = call_media_tron_frame(static_cast<s32>(tron_v()), static_cast<int>(static_cast<s32>(vid_k())) + 1, back, 1, &t);
    if (r != 1) {
        vid_k() = -1;
        r = call_media_tron_frame(static_cast<s32>(tron_v()), 0, back, 1, &t);
        if (r != 1) return;
    }
    vid_k() += 1;
    vid_left() = t > 0 ? t : 4;
    vid_front ^= 1;
    vid_ready() = 1;
}

// Square root by 16 Newton iterations (no libm dependency).
float hc_sqrt(float v) {
    if (v <= 0.0f) return 0.0f;
    float x = v > 1.0f ? v : 1.0f;
    for (int i = 0; i < 16; i++) x = 0.5f * (x + v / x);
    return x;
}

// Builds the hard-camera view-projection matrices (full screen and inset variants) for an
// arbitrary eye/target pair, mirrors them to guest memory, and writes the two viewport records.
void hc_camera_at(const float eye[3], const float at[3]) {
    hc_cur_eye[0] = eye[0]; hc_cur_eye[1] = eye[1]; hc_cur_eye[2] = eye[2];
    const float ex = eye[0], ey = eye[1], ez = eye[2];
    float lx = at[0] - ex, ly = at[1] - ey, lz = at[2] - ez;
    float n = hc_sqrt(lx * lx + ly * ly + lz * lz);
    if (n < 1e-4f) { lx = 0.0f; ly = 0.0f; lz = -1.0f; } else { lx /= n; ly /= n; lz /= n; }
    float rx = -lz, rz = lx;
    n = hc_sqrt(rx * rx + rz * rz);
    if (n < 1e-4f) { rx = 1.0f; rz = 0.0f; } else { rx /= n; rz /= n; }
    const float ux = -rz * ly, uy = rz * lx - rx * lz, uz = rx * ly;
    const float v[16] = { rx, ux, -lx, 0,  0, uy, -ly, 0,  rz, uz, -lz, 0,
                          -(rx * ex + rz * ez), -(ux * ex + uy * ey + uz * ez), lx * ex + ly * ey + lz * ez, 1.0f };
    // Two projections: index 0 covers the whole image, index 1 the inset area inside the frame.
    for (int in = 0; in < 2; in++) {
        float p[16] = { 0 };
        float* vp = in ? hc_vp_in_local : hc_vp_all_local;
        const u32 vp_addr = in ? g_sh.hc_vp_in_addr : g_sh.hc_vp_all_addr;
        const P<f32> vp_guest = nm::ptr<f32>(vp_addr);
        p[0] = in ? (HC_COT * static_cast<float>(IN_Y1 - IN_Y0) / static_cast<float>(IN_X1 - IN_X0))
                  : (HC_COT * static_cast<float>(TRON_H) / static_cast<float>(TRON_W));
        p[5] = HC_COT;
        p[10] = (HC_NEAR + HC_FAR) / (HC_NEAR - HC_FAR);
        p[11] = -1.0f;
        p[14] = 2.0f * HC_NEAR * HC_FAR / (HC_NEAR - HC_FAR);
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 4; c++) {
                const float val = v[r * 4] * p[c] + v[r * 4 + 1] * p[4 + c] + v[r * 4 + 2] * p[8 + c] + v[r * 4 + 3] * p[12 + c];
                vp[r * 4 + c] = val;
                if (g_sh_ready && is_mod_ptr(vp_addr)) vp_guest[r * 4 + c] = val;
            }
        }
    }
    // Viewports for the full image and the inset rectangle.
    const P<u32> vp_full = nm::ptr<u32>(HC_VPORT);
    vp_full[0] = (TRON_W * 2u) << 16 | TRON_H * 2u;
    vp_full[1] = 511u << 16;
    vp_full[2] = (TRON_W * 2u) << 16 | TRON_H * 2u;
    vp_full[3] = 511u << 16;
    const P<u32> vp_in = nm::ptr<u32>(HC_VPORT_IN);
    vp_in[0] = (IN_X1 - IN_X0) / 2u << 16 | (IN_Y1 - IN_Y0) / 2u;
    vp_in[1] = 511u << 16;
    vp_in[2] = (IN_X1 + IN_X0) / 2u << 16 | (IN_Y1 + IN_Y0) / 2u;
    vp_in[3] = 511u << 16;
}

void hc_camera() {
    hc_hiac_init = false;
    hc_camera_at(hc_eye, hc_at);
}

// Dynamic Titantron hard-camera for Hell in a Cell matches: tracks active competitors (including
// climbing, rooftop brawls, falls, and stock replays) using live Bone-1 world matrices in GPU space.
void hc_camera_hiac() {
    native::HiacRenderSnapshot hsnap{};
    const bool have_snap = native::hiac_get_render_snapshot(&hsnap) && hsnap.active;
    const float roof_y = have_snap ? hsnap.roof_y : 470.0f;

    float min_x = 1e30f, max_x = -1e30f;
    float min_y = 1e30f, max_y = -1e30f;
    float min_z = 1e30f, max_z = -1e30f;
    int count = 0;
    const int n_slots = std::clamp(static_cast<int>(static_cast<u8>(nm::hud_player_count())), 2, static_cast<int>(NM_SLOTS_CAP));
    for (int s = 0; s < n_slots; ++s) {
        const u32 node = SIXA_80091CC0 + static_cast<u32>(s) * 0x1810u + 1u * 0xDCu;
        const nm::view::MtxFView wm(node + kBoneWorldMtxOff);
        const float bx = wm.m30(), by = wm.m31(), bz = wm.m32();
        if (bx == 0.0f && by == 0.0f && bz == 0.0f) continue;
        if (bx < -2500.0f || bx > 2500.0f || bz < -2500.0f || bz > 2500.0f) continue;
        min_x = std::min(min_x, bx); max_x = std::max(max_x, bx);
        min_y = std::min(min_y, by); max_y = std::max(max_y, by);
        min_z = std::min(min_z, bz); max_z = std::max(max_z, bz);
        count++;
    }
    float want_eye[3] = { 900.0f, 435.0f, 0.0f };
    float want_at[3]  = { 0.0f, 155.0f, 0.0f };
    if (count > 0) {
        const float cx = 0.5f * (min_x + max_x);
        const float cy = 0.5f * (min_y + max_y);
        const float cz = 0.5f * (min_z + max_z);
        const float span_xz = std::max(max_x - min_x, max_z - min_z);
        const float span_y  = max_y - min_y;
        const bool elevated = (max_y >= 200.0f) || (have_snap && (hsnap.any_on_roof || hsnap.any_climbing));
        const bool split_el = elevated && (min_y < 160.0f && span_y > 220.0f);
        if (!elevated) {
            want_at[0]  = std::clamp(cx * 0.55f, -340.0f, 340.0f);
            want_at[1]  = std::clamp(cy + 45.0f, 140.0f, 260.0f);
            want_at[2]  = std::clamp(cz * 0.55f, -340.0f, 340.0f);
            want_eye[0] = 900.0f + std::clamp(span_xz * 0.25f, 0.0f, 200.0f);
            want_eye[1] = 435.0f;
            want_eye[2] = std::clamp(cz * 0.30f, -260.0f, 260.0f);
        } else if (split_el) {
            // Split-level (e.g. one wrestler on roof, one in ring/floor): pull back & frame both levels
            want_at[0]  = std::clamp(cx * 0.65f, -360.0f, 360.0f);
            want_at[1]  = std::clamp(cy + 35.0f, 240.0f, roof_y + 40.0f);
            want_at[2]  = std::clamp(cz * 0.65f, -360.0f, 360.0f);
            want_eye[0] = 1080.0f + std::clamp(span_xz * 0.35f, 0.0f, 260.0f);
            want_eye[1] = std::clamp(max_y + 180.0f, roof_y + 90.0f, roof_y + 340.0f);
            want_eye[2] = std::clamp(cz * 0.35f - 110.0f, -380.0f, 380.0f);
        } else {
            // Rooftop / high climbing action: elevate hardcam to frame the roof clearly!
            want_at[0]  = std::clamp(cx * 0.72f, -380.0f, 380.0f);
            want_at[1]  = std::clamp(cy + 55.0f, roof_y - 20.0f, roof_y + 120.0f);
            want_at[2]  = std::clamp(cz * 0.72f, -380.0f, 380.0f);
            want_eye[0] = 940.0f + std::clamp(span_xz * 0.40f, 0.0f, 240.0f);
            want_eye[1] = std::clamp(max_y + 210.0f, roof_y + 160.0f, roof_y + 340.0f);
            want_eye[2] = std::clamp(cz * 0.40f - 120.0f, -380.0f, 380.0f);
        }
    }
    if (!hc_hiac_init) {
        for (int i = 0; i < 3; ++i) { hc_hiac_eye[i] = want_eye[i]; hc_hiac_at[i] = want_at[i]; }
        hc_hiac_init = true;
    } else {
        for (int i = 0; i < 3; ++i) {
            hc_hiac_eye[i] += (want_eye[i] - hc_hiac_eye[i]) * 0.14f;
            hc_hiac_at[i]  += (want_at[i]  - hc_hiac_at[i])  * 0.16f;
        }
    }
    hc_camera_at(hc_hiac_eye, hc_hiac_at);
}

// Frames the backstage speaker(s) in `live_mask` from a waist-to-head promo camera directly in front of them.
void hc_camera_backstage(u32 live_mask) {
    float min_x = 1e30f, max_x = -1e30f;
    float min_y = 1e30f, max_y = -1e30f;
    float sum_z = 0.0f;
    int count_slots = 0;
    int count_bones = 0;
    for (u32 s = 0; s < NM_SLOTS_CAP && s < 32u; s++) {
        if (((live_mask >> s) & 1u) == 0u) continue;
        bool slot_had_bones = false;
        const u32 slot_base = SIXA_80091CC0 + s * 0x1810u;
        for (u32 b = 1u; b <= 19u; b++) {
            const u32 node = slot_base + b * 0xDCu;
            const nm::view::MtxFView wm(node + kBoneWorldMtxOff);
            const float bx = wm.m30(), by = wm.m31(), bz = wm.m32();
            if (bx == 0.0f && by == 0.0f && bz == 0.0f) continue;
            if (bx < min_x) min_x = bx;
            if (bx > max_x) max_x = bx;
            if (by < min_y) min_y = by;
            if (by > max_y) max_y = by;
            if (b == 1u) { sum_z += bz; count_slots++; }
            count_bones++;
            slot_had_bones = true;
        }
        if (!slot_had_bones && s < 8u) {
            const auto pl = native::scene_place_get(static_cast<s32>(s));
            const float px = pl.x, py = pl.y, pz = pl.z;
            if (px - 22.0f < min_x) min_x = px - 22.0f;
            if (px + 22.0f > max_x) max_x = px + 22.0f;
            if (py < min_y) min_y = py;
            if (py + 135.0f > max_y) max_y = py + 135.0f;
            sum_z += pz;
            count_slots++;
        }
    }
    if (count_slots == 0) {
        hc_camera();
        return;
    }
    const float cx = 0.5f * (min_x + max_x);
    const float cz = sum_z / static_cast<float>(count_slots);
    const float span_x = (max_x > min_x) ? (max_x - min_x) : 48.0f;
    // Top of head geometry sits ~38 units above the highest bone (head bone ~130..135);
    // framing around max_y places the wrestler's waist/belt at the bottom and gives clean
    // headroom above the head below the dialogue bubble.
    const float top_y = (count_bones > 0) ? (max_y + 30.0f) : 165.0f;
    const float waist_y = (count_bones > 0) ? (min_y + (max_y - min_y) * 0.48f) : 64.0f;
    const float frame_h = (top_y - waist_y > 85.0f) ? (top_y - waist_y) : 100.0f;
    const float at_y = waist_y + frame_h * 0.36f;
    const float d_vert = (frame_h * 1.02f) / (2.0f / HC_COT);
    const float d_horiz = (span_x + 88.0f) / (4.0f / HC_COT);
    float dist = (d_vert > d_horiz) ? d_vert : d_horiz;
    if (dist < 200.0f) dist = 200.0f;
    const float at[3]  = { cx, at_y, cz };
    const float eye[3] = { cx + 10.0f, at_y + 4.0f, cz + dist };
    hc_camera_at(eye, at);
}

// Model-view-projection for a draw node: its world matrix times the active hard-camera VP.
void hc_mvp(u32 node, float* m) {
    const P<f32> wm = nm::ptr<f32>(node + kBoneWorldMtxOff);
    for (int r = 0; r < 4; r++) {
        const float a0 = wm[r * 4 + 0], a1 = wm[r * 4 + 1], a2 = wm[r * 4 + 2], a3 = wm[r * 4 + 3];
        for (int c = 0; c < 4; c++) m[r * 4 + c] = a0 * hc_vp[c] + a1 * hc_vp[4 + c] + a2 * hc_vp[8 + c] + a3 * hc_vp[12 + c];
    }
}

// Model-view-projection for a shifted/rotated backstage studio bone (re-centers around anchor and places at kTronBackstageZ).
void hc_mvp_shifted(u32 node, float ax, float az, float cy, float sy, float* m) {
    const P<f32> wm = nm::ptr<f32>(node + kBoneWorldMtxOff);
    for (int r = 0; r < 4; r++) {
        float a0 = wm[r * 4 + 0], a1 = wm[r * 4 + 1], a2 = wm[r * 4 + 2], a3 = wm[r * 4 + 3];
        if (r < 3) {
            const float nx = a0 * cy - a2 * sy;
            const float nz = a0 * sy + a2 * cy;
            a0 = nx; a2 = nz;
        } else {
            const float dx = a0 - ax;
            const float dz = a2 - az;
            a0 = dx * cy - dz * sy;
            a2 = dx * sy + dz * cy + kTronBackstageZ;
        }
        for (int c = 0; c < 4; c++) m[r * 4 + c] = a0 * hc_vp[c] + a1 * hc_vp[4 + c] + a2 * hc_vp[8 + c] + a3 * hc_vp[12 + c];
    }
}

// Emits commands that scissor to the inset rectangle, clear it and reset render state.
u32 inner_begin(u32 o) {
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xED000000u | IN_X0 << 12 | IN_Y0, IN_X1 << 12 | IN_Y1);
    emit_gfx(o, 0xEF300000u, 0u);
    emit_gfx(o, 0xF7000000u, 0x00010001u);
    emit_gfx(o, 0xF6000000u | (IN_X1 - 4u) << 12 | (IN_Y1 - 4u), IN_X0 << 12 | IN_Y0);
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xDE000000u, 0x01000010u);
    emit_gfx(o, 0xD7000002u, 0xFFFFFFFFu);
    emit_gfx(o, 0xD9C0F9FAu, 0u);
    emit_gfx(o, 0xD9FFFFFFu, 0x00200404u);
    emit_gfx(o, 0xE3000A01u, 0u);
    emit_gfx(o, 0xE3001001u, 0x8000u);
    return o;
}

// For each ring side, projects its two edge points and records whether the hard camera
// sees that side from the front (0) or behind (5), for choosing draw groups.
void hc_sides(const float* vp) {
    const nm::view::Vec3fView edges_a(nm::addr::ring_side_edge_points_a);
    const nm::view::Vec3fView edges_b(nm::addr::ring_side_edge_points_b);
    for (u32 i = 0; i < 4u; i++) {
        float sx[2];
        for (u32 e = 0; e < 2u; e++) {
            const nm::view::Vec3fView pt = e ? edges_b[i] : edges_a[i];
            const float x = pt.x(), y = pt.y(), z = pt.z();
            const float px = vp[0] * x + vp[4] * y + vp[8] * z + vp[12];
            const float pw = vp[2] * x + vp[6] * y + vp[10] * z + vp[14] + 1000.0f;
            sx[e] = px / pw;
        }
        hc_side[i] = sx[0] < sx[1] ? 5u : 0u;
    }
}

// Tracks nodes seen in both side groups (0 and 5) this session; returns 1 once a node has
// appeared in both, meaning its side must be recomputed for the hard camera.
int sided_find(u32 node, u8 f) {
    u32 i = (node >> 2) * 2654435761u % static_cast<u32>(SIDED_N);
    for (int k = 0; k < 16; k++, i = (i + 1u) % static_cast<u32>(SIDED_N)) {
        if (sided_node[i] == node) { sided_seen[i] |= (f == 5u ? 2u : 1u); return sided_seen[i] == 3u ? 1 : 0; }
        if (!sided_node[i]) { sided_node[i] = node; sided_seen[i] = (f == 5u ? 2u : 1u); return 0; }
    }
    return 0;
}

// Ring quadrant (0-3) of a point by which diagonals it lies beyond.
inline int quadrant(float X, float Z) { return (X + Z < 0.0f ? 2 : 0) | (X - Z < 0.0f ? 1 : 0); }

// True if any masked panel is still alive.
int masked_alive() {
    for (int i = 0; i < n_patch; i++) if (panel_masked(i) && panel_alive(i)) return 1;
    return 0;
}

// Builds the masked screen image: draws masked panels' own artwork as an alpha mask into
// TRON_MASKED, then blends the Titantron image over it through that mask.
u32 mask_compose(u32 o, u32 end) {
    if (!masked_alive() || o + nm::view::GfxView::kStride * 40u > end) return o;
    const u32 line = (TRON_W * 2u + 7u) / 8u;
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xFF100000u | (TRON_W - 1u), phys_addr(TRON_MASKED));
    emit_gfx(o, 0xED000000u, (TRON_W << 14) | (TRON_H << 2));
    emit_gfx(o, 0xEF300000u, 0u);
    emit_gfx(o, 0xF7000000u, 0u);
    emit_gfx(o, 0xF6000000u | ((TRON_W - 1u) * 4u << 12) | ((TRON_H - 1u) * 4u), 0u);
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xDE000000u, 0x01000010u);
    emit_gfx(o, 0xD7000002u, 0xFFFFFFFFu);
    emit_gfx(o, 0xD9C0F9FAu, 0u);
    emit_gfx(o, 0xD9FFFFFFu, 0x00200404u);
    emit_gfx(o, 0xE3000A01u, 0u);
    emit_gfx(o, 0xE3001001u, 0x8000u);
    emit_gfx(o, 0xDC080008u, phys_addr(HC_VPORT));
    emit_gfx(o, 0xED000000u, (TRON_W << 14) | (TRON_H << 2));
    // Draw each masked panel's original material into the mask target.
    for (int i = 0; i < n_patch; i++) {
        if (!panel_masked(i) || !panel_alive(i) || o + nm::view::GfxView::kStride * (patch[i].n + 32u) > end) continue;
        const u32 c = PANEL_COPY + PANEL_COPY_BYTES * static_cast<u32>(i);
        emit_gfx(o, 0xE7000000u, 0u);
        for (u32 k = 0; k + 1u < patch[i].n; k++) emit_gfx(o, patch[i].cmd[2u * k], patch[i].cmd[2u * k + 1u]);
        emit_gfx(o, 0xD9FEF9FFu, 0u);
        emit_gfx(o, 0xE200001Cu, 0x0F0A7200u);
        emit_gfx(o, 0xFCFFFFFFu, 0xFFFCF279u);
        emit_gfx(o, 0xDC38000Eu, phys_addr(c + 0x200u));
        emit_gfx(o, 0xDB0C0000u, 0x00010000u);
        emit_gfx(o, 0x01000000u | (patch[i].nv << 12) | ((patch[i].v0 + patch[i].nv) << 1), phys_addr(c));
        emit_gfx(o, 0xDE000000u, patch[i].geo);
    }
    // Composite the Titantron image over the mask with a textured rectangle.
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xEF000CF0u, 0x0F0A4300u);
    emit_gfx(o, 0xFCFFFFFFu, 0xFFFCF279u);
    emit_gfx(o, 0xFD100000u | (TRON_W - 1u), phys_addr(TRON_IMG));
    emit_gfx(o, 0xF5100000u | (line << 9), 0x07000000u);
    emit_gfx(o, 0xE6000000u, 0u);
    emit_gfx(o, 0xF4000000u, 0x07000000u | ((TRON_W - 1u) << 14) | ((TRON_H - 1u) << 2));
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xF5100000u | (line << 9), 0x00080200u);
    emit_gfx(o, 0xF2000000u, ((TRON_W - 1u) * 4u << 12) | ((TRON_H - 1u) * 4u));
    emit_gfx(o, 0xE4000000u | ((TRON_W * 4u) << 12) | (TRON_H * 4u), 0u);
    emit_gfx(o, 0xE1000000u, 0u);
    emit_gfx(o, 0xF1000000u, 0x04000400u);
    emit_gfx(o, 0xE7000000u, 0u);
    if (g_sh_ready) dbg_tron_at(14) += 1u;
    return o;
}

// Builds the hard-camera display list for buffer `slot`: gathers this frame's draw items,
// re-sorts them back to front for the fixed camera, and emits matrices, vertex loads and
// draw calls that render the ring into the small Titantron image.
void tron_hardcam_build_impl(s32 slot) {
    hc_slot = -1;
    tron_hold_anim();
    if (!g_sh_ready) return;
    const u32 live_mask = g_story_live_mask.load(std::memory_order_acquire);
    if (slot < 0 || slot > 1 || tron_mode() != 1 || !(n_patch || static_cast<u32>(dbg_tron_any()) || arcade_view::arena_has_screens() || live_mask != 0u)) return;
    if (live_mask != 0u) {
        hc_camera_backstage(live_mask);
        hc_made = 0;
    } else if (native::hiac_is_active() || native::hiac_is_entrance_active()) {
        hc_camera_hiac();
        hc_made = 0;
    } else if (!hc_made) {
        hc_camera();
        hc_made = 1;
    }
    const int framed = n_patch ? tron_framed : 0;
    hc_vp = framed ? hc_vp_in_local : hc_vp_all_local;
    const u32 vp_addr = framed ? g_sh.hc_vp_in_addr : g_sh.hc_vp_all_addr;
    hc_sides(hc_vp);
    arcade_view::set_tron(vp_addr, g_sh.hc_item_of_addr);
    const float K = static_cast<float>(static_cast<f64>(nm::ref<f64>(nm::addr::nm_cull_k)));
    const s32 n = static_cast<s16>(nm::draw_list_count());
    const P<u32> draw_items = nm::ptr<u32>(nm::addr::frame_draw_list);
    const P<u8> item_group_map = nm::ptr<u8>(nm::addr::draw_kind1_tag_map);
    s32 m = 0;
    // Collect visible items, fix up side-dependent groups, cull, and insertion-sort by depth.
    for (s32 i = 0; i < n && m < HC_ITEMS; i++) {
        const u32 it_addr = draw_items[i];
        if (!is_game_ptr(it_addr)) continue;
        const nm::view::DrawObjectView obj(it_addr);
        const u32 node_addr = static_cast<u32>(static_cast<s32>(obj.word_4()));
        const u32 kind = static_cast<u32>(static_cast<s32>(obj.flags()));
        if (!is_game_ptr(node_addr) || kind > 1u) continue;
        bool bg_node = false;
        if (live_mask != 0u) {
            const bool is_wrestler_bone = (node_addr >= SIXA_80091CC0 && node_addr < SIXA_80091CC0 + NM_SLOTS_CAP * 0x1810u);
            if (is_wrestler_bone) {
                const u32 wslot = (node_addr - SIXA_80091CC0) / 0x1810u;
                if (wslot >= 32u || ((live_mask >> wslot) & 1u) == 0u) continue;
            } else if (is_tron_bg_node(node_addr)) {
                bg_node = true;
            } else {
                // Also include held backstage props (such as a microphone) positioned near our backstage studio (z ~ -3200).
                const nm::view::MtxFView wm(node_addr + kBoneWorldMtxOff);
                const float wz = wm.m32();
                if (wz > -2400.0f || wz < -4000.0f) continue;
            }
        }
        const nm::view::BoneView bone(node_addr);
        u8 f = bone.hidden();
        if ((!bg_node && (f & nm::consts::WrestlerFlags::Misc::kBoneHidden) != 0u) ||
            static_cast<s8>(bone.own_display_list()) != 0) continue;
        if (bg_node && static_cast<s32>(obj.pool()) == 0 && static_cast<s32>(bone.display_list()) == 0) continue;
        if (live_mask == 0u) {
            // Wrestler or announcer parts: pick the ring-side group from the node's position.
            if (kind == 1u && (f == 0u || f == 5u) &&
                ((node_addr >= SIXA_80091CC0 && node_addr < SIXA_80091CC0 + 0x1810u * NM_SLOTS_CAP) ||
                 (arcade_announce_free_native() && arcade_announce_owner_native(node_addr) - 1u < 2u))) {
                const nm::view::MtxFView wm(node_addr + kBoneWorldMtxOff);
                const float X = wm.m30(), Z = wm.m32();
                f = hc_side[quadrant(X, Z)];
            } else if ((f == 0u || f == 5u) && sided_find(node_addr, f)) {
                const float cx = obj.centre_x(), cy = obj.centre_y(), cz = obj.centre_z();
                float M[16];
                const P<f32> wm = nm::ptr<f32>(node_addr + kBoneWorldMtxOff);
                for (int r = 0; r < 16; r++) M[r] = wm[r];
                const float X = cx * M[0] + cy * M[4] + cz * M[8] + M[12];
                const float Z = cx * M[2] + cy * M[6] + cz * M[10] + M[14];
                f = hc_side[quadrant(X, Z)];
                dbg_tron_at(12) += 1u;
            }
        }
        float mv[16];
        if (bg_node) hc_mvp_shifted(node_addr, g_tron_bg_anchor[0], g_tron_bg_anchor[1], g_tron_bg_cs[0], g_tron_bg_cs[1], mv);
        else hc_mvp(node_addr, mv);
        const float cx = obj.centre_x(), cy = obj.centre_y(), cz = obj.centre_z();
        const float x = cx * mv[0] + cy * mv[4] + cz * mv[8] + mv[12];
        const float y = cx * mv[1] + cy * mv[5] + cz * mv[9] + mv[13];
        const float z = cx * mv[2] + cy * mv[6] + cz * mv[10] + mv[14];
        // Cull model items outside the camera cone (relaxed for backstage close-ups so gesturing limbs stay intact).
        if (kind == 1u && live_mask == 0u) {
            const float w = z + 150.0f;
            if (w <= 0.0f || x > K * w || -x > K * w || y > K * w || -y > K * w) continue;
        }
        const float key = (static_cast<float>(obj.depth_bias()) + z) * 1024.0f + hc_sqrt(x * x + y * y);
        int k = m++;
        while (k > 0 && hc_it[k - 1].key < key) { hc_it[k] = hc_it[k - 1]; k--; }
        hc_it[k].item = it_addr; hc_it[k].key = key; hc_it[k].kind = bg_node ? 0u : static_cast<u8>(kind);
        hc_it[k].group = (live_mask != 0u) ? 0u : ((kind == 1u) ? static_cast<u8>(item_group_map[static_cast<s32>(f)]) : f);
    }
    // Start the list: target the Titantron image, clear it and reset render state.
    u32 o = HC_DL + HC_DL_BYTES * static_cast<u32>(slot);
    const u32 start = o;
    const u32 end = o + HC_DL_BYTES - 64u - (masked_alive() ? MASK_BYTES : 0u);
    const u32 mtx = HC_MTX + HC_MTX_N * nm::consts::RecordSize::kMtxF * static_cast<u32>(slot);
    u32 n_mtx = 0u;
    const u32 bg_fill = (live_mask != 0u && !g_tron_bg_loaded) ? 0x19531953u : 0x00010001u;
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xFF100000u | (TRON_W - 1u), phys_addr(TRON_IMG));
    emit_gfx(o, 0xED000000u, (TRON_W << 14) | (TRON_H << 2));
    emit_gfx(o, 0xEF300000u, 0u);
    emit_gfx(o, 0xF7000000u, bg_fill);
    emit_gfx(o, 0xF6000000u | ((TRON_W - 1u) * 4u << 12) | ((TRON_H - 1u) * 4u), 0u);
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xDE000000u, 0x01000010u);
    emit_gfx(o, 0xD7000002u, 0xFFFFFFFFu);
    emit_gfx(o, 0xD9C0F9FAu, 0u);
    emit_gfx(o, 0xD9FFFFFFu, 0x00200404u);
    emit_gfx(o, 0xE3000A01u, 0u);
    emit_gfx(o, 0xE3001001u, 0x8000u);
    emit_gfx(o, 0xDC080008u, phys_addr(HC_VPORT));
    emit_gfx(o, 0xED000000u, (TRON_W << 14) | (TRON_H << 2));
    // Framed screens: draw the frame artwork first, then restrict drawing to the inset.
    if (framed) {
        o = panels_draw(o, end, 0);
        o = inner_begin(o);
        if (live_mask != 0u) {
            emit_gfx(o, 0xE7000000u, 0u);
            emit_gfx(o, 0xEF300000u, 0u);
            emit_gfx(o, 0xF7000000u, bg_fill);
            emit_gfx(o, 0xF6000000u | (IN_X1 - 4u) << 12 | (IN_Y1 - 4u), IN_X0 << 12 | IN_Y0);
            emit_gfx(o, 0xE7000000u, 0u);
            emit_gfx(o, 0xDE000000u, 0x01000010u);
            emit_gfx(o, 0xD7000002u, 0xFFFFFFFFu);
            emit_gfx(o, 0xD9C0F9FAu, 0u);
            emit_gfx(o, 0xD9FFFFFFu, 0x00200404u);
            emit_gfx(o, 0xE3000A01u, 0u);
            emit_gfx(o, 0xE3001001u, 0x8000u);
        }
        emit_gfx(o, 0xDC080008u, phys_addr(HC_VPORT_IN));
        emit_gfx(o, 0xED000000u | IN_X0 << 12 | IN_Y0, IN_X1 << 12 | IN_Y1);
    }
    u32 groups = 0u;
    const P<u32> item_of = nm::ptr<u32>(g_sh.hc_item_of_addr + static_cast<u32>(slot) * HC_MTX_N * 4u);
    bool is_full = false;
    u32 w13_emitted = 0u;
    // Emit the items pass by pass (group, kind); each item chain gets matrices and vertex
    // loads first, then its draw lists with tint colours (and WWE '13 wrestlers get native skinning).
    for (int p = 0; p < 8 && !is_full; p++) {
        for (int k = 0; k < m && !is_full; k++) {
            if (hc_it[k].group != hc_passes[p][0] || hc_it[k].kind != hc_passes[p][1]) continue;
            const u32 h = hc_it[k].item;
            for (u32 it_addr = h; is_game_ptr(it_addr); it_addr = static_cast<u32>(nm::view::DrawObjectView(it_addr).next_u())) {
                if (n_mtx >= HC_MTX_N || o >= end) { is_full = true; break; }
                const nm::view::DrawObjectView obj(it_addr);
                const u32 node_addr = static_cast<u32>(static_cast<s32>(obj.word_4()));
                u32 wbone = 0u, wtag = 0u;
                if (hc_w13_wrestler_node(node_addr, wbone, wtag) >= 0) continue;
                if (is_mod_ptr(g_sh.hc_item_of_addr)) item_of[static_cast<s32>(n_mtx)] = it_addr;
                const u32 a = mtx + nm::consts::RecordSize::kMtxF * n_mtx++;
                float mv[16];
                if (live_mask != 0u && is_tron_bg_node(node_addr)) {
                    hc_mvp_shifted(node_addr, g_tron_bg_anchor[0], g_tron_bg_anchor[1], g_tron_bg_cs[0], g_tron_bg_cs[1], mv);
                } else {
                    hc_mvp(node_addr, mv);
                }
                mtx_fixed(mv, a);
                emit_gfx(o, 0xDC38000Eu, phys_addr(a));
                emit_gfx(o, 0xDB0C0000u, 0x00010000u);
                const u32 v = static_cast<u32>(static_cast<s32>(obj.mesh()));
                if (!v) continue;
                u32 va = phys_addr(v);
                u32 cnt = static_cast<u32>(static_cast<s16>(obj.point_count()));
                u32 first = static_cast<u32>(static_cast<s16>(obj.first_point()));
                while (cnt > 32u && o < end) {
                    first += 32u; cnt -= 32u;
                    emit_gfx(o, 0x01020000u | ((first & 0x7Fu) << 1), va);
                    va += 0x200u;
                }
                emit_gfx(o, 0x01000000u | ((cnt & 0xFFu) << 12) | (((first + cnt) & 0x7Fu) << 1), va);
            }
            if (is_full) break;
            for (u32 it_addr = h; is_game_ptr(it_addr); it_addr = static_cast<u32>(nm::view::DrawObjectView(it_addr).next_u())) {
                if (o >= end) { is_full = true; break; }
                const nm::view::DrawObjectView obj(it_addr);
                const u32 node_addr = static_cast<u32>(static_cast<s32>(obj.word_4()));
                u32 wbone = 0u, wtag = 0u;
                const int wslot = hc_w13_wrestler_node(node_addr, wbone, wtag);
                if (wslot >= 0) {
                    if (wbone >= 1u && wbone <= 19u && !(w13_emitted & (1u << static_cast<u32>(wslot)))) {
                        if (n_mtx >= HC_MTX_N || o + 16u >= end) { is_full = true; break; }
                        w13_emitted |= (1u << static_cast<u32>(wslot));
                        if (is_mod_ptr(g_sh.hc_item_of_addr)) item_of[static_cast<s32>(n_mtx)] = it_addr;
                        const u32 a = mtx + nm::consts::RecordSize::kMtxF * n_mtx++;
                        float mv[16]; hc_mvp(node_addr, mv); mtx_fixed(mv, a);
                        emit_gfx(o, 0xDC38000Eu, phys_addr(a));
                        const u32 w13_id = (wtag >> 8) & 0xFFFu;
                        const u32 costume = wtag & 0xFu;
                        const u32 payload = (static_cast<u32>(wslot) << 24) | (wbone << 16) | (w13_id << 4) | costume;
                        emit_gfx(o, wwe13_wrestler::G_EX_WWE13_WRESTLER, payload);
                    }
                    continue;
                }
                const nm::view::BoneView bone(node_addr);
                u32 dl = native::hd_zdl_orig(arcade_announce_zdl_orig_native(static_cast<u32>(static_cast<s32>(obj.pool()))));
                const u32 bone_dl = static_cast<u32>(static_cast<s32>(bone.display_list()));
                if (hc_it[k].kind == 0u && bone_dl) dl = bone_dl;
                if (!dl) continue;
                if (static_cast<s8>(bone.own_display_list()) == 0) {
                    const u32 c = (static_cast<u8>(bone.part_flag_6()) & 0xFu) * 4u +
                                  static_cast<u32>(static_cast<s16>(nm::colour_tint_frame())) * 16u;
                    emit_gfx(o, 0xFA000000u, nm::ref<u32>(nm::addr::colour_tint_amounts + c));
                    emit_gfx(o, nm::consts::Gbi::kSetEnvColor, nm::ref<u32>(nm::addr::colour_tint_signs + c));
                }
                emit_gfx(o, 0xDE000000u, phys_addr(dl));
            }
            if (is_full) break;
            groups++;
        }
    }
    // Finish: masked composite, restore the colour image (address filled in later), end list.
    if (is_full) {
        dbg_tron_at(10) += 1u;
    }
    o = mask_compose(o, start + HC_DL_BYTES - 64u);
    emit_gfx(o, 0xE7000000u, 0u);
    hc_pic_word = o + 4u;
    emit_gfx(o, 0xFF1001DFu, 0u);
    emit_gfx(o, 0xDE000000u, 0x01000010u);
    emit_gfx(o, 0xDF000000u, 0u);
    hc_slot = slot;
    dbg_tron_at(2) = static_cast<u32>(m);
    dbg_tron_at(3) = n_mtx;
    dbg_tron_at(4) = groups;
    dbg_tron_at(5) = o - start;
    if (o - start > static_cast<u32>(dbg_tron_at(8))) dbg_tron_at(8) = o - start;
    if (n_mtx > static_cast<u32>(dbg_tron_at(9))) dbg_tron_at(9) = n_mtx;
}

// Inserts a call to the prebuilt hard-camera list into the frame's display list, after
// patching in the real colour image address.
void hardcam_pass(u32 gfxp) {
    if (hc_slot < 0 || hc_slot != layer_slot || !frame_pic) return;
    nm::ref<u32>(hc_pic_word) = phys_addr(frame_pic);
    const nm::view::GfxCursorView cursor(gfxp);
    u32 g = P<void>(cursor.next()).a;
    emit_gfx(g, 0xDE000000u, phys_addr(HC_DL + HC_DL_BYTES * static_cast<u32>(hc_slot)));
    cursor.next() = P<void>(g);
    hc_slot = -1;
    img_passes++;
    if (g_sh_ready) dbg_tron_at(0) += 1u;
}

// Builds and inserts the list that draws the current video frame (a 64x64 CI8 image drawn
// as two halves) into the Titantron image; before a frame is ready it shows the panels'
// original artwork instead.
void video_pass(u32 gfxp) {
    if (!frame_pic) return;
    vid_buf ^= 1;
    u32 o = VID_DL + VID_DL_BYTES * static_cast<u32>(vid_buf);
    const u32 start = o, end = o + VID_DL_BYTES - 256u;
    // Target the Titantron image, clear it and reset render state.
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xFF100000u | (TRON_W - 1u), phys_addr(TRON_IMG));
    emit_gfx(o, 0xED000000u, (TRON_W << 14) | (TRON_H << 2));
    emit_gfx(o, 0xEF300000u, 0u);
    emit_gfx(o, 0xF7000000u, 0x00010001u);
    emit_gfx(o, 0xF6000000u | ((TRON_W - 1u) * 4u << 12) | ((TRON_H - 1u) * 4u), 0u);
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xDE000000u, 0x01000010u);
    emit_gfx(o, 0xD7000002u, 0xFFFFFFFFu);
    emit_gfx(o, 0xD9C0F9FAu, 0u);
    emit_gfx(o, 0xD9FFFFFFu, 0x00200404u);
    emit_gfx(o, 0xE3000A01u, 0u);
    emit_gfx(o, 0xE3001001u, 0x8000u);
    if (!hc_made) { hc_camera(); hc_made = 1; }
    emit_gfx(o, 0xDC080008u, phys_addr(HC_VPORT));
    emit_gfx(o, 0xED000000u, (TRON_W << 14) | (TRON_H << 2));
    // Choose the full image or the inset rectangle, and draw frame artwork as needed.
    const int framed = tron_framed;
    const u32 x0 = framed ? IN_X0 : 0u;
    const u32 x1 = framed ? IN_X1 : TRON_W * 4u;
    const u32 y0 = framed ? IN_Y0 : 0u;
    const u32 y1 = framed ? IN_Y1 : TRON_H * 4u;
    const int vr = g_sh_ready ? static_cast<int>(static_cast<s32>(vid_ready())) : 0;
    if (!vr) o = panels_draw(o, end, 1);
    else if (framed) { o = panels_draw(o, end, 0); o = inner_begin(o); }
    // Draw the decoded frame: load the palette, then two 64x32 texture halves.
    if (vr) {
        const u32 fr = vid_buf_at(vid_front), pal = fr + 16u, tex = fr + 16u + 512u, ym = (y0 + y1) / 2u;
        emit_gfx(o, 0xE7000000u, 0u);
        emit_gfx(o, 0xEF00ACF0u, 0x0F0A4000u);
        emit_gfx(o, 0xFCFFFFFFu, 0xFFFCF279u);
        emit_gfx(o, 0xFD100000u, phys_addr(pal));
        emit_gfx(o, 0xE8000000u, 0u);
        emit_gfx(o, 0xF5000100u, 0x07000000u);
        emit_gfx(o, 0xE6000000u, 0u);
        emit_gfx(o, 0xF0000000u, 0x073FC000u);
        emit_gfx(o, 0xE7000000u, 0u);
        for (u32 h = 0; h < 2u; h++) {
            const u32 ya = h ? ym : y0, yb = h ? y1 : ym;
            emit_gfx(o, 0xFD48003Fu, phys_addr(tex + h * 2048u));
            emit_gfx(o, 0xF5481000u, 0x07000000u);
            emit_gfx(o, 0xE6000000u, 0u);
            emit_gfx(o, 0xF4000000u, 0x07000000u | (63u << 14) | (31u << 2));
            emit_gfx(o, 0xE7000000u, 0u);
            emit_gfx(o, 0xF5481000u, 0x00080200u);
            emit_gfx(o, 0xF2000000u, (63u * 4u) << 12 | (31u * 4u));
            emit_gfx(o, 0xE4000000u | x1 << 12 | yb, x0 << 12 | ya);
            emit_gfx(o, 0xE1000000u, 0u);
            emit_gfx(o, 0xF1000000u, (64u * 4096u / (x1 - x0)) << 16 | (32u * 4096u / (yb - ya)));
        }
    }
    // Finish with the masked composite and hand the list to the frame.
    o = mask_compose(o, start + VID_DL_BYTES - 64u);
    emit_gfx(o, 0xE7000000u, 0u);
    emit_gfx(o, 0xFF1001DFu, phys_addr(frame_pic));
    emit_gfx(o, 0xDE000000u, 0x01000010u);
    emit_gfx(o, 0xDF000000u, 0u);
    const nm::view::GfxCursorView cursor(gfxp);
    u32 g = P<void>(cursor.next()).a;
    emit_gfx(g, 0xDE000000u, phys_addr(VID_DL + VID_DL_BYTES * static_cast<u32>(vid_buf)));
    cursor.next() = P<void>(g);
    img_passes++;
    if (g_sh_ready) dbg_tron_at(11) += 1u;
}

// Marks the end of a scene layer: tears patches down when the screens are off, otherwise
// refreshes patches, scans the new scene for screens, and on the last camera run inserts
// the hard-camera or video pass.
void tron_scene_end_impl(u32 gfxp) {
    if (!is_game_ptr(gfxp)) return;
    const u32 end = P<void>(nm::view::GfxCursorView(gfxp).next()).a;
    if (g_sh_ready) dbg_tron_at(1) += 1u;
    const int m = tron_mode();
    if (g_sh_ready) {
        dbg_tron_at(6) = frame_pic;
        dbg_tron_at(7) = static_cast<u32>(m) | (static_cast<u32>(n_patch) << 8) |
                         (static_cast<u32>(layer_first) << 16) | (static_cast<u32>(last_first_was) << 24);
    }
    if (m == TM_NONE) {
        if (n_patch) unpatch_all();
        seen_n = 0; scene_head = 0u; img_passes = 0; img_ready = 0;
        return;
    }
    // First layer of a frame: publish the image and derive framed mode from panels seen.
    if (layer_first == 0) {
        if (img_passes > 0) img_ready = 1;
        panels_show(TRON_IMG);
        seen_last = seen_mask; seen_mask = 0u;
        if (seen_last) {
            int far = 0;
            for (int i = 0; i < n_patch; i++) if (((seen_last >> i) & 1u) && patch[i].framed) far = 1;
            tron_framed = far;
        }
    }
    panels_find(end);
    const int last_run = (layer_next >= layer_n) ? 1 : 0;
    if (m == TM_LIVE && last_run) hardcam_pass(gfxp);
    if (m == TM_VIDEO && last_run) video_pass(gfxp);
    scene_head = 0u;
}

// ---- Mod-callable exports ----

// Export called once at startup: copies shared state addresses and callback ids into g_sh.
void tron_bind_impl(const u32* words) {
    g_sh.tron_live_addr               = words[0];
    g_sh.tron_screens_addr            = words[1];
    g_sh.dbg_tron_addr                = words[2];
    g_sh.dbg_tron_any_addr            = words[3];
    g_sh.dbg_zclears_addr             = words[4];
    g_sh.dbg_zfill_addr               = words[5];
    g_sh.tron_v_addr                  = words[6];
    g_sh.vid_k_addr                   = words[7];
    g_sh.vid_left_addr                = words[8];
    g_sh.vid_ready_addr               = words[9];
    g_sh.music_on_addr                = words[10];
    g_sh.native_bits_addr             = words[11];
    g_sh.ring_song_bits_addr          = words[12];
    g_sh.tron_stop_fade_addr          = words[13];
    g_sh.story_v_addr                 = words[14];
    g_sh.story_a_addr                 = words[15];
    g_sh.hc_vp_all_addr               = words[16];
    g_sh.hc_vp_in_addr                = words[17];
    g_sh.hc_item_of_addr              = words[18];
    g_sh.panels_addr                  = words[19];
    g_sh.panels_count                 = words[20];
    g_sh.scratch_t_addr               = words[21];
    g_sh.fn_arena_current             = words[22];
    g_sh.fn_roster_folder_number      = words[23];
    g_sh.fn_arcade_entrant_video      = words[24];
    g_sh.fn_media_entrance_song_plays = words[25];
    g_sh.fn_media_tron_frame          = words[26];
    g_sh_ready = true;
}

// Export shim for tron_frame_begin_impl.
void exp_tron_frame_begin(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); tron_frame_begin_impl(_arg<0, u32>(rdram, ctx)); }
// Export shim for tron_scene_begin_impl.
void exp_tron_scene_begin(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); tron_scene_begin_impl(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx), _arg<2, s32>(rdram, ctx)); }
// Export shim for tron_scene_end_impl.
void exp_tron_scene_end(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); tron_scene_end_impl(_arg<0, u32>(rdram, ctx)); }
// Export shim for tron_hardcam_build_impl.
void exp_tron_hardcam_build(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); tron_hardcam_build_impl(_arg<0, s32>(rdram, ctx)); }
// Export: forget all patches without restoring them (their materials were reloaded).
void exp_tron_forget_patches(uint8_t*, recomp_context*) { n_patch = 0; }
// Export shim for tron_native_cancel_impl.
void exp_tron_native_cancel(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); tron_native_cancel_impl(); }
// Export shim for tron_ring_song_impl.
void exp_tron_ring_song(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); const s32 r = tron_ring_song_impl(_arg<0, u32>(rdram, ctx)); _return<s32>(ctx, r); }
// Export shim for tron_music_impl.
void exp_tron_music(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); const s32 r = tron_music_impl(_arg<0, s32>(rdram, ctx)); _return<s32>(ctx, r); }
// Export shim for tron_video_picked_impl.
void exp_tron_video_picked(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); tron_video_picked_impl(_arg<0, s32>(rdram, ctx)); }
// Export shim for tron_story_impl.
void exp_tron_story(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); tron_story_impl(_arg<0, s32>(rdram, ctx)); }
// Export shim for tron_story_on_impl.
void exp_tron_story_on(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, tron_story_on_impl()); }
// Export: sets the arena whose screens the story video should use.
void exp_tron_story_arena(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); if (g_sh_ready) story_a() = static_cast<s16>(_arg<0, s32>(rdram, ctx)); }
// Export shim for tron_screen_place_impl.
void exp_tron_screen_place(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, tron_screen_place_impl(_arg<0, s32>(rdram, ctx), _arg<1, u32>(rdram, ctx), _arg<2, u32>(rdram, ctx))); }
// Export shim for tron_qa_impl.
void exp_tron_qa(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<u32>(ctx, tron_qa_impl()); }
// Export shim for tron_main_impl.
void exp_tron_main(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); tron_main_impl(); }

}  // namespace

namespace native {

void bind_tron_share(const unsigned int* ptrs) { tron_bind_impl(ptrs); }
// Direct native entry: remember this frame's colour picture.
void tron_frame_begin(uint32_t picture) { tron_frame_begin_impl(picture); }
// Direct native entry: start of a scene layer.
void tron_scene_begin(uint32_t gfxp, int32_t slot, int32_t first) { tron_scene_begin_impl(gfxp, slot, first); }
// Direct native entry: end of a scene layer.
void tron_scene_end(uint32_t gfxp) { tron_scene_end_impl(gfxp); }
// Direct native entry: build the hard-camera list for `slot`.
void tron_hardcam_build(int32_t slot) { tron_hardcam_build_impl(slot); }
// Stops entrance music and media, fading over `fade` as passed to the host.
void tron_music_stop(int32_t fade) {
    if (!g_sh_ready) return;
    tron_stop_fade() = fade;
    tron_music_impl(0);
}
// Direct native entry: forget all patches without restoring them.
void tron_forget_patches() { n_patch = 0; }
// Direct native entry: set or clear the story video.
void tron_story_direct(int32_t v) { tron_story_impl(v); }
// Direct native entries for Story Mode live backstage 3D wrestler Titantron mode.
void tron_story_live_set(uint32_t actor_mask, int32_t arena) { tron_story_live_set_impl(actor_mask, arena); }
void tron_story_live_clear() { tron_story_live_clear_impl(); }
void tron_story_scene_reset() { tron_story_scene_reset_impl(); }
uint32_t tron_story_live_mask() { return g_story_live_mask.load(std::memory_order_relaxed); }
// Direct native entry: per-frame video driver.
void tron_main_direct(void) { tron_main_impl(); }
// Direct native entry: switch to video `v`.
void tron_video_picked_direct(int32_t v) { tron_video_picked_impl(v); }
// Direct native entry: packed QA status word.
uint32_t tron_qa_direct() { return tron_qa_impl(); }
void tron_hardcam_eye(float out_eye[3]) {
    if (!out_eye) return;
    out_eye[0] = hc_cur_eye[0];
    out_eye[1] = hc_cur_eye[1];
    out_eye[2] = hc_cur_eye[2];
}

}  // namespace native

// Registers all Titantron exports with the recomp overlay table.
void arcade_tron_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_tron_frame_begin", exp_tron_frame_begin);
    recomp::overlays::register_base_export("recomp_arcade_tron_scene_begin", exp_tron_scene_begin);
    recomp::overlays::register_base_export("recomp_arcade_tron_scene_end", exp_tron_scene_end);
    recomp::overlays::register_base_export("recomp_arcade_tron_hardcam_build", exp_tron_hardcam_build);
    recomp::overlays::register_base_export("recomp_arcade_tron_forget_patches", exp_tron_forget_patches);
    recomp::overlays::register_base_export("recomp_arcade_tron_native_cancel", exp_tron_native_cancel);
    recomp::overlays::register_base_export("recomp_arcade_tron_ring_song", exp_tron_ring_song);
    recomp::overlays::register_base_export("recomp_arcade_tron_music", exp_tron_music);
    recomp::overlays::register_base_export("recomp_arcade_tron_video_picked", exp_tron_video_picked);
    recomp::overlays::register_base_export("recomp_arcade_tron_story", exp_tron_story);
    recomp::overlays::register_base_export("recomp_arcade_tron_story_on", exp_tron_story_on);
    recomp::overlays::register_base_export("recomp_arcade_tron_story_arena", exp_tron_story_arena);
    recomp::overlays::register_base_export("recomp_arcade_tron_screen_place", exp_tron_screen_place);
    recomp::overlays::register_base_export("recomp_arcade_tron_qa", exp_tron_qa);
    recomp::overlays::register_base_export("recomp_arcade_tron_main", exp_tron_main);
}
