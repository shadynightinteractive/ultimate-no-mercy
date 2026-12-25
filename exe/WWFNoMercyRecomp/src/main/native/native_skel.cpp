// native_skel.cpp -- native wrestler skeleton, visibility, and texture overrides migrated from
// mod/src/skel.c:
//   1. skel_setup    (func_80015D8C): builds 28-bone skeleton (No Mercy or WM2000/Revenge joins).
//   2. skel_visible  (func_80014F5C): per-frame bone visibility culling and split-part flags.
//   3. skel_show     (func_80014E44): whole-model visibility for menus and shadows.
//   4. skel_textures (func_80016464): two-phase part texture & palette loader + folder model release.
//
// Registered in tools/lift/native_overrides.json ("tier": "native"), eliminating per-frame MIPS
// trampoline overhead on skel_visible and model-load trampolines on skel_setup/show/textures.
#include <array>
#include <atomic>
#include <cstdint>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"

// Direct C++ entrypoints in native_hands.cpp and arcade_wrestlers.cpp.
void native_hands_wm_keep(s32 slot);
void native_hands_wm_reset(s32 slot);
void arcade_wrestler_model_loaded_native(uint32_t desc);
void arcade_wrestler_rom_scope_begin(uint32_t desc);
void arcade_wrestler_rom_scope_end();

