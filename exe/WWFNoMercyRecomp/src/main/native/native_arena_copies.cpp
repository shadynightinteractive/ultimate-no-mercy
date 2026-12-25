// native_arena_copies.cpp -- the arena's other functions, natively (wwe13crowd step 10, 2026-12-01; notes PLAN_step11 11a-11d).
//
// Until now the mod changed these game functions by editing their MIPS (mod/gen/patches.py): every read of the arena's data, its
// close scene and its tables went through mod/src/arena.c's variables instead of the game's fixed addresses, so that each arena
// -- the game's ten, the arcade's, a folder's -- reads its own. Now none of them is the mod's:
//
//   - The proved originals with their tables through a base (tools/lift/table_bases.py; their proofs: identical machine code with
//     the bases at their defaults, and 200,000 random tests of the transformed text), "tier": "original" overrides here: each sets
//     its base from arena.c's variable as it is now -- what the mod's edit read at that moment -- and runs the original:
//       func_8001D354 (the crowd freed: arena_lists), func_8001F088 (the close scene's breakable pieces put back), func_80020940 (the
//       close scene freed) and func_8002173C (the close scene shown or hidden): arena_close; func_8001B0B8 (the announce table put
//       back): arena_table, and like func_8001B08C (the table's break started) nothing at all in an arena without a table -- the
//       mod's edit returned at their entries then.
//   - Our own copies of the converted texts (native_arena_copies.inc, written by tools/lift/arena_native_copies.py), "tier":
//     "native", changed only where the mod's edit changed them: the ropes' points (func_80021980) and the close scene's build,
//     frame and build-again (func_8001F2D8, 8001FFA8, 80020B58) -- the transform refuses those four, so each literal is placed by
//     the address it reads against the transform's own plan --; the announce table put right for the ring made again
//     (func_8001E488) with the game's own "no table" test (rules 0x100000 / the cage) true for an arena without one; the stage
//     set freed (func_8001DA24: the arena's parts array, the count built); the nameplate font (func_8000A470), the entrance
//     effect sets (func_8011D2F8) and the VS screen (func_80116194, 8011649C) from the arena's own tables. Proved play-identical
//     by lockstep parity in the game (before: the mod's edits; after: these), not by the tester.
//
// ([wwe13crowd step 10 S5] the table's set-up and every frame, func_8001DB4C and 8001DF38, are our own copies too -- the table
// through the arena's base, the game's "no table" test true for an arena without one -- run by native_announce.cpp's overrides,
// which then do JR's and King's own work: the mod's announcers hooked their returns.)
// Still the mod's (gen/patches.py): ovl_b's close-shot byte (func_80109F88), whose edit shares the function with the media's
// video step (logic.c entrance_video_step); and the arena's build entries (func_8001B220, 8001B3E4), which arena.c hooks to take
// the arena chosen.
//
// Where the values come from: arena.c's variables (the arena chosen and its data are still arena.c's -- notes PLAN_step11 11e moves
// them into the exe), told once, with the stage set's, through recomp_arcade_arena_build (native_arena_build.cpp).
#include <bit>
#include <cstdint>
#include "librecomp/game.hpp"
#include "native_hiac.h"
#include "nm_globals.h"
#include "native_logic_rumble.h"
#include "nm_constants.h"
#include "nm_render_scene.h"
#include "librecomp/helpers.hpp"
#include "lifted_overrides.h"
#include "../wwe13/wwe13_cheer.h"

wwe13_cheer::Cheer* arcade_view_cheer();
#include "native_belts.h"
#include "native_direct_call.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "lift_bases.h"
#include "../arcade_hd_overlay.h"

