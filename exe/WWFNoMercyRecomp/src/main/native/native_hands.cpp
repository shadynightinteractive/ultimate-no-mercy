// native_hands.cpp -- native per-frame hand posing override migrated from mod/src/hands.c:
//   hands_frame (func_80016D2C): updates hand pose meshes/pictures every frame for both No Mercy
//   and WM2000/Revenge models across all 32 match slots, with tint-mode synchronization to prevent
//   Front-End 2-cycle combiner DLs surviving into matches.
//
// Reads the extras-patched WM2000 hand tables and RDRAM buffer addresses shared once at startup
// by mod/src/hands.c (recomp_arcade_hands_share), keeping zero game data in C++ source and
// preserving hdrfill.bin patching of wmport_files.h symbols inside the mod.
// Registered in tools/lift/native_overrides.json ("tier": "native").
#include <array>
#include <atomic>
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
#include "native_story_scene_slots.h"

namespace {

constexpr int MAX_SLOTS = nm::consts::Slots::kMaxWideSlots;
constexpr int MIN_SPAN  = nm::consts::Slots::kMaxEngineSlotCount;  // NM_SLOTS_MAX

// ---- 32-slot six-man engine RDRAM addresses (mod/src/six_addrs.h) ----
constexpr u32 RDRAM_MIN        = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX        = nm::consts::Memory::kReadableEnd;  // 512 MB extended KSEG0 (arcade.h GAME_RAM_TOP)
constexpr u32 NM_SLOT_WRESTLER = nm::addr::nm_slot_wrestler;
constexpr u32 WRESTLER_BASE    = nm::addr::wrestler_records;  // SIXA_80159990
constexpr u32 SIXA_BONES       = nm::addr::model_slot_bones;  // SIXA_80091CC0
constexpr u32 SIXA_PARTS       = nm::addr::model_slot_parts;  // SIXA_800A4050
constexpr u32 SIXA_DESC        = nm::addr::model_slot_records;  // SIXA_800A8980
constexpr u32 SIXA_POSE        = nm::addr::model_slot_hand_pose;  // SIXA_80076588
constexpr u32 SIXA_SHOWN       = nm::addr::model_slot_hand_part_marks;  // SIXA_80076590
constexpr u32 SIXA_DRAW        = nm::addr::hand_mesh_triple_pools;  // SIXA_800765A0
constexpr u32 SIXA_PICS        = nm::addr::hand_mesh_buffers;  // SIXA_800767E0
constexpr u32 SIXA_JOINTS      = nm::addr::six_hand_joints;  // SIXA_80076BC0
constexpr u32 SIXA_KIND        = nm::addr::model_slot_body_type;  // SIXA_80070D0A
constexpr u32 SIXA_SOCKO_KIND  = nm::addr::model_slot_superstars;  // SIXA_80076264

// Model descriptor WM2000/Revenge extension fields (mod/src/skel.h)
constexpr u32 SKEL_WM_HANDS    = 0x262u;
constexpr u32 SKEL_WM_FLAGS    = 0x264u;
constexpr u32 SKEL_MAGIC_AT    = 0x268u;
constexpr u32 SKEL_MAGIC_WM    = 0x574D324Bu;
constexpr u32 SKEL_WM_REV      = 0x80000000u;
constexpr u32 SKEL_WM_NMHANDS  = 0x40000000u;
constexpr u32 SKEL_WM_OWNHANDS = 0x10000000u;
constexpr u32 EXTRAS_WM2000    = 2u;

// RDRAM addresses of extras-patched tables & aligned N64 working buffers shared by mod/src/hands.c
struct HandsShare {
    u32 odd_files;      // u16[2][11]
    u32 even_files;     // u16[2][3][4]
    u32 pic_files;      // u16[4][2]
    u32 special_files;  // u16[4][2]
    u32 decal_files;    // u16[2]
    u32 pose_table;     // s8[4][20]
    u32 pool_buf;       // u32[4]
    u32 odd_buf;        // u8[2][11][16]
    u32 even_buf;       // u8[2][3][4][16]
    u32 pics_buf;       // u8[32][4][0x14]
    u32 special_buf;    // u8[4][0x14]
    u32 extras_in_addr; // u32* (&arcade_extras_in)
    s32 qa_hands;       // config qa_hands (0=off, 1=audit, 2=legacy 4-slot span)
};

HandsShare g_share{};
std::atomic<bool> g_shared{false};

// Per-slot state (keep/kept accessed across loader and match threads)
std::array<std::atomic<u8>, MAX_SLOTS> g_wmh_keep{};
std::array<std::atomic<u8>, MAX_SLOTS> g_wmh_kept{};

// Match-thread WM2000 hand loader & tint state
u32 g_wmh_ready = 0;
std::array<u8, MAX_SLOTS> g_wmh_pics_ready{};
std::array<u8, MAX_SLOTS> g_wmh_pics_tint{};
u8 g_wmh_special_ready = 0;
u8 g_wmh_special_tint = 0;

// QA diagnostics (active only when qa_hands != 0)
std::array<std::array<u32, 4>, MAX_SLOTS> g_qh_src{};
std::array<u8, MAX_SLOTS> g_qh_did{};
std::array<u32, MAX_SLOTS> g_qh_unposed{};
std::array<u32, MAX_SLOTS> g_qh_stale{};
std::array<std::array<u32, 4>, MAX_SLOTS> g_qh_bad{};
std::array<u32, MAX_SLOTS> g_qh_posed{};
std::array<u32, MAX_SLOTS> g_qh_changes{};
std::array<s8, MAX_SLOTS> g_qh_last_pose{};
u32 g_qh_frame = 0;
u32 g_qh_said = 0;

constexpr s8 WM_SIDE[4] = { 1, 1, 0, 0 };
constexpr s8 WM_BONE[4] = { 0x11, 0x12, 9, 10 };
constexpr s8 WM_LAST[4] = { 3, 10, 3, 10 };

// True if `a` lies inside the (extended) guest RAM range, i.e. is a plausible game pointer.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }

// Base of the model slot's bone array.
inline u32 bones_of(s32 slot)  { return SIXA_BONES  + static_cast<u32>(slot) * 0x1810u; }
// Base of the model slot's body-part array.
inline u32 parts_of(s32 slot)  { return SIXA_PARTS  + static_cast<u32>(slot) * 0x5B0u;  }
// Address of the model slot's descriptor record.
inline u32 desc_of(s32 slot)   { return SIXA_DESC   + static_cast<u32>(slot) * 0x270u;  }
// Address of the slot's current hand-pose byte.
inline u32 pose_of(s32 slot)   { return SIXA_POSE   + static_cast<u32>(slot);           }
// Address of the slot's four "currently shown" hand-piece marks.
inline u32 shown_of(s32 slot)  { return SIXA_SHOWN  + static_cast<u32>(slot) * 4u;      }
// Base of the slot's four hand draw-buffer triples.
inline u32 draw_of(s32 slot)   { return SIXA_DRAW   + static_cast<u32>(slot) * 0x90u;   }
// Base of the slot's four stock hand picture entries.
inline u32 pics_of(s32 slot)   { return SIXA_PICS   + static_cast<u32>(slot) * 0x50u;   }
// Base of the slot's four saved hand joints.
inline u32 joints_of(s32 slot) { return SIXA_JOINTS + static_cast<u32>(slot) * 0x40u;   }
// Address of the slot's body-type word.
inline u32 kind_of(s32 slot)   { return SIXA_KIND   + static_cast<u32>(slot) * 2u;      }

// Address and typed views of bone `k` / body part `k` within a model slot.
inline u32 bone_at(s32 slot, u32 k) { return bones_of(slot) + k * nm::consts::RecordSize::kBone; }
inline u32 part_at(s32 slot, u32 k) { return parts_of(slot) + k * nm::consts::RecordSize::kModelPart; }
inline nm::view::BoneView bone_view(s32 slot, u32 k) { return nm::view::BoneView(bone_at(slot, k)); }
inline nm::view::ModelPartView part_view(s32 slot, u32 k) { return nm::view::ModelPartView(part_at(slot, k)); }

// Shared-buffer entry for an odd (finger) piece mesh: [side][pose].
inline u32 wmh_odd_entry(u32 side, u32 pose) {
    return g_share.odd_buf + (side * 11u + pose) * 16u;
}
// Shared-buffer entry for an even (palm) piece mesh: [side][hand kind][pose].
inline u32 wmh_even_entry(u32 side, u32 kind, u32 pose) {
    return g_share.even_buf + ((side * 3u + kind) * 4u + pose) * 16u;
}
// Shared-buffer picture entry `i` of a model slot.
inline u32 wmh_pic_entry(u32 slot, u32 i) {
    return g_share.pics_buf + (slot * 4u + i) * 0x14u;
}
// Shared-buffer picture entry `i` used by the special pose (0x13).
inline u32 wmh_special_entry(u32 i) {
    return g_share.special_buf + i * 0x14u;
}

// Number of model slots to process: the HUD player count (4 if implausible), never below 6.
inline int nm_slot_span() {
    int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    if (n < 1 || n > MAX_SLOTS) n = 4;
    return n > MIN_SPAN ? n : MIN_SPAN;
}

// True if the descriptor carries the WM2000/Revenge import magic.
inline bool is_wm_origin(u32 desc) {
    return nm::ref<u32>(desc + SKEL_MAGIC_AT) == SKEL_MAGIC_WM;
}

// True if an imported Revenge model brings its own hand meshes.
inline bool own_hands(u32 desc) {
    return (nm::ref<u32>(desc + SKEL_WM_FLAGS) & (SKEL_WM_REV | SKEL_WM_OWNHANDS)) == (SKEL_WM_REV | SKEL_WM_OWNHANDS);
}

// True once the tables are shared, the WM2000 extras pack is installed and its hand files exist.
inline bool wm_hands_there() {
    if (!g_shared.load(std::memory_order_acquire)) return false;
    const u32 extras = nm::ref<u32>(g_share.extras_in_addr);
    return (extras & EXTRAS_WM2000) == EXTRAS_WM2000 &&
           nm::ref<u16>(g_share.odd_files) != 0u &&
           nm::ref<u16>(g_share.pic_files) != 0u;
}

// 1 if the global tint flag is set, else 0; pictures must be reloaded when this changes.
inline u8 cur_tint_mode() {
    return nm::tint_flag() != 0u ? 1u : 0u;
}

// Loads the four imported hand pictures for one slot, first freeing the old ones if they
// were built under a different tint mode. Does nothing if already loaded for this mode.
void wm_pics_load(u32 slot) {
    if (slot >= static_cast<u32>(MAX_SLOTS)) return;
    const u8 tint = cur_tint_mode();
    if (g_wmh_pics_ready[slot]) {
        if (g_wmh_pics_tint[slot] == tint) return;
        for (u32 i = 0; i < 4; i++) {
            native::chs_free_three_buffers(P<void>(wmh_pic_entry(slot, i)));
        }
        g_wmh_pics_ready[slot] = 0;
    }
    g_wmh_pics_ready[slot] = 1;
    g_wmh_pics_tint[slot] = tint;
    for (u32 i = 0; i < 4; i++) {
        const auto pair = nm::view::U16PairView(g_share.pic_files + i * 4u);
        const s32 tex = static_cast<s32>(static_cast<u16>(pair.first()));
        const s32 pal = static_cast<s32>(static_cast<u16>(pair.second()));
        native::cfg_set_entry_picture(P<void>(wmh_pic_entry(slot, i)), tex, pal);
    }
}

// Same as wm_pics_load but for the four shared special-pose pictures.
void wm_special_sync(void) {
    const u8 tint = cur_tint_mode();
    if (g_wmh_special_ready) {
        if (g_wmh_special_tint == tint) return;
        for (u32 i = 0; i < 4; i++) {
            native::chs_free_three_buffers(P<void>(wmh_special_entry(i)));
        }
        g_wmh_special_ready = 0;
    }
    g_wmh_special_ready = 1;
    g_wmh_special_tint = tint;
    for (u32 i = 0; i < 4; i++) {
        const auto pair = nm::view::U16PairView(g_share.special_files + i * 4u);
        const s32 tex = static_cast<s32>(static_cast<u16>(pair.first()));
        const s32 pal = static_cast<s32>(static_cast<u16>(pair.second()));
        native::cfg_set_entry_picture(P<void>(wmh_special_entry(i)), tex, pal);
    }
}

// One-time load of all imported hand meshes (both sides, every pose and hand kind) into a
// dedicated mesh pool, plus per-slot pictures; later calls only resync the special pictures.
void hands_wm_load(void) {
    if (g_wmh_ready) {
        wm_special_sync();
        return;
    }
    g_wmh_ready = 1;
    // Clear the pool header and allocate the mesh pool.
    const auto pool_words = nm::ptr<u32>(g_share.pool_buf);
    for (u32 i = 0; i < 4; i++) {
        pool_words[static_cast<s32>(i)] = 0u;
    }
    native::qcs_allocate_mesh_pool(P<void>(g_share.pool_buf), 0x778, 0x3A0);
    // Finger meshes: 2 sides x 11 poses.
    const auto odd_tbl = nm::ptr<u16>(g_share.odd_files);
    for (u32 s = 0; s < 2; s++) {
        for (u32 p = 0; p < 11; p++) {
            const s32 file = static_cast<s32>(static_cast<u16>(odd_tbl[static_cast<s32>(s * 11u + p)]));
            native::brc_load_pose_mesh(P<void>(wmh_odd_entry(s, p)), static_cast<s32>(g_share.pool_buf), file);
        }
    }
    // Palm meshes: 2 sides x 3 hand kinds x 4 poses.
    const auto even_tbl = nm::ptr<u16>(g_share.even_files);
    for (u32 s = 0; s < 2; s++) {
        for (u32 t = 0; t < 3; t++) {
            for (u32 p = 0; p < 4; p++) {
                const s32 file = static_cast<s32>(static_cast<u16>(even_tbl[static_cast<s32>((s * 3u + t) * 4u + p)]));
                native::brc_load_pose_mesh(P<void>(wmh_even_entry(s, t, p)), static_cast<s32>(g_share.pool_buf), file);
            }
        }
    }
    const u32 span = static_cast<u32>(nm_slot_span());
    for (u32 slot = 0; slot < span; slot++) {
        wm_pics_load(slot);
    }
    wm_special_sync();
}

// Copies the imported hand pictures over the slot's four hand body parts and invalidates the
// shown marks so every piece is redrawn. Returns false if any pointer involved is not valid yet.
bool wm_keep(s32 slot) {
    if (!nm::hand_meshes_loaded()) return false;
    wm_pics_load(static_cast<u32>(slot));
    const auto part_ids = nm::ptr<s8>(nm::addr::hand_picture_part_ids);
    // Validate every source and destination pointer before copying anything.
    for (u32 i = 0; i < 4; i++) {
        const s32 k = part_ids[static_cast<s32>(i)];
        const auto part = part_view(slot, static_cast<u32>(k));
        const u32 pic = wmh_pic_entry(static_cast<u32>(slot), i);
        if (!is_game_ptr(static_cast<u32>(static_cast<s32>(part.picture()))) ||
            !is_game_ptr(part.palette_u()) ||
            !is_game_ptr(nm::ref<u32>(pic + 0xCu)) ||
            !is_game_ptr(nm::ref<u32>(pic + 0x10u))) {
            return false;
        }
    }
    // Copy texture and palette, then force a repose.
    for (u32 i = 0; i < 4; i++) {
        const s32 k = part_ids[static_cast<s32>(i)];
        const auto part = part_view(slot, static_cast<u32>(k));
        const u32 pic = wmh_pic_entry(static_cast<u32>(slot), i);
        native::mem_copy_memory(static_cast<s32>(part.picture()),
                                static_cast<s32>(nm::ref<u32>(pic + 0xCu)),
                                static_cast<s32>(nm::ref<u32>(pic + 4u)));
        native::mem_copy_memory(static_cast<s32>(part.palette()),
                                static_cast<s32>(nm::ref<u32>(pic + 0x10u)), 0x200);
        nm::ref<u8>(pose_of(slot)) = 0u;
        nm::ref<u8>(shown_of(slot) + i) = 0xFFu;
    }
    return true;
}

// Poses the four hand pieces of an imported model from the shared pose table, redrawing
// only pieces whose mesh index changed; pose 0x13 uses the special pictures and a decal.
void hands_wm(s32 slot) {
    const u32 desc = desc_of(slot);
    if ((nm::ref<u32>(desc + SKEL_WM_FLAGS) & 4u) != 0u) return;
    const s32 pose = nm::ref<s8>(pose_of(slot));
    if (pose == 0x13) wm_special_sync();
    const s32 kind = nm::ref<s8>(desc + SKEL_WM_HANDS);
    // For each piece: skip if pinned to its last mesh or unchanged, else redraw from the pool.
    for (u32 i = 0; i < 4; i++) {
        const auto shown = nm::ref<s8>(shown_of(slot) + i);
        if (shown == WM_LAST[i]) continue;
        const s32 v = (pose >= 0 && pose < 20)
            ? static_cast<s32>(static_cast<s8>(nm::ref<s8>(g_share.pose_table + i * 20u + static_cast<u32>(pose))))
            : 0;
        if (v == shown) continue;
        shown = static_cast<s8>(v);
        const u32 src = (i & 1u)
            ? wmh_odd_entry(static_cast<u32>(WM_SIDE[i]), static_cast<u32>(v))
            : wmh_even_entry(static_cast<u32>(WM_SIDE[i]), static_cast<u32>(kind), static_cast<u32>(v));
        const u32 dst = (pose == 0x13 && i < 2)
            ? wmh_special_entry(i)
            : wmh_pic_entry(static_cast<u32>(slot), i);
        native::brc_draw_hand_pose(P<void>(draw_of(slot) + i * 0x24u), P<void>(bone_at(slot, static_cast<u32>(WM_BONE[i]))), P<void>(src), P<void>(dst));
        g_qh_src[static_cast<size_t>(slot)][i] = src;
        g_qh_did[static_cast<size_t>(slot)] = 1;
    }
    // Special pose: stamp the decal picture onto part 16.
    if (pose == 0x13) {
        const auto decal = nm::view::U16PairView(g_share.decal_files);
        const s32 d0 = static_cast<s32>(static_cast<u16>(decal.first()));
        const s32 d1 = static_cast<s32>(static_cast<u16>(decal.second()));
        native::htm_stamp_picture_on_part(P<void>(part_at(slot, 16)), d0, d1, 0xE0, 0x20, 0, 0);
    }
}

// QA audit (qa_hands != 0): every frame checks that each wrestler's hand draw objects are
// valid, visible and still point at the buffers last posed, logging the first 40 problems
// and a per-slot summary every 1800 frames to stderr.
void qa_hands_check() {
    if (!g_shared.load(std::memory_order_acquire) || g_share.qa_hands == 0) return;
    g_qh_frame++;
    int span = nm_slot_span();
    if (span > MAX_SLOTS) span = MAX_SLOTS;
    const auto slot_wrestlers = nm::ptr<s32>(NM_SLOT_WRESTLER);
    const auto pose_ptrs = nm::ptr<u32>(nm::addr::hand_pose_table_ptrs);
    const auto part_ids = nm::ptr<s8>(nm::addr::hand_picture_part_ids);
    for (s32 slot = 0; slot < span; slot++) {
        const s32 man = slot_wrestlers[slot];
        if (man <= 0) continue;
        const u32 desc = desc_of(slot);
        const auto desc_v = nm::view::CostumeDescriptorView(desc);
        const bool wm = is_wm_origin(desc) && (nm::ref<u32>(desc + SKEL_WM_FLAGS) & SKEL_WM_NMHANDS) == 0u;
        const bool kept = g_wmh_kept[static_cast<size_t>(slot)].load(std::memory_order_relaxed) != 0;
        const s8 pose = nm::ref<s8>(pose_of(slot));
        // Track pose changes and whether this slot was posed this frame.
        if (pose != g_qh_last_pose[static_cast<size_t>(slot)]) {
            g_qh_changes[static_cast<size_t>(slot)]++;
            g_qh_last_pose[static_cast<size_t>(slot)] = pose;
        }
        if (!wm || kept) g_qh_posed[static_cast<size_t>(slot)]++;
        if (wm && kept && !g_qh_did[static_cast<size_t>(slot)]) g_qh_unposed[static_cast<size_t>(slot)]++;
        g_qh_did[static_cast<size_t>(slot)] = 0;
        // Stock models: count frames where a shown mark disagrees with the pose table.
        if (!wm && (desc_v.skin_color() & 8u) == 0u) {
            for (u32 i = 0; i < 4; i++) {
                const s32 v = nm::ref<s8>(pose_ptrs[static_cast<s32>(i)] + static_cast<u32>(pose));
                if (v != nm::ref<s8>(shown_of(slot) + i)) {
                    g_qh_stale[static_cast<size_t>(slot)]++;
                    break;
                }
            }
        }
        // Inspect each hand piece's draw object and classify any fault.
        for (u32 i = 0; i < 4; i++) {
            const s32 k = wm ? static_cast<s32>(WM_BONE[i])
                             : static_cast<s32>(static_cast<s8>(part_ids[static_cast<s32>(i)]));
            const auto node = bone_view(slot, static_cast<u32>(k));
            const P<void> it_ptr = node.draw_object();
            const u32 it = it_ptr.a;
            const auto obj = nm::view::DrawObjectView(it);
            const char* why = nullptr;
            u32 a = 0, b = 0;
            if (!is_game_ptr(it)) { why = "no-draw-object"; a = it; }
            else if ((static_cast<u32>(static_cast<s32>(obj.flags())) & nm::consts::WrestlerFlags::Misc::kDrawObjectHidden) != 0u) {
                why = "hidden"; a = static_cast<u32>(static_cast<s32>(obj.flags()));
            }
            else if (obj.point_count() <= 0) {
                why = "no-points"; a = static_cast<u32>(static_cast<s32>(static_cast<s16>(obj.point_count())));
            }
            else if (!is_game_ptr(static_cast<u32>(static_cast<s32>(obj.mesh())))) {
                why = "no-vertices"; a = static_cast<u32>(static_cast<s32>(obj.mesh()));
            }
            else if (!is_game_ptr(static_cast<u32>(static_cast<s32>(obj.pool())))) {
                why = "no-list"; a = static_cast<u32>(static_cast<s32>(obj.pool()));
            }
            // Imported, kept hands: also compare the live buffers against the source mesh.
            else if (wm && kept && g_qh_src[static_cast<size_t>(slot)][i]) {
                const u32 d = draw_of(slot) + i * 0x24u;
                const u32 n = static_cast<u32>(static_cast<s32>(static_cast<s16>(nm::view::HandPoseStateView(d).index())));
                const u32 buf = n < 3 ? static_cast<u32>(nm::ptr<u32>(d + 8u)[static_cast<s32>(n)]) : 0u;
                const u32 lst = n < 3 ? static_cast<u32>(nm::ptr<u32>(d + 0x18u)[static_cast<s32>(n)]) : 0u;
                const auto src_v = nm::view::PoseMeshView(g_qh_src[static_cast<size_t>(slot)][i]);
                const u32 pts = static_cast<u32>(static_cast<s32>(src_v.points()));
                const u32 cnt = static_cast<u8>(static_cast<s8>(src_v.point_count()));
                const u32 obj_mesh = static_cast<u32>(static_cast<s32>(obj.mesh()));
                const u32 obj_pool = static_cast<u32>(static_cast<s32>(obj.pool()));
                const auto lst_gfx = nm::view::GfxView(lst);
                const u32 src_cmds = static_cast<u32>(static_cast<s32>(src_v.commands()));
                if (obj_mesh != buf || obj_pool != lst) {
                    why = "not-current-buffer"; a = obj_mesh; b = buf;
                } else if (lst_gfx[0].w0_u() != 0xDE000000u || lst_gfx[1].w0_u() != 0xDE000000u ||
                           lst_gfx[1].w1_u() != src_cmds - nm::consts::Memory::kRdramBase) {
                    why = "list-changed"; a = lst_gfx[1].w1_u(); b = src_cmds;
                } else if (cnt && is_game_ptr(pts) &&
                           (nm::ref<u32>(buf) != nm::ref<u32>(pts) ||
                            nm::ref<u32>(buf + (cnt - 1u) * nm::consts::RecordSize::kVertex) !=
                            nm::ref<u32>(pts + (cnt - 1u) * nm::consts::RecordSize::kVertex))) {
                    why = "points-changed"; a = nm::ref<u32>(buf); b = nm::ref<u32>(pts);
                }
            }
            // Count the fault and print it while under the message cap.
            if (why) {
                g_qh_bad[static_cast<size_t>(slot)][i]++;
                if (g_qh_said < 40u) {
                    g_qh_said++;
                    std::fprintf(stderr,
                        "hands QA: BAD frame %u slot %d man %d piece %u %s %u %u pose %d shown %d\n",
                        g_qh_frame, slot, man, i, why, a, b,
                        static_cast<int>(static_cast<s8>(nm::ref<s8>(pose_of(slot)))),
                        static_cast<int>(static_cast<s8>(nm::ref<s8>(shown_of(slot) + i))));
                    std::fflush(stderr);
                }
            }
        }
    }
    // Periodic per-slot summary.
    if (g_qh_frame % 1800u == 0u) {
        for (s32 slot = 0; slot < span; slot++) {
            const s32 man = slot_wrestlers[slot];
            if (man <= 0) continue;
            const u32 desc = desc_of(slot);
            std::fprintf(stderr,
                "hands QA: frame %u slot %d man %d wm %d flags %u kept %u bad %u/%u/%u/%u posed %u pose-changes %u unposed %u stale %u\n",
                g_qh_frame, slot, man, is_wm_origin(desc) ? 1 : 0,
                static_cast<u32>(nm::ref<u32>(desc + SKEL_WM_FLAGS)) >> 24,
                static_cast<unsigned>(g_wmh_kept[static_cast<size_t>(slot)].load(std::memory_order_relaxed)),
                g_qh_bad[static_cast<size_t>(slot)][0], g_qh_bad[static_cast<size_t>(slot)][1],
                g_qh_bad[static_cast<size_t>(slot)][2], g_qh_bad[static_cast<size_t>(slot)][3],
                g_qh_posed[static_cast<size_t>(slot)], g_qh_changes[static_cast<size_t>(slot)],
                g_qh_unposed[static_cast<size_t>(slot)], g_qh_stale[static_cast<size_t>(slot)]);
            std::fflush(stderr);
        }
    }
}

// Export called once at startup: copies the guest-side table and buffer addresses (and the
// qa_hands option) into g_share and marks them available.
void hands_bind_impl(const u32* ptr_arr) {
    g_share.odd_files      = ptr_arr[0];
    g_share.even_files     = ptr_arr[1];
    g_share.pic_files      = ptr_arr[2];
    g_share.special_files  = ptr_arr[3];
    g_share.decal_files    = ptr_arr[4];
    g_share.pose_table     = ptr_arr[5];
    g_share.pool_buf       = ptr_arr[6];
    g_share.odd_buf        = ptr_arr[7];
    g_share.even_buf       = ptr_arr[8];
    g_share.pics_buf       = ptr_arr[9];
    g_share.special_buf    = ptr_arr[10];
    g_share.extras_in_addr = ptr_arr[11];
    g_share.qa_hands       = static_cast<s32>(static_cast<u32>(ptr_arr[12]));
    g_shared.store(true, std::memory_order_release);
}

}  // namespace