namespace {

// ---- 32-slot six-man engine RDRAM layout (mod/src/six_addrs.h) ----
constexpr int MAX_SLOTS = nm::consts::Slots::kMaxWideSlots;

constexpr u32 SIXA_BONES   = nm::addr::model_slot_bones;  // SIXA_80091CC0: 28 x 0xDC per slot (stride 0x1810)
constexpr u32 SIXA_PARTS   = nm::addr::model_slot_parts;  // SIXA_800A4050: 28 x 0x34 per slot (stride 0x5B0)
constexpr u32 SIXA_POOL    = nm::addr::model_slot_mesh_pools;  // SIXA_80070D20: 0x10 per slot
constexpr u32 SIXA_JOINTS  = nm::addr::six_hand_joints;  // SIXA_80076BC0: 0x40 per slot
constexpr u32 SIXA_BONEPOS = nm::addr::slot_bone_bounds;  // SIXA_800A1130: stride 0xB24, bone positions at +0xD0 (0x7C apart)
constexpr u32 SIXA_DESC    = nm::addr::model_slot_records;  // SIXA_800A8980: 0x270 descriptor per slot
constexpr u32 SIXA_SHADOW  = nm::addr::model_slot_extra_bones;  // SIXA_80071DA0: stride 0x1130
constexpr u32 SIXA_HANDLES = nm::addr::model_slot_picture_blocks;  // SIXA_80076CF8: 8 bytes per slot

// Model descriptor WM2000/Revenge extension fields (mod/src/skel.h)
constexpr u32 SKEL_WM_ATTACH  = 0x25Au;
constexpr u32 SKEL_WM_PLACE   = 0x260u;
constexpr u32 SKEL_WM_FLAGS   = 0x264u;
constexpr u32 SKEL_MAGIC_AT   = 0x268u;
constexpr u32 SKEL_MAGIC_WM   = 0x574D324Bu;  // "WM2K"
constexpr u32 SKEL_WM_REV     = 0x80000000u;
constexpr u32 SKEL_WM_NMHANDS = 0x40000000u;

// Per-slot custom folder model size override (stored as size + 1; 0 = none).
std::array<std::atomic<s16>, MAX_SLOTS> g_slot_size{};

constexpr u32 RDRAM_MIN = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX = nm::consts::Memory::kReadableEnd;
constexpr u32 HEAP_MARK = 0xCAFE4ABEu;

struct SkelPalShare {
    u32 skipped_addr;
    u32 calls_addr;
    u32 room_addr;
};
SkelPalShare g_pal_share{};
std::atomic<bool> g_pal_shared{false};
u32 g_pal_calls_fallback = 0u;

// True when a lies in the range accepted as an emulated-memory pointer.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }

// Mod export: receives a pointer to three counter addresses (skipped, calls, room) and, if all
// are valid, publishes them so the palette guard below reports into the mod's counters.
void skel_pal_bind_impl(const u32* ptr_arr) {
    SkelPalShare s{};
    s.skipped_addr = ptr_arr[0];
    s.calls_addr   = ptr_arr[1];
    s.room_addr    = ptr_arr[2];
    if (!is_game_ptr(s.skipped_addr) || !is_game_ptr(s.calls_addr) || !is_game_ptr(s.room_addr)) return;
    g_pal_share = s;
    g_pal_shared.store(true, std::memory_order_release);
}

// Guarded wrapper around stamping a picture onto a model part. Logs each call into a 40-entry
// debug ring, measures how much palette room the part has before the next heap marker, and skips
// the stamp (counting it) when entries [at, at + n) would overrun that room.
void pal_group_guard_native(u32 part, s32 tex, s32 pal, s32 at, s32 n, s32 shift, s32 z) {
    const u32 p = nm::view::ModelPartView(part).palette_u();
    u32 calls = 0u;
    const bool shared = g_pal_shared.load(std::memory_order_acquire);
    if (shared) {
        calls = nm::ref<u32>(g_pal_share.calls_addr) + 1u;
        nm::ref<u32>(g_pal_share.calls_addr) = calls;
    } else {
        calls = ++g_pal_calls_fallback;
    }
    // Record part, palette pointer and requested range in the debug ring.
    const auto ring = nm::ptr<u32>(nm::addr::pal_group_guard_ring + 16u * (calls % 40u));
    ring[0] = part;
    ring[1] = p;
    ring[2] = static_cast<u32>(at) | (static_cast<u32>(n) << 16);
    ring[3] = 0xFFFFFFFFu;
    // Find the heap marker after the palette to learn how many bytes it really owns.
    if (is_game_ptr(p) && at >= 0 && n > 0) {
        constexpr u32 kTagOff = static_cast<u32>(nm::field::FreeBlock::tag);
        u32 room = 0x200u;
        for (u32 off = 0u; off < 0x210u; off += 4u) {
            if (nm::ref<u32>(p + off) == HEAP_MARK) {
                room = (off >= kTagOff) ? (off - kTagOff) : 0u;
                break;
            }
        }
        ring[3] = room;
        u32 end = 2u * static_cast<u32>(at & 0xFF) + 2u * static_cast<u32>(n & 0xFF);
        if (end > 0x200u) end = 0x200u;
        if (end > room) {
            if (shared) {
                nm::ref<u32>(g_pal_share.room_addr) += 1u;
                nm::ref<u32>(g_pal_share.skipped_addr) += 1u;
            }
            return;
        }
    }
    native::htm_stamp_picture_on_part(part, tex, pal, at, n, shift, z);
}

// Per-slot base addresses of the bone array, part array, mesh pool, hand joints, model
// descriptor, shadow bones and picture-block handles.
inline u32 bones_of(s32 slot)   { return SIXA_BONES   + static_cast<u32>(slot) * 0x1810u; }
inline u32 parts_of(s32 slot)   { return SIXA_PARTS   + static_cast<u32>(slot) * 0x5B0u;  }
inline u32 pool_of(s32 slot)    { return SIXA_POOL    + static_cast<u32>(slot) * 0x10u;   }
inline u32 joints_of(s32 slot)  { return SIXA_JOINTS  + static_cast<u32>(slot) * 0x40u;   }
// Descriptor, shadow-bone and picture-handle bases complete the per-slot set.
inline u32 desc_of(s32 slot)    { return SIXA_DESC    + static_cast<u32>(slot) * 0x270u;  }
inline u32 shadow_of(s32 slot)  { return SIXA_SHADOW  + static_cast<u32>(slot) * 0x1130u; }
inline u32 handles_of(s32 slot) { return SIXA_HANDLES + static_cast<u32>(slot) * 8u;      }

// Address and typed views of bone k / part k within a slot's arrays, and the draw object in bone k.
inline u32 bone_at(u32 bones, u32 k) { return bones + k * nm::consts::RecordSize::kBone; }
inline u32 part_at(u32 parts, u32 k) { return parts + k * nm::consts::RecordSize::kModelPart; }
inline nm::view::BoneView bone_view(u32 bones, u32 k) { return nm::view::BoneView(bone_at(bones, k)); }
inline nm::view::ModelPartView part_view(u32 parts, u32 k) { return nm::view::ModelPartView(part_at(parts, k)); }
inline nm::view::DrawObjectView obj_view(u32 bones, u32 k) { return nm::view::DrawObjectView(bone_view(bones, k).draw_object()); }

// True when the model descriptor carries the "WM2K" magic, i.e. it uses WM2000/Revenge joins.
inline bool is_wm_origin(u32 desc) {
    return nm::ref<u32>(desc + SKEL_MAGIC_AT) == SKEL_MAGIC_WM;
}

// Absolute value of a float.
inline f32 nm_fabs(f32 v) {
    return static_cast<f64>(v) < 0.0 ? -v : v;
}

// Preserves the expression parts' vertex counts and mesh pointers for hands/face restores.
void copy_joints(u32 parts, s32 slot) {
    const auto part_ids = nm::ptr<s8>(nm::addr::hand_picture_part_ids);
    for (u32 i = 0; i < 4; i++) {
        const s32 k = part_ids[static_cast<s32>(i)];
        const auto src = part_view(parts, static_cast<u32>(k));
        const auto dst = nm::view::HandPieceMeshView(joints_of(slot) + i * 0x10u);
        dst.point_count() = src.point_count();
        dst.first_point() = static_cast<u8>(static_cast<s8>(src.first_point()));
        dst.vertices() = src.points();
    }
}

// Connects body parts 1..19 as sibling children of the root bone.
void build_body(u32 desc, u32 bones, u32 parts, u32 pool) {
    bone_view(bones, 0).child() = P<void>(bone_at(bones, 1));
    for (u32 k = 1; k < 20; k++) {
        const s16 mesh = nm::ref<s16>(desc + k * 8u);
        if (mesh) {
            native::brc_set_up_bone_part(P<void>(bone_at(bones, k)), P<void>(part_at(parts, k)),
                                         pool, static_cast<s32>(mesh), bones, 0u,
                                         static_cast<s32>(bone_at(bones, k + 1)));
        }
    }
    bone_view(bones, 19).next() = P<void>(0u);
}

// Builds the 28-bone No Mercy skeleton for a slot: body chain, split chest/upper-arm parts, head
// and second head piece, up to three attachments, the part-to-bone joins and per-bone offsets.
void setup_nm(u32 desc, s32 slot) {
    const u32 bones = bones_of(slot);
    const u32 parts = parts_of(slot);
    const u32 pool  = pool_of(slot);
    const auto desc_v = nm::view::CostumeDescriptorView(desc);
    build_body(desc, bones, parts, pool);

    // Split chest and upper arms (parts 22-24, children of bones 1-3)
    for (u32 k = 22; k < 25; k++) {
        bone_view(bones, k).hidden() = bone_view(bones, k - 21).hidden();
        native::brc_set_up_bone_part(P<void>(bone_at(bones, k)), P<void>(part_at(parts, k)), pool,
                                     static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0xB0u + (k - 22u) * 8u))),
                                     static_cast<s32>(bone_at(bones, k - 21)), 0u, 0u);
        bone_view(bones, k - 21).child() = P<void>(bone_at(bones, k));
    }

    // Head (bone 20, child of bone 5)
    if (static_cast<s16>(desc_v.part_slot_a0())) {
        bone_view(bones, 20).hidden() = bone_view(bones, 5).hidden();
        native::brc_set_up_bone_part(P<void>(bone_at(bones, 20)), P<void>(part_at(parts, 20)), pool,
                                     static_cast<s32>(static_cast<s16>(desc_v.part_slot_a0())),
                                     static_cast<s32>(bone_at(bones, 5)), 0u, 0u);
        bone_view(bones, 5).child() = P<void>(bone_at(bones, 20));
    } else {
        native::core_hide_bone(P<void>(bone_at(bones, 20)));
        bone_view(bones, 5).child() = P<void>(0u);
    }

    // Second head piece (bone 21, child of bone 20)
    if (desc_v.part_slot_a8()) {
        bone_view(bones, 21).hidden() = bone_view(bones, 20).hidden();
        native::brc_set_up_bone_part(P<void>(bone_at(bones, 21)), P<void>(part_at(parts, 21)), pool,
                                     static_cast<s32>(static_cast<s16>(desc_v.part_slot_a8())),
                                     static_cast<s32>(bone_at(bones, 20)), 0u, 0u);
        bone_view(bones, 20).child() = P<void>(bone_at(bones, 21));
    } else {
        native::core_hide_bone(P<void>(bone_at(bones, 21)));
        bone_view(bones, 20).child() = P<void>(0u);
    }

    // Attachments (bones 25-27)
    for (u32 i = 0; i < 3; i++) {
        native::core_hide_bone(P<void>(bone_at(bones, 25 + i)));
    }
    for (u32 i = 0; i < 3; i++) {
        const s16 code = nm::ref<s16>(desc + SKEL_WM_ATTACH + i * 2u);
        if (!code) continue;
        const s16 at = static_cast<s16>(native::gta_decode_part_link_field(static_cast<s32>(code), 3));
        const s16 parent = static_cast<s16>(native::gta_decode_part_link_field(static_cast<s32>(code), 0));
        if ((desc_v.skin_color() & 0x80u) && !at) continue;
        const auto bv = bone_view(bones, static_cast<u32>(25 + at));
        const u32 p = part_at(parts, static_cast<u32>(25 + at));
        const auto pbv = bone_view(bones, static_cast<u32>(parent));
        native::brc_set_up_bone_part(bv.ptr(), P<void>(p), pool,
                                     static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0xC8u + static_cast<u32>(at) * 8u))),
                                     static_cast<s32>(pbv.addr()), 0u, 0u);
        bv.next() = pbv.child();
        pbv.child() = bv.ptr();
        const s16 j1 = static_cast<s16>(native::gta_decode_part_link_field(static_cast<s32>(code), 1));
        const s16 j2 = static_cast<s16>(native::gta_decode_part_link_field(static_cast<s32>(code), 2));
        if (j1 || j2) {
            native::ama_join_part_to_bones(bv.ptr(), P<void>(p),
                                           static_cast<s32>(bone_at(bones, static_cast<u32>(j1))),
                                           static_cast<s32>(bone_at(bones, static_cast<u32>(j2))));
        }
        obj_view(bones, static_cast<u32>(25 + at)).depth_bias() = -20.0f;
    }

    // Join the parts that stretch between two neighbouring bones.
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 2)), P<void>(part_at(parts, 2)), static_cast<s32>(bone_at(bones, 1)), static_cast<s32>(bone_at(bones, 3)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 23)), P<void>(part_at(parts, 23)), static_cast<s32>(bone_at(bones, 1)), static_cast<s32>(bone_at(bones, 3)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 6)), P<void>(part_at(parts, 6)), static_cast<s32>(bone_at(bones, 8)), static_cast<s32>(bone_at(bones, 7)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 13)), P<void>(part_at(parts, 13)), static_cast<s32>(bone_at(bones, 15)), static_cast<s32>(bone_at(bones, 14)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 11)), P<void>(part_at(parts, 11)), static_cast<s32>(bone_at(bones, 9)), static_cast<s32>(bone_at(bones, 12)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 16)), P<void>(part_at(parts, 16)), static_cast<s32>(bone_at(bones, 17)), static_cast<s32>(bone_at(bones, 19)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 1)), P<void>(part_at(parts, 1)), 0u, static_cast<s32>(bone_at(bones, 14)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 22)), P<void>(part_at(parts, 22)), static_cast<s32>(bone_at(bones, 7)), static_cast<s32>(bone_at(bones, 14)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 5)), P<void>(part_at(parts, 5)), 0u, static_cast<s32>(bone_at(bones, 3)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 3)), P<void>(part_at(parts, 3)), 0u, static_cast<s32>(bone_at(bones, 5)));

    // Per-bone position and draw-order adjustments.
    obj_view(bones, 12).centre_y() -= 5.0f;
    obj_view(bones, 19).centre_y() -= 5.0f;
    obj_view(bones, 20).depth_bias() = -5.0f;
    obj_view(bones, 5).depth_bias()  =  0.0f;
    obj_view(bones, 21).depth_bias() = -15.0f;
    obj_view(bones, 7).depth_bias()  = -5.0f;
    obj_view(bones, 14).depth_bias() = -5.0f;
    obj_view(bones, 6).depth_bias()  = -7.0f;
    obj_view(bones, 13).depth_bias() = -7.0f;
    obj_view(bones, 8).depth_bias()  =  7.0f;
    obj_view(bones, 15).depth_bias() =  7.0f;
    obj_view(bones, 26).depth_bias() = -5.0f;
    obj_view(bones, 27).depth_bias() = -7.0f;

    copy_joints(parts, slot);
}