bool arcade_arenas_own_pieces(); // (arcade_arenas.cpp: the folder arena in play draws its own set and crowd)
bool arcade_arenas_per_rope_colors(); // (arcade_arenas.cpp: 3-color per-rope indexing into 0x80052860/6C/78)
bool arcade_arenas_rope_colors(uint8_t out[3][4][3]); // (arcade_arenas.cpp: explicit 3x4x3 per-rope RGBs)
bool arcade_arenas_no_table();   // (arcade_arenas.cpp: folder arena without announce table / JR & King)
bool arcade_arenas_no_steps();   // (arcade_arenas.cpp: folder arena without steel ring steps)
float arcade_arenas_table_dz();  // (arcade_arenas.cpp: -z shift for announce table when -z barricade expands)
int32_t arcade_choice_picked_native();
bool arcade_choice_has_nameplate_native(int32_t a);
uint32_t arcade_choice_nameplate_file0_native(int32_t a);
uint32_t arcade_packs_native_block(uint32_t bytes); // (arcade_packs.cpp: native expansion block)
namespace ent { bool in_full_arena_frame(); }   // (native_entrance.cpp: full-arena close shot / story place 6 active)
u32 arena_mod_value(int k);      // (native_arena_build.cpp: arena.c's variable k as it is now, 0 before it told)
u32 arena_mod_address(int k);    // (... and where it is)
void arena_lists_base();         // (... the lists' base from arena.c's arena_lists)

namespace native {
void arena_on_build(s32 venue);
void arena_on_scene(s32 scene);
}