// Requests that the next frame set up imported hands for `slot` (clears the kept state).
void native_hands_wm_keep(s32 slot) {
    if (slot >= 0 && slot < MAX_SLOTS) {
        g_wmh_keep[static_cast<size_t>(slot)].store(1u, std::memory_order_relaxed);
        g_wmh_kept[static_cast<size_t>(slot)].store(0u, std::memory_order_relaxed);
    }
}

// Drops any imported-hand request and state for `slot`, including its QA source record.
void native_hands_wm_reset(s32 slot) {
    if (slot < 0 || slot >= MAX_SLOTS) return;
    g_wmh_keep[static_cast<size_t>(slot)].store(0u, std::memory_order_relaxed);
    g_wmh_kept[static_cast<size_t>(slot)].store(0u, std::memory_order_relaxed);
    for (u32 i = 0; i < 4; i++) {
        g_qh_src[static_cast<size_t>(slot)][i] = 0u;
    }
}

// Registers the share export with the recomp overlay table.
void arcade_hands_register_exports() {}

namespace native {

void bind_hands_share(const unsigned int* ptrs) {
    hands_bind_impl(ptrs);
}

// Per-frame hand update. Services pending imported-hand requests, then for every active slot
// reposes the four hand pieces (imported path or stock tables) and stamps the special-pose
// decals on body types 6 and 8. Ends with the QA audit.
void hands_frame(void) {
    if (!nm::hand_meshes_loaded()) return;

    // Phase 1: handle keep requests - load the imported hand set and copy pictures for the slot.
    for (s32 slot = 0; slot < MAX_SLOTS; slot++) {
        if (!g_wmh_keep[static_cast<size_t>(slot)].exchange(0u, std::memory_order_relaxed)) continue;
        const u32 desc = desc_of(slot);
        if (!is_wm_origin(desc) || (nm::ref<u32>(desc + SKEL_WM_FLAGS) & SKEL_WM_NMHANDS) != 0u) continue;
        if (own_hands(desc) || !wm_hands_there()) {
            g_wmh_kept[static_cast<size_t>(slot)].store(0u, std::memory_order_relaxed);
            continue;
        }
        hands_wm_load();
        g_wmh_kept[static_cast<size_t>(slot)].store(wm_keep(slot) ? 1u : 0u, std::memory_order_relaxed);
    }

    // Phase 2: repose every slot in the active span (QA mode 2 limits it to four).
    int span = nm_slot_span();
    const bool fe_wide_scene = (nm::front_end_actor_mode() == 5 && native::scene_ext_state().fe_model_slots > 4);
    if (fe_wide_scene && span < native::scene_ext_state().fe_model_slots) {
        span = native::scene_ext_state().fe_model_slots;
    }
    if (span > MAX_SLOTS) span = MAX_SLOTS;
    if (g_shared.load(std::memory_order_acquire) && g_share.qa_hands == 2) span = 4;

    const auto wrestlers = nm::view::WrestlerView(WRESTLER_BASE);
    const auto pose_ptrs = nm::ptr<u32>(nm::addr::hand_pose_table_ptrs);
    const auto part_ids = nm::ptr<s8>(nm::addr::hand_picture_part_ids);
    const auto side_table = nm::ptr<s8>(nm::addr::hand_bone_side_table);
    const auto socko_kinds = nm::ptr<s16>(SIXA_SOCKO_KIND);

    for (s32 slot = 0; slot < span; slot++) {
        if (slot >= nm::consts::Slots::kFirstWideSlot && !fe_wide_scene &&
            wrestlers[slot].superstar() == nm::consts::Slots::kEmptySuperstar) continue;
        const u32 desc = desc_of(slot);
        const auto desc_v = nm::view::CostumeDescriptorView(desc);
        bool nmh = false;
        // Imported model with its own WM hand set: redo the pictures on a tint change, then pose.
        if (is_wm_origin(desc)) {
            if ((nm::ref<u32>(desc + SKEL_WM_FLAGS) & SKEL_WM_NMHANDS) == 0u) {
                if (g_wmh_kept[static_cast<size_t>(slot)].load(std::memory_order_relaxed)) {
                    if (g_wmh_pics_ready[static_cast<size_t>(slot)] &&
                        g_wmh_pics_tint[static_cast<size_t>(slot)] != cur_tint_mode()) {
                        g_wmh_kept[static_cast<size_t>(slot)].store(wm_keep(slot) ? 1u : 0u, std::memory_order_relaxed);
                    }
                    if (g_wmh_kept[static_cast<size_t>(slot)].load(std::memory_order_relaxed)) {
                        hands_wm(slot);
                    }
                }
                continue;
            }
            nmh = true;
        }
        // Stock (or NM-hands) model: redraw pieces whose pose-table entry changed.
        if ((desc_v.skin_color() & 8u) != 0u) continue;
        const s32 pose = nm::ref<s8>(pose_of(slot));
        for (u32 i = 0; i < 4; i++) {
            const auto shown = nm::ref<s8>(shown_of(slot) + i);
            const s32 v = nm::ref<s8>(pose_ptrs[static_cast<s32>(i)] + static_cast<u32>(pose));
            if (v == shown) continue;
            shown = static_cast<s8>(v);
            const s32 k = part_ids[static_cast<s32>(i)];
            // Mesh index 0 means the default hand: restore the original piece.
            if (!v) {
                native::eng_restore_hand_piece(P<void>(bone_at(slot, static_cast<u32>(k))),
                                               P<void>(part_at(slot, static_cast<u32>(k))),
                                               P<void>(joints_of(slot) + i * 0x10u));
                continue;
            }
            const s32 side = side_table[static_cast<s32>(i)];
            u32 src;
            if ((i & 1u) != 0u) {
                src = nm::addr::hand_pose_mesh_base_alt + static_cast<u32>(side * 0xB0) + static_cast<u32>(v * 0x10);
            } else {
                const s32 hand_type = nmh ? 0
                    : static_cast<s32>(static_cast<s8>(nm::ref<s8>(nm::addr::hand_type_by_slot_table +
                          static_cast<u32>(static_cast<s16>(nm::ref<s16>(kind_of(slot)))))));
                src = nm::addr::hand_pose_mesh_base_std + static_cast<u32>(side * 0xA0) + static_cast<u32>(v * 0x50) +
                      static_cast<u32>(hand_type * 0x10);
            }
            native::brc_draw_hand_pose(P<void>(draw_of(slot) + i * 0x24u),
                                       P<void>(bone_at(slot, static_cast<u32>(k))),
                                       P<void>(src), P<void>(pics_of(slot) + i * 0x14u));
        }
        // Special pose on body types 6/8: stamp the pictures once and mark the descriptor done.
        if (pose != 0x13 || nmh) continue;
        const s32 kind = socko_kinds[slot];
        if (kind != 6 && kind != 8) continue;
        native::htm_stamp_picture_on_part(P<void>(part_at(slot, 16)), 7, 6, 0xC0, 0x20, 0, 0);
        native::htm_stamp_picture_on_part(P<void>(part_at(slot, 17)), 9, 8, 0xC0, 0x20, 0, 0);
        native::htm_stamp_picture_on_part(P<void>(part_at(slot, 18)), 9, 8, 0xC0, 0x20, 0, 0);
        desc_v.skin_color() |= 8u;
    }

    qa_hands_check();
}

}  // namespace native