// Extracts 4-bit field 0..2 from a WM attach code and maps it through the bone table (0 for other fields).
s32 wm_field(s32 field, s32 code) {
    if (field >= 3) return 0;
    const u32 idx = static_cast<u32>((static_cast<s32>(static_cast<s16>(code)) >> (field * 4)) & 0xF);
    return static_cast<s32>(static_cast<s8>(nm::ptr<s8>(nm::addr::part_link_field0_bone_map)[static_cast<s32>(idx)]));
}

// Bone address named by a WM attach-code field (bone 2 is folded into bone 1); 0 when the field is empty.
u32 wm_bone(u32 bones, s32 field, s32 code) {
    s32 k = static_cast<s16>(wm_field(field, code));
    if (k == 2) k = 1;
    return k ? bone_at(bones, static_cast<u32>(k)) : 0u;
}

// Builds the skeleton for a WM2000/Revenge-origin model: body chain, hidden identity split
// bones, single head piece, attachments decoded from the WM attach codes, and the WM join set.
void setup_wm(u32 desc, s32 slot) {
    const u32 bones = bones_of(slot);
    const u32 parts = parts_of(slot);
    const u32 pool  = pool_of(slot);
    const auto desc_v = nm::view::CostumeDescriptorView(desc);
    build_body(desc, bones, parts, pool);

    // Keep split bones 22-24 attached as identity children of bones 1-3 so contact points follow body.
    for (u32 k = 22; k < 25; k++) {
        const auto bv = bone_view(bones, k);
        const auto pv = bone_view(bones, k - 21);
        native::core_hide_bone(bv.ptr());
        const auto mtx = nm::view::MtxFView(bv.addr() + nm::consts::RecordSize::kBoneMatrixOffset);
        mtx.m00() = 1.0f; mtx.m01() = 0.0f; mtx.m02() = 0.0f; mtx.m03() = 0.0f;
        mtx.m10() = 0.0f; mtx.m11() = 1.0f; mtx.m12() = 0.0f; mtx.m13() = 0.0f;
        mtx.m20() = 0.0f; mtx.m21() = 0.0f; mtx.m22() = 1.0f; mtx.m23() = 0.0f;
        mtx.m30() = 0.0f; mtx.m31() = 0.0f; mtx.m32() = 0.0f; mtx.m33() = 1.0f;
        bv.parent() = pv.ptr();
        bv.next() = pv.child();
        pv.child() = bv.ptr();
    }

    // Head (bone 20, child of bone 5); WM models have no second head piece.
    if (static_cast<s16>(desc_v.part_slot_a0())) {
        bone_view(bones, 20).hidden() = bone_view(bones, 5).hidden();
        native::brc_set_up_bone_part(P<void>(bone_at(bones, 20)), P<void>(part_at(parts, 20)), pool,
                                     static_cast<s32>(static_cast<s16>(desc_v.part_slot_a0())),
                                     static_cast<s32>(bone_at(bones, 5)), 0u, 0u);
        bone_view(bones, 5).child() = P<void>(bone_at(bones, 20));
    } else {
        native::core_hide_bone(P<void>(bone_at(bones, 20)));
        bone_view(bones, 5).child() = P<void>(0u);
    }

    native::core_hide_bone(P<void>(bone_at(bones, 21)));
    bone_view(bones, 20).child() = P<void>(0u);

    // Attachments (bones 25-27): parent, joins and offset come from the WM attach code;
    // the position can be copied from another bone named in the placement word.
    for (u32 i = 0; i < 3; i++) {
        const s16 code = nm::ref<s16>(desc + SKEL_WM_ATTACH + i * 2u);
        const auto bv = bone_view(bones, 25 + i);
        const u32 p = part_at(parts, 25 + i);
        const u32 parent = wm_bone(bones, 0, code);
        if (!parent) {
            native::core_hide_bone(bv.ptr());
            continue;
        }
        const auto pv = nm::view::BoneView(parent);
        native::brc_set_up_bone_part(bv.ptr(), P<void>(p), pool,
                                     static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0xC8u + i * 8u))),
                                     static_cast<s32>(parent), 0u, 0u);
        bv.next() = pv.child();
        pv.child() = bv.ptr();
        const u32 j1 = wm_bone(bones, 2, code);
        const u32 j2 = wm_bone(bones, 1, code);
        native::ama_join_part_to_bones(bv.ptr(), P<void>(p), static_cast<s32>(j1), static_cast<s32>(j2));
        obj_view(bones, 25 + i).depth_bias() =
            static_cast<f32>(static_cast<s16>((static_cast<s32>(code) >> 12) * 2));
        const s32 from = static_cast<s16>(wm_field(static_cast<s32>(i), nm::ref<s16>(desc + SKEL_WM_PLACE)));
        if (from) {
            const auto o = obj_view(bones, 25 + i);
            const auto f = obj_view(bones, static_cast<u32>(from));
            o.centre_x() = f.centre_x();
            o.centre_y() = f.centre_y();
            o.centre_z() = f.centre_z();
        }
    }

    // Join the parts that stretch between two neighbouring bones.
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 2)), P<void>(part_at(parts, 2)), static_cast<s32>(bone_at(bones, 1)), static_cast<s32>(bone_at(bones, 3)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 4)), P<void>(part_at(parts, 4)), static_cast<s32>(bone_at(bones, 3)), static_cast<s32>(bone_at(bones, 5)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 7)), P<void>(part_at(parts, 7)), static_cast<s32>(bone_at(bones, 6)), static_cast<s32>(bone_at(bones, 1)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 14)), P<void>(part_at(parts, 14)), static_cast<s32>(bone_at(bones, 13)), static_cast<s32>(bone_at(bones, 1)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 11)), P<void>(part_at(parts, 11)), static_cast<s32>(bone_at(bones, 9)), static_cast<s32>(bone_at(bones, 12)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 16)), P<void>(part_at(parts, 16)), static_cast<s32>(bone_at(bones, 17)), static_cast<s32>(bone_at(bones, 19)));
    native::ama_join_part_to_bones(P<void>(bone_at(bones, 1)), P<void>(part_at(parts, 1)), static_cast<s32>(bone_at(bones, 7)), static_cast<s32>(bone_at(bones, 14)));

    obj_view(bones, 12).centre_y() -= 5.0f;
    obj_view(bones, 19).centre_y() -= 5.0f;

    // Neck/head offsets depend on the model's origin flags (Revenge vs. WM2000 variants).
    const u32 flags = nm::ref<u32>(desc + SKEL_WM_FLAGS);
    if (flags & SKEL_WM_REV) {
        obj_view(bones, 3).centre_z() = obj_view(bones, 4).centre_z();
        obj_view(bones, 20).depth_bias() = 0.0f;
        obj_view(bones, 4).depth_bias()  = 0.0f;
        obj_view(bones, 5).depth_bias()  = 0.0f;
    } else {
        obj_view(bones, 3).centre_z() = obj_view(bones, 5).centre_z();
        if (flags & 0x20u) {
            obj_view(bones, 20).depth_bias() =  0.0f;
            obj_view(bones, 4).depth_bias()  = -4.0f;
            obj_view(bones, 5).depth_bias()  =  0.0f;
        } else if (flags & 4u) {
            obj_view(bones, 20).depth_bias() = -3.0f;
            obj_view(bones, 5).depth_bias()  =  2.0f;
        } else {
            obj_view(bones, 20).depth_bias() =  3.0f;
            obj_view(bones, 5).depth_bias()  = -4.0f;
        }
    }

    obj_view(bones, 7).depth_bias()  = -5.0f;
    obj_view(bones, 14).depth_bias() = -5.0f;
    obj_view(bones, 6).depth_bias()  = -7.0f;
    obj_view(bones, 13).depth_bias() = -7.0f;
    obj_view(bones, 8).depth_bias()  =  7.0f;
    obj_view(bones, 15).depth_bias() =  7.0f;

    copy_joints(parts, slot);
}