namespace {

// arena.c's build_vars[] (native_arena_build.cpp's B_*)
enum { B_LISTS, B_SET_MESH, B_SET_PAL, B_SET_N, B_SET_Z, B_SET_BUILT, B_SET_PARTS, B_CLOSE, B_TABLE, B_NO_TABLE, B_FONT, B_FX,
       B_VS_PIECES, B_VS_A, B_VS_B, B_CLOSE_TAB, B_ON_BUILD, B_ON_SCENE };
// The game's own tables by the venue byte, and arena.c's variable for each (its value before arena.c told: the game's own)
enum { T_FONT, T_FX, T_VS_PIECES, T_VS_A, T_VS_B };
constexpr struct { int var; u32 game; } TABLES[5] = {
    { B_FONT, nm::addr::font_table_base },        // u16 [v % 10]: the nameplate font's file
    { B_FX, nm::addr::arena_effect_sets },          // ovl_b: 8 bytes [scene]: the entrance effect sets
    { B_VS_PIECES, nm::addr::arena_vs_pieces },   // ovl_c: ptr [v]: the VS screen's pieces
    { B_VS_A, nm::addr::arena_vs_table_a },        // ovl_c: u32 [row][v]: the VS screen's values
    { B_VS_B, nm::addr::arena_vs_table_b } };

// Resolves the RDRAM address of arena lookup table `t`, falling back to WWF No Mercy's stock table address.
u32 arena_table_of(int t) { const u32 v = arena_mod_value(TABLES[t].var); return v ? v : TABLES[t].game; }
// Syncs `lift_bases.arena_lists` to the active arena's lists base address.
void lists_base() { arena_lists_base(); }
// Syncs `lift_bases.arena_close` to the active arena's close-up scene table base, defaulting to 0x80050000.
void close_base() { const u32 b = arena_mod_value(B_CLOSE); lift_bases.arena_close = b ? b : 0x80050000u; }
u32 table_copy = 0;
// Secondary blank announce table (screen-right) state: 4 bones (4 * 0xDC) + 4 parts (4 * 0x34) = 0x440 bytes.
// Placed in unused expansion RAM (right after ANN_ZDL at 0x806F0000..0x806F4600 and well before
// ANN_ZBUF at 0x80700000).
constexpr u32 kTable2BlockAddr = 0x806F5000u;
constexpr u32 kTable2BlockSize = 4u * 0xDCu + 4u * 0x34u;
u32 g_table2_bones = 0;
u32 g_table2_parts = 0;
bool g_table2_has_parts = false;
bool g_table2_scene_hidden = false;
bool g_table1_broken = false;
bool g_table2_intact = true;
u8   g_table2_break_state = 0u;
u8   g_table2_break_frame = 0u;
u8   g_table2_break_slow = 0u;
u8   g_table2_break_slow_delay = 0u;

// 600-frame Instant Replay mirror for Announce Table 2 (matching Table 1's slot-0 0x2000 bit):
// Ensures Table 2 appears intact while a wrestler falls toward it on replay, shatters on the exact
// impact frame, loops cleanly on replay pass #2, and restores its true post-match broken state on exit.
bool g_table2_replay_intact[600] = {};
bool g_table2_replay_active = false;
bool g_table2_replay_was_intact = false;
bool g_table2_saved_intact = true;
u8   g_table2_saved_break_state = 0u;
u8   g_table2_saved_break_frame = 0u;
u8   g_table2_saved_break_slow = 0u;
u8   g_table2_saved_break_slow_delay = 0u;
bool g_table2_saved_scene_hidden = false;

bool ensure_table2_storage() {
    if (g_table2_bones) return true;
    for (u32 off = 0; off < kTable2BlockSize; off += 4u) {
        nm::ref<u32>(kTable2BlockAddr + off) = 0u;
    }
    g_table2_bones = kTable2BlockAddr;
    g_table2_parts = kTable2BlockAddr + 4u * 0xDCu;
    return true;
}

inline s32 table2_x_bits_from_table1(u32 pos_x_addr) {
    const f32 x1 = static_cast<f32>(nm::ref<f32>(pos_x_addr));
    const f32 x2 = x1 + (native::hiac_table2_render_x() - nm::consts::AnnounceTables::kTable1RenderX);
    return __builtin_bit_cast(s32, x2);
}

void table2_apply_transforms_and_show(bool show) {
    if (!g_table2_bones) return;
    for (u32 i = 0; i < 4u; ++i) {
        const u32 pos_base = lift_bases.arena_table + 0xB8u + i * nm::consts::RecordSize::kVec3f;
        const s32 tx = table2_x_bits_from_table1(pos_base);
        const s32 ty = nm::ref<s32>(pos_base + 4u);
        const s32 tz = nm::ref<s32>(pos_base + 8u);
        const u32 bone_addr = g_table2_bones + i * nm::consts::RecordSize::kBone;
        native::math_mtx_translate(P<void>(bone_addr + nm::consts::RecordSize::kBoneMatrixOffset), tx, ty, tz);
        const nm::view::BoneView bone(bone_addr);
        if (show) {
            bone.hidden() = (u8)((u8)bone.hidden() & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden));
        } else {
            bone.hidden() = (u8)((u8)bone.hidden() | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }
    }
    native::gameplay_scene_world_matrices((s32)g_table2_bones);
}

// Syncs `lift_bases.arena_table` for the main announce table, cloning and shifting its four X coordinates
// to screen-left (`kTable1RenderX`) and its four Z coordinates by any barricade expansion (`dz`).
void table_base() {
    const u32 b = arena_mod_value(B_TABLE);
    const u32 src = b ? b : 0x80050000u;
    const float dx = nm::consts::AnnounceTables::kTable1RenderX;
    const float dz = arcade_arenas_table_dz();
    if (dx == 0.0f && dz == 0.0f) { lift_bases.arena_table = src; return; }
    if (!table_copy) table_copy = arcade_packs_native_block(0x100u);
    if (!table_copy) { lift_bases.arena_table = src; return; }
    for (u32 k = 0; k < 0x100u; k += 4u) nm::ref<u32>(table_copy + k) = nm::ref<u32>(src + k);
    for (u32 off : { 0xB8u, 0xC4u, 0xD0u, 0xDCu }) {
        nm::ref<f32>(table_copy + off) = static_cast<f32>(nm::ref<f32>(table_copy + off)) + dx;
    }
    if (dz != 0.0f) {
        for (u32 off : { 0xC0u, 0xCCu, 0xD8u, 0xE4u }) {
            nm::ref<f32>(table_copy + off) = static_cast<f32>(nm::ref<f32>(table_copy + off)) + dz;
        }
    }
    lift_bases.arena_table = table_copy;
}
// Returns true if the active arena suppresses the ringside announce table.
bool arena_no_table() { return arena_mod_value(B_NO_TABLE) != 0 || arcade_arenas_no_table(); }
// Returns true if the active arena suppresses the steel ring steps.
bool arena_no_steps() { return arena_mod_value(B_NO_TABLE) != 0 || arcade_arenas_no_steps() || native::hiac_in_stock_arena(); }
// Returns the number of stage-set mesh parts built for the current arena.
u32 arena_set_built() { return arena_mod_value(B_SET_BUILT); }
// Returns the RDRAM address of the stage-set mesh parts array for the current arena, or the stock default.
u32 arena_set_parts() { const u32 a = arena_mod_address(B_SET_PARTS); return a ? a : nm::addr::stage_set_parts_default; }

}  // namespace

