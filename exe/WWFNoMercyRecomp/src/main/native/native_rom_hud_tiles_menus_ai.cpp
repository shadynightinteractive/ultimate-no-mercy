// Native C++ Batch 90: HUD/tiles/texture drawing, menu/editor/tournament pages,
// wrestler combat states, AI estimation/plans, and audio synth/FX.
// 80 clean native C++ overrides (prefix: htm_).

// Groups in this file: display-list helpers that load textures and draw tiled / tinted /
// waving pictures; match HUD panels, counters and pop-up messages; front-end and editor
// pages (options, parts, moves, weapons, gallery, select info); wrestler state steps for
// dives, ladders and cage walls; CPU estimates and dive plans; and the audio effect
// (reverb) constructors and pull routines.
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_roster.h"
#include "native_belts.h"
#include "nm_career_ui.h"
#include "nm_groups_ui.h"
#include "native_weapons.h"
#include "native_logic_settings.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_name_art.h"

bool arcade_arena_is_favorite_native(int32_t choice);
namespace game {
void free_rumble_final_hud(void);
}
namespace native {
bool arena_page_is_arena_level();
s32 arena_page_selected_choice();
}

#include <cmath>
#include <cstdint>
#include <cstring>

#ifndef LIFT_BASES_FIXED
extern LiftBases lift_bases;
#endif

extern "C" {
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);

void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_800326EC(uint8_t* rdram, recomp_context* ctx); // envmixer_rate
void func_800E0D20(uint8_t* rdram, recomp_context* ctx); // draw_rumble_entrant_count
void func_800E2B44(uint8_t* rdram, recomp_context* ctx); // load_rules_preset
void func_800EC484(uint8_t* rdram, recomp_context* ctx); // turn_to_nearest_wrestler
void func_800F03F0(uint8_t* rdram, recomp_context* ctx); // run_cpu_step
void func_80132940(uint8_t* rdram, recomp_context* ctx); // remap_buttons_by_layout
}

int32_t arcade_choice_picked_native();
bool arcade_choice_has_nameplate_native(int32_t a);
uint32_t arcade_choice_nameplate_file0_native(int32_t a);

namespace native {

// Signed division that mirrors the MIPS result for a zero divisor instead of trapping.
static inline s32 htm_div(s32 a, s32 b) {
    if (b == 0) return a < 0 ? 1 : -1;
    return (s32)((s64)a / (s64)b);
}

// Raw bit pattern of a float, for passing floats through integer argument slots.
static inline s32 htm_f32_bits(f32 v) {
    s32 bits;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

// Appends one two-word display-list command at `gfx` and advances the cursor.
static inline void htm_emit_gfx(u32& gfx, u32 w0, u32 w1) {
    nm::view::GfxView(gfx).w0() = (s32)w0;
    nm::view::GfxView(gfx).w1() = (s32)w1;
    gfx += 8;
}

// func_80114674 (draw_intro_scrolling_bands)
// Draws the intro's scrolling band layer from picture file 0xEA in up to three sections,
// each active for its own range of layer frames (before 0xA0, 0x60-0x153, from 0x114).
void htm_draw_intro_scrolling_bands(P<P<void>> list, P<void> layer) {
    if (native::htm_load_picture_file_texture(list, 0xEA) != 0) {
        u32 gfx = *P<u32>(list.a);
        htm_emit_gfx(gfx, 0xDE000000u, 0x000F3780u);
        htm_emit_gfx(gfx, 0xDE000000u, 0x000F3748u);
        htm_emit_gfx(gfx, 0xFA000000u, 0x00000080u);
        htm_emit_gfx(gfx, 0xFB000000u, 0x00000000u);

        s32 lf = (s32)nm::view::IntroLayerView(layer).frame();
        // First section: the opening frames.
        if (lf < 0xA0) {
            htm_emit_gfx(gfx, 0x02180000u, 0x04B00000u);
            htm_emit_gfx(gfx, 0x02180002u, 0x07800000u);
            htm_emit_gfx(gfx, 0x02180004u, 0x04B003C0u);
            htm_emit_gfx(gfx, 0x02180006u, 0x078003C0u);
            s32 f2 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140000u, (u32)((f2 - 0x60) << 0x15));
            s32 f3 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140002u, (u32)((f3 + 0x54) << 0x15));
            s32 f4 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140004u, (u32)(((f4 - 0x60) << 0x15) | 0x800));
            s32 f5 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140006u, (u32)(((f5 + 0x54) << 0x15) | 0x800));
            htm_emit_gfx(gfx, 0x07000206u, 0x00000604u);
        }
        // Middle section.
        if ((u32)((u16)static_cast<u16>(nm::view::IntroLayerView(layer).frame()) - 0x60u) < 0xF4u) {
            htm_emit_gfx(gfx, 0x02180000u, 0x02580000u);
            htm_emit_gfx(gfx, 0x02180002u, 0x03E80000u);
            htm_emit_gfx(gfx, 0x02180004u, 0x025803C0u);
            htm_emit_gfx(gfx, 0x02180006u, 0x03E803C0u);
            s32 f6 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140000u, (u32)((f6 - 0x114) << 0x15));
            s32 f7 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140002u, (u32)((f7 - 0x60) << 0x15));
            s32 f8 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140004u, (u32)(((f8 - 0x114) << 0x15) | 0x800));
            s32 f9 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140006u, (u32)(((f9 - 0x60) << 0x15) | 0x800));
            htm_emit_gfx(gfx, 0x07000206u, 0x00000604u);
        }
        // Last section.
        if (nm::view::IntroLayerView(layer).frame() >= 0x114) {
            htm_emit_gfx(gfx, 0x02180000u, 0x00000000u);
            htm_emit_gfx(gfx, 0x02180002u, 0x01900000u);
            htm_emit_gfx(gfx, 0x02180004u, 0x000003C0u);
            htm_emit_gfx(gfx, 0x02180006u, 0x019003C0u);
            s32 f10 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140000u, (u32)((f10 - 0x178) << 0x15));
            s32 f11 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140002u, (u32)((f11 - 0x114) << 0x15));
            s32 f12 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140004u, (u32)(((f12 - 0x178) << 0x15) | 0x800));
            s32 f13 = (s32)nm::view::IntroLayerView(layer).frame();
            htm_emit_gfx(gfx, 0x02140006u, (u32)(((f13 - 0x114) << 0x15) | 0x800));
            htm_emit_gfx(gfx, 0x07000206u, 0x00000604u);
        }
        *list = P<void>(gfx);
    }
}

// Host-parameter mirror of htm_draw_label_quad.
static s32 htm_draw_label_quad_dl(u32& dl, s32 points, P<void> picture, s32 wx0, s32 wx1, s32 wy0, s32 wy1, s32 corner_mode, s32 lit) {
    s32 growth = 0;
    u32 gfx = dl;
    s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::GfxView(gfx).w0() = 0x01004008;
    nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx_cur);

    s32 first_idx = ((s32)(s8)corner_mode != 1) ? 2 : 0;
    if (lit == 0) {
        growth = 0;
    } else if (lit == 1) {
        growth = 2;
    }

    f64 d3 = nm::f64_3_3();
    s16 px[2], py[2];
    u16 ps[2], pt[2];
    for (s32 k = 0; k < 2; ++k) {
        u32 paddr = (u32)(points + (first_idx + k) * 8);
        s32 sx = (s32)nm::view::VertexView(paddr).x();
        s32 sy = (s32)nm::view::VertexView(paddr).y();
        f64 gd = (f64)growth;
        if (k == 0) {
            px[0] = (s16)LIFT_TRUNC_W_D((f64)sx - gd * d3);
            py[0] = (s16)LIFT_TRUNC_W_D((f64)sy - gd);
        } else {
            px[1] = (s16)LIFT_TRUNC_W_D((f64)sx + gd * d3);
            py[1] = (s16)LIFT_TRUNC_W_D((f64)sy + gd);
        }
        ps[k] = static_cast<u16>(nm::view::VertexView(paddr).z());
        pt[k] = nm::view::VertexView(paddr).flag();
    }

    s32 vtx_cur2 = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = vtx_cur2 + 0x10;

    s32 x0 = (s32)px[0] + wx0;
    s32 y0 = (s32)py[0] + wy0;
    s32 x1 = (s32)px[1] + wx1;
    s32 y1 = (s32)py[1] + wy1;
    s32 s0, t0, s1, t1;
    if (picture.a != 0) {
        s0 = 0;
        t0 = 0;
        s1 = (s32)nm::view::PictureFileView(picture).width();
        t1 = (s32)nm::view::PictureFileView(picture).height();
    } else {
        s0 = (s32)(s16)ps[0] >> 5;
        t0 = (s32)(s16)pt[0] >> 5;
        s1 = (s32)(s16)ps[1] >> 5;
        t1 = (s32)(s16)pt[1] >> 5;
    }

    native::awa_fill_quad_vertices(vtx_cur2, x0, y0, x1, y1, s0, t0, s1, t1);
    nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
    dl = gfx + 8u;
    return picture.a != 0;
}

// func_8011C5D4 (draw_label_quad)
// Draws a label quad through four style points: sets its colour by the lit state, emits
// the vertices (with texture coordinates when `picture` is given) and returns whether a
// picture was used.
s32 htm_draw_label_quad(P<P<s32>> display_list, s32 points, P<void> picture, P<void> wobble_x, P<void> wobble_y, s32 corner_mode, s32 lit) {
    u32 dl = *P<u32>(display_list.a);
    s32 res = htm_draw_label_quad_dl(dl, points, picture,
                                     nm::view::Span2iView(wobble_x).start(),
                                     nm::view::Span2iView(wobble_x).end(),
                                     nm::view::Span2iView(wobble_y).start(),
                                     nm::view::Span2iView(wobble_y).end(),
                                     corner_mode, lit);
    *display_list = P<s32>(dl);
    return res;
}

// func_8013A2F0 (dive_lands_on_man)
// Resolves a dive landing on `man`. Dives onto men already in a move or catch are passed
// on or ignored; otherwise the victim drops what he holds, takes the diver's move, and is
// put into the reaction state for his situation (on a ladder, seated, on the apron,
// standing, lying, or part of a pile).
void htm_dive_lands_on_man(P<void> diver, P<void> man) {
    s32 count = nm_slot_count();
    nm::view::WrestlerView(diver).timed_flag() = 0;
    s32 state = nm::view::WrestlerView(man).state();
    // Victim states that absorb or redirect the dive.
    switch (state) {
    case 0x44:
    case 0x48:
    case 0x4A:
        nm::view::WrestlerView(man).break_flags() = (u16)(nm::view::WrestlerView(man).break_flags() | 0x10u);
        return;
    case 0x45:
    case 0x49:
    case 0x4B: {
        auto target = nm::view::WrestlerView(nm::addr::wrestler_records)[nm::view::WrestlerView(man).target_slot()];
        target.break_flags() = (u16)(target.break_flags() | 0x10u);
        return;
    }
    default:
        break;
    }

    s32 mslot = (s32)nm::view::WrestlerView(man).slot();
    nm::view::WrestlerView(man).link_slot() = (s32)nm::view::WrestlerView(diver).slot();
    if (nm::view::WrestlerView(diver).partner_slot_c() != mslot) {
        nm::view::WrestlerView(man).target_slot() = (s32)nm::view::WrestlerView(diver).slot();
    }
    // The dive connects: release held object and copy the move to the victim.
    native::cfg_release_held_object((s32)man.a, 0);
    native::wh_copy_move_to_other((s32)diver.a, (s32)man.a);

    if (nm::view::WrestlerView(diver).dive_flags() & 0x80u) {
        s32 scale = (s32)nm::view::WrestlerView(man).move_damage_scale();
        f64 res = (f64)scale * nm::f64_1p25_7();
        nm::view::WrestlerView(man).move_damage_scale() = (s8)LIFT_TRUNC_W_D(res);
    }
    // Special situations: on a ladder, in the corner, on the apron.
    if (nm::view::WrestlerView(man).area_bits() & 8u) {
        native::wh_change_state_letting_go((s32)man.a, 0xB2);
        nm::view::WrestlerView(man).state_counter() = (u16)(nm::view::WrestlerView(man).state_counter() | 3u);
        return;
    }
    if (nm::view::WrestlerView(man).flags_80() & 8u) {
        native::wh_change_state((s32)man.a, 0x63);
        return;
    }

    nm::view::WrestlerView(man).reversal_flags() = 0x800;
    nm::view::WrestlerView(man).hit_flags() = 0;
    native::gam_mark_dive_from_behind((s32)diver.a, (s32)man.a, 0);
    if (nm::view::WrestlerView(man).flags_8a() & 2u) {
        nm::view::WrestlerView(man).hit_flags() = nm::view::WrestlerView(man).hit_flags() | 0x02000000;
    }
    if (nm::view::WrestlerView(man).state() == 0x1B) {
        native::crowd_add_to_spirit((s32)man.a, -0xA);
    }
    if (nm::view::WrestlerView(man).area_bits() & 2u) {
        native::wh_change_state_letting_go((s32)man.a, 0x70);
        return;
    }
    s32 st2 = nm::view::WrestlerView(man).state();
    // Victim is part of a two-man state: find the other man.
    if (st2 == 0x81) {
        nm::view::WrestlerView(man).break_flags() = (u16)(nm::view::WrestlerView(man).break_flags() | 4u);
        return;
    }
    if (st2 == 0x82) {
        nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 i = 0;
        while (wrestlers[i].state() != 0x81) {
            ++i;
            if (i >= count) {
                return;
            }
        }
        auto other = wrestlers[i];
        u16 f8a = other.flags_8a();
        if (nm::view::WrestlerView(man).flags_8a() & 2u) {
            f8a = (u16)(f8a | 2u);
        } else {
            f8a = (u16)(f8a & 0xFFFDu);
        }
        other.flags_8a() = f8a;
        other.break_flags() = (u16)(other.break_flags() | 0x10u);
        nm::view::WrestlerView(man).target_slot() = i;
        nm::view::WrestlerView(man).partner_slot() = (s32)nm::view::WrestlerView(diver).slot();
        return;
    }
    // By posture: standing, sitting or lying reactions.
    if (nm::view::WrestlerView(man).posture() & 1u) {
        s32 hf = nm::view::WrestlerView(man).hit_flags() | 4;
        nm::view::WrestlerView(man).reversal_flags() = nm::view::WrestlerView(man).reversal_flags() & ~0x800;
        if (nm::view::WrestlerView(man).flags_8a() & 1u) {
            hf |= 0x02000000;
        } else {
            hf &= 0xFDFFFFFF;
        }
        nm::view::WrestlerView(man).hit_flags() = hf;
    }
    if (nm::view::WrestlerView(man).posture() & 8u) {
        nm::view::WrestlerView(man).reversal_flags() = nm::view::WrestlerView(man).reversal_flags() & ~0x800;
        nm::view::WrestlerView(man).hit_flags() = nm::view::WrestlerView(man).hit_flags() | 2;
    }
    if (nm::view::WrestlerView(man).posture() & 0x10u) {
        native::wh_change_state((s32)man.a, 0x70);
        nm::view::WrestlerView(man).state_counter() = (u16)(nm::view::WrestlerView(man).state_counter() | 1u);
        return;
    }
    if (native::gam_roll_move_aftermath((s32)diver.a, (s32)diver.a, (s32)man.a, 0) == 0) {
        native::wh_change_state_letting_go((s32)man.a, 0x2D);
    }
}

// func_8000EE30 (write_part_texture_commands_prim)
// Writes the texture-load and primitive commands for a model part into its command
// buffer: palette, texture block (4-bit or 8-bit), tile size and, for small parts, the
// geometry call with either triangle or quad setup.
void htm_write_part_texture_commands_prim(P<void> part, s32 arg1) {
    u32 pic = static_cast<u32>(nm::view::ModelPartView(part).picture());
    u32 gfx = static_cast<u32>(nm::view::ModelPartView(part).commands());
    s32 cm_s = (s32)nm::view::PartTexInfoView(pic).format();
    s32 cm_t = (s32)nm::view::PartTexInfoView(pic).depth();
    s32 mask_s = (s32)nm::view::PartTexInfoView(pic).width();
    s32 mask_t = (s32)nm::view::PartTexInfoView(pic).height();

    nm::view::ModelPartView(part).texture_width() = (s16)(1 << (mask_s & 31));
    nm::view::ModelPartView(part).texture_height() = (s16)(1 << (mask_t & 31));

    if (nm::view::ModelPartView(part).points() != 0 && nm::view::ModelPartView(part).point_count() < 9) {
        s32 fp = (s32)nm::view::ModelPartView(part).first_point();
        s32 pc = (s32)nm::view::ModelPartView(part).point_count();
        htm_emit_gfx(gfx, (u32)(((fp * 2) & 0xFFFF) | 0x03000000), (u32)(((fp + pc) * 2) & 0xFFFF));
    }

    htm_emit_gfx(gfx, 0xE200001Cu, 0x00504240u);
    htm_emit_gfx(gfx, 0xFA000000u, (u32)((arg1 & 0xFF) | 0x08080800));
    htm_emit_gfx(gfx, 0xFCFFB3FFu, 0xFF65FEFFu);
    htm_emit_gfx(gfx, 0xE3000A01u, 0x00000000u);
    htm_emit_gfx(gfx, 0xE3001001u, 0x00008000u);
    htm_emit_gfx(gfx, 0xFD100000u, (u32)(nm::view::ModelPartView(part).palette() - 0x80000000u));
    htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
    htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xFD500000u, static_cast<u32>(nm::view::ModelPartView(part).picture()) - 0x80000000u + 0x8u);
    u32 tile_w1 = (u32)(((cm_t & 3) << 18) | ((mask_t & 0xF) << 14) | ((cm_s & 3) << 8) | ((mask_s & 0xF) << 4));
    htm_emit_gfx(gfx, 0xF5500000u, tile_w1 | 0x07000000u);
    htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

    s32 tw = (s32)nm::view::ModelPartView(part).texture_width();
    s32 th = (s32)nm::view::ModelPartView(part).texture_height();
    s32 tw_q = (tw < 0 ? tw + 15 : tw) >> 4;
    s32 dxt_num = (tw_q > 0) ? (tw_q + 0x7FF) : 0x800;
    s32 texels = ((tw * th + 3) >> 2) - 1;
    if (texels >= 0x800) texels = 0x7FF;
    s32 dxt = (tw_q > 0) ? ((dxt_num / tw_q) & 0xFFF) : (dxt_num & 0xFFF);
    htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);

    s32 tw3 = (s32)nm::view::ModelPartView(part).texture_width();
    u32 line = (u32)((((tw3 >> 1) + 7) >> 3) & 0x1FF);
    htm_emit_gfx(gfx, (line << 9) | 0xF5400000u, tile_w1);

    s32 tw4 = (s32)nm::view::ModelPartView(part).texture_width();
    s32 th4 = (s32)nm::view::ModelPartView(part).texture_height();
    htm_emit_gfx(gfx, 0xF2000000u, (u32)(((((tw4 - 1) * 4) & 0xFFF) << 12) | (((th4 - 1) * 4) & 0xFFF)));

    s32 tri = nm::view::ModelPartView(part).triangle_commands();
    if (tri != 0) {
        htm_emit_gfx(gfx, 0xDE010000u, (u32)tri - 0x80000000u);
    } else {
        htm_emit_gfx(gfx, 0xDF000000u, 0x00000000u);
    }
}

// func_80118070 (draw_frame_picture)
// Draws a framed picture (file 0x4483) as a set of textured quads positioned from the
// frame entry, one per piece.
void htm_draw_frame_picture(P<P<s32>> display_list, P<void> frame_entry) {
    u32 gfx = *P<u32>(display_list.a);
    u32 rec = nm::view::PairWordView(frame_entry.a).second_u();
    htm_emit_gfx(gfx, 0xFC5196A3u, 0x112CFE7Fu);
    htm_emit_gfx(gfx, 0xE200001Cu, 0x0F0A4000u);
    htm_emit_gfx(gfx, 0xE3001001u, 0x00008000u);

    s32 count = *P<s32>(frame_entry.a);
    for (s32 i = 0; i < count; ++i) {
        const nm::PictureData pd = native::menu_text_picture_data_native(0x4483);
        if (pd.picture != 0) {
            htm_emit_gfx(gfx, 0xFD100000u, (u32)pd.palette);
            htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
            htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
            htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0xFD500000u, (u32)pd.pixels);
            htm_emit_gfx(gfx, 0xF5500000u, 0x07080200u);
            htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0xF3000000u, 0x0703F800u);
            htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0xF5400200u, 0x00080200u);
            htm_emit_gfx(gfx, 0xF2000000u, 0x0003C03Cu);
            htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0x01004008u, nm::addr::menu_frame_quad_vertices);
            for (s32 v = 0; v < 4; ++v) {
                s32 vx = (s32)*P<s16>(rec + (u32)(v * 8));
                s32 vy = (s32)*P<s16>(rec + (u32)(v * 8 + 2));
                htm_emit_gfx(gfx, 0x02180000u + (u32)(v * 2), (((u32)(vy << 18) >> 16) | (u32)(vx << 18)));
            }
            for (s32 v = 0; v < 4; ++v) {
                s32 vs = (s32)*P<s16>(rec + (u32)(v * 8 + 4));
                s32 vt = (s32)*P<s16>(rec + (u32)(v * 8 + 6));
                htm_emit_gfx(gfx, 0x02140000u + (u32)(v * 2), (((u32)(vt << 21) >> 16) | (u32)(vs << 21)));
            }
            htm_emit_gfx(gfx, 0x07000206u, 0x00000604u);
        }
        rec += 0x20u;
    }
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
    *display_list = P<s32>(gfx);
}

// func_80023AC4 (write_textured_quad)
// Writes a self-contained textured quad into `commands`: texture load for the picture,
// render state, the vertex load and two triangles.
void htm_write_textured_quad(P<void> texture, P<void> commands, s32 vertices) {
    u32 gfx = commands.a;
    u32 pic = static_cast<u32>(nm::view::PictureHandleView(texture.a).picture());
    s32 cm_s = (s32)nm::view::PartTexInfoView(pic).format();
    s32 cm_t = (s32)nm::view::PartTexInfoView(pic).depth();
    s32 mask_s = (s32)nm::view::PartTexInfoView(pic).width();
    s32 mask_t = (s32)nm::view::PartTexInfoView(pic).height();

    htm_emit_gfx(gfx, 0xE200001Cu, 0x00504340u);
    htm_emit_gfx(gfx, 0xFCFFFFFFu, 0xFFFCF279u);
    htm_emit_gfx(gfx, 0xE3000A01u, 0x00000000u);
    htm_emit_gfx(gfx, 0xFD100000u, (u32)(nm::view::PictureHandleView(texture.a).palette() - 0x80000000u));
    htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
    htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xFD500000u, static_cast<u32>(nm::view::PictureHandleView(texture.a).picture()) - 0x80000000u + 0x8u);
    u32 tile_w1 = (u32)(((cm_t & 3) << 18) | ((mask_t & 0xF) << 14) | ((cm_s & 3) << 8) | ((mask_s & 0xF) << 4));
    htm_emit_gfx(gfx, 0xF5500000u, tile_w1 | 0x07000000u);
    htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

    u32 tw = 1u << (mask_s & 31);
    u32 th = 1u << (mask_t & 31);
    u32 tw_q = tw >> 4;
    u32 dxt_num = (tw_q != 0) ? (tw_q + 0x7FFu) : 0x800u;
    u32 texels = (((tw * th) + 3u) >> 2) - 1u;
    if (texels >= 0x800u) texels = 0x7FFu;
    u32 dxt = (tw_q != 0) ? ((dxt_num / tw_q) & 0xFFFu) : (dxt_num & 0xFFFu);
    htm_emit_gfx(gfx, 0xF3000000u, ((texels & 0xFFFu) << 12) | 0x07000000u | dxt);
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
    htm_emit_gfx(gfx, (((((tw >> 1) + 7u) >> 3) & 0x1FFu) << 9) | 0xF5400000u, tile_w1);
    htm_emit_gfx(gfx, 0xF2000000u, ((((tw - 1u) * 4u) & 0xFFFu) << 12) | (((th - 1u) * 4u) & 0xFFFu));
    htm_emit_gfx(gfx, 0xD9DFFFFBu, 0x00000000u);
    htm_emit_gfx(gfx, 0xE3001201u, 0x00000000u);
    u32 phys = (u32)native::os_virtual_to_physical(vertices);
    htm_emit_gfx(gfx, 0x01004008u, phys);
    htm_emit_gfx(gfx, 0x06000204u, 0x00040206u);
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xD9FFFFFFu, 0x00200004u);
    htm_emit_gfx(gfx, 0xE3001201u, 0x00002000u);
    htm_emit_gfx(gfx, 0xDF000000u, 0x00000000u);
}

// func_8011B934 (wrestler_state_14_16_slammed_into_prop)
// States 14/16 (slammed into a prop): phase 0 picks the impact animation from the state
// counter bits; phase 1 keeps the pair out of walls until the animation ends and then
// sets the wrestler's resting height.
void htm_wrestler_state_14_16_slammed_into_prop(P<void> step) {
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase != 0) {
        // Phase 1: follow the impact through to the end of the animation.
        if (phase == 1) {
            nm::view::WrestlerView(man).area_bits() = (u16)(nm::view::WrestlerView(man).area_bits() | 0x1000u);
            u32 man2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            const u16 sc2 = static_cast<u16>(nm::view::WrestlerView(man2).state_counter());
            const bool is_crowd_throwback = (sc2 & 0x400u) != 0u;
            if (!is_crowd_throwback) {
                s32 softness = (sc2 & 0x3FCu) ? 0x41400000 : 0x40800000;
                native::misc_push_out_of_walls_carrying_until_frame(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, softness, 0, 0xFFFFE);
            }
            u32 man4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 flags;
            if (nm::view::WrestlerView(man4).state_counter() & 0x6B1u) {
                s32 gbit = (nm::view::WrestlerView(man4).grab_flags() & 4) == 0 ? 0xA5F : 0;
                flags = gbit | 0xA53;
            } else {
                s32 gbit = nm::view::WrestlerView(man4).grab_flags() & 4;
                flags = (gbit != 0) ? 0xA54 : 0xA60;
            }
            if (native::maf_on_animation_ending((s32)step.a, flags) != 0) {
                u32 man5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                if (is_crowd_throwback) {
                    const s32 vslot = static_cast<s32>(nm::view::WrestlerView(man5).slot());
                    native::crowd_anim_set_slot(vslot, native::CrowdAnimKind::kNone);
                    native::crowd_slot_set_crowd_side(vslot, false);
                    nm::view::WrestlerView(man5).area_bits() = 4u;
                    nm::view::WrestlerView(man5).y() = 0.0f;
                }
                u16 f8a = nm::view::WrestlerView(man5).flags_8a();
                u16 cleared = (u16)(f8a & 0x7FFFu);
                if (f8a & 0x8000u) {
                    nm::view::WrestlerView(man5).flags_8a() = cleared;
                    u32 man6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    nm::view::WrestlerView(man6).area_bits() = 4;
                    u32 man7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    nm::view::WrestlerView(man7).y() = 0.0f;
                }
            }
        }
        return;
    }

    u16 sc = nm::view::WrestlerView(man).state_counter();
    // Phase 0: choose the animation by the kind of prop.
    if (sc & 0x6B1u) {
        nm::view::WrestlerView(man).area_bits() = 4u;
    } else if (sc & 2u) {
        nm::view::WrestlerView(man).area_bits() = 1u;
    } else if (sc & 4u) {
        nm::view::WrestlerView(man).area_bits() = 0x40u;
    } else if (sc & 8u) {
        nm::view::WrestlerView(man).area_bits() = 0x80u;
    } else if (sc & 0x40u) {
        nm::view::WrestlerView(man).area_bits() = 0x100u;
    } else if (sc & 0x100u) {
        nm::view::WrestlerView(man).area_bits() = 0x200u;
    }
    u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 anim = (s32)nm::view::WrestlerView(tgt).anim_file();
    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), anim + 1, 2);
    u32 man9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 np = nm::view::WrestlerView(man9).phase() + 1;
    nm::view::WrestlerView(man9).phase() = np;
}

// func_801085BC (editor_top_page_enter)
// Entering the editor's top page: glides the frame pieces into place, creates the three
// menu item widgets and the cursor bar, and resets the page's input state.
void htm_editor_top_page_enter(P<void> editor) {
    const bool shop_on = native::logic_shop_enabled() != 0;
    const s32 item_count = shop_on ? 3 : 2;
    native::brc_flip_widget_pool();
    nm::page_list_widget() = 0;
    nm::page_list_last_widget() = item_count - 1;
    nm::parameter_points_left() = item_count;

    // Frame pieces glide to this page's layout.
    native::gwm_widget_glide_to(0, 4, 0xA, 0.0f, 44.0f, 0);
    native::gwm_widget_glide_to(0, 5, 0xA, 0.0f, 42.0f, 0);
    native::gwm_widget_glide_to(0, 6, 0xA, 0.0f, 242.0f, 0);
    native::gwm_widget_glide_to(0, 7, 0xA, 140.0f, 42.0f, 0);

    native::gwm_widget_scale_to(0, 4, 0xA, 140.0f, 200.0f, 0);
    native::gwm_widget_scale_to(0, 5, 0xA, 140.0f, 1.0f, 0);
    native::gwm_widget_scale_to(0, 6, 0xA, 140.0f, 1.0f, 0);
    native::gwm_widget_scale_to(0, 7, 0xA, 1.0f, 200.0f, 0);

    // Menu entries: Superstar, optional Shop (hidden by default via Options), and Pak.
    native::gla_make_picture_widget(1, 0, 0x50, 0x46, 0x60, 0x18, 0x4A36, 0x4A35, -1, -1, 0);
    if (shop_on) {
        native::gla_make_picture_widget(1, 1, 0x50, 0x5A, 0x30, 0x18, 0x4A2A, 0x4A29, -1, 0, 0);
        native::gla_make_picture_widget(1, 2, 0x50, 0x6E, 0x30, 0x18, 0x4A04, 0x4A03, -1, 0, 0);
    } else {
        native::gla_make_picture_widget(1, 1, 0x50, 0x5A, 0x30, 0x18, 0x4A04, 0x4A03, -1, 0, 0);
    }

    native::gwm_menu_widget_command(1, nm::page_list_widget(), 0x10, 0xA, 0, 3);
    native::gwm_menu_widget_command(1, nm::page_list_widget(), 0x17, 0, 0, 3);
    u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
    s32 cur = nm::view::EditorPageView(page).cursor();
    if (cur < 0 || cur >= item_count) {
        cur = 0;
        nm::view::EditorPageView(page).cursor() = 0;
    }
    native::gwm_menu_widget_command(1, static_cast<s32>(nm::page_list_widget() + cur), 0x17, 1, 0, 0);
    native::gwm_menu_widget_command(1, nm::page_list_widget(), 0, 5, -0x64, 3);

    u32 page2 = static_cast<u32>(nm::view::EditorStateView(editor).page());
    f32 yf = (f32)nm::view::EditorPageView(page2).cursor() * 20.0f + 70.0f;
    s32 yi = LIFT_TRUNC_W_S(yf);
    // Cursor bar and remaining bookkeeping.
    native::gla_make_picture_widget(0, 0xA, 0x50, yi, 0x80, 0x20, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);
    if (native::gwm_menu_widget_command(0, 0x38, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x38, 0xF, 5, 0, 0);
    }

    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    nm::view::EditorStateView(editor).music() = 0x12;
    native::gwm_menu_widget_command(0, 0, 0x13, 0xA, 0, 0);
    native::gwm_menu_widget_command(0, 0, 0, 0, 0x64, 0);
    nm::view::EditorStateView(editor).edit_kind() = 0;
    nm::page_input_delay() = 0xA;
    nm::view::EditorStateView(editor).edit_mode() = 0;
    nm::page_streaks_off() = 0;
    native::mn_set_widget_close_frames(0xF);
}

// Host-span mirror of tfs_draw_frame_round_spans.
static void htm_draw_frame_round_spans_dl(u32& dl, s32 phase, s32 x0, s32 x1, s32 y0, s32 y1) {
    u32 gfx = dl;
    s32 pic = (s32)*P<u16>(nm::addr::frame_picture);
    if (native::gta_load_menu_picture_block_dl(gfx, pic) != 0) {
        s32 top = y0 - 4;
        s32 bottom = y1 + 4;
        s32 left = x0 - 4;
        s32 right = x1 + 4;
        native::core_add_table_wobble_native(phase, left, right, top, bottom);

        const s32 xs[4] = { left, left + 0xC, right - 0xC, right };
        const s32 ys[4] = { top, top + 0xC, bottom - 0xC, bottom };

        s32 vtx_cur = nm::menu_vertex_cursor();
        nm::view::GfxView(gfx).w0() = 0x01010020;
        nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx_cur);
        for (s32 i = 0; i < 4; ++i) {
            for (s32 j = 0; j < 4; ++j) {
                s32 vtx = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = vtx + 0x10;
                s32 tex_t = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)i);
                s32 tex_s = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)j);
                native::ovl_init_sprite_rect(vtx, xs[j], ys[i], tex_s, tex_t);
            }
        }
        gfx += 0x8u;
        nm::view::GfxView(gfx).w0() = (s32)0xDE000000U;
        nm::view::GfxView(gfx).w1() = 0x14A930;
        dl = gfx + 0x8u;
    }
}

// func_80127478 (draw_field_choice_cell)
// Draws one cell of a field-choice grid: the cell frame (lit, unlit or disabled look),
// its icon when the value has a choice slot, and the cell's text.
void htm_draw_field_choice_cell(P<s32> arg0, P<void> arg1, s32 arg2, s32 value, s32 arg4, s32 arg5, s32 min_width, s32 mode) {
    s32 x0 = 0, x1 = 0;
    s32 y0 = 0, y1 = 0;
    s32 fx0 = 0, fx1 = 0;

    u32 dl = static_cast<u32>(*arg0);
    f64 d_14 = nm::f64_14();
    f64 d_025 = nm::f64_0p25_3();
    f64 d_15 = nm::f64_1p5_13();
    f64 d_scale = nm::ref<f64>(nm::addr::player_hud_mark_picture);
    f64 f_arg4 = (f64)arg4;
    f64 f_arg5 = (f64)arg5;

    u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(arg1.a).style()).points()).a);
    s32 off_x = LIFT_TRUNC_W_D(((f64)arg2 - d_025) * f_arg5 * f_arg4 * d_scale);
    s32 off_y = LIFT_TRUNC_W_D(((f64)value + d_15) * (f_arg4 * d_14) * d_scale);

    // Cell background and frame.
    if (arg2 == 0) {
        y0 = (s32)nm::view::ALEnvMixerView(pts).wet_amount() + off_y;
        y1 = (s32)static_cast<s16>(nm::view::ALEnvMixerView(pts).rratl()) + off_y;
        if (nm::view::MenuRowView(arg1).kind_data() != 2u && !(mode & 1)) {
            u32 g0 = dl;
            dl = g0 + 8u;
            native::ui_write_grey_prim_colour((s32)g0, (s32)nm::view::MenuRowView(arg1).unlit(), (s32)nm::view::MenuRowView(arg1).alpha());
            f64 d_ef8 = nm::ref<f64>(nm::addr::player_hud_special_picture);
            s32 x_anchor = (s32)nm::view::ALEnvMixerView(pts).dry_amount() + (off_x - 4);
            fx0 = x_anchor - 0xE;
            fx1 = LIFT_TRUNC_W_D((f_arg5 * (f_arg4 * d_ef8) * d_scale) + f_arg5);
            htm_draw_frame_round_spans_dl(dl, (s32)nm::view::MenuRowView(arg1).wobble_phase(), fx0, fx1, y0, y1);
            native::core_add_table_wobble_native((s32)nm::view::MenuRowView(arg1).wobble_phase(), fx0, fx1, y0, y1);
            f64 d_f00 = nm::ref<f64>(nm::addr::player_hud_danger_picture);
            x0 = LIFT_TRUNC_W_D((f64)x_anchor + (f_arg5 - d_f00));
            x1 = fx1;
            native::eng_draw_picture_in_quad_dl(dl, 0x51, x0, x1, y0, y1);
            x0 = x_anchor;
            x1 = x_anchor + arg5;
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x80, 0x20);
            x0 = fx0;
            x1 = x_anchor;
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x80, 0x20);
            y0 = (s32)nm::view::ALEnvMixerView(pts).wet_amount() + off_y;
            y1 = (s32)static_cast<s16>(nm::view::ALEnvMixerView(pts).rratl()) + off_y;
            x0 = x_anchor - 0xE;
        } else {
            u32 g = dl;
            dl = g + 8u;
            native::ui_write_grey_prim_colour((s32)g, 0x80, (s32)nm::view::MenuRowView(arg1).alpha());
            s32 x_anchor = (s32)nm::view::ALEnvMixerView(pts).dry_amount() + (off_x - 4);
            x0 = x_anchor - 0xE;
            x1 = x_anchor;
            native::eng_draw_picture_in_quad_dl(dl, 0x51, x0, x1, y0, y1);
            u32 g2 = dl;
            dl = g2 + 8u;
            native::ui_write_grey_prim_colour((s32)g2, (s32)nm::view::MenuRowView(arg1).unlit(), (s32)nm::view::MenuRowView(arg1).alpha());
        }
        // Icon for the value, if it has one.
        if (nm::view::MenuRowView(arg1).kind_data() != 2u) {
            s32 slot = native::menu_choice_list_slot_of_value(value);
            if (slot >= 0) {
                s32 pic = native::ui_text_id_picture((s32)*P<u16>(nm::addr::f64_pi + (u32)(slot * 2)), 0x30);
                if (pic != 0) {
                    if (mode & 2) {
                        u32 g = dl;
                        dl = g + 8u;
                        native::ui_write_grey_prim_colour((s32)g, (s32)nm::view::MenuRowView(arg1).unlit(), (s32)nm::view::MenuRowView(arg1).alpha());
                    }
                    native::awa_load_shared_palette_dl(dl);
                    native::rom_draw_menu_picture_in_span_dl(dl, P<void>((u32)pic), x0, x1, y0, y1, 0, 0x10);
                }
            }
        }
    }

    *arg0 = static_cast<s32>(dl);

    // Cell text.
    s32 pic2 = native::tfs_menu_text_picture(*P<s32>(nm::addr::field_choice_texts + (u32)(value * 8 + arg2 * 4)), 0x30);
    if (pic2 != 0) {
        u32 pts2 = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(arg1.a).style()).points()).a);
        native::ssd_draw_field_box_text(arg0, arg1, P<void>(pts2), off_x, off_y, pic2, arg5, min_width, mode);
    }
}

// func_80111960 (draw_intro_roster_roll)
// Draws the intro's roster roll: background lines growing with the layer's frame, the
// target lines, eight scrolling superstar names and the feature picture.
void htm_draw_intro_roster_roll(P<P<s32>> list, P<void> layer) {
    u32 gfx = *P<u32>(list.a);

    htm_emit_gfx(gfx, 0xE200001Cu, 0x00000000u);
    htm_emit_gfx(gfx, 0xE3000A01u, 0x00300000u);
    htm_emit_gfx(gfx, 0xF7000000u, 0x00010001u);

    s32 y = (s32)(static_cast<u16>(nm::view::IntroLayerView(layer).frame()) & 1u);
    while (y < 0xF0) {
        if ((s32)nm::view::IntroLayerView(layer).frame() * 0x1E < y) {
            break;
        }
        u32 y4 = (u32)((y & 0x3FF) * 4);
        htm_emit_gfx(gfx, y4 | 0xF6780000u, y4);
        y += 2;
    }
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xF7000000u, 0x07C107C1u);
    *P<u32>(list.a) = gfx;

    native::maf_draw_intro_target_lines(list, (s32)layer.a);

    s32 f2 = (s32)nm::view::IntroLayerView(layer).frame();
    s32 inset = (f2 < 8) ? (f2 * 4) : 0x20;
    gfx = *P<u32>(list.a);
    u32 t0 = (u32)((inset & 0x3FF) * 4);
    s32 a1 = (inset * 0x1E0) / 320;
    u32 v1_5 = (u32)(((0x1E0 - a1) & 0x3FF) << 14);
    u32 a1_2 = (u32)((a1 & 0x3FF) << 14);
    u32 t2 = a1_2 | t0;
    u32 v0_2 = (u32)(((0xF0 - inset) & 0x3FF) * 4);
    u32 a3 = v0_2 | 0xF6000000u;
    u32 t1 = v1_5 | a3;
    htm_emit_gfx(gfx, v1_5 | (t0 | 0xF6000000u), t2);
    htm_emit_gfx(gfx, t1, a1_2 | v0_2);
    htm_emit_gfx(gfx, a1_2 | a3, t2);
    htm_emit_gfx(gfx, t1, v1_5 | t0);
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);

    native::awa_load_shared_palette_dl(gfx);

    htm_emit_gfx(gfx, 0xE3000C00u, 0x00000000u);
    htm_emit_gfx(gfx, 0xFA000000u, 0x00000080u);
    htm_emit_gfx(gfx, 0xE3000A01u, 0x00000000u);
    htm_emit_gfx(gfx, 0xE200001Cu, 0x005041C8u);

    s32 f3 = (s32)nm::view::IntroLayerView(layer).frame();
    s32 right_x = (f3 < 8) ? (0x240 - f3 * 0x10) : 0x1C0;
    s32 row_y = 0x28;
    // Eight visible name rows.
    for (s32 row = 0; row < 8; ++row) {
        s32 idx = (s32)nm::view::IntroLayerView(layer).frame() + row;
        s32 q = (idx < 0 ? idx + 0x3F : idx) >> 6;
        s32 ord = (idx - (q << 6)) + 1;
        s32 sid = native::roster_ord_to_id(ord);
        s32 name = native::menu_superstar_short_name(sid, 0);
        s32 pic = native::tfs_menu_text_picture(name, 0);
        if (pic != 0) {
            s32 w = (s32)nm::view::TextTextureView(pic).pitch();
            s32 h = (s32)nm::view::TextTextureView(pic).height();
            native::htm_draw_image_in_tiles_dl(gfx, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, static_cast<s32>(right_x - (s32)nm::view::TextTextureView(pic).width()), row_y, w, h, w, h);
        }
        row_y += 0x14;
    }

    *P<u32>(list.a) = gfx;
    s32 f4 = (s32)nm::view::IntroLayerView(layer).frame();
    s32 size = (f4 < 8) ? (f4 * 8) : 0x40;
    native::rom_draw_intro_feature_picture(P<P<void>>(list.a), f4, size);
}

// func_800E9A54 (wrestler_state_100_strike_reversal_attacker)
// State 100 (attacker of a strike reversal): phase 0 picks the reversal move from the
// reversal bits (or by a spirit / random roll), starts its animation; phase 1 keeps the
// pair positioned until the animation ends.
void htm_wrestler_state_100_strike_reversal_attacker(P<void> step, s32 arg2) {
    s32 move_id = arg2;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase != 0) {
        // Phase 1: positioning until the end.
        if (phase == 1) {
            u32 mrec = static_cast<u32>(P<void>(nm::view::WrestlerView(man).move_record()).a);
            s32 bit24 = nm::view::MoveRecordView(mrec).flags() & 0x01000000;
            if (bit24 != 0) {
                native::wh_find_touching_wrestler((s32)man, 0x40800000);
                native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000, 0, 0xFFFFE);
            } else {
                native::gea_keep_apart_for_phase((s32)step.a, 0x65, 3, 2);
                native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0, 0);
            }
            native::maf_on_animation_ending((s32)step.a, 0x2480);
        }
        return;
    }

    s32 rbits = nm::view::WrestlerView(man).reversed_move_bits();
    s32 slot_arg;
    // Phase 0: map the reversal kind to a move.
    if (rbits & 0x3FE) {
        slot_arg = nm::view::StepContextView(step).target_slot();
        if (rbits & 2) { move_id = 0xBB; }
        if (rbits & 4) { move_id = 0xBD; }
        if (rbits & 8) { move_id = 0xBF; }
        if (rbits & 0x10) { move_id = 0xC1; }
        if (rbits & 0x20) { move_id = 0xC3; }
        if (rbits & 0x40) { move_id = 0xC5; }
        if (rbits & 0x80) { move_id = 0xC7; }
        if (rbits & 0x100) { move_id = 0xC9; }
        u32 man4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 b9 = nm::view::WrestlerView(man4).reversed_move_bits() & 0x200;
        if (b9 != 0) { move_id = 0xCB; }
    } else {
        slot_arg = nm::view::StepContextView(step).slot();
        s32 b0 = rbits & 1;
        if (b0 != 0) {
            s32 rnd = native::math_random_0_to_999() % 2;
            move_id = rnd + 0xB7;
        } else {
            s32 roll = (native::awa_spirit_chance_roll((s32)man) != 0) ? 1 : 0;
            s32 t20 = (-roll) & 0xB5;
            move_id = t20 | 0xB4;
        }
    }

    native::gameplay_wrestler_set_move(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), slot_arg, move_id);
    native::wh_snap_position_to_body(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a));
    s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 2);
    u32 man6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 np = nm::view::WrestlerView(man6).phase() + 1;
    nm::view::WrestlerView(man6).phase() = np;
}

// func_800067CC (pack_moveset_slots)
// Packs the editable move slots into the compact bit stream stored in a save: for each
// slot of the layout writes the move's index within its choice table plus three flag
// bits, using the layout's bit width.
void htm_pack_moveset_slots(s32 moves, s32 packed, P<u16> kind) {
    for (s32 i = 0; i < 0xB8; ++i) {
        *P<s8>((u32)(packed + i)) = 0;
    }
    u32 kv = *kind;
    u32 kidx = (kv < 2u) ? kv : 0u;
    u32 slot_list = *P<u32>(nm::addr::moveset_slot_lists + kidx * 4u);
    native::gea_write_bits_msb_first(0, 0, 0, 0, 0);

    // One record per layout row.
    while (*P<s16>(slot_list) != -1) {
        s32 slot_idx = (s32)*P<s16>(slot_list);
        u32 move_addr = (u32)(moves + slot_idx * 6);
        s32 mv = (s32)*P<s16>(move_addr);
        u32 mv_u16 = *P<u16>(move_addr);
        s32 grp = 0;
        if (mv != 0) {
            while (grp < 4) {
                s32 tid = (s32)*P<s16>(slot_list + (u32)(grp * 2 + 2));
                s32 lo = (s32)*P<s16>(nm::addr::moveset_choice_range_starts + (u32)(tid * 2));
                s32 hi = (s32)*P<s16>(nm::addr::moveset_choice_range_ends + (u32)(tid * 2));
                if (mv >= lo && mv < hi) {
                    break;
                }
                ++grp;
            }
            if (grp >= 4) {
                mv_u16 = 0;
                grp = 0;
            }
        }
        s32 table_id = (s32)*P<s16>(slot_list + (u32)(grp * 2 + 2));
        u32 tbl = *P<u32>(nm::addr::moveset_choice_tables + (u32)(table_id * 4));
        s32 entry_idx = 0;
        // Find the move in the choice table.
        while (*P<s16>(tbl + (u32)(entry_idx * 2)) != -1) {
            if (*P<s16>(tbl + (u32)(entry_idx * 2)) == (s16)mv_u16) {
                break;
            }
            ++entry_idx;
        }
        if (*P<s16>(tbl + (u32)(entry_idx * 2)) == -1) {
            entry_idx = 0;
        }

        u32 flags_bits = (nm::view::MoveSlotEntryView(move_addr).flag_2() != 0) ? 1u : 0u;
        if (nm::view::MoveSlotEntryView(move_addr).flag_3() != 0) flags_bits |= 2u;
        if (nm::view::MoveSlotEntryView(move_addr).flag_4() != 0) flags_bits |= 4u;
        u32 prefix = (flags_bits * 4u) | (u32)grp;

        s32 max_bits = 0;
        // Widest field of the row decides the bit count.
        for (s32 k = 0; k < 4; ++k) {
            s32 tid = (s32)*P<s16>(slot_list + (u32)(k * 2 + 2));
            if (tid != 0) {
                s32 bw = (s32)*P<s16>(nm::addr::moveset_choice_bit_widths + (u32)(tid * 2));
                if (max_bits < bw) max_bits = bw;
            }
        }

        s32 hi_word, lo_word;
        if (max_bits & 0x20) {
            hi_word = (s32)(prefix << (max_bits & 31));
            lo_word = 0;
        } else {
            u32 h = (flags_bits >> 30) << (max_bits & 31);
            if ((max_bits << 26) != 0) {
                h |= prefix >> ((-max_bits) & 31);
            }
            hi_word = (s32)h;
            lo_word = (s32)(prefix << (max_bits & 31));
        }
        s32 entry_s16 = (s32)(s16)entry_idx;
        native::gea_write_bits_msb_first(packed, hi_word | (entry_s16 >> 31), static_cast<u32>(lo_word | entry_s16), (s32)(s16)(max_bits + 5), 1);

        slot_list += 0xAu;
    }
}

// func_800DE4D4 (draw_zooming_picture)
// Draws a picture zooming over a darkened screen: fills the screen with a fade level,
// then draws the backdrop and the picture scaled by `level`.
void htm_draw_zooming_picture(P<P<s32>> display_list, s32 picture, s32 x, s32 y, s32 level) {
    u32 gfx = *P<u32>(display_list.a);
    htm_emit_gfx(gfx, 0xDE000000u, 0x000F36C8u);

    native::ui_fill_screen_with_colour_dl(gfx, 0, 0, 0, static_cast<u8>(level));

    htm_emit_gfx(gfx, 0xDE000000u, 0x000F3780u);
    htm_emit_gfx(gfx, 0xDE000000u, 0x000F3748u);

    s32 inv = 0x1FF - level;
    s32 dx = ((inv / 2) * 0x1E0) / 320;
    s32 dy = (inv < 0 ? inv + 7 : inv) >> 3;
    s32 x0 = x - dx;
    s32 x1 = x + dx;
    s32 y0 = y - dy;
    s32 y1 = y + dy;

    if (native::chs_load_menu_picture_texture_dl(gfx, 0xC4, 0, 0, 5, 5) != 0) {
        s32 fc = nm::front_end_frame_count() & 0x1F;
        s32 s0 = (0x20 - fc) << 21;
        s32 s1 = (0xA0 - fc) << 21;
        htm_emit_gfx(gfx, 0x02180000u, (((u32)(y0 << 18) >> 16) | (u32)(x0 << 18)));
        htm_emit_gfx(gfx, 0x02180002u, (((u32)(y0 << 18) >> 16) | (u32)(x1 << 18)));
        htm_emit_gfx(gfx, 0x02180004u, (((u32)(y1 << 18) >> 16) | (u32)(x0 << 18)));
        htm_emit_gfx(gfx, 0x02180006u, (((u32)(y1 << 18) >> 16) | (u32)(x1 << 18)));
        htm_emit_gfx(gfx, 0x02140000u, (u32)s0);
        htm_emit_gfx(gfx, 0x02140002u, (u32)s1);
        htm_emit_gfx(gfx, 0x02140004u, (u32)(s0 | 0x400));
        htm_emit_gfx(gfx, 0x02140006u, (u32)(s1 | 0x400));
        htm_emit_gfx(gfx, 0x07000206u, 0x00000604u);
    }

    if (native::gta_load_menu_picture_block_dl(gfx, picture + 0xC0) != 0) {
        htm_emit_gfx(gfx, 0x02180000u, (((u32)(y0 << 18) >> 16) | (u32)(x0 << 18)));
        htm_emit_gfx(gfx, 0x02180002u, (((u32)(y0 << 18) >> 16) | (u32)(x1 << 18)));
        htm_emit_gfx(gfx, 0x02180004u, (((u32)(y1 << 18) >> 16) | (u32)(x0 << 18)));
        htm_emit_gfx(gfx, 0x02180006u, (((u32)(y1 << 18) >> 16) | (u32)(x1 << 18)));
        htm_emit_gfx(gfx, 0x02140000u, 0x00000000u);
        htm_emit_gfx(gfx, 0x02140002u, 0x10000000u);
        htm_emit_gfx(gfx, 0x02140004u, 0x00000400u);
        htm_emit_gfx(gfx, 0x02140006u, 0x10000400u);
        htm_emit_gfx(gfx, 0x07000206u, 0x00000604u);
    }

    *display_list = P<s32>(gfx);
}

// func_8011A81C (draw_menu_page_decoration)
// Draws the decoration behind a menu page for the given screen: page frames, the mode
// header or card panel, the survival photo, and for versus-type screens the backdrop.
void htm_draw_menu_page_decoration(P<P<void>> display_list, s32 screen) {
    u32 gfx = *P<u32>(display_list.a);
    nm::ref<u32>(nm::addr::menu_chain_bone_middle_display_list) = gfx;

    native::cam_position_at_menu_target((s32)nm::addr::menu_chain_bone_middle_matrix);
    htm_emit_gfx(gfx, 0xDE000000u, 0x000F36C8u);
    *P<u32>(display_list.a) = gfx;

    // Page frames by screen.
    switch (screen) {
    case 2:
    case 3:
    case 4:
        if ((screen == 3 && native::career_hub_is_open()) ||
            (screen == 4 && native::groups_ui_is_open())) break;
        native::maf_draw_page_frame(display_list, 0, screen);
        native::maf_draw_page_frame(display_list, 2, screen);
        native::maf_draw_page_frame(display_list, 5, screen);
        break;
    case 41:
        if (static_cast<u8>(nm::menu_byte_9461()) < 6u) {
            native::maf_draw_page_frame(display_list, 5, -1);
        }
        break;
    case 5:
        native::maf_draw_page_frame(display_list, 1, screen);
        native::maf_draw_page_frame(display_list, 2, screen);
        if (native::arena_page_is_arena_level()) {
            const s32 sel_choice = native::arena_page_selected_choice();
            if (sel_choice >= 0) {
                const bool is_fav = arcade_arena_is_favorite_native(sel_choice);
                u32 dl = static_cast<u32>(static_cast<P<void>>(*P<P<void>>(display_list.a)).a);
                nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000u;
                nm::view::GfxView(dl)[0].w1() = 0x000F37B0;
                nm::view::GfxView(dl)[1].w0() = (s32)0xFA000000u;
                nm::view::GfxView(dl)[1].w1() = 0xFF;
                dl += 0x10u;
                native::ssd_draw_text_centred_scaled_dl(
                    dl, native::roster_sel_fav_prompt_rdram(is_fav),
                    0x0CC, 0xDC, 0xFF, is_fav ? 0xC30 : 0x430, 0x80, 0x0D);
                *P<u32>(display_list.a) = dl;
            }
        }
        break;
    case 6:
    case 7:
    case 9:
    case 12:
    case 18:
    case 21:
    case 22:
    case 23:
    case 30:
        native::maf_draw_page_frame(display_list, 1, screen);
        [[fallthrough]];
    case 13:
        native::maf_draw_page_frame(display_list, 2, screen);
        break;
    case 26:
    case 27:
        native::cfg_draw_mode_header_panel((s32)display_list.a);
        break;
    case 15:
        if (nm::card_mode() == 0u) {
            native::maf_draw_page_frame(display_list, 2, screen);
            native::maf_draw_page_frame(display_list, 3, screen);
        } else {
            native::maf_draw_page_frame(display_list, 4, screen);
            native::rom_draw_card_page_panel(display_list);
        }
        break;
    case 24:
        native::maf_draw_page_frame(display_list, 2, screen);
        native::maf_draw_page_frame(display_list, 3, screen);
        native::roster_survival_result_photo(display_list);
        break;
    default:
        break;
    }

    gfx = *P<u32>(display_list.a);
    htm_emit_gfx(gfx, 0xE3001201u, 0x00002000u);
    htm_emit_gfx(gfx, 0xDE000000u, nm::addr::scene_shared_display_list);
    htm_emit_gfx(gfx, 0xDF000000u, 0x00000000u);
    nm::ref<u32>(nm::addr::menu_chain_bone_outer_display_list) = gfx;

    native::cam_position_at_menu_target((s32)nm::addr::menu_chain_bone_outer_matrix);
    s32 ms = (s32)(s16)(static_cast<u16>(nm::menu_screen()) - 0xAu);
    htm_emit_gfx(gfx, 0xDE000000u, 0x000F36C8u);
    htm_emit_gfx(gfx, 0xFB000000u, 0xFFFFFF00u);
    *P<u32>(display_list.a) = gfx;

    // Versus backdrop by screen.
    switch (ms) {
    case 32: {
        s32 prev = native::mn_previous_screen(0);
        if (prev == 0x19) {
            native::htm_draw_vs_backdrop(display_list, (s32)nm::venue() + 0xD, 0x3FF, 0);
        } else if (prev >= 0x19 && prev < 0x1C) {
            native::htm_draw_vs_backdrop(display_list, 0xA, 0x3FF, 0);
        }
        break;
    }
    case 16:
    case 17:
        native::htm_draw_vs_backdrop(display_list, 0xA, 0x3FF, 0);
        break;
    case 15:
    case 19:
        native::htm_draw_vs_backdrop(display_list, (s32)nm::venue() + 0xD, 0x3FF, 0);
        break;
    case 0:
        native::htm_draw_vs_backdrop(display_list, 0xB, 0x3FF, 0);
        break;
    default:
        if (native::ovl_menu_context() == 2 && nm::card_page_set_up() != 0) {
            native::htm_draw_vs_backdrop(display_list, 0xC, 0x3FF, 0);
        }
        break;
    }

    gfx = *P<u32>(display_list.a);
    htm_emit_gfx(gfx, 0xE3001201u, 0x00002000u);
    htm_emit_gfx(gfx, 0xDE000000u, nm::addr::scene_shared_display_list);
    htm_emit_gfx(gfx, 0xDF000000u, 0x00000000u);
    *display_list = P<void>(gfx);
}

// func_800FD188 (ai_update_estimates)
// Refreshes the CPU's view of the match for the current AI wrestler: noisy estimates of
// both men's stamina and spirit, distance and reach, the target's down time, a place
// code for where both stand (ring / apron / outside / cage), and special-rule flags.
void htm_ai_update_estimates(void) {
    // Stamina and spirit estimates for self and target.
    f32 est = native::ai_noisy_estimate((f32)nm::view::WrestlerView(nm::ai_wrestler_now()).stamina(), 0.1f);
    nm::view::AiRecordView(nm::ai_record_now()).own_stamina_estimate() = (s16)LIFT_TRUNC_W_S(est);

    est = native::ai_noisy_estimate((f32)nm::view::WrestlerView(nm::ai_target_now()).stamina(), 0.3f);
    nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() = (s16)LIFT_TRUNC_W_S(est);

    est = native::ai_noisy_estimate((f32)nm::view::WrestlerView(nm::ai_wrestler_now()).spirit(), 0.1f);
    nm::view::AiRecordView(nm::ai_record_now()).own_spirit_estimate() = (s16)LIFT_TRUNC_W_S(est);

    est = native::ai_noisy_estimate((f32)nm::view::WrestlerView(nm::ai_target_now()).spirit(), 0.2f);
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    f32 tdist = nm::view::AiRecordView(rec).target_distance();
    nm::view::AiRecordView(rec).target_spirit_estimate() = (s16)LIFT_TRUNC_W_S(est);

    // Distance estimates.
    f32 est68 = native::ai_noisy_estimate(tdist, 0.2f);
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    f32 r90 = nm::view::AiRecordView(rec).reading_90();
    nm::view::AiRecordView(rec).estimate_of_68() = est68;

    f32 est90 = native::ai_noisy_estimate(r90, 0.1f);
    nm::view::AiRecordView(nm::ai_record_now()).reading_90() = est90;

    for (s32 i = 0; i < 5; ++i) {
        f32 v = nm::view::WrestlerView(nm::ref<u32>(nm::addr::ai_wrestler_now)).body_part_health_at(static_cast<u32>(i));
        nm::view::AiRecordView(nm::ai_record_now()).body_part_estimate_at(i) = nm_arg<f32>(native::ai_noisy_estimate(v, 0.1f));
    }

    s32 tst = nm::view::WrestlerView(nm::ai_target_now()).state();
    // Target down-time estimate by its state.
    switch (tst) {
    case 0x18:
    case 0x31:
    case 0x32:
    case 0x34: {
        f32 dt = native::ai_noisy_estimate((f32)nm::view::WrestlerView(nm::ai_target_now()).down_timer(), 0.3f);
        nm::view::AiRecordView(nm::ai_record_now()).target_down_time() = (s16)LIFT_TRUNC_W_S(dt);
        break;
    }
    case 0x2E:
        nm::view::AiRecordView(nm::ai_record_now()).target_down_time() = 0x3C;
        break;
    default:
        nm::view::AiRecordView(nm::ai_record_now()).target_down_time() = 0;
        break;
    }

    rec = nm::ref<u32>(nm::addr::ai_record_now);
    nm::view::AiRecordView(rec).place_bits() = (u16)(nm::view::AiRecordView(rec).place_bits() & 0x1E00u);
    u16 own_area = nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits();
    u16 pbits = 0x100u;
    // Place bits from where each man is.
    if (own_area & 1u) {
        u16 ta = nm::view::WrestlerView(nm::ai_target_now()).area_bits();
        if (ta & 1u) pbits = 1u;
        else if (ta & 0x400u) pbits = 0x2000u;
        else pbits = (ta & 2u) ? 2u : 4u;
    } else if (own_area & 2u) {
        u16 ta = nm::view::WrestlerView(nm::ai_target_now()).area_bits();
        if (ta & 1u) pbits = 8u;
        else pbits = (ta & 2u) ? 0x10u : 0x20u;
    } else if (own_area & 4u) {
        u16 ta = nm::view::WrestlerView(nm::ai_target_now()).area_bits();
        if (ta & 1u) pbits = 0x40u;
        else if (ta & 2u) pbits = 0x80u;
    } else if (own_area & 0x400u) {
        u16 ta = nm::view::WrestlerView(nm::ai_target_now()).area_bits();
        if (ta & 1u) pbits = 0x4000u;
        else if (ta & 0x400u) pbits = 0x8000u;
    }
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    nm::view::AiRecordView(rec).ai_flags() = (u8)(nm::view::AiRecordView(rec).ai_flags() & 0xEFu);
    nm::view::AiRecordView(rec).place_bits() = (u16)(nm::view::AiRecordView(rec).place_bits() | pbits);

    u32 w5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    u8 fl = 0;
    // Ability and match-rule dependent flags.
    const P<void> mi_self = nm::view::WrestlerView(w5).match_info();
    if (mi_self.a != 0u && (nm::view::MatchInfoView(mi_self).ability_bits() & 0x2000)) {
        fl = (u8)((nm::view::WrestlerView(w5).meter_flags() * 4u) & 0x10u);
        const P<void> mi_tgt = nm::view::WrestlerView(nm::ai_target_now()).match_info();
        if (mi_tgt.a != 0u && (nm::view::MatchInfoView(mi_tgt).ability_bits() & 0x2000)) {
            fl = 0x10u;
        }
    }
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    nm::view::AiRecordView(rec).ai_flags() = (u8)((nm::view::AiRecordView(rec).ai_flags() | fl) & 0xDFu);
    if ((nm::match_flags() & 0x2000) && !(nm::match_rules() & 0x40) && !(nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u)) {
        rec = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(rec).ai_flags() = (u8)(nm::view::AiRecordView(rec).ai_flags() | 0x20u);
    }
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    nm::view::AiRecordView(rec).ai_flags() = (u8)(nm::view::AiRecordView(rec).ai_flags() & 0xBFu);
    if ((nm::match_flags() & 0x4000) && (nm::match_rules() & 0x400)) {
        rec = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(rec).ai_flags() = (u8)(nm::view::AiRecordView(rec).ai_flags() | 0x40u);
    }
}

// func_801320B0 (tournament_page_run)
// Runs the tournament page for one input: finishes a pending entrant swap animation, or
// dispatches to the league / team / bracket input handler until a row is selectable.
s32 htm_tournament_page_run(s32 action) {
    s32 pwa = nm::page_word_a();
    u32 bwid = static_cast<u32>(nm::bracket_widgets());
    u32 row1 = bwid + 0x88u;
    s32 ret;

    // A swap is in progress: count it down and finish it.
    if (pwa != 0) {
        s32 mwc = nm::measure_whole_cursor();
        u16 lbl = nm::view::MenuRowView(row1)[mwc].label();
        s32 pwa_m1 = pwa - 1;
        nm::page_word_a() = pwa_m1;
        nm::bracket_entrant_a() = (s16)(lbl & 0xFu);
        if (pwa_m1 == 0) {
            native::ssd_finish_entrant_swap(nm::keyboard_grid_column(), nm::measure_whole_cursor());
            if (nm::bracket_cursor() == 0x11) {
                u32 bw = static_cast<u32>(nm::bracket_widgets());
                if (nm::keyboard_grid_column() < 5) {
                    nm::view::MenuRowView(bw)[17].word_78() = -1;
                    nm::view::MenuRowView(bw)[15u].flags() = (u16)(nm::view::MenuRowView(bw)[15u].flags() & 0xFFFBu);
                } else {
                    nm::view::MenuRowView(bw)[17].word_7a() = -1;
                    nm::view::MenuRowView(bw)[16u].flags() = (u16)(nm::view::MenuRowView(bw)[16u].flags() & 0xFFFBu);
                }
            }
            nm::measure_whole_cursor() = -1;
            nm::keyboard_grid_column() = -1;
            for (s32 k = 0; k < 3; ++k) {
                u32 rbase = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a) + (u32)(k * 0x88);
                u16 fl = nm::view::MenuRowView(rbase)[20u].flags();
                if ((fl & 0xBu) == 0) {
                    nm::view::MenuRowView(rbase)[20u].flags() = (u16)(fl & 0xFFFBu);
                }
            }
        } else {
            s32 col = nm::keyboard_grid_column();
            s32 kv = nm::keyboard_value();
            s32 mv = nm::measure_value();
            s32 rx = nm::entrant_swap_row_x();
            s32 ty = nm::entrant_swap_target_y();
            nm::view::MenuRowView(row1)[col].x() = (f32)(kv + ((rx - kv) * pwa_m1) / 12);
            nm::view::MenuRowView(row1)[col].y() = (f32)(mv + ((ty - mv) * nm::page_word_a()) / 12);
            s32 mwc2 = nm::measure_whole_cursor();
            nm::view::MenuRowView(row1)[mwc2].x() = (f32)(rx + ((kv - rx) * nm::page_word_a()) / 12);
            nm::view::MenuRowView(row1)[mwc2].y() = (f32)(ty + ((mv - ty) * nm::page_word_a()) / 12);
        }
        ret = 0xA;
    } else {
        u16 fl;
        // Normal input by tournament phase.
        do {
            s32 tp = nm::tournament_phase();
            if (tp == 1) {
                ret = native::sh_always_minus_one_801312C4();
            } else if (tp == 2) {
                ret = native::gla_team_phase_input(action);
            } else {
                ret = native::gwm_bracket_phase_input(action);
            }
            s32 cur = (s32)nm::view::MenuScreenView(nm::addr::tournament_screen_record).cursor();
            u32 rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a);
            fl = nm::view::MenuRowView(rows)[cur].flags();
        } while ((fl & 0xFu) != 0);
    }
    return ret;
}

// func_8000CEEC (paint_picture_onto_part)
// Paints a picture file onto a model part's texture (same width required): copies opaque
// pixels over or under the existing ones depending on `on_top`, merges the palette, and
// converts to greyscale when that mode is on.
void htm_paint_picture_onto_part(P<void> part, s32 picture_file, s32 palette_file, s32 colour_offset, u8 colour_count, u8 first_colour, u8 on_top) {
    u32 part_pic = static_cast<u32>(nm::view::ModelPartView(part).picture());
    if ((nm::view::PartPicHeaderView(part_pic).kind() != 1u) && ((picture_file & 0xFFFF) != 0) && ((palette_file & 0xFFFF) != 0)) {
        s32 pic_id = picture_file & 0xFFFF;
        // Read the picture and palette files into temporary blocks.
        const nm::FileInfo pic_info = native::files_info_native(static_cast<u32>(pic_id));
        u32 pic_blk = (u32)static_cast<s32>(native::mem_heap_alloc(pic_info.size).a);
        native::files_read_native(pic_id, (s32)pic_blk);

        s32 pal_id = palette_file & 0xFFFF;
        const nm::FileInfo pal_info = native::files_info_native(static_cast<u32>(pal_id));
        u32 pal_blk = (u32)static_cast<s32>(native::mem_heap_alloc(pal_info.size).a);
        native::files_read_native(pal_id, (s32)pal_blk);

        u32 w = 1u << (nm::view::PartPicHeaderView(pic_blk).width() & 31);
        u32 h = 1u << (nm::view::PartPicHeaderView(pic_blk).height() & 31);
        if ((s32)w == (s32)nm::view::ModelPartView(part).texture_width() && nm::view::PartPicHeaderView(pic_blk).kind() != 1u) {
            u32 src = pic_blk + 8u;
            u32 dst = static_cast<u32>(nm::view::ModelPartView(part).picture()) + 8u;
            u32 pal = static_cast<u32>(nm::view::ModelPartView(part).palette());
            // Per pixel pair: copy where the source (or destination) is transparent.
            for (u32 y = 0; y < h; ++y) {
                for (u32 x = 0; x < (w >> 1); ++x) {
                    u8 sbyte = *P<u8>(src);
                    if (on_top == 0) {
                        u8 dbyte = *P<u8>(dst);
                        if (*P<u16>(pal + (u32)((dbyte >> 4) * 2)) == 0) {
                            s32 v = colour_offset + (s32)(sbyte >> 4);
                            if ((u32)(v & 0xFF) >= 0x10u) v = 0xF;
                            dbyte = (u8)((dbyte & 0xFu) | (u8)(v << 4));
                            *P<u8>(dst) = dbyte;
                        }
                        if (*P<u16>(pal + (u32)((dbyte & 0xFu) * 2)) == 0) {
                            s32 v = colour_offset + (s32)(sbyte & 0xFu);
                            if ((u32)(v & 0xFF) >= 0x10u) v = 0xF;
                            *P<u8>(dst) = (u8)((dbyte & 0xF0u) | (u8)v);
                        }
                    } else {
                        u32 hi = sbyte >> 4;
                        if (*P<u16>(pal_blk + hi * 2u) != 0) {
                            s32 v = colour_offset + (s32)hi;
                            if ((u32)(v & 0xFF) >= 0x10u) v = 0xF;
                            *P<u8>(dst) = (u8)((*P<u8>(dst) & 0xFu) | (u8)(v << 4));
                        }
                        u32 lo = sbyte & 0xFu;
                        if (*P<u16>(pal_blk + lo * 2u) != 0) {
                            s32 v = colour_offset + (s32)lo;
                            if ((u32)(v & 0xFF) >= 0x10u) v = 0xF;
                            *P<u8>(dst) = (u8)((*P<u8>(dst) & 0xF0u) | (u8)v);
                        }
                    }
                    ++src;
                    ++dst;
                }
            }
            u32 psrc = pal_blk + (u32)(first_colour * 2u);
            s32 dst_off = (colour_offset & 0xFF) * 2;
            u32 pdst = static_cast<u32>(nm::view::ModelPartView(part).palette()) + (u32)dst_off;
            s32 pal_sz = pal_info.size;
            u32 cnt = colour_count;
            // Merge the palette entries.
            if (pal_sz < (s32)cnt) {
                cnt = (u32)(pal_sz + ((u32)pal_sz >> 31)) >> 1;
            }
            s32 copy_bytes = 0x20 - dst_off;
            s32 req_bytes = (s32)((cnt & 0xFFu) * 2u) & 0xFF;
            if (req_bytes < copy_bytes) copy_bytes = req_bytes;
            s32 n = (s32)(s16)copy_bytes;
            for (u32 k = 0; k < (u32)n; ++k) {
                *P<u8>(pdst + k) = *P<u8>(psrc + k);
            }
            if (nm::greyscale_mode() == 1u) {
                native::agm_palette_to_greyscale((s32)(static_cast<u32>(nm::view::ModelPartView(part).palette()) + (u32)dst_off), static_cast<s32>(((s32)(s16)copy_bytes >> 1) & 0xFFFF));
            }
        }
        native::mem_heap_free((s32)pal_blk);
        native::mem_heap_free((s32)pic_blk);
    }
}

// func_800E0A0C (show_player_hud_counts)
// Shows a two-digit counter beside each player's HUD panel from `counts` (negative hides
// it). The placement depends on the match kind; digits are only rebuilt when they change.
void htm_show_player_hud_counts(P<s16> counts) {
    u32 max_players = static_cast<u32>(nm_slot_count());
    if (native::sh_scene_word_bit_1_set() != 0 || nm::hud_panels_enabled() == 0) {
        u32 base = 0;
        // HUD hidden: hide all digits.
        for (u32 i = 0; i < max_players; ++i) {
            u32 rec = base;
            for (u32 j = 0; j < 3u; ++j) {
                u32 dobj = *P<u32>(nm::addr::hud_number_draw_objects + rec);
                *P<s32>(dobj) = *P<s32>(dobj) | 0x80;
                rec += 0xDCu;
            }
            base += 0x294u;
        }
        return;
    }

    s32 mf = nm::match_flags();
    u32 limit = max_players;
    if (!(mf & 0x4000)) {
        limit = (mf & 0x8000) ? 3u : 2u;
    }
    if (limit == 0) {
        return;
    }

    u32 bone_off = 0;
    u32 cache_ptr = nm::addr::rw_rumble_count_digits;
    u32 y_off = 0;
    u32 place_2p = nm::addr::player_hud_count_places_2p;
    u32 place_4p = nm::addr::player_hud_count_places_2p;
    u32 cnt_ptr = counts.a;
    u32 end_2p = nm::addr::player_hud_count_places_2p + limit * 4u;

    // For each counter position.
    do {
        s32 val = (s32)*P<s16>(cnt_ptr);
        if (val >= 0) {
            if (val >= 0x64) val = 0x63;
            s32 mf2 = nm::match_flags();
            u32 sx;
            u16 sy;
            if (mf2 & 0x4000) {
                sx = *P<u16>(place_4p);
                sy = *P<u16>(nm::addr::player_hud_count_y_by_player + y_off);
            } else if (mf2 & 0x8000) {
                sx = *P<u16>(place_4p);
                sy = *P<u16>(nm::addr::hud_count_x_places + y_off);
            } else {
                sx = *P<u16>(place_2p);
                sy = nm::hud_count_x_place_1();
            }
            s32 y_pos = (s32)(s16)sy;
            u32 dig_off = 0;
            u32 cp = cache_ptr;
            s32 cur_val = val;
            // Rebuild changed digit pictures.
            for (u32 d = 0; d < 2u; ++d) {
                s32 q = cur_val / 10;
                s32 digit = cur_val - q * 10;
                if ((s32)*P<s8>(cp) != digit) {
                    *P<s8>(cp) = (s8)digit;
                    native::maf_build_picture_display_list((s32)(nm::addr::player_hud_number_bones + bone_off + dig_off), (s32)(nm::addr::hud_digit_pictures + (u32)(digit * 8)), (f32)(s32)(s16)sx, htm_f32_bits((f32)y_pos));
                }
                cur_val = q;
                sx -= 0xEu;
                dig_off += 0xDCu;
                ++cp;
            }
            u32 rec = bone_off;
            for (u32 k = 0; k < 2u; ++k) {
                u32 dobj = *P<u32>(nm::addr::hud_number_draw_objects + rec);
                *P<s32>(dobj) = *P<s32>(dobj) & ~0x80;
                rec += 0xDCu;
            }
        } else {
            u32 rec = bone_off;
            for (u32 k = 0; k < 2u; ++k) {
                u32 dobj = *P<u32>(nm::addr::hud_number_draw_objects + rec);
                *P<s32>(dobj) = *P<s32>(dobj) | 0x80;
                rec += 0xDCu;
            }
        }
        bone_off += 0x294u;
        cache_ptr += 3u;
        y_off += 2u;
        place_2p += 4u;
        place_4p += 2u;
        cnt_ptr += 2u;
    } while (place_2p < end_2p);
}

// Host-span mirror of wrs_wobble_plate_corners.
static void htm_wobble_plate_corners_native(s32 phase, s32& x0, s32& x1, s32& y0, s32& y1) {
    s32 p3 = phase - 3;
    s32 p4 = p3 - 1;
    x0 -= *P<s32>(nm::addr::f64_160_28 + (u32)((phase & 0xF) * 4));
    x1 += *P<s32>(nm::addr::f64_160_28 + (u32)((p3 & 0xF) * 4));
    y0 -= *P<s32>(nm::addr::f64_160_28 + (u32)((p4 & 0xF) * 4));
    y1 += *P<s32>(nm::addr::f64_160_28 + (u32)(((p4 - 3) & 0xF) * 4));
}

// Host-span mirror of brc_fill_quad_vertices_from_spans.
static void htm_fill_quad_vertices_from_spans_native(u32 v, s32 x0, s32 x1, s32 y0, s32 y1, s32 s0, s32 t0, s32 s1, s32 t1) {
    s16 sf0 = (s16)(s0 << 5), sf1 = (s16)(s1 << 5);
    s16 tf0 = (s16)(t0 << 5), tf1 = (s16)(t1 << 5);
    nm::view::VertexView(v)[0].x() = (s16)x0; nm::view::VertexView(v)[0].y() = (s16)y0; nm::view::VertexView(v)[0].z() = 0; nm::view::VertexView(v)[0].s() = sf0; nm::view::VertexView(v)[0].t() = tf0;
    nm::view::VertexView(v)[1].x() = (s16)x1; nm::view::VertexView(v)[1].y() = (s16)y0; nm::view::VertexView(v)[1].z() = 0; nm::view::VertexView(v)[1].s() = sf1; nm::view::VertexView(v)[1].t() = tf0;
    nm::view::VertexView(v)[2].x() = (s16)x0; nm::view::VertexView(v)[2].y() = (s16)y1; nm::view::VertexView(v)[2].z() = 0; nm::view::VertexView(v)[2].s() = sf0; nm::view::VertexView(v)[2].t() = tf1;
    nm::view::VertexView(v)[3].x() = (s16)x1; nm::view::VertexView(v)[3].y() = (s16)y1; nm::view::VertexView(v)[3].z() = 0; nm::view::VertexView(v)[3].s() = sf1; nm::view::VertexView(v)[3].t() = tf1;
}

// Host-out-param mirror of cfg_load_tinted_menu_picture.
static s32 htm_load_tinted_menu_picture_dl(u32& dl, s32 points, s32 file, s32& out_w, s32& out_h, u8 palette, u8 alpha, s32 tint) {
    u32 gfx = dl;
    const nm::PictureData pd = native::menu_text_picture_data_native(file & 0xFFFF);
    u32 pic = (u32)pd.picture;
    if (pic == 0u) {
        return 0;
    }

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

    s32 pixels = pd.pixels;
    nm::view::GfxView(gfx)[4].w0() = (s32)0xFA000000u; nm::view::GfxView(gfx)[4].w1() = (s32)((u32)alpha | prim_rgb);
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

    s32 w2 = nm::view::PictureFileView(pic).width();
    nm::view::GfxView(gfx)[17].w0() = (s32)((((((w2 >> 1) + 7) >> 3) & 0x1FF) << 9) | 0xF5600000u);
    nm::view::GfxView(gfx)[17].w1() = 0x00080200;

    s32 w3 = nm::view::PictureFileView(pic).width();
    s32 h3 = nm::view::PictureFileView(pic).height();
    nm::view::GfxView(gfx)[18].w0() = (s32)0xF2000000u;
    nm::view::GfxView(gfx)[18].w1() = (s32)(((((w3 - 1) * 4) & 0xFFF) << 12) | (((h3 - 1) * 4) & 0xFFF));

    out_w = nm::view::PictureFileView(pic).width();
    out_h = nm::view::PictureFileView(pic).height();

    nm::view::GfxView(gfx)[19].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[19].w1() = 0;
    dl = gfx + 0xA0u;
    return 1;
}

// func_801249AC (draw_entrant_name_plate)
// Draws an entrant's name plate row: wobbling plate, optional tinted picture, controller
// or belt icon, and the entrant's name (or the appropriate placeholder text) fitted to
// the plate.
void htm_draw_entrant_name_plate(P<P<void>> arg0, P<void> menu_row, P<void> arg2, s32 arg3, s32 arg4, s32 arg6, s32 arg7, s32 arg8) {
    u32 dl = *P<u32>(arg0.a);
    s32 x0 = (s32)nm::view::RowStylePointView(arg2.a)[6].x() + arg6;
    s32 x1 = (s32)nm::view::RowStylePointView(arg2.a)[7].x() + arg6;
    s32 y0 = (s32)nm::view::RowStylePointView(arg2.a)[6].y() + arg7;
    s32 y1 = (s32)nm::view::RowStylePointView(arg2.a)[7].y() + arg7;
    s32 pic_w = 0, pic_h = 0;

    htm_wobble_plate_corners_native((s32)nm::wobble_counter(), x0, x1, y0, y1);

    // Tinted background picture.
    if (!(arg3 & 0x800) && (arg3 & 0x100)) {
        if (htm_load_tinted_menu_picture_dl(dl, nm::menu_vertex_cursor(), 0x4583, pic_w, pic_h, 0xA, (u8)nm::view::MenuRowView(menu_row).alpha(), -1) != 0) {
            u32 gfx = dl;
            s32 vtx = nm::menu_vertex_cursor();
            dl = gfx + 8u;
            nm::view::GfxView(gfx).w0() = 0x01004008;
            nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx);

            s32 vtx2 = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vtx2 + 0x10;
            htm_fill_quad_vertices_from_spans_native((u32)vtx2, x0, x1, y0, y1, 0, 0, pic_w, pic_h);
            nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;

            htm_emit_gfx(dl, 0x07000206u, 0x00000604u);
            htm_emit_gfx(dl, 0xE7000000u, 0x00000000u);
            htm_emit_gfx(dl, 0xE3001001u, 0x00008000u);
            htm_emit_gfx(dl, 0xFA000000u, (u32)nm::view::MenuRowView(menu_row).alpha());
        }
    }

    x0 = (s32)nm::view::RowStylePointView(arg2.a)[0].x() + arg6;
    x1 = (s32)nm::view::RowStylePointView(arg2.a)[3].x() + arg6;
    if (arg8 != 0) {
        y0 = (s32)nm::view::RowStylePointView(arg2.a)[2].y() + arg7;
        y1 = (s32)nm::view::RowStylePointView(arg2.a)[3].y() + arg7;
    } else {
        y0 = (s32)nm::view::RowStylePointView(arg2.a)[0].y() + arg7;
        y1 = (s32)nm::view::RowStylePointView(arg2.a)[1].y() + arg7;
    }
    if (arg4 != 0) {
        native::eng_draw_picture_in_quad_dl(dl, arg4, x0, x1, y0, y1);
    }

    // Overlays: shading, icons and the name text.
    if (!(arg3 & 0x800)) {
        if (arg3 & 0x400) {
            u32 g = dl;
            dl = g + 8u;
            native::ui_write_grey_prim_colour((s32)g, 0x40, (s32)nm::view::MenuRowView(menu_row).alpha());
        }
        y0 = (s32)nm::view::RowStylePointView(arg2.a)[0].y() + arg7;
        y1 = (s32)nm::view::RowStylePointView(arg2.a)[1].y() + arg7;
        s32 idx = arg3 & 0xF;
        if ((arg3 & 0x40) && !(arg3 & 0x10)) {
            if (native::brc_load_menu_picture_rows_dl(dl, (s32)nm::view::MenuRowView(menu_row).choice() * 0x10, 0x20, 0x67) != 0) {
                if (nm::view::MenuRowView(menu_row).label() & 0x80u) {
                    x0 = (s32)nm::view::RowStylePointView(arg2.a)[4].x() + arg6;
                    x1 = (s32)nm::view::RowStylePointView(arg2.a)[1].x() + arg6;
                } else {
                    x0 = (s32)nm::view::RowStylePointView(arg2.a)[2].x() + arg6;
                    x1 = (s32)nm::view::RowStylePointView(arg2.a)[5].x() + arg6;
                }
                if (arg3 & 0x100) {
                    native::core_add_table_wobble_native((s32)nm::wobble_counter(), x0, x1, y0, y1);
                }
                native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x1F, 0xF);
                y0 = (s32)nm::view::RowStylePointView(arg2.a)[0].y() + arg7;
                y1 = (s32)nm::view::RowStylePointView(arg2.a)[1].y() + arg7;
            }
        }
        x0 = (s32)nm::view::RowStylePointView(arg2.a)[1].x() + arg6;
        x1 = (s32)nm::view::RowStylePointView(arg2.a)[2].x() + arg6;
        if (arg3 & 0x200) {
            u32 g = dl;
            dl = g + 8u;
            native::ui_write_grey_prim_colour((s32)g, 0x80, (s32)nm::view::MenuRowView(menu_row).alpha());
        }
        s32 style = 0x30;
        s32 text;
        // Which name to show.
        if (native::ovl_menu_context() == 0xF) {
            text = (s32)(nm::addr::entrant_team_names + (u32)(*P<u8>(nm::addr::entrant_order + (u32)idx) * 0x18u));
        } else if (native::ovl_menu_context() == 0xE && idx >= 0xA) {
            text = nm_arg<s32>(native::story_card_text(0xF15D));
        } else {
            text = native::ovl_entrant_name_text(idx);
            s32 pick_idx = (nm::match_type() & 2) ? (idx * 2) : idx;
            if (native::mn_pick_costume(pick_idx) & 0x10) {
                style = 0x430;
            }
        }
        ArcadeMenuNameTag name_tag{};
        if (arcade_name_art_lookup_text(text, &name_tag)) {
            const std::filesystem::path menu_art = arcade_name_art_menu(name_tag.sup, name_tag.costume, name_tag.is_short);
            if (!menu_art.empty()) {
                const float plate_alpha = float((u8)nm::view::MenuRowView(menu_row).alpha()) / 255.0f;
                if (plate_alpha > 0.005f) {
                    arcade_hd::OverlayCmd c;
                    c.path = menu_art;
                    arcade_name_art_fit_rect(float(x0), float(x1), float(y0), float(y1),
                                             arcade_name_art_png_aspect(menu_art), 0,
                                             &c.x0, &c.x1, &c.y0, &c.y1);
                    c.alpha = plate_alpha;
                    c.rgb = (arg3 & 0x200) ? 0.5f : 1.0f;
                    c.flags = arcade_hd::USE_RSP_MTX;
                    htm_emit_gfx(dl, arcade_hd::G_EX_HD_OVERLAY, arcade_view_queue_hd_overlay(c));
                }
                *arg0 = P<void>(dl);
                return;
            }
        }
        s32 pic = native::tfs_menu_text_picture(text, style);
        if (pic != 0) {
            native::awa_load_shared_palette_dl(dl);
            s32 w = native::qcs_narrow_span_to_width_native(P<void>((u32)pic), x0, x1, 0x60);
            native::rom_draw_menu_picture_in_span_dl(dl, P<void>((u32)pic), x0, x1, y0, y1, 4, w);
        }
    }
    *arg0 = P<void>(dl);
}

// func_80030994 (al_fx_new)
// Creates an audio effect (reverb) from the config's effect type: picks the parameter set,
// allocates the delay line and sections, and gives each section its optional resampler
// (for chorus-style modulation) and low-pass filter.
void htm_al_fx_new(s32 fx, P<void> config, s32 heap) {
    u32 fxu = (u32)fx;
    native::misc_al_filter_new(fx, 0, (s32)nm::addr::fn_al_fx_param_init, 5);
    nm::view::ALFxView(fxu).handler() = (s32)nm::addr::fn_al_fx_pull;
    nm::view::ALFxView(fxu).param_handler() = (s32)nm::addr::fn_al_fx_param;

    u32 params;
    // Parameter table by effect type.
    switch (nm::view::ALSynConfigView(config).fx_type()) {
    case 1: params = nm::addr::al_fx_small_room_params; break;
    case 2: params = nm::addr::al_fx_big_room_params; break;
    case 3: params = nm::addr::al_fx_chorus_params; break;
    case 4: params = nm::addr::al_fx_flange_params; break;
    case 5: params = nm::addr::al_fx_echo_params; break;
    case 6: params = static_cast<u32>(P<void>(nm::view::ALSynConfigView(config).fx_params()).a); break;
    default: params = nm::addr::al_fx_null_params; break;
    }

    nm::view::ALFxView(fxu).section_count() = (u8)nm::view::Span2iView(params).start();
    u8 sec_cnt = nm::view::ALFxView(fxu).section_count();
    nm::view::ALFxView(fxu).length() = nm::view::Span2iView(params).end();
    // Sections and the cleared delay line.
    nm::view::ALFxView(fxu).sections() = native::mem_al_heap_alloc(heap, (s32)sec_cnt, 0x28);
    s32 base = native::mem_al_heap_alloc(heap, nm::view::ALFxView(fxu).length(), 2);
    nm::view::ALFxView(fxu).base() = base;
    nm::view::ALFxView(fxu).input() = base;

    u32 len = (u32)nm::view::ALFxView(fxu).length();
    if (len != 0) {
        u32 idx = 0;
        do {
            *P<s16>(nm::view::ALFxView(fxu).base() + ((idx & 0xFFFFu) * 2u)) = 0;
            ++idx;
        } while ((idx & 0xFFFFu) < len);
    }

    s32 p_idx = 2;
    u32 sec = 0;
    if (nm::view::ALFxView(fxu).section_count() != 0) {
        f64 d16384 = nm::f64_16384_2();
        // Per section: taps, gains, modulation and filter.
        do {
            u32 delay = static_cast<u32>(nm::view::ALFxView(fxu).sections()) + (sec & 0xFFFFu) * 0x28u;
            nm::view::ALDelayView(delay).input() = *P<s32>(params + (u32)((p_idx & 0xFFFF) * 4));
            nm::view::ALDelayView(delay).output() = *P<s32>(params + (u32)(((p_idx + 1) & 0xFFFF) * 4));
            nm::view::ALDelayView(delay).ffcoef() = (s16)*P<s32>(params + (u32)(((p_idx + 2) & 0xFFFF) * 4));
            nm::view::ALDelayView(delay).fbcoef() = (s16)*P<s32>(params + (u32)(((p_idx + 3) & 0xFFFF) * 4));
            nm::view::ALDelayView(delay).gain() = (s16)*P<s32>(params + (u32)(((p_idx + 4) & 0xFFFF) * 4));

            s32 mod_rate = *P<s32>(params + (u32)(((p_idx + 5) & 0xFFFF) * 4));
            if (mod_rate != 0) {
                s32 span = nm::view::ALDelayView(delay).output() - nm::view::ALDelayView(delay).input();
                f64 span_d = (f64)span;
                if (span < 0) span_d += nm::f64_2_pow_32_5();
                nm::view::ALDelayView(delay).rsinc() = (f32)((2.0 * (f64)((f32)mod_rate / 1000.0f)) / (f64)nm::view::ALSynConfigView(config).output_rate());
                s32 mod_depth = *P<s32>(params + (u32)(((p_idx + 6) & 0xFFFF) * 4));
                nm::view::ALDelayView(delay).rsdelta() = 0;
                nm::view::ALDelayView(delay).rsval() = 1.0f;
                nm::view::ALDelayView(delay).rsgain() = (f32)(((f64)(f32)mod_depth / nm::f64_173123p404906676_4()) * span_d);
                s32 rs = native::mem_al_heap_alloc(heap, 1, 0x34);
                nm::view::ALDelayView(delay).rs() = P<void>(rs);                s32 rstate = native::mem_al_heap_alloc(heap, 1, 0x20);
                u32 rsu = static_cast<u32>(P<void>(nm::view::ALDelayView(delay).rs()).a);
                nm::view::ALResamplerView(rsu).state_i() = rstate;
                nm::view::ALResamplerView(rsu).delta_i() = 0;
                nm::view::ALResamplerView(rsu).first() = 1;
            } else {
                nm::view::ALDelayView(delay).rs() = P<void>(0);            }

            s32 lp_idx = p_idx + 7;
            s32 lp_fc = *P<s32>(params + (u32)((lp_idx & 0xFFFF) * 4));
            if (lp_fc != 0) {
                s32 lp = native::mem_al_heap_alloc(heap, 1, 0x30);
                nm::view::ALDelayView(delay).lp() = P<void>(lp);                s32 lstate = native::mem_al_heap_alloc(heap, 1, 8);
                u32 lpu = static_cast<u32>(P<void>(nm::view::ALDelayView(delay).lp()).a);
                nm::view::ALLowPassView(lpu).state() = P<void>(lstate);                nm::view::ALLowPassView(lpu).fc() = (s16)lp_fc;
                s32 half_fc = (s32)nm::view::ALLowPassView(lpu).fc() >> 1;
                nm::view::ALLowPassView(lpu).first() = 1;
                nm::view::ALLowPassView(lpu).gain() = (s16)(0x4000 - half_fc);
                for (s32 k = 7; k >= 0; --k) {
                    *P<s16>(lpu + 0x8u + (u32)(k * 2)) = 0;
                }
                f64 base_f = (f64)(s32)(s16)half_fc / d16384;
                nm::view::LpFilterRecView(lpu).w18() = (s16)half_fc;
                f64 cur_f = base_f;
                for (s32 k = 9; k < 16; ++k) {
                    cur_f *= base_f;
                    *P<s16>(lpu + 0x8u + (u32)(k * 2)) = (s16)LIFT_TRUNC_W_D(cur_f * d16384);
                }
            } else {
                nm::view::ALDelayView(delay).lp() = P<void>(0);            }
            p_idx = lp_idx + 1;
            ++sec;
        } while ((sec & 0xFFFFu) < (u32)nm::view::ALFxView(fxu).section_count());
    }
}

// func_800EFFB8 (cage_climber_hit_outcome)
// Decides what happens to a wrestler hit while climbing the cage: by his position and
// table-driven chances he holds on, is jolted, or falls; damage is applied for the hits
// that connect. `hard` and the attacker's special-ready flag select the chance column.
void htm_cage_climber_hit_outcome(P<void> step, s32 hard) {
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 area10 = (s32)(nm::view::WrestlerView(man).area_bits() & 0x400u);
    if (area10 == 0) {
        return;
    }

    u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    u8 cbits = nm::view::WrestlerView(tgt).cage_bits();
    // Hit from the matching side: hold-on or knock-off roll.
    if (cbits & 1u) {
        if (nm::view::WrestlerView(man).zone_index() == (s32)nm::view::WrestlerView(tgt).corner()) {
            nm::view::WrestlerView(tgt).cage_bits() = (u8)(cbits & 0xFEu);
            u32 man2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            if (nm::view::WrestlerView(man2).cage_bits() & 4u) {
                u32 t1 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                s32 idx = (s32)((nm::view::WrestlerView(t1).meter_flags() >> 1) & 2u);
                if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::cage_climber_hold_on_chances + (u32)idx)) != 0) {
                    native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xC7);
                    return;
                }
            } else {
                u32 t2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                s32 idx = ((hard != 0) ? 2 : 0) | ((nm::view::WrestlerView(t2).meter_flags() & 4u) ? 1 : 0);
                s32 off = idx * 2;
                if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::cage_climber_knock_off_chances + (u32)off)) != 0) {
                    s32 f = native::phys_cage_fall_file(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
                    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), f, 0xE);
                    native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xC6);
                    return;
                }
            }
            tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        }
    }

    u8 cbits3 = nm::view::WrestlerView(tgt).cage_bits();
    u8 cleared = (u8)(cbits3 & 0xFDu);
    if (!(cbits3 & 2u)) {
        return;
    }

    nm::view::WrestlerView(tgt).cage_bits() = cleared;
    // Other hits: damage, then hold on, jolt or fall.
    native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
    u32 man3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if (nm::view::WrestlerView(man3).cage_bits() & 4u) {
        u32 t3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 idx = (s32)((nm::view::WrestlerView(t3).meter_flags() >> 1) & 2u);
        if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::cage_climber_hold_on_chances_2 + (u32)idx)) != 0) {
            native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xC7);
            return;
        }
        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xCA);
        nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).phase() = 2;
    } else {
        u32 t4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 idx = ((hard != 0) ? 2 : 0) | ((nm::view::WrestlerView(t4).meter_flags() & 4u) ? 1 : 0);
        s32 off = idx * 2;
        s32 st;
        if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::cage_climber_jolt_chances + (u32)off)) == 0) {
            st = 0xCA;
        } else {
            s32 f2 = native::phys_cage_fall_file(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), f2, 0xE);
            st = 0xC6;
        }
        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), st);
    }
}

// Host-vector mirror of otf_collide_object_with_walls: sweeps an object's shape points
// against the floor zone's walls, writes the resulting push delta to `delta_out`, and
// applies bounce/damping/sound when a solid wall was hit.
static void htm_collide_object_with_walls_vec(s32 obj_index, nm::Vec3f& delta_out) {
    nm::Vec3f world_pts[16]{};

    const s32 shape_off = obj_index * 0x8C;
    const s32 shape_pt_count = (s32)*P<s8>(nm::addr::object_shape_kind_entry + static_cast<u32>(shape_off));
    const P<void> obj = P<void>((obj_index * 0xB4) + nm::addr::match_objects);
    const nm::Vec3f obj_vel{
        nm::view::Vec3fView(obj + 0x60).x(),
        nm::view::Vec3fView(obj + 0x60).y(),
        nm::view::Vec3fView(obj + 0x60).z(),
    };

    for (s32 i = 0; i < shape_pt_count; ++i) {
        const u32 pt_src = static_cast<u32>(shape_off) + nm::addr::object_shape_points + static_cast<u32>(i * 0xC);
        const nm::Vec3f raw{
            -nm::view::Vec3fView(pt_src).x(),
            nm::view::Vec3fView(pt_src).y(),
            nm::view::Vec3fView(pt_src).z(),
        };
        world_pts[i] = native::math_vec3_add_native(raw, obj_vel);
    }

    {
        const nm::Vec3f obj_xyz{
            nm::view::MatchObjectView(obj).x(),
            nm::view::MatchObjectView(obj).y(),
            nm::view::MatchObjectView(obj).z(),
        };
        world_pts[shape_pt_count] = native::math_vec3_add_native(obj_xyz, obj_vel);
    }

    nm::Vec3f origin{};
    if ((nm::view::MatchObjectView(obj).flags() & 0x30U) != 0U) {
        origin = {
            nm::view::MatchObjectView(obj).kept_x(),
            nm::view::MatchObjectView(obj).kept_y(),
            nm::view::MatchObjectView(obj).kept_z(),
        };
    } else {
        origin = {
            nm::view::MatchObjectView(obj).x(),
            nm::view::MatchObjectView(obj).y(),
            nm::view::MatchObjectView(obj).z(),
        };
    }

    s32 zone_raw = 0;
    native::floor_zone_at_vec(origin.x, origin.z, &zone_raw);
    P<s32> zone_list(zone_raw);

    s32 solid_hits = 0;
    s32 wall_mask = 1;
    if (nm::view::MatchObjectView(obj).kind() == 0x19) {
        wall_mask = 3;
        if (zone_list == P<s32>(LIFT_BASE(arena_zone_fix0, nm::addr::arena_zone_fix0_default, nm::addr::arena_zone_fix0_default))) {
            zone_list = P<s32>(LIFT_BASE(arena_zone_fix4, nm::addr::arena_zone_fix4_default, nm::addr::arena_zone_fix4_default));
        }
        if (zone_list == P<s32>(LIFT_BASE(arena_zone_fix1, nm::addr::arena_zone_fix1_default, nm::addr::arena_zone_fix1_default))) {
            zone_list = P<s32>(LIFT_BASE(arena_zone_fix5, nm::addr::arena_zone_fix5_default, nm::addr::arena_zone_fix5_default));
        }
        if (zone_list == P<s32>(LIFT_BASE(arena_zone_fix2, nm::addr::arena_zone_fix2_default, nm::addr::arena_zone_fix2_default))) {
            zone_list = P<s32>(LIFT_BASE(arena_zone_fix6, nm::addr::arena_zone_fix6_default, nm::addr::arena_zone_fix6_default));
        }
        if (zone_list == P<s32>(LIFT_BASE(arena_zone_fix3, nm::addr::arena_zone_fix3_default, nm::addr::arena_zone_fix3_default))) {
            zone_list = P<s32>(LIFT_BASE(arena_zone_fix7, nm::addr::arena_zone_fix7_default, nm::addr::arena_zone_fix7_default));
        }
    }

    const P<void> obj_pos = obj + 0x44;
    if (zone_list.a != 0) {
        const s32 total_pts = shape_pt_count + 1;
        for (s32 pt_idx = 0; pt_idx < total_pts; ++pt_idx) {
            nm::Vec3f probe = world_pts[pt_idx];
            s32 hit_walls[3] = {0, 0, 0};
            for (s32 hit_idx = 0; hit_idx < 3; ++hit_idx) {
                P<s32> zone_ptr = zone_list;
                hit_walls[hit_idx] = 0;
                s32 span = *zone_ptr;
                while (span != 0 && hit_walls[hit_idx] == 0) {
                    s32 wall = *P<s32>(P<void>(span));
                    for (;;) {
                        nm::Vec3f push_vec{};
                        if (native::maf_segment_hits_wall_quad_native(origin, probe, P<void>(wall), &push_vec, nullptr, wall_mask) != 0) {
                            hit_walls[hit_idx] = wall;
                            probe = native::math_vec3_add_native(probe, push_vec);
                            break;
                        }
                        if (wall == *P<s32>(P<void>(span) + 4)) {
                            break;
                        }
                        wall = nm::view::WallRecordView(wall).next();
                    }
                    if (hit_walls[hit_idx] == 0) {
                        zone_ptr += 4;
                        span = *zone_ptr;
                    }
                }
                if (hit_walls[hit_idx] == 0) {
                    break;
                }
                solid_hits += (s32)*P<u16>(P<void>(hit_walls[hit_idx]) + 0x26) & 1;
            }

            if (hit_walls[0] != 0) {
                const nm::Vec3f shift = native::math_vec3_sub_native(world_pts[pt_idx], probe);
                for (s32 k = pt_idx; k < total_pts; ++k) {
                    world_pts[k] = native::math_vec3_add_native(world_pts[k], shift);
                }
            }
        }
    }

    const nm::Vec3f obj_pos_vec{
        nm::view::Vec3fView(obj_pos).x(),
        nm::view::Vec3fView(obj_pos).y(),
        nm::view::Vec3fView(obj_pos).z(),
    };
    delta_out = native::math_vec3_sub_native(obj_pos_vec, world_pts[shape_pt_count]);

    if ((nm::view::MatchObjectView(obj).kind() != 0x19) && ((nm::view::MatchObjectView(obj).flags() & 4U) != 0U)) {
        if (solid_hits == 0) {
            nm::view::MatchObjectView(obj).flags() = 8U;
        }
    } else if (solid_hits != 0) {
        s32 flags20 = (s32)nm::view::MatchObjectView(obj).flags();
        if ((flags20 & 0x400) != 0) {
            if (((flags20 & 0x800) == 0) && ((nm::view::MatchObjectView(obj).flags_w() & 0x01400000) != 0x01400000)) {
                native::wr_play_object_sound(nm::view::MatchObjectView(obj).last_holder(), obj_index, 2);
            }
            nm::view::MatchObjectView(obj).flags() = (u16)((s32)nm::view::MatchObjectView(obj).flags() | 0x800);
            nm::view::MatchObjectView(obj).velocity_y() = -10.0f;
            return;
        }
        f32 vx = nm::view::MatchObjectView(obj).velocity_x();
        f64 damp = *P<f64>(nm::addr::f64_wall_push_damp);
        f32 vz = nm::view::MatchObjectView(obj).velocity_z();
        s32 obj_kind = nm::view::MatchObjectView(obj).kind();
        nm::view::MatchObjectView(obj).flags() = (u16)(flags20 | 0x400);
        f32 bounce_div = (obj_kind == 0x19) ? 10.0f : 5.0f;
        nm::view::MatchObjectView(obj).velocity_x() = (f32)((f64)vx * damp);
        nm::view::MatchObjectView(obj).velocity_z() = (f32)((f64)vz * damp);
        f32 bounce_vy = native::misc_abs_float(nm::view::MatchObjectView(obj).velocity_y() / bounce_div);
        s32 snd_id = nm::view::MatchObjectView(obj).last_holder();
        nm::view::MatchObjectView(obj).velocity_y() = bounce_vy;
        nm::view::MatchObjectView(obj).unknown_80() = -1.75f;
        native::wr_play_object_sound(snd_id, obj_index, 2);
    }
}

// func_80142190 (move_ladder)
// Per-frame update of a ladder object (kind 0x19): reacts to being stood on, wobbles,
// and when toppling integrates its fall, collides with walls and settles.
void htm_move_ladder(s32 object) {
    u32 mo = nm::addr::match_objects + (u32)(object * 0xB4);
    if (nm::view::MatchObjectView(mo).kind() != 0x19) {
        return;
    }

    u16 fl = nm::view::MatchObjectView(mo).flags();
    // Set up and occupied: legs target or a push from the climber.
    if ((fl & 0x100u) && !(fl & 0x4000u)) {
        s32 tc = nm::view::MatchObjectView(mo).tip_count() + 1;
        nm::view::MatchObjectView(mo).tip_count() = tc;
        if (tc == 0x17) {
            if (nm::view::WrestlerView(nm::addr::wrestler_records)[nm::view::MatchObjectView(mo).last_holder()].state() == 0x8D) {
                native::wr_set_ladder_legs_target(0, 4);
                nm::view::MatchObjectView(mo).flags() = (u16)(nm::view::MatchObjectView(mo).flags() | 0x8000u);
            } else {
                s32 ang = -native::math_add_angles(nm::view::MatchObjectView(mo).angle_58(), nm::view::MatchObjectView(mo).angle_5c());
                if (native::core_chance_in_1000(0x1F4) != 0) {
                    ang = native::math_add_angles(ang, 0x800);
                }
                const nm::Vec3f push_vec = native::math_vector_from_angle_native(ang, 1.0f);
                native::gwm_knock_match_object_vec(object, 2u, push_vec, 0);
            }
        }
    }

    // Wobbling.
    if (nm::view::MatchObjectView(mo).flags() & 0x2000u) {
        if (nm::view::MatchObjectView(mo).wobble_time() & 4) {
            s32 r1 = native::math_random_0_to_999();
            f64 d125 = nm::f64_1p25_11();
            nm::view::MatchObjectView(mo).x() = (f32)((f64)(nm::view::MatchObjectView(mo).wobble_x() + (f32)(r1 % 3)) - d125);
            s32 r2 = native::math_random_0_to_999();
            nm::view::MatchObjectView(mo).z() = (f32)((f64)(nm::view::MatchObjectView(mo).wobble_z() + (f32)(r2 % 3)) - d125);
        } else {
            nm::view::MatchObjectView(mo).x() = nm::view::MatchObjectView(mo).wobble_x();
            nm::view::MatchObjectView(mo).z() = nm::view::MatchObjectView(mo).wobble_z();
        }
        s32 wt = nm::view::MatchObjectView(mo).wobble_time() - 1;
        nm::view::MatchObjectView(mo).wobble_time() = wt;
        if (wt < 0) {
            nm::view::MatchObjectView(mo).flags() = (u16)(nm::view::MatchObjectView(mo).flags() & 0xDFFFu);
        }
    }

    u32 pos_ptr = mo + 0x44u;
    // Falling: integrate motion and rotation, collide, find the tip position.
    if (nm::view::MatchObjectView(mo).flags() & 0x4000u) {
        u32 vel_ptr = mo + 0x60u;
        u32 wob_ptr = mo + 0x28u;
        native::math_vec3_add((s32)pos_ptr, (s32)vel_ptr, (s32)pos_ptr);
        native::math_vec3_add((s32)wob_ptr, (s32)vel_ptr, (s32)wob_ptr);
        native::math_vec3_add((s32)vel_ptr, (s32)(mo + 0x7Cu), (s32)vel_ptr);
        nm::Vec3f push_vec{};
        htm_collide_object_with_walls_vec(object, push_vec);
        native::math_write_vec3(pos_ptr, native::math_vec3_add_native(native::math_read_vec3(pos_ptr), push_vec));
        native::math_write_vec3(wob_ptr, native::math_vec3_add_native(native::math_read_vec3(wob_ptr), push_vec));

        nm::view::MatchObjectView(mo).angle_50() = native::math_add_angles(nm::view::MatchObjectView(mo).angle_50(), nm::view::MatchObjectView(mo).spin_6c());
        nm::view::MatchObjectView(mo).angle_54() = native::math_add_angles(nm::view::MatchObjectView(mo).angle_54(), nm::view::MatchObjectView(mo).spin_70());
        nm::view::MatchObjectView(mo).angle_58() = native::math_add_angles(nm::view::MatchObjectView(mo).angle_58(), nm::view::MatchObjectView(mo).spin_74());
        nm::view::MatchObjectView(mo).spin_6c() = native::math_add_angles(nm::view::MatchObjectView(mo).spin_6c(), nm::view::MatchObjectView(mo).spin_step_88_i());
        nm::view::MatchObjectView(mo).spin_70() = native::math_add_angles(nm::view::MatchObjectView(mo).spin_70(), nm::view::MatchObjectView(mo).spin_step_8c_i());
        nm::view::MatchObjectView(mo).spin_74() = native::math_add_angles(nm::view::MatchObjectView(mo).spin_74(), nm::view::MatchObjectView(mo).spin_step_90());

        s32 a50 = nm::view::MatchObjectView(mo).angle_50();
        if (a50 >= 0) {
            nm::view::MatchObjectView(mo).angle_50() = (a50 < 0x400) ? 0 : 0x800;
        }
        if (nm::view::MatchObjectView(mo).angle_54() >= 0x400) nm::view::MatchObjectView(mo).angle_54() = 0x400;
        if (nm::view::MatchObjectView(mo).angle_54() < -0x3FF) nm::view::MatchObjectView(mo).angle_54() = -0x400;

        f32 rot_mtx[4][4]{};
        f32 yaw_mtx[4][4]{};
        nm::Vec3f tip_offset{};
        f64 d_ang = nm::f64_0p087890625_9();
        native::math_gu_rotate_rpy_f_native(rot_mtx, (f32)((f64)nm::view::MatchObjectView(mo).angle_50() * d_ang), 0.0f, (f32)((f64)nm::view::MatchObjectView(mo).angle_54() * d_ang));
        native::math_gu_rotate_rpy_f_native(yaw_mtx, 0.0f, (f32)((f64)-nm::view::MatchObjectView(mo).angle_5c() * d_ang), 0.0f);
        native::math_mtx_cat_f_native(rot_mtx, yaw_mtx, rot_mtx);
        native::math_mtx_transform_point_native(rot_mtx, 0.0f, 0.0f, 126.0f, tip_offset.x, tip_offset.y, tip_offset.z);
        native::math_write_vec3(pos_ptr, native::math_vec3_add_native(native::math_read_vec3(wob_ptr), tip_offset));

        if (nm::view::MatchObjectView(mo).angle_50() >= 0 || (u32)(nm::view::MatchObjectView(mo).angle_54() + 0x3FF) >= 0x7FFu) {
            nm::view::MatchObjectView(mo).flags() = 0x18u;
            nm::view::MatchObjectView(mo).kept_x() = nm::view::MatchObjectView(mo).x();
            f32 ky = nm::view::MatchObjectView(mo).y();
            nm::view::MatchObjectView(mo).kept_y() = ky;
            nm::view::MatchObjectView(mo).kept_z() = nm::view::MatchObjectView(mo).z();
            nm::view::MatchObjectView(mo).velocity_y() = -5.25f;
            nm::view::MatchObjectView(mo).unknown_80() = -1.75f;
            nm::view::MatchObjectView(mo).kept_y() = (f32)((f64)ky + nm::f64_90_10());
        }
    }
}

// Host-buffer mirror of glc_move_list_entry (big-endian MoveListEntry layout).
static void htm_move_list_entry_host(u8* out, size_t cap, s32 n, P<s16> files) {
    s32 remaining = n;
    for (s32 i = 0; i < 5; ++i) {
        s16 file_idx = *P<s16>(files + (i * 2));
        if (file_idx < 0) {
            continue;
        }
        u32 base = (u32)native::qcs_load_page_text_file((s32)(s16)(file_idx + 0x4B79));
        s32 count = nm::view::DataTableHeaderView(base).count_byte();
        if (remaining >= count) {
            remaining -= count;
            continue;
        }
        u32 p = base + 9u;
        for (s32 skip = 0; skip < remaining; ++skip) {
            u32 s = p + 0xBu;
            while (*P<u8>(s) != 0u) {
                s += 1u;
            }
            p = s + 1u;
        }

        out[0] = nm::view::PackedMoveBytesView(p).b0();
        out[1] = 0u;
        out[2] = nm::view::PackedMoveBytesView(p).b1();
        out[3] = nm::view::PackedMoveBytesView(p).b2();
        out[4] = nm::view::PackedMoveBytesView(p).b3();
        out[5] = nm::view::PackedMoveBytesView(p).b4();
        out[6] = nm::view::PackedMoveBytesView(p).b5();
        out[7] = nm::view::PackedMoveBytesView(p).b6();
        out[8] = nm::view::PackedMoveBytesView(p).b7();
        out[9] = nm::view::PackedMoveBytesView(p).b8();
        s16 word_a = (s16)(((u32)nm::view::PackedMoveBytesView(p).b9() << 8) | (u32)nm::view::PackedMoveBytesView(p).b10());
        if (word_a == -1) {
            word_a = 0;
        }
        out[10] = (u8)((u16)word_a >> 8);
        out[11] = (u8)((u16)word_a & 0xFFu);

        u32 name_ptr = p + 0xBu;
        size_t pos = 0xCu;
        while (pos + 1u < cap) {
            u8 ch = *P<u8>(name_ptr);
            out[pos++] = ch;
            if (ch == 0u) {
                return;
            }
            name_ptr += 1u;
        }
        if (cap > 0xCu) {
            out[cap - 1u] = 0u;
        }
        return;
    }
}

// func_80127BD0 (move_choice_page_enter)
// Entering the move choice page: builds the list of moves for the current slot, sets up
// the scroll list at the current move, shows its info and creates the page widgets.
void htm_move_choice_page_enter(P<void> editor) {
    native::gwm_menu_widget_command(1, 0, 0, 0x80, 0, 3);
    native::awa_fade_move_info(3, 0);
    native::brc_flip_widget_pool();

    // Build the choice list for this slot.
    s32 fslot = native::qcs_subcategory_first_slot(nm::move_category(), nm::move_subcategory(), nm::move_slots_chosen_slot());
    native::ama_move_slot_files((s32)nm::addr::move_slot_file_ids, nm::move_category(), nm::move_subcategory(), nm::move_slots_chosen_slot());

    u32 tbl_entry = nm::addr::move_slot_table + (u32)(fslot * 0x68);
    s32 blk = static_cast<s32>(native::mem_heap_alloc(0x258).a);
    nm::move_choice_entries() = blk;
    s32 cnt = native::lkd_build_move_choice_list(blk, (s32)nm::addr::move_slot_file_ids);

    u32 move_slot_addr = editor.a + (u32)(fslot * 2) + 0x2F6u;
    // Scroll list and info for the current move.
    const u32 list_cfg[13] = {
        (u32)cnt,
        5u,
        0x5Au,
        0x58u,
        0x8Cu,
        0x11u,
        (u32)native::wrs_move_choice_row((s32)*P<s16>(move_slot_addr)),
        0xA8u,
        0u,
        8u,
        0u,
        editor.a,
        nm::addr::fn_row_builder_move_choice,
    };
    native::gla_set_up_scroll_list_host(list_cfg);

    u8 move_entry[0x80]{};
    htm_move_list_entry_host(move_entry, sizeof(move_entry), (s32)*P<s16>(move_slot_addr), P<s16>(nm::addr::move_slot_file_ids));
    native::htm_show_move_info_host(move_entry, 3, 0);

    // Page widgets.
    if (native::gwm_menu_widget_command(1, 0, 0x16, 0, 0, 0) == 0) {
        native::gla_make_picture_widget(1, 0, 0x5A, 0xAE, 0x90, 0xC, 0x49B6, 0x49B5, -1, -1, 0);
        native::gla_make_picture_widget(1, 1, 0x5A, 0xBD, 0x90, 0x12, 0x49B8, 0x49B7, -1, 0, 0);
        native::gla_make_picture_widget(1, 2, 0x5A, 0xCF, 0x90, 0x12, 0x49BA, 0x49B9, -1, 0, 0);
        if (nm::move_pages_went_back() != 0) {
            native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 3);
            native::gwm_menu_widget_command(1, 0, 0xA, -0x2710, 0, 3);
        } else {
            native::gwm_menu_widget_command(1, 0, 0, 0x8005, -0x2710, 3);
        }
    }

    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0, 0);
    *P<s32>(nm::view::EditorStateView(editor).next_screen_words()) = -0x10;
    native::gla_make_text_and_picture_widget(1, 0xD, 0x5A, 0x3A, 9, 0xA, (s32)(tbl_entry + 3u), 5, 0, 5, 0x90, 0x1C, 0x4A16, 0x4A15, -1, -1);
    native::glc_make_symbol_text_widget(0, 0x4F, 0x5A, 0x43, 8, 0xC, (s32)(tbl_entry + 0x3Fu), -1, -1);
    native::gwm_menu_widget_command(1, 0xD, 0xA, -0x2710, 0, 0);
    native::gwm_menu_widget_command(0, 0x4F, 0xA, -0x4E20, 0, 0);
    native::gwm_menu_widget_command(1, 0xD, 0x10, 0xA, 0, 0);
    native::gwm_menu_widget_command(0, 0x4F, 0x10, 0xA, 0, 0);
    nm::page_input_delay() = 0xA;
}

// func_800DACD8 (draw_image_in_tiles)
// Draws a large image as a grid of texture tiles, clipping each tile to the image and to
// the 480x240 screen.
void htm_draw_image_in_tiles_dl(u32& dl, s32 image, s32 format, s32 x, s32 y, s32 image_width, s32 image_height, s32 width, s32 height) {
    u32 gfx = dl;

    s32 tile_rows = (format != 0) ? 0x18 : 0x30;
    s32 dsdy = htm_div(image_height << 10, height);
    f32 scale_y = (f32)((nm::f64_1_21() / (f64)image_height) * (f64)height);
    s32 tile_top = (y < 0) ? -y : 0;
    f32 tile_top_f = 0.0f;

    if (tile_top < image_height) {
        s32 w_m1 = width - 1;
        s32 h_m1 = image_height - 1;
        s32 right_x = x + width - 1;
        u32 rect_word = (u32)((dsdy & 0xFFFF) | 0x04000000);
        do {
            s32 tile_left = (x < 0) ? -x : 0;
            s32 tile_left2 = (x < 0) ? 0 : x;
            // One tile: load, clip and emit the rectangle.
            while (tile_left < width) {
                s32 tl_m1 = tile_left - 1;
                s32 tile_right = tile_left + 0x40;
                if (w_m1 < tile_right) tile_right = w_m1;
                s32 tt_m1 = tile_top - 1;
                s32 tile_bottom = tile_top + tile_rows;
                if (h_m1 < tile_bottom) tile_bottom = h_m1;

                native::gcf_load_texture_tile_dl(gfx, image, format, image_width, static_cast<s32>(tl_m1 & (~tl_m1 >> 31)), static_cast<s32>(tt_m1 & (~tt_m1 >> 31)), tile_right, tile_bottom);

                s32 tr2 = tile_left2 + 0x40;
                if (right_x < tr2) tr2 = right_x;
                f32 tr_f = (f32)tr2;
                if (!(tr_f <= 480.0f)) tr_f = 480.0f;

                f32 y_f = (f32)y;
                f32 tb_y = y_f + (tile_top_f + (f32)tile_rows) * scale_y;
                f32 bot_y = y_f + (f32)h_m1 * scale_y;
                if (!(tb_y <= bot_y)) tb_y = bot_y;
                if (!(tb_y <= 240.0f)) tb_y = 240.0f;

                htm_emit_gfx(gfx,
                    (u32)((((LIFT_TRUNC_W_S(tr_f) * 4) & 0xFFF) << 12) | ((LIFT_TRUNC_W_S(tb_y) * 4) & 0xFFF) | 0xE4000000),
                    (u32)((((LIFT_TRUNC_W_S((f32)tile_left2) * 4) & 0xFFF) << 12) | ((LIFT_TRUNC_W_S(y_f + tile_top_f * scale_y) * 4) & 0xFFF)));
                htm_emit_gfx(gfx,
                    0xE1000000u,
                    (u32)((LIFT_TRUNC_W_S((f32)tile_left * 32.0f) << 16) | (LIFT_TRUNC_W_S((f32)tile_top * 32.0f) & 0xFFFF)));
                htm_emit_gfx(gfx, 0xF1000000u, rect_word);

                tile_left += 0x40;
                tile_left2 += 0x40;
            }
            tile_top += tile_rows;
            tile_top_f += (f32)tile_rows;
        } while (tile_top < image_height);
    }

    dl = gfx;
}

void htm_draw_image_in_tiles(P<P<void>> display_list, s32 image, s32 format, s32 x, s32 y, s32 image_width, s32 image_height, s32 width, s32 height) {
    u32 dl = *P<u32>(display_list.a);
    htm_draw_image_in_tiles_dl(dl, image, format, x, y, image_width, image_height, width, height);
    *display_list = P<void>(dl);
}

// func_801442F8 (check_landing_on_objects)
// When a wrestler's landing frame is reached, tests his body segments against every
// loose object's collision quads and, for the heaviest hit, plays the object sound and
// sets the matching impact flag.
void htm_check_landing_on_objects(void) {
    s32 count = nm_slot_count();
    nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);

    for (s32 w = 0; w < count; ++w) {
        auto wrestler = wrestlers[w];
        if (wrestler.superstar_s() != -1) {
            u8 ev = wrestler.anim_rec_byte(0xAu);
            if (ev != 0 && (s32)wrestler.anim_frame() == (s32)ev) {
                s32 best_weight = 0;
                s32 best_obj = 0;
                u32 mo_off = 0;
                // Test each free object on the floor.
                for (s32 i = 0; i < 7; ++i) {
                    s32 kind = nm::view::MatchObjectView(nm::addr::match_objects + mo_off).kind();
                    if (kind != -1 && nm::view::MatchObjectView(nm::addr::match_objects + mo_off).held_by() == -1) {
                        u16 mfl = nm::view::MatchObjectView(nm::addr::match_objects + mo_off).flags();
                        if ((mfl & 4u) && !(mfl & 0x4000u)) {
                            nm::WallQuad quads[2]{};
                            native::cfg_build_object_wall_quads_native(i, quads);
                            if (nm::object_landing_body_point_pairs() != -1) {
                                s32 p_idx = 0;
                                for (;;) {
                                    s8 bp_id = *P<s8>(nm::addr::object_landing_body_point_pairs + (u32)p_idx);
                                    f32 px, py, pz;
                                    if (bp_id == 0) {
                                        px = wrestler.body_quad_x();
                                        py = wrestler.pos_y_118();
                                        pz = wrestler.body_quad_z();
                                    } else {
                                        const u32 bidx = static_cast<u32>(bp_id - 1) * 3u;
                                        px = wrestler.body_pt(bidx);
                                        py = wrestler.body_pt(bidx + 1u);
                                        pz = wrestler.body_pt(bidx + 2u);
                                    }
                                    const nm::Vec3f to{px, (f32)((f64)py - nm::f64_45_2()), pz};
                                    const nm::Vec3f from{px, (f32)((f64)py + nm::f64_90_12()), pz};
                                    if (native::maf_segment_hits_wall_quad_wall(from, to, quads[0], nullptr, nullptr, 0) != 0) {
                                        break;
                                    }
                                    if (native::maf_segment_hits_wall_quad_wall(to, from, quads[0], nullptr, nullptr, 0) != 0) {
                                        break;
                                    }
                                    ++p_idx;
                                    if (*P<s8>(nm::addr::object_landing_body_point_pairs + (u32)p_idx) == -1) {
                                        break;
                                    }
                                }
                                if (*P<s8>(nm::addr::object_landing_body_point_pairs + (u32)p_idx) != -1) {
                                    s32 wt = (s32)*P<u8>(nm::addr::match_object_landing_weights + (u32)kind);
                                    if (best_weight < wt) {
                                        best_weight = wt;
                                        best_obj = i;
                                    }
                                }
                            }
                        }
                    }
                    mo_off += 0xB4u;
                }
                // Sound and impact kind for the object hit.
                if (best_weight != 0) {
                    s32 snd = native::wr_play_object_sound(w, best_obj, 4);
                    u16 bit;
                    if (snd == 0x2F) bit = 4u;
                    else if (snd >= 0x30) bit = (snd == 0x37) ? 0x20u : 2u;
                    else if (snd != 0) bit = (snd == 0x28) ? 8u : 2u;
                    else bit = 0x10u;
                    wrestler.flags_8e() = (u16)(wrestler.flags_8e() | bit);
                }
            }
        }
    }
}

// func_800DF994 (load_ci_texture_block)
// Emits the load commands for a colour-indexed texture block (4-bit or 8-bit) with
// clamped texture coordinates.
void htm_load_ci_texture_block_dl(u32& gfx, s32 is_8bit, s32 width, s32 height, s32 pixels, s32 palette) {
    u32 tile_w0;
    if (is_8bit & 1) {
        htm_emit_gfx(gfx, 0xFD100000u, (u32)palette - 0x80000000u);
        htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF0000000u, 0x073FC000u);
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xFD500000u, (u32)pixels - 0x80000000u);
        htm_emit_gfx(gfx, 0xF5500000u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

        s32 w_q = (width < 0 ? width + 7 : width) >> 3;
        s32 dxt_num = (w_q > 0) ? (w_q + 0x7FF) : 0x800;
        s32 texels = ((width * height + 1) >> 1) - 1;
        if (texels >= 0x800) texels = 0x7FF;
        s32 dxt = (w_q > 0) ? ((dxt_num / w_q) & 0xFFF) : (dxt_num & 0xFFF);
        htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        tile_w0 = (u32)(((((width + 7) >> 3) & 0x1FF) << 9) | 0xF5480000);
    } else {
        htm_emit_gfx(gfx, 0xFD100000u, (u32)palette - 0x80000000u);
        htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xFD500000u, (u32)pixels - 0x80000000u);
        htm_emit_gfx(gfx, 0xF5500000u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

        s32 w_q = (width < 0 ? width + 15 : width) >> 4;
        s32 dxt_num = (w_q > 0) ? (w_q + 0x7FF) : 0x800;
        s32 texels = ((width * height + 3) >> 2) - 1;
        if (texels >= 0x800) texels = 0x7FF;
        s32 dxt = (w_q > 0) ? ((dxt_num / w_q) & 0xFFF) : (dxt_num & 0xFFF);
        htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        tile_w0 = (u32)((((((width >> 1) + 7) >> 3) & 0x1FF) << 9) | 0xF5400000);
    }
    htm_emit_gfx(gfx, tile_w0, 0x00000000u);
    htm_emit_gfx(gfx, 0xF2000000u, (u32)(((((width - 1) * 4) & 0xFFF) << 12) | (((height - 1) * 4) & 0xFFF)));
}

void htm_load_ci_texture_block(P<P<s32>> display_list, s32 is_8bit, s32 width, s32 height, s32 pixels, s32 palette) {
    u32 gfx = *P<u32>(display_list.a);
    htm_load_ci_texture_block_dl(gfx, is_8bit, width, height, pixels, palette);
    *display_list = P<s32>(gfx);
}

// func_800DFD84 (load_ci_texture_block_wrapped)
// Same as htm_load_ci_texture_block but with wrapping texture coordinates.
void htm_load_ci_texture_block_wrapped_dl(u32& dl, s32 is_8bit, s32 width, s32 height, s32 pixels, s32 palette, s32 wrap_s, s32 wrap_t, s32 mask_s, s32 mask_t) {
    u32 gfx = dl;
    u32 wrap_bits = (u32)(((wrap_t & 3) << 18) | ((mask_t & 0xF) << 14) | ((wrap_s & 3) << 8) | ((mask_s & 0xF) << 4));
    u32 tile_w0;
    if (is_8bit & 1) {
        htm_emit_gfx(gfx, 0xFD100000u, (u32)palette - 0x80000000u);
        htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF0000000u, 0x073FC000u);
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xFD500000u, (u32)pixels - 0x80000000u);
        htm_emit_gfx(gfx, 0xF5500000u, wrap_bits | 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

        s32 w_q = (width < 0 ? width + 7 : width) >> 3;
        s32 dxt_num = (w_q > 0) ? (w_q + 0x7FF) : 0x800;
        s32 texels = ((width * height + 1) >> 1) - 1;
        if (texels >= 0x800) texels = 0x7FF;
        s32 dxt = (w_q > 0) ? ((dxt_num / w_q) & 0xFFF) : (dxt_num & 0xFFF);
        htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        tile_w0 = (u32)(((((width + 7) >> 3) & 0x1FF) << 9) | 0xF5480000);
    } else {
        htm_emit_gfx(gfx, 0xFD100000u, (u32)palette - 0x80000000u);
        htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xFD500000u, (u32)pixels - 0x80000000u);
        htm_emit_gfx(gfx, 0xF5500000u, wrap_bits | 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

        s32 w_q = (width < 0 ? width + 15 : width) >> 4;
        s32 dxt_num = (w_q > 0) ? (w_q + 0x7FF) : 0x800;
        s32 texels = ((width * height + 3) >> 2) - 1;
        if (texels >= 0x800) texels = 0x7FF;
        s32 dxt = (w_q > 0) ? ((dxt_num / w_q) & 0xFFF) : (dxt_num & 0xFFF);
        htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        tile_w0 = (u32)((((((width >> 1) + 7) >> 3) & 0x1FF) << 9) | 0xF5400000);
    }
    htm_emit_gfx(gfx, tile_w0, wrap_bits);
    htm_emit_gfx(gfx, 0xF2000000u, (u32)(((((width - 1) * 4) & 0xFFF) << 12) | (((height - 1) * 4) & 0xFFF)));
    dl = gfx;
}

void htm_load_ci_texture_block_wrapped(P<P<s32>> display_list, s32 is_8bit, s32 width, s32 height, s32 pixels, s32 palette, s32 wrap_s, s32 wrap_t, s32 mask_s, s32 mask_t) {
    u32 dl = *P<u32>(display_list.a);
    htm_load_ci_texture_block_wrapped_dl(dl, is_8bit, width, height, pixels, palette, wrap_s, wrap_t, mask_s, mask_t);
    *P<u32>(display_list.a) = dl;
}

// func_80145B2C (break_league_ties)
// Breaks ties in a league table using head-to-head results between the tied entrants.
// Returns a bit mask of the entrants that rank ahead.
s32 htm_break_league_ties_host(u16* results, s32 count) {
    s32 grp_id[16]{};
    s32 grp_pts[16]{};
    u16 tmp1[0x78]{};
    u16 tmp2[0x78]{};

    auto h2h_result = [&](u16* table, s32 a, s32 b, s32 flag) -> s32 {
        s32 idx = 0;
        if (table[idx] != 0) {
            return 0;
        }
        u16 val;
        if (a < b) {
            val = (flag != 0) ? 2u : 1u;
        } else {
            val = (flag == 0) ? 2u : 1u;
        }
        table[idx] = val;
        return 1;
    };

    auto count_wins = [&](const u16* table) {
        s16 n = nm::entrant_count();
        if (n <= 0) {
            return;
        }
        for (s32 i = 0; i < nm::entrant_count(); ++i) {
            grp_pts[i] = 0;
            for (s32 j = 0; j < nm::entrant_count(); ++j) {
                s32 g = grp_id[i];
                u16 r = table[0];
                if (g < j && r == 1u) {
                    grp_pts[i] += 2;
                } else if (j < g && r == 2u) {
                    grp_pts[i] += 2;
                } else if (r == 3u) {
                    grp_pts[i] += 1;
                }
            }
        }
    };

    s32 mask = 0;
    s32 ec = (s32)nm::entrant_count();
    // For each entrant, tally results against the others...
    for (s32 i = 0; i < ec; ++i) {
        std::memcpy(tmp1, results, sizeof(tmp1));
        s32 ec4 = (s32)nm::entrant_count();
        for (s32 j = 0; j < ec4; ++j) {
            grp_id[j] = j;
        }
        s32 sum_i = 0;
        ec4 = (s32)nm::entrant_count();
        for (s32 k = 0; k < ec4; ++k) {
            sum_i += h2h_result(tmp1, i, k, count ^ 1);
        }
        if (count == 0) {
            mask |= (1 << (i & 31));
        }
        count_wins(tmp1);

        s32 ec2 = (s32)nm::entrant_count();
        s32 bit = 1 << (i & 31);
        // ...and compare with every other entrant.
        for (s32 j = 0; j < ec2; ++j) {
            if (j != i) {
                std::memcpy(tmp2, tmp1, sizeof(tmp1));
                s32 sum_j = 0;
                s32 ec3 = (s32)nm::entrant_count();
                for (s32 k = 0; k < ec3; ++k) {
                    sum_j += h2h_result(tmp2, j, k, count);
                }
                count_wins(tmp2);
                s32 w_i = grp_pts[i];
                s32 w_j = grp_pts[j];
                if (count != 0) {
                    if (w_i < w_j) {
                        mask |= bit;
                    }
                } else if (sum_j != 0 || sum_i != 0) {
                    if (!(w_j < w_i)) {
                        mask &= ~bit;
                    }
                } else {
                    if (w_i < w_j) {
                        mask &= ~bit;
                    }
                }
            }
            ec2 = (s32)nm::entrant_count();
        }
        ec = (s32)nm::entrant_count();
    }
    return static_cast<s32>((u32)(u8)(mask & 0xFF));
}

s32 htm_break_league_ties(s32 results, s32 count) {
    u16 host_results[0x78]{};
    if (nm::entrant_count() > 0) {
        for (u32 m = 0; m < 0x78u; ++m) {
            host_results[m] = *P<u16>((u32)results + m * 2u);
        }
    }
    return htm_break_league_ties_host(host_results, count);
}

// func_800DE6EC (free_match_hud)
// Frees everything the match HUD allocated: panel meshes, digit and popup pictures,
// count-out and Rumble countdown parts, palettes and the per-player parts.
void htm_free_match_hud(void) {
    ::game::free_rumble_final_hud();
    u32 count = static_cast<u32>(nm_slot_count());
    u32 off = 0;
    for (u32 i = 0; i < count; ++i) {
        u32 rec = nm::addr::player_hud_number_bones;
        for (u32 j = 0; j < 3u; ++j) {
            native::menu_free_bone_mesh_and_list((s32)(off + rec));
            rec += 0xDCu;
        }
        off += 0x294u;
    }
    for (u32 k = 0; k < 5u; ++k) {
        native::menu_free_bone_mesh_and_list((s32)(nm::addr::hud_extra_bones + k * 0xDCu));
    }
    for (u32 k = 0; k < 0xBu; ++k) {
        native::eng_free_two_blocks((s32)(nm::addr::hud_digit_pictures + k * 8u));
    }
    for (u32 k = 0; k < 3u; ++k) {
        native::sls_free_part_buffers((s32)(nm::addr::pin_count_sprite_1 + k * 0x34u));
        native::sls_free_part_buffers((s32)(nm::addr::pin_count_sprite_b_1 + k * 0x34u));
    }
    for (u32 g = 0; g < 2u; ++g) {
        u32 g_off = g * 0x208u;
        for (u32 k = 0; k < 0xAu; ++k) {
            native::sls_free_part_buffers((s32)(nm::addr::count_out_first_digit_parts + g_off + k * 0x34u));
            native::sls_free_part_buffers((s32)(nm::addr::count_out_digit_parts_b + g_off + k * 0x34u));
        }
    }
    for (u32 k = 0; k < 0xCu; ++k) {
        native::eng_free_two_blocks((s32)(nm::addr::rumble_countdown_pictures + k * 8u));
    }
    native::sls_free_part_buffers((s32)nm::addr::rumble_countdown_part);
    native::sls_free_part_buffers((s32)nm::addr::rumble_countdown_frame_part);
    for (u32 k = 0; k < count; ++k) {
        native::eng_free_two_blocks((s32)(nm::addr::hud_player_picture_copies + k * 8u));
    }
    for (u32 k = 0; k < 2u; ++k) {
        native::eng_free_two_blocks((s32)(nm::addr::player_hud_source_pictures + k * 8u));
    }
    for (u32 k = 0; k < 0x14u; ++k) {
        native::eng_free_two_blocks((s32)(nm::addr::hud_palette_pairs + k * 8u));
    }
    native::eng_free_two_blocks((s32)nm::addr::player_hud_mark_picture);
    native::eng_free_two_blocks((s32)nm::addr::player_hud_special_picture);
    native::eng_free_two_blocks((s32)nm::addr::player_hud_danger_picture);
    for (u32 k = 0; k < 4u; ++k) {
        native::eng_free_two_blocks((s32)(nm::addr::hud_panel_picture_pairs + k * 8u));
    }
    for (u32 k = 0; k < count; ++k) {
        u32 p_off = k * 0x34u;
        native::sls_free_part_buffers((s32)(nm::addr::player_hud_panel_parts + p_off));
        native::sls_free_part_buffers((s32)(nm::addr::player_hud_spirit_bar_parts + p_off));
        native::sls_free_part_buffers((s32)(nm::addr::player_hud_mark_parts + p_off));
        native::sls_free_part_buffers((s32)(nm::addr::player_hud_special_parts + p_off));
        native::sls_free_part_buffers((s32)(nm::addr::player_hud_danger_parts + p_off));
        native::sls_free_part_buffers((s32)(nm::addr::hud_player_quad3_parts + p_off));
        native::sls_free_part_buffers((s32)(nm::addr::player_hud_name_plate_parts + p_off));
    }
    native::sls_free_part_buffers((s32)nm::addr::hud_top_left_quad_part);
    native::qcs_clear_hud_message_and_sprites();
}

// func_8000CAF8 (stamp_picture_on_part)
// Stamps a picture onto a band of rows of a model part's texture (same width required),
// writing only its opaque pixels, and merges the palette.
void htm_stamp_picture_on_part(P<void> part, s32 picture, s32 palette, s32 first_colour, u8 colours, s32 row, s8 start_row) {
    s32 srow = (s32)start_row & (~(s32)start_row >> 31);
    u8 row_b = (u8)row;
    if (((picture & 0xFFFF) != 0) && ((palette & 0xFFFF) != 0)) {
        s32 pic_id = picture & 0xFFFF;
        // Read the picture and palette files.
        const nm::FileInfo pic_info = native::files_info_native((u32)pic_id);
        u32 pic_data = (u32)static_cast<s32>(native::mem_heap_alloc(pic_info.size).a);
        native::files_read_native(pic_id, (s32)pic_data);

        s32 pal_id = palette & 0xFFFF;
        const nm::FileInfo pal_info = native::files_info_native((u32)pal_id);
        u32 pal_data = (u32)static_cast<s32>(native::mem_heap_alloc(pal_info.size).a);
        native::files_read_native(pal_id, (s32)pal_data);

        s32 w = (s32)(s16)(1 << (nm::view::PartPicHeaderView(pic_data).width() & 31));
        s32 h = (s32)(s16)(1 << (nm::view::PartPicHeaderView(pic_data).height() & 31));
        if (w == (s32)nm::view::ModelPartView(part).texture_width()) {
            s32 th = (s32)nm::view::ModelPartView(part).texture_height();
            // Row range to stamp.
            if (th >= (s32)(s8)row) {
                s32 rows_to_copy;
                if ((s32)(s8)srow != 0) {
                    s32 rem = th - (s32)(s8)srow;
                    rows_to_copy = rem & (~(s32)(s16)rem >> 31);
                } else {
                    s32 r = (s32)(s8)row;
                    if (row & 0x80) r = -r;
                    s32 rem = th - r;
                    rows_to_copy = (h < (s32)(s16)rem) ? h : rem;
                }
                u32 dst = static_cast<u32>(nm::view::ModelPartView(part).picture()) + 8u;
                u32 src = pic_data + 8u;
                s32 half_w = (w + (s32)((u32)w >> 31)) >> 1;
                if ((s32)(s8)srow == 0) {
                    s32 rs = (s32)(s8)row_b;
                    if (rs >= 0) {
                        dst += (u32)(rs * w);
                    } else {
                        src -= (u32)(rs * half_w);
                    }
                } else {
                    s32 sr = (s32)(s8)srow;
                    src += (u32)(sr * half_w);
                    dst += (u32)(sr * w);
                }
                s32 rows_n = (s32)(s16)rows_to_copy;
                if (rows_n != 0) {
                    s32 max_c = (s32)colours - 1;
                    u32 max_cu = (u32)colours - 1u;
                    // Copy opaque pixels.
                    for (u32 i = 0; i < (u32)rows_n; ++i) {
                        for (u32 j = 0; j < (u32)half_w; ++j) {
                            u8 sb = *P<u8>(src);
                            u32 hi = sb >> 4;
                            if (max_c < (s32)hi) hi = max_cu;
                            if (*P<u16>(pal_data + (hi & 0xFFu) * 2u) != 0) {
                                nm::view::S8PairView(dst).first() = (s8)(hi + (u32)first_colour);
                            }
                            s32 lo = (s32)(sb & 0xFu);
                            if (max_c < lo) lo = (s32)max_cu;
                            if (*P<u16>(pal_data + ((u32)lo & 0xFFu) * 2u) != 0) {
                                nm::view::S8PairView(dst).second() = (s8)(lo + first_colour);
                            }
                            dst += 2u;
                            ++src;
                        }
                    }
                }
                s32 req = (s32)colours * 2;
                s32 dst_off = (first_colour & 0xFF) * 2;
                s32 pal_sz = pal_info.size;
                // Merge palette entries.
                if (pal_sz < (req & 0xFF)) req = pal_sz;
                s32 limit = 0x200 - dst_off;
                s32 copy_n = ((req & 0xFF) < limit) ? (req & 0xFF) : limit;
                s32 cn = (s32)(s16)copy_n;
                u32 pdst = static_cast<u32>(nm::view::ModelPartView(part).palette()) + (u32)dst_off;
                for (u32 k = 0; k < (u32)cn; ++k) {
                    *P<u8>(pdst + k) = *P<u8>(pal_data + k);
                }
                if (nm::greyscale_mode() == 1u) {
                    native::agm_palette_to_greyscale((s32)(static_cast<u32>(nm::view::ModelPartView(part).palette()) + (u32)dst_off), static_cast<s32>((((s32)(s16)copy_n + (s32)((u32)(copy_n << 16) >> 31)) >> 1) & 0xFFFF));
                }
            }
        }
        native::mem_heap_free((s32)pal_data);
        native::mem_heap_free((s32)pic_data);
    }
}

// func_80105FC8 (ai_plan_62_dive_over_ropes)
// Plan 62: dive over the ropes at a target outside. Step 0 runs at the ropes (or walks
// clear first), the later steps follow the run, the dive and the landing, ending the
// plan whenever the situation is not the expected one.
void htm_ai_plan_62_dive_over_ropes(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    u32 pstep = static_cast<u32>(nm::view::AiRecordView(rec).plan_step());
    if (pstep >= 5u) {
        return;
    }
    switch (pstep) {
    // Step 0: target must be outside; start the run.
    case 0: {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        if (!(nm::view::WrestlerView(tgt).area_bits() & 4u)) {
            native::ai_set_plan(0);
            break;
        }
        u32 rec1 = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::view::AiRecordView(rec1).target_situation() == 0x30) {
            native::ai_set_plan(0);
            break;
        }
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 mb = nm::view::MatchInfoView(nm::view::WrestlerView(w).match_info()).move_bits() & 4;
        if (mb != 0) {
            if (native::caa_ai_run_at_ropes_toward_target() == 0) {
                native::ai_set_plan(0);
            }
        } else {
            f32 dist = native::math_distance_to_rope_side((s32)nm::view::AiRecordView(rec1).target_vector_quadrant(), (s32)nm::addr::ai_own_x);
            if (nm::f64_260_2() < (f64)dist) {
                u32 r8 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 np = (s32)(static_cast<u32>(nm::view::AiRecordView(r8).plan_step()) + 1u);
                nm::view::AiRecordView(r8).plan_step() = (u32)np;
            } else {
                u32 r5 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(r5).buttons_held() = *P<u16>(nm::addr::side_stick_bits_2 + (u32)(nm::view::AiRecordView(r5).target_vector_quadrant() * 2));
            }
        }
        break;
    }
    case 1: {
        u32 r6 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(r6).buttons_held() = 4u;
        nm::view::AiRecordView(r6).plan_step() = static_cast<u32>(nm::view::AiRecordView(r6).plan_step()) + 1u;
        break;
    }
    // Steps 2-3: running and diving.
    case 2: {
        u32 r2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 sit = nm::view::AiRecordView(r2).own_situation();
        if (sit == 4) {
            nm::view::AiRecordView(r2).plan_step() = 4;
        } else if (sit < 5) {
            if (sit != 2) {
                native::ai_set_plan(0);
            } else {
                nm::view::AiRecordView(r2).buttons_held() = (s16)0x8000;
            }
        } else {
            if (sit != 0x1A) {
                native::ai_set_plan(0);
            } else {
                s32 np = nm::view::AiRecordView(r2).plan_step() + 1;
                nm::view::AiRecordView(r2).plan_step() = np;
            }
        }
        break;
    }
    case 3: {
        u32 r7 = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::view::AiRecordView(r7).own_situation() != 0x1A) {
            native::ai_set_plan(0);
        }
        break;
    }
    // Step 4: after the dive.
    case 4: {
        u32 r3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 sit = nm::view::AiRecordView(r3).own_situation();
        if (sit == 4) {
        } else if (sit < 5) {
            if (sit != 2) {
                native::ai_set_plan(0);
            } else {
                nm::view::AiRecordView(r3).buttons_held() = 0x10;
                nm::view::AiRecordView(r3).buttons_pressed() = 0x10;
            }
        } else if (sit == 5) {
            if (nm::ai_personality_2() != 2) {
                u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
                s32 mf = (s32)(nm::view::WrestlerView(w).meter_flags() & 2u);
                if (mf == 0) {
                    native::rom_ai_pick_taunt_stick_direction();
                }
            }
        } else {
            if (sit != 0x2B) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    }
}

// func_800E45A0 (fill_save_with_defaults)
// Rebuilds the whole save image with factory defaults: roster records and movesets,
// options and button layouts, roster pages, rules presets, and cleared records.
void htm_fill_save_with_defaults(void) {
    // Reuse save_image + 0x7018 as temporary 12-byte rules scratch; cleared immediately after.
    u32 rows_buf = nm::ref<u32>(nm::addr::save_image) + 0x7018u;

    u32 rec = nm::ref<u32>(nm::addr::save_image);
    // Default superstars and movesets.
    for (s32 sup = 1; sup < 0x54; ++sup) {
        u32 dst = rec;
        for (s32 i = 0; i < 4; ++i) {
            s32 crec = native::roster_record(sup, i);
            native::hooks_pack_record((s32)dst, crec);
            dst += 0x44u;
        }
        rec += 0x114u;
    }

    u32 ms_off = 0x5AF0u;
    for (s32 j = 0; j < 0x13; ++j) {
        s32 ms = native::roster_moves(j + 0x41);
        native::hooks_pack_moves((s32)(nm::ref<u32>(nm::addr::save_image) + ms_off), ms);
        ms_off += 0xDCu;
    }

    for (s32 k = 0; k < 7; ++k) {
        *P<u8>(nm::addr::option_9468 + (u32)k) = *P<u8>(nm::addr::default_option_bytes + (u32)k);
    }

    nm::ref<s8>(nm::addr::select_arena) = 0;
    // Options and button layouts.
    nm::option_byte_8() = 0;
    u32 sv = nm::ref<u32>(nm::addr::save_image);
    u32 packed_opts = ((u32)nm::option_9468() & 7u)
        | (((u32)nm::option_9469() & 1u) << 3)
        | (((u32)nm::option_946a() & 1u) << 4)
        | (((u32)nm::camera_mode_option() & 1u) << 5)
        | (((u32)nm::sound_mode_option() & 1u) << 6)
        | (((u32)nm::sound_screen_middle_option() & 7u) << 7)
        | (((u32)nm::music_volume_option() & 3u) << 10);
    nm::view::SaveImageView(sv).options_packed_2() = 0;
    nm::view::SaveImageView(sv).options_packed_0() = (u8)packed_opts;
    nm::view::SaveImageView(sv).options_packed_1() = (s8)(packed_opts >> 8);

    u32 bl_off = 0;
    u32 sv_bl = 0x6B5Bu;
    for (s32 p = 0; p < 4; ++p) {
        native::util_copy_default_button_layout((s32)(nm::addr::button_layouts + bl_off));
        u32 bits = ((u32)*P<u8>(nm::addr::button_layouts + bl_off) & 7u)
            | (((u32)*P<u8>(nm::addr::button_layout_value_1 + bl_off) & 7u) << 3)
            | (((u32)*P<u8>(nm::addr::button_layout_value_2 + bl_off) & 7u) << 6)
            | (((u32)*P<u8>(nm::addr::button_layout_value_3 + bl_off) & 7u) << 9)
            | (((u32)*P<u8>(nm::addr::button_layout_value_4 + bl_off) & 7u) << 12)
            | (((u32)*P<u8>(nm::addr::button_layout_value_5 + bl_off) & 7u) << 15)
            | (((u32)*P<u8>(nm::addr::button_layout_value_6 + bl_off) & 7u) << 18)
            | (((u32)*P<u8>(nm::addr::button_layout_value_7 + bl_off) & 7u) << 21);
        u32 dst = nm::ref<u32>(nm::addr::save_image) + sv_bl;
        nm::view::SaveOptions3View(dst).b0() = (u8)bits;
        nm::view::SaveOptions3View(dst).b1() = (s8)(bits >> 8);
        nm::view::SaveOptions3View(dst).b2() = (s8)(bits >> 16);
        bl_off += 9u;
        sv_bl += 3u;
    }

    native::mem_zero_bytes((s32)(nm::ref<u32>(nm::addr::save_image) + 0x6B67u), 0x19);
    native::sh_load_flag_bits_from_save();
    *P<s8>(nm::ref<u32>(nm::addr::save_image) + 0x6B83u) = 0;
    *P<s32>(nm::ref<u32>(nm::addr::save_image) + 0x6B84u) = 0;
    // Roster pages.
    native::menu_load_names_file();
    native::roster_build_pages_native();
    native::roster_pages_to_save();
    native::mn_free_names_file();

    u32 r_off = 0x6E28u;
    // Rules presets and cleared records.
    for (s32 r = 0; r < 0xE; ++r) {
        native::nm_load_rules_preset(r, (s32)rows_buf);
        u8 kind = *P<u8>(nm::addr::rules_slot_kinds + (u32)r);
        native::wr_pack_rules((s32)(nm::ref<u32>(nm::addr::save_image) + r_off), (s32)rows_buf, (s32)kind);
        r_off += 4u;
    }
    native::nm_load_rules_preset(1, (s32)rows_buf);
    native::mem_zero_bytes((s32)(nm::ref<u32>(nm::addr::save_image) + 0x7018u), 0x10A);
    native::mem_zero_bytes((s32)(nm::ref<u32>(nm::addr::save_image) + 0x6E60u), 0xF9);
    *P<s8>(nm::ref<u32>(nm::addr::save_image) + 0x6F56u) = (s8)0xFF;
    for (s32 p = 0; p < 0xF; ++p) {
        *P<s8>(nm::ref<u32>(nm::addr::save_image) + (u32)(p * 0xE) + 0x6E84u) = (s8)0xFF;
    }
    native::mem_zero_bytes((s32)(nm::ref<u32>(nm::addr::save_image) + 0x6F90u), 0x88);
    *P<s8>(nm::ref<u32>(nm::addr::save_image) + 0x6F91u) = (s8)0xFF;
    u32 ch_off = 0x6BD0u;
    for (s32 c = 0; c < 0x18; ++c) {
        u32 base = nm::ref<u32>(nm::addr::save_image) + ch_off;
        for (s32 b = 3; b >= 0; --b) {
            *P<s8>(base + (u32)b) = (s8)0xFF;
        }
        ch_off += 4u;
    }
    native::mem_zero_bytes((s32)(nm::ref<u32>(nm::addr::save_image) + 0x6D5Cu), 0xC4);
}

// func_801445CC (parameters_page_action)
// Handles an action on the editor's parameters page: opening a parameter for editing,
// or confirming / cancelling, with the row slide animations and cursor bookkeeping.
void htm_parameters_page_action(s32 action) {
    u32 rows = static_cast<u32>(nm::parameters_page_rows());
    if (action == 0x441) {
        if (native::menu_cursor_pick_not_edit_buffer() == 0) {
            native::glc_open_row_choice_list(0x23);
            nm::menu_sound() = 0x413;
        }
        return;
    }

    // Selecting a row: slide the rows and enter edit mode.
    if (action >= 0) {
        u32 r = rows;
        for (s32 i = 0; i < 0x15; ++i) {
            nm::view::MenuRowView(r).flags() = (u16)(nm::view::MenuRowView(r).flags() | 0xAu);
            native::mn_set_row_layer((s32)r, 0);
            r += 0x88u;
        }
        u32 scr_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parameters_screen_record).rows()).a);
        u32 cur_row = scr_rows + (u32)((s32)nm::view::MenuScreenView(nm::addr::parameters_screen_record).cursor() * 0x88);
        nm::view::MenuRowView(cur_row).flags() = (u16)(nm::view::MenuRowView(cur_row).flags() & 0xFFFDu);
        native::menu_start_row_slide((s32)cur_row, 1, 0x10, 0xE0);
        u32 scr_rows2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parameters_screen_record).rows()).a);
        nm::view::MenuRowView(cur_row).x() = nm::view::MenuRowView(scr_rows2)[2u].x();
        nm::view::MenuRowView(cur_row).y() = nm::view::MenuRowView(scr_rows2)[2u].y();
        native::mn_set_row_layer((s32)cur_row, -4);

        u32 r3 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parameters_screen_record).rows()).a);
        u32 row23 = r3 + 23u * 0x88u;
        nm::view::MenuRowView(row23).alpha() = (s8)0xFF;
        nm::view::MenuRowView(row23).flags() = (u16)(nm::view::MenuRowView(row23).flags() & 0xFFF0u);
        native::menu_start_row_slide((s32)row23, 4, 0x50, 0xA0);
        u32 def_ptr = static_cast<u32>(P<void>(nm::view::MenuRowView(cur_row).def()).a);
        nm::view::MenuRowView(row23).x() = (f32)nm::view::RowStylePointView(def_ptr)[0].x();
        nm::view::MenuRowView(row23).y() = (f32)nm::view::RowStylePointView(def_ptr)[0].y();
        nm::view::MenuRowView(row23).label() = 0x5C00u;
        native::mn_set_row_layer((s32)row23, -2);
        nm::view::MenuRowView(row23).kind_data() = (s16)(action - 0x442);

        s16 new_cur;
        if (native::menu_cursor_pick_not_edit_buffer() != 0) {
            nm::view::MenuRowView(row23).choice() = -1;
            nm::view::MenuRowView(row23).label() = (u16)(nm::view::MenuRowView(row23).label() + 1u);
            nm::view::MenuRowView(row23).flags() = (u16)(nm::view::MenuRowView(row23).flags() | 8u);
            new_cur = 0x15;
        } else {
            nm::view::MenuRowView(row23).choice() = 0;
            nm::view::MenuRowView(row23).flags() = (u16)(nm::view::MenuRowView(row23).flags() & 0xFFF7u);
            new_cur = 0x17;
        }
        nm::parameters_screen_cursor() = new_cur;

        u32 r4 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parameters_screen_record).rows()).a);
        u32 row21 = r4 + 21u * 0x88u;
        u32 row22 = r4 + 22u * 0x88u;
        nm::view::MenuRowView(row21).kind_data() = (s16)action;
        native::menu_start_row_slide((s32)row21, 1, 0x10, 0xE0);
        nm::view::MenuRowView(row21).x() = -99.0f;
        native::menu_start_row_slide((s32)row22, 1, 0x10, 0xE0);
        nm::view::MenuRowView(row22).x() = -33.0f;

        for (s32 j = 0; j < 5; ++j) {
            u32 idx = (u32)(((s32)nm::view::MenuRowView(row23).kind_data() * 5) + j) * 2u;
            *P<u16>(nm::addr::choice_list_kept_choice + (u32)(j * 2)) = *P<u16>(nm::addr::parameters_page_preset_values + idx);
        }
        if (action == 0x444) {
            nm::choice_list_value_4() = nm::parameters_page_preset_values_13();
        }
        nm::parameters_page_points_left() = 0;
        return;
    }

    u32 target_row = 0;
    // Leaving edit mode by the kind of exit.
    if (action == -0x443) {
        target_row = static_cast<u32>(nm::parameters_page_rows()) + 0xA18u;
    } else if (action == -0x444) {
        target_row = static_cast<u32>(nm::parameters_page_rows()) + 0xAA0u;
        if (nm::select_state() != 4) {
            nm::select_state() = 1;
        }
    } else if (action == -0x442) {
        target_row = static_cast<u32>(nm::parameters_page_rows()) + 0x990u;
    } else if (action == -0x440) {
        u32 mr = static_cast<u32>(nm::parameters_page_rows());
        u8 b_c9b = nm::view::MenuRowView(mr)[23].flag_63();
        nm::view::MenuRowView(nm::view::MenuRowView(mr)[23u].addr()).kind_data() = 2;
        nm::view::MenuRowView(mr)[23u].choice() = (s8)(b_c9b - 2u);
        native::mem_copy_memory((s32)nm::addr::select_picks_backup, (s32)nm::addr::select_picks, 0x258);
        nm::picks_placed() = (s32)nm::select_cursor_pick() + 1;
    }

    // Slide the rows back.
    if (target_row != 0) {
        native::menu_start_row_slide((s32)target_row, 4, 0x50, 0xA0);
        u32 r5 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parameters_screen_record).rows()).a);
        u32 row23 = r5 + 23u * 0x88u;
        native::menu_start_row_slide((s32)row23, 1, 0x30, 0xC0);
        u32 def_ptr = nm::view::MenuRowView(target_row).def_u();
        nm::view::MenuRowView(row23).x() = (f32)nm::view::RowStylePointView(def_ptr)[0].x();
        nm::view::MenuRowView(row23).y() = (f32)nm::view::RowStylePointView(def_ptr)[0].y();

        u32 r7 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parameters_screen_record).rows()).a);
        u16 clr_mask = (u16)~((native::menu_cursor_pick_not_edit_buffer() == 0) ? 0xAu : 2u);
        for (s32 k = 0; k < 0x12; ++k) {
            nm::view::MenuRowView(r7).flags() = (u16)(nm::view::MenuRowView(r7).flags() & clr_mask);
            r7 += 0x88u;
        }
        for (s32 k = 0x12; k < 0x15; ++k) {
            nm::view::MenuRowView(r7).flags() = (u16)(nm::view::MenuRowView(r7).flags() & 0xFFF5u);
            r7 += 0x88u;
        }
        nm::view::MenuRowView(r7).kind_data() = static_cast<u16>(0);
        native::menu_start_row_slide((s32)r7, 4, 0x50, 0xA0);
        native::menu_start_row_slide((s32)(r7 + 0x88u), 4, 0x50, 0xA0);
    }
}

// func_800F1B90 (draw_story_chart_panel)
// Draws the story chart panel: frame, the link lines between chapters, and a marker for
// every node (current, visited or unseen).
void htm_draw_story_chart_panel(P<P<void>> list, s32 x, s32 y, s32 level) {
    u32 gfx = *P<u32>(list.a);
    htm_emit_gfx(gfx, 0xFA000000u, 0x000000FFu);

    s32 s3 = 0x1E0 - (level * 0xE0) / 255;
    s32 s0 = 0x1E0 - (level << 5) / 255;

    if (native::gta_load_menu_picture_block_dl(gfx, 0x4483) != 0) {
        u32 a0 = (u32)((s3 - 4) << 18);
        u32 a1 = (u32)(s3 << 18);
        u32 a1_2 = (u32)(s0 << 18);
        u32 a0_2 = (u32)((s0 + 4) << 18);
        htm_emit_gfx(gfx, 0x02180000u, a0 | 0xDCu);
        htm_emit_gfx(gfx, 0x02180002u, a1 | 0xDCu);
        htm_emit_gfx(gfx, 0x02180004u, a0 | 0x30Cu);
        htm_emit_gfx(gfx, 0x02180006u, a1 | 0x30Cu);
        htm_emit_gfx(gfx, 0x02180008u, a1_2 | 0xDCu);
        htm_emit_gfx(gfx, 0x0218000Au, a0_2 | 0xDCu);
        htm_emit_gfx(gfx, 0x0218000Cu, a1_2 | 0x30Cu);
        htm_emit_gfx(gfx, 0x0218000Eu, a0_2 | 0x30Cu);
        htm_emit_gfx(gfx, 0xDE000000u, 0x00102C90u);
    }

    if (native::gta_load_menu_picture_block_dl(gfx, 0x1DB) != 0) {
        htm_emit_gfx(gfx, 0xDE000000u, 0x00102CF8u);
        htm_emit_gfx(gfx,
            (u32)(((LIFT_TRUNC_W_S((f32)s3 * 4.0f) & 0xFFF) << 12) | 0xED0000E4),
            (u32)(((LIFT_TRUNC_W_S((f32)s0 * 4.0f) & 0xFFF) << 12) | 0x304));
        htm_emit_gfx(gfx, 0xFA000000u, (u32)(level & 0xFF));
        *P<u32>(list.a) = gfx;

        s32 ly = y + 0x10;
        // Link lines.
        for (s32 i = 0; i < 9; ++i) {
            u8 lnk = *P<u8>(nm::addr::story_chart_links + (u32)i);
            if (lnk != 0xFFu) {
                native::core_draw_story_chart_link((s32)list.a, x, ly, (s32)lnk, (s32)(nm::addr::story_chart_row_nodes + (u32)i));
            }
            ly += 0x20;
        }

        gfx = *P<u32>(list.a);
        htm_emit_gfx(gfx, 0xFC5196A3u, 0x112CFE7Fu);
        htm_emit_gfx(gfx, 0xE3000C00u, 0x00000000u);

        s32 ry = y;
        s32 fp = y * 4 + 0x40;
        // Node markers row by row.
        for (s32 row = 0; row < 0xA; ++row) {
            u8 cnt = *P<u8>(nm::addr::story_chart_row_nodes + (u32)row);
            if (cnt == 0) {
                break;
            }
            s32 rx = x - ((s32)cnt - 1) * 0x10;
            s32 rx2 = rx * 4 + 0x80;
            for (s32 col = 0; col < (s32)cnt; ++col) {
                s32 node = native::save_story_chart_node(row, col);
                s32 icon = 8;
                if (node != (s32)nm::story_node()) {
                    icon = 0x18;
                    if (col != (s32)(*P<u8>(nm::addr::story_chart_links + (u32)row) >> 4)) {
                        icon = (native::save_story_node_seen(node) != 0) ? 0x10 : 0;
                    }
                }
                if (icon != 0) {
                    htm_emit_gfx(gfx,
                        (u32)(((rx2 & 0xFFF) << 12) | (fp & 0xFFF) | 0xE4000000),
                        (u32)((((rx * 4) & 0xFFF) << 12) | ((ry * 4) & 0xFFF)));
                    htm_emit_gfx(gfx, 0xE1000000u, (u32)(icon << 5));
                    htm_emit_gfx(gfx, 0xF1000000u, 0x02000200u);
                }
                rx2 += 0x80;
                rx += 0x20;
            }
            fp += 0x80;
            ry += 0x20;
        }
        htm_emit_gfx(gfx, 0xDE000000u, 0x00102D38u);
        *list = P<void>(gfx);
    }
}

// func_80108038 (draw_entrance_caption)
// Draws the entrance caption: text pieces fading in and out with the timer, then the
// caption's name texts.
void htm_draw_entrance_caption(P<P<s32>> list, s32 timer_flags, s32 name_text, s32 partner_text) {
    u8 ven = nm::venue();
    u32 piece = *P<u32>(nm::addr::entrance_caption_venue_frames + (u32)ven * 4u);
    s32 t = timer_flags & 0xFF;
    s32 level;
    // Fade level from the timer.
    if (t < 0x20) {
        level = t * 8;
    } else if (t >= 0x91) {
        level = 0;
    } else if (t >= 0x81) {
        level = (0x90 - t) * 0x10;
    } else {
        level = 0xFF;
    }

    u32 gfx = *P<u32>(list.a);
    htm_emit_gfx(gfx, 0xFC119623u, 0xFF2FFFFFu);
    htm_emit_gfx(gfx, 0xFA000000u, (u32)(level | ~0xFF));
    *P<u32>(list.a) = gfx;

    // Custom per-arena full-screen entrance caption PNG (names/<arena>/<name>[_16x9].png).
    // Replaces venue frame pieces, name, and nickname while keeping the game's own alpha timing
    // and layering any active supplementary lines (manager/tag partner, belt, Special Referee).
    {
        const s32 slot = nm::entrant_word() >> 8;
        const s32 sup = native::wr_match_slot_superstar(slot);
        const s32 cos = native::wr_match_slot_costume(slot);
        const s32 arena_choice = arcade_name_art_active_arena_choice((s32)ven);
        const bool ws = arcade_name_art_widescreen();
        bool is_16x9 = false;
        const std::filesystem::path ent_art = arcade_name_art_entrance((u16)sup, cos, arena_choice, ws, &is_16x9);
        if (!ent_art.empty()) {
            if (level > 0) {
                gfx = *P<u32>(list.a);
                arcade_hd::OverlayCmd c;
                c.path = ent_art;
                c.alpha = float(level) / 255.0f;
                if (is_16x9) {
                    c.flags = arcade_hd::FULL_VIEWPORT;
                } else {
                    c.x0 = 0.0f; c.y0 = 0.0f; c.x1 = 480.0f; c.y1 = 240.0f;
                    c.flags = arcade_hd::NONE;
                }
                htm_emit_gfx(gfx, arcade_hd::G_EX_HD_OVERLAY, arcade_view_queue_hd_overlay(c));
                *P<u32>(list.a) = gfx;
                native::gea_draw_entrance_caption_texts(P<P<void>>(list.a), 272, 192, level, name_text, partner_text, 0x30, (timer_flags & 0xF00) | 0x1000);
            }
            return;
        }
    }

    // [Phase 1] Native full-color RGBA8 HD entrance nameplate (bypasses N64 4 KB TMEM / CI4 / CI8 caps),
    // with automatic fallback to 256-color CI8 nameplate.bin if HD PNGs are not present.
    const s32 picked = arcade_choice_picked_native();
    if (picked >= 10) {
        const std::filesystem::path hd_bar = arcade_choice_hd_nameplate_bar_path(picked);
        const std::filesystem::path hd_logo = arcade_choice_hd_nameplate_logo_path(picked);
        if (!hd_bar.empty() || !hd_logo.empty()) {
            const float alpha = float(level) / 255.0f;
            if (level > 0) {
                gfx = *P<u32>(list.a);
                if (!hd_bar.empty()) {
                    arcade_hd::OverlayCmd c;
                    c.path = hd_bar;
                    c.x0 = float((-145 * 0x1E0) / 320 + 0xF0);
                    c.x1 = float((145 * 0x1E0) / 320 + 0xF0);
                    c.y0 = float(-32 + 0xC8);
                    c.y1 = float(18 + 0xC8);
                    c.alpha = alpha;
                    htm_emit_gfx(gfx, arcade_hd::G_EX_HD_OVERLAY, arcade_view_queue_hd_overlay(c));
                }
                if (!hd_logo.empty()) {
                    arcade_hd::OverlayCmd c;
                    c.path = hd_logo;
                    c.x0 = float((-140 * 0x1E0) / 320 + 0xF0);
                    c.x1 = float((-82 * 0x1E0) / 320 + 0xF0);
                    c.y0 = float(-40 + 0xC8);
                    c.y1 = float(18 + 0xC8);
                    c.alpha = alpha;
                    htm_emit_gfx(gfx, arcade_hd::G_EX_HD_OVERLAY, arcade_view_queue_hd_overlay(c));
                }
                *P<u32>(list.a) = gfx;
            }
            if (level != 0) {
                native::gea_draw_entrance_caption_texts(P<P<void>>(list.a), 272, 192, level, name_text, partner_text, 0x30, timer_flags & 0xF00);
            }
            return;
        }
    }
    if (picked >= 10 && arcade_choice_has_nameplate_native(picked)) {
        const u32 f0 = arcade_choice_nameplate_file0_native(picked);
        struct NpQuad { u32 fid; s32 x; s32 y; s32 w; s32 h; };
        const NpQuad quads[4] = {
            { f0 + 0u, -145, -32, 145, 50 }, // bar left half (64x32 CI8)
            { f0 + 1u,    0, -32, 145, 50 }, // bar right half (64x32 CI8)
            { f0 + 2u, -140, -40,  58, 29 }, // show logo top half (64x32 CI8)
            { f0 + 3u, -140, -11,  58, 29 }, // show logo bottom half (64x32 CI8)
        };
        for (const NpQuad& q : quads) {
            gfx = *P<u32>(list.a);
            htm_emit_gfx(gfx, 0xDE000000u, nm::addr::entrance_caption_frame_list);
            const s32 pic = native::gta_load_menu_picture_block_dl(gfx, (s32)q.fid);
            *P<u32>(list.a) = gfx;
            if (pic != 0) {
                const s32 x0 = (q.x * 0x1E0) / 320 + 0xF0;
                const s32 x1 = ((q.x + q.w) * 0x1E0) / 320 + 0xF0;
                const s32 y0 = q.y + 0xC8;
                const s32 y1 = q.y + q.h + 0xC8;
                native::ama_set_quad_screen_and_texture(list, 0, x0, y0, x1, y1, 0, 0, 64, 32);
            }
        }
        if (level != 0) {
            native::gea_draw_entrance_caption_texts(P<P<void>>(list.a), 272, 192, level, name_text, partner_text, 0x30, timer_flags & 0xF00);
        }
        return;
    }

    // Each text piece of the caption.
    while (*P<u16>(piece) != 0) {
        gfx = *P<u32>(list.a);
        htm_emit_gfx(gfx, 0xDE000000u, nm::addr::entrance_caption_frame_list);
        *P<u32>(list.a) = gfx;

        u32 pic = (u32)native::tfs_menu_text_picture((s32)*P<u16>(piece), 0);
        if (pic != 0) {
            u32 rec = piece + 8u;
            s32 s0 = (s32)*P<s16>(rec - 6u);
            s32 t0 = (s32)*P<s16>(rec - 4u);
            s32 s1 = (s32)*P<s16>(rec - 2u);
            s32 t1 = (s32)nm::view::VertexView(rec).x();
            s32 h2 = (s32)nm::view::VertexView(rec).y();
            s32 h4 = (s32)nm::view::VertexView(rec).z();
            s32 h6 = (s32)nm::view::VertexView(rec).flag();
            s32 h8 = (s32)static_cast<u16>(nm::view::VertexView(rec).s());

            gfx = *P<u32>(list.a);
            htm_emit_gfx(gfx, 0xFD100000u, pic - 0x80000000u + 0x10u);
            htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
            htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
            htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
            htm_emit_gfx(gfx, 0xFD500000u, pic - 0x80000000u + 0x30u);
            htm_emit_gfx(gfx, 0xF5500000u, 0x07000000u);
            htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

            u32 pw = nm::view::PictureFileView(pic).width();
            u32 ph = nm::view::PictureFileView(pic).height();
            u32 pw_q = pw >> 4;
            s32 dxt_num = (pw_q != 0) ? (s32)(pw_q + 0x7FFu) : 0x800;
            s32 texels = (((s32)(pw * ph) + 3) >> 2) - 1;
            if (texels >= 0x800) texels = 0x7FF;
            s32 dxt = (pw_q != 0) ? (htm_div(dxt_num, (s32)pw_q) & 0xFFF) : (dxt_num & 0xFFF);
            htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
            htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
            u32 pw2 = nm::view::PictureFileView(pic).width();
            htm_emit_gfx(gfx, (u32)((((((s32)pw2 >> 1) + 7) >> 3) & 0x1FF) << 9) | 0xF5400000u, 0x00000000u);
            u32 pw3 = nm::view::PictureFileView(pic).width();
            u32 ph3 = nm::view::PictureFileView(pic).height();
            htm_emit_gfx(gfx, 0xF2000000u, (u32)(((((pw3 - 1u) * 4u) & 0xFFFu) << 12) | (((ph3 - 1u) * 4u) & 0xFFFu)));
            *P<u32>(list.a) = gfx;

            native::ama_set_quad_screen_and_texture(list, 0, (h2 * 0x1E0) / 320 + 0xF0, h4 + 0xC8, ((h2 + h6) * 0x1E0) / 320 + 0xF0, h4 + h8 + 0xC8, s0, t0, s1, t1);
        }
        piece += 0x12u;
    }

    if (level != 0) {
        s32 style = (nm::venue() == 4u) ? 0x500 : 0x30;
        native::gea_draw_entrance_caption_texts(P<P<void>>(list.a), (s32)nm::view::CaptionPieceView(piece).wa(), (s32)nm::view::CaptionPieceView(piece).wc(), level, name_text, partner_text, style, timer_flags & 0xF00);
    }
}

// func_80126178 (moves_subcategory_page_run)
// Runs the move subcategory page for one frame: up/down moves the cursor (with the glide
// and streak effects and a new preview), A opens the next page, B goes back.
void htm_moves_subcategory_page_run(s32 editor) {
    u32 edu = (u32)editor;

    native::gld_update_preview_scene(editor);
    u32 page = static_cast<u32>(nm::view::EditorStateView(edu).page());
    s32 orig_cur = nm::view::EditorPageView(page).cursor();
    s32 dir = 0;

    if (nm::view::EditorStateView(edu).repeating() & 0x400u) {
        s32 nxt = orig_cur + 1;
        nm::view::EditorPageView(page).cursor() = nxt;
        dir = 2;
        if (nxt >= nm::move_subcategory_count()) {
            nm::view::EditorPageView(nm::view::EditorStateView(edu).page()).cursor() = 0;
        }
    }
    if (nm::view::EditorStateView(edu).repeating() & 0x800u) {
        u32 p3 = static_cast<u32>(nm::view::EditorStateView(edu).page());
        s32 prev = nm::view::EditorPageView(p3).cursor() - 1;
        nm::view::EditorPageView(p3).cursor() = prev;
        if (prev < 0) {
            nm::view::EditorPageView(nm::view::EditorStateView(edu).page()).cursor() = nm::move_subcategory_count() - 1;
        }
        dir = 0;
    }

    s32 cur_now = nm::view::EditorPageView(nm::view::EditorStateView(edu).page()).cursor();
    // Cursor moved: sound, glide and a new move preview.
    if (cur_now != orig_cur) {
        native::menu_play_sound_panned(0x401, 0x80);
        f32 gx = 90.0f;
        s32 c4 = nm::view::EditorPageView(nm::view::EditorStateView(edu).page()).cursor();
        f32 gy = (f32)c4 * 11.0f + 81.0f;
        native::gwm_widget_glide_to(0, 0xA, 2, gx, gy, 0);
        s32 sx = LIFT_TRUNC_W_S(gx);
        s32 sy = LIFT_TRUNC_W_S(gy);
        native::gcf_spawn_page_streak(sx, sy - 5, 0, dir);
        native::gcf_spawn_page_streak(sx, sy + 5, 0, dir);
        native::gcf_spawn_page_streak(sx - 0x28, sy, 1, dir);
        native::gcf_spawn_page_streak(sx + 0x28, sy, 1, dir);
        s32 c5 = nm::view::EditorPageView(nm::view::EditorStateView(edu).page()).cursor();
        native::gla_set_up_move_preview(nm::move_category(), c5, 0, editor);
    }

    u16 pressed = nm::view::EditorStateView(edu).pressed();
    // Confirm or cancel.
    if (pressed & 0x8000u) {
        native::menu_play_sound_panned(0x402, 0x80);
        s32 c6 = nm::view::EditorPageView(nm::view::EditorStateView(edu).page()).cursor();
        s32 cat = nm::move_category();
        *P<s32>(nm::addr::f64_minus_180_2 + (u32)(cat * 4)) = c6;
        u32 next_page = edu + 0x1B0u;
        nm::move_subcategory() = c6;
        nm::view::EditorStateView(edu).page() = next_page;
        if (next_page != 0) {
            s32 pnum = nm::view::EditorStateView(edu).page_number();
            nm::view::EditorStateView(edu).subcat_cursor() = pnum;
        } else {
        }
    } else if (pressed & 0x4000u) {
        native::menu_play_sound_panned(0x403, 0x80);
        s32 c7 = nm::view::EditorPageView(nm::view::EditorStateView(edu).page()).cursor();
        s32 cat = nm::move_category();
        *P<s32>(nm::addr::f64_minus_180_2 + (u32)(cat * 4)) = c7;
        s32 bp = nm::view::EditorPageView(nm::view::EditorStateView(edu).page()).back_page();
        nm::animation_sound_events() = 0;
        nm::move_subcategory() = c7;
        nm::view::EditorStateView(edu).page() = bp;
    } else {
    }
}

// Host-matrix mirror of rom_gu_look_at_f.
static void htm_gu_look_at_f_native(f32 m[4][4], f32 ex, f32 ey, f32 ez, f32 tx, f32 ty, f32 tz, f32 ux, f32 uy, f32 uz) {
    native::math_mtx_identity_native(m);
    f32 dx = tx - ex;
    f32 dy = ty - ey;
    f32 dz = tz - ez;
    f32 fwd_len_sq = (dx * dx) + (dy * dy) + (dz * dz);
    f32 fwd_len = std::sqrt(fwd_len_sq);
    if (fwd_len != fwd_len) {
        fwd_len = nm_arg<f32>(native::math_sqrtf(fwd_len_sq));
    }
    f32 inv_fwd_len = (f32)(*P<f64>(nm::addr::f64_lookat_inv_fwd_a) / (f64)fwd_len);
    f32 fwd_x = dx * inv_fwd_len;
    f32 fwd_y = dy * inv_fwd_len;
    f32 fwd_z = dz * inv_fwd_len;

    f32 side_raw_x = (uy * fwd_z) - (uz * fwd_y);
    f32 side_raw_y = (uz * fwd_x) - (ux * fwd_z);
    f32 side_raw_z = (ux * fwd_y) - (uy * fwd_x);
    f32 side_len_sq = (side_raw_x * side_raw_x) + (side_raw_y * side_raw_y) + (side_raw_z * side_raw_z);
    f32 side_len = std::sqrt(side_len_sq);
    if (side_len != side_len) {
        side_len = nm_arg<f32>(native::math_sqrtf(side_len_sq));
    }
    s32 one_hi = *P<s32>(nm::addr::f64_lookat_one_hi_a);
    s32 one_lo = *P<s32>(nm::addr::f64_lookat_one_lo_a);
    f32 inv_side_len = (f32)(GLUE_F64(one_hi, one_lo) / (f64)side_len);
    f32 side_x = side_raw_x * inv_side_len;
    f32 side_y = side_raw_y * inv_side_len;
    f32 side_z = side_raw_z * inv_side_len;

    f32 up_raw_x = (fwd_y * side_z) - (fwd_z * side_y);
    f32 up_raw_y = (fwd_z * side_x) - (fwd_x * side_z);
    f32 up_raw_z = (fwd_x * side_y) - (fwd_y * side_x);
    f32 up_len_sq = (up_raw_x * up_raw_x) + (up_raw_y * up_raw_y) + (up_raw_z * up_raw_z);
    f32 up_len = std::sqrt(up_len_sq);
    if (up_len != up_len) {
        up_len = native::math_sqrtf(up_len_sq);
    }
    f32 inv_up_len = (f32)(GLUE_F64(one_hi, one_lo) / (f64)up_len);
    f32 up_x = up_raw_x * inv_up_len;
    f32 up_y = up_raw_y * inv_up_len;
    f32 up_z = up_raw_z * inv_up_len;

    m[0][0] = side_x; m[0][1] = up_x; m[0][2] = fwd_x; m[0][3] = 0.0f;
    m[1][0] = side_y; m[1][1] = up_y; m[1][2] = fwd_y; m[1][3] = 0.0f;
    m[2][0] = side_z; m[2][1] = up_z; m[2][2] = fwd_z; m[2][3] = 0.0f;
    m[3][0] = -((ex * side_x) + (ey * side_y) + (ez * side_z));
    m[3][1] = -((ex * up_x) + (ey * up_y) + (ez * up_z));
    m[3][2] = -((ex * fwd_x) + (ey * fwd_y) + (ez * fwd_z));
    m[3][3] = 1.0f;
}

// func_801388E0 (init_menu_widgets)
// One-time creation of the menu widget system: fonts, the root bone, the five widget pools
// with their bones and display-list buffers, and the base 2D projection matrix.
void htm_init_menu_widgets(void) {
    native::caa_init_menu_fonts();
    native::sh_empty_80145050();
    native::eng_init_bone((s32)nm::addr::menu_widget_root_bone, -0x80, 0, 0, 0);
    nm::widget_root_display_list() = static_cast<s32>(native::mem_heap_alloc(0xA0).a);
    native::eng_give_bone_draw_object((s32)nm::addr::menu_widget_root_bone, 0);
    native::qcs_add_to_draw_list_once((s32)nm::addr::menu_widget_root_bone);
    native::gea_init_widget_root();

    // Pool storage.
    nm::widget_double_pool() = (s32)nm::addr::widget_double_pool_records;
    nm::widget_pool_2() = (s32)nm::addr::widget_pool_2_records;
    nm::widget_pool_3() = (s32)nm::addr::widget_pool_3_records;
    nm::widget_pool_0() = (s32)nm::addr::keyboard_blank_char;
    nm::widget_pool_4() = (s32)nm::addr::widget_pool_4_records;

    native::mem_zero_bytes((s32)nm::addr::keyboard_blank_char, 0x62C0);
    native::mem_zero_bytes(nm::widget_double_pool(), 0x503C);
    native::mem_zero_bytes(nm::widget_pool_2(), 0x503C);
    native::mem_zero_bytes(nm::widget_pool_3(), 0x1EDC);
    native::mem_zero_bytes(nm::widget_pool_4(), 0x3B4);
    nm::state::zero_widget_pools();

    nm::ref<s8>(nm::addr::widget_pool_half) = 0;

    u32 b0 = nm::ref<u32>(nm::addr::widget_pool_0) + 8u;
    // Bones and buffers for each pool.
    for (s32 i = 0; i < 0x50; ++i) {
        native::eng_init_bone((s32)b0, -0x80, 0, 0, 0);
        s32 sz = *P<s32>(nm::addr::widget_pool_0_display_list_sizes + (u32)(i * 4));
        nm::view::BoneView(b0).display_list() = static_cast<s32>(native::mem_heap_alloc(sz * 8).a);
        native::eng_give_bone_draw_object((s32)b0, 0);
        native::qcs_add_to_draw_list_once((s32)b0);
        b0 += 0x13Cu;
    }

    u32 b1 = nm::ref<u32>(nm::addr::widget_double_pool) + 8u;
    for (s32 j = 0; j < 0x41; ++j) {
        native::eng_init_bone((s32)b1, -0x80, 0, 0, 0);
        nm::view::BoneView(b1).display_list() = static_cast<s32>(native::mem_heap_alloc(0x370).a);
        native::eng_give_bone_draw_object((s32)b1, 0);
        native::qcs_add_to_draw_list_once((s32)b1);
        b1 += 0x13Cu;
    }

    u32 b2 = nm::ref<u32>(nm::addr::widget_pool_2) + 8u;
    for (s32 k = 0; k < 0x41; ++k) {
        native::eng_init_bone((s32)b2, -0x80, 0, 0, 0);
        nm::view::BoneView(b2).display_list() = static_cast<s32>(native::mem_heap_alloc(0x370).a);
        native::eng_give_bone_draw_object((s32)b2, 0);
        native::qcs_add_to_draw_list_once((s32)b2);
        b2 += 0x13Cu;
    }

    u32 b3 = nm::ref<u32>(nm::addr::widget_pool_3) + 8u;
    u32 dl3 = nm::addr::widget_pool_3_display_lists;
    for (s32 m = 0; m < 0x19; ++m) {
        native::eng_init_bone((s32)b3, -0x80, 0, 0, 0);
        nm::view::DrawObjectView(b3).word_10_u() = dl3;
        dl3 += 0x640u;
        native::eng_give_bone_draw_object((s32)b3, 0);
        native::qcs_add_to_draw_list_once((s32)b3);
        b3 += 0x13Cu;
    }

    u32 w4 = nm::ref<u32>(nm::addr::widget_pool_4);
    for (s32 n = 0; n < 3; ++n) {
        u32 bone = w4 + 8u;
        native::eng_init_bone((s32)bone, -0x80, 0, 0, 0);
        nm::view::WidgetView(w4).display_list() = P<void>(static_cast<s32>(native::mem_heap_alloc(0x190).a));        native::eng_give_bone_draw_object((s32)bone, 0);
        native::qcs_add_to_draw_list_once((s32)bone);
        nm::view::WidgetView(w4).vertex_count() = 8;
        nm::view::WidgetView(w4).vertices() = static_cast<s32>(native::mem_heap_alloc(0x80).a);
        *P<s32>(nm::addr::menu_widget_pool3_pictures + (u32)(n * 4)) = static_cast<s32>(native::mem_heap_alloc(0x1210).a);
        w4 += 0x13Cu;
    }

    // Base matrix for the 320x240 widget space.
    f32 look_at_mtx[4][4];
    native::math_gu_ortho_f((s32)nm::addr::widget_base_matrix, 0.0f, 320.0f, 0.0f, 240.0f, -1.0f, 10.0f, 1.0f);
    htm_gu_look_at_f_native(look_at_mtx, 0.0f, 240.0f, -1.0f, 0.0f, 240.0f, 0.0f, 0.0f, -1.0f, 0.0f);
    native::math_mtx_mul_f_to_rdram(look_at_mtx, nm::addr::widget_base_matrix, nm::addr::widget_base_matrix);
}

// func_801108F8 (load_picture_file_texture)
// Loads a picture file and emits the commands that make it the current texture (8-bit or
// 4-bit colour-indexed, clamped). Returns the picture header, or 0 if unavailable.
s32 htm_load_picture_file_texture(P<P<void>> dl, s32 file) {
    u32 gfx = *P<u32>(dl.a);
    const nm::PictureData pd = native::eng_picture_file_palette_and_pixels_native(file);
    u32 pf = (u32)pd.picture;
    if (pf == 0) {
        return 0;
    }

    u32 pix = (u32)pd.pixels;
    u32 pal = (u32)pd.palette;
    u32 w = nm::view::PictureFileView(pf).width();
    u32 h = nm::view::PictureFileView(pf).height();
    u32 tile_w0;

    if (nm::view::PictureFileView(pf).bits() == 8u) {
        htm_emit_gfx(gfx, 0xFD100000u, pal - 0x80000000u);
        htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF0000000u, 0x073FC000u);
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xFD500000u, pix - 0x80000000u);
        htm_emit_gfx(gfx, 0xF5500000u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

        u32 w_q = w >> 3;
        s32 dxt_num = (w_q != 0) ? (s32)(w_q + 0x7FFu) : 0x800;
        s32 texels = (((s32)(w * h) + 1) >> 1) - 1;
        if (texels >= 0x800) texels = 0x7FF;
        s32 dxt = (w_q != 0) ? (htm_div(dxt_num, (s32)w_q) & 0xFFF) : (dxt_num & 0xFFF);
        htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        u32 w2 = nm::view::PictureFileView(pf).width();
        tile_w0 = (u32)(((((s32)(w2 + 7u) >> 3) & 0x1FF) << 9) | 0xF5480000);
    } else {
        htm_emit_gfx(gfx, 0xFD100000u, pal - 0x80000000u);
        htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xFD500000u, pix - 0x80000000u);
        htm_emit_gfx(gfx, 0xF5500000u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

        u32 w_q = w >> 4;
        s32 dxt_num = (w_q != 0) ? (s32)(w_q + 0x7FFu) : 0x800;
        s32 texels = (((s32)(w * h) + 3) >> 2) - 1;
        if (texels >= 0x800) texels = 0x7FF;
        s32 dxt = (w_q != 0) ? (htm_div(dxt_num, (s32)w_q) & 0xFFF) : (dxt_num & 0xFFF);
        htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        u32 w2 = nm::view::PictureFileView(pf).width();
        tile_w0 = (u32)(((((s32)((w2 >> 1) + 7u) >> 3) & 0x1FF) << 9) | 0xF5400000);
    }

    htm_emit_gfx(gfx, tile_w0, 0x00000000u);
    u32 wf = nm::view::PictureFileView(pf).width();
    u32 hf = nm::view::PictureFileView(pf).height();
    htm_emit_gfx(gfx, 0xF2000000u, ((((wf - 1u) * 4u) & 0xFFFu) << 12) | (((hf - 1u) * 4u) & 0xFFFu));
    *dl = P<void>(gfx);
    return (s32)pf;
}

// func_80113A90 (draw_intro_lightning_flash)
// Draws the intro's lightning flash for the first frames of the layer using the flash
// picture for the current loop frame.
void htm_draw_intro_lightning_flash(P<P<s32>> list, P<void> layer) {
    u32 gfx = *P<u32>(list.a);
    if (nm::view::IntroLayerView(layer).loop_frame() >= 8) {
        return;
    }
    for (s32 f = 0; f < 4; ++f) {
        native::files_ovlb_pic_load(f + 0xDD);
    }
    s32 pic = native::files_ovlb_pic_load(static_cast<s32>(0xE0 - ((s32)nm::view::IntroLayerView(layer).loop_frame() / 2)));
    if (pic == 0) {
        return;
    }
    htm_emit_gfx(gfx, 0xDE000000u, 0x000F3780u);
    htm_emit_gfx(gfx, 0xDE000000u, 0x000F3748u);
    htm_emit_gfx(gfx, 0xDE000000u, 0x00131398u);
    htm_emit_gfx(gfx, 0xDE000000u, 0x0012E300u);
    htm_emit_gfx(gfx, 0xFD500000u, (u32)pic - 0x80000000u + 0x30u);
    htm_emit_gfx(gfx, 0xF5500000u, 0x07000000u);
    htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xF3000000u, 0x073FF200u);
    htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
    htm_emit_gfx(gfx, 0xF5400800u, 0x00000000u);
    htm_emit_gfx(gfx, 0xF2000000u, 0x000FC0FCu);
    htm_emit_gfx(gfx, 0x02180000u, 0x00000000u);
    htm_emit_gfx(gfx, 0x02180002u, 0x07800000u);
    htm_emit_gfx(gfx, 0x02180004u, 0x000003C0u);
    htm_emit_gfx(gfx, 0x02180006u, 0x078003C0u);
    htm_emit_gfx(gfx, 0x02140000u, 0x00000000u);
    htm_emit_gfx(gfx, 0x02140002u, 0x08000000u);
    htm_emit_gfx(gfx, 0x02140004u, 0x00000800u);
    htm_emit_gfx(gfx, 0x02140006u, 0x08000800u);
    htm_emit_gfx(gfx, 0x07000206u, 0x00000604u);
    htm_emit_gfx(gfx, 0xDE000000u, 0x0012E360u);
    *list = P<s32>(gfx);
}

// func_8013F584 (options_page_run)
// Runs the options page for one frame: cursor movement, left/right to change a choice,
// and the buttons on the bottom row, committing the options when leaving. Returns the
// next screen code.
s32 htm_options_page_run(void) {
    s8 mctx = nm::menu_context();
    s32 max_row = (mctx == 0xA) ? 7 : 8;
    s32 cur = (s32)nm::options_cursor();

    // Cursor on the button row.
    if (cur >= 8) {
        u16 rep = nm::pad_repeat();
        u32 row = static_cast<u32>(nm::options_screen_rows()) + (u32)(cur * 0x88);
        s32 next = static_cast<s32>(native::menus_move_cursor((s32)nm::addr::options_page_cursor_state, (s32)rep));
        if (next != cur) {
            nm::options_cursor() = (s16)next;
            nm::menu_sound() = 0x401;
            return 0x12;
        }
        u32 btn = (u32)nm::pad_pressed() | (u32)nm::pad_repeat();
        if (btn & 0x9000u) {
            u16 lbl = nm::view::MenuRowView(row).label();
            if (lbl == 0x627u) {
                native::menu_commit_options_page();
                native::save_push_screen_history((s32)nm::menu_screen(), cur);
                nm::menu_sound() = 0x402;
                return 0x15;
            }
            if (lbl == 0x61Cu) {
                native::menu_commit_options_page();
                nm::menu_sound() = 0x402;
                return 0x200;
            }
            if (lbl == 0x628u) {
                native::menu_commit_options_page();
                nm::front_end_sequence() = 0x75;
                nm::menu_sound() = 0x402;
                return 0x12;
            }
            return 0x12;
        }
        if (btn & 0x4000u) {
            native::menu_commit_options_page();
            nm::menu_sound() = 0x403;
            return 0x200;
        }
        return 0x12;
    }

    u32 btn = (u32)nm::pad_pressed() | (u32)nm::pad_repeat();
    // Start: jump to the button row (or leave).
    if (btn & 0x1000u) {
        s32 res = 0x12;
        if (mctx == 0xA) {
            res = 4;
            native::menu_commit_options_page();
            native::otf_open_main_menu_page(4);
        } else {
            nm::options_cursor() = 8;
        }
        nm::menu_sound() = 0x413;
        return res;
    }
    // Row navigation and value changes.
    if (btn & 0x8400u) {
        if ((btn & 0x8000u) && cur == 7) {
            native::save_push_screen_history((s32)nm::menu_screen(), cur);
            nm::menu_sound() = 0x402;
            return 0x14;
        }
        s32 nxt = cur + 1;
        nm::options_cursor() = (s16)((nxt <= max_row) ? nxt : 0);
        nm::menu_sound() = 0x401;
        return 0x12;
    }
    if (btn & 0x100u) {
        if (cur != 7) {
            u8 v = (u8)(*P<u8>(nm::addr::options_working_copy + (u32)cur) + 1u);
            *P<s8>(nm::addr::options_working_copy + (u32)cur) = (s8)v;
            if ((s32)(s8)v >= (s32)*P<s16>(nm::addr::options_choice_count + (u32)(cur * 0x14))) {
                *P<s8>(nm::addr::options_working_copy + (u32)cur) = 0;
            }
            nm::menu_sound() = 0x405;
        }
        return 0x12;
    }
    if (btn & 0x200u) {
        if (cur != 7) {
            u8 v = (u8)(*P<u8>(nm::addr::options_working_copy + (u32)cur) - 1u);
            *P<s8>(nm::addr::options_working_copy + (u32)cur) = (s8)v;
            if (v & 0x80u) {
                *P<s8>(nm::addr::options_working_copy + (u32)cur) = (s8)(*P<u8>(nm::addr::options_choice_count_byte + (u32)(cur * 0x14)) - 1u);
            }
            nm::menu_sound() = 0x405;
        }
        return 0x12;
    }
    if (btn & 0x800u) {
        s32 prev = cur - 1;
        if (prev < 0) prev = max_row;
        nm::options_cursor() = (s16)prev;
        nm::menu_sound() = 0x401;
        return 0x12;
    }
    if (btn & 0x4000u) {
        s32 res = 0x12;
        if (mctx == 0xA) {
            native::otf_open_main_menu_page((s32)nm::pending_page_change());
            res = (s32)nm::pending_page_change();
        } else {
            nm::options_cursor() = 8;
        }
        nm::menu_sound() = 0x403;
        return res;
    }
    return 0x12;
}

static s32 g_story_bubble_tail_x = -1;
void story_bubble_set_tail_x(s32 tail_x) { g_story_bubble_tail_x = tail_x; }

// func_800EF798 (draw_text_bubble_frame)
// Draws the frame of a text bubble at (x, y, w, h): thick or thin border by `border`.
void htm_draw_text_bubble_frame(P<P<s32>> display_list, s32 x, s32 y, u32 w, s32 h, s32 grow) {
    u32 gfx = *P<u32>(display_list.a);
    s32 border = (grow < 8) ? grow : 8;
    s32 left, top, right, bottom;
    if (border >= 8) {
        left = x;
        top = y;
        right = left + (s32)w;
        bottom = top + h;
    } else {
        s32 hw_prod = (s32)w * border;
        s32 cx = x + ((s32)(w + (w >> 31)) >> 1);
        s32 dx = (hw_prod < 0 ? hw_prod + 15 : hw_prod) >> 4;
        left = cx - dx;
        right = cx + dx;

        s32 hh_prod = h * border;
        s32 cy = y + (h / 2);
        s32 dy = (hh_prod < 0 ? hh_prod + 15 : hh_prod) >> 4;
        top = cy - dy;
        bottom = cy + dy;
    }

    u32 y_top = (u32)(top << 18) >> 16;
    u32 y_bot = (u32)(bottom << 18) >> 16;
    u32 y_tb = (u32)((top - border) << 18) >> 16;
    u32 y_bb = (u32)((bottom + border) << 18) >> 16;
    u32 x_l = (u32)(left << 18);
    u32 x_r = (u32)(right << 18);
    u32 x_lb = (u32)((left - border) << 18);
    u32 x_rb = (u32)((right + border) << 18);
    s32 mid_x = (left + right) / 2;
    s32 tail_x = mid_x;
    if (g_story_bubble_tail_x >= 0) {
        tail_x = g_story_bubble_tail_x;
        const s32 lo = left + border + 4;
        const s32 hi = right - border - 4;
        if (lo <= hi) {
            if (tail_x < lo) tail_x = lo;
            if (tail_x > hi) tail_x = hi;
        } else {
            tail_x = mid_x;
        }
        g_story_bubble_tail_x = -1;
    }

    htm_emit_gfx(gfx, 0xDE000000u, 0x00102E40u);
    htm_emit_gfx(gfx, 0x02180000u, y_top | x_l);
    htm_emit_gfx(gfx, 0x02180002u, y_top | x_r);
    htm_emit_gfx(gfx, 0x02180004u, y_bot | x_l);
    htm_emit_gfx(gfx, 0x02180006u, y_bot | x_r);
    htm_emit_gfx(gfx, 0x02180008u, y_tb | x_l);
    htm_emit_gfx(gfx, 0x0218000Au, y_tb | x_r);
    htm_emit_gfx(gfx, 0x0218000Cu, y_bb | x_l);
    htm_emit_gfx(gfx, 0x0218000Eu, y_bb | x_r);
    htm_emit_gfx(gfx, 0x02180010u, y_top | x_lb);
    htm_emit_gfx(gfx, 0x02180012u, y_top | x_rb);
    htm_emit_gfx(gfx, 0x02180014u, y_bot | x_lb);
    htm_emit_gfx(gfx, 0x02180016u, y_bot | x_rb);
    htm_emit_gfx(gfx, 0x02180018u, y_bot | (u32)((tail_x - border) << 18));
    htm_emit_gfx(gfx, 0x0218001Au, y_bot | (u32)((tail_x + border) << 18));
    htm_emit_gfx(gfx, 0x0218001Cu, ((u32)((bottom + border * 2) << 18) >> 16) | (u32)(tail_x << 18));
    htm_emit_gfx(gfx, 0xDE000000u, 0x00102ED0u);
    *display_list = P<s32>(gfx);
}

// func_80146154 (scroll_list_page_up)
// Scrolls the generic scroll list up by one page (or moves the cursor to the top when it
// cannot scroll), refreshing each visible row's widget.
void htm_scroll_list_page_up(void) {
    native::misc_wait_for_graphics_thread();

    s32 rows = nm::scroll_list_rows();
    s32 moved = 0;
    if (rows > 0) {
        while (nm::scroll_list_top() != 0) {
            nm::scroll_list_top() = nm::scroll_list_top() - 1;
            nm::scroll_list_cursor() = nm::scroll_list_cursor() - 1;
            s32 nb = nm::scroll_list_bottom() - 1;
            nm::scroll_list_bottom() = nb;
            ++moved;
            if (moved >= rows) {
                break;
            }
        }
    }

    // Scrolled: refresh every visible row and the selection.
    if (moved != 0) {
        s32 row = 0;
        s32 n_rows = nm::scroll_list_rows();
        f32 lx = (f32)nm::scroll_list_x();
        f32 ly = (f32)nm::scroll_list_y();
        if (n_rows > 0) {
            do {
                u32 fn_addr = nm::ref<u32>(nm::addr::scroll_list_row_builder);
                u8 lock = (u8)native::dispatch_scroll_list_row_builder(fn_addr, row, nm::scroll_list_top() + row, nm::scroll_list_row_builder_arg());
                *P<u8>(nm::addr::scroll_list_row_locks + (u32)row) = lock;

                native::gwm_menu_widget_command(2, row, 4, LIFT_TRUNC_W_S(lx), LIFT_TRUNC_W_S(ly), 1);
                native::gwm_menu_widget_command(2, row, 0x23, 0, (s32)lock, 1);
                native::gwm_menu_widget_command(2, row, 0, 0x8005, 0, 1);

                ly += (f32)*P<s32>(nm::addr::scroll_list_row_step);
                ++row;
            } while (row < nm::scroll_list_rows());
        }
        while (row < 6) {
            native::gwm_menu_widget_command(2, row, 0, 0x80, 0, 1);
            ++row;
        }
        s32 sel = nm::scroll_list_cursor() - nm::scroll_list_top();
        u8 b3 = *P<u8>(nm::addr::scroll_list_row_locks + (u32)sel);
        native::gwm_menu_widget_command(2, sel, 0x23, 1, (s32)b3, 1);
        nm::scroll_list_ring_offset() = 0;
    } else {
        s32 lt2 = (nm::scroll_list_items() < 2) ? 1 : 0;
        if (lt2 == 0) {
            s32 rel = nm::scroll_list_cursor() - nm::scroll_list_top();
            s32 n_rows = nm::scroll_list_rows();
            s32 ring = nm::scroll_list_ring_offset();
            s32 rem = n_rows - ring;
            s32 idx = (rel < rem + 1) ? (rel + ring) : ((rel - 1) - rem);
            u8 b4 = *P<u8>(nm::addr::scroll_list_row_locks + (u32)idx);
            native::gwm_menu_widget_command(2, idx, 0x23, 0, (s32)b4, 1);
            nm::scroll_list_cursor() = 1;
            native::cfg_scroll_list_cursor_up();
        }
    }
}

// func_80108B38 (ai_plan_91_rope_dive_at_lying_target)
// Plan 91: dive from the apron onto a lying target. Step 0 heads for the ring side facing
// the target, step 1 follows the approach, step 2 lines up and presses A toward the ring,
// step 3 waits out the dive; the plan ends if the target gets up or the situation changes.
void htm_ai_plan_91_rope_dive_at_lying_target(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();

    // Step 1: approach and line up.
    if (pstep == 1) {
        if (nm::view::AiRecordView(rec).target_situation() != 0xF) {
            native::ai_set_plan(0);
            return;
        }
        s32 sit = nm::view::AiRecordView(rec).own_situation();
        if (sit != 1) {
            if (sit != 0x2A) {
                native::ai_set_plan(0);
                return;
            }
            u16 bb = nm::view::AiRecordView(rec).built_buttons();
            nm::view::AiRecordView(rec).buttons_held() = bb;
            return;
        }
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        u16 apron = nm::view::WrestlerView(w).apron_stick_bits();
        if (apron != 0) {
            if (nm::view::AiRecordView(rec).built_buttons() & apron) {
                nm::view::AiRecordView(rec).plan_step() = 2;
            } else {
                native::ai_set_plan(0);
            }
        } else if (nm::view::AiRecordView(rec).target_distance() < nm::view::AiRecordView(rec).reach_distance()) {
            u32 dp = (u32)native::ctrl_ai_dpad_toward_target() & 0xFFFFu;
            if ((u32)nm::view::AiRecordView(rec).built_buttons() == dp) {
                u32 r2 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(r2).buttons_pressed() = 4;
                nm::view::AiRecordView(r2).buttons_held() = (u16)(nm::view::AiRecordView(r2).built_buttons() | 4u);
            } else {
                u32 r3 = nm::ref<u32>(nm::addr::ai_record_now);
                u16 bb = nm::view::AiRecordView(r3).built_buttons();
                nm::view::AiRecordView(r3).buttons_held() = bb;
            }
        } else {
            u32 r3 = nm::ref<u32>(nm::addr::ai_record_now);
            u16 bb = nm::view::AiRecordView(r3).built_buttons();
            nm::view::AiRecordView(r3).buttons_held() = bb;
        }
        return;
    }

    if (pstep == 0) {
        nm::view::AiRecordView(rec).step_counter() = 0;
        u16 sb = *P<u16>(nm::addr::side_stick_bits + (u32)(nm::view::AiRecordView(rec).target_vector_quadrant() * 2));
        nm::view::AiRecordView(rec).plan_step() = 1;
        nm::view::AiRecordView(rec).built_buttons() = sb;
        nm::view::AiRecordView(rec).buttons_held() = sb;
        return;
    }

    // Step 2: line up with the target and launch.
    if (pstep == 2) {
        s32 sit = nm::view::AiRecordView(rec).own_situation();
        if (sit != 1) {
            if (sit != 0x1B) {
                native::ai_set_plan(0);
                return;
            }
            nm::view::AiRecordView(rec).plan_step() = 3;
            return;
        }
        if (nm::view::AiRecordView(rec).target_situation() != 0xF) {
            native::ai_set_plan(0);
            return;
        }
        s32 ang = native::math_angle_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
        s32 sang = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::AiRecordView(nm::ai_record_now()).own_vector_quadrant() * 4));
        s32 diff = native::math_iabs(native::math_angle_difference(ang, sang));
        if (diff < 0x155) {
            u32 r4 = nm::ref<u32>(nm::addr::ai_record_now);
            u16 sb = *P<u16>(nm::addr::side_stick_bits + (u32)(nm::view::AiRecordView(r4).own_vector_quadrant() * 2));
            nm::view::AiRecordView(r4).buttons_pressed() = (s16)0x8000;
            nm::view::AiRecordView(r4).buttons_held() = sb;
            return;
        }
        u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if (nm::view::WrestlerView(w2).apron_stick_bits() != 0) {
            u32 rn = nm::ref<u32>(nm::addr::ai_record_now);
            s32 sc = nm::view::AiRecordView(rn).step_counter() + 1;
            nm::view::AiRecordView(rn).step_counter() = sc;
            if (sc >= 0x10) {
                u16 sb = *P<u16>(nm::addr::side_stick_bits + (u32)(nm::view::AiRecordView(rn).own_vector_quadrant() * 2));
                nm::view::AiRecordView(rn).buttons_pressed() = (s16)0x8000;
                nm::view::AiRecordView(rn).buttons_held() = sb;
                return;
            }
        }
        u32 r5 = nm::ref<u32>(nm::addr::ai_record_now);
        if (static_cast<u16>(nm::view::AiRecordView(r5).own_vector_quadrant()) & 1u) {
            if (nm::ai_target_z() < nm::ai_own_z()) {
                nm::view::AiRecordView(r5).buttons_held() = 0x400u;
            } else {
                nm::view::AiRecordView(r5).buttons_held() = 0x800u;
            }
        } else {
            if (nm::ai_target_x() < nm::ai_own_x()) {
                nm::view::AiRecordView(r5).buttons_held() = 0x200u;
            } else {
                nm::view::AiRecordView(r5).buttons_held() = 0x100u;
            }
        }
        return;
    }

    if (pstep == 3) {
        if (nm::view::AiRecordView(rec).own_situation() != 0x1B) {
            native::ai_set_plan(0);
        }
    } else if (pstep >= 2) {
    }
}

// func_8012AFB0 (draw_team_size_row)
// Draws a team-size row on the match setup page: the row frame, the team's size markers
// and member names, with separate layouts for the selected and unselected look.
void htm_draw_team_size_row(P<P<void>> display_list, P<void> row) {
    s32 x0 = 0, x1 = 0, y0 = 0, y1 = 0;

    u32 gfx = *P<u32>(display_list.a);
    u16 lbl = nm::view::MenuRowView(row).label();
    u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row.a).style()).points()).a);
    htm_emit_gfx(gfx, 0xFC5196A3u, 0x112CFE7Fu);
    s32 lo4 = (s32)(lbl & 0xFu);
    u32 dl = gfx;

    // Selected row.
    if (nm::view::MenuRowView(row).label() & 0x80u) {
        dl = gfx + 8u;
        native::ui_write_grey_prim_colour((s32)gfx, (s32)nm::view::MenuRowView(row).unlit(), (s32)nm::view::MenuRowView(row).alpha());
        x0 = (s32)nm::view::RowStylePointView(pts).x();
        y0 = (s32)nm::view::RowStylePointView(pts).y();
        x1 = (s32)nm::view::RowStylePointView(pts)[4u].x();
        y1 = (s32)nm::view::RowStylePointView(pts)[4u].y();
        native::core_add_table_wobble_native((s32)nm::view::MenuRowView(row).wobble_phase(), x0, x1, y0, y1);
        native::eng_draw_picture_in_quad_dl(dl, 0x4593, x0, x1, y0, y1);
        native::gta_load_menu_picture_block_dl(dl, (s32)*P<u16>(nm::addr::text_item_pictures + (u32)(lo4 * 2)));

        u32 g1 = dl;
        dl = g1 + 8u;
        y0 = (s32)nm::view::RowStylePointView(pts)[3u].y();
        y1 = (s32)nm::view::RowStylePointView(pts)[4u].y();
        s32 x2 = (s32)nm::view::RowStylePointView(pts)[2u].x();
        x0 = x2;
        x1 = x2 + ((s32)(nm::view::MenuRowView(row).kind_data() >> 8) * 6);
        native::ui_write_grey_prim_colour((s32)g1, 0x80, (s32)(nm::view::MenuRowView(row).alpha() >> 1));
        native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x40, 0x40);

        u32 g2 = dl;
        dl = g2 + 8u;
        native::ui_write_grey_prim_colour((s32)g2, 0, (s32)nm::view::MenuRowView(row).alpha());
        s32 off = 0;
        for (s32 i = 0; i < (s32)nm::view::MenuRowView(row).choice(); ++i) {
            x0 = (s32)nm::view::RowStylePointView(pts).x() + off;
            x1 = (s32)nm::view::RowStylePointView(pts)[8u].x() + off;
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x40, 0x40);
            off += 6;
        }

        native::awa_load_shared_palette_dl(dl);
        y0 = (s32)nm::view::RowStylePointView(pts).y();
        y1 = (s32)nm::view::RowStylePointView(pts)[1u].y();
        if (lo4 != 0) {
            *P<u32>(display_list.a) = dl;
            native::ui_draw_text_id((s32)display_list.a, lo4 + 0xF14F, 0x30);
            dl = *P<u32>(display_list.a);
            x0 = (s32)nm::view::RowStylePointView(pts).x();
            x1 = (s32)nm::view::RowStylePointView(pts)[1u].x();
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x20, 0xE);
            s32 tid = (native::ctrl_pick_controller(lo4 - 1) != 0) ? 0xF18C : 0xF18D;
            *P<u32>(display_list.a) = dl;
            native::ui_draw_text_id((s32)display_list.a, tid, 0x30);
            dl = *P<u32>(display_list.a);
        } else {
            native::caa_draw_styled_text_dl(dl, (s32)nm::addr::team_size_row_label, 0x30);
        }
        x0 = (s32)nm::view::RowStylePointView(pts)[1u].x();
        x1 = (s32)nm::view::RowStylePointView(pts)[5u].x();
        native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x50, 0xE);

        *P<u32>(display_list.a) = dl;
        native::caa_load_menu_text_texture(P<P<s32>>(display_list.a), (s32)nm::view::MenuRowView(row).choice(), 0x30);
        dl = *P<u32>(display_list.a);
        x0 = (s32)nm::view::RowStylePointView(pts)[5u].x();
        x1 = (s32)nm::view::RowStylePointView(pts)[3u].x();
        native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x20, 0xE);
    // Unselected row.
    } else {
        dl = gfx + 8u;
        native::ui_write_grey_prim_colour((s32)gfx, 0, (s32)nm::view::MenuRowView(row).alpha());
        u32 tip_addr = nm::addr::text_item_pictures + (u32)(lo4 * 2);
        for (s32 j = 0; j < 2; ++j) {
            y0 = (s32)nm::view::RowStylePointView(pts)[6u].y();
            y1 = (s32)nm::view::RowStylePointView(pts)[7u].y();
            x0 = (s32)nm::view::RowStylePointView(pts).x();
            x1 = (s32)nm::view::RowStylePointView(pts)[6u].x();
            s32 s1, t1;
            if (j != 0) {
                native::awa_load_shared_palette_dl(dl);
                *P<u32>(display_list.a) = dl;
                native::ui_draw_text_id((s32)display_list.a, lo4 + 0xF14F, 0x30);
                dl = *P<u32>(display_list.a);
                s1 = 0x18;
                t1 = 0xE;
            } else {
                native::gta_load_menu_picture_block_dl(dl, (s32)*P<u16>(tip_addr));
                s1 = 0x40;
                t1 = 0x40;
            }
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, s1, static_cast<s32>(t1));
            u32 pick_idx = nm::view::MenuRowView(row).flag_63();
            for (s32 k = 0; k < (s32)nm::view::MenuRowView(row).choice(); ++k) {
                s32 dx = (k % 5) * 0x30;
                s32 dy = (k / 5) * 0xC;
                x0 = (s32)nm::view::RowStylePointView(pts)[6u].x() + dx;
                x1 = (s32)nm::view::RowStylePointView(pts)[7u].x() + dx;
                y0 = (s32)nm::view::RowStylePointView(pts)[6u].y() + dy;
                y1 = (s32)nm::view::RowStylePointView(pts)[7u].y() + dy;
                if (j == 0) {
                    native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x40, 0x40);
                } else {
                    s32 name = native::mn_pick_short_name((s32)pick_idx);
                    s32 pic = native::tfs_menu_text_picture(name, 0x30);
                    if (pic != 0) {
                        s32 nw = native::qcs_narrow_span_to_width_native(P<void>(pic), x0, x1, 0x50);
                        native::rom_draw_menu_picture_in_span_dl(dl, P<void>(pic), x0, x1, y0, y1, 0, nw);
                    }
                }
                ++pick_idx;
            }
        }
    }
    *display_list = P<void>(dl);
}

// func_80110CE8 (load_picture_file_texture_wrapped)
// Same as htm_load_picture_file_texture but with wrapping texture coordinates.
s32 htm_load_picture_file_texture_wrapped_dl(u32& dl, s32 file, s32 cms, s32 cmt, s32 masks, s32 maskt) {
    u32 gfx = dl;
    const nm::PictureData pd = native::eng_picture_file_palette_and_pixels_native(file);
    u32 pf = (u32)pd.picture;
    if (pf == 0) {
        return 0;
    }

    u32 pix = (u32)pd.pixels;
    u32 pal = (u32)pd.palette;
    u32 w = nm::view::PictureFileView(pf).width();
    u32 h = nm::view::PictureFileView(pf).height();
    u32 wrap_bits = (u32)(((cmt & 3) << 18) | ((maskt & 0xF) << 14) | ((cms & 3) << 8) | ((masks & 0xF) << 4));
    u32 tile_w0;

    if (nm::view::PictureFileView(pf).bits() == 8u) {
        htm_emit_gfx(gfx, 0xFD100000u, pal - 0x80000000u);
        htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF0000000u, 0x073FC000u);
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xFD500000u, pix - 0x80000000u);
        htm_emit_gfx(gfx, 0xF5500000u, wrap_bits | 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

        u32 w_q = w >> 3;
        s32 dxt_num = (w_q != 0) ? (s32)(w_q + 0x7FFu) : 0x800;
        s32 texels = (((s32)(w * h) + 1) >> 1) - 1;
        if (texels >= 0x800) texels = 0x7FF;
        s32 dxt = (w_q != 0) ? (htm_div(dxt_num, (s32)w_q) & 0xFFF) : (dxt_num & 0xFFF);
        htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        u32 w2 = nm::view::PictureFileView(pf).width();
        tile_w0 = (u32)(((((s32)(w2 + 7u) >> 3) & 0x1FF) << 9) | 0xF5480000);
    } else {
        htm_emit_gfx(gfx, 0xFD100000u, pal - 0x80000000u);
        htm_emit_gfx(gfx, 0xE8000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xF0000000u, 0x0703C000u);
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        htm_emit_gfx(gfx, 0xFD500000u, pix - 0x80000000u);
        htm_emit_gfx(gfx, 0xF5500000u, wrap_bits | 0x07000000u);
        htm_emit_gfx(gfx, 0xE6000000u, 0x00000000u);

        u32 w_q = w >> 4;
        s32 dxt_num = (w_q != 0) ? (s32)(w_q + 0x7FFu) : 0x800;
        s32 texels = (((s32)(w * h) + 3) >> 2) - 1;
        if (texels >= 0x800) texels = 0x7FF;
        s32 dxt = (w_q != 0) ? (htm_div(dxt_num, (s32)w_q) & 0xFFF) : (dxt_num & 0xFFF);
        htm_emit_gfx(gfx, 0xF3000000u, (u32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt));
        htm_emit_gfx(gfx, 0xE7000000u, 0x00000000u);
        u32 w2 = nm::view::PictureFileView(pf).width();
        tile_w0 = (u32)(((((s32)((w2 >> 1) + 7u) >> 3) & 0x1FF) << 9) | 0xF5400000);
    }

    htm_emit_gfx(gfx, tile_w0, wrap_bits);
    u32 wf = nm::view::PictureFileView(pf).width();
    u32 hf = nm::view::PictureFileView(pf).height();
    htm_emit_gfx(gfx, 0xF2000000u, ((((wf - 1u) * 4u) & 0xFFFu) << 12) | (((hf - 1u) * 4u) & 0xFFFu));
    dl = gfx;
    return (s32)pf;
}

s32 htm_load_picture_file_texture_wrapped(P<P<void>> dl, s32 file, s32 cms, s32 cmt, s32 masks, s32 maskt) {
    u32 gfx = *P<u32>(dl.a);
    s32 pf = htm_load_picture_file_texture_wrapped_dl(gfx, file, cms, cmt, masks, maskt);
    if (pf != 0) {
        *P<u32>(dl.a) = gfx;
    }
    return pf;
}

// func_80013860 (run_animation_frame_events)
// Runs the events attached to the current animation frame: sounds, face/look changes,
// hand poses, and rope events (pushing a rope, grabbing or releasing a rope hold).
void htm_run_animation_frame_events(s32 arg0, s32 arg1) {
    s32 slot = (s32)(s16)arg0;
    s32 anim_file = (s32)*P<s16>(nm::addr::animation_stream_file + (u32)(slot * 0xC0));
    u32 events = (u32)native::movex_anim_recpart(anim_file);
    if (events == 0) {
        return;
    }

    u32 model_off = (u32)(slot * 0xB24);
    u32 slot_off8 = (u32)(slot * 8);
    for (u32 i = 0; i < 8u; ++i) {
        u32 ev = events + i * 2u;
        u8 kind = nm::view::BytePairView(ev).b1();
        if (kind != 0 && (s32)nm::view::BytePairView(ev).b0() == (s32)(s16)arg1) {
            // Sounds, looks and hand poses.
            if (kind < 0xAAu) {
                if (nm::animation_sound_events() != 0) {
                    native::gce_play_wrestler_sound(slot, (s32)kind | 0x100);
                }
            } else if (kind < 0xB0u) {
                native::tfs_run_model_look_event(slot, (s32)kind - 0xAA);
            } else if (kind < 0xC8u) {
                native::sh_set_hand_pose(slot, (s32)kind - 0xB0);
            } else {
                s32 idx = (s32)kind - 0xC8;
                // Rope pushes.
                if (idx < 0x14) {
                    s32 rkind = (s32)(s8)*P<u8>(nm::addr::anim_rope_event_kinds + (u32)idx);
                    if (rkind == 6 && nm::f64_280() <= (f64)*P<f32>(nm::addr::wrestler_place_z + model_off)) {
                        rkind = 0;
                    }
                    if ((s16)rkind == 0xA && (f64)*P<f32>(nm::addr::slot_bone_world_y + model_off) == 0.0) {
                        rkind = 0;
                    }
                    if ((s16)rkind > 0) {
                        f32 px = *P<f32>(nm::addr::wrestler_place_x + model_off);
                        f32 pz = *P<f32>(nm::addr::wrestler_place_z + model_off);
                        // Ring ropes sit at |x|,|z| = 230u: only a body physically at the ring can push them.
                        if (std::fabs(px) > 320.0f || std::fabs(pz) > 320.0f) {
                            continue;
                        }
                        s32 side;
                        if (pz <= px) {
                            side = (-pz <= px) ? 1 : 2;
                        } else {
                            side = (-pz <= px) ? 0 : 3;
                        }
                        s32 hq = LIFT_TRUNC_W_D(((f64)(-*P<f32>(nm::addr::wrestler_model_heading + model_off)) + nm::f64_45()) * nm::f64_0p011111111111111112());
                        if ((s16)rkind == 9) {
                            side = hq + 3;
                        } else if ((side & 1) != ((hq + 2) & 1)) {
                            if (side & 1) {
                                side = (pz >= 0.0f) ? 0 : 2;
                            } else {
                                side = (px >= 0.0f) ? 1 : 3;
                            }
                        }
                        s32 s16_side = (s32)(s16)side;
                        s32 sq = (s16_side < 0 ? s16_side + 3 : s16_side) >> 2;
                        s32 side_mod = s16_side - sq * 4;
                        f32 coord = (side_mod & 1) ? pz : px;
                        if ((s16)rkind == 6 && *P<f32>(nm::addr::wrestler_place_z + model_off) >= 230.0f) {
                            rkind = 0xC;
                        }
                        native::gwm_push_ropes((s32)(s16)rkind, (s32)(s16)side_mod, coord);
                    }
                } else {
                    s32 hidx = (s32)(s16)((s32)kind - 0xDC);
                    // Rope holds.
                    if (hidx >= 0x14) {
                        native::phys_release_slot_rope_hold(slot, (s32)*P<s8>(nm::addr::anim_rope_event_kinds + (u32)hidx));
                    } else if ((s16)(hidx % 10) == 0) {
                        if (hidx < 0xA) {
                            native::phys_release_slot_rope_hold(slot, 1);
                            native::phys_release_slot_rope_hold(slot, 2);
                            native::phys_release_slot_rope_hold(slot, 3);
                        } else {
                            native::phys_release_slot_rope_hold(slot, 5);
                            native::phys_release_slot_rope_hold(slot, 6);
                            native::phys_release_slot_rope_hold(slot, 7);
                        }
                    } else {
                        s32 rope_id, hand_id;
                        if (hidx < 0xA) {
                            rope_id = 2 - ((hidx - 1) % 3);
                            hand_id = LIFT_TRUNC_W_D((f64)(hidx - 1) * nm::f64_0p3333333333333333_3()) + 1;
                        } else {
                            rope_id = 2 - ((hidx - 0xB) % 3);
                            hand_id = LIFT_TRUNC_W_D((f64)(hidx - 0xB) * nm::f64_0p3333333333333333_4()) + 5;
                        }
                        s32 hand_s16 = (s32)(s16)hand_id;
                        u32 b_off = (u32)((s32)*P<s8>(nm::addr::rope_hold_hand_bones + (u32)hand_s16) * 0x7C) + model_off;
                        f32 bx = *P<f32>(nm::addr::model_bone_world_x + b_off);
                        f32 bz = *P<f32>(nm::addr::model_bone_world_z + b_off);
                        // Only attach a hand to a ring rope when the hand is physically near the ring (|x|,|z| <= 320u).
                        if (std::fabs(bx) > 320.0f || std::fabs(bz) > 320.0f) {
                            continue;
                        }
                        s32 hside;
                        if (bz <= bx) {
                            hside = (-bz <= bx) ? 1 : 2;
                        } else {
                            hside = (-bz <= bx) ? 0 : 3;
                        }
                        native::phys_set_rope_holder(slot, hand_s16, (s32)(s16)hside, (s32)(s16)rope_id);
                        native::phys_release_slot_rope_hold(slot, hand_s16);
                        *P<s8>(nm::addr::slot_rope_hold_ropes + slot_off8 + (u32)hand_s16) = (s8)rope_id;
                        *P<s8>(nm::addr::slot_rope_hold_sides + slot_off8 + (u32)hand_s16) = (s8)hside;
                    }
                }
            }
        }
    }
}

// func_80118368 (read_slot_controls)
// Per-frame control for one match slot: reads and remaps the controller (or runs the CPU),
// handles HUD toggling, runs the wrestler's state steps, and applies end-of-animation
// pose fixes.
bool hard_cam_active_now();
static inline u16 rotate_dpad_hardcam(u16 b) {
    u16 out = static_cast<u16>(b & ~0x0F00u);
    if (b & 0x0800u) out |= 0x0100u; // Physical UP    -> Game RIGHT (-render_x, away into background audience)
    if (b & 0x0100u) out |= 0x0400u; // Physical RIGHT -> Game DOWN  (-render_z, right toward JR & King)
    if (b & 0x0400u) out |= 0x0200u; // Physical DOWN  -> Game LEFT  (+render_x, toward hard cam)
    if (b & 0x0200u) out |= 0x0800u; // Physical LEFT  -> Game UP    (+render_z, left toward ramp/stage)
    return out;
}

void htm_read_slot_controls(s32 slot, s32 arg2) {
    auto wrestler = nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
    if (wrestler.superstar_s() == -1) {
        return;
    }

    // Controller input and HUD toggles.
    if (!(nm::match_flags() & 0x02000000)) {
        s32 ctrl = *P<s32>(nm::addr::slot_controllers_in_match + (u32)(slot * 4));
        u32 c_off = (u32)(ctrl * 0xC);
        u32 h_off = (u32)(slot * 0x38);
        nm::view::ControlHistoryView(nm::addr::control_histories + h_off).held() = *P<u16>(nm::addr::controller_held + c_off);
        nm::view::ControlHistoryView(nm::addr::control_histories + h_off).pressed() = *P<u16>(nm::addr::controller_pressed + c_off);
        native::ctrl_remap_buttons_by_layout(ctrl, (s32)(nm::addr::control_history_held + h_off), arg2);
        native::ctrl_remap_buttons_by_layout(ctrl, (s32)(nm::addr::control_history_pressed + h_off), arg2);
        if (!(wrestler.control_flags() & 8u) && native::hard_cam_active_now()) {
            auto ch_hc = nm::view::ControlHistoryView(nm::addr::control_histories + h_off);
            ch_hc.held() = rotate_dpad_hardcam(ch_hc.held());
            ch_hc.pressed() = rotate_dpad_hardcam(ch_hc.pressed());
        }
        nm::view::ControlHistoryView(nm::addr::control_histories + h_off).input_stick_x() = (s16)(s8)*P<u8>(nm::addr::controller_stick_x + c_off);
        nm::view::ControlHistoryView(nm::addr::control_histories + h_off).input_stick_y() = (s16)(s8)*P<u8>(nm::addr::controller_stick_y + c_off);

        s32 toggle = 0;
        if (*P<u16>(nm::addr::controller_pressed + c_off) & 0x2000u) {
            toggle = (*P<u16>(nm::addr::controller_held + c_off) & 0xFu) ? 1 : 0;
        }
        if (toggle != 0) {
            s32 mf = nm::match_flags();
            if ((mf & 0x1000) && !(*P<u16>(nm::addr::match_hud_suppress_flags) & 1u) &&
                (!(wrestler.control_flags() & 3u) || (mf & 0x400000))) {
                toggle = 0;
                mf = nm::match_flags();
            }
            if (mf & 0x3A000) {
                toggle &= -((s32)(*P<u16>(nm::addr::match_hud_suppress_flags) & 1u));
            }
            if ((mf & 0x4000) && !(*P<u16>(nm::addr::match_hud_suppress_flags) & 1u) &&
                ((mf & 0x600000) || (nm::match_rules() & 0x100000))) {
                toggle = 0;
            }
            if (toggle != 0) {
                u8 cf = wrestler.control_flags();
                if (cf & 8u) {
                    wrestler.control_flags() = (u8)(cf & 0xF7u);
                } else {
                    wrestler.control_flags() = (u8)(cf | 8u);
                    nm::view::AiRecordView(nm::addr::ai_records + (u32)(slot * 0xB0)).plan() = 0;
                }
                if (nm::match_flags() & 0x4000) {
                    u32 r_off = (u32)(slot * 0x1C);
                    if (wrestler.control_flags() & 8u) {
                        *P<s8>(nm::addr::match_slot_record_cpu_ran + r_off) = 1;
                    } else {
                        *P<s8>(nm::addr::slot_result_records + r_off) = 1;
                    }
                }
            }
        }
    }

    // CPU-controlled: run the CPU steps.
    if (wrestler.control_flags() & 8u) {
        u32 h_off = (u32)(slot * 0x38);
        if (wrestler.state() != 0xA3) {
            do {
                native::ringstage_cpu_step((s32)(s8)slot);
            } while (wrestler.flags_88() & 1u);
            u32 ai_off = (u32)(slot * 0xB0);
            const nm::view::ControlHistoryView ch(nm::addr::control_histories + h_off);
            ch.held() = nm::view::AiRecordView(nm::addr::ai_records + ai_off).buttons_held();
            ch.pressed() = nm::view::AiRecordView(nm::addr::ai_records + ai_off).buttons_pressed();
            ch.input_stick_x() = (s16)(s8)static_cast<u8>(nm::view::AiRecordView(nm::addr::ai_records + ai_off).stick_x());
            ch.input_stick_y() = (s16)(s8)static_cast<u8>(nm::view::AiRecordView(nm::addr::ai_records + ai_off).special_byte_13());
        } else {
            const nm::view::ControlHistoryView ch(nm::addr::control_histories + h_off);
            ch.held() = 0u;
            ch.pressed() = 0u;
            ch.input_stick_x() = 0;
            ch.input_stick_y() = 0;
        }
    }

    u32 h_off = (u32)(slot * 0x38);
    const nm::view::ControlHistoryView ch_taunt(nm::addr::control_histories + h_off);
    s32 ax = native::math_iabs((s32)ch_taunt.input_stick_x());
    s32 ay = (ax >= 0x29) ? 0x29 : native::math_iabs((s32)ch_taunt.input_stick_y());
    ch_taunt.taunt() = (ax >= 0x29 || ay >= 0x29) ? 1 : 0;

    // Run state steps until settled.
    native::tfs_push_control_history(slot);
    do {
        native::cfg_run_wrestler_state_step(slot);
    } while (wrestler.flags_88() & 1u);

    s32 af = (s32)wrestler.anim_frame();
    if (af == 0) af = 1;
    u16 f80 = wrestler.flags_80();
    // End-of-animation pose handling.
    if (f80 & 1u) {
        if (af >= (s32)wrestler.flag_2fc()) {
            s16 afile = wrestler.anim_file();
            if (afile != 0x30E7 && afile != 0x31C9) {
                wrestler.flags_80() = (u16)(f80 | 8u);
                s32 wptr = (s32)wrestler.addr();
                native::gta_apply_lying_end_pose(wptr);
                native::qcs_set_place_from_end_level(wptr);
            }
        }
    } else {
        if (af >= (s32)wrestler.flag_2fc()) {
            s16 afile = wrestler.anim_file();
            if (afile != 0x30E7 && afile != 0x31C9) {
                wrestler.flags_80() = (u16)(f80 | 8u);
                s32 wptr = (s32)wrestler.addr();
                native::gta_apply_lying_end_pose(wptr);
                native::qcs_set_place_from_end_level(wptr);
            }
        }
        u16 f80_now = wrestler.flags_80();
        if (!(f80_now & 8u) &&
            af >= (s32)wrestler.anim_byte_2f6() &&
            af <= (s32)wrestler.anim_rec_byte(0xFu)) {
            wrestler.flags_80() = (u16)(f80_now | 1u);
        }
    }
    wrestler.flags_88() = (u16)(wrestler.flags_88() | 2u);
}

// Host-buffer mirror of htm_show_move_info: reads move grade/property byte at move[0]
// and null-terminated name string at move + 0xC.
void htm_show_move_info_host(const u8* move, s32 index, u32 arg2) {
    u8 grades_buf[10];
    for (s32 k = 0; k < 10; k++) {
        grades_buf[k] = *P<u8>(nm::addr::move_rating_grades_str + (u32)k);
    }
    const s32 marks_buf[3] = {
        nm::move_mark_texts(),
        *P<s32>(nm::addr::move_rating_marks_y),
        *P<s32>(nm::addr::move_rating_marks_z),
    };

    const u8 flag = (u8)arg2;
    if (move != nullptr) {
        // Name and grade.
        native::gwm_make_text_widget_host(1, index, 0x16, 0xA8, 9, 0xC, move + 0xC, 9, -1, -1);
        native::gwm_menu_widget_command(1, index, 0, 0x8005, -0x4E20, 0);

        u32 grade = (u32)move[0] >> 4;
        if ((s32)grade >= 9) {
            grade = 8;
        }
        s32 ch = (s32)grades_buf[grade & (u32)((s32)~grade >> 31)];
        u8 text_buf[32]{};
        native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)nm::addr::fmt_single_char, ch, 0);
        native::gwm_make_text_widget_host(1, index + 1, 0x48, 0xBF, 0x12, 0xC, text_buf, 5, -1, -1);
        native::gwm_menu_widget_command(1, index + 1, 0, 0x8005, -0x4E20, 0);

        s32 cmd_a3;
        s32 cmd_p0;
        // Property marks.
        if ((move[0] & 2u) != 0u) {
            native::gwm_make_text_widget(1, index + 2, 0x8C, 0xBF, 0xE, 0xE, (s32)nm::addr::move_info_mark_text, 5, -1, -1);
            cmd_a3 = 0x8005;
            cmd_p0 = -0x4E20;
        } else {
            cmd_a3 = 0x80;
            cmd_p0 = 0;
        }
        native::gwm_menu_widget_command(1, index + 2, 0, cmd_a3, cmd_p0, 0);

        if ((move[0] & 1u) != 0u) {
            native::gwm_make_text_widget(1, index + 3, 0x48, 0xCE, 0xE, 0xE, (s32)nm::addr::move_info_mark_text, 5, -1, -1);
            cmd_a3 = 0x8005;
            cmd_p0 = -0x4E20;
        } else {
            cmd_a3 = 0x80;
            cmd_p0 = 0;
        }
        native::gwm_menu_widget_command(1, index + 3, 0, cmd_a3, cmd_p0, 0);

        u32 mark_idx = ((u32)move[0] & 0xCu) >> 2;
        if ((u32)(mark_idx - 1u) < 2u) {
            s32 mark_ptr = marks_buf[mark_idx];
            native::gwm_make_text_widget(1, index + 4, 0x8C, 0xCE, 0xA, 0xA, mark_ptr, 5, -1, -1);
            cmd_a3 = 0x8005;
            cmd_p0 = -0x4E20;
        } else {
            cmd_a3 = 0x80;
            cmd_p0 = 0;
        }
        native::gwm_menu_widget_command(1, index + 4, 0, cmd_a3, cmd_p0, 0);
    }

    s32 final_a3;
    s32 final_p0;
    if (flag != 0) {
        native::gwm_menu_widget_command(1, 8, 2, 0x9B, 0xAE, 0);
        final_a3 = 0x8005;
        final_p0 = -0x4E20;
    } else {
        final_a3 = 0x80;
        final_p0 = 0;
    }
    native::gwm_menu_widget_command(1, 8, 0, final_a3, final_p0, 0);
}

// func_8012743C (show_move_info)
// Shows the info block for a move in the editor: its name, grade letter, and the marks
// for its properties, creating or hiding each text widget.
void htm_show_move_info(P<u8> move, s32 index, u32 arg2) {
    u8 grades_buf[10];
    for (s32 k = 0; k < 10; k++) {
        grades_buf[k] = *P<u8>(nm::addr::move_rating_grades_str + (u32)k);
    }
    const s32 marks_buf[3] = {
        nm::move_mark_texts(),
        *P<s32>(nm::addr::move_rating_marks_y),
        *P<s32>(nm::addr::move_rating_marks_z),
    };

    const u8 flag = (u8)arg2;
    if (move.a != 0) {
        // Name and grade.
        native::gwm_make_text_widget(1, index, 0x16, 0xA8, 9, 0xC, (s32)(move.a + 0xC), 9, -1, -1);
        native::gwm_menu_widget_command(1, index, 0, 0x8005, -0x4E20, 0);

        u32 grade = (u32)(*P<u8>(move.a)) >> 4;
        if ((s32)grade >= 9) {
            grade = 8;
        }
        s32 ch = (s32)grades_buf[grade & (u32)((s32)~grade >> 31)];
        u8 text_buf[32]{};
        native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)nm::addr::fmt_single_char, ch, 0);
        native::gwm_make_text_widget_host(1, index + 1, 0x48, 0xBF, 0x12, 0xC, text_buf, 5, -1, -1);
        native::gwm_menu_widget_command(1, index + 1, 0, 0x8005, -0x4E20, 0);

        s32 cmd_a3;
        s32 cmd_p0;
        // Property marks.
        if ((*P<u8>(move.a) & 2) != 0) {
            native::gwm_make_text_widget(1, index + 2, 0x8C, 0xBF, 0xE, 0xE, (s32)nm::addr::move_info_mark_text, 5, -1, -1);
            cmd_a3 = 0x8005;
            cmd_p0 = -0x4E20;
        } else {
            cmd_a3 = 0x80;
            cmd_p0 = 0;
        }
        native::gwm_menu_widget_command(1, index + 2, 0, cmd_a3, cmd_p0, 0);

        if ((*P<u8>(move.a) & 1) != 0) {
            native::gwm_make_text_widget(1, index + 3, 0x48, 0xCE, 0xE, 0xE, (s32)nm::addr::move_info_mark_text, 5, -1, -1);
            cmd_a3 = 0x8005;
            cmd_p0 = -0x4E20;
        } else {
            cmd_a3 = 0x80;
            cmd_p0 = 0;
        }
        native::gwm_menu_widget_command(1, index + 3, 0, cmd_a3, cmd_p0, 0);

        u32 mark_idx = ((u32)*P<u8>(move.a) & 0xCu) >> 2;
        if ((u32)(mark_idx - 1u) < 2u) {
            s32 mark_ptr = marks_buf[mark_idx];
            native::gwm_make_text_widget(1, index + 4, 0x8C, 0xCE, 0xA, 0xA, mark_ptr, 5, -1, -1);
            cmd_a3 = 0x8005;
            cmd_p0 = -0x4E20;
        } else {
            cmd_a3 = 0x80;
            cmd_p0 = 0;
        }
        native::gwm_menu_widget_command(1, index + 4, 0, cmd_a3, cmd_p0, 0);
    }

    s32 final_a3;
    s32 final_p0;
    if (flag != 0) {
        native::gwm_menu_widget_command(1, 8, 2, 0x9B, 0xAE, 0);
        final_a3 = 0x8005;
        final_p0 = -0x4E20;
    } else {
        final_a3 = 0x80;
        final_p0 = 0;
    }
    native::gwm_menu_widget_command(1, 8, 0, final_a3, final_p0, 0);
}

// func_8012CEE8 (draw_title_logo_row)
// Draws the title screen's animated logo rows: eleven strips of the logo picture with a
// per-strip offset.
void htm_draw_title_logo_row(P<P<s32>> display_list) {
    u32 dl = *P<u32>(display_list.a);
    const nm::PictureData pd = native::menu_text_picture_data_native(0x458A);
    if (pd.picture != 0) {
        f64 scale = nm::f64_0p9_4();
        htm_emit_gfx(dl, 0xFC5196A3u, 0x112CFE7Fu);
        htm_emit_gfx(dl, 0xE2001E01u, 0u);
        htm_emit_gfx(dl, 0xFD100000u, (u32)(pd.palette - (s32)0x80000000u));
        htm_emit_gfx(dl, 0xE8000000u, 0u);
        htm_emit_gfx(dl, 0xF5000100u, 0x07000000u);
        htm_emit_gfx(dl, 0xE6000000u, 0u);
        htm_emit_gfx(dl, 0xF0000000u, 0x073FC000u);
        htm_emit_gfx(dl, 0xE7000000u, 0u);

        s32 row_step = 0;
        s32 row_y = 0;
        // Each strip.
        for (s32 i = 0; i < 0xB; i++) {
            s32 vtx_base = nm::menu_vertex_cursor();
            u32 vtx_cmd = (i & 1) ? 0x01006018u : 0x0100600Cu;
            s32 phys = native::os_virtual_to_physical(vtx_base);
            htm_emit_gfx(dl, vtx_cmd, (u32)phys);

            s32 tex_t = row_step * 8;
            s32 screen_y = (s32)((f64)(tex_t - 0x68) * scale);
            s32 x_pos = -0xA0;
            for (s32 j = 0; j < 6; j++) {
                s32 screen_x = (s32)((f64)x_pos * scale);
                s32 vcur = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = vcur + 0x10;
                native::ovl_init_sprite_rect(vcur, screen_x, screen_y, j << 6, tex_t);
                x_pos += 0x40;
            }

            if (i != 0) {
                s32 v_a = 0;
                s32 v_b = 2;
                s32 v_c = 0xE;
                s32 v_d = 0xC;
                for (s32 k = 0; k < 5; k++) {
                    s32 uls = (k << 6) - 1;
                    if (uls < 0) {
                        uls = 0;
                    }
                    s32 lrs = (k << 6) + 0x41;
                    if (lrs >= 0x140) {
                        lrs = 0x13F;
                    }
                    s32 ult = row_y - 0x19;
                    if (ult < 0) {
                        ult = 0;
                    }
                    s32 lrt = row_y + 1;
                    if (lrt >= 0xF0) {
                        lrt = 0xEF;
                    }
                    native::gcf_load_texture_tile_dl(dl, pd.pixels, 1, 0x140, uls, ult, lrs, lrt);

                    u32 w0, w1;
                    if (i & 1) {
                        u32 t0 = (u32)(v_a & 0xFF) << 16;
                        u32 t1 = (u32)(v_c & 0xFF);
                        w0 = t0 | ((u32)(v_b & 0xFF) << 8) | t1 | 0x07000000u;
                        w1 = t0 | (t1 << 8) | (u32)(v_d & 0xFF);
                    } else {
                        u32 t0 = (u32)(v_d & 0xFF) << 16;
                        u32 t1 = (u32)(v_b & 0xFF);
                        w0 = t0 | ((u32)(v_c & 0xFF) << 8) | t1 | 0x07000000u;
                        w1 = t0 | (t1 << 8) | (u32)(v_a & 0xFF);
                    }
                    htm_emit_gfx(dl, w0, w1);

                    v_a += 2;
                    v_b += 2;
                    v_c += 2;
                    v_d += 2;
                }
            }
            row_step += 3;
            row_y += 0x18;
        }
    }

    htm_emit_gfx(dl, 0xDF000000u, 0u);
    *P<u32>(display_list.a) = dl;
}

// func_80142CAC (parts_page_run)
// Runs the parts page for one frame: value editing on row 10, list scrolling on row 9
// (with sub-pages), and the delayed preview update. Returns -1 to stay on the page.
s32 htm_parts_page_run(void) {
    const s32 subpage_info = 0;
    s32 cur_row = (s32)nm::parts_page_cursor_row();
    u32 row_ptr = static_cast<u32>(nm::part_page_rows()) + (u32)(cur_row * 0x88);
    native::util_actor_looks(0);

    s32 cur_row_2 = (s32)nm::parts_page_cursor_row();
    // Row 10: choose a column and change its value.
    if (cur_row_2 == 0xA) {
        if (nm::view::MenuRowView(row_ptr).slide_offset() != 0) {
            native::hfs_update_part_row((s32)row_ptr);
            return (s32)nm::menu_screen();
        }
        s32 choice = (s32)nm::view::MenuRowView(row_ptr).choice();
        u16 kind_data = nm::view::MenuRowView(row_ptr).kind_data();
        u32 slot_base = row_ptr + 0x74u;
        u32 val = (u32)*P<u8>(slot_base + (u32)choice);
        s32 bit_count = 0;
        for (s32 i = 0; i < 6; i++) {
            bit_count += ((s32)kind_data >> i) & 1;
        }
        if (bit_count != 0) {
            u16 pad_rep = nm::pad_repeat();
            if ((pad_rep & 0x800u) != 0) {
                s32 next_c = (s32)static_cast<u8>(nm::view::MenuRowView(row_ptr).choice()) - 1;
                nm::view::MenuRowView(row_ptr).choice() = (s8)next_c;
                if ((next_c & 0x80) != 0) {
                    nm::view::MenuRowView(row_ptr).choice() = (s8)(bit_count - 1);
                }
                nm::menu_sound() = 0x401;
                return -1;
            }
            if ((pad_rep & 0x400u) != 0) {
                s32 next_c = (s32)static_cast<u8>(nm::view::MenuRowView(row_ptr).choice()) + 1;
                nm::view::MenuRowView(row_ptr).choice() = (s8)next_c;
                if ((s32)(s8)next_c >= bit_count) {
                    nm::view::MenuRowView(row_ptr).choice() = 0;
                }
                nm::menu_sound() = 0x401;
                return -1;
            }
        }

        u16 kind_data_2 = nm::view::MenuRowView(row_ptr).kind_data();
        u32 max_col;
        if ((kind_data_2 & 0x40u) != 0) {
            max_col = 3u;
        } else {
            max_col = ((kind_data_2 & 0x80u) != 0) ? 7u : 0xBu;
        }
        u16 pad_rep_2 = nm::pad_repeat();
        if ((pad_rep_2 & 0x200u) != 0) {
            u32 lo = val & 0xFu;
            val -= 1u;
            if (lo == 0) {
                val = max_col;
            }
        } else if ((pad_rep_2 & 0x100u) != 0) {
            if ((s32)(val & 0xFu) < (s32)max_col) {
                val += 1u;
            } else {
                val &= ~0xFu;
            }
        } else if ((nm::view::MenuRowView(row_ptr).kind_data() & 0xC0u) == 0) {
            u16 pad_prs = nm::pad_pressed();
            if ((pad_prs & 8u) == 0) {
                if ((pad_prs & 4u) != 0) {
                    val += 0x10u;
                    if ((s32)val >= 0x30) {
                        val -= 0x30u;
                    }
                }
            } else {
                val -= 0x10u;
                if ((s32)val < 0) {
                    val += 0x30u;
                }
            }
        }

        u32 dst = slot_base + (u32)(s32)nm::view::MenuRowView(row_ptr).choice();
        if ((u32)*P<u8>(dst) != val) {
            *P<u8>(dst) = (u8)val;
            native::ui_apply_part_row_colours((s32)row_ptr);
            nm::menu_sound() = 0x404;
            return -1;
        }
        return -1;
    }

    // Row 9: scrolling and sub-pages.
    if (cur_row_2 == 9) {
        u32 entry_ptr = nm::addr::parts_page_part_table + (u32)((s32)nm::view::MenuRowView(row_ptr).label_index() * 0xA);
        if (nm::view::PartEntryByteView(entry_ptr).b4() >= 2 && (nm::pad_repeat() & 0x330u) != 0) {
            s16 old_78 = nm::view::MenuRowView(row_ptr).word_78();
            do {
                if ((nm::pad_repeat() & 0x220u) != 0) {
                    s32 v = (s32)static_cast<u16>(nm::view::MenuRowView(row_ptr).word_78()) - 1;
                    nm::view::MenuRowView(row_ptr).word_78() = (s16)v;
                    if ((v & 0x8000) != 0) {
                        nm::view::MenuRowView(row_ptr).word_78() = (s16)((s32)(s8)nm::view::PartEntryByteView(entry_ptr).b4_u() - 1);
                    }
                } else {
                    s32 v = (s32)static_cast<u16>(nm::view::MenuRowView(row_ptr).word_78()) + 1;
                    nm::view::MenuRowView(row_ptr).word_78() = (s16)v;
                    if ((s32)(s16)v >= (s32)nm::view::PartEntryByteView(entry_ptr).b4()) {
                        nm::view::MenuRowView(row_ptr).word_78() = 0;
                    }
                }
            } while ((subpage_info & 0xFF) == 0);
            if (old_78 != nm::view::MenuRowView(row_ptr).word_78()) {
                nm::view::MenuRowView(row_ptr).list_count() = (s16)(subpage_info & 0xFF);
                nm::menu_sound() = 0x40A;
                native::menu_set_list_row_position((s32)row_ptr, 8, (s32)(((u32)subpage_info >> 16) & 0xFFu));
                u32 target_row = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a) + (u32)((s32)nm::view::MenuRowView(row_ptr).kind_data() * 0x88);
                nm::view::MenuRowView(target_row).word_78() = static_cast<u16>(nm::view::MenuRowView(row_ptr).word_78());
            }
        } else if (native::agm_scroll_list_row_input((s32)row_ptr, 8) != 0) {
            nm::parts_page_preview_delay() = 0;
            nm::menu_sound() = 0x404;
        }
        // Delayed preview of the highlighted choice.
        if (nm::parts_page_preview_delay() < 0) {
            if (native::util_actor_is_hidden(0) == 0) {
                u32 rows_base = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a);
                native::hfs_update_part_row((s32)(rows_base + 0x550u));
                nm::parts_page_preview_delay() = 0;
            }
        }
        s32 key = (s32)nm::view::MenuRowView(row_ptr).choice() + (s32)nm::view::MenuRowView(row_ptr).list_top() + ((s32)nm::view::MenuRowView(row_ptr).word_78() << 8);
        if (nm::parts_page_last_choice_key() != key) {
            s32 delay = nm::parts_page_preview_delay() + 1;
            nm::parts_page_preview_delay() = delay;
            if (delay >= 7) {
                nm::parts_page_last_choice_key() = key;
                s32 idx = (s32)nm::view::MenuRowView(row_ptr).choice() + (s32)nm::view::MenuRowView(row_ptr).list_top();
                s32 part_choice = (s32)*P<u8>(nm::addr::cursor_part_choices + (u32)idx);
                native::mn_set_cursor_part_choice(part_choice);
                nm::parts_page_preview_delay() = -1;
            }
        }
    }
    return -1;
}

// func_8012422C (reset_move_slots_from_moveset)
// Rebuilds the editor's move slot records from the moveset: resolves each slot's files,
// looks up its name in the text files and collects favourites.
void htm_reset_move_slots_from_moveset(P<void> editor) {
    for (s32 idx = 0x13; idx >= 0; idx--) {
        nm::view::EditorStateView(editor.a + (u32)idx).move_slot_flags() = -1;
    }

    s16 files[5];
    s32 fav_count = 0;
    u32 record_at = nm::addr::move_slot_table;
    // Each move slot.
    for (s32 j = 0; j < 0x8B; j++, record_at += 0x68u) {
        u32 allow_zero = (u32)nm::view::MoveSlotRecordView(record_at).slot_0();
        s32 move_slot = (s32)nm::view::MoveSlotRecordView(record_at).moveset_id();
        files[0] = (s16)nm::view::MoveSlotRecordView(record_at).slot_1();
        files[1] = (s16)nm::view::MoveSlotRecordView(record_at).slot_2();
        files[2] = (s16)nm::view::MoveSlotRecordView(record_at).slot_3();
        files[3] = (s16)nm::view::MoveSlotRecordView(record_at).slot_4();
        files[4] = 0;

        for (s32 k = 0; k < 5; k++) {
            if (files[k] == 0) {
                if (allow_zero == 0) {
                    files[k] = -1;
                } else {
                    allow_zero = 0;
                }
            }
        }
        for (s32 s = 1; s < 5; s++) {
            if (files[s] == 0) {
                for (s32 m = s; m > 0; m--) {
                    files[m] = files[m - 1];
                }
                files[0] = 0;
                break;
            }
        }

        u32 editor_slot = editor.a + (u32)(j * 2);
        nm::view::EditorStateView(editor_slot).move_slot_base() = -1;

        s32 move_idx = 0;
        s32 found = 0;
        u32 moveset_entry = editor.a + (u32)(move_slot * 6);
        // Find the slot's move name.
        for (s32 f = 0; f < 5 && found == 0; f++) {
            if (files[f] != -1) {
                u32 text_file = (u32)native::qcs_load_page_text_file((s32)(s16)(files[f] + 0x4B79));
                u8 entry_count = nm::view::DataTableHeaderView(text_file).count_byte();
                u32 cursor = text_file + 9u;
                s32 rem = (s32)entry_count - 1;
                if (entry_count != 0) {
                    for (;;) {
                        u32 b0 = (u32)nm::view::MoveSlotCursorView(cursor).b9();
                        u32 b1 = (u32)nm::view::MoveSlotCursorView(cursor).ba();
                        s16 target_id = nm::view::RosterMoveTailView(moveset_entry).move_id_s();
                        cursor += 11u;
                        if ((s16)((b0 << 8) | b1) == target_id || target_id == 0) {
                            nm::view::EditorStateView(editor_slot).move_slot_base() = (s16)move_idx;
                            found = 1;
                            if (nm::view::RosterMoveTailView(moveset_entry).flag_4() != 0) {
                                if (fav_count < 0x14) {
                                    nm::view::EditorStateView(editor.a + (u32)fav_count).move_slot_flags() = (s8)j;
                                }
                                fav_count++;
                            }
                            break;
                        }
                        u8 ch;
                        do {
                            ch = *P<u8>(cursor);
                            cursor++;
                        } while (ch != 0);
                        move_idx++;
                        s32 prev_rem = rem;
                        rem--;
                        if ((prev_rem & 0xFF) == 0) {
                            break;
                        }
                    }
                }
            }
        }
        if (nm::view::EditorStateView(editor_slot).move_slot_base() == -1) {
            nm::view::EditorStateView(editor_slot).move_slot_base() = 0;
        }
    }
}

// func_8012C85C (draw_card_match_entry)
// Draws one match entry on the card page: an "empty" label, or the match picture, title
// marker, participant names and photos.
void htm_draw_card_match_entry(s32 arg0, s32 menu_row, s32 arg2) {
    u32 dl = *P<u32>((u32)arg0);
    u32 dl_cur = dl + 8u;
    s32 entry_off = arg2 * 0x22;
    u32 style = static_cast<u32>(P<void>(nm::view::MenuRowView(menu_row).style()).a);
    u32 pts = nm::view::WidgetStyleView(style).points();
    u32 card = nm::addr::card_entries + (u32)entry_off;

    native::ui_write_grey_prim_colour((s32)dl, 0, (s32)nm::view::MenuRowView((u32)menu_row).alpha());
    native::awa_load_shared_palette_dl(dl_cur);

    // Empty entry.
    if (nm::view::CardAudienceRecView(card).word_2() == 0) {
        s32 x0 = (s32)nm::view::RowStylePointView(pts)[2u].x();
        s32 y0 = (s32)nm::view::RowStylePointView(pts)[2u].y();
        s32 x1 = (s32)nm::view::RowStylePointView(pts)[3u].x();
        s32 y1 = (s32)nm::view::RowStylePointView(pts)[3u].y();
        s32 str = native::story_card_text(0xF197);
        native::qcs_draw_styled_text_in_span_dl(dl_cur, str, 0x8030, x0, x1, y0, y1, 0x8000, 0x100);
        *P<u32>((u32)arg0) = dl_cur;
    // Filled entry.
    } else {
        auto emit_quad = [&](u32 p0, u32 p1, s32 pic_id, s32 u1, s32 v1) {
            s32 vtx = nm::menu_vertex_cursor();
            u32 g = dl_cur;
            s32 x0 = (s32)nm::view::RowStylePointView(pts)[p0].x();
            s32 y0 = (s32)nm::view::RowStylePointView(pts)[p0].y();
            s32 x1 = (s32)nm::view::RowStylePointView(pts)[p1].x();
            s32 y1 = (s32)nm::view::RowStylePointView(pts)[p1].y();
            dl_cur = g + 8u;
            nm::view::GfxView(g).w0() = 0x01004008;
            nm::view::GfxView(g).w1() = native::os_virtual_to_physical(vtx);
            if (native::gta_load_menu_picture_block_dl(dl_cur, pic_id) != 0) {
                s32 vtx2 = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = vtx2 + 0x10;
                native::awa_fill_quad_vertices(vtx2, x0, y0, x1, static_cast<u16>(y1), 0, 0, u1, v1);
                nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
                htm_emit_gfx(dl_cur, 0x07000206u, 0x604u);
            }
        };

        u8 match_kind = nm::view::CardAudienceRecView(card).flags_e();
        s32 kind_pic = (s32)*P<u16>(nm::addr::card_match_kind_pictures + (u32)match_kind * 4u);
        s32 kind_w = (*P<u16>(nm::addr::card_match_kind_pictures + (u32)match_kind * 4u + 2u) != 0) ? 0x5F : 0x7F;
        emit_quad(4u, 5u, kind_pic, kind_w, 0x1F);

        s8 title_idx = nm::view::PresetRecordView(card).title_slot();
        if (title_idx >= 0) {
            const s32 ti = static_cast<s32>(title_idx);
            const s32 icon_pic = static_cast<s32>(native::belts_icon_file_for_index(ti));
            s32 entry_pic_slot = ti;
            if (const native::ImportedBeltInfo* imp = native::belts_imported_at(ti)) {
                entry_pic_slot = native::belts_stock_slot_for_id(imp->id);
                if (entry_pic_slot < 0 || entry_pic_slot >= 7) entry_pic_slot = 0;
            }
            emit_quad(10u, 11u, icon_pic, 0x7F, 0x1F);
            emit_quad(6u, 7u, (s32)*P<u16>(nm::addr::card_match_entry_pictures + (u32)entry_pic_slot * 2u), 0x7F, 0xF);
            emit_quad(8u, 9u, 0x4854, 0x7F, 0xF);
        }

        htm_emit_gfx(dl_cur, 0xFA000000u, (u32)nm::view::MenuRowView((u32)menu_row).alpha() | 0x6FFF00u);
        *P<u32>((u32)arg0) = dl_cur;
        native::gea_draw_card_match_names(arg0, (s32)pts, (s32)card);
        native::photos_match_card_row(P<P<s32>>((u32)arg0), (s32)pts, (s32)card, (s32)nm::view::MenuRowView((u32)menu_row).alpha());
    }
}

// func_80032314 (envmixer_pull_sub_frame)
// Envelope mixer for one sub-frame: pulls the input, and emits the mix command with
// volume ramps (recomputing ramp rates at the start of a segment).
s32 htm_envmixer_pull_sub_frame_host(P<void> mixer, s16& in_off, u16& out_off, s32 out_count, s32 arg4, s32 commands) {
    s32 motion = nm::view::ALEnvMixerView(mixer.a).motion();
    u32 source = static_cast<u32>(P<void>(nm::view::ALEnvMixerView(mixer).source()).a);
    if (motion != 1 || out_count == 0) {
        return commands;
    }

    u32 fn = nm::view::PairWordView(source).second_u();
    u32 pulled = static_cast<u32>(native::dispatch_al_filter_pull_host(fn, P<void>(source), in_off, out_count, arg4, commands));

    u32 cmd = pulled + 8u;
    nm::view::Vec3iView(pulled).x() = (s32)((u32)static_cast<u16>(in_off) | 0x08000000u);
    s32 out_v = (s32)static_cast<s16>(out_off);
    nm::view::Vec3iView(pulled).y() = ((out_v + 0x440) << 16) | ((out_count * 2) & 0xFFFF);
    nm::view::Vec3iView(pulled).z() = ((out_v + 0x580) & 0xFFFF) | 0x08080000;
    nm::view::EffectSegmentLinkView(cmd).prev() = ((out_v + 0x6C0) << 16) | ((out_v + 0x800) & 0xFFFF);

    u32 next_cmd = cmd + 8u;
    u32 mix_cmd;
    s32 mix_w0;
    // New segment: compute left and right ramp rates.
    if (nm::view::ALEnvMixerView(mixer.a).first() != 0) {
        s16 pan = nm::view::ALEnvMixerView(mixer.a).pan();
        s16 vol = nm::view::ALEnvMixerView(mixer.a).volume();
        nm::view::ALEnvMixerView(mixer.a).first() = 0;

        s16 pan_l = *P<s16>(nm::addr::pan_table + (u32)((s32)pan * 2));
        s16 cvol_l = nm::view::ALEnvMixerView(mixer.a).cvol_l();
        s32 seg_end = nm::view::ALEnvMixerView(mixer.a).segment_end();
        f64 cvol_l_d = (f64)cvol_l;
        s32 tgt_l_raw = ((s32)vol * (s32)pan_l) >> 15;
        f64 tgt_l_d = (f64)(s16)tgt_l_raw;
        nm::view::ALEnvMixerView(mixer).ltgt() = (u16)tgt_l_raw;
        s32 rate_l = native::caa_envmixer_rate(cvol_l_d, tgt_l_d, seg_end, P<s16>(mixer.a + 0x24u));
        nm::view::ALEnvMixerView(mixer).lratm() = (u16)rate_l;

        s16 pan2 = nm::view::ALEnvMixerView(mixer.a).pan();
        s16 vol2 = nm::view::ALEnvMixerView(mixer.a).volume();
        s16 pan_r = *P<s16>(nm::addr::pan_table + (u32)((0x7F - (s32)pan2) * 2));
        s16 cvol_r = nm::view::ALEnvMixerView(mixer.a).cvol_r();
        s32 seg_end2 = nm::view::ALEnvMixerView(mixer.a).segment_end();
        f64 cvol_r_d = (f64)cvol_r;
        s32 tgt_r_raw = ((s32)vol2 * (s32)pan_r) >> 15;
        f64 tgt_r_d = (f64)(s16)tgt_r_raw;
        nm::view::ALEnvMixerView(mixer).rtgt() = (u16)tgt_r_raw;
        s32 rate_r = native::caa_envmixer_rate(cvol_r_d, tgt_r_d, seg_end2, P<s16>(mixer.a + 0x2Au));
        nm::view::ALEnvMixerView(mixer).rratm() = (u16)rate_r;

        u32 n8 = next_cmd + 8u;
        u32 n16 = n8 + 8u;
        u32 n24 = n16 + 8u;
        u32 n32 = n24 + 8u;
        nm::view::EffectSegmentLinkView(next_cmd).prev() = 0;
        nm::view::EffectSegmentLinkView(cmd).next() = (s32)((u32)static_cast<u16>(nm::view::ALEnvMixerView(mixer.a).cvol_l()) | 0x09060000u);
        nm::view::EffectSegmentLinkView(n8).prev() = 0;
        nm::view::EffectSegmentLinkView(next_cmd).next() = (s32)((u32)static_cast<u16>(nm::view::ALEnvMixerView(mixer.a).cvol_r()) | 0x09040000u);
        nm::view::EffectSegmentLinkView(n8).next() = (s32)((u32)static_cast<u16>(nm::view::ALEnvMixerView(mixer.a).ltgt()) | 0x09020000u);
        nm::view::EffectSegmentLinkView(n16).prev() = ((s32)static_cast<u16>(nm::view::ALEnvMixerView(mixer.a).lratm()) << 16) | (s32)nm::view::ALEnvMixerView(mixer.a).lratl();
        nm::view::EffectSegmentLinkView(n16).next() = (s32)((u32)static_cast<u16>(nm::view::ALEnvMixerView(mixer.a).rtgt()) | 0x09000000u);
        nm::view::EffectSegmentLinkView(n24).prev() = ((s32)static_cast<u16>(nm::view::ALEnvMixerView(mixer.a).rratm()) << 16) | (s32)nm::view::ALEnvMixerView(mixer.a).rratl();
        nm::view::EffectSegmentLinkView(n24).next() = (s32)((u32)static_cast<u16>(nm::view::ALEnvMixerView(mixer.a).dry_amount()) | 0x09080000u);
        next_cmd = n32 + 8u;
        mix_cmd = next_cmd;
        nm::view::PairWordView(n32).second() = (s32)static_cast<u16>(nm::view::ALEnvMixerView(mixer.a).wet_amount());
        mix_w0 = 0x03090000;
    } else {
        mix_cmd = next_cmd;
        mix_w0 = 0x03080000;
    }

    nm::view::Span2iView(mix_cmd).start() = mix_w0;
    s32 state = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(mixer).state()).a);
    nm::view::Span2iView(mix_cmd).end() = native::os_virtual_to_physical(state);
    in_off = static_cast<s16>(static_cast<u16>(static_cast<s32>(static_cast<u16>(in_off)) + out_count * 2));
    nm::view::ALEnvMixerView(mixer.a).delta() = nm::view::ALEnvMixerView(mixer.a).delta() + out_count;
    return (s32)(next_cmd + 8u);
}

s32 htm_envmixer_pull_sub_frame(P<void> mixer, s32 in_buffer, P<s16> out_buffer, s32 out_count, s32 arg4, s32 commands) {
    if (nm::view::ALEnvMixerView(mixer.a).motion() != 1 || out_count == 0) {
        return commands;
    }
    s16 in_off = *P<s16>((u32)in_buffer);
    u16 out_off = static_cast<u16>(*P<s16>(out_buffer.a));
    s32 res = htm_envmixer_pull_sub_frame_host(mixer, in_off, out_off, out_count, arg4, commands);
    *P<s16>((u32)in_buffer) = in_off;
    return res;
}

// func_8011A1B0 (build_item_gallery)
// Builds the item gallery page once the old widgets are gone: page frame, the list of
// unlocked items packed into slots, the page holding the wanted item, the photo grid
// and the page widgets.
void htm_build_item_gallery(P<void> editor) {
    s32 ready = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (ready == 0) {
        return;
    }

    native::htm_build_page_frame_widgets(0);
    native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0x64, 0);
    native::gwm_menu_widget_command(0, 0, 0, 0, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x8000, -0x64, 0);

    // Unlocked items and their slots.
    s32 unlocked = native::maf_list_unlocked_items(1, 0, (s32)(editor.a + 0x4E0u));
    nm::view::EditorStateView(editor).unlocked_count() = unlocked;

    for (s32 idx = 0x63; idx >= 0; idx--) {
        *P<s8>(nm::addr::gallery_item_slots + (u32)idx) = (s8)idx;
    }
    nm::gallery_item_slots_end() = -1;

    s32 cnt = nm::view::EditorStateView(editor).unlocked_count();
    for (s32 i = 0; i < cnt; i++) {
        s32 slot = (s32)*P<s16>(editor.a + 0x4E0u + (u32)(i * 2));
        *P<s8>(nm::addr::gallery_item_slots + (u32)slot) = -1;
        cnt = nm::view::EditorStateView(editor).unlocked_count();
    }

    u32 dst = nm::addr::gallery_item_slots;
    for (s32 j = 0; j < 0x64; j++) {
        u32 src = nm::addr::gallery_item_slots + (u32)j;
        s8 v = *P<s8>(src);
        if (v != -1) {
            *P<s8>(dst) = v;
            if (dst != src) {
                *P<s8>(src) = -1;
            }
            dst++;
        }
    }

    s32 unlocked3 = nm::view::EditorStateView(editor).unlocked_count();
    u32 preview = nm::view::EditorStateView(editor).actors();
    nm::gallery_page_count() = (u8)((0x63 - unlocked3) / 25 + 1);
    const u8 wanted_photo = static_cast<u8>(nm::view::SceneActorView(preview).wanted_photo());
    u32 page_ptr = static_cast<u32>(nm::view::EditorStateView(editor).page());
    nm::gallery_page() = 0;
    nm::view::EditorPageView(page_ptr).cursor() = 0;
    nm::gallery_cursor_item() = (s32)wanted_photo;

    // Open on the page that holds the wanted stock photo (0..99).
    if (wanted_photo < 0x64u) {
        for (s32 k = 0; k < 0x64; k++) {
            if (*P<s8>(nm::addr::gallery_item_slots + (u32)k) == static_cast<s8>(wanted_photo)) {
                u32 page_ptr2 = static_cast<u32>(nm::view::EditorStateView(editor).page());
                nm::gallery_page() = (s8)(k / 25);
                nm::view::EditorPageView(page_ptr2).cursor() = k % 25;
                break;
            }
        }
    }

    s32 shown = native::roster_caw_photo_grid((s32)nm::gallery_page(), (s32)nm::addr::gallery_item_slots, 1);
    u32 page_ptr3 = static_cast<u32>(nm::view::EditorStateView(editor).page());
    nm::parameter_points_left() = shown;
    if (nm::view::EditorPageView(page_ptr3).cursor() >= shown) {
        nm::view::EditorPageView(page_ptr3).cursor() = shown - 1;
    }

    // Page widgets.
    native::gla_make_picture_widget(1, 0x3A, 0, 0, 0x2D, 0x2D, 0x4A9A, 0x4A99, -1, -1, 0x1000);
    native::gla_make_picture_widget(1, 0x3B, 0, 0, 0x2D, 0x2D, 0x4A98, 0x4A97, 0x3A, -1, 0x1001);
    native::gwm_menu_widget_command(1, 0x3A, 7, 0xFF, 0, 1);
    native::gwm_menu_widget_command(1, 0x3B, 8, -0x6E00E0, 0, 0);
    native::gwm_menu_widget_command(1, 0x3B, 0x21, 0, 0, 0);
    native::gla_make_picture_widget(1, 0x34, 0xFA, 0x87, 0x64, 0x64, 0x4A96, 0x4A95, -1, -1, 0x1001);
    native::gwm_menu_widget_command(1, 0x34, 8, -0xE1E1E2, 0, 0);
    native::gwm_menu_widget_command(1, 0x34, 0xA, -0x3E8, 0, 0);
    native::gwm_menu_widget_command(1, 0x34, 0x10, 0xA, 0, 0);
    native::gla_make_picture_widget(1, 0x37, 0xCD, 0xBE, 0x10, 0x10, 0x49EC, 0x49EB, -1, -1, 0);
    native::gla_make_picture_widget(1, 0x38, 0x127, 0xBE, 0x10, 0x10, 0x49EE, 0x49ED, 0x37, -1, 0);

    s32 gpage = (s32)nm::gallery_page();
    s32 gcnt = (s32)nm::gallery_page_count();
    u8 text_buf[32]{};
    native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)nm::addr::fmt_page_counter, gpage + 1, gcnt);
    native::gwm_make_text_widget_host(1, 0x39, 0xFA, 0xBE, 0xE, 0x10, text_buf, 5, 0x37, -1);
    native::gwm_menu_widget_command(1, 0x37, 0x10, 0xA, 0, 1);

    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    nm::page_input_delay() = 0xA;
    nm::gallery_turn_delay() = 0;
    nm::gallery_page_step() = 0;
}

// func_8002D240 (n_al_fx_pull)
// N-audio reverb pull: saves the input into the delay line, then for each section loads
// its taps, applies feed-forward, feedback, low-pass and output gain, and advances the
// delay position. Returns the advanced command pointer.
s32 htm_n_al_fx_pull(s32 sample_offset, s32 commands) {
    u32 synth = nm::ref<u32>(nm::addr::n_synth);
    u32 main_bus = static_cast<u32>(nm::view::NSynthView(synth).main_bus());
    u32 fx = static_cast<u32>(P<void>(nm::view::NAuxBusView(main_bus).fx()).a);

    s32 buf_a = 0;
    s32 buf_b = 0x170;

    u32 acmd = (u32)native::pmc_n_al_aux_bus_pull(sample_offset, commands);
    htm_emit_gfx(acmd, 0x0C00DA83u, 0x07C007C0u);
    htm_emit_gfx(acmd, 0x0C005A82u, 0x093007C0u);

    s32 fx_in = nm::view::ALFxView(fx).input();
    acmd = (u32)static_cast<s32>(native::hfs_n_fx_save_buffer((s32)fx, fx_in, 0x7C0, (s32)acmd).a);
    htm_emit_gfx(acmd, 0x02000930u, 0x170u);

    s32 prev_out_pos = 0;
    s32 sec_idx = 0;
    // Each section.
    if ((s32)nm::view::ALFxView(fx).section_count() > 0) {
        do {
            u32 sec = static_cast<u32>(nm::view::ALFxView(fx).sections()) + (u32)((s32)(s16)sec_idx * 0x28);
            s32 cur_in = nm::view::ALFxView(fx).input();
            s32 in_pos = cur_in - nm::view::ALDelayView(sec).input() * 2;
            s32 out_pos = cur_in - nm::view::ALDelayView(sec).output() * 2;
            if (in_pos == prev_out_pos) {
                s32 tmp = buf_b;
                buf_b = buf_a;
                buf_a = tmp;
            } else {
                s32 ba = (s32)(s16)buf_a;
                acmd = (u32)nm_arg<s32>(native::hfs_n_fx_load_buffer((s32)fx, in_pos, ba, 0xB8, (s32)acmd));
            }

            s32 bb = (s32)(s16)buf_b;
            acmd = (u32)static_cast<s32>(native::agm_n_fx_load_output_buffer((s32)fx, (s32)sec, bb, (s32)acmd).a);

            s16 ff = nm::view::ALDelayView(sec).fbcoef();
            if (ff != 0) {
                htm_emit_gfx(acmd, ((u32)(u16)ff) | 0x0C000000u, ((u32)buf_a << 16) | ((u32)bb & 0xFFFFu));
                if (static_cast<s32>(static_cast<P<void>>(nm::view::ALDelayView(sec).rs()).a) == 0 && static_cast<s32>(static_cast<P<void>>(nm::view::ALDelayView(sec).lp()).a) == 0) {
                    acmd = (u32)nm_arg<s32>(native::hfs_n_fx_save_buffer((s32)fx, out_pos, bb, (s32)acmd));
                }
            }

            s16 fb = nm::view::ALDelayView(sec).ffcoef();
            if (fb != 0) {
                s32 ba = (s32)(s16)buf_a;
                u32 w1 = ((u32)buf_b << 16) | ((u32)ba & 0xFFFFu);
                htm_emit_gfx(acmd, ((u32)(u16)fb) | 0x0C000000u, w1);
                acmd = (u32)nm_arg<s32>(native::hfs_n_fx_save_buffer((s32)fx, in_pos, ba, (s32)acmd));
            }

            s32 lp = static_cast<s32>(static_cast<P<void>>(nm::view::ALDelayView(sec).lp()).a);
            if (lp != 0) {
                acmd = (u32)nm_arg<s32>(native::eng_n_fx_filter_buffer(lp, (s32)(s16)buf_b, (s32)acmd));
            }

            if (static_cast<s32>(static_cast<P<void>>(nm::view::ALDelayView(sec).rs()).a) == 0) {
                s32 bb2 = (s32)(s16)buf_b;
                acmd = (u32)nm_arg<s32>(native::hfs_n_fx_save_buffer((s32)fx, out_pos, bb2, (s32)acmd));
            }

            s16 gain = nm::view::ALDelayView(sec).gain();
            if (gain != 0) {
                htm_emit_gfx(acmd, ((u32)(u16)gain) | 0x0C000000u, ((u32)buf_b << 16) | 0x930u);
            }

            prev_out_pos = nm::view::ALFxView(fx).input() + nm::view::ALDelayView(sec).output() * 2;
            sec_idx++;
        } while ((s32)(s16)sec_idx < (s32)nm::view::ALFxView(fx).section_count());
    }

    s32 cur_in2 = nm::view::ALFxView(fx).input();
    s32 len2 = nm::view::ALFxView(fx).length() * 2;
    u32 base = nm::view::ALFxView(fx).base();
    s32 next_in = cur_in2 + 0x170;
    nm::view::ALFxView(fx).input() = next_in;
    if ((u32)(base + (u32)len2) < (u32)next_in) {
        nm::view::ALFxView(fx).input() = next_in - len2;
    }

    nm::view::AcmdView(acmd).w0() = 0x0A000930;
    nm::view::AcmdView(acmd).w1() = 0x07C00170;
    return static_cast<s32>((acmd + 8u));
}

// func_80126400 (move_slots_page_enter)
// Entering the move slots page: finds the subcategory's slots, sets up the scroll list
// and creates the title, counter and helper widgets.
void htm_move_slots_page_enter(s32 editor) {
    u32 rec = nm::addr::move_subcategories;
    if ((s32)nm::move_subcategories() != nm::move_category() ||
        (s32)nm::move_subcategory_0_sub() != nm::move_subcategory()) {
        do {
            do {
                rec += 0x23u;
            } while ((s32)*P<u8>(rec) != nm::move_category());
        } while ((s32)nm::view::MoveSubcatRecView(rec).b1() != nm::move_subcategory());
    }

    *P<s8>(nm::addr::move_slots_page_reset_flag) = 0;
    // List set-up.
    native::brc_flip_widget_pool();

    const u32 cfg_buf[13] = {
        (u32)(s32)nm::view::MoveSubcatRecView(rec).b22(),
        4u,
        0x5Au,
        0x52u,
        0x8Cu,
        0x18u,
        (u32)nm::move_slots_list_cursor(),
        0xA8u,
        0u,
        8u,
        0u,
        (u32)editor,
        nm::addr::fn_row_builder_move_slots,
    };
    native::gla_set_up_scroll_list_host(cfg_buf);

    // Widgets.
    if (native::gwm_menu_widget_command(1, 0, 0x16, 0, 0, 0) == 0) {
        native::gla_make_picture_widget(1, 0, 0x5A, 0xAE, 0x90, 0xC, 0x49B6, 0x49B5, -1, -1, 0);
        native::gla_make_picture_widget(1, 1, 0x5A, 0xBD, 0x90, 0x12, 0x49B8, 0x49B7, -1, 0, 0);
        native::gla_make_picture_widget(1, 2, 0x5A, 0xCF, 0x90, 0x12, 0x49BA, 0x49B9, -1, 0, 0);
        if (nm::move_pages_went_back() != 0) {
            native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 3);
            native::gwm_menu_widget_command(1, 0, 0xA, -0x2710, 0, 3);
        } else {
            native::gwm_menu_widget_command(1, 0, 0, 0x8005, -0xC8, 3);
        }
    }

    native::gla_make_text_and_picture_widget(1, 0xD, 0x5A, 0x3C, 9, 0xA, (s32)(rec + 2u), 5, 0, 0, 0x90, 0x10, 0x4A16, 0x4A15, -1, -1);
    native::gwm_menu_widget_command(1, 0xD, 0xA, -0x2710, 0, 0);
    native::gwm_menu_widget_command(1, 0xD, 0x10, 0xA, 0, 0);
    native::gla_make_picture_widget(1, 8, 0, 0, 0x18, 0x10, 0x4A0A, 0x4A09, -1, -1, 0);
    native::gwm_widget_set_scale(0, 0x31, 1.0f, 1.0f, 0);
    native::gwm_menu_widget_command(0, 0x31, 2, 0xE6, 0xDA, 0);
    native::gwm_make_text_widget(1, 0xB, 0x102, 0xDA, 8, 0x10, (s32)nm::addr::move_slots_hint_label, 5, -1, -1);

    s32 left = 0x14;
    for (s32 i = 0; i < 0x14; i++) {
        s32 v = (s32)*P<s8>((u32)editor + (u32)i + 0x40Eu);
        left -= (s32)((u32)(~v) >> 31);
    }
    u8 text_buf[32]{};
    native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)nm::addr::fmt_remaining_count, left, 0);
    native::gwm_make_text_widget_host(1, 0xC, 0x120, 0xDA, 8, 0x10, text_buf, 5, -1, -1);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0, 0);
    *P<s32>(nm::view::EditorStateView(editor).next_screen_words()) = -0x10;
    nm::page_input_delay() = 0xA;
}

// func_8010FD74 (wrestler_state_165_turn_into_run)
// State 165 (turn into a run): phase 0 works out the run direction along the nearest
// ropes and the turn needed; then the wrestler turns and moves each frame until the
// timer ends and he enters the running state.
void htm_wrestler_state_165_turn_into_run(P<void> step) {
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).flags_80() = (u16)(nm::view::WrestlerView(his).flags_80() | 0x20u);

    his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
    // Phase 0: direction and step.
    } else {
        nm::view::WrestlerView(his).run_flags() = 3u;
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 facing = nm::view::WrestlerView(his).facing();
        s32 side = native::gam_ray_to_ropes((s32)(his + 0x120u), facing, 0);
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his).corner() = (s16)side;

        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 corner = (s32)nm::view::WrestlerView(his).corner();
        s32 diff = native::math_angle_difference(nm::view::WrestlerView(tgt).facing(), *P<s32>(nm::addr::side_angles + (u32)(corner * 4)));
        if (diff < 0x2AA) {
            his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(his).corner() = (s16)(((u32)static_cast<u16>(nm::view::WrestlerView(his).corner()) - 1u) & 3u);
        }

        f32 step_len = native::caa_walk_step_length(P<void>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 8);
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 angle = *P<s32>(nm::addr::side_angles + (u32)((s32)nm::view::WrestlerView(his).corner() * 4));
        native::math_vector_from_angle(angle, step_len, (s32)(his + 0x288u));

        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 side_ang = *P<s32>(nm::addr::side_angles + (u32)((s32)nm::view::WrestlerView(his).corner() * 4));
        s32 ang_diff = native::math_angle_difference(side_ang, nm::view::WrestlerView(his).facing());
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his).slide_turn() = ang_diff / 6;
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his).flight_frames() = 6u;
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his).phase() = nm::view::WrestlerView(his).phase() + 1;
    }

    his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).run_flags() = (u16)(nm::view::WrestlerView(his).run_flags() | 0x2000u);
    his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    // Turn, move and collide.
    s32 new_facing = native::math_add_angles(nm::view::WrestlerView(his).facing(), nm::view::WrestlerView(his).slide_turn());
    his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).facing() = new_facing;
    his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    native::qcs_move_wrestler_by((s32)his, (s32)(his + 0x288u));
    his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    native::eng_push_out_of_walls((s32)his, 0x3F800000, 0, 2);

    his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 fl = (s32)static_cast<u16>(nm::view::WrestlerView(his).flight_frames()) - 1;
    nm::view::WrestlerView(his).flight_frames() = (u16)fl;
    s32 fl_shifted = fl << 16;
    if (fl_shifted <= 0) {
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 end_ang = *P<s32>(nm::addr::side_angles + (u32)((s32)nm::view::WrestlerView(his).corner() * 4));
        nm::view::WrestlerView(his).facing() = end_ang;
        native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 3);
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his).phase() = 2;
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his).tie_up_bits() = (u8)(nm::view::WrestlerView(his).tie_up_bits() & 0xFDu);
        his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his).unknown_bc() = 3;
    }
}

// Host mirror of caa_weapon_list_entry when the caller only needs the visible list index.
static s32 htm_weapon_list_index(s32 weapon, s32 count, P<s16> unlocked) {
    s32 skipped = 0;
    for (s32 i = 0; i < 0x15; ++i) {
        u8 wid = *P<u8>(nm::addr::weapon_list_ids + (u32)i);
        for (s32 j = 0; j < count; ++j) {
            if ((s32)*P<s16>(unlocked.a + (u32)(j * 2)) == (s32)wid) {
                skipped += 1;
                break;
            }
        }
        if (weapon == (s32)wid) {
            return i - skipped;
        }
    }
    nm::weapon_preview_delay() = 1;
    return 0;
}

// func_80114A8C (weapon_page_enter)
// Entering the weapon page: lists the unlocked weapons, finds the current one, sets up
// the scroll list and remembers the weapon to restore on cancel.
void htm_weapon_page_enter(P<void> editor) {
    u8 ids_buf[21]{};
    for (s32 k = 0; k < 20; k++) {
        ids_buf[k] = *P<u8>(nm::addr::weapon_page_counted_ids + (u32)k);
    }

    native::hfs_glide_page_box_to(0, 0x32, 0x140, 0x89);
    s32 item_count = 0x15;
    // Unlocked weapons and the current choice.
    s32 unlocked = native::maf_list_unlocked_items(5, 0, (s32)(editor.a + 0x4E0u));
    nm::view::EditorStateView(editor).unlocked_count() = unlocked;

    for (s32 idx = 0; idx < 0x15; idx++) {
        if (unlocked > 0) {
            u32 wanted_id = (u32)ids_buf[idx];
            s32 ucnt = nm::view::EditorStateView(editor).unlocked_count();
            for (s32 i = 0; i < ucnt; i++) {
                if ((s32)*P<s16>(editor.a + 0x4E0u + (u32)(i * 2)) == (s32)wanted_id) {
                    item_count--;
                    break;
                }
            }
        }
    }

    s16 wep = nm::view::EditorStateView(editor).weapon_entry();
    s32 ucnt2 = nm::view::EditorStateView(editor).unlocked_count();
    s32 start_idx = htm_weapon_list_index((s32)wep, ucnt2, P<s16>(editor.a + 0x4E0u));
    const u32 cfg_buf[13] = {
        (u32)item_count,
        5u,
        0x64u,
        0x5Au,
        0x12Cu,
        0x14u,
        (u32)start_idx,
        0xA4u,
        0u,
        8u,
        0u,
        editor.a,
        nm::addr::fn_row_builder_weapon,
    };
    nm::weapon_page_start_weapon() = (s32)nm::view::EditorStateView(editor).weapon_entry();
    // List and widgets.
    native::gla_set_up_scroll_list_host(cfg_buf);

    native::gwm_menu_widget_command(1, 0xC, 0x10, 2, 0, 1);
    native::gwm_widget_glide_to(1, 0xC, 5, 60.0f, 70.0f, 0);
    native::gwm_widget_glide_to(1, 0xC, 5, 144.0f, 70.0f, 2);
    native::gwm_widget_glide_to(0, 0xA, 5, 60.0f, 70.0f, 0);

    u32 preview = nm::view::EditorStateView(editor).actors();
    nm::view::SceneActorView(preview).x() = 111.0f;
    preview = nm::view::EditorStateView(editor).actors();
    nm::view::SceneActorView(preview).y() = 83.0f;
    preview = nm::view::EditorStateView(editor).actors();
    nm::view::SceneActorView(preview).z() = -775.0f;
    preview = nm::view::EditorStateView(editor).actors();
    nm::view::SceneActorView(preview).facing() = 0x960;

    nm::view::EditorStateView(editor).actor_draw_flags() = 4;
    *P<s32>(nm::view::EditorStateView(editor).next_screen_words()) = -0x19;

    preview = nm::view::EditorStateView(editor).actors();
    nm::weapon_page_saved_weapon() = nm::view::SceneActorView(preview).weapon();
    *P<s8>(nm::addr::weapon_saved_looks_3a) = nm::view::SceneActorView(preview).wanted_looks_3a();
    *P<s8>(nm::addr::weapon_saved_looks_3b) = nm::view::SceneActorView(preview).wanted_looks_3b();

    preview = nm::view::EditorStateView(editor).actors();
    nm::view::SceneActorView(preview).weapon() = (s8)static_cast<u16>(nm::view::EditorStateView(editor).weapon_entry());
    nm::page_input_delay() = 0xA;
    nm::editor_preview_flags() = 2;
}

// func_8013DEE4 (make_field_text)
// Opens a text / number field for editing: decides the keyboard type from the field's
// flags (text, date, measure), loads the current value into the keyboard buffer and
// positions the cursor. Returns -1, or 0 if the field does not exist.
s32 htm_make_field_text(s32 label) {
    s32 val_ptr = native::agm_field_value_pointer(label);
    if (val_ptr == 0) {
        return 0;
    }

    nm::field_label() = label;
    s32 extra = native::sh_field_extra(label);
    u32 rows = static_cast<u32>(nm::keyboard_page_rows());
    u32 row6 = rows + 6u * 0x88u;
    u32 row7 = rows + 7u * 0x88u;
    nm::view::MenuRowView(row7).y() = (f32)*P<s16>(static_cast<u32>(static_cast<P<void>>(nm::view::MenuRowView(row7).def()).a) + 2u);

    // Keyboard kind from the field flags.
    if ((extra & 0x80) != 0) {
        nm::view::MenuRowView(row6).flags() = (u16)(nm::view::MenuRowView(row6).flags() | 1u);
    } else {
        u16 fl = (u16)(nm::view::MenuRowView(row6).flags() & 0xFFF0u);
        nm::view::MenuRowView(row6).flags() = fl;
        if ((extra & 0x40) != 0) {
            s32 title = nm::title_on_the_line();
            u32 def6 = static_cast<u32>(P<void>(nm::view::MenuRowView(row6).def()).a);
            nm::view::MenuRowView(row6).style() = P<void>((s32)nm::addr::menu_row_style_61);            nm::view::MenuRowView(row6).label() = (s16)(title + 0x78C0);
            u32 def7 = static_cast<u32>(static_cast<P<void>>(nm::view::MenuRowView(row7).def()).a);
            nm::view::MenuRowView(row6).y() = (f32)((s32)nm::view::MenuRowDefView(def6).y() - 8);
            nm::view::MenuRowView(row7).y() = (f32)((s32)nm::view::MenuRowDefView(def7).y() + 8);
        } else if ((extra & 0x20) != 0) {
            nm::view::MenuRowView(row6).flags() = (u16)(fl | 1u);
        } else {
            u32 def6 = static_cast<u32>(P<void>(nm::view::MenuRowView(row6).def()).a);
            nm::view::MenuRowView(row6).label() = (s16)((label & 0x7F) | 0x7D80);
            nm::view::MenuRowView(row6).style() = P<void>((s32)nm::addr::editor_top_menu_pages);            nm::view::MenuRowView(row6).y() = (f32)nm::view::MenuRowDefView(def6).y();
        }
    }

    u32 kb_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::keyboard_screen_record).rows()).a);
    u32 kb_row7 = kb_rows + 7u * 0x88u;
    nm::view::MenuRowView(kb_row7).label() = (s16)((label & 0x7F) | 0x7D00);
    if (label == 0x5116) {
        nm::view::MenuRowView(kb_row7).kind_data() = (s16)nm::title_reign_entry();
    } else if (label == 0x5114) {
        nm::view::MenuRowView(kb_row7).kind_data() = (s16)((s32)nm::card_current_match() | 0x8000);
    } else if (label == 0x5119) {
        nm::view::MenuRowView(kb_row7).kind_data() = (s16)nm::seeding_choice();
    }

    nm::keyboard_mode() = 0;
    u32 kb_rows2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::keyboard_screen_record).rows()).a);
    u32 kb_row8 = kb_rows2 + 8u * 0x88u;
    // Dates and measures get their own cursors.
    if ((extra & 1) != 0) {
        s32 date = nm::measure_value();
        nm::view::MenuScreenView(nm::addr::keyboard_screen_record).moving() = 1u;
        native::pmc_format_date(val_ptr, date, 1);
        s32 mv = nm::measure_value();
        s32 mv_hi = (mv < 0) ? (mv + 0x1FF) : mv;
        nm::measure_whole_cursor() = ((mv_hi >> 9) % 100) + 0x79E;
        s32 mv_mid = (mv < 0) ? (mv + 0x1F) : mv;
        s32 mid_q = mv_mid >> 5;
        nm::keyboard_value() = mv - (mid_q << 5);
        nm::measure_tenths_cursor() = mid_q - ((mv_hi >> 9) * 0x10);
        nm::view::MenuRowView(kb_row8).label() = 0x7C40;
        nm::keyboard_mode() = 0;
        nm::page_word_a() = 0;
        native::ama_layout_keyboard_rows();
    } else {
        s16 lbl8;
        if ((extra & 2) != 0) {
            s32 val = nm::measure_value();
            nm::view::MenuScreenView(nm::addr::keyboard_screen_record).moving() = 2u;
            native::awa_format_eighths_number(val_ptr, val, 1);
            s32 mv = nm::measure_value();
            s32 mv_adj = (mv < 0) ? (mv + 7) : mv;
            s32 whole = mv_adj >> 3;
            nm::measure_whole_cursor() = whole;
            nm::measure_tenths_cursor() = (mv - whole * 8) * 0xA;
            nm::view::MenuRowView(kb_row8).kind_data() = 0;
            lbl8 = 0x7C48;
        } else {
            nm::view::MenuScreenView(nm::addr::keyboard_screen_record).moving() = 0u;
            lbl8 = 0x7C00;
        }
        nm::view::MenuRowView(kb_row8).label() = lbl8;
    }

    u32 kb_rows3 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::keyboard_screen_record).rows()).a);
    nm::page_word_a() = 0xF;
    nm::page_word_b() = 5;
    for (s32 i = 0; i < 4; i++) {
        u32 fl_addr = kb_rows3 + (u32)i * 0x88u + 0x4Au;
        *P<u16>(fl_addr) = (u16)(*P<u16>(fl_addr) | 1u);
    }

    // Copy the current value in.
    native::mem_zero_bytes((s32)nm::addr::profile_field_text_buffer, 0x22);
    native::str_copy((s32)nm::addr::profile_field_text_buffer, val_ptr);
    native::mem_zero_bytes((s32)nm::addr::keyboard_buffer, 0x22);
    native::str_copy((s32)nm::addr::keyboard_buffer, val_ptr);

    u32 kb_rows4 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::keyboard_screen_record).rows()).a);
    nm::keyboard_button_row() = 4;
    u32 kb_row4 = kb_rows4 + 4u * 0x88u;
    if (label == 0x5114) {
        nm::view::MenuRowView(kb_row4).label() = 0x680;
        nm::view::MenuRowView(kb_row4).flags() = (u16)(nm::view::MenuRowView(kb_row4).flags() & 0xFFFBu);
    } else {
        nm::view::MenuRowView(kb_row4).label() = 0x67F;
        if (nm::view::MenuScreenView(nm::addr::keyboard_screen_record).moving() == 0 && nm::keyboard_buffer() == 0) {
            nm::view::MenuRowView(kb_row4).flags() = (u16)(nm::view::MenuRowView(kb_row4).flags() | 4u);
            if (label == 0x5116) {
                nm::page_word_b() = 0;
                nm::page_word_a() = 0;
                nm::keyboard_button_row() = 8;
            } else {
                nm::keyboard_button_row() = 5;
                nm::page_word_b() = 5;
            }
        } else {
            nm::view::MenuRowView(kb_row4).flags() = (u16)(nm::view::MenuRowView(kb_row4).flags() & 0xFFFBu);
        }
    }

    u32 kb_rows5 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::keyboard_screen_record).rows()).a);
    u32 kb_row5 = kb_rows5 + 5u * 0x88u;
    if (label == 0x5116) {
        nm::view::MenuRowView(kb_row5).flags() = (u16)(nm::view::MenuRowView(kb_row5).flags() | 1u);
    } else {
        nm::view::MenuRowView(kb_row5).flags() = (u16)(nm::view::MenuRowView(kb_row5).flags() & 0xFFF0u);
    }
    if (label == 0x5117) {
        nm::edited_reign_record() = 0;
    }

    native::hfs_keyboard_key_place((s32)(static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::keyboard_screen_record).rows()).a) + 0x440u));
    return -1;
}

// func_801463FC (scroll_list_page_down)
// Scrolls the generic scroll list down by one page (or moves the cursor to the bottom when
// it cannot scroll), refreshing each visible row's widget.
void htm_scroll_list_page_down(void) {
    native::misc_wait_for_graphics_thread();

    s32 rows = nm::scroll_list_rows();
    s32 moved = 0;
    if (rows > 0) {
        s32 last_idx = nm::scroll_list_items() - 1;
        for (;;) {
            s32 bot = nm::scroll_list_bottom();
            if (bot == last_idx) {
                break;
            }
            s32 cur = nm::scroll_list_cursor();
            s32 top = nm::scroll_list_top();
            moved++;
            nm::scroll_list_bottom() = bot + 1;
            nm::scroll_list_cursor() = cur + 1;
            nm::scroll_list_top() = top + 1;
            if (moved >= rows) {
                break;
            }
        }
    }

    // Scrolled: refresh every visible row and the selection.
    if (moved != 0) {
        s32 row = 0;
        s32 rows2 = nm::scroll_list_rows();
        f32 cur_x = (f32)nm::scroll_list_x();
        f32 cur_y = (f32)nm::scroll_list_y();
        if (rows2 > 0) {
            do {
                u32 cb = nm::ref<u32>(nm::addr::scroll_list_row_builder);
                s32 user = nm::scroll_list_row_builder_arg();
                s32 top = nm::scroll_list_top();
                u8 lock = (u8)native::dispatch_scroll_list_row_builder(cb, row, top + row, user);
                *P<u8>(nm::addr::scroll_list_row_locks + (u32)row) = lock;

                native::gwm_menu_widget_command(2, row, 4, (s32)cur_x, (s32)cur_y, 1);
                native::gwm_menu_widget_command(2, row, 0x23, 0, (s32)lock, 1);
                native::gwm_menu_widget_command(2, row, 0, 0x8005, 0, 1);
                cur_y += (f32)*P<s32>(nm::addr::scroll_list_row_step);
                row++;
            } while (row < nm::scroll_list_rows());
        }

        while (row < 6) {
            native::gwm_menu_widget_command(2, row, 0, 0x80, 0, 1);
            row++;
        }

        s32 vis_row = nm::scroll_list_cursor() - nm::scroll_list_top();
        u8 vis_lock = *P<u8>(nm::addr::scroll_list_row_locks + (u32)vis_row);
        native::gwm_menu_widget_command(2, vis_row, 0x23, 1, (s32)vis_lock, 1);
        nm::scroll_list_ring_offset() = 0;
    } else {
        s32 too_few = (nm::scroll_list_items() < 2) ? 1 : 0;
        if (too_few == 0) {
            s32 vis_idx = nm::scroll_list_cursor() - nm::scroll_list_top();
            s32 ring = nm::scroll_list_ring_offset();
            s32 split = nm::scroll_list_rows() - ring;
            s32 wid = (vis_idx < split + 1) ? (vis_idx + ring) : ((vis_idx - 1) - split);
            u8 lock = *P<u8>(nm::addr::scroll_list_row_locks + (u32)wid);
            native::gwm_menu_widget_command(2, wid, 0x23, 0, (s32)lock, 1);
            s32 new_cur = nm::scroll_list_items() - 2;
            nm::scroll_list_cursor() = new_cur;
            native::cfg_scroll_list_cursor_down();
        }
    }
}

// func_801260A4 (try_double_team_catch_runner)
// Checks whether two wrestlers are both set to catch the same running target; if so starts
// the double-team catch animations on both and returns 1.
s32 htm_try_double_team_catch_runner(P<void> step) {
    const s32 count = nm_slot_count();
    s32 partner_idx = 0;
    u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);

    if ((nm::view::WrestlerView(target).flags_80() & 0x20u) == 0 || (nm::view::WrestlerView(target).held_flags() & 1u) != 0) {
        return 0;
    }

    nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 self_idx = -1;
    s32 found_cnt = 0;
    s32 j = 0;
    // Find partners waiting to catch the same man.
    do {
        auto cand = wrestlers[j];
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 tgt_slot = (s32)nm::view::WrestlerView(tgt).slot();
        if (j != tgt_slot && cand.target_slot() == tgt_slot) {
            u16 area_overlap = (u16)(cand.area_bits() & nm::view::WrestlerView(tgt).area_bits());
            if ((area_overlap & 0x3C5u) != 0 && cand.state() == 0x50) {
                if (cand.phase() == 2) {
                    s32 ang_d = native::math_angle_difference(nm::view::WrestlerView(tgt).facing(), cand.facing());
                    s32 mag = native::math_iabs(ang_d);
                    if (mag >= 0x601) {
                        f32 dist = native::math_distance_xz((s32)(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0xFCu), (s32)cand.field_ptr<f32>(nm::field::Wrestler::x).a);
                        if ((f64)dist < nm::f64_180_17()) {
                            s32 his_slot = (s32)nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).slot();
                            found_cnt++;
                            if (j == his_slot) {
                                self_idx = j;
                            } else {
                                partner_idx = j;
                            }
                        }
                    }
                }
            }
        }
        j++;
    } while (j < count);

    if (self_idx == -1 || found_cnt < 2) {
        return 0;
    }

    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 other = wrestlers[partner_idx].addr();
    u32 w1, w2;
    // Order the pair and start both animations.
    if (nm::view::WrestlerView(his).flight_frames() < nm::view::WrestlerView(other).flight_frames()) {
        w1 = other;
        w2 = his;
    } else {
        w1 = his;
        w2 = other;
    }

    nm::view::WrestlerView(w1).grab_flags() = nm::view::WrestlerView(w1).grab_flags() | 0x1008;
    nm::view::WrestlerView(w2).grab_flags() = nm::view::WrestlerView(w2).grab_flags() | 0x1008;
    s32 ang_d = native::math_angle_difference(nm::view::WrestlerView(w1).facing(), nm::view::WrestlerView(w2).facing());
    if (ang_d < 0) {
        nm::view::WrestlerView(w1).grab_flags() = nm::view::WrestlerView(w1).grab_flags() | 0x8000;
        nm::view::WrestlerView(w2).grab_flags() = nm::view::WrestlerView(w2).grab_flags() | 0x10000;
    } else {
        nm::view::WrestlerView(w1).grab_flags() = nm::view::WrestlerView(w1).grab_flags() | 0x10000;
        nm::view::WrestlerView(w2).grab_flags() = nm::view::WrestlerView(w2).grab_flags() | 0x8000;
    }

    s32 slot1 = (s32)nm::view::WrestlerView(w1).slot();
    s32 slot2 = (s32)nm::view::WrestlerView(w2).slot();
    nm::view::WrestlerView(w1).partner_slot() = slot2;
    native::gameplay_wrestler_set_move((s32)w1, slot1, 0x60);
    s32 anim1 = native::movex_anim((s32)w1, static_cast<s32>((nm::view::WrestlerView(w1).grab_flags() & 0x8000) != 0 ? 1 : 0));
    native::ama_start_animation((s32)w1, anim1, 3);

    s32 slot1_b = (s32)nm::view::WrestlerView(w1).slot();
    nm::view::WrestlerView(w1).phase() = 4;
    nm::view::WrestlerView(w2).partner_slot() = slot1_b;
    native::gameplay_wrestler_set_move((s32)w2, (s32)nm::view::WrestlerView(w1).slot(), 0x60);
    s32 anim2 = native::movex_anim((s32)w2, static_cast<s32>((nm::view::WrestlerView(w2).grab_flags() & 0x8000) != 0 ? 1 : 0));
    native::ama_start_animation((s32)w2, anim2, 3);
    nm::view::WrestlerView(w2).phase() = 4;
    return 1;
}

// func_8002C940 (n_al_adpcm_pull)
// N-audio ADPCM decoder pull: decodes the samples needed for this frame, handling loop
// points (restarting from the loop state) and the end of the sample (zero fill).
s32 htm_n_al_adpcm_pull_host(P<void> voice, s16& out_offset, s32 count, P<void> commands) {
    s32 rem = count;
    u32 acmd = commands.a;
    s32 decoded = 0;

    if (rem == 0) {
        return (s32)acmd;
    }

    nm::view::AcmdView(acmd).w0() = (nm::view::NPVoiceView(voice.a).book_size() & 0xFFFFFF) | 0x0B000000;
    u32 table = static_cast<u32>(P<void>(nm::view::NPVoiceView(voice).table()).a);
    nm::view::AcmdView(acmd).w1() = (nm::view::ALWaveTableView(table).adpcm_book() + 8) & 0x1FFFFFFF;
    acmd += 8u;

    u32 sample = static_cast<u32>(nm::view::NPVoiceView(voice).sample());
    u32 loop_end = nm::view::NPVoiceView(voice.a).loop_end();
    s32 do_loop = 0;
    if (loop_end < (u32)((u32)rem + sample)) {
        do_loop = (nm::view::NPVoiceView(voice.a).loop_count() != 0) ? 1 : 0;
    }

    s32 chunk = (do_loop != 0) ? (s32)(loop_end - sample) : rem;
    s32 last_s = nm::view::NPVoiceView(voice.a).last_sample();
    s32 avail = (last_s != 0) ? (0x10 - last_s) : 0;
    s32 need = chunk - avail;
    if (need < 0) {
        need = 0;
    }
    s32 frames = (need + 0xF) >> 4;
    s32 bytes = frames * 9;

    // Looping sample.
    if (do_loop != 0) {
        acmd = (u32)native::ssd_n_decode_chunk((s32)acmd, (s32)voice.a, need, bytes, (s32)out_offset, 0, nm::view::NPVoiceView(voice.a).first());
        s32 ls = nm::view::NPVoiceView(voice.a).last_sample();
        u16 cur_out = static_cast<u16>(out_offset);
        out_offset = (s16)(cur_out + (ls != 0 ? (ls * 2) : 0x20));

        u32 lstart = nm::view::NPVoiceView(voice.a).loop_start();
        nm::view::NPVoiceView(voice.a).last_sample() = (s32)(lstart & 0xFu);
        s32 wbase = *P<s32>(*P<u32>(voice.a + nm::field::NPVoice::table) + 0u);
        nm::view::NPVoiceView(voice).sample() = lstart;
        nm::view::NPVoiceView(voice.a).mem_in() = wbase + (s32)(((lstart >> 4) + 1u) * 9u);

        s32 dst_buf = (s32)out_offset;
        while (chunk < rem) {
            s32 tmp_buf = ((dst_buf + ((frames + 1) << 5)) + 0x10) & ~0x1F;
            dst_buf += chunk * 2;
            s32 lcnt = nm::view::NPVoiceView(voice.a).loop_count();
            rem -= chunk;
            if (lcnt != -1 && lcnt != 0) {
                nm::view::NPVoiceView(voice.a).loop_count() = lcnt - 1;
            }
            u32 loop_len = nm::view::NPVoiceView(voice.a).loop_end() - nm::view::NPVoiceView(voice.a).loop_start();
            chunk = ((u32)rem >= loop_len) ? (s32)loop_len : rem;
            s32 need2 = chunk + (nm::view::NPVoiceView(voice.a).last_sample() - 0x10);
            if (need2 < 0) {
                need2 = 0;
            }
            frames = (need2 + 0xF) >> 4;
            acmd = (u32)native::ssd_n_decode_chunk((s32)acmd, (s32)voice.a, need2, frames * 9, (s32)(s16)tmp_buf, 0, nm::view::NPVoiceView(voice.a).first() | 2);
            s32 ls3 = nm::view::NPVoiceView(voice.a).last_sample();
            nm::view::AcmdView(acmd).w0() = ((tmp_buf + ls3 * 2) & 0xFFFFFF) | 0x0A000000;
            nm::view::AcmdView(acmd).w1() = (dst_buf << 16) | ((chunk * 2) & 0xFFFF);
            acmd += 8u;
        }
        s32 ls4 = nm::view::NPVoiceView(voice.a).last_sample();
        nm::view::NPVoiceView(voice).sample() = static_cast<u32>(nm::view::NPVoiceView(voice).sample()) + (u32)rem;
        nm::view::NPVoiceView(voice.a).last_sample() = (rem + ls4) & 0xF;
        nm::view::NPVoiceView(voice.a).mem_in() = nm::view::NPVoiceView(voice.a).mem_in() + frames * 9;
        return (s32)acmd;
    }

    // Non-looping: decode what remains, then silence.
    u32 tbl = static_cast<u32>(P<void>(nm::view::NPVoiceView(voice).table()).a);
    s32 over = (nm::view::NPVoiceView(voice.a).mem_in() + bytes) - (nm::view::Span2iView(tbl).start() + nm::view::Span2iView(tbl).end());
    s32 over_pos = (over > 0) ? over : 0;
    s32 frame_samples = frames * 0x10;
    s32 zero_samples = (over_pos / 9) * 0x10;
    if (frame_samples + avail < zero_samples) {
        zero_samples = frame_samples + avail;
    }

    if ((zero_samples - (zero_samples & 0xF)) < rem) {
        acmd = (u32)native::ssd_n_decode_chunk((s32)acmd, (s32)voice.a, frame_samples - zero_samples, bytes - over_pos, (s32)out_offset, 0, nm::view::NPVoiceView(voice.a).first());
        s32 ls5 = nm::view::NPVoiceView(voice.a).last_sample();
        decoded = 1;
        u16 cur_out = static_cast<u16>(out_offset);
        out_offset = (s16)(cur_out + (ls5 != 0 ? (ls5 * 2) : 0x20));
        s32 ls6 = nm::view::NPVoiceView(voice.a).last_sample();
        nm::view::NPVoiceView(voice).sample() = static_cast<u32>(nm::view::NPVoiceView(voice).sample()) + (u32)rem;
        nm::view::NPVoiceView(voice.a).last_sample() = (rem + ls6) & 0xF;
        nm::view::NPVoiceView(voice.a).mem_in() = nm::view::NPVoiceView(voice.a).mem_in() + frames * 9;
    } else {
        nm::view::NPVoiceView(voice.a).last_sample() = 0;
        nm::view::NPVoiceView(voice.a).mem_in() = nm::view::NPVoiceView(voice.a).mem_in() + frames * 9;
    }

    if (zero_samples != 0) {
        nm::view::NPVoiceView(voice.a).last_sample() = 0;
        s32 z_off = (decoded != 0) ? (((avail + frame_samples) - zero_samples) * 2) : 0;
        s32 base_out = (s32)out_offset;
        nm::view::AcmdView(acmd).w0() = ((z_off + base_out) & 0xFFFFFF) | 0x02000000;
        nm::view::AcmdView(acmd).w1() = zero_samples * 2;
        acmd += 8u;
    }
    return (s32)acmd;
}

s32 htm_n_al_adpcm_pull(P<void> voice, P<s16> arg1, s32 arg2, P<void> arg3) {
    if (arg2 == 0) {
        return static_cast<s32>(arg3.a);
    }
    s16 out_offset = *arg1;
    s32 res = htm_n_al_adpcm_pull_host(voice, out_offset, arg2, arg3);
    *arg1 = out_offset;
    return res;
}

// func_80123318 (show_select_info)
// Shows the info box for the highlighted superstar on a select page (name, height,
// weight, optional costume number), animating the old box out and the new one in over
// a few frames.
void htm_show_select_info(P<void> editor, u32 extra) {
    const u8 show_extra = (u8)extra;

    // Nothing selected: close the box.
    if (editor.a == 0) {
        nm::select_info_superstar() = -1;
        nm::select_info_costume() = -1;
        if (native::gwm_menu_widget_command(0, 0x3B, 0x16, 0, 0, 0) != 0) {
            native::gwm_menu_widget_command(0, 0x3B, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(1, 0x2D, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(1, 0x2E, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(1, 2, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(1, 2, 0xA, 0x3E8, 0, 0);
            if (show_extra != 0) {
                native::gwm_menu_widget_command(1, 0x39, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(1, 0x3A, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(1, 0x2F, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(1, 0x30, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(1, 0x31, 0xF, 5, 0, 0);
            }
        }
        return;
    }

    s32 cur_ss = nm::select_info_superstar();
    // Selection changed: restart the refresh sequence.
    if (cur_ss == -1 && nm::select_info_costume() == -1) {
        u32 preview = nm::view::EditorStateView(editor).actors();
        nm::select_info_refresh_step() = 5;
        nm::select_info_superstar() = nm::view::EditorStateView(editor).superstar();
        nm::select_info_costume() = nm::view::EditorStateView(editor).costume();
        nm::view::SceneActorView(preview).show_request() = (s16)(nm::view::SceneActorView(preview).show_request() | 1u);
        nm::view::EditorStateView(editor).actor_draw_flags() = 4;
    } else {
        s32 ed_ss = nm::view::EditorStateView(editor).superstar();
        if (ed_ss != nm::select_info_superstar() || nm::view::EditorStateView(editor).costume() != nm::select_info_costume()) {
            nm::select_info_superstar() = ed_ss;
            nm::select_info_refresh_step() = 0xA;
            nm::select_info_costume() = nm::view::EditorStateView(editor).costume();
        }
    }

    s32 step = nm::select_info_refresh_step();
    if (step == 0) {
        return;
    }

    // Step 10: slide the old widgets out.
    if (step == 0xA) {
        if (native::gwm_menu_widget_command(0, 0x3B, 0x16, 0, 0, 0) != 0) {
            auto shrink_close = [&](s32 pool, s32 wid) {
                native::gwm_widget_scale_to(pool, wid, 4, 0.5f, 0.5f, 0);
                native::gwm_menu_widget_command(pool, wid, 0xF, 4, 0, 0);
            };
            shrink_close(0, 0x3B);
            shrink_close(1, 0x2D);
            shrink_close(1, 0x2E);
            shrink_close(1, 2);
            if (show_extra != 0 || native::gwm_menu_widget_command(1, 0x39, 0x16, 0, 0, 0) != 0) {
                shrink_close(1, 0x39);
                shrink_close(1, 0x3A);
                shrink_close(1, 0x2F);
                shrink_close(1, 0x30);
                shrink_close(1, 0x31);
            }
        }
        if (nm::page_input_delay() != 0) {
            nm::select_info_refresh_step() = 3;
        }
        step = nm::select_info_refresh_step();
    }

    // Step 2: create the new text widgets.
    if (step == 2) {
        u8 text_buf[32]{};
        native::gwm_make_text_widget(0, 0x3B, 0x52, 0xC8, 0x10, 0x10, (s32)(editor.a + 0x46Cu), 0x1025, -1, -1);
        s32 y_row = (show_extra == 0) ? 0xC8 : 0xC0;
        native::awa_format_height_text_host(static_cast<u32>((s32)static_cast<u8>(nm::view::EditorStateView(editor).select_flag())), text_buf, sizeof(text_buf), 0, 0);
        native::gwm_make_text_widget_host(1, 0x2D, 0x96, y_row, 0xC, 0xE, text_buf, 5, -1, -1);
        native::tfs_format_weight_text_host(static_cast<u32>((s32)static_cast<u16>(nm::view::EditorStateView(editor).select_weight())), text_buf, sizeof(text_buf), 0);
        native::gwm_make_text_widget_host(1, 0x2E, 0xC8, y_row, 0xC, 0xE, text_buf, 5, -1, 0x2D);
        native::gwm_menu_widget_command(1, 0x2D, 8, -0x373800, 0, 0);
        native::gwm_menu_widget_command(1, 0x2E, 8, -0x373800, 0, 0);

        native::gwm_widget_set_scale(0, 0x3B, 0.5f, 0.5f, 0);
        native::gwm_widget_set_scale(1, 0x2D, 0.5f, 0.5f, 0);
        native::gwm_widget_set_scale(1, 0x2E, 0.5f, 0.5f, 0);
        native::gwm_widget_set_scale(1, 0x31, 0.5f, 0.5f, 0);
        native::gwm_widget_set_scale(1, 2, 0.5f, 0.5f, 0);
        if (show_extra != 0) {
            native::gwm_widget_set_scale(1, 0x39, 0.5f, 0.5f, 0);
            native::gwm_widget_set_scale(1, 0x3A, 0.5f, 0.5f, 0);
            native::gwm_widget_set_scale(1, 0x2F, 0.5f, 0.5f, 0);
            native::gwm_widget_set_scale(1, 0x30, 0.5f, 0.5f, 0);
            native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)nm::addr::select_info_costume_fmt, nm::view::EditorStateView(editor).costume() + 1, 0);
            native::gwm_make_text_widget_host(1, 0x31, 0xD6, y_row | 0x10, 0xC, 0xE, text_buf, 5, -1, -1);
        }

        native::gwm_menu_widget_command(1, 0x3B, 0, 0x80, 0, 0);
        s32 colour;
        if ((nm::select_info_superstar() & 0x7FFF) >= 0xA01) {
            native::gwm_menu_widget_command(1, 2, 8, -0xDFA0, 0, 0);
            colour = -0x31F7EB;
        } else {
            native::gwm_menu_widget_command(1, 2, 8, -0x6E00E0, 0, 0);
            colour = -0xF731EB;
        }
        native::gwm_menu_widget_command(1, 0x3B, 8, colour, 0, 0);
    }

    // Step 1: animate them in.
    if (nm::select_info_refresh_step() == 1) {
        auto grow_show = [&](s32 pool, s32 wid) {
            native::gwm_widget_scale_to(pool, wid, 4, 1.0f, 1.0f, 0);
            native::gwm_menu_widget_command(pool, wid, 0x10, 4, 0, 0);
        };
        grow_show(0, 0x3B);
        grow_show(1, 0x2D);
        grow_show(1, 0x2E);
        grow_show(1, 2);
        native::gwm_menu_widget_command(1, 2, 0, 5, 0xC8, 0);
        if (show_extra != 0) {
            grow_show(1, 0x39);
            grow_show(1, 0x3A);
            grow_show(1, 0x2F);
            grow_show(1, 0x30);
            grow_show(1, 0x31);
        }
        native::gwm_widget_set_scale(1, 0x3B, 0.0f, 1.0f, 0);
        native::gwm_widget_scale_to(1, 0x3B, 0xA, 6.0f, 0.5f, 0);
        native::gwm_menu_widget_command(1, 0x3B, 0, 0x8005, 0x1F4, 0);
        native::gwm_menu_widget_command(1, 0x3B, 0xF, 0xF, 0, 0);
    }

    nm::select_info_refresh_step() = nm::select_info_refresh_step() - 1;
}

// func_80120550 (select_pick_for_clone)
// Handles input on the select page while picking a superstar to clone: A confirms in two
// stages (pick, then target box), B cancels a stage or leaves. Returns 1 to stay.
s32 htm_select_pick_for_clone(P<void> editor) {
    if (nm::select_confirmed() == 2) {
        nm::superstar_select_next_page() = (s32)(editor.a + 0xFCu);
        nm::superstar_select_back_page() = 0;
        nm::superstar_select_step() = 3;
        return 0;
    }

    u16 pressed = nm::view::EditorStateView(editor).pressed();
    // A: confirm.
    if ((pressed & 0x8000u) != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        s32 confirmed = nm::select_confirmed();
        if (confirmed != 0) {
            if (confirmed != 1) {
                return 1;
            }
            native::sls_select_cursor_glide(1);
            u8 half = nm::select_box_half();
            s32 box = nm::view::EditorPageView(nm::view::EditorStateView(editor.a).page()).cursor();
            native::gea_select_box_highlight(box, (s32)half, 0, -1);
            nm::page_input_delay() = 0xF;
            nm::select_confirmed() = 2;
            nm::page_input_delay() = 0xF;
            return 1;
        }

        native::sls_select_cursor_glide(0);
        u8 half = nm::select_box_half();
        s32 box = nm::view::EditorPageView(nm::view::EditorStateView(editor.a).page()).cursor();
        native::gea_select_box_highlight(box, (s32)half, 0, -1);
        nm::page_input_delay() = 0xF;

        for (s32 i = 0; i < 9; i++) {
            native::roster_edit_photo_tile(i, 0, nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 4);
        }
        native::otf_make_select_box_title(nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 4);

        s32 ss = nm::view::EditorStateView(editor).superstar();
        s32 cos = nm::view::EditorStateView(editor).costume();
        nm::select_box_half() = (u8)(nm::select_box_half() ^ 1u);
        native::mn_set_select_held_pick(ss, cos);

        s32 bcnt = native::roster_page_editor_build((s32)nm::addr::select_boxes, 1, 0);
        nm::select_box_count() = bcnt;
        native::sls_find_select_box_of_id(nm::view::EditorStateView(editor).superstar(), (s32)nm::addr::select_box, (s32)static_cast<u32>(nm::view::EditorStateView(editor).page()), bcnt, (s32)nm::addr::select_boxes);

        u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
        native::editor_box_ensure_seated(nm::select_box(), nm::select_held_id());
        s32 lim = (s32)native::editor_box_entry_count(nm::select_box());
        nm::editor_cursor_limit() = lim;
        if (nm::view::EditorPageView(page).cursor() >= lim) {
            nm::view::EditorPageView(page).cursor() = lim - 1;
        }

        for (s32 j = 0; j < 9; j++) {
            native::roster_edit_photo_tile(j, 0, nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 2);
        }
        native::otf_make_select_box_title(nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 2);

        s32 sbox = nm::select_box();
        s32 cur = nm::view::EditorPageView(nm::view::EditorStateView(editor.a).page()).cursor();
        s32 cos2 = nm::view::EditorStateView(editor).costume();
        nm::select_held_id() = nm::view::EditorStateView(editor).superstar();
        nm::select_held_costume() = cos2;
        nm::select_confirmed() = 1;
        nm::select_held_box_entry() = native::editor_box_page_id(sbox);
        native::roster_edit_photo_big(cur, nm::view::EditorStateView(editor).costume(), sbox, (s32)nm::addr::select_boxes, 1, 1);
        return 1;
    }

    // B: cancel or leave.
    if ((pressed & 0x4000u) != 0) {
        native::menu_play_sound_panned(0x403, 0x80);
        s32 confirmed = nm::select_confirmed();
        if (confirmed != 0) {
            if (confirmed != 1) {
                return 0;
            }
            for (s32 k = 0; k < 9; k++) {
                native::roster_edit_photo_tile(k, 0, nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 4);
            }
            native::otf_make_select_box_title(nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 4);
            nm::select_box_half() = (u8)(nm::select_box_half() ^ 1u);
            native::mn_set_select_held_pick(-1, -1);

            s32 bcnt = native::roster_page_editor_build((s32)nm::addr::select_boxes, 0, 0);
            nm::view::EditorStateView(editor).superstar() = nm::select_held_id();
            nm::select_box_count() = bcnt;
            nm::view::EditorStateView(editor).costume() = 0;
            native::agm_fill_select_record(P<void>((s32)editor.a), nm::view::EditorStateView(editor).superstar(), 0, 0);
            native::sls_find_select_box_of_id(nm::view::EditorStateView(editor).superstar(), (s32)nm::addr::select_box, (s32)static_cast<u32>(nm::view::EditorStateView(editor).page()), nm::select_box_count(), (s32)nm::addr::select_boxes);

            u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
            native::editor_box_ensure_seated(nm::select_box(), nm::select_held_id());
            s32 lim = (s32)native::editor_box_entry_count(nm::select_box());
            nm::editor_cursor_limit() = lim;
            if (nm::view::EditorPageView(page).cursor() >= lim) {
                nm::view::EditorPageView(page).cursor() = lim - 1;
            }
            nm::page_input_delay() = 0xA;
            nm::view::EditorStateView(editor).state_260() = 0xA;

            for (s32 k = 0; k < 9; k++) {
                native::roster_edit_photo_tile(k, 0, nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 2);
            }
            native::otf_make_select_box_title(nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 2);
            nm::select_confirmed() = 0;
            native::roster_edit_photo_big(-1, 0, 0, 0, 2, 0);
            return 0;
        }

        native::mn_store_roster_pages_and_save();
        u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
        nm::superstar_select_next_page() = 0;
        nm::superstar_select_step() = 3;
        nm::superstar_select_back_page() = nm::view::EditorPageView(page).back_page();
        return 0;
    }

    return 1;
}

// func_80129B10 (aim_move_carry)
// Chooses the direction an attacker carries his opponent for a move: toward the best
// corner (avoiding occupied ones) for corner moves, otherwise toward the nearest ropes.
s32 htm_aim_move_carry(P<void> attacker, P<void> man) {
    const s32 count = nm_slot_count();
    s32 best_corner = 0;
    u32 move_rec = static_cast<u32>(P<void>(nm::view::WrestlerView(attacker).move_record()).a);
    s32 flags = nm::view::MoveRecordView(move_rec).flags();

    // Corner moves.
    if ((flags & 0x1000) != 0) {
        if (nm::view::WrestlerView(attacker).anim_file() == 0x41CF) {
            nm::view::WrestlerView(attacker).break_flags() = (u16)(nm::view::WrestlerView(attacker).break_flags() | 0x40u);
            s16 c = (s16)((nm::view::WrestlerView(attacker).zone_index() - 1) & 3);
            nm::view::WrestlerView(attacker).corner() = c;
            nm::view::WrestlerView(man).corner() = c;
            s32 ang = native::math_angle_to((s32)(attacker.a + 0x120u), (s32)(nm::addr::corner_points + (u32)((s32)nm::view::WrestlerView(attacker).corner() * 0xC)));
            return ang;
        }

        nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 busy_mask = 0;
        s32 atk_slot = (s32)nm::view::WrestlerView(attacker).slot();
        s32 i = 0;
        // Mark corners occupied by other wrestlers.
        do {
            if (i != atk_slot && i != (s32)nm::view::WrestlerView(man).slot()) {
                auto w = wrestlers[i];
                if (w.superstar_s() != -1) {
                    s32 st = w.state();
                    if (st == 0x18) {
                        busy_mask |= 1 << (w.corner() & 31);
                    }
                    if ((w.area_bits() & 1u) != 0) {
                        if (st == 0xC && (w.run_flags() & 8u) != 0) {
                            busy_mask |= 1 << (w.corner() & 31);
                        }
                        if ((w.flags_80() & 0x20u) != 0) {
                            u16 rfl = w.run_flags();
                            if ((rfl & 0x20u) != 0 && (rfl & 8u) != 0) {
                                busy_mask |= 1 << (w.corner() & 31);
                            }
                        }
                    }
                }
            }
            i++;
        } while (i < count);

        s32 best_diff = 0x800;
        // Nearest free corner.
        for (s32 j = 0; j < 4; j++) {
            s32 a = *P<s32>(nm::addr::corner_angles + (u32)(j * 4));
            s32 diff = native::math_angle_difference(a, nm::view::WrestlerView(attacker).facing());
            s32 mag = native::math_iabs(diff);
            if (mag <= best_diff) {
                best_diff = mag;
                best_corner = j;
            }
        }

        if ((nm::view::MoveRecordView(nm::view::WrestlerView(attacker.a).move_record()).flags() & 0x20000) != 0) {
            best_corner = (best_corner + 2) & 3;
        }
        s32 mask8 = busy_mask & 0xFF;
        if (((mask8 >> (best_corner & 31)) & 1) != 0) {
            best_corner = (best_corner + 1) & 3;
            if (((mask8 >> (best_corner & 31)) & 1) != 0) {
                best_corner = (best_corner - 2) & 3;
                if (((mask8 >> (best_corner & 31)) & 1) != 0) {
                    best_corner = (best_corner - 1) & 3;
                }
            }
        }

        nm::view::WrestlerView(attacker).corner() = (s16)best_corner;
        nm::view::WrestlerView(man).corner() = (s16)best_corner;
        s32 ang = native::math_angle_to((s32)(attacker.a + 0x120u), (s32)(nm::addr::corner_points + (u32)(best_corner * 0xC)));
        if ((nm::view::MoveRecordView(nm::view::WrestlerView(attacker.a).move_record()).flags() & 0x20000) == 0) {
            return ang;
        }
        return native::math_add_angles(ang, 0x800);
    }

    // Rope moves.
    s32 side = native::gam_ray_to_ropes((s32)(attacker.a + 0xFCu), nm::view::WrestlerView(attacker).facing(), 0);
    if ((nm::view::MoveRecordView(nm::view::WrestlerView(attacker.a).move_record()).flags() & 0x20000) != 0) {
        nm::view::WrestlerView(attacker).corner() = (s16)((side + 2) & 3);
    } else {
        nm::view::WrestlerView(attacker).corner() = (s16)side;
    }
    return *P<s32>(nm::addr::side_angles + (u32)(side * 4));
}

// func_800DBE48 (draw_picture_waving)
// Draws a picture with a horizontal sine wave: the image is cut into 4-pixel-high strips,
// each shifted by the wave phase, and clipped to the given bounds.
void htm_draw_picture_waving(
    P<P<void>> list,
    s32 image,
    s32 arg2,
    s32 phase,
    s32 x,
    s32 y,
    s32 width,
    s32 height,
    s32 screen_width,
    s32 screen_height,
    s32 image_width,
    s32 arg11,
    s32 arg12,
    s32 frequency) {
    u32 g0 = *P<u32>(list.a);
    htm_emit_gfx(g0, 0xDE000000u, 0x000F3748u);
    *P<u32>(list.a) = g0;

    f32 scale_y = (height != 0) ? (f32)((f64)screen_height / (f64)height) : 0.0f;
    f32 scale_x = (width != 0) ? (f32)((f64)screen_width / (f64)width) : 0.0f;

    if (height > 0) {
        s32 max_y = height - 1;
        s32 max_x = width - 1;
        f32 fy = (f32)y;
        f32 fx = (f32)x;
        f32 fphase = (f32)phase;
        f32 ffreq = (f32)frequency;
        f32 famp0 = (f32)arg11;
        f32 fdamp = (f32)(arg12 - arg11);
        f32 fsh = (f32)screen_height;

        // One strip at a time.
        for (s32 row = 0; row < height; row += 4) {
            s32 ult = (row - 1 < 0) ? 0 : (row - 1);
            s32 lrt = row + 4;
            if (lrt > max_y) {
                lrt = max_y;
            }
            s32 t_end = row + 3;
            if (t_end > max_y) {
                t_end = max_y;
            }

            f32 y0 = fy + (f32)row * scale_y;
            f32 y1 = fy + (f32)(row + 4) * scale_y;
            f32 y_cap = (f32)(y + screen_height);
            if (!(y1 <= y_cap)) {
                y1 = y_cap;
            }

            s32 ang0 = (s32)(((fphase + y0) - fy) * ffreq) & 0x3FF;
            f32 s0 = native::math_sinf(static_cast<f32>((f32)((f64)(ang0 * 0x168) * nm::f64_3p4088433159722225_e_minus_05())));
            f32 amp0 = famp0 + (screen_height != 0 ? ((fdamp * (y0 - fy)) / fsh) : 0.0f);
            s32 off_x0 = (s32)(amp0 * s0);

            s32 ang1 = (s32)(((fphase + y1) - fy) * ffreq) & 0x3FF;
            f32 s1 = native::math_sinf(static_cast<f32>((f32)((f64)(ang1 * 0x168) * nm::f64_3p4088433159722225_e_minus_05_2())));
            f32 amp1 = famp0 + (screen_height != 0 ? ((fdamp * (y1 - fy)) / fsh) : 0.0f);
            s32 off_x1 = (s32)(amp1 * s1);

            if (width > 0) {
                s32 iy0 = (s32)y0;
                for (s32 col = 0; col < width; col += 0xF0) {
                    s32 uls = (col - 1 < 0) ? 0 : (col - 1);
                    s32 lrs = col + 0xF0;
                    if (lrs > max_x) {
                        lrs = max_x;
                    }
                    s32 s_end = col + 0xEF;
                    if (s_end > max_x) {
                        s_end = max_x;
                    }

                    f32 x0 = fx + (f32)col * scale_x;
                    f32 x1 = fx + (f32)(col + 0xF0) * scale_x;
                    f32 x_cap = (f32)(x + screen_width);
                    if (!(x1 <= x_cap)) {
                        x1 = x_cap;
                    }

                    bool clip = (x0 < 0.0f && x1 < 0.0f) || (y0 < 0.0f && y1 < 0.0f) ||
                                (x0 >= 480.0f && x1 >= 480.0f) || (y0 >= 240.0f && y1 >= 240.0f);
                    if (!clip) {
                        u32 g = *P<u32>(list.a);
                        htm_emit_gfx(g, 0xE7000000u, 0u);
                        native::gcf_load_texture_tile_dl(g, image, arg2, image_width, uls, ult, lrs, lrt);
                        *P<u32>(list.a) = g;
                        native::ama_set_quad_screen_and_texture(P<P<s32>>(list.a), 0, (s32)(x0 + (f32)off_x0), iy0, (s32)(x1 + (f32)off_x1), (s32)y1, col, row, s_end, t_end);
                    }
                }
            }
        }
    }
}

// func_8012A648 (wrestler_state_174_177_on_ladder)
// States 174-177 (standing on a ladder): plays the idle, then reads the held buttons and
// changes to the matching state; up / down must be held for a while before a climb starts.
void htm_wrestler_state_174_177_on_ladder(P<void> step) {
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).flags_8a() = (u16)(nm::view::WrestlerView(his).flags_8a() | 0x100u);

    s32 anim = (nm::view::WrestlerView(his).rung() == 5) ? 0x32BD : 0x32AB;
    native::ama_start_animation((s32)his, anim, 0);

    if (native::maf_attach_to_ladder((s32)his) != 0) {
        return;
    }

    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase == 0) {
        nm::view::WrestlerView(his).flight_frames() = 0u;
        s32 next_p = nm::view::WrestlerView(his).phase() + 1;
        nm::view::WrestlerView(his).phase() = next_p;
        return;
    }
    if (phase != 1) {
        return;
    }

    s32 ladder = nm::view::WrestlerView(his).ladder();
    u16 obj_flags = nm::view::MatchObjectView(nm::addr::match_objects + (u32)(ladder * 0xB4)).flags();
    s32 bit14 = (s32)(obj_flags & 0x4000u);
    if (bit14 != 0) {
        return;
    }

    if (native::nm_teams_retarget((s32)his, (s32)nm::view::StepContextView(step).controls_pressed()) != 0) {
        return;
    }

    u16 held = nm::view::StepContextView(step).controls_held();
    // Down with a C button: leave the ladder (state 0xB6).
    if ((held & 0x400u) != 0) {
        s32 c_ud = (s32)(held & 0xCu);
        if (c_ud != 0) {
            native::wh_change_state((s32)his, 0xB6);
            return;
        }
    }

    u16 held2 = nm::view::StepContextView(step).controls_held();
    if ((held2 & 0xC00u) == 0) {
        nm::view::WrestlerView(his).flight_frames() = 0u;
    } else {
        nm::view::WrestlerView(his).flight_frames() = (u16)(static_cast<u16>(nm::view::WrestlerView(his).flight_frames()) + 1u);
    }

    // At the top vs. on the rungs: different actions.
    if (nm::view::WrestlerView(his).state() == 0xB1) {
        if ((nm::view::StepContextView(step).controls_held() & 0x800u) != 0) {
            s32 lt16 = (nm::view::WrestlerView(his).flight_frames() < 0x10) ? 1 : 0;
            if (lt16 == 0) {
                native::wh_change_state((s32)his, 0xBD);
                return;
            }
        }
        if ((nm::view::StepContextView(step).controls_held() & 0x400u) != 0) {
            s32 lt16 = (nm::view::WrestlerView(his).flight_frames() < 0x10) ? 1 : 0;
            if (lt16 == 0) {
                native::wh_change_state((s32)his, 0xB0);
                return;
            }
        }
        u16 h5 = nm::view::StepContextView(step).controls_held();
        if ((h5 & 0x8000u) != 0) {
            native::wh_change_state((s32)his, 0xB8);
            return;
        }
        if ((h5 & 0x4000u) != 0) {
            native::wh_change_state((s32)his, 0xB7);
            return;
        }
        if ((h5 & 0x10u) != 0) {
            native::wh_change_state((s32)his, 0x4C);
            nm::view::WrestlerView(his).phase() = 5;
        }
    } else {
        u16 h6 = nm::view::StepContextView(step).controls_held();
        if ((h6 & 0x4000u) != 0) {
            native::wh_change_state((s32)his, 0xB9);
            return;
        }
        s32 b10 = (s32)(h6 & 0x400u);
        if ((h6 & 0x800u) != 0) {
            s32 next_st = (nm::view::WrestlerView(his).rung() >= 4) ? 0xAF : 0xAC;
            native::wh_change_state((s32)his, next_st);
            return;
        }
        if (b10 != 0) {
            s32 lt16 = (nm::view::WrestlerView(his).flight_frames() < 0x10) ? 1 : 0;
            if (lt16 == 0) {
                s32 lt2 = (nm::view::WrestlerView(his).rung() < 2) ? 1 : 0;
                native::wh_change_state((s32)his, static_cast<s32>((lt2 != 0) ? 0xAB : 0xAD));
            }
        }
    }
}

// func_80024AE4 (free_match_object_models)
// Frees the models and textures of the match objects, belts and shadows.
void htm_free_match_object_models(void) {
    const u32 slot_count = static_cast<u32>(nm_slot_count());
    struct PoolSpec {
        u32 parts;
        u32 pool;
        s32 count;
    };
    static constexpr PoolSpec kSpecs[] = {
        {nm::addr::object_model_parts, nm::addr::object_model_pools, 2},
        {nm::addr::object_model_parts_1, nm::addr::object_model_pool_1, 2},
        {nm::addr::object_model_parts_2, nm::addr::object_model_pool_2, 1},
        {nm::addr::object_model_parts_3, nm::addr::object_model_pool_3, 2},
        {nm::addr::object_model_parts_4, nm::addr::object_model_pool_4, 1},
        {nm::addr::object_model_parts_5, nm::addr::object_model_pool_5, 1},
        {nm::addr::object_model_parts_6, nm::addr::object_model_pool_6, 1},
        {nm::addr::object_model_parts_7, nm::addr::object_model_pool_7, 1},
        {nm::addr::object_model_parts_8, nm::addr::object_model_pool_8, 1},
        {nm::addr::object_model_parts_9, nm::addr::object_model_pool_9, 1},
        {nm::addr::object_model_parts_10, nm::addr::object_model_pools_10, 1},
        {nm::addr::object_model_parts_13, nm::addr::object_model_pools_13, 1},
        {nm::addr::object_model_parts_11, nm::addr::object_model_pools_last, 1},
        {nm::addr::object_model_parts_12, nm::addr::object_model_pools_12, 2},
        {nm::addr::object_model_parts_14, nm::addr::object_model_pools_14, 1},
        {nm::addr::object_model_parts_15, nm::addr::object_model_pools_15, 1},
        {nm::addr::object_model_parts_16, nm::addr::object_model_pools_16, 1},
        {nm::addr::object_model_parts_17, nm::addr::object_model_pools_17, 1},
        {nm::addr::object_model_parts_18, nm::addr::object_model_pools_18, 1},
        {nm::addr::object_model_parts_19, nm::addr::object_model_pools_19, 1},
        {nm::addr::object_model_parts_20, nm::addr::object_model_pools_20, 1},
        {nm::addr::object_model_parts_21, nm::addr::object_model_pool_b, 1},
        {nm::addr::belt_model_parts, nm::addr::object_model_pool_c, 1},
        {nm::addr::object_model_parts_23, nm::addr::object_model_pools_23, 2},
        {nm::addr::object_model_parts_24, nm::addr::object_model_pools_24, 2},
    };
    for (const auto& sp : kSpecs) {
        s32 dl = *P<s32>(sp.pool);
        native::chs_free_model_parts((s32)sp.parts, dl, static_cast<s32>(sp.count));
        *P<s32>(sp.pool) = 0;
    }

    u8 vmode = nm::venue_mode();
    if ((u32)((s32)vmode - 2) < 2u) {
        static constexpr PoolSpec kExtraSpecs[] = {
            {nm::addr::object_model_parts_26, nm::addr::object_model_pools_26, 1},
            {nm::addr::object_model_parts_27, nm::addr::object_model_pools_27, 2},
            {nm::addr::object_model_parts_28, nm::addr::object_model_pools_28, 1},
            {nm::addr::object_model_parts_29, nm::addr::object_model_pools_29, 2},
        };
        for (const auto& sp : kExtraSpecs) {
            s32 dl = *P<s32>(sp.pool);
            native::chs_free_model_parts((s32)sp.parts, dl, static_cast<s32>(sp.count));
            *P<s32>(sp.pool) = 0;
        }
    }

    native::weapons_free_extra_pools();

    for (u32 n = 0; n < 0x1Au; n++) {
        native::eng_free_two_blocks((s32)(nm::addr::object_texture_frame_loads + n * 8u));
    }

    u32 i = 0;
    do {
        native::tfs_free_triple_pool((s32)(nm::addr::belt_slot_triple_pools + i * 0x24u));
        i++;
    } while (i < slot_count);

    u32 j = 0;
    do {
        native::chs_free_mesh_holder((s32)(nm::addr::belt_slot_pose_meshes + j * 0x10u));
        native::eng_free_mesh_pool((s32)(nm::addr::belt_slot_mesh_pools + j * 0x10u));
        j++;
    } while (j < slot_count);

    u32 k = 0;
    do {
        native::chs_free_three_buffers((s32)(nm::addr::belt_slot_picture_entries + k * 0x14u));
        k++;
    } while (k < slot_count);

    native::eng_free_two_blocks((s32)nm::addr::model_shadow_picture_a);
    native::eng_free_two_blocks((s32)nm::addr::model_shadow_picture_b);
}

// func_80120288 (draw_results_heading_row)
// Draws the heading rows of the results screen: ten shaded bars and their column labels.
s32 htm_draw_results_heading_row(P<s32> display_list, P<void> row) {
    u32 dl = *P<u32>(display_list.a);
    htm_emit_gfx(dl, 0xE7000000u, 0u);
    u32 g_prim = dl;
    dl += 8u;

    s32 alpha_scaled = (s32)nm::view::MenuRowView(row).alpha() * 0x60;
    if (alpha_scaled < 0) {
        alpha_scaled += 0xFF;
    }
    native::ui_write_grey_prim_colour((s32)g_prim, 0, (s32)((u32)alpha_scaled >> 8));

    htm_emit_gfx(dl, 0xFC51FEA3u, 0x44FE773Bu);

    u32 pts0 = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row.a).style()).points()).a);
    s32 x0 = (s32)nm::view::RowStylePointView(pts0).x();
    s32 x1 = (s32)nm::view::RowStylePointView(pts0)[2].x();

    s32 y_off = -0x3C;
    // Bars.
    for (s32 i = 0; i < 0xA; i++, y_off += 0xC) {
        u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row.a).style()).points()).a);
        s32 y0 = (s32)nm::view::RowStylePointView(pts).y() + y_off;
        s32 y1 = (s32)nm::view::RowStylePointView(pts)[2u].y() + y_off;

        s32 vtx0 = nm::menu_vertex_cursor();
        u32 g4 = dl;
        dl = g4 + 8u;
        nm::view::GfxView(g4).w0() = 0x01004008;
        nm::view::GfxView(g4).w1() = native::os_virtual_to_physical(vtx0);

        s32 vtx1 = nm::menu_vertex_cursor();
        nm::menu_vertex_cursor() = vtx1 + 0x10;
        native::qcs_fill_diagonal_grey_quad_vertices(vtx1, x0, y0, x1, y1, 0, 0xFF);

        nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
        htm_emit_gfx(dl, 0x07000206u, 0x604u);
    }

    htm_emit_gfx(dl, 0xE7000000u, 0u);
    htm_emit_gfx(dl, 0xFC5196A3u, 0x112CFE7Fu);
    u32 g_prim2 = dl;
    dl += 8u;

    s32 alpha2 = (s32)nm::view::MenuRowView(row).alpha();
    native::ui_write_grey_prim_colour((s32)g_prim2, 0, alpha2);

    s32 y_off2 = -0x3C;
    // Labels.
    for (s32 j = 0; j < 0xA; j++, y_off2 += 0xC) {
        *P<u32>(display_list.a) = dl;
        s32 pic = native::ui_draw_text_id((s32)display_list.a, j + 0xF150, 0x30);
        dl = *P<u32>(display_list.a);
        if (pic != 0) {
            u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row.a).style()).points()).a);
            x0 = (s32)nm::view::RowStylePointView(pts).x();
            x1 = (s32)nm::view::RowStylePointView(pts)[1].x();
            s32 y0 = (s32)nm::view::RowStylePointView(pts).y() + y_off2;
            s32 y1 = (s32)nm::view::RowStylePointView(pts)[1].y() + y_off2;
            native::rom_draw_menu_picture_in_span_dl(dl, P<void>(pic), x0, x1, y0, y1, 4, 0x50);
        }
    }

    *P<u32>(display_list.a) = dl;
    return static_cast<s32>(dl);
}

static s32 htm_animate_hud_popup_native(u32 obj0, s32 part0, u32 obj1, s32 part1, f32 y, s32 step) {
    if ((*P<s32>(nm::view::MenuDrawNodeView(obj0).sub_object()) & 0x80) != 0 &&
        (*P<s32>(nm::view::MenuDrawNodeView(obj1).sub_object()) & 0x80) != 0) {
        return 1;
    }

    s32 done = 0;
    nm::HudSpriteData quad{};
    quad.x = 0xF0;
    quad.y = (s16)LIFT_TRUNC_W_S(y);
    quad.anchor_x = 0.5f;
    quad.anchor_y = -0.2f;
    quad.scale_x = 2.0f;
    quad.scale_y = 1.5f;
    quad.red = 0xFFu;
    quad.green = 0xFFu;
    quad.blue = 0xFFu;
    quad.alpha = 0xFFu;

    s32 step_s16 = (s32)(s16)step;
    if (step_s16 < 6) {
        quad.alpha = (u8)((step_s16 << 5) + 0x5F);
        quad.scale_x = (f32)(nm::f64_7() - (f64)step_s16);
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);

        u32 f0 = nm::view::MenuDrawNodeView(obj0).sub_object();
        *P<s32>(f0) = *P<s32>(f0) | 0x80;
        u32 f1 = nm::view::MenuDrawNodeView(obj1).sub_object();
        *P<s32>(f1) = *P<s32>(f1) & ~0x80;
        return 0;
    }

    if (step_s16 < 9) {
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);
    } else if (step_s16 < 0x12) {
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        quad.alpha = (u8)~((step_s16 - 9) * 0x1E);
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);
    } else if (step_s16 < 0x1B) {
        if (step_s16 >= 0x18) {
            quad.alpha = (u8)~((step_s16 - 0x18) * 0x5A);
        }
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        quad.alpha = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);
    } else {
        quad.alpha = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);
        done = 1;
    }

    u32 f0 = nm::view::MenuDrawNodeView(obj0).sub_object();
    if (done != 0) {
        *P<s32>(f0) = *P<s32>(f0) | 0x80;
    } else {
        *P<s32>(f0) = *P<s32>(f0) & ~0x80;
    }
    u32 f1 = nm::view::MenuDrawNodeView(obj1).sub_object();
    *P<s32>(f1) = *P<s32>(f1) | 0x80;
    return done;
}

static s32 htm_draw_count_out_digit_native(u32 main_obj, s32 main_part, u32 glow_obj, s32 glow_part, f32 x_pos, s32 step, s32 count_num) {
    s32 target_r = 0;
    s32 target_g = 0xFF;
    s32 target_b = 0xAF;
    u32 hold_frames;

    if (nm::count_out_kind() == 2) {
        s32 count20 = (s32)(s16)count_num;
        if (count20 >= 0x13) {
            target_r = 0xFF;
            target_g = 0;
            target_b = 0;
        } else if (count20 >= 0x10) {
            target_r = 0xFF;
            target_b = 0;
        }
        s32 count20_s16 = (count_num << 0x10) >> 0x10;
        hold_frames = 0x1C;
        if (((count20_s16 < 0xF) | (count20_s16 == 0x14)) == 0) {
            hold_frames = (count20_s16 < 0x12) ? 0x3Au : 0x58u;
        }
    } else {
        s32 count10 = (s32)(s16)count_num;
        if (count10 >= 9) {
            target_r = 0xFF;
            target_g = 0;
            target_b = 0;
        } else if (count10 >= 6) {
            target_r = 0xFF;
            target_b = 0;
        }
        s32 count10_s16 = (count_num << 0x10) >> 0x10;
        hold_frames = 0x1C;
        if (((count10_s16 < 5) | (count10_s16 == 0xA)) == 0) {
            hold_frames = (count10_s16 < 8) ? 0x3Au : 0x58u;
        }
    }

    if ((*P<s32>(nm::view::MenuDrawNodeView(main_obj).sub_object()) & 0x80) == 0) {
        nm::HudSpriteData sprite{};
        sprite.x = (s16)LIFT_TRUNC_W_S((x_pos - 160.0f));
        s32 timer = (s32)(s16)step;
        sprite.y = (s16)LIFT_TRUNC_W_S(16.0f);
        sprite.anchor_y = 0.0f;
        sprite.red = 0xFFu;
        sprite.green = 0xFFu;
        sprite.blue = 0xFFu;
        sprite.alpha = 0xFFu;
        sprite.anchor_x = 0.5f;
        sprite.scale_x = 1.5f;
        sprite.scale_y = 1.5f;

        if (timer < 3) {
            sprite.alpha = 0u;
            native::maf_place_hud_quad_points_native(P<void>(main_obj), P<void>((u32)main_part), sprite);
            sprite.alpha = 0xFFu;
            native::maf_place_hud_quad_points_native(P<void>(glow_obj), P<void>((u32)glow_part), sprite);
            return 0;
        }
        if (timer < 0x1E) {
            native::maf_place_hud_quad_points_native(P<void>(main_obj), P<void>((u32)main_part), sprite);
            s32 fade_in_step = timer - 3;
            f32 glow_alpha_f = 255.0f - ((f32)fade_in_step * 9.0f);
            sprite.red = static_cast<u8>(~(((s32)(0xFF - target_r) / 24) * fade_in_step));
            sprite.green = static_cast<u8>(~(((s32)(0xFF - target_g) / 24) * fade_in_step));
            sprite.blue = static_cast<u8>(~(((s32)(0xFF - target_b) / 24) * fade_in_step));
            if (!(glow_alpha_f >= 2.1474836e9f)) {
                sprite.alpha = static_cast<u8>(LIFT_TRUNC_W_S(glow_alpha_f));
            } else {
                sprite.alpha = static_cast<u8>(LIFT_TRUNC_W_S((glow_alpha_f - 2.1474836e9f)) | 0x80000000);
            }
            native::maf_place_hud_quad_points_native(P<void>(glow_obj), P<void>((u32)glow_part), sprite);
            return 0;
        }
        if (timer < (s32)(hold_frames + 0x1E)) {
            u32 fade_out_rate = LIFT_DIVU(0xFFU, hold_frames);
            f64 fade_out_rate_d = (f64)(s32)fade_out_rate;
            if ((s32)fade_out_rate < 0) {
                fade_out_rate_d += *(P<f64>)nm::addr::f64_count_out_fade_step;
            }
            f32 main_alpha_f = 255.0f - ((f32)(timer - 0x1E) * (f32)fade_out_rate_d);
            s32 main_alpha_i = (main_alpha_f >= 2.1474836e9f)
                ? (LIFT_TRUNC_W_S((main_alpha_f - 2.1474836e9f)) | 0x80000000)
                : LIFT_TRUNC_W_S(main_alpha_f);
            sprite.alpha = static_cast<u8>(main_alpha_i);
            native::maf_place_hud_quad_points_native(P<void>(main_obj), P<void>((u32)main_part), sprite);
            sprite.red = static_cast<u8>(target_r);
            sprite.green = static_cast<u8>(target_g);
            sprite.blue = static_cast<u8>(target_b);
            sprite.alpha = 0u;
            native::maf_place_hud_quad_points_native(P<void>(glow_obj), P<void>((u32)glow_part), sprite);
            return 0;
        }
        sprite.alpha = 0u;
        native::maf_place_hud_quad_points_native(P<void>(main_obj), P<void>((u32)main_part), sprite);
        sprite.red = static_cast<u8>(target_r);
        sprite.green = static_cast<u8>(target_g);
        sprite.blue = static_cast<u8>(target_b);
        native::maf_place_hud_quad_points_native(P<void>(glow_obj), P<void>((u32)glow_part), sprite);
        u32 main_flags = nm::view::MenuDrawNodeView(main_obj).sub_object();
        *P<s32>(main_flags) = *P<s32>(main_flags) | 0x80;
        u32 glow_flags = nm::view::MenuDrawNodeView(glow_obj).sub_object();
        *P<s32>(glow_flags) = *P<s32>(glow_flags) | 0x80;
        return 1;
    }
    return 1;
}

static void htm_show_player_hud_counts_host(const s16* counts) {
    u32 max_players = static_cast<u32>(nm_slot_count());
    if (native::sh_scene_word_bit_1_set() != 0 || nm::hud_panels_enabled() == 0) {
        u32 base = 0;
        for (u32 i = 0; i < max_players; ++i) {
            u32 rec = base;
            for (u32 j = 0; j < 3u; ++j) {
                u32 dobj = *P<u32>(nm::addr::hud_number_draw_objects + rec);
                *P<s32>(dobj) = *P<s32>(dobj) | 0x80;
                rec += 0xDCu;
            }
            base += 0x294u;
        }
        return;
    }

    s32 mf = nm::match_flags();
    u32 limit = max_players;
    if (!(mf & 0x4000)) {
        limit = (mf & 0x8000) ? 3u : 2u;
    }
    if (limit == 0) {
        return;
    }

    u32 bone_off = 0;
    u32 cache_ptr = nm::addr::rw_rumble_count_digits;
    u32 y_off = 0;
    u32 place_2p = nm::addr::player_hud_count_places_2p;
    u32 place_4p = nm::addr::player_hud_count_places_2p;
    u32 cnt_idx = 0;
    u32 end_2p = nm::addr::player_hud_count_places_2p + limit * 4u;

    do {
        s32 val = (s32)counts[cnt_idx];
        if (val >= 0) {
            if (val >= 0x64) val = 0x63;
            s32 mf2 = nm::match_flags();
            u32 sx;
            u16 sy;
            if (mf2 & 0x4000) {
                sx = *P<u16>(place_4p);
                sy = *P<u16>(nm::addr::player_hud_count_y_by_player + y_off);
            } else if (mf2 & 0x8000) {
                sx = *P<u16>(place_4p);
                sy = *P<u16>(nm::addr::hud_count_x_places + y_off);
            } else {
                sx = *P<u16>(place_2p);
                sy = nm::hud_count_x_place_1();
            }
            s32 y_pos = (s32)(s16)sy;
            u32 dig_off = 0;
            u32 cp = cache_ptr;
            s32 cur_val = val;
            for (u32 d = 0; d < 2u; ++d) {
                s32 q = cur_val / 10;
                s32 digit = cur_val - q * 10;
                if ((s32)*P<s8>(cp) != digit) {
                    *P<s8>(cp) = (s8)digit;
                    native::maf_build_picture_display_list((s32)(nm::addr::player_hud_number_bones + bone_off + dig_off), (s32)(nm::addr::hud_digit_pictures + (u32)(digit * 8)), (f32)(s32)(s16)sx, htm_f32_bits((f32)y_pos));
                }
                cur_val = q;
                sx -= 0xEu;
                dig_off += 0xDCu;
                ++cp;
            }
            u32 rec = bone_off;
            for (u32 k = 0; k < 2u; ++k) {
                u32 dobj = *P<u32>(nm::addr::hud_number_draw_objects + rec);
                *P<s32>(dobj) = *P<s32>(dobj) & ~0x80;
                rec += 0xDCu;
            }
        } else {
            u32 rec = bone_off;
            for (u32 k = 0; k < 2u; ++k) {
                u32 dobj = *P<u32>(nm::addr::hud_number_draw_objects + rec);
                *P<s32>(dobj) = *P<s32>(dobj) | 0x80;
                rec += 0xDCu;
            }
        }
        bone_off += 0x294u;
        cache_ptr += 3u;
        y_off += 2u;
        place_2p += 4u;
        place_4p += 2u;
        ++cnt_idx;
    } while (place_2p < end_2p);
}

// func_800E0304 (update_hud_popups_and_counts)
// Per-frame HUD overlays: the referee's count and count-out digit pop-ups, queued HUD
// messages, and the per-player counters (falls, or men left in a Rumble).
void htm_update_hud_popups_and_counts(void) {
    s16 counts_buf[32]{};
    const u32 slot_count = static_cast<u32>(nm_slot_count());

    // Referee count pop-up.
    if (native::sh_scene_word_bit_1_set() != 0) {
        u32 p1 = nm::ref<u32>(nm::addr::hud_pin_count_object);
        *P<s32>(p1) = *P<s32>(p1) | 0x80;
        u32 p2 = nm::ref<u32>(nm::addr::hud_popup_2);
        *P<s32>(p2) = *P<s32>(p2) | 0x80;
    } else {
        s16 ref_cnt = nm::referee_count();
        if (ref_cnt > 0) {
            u32 p1 = nm::ref<u32>(nm::addr::hud_pin_count_object);
            *P<s32>(p1) = *P<s32>(p1) & ~0x80;
            u32 p2 = nm::ref<u32>(nm::addr::hud_popup_2);
            *P<s32>(p2) = *P<s32>(p2) & ~0x80;
            s16 ref_fr = nm::referee_count_frames();
            s32 spr_off = (s32)ref_cnt * 0x34;
            if (htm_animate_hud_popup_native(
                    nm::addr::hud_popup_1_bone, (s32)(nm::addr::pin_count_sprites + (u32)spr_off),
                    nm::addr::hud_popup_2_bone, (s32)(nm::addr::pin_count_sprites_b + (u32)spr_off),
                    10.0f, (s32)ref_fr) == 0) {
                nm::referee_count_frames() = (s16)(nm::ref<u16>(nm::addr::referee_count_frames) + 1u);
            } else {
                nm::referee_count() = 0;
            }
        }
    }

    // Count-out digits.
    if (native::sh_scene_word_bit_1_set() != 0) {
        for (u32 i = 0; i < 2u; i++) {
            u32 p3 = *P<u32>(nm::addr::hud_popup_3 + i * 0xDCu);
            *P<s32>(p3) = static_cast<s32>(P<void>(nm::view::BoneView(p3).parent()).a) | 0x80;
            u32 p4 = *P<u32>(nm::addr::hud_popup_4 + i * 0xDCu);
            *P<s32>(p4) = static_cast<s32>(P<void>(nm::view::BoneView(p4).parent()).a) | 0x80;
        }
    } else {
        s16 cnum = nm::count_out_number();
        if (cnum >= 0xA) {
            u32 p3 = nm::ref<u32>(nm::addr::hud_popup_3);
            *P<s32>(p3) = static_cast<s32>(P<void>(nm::view::BoneView(p3).parent()).a) & ~0x80;
            u32 p4 = nm::ref<u32>(nm::addr::hud_popup_4);
            *P<s32>(p4) = static_cast<s32>(P<void>(nm::view::BoneView(p4).parent()).a) & ~0x80;
            s32 style_off = (s32)nm::count_out_digit_styles() * 0x34;
            f32 x_pos = (f32)*P<u16>(nm::addr::count_out_digit_x_table + (u32)((s32)nm::count_out_digit_places() * 2));
            htm_draw_count_out_digit_native(
                nm::addr::hud_popup_3_bone, (s32)(nm::addr::count_out_first_digit_parts + (u32)style_off),
                nm::addr::hud_popup_4_bone, (s32)(nm::addr::count_out_digit_parts_b + (u32)style_off),
                x_pos, (s32)nm::count_out_popup_frames(), (s32)cnum);
            cnum = nm::count_out_number();
        }
        if (cnum > 0) {
            u32 po1 = nm::ref<u32>(nm::addr::count_out_ones_object);
            *P<s32>(po1) = *P<s32>(po1) & ~0x80;
            u32 po2 = nm::ref<u32>(nm::addr::count_out_ones_red_object);
            *P<s32>(po2) = *P<s32>(po2) & ~0x80;
            s32 d1_off = (s32)nm::count_out_digit_1() * 0x34;
            f32 x_pos = (f32)*P<u16>(nm::addr::count_out_digit_x_table + (u32)((s32)nm::count_out_ones_place() * 2));
            s32 done = htm_draw_count_out_digit_native(
                nm::addr::count_out_ones_bone, (s32)(nm::addr::count_out_ones_sprites + (u32)d1_off),
                nm::addr::count_out_ones_red_bone, (s32)(nm::addr::count_out_ones_red_sprites + (u32)d1_off),
                x_pos, (s32)nm::count_out_popup_frames(), (s32)cnum);
            if (done != 0) {
                nm::count_out_number() = 0;
                nm::count_out_popup_frames() = -1;
            } else {
                nm::count_out_popup_frames() = (s16)(nm::ref<u16>(nm::addr::count_out_popup_frames) + 1u);
            }
        }
    }

    s16 q_delay = nm::hud_queued_message_delay();
    // Queued message.
    if (q_delay > 0) {
        nm::hud_queued_message_delay() = (s16)(q_delay - 1);
    } else {
        u16 q_msg = nm::hud_queued_count_message();
        if (q_msg < 8u) {
            s32 idx_off = ((s32)(s16)q_msg) * 4;
            s32 msg_ptr = ((nm::match_flags() & 0x4000) != 0)
                ? *P<s32>(nm::addr::hud_count_messages_alt + (u32)idx_off)
                : *P<s32>(nm::addr::hud_count_messages + (u32)idx_off);
            native::ui_show_hud_message(msg_ptr);
            nm::hud_queued_count_message() = 0xFFFFu;
        }
    }

    // Fall counters.
    if ((nm::match_rules() & 0x80000) != 0) {
        if ((nm::match_flags() & 0x9000) != 0) {
            u32 j = 0;
            do {
                counts_buf[j] = (s16)native::wh_slot_fall_count((s32)j);
                j++;
            } while (j < slot_count);
        } else {
            for (u32 j = 0; j < 2u; j++) {
                s32 f0 = native::wh_slot_fall_count((s32)(j * 2u));
                s32 f1 = native::wh_slot_fall_count((s32)(j * 2u + 1u));
                counts_buf[j] = (s16)(f0 + f1);
            }
        }
        htm_show_player_hud_counts_host(counts_buf);
    }

    // Rumble counters.
    if ((nm::match_rules() & 0x100000) != 0) {
        s32 tally = (s32)(s16)native::wh_slot0_result_tally_sum();
        game::draw_rumble_count_any_count(nm_arg<s32>(tally));
        return;
    }

    s32 mflags = nm::match_flags();
    if ((mflags & 0x4000) != 0) {
        if ((mflags & 0x04000000) != 0) {
            u32 k = 0;
            do {
                counts_buf[k] = (s16)native::gta_men_left_to_enter_count((s32)k);
                k++;
            } while (k < slot_count);
            htm_show_player_hud_counts_host(counts_buf);
            return;
        }
        s32 rem_men = (s32)(s16)native::gta_men_left_to_enter_count(0);
        game::draw_rumble_count_any_count(nm_arg<s32>(rem_men));
    }
}

// func_80113DB4 (draw_tinted_picture_tiles)
// Draws a picture in tiles with a tint: takes its colour from the picture's palette and a
// colour table, sets vertex alpha, and emits the tiles.
void htm_draw_tinted_picture_tiles_dl(
    u32& dl,
    s32 vertices,
    s32 picture,
    s32 arg3,
    s32 arg4,
    s32 arg5,
    s32 arg6,
    s32 arg7,
    s32 colour,
    u8 alpha) {
    u32 g = dl;
    s32 pic_id = picture & 0xFFFF;
    const nm::PictureData pd = native::menu_text_picture_data_native(pic_id);
    u32 pic_hdr = (u32)pd.picture;
    if (pic_hdr == 0) {
        return;
    }

    htm_emit_gfx(g, 0xE3000A01u, 0u);
    htm_emit_gfx(g, 0xE3000C00u, 0x00080000u);
    htm_emit_gfx(g, 0xFC40C281u, 0xFF87FFFFu);
    htm_emit_gfx(g, 0xE200001Cu, 0x00504240u);

    s32 brightness = (pic_id == 0x45A1) ? 0x3F000000 : 0x3EAAA64C;
    native::brc_palette_brightest_and_grey(P<u16>(pd.palette), 0, nm_arg<f32>(brightness));
    native::ui_set_quad_colour_from_table(vertices, colour);
    native::core_set_quad_vertex_alpha(P<void>((u32)vertices), (s32)alpha);

    u32 pixels = (u32)pd.pixels;
    htm_emit_gfx(g, 0xE3001001u, 0x0000C000u);
    htm_emit_gfx(g, 0xFD100000u, (u32)((arg3 << 5) + (s32)nm::addr::menu_tint_palettes));
    htm_emit_gfx(g, 0xE8000000u, 0u);
    htm_emit_gfx(g, 0xF5000100u, 0x07000000u);
    htm_emit_gfx(g, 0xE6000000u, 0u);
    htm_emit_gfx(g, 0xF0000000u, 0x0703C000u);
    htm_emit_gfx(g, 0xE7000000u, 0u);
    htm_emit_gfx(g, 0xFD700000u, pixels);
    htm_emit_gfx(g, 0xF5700000u, 0x07080200u);
    htm_emit_gfx(g, 0xE6000000u, 0u);

    u32 w = (u32)nm::view::PictureFileView(pic_hdr).width();
    u32 h = (u32)nm::view::PictureFileView(pic_hdr).height();
    u32 row_q = w >> 4;
    s32 dxt_num = (row_q != 0) ? (s32)(row_q + 0x7FFu) : 0x800;
    s32 lrs_blk = ((s32)(w * h + 3u) >> 2) - 1;
    if (lrs_blk >= 0x800) {
        lrs_blk = 0x7FF;
    }
    s32 dxt = (row_q != 0) ? (htm_div(dxt_num, (s32)row_q) & 0xFFF) : (dxt_num & 0xFFF);
    htm_emit_gfx(g, 0xF3000000u, (((u32)lrs_blk & 0xFFFu) << 12) | 0x07000000u | (u32)dxt);
    htm_emit_gfx(g, 0xE7000000u, 0u);

    u32 w2 = (u32)nm::view::PictureFileView(pic_hdr).width();
    u32 h2 = (u32)nm::view::PictureFileView(pic_hdr).height();
    u32 line = (u32)(((s32)((w2 >> 1) + 7u) >> 3) & 0x1FF);
    htm_emit_gfx(g, (line << 9) | 0xF5600000u, 0x00080200u);
    htm_emit_gfx(g, 0xF2000000u, ((((w2 - 1u) * 4u) & 0xFFFu) << 12) | (((h2 - 1u) * 4u) & 0xFFFu));
    htm_emit_gfx(g, 0x01004008u, (u32)vertices);

    u32 y0_lo = ((u32)arg5 << 18) >> 16;
    u32 x0_hi = (u32)arg4 << 18;
    u32 x1_hi = (u32)arg6 << 18;
    u32 y1_lo = ((u32)arg7 << 18) >> 16;
    htm_emit_gfx(g, 0x02180000u, y0_lo | x0_hi);
    htm_emit_gfx(g, 0x02180002u, y0_lo | x1_hi);
    htm_emit_gfx(g, 0x02180004u, y1_lo | x0_hi);
    htm_emit_gfx(g, 0x02180006u, y1_lo | x1_hi);

    u32 s_max = (u32)nm::view::PictureFileView(pic_hdr).width() << 21;
    u32 t_max = ((u32)nm::view::PictureFileView(pic_hdr).height() << 21) >> 16;
    htm_emit_gfx(g, 0x02140000u, 0u);
    htm_emit_gfx(g, 0x02140002u, s_max);
    htm_emit_gfx(g, 0x02140004u, t_max);
    htm_emit_gfx(g, 0x02140006u, t_max | s_max);
    htm_emit_gfx(g, 0x07000206u, 0x00000604u);
    htm_emit_gfx(g, 0xE7000000u, 0u);

    dl = g;
}

void htm_draw_tinted_picture_tiles(
    P<P<void>> display_list,
    s32 vertices,
    s32 picture,
    s32 arg3,
    s32 arg4,
    s32 arg5,
    s32 arg6,
    s32 arg7,
    s32 colour,
    u8 alpha) {
    u32 dl = *P<u32>(display_list.a);
    htm_draw_tinted_picture_tiles_dl(dl, vertices, picture, arg3, arg4, arg5, arg6, arg7, colour, alpha);
    *P<u32>(display_list.a) = dl;
}

// func_800DCC9C (step_hud_message)
// Steps the HUD message system: fades and moves the four message sprites, then runs the
// current message script (sprite commands, sounds, part changes) until it must wait.
void htm_step_hud_message(void) {
    s32 active = 0;
    // Animate active sprites.
    for (u32 idx = 0; idx < 4u; idx++) {
        u32 rec_off = idx * 0x24u;
        u32 bone_off = idx * 0xDCu;
        u32 part_off = idx * 0x34u;
        u8 frames = *P<u8>(nm::addr::hud_message_sprite_frames + rec_off);
        if (frames != 0) {
            f32 ffr = (f32)(s32)frames;
            f64 dfr = (f64)(s32)frames;
            f32 sx = *P<f32>(nm::addr::hud_sprite_x + rec_off);
            *P<f32>(nm::addr::hud_sprite_x + rec_off) = sx + ((f32)*P<s16>(nm::addr::hud_sprite_target_x + rec_off) - sx) / ffr;
            f32 sy = *P<f32>(nm::addr::hud_sprite_y + rec_off);
            *P<f32>(nm::addr::hud_sprite_y + rec_off) = sy + ((f32)*P<s16>(nm::addr::hud_sprite_target_y + rec_off) - sy) / ffr;
            f32 lvl = *P<f32>(nm::addr::hud_message_sprite_level + rec_off);
            *P<f32>(nm::addr::hud_message_sprite_level + rec_off) = lvl + ((f32)(s32)*P<u8>(nm::addr::hud_sprite_target_alpha + rec_off) - lvl) / ffr;
            f64 scx = (f64)*P<f32>(nm::addr::hud_sprite_scale_x + rec_off);
            *P<f32>(nm::addr::hud_sprite_scale_x + rec_off) = (f32)(scx + (nm::f64_2_5() - scx) / dfr);
            f64 scy = (f64)*P<f32>(nm::addr::hud_sprite_scale_y + rec_off);
            *P<f32>(nm::addr::hud_sprite_scale_y + rec_off) = (f32)(scy + (nm::f64_1p5_3() - scy) / dfr);

            u32 dobj = *P<u32>(nm::addr::hud_message_sprite_draw_objects + bone_off);
            f32 cur_lvl = *P<f32>(nm::addr::hud_message_sprite_level + rec_off);
            if (cur_lvl != 0.0f) {
                nm::HudSpriteData sp{};
                sp.x = (s16)(s32)*P<f32>(nm::addr::hud_sprite_x + rec_off);
                sp.y = (s16)(s32)*P<f32>(nm::addr::hud_sprite_y + rec_off);
                sp.anchor_x = 0.5f;
                sp.anchor_y = 0.5f;
                sp.scale_x = *P<f32>(nm::addr::hud_sprite_scale_x + rec_off);
                sp.scale_y = *P<f32>(nm::addr::hud_sprite_scale_y + rec_off);
                sp.red = *P<u8>(nm::addr::hud_sprite_red + rec_off);
                sp.green = *P<u8>(nm::addr::hud_sprite_green + rec_off);
                sp.blue = *P<u8>(nm::addr::hud_sprite_blue + rec_off);
                s8 alpha_b;
                if (cur_lvl >= 2.1474836e9f) {
                    alpha_b = (s8)((s32)(cur_lvl - 2.1474836e9f) | (s32)0x80000000u);
                } else {
                    alpha_b = (s8)(s32)cur_lvl;
                }
                sp.alpha = (u8)alpha_b;
                native::maf_place_hud_quad_points_native(P<void>(nm::addr::hud_sprite_bones + bone_off), P<void>(nm::addr::hud_sprite_parts + part_off), sp);
                *P<s32>(dobj) = static_cast<s32>(P<void>(nm::view::BoneView(dobj).parent()).a) & ~0x80;
            } else {
                *P<s32>(dobj) = static_cast<s32>(P<void>(nm::view::BoneView(dobj).parent()).a) | 0x80;
            }
            active++;
            *P<s8>(nm::addr::hud_message_sprite_frames + rec_off) = (s8)(frames - 1u);
        }
    }

    u32 msg = static_cast<u32>(nm::hud_message());
    if (msg == 0) {
        return;
    }

    u16 saved_grey = nm::greyscale_mode();
    nm::greyscale_mode() = 0u;
    // Interpret message script words.
    for (;;) {
        u32 word = *P<u32>(msg);
        if (word == 0) {
            break;
        }
        u32 slot = word >> 30;
        if (*P<u8>(nm::addr::hud_message_sprite_frames + slot * 0x24u) != 0) {
            break;
        }
        u32 cur_msg = static_cast<u32>(nm::hud_message());
        u32 w0 = *P<u32>(cur_msg);
        u32 s1 = w0 >> 30;
        if ((w0 & 0x070000FFu) != 0) {
            u32 roff = s1 * 0x24u;
            u32 dur = (w0 >> 24) & 7u;
            *P<s8>(nm::addr::hud_message_sprite_frames + roff) = (dur != 0) ? (s8)((dur - 1u) * 4u + 1u) : 0;
            *P<s8>(nm::addr::hud_sprite_target_alpha + roff) = (s8)*P<u32>(static_cast<u32>(nm::hud_message()));
            u32 m2 = static_cast<u32>(nm::hud_message());
            *P<s16>(nm::addr::hud_sprite_target_x + roff) = (s16)((s32)nm::view::PartColourPairView(m2).col_a() * 2);
            *P<s16>(nm::addr::hud_sprite_target_y + roff) = (s16)nm::view::PartColourPairView(m2).col_b();
            if ((*P<u32>(m2) & 0x10000000u) != 0) {
                *P<f32>(nm::addr::hud_sprite_scale_x + roff) = 4.0f;
            }
            if ((*P<u32>(static_cast<u32>(nm::hud_message())) & 0x20000000u) != 0) {
                *P<f32>(nm::addr::hud_sprite_scale_y + roff) = 3.0f;
            }
            if (*P<u8>(nm::addr::hud_message_sprite_frames + roff) == 0) {
                *P<f32>(nm::addr::hud_message_sprite_level + roff) = (f32)*P<u8>(nm::addr::hud_sprite_target_alpha + roff);
                *P<f32>(nm::addr::hud_sprite_x + roff) = (f32)*P<s16>(nm::addr::hud_sprite_target_x + roff);
                *P<f32>(nm::addr::hud_sprite_y + roff) = (f32)*P<s16>(nm::addr::hud_sprite_target_y + roff);
            }
            u32 m3 = static_cast<u32>(nm::hud_message());
            u32 rec_val = *P<u32>(m3);
            nm::hud_message() = m3 + 4u;
            *P<u32>(nm::addr::hud_sprite_records + roff) = rec_val;
            msg = static_cast<u32>(nm::hud_message());
            continue;
        }
        if ((w0 & 0x38000000u) == 0x38000000u) {
            s32 handle = native::aud_play_menu_sound((s32)((w0 << 10) >> 18));
            if ((*P<u32>(static_cast<u32>(nm::hud_message())) & 0x400000u) != 0) {
                native::awa_set_sound_reverb_send(handle, 0x1E);
            }
            nm::hud_message() = static_cast<u32>(nm::hud_message()) + 4u;
            msg = static_cast<u32>(nm::hud_message());
            continue;
        }
        u32 dobj = *P<u32>(nm::addr::hud_message_sprite_draw_objects + s1 * 0xDCu);
        s32 flags = static_cast<s32>(P<void>(nm::view::BoneView(dobj).parent()).a);
        if ((flags & 0x80) != 0) {
            u32 roff = s1 * 0x24u;
            u32 file_id = (w0 << 8) >> 16;
            *P<s16>(nm::addr::hud_message_sprite_files + roff) = (s16)file_id;
            if ((*P<u32>(cur_msg) & 0x08000000u) != 0) {
                *P<s16>(nm::addr::hud_message_sprite_files + roff) = (s16)(file_id + (u32)static_cast<u16>(nm::hud_message_timer()));
            }
            native::chs_set_hud_part_from_record((s32)(nm::addr::hud_sprite_parts + s1 * 0x34u), (s32)(nm::addr::hud_sprite_records + roff));
            nm::hud_message() = static_cast<u32>(nm::hud_message()) + 4u;
            msg = static_cast<u32>(nm::hud_message());
            continue;
        }
        *P<s32>(dobj) = flags | 0x80;
        break;
    }

    nm::greyscale_mode() = saved_grey;
    if (*P<u32>(static_cast<u32>(nm::hud_message())) == 0 && active == 0) {
        nm::hud_message() = 0u;
    }
}

// func_8011ED80 (draw_row_number)
// Draws the number on a list row (one or two digits) with the row's wobble.
void htm_draw_row_number(P<P<void>> display_list, P<void> menu_row) {
    u32 dl = *P<u32>(display_list.a);
    htm_emit_gfx(dl, 0xDE000000u, 0x0014FCD0u);

    u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(menu_row.a).style()).points()).a);
    s32 x0 = (s32)nm::view::RowStylePointView(pts)[0].x();
    s32 y0 = (s32)nm::view::RowStylePointView(pts)[0].y();
    s32 x1 = (s32)nm::view::RowStylePointView(pts)[1].x();
    s32 y1 = (s32)nm::view::RowStylePointView(pts)[1].y();

    s16 ltop = nm::view::MenuRowView(menu_row).list_top();
    s32 phase;
    if (ltop == 1) {
        phase = (s32)nm::wobble_counter();
    } else if (ltop == 2) {
        phase = 0;
    } else {
        phase = (s32)nm::view::MenuRowView(menu_row).wobble_phase();
    }
    native::core_add_table_wobble_native(phase, x0, x1, y0, y1);

    u16 lbl = nm::view::MenuRowView(menu_row).label();
    u32 mult = ((lbl & 0xF0u) != 0) ? ((u32)(lbl & 0xF0u) >> 4) : 1u;
    s32 base_n = (s32)(lbl & 0xFu);
    u8 val_u = static_cast<u8>(nm::view::MenuRowView(menu_row).value());
    s32 n_front, n_back;
    // Number or special marker.
    if ((val_u & 1u) != 0) {
        n_back = (s32)(s8)val_u * (s32)mult + base_n;
        n_front = (s32)static_cast<s8>(nm::view::MenuRowView(menu_row).stored_choice()) * (s32)mult + base_n;
    } else {
        n_front = (s32)(s8)val_u * (s32)mult + base_n;
        n_back = (s32)static_cast<s8>(nm::view::MenuRowView(menu_row).stored_choice()) * (s32)mult + base_n;
    }

    auto draw_num = [&](s32 num, s32 tv0, s32 tv1, u32 tri_two_w0, u32 tri_two_w1, u32 tri_one_w0, u32 tri_one_w1) {
        s32 tens = num / 10;
        s32 first_row;
        if (tens != 0) {
            u32 g = dl;
            s32 vcur = nm::menu_vertex_cursor();
            dl = g + 8u;
            nm::view::GfxView(g).w0() = 0x01008010;
            nm::view::GfxView(g).w1() = native::os_virtual_to_physical(vcur);

            s32 v1 = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = v1 + 0x10;
            native::awa_fill_quad_vertices(v1, x0 - 0x10, y0, 8, static_cast<u16>(y1), 0, tv0, 0x1F, tv1);

            s32 v2 = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = v2 + 0x40;
            native::awa_fill_quad_vertices(P<void>(v2 + 0x30), -8, y0, x1 + 0x10, static_cast<u16>(y1), 0, tv0, 0x1F, tv1);
            nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;

            native::brc_load_menu_picture_rows_dl(dl, static_cast<s32>((num % 10) * 0x30), 0x30, 0x4588);
            first_row = tens * 0x30;
            htm_emit_gfx(dl, tri_two_w0, tri_two_w1);
        } else {
            u32 g = dl;
            s32 vcur = nm::menu_vertex_cursor();
            dl = g + 8u;
            nm::view::GfxView(g).w0() = 0x01004008;
            nm::view::GfxView(g).w1() = native::os_virtual_to_physical(vcur);

            s32 v1 = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = v1 + 0x10;
            native::awa_fill_quad_vertices(v1, x0, y0, x1, static_cast<u16>(y1), 0, tv0, 0x1F, tv1);
            nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
            first_row = num * 0x30;
        }
        native::brc_load_menu_picture_rows_dl(dl, first_row, 0x30, 0x4588);
        htm_emit_gfx(dl, tri_one_w0, tri_one_w1);
    };

    draw_num(n_front, 0, 0x2F, 0x07080A0Eu, 0x00080E0Cu, 0x07000206u, 0x00000604u);
    draw_num(n_back, 0x2F, 0, 0x070C0E0Au, 0x000C0A08u, 0x07040602u, 0x00040200u);

    *P<u32>(display_list.a) = dl;
}

// func_80125B90 (moves_subcategory_page_enter)
// Entering the move subcategory page: rearranges the frame, hides the previous page's
// widgets, creates a row for each subcategory of the current category and the cursor,
// and starts the move preview.
void htm_moves_subcategory_page_enter(P<void> editor) {
    native::brc_flip_widget_pool();
    native::gwm_widget_glide_to(0, 4, 0xA, 0.0f, 55.0f, 0);
    native::gwm_widget_glide_to(0, 5, 0xA, 0.0f, 55.0f, 0);
    native::gwm_widget_glide_to(0, 6, 0xA, 0.0f, 207.0f, 0);
    native::gwm_widget_glide_to(0, 7, 0xA, 320.0f, 55.0f, 0);

    native::gwm_widget_scale_to(0, 4, 0xA, 320.0f, 152.0f, 0);
    native::gwm_widget_scale_to(0, 5, 0xA, 320.0f, 1.0f, 0);
    native::gwm_widget_scale_to(0, 6, 0xA, 320.0f, 1.0f, 0);
    native::gwm_widget_scale_to(0, 7, 0xA, 1.0f, 152.0f, 0);

    // Hide the previous page's widgets.
    for (s32 i = 0; i < 6; i++) {
        native::gwm_menu_widget_command(0, i + 0x17, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, i + 0x1D, 0xF, 5, 0, 0);
    }
    native::gwm_menu_widget_command(0, 0x23, 0xF, 5, 0, 3);
    native::gwm_menu_widget_command(0, 0x2D, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x2E, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x2B, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x33, 0xF, 5, 0, 0);

    s32 cat = nm::move_category();
    s32 title_txt = *P<s32>(nm::addr::move_category_title_texts + (u32)(cat * 4));
    native::gla_make_text_and_picture_widget(1, 0xA, 0x5A, 0x3C, 9, 0xA, title_txt, 5, 0, 0, 0x90, 0x10, 0x4A16, 0x4A15, -1, -1);
    native::gwm_menu_widget_command(1, 0xA, 0x10, 0xA, 0, 0);

    u32 rec = nm::addr::move_subcategories;
    s32 target_cat = nm::move_category();
    // One row per subcategory.
    while ((s32)*P<u8>(rec) != target_cat) {
        rec += 0x23u;
    }

    s32 sub_cnt = 0;
    s32 row_y = 0x50;
    while ((s32)*P<u8>(rec) == nm::move_category()) {
        sub_cnt++;
        native::gla_make_text_and_picture_widget(1, sub_cnt, 0x5A, row_y, 0xC, 0xA, (s32)(rec + 2u), 0x85, 0, 1, 0x90, 4, 0x4A10, 0x4A0F, -1, -1);
        native::gwm_menu_widget_command(1, sub_cnt, 0x10, 0xA, 0, 0);
        rec += 0x23u;
        row_y += 0xB;
    }

    s32 cat2 = nm::move_category();
    u32 page_ptr = static_cast<u32>(nm::view::EditorStateView(editor).page());
    nm::view::EditorPageView(page_ptr).cursor() = *P<s32>(nm::addr::f64_minus_180_2 + (u32)(cat2 * 4));

    s32 cur_sub = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor.a).page())).cursor();
    nm::ref<s32>(nm::addr::ai_plan_123_f64_180_2) = sub_cnt;
    nm::move_subcategory_count() = sub_cnt;
    *P<s32>(nm::addr::moves_subcat_entered_flag) = 1;
    f32 cur_y = (f32)cur_sub * 11.0f + 81.0f;

    native::gla_make_picture_widget(0, 0xA, 0x5A, (s32)cur_y, 0x8C, 0x1E, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    s32 sub_arg = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor.a).page())).cursor();
    native::gla_set_up_move_preview(nm::move_category(), sub_arg, 0, (s32)editor.a);
    *P<s32>(nm::view::EditorStateView(editor).next_screen_words()) = -0x10;
    nm::page_input_delay() = 0xA;
    nm::animation_sound_events() = 1;
}

// func_80117CCC (draw_vs_backdrop)
// Draws the versus-screen backdrop as an 8x5 grid of tiles that fade in across the screen.
void htm_draw_vs_backdrop(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3) {
    // [Phase 1] Native full-color RGBA8 HD VS screen backdrop (fills full 16:9/4:3 viewport with zero 16-color CI4 banding).
    if (arg1 >= 13 && arg1 < 23) {
        const s32 picked = arcade_choice_picked_native();
        const s32 choice = (picked >= 10) ? picked : (arg1 - 13);
        const std::filesystem::path hd_bg = arcade_choice_hd_backdrop_path(choice);
        if (!hd_bg.empty()) {
            const s32 a_raw = (arg3 != 0) ? (arg2 - 0x280) : arg2;
            const float alpha = (a_raw <= 0) ? 0.0f : (a_raw >= 0xFF ? 1.0f : float(a_raw) / 255.0f);
            if (alpha > 0.005f) {
                arcade_hd::OverlayCmd c;
                c.path = hd_bg;
                c.alpha = alpha;
                c.flags = arcade_hd::FULL_VIEWPORT | arcade_hd::COVER_CROP;
                u32 g = *P<u32>(arg0.a);
                htm_emit_gfx(g, arcade_hd::G_EX_HD_OVERLAY, arcade_view_queue_hd_overlay(c));
                *P<u32>(arg0.a) = g;
            }
            return;
        }
    }
    u32 g = *P<u32>(arg0.a);
    u32 file_entry = nm::addr::vs_backdrop_files + (u32)(arg1 * 2);
    u16 base_file = *P<u16>(file_entry);
    s32 slot0 = native::wrs_vs_backdrop_tile_slot((s32)base_file, 0);
    if (slot0 == 0) {
        return;
    }

    htm_emit_gfx(g, 0xDE000000u, 0x000F3780u);
    htm_emit_gfx(g, 0xDE000000u, 0x00148E10u);
    htm_emit_gfx(g, 0xFD100000u, (u32)(slot0 - (s32)0x80000000u));
    htm_emit_gfx(g, 0xE8000000u, 0u);
    htm_emit_gfx(g, 0xF5000100u, 0x07000000u);
    htm_emit_gfx(g, 0xE6000000u, 0u);
    htm_emit_gfx(g, 0xF0000000u, 0x0703C000u);
    htm_emit_gfx(g, 0xE7000000u, 0u);

    s32 tile_addr = slot0 + 0x20;
    s32 tile_idx = 0;
    u32 y_hi = 0x00780000u;
    u32 y_lo = 0u;

    // Each tile with its own fade level.
    for (s32 row = 0; row < 8; row++) {
        u32 ya = y_lo >> 16;
        u32 yb = y_hi >> 16;
        s32 rec_base = tile_idx * 5;
        u32 x_hi = 0x01800000u;
        u32 x_lo = 0u;
        s32 col_off = 0;
        for (s32 col = 0; col < 5; col++) {
            s32 d = col_off + rec_base;
            s32 alpha = (arg3 != 0) ? ((arg2 + d) - 0x300) : (arg2 - d);
            if (alpha < 0) {
                alpha = 0;
            } else if (alpha >= 0x100) {
                alpha = 0xFF;
            }
            if (alpha != 0) {
                if (tile_idx != 0) {
                    u16 f0 = *P<u16>(file_entry);
                    tile_addr = nm_arg<s32>(native::wrs_vs_backdrop_tile_slot((s32)((u32)f0 + (u32)tile_idx), tile_idx));
                }
                if (tile_addr != 0) {
                    u32 xa = (x_lo >> 16) << 16;
                    u32 xb = (x_hi >> 16) << 16;
                    htm_emit_gfx(g, 0xFA000000u, (u32)(alpha & 0xFF));
                    htm_emit_gfx(g, 0xFD500000u, (u32)(tile_addr - (s32)0x80000000u));
                    htm_emit_gfx(g, 0xF5500000u, 0x07000000u);
                    htm_emit_gfx(g, 0xE6000000u, 0u);
                    htm_emit_gfx(g, 0xF3000000u, 0x071DF200u);
                    htm_emit_gfx(g, 0xE7000000u, 0u);
                    htm_emit_gfx(g, 0xF5400800u, 0u);
                    htm_emit_gfx(g, 0xF2000000u, 0x000FC074u);
                    htm_emit_gfx(g, 0x02180000u, ya | xa);
                    htm_emit_gfx(g, 0x02180002u, ya | xb);
                    htm_emit_gfx(g, 0x02180004u, yb | xa);
                    htm_emit_gfx(g, 0x02180006u, yb | xb);
                    htm_emit_gfx(g, 0x07000206u, 0x00000604u);
                    htm_emit_gfx(g, 0xE7000000u, 0u);
                }
            }
            x_hi += 0x01800000u;
            x_lo += 0x01800000u;
            col_off += 8;
            rec_base += 5;
            tile_idx++;
        }
        y_hi += 0x00780000u;
        y_lo += 0x00780000u;
    }

    *P<u32>(arg0.a) = g;
}

// Host-point mirror of qcs_draw_row_text_label_dl + hfs_draw_label_text_picture_dl.
static void htm_draw_row_text_label_pts_dl(u32& dl, const s16 pts[2][4], s32 text_id, s32 style, s32 wobble) {
    s32 text = native::story_card_text(text_id);
    s32 pic = native::tfs_menu_text_picture(text, style & 0xFFF0);
    if (pic != 0) {
        native::awa_load_shared_palette_dl(dl);
        s32 x0 = (s32)pts[0][0];
        s32 y0 = (s32)pts[0][1];
        s32 x1 = (s32)pts[1][0];
        s32 y1 = (s32)pts[1][1];
        s32 w = (s32)pts[1][2];
        if (w == 0) {
            w = (s32)pts[0][2];
        }
        if ((style & 0x8004) == 4) {
            w = (w * 0xE) / 24;
        }
        if (style & 1) {
            w = native::qcs_narrow_span_to_width_native(P<void>(static_cast<u32>(pic)), x0, x1, w);
        } else if (style & 2) {
            w = native::gta_narrow_span_to_width_right_native(P<void>(static_cast<u32>(pic)), x0, x1, w);
        }
        native::core_add_table_wobble_native(wobble, x0, x1, y0, y1);
        (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic)), x0, x1, y0, y1, 0, w);
    }
}

// func_8012412C (draw_option_row)
// Draws one row of the options / rules pages: the row frame, its label, and the choice
// boxes with the selected one highlighted.
void htm_draw_option_row(P<P<void>> display_list, P<void> row, s32 low_byte) {
    s16 pts_buf[2][4]{};
    u32 dl = *P<u32>(display_list.a);
    s32 row_idx = low_byte;
    s32 selected = 0x35;

    // Row frame.
    if (nm::view::MenuRowView(row).unlit() != 0 ||
        (nm::menu_screen() == 0x15 && nm::page_editable() == 0) ||
        row_idx == 7) {
        htm_emit_gfx(dl, 0xFA000000u, (u32)nm::view::MenuRowView(row).alpha());
    } else {
        s32 style_pts = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row.a).style()).points()).a);
        *P<u32>(display_list.a) = dl;
        native::maf_draw_pulsing_row_frame(display_list, (s32)row.a, style_pts);
        dl = *P<u32>(display_list.a);
        htm_emit_gfx(dl, 0xFA000000u, (u32)nm::view::MenuRowView(row).alpha() | 0x6FFF00u);
    }

    s32 wave_phase = (s32)nm::view::MenuRowView(row).wobble_phase();
    s32 wp3 = wave_phase - 3;
    s32 wp4 = wp3 - 1;
    s32 wx0 = -*P<s32>(nm::addr::wobble_table + (u32)((wave_phase & 0xF) * 4));
    s32 wx1 = *P<s32>(nm::addr::wobble_table + (u32)((wp3 & 0xF) * 4));
    s32 wy0 = -*P<s32>(nm::addr::wobble_table + (u32)((wp4 & 0xF) * 4));
    s32 wy1 = *P<s32>(nm::addr::wobble_table + (u32)(((wp4 - 3) & 0xF) * 4));

    htm_emit_gfx(dl, 0xFC5196A3u, 0x112CFE7Fu);

    if (row_idx == 7) {
        s32 pic = native::gta_load_menu_picture_block_dl(dl, 0x4582);
        s32 style_pts = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row.a).style()).points()).a);
        htm_draw_label_quad_dl(dl, style_pts, P<void>((u32)pic), wx0, wx1, wy0, wy1, 2, 0);
        htm_emit_gfx(dl, 0x07000206u, 0x604u);
    }
    if (nm::view::MenuRowView(row).unlit() == 0 && row_idx == 7) {
        htm_emit_gfx(dl, 0xFA000000u, (u32)nm::view::MenuRowView(row).alpha() | 0x6FFF00u);
    }

    {
        s32 style_pts = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row.a).style()).points()).a);
        s32 lbl_txt = (s32)*P<u16>(nm::addr::option_row_label_texts + (u32)(row_idx * 2));
        native::qcs_draw_row_text_label_dl(dl, (s32)row.a, style_pts, lbl_txt, 0x35, 0);
    }

    u32 choice_info = nm::addr::option_row_choice_texts + (u32)(row_idx * 0x14);
    s32 has_box = native::gta_load_menu_picture_block_dl(dl, 0x4582);
    if (nm::menu_screen() == 0x15) {
        row_idx = (s32)*P<s8>(nm::addr::rule_index_by_label + (u32)row_idx);
    }

    // Choice boxes.
    if (has_box != 0) {
        s16 count = nm::view::OptionChoiceInfoView(choice_info).count();
        for (s32 i = 0; i < (s32)count; i++) {
            s16 scr = nm::menu_screen();
            if (scr == 0x12) {
                selected = ((s32)*P<s8>(nm::addr::options_working_copy + (u32)row_idx) == i) ? 1 : 0;
            } else if (scr == 0x15) {
                selected = ((s32)*P<s8>(nm::addr::rule_choices + (u32)row_idx) == i) ? 1 : 0;
            }

            u32 col_w1 = (selected != 0)
                ? (u32)nm::view::MenuRowView(row).alpha()
                : ((u32)nm::view::MenuRowView(row).alpha() | (0x80000000u | 0x00808000u));
            htm_emit_gfx(dl, 0xFA000000u, col_w1);

            for (s32 j = 0; j < 2; j++) {
                u32 src = nm::view::OptionChoiceInfoView(choice_info).values() + (u32)(j * 8);
                f32 fx = (f32)nm::view::OptionChoiceQuadView(src).x1() + nm::view::OptionChoiceInfoView(choice_info).x() + nm::view::OptionChoiceInfoView(choice_info).y() * (f32)i;
                pts_buf[j][0] = (s16)(s32)fx;
                pts_buf[j][1] = (s16)nm::view::OptionChoiceQuadView(src).y1();
                pts_buf[j][2] = (s16)nm::view::OptionChoiceQuadView(src).w1();
                pts_buf[j][3] = (s16)nm::view::OptionChoiceQuadView(src).h1();
            }

            u32 pic_hdr = (u32)native::gta_load_menu_picture_block_dl(dl, 0x4582);
            s32 vtx0 = nm::menu_vertex_cursor();
            htm_emit_gfx(dl, 0xE3001001u, 0x8000u);
            s32 phys = native::os_virtual_to_physical(vtx0);
            htm_emit_gfx(dl, 0x01004008u, (u32)phys);

            s32 vtx1 = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vtx1 + 0x10;
            native::awa_fill_quad_vertices(vtx1, (s32)pts_buf[0][0] + wx0, (s32)pts_buf[0][1] + wy0, (s32)pts_buf[1][0] + wx1, static_cast<u16>((s32)pts_buf[1][1] + wy1), 0, 0, (s32)nm::view::PictureFileView(pic_hdr).width(), (s32)nm::view::PictureFileView(pic_hdr).height());
            nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;

            htm_emit_gfx(dl, 0x07000206u, 0x604u);

            for (s32 k = 0; k < 2; k++) {
                u32 src = nm::view::OptionChoiceInfoView(choice_info).values() + (u32)(k * 8);
                f32 fx = (f32)nm::view::OptionChoiceQuadView(src).x() + nm::view::OptionChoiceInfoView(choice_info).x() + nm::view::OptionChoiceInfoView(choice_info).y() * (f32)i;
                pts_buf[k][0] = (s16)(s32)fx;
                pts_buf[k][1] = (s16)nm::view::OptionChoiceQuadView(src).y();
                pts_buf[k][2] = (s16)nm::view::OptionChoiceQuadView(src).w();
                pts_buf[k][3] = (s16)nm::view::OptionChoiceQuadView(src).h();
            }

            s32 ch_txt = (s32)*P<u16>(nm::view::OptionChoiceInfoView(choice_info).text() + (u32)(i * 2));
            htm_draw_row_text_label_pts_dl(dl, pts_buf, ch_txt, 0x35, 0);
        }
    }

    *P<u32>(display_list.a) = dl;
}

// func_8010DC80 (build_fighting_style_rows)
// Lays out the rows of the fighting-style page: positions the visible rows and their
// choice widgets, shows the scroll arrow, and hides the rows that are off the page.
void htm_build_fighting_style_rows(s32 editor_state, s32 arg1, s32 arg2) {
    u8 row_lines[13];
    u8 row_counts[13];
    s32 first_wid[13];
    s32 row_widths[13];
    for (s32 i = 0; i < 13; i++) {
        row_lines[i] = *P<u8>(nm::addr::fighting_style_row_lines + (u32)i);
        row_counts[i] = *P<u8>(nm::addr::fighting_style_row_choice_counts + (u32)i);
        first_wid[i] = *P<s32>(nm::addr::fighting_style_row_first_choice_widgets + (u32)(i * 4));
        row_widths[i] = *P<s32>(nm::addr::fighting_style_row_choice_widths + (u32)(i * 4));
    }

    s32 start_row, end_row, hide_start, hide_end, y_slide, arrow_rot;
    if ((arg1 & 0xFF) == 0) {
        start_row = 0;
        end_row = 5;
        hide_start = 6;
        hide_end = 0xC;
        y_slide = -0x70;
        native::gwm_menu_widget_command(1, 0x39, 2, 0xA0, 0xC3, 0);
        arrow_rot = 0;
    } else {
        start_row = 6;
        end_row = 0xC;
        hide_start = 0;
        hide_end = 5;
        y_slide = 0x70;
        native::gwm_menu_widget_command(1, 0x39, 2, 0xA0, 0x59, 0);
        arrow_rot = 0xB4;
    }
    native::gwm_menu_widget_command(1, 0x39, 5, static_cast<s32>(arrow_rot), 0, 0);
    if (native::gwm_menu_widget_command(1, 0x39, 0x16, 0, 0, 0) == 0) {
        native::gwm_menu_widget_command(1, 0x39, 0x10, 0xA, 0, 0);
    }
    if ((arg2 & 0xFF) != 0) {
        y_slide = 0;
    }

    s32 y_cur = 0x64;
    if (end_row >= start_row) {
        f32 base_x = (f32)*P<s32>(nm::addr::fighting_style_base_x);
        // Visible rows.
        for (s32 r = start_row; r <= end_row; r++) {
            u32 lines = row_lines[r];
            f32 row_y = (f32)(s32)(y_cur + ((s32)lines - 1) * 6);
            native::gwm_menu_widget_command(1, r, 2, 0x3C, (s32)(row_y + (f32)y_slide), 0);
            native::gwm_widget_glide_to(1, r, 8, base_x, row_y, 0);

            s32 w = row_widths[r];
            s32 n_choices = (s32)row_counts[r];
            if (n_choices > 0) {
                s32 step_x = w + 2;
                s32 half_w = (w - 0x3E) >> 1;
                s32 cur_x = 0x4B;
                for (s32 i = 0; i < n_choices; i++) {
                    f32 cx, cy;
                    if (lines == 2u) {
                        cy = (f32)(y_cur + (i / 3) * 0xC);
                        cx = (f32)((i % 3) * step_x + 0x4B + 0x3C + half_w);
                    } else {
                        cx = (f32)(cur_x + 0x3C + half_w);
                        cy = (f32)y_cur;
                    }
                    native::gwm_menu_widget_command(1, static_cast<s32>(first_wid[r] + i), 2, (s32)cx, (s32)(cy + (f32)y_slide), 0);
                    native::gwm_widget_glide_to(1, static_cast<s32>(first_wid[r] + i), 8, cx, cy, 0);
                    cur_x += step_x;
                }
            }

            if (r != 0xC) {
                native::gwm_menu_widget_command(1, r, 8, -0x808081, 0, 2);
                s16 cur_val = nm::view::EditorStateView(editor_state).move_slot_at(r);
                native::gwm_menu_widget_command(1, static_cast<s32>(first_wid[r] + (s32)cur_val), 8, -1, 0, 0);
            }
            native::gwm_menu_widget_command(1, r, 0x10, 0xA, 0, 1);
            y_cur += (s32)(lines * 0xCu);
        }
    }

    // Hidden rows.
    for (s32 r = hide_start; r <= hide_end; r++) {
        native::gwm_menu_widget_command(1, r, 0xF, 5, 0, 1);
    }
    nm::page_input_delay() = 0xA;
}

// func_80106BEC (looks_from_gb_superstar)
// Converts a Game Boy Color import entry into editor looks: maps its three look codes to
// body parts and looks up its skin / hair / clothing colour codes in the import tables.
void htm_looks_from_gb_superstar(s32 looks, P<void> entry) {
    native::mem_zero_bytes(looks, 0x3F);
    const u32 lk = (u32)looks;
    nm::view::LooksView(lk).body_type() = 2;
    nm::view::LooksView(lk).photo() = 0x54;

    // Look codes to parts.
    switch (nm::view::GbSuperstarEntryView(entry).look_0()) {
    case 0:
        nm::view::LooksView(lk).face() = 0x6E;
        nm::view::LooksView(lk).hair() = 1;
        break;
    case 1:
        nm::view::LooksView(lk).head() = 1;
        nm::view::LooksView(lk).face() = 0x65;
        nm::view::LooksView(lk).facial_hair() = 0x15;
        break;
    case 2:
        nm::view::LooksView(lk).face() = 0x72;
        nm::view::LooksView(lk).hair() = 9;
        nm::view::LooksView(lk).front_hair() = 7;
        break;
    case 3:
        nm::view::LooksView(lk).head() = 1;
        nm::view::LooksView(lk).face() = 0x6A;
        nm::view::LooksView(lk).hair() = 0xF;
        nm::view::LooksView(lk).facial_hair() = 0xC;
        break;
    case 4:
        nm::view::LooksView(lk).face() = 0x58;
        nm::view::LooksView(lk).hair() = 3;
        nm::view::LooksView(lk).front_hair() = 0xC;
        break;
    case 5:
        nm::view::LooksView(lk).head() = 1;
        nm::view::LooksView(lk).face() = 0x63;
        nm::view::LooksView(lk).hair() = 2;
        nm::view::LooksView(lk).front_hair() = 0x25;
        nm::view::LooksView(lk).facial_hair() = 7;
        break;
    }

    switch (nm::view::GbSuperstarEntryView(entry).look_1()) {
    case 0:
        nm::view::LooksView(lk).left_elbow() = 1;
        nm::view::LooksView(lk).right_elbow() = 1;
        break;
    case 1:
        nm::view::LooksView(lk).gloves() = 2;
        nm::view::LooksView(lk).wrist() = 4;
        nm::view::LooksView(lk).upper_body() = 0x5C;
        break;
    case 2:
        nm::view::LooksView(lk).gloves() = 3;
        nm::view::LooksView(lk).upper_body() = 0x57;
        break;
    case 3:
        nm::view::LooksView(lk).wrist() = 1;
        nm::view::LooksView(lk).left_elbow() = 2;
        nm::view::LooksView(lk).right_elbow() = 2;
        nm::view::LooksView(lk).upper_body() = 0x5D;
        break;
    case 4:
        nm::view::LooksView(lk).wrist() = 1;
        nm::view::LooksView(lk).left_elbow() = 1;
        nm::view::LooksView(lk).right_elbow() = 1;
        nm::view::LooksView(lk).upper_body() = 0x5E;
        break;
    }

    switch (nm::view::GbSuperstarEntryView(entry).look_2()) {
    case 0:
        nm::view::LooksView(lk).ring_attire() = 0x21;
        nm::view::LooksView(lk).left_knee() = 1;
        nm::view::LooksView(lk).right_knee() = 1;
        nm::view::LooksView(lk).boots() = 0x10;
        break;
    case 1:
        nm::view::LooksView(lk).ring_attire() = 0xF;
        nm::view::LooksView(lk).left_knee() = 1;
        nm::view::LooksView(lk).right_knee() = 1;
        nm::view::LooksView(lk).boots() = 0x3E;
        break;
    case 2:
        nm::view::LooksView(lk).ring_attire() = 0x4F;
        nm::view::LooksView(lk).boots() = 0x2D;
        break;
    case 3:
        nm::view::LooksView(lk).ring_attire() = 0x73;
        nm::view::LooksView(lk).boots() = 0x22;
        break;
    case 4:
        nm::view::LooksView(lk).ring_attire() = 0x2C;
        nm::view::LooksView(lk).boots() = 0x3F;
        break;
    }

    u16 skin_code = (u16)((u32)nm::view::GbSuperstarEntryView(entry).look_3() | ((u32)nm::view::GbSuperstarEntryView(entry).look_4() << 8));
    // Colour codes.
    for (u32 i = 0; i < 3u; i++) {
        if (skin_code == *P<u16>(nm::addr::gb_import_skin_codes + i * 2u)) {
            nm::view::LooksView(lk).skin() = *P<u8>(nm::addr::gb_import_skin_tones + i);
            break;
        }
    }

    u16 hair_code = (u16)((u32)nm::view::GbSuperstarEntryView(entry).look_5() | ((u32)nm::view::GbSuperstarEntryView(entry).look_6() << 8));
    for (u32 i = 0; i < 8u; i++) {
        if (hair_code == *P<u16>(nm::addr::gb_import_colour_codes + i * 2u)) {
            u8 c = *P<u8>(nm::addr::gb_import_hair_colours + i);
            nm::view::LooksView(lk).hair_colour() = c;
            nm::view::LooksView(lk).front_hair_colour() = c;
            break;
        }
    }

    u16 upper_code = (u16)((u32)nm::view::GbSuperstarEntryView(entry).look_7() | ((u32)nm::view::GbSuperstarEntryView(entry).look_8() << 8));
    for (u32 i = 0; i < 8u; i++) {
        if (upper_code == *P<u16>(nm::addr::gb_import_colour_codes + i * 2u)) {
            u8 c = *P<u8>(nm::addr::gb_looks_colour_map + i);
            nm::view::LooksView(lk).upper_body_colour_1() = c;
            nm::view::LooksView(lk).left_elbow_colour() = c;
            nm::view::LooksView(lk).right_elbow_colour() = c;
            nm::view::LooksView(lk).gloves_colour() = c;
            nm::view::LooksView(lk).wrist_colour() = c;
            break;
        }
    }

    u16 lower_code = (u16)((u32)nm::view::GbSuperstarEntryView(entry).look_9() | ((u32)nm::view::GbSuperstarEntryView(entry).look_10() << 8));
    for (u32 i = 0; i < 8u; i++) {
        if (lower_code == *P<u16>(nm::addr::gb_import_colour_codes + i * 2u)) {
            u8 c = *P<u8>(nm::addr::gb_looks_colour_map + i);
            nm::view::LooksView(lk).ring_attire_colour_1() = c;
            nm::view::LooksView(lk).left_knee_colour() = c;
            nm::view::LooksView(lk).right_knee_colour() = c;
            nm::view::LooksView(lk).boots_colour_1() = c;
            break;
        }
    }
    nm::state::on_rdram_write_range(lk, 0x3Fu);
}

// func_8010783C (build_page_frame_widgets)
// Creates the widgets shared by every editor page: backdrop, frame pieces, title bar,
// streaks, the confirm dialog, button icons and labels; with `show` set they animate in.
void htm_build_page_frame_widgets(u32 show) {
    const u8 show_flag = (u8)show;

    // Backdrop and frame.
    native::cfg_make_backdrop_widget(0, 0, 0x4999, 0x4998);
    native::gwm_make_shaded_box_widget(0, 4, 0, 0x2C, 1, 1, (s32)nm::addr::page_frame_box_colours, -1, -1);
    native::gwm_widget_set_scale(0, 4, 0.0f, 0.0f, 0);

    native::cfg_make_picture_widget_own_size(0, 5, 0, 0x2C, 0x4A0E, 0x4A0D, 0);
    native::cfg_make_picture_widget_own_size(0, 6, 0, 0x2C, 0x4A0E, 0x4A0D, 0);
    native::cfg_make_picture_widget_own_size(0, 7, 0, 0x2C, 0x4A0E, 0x4A0D, 1);
    native::gwm_widget_set_scale(0, 5, 0.0f, 1.0f, 0);
    native::gwm_widget_set_scale(0, 6, 0.0f, 1.0f, 0);
    native::gwm_widget_set_scale(0, 7, 1.0f, 0.0f, 0);

    native::cfg_make_title_bar_widgets(0, 8, 9, 0xDC, 0x28, 0xF0, 0x14, 4, 0x204000FF, 0x4A0E, 0x4A0D);
    for (s32 id = 0xB; id < 0x11; id++) {
        native::gwm_make_shaded_box_widget(0, id, 0, 0, 0xA, 1, (s32)nm::addr::page_streak_colours, -1, -1);
    }
    for (s32 id = 0x11; id < 0x17; id++) {
        native::gwm_make_shaded_box_widget(0, id, 0, 0, 1, 0xA, (s32)nm::addr::page_streak_colours, -1, -1);
    }

    // Confirm dialog.
    native::gla_make_panel_widget(0, 0x3F, 0xA0, 0x78, 0xC8, 0x64, -1, -1, 0);
    native::gwm_make_text_widget(0, 0x46, 0x78, 0x98, 0xE, 0xC, (s32)nm::addr::text_yes, 5, -1, -1);
    native::gwm_make_text_widget(0, 0x47, 0xC8, 0x98, 0xE, 0xC, (s32)nm::addr::text_no, 5, -1, -1);
    native::gla_make_picture_widget(0, 0x48, 0x78, 0x98, 0x40, 0x10, 0x4A24, 0x4A23, 0x46, -1, 0);
    native::gla_make_picture_widget(0, 0x49, 0xC8, 0x98, 0x40, 0x10, 0x4A28, 0x4A27, 0x47, -1, 0);
    native::gwm_menu_widget_command(0, 0x3F, 0xA, -0x1388, 0, 0);
    native::gwm_menu_widget_command(0, 0x46, 0xA, -0x1B58, 0, 0);
    native::gwm_menu_widget_command(0, 0x47, 0xA, -0x1B58, 0, 0);
    native::gwm_menu_widget_command(0, 0x48, 0xA, -0x1770, 0, 0);
    native::gwm_menu_widget_command(0, 0x49, 0xA, -0x1770, 0, 0);

    // Button icons and labels.
    native::gla_make_picture_widget(0, 0x29, 0, 0, 0x10, 0x10, 0x49E4, 0x49E3, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x2A, 0, 0, 0x10, 0x10, 0x49E6, 0x49E5, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x2B, 0, 0, 0x10, 0x10, 0x49F0, 0x49EF, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x2C, 0, 0, 0x10, 0x10, 0x49F4, 0x49F3, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x2D, 0, 0, 0x10, 0x10, 0x49EC, 0x49EB, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x2E, 0, 0, 0x10, 0x10, 0x49EE, 0x49ED, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x2F, 0, 0, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x32, 0, 0, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x30, 0, 0, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);
    native::gla_make_picture_widget(0, 0x31, 0, 0, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);
    native::gwm_menu_widget_command(0, 0x32, 5, 0x5A, 0, 0);
    native::gwm_menu_widget_command(0, 0x30, 5, 0xB4, 0, 0);
    native::gwm_menu_widget_command(0, 0x31, 5, 0x10E, 0, 0);

    native::gwm_make_text_widget(0, 0x33, 0, 0, 8, 0x10, (s32)nm::addr::page_frame_label_a, 5, -1, -1);
    native::gwm_make_text_widget(0, 0x34, 0, 0, 8, 0x10, (s32)nm::addr::rom_label_preview, 5, -1, -1);
    native::gwm_make_text_widget(0, 0x4C, 0, 0, 8, 0x10, (s32)nm::addr::page_frame_label_b, 5, -1, -1);
    native::gla_make_picture_widget(0, 0x37, 0x46, 0x1C, 0x60, 0x20, 0x4A30, 0x4A2F, -1, -1, 0);
    native::gwm_make_text_widget(0, 0x4A, 0x10E, 0x24, 8, 0x10, (s32)nm::addr::page_frame_label_c, 5, -1, -1);
    native::gwm_menu_widget_command(0, 0x4A, 0x25, 1, 0, 0);

    s32 x = 0xAB;
    s32 w = 0x60;
    s32 pic = 0x4A38;
    s32 pal = 0x4A37;
    s32 kind = nm::view::EditorStateView(nm::addr::editor_scratch_buf).edit_kind();
    if (kind == 6) {
        x = 0x9B;
        w = 0x40;
        pic = 0x4A2C;
        pal = 0x4A2B;
    } else if (kind == 7 || kind == 8) {
        x = 0x9B;
        w = 0x40;
        pic = 0x4A06;
        pal = 0x4A05;
    }
    native::gla_make_picture_widget(0, 0x38, x, 0x1E, w, 0x10, pic, pal, -1, -1, 0);

    // Show or keep hidden.
    if (show_flag != 0) {
        native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0, 0, 0, 0x64, 0);
        native::gwm_menu_widget_command(0, 4, 0, 0, 0, 0);
        native::gwm_menu_widget_command(0, 5, 0, 0, -0x64, 0);
        native::gwm_menu_widget_command(0, 6, 0, 0, -0x64, 0);
        native::gwm_menu_widget_command(0, 7, 0, 0, -0x64, 0);
        native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);

        native::gwm_menu_widget_command(0, 4, 2, 0, 0x2C, 0);
        native::gwm_menu_widget_command(0, 5, 2, 0, 0x2A, 0);
        native::gwm_menu_widget_command(0, 6, 2, 0, 0xF2, 0);
        native::gwm_menu_widget_command(0, 7, 2, 0x8C, 0x2A, 0);

        native::gwm_widget_set_scale(0, 4, 140.0f, 200.0f, 0);
        native::gwm_widget_set_scale(0, 5, 140.0f, 1.0f, 0);
        native::gwm_widget_set_scale(0, 6, 140.0f, 1.0f, 0);
        native::gwm_widget_set_scale(0, 7, 1.0f, 200.0f, 0);

        native::gwm_menu_widget_command(0, 0x37, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x37, 0, 0, -0xC8, 0);
    } else {
        native::gwm_menu_widget_command(0, 0, 0, 0, 0x64, 0);
        native::gwm_menu_widget_command(0, 5, 0xA, -0x64, 0, 0);
        native::gwm_menu_widget_command(0, 6, 0xA, -0x64, 0, 0);
        native::gwm_menu_widget_command(0, 7, 0xA, -0x64, 0, 0);
        native::gwm_menu_widget_command(0, 8, 0xA, -0x64, 0, 1);
    }
}

// func_80032E30 (al_fx_pull)
// Standard-library reverb pull: same processing as htm_n_al_fx_pull for the non-N audio
// path. Returns the advanced command pointer.
s32 htm_al_fx_pull_host(P<void> fx, s16& outp, s32 count, s32 offset, s32 commands) {
    u32 source = static_cast<u32>(P<void>(nm::view::ALFxView(fx).source()).a);
    u32 fn = static_cast<u32>(nm::view::ALFilterView(source).handler());

    u32 acmd = static_cast<u32>(native::dispatch_al_filter_pull_host(fn, P<void>(source), outp, count, offset, commands));

    s32 count2 = count * 2;
    htm_emit_gfx(acmd, 0x08000000u, (u32)(count2 & 0xFFFF));
    htm_emit_gfx(acmd, 0x0C00DA83u, 0x06C006C0u);
    htm_emit_gfx(acmd, 0x0C005A82u, 0x080006C0u);

    s32 fx_in = nm::view::ALFxView(fx).input();
    acmd = (u32)static_cast<s32>(native::ssd_fx_save_buffer(P<void>((s32)fx.a), fx_in, 0x6C0, count, (s32)acmd).a);
    htm_emit_gfx(acmd, 0x02000800u, (u32)count2);

    s32 buf_a = 0;
    s32 buf_b = 0x140;
    s32 prev_out = 0;
    u16 sec_idx = 0;

    // Each section.
    if ((s32)nm::view::ALFxView(fx).section_count() > 0) {
        do {
            u32 sec = static_cast<u32>(nm::view::ALFxView(fx).sections()) + (u32)((s32)(s16)sec_idx * 0x28);
            s32 cur_in = nm::view::ALFxView(fx).input();
            s32 in_pos = cur_in - nm::view::ALDelayView(sec).input() * 2;
            s32 out_pos = cur_in - nm::view::ALDelayView(sec).output() * 2;
            if (in_pos == prev_out) {
                s32 tmp = buf_b;
                buf_b = buf_a;
                buf_a = tmp;
            } else {
                acmd = (u32)nm_arg<s32>(native::ama_fx_load_buffer(P<void>((s32)fx.a), in_pos, (s32)(s16)buf_a, count, (s32)acmd));
            }

            s32 bb = (s32)(s16)buf_b;
            acmd = (u32)static_cast<s32>(native::agm_fx_load_output_buffer(P<void>((s32)fx.a), (s32)sec, bb, count, (s32)acmd).a);

            s16 ff = nm::view::ALDelayView(sec).fbcoef();
            if (ff != 0) {
                htm_emit_gfx(acmd, ((u32)(u16)ff) | 0x0C000000u, ((u32)buf_a << 16) | ((u32)bb & 0xFFFFu));
                if (static_cast<s32>(static_cast<P<void>>(nm::view::ALDelayView(sec).rs()).a) == 0 && static_cast<s32>(static_cast<P<void>>(nm::view::ALDelayView(sec).lp()).a) == 0) {
                    acmd = (u32)nm_arg<s32>(native::ssd_fx_save_buffer(P<void>((s32)fx.a), out_pos, bb, count, (s32)acmd));
                }
            }

            s16 fb = nm::view::ALDelayView(sec).ffcoef();
            if (fb != 0) {
                s32 ba = (s32)(s16)buf_a;
                htm_emit_gfx(acmd, ((u32)(u16)fb) | 0x0C000000u, ((u32)buf_b << 16) | ((u32)ba & 0xFFFFu));
                acmd = (u32)nm_arg<s32>(native::ssd_fx_save_buffer(P<void>((s32)fx.a), in_pos, ba, count, (s32)acmd));
            }

            s32 lp = static_cast<s32>(static_cast<P<void>>(nm::view::ALDelayView(sec).lp()).a);
            if (lp != 0) {
                acmd = (u32)nm_arg<s32>(native::gta_fx_filter_buffer(lp, (s32)(s16)buf_b, count, (s32)acmd));
            }

            if (static_cast<s32>(static_cast<P<void>>(nm::view::ALDelayView(sec).rs()).a) == 0) {
                acmd = (u32)nm_arg<s32>(native::ssd_fx_save_buffer(P<void>((s32)fx.a), out_pos, (s32)(s16)buf_b, count, (s32)acmd));
            }

            s16 gain = nm::view::ALDelayView(sec).gain();
            if (gain != 0) {
                htm_emit_gfx(acmd, ((u32)(u16)gain) | 0x0C000000u, ((u32)buf_b << 16) | 0x800u);
            }

            prev_out = nm::view::ALFxView(fx).input() + nm::view::ALDelayView(sec).output() * 2;
            sec_idx++;
        } while ((s32)(s16)sec_idx < (s32)nm::view::ALFxView(fx).section_count());
    }

    s32 cur_in2 = nm::view::ALFxView(fx).input();
    s32 len2 = nm::view::ALFxView(fx).length() * 2;
    u32 base = nm::view::ALFxView(fx).base();
    s32 next_in = cur_in2 + count2;
    nm::view::ALFxView(fx).input() = next_in;
    if ((u32)(base + (u32)len2) < (u32)next_in) {
        nm::view::ALFxView(fx).input() = next_in - len2;
    }

    nm::view::GfxView(acmd).w0() = 0x0A000800;
    nm::view::GfxView(acmd).w1() = (count2 & 0xFFFF) | 0x06C00000;
    return static_cast<s32>(acmd + 8u);
}

s32 htm_al_fx_pull(recomp_context* ctx, P<void> fx, s32 count, s32 commands) {
    u32 outp_addr = static_cast<u32>(ctx->r5);
    s32 offset = static_cast<s32>(ctx->r7);
    s16 outp = (outp_addr != 0u) ? *P<s16>(outp_addr) : 0;
    s32 res = htm_al_fx_pull_host(fx, outp, count, offset, commands);
    if (outp_addr != 0u) {
        *P<s16>(outp_addr) = outp;
    }
    return res;
}

} // namespace native