// Applies and clears a pending custom model size for the slot, if one was registered.
void apply_slot_size_if_pending(s32 slot) {
    if (slot < 0 || slot >= MAX_SLOTS) return;
    const s16 sz = g_slot_size[static_cast<size_t>(slot)].exchange(0, std::memory_order_relaxed);
    if (sz != 0) {
        native::wh_set_slot_model_size(slot, static_cast<s32>(sz - 1));
    }
}

// Texture loader for WM-origin models. Phase 0 sets body and attachment part pictures (and
// duplicates the base palette row when the descriptor asks); phase 1 sets the chest, neck and
// head pictures, builds the face textures and frees the slot's temporary picture blocks.
void tex_wm(u32 desc, s32 slot, s32 phase, u32 parts) {
    const auto desc_v = nm::view::CostumeDescriptorView(desc);
    if (phase == 0) {
        for (u32 k = 1; k < 20; k++) {
            if (k == 4 || k == 5) continue;
            const s16 tex = nm::ref<s16>(desc + k * 8u + 2u);
            const s16 pal = nm::ref<s16>(desc + k * 8u + 4u);
            if (!tex) continue;
            native::sh_set_model_part_picture(static_cast<s32>(part_at(parts, k)), static_cast<s32>(tex), static_cast<s32>(pal));
            const s8 g = static_cast<s8>(static_cast<u8>(desc_v.hair_color()));
            if (g > 0) {
                const u32 pal_ptr = part_view(parts, k).palette_u();
                native::mem_copy_memory(static_cast<s32>(pal_ptr + static_cast<u32>(g * 0x20)),
                                        static_cast<s32>(pal_ptr), 0x20);
            }
        }
        for (u32 i = 0; i < 3; i++) {
            const s16 tex = nm::ref<s16>(desc + 0xCAu + i * 8u);
            if (tex) {
                native::sh_set_model_part_picture(static_cast<s32>(part_at(parts, 25 + i)),
                                                  static_cast<s32>(tex),
                                                  static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0xCCu + i * 8u))));
            }
        }
        if ((nm::ref<u32>(desc + SKEL_WM_FLAGS) & SKEL_WM_NMHANDS) == 0u) {
            native_hands_wm_keep(slot);
        }
        return;
    }

    if (desc_v.mesh_slot_22()) {
        native::sh_set_model_part_picture(static_cast<s32>(part_at(parts, 4)),
                                          static_cast<s32>(static_cast<s16>(desc_v.mesh_slot_22())),
                                          static_cast<s32>(static_cast<s16>(desc_v.mesh_slot_24())));
    }
    if (desc_v.mesh_slot_2a()) {
        native::misc_set_part_picture(static_cast<s32>(part_at(parts, 5)),
                                      static_cast<s32>(static_cast<s16>(desc_v.mesh_slot_2a())),
                                      static_cast<s32>(static_cast<s16>(desc_v.mesh_slot_2c())));
    }
    if (static_cast<s16>(desc_v.part_slot_a4())) {
        native::misc_set_part_picture(static_cast<s32>(part_at(parts, 20)),
                                      static_cast<s32>(static_cast<s16>(desc_v.part_slot_a2())),
                                      static_cast<s32>(static_cast<s16>(desc_v.part_slot_a4())));
    }
    native::skel_build_face_textures(slot, desc);
    if ((nm::ref<u32>(desc + SKEL_WM_FLAGS) & SKEL_WM_NMHANDS) != 0u) {
        native::brc_keep_hand_pictures(slot);
    }
    const auto h_arr = nm::ptr<u32>(handles_of(slot));
    for (u32 i = 0; i < 2; i++) {
        const u32 ptr = h_arr[static_cast<s32>(i)];
        if (ptr) {
            native::mem_heap_free(P<void>(ptr));
            h_arr[static_cast<s32>(i)] = 0u;
        }
    }
}

// Registers a custom model size for a slot (stored as size + 1; 0 means none).
void skel_set_slot_size_impl(s32 slot, s32 size_plus_one) {
    if (slot >= 0 && slot < MAX_SLOTS) {
        g_slot_size[static_cast<size_t>(slot)].store(static_cast<s16>(size_plus_one), std::memory_order_relaxed);
    }
}

// Mod export wrapper: args are (slot, size + 1).
void skel_set_slot_size_export(uint8_t* rdram, recomp_context* ctx) {
    skel_set_slot_size_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx));
}

}  // namespace

// Native entry point for registering a slot's custom model size (size + 1; 0 = none).
void native_skel_set_slot_size(s32 slot, s32 size_plus_one) {
    skel_set_slot_size_impl(slot, size_plus_one);
}