#include "native_arena_copies.inc"

// ([wwe13crowd step 10 S5] native_announce.cpp) arena.c's arena_no_table as it is now: no table, so no JR and King
bool arena_without_table() { return arena_no_table(); }
// Whether the active arena has no steel ring steps (built-in no-table arena or folder no_steps/no_table).
bool arena_without_steps() { return arena_no_steps(); }

namespace native {

// Frees the arena's crowd and backdrop model parts using the active arena's lists base.
void crowd_free(void) { lists_base(); native::orig_func_8001D354(); }
// Resets the breakable backstage/close-up scene prop pieces to their starting transforms using the active close-scene base.
void close_scene_pieces_back(void) { close_base(); native::orig_func_8001F088(); }
// Releases all allocated geometry for the active close-up or backstage scene using the active close-scene base.
void close_scene_free(void) { close_base(); native::orig_func_80020940(); }
// Shows or hides the close-up/backstage scene, suppressing display whenever the full-arena stage entrance frame is active.
void close_scene_show(s32 arg0) {
    if (arg0 != 0 && ent::in_full_arena_frame()) arg0 = 0;   // (never show closeup scene over full-arena stage frame)
    close_base();
    native::orig_func_8002173C(arg0);
}
// Restores the announce table pieces to their intact positions, skipping arenas without an announce table.
void table_back(void) {
    if (arena_no_table()) {
        nm::render::set_announce_table_state(false, false);
        g_table2_scene_hidden = true;
        if (g_table2_bones) {
            for (u32 i = 0; i < 4u; ++i) {
                nm::view::BoneView(g_table2_bones + i * 0xDCu).hidden() |= nm::consts::WrestlerFlags::Misc::kBoneHidden;
            }
        }
        return;                         // (an arena without the announce table: nothing to put back)
    }
    table_base();
    native::orig_func_8001B0B8();
    g_table1_broken = false;
    // Never resurrect Announce Table 2 mid-match (e.g. when Instant Replay or a scene transition
    // calls table_back() because Table 1 is still intact while Table 2 was already shattered).
    // While Instant Replay is active, table2_replay_step() owns Table 2's exact per-frame state.
    if (!g_table2_replay_active) {
        if (nm::match_frames() == 0u || g_table2_intact) {
            g_table2_intact = true;
            g_table2_break_state = 0u;
            g_table2_break_frame = 0u;
            g_table2_break_slow = 0u;
            g_table2_break_slow_delay = 0u;
            g_table2_scene_hidden = false;
            if (g_table2_has_parts) {
                table2_apply_transforms_and_show(true);
            }
        } else if (g_table2_has_parts && g_table2_break_state >= 3u) {
            table2_apply_transforms_and_show(false);
        }
    }
    nm::render::set_announce_table_state(true, false);
}
bool table2_is_intact(void) { return g_table2_intact && !arena_no_table(); }
void table2_reset_intact(void) {
    g_table2_intact = !arena_no_table();
    g_table2_break_state = 0u;
    g_table2_break_frame = 0u;
    g_table2_break_slow = 0u;
    g_table2_break_slow_delay = 0u;
    g_table2_replay_active = false;
    g_table2_replay_was_intact = false;
    for (int i = 0; i < 600; ++i) g_table2_replay_intact[i] = g_table2_intact;
}
void table2_replay_record_frame(int frame_idx) {
    if (frame_idx < 0 || frame_idx >= 600) return;
    g_table2_replay_intact[frame_idx] = g_table2_intact && !arena_no_table();
}
void table2_replay_step(int frame_idx, int fading) {
    if (arena_no_table() || !g_table2_has_parts || frame_idx < 0 || frame_idx >= 600) return;
    if (!g_table2_replay_active) {
        g_table2_replay_active = true;
        g_table2_replay_was_intact = false;
        g_table2_saved_intact = g_table2_intact;
        g_table2_saved_break_state = g_table2_break_state;
        g_table2_saved_break_frame = g_table2_break_frame;
        g_table2_saved_break_slow = g_table2_break_slow;
        g_table2_saved_break_slow_delay = g_table2_break_slow_delay;
        g_table2_saved_scene_hidden = g_table2_scene_hidden;
    }
    const bool intact_now = g_table2_replay_intact[frame_idx];
    if (intact_now) {
        g_table2_replay_was_intact = true;
        g_table2_intact = true;
        g_table2_break_state = 0u;
        g_table2_break_frame = 0u;
        g_table2_break_slow = 0u;
        g_table2_break_slow_delay = 0u;
        g_table2_scene_hidden = false;
        table2_apply_transforms_and_show(true);
    } else if (g_table2_replay_was_intact) {
        g_table2_replay_was_intact = false;
        g_table2_scene_hidden = false;
        if (!fading) {
            native::aud_play_menu_sound(0x33);
        }
        table2_break_start(1);
    } else if (g_table2_break_state == 0u) {
        g_table2_intact = false;
        g_table2_break_state = 3u;
        table2_apply_transforms_and_show(false);
    }
}
void table2_replay_loop_reset() {
    g_table2_replay_was_intact = false;
}
void table2_replay_end() {
    if (!g_table2_replay_active) return;
    g_table2_replay_active = false;
    g_table2_replay_was_intact = false;
    g_table2_intact = g_table2_saved_intact;
    g_table2_break_state = g_table2_saved_break_state;
    g_table2_break_frame = g_table2_saved_break_frame;
    g_table2_break_slow = g_table2_saved_break_slow;
    g_table2_break_slow_delay = g_table2_saved_break_slow_delay;
    g_table2_scene_hidden = g_table2_saved_scene_hidden;
    if (g_table2_has_parts) {
        if (g_table2_intact && !g_table2_scene_hidden) {
            table2_apply_transforms_and_show(true);
        } else if (g_table2_break_state >= 3u || g_table2_scene_hidden) {
            table2_apply_transforms_and_show(false);
        }
    }
}
void table2_break_start(s32 slow) {
    if (arena_no_table()) return;
    const bool was_intact = g_table2_intact;
    g_table2_intact = false;
    g_table2_break_state = 1u;
    g_table2_break_frame = 0u;
    g_table2_break_slow = static_cast<u8>(slow ? 1 : 0);
    g_table2_break_slow_delay = static_cast<u8>(slow ? 2 : 0);
    if (was_intact) {
        if (wwe13_cheer::Cheer* c = arcade_view_cheer()) c->table_break();
    }
}
// Shows or hides the secondary blank announce table (used by entrance/backstage scene toggles).
void table2_show(bool show) {
    g_table2_scene_hidden = !show;
    if (!g_table2_bones) return;
    if (show && !g_table2_has_parts) return;
    for (u32 i = 0; i < 4u; ++i) {
        const nm::view::BoneView bone(g_table2_bones + i * 0xDCu);
        if (show) {
            bone.hidden() = (u8)((u8)bone.hidden() & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden));
        } else {
            bone.hidden() = (u8)((u8)bone.hidden() | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }
    }
    native::gameplay_scene_world_matrices((s32)g_table2_bones);
}
// Frees the secondary blank announce table's loaded part meshes, if any.
void table2_free_parts(void) {
    if (!g_table2_has_parts || !g_table2_bones || !g_table2_parts) return;
    u32 bone = g_table2_bones;
    u32 part = g_table2_parts;
    for (u32 i = 0; i < 4u; ++i) {
        native::glc_free_part_meshes((s32)bone, (s32)part);
        bone += 0xDCu;
        part += 0x34u;
    }
    g_table2_has_parts = false;
}
// Starts the announce table break sequence unless the active arena has no announce table.
void table_break_start(s32 arg0) {
    if (arena_no_table()) return;                         // (... nor to break)
    native::orig_func_8001B08C(arg0);
    nm::render::set_announce_table_state(true, true);
}
// Entry override for initial venue geometry build: notifies the arena manager, syncs the close-scene base, and builds the venue.
void arena_build_entry(s32 arg0) {
    native::arena_on_build(arg0);
    close_base();
    native::orig_func_8001B220(arg0);
}
// Entry override for switching between ring and close-up/backstage scenes: updates arena state, syncs the close-scene base, and switches scenes.
void arena_scene_entry(s32 arg0) {
    native::arena_on_scene(arg0);
    close_base();
    native::orig_func_8001B3E4(arg0);
}

}  // namespace native
