// native_rom_clean_final_goto.cpp -- Clean native C++ overrides for the final 61 straight-line
// game functions and 19 structured control-flow functions across AI, combat states,
// menu/editor UI, graphics widgets, audio synthesis/pull, and match setup
// (Batch 95: 80 functions, prefix: cfg_).

//
// The overrides appear in address-table order, not grouped by theme. They fall into these kinds:
//   - AI plan handlers (cfg_ai_plan_*): step machines on the current AI record that set the
//     virtual pad's held/pressed buttons for the CPU wrestler;
//   - wrestler state steps (cfg_wrestler_state_*): step machines on the wrestler's phase;
//   - menu / editor pages: "*_page_enter" builds a page's widgets, "*_page_run" handles input;
//   - display-list drawing for rows, panels, fonts, intro effects and widgets;
//   - audio pull stages (envelope mixer, raw 16-bit and ADPCM decoders), match object models,
//     match area set-up and the main game loop.
// The anonymous namespace holds small display-list, vertex and unaligned-access helpers.
#include <bit>
#include <cstdint>
#include <cstring>
#include <vector>
#include "lift_call.h"
#include "native_caw.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "nm_constants.h"
#include "native_direct_call.h"
#include "native_hiac.h"
#include "native_roster.h"
#include "native_weapons.h"
#include "native_hiac.h"
#include "native_story_scene_slots.h"

extern "C" {
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
void rw_cam_sel_a3(uint8_t* rdram, recomp_context* ctx); // camera_framing_set_a3
void func_80116130(uint8_t* rdram, recomp_context* ctx); // camera_slot_mask
void func_80018258(uint8_t* rdram, recomp_context* ctx); // clear_rumble_and_slot_bytes
void func_8012EA74(uint8_t* rdram, recomp_context* ctx); // distance_xz
void func_80034B50(uint8_t* rdram, recomp_context* ctx); // gu_align_f
void rw_rp_set_a0(uint8_t* rdram, recomp_context* ctx); // mark_replay_worthy_wide_slot
void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void rw_col_result(uint8_t* rdram, recomp_context* ctx); // results_column_outcome
void func_80040280(uint8_t* rdram, recomp_context* ctx); // s64_to_float
void func_80132FFC(uint8_t* rdram, recomp_context* ctx); // track_reversal_buttons
}

#include "native_mod_bootstrap.h"
bool arena_without_steps();

namespace game {
s32 mark_replay_worthy_wide_slot_native(s32 slot_offset);
}

namespace native {

namespace {

// Upper 16 bits of an address as used by a MIPS lui/addiu pair.
constexpr u32 cfg_hi(u32 addr) {
    return (addr + 0x8000u) & 0xFFFF0000u;
}

// Big-endian 32-bit load from a possibly unaligned guest address.
inline u32 cfg_unaligned_load32(u32 a) {
    u32 shift = (a & 3u) * 8u;
    u32 first = nm::ref<u32>(a & ~3u);
    u32 last = nm::ref<u32>((a + 3u) & ~3u);
    return shift == 0u ? first : (first << shift) | (last >> (32u - shift));
}

// Big-endian 32-bit store to a possibly unaligned guest address.
inline void cfg_unaligned_store32(u32 a, u32 v) {
    nm::ref<u8>(a) = (u8)(v >> 24);
    nm::ref<u8>(a + 1u) = (u8)(v >> 16);
    nm::ref<u8>(a + 2u) = (u8)(v >> 8);
    nm::ref<u8>(a + 3u) = (u8)v;
}

// Saves a recompiler register and restores it when the scope ends.
struct CfgKeepReg {
    gpr& reg;
    gpr saved;
    explicit CfgKeepReg(gpr& r) : reg(r), saved(r) {}
    ~CfgKeepReg() { reg = saved; }
};

constexpr u32 kAddrKseg0 = 0x80000000u;
constexpr u32 kAddrTextPctD = nm::addr::rom_fmt_int;
constexpr u32 kAddrTextPctC = nm::addr::rom_fmt_char;
constexpr u32 kAddrTextDecision2 = nm::addr::rom_label_decision;
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;
// Write a full vertex record (position, texture coordinates, RGBA) with a zero flag word.
inline void cfg_write_vertex_rgba(u32 addr, s16 x, s16 y, s16 z, s16 s, s16 t, u8 r, u8 g, u8 b, u8 a) {
    nm::view::VertexView(addr).x() = x;
    nm::view::VertexView(addr).y() = y;
    nm::view::VertexView(addr).z() = z;
    nm::view::VertexView(addr).flag() = 0;
    nm::view::VertexView(addr).s() = s;
    nm::view::VertexView(addr).t() = t;
    nm::view::VertexView(addr).r() = r;
    nm::view::VertexView(addr).g() = g;
    nm::view::VertexView(addr).b() = b;
    nm::view::VertexView(addr).a_() = a;
}

// Append one display-list command (two words) at a P<void> cursor and advance it.
inline void cfg_emit_gfx(P<void>& cursor, u32 w0, u32 w1) {
    *P<s32>(cursor) = (s32)w0;
    nm::view::GfxView(cursor).w1() = (s32)w1;
    cursor += 8;
}

// Rebuild the nine photo tiles and the title strip of the current select box.
inline void cfg_rebuild_select_box_widgets(s32 mode) {
    for (s32 i = 0; i < 9; ++i) {
        native::roster_edit_photo_tile(i, 0, nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), mode);
    }
    native::otf_make_select_box_title(nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), mode);
}

// Widget index of the scroll list's cursor row within its ring of reusable row widgets.
inline s32 cfg_scroll_ring_index(s32 cursor, s32 top, s32 rows, s32 ring_offset) {
    s32 rel = cursor - top;
    s32 wrap = rows - ring_offset;
    return (rel < (wrap + 1)) ? (rel + ring_offset) : ((rel - 1) - wrap);
}

// Append one display-list command at a raw address cursor and advance it.
inline void emit_gfx(u32& dl, u32 w0, u32 w1) {
    *P<u32>(dl) = w0;
    nm::view::GfxView(dl).w1_u() = w1;
    dl += 8u;
}

// Emit the commands that load a palette and a 4- or 8-bit colour-indexed texture of the
// given size with the given clamp/mask settings. Returns the advanced cursor.
inline u32 emit_ci_texture_load(u32 dl, u32 picture_addr, u32 palette_addr, s32 tex_w, s32 tex_h,
                                u8 cms, u8 cmt, u8 masks, u8 maskt) {
    emit_gfx(dl, 0xE3001001u, 0x8000u);
    bool is_ci8 = (nm::view::PartPicHeaderView(picture_addr).kind() == 1u);
    emit_gfx(dl, 0xFD100000u, palette_addr - 0x80000000u);
    emit_gfx(dl, 0xE8000000u, 0u);
    emit_gfx(dl, 0xF5000100u, 0x07000000u);
    emit_gfx(dl, 0xE6000000u, 0u);
    emit_gfx(dl, 0xF0000000u, is_ci8 ? 0x073FC000u : 0x0703C000u);
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xFD500000u, picture_addr - 0x80000000u + 0x8u);
    u32 tile_flags = (((u32)(cmt & 3u) << 18) | ((u32)(maskt & 0xFu) << 14) |
                      ((u32)(cms & 3u) << 8) | ((u32)(masks & 0xFu) << 4));
    emit_gfx(dl, 0xF5500000u, tile_flags | 0x07000000u);
    emit_gfx(dl, 0xE6000000u, 0u);

    s32 row_words;
    s32 last_texel;
    if (!is_ci8) {
        row_words = (tex_w < 0 ? tex_w + 0xF : tex_w) >> 4;
        last_texel = ((tex_w * tex_h + 3) >> 2) - 1;
    } else {
        row_words = (tex_w < 0 ? tex_w + 7 : tex_w) >> 3;
        last_texel = ((tex_w * tex_h + 1) >> 1) - 1;
    }
    if (last_texel >= 0x800) {
        last_texel = 0x7FF;
    }
    s32 dxt_num = (row_words > 0) ? (row_words + 0x7FF) : 0x800;
    s32 dxt = (row_words <= 0 ? dxt_num : LIFT_DIV(dxt_num, row_words)) & 0xFFF;
    emit_gfx(dl, 0xF3000000u, (((u32)(last_texel & 0xFFF) << 12) | 0x07000000u | (u32)dxt));
    emit_gfx(dl, 0xE7000000u, 0u);

    u32 set_tile_w0;
    if (!is_ci8) {
        s32 line = ((((s32)(s16)tex_w >> 1) + 7) >> 3) & 0x1FF;
        set_tile_w0 = ((u32)line << 9) | 0xF5400000u;
    } else {
        s32 line = ((tex_w + 7) >> 3) & 0x1FF;
        set_tile_w0 = ((u32)line << 9) | 0xF5480000u;
    }
    emit_gfx(dl, set_tile_w0, tile_flags);
    emit_gfx(dl, 0xF2000000u,
             ((((u32)((tex_w - 1) * 4) & 0xFFFu) << 12) | ((u32)((tex_h - 1) * 4) & 0xFFFu)));
    return dl;
}

// Same ring-slot calculation as cfg_scroll_ring_index, written with an early return.
inline s32 scroll_list_ring_slot(s32 cursor, s32 top, s32 rows, s32 ring_offset) {
    s32 rel = cursor - top;
    s32 wrap_span = rows - ring_offset;
    if (rel < wrap_span + 1) {
        return rel + ring_offset;
    }
    return (rel - 1) - wrap_span;
}

// Append one command through a pointer to the display-list cursor.
inline void emit_gfx_cursor(u32 cursor_slot, u32 w0, u32 w1) {
    u32 dl = *P<u32>(cursor_slot);
    *P<u32>(dl) = w0;
    nm::view::GfxView(dl).w1_u() = w1;
    *P<u32>(cursor_slot) = dl + 8;
}

// Write a full vertex record including its flag word.
inline void write_vtx(u32 vtx, s16 x, s16 y, s16 z, s16 flag, s16 s, s16 t, u8 r, u8 g, u8 b, u8 a) {
    nm::view::VertexView(vtx).x() = x;
    nm::view::VertexView(vtx).y() = y;
    nm::view::VertexView(vtx).z() = z;
    nm::view::VertexView(vtx).flag() = flag;
    nm::view::VertexView(vtx).s() = s;
    nm::view::VertexView(vtx).t() = t;
    nm::view::VertexView(vtx).r() = r;
    nm::view::VertexView(vtx).g() = g;
    nm::view::VertexView(vtx).b() = b;
    nm::view::VertexView(vtx).a_() = a;
}

// Pack a screen position into the 10.2 fixed-point word used by the vertex-modify command.
inline u32 pack_screen_xy(s32 x, s32 y) {
    return ((u32)(y << 18) >> 16) | ((u32)x << 18);
}

// Pack a halved, 4-aligned x value into the upper half of a command word.
inline u32 pack_flip_x(u32 v) {
    return (((v + (v >> 31)) * 2u) & 0xFFFCu) << 16;
}

// Append one display-list command at a u32 cursor (overload of the P<void> version).
inline void cfg_emit_gfx(u32& dl, u32 w0, u32 w1) {
    *P<u32>(dl) = w0;
    nm::view::GfxView(dl).w1_u() = w1;
    dl += 8u;
}

// Write vertex `idx` of a vertex array: position with z = 0, texture coordinates and RGBA.
inline void cfg_set_vtx(u32 verts, s32 idx, s16 x, s16 y, s16 s, s16 t, u8 r, u8 g, u8 b, u8 a) {
    u32 v = verts + (u32)(idx * 0x10);
    nm::view::VertexView(v).x() = x;
    nm::view::VertexView(v).y() = y;
    nm::view::VertexView(v).z() = 0;
    nm::view::VertexView(v).flag() = 0;
    nm::view::VertexView(v).s() = s;
    nm::view::VertexView(v).t() = t;
    nm::view::VertexView(v).r() = r;
    nm::view::VertexView(v).g() = g;
    nm::view::VertexView(v).b() = b;
    nm::view::VertexView(v).a_() = a;
}

// Emit the commands that place a text texture as a free-form quad: four screen-space corner
// positions, matching texture coordinates and the two triangles.
inline void cfg_emit_catchphrase_quad(u32& dl, s32 x0, s32 x1, s32 y0, s32 y1, s32 y2, s32 y3, u32 styled_rec) {
    s32 tex_w = (s32)nm::view::TextTextureView(styled_rec).width();
    s32 tex_h = (s32)nm::view::TextTextureView(styled_rec).height();
    u32 s_shift = (u32)tex_w << 21;
    u32 t_shift = ((u32)tex_h << 21) >> 16;
    cfg_emit_gfx(dl, 0x02180000u, (((u32)y0 << 18) >> 16) | ((u32)x0 << 18));
    cfg_emit_gfx(dl, 0x02180002u, (((u32)y1 << 18) >> 16) | ((u32)x1 << 18));
    cfg_emit_gfx(dl, 0x02180004u, (((u32)y2 << 18) >> 16) | ((u32)x0 << 18));
    cfg_emit_gfx(dl, 0x02180006u, (((u32)y3 << 18) >> 16) | ((u32)x1 << 18));
    cfg_emit_gfx(dl, 0x02140000u, 0u);
    cfg_emit_gfx(dl, 0x02140002u, s_shift);
    cfg_emit_gfx(dl, 0x02140004u, t_shift);
    cfg_emit_gfx(dl, 0x02140006u, t_shift | s_shift);
    cfg_emit_gfx(dl, 0x07000206u, 0x00000604u);
}

// Host lookup mirror of gwm_part_option_entry (unfiltered) returning item id and tag byte.
inline void cfg_part_option_id_and_tag(s32 part, s32 n, s32 target_idx, s32 mask, u8& out_id, u8& out_tag) {
    s32 remaining = target_idx;
    s32 file = *P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2));
    u32 p = (u32)native::qcs_load_page_text_file(file) + 0xAu;

    for (s32 skip_group = n - 1; skip_group != -1; --skip_group) {
        while (*P<u8>(p++) != 0u) {}
        u32 sub_count = *P<u8>(p);
        p += 3u;
        for (u32 i = 0; i < sub_count; ++i) {
            do {
                p += 1u;
            } while (*P<u8>(p) != 0u);
            p += 3u;
        }
    }

    while (*P<u8>(p++) != 0u) {}
    u32 entry_count = *P<u8>(p);
    u32 entry_ptr = p + 3u;

    for (u32 j = 0; j < entry_count; ++j) {
        u8 id_byte = *P<u8>(entry_ptr);
        u32 scan = entry_ptr + 1u;
        while (*P<u8>(scan) != 0u) {
            scan += 1u;
        }
        u8 mask_byte = nm::view::PartColourPairView(scan).col_a();
        u8 extra_byte = nm::view::PartColourPairView(scan).col_b();
        entry_ptr = scan + 3u;

        if ((mask & (s32)mask_byte) != 0) {
            remaining -= 1;
            if (remaining < 0) {
                out_id = id_byte;
                out_tag = extra_byte;
                return;
            }
        }
    }

    out_id = 0u;
    out_tag = *P<u8>(nm::addr::rom_label_error);
}

// Loads card presets from the save image (mirroring tfs_load_presets_from_save without writing
// unpacked names) and returns preset_byte_1.
inline u8 cfg_load_presets_from_save_byte1() {
    u32 img = *P<u32>(nm::addr::save_image);
    nm::state::zero_presets(15u);
    u8 byte1 = static_cast<u8>(nm::view::SaveImageView(img).preset_byte_1());
    u32 saved = img + 0x6E84u;
    u32 preset = nm::addr::card_entries;
    for (s32 i = 0; i < 0xF; ++i, saved += 0xEu, preset += 0x22u) {
        nm::view::PresetRecordView(preset).title_slot_u() = static_cast<u8>(*P<u8>(saved));
        native::qcs_unpack_rules((s32)(saved + 0xAu), (s32)(preset + 0xFu));
        native::ama_unpack_preset((s32)(saved + 1u), (s32)preset);
    }
    return byte1;
}

// Host-array mirror of ama_clear_removed_ally_refs.
inline void cfg_clear_removed_ally_refs_host(const s32* ids, s32 count) {
    s32 blk1 = static_cast<s32>(native::mem_heap_alloc(0x6D8).a);
    s32 blk2 = static_cast<s32>(native::mem_heap_alloc(0x6E).a);
    for (s32 i = 0; i < 0x24; ++i) {
        s32 id = (i >= 0x12) ? (i + 0xAEF) : (i + 0xA01);
        s32 mset = native::wh_superstar_moveset(id);
        if (mset != 0) {
            native::hooks_roster_unpack(mset, blk1, mset + 0xB8, blk2);
            for (s32 j = 0; j < count; ++j) {
                s32 rem_id = ids[j];
                if (rem_id < 0xB01) {
                    if ((s32)nm::view::AbilitiesRecordView(blk2).ally_id_0() == rem_id) {
                        nm::view::AbilitiesRecordView(blk2).ally_id_0() = 0;
                        nm::view::AbilitiesRecordView(blk2).ally_role_0() = 0;
                    }
                    if ((s32)nm::view::AbilitiesRecordView(blk2).ally_id_1() == rem_id) {
                        nm::view::AbilitiesRecordView(blk2).ally_id_1() = 0;
                        nm::view::AbilitiesRecordView(blk2).ally_role_1() = 0;
                    }
                    if ((s32)nm::view::AbilitiesRecordView(blk2).ally_id_2() == rem_id) {
                        nm::view::AbilitiesRecordView(blk2).ally_id_2() = 0;
                        nm::view::AbilitiesRecordView(blk2).ally_role_2() = 0;
                    }
                    if ((s32)nm::view::AbilitiesRecordView(blk2).ally_id_3() == rem_id) {
                        nm::view::AbilitiesRecordView(blk2).ally_id_3() = 0;
                        nm::view::AbilitiesRecordView(blk2).ally_role_3() = 0;
                    }
                }
            }
            native::wh_pack_moveset(blk1, mset, blk2, mset + 0xB8);
        }
    }
    if (blk1 != 0) native::mem_heap_free(blk1);
    if (blk2 != 0) native::mem_heap_free(blk2);
}

} // namespace

// func_8010B544 (ai_plan_118_climb_in)
// AI plan 118: a partner on the apron climbs into the ring. Step 0 aims at a point on his
// apron side beside his partner, step 1 walks there, step 2 waits (up to 100 frames) for a
// chance to enter while free to act, step 3 continues against the legal opponent or
// switches to plan 0x44 when the target is far away. Unexpected situations cancel the plan.
void cfg_ai_plan_118_climb_in(void) {
    P<void> ai_rec = nm::ai_record_now();
    s32 plan_step = nm::view::AiRecordView(ai_rec).plan_step();
    s32 step_below_2 = (plan_step < 2) ? 1 : 0;

    // Step 1: on the apron, signal on arrival and start the wait counter.
    if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(ai_rec).own_situation();
        if (own_sit == 2) {
            const f32 dx = nm::view::AiRecordView(ai_rec).plan_point_x() - nm::ref<f32>(nm::addr::ai_own_x);
            const f32 dz = nm::view::AiRecordView(ai_rec).plan_point_z() - nm::ref<f32>(nm::addr::ai_own_x + 8u);
            f32 dist = sqrtf(dx * dx + dz * dz);
            if ((f64)dist < nm::ref<f64>(nm::addr::select_box_half)) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = 0xF00;
            }
            P<void> rec_now = nm::ai_record_now();
            s32 cur_step = nm::view::AiRecordView(rec_now).plan_step();
            nm::view::AiRecordView(rec_now).step_counter() = 0x64;
            nm::view::AiRecordView(rec_now).plan_step() = cur_step + 1;
        } else {
            native::ai_set_plan(0);
        }
        return;
    }

    // Step 0: stick direction and plan point for his side of the ring.
    if (step_below_2 != 0) {
        if (plan_step == 0) {
            s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
            s32 zone = nm::view::WrestlerView(wrestler).zone_index();
            u16 climb_stick = *P<u16>(nm::addr::ai_climb_in_zone_sticks + (u32)(zone * 2));
            nm::view::AiRecordView(ai_rec).buttons_held() = (u16)(climb_stick | 4u);

            zone = nm::view::WrestlerView(wrestler).zone_index();
            nm::view::AiRecordView(ai_rec).built_buttons() = *P<u16>(nm::addr::side_stick_bits_2 + (u32)(zone * 2));

            zone = nm::view::WrestlerView(wrestler).zone_index();
            if (zone == 0) {
                s32 partner = nm::ai_partner();
                nm::view::AiRecordView(ai_rec).plan_point_z() = 265.0f;
                nm::view::AiRecordView(ai_rec).plan_point_x() = (f32)((f64)nm::view::WrestlerView(partner).body_x() - nm::f64_175_2());
            } else if (zone == 1) {
                s32 partner = nm::ai_partner();
                nm::view::AiRecordView(ai_rec).plan_point_x() = 265.0f;
                nm::view::AiRecordView(ai_rec).plan_point_z() = (f32)((f64)nm::view::WrestlerView(partner).body_z() - nm::f64_175_3());
            } else if (zone == 2) {
                s32 partner = nm::ai_partner();
                nm::view::AiRecordView(ai_rec).plan_point_z() = -265.0f;
                nm::view::AiRecordView(ai_rec).plan_point_x() = (f32)((f64)nm::view::WrestlerView(partner).body_x() + nm::f64_175_4());
            } else if (zone == 3) {
                s32 partner = nm::ai_partner();
                nm::view::AiRecordView(ai_rec).plan_point_x() = -265.0f;
                nm::view::AiRecordView(ai_rec).plan_point_z() = (f32)((f64)nm::view::WrestlerView(partner).body_z() + nm::f64_175_5());
            }

            P<void> rec_now = nm::ai_record_now();
            s32 next_step = nm::view::AiRecordView(rec_now).plan_step() + 1;
            nm::view::AiRecordView(rec_now).plan_point_y() = 0;
            nm::view::AiRecordView(rec_now).plan_step() = next_step;
        }
        return;
    }

    // Step 2: keep approaching, or wait for the moment to climb in.
    if (plan_step == 2) {
        s32 own_sit = nm::view::AiRecordView(ai_rec).own_situation();
        s32 sit_below_3 = (own_sit < 3) ? 1 : 0;
        if (own_sit == 2) {
            const f32 dx = nm::view::AiRecordView(ai_rec).plan_point_x() - nm::ref<f32>(nm::addr::ai_own_x);
            const f32 dz = nm::view::AiRecordView(ai_rec).plan_point_z() - nm::ref<f32>(nm::addr::ai_own_x + 8u);
            f32 dist = sqrtf(dx * dx + dz * dz);
            if ((f64)dist < nm::ref<f64>(nm::addr::select_held_id)) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = 0xF00;
            }
        } else if (sit_below_3 == 0) {
            if (own_sit != 0x30) {
                native::ai_set_plan(0);
                return;
            }
            nm::view::AiRecordView(ai_rec).plan_step() = 3;
        } else {
            if (own_sit != 1) {
                native::ai_set_plan(0);
                return;
            }
            s32 next_cnt = nm::view::AiRecordView(ai_rec).step_counter() - 1;
            nm::view::AiRecordView(ai_rec).step_counter() = next_cnt;
            if (next_cnt >= 0) {
                s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
                s16 slot = nm::view::WrestlerView(wrestler).slot();
                if (native::pmc_non_legal_man_free_to_act((s32)slot) != 0) {
                    P<void> rec_now = nm::ai_record_now();
                    s32 w_now = nm::ref<s32>(nm::addr::ai_wrestler_now);
                    nm::view::AiRecordView(rec_now).buttons_pressed() = 8;
                    s32 zone = nm::view::WrestlerView(w_now).zone_index();
                    u16 stick = *P<u16>(nm::addr::side_stick_bits_2 + (u32)(zone * 2));
                    nm::view::AiRecordView(rec_now).buttons_held() = stick;
                } else {
                }
            } else {
                native::ai_set_plan(0);
            }
        }
        return;
    }

    // Step 3: in the ring; act on the target or hand over to the follow-up plan.
    if (plan_step == 3) {
        s32 own_sit = nm::view::AiRecordView(ai_rec).own_situation();
        if (own_sit != 1) {
            if (own_sit != 0x30) {
                native::ai_set_plan(0);
            }
        } else {
            s32 target = nm::ref<s32>(nm::addr::ai_target_now);
            s32 bit4 = nm::view::WrestlerView(target).control_flags() & 0x10;
            if (bit4 != 0) {
                native::ai_press_c_right_when_free();
            } else {
                if (!(nm::ref<f64>(nm::addr::select_confirmed) < (f64)nm::view::AiRecordView(ai_rec).estimate_of_68())) {
                    native::ai_set_plan(0);
                    return;
                }
                native::ai_set_plan(0x44);
            }
        }
    }
}

// func_80143B94 (build_object_wall_quads)
// Build the collision quad(s) for a match object from its shape points, including the plane
// normal. Shape kind 2 makes a 30-unit-wide strip between two points, kind 4 a quad from
// four points (last two swapped into winding order), kind 8 two quads; other kinds do nothing.
void cfg_build_object_wall_quads(s32 object, s32 out) {
    native::mem_zero_bytes(out, 0x30);
    native::mem_zero_bytes(out + 1, 0x30);

    // Shape record of this object and a helper that converts four points to short vectors.
    s32 base_off = object * 0x8C;
    s32 kind = *P<s8>(nm::addr::object_shape_kind_entry + (u32)base_off);

    auto write_quad_points = [](s32 dst_addr, s32 src_off) {
        for (s32 k = 0; k < 4; ++k) {
            u32 off = (u32)(src_off + k * 0xC);
            u32 p = (u32)(dst_addr + k * 6);
            nm::view::VertexView(p).x() = (s16)-LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_points + off));
            nm::view::VertexView(p).y() = (s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_point_y + off));
            nm::view::VertexView(p).z() = (s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_point_z + off));
        }
    };

    auto write_triangle_normal = [](const nm::Vec3f& a, const nm::Vec3f& b, const nm::Vec3f& c, u32 dst) {
        const nm::Vec3f ab = native::math_vec3_sub_native(a, b);
        const nm::Vec3f bc = native::math_vec3_sub_native(b, c);
        const nm::Vec3f n = native::math_vec3_cross_native(ab, bc);
        const f32 len = native::math_vec3_length_native(n);
        native::math_write_vec3(dst, {n.x / len, n.y / len, n.z / len});
    };

    s32 cur_out = out;
    nm::Vec3f v_a{};
    s32 v_b_src = 0;

    // Kind 2: strip centred between the two points, rotated to their direction.
    if (kind == 2) {
        nm::Vec3f pts[2]{};
        for (s32 i = 0; i < 2; ++i) {
            u32 off = (u32)(base_off + i * 0xC);
            pts[i].x = (f32)-(s32)(s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_points + off));
            pts[i].y = (f32)(s32)(s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_point_y + off));
            pts[i].z = (f32)(s32)(s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_point_z + off));
        }
        f64 half = nm::f64_0p5_37();
        nm::Vec3f center{};
        center.x = (f32)((f64)(pts[0].x + pts[1].x) * half);
        center.z = (f32)((f64)(pts[0].z + pts[1].z) * half);

        s32 angle = native::math_angle_to_native(pts[0], pts[1]);
        f32 dist = native::math_distance_xz_native(pts[0], pts[1]);

        f32 y0 = pts[0].y;
        f32 y1 = pts[1].y;
        f32 half_d = (f32)((f64)dist * half);
        f32 neg_half_d = -half_d;

        nm::Vec3f corners[4] = {
            {-15.0f, y0, half_d},
            {15.0f, y0, half_d},
            {15.0f, y1, neg_half_d},
            {-15.0f, y1, neg_half_d},
        };

        for (s32 j = 0; j < 4; ++j) {
            const nm::Vec3f orig = corners[j];
            native::math_rotate_offset_xz_native(&center, orig, angle, corners[j]);
            u32 dst = (u32)(cur_out + j * 6);
            *P<s16>(dst) = (s16)LIFT_TRUNC_W_S(corners[j].x);
            nm::view::Vec3fView(dst).s1() = (s16)LIFT_TRUNC_W_S(corners[j].y);
            nm::view::Vec3fView(dst).s2() = (s16)LIFT_TRUNC_W_S(corners[j].z);
        }
        v_a = native::math_short_vec_to_float_native(P<void>(cur_out));
        v_b_src = cur_out + 6;
    } else if (kind == 4) {
        // Kind 4: four points, with the third and fourth exchanged.
        write_quad_points(cur_out, base_off);
        u32 tmp_w = cfg_unaligned_load32((u32)cur_out + 0xCu);
        s16 tmp_h = *P<s16>((u32)cur_out + 0x10u);

        u32 v3_w = cfg_unaligned_load32((u32)cur_out + 0x12u);
        s16 v3_h = *P<s16>((u32)cur_out + 0x16u);
        cfg_unaligned_store32((u32)cur_out + 0xCu, v3_w);
        *P<s16>((u32)cur_out + 0x10u) = v3_h;

        cfg_unaligned_store32((u32)cur_out + 0x12u, tmp_w);
        *P<s16>((u32)cur_out + 0x16u) = tmp_h;

        v_a = native::math_short_vec_to_float_native(P<void>(cur_out));
        v_b_src = cur_out + 6;
    } else if (kind == 8) {
        // Kind 8: first quad with its normal, then the second quad's points.
        write_quad_points(cur_out, base_off);
        const nm::Vec3f a0 = native::math_short_vec_to_float_native(P<void>(cur_out));
        const nm::Vec3f b0 = native::math_short_vec_to_float_native(P<void>(cur_out + 6));
        const nm::Vec3f c0 = native::math_short_vec_to_float_native(P<void>(cur_out + 0xC));
        write_triangle_normal(a0, b0, c0, (u32)(cur_out + 0x18));

        cur_out += 0x30;
        write_quad_points(cur_out, base_off + 0x30);
        v_a = native::math_short_vec_to_float_native(P<void>(cur_out + 6));
        v_b_src = cur_out;
    } else {
        return;
    }

    // Normal of the (last) quad from three of its corners.
    const nm::Vec3f v_b = native::math_short_vec_to_float_native(P<void>(v_b_src));
    const nm::Vec3f v_c = native::math_short_vec_to_float_native(P<void>(cur_out + 0xC));
    write_triangle_normal(v_a, v_b, v_c, (u32)(cur_out + 0x18));
}

void cfg_build_object_wall_quads_native(s32 object, nm::WallQuad out_quads[2]) {
    out_quads[0] = {};
    out_quads[1] = {};

    s32 base_off = object * 0x8C;
    s32 kind = *P<s8>(nm::addr::object_shape_kind_entry + (u32)base_off);

    auto write_quad_points = [](nm::WallQuad& dst, s32 src_off) {
        for (s32 k = 0; k < 4; ++k) {
            u32 off = (u32)(src_off + k * 0xC);
            dst.x[k] = (s16)-LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_points + off));
            dst.y[k] = (s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_point_y + off));
            dst.z[k] = (s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_point_z + off));
        }
    };

    auto corner_vec = [](const nm::WallQuad& q, s32 k) -> nm::Vec3f {
        return {static_cast<f32>(q.x[k]), static_cast<f32>(q.y[k]), static_cast<f32>(q.z[k])};
    };

    auto compute_triangle_normal = [](const nm::Vec3f& a, const nm::Vec3f& b, const nm::Vec3f& c) -> nm::Vec3f {
        const nm::Vec3f ab = native::math_vec3_sub_native(a, b);
        const nm::Vec3f bc = native::math_vec3_sub_native(b, c);
        const nm::Vec3f n = native::math_vec3_cross_native(ab, bc);
        const f32 len = native::math_vec3_length_native(n);
        return {n.x / len, n.y / len, n.z / len};
    };

    nm::WallQuad* cur_out = &out_quads[0];
    nm::Vec3f v_a{};
    nm::Vec3f v_b{};

    if (kind == 2) {
        nm::Vec3f pts[2]{};
        for (s32 i = 0; i < 2; ++i) {
            u32 off = (u32)(base_off + i * 0xC);
            pts[i].x = (f32)-(s32)(s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_points + off));
            pts[i].y = (f32)(s32)(s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_point_y + off));
            pts[i].z = (f32)(s32)(s16)LIFT_TRUNC_W_S(*P<f32>(nm::addr::object_shape_point_z + off));
        }
        f64 half = nm::f64_0p5_37();
        nm::Vec3f center{};
        center.x = (f32)((f64)(pts[0].x + pts[1].x) * half);
        center.z = (f32)((f64)(pts[0].z + pts[1].z) * half);

        s32 angle = native::math_angle_to_native(pts[0], pts[1]);
        f32 dist = native::math_distance_xz_native(pts[0], pts[1]);

        f32 y0 = pts[0].y;
        f32 y1 = pts[1].y;
        f32 half_d = (f32)((f64)dist * half);
        f32 neg_half_d = -half_d;

        nm::Vec3f corners[4] = {
            {-15.0f, y0, half_d},
            {15.0f, y0, half_d},
            {15.0f, y1, neg_half_d},
            {-15.0f, y1, neg_half_d},
        };

        for (s32 j = 0; j < 4; ++j) {
            const nm::Vec3f orig = corners[j];
            native::math_rotate_offset_xz_native(&center, orig, angle, corners[j]);
            cur_out->x[j] = (s16)LIFT_TRUNC_W_S(corners[j].x);
            cur_out->y[j] = (s16)LIFT_TRUNC_W_S(corners[j].y);
            cur_out->z[j] = (s16)LIFT_TRUNC_W_S(corners[j].z);
        }
        v_a = corner_vec(*cur_out, 0);
        v_b = corner_vec(*cur_out, 1);
    } else if (kind == 4) {
        write_quad_points(*cur_out, base_off);
        const s16 tmp_x = cur_out->x[2];
        const s16 tmp_y = cur_out->y[2];
        const s16 tmp_z = cur_out->z[2];
        cur_out->x[2] = cur_out->x[3];
        cur_out->y[2] = cur_out->y[3];
        cur_out->z[2] = cur_out->z[3];
        cur_out->x[3] = tmp_x;
        cur_out->y[3] = tmp_y;
        cur_out->z[3] = tmp_z;

        v_a = corner_vec(*cur_out, 0);
        v_b = corner_vec(*cur_out, 1);
    } else if (kind == 8) {
        write_quad_points(*cur_out, base_off);
        const nm::Vec3f a0 = corner_vec(*cur_out, 0);
        const nm::Vec3f b0 = corner_vec(*cur_out, 1);
        const nm::Vec3f c0 = corner_vec(*cur_out, 2);
        cur_out->normal = compute_triangle_normal(a0, b0, c0);

        cur_out = &out_quads[1];
        write_quad_points(*cur_out, base_off + 0x30);
        v_a = corner_vec(*cur_out, 1);
        v_b = corner_vec(*cur_out, 0);
    } else {
        return;
    }

    const nm::Vec3f v_c = corner_vec(*cur_out, 2);
    cur_out->normal = compute_triangle_normal(v_a, v_b, v_c);
}

static void cfg_player_setup_box_spans_native(u32 def, s32& x0, s32& x1, s32& y0, s32& y1, s32 big) {
    s32 half_w = (big != 0) ? 0x12 : 0x10;
    s32 half_h = (big != 0) ? 0x0C : 0x0B;
    f64 sx = nm::f64_0p5625();
    f64 sy = nm::f64_0p6000000000000001();
    s32 dx = nm::view::S8PairView(def).first();
    s32 dy = nm::view::S8PairView(def).second();
    x0 = LIFT_TRUNC_W_D((f64)(dx - half_w) * sx);
    x1 = LIFT_TRUNC_W_D((f64)(dx + half_w) * sx);
    y0 = LIFT_TRUNC_W_D((f64)(dy - half_h) * sy);
    y1 = LIFT_TRUNC_W_D((f64)(dy + half_h) * sy);
}

// func_8012AAF8 (draw_player_setup_row)
// Draw a row of the player setup page: its frame (dimmed, unlit or pulsing), then either a
// single wide caption or 3-7 slot boxes showing who controls each slot, as textured quads
// whose vertices are taken from the shared menu vertex buffer.
void cfg_draw_player_setup_row(P<P<void>> display_list, P<void> row) {
    s32 span_x0 = 0;
    s32 span_x1 = 0;
    s32 span_y0 = 0;
    s32 span_y1 = 0;

    // Combine mode and the row's colour state.
    u32 gfx0 = *P<u32>(display_list.a);
    u32 dl = gfx0;
    u8 label_index = nm::view::MenuRowView(row).label_index();
    nm::view::GfxView(gfx0)[0].w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(gfx0)[0].w1() = 0x112CFE7F;

    u16 flags = nm::view::MenuRowView(row).flags();
    s32 total_verts = 0;
    dl = gfx0 + 8u;

    if ((flags & 8u) != 0) {
        dl = gfx0 + 0x10u;
        native::ui_write_grey_prim_colour((s32)(gfx0 + 8u), 0x80, (s32)(nm::view::MenuRowView(row).alpha() >> 1));
    } else if (nm::view::MenuRowView(row).unlit() != 0) {
        dl = gfx0 + 0x10u;
        nm::view::GfxView(gfx0)[1].w0() = (s32)0xFA000000u;
        nm::view::GfxView(gfx0)[1].w1() = (s32)nm::view::MenuRowView(row).alpha();
    } else {
        *P<u32>(display_list.a) = dl;
        native::maf_draw_pulsing_row_frame(display_list, (s32)row, P<void>(nm::player_setup_row_frame_rect()));
        dl = *P<u32>(display_list.a);
        emit_gfx(dl, 0xFA000000u, (u32)nm::view::MenuRowView(row).alpha() | 0x6FFF00u);
    }

    // Layout for this option; values of 5 and above mean a single caption.
    s32 layout_id = *P<u8>(nm::addr::player_option_row_layout + (u32)((s32)label_index * 6));
    u32 layout_addr = nm::addr::player_setup_row_layouts + (u32)(layout_id * 7);
    s32 vtx_start = nm::menu_vertex_cursor();

    if (*P<s8>(layout_addr) >= 5) {
        if (nm::view::MenuRowView(row).unlit() != 0) {
            span_x0 = -0x17;
            span_x1 = 0x17;
            span_y0 = -6;
            span_y1 = 6;
        } else {
            span_x0 = -0x1B;
            span_x1 = 0x1B;
            span_y0 = -7;
            span_y1 = 7;
        }
        s32 vcur = nm::menu_vertex_cursor();
        nm::menu_vertex_cursor() = vcur + 0x10;
        native::awa_fill_quad_vertices(vcur, span_x0, span_y0, span_x1, static_cast<u16>(span_y1), 0x4B, 0, 0x7D, 0x10);
        u16 pic = nm::player_setup_row_picture();
        nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
        if (native::gta_load_menu_picture_block_dl(dl, (s32)pic) != 0) {
            s32 phys = native::os_virtual_to_physical(vtx_start);
            emit_gfx(dl, 0x01004008u, (u32)phys);
            emit_gfx(dl, 0x07000206u, 0x604u);
        }
    } else {
        // Otherwise 3 to 7 boxes; negative entries select the top texture row.
        s32 box_count = 7;
        u32 places_addr = nm::addr::player_setup_box_places_7;
        if (nm::view::PlayerSetupLayoutView(layout_addr).slot_0() < -3) {
            box_count = 3;
            places_addr = nm::addr::player_setup_box_places_3;
        } else if (nm::view::PlayerSetupLayoutView(layout_addr).slot_1() < -3) {
            box_count = 4;
            places_addr = nm::addr::player_setup_box_places_4;
        } else if (nm::view::PlayerSetupLayoutView(layout_addr).slot_2() < -3) {
            box_count = 5;
            places_addr = nm::addr::player_setup_box_places_5;
        } else if (nm::view::PlayerSetupLayoutView(layout_addr).slot_3() < -3) {
            box_count = 6;
            places_addr = nm::addr::player_setup_box_places_6;
        }

        for (s32 i = 0; i < box_count; ++i) {
            s32 big = (nm::view::MenuRowView(row).unlit() != 0) ? 0 : 1;
            cfg_player_setup_box_spans_native(places_addr + (u32)(i * 2), span_x0, span_x1, span_y0, span_y1, big);
            s32 entry = *P<s8>(layout_addr + (u32)i);
            s32 u0, v0, u1, v1;
            if (entry < 0) {
                u0 = (~entry) * 0x19;
                v0 = 0;
                u1 = u0 + 0x19;
                v1 = 0x10;
            } else {
                u0 = entry * 0x19;
                v0 = 0x10;
                u1 = u0 + 0x19;
                v1 = 0x20;
            }
            s32 vcur = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vcur + 0x10;
            total_verts += 4;
            native::awa_fill_quad_vertices(vcur, span_x0, span_y0, span_x1, static_cast<u16>(span_y1), u0, v0, static_cast<s32>(u1), v1);
            nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
        }

        if (native::gta_load_menu_picture_block_dl(dl, (s32)nm::player_setup_row_picture()) != 0) {
            emit_gfx(dl, (u32)(((total_verts & 0xFF) << 12) | ((total_verts & 0x7F) * 2) | 0x01000000),
                     (u32)native::os_virtual_to_physical(vtx_start));
            for (s32 j = 0; j < box_count; ++j) {
                s32 base_v = j * 8;
                s32 v0 = (base_v & 0xFF) << 16;
                s32 v1 = (base_v + 2) & 0xFF;
                s32 v2 = (base_v + 4) & 0xFF;
                s32 v3 = (base_v + 6) & 0xFF;
                emit_gfx(dl, (u32)(v0 | (v1 << 8) | v3 | 0x07000000), (u32)(v0 | (v3 << 8) | v2));
            }
        }
    }

    // Finish with a pipe sync and hand back the cursor.
    emit_gfx(dl, 0xE7000000u, 0u);
    *P<u32>(display_list.a) = dl;
}

// func_800E9174 (wrestler_state_86_move_receiver)
// Wrestler state 86: the one receiving a grapple move. Updates which area he ends in for
// rope-side moves and keeps the pair clear of walls; when the attacker's tie-up bit is set
// he switches to the paired move states, otherwise he plays out the animation, gets his
// down time and the move's aftermath.
void cfg_wrestler_state_86_move_receiver(P<void> step) {
    P<void> target = nm::view::StepContextView(step).target_record();
    s32 target_grab = nm::view::WrestlerView(target).grab_flags();

    // Collision while carried; rope-side moves also set the area he will end up in.
    if ((target_grab & 0x100) == 0) {
        if ((target_grab & 0x600) != 0) {
            P<void> me = nm::view::StepContextView(step).his_record();
            u32 end_level = nm::view::WrestlerView(me).end_level();
            if (end_level == 1u) {
                nm::view::WrestlerView(me).area_bits() = (u16)(nm::view::WrestlerView(me).area_bits() & 0xF800u);
                P<void> me2 = nm::view::StepContextView(step).his_record();
                nm::view::WrestlerView(me2).area_bits() = (u16)(nm::view::WrestlerView(me2).area_bits() | 1u);
                me = nm::view::StepContextView(step).his_record();
                end_level = nm::view::WrestlerView(me).end_level();
            }
            if (end_level == 3u) {
                nm::view::WrestlerView(me).area_bits() = (u16)(nm::view::WrestlerView(me).area_bits() & 0xF800u);
                P<void> me2 = nm::view::StepContextView(step).his_record();
                nm::view::WrestlerView(me2).area_bits() = (u16)(nm::view::WrestlerView(me2).area_bits() | 2u);
            }
            me = nm::view::StepContextView(step).his_record();
            if (nm::view::WrestlerView(me).end_level() == 2u) {
                nm::view::WrestlerView(me).area_bits() = (u16)(nm::view::WrestlerView(me).area_bits() & 0xF800u);
                P<void> me2 = nm::view::StepContextView(step).his_record();
                nm::view::WrestlerView(me2).area_bits() = (u16)(nm::view::WrestlerView(me2).area_bits() | 4u);
            }

            P<void> t2 = nm::view::StepContextView(step).target_record();
            s32 wall_mask = ((static_cast<u16>(nm::view::WrestlerView(t2).corner()) & 1u) != 0) ? 0xC00 : 0x300;
            me = nm::view::StepContextView(step).his_record();
            if (nm::view::WrestlerView(me).anim_frame() < (s32)nm::view::WrestlerView(me).impact_frame()) {
                nm::view::WrestlerView(me).area_bits() = (u16)(nm::view::WrestlerView(me).area_bits() & 0xF800u);
                P<void> me2 = nm::view::StepContextView(step).his_record();
                u16 saved_flags_80 = nm::view::WrestlerView(me).flags_80();
                u16 new_area = (u16)(nm::view::WrestlerView(me2).area_bits() | 1u);
                nm::view::WrestlerView(me2).area_bits() = new_area;
                native::misc_push_out_of_walls_carrying_until_frame((s32)nm::view::StepContextView(step).his_record(), (s32)nm::view::StepContextView(step).target_record(), 0, 0x40800000, wall_mask, 0xFFFFE);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).flags_80() = saved_flags_80;
            } else {
                native::misc_push_out_of_walls_carrying_until_frame((s32)nm::view::StepContextView(step).his_record(), (s32)nm::view::StepContextView(step).target_record(), 0, 0x40C00000, wall_mask, 0xFFFFE);
            }
        } else {
            native::ama_push_out_of_walls_with_partners((s32)nm::view::StepContextView(step).his_record(), (s32)target, 0, 0);
        }
    }

    // Tie-up: start the paired move (states 0x55 / 0x56) and count the hit.
    P<void> t5 = nm::view::StepContextView(step).target_record();
    s32 tie_bit0 = nm::view::WrestlerView(t5).tie_up_bits() & 1;
    if (tie_bit0 != 0) {
        s32 file = native::movex_anim((s32)nm::view::StepContextView(step).his_record(), 0);
        native::ama_start_animation((s32)nm::view::StepContextView(step).his_record(), file, 1);
        s32 grab = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags();
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() = grab;
        game::count_hit_stat_native(nm_arg<P<void>>((s32)nm::view::StepContextView(step).his_record()), nm_arg<P<void>>((s32)nm::view::StepContextView(step).target_record()), nm_arg<u32>(1));
        P<void> me_now = nm::view::StepContextView(step).his_record();
        P<void> t_now = nm::view::StepContextView(step).target_record();
        native::awa_set_pair_states((s32)me_now, 0x55, (s32)t_now, 0x56);
    } else {
        // Plain receive: finish the animation, then down time and aftermath.
        native::maf_break_backstage_object_at_impact((s32)nm::view::StepContextView(step).his_record());
        P<void> me = nm::view::StepContextView(step).his_record();
        s32 frames_left = nm::view::WrestlerView(me).anim_frames_left();
        if (frames_left <= 0) {
            s32 down_time = native::gce_compute_down_time(me, P<void>(0u), 2u, 0);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).down_timer() = (s16)down_time;
            P<void> me2 = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(me2).roll_factor() = 0;
            native::wrs_finish_animation_file((s32)nm::view::StepContextView(step).his_record());
            native::gcf_state_after_animation((s32)nm::view::StepContextView(step).his_record());
            P<void> me3 = nm::view::StepContextView(step).his_record();
            s32 bit10 = nm::view::WrestlerView(me3).flags_8c() & 0x400;
            if (bit10 == 0) {
                P<void> t9 = nm::view::StepContextView(step).target_record();
                native::gam_roll_move_aftermath((s32)t9, (s32)t9, (s32)me3, 2);
            }
            P<void> me4 = nm::view::StepContextView(step).his_record();
            s32 cleared = nm::view::WrestlerView(me4).flags_8c() & 0xFBFF;
            nm::view::WrestlerView(me4).flags_8c() = (u16)cleared;
        }
    }
}

// func_8010DEF0 (ai_unreferenced_fetch_weapon_step)
// AI step machine for fetching a weapon from ringside (not referenced by the plan table).
// Cancelled when the rules bit 0x2000 is set. Steps: 0 start; 1 head for the weapon spot
// and press the pick-up input; 2 check he now holds a weapon (or retry by chance); 3 walk
// back toward the ring with it, cancelling if the target comes close or he loses the weapon.
void cfg_ai_unreferenced_fetch_weapon_step(void) {
    s32 rules_bit13 = nm::match_rules() & 0x2000;
    if (rules_bit13 != 0) {
        native::ai_set_plan(0);
        return;
    }

    P<void> rec = nm::ai_record_now();
    s32 plan_step = nm::view::AiRecordView(rec).plan_step();
    s32 step_below_2 = (plan_step < 2) ? 1 : 0;

    // Step 1: choose a stick direction toward the weapon and press the action.
    if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit < 0x32) {
            s32 below_48 = (own_sit < 0x30) ? 1 : 0;
            if (below_48 != 0 && own_sit != 1) {
                native::ai_set_plan(0);
                return;
            }
            P<void> rec_now = nm::ai_record_now();
            s32 target_sit = nm::view::AiRecordView(rec_now).target_situation();
            s32 in_range = ((u32)(target_sit - 0x19) < 2u) ? 1 : 0;

            bool should_proceed = false;
            if (in_range == 0) {
                s32 target = nm::ref<s32>(nm::addr::ai_target_now);
                s32 targ_bit2 = nm::view::WrestlerView(target).area_bits() & 4;
                if (targ_bit2 == 0 || !((f64)nm::view::AiRecordView(rec_now).estimate_of_68() < nm::f64_200_17())) {
                    should_proceed = true;
                }
            }

            if (should_proceed) {
                bool use_side_dir = (nm::f64_560_2() < (f64)nm::ai_own_z());
                if (!use_side_dir) {
                    s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
                    s32 bit6 = nm::view::WrestlerView(wrestler).area_bits() & 0x40;
                    use_side_dir = (bit6 != 0);
                }
                if (use_side_dir) {
                    P<void> r_now = nm::ai_record_now();
                    s32 h40 = nm::view::AiRecordView(r_now).own_quadrant();
                    if (h40 >= 0) {
                        if (h40 < 2) {
                            nm::view::AiRecordView(r_now).built_buttons() = 0x100u;
                        } else if (h40 < 4) {
                            nm::view::AiRecordView(r_now).built_buttons() = 0x200u;
                        }
                    }
                } else {
                    P<void> r_now = nm::ai_record_now();
                    s16 quad = nm::view::AiRecordView(r_now).own_vector_quadrant();
                    nm::view::AiRecordView(r_now).built_buttons() = *P<u16>(nm::addr::side_stick_bits + (u32)((s32)quad * 2));
                }
                P<void> r_out = nm::ai_record_now();
                u16 built = nm::view::AiRecordView(r_out).built_buttons();
                nm::view::AiRecordView(r_out).buttons_pressed() = 0xA;
                nm::view::AiRecordView(r_out).buttons_held() = (u16)(built | 8u);
            } else {
                native::ai_set_plan(0);
            }
        } else {
            if (own_sit != 0x32) {
                native::ai_set_plan(0);
                return;
            }
            nm::view::AiRecordView(rec).plan_step() = 2;
        }
        return;
    }

    // Step 0 just advances; anything else below 2 cancels.
    if (step_below_2 != 0) {
        if (plan_step == 0) {
            nm::view::AiRecordView(rec).plan_step() = 1;
        } else {
            native::ai_set_plan(0);
        }
        return;
    }

    // Step 2: holding a weapon -> step 3, otherwise retry with a per-wrestler chance.
    if (plan_step == 2) {
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 1) {
            if (own_sit != 0x32) {
                native::ai_set_plan(0);
            }
        } else {
            s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(wrestler).held_flags() & 1u) != 0) {
                s32 next_step = nm::view::AiRecordView(rec).plan_step() + 1;
                nm::view::AiRecordView(rec).step_counter() = 0;
                nm::view::AiRecordView(rec).plan_step() = next_step;
            } else {
                s32 match_info = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
                s32 chance_off = (s32)nm::view::MatchInfoView(match_info).weapon_plan_chance() * 2;
                s16 chance = *P<s16>(nm::addr::ai_fetch_weapon_chances + (u32)chance_off);
                if (native::core_chance_in_1000((s32)chance) != 0) {
                    P<void> rec_now = nm::ai_record_now();
                    nm::view::AiRecordView(rec_now).plan_step() = 1;
                } else {
                    native::ai_set_plan(0);
                }
            }
        }
        return;
    }

    if (plan_step != 3) {
        native::ai_set_plan(0);
        return;
    }

    // Step 3: every 32 frames re-aim the stick away from his current side, i.e. back to the ring.
    s32 next_cnt = nm::view::AiRecordView(rec).step_counter() - 1;
    nm::view::AiRecordView(rec).step_counter() = next_cnt;
    if (next_cnt <= 0) {
        s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
        f32 wx = nm::view::WrestlerView(wrestler).x();
        f32 wz = nm::view::WrestlerView(wrestler).z();
        s32 vec_ang = native::math_angle_of_vector(wx, wz);
        s32 opp_dir = native::sh_opposite_direction_index(vec_ang);
        P<void> rec_now = nm::ai_record_now();
        nm::view::AiRecordView(rec_now).built_buttons() = *P<u16>(nm::addr::direction_stick_bits + (u32)(opp_dir * 2));
        nm::view::AiRecordView(rec_now).step_counter() = 0x20;
    }

    P<void> rec_now = nm::ai_record_now();
    if (nm::view::AiRecordView(rec_now).own_situation() != 1) {
        native::ai_set_plan(0);
        return;
    }

    u16 built = nm::view::AiRecordView(rec_now).built_buttons();
    s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
    nm::view::AiRecordView(rec_now).buttons_pressed() = 2;
    nm::view::AiRecordView(rec_now).buttons_held() = built;

    // Reasons to cancel: weapon lost, or the target is on him.
    s32 held_bit0 = nm::view::WrestlerView(wrestler).held_flags() & 1;
    bool cancel_plan = (held_bit0 == 0);

    if (!cancel_plan) {
        s32 area_bit2 = nm::view::WrestlerView(wrestler).area_bits() & 4;
        if (area_bit2 != 0) {
            s32 target = nm::ref<s32>(nm::addr::ai_target_now);
            s16 slot = nm::view::WrestlerView(wrestler).slot();
            s32 target_slot = nm::view::WrestlerView(target).target_slot();
            if (target_slot == (s32)slot) {
                s32 target_sit = nm::view::AiRecordView(rec_now).target_situation();
                s32 sit_in_range = ((u32)(target_sit - 0x19) < 2u) ? 1 : 0;
                if (sit_in_range != 0) {
                    cancel_plan = true;
                } else {
                    f32 est = nm::view::AiRecordView(rec_now).estimate_of_68();
                    if ((f64)est < nm::f64_170_37()) {
                        if (nm::view::WrestlerView(target).state() == 0x20) {
                            cancel_plan = true;
                        } else {
                            s32 place_mask = nm::view::AiRecordView(rec_now).place_bits() & 0x101;
                            if (place_mask != 0) {
                                s32 is_8 = (target_sit == 8) ? 1 : 0;
                                if (((target_sit == 0xB) || is_8) != 0) {
                                    cancel_plan = true;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (cancel_plan) {
        native::ai_set_plan(0);
    }
}

u16 movex_slot_run(s32 slot);

// func_80130364 (pick_movement_file)
// Choose a movement animation file for the acting wrestler by movement kind (0-7): walking
// and standing kinds are delegated; the others pick between a hurt-limb variant, the apron
// variant, a weapon-carry variant, an ability-specific file or the style table entry.
// Unknown kinds return 0.
s32 cfg_pick_movement_file(P<void> step, s32 kind, s32 heading) {
    s32 his_rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 style = native::hfs_movement_style(his_rec, kind);

    if ((u32)kind >= 8u) {
        return 0;
    }

    // Kind 0 walk, 1/7 stand, 2/3 moves with a limping variant, 4/5/6 run start, run and stop.
    switch (kind) {
    case 0:
        return native::gea_pick_walk_file(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), heading);
    case 1:
    case 7:
        return native::agm_pick_stand_file(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), kind);
    case 2: {
        s32 rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        f32 hp = nm_arg<f32>(native::wh_body_part_health(rec, (s32)nm::view::WrestlerView(rec).hurt_part()));
        if (!((f64)hp < nm::f64_15_4())) {
            return (s32)*P<s16>(nm::addr::rom_msg_pak_damaged + (u32)(style * 2));
        }
        s32 rec_now = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        return (s32)nm::view::WrestlerView(rec_now).hurt_part() + 0x2E59;
    }
    case 3: {
        s32 rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        f32 hp = nm_arg<f32>(native::wh_body_part_health(rec, (s32)nm::view::WrestlerView(rec).hurt_part()));
        if (!((f64)hp < nm::f64_15_5())) {
            return (s32)*P<s16>(nm::addr::movement_kind_3_style_files + (u32)(style * 2));
        }
        s32 rec_now = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        return (s32)nm::view::WrestlerView(rec_now).hurt_part() + 0x2E60;
    }
    case 4: {
        s32 rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(rec).area_bits() & 2u) != 0) {
            s32 bit2 = nm::view::WrestlerView(rec).flags_8a() & 4;
            return bit2 != 0 ? 0x2E3D : 0x2E3E;
        }
        s32 held = nm::view::WrestlerView(rec).held_flags() & 1;
        if (held != 0) {
            s32 wk3 = native::pmc_held_weapon_kind(P<void>((u32)rec)) * 3;
            return wk3 + 0x30BE;
        }
        s32 mi = static_cast<s32>(P<void>(nm::view::WrestlerView(rec).match_info()).a);
        s32 ab9 = nm::view::MatchInfoView(mi).ability_bits() & 0x200;
        return ab9 != 0 ? 0x2E3C : 0x2E3B;
    }
    case 5: {
        s32 rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(rec).area_bits() & 2u) != 0) {
            s32 bit2 = nm::view::WrestlerView(rec).flags_8a() & 4;
            return bit2 != 0 ? 0x2E43 : 0x2E44;
        }
        s32 held = nm::view::WrestlerView(rec).held_flags() & 1;
        if (held != 0) {
            s32 wk3 = native::pmc_held_weapon_kind(P<void>((u32)rec)) * 3;
            return wk3 + 0x30BF;
        }
        s32 mi = static_cast<s32>(P<void>(nm::view::WrestlerView(rec).match_info()).a);
        if ((nm::view::MatchInfoView(mi).ability_bits() & 0x200) != 0 && (nm::view::WrestlerView(rec).run_flags() & 0x20u) != 0) {
            return 0x2E3F;
        }
        const s32 slot = static_cast<s32>(nm::view::WrestlerView(rec).slot());
        if (const u16 custom_run = native::movex_slot_run(slot)) {
            return static_cast<s32>(custom_run);
        }
        return (s32)*P<s16>(nm::addr::rom_msg_repair_failed + (u32)(style * 2));
    }
    case 6: {
        s32 rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(rec).area_bits() & 2u) != 0) {
            s32 bit2 = nm::view::WrestlerView(rec).flags_8a() & 4;
            return bit2 == 0 ? 0x2E49 : 0x2E48;
        }
        s32 held = nm::view::WrestlerView(rec).held_flags() & 1;
        if (held != 0) {
            s32 wk3 = native::pmc_held_weapon_kind(P<void>((u32)rec)) * 3;
            return wk3 + 0x30C0;
        }
        s32 mi = static_cast<s32>(P<void>(nm::view::WrestlerView(rec).match_info()).a);
        s32 ab = nm::view::MatchInfoView(mi).ability_bits();
        if ((ab & 0x200) != 0) {
            return 0x2E47;
        }
        return (ab & 0x400) != 0 ? 0x2E45 : 0x2E46;
    }
    default:
        return 0;
    }
}

// func_8013A690 (make_backdrop_widget)
// Build the full-screen backdrop widget: release the old picture, load the given picture and
// palette files, and emit twenty 320x12 textured strips (four vertices each) that together
// draw the 320x240 image.
void cfg_make_backdrop_widget(s32 pool, s32 index, s32 picture_file, s32 palette_file) {
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    // Reset the widget and make sure it owns 80 vertices.
    P<void> draw_obj = nm::view::WidgetView(widget).draw_object();
    nm::view::WidgetView(widget).mode() = (s8)0x80;
    nm::view::WidgetView(widget).effects() = 0;
    if (draw_obj) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }

    P<void> dl0 = nm::view::WidgetView(widget).display_list();
    nm::view::GfxView(dl0).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl0).w1() = 0;

    if (nm::view::WidgetView(widget).vertex_count() < 0x50) {
        s32 old_verts = nm::view::WidgetView(widget).vertices();
        if (old_verts != 0) {
            native::mem_heap_free(old_verts);
            nm::view::WidgetView(widget).vertices() = 0;
        }
        nm::view::WidgetView(widget).vertex_count() = 0x50;
        nm::view::WidgetView(widget).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x500));
    }

    // Identity transform, new picture, and the common render state.
    nm::view::WidgetView(widget).scale_x() = 1.0f;
    s32 scale_x_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_x()));
    nm::view::WidgetView(widget).unknown_21() = 1;
    nm::view::WidgetView(widget).x() = 0.0f;    nm::view::WidgetView(widget).y() = 0.0f;    nm::view::WidgetView(widget).angle() = 0.0f;    nm::view::WidgetView(widget).scale_y() = 1.0f;
    s32 scale_y_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_y()));

    f32 m[4][4];
    native::chs_make_widget_matrix_native(m, nm::view::WidgetView(widget).x(), nm::view::WidgetView(widget).y(), nm::view::WidgetView(widget).angle(), nm_arg<f32>(scale_x_bits), nm_arg<f32>(scale_y_bits));
    native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, (u32)(widget + 0xA4));

    s32 pic_handle = widget + 0xE4;
    native::sls_release_widget_picture(pic_handle);
    native::glc_get_widget_picture((s32)(s16)picture_file, (s32)(s16)palette_file, pic_handle, 0);

    P<void> gfx = nm::view::WidgetView(widget).display_list();
    cfg_emit_gfx(gfx, 0xE3000A01u, 0u);
    cfg_emit_gfx(gfx, 0xE3001201u, 0u);
    cfg_emit_gfx(gfx, 0xFA000000u, 1u);
    cfg_emit_gfx(gfx, 0xFC40C281u, 0xFF87F7FBu);
    cfg_emit_gfx(gfx, 0xE200001Cu, 0x00504240u);
    cfg_emit_gfx(gfx, 0xE3001001u, 0x00008000u);
    cfg_emit_gfx(gfx, 0xFD100000u, (u32)nm::view::WidgetView(widget).palette() - 0x80000000u);
    cfg_emit_gfx(gfx, 0xE8000000u, 0u);
    cfg_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
    cfg_emit_gfx(gfx, 0xE6000000u, 0u);
    cfg_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
    cfg_emit_gfx(gfx, 0xE7000000u, 0u);

    u32 vtx_addr = (u32)nm::view::WidgetView(widget).vertices();
    s32 pixels_off = 8;
    s16 strip_top = 0;
    s16 strip_bottom = 0xC;

    // One strip per iteration: four vertices, texture load for that band, two triangles.
    for (s32 strip = 0; strip < 0x14; ++strip) {
        cfg_write_vertex_rgba(vtx_addr + 0x00u, 0, strip_top, 0, 0, 0, 0xFFu, 0xFFu, 0xFFu, 0u);
        cfg_write_vertex_rgba(vtx_addr + 0x10u, 0x140, strip_top, 0, 0x2800, 0, 0xFFu, 0xFFu, 0xFFu, 0u);
        cfg_write_vertex_rgba(vtx_addr + 0x20u, 0, strip_bottom, 0, 0, 0x180, 0xFFu, 0xFFu, 0xFFu, 0u);
        cfg_write_vertex_rgba(vtx_addr + 0x30u, 0x140, strip_bottom, 0, 0x2800, 0x180, 0xFFu, 0xFFu, 0xFFu, 0u);

        s32 picture = static_cast<s32>(P<void>(nm::view::WidgetView(widget).picture()).a);
        cfg_emit_gfx(gfx, 0xFD500000u, (u32)(picture + pixels_off) - 0x80000000u);
        cfg_emit_gfx(gfx, 0xF5500000u, 0x07080200u);
        cfg_emit_gfx(gfx, 0xE6000000u, 0u);
        cfg_emit_gfx(gfx, 0xF3000000u, 0x073BF067u);
        cfg_emit_gfx(gfx, 0xE7000000u, 0u);
        cfg_emit_gfx(gfx, 0xF5402800u, 0x00080200u);
        cfg_emit_gfx(gfx, 0xF2000000u, 0x004FC02Cu);
        s32 vtx_phys = native::os_virtual_to_physical((s32)vtx_addr);
        cfg_emit_gfx(gfx, 0x01004008u, (u32)vtx_phys);
        cfg_emit_gfx(gfx, 0x06000402u, 0x00020406u);

        vtx_addr += 0x40u;
        pixels_off += 0x780;
        strip_top += 0xC;
        strip_bottom += 0xC;
    }

    cfg_emit_gfx(gfx, 0xE7000000u, 0u);
    cfg_emit_gfx(gfx, 0xE3001201u, 0x2000u);
    cfg_emit_gfx(gfx, 0xDF000000u, 0u);
}

// func_8013DCA4 (make_slanted_bar_widget)
// Build a small slanted bar widget at (x, y): an untextured parallelogram about 80 units
// wide (60 when `narrow`) made from four vertices.
void cfg_make_slanted_bar_widget(s32 pool, s32 index, s32 x, s32 y, u8 narrow) {
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    // Reset the widget and make sure it owns four vertices.
    P<void> draw_obj = nm::view::WidgetView(widget).draw_object();
    nm::view::WidgetView(widget).mode() = (s8)0x80;
    nm::view::WidgetView(widget).effects() = 0;
    if (draw_obj) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }

    P<void> dl0 = nm::view::WidgetView(widget).display_list();
    nm::view::GfxView(dl0).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl0).w1() = 0;

    s32 vc_below_4 = (nm::view::WidgetView(widget).vertex_count() < 4) ? 1 : 0;
    if (vc_below_4 != 0) {
        s32 old_verts = nm::view::WidgetView(widget).vertices();
        if (old_verts != 0) {
            native::mem_heap_free(old_verts);
            nm::view::WidgetView(widget).vertices() = 0;
        }
        nm::view::WidgetView(widget).vertex_count() = 4;
        nm::view::WidgetView(widget).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x40));
    }

    // Transform, then the four corners and the fill commands.
    nm::view::WidgetView(widget).scale_x() = 1.0f;
    s32 scale_x_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_x()));
    nm::view::WidgetView(widget).x() = (f32)x;
    nm::view::WidgetView(widget).unknown_21() = 1;
    nm::view::WidgetView(widget).y() = (f32)y;
    nm::view::WidgetView(widget).angle() = 0.0f;    nm::view::WidgetView(widget).scale_y() = 1.0f;
    s32 scale_y_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_y()));

    s32 wx_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).x()));
    s32 wy_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).y()));
    s32 ang_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).angle()));
    f32 m[4][4];
    native::chs_make_widget_matrix_native(m, nm_arg<f32>(wx_bits), nm_arg<f32>(wy_bits), nm_arg<f32>(ang_bits), nm_arg<f32>(scale_x_bits), nm_arg<f32>(scale_y_bits));

    native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, (u32)(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    u32 vtx_addr = (u32)nm::view::WidgetView(widget).vertices();
    s16 x_inner = (narrow != 0) ? (s16)0x1A : (s16)0x24;
    s16 x_outer = (narrow != 0) ? (s16)0x1E : (s16)0x28;
    cfg_write_vertex_rgba(vtx_addr + 0x00u, (s16)-x_inner, -5, 0, 0, 0, 0xFFu, 0xFFu, 0xFFu, 0u);
    cfg_write_vertex_rgba(vtx_addr + 0x10u, x_outer, -5, 0, 0, 0, 0xFFu, 0xFFu, 0xFFu, 0u);
    cfg_write_vertex_rgba(vtx_addr + 0x20u, (s16)-x_outer, 6, 0, 0, 0, 0xFFu, 0xFFu, 0xFFu, 0u);
    cfg_write_vertex_rgba(vtx_addr + 0x30u, x_inner, 6, 0, 0, 0, 0xFFu, 0xFFu, 0xFFu, 0u);

    P<void> dl = nm::view::WidgetView(widget).display_list();
    P<void> gfx = dl;
    cfg_emit_gfx(gfx, 0xE3000A01u, 0u);
    cfg_emit_gfx(gfx, 0xFCFFFFFFu, 0xFFFE793Cu);
    cfg_emit_gfx(gfx, 0xE200001Cu, 0x00504240u);
    s32 vtx_phys = native::os_virtual_to_physical(nm::view::WidgetView(widget).vertices());
    cfg_emit_gfx(gfx, 0x01008010u, (u32)vtx_phys);
    cfg_emit_gfx(gfx, 0x06000402u, 0x00020406u);
    cfg_emit_gfx(gfx, 0xE7000000u, 0u);
    cfg_emit_gfx(gfx, 0xDF000000u, 0u);

}

// func_801132F4 (draw_intro_picture_ring)
// Draw an intro layer's picture wrapped around a ring: thirty textured quads between an
// inner and outer radius (scaled by the layer), stepping 12 degrees each from the layer's
// angle, each showing one tenth of the picture's height.
void cfg_draw_intro_picture_ring(P<P<void>> list, P<void> layer) {
    P<void> gfx = *list;
    u16 file = *P<u16>(nm::view::IntroLayerView(layer).picture() + 0);
    const nm::PictureData pd = native::eng_picture_file_palette_and_pixels_native((s32)file);
    if (pd.picture != 0) {
        const s32 pixels = pd.pixels;
        cfg_emit_gfx(gfx, 0xDE000000u, 0x000F3780u);
        cfg_emit_gfx(gfx, 0xDE000000u, 0x000F3748u);
        cfg_emit_gfx(gfx, 0xDE000000u, 0x00131398u);
        cfg_emit_gfx(gfx, 0xDE000000u, 0x0012E2A8u);
        cfg_emit_gfx(gfx, 0xFB000000u, 0xFFFFFFFFu);
        cfg_emit_gfx(gfx, 0xFA000000u, 0xFFFFFFFFu);

        // First edge of the ring from the layer angle.
        f64 rad_scale = nm::f64_0p0017453277777777778_3();
        f32 sin_v = native::math_sinf((f32)((f64)nm::view::IntroLayerView(layer).angle() * rad_scale));
        f32 cos_v = native::math_cosf((f32)((f64)nm::view::IntroLayerView(layer).angle() * rad_scale));

        s32 cur_x0 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).x() + (sin_v * ((f32)nm::view::IntroLayerView(layer).scale() * 104.0f) * 0.005859375f));
        s32 cur_x1 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).x() + (sin_v * ((f32)nm::view::IntroLayerView(layer).scale() * 128.0f) * 0.005859375f));
        s32 cur_y0 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).y() + (cos_v * ((f32)nm::view::IntroLayerView(layer).scale() * 104.0f) * 0.00390625f));
        s32 cur_y1 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).y() + (cos_v * ((f32)(s32)nm::view::IntroLayerView(layer).scale() * 128.0f) * 0.00390625f));

        s32 angle_off = 0x78;
        // For each segment: next edge, the texture band for it, corner positions and two triangles.
        for (s32 quad = 0; quad < 0x1E; ++quad, angle_off += 0x78) {
            s32 prev_x0 = cur_x0;
            s32 prev_x1 = cur_x1;
            s32 prev_y0 = cur_y0;
            s32 prev_y1 = cur_y1;

            f32 sn = native::math_sinf((f32)((f64)((s32)nm::view::IntroLayerView(layer).angle() + angle_off) * rad_scale));
            f32 cn = native::math_cosf((f32)((f64)((s32)nm::view::IntroLayerView(layer).angle() + angle_off) * rad_scale));

            cur_x0 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).x() + (sn * ((f32)nm::view::IntroLayerView(layer).scale() * 104.0f) * 0.005859375f));
            cur_x1 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).x() + (sn * ((f32)nm::view::IntroLayerView(layer).scale() * 128.0f) * 0.005859375f));
            cur_y0 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).y() + (cn * ((f32)nm::view::IntroLayerView(layer).scale() * 104.0f) * 0.00390625f));
            cur_y1 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).y() + (cn * ((f32)nm::view::IntroLayerView(layer).scale() * 128.0f) * 0.00390625f));

            P<void> pic = nm::view::IntroLayerView(layer).picture();
            u16 pic_w = nm::view::IntroPicSpecView(pic).pic_id();
            u16 pic_h = nm::view::IntroPicSpecView(pic).pal_id();
            s32 strip_off = (s32)((s32)pic_w * (s32)pic_h * (quad % 10)) / 20;
            cfg_emit_gfx(gfx, 0xFD500000u, (u32)(pixels + strip_off) - 0x80000000u);
            cfg_emit_gfx(gfx, 0xF5500000u, 0x07000000u);
            cfg_emit_gfx(gfx, 0xE6000000u, 0u);

            u32 w2 = pic_w;
            u32 row_words = w2 >> 4;
            s32 dxt_num = (row_words != 0u) ? (s32)(row_words + 0x7FFu) : 0x800;
            s32 texels = (((s32)(w2 * (((u16)pic_h / 10u) & 0xFFFFu)) + 3) >> 2) - 1;
            if (texels >= 0x800) {
                texels = 0x7FF;
            }
            s32 dxt = (row_words != 0u) ? (LIFT_DIV(dxt_num, (s32)row_words) & 0xFFF) : (dxt_num & 0xFFF);
            cfg_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
            cfg_emit_gfx(gfx, 0xE7000000u, 0u);

            u32 line = (u32)((((s32)pic_w >> 1) + 7) >> 3) & 0x1FFu;
            cfg_emit_gfx(gfx, (line << 9) | 0xF5400000u, 0u);

            u32 lr_s = (u32)((((s32)pic_w - 1) * 4) & 0xFFF);
            u32 lr_t = (u32)((((((u16)pic_h / 10u) & 0xFFFFu) - 1u) * 4u) & 0xFFFu);
            cfg_emit_gfx(gfx, 0xF2000000u, (lr_s << 12) | lr_t);

            cfg_emit_gfx(gfx, 0x02180000u, ((u32)(prev_y0 << 18) >> 16) | (u32)(prev_x0 << 18));
            cfg_emit_gfx(gfx, 0x02180002u, ((u32)(prev_y1 << 18) >> 16) | (u32)(prev_x1 << 18));
            cfg_emit_gfx(gfx, 0x02180004u, ((u32)(cur_y0 << 18) >> 16) | (u32)(cur_x0 << 18));
            cfg_emit_gfx(gfx, 0x02180006u, ((u32)(cur_y1 << 18) >> 16) | (u32)(cur_x1 << 18));

            u32 st_w = (u32)pic_w << 21;
            u32 st_h = (MULTU_HI((u32)pic_h, 0xCCCCCCCDu) * 4u) & 0xFFE0u;
            cfg_emit_gfx(gfx, 0x02140000u, st_w);
            cfg_emit_gfx(gfx, 0x02140002u, 0u);
            cfg_emit_gfx(gfx, 0x02140004u, st_h | st_w);
            cfg_emit_gfx(gfx, 0x02140006u, st_h);
            cfg_emit_gfx(gfx, 0x07000206u, 0x604u);
        }

        cfg_emit_gfx(gfx, 0xDE000000u, 0x0012E360u);
    }

    *list = gfx;
}

// func_8011FD1C (draw_results_table_row)
// Draw one column entry of the match results table: the player number badge, the win/lose
// caption as a rotated text quad, the "player/CPU" kind text, the wrestler's short name and
// ten statistic cells for that column.
void cfg_draw_results_table_row(P<P<void>> display_list, P<void> row) {
    s32 span_x0 = 0;
    s32 span_x1 = 0;
    s32 span_y0 = 0;
    s32 span_y1 = 0;

    // Column, entrant and the row's style points.
    s32 col = nm::view::MenuRowView(row).label() & 3;
    u32 gfx0 = *P<u32>(display_list.a);
    u32 dl = gfx0;
    P<void> pts = nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points();
    s32 entrant = *P<s32>(nm::addr::rw_results_column_entrant + (u32)(col * 0x1C));

    // Player number picture and the small column picture, with separate dimming.
    nm::view::GfxView(gfx0).w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(gfx0).w1() = 0x112CFE7F;
    dl = gfx0 + 0x10u;
    native::ui_write_grey_prim_colour((s32)(gfx0 + 8u), 0, (s32)((u32)(nm::view::MenuRowView(row).alpha() * 0xA0) >> 8));
    native::gta_load_menu_picture_block_dl(dl, (s32)*P<u16>(nm::addr::player_number_pictures + (u32)(col * 2)));

    P<void> pts_cur = nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points();
    span_x0 = (s32)nm::view::RowStylePointView(pts_cur)[0].x();
    span_y0 = (s32)nm::view::RowStylePointView(pts_cur)[0].y();
    span_x1 = (s32)nm::view::RowStylePointView(pts_cur)[5].x();
    span_y1 = (s32)nm::view::RowStylePointView(pts_cur)[5].y();
    native::tfs_draw_quad_from_spans_dl(dl, span_x0, span_x1, span_y0, span_y1, 0, 0, 0x3F, 0x3F);

    {
        u32 g = dl;
        dl += 8u;
        native::ui_write_grey_prim_colour((s32)g, 0, (s32)((u32)(nm::view::MenuRowView(row).alpha() * 0x50) >> 8));
    }
    native::gta_load_menu_picture_block_dl(dl, col + 0x59);
    span_x0 = (s32)nm::view::RowStylePointView(pts)[8].x();
    span_y0 = (s32)nm::view::RowStylePointView(pts)[8].y();
    span_x1 = (s32)nm::view::RowStylePointView(pts)[11].x();
    span_y1 = (s32)nm::view::RowStylePointView(pts)[11].y();
    native::tfs_draw_quad_from_spans_dl(dl, span_x0, span_x1, span_y0, span_y1, 0, 0, 0x20, 0x10);
    native::awa_load_shared_palette_dl(dl);

    // Outcome caption (win or loss) drawn as a quad with swapped texture axes.
    s32 outcome = game::results_column_outcome(nm_arg<s32>(col));
    s32 outcome_tid = 0;
    if (outcome == 1) {
        u32 g = dl;
        dl += 8u;
        native::ui_write_grey_prim_colour((s32)g, 0, (nm::view::MenuRowView(row).alpha() * 0xE0) >> 8);
        outcome_tid = 0xF605;
    } else if (outcome == 2) {
        u32 g = dl;
        dl += 8u;
        native::ui_write_grey_prim_colour((s32)g, 0, (s32)(nm::view::MenuRowView(row).alpha() >> 1));
        outcome_tid = 0xF606;
    }

    if (outcome_tid != 0) {
        s32 str = native::story_card_text(outcome_tid);
        s32 styled = native::caa_draw_styled_text_dl(dl, str, (s32)(0x80000000u | 0x8000u));
        if (styled != 0) {
            u32 g = dl;
            dl += 8u;
            span_x0 = (s32)nm::view::RowStylePointView(pts)[0].x();
            span_x1 = (s32)nm::view::RowStylePointView(pts)[1].x();
            span_y0 = (s32)nm::view::RowStylePointView(pts)[1].y();
            span_y1 = (s32)nm::view::RowStylePointView(pts)[3].y();
            native::ui_write_grey_prim_colour((s32)g, 0, (s32)((u32)(nm::view::MenuRowView(row).alpha() * 0x50) >> 8));

            s32 vcur0 = nm::menu_vertex_cursor();
            emit_gfx(dl, 0x01004008u, (u32)native::os_virtual_to_physical(vcur0));

            s32 vcur = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vcur + 0x10;
            native::ovl_init_sprite_rect(vcur, span_x0, span_y0, 0, (s32)nm::view::TextTextureRecordView(styled).height() - 1);

            vcur = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vcur + 0x10;
            native::ovl_init_sprite_rect(vcur, span_x1, span_y0, 0, 0);

            vcur = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vcur + 0x10;
            native::ovl_init_sprite_rect(vcur, span_x0, span_y1, (s32)nm::view::TextTextureRecordView(styled).stride() - 1, (s32)nm::view::TextTextureRecordView(styled).height() - 1);

            vcur = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vcur + 0x10;
            native::ovl_init_sprite_rect(vcur, span_x1, span_y1, (s32)nm::view::TextTextureRecordView(styled).stride() - 1, 0);

            emit_gfx(dl, 0x07000206u, 0x604u);
        }
    }

    {
        u32 g = dl;
        dl += 8u;
        native::ui_write_grey_prim_colour((s32)g, 0, (s32)nm::view::MenuRowView(row).alpha());
    }

    // Who controlled the entrant, his short name, then the ten stat cells.
    u32 col_off = (u32)(col * 0x1C);
    s32 kind_tid = 0xF603;
    if (*P<u8>(nm::addr::rw_results_columns + col_off) != 0) {
        kind_tid = (*P<u8>(nm::addr::rw_column_cpu_ran_too + col_off) != 0) ? 0xF604 : 0xF602;
    }

    s32 pic1 = native::ui_text_id_picture(kind_tid, 0x30);
    if (pic1 != 0) {
        span_x0 = (s32)nm::view::RowStylePointView(pts)[10].x();
        span_y0 = (s32)nm::view::RowStylePointView(pts)[10].y();
        span_x1 = (s32)nm::view::RowStylePointView(pts)[11].x();
        span_y1 = (s32)nm::view::RowStylePointView(pts)[11].y();
        s32 narrow_res = native::qcs_narrow_span_to_width_native(pic1, span_x0, span_x1, 0x60);
        native::rom_draw_menu_picture_in_span_dl(dl, pic1, span_x0, span_x1, span_y0, span_y1, 4, narrow_res);
    }

    s32 short_name = native::menu_superstar_short_name((s32)*P<u16>(nm::addr::entrant_ids + (u32)(entrant * 2)), (s32)*P<u8>(nm::addr::entrant_costumes + (u32)entrant));
    s32 pic2 = native::tfs_menu_text_picture(short_name, 0x30);
    if (pic2 != 0) {
        span_x0 = (s32)nm::view::RowStylePointView(pts)[8].x();
        span_y0 = (s32)nm::view::RowStylePointView(pts)[8].y();
        span_x1 = (s32)nm::view::RowStylePointView(pts)[9].x();
        span_y1 = (s32)nm::view::RowStylePointView(pts)[9].y();
        s32 narrow_res = native::qcs_narrow_span_to_width_native(pic2, span_x0, span_x1, 0x60);
        native::rom_draw_menu_picture_in_span_dl(dl, pic2, span_x0, span_x1, span_y0, span_y1, 4, narrow_res);
    }

    *P<u32>(display_list.a) = dl;
    u32 stats_addr = nm::addr::results_table_slot_stats + (u32)(col * 0x2C);
    for (s32 i = 0; i < 0xA; ++i) {
        native::maf_draw_results_table_cell((s32)display_list.a, *P<s32>(stats_addr + (u32)(i * 4)), i, (s32)pts);
    }
}

// func_8013E7D8 (make_quad_row_widget)
// Build a widget made of `count` flat-shaded quads laid out in a centred horizontal row at
// (x, y), each width x height, with per-corner colours taken from the styled text colours.
void cfg_make_quad_row_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, s32 count) {
    u32 colors[4];
    colors[0] = (u32)nm::quad_row_texture_corners();
    colors[1] = (u32)*P<s32>(nm::addr::styled_text_color_1);
    colors[2] = (u32)*P<s32>(nm::addr::styled_text_color_2);
    colors[3] = (u32)*P<s32>(nm::addr::styled_text_color_3);

    // Reset the widget and make sure it owns four vertices per quad.
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    P<void> dl0 = nm::view::WidgetView(widget).display_list();
    P<void> draw_obj = nm::view::WidgetView(widget).draw_object();
    nm::view::WidgetView(widget).mode() = (s8)0x80;
    nm::view::WidgetView(widget).effects() = 0;
    if (draw_obj) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    nm::view::GfxView(dl0).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl0).w1() = 0;

    s32 total_verts = count * 4;
    if (nm::view::WidgetView(widget).vertex_count() < total_verts) {
        s32 old_verts = nm::view::WidgetView(widget).vertices();
        if (old_verts != 0) {
            native::mem_heap_free(old_verts);
            nm::view::WidgetView(widget).vertices() = 0;
        }
        nm::view::WidgetView(widget).vertex_count() = (s8)total_verts;
        nm::view::WidgetView(widget).vertices() = nm_arg<s32>(native::mem_heap_alloc((s32)((u32)count << 26) >> 20));
    }

    // Transform and the quads' vertices, left to right.
    nm::view::WidgetView(widget).scale_x() = 1.0f;
    s32 scale_x_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_x()));
    nm::view::WidgetView(widget).x() = (f32)x;
    nm::view::WidgetView(widget).unknown_21() = 1;
    nm::view::WidgetView(widget).y() = (f32)y;
    nm::view::WidgetView(widget).angle() = 0.0f;    nm::view::WidgetView(widget).scale_y() = 1.0f;

    f32 m[4][4];
    native::chs_make_widget_matrix_native(m, nm::view::WidgetView(widget).x(), nm::view::WidgetView(widget).y(), nm::view::WidgetView(widget).angle(), nm_arg<f32>(scale_x_bits), nm::view::WidgetView(widget).scale_y());
    native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, (u32)(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    u32 vtx_addr = (u32)nm::view::WidgetView(widget).vertices();
    f32 row_left = -(f32)(count - 1) * ((f32)width * 0.5f);
    if (count > 0) {
        s32 half_h = height >> 1;
        s32 neg_half_h = -half_h;
        s32 half_w = width >> 1;
        s32 left_off = -half_w;
        for (s32 i = 0; i < count; ++i) {
            s16 qleft = (s16)LIFT_TRUNC_W_S((f32)left_off + row_left);
            s16 qright = (s16)LIFT_TRUNC_W_S((f32)half_w + row_left);
            cfg_write_vertex_rgba(vtx_addr + 0x00u, qleft, (s16)neg_half_h, 0, 0, 0, (u8)(colors[0] >> 16), (u8)(colors[0] >> 8), (u8)colors[0], (u8)(colors[0] >> 24));
            cfg_write_vertex_rgba(vtx_addr + 0x10u, qright, (s16)neg_half_h, 0, 0, 0, (u8)(colors[1] >> 16), (u8)(colors[1] >> 8), (u8)colors[1], (u8)(colors[1] >> 24));
            cfg_write_vertex_rgba(vtx_addr + 0x20u, qleft, (s16)half_h, 0, 0, 0, (u8)(colors[2] >> 16), (u8)(colors[2] >> 8), (u8)colors[2], (u8)(colors[2] >> 24));
            cfg_write_vertex_rgba(vtx_addr + 0x30u, qright, (s16)half_h, 0, 0, 0, (u8)(colors[3] >> 16), (u8)(colors[3] >> 8), (u8)colors[3], (u8)(colors[3] >> 24));
            left_off += width;
            half_w += width;
            vtx_addr += 0x40u;
        }
    }

    // Fill commands: vertices are loaded in batches of up to 32 with two triangles per quad.
    P<void> gfx = nm::view::WidgetView(widget).display_list();
    cfg_emit_gfx(gfx, 0xE3000A01u, 0u);
    cfg_emit_gfx(gfx, 0xFCFFFFFFu, 0xFFFE793Cu);
    cfg_emit_gfx(gfx, 0xE200001Cu, 0x00504240u);

    s32 rem_verts = count * 4;
    s32 cur_vtx = nm::view::WidgetView(widget).vertices();
    while (rem_verts > 0) {
        s32 batch = (rem_verts < 0x21) ? rem_verts : 0x20;
        u32 vtx_w0 = (u32)(((batch & 0xFF) << 12) | ((batch & 0x7F) * 2) | 0x01000000);
        s32 vtx_phys = native::os_virtual_to_physical(cur_vtx);
        cfg_emit_gfx(gfx, vtx_w0, (u32)vtx_phys);

        for (s32 fv = 0; fv < batch; fv += 4) {
            u32 va = (u32)((fv * 2) & 0xFF) << 16;
            u32 vb = (u32)((fv * 2 + 2) & 0xFF);
            u32 vc = (u32)((fv * 2 + 4) & 0xFF);
            u32 vd = (u32)((fv * 2 + 6) & 0xFF);
            cfg_emit_gfx(gfx, va | (vc << 8) | vd | 0x06000000u, va | (vd << 8) | vb);
        }
        rem_verts -= 0x20;
        cur_vtx += 0x200;
    }

    cfg_emit_gfx(gfx, 0xE7000000u, 0u);
    cfg_emit_gfx(gfx, 0xDF000000u, 0u);
}

// func_80011554 (bone_mesh_bounds)
// Compute the centre (mean of all vertices) and the min/max bounds of a bone's mesh. Note the
// z bounds are compared against the y bounds, reproducing the original game's behaviour.
void cfg_bone_mesh_bounds(P<void> bone, P<void> centre, P<void> maximum, P<void> minimum) {
    s32 vertex_count = nm::view::BoneView(bone).vertex_count();
    P<void> vertices = *P<P<void>>(bone + nm::field::Bone::vertices);
    if (vertex_count == 0) {
        return;
    }

    // Accumulate sums and bounds over all vertices.
    s64 sum_x = 0;
    s64 sum_y = 0;
    s64 sum_z = 0;
    s64 min_x = (s64)nm::view::VertexView(vertices).x();
    s64 max_x = min_x;
    s64 min_y = (s64)nm::view::VertexView(vertices).y();
    s64 max_y = min_y;
    s64 min_z = (s64)nm::view::VertexView(vertices).z();
    s64 max_z = min_z;

    u32 end_addr = vertices.a + (u32)(vertex_count * 0x10);
    P<void> rec = vertices;
    s32 last_z = 0;
    do {
        s64 vx = (s64)nm::view::VertexView(rec).x();
        s64 vy = (s64)nm::view::VertexView(rec).y();
        s64 vz = (s64)nm::view::VertexView(rec).z();
        sum_x += vx;
        sum_y += vy;
        sum_z += vz;

        if (vx > max_x) {
            max_x = vx;
        }
        if (vx < min_x) {
            min_x = vx;
        }
        if (vy > max_y) {
            max_y = vy;
        }
        if (vy < min_y) {
            min_y = vy;
        }
        // Preserve original comparison of Z against Y bounds when updating Z bounds.
        if (vz > max_y) {
            max_z = vz;
        }
        if (vz < min_y) {
            min_z = vz;
        }
        last_z = (s32)vz;
        rec += 0x10;
    } while (rec.a < end_addr);

    // Convert to floats: the centre is the sum scaled by 1 / vertex count.
    f64 count_d = (f64)vertex_count;
    if (vertex_count < 0) {
        count_d += nm::f64_2_pow_32();
    }
    f32 inv_count = (f32)(nm::f64_1_3() / count_d);

    auto to_f32 = [&](s64 v) -> f32 {
        return native::brc_s64_to_float((u32)(v >> 32), (u32)v, 0);
    };

    nm::view::Vec3fView(centre).x() = native::brc_s64_to_float((s32)(sum_x >> 32), (s32)(u32)sum_x, last_z) * inv_count;    nm::view::Vec3fView(centre).y() = to_f32(sum_y) * inv_count;    nm::view::Vec3fView(centre).z() = to_f32(sum_z) * inv_count;
    nm::view::Vec3fView(maximum).x() = to_f32(max_x);    nm::view::Vec3fView(maximum).y() = to_f32(max_y);    nm::view::Vec3fView(maximum).z() = to_f32(max_z);
    nm::view::Vec3fView(minimum).x() = to_f32(min_x);    nm::view::Vec3fView(minimum).y() = to_f32(min_y);    nm::view::Vec3fView(minimum).z() = to_f32(min_z);}

// func_80025F40 (update_match_object_models)
// Per-frame update of the match object models (weapons, ladder, belts, shadows). Builds each
// active object's matrix from its shape angles (or faces it to the camera for sprite-type
// objects), transforms its collision points to world space, decides its visibility layer
// relative to the ring, then updates belt models, the wrestlers' blob shadows and the
// ladder-match prize. The slot count comes from register gp (r28).
static void cfg_make_rotation_xyz_native(f32 m[4][4], f32 angle_x, f32 angle_y, f32 angle_z) {
    const f32 d2r = nm::degrees_to_radians();
    const f32 sx = native::math_sinf(static_cast<f32>(angle_x * d2r));
    const f32 cx = native::math_cosf(static_cast<f32>(angle_x * d2r));
    const f32 sy = native::math_sinf(static_cast<f32>(angle_y * d2r));
    const f32 cy = native::math_cosf(static_cast<f32>(angle_y * d2r));
    const f32 sz = native::math_sinf(static_cast<f32>(angle_z * d2r));
    const f32 cz = native::math_cosf(static_cast<f32>(angle_z * d2r));
    const f32 cz_sy = cz * sy;
    const f32 sz_sy = sz * sy;
    m[0][0] = cz * cy;
    m[0][1] = (sz * cx) + (cz_sy * sx);
    m[0][2] = (sz * sx) - (cz_sy * cx);
    m[0][3] = 0.0f;
    m[1][0] = -sz * cy;
    m[1][1] = (cz * cx) - (sz_sy * sx);
    m[1][2] = (cz * sx) + (sz_sy * cx);
    m[1][3] = 0.0f;
    m[2][0] = sy;
    m[2][1] = -cy * sx;
    m[2][2] = cy * cx;
    m[2][3] = 0.0f;
    m[3][0] = 0.0f;
    m[3][1] = 0.0f;
    m[3][2] = 0.0f;
    m[3][3] = 1.0f;
}

void cfg_update_match_object_models(void) {
    u32 slot_limit = static_cast<u32>(nm_slot_count());
    if (nm::front_end_actor_mode() == 5 && native::scene_ext_state().fe_model_slots > static_cast<s32>(slot_limit)) {
        slot_limit = static_cast<u32>(native::scene_ext_state().fe_model_slots);
    }
    nm::Vec3f eye = native::cam_read_eye_native();
    f64 angle_scale = nm::f64_0p087890625();

    // Objects 0-6: orientation, position, collision points and visibility.
    for (u32 i = 0; i < 7u; ++i) {
        u32 shape_off = i * 0x8Cu;
        u32 shape = nm::addr::object_shapes + shape_off;
        s8 kind = nm::view::ObjectShapeView(shape).kind();
        if (kind == -1) {
            continue;
        }
        u32 bone = nm::addr::match_object_bones + i * 0xDCu;
        u32 mat = bone + 0x1Cu;
        if (kind < 0x1F) {
            f32 a1 = (f32)((f64)nm::view::ObjectShapeView(shape).angle_1() * angle_scale);
            f32 a2 = (f32)((f64)nm::view::ObjectShapeView(shape).angle_2() * angle_scale);
            f32 a3 = (f32)((f64)nm::view::ObjectShapeView(shape).angle_3() * angle_scale);
            f32 rot_xyz[4][4];
            cfg_make_rotation_xyz_native(rot_xyz, a1, a2, a3);
            f32 turn_y = (f32)((f64)*P<s32>(nm::addr::object_shape_turn_y + shape_off) * angle_scale);
            f32 rot_y[4][4];
            native::awa_make_rotation_y_native(rot_y, turn_y);
            native::math_mtx_write_f(mat, rot_y);
            native::math_mtx_mul_f_to_rdram(rot_xyz, mat, mat);
        } else {
            native::caa_step_object_texture_animation((s32)(s16)i);
            f32 dx = nm::view::ObjectShapeView(shape).x() - eye.x;
            f32 dy = nm::view::ObjectShapeView(shape).y() - eye.y;
            f32 dz = nm::view::ObjectShapeView(shape).z() - eye.z;
            native::rom_gu_align_f((s32)mat, 0.0f, dx, dy, dz);
        }

        native::math_mtx_set_translation((s32)mat, *P<s32>(shape + nm::field::ObjectShape::x), *P<s32>(shape + nm::field::ObjectShape::y), *P<s32>(shape + nm::field::ObjectShape::z));
        if (i == 6u && nm::ref<u8>(nm::addr::ladder_legs_swinging) != 0) {
            native::awa_step_ladder_legs();
        }
        native::gameplay_scene_world_matrices((s32)bone);

        if (nm::view::ObjectShapeView(shape).kind() != -1 && nm::view::ObjectShapeView(shape).kind_entry() != 0) {
            u32 j = 0;
            do {
                u32 dst = nm::addr::object_shape_points + shape_off + j * 0xCu;
                s32 kind_off = (s32)nm::view::ObjectShapeView(shape).kind() * 8;
                f32 px = (f32)*P<s8>(nm::addr::match_object_points_x + (u32)kind_off + j);
                f32 py = (f32)*P<s8>(nm::addr::match_object_points_y + (u32)kind_off + j);
                f32 pz = (f32)*P<s8>(nm::addr::match_object_points_z + (u32)kind_off + j);
                native::math_mtx_transform_point((s32)(bone + 0x5Cu), px, py, pz, (s32)dst, (s32)(dst + 4u), (s32)(dst + 8u));
                j += 1u;
            } while (j < (u32)(s32)nm::view::ObjectShapeView(shape).kind_entry());
        }

        u32 world_pos = nm::addr::object_shape_world_x + shape_off;
        native::math_mtx_transform_point((s32)(bone + 0x5Cu), 0.0f, 0.0f, 0.0f, (s32)world_pos, (s32)(world_pos + 4u), (s32)(world_pos + 8u));

        // Held objects follow the holder's hand; free ones are layered in front of or behind the ring.
        s8 holder = nm::view::ObjectShapeView(shape).holder();
        if (holder >= 0) {
            nm::view::BoneView(bone).hidden() = *P<u8>(nm::addr::model_slot_hand_bone_hidden + (u32)((s32)holder * 0x1810));
        } else {
            f32 wx = nm::view::Vec3fView(world_pos).x();
            f32 wy = nm::view::Vec3fView(world_pos).y();
            f32 wz = nm::view::Vec3fView(world_pos).z();
            eye.x = wx;
            eye.y = wy;
            eye.z = wz;
            s32 vis;
            if (nm::camera_area() >= 0xA ||
                (nm::f64_90_4() <= (f64)wy &&
                 native::math_fabsf(wx) < 230.0f &&
                 native::math_fabsf(eye.z) < 230.0f)) {
                vis = 4;
            } else {
                s32 side = ((f64)(eye.x + eye.z) < 0.0) ? 2 : 0;
                if ((f64)(eye.x - eye.z) < 0.0) {
                    side |= 1;
                }
                if (nm::f64_90_5() <= (f64)eye.y &&
                    ((native::phys_inside_area_bounds(eye.x, eye.z) << 16) != 0)) {
                    vis = (native::cam_ring_side_faces_camera((s32)(s16)side) == 0) ? 1 : 2;
                } else {
                    vis = nm_arg<s32>(native::cam_ring_side_faces_camera((s32)(s16)side));
                }
            }
            nm::view::BoneView(bone).hidden() = (u8)vis;
        }

        if (i == 6u) {
            u8 hidden = nm::view::BoneView(bone).hidden();
            nm::view::BoneView(bone).flag_f4() = hidden;
            nm::view::BoneView(bone).flag_1d0() = hidden;
        }
    }

    // Belts worn by wrestlers follow the wearer's bone visibility.
    u32 k = 0;
    do {
        s8 wearer = *P<s8>(nm::addr::slot_belt_wearer + k * 2u);
        u32 belt = nm::addr::belt_models + k * 0xDCu;
        if (wearer != -1) {
            s8 wbone = *P<s8>(nm::addr::slot_belt_wearer_bone + k * 2u);
            nm::view::BoneView(belt).hidden() = *P<u8>(nm::addr::model_slot_bone_hidden + (u32)((s32)wbone * 0xDC + (s32)wearer * 0x1810));
            native::gameplay_scene_world_matrices((s32)belt);
        }
        k += 1u;
    } while (k < slot_limit);

    eye = native::cam_read_eye_native();

    // Blob shadows: shown except during one specific animation, aligned to the camera at the
    // wrestler's placement, alternating between two textures.
    u32 s = 0;
    do {
        s32 slot = (s32)(s16)s;
        s32 state = (native::wh_slot_animation_file(slot) == 0x4406) ? 0 : -1;
        native::wrs_set_model_shadow_state(slot, state);
        if (*P<s8>(nm::addr::model_shadow_states + s * 2u) != -1) {
            u32 shadow = nm::addr::model_shadow_objects + s * 0xDCu;
            nm::view::BoneView(shadow).hidden() = *P<u8>(nm::addr::model_slot_draw_flags + s * 0x1810u);
            u32 qlist = nm::addr::model_shadow_quad_lists + (u32)((*P<u8>(nm::addr::model_shadow_frame_counters + s * 2u) << 8) & 0x200);
            native::eng_set_bone_mesh_direct((s32)shadow, (s32)nm::addr::match_object_quad_vertices, (s32)qlist, 4);

            u32 place = nm::addr::wrestler_place_x + s * 0xB24u;
            f32 nx = -nm::view::PlacementView(place).x();
            f32 py = nm::view::PlacementView(place).y();
            f32 pz = nm::view::PlacementView(place).z();
            native::rom_gu_align_f((s32)(shadow + 0x1Cu), 0.0f, nx - eye.x, py - eye.y, pz - eye.z);
            f32 nx2 = -nm::view::PlacementView(place).x();
            native::math_mtx_set_translation((s32)(shadow + 0x1Cu), __builtin_bit_cast(s32, nx2), nm::view::PlacementView(place).y_i(), nm::view::PlacementView(place).z_i());
            native::gameplay_scene_world_matrices((s32)shadow);
            *P<s8>(nm::addr::model_shadow_frame_counters + s * 2u) = (s8)(*P<u8>(nm::addr::model_shadow_frame_counters + s * 2u) + 1);
        }
        s += 1u;
    } while (s < slot_limit);

    // Ladder match: show and scale the hanging prize piece only while the arena is shown.
    if ((nm::match_flags() & 0x100000) != 0) {
        if ((native::util_arena_shown() << 16) != 0) {
            native::math_mtx_scale((s32)nm::addr::ladder_match_piece_matrix, 0x3FA00000, 0x3F800000, 0x3FA00000);
            native::math_mtx_set_translation((s32)nm::addr::ladder_match_piece_matrix, nm::object_shape_3_x(), 0x42B40000, nm::object_shape_3_z());
            P<s32> draw_obj = nm::ref<P<s32>>(nm::addr::ringside_single_draw_object);
            *draw_obj &= ~0x80;
        } else {
            P<s32> draw_obj = nm::ref<P<s32>>(nm::addr::ringside_single_draw_object);
            *draw_obj |= 0x80;
        }
        native::gameplay_scene_world_matrices((s32)nm::addr::ringside_single_bone);
    }
}

// func_80023E9C (load_match_object_models)
// Load every model pool used by match objects (weapons and props, belts, venue-specific
// sets), the animated object textures, and create the bones for the objects, belts and
// shadows, all initially hidden. Holding START on controller 1 in venue mode 1 selects the
// alternative meshes. The slot count comes from register gp (r28).
void cfg_load_match_object_models(void) {
    u32 slot_limit = static_cast<u32>(nm_slot_count());

    // Model pools; the first twelve have alternative meshes.
    auto load_pool = [&](u32 pool_addr, u32 parts, u32 meshes, u32 pics, s32 count) {
        *P<s32>(pool_addr) = nm_arg<s32>(native::gcf_load_model_parts((s32)parts, (s32)meshes, (s32)pics, count));
    };

    bool use_alt = ((nm::controller_1_held() & 0x1000u) != 0) && (nm::venue_mode() == 1u);
    load_pool(nm::addr::object_model_pools, nm::addr::object_model_parts, use_alt ? nm::addr::object_model_meshes_0_alt : nm::addr::object_model_meshes_0, nm::addr::object_model_pictures_0, 2);
    load_pool(nm::addr::object_model_pool_1, nm::addr::object_model_parts_1, use_alt ? nm::addr::object_model_meshes_1_alt : nm::addr::object_model_meshes_1, nm::addr::object_model_pictures_1, 2);
    load_pool(nm::addr::object_model_pool_2, nm::addr::object_model_parts_2, use_alt ? nm::addr::object_model_meshes_2_alt : nm::addr::object_model_meshes_2, nm::addr::object_model_pictures_2, 1);
    load_pool(nm::addr::object_model_pool_3, nm::addr::object_model_parts_3, use_alt ? nm::addr::object_model_meshes_3_alt : nm::addr::object_model_meshes_3, nm::addr::object_model_pictures_3, 2);
    load_pool(nm::addr::object_model_pool_4, nm::addr::object_model_parts_4, use_alt ? nm::addr::object_model_meshes_4_alt : nm::addr::object_model_meshes_4, nm::addr::object_model_pictures_4, 1);
    load_pool(nm::addr::object_model_pool_5, nm::addr::object_model_parts_5, use_alt ? nm::addr::object_model_meshes_5_alt : nm::addr::object_model_meshes_5, nm::addr::object_model_pictures_5, 1);
    load_pool(nm::addr::object_model_pool_6, nm::addr::object_model_parts_6, use_alt ? nm::addr::object_model_meshes_6_alt : nm::addr::object_model_meshes_6, nm::addr::object_model_pictures_6, 1);
    load_pool(nm::addr::object_model_pool_7, nm::addr::object_model_parts_7, use_alt ? nm::addr::object_model_meshes_7_alt : nm::addr::object_model_meshes_7, nm::addr::object_model_pictures_7, 1);
    load_pool(nm::addr::object_model_pool_8, nm::addr::object_model_parts_8, use_alt ? nm::addr::object_model_meshes_8_alt : nm::addr::object_model_meshes_8, nm::addr::object_model_pictures_8, 1);
    load_pool(nm::addr::object_model_pool_9, nm::addr::object_model_parts_9, use_alt ? nm::addr::object_model_meshes_9_alt : nm::addr::object_model_meshes_9, nm::addr::object_model_pictures_9, 1);
    load_pool(nm::addr::object_model_pools_10, nm::addr::object_model_parts_10, use_alt ? nm::addr::object_model_meshes_10_alt : nm::addr::object_model_meshes_10, nm::addr::object_model_pictures_10, 1);

    load_pool(nm::addr::object_model_pool_b, nm::addr::object_model_parts_21, use_alt ? nm::addr::object_model_meshes_21_alt : nm::addr::object_model_meshes_21, nm::addr::object_model_pictures_21, 1);
    load_pool(nm::addr::object_model_pools_last, nm::addr::object_model_parts_11, nm::addr::object_model_meshes_11, nm::addr::object_model_pictures_11, 1);
    load_pool(nm::addr::object_model_pools_12, nm::addr::object_model_parts_12, nm::addr::object_model_meshes_12, nm::addr::object_model_pictures_12, 2);
    load_pool(nm::addr::object_model_pools_13, nm::addr::object_model_parts_13, nm::addr::object_model_meshes_13, nm::addr::object_model_pictures_13, 1);
    load_pool(nm::addr::object_model_pools_15, nm::addr::object_model_parts_15, nm::addr::object_model_meshes_15, nm::addr::object_model_pictures_15, 1);
    load_pool(nm::addr::object_model_pools_16, nm::addr::object_model_parts_16, nm::addr::object_model_meshes_16, nm::addr::object_model_pictures_16, 1);
    load_pool(nm::addr::object_model_pools_17, nm::addr::object_model_parts_17, nm::addr::object_model_meshes_17, nm::addr::object_model_pictures_17, 1);
    load_pool(nm::addr::object_model_pools_18, nm::addr::object_model_parts_18, nm::addr::object_model_meshes_18, nm::addr::object_model_pictures_18, 1);
    load_pool(nm::addr::object_model_pools_19, nm::addr::object_model_parts_19, nm::addr::object_model_meshes_19, nm::addr::object_model_pictures_19, 1);
    load_pool(nm::addr::object_model_pools_20, nm::addr::object_model_parts_20, nm::addr::object_model_meshes_20, nm::addr::object_model_pictures_20, 1);
    load_pool(nm::addr::object_model_pools_14, nm::addr::object_model_parts_14, nm::addr::object_model_meshes_14, nm::addr::object_model_pictures_14, 1);
    load_pool(nm::addr::object_model_pool_c, nm::addr::belt_model_parts, nm::addr::belt_model_meshes, nm::addr::belt_model_pictures, 1);
    load_pool(nm::addr::object_model_pools_24, nm::addr::object_model_parts_24, nm::addr::object_model_meshes_24, nm::addr::object_model_pictures_24, 2);
    load_pool(nm::addr::object_model_pools_23, nm::addr::object_model_parts_23, nm::addr::object_model_meshes_23, nm::addr::object_model_pictures_23, 2);

    if ((u32)((s32)nm::venue_mode() - 2) < 2u) {
        load_pool(nm::addr::object_model_pools_26, nm::addr::object_model_parts_26, nm::addr::object_model_meshes_26, nm::addr::object_model_pictures_26, 1);
        load_pool(nm::addr::object_model_pools_27, nm::addr::object_model_parts_27, nm::addr::object_model_meshes_27, nm::addr::object_model_pictures_27, 2);
        load_pool(nm::addr::object_model_pools_28, nm::addr::object_model_parts_28, nm::addr::object_model_meshes_28, nm::addr::object_model_pictures_28, 1);
        load_pool(nm::addr::object_model_pools_29, nm::addr::object_model_parts_29, nm::addr::object_model_meshes_29, nm::addr::object_model_pictures_29, 2);
    }

    // Load dedicated pools for enabled imported/alternate weapons alongside the untouched stock pools.
    native::weapons_load_extra_pools();

    // Texture quad and the 26 animated object texture frames (palettes converted for lighting).
    native::mn_set_screen_vertex((s32)nm::addr::object_texture_quad_vertices, -0x28, -0x28, 0x10, 0x3F0, 0, 0, 0, 0xFF);
    native::mn_set_screen_vertex((s32)nm::addr::object_texture_quad_vertices_1, 0x28, -0x28, 0x3EF, 0x3F0, 0, 0, 0, 0xFF);
    native::mn_set_screen_vertex((s32)nm::addr::object_texture_quad_vertices_2, -0x28, 0x28, 0x10, 0xF, 0, 0, 0, 0xFF);
    native::mn_set_screen_vertex((s32)nm::addr::object_texture_quad_vertices_3, 0x28, 0x28, 0x3EF, 0xF, 0, 0, 0, 0xFF);

    for (u32 i = 0; i < 0x1Au; ++i) {
        s32 pic_id = (s32)(0x10AFu + i);
        s32 pal_id = (i < 0xCu) ? (s32)(0x10A2u + i) : 0x10AE;
        native::sls_load_picture_and_palette((s32)(nm::addr::object_texture_frame_loads + i * 8u), pic_id, pal_id);
        native::tfs_palette_channel_to_ia16(P<u16>(*P<s32>(nm::addr::object_texture_frame_palettes + i * 8u)), 1);
    }

    // Object bones and shape records reset to "no object".
    u8 venue_mode = nm::venue_mode();
    u32 obj_limit = (venue_mode == 3u) ? 0x1Eu : 6u;
    for (u32 j = 0; j < 7u; ++j) {
        if (j < obj_limit && j != 6u) {
            u32 bone = nm::addr::match_object_bones + j * 0xDCu;
            native::eng_init_bone((s32)bone, 3, 0, 0, 0);
            native::gta_attach_part_mesh_from_pool((s32)bone, (s32)nm::addr::object_model_parts, nm::object_model_pools(), 0);
            native::qcs_add_to_draw_list_once((s32)bone);
            P<s32> draw_obj = *P<P<s32>>(bone + nm::field::Bone::draw_object);
            *draw_obj |= 0x80;
        }
        u32 shape_off = j * 0x8Cu;
        u32 shape = nm::addr::object_shapes + shape_off;
        nm::view::ObjectShapeView(shape).done() = 0;
        nm::view::ObjectShapeView(shape).kind() = -1;
        nm::view::ObjectShapeView(shape).holder() = -1;
        nm::view::ObjectShapeView(shape).angle_1() = 0;
        nm::view::ObjectShapeView(shape).angle_2() = 0;
        nm::view::ObjectShapeView(shape).angle_3() = 0;
        nm::view::ObjectShapeView(shape).x() = 0.0f;        nm::view::ObjectShapeView(shape).y() = 0.0f;        nm::view::ObjectShapeView(shape).z() = 0.0f;        *P<s32>(nm::addr::object_shape_world_x + shape_off) = 0;
        *P<s32>(nm::addr::object_shape_release_y + shape_off) = 0;
        *P<s32>(nm::addr::object_shape_release_z + shape_off) = 0;
        *P<s8>(nm::addr::object_texture_anim_list_index + j * 0x608u) = 0;
        *P<s8>(nm::addr::match_object_texture_variant + j) = 0;
    }

    // Per-slot belt pools, pose meshes, pictures and belt bones.
    u32 k = 0;
    do {
        native::tfs_allocate_triple_pool((s32)(nm::addr::belt_slot_triple_pools + k * 0x24u));
        k += 1u;
    } while (k < slot_limit);

    k = 0;
    do {
        u32 mesh_pool = nm::addr::belt_slot_mesh_pools + k * 0x10u;
        u32 pose_mesh = nm::addr::belt_slot_pose_meshes + k * 0x10u;
        native::qcs_allocate_mesh_pool((s32)mesh_pool, 0x24, 0x16);
        native::brc_load_pose_mesh((s32)pose_mesh, (s32)mesh_pool, 0x1C);
        k += 1u;
    } while (k < slot_limit);

    k = 0;
    do {
        native::cfg_set_entry_picture((s32)(nm::addr::belt_slot_picture_entries + k * 0x14u), 0x28, 0x27);
        k += 1u;
    } while (k < slot_limit);

    k = 0;
    do {
        u32 belt = nm::addr::belt_models + k * 0xDCu;
        native::eng_init_bone((s32)belt, 3, 0, 0, 0);
        native::gta_attach_part_mesh_from_pool((s32)belt, (s32)nm::addr::belt_model_parts, nm::object_model_pool_c(), 0);
        native::qcs_add_to_draw_list_once((s32)belt);
        P<s32> draw_obj = *P<P<s32>>(belt + 0x14u);
        *draw_obj |= 0x80;
        *P<s8>(nm::addr::slot_belt_wearer + k * 2u) = -1;
        k += 1u;
    } while (k < slot_limit);

    // Shadow quad, its two textures and one shadow object per slot.
    native::mn_set_screen_vertex((s32)nm::addr::match_object_quad_vertices, -0x1C, -0x1A, 7, 0x1E7, 0, 0, 0, 0xFF);
    native::mn_set_screen_vertex((s32)nm::addr::match_object_quad_vertices_1, 0x1C, -0x1A, 0x1E7, 0x1E7, 0, 0, 0, 0xFF);
    native::mn_set_screen_vertex((s32)nm::addr::match_object_quad_vertices_2, -0x1C, 0x1A, 7, 7, 0, 0, 0, 0xFF);
    native::mn_set_screen_vertex((s32)nm::addr::match_object_quad_vertices_3, 0x1C, 0x1A, 0x1E7, 7, 0, 0, 0, 0xFF);

    native::sls_load_picture_and_palette((s32)nm::addr::model_shadow_picture_a, 0x10E9, 0x10E8);
    native::sls_load_picture_and_palette((s32)nm::addr::model_shadow_picture_b, 0x10EB, 0x10EA);
    native::htm_write_textured_quad((s32)nm::addr::model_shadow_picture_a, (s32)nm::addr::model_shadow_quad_lists, (s32)nm::addr::match_object_quad_vertices);
    native::htm_write_textured_quad((s32)nm::addr::model_shadow_picture_b, (s32)nm::addr::model_shadow_quad_list_2, (s32)nm::addr::match_object_quad_vertices);

    k = 0;
    do {
        u32 shadow = nm::addr::model_shadow_objects + k * 0xDCu;
        native::eng_init_bone((s32)shadow, 3, 0, 0, 0);
        native::eng_set_bone_mesh_direct((s32)shadow, (s32)nm::addr::match_object_quad_vertices, (s32)nm::addr::model_shadow_quad_lists, 4);
        native::qcs_add_to_draw_list_once((s32)shadow);
        P<s32> draw_obj = *P<P<s32>>(shadow + 0x14u);
        *draw_obj |= 0x80;
        P<void> draw_obj_v = nm::view::BoneView(shadow).draw_object();
        nm::view::DrawObjectView(draw_obj_v).depth_bias() = -2000.0f;
        *P<s8>(nm::addr::model_shadow_states + k * 2u) = -1;
        k += 1u;
    } while (k < slot_limit);
}

// func_80145DA8 (scroll_list_cursor_up)
// Move the scroll list cursor up one row. When the cursor would leave the top of the
// window the list scrolls: the ring of row widgets is rotated, the freed widget is rebuilt
// as the new top row and all rows glide down. Returns 0 at the top of the list, otherwise
// the result of highlighting the new cursor row.
s32 cfg_scroll_list_cursor_up(void) {
    s32 cursor = nm::scroll_list_cursor();
    if (cursor <= 0) {
        return 0;
    }

    // Un-highlight the old cursor row and move the cursor.
    s32 old_idx = cfg_scroll_ring_index(cursor, nm::scroll_list_top(), nm::scroll_list_rows(), nm::scroll_list_ring_offset());
    u8 old_lock = *P<u8>(nm::addr::scroll_list_row_locks + (u32)old_idx);
    native::gwm_menu_widget_command(2, old_idx, 0x23, 0, (s32)old_lock, 1);

    s32 top = nm::scroll_list_top();
    nm::scroll_list_repeat_delay() = 4;
    s32 new_cursor = nm::scroll_list_cursor() - 1;
    nm::scroll_list_cursor() = new_cursor;
    s32 scrolled = 0;

    // Scroll while the cursor is above the window: recycle a row widget for the new top row.
    if (new_cursor < (top + 1)) {
        while (top > 0) {
            s32 new_top = top - 1;
            nm::scroll_list_top() = new_top;
            nm::scroll_list_bottom() = nm::scroll_list_bottom() - 1;
            s32 new_ring = nm::scroll_list_ring_offset() - 1;
            nm::scroll_list_ring_offset() = new_ring;
            scrolled += 1;
            if (new_ring < 0) {
                nm::scroll_list_ring_offset() = nm::scroll_list_rows();
            }

            s32 ring_off = nm::scroll_list_ring_offset();
            s32 slot = (ring_off - 1 < 0) ? nm::scroll_list_rows() : (ring_off - 1);

            u32 builder_fn = nm::ref<u32>(nm::addr::scroll_list_row_builder);
            s32 built_lock = native::dispatch_scroll_list_row_builder(builder_fn, ring_off, new_top, nm::scroll_list_row_builder_arg());

            *P<s8>(nm::addr::scroll_list_row_locks + (u32)nm::scroll_list_ring_offset()) = (s8)built_lock;
            native::gwm_menu_widget_command(2, slot, 0xF, 2, 0, 1);

            f32 sc_f = (f32)(scrolled & 0xFF);
            f32 row_step = (f32)*P<s32>(nm::addr::scroll_list_row_step);
            f32 base_y = (f32)nm::scroll_list_y();
            f32 x_pos = (f32)nm::scroll_list_x();
            f32 y_pos = base_y - (row_step * sc_f);
            native::gwm_menu_widget_command(2, nm::scroll_list_ring_offset(), 4, LIFT_TRUNC_W_S(x_pos), LIFT_TRUNC_W_S(y_pos), 1);
            native::gwm_menu_widget_command(2, nm::scroll_list_ring_offset(), 0x10, 2, 0, 1);

            f32 glide_dy = (f32)*P<s32>(nm::addr::scroll_list_row_step) * sc_f;

            s32 row_idx = nm::scroll_list_ring_offset();
            if (nm::scroll_list_rows() >= row_idx) {
                do {
                    u8 lk = *P<u8>(nm::addr::scroll_list_row_locks + (u32)row_idx);
                    native::gwm_menu_widget_command(2, row_idx, 0x23, 0, (s32)lk, 1);
                    native::gwm_widget_glide_by(2, row_idx, 4, 0.0f, glide_dy, 1);
                    row_idx += 1;
                } while (nm::scroll_list_rows() >= row_idx);
            }

            if (slot < nm::scroll_list_ring_offset() && slot >= 0) {
                for (s32 i = 0; i <= slot; ++i) {
                    u8 lk = *P<u8>(nm::addr::scroll_list_row_locks + (u32)i);
                    native::gwm_menu_widget_command(2, i, 0x23, 0, (s32)lk, 1);
                    native::gwm_widget_glide_by(2, i, 4, 0.0f, glide_dy, 1);
                }
            }

            top = nm::scroll_list_top();
            if (!(nm::scroll_list_cursor() < (top + 1))) {
                break;
            }
        }
    }

    // Highlight the row now under the cursor.
    s32 new_idx = cfg_scroll_ring_index(nm::scroll_list_cursor(), nm::scroll_list_top(), nm::scroll_list_rows(), nm::scroll_list_ring_offset());
    u8 new_lock = *P<u8>(nm::addr::scroll_list_row_locks + (u32)new_idx);
    return native::gwm_menu_widget_command(2, new_idx, 0x23, 1, (s32)new_lock, 1);
}

// func_8002BF70 (n_al_envmixer_pull)
// Audio envelope mixer pull stage for one voice (n_alEnvmixerPull). Walks the voice's queued
// control parameters in time order, rendering the samples before each one and then applying
// it (start voice, volume / pan / FX mix changes, pitch, stop, free), and finally renders
// the rest of the 184-sample frame. Returns the advanced audio command pointer.
s32 cfg_n_al_envmixer_pull(P<void> voice, s32 arg1, s32 arg2) {
    s16 mix_out_offset = 0;
    u16 sample_byte_offset = 0;

    s32 acmd = arg2;
    s32 cur_time = arg1;
    s32 rem_samples = 0xB8;

    // Consume every control parameter that falls inside this frame.
    while (nm::view::NPVoiceView(voice).ctrl_list()) {
        P<void> param = nm::view::NPVoiceView(voice).ctrl_list();
        s32 prev_time = cur_time;
        cur_time = nm::view::ALParamView(param).delta();
        s32 step_samples = (((cur_time - prev_time) + 0x5C) / 184) * 0xB8;
        if (step_samples == 0) {
            cur_time = prev_time;
        }
        if (rem_samples < step_samples) {
            break;
        }

        // Apply the parameter by type.
        switch (nm::view::ALParamView(param).type()) {
        case 13: {
            P<void> p = nm::view::NPVoiceView(voice).ctrl_list();
            if (nm::view::ALParamView(p).unity() != 0) {
                nm::view::NPVoiceView(voice).unity_pitch() = 1;
            }
            native::gea_n_al_load_param((s32)voice, 5, P<s32>(*P<s32>(p + nm::field::ALParam::pitch)));
            nm::view::NPVoiceView(voice).motion() = 1;
            nm::view::NPVoiceView(voice).em_first() = 1;
            nm::view::NPVoiceView(voice).em_delta() = 0;
            nm::view::NPVoiceView(voice).segment_end() = ((nm::view::ALParamView(p).samples() + 0x5C) / 184) * 0xB8;
            s32 vol = nm::view::ALParamView(p).volume();
            nm::view::NPVoiceView(voice).volume() = (s16)((vol * vol) >> 15);
            nm::view::NPVoiceView(voice).pan() = (s16)nm::view::ALParamView(p).pan();
            u8 fx = nm::view::ALParamView(p).fx_mix();
            nm::view::NPVoiceView(voice).dry_amount() = *P<u16>(nm::addr::n_pan_table + (u32)((s32)fx * 2));
            nm::view::NPVoiceView(voice).wet_amount() = *P<u16>(nm::addr::n_pan_table + (u32)((0x7F - (s32)fx) * 2));
            if (nm::view::ALParamView(p).samples() != 0) {
                nm::view::NPVoiceView(voice).cvol_l() = 1u;
                nm::view::NPVoiceView(voice).cvol_r() = 1u;
            } else {
                s32 v_vol = nm::view::NPVoiceView(voice).volume();
                s32 v_pan = nm::view::NPVoiceView(voice).pan();
                nm::view::NPVoiceView(voice).cvol_l() = (u16)((v_vol * (s32)*P<s16>(nm::addr::n_pan_table + (u32)(v_pan * 2))) >> 15);
                s32 v_vol2 = nm::view::NPVoiceView(voice).volume();
                nm::view::NPVoiceView(voice).cvol_r() = (u16)((v_vol2 * (s32)*P<s16>(nm::addr::n_pan_table + (u32)((0x7F - v_pan) * 2))) >> 15);
            }
            *P<s32>(voice + nm::field::NPVoice::ratio) = nm::view::ALParamView(p).data();
            break;
        }
        case 11:
        case 12:
        case 16: {
            acmd = native::maf_n_envmixer_pull_sub_frame_host(voice, mix_out_offset, step_samples, acmd);
            s32 em_delta = nm::view::NPVoiceView(voice).em_delta();
            if (em_delta >= nm::view::NPVoiceView(voice).segment_end()) {
                s32 v3 = nm::view::NPVoiceView(voice).volume();
                s32 pan = nm::view::NPVoiceView(voice).pan();
                nm::view::NPVoiceView(voice).ltgt() = (u16)((v3 * (s32)*P<s16>(nm::addr::n_pan_table + (u32)(pan * 2))) >> 15);
                s32 v4 = nm::view::NPVoiceView(voice).volume();
                nm::view::NPVoiceView(voice).rtgt() = (u16)((v4 * (s32)*P<s16>(nm::addr::n_pan_table + (u32)((0x7F - pan) * 2))) >> 15);
                s32 seg = nm::view::NPVoiceView(voice).segment_end();
                u16 ltgt = static_cast<u16>(nm::view::NPVoiceView(voice).ltgt());
                u16 rtgt = static_cast<u16>(nm::view::NPVoiceView(voice).rtgt());
                nm::view::NPVoiceView(voice).em_delta() = seg;
                nm::view::NPVoiceView(voice).cvol_l() = ltgt;
                nm::view::NPVoiceView(voice).cvol_r() = rtgt;
            } else {
                s32 cl = native::core_n_get_vol((s32)nm::view::NPVoiceView(voice).cvol_l(), em_delta, (s32)nm::view::NPVoiceView(voice).lratm(), (s32)nm::view::NPVoiceView(voice).lratl());
                s32 vr = nm::view::NPVoiceView(voice).cvol_r();
                s32 ed = nm::view::NPVoiceView(voice).em_delta();
                s32 rm = nm::view::NPVoiceView(voice).rratm();
                s32 rl = nm::view::NPVoiceView(voice).rratl();
                nm::view::NPVoiceView(voice).cvol_l() = (u16)cl;
                nm::view::NPVoiceView(voice).cvol_r() = (u16)native::core_n_get_vol(vr, ed, rm, rl);
            }
            if (nm::view::NPVoiceView(voice).cvol_l() == 0) {
                nm::view::NPVoiceView(voice).cvol_l() = 1u;
            }
            if (nm::view::NPVoiceView(voice).cvol_r() == 0) {
                nm::view::NPVoiceView(voice).cvol_r() = 1u;
            }

            P<void> p_now = nm::view::NPVoiceView(voice).ctrl_list();
            if (nm::view::ALParamView(p_now).type() == 0xC) {
                nm::view::NPVoiceView(voice).pan() = (s16)nm::view::ALParamView(p_now).data();
            }
            if (*P<s16>(nm::view::NPVoiceView(voice).ctrl_list() + 8) == 0xB) {
                P<void> p5 = nm::view::NPVoiceView(voice).ctrl_list();
                nm::view::NPVoiceView(voice).em_delta() = 0;
                s32 d5 = nm::view::ALParamView(p5).data();
                P<void> p6 = nm::view::NPVoiceView(voice).ctrl_list();
                nm::view::NPVoiceView(voice).volume() = (s16)((d5 * d5) >> 15);
                nm::view::NPVoiceView(voice).segment_end() = ((nm::view::ALPlayerView(p6).sample_time() + 0x5C) / 184) * 0xB8;
            }
            P<void> p7 = nm::view::NPVoiceView(voice).ctrl_list();
            if (nm::view::ALParamView(p7).type() == 0x10) {
                P<void> p8 = nm::view::NPVoiceView(voice).ctrl_list();
                nm::view::NPVoiceView(voice).dry_amount() = *P<u16>(nm::addr::n_pan_table + (u32)(nm::view::ALParamView(p7).data() * 2));
                nm::view::NPVoiceView(voice).wet_amount() = *P<u16>(nm::addr::n_pan_table + (u32)((0x7F - nm::view::ALParamView(p8).data()) * 2));
            }
            nm::view::NPVoiceView(voice).em_first() = 1;
            break;
        }
        case 14: {
            P<void> p = nm::view::NPVoiceView(voice).ctrl_list();
            if (nm::view::ALParamView(p).unity() != 0) {
                nm::view::NPVoiceView(voice).unity_pitch() = 1;
            }
            native::gea_n_al_load_param((s32)voice, 5, P<s32>(nm::view::ALParamView(p).data()));
            nm::view::NPVoiceView(voice).motion() = 1;
            break;
        }
        case 15:
            acmd = native::maf_n_envmixer_pull_sub_frame_host(voice, mix_out_offset, step_samples, acmd);
            native::brc_n_al_envmixer_param((s32)voice, 4, 0);
            break;
        case 0: {
            s32 pvoice = *P<s32>(nm::view::NPVoiceView(voice).ctrl_list() + 0xC);
            nm::view::NPVoiceView(pvoice).offset() = 0;
            native::aud_n_free_pvoice(pvoice);
            break;
        }
        case 7:
            acmd = native::maf_n_envmixer_pull_sub_frame_host(voice, mix_out_offset, step_samples, acmd);
            *P<s32>(voice + nm::field::NPVoice::ratio) = *P<s32>(nm::view::NPVoiceView(voice).ctrl_list() + 0xC);
            break;
        case 8:
            acmd = native::maf_n_envmixer_pull_sub_frame_host(voice, mix_out_offset, step_samples, acmd);
            nm::view::NPVoiceView(voice).unity_pitch() = 1;
            break;
        case 5:
            acmd = native::maf_n_envmixer_pull_sub_frame_host(voice, mix_out_offset, step_samples, acmd);
            native::gea_n_al_load_param((s32)voice, 5, P<s32>(*P<s32>(nm::view::NPVoiceView(voice).ctrl_list() + 0xC)));
            break;
        default: {
            acmd = native::maf_n_envmixer_pull_sub_frame_host(voice, mix_out_offset, step_samples, acmd);
            P<void> p = nm::view::NPVoiceView(voice).ctrl_list();
            native::brc_n_al_envmixer_param((s32)voice, (s32)nm::view::ALParamView(p).type(), P<s32>(nm::view::ALParamView(p).data()));
            break;
        }
        }

        // Unlink and free the processed parameter.
        P<void> done_param = nm::view::NPVoiceView(voice).ctrl_list();
        rem_samples -= step_samples;
        P<void> next_param = *P<P<void>>(done_param + 0);
        sample_byte_offset = (u16)((u16)sample_byte_offset + (u16)(step_samples * 2));
        nm::view::NPVoiceView(voice).ctrl_list() = next_param;
        if (!next_param) {
            nm::view::NPVoiceView(voice).ctrl_tail() = P<void>(0);        }
        native::sh_n_free_param((s32)done_param);
    }

    // Render the remainder of the frame and clamp the envelope position.
    s32 out_acmd = native::maf_n_envmixer_pull_sub_frame_host(voice, mix_out_offset, rem_samples, acmd);
    s32 seg_end = nm::view::NPVoiceView(voice).segment_end();
    if (seg_end < nm::view::NPVoiceView(voice).em_delta()) {
        nm::view::NPVoiceView(voice).em_delta() = seg_end;
    }
    return out_acmd;
}

// func_80120D1C (select_pick_change_stable)
// Select-screen handler for moving a superstar to another stable. First A "picks up" the
// highlighted superstar and switches to the stable list, a second A confirms the destination
// and the swap is applied on the following call; B puts him back, or leaves the page (saving
// the roster pages) when nothing is held. Returns 1 while the page should keep running.
s32 cfg_select_pick_change_stable(s32 editor) {
    // Keep the cursor inside the current box's entry count.
    auto clamp_cursor_to_box = [&]() {
        s32 page = nm::view::EditorStateView(editor).page();
        native::editor_box_ensure_seated(nm::select_box(), nm::select_held_id());
        s16 limit = native::editor_box_entry_count(nm::select_box());
        nm::editor_cursor_limit() = (s32)limit;
        if (nm::view::EditorPageView(page).cursor() >= (s32)limit) {
            nm::view::EditorPageView(page).cursor() = (s32)limit - 1;
        }
    };

    // Confirmed move: apply the swap and rebuild the boxes around the moved superstar.
    if (nm::select_confirmed() == 2) {
        native::roster_page_editor_swap(editor);
        nm::select_confirmed() = 0;
        cfg_rebuild_select_box_widgets(4);

        s32 held_costume = nm::select_held_costume();
        nm::view::EditorStateView(editor).superstar() = nm::select_held_id();
        s32 superstar = nm::view::EditorStateView(editor).superstar();
        nm::view::EditorStateView(editor).costume() = held_costume;
        nm::select_box_half() = (u8)(nm::select_box_half() ^ 1u);

        native::agm_fill_select_record(P<void>((u32)editor), superstar, held_costume, 0);
        s32 box_cnt = native::roster_page_editor_build((s32)nm::addr::select_boxes, 0, 0);
        nm::select_box_count() = box_cnt;
        native::sls_find_select_box_of_id(nm::view::EditorStateView(editor).superstar(), (s32)nm::addr::select_box, P<s32>(nm::view::EditorStateView(editor).page()), box_cnt, (s32)nm::addr::select_boxes);
        clamp_cursor_to_box();
        cfg_rebuild_select_box_widgets(2);
        native::roster_edit_photo_big(-1, 0, 0, 0, 2, 0);
        return 0;
    }

    // A: pick up, or confirm the destination.
    u16 pressed = nm::view::EditorStateView(editor).pressed();
    if ((pressed & 0x8000u) != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        s32 confirmed = nm::select_confirmed();
        if (confirmed != 0) {
            if (confirmed == 1) {
                native::sls_select_cursor_glide(1);
                s32 cur_box = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
                native::gea_select_box_highlight(cur_box, (s32)nm::select_box_half(), 0, -1);
                nm::page_input_delay() = 0xF;
                nm::select_confirmed() = 2;
                nm::page_input_delay() = 0xF;
            }
            return 1;
        }

        native::sls_select_cursor_glide(0);
        s32 cur_box = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
        native::gea_select_box_highlight(cur_box, (s32)nm::select_box_half(), 0, -1);
        nm::page_input_delay() = 0xF;
        cfg_rebuild_select_box_widgets(4);

        nm::select_box_half() = (u8)(nm::select_box_half() ^ 1u);
        s32 box_cnt = native::roster_page_editor_build((s32)nm::addr::select_boxes, 1, 1);
        nm::select_box_count() = box_cnt;
        native::sls_find_select_box_of_id(nm::view::EditorStateView(editor).superstar(), (s32)nm::addr::select_box, P<s32>(nm::view::EditorStateView(editor).page()), box_cnt, (s32)nm::addr::select_boxes);
        clamp_cursor_to_box();
        cfg_rebuild_select_box_widgets(2);

        s32 sbox = nm::select_box();
        s32 cost = nm::view::EditorStateView(editor).costume();
        s32 cursor = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
        s32 box_entry = native::editor_box_page_id(sbox);
        nm::select_held_id() = nm::view::EditorStateView(editor).superstar();
        nm::select_held_costume() = cost;
        nm::select_confirmed() = 1;
        nm::select_held_box_entry() = box_entry;
        native::roster_edit_photo_big(cursor, nm::view::EditorStateView(editor).costume(), sbox, (s32)nm::addr::select_boxes, 1, 1);
        return 1;
    }

    // B: cancel the held pick, or leave the page.
    if ((pressed & 0x4000u) != 0) {
        native::menu_play_sound_panned(0x403, 0x80);
        s32 confirmed = nm::select_confirmed();
        if (confirmed != 0) {
            if (confirmed != 1) {
                return 0;
            }
            cfg_rebuild_select_box_widgets(4);
            nm::select_box_half() = (u8)(nm::select_box_half() ^ 1u);
            s32 box_cnt = native::roster_page_editor_build((s32)nm::addr::select_boxes, 0, 0);
            nm::view::EditorStateView(editor).superstar() = nm::select_held_id();
            s32 superstar = nm::view::EditorStateView(editor).superstar();
            nm::select_box_count() = box_cnt;
            nm::view::EditorStateView(editor).costume() = 0;
            native::agm_fill_select_record(P<void>((u32)editor), superstar, 0, 0);
            native::sls_find_select_box_of_id(nm::view::EditorStateView(editor).superstar(), (s32)nm::addr::select_box, P<s32>(nm::view::EditorStateView(editor).page()), nm::select_box_count(), (s32)nm::addr::select_boxes);
            clamp_cursor_to_box();
            nm::page_input_delay() = 0xA;
            nm::view::EditorStateView(editor).state_260() = 0xA;
            cfg_rebuild_select_box_widgets(2);
            nm::select_confirmed() = 0;
            native::roster_edit_photo_big(-1, 0, 0, 0, 2, 0);
            return 0;
        }

        native::mn_store_roster_pages_and_save();
        s32 back_page = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).back_page();
        nm::superstar_select_next_page() = 0;
        nm::superstar_select_step() = 3;
        nm::superstar_select_back_page() = back_page;
        return 0;
    }

    return 1;
}

// func_80141880 (release_held_object)
// Make a wrestler let go of the object he is holding. `how` selects what happens to it:
// 0 drop with a small random bounce and spin, 1 toss aside, 2 let it fall flat, 3 throw it
// forward (shorter and higher when thrown from the floor at a target in the ring),
// 4 remove it from play. Inside the ring the release point is kept within +/-200.
void cfg_release_held_object(P<void> wrestler, s32 how) {
    s32 held_bit0 = nm::view::WrestlerView(wrestler).held_flags() & 1;
    if (held_bit0 == 0) {
        return;
    }

    // how == 4: the object is simply reset.
    if (how == 4) {
        s32 obj_idx = nm::view::WrestlerView(wrestler).ladder();
        nm::view::WrestlerView(wrestler).held_flags() = 0u;
        native::wr_reset_match_object(obj_idx);
        return;
    }

    // Detach the object and start it from the wrestler's body position.
    s32 obj_idx = nm::view::WrestlerView(wrestler).ladder();
    nm::view::WrestlerView(wrestler).held_flags() = 0u;
    P<void> obj(nm::addr::match_objects + (u32)(obj_idx * 0xB4));
    nm::view::MatchObjectView(obj).held_by() = -1;
    nm::view::MatchObjectView(obj).link_10() = -1;

    s32 bx = nm::view::WrestlerView(wrestler).body_x_bits();
    s32 by = nm::view::WrestlerView(wrestler).body_y_bits();
    s32 bz = nm::view::WrestlerView(wrestler).body_z_bits();
    nm::view::MatchObjectView(obj).kept_x_i() = bx;
    nm::view::MatchObjectView(obj).kept_y_i() = by;
    nm::view::MatchObjectView(obj).kept_z_i() = bz;

    s32 area_bit0 = nm::view::WrestlerView(wrestler).area_bits() & 1;
    if (area_bit0 != 0) {
        f64 lim_hi = nm::f64_225();
        f64 lim_lo = nm::f64_minus_225();
        if (lim_hi <= (f64)nm::view::MatchObjectView(obj).kept_x()) {
            nm::view::MatchObjectView(obj).kept_x() = 200.0f;
        }
        if ((f64)nm::view::MatchObjectView(obj).kept_x() <= lim_lo) {
            nm::view::MatchObjectView(obj).kept_x() = -200.0f;
        }
        if (lim_hi <= (f64)nm::view::MatchObjectView(obj).kept_z()) {
            nm::view::MatchObjectView(obj).kept_z() = 200.0f;
        }
        if ((f64)nm::view::MatchObjectView(obj).kept_z() <= lim_lo) {
            nm::view::MatchObjectView(obj).kept_z() = -200.0f;
        }
    }

    P<void> vel = obj + 0x60;
    native::pmc_sync_match_object_model(nm::view::WrestlerView(wrestler).ladder());
    nm::view::MatchObjectView(obj).tip_count() = 0;
    u16 new_flags = (u16)(nm::view::MatchObjectView(obj).flags() | 8u);
    nm::view::MatchObjectView(obj).flags() = new_flags;
    const auto mov = nm::view::MatchObjectView(obj);
    mov.velocity_x() = 0.0f;
    mov.velocity_y() = 0.0f;
    mov.velocity_z() = 0.0f;
    mov.spin_6c() = 0;
    mov.spin_70() = 0;
    mov.spin_74() = 0;
    mov.spin() = 0.0f;
    mov.gravity() = 0.0f;
    mov.unknown_80() = 0.0f;
    mov.unknown_84() = 0.0f;
    mov.spin_step_88() = 0.0f;
    mov.spin_step_8c() = 0.0f;
    mov.spin_step_90() = 0;
    mov.spin_94() = 0;

    // Initial velocity, spin and flags for each way of releasing it.
    if (how == 1) {
        u16 f = (u16)(nm::view::MatchObjectView(obj).flags() | 0x20u);
        nm::view::MatchObjectView(obj).flags() = f;
        s32 ang = native::math_add_angles(nm::view::WrestlerView(wrestler).facing(), 0x38E);
        native::math_vector_from_angle(ang, 3.0f, (s32)vel);
        nm::view::MatchObjectView(obj).velocity_y() = -5.25f;
        nm::view::MatchObjectView(obj).unknown_80() = -1.75f;
        return;
    }

    s32 how_below_2 = (how < 2) ? 1 : 0;
    if (how_below_2 != 0) {
        if (how == 0) {
            u16 f = (u16)(nm::view::MatchObjectView(obj).flags() | 0x10u);
            nm::view::MatchObjectView(obj).flags() = f;
            s32 r3 = native::math_random_0_to_999();
            s32 mod7 = r3 % 7;
            nm::view::MatchObjectView(obj).unknown_80() = -1.75f;
            nm::view::MatchObjectView(obj).velocity_y() = (f32)((f64)mod7 + nm::f64_16_2());
            s32 r4 = native::math_random_0_to_999();
            s32 mod10_m5 = (r4 % 10) - 5;
            nm::view::MatchObjectView(obj).spin_i() = LIFT_TRUNC_W_D((f64)mod10_m5 * nm::f64_11p377777777777778_2());
        }
        return;
    }

    if (how == 2) {
        nm::view::MatchObjectView(obj).flags() = (u16)(nm::view::MatchObjectView(obj).flags() | 0x440u);
        s32 bit8 = nm::view::MatchObjectView(obj).flags() & 0x100;
        nm::view::MatchObjectView(obj).velocity_y() = -10.0f;
        if (bit8 != 0) {
            nm::view::MatchObjectView(obj).angle_50() = -0x400;
            nm::view::MatchObjectView(obj).angle_54() = 0;
        } else {
            s32 mag1 = (native::math_iabs(nm::view::MatchObjectView(obj).angle_50()) >= 0x400) ? 1 : 0;
            native::math_turn_angle_toward((s32)(obj + 0x50), mag1 << 11, 0x400);
            s32 mag2 = (native::math_iabs(nm::view::MatchObjectView(obj).angle_58()) >= 0x400) ? 1 : 0;
            native::math_turn_angle_toward((s32)(obj + 0x58), mag2 << 11, 0x400);
        }
        return;
    }

    if (how == 3) {
        u16 f = (u16)(nm::view::MatchObjectView(obj).flags() | 0x80u);
        nm::view::MatchObjectView(obj).flags() = f;
        native::math_vector_from_angle(nm::view::WrestlerView(wrestler).facing(), 30.0f, (s32)vel);
        nm::view::MatchObjectView(obj).velocity_y() = 5.0f;
        nm::view::MatchObjectView(obj).unknown_80() = -1.75f;

        s32 r1 = native::math_random_0_to_999();
        s32 mod20_m10 = (r1 % 20) - 0xA;
        nm::view::MatchObjectView(obj).spin_i() = LIFT_TRUNC_W_D((f64)mod20_m10 * nm::f64_11p377777777777778_3());

        s32 area_bit2 = nm::view::WrestlerView(wrestler).area_bits() & 4;
        if (area_bit2 != 0) {
            s32 target_slot = nm::view::WrestlerView(wrestler).target_slot();
            s32 target_bit0 = static_cast<s32>(nm::view::WrestlerView(nm::addr::wrestler_records)[target_slot].area_bits() & 1u);
            if (target_bit0 != 0) {
                s32 r2 = native::math_random_0_to_999();
                f32 vx = nm::view::MatchObjectView(obj).velocity_x();
                f32 vz = nm::view::MatchObjectView(obj).velocity_z();
                s32 mod5 = r2 % 5;
                f64 scale = nm::f64_0p65_2();
                nm::view::MatchObjectView(obj).velocity_x() = (f32)((f64)vx * scale);
                nm::view::MatchObjectView(obj).velocity_z() = (f32)((f64)vz * scale);
                nm::view::MatchObjectView(obj).velocity_y() = (f32)((f64)mod5 + nm::f64_17());
            }
        }

        f64 grav_scale = nm::f64_0p013333333333333334();
        f32 vz_now = nm::view::MatchObjectView(obj).velocity_z();
        nm::view::MatchObjectView(obj).gravity() = (f32)-((f64)nm::view::MatchObjectView(obj).velocity_x() * grav_scale);
        nm::view::MatchObjectView(obj).unknown_84() = (f32)-((f64)vz_now * grav_scale);
    }
}

// func_80112074 (apply_move_damage)
// Apply the damage of the move the victim is taking. Damage is the sum of three non-negative
// terms (move scale x attacker's limb health, attack-vs-defence stat difference, spirit
// difference), boosted 20% when the attacker's special is active. It is taken from stamina,
// lowers the stamina cap, damages the listed body parts and may change the hurt part; the
// crowd reaction and both spirit meters are updated.
s32 cfg_apply_move_damage(s32 attacker, P<void> victim) {
    // Pick the damage scale (an alternative scale applies when the same move hits again).
    u16 victim_flags_8c = nm::view::WrestlerView(victim).flags_8c();
    s32 victim_half_33c = nm::view::WrestlerView(victim).alt_damage_move_id();
    u32 flags_cleared = (u32)victim_flags_8c & 0xBFFFu;
    nm::view::WrestlerView(victim).flags_8c() = (u16)flags_cleared;

    s32 scale;
    if (victim_half_33c != 0) {
        u32 flags_marked = flags_cleared | 0x4000u;
        if ((s32)nm::view::WrestlerView(victim).last_hit_move_id() == victim_half_33c) {
            scale = nm::view::WrestlerView(victim).alt_damage_scale();
            nm::view::WrestlerView(victim).flags_8c() = (u16)flags_marked;
        } else {
            scale = nm::view::WrestlerView(victim).move_damage_scale();
        }
    } else {
        scale = nm::view::WrestlerView(victim).move_damage_scale();
    }

    // The three damage terms.
    s32 attack_part = nm::view::WrestlerView(victim).damage_flag_32b();
    s32 hit_part = nm::view::WrestlerView(victim).damage_flag_32c();
    f32 attack_part_health = native::wh_body_part_health(attacker, attack_part);

    s32 terms[3];
    terms[0] = LIFT_TRUNC_W_D(((f64)attack_part_health + nm::f64_50_12()) *
                              (f64)scale * nm::f64_0p01_4());

    P<void> atk_match_info = nm::view::WrestlerView(attacker).match_info();
    P<void> vic_match_info = nm::view::WrestlerView(victim).match_info();
    s32 attack_stat = static_cast<s8>(nm::view::MatchInfoView(atk_match_info).attack_by_part_at(attack_part));
    s32 stat_diff = attack_stat - static_cast<s8>(nm::view::MatchInfoView(vic_match_info).defence_by_part_at(hit_part));
    s32 scaled_diff = stat_diff * scale;
    terms[1] = scaled_diff / 10;

    if (scale != 0) {
        s32 spirit_diff = (s32)nm::view::WrestlerView((u32)attacker).spirit() - (s32)nm::view::WrestlerView(victim).spirit();
        terms[2] = spirit_diff / 20;
    } else {
        terms[2] = 0;
    }

    s32 damage = 0;
    for (s32 i = 0; i < 3; ++i) {
        if (terms[i] < 0) {
            terms[i] = 0;
        }
        damage += terms[i];
    }

    // Special bonus, then stamina loss (mode depends on the victim's state) and stamina cap.
    s32 meter_bit2 = (s32)(nm::view::WrestlerView((u32)attacker).meter_flags() & 4u);
    if (meter_bit2 != 0) {
        damage = LIFT_TRUNC_W_D((f64)damage * nm::f64_1p2_12());
    }

    s32 victim_state = nm::view::WrestlerView(victim).state();
    s32 stamina_mode = (victim_state == 0x45 || victim_state == 0x49 || victim_state == 0x4B) ? 1 : 0;
    s32 taken_bit27 = nm::view::WrestlerView(victim).taken_record_flags() & 0x08000000;
    if (taken_bit27 != 0) {
        stamina_mode = 2;
    }

    native::glc_add_to_stamina((s32)victim, static_cast<s32>(-damage), stamina_mode);
    native::wh_tally_move_hit((s32)victim, damage, stamina_mode);

    if ((nm::view::WrestlerView(victim).taken_record_flags() & 0x08000000) == 0) {
        s32 cap_loss = (damage < 0 ? damage + 3 : damage) >> 2;
        if (cap_loss <= 0 && scale != 0) {
            cap_loss = 1;
        }
        s32 new_stamina_max = (s32)static_cast<u16>(nm::view::WrestlerView(victim).stamina_max()) - cap_loss;
        nm::view::WrestlerView(victim).stamina_max() = (u16)new_stamina_max;
        if ((s16)new_stamina_max < 0x41) {
            nm::view::WrestlerView(victim).stamina_max() = 0x40u;
        }
    }

    // Body-part damage, with a class-based bonus while in a submission hold (state 0x49).
    for (s32 part = 0; part < 5; ++part) {
        s32 part_byte = nm::view::WrestlerView(victim).part_state_332_at(static_cast<u32>(part));
        f32 part_damage = (f32)part_byte;
        if (nm::view::WrestlerView(victim).state() == 0x49 && (f64)part_damage != 0.0) {
            s32 atk_class = static_cast<s8>(static_cast<u8>(nm::view::AbilityProfileView(nm::view::WrestlerView((u32)attacker).match_info()).trait_0()));
            s32 vic_class = static_cast<s8>(static_cast<u8>(nm::view::AbilityProfileView(nm::view::WrestlerView(victim).match_info()).trait_0()));
            u32 row_at = (u32)(atk_class * 0xC) + nm::addr::hold_part_damage_by_class;
            part_damage += *P<f32>(row_at + (u32)(vic_class * 4));
        }
        native::wh_add_to_body_part_health((s32)victim, part, -part_damage);
    }

    // The struck part becomes the hurt part if it is now the weakest.
    if (hit_part != 4) {
        f32 lowest_health = 50.0f;
        for (s32 j = 0; j < 4; ++j) {
            f32 h = nm::view::WrestlerView(victim).body_part_health_at(static_cast<u32>(j));
            if (h <= lowest_health) {
                lowest_health = h;
            }
        }
        if (nm::view::WrestlerView(victim).body_part_health_at(static_cast<u32>(hit_part)) <= lowest_health) {
            nm::view::WrestlerView(victim).hurt_part() = (s8)hit_part;
        }
    }

    // Crowd and meter side effects.
    native::crowd_move(attacker, (s32)victim, (s32)victim);
    const s32 meter_res = native::gea_update_spirit_meter((s32)victim, 3);

    nm::view::WrestlerView((u32)attacker).meter_flags() = (u8)(nm::view::WrestlerView((u32)attacker).meter_flags() | 0x10u);
    nm::view::WrestlerView(victim).meter_flags() = (u8)(nm::view::WrestlerView(victim).meter_flags() | 0x10u);
    return meter_res;
}

// func_80134114 (wrestler_state_57_pulled_up)
// Wrestler state 57: being pulled up from the mat by an opponent. Follows the attacker's
// animations phase by phase (each of his files + 1), may roll a low-stamina reversal, and
// ends by standing up, going to a follow-up state, or entering the grapple the attacker
// chose (paired states 0x5F / 0x60).
void cfg_wrestler_state_57_pulled_up(P<void> step) {
    P<void> self = nm::view::StepContextView(step).his_record();
    u32 phase = static_cast<u32>(nm::view::WrestlerView(self).phase());
    P<void> target = nm::view::StepContextView(step).target_record();
    if (phase >= 7u) {
        return;
    }

    // Phases 0-1 wait for the attacker; 2-4 play the lift; 5 starts the grapple; 6 is the break.
    switch (phase) {
    case 0:
        native::wrs_advance_animation((s32)self);
        nm::view::WrestlerView(self).phase() = static_cast<u32>(nm::view::WrestlerView(self).phase()) + 1u;
        [[fallthrough]];
    case 1: {
        nm::view::WrestlerView(self).flags_80() = (u16)(nm::view::WrestlerView(self).flags_80() | 1u);
        s32 break_bit0 = (s32)(nm::view::WrestlerView(target).break_flags() & 1u);
        if (break_bit0 != 0) {
            s32 target_anim = nm::view::WrestlerView(target).anim_file();
            native::ama_start_animation((s32)self, target_anim + 1, 6);

            bool check_reversal = ((nm::view::WrestlerView(self).meter_flags() & 4u) != 0);
            if (!check_reversal) {
                s32 tgt_meter_bit2 = (s32)(nm::view::WrestlerView(target).meter_flags() & 4u);
                check_reversal = (tgt_meter_bit2 == 0);
            }
            if (check_reversal) {
                s32 ctrl_bit0 = (s32)(nm::view::WrestlerView(self).control_flags() & 1u);
                if (ctrl_bit0 == 0) {
                    s32 low_stamina = (native::wh_effective_stamina((s32)self) < 0x81) ? 1 : 0;
                    if (low_stamina != 0 &&
                        native::gla_roll_chance_by_kind((s32)self, 0, 0xB) != 0) {
                        nm::view::WrestlerView(target).break_flags() = (u16)(nm::view::WrestlerView(target).break_flags() | 2u);
                    }
                }
            }

            s32 next_phase = ((nm::view::WrestlerView(target).break_flags() & 8u) != 0)
                                 ? 3
                                 : (s32)(static_cast<u32>(nm::view::WrestlerView(self).phase()) + 1u);
            nm::view::WrestlerView(self).phase() = (u32)next_phase;
        }
        break;
    }
    case 2: {
        native::ama_push_out_of_walls_with_partners((s32)self, (s32)target, 0, 0);
        s32 frames_left = nm::view::WrestlerView(self).anim_frames_left();
        if (frames_left <= 0) {
            s32 target_anim = nm::view::WrestlerView(target).anim_file();
            native::ama_start_animation((s32)self, target_anim + 1, 0);
            s32 next_phase = ((nm::view::WrestlerView(target).break_flags() & 4u) != 0)
                                 ? 6
                                 : (s32)(static_cast<u32>(nm::view::WrestlerView(self).phase()) + 1u);
            nm::view::WrestlerView(self).phase() = (u32)next_phase;
        }
        break;
    }
    case 3: {
        native::ama_push_out_of_walls_with_partners((s32)self, (s32)target, 0, 0);
        s32 frames_left = nm::view::WrestlerView(self).anim_frames_left();
        if (frames_left <= 0) {
            s32 target_anim = nm::view::WrestlerView(target).anim_file();
            native::ama_start_animation((s32)self, target_anim + 1, 0);
            s32 break_bit4 = (s32)(nm::view::WrestlerView(target).break_flags() & 0x10u);
            if (break_bit4 != 0) {
                s32 roll_won = native::core_chance_in_1000(0x2EE);
                s32 slot = nm::view::StepContextView(step).slot();
                s32 move_sel = (-(s32)(roll_won == 0)) & 0x55;
                native::gameplay_wrestler_set_move((s32)self, slot, move_sel | 0x54);
            }
            s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(self).phase()) + 1u);
            nm::view::WrestlerView(self).phase() = (u32)next_phase;
        }
        break;
    }
    case 4: {
        native::ama_push_out_of_walls_with_partners((s32)self, (s32)target, 0, 0);
        s32 frames_left = nm::view::WrestlerView(self).anim_frames_left();
        if (frames_left <= 0) {
            native::wrs_finish_animation_file((s32)self);
            u16 break_flags = nm::view::WrestlerView(target).break_flags();
            s32 break_bit4 = (s32)(break_flags & 0x10u);
            if (break_bit4 != 0) {
                native::ama_start_animation((s32)self, 0x2E86, 1);
                s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(self).phase()) + 1u);
                nm::view::WrestlerView(self).facing() = nm::view::WrestlerView(target).facing();
                nm::view::WrestlerView(self).phase() = (u32)next_phase;
                break;
            }
            s32 break_bit1 = (s32)(break_flags & 2u);
            if (break_bit1 != 0) {
                native::wh_change_state((s32)self, 0x30);
            } else {
                native::gcf_state_after_animation((s32)self);
            }
        }
        break;
    }
    case 5: {
        s32 file = native::movex_anim((s32)self, 0);
        native::ama_start_animation((s32)self, file, 1);
        native::awa_set_pair_states((s32)self, 0x5F, (s32)target, 0x60);
        s32 grab = (nm::view::WrestlerView(self).move_index() == 0x55) ? 0x884 : 0x880;
        nm::view::WrestlerView(self).grab_flags() = grab;
        nm::view::WrestlerView(target).grab_flags() = grab;
        break;
    }
    case 6: {
        native::ama_push_out_of_walls_with_partners((s32)self, (s32)target, 0, 0);
        s32 frames_left = nm::view::WrestlerView(self).anim_frames_left();
        if (frames_left <= 0) {
            native::wrs_finish_animation_file((s32)self);
            native::wh_change_state((s32)self, 0x31);
            nm::view::WrestlerView(self).phase() = 1u;
        }
        break;
    }
    }
}

// func_8011BF94 (fill_part_option_rows)
// Fill the option list for an appearance part category: read the category's title and option
// table from the part text file, find the currently selected option, skip options that are
// still locked or already used by another clothing slot, and set up the scroll list with
// the remaining count and the adjusted selection.
void cfg_fill_part_option_rows(s32 part, s32 arg1, s32 arg2, s32 arg3, P<void> arg4) {
    if (native::caw_game_picker_imported_only()) {
        const s32 caw_extra = native::caw_list_extra_count(part, arg1);
        const bool caw_tok = (arg2 != -1) && native::caw_is_part_token(part, (u8)(arg2 & 0xFF));
        s32 start_sel = caw_tok ? native::caw_selected_index_for_token(part, arg1, (u8)(arg2 & 0xFF), 0) : 0;
        if (start_sel < 0 || start_sel >= caw_extra) start_sel = 0;
        if (caw_extra > 0) {
            const u32 spec = nm::addr::scroll_list_items;
            *P<s32>(spec + 0x00u) = caw_extra;
            *P<s32>(spec + 0x04u) = 5;
            *P<s32>(spec + 0x08u) = 0x96;
            *P<s32>(spec + 0x0Cu) = 0x69;
            *P<s32>(spec + 0x10u) = 0x50;
            *P<s32>(spec + 0x14u) = 0x10;
            *P<s32>(spec + 0x18u) = start_sel;
            *P<s32>(spec + 0x1Cu) = 0xCC;
            *P<s32>(spec + 0x20u) = 0;
            *P<s32>(spec + 0x24u) = 8;
            *P<s32>(spec + 0x28u) = 0;
            *P<u32>(spec + 0x2Cu) = arg4.a;
            *P<s32>(spec + 0x30u) = (s32)nm::addr::menu_effect_callback_addr;
            native::caw_list_opened(part, arg1, 0);
            native::gla_set_up_scroll_list(P<s32>(spec));
        }
        nm::page_input_delay() = 5;
        return;
    }

    // Skip to category arg1 in the text file and advance past its title.
    s32 file = *P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2));
    P<u8> cur = (u32)native::qcs_load_page_text_file(file) + 0xAu;

    for (s32 i = 0; i < arg1; ++i) {
        u8 ch;
        do {
            ch = *cur;
            cur += 1;
        } while (ch != 0u);
        u8 opt_count = *cur;
        cur += 3;
        for (s32 j = 0; j < (s32)opt_count; ++j) {
            do {
                cur += 1;
            } while (*cur != 0u);
            cur += 3;
        }
    }

    {
        u8 ch;
        do {
            ch = *cur;
            cur += 1;
        } while (ch != 0u);
    }

    // Entry counts, and the index of the current option among those matching the mode mask.
    s32 entry_count = *P<u8>(cur);
    s32 mode1_count = nm::view::PartColourPairView(cur).col_a();
    s32 other_count = nm::view::PartColourPairView(cur).col_b();
    cur += 3;

    const bool caw_token_selected = (arg2 != -1) && native::caw_is_part_token(part, (u8)(arg2 & 0xFF));
    s32 selected_idx = -1;
    if (caw_token_selected) {
        selected_idx = -2;
    } else if (arg2 < 0) {
        selected_idx = 0;
    } else if (entry_count != 0) {
        for (s32 k = 0; k < entry_count; ++k) {
            u8 entry_id = *cur;
            cur += 1;
            u8 ch;
            do {
                ch = *cur;
                cur += 1;
            } while (ch != 0u);
            selected_idx += ((arg3 & (s32)*cur) != 0) ? 1 : 0;
            cur += 2;
            if ((s32)entry_id == arg2) {
                break;
            }
        }
    }

    if (selected_idx == -1) {
        return;
    }

    // Count options hidden because they are locked or worn in another slot.
    s32 page_kind = nm::page_kind();
    s32 unlocked_count = native::maf_list_unlocked_items(4, (s32)(s16)(page_kind - 4), (s32)(arg4 + 0x4E0));
    nm::view::EditorStateView(arg4).unlocked_count() = unlocked_count;

    s32 total_rows = ((arg3 & 0xFF) == 1) ? mode1_count : other_count;
    s32 hidden_total = 0;
    s32 hidden_before = 0;

    auto choice_list_contains = [](P<u8> list_ptr, u8 target) -> bool {
        s32 end_addr = (s32)(list_ptr + 0x16);
        while (true) {
            u8 v = *list_ptr;
            if (v == 0u) {
                return false;
            }
            if (v == target) {
                return true;
            }
            list_ptr += 1;
            if ((s32)list_ptr >= end_addr) {
                return false;
            }
        }
    };

    for (s32 idx = 0; idx < total_rows; ++idx) {
        u8 item_id = 0u;
        u8 tag = 0u;
        cfg_part_option_id_and_tag(part, arg1, idx, arg3 & 0xFF, item_id, tag);
        s32 cur_unlocked = nm::view::EditorStateView(arg4).unlocked_count();
        bool hidden = false;
        for (s32 u = 0; u < cur_unlocked; ++u) {
            if ((s32)item_id == *P<s16>(arg4 + 0x4E0 + u * 2)) {
                hidden = true;
                break;
            }
        }
        if (!hidden) {
            if (choice_list_contains(nm::part_edit_upper_body_choice_list(), tag) ||
                choice_list_contains(nm::part_edit_ring_attire_choice_list(), tag)) {
                hidden = true;
            } else {
                P<u8> ent_list = nm::part_edit_entrance_attire_choice_list();
                for (s32 m = 0; m < 0x16; ++m) {
                    u8 v = *ent_list;
                    if (v == 0u) {
                        break;
                    }
                    if (v == tag) {
                        hidden = true;
                        break;
                    }
                    ent_list += 1;
                }
            }
        }
        if (hidden) {
            hidden_total += 1;
            if (idx < selected_idx) {
                hidden_before += 1;
            }
        }
    }

    // Scroll list parameters: visible count, geometry and starting selection.
    s32 visible_rows = total_rows - hidden_total;
    s32 caw_extra = native::caw_list_extra_count(part, arg1);
    s32 start_sel = caw_token_selected
        ? native::caw_selected_index_for_token(part, arg1, (u8)(arg2 & 0xFF), visible_rows)
        : (selected_idx - hidden_before);
    if (visible_rows + caw_extra > 0) {
        const u32 spec = nm::addr::scroll_list_items;
        *P<s32>(spec + 0x00u) = visible_rows + caw_extra;
        *P<s32>(spec + 0x04u) = 5;
        *P<s32>(spec + 0x08u) = 0x96;
        *P<s32>(spec + 0x0Cu) = 0x69;
        *P<s32>(spec + 0x10u) = 0x50;
        *P<s32>(spec + 0x14u) = 0x10;
        *P<s32>(spec + 0x18u) = start_sel;
        *P<s32>(spec + 0x1Cu) = 0xCC;
        *P<s32>(spec + 0x20u) = 0;
        *P<s32>(spec + 0x24u) = 8;
        *P<s32>(spec + 0x28u) = 0;
        *P<u32>(spec + 0x2Cu) = arg4.a;
        *P<s32>(spec + 0x30u) = (s32)nm::addr::menu_effect_callback_addr;
        native::caw_list_opened(part, arg1, visible_rows);
        native::gla_set_up_scroll_list(P<s32>(spec));
    }
    nm::page_input_delay() = 5;
}

// func_8012E778 (build_mall)
// Build the shop ("mall") page once the previous page's widgets are gone: backdrop, frame
// widgets gliding into place, the three category tabs with their slanted bars, the item
// name / price / money panels, the discount message and the shopkeeper pictures.
void cfg_build_mall(P<void> editor) {
    // Wait for old widgets, then set up the frame and backdrop.
    s32 ready = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (ready == 0) {
        return;
    }

    nm::view::EditorStateView(editor).edit_kind() = 6;
    native::htm_build_page_frame_widgets(0);
    native::cfg_make_backdrop_widget(0, 0, 0x4997, 0x4996);
    native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0x64, 0);
    native::gwm_menu_widget_command(0, 0, 0, 0, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x8000, -0x64, 0);

    // Current category and discount; glide the frame pieces in.
    s32 discount_tier = nm::view::EditorStateView(editor).mall_discount();
    s32 category = nm::ref<s8>(nm::addr::mall_tab_cursor);
    nm::mall_discount_percent() = (u8)(discount_tier * 0xA);
    native::ama_set_mall_category(category, (s32)editor);

    native::gwm_widget_glide_to(0, 4, 0xA, 0.0f, 68.0f, 0);
    native::gwm_widget_glide_to(0, 5, 0xA, 0.0f, 68.0f, 0);
    native::gwm_widget_glide_to(0, 6, 0xA, 0.0f, 208.0f, 0);
    native::gwm_widget_glide_to(0, 7, 0xA, 320.0f, 68.0f, 0);
    native::gwm_widget_scale_to(0, 4, 0xA, 320.0f, 140.0f, 0);
    native::gwm_widget_scale_to(0, 5, 0xA, 320.0f, 1.0f, 0);
    native::gwm_widget_scale_to(0, 6, 0xA, 320.0f, 1.0f, 0);
    native::gwm_widget_scale_to(0, 7, 0xA, 1.0f, 140.0f, 0);

    // Category tabs: bars and captions (created once).
    if (native::gwm_menu_widget_command(0, 0x17, 0x16, 0, 0, 0) == 0) {
        s32 bar_offsets[6]{};
        for (s32 i = 0; i < 6; ++i) {
            bar_offsets[i] = *P<s32>(nm::addr::mall_bar_offsets + (u32)(i * 4));
        }
        for (s32 i = 0; i < 3; ++i) {
            s32 outer_id = i + 0x17;
            s32 inner_id = i + 0x1D;
            s32 bx = bar_offsets[i * 2] + 0xA0;
            s32 by = bar_offsets[i * 2 + 1] + 0x3B;
            native::cfg_make_slanted_bar_widget(0, outer_id, bx, by, 1);
            native::cfg_make_slanted_bar_widget(0, inner_id, bx, by, 1);
            native::gwm_menu_widget_command(0, inner_id, 8, -0x01000000, 0, 0);
            native::gwm_widget_set_scale(0, inner_id, 0.95f, 0.8f, 0);
            native::gwm_menu_widget_command(0, outer_id, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, inner_id, 0x10, 0xA, 0, 0);
        }
        native::gla_make_picture_widget(0, 0x23, 0x46, 0x37, 0x4B, 0xF, 0x4A46, 0x4A45, -1, -1, 0);
        native::gla_make_picture_widget(0, 0x24, 0x82, 0x37, 0x4B, 0xF, 0x4A3E, 0x4A3D, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x25, 0xBE, 0x37, 0x4B, 0xF, 0x4A4A, 0x4A49, -1, 0x23, 0);
        native::gwm_menu_widget_command(0, 0x23, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x24, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x25, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x2D, 2, 0x1E, 0x35, 0);
        native::gwm_menu_widget_command(0, 0x2D, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x2E, 2, 0xE6, 0x35, 0);
        native::gwm_menu_widget_command(0, 0x2E, 0x10, 0xA, 0, 0);
    }

    // Tab colours and the initial highlight.
    for (s32 i = 0; i < 4; ++i) {
        s32 outer_col = (i == 0) ? -0xBFBFC0 : -0x5F5F60;
        s32 inner_col = (i == 0) ? -0x5F5F60 : -0xBFBFC0;
        native::gwm_menu_widget_command(0, i + 0x17, 8, outer_col, 0, 0);
        native::gwm_menu_widget_command(0, i + 0x1D, 8, inner_col, 0, 0);
    }

    native::gwm_menu_widget_command(0, 0x23, 0x19, 0, 0, 3);
    native::gwm_menu_widget_command(0, 0x23, 0x19, 1, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x3E8, 0);

    nm::mall_coin_still() = (nm::view::EditorStateView(editor).mall_discount() == 0) ? 1u : 0u;

    // Item, price and money widgets, plus the greeting or discount message (created once).
    if (native::gwm_menu_widget_command(1, 0, 0x16, 0, 0, 0) == 0) {
        u8 text_buf[0x40]{};
        native::gla_make_text_and_picture_widget(1, 0, 0x50, 0x50, 0xC, 0xA, (s32)nm::addr::text_item, 5, 0, 0, 0x64, 0xE, 0x4A14, 0x4A13, -1, -1);
        native::gla_make_picture_widget(1, 1, 0xA0, 0x50, 0x28, 0xE, 0x4A14, 0x4A13, -1, 0, 0);
        native::gla_make_picture_widget(1, 2, 0xA0, 0x50, 0x18, 0x10, 0x4AA8, 0x4AA7, -1, 0, 0);
        native::gwm_menu_widget_command(1, 2, 0xA, -0x1F4, 0, 0);
        native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 3);
        native::gwm_make_shaded_box_widget(1, 4, 0x69, 0xBA, 0x96, 0x23, (s32)nm::addr::mall_box_shades, -1, -1);
        native::gwm_menu_widget_command(1, 4, 0, 5, 0x64, 0);

        s32 money = nm::view::EditorStateView(editor).money();
        nm::mall_shown_money() = money;
        native::rom_format_money_host(money, text_buf);
        native::gla_make_text_and_picture_widget_host(1, 5, 0x109, 0x50, 0xC, 0xA, text_buf, 5, -0x14, 0, 0x64, 0xE, 0x4A10, 0x4A0F, -1, -1);
        native::gwm_menu_widget_command(1, 5, 0xA, 0x3E8, 0, 0);
        native::gla_make_picture_widget(1, 3, 0xD7, 0x50, 0x18, 0x10, 0x4AA8, 0x4AA7, -1, 5, 0);
        native::gwm_menu_widget_command(1, 3, 0xA, -0x3E8, 0, 0);
        native::gwm_menu_widget_command(1, 5, 0x10, 0xA, 0, 3);

        if (nm::mall_coin_still() == 0u) {
            native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)nm::addr::text_x_pct_d, (s32)nm::view::EditorStateView(editor).mall_discount(), 0);
            native::gwm_make_text_widget_host(1, 8, 0x11A, 0x30, 0xC, 0x10, text_buf, 5, -1, -1);
            native::gwm_menu_widget_command(1, 8, 0x10, 0xA, 0, 3);
        }
        if (nm::mall_coin_still() != 0u) {
            native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)nm::addr::text_hello_can_i_help_you_sir, 0, 0);
        } else {
            native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)nm::addr::text_all_items_at_pct2d_pct, (s32)nm::mall_discount_percent(), 0x25);
        }
        native::gwm_make_text_widget_host(1, 0xC, 0x69, 0xC2, 0xA, 0xE, text_buf, 5, -1, -1);
        native::gwm_menu_widget_command(1, 0xC, 8, -0x6A, 0, 0);
        native::gwm_menu_widget_command(1, 0xC, 0x10, 0xA, 0, 3);
    }

    // Shopkeeper pictures and page state.
    native::gla_make_picture_widget(1, 0xE, 0xDE, 0x82, 0x30, 0x30, 0x499B, 0x499A, -1, -1, 0);
    native::gla_make_picture_widget(1, 0xF, 0x10E, 0x82, 0x30, 0x30, 0x499D, 0x499A, -1, -1, 0);
    native::gla_make_picture_widget(1, 0x10, 0xDE, 0x82, 0x30, 0x30, 0x499F, 0x499E, -1, -1, 0);
    native::gla_make_picture_widget(1, 0x11, 0x10E, 0x82, 0x30, 0x30, 0x49A1, 0x499E, -1, -1, 0);

    P<s32> next_words(static_cast<u32>(nm::view::EditorStateView(editor).next_screen_words()));
    *next_words = -0xF;
    nm::ref<s8>(nm::addr::mall_question) = 0;
    nm::mall_page_step() = 0;
}

// func_80145994 (scroll_list_cursor_down)
// Move the scroll list cursor down one row. When the cursor passes the bottom of the window
// the list scrolls: a row widget from the ring is rebuilt as the new bottom row and all
// rows glide up. Returns 0 at the end of the list, otherwise the result of highlighting
// the new cursor row.
s32 cfg_scroll_list_cursor_down(void) {
    s32 items = nm::scroll_list_items();
    s32 cursor = nm::scroll_list_cursor();
    s32 can_move = (cursor < items - 1) ? 1 : 0;
    if (can_move == 0) {
        return 0;
    }

    // Un-highlight the old cursor row and move the cursor.
    s32 old_slot = scroll_list_ring_slot(cursor, nm::scroll_list_top(),
                                         nm::scroll_list_rows(), nm::scroll_list_ring_offset());
    u8 old_lock = *P<u8>(nm::addr::scroll_list_row_locks + (u32)old_slot);
    native::gwm_menu_widget_command(2, old_slot, 0x23, 0, (s32)old_lock, 1);

    s32 bottom = nm::scroll_list_bottom();
    s32 next_cursor = nm::scroll_list_cursor() + 1;
    nm::scroll_list_repeat_delay() = 4;
    nm::scroll_list_cursor() = next_cursor;

    s32 scrolled = 0;
    // Scroll while the cursor is below the window: recycle a row widget for the new bottom row.
    while ((bottom - 1) < next_cursor) {
        s32 next_bottom = bottom + 1;
        if (bottom >= nm::scroll_list_items() - 1) {
            break;
        }

        s32 new_top = nm::scroll_list_top() + 1;
        s32 ring_offset = nm::scroll_list_ring_offset();
        nm::scroll_list_bottom() = next_bottom;
        nm::scroll_list_top() = new_top;
        scrolled += 1;

        s32 slot = ring_offset - 1;
        if (slot < 0) {
            slot = nm::view::ScrollListConfigView(nm::addr::scroll_list_items).rows();
        }

        u32 builder_fn = nm::ref<u32>(nm::addr::scroll_list_row_builder);
        *P<s8>(nm::addr::scroll_list_row_locks + (u32)slot) = (s8)native::dispatch_scroll_list_row_builder(builder_fn, slot, next_bottom, nm::view::ScrollListConfigView(nm::addr::scroll_list_items).row_builder_arg());

        s32 cur_ring = nm::scroll_list_ring_offset();
        native::gwm_menu_widget_command(2, cur_ring, 0xF, 2, 0, 1);

        s32 list_rows = nm::view::ScrollListConfigView(nm::addr::scroll_list_items).rows();
        s32 scrolled_byte = scrolled & 0xFF;
        s32 row_step = nm::view::ScrollListConfigView(nm::addr::scroll_list_items).row_step();
        s32 base_y = nm::view::ScrollListConfigView(nm::addr::scroll_list_items).y();
        f32 pos_x = (f32)nm::view::ScrollListConfigView(nm::addr::scroll_list_items).x();
        s32 pos_x_i = LIFT_TRUNC_W_S(pos_x);
        s32 target_y_i = base_y + row_step * ((list_rows + scrolled_byte) - 1);
        f32 target_y = (f32)target_y_i;
        native::gwm_menu_widget_command(2, slot, 4, pos_x_i, LIFT_TRUNC_W_S(target_y), 1);
        native::gwm_menu_widget_command(2, slot, 0x10, 2, 0, 1);

        s32 slide_step = nm::view::ScrollListConfigView(nm::addr::scroll_list_items).row_step();
        s32 start_row = nm::scroll_list_ring_offset();
        s32 max_row = nm::view::ScrollListConfigView(nm::addr::scroll_list_items).rows();
        f32 glide_dy = (f32)(-slide_step) * (f32)scrolled_byte;

        if (max_row >= start_row) {
            s32 r = start_row;
            do {
                u8 lock = *P<u8>(nm::addr::scroll_list_row_locks + (u32)r);
                native::gwm_menu_widget_command(2, r, 0x23, 0, (s32)lock, 1);
                native::gwm_menu_widget_command(2, r, 0xA, -0x3E8, 0, 2);
                native::gwm_widget_glide_by(2, r, 4, 0.0f, glide_dy, 1);
                r += 1;
            } while (r <= nm::scroll_list_rows());
        }

        if (slot < nm::scroll_list_ring_offset()) {
            for (s32 r = 0; r <= slot; ++r) {
                u8 lock = *P<u8>(nm::addr::scroll_list_row_locks + (u32)r);
                native::gwm_menu_widget_command(2, r, 0x23, 0, (s32)lock, 1);
                native::gwm_menu_widget_command(2, r, 0xA, -0x3E8, 0, 2);
                native::gwm_widget_glide_by(2, r, 4, 0.0f, glide_dy, 1);
            }
        }

        s32 next_ring = nm::scroll_list_ring_offset() + 1;
        nm::scroll_list_ring_offset() = next_ring;
        if (nm::scroll_list_rows() < next_ring) {
            nm::scroll_list_ring_offset() = 0;
        }

        bottom = nm::scroll_list_bottom();
        next_cursor = nm::scroll_list_cursor();
    }

    // Highlight the row now under the cursor.
    s32 new_slot = scroll_list_ring_slot(nm::scroll_list_cursor(), nm::scroll_list_top(),
                                         nm::scroll_list_rows(), nm::scroll_list_ring_offset());
    u8 new_lock = *P<u8>(nm::addr::scroll_list_row_locks + (u32)new_slot);
    return native::gwm_menu_widget_command(2, new_slot, 0x23, 1, (s32)new_lock, 1);
}

// func_80116394 (draw_intro_layer_effect)
// Draw the effect belonging to one intro layer, selected by the low five bits of the layer's
// picture kind. `before` distinguishes the pass drawn before the main scene (most effects)
// from the pass after it (letterbox, lightning flash, pay-per-view calendar).
void cfg_draw_intro_layer_effect(P<P<void>> dl, P<void> layer, s32 before) {
    P<void> pic = nm::view::IntroLayerView(layer).picture();
    s32 kind = (s32)(nm::view::IntroPicDimView(pic).wa() & 0x1Fu);

    // Common prelude: render state and a full-screen quad textured with a 64x64 picture.
    auto emit_intro_header = [](u32& cur, u32 tex_addr) {
        emit_gfx(cur, 0xDE000000u, 0xF3780u);
        emit_gfx(cur, 0xDE000000u, 0xF3748u);
        emit_gfx(cur, 0xDE000000u, 0x12E248u);
        emit_gfx(cur, 0xFD500000u, tex_addr - 0x80000000u);
        emit_gfx(cur, 0xF5500000u, 0x07000000u);
        emit_gfx(cur, 0xE6000000u, 0u);
        emit_gfx(cur, 0xF3000000u, 0x073FF200u);
        emit_gfx(cur, 0xE7000000u, 0u);
        emit_gfx(cur, 0xF5400800u, 0u);
        emit_gfx(cur, 0xF2000000u, 0xFC0FCu);
        emit_gfx(cur, 0x02180000u, 0u);
        emit_gfx(cur, 0x02180002u, 0x07800000u);
        emit_gfx(cur, 0x02180004u, 0x3C0u);
        emit_gfx(cur, 0x02180006u, 0x078003C0u);
    };

    if (before != 0) {
        // Kinds 16-18 draw streamed full-screen frames directly; the rest dispatch to their drawers.
        switch (kind) {
        case 16:
        case 17: {
            s32 frame_mod = nm::front_end_frame_count() % 20;
            u32 tex_addr = (u32)native::files_ovlb_pic_load(frame_mod + 0xAB);
            if (tex_addr != 0u) {
                u32 cur = *P<u32>(dl.a);
                emit_intro_header(cur, tex_addr);
                u32 t_top = (kind == 0x10) ? 0x14u : 0xAu;
                u32 s_left = (kind == 0x10) ? 8u : 0x12u;
                u32 s_right = (kind == 0x10) ? 0x38u : 0x2Eu;
                u32 top_bits = t_top << 5;
                u32 bot_bits = 0x2Au << 5;
                u32 left_bits = s_left << 21;
                u32 right_bits = s_right << 21;
                emit_gfx(cur, 0x02140000u, top_bits | left_bits);
                emit_gfx(cur, 0x02140002u, top_bits | right_bits);
                emit_gfx(cur, 0x02140004u, bot_bits | left_bits);
                emit_gfx(cur, 0x02140006u, bot_bits | right_bits);
                emit_gfx(cur, 0x07000206u, 0x604u);
                emit_gfx(cur, 0xDE000000u, 0x12E360u);
                *P<u32>(dl.a) = cur;
            }
            native::files_ovlb_pic_load(((frame_mod + 1) % 20) + 0xAB);
            break;
        }
        case 18: {
            s32 loop_frame = nm::view::IntroLayerView(layer).loop_frame();
            if (loop_frame >= 0) {
                P<void> cur_pic = nm::view::IntroLayerView(layer).picture();
                u32 tex_addr = (u32)native::files_ovlb_pic_load((s32)*P<u16>(cur_pic) + loop_frame);
                if (tex_addr != 0u) {
                    u32 cur = *P<u32>(dl.a);
                    emit_intro_header(cur, tex_addr);
                    emit_gfx(cur, 0x02140000u, 0u);
                    emit_gfx(cur, 0x02140002u, 0x08000000u);
                    emit_gfx(cur, 0x02140004u, 0x800u);
                    emit_gfx(cur, 0x02140006u, 0x08000800u);
                    emit_gfx(cur, 0x07000206u, 0x604u);
                    emit_gfx(cur, 0xDE000000u, 0x12E360u);
                    *P<u32>(dl.a) = cur;
                }
                s32 loop_frame_2 = nm::view::IntroLayerView(layer).loop_frame();
                if (loop_frame_2 < 0x2E) {
                    P<void> cur_pic_2 = nm::view::IntroLayerView(layer).picture();
                    native::files_ovlb_pic_load((s32)*P<u16>(cur_pic_2) + loop_frame_2 + 1);
                }
            }
            break;
        }
        case 1:
            if (nm::view::IntroLayerView(layer).loop_frame() >= 0) {
                native::gea_draw_intro_picture_loop(dl, (s32)layer);
            }
            break;
        case 2:
            native::ama_draw_intro_static_tiles(dl);
            break;
        case 3:
            native::caa_draw_name_ticker(dl, (s32)layer);
            break;
        case 4:
            if (nm::view::IntroLayerView(layer).loop_frame() >= 0) {
                native::agm_draw_title_reveal(dl, (s32)layer);
            }
            break;
        case 5: {
            s32 layer_frame = nm::view::IntroLayerView(layer).frame();
            if (layer_frame >= 0x1000 && (layer_frame & 0xFF) >= 0xA) {
                native::ssd_draw_intro_featured_names(dl, (s32)layer);
            } else if (nm::view::IntroLayerView(layer).frame() >= 0) {
                native::htm_draw_intro_roster_roll(P<P<s32>>(dl.a), (s32)layer);
            }
            break;
        }
        case 6:
            native::rom_draw_intro_picture_echo(dl, (s32)layer);
            break;
        case 8:
            if (nm::view::IntroLayerView(layer).scale() != 0u) {
                native::cfg_draw_intro_picture_ring(dl, (s32)layer);
            }
            break;
        case 10:
            native::cfg_draw_intro_burning_logo(P<P<s32>>(dl.a), (s32)layer);
            break;
        case 12:
            native::htm_draw_intro_scrolling_bands(dl, (s32)layer);
            break;
        case 13:
            native::cfg_draw_intro_picture_flip(dl, (s32)layer);
            break;
        case 14:
            native::caa_draw_intro_stink_spiral(dl, (s32)layer);
            break;
        case 15:
            native::cfg_draw_rock_catchphrase(P<P<s32>>(dl.a), (s32)layer);
            break;
        }
    } else if (kind == 7) {
        native::caa_draw_intro_letterbox(dl);
    } else if (kind == 9) {
        native::htm_draw_intro_lightning_flash(P<P<s32>>(dl.a), (s32)layer);
    } else if (kind == 0xB) {
        native::maf_draw_intro_ppv_calendar(P<P<s32>>(dl.a), (s32)layer);
    }
}

// func_8000E784 (write_part_texture_commands)
// Write the texture set-up portion of a model part's display list: render mode (or a vertex
// cull range for the alternate pass), the colour-indexed texture load sized from the
// picture header, and a jump to the part's triangle commands. Returns the end address.
P<void> cfg_write_part_texture_commands(P<void> part, s32 arg1) {
    u32 picture = static_cast<u32>(nm::view::ModelPartView(part).picture());
    u32 dl = static_cast<u32>(nm::view::ModelPartView(part).commands());
    if (dl == 0u || picture == 0u) return P<void>(0u);
    u8 cms = nm::view::PartTexInfoView(picture).format();
    u8 cmt = nm::view::PartTexInfoView(picture).depth();
    u8 masks = nm::view::PartTexInfoView(picture).width();
    u8 maskt = nm::view::PartTexInfoView(picture).height();

    s16 tex_w = (s16)(1 << (masks & 31u));
    s16 tex_h = (s16)(1 << (maskt & 31u));
    nm::view::ModelPartView(part).texture_width() = tex_w;
    nm::view::ModelPartView(part).texture_height() = tex_h;

    // Normal pass sets geometry and combine modes; the alternate pass only culls.
    if ((arg1 << 16) == 0) {
        u16 tint_flag = nm::tint_flag();
        emit_gfx(dl, 0xD7000002u, 0xFFFFFFFFu);
        emit_gfx(dl, 0xE200001Cu, 0x0F0A7008u);
        bool has_flag6 = (nm::view::ModelPartView(part).flag_6() != 0u);
        if (tint_flag == 0u) {
            emit_gfx(dl, has_flag6 ? 0xFC15FE2Bu : 0xFC127E24u, 0xFFFFF3F9u);
            emit_gfx(dl, 0xE3000A01u, 0u);
        } else {
            emit_gfx(dl, has_flag6 ? 0xFC15FEA3u : 0xFC127EA3u, 0xF00FF23Fu);
            emit_gfx(dl, 0xE3000A01u, 0x100000u);
        }
    } else if (nm::view::ModelPartView(part).points() != 0 && nm::view::ModelPartView(part).point_count() < 9) {
        s32 first_pt = nm::view::ModelPartView(part).first_point();
        s32 pt_count = nm::view::ModelPartView(part).point_count();
        emit_gfx(dl, ((u32)(first_pt * 2) & 0xFFFFu) | 0x03000000u,
                 (u32)((first_pt + pt_count) * 2) & 0xFFFFu);
    }

    // Texture load, then branch to the triangles (or end the list when there are none).
    dl = emit_ci_texture_load(dl, static_cast<u32>(nm::view::ModelPartView(part).picture()), static_cast<u32>(nm::view::ModelPartView(part).palette()),
                              nm::view::ModelPartView(part).texture_width(), nm::view::ModelPartView(part).texture_height(), cms, cmt, masks, maskt);

    s32 tri_cmds = nm::view::ModelPartView(part).triangle_commands();
    if (tri_cmds != 0) {
        *P<u32>(dl) = 0xDE010000u;
        nm::view::GfxView(dl).w1_u() = (u32)tri_cmds - 0x80000000u;
    } else {
        *P<u32>(dl) = 0xDF000000u;
        nm::view::GfxView(dl).w1_u() = 0u;
    }
    return P<void>(dl);
}

// func_80031564 (al_raw16_pull)
// Audio pull stage for uncompressed 16-bit samples (alRaw16Pull). Emits the audio commands
// that load `count` samples from the wave table into the output buffer, following the loop
// points when the voice loops and zero-filling past the end of the wave. Returns the
// advanced command pointer. (The filter record's fields are accessed through an unrelated
// view class; the offsets are those of the raw-load filter.)
// Host-output-offset variant of cfg_al_raw16_pull.
s32 cfg_al_raw16_pull_host(P<void> filter, s16& outp, s32 count, s32 commands) {
    u32 cmd = static_cast<u32>(commands);
    s32 left = count;
    if (left == 0) {
        return (s32)cmd;
    }

    // Current sample position, loop end and the callback that fetches sample data.
    s32 sample = nm::view::WrestlerView(filter).move_tally_index();
    u32 loop_end = static_cast<u32>(nm::view::WrestlerView(filter).prev_phase());
    s32 reaches_loop = (loop_end < (u32)(left + sample)) ? 1 : 0;

    auto invoke_dma = [&](s32 src, s32 nbytes) -> s32 {
        u32 dma_fn = static_cast<u32>(nm::view::WrestlerView(filter).team_partner_slot());
        return native::dispatch_al_dma_callback(dma_fn, src, nbytes, nm::view::WrestlerView(filter).team_man_slot());
    };

    // Looping voice that reaches its loop end: load up to the loop, then whole loop passes.
    if (reaches_loop != 0 &&
        nm::view::WrestlerView(filter).travel_angle() != 0) {
        s32 chunk = (s32)(loop_end - (u32)sample);
        s32 align_off = 0;
        if (chunk > 0) {
            s32 nbytes = chunk * 2;
            s32 dma_addr = invoke_dma(nm::view::WrestlerView(filter).contact_44(), nbytes);
            align_off = dma_addr & 7;
            s32 aligned_len = nbytes + align_off;
            u16 out_val = static_cast<u16>(outp);
            nm::view::GfxView(cmd)[0].w1() = (aligned_len - ((aligned_len & 7) - 8)) & 0xFFFF;
            nm::view::GfxView(cmd).w0() = (s32)((u32)out_val | 0x08000000u);
            nm::view::GfxView(cmd)[1].w0() = 0x04000000;
            nm::view::GfxView(cmd)[1].w1() = dma_addr - align_off;
            cmd += 0x10u;
        }

        outp = static_cast<s16>(static_cast<u16>(outp) + static_cast<u32>(align_off));
        P<s32> table = *P<P<s32>>(filter + 0x28);
        s32 loop_start = nm::view::WrestlerView(filter).prev_state();
        nm::view::WrestlerView(filter).move_tally_index() = loop_start;
        nm::view::WrestlerView(filter).contact_44() = *P<s32>(table) + loop_start * 2;

        s32 dmem_pos = static_cast<s32>(outp);
        if (chunk < left) {
            while (true) {
                s32 loop_count = nm::view::WrestlerView(filter).travel_angle();
                dmem_pos += chunk * 2;
                left -= chunk;
                if (loop_count != -1 && loop_count != 0) {
                    nm::view::WrestlerView(filter).travel_angle() = loop_count - 1;
                }

                u32 loop_span = static_cast<u32>(nm::view::WrestlerView(filter).prev_phase()) - (u32)nm::view::WrestlerView(filter).prev_state();
                s32 fits = ((u32)left < loop_span) ? 1 : 0;
                chunk = (fits != 0) ? left : (s32)loop_span;

                s32 nbytes = chunk * 2;
                s32 dma_addr = invoke_dma(nm::view::WrestlerView(filter).contact_44(), nbytes);
                s32 src_align = dma_addr & 7;
                s32 dst_rem = dmem_pos & 7;
                s32 dst_pad = (dst_rem != 0) ? (8 - dst_rem) : 0;

                s32 aligned_len = nbytes + src_align;
                nm::view::GfxView(cmd).w0() = ((dmem_pos + dst_pad) & 0xFFFF) | 0x08000000;
                nm::view::GfxView(cmd)[0].w1() = (aligned_len - ((aligned_len & 7) - 8)) & 0xFFFF;
                nm::view::GfxView(cmd)[1].w0() = 0x04000000;
                nm::view::GfxView(cmd)[1].w1() = dma_addr - src_align;
                cmd += 0x10u;

                if (src_align != 0 || dst_pad != 0) {
                    nm::view::GfxView(cmd).w0() = (((dmem_pos + src_align) + dst_pad) & 0xFFFFFF) | 0x0A000000;
                    nm::view::GfxView(cmd)[0].w1() = (dmem_pos << 16) | ((chunk * 2) & 0xFFFF);
                    cmd += 8u;
                }

                if (chunk < left) {
                    continue;
                }
                break;
            }
        }

        nm::view::WrestlerView(filter).move_tally_index() = nm::view::WrestlerView(filter).move_tally_index() + left;
        s32 new_mem_in = nm::view::WrestlerView(filter).contact_44() + left * 2;
        nm::view::WrestlerView(filter).contact_44() = new_mem_in;
        return (s32)cmd;
    }

    // Non-looping (or loop not reached): load what the wave still has and clear the rest.
    P<s32> table = *P<P<s32>>(filter + 0x28);
    s32 mem_in = nm::view::WrestlerView(filter).contact_44();
    s32 left_bytes = left * 2;
    s32 end_mem = mem_in + left_bytes;

    s32 wave_end = *P<s32>(table) + nm::view::ALWaveTableView(table).len();
    s32 over_raw = end_mem - wave_end;
    s32 zero_bytes = over_raw & ((~over_raw) >> 31);
    if (left_bytes < zero_bytes) {
        zero_bytes = left_bytes;
    }

    s32 has_data = (zero_bytes < left_bytes) ? 1 : 0;
    if (has_data == 0) {
        nm::view::WrestlerView(filter).contact_44() = end_mem;
    } else {
        s32 load_bytes = left_bytes - zero_bytes;
        s32 align_off = 0;
        if (left > 0) {
            s32 dma_addr = invoke_dma(mem_in, load_bytes);
            align_off = dma_addr & 7;
            s32 aligned_len = load_bytes + align_off;
            u32 cmd0 = cmd;
            u32 cmd1 = cmd + 8u;
            cmd = cmd1 + 8u;
            u16 out_val = static_cast<u16>(outp);
            nm::view::GfxView(cmd0).w1() = (aligned_len - ((aligned_len & 7) - 8)) & 0xFFFF;
            nm::view::GfxView(cmd0).w0() = (s32)((u32)out_val | 0x08000000u);
            *P<s32>(cmd1) = 0x04000000;
            nm::view::AcmdView(cmd1).w1() = dma_addr - align_off;
        }
        outp = static_cast<s16>(static_cast<u16>(outp) + static_cast<u32>(align_off));
        nm::view::WrestlerView(filter).move_tally_index() = nm::view::WrestlerView(filter).move_tally_index() + left;
        nm::view::WrestlerView(filter).contact_44() = nm::view::WrestlerView(filter).contact_44() + left * 2;
    }

    if (zero_bytes != 0) {
        s32 valid_bytes = left * 2 - zero_bytes;
        u32 clear_cmd = cmd;
        cmd += 8u;
        s32 out_s16 = static_cast<s32>(outp);
        nm::view::GfxView(clear_cmd).w1() = zero_bytes;
        nm::view::GfxView(clear_cmd).w0() = (((valid_bytes & ((~valid_bytes) >> 31)) + out_s16) & 0xFFFFFF) | 0x02000000;
    }
    return (s32)cmd;
}

s32 cfg_al_raw16_pull(P<void> filter, P<u16> out, s32 count, P<void> commands) {
    if (count == 0) {
        return static_cast<s32>(commands.a);
    }
    s16 outp = static_cast<s16>(*out);
    s32 res = cfg_al_raw16_pull_host(filter, outp, count, static_cast<s32>(commands.a));
    *out = static_cast<u16>(outp);
    return res;
}

// func_801189A8 (draw_frame_panel_picture)
// Draw the five pictures of the frame panel (three wide captions and two small icons) as
// textured quads at their table positions. The picture matching `kind` and the two icons
// are drawn at full brightness, the others at half.
void cfg_draw_frame_panel_picture(P<s32> display_list, s32 kind) {
    u32 dl = (u32)*display_list;
    emit_gfx(dl, 0xDE000000u, 0x14A3B8u);

    // One picture per iteration: brightness, texture load, quad corners and texture coordinates.
    for (s32 i = 0; i < 5; ++i) {
        u16 text_id = *P<u16>(nm::addr::frame_panel_picture_texts + (u32)(i * 2));
        const nm::PictureData pd = native::menu_text_picture_data_native((s32)text_id);
        if (pd.picture != 0) {
            s32 prim_col = 0x80;
            if (kind >= 0) {
                s32 ge3 = (i >= 3) ? 1 : 0;
                if (i == kind || ge3 != 0) {
                    prim_col = 0xFF;
                }
            }
            emit_gfx(dl, 0xFA000000u, (u32)prim_col);
            emit_gfx(dl, 0xFD100000u, (u32)pd.palette);
            emit_gfx(dl, 0xE8000000u, 0u);
            emit_gfx(dl, 0xF5000100u, 0x07000000u);
            emit_gfx(dl, 0xE6000000u, 0u);
            emit_gfx(dl, 0xF0000000u, 0x0703C000u);
            emit_gfx(dl, 0xE7000000u, 0u);

            s32 pitch = (i < 3) ? 0x80 : 0x10;
            s32 height = (i < 3) ? 0x20 : 0x10;

            emit_gfx(dl, 0xFD500000u, (u32)pd.pixels);
            emit_gfx(dl, 0xF5500000u, 0x07080200u);
            emit_gfx(dl, 0xE6000000u, 0u);

            s32 row_words = (pitch < 0 ? pitch + 0xF : pitch) >> 4;
            s32 dxt_num = (row_words > 0) ? (row_words + 0x7FF) : 0x800;
            s32 last_texel = (s32)((u32)(pitch * height) >> 2) - 1;
            if (last_texel >= 0x800) {
                last_texel = 0x7FF;
            }
            s32 dxt = (row_words > 0 ? LIFT_DIV(dxt_num, row_words) : dxt_num) & 0xFFF;
            u32 load_block_w1 = ((u32)(last_texel & 0xFFF) << 12) | 0x07000000u;
            emit_gfx(dl, 0xF3000000u, load_block_w1 | (u32)dxt);
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, ((u32)pitch << 5) | 0xF5400000u, 0x80200u);
            emit_gfx(dl, 0xF2000000u,
                     ((((u32)((pitch - 1) * 4) & 0xFFFu) << 12) | ((u32)((height - 1) * 4) & 0xFFFu)));
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, 0x01004008u, nm::addr::menu_frame_quad_vertices);

            u32 panel_rec = nm::addr::frame_panel_records + (u32)(i * 8);
            u32 tex_b = (i < 3) ? nm::addr::frame_panel_wide_texcoord_b : nm::addr::frame_panel_small_texcoord_b;
            u32 tex_a = (i < 3) ? nm::addr::frame_panel_wide_texcoord_a : nm::addr::frame_panel_small_texcoord_a;

            auto pack_xy = [](s16 x, s16 y) -> u32 {
                return ((u32)((s32)x << 18) >> 16) | (u32)((s32)y << 18);
            };
            auto pack_st = [](s16 s, s16 t) -> u32 {
                return ((u32)((s32)s << 21) >> 16) | (u32)((s32)t << 21);
            };

            s16 y0 = *P<s16>(panel_rec);
            s16 left = nm::view::FramePanelRecView(panel_rec).x();
            s16 y1 = nm::view::FramePanelRecView(panel_rec).y();
            s16 right = nm::view::FramePanelRecView(panel_rec).w();
            emit_gfx(dl, 0x02180000u, pack_xy(left, y0));
            emit_gfx(dl, 0x02180002u, pack_xy(left, y1));
            emit_gfx(dl, 0x02180004u, pack_xy(right, y0));
            emit_gfx(dl, 0x02180006u, pack_xy(right, y1));

            s16 t0 = *P<s16>(tex_a);
            s16 s0 = *P<s16>(tex_b - 2u);
            s16 t1 = *P<s16>(tex_b);
            s16 s1 = nm::view::FramePanelRecView(tex_b).x();
            emit_gfx(dl, 0x02140000u, pack_st(s0, t0));
            emit_gfx(dl, 0x02140002u, pack_st(s0, t1));
            emit_gfx(dl, 0x02140004u, pack_st(s1, t0));
            emit_gfx(dl, 0x02140006u, pack_st(s1, t1));
            emit_gfx(dl, 0x07000206u, 0x604u);
        }
    }

    *display_list = (s32)dl;
}

// func_8000D688 (set_entry_picture)
// Load a texture file and its palette into an entry record (allocating both from the heap,
// converting the palette to greyscale when that mode is on) and build the small display
// list that binds them, honouring the current screen tint. Zero ids are ignored.
void cfg_set_entry_picture(P<void> entry, s32 texture, s32 palette) {
    if ((texture << 16) == 0 || (palette << 16) == 0) {
        return;
    }

    // Read the texture and palette files.
    s32 tex_id = texture & 0xFFFF;
    s32 tex_size = native::files_info_native(static_cast<u32>(tex_id)).size;
    nm::view::OSViContextView(entry).frame_buffer() = tex_size;
    s32 tex_buf = static_cast<s32>(native::mem_heap_alloc(tex_size).a);
    nm::view::OSViContextView(entry).control() = tex_buf;
    native::files_read_native(tex_id, tex_buf);

    s32 pal_id = palette & 0xFFFF;
    s32 pal_size = native::files_info_native(static_cast<u32>(pal_id)).size;
    s32 pal_buf = static_cast<s32>(native::mem_heap_alloc(pal_size).a);
    nm::view::OSViContextView(entry).message_queue() = pal_buf;
    native::files_read_native(pal_id, pal_buf);

    if (nm::greyscale_mode() == 1u) {
        native::agm_palette_to_greyscale(P<u16>(nm::view::OSViContextView(entry).message_queue()), (pal_size / 2) & 0xFFFF);
    }

    // Build the binding display list from the picture header.
    u32 dl = (u32)native::eng_alloc_pool_commands(0, 0x18);
    u32 pic_addr = static_cast<u32>(nm::view::OSViContextView(entry).control());
    u16 tint_flag = nm::tint_flag();
    nm::view::OSViContextView(entry).mode() = P<void>(dl);
    u8 cms = nm::view::PartTexInfoView(pic_addr).format();
    u8 cmt = nm::view::PartTexInfoView(pic_addr).depth();
    u8 masks = nm::view::PartTexInfoView(pic_addr).width();
    u8 maskt = nm::view::PartTexInfoView(pic_addr).height();
    nm::view::OSViContextView(entry).state() = (s16)(1 << (masks & 31u));
    nm::view::OSViContextView(entry).retrace_count() = (s16)(1 << (maskt & 31u));

    emit_gfx(dl, 0xE200001Cu, 0x0F0A7008u);
    if (tint_flag == 0u) {
        emit_gfx(dl, 0xFC15FE2Bu, 0xFFFFF3F9u);
        emit_gfx(dl, 0xE3000A01u, 0u);
    } else {
        emit_gfx(dl, 0xFC15FEA3u, 0xF00FF23Fu);
        emit_gfx(dl, 0xE3000A01u, 0x100000u);
    }

    dl = emit_ci_texture_load(dl, static_cast<u32>(nm::view::OSViContextView(entry).control()), static_cast<u32>(nm::view::OSViContextView(entry).message_queue()),
                              static_cast<s16>(nm::view::OSViContextView(entry).state()), static_cast<s16>(nm::view::OSViContextView(entry).retrace_count()), cms, cmt, masks, maskt);
    emit_gfx(dl, 0xDF000000u, 0u);
}

// func_80031120 (al_adpcm_pull)
// Audio pull stage for ADPCM samples (alAdpcmPull). Emits the code-book load and the decode
// commands for `arg2` samples, restarting at the loop start as many times as needed for
// looping voices and clearing the output past the end of the wave. Returns the advanced
// command pointer.
// Host-output-offset variant of cfg_al_adpcm_pull.
s32 cfg_al_adpcm_pull_host(P<void> filter, s16& outp, s32 count, s32 commands) {
    u32 cmd = static_cast<u32>(commands);
    s32 remaining = count;
    if (remaining == 0) {
        return static_cast<s32>(cmd);
    }

    // Load the code book and work out how many 9-byte frames this request needs.
    *P<s32>(cmd) = (nm::view::ALLoadFilterView(filter).book_size() & 0xFFFFFF) | 0x0B000000;
    u32 table = static_cast<u32>(P<void>(nm::view::ALLoadFilterView(filter).table()).a);
    nm::view::GfxView(cmd).w1() = (nm::view::ALWaveTableView(table).adpcm_book() + 8) & 0x1FFFFFFF;
    cmd += 8u;

    s32 sample = nm::view::ALLoadFilterView(filter).sample();
    u32 loop_end = nm::view::ALLoadFilterView(filter).loop_end();
    bool looping = (loop_end < (u32)(remaining + sample)) && (nm::view::ALLoadFilterView(filter).loop_count() != 0);
    s32 chunk = looping ? (s32)(loop_end - (u32)sample) : remaining;

    s32 last_sample = nm::view::ALLoadFilterView(filter).last_sample();
    s32 cached_tail = (last_sample != 0) ? (0x10 - last_sample) : 0;

    s32 need_raw = chunk - cached_tail;
    s32 need = need_raw & ((~need_raw) >> 31);
    s32 frames = (need + 0xF) >> 4;
    s32 bytes = frames * 9;

    // Looping: decode to the loop end, then decode loop passes into a scratch area and copy.
    if (looping) {
        s32 out_addr = static_cast<s32>(outp);
        s32 first = nm::view::ALLoadFilterView(filter).first();
        u32 cur_cmd = (u32)native::ama_al_decode_chunk((s32)cmd, (s32)filter, need, bytes, out_addr, 0, first);

        s32 ls = nm::view::ALLoadFilterView(filter).last_sample();
        u32 cur_out = static_cast<u16>(outp);
        outp = static_cast<s16>(ls != 0 ? (cur_out + (u32)(ls * 2)) : (cur_out + 0x20u));

        s32 loop_start = nm::view::ALLoadFilterView(filter).loop_start();
        nm::view::ALLoadFilterView(filter).last_sample() = loop_start & 0xF;
        u32 table2 = static_cast<u32>(P<void>(nm::view::ALLoadFilterView(filter).table()).a);
        nm::view::ALLoadFilterView(filter).sample() = loop_start;
        nm::view::ALLoadFilterView(filter).mem_in() = *P<s32>(table2) + ((s32)(((u32)loop_start >> 4) + 1u) * 9);

        s32 dst_pos = static_cast<s32>(outp);
        if (chunk < remaining) {
            do {
                s32 decode_scratch_buf = (dst_pos + ((frames + 1) << 5)) & ~0x1F;
                dst_pos += chunk * 2;
                s32 lc = nm::view::ALLoadFilterView(filter).loop_count();
                remaining -= chunk;
                if (lc != -1 && lc != 0) {
                    nm::view::ALLoadFilterView(filter).loop_count() = lc - 1;
                }

                u32 loop_span = nm::view::ALLoadFilterView(filter).loop_end() - (u32)nm::view::ALLoadFilterView(filter).loop_start();
                chunk = ((u32)remaining < loop_span) ? remaining : (s32)loop_span;

                s32 sub_raw = chunk + (nm::view::ALLoadFilterView(filter).last_sample() - 0x10);
                s32 sub_need = sub_raw & ((~sub_raw) >> 31);
                frames = (sub_need + 0xF) >> 4;
                s32 sub_bytes = frames * 9;
                s32 flags = nm::view::ALLoadFilterView(filter).first() | 2;
                cur_cmd = (u32)native::ama_al_decode_chunk((s32)cur_cmd, (s32)filter, sub_need, sub_bytes, static_cast<u16>((s32)(s16)decode_scratch_buf), 0, flags);

                s32 cur_ls = nm::view::ALLoadFilterView(filter).last_sample();
                nm::view::GfxView(cur_cmd).w1() = (dst_pos << 16) | ((chunk * 2) & 0xFFFF);
                *P<s32>(cur_cmd) = ((decode_scratch_buf + cur_ls * 2) & 0xFFFFFF) | 0x0A000000;
                cur_cmd += 8u;
            } while (chunk < remaining);
        }

        nm::view::ALLoadFilterView(filter).sample() = nm::view::ALLoadFilterView(filter).sample() + remaining;
        nm::view::ALLoadFilterView(filter).last_sample() = (remaining + nm::view::ALLoadFilterView(filter).last_sample()) & 0xF;
        nm::view::ALLoadFilterView(filter).mem_in() = nm::view::ALLoadFilterView(filter).mem_in() + frames * 9;
        return static_cast<s32>(cur_cmd);
    }

    // Not looping: decode what the wave still has and zero the remainder.
    u32 table3 = static_cast<u32>(P<void>(nm::view::ALLoadFilterView(filter).table()).a);
    s32 mem_in = nm::view::ALLoadFilterView(filter).mem_in();
    s32 wave_end = *P<s32>(table3) + nm::view::ALWaveTableView(table3).len();
    s32 over_raw = (mem_in + bytes) - wave_end;
    s32 over_mask = (~over_raw) >> 31;
    s32 over_bytes = over_raw & over_mask;
    s32 decoded_samples = frames * 0x10;
    s32 zero_samples = (over_bytes / 9) * 0x10;
    s32 total_avail = decoded_samples + cached_tail;
    if (total_avail < zero_samples) {
        zero_samples = total_avail;
    }
    s32 load_bytes = bytes - over_bytes;

    bool decoded_any = false;
    if ((zero_samples - (zero_samples & 0xF)) < remaining) {
        s32 out_addr = static_cast<s32>(outp);
        s32 first = nm::view::ALLoadFilterView(filter).first();
        s32 decode_count = decoded_samples - zero_samples;
        cmd = (u32)native::ama_al_decode_chunk((s32)cmd, (s32)filter, decode_count, load_bytes, out_addr, 0, first);
        decoded_any = true;

        s32 ls = nm::view::ALLoadFilterView(filter).last_sample();
        u32 cur_out = static_cast<u16>(outp);
        outp = static_cast<s16>(ls != 0 ? (cur_out + (u32)(ls * 2)) : (cur_out + 0x20u));

        nm::view::ALLoadFilterView(filter).sample() = nm::view::ALLoadFilterView(filter).sample() + remaining;
        nm::view::ALLoadFilterView(filter).last_sample() = (remaining + nm::view::ALLoadFilterView(filter).last_sample()) & 0xF;
        nm::view::ALLoadFilterView(filter).mem_in() = nm::view::ALLoadFilterView(filter).mem_in() + frames * 9;
    } else {
        nm::view::ALLoadFilterView(filter).last_sample() = 0;
        nm::view::ALLoadFilterView(filter).mem_in() = nm::view::ALLoadFilterView(filter).mem_in() + frames * 9;
    }

    if (zero_samples != 0) {
        nm::view::ALLoadFilterView(filter).last_sample() = 0;
        s32 clear_off = decoded_any ? (((cached_tail + decoded_samples) - zero_samples) * 2) : 0;
        nm::view::GfxView(cmd).w1() = zero_samples * 2;
        *P<s32>(cmd) = ((clear_off + static_cast<s32>(outp)) & 0xFFFFFF) | 0x02000000;
        cmd += 8u;
    }
    return static_cast<s32>(cmd);
}

s32 cfg_al_adpcm_pull(P<void> filter, P<s16> arg1, s32 arg2, P<void> arg4) {
    if (arg2 == 0) {
        return static_cast<s32>(arg4.a);
    }
    s16 outp = *arg1;
    s32 res = cfg_al_adpcm_pull_host(filter, outp, arg2, static_cast<s32>(arg4.a));
    *arg1 = outp;
    return res;
}

// func_8010CED4 (move_categories_page_enter)
// Open the move categories page of the editor: slide in the page box, show the tab bars,
// build the ten category name rows and the cursor frame at the remembered category, start
// the move preview for that category, and switch the arena and edit camera on. View-only
// mode (edit mode below 2) dims the edit prompt.
void cfg_move_categories_page_enter(P<void> editor) {
    // Page box and the shared tab / button widgets.
    native::brc_flip_widget_pool();
    nm::page_list_last_widget() = 9;
    nm::page_list_widget() = 0;
    nm::parameter_points_left() = 0xA;

    native::qcs_show_page_box(0);
    native::hfs_glide_page_box_to(0, 0x50, 0x140, 0x7F);

    if (native::gwm_menu_widget_command(0, 0x2F, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x2F, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x4C, 0xF, 5, 0, 0);
    }

    if (native::gwm_menu_widget_command(0, 0x17, 0x16, 0, 0, 0) == 0) {
        for (s32 i = 0; i < 6; ++i) {
            native::gwm_menu_widget_command(0, i + 0x17, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, i + 0x1D, 0x10, 0xA, 0, 0);
        }
        native::gwm_menu_widget_command(0, 0x23, 0x10, 0xA, 0, 3);
        native::gwm_menu_widget_command(0, 0x2D, 2, 0x1E, 0x35, 0);
        native::gwm_menu_widget_command(0, 0x2D, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x2E, 2, 0x122, 0x41, 0);
        native::gwm_menu_widget_command(0, 0x2E, 0x10, 0xA, 0, 0);
    }

    if (nm::view::EditorStateView(editor).edit_kind() != 7) {
        if (native::gwm_menu_widget_command(0, 0x2B, 0x16, 0, 0, 0) == 0) {
            native::gwm_menu_widget_command(0, 0x2B, 2, 0xFA, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x2B, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, 0x33, 2, 0x116, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x33, 0x10, 0xA, 0, 0);
        }
    }

    if (native::gwm_menu_widget_command(0, 0x36, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x36, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x35, 0xF, 5, 0, 0);
    }

    // Ten category rows.
    static constexpr u32 kCategoryTexts[10] = {
        nm::addr::mode_label_0, nm::addr::mode_label_1, nm::addr::mode_label_2, nm::addr::mode_label_3, nm::addr::mode_label_4,
        nm::addr::mode_label_5, nm::addr::mode_label_6, nm::addr::mode_label_7, nm::addr::mode_label_8, nm::addr::mode_label_9,
    };
    for (s32 idx = 0; idx < 10; ++idx) {
        s32 y = 0x5A + idx * 0xA;
        s32 parent = (idx == 0) ? -1 : 0;
        native::gla_make_text_and_picture_widget(1, idx, 0x5A, y, 0xC, 0xA, (s32)kCategoryTexts[idx], 5, 0, 1, 0x5F, 4, 0x4A10, 0x4A0F, -1, parent);
    }

    native::gwm_menu_widget_command(1, nm::page_list_widget(), 0x10, 0xA, 0, 3);

    // Tab colours, with the third tab active.
    for (s32 j = 0; j < 6; ++j) {
        s32 outer_col = (j == 2) ? -0xBFBFC0 : -0x5F5F60;
        s32 inner_col = (j == 2) ? -0x5F5F60 : -0xBFBFC0;
        native::gwm_menu_widget_command(0, j + 0x17, 8, outer_col, 0, 0);
        native::gwm_menu_widget_command(0, j + 0x1D, 8, inner_col, 0, 0);
    }

    native::gwm_menu_widget_command(0, 0x23, 0x19, 0, 0, 3);
    native::gwm_menu_widget_command(0, 0x25, 0x19, 1, 0, 0);

    // Cursor frame at the current category and the preview for it.
    u32 page_ptr = static_cast<u32>(nm::view::EditorStateView(editor).page());
    f32 cursor_y_f = ((f32)nm::view::EditorPageView(page_ptr).cursor() * 10.0f) + 91.0f;
    s32 cursor_y = LIFT_TRUNC_W_S(cursor_y_f);
    native::gla_make_picture_widget(0, 0xA, 0x5A, cursor_y, 0x64, 0x1E, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    u32 page_ptr_2 = static_cast<u32>(nm::view::EditorStateView(editor).page());
    s32 category = nm::view::EditorPageView(page_ptr_2).cursor();
    native::gla_set_up_move_preview(category, 0, 0, (s32)editor);

    // Page state, arena, camera and view-only handling.
    P<s32> next_words(static_cast<u32>(nm::view::EditorStateView(editor).next_screen_words()));
    nm::page_input_delay() = 0xA;
    *next_words = -0x10;
    native::scene_show_arena(1);
    native::cam_set_edit_mode(1);
    native::cam_update_edit();

    s32 view_only = (nm::view::EditorStateView(editor).edit_mode() < 2u) ? 1 : 0;
    nm::editor_view_only() = (s8)view_only;
    s32 cmd = (view_only != 0) ? 0x13 : 0x12;
    s32 cmd_arg = (view_only != 0) ? 0xA : 5;
    native::gwm_menu_widget_command(0, 0x4A, cmd, cmd_arg, 0, 0);

    for (s32 k = 0; k < 4; ++k) {
        native::wh_mark_slot_loaded(k);
    }
}

// func_80026888 (run_game_loop)
// Top-level game loop. Starts graphics, sound, controllers and the file table, then loops
// forever: load the common overlay and, depending on the route flags, load and run the match,
// menu and editor overlays (each with its venue mode); unless the flags skip it, the final
// stage stops sounds, waits for the graphics thread and runs the default overlay.
void cfg_run_game_loop(void) {
    native::bootstrap_arcade_data();
    native::ama_start_graphics();
    native::gea_start_sound_system();
    native::ctrl_init_controllers();
    native::hfs_load_file_table();

    nm::game_loop_route_flags() = 0;
    nm::venue_mode() = 0u;

    // Helpers: load an overlay from its nine-word descriptor, call its entry, or both.
    auto load_desc = [&](u32 base) {
        s32 w[9];
        for (u32 i = 0; i < 9u; ++i) {
            w[i] = *P<s32>(base + i * 4u);
        }
        native::hooks_load_overlay(static_cast<s32>(w[0]), static_cast<s32>(w[1]), static_cast<s32>(w[2]), static_cast<s32>(w[3]), static_cast<s32>(w[4]), static_cast<s32>(w[5]), static_cast<s32>(w[6]), static_cast<s32>(w[7]), static_cast<s32>(w[8]));
    };

    auto call_desc = [&](u32 base) {
        s32 w[9];
        for (u32 i = 0; i < 9u; ++i) {
            w[i] = *P<s32>(base + i * 4u);
        }
        native::ovl_call_overlay_entry(static_cast<s32>(w[0]), static_cast<s32>(w[1]), static_cast<s32>(w[2]), static_cast<s32>(w[3]));
    };

    auto load_and_run = [&](u32 base, s8 venue_mode, bool set_v0_to_venue) {
        s32 w[9];
        for (u32 i = 0; i < 9u; ++i) {
            w[i] = *P<s32>(base + i * 4u);
        }
        nm::venue_mode() = static_cast<u8>(venue_mode);
        native::hooks_load_overlay(static_cast<s32>(w[0]), static_cast<s32>(w[1]), static_cast<s32>(w[2]), static_cast<s32>(w[3]), static_cast<s32>(w[4]), static_cast<s32>(w[5]), static_cast<s32>(w[6]), static_cast<s32>(w[7]), static_cast<s32>(w[8]));
        call_desc(base);
    };

    // One pass of the route per iteration.
    bool hiac_direct_booted = false;
    for (;;) {
        load_desc(nm::addr::overlay_desc_common);

        if (!hiac_direct_booted && native::hiac_direct_boot_prepare()) {
            hiac_direct_booted = true;
        } else {
            if ((nm::game_loop_route_flags() & 1) == 0) {
                load_and_run(nm::addr::overlay_desc_match, 3, true);
            }
            if ((nm::game_loop_route_flags() & 8) == 0) {
                load_and_run(nm::addr::overlay_desc_menu, 0, false);
            }
            if ((nm::game_loop_route_flags() & 0x40) != 0) {
                load_and_run(nm::addr::overlay_desc_editor, 2, true);
            }
            s32 skip_match = nm::game_loop_route_flags() & 2;
            if (skip_match != 0) {
                continue;
            }
        }

        nm::venue_mode() = 1u;
        native::sls_stop_all_sounds_over(3, 0);
        native::misc_wait_for_graphics_thread();
        native::util_set_rom_read_piece_size(1);
        load_desc(nm::addr::model_desc_default_head);
        call_desc(nm::addr::model_desc_default_head);
    }
}

// func_80126904 (draw_two_sides_row)
// Draw the bracket connector lines between two columns of entrants. Finished matches are
// drawn as shaded three-strip lines; the current match is drawn in white, and during the
// result reveal (phase 3) the two halves retract toward the middle. A badge picture or the
// win/lose markers for both ends are drawn on top. Nothing is drawn without a current match.
void cfg_draw_two_sides_row(P<P<s32>> display_list, P<void> row) {
    u32 dl = *P<u32>(display_list.a);
    if (nm::bracket_match() < 0) {
        return;
    }

    // Render state shared by all lines.
    emit_gfx(dl, 0xFC51C6A3u, 0x448E7F3Fu);
    u32 prim_cmd = dl;
    dl += 8u;

    f64 half_a = nm::f64_0p5_39();
    f64 step_a = nm::f64_21();
    native::ui_write_grey_prim_colour((s32)prim_cmd, 0, (s32)nm::view::MenuRowView(row).alpha());

    emit_gfx(dl, 0xFB000000u, 0xFFFFFFFFu);

    // Lines for the other matches that have both entrants.
    for (s32 i = 0; i < 10; ++i) {
        if (i != nm::bracket_match()) {
            u32 rec_b = nm::addr::bracket_match_entrant_b + (u32)(i * 8);
            s32 ent_a = *P<s8>(rec_b - 1u);
            s32 ent_b = *P<s8>(rec_b);
            if (ent_a >= 0 && ent_b >= 0) {
                s32 y_a = LIFT_TRUNC_W_D(((f64)ent_a - half_a) * step_a);
                s32 y_b = LIFT_TRUNC_W_D(((f64)(ent_b - 5) - half_a) * step_a);

                emit_gfx(dl, 0x0100600Cu, (u32)native::os_virtual_to_physical(nm::menu_vertex_cursor()));

                s32 cur = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = cur + 0x10;
                native::eng_fill_grey_vertex_pair(cur, -0x1A, y_a - 3, 0x1A, y_b - 3, 0x40, 0x40);

                cur = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = cur + 0x20;
                native::eng_fill_grey_vertex_pair(P<void>(cur + 0x10), -0x1A, y_a, 0x1A, y_b, 0xC0, 0xFF);

                cur = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = cur + 0x20;
                native::eng_fill_grey_vertex_pair(P<void>(cur + 0x10), -0x1A, y_a + 3, 0x1A, y_b + 3, 0x40, 0x40);

                nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x10;
                emit_gfx(dl, 0x07000206u, 0x604u);
                emit_gfx(dl, 0x0704060Au, 0x40A08u);
            }
        }
    }

    // Current match: full line, or the split, shrinking halves while the result is revealed.
    u32 cur_rec = nm::addr::tournament_match_records + (u32)(nm::bracket_match() * 8);
    if (nm::view::TournamentMatchRecView(cur_rec).entrant_a() >= 0 && nm::view::TournamentMatchRecView(cur_rec).entrant_b() >= 0) {
        emit_gfx(dl, 0xFC51FEA3u, 0x44FE773Bu);

        f64 half_b = nm::f64_0p5_40();
        f64 step_b = nm::f64_21_2();
        s32 y_a = LIFT_TRUNC_W_D(((f64)nm::view::TournamentMatchRecView(cur_rec).entrant_a() - half_b) * step_b);
        s32 y_b = LIFT_TRUNC_W_D(((f64)(nm::view::TournamentMatchRecView(cur_rec).entrant_b() - 5) - half_b) * step_b);

        if (nm::result_reveal_phase() == 3) {
            s32 prog = nm::result_reveal_progress();
            s32 dx_raw = prog * 0x1A;
            s32 split_x = 0x1A - ((dx_raw < 0 ? dx_raw + 0xFF : dx_raw) >> 8);
            s32 half_w_raw = prog * 3;
            s32 half_w = (half_w_raw < 0 ? half_w_raw + 0xFF : half_w_raw) >> 8;

            emit_gfx(dl, 0x01008010u, (u32)native::os_virtual_to_physical(nm::menu_vertex_cursor()));

            u32 sum_y = (u32)(y_a + y_b);
            s32 mid_y = (s32)(sum_y + (sum_y >> 31)) >> 1;
            s32 prog2 = nm::result_reveal_progress();
            s32 y_a_end = y_a + ((mid_y - y_a) * prog2) / 256;

            s32 cur = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = cur + 0x10;
            native::qcs_fill_white_quad_vertices(cur, -0x1A, static_cast<s32>(-split_x), y_a - half_w, y_a_end - half_w, y_a + half_w, y_a_end + half_w);

            emit_gfx(dl, 0x07000206u, 0x604u);

            s32 y_b_delta = (mid_y - y_b) * nm::result_reveal_progress();
            s32 y_b_start = y_b + ((y_b_delta < 0 ? y_b_delta + 0xFF : y_b_delta) >> 8);
            s32 cur2 = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = cur2 + 0x40;
            native::qcs_fill_white_quad_vertices(P<void>(cur2 + 0x30), split_x, 0x1A, y_b_start - half_w, y_b - half_w, y_b_start + half_w, y_b + half_w);

            nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
            emit_gfx(dl, 0x07080A0Eu, 0x80E0Cu);
        } else {
            emit_gfx(dl, 0x01004008u, (u32)native::os_virtual_to_physical(nm::menu_vertex_cursor()));

            s32 cur = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = cur + 0x10;
            native::qcs_fill_white_quad_vertices(cur, -0x1A, 0x1A, y_a - 3, y_b - 3, y_a + 3, y_b + 3);

            nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
            emit_gfx(dl, 0x07000206u, 0x604u);
        }

        if (nm::result_reveal_phase() == 3) {
            cur_rec = nm::addr::model_slot_spirit + (u32)(nm::bracket_match() * 8);
            f64 half_c = nm::f64_0p5_41();
            f64 step_c = nm::f64_21_3();
            y_a = LIFT_TRUNC_W_D(((f64)nm::view::TournamentMatchRecView(cur_rec).entrant_a() - half_c) * step_c);
            y_b = LIFT_TRUNC_W_D(((f64)(nm::view::TournamentMatchRecView(cur_rec).entrant_b() - 5) - half_c) * step_c);
        }

        // Badge in the middle (no result yet) or result markers at both ends.
        emit_gfx(dl, 0xE7000000u, 0u);
        emit_gfx(dl, 0xFC5196A3u, 0x112CFE7Fu);

        if (nm::view::TournamentMatchRecView(cur_rec).slot() == 0) {
            if (native::gta_load_menu_picture_block_dl(dl, (s32)nm::two_sides_picture()) != 0) {
                s32 mid_y = (y_a + y_b) / 2;
                *P<u32>(display_list.a) = dl;
                native::pmc_draw_quad(display_list, -0xC, mid_y - 0xC, 0xC, mid_y + 0xC, 0, 0, 0x1F, 0x1F);
                dl = *P<u32>(display_list.a);
            }
        } else if (native::gta_load_menu_picture_block_dl(dl, 0x3E) != 0) {
            if (nm::result_reveal_phase() == 2) {
                emit_gfx(dl, 0xFA000000u, (u32)nm::result_reveal_progress_low_byte());
            }
            s32 result_code = nm::view::TournamentMatchRecView(cur_rec).slot();
            s32 tex_a = 0x20;
            s32 tex_b = 0x10;
            if (result_code == 3) {
                tex_a = 0x30;
                tex_b = 0x30;
            } else if (result_code == 1) {
                tex_a = 0x10;
                tex_b = 0x20;
            }

            emit_gfx(dl, 0x01008010u, (u32)native::os_virtual_to_physical(nm::menu_vertex_cursor()));

            s32 cur = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = cur + 0x10;
            native::awa_fill_quad_vertices(cur, -0x1A, y_a - 8, -0xA, y_a + 8, 0, tex_a, 0xF, tex_a + 0xF);

            s32 cur2 = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = cur2 + 0x40;
            native::awa_fill_quad_vertices(P<void>(cur2 + 0x30), 0xA, y_b - 8, 0x1A, y_b + 8, 0, tex_b, 0xF, tex_b + 0xF);

            nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
            emit_gfx(dl, 0x07000206u, 0x604u);
            emit_gfx(dl, 0x07080A0Eu, 0x80E0Cu);
        }
    }

    *P<u32>(display_list.a) = dl;
}

// func_8011F8D8 (wrestler_state_146_tag_man_back_to_apron)
// Wrestler state 146: the non-legal tag partner returning to his corner. In the ring he
// walks an arc toward his team's corner and leaves through the ropes there; on the apron he
// goes through the ropes; on the floor he walks to the point below his corner and climbs up.
// A partner who is allowed to roam simply returns to the standing state.
void cfg_wrestler_state_146_tag_man_back_to_apron(P<void> step) {
    s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if (native::glc_tag_man_may_roam(self) != 0) {
        native::wh_change_state(self, 1);
        return;
    }

    u16 area_bits = nm::view::WrestlerView((u32)self).area_bits();
    nm::view::WrestlerView((u32)self).recovery_level() = 0;

    // In the ring: walk toward the team corner and exit when touching the right ropes.
    if ((area_bits & 1u) != 0u) {
        bool team_a = ((nm::view::WrestlerView((u32)self).control_flags() & 0x20u) != 0u);
        s32 corner_idx = team_a ? 0 : 2;
        s32 quad = nm::view::WrestlerView((u32)self).body_quadrant();
        s32 q0_or_q3 = ((quad == 0) || (quad == 3)) ? 1 : 0;
        s32 delta = team_a ? (q0_or_q3 != 0 ? -0xAA : 0xAA) : (q0_or_q3 != 0 ? 0xAA : -0xAA);

        s32 body_pos = self + 0x120;
        s32 ang = native::math_angle_to(body_pos, (s32)(nm::addr::corner_points + (u32)(corner_idx * 0xC)));
        s32 move_ang = native::math_add_angles(ang, delta);
        f32 step_len = native::caa_walk_step_length(P<void>((u32)self), 2);
        const nm::Vec3f step_vec = native::math_vector_from_angle_native(move_ang, step_len);
        native::qcs_move_wrestler_by_vec(self, step_vec);
        s32 anim_file = native::cfg_pick_movement_file((s32)step, 0, move_ang);
        native::ama_start_animation(self, anim_file, 3);
        native::pmc_turn_toward(self, ang, 0x155, 0);
        native::sh_keep_apart_from_others(self, 0x40000000);

        s32 hit_wall = native::eng_push_out_of_walls(self, 0x3F800000, 0, 2) & 0xFFFF;
        if (hit_wall != 0 && native::agm_ring_corner_near(body_pos, 3) == corner_idx) {
            u32 wall_ptr = static_cast<u32>(P<void>(nm::view::WrestlerView(self).nearest_wall()).a);
            s32 wall_num = nm::view::WallRecordView(wall_ptr).wall_number();
            s32 base_wall = ((nm::view::WrestlerView((u32)self).control_flags() & 0x20u) != 0u) ? 1 : 3;
            s32 wall_ok = ((u32)(wall_num - base_wall) < 2u) ? 1 : 0;
            if (wall_ok != 0) {
                native::wh_change_state(self, 0x6E);
                native::cfg_release_held_object(self, 0);
            }
        }
        return;
    }

    // On the apron: straight to the through-ropes state. Elsewhere only floor areas continue.
    s32 bit1 = (s32)(area_bits & 2u);
    if (bit1 != 0) {
        native::wh_change_state(self, 0x6E);
        return;
    }

    s32 outside_bits = (s32)(area_bits & 0x44u);
    if (outside_bits == 0) {
        return;
    }

    // On the floor: target point (and apron wall) by team and ring side.
    bool team_a = ((nm::view::WrestlerView((u32)self).control_flags() & 0x20u) != 0u);
    s32 zone = nm::view::WrestlerView((u32)self).zone_index();
    s32 apron_wall = 0;
    nm::Vec3f target{0.0f, 0.0f, 0.0f};

    if (team_a) {
        switch (zone) {
        case 0:
            apron_wall = (s32)nm::addr::tag_apron_wall_zone_0;
            target.x = 180.0f;
            target.z = 310.0f;
            break;
        case 1:
            apron_wall = (s32)nm::addr::tag_apron_wall_zone_1;
            target.x = 310.0f;
            target.z = 180.0f;
            break;
        case 2:
            target.x = 530.0f;
            target.z = -310.0f;
            break;
        case 3:
            target.x = -310.0f;
            target.z = 530.0f;
            break;
        default:
            break;
        }
    } else {
        switch (zone) {
        case 0:
            target.x = -530.0f;
            target.z = 310.0f;
            break;
        case 1:
            target.x = 310.0f;
            target.z = -530.0f;
            break;
        case 2:
            apron_wall = (s32)nm::addr::tag_apron_wall_zone_2;
            target.x = -180.0f;
            target.z = -310.0f;
            break;
        case 3:
            apron_wall = (s32)nm::addr::tag_apron_wall_zone_3;
            target.x = -310.0f;
            target.z = -180.0f;
            break;
        default:
            break;
        }
    }

    // Close enough: climb to the apron (state 0x6F); otherwise keep walking.
    target.y = 0.0f;
    f32 measure[9];
    native::math_measure_between_points_native(
        native::math_read_vec3(static_cast<u32>(self + 0x120)),
        target,
        measure);

    s32 mf_bit0 = (s32)(nm::view::WrestlerView((u32)self).match_flags() & 1u);
    if (mf_bit0 == 0 && (f64)measure[4] < nm::f64_10_3()) {
        nm::view::WrestlerView((u32)self).nearest_wall() = P<void>(static_cast<u32>(apron_wall));
        native::wh_change_state(self, 0x6F);
        return;
    }

    if (native::qcs_walk_toward_angle((s32)step, LIFT_TRUNC_W_S(measure[7])) != 0) {
        s32 bit6 = (s32)(nm::view::WrestlerView((u32)self).area_bits() & 0x40u);
        if (bit6 != 0) {
            native::wh_change_state(self, 0x6E);
        }
    }
}

// func_800E28C0 (match_camera_keep_all_in_view)
// Match camera framing. Finds the bounding box and mean height of the wrestlers that should
// be in shot, derives a centre and zoom (eased 10% per frame), computes the eye position for
// the current camera area with per-area limits, commits a new shot only when the wanted eye
// or target has moved far enough, and eases the live camera toward it.
// The slot count comes from register gp (r28).
void cfg_match_camera_keep_all_in_view(void) {
    u32 slot_limit = static_cast<u32>(nm_slot_count());
    s32 count = 0;
    f32 min_x = 0.0f;
    f32 max_x = 0.0f;
    f32 min_z = 0.0f;
    f32 max_z = 0.0f;

    // Which slots to frame.
    const s32 special_flags = nm::match_flags() & 0x01C82000;
    s32 slot_mask = (special_flags != 0)
        ? native::teams_slots_in_play_mask()
        : game::camera_slot_mask_any_count();

    if (((nm::match_flags() & 0x4000) != 0) || ((nm::match_rules() & 0x100000) != 0)) {
        slot_mask = static_cast<s32>((static_cast<u32>(game::camera_slot_mask_any_count() ^ 0xFC0) & 0xFFFFu) >> 6);
    }
    if ((slot_mask & 0x3F) == 0) {
        slot_mask |= 0x3F;
    }

    f32 height = 0.0f;
    const s32 active_mask = native::rrcam_framing_mask(nm_arg<s32>(slot_mask));

    // Bounding box and height sum of the framed wrestlers.
    bool first = true;
    u32 offset = 0;
    u32 entrant_addr = nm::addr::match_slot_entrants;
    for (u32 slot_idx = 0; slot_idx < slot_limit; ++slot_idx, offset += 0x14u, entrant_addr += 2u) {
        if (*P<s16>(entrant_addr) >= 0 && ((active_mask >> (slot_idx & 31u)) & 1) != 0) {
            const f32 px = *P<f32>(nm::addr::slot_place_x + offset);
            const f32 pz = *P<f32>(nm::addr::slot_place_z + offset);
            if (first) {
                first = false;
                min_x = max_x = px;
                min_z = max_z = pz;
            } else {
                if (px < min_x) min_x = px;
                if (pz < min_z) min_z = pz;
                if (max_x < px) max_x = px;
                if (max_z < pz) max_z = pz;
            }
            count += 1;
            height += *P<f32>(nm::addr::slot_place_y + offset);
        }
    }

    // Centre, span and zoom target; very wide spreads fall back to a default ring shot.
    f64 half = nm::f64_0p5_20();
    s32 count16 = count & 0xFFFF;
    f32 centre_z = (f32)((f64)-(max_z + min_z) * half);
    f32 centre_x = (f32)((f64)(max_x + min_x) * half);
    if (count16 != 0) {
        height /= (f32)count16;
    }

    f32 span_x = (f32)((f64)native::math_fabsf(static_cast<f32>(max_x - min_x)) * nm::f64_1p4_2());
    f32 span_z = native::math_fabsf(static_cast<f32>(max_z - min_z));
    f32 span = (span_z < span_x) ? span_x : span_z;

    s32 camera_area = nm::camera_area();
    if (camera_area == 0x14) {
        span = span_x;
    }
    f32 zoom_target = (f32)((f64)span * nm::f64_0p01());
    f32 reset_limit = (camera_area >= 0xA) ? 30.0f : 9.0f;
    if (reset_limit <= zoom_target && nm::f64_minus_280() <= (f64)centre_z) {
        height = 150.0f;
        zoom_target = 14.0f;
        centre_x = 0.0f;
        centre_z = 0.0f;
    }

    f32 old_zoom = nm::camera_zoom();
    f32 new_zoom = (f32)((f64)old_zoom - ((f64)(old_zoom - zoom_target) * nm::f64_0p1_4()));
    nm::camera_zoom() = new_zoom;
    f32 eye_z = centre_z + 400.0f + (new_zoom * 100.0f);

    // Eye height and x limits for the current camera area.
    s32 area_idx = (s32)(s16)(static_cast<u16>(nm::camera_area()) - 0xAu);
    f32 eye_y;
    switch (area_idx) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 13:
        eye_y = (nm::camera_zoom() * 30.0f) + 120.0f;
        break;
    case 11:
        if (centre_x < -340.0f) {
            centre_x = -340.0f;
        } else if (centre_x > 240.0f) {
            centre_x = 240.0f;
        }
        eye_y = (nm::camera_zoom() * 30.0f) + 120.0f;
        break;
    case 14:
        if (centre_x < -300.0f) {
            centre_x = -300.0f;
        } else if (centre_x > 300.0f) {
            centre_x = 300.0f;
        }
        eye_y = (nm::camera_zoom() * 30.0f) + 120.0f;
        break;
    case 12:
        if (centre_x < -500.0f) {
            centre_x = -500.0f;
        } else if (centre_x > 420.0f) {
            centre_x = 420.0f;
        }
        if (eye_z < 200.0f) {
            eye_z = 220.0f;
        }
        eye_y = (nm::camera_zoom() * 30.0f) + 120.0f;
        break;
    case 10:
        eye_y = (nm::camera_zoom() * 30.0f) + 150.0f;
        break;
    default:
        eye_y = (new_zoom * 40.0f) + 300.0f;
        break;
    }

    // Update the stored shot only after a noticeable change (hysteresis).
    auto commit_shot = [&]() {
        nm::camera_shot_eye() = centre_x;
        nm::match_camera_shot_eye_y() = eye_y;
        nm::match_camera_shot_eye_z() = eye_z;
        nm::match_camera_shot_at_x() = centre_x;
        nm::match_camera_shot_at_z() = centre_z;
    };

    f32 dx_eye = nm::camera_state() - centre_x;
    f32 dz_eye = nm::match_camera_eye_z() - eye_z;
    if (native::math_sqrtf(static_cast<f32>(dx_eye * dx_eye + dz_eye * dz_eye)) >= 80.0f) {
        commit_shot();
    }

    f32 dx_at = nm::match_camera_at_x() - centre_x;
    f32 dz_at = nm::match_camera_at_z() - centre_z;
    if (native::math_sqrtf(static_cast<f32>(dx_at * dx_at + dz_at * dz_at)) >= 40.0f) {
        commit_shot();
    }

    s32 camera_area_2 = nm::camera_area();
    f32 target_y;
    if (camera_area_2 >= 0xA) {
        if (camera_area_2 == 0x14) {
            f32 z2 = nm::camera_zoom();
            target_y = height - (z2 * 20.0f);
            nm::match_camera_shot_eye_z() = nm::match_camera_shot_eye_z() + (z2 * 50.0f) + 350.0f;
        } else {
            target_y = height - (nm::camera_zoom() * 5.0f);
        }
    } else {
        target_y = height - (nm::camera_zoom() * 10.0f);
    }

    if (native::math_fabsf(static_cast<f32>(nm::match_camera_at_y() - target_y)) >= 40.0f) {
        nm::match_camera_shot_at_y() = target_y;
    }

    // Ease the live camera toward the shot and publish it for this frame.
    native::gta_ease_toward(P<f32>(nm::addr::camera_shot_eye), P<f32>(nm::addr::camera_state));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_eye_y), P<f32>(nm::addr::match_camera_eye_y));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_eye_z), P<f32>(nm::addr::match_camera_eye_z));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_at_x), P<f32>(nm::addr::match_camera_at_x));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_at_y), P<f32>(nm::addr::match_camera_at_y));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_at_z), P<f32>(nm::addr::match_camera_at_z));

    nm::camera_copy() = nm::camera_state();
    nm::camera_copy_eye_y() = nm::match_camera_eye_y();
    nm::camera_copy_eye_z() = nm::match_camera_eye_z();
    nm::camera_copy_at_x() = nm::match_camera_at_x();
    nm::camera_copy_at_y() = nm::match_camera_at_y();
    nm::camera_copy_at_z() = nm::match_camera_at_z();
    native::cam_set_frame(P<void>(nm::addr::camera_copy));
}

// func_80109564 (edit_kind_page_run)
// Run the "what to edit" page: up/down move through the entries with wrap-around (sound,
// highlight, cursor glide and streaks), A fades the other entries, stores the chosen edit
// kind and select mode and opens that kind's page, B returns to the previous page.
void cfg_edit_kind_page_run(P<void> editor) {
    s32 next_pages[5];
    for (u32 i = 0; i < 5u; ++i) {
        next_pages[i] = *P<s32>(nm::addr::edit_kind_next_pages + i * 4u);
    }

    u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
    s32 old_cursor = nm::view::EditorPageView(page).cursor();
    s32 streak_dir = 0;

    // Cursor movement with wrap-around.
    if ((nm::view::EditorStateView(editor).repeating() & 0x400u) != 0u) {
        s32 next = old_cursor + 1;
        nm::view::EditorPageView(page).cursor() = next;
        streak_dir = 2;
        if (next >= nm::parameter_points_left()) {
            nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = 0;
        }
    }

    if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0u) {
        u32 cur_page = static_cast<u32>(nm::view::EditorStateView(editor).page());
        s32 prev = nm::view::EditorPageView(cur_page).cursor() - 1;
        nm::view::EditorPageView(cur_page).cursor() = prev;
        if (prev < 0) {
            nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = nm::parameter_points_left() - 1;
        }
        streak_dir = 0;
    }

    s32 new_cursor = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
    // Selection changed: sound, highlight, cursor glide and four streaks.
    if (new_cursor != old_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        native::gwm_menu_widget_command(1, static_cast<s32>(nm::page_list_widget() + old_cursor), 0x17, 0, 0, 0);

        s32 cur_idx = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        native::gwm_menu_widget_command(1, static_cast<s32>(nm::page_list_widget() + cur_idx), 0x17, 1, 0, 0);

        s32 glide_idx = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        const f32 glide_x = 80.0f;
        const f32 glide_y = ((f32)glide_idx * 20.0f) + 70.0f;
        native::gwm_widget_glide_to(0, 0xA, 1, glide_x, glide_y, 0);

        s32 sx = LIFT_TRUNC_W_S(glide_x);
        s32 sy = LIFT_TRUNC_W_S(glide_y);
        native::gcf_spawn_page_streak(sx, sy - 8, 0, streak_dir);
        native::gcf_spawn_page_streak(sx, sy + 8, 0, streak_dir);
        native::gcf_spawn_page_streak(sx - 0x32, sy, 1, streak_dir);
        native::gcf_spawn_page_streak(sx + 0x32, sy, 1, streak_dir);
    }

    // A: commit the choice and go to its page. B: go back.
    u16 pressed = nm::view::EditorStateView(editor).pressed();
    if ((pressed & 0x8000u) != 0u) {
        native::menu_play_sound_panned(0x402, 0x80);
        nm::page_streaks_off() = 1;
        s32 count = nm::parameter_points_left();
        for (s32 i = 0; i < count; ++i) {
            s32 cur_idx = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
            s32 cmd = (i != cur_idx) ? 0xF : 0x1B;
            s32 arg = (i != cur_idx) ? 5 : 0;
            native::gwm_menu_widget_command(1, static_cast<s32>(nm::page_list_widget() + i), cmd, arg, 0, 0);
            count = nm::parameter_points_left();
        }

        s32 chosen = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        if ((u32)chosen < 5u) {
            static constexpr s32 kSelectModes[5] = {0, 3, 4, 5, 6};
            nm::view::EditorStateView(editor).edit_kind() = chosen + 1;
            nm::select_mode() = kSelectModes[chosen];
        }

        s32 final_cursor = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        s32 next_page_id = next_pages[final_cursor];
        P<s32> next_page = editor + (next_page_id * 0x14 + 0x20);
        nm::view::EditorStateView(editor).page() = static_cast<s32>(next_page.a);
        if (next_page.a != 0u) {
            nm::view::EditorPageView(next_page).back_page() = nm::view::EditorStateView(editor).page_number();
        }
    } else if ((pressed & 0x4000u) != 0u) {
        native::menu_play_sound_panned(0x403, 0x80);
        native::gwm_menu_widget_command(1, nm::page_list_widget(), 0xF, 5, 0, 3);
        u32 cur_page = static_cast<u32>(nm::view::EditorStateView(editor).page());
        nm::view::EditorStateView(editor).page() = nm::view::EditorPageView(cur_page).back_page();
    }

    // Keep the preview actor hidden on this page.
    s32 next_screen_words = static_cast<s32>(nm::view::EditorStateView(editor).next_screen_words());
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    *P<s32>(next_screen_words) = -0x12;
}

// func_8010D7BC (move_categories_page_run)
// Run the move categories page. Handles a pending confirmation question first; START asks
// to reset (unless in edit kind 7), up/down change the category and restart its preview,
// L / R switch to the neighbouring editor tabs, A opens the selected category, and B either
// leaves (edit kind 7) or asks whether to quit editing.
void cfg_move_categories_page_run(s32 editor) {
    u32 ed = (u32)editor;

    // Preview scene and any open question take priority.
    native::gld_update_preview_scene(editor);
    s32 mode = (s32)nm::reset_choice();
    s32 streak_dir = 0;
    s32 qres = native::gla_run_editor_question(mode, editor) & 0xFF;
    if (qres != 0) {
        return;
    }

    u16 pressed = nm::view::EditorStateView(ed).pressed();
    nm::reset_choice() = 0u;
    if ((pressed & 0x1000u) != 0) {
        if (nm::view::EditorStateView(ed).edit_kind() != 7) {
            native::menu_play_sound_panned(0x402, 0x80);
            nm::reset_choice() = 2u;
            return;
        }
    }

    // Category cursor with wrap-around; a change restarts the move preview.
    u32 page = static_cast<u32>(nm::view::EditorStateView(ed).page());
    u16 repeating = nm::view::EditorStateView(ed).repeating();
    s32 old_cursor = nm::view::EditorPageView(page).cursor();
    if ((repeating & 0x400u) != 0) {
        s32 limit = nm::parameter_points_left();
        s32 next = old_cursor + 1;
        nm::view::EditorPageView(page).cursor() = next;
        streak_dir = 2;
        if (!(next < limit)) {
            u32 page2 = static_cast<u32>(nm::view::EditorStateView(ed).page());
            nm::view::EditorPageView(page2).cursor() = 0;
        }
    }

    u16 repeating2 = nm::view::EditorStateView(ed).repeating();
    if ((repeating2 & 0x800u) != 0) {
        u32 page3 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 prev = nm::view::EditorPageView(page3).cursor() - 1;
        nm::view::EditorPageView(page3).cursor() = prev;
        if (prev < 0) {
            s32 limit2 = nm::parameter_points_left();
            u32 page4 = static_cast<u32>(nm::view::EditorStateView(ed).page());
            nm::view::EditorPageView(page4).cursor() = limit2 - 1;
        }
        streak_dir = 0;
    }

    u32 page5 = static_cast<u32>(nm::view::EditorStateView(ed).page());
    s32 new_cursor = nm::view::EditorPageView(page5).cursor();
    if (new_cursor != old_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        u32 page6 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 cur4 = nm::view::EditorPageView(page6).cursor();
        const f32 sx = 90.0f;
        const f32 sy = ((f32)cur4 * 10.0f) + 91.0f;
        native::gwm_widget_glide_to(0, 0xA, 2, sx, sy, 0);

        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(sx), LIFT_TRUNC_W_S(sy) - 5, 0, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(sx), LIFT_TRUNC_W_S(sy) + 5, 0, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(sx) - 0x28, LIFT_TRUNC_W_S(sy), 1, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(sx) + 0x28, LIFT_TRUNC_W_S(sy), 1, streak_dir);

        u32 page7 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 cur5 = nm::view::EditorPageView(page7).cursor();
        native::gla_set_up_move_preview(cur5, 0, 0, editor);
    }

    // Shoulder buttons: leave for the adjacent tab pages.
    u16 repeating3 = nm::view::EditorStateView(ed).repeating();
    s32 rep_bit4 = (s32)(repeating3 & 0x10u);
    if (rep_bit4 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        native::cam_set_edit_mode(0);
        native::gla_set_up_move_preview(-1, 0, 0, editor);
        native::scene_show_arena(0);
        native::qcs_show_page_box(1);
        s32 next_page = editor + 0xAC;
        nm::view::EditorStateView(ed).page() = (u32)next_page;
        for (s32 i = 0; i < 4; ++i) {
            native::wh_clear_slot_loaded(i);
        }
        return;
    }

    s32 rep_bit5 = (s32)(repeating3 & 0x20u);
    if (rep_bit5 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        native::cam_set_edit_mode(0);
        native::gla_set_up_move_preview(-1, 0, 0, editor);
        native::scene_show_arena(0);
        native::qcs_show_page_box(1);
        s32 next_page = editor + 0x84;
        nm::view::EditorStateView(ed).page() = (u32)next_page;
        for (s32 i = 0; i < 4; ++i) {
            native::wh_clear_slot_loaded(i);
        }
        return;
    }

    // A opens the category; B backs out or raises the quit question.
    u16 pressed2 = nm::view::EditorStateView(ed).pressed();
    s32 pressed_a = (s32)(pressed2 & 0x8000u);
    if (pressed_a != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        u32 page8 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 cur6 = nm::view::EditorPageView(page8).cursor();
        s32 next_page = editor + 0x19C;
        nm::view::EditorStateView(ed).page() = (u32)next_page;
        nm::move_category() = cur6;
        if (next_page != 0) {
            s32 page_num = nm::view::EditorStateView(ed).page_number();
            nm::view::EditorStateView(ed).subcat_state() = page_num;
        }
        return;
    }

    s32 pressed_b = (s32)(pressed2 & 0x4000u);
    if (pressed_b != 0) {
        native::menu_play_sound_panned(0x403, 0x80);
        if (nm::view::EditorStateView(ed).edit_kind() == 7) {
            for (s32 k = 0; k < 6; ++k) {
                native::gwm_menu_widget_command(0, k + 0x17, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, k + 0x1D, 0xF, 5, 0, 0);
            }
            native::gwm_menu_widget_command(0, 0x23, 0xF, 5, 0, 3);
            native::gwm_menu_widget_command(0, 0x2D, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x2E, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x2B, 0x12, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x33, 0x12, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x4A, 0x12, 5, 0, 0);
            native::cam_set_edit_mode(0);
            native::gla_set_up_move_preview(-1, 0, 0, editor);
            native::scene_show_arena(0);
            u32 page9 = static_cast<u32>(nm::view::EditorStateView(ed).page());
            s32 back_page = nm::view::EditorPageView(page9).back_page();
            nm::view::EditorStateView(ed).page() = (u32)back_page;
            for (s32 s = 0; s < 4; ++s) {
                native::wh_clear_slot_loaded(s);
            }
        } else {
            nm::reset_choice() = 4u;
        }
    }
}

// Host-string variant of cfg_build_small_font_text.
s32 cfg_build_small_font_text_host(P<void> text_object, s32 size, s32 height, const u8* text, s32 proportional) {
    s32 length = static_cast<s32>(std::strlen(reinterpret_cast<const char*>(text)));
    if (length == 0) {
        return -1;
    }
    if (length >= 0x20) {
        length = 0x1F;
    }

    // Ensure enough vertices and look up every character's glyph (page row and column).
    s32 needed_verts = length * 4;
    if (nm::view::BoneView(text_object).vertex_count() < needed_verts) {
        s32 old_verts = nm::view::BoneView(text_object).vertices();
        if (old_verts != 0) {
            native::mem_heap_free(old_verts);
            nm::view::BoneView(text_object).vertices() = 0;
        }
        nm::view::BoneView(text_object).vertex_count() = (s8)needed_verts;
        nm::view::BoneView(text_object).vertices() = static_cast<s32>(native::mem_heap_alloc(((s32)((u32)length << 26)) >> 20));
    }

    nm::GlyphCell glyphs[32]{};
    for (s32 i = 0; i < length; ++i) {
        u8 ch = text[i];
        glyphs[i] = native::sls_find_small_font_glyph_native((s32)ch);
    }

    // Common render state and palette.
    u32 dl = static_cast<u32>(nm::view::BoneView(text_object).display_list());
    s32 vtx_cursor = nm::view::BoneView(text_object).vertices();
    u32 palette_phys = (u32)nm::small_font_palette() - kAddrKseg0;

    emit_gfx(dl, 0xE3000A01u, 0u);
    emit_gfx(dl, 0xFC40C281u, 0xFF87FFFFu);
    emit_gfx(dl, 0xE200001Cu, 0x00504240u);
    emit_gfx(dl, 0xE3001001u, 0x00008000u);
    emit_gfx(dl, 0xFD100000u, palette_phys);
    emit_gfx(dl, 0xE8000000u, 0u);
    emit_gfx(dl, 0xF5000100u, 0x07000000u);
    emit_gfx(dl, 0xE6000000u, 0u);
    emit_gfx(dl, 0xF0000000u, 0x0703C000u);
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xE3000800u, 0x00800000u);

    s32 total_width = 0;
    // For each of the seven font pages: lay out its glyph quads, then load the page and draw them.
    for (s32 page = 0; page < 7; ++page) {
        s32 page_verts = 0;
        total_width = 0;
        s32 batch_vtx = vtx_cursor;

        if (proportional != 0) {
            for (s32 k = 0; k < length; ++k) {
                s32 row = glyphs[k].row;
                s32 col = glyphs[k].col;
                s32 margin_off = (col * 8) + (row << 7);
                s32 left_margin = *P<s32>(nm::addr::small_font_glyph_margins + (u32)margin_off);
                s32 draw_x = total_width - ((left_margin * size) / 16);
                if (row == page) {
                    page_verts += 4;
                    native::hfs_add_small_glyph_quad(row, col, vtx_cursor, draw_x, 0, size, height, -1);
                    vtx_cursor += 0x40;
                }
                s32 right_margin = *P<s32>(nm::addr::small_font_glyph_second_margins + (u32)margin_off);
                total_width = draw_x + (size - ((right_margin * size) / 16));
            }
        } else {
            for (s32 k = 0; k < length; ++k) {
                s32 row = glyphs[k].row;
                s32 col = glyphs[k].col;
                if (row == page) {
                    page_verts += 4;
                    native::hfs_add_small_glyph_quad(row, col, vtx_cursor, total_width, 0, size, height, -1);
                    vtx_cursor += 0x40;
                }
                total_width += size;
            }
        }

        if (page_verts != 0) {
            u32 block_phys = (u32)*P<s32>(nm::addr::small_font_glyph_blocks + (u32)(page * 4)) - kAddrKseg0;
            emit_gfx(dl, 0xFD500000u, block_phys);
            emit_gfx(dl, 0xF5500000u, 0x07080200u);
            emit_gfx(dl, 0xE6000000u, 0u);
            emit_gfx(dl, 0xF3000000u, 0x073FF080u);
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, 0xF5402000u, 0x00080200u);
            emit_gfx(dl, 0xF2000000u, 0x003FC03Cu);

            while (page_verts > 0) {
                s32 chunk = (page_verts < 0x21) ? page_verts : 0x20;
                u32 vtx_w0 = (((u32)chunk & 0xFFu) << 12) | (((u32)chunk & 0x7Fu) * 2u) | 0x01000000u;
                u32 vtx_phys = (u32)native::os_virtual_to_physical(batch_vtx);
                emit_gfx(dl, vtx_w0, vtx_phys);

                for (s32 v = 0; v < chunk; v += 4) {
                    u32 v0 = ((u32)(v * 2) & 0xFFu) << 16;
                    u32 v1 = (u32)(v * 2 + 2) & 0xFFu;
                    u32 v2 = (u32)(v * 2 + 4) & 0xFFu;
                    u32 v3 = (u32)(v * 2 + 6) & 0xFFu;
                    emit_gfx(dl, 0x06000000u | v0 | (v2 << 8) | v1, v0 | (v3 << 8) | v2);
                }

                page_verts -= 0x20;
                batch_vtx += 0x200;
            }
        }
    }

    // Close the display list.
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xE3000800u, 0u);
    emit_gfx(dl, 0xDF000000u, 0u);
    return total_width;
}

// func_80143070 (build_small_font_text)
// Build a text object's mesh and display list from the small font: up to 31 characters, one
// quad per character, grouped by the font texture page each glyph lives on. With
// `proportional` set, glyph margins tighten the spacing. Returns the text width in pixels,
// or -1 for an empty string.
s32 cfg_build_small_font_text(P<void> text_object, s32 size, s32 height, s32 text, s32 proportional) {
    s32 length = native::str_length(text);
    if (length == 0) {
        return -1;
    }
    if (length >= 0x20) {
        length = 0x1F;
    }

    // Ensure enough vertices and look up every character's glyph (page row and column).
    s32 needed_verts = length * 4;
    if (nm::view::BoneView(text_object).vertex_count() < needed_verts) {
        s32 old_verts = nm::view::BoneView(text_object).vertices();
        if (old_verts != 0) {
            native::mem_heap_free(old_verts);
            nm::view::BoneView(text_object).vertices() = 0;
        }
        nm::view::BoneView(text_object).vertex_count() = (s8)needed_verts;
        nm::view::BoneView(text_object).vertices() = static_cast<s32>(native::mem_heap_alloc(((s32)((u32)length << 26)) >> 20));
    }

    nm::GlyphCell glyphs[32]{};
    for (s32 i = 0; i < length; ++i) {
        u8 ch = *P<u8>((u32)text + (u32)i);
        glyphs[i] = native::sls_find_small_font_glyph_native((s32)ch);
    }

    // Common render state and palette.
    u32 dl = static_cast<u32>(nm::view::BoneView(text_object).display_list());
    s32 vtx_cursor = nm::view::BoneView(text_object).vertices();
    u32 palette_phys = (u32)nm::small_font_palette() - kAddrKseg0;

    emit_gfx(dl, 0xE3000A01u, 0u);
    emit_gfx(dl, 0xFC40C281u, 0xFF87FFFFu);
    emit_gfx(dl, 0xE200001Cu, 0x00504240u);
    emit_gfx(dl, 0xE3001001u, 0x00008000u);
    emit_gfx(dl, 0xFD100000u, palette_phys);
    emit_gfx(dl, 0xE8000000u, 0u);
    emit_gfx(dl, 0xF5000100u, 0x07000000u);
    emit_gfx(dl, 0xE6000000u, 0u);
    emit_gfx(dl, 0xF0000000u, 0x0703C000u);
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xE3000800u, 0x00800000u);

    s32 total_width = 0;
    // For each of the seven font pages: lay out its glyph quads, then load the page and draw them.
    for (s32 page = 0; page < 7; ++page) {
        s32 page_verts = 0;
        total_width = 0;
        s32 batch_vtx = vtx_cursor;

        if (proportional != 0) {
            for (s32 k = 0; k < length; ++k) {
                s32 row = glyphs[k].row;
                s32 col = glyphs[k].col;
                s32 margin_off = (col * 8) + (row << 7);
                s32 left_margin = *P<s32>(nm::addr::small_font_glyph_margins + (u32)margin_off);
                s32 draw_x = total_width - ((left_margin * size) / 16);
                if (row == page) {
                    page_verts += 4;
                    native::hfs_add_small_glyph_quad(row, col, vtx_cursor, draw_x, 0, size, height, -1);
                    vtx_cursor += 0x40;
                }
                s32 right_margin = *P<s32>(nm::addr::small_font_glyph_second_margins + (u32)margin_off);
                total_width = draw_x + (size - ((right_margin * size) / 16));
            }
        } else {
            for (s32 k = 0; k < length; ++k) {
                s32 row = glyphs[k].row;
                s32 col = glyphs[k].col;
                if (row == page) {
                    page_verts += 4;
                    native::hfs_add_small_glyph_quad(row, col, vtx_cursor, total_width, 0, size, height, -1);
                    vtx_cursor += 0x40;
                }
                total_width += size;
            }
        }

        if (page_verts != 0) {
            u32 block_phys = (u32)*P<s32>(nm::addr::small_font_glyph_blocks + (u32)(page * 4)) - kAddrKseg0;
            emit_gfx(dl, 0xFD500000u, block_phys);
            emit_gfx(dl, 0xF5500000u, 0x07080200u);
            emit_gfx(dl, 0xE6000000u, 0u);
            emit_gfx(dl, 0xF3000000u, 0x073FF080u);
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, 0xF5402000u, 0x00080200u);
            emit_gfx(dl, 0xF2000000u, 0x003FC03Cu);

            while (page_verts > 0) {
                s32 chunk = (page_verts < 0x21) ? page_verts : 0x20;
                u32 vtx_w0 = (((u32)chunk & 0xFFu) << 12) | (((u32)chunk & 0x7Fu) * 2u) | 0x01000000u;
                u32 vtx_phys = (u32)native::os_virtual_to_physical(batch_vtx);
                emit_gfx(dl, vtx_w0, vtx_phys);

                for (s32 v = 0; v < chunk; v += 4) {
                    u32 v0 = ((u32)(v * 2) & 0xFFu) << 16;
                    u32 v1 = (u32)(v * 2 + 2) & 0xFFu;
                    u32 v2 = (u32)(v * 2 + 4) & 0xFFu;
                    u32 v3 = (u32)(v * 2 + 6) & 0xFFu;
                    emit_gfx(dl, 0x06000000u | v0 | (v2 << 8) | v1, v0 | (v3 << 8) | v2);
                }

                page_verts -= 0x20;
                batch_vtx += 0x200;
            }
        }
    }

    // Close the display list.
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xE3000800u, 0u);
    emit_gfx(dl, 0xDF000000u, 0u);
    return total_width;
}

// func_80143698 (moves_page_action)
// Handle a navigation action on the moves page. Positive actions go one level deeper
// (0x43B category -> group list, 0x43C group -> slot list, 0x43D slot -> move choice, or
// returning the picked slot when choosing for a move slot); the negative values undo the
// matching step. Rows are re-labelled, repositioned and slid in or out accordingly.
// Returns the page result code (0x22, or 0x200 when a slot was picked).
s32 cfg_moves_page_action(s32 action) {
    switch (action) {
    case -0x43D: {
        u32 rows = static_cast<u32>(nm::move_page_rows());
        u32 row7 = rows + 7u * 0x88u;
        u32 row8 = rows + 8u * 0x88u;
        nm::view::MenuRowView(row7).kind_data() = (u16)(nm::view::MenuRowView(row7).kind_data() & 0x7FFFu);
        native::menu_start_row_slide((s32)row7, 3, 0x10, 0xE0);
        native::menu_start_row_slide((s32)row8, 0, 0x30, 0xC0);
        s32 choice7 = nm::view::MenuRowView(row7).choice();
        f32 y7 = nm::view::MenuRowView(row7).y();
        s32 val8 = nm::view::MenuRowView(row8).value();
        nm::view::MenuRowView(row8).x() = nm::view::MenuRowView(row7).x();
        nm::view::MenuRowView(row8).y() = y7 + (f32)(choice7 * 0x19) + 12.0f;
        if (val8 == 0) {
            nm::view::MenuRowView(row8).flags() = (u16)(nm::view::MenuRowView(row8).flags() | 2u);
        }
        return 0x22;
    }
    case -0x43C: {
        u32 rows = static_cast<u32>(nm::move_page_rows());
        u32 row6 = rows + 6u * 0x88u;
        nm::view::MenuRowView(row6).flags() = (u16)(nm::view::MenuRowView(row6).flags() & 0xFFFCu);
        native::menu_start_row_slide((s32)row6, 3, 0x50, 0xA0);
        nm::view::MenuRowView(row6).x() = 0.0f;        nm::view::MenuRowView(row6).y() = -35.0f;
        u32 rows2 = static_cast<u32>(nm::move_page_rows());
        u32 row7 = rows2 + 7u * 0x88u;
        native::menu_start_row_slide((s32)row7, 0, 0x30, 0xC0);
        u32 def6 = static_cast<u32>(P<void>(nm::view::MenuRowView(row6).def()).a);
        nm::view::MenuRowView(row7).x() = (f32)nm::view::MenuRowDefView(def6).x();
        nm::view::MenuRowView(row7).y() = (f32)nm::view::MenuRowDefView(def6).y();
        nm::view::MenuRowView(row7).word_5c() = (u16)((s32)((u32)nm::view::MenuRowDefView(def6).word_4() * 3u) / 4);
        return 0x22;
    }
    case -0x43B: {
        u32 rows = static_cast<u32>(nm::move_page_rows());
        u32 row6 = rows + 6u * 0x88u;
        for (s32 j = 0; j < 6; ++j) {
            u32 f = rows + (u32)j * 0x88u + 0x4A;
            *P<u16>(f) = (u16)(*P<u16>(f) & 0xFFFCu);
        }
        u32 scr_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).rows()).a);
        nm::view::MenuRowView(scr_rows)[9u].flags() = (u16)(nm::view::MenuRowView(scr_rows)[9u].flags() & 0xFFFCu);
        if (native::menu_cursor_pick_not_edit_buffer() == 0) {
            u32 scr_rows2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).rows()).a);
            nm::view::MenuRowView(scr_rows2)[10u].flags() = (u16)(nm::view::MenuRowView(scr_rows2)[10u].flags() & 0xFFFCu);
        }
        u8 lbl_idx = nm::view::MenuRowView(row6).label_index();
        u32 scr_rows3 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).rows()).a);
        u32 target = scr_rows3 + (u32)lbl_idx * 0x88u;
        nm::view::MenuRowView(target).alpha() = 0xFFu;
        native::menu_start_row_slide((s32)target, 3, 0x50, 0xA0);
        nm::view::WrestlerView(target).side() = 0;
        nm::view::WrestlerView(target).contact_44_f() = (f32)nm::view::MenuRowDefView(nm::view::MenuRowView(row6).def()).y();
        native::menu_start_row_slide((s32)row6, 0, 0x30, 0xC0);
        nm::view::MenuRowView(row6).x() = (f32)(*P<s16>(static_cast<u32>(nm::view::WrestlerView(target).body_quadrant()) + 0x0) - 0x54);
        u32 def6 = static_cast<u32>(P<void>(nm::view::MenuRowView(row6).def()).a);
        s16 new_y = *P<s16>(static_cast<u32>(nm::view::WrestlerView(target).body_quadrant()) + 0x2);
        nm::view::MenuRowView(row6).kind_data() = 0;
        nm::view::MenuRowView(row6).y() = (f32)new_y;
        nm::view::MenuRowView(row6).word_5c() = nm::view::MenuRowDefView(def6).word_4();
        return 0x22;
    }
    case 0x43B: {
        s32 cur = nm::moves_page_cursor();
        u32 rows = static_cast<u32>(nm::move_page_rows());
        u8 new_kd = *P<u8>(nm::addr::move_page_first_groups + (u32)(cur * 4));
        nm::view::MenuRowView(rows).kind_data() = (u16)new_kd;
        for (s32 i = 0; i < 6; ++i) {
            u32 r = rows + (u32)i * 0x88u;
            nm::view::MenuRowView(r).flags() = (u16)(nm::view::MenuRowView(r).flags() | 2u);
            native::mn_set_row_layer((s32)r, 0);
        }
        u32 sr = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).rows()).a);
        nm::view::MenuRowView(sr)[9u].flags() = (u16)(nm::view::MenuRowView(sr)[9u].flags() | 2u);
        sr = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).rows()).a);
        nm::view::MenuRowView(sr)[10u].flags() = (u16)(nm::view::MenuRowView(sr)[10u].flags() | 2u);
        sr = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).rows()).a);
        u32 sel_row = sr + (u32)(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).cursor() * 0x88);
        native::menu_start_row_slide((s32)sel_row, 0, 0x30, 0xC0);
        nm::view::MenuRowView(sel_row).x() = 0.0f;        s16 def6_y = nm::view::MenuRowDefView(nm::view::MenuRowView(nm::view::MenuRowView(sr)[6u].addr()).def()).y();
        nm::view::MenuRowView(sel_row).flags() = (u16)(nm::view::MenuRowView(sel_row).flags() & 0xFFFDu);
        nm::view::MenuRowView(sel_row).y() = (f32)def6_y;
        native::mn_set_row_layer((s32)sel_row, -4);

        u16 cur_u16 = static_cast<u16>(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).cursor());
        u32 row6 = sr + 6u * 0x88u;
        nm::view::MenuRowView(row6).list_top() = 0;
        nm::view::MenuRowView(row6).label() = (s16)(cur_u16 + 0x5900u);
        s32 n_groups = static_cast<s32>(native::qcs_list_page_groups((s32)nm::view::MenuScreenView(nm::addr::moves_page_screen_record).cursor()).a);
        nm::view::MenuRowView(row6).list_count() = (s16)n_groups;
        nm::view::MenuRowView(row6).word_78() = 1;
        nm::view::MenuRowView(row6).choice() = 0;
        nm::view::MenuRowView(row6).kind_data() = 0;
        nm::view::MenuRowView(row6).alpha() = 0xFFu;
        nm::view::MenuRowView(row6).flags() = (u16)(nm::view::MenuRowView(row6).flags() & 0xFFD0u);
        native::menu_start_row_slide((s32)row6, 3, 0x50, 0xA0);
        u32 sel_def = static_cast<u32>(P<void>(nm::view::MenuRowView(sel_row).def()).a);
        nm::view::MenuRowView(row6).x() = (f32)(nm::view::RowStylePointView(sel_def)[0].x() - 0x54);
        nm::view::MenuRowView(row6).y() = (f32)nm::view::RowStylePointView(sel_def)[0].y();
        native::mn_set_row_layer((s32)row6, 0);
        nm::view::MenuRowView(row6).word_5c() = nm::view::MenuRowDefView(nm::view::MenuRowView(row6).def()).word_4();
        nm::moves_page_cursor() = 6;
        return 0x22;
    }
    case 0x43C: {
        u32 rows = static_cast<u32>(nm::move_page_rows());
        u32 row6 = rows + 6u * 0x88u;
        u32 row7 = rows + 7u * 0x88u;
        native::menu_start_row_slide((s32)row6, 0, 0x30, 0xC0);
        s32 w4 = (s32)nm::view::MenuRowDefView(nm::view::MenuRowView(row6).def()).word_4();
        nm::view::MenuRowView(row6).word_5c() = (s16)(((w4 * 4) / 3) + ((w4 * 4) >> 31));
        native::mn_set_row_layer((s32)row6, -4);
        u32 def6 = static_cast<u32>(P<void>(nm::view::MenuRowView(row6).def()).a);
        s32 ch6 = nm::view::MenuRowView(row6).choice();
        nm::view::MenuRowView(row6).x() = (f32)nm::view::MenuRowDefView(def6).x();
        s16 def6_y = nm::view::MenuRowDefView(def6).y();
        s32 top6 = nm::view::MenuRowView(row6).list_top();
        nm::view::MenuRowView(row6).flags() = (u16)(nm::view::MenuRowView(row6).flags() | 2u);
        nm::view::MenuRowView(row6).kind_data() = 1;
        nm::view::MenuRowView(row7).label() = 0x5A00;
        nm::view::MenuRowView(row6).y() = (f32)def6_y;
        u16 base_kd = *P<u16>(static_cast<u32>(nm::move_page_rows()) + 0x62);
        u8 used_grp = *P<u8>(nm::addr::moves_page_used_groups + (u32)(top6 + ch6));
        nm::view::MenuRowView(row7).kind_data() = (u16)(base_kd + used_grp);
        u16 grp = nm::view::MenuRowView(row7).kind_data();
        nm::view::MenuRowView(row7).list_top() = 0;
        s32 n_slots = native::wrs_list_group_slots((s32)grp);
        nm::view::MenuRowView(row7).list_count() = (s16)n_slots;
        nm::view::MenuRowView(row7).choice() = 0;
        nm::view::MenuRowView(row7).alpha() = 0xFFu;
        nm::view::MenuRowView(row7).flags() = (u16)(nm::view::MenuRowView(row7).flags() & 0xFFD0u);
        native::menu_start_row_slide((s32)row7, 3, 0x50, 0xA0);
        u32 def6_a = static_cast<u32>(P<void>(nm::view::MenuRowView(row6).def()).a);
        nm::view::MenuRowView(row7).x() = (f32)nm::view::RowStylePointView(def6_a)[0].x();
        u32 def6_b = static_cast<u32>(P<void>(nm::view::MenuRowView(row6).def()).a);
        nm::view::MenuRowView(row7).y() = (f32)nm::view::RowStylePointView(def6_a)[0].y();
        nm::view::MenuRowView(row7).word_5c() = (u16)((s32)((u32)nm::view::MenuRowDefView(def6_b).word_4() * 3u) / 4);
        u32 rows2 = static_cast<u32>(nm::move_page_rows());
        nm::moves_page_cursor() = 7;
        nm::view::MenuRowView(rows2)[8u].word_78() = -1;
        return 0x22;
    }
    case 0x43D: {
        u32 rows = static_cast<u32>(nm::move_page_rows());
        u32 row7 = rows + 7u * 0x88u;
        u32 row8 = rows + 8u * 0x88u;
        if (nm::view::MenuRowView(row7).kind_data() == 0x20u) {
            u8 slot_id = *P<u8>((u32)nm::group_slots() + (u32)(nm::view::MenuRowView(row7).list_top() + nm::view::MenuRowView(row7).choice()));
            u32 choice_row = (u32)(nm::move_choice_screen_cursor() * 0x88) + (u32)nm::move_choice_screen_rows();
            nm::view::MenuRowView(choice_row).kind_data_s() = (s16)slot_id;
            if (native::qcs_find_moves_page_entry((s32)slot_id) != 0) {
                *P<s16>(nm::addr::scene_cast_work) = 0;
                *P<s16>(nm::addr::scene_cast_work_slot_id) = (s16)slot_id;
            } else {
                *P<s16>(nm::addr::scene_cast_work) = (s16)slot_id;
                *P<s16>(nm::addr::scene_cast_work_slot_id) = 0;
            }
            s16 hist = nm::screen_history_count();
            if (hist > 0) {
                nm::screen_history_count() = (s16)(hist - 1);
            }
            nm::menu_sound() = 0x402;
            return 0x200;
        }
        if (native::menu_cursor_pick_not_edit_buffer() != 0) {
            s16 hist = nm::screen_history_count();
            if (hist > 0) {
                nm::screen_history_count() = (s16)(hist - 1);
            }
            return 0x22;
        }
        nm::view::MenuRowView(row7).kind_data() = (u16)(nm::view::MenuRowView(row7).kind_data() | 0x8000u);
        native::menu_start_row_slide((s32)row7, 0, 0x10, 0xE0);
        u32 def7 = static_cast<u32>(P<void>(nm::view::MenuRowView(row7).def()).a);
        s32 ch7 = nm::view::MenuRowView(row7).choice();
        nm::view::MenuRowView(row7).x() = (f32)nm::view::RowStylePointView(def7)[0].x();
        u32 def7_2 = static_cast<u32>(P<void>(nm::view::MenuRowView(row7).def()).a);
        nm::view::MenuRowView(row7).y() = (f32)nm::view::RowStylePointView(def7)[0].y();
        s32 top7 = nm::view::MenuRowView(row7).list_top();
        u32 grp_slots = (u32)nm::group_slots();
        nm::view::MenuRowView(row7).word_5c() = nm::view::MenuRowDefView(def7_2).word_4();
        u8 slot_id = *P<u8>(grp_slots + (u32)(top7 + ch7));
        u32 moveset = (u32)nm::edited_moveset();
        nm::view::MenuRowView(row8).kind_data() = (s16)slot_id;
        u16 move_val = *P<u16>(moveset + (u32)slot_id * 2u);
        s32 choice_pos = native::qcs_find_in_choice_list((s32)(move_val & 0xFFFu));
        native::menu_set_list_row_position((s32)row8, 9, choice_pos);
        nm::view::MenuRowView(row8).value() = 0;
        native::menu_start_row_slide((s32)row8, 3, 0x50, 0xA0);
        s32 ch7_2 = nm::view::MenuRowView(row7).choice();
        f32 x7 = nm::view::MenuRowView(row7).x();
        f32 y7 = nm::view::MenuRowView(row7).y();
        nm::view::MenuRowView(row8).alpha() = 0xFFu;
        nm::view::MenuRowView(row8).x() = x7;
        nm::view::MenuRowView(row8).flags() = (u16)(nm::view::MenuRowView(row8).flags() & 0xFFD0u);
        nm::view::MenuRowView(row8).y() = y7 + (f32)(ch7_2 * 0x19) + 12.0f;
        nm::moves_page_cursor() = 8;
        return 0x22;
    }
    default:
        return 0x22;
    }
}

// func_8013D534 (make_picture_widget_own_size)
// Build a picture widget sized from the picture file itself: load picture and palette,
// write a unit quad whose texture coordinates span the picture (a rotated layout when
// `mirror` is set), and emit the texture load and draw commands.
void cfg_make_picture_widget_own_size(s32 pool, s32 index, s32 x, s32 y, u16 picture_file, u16 palette_file, s32 mirror) {
    u32 widget = (u32)native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0u) {
        return;
    }

    // Reset the widget and make sure it owns four vertices.
    u32 draw_obj = static_cast<u32>(P<void>(nm::view::WidgetView(widget).draw_object()).a);
    nm::view::WidgetView(widget).mode() = (s8)0x80;
    nm::view::WidgetView(widget).effects() = 0;
    if (draw_obj != 0u) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }

    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(widget).display_list()).a);
    *P<u32>(dl) = 0xDF000000u;
    nm::view::GfxView(dl).w1_u() = 0u;

    if (nm::view::WidgetView(widget).vertex_count() < 4) {
        s32 verts = nm::view::WidgetView(widget).vertices();
        if (verts != 0) {
            native::mem_heap_free(P<void>(verts));
            nm::view::WidgetView(widget).vertices() = 0;
        }
        nm::view::WidgetView(widget).vertex_count() = 4;
        nm::view::WidgetView(widget).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x40));
    }

    // Transform and picture.
    nm::view::WidgetView(widget).scale_x() = 1.0f;
    s32 scale_x_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_x()));
    nm::view::WidgetView(widget).x() = (f32)x;
    nm::view::WidgetView(widget).unknown_21() = 1;
    nm::view::WidgetView(widget).y() = (f32)y;
    nm::view::WidgetView(widget).angle() = 0.0f;    nm::view::WidgetView(widget).scale_y() = 1.0f;
    s32 scale_y_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_y()));
    s32 wx_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).x()));
    s32 wy_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).y()));
    s32 angle_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).angle()));

    f32 m[4][4];
    native::chs_make_widget_matrix_native(m, nm_arg<f32>(wx_bits), nm_arg<f32>(wy_bits), nm_arg<f32>(angle_bits), nm_arg<f32>(scale_x_bits), nm_arg<f32>(scale_y_bits));
    native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, widget + 0xA4u);

    s32 handle = (s32)(widget + 0xE4);
    native::sls_release_widget_picture(handle);
    nm::view::WidgetView(widget).picture_file() = picture_file;
    nm::view::WidgetView(widget).palette_file() = palette_file;
    native::glc_get_widget_picture((s32)(s16)picture_file, (s32)(s16)palette_file, handle, 0);

    // Quad vertices from the picture's dimensions.
    u32 picture = static_cast<u32>(P<void>(nm::view::WidgetView(widget).picture()).a);
    s32 pic_w = (s32)nm::view::SmallPictureHeaderView(picture).width_minus1() + 1;
    s32 pic_h = (s32)nm::view::SmallPictureHeaderView(picture).height_minus1() + 1;
    s16 s_max = (s16)(pic_w << 5);
    s16 t_max = (s16)(pic_h << 5);
    u32 verts = static_cast<u32>(nm::view::WidgetView(widget).vertices());

    if (mirror != 0) {
        write_vtx(verts + 0x00, -2, 0, 0, 0, 0, t_max, 0xFF, 0xFF, 0xFF, 0xFF);
        write_vtx(verts + 0x10,  2, 0, 0, 0, 0,     0, 0xFF, 0xFF, 0xFF, 0xFF);
        write_vtx(verts + 0x20, -2, 1, 0, 0, s_max, t_max, 0xFF, 0xFF, 0xFF, 0xFF);
        write_vtx(verts + 0x30,  2, 1, 0, 0, s_max,     0, 0xFF, 0xFF, 0xFF, 0xFF);
    } else {
        write_vtx(verts + 0x00, 0, -2, 0, 0, 0,     0, 0xFF, 0xFF, 0xFF, 0xFF);
        write_vtx(verts + 0x10, 1, -2, 0, 0, s_max, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        write_vtx(verts + 0x20, 0,  2, 0, 0, 0,     t_max, 0xFF, 0xFF, 0xFF, 0xFF);
        write_vtx(verts + 0x30, 1,  2, 0, 0, s_max, t_max, 0xFF, 0xFF, 0xFF, 0xFF);
    }

    // Texture load parameters and the display list.
    s32 width_rounded = (pic_w < 0) ? (pic_w + 0xF) : pic_w;
    s32 row_words = width_rounded >> 4;
    s32 dxt_num = (row_words > 0) ? (row_words + 0x7FF) : 0x800;
    s32 last_texel = (((pic_w * pic_h) + 3) >> 2) - 1;
    if (last_texel >= 0x800) {
        last_texel = 0x7FF;
    }
    s32 dxt = (row_words > 0) ? (LIFT_DIV(dxt_num, row_words) & 0xFFF) : (dxt_num & 0xFFF);

    dl = static_cast<u32>(P<void>(nm::view::WidgetView(widget).display_list()).a);
    emit_gfx(dl, 0xE3000A01u, 0u);
    emit_gfx(dl, 0xFA000000u, 1u);
    emit_gfx(dl, 0xFC40C281u, 0xFF87F7FBu);
    emit_gfx(dl, 0xE200001Cu, 0x00504240u);
    emit_gfx(dl, 0xE3001001u, 0x00008000u);
    emit_gfx(dl, 0xFD100000u, (u32)nm::view::WidgetView(widget).palette() - kAddrKseg0);
    emit_gfx(dl, 0xE8000000u, 0u);
    emit_gfx(dl, 0xF5000100u, 0x07000000u);
    emit_gfx(dl, 0xE6000000u, 0u);
    emit_gfx(dl, 0xF0000000u, 0x0703C000u);
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xFD500000u, (u32)static_cast<s32>(P<void>(nm::view::WidgetView(widget).picture()).a) - 0x80000000u + 0x8u);
    emit_gfx(dl, 0xF5500000u, 0x07080200u);
    emit_gfx(dl, 0xE6000000u, 0u);
    emit_gfx(dl, 0xF3000000u, ((((u32)last_texel & 0xFFFu) << 12) | 0x07000000u | (u32)dxt));
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, ((((u32)((pic_w >> 1) + 7) >> 3) << 9) | 0xF5400000u), 0x00080200u);
    emit_gfx(dl, 0xF2000000u, ((((u32)((pic_w - 1) * 4) & 0xFFFu) << 12) | ((u32)((pic_h - 1) * 4) & 0xFFFu)));
    u32 vtx_phys = (u32)native::os_virtual_to_physical((s32)nm::view::WidgetView(widget).vertices());
    emit_gfx(dl, 0x01004008u, vtx_phys);
    emit_gfx(dl, 0x06000402u, 0x00020406u);
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xDF000000u, 0u);
}

// Host-string variant of cfg_build_big_font_text.
s32 cfg_build_big_font_text_host(P<void> text_object, s32 size, s32 height, const u8* text, s32 proportional) {
    s32 length = static_cast<s32>(std::strlen(reinterpret_cast<const char*>(text)));
    if (length == 0) {
        return -1;
    }

    // Ensure enough vertices and look up every character's glyph (page row and column).
    s32 needed_verts = length * 4;
    if (nm::view::BoneView(text_object).vertex_count() < needed_verts) {
        s32 old_verts = nm::view::BoneView(text_object).vertices();
        if (old_verts != 0) {
            native::mem_heap_free(old_verts);
            nm::view::BoneView(text_object).vertices() = 0;
        }
        nm::view::BoneView(text_object).vertex_count() = (s8)needed_verts;
        nm::view::BoneView(text_object).vertices() = static_cast<s32>(native::mem_heap_alloc(((s32)((u32)length << 26)) >> 20));
    }

    std::vector<nm::GlyphCell> glyphs(static_cast<size_t>(length));
    for (s32 i = 0; i < length; ++i) {
        u8 ch = text[i];
        glyphs[static_cast<size_t>(i)] = native::sls_find_big_font_glyph_native((s32)ch);
    }

    // Common render state and palette.
    u32 dl = static_cast<u32>(nm::view::BoneView(text_object).display_list());
    s32 vtx_cursor = nm::view::BoneView(text_object).vertices();
    u32 palette_phys = (u32)nm::big_font_palette() - kAddrKseg0;

    emit_gfx(dl, 0xE3000A01u, 0u);
    emit_gfx(dl, 0xFC40C281u, 0xFF87FFFFu);
    emit_gfx(dl, 0xE200001Cu, 0x00504240u);
    emit_gfx(dl, 0xE3001001u, 0x00008000u);
    emit_gfx(dl, 0xFD100000u, palette_phys);
    emit_gfx(dl, 0xE8000000u, 0u);
    emit_gfx(dl, 0xF5000100u, 0x07000000u);
    emit_gfx(dl, 0xE6000000u, 0u);
    emit_gfx(dl, 0xF0000000u, 0x0703C000u);
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xE3000800u, 0x00800000u);

    s32 total_width = 0;
    // For each font page: lay out its glyph quads, then load the page and draw them.
    for (s32 page = 0; page < 0x16; ++page) {
        s32 page_verts = 0;
        total_width = 0;
        s32 batch_vtx = vtx_cursor;

        if (proportional != 0) {
            for (s32 k = 0; k < length; ++k) {
                s32 row = glyphs[static_cast<size_t>(k)].row;
                s32 col = glyphs[static_cast<size_t>(k)].col;
                s32 margin_off = ((row * 5) + col) * 8;
                s32 left_prod = *P<s32>(nm::addr::big_font_glyph_margins + (u32)margin_off) * size;
                s32 draw_x = total_width - (((s32)MULT_HI(left_prod, 0x2AAAAAAB) >> 2) - (left_prod >> 31));
                if (row == page) {
                    page_verts += 4;
                    native::hfs_add_big_glyph_quad(row, col, vtx_cursor, draw_x, 0, size, height, -1);
                    vtx_cursor += 0x40;
                }
                s32 right_prod = *P<s32>(nm::addr::big_font_glyph_second_margins + (u32)margin_off) * size;
                total_width = draw_x + (size - (((s32)MULT_HI(right_prod, 0x2AAAAAAB) >> 2) - (right_prod >> 31)));
            }
        } else {
            for (s32 k = 0; k < length; ++k) {
                s32 row = glyphs[static_cast<size_t>(k)].row;
                s32 col = glyphs[static_cast<size_t>(k)].col;
                if (row == page) {
                    page_verts += 4;
                    native::hfs_add_small_glyph_quad(row, col, vtx_cursor, total_width, 0, size, height, -1);
                    vtx_cursor += 0x40;
                }
                total_width += size;
            }
        }

        if (page_verts != 0) {
            u32 block_phys = (u32)*P<s32>(nm::addr::big_font_glyph_blocks + (u32)(page * 4)) - kAddrKseg0;
            emit_gfx(dl, 0xFD500000u, block_phys);
            emit_gfx(dl, 0xF5500000u, 0x07080200u);
            emit_gfx(dl, 0xE6000000u, 0u);
            emit_gfx(dl, 0xF3000000u, 0x072FF100u);
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, 0xF5401000u, 0x00080200u);
            emit_gfx(dl, 0xF2000000u, 0x001FC05Cu);

            while (page_verts > 0) {
                s32 chunk = (page_verts < 0x21) ? page_verts : 0x20;
                u32 vtx_w0 = (((u32)chunk & 0xFFu) << 12) | (((u32)chunk & 0x7Fu) * 2u) | 0x01000000u;
                u32 vtx_phys = (u32)native::os_virtual_to_physical(batch_vtx);
                emit_gfx(dl, vtx_w0, vtx_phys);

                for (s32 v = 0; v < chunk; v += 4) {
                    u32 v0 = ((u32)(v * 2) & 0xFFu) << 16;
                    u32 v1 = (u32)(v * 2 + 2) & 0xFFu;
                    u32 v2 = (u32)(v * 2 + 4) & 0xFFu;
                    u32 v3 = (u32)(v * 2 + 6) & 0xFFu;
                    emit_gfx(dl, 0x06000000u | v0 | (v2 << 8) | v1, v0 | (v3 << 8) | v2);
                }

                page_verts -= 0x20;
                batch_vtx += 0x200;
            }
        }
    }

    // Close the display list.
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xE3000800u, 0u);
    emit_gfx(dl, 0xDF000000u, 0u);
    return total_width;
}

// func_80143628 (build_big_font_text)
// Build a text object's mesh and display list from the big font: one quad per character,
// grouped by the 22 font texture pages. With `proportional` set, each glyph's measured
// margins (scaled by size / 24) tighten the spacing. Returns the text width, or -1 for an
// empty string.
s32 cfg_build_big_font_text(P<void> text_object, s32 size, s32 height, s32 text, s32 proportional) {
    s32 length = native::str_length(text);
    if (length == 0) {
        return -1;
    }

    // Ensure enough vertices and look up every character's glyph (page row and column).
    s32 needed_verts = length * 4;
    if (nm::view::BoneView(text_object).vertex_count() < needed_verts) {
        s32 old_verts = nm::view::BoneView(text_object).vertices();
        if (old_verts != 0) {
            native::mem_heap_free(old_verts);
            nm::view::BoneView(text_object).vertices() = 0;
        }
        nm::view::BoneView(text_object).vertex_count() = (s8)needed_verts;
        nm::view::BoneView(text_object).vertices() = static_cast<s32>(native::mem_heap_alloc(((s32)((u32)length << 26)) >> 20));
    }

    std::vector<nm::GlyphCell> glyphs(static_cast<size_t>(length));
    for (s32 i = 0; i < length; ++i) {
        u8 ch = *P<u8>((u32)text + (u32)i);
        glyphs[static_cast<size_t>(i)] = native::sls_find_big_font_glyph_native((s32)ch);
    }

    // Common render state and palette.
    u32 dl = static_cast<u32>(nm::view::BoneView(text_object).display_list());
    s32 vtx_cursor = nm::view::BoneView(text_object).vertices();
    u32 palette_phys = (u32)nm::big_font_palette() - kAddrKseg0;

    emit_gfx(dl, 0xE3000A01u, 0u);
    emit_gfx(dl, 0xFC40C281u, 0xFF87FFFFu);
    emit_gfx(dl, 0xE200001Cu, 0x00504240u);
    emit_gfx(dl, 0xE3001001u, 0x00008000u);
    emit_gfx(dl, 0xFD100000u, palette_phys);
    emit_gfx(dl, 0xE8000000u, 0u);
    emit_gfx(dl, 0xF5000100u, 0x07000000u);
    emit_gfx(dl, 0xE6000000u, 0u);
    emit_gfx(dl, 0xF0000000u, 0x0703C000u);
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xE3000800u, 0x00800000u);

    s32 total_width = 0;
    // For each font page: lay out its glyph quads, then load the page and draw them.
    for (s32 page = 0; page < 0x16; ++page) {
        s32 page_verts = 0;
        total_width = 0;
        s32 batch_vtx = vtx_cursor;

        if (proportional != 0) {
            for (s32 k = 0; k < length; ++k) {
                s32 row = glyphs[static_cast<size_t>(k)].row;
                s32 col = glyphs[static_cast<size_t>(k)].col;
                s32 margin_off = ((row * 5) + col) * 8;
                s32 left_prod = *P<s32>(nm::addr::big_font_glyph_margins + (u32)margin_off) * size;
                s32 draw_x = total_width - (((s32)MULT_HI(left_prod, 0x2AAAAAAB) >> 2) - (left_prod >> 31));
                if (row == page) {
                    page_verts += 4;
                    native::hfs_add_big_glyph_quad(row, col, vtx_cursor, draw_x, 0, size, height, -1);
                    vtx_cursor += 0x40;
                }
                s32 right_prod = *P<s32>(nm::addr::big_font_glyph_second_margins + (u32)margin_off) * size;
                total_width = draw_x + (size - (((s32)MULT_HI(right_prod, 0x2AAAAAAB) >> 2) - (right_prod >> 31)));
            }
        } else {
            for (s32 k = 0; k < length; ++k) {
                s32 row = glyphs[static_cast<size_t>(k)].row;
                s32 col = glyphs[static_cast<size_t>(k)].col;
                if (row == page) {
                    page_verts += 4;
                    native::hfs_add_small_glyph_quad(row, col, vtx_cursor, total_width, 0, size, height, -1);
                    vtx_cursor += 0x40;
                }
                total_width += size;
            }
        }

        if (page_verts != 0) {
            u32 block_phys = (u32)*P<s32>(nm::addr::big_font_glyph_blocks + (u32)(page * 4)) - kAddrKseg0;
            emit_gfx(dl, 0xFD500000u, block_phys);
            emit_gfx(dl, 0xF5500000u, 0x07080200u);
            emit_gfx(dl, 0xE6000000u, 0u);
            emit_gfx(dl, 0xF3000000u, 0x072FF100u);
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, 0xF5401000u, 0x00080200u);
            emit_gfx(dl, 0xF2000000u, 0x001FC05Cu);

            while (page_verts > 0) {
                s32 chunk = (page_verts < 0x21) ? page_verts : 0x20;
                u32 vtx_w0 = (((u32)chunk & 0xFFu) << 12) | (((u32)chunk & 0x7Fu) * 2u) | 0x01000000u;
                u32 vtx_phys = (u32)native::os_virtual_to_physical(batch_vtx);
                emit_gfx(dl, vtx_w0, vtx_phys);

                for (s32 v = 0; v < chunk; v += 4) {
                    u32 v0 = ((u32)(v * 2) & 0xFFu) << 16;
                    u32 v1 = (u32)(v * 2 + 2) & 0xFFu;
                    u32 v2 = (u32)(v * 2 + 4) & 0xFFu;
                    u32 v3 = (u32)(v * 2 + 6) & 0xFFu;
                    emit_gfx(dl, 0x06000000u | v0 | (v2 << 8) | v1, v0 | (v3 << 8) | v2);
                }

                page_verts -= 0x20;
                batch_vtx += 0x200;
            }
        }
    }

    // Close the display list.
    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0xE3000800u, 0u);
    emit_gfx(dl, 0xDF000000u, 0u);
    return total_width;
}

// func_800DB2A4 (draw_image_in_tiles_rotated)
// Draw an image as a grid of 64-pixel-wide texture tiles, scaled to width x height around a
// centre point and optionally rotated by `angle` (rotated tiles are widened by 1.5 in x for
// the screen's aspect). Each tile is loaded and drawn as a screen-space quad.
void cfg_draw_image_in_tiles_rotated(P<P<void>> display_list, s32 image, s32 format_16bit, s32 centre_x, s32 centre_y, s32 image_width, s32 image_height, u32 width, u32 height, s32 arg9, s32 angle) {
    f32 cos_angle = 0.0f;
    f32 sin_angle = 0.0f;

    u32 dl = *P<u32>(display_list.a);

    // Sine and cosine of the rotation, tile size and scale factors.
    if (angle != 0) {
        f32 rad = (f32)((f64)angle * nm::f64_0p0017453277777777778());
        sin_angle = native::math_sinf(rad);
        cos_angle = native::math_cosf(rad);
    }

    s32 tile_rows = (format_16bit != 0) ? 0x18 : 0x30;
    s32 tile_width = 0x40;
    f32 scale_y = (f32)((f64)(s32)height / (f64)image_height);
    f32 scale_x = (f32)((f64)(s32)width / (f64)image_width);

    emit_gfx(dl, 0xDE000000u, 0x000F3748u);

    // Tile loop: clip the tile to the image, load it, compute its scaled rectangle.
    if (image_height >= 0) {
        s32 tile_top = 0;
        do {
            if (image_width >= 0) {
                s32 tile_left = 0;
                s32 tile_bottom = tile_top + tile_rows;
                u32 top_t = ((u32)(tile_top << 21)) >> 16;
                s32 prev_left = -1;
                do {
                    s32 tile_top_m1 = tile_top - 1;
                    s32 next_right = tile_left + tile_width;
                    if (image_width < next_right) {
                        next_right = image_width;
                    }
                    s32 next_bottom = tile_top + tile_rows;
                    if (image_height < next_bottom) {
                        next_bottom = image_height;
                    }
                    s32 tile_right = tile_left + tile_width;
                    s32 tile_right_m1 = tile_right - 1;
                    if (image_width - 1 < tile_right_m1) {
                        tile_right_m1 = image_width - 1;
                    }
                    s32 tile_bottom_m1 = tile_bottom - 1;
                    if (image_height - 1 < tile_bottom_m1) {
                        tile_bottom_m1 = image_height - 1;
                    }

                    emit_gfx(dl, 0xE7000000u, 0u);
                    native::gcf_load_texture_tile_dl(dl, image, format_16bit, arg9, static_cast<s32>(prev_left & (~prev_left >> 31)), static_cast<s32>(tile_top_m1 & (~tile_top_m1 >> 31)), next_right, next_bottom);

                    f32 half_w = (f32)((s32)(width + (width >> 31)) >> 1);
                    f32 half_h = (f32)((s32)(height + (height >> 31)) >> 1);
                    f32 left_fc = ((f32)tile_left * scale_x) - half_w;
                    f32 top_fc = ((f32)tile_top * scale_y) - half_h;
                    f32 right_scaled = (f32)tile_right * scale_x;
                    f32 wf = (f32)(s32)width;
                    if (!(right_scaled <= wf)) {
                        right_scaled = wf;
                    }
                    f32 bottom_scaled = (f32)tile_bottom * scale_y;
                    f32 hf = (f32)(s32)height;
                    if (!(bottom_scaled <= hf)) {
                        bottom_scaled = hf;
                    }
                    f32 right_fc = right_scaled - half_w;
                    f32 bottom_fc = bottom_scaled - half_h;

                    u32 left_s = (u32)tile_left << 21;
                    u32 right_s = (u32)tile_right_m1 << 21;
                    u32 bottom_t = ((u32)(tile_bottom_m1 << 21)) >> 16;

                    // Unrotated tiles are axis-aligned; rotated ones have each corner turned around the centre.
                    if (angle == 0) {
                        f32 cx = (f32)centre_x;
                        f32 cy = (f32)centre_y;
                        u32 y0 = (u32)LIFT_TRUNC_W_S((cy + top_fc) * 4.0f) & 0xFFFFu;
                        u32 y1 = (u32)LIFT_TRUNC_W_S((cy + bottom_fc) * 4.0f) & 0xFFFFu;
                        u32 x0 = (u32)LIFT_TRUNC_W_S((cx + left_fc) * 4.0f) << 16;
                        u32 x1 = (u32)LIFT_TRUNC_W_S((cx + right_fc) * 4.0f) << 16;

                        emit_gfx(dl, 0x02180000u, y0 | x0);
                        emit_gfx(dl, 0x02180002u, y0 | x1);
                        emit_gfx(dl, 0x02180004u, y1 | x0);
                        emit_gfx(dl, 0x02180006u, y1 | x1);
                        emit_gfx(dl, 0x02140000u, top_t | left_s);
                        emit_gfx(dl, 0x02140002u, top_t | right_s);
                        emit_gfx(dl, 0x02140004u, bottom_t | left_s);
                        emit_gfx(dl, 0x02140006u, bottom_t | right_s);
                        emit_gfx(dl, 0x07000206u, 0x00000604u);
                    } else {
                        f32 lc = left_fc * cos_angle;
                        f32 ls = left_fc * sin_angle;
                        f32 rc = right_fc * cos_angle;
                        f32 rs = right_fc * sin_angle;
                        f32 tc = top_fc * cos_angle;
                        f32 ts = top_fc * sin_angle;
                        f32 bc = bottom_fc * cos_angle;
                        f32 bs = bottom_fc * sin_angle;
                        f32 cx = (f32)centre_x;
                        f32 cy = (f32)centre_y;

                        f32 c0x = cx + ((lc + ts) * 1.5f);
                        f32 c1x = cx + ((rc + ts) * 1.5f);
                        f32 c2x = cx + ((lc + bs) * 1.5f);
                        f32 c3x = cx + ((rc + bs) * 1.5f);
                        f32 c0y = cy + (tc - ls);
                        f32 c1y = cy + (tc - rs);
                        f32 c2y = cy + (bc - ls);
                        f32 c3y = cy + (bc - rs);

                        emit_gfx(dl, 0x02180000u, ((u32)LIFT_TRUNC_W_S(c0y * 4.0f) & 0xFFFFu) | ((u32)LIFT_TRUNC_W_S(c0x * 4.0f) << 16));
                        emit_gfx(dl, 0x02180002u, ((u32)LIFT_TRUNC_W_S(c1y * 4.0f) & 0xFFFFu) | ((u32)LIFT_TRUNC_W_S(c1x * 4.0f) << 16));
                        emit_gfx(dl, 0x02180004u, ((u32)LIFT_TRUNC_W_S(c2y * 4.0f) & 0xFFFFu) | ((u32)LIFT_TRUNC_W_S(c2x * 4.0f) << 16));
                        emit_gfx(dl, 0x02180006u, ((u32)LIFT_TRUNC_W_S(c3y * 4.0f) & 0xFFFFu) | ((u32)LIFT_TRUNC_W_S(c3x * 4.0f) << 16));
                        emit_gfx(dl, 0x02140000u, top_t | left_s);
                        emit_gfx(dl, 0x02140002u, top_t | right_s);
                        emit_gfx(dl, 0x02140004u, bottom_t | left_s);
                        emit_gfx(dl, 0x02140006u, bottom_t | right_s);
                        emit_gfx(dl, 0x07000206u, 0x00000604u);
                    }

                    tile_left += tile_width;
                    prev_left = tile_left - 1;
                } while (image_width >= tile_left);
            }
            tile_top += tile_rows;
        } while (image_height >= tile_top);
    }

    *P<u32>(display_list.a) = dl;
}

// func_80113DE0 (draw_intro_burning_logo)
// Draw the intro's burning logo layer: a shaking full-screen background, the logo growing in
// with fading alpha plus two turned highlight quads, and a flame texture scrolling across in
// three overlapping bands.
void cfg_draw_intro_burning_logo(P<P<s32>> list, P<void> layer) {
    // Common state and the background picture with a per-frame shake.
    u32 dl = *P<u32>(list.a);
    emit_gfx(dl, 0xDE000000u, 0x000F3780u);
    emit_gfx(dl, 0xDE000000u, 0x000F3748u);
    emit_gfx(dl, 0xDE000000u, 0x0012E248u);

    if (const nm::PictureData bg = native::eng_picture_file_palette_and_pixels_native(0xE6); bg.picture != 0) {
        s32 phase = (s32)(static_cast<u16>(nm::view::IntroLayerView(layer).frame()) & 0x1Fu);
        s32 shake = 0;
        if ((u32)(phase - 5) < 3u) {
            shake = -2;
        } else if ((u32)(phase - 0x14) < 3u || (u32)(phase - 0x19) < 3u) {
            shake = 4;
        }
        native::rom_draw_image_in_tiles_scaled_dl(dl, bg.pixels, 0, shake, 0, 0x80, 0x60, 0x1E0, 0xF0, 0x80);
    }

    // Logo picture growing from the layer's scale, with two rotating glints.
    if (const nm::PictureData logo = native::eng_picture_file_palette_and_pixels_native(0xE5); logo.picture != 0) {
        emit_gfx(dl, 0xFD500000u, (u32)logo.pixels - kAddrKseg0);
        emit_gfx(dl, 0xF5500000u, 0x07000000u);
        emit_gfx(dl, 0xE6000000u, 0u);
        emit_gfx(dl, 0xF3000000u, 0x073FF100u);
        emit_gfx(dl, 0xE7000000u, 0u);
        emit_gfx(dl, 0xF5401000u, 0u);
        emit_gfx(dl, 0xF2000000u, 0x001FC07Cu);
        emit_gfx(dl, 0xFB000000u, 0x000000FFu);

        s32 scale = (s32)nm::view::IntroLayerView(layer).scale();
        s32 grow = 0x180 - scale;
        s32 grow_x = grow * 0xC0;
        s32 grow_x_adj = (grow_x < 0) ? (grow_x + 0xFF) : grow_x;
        s32 grow_y_adj = (grow < 0) ? (grow + 7) : grow;
        u16 lframe = static_cast<u16>(nm::view::IntroLayerView(layer).frame());

        s32 left = ((lframe & 0x10u) == 0) ? (0x100 - (grow_x_adj >> 8)) : 0x40;
        s32 top = ((lframe & 8u) == 0) ? (0xC0 - (grow_y_adj >> 3)) : 0xA0;
        u32 x0 = (u32)left << 18;
        u32 x1 = (u32)(left + (grow_x_adj >> 8)) << 18;
        u32 y0 = ((u32)(top << 18)) >> 16;
        u32 y1 = ((u32)((top + (grow_y_adj >> 3)) << 18)) >> 16;

        emit_gfx(dl, 0xFA000000u, (u32)(0xFF - scale) & 0xFFu);
        emit_gfx(dl, 0x02180000u, y0 | x0);
        emit_gfx(dl, 0x02180002u, y0 | x1);
        emit_gfx(dl, 0x02180004u, y1 | x0);
        emit_gfx(dl, 0x02180006u, y1 | x1);
        emit_gfx(dl, 0x02140000u, 0u);
        emit_gfx(dl, 0x02140002u, 0x10000000u);
        emit_gfx(dl, 0x02140004u, 0x00000400u);
        emit_gfx(dl, 0x02140006u, 0x10000400u);
        emit_gfx(dl, 0x07000206u, 0x00000604u);
        emit_gfx(dl, 0xFA000000u, 0x000000FFu);

        native::agm_draw_turned_screen_quad_dl(dl, 0x168, 0x3C, (s32)nm::view::IntroLayerView(layer).angle(), 0x80, 0x20, 0x80, 0x20);
        native::agm_draw_turned_screen_quad_dl(dl, 0x178, 0x2C, (s32)nm::view::IntroLayerView(layer).angle(), 0x100, 0x40, 0x80, 0x20);
    }

    // Flame texture: up to three scrolling quads depending on how far it has travelled.
    if (const nm::PictureData flame = native::eng_picture_file_palette_and_pixels_native(0xE7); flame.picture != 0) {
        emit_gfx(dl, 0xFB000000u, 0xFF0000FFu);
        emit_gfx(dl, 0xFA000000u, 0xFFFF00FFu);
        emit_gfx(dl, 0xFD500000u, (u32)flame.pixels - kAddrKseg0);
        emit_gfx(dl, 0xF5500000u, 0x07000000u);
        emit_gfx(dl, 0xE6000000u, 0u);
        emit_gfx(dl, 0xF3000000u, 0x073FF100u);
        emit_gfx(dl, 0xE7000000u, 0u);
        emit_gfx(dl, 0xF5401000u, 0u);
        emit_gfx(dl, 0xF2000000u, 0x001FC07Cu);

        s32 scroll = (s32)nm::view::IntroLayerView(layer).frame() * 6;
        if (scroll < 0xA0) {
            u32 s0 = (u32)(scroll - 0x20) << 21;
            u32 s1 = (u32)(scroll + 0x20) << 21;
            emit_gfx(dl, 0x02180000u, 0x03C00000u);
            emit_gfx(dl, 0x02180002u, 0x07800000u);
            emit_gfx(dl, 0x02180004u, 0x03C003C0u);
            emit_gfx(dl, 0x02180006u, 0x078003C0u);
            emit_gfx(dl, 0x02140000u, s0);
            emit_gfx(dl, 0x02140002u, s1);
            emit_gfx(dl, 0x02140004u, s0 | 0x400u);
            emit_gfx(dl, 0x02140006u, s1 | 0x400u);
            emit_gfx(dl, 0x07000206u, 0x00000604u);
        }
        u32 scroll_m20 = (u32)(scroll - 0x20);
        if (scroll_m20 < 0xA0u) {
            u32 s0 = (u32)(scroll - 0x40) << 21;
            u32 s1 = scroll_m20 << 21;
            emit_gfx(dl, 0x02180000u, 0u);
            emit_gfx(dl, 0x02180002u, 0x01E00000u);
            emit_gfx(dl, 0x02180004u, 0x000003C0u);
            emit_gfx(dl, 0x02180006u, 0x01E003C0u);
            emit_gfx(dl, 0x02140000u, s0);
            emit_gfx(dl, 0x02140002u, s1);
            emit_gfx(dl, 0x02140004u, s0 | 0x400u);
            emit_gfx(dl, 0x02140006u, s1 | 0x400u);
            emit_gfx(dl, 0x07000206u, 0x00000604u);
        }
        if (scroll >= 0x40) {
            u32 s0 = (u32)(scroll - 0x40) << 21;
            u32 s1 = (u32)(scroll - 0xC0) << 21;
            emit_gfx(dl, 0x02180000u, 0u);
            emit_gfx(dl, 0x02180002u, 0x07800000u);
            emit_gfx(dl, 0x02180004u, 0x000003C0u);
            emit_gfx(dl, 0x02180006u, 0x078003C0u);
            emit_gfx(dl, 0x02140000u, s0);
            emit_gfx(dl, 0x02140002u, s1);
            emit_gfx(dl, 0x02140004u, s0 | 0x400u);
            emit_gfx(dl, 0x02140006u, s1 | 0x400u);
            emit_gfx(dl, 0x07000206u, 0x00000604u);
        }
    }

    // Restore state and hand back the cursor.
    emit_gfx(dl, 0xDE000000u, 0x0012E360u);
    *P<u32>(list.a) = dl;
}

// func_800E5890 (run_wrestler_state_step)
// Run one wrestler's state step for this frame. Publishes the step context (his record and
// slot, target, team mate, link and partner records, and this frame's control inputs),
// clears the per-frame flag bits, applies holds on play, updates derived values (quadrants,
// timers, spirit meter, distance and angle to the target) and finally calls the handler
// registered for his current state.
void cfg_run_wrestler_state_step(s32 slot) {
    // Fill the step context with the related slots, records and inputs.
    s32 slot_off = slot * 0x358;
    u32 own_rec = kAddrWrestlers + (u32)slot_off;

    nm::step_slot() = slot;
    s32 target_slot = nm::view::WrestlerView(own_rec).target_slot();
    nm::step_target_slot() = target_slot;
    s32 mate_slot = nm::view::WrestlerView(own_rec).partner_slot_c();
    nm::step_team_mate_slot() = mate_slot;
    s32 link_slot = nm::view::WrestlerView(own_rec).link_slot();
    nm::step_link_slot() = link_slot;
    s32 partner_slot = nm::view::WrestlerView(own_rec).partner_slot();

    s32 input_off = slot * 0x38;
    nm::step_his_record() = (s32)own_rec;
    nm::step_target_record() = (s32)(kAddrWrestlers + (u32)(target_slot * 0x358));
    nm::step_other_record_1() = (s32)(kAddrWrestlers + (u32)(mate_slot * 0x358));
    u32 his_rec = (u32)nm::step_his_record();
    nm::step_other_record_2() = (s32)(kAddrWrestlers + (u32)(link_slot * 0x358));
    nm::step_partner_slot() = partner_slot;
    nm::step_other_record_3() = (s32)(kAddrWrestlers + (u32)(partner_slot * 0x358));

    u32 input_base = nm::addr::control_history_held + (u32)input_off;
    nm::step_controls_held() = nm::view::ControlHistoryView(input_base).held_history();
    nm::step_controls_pressed() = nm::view::ControlHistoryView(input_base).held_prev();
    nm::step_controls_held_recent() = nm::view::ControlFrameInputView(input_base).held_recent();
    nm::step_controls_pressed_recent() = nm::view::ControlFrameInputView(input_base).pressed_recent();
    nm::step_controls_held_previous() = nm::view::ControlFrameInputView(input_base).held_prev();
    nm::step_stick_x() = (s32)nm::view::ControlFrameInputView(input_base).stick_x();
    nm::step_stick_y() = (s32)nm::view::ControlFrameInputView(input_base).stick_y();
    nm::step_taunt_input() = (s32)nm::view::ControlFrameInputView(input_base).flag_8();

    // Per-frame reset of transient flags on his record.
    const s32 partner_slot_c = nm::view::WrestlerView(his_rec).partner_slot_c();
    nm::view::WrestlerView(his_rec).tag_bits() = nm::view::WrestlerView(nm::addr::wrestler_records)[partner_slot_c].flags_80();

    his_rec = (u32)nm::step_his_record();
    nm::view::WrestlerView(his_rec).state_steps() = (u16)(nm::view::WrestlerView(his_rec).state_steps() + 1u);
    nm::view::WrestlerView(his_rec).tag_flags() = (u8)(nm::view::WrestlerView(his_rec).tag_flags() & 0xE7u);
    nm::view::WrestlerView(his_rec).flags_80() = (u16)(nm::view::WrestlerView(his_rec).flags_80() & 0xF810u);
    nm::view::WrestlerView(his_rec).area_bits() = (u16)(nm::view::WrestlerView(his_rec).area_bits() & 0xE7FFu);
    nm::view::WrestlerView(his_rec).flags_88() = (u16)(nm::view::WrestlerView(his_rec).flags_88() & 0xFFFEu);
    nm::view::WrestlerView(his_rec).meter_flags() = (u8)(nm::view::WrestlerView(his_rec).meter_flags() & 0xEFu);
    nm::view::WrestlerView(his_rec).run_flags() = (u16)(nm::view::WrestlerView(his_rec).run_flags() & 0xDFFFu);
    nm::view::WrestlerView(his_rec).cage_bits() = (u8)(nm::view::WrestlerView(his_rec).cage_bits() & 0xF3u);
    nm::view::WrestlerView(his_rec).flags_8a() = (u16)(nm::view::WrestlerView(his_rec).flags_8a() & 0x94FFu);
    nm::view::WrestlerView(his_rec).flags_8c() = (u16)(nm::view::WrestlerView(his_rec).flags_8c() & 0xFF97u);
    nm::view::WrestlerView(his_rec).flags_8e() = (u16)(nm::view::WrestlerView(his_rec).flags_8e() & 0xFFC1u);
    nm::view::WrestlerView(his_rec).posture() = 0u;
    nm::view::WrestlerView(his_rec).apron_stick_bits() = 0u;
    nm::view::WrestlerView(his_rec).turnbuckle_bits() = 0u;
    nm::view::WrestlerView(his_rec).contact_44() = 0;
    nm::view::WrestlerView(his_rec).touching() = -1;

    // Replay marking, taunt flag and suppression of input while play is on hold.
    s32 cur_slot = nm::step_slot();
    s32 old_scene_word = nm::scene_word();
    s32 replay_bit = game::mark_replay_worthy_wide_slot_native(cur_slot * 4);

    u16 controls_held = nm::step_controls_held();
    s32 new_scene_word = old_scene_word | replay_bit;
    s32 held_bit13 = (s32)(controls_held & 0x2000u);
    nm::scene_word() = new_scene_word;
    if (held_bit13 != 0) {
        s32 hr = nm::step_his_record();
        s32 flags8c = (s32)(nm::view::WrestlerView(hr).flags_8c() | 8u);
        nm::view::WrestlerView(hr).flags_8c() = (u16)flags8c;
    }

    if (native::pmc_match_play_on_hold() != 0) {
        u32 hr = (u32)nm::step_his_record();
        nm::view::WrestlerView(hr).flags_80() = (u16)(nm::view::WrestlerView(hr).flags_80() | 1u);
        nm::step_controls_held() = 0u;
        nm::step_controls_pressed() = 0u;
        nm::step_taunt_input() = 0;
    }

    u32 hr20 = (u32)nm::step_his_record();
    s32 run_in_bit0 = (s32)(nm::view::WrestlerView(hr20).run_in_bits() & 1u);
    if (run_in_bit0 != 0) {
        nm::view::WrestlerView(hr20).flags_80() = (u16)(nm::view::WrestlerView(hr20).flags_80() | 1u);
    }

    // Derived per-frame values and bookkeeping timers.
    native::agm_apply_vertical_velocity(P<void>(nm::step_his_record()));

    u32 hr22 = (u32)nm::step_his_record();
    nm::view::WrestlerView(hr22).flags_8a() = (u16)(nm::view::WrestlerView(hr22).flags_8a() & 0xFFBFu);

    s32 zone_q = native::math_quadrant_of_vector(P<void>(nm::step_his_record() + 0xFC));
    nm::view::WrestlerView((u32)nm::step_his_record()).zone_index() = zone_q;

    s32 body_q = native::math_quadrant_of_vector(P<void>(nm::step_his_record() + 0x120));
    nm::view::WrestlerView((u32)nm::step_his_record()).body_quadrant() = body_q;

    native::eng_tick_e3_timer(P<void>(nm::step_his_record()), 1);
    native::gea_update_spirit_meter(P<void>(nm::step_his_record()), 2u);
    native::wrs_count_tag_man_out_of_place(P<void>(nm::step_his_record()));
    native::sh_count_legal_man_time(P<void>(nm::step_his_record()));
    native::wrs_tick_meter_bit_5_timer(P<void>(nm::step_his_record()), 1);
    native::wh_clear_run_in_bit_f1_2(P<void>(nm::step_his_record()));
    native::gwm_track_reversal_buttons(
        P<void>(nm::step_his_record()),
        (s32)nm::step_controls_held(),
        (s32)nm::step_controls_pressed(),
        0u);
    const bool hiac_owned = native::hiac_owns_wrestler_state(static_cast<u32>(nm::step_his_record()));
    if (!hiac_owned) {
        native::brc_keep_apart_by_state(P<void>(nm::addr::step_slot));
    }

    // Distance and angle to the target, then dispatch to the state handler.
    f32 dist = native::math_distance_xz(
        nm::step_his_record() + 0x120,
        nm::step_target_record() + 0x120);
    // Round 8 Item #5: Never report horizontal XZ proximity across different vertical HIAC levels
    // (roof vs ring/floor). Blocks ALL target_distance()-based ground holds, grapples & strikes across levels!
    if (native::hiac_is_active()) {
        const u32 hr_u = static_cast<u32>(nm::step_his_record());
        const u32 tr_u = static_cast<u32>(nm::step_target_record());
        const auto hrv = nm::view::WrestlerView(hr_u);
        const auto trv = nm::view::WrestlerView(tr_u);
        const s32 s_self = static_cast<s32>(static_cast<s16>(hrv.slot()));
        const s32 s_tgt  = static_cast<s32>(static_cast<s16>(trv.slot()));
        const f32 eff_y_a = static_cast<f32>(hrv.y()) + native::hiac_pose_lift(hr_u);
        const f32 eff_y_b = static_cast<f32>(trv.y()) + native::hiac_pose_lift(tr_u);
        if (!native::hiac_same_plane(s_self, s_tgt) || fabsf(eff_y_a - eff_y_b) > 110.0f) {
            dist = 9999.0f;
        }
    }
    nm::view::WrestlerView((u32)nm::step_his_record()).target_distance() = dist;

    s32 ang = native::math_angle_to(static_cast<s32>(nm::step_his_record() + 0x120), static_cast<s32>(nm::step_target_record() + 0x120));
    nm::view::WrestlerView((u32)nm::step_his_record()).travel_angle() = ang;

    if (!hiac_owned) {
        s32 state_off = nm::view::WrestlerView((u32)nm::step_his_record()).state() * 4;
        u32 fn = *P<u32>(nm::addr::wrestler_state_step_handlers + (u32)state_off);
        native::dispatch_wrestler_state(fn, (s32)nm::addr::step_slot);
    }
}

// func_80118F78 (draw_tab_pictures)
// Draw the tab bar of a menu page: the two end-cap pictures, then for each tab in the set
// chosen by `flags` (0-4) its two shaded backing quads and its caption, brighter for the
// active tab. A tab of kind 0xC is dimmed until its category is unlocked.
void cfg_draw_tab_pictures(P<P<void>> display_list, s32 tab, u32 flags) {
    u32 entry_ptr = 0u;
    s32 entry_count = 0;

    // Render state and the two end caps.
    u32 dl = *P<u32>(display_list.a);
    emit_gfx(dl, 0xE200001Cu, 0x00504240u);
    emit_gfx(dl, 0xFC5196A3u, 0x112CFE7Fu);
    emit_gfx(dl, 0xFA000000u, 0x000000FFu);

    for (s32 i = 0; i < 2; ++i) {
        u16 pic_id = *P<u16>(nm::addr::tab_bar_end_pictures + (u32)(i * 2));
        const nm::PictureData pd = native::menu_text_picture_data_native((s32)pic_id);
        if (pd.picture != 0) {
            u32 rect = nm::addr::tab_bar_picture_entries + (u32)(i * 0x10);
            emit_gfx(dl, 0xFD100000u, (u32)pd.palette);
            emit_gfx(dl, 0xE8000000u, 0u);
            emit_gfx(dl, 0xF5000100u, 0x07000000u);
            emit_gfx(dl, 0xE6000000u, 0u);
            emit_gfx(dl, 0xF0000000u, 0x0703C000u);
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, 0xFD500000u, (u32)pd.pixels);
            emit_gfx(dl, 0xF5500000u, 0x07080200u);
            emit_gfx(dl, 0xE6000000u, 0u);
            emit_gfx(dl, 0xF3000000u, 0x0703F800u);
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, 0xF5400200u, 0x00080200u);
            emit_gfx(dl, 0xF2000000u, 0x0003C03Cu);
            emit_gfx(dl, 0x01004008u, nm::addr::menu_frame_quad_vertices);

            s32 x0 = nm::view::Quad4iView(rect).w0();
            s32 y0 = nm::view::Quad4iView(rect).w1();
            s32 x1 = nm::view::Quad4iView(rect).w2();
            s32 y1 = nm::view::Quad4iView(rect).w3();
            emit_gfx(dl, 0x02180000u, pack_screen_xy(x0, y0));
            emit_gfx(dl, 0x02180002u, pack_screen_xy(x1, y0));
            emit_gfx(dl, 0x02180004u, pack_screen_xy(x0, y1));
            emit_gfx(dl, 0x02180006u, pack_screen_xy(x1, y1));
            emit_gfx(dl, 0x02140000u, 0u);
            emit_gfx(dl, 0x02140002u, 0x02000000u);
            emit_gfx(dl, 0x02140004u, 0x00000200u);
            emit_gfx(dl, 0x02140006u, 0x02000200u);
            emit_gfx(dl, 0x07000206u, 0x00000604u);
            emit_gfx(dl, 0xE7000000u, 0u);
        }
    }

    // Tab set (captions and count) for this page type.
    switch (flags) {
    case 0:
        entry_ptr = nm::addr::text_match;
        entry_count = 5;
        break;
    case 1:
        entry_ptr = nm::addr::text_order;
        entry_count = 6;
        break;
    case 2:
        entry_ptr = nm::addr::text_match3;
        entry_count = 5;
        break;
    case 3:
        entry_ptr = nm::addr::text_arena;
        entry_count = 2;
        break;
    case 4:
        entry_ptr = nm::addr::text_match2;
        entry_count = 3;
        break;
    }

    // Per tab: backing quads in active / inactive shades, then the centred caption.
    for (s32 j = 0; j < entry_count; ++j) {
        u32 rec = entry_ptr + 0x20u;
        emit_gfx(dl, 0xFC51FEA3u, 0x44FE773Bu);

        s32 cat8 = native::save_any_category_8_unlocked();
        u32 alpha = (cat8 == 0 && nm::view::TabPicRecView(rec).kind() == 0xC) ? 0x60u : 0xFFu;
        emit_gfx(dl, 0xFA000000u, alpha);

        for (s32 k = 0; k < 2; ++k) {
            emit_gfx(dl, 0xDE000000u, 0x000F3748u);
            bool bright = (k == 0) ? (nm::view::TabPicRecView(rec).kind() != tab) : (nm::view::TabPicRecView(rec).kind() == tab);
            u32 rgba = bright ? 0xA0A0A0FFu : 0x404040FFu;
            emit_gfx(dl, 0x02100000u, rgba);
            emit_gfx(dl, 0x02100002u, rgba);
            emit_gfx(dl, 0x02100004u, rgba);
            emit_gfx(dl, 0x02100006u, rgba);

            u32 pts = *P<u32>(rec + (k == 0 ? 0xCu : 0x8u));
            s32 base_x = nm::view::TabPicRecView(rec).word_0();
            for (s32 v = 0; v < 4; ++v) {
                s32 px = *P<s32>(pts + (u32)(v * 8));
                s32 py = *P<s32>(pts + (u32)(v * 8 + 4));
                emit_gfx(dl, 0x02180000u + (u32)(v * 2), pack_screen_xy(base_x + px, py + 0x30));
            }
            emit_gfx(dl, 0x07000206u, 0x00000604u);
        }
        emit_gfx(dl, 0xE7000000u, 0u);

        s32 style = (nm::view::TabPicRecView(rec).kind() == tab) ? 0x2430 : 0x2030;
        native::ssd_draw_text_centred_scaled_dl(dl, (s32)entry_ptr, nm::view::TabPicRecView(rec).word_0(), 0x30, 0xFF, style, nm::view::TabPicRecView(rec).word_10(), 0xA);
        emit_gfx(dl, 0xE7000000u, 0u);
        entry_ptr += 0x34u;
    }

    *P<u32>(display_list.a) = dl;
}

// func_80114AB8 (draw_intro_picture_flip)
// Draw an intro picture as a horizontally flipping card (first 32 frames of the layer only).
// The visible width follows the flip phase, the texture is mirrored for the back half, and
// the card is drawn in ten horizontal strips with a copy offset to each side.
void cfg_draw_intro_picture_flip(P<P<void>> list, P<void> layer) {
    u32 dl = *P<u32>(list.a);

    // Nothing to draw after the flip has finished.
    if (nm::view::IntroLayerView(layer).frame() >= 0x20) {
        return;
    }

    u32 pic_info = static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).picture()).a);
    const nm::PictureData pd = native::eng_picture_file_palette_and_pixels_native((s32)*P<u16>(pic_info));
    if (pd.picture != 0) {
        emit_gfx(dl, 0xDE000000u, 0x000F3780u);
        emit_gfx(dl, 0xDE000000u, 0x000F3748u);
        emit_gfx(dl, 0xFA000000u, 0x000000FFu);
        emit_gfx(dl, 0xFB000000u, 0u);
        emit_gfx(dl, 0xFD100000u, (u32)pd.palette - kAddrKseg0);
        emit_gfx(dl, 0xE8000000u, 0u);
        emit_gfx(dl, 0xF5000100u, 0x07000000u);
        emit_gfx(dl, 0xE6000000u, 0u);
        emit_gfx(dl, 0xF0000000u, 0x0703C000u);
        emit_gfx(dl, 0xE7000000u, 0u);

        // Visible width and which edge the texture starts from, from the layer frame.
        u32 lframe = (u32)static_cast<u16>(nm::view::IntroLayerView(layer).frame());
        u32 pic_w = (u32)*P<u16>(static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).picture()).a) + 2);
        s32 shown_x8 = ((lframe & 8u) != 0) ? (s32)(pic_w * (8u - (lframe & 7u))) : (s32)(pic_w * (lframe & 7u));
        if (shown_x8 < 0) {
            shown_x8 += 7;
        }
        s32 width = ((shown_x8 >> 3) * 0x1E0) / 320;

        u32 s_left_px = 0;
        u32 s_right_px = 0;
        if ((static_cast<u16>(nm::view::IntroLayerView(layer).frame()) & 0x10u) != 0) {
            s_left_px = (u32)*P<u16>(static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).picture()).a) + 2);
        } else {
            s_right_px = (u32)*P<u16>(static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).picture()).a) + 2);
        }

        u32 width_from_480 = 0x1E0u - (u32)width;
        u32 width_plus_480 = (u32)width + 0x1E0u;
        s32 width_minus_480 = width - 0x1E0;
        u32 width_s = s_left_px << 21;
        u32 strip_s = s_right_px << 21;
        s32 pixels_base = pd.pixels;

        // Ten strips: load a tenth of the picture, then the centre card and its two side copies.
        for (s32 strip = 0; strip < 0xA; ++strip) {
            u32 pic = static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).picture()).a);
            u16 pw = nm::view::IntroPicSpecView(pic).pic_id();
            u16 ph = nm::view::IntroPicSpecView(pic).pal_id();
            s32 strip_off = ((s32)pw * (s32)ph * strip) / 20;

            u32 row_words = (u32)pw >> 4;
            s32 dxt_num = (row_words != 0u) ? ((s32)row_words + 0x7FF) : 0x800;
            u32 strip_h = ((u32)ph / 10u) & 0xFFFFu;
            s32 last_texel = (((s32)((u32)pw * strip_h) + 3) >> 2) - 1;
            if (last_texel >= 0x800) {
                last_texel = 0x7FF;
            }
            s32 dxt = (row_words != 0u) ? (LIFT_DIV(dxt_num, (s32)row_words) & 0xFFF) : (dxt_num & 0xFFF);

            emit_gfx(dl, 0xFD500000u, (u32)(pixels_base + strip_off) - kAddrKseg0);
            emit_gfx(dl, 0xF5500000u, 0x07000000u);
            emit_gfx(dl, 0xE6000000u, 0u);
            emit_gfx(dl, 0xF3000000u, ((((u32)last_texel & 0xFFFu) << 12) | 0x07000000u | (u32)dxt));
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, (((((u32)((((s32)pw >> 1) + 7) >> 3)) & 0x1FFu) << 9) | 0xF5400000u), 0u);
            emit_gfx(dl, 0xF2000000u, ((((u32)((pw - 1u) * 4u) & 0xFFFu) << 12) | (((strip_h - 1u) * 4u) & 0xFFFu)));

            u32 strip_t = ((u32)(strip * 0x600000)) >> 16;
            u32 strip_t2 = ((u32)((strip + 1) * 0x600000)) >> 16;
            u32 bot_t = (MULTU_HI((u32)ph, 0xCCCCCCCDu) * 4u) & 0xFFE0u;

            u32 cx0 = pack_flip_x(width_from_480);
            u32 cx1 = pack_flip_x(width_plus_480);
            emit_gfx(dl, 0x02180000u, strip_t | cx0);
            emit_gfx(dl, 0x02180002u, strip_t | cx1);
            emit_gfx(dl, 0x02180004u, strip_t2 | cx0);
            emit_gfx(dl, 0x02180006u, strip_t2 | cx1);
            emit_gfx(dl, 0x02140000u, width_s);
            emit_gfx(dl, 0x02140002u, strip_s);
            emit_gfx(dl, 0x02140004u, bot_t | width_s);
            emit_gfx(dl, 0x02140006u, bot_t | strip_s);
            emit_gfx(dl, 0x07000206u, 0x00000604u);

            u32 rx0 = pack_flip_x((u32)pw * 3u - (u32)width_minus_480);
            u32 rx1 = pack_flip_x((u32)pw * 3u + width_plus_480);
            emit_gfx(dl, 0x02180000u, strip_t | rx0);
            emit_gfx(dl, 0x02180002u, strip_t | rx1);
            emit_gfx(dl, 0x02180004u, strip_t2 | rx0);
            emit_gfx(dl, 0x02180006u, strip_t2 | rx1);
            emit_gfx(dl, 0x02140000u, strip_s);
            emit_gfx(dl, 0x02140002u, width_s);
            emit_gfx(dl, 0x02140004u, bot_t | strip_s);
            emit_gfx(dl, 0x02140006u, bot_t | width_s);
            emit_gfx(dl, 0x07000206u, 0x00000604u);

            u32 lx0 = pack_flip_x(width_from_480 - (u32)pw * 3u);
            u32 lx1 = pack_flip_x(width_plus_480 - (u32)pw * 3u);
            emit_gfx(dl, 0x02180000u, strip_t | lx0);
            emit_gfx(dl, 0x02180002u, strip_t | lx1);
            emit_gfx(dl, 0x02180004u, strip_t2 | lx0);
            emit_gfx(dl, 0x02180006u, strip_t2 | lx1);
            emit_gfx(dl, 0x02140000u, strip_s);
            emit_gfx(dl, 0x02140002u, width_s);
            emit_gfx(dl, 0x02140004u, bot_t | strip_s);
            emit_gfx(dl, 0x02140006u, bot_t | width_s);
            emit_gfx(dl, 0x07000206u, 0x00000604u);
        }
    }

    *P<u32>(list.a) = dl;
}

// func_8011217C (name_entry_page_enter)
// Open the name entry page: the heading, six rows of the character grid, one widget per
// character of the name being edited (a placeholder name is blanked for edit kind 2), the
// slot frames and text cursor, the Decision / Cancel buttons and the page cursor.
void cfg_name_entry_page_enter(P<void> editor) {
    s32 grid_rows[6]{};
    u8 fmt_buf[0x20]{};

    // Local copies of the grid row strings.
    for (s32 i = 0; i < 6; ++i) {
        grid_rows[i] = *P<s32>(nm::addr::name_entry_grid_rows + (u32)(i * 4));
    }

    // Page setup, heading and the six character rows.
    native::brc_flip_widget_pool();

    nm::page_list_last_widget() = 0x59;
    nm::page_list_widget() = 0;
    nm::parameter_points_left() = 0x5A;
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);

    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    native::gwm_make_text_widget(1, 0, 0x64, 0x3C, 0x10, 0x10, (s32)nm::addr::name_entry_page_text, 5, -1, -1);
    native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 0);

    s32 row_y = 0x64;
    for (s32 i = 0; i < 6; ++i) {
        s32 row_text = grid_rows[i];
        s32 parent = (i == 0) ? -1 : 7;
        native::gwm_make_text_widget(1, static_cast<s32>(i + 7), 0xA0, row_y, 0xE, 0xE, row_text, 0x2005, -1, parent);
        row_y += 0x10;
    }
    native::gwm_menu_widget_command(1, 7, 0x10, 0xA, 0, 3);

    // Working text buffer: blanks overlaid with the current name.
    s32 blank_len = native::str_length((s32)nm::addr::name_entry_blank_text) + 1;
    native::mem_copy_memory((s32)nm::addr::name_entry_blank_text, (s32)nm::addr::name_entry_text_buffer, blank_len);

    s32 field_len = native::str_length(P<s8>(nm::name_entry_field()));
    native::mem_copy_memory(nm::name_entry_field(), (s32)nm::addr::name_entry_text_buffer, field_len);

    if (nm::view::EditorStateView(editor).edit_kind() == 2) {
        u32 src = (u32)nm::name_entry_field();
        s32 match_len = 0;
        while (match_len < 7) {
            if (*P<u8>(src + (u32)match_len) != *P<u8>(nm::addr::name_entry_placeholder_text + (u32)match_len)) {
                break;
            }
            match_len += 1;
        }
        if (match_len == 7) {
            s32 len3 = native::str_length((s32)nm::addr::name_entry_blank_text) + 1;
            native::mem_copy_memory((s32)nm::addr::name_entry_blank_text, (s32)nm::addr::name_entry_text_buffer, len3);
        }
    }

    // One widget per character plus the row of slot frames and the text cursor box.
    s32 count = nm::name_entry_count();
    s32 char_x = 0xA0 - LIFT_TRUNC_W_S((f32)(count - 1) * 5.0f);
    for (s32 k = 0; k < nm::name_entry_count(); ++k) {
        u8 ch = *P<u8>(nm::addr::name_entry_text_buffer + (u32)k);
        native::eng_format_string_host(fmt_buf, sizeof(fmt_buf), (s32)kAddrTextPctC, (s32)ch, 0);
        native::gwm_make_text_widget_host(1, k + 0xD, char_x, 0x50, 0xA, 0xC, fmt_buf, 0x2005, -1, -1);
        native::gwm_menu_widget_command(1, k + 0xD, 0x10, 0xA, 0, 0);
        char_x += 0xA;
    }

    s32 count2 = nm::name_entry_count();
    native::cfg_make_quad_row_widget(1, 5, 0xA0, 0x50, 0xA, 0xE, count2);
    native::gwm_menu_widget_command(1, 5, 0, 5, 0xC8, 0);

    nm::name_entry_text_cursor() = 0;
    native::gwm_make_shaded_box_widget(1, 6, 0, 0, 0xA, 0xE, (s32)nm::addr::name_entry_box_colours, -1, -1);

    s32 cnt_m1 = nm::name_entry_count() - 1;
    s32 cur_x = (nm::name_entry_text_cursor() * 0xA + 0xA0) - LIFT_TRUNC_W_S((f32)cnt_m1 * 5.0f);
    native::gwm_menu_widget_command(1, 6, 2, cur_x, 0x50, 0);
    native::gwm_menu_widget_command(1, 6, 0x22, 1, 0, 0);

    // Decision / Cancel buttons and the page cursor frame.
    native::gwm_make_text_widget(1, 1, 0x4C, 0xD2, 0xA, 0xC, (s32)kAddrTextDecision2, 5, -1, -1);
    native::gwm_make_text_widget(1, 2, 0xA0, 0xD2, 0xA, 0xC, (s32)nm::addr::text_cancel, 5, -1, -1);
    native::gla_make_picture_widget(1, 3, 0x4C, 0xD2, 0x40, 0x10, 0x4A24, 0x4A23, 1, -1, 0);
    native::gla_make_picture_widget(1, 4, 0xA0, 0xD2, 0x40, 0x10, 0x4A28, 0x4A27, 2, -1, 0);

    native::gwm_menu_widget_command(1, 1, 0x10, 0xA, 0, 1);
    native::gwm_menu_widget_command(1, 2, 0x10, 0xA, 0, 1);
    native::gwm_menu_widget_command(1, 1, 0xA, -0x7D0, 0, 0);
    native::gwm_menu_widget_command(1, 2, 0xA, -0x7D0, 0, 0);
    native::gwm_menu_widget_command(1, 3, 0xA, -0x3E8, 0, 0);
    native::gwm_menu_widget_command(1, 4, 0xA, -0x3E8, 0, 0);
    native::gwm_menu_widget_command(1, 3, 8, -0x808081, 0, 0);
    native::gwm_menu_widget_command(1, 4, 8, -0x808081, 0, 0);

    u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
    nm::view::EditorPageView(page).cursor() = 0x5B;
    native::gla_make_picture_widget(0, 0xA, 0xA0, 0xD2, 0x64, 0x1E, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    // Page state.
    u32 next_words = nm::view::EditorStateView(editor).next_screen_words();
    nm::name_entry_button_pressed() = 0u;
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    *P<s32>(next_words) = -0x12;
    nm::page_input_delay() = 0xA;
}

// func_8010F478 (parameters_page_enter)
// Open the parameters page: offensive and defensive strength columns (head, body, arms,
// legs, flying) with their values, the remaining points out of 30, the cursor frame, tab
// colours and the up/down hint. Editing is disabled in view-only mode or when the stored
// values already exceed the point budget.
void cfg_parameters_page_enter(P<void> editor) {
    u8 fmt_buf[0x40]{};

    // Page box and shared widgets.
    native::brc_flip_widget_pool();
    nm::page_list_widget() = 0xA;
    nm::page_list_last_widget() = 0x13;
    nm::parameter_points_left() = 0xA;

    if (native::gwm_menu_widget_command(0, 0x2F, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x2F, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x4C, 0xF, 5, 0, 0);
    }
    native::hfs_glide_page_box_to(0, 0x50, 0x140, 0x75);
    if (native::gwm_menu_widget_command(0, 0x36, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x36, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x35, 0xF, 5, 0, 0);
    }

    // Offence column: labels and values (subtracted from the point budget).
    native::gwm_make_text_widget(1, 0x14, 0x50, 0x5A, 0xA, 0xC, (s32)nm::addr::text_offensive_strength, 5, -1, -1);

    const u32 stat_labels[5] = {
        nm::addr::text_head, nm::addr::text_body, nm::addr::text_arms, nm::addr::text_legs, nm::addr::text_flying
    };
    for (s32 i = 0; i < 5; ++i) {
        native::gwm_make_text_widget(1, i, 0x3C, 0x6E + i * 0xD, 0xA, 0xC, (s32)stat_labels[i], 5, 0x14, -1);
    }

    s32 points_left = 0x1E;
    for (s32 i = 0; i < 5; ++i) {
        u8 val = *P<u8>(editor + 0x43C + i);
        points_left -= (s32)val;
        native::eng_format_string_host(fmt_buf, sizeof(fmt_buf), (s32)kAddrTextPctD, (s32)val, 0);
        native::gwm_make_text_widget_host(1, i + 0xA, 0x64, 0x6E + i * 0xD, 0xA, 0xC, fmt_buf, 5, i, -1);
    }

    // Defence column, then the remaining-points line.
    native::gwm_make_text_widget(1, 0x15, 0xF0, 0x5A, 0xA, 0xC, (s32)nm::addr::text_defensive_strength, 5, -1, 0x14);
    for (s32 i = 0; i < 5; ++i) {
        native::gwm_make_text_widget(1, i + 5, 0xDC, 0x6E + i * 0xD, 0xA, 0xC, (s32)stat_labels[i], 5, 0x15, -1);
    }

    for (s32 j = 0; j < 5; ++j) {
        u8 val = *P<u8>(editor + 0x441 + j);
        points_left -= (s32)val;
        native::eng_format_string_host(fmt_buf, sizeof(fmt_buf), (s32)kAddrTextPctD, (s32)val, 0);
        native::gwm_make_text_widget_host(1, j + 0xF, 0x104, 0x6E + j * 0xD, 0xA, 0xC, fmt_buf, 5, j + 5, -1);
    }

    if (points_left < 0) {
        nm::parameters_points_overspent() = 1u;
        points_left = 0;
    } else {
        nm::parameters_points_overspent() = 0u;
    }

    native::gwm_make_text_widget(1, 0x17, 0xDC, 0xB7, 8, 0xC, (s32)nm::addr::text_remaining_points, 5, 0x15, -1);
    native::eng_format_string_host(fmt_buf, sizeof(fmt_buf), (s32)kAddrTextPctD, points_left, 0);
    native::gwm_make_text_widget_host(1, 0x18, 0x118, 0xB7, 0xA, 0xC, fmt_buf, 5, 0x17, -1);
    native::gla_make_picture_widget(1, 0x16, 0xEA, 0xB7, 0x6E, 0xA, 0x4A12, 0x4A11, 0x17, -1, 0);
    native::gwm_menu_widget_command(1, 0x17, 0xA, -0x7D0, 0, 0);
    native::gwm_menu_widget_command(1, 0x18, 0xA, -0x7D0, 0, 0);
    native::gwm_menu_widget_command(1, 0x16, 0xA, -0x3E8, 0, 0);
    native::gwm_menu_widget_command(1, 0x14, 0x10, 0xA, 0, 3);

    // Cursor frame at the remembered entry, tab colours and the adjust hint.
    u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
    s32 cursor = nm::view::EditorPageView(page).cursor();
    f32 fx = (f32)(((cursor / 5) * 0xA0) + 0x64);
    f32 fy = (f32)(((cursor % 5) * 0xD) + 0x6E);
    s32 ix = LIFT_TRUNC_W_S(fx);
    s32 iy = LIFT_TRUNC_W_S(fy);
    native::gla_make_picture_widget(0, 0xA, ix, iy, 0x1E, 0x1E, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    for (s32 k = 0; k < 6; ++k) {
        if (k == 4) {
            native::gwm_menu_widget_command(0, 0x1B, 8, -0xBFBFC0, 0, 0);
            native::gwm_menu_widget_command(0, 0x21, 8, -0x5F5F60, 0, 0);
        } else {
            native::gwm_menu_widget_command(0, k + 0x17, 8, -0x5F5F60, 0, 0);
            native::gwm_menu_widget_command(0, k + 0x1D, 8, -0xBFBFC0, 0, 0);
        }
    }

    native::gwm_menu_widget_command(0, 0x23, 0x19, 0, 0, 3);
    native::gwm_menu_widget_command(0, 0x27, 0x19, 1, 0, 0);
    native::gwm_make_text_widget(1, 0x1C, 0xD0, 0xDA, 8, 0x10, (s32)nm::addr::text_up_down, 5, -1, -1);
    native::gla_make_picture_widget(1, 0x1A, 0xA5, 0xDA, 0x10, 0x10, 0x49E8, 0x49E7, 0x1C, -1, 0);
    native::gla_make_picture_widget(1, 0x1B, 0xB4, 0xD9, 0x10, 0x10, 0x49E8, 0x49E7, 0x1C, -1, 0);
    native::gwm_menu_widget_command(1, 0x1B, 5, 0xB4, 0, 1);

    // Preview actor placement and view-only handling.
    *P<s32>(nm::view::EditorStateView(editor).actors() + 0x254) = 0;
    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).y() = 55.0f;
    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).z() = -650.0f;
    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).facing() = 0x8E3;
    nm::view::EditorStateView(editor).actor_draw_flags() = 4;
    nm::line_ease_frames() = 2;
    nm::page_input_delay() = 0xA;

    s32 view_only = 0;
    if (nm::view::EditorStateView(editor).edit_mode() < 2u || nm::parameters_points_overspent() != 0u) {
        view_only = 1;
    }
    nm::editor_view_only() = (u8)view_only;
    if (view_only != 0) {
        native::gwm_menu_widget_command(0, 0x4A, 0x13, 0xA, 0, 0);
    } else {
        native::gwm_menu_widget_command(0, 0x4A, 0x12, 5, 0, 0);
        native::gwm_menu_widget_command(1, 0x1C, 0x10, 0xA, 0, 1);
    }

    nm::appearance_marker_stale() = 1u;
}

static void cfg_fill_white_black_quad_native(u32 v, s32 x0_in, s32 x1_in, s32 y0_in, s32 y1_in, s32 arg3, s32 arg4, s32 arg5, s32 arg6) {
    u16 x0 = static_cast<u16>(x0_in);
    u16 x1 = static_cast<u16>(x1_in);
    u16 y0 = static_cast<u16>(y0_in);
    u16 y1 = static_cast<u16>(y1_in);
    s16 s0 = static_cast<s16>(arg3 << 5);
    s16 s1 = static_cast<s16>(arg5 << 5);
    s16 t0 = static_cast<s16>(arg4 << 5);
    s16 t1 = static_cast<s16>(arg6 << 5);

    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).x() = x0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).x() = x0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).x() = x1;
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).x() = x1;
    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).y() = y0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).y() = y0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).y() = y1;
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).y() = y1;
    nm::view::VertexView(v)[0].z() = 0;
    nm::view::VertexView(v)[1].z() = 0;
    nm::view::VertexView(v)[2].z() = 0;
    nm::view::VertexView(v)[3].z() = 0;
    nm::view::VertexView(v)[0].s() = s0;
    nm::view::VertexView(v)[2].s() = s0;
    nm::view::VertexView(v)[1].s() = s1;
    nm::view::VertexView(v)[3].s() = s1;
    nm::view::VertexView(v)[0].t() = t0;
    nm::view::VertexView(v)[1].t() = t0;
    nm::view::VertexView(v)[2].t() = t1;
    nm::view::VertexView(v)[3].t() = t1;

    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).r() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).g() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).b() = static_cast<s8>(0xFF);
    nm::view::VertexView(v)[0].a_() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).r() = 0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).g() = 0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).b() = 0;
    nm::view::VertexView(v)[1].a_() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).r() = 0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).g() = 0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).b() = 0;
    nm::view::VertexView(v)[2].a_() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).r() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).g() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).b() = static_cast<s8>(0xFF);
    nm::view::VertexView(v)[3].a_() = static_cast<s8>(0xFF);
}

// func_80122410 (draw_button_layout_row)
// Draw one player's button layout panel on the controller settings page. A panel whose
// controller is not connected is only drawn as a dimmed box; otherwise the player number,
// the header, the highlight bar on the selected line and ten lines of action / button
// text are drawn.
void cfg_draw_button_layout_row(P<P<void>> display_list, P<void> row) {
    // Panel backing quad from the row's style points.
    u32 style = static_cast<u32>(P<void>(nm::view::MenuRowView(row).style()).a);
    s32 vtx_cur = nm::menu_vertex_cursor();
    u16 label = nm::view::MenuRowView(row).label();
    u32 pts = nm::view::WidgetStyleView(style).points();
    u32 dl = *P<u32>(display_list.a);

    s32 x0 = (s32)nm::view::RowStylePointView(pts)[4].x();
    s32 y0 = (s32)nm::view::RowStylePointView(pts)[4].y();
    s32 x1 = (s32)nm::view::RowStylePointView(pts)[7].x();
    s32 y1 = (s32)nm::view::RowStylePointView(pts)[7].y();
    s16 s1_quad = nm::view::RowStylePointView(pts)[7].x2();
    s16 t1_quad = nm::view::RowStylePointView(pts)[7].y2();
    s32 player_idx = (s32)(label & 3u);

    emit_gfx(dl, 0xE7000000u, 0u);
    emit_gfx(dl, 0x01004010u, (u32)native::os_virtual_to_physical(vtx_cur));
    s32 vtx_cur2 = nm::menu_vertex_cursor();
    s32 next_vtx = vtx_cur2 + 0x10;
    nm::menu_vertex_cursor() = next_vtx;
    cfg_fill_white_black_quad_native((u32)vtx_cur2, x0, x1, y0, y1, 0, 0, (s32)s1_quad, (s32)t1_quad);

    nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;

    // Controller not connected: dimmed panel only.
    if (player_idx >= nm::connected_controllers()) {
        emit_gfx(dl, 0xFC51FEA3u, 0x44FE773Bu);
        emit_gfx(dl, 0xE7000000u, 0u);
        u32 alpha_q = (u32)nm::view::MenuRowView(row).alpha() >> 2;
        emit_gfx(dl, 0xFA000000u, alpha_q);
        emit_gfx(dl, 0x07080A0Eu, 0x00080E0Cu);
        *P<u32>(display_list.a) = dl;
        return;
    }

    // Player number badge and header picture.
    emit_gfx(dl, 0xFC5196A3u, 0x112CFE7Fu);
    u16 num_pic = *P<u16>(nm::addr::player_number_pictures + (u32)(player_idx * 2));
    if (native::gta_load_menu_picture_block_dl(dl, (s32)num_pic) != 0) {
        emit_gfx(dl, 0xE7000000u, 0u);
        u32 prim_cmd = dl;
        dl += 8u;
        native::ui_write_grey_prim_colour((s32)prim_cmd, 0, (s32)((u32)nm::view::MenuRowView(row).alpha() >> 1));
        emit_gfx(dl, 0x07080A0Eu, 0x00080E0Cu);
    }

    emit_gfx(dl, 0xE7000000u, 0u);
    u32 prim_cmd2 = dl;
    dl += 8u;
    native::ui_write_grey_prim_colour((s32)prim_cmd2, 0, (s32)nm::view::MenuRowView(row).alpha());
    native::brc_load_menu_picture_rows_dl(dl, (player_idx + 1) * 0x10, 0x10, 0x3F);

    x0 = (s32)nm::view::RowStylePointView(pts).x();
    y0 = (s32)nm::view::RowStylePointView(pts).y();
    x1 = (s32)nm::view::RowStylePointView(pts)[3].x();
    y1 = (s32)nm::view::RowStylePointView(pts)[3].y();
    native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, (s32)nm::view::RowStylePointView(pts)[3].x2(), (s32)nm::view::RowStylePointView(pts)[3].y2());

    // Highlight bar on the selected line.
    u32 style2 = static_cast<u32>(P<void>(nm::view::MenuRowView(row).style()).a);
    u32 pts2 = nm::view::WidgetStyleView(style2).points();
    native::gta_load_menu_picture_block_dl(dl, 0x62);

    u32 base_pt = pts2 + 0x40u;
    s32 selected = (s32)(nm::view::MenuRowView(row).kind_data() & 0xFu);
    x0 = (s32)nm::view::RowStylePointView(pts2)[8].x();
    y0 = (s32)nm::view::RowStylePointView(pts2)[8].y() + selected * 0xC;
    x1 = (s32)nm::view::RowStylePointView(pts2)[13].x();
    y1 = (s32)nm::view::RowStylePointView(pts2)[13].y() + ((s32)(nm::view::MenuRowView(row).kind_data() & 0xFu) * 0xC);
    native::core_add_table_wobble_native((s32)nm::wobble_counter(), x0, x1, y0, y1);
    native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x60, 0x10);
    native::awa_load_shared_palette_dl(dl);

    // Ten layout lines: action name plus button name, or a single caption line.
    for (s32 i = 0; i < 0xA; ++i) {
        s32 y_off = i * 0xC;
        u16 entry = *P<u16>(nm::addr::button_layout_rows + (u32)(((player_idx * 0x10) + i) * 2));
        u32 group = (u32)entry >> 4;
        u32 text_off = group * 2u;

        if ((s32)group >= 2) {
            u32 sub_off = (u32)(entry & 0xFu) * 2u;
            u16 text_id = *P<u16>(nm::addr::button_layout_text_ids + text_off);
            u16 tint = *P<u16>(nm::addr::f64_minus_3p141592653589793 + sub_off);
            s32 pic = native::ui_text_id_picture((s32)text_id, (s32)(tint | 0x30u));
            if (pic != 0) {
                x0 = (s32)nm::view::RowStylePointView(pts2)[8].x();
                y0 = (s32)nm::view::RowStylePointView(base_pt).y() + y_off;
                x1 = (s32)nm::view::RowStylePointView(base_pt)[4].x();
                y1 = (s32)nm::view::RowStylePointView(base_pt)[4].y() + y_off;
                native::rom_draw_menu_picture_in_span_dl(dl, pic, x0, x1, y0, y1, 0, 0x60);
            }

            u16 btn_id = *P<u16>(nm::addr::f64_pi + sub_off);
            s32 pic2 = native::ui_text_id_picture((s32)btn_id, 0x30);
            if (pic2 != 0) {
                x0 = (s32)nm::view::RowStylePointView(base_pt)[1].x();
                y0 = (s32)nm::view::RowStylePointView(base_pt)[1].y() + y_off;
                x1 = (s32)nm::view::RowStylePointView(base_pt)[5].x();
                y1 = (s32)nm::view::RowStylePointView(base_pt)[5].y() + y_off;
                s32 sel_now = (s32)(nm::view::MenuRowView(row).kind_data() & 0xFu);
                if (sel_now == i) {
                    native::core_add_table_wobble_native((s32)nm::wobble_counter(), x0, x1, y0, y1);
                }
                native::rom_draw_menu_picture_in_span_dl(dl, pic2, x0, x1, y0, y1, 0, 0x10);
            }
        } else {
            u16 text_id = *P<u16>(nm::addr::button_layout_text_ids + text_off);
            s32 pic3 = native::ui_text_id_picture((s32)text_id, 0x20);
            if (pic3 != 0) {
                x0 = (s32)nm::view::RowStylePointView(pts2)[8].x();
                y0 = (s32)nm::view::RowStylePointView(base_pt).y() + y_off;
                x1 = (s32)nm::view::RowStylePointView(base_pt)[5].x();
                y1 = (s32)nm::view::RowStylePointView(base_pt)[5].y() + y_off;
                s32 sel_now = (s32)(nm::view::MenuRowView(row).kind_data() & 0xFu);
                if (sel_now == i) {
                    native::core_add_table_wobble_native((s32)nm::wobble_counter(), x0, x1, y0, y1);
                }
                s32 min_w = native::qcs_narrow_span_to_width_native(pic3, x0, x1, 0x78);
                native::rom_draw_menu_picture_in_span_dl(dl, pic3, x0, x1, y0, y1, 0, min_w);
            }
        }
    }

    *P<u32>(display_list.a) = dl;
}

// func_80006B40 (pack_ability_fields)
// Convert the editor's list of 55 ability settings (16-bit values at `out`) into the packed
// ability record at `packed` (0x20 bytes). The settings are first staged into a profile
// structure (some through lookup tables that turn a choice into flag bits or codes), then
// written out as a bit stream with fixed field widths.
void cfg_pack_ability_fields(P<void> out, s32 packed) {
    // Clear the output and the staging structure.
    for (s32 i = 0; i < 0x20; ++i) {
        *P<s8>((u32)packed + (u32)i) = 0;
    }

    struct StagedAbilityProfile {
        u8 style[8];
        u8 stat[14];
        u8 trait[5];
        u16 move_word_0;
        u8 param_1e;
        u8 param_1f;
        u16 move_word_1;
        u8 param_22;
        u8 param_23;
        u8 param_24;
        u8 param_25;
        u8 param_26;
        u8 param_27;
        u16 ai_word[4];
        u8 ai_byte[4];
        s32 flags;
        s32 extra_flags;
        u16 weapon_word;
        u8 extra_byte;
    } staged{};

    // Stage each setting into its profile field or flag bits.
    u32 src = out.a;
    for (s32 idx = 0; idx < 0x37; ++idx, src += 2u) {
        switch (idx) {
        case 0x0:
            staged.flags |= *P<s32>(nm::addr::ability_field_0_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0x1:
            staged.flags |= *P<s32>(nm::addr::ability_field_1_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0x2:
            staged.flags |= *P<s32>(nm::addr::ability_field_2_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0x3:
            staged.style[0] = (u8)(nm::view::CharPairView(src).c1() + 1u);
            break;
        case 0x4:
            staged.style[1] = (u8)*P<u16>(src);
            break;
        case 0x5:
            staged.flags |= *P<s32>(nm::addr::ability_field_5_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0x6:
            staged.flags |= (s32)*P<s16>(src);
            break;
        case 0x7:
            staged.trait[0] = (u8)*P<u16>(src);
            break;
        case 0x8:
            staged.flags |= *P<s32>(nm::addr::ability_field_8_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0x9:
            staged.flags |= *P<s32>(nm::addr::ability_field_9_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0xA:
            staged.trait[1] = (u8)*P<u16>(src);
            break;
        case 0xB:
            staged.style[3] = *P<u8>(nm::addr::ability_field_11_codes + (u32)*P<s16>(src));
            break;
        case 0xC:
            staged.style[2] = *P<u8>(nm::addr::ability_field_12_codes + (u32)*P<s16>(src));
            break;
        case 0xD:
            staged.style[5] = (u8)*P<u16>(src);
            break;
        case 0xE:
            staged.style[7] = (u8)(nm::view::CharPairView(src).c1() + 1u);
            break;
        case 0xF:
            staged.flags |= *P<s32>(nm::addr::ability_field_15_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0x10:
            staged.flags |= *P<s32>(nm::addr::ability_field_16_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0x11:
            staged.stat[12] = (u8)*P<u16>(src);
            break;
        case 0x12:
            staged.style[6] = (u8)*P<u16>(src);
            break;
        case 0x13:
            staged.stat[1] = (u8)*P<u16>(src);
            break;
        case 0x14:
            staged.stat[0] = (u8)*P<u16>(src);
            break;
        case 0x15: staged.stat[2] = (u8)*P<u16>(src); break;
        case 0x16: staged.stat[3] = (u8)*P<u16>(src); break;
        case 0x17: staged.stat[4] = (u8)*P<u16>(src); break;
        case 0x18: staged.stat[5] = (u8)*P<u16>(src); break;
        case 0x19: staged.stat[6] = (u8)*P<u16>(src); break;
        case 0x1A: staged.stat[7] = (u8)*P<u16>(src); break;
        case 0x1B: staged.stat[8] = (u8)*P<u16>(src); break;
        case 0x1C: staged.stat[9] = (u8)*P<u16>(src); break;
        case 0x1D: staged.stat[10] = (u8)*P<u16>(src); break;
        case 0x1E: staged.stat[11] = (u8)*P<u16>(src); break;
        case 0x1F: staged.ai_word[0] = *P<u16>(src); break;
        case 0x20: staged.ai_word[1] = *P<u16>(src); break;
        case 0x21: staged.ai_word[2] = *P<u16>(src); break;
        case 0x22: staged.ai_word[3] = *P<u16>(src); break;
        case 0x23: staged.ai_byte[0] = (u8)*P<u16>(src); break;
        case 0x24: staged.ai_byte[1] = (u8)*P<u16>(src); break;
        case 0x25: staged.ai_byte[2] = (u8)*P<u16>(src); break;
        case 0x26: staged.ai_byte[3] = (u8)*P<u16>(src); break;
        case 0x27:
            staged.flags |= *P<s32>(nm::addr::ability_field_39_bit_table + (u32)(*P<s16>(src) * 4));
            break;
        case 0x28: staged.stat[13] = (u8)*P<u16>(src); break;
        case 0x29: staged.extra_byte = (u8)*P<u16>(src); break;
        case 0x2A: staged.trait[2] = (u8)*P<u16>(src); break;
        case 0x2B: staged.trait[3] = (u8)*P<u16>(src); break;
        case 0x2C: staged.trait[4] = (u8)*P<u16>(src); break;
        case 0x2D: staged.move_word_0 = *P<u16>(src); break;
        case 0x2E: staged.param_1e = (u8)*P<u16>(src); break;
        case 0x2F: staged.param_1f = (u8)*P<u16>(src); break;
        case 0x30: staged.move_word_1 = *P<u16>(src); break;
        case 0x31: staged.param_22 = (u8)*P<u16>(src); break;
        case 0x32: staged.param_23 = (u8)*P<u16>(src); break;
        case 0x33: staged.param_24 = (u8)*P<u16>(src); break;
        case 0x34: staged.param_25 = (u8)*P<u16>(src); break;
        case 0x35: staged.param_26 = (u8)*P<u16>(src); break;
        case 0x36: staged.param_27 = (u8)*P<u16>(src); break;
        }
    }

    // Derived fields.
    staged.style[4] = (u8)((s32)static_cast<s8>(staged.style[3]) / 2);
    if (static_cast<s16>(staged.ai_word[3]) != 0) {
        staged.flags |= 0x10000000;
    }

    // Emit the staged fields as a most-significant-bit-first stream with fixed widths.
    auto emit_s8 = [&](u8 raw, s32 bits) {
        s32 v = (s32)static_cast<s8>(raw);
        native::gea_write_bits_msb_first(packed, static_cast<u32>(v >> 31), (u32)v, bits, 1);
    };
    auto emit_s16 = [&](u16 raw, s32 bits) {
        s32 v = (s32)static_cast<s16>(raw);
        native::gea_write_bits_msb_first(packed, static_cast<u32>(v >> 31), (u32)v, bits, 1);
    };
    auto emit_u = [&](s32 v, s32 bits) {
        native::gea_write_bits_msb_first(packed, 0u, (u32)v, bits, 1);
    };

    native::gea_write_bits_msb_first(0, 0u, 0u, 0, 0);
    emit_s8(staged.style[0], 3);
    emit_s8(staged.style[1], 4);
    emit_s8(staged.style[2], 3);
    emit_s8(staged.style[3], 4);
    emit_s8(staged.style[4], 4);
    emit_s8(staged.style[5], 3);
    emit_s8(staged.style[6], 3);
    emit_s8(staged.style[7], 3);
    emit_s8(staged.stat[0], 5);
    emit_s8(staged.stat[1], 6);
    emit_s8(staged.stat[2], 4);
    emit_s8(staged.stat[3], 4);
    emit_s8(staged.stat[4], 4);
    emit_s8(staged.stat[5], 4);
    emit_s8(staged.stat[6], 4);
    emit_s8(staged.stat[7], 4);
    emit_s8(staged.stat[8], 4);
    emit_s8(staged.stat[9], 4);
    emit_s8(staged.stat[10], 4);
    emit_s8(staged.stat[11], 4);
    emit_s8(staged.stat[12], 3);
    emit_s8(staged.stat[13], 5);
    emit_s8(staged.trait[0], 3);
    emit_s8(staged.trait[1], 3);
    emit_s8(staged.trait[2], 4);
    emit_s8(staged.trait[3], 3);
    emit_s8(staged.trait[4], 3);
    emit_s16(staged.move_word_0, 9);
    emit_s8(staged.param_1e, 4);
    emit_s8(staged.param_1f, 4);
    emit_s16(staged.move_word_1, 9);
    emit_s8(staged.param_22, 4);
    emit_s8(staged.param_23, 3);
    emit_s8(staged.param_24, 3);
    emit_s8(staged.param_25, 4);
    emit_s8(staged.param_26, 4);
    emit_s8(staged.param_27, 3);
    emit_s16(staged.ai_word[0], 0xC);
    emit_s16(staged.ai_word[1], 0xC);
    emit_s16(staged.ai_word[2], 0xC);
    emit_s16(staged.ai_word[3], 0xC);
    emit_u((s32)staged.ai_byte[0], 3);
    emit_u((s32)staged.ai_byte[1], 3);
    emit_u((s32)staged.ai_byte[2], 3);
    emit_u((s32)staged.ai_byte[3], 3);
    emit_u(staged.flags, 0x20);
    emit_u(staged.extra_flags, 1);
    emit_u((s32)staged.weapon_word, 1);
    emit_u((s32)staged.extra_byte, 4);
}

// func_80125864 (draw_row_kind_14)
// Draw menu row kind 14: the list of entrant standings, 14 pixels per line, with
// alternating backing strips, a highlight on the bracket's current entrant and the standing
// text of each line. With eight or more entrants only a window is shown; in scrolling mode
// (kind data bit 15) it is scissored while it moves.
void cfg_draw_row_kind_14(P<P<void>> display_list, P<void> row) {
    u32 dl = *P<u32>(display_list.a);

    s16 entrant_count = nm::entrant_count();
    u32 style = static_cast<u32>(P<void>(nm::view::MenuRowView(row).style()).a);
    u32 pts = nm::view::WidgetStyleView(style).points();

    // Which entries are visible.
    s32 start_idx;
    s32 end_idx;
    if (entrant_count < 8) {
        start_idx = 0;
        end_idx = (s32)entrant_count;
    } else {
        u16 kd = nm::view::MenuRowView(row).kind_data();
        if ((kd & 0x8000u) != 0) {
            s32 low4 = (s32)(kd & 0xFu);
            start_idx = low4 - 1;
            end_idx = low4 + 9;
            emit_gfx(dl, 0xE7000000u, 0u);
            emit_gfx(dl, 0xED000128u, 0x00780304u);
        } else {
            start_idx = (s32)kd;
            end_idx = (s32)kd + 8;
        }
    }

    // Vertices for the line boundaries, then the two alternating backing pictures.
    u32 prim_cmd = dl;
    dl += 8u;
    native::ui_write_grey_prim_colour((s32)prim_cmd, 0, (s32)nm::view::MenuRowView(row).alpha());

    s32 vtx_base = nm::menu_vertex_cursor();
    emit_gfx(dl, 0xFC5196A3u, 0x112CFE7Fu);

    s32 end_plus_1 = end_idx + 1;
    for (s32 idx = start_idx; idx < end_plus_1; ++idx) {
        s32 dy = idx * 0xE;
        s32 v0 = nm::menu_vertex_cursor();
        nm::menu_vertex_cursor() = v0 + 0x10;
        native::misc_fill_grey_textured_vertex(v0, (s32)nm::view::VertexView(pts).x(), (s32)nm::view::VertexView(pts).y() + dy, 0, 0, 0xFF);

        s32 v1 = nm::menu_vertex_cursor();
        nm::menu_vertex_cursor() = v1 + 0x10;
        native::misc_fill_grey_textured_vertex(v1, (s32)nm::view::VertexView(pts).s(), (s32)nm::view::VertexView(pts).y() + dy, 0x7F, 0, 0);
    }

    for (s32 i = 0; i < 2; ++i) {
        s32 pic_id = (i == 0) ? 0x4F : 0x51;
        native::gta_load_menu_picture_block_dl(dl, pic_id);
        s32 vtx = vtx_base;
        for (s32 idx = start_idx; idx < end_idx; ++idx, vtx += 0x20) {
            if ((idx & 1) != i) {
                emit_gfx(dl, 0x01004008u, (u32)native::os_virtual_to_physical(vtx));
                emit_gfx(dl, 0x02140004u, 0x000003E0u);
                emit_gfx(dl, 0x02140006u, 0x0FE003E0u);
                emit_gfx(dl, 0x07000206u, 0x00000604u);
            }
        }
    }

    // Highlight the current entrant's line.
    s16 br_a = nm::bracket_entrant_a();
    if (br_a >= 0 && br_a < nm::entrant_count()) {
        emit_gfx(dl, 0xE7000000u, 0u);
        emit_gfx(dl, 0xFB000000u, 0xFFFFFFFFu);
        emit_gfx(dl, 0xFC51FEA3u, 0x44FE773Bu);

        u32 hi_prim = dl;
        dl += 8u;
        native::ui_write_grey_prim_colour((s32)hi_prim, 0, (s32)((u32)nm::view::MenuRowView(row).alpha() >> 1));

        s32 br_vtx = vtx_base + (((s32)nm::bracket_entrant_a() - start_idx) << 5);
        emit_gfx(dl, 0x01004008u, (u32)native::os_virtual_to_physical(br_vtx));

        emit_gfx(dl, 0x02100004u, 0xFFFFFFFFu);
        emit_gfx(dl, 0x02100006u, 0x000000FFu);
        emit_gfx(dl, 0x07000206u, 0x00000604u);
    }

    // Standing text for every visible line, then restore the scissor.
    emit_gfx(dl, 0xE7000000u, 0u);
    u32 prim_cmd3 = dl;
    dl += 8u;
    native::ui_write_grey_prim_colour((s32)prim_cmd3, 0, (s32)nm::view::MenuRowView(row).alpha());
    emit_gfx(dl, 0xFC5196A3u, 0x112CFE7Fu);
    native::awa_load_shared_palette_dl(dl);

    s32 vtx2 = vtx_base;
    for (s32 idx = start_idx; idx < end_idx; ++idx, vtx2 += 0x20) {
        emit_gfx(dl, 0x01004008u, (u32)native::os_virtual_to_physical(vtx2));

        emit_gfx(dl, 0x02140000u, 0x06000000u);
        emit_gfx(dl, 0x02140002u, 0u);
        emit_gfx(dl, 0x02140004u, 0x060001E0u);
        emit_gfx(dl, 0x02140006u, 0x000001E0u);

        u8 standing = *P<u8>(nm::addr::entrant_standings + (u32)idx);
        *P<u32>(display_list.a) = dl;
        native::caa_load_menu_text_texture(P<P<s32>>(display_list.a), (s32)standing, (s32)(0x80000000u | 0x32u));
        dl = *P<u32>(display_list.a);
        emit_gfx(dl, 0x07000206u, 0x00000604u);
    }

    if ((nm::view::MenuRowView(row).kind_data() & 0x8000u) != 0) {
        emit_gfx(dl, 0xE7000000u, 0u);
        emit_gfx(dl, 0xED000000u, 0x007803C0u);
    }

    *P<u32>(display_list.a) = dl;
}

static void cfg_result_words_for_code_native(s32 words[4], s32 code, s32 show) {
    words[0] = -1;
    words[1] = -1;
    if (show != 0) {
        if (code != 0xF) {
            words[0] = 0;
            words[1] = 1;
            s32 lo = code & 3;
            words[2] = (lo == 1) ? 2 : (lo == 2 ? 3 : 1);
            s32 hi = code & 0xC;
            words[3] = (hi == 4) ? 2 : (hi == 8 ? 3 : 1);
        }
    } else {
        words[2] = 0;
        words[3] = 1;
        if (code == 1) {
            words[0] = 0;
            words[1] = 1;
        } else if (code == 2) {
            words[0] = 1;
            words[1] = 0;
        } else {
            words[0] = 2;
            words[1] = 2;
        }
    }
}

// func_80116A18 (draw_results_panel)
// Draw one result strip of the results / bracket screen at height y: a shaded band, the
// names on each side (one or two per side by match type) and the centre box. For a decided
// match the result words, the match time and the finish text are shown; otherwise the
// "versus" picture and each side's controller badge. `x` selects the bracket match, or with
// bit 0x80 set the match just played. `flags` is the fade alpha (halved for the band).
void cfg_draw_results_panel(P<P<void>> display_list, s32 x, s32 y, u32 flags) {
    s32 ctrl_left = 0;
    s32 ctrl_right = 0;
    u32 dl = *P<u32>(display_list.a);

    // Shaded band across the screen.
    cfg_emit_gfx(dl, 0xDE000000u, 0x000F3780u);
    cfg_emit_gfx(dl, 0xDE000000u, 0x000F3748u);
    cfg_emit_gfx(dl, 0xE200001Cu, 0x00504240u);
    cfg_emit_gfx(dl, 0xFA000000u, (u32)(((s32)((flags >> 31) + flags) >> 1) & 0xFF));
    cfg_emit_gfx(dl, 0xFC51FEA3u, 0x44FE773Bu);
    cfg_emit_gfx(dl, 0xFB000000u, 0xFFFFFF00u);
    cfg_emit_gfx(dl, 0x02100000u, 0x4000FF80u);
    cfg_emit_gfx(dl, 0x02100002u, 0x4000FF80u);
    cfg_emit_gfx(dl, 0x02100004u, 0x4000FF80u);
    cfg_emit_gfx(dl, 0x02100006u, 0x4000FF80u);

    u32 y_top = ((u32)(y - 0x12) << 18) >> 16;
    cfg_emit_gfx(dl, 0x02180000u, y_top | 0x00800000u);
    cfg_emit_gfx(dl, 0x02180002u, y_top | 0x07000000u);

    u32 y_bot = ((u32)(y + 0x12) << 18) >> 16;
    cfg_emit_gfx(dl, 0x02180004u, y_bot | 0x00800000u);
    cfg_emit_gfx(dl, 0x02180006u, y_bot | 0x07000000u);
    cfg_emit_gfx(dl, 0x07000206u, 0x00000604u);
    cfg_emit_gfx(dl, 0xDE000000u, 0x000F37B0u);

    // Gather winner, time, finish code and the names for this strip.
    u32 match_type = static_cast<u32>(nm::match_type());
    s32 winner = 0;
    s32 minutes = 0;
    s32 seconds = 0;
    s32 end_text_code = 0;
    s32 name_l1 = 0;
    s32 name_l2 = 0;
    s32 name_r1 = 0;
    s32 name_r2 = 0;

    if ((x & 0x80) != 0) {
        winner = nm::match_winner();
        s32 res_off = ((s32)nm::result_entry() - 1) * 0xC;
        minutes = (s32)*P<s16>(nm::addr::result_time_minutes + (u32)res_off);
        seconds = (s32)*P<s16>(nm::addr::result_time_seconds + (u32)res_off);
        end_text_code = nm::results_panel_end_code() + 0xF0;
        if ((match_type & 0x11u) != 0) {
            name_l1 = native::menu_superstar_short_name((s32)nm::rematch_superstars(), (s32)nm::rematch_costumes());
            name_r1 = nm_arg<s32>(native::menu_superstar_short_name((s32)nm::rematch_superstar_1(), (s32)nm::rematch_costume_1()));
        } else {
            name_l1 = native::menu_superstar_short_name((s32)nm::rematch_superstars(), (s32)nm::rematch_costumes());
            name_l2 = native::menu_superstar_short_name((s32)nm::rematch_superstar_1(), (s32)nm::rematch_costume_1());
            name_r1 = native::menu_superstar_short_name((s32)nm::rematch_superstar_2(), (s32)nm::rematch_costume_2());
            name_r2 = nm_arg<s32>(native::menu_superstar_short_name((s32)nm::rematch_superstar_3(), (s32)nm::rematch_costume_3()));
        }
    } else {
        u32 x_off = (u32)(x * 8);
        winner = (s32)*P<s8>(nm::addr::bracket_match_result + x_off);
        minutes = (s32)*P<u8>(nm::addr::tournament_match_records + x_off);
        s32 ent_a = (s32)*P<s8>(nm::addr::bracket_match_entrant_a + x_off);
        seconds = (s32)*P<u8>(nm::addr::tournament_match_seconds + x_off);
        end_text_code = (s32)*P<u16>(nm::addr::tournament_match_text_code + x_off);
        ctrl_left = native::ctrl_entry_controller(ent_a);
        s32 ent_b = (s32)*P<s8>(nm::addr::bracket_match_entrant_b + x_off);
        ctrl_right = native::ctrl_entry_controller(ent_b);
        if ((match_type & 0x11u) != 0) {
            name_l1 = native::mn_pick_short_name((s32)*P<s8>(nm::addr::bracket_match_entrant_a + x_off));
            name_r1 = native::mn_pick_short_name((s32)*P<s8>(nm::addr::bracket_match_entrant_b + x_off));
        } else {
            name_l1 = native::mn_pick_short_name((s32)*P<s8>(nm::addr::bracket_match_entrant_a + x_off) * 2);
            name_l2 = native::mn_pick_short_name(static_cast<s32>(((s32)*P<s8>(nm::addr::bracket_match_entrant_a + x_off) * 2) | 1));
            ctrl_left = ctrl_left + 2;
            name_r1 = native::mn_pick_short_name((s32)*P<s8>(nm::addr::bracket_match_entrant_b + x_off) * 2);
            ctrl_right = ctrl_right + 2;
            name_r2 = native::mn_pick_short_name(static_cast<s32>(((s32)*P<s8>(nm::addr::bracket_match_entrant_b + x_off) * 2) | 1));
        }
    }

    // Names left and right, then the centre box.
    if ((match_type & 0x11u) != 0) {
        native::caa_draw_menu_text_id_at_dl(dl, name_l1, 0xB0, y, 0x78, 0x10);
    } else {
        native::caa_draw_menu_text_id_at_dl(dl, name_l1, 0xB0, y - 8, 0x78, 0x10);
        native::caa_draw_menu_text_id_at_dl(dl, name_l2, 0xB0, y + 8, 0x78, 0x10);
    }

    if ((match_type & 0x15u) != 0) {
        native::caa_draw_menu_text_id_at_dl(dl, name_r1, 0x130, y, 0x78, 0x20);
    } else {
        native::caa_draw_menu_text_id_at_dl(dl, name_r1, 0x130, y - 8, 0x78, 0x20);
        native::caa_draw_menu_text_id_at_dl(dl, name_r2, 0x130, y + 8, 0x78, 0x20);
    }

    *P<u32>(display_list.a) = dl;
    native::pmc_draw_results_box(display_list, 0xF0, y);
    dl = *P<u32>(display_list.a);

    // Decided: result words, time and finish text. Undecided: versus picture and controllers.
    if (winner != 0) {
        s32 show = (s32)((match_type >> 2) & 1u);
        s32 words[4] = {};
        cfg_result_words_for_code_native(words, winner, show);
        if (*P<u8>(nm::addr::story_dialog_flag) == 0u) {
            *P<u8>(nm::addr::story_dialog_flag) = 1u;
        }
        *P<u32>(display_list.a) = dl;
        s32 first_word = words[0];
        if (first_word < 0) {
            native::eng_draw_result_word((s32)display_list.a, 2, 2, y);
            native::eng_draw_result_word((s32)display_list.a, 2, 3, y);
            native::eng_draw_result_word((s32)display_list.a, 2, 1, y);
        } else {
            native::eng_draw_result_word((s32)display_list.a, first_word, words[2], y);
            native::eng_draw_result_word((s32)display_list.a, words[1], words[3], y);
        }
        dl = *P<u32>(display_list.a);
        s32 code_text = native::ui_text_for_code(end_text_code);
        if (code_text != 0) {
            u32 second_line = (u32)static_cast<s32>(native::chs_skip_text_line(code_text).a);
            s32 time_y = (*P<u8>(second_line) == 0u) ? (y - 8) : (y - 0xC);
            s32 time_text = native::gta_minutes_seconds_text(minutes, seconds);
            native::caa_draw_menu_text_id_at_dl(dl, time_text, 0xF0, time_y, 0x70, 0);
            s32 line1_y = (*P<u8>(second_line) == 0u) ? (y + 8) : y;
            native::caa_draw_menu_text_id_at_dl(dl, code_text, 0xF0, line1_y, 0x70, 0x40);
            if (*P<u8>(second_line) != 0u) {
                native::caa_draw_menu_text_id_at_dl(dl, (s32)second_line, 0xF0, y + 0xC, 0x70, 0x40);
            }
        }
    } else {
        cfg_emit_gfx(dl, 0xE3000C00u, 0u);
        s32 two_sides_pic = (s32)nm::two_sides_picture();
        if (native::gta_load_menu_picture_block_dl(dl, two_sides_pic) != 0) {
            cfg_emit_gfx(dl, ((u32)((y + 0x10) * 4) & 0xFFFu) | 0xE4400000u,
                            ((u32)((y - 0x10) * 4) & 0xFFFu) | 0x00380000u);
            cfg_emit_gfx(dl, 0xE1000000u, 0u);
            cfg_emit_gfx(dl, 0xF1000000u, 0x04000400u);
        }
        if (ctrl_left >= 0) {
            *P<u32>(display_list.a) = dl;
            native::qcs_draw_picture_band(display_list, ctrl_left, 0xC0, y);
            native::qcs_draw_picture_band(display_list, ctrl_right, 0x120, y);
            dl = *P<u32>(display_list.a);
        }
    }

    *P<u32>(display_list.a) = dl;
}

// func_80127390 (wrestler_state_81_grapple_attacker)
// Wrestler state 81: the attacker in a grapple tie-up. Phases: 0-1 lock up, 2 hold and
// steer the pair while the tie-up timer runs, 3-4 choose the grapple move from the inputs
// (or re-grab, get reversed, switch to the back), 5-6 launch the chosen move, 7 release when
// the tie-up times out, 8 a countered tie-up where he takes the damage, 9 finish, 10-11 the
// go-behind transition back to the hold.
void cfg_wrestler_state_81_grapple_attacker(s32 step) {

    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).flags_8a() = (u16)(nm::view::WrestlerView(his).flags_8a() | 0x2000u);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 0xCu) {
        return;
    }

    // Dispatch on phase.
    switch (phase) {
    case 0: {
        u8 tb = (u8)(nm::view::WrestlerView(his).tie_up_bits() & 0xF0u);
        nm::view::WrestlerView(his).tie_up_bits() = tb;
        native::caa_start_grapple_tie_up_attacker((s32)his, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
        u32 next_p = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
        nm::view::WrestlerView(his).phase() = next_p;
        [[fallthrough]];
    }
    case 1: {
        if (native::qcs_step_grapple_tie_up_attacker(step) != 0) {
            s32 gf = nm::view::WrestlerView(his).grab_flags();
            u32 next_p = 8u;
            if ((gf & 0x200000) == 0) {
                bool is_special = ((gf & 0x240) == 0x240);
                if (!is_special) {
                    is_special = ((gf & 0x140) == 0x140);
                }
                if (is_special) {
                    next_p = 4u;
                } else {
                    next_p = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
                }
            } else {
            }
            nm::view::WrestlerView(his).phase() = next_p;
        } else {
        }
        break;
    }
    case 2: {
        u16 sc = nm::view::WrestlerView(his).state_counter();
        if ((sc & 1u) == 0u) {
            nm::view::WrestlerView(his).state_counter() = (u16)(sc | 1u);
            s32 slot = (s32)nm::view::WrestlerView(his).slot();
            *P<s32>(nm::addr::grapple_steer_records + (u32)(slot * 0x18)) = 0;
            slot = (s32)nm::view::WrestlerView(his).slot();
            *P<s32>(nm::addr::grapple_steer_offset_y + (u32)(slot * 0x18)) = 0;
            f32 off_z = ((nm::view::WrestlerView(his).grab_flags() & 0x80) != 0) ? 53.5f : 73.5f;
            slot = (s32)nm::view::WrestlerView(his).slot();
            *P<f32>(nm::addr::grapple_steer_offset_z + (u32)(slot * 0x18)) = off_z;
            s32 ang = native::math_add_angles(nm::view::WrestlerView(his).facing(), 0x800);
            *P<s32>(nm::addr::grapple_steer_angle + (u32)((s32)nm::view::WrestlerView(his).slot() * 0x18)) = ang;
            nm::view::WrestlerView(his).flight_frames() = 0;
        }
        s32 steer_slot = (s32)nm::view::WrestlerView(his).slot();
        native::gwm_steer_grapple_pair_by_stick(step, (s32)(nm::addr::grapple_steer_records + (u32)(steer_slot * 0x18)));
        s32 cd = native::gea_count_down_grapple_tie_up(step);
        if (cd == 1) {
            u32 next_p = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
            nm::view::WrestlerView(his).phase() = next_p;
        } else if (cd != 0) {
            if (cd == 2) {
                u16 bf = (u16)(nm::view::WrestlerView(his).break_flags() | 1u);
                nm::view::WrestlerView(his).phase() = 7u;
                nm::view::WrestlerView(his).break_flags() = bf;
            }
        }
        break;
    }
    case 3:
        nm::view::WrestlerView(his).phase() = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
        [[fallthrough]];
    case 4: {
        u16 bf = (u16)(nm::view::WrestlerView(his).break_flags() | 2u);
        nm::view::WrestlerView(his).break_flags() = bf;
        s32 action = native::glb_pick_front_grapple_action(step);
        if (action != 0) {
            if (action == 2) {
                nm::view::WrestlerView(his).break_flags() = (u16)(nm::view::WrestlerView(his).break_flags() & 0xFFFDu);
                nm::view::WrestlerView(his).phase() = static_cast<u32>(nm::view::WrestlerView(his).phase()) - 2u;
            }
            if (action == 3) {
                u16 bf4 = (u16)(nm::view::WrestlerView(his).break_flags() | 4u);
                nm::view::WrestlerView(his).break_flags() = bf4;
                s32 anim = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 1);
                native::ama_start_animation((s32)his, anim, 1);
            }
            if (action == 4) {
                u16 bf5 = (u16)(nm::view::WrestlerView(his).break_flags() | 8u);
                nm::view::WrestlerView(his).phase() = 0xAu;
                nm::view::WrestlerView(his).break_flags() = bf5;
            }
        } else {
            s32 gf = nm::view::WrestlerView(his).grab_flags();
            u32 next_p = 6u;
            if ((gf & 0x100) != 0) {
                u32 mr = static_cast<u32>(P<void>(nm::view::WrestlerView(his).move_record()).a);
                if ((nm::view::MoveRecordView(mr).flags() & 0x100000) != 0) {
                    s32 file = ((gf & 0x80) != 0) ? 0x2F45 : 0x2F43;
                    native::ama_start_animation((s32)his, file, 1);
                    next_p = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
                } else {
                }
            } else {
            }
            nm::view::WrestlerView(his).phase() = next_p;
        }
        break;
    }
    case 5: {
        s32 left = (s32)nm::view::WrestlerView(his).anim_frames_left();
        if (left == 1) {
            u32 next_p = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
            nm::view::WrestlerView(his).phase() = next_p;
        }
        break;
    }
    case 6: {
        s32 kind = ((nm::view::WrestlerView(his).grab_flags() & 0x180) != 0) ? 1 : 3;
        s32 anim = native::movex_anim((s32)his, 0);
        native::ama_start_animation((s32)his, anim, kind);
        native::ama_set_wrestler_state((s32)his, 0x55);
        break;
    }
    case 7: {
        if ((nm::view::WrestlerView(his).grab_flags() & 0x700) == 0) {
            native::misc_push_out_of_walls_carrying_until_frame((s32)his, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 0, 2);
        }
        s32 left = (s32)nm::view::WrestlerView(his).anim_frames_left();
        if (left <= 0) {
            native::wrs_finish_animation_file((s32)his);
            native::wh_clear_partner_links((s32)his);
            s32 bit9 = nm::view::WrestlerView(his).grab_flags() & 0x200;
            if (bit9 != 0) {
                native::ama_start_animation((s32)his, 0x30F3, 3);
                nm::view::WrestlerView(his).phase() = 9u;
            } else {
                native::gcf_state_after_animation((s32)his);
            }
        }
        break;
    }
    case 8: {
        s32 left = (s32)nm::view::WrestlerView(his).anim_frames_left();
        if (left <= 0) {
            native::wrs_set_current_move((s32)his, 0);
            native::wh_copy_move_to_other((s32)his, (s32)his);
            native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)his);
            native::wrs_finish_animation_file((s32)his);
            native::ama_start_animation((s32)his, 0x2E86, 1);
        }
        break;
    }
    case 9:
        native::maf_on_animation_ending(step, 0x200);
        break;
    case 10: {
        s32 gf = nm::view::WrestlerView(his).grab_flags();
        s32 anim = ((gf & 0x80) != 0) ? 0x2E9D : 0x2E99;
        native::ama_start_animation((s32)his, anim, 2);
        nm::view::WrestlerView(his).break_flags() = (u16)(nm::view::WrestlerView(his).break_flags() & 0xFFF5u);
        u16 sc = nm::view::WrestlerView(his).state_counter();
        u16 cleared = (u16)(sc & 0xFFFEu);
        nm::view::WrestlerView(his).state_counter() = (u16)(((sc & 4u) != 0u) ? (cleared | 8u) : (cleared | 4u));
        u32 next_p = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
        nm::view::WrestlerView(his).phase() = next_p;
        break;
    }
    case 11: {
        native::misc_push_out_of_walls_carrying_until_frame((s32)his, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 0, 2);
        s32 left = (s32)nm::view::WrestlerView(his).anim_frames_left();
        if (left <= 0) {
            native::wrs_finish_animation_file((s32)his);
            s32 gf = nm::view::WrestlerView(his).grab_flags();
            s32 anim;
            if ((gf & 0x80) != 0) {
                nm::view::WrestlerView(his).grab_flags() = gf & ~0x80;
                anim = 0x2E81;
            } else {
                nm::view::WrestlerView(his).grab_flags() = gf | 0x80;
                anim = 0x2E85;
            }
            native::ama_start_animation((s32)his, anim, 1);
            nm::view::WrestlerView(his).slide_steps() = (s16)native::wh_grapple_tie_up_steps((s32)his, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
            nm::view::WrestlerView(his).phase() = 2u;
        }
        break;
    }
    }
}

// func_8013FAC8 (make_file_picture_widget)
// Build a full-screen picture widget from a streamed picture file (pool 3 only). Pictures
// that arrive as two halves are drawn as two 320x120 quads with an 8-bit palette texture
// each; others as one 320x240 quad.
void cfg_make_file_picture_widget(s32 pool, s32 index, s32 file) {
    if (pool != 3) {
        return;
    }

    // Reset the widget and make sure it owns eight vertices.
    u32 widget = (u32)(nm::widget_pool_4() + index * 0x13C);
    u32 draw_obj = static_cast<u32>(P<void>(nm::view::WidgetView(widget).draw_object()).a);
    nm::view::WidgetView(widget).mode() = (s8)-0x80;
    nm::view::WidgetView(widget).effects() = 0;
    if (draw_obj != 0u) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }

    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(widget).display_list()).a);
    *P<u32>(dl) = 0xDF000000u;
    nm::view::GfxView(dl).w1_u() = 0u;

    if (nm::view::WidgetView(widget).vertex_count() < 8) {
        s32 verts = nm::view::WidgetView(widget).vertices();
        if (verts != 0) {
            native::mem_heap_free(P<void>(verts));
            nm::view::WidgetView(widget).vertices() = 0;
        }
        nm::view::WidgetView(widget).vertex_count() = 8;
        nm::view::WidgetView(widget).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x80));
    }

    // Identity transform and the picture load.
    nm::view::WidgetView(widget).scale_x() = 1.0f;
    nm::view::WidgetView(widget).unknown_21() = 1;
    nm::view::WidgetView(widget).x() = 0.0f;    nm::view::WidgetView(widget).y() = 0.0f;    nm::view::WidgetView(widget).angle() = 0.0f;    nm::view::WidgetView(widget).scale_y() = 1.0f;

    f32 m[4][4];
    native::chs_make_widget_matrix_native(m, nm::view::WidgetView(widget).x(), nm::view::WidgetView(widget).y(), nm::view::WidgetView(widget).angle(), nm::view::WidgetView(widget).scale_x(), nm::view::WidgetView(widget).scale_y());
    native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, widget + 0xA4u);
    native::sh_empty_801407C0();

    s32 is_split = native::chs_load_widget_file_picture((s32)(widget + 0xE4u), (s32)(s16)file, index) & 0xFF;
    u32 verts = static_cast<u32>(nm::view::WidgetView(widget).vertices());

    // Quad vertices for the split or single layout.
    if (is_split != 0) {
        cfg_set_vtx(verts, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 1, 0x140, 0, 0x800, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 2, 0, 0x78, 0, 0x400, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 3, 0x140, 0x78, 0x800, 0x400, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 4, 0, 0x78, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 5, 0x140, 0x78, 0x800, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 6, 0, 0xF0, 0, 0x400, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 7, 0x140, 0xF0, 0x800, 0x400, 0xFF, 0xFF, 0xFF, 0xFF);
    } else {
        cfg_set_vtx(verts, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 1, 0x140, 0, 0x800, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 2, 0, 0xF0, 0, 0x800, 0xFF, 0xFF, 0xFF, 0xFF);
        cfg_set_vtx(verts, 3, 0x140, 0xF0, 0x800, 0x800, 0xFF, 0xFF, 0xFF, 0xFF);
    }

    // Render state, then the texture loads and triangles for one or two halves.
    u32 gfx = static_cast<u32>(P<void>(nm::view::WidgetView(widget).display_list()).a);
    cfg_emit_gfx(gfx, 0xE3000A01u, 0u);
    cfg_emit_gfx(gfx, 0xFA000000u, 1u);
    cfg_emit_gfx(gfx, 0xFC40C281u, 0xFF87F7FBu);
    cfg_emit_gfx(gfx, 0xE200001Cu, 0x00504240u);
    cfg_emit_gfx(gfx, 0xE3001001u, 0x00008000u);

    u32 pal_phys = (u32)(nm::view::WidgetView(widget).palette() - 0x80000000u);
    u32 pic_phys = (u32)(static_cast<s32>(P<void>(nm::view::WidgetView(widget).picture()).a) - 0x80000000u);

    if (is_split != 0) {
        cfg_emit_gfx(gfx, 0xFD100000u, pal_phys);
        cfg_emit_gfx(gfx, 0xE8000000u, 0u);
        cfg_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        cfg_emit_gfx(gfx, 0xE6000000u, 0u);
        cfg_emit_gfx(gfx, 0xF0000000u, 0x073FC000u);
        cfg_emit_gfx(gfx, 0xE7000000u, 0u);
        cfg_emit_gfx(gfx, 0xFD500000u, pic_phys);
        cfg_emit_gfx(gfx, 0xF5500000u, 0x07080200u);
        cfg_emit_gfx(gfx, 0xE6000000u, 0u);
        cfg_emit_gfx(gfx, 0xF3000000u, 0x073FF100u);
        cfg_emit_gfx(gfx, 0xE7000000u, 0u);
        cfg_emit_gfx(gfx, 0xF5481000u, 0x00080200u);
        cfg_emit_gfx(gfx, 0xF2000000u, 0x000FC07Cu);
        u32 vtx_phys1 = (u32)native::os_virtual_to_physical(nm::view::WidgetView(widget).vertices());
        cfg_emit_gfx(gfx, 0x01008010u, vtx_phys1);
        cfg_emit_gfx(gfx, 0x06000402u, 0x00020406u);

        cfg_emit_gfx(gfx, 0xFD500000u, (u32)(static_cast<s32>(P<void>(nm::view::WidgetView(widget).picture()).a) - 0x80000000u + 0x7C0u));
        cfg_emit_gfx(gfx, 0xF5500000u, 0x07080200u);
        cfg_emit_gfx(gfx, 0xE6000000u, 0u);
        cfg_emit_gfx(gfx, 0xF3000000u, 0x073FF100u);
        cfg_emit_gfx(gfx, 0xE7000000u, 0u);
        cfg_emit_gfx(gfx, 0xF5481000u, 0x00080200u);
        cfg_emit_gfx(gfx, 0xF2000000u, 0x000FC07Cu);
        u32 vtx_phys2 = (u32)native::os_virtual_to_physical(nm::view::WidgetView(widget).vertices());
        cfg_emit_gfx(gfx, 0x01008010u, vtx_phys2);
        cfg_emit_gfx(gfx, 0x06080C0Au, 0x000A0C0Eu);
    } else {
        cfg_emit_gfx(gfx, 0xFD100000u, pal_phys);
        cfg_emit_gfx(gfx, 0xE8000000u, 0u);
        cfg_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        cfg_emit_gfx(gfx, 0xE6000000u, 0u);
        cfg_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
        cfg_emit_gfx(gfx, 0xE7000000u, 0u);
        cfg_emit_gfx(gfx, 0xFD500000u, pic_phys);
        cfg_emit_gfx(gfx, 0xF5500000u, 0x07080200u);
        cfg_emit_gfx(gfx, 0xE6000000u, 0u);
        cfg_emit_gfx(gfx, 0xF3000000u, 0x073FF200u);
        cfg_emit_gfx(gfx, 0xE7000000u, 0u);
        cfg_emit_gfx(gfx, 0xF5400800u, 0x00080200u);
        cfg_emit_gfx(gfx, 0xF2000000u, 0x000FC0FCu);
        u32 vtx_phys = (u32)native::os_virtual_to_physical(nm::view::WidgetView(widget).vertices());
        cfg_emit_gfx(gfx, 0x01004008u, vtx_phys);
        cfg_emit_gfx(gfx, 0x06000402u, 0x00020406u);
    }

    cfg_emit_gfx(gfx, 0xE7000000u, 0u);
    cfg_emit_gfx(gfx, 0xDF000000u, 0u);
}

// func_801159AC (draw_rock_catchphrase)
// Draw the intro's catchphrase text effect: a middle word that stretches in over the first
// 16 frames with the leading text placed to its left, and a trailing word drawn twice that
// grows and then pulses; the whole effect fades out between frames 60 and 75.
void cfg_draw_rock_catchphrase(P<P<s32>> list, P<void> layer) {
    s32 middle_w = 0;

    // Common state and the fade alpha.
    u32 dl = *P<u32>(list.a);
    cfg_emit_gfx(dl, 0xDE000000u, 0x000F3780u);
    cfg_emit_gfx(dl, 0xDE000000u, 0x000F3748u);

    s32 f_alpha = (s32)nm::view::IntroLayerView(layer).frame();
    s32 alpha = 0xFF;
    if (f_alpha >= 0x3C) {
        alpha = (f_alpha < 0x4B) ? ((0x4B - f_alpha) * 0xF) : 0;
    }
    cfg_emit_gfx(dl, 0xFA000000u, (u32)(alpha & 0xFF));
    cfg_emit_gfx(dl, 0xFB000000u, 0u);

    native::awa_load_shared_palette_dl(dl);

    // Middle piece: width and height grow with the layer frame.
    u32 rec1 = (u32)native::caa_draw_styled_text_dl(dl, nm::rock_catchphrase_piece_1(), (s32)(0x80000000u | 0x8000u));
    if (rec1 != 0u) {
        s32 f2 = (s32)nm::view::IntroLayerView(layer).frame();
        s32 sx = (f2 < 0x10) ? (f2 * 0x70 + 0x100) : 0x800;
        s32 w_raw = (s32)nm::view::TextTextureRecordView(rec1).stride() * sx;
        if (w_raw < 0) {
            w_raw += 0xFF;
        }
        s32 w = w_raw >> 8;
        s32 lx = (s32)nm::view::IntroLayerView(layer).x();
        s32 x0 = lx - ((s32)(w + ((u32)w_raw >> 31)) >> 1);
        s32 x1 = x0 + w;
        middle_w = w;

        s32 f3 = (s32)nm::view::IntroLayerView(layer).frame();
        s32 sy = (f3 < 8) ? 0x100 : ((f3 < 0x10) ? ((f3 - 8) * 0xE0 + 0x100) : 0x800);
        s32 h_raw = (s32)nm::view::TextTextureRecordView(rec1).height() * sy;
        if (h_raw < 0) {
            h_raw += 0x1FF;
        }
        s32 hh = h_raw >> 9;
        s32 y0 = (s32)nm::view::IntroLayerView(layer).y() - hh;
        s32 y2 = (s32)nm::view::IntroLayerView(layer).y() + hh;
        s32 y1 = (s32)nm::view::IntroLayerView(layer).y() - hh;
        s32 y3 = (s32)nm::view::IntroLayerView(layer).y() + hh;

        cfg_emit_catchphrase_quad(dl, x0, x1, y0, y1, y2, y3, rec1);
    }

    // Left piece: fixed size, placed against the middle piece.
    u32 rec2 = (u32)native::caa_draw_styled_text_dl(dl, nm::rock_catchphrase_pieces(), (s32)(0x80000000u | 0x8000u));
    if (rec2 != 0u) {
        s32 tw = (s32)nm::view::TextTextureRecordView(rec2).stride();
        s32 th = (s32)nm::view::TextTextureRecordView(rec2).height();
        s32 x0 = ((s32)nm::view::IntroLayerView(layer).x() - (middle_w / 2)) - tw;
        s32 x1 = x0 + tw;
        s32 ly = (s32)nm::view::IntroLayerView(layer).y();
        s32 hh = th / 2;
        cfg_emit_catchphrase_quad(dl, x0, x1, ly - hh, ly - hh, ly + hh, ly + hh, rec2);
    }

    // Right piece: drawn twice, each with its own pulsing height.
    u32 rec3 = (u32)native::caa_draw_styled_text_dl(dl, nm::rock_catchphrase_piece_2(), (s32)(0x80000000u | 0x8000u));
    if (rec3 != 0u) {
        s32 x0 = (s32)nm::view::IntroLayerView(layer).x() + ((s32)(middle_w + ((u32)middle_w >> 31)) >> 1);
        s32 f4 = (s32)nm::view::IntroLayerView(layer).frame();
        s32 sx = (f4 < 0x10) ? (f4 * 0x70 + 0x100) : 0x800;
        s32 w_raw = (s32)nm::view::TextTextureRecordView(rec3).stride() * sx;
        if (w_raw < 0) {
            w_raw += 0xFF;
        }
        s32 w = w_raw >> 8;
        s32 x1 = x0 + w;

        s32 f5 = (s32)nm::view::IntroLayerView(layer).frame();
        s32 step1;
        if (f5 < 8) {
            step1 = 0;
        } else if (f5 < 0x10) {
            step1 = (f5 - 8) * 2;
        } else if (((u32)(f5 - 0x1E) & 0xFFFFu) < 0x28u) {
            s32 d = f5 - 0x1E;
            step1 = ((d & 4) != 0) ? ((d & 3) * 4) : (0x10 - (d & 3) * 4);
        } else {
            step1 = 0x10;
        }
        s32 h1_raw = (s32)nm::view::TextTextureRecordView(rec3).height() * (step1 * 0x70 + 0x100);
        if (h1_raw < 0) {
            h1_raw += 0x1FF;
        }
        s32 hh1 = h1_raw >> 9;
        s32 ly1 = (s32)nm::view::IntroLayerView(layer).y();
        cfg_emit_catchphrase_quad(dl, x0, x1, ly1 - hh1, ly1 - hh1, ly1 + hh1, ly1 + hh1, rec3);

        s32 f6 = (s32)nm::view::IntroLayerView(layer).frame();
        s32 step2;
        if (f6 < 8) {
            step2 = 0;
        } else if (f6 < 0x10) {
            step2 = (f6 - 8) * 2;
        } else if (((u32)(f6 - 0x22) & 0xFFFFu) < 0x24u) {
            s32 d = f6 - 0x22;
            step2 = ((d & 4) != 0) ? ((d & 3) * 4) : (0x10 - (d & 3) * 4);
        } else {
            step2 = 0x10;
        }
        s32 h2_raw = (s32)nm::view::TextTextureRecordView(rec3).height() * (step2 * 0x70 + 0x100);
        if (h2_raw < 0) {
            h2_raw += 0xFF;
        }
        s32 hh2 = (s32)((h2_raw >> 8) + ((u32)h2_raw >> 31)) >> 1;
        s32 ly2 = (s32)nm::view::IntroLayerView(layer).y();
        cfg_emit_catchphrase_quad(dl, x1, x1 + w, ly2 - hh2, ly2 - hh2, ly2 + hh2, ly2 + hh2, rec3);
    }

    *P<u32>(list.a) = dl;
}

// func_8010B690 (appearance_page_enter)
// Open the appearance page of the editor: seventeen part rows in two columns, the tab bars,
// the costume number and name captions (tinted per costume), the copy/reset prompts where
// they apply, the preview actor placement and the cursor frame at the remembered row.
// The preview is hidden on the last two rows, which set the preview flags instead.
static u8 cfg_find_part_option_kind(s32 part, s32 id) {
    u32 file_base = (u32)native::qcs_load_page_text_file((s32)*P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2)));
    s32 group_count = nm::view::DataTableHeaderView(file_base).count_byte();
    u32 cur = file_base + 0xAu;

    for (s32 i = 0; i < group_count; ++i) {
        while (*P<u8>(cur++) != 0u) {
        }
        u32 item_count = *P<u8>(cur);
        cur += 3u;

        for (s32 j = 0; j < (s32)item_count; ++j) {
            u32 name_ptr = cur + 1u;
            u32 item_id = *P<u8>(cur);

            u32 scan = name_ptr;
            while (*P<u8>(scan) != 0u) {
                scan += 1u;
            }
            u8 extra0 = (u8)nm::view::PartColourPairView(scan).col_a();
            cur = scan + 3u;

            if ((s32)(item_id & 0xFFu) == id) {
                return extra0;
            }
        }
    }
    return 0u;
}

void cfg_appearance_page_enter(P<void> editor) {
    // Page setup; note whether an original roster superstar is being edited.
    native::brc_flip_widget_pool();
    nm::page_list_last_widget() = 0x10;
    nm::page_list_widget() = 0;
    nm::parameter_points_left() = 0x11;
    native::hfs_glide_page_box_to(0, 0x50, 0x140, 0x75);

    if (nm::view::EditorStateView(editor).edit_kind() == 1 && nm::view::EditorStateView(editor).superstar() < 0xA00) {
        nm::editor_roster_superstar() = 1u;
    } else {
        nm::editor_roster_superstar() = 0u;
    }

    u32 preview_actor = nm::view::EditorStateView(editor).actors();
    s32 body_look = (s32)static_cast<s8>(nm::view::SceneActorView(preview_actor).wanted_looks());
    nm::appearance_body_option_kind() = (s32)cfg_find_part_option_kind(4, body_look);

    // The fifteen regular part rows, then the two extra rows below them.
    struct AppearanceRowDef {
        s32 x;
        s32 y;
        u32 text_addr;
        s32 flag9;
        s32 parent;
    };
    static constexpr AppearanceRowDef kRows[15] = {
        {0x46, 0x69, nm::addr::text_body, 1, -1},
        {0x46, 0x73, nm::addr::text_head, 1, 0},
        {0x46, 0x7D, nm::addr::edit_row_label_2, 1, 0},
        {0x46, 0x87, nm::addr::edit_row_label_3, 1, 0},
        {0x46, 0x91, nm::addr::edit_row_label_4, 1, 0},
        {0x46, 0x9B, nm::addr::variant_quads, 1, 0},
        {0x46, 0xA5, nm::addr::edit_row_label_5, 1, 0},
        {0x46, 0xAF, nm::addr::edit_row_label_6, 1, 0},
        {0x46, 0xB9, nm::addr::edit_row_label_7, 1, 0},
        {0xFA, 0x69, nm::addr::text_tattoo, 1, 0},
        {0xFA, 0x73, nm::addr::edit_row_label_8, 1, 0},
        {0xFA, 0x7D, nm::addr::edit_row_label_9, 1, 0},
        {0xFA, 0x87, nm::addr::edit_row_label_10, 1, 0},
        {0xFA, 0x91, nm::addr::edit_row_label_11, 1, 0},
        {0xFA, 0x9B, nm::addr::edit_row_label_12, 0, 0},
    };
    for (s32 i = 0; i < 15; ++i) {
        native::gla_make_text_and_picture_widget(1, i, static_cast<s32>(kRows[i].x), static_cast<s32>(kRows[i].y), 0xC, 0xA, (s32)kRows[i].text_addr, 5, 0, static_cast<s32>(kRows[i].flag9), 0x5A, 4, 0x4A10, 0x4A0F, -1, static_cast<s32>(kRows[i].parent));
    }

    if (nm::appearance_body_option_kind() == 2) {
        native::gwm_menu_widget_command(1, 4, 8, -0x808081, 0, 0);
    }

    native::gla_make_text_and_picture_widget(1, 0xF, 0xFA, 0xAF, 9, 0xA, (s32)nm::addr::edit_row_label_13, 5, 0, 1, 0x5A, 4, 0x4A10, 0x4A0F, -1, 0);
    native::gla_make_text_and_picture_widget(1, 0x10, 0xFA, 0xB9, 9, 0xA, (s32)nm::addr::multi_play_mode_defs, 5, 0, 1, 0x5A, 4, 0x4A10, 0x4A0F, -1, 0);
    native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 3);

    // Tab bars, costume captions and the optional button prompts (each created once).
    if (native::gwm_menu_widget_command(0, 0x17, 0x16, 0, 0, 0) == 0) {
        for (s32 i = 0; i < 6; ++i) {
            native::gwm_menu_widget_command(0, i + 0x17, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, i + 0x1D, 0x10, 0xA, 0, 0);
        }
        native::gwm_menu_widget_command(0, 0x23, 0x10, 0xA, 0, 3);
        native::gwm_menu_widget_command(0, 0x2D, 2, 0x1E, 0x35, 0);
        native::gwm_menu_widget_command(0, 0x2D, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x2E, 2, 0x122, 0x41, 0);
        native::gwm_menu_widget_command(0, 0x2E, 0x10, 0xA, 0, 0);
    }

    if (native::gwm_menu_widget_command(0, 0x36, 0x16, 0, 0, 0) == 0) {
        u8 tmp_buf[0x40]{};
        native::eng_format_string_host(tmp_buf, sizeof(tmp_buf), (s32)nm::addr::rom_fmt_type, nm::view::EditorStateView(editor).costume() + 1, 0);
        native::gwm_make_text_widget_host(0, 0x36, 0x50, 0x5A, 0xC, 0xC, tmp_buf, 5, -1, -1);
        native::gwm_menu_widget_command(0, 0x36, 0x10, 0xA, 0, 0);
        native::eng_format_string_host(tmp_buf, sizeof(tmp_buf), (s32)nm::addr::rom_fmt_string, (s32)(editor + 0x27D), 0);
        native::gwm_make_text_widget_host(0, 0x35, 0xA0, 0x5A, 0xC, 0xC, tmp_buf, 5, -1, -1);
        native::gwm_menu_widget_command(0, 0x35, 0x10, 0xA, 0, 0);
        s32 col1 = *P<s32>(nm::addr::appearance_costume_colours + (u32)(nm::view::EditorStateView(editor).costume() * 4));
        native::gwm_menu_widget_command(0, 0x36, 8, col1, 0, 0);
        s32 col2 = *P<s32>(nm::addr::appearance_costume_colours + (u32)(nm::view::EditorStateView(editor).costume() * 4));
        native::gwm_menu_widget_command(0, 0x35, 8, col2, 0, 0);
    }

    if (nm::view::EditorStateView(editor).edit_kind() != 7) {
        if (native::gwm_menu_widget_command(0, 0x2B, 0x16, 0, 0, 0) == 0) {
            native::gwm_menu_widget_command(0, 0x2B, 2, 0xFA, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x2B, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, 0x33, 2, 0x116, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x33, 0x10, 0xA, 0, 0);
        }
        if (nm::editor_roster_superstar() != 0u) {
            if (native::gwm_menu_widget_command(0, 0x2F, 0x16, 0, 0, 0) == 0) {
                native::gwm_menu_widget_command(0, 0x2F, 2, 0xB4, 0xDA, 0);
                native::gwm_menu_widget_command(0, 0x2F, 0x10, 0xA, 0, 0);
                native::gwm_menu_widget_command(0, 0x4C, 2, 0xD0, 0xDA, 0);
                native::gwm_menu_widget_command(0, 0x4C, 0x10, 0xA, 0, 0);
            }
        }
    }

    // Tab colours with the second tab active.
    for (s32 tab = 0; tab < 6; ++tab) {
        if (tab == 1) {
            native::gwm_menu_widget_command(0, 0x18, 8, -0xBFBFC0, 0, 0);
            native::gwm_menu_widget_command(0, 0x1E, 8, -0x5F5F60, 0, 0);
        } else {
            native::gwm_menu_widget_command(0, tab + 0x17, 8, -0x5F5F60, 0, 0);
            native::gwm_menu_widget_command(0, tab + 0x1D, 8, -0xBFBFC0, 0, 0);
        }
    }

    native::gwm_menu_widget_command(0, 0x23, 0x19, 0, 0, 3);
    native::gwm_menu_widget_command(0, 0x24, 0x19, 1, 0, 0);

    // Preview actor placement and visibility for the current row.
    u32 pa = nm::view::EditorStateView(editor).actors();
    nm::view::SceneActorView(pa).x() = 0.0f;    nm::view::SceneActorView(pa).y() = 55.0f;
    nm::view::SceneActorView(pa).z() = -650.0f;
    nm::view::SceneActorView(pa).facing() = 0x8E3;

    s32 cur = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
    if ((u32)(cur - 0xF) < 2u) {
        nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
        nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).draw_flags() = 0x80;
    } else {
        nm::view::EditorStateView(editor).actor_draw_flags() = 4;
    }

    cur = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
    if (cur == 0xF) {
        nm::editor_preview_flags() = 1;
    } else if (cur == 0x10) {
        nm::editor_preview_flags() = 3;
    } else {
        nm::editor_preview_flags() = 0;
    }

    // Cursor frame position from the row index, then page state and view-only handling.
    cur = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
    f32 cx;
    s32 row_idx;
    if (cur < 9) {
        cx = 70.0f;
        row_idx = cur;
    } else if (cur < 0xF) {
        cx = 250.0f;
        row_idx = cur - 9;
    } else {
        cx = 250.0f;
        row_idx = cur - 8;
    }
    f32 cy = (f32)(row_idx * 10 + 0x69);

    native::gla_make_picture_widget(0, 0xA, LIFT_TRUNC_W_S(cx), LIFT_TRUNC_W_S(cy), 0x5A, 0x14, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    nm::appearance_line_ease_frames() = 2;
    const u8 em = static_cast<u8>(nm::view::EditorStateView(editor).edit_mode());
    s32 view_only = (em == 0u || em == 3u) ? 1 : 0;
    nm::editor_view_only() = (s8)view_only;
    native::gwm_menu_widget_command(0, 0x4A, static_cast<s32>((view_only != 0) ? 0x13 : 0x12), static_cast<s32>((view_only != 0) ? 0xA : 5), 0, 0);
    nm::page_input_delay() = 0xA;
    nm::ref<s8>(nm::addr::appearance_marker_stale) = 1;
}

// func_8013CA58 (make_title_bar_widgets)
// Build a slanted title bar from two linked widgets: a flat-coloured polygon filling the
// bar shape, and a child with the title picture laid along its lower edge. The bar runs the
// full 320 width with a step between (x, arg4) and (arg5, arg6); arg7 is the picture strip's
// height and `colour` the fill.
void cfg_make_title_bar_widgets(s32 pool, s32 index, s32 child, s32 x, s32 arg4, u16 arg5, u16 arg6, s32 arg7, u32 colour, u16 picture_file, u16 palette_file) {
    // Both widgets must exist; link, reset and size their vertex buffers.
    u32 w1 = (u32)native::pmc_menu_widget_pointer(pool, index);
    if (w1 == 0u) {
        return;
    }
    u32 w2 = (u32)native::pmc_menu_widget_pointer(pool, child);
    if (w2 == 0u) {
        return;
    }

    native::menu_add_widget_child((s32)w1, (s32)w2);
    nm::view::WidgetView(w1).mode() = (s8)-0x80;
    nm::view::WidgetView(w2).mode() = (s8)-0x80;
    nm::view::WidgetView(w1).effects() = 0;
    nm::view::WidgetView(w2).effects() = 0;

    u32 dobj1 = static_cast<u32>(P<void>(nm::view::WidgetView(w1).draw_object()).a);
    if (dobj1 != 0u) {
        nm::view::DrawObjectView(dobj1).depth_bias_i() = 0;
    }
    u32 dobj2 = static_cast<u32>(P<void>(nm::view::WidgetView(w2).draw_object()).a);
    if (dobj2 != 0u) {
        nm::view::DrawObjectView(dobj2).depth_bias_i() = 0;
    }

    u32 dl1 = static_cast<u32>(P<void>(nm::view::WidgetView(w1).display_list()).a);
    *P<u32>(dl1) = 0xDF000000u;
    nm::view::GfxView(dl1).w1_u() = 0u;
    u32 dl2 = static_cast<u32>(P<void>(nm::view::WidgetView(w2).display_list()).a);
    *P<u32>(dl2) = 0xDF000000u;
    nm::view::GfxView(dl2).w1_u() = 0u;

    if (nm::view::WidgetView(w1).vertex_count() < 6) {
        s32 v = nm::view::WidgetView(w1).vertices();
        if (v != 0) {
            native::mem_heap_free(v);
            nm::view::WidgetView(w1).vertices() = 0;
        }
        nm::view::WidgetView(w1).vertex_count() = 6;
        nm::view::WidgetView(w1).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x60));
    }
    if (nm::view::WidgetView(w2).vertex_count() < 8) {
        s32 v = nm::view::WidgetView(w2).vertices();
        if (v != 0) {
            native::mem_heap_free(v);
            nm::view::WidgetView(w2).vertices() = 0;
        }
        nm::view::WidgetView(w2).vertex_count() = 8;
        nm::view::WidgetView(w2).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x80));
    }

    // Identity transforms and the title picture.
    auto init_transform = [&](u32 w) {
        nm::view::WidgetView(w).scale_x() = 1.0f;
        nm::view::WidgetView(w).unknown_21() = 1;
        nm::view::WidgetView(w).x() = 0.0f;        nm::view::WidgetView(w).y() = 0.0f;        nm::view::WidgetView(w).angle() = 0.0f;        nm::view::WidgetView(w).scale_y() = 1.0f;
        f32 m[4][4];
        native::chs_make_widget_matrix_native(m, nm::view::WidgetView(w).x(), nm::view::WidgetView(w).y(), nm::view::WidgetView(w).angle(), nm::view::WidgetView(w).scale_x(), nm::view::WidgetView(w).scale_y());
        native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, w + 0xA4u);
    };
    init_transform(w1);
    init_transform(w2);

    native::sls_release_widget_picture((s32)(w1 + 0xE4u));
    native::sls_release_widget_picture((s32)(w2 + 0xE4u));
    native::glc_get_widget_picture((s32)(s16)picture_file, (s32)(s16)palette_file, (s32)(w2 + 0xE4u), 0);

    u32 pic = static_cast<u32>(P<void>(nm::view::WidgetView(w2).picture()).a);
    u32 pw = (u32)nm::view::SmallPictureHeaderView(pic).width_minus1() + 1u;
    s32 ph = (s32)nm::view::SmallPictureHeaderView(pic).height_minus1() + 1;

    u8 cr = (u8)((colour >> 16) & 0xFFu);
    u8 cg = (u8)((colour >> 8) & 0xFFu);
    u8 cb = (u8)(colour & 0xFFu);
    u8 ca = (u8)(colour >> 24);

    // Vertices: six for the coloured shape, eight for the textured strip.
    u32 v1 = static_cast<u32>(nm::view::WidgetView(w1).vertices());
    cfg_set_vtx(v1, 0, 0, 0, 0, 0, cr, cg, cb, ca);
    cfg_set_vtx(v1, 1, 0x140, 0, 0, 0, cr, cg, cb, ca);
    cfg_set_vtx(v1, 2, 0, (s16)arg4, 0, 0, cr, cg, cb, ca);
    cfg_set_vtx(v1, 3, (s16)x, (s16)arg4, 0, 0, cr, cg, cb, ca);
    cfg_set_vtx(v1, 4, (s16)arg5, (s16)arg6, 0, 0, cr, cg, cb, ca);
    cfg_set_vtx(v1, 5, 0x140, (s16)arg6, 0, 0, cr, cg, cb, ca);

    u32 v2 = static_cast<u32>(nm::view::WidgetView(w2).vertices());
    s16 s_max = (s16)(pw << 5);
    s16 t_max = (s16)(ph << 5);
    s16 y_low1 = (s16)(arg4 + arg7);
    s16 y_low2 = (s16)((s32)arg6 + arg7);
    cfg_set_vtx(v2, 0, 0, (s16)arg4, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF);
    cfg_set_vtx(v2, 1, (s16)x, (s16)arg4, s_max, 0, 0xFF, 0xFF, 0xFF, 0xFF);
    cfg_set_vtx(v2, 2, (s16)arg5, (s16)arg6, s_max, 0, 0xFF, 0xFF, 0xFF, 0xFF);
    cfg_set_vtx(v2, 3, 0x140, (s16)arg6, s_max, 0, 0xFF, 0xFF, 0xFF, 0xFF);
    cfg_set_vtx(v2, 4, 0, y_low1, 0, t_max, 0xFF, 0xFF, 0xFF, 0xFF);
    cfg_set_vtx(v2, 5, (s16)x, y_low1, s_max, t_max, 0xFF, 0xFF, 0xFF, 0xFF);
    cfg_set_vtx(v2, 6, (s16)arg5, y_low2, s_max, t_max, 0xFF, 0xFF, 0xFF, 0xFF);
    cfg_set_vtx(v2, 7, 0x140, y_low2, s_max, t_max, 0xFF, 0xFF, 0xFF, 0xFF);

    // Display lists: the flat fill, then the texture load and three quads of the strip.
    u32 gfx1 = static_cast<u32>(P<void>(nm::view::WidgetView(w1).display_list()).a);
    cfg_emit_gfx(gfx1, 0xE3000A01u, 0u);
    cfg_emit_gfx(gfx1, 0xFCFFFFFFu, 0xFFFE793Cu);
    cfg_emit_gfx(gfx1, 0xE200001Cu, 0x00504240u);
    u32 v1_phys = (u32)native::os_virtual_to_physical(nm::view::WidgetView(w1).vertices());
    cfg_emit_gfx(gfx1, 0x0100600Cu, v1_phys);
    cfg_emit_gfx(gfx1, 0x0600080Au, 0x00000A02u);
    cfg_emit_gfx(gfx1, 0x06000406u, 0x00000608u);
    cfg_emit_gfx(gfx1, 0xE7000000u, 0u);
    cfg_emit_gfx(gfx1, 0xDF000000u, 0u);

    u32 gfx2 = static_cast<u32>(P<void>(nm::view::WidgetView(w2).display_list()).a);
    cfg_emit_gfx(gfx2, 0xE3000A01u, 0u);
    cfg_emit_gfx(gfx2, 0xFA000000u, 1u);
    cfg_emit_gfx(gfx2, 0xFC40C281u, 0xFF87F7FBu);
    cfg_emit_gfx(gfx2, 0xE3001001u, 0x00008000u);
    cfg_emit_gfx(gfx2, 0xFD100000u, (u32)(nm::view::WidgetView(w2).palette() - 0x80000000u));
    cfg_emit_gfx(gfx2, 0xE8000000u, 0u);
    cfg_emit_gfx(gfx2, 0xF5000100u, 0x07000000u);
    cfg_emit_gfx(gfx2, 0xE6000000u, 0u);
    cfg_emit_gfx(gfx2, 0xF0000000u, 0x0703C000u);
    cfg_emit_gfx(gfx2, 0xE7000000u, 0u);
    cfg_emit_gfx(gfx2, 0xFD500000u, static_cast<u32>(P<void>(nm::view::WidgetView(w2).picture()).a) - 0x80000000u + 0x8u);
    cfg_emit_gfx(gfx2, 0xF5500000u, 0x07080200u);
    cfg_emit_gfx(gfx2, 0xE6000000u, 0u);

    u32 dxt_div = pw >> 4;
    u32 dxt_num = (dxt_div != 0u) ? (dxt_div + 0x7FFu) : 0x800u;
    u32 texels = (((u32)((s32)pw * ph + 3) >> 2) - 1u);
    if (texels >= 0x800u) {
        texels = 0x7FFu;
    }
    u32 lb_hi = ((texels & 0xFFFu) << 12) | 0x07000000u;
    u32 lb_w1 = lb_hi | ((dxt_div != 0u) ? LIFT_DIVU(dxt_num, dxt_div) : dxt_num);
    cfg_emit_gfx(gfx2, 0xF3000000u, lb_w1);

    cfg_emit_gfx(gfx2, 0xE7000000u, 0u);
    cfg_emit_gfx(gfx2, ((((pw >> 1) + 7u) >> 3) << 9) | 0xF5400000u, 0x00080200u);
    cfg_emit_gfx(gfx2, 0xF2000000u,
                 ((((pw - 1u) * 4u) & 0xFFFu) << 12) | (((u32)(ph - 1) * 4u) & 0xFFFu));
    u32 v2_phys = (u32)native::os_virtual_to_physical(nm::view::WidgetView(w2).vertices());
    cfg_emit_gfx(gfx2, 0x01008010u, v2_phys);
    cfg_emit_gfx(gfx2, 0x0600080Au, 0x00000A02u);
    cfg_emit_gfx(gfx2, 0x06020A0Cu, 0x00020C04u);
    cfg_emit_gfx(gfx2, 0x06040C0Eu, 0x00040E06u);
    cfg_emit_gfx(gfx2, 0xE7000000u, 0u);
    cfg_emit_gfx(gfx2, 0xDF000000u, 0u);
}

// func_8011AC94 (wrestler_state_12_whipped)
// Wrestler state 12: being Irish-whipped. Follows the whipper's animations (his file + 1):
// phases 0-3 are the run-up and release into the running state, phase 4 allows a reversal
// at the join frame (swapping roles with the whipper), phases 4-5 otherwise play the impact
// against the ropes, post or object with its sound, and phase 6 is the plain finish.
void cfg_wrestler_state_12_whipped(P<void> step) {
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    s32 phase_x4 = phase * 4;
    if ((u32)phase >= 7u) {
        return;
    }

    // Impact phase: collision while carried, the hit sound at the contact frame, and the ending.
    auto run_whip_impact_phase = [&]() {
        u32 h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(h).break_flags() & 0x18u) != 0u) {
            native::misc_push_out_of_walls_carrying_until_frame(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x40800000, 0, 0xFFFFE);
        }
        h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u16 bf = nm::view::WrestlerView(h).break_flags();
        s32 ending_flags;
        if ((bf & 0x10u) != 0u) {
            s32 sc0 = (s32)(nm::view::WrestlerView(h).state_counter() & 1u);
            ending_flags = (sc0 != 0) ? 0xA62 : 0xA61;
        } else {
            s32 hit_frame = ((nm::view::WrestlerView(h).state_counter() & 1u) != 0u) ? 0x6D : 0x1D;
            if ((s32)nm::view::WrestlerView(h).anim_frame() == hit_frame) {
                s32 slot;
                s32 sound;
                if ((bf & 4u) != 0u) {
                    slot = (s32)nm::view::WrestlerView(h).slot();
                    sound = 7;
                } else {
                    const u32 pw = static_cast<u32>(P<void>(nm::view::WrestlerView(h).pull_wall()).a);
                    s32 hs = native::brc_hit_sound_for_record(P<void>(static_cast<s32>(pw)));
                    u32 h2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    slot = (s32)nm::view::WrestlerView(h2).slot();
                    sound = (s32)(s16)hs;
                    if (pw != 0u && native::hiac_is_active()) {
                        native::hiac_on_wall_impact(pw, slot, 1.0f);
                    }
                }
                native::gce_play_wrestler_sound(slot, sound);
            }
            s32 tgf2 = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags() & 4;
            ending_flags = (tgf2 != 0) ? 0xA55 : 0xA56;
        }
        native::maf_on_animation_ending((s32)step, ending_flags);
    };

    // Dispatch on phase.
    switch (phase) {
    case 0: {
        s32 tanim = (s32)nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).anim_file();
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), tanim + 1, 2);
        u32 h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(h).break_flags() & 0x1Cu) != 0u) {
            nm::view::WrestlerView(h).phase() = 4;
        } else {
            u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            if ((nm::view::WrestlerView(tgt).grab_flags() & 0x02000000) != 0) {
                nm::view::WrestlerView(h).phase() = 6;
            } else {
                s32 next_p = nm::view::WrestlerView(h).phase() + 1;
                nm::view::WrestlerView(h).phase() = next_p;
            }
        }
        break;
    }
    case 1: {
        if ((nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags() & 0x100) == 0) {
            native::core_push_out_of_walls_carrying(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 2);
        }
        u32 h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 left = (s32)nm::view::WrestlerView(h).anim_frames_left();
        if (left <= 0) {
            s32 tb2 = (s32)(nm::view::WrestlerView(h).tie_up_bits() & 4u);
            if (tb2 != 0) {
                native::ama_start_animation((s32)h, 0x2ED1, 0);
                native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xB, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0xC);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 3;
                nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).phase() = 3;
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags() & 0x100;
                nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).run_flags() = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).run_flags();
                u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                u16 cnr = static_cast<u16>(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).corner());
                nm::view::WrestlerView(tgt).corner() = cnr;
            } else {
                s32 tanim = (s32)nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).anim_file();
                native::ama_start_animation((s32)h, tanim + 1, 0);
                u32 h2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 next_p = nm::view::WrestlerView(h2).phase() + 1;
                nm::view::WrestlerView(h2).phase() = next_p;
            }
        }
        break;
    }
    case 2: {
        s32 af = (s32)nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).anim_file();
        if (af == 0x2ED4) {
            native::core_push_out_of_walls_carrying(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x40800000, 0xFFFFE);
            native::maf_on_animation_ending((s32)step, 0x252);
        } else {
            if ((nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags() & 0x100) == 0) {
                native::core_push_out_of_walls_carrying(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 2);
            }
            u32 h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 left = (s32)nm::view::WrestlerView(h).anim_frames_left();
            if (left <= 0) {
                f32 wlen = native::caa_walk_step_length(P<void>(h), 8);
                u32 h2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::math_vector_from_angle(nm::view::WrestlerView(h2).facing(), wlen, (s32)(h2 + 0x288u));
                native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 3);
                u32 h3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(h3).phase() = 2;
                u32 h4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(h4).spirit_floor() = 0;
            }
        }
        break;
    }
    case 3: {
        if ((nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() & 0x100) == 0) {
            native::core_push_out_of_walls_carrying(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 2);
        }
        u32 h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 left = (s32)nm::view::WrestlerView(h).anim_frames_left();
        if (left <= 0) {
            s32 tanim = (s32)nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).anim_file();
            native::ama_start_animation((s32)h, tanim + 1, 0);
            u32 h2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_p = nm::view::WrestlerView(h2).phase() - 1;
            nm::view::WrestlerView(h2).phase() = next_p;
        }
        break;
    }
    case 4: {
        u32 h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 af = (s32)nm::view::WrestlerView(h).anim_frame();
        s32 jf = (s32)nm::view::WrestlerView(h).join_frame();
        bool reversed = false;
        if (af == jf) {
            s32 tb2 = (s32)(nm::view::WrestlerView(h).tie_up_bits() & 4u);
            if (tb2 != 0) {
                reversed = true;
                native::wrs_set_current_move((s32)h, 4);
                u32 h2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::wh_copy_move_to_other((s32)h2, (s32)h2);
                u32 h3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::crowd_move((s32)h3, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), (s32)h3);
                u32 h4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u16 bf = nm::view::WrestlerView(h4).break_flags();
                native::awa_set_pair_states((s32)h4, 0xB, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0xC);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 6;
                nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).phase() = 5;
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags();
                nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).break_flags() = bf;
                u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                if ((nm::view::WrestlerView(tgt).break_flags() & 0x18u) != 0u) {
                    nm::view::WrestlerView(tgt).pull_wall() = P<void>(static_cast<s32>(P<void>(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).pull_wall()).a));                    tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                }
                nm::view::WrestlerView(tgt).state_counter() = (u16)(nm::view::WrestlerView(tgt).state_counter() | 1u);
                s32 tbf4 = (s32)(nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).break_flags() & 0x10u);
                if (tbf4 != 0) {
                    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x321A, 0);
                    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0x3219, 0);
                } else {
                    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x2EE1, 3);
                    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0x2EE2, 3);
                }
            }
        }
        if (!reversed) {
            run_whip_impact_phase();
        }
        break;
    }
    case 5:
        run_whip_impact_phase();
        break;
    case 6:
        native::misc_push_out_of_walls_carrying_until_frame(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 0, 2);
        native::maf_on_animation_ending((s32)step, 0x49);
        break;
    }
}

// func_80124AA4 (costume_copy_page_enter)
// Open the costume copy page: titles for the source and destination costume slots, six
// copy options (two columns of text), an arrow per option, the execute button and the
// cursor. Options 3-6 are disabled when the destination is not a created superstar or is
// the same superstar; an empty destination forces a full copy.
void cfg_costume_copy_page_enter(P<void> editor) {
    u8 buf[0x40]{};
    // Option texts, and which of the six rows are available.
    s32 choice_texts[6];
    for (s32 i = 0; i < 6; ++i) {
        choice_texts[i] = *P<s32>(nm::addr::costume_copy_choice_texts + (u32)(i * 4));
    }

    native::brc_flip_widget_pool();
    native::hfs_glide_page_box_to(0, 0x32, 0x140, 0xA0);

    for (s32 r = 5; r >= 0; --r) {
        *P<s8>(nm::addr::costume_copy_rows + (u32)r) = 1;
    }

    s32 raw_superstar = nm::view::EditorStateView(editor).superstar();
    nm::editor_cursor_limit() = 6;
    nm::view::EditorStateView(editor).superstar() = raw_superstar & 0x7FFF;
    nm::costume_copy_no_choice() = (u8)(((u32)raw_superstar >> 15) & 1u);
    s32 held_id = nm::select_held_id() & 0x7FFF;
    nm::select_held_id() = held_id;
    s32 target_id = nm::view::EditorStateView(editor).superstar();
    if (target_id < 0xA01 || target_id == held_id) {
        for (s32 r = 2; r < 6; ++r) {
            *P<s8>(nm::addr::costume_copy_rows + (u32)r) = -1;
        }
    }

    // Initial cursor, then the source and destination captions.
    u32 page_ptr = static_cast<u32>(nm::view::EditorStateView(editor).page());
    if (nm::costume_copy_no_choice() != 0u) {
        nm::view::EditorPageView(page_ptr).cursor() = nm::editor_cursor_limit();
    } else {
        nm::view::EditorPageView(page_ptr).cursor() = 0;
    }

    native::eng_format_string_host(buf, sizeof(buf), (s32)nm::addr::fmt_swap_slot_title, static_cast<s32>(nm::select_held_costume() + 1), 0);
    native::gwm_make_text_widget_host(1, 0, 0x2D, 0x37, 9, 0xC, buf, 9, -1, -1);
    s32 held_name = native::menu_superstar_short_name(nm::select_held_id(), nm::select_held_costume());
    native::eng_format_string_host(buf, sizeof(buf), (s32)nm::addr::fmt_swap_slot_name, held_name, 0);
    native::gwm_make_text_widget_host(1, 1, 0x50, 0x37, 9, 0xC, buf, 9, 0, -1);
    s32 held_col = *P<s32>(nm::addr::select_costume_color_table + (u32)(nm::select_held_costume() * 4));
    native::gwm_menu_widget_command(1, 0, 8, held_col, 0, 1);

    if (nm::costume_copy_no_choice() != 0u) {
        native::eng_format_string_host(buf, sizeof(buf), (s32)nm::addr::fmt_pak_slot_header, nm::view::EditorStateView(editor).costume() + 1, 0);
        native::gwm_make_text_widget_host(1, 2, 0xB9, 0x37, 9, 0xC, buf, 9, -1, 0);
        native::eng_format_string_host(buf, sizeof(buf), (s32)nm::addr::fmt_pak_slot_empty, 0, 0);
        native::gwm_make_text_widget_host(1, 3, 0xF0, 0x37, 9, 0xC, buf, 9, 2, -1);
    } else {
        native::eng_format_string_host(buf, sizeof(buf), (s32)nm::addr::fmt_swap_slot_title, nm::view::EditorStateView(editor).costume() + 1, 0);
        native::gwm_make_text_widget_host(1, 2, 0xB9, 0x37, 9, 0xC, buf, 9, -1, 0);
        s32 dst_name = native::menu_superstar_short_name(nm::view::EditorStateView(editor).superstar(), nm::view::EditorStateView(editor).costume());
        native::eng_format_string_host(buf, sizeof(buf), (s32)nm::addr::fmt_swap_slot_name, dst_name, 0);
        native::gwm_make_text_widget_host(1, 3, 0xDC, 0x37, 9, 0xC, buf, 9, 2, -1);
        s32 dst_col = *P<s32>(nm::addr::select_costume_color_table + (u32)(nm::view::EditorStateView(editor).costume() * 4));
        native::gwm_menu_widget_command(1, 2, 8, dst_col, 0, 1);
    }

    native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 3);

    // Option widgets, the execute button and the per-row arrows.
    for (s32 i = 0; i < 0xC; ++i) {
        s32 row = i / 2;
        s32 col = i % 2;
        s32 wx = col * 0x8C + 0x5A;
        s32 wy = row * 0x14 + 0x4B;
        s32 wid = 4 + i;
        s32 parent = (i == 0) ? -1 : 4;
        native::gla_make_text_and_picture_widget(1, wid, wx, wy, 0xA, 0xA, static_cast<s32>(choice_texts[row]), 5, 0, 0, 0x64, 0xC, 0x4A10, 0x4A0F, -1, parent);
        if (*P<s8>(nm::addr::costume_copy_rows + (u32)row) == -1) {
            native::gwm_menu_widget_command(1, wid, 8, -0x505051, 0, 0);
        }
    }

    native::gla_make_text_and_picture_widget(1, 0x16, 0x5A, 0xC3, 0xA, 0xC, (s32)nm::addr::pak_swap_button_label, 5, 0, 0, 0x40, 0x10, 0x4A24, 0x4A23, -1, -1);

    for (s32 j = 0; j < 6; ++j) {
        s32 wid = 0x10 + j;
        s32 wy = 0x4B + j * 0x14;
        native::gla_make_picture_widget(1, wid, 0xA0, wy, 0x10, 0x10, 0x49B1, 0x49B0, -1, -1, 0x1000);
        native::gwm_menu_widget_command(1, wid, 0x28, 5, 0, 0);
        if (*P<s8>(nm::addr::costume_copy_rows + (u32)j) == 1) {
            native::gwm_menu_widget_command(1, wid, 0x10, 0xA, 0, 0);
        } else {
            native::gwm_menu_widget_command(1, wid, 7, 0xFF, 0, 0);
        }
    }

    // Fade the rows in and create the cursor frame.
    native::gwm_menu_widget_command(1, 4, 0x10, 0xA, 0, 3);
    native::gwm_menu_widget_command(1, 0x16, 0x10, 0xA, 0, 0);
    if (nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() != nm::editor_cursor_limit()) {
        native::gwm_menu_widget_command(1, 0x16, 8, -0x505051, 0, 0);
    }

    f32 cy = (f32)nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() * 20.0f + 75.0f;
    native::gla_make_picture_widget(0, 0xA, 0x5A, LIFT_TRUNC_W_S(cy), 0x80, 0x20, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);
}

// func_80131848 (build_controller_pak_menu)
// Build the data transfer page once the previous page's widgets are gone. In edit kind 7
// it is the Controller Pak page: two columns of eighteen created-superstar slots (ids from
// 0xA01 and from 0xB01), the action buttons and icons, the currently chosen superstar if one
// was just loaded, and a clean-up of story references to emptied slots. Otherwise it is the
// handheld-link page: money and item counts on both sides, the transfer options and the two
// preview actors.
void cfg_build_controller_pak_menu(P<void> arg0) {
    // Wait for old widgets, then the frame and backdrop gliding in.
    s32 gone = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (gone == 0) {
        return;
    }

    native::htm_build_page_frame_widgets(0);
    native::cfg_make_backdrop_widget(0, 0, 0x4995, 0x4994);
    native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0x64, 0);
    native::gwm_menu_widget_command(0, 0, 0, 0, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x8000, -0x64, 0);

    if (nm::view::EditorStateView(arg0).edit_kind() == 7) {
        // Controller Pak page: title and the two slot columns.
        native::gwm_make_text_widget(1, 0, 0x64, 0x32, 0x10, 0x10, (s32)nm::addr::pak_menu_title_label, 5, -1, -1);
        native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 0);

        auto build_pak_column = [&](s32 hdr_wid, s32 hdr_x, u32 hdr_text, s32 hdr_pic, s32 hdr_pal,
                                    s32 base_wid, s32 base_id, s32 base_x) {
            s32 hdr_y = (nm::pak_menu_superstar_loaded() != 0u) ? 0x69 : 0x46;
            native::gla_make_text_and_picture_widget(1, hdr_wid, hdr_x, hdr_y, 0xC, 0xE, (s32)hdr_text, 5, 0, 0, 0x80, 0x10, static_cast<u16>(hdr_pic), static_cast<u16>(hdr_pal), -1, -1);
            native::gwm_menu_widget_command(1, hdr_wid, 0x10, 0xA, 0, 0);
            for (s32 i = 0; i < 0x12; ++i) {
                s32 id = base_id + i;
                s32 sname = native::menu_superstar_short_name(id, 0);
                s32 name = native::menu_superstar_name(id, 0);
                s32 wx = ((i / 9) << 6) + base_x;
                s32 wy = (i % 9) * 0xC + ((nm::pak_menu_superstar_loaded() != 0u) ? 0x77 : 0x54);
                s32 wid = base_wid + i;
                if (native::str_length(name) != 0) {
                    native::gla_make_text_and_picture_widget(1, wid, wx, wy, 0xA, 0xA, sname, 0x45, 0, 0, 0x40, 0xC, 0x4A1A, 0x4A19, -1, -1);
                } else {
                    native::gla_make_text_and_picture_widget(1, wid, wx, wy, 0xA, 0xA, (s32)nm::addr::rom_label_no_data, 5, 0, 0, 0x40, 0xC, 0x4A1C, 0x4A1B, -1, -1);
                }
                native::gwm_menu_widget_command(1, wid, 8, -0x808081, 0, 0);
                native::gwm_menu_widget_command(1, wid, 0x10, 0xA, 0, 0);
            }
        };

        build_pak_column(1, 0x5A, nm::addr::pak_col_a_label, 0x4A16, 0x4A15, 3, 0xA01, 0x3A);
        build_pak_column(2, 0xE6, nm::addr::pak_col_b_label, 0x4A18, 0x4A17, 0x15, 0xB01, 0xC6);

        // Action buttons, focus on the first, and the status icons.
        native::gla_make_text_and_picture_widget(1, 0x27, 0x34, 0xCD, 0xC, 0xE, (s32)nm::addr::pak_action_label_0, 5, 0, 0, 0x30, 0x10, 0x4A26, 0x4A25, -1, -1);
        native::gla_make_text_and_picture_widget(1, 0x28, 0x6A, 0xCD, 0xC, 0xE, (s32)nm::addr::pak_action_label_1, 5, 0, 0, 0x30, 0x10, 0x4A26, 0x4A25, -1, 0x27);
        native::gla_make_text_and_picture_widget(1, 0x29, 0xA0, 0xCD, 0xC, 0xE, (s32)nm::addr::pak_action_label_2, 5, 0, 0, 0x30, 0x10, 0x4A26, 0x4A25, -1, 0x27);
        native::gla_make_text_and_picture_widget(1, 0x2A, 0xD6, 0xCD, 0xC, 0xE, (s32)nm::addr::pak_action_label_3, 5, 0, 0, 0x30, 0x10, 0x4A28, 0x4A27, -1, 0x27);
        native::gla_make_text_and_picture_widget(1, 0x2B, 0x10C, 0xCD, 0xC, 0xE, (s32)nm::addr::pak_action_label_4, 5, 0, 0, 0x30, 0x10, 0x4A24, 0x4A23, -1, 0x27);

        if (nm::pak_menu_superstar_loaded() != 0u) {
            native::gwm_menu_widget_command(1, 0x27, 2, 0xC8, 0x34, 0);
            native::gwm_menu_widget_command(1, 0x27, 0x10, 0xA, 0, 0);
        } else {
            native::gwm_menu_widget_command(1, 0x27, 0x10, 0xA, 0, 3);
        }

        nm::pak_menu_focus_row() = 0;
        native::gwm_menu_widget_command(1, 0x27, 8, -0x808081, 0, 3);
        native::gwm_menu_widget_command(1, (s32)nm::pak_menu_focus_row() + 0x27, 8, -1, 0, 0);

        native::gla_make_picture_widget(1, 0x2C, 0x113, 0x20, 0x40, 0x10, 0x49A9, 0x49A8, -1, -1, 0);
        native::gla_make_picture_widget(1, 0x2D, 0x113, 0x2D, 0x40, 0x10, 0x49AB, 0x49AA, -1, 0x2C, 0);
        native::gla_make_picture_widget(1, 0x2E, 0x113, 0x3A, 0x40, 0x10, 0x49AD, 0x49AC, -1, 0x2C, 0);
        native::gwm_menu_widget_command(1, 0x2C, 8, -0x808081, 0, 3);
        native::gwm_menu_widget_command(1, 0x2C, 0x10, 0xA, 0, 3);

        // Re-select and name the superstar that was just loaded, if any.
        if (nm::pak_menu_superstar_loaded() != 0u) {
            s32 chosen = nm::pak_menu_chosen_id();
            s32 idx = (chosen < 0xB01) ? (chosen - 0xA01) : (chosen - 0xAEF);
            nm::view::EditorPageView(nm::view::EditorStateView(arg0).page()).cursor() = idx;
            native::gwm_menu_widget_command(1, nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor() + 3, 8, -1, 0, 0);
            s32 sname = native::menu_superstar_short_name(nm::pak_menu_chosen_id(), 0);
            native::otf_select_page_name_of_superstar(nm::pak_menu_chosen_id());
            native::gwm_make_outline_widget(1, 0x2F, 0xA0, 0x4E, 0xE6, 0xE, 1, 0xFFFFFF, -1, -1);
            native::gwm_menu_widget_command(1, 0x2F, 0x10, 0xA, 0, 0);
            native::gwm_make_text_widget(1, 0x31, 0x32, 0x48, 0xC, 0xC, sname, 9, -1, -1);
            native::gwm_menu_widget_command(1, 0x31, 0x10, 0xA, 0, 0);
            native::gcf_superstar_in_saved_story(nm::pak_menu_chosen_id());
            nm::ref<s8>(nm::addr::pak_menu_has_choice) = 1;
        } else {
            nm::ref<s8>(nm::addr::pak_menu_has_choice) = 0;
        }

        // Story/preset data and removal of references to empty created slots.
        native::save_load_story_in_progress();
        nm::pak_menu_story_group_count() = cfg_load_presets_from_save_byte1();

        s32 removed_ids[0x12]{};
        s32 removed = 0;
        for (s32 k = 0; k < 0x12; ++k) {
            s32 id = 0xA01 + k;
            s32 name = native::menu_superstar_name(id, 0);
            if (name != 0 && native::str_length(name) == 0) {
                removed_ids[removed] = id;
                removed += 1;
            }
        }
        cfg_clear_removed_ally_refs_host(removed_ids, removed);
        nm::page_input_delay() = 0xA;
        nm::pak_menu_superstar_loaded() = 0u;
    } else {
        u8 fmt_buf[0x40]{};
        // Link page: read the money and count held on the other side.
        u32 gb_buf = (u32)native::save_gb_buffer();
        nm::gb_page_save_pointer() = (s32)gb_buf;
        nm::gb_amount_target() = 0;
        for (s32 b = 0; b < 4; ++b) {
            nm::gb_amount_target() = nm::gb_amount_target() | ((s32)*P<u8>(gb_buf + 0x30u + (u32)b) << (b * 8));
        }
        nm::ref<u8>(nm::addr::gb_transfer_count) = *P<u8>((u32)nm::gb_page_save_pointer() + 0x20u);

        // Left panel (other side): box, pictures, money, count and arrows.
        native::gwm_make_text_widget(1, 0, 0x50, 0x32, 0x10, 0x10, (s32)nm::addr::pak_transfer_title_label, 5, -1, -1);
        native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 0);
        native::gwm_make_shaded_box_widget(1, 1, 0x4A, 0x6E, 0x60, 0x60, (s32)nm::addr::pak_menu_box_shades, -1, -1);
        native::gwm_menu_widget_command(1, 1, 0, 0, -0x3E8, 0);
        native::gwm_make_text_widget(1, 4, 0x4A, 0x46, 0xD, 0x10, (s32)nm::addr::pak_transfer_left_label, 5, -1, -1);
        native::gwm_menu_widget_command(1, 4, 0x10, 0xA, 0, 0);
        native::gla_make_picture_widget(1, 5, 0x4A, 0x76, 0x50, 0x50, 0x49A7, 0x49A6, 1, -1, 0);
        native::gla_make_picture_widget(1, 6, 0x4A, 0x76, 0x50, 0x50, 0x49AF, 0x49AE, 1, -1, 0);
        native::gwm_menu_widget_command(1, 5, 0, 5, 0, 0);
        native::gwm_menu_widget_command(1, 6, 0, 5, 0, 0);
        native::gwm_menu_widget_command(1, 5, 0x27, 0, 0, 0);
        native::gwm_menu_widget_command(1, 6, 0x27, 1, 0, 0);
        native::gwm_make_outline_widget(1, 2, 0x4A, 0x6E, 0x60, 0x60, 1, 0xFFFFFF, -1, -1);
        native::gwm_make_outline_widget(1, 3, 0x4A, 0xBE, 0x60, 0x30, 1, 0xFFFFFF, 2, -1);
        native::gwm_menu_widget_command(1, 2, 0x10, 0xA, 0, 1);
        native::gwm_menu_widget_command(1, 2, 0xA, -0x64, 0, 1);

        native::rom_format_money_host(nm::gb_amount_target(), fmt_buf);
        native::gla_make_text_and_picture_widget_host(1, 7, 0x5E, 0xB2, 0xC, 0xA, fmt_buf, 5, -0x14, 0, 0x60, 0xE, 0x4A10, 0x4A0F, -1, -1);
        native::gwm_menu_widget_command(1, 7, 0xA, -0xC8, 0, 0);
        native::gla_make_picture_widget(1, 8, 0x2C, 0xB2, 0x18, 0x10, 0x4AA8, 0x4AA7, -1, -1, 0);
        native::gwm_menu_widget_command(1, 8, 0xA, -0x12C, 0, 0);
        native::gwm_menu_widget_command(1, 7, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(1, 8, 0x10, 0xA, 0, 0);
        native::gla_make_picture_widget(1, 9, 0x40, 0xC5, 0x18, 0x18, 0x49D0, 0x49CF, -1, -1, 0);
        native::eng_format_string_host(fmt_buf, sizeof(fmt_buf), (s32)nm::addr::rom_fmt_count, (s32)nm::gb_transfer_count(), 0);
        native::gwm_make_text_widget_host(1, 0xA, 0x5A, 0xC5, 0xC, 0x10, fmt_buf, 5, -1, 9);
        native::gwm_menu_widget_command(1, 9, 0x10, 0xA, 0, 3);
        native::gla_make_picture_widget(1, 0x1C, 0x22, 0xB2, 0x10, 0x10, 0x49EC, 0x49EB, -1, -1, 0);
        native::gla_make_picture_widget(1, 0x1D, 0x72, 0xB2, 0x10, 0x10, 0x49EE, 0x49ED, -1, -1, 0);

        // Right panel (this game): box, pictures, money and discount count.
        native::gwm_make_shaded_box_widget(1, 0xD, 0xF6, 0x6E, 0x60, 0x60, (s32)nm::addr::pak_menu_box_shades, -1, -1);
        native::gwm_menu_widget_command(1, 0xD, 0, 0, -0x3E8, 0);
        native::gwm_make_text_widget(1, 0x10, 0xF6, 0x46, 0x10, 0x10, (s32)nm::addr::pak_transfer_right_label, 5, -1, -1);
        native::gwm_menu_widget_command(1, 0x10, 0x10, 0xA, 0, 0);
        native::gla_make_picture_widget(1, 0x11, 0xEE, 0x76, 0x50, 0x50, 0x49A3, 0x49A2, -1, -1, 0);
        native::gla_make_picture_widget(1, 0x12, 0xFE, 0x76, 0x50, 0x50, 0x49A5, 0x49A4, -1, -1, 0);
        native::gwm_menu_widget_command(1, 0x11, 0, 5, 0, 0);
        native::gwm_menu_widget_command(1, 0x12, 0, 5, 0, 0);
        native::gwm_menu_widget_command(1, 0x11, 0x27, 0, 0, 0);
        native::gwm_menu_widget_command(1, 0x12, 0x27, 1, 0, 0);
        native::gwm_make_outline_widget(1, 0xE, 0xF6, 0x6E, 0x60, 0x60, 1, 0xFFFFFF, -1, -1);
        native::gwm_make_outline_widget(1, 0xF, 0xF6, 0xBE, 0x60, 0x30, 1, 0xFFFFFF, 0xE, -1);
        native::gwm_menu_widget_command(1, 0xE, 0x10, 0xA, 0, 1);
        native::gwm_menu_widget_command(1, 0xE, 0xA, -0x64, 0, 1);

        native::rom_format_money_host(nm::view::EditorStateView(arg0).money(), fmt_buf);
        native::gla_make_text_and_picture_widget_host(1, 0x13, 0x10A, 0xB2, 0xC, 0xA, fmt_buf, 5, -0x14, 0, 0x60, 0xE, 0x4A10, 0x4A0F, -1, -1);
        native::gwm_menu_widget_command(1, 0x13, 0xA, -0xC8, 0, 0);
        native::gla_make_picture_widget(1, 0x14, 0xD8, 0xB2, 0x18, 0x10, 0x4AA8, 0x4AA7, -1, -1, 0);
        native::gwm_menu_widget_command(1, 0x14, 0xA, -0x12C, 0, 0);
        native::gwm_menu_widget_command(1, 0x13, 0x10, 0xA, 0, 3);
        native::gwm_menu_widget_command(1, 0x14, 0x10, 0xA, 0, 3);
        native::gla_make_picture_widget(1, 0x15, 0xEC, 0xC5, 0x18, 0x18, 0x49D0, 0x49CF, -1, -1, 0);
        native::eng_format_string_host(fmt_buf, sizeof(fmt_buf), (s32)nm::addr::rom_fmt_count, (s32)nm::view::EditorStateView(arg0).mall_discount(), 0);
        native::gwm_make_text_widget_host(1, 0x16, 0x106, 0xC5, 0xC, 0x10, fmt_buf, 5, -1, 0x15);
        native::gwm_menu_widget_command(1, 0x15, 0x10, 0xA, 0, 3);

        // Transfer options with the first highlighted.
        native::gla_make_text_and_picture_widget(1, 0x19, 0xA0, 0x5A, 0xC, 0xE, (s32)nm::addr::pak_transfer_opt_0, 5, 0, 0, 0x40, 0x10, 0x4A28, 0x4A27, -1, -1);
        native::gla_make_text_and_picture_widget(1, 0x1A, 0xA0, 0x72, 9, 0xE, (s32)nm::addr::pak_transfer_opt_1, 5, 0, 0, 0x40, 0x10, 0x4A26, 0x4A25, -1, 0x19);
        native::gla_make_text_and_picture_widget(1, 0x1B, 0xA0, 0x8A, 0xB, 0xE, (s32)nm::addr::pak_transfer_opt_2, 5, 0, 0, 0x40, 0x10, 0x4A26, 0x4A25, -1, 0x19);
        native::gwm_menu_widget_command(1, 0x19, 0x10, 0xA, 0, 3);
        native::gla_make_picture_widget(1, 0x1E, 0xA0, 0xBE, 0x20, 0x20, 0x49B1, 0x49B0, -1, -1, 0);
        native::gwm_menu_widget_command(1, 0x1E, 0x28, 0, 0, 0);
        native::gwm_menu_widget_command(1, 0x1E, 0x10, 0xA, 0, 0);

        nm::view::EditorPageView(nm::view::EditorStateView(arg0).page()).cursor() = 0;
        native::gwm_menu_widget_command(1, 0x19, 8, -0x808081, 0, 3);
        native::gwm_menu_widget_command(1, nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor() + 0x19, 8, -1, 0, 0);

        // Place both preview actors, hidden until data is shown.
        u32 pa = nm::view::EditorStateView(arg0).actors();
        nm::view::SceneActorView(pa).x() = -200.0f;
        nm::view::SceneActorView(pa).y() = 120.0f;
        nm::view::SceneActorView(pa).z() = -350.0f;
        nm::view::SceneActorView(pa).facing() = 0x71C;
        nm::view::EditorStateView(arg0).actor_draw_flags() = 0x80;
        *P<s32>(nm::view::EditorStateView(arg0).next_screen_words()) = -0xF;

        u32 pa1 = nm::view::EditorStateView(arg0).actors() + 0x318u;
        nm::view::SceneActorView(pa1).x() = 200.0f;
        nm::view::SceneActorView(pa1).y() = 120.0f;
        nm::view::SceneActorView(pa1).z() = -350.0f;
        nm::view::SceneActorView(pa1).facing() = 0x8E3;
        nm::gb_transfer_count_step() = 0;
        nm::view::EditorStateView(arg0).actor_flags_4c8() = 0x80;
        *P<s32>(nm::view::EditorStateView(arg0).next_screen_words() + 4u) = -0xF;

        nm::page_input_delay() = 0xA;
        nm::view::SceneActorView(nm::view::EditorStateView(arg0).actors())[1].mode_value_268() = 0xC00;
    }

    nm::pak_page_step() = 0;
}

// func_8010ECC4 (fighting_style_page_run)
// Run the fighting style page. A pending question takes priority; START asks to reset.
// Left/right change the highlighted row's choice (unless view-only), up/down move through
// the thirteen rows, which are split over two sub-pages switched automatically or with the
// C buttons, L / R go to the neighbouring tabs, A on the last row opens the weapon page, and
// B leaves (edit kind 7) or asks whether to quit.
void cfg_fighting_style_page_run(s32 editor) {
    u8 row_lines[13];
    s32 first_widget[13];
    u8 choice_counts[13];
    for (u32 i = 0; i < 13u; ++i) {
        row_lines[i] = *P<u8>(nm::addr::fighting_style_row_lines + i);
        first_widget[i] = *P<s32>(nm::addr::fighting_style_row_first_choice_widgets + i * 4u);
        choice_counts[i] = *P<u8>(nm::addr::fighting_style_row_choice_counts + i);
    }

    s32 question_mode = (s32)nm::reset_choice();
    s32 question_ret = native::gla_run_editor_question(question_mode, editor);
    s32 question_active = question_ret & 0xFF;
    if (question_active != 0) {
        return;
    }

    u16 pressed = nm::view::EditorStateView(editor).pressed();
    nm::reset_choice() = 0u;
    if ((pressed & 0x1000u) != 0u) {
        if (nm::view::EditorStateView(editor).edit_kind() != 7) {
            native::menu_play_sound_panned(0x402, 0x80);
            nm::reset_choice() = 1u;
            return;
        }
    }

    s32 streak_dir = 0;

    // Left/right: change the current row's value and move its highlight.
    if (nm::editor_view_only() == 0u) {
        s32 cur = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        if (cur != 0xC) {
            if ((nm::view::EditorStateView(editor).repeating() & 0x200u) != 0u) {
                s32 val = (s32)static_cast<s16>(nm::view::EditorStateView(editor).move_slot_at(cur));
                if (val > 0) {
                    nm::view::EditorStateView(editor).move_slot_at(cur) = (s16)(val - 1);
                    native::menu_play_sound_panned(0x405, 0x80);
                }
                s32 cur2 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
                native::gwm_menu_widget_command(1, cur2, 8, -0x808081, 0, 2);
                s32 cur3 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
                s32 val3 = (s32)static_cast<s16>(nm::view::EditorStateView(editor).move_slot_at(cur3));
                s32 base_w = first_widget[cur3];
                native::gwm_menu_widget_command(1, base_w + val3, 8, -1, 0, 0);
            }
            if ((nm::view::EditorStateView(editor).repeating() & 0x100u) != 0u) {
                s32 cur4 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
                s32 val = (s32)static_cast<s16>(nm::view::EditorStateView(editor).move_slot_at(cur4));
                s32 max_val = (s32)choice_counts[cur4] - 1;
                if (val < max_val) {
                    nm::view::EditorStateView(editor).move_slot_at(cur4) = (s16)(val + 1);
                    native::menu_play_sound_panned(0x405, 0x80);
                }
                s32 cur5 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
                native::gwm_menu_widget_command(1, cur5, 8, -0x808081, 0, 2);
                s32 cur6 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
                s32 val6 = (s32)static_cast<s16>(nm::view::EditorStateView(editor).move_slot_at(cur6));
                s32 base_w = first_widget[cur6];
                native::gwm_menu_widget_command(1, base_w + val6, 8, -1, 0, 0);
            }
        }
    }

    // Up/down and sub-page switching.
    s32 prev_cursor = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
    s32 prev_tab = (s32)nm::style_row_cursor();

    if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0u && prev_cursor > 0) {
        nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = prev_cursor - 1;
        streak_dir = 0;
        if (nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() == 5) {
            nm::style_row_cursor() = 0u;
        }
    }
    if ((nm::view::EditorStateView(editor).repeating() & 0x400u) != 0u) {
        s32 cur9 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        if (cur9 < 0xC) {
            nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = cur9 + 1;
            streak_dir = 2;
            if (nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() == 6) {
                nm::style_row_cursor() = 1u;
            }
        }
    }
    if ((nm::view::EditorStateView(editor).repeating() & 8u) != 0u && nm::style_row_cursor() != 0u) {
        nm::style_row_cursor() = 0u;
        nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = 0;
    }
    if ((nm::view::EditorStateView(editor).repeating() & 4u) != 0u && nm::style_row_cursor() == 0u) {
        nm::style_row_cursor() = 1u;
        nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = 6;
    }

    // Cursor moved: glide to the row (rows have one or two lines) with streaks.
    s32 cur_cursor = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
    if (prev_cursor != cur_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        f32 glide_x = 60.0f;
        f32 glide_y = 100.0f;

        s32 row_idx = (nm::style_row_cursor() == 0u) ? 0 : 6;
        while (row_idx < nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor()) {
            u32 lines = (u32)row_lines[row_idx];
            glide_y = glide_y + (f32)(s32)(lines * 0xCu);
            row_idx += 1;
        }
        if (row_lines[row_idx] == 2u) {
            glide_y = glide_y + 6.0f;
        }

        native::gwm_widget_glide_to(0, 0xA, 2, glide_x, glide_y, 0);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x), LIFT_TRUNC_W_S(glide_y) - 5, 0, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x), LIFT_TRUNC_W_S(glide_y) + 5, 0, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x) - 0x28, LIFT_TRUNC_W_S(glide_y), 1, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x) + 0x28, LIFT_TRUNC_W_S(glide_y), 1, streak_dir);
    }

    // Sub-page changed: rebuild the visible rows.
    s32 cur_tab = (s32)nm::style_row_cursor();
    if (prev_tab != cur_tab) {
        native::menu_play_sound_panned(0x407, 0x80);
        native::htm_build_fighting_style_rows(editor, (s32)nm::style_row_cursor(), 0);
    }

    // Shoulder buttons switch tabs.
    u16 rep = nm::view::EditorStateView(editor).repeating();
    s32 rep_r = (s32)(rep & 0x10u);
    if (rep_r != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        s32 next_page = editor + 0xC0;
        nm::view::EditorStateView(editor).page() = next_page;
        return;
    }

    s32 rep_l = (s32)(rep & 0x20u);
    if (rep_l != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        s32 next_page = editor + 0x98;
        nm::view::EditorStateView(editor).page() = next_page;
        return;
    }

    // A on the weapon row opens its page; B backs out or raises the quit question.
    u16 pr_a = nm::view::EditorStateView(editor).pressed();
    bool handled_a = false;
    if ((pr_a & 0x8000u) != 0u) {
        u32 vo = (u32)nm::editor_view_only();
        if (vo == 0u) {
            handled_a = true;
            if (nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() == 0xC) {
                native::menu_play_sound_panned(0x402, 0x80);
                native::qcs_fade_out_editor_side_widgets();
                s32 weapon_page = editor + 0x110;
                nm::view::EditorStateView(editor).page() = weapon_page;
                if (weapon_page != 0) {
                    s32 page_num = nm::view::EditorStateView(editor).page_number();
                    nm::view::EditorPageView(static_cast<u32>(weapon_page)).back_page() = page_num;
                }
            }
        }
    }

    if (!handled_a) {
        s32 pr_b = (s32)(nm::view::EditorStateView(editor).pressed() & 0x4000u);
        if (pr_b != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            if (nm::view::EditorStateView(editor).edit_kind() == 7) {
                for (s32 i = 0; i < 6; ++i) {
                    native::gwm_menu_widget_command(0, i + 0x17, 0xF, 5, 0, 0);
                    native::gwm_menu_widget_command(0, i + 0x1D, 0xF, 5, 0, 0);
                }
                native::gwm_menu_widget_command(0, 0x23, 0xF, 5, 0, 3);
                native::gwm_menu_widget_command(0, 0x2D, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x2E, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x2B, 0x12, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x33, 0x12, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x4A, 0x12, 5, 0, 0);
                u32 pg = static_cast<u32>(nm::view::EditorStateView(editor).page());
                nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
                s32 back_page = nm::view::EditorPageView(pg).back_page();
                nm::view::EditorStateView(editor).page() = back_page;
            } else {
                nm::reset_choice() = 3u;
            }
        }
    }
}

// func_8010E208 (fighting_style_page_enter)
// Open the fighting style page: thirteen labelled rows, each with up to six choice widgets
// (the last row shows the chosen weapon name from the unlocked list), the choice marker,
// the rows of the sub-page containing the cursor, the cursor frame and the tab colours.
void cfg_fighting_style_page_enter(P<void> editor) {
    s32 label_texts[13]{};
    s32 choice_texts[78]{};
    u8 row_lines[13]{};
    s32 choice_widths[13]{};

    // Local copies of the label, choice text, line count and width tables.
    for (s32 i = 0; i < 13; ++i) {
        label_texts[i] = *P<s32>(nm::addr::fighting_style_row_label_texts + (u32)(i * 4));
        row_lines[i] = *P<u8>(nm::addr::fighting_style_row_lines + (u32)i);
        choice_widths[i] = *P<s32>(nm::addr::fighting_style_row_choice_widths + (u32)(i * 4));
    }
    for (s32 i = 0; i < 78; ++i) {
        choice_texts[i] = *P<s32>(nm::addr::fighting_style_choice_texts + (u32)(i * 4));
    }

    // Page box and shared widgets.
    native::brc_flip_widget_pool();
    if (native::gwm_menu_widget_command(0, 0x2F, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x2F, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x4C, 0xF, 5, 0, 0);
    }
    native::hfs_glide_page_box_to(0, 0x50, 0x140, 0x7F);

    if (native::gwm_menu_widget_command(0, 0x36, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x36, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x35, 0xF, 5, 0, 0);
    }

    if (native::gwm_menu_widget_command(0, 0x17, 0x16, 0, 0, 0) == 0) {
        for (s32 i = 0; i < 6; ++i) {
            native::gwm_menu_widget_command(0, i + 0x17, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, i + 0x1D, 0x10, 0xA, 0, 0);
        }
        native::gwm_menu_widget_command(0, 0x23, 0x10, 0xA, 0, 3);
        native::gwm_menu_widget_command(0, 0x2D, 2, 0x1E, 0x35, 0);
        native::gwm_menu_widget_command(0, 0x2D, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x2E, 2, 0x122, 0x41, 0);
        native::gwm_menu_widget_command(0, 0x2E, 0x10, 0xA, 0, 0);
    }

    if (nm::view::EditorStateView(editor).edit_kind() != 7) {
        if (native::gwm_menu_widget_command(0, 0x2B, 0x16, 0, 0, 0) == 0) {
            native::gwm_menu_widget_command(0, 0x2B, 2, 0xFA, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x2B, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, 0x33, 2, 0x116, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x33, 0x10, 0xA, 0, 0);
        }
    }

    // Row labels and their choice widgets; row 12 is the weapon row.
    s32 next_wid = 0xD;
    u32 unlocked_buf = (editor + 0x4E0).a;

    for (s32 j = 0; j < 0xD; ++j) {
        s32 label_pic;
        s32 label_pal;
        if (j == 0xC) {
            label_pic = 0x4A14;
            label_pal = 0x4A13;
        } else if ((j & 1) != 0) {
            label_pic = 0x4A10;
            label_pal = 0x4A0F;
        } else {
            label_pic = 0x4A12;
            label_pal = 0x4A11;
        }
        s32 label_text = label_texts[j];
        native::gla_make_text_and_picture_widget(1, j, 0, 0, 8, 0xC, label_text, 5, 0, 1, 0x4A, 4, label_pic, label_pal, -1, -1);

        if (j != 0xC) {
            s32 choice_pic = ((j & 1) != 0) ? 0x4A10 : 0x4A12;
            s32 choice_pal = ((j & 1) != 0) ? 0x4A0F : 0x4A11;
            s32 choice_w = choice_widths[j];
            for (s32 k = 0; k < 6; ++k) {
                s32 ctext = choice_texts[j * 6 + k];
                if (native::str_length(ctext) == 0) {
                    break;
                }
                native::gla_make_text_and_picture_widget(1, next_wid, 0, 0, 9, 0xB, ctext, 5, 0, 0, choice_w, 0xB, choice_pic, choice_pal, j, -1);
                next_wid += 1;
            }
        } else {
            s32 unlocked_count = native::maf_list_unlocked_items(5, 0, (s32)unlocked_buf);
            nm::view::EditorStateView(editor).unlocked_count() = unlocked_count;
            s32 weapon = (s32)nm::view::EditorStateView(editor).weapon_entry();
            s32 weapon_name_ptr = (s32)nm::addr::rom_label_error;
            bool found_weapon = false;
            for (s32 wi = 0; wi < 0x15; ++wi) {
                if (weapon == (s32)*P<u8>(nm::addr::weapon_list_ids + (u32)wi)) {
                    weapon_name_ptr = *P<s32>(nm::addr::weapon_name_pointers + (u32)(wi * 4));
                    found_weapon = true;
                    break;
                }
            }
            if (!found_weapon) {
                nm::weapon_preview_delay() = 1;
            }
            u8 weapon_fmt[0x40]{};
            native::eng_format_string_host(weapon_fmt, sizeof(weapon_fmt), (s32)nm::addr::rom_fmt_string, weapon_name_ptr, 0);
            s32 choice_w = choice_widths[12];
            native::gla_make_text_and_picture_widget_host(1, next_wid, 0, 0, 9, 0xB, weapon_fmt, 5, 0, 0, choice_w, 0xB, 0x4A14, 0x4A13, j, -1);
        }
    }

    // Choice marker, visible sub-page and the cursor position (rows are one or two lines tall).
    native::gla_make_picture_widget(1, 0x39, 0, 0, 0x32, 0xA, 0x49B3, 0x49B2, -1, -1, 0);
    native::gwm_menu_widget_command(1, 0x39, 0x28, 0, 0, 0);

    s32 tab = (nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() >= 6) ? 1 : 0;
    nm::style_row_cursor() = (u8)tab;
    native::htm_build_fighting_style_rows((s32)editor, tab, 1);

    f32 cx = 60.0f;
    f32 cy = 100.0f;
    s32 row_idx = (nm::style_row_cursor() == 0u) ? 0 : 6;
    while (row_idx < nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor()) {
        u32 lines = (u32)row_lines[row_idx];
        cy += (f32)(s32)(lines * 0xCu);
        row_idx += 1;
    }
    if (row_lines[row_idx] == 2u) {
        cy += 6.0f;
    }

    native::gla_make_picture_widget(0, 0xA, LIFT_TRUNC_W_S(cx), LIFT_TRUNC_W_S(cy), 0x5A, 0x14, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    // Tab colours with the fourth tab active, then page state and view-only handling.
    for (s32 t = 0; t < 6; ++t) {
        if (t == 3) {
            native::gwm_menu_widget_command(0, 0x1A, 8, -0xBFBFC0, 0, 0);
            native::gwm_menu_widget_command(0, 0x20, 8, -0x5F5F60, 0, 0);
        } else {
            native::gwm_menu_widget_command(0, t + 0x17, 8, -0x5F5F60, 0, 0);
            native::gwm_menu_widget_command(0, t + 0x1D, 8, -0xBFBFC0, 0, 0);
        }
    }

    native::gwm_menu_widget_command(0, 0x23, 0x19, 0, 0, 3);
    native::gwm_menu_widget_command(0, 0x26, 0x19, 1, 0, 0);
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    nm::page_input_delay() = 0xA;
    s32 view_only = ((u32)nm::view::EditorStateView(editor).edit_mode() < 2u) ? 1 : 0;
    nm::editor_view_only() = (s8)view_only;
    native::gwm_menu_widget_command(0, 0x4A, static_cast<s32>((view_only != 0) ? 0x13 : 0x12), static_cast<s32>((view_only != 0) ? 0xA : 5), 0, 0);
}

// func_800EFCC4 (draw_choice_lines)
// Draw a multi-line choice prompt, one line of text per 24 pixels. Normally every line is
// drawn (a negative `choice` draws only line ~choice) with a cursor mark beside the chosen
// line; when bits 0xF0 of `choice` are set, only the chosen line is drawn, stretched and
// faded by that amount. `centre` centres the block on x.
void cfg_draw_choice_lines(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 choice, s32 centre) {
    s32 left = x;
    s32 widest = 0;

    u32 dl = *P<u32>(display_list.a);
    s32 lines = native::chs_count_text_lines(text);
    s32 line_texts[16]{};
    u32 line_pics[16]{};
    line_texts[0] = text;

    // Build the text picture for each line and find the widest.
    bool all_loaded = true;
    for (s32 i = 0; i < lines; ++i) {
        if (i != 0) {
            s32 prev_text = line_texts[i - 1];
            line_texts[i] = nm_arg<s32>(native::chs_skip_text_line(prev_text));
        }
        u32 pic = (u32)native::tfs_menu_text_picture(line_texts[i], 0x8031);
        line_pics[i] = pic;
        if (pic == 0u) {
            all_loaded = false;
            break;
        }
        s32 width = nm::view::TextTextureView(pic).pitch();
        if (widest < width) {
            widest = width;
        }
    }
    if (!all_loaded) {
        return;
    }

    if (centre != 0) {
        left -= (s32)(widest + ((u32)widest >> 31)) >> 1;
    }

    // Either the single chosen line expanding and fading, or all lines plus the cursor.
    s32 fade = choice & 0xF0;
    s32 idx = choice & 3;
    if (fade != 0) {
        u32 pic = line_pics[idx];
        s32 scaled_raw = (s32)nm::view::TextTextureView(pic).height() * (fade + 0x100);
        if (scaled_raw < 0) {
            scaled_raw += 0xFF;
        }
        s32 scaled_h = scaled_raw >> 8;

        u32 cmd = dl;
        dl = cmd + 8u;
        nm::view::GfxView(cmd)[0].w0() = (s32)0xFA000000u;
        nm::view::GfxView(cmd)[0].w1() = (s32)((0xF0 - fade) & 0xFF);

        s32 draw_y = (y + (idx * 0x18)) - (((s32)(scaled_h + ((u32)scaled_raw >> 31)) >> 1) - 0xC);
        native::htm_draw_image_in_tiles_dl(dl, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, left, draw_y, (s32)nm::view::TextTextureView(pic).pitch(), (s32)nm::view::TextTextureView(pic).height(), (s32)nm::view::TextTextureView(pic).width(), scaled_h);
    } else {
        s32 row_y = y;
        for (s32 j = 0; j < lines; ++j) {
            if (choice >= 0 || choice == ~j) {
                u32 pic = line_pics[j];
                native::htm_draw_image_in_tiles_dl(dl, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, left, row_y, (s32)nm::view::TextTextureView(pic).pitch(), (s32)nm::view::TextTextureView(pic).height(), (s32)nm::view::TextTextureView(pic).width(), (s32)nm::view::TextTextureView(pic).height());
            }
            row_y += 0x18;
        }

        u32 cursor_pic = (u32)native::caa_draw_styled_text_dl(dl, (s32)nm::addr::choice_cursor_text, 0x8030);
        if (cursor_pic != 0u) {
            u32 cmd = dl;
            s32 cw = nm::view::TextTextureView(cursor_pic).pitch();
            s32 ch = nm::view::TextTextureView(cursor_pic).height();
            s32 cy = y + (choice * 0x18);
            nm::view::GfxView(cmd)[0].w1() = (s32)(((((left - 0x18) * 4) & 0xFFF) << 12) | ((cy * 4) & 0xFFF));
            nm::view::GfxView(cmd)[0].w0() = (s32)(((((left + (cw - 0x18)) * 4) & 0xFFF) << 12) | (((cy + ch) * 4) & 0xFFF) | 0xE4000000u);
            nm::view::GfxView(cmd)[1].w0() = (s32)0xE1000000u;
            nm::view::GfxView(cmd)[1].w1() = 0;
            nm::view::GfxView(cmd)[2].w0() = (s32)0xF1000000u;
            nm::view::GfxView(cmd)[2].w1() = 0x04000400;
            dl = cmd + 0x18u;
        }
    }

    *P<u32>(display_list.a) = dl;
}

// func_8010D70C (ai_plan_138_climb_ladder_for_prize)
// AI plan 138: climb the ladder for the prize. Step 0 clears the built buttons; step 1
// holds up, may press the grab buttons at a rate based on skill and mash rate, and feeds the
// built button while the climbing state runs. When the target is also on a ladder the AI
// may instead wait out the target's move (step 2) or press B. Step 2 counts down, then
// presses the 0x10 button and starts over.
void cfg_ai_plan_138_climb_ladder_for_prize(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(rec).plan_step();

    // Step 2: wait for the target's move to finish.
    if (plan_step == 2) {
        s32 next_counter = nm::view::AiRecordView(rec).step_counter() - 1;
        nm::view::AiRecordView(rec).step_counter() = next_counter;
        if (next_counter <= 0) {
            nm::view::AiRecordView(rec).buttons_held() = 0x10u;
            nm::view::AiRecordView(rec).plan_step() = 0;
        }
        return;
    }

    // Any unknown step drops the plan.
    if (plan_step != 0 && plan_step != 1) {
        native::ai_set_plan(0);
        return;
    }

    if (plan_step == 0) {
        nm::view::AiRecordView(rec).built_buttons() = 0u;
        s32 next_step = nm::view::AiRecordView(rec).plan_step() + 1;
        nm::view::AiRecordView(rec).plan_step() = next_step;
    }

    // Target on a ladder too: maybe wait for its move, or occasionally press B.
    u32 target = nm::ref<u32>(nm::addr::ai_target_now);
    if ((nm::view::WrestlerView(target).area_bits() & 0x10u) != 0u) {
        u32 rec_now = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::view::AiRecordView(rec_now).target_situation() == 8 && native::core_chance_in_1000(nm::view::AiRecordView(rec_now).skill_chance()) != 0) {
            s32 frames_left = native::sls_ai_frames_left_in_target_move();
            u32 rec_after = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec_after).step_counter() = frames_left;
            if (frames_left != 0) {
                s32 next_step = nm::view::AiRecordView(rec_after).plan_step() + 1;
                nm::view::AiRecordView(rec_after).plan_step() = next_step;
                return;
            }
        }

        u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 skill = nm::view::AiRecordView(rec3).skill_chance();
        s32 sign_bits = skill >> 31;
        s32 roll_chance = ((skill / 15) + sign_bits) - sign_bits;
        if (native::core_chance_in_1000(roll_chance) != 0) {
            nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x4000u;
            return;
        }
    }

    // Hold up and work out the chance of pressing the grab buttons this frame.
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    nm::view::AiRecordView(rec2).buttons_held() = 0x800;
    f32 mash_rate = native::ai_mash_rate((s32)rec2);

    u32 rec6 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 difficulty = nm::view::AiRecordView(rec6).difficulty();
    s32 chance = LIFT_TRUNC_W_S((f32)nm::view::AiRecordView(rec6).skill_chance() * mash_rate);
    s32 diff_below_5 = difficulty < 5;
    if (difficulty < 7 && diff_below_5 == 0) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        s32 cf3 = nm::view::WrestlerView(tgt).control_flags() & 8;
        if (cf3 != 0) {
            s32 stam_diff = (s32)nm::view::AiRecordView(rec6).target_stamina_estimate() - (s32)nm::view::AiRecordView(rec6).own_stamina_estimate();
            s32 below_41 = stam_diff < 0x29;
            if (below_41 == 0) {
                chance = 0x3E8;
            }
        }
    }

    if (native::core_chance_in_1000(chance) != 0) {
        nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = (s16)0xC030u;
    }

    // Reaching state 0xBD queues A; in state 0xB1 the queued buttons are held as well.
    u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if (nm::view::WrestlerView(own).state() == 0xBD && nm::view::WrestlerView(own).phase() > 0) {
        nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x8000u;
    }

    u32 own2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if (nm::view::WrestlerView(own2).state() == 0xB1) {
        u32 rec4 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(rec4).buttons_held() = (u16)(nm::view::AiRecordView(rec4).buttons_held() | nm::view::AiRecordView(rec4).built_buttons());
    }
}

// func_800E1980 (set_up_match_area)
// Prepare the display area used before a match: restart graphics and animation streams,
// count the entrants, reset the cameras, build the arena with its objects, build and place
// a model for every slot (hidden when the slot is empty), then set up the fade quad, the
// HUD and name boxes and choose the camera mode for this area.
void cfg_set_up_match_area(s32 area) {
    u32 slot_limit = static_cast<u32>(nm_slot_count());

    // Fresh graphics state and a count of occupied slots.
    nm::greyscale_mode() = 0;
    native::ama_start_graphics();
    native::util_clear_graphics_task();
    native::agm_init_animation_streams();

    nm::men_in_match() = 0u;
    u32 i = 0u;
    do {
        if (*P<s16>(nm::addr::match_slot_entrants + i * 2u) >= 0) {
            nm::men_in_match() = (u16)(nm::men_in_match() + 1u);
        }
        i += 1u;
    } while (i < slot_limit);

    // Default camera copy, both area views and the match camera values.
    nm::camera_copy() = 0.0f;
    nm::camera_copy_at_x() = 0.0f;
    nm::camera_copy_at_z() = 0.0f;
    nm::camera_copy_eye_y() = 400.0f;
    nm::camera_copy_eye_z() = 500.0f;
    nm::camera_copy_at_y() = 150.0f;

    native::cam_set_frame((s32)nm::addr::camera_copy);
    const s32 final_eye_x_bits = __builtin_bit_cast(s32, static_cast<f32>(nm::camera_final()));
    native::cam_set_view((s32)nm::addr::match_area_camera_0, final_eye_x_bits, nm::camera_final_eye_y(), nm::camera_final_eye_z(), nm::camera_final_target_x(), nm::camera_final_target_y(), nm::camera_final_target_z());
    native::cam_set_view((s32)nm::addr::match_area_camera_1, final_eye_x_bits, nm::camera_final_eye_y(), nm::camera_final_eye_z(), nm::camera_final_target_x(), nm::camera_final_target_y(), nm::camera_final_target_z());
    native::cam_set_three_words((s32)nm::addr::match_camera_start_vector, 0, 0x43C80000, 0);
    native::ui_clear_screen_tints();

    *P<f32>(nm::addr::camera_shot_height_offset) = 0.0f;
    nm::camera_shot() = 0;
    nm::rumble_entrant_song_id() = -1;
    nm::camera_state() = 0.0f;
    nm::match_camera_eye_y() = 400.0f;
    nm::match_camera_eye_z() = 400.0f;
    nm::match_camera_at_x() = 0.0f;
    nm::match_camera_at_y() = 0.0f;
    nm::match_camera_at_z() = 0.0f;
    nm::camera_shot_eye() = 0.0f;
    nm::match_camera_shot_eye_y() = 400.0f;
    nm::match_camera_shot_eye_z() = 400.0f;
    nm::match_camera_shot_at_x() = 0.0f;
    nm::match_camera_shot_at_y() = 0.0f;
    nm::match_camera_shot_at_z() = 0.0f;
    nm::camera_zoom() = 16.0f;

    // Arena, ringside objects and the ring side table.
    native::arena_build_entry((s32)(s16)area);
    // When this ring arena/match has no steel ring steps, clear their intact bits (0 & 1) and
    // relink the stock apron chains step-less so invisible steps cannot be climbed, bumped, or picked up.
    if ((s16)area < nm::consts::Area::kFirstBackstageArea) {
        const bool no_steps = arena_without_steps() ||
            ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u) ||
            ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u);
        if (no_steps) {
            nm::backstage_intact_bits() = static_cast<u8>(static_cast<u8>(nm::backstage_intact_bits()) & 0xFCu);
            native::otf_relink_walls_for_broken_object(0);
            native::otf_relink_walls_for_broken_object(1);
        }
    }
    native::cfg_load_match_object_models();
    native::gea_load_ringside_objects();
    native::phys_build_ring_side_table();

    // One model per slot: costume, zeroed placement, floor pose and shadow.
    u32 slot = 0u;
    do {
        u32 entrant_addr = nm::addr::match_slot_entrants + slot * 2u;
        u32 costume_addr = nm::addr::match_area_build_costumes + slot * 2u;
        u16 entrant_raw = *P<u16>(entrant_addr);
        u32 model_id = entrant_raw;
        if ((s16)entrant_raw <= 0) {
            model_id = 1u;
            *P<u16>(costume_addr) = 0u;
        } else {
            u16 costume = *P<u16>(nm::addr::match_slot_model_costumes + slot * 2u);
            *P<u16>(costume_addr) = ((costume & 0x8000u) != 0u) ? 0u : costume;
        }

        s32 slot_s16 = (s32)(s16)slot;
        u32 place_off = slot * 0x14u;
        *P<s32>(nm::addr::slot_place_x + place_off) = 0;
        *P<s32>(nm::addr::slot_place_y + place_off) = 0;
        *P<s32>(nm::addr::slot_place_z + place_off) = 0;
        *P<s32>(nm::addr::slot_place_angle + place_off) = 0;
        *P<s32>(nm::addr::slot_place_clear_table + place_off) = 0;

        native::maf_build_slot_model(slot_s16, (s32)(s16)model_id, (s32)*P<s16>(costume_addr));
        u32 bone_addr = nm::addr::model_slot_bones + slot * 0x1810u;
        native::gta_place_on_floor_turned((s32)bone_addr, (s32)(nm::addr::slot_place_x + place_off));
        native::gameplay_scene_world_matrices((s32)bone_addr);
        native::ringstage_place_shadow(slot_s16, 0x42B40000, 0);
        *P<s8>(nm::addr::slot_model_flag + slot) = 0;
        if (*P<s16>(entrant_addr) < 0) {
            native::gta_show_model(slot_s16, 0);
        }
        slot += 1u;
    } while (slot < slot_limit);

    // Full-screen fade quad (black if the area changed, otherwise white), HUD and name boxes.
    nm::overlay_quad_level() = 0xFF;
    native::eng_init_bone((s32)nm::addr::overlay_quad_bone, 5, 0, 0, 0);
    s32 rgb = (nm::match_area_changed() != 0) ? 0 : 0xFF;
    u32 alpha = nm::overlay_quad_alpha();
    native::agm_set_bone_screen_fill((s32)nm::addr::overlay_quad_bone, rgb, rgb, rgb, (s32)alpha);
    native::gameplay_scene_world_matrices((s32)nm::addr::overlay_quad_bone);
    native::six_fwd_80018258();
    native::glb_set_up_match_hud((s32)nm::men_in_match_low_byte());
    native::pmc_set_up_name_boxes();

    // Remember the pause option and force camera mode 1 for special areas and match types.
    if (nm::match_area_changed() == 0) {
        nm::kept_pause_option_row5() = (u16)nm::option_946a();
    }

    u32 opt;
    s32 match_flags = nm::match_flags();
    if (area >= 0xA || (match_flags & 0x10000) != 0 || (match_flags & 0x81000) != 0x1000) {
        native::cam_set_mode(1);
        opt = 1u;
    } else {
        opt = nm::kept_pause_option_row5();
        nm::camera_mode() = 0;
    }
    nm::option_946a() = (u8)opt;
}

// func_800E7AD4 (wrestler_state_47_starts_bleeding)
// Wrestler state 47: the wrestler starts bleeding. Phase 0 marks him as bleeding, starts
// the blood on his slot and picks a reaction animation from his aftermath bits; phase 1
// plays the follow-up; phase 2 waits for the animation to end, playing a sound and setting
// match flags on the way when aftermath bit 0x80 is set.
void cfg_wrestler_state_47_starts_bleeding(P<void> step) {
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000, 0, 0xFFFFE);

    u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrestler).phase();

    // Helper: start an animation and move to the next phase.
    auto start_and_advance = [&](u32 w, s32 file, s32 kind) {
        native::ama_start_animation((s32)w, file, kind);
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(rec).phase() + 1;
        nm::view::WrestlerView(rec).phase() = next_phase;
    };

    if (phase == 0) {
        // Phase 0: flag the bleeding and choose the reaction (or the getting-up animation).
        nm::view::WrestlerView(wrestler).flags_80() = (u16)(nm::view::WrestlerView(wrestler).flags_80() | 1u);
        u32 rec4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 new_look = nm::view::WrestlerView(rec4).look_bits() | 2;
        nm::view::WrestlerView(rec4).look_bits() = (u8)new_look;
        native::wrs_start_slot_bleeding((s32)nm::view::StepContextView(step).slot_hi());

        wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u16 aftermath = nm::view::WrestlerView(wrestler).aftermath_bits();
        s32 bit2 = aftermath & 4;
        s32 file = 0x314E;
        if (bit2 == 0) {
            if ((aftermath & 8u) != 0u) {
                s32 pose_off = (s32)nm::view::WrestlerView(wrestler).ended_pose() * 2;
                s32 get_up_file = *P<s16>(nm::addr::getting_up_files + (u32)pose_off);
                start_and_advance(wrestler, get_up_file, 1);
                return;
            }
            s32 bit1 = nm::view::WrestlerView(wrestler).flags_8a() & 2;
            file = (bit1 != 0) ? 0x314E : 0x314D;
            wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        native::ama_start_animation((s32)wrestler, file, 3);
        u32 rec5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(rec5).phase() = 2;
    } else if (phase == 1) {
        // Phase 1: second part of the reaction.
        s32 bit0 = nm::view::WrestlerView(wrestler).flags_8a() & 1;
        s32 file = (bit0 != 0) ? 0x3150 : 0x314F;
        start_and_advance(wrestler, file, 6);
    } else if (phase == 2) {
        // Phase 2: optional sound and flags near the end, then finish with the animation.
        s32 bit7 = nm::view::WrestlerView(wrestler).aftermath_bits() & 0x80;
        if (bit7 != 0) {
            s32 trigger_frame = (s32)nm::view::WrestlerView(wrestler).anim_param() - 2;
            if ((s32)nm::view::WrestlerView(wrestler).anim_frame() == trigger_frame) {
                native::aud_play_menu_sound(1);
            }
            u32 rec2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 frames_left = nm::view::WrestlerView(rec2).anim_frames_left();
            if (frames_left == 1) {
                s32 mf = nm::view::WrestlerView(rec2).match_flags() | 0xC0;
                nm::view::WrestlerView(rec2).match_flags() = (u16)mf;
            }
        }
        if (native::maf_on_animation_ending((s32)step.a, 0x200) != 0) {
            s32 mf19 = nm::match_flags() & 0x80000;
            if (mf19 != 0) {
                s32 mr12 = nm::match_rules() & 0x1000;
                if (mr12 != 0) {
                    u32 rec3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    s32 f8c = nm::view::WrestlerView(rec3).flags_8c() | 0x800;
                    nm::view::WrestlerView(rec3).flags_8c() = (u16)f8c;
                }
            }
        }
    } else if (phase > 2) {
    }
}

// func_800EA01C (wrestler_state_105_strike_counter_attacker)
// Wrestler state 105: the man who countered a strike. He slides into place with the
// counter animation, then either gets an automatic special counter (spirit roll) or a short
// window in which A or B picks the counter move; the chosen move's animation then plays to
// its end. Letting the window run out sets break flag 4.
void cfg_wrestler_state_105_strike_counter_attacker(P<void> step) {
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0, 0);

    u32 phase = static_cast<u32>(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase());
    if (phase >= 5u) {
        return;
    }

    // Helper: step to the next phase.
    auto advance_phase = [&]() {
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(rec).phase()) + 1u;
        nm::view::WrestlerView(rec).phase() = next_phase;
    };

    switch (phase) {
    case 0:
        // Phase 0: start the placement slide and the counter animation.
        native::glc2_start_placement_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x2E70, 2);
        advance_phase();
        [[fallthrough]];
    case 1:
        // Phase 1: when the slide ends, roll for the automatic counter or set the input window.
        if (native::chs_step_timed_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0) != 0) {
            if (native::awa_spirit_chance_roll(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a))) != 0) {
                u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(rec).break_flags() = (u16)(nm::view::WrestlerView(rec).break_flags() | 0x10u);
            } else {
                u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                if ((nm::view::WrestlerView(tgt).meter_flags() & 4u) != 0u) {
                    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_steps() = 0x1Eu;
                } else {
                    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_steps() = 0x5A;
                }
            }
            advance_phase();
        }
        break;
    case 2: {
        // Phase 2: automatic counter, or A / B chooses the move, or the window counts down.
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u16 break_flags = nm::view::WrestlerView(rec).break_flags();
        if ((break_flags & 0x10u) != 0u) {
            s32 next_bf = (s32)break_flags | 2;
            nm::view::WrestlerView(rec).break_flags() = (u16)next_bf;
            u32 rec10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::gameplay_wrestler_set_move((s32)rec10, (s32)nm::view::WrestlerView(rec10).slot(), 0xB9);
            advance_phase();
        } else if ((nm::view::StepContextView(step).controls_pressed() & 0xC000u) != 0u) {
            nm::view::WrestlerView(rec).break_flags() = (u16)(break_flags | 2u);
            s32 bit15 = nm::view::StepContextView(step).controls_pressed() & 0x8000;
            s32 move_entry = (bit15 != 0) ? 0xB7 : 0xB8;
            u32 rec11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::gameplay_wrestler_set_move((s32)rec11, (s32)nm::view::WrestlerView(rec11).slot(), move_entry);
            advance_phase();
        } else {
            s32 rem = (s32)static_cast<u16>(nm::view::WrestlerView(rec).slide_steps()) - 1;
            nm::view::WrestlerView(rec).slide_steps() = (u16)rem;
            if ((rem & 0x8000) != 0) {
                u32 rec12 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 next_bf = nm::view::WrestlerView(rec12).break_flags() | 4;
                nm::view::WrestlerView(rec12).break_flags() = (u16)next_bf;
            }
        }
        break;
    }
    case 3: {
        // Phases 3 and 4: play the chosen move's animation and wait for it to end.
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 2);
        advance_phase();
        break;
    }
    case 4:
        native::maf_on_animation_ending((s32)step.a, 0x2480);
        break;
    }
}

// func_800F8C04 (ai_use_move_kind_on_lying_target)
// AI: decide what to do to a target lying on the mat, based on the move kind chosen for
// this slot. Returns 1 when a plan was set (special, pin, dive, attack on a downed target,
// walking closer, a ground hold or a lift-up move) and 0 when nothing was chosen.
s32 cfg_ai_use_move_kind_on_lying_target(void) {
    // Let go while holding something; a full special goes straight to plan 0x32.
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) != 0u) {
        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x10;
    }

    u32 wrestler = nm::ref<u32>(nm::addr::ai_wrestler_now);
    u8 meter_flags = nm::view::WrestlerView(wrestler).meter_flags();
    if ((meter_flags & 2u) != 0u) {
        native::ai_set_plan(0x32);
        return 1;
    }

    // Try a pin first unless the special timer is nearly full.
    if (!((meter_flags & 4u) != 0u && nm::view::WrestlerView(wrestler).special_timer() >= 0x96)) {
        if (native::gea_ai_try_pin() != 0) {
            return 1;
        }
    }

    // No move kind chosen means nothing to do; otherwise handle the dive and strike kinds.
    if (*P<s32>(nm::addr::ai_slot_move_kind + (u32)(nm::view::WrestlerView(nm::ai_wrestler_now()).slot() * 4)) == 0) {
        return 0;
    }

    if (nm::view::AiRecordView(nm::ai_record_now()).choice_bits() != 0u) {
        if (native::ai_plan_19_unless_target_taken() != 0) {
            return 1;
        }
    }

    u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
    s32 move_kind = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(nm::view::WrestlerView(own).slot() * 4));
    if (move_kind == 0x105) {
        return (native::sls_ai_try_turnbuckle_dive_plan() != 0) ? 1 : 0;
    }
    if (move_kind == 0x106) {
        if ((nm::view::WrestlerView(own).meter_flags() & 4u) != 0u) {
            return (native::sls_ai_try_turnbuckle_dive_plan() != 0) ? 1 : 0;
        }
        return 0;
    }
    if (move_kind == 0x112) {
        return (native::sls_ai_try_attack_on_down_target(2) != 0) ? 1 : 0;
    }

    // Too far away: walk in (plan 0x30). Kinds 0xD1-0xD8 map to the ground hold plans.
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(rec).reach_distance() < nm::view::AiRecordView(rec).target_distance()) {
        native::ai_set_plan(0x30);
        return 1;
    }

    s32 kind2 = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(nm::view::WrestlerView(nm::ai_wrestler_now()).slot() * 4));
    switch (kind2) {
    case 0xD1: native::ai_set_plan(0x49); return 1;
    case 0xD2: native::ai_set_plan(0x4A); return 1;
    case 0xD3: native::ai_set_plan(0x4E); return 1;
    case 0xD4: native::ai_set_plan(0x4F); return 1;
    case 0xD5: native::ai_set_plan(0x4B); return 1;
    case 0xD6: native::ai_set_plan(0x4C); return 1;
    case 0xD7: native::ai_set_plan(0x50); return 1;
    case 0xD8: native::ai_set_plan(0x51); return 1;
    default:
        break;
    }

    // Lift-up kinds 0xEC-0xFA, skipped when someone else is already attacking the target.
    if (native::sls_ai_target_under_attack_by_other() != 0) {
        return 0;
    }

    s32 kind3 = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(nm::view::WrestlerView(nm::ai_wrestler_now()).slot() * 4));
    switch (kind3) {
    case 0xEC: {
        s32 slot_idx = nm::view::WrestlerView(nm::ai_wrestler_now()).slot();
        s32 move_entry = *P<s16>(nm::addr::slot_move_table_entry_236 + (u32)(slot_idx * 0x448));
        if ((*P<s16>(nm::addr::match_move_id_table + (u32)(move_entry * 2)) + 0x3322) == 0x3E3D) {
            if (nm::view::AiRecordView(nm::ai_record_now()).own_spirit_estimate() < 0x46) {
                return 0;
            }
        }
        native::ai_set_plan_with_follow_up(0x6E, 0x52);
        return 1;
    }
    case 0xEE: native::ai_set_plan_with_follow_up(0x6E, 0x53); return 1;
    case 0xF0: native::ai_set_plan_with_follow_up(0x6E, 0x54); return 1;
    case 0xF2: native::ai_set_plan_with_follow_up(0x6E, 0x55); return 1;
    case 0xF4: native::ai_set_plan_with_follow_up(0x6E, 0x60); return 1;
    case 0xF6: native::ai_set_plan_with_follow_up(0x6E, 0x61); return 1;
    case 0xF8: native::ai_set_plan_with_follow_up(0x6E, 0x62); return 1;
    case 0xFA: native::ai_set_plan_with_follow_up(0x6E, 0x63); return 1;
    default:
        return 0;
    }
}

// func_80104024 (ai_plan_41_walk_about_target)
// AI plan 41: walk about near the target. Step 0 picks a direction relative to the target
// (sideways when far from the ring centre and roughly facing outward, otherwise straight or
// a random offset) and a random duration; step 1 holds that direction until the time runs
// out or the target changes state, and may switch to a running attack.
void cfg_ai_plan_41_walk_about_target(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(rec).plan_step();

    if (plan_step == 0) {
        // Step 0: direction to the target and whether a sideways walk fits.
        s32 dir = native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
        f32 ox = nm::ai_own_x();
        f32 oz = nm::ai_own_z();
        f32 dist = native::math_length_xz(ox, oz);

        bool walk_side = false;
        if (nm::f64_100_8() < (f64)dist) {
            f32 ox2 = nm::ai_own_x();
            f32 oz2 = nm::ai_own_z();
            s32 oct = native::math_angle_octant(native::math_angle_of_vector(ox2, oz2));
            s32 ang_oct = *P<s32>(nm::addr::whip_side_angles + (u32)(oct * 4));
            s32 ang_dir = *P<s32>(nm::addr::whip_side_angles + (u32)(dir * 4));
            s32 is_close = native::math_iabs(native::math_angle_difference(ang_oct, ang_dir)) < 0x300;
            walk_side = (is_close != 0);
        }

        u32 rec5;
        s32 old_step;
        s32 counter;
        // Pick the stick direction and how many frames to walk.
        if (walk_side) {
            s32 roll = native::core_chance_in_1000(0x1F4);
            u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 delta = ((-(s32)(roll == 0)) & ~1) | 2;
            u16 stick = *P<u16>(nm::addr::direction_stick_bits + (u32)(((dir + delta) & 7) * 2));
            nm::view::AiRecordView(rec3).built_buttons() = stick;
            s32 rnd = native::math_random_0_to_999();
            rec5 = nm::ref<u32>(nm::addr::ai_record_now);
            old_step = nm::view::AiRecordView(rec5).plan_step();
            counter = (rnd & 0x1F) + 5;
        } else {
            s32 lt400 = native::math_random_0_to_999() < 0x190;
            s32 delta = 0;
            if (lt400 == 0) {
                delta = LIFT_REM(native::math_random_0_to_999(), 5) + 2;
            }
            u32 rec4 = nm::ref<u32>(nm::addr::ai_record_now);
            u16 stick = *P<u16>(nm::addr::direction_stick_bits + (u32)(((dir + delta) & 7) * 2));
            nm::view::AiRecordView(rec4).built_buttons() = stick;
            s32 rnd = native::math_random_0_to_999();
            rec5 = nm::ref<u32>(nm::addr::ai_record_now);
            old_step = nm::view::AiRecordView(rec5).plan_step();
            counter = (rnd & 0x1F) + 7;
        }
        nm::view::AiRecordView(rec5).step_counter() = counter;
        nm::view::AiRecordView(rec5).plan_step() = old_step + 1;
        return;
    }

    if (plan_step != 1) {
        return;
    }

    // Step 1: hold the direction; stop when time is up or the target's state changed.
    s32 cnt = nm::view::AiRecordView(rec).step_counter() - 1;
    u16 built = nm::view::AiRecordView(rec).built_buttons();
    nm::view::AiRecordView(rec).buttons_held() = built;
    nm::view::AiRecordView(rec).step_counter() = cnt;
    if (cnt <= 0) {
        native::ai_set_plan(0);
        return;
    }

    u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
    s32 tsp = nm::view::AiRecordView(rec).target_state_at_plan();
    s32 st = nm::view::WrestlerView(tgt).state();
    s32 below29 = tsp < 0x1D;
    if (tsp != st) {
        native::ai_set_plan(0);
        return;
    }

    // Only certain target states allow the running attack check below.
    if (below29 != 0) {
        s32 below27 = tsp < 0x1B;
        if (below27 == 0 || tsp == 1) {
            return;
        }
    } else {
        if (tsp == 0x2E) {
            return;
        }
    }

    // With enough room and a matching place, sometimes choose a running attack plan.
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::f64_170_34() < (f64)nm::view::AiRecordView(rec2).estimate_of_68()) {
        s32 pb = nm::view::AiRecordView(rec2).place_bits() & 0x101;
        if (pb != 0) {
            u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 chance = 0x190;
            if ((nm::view::WrestlerView(own).held_flags() & 1u) != 0u && nm::ai_personality() == 3) {
                s32 mask = -(s32)(nm::view::AiRecordView(rec2).target_situation() != 0xF);
                chance = mask & 0x190;
            }
            if (native::core_chance_in_1000(chance) != 0) {
                native::gcf_ai_choose_running_attack_plan(1);
            }
        }
    }
}

// func_8011CB7C (update_part_colour_bars)
// Refresh the colour bar widgets for one costume part in the editor. Loads the bar colours
// that match the part (fixed tables for parts 4 and 7, a palette group for the others),
// then shows, hides or animates the two bars according to the part state bits 1 and 2.
// Returns the low byte of the part state.
s32 cfg_update_part_colour_bars(s32 editor, s32 part, s32 first, s32 second, s32 in_a, s32 in_b) {
    s32 state = native::gam_preview_part_state(editor, part);

    // Helper: copy one ten-colour palette group into a bar widget, keeping first and last.
    auto copy_palette_bar = [&](u32 src_base, u32 src_last, s32 group_idx, s32 widget_id) {
        u16 colors[12];
        colors[0] = *P<u16>(src_base);
        colors[11] = *P<u16>(src_last);
        for (s32 i = 1; i < 0xB; ++i) {
            colors[i] = *P<u16>(src_base + (u32)((i + group_idx * 0xA) * 2));
        }
        native::gwm_widget_set_palette_colors(1, widget_id, colors, 0xC, 0);
    };

    // Choose the colour source by part number.
    switch (part) {
    case 4:
        if ((state & 1) != 0) {
            native::gwm_menu_widget_command(1, 0x1C, 0x1E, (s32)nm::addr::part_4_colour_bar_colours, 8, 0);
        }
        break;
    case 7:
        if ((state & 1) != 0) {
            native::gwm_menu_widget_command(1, 0x1C, 0x1E, (s32)nm::addr::part_7_colour_bar_colours, 8, 0);
        }
        break;
    case 10:
    case 14:
    case 15:
        if ((state & 1) != 0) {
            copy_palette_bar(nm::addr::part_palette_a, nm::addr::part_palette_a_31, first, 0x1C);
        }
        break;
    case 11:
    case 12:
    case 16:
    case 17:
    case 18:
    case 19:
        if ((state & 1) != 0) {
            copy_palette_bar(nm::addr::part_palette_a, nm::addr::part_palette_a_31, first, 0x1C);
        }
        if ((state & 2) != 0) {
            copy_palette_bar(nm::addr::part_palette_b, nm::addr::part_palette_b_31, second, 0x1D);
        }
        break;
    default:
        break;
    }

    // Helper: slide a bar in when its state bit is set, otherwise dim it.
    auto update_bar_widget = [&](s32 bar_id, s32 bar_widget, s32 bit_mask) {
        if (bar_id <= 0) {
            return;
        }
        s32 cmd;
        s32 val;
        if ((state & bit_mask) != 0) {
            if (native::gwm_menu_widget_command(1, bar_id, 0x16, 0, 0, 0) != 0) {
                native::gwm_menu_widget_command(1, bar_id, 0xA, -0x1F4, 0, 0);
                native::gwm_menu_widget_command(1, bar_widget, 0xA, -0x7D0, 0, 0);
                cmd = 0x11;
                val = 0xA;
            } else {
                native::gwm_menu_widget_command(1, bar_id, 0, 5, -0x1F4, 0);
                native::gwm_menu_widget_command(1, bar_widget, 0, 5, -0x7D0, 0);
                native::gwm_menu_widget_command(1, bar_id, 0x10, 0xA, 0, 1);
                cmd = 0x1F;
                val = 5;
            }
        } else {
            cmd = 0;
            val = 0x80;
        }
        native::gwm_menu_widget_command(1, bar_id, cmd, val, 0, 1);
    };

    update_bar_widget(in_a, 0x1C, 1);
    update_bar_widget(in_b, 0x1D, 2);
    return state & 0xFF;
}

// func_80123058 (wrestler_state_31_32_33_apron_attack)
// Wrestler states 31, 32 and 33: attacks made from the apron. Phase 0 picks the move for
// the state and starts its animation; phases 0 and 1 look for a strike target each frame
// and, once one is found, apply the strike with the flag for that state and move on. Every
// frame also handles touching wrestlers, walls and the end of the animation.
void cfg_wrestler_state_31_32_33_apron_attack(P<void> step, s32 arg2) {
    s32 strike_kind = 0;
    s32 strike_flags = 0;
    s32 move_entry = arg2;

    u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(rec).phase();
    if (phase < 0) {
        return;
    }
    if (phase > 2) {
        return;
    }

    // Phase 0: choose the move entry by state and start its animation.
    if (phase == 0) {
        s32 state = nm::view::WrestlerView(rec).state();
        if (state == 0x20) {
            move_entry = 0xDB;
        } else if (state < 0x21) {
            if (state == 0x1F) {
                move_entry = 0xDA;
            }
        } else {
            if (state == 0x21) {
                s32 mask = (-(s32)((nm::view::WrestlerView(rec).flags_8a() & 4u) != 0u)) & 0xDD;
                move_entry = mask | 0xDC;
            }
        }
        native::gameplay_wrestler_set_move(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), nm::view::StepContextView(step).slot(), move_entry);
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 2);
        u32 rec3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(rec3).phase() + 1;
        nm::view::WrestlerView(rec3).phase() = next_phase;
    }

    // Phases 0-1: clear the replay bit, pick the strike kind and look for a target.
    if (phase == 0 || phase == 1) {
        s32 slot = nm::view::StepContextView(step).slot();
        u32 rec4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 replay_bit = *P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4));
        nm::scene_word() = nm::scene_word() & ~replay_bit;

        s32 state2 = nm::view::WrestlerView(rec4).state();
        if (state2 == 0x20) {
            strike_kind = 0x13;
        } else if (state2 < 0x21) {
            if (state2 == 0x1F) {
                strike_kind = 0x11;
            }
        } else {
            if (state2 == 0x21) {
                strike_kind = 0x12;
            }
        }

        s32 target = native::gla_find_strike_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, strike_kind);
        if (target != -1) {
            u32 rec6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(rec6).phase() = nm::view::WrestlerView(rec6).phase() + 1;
            s32 state3 = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).state();
            if (state3 == 0x20) {
                strike_flags = 0x40;
            } else if (state3 < 0x21) {
                if (state3 == 0x1F) {
                    strike_flags = 0x20;
                }
            } else {
                if (state3 == 0x21) {
                    strike_flags = 0x80;
                }
            }
            native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), target, strike_flags);
        }
    } else {
    }

    // Common tail: contact, wall push-out and animation end.
    native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000, 0, 0xE);
    native::maf_on_animation_ending((s32)step.a, 0);
}

// func_80105134 (ai_plan_53_attack_while_rising)
// AI plan 53: attack while getting up. With a chance based on skill and mash rate (raised
// for mid difficulties against a much fresher human target) the AI builds a button choice
// from the target's situation and presses it once its own rising state allows.
void cfg_ai_plan_53_attack_while_rising(void) {
    // Mash rate, boosted on difficulties 5-6 when the target has far more stamina.
    f32 rate = native::ai_mash_rate(P<void>(nm::ref<s32>(nm::addr::ai_record_now)));
    u32 rec5 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 difficulty = nm::view::AiRecordView(rec5).difficulty();
    if (difficulty < 7 && difficulty >= 5) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(tgt).control_flags() & 8u) != 0u) {
            if (((s32)nm::view::AiRecordView(rec5).target_stamina_estimate() - (s32)nm::view::AiRecordView(rec5).own_stamina_estimate()) >= 0x29) {
                rate = (f32)((f64)rate * nm::f64_1p2_11());
            }
        }
    }

    u32 rec4 = nm::ref<u32>(nm::addr::ai_record_now);
    if (native::core_chance_in_1000(LIFT_TRUNC_W_S((f32)nm::view::AiRecordView(rec4).skill_chance() * rate)) == 0) {
        return;
    }

    // Choose the button: A or L, the 0x10 button, or B depending on the target's situation.
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    f64 mult = nm::f64_1p15_4();
    if (native::core_chance_in_1000(LIFT_TRUNC_W_D((f64)nm::view::AiRecordView(rec2).skill_chance() * mult)) != 0) {
        u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 ts = nm::view::AiRecordView(rec3).target_situation();
        if (ts == 0xB) {
            if (native::core_chance_in_1000(0x1F4) != 0) {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x8000u;
            } else {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x20;
            }
        } else if (ts == 8 || ts == 0x19 || ts == 0x1A) {
            nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x10;
        } else {
            nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x4000;
        }
    } else {
        nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x4000;
    }

    // Press only in a rising situation, and near ropes or corners only after a short wait.
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 own_sit = nm::view::AiRecordView(rec).own_situation();
    bool press_built = false;
    if (own_sit == 0x10) {
        if ((nm::view::AiRecordView(rec).place_bits() & 0xE0FEu) != 0u) {
            s32 lt3 = nm::view::WrestlerView(nm::ai_wrestler_now()).down_timer() < 3;
            press_built = (lt3 == 0);
        } else {
            press_built = true;
        }
    } else if (own_sit == 0x11 || own_sit == 0x12) {
        s32 pb = nm::view::AiRecordView(rec).place_bits() & 0xE0FE;
        if (pb != 0) {
            s32 lt3 = nm::view::WrestlerView(nm::ai_wrestler_now()).anim_frames_left() < 3;
            press_built = (lt3 == 0);
        } else {
            press_built = true;
        }
    } else {
        native::ai_set_plan(0);
    }

    if (press_built) {
        u16 built = nm::view::AiRecordView(rec).built_buttons();
        u16 built2 = nm::view::AiRecordView(rec).built_buttons();
        nm::view::AiRecordView(rec).buttons_pressed() = built;
        nm::view::AiRecordView(rec).buttons_held() = built2;
    }
}

// func_80114798 (draw_mode_header_panel)
// Draw the header panel of the mode screens: the backdrop picture, then the participant
// panel that fits the menu context and match type (pair, three, four, referee variants,
// story photo or a single box). Also advances the pulse value that swings between -10
// and +11.
void cfg_draw_mode_header_panel(P<s32> display_list) {
    // Display-list cursor, this frame's vertex bank and the backdrop.
    u32 dl = static_cast<u32>(*display_list);
    nm::mode_header_vertex_index() = 0;
    nm::mode_header_vertices() = (nm::menu_vertex_buffer_flip() << 0xB) + (s32)nm::addr::mode_header_vertex_banks;

    native::gea_draw_screen_picture_dl(dl, 0x45A0, 0xA, 0xF, 0x104, 0x41, 0xFF);
    native::htm_draw_tinted_picture_tiles_dl(dl, static_cast<s32>(nm::mode_header_vertices() + (nm::mode_header_vertex_index() * 0x10)), 0x45A1, 2, 0xA, 0xF, 0x104, 0x41, 5, static_cast<u8>(((nm::mode_header_pulse() * 2) - 0x80) & 0xFF));
    nm::mode_header_vertex_index() = nm::mode_header_vertex_index() + 4;
    *display_list = static_cast<s32>(dl);

    // Helper: draw one participant panel at the current vertex position.
    auto draw_panel = [&](s32 mode, s32 count, u32 frames, u32 photos, u32 marks, u32 idle_marks) {
        s32 vtx = nm::mode_header_vertices() + (nm::mode_header_vertex_index() * 0x10);
        native::teams_draw_match_mode_panel(display_list, vtx, (u32)mode, (u32)count, (s32)frames, (s32)photos, (s32)marks, (s32)idle_marks);
    };

    // Pick the panel layout from the menu context and match type.
    u32 context = (u32)native::ovl_menu_context();
    switch (context) {
    case 0:
    case 2:
    case 4:
    case 5:
    case 6: {
        s32 match_type = nm::match_type();
        if ((match_type & 0x80) != 0) {
            if ((match_type & 4) != 0) {
                draw_panel(6, 4, nm::addr::mode_panel_referee_4_frame_boxes, nm::addr::mode_panel_referee_4_photo_boxes, nm::addr::mode_panel_referee_4_mark_boxes, nm::addr::mode_panel_referee_4_idle_mark_boxes);
            } else if ((match_type & 8) != 0) {
                draw_panel(7, 4, nm::addr::mode_panel_referee_8_frame_boxes, nm::addr::mode_panel_referee_8_photo_boxes, nm::addr::mode_panel_referee_8_mark_boxes, nm::addr::mode_panel_referee_8_idle_mark_boxes);
            } else {
                draw_panel(5, 3, nm::addr::mode_panel_referee_frame_boxes, nm::addr::mode_panel_referee_photo_boxes, nm::addr::mode_panel_referee_mark_boxes, nm::addr::mode_panel_referee_idle_mark_boxes);
            }
        } else if ((match_type & 0x202) != 0) {
            draw_panel(1, 4, nm::addr::mode_panel_four_frame_boxes, nm::addr::mode_panel_four_photo_boxes, nm::addr::mode_panel_four_mark_boxes, nm::addr::mode_panel_four_idle_mark_boxes);
        } else if ((match_type & 4) != 0) {
            draw_panel(2, 3, nm::addr::mode_panel_type_4_frame_boxes, nm::addr::mode_panel_type_4_photo_boxes, nm::addr::mode_panel_type_4_mark_boxes, nm::addr::mode_panel_type_4_idle_mark_boxes);
        } else if ((match_type & 8) != 0) {
            draw_panel(3, 3, nm::addr::mode_panel_type_8_frame_boxes, nm::addr::mode_panel_type_8_photo_boxes, nm::addr::mode_panel_type_8_mark_boxes, nm::addr::mode_panel_type_8_idle_mark_boxes);
        } else {
            draw_panel(0, 2, nm::addr::mode_panel_pair_frame_boxes, nm::addr::mode_panel_pair_frame_texts, nm::addr::mode_panel_pair_mark_boxes, nm::addr::mode_panel_pair_idle_mark_boxes);
        }
        break;
    }
    case 1: {
        const s32 mt = nm::match_type();
        if ((mt & 0x200) != 0 && (mt & 0x20000) != 0 && (mt & 0x50000) == 0) {
            // Random Royal Rumble: render only the human player thumbnail boxes (1..4), never CPU boxes.
            const s32 pw = static_cast<s32>(static_cast<s16>(nm::picks_wanted()));
            if (pw == 1) {
                draw_panel(-1, 1, nm::addr::mode_panel_single_frame_box, nm::addr::mode_panel_single_photo_box, nm::addr::mode_panel_single_mark_box, nm::addr::mode_panel_single_idle_mark_box);
            } else if (pw == 2) {
                draw_panel(-1, 2, nm::addr::mode_panel_pair_frame_boxes, nm::addr::mode_panel_pair_frame_texts, nm::addr::mode_panel_pair_mark_boxes, nm::addr::mode_panel_pair_idle_mark_boxes);
            } else if (pw == 3) {
                draw_panel(-1, 3, nm::addr::mode_panel_type_4_frame_boxes, nm::addr::mode_panel_type_4_photo_boxes, nm::addr::mode_panel_type_4_mark_boxes, nm::addr::mode_panel_type_4_idle_mark_boxes);
            } else if (pw >= 4) {
                draw_panel(1, 4, nm::addr::mode_panel_four_frame_boxes, nm::addr::mode_panel_four_photo_boxes, nm::addr::mode_panel_four_mark_boxes, nm::addr::mode_panel_four_idle_mark_boxes);
            }
            break;
        }
        if ((mt & 0x20000) != 0 || nm::mode_number() == 4) {
            draw_panel(1, 4, nm::addr::mode_panel_four_frame_boxes, nm::addr::mode_panel_four_photo_boxes, nm::addr::mode_panel_four_mark_boxes, nm::addr::mode_panel_four_idle_mark_boxes);
            break;
        }
        [[fallthrough]];
    }
    case 3:
        native::roster_story_hud_photo(P<P<s32>>(display_list.a), static_cast<s32>(nm::mode_header_vertices() + (nm::mode_header_vertex_index() * 0x10)));
        break;
    case 8:
        if (nm::ref<s8>(nm::addr::story_belt) == 1) {
            draw_panel(-1, 2, nm::addr::mode_panel_pair_frame_boxes, nm::addr::mode_panel_pair_frame_texts, nm::addr::mode_panel_pair_mark_boxes, nm::addr::mode_panel_pair_idle_mark_boxes);
            break;
        }
        [[fallthrough]];
    case 7:
        draw_panel(-1, 1, nm::addr::mode_panel_single_frame_box, nm::addr::mode_panel_single_photo_box, nm::addr::mode_panel_single_mark_box, nm::addr::mode_panel_single_idle_mark_box);
        break;
    default:
        break;
    }

    // Swing the pulse value up and down.
    if (nm::mode_header_pulse_rising() != 0) {
        s32 pulse = nm::mode_header_pulse() + 1;
        nm::mode_header_pulse() = pulse;
        if (pulse >= 0xB) {
            nm::mode_header_pulse_rising() = 0;
        }
    } else {
        s32 pulse = nm::mode_header_pulse() - 1;
        nm::mode_header_pulse() = pulse;
        if (pulse < -0xA) {
            nm::mode_header_pulse_rising() = 1;
        }
    }
}

// func_80116ADC (draw_intro_layer_wipe)
// Draw the wipe effect of an intro layer, chosen by bits 0x300 of its picture: 0x100 is a
// soft-edged black wipe from the right, 0x200 closes black bars from top and bottom, and
// 0x300 opens and closes bars with a white flash between them.
void cfg_draw_intro_layer_wipe(P<P<void>> list, P<void> layer) {
    u32 gfx = *P<u32>(list.a);
    u32 pic = static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).picture()).a);
    s32 wipe_kind = nm::view::IntroPicDimView(pic).wa() & 0x300;

    switch (wipe_kind) {
    case 0x100: {
        // Sideways wipe: a textured soft edge followed by a solid black area to its right.
        s32 fr = nm::view::IntroLayerView(layer).frame();
        if (fr != 0) {
            s32 edge = 0x1E0 - ((fr * 0x1E0) / 256);
            if (native::htm_load_picture_file_texture_wrapped_dl(gfx, 0xF4, 0, 0, 6, 6) != 0) {
                s32 x0 = (s32)((u32)(edge - 0x7F) << 18);
                s32 x1 = (s32)((u32)edge << 18);
                nm::view::GfxView(gfx)[0].w0() = (s32)0xDE000000u; nm::view::GfxView(gfx)[0].w1() = 0x000F3780;
                nm::view::GfxView(gfx)[1].w0() = (s32)0xDE000000u; nm::view::GfxView(gfx)[1].w1() = 0x000F3748;
                nm::view::GfxView(gfx)[2].w0() = (s32)0xFCFFFFFFu; nm::view::GfxView(gfx)[2].w1() = (s32)0xFFFCF279u;
                nm::view::GfxView(gfx)[3].w0() = 0x02180000;       nm::view::GfxView(gfx)[3].w1() = x0;
                nm::view::GfxView(gfx)[4].w0() = 0x02180002;       nm::view::GfxView(gfx)[4].w1() = x1;
                nm::view::GfxView(gfx)[5].w0() = 0x02180004;       nm::view::GfxView(gfx)[5].w1() = x0 | 0x3C0;
                nm::view::GfxView(gfx)[6].w0() = 0x02180006;       nm::view::GfxView(gfx)[6].w1() = x1 | 0x3C0;
                nm::view::GfxView(gfx)[7].w0() = 0x02140000;       nm::view::GfxView(gfx)[7].w1() = 0;
                nm::view::GfxView(gfx)[8].w0() = 0x02140002;       nm::view::GfxView(gfx)[8].w1() = 0x08000000;
                nm::view::GfxView(gfx)[9].w0() = 0x02140004;       nm::view::GfxView(gfx)[9].w1() = 0x00001E00;
                nm::view::GfxView(gfx)[10].w0() = 0x02140006;      nm::view::GfxView(gfx)[10].w1() = 0x08001E00;
                nm::view::GfxView(gfx)[11].w0() = 0x07000206;      nm::view::GfxView(gfx)[11].w1() = 0x00000604;
                gfx += 0x60u;
            }
            nm::view::GfxView(gfx)[0].w0() = (s32)0xFCFFFFFFu; nm::view::GfxView(gfx)[0].w1() = (s32)0xFFFDF6FBu;
            nm::view::GfxView(gfx)[1].w0() = (s32)0xFA000000u; nm::view::GfxView(gfx)[1].w1() = 0xFF;
            gfx += 0x10u;
            native::hfs_draw_screen_rectangle_dl(gfx, edge, 0, 0x1DF, 0xEF);
        }
        break;
    }
    case 0x200: {
        // Vertical close: full black at 0xFF, otherwise bars growing from top and bottom.
        s32 fr = nm::view::IntroLayerView(layer).frame();
        if (fr != 0) {
            nm::view::GfxView(gfx)[0].w0() = (s32)0xFCFFFFFFu; nm::view::GfxView(gfx)[0].w1() = (s32)0xFFFDF6FBu;
            nm::view::GfxView(gfx)[1].w0() = (s32)0xFA000000u; nm::view::GfxView(gfx)[1].w1() = 0xFF;
            gfx += 0x10u;
            if (fr == 0xFF) {
                native::hfs_draw_screen_rectangle_dl(gfx, 0, 0, 0x1DF, 0xEF);
            } else {
                s32 top = fr * 0xF0;
                if (top < 0) {
                    top += 0x1FF;
                }
                native::hfs_draw_screen_rectangle_dl(gfx, 0, 0, 0x1DF, top >> 9);
                s32 bot = (s32)nm::view::IntroLayerView(layer).frame() * 0xF0;
                if (bot < 0) {
                    bot += 0x1FF;
                }
                native::hfs_draw_screen_rectangle_dl(gfx, 0, 0xEF - (bot >> 9), 0x1DF, 0xEF);
            }
        }
        break;
    }
    case 0x300: {
        // Letterbox bars that grow for 8 frames, hold, then shrink; white fill from frame 8.
        nm::view::GfxView(gfx)[0].w0() = (s32)0xFCFFFFFFu;
        nm::view::GfxView(gfx)[0].w1() = (s32)0xFFFDF6FBu;
        gfx += 8u;
        s32 fr = nm::view::IntroLayerView(layer).frame();
        s32 bar;
        if (fr >= 0x18) {
            bar = 0;
        } else if (fr >= 8 && fr < 0x10) {
            bar = 0x77;
        } else {
            s32 scaled = (fr < 8) ? (fr * 0x77) : ((0x18 - fr) * 0x77);
            if (scaled < 0) {
                scaled += 7;
            }
            bar = scaled >> 3;
        }
        if (bar != 0) {
            nm::view::GfxView(gfx).w0() = (s32)0xFA000000u;
            nm::view::GfxView(gfx).w1() = 0xFF;
            gfx += 8u;
            native::hfs_draw_screen_rectangle_dl(gfx, 0, 0, 0x1DF, bar);
            native::hfs_draw_screen_rectangle_dl(gfx, 0, 0xEF - bar, 0x1DF, 0xEF);
        }
        if (nm::view::IntroLayerView(layer).frame() >= 8) {
            nm::view::GfxView(gfx).w0() = (s32)0xFA000000u;
            nm::view::GfxView(gfx).w1() = -1;
            gfx += 8u;
            native::hfs_draw_screen_rectangle_dl(gfx, 0, bar, 0x1DF, 0xEF - bar);
        }
        break;
    }
    default:
        break;
    }

    *P<u32>(list.a) = gfx;
}

// func_80027244 (play_song_from_mark)
// Start a song and fast-forward every channel that belongs to it up to the script mark
// (command 0xAB with the given number). Commands are run through their handlers and notes
// are skipped while only the channel clock is advanced, so playback begins in step at the
// mark.
void cfg_play_song_from_mark(s32 song, s32 mark) {
    s32 handle = native::maf_start_song(song);
    u32 channel = (u32)nm::sound_channels();

    if (nm::sound_channel_count() > 0) {
        s32 i = 0;
        do {
            // Only channels of this song; run the script until the mark or its end.
            if (nm::view::SoundChannelView(channel).handle() == handle && nm::view::SoundChannelView(channel).song() == song && nm::view::SoundChannelView(channel).script() != 0) {
                for (;;) {
                    u32 script = (u32)nm::view::SoundChannelView(channel).script();
                    u8 b0 = *P<u8>(script);

                    if (b0 >= 0x80u) {
                        if (b0 == 0xABu && (s32)nm::view::AudioScriptByteView(script).arg1() == mark) {
                            break;
                        }
                        u32 fn = *P<u32>(nm::addr::sound_script_command_handlers + (u32)(b0 & 0x7Fu) * 4u);
                        nm::view::SoundChannelView(channel).script() = native::dispatch_sound_script_cmd(fn, P<void>(channel), P<void>(script + 1u));
                    // A note: read optional velocity and length bytes and advance the clock without sound.
                    } else {
                        nm::view::SoundChannelView(channel).script() = (s32)(script + 1u);
                        if (static_cast<u8>(nm::view::SoundChannelView(channel).velocity_per_note()) != 0u) {
                            nm::view::SoundChannelView(channel).script() = (s32)(script + 2u);
                            u8 b1 = nm::view::AudioScriptByteView(script).arg1();
                            nm::view::SoundChannelView(channel).velocity() = b1;
                            if (b1 >= 0x80u) {
                                u8 vel = (u8)(b1 & 0x7Fu);
                                nm::view::SoundChannelView(channel).velocity() = vel;
                                nm::view::SoundChannelView(channel).velocity_per_note() = 0u;
                                nm::view::SoundChannelView(channel).fixed_velocity() = vel;
                            }
                        } else {
                            nm::view::SoundChannelView(channel).velocity() = nm::view::SoundChannelView(channel).fixed_velocity();
                        }

                        u16 fixed_len = static_cast<u16>(nm::view::SoundChannelView(channel).fixed_note_length());
                        bool read_len = (fixed_len == 0u);
                        if (!read_len) {
                            u8 has_len = nm::view::SoundChannelView(channel).next_note_has_length();
                            read_len = (has_len != 0u);
                        }
                        if (read_len) {
                            u32 script2 = (u32)nm::view::SoundChannelView(channel).script();
                            nm::view::SoundChannelView(channel).next_note_has_length() = 0u;
                            nm::view::SoundChannelView(channel).script() = (s32)(script2 + 1u);
                            u8 lb0 = *P<u8>(script2);
                            if (lb0 < 0x80u) {
                                nm::view::SoundChannelView(channel).note_length() = (u16)lb0;
                            } else {
                                nm::view::SoundChannelView(channel).script() = (s32)(script2 + 2u);
                                nm::view::SoundChannelView(channel).note_length() = (u16)((u32)nm::view::AudioScriptByteView(script2).arg1() + (((u32)lb0 & 0x7Fu) << 8));
                            }
                        } else {
                            nm::view::SoundChannelView(channel).note_length() = fixed_len;
                        }

                        s32 delta_clock = (s32)((u32)static_cast<u16>(nm::view::SoundChannelView(channel).note_length()) << 8);
                        nm::view::SoundChannelView(channel).clock() = nm::view::SoundChannelView(channel).clock() + delta_clock;
                    }

                    s32 next_script = nm::view::SoundChannelView(channel).script();
                    if (next_script == 0) {
                        break;
                    }
                }

                // At the mark: skip the mark command, read the next note length and set note times.
                nm::view::SoundChannelView(channel).note_end() = nm::view::SoundChannelView(channel).clock();
                u32 script4 = (u32)nm::view::SoundChannelView(channel).script();
                if (script4 != 0u) {
                    u32 note_len = nm::view::PartByte23View(script4).b2();
                    u32 next_s = script4 + 3u;
                    if ((s32)note_len >= 0x80) {
                        next_s = script4 + 4u;
                        note_len = ((note_len & 0x7Fu) << 8) | (u32)nm::view::PartByte23View(script4).b3();
                    }
                    s32 clk2 = nm::view::SoundChannelView(channel).clock();
                    nm::view::SoundChannelView(channel).frames_played() = 0;
                    nm::view::SoundChannelView(channel).note_length() = (u16)note_len;
                    nm::view::SoundChannelView(channel).script() = (s32)next_s;
                    nm::view::SoundChannelView(channel).clock() = clk2 - (s32)(note_len << 8);
                }

                // Bring the level and bend tracks up to date for the new position.
                s32 clk3 = nm::view::SoundChannelView(channel).clock();
                nm::view::SoundChannelView(channel).note_start() = clk3;
                if (nm::view::SoundChannelView(channel).level_track() != 0) {
                    native::hfs_channel_level_track_step((s32)channel);
                }
                s32 bend = nm::view::SoundChannelView(channel).bend_track();
                if (bend != 0) {
                    native::agm_channel_bend_track_step((s32)channel);
                }
            }

            i += 1;
            channel += 0x13Cu;
            s32 more = i < nm::sound_channel_count();
            if (more == 0) {
                break;
            }
        } while (true);
    }

    native::aud_queue_sound_start(handle);
}

// func_8011D894 (load_tinted_menu_picture)
// Emit display-list commands that load a menu picture file as a tinted texture. Looks up
// the picture, greys its palette, sets the quad colours and the primitive colour for the
// tint, then loads the palette and pixels. Stores the width and height through arg3/arg4;
// returns 0 if the picture is missing.
s32 cfg_load_tinted_menu_picture(P<P<void>> display_list, s32 points, s32 file, P<s32> arg3, P<s32> arg4, u8 palette, u8 arg6, s32 tint) {
    u32 gfx = *P<u32>(display_list.a);
    const nm::PictureData pd = native::menu_text_picture_data_native(file & 0xFFFF);
    u32 pic = (u32)pd.picture;
    if (pic == 0u) {
        *P<u32>(display_list.a) = gfx;
        return 0;
    }

    // Render mode setup, palette greying and the tint colour.
    s32 pal_ptr = pd.palette;
    nm::view::GfxView(gfx)[0].w0() = (s32)0xFC5196A3u; nm::view::GfxView(gfx)[0].w1() = 0x112CFE7F;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xE3000C00u; nm::view::GfxView(gfx)[1].w1() = 0x00080000;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xE200001Cu; nm::view::GfxView(gfx)[2].w1() = 0x00504240;
    nm::view::GfxView(gfx)[3].w0() = (s32)0xFB000000u; nm::view::GfxView(gfx)[3].w1() = 0x000000FF;

    native::brc_palette_brightest_and_grey(pal_ptr, 0, 0.3333f);
    native::ui_set_quad_colour_from_table(points, static_cast<s32>((tint >= 0) ? tint : 4));

    u32 prim_rgb;
    switch (tint) {
    case 2:  prim_rgb = 0xF9F9F900u; break;
    case 3:  prim_rgb = 0x00DF9F00u; break;
    case 4:  prim_rgb = 0x6E00DF00u; break;
    case 6:  prim_rgb = 0xD6000600u; break;
    default: prim_rgb = 0xFF00FF00u; break;
    }

    // Palette load, then the pixel block load sized from the picture.
    s32 pixels = pd.pixels;
    nm::view::GfxView(gfx)[4].w0() = (s32)0xFA000000u; nm::view::GfxView(gfx)[4].w1() = (s32)((u32)arg6 | prim_rgb);
    nm::view::GfxView(gfx)[5].w0() = (s32)0xE3001001u; nm::view::GfxView(gfx)[5].w1() = 0x0000C000;
    nm::view::GfxView(gfx)[6].w0() = (s32)0xFD100000u; nm::view::GfxView(gfx)[6].w1() = ((s32)((u32)palette << 24) >> 19) + (s32)nm::addr::menu_tint_palettes;
    nm::view::GfxView(gfx)[7].w0() = (s32)0xE8000000u; nm::view::GfxView(gfx)[7].w1() = 0;
    nm::view::GfxView(gfx)[8].w0() = (s32)0xF5000100u; nm::view::GfxView(gfx)[8].w1() = 0x07000000;
    nm::view::GfxView(gfx)[9].w0() = (s32)0xE6000000u; nm::view::GfxView(gfx)[9].w1() = 0;
    nm::view::GfxView(gfx)[10].w0() = (s32)0xF0000000u; nm::view::GfxView(gfx)[10].w1() = 0x0703C000;
    nm::view::GfxView(gfx)[11].w0() = (s32)0xE7000000u; nm::view::GfxView(gfx)[11].w1() = 0;
    nm::view::GfxView(gfx)[12].w0() = (s32)0xFD700000u; nm::view::GfxView(gfx)[12].w1() = pixels;
    nm::view::GfxView(gfx)[13].w0() = (s32)0xF5700000u; nm::view::GfxView(gfx)[13].w1() = 0x07080200;
    nm::view::GfxView(gfx)[14].w0() = (s32)0xE6000000u; nm::view::GfxView(gfx)[14].w1() = 0;

    s32 w = nm::view::PictureFileView(pic).width();
    s32 h = nm::view::PictureFileView(pic).height();
    u32 dxt_div = (u32)w >> 4;
    s32 dxt_num = (dxt_div != 0u) ? ((s32)dxt_div + 0x7FF) : 0x800;
    s32 texels = (((w * h) + 3) >> 2) - 1;
    if (texels >= 0x800) {
        texels = 0x7FF;
    }
    s32 dxt = (dxt_div != 0u) ? (LIFT_DIV(dxt_num, (s32)dxt_div) & 0xFFF) : (dxt_num & 0xFFF);

    nm::view::GfxView(gfx)[15].w0() = (s32)0xF3000000u;
    nm::view::GfxView(gfx)[15].w1() = (s32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt);
    nm::view::GfxView(gfx)[16].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[16].w1() = 0;

    // Final tile settings and size, and the picture dimensions for the caller.
    s32 w2 = nm::view::PictureFileView(pic).width();
    nm::view::GfxView(gfx)[17].w0() = (s32)((((((w2 >> 1) + 7) >> 3) & 0x1FF) << 9) | 0xF5600000u);
    nm::view::GfxView(gfx)[17].w1() = 0x00080200;

    s32 w3 = nm::view::PictureFileView(pic).width();
    s32 h3 = nm::view::PictureFileView(pic).height();
    nm::view::GfxView(gfx)[18].w0() = (s32)0xF2000000u;
    nm::view::GfxView(gfx)[18].w1() = (s32)(((((w3 - 1) * 4) & 0xFFF) << 12) | (((h3 - 1) * 4) & 0xFFF));

    *arg3 = nm::view::PictureFileView(pic).width();
    *arg4 = nm::view::PictureFileView(pic).height();

    nm::view::GfxView(gfx)[19].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[19].w1() = 0;
    *P<u32>(display_list.a) = gfx + 0xA0u;
    return 1;
}

// func_8010838C (ai_plan_87_dive_from_ropes_outside)
// AI plan 87: dive from the ropes onto a target outside the ring. Both must be on the same
// side; step 1 walks along that side until lined up with the target, step 2 presses A with
// the stick toward the side once the AI is in the right area, and step 3 holds the plan
// while the dive situation (0x1A) lasts.
void cfg_ai_plan_87_dive_from_ropes_outside(void) {
    // Same side required; compare positions along that side's axis.
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 own_q = nm::view::AiRecordView(rec2).own_vector_quadrant();
    s32 tgt_q = nm::view::AiRecordView(rec2).target_vector_quadrant();
    if (own_q != tgt_q) {
        native::ai_set_plan(0);
        return;
    }

    f32 own_coord;
    f32 tgt_coord;
    if (own_q == 0 || own_q == 2) {
        own_coord = nm::ai_own_x();
        tgt_coord = nm::ai_target_x();
    } else if (own_q == 1 || own_q == 3) {
        own_coord = nm::ai_own_z();
        tgt_coord = nm::ai_target_z();
    } else {
        native::ai_set_plan(0);
        return;
    }

    f32 diff = own_coord - tgt_coord;
    f32 mag = native::misc_abs_float(diff);

    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(rec).plan_step();

    switch (plan_step) {
    // Step 0 just advances; step 1 walks along the ropes until within range.
    case 0:
        nm::view::AiRecordView(rec).plan_step() = 1;
        break;
    case 1: {
        u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 state = nm::view::WrestlerView(own).state();
        if (state != 1) {
            native::ai_set_plan(0);
        } else if ((f64)mag < nm::f64_30_5()) {
            nm::view::AiRecordView(rec).plan_step() = 2;
        } else {
            s32 oq2 = nm::view::AiRecordView(rec).own_vector_quadrant();
            if (oq2 == 0 || oq2 == 2) {
                if (tgt_coord < own_coord) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x200u;
                } else {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x100;
                }
            } else if (oq2 == 1 || oq2 == 3) {
                if (tgt_coord < own_coord) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x400u;
                } else {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x800;
                }
            } else {
            }
        }
        break;
    }
    case 2: {
        // Step 2: start the dive unless the target is unavailable or the AI is out of place.
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(tgt).flags_80() & 1u) != 0u) {
        } else if (nm::view::AiRecordView(rec).target_situation() == 0x30) {
            native::ai_set_plan(0);
        } else {
            u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(own).area_bits() & 2u) != 0u) {
                s32 tq2 = nm::view::AiRecordView(rec).target_vector_quadrant();
                nm::view::AiRecordView(rec).buttons_pressed() = (s16)0x8000u;
                u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)(tq2 * 2));
                s32 next_step = nm::view::AiRecordView(rec).plan_step() + 1;
                nm::view::AiRecordView(rec).plan_step() = next_step;
                nm::view::AiRecordView(rec).buttons_held() = stick;
            } else {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    // Step 3: keep the plan only while diving.
    case 3:
        if (nm::view::AiRecordView(rec).own_situation() != 0x1A) {
            native::ai_set_plan(0);
        }
        break;
    default:
        if (plan_step >= 2) {
        }
        break;
    }
}

// func_8012B680 (wrestler_state_184_dive_from_ladder_top)
// Wrestler state 184: preparing to dive from the top of a ladder. Phase 0 backs out if
// another wrestler is already in state 0xB8 or 0xBD, otherwise picks a move and plays the
// set-up animation; phase 1 waits for it to end, then (unless the ladder is flagged 0x4000)
// sets the move and changes to the dive state that matches it.
void cfg_wrestler_state_184_dive_from_ladder_top(P<void> step) {
    s32 state = 0;
    s32 slot_limit = nm_slot_count();

    // Stay attached to the ladder; nothing more this frame if that handled it.
    if (native::maf_attach_to_ladder(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a))) != 0) {
        return;
    }

    u32 rec2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(rec2).phase();
    // Phase 0: give way to another ladder action, or choose the dive move.
    if (phase == 0) {
        const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 i = 0;
        for (;;) {
            const auto other = wrestlers[i];
            if (other.superstar_s() != -1 && i != nm::view::StepContextView(step).slot()) {
                const s32 other_state = other.state();
                if (other_state == 0xB8 || other_state == 0xBD) {
                    native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0xB1);
                    return;
                }
            }
            i += 1;
            if (i >= slot_limit) {
                break;
            }
        }

        s32 move = native::gcf_pick_turnbuckle_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
        if (move != 0) {
            u32 rec4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(rec4).move_index() = (s16)move;
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x32C4, 6);
            u32 rec6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(rec6).phase() + 1;
            nm::view::WrestlerView(rec6).phase() = next_phase;
        } else {
            native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0xB1);
        }
    } else if (phase == 1) {
        // Phase 1: at the end of the set-up, launch the dive state for the chosen move.
        s32 lt2 = nm::view::WrestlerView(rec2).anim_frames_left() < 2;
        if (lt2 != 0) {
            s32 ladder = nm::view::WrestlerView(rec2).ladder();
            u16 obj_flags = nm::view::MatchObjectView(nm::addr::match_objects + (u32)(ladder * 0xB4)).flags();
            if ((obj_flags & 0x4000u) != 0u) {
                nm::view::WrestlerView(rec2).phase() = 2;
            } else {
                s32 move2 = native::gcf_pick_turnbuckle_move((s32)rec2, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
                u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 slot2 = nm::view::StepContextView(step).slot();
                if (move2 == 0) {
                    move2 = nm::view::WrestlerView(w).move_index();
                }
                native::gameplay_wrestler_set_move((s32)w, slot2, move2);
                u32 rec7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u16 move_idx = static_cast<u16>(nm::view::WrestlerView(rec7).move_index());
                s32 idx = (s32)(s16)(move_idx - 0x100u);
                if ((u32)idx < 0x19u) {
                    switch (idx) {
                    case 0:
                    case 1:  state = 0x79; break;
                    case 5:
                    case 6:  state = 0x7B; break;
                    case 7:
                    case 8:  state = 0x7A; break;
                    case 23: state = 0x7C; break;
                    case 24: state = 0x7D; break;
                    default: break;
                    }
                }
                native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), state);
            }
        }
    } else {
    }
}

// func_800EA1E4 (wrestler_state_106_strike_countered_man)
// Wrestler state 106: the man whose strike was countered. He slides into place with the
// caught animation, then waits for the attacker's choice: holding the matching button (A
// against move 0xB7, B against 0xB8) reverses it, as does the attacker running out of time.
// A reversal starts move 0xB6 with paired states 0x69/0x6A; otherwise he plays the
// receiving animation of the attacker's move to its end.
void cfg_wrestler_state_106_strike_countered_man(P<void> step) {
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0, 0);

    u32 phase = static_cast<u32>(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase());
    if (phase >= 5u) {
        return;
    }

    // Helper: step a wrestler to the next phase.
    auto advance_phase = [&](u32 w) {
        s32 next_phase = nm::view::WrestlerView(w).phase() + 1;
        nm::view::WrestlerView(w).phase() = next_phase;
    };

    switch (phase) {
    case 0:
        // Phases 0-1: placement slide with the caught animation.
        native::glc2_start_placement_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x2E71, 2);
        advance_phase(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        [[fallthrough]];
    case 1:
        if (native::chs_step_timed_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0) != 0) {
            advance_phase(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        }
        break;
    case 2: {
        // Phase 2: once the attacker has chosen, check for a correctly guessed button.
        u32 tgt3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        u16 tbf = nm::view::WrestlerView(tgt3).break_flags();
        if ((tbf & 2u) != 0u) {
            if ((tbf & 0x10u) == 0u) {
                u16 held = nm::view::StepContextView(step).controls_held();
                u16 hc = held & 0xC000u;
                if (hc != 0u && hc != 0xC000u) {
                    if ((held & 0x8000u) != 0u && nm::view::WrestlerView(tgt3).move_index() == 0xB7) {
                        u32 rec6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                        nm::view::WrestlerView(rec6).break_flags() = (u16)(nm::view::WrestlerView(rec6).break_flags() | 8u);
                    }
                    if ((nm::view::StepContextView(step).controls_held() & 0x4000u) != 0u && *P<s16>(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a) + 0x308) == 0xB8) {
                        u32 rec7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                        nm::view::WrestlerView(rec7).break_flags() = (u16)(nm::view::WrestlerView(rec7).break_flags() | 8u);
                    }
                }
            }
            u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 bf_bit3 = nm::view::WrestlerView(w).break_flags() & 8;
            if (bf_bit3 == 0) {
                advance_phase(w);
                break;
            }
        }

        // Reversal: attacker timed out or the guess was right.
        s32 tbf_bit2 = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).break_flags() & 4;
        bool countered = (tbf_bit2 != 0);
        if (!countered) {
            u32 rec12 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 bf_bit3 = nm::view::WrestlerView(rec12).break_flags() & 8;
            countered = (bf_bit3 != 0);
        }
        if (countered) {
            u32 rec8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::gameplay_wrestler_set_move((s32)rec8, (s32)nm::view::WrestlerView(rec8).slot(), 0xB6);
            u32 rec9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u32 tgt6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::awa_set_pair_states((s32)rec9, 0x69, (s32)tgt6, 0x6A);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 3u;
            u32 tgt7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(tgt7).phase() = 3;
        }
        break;
    }
    case 3: {
        // Phases 3 and 4: play the receiving side of the attacker's move and wait for its end.
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 1);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 2);
        advance_phase(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        break;
    }
    case 4:
        native::maf_on_animation_ending((s32)step.a, 0x1A00);
        break;
    }
}

// func_80129438 (draw_move_slot_details)
// Draw the detail cells of one move slot row in the move editor: an optional mark, the
// slot number, the slot name, then on the second line the move icon and damage grade, the
// KO and blood markers and the chosen move's number and name.
void cfg_draw_move_slot_details(P<s32> arg0, P<void> menu_row, s32 arg2, s32 arg3, s32 arg4, s32 arg5) {
    u32 dl = static_cast<u32>(*arg0);

    // Look up the slot's moveset entry, its move record and the KO/blood bits.
    u32 style = static_cast<u32>(P<void>(nm::view::MenuRowView(menu_row).style()).a);
    s32 slot_idx = arg3 & 0xFF;
    u32 entry_addr = (u32)(slot_idx * 2) + (u32)nm::edited_moveset();
    s32 entry_word = *P<u16>(entry_addr);
    s32 style_pts = nm::view::PairWordView(style).second();

    s32 move_rec = native::wrs_slot_choice_move_record(slot_idx, entry_word & 0xFFF);
    s32 ko_blood = 0x1E80;
    if (native::wrs_slot_choice_animation(slot_idx, -1) != 0 && native::tfs_slot_ko_blood_bits(slot_idx) != 0) {
        ko_blood = nm::view::PairWordView(move_rec).second() & 0x1E80;
    }

    s32 grade_text;
    s32 icon_text;
    // Text for the grade and icon cells (a fixed label for special rows).
    if ((nm::view::MenuRowView(menu_row).kind_data() & 0x8000u) != 0u && nm::view::MenuRowView(menu_row).slide_offset() == 0) {
        grade_text = (s32)nm::addr::move_slot_pow_text;
        icon_text = 0;
    } else {
        icon_text = native::ui_move_icon_string(move_rec);
        grade_text = nm_arg<s32>(native::sls_move_damage_grade((s32)*P<s8>(move_rec)));
    }

    // First line: mark, slot number and slot name.
    if ((arg5 & 1) != 0 && (entry_word & 0x8000) != 0) {
        native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts + 0x28), 1, (s32)nm::addr::hud_panels_f64_1_over_60, 8, arg4 + 0xC, arg5 | 0x100);
    }

    s32 base_flags = arg5 | 0x30;
    if (arg2 != 0) {
        native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts), 1, arg2 | 0x40000000, 0x18, arg4, base_flags);
    }

    s32 slot_name = native::qcs_move_choice_name(slot_idx, -1);
    native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts + 8), 3, slot_name, 0x140, arg4, base_flags | 0x30);

    // Second line: icon, grade, KO and blood markers, then the move number and name.
    s32 row2_y = arg4 + 0xC;
    native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts + 0x50), 1, icon_text, 8, row2_y, base_flags);
    native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts + 0x38), 1, grade_text, 8, row2_y, base_flags);

    if ((nm::view::MenuRowView(menu_row).kind_data() & 0x8000u) == 0u || nm::view::MenuRowView(menu_row).slide_offset() != 0) {
        s32 txt_ko = (ko_blood == 0) ? (s32)nm::addr::rule_label_ko : 0;
        s32 flags_ko = base_flags | (((-(s32)((entry_word & 0x2000) == 0)) & 0x500) | 0x400);
        native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts + 0x40), 1, txt_ko, 8, row2_y, flags_ko);

        s32 txt_blood = (ko_blood == 0) ? (s32)nm::addr::hud_panels_f64_1_over_60_2 : 0;
        s32 flags_blood = base_flags | (((-(s32)((entry_word & 0x4000) == 0)) & 0x500) | 0x100);
        native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts + 0x48), 1, txt_blood, 8, row2_y, flags_blood);
    }

    s32 choice_id = entry_word & 0xFFF;
    native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts + 0x28), 1, choice_id | 0x40000000, 0x18, row2_y, base_flags);

    s32 choice_name = native::qcs_move_choice_name(slot_idx, choice_id);
    native::caa_draw_move_row_cell_text_dl(dl, P<s16>(style_pts + 0x30), 1, choice_name, 0x100, row2_y, base_flags | 0x700);

    *arg0 = static_cast<s32>(dl);
}

// func_8012C794 (step_preview_animation)
// Advance the animation state of one preview actor in the editor. Each call handles one
// state: loading the first or second preview animation in stages, requesting playback,
// choosing between the standing and reaction endings, and returning to the standing pose.
// Unlisted states just raise the animation change flag.
void cfg_step_preview_animation(P<void> editor, s32 actor) {
    // Helpers: actor record address, change flag, and state change with flag.
    auto actor_addr = [&]() -> u32 {
        return (u32)(actor * 0x318) + (u32)static_cast<s32>(nm::view::EditorStateView(editor).actors());
    };
    auto set_anim_change_bit1 = [&]() {
        u32 sa = actor_addr();
        nm::view::SceneActorView(sa).anim_change() = (u16)(static_cast<u16>(nm::view::SceneActorView(sa).anim_change()) | 1u);
    };
    auto set_state_and_flag = [&](s16 next_state) {
        *P<s16>(nm::addr::preview_anim_states + (u32)(actor * 2)) = next_state;
        set_anim_change_bit1();
    };

    s16 anim_state = *P<s16>(nm::addr::preview_anim_states + (u32)(actor * 2));
    switch (anim_state) {
    // States 1-7 and 24: load and play the first preview animation, then pick an ending.
    case 1:
        *P<s16>(actor_addr() + 0x2FEu) = (s16)(nm::preview_anim_base() + (actor + 0x3322));
        set_state_and_flag(2);
        return;
    case 2: {
        s16 h = nm::ref<s16>(nm::addr::f64_100_16);
        if (h == -1) {
            s16 ns = ((native::glc_preview_move_reaction((s32)editor.a, actor) & 0xFF) != 0) ? 0x13 : 0x12;
            set_state_and_flag(ns);
        } else {
            *P<s16>(actor_addr() + 0x2FEu) = (s16)(h + (actor + 0x3322));
            set_state_and_flag(4);
        }
        return;
    }
    case 4:
        set_state_and_flag(5);
        return;
    case 5:
        set_state_and_flag(6);
        return;
    case 6: {
        u32 sa = actor_addr();
        nm::view::SceneActorView(sa).wanted_animation() = (s16)(nm::ref<u16>(nm::addr::f64_100_16) + (actor + 0x3324));
        *P<s16>(nm::addr::preview_anim_states + (u32)(actor * 2)) = 7;
        nm::view::SceneActorView(sa).anim_change() = 0;
        return;
    }
    case 7:
    case 24: {
        s16 ns = ((native::glc_preview_move_reaction((s32)editor.a, actor) & 0xFF) != 0) ? 0x13 : 0x12;
        set_state_and_flag(ns);
        return;
    }
    // States 13-17 and 27: the same sequence for the second animation.
    case 13: {
        s16 h = nm::preview_move_second_anim_base();
        if (h == -1) {
            s16 ns = ((native::glc_preview_move_reaction((s32)editor.a, actor) & 0xFF) != 0) ? 0x15 : 0x14;
            set_state_and_flag(ns);
        } else {
            *P<s16>(actor_addr() + 0x2FEu) = (s16)(h + (actor + 0x3322));
            set_state_and_flag(0xE);
        }
        return;
    }
    case 14:
        set_state_and_flag(0xF);
        return;
    case 15:
        set_state_and_flag(0x10);
        return;
    case 16: {
        u32 sa = actor_addr();
        nm::view::SceneActorView(sa).wanted_animation() = (s16)(nm::ref<u16>(nm::addr::preview_move_second_anim_base) + (actor + 0x3324));
        *P<s16>(nm::addr::preview_anim_states + (u32)(actor * 2)) = 0x11;
        nm::view::SceneActorView(sa).anim_change() = 0;
        return;
    }
    case 17:
    case 27: {
        s16 ns = ((native::glc_preview_move_reaction((s32)editor.a, actor) & 0xFF) != 0) ? 0x15 : 0x14;
        set_state_and_flag(ns);
        return;
    }
    // States 18-23: return to the standing animation or clear the request.
    case 18: {
        s16 stand_file = (s16)native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        u32 sa = actor_addr();
        nm::view::SceneActorView(sa).wanted_animation() = stand_file;
        nm::view::SceneActorView(sa).anim_change() = (u16)(static_cast<u16>(nm::view::SceneActorView(sa).anim_change()) | 2u);
        set_state_and_flag(0x13);
        return;
    }
    case 20: {
        s16 stand_file = (s16)native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        u32 sa = actor_addr();
        nm::view::SceneActorView(sa).wanted_animation() = stand_file;
        nm::view::SceneActorView(sa).anim_change() = (u16)(static_cast<u16>(nm::view::SceneActorView(sa).anim_change()) | 2u);
        set_state_and_flag(0x15);
        return;
    }
    case 19:
    case 21:
        *P<s16>(actor_addr() + 0x300u) = 0;
        return;
    case 22:
        *P<s16>(actor_addr() + 0x2FEu) = 0x3113;
        set_state_and_flag(0x17);
        return;
    case 23: {
        s16 stand_file = (s16)native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        *P<s16>(actor_addr() + 0x2FEu) = stand_file;
        set_state_and_flag(0x13);
        return;
    }
    // State 25 and the default.
    case 25:
        *P<s16>(actor_addr() + 0x2FEu) = (s16)(nm::preview_anim_base() + (actor + 0x3324));
        set_state_and_flag(0x1A);
        return;
    default:
        set_anim_change_bit1();
        return;
    }
}

} // namespace native