// Registers the slot-size and palette-share functions as base exports callable from mods.
void arcade_skel_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_skel_set_slot_size", skel_set_slot_size_export);
}

namespace native {

void bind_skel_pal_share(const unsigned int* ptrs) {
    skel_pal_bind_impl(ptrs);
}

// func_80015D8C override: resets the slot's hand state and builds its skeleton using the WM or
// No Mercy layout depending on the descriptor's origin magic.
void skel_setup(P<void> desc_ptr, u32 slot_arg) {
    const u32 desc = desc_ptr.a;
    const s32 slot = static_cast<s16>(slot_arg);
    native_hands_wm_reset(slot);
    if (is_wm_origin(desc)) {
        setup_wm(desc, slot);
    } else {
        setup_nm(desc, slot);
    }
}

// func_80014F5C override: per-frame bone visibility. Does nothing while the model is hidden.
// Normally each body bone is culled individually; when the wrestler is far outside the visible
// volume all body bones get one flag. Split parts, head pieces and attachments copy their parents.
void skel_visible(s32 slot_arg) {
    const s32 slot = static_cast<s16>(slot_arg);
    const u32 bones = bones_of(slot);
    if ((bone_view(bones, 1).hidden() & nm::consts::WrestlerFlags::Misc::kBoneHidden) != 0u) return;

    // Decide between per-bone culling and one flag for the whole body.
    const u32 at = SIXA_BONEPOS + static_cast<u32>(slot) * 0xB24u + 0xD0u;
    const auto root_pos = nm::view::Vec3fView(at);
    bool each = true;
    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u) {
        if (static_cast<f64>(static_cast<f32>(root_pos.y())) >= nm::ref<f64>(nm::addr::f64_skel_vis_y_min)) {
            if (nm::ref<f64>(nm::addr::f64_skel_vis_z_max) < static_cast<f64>(nm_fabs(root_pos.z()))) {
                each = false;
            } else if (nm::ref<f64>(nm::addr::f64_skel_vis_x_max) < static_cast<f64>(nm_fabs(root_pos.x()))) {
                each = false;
            }
        }
    }

    if (each) {
        for (u32 k = 1; k < 20; k++) {
            const auto r = nm::view::Vec3fView(at + (k - 1u) * 0x7Cu);
            native::brc_set_bone_drawn_by_side(P<void>(bone_at(bones, k)),
                                               -static_cast<f32>(r.x()), static_cast<f32>(r.y()), static_cast<f32>(r.z()));
        }
    } else {
        const u8 v = static_cast<f64>(static_cast<f32>(root_pos.z())) < nm::ref<f64>(nm::addr::f64_skel_vis_z_near) ? 5u : 0u;
        for (u32 k = 1; k < 20; k++) {
            bone_view(bones, k).hidden() = v;
        }
    }

    // Dependent bones inherit visibility (No Mercy models always hide bone 4).
    if (is_wm_origin(desc_of(slot))) {
        const u8 f5 = bone_view(bones, 5).hidden();
        bone_view(bones, 20).hidden() = f5;
        bone_view(bones, 21).hidden() = f5;
    } else {
        const u8 f1 = bone_view(bones, 1).hidden();
        const u8 f5 = bone_view(bones, 5).hidden();
        bone_view(bones, 4).hidden()  = nm::consts::WrestlerFlags::Misc::kBoneHidden;
        bone_view(bones, 22).hidden() = f1;
        bone_view(bones, 23).hidden() = bone_view(bones, 2).hidden();
        bone_view(bones, 24).hidden() = bone_view(bones, 3).hidden();
        bone_view(bones, 20).hidden() = f5;
        bone_view(bones, 21).hidden() = f5;
    }

    for (u32 i = 0; i < 3; i++) {
        const auto bv = bone_view(bones, 25 + i);
        const P<void> parent = bv.parent();
        if (parent) {
            bv.hidden() = nm::view::BoneView(parent).hidden();
        }
    }
}

// func_80014E44 override: sets the visibility flag on every bone of a slot's model, keeps a
// parentless head and (No Mercy) bone 4 hidden, and mirrors the flags onto the shadow bones.
void skel_show(s32 slot_arg, s32 flag_arg) {
    const s32 slot = static_cast<s16>(slot_arg);
    const u8 f = static_cast<u8>(flag_arg);
    const u32 bones = bones_of(slot);
    const u32 sh = shadow_of(slot);

    for (u32 k = 1; k < 28; k++) {
        bone_view(bones, k).hidden() = f;
    }
    if (!bone_view(bones, 20).parent()) {
        bone_view(bones, 20).hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
    }
    if (!is_wm_origin(desc_of(slot))) {
        bone_view(bones, 4).hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
    }
    const auto extra_kinds = nm::ptr<u8>(nm::addr::extra_part_kinds);
    for (u32 k = 1; k < 20; k++) {
        const u8 sh_flag = extra_kinds[static_cast<s32>(k)]
            ? static_cast<u8>(bone_view(bones, k).hidden())
            : nm::consts::WrestlerFlags::Misc::kBoneHidden;
        bone_view(sh, k).hidden() = sh_flag;
    }
}

// func_80016464 override: two-phase part texture and palette loader. Phase 0 sets the base
// pictures (after applying any pending size); phase 1 adds attachments, hair, face layers and
// hand pictures, and in venue mode 3 composes the alternate head texture.
void skel_textures(P<void> desc_ptr, s32 slot_arg, s32 phase_arg) {
    const u32 desc  = desc_ptr.a;
    const s32 slot  = static_cast<s16>(slot_arg);
    const s32 phase = static_cast<s16>(phase_arg);

    struct WrestlerRomScope {
        explicit WrestlerRomScope(u32 d) { arcade_wrestler_rom_scope_begin(d); }
        ~WrestlerRomScope() { arcade_wrestler_rom_scope_end(); }
    };
    const WrestlerRomScope rom_scope(desc);

    if (phase == 0) {
        apply_slot_size_if_pending(slot);
    }

    const u32 parts = parts_of(slot);
    if (is_wm_origin(desc)) {
        tex_wm(desc, slot, phase, parts);
        if (phase == 1) {
            arcade_wrestler_model_loaded_native(desc);
        }
        return;
    }

    const auto desc_v = nm::view::CostumeDescriptorView(desc);

    // Phase 0 (No Mercy model): base picture and palette for each textured part.
    if (phase == 0) {
        const auto slot_order = nm::ptr<s8>(nm::addr::skel_texture_slot_order);
        for (u32 k = 1; k < 25; k++) {
            if (slot_order[static_cast<s32>(k)] < 0) continue;
            const auto part = part_view(parts, k);
            s32 tex = static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + k * 8u + 2u)));
            s32 pal = static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + k * 8u + 4u)));
            if (k == 20 && nm::ref<u16>(desc + 0x258u) && nm::venue_mode() == 3u) {
                tex = static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0x258u)));
                pal = static_cast<s32>(static_cast<s16>(desc_v.part_slot_a4()));
            }
            native::sh_set_model_part_picture(static_cast<s32>(part.addr()), tex, pal);
            const s32 g = static_cast<s32>(static_cast<s8>(static_cast<u8>(desc_v.hair_color())));
            if (g <= 0) continue;
            if (k == 20 && ((desc_v.skin_color() & 2u) != 0u || (nm::ref<u32>(desc + SKEL_WM_FLAGS) & 1u) != 0u)) continue;
            const u32 pal_ptr = part.palette_u();
            native::mem_copy_memory(static_cast<s32>(pal_ptr + static_cast<u32>(g << 5)),
                                    static_cast<s32>(pal_ptr), 0x20);
        }
        return;
    }

    // Phase 1 (No Mercy model)
    s8 col0 = 0;
    s8 col1 = 0;
    for (u32 i = 0; i < 3; i++) {
        const u32 d = desc + i * 8u;
        if (!nm::ref<s16>(d + 0xCAu)) continue;
        col0 = static_cast<s8>(static_cast<u8>(nm::ref<u8>(d + 0xCEu)));
        col1 = static_cast<s8>(static_cast<u8>(nm::ref<u8>(d + 0xCFu)));
        native::misc_set_part_picture(static_cast<s32>(part_at(parts, 25 + i)),
                                      static_cast<s32>(static_cast<s16>(nm::ref<s16>(d + 0xCAu))),
                                      static_cast<s32>(static_cast<s16>(nm::ref<s16>(d + 0xCCu))));
        native::agm_set_part_colours_native(slot, col0, col1, static_cast<s32>(25 + i), 0);
    }

    // Hair piece (part 21): colours come from whichever descriptor entry supplies it.
    s32 h = static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0x190u)));
    if (h) {
        col0 = static_cast<s8>(static_cast<u8>(nm::ref<u8>(desc + 0x192u)));
        col1 = static_cast<s8>(static_cast<u8>(nm::ref<u8>(desc + 0x193u)));
    } else {
        h = static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0x240u)));
        if (h) {
            col0 = static_cast<s8>(static_cast<u8>(nm::ref<u8>(desc + 0x242u)));
            col1 = static_cast<s8>(static_cast<u8>(nm::ref<u8>(desc + 0x243u)));
        }
    }
    if (static_cast<s16>(h)) {
        native::misc_set_part_picture(static_cast<s32>(part_at(parts, 21)),
                                      static_cast<s32>(static_cast<s16>(h + 1)),
                                      static_cast<s32>(static_cast<s16>(h)));
        native::agm_set_part_colours_native(slot, col0, col1, 0x15, 0);
    }

    native::skel_build_face_textures(slot, desc);
    native::brc_keep_hand_pictures(slot);

    const auto h_arr = nm::ptr<u32>(handles_of(slot));
    for (u32 i = 0; i < 2; i++) {
        const u32 ptr = h_arr[static_cast<s32>(i)];
        if (ptr) {
            native::mem_heap_free(P<void>(ptr));
            h_arr[static_cast<s32>(i)] = 0u;
        }
    }

    // Plain head when the descriptor says so, or when no alternate head applies to this venue.
    if ((desc_v.skin_color() & 2u) != 0u) {
        native::sh_set_model_part_picture(static_cast<s32>(part_at(parts, 20)),
                                          static_cast<s32>(static_cast<s16>(desc_v.part_slot_a2())),
                                          static_cast<s32>(static_cast<s16>(desc_v.part_slot_a4())));
        arcade_wrestler_model_loaded_native(desc);
        return;
    }

    if (!nm::ref<u16>(desc + 0x258u) || nm::venue_mode() != 3u) {
        arcade_wrestler_model_loaded_native(desc);
        return;
    }

    // Alternate head: save the finished head texture, load the alternate one, stamp the face
    // layers onto it, then swap the texture and palette buffers back into place.
    const auto head_part = part_view(parts, 20);
    for (u32 i = 0; i < 2; i++) {
        h_arr[static_cast<s32>(i)] = native::mem_heap_alloc(0x808u).a;
    }
    native::mem_copy_memory(static_cast<s32>(head_part.picture()), static_cast<s32>(h_arr[1]), 0x808);
    const u32 pal = native::mem_heap_alloc(0x200u).a;
    native::mem_copy_memory(static_cast<s32>(head_part.palette()), static_cast<s32>(pal), 0x200);
    native::misc_set_part_picture(static_cast<s32>(head_part.addr()),
                                  static_cast<s32>(static_cast<s16>(desc_v.part_slot_a2())),
                                  static_cast<s32>(static_cast<s16>(desc_v.part_slot_a4())));

    if (desc_v.face_tex() > 0) {
        native::htm_stamp_picture_on_part(head_part.ptr(),
                                          static_cast<s32>(static_cast<s16>(desc_v.face_tex())),
                                          static_cast<s32>(static_cast<s16>(desc_v.face_pal())),
                                          0x60, 0x20, static_cast<s32>(static_cast<s8>(desc_v.face_tint())), 0);
    }
    s32 v = static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0x230u)));
    if (v) {
        native::htm_stamp_picture_on_part(head_part.ptr(),
                                          static_cast<s32>(static_cast<s16>(v + 1)),
                                          static_cast<s32>(static_cast<s16>(v)),
                                          0xA0, 0x20, static_cast<s32>(static_cast<s8>(desc_v.mask_tint())), 0);
    }
    if (static_cast<s16>(desc_v.head_tex()) > 0) {
        native::htm_stamp_picture_on_part(head_part.ptr(),
                                          static_cast<s32>(static_cast<s16>(desc_v.head_tex())),
                                          static_cast<s32>(static_cast<s16>(desc_v.head_pal())),
                                          0x80, 0x20, 0, 0);
    } else if (nm::ref<s16>(desc + 0x228u)) {
        native::htm_stamp_picture_on_part(head_part.ptr(),
                                          static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0x228u))),
                                          0x1EB1, 0x80, 0x20, 0, 0);
    }
    v = static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0x18Cu)));
    if (v) {
        native::htm_stamp_picture_on_part(head_part.ptr(),
                                          static_cast<s32>(static_cast<s16>(v + 1)),
                                          static_cast<s32>(static_cast<s16>(v)),
                                          0xE0, 0x20, 0, 0);
    }
    v = static_cast<s32>(static_cast<s16>(nm::ref<s16>(desc + 0x248u)));
    if (v) {
        native::htm_stamp_picture_on_part(head_part.ptr(),
                                          static_cast<s32>(static_cast<s16>(v + 1)),
                                          static_cast<s32>(static_cast<s16>(v)),
                                          0x20, 0x20, 0, 0);
    }
    native::mem_copy_memory(static_cast<s32>(head_part.picture()), static_cast<s32>(h_arr[0]), 0x808);
    native::mem_copy_memory(static_cast<s32>(pal), static_cast<s32>(head_part.palette()), 0x200);
    native::mem_heap_free(P<void>(pal));

    arcade_wrestler_model_loaded_native(desc);
}

// For each part in a zero-terminated part list paired with palette entries (8 bytes apart),
// stamps the entry's picture into colour slot arg3 of key-colour parts and applies its colours.
// The head part (0x14) uses the given shift (arg4).
void skel_pal_group_a(s32 arg0, P<s16> arg1, P<u8> arg2, s32 arg3, s32 arg4) {
    P<s16> pal_entry = arg1;
    P<u8> part_cursor = arg2;
    u32 part_byte = *part_cursor;
    if (static_cast<s8>(part_byte) != 0) {
        const s32 slot_off = static_cast<s32>(static_cast<s16>(arg0)) * 0x5B0;
        const auto key_flags = nm::ptr<s8>(nm::addr::key_colour_part_flags);
        do {
            const s32 pal = *pal_entry;
            if (pal != 0) {
                const s32 part_id = static_cast<s32>(static_cast<s8>(part_byte));
                if (key_flags[part_id] == 8) {
                    const u32 part_addr = (part_id == 0x14)
                        ? static_cast<u32>(slot_off + nm::addr::model_slot_head_part)
                        : static_cast<u32>(slot_off + (part_id * static_cast<s32>(nm::consts::RecordSize::kModelPart)) + nm::addr::model_slot_parts);
                    const s32 shift = (part_id == 0x14) ? static_cast<s32>(static_cast<s8>(arg4)) : 0;
                    pal_group_guard_native(part_addr, static_cast<s32>(static_cast<s16>(pal + 1)),
                                           pal, arg3 & 0xFF, 0x20, shift, 0);
                    native::agm_set_part_colours(static_cast<s32>(static_cast<s16>(arg0)),
                                                 P<void>(pal_entry.a),
                                                 static_cast<s32>(static_cast<s8>(nm::ref<s8>(part_cursor.a))),
                                                 arg3 & 0xFF);
                }
            }
            part_cursor += 1;
            part_byte = static_cast<u8>(*part_cursor);
            pal_entry += 4;
        } while (static_cast<s8>(part_byte) != 0);
    }
}

// Same walk as group A, but the entry is the texture and the palette comes from the head
// palette table indexed by arg3; always stamps into colour slot 0x80.
void skel_pal_group_b(s32 arg0, P<s16> arg1, P<s8> arg2, s32 arg3) {
    P<s8> part_cursor = arg2;
    u32 part_byte = static_cast<u8>(nm::ref<u8>(part_cursor.a));
    P<s16> tex_entry = arg1;
    if (*part_cursor != 0) {
        const s32 slot = static_cast<s32>(static_cast<s16>(arg0));
        const auto key_flags = nm::ptr<s8>(nm::addr::key_colour_part_flags);
        const auto head_pals = nm::ptr<s16>(nm::addr::part_head_pal_table);
        do {
            const s32 tex = *tex_entry;
            if (tex != 0) {
                const s32 part_id = static_cast<s32>(static_cast<s8>(part_byte));
                if (key_flags[part_id] == 8) {
                    const u32 part_addr = static_cast<u32>((slot * 0x5B0) + (part_id * static_cast<s32>(nm::consts::RecordSize::kModelPart)) + nm::addr::model_slot_parts);
                    const s32 pal = static_cast<s32>(static_cast<s16>(head_pals[arg3]));
                    pal_group_guard_native(part_addr, tex, pal, 0x80, 0x20, 0, 0);
                    native::agm_set_part_colours(slot, P<void>(tex_entry.a), static_cast<s32>(*part_cursor), 0x80);
                }
            }
            part_cursor += 1;
            part_byte = static_cast<u8>(nm::ref<u8>(part_cursor.a));
            tex_entry += 4;
        } while (*part_cursor != 0);
    }
}

// Same walk again for colour slot 0x20; the palette id is the texture id plus 1, 2 or 5
// depending on the colour index arg3.
void skel_pal_group_c(s32 arg0, P<s16> arg1, P<s8> arg2, s32 arg3) {
    P<s8> part_cursor = arg2;
    P<s16> tex_entry = arg1;
    if (*part_cursor != 0) {
        const u32 idx = static_cast<u32>(arg3) & 0xFFu;
        const s32 slot = static_cast<s32>(static_cast<s16>(arg0));
        const auto key_flags = nm::ptr<s8>(nm::addr::key_colour_part_flags);
        do {
            s32 pal_off = (-(idx >= 6u) & 3) | 2;
            if (idx < 4u) pal_off = 1;
            const s32 tex = *tex_entry;
            if (tex != 0) {
                const s32 part_id = *part_cursor;
                if (key_flags[part_id] == 8) {
                    const u32 part_addr = static_cast<u32>((slot * 0x5B0) + (part_id * static_cast<s32>(nm::consts::RecordSize::kModelPart)) + nm::addr::model_slot_parts);
                    pal_group_guard_native(part_addr, tex, static_cast<s32>(static_cast<s16>(tex + pal_off)), 0x20, 0x20, 0, 0);
                    native::agm_set_part_colours(slot, P<void>(tex_entry.a), static_cast<s32>(*part_cursor), 0x20);
                }
            }
            part_cursor += 1;
            tex_entry += 4;
        } while (*part_cursor != 0);
    }
}

// Composes a slot's face and body textures from the costume descriptor: face picture, hair,
// the eight ordered layer groups, optional blood overlay, head/accessory/body layers, and finally
// records which key colours each group uses.
void skel_build_face_textures(s32 arg0, P<void> arg1) {
    const s32 slot = static_cast<s32>(static_cast<s16>(arg0));
    const auto desc_v = nm::view::CostumeDescriptorView(arg1);
    const s32 face_tex = desc_v.face_tex();
    const u32 slot_parts = static_cast<u32>((slot * 0x5B0) + nm::addr::model_slot_parts);
    if (face_tex > 0) {
        pal_group_guard_native(slot_parts + 0x410u, face_tex,
                               static_cast<s32>(desc_v.face_pal()),
                               0x60, 0x20, static_cast<s32>(desc_v.face_tint()), 0);
    }
    const s32 a3_c = desc_v.hair_color();
    const P<void> layer_pal_base = arg1 + 0x1DC;
    skel_pal_group_c(slot, P<s16>(static_cast<u32>(arg1 + 0x1E0)), P<s8>(nm::addr::descriptor_extra_mesh_parts), a3_c);
    // Apply the eight layer groups in the order selected by the descriptor.
    const auto layer_order_tbl = nm::ptr<u8>(nm::addr::skel_face_layer_order_table);
    for (u32 step = 0u; step < 8u; step++) {
        const u32 ord = layer_order_tbl[((desc_v.layer_order() & 0x7F) * 8) + static_cast<s32>(step)];
        if (ord >= 8u) continue;
        P<void> group_pal_ptr{};
        u32 group_parts_addr = 0u;
        s32 group_colour_slot = 0;
        s32 arg4_a = 0;
        switch (ord) {
            case 0:
                group_pal_ptr = arg1 + 0xE0; group_parts_addr = nm::addr::descriptor_face_part_map; group_colour_slot = 0x40; break;
            case 1:
                group_pal_ptr = arg1 + 0x124; group_parts_addr = nm::addr::descriptor_torso_part_map; group_colour_slot = 0x60; break;
            case 2:
                skel_pal_group_a(slot, P<s16>(static_cast<u32>(layer_pal_base)), P<u8>(nm::addr::skel_face_pal_group_table), 0x80, 0);
                group_pal_ptr = layer_pal_base; group_parts_addr = nm::addr::descriptor_layer_part_map; group_colour_slot = 0x80; break;
            case 3:
                group_pal_ptr = arg1 + 0x1CC; group_parts_addr = nm::addr::descriptor_foot_part_map; group_colour_slot = 0x80; break;
            case 4:
                group_pal_ptr = arg1 + 0x22C; group_parts_addr = nm::addr::part_picture_table_face; group_colour_slot = 0xA0;
                arg4_a = static_cast<s32>(desc_v.mask_tint()); break;
            case 5:
                skel_pal_group_a(slot, P<s16>(static_cast<u32>(arg1 + 0x1AC)), P<u8>(nm::addr::descriptor_arm_part_map_a), 0xA0, 0);
                group_pal_ptr = arg1 + 0x1B4; group_parts_addr = nm::addr::descriptor_arm_part_map_b; group_colour_slot = 0xA0; break;
            case 6:
                skel_pal_group_a(slot, P<s16>(static_cast<u32>(arg1 + 0x1BC)), P<u8>(nm::addr::descriptor_leg_part_map_a), 0xA0, 0);
                group_pal_ptr = arg1 + 0x1C4; group_parts_addr = nm::addr::descriptor_leg_part_map_b; group_colour_slot = 0xA0; break;
            case 7:
                group_pal_ptr = arg1 + 0x194; group_parts_addr = nm::addr::descriptor_extra_part_map; group_colour_slot = 0xC0; break;
        }
        skel_pal_group_a(slot, P<s16>(static_cast<u32>(group_pal_ptr)), P<u8>(group_parts_addr), group_colour_slot, arg4_a);
    }
    // Optional overlay on the head and part 3, chosen by the slot's blood level.
    if (desc_v.skin_color() & 0x20) {
        const u32 skin = nm::ptr<u8>(nm::addr::model_slot_blood_level)[slot];
        s32 p1 = 0xA, p2 = 0xB;
        switch (skin) {
            case 0: p1 = 0xE;  p2 = 0xF;  break;
            case 1: p1 = 0x10; p2 = 0x11; break;
            case 2: p1 = 0x12; p2 = 0x13; break;
            case 3: p1 = 0x14; p2 = 0x15; break;
            case 4: p1 = 0x16; p2 = 0x17; break;
            case 5: p1 = 0x18; p2 = 0x19; break;
            case 6: p1 = 0xC;  p2 = 0xD;  break;
            default: p1 = 0xA; p2 = 0xB;  break;
        }
        const u32 slot_off = static_cast<u32>(slot * 0x5B0);
        pal_group_guard_native(slot_off + nm::addr::model_slot_head_part, 0x1A, p1, 0xC0, 0x20, 0, 0);
        pal_group_guard_native(slot_off + nm::addr::model_slot_part_3, 0x1B, p2, 0xC0, 0x20, 0, 0);
    }
    // Head, accessory and body-mesh layers; bit 0x80 of the layer order draws the body mesh first.
    if (desc_v.layer_order() & 0x80) {
        skel_pal_group_a(slot, P<s16>(static_cast<u32>(arg1 + 0x150)), P<u8>(nm::addr::descriptor_body_mesh_table), 0xE0, 0);
        const s32 mask_tex = static_cast<s16>(desc_v.head_tex());
        if (mask_tex > 0) {
            pal_group_guard_native(slot_parts + 0x410u, mask_tex,
                                   static_cast<s32>(static_cast<s16>(desc_v.head_pal())), 0x80, 0x20, 0, 0);
        }
        skel_pal_group_b(slot, P<s16>(static_cast<u32>(arg1 + 0x218)), P<s8>(nm::addr::descriptor_accessory_part_map),
                         static_cast<s32>(static_cast<s8>(desc_v.facial_color())));
    } else {
        const s32 mask_tex = static_cast<s16>(desc_v.head_tex());
        if (mask_tex > 0) {
            pal_group_guard_native(slot_parts + 0x410u, mask_tex,
                                   static_cast<s32>(static_cast<s16>(desc_v.head_pal())), 0x80, 0x20, 0, 0);
        }
        skel_pal_group_b(slot, P<s16>(static_cast<u32>(arg1 + 0x218)), P<s8>(nm::addr::descriptor_accessory_part_map),
                         static_cast<s32>(static_cast<s8>(desc_v.facial_color())));
        skel_pal_group_a(slot, P<s16>(static_cast<u32>(arg1 + 0x150)), P<u8>(nm::addr::descriptor_body_mesh_table), 0xE0, 0);
    }
    if (desc_v.skin_color() & 0x40) {
        skel_pal_group_a(slot, P<s16>(static_cast<u32>(arg1 + 0x240)), P<u8>(nm::addr::descriptor_body_picture_parts), 0x20, 0);
    }
    // Record the key colours found in each group for later recolouring.
    const u32 rec_off = static_cast<u32>(slot * 0x2A);
    nm::ref<s8>(nm::addr::model_slot_part_states + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0xE0), P<s8>(nm::addr::descriptor_face_part_map), P<u16>(rec_off + nm::addr::face_key_colour_src_0), 2);
    nm::ref<s8>(nm::addr::face_key_colour_slot_1 + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x124), P<s8>(nm::addr::descriptor_torso_part_map), P<u16>(rec_off + nm::addr::face_key_colour_src_1), 2);
    const u32 dst_14 = rec_off + nm::addr::face_key_colour_target_flag;
    nm::ref<s8>(nm::addr::face_key_colour_slot_3 + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x1CC), P<s8>(nm::addr::descriptor_foot_part_map), P<u16>(rec_off + nm::addr::face_key_colour_src_3), 2);
    nm::ref<s8>(nm::addr::face_key_colour_slots + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x150), P<s8>(nm::addr::descriptor_head_part_map), P<u16>(dst_14), 2);
    if (!(desc_v.skin_color() & 0x40)) {
        const u32 target = (nm::ref<u16>(nm::addr::face_key_colour_target_flag + rec_off) != 0) ? nm::addr::face_key_colour_target_alt : dst_14;
        const s32 r = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x240), P<s8>(nm::addr::descriptor_body_picture_parts), P<u16>(target), 2);
        nm::ref<s8>(nm::addr::face_key_colour_slots + rec_off) = static_cast<s8>(static_cast<u8>(nm::ref<u8>(nm::addr::face_key_colour_slots + rec_off)) | r);
    }
    nm::ref<s8>(nm::addr::face_key_colour_slot_4 + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x194), P<s8>(nm::addr::descriptor_extra_part_map), P<u16>(rec_off + nm::addr::face_key_colour_src_4), 1);
    nm::ref<s8>(nm::addr::face_key_colour_slot_8 + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x1BC), P<s8>(nm::addr::descriptor_leg_part_map_a), P<u16>(rec_off + nm::addr::face_key_colour_src_8), 1);
    nm::ref<s8>(nm::addr::face_key_colour_slot_9 + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x1C4), P<s8>(nm::addr::descriptor_leg_part_map_b), P<u16>(rec_off + nm::addr::face_key_colour_src_9), 1);
    nm::ref<s8>(nm::addr::face_key_colour_slot_7 + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x1DC), P<s8>(nm::addr::descriptor_layer_part_map), P<u16>(rec_off + nm::addr::face_key_colour_src_7), 1);
    nm::ref<s8>(nm::addr::face_key_colour_slot_5 + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x1AC), P<s8>(nm::addr::descriptor_arm_part_map_a), P<u16>(rec_off + nm::addr::face_key_colour_src_5), 1);
    nm::ref<s8>(nm::addr::face_key_colour_slot_6 + rec_off) = native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x1B4), P<s8>(nm::addr::descriptor_arm_part_map_b), P<u16>(rec_off + nm::addr::face_key_colour_src_6), 1);
    if (desc_v.skin_color() & 0x40) {
        nm::ref<s8>(nm::addr::face_key_colour_slot_a + rec_off) = nm_arg<s32>(native::ama_find_key_colours_in_parts(P<s16>(arg1 + 0x240), P<s8>(nm::addr::descriptor_body_picture_parts), P<u16>(rec_off + nm::addr::face_key_colour_src_a), 1));
    }
}

}  // namespace native
