// native_rom_goto_combat_editor.cpp -- Clean native C++ combat states, AI planners,
// editor/menu/card/gallery/intro handlers, audio channel scripting, and pak/device I/O
// (Batch 97: 80 functions, prefix: gce_).
// Main groups: wrestler state handlers (strikes, grapples, ladders, pins, dives), computer-player
// planners and target choosers, match setup and the match main loop, camera shots, editor and
// menu page handlers, scene/intro script runners, sound channel scripts, and Controller Pak /
// GB Pak / device manager I/O. Small register and arithmetic helpers come first.

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_story_rt.h"
#include "native_rom_direct.h"
#include "native_caw.h"
#include "../arcade_sfx.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"
#include "native_roster.h"
#include "native_weapons.h"
#include "native_hiac.h"
#include "../crowd_brawl_layout.h"

namespace ent {
bool in_full_arena_frame();
bool story_stage_is_pending();
}

namespace native {
bool walls_segment_hits_ringside(nm::Vec3f ray_start, nm::Vec3f ray_end);
}

extern "C" {
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void rw_cam_sel_a0(uint8_t* rdram, recomp_context* ctx);
void rw_contacts_s0(uint8_t* rdram, recomp_context* ctx);
void rw_prop_append(uint8_t* rdram, recomp_context* ctx);

void func_800DBA88(uint8_t* rdram, recomp_context* ctx); // winner_song
void func_800EBD2C(uint8_t* rdram, recomp_context* ctx); // fill_contact_list
void func_800EC484(uint8_t* rdram, recomp_context* ctx); // turn_to_nearest_wrestler
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
void func_80111158(uint8_t* rdram, recomp_context* ctx); // run_menus_main_loop
void func_8011241C(uint8_t* rdram, recomp_context* ctx); // compute_down_time
void func_80114514(uint8_t* rdram, recomp_context* ctx); // run_match_step
void func_80116130(uint8_t* rdram, recomp_context* ctx); // camera_slot_mask
void func_8012ED0C(uint8_t* rdram, recomp_context* ctx); // length_xz
void func_80132430(uint8_t* rdram, recomp_context* ctx); // set_bracket_pick_controllers
void func_80136784(uint8_t* rdram, recomp_context* ctx); // set_up_match_from_picks
void func_80136CC8(uint8_t* rdram, recomp_context* ctx); // build_match_records
}


namespace native {

namespace {
// RAII guard that restores a general-purpose register to its entry value on scope exit.
struct GceGprGuard {
    gpr& reg;
    gpr saved;
    explicit GceGprGuard(gpr& r) : reg(r), saved(r) {}
    ~GceGprGuard() { reg = saved; }
};

// RAII guard that restores one 32-bit float register word on scope exit.
struct GceFprWordGuard {
    uint32_t& bits;
    uint32_t saved;
    explicit GceFprWordGuard(uint32_t& b) : bits(b), saved(b) {}
    ~GceFprWordGuard() { bits = saved; }
};

// Stores a value into a general-purpose register, sign-extended from 32 bits as the MIPS ABI
// expects (pointers contribute their address; floats are rejected at compile time).
template <class T>
inline void gce_set_gpr(gpr& r, T value) {
    auto v = lift_plain(value);
    static_assert(!std::is_floating_point_v<decltype(v)>, "float into gpr");
    u32 word;
    if constexpr (std::is_class_v<decltype(v)>) {
        word = v.a;
    } else {
        word = (u32)v;
    }
    r = (gpr)(int64_t)(s32)word;
}

// Stores a float's raw bits into a float register word.
inline void gce_set_f32(uint32_t& bits, f32 v) {
    std::memcpy(&bits, &v, 4);
}

// Stores a double's raw bits into a float register pair (low and high words).
inline void gce_set_f64(fpr& pair, f64 v) {
    uint64_t bits;
    std::memcpy(&bits, &v, 8);
    pair.u32l = (uint32_t)bits;
    pair.u32h = (uint32_t)(bits >> 32);
}

// Host-buffer mirror of gwm_make_path_widget: builds a multi-segment path widget from
// host-side (x, y) point pairs and RGBA colour words.
void gce_make_path_widget_host(s32 pool, s32 index, s32 count, const s32* points, const u32* colours, s32 thickness, s32 parent, s32 after) {
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    if (parent != -1) {
        s32 w2 = native::pmc_menu_widget_pointer(pool, parent);
        if (w2 == 0) {
            return;
        }
        native::menu_add_widget_child(w2, widget);
    } else if (after != parent) {
        s32 w3 = native::pmc_menu_widget_pointer(pool, after);
        if (w3 == 0) {
            return;
        }
        native::menu_append_widget_sibling(w3, widget);
    }

    u32 uw = (u32)widget;
    u32 draw_obj = static_cast<u32>(P<void>(nm::view::WidgetView(uw).draw_object()).a);
    nm::view::WidgetView(uw).mode() = (s8)0x80;
    nm::view::WidgetView(uw).effects() = 0;
    if (draw_obj != 0u) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;
    }
    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(uw).display_list()).a);
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    s32 last_voff = (count * 4) - 4;
    if (nm::view::WidgetView(uw).vertex_count() < last_voff) {
        s32 verts = nm::view::WidgetView(uw).vertices();
        if (verts != 0) {
            native::mem_heap_free(verts);
            nm::view::WidgetView(uw).vertices() = 0;
        }
        nm::view::WidgetView(uw).vertex_count() = (s8)last_voff;
        nm::view::WidgetView(uw).vertices() = native::mem_heap_alloc((s32)(last_voff << 24) >> 20);
    }

    nm::view::WidgetView(uw).scale_x() = 1.0f;
    s32 scale_x = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).scale_x()));
    nm::view::WidgetView(uw).unknown_21() = 1;
    nm::view::WidgetView(uw).x() = 0.0f;
    nm::view::WidgetView(uw).y() = 0.0f;
    nm::view::WidgetView(uw).angle() = 0.0f;
    nm::view::WidgetView(uw).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(uw).x(), nm::view::WidgetView(uw).y(), nm::view::WidgetView(uw).angle(), nm_arg<f32>(scale_x), nm::view::WidgetView(uw).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    u32 vertex = (u32)nm::view::WidgetView(uw).vertices();
    if (last_voff > 0) {
        s32 seg = 0;
        s32 offset = 0;
        do {
            s32 x0 = points[seg * 2];
            s32 y0 = points[seg * 2 + 1];
            s32 x1 = points[seg * 2 + 2];
            s32 y1 = points[seg * 2 + 3];
            u32 col0 = colours[seg];
            u32 col1 = colours[seg + 1];
            offset += 4;
            f32 ang = native::math_atan2f((f32)(y1 - y0), (f32)(x1 - x0));
            f32 s = native::math_sinf(ang);
            f32 thick = (f32)thickness;
            f32 side_x = (-s * thick) + 0.9f;
            f32 c = native::math_cosf(ang);
            f32 side_y = (c * thick) + 0.9f;

            auto write_vtx = [](u32 vaddr, s16 vx, s16 vy, u32 col_rga, u32 col_b) {
                nm::view::VertexView(vaddr).x() = vx;
                nm::view::VertexView(vaddr).y() = vy;
                nm::view::VertexView(vaddr).z() = 0;
                nm::view::VertexView(vaddr).flag() = 0;
                nm::view::VertexView(vaddr).s() = 0;
                nm::view::VertexView(vaddr).t() = 0;
                nm::view::VertexView(vaddr).r() = (s8)((col_rga & 0xFF0000u) >> 16);
                nm::view::VertexView(vaddr).g() = (s8)((col_rga >> 8) & 0xFFu);
                nm::view::VertexView(vaddr).b() = (s8)(col_b & 0xFFu);
                nm::view::VertexView(vaddr).a_() = (s8)((col_rga & 0xFF000000u) >> 24);
            };

            write_vtx(vertex + 0x00u, (s16)x0, (s16)y0, col0, col0);
            write_vtx(vertex + 0x10u, (s16)LIFT_TRUNC_W_S((f32)x0 + side_x), (s16)LIFT_TRUNC_W_S((f32)y0 + side_y), col0, col0);
            write_vtx(vertex + 0x20u, (s16)x1, (s16)y1, col1, col0);
            write_vtx(vertex + 0x30u, (s16)LIFT_TRUNC_W_S((f32)x1 + side_x), (s16)LIFT_TRUNC_W_S((f32)y1 + side_y), col1, col0);

            vertex += 0x40u;
            seg += 1;
        } while (offset < last_voff);
    }

    u32 dl2 = static_cast<u32>(P<void>(nm::view::WidgetView(uw).display_list()).a);
    nm::view::GfxView(dl2)[0].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(dl2)[0].w1() = 0;
    nm::view::GfxView(dl2)[1].w0() = (s32)0xFCFFFFFFu;
    nm::view::GfxView(dl2)[1].w1() = (s32)0xFFFE793Cu;
    nm::view::GfxView(dl2)[2].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(dl2)[2].w1() = 0x504240;
    nm::view::GfxView(dl2)[3].w0() = ((last_voff & 0xFF) << 12) | ((last_voff & 0x7F) * 2) | 0x01000000;
    nm::view::GfxView(dl2)[3].w1() = native::os_virtual_to_physical(nm::view::WidgetView(uw).vertices());

    u32 gfx = dl2 + 0x20u;
    if (last_voff > 0) {
        s32 qv = 0;
        bool more;
        do {
            s32 vb = ((qv + 1) * 2) & 0xFF;
            s32 vc = ((qv + 2) * 2) & 0xFF;
            s32 vd = ((qv + 3) << 9) & 0xFE00;
            nm::view::GfxView(gfx)[0].w0() = (((qv * 2) & 0xFF) << 16) | (vb << 8) | vc | 0x06000000;
            nm::view::GfxView(gfx)[0].w1() = (vb << 16) | vd | vc;
            gfx += 8u;
            s32 next_qv = qv + 4;
            more = (next_qv < last_voff);
            if (more) {
                nm::view::GfxView(gfx)[0].w0() = (vc << 16) | vd | (((qv + 5) * 2) & 0xFF) | 0x05000000;
                nm::view::GfxView(gfx)[0].w1() = 0;
                gfx += 8u;
            }
            qv = next_qv;
        } while (more);
    }

    nm::view::GfxView(gfx)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xDF000000u;
    nm::view::GfxView(gfx)[1].w1() = 0;
}

// Host-output mirror of gea_mall_item_entry for preview fields (kind, value_a, value_b).
u32 gce_mall_item_preview_fields_host(s32 file, s32 item, u8& out_kind, s16& out_value_a, s16& out_value_b) {
    u32 data = (u32)native::qcs_load_page_text_file((s32)(s16)file);
    u32 count = (u32)nm::view::DataTableHeaderView(data).count_byte();
    u32 p = data + 9u;
    if (item >= 0 && item < (s32)count) {
        for (s32 skip = 0; skip < item; ++skip) {
            p += 0xAu;
            while (*P<u8>(p++) != 0u) {}
            while (*P<u8>(p++) != 0u) {}
        }
        out_kind = nm::view::PackedMoveBytesView(p).b5();
        out_value_a = (s16)(((u32)nm::view::PackedMoveBytesView(p).b6() << 8) | (u32)nm::view::PackedMoveBytesView(p).b7());
        out_value_b = (s16)(((u32)nm::view::PackedMoveBytesView(p).b8() << 8) | (u32)nm::view::PackedMoveBytesView(p).b9());
    }
    return count;
}

// Upper 16 bits of an address, rounded for a signed low half (the MIPS %hi value).
constexpr u32 gce_hi(u32 addr) {
    return (addr + 0x8000u) & 0xFFFF0000u;
}

// Signed division matching the original hardware's result for a zero divisor (1 or -1) instead of trapping.
inline s32 gce_safe_div(s32 a, s32 b) {
    if (b == 0) {
        return (a < 0) ? 1 : -1;
    }
    return (s32)((s64)a / (s64)b);
}

// Signed remainder that returns the dividend when the divisor is zero.
inline s32 gce_safe_rem(s32 a, s32 b) {
    if (b == 0) {
        return a;
    }
    return (s32)((s64)a % (s64)b);
}
} // namespace

// func_8003DD90 (printf_put_field)
// printf back end: fetches the argument for one conversion specifier from the argument list
// (honouring the h / l / L qualifier), works out the sign or prefix from the flags, and hands the
// value to the integer, floating-point, pointer, string or %n handler for that conversion.
void gce_printf_put_field(P<void> field, s32 args, s32 code, s32 buffer) {
    s32 code_offset = (s32)(s8)(code - 0x25);
    nm::view::PftView(field).nz2() = 0;
    nm::view::PftView(field).n2() = 0;
    nm::view::PftView(field).nz1() = 0;
    nm::view::PftView(field).n1() = 0;
    nm::view::PftView(field).nz0() = 0;
    nm::view::PftView(field).n0() = 0;

    switch (code_offset) {
    // Character conversion: store the argument as a single character.
    case 0x3E: {
        s32 n0 = nm::view::PftView(field).n0();
        nm::view::PftView(field).n0() = n0 + 1;
        s32 ap = (*P<s32>(args) + 3) & ~3;
        *P<s32>(args) = ap + 4;
        *P<s8>(buffer + n0) = (s8)*P<s32>(ap);
        return;
    }
    // Signed integer conversions: fetch by size, then choose the '-', '+' or space prefix.
    case 0x3F:
    case 0x44: {
        s32 qualifier = nm::view::PftView(field).qualifier();
        s32 val_hi;
        s32 val_lo;
        if (qualifier != 0x6C && qualifier == 0x4C) {
            s32 ap = (*P<s32>(args) + 7) & ~7;
            *P<s32>(args) = ap + 8;
            val_lo = nm::view::PairWordView(ap).second();
            val_hi = *P<s32>(ap);
        } else {
            s32 ap = (*P<s32>(args) + 3) & ~3;
            *P<s32>(args) = ap + 4;
            s32 v = *P<s32>(ap);
            val_lo = v;
            val_hi = v >> 31;
        }
        nm::view::PftView(field).value() = val_hi;
        nm::view::PftView(field).value_low() = val_lo;
        if (nm::view::PftView(field).qualifier() == 0x68) {
            s32 lo = nm::view::PftView(field).value_low();
            nm::view::PftView(field).value() = (s32)(s16)lo >> 31;
            nm::view::PftView(field).value_low() = (s32)(s16)lo;
        }
        if (nm::view::PftView(field).value() < 0) {
            s32 n0 = nm::view::PftView(field).n0();
            nm::view::PftView(field).n0() = n0 + 1;
            *P<s8>(buffer + n0) = 0x2D;
        } else {
            s32 flags = nm::view::PftView(field).flags();
            if ((flags & 2) != 0) {
                s32 n0 = nm::view::PftView(field).n0();
                nm::view::PftView(field).n0() = n0 + 1;
                *P<s8>(buffer + n0) = 0x2B;
            } else if ((flags & 1) != 0) {
                s32 n0 = nm::view::PftView(field).n0();
                nm::view::PftView(field).n0() = n0 + 1;
                *P<s8>(buffer + n0) = 0x20;
            }
        }
        nm::view::PftView(field).s() = buffer + nm::view::PftView(field).n0();
        native::rom_printf_integer_to_text(static_cast<u32>((s32)field), static_cast<s8>((s32)(s8)code));
        return;
    }
    // Unsigned, octal and hex conversions: fetch by size; the alternate-form flag adds the 0x prefix.
    case 0x33:
    case 0x4A:
    case 0x50:
    case 0x53: {
        s32 qualifier = nm::view::PftView(field).qualifier();
        s32 val_hi;
        s32 val_lo;
        if (qualifier != 0x6C && qualifier == 0x4C) {
            s32 ap = (*P<s32>(args) + 7) & ~7;
            *P<s32>(args) = ap + 8;
            val_lo = nm::view::PairWordView(ap).second();
            val_hi = *P<s32>(ap);
        } else {
            s32 ap = (*P<s32>(args) + 3) & ~3;
            *P<s32>(args) = ap + 4;
            s32 v = *P<s32>(ap);
            val_lo = v;
            val_hi = v >> 31;
        }
        nm::view::PftView(field).value() = val_hi;
        nm::view::PftView(field).value_low() = val_lo;
        s32 qual2 = nm::view::PftView(field).qualifier();
        if (qual2 == 0x68) {
            u32 lo16 = nm::view::PftView(field).word_6();
            nm::view::PftView(field).value() = 0;
            nm::view::PftView(field).value_low() = (s32)lo16;
        } else if (qual2 == 0) {
            u32 lo32 = (u32)nm::view::PftView(field).value_low();
            nm::view::PftView(field).value() = 0;
            nm::view::PftView(field).value_low() = (s32)lo32;
        }
        if ((nm::view::PftView(field).flags() & 8) != 0) {
            s32 n0 = nm::view::PftView(field).n0();
            nm::view::PftView(field).n0() = n0 + 1;
            *P<s8>(buffer + n0) = 0x30;
            s32 c = (s32)(s8)code;
            if (c == 0x78 || c == 0x58) {
                s32 n0_2 = nm::view::PftView(field).n0();
                nm::view::PftView(field).n0() = n0_2 + 1;
                *P<s8>(buffer + n0_2) = (s8)code;
            }
        }
        nm::view::PftView(field).s() = buffer + nm::view::PftView(field).n0();
        native::rom_printf_integer_to_text(static_cast<u32>((s32)field), static_cast<s8>((s32)(s8)code));
        return;
    }
    // Floating-point conversions: fetch the double and choose its sign prefix.
    case 0x20:
    case 0x22:
    case 0x40:
    case 0x41:
    case 0x42: {
        s32 ap = (*P<s32>(args) + 7) & ~7;
        *P<s32>(args) = ap + 8;
        *P<f64>(field + nm::field::Pft::value) = *P<f64>(ap);
        if ((*P<u16>(field + nm::field::Pft::value) & 0x8000u) != 0) {
            s32 n0 = nm::view::PftView(field).n0();
            nm::view::PftView(field).n0() = n0 + 1;
            *P<s8>(buffer + n0) = 0x2D;
        } else {
            s32 flags = nm::view::PftView(field).flags();
            if ((flags & 2) != 0) {
                s32 n0 = nm::view::PftView(field).n0();
                nm::view::PftView(field).n0() = n0 + 1;
                *P<s8>(buffer + n0) = 0x2B;
            } else if ((flags & 1) != 0) {
                s32 n0 = nm::view::PftView(field).n0();
                nm::view::PftView(field).n0() = n0 + 1;
                *P<s8>(buffer + n0) = 0x20;
            }
        }
        nm::view::PftView(field).s() = buffer + nm::view::PftView(field).n0();
        native::gwm_format_double_for_printf((s32)field, (s32)(s8)code);
        return;
    }
    // %n: store the number of characters written so far, sized by the qualifier.
    case 0x49: {
        s32 qualifier = nm::view::PftView(field).qualifier();
        if (qualifier == 0x68) {
            s32 ap = (*P<s32>(args) + 3) & ~3;
            *P<s32>(args) = ap + 4;
            P<s16> dst = *P<P<s16>>(ap);
            *dst = (s16)nm::view::PftView(field).nchar();
            return;
        }
        if (qualifier != 0x6C && qualifier == 0x4C) {
            s32 ap = (*P<s32>(args) + 3) & ~3;
            *P<s32>(args) = ap + 4;
            s32 nchar = nm::view::PftView(field).nchar();
            P<void> dst = *P<P<void>>(ap);
            nm::view::Span2iView(dst).start() = 0;
            nm::view::Span2iView(dst).end() = nchar;
            return;
        }
        s32 ap = (*P<s32>(args) + 3) & ~3;
        *P<s32>(args) = ap + 4;
        P<s32> dst = *P<P<s32>>(ap);
        *dst = nm::view::PftView(field).nchar();
        return;
    }
    // Pointer conversion: printed as hex.
    case 0x4B: {
        s32 ap = (*P<s32>(args) + 3) & ~3;
        *P<s32>(args) = ap + 4;
        s32 val = *P<s32>(ap);
        s32 n0 = nm::view::PftView(field).n0();
        nm::view::PftView(field).value() = val >> 31;
        nm::view::PftView(field).value_low() = val;
        nm::view::PftView(field).s() = buffer + n0;
        native::rom_printf_integer_to_text(static_cast<u32>((s32)field), (s8)0x78);
        return;
    }
    // String conversion: length is limited by the precision when one is given.
    case 0x4E: {
        s32 ap = (*P<s32>(args) + 3) & ~3;
        *P<s32>(args) = ap + 4;
        s32 str = *P<s32>(ap);
        nm::view::PftView(field).s() = str;
        s32 len = native::str_length(str);
        s32 prec = nm::view::PftView(field).precision();
        nm::view::PftView(field).n1() = len;
        if (prec >= 0 && prec < len) {
            nm::view::PftView(field).n1() = prec;
        }
        return;
    }
    case 0x0: {
        s32 n0 = nm::view::PftView(field).n0();
        nm::view::PftView(field).n0() = n0 + 1;
        *P<s8>(buffer + n0) = 0x25;
        return;
    }
    default: {
        s32 n0 = nm::view::PftView(field).n0();
        nm::view::PftView(field).n0() = n0 + 1;
        *P<s8>(buffer + n0) = (s8)code;
        break;
    }
    }
}

// func_800ED958 (story_condition_holds)
// Tests one story branch condition (a single-bit or small code in 'bits') against the last
// match: winning side, match length, the scene choice made, result and event bits, where the match
// finished and whether the championship chart is complete. Returns -1 when it holds, 1 otherwise.
s32 gce_story_condition_holds(u32 bits, s32 rating) {
    switch (bits) {
    case 1u:
        return (native::tfs_story_tag_side_code(rating) == 1) ? -1 : 1;
    case 2u:
        return (native::tfs_story_tag_side_code(rating) == 2) ? -1 : 1;
    case 4u:
        return (native::tfs_story_tag_side_code(rating) != 2) ? -1 : 1;
    case 5u:
        return (native::wrs_swap_one_two_unless_participant_in_slot_0(rating) != 2) ? -1 : 1;
    case 6u: {
        s32 swapped = native::wrs_swap_one_two_unless_participant_in_slot_0(rating);
        if (swapped == 2 && (nm::match_result_bits() & 0xA0000) != 0) {
            return -1;
        }
        return 1;
    }
    // Match length and scene-choice conditions.
    case 0x1000u:
        return (nm::last_match_minutes() < 3u) ? -1 : 1;
    case 0x2000u:
        return (nm::last_match_minutes() < 5u) ? -1 : 1;
    case 0x10000u:
        return (nm::scene_choice() == 0u) ? -1 : 1;
    case 0x20000u:
        return (nm::scene_choice() == 1u) ? -1 : 1;
    case 0x30000u:
        return (nm::scene_choice() == 2u) ? -1 : 1;
    case 0x40000u:
        return (nm::scene_choice() == 3u) ? -1 : 1;
    // Match result / event bit conditions.
    case 0x100000u:
        return ((nm::match_result_bits() & 1) != 0) ? -1 : 1;
    case 0x200000u:
        return ((nm::match_result_bits() & 0x10) != 0) ? -1 : 1;
    case 0x400000u:
        return ((nm::match_result_bits() & 2) != 0) ? -1 : 1;
    case 0x800000u:
        return ((nm::match_result_bits() & 4) != 0) ? -1 : 1;
    case 0x01000000u:
        return ((nm::match_result_bits() & 0x40) != 0) ? -1 : 1;
    case 0x02000000u: {
        s32 mrb = nm::match_result_bits();
        if ((mrb & 0x10) != 0 && (nm::match_event_bits() & 4) != 0) {
            return -1;
        }
        if ((mrb & 0x20) != 0 && (nm::match_event_bits() & 8) != 0) {
            return -1;
        }
        if ((mrb & 0x40) != 0 && (nm::match_event_bits() & 0x10) != 0) {
            return -1;
        }
        if ((mrb & 0x80) != 0 && (nm::match_event_bits() & 0x20) != 0) {
            return -1;
        }
        return 1;
    }
    case 0x04000000u:
        return ((nm::match_event_bits() & 0x40) != 0) ? -1 : 1;
    // Finish area, result bit 0x4000 and chart-completion conditions.
    case 0x10000000u:
        return (nm::match_finish_area() == 0x17u) ? -1 : 1;
    case 0x20000000u:
        return ((nm::match_result_bits() & 0x4000) != 0) ? -1 : 1;
    case 0x40000000u:
        return (native::rom_story_championship_percent_seen((s32)nm::story_championship()) == 0x64) ? -1 : 1;
    case 0x80000000u:
        return (native::rom_story_championship_percent_seen((s32)nm::story_championship()) != 0x64) ? -1 : 1;
    default:
        return 1;
    }
}

// func_8010B8F8 (ai_plan_120_steer_in_grapple)
// Computer-player plan 120: while holding an opponent in a grapple (state 0x51), steers toward
// a chosen direction, builds up the hold and then picks a whip side or move. Abandons the plan
// as soon as the grapple state ends.
void gce_ai_plan_120_steer_in_grapple(void) {
    s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 facing_octant = native::math_angle_octant(nm::view::WrestlerView(wrestler).facing());

    f32 x = nm::ai_own_x();
    f32 z = nm::ai_own_z();
    s32 pos_octant = native::math_angle_octant(native::math_angle_of_vector(x, z));

    f32 x2 = nm::ai_own_x();
    f32 z2 = nm::ai_own_z();
    f32 dist = native::math_length_xz(x2, z2);

    s32 wrestler3 = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 state = nm::view::WrestlerView(wrestler3).state();
    // The plan only makes sense while still in the grapple-holding state.
    if (state != 0x51) {
        native::ai_set_plan(0);
        return;
    }

    s32 ai_rec = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_rec).plan_step());
    s32 step_x4 = (s32)(plan_step * 4u);
    if (plan_step >= 7u) {
        return;
    }

    switch (plan_step) {
    // Step 0: decide which way to steer from the facing and position octants.
    case 0u: {
        f64 limit = nm::ref<f64>(nm::addr::superstar_select_back_page);
        bool advance_to_2 = ((f64)dist < limit);
        s32 oct_bit0 = 0;
        if (!advance_to_2) {
            oct_bit0 = pos_octant & 1;
            advance_to_2 = (facing_octant == pos_octant);
        }
        if (advance_to_2) {
            s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec).plan_step() = 2;
        } else {
            if (oct_bit0 != 0) {
                s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(rec).plan_step_count() = 0;
            } else {
                nm::view::AiRecordView(nm::ai_record_now()).plan_step_count() = 1;
            }
            s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec).plan_step() = 1;
        }
        break;
    }
    // Step 1: steer until within range of the chosen spot.
    case 1u: {
        f64 limit = nm::f64_75_2();
        bool advance_step = true;
        if (!((f64)dist < limit)) {
            s32 opp_octant = facing_octant ^ 4;
            if (facing_octant != pos_octant) {
                if (opp_octant == pos_octant) {
                    s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
                    s32 off = pos_octant * 2;
                    u16 stick = (nm::view::AiRecordView(rec).plan_step_count() != 0)
                        ? *P<u16>(nm::addr::ai_steer_grapple_octant_sticks_alt + (u32)off)
                        : *P<u16>(nm::addr::ai_steer_grapple_octant_sticks + (u32)off);
                    nm::view::AiRecordView(rec).buttons_held() = stick;
                    advance_step = false;
                } else {
                    s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
                    s32 own_vq = nm::view::AiRecordView(rec).own_vector_quadrant();
                    s32 tgt_vq = nm::view::AiRecordView(rec).target_vector_quadrant();
                    bool diff_quad = false;
                    if (own_vq != tgt_vq) {
                        s32 own_q = nm::view::AiRecordView(rec).own_quadrant();
                        s32 tgt_c = nm::view::AiRecordView(rec).target_corner();
                        diff_quad = (own_q != tgt_c);
                    }
                    if (diff_quad) {
                        u32 cur_step = static_cast<u32>(nm::view::AiRecordView(rec).plan_step());
                        s32 next_step = (s32)(cur_step + 1u);
                        nm::view::AiRecordView(rec).plan_step() = next_step;
                        advance_step = false;
                    } else {
                        s32 rec3 = nm::ref<s32>(nm::addr::ai_record_now);
                        s32 w4 = nm::ref<s32>(nm::addr::ai_wrestler_now);
                        s32 own_q = nm::view::AiRecordView(rec3).own_quadrant();
                        s32 w_facing = nm::view::WrestlerView(w4).facing();
                        s32 q_x4 = own_q * 4;
                        s32 corner_ang = *P<s32>(nm::addr::corner_angles + (u32)q_x4);
                        s32 mag1 = native::math_iabs(native::math_angle_difference(corner_ang, w_facing));
                        s32 mag1_small = (mag1 < 0x200) ? 1 : 0;
                        if (mag1_small == 0) {
                            s32 rec4 = nm::ref<s32>(nm::addr::ai_record_now);
                            s32 w_now = nm::ref<s32>(nm::addr::ai_wrestler_now);
                            s32 vq = nm::view::AiRecordView(rec4).own_vector_quadrant();
                            s32 w_fac2 = nm::view::WrestlerView(w_now).facing();
                            s32 vq_x4 = vq * 4;
                            s32 side_ang = *P<s32>(nm::addr::side_angles + (u32)vq_x4);
                            s32 mag2 = native::math_iabs(native::math_angle_difference(side_ang, w_fac2));
                            s32 mag2_small = (mag2 < 0x200) ? 1 : 0;
                            if (mag2_small == 0) {
                                f32 x3 = nm::ai_own_x();
                                f32 z3 = nm::ai_own_z();
                                s32 oct3 = native::math_angle_octant(native::math_add_angles(native::math_angle_of_vector(x3, z3), 0x800));
                                s32 rec6 = nm::ref<s32>(nm::addr::ai_record_now);
                                u16 stick = *P<u16>(nm::addr::direction_stick_bits + (u32)(oct3 * 2));
                                nm::view::AiRecordView(rec6).built_buttons() = stick;
                                nm::view::AiRecordView(rec6).buttons_held() = stick;
                                nm::view::AiRecordView(rec6).step_counter() = 0xA;
                                nm::view::AiRecordView(rec6).plan_step() = 6;
                                advance_step = false;
                            }
                        }
                    }
                }
            }
        }
        if (advance_step) {
            s32 rec9 = nm::ref<s32>(nm::addr::ai_record_now);
            u32 cur_step = static_cast<u32>(nm::view::AiRecordView(rec9).plan_step());
            s32 next_step = (s32)(cur_step + 1u);
            nm::view::AiRecordView(rec9).plan_step() = next_step;
        }
        break;
    }
    case 2u: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        u16 stick = *P<u16>(nm::addr::direction_stick_bits + (u32)(facing_octant * 2));
        u32 cur_step = static_cast<u32>(nm::view::AiRecordView(rec).plan_step());
        nm::view::AiRecordView(rec).built_buttons() = stick;
        s32 next_step = (s32)(cur_step + 1u);
        nm::view::AiRecordView(rec).plan_step() = next_step;
        break;
    }
    // Step 3: hold position while the grapple hold builds.
    case 3u: {
        s32 w2 = nm::ref<s32>(nm::addr::ai_wrestler_now);
        s32 slide_steps = nm::view::WrestlerView(w2).slide_steps();
        s32 below_31 = (slide_steps < 0x1F) ? 1 : 0;
        bool hold_built = false;
        if (below_31 == 0) {
            f32 ox = nm::ai_own_x();
            f32 oz = nm::ai_own_z();
            f32 len3 = native::math_length_xz(ox, oz);
            f64 lim3 = nm::f64_130_28();
            hold_built = ((f64)len3 < lim3);
        }
        if (hold_built) {
            s32 rec3 = nm::ref<s32>(nm::addr::ai_record_now);
            u16 built = nm::view::AiRecordView(rec3).built_buttons();
            nm::view::AiRecordView(rec3).buttons_held() = built;
        } else {
            s32 rec9 = nm::ref<s32>(nm::addr::ai_record_now);
            u32 cur_step = static_cast<u32>(nm::view::AiRecordView(rec9).plan_step());
            s32 next_step = (s32)(cur_step + 1u);
            nm::view::AiRecordView(rec9).plan_step() = next_step;
        }
        break;
    }
    // Step 4: pick the side to whip the opponent toward.
    case 4u: {
        s32 whip_side = native::glc_ai_pick_whip_side();
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 stick = (s32)*P<u16>(nm::addr::side_stick_bits + (u32)(whip_side * 2));
        s32 cur_step = nm::view::AiRecordView(rec).plan_step();
        s32 btns = stick | 4;
        nm::view::AiRecordView(rec).built_buttons() = (s16)btns;
        nm::view::AiRecordView(rec).buttons_held() = (s16)btns;
        nm::view::AiRecordView(rec).plan_step() = cur_step + 1;
        break;
    }
    // Steps 5-6: finish once the situation changes or the wait counter runs out.
    case 5u: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit == 0xD) {
            u16 built = nm::view::AiRecordView(rec).built_buttons();
            nm::view::AiRecordView(rec).buttons_pressed() = built;
            nm::view::AiRecordView(rec).buttons_held() = built;
        } else {
            native::ai_set_plan(0);
            return;
        }
        break;
    }
    case 6u: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 counter = nm::view::AiRecordView(rec).step_counter();
        u16 built = nm::view::AiRecordView(rec).built_buttons();
        s32 next_counter = counter - 1;
        nm::view::AiRecordView(rec).buttons_held() = built;
        nm::view::AiRecordView(rec).step_counter() = next_counter;
        if (next_counter < 0) {
            nm::view::AiRecordView(rec).plan_step() = 1;
        }
        break;
    }
    }
}

// func_8010DF98 (wait_scene_command)
// Runs the current story scene's wait-type command for one frame: timed waits, button waits,
// the on-screen choice (Up/Down to move, A to confirm), and the money counter. Also drives the
// scene's running effect and the fade toward the next place. Returns non-zero when the command
// has finished (-1 once a pending fade-out completes).
s32 gce_wait_scene_command(s32 skippable) {
    s32 pressed = native::hooks_page_wait(0);
    // A scene exit is pending: only fade toward the target.
    if (nm::save_state() == 1) {
        s32 fade_res = native::chs_step_fade_toward(nm::scene_fade_target(), nm::scene_fade_step());
        return (fade_res == 0) ? -1 : 0;
    }

    native::chs_step_fade_toward(0, nm::scene_fade_step());
    s32 command = (s32)nm::ref<u16>(nm::addr::scene_waiting_command);
    s32 op = command & 0xF0;

    // Handle the wait command by opcode.
    switch (op) {
    case 0x20: {
        s32 idx = command & 7;
        if (pressed == 0) {
            s32 wait_cnt = nm::scene_wait_count();
            if (wait_cnt < 0) {
                s32 anim_idx = native::scene_actor_anim_get(idx);
                if ((*P<u16>(nm::addr::scene_animation_flags + (u32)(anim_idx * 4)) & 0x800u) != 0) {
                    if (native::scene_walk_path_get(idx) >= 2) {
                        s32 next_anim = native::scene_preview_anim_get(idx) + 1;
                        native::scene_preview_anim_set(idx, next_anim);
                        if (native::scene_actor_phase_get(idx) >= next_anim) {
                            s32 mark = (s32)native::scene_actor_mark_get(idx);
                            native::scene_put_slot_on_mark(idx < 4 ? (idx + 4) : (idx + 8), mark + next_anim);
                            native::scene_walk_path_set(idx, 1);
                        } else {
                            nm::save_state() = 1;
                        }
                    }
                } else if (native::scene_frames_left_get(idx) <= 0) {
                    nm::save_state() = 1;
                }
            } else if (nm::front_end_timer() >= wait_cnt) {
                nm::save_state() = 1;
            }
        } else {
            nm::save_state() = 1;
        }
        break;
    }
    case 0x30: {
        s32 sv = nm::save_state();
        s32 sv_dec = sv - 1;
        if (sv < 0) {
            nm::save_state() = sv_dec;
            if (sv_dec < -8) {
                nm::save_state() = 1;
            }
        } else {
            s32 wait_cnt = nm::scene_wait_count();
            if (wait_cnt < 0) {
                s32 tb_u16 = (s32)nm::ref<u16>(nm::addr::text_box_state);
                if ((u32)(tb_u16 - 0x400) < 0x400u && pressed != 0) {
                    nm::save_state() = -1;
                    nm::ref<u16>(nm::addr::text_box_state) = 0x800u;
                } else if ((s32)(s16)tb_u16 < 0x800 && pressed != 0) {
                    nm::ref<u16>(nm::addr::text_box_state) = 0x400u;
                }
            } else if (nm::front_end_timer() >= wait_cnt) {
                nm::save_state() = -1;
                nm::ref<u16>(nm::addr::text_box_state) = 0x800u;
            }
        }
        break;
    }
    // Choice prompt: fade in, then move the cursor with Up/Down and confirm with A.
    case 0x40: {
        if (nm::save_state() < 0) {
            native::chs_step_fade_toward(0, 0xA);
            s32 sv_dec = nm::save_state() - 1;
            nm::save_state() = sv_dec;
            if (sv_dec >= -0xC) {
                if (sv_dec >= -7) {
                    nm::ref<u16>(nm::addr::text_box_state) = (u16)(nm::ref<u16>(nm::addr::text_box_state) + 0x20u);
                }
            } else {
                nm::save_state() = 1;
            }
        } else {
            native::chs_step_fade_toward(-0x80, 0xA);
            s32 kind_n = (s32)(nm::text_box_kind() & 0xFu);
            u16 pad = nm::pad_pressed();
            if ((pad & 0x800u) != 0) {
                u32 dec = (u32)nm::ref<u16>(nm::addr::text_box_state) - 1u;
                nm::ref<u16>(nm::addr::text_box_state) = (u16)dec;
                if ((dec & 0x8000u) != 0) {
                    nm::ref<u16>(nm::addr::text_box_state) = (u16)(kind_n - 1);
                }
                native::aud_play_menu_sound(0x401);
            } else if ((pad & 0x400u) != 0) {
                u32 inc = (u32)nm::ref<u16>(nm::addr::text_box_state) + 1u;
                nm::ref<u16>(nm::addr::text_box_state) = (u16)inc;
                if ((s32)(s16)inc >= kind_n) {
                    nm::ref<u16>(nm::addr::text_box_state) = 0u;
                }
                native::aud_play_menu_sound(0x401);
            } else if ((pad & 0x8000u) != 0) {
                u16 cur = nm::ref<u16>(nm::addr::text_box_state);
                nm::save_state() = -1;
                nm::ref<s8>(nm::addr::scene_choice) = (s8)cur;
                native::aud_play_menu_sound(0x402);
            }
        }
        break;
    }
    case 0x50: {
        s32 wait_cnt = nm::scene_wait_count();
        if (wait_cnt >= 0) {
            nm::save_state() = (nm::front_end_timer() < wait_cnt) ? 0 : 1;
        } else if (pressed != 0) {
            nm::save_state() = 1;
        }
        break;
    }
    case 0x60: {
        if (pressed == 0) {
            s32 wait_cnt = nm::scene_wait_count();
            if (wait_cnt < 0) {
                if (native::cam_move_menu(-1, -1) == 0) {
                    nm::save_state() = 1;
                }
            } else if (nm::front_end_timer() >= wait_cnt) {
                nm::save_state() = 1;
            }
        } else {
            nm::save_state() = 1;
        }
        break;
    }
    // Money counter: count the displayed amount toward the real total.
    case 0xA0: {
        native::util_set_scene_panel_set(0xB);
        s32 tb = (s32)nm::text_box_state();
        u32 money = nm::ref<u32>(nm::addr::story_money);
        if (money != (u32)tb && pressed != 0) {
            nm::ref<u32>(nm::addr::story_money) = (u32)tb;
        } else if (money < (u32)tb) {
            nm::ref<u32>(nm::addr::story_money) = money + 0xAu;
        } else if ((u32)tb < money) {
            nm::ref<u32>(nm::addr::story_money) = money - 0xAu;
        } else if (pressed != 0) {
            nm::save_state() = 1;
        }
        break;
    }
    default: {
        if (pressed != 0) {
            nm::save_state() = 1;
        } else {
            s32 wait_cnt = nm::scene_wait_count();
            if (wait_cnt >= 0 && nm::front_end_timer() >= wait_cnt) {
                nm::save_state() = 1;
            }
        }
        break;
    }
    }

    s32 running_fx = nm::scene_running_effect();
    // Per-frame work for the scene's running effect (crowd cue, video, timed sounds).
    if (running_fx >= 0) {
        s32 fx_case = (s32)(s16)(running_fx - 3);
        switch (fx_case) {
        case 0:
            native::crowd_cue(0x4F);
            break;
        case 1: {
            native::media_video_select(-1);
            s32 track_done = native::awa_step_keyframe_track();
            if (((u32)(s32)nm::scene_wait_count() >> 31) != 0 && track_done != 0) {
                nm::save_state() = 1;
            }
            break;
        }
        case 2: {
            u32 frames = (u32)nm::scene_command_frames() + 1u;
            nm::scene_command_frames() = (u16)frames;
            if ((s32)(s16)frames == 0xE6) {
                native::tfs_trigger_effect_group(0);
                nm::scene_running_effect() = -1;
            }
            break;
        }
        case 3: {
            u32 frames = (u32)nm::scene_command_frames() + 1u;
            nm::scene_command_frames() = (u16)frames;
            if ((frames & 3u) == 0 && (native::math_next_random() & 3) == 0) {
                s32 r1 = native::math_next_random();
                native::tfs_trigger_effect_group(r1 % 32);
                s32 r2 = native::math_next_random();
                native::tfs_trigger_effect_group(r2 % 32);
            }
            break;
        }
        case 6: {
            u32 frames = (u32)nm::scene_command_frames() + 1u;
            nm::scene_command_frames() = (u16)frames;
            if ((s32)(s16)frames == 0x28) {
                nm::scene_song() = 0x3E;
            }
            break;
        }
        }
    }

    s32 result = 0;
    // Scene is ending: allow skipping and start the fade for the next place.
    if (nm::save_state() == 1) {
        if (skippable != 0 && pressed != 0) {
            nm::scene_skipped() = -1;
        }
        if (native::hfs_scene_fade_for_next_place((s32)nm::victory_scene()) == 0) {
            result = -1;
        }
    }
    return result;
}

// func_800EED7C (wrestler_state_194_cage_whip_corner_attacker)
// Wrestler state 194 (attacker whipping a man into the cage corner). Phases: turn toward the
// corner, carry the man while turning, run at the cage wall, then play the impact and recovery
// animations before leaving the state.
void gce_wrestler_state_194_cage_whip_corner_attacker(P<void> step) {
    f32 wall_dist = 0.0f;

    s32 his_rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_rec).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 5u) {
        return;
    }

    switch (phase) {
    // Phase 0: start the lift animation and work out the per-frame turn toward the corner.
    case 0u: {
        s32 rec2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation(rec2, 0x321B, 2);
        s32 rec3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 corner_x4 = (s32)nm::view::WrestlerView(rec3).corner() * 4;
        s32 target_ang = native::math_add_angles(*P<s32>(nm::addr::side_angles + (u32)corner_x4), 0x800);
        s32 diff = native::math_angle_difference(target_ang, nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing());
        s32 rec4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 denom = (s32)nm::view::WrestlerView(rec4).anim_param() - 1;
        nm::view::WrestlerView(rec4).slide_turn() = gce_safe_div(diff, denom);
        s32 rec5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(rec5).phase()) + 1u);
        nm::view::WrestlerView(rec5).phase() = (u32)next_phase;
        break;
    }
    // Phase 1: turn both men, keep the carried man in front, then launch toward the wall.
    case 1u: {
        s32 rec6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 new_fac = native::math_add_angles(nm::view::WrestlerView(rec6).facing(), nm::view::WrestlerView(rec6).slide_turn());
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing() = new_fac;
        s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 new_tgt_fac = native::math_add_angles(nm::view::WrestlerView(tgt).facing(), nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_turn());
        nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing() = new_tgt_fac;
        const nm::Vec3f carry_offset{0.0f, 0.0f, 73.5f};
        s32 tgt2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 rec7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt_fac = nm::view::WrestlerView(tgt2).facing();
        const nm::Vec3f tgt_pos = native::math_read_vec3(static_cast<u32>(tgt2 + 0xFC));
        nm::Vec3f out_pos{};
        native::math_rotate_offset_xz_native(&tgt_pos, carry_offset, tgt_fac, out_pos);
        nm::state::write_vec2_xz(static_cast<u32>(rec7 + 0xFC), out_pos.x, out_pos.z);
        s32 rec8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if (nm::view::WrestlerView(rec8).anim_frames_left() == 1) {
            s32 corner_x4 = (s32)nm::view::WrestlerView(rec8).corner() * 4;
            s32 ang = *P<s32>(nm::addr::side_angles + (u32)corner_x4);
            s32 out_vel = rec8 + 0x288;
            native::math_vector_from_angle(ang, 9.0f, out_vel);
            s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation(w, 0x321D, 0);
            s32 rec9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(rec9).phase() = static_cast<u32>(nm::view::WrestlerView(rec9).phase()) + 1u;
        }
        s32 rec10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::core_push_out_of_walls_carrying(rec10, tgt3, 0, 0x3F800000, 2);
        break;
    }
    // Phase 2: move toward the wall; on reaching it start the impact animation.
    case 2u: {
        s32 rec11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::qcs_move_wrestler_by(rec11, rec11 + 0x288);
        s32 rec12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 corner = nm::view::WrestlerView(rec12).corner();
        if (corner == 0 || corner == 2) {
            if (corner == 2) {
            }
            s32 rec13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            f32 bz = nm::view::WrestlerView(rec13).body_z();
            wall_dist = nm_arg<f32>(native::misc_abs_float(bz));
        } else if (corner == 1 || corner == 3) {
            if (corner == 3) {
            }
            s32 rec14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            f32 bx = nm::view::WrestlerView(rec14).body_x();
            wall_dist = nm_arg<f32>(native::misc_abs_float(bx));
        } else if (corner >= 2) {
        }
        f64 limit = nm::f64_149();
        if (limit < (f64)wall_dist) {
            s32 rec15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(rec15).break_flags() = (u16)(nm::view::WrestlerView(rec15).break_flags() | 1u);
            s32 tgt4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 tie_bit2 = (s32)(nm::view::WrestlerView(tgt4).tie_up_bits() & 4u);
            s32 anim_id = 0x321F;
            if (tie_bit2 != 0) {
                s32 rec16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(rec16).break_flags() = (u16)(nm::view::WrestlerView(rec16).break_flags() | 2u);
                s32 rec17 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(rec17).phase()) + 1u);
                anim_id = 0x3221;
                nm::view::WrestlerView(rec17).phase() = (u32)next_phase;
            }
            s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation(w, anim_id, 6);
            s32 rec9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(rec9).phase() = static_cast<u32>(nm::view::WrestlerView(rec9).phase()) + 1u;
        }
        s32 rec10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::core_push_out_of_walls_carrying(rec10, tgt3, 0, 0x3F800000, 2);
        break;
    }
    // Phases 3-4: hold the pair against the walls until the animations end.
    case 3u: {
        s32 rec18 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 below_14 = (nm::view::WrestlerView(rec18).anim_frame() < 0xE) ? 1 : 0;
        if (below_14 == 0) {
            s32 rec19 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 tgt5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::misc_push_out_of_walls_carrying_until_frame(rec19, tgt5, 0, 0x40800000, 0, 0xFFFFE);
        }
        native::maf_on_animation_ending((s32)step, 0);
        break;
    }
    case 4u: {
        s32 rec20 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 below_45 = (nm::view::WrestlerView(rec20).anim_frame() < 0x2D) ? 1 : 0;
        if (below_45 == 0) {
            s32 rec21 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 tgt6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::misc_push_out_of_walls_carrying_until_frame(rec21, tgt6, 0, 0x40800000, 0, 0xFFFFE);
        }
        native::maf_on_animation_ending((s32)step, 0x264);
        break;
    }
    }
}

// func_8011C440 (draw_effect_burst)
// Draws one front-end effect record according to its kind (flashes, burst sprite sequences,
// fading sprites), advancing through its frames from the record's timer. Does nothing while the
// timer is negative.
void gce_draw_effect_burst(P<P<void>> list, P<void> record) {
    u32 cursor_slot = list.a;
    s32 timer = nm::view::EffectRecordView(record).timer();
    if (timer < 0) {
        return;
    }

    u8 kind = nm::view::EffectDefinitionView(nm::view::EffectRecordView(record).definition()).kind();
    // Each effect kind has its own frame timing and sprite source.
    switch (kind) {
    case 3u: {
        s32 t = nm::view::EffectRecordView(record).timer();
        if (t < 0x1C) {
            if (t > 0) {
                native::awa_draw_effect_sprite_frame(P<P<void>>(cursor_slot), t, (s32)nm::addr::effect_kind_3_sprite);
                s32 t3 = nm::view::EffectRecordView(record).timer();
                if (t3 < 0x14 && (t3 & 1) == 0) {
                    native::cam_add_light_colour(8, -2, -2);
                    if ((static_cast<u16>(nm::view::EffectRecordView(record).timer()) & 3u) == 0) {
                        native::tfs_start_effect_particle((s32)nm::view::EffectRecordView(record).burst_x(), (s32)nm::view::EffectRecordView(record).burst_e6(), (s32)nm::view::EffectRecordView(record).burst_y(), 0, 0x30, 0x20, 0x80, 0x30);
                    }
                }
                if (nm::view::EffectRecordView(record).timer() == 1) {
                    nm::effect_sound() = 0x40D;
                }
            }
        } else {
            nm::view::EffectRecordView(record).timer() = -1;
        }
        break;
    }
    case 4u:
    case 10u: {
        u32 def = static_cast<u32>(P<void>(nm::view::EffectRecordView(record).definition()).a);
        s32 def_kind = nm::view::EffectDefinitionView(def).kind();
        s32 delay = (s32)nm::view::EffectDefinitionView(def).byte_3() * 4;
        s32 frame_idx = (s32)nm::view::EffectRecordView(record).timer() - delay;
        if (def_kind == 4 && frame_idx >= 0x2F) {
            nm::view::EffectRecordView(record).timer() = -1;
        } else if (def_kind == 0xA && frame_idx >= 0x28) {
            if (nm::effect_group_set() == 0) {
                nm::view::EffectRecordView(record).timer() = (s16)delay;
            } else {
                nm::view::EffectRecordView(record).timer() = -1;
            }
        } else if ((u32)(frame_idx - 1) < 0x2Eu) {
            native::ovl_draw_burst_sprite_frame((s32)cursor_slot, frame_idx);
            if (frame_idx < 0x13 && (frame_idx & 3) == 0) {
                native::tfs_start_effect_particle((s32)nm::view::EffectRecordView(record).burst_x(), (s32)nm::view::EffectRecordView(record).burst_e6() + ((frame_idx * 0x190) / 19), (s32)nm::view::EffectRecordView(record).burst_y(), 0, 0x30, 0x20, 0x80, 0x30);
            }
            if (nm::view::EffectRecordView(record).timer() == 1) {
                nm::effect_sound() = 0x411;
                native::cam_add_light_colour(0x20, 0x20, 0x20);
            } else if (frame_idx == 0x13) {
                nm::effect_sound() = 0x40D;
                native::cam_add_light_colour(0x10, 0x10, 0x10);
            }
        }
        break;
    }
    case 5u: {
        s32 t4 = nm::view::EffectRecordView(record).timer();
        s32 delay = (s32)nm::view::EffectDefinitionView(nm::view::EffectRecordView(record).definition()).byte_3() * 2;
        s32 f = t4 - delay;
        if (t4 >= 0x100) {
            f = t4 - 0xEC;
        } else if (f == 0x14) {
            nm::view::EffectRecordView(record).timer() = (s16)(delay + 8);
            f = 8;
        }
        if (f < 0x1C) {
            if (f > 0) {
                native::awa_draw_effect_sprite_frame(P<P<void>>(cursor_slot), f, (s32)nm::addr::effect_kind_5_sprite);
                if (nm::view::EffectRecordView(record).timer() == 1) {
                    nm::effect_sound() = 0x40D;
                }
            }
        } else {
            nm::view::EffectRecordView(record).timer() = -1;
        }
        break;
    }
    case 6u: {
        if (nm::view::EffectRecordView(record).timer() >= 0x24) {
            nm::view::EffectRecordView(record).timer() = -1;
        }
        s32 t5 = nm::view::EffectRecordView(record).timer();
        if (t5 > 0) {
            s32 sprite_addr = (s32)(nm::addr::effect_sprite_records + (u32)nm::view::EffectDefinitionView(nm::view::EffectRecordView(record).definition()).kind() * 0x10u);
            native::awa_draw_effect_sprite_frame(P<P<void>>(cursor_slot), t5, sprite_addr);
            s32 t6 = nm::view::EffectRecordView(record).timer();
            if (t6 < 0x14 && (t6 & 1) == 0) {
                if ((t6 & 3) == 0) {
                    native::tfs_start_effect_particle((s32)nm::view::EffectRecordView(record).burst_x(), (s32)nm::view::EffectRecordView(record).burst_e6(), (s32)nm::view::EffectRecordView(record).burst_y(), 0, 0x30, 0x20, 0x80, 0x30);
                }
                native::cam_add_light_colour(8, -2, -2);
            }
            if (nm::view::EffectRecordView(record).timer() == 1) {
                nm::effect_sound() = 0x410;
            }
        }
        break;
    }
    case 7u: {
        s32 t7 = nm::view::EffectRecordView(record).timer();
        if (t7 >= 0x24) {
            nm::view::EffectRecordView(record).timer() = -1;
        } else if ((u32)((t7 - 8) & 0xFFFF) < 0xCu) {
            nm::view::EffectRecordView(record).timer() = 0x14;
        }
        s32 t8 = nm::view::EffectRecordView(record).timer();
        if (t8 > 0) {
            s32 sprite_addr = (s32)(nm::addr::effect_sprite_records + (u32)nm::view::EffectDefinitionView(nm::view::EffectRecordView(record).definition()).kind() * 0x10u);
            native::awa_draw_effect_sprite_frame(P<P<void>>(cursor_slot), t8, sprite_addr);
            s32 t9 = nm::view::EffectRecordView(record).timer();
            if (t9 < 0x14 && (t9 & 3) == 0) {
                native::tfs_start_effect_particle((s32)nm::view::EffectRecordView(record).burst_x(), (s32)nm::view::EffectRecordView(record).burst_e6(), (s32)nm::view::EffectRecordView(record).burst_y(), 0, 0x30, 8, 0x80, 0x30);
            }
        }
        break;
    }
    case 8u: {
        if (nm::view::EffectRecordView(record).timer() < 2) {
            u32 cur = *P<u32>(cursor_slot);
            *P<u32>(cursor_slot) = cur + 8u;
            *P<s32>(cur) = (s32)0xFB000000u;
            nm::view::PairWordView(cur).second() = (s32)(
                ((u32)nm::view::EffectRecordView(record).colour_r() << 24) |
                ((u32)nm::view::EffectRecordView(record).colour_g() << 16) |
                ((u32)nm::view::EffectRecordView(record).colour_b() << 8) |
                (u32)nm::view::EffectRecordView(record).colour_a()
            );
            native::caa_draw_effect_record_sprite((s32)cursor_slot, (s32)record, 0);
            if (nm::view::EffectRecordView(record).timer() == 1) {
                native::cam_add_light_colour(8, 8, 8);
            }
        } else {
            nm::view::EffectRecordView(record).timer() = -1;
        }
        break;
    }
    case 9u: {
        s32 t10 = nm::view::EffectRecordView(record).timer();
        if (t10 < 0xA) {
            s32 tm1 = t10 - 1;
            if (t10 > 0) {
                s32 py2 = nm::view::EffectRecordView(record).burst_y();
                s32 py1 = py2;
                s32 mid_y = (s32)nm::view::EffectRecordView(record).burst_e6() + (tm1 << 7);
                s32 sub = nm::view::EffectDefinitionView(nm::view::EffectRecordView(record).definition()).byte_3();
                s32 step192 = tm1 * 0xC0;
                s32 px1;
                s32 px2;
                if (sub == 0) {
                    px1 = (s32)nm::view::EffectRecordView(record).burst_x() - step192;
                    px2 = px1 - 0x60;
                } else if (sub == 1) {
                    px1 = (s32)nm::view::EffectRecordView(record).burst_x() + step192;
                    px2 = px1 + 0x60;
                } else if (sub == 2) {
                    px2 = nm::view::EffectRecordView(record).burst_x();
                    px1 = px2;
                    s32 adj = (step192 < 0) ? (step192 + 3) : step192;
                    py1 = py2 - (adj >> 2);
                    py2 = py1 - 0x18;
                } else {
                    py1 = (s32)nm::view::EffectRecordView(record).burst_y() - (step192 >> 1);
                    py2 = py1 - 0x30;
                    px1 = (s32)nm::view::EffectRecordView(record).burst_x() + ((tm1 * 0xC0) / 3);
                    px2 = px1 + 0x20;
                }
                native::math_gu_position_f((s32)(record + 0x24), 0.0f, 0.0f, 0.0f, 1.0f, (f32)px1, (f32)mid_y, (f32)py1);
                native::awa_draw_effect_sprite_80131930(P<P<void>>(cursor_slot));
                native::tfs_start_effect_particle(px1, mid_y, py1, 1, 0x30, -0x10, static_cast<s32>(0xA0 - ((s32)nm::view::EffectRecordView(record).timer() * 8)), 0);
                native::tfs_start_effect_particle(px2, mid_y + 0x40, py2, 1, 0x30, -0x10, static_cast<s32>(0x9C - ((s32)nm::view::EffectRecordView(record).timer() * 8)), 0);
                if (nm::view::EffectRecordView(record).timer() == 1) {
                    native::cam_add_light_colour(0x20, 0x20, 0x20);
                    nm::effect_sound() = 0x411;
                }
            }
        } else {
            nm::view::EffectRecordView(record).timer() = -1;
        }
        break;
    }
    case 11u: {
        s32 t11 = nm::view::EffectRecordView(record).timer();
        if (t11 < 0x2C) {
            if (t11 > 0) {
                native::awa_draw_effect_sprite_frame(P<P<void>>(cursor_slot), t11, (s32)nm::addr::effect_kind_11_sprite);
                s32 t12 = nm::view::EffectRecordView(record).timer();
                if (t12 == 1) {
                    native::cam_add_light_colour(0x40, 0x40, 0x40);
                    if (nm::view::EffectRecordView(record).timer() == t12) {
                        nm::effect_sound() = 0x410;
                    }
                }
            }
        } else {
            nm::view::EffectRecordView(record).timer() = -1;
        }
        break;
    }
    default:
        nm::view::EffectRecordView(record).timer() = -1;
        break;
    }
}

// func_80136AA8 (wrestler_state_71_ground_grappled_man)
// Wrestler state 71 (man held in a ground grapple). Phases cover going into the hold, rolling
// for a reversal, the reversal or move animation, and counting down the escape before the man is
// released back to the ground.
void gce_wrestler_state_71_ground_grappled_man(P<void> step, s32 arg3) {
    u32 his_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his_rec).flags_80() = (u16)(nm::view::WrestlerView(his_rec).flags_80() | 9u);
    u32 his_rec2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_rec2).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 6u) {
        return;
    }

    switch (phase) {
    // Phase 0: advance the entry animation.
    case 0u: {
        native::wrs_advance_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        u32 rec3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(rec3).phase()) + 1u);
        nm::view::WrestlerView(rec3).phase() = (u32)next_phase;
        [[fallthrough]];
    }
    // Phase 1: roll for a reversal and start the matching animation.
    case 1u: {
        u32 rec4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 ctrl = (s32)nm::view::StepContextView(step).controls_pressed();
        native::wrs_roll_ground_grapple_reversal((s32)rec4, tgt, ctrl);
        s32 tgt2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        u16 tgt_bf = nm::view::WrestlerView(tgt2).break_flags();
        s32 bf0 = (s32)(tgt_bf & 1u);
        s32 bf1 = (s32)(tgt_bf & 2u);
        if (bf0 != 0) {
            s32 anim = native::movex_anim(tgt2, 1);
            u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation((s32)w, anim, 6);
            u32 rec5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(rec5).phase()) + 1u);
            nm::view::WrestlerView(rec5).phase() = (u32)next_phase;
        } else {
            s32 bf2 = (s32)(tgt_bf & 4u);
            if (bf1 != 0) {
                s32 anim = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
                u32 rec6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::ama_start_animation((s32)rec6, anim, 6);
                u32 rec7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 tgt3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                native::awa_set_pair_states((s32)rec7, 0x46, tgt3, 0x47);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 5;
                s32 tgt4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                nm::view::WrestlerView(tgt4).phase() = 2;
                u32 rec9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 tgt5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                game::count_hit_stat_native(nm_arg<P<void>>((s32)rec9), nm_arg<P<void>>(tgt5), nm_arg<u32>(1));
            } else {
                if (bf2 != 0) {
                    native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<u32>((s32)nm::view::WrestlerView(tgt2).anim_file() + 1), 6);
                    u32 rec10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    nm::view::WrestlerView(rec10).phase() = 3;
                }
            }
        }
        break;
    }
    // Phase 2: move in progress; breakable objects can be hit at impact.
    case 2u: {
        u32 rec11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::maf_break_backstage_object_at_impact((s32)rec11);
        u32 rec12 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::misc_push_out_of_walls_carrying_until_frame((s32)rec12, tgt6, 0, 0x40800000, 0, 0xFFFFE);
        native::maf_on_animation_ending((s32)step, 0x1A00);
        break;
    }
    // Phase 3: held; when the animation runs out, loop the hold animation.
    case 3u: {
        u32 rec13 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::core_push_out_of_walls_carrying((s32)rec13, tgt7, 0, 0x40800000, 0xFFFFE);
        u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 frames_left = nm::view::WrestlerView(w).anim_frames_left();
        if (frames_left <= 0) {
            s32 tgt8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 anim = (s32)nm::view::WrestlerView(tgt8).anim_file() + 1;
            native::ama_start_animation((s32)w, anim, 0);
            u32 rec5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(rec5).phase()) + 1u);
            nm::view::WrestlerView(rec5).phase() = (u32)next_phase;
        }
        break;
    }
    // Phase 4: count down the escape (helped by button input).
    case 4u: {
        u32 rec14 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 ctrl2 = (s32)nm::view::StepContextView(step).controls_pressed();
        s32 taunt = nm::view::StepContextView(step).taunt_input();
        s32 escaped = native::wrs_count_down_ground_grapple_escape((s32)rec14, ctrl2, taunt, arg3);
        if (escaped != 0) {
            u32 rec15 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(rec15).break_flags() = (u16)(nm::view::WrestlerView(rec15).break_flags() | 0x10u);
        }
        u32 rec16 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if (nm::view::WrestlerView(rec16).anim_frames_left() <= 0) {
            s32 tgt9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 bf5 = (s32)(nm::view::WrestlerView(tgt9).break_flags() & 0x20u);
            if (bf5 != 0) {
                native::ama_start_animation((s32)rec16, static_cast<u32>((s32)nm::view::WrestlerView(tgt9).anim_file() + 1), 1);
                u32 rec17 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(rec17).phase() = static_cast<u32>(nm::view::WrestlerView(rec17).phase()) + 1u;
            } else {
                s32 anim_file = nm::view::WrestlerView(rec16).anim_file();
                native::wh_restart_animation((s32)rec16, anim_file, 1);
            }
        }
        u32 rec18 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::core_push_out_of_walls_carrying((s32)rec18, tgt10, 0, 0x40800000, 0xFFFFE);
        break;
    }
    // Phase 5: released; finish the animation and return to a lying state.
    case 5u: {
        u32 rec19 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::ama_push_out_of_walls_with_partners((s32)rec19, tgt11, 0, 0);
        u32 rec20 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 frames_left3 = nm::view::WrestlerView(rec20).anim_frames_left();
        if (frames_left3 <= 0) {
            native::wrs_finish_animation_file((s32)rec20);
            u32 rec21 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 bf3 = (s32)(nm::view::WrestlerView(rec21).break_flags() & 8u);
            if (bf3 != 0) {
                native::wh_change_state((s32)rec21, 0x31);
                u32 rec22 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(rec22).phase() = 1;
            } else {
                s32 new_8a = (s32)(nm::view::WrestlerView(rec21).flags_8a() | 0x10u);
                nm::view::WrestlerView(rec21).flags_8a() = (u16)new_8a;
                native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x30);
            }
        }
        break;
    }
    }
}

// func_801433E8 (wrestler_state_140_weapon_pull_b)
// Wrestler state 140 (pulling a weapon or object out from ringside). Turns to the spot and plays
// the reach animation, then checks that the object is still available: on success the wrestler
// is given the object (phase 2, lift animation), otherwise he gives up (phase 3).
void gce_wrestler_state_140_weapon_pull_b(P<void> step) {
    u32 his_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 ladder = nm::view::WrestlerView(his_rec).ladder();
    s32 ladder_off = ladder * 0xB4;
    u32 match_obj = nm::addr::match_objects + (u32)ladder_off;
    native::eng_push_out_of_walls((s32)his_rec, 0x40800000, 0, 0xFFFFE);

    s32 phase = nm::view::WrestlerView(his_rec).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phases 2 and 3: play the take or give-up animation until it ends.
    if (phase == 2) {
        s32 sc_bit0 = (s32)(nm::view::WrestlerView(his_rec).state_counter() & 1u);
        s32 file = (sc_bit0 != 0)
            ? 0x32A3
            : (native::pmc_held_weapon_kind(P<void>(his_rec)) + 0x305C);
        native::ama_start_animation((s32)his_rec, file, 3);
        native::maf_on_animation_ending((s32)step, 0);
        return;
    }
    if (phase >= 2) {
        if (phase == 3) {
            s32 sc_bit0 = (s32)(nm::view::WrestlerView(his_rec).state_counter() & 1u);
            s32 file = (sc_bit0 != 0) ? 0x32A4 : 0x3060;
            native::ama_start_animation((s32)his_rec, file, 3);
            native::maf_on_animation_ending((s32)step, 0);
        }
        return;
    }
    if (phase != 0 && phase != 1) {
        return;
    }

    // Phase 0: choose the spot and animation for this pull and face it.
    if (phase == 0) {
        u16 sc3 = nm::view::WrestlerView(his_rec).state_counter();
        s32 face_pt_addr;
        if ((sc3 & 6u) != 0) {
            nm::view::WrestlerView(his_rec).flight_frames() = ((sc3 & 2u) != 0) ? 0 : 1;
            s32 ff_x12 = (s32)nm::view::WrestlerView(his_rec).flight_frames() * 0xC;
            face_pt_addr = (s32)(nm::addr::weapon_pull_face_points_a + (u32)ff_x12);
        } else if ((sc3 & 0x18u) != 0) {
            nm::view::WrestlerView(his_rec).flight_frames() = ((sc3 & 8u) != 0) ? 0 : 1;
            s32 ff_x12 = (s32)nm::view::WrestlerView(his_rec).flight_frames() * 0xC;
            face_pt_addr = (s32)(nm::addr::weapon_pull_face_points_b + (u32)ff_x12);
        } else {
            s32 obj_kind = nm::view::MatchObjectView(match_obj).kind();
            face_pt_addr = (s32)(match_obj + 0x44u);
            if (obj_kind == 0x19) {
                u16 obj_flags = nm::view::MatchObjectView(match_obj).flags();
                s32 new_sc = (s32)(sc3 | 1u);
                if ((obj_flags & 0x100u) != 0) {
                    nm::view::WrestlerView(his_rec).state_counter() = (u16)new_sc;
                }
            }
        }
        s32 ang = native::math_angle_to((s32)(his_rec + 0x120u), face_pt_addr);
        s32 sc4_bit0 = (s32)(nm::view::WrestlerView(his_rec).state_counter() & 1u);
        s32 file2 = (sc4_bit0 != 0) ? 0x32A2 : 0x305B;
        nm::view::WrestlerView(his_rec).wanted_facing() = ang;
        native::ama_start_animation((s32)his_rec, file2, 3);
    }

    s32 target_angle = nm::view::WrestlerView(his_rec).wanted_facing();
    // Phase 1: keep turning; act on the animation's last frame.
    native::pmc_turn_toward((s32)his_rec, target_angle, 0xE3, 0);
    if (nm::view::WrestlerView(his_rec).anim_frames_left() >= 2) {
        return;
    }

    s32 held_by = nm::view::MatchObjectView(match_obj).held_by();
    bool can_take = false;
    // Check that nobody else took the object, and that ring steps or stage props are free.
    if (held_by == -1) {
        u32 obj_flags = nm::view::MatchObjectView(match_obj).flags();
        s32 flag14 = (s32)(obj_flags & 0x4000u);
        can_take = (flag14 == 0);
    }
    if (!can_take) {
        native::eng_set_phase((s32)his_rec, 3);
        return;
    }

    u16 sc5 = nm::view::WrestlerView(his_rec).state_counter();
    s32 sc5_bit0 = (s32)(sc5 & 1u);
    bool give_object = false;
    if (sc5_bit0 == 0) {
        s32 sc5_18 = (s32)(sc5 & 0x18u);
        if ((sc5 & 6u) != 0) {
            const u8 step_bit = ((sc5 & 2u) != 0) ? 1u : 2u;
            if ((static_cast<u8>(nm::backstage_intact_bits()) & step_bit) == 0u) {
                native::eng_set_phase((s32)his_rec, 3);
                return;
            }
            s32 free_steps = native::phys_no_one_at_ring_steps((s32)nm::view::WrestlerView(his_rec).flight_frames());
            if (free_steps == 0) {
                native::eng_set_phase((s32)his_rec, 3);
                return;
            }
            u16 sc6 = nm::view::WrestlerView(his_rec).state_counter();
            u8 intact = nm::backstage_intact_bits();
            nm::backstage_intact_bits() = (u8)(intact & (((sc6 & 2u) != 0) ? 0xFEu : 0xFDu));
            nm::view::MatchObjectView(match_obj).holder() = 0x13;
            nm::view::MatchObjectView(match_obj).kind() = 0x13;
            native::wh_hide_stage_trio((s32)nm::view::WrestlerView(his_rec).flight_frames());
            native::otf_relink_walls_for_broken_object((s32)nm::view::WrestlerView(his_rec).flight_frames());
        } else {
            s32 sc5_bit3 = (s32)(sc5 & 8u);
            if (sc5_18 != 0) {
                const u8 prop_bit = (sc5_bit3 != 0) ? 0x20u : 0x40u;
                if ((static_cast<u8>(nm::backstage_intact_bits()) & prop_bit) == 0u) {
                    native::eng_set_phase((s32)his_rec, 3);
                    return;
                }
                u8 intact = nm::backstage_intact_bits();
                nm::backstage_intact_bits() = (u8)(intact & ((sc5_bit3 != 0) ? 0xDFu : 0xBFu));
                nm::view::MatchObjectView(match_obj).holder() = 0xB;
                nm::view::MatchObjectView(match_obj).kind() = 0xB;
                native::wrs_hide_stage_quintet((s32)nm::view::WrestlerView(his_rec).flight_frames());
                native::otf_relink_walls_for_broken_object(static_cast<u32>((s32)nm::view::WrestlerView(his_rec).flight_frames() + 5));
            } else {
            }
        }
        give_object = true;
    } else {
        s32 cs0 = nm::view::MatchObjectView(match_obj).climber_side_0();
        if (cs0 == held_by) {
            s32 cs1 = nm::view::MatchObjectView(match_obj).climber_side_1();
            if (cs1 == cs0) {
                give_object = true;
            }
        }
    }

    if (!give_object) {
        native::eng_set_phase((s32)his_rec, 3);
        return;
    }

    // Success: hand over the object (a ladder also opens its legs).
    native::rom_give_wrestler_object(P<void>(his_rec), 8);
    s32 obj_kind2 = nm::view::MatchObjectView(match_obj).kind();
    if (obj_kind2 == 0x19) {
        native::wr_set_ladder_legs_target(1, 4);
        s32 new_flags = (s32)(nm::view::MatchObjectView(match_obj).flags() & 0x7FFFu);
        nm::view::MatchObjectView(match_obj).flags() = (u16)new_flags;
    }
    native::eng_set_phase((s32)his_rec, 2);
}

// func_800ECEEC (continue_move)
// Decides what follows a finished move for the attacker/target pair: return to the grapple hold,
// settle into the move's end states, branch into a follow-up strike or run, or start the next
// linked move (with the target's counter chance). Returns 0 when there is nothing to continue.
s32 gce_continue_move(P<void> step) {
    u32 his_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 tgt_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    nm::view::WrestlerView(his_rec).tie_up_bits() = (u8)(nm::view::WrestlerView(his_rec).tie_up_bits() & 0xF8u);
    nm::view::WrestlerView(tgt_rec).tie_up_bits() = (u8)(nm::view::WrestlerView(tgt_rec).tie_up_bits() & 0xF8u);
    u32 move_rec = static_cast<u32>(P<void>(nm::view::WrestlerView(his_rec).move_record()).a);
    s32 reach = nm::view::MoveRecordView(move_rec).reach();

    // End pose 6 with no follow-up: go back to the standing grapple hold.
    if (nm::view::WrestlerView(his_rec).end_pose() == 6u && reach == 0) {
        native::wrs_finish_animation_file((s32)his_rec);
        native::wrs_finish_animation_file((s32)tgt_rec);
        native::ama_set_wrestler_state((s32)his_rec, 0x51);
        nm::view::WrestlerView(his_rec).phase() = 2;
        s32 grab_f = (nm::view::WrestlerView(tgt_rec).grab_flags() & 4) | 0x880;
        nm::view::WrestlerView(his_rec).grab_flags() = grab_f;
        nm::view::WrestlerView(his_rec).slide_steps() = ((grab_f & 4) == 0) ? 0x96 : 0xD2;
        native::ama_start_animation((s32)his_rec, 0x2E85, 1);
        native::ama_set_wrestler_state((s32)tgt_rec, 0x52);
        nm::view::WrestlerView(tgt_rec).phase() = 2;
        nm::view::WrestlerView(tgt_rec).slide_steps() = 0;
        nm::view::WrestlerView(tgt_rec).grab_flags() = 0;
        native::ama_start_animation((s32)tgt_rec, 0x2E86, 1);
        return 1;
    }

    // Moves flagged with end states: settle both men's heights and switch to those states.
    if ((nm::view::MoveRecordView(move_rec).flags() & 0x1E00) != 0) {
        native::hfs_settle_height_after_animation((s32)his_rec);
        native::hfs_settle_height_after_animation((s32)tgt_rec);
        s32 move_id_off = (s32)nm::view::WrestlerView(his_rec).move_index() * 2 + (s32)nm::view::WrestlerView(his_rec).move_owner() * 0x448;
        nm::view::WrestlerView(tgt_rec).move_value() = *P<u16>(nm::addr::slot_moveset_move_ids + (u32)move_id_off);
        s32 atk_state;
        s32 def_state;
        if ((nm::view::MoveRecordView(nm::view::WrestlerView(his_rec).move_record()).flags() & 0x200) != 0) {
            atk_state = 0x4A;
            def_state = 0x4B;
        } else {
            atk_state = 0x48;
            def_state = 0x49;
        }
        native::wh_change_pair_states((s32)his_rec, atk_state, (s32)tgt_rec, def_state);
        game::count_hit_stat_native(nm_arg<P<void>>((s32)his_rec), nm_arg<P<void>>((s32)tgt_rec), nm_arg<u32>(0));
        return 1;
    }

    if (reach == 0) {
        return 0;
    }

    // Follow-ups that end the pairing: the attacker goes into a strike or a run.
    if (reach == 0xBA || reach == 0xBC || reach == 0xBE) {
        u16 f88 = nm::view::WrestlerView(his_rec).flags_88();
        nm::view::WrestlerView(his_rec).team_partner_slot() = -1;
        nm::view::WrestlerView(his_rec).flags_88() = (u16)(f88 & 0xFFFBu);
        native::wrs_finish_animation_file((s32)his_rec);
        native::wh_change_state((s32)his_rec, 0x23);
        nm::view::WrestlerView(his_rec).phase() = 1;
        return 1;
    }

    if (reach == 0xC0 || reach == 0xC2 || reach == 0xC4 || reach == 0xC6) {
        u16 f88 = nm::view::WrestlerView(his_rec).flags_88();
        nm::view::WrestlerView(his_rec).team_partner_slot() = -1;
        nm::view::WrestlerView(his_rec).flags_88() = (u16)(f88 & 0xFFFBu);
        native::wrs_finish_animation_file((s32)his_rec);
        native::wh_change_state((s32)his_rec, 7);
        nm::view::WrestlerView(his_rec).phase() = 1;
        return 1;
    }

    native::wrs_finish_animation_file((s32)his_rec);
    native::wrs_finish_animation_file((s32)tgt_rec);

    // Linked follow-up moves: pick the pair of states for the next move.
    if ((u32)(reach - 0xB4) < 0x18u) {
        s32 rev_bits = 0;
        switch (reach) {
        case 0xB7:
        case 0xB8:
            rev_bits = 1;
            break;
        case 0xBB:
            rev_bits = 2;
            break;
        case 0xBD:
            rev_bits = 4;
            break;
        case 0xBF:
            rev_bits = 8;
            break;
        case 0xC1:
            rev_bits = 0x10;
            break;
        case 0xC3:
            rev_bits = 0x20;
            break;
        case 0xC5:
            rev_bits = 0x40;
            break;
        case 0xC7:
            rev_bits = 0x80;
            break;
        case 0xC9:
            rev_bits = 0x100;
            break;
        case 0xCB:
            rev_bits = 0x200;
            break;
        }
        nm::view::WrestlerView(his_rec).reversed_move_bits() = rev_bits;
        native::awa_set_pair_states((s32)his_rec, 0x64, (s32)tgt_rec, 0x65);
        return 1;
    }

    if ((u32)(reach - 0x6C) < 0x10u) {
        native::gameplay_wrestler_set_move((s32)his_rec, (s32)nm::view::WrestlerView(his_rec).slot(), reach);
        native::ama_start_animation((s32)his_rec, static_cast<u32>(native::movex_anim((s32)his_rec, 0)), 1);
        native::ama_start_animation((s32)tgt_rec, static_cast<u32>(native::movex_anim((s32)his_rec, 1)), 1);
        nm::view::WrestlerView(his_rec).grab_flags() = nm::view::WrestlerView(his_rec).grab_flags() | 0x100;
        if (native::wrs_may_counter_move((s32)tgt_rec, (s32)his_rec) != 0) {
            s32 mf = native::wrs_move_file_for_man((s32)his_rec, (s32)tgt_rec, 0);
            native::gameplay_wrestler_set_move((s32)tgt_rec, (s32)nm::view::WrestlerView(his_rec).slot(), mf);
        }
        native::awa_set_pair_states((s32)his_rec, 0x55, (s32)tgt_rec, 0x56);
        return 1;
    }

    if ((u32)(reach - 0x49) < 4u) {
        s32 r = native::math_random_0_to_999();
        reach = (r % 4) + 0x49;
    }
    if ((u32)(reach - 0x4D) < 4u) {
        s32 r = native::math_random_0_to_999();
        reach = (r % 4) + 0x4D;
    }
    // Ordinary continuation: set the move, let the target try to counter, start both animations.
    native::gameplay_wrestler_set_move((s32)his_rec, (s32)nm::view::WrestlerView(his_rec).slot(), reach);

    bool use_default_pair = false;
    if ((u32)(reach - 0x49) < 8u) {
        if ((nm::view::MatchInfoView(nm::view::WrestlerView(tgt_rec).match_info()).ability_bits() & 0x1000) != 0) {
            if ((nm::view::MoveRecordView(nm::view::WrestlerView(his_rec).move_record()).flags() & 0x2000) == 0) {
                native::gameplay_wrestler_set_move((s32)his_rec, (s32)nm::view::WrestlerView(his_rec).slot(), 0xA1);
            }
            if (native::wrs_may_counter_move((s32)tgt_rec, (s32)his_rec) != 0) {
                s32 m_idx = nm::view::WrestlerView(his_rec).move_index();
                s32 tgt_slot = nm::view::WrestlerView(tgt_rec).slot();
                s32 entry = (m_idx == 0xA1) ? 0xA2 : ((m_idx >= 0x4D) ? 0x55 : 0x54);
                native::gameplay_wrestler_set_move((s32)tgt_rec, tgt_slot, entry);
                native::ama_start_animation((s32)his_rec, static_cast<u32>(native::movex_anim((s32)tgt_rec, 1)), 1);
                native::ama_start_animation((s32)tgt_rec, static_cast<u32>(native::movex_anim((s32)tgt_rec, 0)), 1);
                native::awa_set_pair_states((s32)tgt_rec, 0x5F, (s32)his_rec, 0x60);
                return 1;
            }
            use_default_pair = true;
        } else {
            use_default_pair = true;
        }
    } else if ((nm::view::MatchInfoView(nm::view::WrestlerView(tgt_rec).match_info()).ability_bits() & 0x1000) != 0) {
        if ((nm::view::MoveRecordView(nm::view::WrestlerView(his_rec).move_record()).flags() & 0x2000) == 0) {
            native::gameplay_wrestler_set_move((s32)his_rec, (s32)nm::view::WrestlerView(his_rec).slot(), 0x9F);
        }
        if (native::wrs_may_counter_move((s32)tgt_rec, (s32)his_rec) != 0) {
            s32 slot_arg;
            s32 entry_arg;
            if (nm::view::WrestlerView(his_rec).move_index() == 0x9F) {
                slot_arg = nm::view::WrestlerView(tgt_rec).slot();
                entry_arg = 0xA0;
            } else {
                entry_arg = native::wrs_move_file_for_man((s32)his_rec, (s32)tgt_rec, 0);
                slot_arg = nm::view::WrestlerView(his_rec).slot();
            }
            native::gameplay_wrestler_set_move((s32)tgt_rec, slot_arg, entry_arg);
        }
        native::ama_start_animation((s32)his_rec, static_cast<u32>(native::movex_anim((s32)his_rec, 0)), 1);
        native::ama_start_animation((s32)tgt_rec, static_cast<u32>(native::movex_anim((s32)his_rec, 1)), 1);
        native::awa_set_pair_states((s32)his_rec, 0x5D, (s32)tgt_rec, 0x5E);
        return 1;
    } else {
        use_default_pair = true;
    }

    if (use_default_pair) {
        native::ama_start_animation((s32)his_rec, static_cast<u32>(native::movex_anim((s32)his_rec, 0)), 1);
        native::ama_start_animation((s32)tgt_rec, static_cast<u32>(native::movex_anim((s32)his_rec, 1)), 1);
        native::awa_set_pair_states((s32)his_rec, 0x5F, (s32)tgt_rec, 0x60);
    }
    return 1;
}

// func_80122D24 (wrestler_state_7_running_strike)
// Wrestler state 7 (running strike). Chooses the strike from the running context and input,
// starts its animation, looks for a strike target while the hit is active, and applies the hit;
// the last phase rides out the animation.
void gce_wrestler_state_7_running_strike(P<void> step) {
    s32 wrestler_count = nm_slot_count();
    s32 his_rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_rec).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 5u) {
        return;
    }

    switch (phase) {
    // Phase 0: choose which running strike to use.
    case 0u: {
        s32 rec2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        u16 ab_both = nm::view::WrestlerView(rec2).area_bits() & nm::view::WrestlerView(tgt).area_bits();
        s32 move_slot = 0;
        bool use_default_move = true;
        if ((ab_both & 1u) != 0) {
            u32 tgt_f80 = nm::view::WrestlerView(tgt).flags_80();
            s32 f80_bit5 = (s32)(tgt_f80 & 0x20u);
            bool matched_special = false;
            if (f80_bit5 != 0) {
                s32 tgt_sc = nm::view::WrestlerView(tgt).word_84();
                s32 sc_28 = tgt_sc & 0x28;
                move_slot = 0xC8;
                if (sc_28 == 0x28) {
                    matched_special = true;
                }
            }
            if (!matched_special) {
                s32 tgt_st = nm::view::WrestlerView(tgt).state();
                move_slot = 0xC8;
                if (tgt_st == 0x18) {
                    matched_special = true;
                }
            }
            if (!matched_special) {
                u32 tgt_pos = nm::view::WrestlerView(tgt).posture();
                s32 pos_bit3 = (s32)(tgt_pos & 8u);
                move_slot = 0xCC;
                if (pos_bit3 != 0) {
                    matched_special = true;
                }
            }
            if (matched_special) {
                use_default_move = false;
            }
        }
        if (use_default_move) {
            u16 rf = nm::view::WrestlerView(rec2).run_flags();
            move_slot = ((rf & 4u) == 0) ? 0xC4 : 0xC0;
        }
        if (move_slot != 0xCC) {
            s32 stick_bit15 = (s32)(static_cast<u16>(nm::view::StepContextView(step).controls_held_recent()) & 0x8000u);
            if (stick_bit15 != 0) {
                move_slot += 2;
            }
        }
        native::gameplay_wrestler_set_move(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), nm::view::StepContextView(step).slot(), move_slot);
        native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 2);
        break;
    }
    case 1u: {
        s32 rec3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 move_rec = static_cast<s32>(P<void>(nm::view::WrestlerView(rec3).move_record()).a);
        s32 slot = nm::view::StepContextView(step).slot();
        s32 reach = nm::view::MoveRecordView(move_rec).reach();
        native::gameplay_wrestler_set_move(rec3, slot, reach);
        s32 rec4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(rec4).facing() = nm::view::WrestlerView(rec4).travel_angle();
        s32 rec5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(rec5).phase()) + 1u);
        nm::view::WrestlerView(rec5).phase() = (u32)next_phase;
        [[fallthrough]];
    }
    // Phase 2: start the strike animation and check who is in the way.
    case 2u: {
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        s32 rec6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation(rec6, file, 1);
        nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 i = 0;
        for (;;) {
            auto w = wrestlers[i];
            if (w.superstar_s() != -1 && (w.flags_8c() & 0x10u) != 0) {
                break;
            }
            i += 1;
            if (i >= wrestler_count) {
                break;
            }
        }
        if (i == wrestler_count) {
            s32 rec7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u16 ab2 = nm::view::WrestlerView(rec7).area_bits();
            s32 ab_bit0 = (s32)(ab2 & 1u);
            s32 ab_bit2 = (s32)(ab2 & 4u);
            bool do_check = false;
            if (ab_bit0 != 0) {
                u32 tgt2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                u16 tgt_ab = nm::view::WrestlerView(tgt2).area_bits();
                if ((tgt_ab & 3u) != 0) {
                    do_check = true;
                }
            }
            if (!do_check && ab_bit2 != 0) {
                u32 tgt3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                if ((nm::view::WrestlerView(tgt3).area_bits() & 4u) != 0) {
                    do_check = true;
                }
            }
            if (do_check) {
                s32 rec8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u32 tgt4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                u8 cf = nm::view::WrestlerView(rec8).control_flags() & nm::view::WrestlerView(tgt4).control_flags();
                if ((cf & 0x10u) != 0) {
                    s32 tgt_f80_bit3 = (s32)(nm::view::WrestlerView(tgt4).flags_80() & 8u);
                    if (tgt_f80_bit3 == 0 && (f64)nm::view::WrestlerView(rec8).target_distance() <= nm::f64_200_18()) {
                        s32 fac = nm::view::WrestlerView(rec8).facing();
                        s32 trav = nm::view::WrestlerView(rec8).travel_angle();
                        s32 mag = native::math_iabs(native::math_angle_difference(fac, trav));
                        if (mag < 0x72) {
                            s32 rec9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                            nm::view::WrestlerView(rec9).flags_8c() = (u16)(nm::view::WrestlerView(rec9).flags_8c() | 0x10u);
                        }
                    }
                }
            }
        }
        s32 rec10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(rec10).phase() = static_cast<u32>(nm::view::WrestlerView(rec10).phase()) + 1u;
        [[fallthrough]];
    }
    // Phase 3: look for a target in reach and apply the strike.
    case 3u: {
        s32 slot2 = nm::view::StepContextView(step).slot();
        s32 rec11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 mask = ~(*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot2 * 4)));
        nm::scene_word() = nm::scene_word() & mask;
        s32 strike_tgt = native::gla_find_strike_target(rec11, 0, 1);
        if (strike_tgt != -1) {
            s32 rec12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(rec12).phase() = static_cast<u32>(nm::view::WrestlerView(rec12).phase()) + 1u;
            s32 rec13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 m_idx = nm::view::WrestlerView(rec13).move_index();
            s32 lt_cb = (m_idx < 0xCB) ? 1 : 0;
            s32 hit_flags;
            if (m_idx != 0xCA) {
                if (lt_cb != 0) {
                    hit_flags = 0x10;
                    if (m_idx != 0xC8) {
                        hit_flags = 8;
                    }
                } else {
                    hit_flags = 0x4000;
                    if (m_idx != 0xCC) {
                        hit_flags = 8;
                    }
                }
            } else {
                hit_flags = 0x10;
            }
            native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), strike_tgt, hit_flags);
        }
        [[fallthrough]];
    }
    // Phase 4: follow through until the animation ends.
    case 4u:
        native::phys_keep_apart_during_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
        break;
    }
}

// func_80103310 (ai_plan_36_leave_ring)
// Computer-player plan 36 (leave the ring): walks to the ropes, goes through them to the apron
// or floor and waits there, abandoning the plan when the situation no longer fits.
void gce_ai_plan_36_leave_ring(void) {
    s32 ai_record = nm::ref<s32>(nm::addr::ai_record_now);
    s32 plan = nm::view::AiRecordView(ai_record).plan();
    if (plan == 0x24) {
        s32 match_rules = nm::match_rules();
        s32 match_rules_bit10 = match_rules & 0x400;
        if (match_rules_bit10 != 0) {
            native::ai_set_plan(0);
            return;
        }
    }

    s32 ai_record_now = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_record_now).plan_step());
    s32 plan_step_x4 = (s32)(plan_step * 4u);
    if (plan_step >= 6u) {
        return;
    }

    switch (plan_step) {
    // Step 0: check that leaving is allowed, then head for the nearest rope side.
    case 0: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 cur_plan = nm::view::AiRecordView(rec).plan();
        bool can_leave = (cur_plan != 0x24);
        if (!can_leave) {
            u32 scene_bits = nm::match_scene_bits();
            s32 scene_bit0 = (s32)(scene_bits & 1u);
            if (scene_bit0 == 0) {
                can_leave = true;
            } else {
                s32 participants = nm::taking_part_count();
                s32 under_4 = (participants < 4) ? 1 : 0;
                if (under_4 == 0) {
                    can_leave = true;
                }
            }
        }
        if (!can_leave) {
            native::ai_set_plan(0);
            return;
        }

        s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 quadrant = nm::view::AiRecordView(rec2).target_vector_quadrant();
        f32 dist = native::math_distance_to_rope_side(quadrant, (s32)nm::addr::ai_own_x);
        s32 rec3 = nm::ref<s32>(nm::addr::ai_record_now);
        if (nm::view::AiRecordView(rec3).plan() == 0x24) {
            s32 target = nm::ref<s32>(nm::addr::ai_target_now);
            if ((nm::view::WrestlerView(target).area_bits() & 1u) != 0) {
                dist = 0.0f;
            }
        }
        f64 limit = nm::f64_180_7();
        if ((f64)dist < limit) {
            nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = 8;
            s32 held = native::ctrl_ai_dpad_toward_target();
            s32 rec4 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec4).buttons_held() = (s16)held;
            nm::view::AiRecordView(rec4).plan_step() = 2u;
        } else {
            s32 rec4 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec4).buttons_held() = 4;
            nm::view::AiRecordView(rec4).plan_step() = 1u;
        }
        break;
    }
    // Step 1: react to the current situation while getting through the ropes.
    case 1: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        s32 below_5 = (own_sit < 5) ? 1 : 0;
        if (own_sit == 4) {
            native::ai_set_plan(0x77);
            return;
        }
        if (below_5 != 0) {
            if (own_sit != 2) {
                native::ai_set_plan(0);
                return;
            }
            nm::view::AiRecordView(rec).buttons_held() = 4;
        } else {
            if (own_sit != 0x31) {
                native::ai_set_plan(0);
                return;
            }
            f32 est = nm::view::AiRecordView(rec).estimate_of_68();
            if ((f64)est < nm::f64_160_33()) {
                s32 target_sit = nm::view::AiRecordView(rec).target_situation();
                s32 is_8 = (target_sit == 8) ? 1 : 0;
                if (target_sit == 0xB || is_8 != 0) {
                    s32 skill = nm::view::AiRecordView(rec).skill_chance();
                    if (native::core_chance_in_1000(skill) != 0) {
                        s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
                        nm::view::AiRecordView(rec2).plan_step() = 4u;
                    } else {
                        s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
                        nm::view::AiRecordView(rec2).plan_step() = 5;
                    }
                }
            }
        }
        break;
    }
    // Step 2: keep pressing toward the target until out of the ring.
    case 2: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(rec).buttons_pressed() = 8;
        s32 held = native::ctrl_ai_dpad_toward_target();
        s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec2).own_situation();
        nm::view::AiRecordView(rec2).buttons_held() = (s16)held;
        if (own_sit != 1) {
            if (own_sit == 0x31) {
                s32 next_step = (s32)(static_cast<u32>(nm::view::AiRecordView(rec2).plan_step()) + 1u);
                nm::view::AiRecordView(rec2).plan_step() = (u32)next_step;
            } else {
                native::ai_set_plan(0);
                return;
            }
        } else {
            s32 target = nm::ref<s32>(nm::addr::ai_target_now);
            s32 bit0 = (s32)(nm::view::WrestlerView(target).area_bits() & 1u);
            if (bit0 != 0) {
                native::ai_set_plan(0);
                return;
            }
        }
        break;
    }
    // Steps 3-5: outside; wait or re-engage depending on the target's situation.
    case 3: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 0x31) {
            native::ai_set_plan(0);
            return;
        }
        f32 est = nm::view::AiRecordView(rec).estimate_of_68();
        f64 limit = nm::f64_160_34();
        nm::view::AiRecordView(rec).buttons_held() = 8;
        if ((f64)est < limit) {
            s32 target_sit = nm::view::AiRecordView(rec).target_situation();
            s32 is_8 = (target_sit == 8) ? 1 : 0;
            if (target_sit == 0xB || is_8 != 0) {
                s32 skill = nm::view::AiRecordView(rec).skill_chance();
                if (native::core_chance_in_1000(skill) != 0) {
                    nm::view::AiRecordView(nm::ai_record_now()).plan_step() = 4u;
                } else {
                    s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(rec2).plan_step() = 5;
                }
            }
        }
        break;
    }
    case 4: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 0x31) {
            native::ai_set_plan(0);
            return;
        }
        s32 target_sit = nm::view::AiRecordView(rec).target_situation();
        if (target_sit == 0xB) {
            nm::view::AiRecordView(rec).buttons_held() = 0x20;
            rec = nm::ref<s32>(nm::addr::ai_record_now);
            target_sit = nm::view::AiRecordView(rec).target_situation();
        }
        if (target_sit == 8) {
            nm::view::AiRecordView(rec).buttons_held() = 0x10;
        }
        break;
    }
    case 5: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 0x31) {
            native::ai_set_plan(0);
            return;
        }
        break;
    }
    }
}

// func_801297E0 (wrestler_state_90_move_turnaround_man)
// Wrestler state 90 (man being turned around before a move). Plays his half of the turnaround,
// stays carried by the attacker, and then either goes into the move itself, breaks free, or is
// interrupted by a wall.
void gce_wrestler_state_90_move_turnaround_man(P<void> step) {
    P<void> his_rec = nm::view::StepContextView(step).his_record();
    nm::view::WrestlerView(his_rec).flags_80() = (u16)(nm::view::WrestlerView(his_rec).flags_80() | 1u);
    P<void> his_rec2 = nm::view::StepContextView(step).his_record();
    nm::view::WrestlerView(his_rec2).flags_8a() = (u16)(nm::view::WrestlerView(his_rec2).flags_8a() | 0x2000u);

    P<void> his_rec3 = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(his_rec3).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    // Phases 0-1: start the turnaround animation and stay carried by the attacker.
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 file = native::movex_anim((s32)nm::view::StepContextView(step).target_record(), 1);
            P<void> hr = nm::view::StepContextView(step).his_record();
            native::ama_start_animation((s32)hr, file, 2);
            P<void> hr2 = nm::view::StepContextView(step).his_record();
            s32 new_phase = nm::view::WrestlerView(hr2).phase() + 1;
            nm::view::WrestlerView(hr2).phase() = new_phase;
        }

        P<void> target_rec = nm::view::StepContextView(step).target_record();
        if ((nm::view::WrestlerView(target_rec).break_flags() & 0x40u) == 0) {
            P<void> hr = nm::view::StepContextView(step).his_record();
            P<void> tr = nm::view::StepContextView(step).target_record();
            native::core_push_out_of_walls_carrying((s32)hr, (s32)tr, 0, 0x3F800000, 2);
        }

        P<void> target_rec2 = nm::view::StepContextView(step).target_record();
        s32 break_bit3 = (s32)(nm::view::WrestlerView(target_rec2).break_flags() & 8u);
        if (break_bit3 != 0) {
            native::wh_clear_partner_links((s32)target_rec2);
            P<void> hr = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(hr).flags_88() = (u16)(nm::view::WrestlerView(hr).flags_88() | 4u);
            P<void> hr2 = nm::view::StepContextView(step).his_record();
            s32 target_slot = nm::view::StepContextView(step).target_slot();
            nm::view::WrestlerView(hr2).team_partner_slot() = target_slot;
            s32 file = native::movex_anim((s32)nm::view::StepContextView(step).his_record(), 0);
            P<void> hr3 = nm::view::StepContextView(step).his_record();
            native::ama_start_animation((s32)hr3, file, 1);
            native::ama_set_wrestler_state((s32)nm::view::StepContextView(step).his_record(), 0x55);
        } else {
            P<void> hr = nm::view::StepContextView(step).his_record();
            s32 anim_left = nm::view::WrestlerView(hr).anim_frames_left();
            if (anim_left <= 0) {
                s32 file = native::movex_anim((s32)target_rec2, 1);
                P<void> hr2 = nm::view::StepContextView(step).his_record();
                native::wh_restart_animation((s32)hr2, file, 3);
                P<void> hr3 = nm::view::StepContextView(step).his_record();
                s32 new_phase = nm::view::WrestlerView(hr3).phase() + 1;
                nm::view::WrestlerView(hr3).phase() = new_phase;
            }
        }
    // Phase 2: the turn is done; follow the move's flags into the next animation.
    } else if (phase == 2) {
        s32 anim_left = nm::view::WrestlerView(his_rec3).anim_frames_left();
        if (anim_left <= 0) {
            s32 file = native::movex_anim((s32)nm::view::StepContextView(step).target_record(), 1);
            P<void> hr = nm::view::StepContextView(step).his_record();
            native::wh_restart_animation((s32)hr, file, 0);
        }

        P<void> target_rec = nm::view::StepContextView(step).target_record();
        P<void> move_rec = nm::view::WrestlerView(target_rec).move_record();
        s32 move_flags = nm::view::MoveRecordView(move_rec).flags();
        P<void> wrestler;
        if ((move_flags & 0x1000) != 0) {
            if ((move_flags & 0x40000) != 0) {
                s32 body_point = nm::view::MoveRecordView(move_rec).body_point_10_s();
                P<void> hr = nm::view::StepContextView(step).his_record();
                s32 near_corner = native::agm_ring_corner_near((s32)(hr + ((body_point * 0xC) + 0x114)), 1);
                if (near_corner != -1) {
                    P<void> hr2 = nm::view::StepContextView(step).his_record();
                    if (near_corner == nm::view::WrestlerView(hr2).corner()) {
                        P<void> tr = nm::view::StepContextView(step).target_record();
                        nm::view::WrestlerView(tr).break_flags() = (u16)(nm::view::WrestlerView(tr).break_flags() | 1u);
                    }
                }
            }
            P<void> tr = nm::view::StepContextView(step).target_record();
            if ((nm::view::WrestlerView(tr).break_flags() & 0x40u) == 0) {
                P<void> hr = nm::view::StepContextView(step).his_record();
                P<void> tr2 = nm::view::StepContextView(step).target_record();
                native::core_push_out_of_walls_carrying((s32)hr, (s32)tr2, 0, 0x3F800000, 2);
            }
            wrestler = nm::view::StepContextView(step).target_record();
        } else {
            P<void> hr = nm::view::StepContextView(step).his_record();
            P<void> tr = nm::view::StepContextView(step).target_record();
            s32 walls_hit = native::core_push_out_of_walls_carrying((s32)hr, (s32)tr, 0, 0x3F800000, phase);
            wrestler = nm::view::StepContextView(step).target_record();
            if ((walls_hit & 0xFFFF) != 0) {
                P<void> mr = nm::view::WrestlerView(wrestler).move_record();
                if ((nm::view::MoveRecordView(mr).flags() & 0x40000) != 0) {
                    s32 corner = nm::view::WrestlerView(wrestler).corner();
                    u16 stick_bits = *P<u16>(nm::addr::side_stick_bits + (u32)(corner * 2));
                    if (((s32)stick_bits & walls_hit) != 0) {
                        nm::view::WrestlerView(wrestler).break_flags() = (u16)(nm::view::WrestlerView(wrestler).break_flags() | 1u);
                        wrestler = nm::view::StepContextView(step).target_record();
                    }
                }
            }
        }

        s32 break_bit1 = (s32)(nm::view::WrestlerView(wrestler).break_flags() & 2u);
        if (break_bit1 != 0) {
            s32 file = native::movex_anim((s32)wrestler, 3);
            P<void> hr = nm::view::StepContextView(step).his_record();
            native::ama_start_animation((s32)hr, file, 3);
            P<void> hr2 = nm::view::StepContextView(step).his_record();
            s32 new_phase = nm::view::WrestlerView(hr2).phase() + 1;
            nm::view::WrestlerView(hr2).phase() = new_phase;
        }
    } else if (phase_below_2 == 0) {
        // Phase 3: wait for the animation to end.
        if (phase == 3) {
            s32 effect_kind = nm::view::WrestlerView(his_rec3).effect_kind();
            if (effect_kind != 1) {
                P<void> tr = nm::view::StepContextView(step).target_record();
                s32 break_bit6 = (s32)(nm::view::WrestlerView(tr).break_flags() & 0x40u);
                if (break_bit6 == 0) {
                    native::ama_push_out_of_walls_with_partners((s32)his_rec3, (s32)tr, 0, 0);
                }
            }
            native::maf_on_animation_ending((s32)step, 0x7A00);
        }
    }
}

// func_800E4B60 (special_camera_shot)
// Sets up or updates a special (dramatic) match camera shot on a focus wrestler: picks a shot
// variant and angle when the shot changes, adjusts height and distance for the area and for men
// outside the ring, and eases the camera toward the result (or snaps when arg0 has bit 0x80).
void gce_special_camera_shot_pair(s32 arg0, u16 slot_a, u16 slot_b) {
    u32 max_slots = static_cast<u32>(nm_slot_count());
    u32 focus_slot = (u32)((s32)(s8)((u32)arg0 >> 8) - 1);
    s32 shot_id = arg0 & 0x3F;

    f32 at_x = 0.0f;
    f32 at_y = 0.0f;
    f32 at_z = 0.0f;
    if (focus_slot < max_slots) {
        u32 off = focus_slot * 0x14u;
        at_x = *P<f32>(nm::addr::slot_place_x + off);
        at_y = *P<f32>(nm::addr::slot_place_y + off);
        at_z = -*P<f32>(nm::addr::slot_place_z + off);
    }

    if (nm::result_up() == 0 && shot_id < 0x20) {
        u32 off0 = (u32)slot_a * 0x14u;
        u32 off1 = (u32)slot_b * 0x14u;
        f32 dx = *P<f32>(nm::addr::slot_place_x + off0) - *P<f32>(nm::addr::slot_place_x + off1);
        f32 dz = *P<f32>(nm::addr::slot_place_z + off0) - *P<f32>(nm::addr::slot_place_z + off1);
        f32 dist = native::math_sqrtf(static_cast<f32>((dx * dx) + (dz * dz)));
        if (dist > 200.0f) {
            dist = 200.0f;
        }
        f64 blend = (f64)(f32)((f64)dist * nm::f64_0p005());
        f64 keep_w = nm::ref<f64>(nm::addr::card_names_layout_three) - blend;
        f64 mid_w = blend * nm::f64_0p5_23();
        u32 off0_b = (u32)slot_a * 0x14u;
        u32 off1_b = (u32)slot_b * 0x14u;
        at_x = (f32)(((f64)at_x * keep_w) + ((f64)(*P<f32>(nm::addr::slot_place_x + off0_b) + *P<f32>(nm::addr::slot_place_x + off1_b)) * mid_w));
        at_y = (f32)(((f64)at_y * keep_w) + ((f64)(*P<f32>(nm::addr::slot_place_y + off0_b) + *P<f32>(nm::addr::slot_place_y + off1_b)) * mid_w));
        at_z = (f32)(((f64)at_z * keep_w) + ((f64)-(*P<f32>(nm::addr::slot_place_z + off0_b) + *P<f32>(nm::addr::slot_place_z + off1_b)) * mid_w));
    }

    f32 cur_angle = native::rom_wrap_radians(native::math_atan2f(static_cast<f32>(nm::camera_state() - nm::match_camera_at_x()), static_cast<f32>(nm::match_camera_eye_z() - nm::match_camera_at_z())));

    // New shot (or forced restart): pick the variant and starting angle.
    if (nm::special_camera_last_shot() != shot_id || (arg0 & 0x40) != 0) {
        nm::special_camera_last_shot() = (s16)shot_id;
        nm::special_camera_shot_variant() = (s16)shot_id;
        if (shot_id == 0x1A || shot_id == 0x1E) {
            nm::special_camera_shot_variant() = (s16)((native::math_next_random() % 6) + 0x14);
        }
        s32 variant = nm::special_camera_shot_variant();
        if (variant == 0x14 || variant == 0x17) {
            s32 rnd = native::math_next_random();
            if (rnd == (rnd / 5) * 5) {
                nm::special_camera_shot_variant() = 0x1A;
            }
        }
        if ((u32)(nm::ref<u16>(nm::addr::special_camera_shot_variant) - 0x1Fu) >= 2u) {
            u16 side_idx = nm::special_shot_side();
            f32 deg = (f32)(*P<u8>(nm::addr::special_shot_side_quarter_turns + (u32)side_idx) * 0x5A) - *P<f32>(nm::addr::wrestler_model_heading + (focus_slot * 0xB24u));
            f32 wrapped = native::rom_wrap_radians((f32)((f64)deg * nm::f64_pi_over_180()));
            u16 side_now = nm::special_shot_side();
            s32 area = nm::camera_area();
            nm::special_shot_angle() = wrapped;
            nm::special_shot_side() = (u16)((side_now + 1u) & 3u);
            if (area >= 0xA) {
                nm::special_shot_side() = 2u;
                nm::ref<s32>(nm::addr::special_shot_angle) = 0;
            }
            if (nm::result_up() == 0 && *P<s8>(nm::addr::anim_stream_pause_flag) == 0) {
                s32 rnd2 = native::math_next_random();
                nm::special_shot_random_offset() = *P<f32>(nm::addr::special_shot_rand_offsets + (u32)((rnd2 % 3) * 4));
            }
        } else {
            nm::special_shot_angle() = cur_angle;
            f32 y0 = *P<f32>(nm::addr::slot_place_y + ((u32)slot_a * 0x14u));
            f32 y1 = *P<f32>(nm::addr::slot_place_y + ((u32)slot_b * 0x14u));
            f32 dy = native::math_fabsf(static_cast<f32>(y0 - y1));
            bool set_flag = false;
            if (dy > 100.0f) {
                u32 foff = focus_slot * 0x14u;
                f32 fx = *P<f32>(nm::addr::slot_place_x + foff);
                f32 fz = *P<f32>(nm::addr::slot_place_z + foff);
                if ((s16)native::phys_inside_area_bounds(fx, fz) != 0) {
                    set_flag = true;
                }
            }
            nm::camera_pair_height_flag() = set_flag ? 1 : 0;
        }
    }

    s32 variant_now = nm::special_camera_shot_variant();
    s32 variant_off = variant_now * 2;
    s32 switch_key = (s32)(s16)(variant_now - 0x16);
    f32 shot_dist = (f32)*P<s16>(nm::addr::special_shot_distances + (u32)variant_off);
    f32 eye_y = (f32)*P<s16>(nm::addr::special_shot_eye_heights + (u32)variant_off);

    // Per-variant tweaks to the shot's height and angle.
    switch (switch_key) {
    case 0:
    case 3: {
        f32 dy = native::math_fabsf(static_cast<f32>(eye_y - at_y));
        f64 min_dy = nm::f64_50_3();
        if ((f64)dy < min_dy) {
            eye_y = (f32)((f64)eye_y + min_dy);
        }
        break;
    }
    case 9:
        if (nm::camera_pair_height_flag() != 0) {
            shot_dist -= 200.0f;
            eye_y = 100.0f;
            at_y += 50.0f;
        }
        [[fallthrough]];
    case 10: {
        f64 ang = (f64)nm::special_shot_angle() + nm::special_shot_f64_pi_over_180();
        at_y += 20.0f;
        nm::special_shot_angle() = native::rom_wrap_radians((f32)ang);
        break;
    }
    case 12: {
        f64 ang = ((f64)(-*P<f32>(nm::addr::wrestler_model_heading + (focus_slot * 0xB24u))) + nm::f64_30()) * nm::f64_pi_over_180_2();
        at_y += 40.0f;
        nm::special_shot_angle() = native::rom_wrap_radians((f32)ang);
        break;
    }
    case 11: {
        u32 bone_off = focus_slot * 0xB24u;
        f32 wrapped = native::rom_wrap_radians((f32)((f64)(-*P<f32>(nm::addr::wrestler_model_heading + bone_off)) * nm::special_shot_f64_pi_over_180_2()));
        at_y += 20.0f;
        f32 bone_y = *P<f32>(nm::addr::slot_bone_world_y + bone_off);
        nm::special_shot_angle() = wrapped;
        eye_y += bone_y;
        break;
    }
    case 13: {
        f64 ang = (f64)(-*P<f32>(nm::addr::wrestler_model_heading + (focus_slot * 0xB24u))) * nm::f64_pi_over_180_3();
        nm::special_shot_angle() = native::rom_wrap_radians((f32)ang);
        break;
    }
    case 14:
        at_y = 200.0f;
        at_z = -1250.0f;
        at_x = 0.0f;
        nm::ref<s32>(nm::addr::special_shot_angle) = 0;
        break;
    default:
        break;
    }

    f32 use_angle;
    if ((arg0 & 0x80) == 0) {
        f32 diff = nm::special_shot_angle() - cur_angle;
        f64 diff_d = (f64)diff;
        if (nm::special_shot_f64_pi() < diff_d) {
            diff = (f32)(diff_d - nm::f64_2_pi_6());
        } else if (diff_d < nm::special_shot_f64_minus_pi()) {
            diff = (f32)(diff_d + nm::f64_2_pi_7());
        }
        use_angle = (f32)((f64)cur_angle + ((f64)diff * nm::f64_0p5_24()));
    } else {
        use_angle = nm::special_shot_angle();
    }

    // Keep the shot sensible when the men are outside the area bounds or in a cage.
    if (shot_id < 0x20) {
        u32 off0 = (u32)slot_a * 0x14u;
        bool outside = ((s16)native::phys_inside_area_bounds(*P<f32>(nm::addr::slot_place_x + off0), *P<f32>(nm::addr::slot_place_z + off0)) == 0);
        if (!outside) {
            u32 off1 = (u32)slot_b * 0x14u;
            if ((s16)native::phys_inside_area_bounds(*P<f32>(nm::addr::slot_place_x + off1), *P<f32>(nm::addr::slot_place_z + off1)) == 0) {
                outside = true;
            }
        }
        if (outside) {
            f64 eye_y_d = (f64)eye_y;
            if (eye_y_d < nm::f64_120_2()) {
                eye_y = (f32)(eye_y_d + nm::f64_250());
            }
        }
        s32 s0 = (s32)slot_a;
        bool side_override = (*P<f32>(nm::addr::slot_bone_world_y + (u32)(s0 * 0xB24)) == 0.0f &&
                              nm::f64_280_6() <= (f64)*P<f32>(nm::addr::slot_place_z + (u32)(s0 * 0x14)));
        if (!side_override) {
            u32 s1 = (u32)slot_b;
            if (*P<f32>(nm::addr::slot_bone_world_y + (s1 * 0xB24u)) == 0.0f &&
                nm::f64_280_7() <= (f64)*P<f32>(nm::addr::slot_place_z + (s1 * 0x14u))) {
                side_override = true;
            }
        }
        if (side_override) {
            use_angle = *P<f32>(nm::addr::special_shot_side_angles + ((u32)nm::special_shot_side() * 4u));
        }
    } else {
        if (*P<f32>(nm::addr::slot_bone_world_y + (focus_slot * 0xB24u)) == 0.0f &&
            nm::f64_280_8() <= (f64)*P<f32>(nm::addr::slot_place_z + (focus_slot * 0x14u))) {
            use_angle = 0.0f;
        }
        if ((nm::match_flags() & 0x10000) != 0) {
            use_angle = 0.0f;
        }
    }

    // Place the eye on a circle around the target and ease (or snap) the camera to it.
    f32 eye_x = at_x + (shot_dist * native::math_sinf(use_angle));
    f32 eye_z = at_z + (shot_dist * native::math_cosf(use_angle));
    nm::match_camera_shot_eye_y() = eye_y;
    nm::match_camera_shot_at_x() = at_x;
    nm::match_camera_shot_at_y() = at_y;
    nm::match_camera_shot_at_z() = at_z;
    nm::camera_shot_eye() = eye_x;
    nm::match_camera_shot_eye_z() = eye_z;

    if ((arg0 & 0x80) == 0) {
        native::gta_ease_toward((s32)nm::addr::camera_shot_eye, (s32)nm::addr::camera_state);
        native::gta_ease_toward((s32)nm::addr::match_camera_shot_eye_y, (s32)nm::addr::match_camera_eye_y);
        native::gta_ease_toward((s32)nm::addr::match_camera_shot_eye_z, (s32)nm::addr::match_camera_eye_z);
        native::gta_ease_toward((s32)nm::addr::match_camera_shot_at_x, (s32)nm::addr::match_camera_at_x);
        native::gta_ease_toward((s32)nm::addr::match_camera_shot_at_y, (s32)nm::addr::match_camera_at_y);
        native::gta_ease_toward((s32)nm::addr::match_camera_shot_at_z, (s32)nm::addr::match_camera_at_z);
    } else {
        nm::camera_state() = eye_x;
        nm::match_camera_eye_y() = eye_y;
        nm::match_camera_eye_z() = eye_z;
        nm::match_camera_at_x() = at_x;
        nm::match_camera_at_y() = at_y;
        nm::match_camera_at_z() = at_z;
    }

    f32 cy = nm::match_camera_eye_y();
    f32 cz = nm::match_camera_eye_z();
    f32 ax = nm::match_camera_at_x();
    f32 ay = nm::match_camera_at_y();
    f32 az = nm::match_camera_at_z();
    nm::camera_copy() = nm::camera_state();
    nm::camera_copy_eye_y() = cy;
    nm::camera_copy_eye_z() = cz;
    nm::camera_copy_at_x() = ax;
    nm::camera_copy_at_y() = ay;
    nm::camera_copy_at_z() = az;
    native::cam_set_frame((s32)nm::addr::camera_copy);
}

void gce_special_camera_shot(s32 arg0, P<void> arg1) {
    gce_special_camera_shot_pair(arg0, nm::view::CameraPairView(arg1).slot_a(), nm::view::CameraPairView(arg1).slot_b());
}

// func_800F356C (ai_choose_on_apron_target_in_ring)
// Computer-player chooser for a man on the apron whose target is in the ring: tries the common
// overrides first (target switch, corner plan, helping a partner), then picks a plan from the
// target's situation, the player's skill chance and personality.
void gce_ai_choose_on_apron_target_in_ring(void) {
    s32 max_slots = nm_slot_count();
    if ((nm::match_rules() & 0x400) != 0 && (nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) != 0) {
        native::ai_set_plan(0x21);
        return;
    }

    // Common overrides shared by the choosers.
    if (native::gwm_ai_try_switch_target() != 0) {
        return;
    }
    if (native::gcf_ai_try_switch_target_in_tag_match() != 0) {
        return;
    }
    if (nm::view::AiRecordView(nm::ai_record_now()).target_situation() == 0x26 && native::ai_try_corner_plan() != 0) {
        return;
    }
    if (native::glc_ai_marked_man_check() != 0 && native::gwm_ai_choose_help_for_partner() != 0) {
        return;
    }
    if ((nm::match_flags() & 0x8000) != 0 && native::gam_ai_choose_at_target_in_two_man_move() != 0) {
        return;
    }

    if ((nm::view::AiRecordView(nm::ai_record_now()).ai_flags() & 0x20u) != 0) {
        native::gcf_ai_choose_on_apron_in_tag_match();
        return;
    }

    s32 dive_chance = 0;
    s32 opt_is_2 = native::ai_option_byte_is_2();
    s32 target_sit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
    P<void> ai_record;
    bool have_ai_record = false;

    // Choose by the target's current situation.
    switch (target_sit) {
    case 2:
    case 8:
    case 11:
        if (nm::view::WrestlerView(nm::ai_target_now()).target_slot() == nm::view::WrestlerView(nm::ai_wrestler_now()).slot() &&
            native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
            if (native::core_chance_in_1000(0x1C2) == 0) {
                native::ai_set_plan(7);
            } else {
                native::ai_set_plan(0x21);
            }
            return;
        }
        break;
    case 15:
    case 16:
    case 19:
        dive_chance = (opt_is_2 != 0) ? 0x320 : 0x12C;
        if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0 &&
            nm::view::AiRecordView(nm::ai_record_now()).target_down_time() >= 0x3D) {
            s32 p49_chance = *P<s16>(nm::addr::ai_apron_target_in_ring_plan_49_chances + (u32)(nm::ai_personality_2() * 2));
            if (native::core_chance_in_1000(p49_chance) != 0 &&
                (nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) == 0) {
                native::ai_set_plan(0x31);
                return;
            }
        }
        break;
    case 17:
    case 18:
        if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
            ai_record = nm::ai_record_now();
            have_ai_record = true;
            if ((f64)nm::view::AiRecordView(ai_record).estimate_of_68() < nm::f64_160_5()) {
                native::ai_pick_plan_from_table((s32)nm::addr::ai_apron_target_in_ring_near_plan_table);
                return;
            }
        }
        break;
    case 25:
    case 26:
        native::glc_ai_react_to_target_up_top();
        return;
    default:
        if ((u32)((u32)nm::ref<u8>(nm::addr::ai_personality) - 2u) < 2u &&
            native::core_chance_in_1000(0xC8) != 0 &&
            (s8)native::chs_was_recent_plan(0x21, 0xA) == 0 &&
            (s8)native::chs_was_recent_plan(0x22, 0xA) == 0) {
            native::ai_set_plan(0x23);
            return;
        }
        if (nm::f64_200_2() < (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68()) {
            s32 p49_chance = *P<s16>(nm::addr::ai_apron_target_in_ring_plan_49_chances + (u32)(nm::ai_personality_2() * 2));
            if (native::core_chance_in_1000(p49_chance) != 0 &&
                (s8)native::chs_was_recent_plan(0x31, 5) == 0) {
                native::ai_set_plan(0x31);
                return;
            }
            dive_chance = (opt_is_2 != 0) ? 0x258 : 0x12C;
        } else {
            dive_chance = (opt_is_2 != 0) ? 0x190 : 0xC8;
        }
        break;
    }

    if (!have_ai_record) {
        ai_record = nm::ai_record_now();
    }

    if (native::core_chance_in_1000(nm::view::AiRecordView(ai_record).skill_chance()) != 0) {
        if (nm::view::AiRecordView(nm::ai_record_now()).target_situation() == 0xF) {
            if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0) {
                if (native::core_chance_in_1000(dive_chance) != 0 &&
                    (nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).special_move_bits() & 0x400u) != 0 &&
                    native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                    return;
                }
                if ((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) != 0) {
                    native::ai_set_plan(0x21);
                    return;
                }
            }
            if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0 &&
                native::core_chance_in_1000(dive_chance) != 0) {
                s32 move_bits = nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits();
                if ((move_bits & 0x40040) == 0x40040) {
                    if (native::core_chance_in_1000(0x1F4) != 0) {
                        if (native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                            return;
                        }
                    } else {
                        native::ai_set_plan(0x43);
                        return;
                    }
                } else {
                    if ((move_bits & 0x40) != 0 && native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                        return;
                    }
                    if ((nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x40000) != 0) {
                        native::ai_set_plan(0x43);
                        return;
                    }
                }
            }
            if ((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) != 0) {
                native::ai_set_plan(0x21);
                return;
            }
        } else {
            if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0) {
                if (native::core_chance_in_1000(dive_chance) != 0) {
                    P<void> match_info = nm::view::WrestlerView(nm::ai_wrestler_now()).match_info();
                    if ((nm::view::MatchInfoView(match_info).ability_bits() & 0x0A000000) == 0x0A000000) {
                        if (native::core_chance_in_1000(0x1F4) != 0) {
                            if (native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                                return;
                            }
                        } else {
                            native::ai_set_plan(0x43);
                            return;
                        }
                    } else {
                        if (((static_cast<u32>(static_cast<s32>(nm::view::MatchInfoView(match_info).ability_bits())) >> 16) & 0x200u) != 0 && native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                            return;
                        }
                        if ((nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).special_move_bits() & 0x800u) != 0) {
                            native::ai_set_plan(0x43);
                            return;
                        }
                    }
                }
                if (nm::view::AiRecordView(nm::ai_record_now()).target_situation() == 0x10) {
                    if ((nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).special_move_bits() & 0x100u) != 0) {
                        native::ai_set_plan(2);
                        return;
                    }
                } else if ((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) != 0) {
                    native::ai_set_plan(0x21);
                    return;
                }
            }
            if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0 &&
                native::core_chance_in_1000(dive_chance) != 0) {
                s32 move_bits = nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits();
                if ((move_bits & 0x20020) == 0x20020) {
                    if (native::core_chance_in_1000(0x1F4) != 0) {
                        if (native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                            return;
                        }
                    } else {
                        native::ai_set_plan(0x43);
                        return;
                    }
                } else {
                    if ((move_bits & 0x20) != 0 && native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                        return;
                    }
                    if ((nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x20000) != 0) {
                        native::ai_set_plan(0x43);
                        return;
                    }
                }
            }
            if ((f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68() < nm::f64_160_6()) {
                s32 near_chance = *P<s16>(nm::addr::ai_apron_target_in_ring_near_chances + (u32)(nm::ai_chance_index() * 2));
                if (native::core_chance_in_1000(near_chance) != 0) {
                    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).own_spirit_estimate() * 0xA) != 0) {
                        native::ai_pick_plan_from_table((s32)nm::addr::ai_apron_target_in_ring_near_plan_table);
                    } else {
                        native::ai_pick_plan_from_table((s32)nm::addr::ai_apron_target_in_ring_plan_table);
                    }
                    return;
                }
            }
        }
    }

    // Fallbacks: sometimes circle around, otherwise re-enter or wait.
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0 &&
        (u32)((u32)nm::ref<u8>(nm::addr::ai_personality) - 2u) < 2u &&
        native::core_chance_in_1000(0x1F4) != 0 &&
        (s8)native::chs_was_recent_plan(0x21, 0xA) == 0 &&
        (s8)native::chs_was_recent_plan(0x22, 0xA) == 0) {
        native::ai_set_plan(0x23);
        return;
    }

    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) != 0) {
        native::ai_set_plan(0x21);
    }

    if ((nm::match_flags() & 0x1000) != 0) {
        nm::view::WrestlerView wrestlers(nm::first_wrestler());
        s32 i = 0;
        do {
            auto w = wrestlers[i];
            i += 1;
            if (w.superstar_s() != -1 &&
                (w.control_flags() & 2u) != 0 &&
                (w.run_in_bits() & 2u) != 0) {
                native::ai_set_plan(0x21);
                return;
            }
        } while (i < max_slots);
    }
}

// func_80125314 (costume_copy_page_run)
// Per-frame handler for the editor's costume copy page: Up/Down moves the cursor over the
// choices, Start and A act on the highlighted one, and B (or finishing) returns to the superstar
// select with the original superstar remembered.
void gce_costume_copy_page_run(P<void> editor) {
    s32 page = nm::view::EditorStateView(editor).page();
    u8 no_choice = nm::costume_copy_no_choice();
    s32 start_cursor = nm::view::EditorPageView(page).cursor();

    // Cursor movement and Start shortcut while a choice is available.
    if (no_choice == 0) {
        if ((nm::view::EditorStateView(editor).repeating() & 0x400u) != 0) {
            s32 limit = nm::editor_cursor_limit();
            s8 row_val;
            do {
                s32 p = nm::view::EditorStateView(editor).page();
                s32 next = nm::view::EditorPageView(p).cursor() + 1;
                nm::view::EditorPageView(p).cursor() = next;
                if (limit < next) {
                    nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() = 0;
                }
                s32 cur = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
                row_val = *P<s8>(nm::addr::costume_copy_rows + (u32)cur);
            } while (row_val == -1);
        }
        if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0) {
            s32 limit = nm::editor_cursor_limit();
            s8 row_val;
            do {
                s32 p = nm::view::EditorStateView(editor).page();
                s32 prev = nm::view::EditorPageView(p).cursor() - 1;
                nm::view::EditorPageView(p).cursor() = prev;
                if (prev < 0) {
                    nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() = limit;
                }
                s32 cur = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
                row_val = *P<s8>(nm::addr::costume_copy_rows + (u32)cur);
            } while (row_val == -1);
        }
        if ((nm::view::EditorStateView(editor).pressed() & 0x1000u) != 0) {
            s32 p = nm::view::EditorStateView(editor).page();
            s32 limit = nm::editor_cursor_limit();
            if (nm::view::EditorPageView(p).cursor() != limit) {
                nm::view::EditorPageView(p).cursor() = limit;
            } else {
                nm::view::EditorStateView(editor).pressed() = 0x8000u;
            }
        }

        s32 cur_cursor = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
        if (cur_cursor != start_cursor) {
            native::menu_play_sound_panned(0x401, 0x80);
            s32 limit1 = nm::editor_cursor_limit();
            if (start_cursor == limit1) {
                native::gwm_menu_widget_command(1, 0x16, 8, -0x505051, 0, 0);
            }
            s32 cur2 = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
            s32 limit2 = nm::editor_cursor_limit();
            if (cur2 == limit2) {
                native::gwm_menu_widget_command(1, 0x16, 8, -1, 0, 0);
            }
            s32 p = nm::view::EditorStateView(editor).page();
            s32 cur3 = nm::view::EditorPageView(p).cursor();
            native::gwm_widget_glide_to(0, 0xA, 2, 90.0f, ((f32)cur3 * 20.0f) + 75.0f, 0);
        }
    } else {
        if ((nm::view::EditorStateView(editor).pressed() & 0x1000u) != 0) {
            nm::view::EditorStateView(editor).pressed() = 0x8000u;
        }
    }

    u16 pressed = nm::view::EditorStateView(editor).pressed();
    s32 pressed_a = (s32)(pressed & 0x8000u);
    s32 pressed_b = (s32)(pressed & 0x4000u);
    bool go_back = false;
    s32 editor_page = 0;
    s32 back_id = 0;
    s32 back_costume = 0;

    // A: act on the highlighted row.
    if (pressed_a != 0) {
        s32 cur = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
        s32 limit = nm::editor_cursor_limit();
        if (cur == limit) {
            native::menu_play_sound_panned(0x413, 0x80);
            u8 no_choice2 = nm::costume_copy_no_choice();
            if (no_choice2 != 0) {
                s32 i = 0;
                s32 loop_again;
                do {
                    s32 superstar = nm::view::EditorStateView(editor).superstar();
                    s32 from_id = nm::select_held_id();
                    s32 from_costume = nm::select_held_costume();
                    s32 to_costume = i;
                    i += 1;
                    native::rom_copy_superstar_costume(superstar, to_costume, from_id, from_costume, P<void>(nm::addr::costume_copy_rows));
                    loop_again = (i < 4) ? 1 : 0;
                } while (loop_again != 0);
            } else {
                s32 superstar = nm::view::EditorStateView(editor).superstar();
                s32 from_id = nm::select_held_id();
                s32 from_costume = nm::select_held_costume();
                native::rom_copy_superstar_costume(superstar, nm::view::EditorStateView(editor).costume(), from_id, from_costume, P<void>(nm::addr::costume_copy_rows));
            }
            native::roster_save_one(nm::view::EditorStateView(editor).superstar());
            editor_page = nm::view::EditorStateView(editor).page();
            back_id = nm::view::EditorStateView(editor).superstar();
            back_costume = nm::view::EditorStateView(editor).costume();
            go_back = true;
        } else {
            native::menu_play_sound_panned(0x402, 0x80);
            s32 cur1 = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
            *P<s8>(nm::addr::costume_copy_rows + (u32)cur1) = (s8)(*P<u8>(nm::addr::costume_copy_rows + (u32)cur1) ^ 1u);
            s32 cur2 = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
            s32 entry = *P<s8>(nm::addr::costume_copy_rows + (u32)cur2);
            s32 row_cursor;
            s32 colour;
            if (entry != 0) {
                native::gwm_menu_widget_command(1, cur2 + 0x10, 0, 5, 0, 0);
                s32 p = nm::view::EditorStateView(editor).page();
                row_cursor = nm::view::EditorPageView(p).cursor();
                colour = -1;
            } else {
                native::gwm_menu_widget_command(1, cur2 + 0x10, 0, 0x80, 0, 0);
                s32 p = nm::view::EditorStateView(editor).page();
                row_cursor = nm::view::EditorPageView(p).cursor();
                colour = -0x505051;
            }
            native::gwm_menu_widget_command(1, (row_cursor * 2) + 5, 8, colour, 0, 0);
        }
    } else {
        if (pressed_b != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            s32 widget_id = *P<s32>(nm::addr::costume_copy_widget_id);
            native::gwm_menu_widget_command(1, widget_id, 0xF, 5, 0, 3);
            editor_page = nm::view::EditorStateView(editor).page();
            back_id = nm::select_held_id();
            back_costume = nm::select_held_costume();
            go_back = true;
        }
    }

    // Leave the page, remembering which superstar to return to.
    if (go_back) {
        s32 back_page = nm::view::EditorPageView(editor_page).back_page();
        nm::view::EditorStateView(editor).page() = back_page;
        native::mn_remember_select_superstar(back_id, back_costume);
    }
}

// func_80017780 (play_wrestler_sound)
// Plays a sound on behalf of a wrestler slot. Voice/crowd ids of 0x100+ are first translated,
// the volume falls off with distance from the camera, some sounds are skipped while already
// playing or in certain areas, and a few trigger an arena shake.
void crowd_audio_cheer(int level, int sound_id);

void gce_play_wrestler_sound(s32 slot, u32 sound) {
    u32 sound_id;
    // Ids of 0x100 and above are remapped depending on who made the sound and where he is.
    if ((s16)sound >= 0x100) {
        s32 slot_s16 = (s16)slot;
        u8 human_flag = *P<u8>(nm::addr::slot_human_flags + (u32)slot_s16);
        s32 sound_now = (s32)(sound - 0x100u);
        if (human_flag != 0 && ((u32)sound_now & 0xFFFFu) < 0x39u) {
            u8 pattern = *P<u8>(nm::addr::wrestler_sound_rumble_patterns + (u32)(s32)(s16)sound_now);
            s32 slot_x4 = slot_s16 * 4;
            if (pattern != 0) {
                native::wr_queue_rumble((s32)*P<s8>(nm::addr::slot_controller_in_match_byte + (u32)slot_x4), (s32)*P<s8>(nm::addr::wrestler_rumble_pulses + (u32)pattern), (s32)*P<s8>(nm::addr::wrestler_rumble_on_frames + (u32)pattern), (s32)*P<s8>(nm::addr::wrestler_rumble_off_frames + (u32)pattern));
            }
        }

        s32 slot_s16_b = (s16)slot;
        s32 slot_off = slot_s16_b * 0xB24;
        f32 wx = *P<f32>(nm::addr::wrestler_place_x + (u32)slot_off);
        f32 wz = *P<f32>(nm::addr::wrestler_place_z + (u32)slot_off);
        s16 in_bounds = (s16)native::phys_inside_area_bounds(wx, wz);
        s32 sound_minus_24 = sound_now - 0x18;
        s32 sound_minus_69;
        if (in_bounds == 0) {
            s32 sound_s16 = (s16)sound_now;
            s32 sm24 = sound_now - 0x18;
            if (sound_s16 == 6 || sound_s16 == 0xD) {
                sound_now = 0;
            } else {
                s32 below_28 = (sound_s16 < 0x1C) ? 1 : 0;
                if (((u32)sm24 & 0xFFFFu) < 6u) {
                    s32 remap_bit = (sound_s16 >= 0x1C) ? 9 : 0;
                    sound_now = remap_bit | 8;
                } else {
                }
            }
            sound_minus_69 = sound_now - 0x45;
        } else {
            u32 sm24_low = (u32)sound_minus_24 & 0xFFFFu;
            sound_minus_69 = sound_now - 0x45;
            if (sm24_low < 6u) {
                native::phys_bounce_ring((s32)sm24_low);
                sound_minus_69 = sound_now - 0x45;
            }
        }

        u32 sound_low = (u32)sound_now & 0xFFFFu;
        if (((u32)sound_minus_69 & 0xFFFFu) < 0x14u) {
            native::crowd_cue((s32)(s16)sound_now);
            sound_now = 0;
            sound_low = 0u;
        }

        if (sound_low < 0x7Fu) {
            sound_id = *P<u16>(nm::addr::crowd_cue_sounds + (u32)((s32)(s16)sound_now * 2));
        } else {
            sound_id = 0xFFFFFFFFu;
        }

        if (((u32)(sound_now - 0x21) & 0xFFFFu) < 2u) {
            s32 handle_off = (s32)(s16)sound_id * 4;
            s32 handle = *P<s32>(nm::addr::sound_handles + (u32)handle_off);
            if ((s16)native::aud_sound_is_playing(handle) == 1) {
                sound_id = 0xFFFFFFFFu;
            }
        }
    } else {
        sound_id = sound;
    }

    s32 sid_sh16 = (s32)(sound_id << 16);
    if ((s16)sound_id == 0x2E) {
        if ((s16)native::aud_sound_is_playing(nm::sound_handles_46()) == 1) {
            sound_id = 0xFFFFFFFFu;
        }
        sid_sh16 = (s32)(sound_id << 16);
    }

    if ((s16)sound_id >= 0xAB) {
        if ((native::wh_slot_descriptor_bit_10_clear((s32)(s16)slot) & 0xFF) != 0) {
            sound_id = 0xFFFFFFFFu;
        }
        sid_sh16 = (s32)(sound_id << 16);
    }

    if (sid_sh16 < 0) {
        return;
    }

    s32 area = nm::camera_area();
    s32 area_reverb = 0;
    // Work out the volume from the distance between the wrestler and the camera eye.
    if (area >= 0x14) {
        area_reverb = (s32)(s8)*P<u8>(nm::addr::ambient_sound_handle + (u32)area);
    }

    s32 sid_s16 = (s16)sound_id;
    s32 volume_now;
    s32 stereo_pan = 0x80;
    if (sid_s16 != 0x15) {
        nm::Vec3f eye = native::cam_read_eye_native();
        nm::Vec3f tgt = native::cam_read_target_native();
        s32 slot_s16 = (s16)slot;
        s32 slot_off = slot_s16 * 0xB24;
        const f32 wx = *P<f32>(nm::addr::wrestler_place_x + (u32)slot_off);
        const f32 wz = *P<f32>(nm::addr::wrestler_place_z + (u32)slot_off);
        f32 dx = eye.x - wx;
        f32 dz = eye.z + wz;
        f32 dist = native::math_sqrtf(static_cast<f32>((dx * dx) + (dz * dz)));
        f64 d500 = nm::f64_500();
        f64 d0004 = nm::f64_0p0004();
        f64 d1 = nm::f64_1_4();
        f64 d32 = nm::f64_32();
        s32 dist_vol = LIFT_TRUNC_W_D((d1 - (((f64)dist - d500) * d0004)) * d32);
        volume_now = dist_vol + 0x60;
        if ((s16)volume_now >= 0x81) {
            volume_now = 0x80;
        }
        // Spatial stereo pan from wrestler horizontal position projected onto camera-right vector
        // (gated by F2 Sound Options -> SPATIAL STEREO SFX).
        if (::arcade_sfx_stereo_pan_enabled()) {
            const f32 fx = tgt.x - eye.x;
            const f32 fz = tgt.z - eye.z;
            const f32 flen = native::math_sqrtf(fx * fx + fz * fz);
            if (flen > 1.0f) {
                const f32 rx = -fz / flen;
                const f32 rz = fx / flen;
                const f32 rel_x = wx - eye.x;
                const f32 rel_z = -wz - eye.z;
                const f32 right_proj = rel_x * rx + rel_z * rz;
                f32 pan_norm = right_proj / 240.0f;
                if (pan_norm < -1.0f) pan_norm = -1.0f;
                if (pan_norm > 1.0f) pan_norm = 1.0f;
                // Subtle natural stereo spread [0x48 .. 0xB8] around center 0x80.
                stereo_pan = 0x80 + static_cast<s32>(pan_norm * 56.0f);
            }
        }
    } else {
        volume_now = 0x80;
    }

    s32 sid_s16_2 = (s16)sound_id;
    s32 sound_minus_38;
    // Play it, with reverb and special handling for a few ids.
    if (sid_s16_2 < 0xB5) {
        if (sid_s16_2 == 0x21) {
            if ((native::wh_slot_descriptor_bit_10_clear((s32)(s16)slot) & 0xFF) != 0) {
                sound_id = 0x23u;
            }
        }
        s32 sid_play = (s16)sound_id;
        s32 vol = (s16)volume_now;
        s32 handle = native::aud_play_sound(sid_play, vol, stereo_pan, 0, -1);
        *P<s32>(nm::addr::sound_handles + (u32)(sid_play * 4)) = handle;
        // Sync visual crowd directly to direct-played crowd cheers, kickout pops, and pin-count chants.
        if (sid_play == 0x49 || sid_play == 0x4D || sid_play == 0x4E || sid_play == 0x56) {
            native::crowd_audio_cheer(3, sid_play);
        } else if (sid_play == 0x46 || sid_play == 0x48 || sid_play == 0x55) {
            native::crowd_audio_cheer(2, sid_play);
        } else if (sid_play == 0x54) {
            native::crowd_audio_cheer(1, sid_play);
        }
        s32 reverb_s16 = (s16)area_reverb;
        if (reverb_s16 != 0 && (handle & 0x7F000000) != 0x5F000000) {
            native::awa_set_sound_reverb_send(handle, reverb_s16);
        }
        sound_minus_38 = (s32)(sound_id - 0x26u);
        if (sid_play == 0x20) {
            s32 slot_s16 = (s16)slot;
            s8 spirit_shown = *P<s8>(nm::addr::model_slot_spirit + (u32)slot_s16);
            sound_minus_38 = (s32)(sound_id - 0x26u);
            if (spirit_shown < 0x14) {
                sound_id = 0xB4u;
                s32 clear_bit = native::wh_slot_descriptor_bit_10_clear(slot_s16) & 0xFF;
                if (clear_bit == 0) {
                    sound_id = 0xB3u;
                }
                s32 sid_play2 = (s16)sound_id;
                s32 handle2 = native::aud_play_sound(sid_play2, vol, stereo_pan, 0, -1);
                *P<s32>(nm::addr::sound_handles + (u32)(sid_play2 * 4)) = handle2;
                if (reverb_s16 != 0 && (handle2 & 0x7F000000) != 0x5F000000) {
                    native::awa_set_sound_reverb_send(handle2, reverb_s16);
                }
                sound_minus_38 = (s32)(sound_id - 0x26u);
            }
        }
    } else {
        sound_minus_38 = (s32)(sound_id - 0x26u);
    }

    s32 is_shake = (((u32)sound_minus_38 & 0xFFFFu) < 2u) ? 1 : 0;
    // Heavy impacts also shake the arena.
    if (is_shake != 0) {
        native::util_start_arena_shake(0x14);
    }
}

// func_8011BAC4 (wrestler_state_17_19_grapple_walk_along_ropes)
// Wrestler states 17/19 (walking a grappled man along the ropes). Picks the walk direction from
// the D-pad, slides the pair into place, walks until the end of the ropes, an obstacle or a
// break, then plays the ending animation.
void gce_wrestler_state_17_19_grapple_walk_along_ropes(P<void> step) {
    s32 his_rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_rec).phase();
    s32 phase_x4 = (s32)((u32)phase * 4u);
    if ((u32)phase >= 5u) {
        return;
    }

    bool advance_phase = false;
    switch (phase) {
    // Phase 0: choose direction and animation, and start sliding into position.
    case 0: {
        s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if (nm::view::WrestlerView(hr).state() == 0x11) {
            s32 tr = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(hr).corner() = (s16)nm::view::WrestlerView(tr).zone_index();
        } else {
            nm::view::WrestlerView(hr).corner() = (s16)nm::view::WrestlerView(hr).zone_index();
        }

        s32 slot = nm::view::StepContextView(step).slot();
        u16 stick_heading = static_cast<u16>(nm::view::StepContextView(step).controls_held_recent());
        s32 slot_x2 = slot * 2;
        *P<u16>(nm::addr::grapple_rope_walk_heading + (u32)slot_x2) = stick_heading;

        s32 slot2 = nm::view::StepContextView(step).slot();
        s32 hr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 dpad_ptr = (s32)(nm::addr::grapple_rope_walk_heading + (u32)(slot2 * 2));
        if (native::gam_rope_walk_direction(hr2, tr2, dpad_ptr) != 0) {
            s32 hr3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr3).break_flags() = (u16)(nm::view::WrestlerView(hr3).break_flags() | 1u);
        }

        s32 hr4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 state2 = nm::view::WrestlerView(hr4).state();
        u16 bflags = nm::view::WrestlerView(hr4).break_flags();
        s32 base_mask = (state2 != 0x11) ? 0x2EF8 : 0;
        s32 bit0 = (s32)(bflags & 1u);
        s32 anim = base_mask | 0x2EE8;
        if (bit0 != 0) {
            anim += 8;
        }
        native::ama_start_animation(hr4, anim, 2);

        s32 slot3 = nm::view::StepContextView(step).slot();
        s32 hr5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 slot_off = slot3 * 2;
        u16 dpad2 = *P<u16>(nm::addr::grapple_rope_walk_heading + (u32)slot_off);
        native::glc2_start_placement_slide(hr5, 0, (s32)dpad2);
        advance_phase = true;
        break;
    }
    // Phase 1: finish the placement slide.
    case 1: {
        native::chs_step_timed_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a));
        s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 anim_left = nm::view::WrestlerView(hr).anim_frames_left();
        if (anim_left <= 0) {
            s32 delta = ((nm::view::WrestlerView(hr).break_flags() & 1u) == 0) ? -0x400 : 0x400;
            s32 new_facing = native::math_add_angles(nm::view::WrestlerView(hr).facing(), delta);
            s32 hr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr2).facing() = new_facing;
            s32 hr3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 anim_file = nm::view::WrestlerView(hr3).anim_file();
            native::ama_start_animation(hr3, anim_file + 2, 1);
            s32 slot_x2 = nm::view::StepContextView(step).slot() * 2;
            s32 side = native::ctrl_dpad_side((s32)*P<u16>(nm::addr::grapple_rope_walk_heading + (u32)slot_x2));
            s32 hr4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            f32 step_len = native::caa_walk_step_length(P<void>((u32)hr4), 0x40);
            s32 angle = *P<s32>(nm::addr::side_angles + (u32)(side * 4));
            s32 hr5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 out = hr5 + 0x288;
            u32 len_bits;
            std::memcpy(&len_bits, &step_len, 4);
            native::math_vector_from_angle(angle, nm_arg<f32>((s32)len_bits), out);
            advance_phase = true;
        }
        break;
    }
    // Phase 2: walk both men along the ropes until something stops them.
    case 2: {
        s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::qcs_move_wrestler_by(hr, hr + 0x288);
        native::qcs_move_wrestler_by(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0x288);

        s32 slot_x2 = nm::view::StepContextView(step).slot() * 2;
        s32 hr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        u16 dpad3 = *P<u16>(nm::addr::grapple_rope_walk_heading + (u32)slot_x2);
        s32 at_end = native::glc_rope_walk_at_end(hr2, tr2, (s32)dpad3);
        if (at_end != 0) {
            s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 new_bf = (s32)(nm::view::WrestlerView(w).break_flags() | ((at_end == 1) ? 2u : 4u));
            nm::view::WrestlerView(w).break_flags() = (s16)new_bf;
        }

        if (native::eng_blocked_ahead(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a))) != 0) {
            s32 hr3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr3).break_flags() = (u16)(nm::view::WrestlerView(hr3).break_flags() | 4u);
        }

        s32 wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u16 bflags = nm::view::WrestlerView(wrestler).break_flags();
        if ((bflags & 2u) != 0) {
            s32 tr3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            u16 cleared = (u16)(bflags & 0xFFFDu);
            if ((nm::view::WrestlerView(tr3).tie_up_bits() & 4u) == 0) {
                s32 anim_file = nm::view::WrestlerView(wrestler).anim_file();
                native::ama_start_animation(wrestler, anim_file + 2, 3);
                advance_phase = true;
                break;
            }
            nm::view::WrestlerView(wrestler).break_flags() = cleared;
            s32 hr4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr4).break_flags() = (u16)(nm::view::WrestlerView(hr4).break_flags() | 4u);
            wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }

        s32 bit2 = (s32)(nm::view::WrestlerView(wrestler).break_flags() & 4u);
        if (bit2 != 0) {
            native::ama_start_animation(wrestler, static_cast<u32>((s32)nm::view::WrestlerView(wrestler).anim_file() + 4), 3);
            s32 hr5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 new_phase = nm::view::WrestlerView(hr5).phase() + 2;
            nm::view::WrestlerView(hr5).phase() = new_phase;
        }
        break;
    }
    // Phases 3-4: ending animations.
    case 3:
        native::maf_on_animation_ending((s32)step, 0x80);
        break;
    case 4:
        native::maf_on_animation_ending((s32)step, 0x200);
        break;
    }

    if (advance_phase) {
        s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 new_phase = nm::view::WrestlerView(hr).phase() + 1;
        nm::view::WrestlerView(hr).phase() = new_phase;
    }
}

// func_8013DA8C (try_c_up_at_ropes)
// Handles C-Up near a wall, rope, turnbuckle, cage or other climbable edge: depending on the
// nearest wall's kind and the direction held, starts the matching climb, exit, entry or taunt
// state. Returns non-zero when an action was started.
s32 gce_try_c_up_at_ropes(P<void> step) {
    P<void> his_record = nm::view::StepContextView(step).his_record();
    // Never let stock ring-apron / rope C-Up actions fire while standing on the HIAC roof (prevents 1-frame upward clip!).
    if (native::hiac_is_active()) {
        const s32 hiac_s = static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(his_record).slot()));
        if (native::hiac_slot_is_on_roof(hiac_s)) return 0;
    }
    // C-Up pressed: test the nearest wall's kind against the held direction.
    if ((nm::view::StepContextView(step).controls_pressed() & 8u) != 0) {
        P<void> nearest_wall = nm::view::WrestlerView(his_record).nearest_wall();
        u16 wall_kind = nm::view::WallRecordView(nearest_wall).kind();
        // Native In-Crowd Fighting: C-Up + D-pad toward an open barricade climbs/vaults over into the crowd (or back to ringside).
        if ((nm::view::WrestlerView(his_record).area_bits() & 4u) != 0 &&
            (nm::view::WallRecordView(nearest_wall).flags() & crowd_brawl::kWallBarricadeVault) != 0 &&
            (wall_kind & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0) {
            if (native::crowd_try_start_barricade_vault(step, nearest_wall.a)) {
                return 1;
            }
        }
        if ((wall_kind & 2u) != 0 && (nm::view::WallRecordView(nearest_wall).flags() & 4u) != 0) {
            s32 dpad_match = (s32)(wall_kind & (nm::view::StepContextView(step).controls_held() & 0xF00u));
            if (dpad_match != 0) {
                nm::view::WrestlerView(his_record).corner() = (s16)native::ctrl_dpad_side(dpad_match);
                if (native::gam_try_corner_tag((s32)step) == 0) {
                    native::wh_change_state((s32)his_record, 0x6E);
                }
                return 1;
            }
        }

        u16 wall_kind2 = nm::view::WallRecordView(nm::view::WrestlerView(his_record).nearest_wall()).kind();
        if ((wall_kind2 & 4u) != 0 && (wall_kind2 & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0) {
            if (native::wr_exempt_from_rule_400((s32)his_record) != 0 &&
                (nm::view::WallRecordView(nm::view::WrestlerView(his_record).nearest_wall()).flags() & 4u) != 0) {
                s32 zone = nm::view::WrestlerView(his_record).zone_index();
                if (zone >= 0) {
                    if (zone >= 2) {
                        if (zone < 4 && native::phys_no_one_at_ring_steps(1) != 0 &&
                            (nm::backstage_intact_bits() & 2u) != 0) {
                            s32 zone_now = nm::view::WrestlerView(his_record).zone_index();
                            if ((zone_now == 2 && (f64)nm::view::WrestlerView(his_record).x() < nm::f64_minus_175()) ||
                                (zone_now == 3 && (f64)nm::view::WrestlerView(his_record).z() < nm::f64_minus_175_2())) {
                                u16 held_dpad = (u16)(nm::view::StepContextView(step).controls_held() & 0xF00u);
                                bool matched = false;
                                for (s32 i = 0; i < 3; ++i) {
                                    if (held_dpad == *P<u16>(nm::addr::rope_exit_steps_sticks_zone_2 + (u32)(i * 2))) {
                                        matched = true;
                                        break;
                                    }
                                }
                                if (matched) {
                                    native::wh_change_state((s32)his_record, 0x6E);
                                    nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 8u);
                                    return 1;
                                }
                            }
                        }
                    } else if (native::phys_no_one_at_ring_steps(0) != 0 &&
                               (nm::backstage_intact_bits() & 1u) != 0) {
                        s32 zone_now = nm::view::WrestlerView(his_record).zone_index();
                        if ((zone_now == 0 && nm::f64_175_6() < (f64)nm::view::WrestlerView(his_record).x()) ||
                            (zone_now == 1 && nm::f64_175_7() < (f64)nm::view::WrestlerView(his_record).z())) {
                            u16 held_dpad = (u16)(nm::view::StepContextView(step).controls_held() & 0xF00u);
                            bool matched = false;
                            for (s32 j = 0; j < 3; ++j) {
                                if (held_dpad == *P<u16>(nm::addr::rope_exit_steps_sticks_zone_0 + (u32)(j * 2))) {
                                    matched = true;
                                    break;
                                }
                            }
                            if (matched) {
                                native::wh_change_state((s32)his_record, 0x6E);
                                nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 4u);
                                return 1;
                            }
                        }
                    }
                }
            }

            if ((nm::view::WallRecordView(nm::view::WrestlerView(his_record).nearest_wall()).flags() & 8u) != 0) {
                if ((nm::match_flags() & 0x2000) != 0) {
                    if (native::gam_try_corner_tag((s32)step) != 0) {
                        return 1;
                    }
                    if (native::gcf_may_enter_ring((s32)his_record) == 0) {
                        if (native::pmc_try_tag_corner_wait((s32)his_record) != 0) {
                            return 1;
                        }
                    } else {
                        native::chs_retarget_from_paired_man((s32)his_record);
                    }
                }
                if (native::gcf_may_enter_ring((s32)his_record) != 0) {
                    native::wh_change_state((s32)his_record, 0x6F);
                    return 1;
                }
            }

            if ((nm::view::WallRecordView(nm::view::WrestlerView(his_record).nearest_wall()).flags() & 4u) != 0 &&
                native::wr_exempt_from_rule_400((s32)his_record) != 0) {
                s32 zone = nm::view::WrestlerView(his_record).zone_index();
                if ((*P<u16>(nm::addr::side_stick_bits + (u32)(zone * 2)) & nm::view::StepContextView(step).controls_held()) != 0) {
                    nm::view::WrestlerView(his_record).corner() = (s16)zone;
                    native::wh_change_state((s32)his_record, 0x6E);
                    return 1;
                }
            }
        }

        P<void> wall2 = nm::view::WrestlerView(his_record).nearest_wall();
        u16 wall2_kind = nm::view::WallRecordView(wall2).kind();
        u16 wall2_bit3 = (u16)(wall2_kind & 8u);
        if ((wall2_kind & 0x10u) != 0 &&
            (nm::view::WallRecordView(wall2).flags() & 8u) != 0 &&
            (wall2_kind & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0) {
            if (native::gcf_may_enter_ring((s32)his_record) != 0) {
                native::wh_change_state((s32)his_record, 0x6F);
                return 1;
            }
            wall2 = nm::view::WrestlerView(his_record).nearest_wall();
            wall2_kind = nm::view::WallRecordView(wall2).kind();
            wall2_bit3 = (u16)(wall2_kind & 8u);
        }

        if (wall2_bit3 != 0 &&
            (wall2_kind & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0 &&
            (nm::view::WallRecordView(wall2).flags() & 8u) != 0) {
            s32 wall_num = static_cast<s16>(nm::view::WallRecordView(wall2).wall_number());
            if (wall_num < 0x2D || (wall_num >= 970 && wall_num <= 972)) {
                native::wh_change_state((s32)his_record, 0x6F);
                nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 1u);
                return 1;
            }
            if (wall_num == 0x2F && (nm::backstage_intact_bits() & 1u) != 0 &&
                native::phys_no_one_at_ring_steps(0) != 0) {
                native::wh_change_state((s32)his_record, 0x6F);
                nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 4u);
                return 1;
            }
            if (static_cast<s16>(nm::view::WallRecordView(nm::view::WrestlerView(his_record).nearest_wall()).wall_number()) == 0x34 &&
                (nm::backstage_intact_bits() & 2u) != 0 &&
                native::phys_no_one_at_ring_steps(1) != 0) {
                native::wh_change_state((s32)his_record, 0x6F);
                nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 8u);
                return 1;
            }
        }

        P<void> wall3 = nm::view::WrestlerView(his_record).nearest_wall();
        u16 wall3_kind = nm::view::WallRecordView(wall3).kind();
        if ((wall3_kind & 0x10E0u) != 0 &&
            (wall3_kind & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0 &&
            (nm::view::WallRecordView(wall3).flags() & 4u) != 0) {
            native::wh_change_state((s32)his_record, 0x6E);
            return 1;
        }

        P<void> wall4 = nm::view::WrestlerView(his_record).nearest_wall();
        u16 wall4_kind = nm::view::WallRecordView(wall4).kind();
        if ((wall4_kind & 0x2000u) != 0 &&
            (wall4_kind & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0 &&
            (nm::view::WallRecordView(wall4).flags() & 8u) != 0) {
            s32 wall_num = static_cast<s16>(nm::view::WallRecordView(wall4).wall_number());
            if (wall_num == 0xA6) {
                native::wh_change_state((s32)his_record, 0x6F);
                nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 2u);
                return 1;
            }
            if (((u32)(wall_num - 0x9C) & 0xFFFFu) < 4u) {
                native::wh_change_state((s32)his_record, 0x6F);
                nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 0x10u);
                return 1;
            }
            if (((u32)(wall_num - 0xC4) & 0xFFFFu) < 4u) {
                native::wh_change_state((s32)his_record, 0x6F);
                nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 0x20u);
                return 1;
            }
        }
    }

    // Already on the cage: Up/Down continue the climb.
    if ((nm::view::WrestlerView(his_record).area_bits() & 0x400u) != 0) {
        P<void> wall = nm::view::WrestlerView(his_record).nearest_wall();
        u32 held = nm::view::StepContextView(step).controls_held();
        if ((nm::view::WallRecordView(wall).kind() & held & 0x800u) != 0 && (nm::view::WallRecordView(wall).flags() & 8u) != 0) {
            u32 hold_steps = (u32)nm::view::WrestlerView(his_record).climb_hold_steps() + 1u;
            nm::view::WrestlerView(his_record).climb_hold_steps() = (u16)hold_steps;
            if ((nm::view::StepContextView(step).controls_pressed() & 8u) != 0 || (s16)hold_steps >= 0x15) {
                native::wh_change_state((s32)his_record, 0xC4);
                return 1;
            }
            wall = nm::view::WrestlerView(his_record).nearest_wall();
            held = nm::view::StepContextView(step).controls_held();
        }
        if ((nm::view::WallRecordView(wall).kind() & held & 0x400u) != 0 && (nm::view::WallRecordView(wall).flags() & 4u) != 0) {
            u32 hold_steps = (u32)nm::view::WrestlerView(his_record).climb_hold_steps() + 1u;
            nm::view::WrestlerView(his_record).climb_hold_steps() = (u16)hold_steps;
            if ((nm::view::StepContextView(step).controls_pressed() & 8u) != 0 || (s16)hold_steps >= 0x15) {
                native::wh_change_state((s32)his_record, 0x6F);
                return 1;
            }
        }
    }
    return 0;
}

// func_80107200 (run_editor_frame)
// Runs one frame of the editor (Edit Mode / Smackdown Mall). First call sets up the edit
// buffers, widgets and pages. Each frame reads the pad, switches pages when the page changes
// (leave old, enter new), runs the current page, updates the preview superstar and camera, and
// counts down the closing animation. Returns the next front-end step.
s32 gce_run_editor_frame(void) {
    u8 started = nm::editor_started();
    // First frame: allocate and initialize everything the editor needs.
    if (started == 0) {
        native::pmc_set_up_edit_buffers();
        nm::state::zero_editor_state();
        native::htm_init_menu_widgets();
        native::htm_build_page_frame_widgets(1);
        native::mn_set_widget_close_frames(1);
        native::gta_init_editor_pages(P<s32>(nm::addr::editor_state_pages));

        s32 scene_actors_ptr = nm::ref<s32>(nm::addr::scene_actors);
        nm::view::EditorStateView(nm::addr::editor_scratch_buf).edit_kind() = 0;
        nm::editor_page() = (s32)nm::addr::editor_state_pages;
        nm::editor_page_number() = 0;
        nm::editor_next_screen_words() = (s32)nm::addr::actor_mode;
        nm::editor_actors() = scene_actors_ptr;

        s32 actor = 0;
        s32 loop_again;
        do {
            s32 actor_off = actor * 0x318;
            s32 actor_next = actor + 1;
            *P<s16>(P<void>(actor_off + nm::editor_actors()) + 0x268) = (s16)actor_next;
            *P<s16>(P<void>(actor_off + nm::editor_actors()) + 0x26E) = 0;
            *P<s32>(P<void>(actor_off + nm::editor_actors()) + 0x254) = 0;
            *P<s32>(P<void>(actor_off + nm::editor_actors()) + 0x258) = 0;
            s32 actor_off4 = actor * 4;
            *P<s32>(P<void>(actor_off + nm::editor_actors()) + 0x25C) = 0;
            nm::view::EditorStateView(nm::addr::editor_scratch_buf).actor_draw_flags_at(actor) = 0x80;
            s32 actors_block = nm::editor_actors();
            s32 looks = (actors_block + actor_off) + 0x2AF;
            native::hfs_fill_preset_looks(looks, 3);
            s32 next_screen_words = nm::editor_next_screen_words();
            s32 actor_cur = actor;
            actor = actor_next;
            *P<s32>(P<void>(actor_off4 + next_screen_words) + 0) = -0xF;
            native::wh_clear_slot_loaded(actor_cur);
            loop_again = (actor < 4) ? 1 : 0;
        } while (loop_again != 0);

        native::cam_set_edit_mode(0);
        nm::editor_started() = 1u;
        native::sh_front_end_load_settings();
        native::misc_load_money_from_save();
        s32 money = nm::money();
        u8 discount = nm::mall_discount_level();
        nm::editor_preview_flags() = 0;
        nm::editor_state_money() = money;
        nm::editor_state_mall_discount() = discount;
    }

    // Read input and handle a page change (leave handler, then enter handler).
    native::ctrl_read_edit_pad((s32)nm::addr::editor_input_pad);

    s32 cur_page = nm::editor_page();
    s32 prev_page = nm::editor_page_number();
    if (cur_page != prev_page) {
        native::misc_wait_for_graphics_thread();
        s32 old_page = nm::editor_page_number();
        if (old_page != 0) {
            s32 exit_fn = nm::view::EditorPageView(old_page).leave();
            if (exit_fn != 0) {
                native::dispatch_editor_page((u32)exit_fn, P<void>(nm::addr::editor_scratch_buf));
            }
        }
        s32 new_page = nm::editor_page();
        if (new_page != 0) {
            s32 new_page2 = nm::editor_page();
            s32 enter_fn = nm::view::EditorPageView(new_page2).enter();
            if (enter_fn != 0) {
                native::dispatch_editor_page((u32)enter_fn, P<void>(nm::addr::editor_scratch_buf));
            }
        }
        s32 settled_page = nm::editor_page();
        nm::editor_page_number() = settled_page;
    }

    s32 music = nm::editor_state_music();
    // Music, widgets and the current page's run handler.
    native::media_play_song(music, 2, -0x80);
    native::agm_step_menu_widgets();
    native::mn_count_down_list_delay();
    if (native::mn_page_input_delay_over() != 0) {
        u8 close_frames = nm::editor_close_frames();
        if (close_frames == 0) {
            s32 active_page = nm::editor_page();
            if (active_page != 0) {
                s32 run_fn = nm::view::EditorPageView(active_page).run();
                if (run_fn != 0) {
                    native::dispatch_editor_page((u32)run_fn, P<void>(nm::addr::editor_scratch_buf));
                }
            }
        }
    }

    // Preview superstar, camera and the mall's money ticker.
    native::ssd_update_preview_superstar(P<void>(nm::addr::editor_scratch_buf));
    native::caw_qa_sweep_frame();
    native::cam_set_editor();
    if (nm::view::EditorStateView(nm::addr::editor_scratch_buf).edit_kind() == 6) {
        native::awa_mall_money_tick(P<void>(nm::addr::editor_scratch_buf));
    }

    bool tick_close = false;
    // Page 0 means the editor is closing: wait for the widgets to finish.
    if (nm::editor_page() == 0) {
        u8 close_frames = nm::editor_close_frames();
        if (close_frames == 0) {
            nm::editor_state_music() = 0xE;
            native::gwm_menu_widget_command(0, 0, 0xF, 0xF, 0, 0);
            native::gwm_menu_widget_command(0, 4, 0xF, 0xF, -1, 0);
            native::gwm_menu_widget_command(0, 7, 0xF, 0xF, 0, 0);
            native::gwm_menu_widget_command(0, 6, 0xF, 0xF, 0, 0);
            native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
            native::gwm_menu_widget_command(0, 8, 0xF, 0xF, -1, 0);
            native::gwm_menu_widget_command(0, 9, 0xF, 0xF, 0, 0);
            native::gwm_menu_widget_command(0, 0xA, 0xF, 0xF, 0, 0);
            native::gwm_menu_widget_command(0, 0x37, 0xF, 0xF, 0, 0);
            nm::editor_close_frames() = 0x14u;
            tick_close = (nm::editor_close_frames() != 0);
        } else {
            tick_close = true;
        }
    } else {
        tick_close = (nm::editor_close_frames() != 0);
    }

    if (tick_close) {
        s32 remaining = (s32)nm::editor_close_frames() - 1;
        nm::editor_close_frames() = (u8)remaining;
        if ((remaining & 0xFF) == 0) {
            nm::animation_sound_events() = 0;
            native::gea_free_menu_widgets();
            native::menu_free_edit_buffers();
            s32 heap_block = nm::editor_heap_block();
            if (heap_block != 0) {
                native::mem_heap_free(heap_block);
                nm::editor_heap_block() = 0;
            }
            nm::editor_started() = 0u;
            return 1;
        }
    }
    return 0;
}

// func_800E7778 (wrestler_state_46_dazed_after_move)
// Wrestler state 46 (dazed after taking a move). Walks through the stagger, optional kneel and
// recover animations, updating the spirit meter, and can be cut short; ends by returning to a
// neutral state.
void gce_wrestler_state_46_dazed_after_move(P<void> step) {
    s32 his_rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    native::eng_push_out_of_walls(his_rec, 0x40000000, 0, 0xFFFFE);

    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_rec).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 8u) {
        return;
    }

    bool advance_phase = false;
    switch (phase) {
    // Phase 0: choose how he reacts from his aftermath bits.
    case 0: {
        u16 aftermath = nm::view::WrestlerView(his_rec).aftermath_bits();
        s32 bit3 = (s32)(aftermath & 8u);
        if (bit3 == 0) {
            s32 bit2 = (s32)(aftermath & 4u);
            s32 anim_file;
            if (bit2 != 0) {
                anim_file = 0x313A;
            } else {
                s32 rev_flags = nm::view::WrestlerView(his_rec).reversal_flags();
                s32 base_file = 0x313B;
                if ((rev_flags & 0xA) != 0) {
                    s32 other_rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a);
                    s32 other_move = static_cast<s32>(P<void>(nm::view::WrestlerView(other_rec).move_record()).a);
                    s32 move_byte = *P<s8>(P<void>(other_move) + 0x11);
                    s32 kind = *P<s8>(nm::addr::dazed_after_move_file_kinds + (u32)move_byte);
                    base_file = (kind * 2) + 0x313B;
                }
                s32 bit1_nz = ((nm::view::WrestlerView(his_rec).flags_8a() & 2u) != 0) ? 1 : 0;
                anim_file = base_file + bit1_nz;
            }
            native::ama_start_animation(his_rec, anim_file, 3);
            advance_phase = true;
        } else {
            native::eng_set_phase(his_rec, 2);
        }
        break;
    }
    case 1: {
        s32 anim_left = nm::view::WrestlerView(his_rec).anim_frames_left();
        if (anim_left <= 0) {
            native::wrs_finish_animation_file(his_rec);
            native::gta_apply_lying_end_pose(his_rec);
            native::eng_set_phase(his_rec, 2);
        }
        break;
    }
    // Phases 2-3: start the daze animations and update the spirit meter.
    case 2: {
        s32 new_flags = (s32)(nm::view::WrestlerView(his_rec).flags_80() | 1u);
        s32 ended_pose = nm::view::WrestlerView(his_rec).ended_pose();
        nm::view::WrestlerView(his_rec).flags_80() = (u16)new_flags;
        s32 file = *P<s16>(nm::addr::getting_up_files + (u32)(ended_pose * 2));
        native::ama_start_animation(his_rec, file, 1);
        advance_phase = true;
        break;
    }
    case 3: {
        native::gea_update_spirit_meter(his_rec, 4);
        s32 bit0 = (s32)(nm::view::WrestlerView(his_rec).flags_8a() & 1u);
        s32 file = (bit0 != 0) ? 0x3144 : 0x3143;
        native::ama_start_animation(his_rec, file, 6);
        advance_phase = true;
        break;
    }
    case 4: {
        s32 anim_left = nm::view::WrestlerView(his_rec).anim_frames_left();
        if (anim_left <= 0) {
            s32 bit0 = (s32)(nm::view::WrestlerView(his_rec).flags_8a() & 1u);
            s32 file = (bit0 != 0) ? 0x3146 : 0x3145;
            native::ama_start_animation(his_rec, file, 6);
            s32 unk58_next = nm::view::WrestlerView(his_rec).unknown_58() + 1;
            u16 aftermath = nm::view::WrestlerView(his_rec).aftermath_bits();
            nm::view::WrestlerView(his_rec).slide_steps() = 0x3Cu;
            nm::view::WrestlerView(his_rec).unknown_58() = unk58_next;
            if ((aftermath & 0x20u) == 0 || native::core_chance_in_1000(0x1F4) != 0) {
                s32 new_sc = (s32)(nm::view::WrestlerView(his_rec).state_counter() | 1u);
                nm::view::WrestlerView(his_rec).state_counter() = (u16)new_sc;
            }
            advance_phase = true;
        }
        break;
    }
    // Phase 5: stagger for a counted number of steps.
    case 5: {
        if ((nm::view::WrestlerView(his_rec).state_counter() & 1u) != 0) {
            s32 mash = (s32)(nm::view::StepContextView(step).controls_pressed() & 0xC030u);
            if (mash != 0) {
                if (native::gla_roll_chance_by_kind(his_rec, 0, 6) != 0) {
                    nm::view::WrestlerView(his_rec).aftermath_bits() = (u16)(nm::view::WrestlerView(his_rec).aftermath_bits() | 0x10u);
                }
            }
        }
        s32 steps_left = (s32)static_cast<u16>(nm::view::WrestlerView(his_rec).slide_steps()) - 1;
        nm::view::WrestlerView(his_rec).slide_steps() = (u16)steps_left;
        if ((steps_left & 0x8000) != 0) {
            if (native::pmc_match_play_on_hold() != 0) {
                nm::view::WrestlerView(his_rec).aftermath_bits() = (u16)(nm::view::WrestlerView(his_rec).aftermath_bits() | 0x40u);
            }
            s32 file;
            s32 next_phase;
            if ((nm::view::WrestlerView(his_rec).aftermath_bits() & 0x10u) != 0) {
                file = ((nm::view::WrestlerView(his_rec).flags_8a() & 1u) != 0) ? 0x314A : 0x3149;
                next_phase = 7;
            } else {
                file = ((nm::view::WrestlerView(his_rec).flags_8a() & 1u) != 0) ? 0x3148 : 0x3147;
                next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(his_rec).phase()) + 1u);
            }
            nm::view::WrestlerView(his_rec).phase() = (u32)next_phase;
            native::ama_start_animation(his_rec, file, 6);
        }
        break;
    }
    // Phases 6-7: recover and leave the state when the animation ends.
    case 6: {
        if ((nm::view::WrestlerView(his_rec).aftermath_bits() & 0x40u) != 0) {
            s32 new_f8c = (s32)(nm::view::WrestlerView(his_rec).flags_8c() | 0x800u);
            nm::view::WrestlerView(his_rec).flags_8c() = (u16)new_f8c;
        } else {
            if ((nm::match_rules() & 0x80000) != 0) {
                if (nm::view::WrestlerView(his_rec).anim_frames_left() == 2) {
                    native::aud_play_menu_sound(1);
                    native::eng_award_fall(his_rec, nm::view::WrestlerView(his_rec).link_slot());
                }
            } else {
                s16 anim_left = nm::view::WrestlerView(his_rec).anim_frames_left();
                if (anim_left == 2) {
                    native::aud_play_menu_sound(1);
                    anim_left = nm::view::WrestlerView(his_rec).anim_frames_left();
                }
                if (anim_left == 1) {
                    s32 new_mf = (s32)(nm::view::WrestlerView(his_rec).match_flags() | 0x40u);
                    nm::view::WrestlerView(his_rec).match_flags() = (u16)new_mf;
                }
            }
        }
        native::maf_on_animation_ending((s32)step, 0x200);
        break;
    }
    case 7:
        native::maf_on_animation_ending((s32)step, 0x200);
        break;
    }

    if (advance_phase) {
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(his_rec).phase()) + 1u;
        nm::view::WrestlerView(his_rec).phase() = next_phase;
    }
}

// func_800FCBB0 (ai_situation_code)
// Classifies a wrestler's current state into the situation code the computer player plans with
// (standing, running, grappling, down, on the turnbuckle, on a ladder, ...), from the point of
// view of 'viewer'. Flags 0x20 / 0x40 in his flags override the result at the end.
s32 gce_ai_situation_code(P<void> man, P<void> viewer, s32 previous) {
    s32 state = nm::view::WrestlerView(man).state();
    s32 code = (state == 0x30) ? previous : 0;

    // Map each wrestler state (and sometimes its phase or owner) to a situation code.
    switch (state) {
    case 0x35:
        code = 0x11;
        break;
    case 0x1:
    case 0x2:
    case 0x81:
        code = 1;
        break;
    case 0x1B:
    case 0x1C:
        code = 0x2B;
        break;
    case 0x3:
    case 0x1E: {
        s32 flags_86 = (s32)nm::view::WrestlerView(man).run_flags();
        if ((flags_86 & 0x20) == 0) {
            code = 2;
        } else if ((nm::view::WrestlerView(man).slot() != nm::view::WrestlerView(viewer).slot()) && ((flags_86 & 8) != 0)) {
            code = ((flags_86 & 0x40) != 0) ? 0x1F : 0x1E;
        } else {
            code = 3;
        }
        break;
    }
    case 0x4:
        code = ((nm::view::WrestlerView(man).run_flags() & 0x20u) != 0) ? 3 : 4;
        break;
    case 0x6:
        code = 5;
        break;
    case 0x52:
        if (nm::view::WrestlerView(man).phase() == 2) {
            code = 6;
        }
        break;
    case 0x31: {
        s32 phase = nm::view::WrestlerView(man).phase();
        if (phase < 4) {
            code = 0xF;
        } else if ((u32)(phase - 4) < 3u) {
            code = 0x13;
        }
        break;
    }
    case 0x63:
        code = 0xF;
        break;
    case 0x32:
        code = 0x10;
        break;
    case 0x33:
    case 0x6D:
        code = 0x12;
        break;
    case 0x18:
    case 0x34:
        code = 0x14;
        break;
    case 0x3C:
        code = 0x15;
        break;
    case 0x2E:
    case 0x45:
    case 0x47:
    case 0x49:
    case 0x4B:
    case 0x53:
    case 0x54:
        code = 7;
        break;
    case 0x22:
        if ((nm::view::WrestlerView(man).slot() == nm::view::WrestlerView(viewer).slot()) || (nm::view::WrestlerView(man).phase() >= 2)) {
            code = 8;
        }
        break;
    case 0x7:
    case 0x8:
    case 0x1A:
    case 0x1F:
    case 0x20:
    case 0x21:
    case 0x23:
    case 0x24:
    case 0x25:
    case 0x26:
    case 0x27:
    case 0x29:
    case 0x2A:
    case 0x2B:
    case 0x2C:
    case 0xB7:
        code = 8;
        break;
    case 0x50:
        if (nm::view::WrestlerView(man).slot() == nm::view::WrestlerView(viewer).slot()) {
            code = 0xB;
        } else {
            switch (nm::view::WrestlerView(man).phase()) {
            case 4:
            case 7:
            case 8:
                code = 0xB;
                break;
            case 0:
            case 1:
            case 2:
            case 3:
                code = 1;
                break;
            case 5:
                code = 0x11;
                break;
            default:
                break;
            }
        }
        break;
    case 0x4F:
        code = 0x18;
        break;
    case 0x51:
        code = 0xD;
        break;
    case 0xA:
        if ((nm::view::WrestlerView(man).turnbuckle_bits() & 0xBu) != 0) {
            code = 0x19;
        }
        break;
    case 0x79:
    case 0x7A:
    case 0x7B:
    case 0x7C:
    case 0x7D:
        code = 0x19;
        break;
    case 0x71:
    case 0x72:
    case 0x75:
    case 0x76:
    case 0x77:
    case 0x78:
        code = 0x1A;
        break;
    case 0x73:
    case 0x74:
        code = 0x1B;
        break;
    case 0x9:
    case 0x4C:
    case 0x4D:
    case 0x6B:
        code = 0xE;
        break;
    case 0x9E:
    case 0x9F:
        code = 0x2A;
        break;
    case 0x69:
        code = 0x22;
        break;
    case 0x6A:
        code = 0x23;
        break;
    case 0xB:
        code = 0x1C;
        break;
    case 0xC:
        code = 0x1D;
        break;
    case 0x7F:
        code = 0x27;
        break;
    case 0x80:
        code = 0x28;
        break;
    case 0x82:
        code = 0x26;
        break;
    case 0x11:
    case 0x13:
        code = 0x20;
        break;
    case 0x12:
    case 0x14:
        code = 0x21;
        break;
    case 0x55:
    case 0x5D:
    case 0x5F:
        code = 0x2C;
        break;
    case 0x56:
    case 0x5E:
    case 0x60:
        code = 0x2D;
        break;
    case 0x15:
    case 0x16:
    case 0x2D:
        code = 0x2E;
        break;
    case 0x4E:
        code = 0x2F;
        break;
    case 0x5A:
    case 0x5C:
        code = 0xC;
        break;
    case 0x28:
    case 0x61:
        code = 9;
        break;
    case 0x62:
        code = 0xA;
        break;
    case 0x6F:
    case 0x9B:
        code = 0x30;
        break;
    case 0x6E:
    case 0x9A:
        code = 0x31;
        break;
    case 0x8A:
        code = 0x32;
        break;
    case 0x97:
        code = 0x33;
        break;
    case 0xA3:
        code = 0x34;
        break;
    case 0x36:
        code = 0x35;
        break;
    case 0x38:
        code = 0x36;
        break;
    case 0xA5:
        code = 0x37;
        break;
    case 0x42:
    case 0x44:
    case 0x4A:
        code = 0x38;
        break;
    case 0x46:
    case 0x48:
        code = 0x39;
        break;
    case 0x1D:
        code = 0x3A;
        break;
    case 0x70: {
        P<void> ai_rec = nm::ai_record_now();
        if (((nm::view::AiRecordView(ai_rec).ai_flags() & 0x40u) != 0) && ((nm::view::WrestlerView(man).area_bits() & 2u) != 0)) {
            code = 0x29;
        }
        break;
    }
    case 0xC6:
        code = 0x3B;
        break;
    case 0xC4:
        code = 0x3C;
        break;
    case 0xC8:
        code = 0x3D;
        break;
    default:
        break;
    }

    u16 flags_8c = nm::view::WrestlerView(man).flags_8c();
    // Final overrides from the man's own flags.
    if ((flags_8c & 0x20u) != 0) {
        code = 0x16;
    }
    if ((flags_8c & 0x40u) != 0) {
        code = 0x17;
    }
    return code;
}

// func_80135EE8 (set_match_flags_from_kind)
// Derives the match flags, rules and team layout from the chosen match type, controller
// assignments, rules page choices and menu context (exhibition, card, story, title match), ready
// for the match to be built.
void gce_set_match_flags_from_kind(void) {
    nm::match_flags() = 0;
    nm::match_rules() = 0;
    nm::tag_out_of_place_limit_choice() = 0u;
    nm::count_out_kind() = 0;

    s32 context = native::ovl_menu_context();
    s32 match_type = nm::match_type();

    // Base flags by match type (Royal Rumble, survival, tag, handicap, cage, ladder, ...).
    if ((match_type & 0x80) != 0) {
        s32 flags = nm::match_flags() | 0x80000;
        nm::match_flags() = flags;
        if ((match_type & 1) != 0) {
            nm::match_flags() = flags | 0x1400;
        } else if ((match_type & 4) != 0) {
            nm::match_flags() = flags | 0x8800;
        } else if ((match_type & 8) != 0) {
            nm::match_flags() = flags | 0x20840;
        }
    } else if ((match_type & 0x40) != 0) {
        s32 flags = nm::match_flags() | 0x100000;
        nm::match_flags() = flags;
        if ((match_type & 0xA) != 0) {
            nm::match_flags() = ((match_type & 2) != 0) ? (flags | 0x20C0) : (flags | 0x20040);
            nm::tag_out_of_place_limit_choice() = 0u;
            nm::match_rules() = nm::match_rules() | 0x40;
        } else if ((match_type & 1) != 0) {
            nm::match_flags() = flags | 0x1000;
        } else if ((match_type & 4) != 0) {
            nm::match_flags() = flags | 0x8000;
        }
    } else {
        s32 bit8 = match_type & 0x100;
        if (bit8 != 0) {
            nm::match_rules() = nm::match_rules() | 0x80000;
        }
        if ((match_type & 2) != 0) {
            u8 choice10 = nm::rules_page_choice_10();
            nm::match_kind_class() = 1;
            nm::match_flags() = nm::match_flags() | 0x20C0;
            nm::tag_out_of_place_limit_choice() = *P<u8>(nm::addr::tag_out_of_place_by_rule_choice + (u32)choice10);
            if (choice10 == 5u) {
                nm::match_rules() = nm::match_rules() | 0x40;
            }
        } else if ((match_type & 1) != 0) {
            u8 choice9 = nm::rules_page_choice_9();
            nm::match_kind_class() = 0;
            nm::match_flags() = nm::match_flags() | 0x1000;
            if (choice9 == 0u) {
                nm::match_rules() = nm::match_rules() | 0x200;
            }
        } else if ((match_type & 4) != 0) {
            nm::match_kind_class() = 2;
            nm::match_flags() = nm::match_flags() | 0x8000;
        } else if ((match_type & 8) != 0) {
            nm::match_kind_class() = 3;
            nm::match_flags() = nm::match_flags() | 0x20040;
        } else if ((match_type & 0x10) != 0) {
            nm::match_kind_class() = 4;
            nm::match_flags() = nm::match_flags() | 0x11000;
        } else if (bit8 != 0) {
            nm::match_kind_class() = 7;
            nm::match_flags() = nm::match_flags() | 0x40000;
        } else if ((match_type & 0x200) != 0) {
            u8 choice11 = nm::rules_page_choice_11();
            nm::match_flags() = nm::match_flags() | 0x4000;
            if (choice11 == 0u) {
                nm::match_rules() = nm::match_rules() | 0x40000;
            }
        } else if ((nm::match_type() & 0x20) != 0) {
            nm::match_flags() = nm::match_flags() | 0x4000;
            nm::match_rules() = nm::match_rules() | 0x100000;
        }
    }

    // Computer-controlled slots and shared controllers.
    if ((nm::match_slot_controllers() <= 0) && (nm::match_slot_superstars() != -1)) {
        nm::match_flags() = nm::match_flags() | 1;
    }
    if ((nm::match_slot_controller_1() <= 0) && (nm::match_slot_superstar_1() != -1)) {
        nm::match_flags() = nm::match_flags() | 2;
    }
    if ((nm::match_slot_controller_2() <= 0) && (nm::match_slot_superstar_2() != -1)) {
        nm::match_flags() = nm::match_flags() | 4;
    }
    if ((nm::match_slot_controller_3() <= 0) && (nm::match_slot_superstar_3() != -1)) {
        nm::match_flags() = nm::match_flags() | 8;
    }

    if ((nm::match_type() & 2) != 0) {
        if (nm::match_slot_controllers() == nm::match_slot_controller_1()) {
            s32 flags = nm::match_flags();
            if ((flags & 2) == 0) {
                nm::match_flags() = flags | 2;
            }
        }
        if (nm::match_slot_controller_2() == nm::match_slot_controller_3()) {
            s32 flags = nm::match_flags();
            if ((flags & 8) == 0) {
                nm::match_flags() = flags | 8;
            }
        }
    }
    if (((nm::match_type() & 8) != 0) && (nm::match_slot_controllers() == nm::match_slot_controller_1())) {
        s32 flags = nm::match_flags();
        if ((flags & 2) == 0) {
            nm::match_flags() = flags | 2;
        }
    }

    s32 match_type_2 = nm::match_type();
    // Apply the rules page choices.
    if ((match_type_2 & 0x50) != 0) {
        if (nm::rules_page_choice_8() == 0u) {
            nm::match_rules() = nm::match_rules() | 0x800;
        }
    } else {
        if (nm::rules_page_choice_6() == 0u) {
            nm::match_rules() = nm::match_rules() | 2;
        }
        if (nm::rules_page_choice_3() == 0u) {
            nm::match_rules() = nm::match_rules() | 0x20;
        }
        if (nm::rules_page_choice_5() == 0u) {
            nm::match_rules() = nm::match_rules() | 1;
        }
        if (nm::rules_page_choice_7() == 0u) {
            nm::match_rules() = nm::match_rules() | 0x2000;
        }
        if (nm::rules_page_choice_4() == 0u) {
            nm::match_rules() = nm::match_rules() | 0x10;
        }
        u8 choice8 = nm::rules_page_choice_8();
        if (choice8 == 0u) {
            nm::match_rules() = nm::match_rules() | 0x800;
        }
        if (((match_type_2 & 0x100) == 0) && (choice8 == 1u)) {
            nm::match_rules() = nm::match_rules() | 0x1800;
        }
    }

    if ((nm::match_type() & 0x220) != 0) {
        nm::time_limit() = 0;
    } else {
        nm::time_limit() = static_cast<s8>(*P<u8>(nm::addr::time_limit_by_rule_choice + (u32)nm::rules_page_choice_1()));
    }

    s32 match_type_3 = nm::match_type();
    if ((match_type_3 & 0x50) == 0) {
        u8 choice2 = nm::rules_page_choice_2();
        if ((match_type_3 & 0x220) == 0) {
            if (choice2 == 0u) {
                nm::count_out_kind() = 1;
            } else if (choice2 == 1u) {
                nm::count_out_kind() = 2;
            } else if (choice2 == 2u) {
                nm::count_out_kind() = 0;
                nm::match_rules() = nm::match_rules() | 0x4000;
            } else {
                nm::count_out_kind() = 0;
            }
        } else {
            if (choice2 == 0u) {
                nm::match_rules() = nm::match_rules() | 0x400;
            } else if (choice2 == 1u) {
                nm::match_rules() = nm::match_rules() | 0x4000;
            }
            nm::count_out_kind() = 0;
        }
    } else {
        nm::count_out_kind() = 0;
    }

    if ((nm::match_type() & 8) != 0) {
        nm::tag_out_of_place_limit_choice() = 0u;
        nm::match_rules() = nm::match_rules() | 0x40;
    }

    // Adjustments for the menu context and for title matches.
    if (context == 8) {
        u16 half_801064c4 = nm::story_match_extra_flags();
        nm::match_flags() = nm::match_flags() | 0x400000;
        if ((half_801064c4 & 1u) != 0) {
            nm::match_rules() = nm::match_rules() | 0x200000;
        }
        if ((half_801064c4 & 2u) != 0) {
            nm::match_rules() = nm::match_rules() | 0x200;
        }
    } else if (context != 2) {
        if (context == 3) {
            u8 tourney_venue = (u8)nm::tournament_venue();
            nm::venue() = tourney_venue;
            nm::match_venue() = tourney_venue;
        } else {
            if (nm::select_arena() >= 0xAu) {
                nm::select_arena() = 0u;
            }
            u8 arena = nm::select_arena();
            s32 run_in_s1 = nm::run_in_condition_side_1();
            nm::venue() = arena;
            nm::run_in_conditions() = run_in_s1;
            nm::match_venue() = arena;
        }
    }

    if (nm::title_on_the_line() >= 0) {
        nm::match_flags() = nm::match_flags() | 0x01000000;
    }

    native::hiac_on_rules_apply();

    if (nm::sound_screen_middle_option() == 0u) {
        s32 random = native::math_next_random();
        nm::match_song() = (s8)((random % 6) + 1);
        return;
    }
    nm::match_song() = 0;
}

// func_80129E08 (draw_moves_page_row)
// Draws one row of the editor's moves page according to its kind: a heading bar, or one of the
// three scrolling move lists with their scroll arrows.
void gce_draw_moves_page_row(P<s32> display_list, P<void> row, s32 row_index) {
    const s32 in_s2 = 0;
    const u32 list_addr = display_list.a;

    s32 scroll = nm::view::MenuRowView(row).slide_offset();
    P<void> style = nm::view::MenuRowView(row).style();
    s32 style_points = static_cast<s32>(P<void>(nm::view::RowStyleView(style).points()).a);
    s32 scroll_2 = scroll;
    if (scroll <= 0) {
        scroll += 0x7F;
    }

    s32 kind = (s32)(nm::view::MenuRowView(row).label() & 0xFF00u);
    switch (kind) {
    // Heading row.
    case 0x5800: {
        native::gam_draw_move_row_bar(P<P<void>>(list_addr), (s32)row, 0x5800, 0, static_cast<s32>((row_index == 6) * 4));
        native::ssd_set_move_row_colour(P<P<void>>(list_addr), (s32)row, 1);
        s32 heading_id = (s32)*P<u16>(nm::addr::moves_page_heading_text_ids + (u32)(row_index * 2));
        s32 text = native::story_card_text(heading_id);
        native::caa_draw_move_row_cell_text(P<P<void>>(list_addr), P<s16>(style_points + 0x60), 1, text, 0x90, 0, 0x8033);
        break;
    }
    // List rows: draw the visible entries, then the scroll indicator when the list is long.
    case 0x5900: {
        if ((scroll_2 == 0) || (nm::view::MenuRowView(row).kind_data() != 0u)) {
            native::gam_draw_move_row_bar(P<P<void>>(list_addr), (s32)row, 0x5800, 0, 1);
            native::ssd_set_move_row_colour(P<P<void>>(list_addr), (s32)row, 1);
            s32 text_2 = native::story_card_text(row_index + 0xF2A3);
            native::caa_draw_move_row_cell_text(P<P<void>>(list_addr), P<s16>(style_points + 0x60), 2, text_2, 0x90, 0, 0x8033);
        }
        s32 list_count = nm::view::MenuRowView(row).list_count();
        s32 visible_count = (list_count >= 9) ? 8 : list_count;
        for (s32 iter = 0x10; iter > 0; --iter) {
            if ((((u32)in_s2 >> 0x1F) | (u32)(in_s2 >= visible_count)) == 0u) {
                s32 y_off = (s32)(in_s2 * (scroll * 0x13)) / 127;
                s32 bar_flags = 2;
                bool check_selected = true;
                if (nm::view::MenuRowView(row).slide_offset() == 0) {
                    if (in_s2 == nm::view::MenuRowView(row).choice()) {
                        s32 wobble = nm::view::MenuRowView(row).wobble_phase();
                        native::hfs_draw_framed_box(P<P<void>>(list_addr), 0x8116, 0, wobble, 0, y_off);
                    } else {
                        check_selected = false;
                    }
                }
                if (check_selected && (in_s2 == nm::view::MenuRowView(row).choice())) {
                    bar_flags = (nm::view::MenuRowView(row).slide_offset() != 0) ? 1 : 0;
                }
                native::gam_draw_move_row_bar(P<P<void>>(list_addr), (s32)row, kind, y_off, bar_flags);
                native::ssd_set_move_row_colour(P<P<void>>(list_addr), (s32)row, 1);
                s32 group_id = (s32)*P<u8>(nm::addr::moves_page_used_groups + (u32)(nm::view::MenuRowView(row).list_top() + in_s2));
                native::wrs_draw_move_category_cell((s32)list_addr, (s32)row, group_id, row_index & 0xFF, y_off, 1);
            }
        }
        if (nm::view::MenuRowView(row).list_count() >= 9) {
            s32 scroll_scaled = scroll * 0x98;
            s32 scroll_mul_hi = MULT_HI(scroll_scaled, (s32)0x81020409u);
            native::caa_draw_move_list_scroll_bar((s32)list_addr, (s32)row, static_cast<s32>(((s32)(scroll_mul_hi + scroll_scaled) >> 6) - (scroll_scaled >> 0x1F)));
        }
        break;
    }
    case 0x5A00: {
        s32 list_top = nm::view::MenuRowView(row).list_top();
        s32 effective_count = 0;
        if (((nm::view::MenuRowView(row).kind_data() & 0x8000u) == 0u) || (scroll_2 != 0)) {
            effective_count = nm::view::MenuRowView(row).list_count();
        }
        s32 visible_count;
        if (effective_count == 0) {
            visible_count = 1;
            list_top += nm::view::MenuRowView(row).choice();
        } else {
            visible_count = (effective_count >= 6) ? 6 : effective_count;
        }
        s32 stride = scroll * 0x19;
        for (s32 iter = 0xC; iter > 0; --iter) {
            s32 half = iter >> 1;
            u32 slot_rel = ((iter & 1) != 0) ? (u32)(nm::view::MenuRowView(row).choice() - half) : (u32)(nm::view::MenuRowView(row).choice() + half);
            if (((slot_rel >> 0x1F) | (u32)((s32)slot_rel >= visible_count)) == 0u) {
                s32 y_off = (s32)(slot_rel * (u32)stride) / 127;
                s32 bar_flags = 2;
                bool check_selected = true;
                if ((nm::view::MenuRowView(row).slide_offset() == 0) && ((nm::view::MenuRowView(row).kind_data() & 0x8000u) == 0u)) {
                    if ((s32)slot_rel == nm::view::MenuRowView(row).choice()) {
                        s32 wobble = nm::view::MenuRowView(row).wobble_phase();
                        native::hfs_draw_framed_box(P<P<void>>(list_addr), 0x8117, 0, wobble, 0, y_off);
                    } else {
                        check_selected = false;
                    }
                }
                if (check_selected && ((s32)slot_rel == nm::view::MenuRowView(row).choice())) {
                    bar_flags = (nm::view::MenuRowView(row).slide_offset() != 0) ? 1 : 0;
                }
                if ((nm::view::MenuRowView(row).kind_data() & 0x8000u) != 0u) {
                    bar_flags |= 3;
                }
                s32 entry_idx = (s32)slot_rel + list_top;
                u32 group_slots_ptr = (u32)nm::group_slots();
                u8 slot_code = *P<u8>(group_slots_ptr + (u32)entry_idx);
                u32 moveset_ptr = (u32)nm::edited_moveset();
                if ((*P<u16>(moveset_ptr + (u32)slot_code * 2u) & 0x1000u) != 0u) {
                    bar_flags |= 4;
                }
                native::gam_draw_move_row_bar(P<P<void>>(list_addr), (s32)row, kind, y_off, bar_flags);
                for (s32 j = 0; j < 2; ++j) {
                    // Original ROM read an unwritten stack slot ($sp+0x3C) and ORed it into j; use 0.
                    native::ssd_set_move_row_colour(P<P<void>>(list_addr), (s32)row, j);
                    s32 cur_slot_code = (s32)*P<u8>((u32)nm::group_slots() + (u32)entry_idx);
                    native::cfg_draw_move_slot_details((s32)list_addr, (s32)row, entry_idx + 1, cur_slot_code, y_off, j);
                }
            }
        }
        if (effective_count >= 7) {
            s32 scroll_scaled = scroll * 0x96;
            s32 scroll_mul_hi = MULT_HI(scroll_scaled, (s32)0x81020409u);
            native::caa_draw_move_list_scroll_bar((s32)list_addr, (s32)row, static_cast<s32>(((s32)(scroll_mul_hi + scroll_scaled) >> 6) - (scroll_scaled >> 0x1F)));
        }
        break;
    }
    case 0x5B00: {
        s32 list_top = nm::view::MenuRowView(row).list_top();
        s32 effective_count = 0;
        if (((nm::view::MenuRowView(row).kind_data() & 0x8000u) == 0u) || (scroll_2 != 0)) {
            effective_count = nm::view::MenuRowView(row).list_count();
        }
        s32 visible_count;
        if (effective_count == 0) {
            visible_count = 1;
            list_top += nm::view::MenuRowView(row).choice();
        } else {
            visible_count = (effective_count >= 0xA) ? 9 : effective_count;
        }
        s32 stride = scroll * 0xD;
        for (s32 iter = 0x13; iter > 0; --iter) {
            s32 half = iter >> 1;
            u32 slot_rel = ((iter & 1) != 0) ? (u32)(nm::view::MenuRowView(row).choice() - half) : (u32)(nm::view::MenuRowView(row).choice() + half);
            if (((slot_rel >> 0x1F) | (u32)((s32)slot_rel >= visible_count)) == 0u) {
                s32 y_off = (s32)(slot_rel * (u32)stride) / 127;
                if ((nm::view::MenuRowView(row).slide_offset() == 0) && ((s32)slot_rel == nm::view::MenuRowView(row).choice()) && (effective_count != 0)) {
                    s32 wobble = nm::view::MenuRowView(row).wobble_phase();
                    native::hfs_draw_framed_box(P<P<void>>(list_addr), 0x8118, 0, wobble, 0, y_off);
                }
                s32 bar_flags = -(s32)(nm::view::MenuRowView(row).kind_data() >> 0xF) & 3;
                if ((s32)slot_rel == nm::view::MenuRowView(row).choice()) {
                    if (nm::view::MenuRowView(row).slide_offset() != 0) {
                        bar_flags |= 1;
                    }
                } else {
                    bar_flags |= 2;
                }
                native::gam_draw_move_row_bar(P<P<void>>(list_addr), (s32)row, kind, y_off, bar_flags);
                for (s32 i = 0; i < 2; ++i) {
                    native::ssd_set_move_row_colour(P<P<void>>(list_addr), (s32)row, i);
                    native::hfs_draw_move_choice_details((s32)list_addr, (s32)row, list_top + (s32)slot_rel, y_off, i | 0x30);
                }
            }
        }
        if (effective_count >= 0xA) {
            s32 scroll_scaled = scroll * 0x75;
            s32 scroll_mul_hi = MULT_HI(scroll_scaled, (s32)0x81020409u);
            native::caa_draw_move_list_scroll_bar((s32)list_addr, (s32)row, static_cast<s32>(((s32)(scroll_mul_hi + scroll_scaled) >> 6) - (scroll_scaled >> 0x1F)));
        }
        break;
    }
    default:
        break;
    }
}

// Host-vector mirror of agm_ring_corner_near.
static s32 gce_ring_corner_near_vec(const nm::Vec3f& pt, s32 size) {
    f32 reach = 0.0f;
    if (size == 0) {
        reach = 43.840622f;
    } else if (size == 1) {
        reach = 56.568542f;
    } else if (size == 2) {
        reach = 73.53911f;
    } else if (size == 3) {
        reach = 127.27922f;
    }
    u32 corner_point = nm::addr::corner_points;
    for (s32 corner = 0; corner < 4; ++corner, corner_point += 0xCu) {
        const nm::Vec3f cp = native::math_read_vec3(corner_point);
        if (native::math_distance_xz_native(cp, pt) <= reach) {
            return corner;
        }
    }
    return -1;
}

// func_8010FF78 (choose_run_heading)
// Chooses the heading for a run from the D-pad and run flags (toward a corner, along the ropes,
// or toward the target), writes it to *heading_out and probes one step ahead. Returns 1 when the
// run would go straight into a wall, 0 otherwise.
s32 gce_choose_run_heading(P<void> step, P<s32> heading_out) {
    P<void> his_record = nm::view::StepContextView(step).his_record();
    u16 flags_8a = nm::view::WrestlerView(his_record).flags_8a();
    u8 tie_up_bits = nm::view::WrestlerView(his_record).tie_up_bits();
    nm::view::WrestlerView(his_record).run_flags() = 0u;
    s32 new_flags_8a = (s32)flags_8a & 0xFFFB;
    s32 new_tie_up_bits = (s32)tie_up_bits & 0xFD;
    nm::view::WrestlerView(his_record).flags_8a() = (u16)new_flags_8a;
    nm::view::WrestlerView(his_record).tie_up_bits() = (u8)new_tie_up_bits;

    u16 controls_held = nm::view::StepContextView(step).controls_held();
    s32 dpad_bits = (s32)controls_held & 0xF00;

    s32 initial_run_flags = 4;
    // D-pad held: start from the pressed direction (diagonals aim at a corner).
    if (dpad_bits != 0) {
        s32 diag = native::ctrl_dpad_diagonal_corner((s32)controls_held);
        nm::view::WrestlerView(his_record).corner() = (s16)diag;
        s32 diag_s16 = (s32)(s16)diag;
        if (diag_s16 == -1) {
            initial_run_flags = (s32)nm::view::WrestlerView(his_record).run_flags() | 3;
        } else {
            s32 area_bit0 = (s32)nm::view::WrestlerView(his_record).area_bits() & 1;
            if (area_bit0 != 0) {
                s32 near_corner = native::agm_ring_corner_near((s32)(his_record + 0x120), 2);
                if (diag_s16 == near_corner) {
                    return 0;
                }
                initial_run_flags = (s32)nm::view::WrestlerView(his_record).run_flags() | 0xA;
            } else {
                initial_run_flags = (s32)nm::view::WrestlerView(his_record).run_flags() | 0x13;
            }
        }
    }

    nm::view::WrestlerView(his_record).run_flags() = (u16)initial_run_flags;
    u16 run_flags_4 = nm::view::WrestlerView(his_record).run_flags();
    if ((run_flags_4 & 1u) != 0u) {
        u16 area_bits_2 = nm::view::WrestlerView(his_record).area_bits();
        s32 run_flags_bit4 = (s32)run_flags_4 & 0x10;
        if ((area_bits_2 & 2u) != 0u) {
            s32 apron_dir = native::ctrl_apron_stick_direction((s32)his_record, (s32)nm::view::StepContextView(step).controls_held());
            if (apron_dir == 0) {
                return 0;
            }
            s32 zone_index = nm::view::WrestlerView(his_record).zone_index();
            s32 next_zone;
            if (apron_dir != 1) {
                next_zone = zone_index + 1;
            } else {
                next_zone = zone_index - 1;
                nm::view::WrestlerView(his_record).flags_8a() = (u16)(nm::view::WrestlerView(his_record).flags_8a() | 4u);
            }
            s32 corner_idx = next_zone & 3;
            nm::view::WrestlerView(his_record).corner() = (s16)corner_idx;
            s32 side_angle = *P<s32>(nm::addr::side_angles + (u32)(corner_idx * 4));
            *heading_out = side_angle;
        } else {
            if (run_flags_bit4 != 0) {
                s32 corner = nm::view::WrestlerView(his_record).corner();
                *heading_out = *P<s32>(nm::addr::corner_angles + (u32)(corner * 4));
            } else {
                s32 dpad_side_res = native::ctrl_dpad_side((s32)nm::view::StepContextView(step).controls_held());
                nm::view::WrestlerView(his_record).corner() = (s16)dpad_side_res;
                s32 side_angle_2 = *P<s32>(nm::addr::side_angles + (u32)((dpad_side_res << 0x10) >> 0xE));
                *heading_out = side_angle_2;
                if (native::glc_reached_rope_side_facing((s32)his_record) != 0) {
                    nm::view::WrestlerView(his_record).run_flags() = (u16)(nm::view::WrestlerView(his_record).run_flags() | 0x1000u);
                }
            }
        }
    }

    u16 run_flags_6 = nm::view::WrestlerView(his_record).run_flags();
    if ((run_flags_6 & 4u) != 0u) {
        u16 area_bits_3 = nm::view::WrestlerView(his_record).area_bits();
        if ((area_bits_3 & 1u) != 0u) {
            nm::Vec3f rope_hit{};
            s32 quad = native::gcf_ray_to_ropes_native(native::math_read_vec3(his_record.a + 0x120u), (s32)nm::view::WrestlerView(his_record).travel_angle(), &rope_hit);
            s32 near_c = gce_ring_corner_near_vec(rope_hit, 0);
            nm::view::WrestlerView(his_record).corner() = (s16)near_c;
            s32 near_c_s16 = (s32)(s16)near_c;
            if (near_c_s16 == -1) {
                s32 travel_angle = nm::view::WrestlerView(his_record).travel_angle();
                nm::view::WrestlerView(his_record).corner() = (s16)quad;
                *heading_out = travel_angle;
                nm::view::WrestlerView(his_record).run_flags() = (u16)(nm::view::WrestlerView(his_record).run_flags() | 1u);
            } else {
                nm::view::WrestlerView(his_record).run_flags() = (u16)(nm::view::WrestlerView(his_record).run_flags() | 8u);
            }
        } else if ((area_bits_3 & 2u) != 0u) {
            s32 zone_index_2 = nm::view::WrestlerView(his_record).zone_index();
            s32 travel_angle_2 = nm::view::WrestlerView(his_record).travel_angle();
            s32 z_off = zone_index_2 * 4;
            s32 ang_diff = native::math_angle_difference(*P<s32>(nm::addr::side_angles_2 + (u32)z_off), travel_angle_2);
            s32 next_zone;
            if (ang_diff >= 0) {
                next_zone = zone_index_2 + 1;
            } else {
                next_zone = zone_index_2 - 1;
                nm::view::WrestlerView(his_record).flags_8a() = (u16)(nm::view::WrestlerView(his_record).flags_8a() | 4u);
            }
            s32 corner_idx = next_zone & 3;
            nm::view::WrestlerView(his_record).corner() = (s16)corner_idx;
            *heading_out = *P<s32>(nm::addr::side_angles + (u32)(corner_idx * 4));
            nm::view::WrestlerView(his_record).run_flags() = (u16)(nm::view::WrestlerView(his_record).run_flags() | 1u);
        } else {
            s32 travel_angle_3 = nm::view::WrestlerView(his_record).travel_angle();
            nm::view::WrestlerView(his_record).run_flags() = (u16)(run_flags_6 | 1u);
            *heading_out = travel_angle_3;
        }
    }

    s32 run_flags_bit3 = (s32)nm::view::WrestlerView(his_record).run_flags() & 8;
    if (run_flags_bit3 != 0) {
        s32 corner_2 = nm::view::WrestlerView(his_record).corner();
        *heading_out = native::math_angle_to((s32)(his_record + 0x120), (s32)(nm::addr::corner_points + (u32)(corner_2 * 0xC)));
    }

    // Probe one step along the heading for men and walls.
    f32 step_len = native::caa_walk_step_length(his_record, 8);
    P<void> move_vec = his_record + 0x288;
    native::math_vector_from_angle((s32)*heading_out, step_len, (s32)move_vec);
    s32 probe = native::pmc_probe_contact_moved_by((s32)his_record, (s32)move_vec, -1);
    if (probe != -1) {
        return 0;
    }

    u16 run_flags_10 = nm::view::WrestlerView(his_record).run_flags();
    if (((run_flags_10 & 1u) == 0u) || ((run_flags_10 & 0x1000u) != 0u)) {
        return 1;
    }

    s32 wall_hit = native::phys_wall_hit_at_offset((s32)his_record, 2, (s32)move_vec);
    if ((wall_hit & 0xFFFF) == 0) {
        return 1;
    }

    P<void> nearest_wall = nm::view::WrestlerView(his_record).nearest_wall();
    s32 wall_bit4 = (s32)nm::view::WallRecordView(nearest_wall).flags() & 0x10;
    if (wall_bit4 == 0) {
        return 0;
    }

    f32 cos_val = native::math_vec3_cos_between((s32)move_vec, (s32)(nearest_wall + 0x18));
    f64 cos_thresh = nm::f64_minus_0p642787609();
    return ((f64)cos_val < cos_thresh) ? 1 : 0;
}

// func_801252B0 (draw_league_table_row)
// Draws the league results grid: builds the cell vertices, draws the grid in two passes for the
// visible rows and columns, then overlays the result being revealed and the scroll markers.
void gce_draw_league_table_row(P<P<void>> display_list, P<void> row) {
    u32 dl_slot = display_list.a;

    P<void> style = nm::view::MenuRowView(row).style();
    P<void> style_points = *P<P<void>>(style + 0x4);

    s32 reveal_active = 0;
    s32 reveal_a = 0;
    s32 reveal_b = 0;
    if (nm::result_reveal_phase() == 2) {
        reveal_active = 1;
        reveal_a = nm::bracket_entrant_a();
        reveal_b = nm::bracket_entrant_b();
    }

    s32 vtx_base = nm::menu_vertex_cursor();
    // Build the 11x11 grid of cell corner vertices.
    for (s32 i = 0, y_off = 0; i < 0xB; ++i, y_off += 0xE) {
        for (s32 j = 0, x_off = 0; j < 0xB; ++j, x_off += 0xE) {
            s32 vtx_cur = nm::menu_vertex_cursor();
            s32 px = nm::view::RowStylePointView(style_points)[0].x();
            s32 py = nm::view::RowStylePointView(style_points)[0].y();
            nm::menu_vertex_cursor() = vtx_cur + 0x10;
            native::misc_fill_grey_textured_vertex(vtx_cur, static_cast<s32>(px + x_off), static_cast<s32>(py + y_off), 0, 0, 0);
        }
    }

    s32 kind_data = (s32)nm::view::MenuRowView(row).kind_data();
    s32 entrant_count = nm::entrant_count();
    s32 row_start = (kind_data >> 4) & 0xF;
    s32 col_start = kind_data & 0xF;
    s32 row_end;
    s32 col_end;
    s32 vtx_row_stride_start;
    s32 col_vtx_offset;

    if (entrant_count < 8) {
        row_end = entrant_count;
        col_end = entrant_count;
        vtx_row_stride_start = 0xB;
        col_vtx_offset = 1;
    } else if ((kind_data & 0x8000) != 0) {
        u32 g = *P<u32>(dl_slot);
        row_end = row_start + 9;
        col_end = col_start + 9;
        col_vtx_offset = 0;
        vtx_row_stride_start = 0;
        row_start -= 1;
        col_start -= 1;
        nm::view::GfxView(g)[0].w0() = (s32)0xE7000000u;
        nm::view::GfxView(g)[0].w1() = 0;
        nm::view::GfxView(g)[1].w0() = (s32)0xED300128u;
        nm::view::GfxView(g)[1].w1() = 0x5D4304;
        *P<u32>(dl_slot) = g + 0x10u;
    } else {
        row_end = row_start + 8;
        col_end = col_start + 8;
        vtx_row_stride_start = 0xB;
        col_vtx_offset = 1;
    }

    // Two passes over the visible rows.
    for (s32 pass = 0; pass < 2; ++pass) {
        u32 g_hdr = *P<u32>(dl_slot);
        nm::view::GfxView(g_hdr)[0].w0() = (s32)0xE7000000u;
        nm::view::GfxView(g_hdr)[0].w1() = 0;
        *P<u32>(dl_slot) = g_hdr + 0x8u;
        if (pass == 0) {
            nm::view::GfxView(g_hdr)[1].w0() = (s32)0xFB000000u;
            nm::view::GfxView(g_hdr)[1].w1() = -1;
            nm::view::GfxView(g_hdr)[2].w0() = (s32)0xFC51FEA3u;
            nm::view::GfxView(g_hdr)[2].w1() = 0x44FE773B;
            *P<u32>(dl_slot) = g_hdr + 0x18u;
        } else {
            native::gta_load_menu_picture_block((s32)dl_slot, 0x3E);
            u32 g_prim = *P<u32>(dl_slot);
            *P<u32>(dl_slot) = g_prim + 0x8u;
            native::ui_write_grey_prim_colour((s32)g_prim, 0, (s32)nm::view::MenuRowView(row).alpha());
            u32 g_comb = *P<u32>(dl_slot);
            nm::view::GfxView(g_comb).w0() = (s32)0xFC5196A3u;
            nm::view::GfxView(g_comb).w1() = 0x112CFE7F;
            *P<u32>(dl_slot) = g_comb + 0x8u;
        }

        s32 vtx_idx = vtx_row_stride_start;
        for (s32 r = row_start; r < row_end; ++r, vtx_idx += 0xB) {
            u32 g_vtx = *P<u32>(dl_slot);
            *P<u32>(dl_slot) = g_vtx + 0x8u;
            nm::view::GfxView(g_vtx).w0() = 0x0101602C;
            nm::view::GfxView(g_vtx).w1() = native::os_virtual_to_physical(vtx_base + (vtx_idx * 0x10));

            if (col_start < col_end) {
                bool r_is_a = (r == reveal_a);
                bool r_is_b = (r == reveal_b);
                s32 v0 = col_vtx_offset * 2;
                s32 v1 = v0 + 2;
                s32 v2 = v0 + 0x16;
                s32 v3 = v0 + 0x18;
                for (s32 c = col_start; c < col_end; ++c, v0 += 2, v1 += 2, v2 += 2, v3 += 2) {
                    bool emit_quad = false;
                    if (pass == 0) {
                        s32 shade = ((r + c) & 1) * 0x30;
                        if (r == nm::bracket_entrant_a()) {
                            shade += 0x60;
                            if (c == nm::bracket_entrant_b()) {
                                shade = 0xFF;
                            }
                        } else if (c == nm::bracket_entrant_b()) {
                            shade += 0x60;
                        }
                        u32 g_env = *P<u32>(dl_slot);
                        u32 ch = (u32)(shade & 0xFF);
                        nm::view::GfxView(g_env).w0() = (s32)0xFA000000u;
                        nm::view::GfxView(g_env).w1() = (s32)((ch << 0x18) | (ch << 0x10) | (ch << 8) | (u32)nm::view::MenuRowView(row).alpha());
                        *P<u32>(dl_slot) = g_env + 0x8u;
                        emit_quad = true;
                    } else {
                        bool skip_reveal_cell = (reveal_active != 0) &&
                            ((r_is_a && (c == reveal_b)) || (r_is_b && (c == reveal_a)));
                        if (!skip_reveal_cell) {
                            s32 pair_res = native::misc_check_league_pair(c, r);
                            if (pair_res != 0) {
                                u32 g_mod = *P<u32>(dl_slot);
                                u32 uv_top = ((u32)pair_res << 0x19) >> 0x10;
                                u32 uv_bot = ((u32)((pair_res * 0x10) + 0xF) << 0x15) >> 0x10;
                                nm::view::GfxView(g_mod)[0].w0() = (s32)((v0 & 0xFFFF) | 0x02140000);                                nm::view::GfxView(g_mod)[0].w1() = static_cast<s32>(uv_top);                                nm::view::GfxView(g_mod)[1].w0() = (s32)((v1 & 0xFFFF) | 0x02140000);                                nm::view::GfxView(g_mod)[1].w1() = (s32)(uv_top | 0x01E00000u);                                nm::view::GfxView(g_mod)[2].w0() = (s32)((v2 & 0xFFFF) | 0x02140000);                                nm::view::GfxView(g_mod)[2].w1() = static_cast<s32>(uv_bot);                                nm::view::GfxView(g_mod)[3].w0() = (s32)((v3 & 0xFFFF) | 0x02140000);                                nm::view::GfxView(g_mod)[3].w1() = (s32)(uv_bot | 0x01E00000u);                                *P<u32>(dl_slot) = g_mod + 0x20u;
                                emit_quad = true;
                            }
                        }
                    }

                    if (emit_quad) {
                        u32 g_tri = *P<u32>(dl_slot);
                        u32 v0_hi = (u32)(v0 & 0xFF) << 0x10;
                        u32 v3_b = (u32)(v3 & 0xFF);
                        nm::view::Span2iView(g_tri).start() = (s32)(v0_hi | ((u32)(v1 & 0xFF) << 8) | v3_b | 0x07000000u);
                        nm::view::Span2iView(g_tri).end() = (s32)(v0_hi | (v3_b << 8) | (u32)(v2 & 0xFF));
                        *P<u32>(dl_slot) = g_tri + 0x8u;
                    }
                }
            }
        }
    }

    // Overlay for the result currently being revealed.
    if (reveal_active != 0) {
        native::ama_draw_league_result_cells(P<P<void>>(dl_slot), reveal_a, reveal_b, col_start, row_start);
    }
    if ((nm::view::MenuRowView(row).kind_data() & 0x8000u) != 0u) {
        u32 g_end = *P<u32>(dl_slot);
        nm::view::GfxView(g_end)[0].w0() = (s32)0xE7000000u;
        nm::view::GfxView(g_end)[0].w1() = 0;
        nm::view::GfxView(g_end)[1].w0() = (s32)0xED000000u;
        nm::view::GfxView(g_end)[1].w1() = 0x7803C0;
        *P<u32>(dl_slot) = g_end + 0x10u;
    }
}

// func_800E30D8 (frame_camera_on_men)
// Default match camera: finds the bounding box of the wrestlers to keep in frame, derives the
// look-at point and eye height/distance for the current area, and eases the camera toward it.
void gce_frame_camera_on_men(void) {
    u32 slot_count = static_cast<u32>(nm_slot_count());
    s32 active_count = 0;
    f32 min_z = 0.0f;
    f32 min_x = 0.0f;
    f32 max_z = 0.0f;
    f32 max_x = 0.0f;

    const s32 flags_mask = nm::match_flags() & 0x01C82000;
    s32 framed = (flags_mask != 0)
        ? native::teams_slots_in_play_mask()
        : game::camera_slot_mask_any_count();

    if (((nm::match_flags() & 0x4000) != 0) || ((nm::match_rules() & 0x100000) != 0)) {
        framed = static_cast<s32>((static_cast<u32>(framed ^ 0xFC0) & 0xFFFFu) >> 6);
    }
    if ((framed & 0x3F) == 0) {
        framed |= 0x3F;
    }

    f32 avg_y = 0.0f;
    const s32 mask_val = native::rrcam_framing_mask(nm_arg<s32>(framed));
    bool first = true;
    // Bounding box of the framed wrestlers.
    for (u32 slot_idx = 0; slot_idx < slot_count; ++slot_idx) {
        if ((*P<s16>(nm::addr::match_slot_entrants + slot_idx * 2u) >= 0) && (((mask_val >> (slot_idx & 31u)) & 1) != 0)) {
            const u32 place_off = slot_idx * 0x14u;
            const f32 px = *P<f32>(nm::addr::slot_place_x + place_off);
            const f32 pz = *P<f32>(nm::addr::slot_place_z + place_off);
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
            active_count += 1;
            avg_y += *P<f32>(nm::addr::slot_place_y + place_off);
        }
    }

    f32 target_x = (max_x + min_x) * 0.5f;
    s32 count_u16 = active_count & 0xFFFF;
    f32 target_z = -(max_z + min_z) * 0.5f;
    if (count_u16 != 0) {
        avg_y /= (f32)count_u16;
    }

    f32 span_x = native::math_fabsf(static_cast<f32>(max_x - min_x));
    f32 span_z = native::math_fabsf(static_cast<f32>(max_z - min_z));
    f32 max_span = (span_z < span_x) ? span_x : span_z;

    f32 eye_z = 0.0f;
    f32 eye_y = 0.0f;
    s32 area_idx = (s32)(s16)(static_cast<u16>(nm::camera_area()) - 0xAu);
    // Area-specific camera limits.
    if ((u32)area_idx < 0xFu) {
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
            if (!(span_x < span_z)) {
                eye_y = (f32)((f64)(avg_y + 100.0f) + ((f64)max_span * nm::f64_0p8_2()));
                eye_z = (f32)((f64)(400.0f - min_z) + ((f64)span_x * nm::f64_1p2()));
            } else {
                eye_z = (400.0f - min_z) + (span_z * 0.5f);
                eye_y = (f32)((f64)(avg_y + 100.0f) + ((f64)max_span * nm::f64_0p5_21()));
            }
            break;
        case 10:
            eye_y = (avg_y + 200.0f) - (span_z * 0.0125f);
            avg_y += span_z * 0.0025f;
            eye_z = ((span_z * 0.05f) + 400.0f) - min_z;
            if (native::math_fabsf(static_cast<f32>(target_x)) > 90.0f) {
                target_x = (target_x < 0.0f) ? -90.0f : 90.0f;
            }
            break;
        case 11:
            avg_y += 50.0f;
            eye_y = avg_y + span_z;
            eye_z = (f32)((f64)(400.0f - min_z) + ((f64)span_x * nm::f64_1p2_2()));
            if (target_x < -340.0f) {
                target_x = -340.0f;
            } else if (target_x > 240.0f) {
                target_x = 240.0f;
            }
            break;
        case 12:
            eye_z = (500.0f - min_z) + (max_span * 0.05f) + ((min_z + 400.0f) * 0.5f);
            target_z -= (900.0f - span_z) * 0.33333334f;
            eye_y = (f32)((f64)(avg_y + 50.0f) + ((f64)max_span * nm::f64_1p4_3()));
            break;
        case 13:
            avg_y += 50.0f;
            eye_y = avg_y + span_z;
            eye_z = (f32)((f64)(400.0f - min_z) + ((f64)span_x * nm::ref<f64>(nm::addr::editor_state_music)));
            if (target_x > 475.0f) {
                target_x = 475.0f;
            } else if (target_x < -220.0f) {
                target_x = -220.0f;
            }
            break;
        case 14:
            avg_y += 50.0f;
            eye_y = avg_y + span_z;
            eye_z = (f32)((f64)(400.0f - min_z) + ((f64)span_x * nm::f64_1p2_3()));
            if (target_x > 310.0f) {
                target_x = 310.0f;
            } else if (target_x < -310.0f) {
                target_x = -310.0f;
            }
            break;
        default:
            break;
        }
    }

    // Snap targets that jumped too far, then ease the camera toward them.
    if (native::math_fabsf(static_cast<f32>(nm::match_camera_shot_at_x() - target_x)) > 40.0f) {
        nm::match_camera_shot_at_x() = target_x;
        nm::camera_shot_eye() = target_x;
    }
    if (native::math_fabsf(static_cast<f32>(nm::match_camera_shot_at_y() - avg_y)) > 40.0f) {
        nm::match_camera_shot_at_y() = avg_y;
    }
    if (native::math_fabsf(static_cast<f32>(nm::match_camera_shot_at_z() + max_z)) > 50.0f) {
        nm::match_camera_shot_at_z() = target_z;
    }
    if (native::math_fabsf(static_cast<f32>(nm::match_camera_shot_eye_y() - eye_y)) > 40.0f) {
        nm::match_camera_shot_eye_y() = eye_y;
    }
    if (native::math_fabsf(static_cast<f32>(nm::match_camera_shot_eye_z() - eye_z)) > 50.0f) {
        nm::match_camera_shot_eye_z() = eye_z;
    }

    native::gta_ease_toward(P<f32>(nm::addr::camera_shot_eye), P<f32>(nm::addr::camera_state));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_eye_y), P<f32>(nm::addr::match_camera_eye_y));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_eye_z), P<f32>(nm::addr::match_camera_eye_z));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_at_x), P<f32>(nm::addr::match_camera_at_x));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_at_y), P<f32>(nm::addr::match_camera_at_y));
    native::gta_ease_toward(P<f32>(nm::addr::match_camera_shot_at_z), P<f32>(nm::addr::match_camera_at_z));

    f32 cam_ex = nm::camera_state();
    f32 cam_ey = nm::match_camera_eye_y();
    f32 cam_ez = nm::match_camera_eye_z();
    f32 cam_ax = nm::match_camera_at_x();
    f32 cam_ay = nm::match_camera_at_y();
    f32 cam_az = nm::match_camera_at_z();
    nm::camera_copy() = cam_ex;
    nm::camera_copy_eye_y() = cam_ey;
    nm::camera_copy_eye_z() = cam_ez;
    nm::camera_copy_at_x() = cam_ax;
    nm::camera_copy_at_y() = cam_ay;
    nm::camera_copy_at_z() = cam_az;
    native::cam_set_frame(P<void>(nm::addr::camera_copy));
}

// func_8012BA50 (wrestler_state_189_grab_prize_atop_ladder)
// Wrestler state 189 (reaching for the prize on top of the ladder). Reaches up, hangs on and
// pulls; if the ladder is knocked away he falls, otherwise the match-winning grab completes.
void gce_wrestler_state_189_grab_prize_atop_ladder(P<void> step_context) {
    s32 slot_limit = nm_slot_count();
    s32 wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
    if (native::maf_attach_to_ladder(wrestler) != 0) {
        return;
    }

    u32 phase = static_cast<u32>(nm::view::WrestlerView(wrestler).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 6u) {
        return;
    }

    switch (phase) {
    // Phase 0: check that nobody else is already going for the prize.
    case 0: {
        nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        bool aborted = false;
        for (s32 i = 0;;) {
            auto other = wrestlers[i];
            if (other.superstar_s() != -1) {
                s32 my_slot = nm::view::StepContextView(step_context).slot();
                if (i != my_slot && other.state() == 0xB8) {
                    native::ama_set_wrestler_state(wrestler, 0xB1);
                    aborted = true;
                    break;
                }
            }
            i += 1;
            if (i >= slot_limit) {
                break;
            }
        }
        if (aborted) {
            break;
        }
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(wrestler).phase()) + 1u;
        nm::view::WrestlerView(wrestler).phase() = next_phase;
        [[fallthrough]];
    }
    // Phases 1-2: reach up for the prize.
    case 1: {
        native::ama_start_animation(wrestler, 0x32C5, 6);
        s32 below_2 = (nm::view::WrestlerView(wrestler).anim_frames_left() < 2) ? 1 : 0;
        if (below_2 != 0) {
            u16 spirit_raw = static_cast<u16>(nm::view::WrestlerView(wrestler).spirit());
            s32 spirit_s = (s32)(s16)spirit_raw;
            nm::view::WrestlerView(wrestler).flight_frames() = 0u;
            s32 ladder = nm::view::WrestlerView(wrestler).ladder();
            nm::view::WrestlerView(wrestler).turn_steps() = (s16)(0x28 - (spirit_s / 5));
            s32 ladder_off = ladder * 0xB4;
            f32 x = nm::view::MatchObjectView(nm::addr::match_objects + (u32)ladder_off).x();
            f32 z = nm::view::MatchObjectView(nm::addr::match_objects + (u32)ladder_off).z();
            f32 dist = native::math_length_xz(x, z);
            s32 next_p = ((f64)dist < nm::f64_30_7()) ? 3 : 2;
            native::eng_set_phase(wrestler, next_p);
        }
        break;
    }
    case 2:
        native::ama_start_animation(wrestler, 0x32C9, 6);
        native::maf_on_animation_ending((s32)step_context, 0);
        break;
    // Phases 3-4: hang on and pull; fall if the ladder has gone.
    case 3: {
        native::ama_start_animation(wrestler, 0x32C6, 0);
        s32 ladder = nm::view::WrestlerView(wrestler).ladder();
        s32 fallen = (s32)nm::view::MatchObjectView(nm::addr::match_objects + (u32)(ladder * 0xB4)).flags() & 0x4000;
        if (fallen == 0) {
            s32 mf_bits = (s32)nm::view::WrestlerView(wrestler).match_flags() & 0x801;
            if (mf_bits != 0) {
                native::eng_set_phase(wrestler, 2);
            } else {
                s16 turn_steps = nm::view::WrestlerView(wrestler).turn_steps();
                if (turn_steps < 0) {
                    native::eng_set_phase(wrestler, 4);
                } else {
                    if ((nm::view::StepContextView(step_context).controls_pressed() & 0xC030u) != 0u) {
                        nm::view::WrestlerView(wrestler).turn_steps() = (s16)(turn_steps - 1);
                    }
                    s32 held_bit10 = (s32)nm::view::StepContextView(step_context).controls_held() & 0x400;
                    if (held_bit10 == 0) {
                        nm::view::WrestlerView(wrestler).flight_frames() = 0u;
                    } else {
                        u16 ff = (u16)(static_cast<u16>(nm::view::WrestlerView(wrestler).flight_frames()) + 1u);
                        nm::view::WrestlerView(wrestler).flight_frames() = ff;
                        s32 lt_16 = ((s32)(s16)ff < 0x10) ? 1 : 0;
                        if (lt_16 == 0) {
                            native::eng_set_phase(wrestler, 2);
                        }
                    }
                }
            }
        }
        break;
    }
    case 4: {
        native::ama_start_animation(wrestler, 0x32C7, 6);
        s32 ladder = nm::view::WrestlerView(wrestler).ladder();
        s32 fallen = (s32)nm::view::MatchObjectView(nm::addr::match_objects + (u32)(ladder * 0xB4)).flags() & 0x4000;
        if (fallen == 0) {
            nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
            bool aborted = false;
            for (s32 j = 0;;) {
                auto other = wrestlers[j];
                j += 1;
                if (other.superstar_s() != -1 && (other.match_flags() & 0x801u) != 0) {
                    native::eng_set_phase(wrestler, 2);
                    aborted = true;
                    break;
                }
                if (j >= slot_limit) {
                    break;
                }
            }
            if (!aborted) {
                s32 below_2 = (nm::view::WrestlerView(wrestler).anim_frames_left() < 2) ? 1 : 0;
                if (below_2 != 0) {
                    P<void> target = nm::view::StepContextView(step_context).target_record();
                    nm::view::WrestlerView(target).match_flags() = (u16)(nm::view::WrestlerView(target).match_flags() | 0x800u);
                    P<void> target_2 = nm::view::StepContextView(step_context).target_record();
                    nm::view::WrestlerView(target_2).link_slot() = (s32)nm::view::WrestlerView(wrestler).slot();
                    u16 area_bits = nm::view::WrestlerView(wrestler).area_bits();
                    s32 ladder_4 = nm::view::WrestlerView(wrestler).ladder();
                    nm::view::WrestlerView(wrestler).area_bits() = (u16)(area_bits & 0xFFE7u);
                    s32 side = nm::view::WrestlerView(wrestler).side();
                    nm::view::MatchObjectView(nm::addr::match_objects + (u32)(ladder_4 * 0xB4)).climber_side(side) = -1;
                    s32 ladder_5 = nm::view::WrestlerView(wrestler).ladder();
                    native::gwm_knock_match_object(ladder_5, 1u, P<void>(0u), 0);
                    nm::view::WrestlerView(wrestler).ladder() = 3;
                    native::rom_give_wrestler_object(P<void>((u32)wrestler), 8);
                    native::eng_set_phase(wrestler, 5);
                }
            }
        }
        break;
    }
    // Phase 5: take the prize down.
    case 5: {
        native::ama_start_animation(wrestler, 0x32C8, 0);
        s32 anim_param_m2 = (s32)nm::view::WrestlerView(wrestler).anim_param() - 2;
        s32 anim_frame = nm::view::WrestlerView(wrestler).anim_frame();
        if (anim_frame == anim_param_m2) {
            native::sh_show_prize_grab_message();
        }
        if (native::maf_on_animation_ending((s32)step_context, 0) != 0) {
            native::cfg_release_held_object(wrestler, 1);
            s32 area_bit0 = (s32)nm::view::WrestlerView(wrestler).area_bits() & 1;
            if (area_bit0 == 0) {
                nm::view::WrestlerView(P<void>(wrestler)).y() = 0.0f;            } else {
                nm::view::WrestlerView(wrestler).y() = 90.0f;
            }
        }
        break;
    }
    default:
        break;
    }
}

// func_8013A0A4 (card_page_edit_action)
// Handles a menu action on the pay-per-view card pages (save, start or simulate a match, open a
// field editor, load a preset, new card, ...). Returns the page to show next (0xF = card page).
s32 gce_card_page_edit_action(s32 action) {
    s32 cursor = nm::card_page_cursor();
    P<void> menu_row = nm::card_screen_rows();
    P<void> menu_row_2 = menu_row + 0x330;

    // Dispatch on the action / row label id.
    switch (action) {
    case -0x510E: {
        s32 card_off = (s32)nm::card() * 0x36;
        u8 venue = *P<u8>(nm::addr::card_venue + (u32)card_off);
        *P<u16>(nm::addr::card_price + (u32)card_off) = *P<u16>(nm::addr::card_venue_classes + (u32)venue * 0xCu);
        native::tfs_set_card_progress_buttons();
        return 0x200;
    }
    case 0x619: {
        for (s32 off = 0x1DC; off >= 0; off -= 0x22) {
            nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off)).kind_s() = 0;
        }
        native::pmc_write_presets_to_save((s32)(nm::addr::card_presets + (u32)((s32)nm::card() * 0x36)));
        s32 res = native::rom_after_match_next_screen(1, 3, 0xF, 0, 0xF);
        nm::screen_history_count() = 0;
        nm::menu_sound() = 0x413;
        return res;
    }
    case 0x61A:
        nm::view::MenuRowView(menu_row)[6].flags() = (u16)(nm::view::MenuRowView(menu_row)[6].flags() & 0xFFF7u);
        native::awa_set_card_page_buttons();
        nm::screen_history_count() = 0;
        nm::menu_sound() = 0x402;
        return 0xF;
    case 0x622: {
        native::pmc_write_presets_to_save((s32)(nm::addr::card_presets + (u32)((s32)nm::card() * 0x36)));
        s32 res = native::rom_after_match_next_screen(1, 3, 0xF, 0, 0xF);
        nm::screen_history_count() = 0;
        nm::menu_sound() = 0x413;
        return res;
    }
    case 0x623:
    case 0x624: {
        s32 res = native::ssd_start_card_match((s32)nm::card_preset());
        nm::menu_sound() = 0x402;
        return res;
    }
    // Simulate the current card match instead of playing it.
    case 0x625: {
        native::ssd_start_card_match((s32)nm::card_preset());
        native::hooks_build_match_records();
        if (native::rom_simulate_match_result() == 0) {
            s32 rating = native::ssd_story_match_rating();
            native::wr_record_card_match_result(rating);
            native::pmc_write_presets_to_save((s32)(nm::addr::card_presets + (u32)((s32)nm::card() * 0x36)));
            s32 res = native::rom_after_match_next_screen(0, 9, (s32)nm::menu_screen(), 0, 0xF);
            native::awa_set_card_page_buttons();
            nm::screen_history_count() = 0;
            nm::menu_sound() = 0x402;
            return res;
        }
        s32 mf = nm::match_flags();
        nm::match_slot_controller_3() = 0;
        nm::match_slot_controller_2() = 0;
        nm::match_slot_controller_1() = 0;
        nm::match_slot_controllers() = 0;
        nm::vs_card_cursor() = 0;
        nm::match_flags() = mf | 0x08000000;
        nm::menu_sound() = 0x402;
        return 0x19;
    }
    case 0x633:
        nm::page_to_open() = 0;
        native::title_save_screen(0x407, 0);
        return 0xF;
    case 0x641: {
        s32 aud = native::chs_card_audience_level();
        s32 res = native::rom_after_match_next_screen(3, 4, 2, aud, 0xF);
        nm::screen_history_count() = 0;
        nm::menu_sound() = 0x402;
        return res;
    }
    case 0x642: {
        native::pmc_place_card_rows(1);
        P<s16> def6(static_cast<P<void>>(nm::view::MenuRowView(menu_row)[6].def()).a);
        nm::view::MenuRowView(menu_row)[6].flags() = (u16)(nm::view::MenuRowView(menu_row)[6].flags() & 0xFFF0u);
        P<s16> def6_2(static_cast<P<void>>(nm::view::MenuRowView(menu_row)[6].def()).a);
        u16 flags6 = nm::view::MenuRowView(menu_row)[6].flags();
        nm::view::MenuRowView(menu_row)[6].x() = (f32)*P<s16>(def6);
        s16 def6_y = nm::view::MenuRowDefView(def6_2).y();
        nm::view::MenuRowView(menu_row)[6].flags() = (u16)(flags6 & 0xFFF7u);
        nm::view::MenuRowView(menu_row)[6].y() = (f32)def6_y;
        nm::card_page_cursor() = 6;
        nm::card_mode() = 1u;
        native::chs_select_card_match(-1);
        s32 match_cnt = (s32)*P<u8>(nm::addr::card_match_count + (u32)((s32)nm::card() * 0x36));
        s32 filled = 0;
        for (s32 i = 0; i < match_cnt; ++i) {
            filled += (*P<s8>(nm::addr::card_match_filled + (u32)i) != 0) ? 1 : 0;
        }
        s32 label_set = (filled >= (s32)*P<u8>(nm::addr::card_match_count + (u32)((s32)nm::card() * 0x36))) ? 0x505 : 0x104;
        native::tfs_set_button_row_labels(label_set);
        s16 hist = nm::screen_history_count();
        nm::card_current_match() = 0;
        if (hist > 0) {
            nm::screen_history_count() = (s16)(hist - 1);
        }
        nm::menu_sound() = 0x402;
        return 0xF;
    }
    case 0x643: {
        s32 res = 0xF;
        if (nm::card_mode() == 1u) {
            native::pmc_place_card_rows(0);
            nm::card_mode() = 0u;
            nm::view::MenuRowView(menu_row)[6].flags() = (u16)(nm::view::MenuRowView(menu_row)[6].flags() | 2u);
            native::tfs_set_button_row_labels(0x506);
            nm::card_page_cursor() = 0;
        } else {
            res = nm::menu_screen();
            nm::page_to_open() = 2;
            nm::front_end_sequence() = 0x74;
        }
        s16 hist = nm::screen_history_count();
        nm::menu_sound() = 0x403;
        if (hist > 0) {
            nm::screen_history_count() = (s16)(hist - 1);
        }
        return res;
    }
    // Field editors for the card's name, venue, subtitle and similar fields.
    case 0x510D:
    case 0x510F: {
        s32 res = native::sls_open_field_editor(action);
        nm::menu_sound() = 0x402;
        return res;
    }
    case 0x510E:
        nm::menu_sound() = 0x402;
        return 5;
    case 0x5110: {
        s32 res = native::hooks_number_setup();
        nm::menu_sound() = 0x402;
        return res;
    }
    case 0x5111: {
        nm::measure_value() = (s32)*P<u16>(nm::addr::card_preset_date + (u32)((s32)nm::card() * 0x36));
        s32 res = native::sls_open_field_editor(0x5111);
        nm::menu_sound() = 0x402;
        return res;
    }
    case 0x5112: {
        u8 meas = *P<u8>(nm::addr::card_measure + (u32)((s32)nm::card() * 0x36));
        nm::measure_value() = (meas == 0xFFu) ? 0x60 : (s32)meas;
        s32 res = native::sls_open_field_editor(0x5112);
        nm::menu_sound() = 0x402;
        return res;
    }
    case 0x5113: {
        s32 card_off = (s32)nm::card() * 0x36;
        u32 val = 1u;
        if ((u32)(card_off + (s32)nm::addr::card_preset_subtitle) != 0u) {
            val = *P<u16>(nm::addr::card_price + (u32)card_off);
        }
        nm::measure_value() = (s32)val;
        s32 res = native::sls_open_field_editor(0x5113);
        nm::menu_sound() = 0x402;
        return res;
    }
    // Load one of the three saved card presets.
    case 0x6800:
    case 0x6801:
    case 0x6802: {
        u16 row_label = nm::view::MenuRowView(menu_row)[cursor].label();
        nm::card() = (s8)row_label;
        native::tfs_load_presets_from_save((s32)(nm::addr::card_presets + (u32)((s32)(s8)row_label * 0x36)));
        if (*P<u8>(nm::addr::card_presets + (u32)((s32)nm::card() * 0x36)) != 0u) {
            nm::view::MenuScreenView(nm::addr::card_screen).moving() = 2;
            s32 sel = native::chs_select_card_match(-2);
            s32 label_set = (nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(sel * 0x22)).kind() != 0u) ? 0x102 : 0x101;
            native::tfs_set_button_row_labels(label_set);
            u16 flags = nm::view::MenuRowView(menu_row_2).flags();
            nm::view::MenuRowView(menu_row_2).choice() = -1;
            nm::card_current_match() = -1;
            nm::view::MenuRowView(menu_row_2).alpha() = (s8)0xFF;
            nm::menu_sound() = 0x401;
            nm::view::MenuRowView(menu_row_2).flags() = (u16)(flags & 0xFFF0u);
            nm::card_page_cursor() = 9;
        } else {
            native::pmc_place_card_rows(0);
            native::tfs_set_button_row_labels(0x104);
            nm::card_page_cursor() = 0;
        }
        s16 hist = nm::screen_history_count();
        nm::menu_sound() = 0x402;
        if (hist > 0) {
            nm::screen_history_count() = (s16)(hist - 1);
        }
        return 0xF;
    }
    default:
        return 0xF;
    }
}

// Host-vector mirror of otf_find_wall_at_body_offset.
static s32 gce_find_wall_at_body_offset_vec(P<void> wrestler, const nm::Vec3f& offset) {
    nm::Vec3f seg_start{};
    const auto w = nm::view::WrestlerView(wrestler);
    if (((s32)w.area_bits() & 2) != 0) {
        seg_start.x = w.x();
        seg_start.y = (f32)((f64)w.y() + *P<f64>(nm::addr::f64_seg_start_y_offset_a));
        seg_start.z = w.z();
        if (((s32)w.flags_8a() & 0x800) != 0) {
            s32 dir60 = w.zone_index();
            if (dir60 == 1 || dir60 == 3) {
                seg_start.z = w.body_z();
            } else if (dir60 == 0 || dir60 == 2) {
                seg_start.x = w.body_x();
            }
        }
    } else {
        seg_start.x = w.body_x();
        seg_start.y = (f32)((f64)w.y() + *P<f64>(nm::addr::f64_seg_start_y_offset_b));
        seg_start.z = w.body_z();
    }

    const nm::Vec3f seg_end = native::math_vec3_add_native(seg_start, offset);

    s32 zone_list = nm::view::WrestlerView(wrestler).zone_override();
    if (zone_list == 0) {
        s32 flags82 = (s32)nm::view::WrestlerView(wrestler).area_bits();
        if ((flags82 & 1) != 0) {
            zone_list = nm::addr::arena_ring_wall_list;
        } else if ((flags82 & 2) != 0) {
            s32 off = nm::view::WrestlerView(wrestler).zone_index() * 4;
            zone_list = *P<s32>(nm::addr::wall_list_by_zone_a + static_cast<u32>(off));
        } else if ((flags82 & 4) != 0) {
            s32 area = nm::match_area();
            s32 row = (area < 0xA) ? 0 : (area - 9);
            s32 quad = native::math_quadrant_of_vector((s32)(wrestler + 0x120).a);
            s32 entry_ptr = (quad * 4) + ((row * 0x10) + (s32)LIFT_BASE(arena_zone_table, nm::addr::ring_zone_table, nm::addr::ring_zone_table));
            zone_list = *P<s32>(P<void>(entry_ptr));
        } else if ((flags82 & 0x40) != 0) {
            const u32 t2_top = native::arena_table2_zone_top();
            zone_list = (t2_top != 0u && nm::view::WrestlerView(wrestler).x() >= 0.0f)
                ? (s32)t2_top
                : (s32)LIFT_BASE(arena_zone_top, nm::addr::arena_zone_top_default, nm::addr::arena_zone_top_default);
        } else if ((flags82 & 0x80) != 0) {
            zone_list = nm::addr::arena_backstage_wall_list_a;
        } else if ((flags82 & 0x100) != 0) {
            zone_list = nm::addr::arena_backstage_wall_list_b;
        } else if ((flags82 & 0x400) != 0) {
            s32 off = nm::view::WrestlerView(wrestler).zone_index() * 4;
            zone_list = *P<s32>(nm::addr::wall_list_by_zone_b + static_cast<u32>(off));
        } else {
            zone_list = nm::addr::arena_backstage_wall_list_c;
        }
    }

    const s32 wf_slot = static_cast<s32>(w.slot());
    const bool wf_hiac_filter = native::hiac_is_active();
    const bool wf_crowd_filter = native::arena_crowd_brawl_active() &&
        ((static_cast<u16>(w.area_bits()) & 4u) != 0u) && ((static_cast<u16>(w.area_bits()) & 1u) == 0u);
    const bool wf_on_crowd = wf_crowd_filter && native::crowd_slot_on_crowd_side(wf_slot);

    P<void> span = *P<P<void>>(P<void>(zone_list));
    s32 hit_wall = 0;
    while (span.a != 0 && hit_wall == 0) {
        s32 wall = *P<s32>(span);
        for (;;) {
            bool skip_wall = false;
            if (wf_hiac_filter &&
                native::hiac_should_skip_wall(wf_slot, nm::view::WallRecordView(static_cast<u32>(wall)).wall_number())) {
                skip_wall = true;
            }
            if (!skip_wall && wf_crowd_filter) {
                const u16 wfl = nm::view::WallRecordView(static_cast<u32>(wall)).flags();
                const bool is_outer = (wfl & crowd_brawl::kWallBarricadeOuter) != 0u;
                const bool is_inner = ((wfl & 0x1020u) == 0x1020u) && !is_outer;
                skip_wall = wf_on_crowd ? is_inner : (is_outer || (wfl & crowd_brawl::kWallCrowdPeople) != 0u);
            }
            if (!skip_wall && native::maf_segment_hits_wall_quad_native(seg_start, seg_end, P<void>(wall), nullptr, nullptr, 0) != 0) {
                hit_wall = wall;
                break;
            }
            s32 last_wall = nm::view::PairWordView(span).second();
            if (wall == last_wall) {
                break;
            }
            wall = nm::view::WallRecordView(wall).next();
        }
        zone_list += 4;
        if (hit_wall == 0) {
            span = *P<P<void>>(P<void>(zone_list));
        }
    }

    if (hit_wall == 0) {
        return 0;
    }
    nm::view::WrestlerView(wrestler).nearest_wall() = P<void>(hit_wall);
    nm::view::WrestlerView(wrestler).second_wall() = P<void>(hit_wall);
    return (s32)nm::view::WallRecordView(hit_wall).kind() & 0xF00;
}

// func_8011C5AC (pick_whip_target)
// Works out where an Irish whip sends the opponent: picks the whip direction, finds the wall in
// that direction and classifies it (ropes, corner, cage, backstage objects, ...). Returns the
// resulting whip target code.
s32 gce_pick_whip_target(s32 step) {
    s32 match_flags_bit16 = nm::match_flags() & 0x10000;
    if (match_flags_bit16 != 0) {
        return 0;
    }

    // Probe for a wall in the whip direction; it must be roughly ahead.
    s32 whip_dir = native::maf_pick_whip_direction(step);
    s32 whip_off = whip_dir * 4;
    const nm::Vec3f whip_probe = native::math_vector_from_angle_native(*P<s32>(nm::addr::whip_side_angles + (u32)whip_off), 100.0f);
    s32 his_rec_init = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 found_wall = gce_find_wall_at_body_offset_vec(P<void>(his_rec_init), whip_probe) & 0xFFFF;
    if (found_wall == 0) {
        return 0;
    }

    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    const nm::Vec3f facing_vec = native::math_vector_from_angle_native(nm::view::WrestlerView(his_record).facing(), 1.0f);
    s32 his_record_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    P<void> nw_cos = nm::view::WrestlerView(his_record_2).nearest_wall();
    f32 cos_val = native::math_vec3_cos_between_native(facing_vec, native::math_read_vec3(nw_cos.a + 0x18u));
    f64 cos_thresh = nm::f64_minus_0p707106781_2();
    if (!(cos_thresh < (f64)cos_val)) {
        return 0;
    }

    s32 his_record_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    P<void> nearest_wall = nm::view::WrestlerView(his_record_3).nearest_wall();
    const u16 nw_flags = static_cast<u16>(nm::view::WallRecordView(nearest_wall).flags());
    // Native In-Crowd Fighting: C-Up in front grapple facing an outer corner barricade throws the opponent
    // seamlessly back over the barricade onto the ringside floor (same button as throw out/into ring).
    if (native::arena_crowd_brawl_active() &&
        (nw_flags & (crowd_brawl::kWallBarricadeVault | crowd_brawl::kWallBarricadeOuter)) ==
            (crowd_brawl::kWallBarricadeVault | crowd_brawl::kWallBarricadeOuter)) {
        native::awa_set_pair_states(his_record_3, 0xD, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0xE);
        s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 0x400u);
        return 1;
    }
    s32 nw_bit7 = (s32)nw_flags & 0x80;
    // Classify the wall that was found.
    if (nw_bit7 != 0) {
        s32 wall_num = static_cast<s16>(nm::view::WallRecordView(nearest_wall).wall_number());
        s32 wall_m29 = wall_num - 0x1D;
        if ((u32)(wall_num - 1) < 4u) {
            s32 area_bit0 = (s32)nm::view::WrestlerView(his_record_3).area_bits() & 1;
            bool use_ring_whip = true;
            if (area_bit0 != 0) {
                s32 mr_bit10 = nm::match_rules() & 0x400;
                if (mr_bit10 != 0) {
                    use_ring_whip = false;
                }
            }
            if (use_ring_whip) {
                native::awa_set_pair_states(his_record_3, 0xD, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0xE);
                s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 1u);
                return 1;
            }
        }

        s32 wall_m25 = wall_num - 0x19;
        if ((u32)wall_m29 < 0x1Au) {
            native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xF, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x10);
            s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 2u);
            return 1;
        }

        s32 in_25_27 = (((u32)wall_m25 < 3u) || (wall_num >= 970 && wall_num <= 972)) ? 1 : 0;
        if (in_25_27 != 0) {
            native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xF, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x10);
            s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 4u);
            return 1;
        }

        s32 hr7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        P<void> nw2 = nm::view::WrestlerView(hr7).nearest_wall();
        u16 nw_kind = nm::view::WallRecordView(nw2).kind();
        if ((nw_kind & 0x20u) != 0u) {
            native::awa_set_pair_states(hr7, 0xD, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0xE);
            s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 0x10u);
            return 1;
        }
        if (wall_num == 0xA6) {
            native::awa_set_pair_states(hr7, 0xF, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x10);
            s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 8u);
            return 1;
        }
        if ((nw_kind & 0x40u) != 0u) {
            native::awa_set_pair_states(hr7, 0xD, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0xE);
            s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 0x20u);
            return 1;
        }
        if ((u32)(wall_num - 0x9C) < 4u) {
            native::awa_set_pair_states(hr7, 0xF, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x10);
            s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 0x40u);
            return 1;
        }
        if ((nw_kind & 0x80u) != 0u) {
            native::awa_set_pair_states(hr7, 0xD, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0xE);
            s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 0x80u);
            return 1;
        }
        if ((u32)(wall_num - 0xC4) < 4u) {
            bool use_backstage_whip = false;
            if (wall_num == 0xC5) {
                use_backstage_whip = ((nm::backstage_intact_bits() & 0x20u) == 0u);
            } else {
                if (wall_num == 0xC7) {
                    s32 bit6 = (s32)nm::backstage_intact_bits() & 0x40;
                    use_backstage_whip = (bit6 == 0);
                } else {
                    s32 is_c6 = (wall_num == 0xC6) ? 1 : 0;
                    use_backstage_whip = ((wall_num == 0xC4) || (is_c6 != 0));
                }
            }
            if (use_backstage_whip) {
                native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xF, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x10);
                s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 0x100u);
                return 1;
            }
        }

        s32 hr14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        P<void> nw3 = nm::view::WrestlerView(hr14).nearest_wall();
        s32 kind_bit12 = (s32)nm::view::WallRecordView(nw3).kind() & 0x1000;
        if (kind_bit12 != 0) {
            native::awa_set_pair_states(hr14, 0xD, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0xE);
            s32 hr = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr).state_counter() = (u16)(nm::view::WrestlerView(hr).state_counter() | 0x200u);
            return 1;
        }
    }

    // Look further along the same line for what the target will run into.
    const nm::Vec3f whip_probe_2 = native::math_vec3_scale_native(whip_probe, 2.0f);
    s32 target_rec = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    if ((gce_find_wall_at_body_offset_vec(P<void>(target_rec), whip_probe_2) & 0xFFFF) != 0) {
        s32 target_rec_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        P<void> target_nw = nm::view::WrestlerView(target_rec_2).nearest_wall();
        if ((nm::view::WallRecordView(target_nw).flags() & 0x200u) != 0u) {
            s32 hr16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr16).nearest_wall() = target_nw;
        }
    }

    s32 hr17 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    P<void> nw4 = nm::view::WrestlerView(hr17).nearest_wall();
    s32 out_v0 = 0;
    if ((nm::view::WallRecordView(nw4).flags() & 0x200u) != 0u) {
        s32 target_rec_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        if (((nm::view::WrestlerView(target_rec_3).control_flags() & 0x10u) != 0u) &&
            ((nm::match_flags() & 0x100000) == 0) &&
            ((nm::match_rules() & 0x200000) == 0)) {
            out_v0 = 2;
        }
    }
    return out_v0;
}

// func_80113474 (wrestler_state_68_74_pin_count_attacker)
// Wrestler states 68/74 (attacker during a pin attempt). Starts the cover, holds it while the
// count runs (ending on a kick-out, break or three count), and then plays the release.
void gce_wrestler_state_68_74_pin_count_attacker(P<void> step) {
    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    native::ama_push_out_of_walls_with_partners(his_record, target_record, 0, 0);

    s32 his_record_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record_2).phase();

    switch (phase) {
    // Phase 0: start the cover animation.
    case 0: {
        s32 wrestler = his_record_2;
        s32 anim_file;
        s32 kind;
        if (nm::view::WrestlerView(his_record_2).state() == 0x44) {
            anim_file = (s32)nm::view::WrestlerView(his_record_2).anim_file() + 2;
            kind = 0;
        } else {
            s32 move_owner = nm::view::WrestlerView(his_record_2).move_owner();
            s32 move_index = nm::view::WrestlerView(his_record_2).move_index();
            s32 rec_addr = (s32)(nm::addr::slot_move_records + (u32)(move_owner * 0x224) + (u32)move_index);
            s32 entry_id = (s32)*P<u8>((u32)rec_addr) + 0x124;
            native::gameplay_wrestler_set_move(his_record_2, move_owner, entry_id);
            anim_file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
            wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            kind = 1;
        }
        native::ama_start_animation(wrestler, anim_file, kind);
        s32 hr8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 new_phase = nm::view::WrestlerView(hr8).phase() + 1;
        nm::view::WrestlerView(hr8).phase() = new_phase;
        [[fallthrough]];
    }
    // Phase 1: hold the pin until it is broken or the count completes.
    case 1: {
        s32 hr9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(hr9).flags_80() = (u16)(nm::view::WrestlerView(hr9).flags_80() | 0x140u);
        s32 hr10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(hr10).break_flags() & 0x80u) != 0u) {
            s32 tr5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            u16 target_mf = nm::view::WrestlerView(tr5).match_flags();
            if (((target_mf & 1u) != 0u) && ((target_mf & 2u) == 0u)) {
                nm::view::WrestlerView(hr10).break_flags() = 8u;
                s32 tr6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                nm::view::WrestlerView(tr6).break_flags() = 0u;
            }
            s32 hr11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 bf_low5 = (s32)nm::view::WrestlerView(hr11).break_flags() & 0x1F;
            if (bf_low5 == 0) {
                u16 pressed = nm::view::StepContextView(step).controls_pressed();
                s32 pressed_bit4 = (s32)pressed & 0x10;
                if ((pressed_bit4 != 0) || (native::pmc_match_play_on_hold() != 0)) {
                    s32 hr12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    nm::view::WrestlerView(hr12).break_flags() = (u16)(nm::view::WrestlerView(hr12).break_flags() | 1u);
                    s32 tr7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    nm::view::WrestlerView(tr7).break_flags() = (u16)(nm::view::WrestlerView(tr7).break_flags() | 0x40u);
                }
            }
        }
        s32 hr13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(hr13).break_flags() = (u16)(nm::view::WrestlerView(hr13).break_flags() | 0x80u);
        s32 hr14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 frames_left = nm::view::WrestlerView(hr14).anim_frames_left();
        bool end_pin = (frames_left <= 0);
        if (!end_pin) {
            u16 bf14 = nm::view::WrestlerView(hr14).break_flags();
            s32 bf14_mask = (s32)bf14 & 0x13;
            end_pin = (bf14_mask != 0);
        }
        if (end_pin) {
            u16 bf4 = nm::view::WrestlerView(hr14).break_flags();
            s32 new_bf = (s32)bf4 | 0x20;
            if ((bf4 & 0x1Fu) != 0u) {
                nm::view::WrestlerView(hr14).break_flags() = (u16)new_bf;
                s32 hr15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u16 bf5 = nm::view::WrestlerView(hr15).break_flags();
                s32 anim_off;
                if ((bf5 & 0x10u) != 0u) {
                    anim_off = 6;
                } else if ((bf5 & 8u) != 0u) {
                    anim_off = 4;
                } else {
                    anim_off = 2;
                }
                s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 st = nm::view::WrestlerView(w2).state();
                s32 file_3;
                if (st == 0x44) {
                    s16 af2 = nm::view::WrestlerView(w2).anim_file();
                    file_3 = anim_off + (s32)af2;
                } else {
                    file_3 = native::movex_anim(w2, anim_off);
                    w2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                }
                native::ama_start_animation(w2, file_3, 6);
                s32 hr16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 next_phase = nm::view::WrestlerView(hr16).phase() + 1;
                nm::view::WrestlerView(hr16).phase() = next_phase;
            } else {
            }
        }
        break;
    }
    // Phases 2-3: release, staying together with the pinned man.
    case 2: {
        s16 anim_frame = nm::view::WrestlerView(his_record_2).anim_frame();
        if ((s32)anim_frame == static_cast<s32>(native::awa_animation_event_frame((s32)nm::view::WrestlerView(his_record_2).anim_file(), 2))) {
            native::aud_play_menu_sound(1);
        }
        native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        s32 hr6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 frames_left = nm::view::WrestlerView(hr6).anim_frames_left();
        if (frames_left <= 0) {
            native::wrs_finish_animation_file(hr6);
            native::wh_clear_partner_links(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
            s32 hr7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 bf_bit4 = (s32)nm::view::WrestlerView(hr7).break_flags() & 0x10;
            if (bf_bit4 != 0) {
                native::gcf_state_after_animation(hr7);
            } else {
                native::wh_change_state(hr7, 0x30);
            }
        }
        break;
    }
    case 3: {
        s32 tr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        nm::Vec3f pull_delta = native::math_vec3_sub_native(
            native::math_read_vec3(static_cast<u32>(his_record_2 + 0x12C)),
            native::math_read_vec3(static_cast<u32>(tr2 + 0x12C)));
        pull_delta.y = 0.0f;
        native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), pull_delta);
        native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        s32 hr3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 frames_left = nm::view::WrestlerView(hr3).anim_frames_left();
        if (frames_left <= 0) {
            s32 move_owner = nm::view::WrestlerView(hr3).move_owner();
            s32 tr3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 move_index = nm::view::WrestlerView(hr3).move_index();
            u16 move_id = *P<u16>(nm::addr::slot_moveset_move_ids + (u32)(move_owner * 0x448) + (u32)(move_index * 2));
            nm::view::WrestlerView(tr3).move_value() = move_id;
            native::wrs_finish_animation_file(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
            s32 hr4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 move_rec = static_cast<s32>(P<void>(nm::view::WrestlerView(hr4).move_record()).a);
            s32 mf_bit20 = nm::view::MoveRecordView(move_rec).flags() & 0x100000;
            if (mf_bit20 != 0) {
                s32 new_facing = native::math_add_angles(nm::view::WrestlerView(hr4).facing(), 0x800);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing() = new_facing;
            }
            s32 tr4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 target_facing = nm::view::WrestlerView(tr4).facing();
            s32 own_facing = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing();
            s32 ang_diff = native::math_angle_difference(target_facing, own_facing);
            s32 w3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w3).corner() = (s16)((ang_diff < 0) ? 1 : 3);
            s32 hr5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s16 corner = nm::view::WrestlerView(hr5).corner();
            s32 file = (corner == 1) ? 0x2FEC : 0x300A;
            native::ama_start_animation(hr5, file, 1);
            native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 1);
        }
        break;
    }
    default:
        break;
    }
}

// Big-endian 32-bit load from an address that need not be word aligned (MIPS LWL/LWR pair).
static inline u32 gce_c4_unaligned_load32(u32 a) {
    u32 shift = (a & 3u) * 8u;
    u32 first = nm::ref<u32>(a & ~3u);
    u32 last = nm::ref<u32>((a + 3u) & ~3u);
    return shift == 0u ? first : (first << shift) | (last >> (32u - shift));
}

// Big-endian 32-bit store to an address that need not be word aligned (MIPS SWL/SWR pair).
static inline void gce_c4_unaligned_store32(u32 a, u32 v) {
    nm::ref<u8>(a) = (u8)(v >> 24);
    nm::ref<u8>(a + 1u) = (u8)(v >> 16);
    nm::ref<u8>(a + 2u) = (u8)(v >> 8);
    nm::ref<u8>(a + 3u) = (u8)v;
}

// func_8010C58C (ai_plan_133_take_ladder)
// Computer-player plan 133 (fetch the ladder): walks to the ladder, picks it up when it is free
// and close enough, then carries on according to the situation. Gives up if the ladder is out of
// reach, already held, or the steps run out.
void gce_ai_plan_133_take_ladder(void) {
    f32 ladder_x = nm::ladder_object_x();
    f32 ladder_z = nm::ladder_object_z();
    // Where the ladder is lying decides whether it can be reached at all.
    f32 zone = native::floor_zone_at(ladder_x, ladder_z, P<s32>(0u));

    s32 required_mask = 4;
    if ((f64)zone > 0.0) {
        f32 z_val = nm::ladder_object_z();
        required_mask = 1;
        f32 mag = native::misc_abs_float(z_val);
        if (nm::f64_280_10() < (f64)mag) {
            required_mask = 0x40;
        }
    }

    u32 ai_rec = nm::ref<u32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_rec).plan_step());
    s32 step_off = (s32)(plan_step * 4u);
    if (plan_step >= 6u) {
        native::ai_set_plan(0);
        return;
    }

    switch (plan_step) {
    case 0: {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(rec).plan_step_count() = 0;
        nm::view::AiRecordView(rec).plan_distance() = 0.0f;    }
    [[fallthrough]];
    // Step 1: approach the ladder and pick it up when close and unclaimed.
    case 1: {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        bool sit_ok = true;
        if (own_sit != 0x2A) {
            if (own_sit < 0x2B) {
                if (own_sit != 1) {
                    sit_ok = false;
                }
            } else {
                s32 below_48 = (own_sit < 0x30) ? 1 : 0;
                if (own_sit >= 0x32 || below_48 != 0) {
                    sit_ok = false;
                }
            }
        }
        if (!sit_ok) {
            native::ai_set_plan(0);
            return;
        }

        s32 held_by = nm::view::MatchObjectView(nm::addr::ladder_match_object).held_by();
        if (held_by != -1) {
            native::ai_set_plan(0);
            return;
        }

        u32 wr5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 state = nm::view::WrestlerView(wr5).state();
        if ((u32)(state - 0x9E) < 2u) {
            u32 rec5 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec5).plan_distance() = nm::view::AiRecordView(rec5).plan_distance() + 1.0f;
        }

        u32 wr2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        f32 dx = nm::view::MatchObjectView(nm::addr::ladder_match_object).x() - nm::view::WrestlerView(wr2).body_x();
        f32 dz = nm::view::MatchObjectView(nm::addr::ladder_match_object).z() - nm::view::WrestlerView(wr2).body_z();
        f32 dist = native::math_length_xz(dx, dz);

        bool close_and_masked = false;
        if ((f64)dist < nm::f64_100_16()) {
            u32 wr_now = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u32 half_82 = (u32)nm::view::WrestlerView(wr_now).area_bits();
            s32 masked = (s32)(half_82 & (u32)required_mask);
            close_and_masked = (masked != 0);
        }

        if (close_and_masked) {
            u32 rec_now = nm::ref<u32>(nm::addr::ai_record_now);
            s32 next_step = (s32)(static_cast<u32>(nm::view::AiRecordView(rec_now).plan_step()) + 1u);
            nm::view::AiRecordView(rec_now).plan_step() = (u32)next_step;
        } else {
            f32 abs_dx = native::misc_abs_float(dx);
            if (nm::f64_70() < (f64)abs_dx) {
                u32 rec9 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 held = (s32)nm::view::AiRecordView(rec9).buttons_held();
                s32 new_held = (dx < 0.0f) ? (held | 0x200) : (held | 0x100);
                nm::view::AiRecordView(rec9).buttons_held() = (s16)new_held;
            }

            f32 abs_dz = native::misc_abs_float(dz);
            if (nm::f64_70_2() < (f64)abs_dz) {
                u32 rec10 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 held = (s32)nm::view::AiRecordView(rec10).buttons_held();
                s32 new_held = (dz < 0.0f) ? (held | 0x400) : (held | 0x800);
                nm::view::AiRecordView(rec10).buttons_held() = (s16)new_held;
            }

            u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
            u32 wr3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            nm::view::AiRecordView(rec2).buttons_pressed() = 8;
            u32 touching = nm::view::WrestlerView(wr3).touching();
            s32 touching_below_100 = (touching < 0x64u) ? 1 : 0;
            if (touching_below_100 != 0) {
                u32 first_wr = static_cast<u32>(nm::first_wrestler());
                s32 flags = (s32)(nm::view::WrestlerView(first_wr)[touching].flags_80() & 0x18u);
                bool can_step = false;
                if (flags != 0) {
                    s32 psc = nm::view::AiRecordView(rec2).plan_step_count();
                    can_step = (psc == 0);
                }
                if (can_step) {
                    if (nm::view::AiRecordView(rec2).plan_distance() > 40.0f) {
                        nm::view::AiRecordView(rec2).plan_step() = 3;
                    } else {
                        s32 held5 = (s32)nm::view::AiRecordView(rec2).buttons_held();
                        nm::view::AiRecordView(rec2).plan_step_count() = 1;
                        s32 new_held = held5 | 4;
                        nm::view::AiRecordView(rec2).buttons_held() = (u16)new_held;
                    }
                } else {
                    native::ai_set_plan(0);
                    return;
                }
            }
        }
        break;
    }
    // Steps 2-5: carry it and react to the opponent until the plan completes.
    case 2: {
        u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::view::AiRecordView(rec3).own_situation() == 1) {
            if (nm::view::MatchObjectView(nm::addr::ladder_match_object).held_by() == -1) {
                nm::view::AiRecordView(rec3).buttons_pressed() = 2;
                nm::view::AiRecordView(rec3).buttons_held() = 2u;
                if (native::core_chance_in_1000(0x1F4) != 0) {
                    native::ai_set_plan(0);
                    return;
                }
            } else {
                native::ai_set_plan(0);
                return;
            }
        } else {
            native::ai_set_plan(0);
            return;
        }
        break;
    }
    case 3: {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        s32 tsit = nm::view::AiRecordView(rec).target_situation();
        if (tsit == 0xF) {
            f32 tdist = nm::view::AiRecordView(rec).target_distance();
            f32 rdist = nm::view::AiRecordView(rec).reach_distance();
            if (rdist < tdist) {
                s32 dpad = native::ctrl_ai_dpad_toward_target();
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (u16)dpad;
            } else {
                s32 next_step = (s32)(static_cast<u32>(nm::view::AiRecordView(rec).plan_step()) + 1u);
                nm::view::AiRecordView(rec).plan_step() = (u32)next_step;
            }
        } else {
            native::ai_set_plan(0);
            return;
        }
        break;
    }
    case 4: {
        u32 rec6 = nm::ref<u32>(nm::addr::ai_record_now);
        u32 ps3 = static_cast<u32>(nm::view::AiRecordView(rec6).plan_step());
        nm::view::AiRecordView(rec6).buttons_held() = 0x10u;
        nm::view::AiRecordView(rec6).plan_step() = ps3 + 1u;
        break;
    }
    case 5: {
        u32 wr = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 state2 = nm::view::WrestlerView(wr).state();
        if (state2 == 0x38) {
            s32 phase = nm::view::WrestlerView(wr).phase();
            if (phase < 4) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x10u;
            }
        } else {
            native::ai_set_plan(0);
            return;
        }
        break;
    }
    }
}

// func_801145E4 (height_weight_page_run)
// Per-frame handler for the editor's height / weight page: Up/Down and the C buttons change the
// value (C buttons in larger steps), the readout and arrow widgets are refreshed on change, A
// accepts and B cancels.
void gce_height_weight_page_run(P<void> editor) {
    u8 out_buf[0x30];

    s32 page_kind = nm::page_kind();
    s32 orig_val = nm::height_weight_value();
    s32 max_val = ((-(s32)(page_kind != 0)) & 0x1F7) | 0x27;

    // D-pad Up / Down: one step up or down within the allowed range.
    if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0) {
        if (orig_val < max_val) {
            nm::height_weight_value() = orig_val + 1;
        }
    }
    if ((nm::view::EditorStateView(editor).repeating() & 0x400u) != 0) {
        s32 cur = nm::height_weight_value();
        if (cur > 0) {
            nm::height_weight_value() = cur - 1;
        }
    }

    // C buttons: larger steps; the step sizes differ between the height and weight pages.
    if (nm::page_kind() == 0) {
        if ((nm::view::EditorStateView(editor).repeating() & 4u) != 0) {
            s32 cur = nm::height_weight_value();
            u32 sub = (u32)(cur - 0xC);
            if (sub < 0x18u) {
                nm::height_weight_value() = (s32)sub;
            } else if ((u32)cur < 0x24u) {
                nm::height_weight_value() = 0;
            }
        }
        if ((nm::view::EditorStateView(editor).repeating() & 8u) != 0) {
            s32 cur = nm::height_weight_value();
            if (cur < 0x18) {
                nm::height_weight_value() = cur + 0xC;
            } else if (cur < 0x24) {
                nm::height_weight_value() = 0x23;
            }
        }
    } else {
        if ((nm::view::EditorStateView(editor).repeating() & 4u) != 0) {
            s32 cur = nm::height_weight_value();
            u32 sub = (u32)(cur - 0xA);
            if (sub < 0x1EAu) {
                nm::height_weight_value() = (s32)sub;
            } else if ((u32)cur < 0x1F4u) {
                nm::height_weight_value() = 0;
            }
        }
        if ((nm::view::EditorStateView(editor).repeating() & 8u) != 0) {
            s32 cur = nm::height_weight_value();
            if (cur < 0x1EA) {
                nm::height_weight_value() = cur + 0xA;
            } else if (cur < 0x1F4) {
                nm::height_weight_value() = 0x1F3;
            }
        }
        if ((nm::view::EditorStateView(editor).repeating() & 2u) != 0) {
            s32 cur = nm::height_weight_value();
            u32 sub = (u32)(cur - 0x64);
            if (sub < 0x190u) {
                nm::height_weight_value() = (s32)sub;
            } else if ((u32)cur < 0x1F4u) {
                nm::height_weight_value() = 0;
            }
        }
        if ((nm::view::EditorStateView(editor).repeating() & 1u) != 0) {
            s32 cur = nm::height_weight_value();
            if (cur < 0x190) {
                nm::height_weight_value() = cur + 0x64;
            } else if (cur < 0x1F4) {
                nm::height_weight_value() = 0x1F3;
            }
        }
    }

    s32 cur_val = nm::height_weight_value();
    // Value changed: play the tick sound and refresh the readout and arrows.
    if (orig_val != cur_val) {
        native::menu_play_sound_panned(0x404, 0x80);
        s32 pk2 = nm::page_kind();
        if (pk2 == 0) {
            s32 h = nm::height_weight_value();
            native::awa_format_height_text_host((u32)h, out_buf, sizeof(out_buf), 0, 0);
            native::gwm_make_text_widget_host(1, 0x16, 0x7D, 0x78, 0xA, 0xC, out_buf, 5, 0x1C, -1);
            native::gwm_menu_widget_command(1, 0x16, 0, 0x8005, 0, 0);
            s32 scale = native::eng_height_to_model_scale(nm::height_weight_value());
            u32 preview = nm::view::EditorStateView(editor).actors();
            nm::view::SceneActorView(preview).wanted_size() = (s16)scale;
        } else {
            s32 w = nm::height_weight_value();
            native::tfs_format_weight_text_host((u32)w, out_buf, sizeof(out_buf), 0);
            native::gwm_make_text_widget_host(1, 0x17, 0x7D, 0x78, 0xA, 0xC, out_buf, 5, 0x1C, -1);
            native::gwm_menu_widget_command(1, 0x17, 0, 0x8005, 0, 0);
            native::gwm_menu_widget_command(1, 0x22, 0x14, 1, 0, 3);

            s32 hw10 = nm::height_weight_value();
            s32 below_56 = ((u32)hw10 < 0x38u) ? 1 : 0;
            s32 class_idx = 2;
            if (below_56 == 0) {
                s32 in_mid = ((u32)(hw10 - 0x38) < 0x4Bu) ? 1 : 0;
                if (in_mid == 0) {
                    s32 diff = hw10 - 0x83;
                    if (hw10 != 0x1F4 && hw10 != 0x1F7) {
                        s32 in_heavy = ((u32)diff < 0xA9u) ? 1 : 0;
                        class_idx = 1;
                        if (in_heavy == 0) {
                            class_idx = (hw10 == 0x1F5) ? 1 : 0;
                        }
                    }
                }
            }
            native::gwm_menu_widget_command(1, class_idx + 0x22, 0x14, 0, 0, 0);
        }

        s32 hw11 = nm::height_weight_value();
        s32 cmd_lo = (hw11 == 0) ? 0x80 : 5;
        native::gwm_menu_widget_command(1, 0x29, 0, cmd_lo, 0, 0);

        s32 hw12 = nm::height_weight_value();
        s32 cmd_hi = (hw12 == max_val) ? 0x80 : 5;
        native::gwm_menu_widget_command(1, 0x28, 0, cmd_hi, 0, 0);
    }

    u16 pressed = nm::view::EditorStateView(editor).pressed();
    s32 pressed_a = (s32)(pressed & 0x8000u);
    bool exit_page = false;
    // A accepts the value, B cancels; either leaves the page.
    if (pressed_a != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        if (nm::page_kind() == 0) {
            s32 new_h = nm::height_weight_value();
            nm::view::EditorStateView(editor.a).profile_height_s() = (s8)new_h;
        } else {
            s32 new_w = nm::height_weight_value();
            nm::view::EditorStateView(editor).profile_weight() = static_cast<u16>((s16)new_w);        }
        exit_page = true;
    } else {
        s32 pressed_b = (s32)(pressed & 0x4000u);
        if (pressed_b != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            exit_page = true;
        }
    }

    if (exit_page) {
        u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
        u32 preview = nm::view::EditorStateView(editor).actors();
        s32 back_page = nm::view::EditorPageView(page).back_page();
        nm::view::EditorStateView(editor).page() = back_page;
        nm::view::SceneActorView(preview).wanted_size() = 0;
        nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    }
}

// func_8011EA7C (build_superstar_select)
// Superstar Select step 2: once the old widgets are gone, builds the page (frame, title,
// backdrop, box list, hint and arrow widgets), positions the cursor on the remembered superstar,
// and draws the nine photo tiles and the large photo.
void gce_build_superstar_select(P<void> editor) {
    s32 gone = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (gone == 0) {
        return;
    }

    // Frame, title and backdrop widgets, then the list of boxes for the current select mode.
    native::htm_build_page_frame_widgets(0);
    u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
    nm::select_box() = 0;
    nm::select_box_half() = 0u;
    nm::select_confirmed() = 0;
    nm::view::EditorPageView(page).cursor() = 0;

    native::maf_select_title_widgets(1);
    native::qcs_select_backdrop_widgets(1);
    s32 unlocked = native::maf_list_unlocked_items(0, 0, (s32)(editor.a + 0x4E0u));
    s32 sm = nm::select_mode();
    nm::view::EditorStateView(editor).unlocked_count() = unlocked;

    bool info_flag = false;
    if (sm == 4) {
        info_flag = true;
    } else if (sm < 5) {
        if (sm < 3) {
            if (sm >= 0) {
                info_flag = true;
            }
        }
    } else {
        if (sm == 6) {
            info_flag = true;
        }
    }
    nm::superstar_select_info_flag() = info_flag ? 1 : 0;

    s32 fill_mode = (nm::select_mode() == 3) ? 1 : 0;
    s32 box_count = native::roster_page_editor_build((s32)nm::addr::select_boxes, fill_mode, 0);
    nm::select_box_count() = box_count;

    // Put the cursor on the superstar to start from.
    if ((u32)(nm::select_mode() - 1) < 2u) {
        u32 preview = nm::view::EditorStateView(editor).actors();
        u32 dst = nm::addr::select_saved_preview_looks;
        u32 preview2 = nm::view::EditorStateView(editor).actors();
        s32 superstar = nm::view::EditorStateView(editor).superstar();
        s32 costume = nm::view::EditorStateView(editor).costume();
        u32 src = preview + 0x2AFu;
        u16 wanted_size = static_cast<u16>(nm::view::SceneActorView(preview2).wanted_size());
        s32 align_bits = (s32)((src | dst) & 3u);
        nm::select_ally_saved_superstar() = (s16)superstar;
        nm::select_ally_saved_costume() = (s16)costume;
        nm::select_ally_saved_size() = wanted_size;

        u32 src_end = preview + 0x2DFu;
        if (align_bits != 0) {
            do {
                u32 w0 = gce_c4_unaligned_load32(src + 0u);
                u32 w4 = gce_c4_unaligned_load32(src + 4u);
                u32 w8 = gce_c4_unaligned_load32(src + 8u);
                u32 wc = gce_c4_unaligned_load32(src + 0xCu);
                gce_c4_unaligned_store32(dst + 0u, w0);
                gce_c4_unaligned_store32(dst + 4u, w4);
                gce_c4_unaligned_store32(dst + 8u, w8);
                gce_c4_unaligned_store32(dst + 0xCu, wc);
                src += 0x10u;
                dst += 0x10u;
            } while (src != src_end);
        } else {
            do {
                s32 w0 = nm::view::Quad4iView(src).w0();
                s32 w4 = nm::view::Quad4iView(src).w1();
                s32 w8 = nm::view::Quad4iView(src).w2();
                s32 wc = nm::view::Quad4iView(src).w3();
                nm::view::Quad4iView(dst).w0() = w0;
                nm::view::Quad4iView(dst).w1() = w4;
                nm::view::Quad4iView(dst).w2() = w8;
                nm::view::Quad4iView(dst).w3() = wc;
                src += 0x10u;
                dst += 0x10u;
            } while (src != src_end);
        }
        gce_c4_unaligned_store32(dst + 0u, gce_c4_unaligned_load32(src + 0u));
        gce_c4_unaligned_store32(dst + 4u, gce_c4_unaligned_load32(src + 4u));
        gce_c4_unaligned_store32(dst + 8u, gce_c4_unaligned_load32(src + 8u));
        nm::view::CostumeLooksChunkView(dst).b12() = nm::view::CostumeLooksChunkView(src).b12();
        nm::view::CostumeLooksChunkView(dst).b13() = nm::view::CostumeLooksChunkView(src).b13();
        nm::view::CostumeLooksChunkView(dst).b14() = nm::view::CostumeLooksChunkView(src).b14();

        u32 ally_ss = nm::ref<u32>(nm::addr::ally_result_superstar);
        s32 row = nm::view::EditorStateView(editor).page();
        s32 bc = nm::select_box_count();
        s32 id = *P<s32>(ally_ss);
        native::sls_find_select_box_of_id(id, (s32)nm::addr::select_box, row, bc, (s32)nm::addr::select_boxes);
        u32 ally_cost = nm::ref<u32>(nm::addr::ally_result_costume);
        nm::view::EditorStateView(editor).costume() = *P<s32>(ally_cost);
    } else if (nm::remembered_superstar_set() == 0u) {
        nm::view::EditorStateView(editor).costume() = 0;
    } else {
        s32 id2 = nm::remembered_superstar();
        s32 bc2 = nm::select_box_count();
        s32 row2 = nm::view::EditorStateView(editor).page();
        native::sls_find_select_box_of_id(id2, (s32)nm::addr::select_box, row2, bc2, (s32)nm::addr::select_boxes);
        s32 new_cost = nm::remembered_costume();
        nm::remembered_superstar_set() = 0u;
        nm::view::EditorStateView(editor).costume() = new_cost;
    }

    s32 entry_cnt = (s32)native::editor_box_entry_count(nm::select_box());
    nm::editor_cursor_limit() = entry_cnt;
    native::editor_box_ensure_seated(nm::select_box(), nm::select_held_id());

    // Arrow, hint and banner widgets.
    native::gla_make_picture_widget(1, 0x37, 0, 0, 0x2D, 0x2D, 0x4A9A, 0x4A99, -1, -1, 0x1000);
    native::gla_make_picture_widget(1, 0x36, 0, 0, 0x2D, 0x2D, 0x4A98, 0x4A97, 0x37, -1, 0x1001);
    native::gwm_menu_widget_command(1, 0x37, 7, 0xFF, 0, 1);
    native::gwm_menu_widget_command(1, 0x36, 0x21, 0, 0, 0);
    native::gla_make_picture_widget(1, 2, 0x7D, 0xC8, 0xE6, 0x30, 0x4A9C, 0x4A9B, -1, -1, 3);
    native::gla_make_picture_widget(1, 0x3A, 0, 0, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);
    native::gla_make_picture_widget(1, 0x39, 0, 0, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);
    native::gwm_menu_widget_command(1, 0x3A, 5, 0x5A, 0, 0);
    native::gwm_menu_widget_command(1, 0x39, 5, 0x10E, 0, 0);
    native::gwm_menu_widget_command(1, 0x39, 2, 0x8E, 0xCF, 0);
    native::gwm_menu_widget_command(1, 0x3A, 2, 0x9E, 0xD0, 0);
    native::gwm_make_text_widget(1, 0x2F, 0xBE, 0xD0, 0xC, 0xE, (s32)nm::addr::superstar_select_hint_str, 5, -1, -1);
    native::gwm_menu_widget_command(1, 0x2F, 8, -0x373800, 0, 0);
    native::gla_make_picture_widget(1, 0x30, 0xD6, 0xD0, 0x10, 0x12, 0x4A92, 0x4A91, -1, -1, 0);
    native::gla_make_picture_widget(1, 0x3B, 0x52, 0xC8, 0x80, 0x30, 0x4A80, 0x4A7F, -1, -1, 1);

    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).x() = 30.0f;
    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).y() = 100.0f;
    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).z() = -750.0f;
    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).facing() = 0x8E3;
    *P<s32>(nm::view::EditorStateView(editor).next_screen_words()) = -2;

    u32 page2 = static_cast<u32>(nm::view::EditorStateView(editor).page());
    s32 sb = nm::select_box();
    s32 cost2 = nm::view::EditorStateView(editor).costume();
    s32 ss_id = (s32)native::editor_box_entry_id(sb, nm::view::EditorPageView(page2).cursor());
    nm::view::EditorStateView(editor).superstar() = ss_id;
    native::agm_fill_select_record(P<void>((s32)editor.a), ss_id, cost2, 0);

    s32 sb2 = nm::select_box();
    u8 half = nm::select_box_half();
    nm::view::EditorStateView(editor).state_260() = 0x19;
    nm::page_input_delay() = 0x14;
    native::otf_make_select_box_title(sb2, (s32)nm::addr::select_boxes, (s32)half, 2);

    // Photo tiles for the current box, then the big photo for the cursor.
    for (s32 i = 0; i < 9; ++i) {
        u32 page3 = static_cast<u32>(nm::view::EditorStateView(editor).page());
        s32 cell_cost;
        s32 cell_sb;
        s32 cell_half;
        if (i == nm::view::EditorPageView(page3).cursor()) {
            cell_half = (s32)nm::select_box_half();
            cell_sb = nm::select_box();
            cell_cost = nm::view::EditorStateView(editor).costume();
        } else {
            cell_sb = nm::select_box();
            cell_half = (s32)nm::select_box_half();
            cell_cost = 0;
        }
        native::roster_edit_photo_tile(i, cell_cost, cell_sb, (s32)nm::addr::select_boxes, cell_half, 2);
    }

    native::pmc_select_picture_widgets(1);
    u32 page4 = static_cast<u32>(nm::view::EditorStateView(editor).page());
    u8 conf_byte = nm::select_confirmed_low_byte();
    s32 sb3 = nm::select_box();
    s32 cursor = nm::view::EditorPageView(page4).cursor();
    s32 cost3 = nm::view::EditorStateView(editor).costume();
    native::roster_edit_photo_big(cursor, cost3, sb3, (s32)nm::addr::select_boxes, 2, (s32)conf_byte);

    s32 mode_in_4_5 = ((u32)(nm::select_mode() - 4) < 2u) ? 1 : 0;
    if (mode_in_4_5 != 0) {
        native::roster_edit_photo_big(-1, 0, 0, 0, 2, 0);
    }
    nm::select_pick_made() = 0;
    nm::superstar_select_step() = 0;
}

// func_80147A20 (bracket_match_points)
// Computes the screen points for a bracket match's connector lines from the bracket layout
// (single bracket or two halves) and the match's round and side, writing 6 s16 coordinates to 'points_out'.
s32 gce_bracket_match_points_native(P<void> bracket, s32 match, s16 points_out[6], s32 arg3) {
    s32 table = arg3;
    s32 row = 0;
    s32 side = 0;

    s32 bracket_word_8 = nm::view::BracketInfoView(bracket).count_b();
    // Single bracket vs. two halves: find the round and position of this match.
    if (bracket_word_8 == 0) {
        s32 bw4 = nm::view::BracketInfoView(bracket).count_a();
        if ((s32)(s8)match >= bw4 - 1) {
            return 0;
        }
        u32 bw4_m3 = (u32)(bw4 - 3);
        if (bw4_m3 < 6u) {
            switch (bw4) {
            case 3: table = (s32)nm::addr::bracket_layout_3_entrants; break;
            case 4: table = (s32)nm::addr::bracket_layout_4_entrants; break;
            case 5: table = (s32)nm::addr::bracket_layout_5_entrants; break;
            case 6: table = (s32)nm::addr::bracket_layout_6_entrants; break;
            case 7: table = (s32)nm::addr::bracket_layout_7_entrants; break;
            case 8: table = (s32)nm::addr::bracket_layout_8_entrants; break;
            }
        }
        row = match;
        side = 1;
    } else {
        s32 total = nm::view::BracketInfoView(bracket).count_a() + bracket_word_8;
        if ((s32)(s8)match >= total - 2) {
            return 0;
        }
        u32 total_m9 = (u32)(total - 9);
        if (total_m9 < 8u) {
            s32 match_off = (s32)(s8)match * 2;
            u32 side_tbl = 0u;
            u32 row_tbl = 0u;
            u32 side1_layout = 0u;
            u32 side2_layout = 0u;
            switch (total) {
            case 9:
                side_tbl = nm::addr::bracket_split_9_side; row_tbl = nm::addr::bracket_split_9_row;
                side1_layout = nm::addr::bracket_layout_5_entrants; side2_layout = nm::addr::bracket_side2_layout_4;
                break;
            case 10:
                side_tbl = nm::addr::bracket_split_10_side; row_tbl = nm::addr::bracket_split_10_row;
                side1_layout = nm::addr::bracket_layout_5_entrants; side2_layout = nm::addr::bracket_side2_layout_5;
                break;
            case 11:
                side_tbl = nm::addr::bracket_split_11_side; row_tbl = nm::addr::bracket_split_11_row;
                side1_layout = nm::addr::bracket_layout_6_entrants; side2_layout = nm::addr::bracket_side2_layout_5;
                break;
            case 12:
                side_tbl = nm::addr::bracket_split_12_side; row_tbl = nm::addr::bracket_split_12_row;
                side1_layout = nm::addr::bracket_layout_6_entrants; side2_layout = nm::addr::bracket_side2_layout_6;
                break;
            case 13:
                side_tbl = nm::addr::bracket_split_13_side; row_tbl = nm::addr::bracket_split_13_row;
                side1_layout = nm::addr::bracket_layout_7_entrants; side2_layout = nm::addr::bracket_side2_layout_6;
                break;
            case 14:
                side_tbl = nm::addr::bracket_split_14_side; row_tbl = nm::addr::bracket_split_14_row;
                side1_layout = nm::addr::bracket_layout_7_entrants; side2_layout = nm::addr::bracket_side2_layout_7;
                break;
            case 15:
                side_tbl = nm::addr::bracket_split_15_side; row_tbl = nm::addr::bracket_split_15_row;
                side1_layout = nm::addr::bracket_layout_8_entrants; side2_layout = nm::addr::bracket_side2_layout_7;
                break;
            case 16:
                side_tbl = nm::addr::bracket_split_16_side; row_tbl = nm::addr::bracket_split_16_row;
                side1_layout = nm::addr::bracket_layout_8_entrants; side2_layout = nm::addr::bracket_side2_layout_8;
                break;
            }
            if (*P<s8>(side_tbl + (u32)match_off) == 1) {
                side = 1;
                table = (s32)side1_layout;
            } else {
                side = 2;
                table = (s32)side2_layout;
            }
            row = (s32)*P<u8>(row_tbl + (u32)match_off);
        }
    }

    u32 entry = (u32)table + (u32)((s32)(s8)row * 0x50);
    s32 side_val = (s32)(s8)side;

    if (side_val == 1) {
        points_out[0] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p0_x());
        points_out[1] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p0_y());
        points_out[2] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p3_x());
        points_out[3] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p3_y());
        points_out[4] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p5_x());
        points_out[5] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p5_y());
    } else {
        points_out[0] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p1_x());
        points_out[1] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p1_y());
        points_out[2] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p4_x());
        points_out[3] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p4_y());
        points_out[4] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p2_x());
        points_out[5] = (s16)LIFT_TRUNC_W_S(nm::view::BracketMatchPointsView(entry).p2_y());
    }
    return 1;
}

s32 gce_bracket_match_points(P<void> bracket, s32 match, P<void> points, s32 arg3) {
    s16 pts[6]{};
    s32 ret = gce_bracket_match_points_native(bracket, match, pts, arg3);
    if (ret != 0) {
        for (u32 i = 0; i < 6u; ++i) {
            *P<s16>(points.a + i * 2u) = pts[i];
        }
    }
    return ret;
}

// func_800FA26C (ai_choose_by_move_kind_at_rising_target)
// Computer-player chooser used when the target is getting up: picks a plan from the kind of move
// the player's slot is set up for (turnbuckle dive, corner move, strike, grapple, ...), his
// distance and flags. Returns 1 when a plan was chosen.
s32 gce_ai_choose_by_move_kind_at_rising_target(void) {
    u32 wr2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(wr2).held_flags() & 1u) != 0) {
        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x10;
    }

    u32 ai_rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tsit = nm::view::AiRecordView(ai_rec).target_situation();
    if (tsit == 0x13) {
        s32 plan = (nm::f64_130_12() < (f64)nm::view::AiRecordView(ai_rec).target_distance()) ? 0x30 : 0x37;
        native::ai_set_plan(plan);
        return 1;
    }

    u32 wr4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    u8 mf = nm::view::WrestlerView(wr4).meter_flags();
    s32 mf_bit1 = (s32)(mf & 2u);
    if (mf_bit1 != 0) {
        native::ai_set_plan(0x32);
        return 1;
    }

    s16 slot = nm::view::WrestlerView(wr4).slot();
    if (*P<s32>(nm::addr::ai_slot_move_kind + (u32)((s32)slot * 4)) == 0) {
        return 0;
    }

    u16 cb = nm::view::AiRecordView(ai_rec).choice_bits();
    if ((cb & 8u) != 0 && (mf & 4u) == 0) {
        return 0;
    }

    u32 wr = nm::ref<u32>(nm::addr::ai_wrestler_now);
    s16 slot2 = nm::view::WrestlerView(wr).slot();
    s32 mk = *P<s32>(nm::addr::ai_slot_move_kind + (u32)((s32)slot2 * 4));

    // Move kinds with dedicated plans.
    switch (mk) {
    case 0x101: {
        s32 bit2 = (s32)(nm::view::WrestlerView(wr).meter_flags() & 4u);
        if (bit2 == 0) {
            return 0;
        }
        return native::sls_ai_try_turnbuckle_dive_plan() != 0 ? 1 : 0;
    }
    case 0x69:
        native::ai_set_plan(5);
        return 1;
    case 0x100:
        return native::sls_ai_try_turnbuckle_dive_plan() != 0 ? 1 : 0;
    case 0x111:
        return native::ai_try_corner_plan_on_down_target() != 0 ? 1 : 0;
    case 0x113: {
        s32 bit2 = (s32)(nm::view::WrestlerView(wr).meter_flags() & 4u);
        if (bit2 == 0) {
            return 0;
        }
        return native::ai_try_corner_plan_on_down_target() != 0 ? 1 : 0;
    }
    default:
        break;
    }

    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    // Too far away: close in first.
    if (nm::f64_130_13() < (f64)nm::view::AiRecordView(rec2).target_distance()) {
        native::ai_set_plan(0x30);
        return 1;
    }

    u16 cb2 = nm::view::AiRecordView(rec2).choice_bits();
    // Otherwise choose by the control bits available to him.
    if ((cb2 & 0x1000u) != 0) {
        s32 af_bit4 = (s32)(nm::view::AiRecordView(rec2).ai_flags() & 0x10u);
        if (af_bit4 != 0) {
            s32 nbh = native::misc_not_behind_him(nm::ref<s32>(nm::addr::ai_wrestler_now), P<void>(nm::ref<s32>(nm::addr::ai_target_now)));
            s32 plan;
            if (nbh == 0) {
                plan = 0x64;
            } else {
                s32 bit14 = (s32)(nm::view::AiRecordView(nm::ai_record_now()).choice_bits() & 0x4000u);
                plan = (bit14 != 0) ? 2 : 1;
            }
            native::ai_set_plan(plan);
            return 1;
        }

        u32 wr3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s16 slot3 = nm::view::WrestlerView(wr3).slot();
        s32 mk3 = *P<s32>(nm::addr::ai_slot_move_kind + (u32)((s32)slot3 * 4));
        switch (mk3) {
        case 0x68:
            native::ai_set_plan(4);
            return 1;
        case 0xC0:
            native::ai_set_plan(0xB);
            return 1;
        case 0xC2:
            native::ai_set_plan(0xC);
            return 1;
        case 0xC4:
            native::ai_set_plan(0xD);
            return 1;
        case 0xC6:
            native::ai_set_plan(0xE);
            return 1;
        case 0x116:
            return native::ama_ai_try_plan_89() != 0 ? 1 : 0;
        default:
            return 0;
        }
    } else if ((cb2 & 0x2000u) != 0) {
        if ((nm::view::AiRecordView(rec2).ai_flags() & 0x10u) != 0) {
            s32 plan = (native::misc_not_behind_him(nm::ref<s32>(nm::addr::ai_wrestler_now), P<void>(nm::ref<s32>(nm::addr::ai_target_now))) == 0) ? 0x64 : 1;
            native::ai_set_plan(plan);
            return 1;
        }
        return 0;
    } else if ((cb2 & 0x100u) != 0) {
        s32 bit14 = (s32)(cb2 & 0x4000u);
        s32 plan;
        if ((cb2 & 0x10u) == 0) {
            s32 nbh2 = native::misc_not_behind_him(nm::ref<s32>(nm::addr::ai_wrestler_now), P<void>(nm::ref<s32>(nm::addr::ai_target_now)));
            plan = 0x64;
            if (nbh2 != 0) {
                s32 bit14_3 = (s32)(nm::view::AiRecordView(nm::ai_record_now()).choice_bits() & 0x4000u);
                plan = (bit14_3 == 0) ? 1 : 2;
            }
        } else {
            plan = (bit14 == 0) ? 1 : 2;
        }
        native::ai_set_plan(plan);
        return 1;
    } else {
        s32 bit9 = (s32)(cb2 & 0x200u);
        if (bit9 == 0) {
            return 0;
        }
        native::ai_set_plan(9);
        return 1;
    }
}

// func_801326E0 (tournament_page_action)
// Handles a menu action on the tournament / league page: next match, swapping entrants on the
// bracket, starting or simulating the current match, saving and quitting. Returns the next page.
s32 gce_tournament_page_action(s32 action) {
    s32 context = native::ovl_menu_context();

    // Dispatch on the action id.
    switch (action) {
    case 0x61A: {
        nm::screen_history_count() = 0;
        s32 res = native::caa_next_tournament_match();
        nm::menu_sound() = 0x413;
        return res;
    }
    case -0x61A: {
        s32 res = native::caa_next_tournament_match();
        nm::bracket_entrant_b() = 0x10;
        nm::bracket_entrant_a() = 0x10;
        native::tfs_set_button_row_labels(0x81);
        nm::bracket_cursor() = 0x14;
        nm::bracket_match() = -1;
        return res;
    }
    // Entrant swap: cancel, begin or complete a swap between two bracket rows.
    case -0x44B: {
        s32 mark = native::hfs_mark_bracket_row(-1, nm::keyboard_grid_column());
        s32 phase = nm::tournament_phase();
        nm::bracket_entrant_a() = (s16)mark;
        if (phase == 1) {
            nm::bracket_cursor() = (s16)(mark + 1);
        }
        nm::keyboard_grid_column() = -1;
        for (s32 i = 0; i < 3; ++i) {
            u32 row_base = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a) + (u32)(i * 0x88);
            u16 flags = nm::view::MenuRowView(row_base)[20u].flags();
            if ((flags & 0xBu) == 0u) {
                nm::view::MenuRowView(row_base)[20u].flags() = (u16)(flags & 0xFFFBu);
            }
        }
        s16 shc = nm::screen_history_count();
        if (shc > 0) {
            nm::screen_history_count() = (s16)(shc - 1);
        }
        nm::menu_sound() = 0x403;
        return 0xA;
    }
    case -0x44A: {
        if (context == 0xE) {
            u32 bw = static_cast<u32>(nm::bracket_widgets());
            if (nm::view::MenuRowView(bw).kind_data() != 0u) {
                nm::view::MenuRowView(bw).kind_data() = 0u;
                u32 bw3 = static_cast<u32>(nm::bracket_widgets());
                nm::view::MenuRowView(bw3)[20u].flags() = (u16)(nm::view::MenuRowView(bw3)[20u].flags() & 0xFFF3u);
                u32 bw1 = static_cast<u32>(nm::bracket_widgets());
                u16 f22 = nm::view::MenuRowView(bw1)[22u].flags();
                nm::menu_sound() = 0x403;
                nm::view::MenuRowView(bw1)[22u].flags() = (u16)(f22 | 0xCu);
                nm::bracket_cursor() = 0x14;
                return 0xA;
            }
        }
        return 0x200;
    }
    case 0x44B: {
        if (nm::keyboard_grid_column() < 0) {
            s32 bc_m1 = (s32)nm::bracket_cursor() - 1;
            nm::keyboard_grid_column() = bc_m1;
            native::hfs_mark_bracket_row(0, bc_m1);
            for (s32 j = 0; j < 3; ++j) {
                u32 row_base = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a) + (u32)(j * 0x88);
                u16 flags = nm::view::MenuRowView(row_base)[20u].flags();
                if ((flags & 0xBu) == 0u) {
                    nm::view::MenuRowView(row_base)[20u].flags() = (u16)(flags | 4u);
                }
            }
            native::htm_tournament_page_run(0x400);
        } else {
            s32 bc_m1 = (s32)nm::bracket_cursor() - 1;
            nm::measure_whole_cursor() = bc_m1;
            native::hfs_mark_bracket_row(1, bc_m1);
            s16 shc = nm::screen_history_count();
            if (shc > 0) {
                s16 shc_m1 = (s16)(shc - 1);
                nm::screen_history_count() = shc_m1;
                if (shc_m1 > 0) {
                    nm::screen_history_count() = (s16)(shc - 2);
                }
            }
        }
        return 0xA;
    }
    case 0x619: {
        nm::entrant_count() = (nm::tournament_phase() == 1) ? 0xC : 0x10;
        s16 shc = nm::screen_history_count();
        nm::bracket_entrant_b() = 0;
        nm::bracket_entrant_a() = 0;
        if (shc > 0) {
            nm::screen_history_count() = (s16)(shc - 1);
        }
        nm::menu_sound() = 0x413;
        return 7;
    }
    // Play the current match: load the rules and set up the match slots and flags.
    case 0x44C:
    case 0x623:
    case 0x624: {
        if (context == 0xE) {
            s32 cur_choice = (s32)nm::view::MenuRowView(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).choice();
            s32 eb3 = static_cast<s32>(native::mn_bracket_entry_byte_3(nm::bracket_match()));
            if (cur_choice != eb3) {
                s32 eb3_2 = static_cast<s32>(native::mn_bracket_entry_byte_3(nm::bracket_match()));
                nm::view::MenuRowView(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).choice() = (s8)eb3_2;
                s16 shc = nm::screen_history_count();
                if (shc > 0) {
                    nm::screen_history_count() = (s16)(shc - 1);
                }
                return -1;
            }
        }
        if (*P<s8>(nm::addr::bracket_match_result + (u32)(nm::bracket_match() * 8)) != 0) {
            s16 shc = nm::screen_history_count();
            if (shc > 0) {
                nm::screen_history_count() = (s16)(shc - 1);
            }
            nm::menu_sound() = 0x403;
            return -1;
        }
        if (context == 0xF) {
            native::gce_set_match_flags_from_kind();
            return native::gta_start_one_on_one_select();
        }
        native::glc_load_rules_for_context(0);
        native::gce_set_up_match_slots(1);
        nm::match_flags() = (s32)((u32)nm::match_flags() & 0xF7FFFFFFu);
        native::gce_set_match_flags_from_kind();
        nm::menu_sound() = 0x402;
        return 0x19;
    }
    // Simulate the current match and reveal the result.
    case 0x625: {
        s32 ret = -1;
        bool skip_sim = false;
        if (nm::tournament_phase() == 0) {
            s32 cur_b = (s32)nm::view::MenuRowView(static_cast<u32>(nm::bracket_widgets())).choice();
            s32 eb3 = static_cast<s32>(native::mn_bracket_entry_byte_3(nm::bracket_match()));
            if (cur_b != eb3) {
                s32 eb3_2 = static_cast<s32>(native::mn_bracket_entry_byte_3(nm::bracket_match()));
                nm::view::MenuRowView(static_cast<u32>(nm::bracket_widgets())).choice() = (s8)eb3_2;
                skip_sim = true;
            }
        }
        if (skip_sim) {
            if (*P<s8>(nm::addr::bracket_match_result + (u32)(nm::bracket_match() * 8)) != 0) {
                nm::menu_sound() = 0x403;
            }
        } else if (*P<s8>(nm::addr::bracket_match_result + (u32)(nm::bracket_match() * 8)) == 0) {
            native::glc_load_rules_for_context(0);
            native::gce_set_up_match_slots(0);
            native::hooks_match_finalize(1);
            s32 sim = native::rom_simulate_match_result();
            ret = 0x19;
            if (sim == 0) {
                s32 rating = native::ssd_story_match_rating();
                ret = (s32)nm::menu_screen();
                nm::match_result() = rating;
            } else {
                nm::match_flags() = (s32)((u32)nm::match_flags() | 0x08000000u);
            }
            nm::menu_sound() = 0x402;
            if (*P<s8>(nm::addr::bracket_match_result + (u32)(nm::bracket_match() * 8)) != 0) {
                nm::menu_sound() = 0x403;
            }
        } else {
            nm::menu_sound() = 0x403;
        }
        s16 shc = nm::screen_history_count();
        if (shc > 0) {
            nm::screen_history_count() = (s16)(shc - 1);
        }
        return ret;
    }
    // Save progress and continue.
    case 0x642: {
        s32 title_line = nm::title_on_the_line();
        nm::tournament_venue() = (s32)nm::select_arena();
        nm::saved_progress_kind() = title_line;
        native::ctrl_set_bracket_pick_controllers(0, 0);
        s32 res2 = native::caa_next_tournament_match();
        nm::screen_history_count() = 0;
        native::awa_write_story_and_save();
        native::wr_store_remembered_match_settings();
        nm::menu_sound() = 0x401;
        return res2;
    }
    case 0x648:
    case 0x649: {
        s32 val;
        if (action == 0x648) {
            val = ((nm::match_type() & 2) != 0) ? 4 : 1;
        } else {
            val = nm::match_type() & 2;
        }
        for (s32 k = 0; k < 0x10; ++k) {
            nm::view::MenuRowView(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows())[k + 1].choice() = (u8)val;
        }
        s16 shc = nm::screen_history_count();
        if (shc > 0) {
            nm::screen_history_count() = (s16)(shc - 1);
        }
        nm::menu_sound() = 0x404;
        return 0xA;
    }
    default:
        return -1;
    }
}

// func_800E8BBC (run_save_problem_screen)
// Shows the message page for the current save problem (no pak, damaged data, pak full, ...)
// and handles its input, including the Yes/No prompts. Returns the prompt or page-wait result.
s32 gce_run_save_problem_screen(void) {
    nm::save_problem_bit9_kept() = ((nm::save_request() & 0x200) != 0) ? 1 : 0;

    s32 sr = nm::save_request();
    // Choose the message and behaviour from the save request code.
    switch (sr) {
    case 0x140:
    case 0x240:
        native::gta_show_message_page(3);
        [[fallthrough]];
    case 0x101:
    case 0x201: {
        native::gta_show_message_page(4);
        if (nm::front_end_sequence() == 0x47) {
            s32 res = native::awa_load_settings_after_message();
            return res;
        }
        return 0;
    }
    case 0x105:
    case 0x205: {
        native::gta_show_message_page(5);
        s32 seq = nm::front_end_sequence();
        if (seq == 0x47) {
            return native::brc_ask_to_save_to_pak();
        } else if (seq == 0x48) {
            if (nm::save_problem_bit9_kept() != 0) {
                return native::mn_wait_message_page_2();
            }
            return native::awa_load_settings_after_message();
        }
        return 0;
    }
    case 0x107:
    case 0x108:
    case 0x207:
    case 0x208: {
        s32 page = (nm::save_request_low_byte() == 7u) ? 6 : 7;
        s32 res = native::hooks_page_wait(page);
        return res;
    }
    case 0x103:
    case 0x104:
    case 0x10A:
    case 0x10B:
    case 0x203:
    case 0x204:
    case 0x20A:
    case 0x20B: {
        s32 seq = nm::front_end_sequence();
        if (seq == 0x48) {
            return native::hooks_page_wait(9);
        } else if (seq == 0x47) {
            s32 page = (nm::save_request_low_byte() == 0xBu) ? 0xC : 8;
            native::gta_show_message_page(page);
            s32 choice = native::hfs_run_yes_no_choice(0xF5F3, 6);
            if (choice == -1) {
                nm::save_state() = 0;
                return 1;
            } else if (choice == 1) {
                s32 rep = native::save_repair_pak_id();
                if (rep == 0) {
                    nm::front_end_sequence() = 0x48;
                } else {
                    s32 locked = native::core_find_game_note_locked(nm::pak_notes_pak());
                    s32 new_sr = locked | (nm::save_request() & 0xF00);
                    s32 low = new_sr & 0xFF;
                    nm::save_request() = new_sr;
                    s32 next_seq = ((low >= 3 && low < 5) || (low >= 0xA && low < 0xC)) ? 0x49 : 0x47;
                    nm::front_end_sequence() = next_seq;
                    nm::yes_no_choice() = 1;
                }
            }
            return 0;
        } else if (seq == 0x49) {
            return native::hooks_page_wait(0xA);
        }
        return 0;
    }
    case 0x401:
    case 0x402: {
        s32 page = (sr == 0x401) ? 0x18 : 0x19;
        s32 res = native::hooks_page_wait(page);
        return res;
    }
    // Problems that ask a Yes/No question.
    case 0x403:
    case 0x404:
    case 0x406:
    case 0x407:
    case 0x408:
    case 0x409:
    case 0x40A: {
        s32 page3;
        if (sr == 0x403) {
            page3 = 0x17;
        } else if (sr == 0x404) {
            page3 = 0x15;
        } else if (sr == 0x406) {
            page3 = 0x16;
        } else {
            page3 = 0x13;
        }
        native::gta_show_message_page(page3);
        s32 choice = native::hfs_run_yes_no_choice(0xF5C2, 7);
        nm::save_state() = choice;
        return choice;
    }
    default:
        return 1;
    }
}

// func_8010B1C4 (ai_plan_117_after_whip)
// Computer-player plan 117 (follow-up after an Irish whip): waits for the whipped opponent's
// situation, times a run, strike or grapple for his rebound, and falls back to a default plan when
// the opportunity passes.
void gce_ai_plan_117_after_whip(void) {
    u32 ai_rec4 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_rec4).plan_step();
    s32 step_off = plan_step * 4;
    if ((u32)plan_step >= 6u) {
        return;
    }

    switch (plan_step) {
    // Step 0: note where the opponent was sent.
    case 0: {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        if ((nm::view::AiRecordView(rec).place_bits() & 1u) != 0) {
            s32 own_sit = nm::view::AiRecordView(rec).own_situation();
            if (own_sit == 0xD) {
                u16 bb = nm::view::AiRecordView(rec).built_buttons();
                nm::view::AiRecordView(rec).buttons_pressed() = bb;
                nm::view::AiRecordView(rec).buttons_held() = bb;
            } else {
                if (own_sit == 0x1C) {
                    s32 next_ps = nm::view::AiRecordView(rec).plan_step() + 1;
                    nm::view::AiRecordView(rec).plan_step() = next_ps;
                } else {
                    native::ai_set_plan(0);
                }
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Step 1: choose the follow-up from the target's situation.
    case 1: {
        u32 rec7 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 tsit = nm::view::AiRecordView(rec7).target_situation();
        bool run_calc = false;
        if (tsit == 0x17) {
            run_calc = true;
        } else if (tsit < 0x18) {
            if (tsit == 0x14) {
                run_calc = true;
            } else {
                native::ai_set_plan(0);
            }
        } else {
            if (tsit != 0x1D && tsit != 0x1F) {
                native::ai_set_plan(0);
            }
        }
        if (run_calc) {
            u32 rec10 = nm::ref<u32>(nm::addr::ai_record_now);
            s16 tc = nm::view::AiRecordView(rec10).target_corner();
            nm::view::AiRecordView(rec10).plan_step_count() = (s32)tc;
            f32 f0 = nm::view::AiRecordView(rec10).corner_distance_at((s32)tc);
            f64 scale = nm::f64_0p29454545454545455();
            s32 wr = nm::ref<s32>(nm::addr::ai_wrestler_now);
            s32 s0_val = LIFT_TRUNC_W_D((f64)f0 * scale);
            f32 step_len = native::caa_walk_step_length(P<void>((u32)wr), 8);
            u32 rec5 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 psc = nm::view::AiRecordView(rec5).plan_step_count();
            f32 rope_dist = native::math_distance_to_rope_side(psc, (s32)nm::addr::ai_own_x);
            f32 ratio = (2.0f * rope_dist) / step_len;
            u32 rec11 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 next_ps = nm::view::AiRecordView(rec11).plan_step() + 1;
            nm::view::AiRecordView(rec11).plan_step() = next_ps;
            s32 sub_val = LIFT_TRUNC_W_S(ratio + 18.0f);
            nm::view::AiRecordView(rec11).step_counter() = s0_val - sub_val;
        }
        break;
    }
    // Step 2: wait out the timing counter.
    case 2: {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        s32 sc_m1 = nm::view::AiRecordView(rec).step_counter() - 1;
        nm::view::AiRecordView(rec).step_counter() = sc_m1;
        if (sc_m1 <= 0) {
            s32 psc = nm::view::AiRecordView(rec).plan_step_count();
            s32 next_ps = nm::view::AiRecordView(rec).plan_step() + 1;
            u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)(psc * 2));
            nm::view::AiRecordView(rec).plan_step() = next_ps;
            s32 new_held = (s32)stick | 4;
            nm::view::AiRecordView(rec).buttons_held() = (u16)new_held;
        }
        break;
    }
    // Steps 3-5: carry out the follow-up while the situations still match.
    case 3: {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 2) {
            if (own_sit == 4) {
                s32 next_ps = nm::view::AiRecordView(rec).plan_step() + 1;
                nm::view::AiRecordView(rec).plan_step() = next_ps;
            } else {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    case 4: {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit == 2) {
            s32 next_ps = nm::view::AiRecordView(rec).plan_step() + 1;
            nm::view::AiRecordView(rec).plan_step() = next_ps;
        } else if (own_sit != 4) {
            native::ai_set_plan(0);
        }
        break;
    }
    case 5: {
        u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec2).own_situation();
        s32 below_5 = (own_sit < 5) ? 1 : 0;
        if (own_sit == 4) {
            native::ai_set_plan(0x77);
            break;
        }
        if (below_5 == 0) {
            if (own_sit != 5 && own_sit != 0xB) {
                native::ai_set_plan(0);
            }
            break;
        }
        if (own_sit != 2) {
            native::ai_set_plan(0);
            break;
        }

        u32 wr_now = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 phase = nm::view::WrestlerView(wr_now).phase();
        if (phase != own_sit) {
            break;
        }

        bool do_fallback = false;
        if ((f64)nm::view::AiRecordView(rec2).estimate_of_68() < nm::f64_185_2()) {
            s32 roll = native::core_chance_in_1000(nm::view::AiRecordView(rec2).skill_chance());
            if (roll != 0) {
                u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 tsit2 = nm::view::AiRecordView(rec3).target_situation();
                if (tsit2 == 8) {
                    nm::view::AiRecordView(rec3).buttons_held() = 0x20u;
                } else {
                    if (tsit2 == 0xB) {
                        nm::view::AiRecordView(rec3).buttons_held() = 0x20u;
                    } else {
                        do_fallback = true;
                    }
                }
            } else {
                do_fallback = true;
            }
        } else {
            do_fallback = true;
        }

        if (do_fallback) {
            u32 target = nm::ref<u32>(nm::addr::ai_target_now);
            if ((nm::view::WrestlerView(target).flags_80() & 3u) != 0) {
                u32 rec6 = nm::ref<u32>(nm::addr::ai_record_now);
                if (native::core_chance_in_1000(nm::view::AiRecordView(rec6).skill_chance()) != 0) {
                    s32 rnd = native::math_random_0_to_999();
                    if (rnd < 0xC8) {
                        u32 rec12 = nm::ref<u32>(nm::addr::ai_record_now);
                        nm::view::AiRecordView(rec12).buttons_held() = 0x10u;
                    } else if (rnd < 0x258) {
                        u32 rec8 = nm::ref<u32>(nm::addr::ai_record_now);
                        nm::view::AiRecordView(rec8).buttons_held() = 0x20u;
                    } else {
                        native::ai_set_plan(0x77);
                    }
                } else {
                    native::ai_set_plan(0x77);
                }
            } else {
                u32 rec9 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(rec9).buttons_held() = 0x8000u;
            }
        }
        break;
    }
    }
}

// func_80135C1C (wrestler_state_167_partner_save_167)
// Wrestler state 167 (partner coming in to make a save). Turns toward the action, runs in,
// plays the save animation and returns, bailing out if the man he was saving is no longer in
// trouble; a rope break is signalled to the crowd at the right moment.
void gce_wrestler_state_167_partner_save_167(P<void> step) {
    u32 target_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 target_state = nm::view::WrestlerView(target_record).state();
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 wrestler_2;
    u32 wrestler_3 = target_record;
    // Early exits when the saved man's state has changed.
    if (target_state == 0x48) {
        wrestler_2 = target_record;
        s32 target_slot = nm::view::WrestlerView(wrestler_2).target_slot();
        wrestler_3 = nm::view::WrestlerView(nm::addr::wrestler_records)[target_slot].addr();
    } else {
        s32 target_slot_2 = nm::view::WrestlerView(wrestler_3).target_slot();
        wrestler_2 = nm::view::WrestlerView(nm::addr::wrestler_records)[target_slot_2].addr();
    }

    u8 state_bits = nm::view::WrestlerView(his_record).state_bits_f6();
    u16 state_counter = nm::view::WrestlerView(his_record).state_counter();
    nm::view::WrestlerView(his_record).state_bits_f6() = (u8)(state_bits & 0xFDu);
    if ((state_counter & 4u) != 0) {
        nm::view::WrestlerView(his_record).phase() = 8u;
    }

    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    // Phases 0-8: turn, run in, perform the save and go back.
    if (phase < 9u) {
        switch (phase) {
        case 0: {
            u32 move_rec = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler_2).move_record()).a);
            if ((nm::view::MoveRecordView(move_rec).flags() & 0x800000) != 0) {
                nm::view::WrestlerView(his_record).state_file() = 0x3294;
            } else {
                u8 sb2 = nm::view::WrestlerView(his_record).state_bits_f6();
                nm::view::WrestlerView(his_record).state_file() = 0x328D;
                nm::view::WrestlerView(his_record).state_bits_f6() = (u8)(sb2 | 4u);
            }
            nm::view::WrestlerView(his_record).flight_frames() = 0;
            s32 bf9 = (s32)(nm::view::WrestlerView(wrestler_2).break_flags() & 0x200u);
            if (bf9 != 0) {
                native::eng_set_phase((s32)his_record, 6);
            } else if ((nm::view::WrestlerView(his_record).state_bits_f6() & 4u) != 0) {
                bool advance = (nm::view::WrestlerView(his_record).ended_pose() == 2);
                if (!advance) {
                    native::ama_start_animation((s32)his_record, 0x2F88, 3);
                    s32 ta = nm::view::WrestlerView(his_record).travel_angle();
                    native::pmc_turn_toward((s32)his_record, ta, 0xE3, 0);
                    s16 afl = nm::view::WrestlerView(his_record).anim_frames_left();
                    advance = (afl <= 0);
                }
                if (advance) {
                    native::eng_set_phase((s32)his_record, 1);
                }
            } else {
                native::eng_set_phase((s32)his_record, 1);
            }
            break;
        }
        case 1: {
            s32 ta = nm::view::WrestlerView(his_record).travel_angle();
            u8 sb3 = nm::view::WrestlerView(his_record).state_bits_f6();
            f32 td = nm::view::WrestlerView(his_record).target_distance();
            s32 new_sb = (s32)(sb3 | 8u);
            nm::view::WrestlerView(his_record).state_bits_f6() = (u8)new_sb;
            nm::view::WrestlerView(his_record).body_part_health_5() = td;
            native::pmc_turn_toward((s32)his_record, ta, 0xE3, 0);
            s32 bf9 = (s32)(nm::view::WrestlerView(wrestler_2).break_flags() & 0x200u);
            if (bf9 != 0) {
                native::eng_set_phase((s32)his_record, 6);
            } else {
                s32 file = nm::view::WrestlerView(his_record).state_file();
                native::ama_start_animation((s32)his_record, file, 3);
                s16 afl = nm::view::WrestlerView(his_record).anim_frames_left();
                if (afl <= 0) {
                    native::eng_set_phase((s32)his_record, 2);
                }
            }
            break;
        }
        case 2: {
            s32 sf = nm::view::WrestlerView(his_record).state_file();
            s32 new_sb = (s32)(nm::view::WrestlerView(his_record).state_bits_f6() | 2u);
            nm::view::WrestlerView(his_record).state_bits_f6() = (u8)new_sb;
            native::ama_start_animation((s32)his_record, sf + 1, 3);
            s32 ta = nm::view::WrestlerView(his_record).travel_angle();
            native::pmc_turn_toward((s32)his_record, ta, 0xE3, 0);
            u16 cp = nm::view::StepContextView(step).controls_pressed();
            if ((cp & 2u) != 0) {
                s32 bf9 = (s32)(nm::view::WrestlerView(wrestler_2).break_flags() & 0x200u);
                s32 next_ph;
                if (bf9 != 0) {
                    next_ph = 6;
                } else {
                    s32 ff_lt2 = (nm::view::WrestlerView(his_record).flight_frames() < 2) ? 1 : 0;
                    next_ph = (ff_lt2 != 0) ? 3 : 4;
                }
                native::eng_set_phase((s32)his_record, next_ph);
            } else {
                s32 cp_masked = (s32)(cp & 0xEF3Fu);
                bool to_ph5 = (cp_masked != 0);
                if (!to_ph5) {
                    s32 taunt = nm::view::StepContextView(step).taunt_input();
                    to_ph5 = (taunt != 0);
                }
                if (!to_ph5) {
                    u32 bf = (u32)nm::view::WrestlerView(wrestler_2).break_flags();
                    s32 bf5 = (s32)(bf & 0x20u);
                    to_ph5 = (bf5 != 0);
                }
                if (to_ph5) {
                    native::eng_set_phase((s32)his_record, 5);
                }
            }
            break;
        }
        case 3: {
            s32 sf = nm::view::WrestlerView(his_record).state_file();
            native::ama_start_animation((s32)his_record, sf + 5, 3);
            s32 bf5 = (s32)(nm::view::WrestlerView(wrestler_2).break_flags() & 0x20u);
            if (bf5 != 0) {
                native::eng_set_phase((s32)his_record, 5);
                return;
            }
            s16 afl = nm::view::WrestlerView(his_record).anim_frames_left();
            if (afl <= 0) {
                s32 new_ff = (s32)((u32)static_cast<u16>(nm::view::WrestlerView(his_record).flight_frames()) + 1u);
                nm::view::WrestlerView(his_record).flight_frames() = (s16)new_ff;
                native::eng_set_phase((s32)his_record, 2);
            }
            break;
        }
        case 4: {
            s32 sf = nm::view::WrestlerView(his_record).state_file();
            native::ama_start_animation((s32)his_record, sf + 6, 3);
            s16 af = nm::view::WrestlerView(his_record).anim_frame();
            if (af == 1) {
                nm::view::WrestlerView(wrestler_2).break_flags() = 0x408u;
            }
            native::maf_on_animation_ending((s32)step.a, 0);
            break;
        }
        case 5: {
            s32 sf = nm::view::WrestlerView(his_record).state_file();
            native::ama_start_animation((s32)his_record, sf + 3, 3);
            native::maf_on_animation_ending((s32)step.a, 0);
            break;
        }
        case 6: {
            s32 file2;
            if ((nm::view::WrestlerView(his_record).state_bits_f6() & 8u) != 0) {
                s32 sf = nm::view::WrestlerView(his_record).state_file();
                file2 = sf + 2;
            } else {
                file2 = (nm::view::WrestlerView(his_record).ended_pose() == 2) ? 0x328F : 0x3296;
            }
            native::ama_start_animation((s32)his_record, file2, 3);
            u16 bf5 = nm::view::WrestlerView(wrestler_2).break_flags();
            nm::view::WrestlerView(wrestler_2).break_flags() = (u16)((bf5 | 4u) & 0xFDFFu);
            s32 cf_mask = (s32)((nm::view::WrestlerView(wrestler_2).control_flags() & nm::view::WrestlerView(wrestler_3).control_flags()) & 0x10u);
            if (cf_mask != 0) {
                native::crowd_rope_break();
            }
            s32 new_ph = (s32)(static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u);
            nm::view::WrestlerView(his_record).phase() = (u32)new_ph;
            break;
        }
        case 7: {
            s32 ta = nm::view::WrestlerView(his_record).travel_angle();
            native::pmc_turn_toward((s32)his_record, ta, 0xE3, 0);
            native::maf_on_animation_ending((s32)step.a, 0);
            break;
        }
        case 8: {
            s32 sf = nm::view::WrestlerView(his_record).state_file();
            native::ama_start_animation((s32)his_record, sf + 4, 3);
            native::maf_on_animation_ending((s32)step.a, 0x200);
            break;
        }
        }
    }

    s32 sb_bit1 = (s32)(nm::view::WrestlerView(his_record).state_bits_f6() & 2u);
    // Keep moving along his run vector and stay out of walls.
    if (sb_bit1 != 0) {
        f32 td2 = nm::view::WrestlerView(his_record).target_distance();
        if (nm::view::WrestlerView(his_record).body_part_health_5() < td2) {
            s32 angle = nm::view::WrestlerView(his_record).travel_angle();
            const nm::Vec3f step_vec = native::math_vector_from_angle_native(angle, 0.25f);
            native::qcs_move_wrestler_by_vec((s32)his_record, step_vec);
        }
    }
    native::eng_push_out_of_walls((s32)his_record, 0x40800000, 0, 0xFFFFE);
}

// Host-buffer mirror of glc_move_list_entry (big-endian guest layout, 0x4C+ bytes).
static void gce_move_list_entry_host(u8 out[0x50], s32 n, P<s16> files) {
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
        const u8 b9 = nm::view::PackedMoveBytesView(p).b9();
        const u8 b10 = nm::view::PackedMoveBytesView(p).b10();
        const s16 word_a = static_cast<s16>((static_cast<u32>(b9) << 8) | static_cast<u32>(b10));
        if (word_a == -1) {
            out[0xA] = 0u;
            out[0xB] = 0u;
        } else {
            out[0xA] = b9;
            out[0xB] = b10;
        }

        u32 name_ptr = p + 0xBu;
        s32 len = native::str_length((s32)name_ptr);
        for (s32 k = 0; k <= len && (0xC + k) < 0x50; ++k) {
            out[0xC + k] = *P<u8>(name_ptr + (u32)k);
        }
        return;
    }
}

// func_801268F0 (move_slots_page_run)
// Per-frame handler for the editor's move slot list: scrolls the list, shows the move under the
// cursor in the info panel and preview scene, toggles the favourite mark, and on A stores the
// chosen slot and opens the next page (B goes back).
void gce_move_slots_page_run(s32 editor) {
    u8 move_info_buf[0x50]{};
    u8 fav_count_text[0x38]{};
    u32 ed = (u32)editor;

    // Update the preview scene and handle list scrolling.
    native::gld_update_preview_scene(editor);

    u16 repeating = nm::view::EditorStateView(ed).repeating();
    s32 rep11 = (s32)(repeating & 0x800u);
    s32 rep10 = (s32)(repeating & 0x400u);
    if (rep11 != 0) {
        native::misc_wait_for_graphics_thread();
        native::sls_scroll_list_input(0);
    } else if (rep10 != 0) {
        s32 rep3 = (s32)(repeating & 8u);
        native::misc_wait_for_graphics_thread();
        native::sls_scroll_list_input(1);
    } else {
        s32 rep3 = (s32)(repeating & 8u);
        if (rep3 != 0) {
            native::sls_scroll_list_input(2);
        } else {
            s32 rep2 = (s32)(repeating & 4u);
            if (rep2 != 0) {
                native::sls_scroll_list_input(3);
            }
        }
    }

    // Cursor moved to another move: refresh the info panel and stage its preview.
    s32 cur_slot = native::sls_scroll_list_input(6);
    s32 cat = nm::move_category();
    s32 sub = nm::move_subcategory();
    s32 is_fav = 0;
    s32 first_slot = native::qcs_subcategory_first_slot(cat, sub, cur_slot);

    for (s32 i = 0; i < 0x14; ++i) {
        if ((s32)*P<s8>(ed + (u32)i + 0x40Eu) == first_slot) {
            is_fav = 1;
            break;
        }
        if (i + 1 < 0x14) {
        }
    }

    s32 prev_first = nm::move_slots_first_slot();
    if (first_slot != prev_first) {
        nm::move_slots_first_slot() = first_slot;
        s32 slot = native::sls_scroll_list_input(6);
        s32 cat2 = nm::move_category();
        s32 sub4 = nm::move_subcategory();
        native::ama_move_slot_files((s32)nm::addr::move_slot_file_ids, cat2, sub4, slot);

        u32 entry_addr = ed + (u32)(first_slot * 2);
        s16 n = nm::view::EditorStateView(entry_addr).move_slot_base();
        gce_move_list_entry_host(move_info_buf, (s32)n, P<s16>(nm::addr::move_slot_file_ids));

        s32 rep_mask = (s32)(nm::view::EditorStateView(ed).repeating() & 0xC00u);
        if (rep_mask != 0) {
            native::misc_wait_for_graphics_thread();
        }

        s32 fav_byte = is_fav & 0xFF;
        native::htm_show_move_info_host(move_info_buf, 3, static_cast<u32>(fav_byte));

        s32 chosen = native::sls_scroll_list_input(6);
        s32 cat3 = nm::move_category();
        s32 sub2 = nm::move_subcategory();
        nm::move_slots_chosen_slot() = chosen;
        s32 first_slot2 = native::qcs_subcategory_first_slot(cat3, sub2, chosen);
        native::gld_stage_move_preview_host(editor, static_cast<u32>(first_slot2), move_info_buf);
    }

    // Favourite toggle for slots that support it.
    s32 slot2 = native::sls_scroll_list_input(6);
    s32 cat4 = nm::move_category();
    s32 sub3 = nm::move_subcategory();
    s32 move_slot_low = native::sls_find_move_slot(cat4, sub3, slot2) & 0xFF;

    s32 cmd_val;
    if (move_slot_low != 0) {
        s32 pressed_c = (s32)(nm::view::EditorStateView(ed).pressed() & 2u);
        if (pressed_c != 0) {
            if (native::sls_scroll_list_input(9) == 0) {
                if ((is_fav & 0xFF) != 0) {
                    for (s32 j = 0; j < 0x14; ++j) {
                        u32 slot_addr = ed + (u32)j;
                        if ((s32)nm::view::EditorStateView(slot_addr).move_slot_flags() == first_slot) {
                            nm::view::EditorStateView(slot_addr).move_slot_flags() = -1;
                            native::menu_play_sound_panned(0x402, 0x80);
                            break;
                        }
                    }
                } else {
                    s32 j = 0;
                    for (; j < 0x14; ++j) {
                        u32 slot_addr = ed + (u32)j;
                        s32 v = (s32)nm::view::EditorStateView(slot_addr).move_slot_flags();
                        if (v == -1) {
                            nm::view::EditorStateView(slot_addr).move_slot_flags() = (s8)first_slot;
                            native::menu_play_sound_panned(0x402, 0x80);
                            break;
                        }
                    }
                    if (j == 0x14) {
                        is_fav ^= 1;
                    }
                }

                s32 remaining = 0x14;
                for (s32 k = 0; k < 0x14; ++k) {
                    s32 inv = ~(s32)*P<s8>(ed + (u32)k + 0x40Eu);
                    remaining -= (s32)((u32)inv >> 31);
                    if (k + 1 < 0x14) {
                    }
                }
                native::eng_format_string_host(fav_count_text, sizeof(fav_count_text), (s32)nm::addr::fmt_remaining_count, remaining, 0);
                native::gwm_make_text_widget_host(1, 0xC, 0x120, 0xDA, 8, 0x10, fav_count_text, 5, -1, -1);
                s32 toggled = (is_fav ^ 1) & 0xFF;
                native::htm_show_move_info(0, 3, toggled);
                native::sls_scroll_list_input(7);
            }
        }
        cmd_val = 0x8005;
    } else {
        cmd_val = 0x80;
    }

    native::gwm_menu_widget_command(0, 0x31, 0, cmd_val, 0, 0);
    native::gwm_menu_widget_command(1, 0xB, 0, cmd_val, 0, 0);
    native::gwm_menu_widget_command(1, 0xC, 0, cmd_val, 0, 0);

    s32 pressed_a = (s32)(nm::view::EditorStateView(ed).pressed() & 0x8000u);
    bool accept = false;
    // A: accept the slot and open the next page; B: back.
    if (pressed_a != 0) {
        u32 view_only = (u32)nm::editor_view_only();
        accept = (view_only == 0u);
    }

    if (accept) {
        native::menu_play_sound_panned(0x402, 0x80);
        nm::move_slots_first_slot() = -1;
        nm::move_slots_chosen_slot() = native::sls_scroll_list_input(6);
        s32 next_page = editor + 0x1C4;
        nm::view::EditorStateView(ed).page() = next_page;        if (next_page != 0) {
            s32 page_num = nm::view::EditorStateView(ed).page_number();
            nm::view::EditorStateView(ed).move_slots_flag() = page_num;
        }
        nm::ref<s8>(nm::addr::move_pages_went_back) = 0;
        nm::move_slots_list_cursor() = nm_arg<s32>(native::sls_scroll_list_input(6));
    } else {
        s32 pressed_b = (s32)(nm::view::EditorStateView(ed).pressed() & 0x4000u);
        if (pressed_b != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            nm::move_slots_first_slot() = -1;
            native::awa_fade_move_info(3, 1);
            native::gwm_menu_widget_command(1, 0, 0xF, 5, 0, 3);
            u32 page = static_cast<u32>(nm::view::EditorStateView(ed).page());
            s32 back_page = nm::view::EditorPageView(page).back_page();
            nm::move_slots_list_cursor() = 0;
            nm::ref<s8>(nm::addr::move_pages_went_back) = 1;
            nm::view::EditorStateView(ed).page() = back_page;        }
    }
}

// func_8014012C (set_up_match_objects)
// Resets all match objects and places the ones the match needs: the ladder for ladder matches,
// and the breakable / usable props for the current backstage area. With sync set, each object's
// model is synchronized as it is reset.
void gce_set_up_match_objects(s32 sync) {
    s32 picked[30]{};

    s32 i = 0;
    // Reset every object slot.
    for (;;) {
        native::wr_reset_match_object(i);
        if (sync != 0) {
            native::pmc_sync_match_object_model(i);
        }
        i += 1;
        s32 i_below_7 = i < 7;
        if (i_below_7 != 0) {
            continue;
        }
        break;
    }

    s32 match_flags = nm::match_flags();
    bool run_backstage = true;
    // Ladder matches: place the ladder.
    if ((match_flags & 0x100000) != 0) {
        s32 is_ring_area = nm::match_area() < 0xA;
        if (is_ring_area != 0) {
            run_backstage = false;
            f32 belt_height;
            if ((match_flags & 0x01000000) != 0) {
                belt_height = 500.0f;
                nm::match_object_3() = 0x16;
                nm::match_object_3_kind() = 0x16;
                nm::match_object_3_angle_54() = 0x800;
                nm::match_object_3_angle_50() = 0;
                nm::match_object_3_angle_58() = 0x400;
            } else {
                belt_height = 520.0f;
                nm::match_object_3() = 0xE;
                nm::match_object_3_kind() = 0xE;
                nm::match_object_3_angle_50() = -0x400;
                nm::match_object_3_angle_54() = 0;
                nm::match_object_3_angle_58() = 0;
            }
            nm::match_object_3_y() = belt_height;
            nm::view::MatchObjectView(nm::addr::match_object_3).flags() = 0x28;
            nm::view::MatchObjectView(nm::addr::match_object_3).tip_count() = 0x2710;
            nm::view::MatchObjectView(nm::addr::match_object_3).x() = 0.0f;            nm::view::MatchObjectView(nm::addr::match_object_3).z() = 0.0f;            nm::ladder_match_object() = 0x19;
            nm::ladder_object_kind() = 0x19;
            nm::ladder_object_flags() = 0x8104u;
            nm::ladder_object_angle_50() = -0x400;
            nm::ladder_object_angle_58() = 0x3F4;
            nm::ladder_object_tip_count() = 0x2710;
            nm::view::MatchObjectView(nm::addr::ladder_match_object).x_i() = 0;
            nm::ladder_object_angle_54() = 0;
            nm::ladder_object_angle_5c() = 0x400;
            nm::ladder_object_y() = 126.0f;
            nm::ladder_object_z() = 450.0f;
            native::wr_set_ladder_legs_target(0, 1);
        } else {
        }
    }

    // Backstage areas: place that area's objects.
    if (run_backstage) {
        u32 backstage_area_idx = (u32)(nm::match_area() - 0x14);
        s32 is_backstage_area = backstage_area_idx < 4U;
        if (is_backstage_area != 0) {
            s32 area_table_off = (s32)(backstage_area_idx * 4);
            s32 backstage_prop_count_entry = *P<s8>(nm::addr::backstage_prop_count + backstage_area_idx);
            P<void> prop_kind_table = *P<P<void>>(nm::addr::backstage_prop_kind_lists + (u32)area_table_off);
            s32 picked_entries[16];
            for (s32 pe = 0; pe < 16; ++pe) picked_entries[pe] = -1;
            s32 j = 0;
            if (backstage_prop_count_entry > 0) {
                // Collect enabled backstage candidates from this area's weighted table without risking an
                // infinite loop when some or all selectable weapons are disabled.
                s32 enabled_count = 0;
                {
                    P<void> scan = prop_kind_table;
                    s32 wsum = 0;
                    for (s32 guard = 0; guard < 32 && wsum < 0x3E8; ++guard) {
                        wsum += (s32)*P<s16>(scan);
                        const s32 ck = nm::view::BracketPointRecView(scan).w2();
                        s32 dk = 0, de = -1;
                        if (native::weapons_pick_for_backstage_kind(ck, dk, de)) {
                            ++enabled_count;
                        }
                        scan = scan + 4;
                    }
                }
                const s32 want_props = (enabled_count < backstage_prop_count_entry) ? enabled_count : backstage_prop_count_entry;
                while (j < want_props) {
                    bool found_slot = false;
                    for (s32 tries = 0; tries < 64 && !found_slot; ++tries) {
                        P<void> weight_entry = prop_kind_table;
                        s32 random_4 = native::math_random_0_to_999();
                        s32 weight_sum = 0;
                        for (s32 guard = 0; guard < 32 && weight_sum < 0x3E8; ++guard) {
                            weight_sum += (s32)*P<s16>(weight_entry);
                            if (random_4 < weight_sum) {
                                s32 candidate_kind = nm::view::BracketPointRecView(weight_entry).w2();
                                bool dup = false;
                                for (s32 k = 0; k < j; ++k) {
                                    if (picked[k] == candidate_kind) { dup = true; break; }
                                }
                                s32 out_k = 0, out_e = -1;
                                if (!dup && native::weapons_pick_for_backstage_kind(candidate_kind, out_k, out_e)) {
                                    picked[j] = out_k;
                                    picked_entries[j] = out_e;
                                    found_slot = true;
                                }
                                break;
                            }
                            weight_entry = weight_entry + 4;
                        }
                    }
                    if (!found_slot) {
                        // Deterministic pass to pick any remaining enabled non-duplicate kind.
                        P<void> scan = prop_kind_table;
                        s32 wsum = 0;
                        for (s32 guard = 0; guard < 32 && wsum < 0x3E8 && !found_slot; ++guard) {
                            wsum += (s32)*P<s16>(scan);
                            s32 candidate_kind = nm::view::BracketPointRecView(scan).w2();
                            bool dup = false;
                            for (s32 k = 0; k < j; ++k) {
                                if (picked[k] == candidate_kind) { dup = true; break; }
                            }
                            s32 out_k = 0, out_e = -1;
                            if (!dup && native::weapons_pick_for_backstage_kind(candidate_kind, out_k, out_e)) {
                                picked[j] = out_k;
                                picked_entries[j] = out_e;
                                found_slot = true;
                            }
                            scan = scan + 4;
                        }
                    }
                    if (!found_slot) break;
                    j += 1;
                }
            }
            const s32 active_backstage_props = j;

            s32 prop_count = active_backstage_props;
            u32 backstage_prop_count_entry_2 = (u32)active_backstage_props;
            s32 spot_pick_idx = 0;
            if (prop_count > 0) {
                s32 loop_again_2;
                do {
                    s32 spot_choice_count = *P<s8>(nm::addr::backstage_prop_choice_counts + backstage_area_idx);
                    s32 backstage_prop_count_entry_3 = (s32)(s8)backstage_prop_count_entry_2;
                    if (backstage_prop_count_entry_3 == spot_choice_count) {
                        picked[spot_pick_idx + 4] = spot_pick_idx;
                    } else {
                        s32 random_3 = native::math_random_0_to_999();
                        s32 choice_count_mod = *P<s8>(nm::addr::backstage_prop_choice_counts + backstage_area_idx);
                        s32 spot_choice = gce_safe_rem(random_3, choice_count_mod);
                        s32 scan_idx = 0;
                        if (spot_pick_idx > 0) {
                            for (;;) {
                                if (spot_choice != picked[scan_idx + 4]) {
                                    scan_idx += 1;
                                    s32 scan_more = scan_idx < spot_pick_idx;
                                    if (scan_more != 0) {
                                        continue;
                                    }
                                }
                                break;
                            }
                        }
                        if (scan_idx != spot_pick_idx) {
                            spot_pick_idx -= 1;
                        } else {
                            picked[spot_pick_idx + 4] = spot_choice;
                        }
                    }
                    spot_pick_idx += 1;
                    loop_again_2 = spot_pick_idx < active_backstage_props;
                } while (loop_again_2 != 0);
                prop_count = active_backstage_props;
            }

            s32 prop_idx = 0;
            if (prop_count > 0) {
                s32 spot_list_off = (s32)(backstage_area_idx * 4);
                u32 object_byte_off = 0;
                s32 loop_again_3;
                do {
                    s32 spot_list_addr = *P<s32>(nm::addr::backstage_prop_spot_lists + (u32)spot_list_off);
                    s32 copied_0 = picked[prop_idx];
                    native::weapons_set_slot(prop_idx, picked_entries[prop_idx]);
                    P<void> match_object(nm::addr::match_objects + object_byte_off);
                    nm::view::MatchObjectView(match_object).holder() = copied_0;
                    s32 new_kind = picked[prop_idx];
                    nm::view::MatchObjectView(match_object).flags() = 4;
                    nm::view::MatchObjectView(match_object).tip_count() = 0x2710;
                    nm::view::MatchObjectView(match_object).kind() = new_kind;
                    s32 spot_off_x = picked[prop_idx + 4] * 6;
                    s32 new_x = *P<s16>(P<void>(spot_off_x + spot_list_addr));
                    nm::view::MatchObjectView(match_object).x() = (f32)new_x;
                    s32 spot_off_y = picked[prop_idx + 4] * 6;
                    s32 new_y = *P<s16>(P<void>(spot_off_y + spot_list_addr) + 2);
                    nm::view::MatchObjectView(match_object).y() = (f32)new_y;
                    s32 spot_off_z = picked[prop_idx + 4] * 6;
                    s32 new_z = *P<s16>(P<void>(spot_off_z + spot_list_addr) + 4);
                    nm::view::MatchObjectView(match_object).angle_50() = 0;
                    nm::view::MatchObjectView(match_object).angle_54() = 0;
                    nm::view::MatchObjectView(match_object).angle_58() = 0;
                    nm::view::MatchObjectView(match_object).z() = (f32)new_z;
                    s32 random_2 = native::math_random_0_to_999();
                    s32 yaw_adj = random_2;
                    s32 raw_yaw = yaw_adj;
                    if (raw_yaw < 0) {
                        yaw_adj = raw_yaw + 0xFFF;
                    }
                    s32 kind = nm::view::MatchObjectView(match_object).kind();
                    nm::view::MatchObjectView(match_object).angle_5c() = (raw_yaw - ((yaw_adj >> 0xC) << 0xC)) - 0x800;
                    nm::view::MatchObjectView(match_object).velocity_x() = 0.0f;                    nm::view::MatchObjectView(match_object).velocity_z() = 0.0f;                    nm::view::MatchObjectView(match_object).gravity() = 0.0f;                    nm::view::MatchObjectView(match_object).unknown_84() = 0.0f;                    nm::view::MatchObjectView(match_object).velocity_y() = -5.25f;
                    nm::view::MatchObjectView(match_object).unknown_80() = -1.75f;
                    if (kind == 0x18) {
                        f32 y = nm::view::MatchObjectView(match_object).y();
                        f64 double_80151d60 = nm::f64_20_4();
                        nm::view::MatchObjectView(match_object).angle_58() = 0x400;
                        nm::view::MatchObjectView(match_object).y() = (f32)((f64)y + double_80151d60);
                    }
                    if (nm::view::MatchObjectView(match_object).kind() == 0x12) {
                        f32 y_2 = nm::view::MatchObjectView(match_object).y();
                        f64 double_80151d68 = nm::f64_50_17();
                        nm::view::MatchObjectView(match_object).angle_50() = -0x400;
                        nm::view::MatchObjectView(match_object).y() = (f32)((f64)y_2 + double_80151d68);
                    }
                    prop_idx += 1;
                    loop_again_3 = prop_idx < active_backstage_props;
                    object_byte_off += 0xB4u;
                } while (loop_again_3 != 0);
            }
        }
    }
}

// func_80106438 (ai_plan_63_64_dive_over_ropes)
// Computer-player plans 63/64 (dive over the ropes onto a man outside): lines up with the
// target from inside the ring, runs, and launches the dive, abandoning the plan when either
// man's situation changes.
void gce_ai_plan_63_64_dive_over_ropes(void) {
    s32 ai_record_6 = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_record_6).plan_step());
    s32 plan_step_below_7 = plan_step < 7U;
    s32 plan_step_off = (s32)(plan_step * 4);

    if (plan_step_below_7 == 0) {
        return;
    }

    auto advance_plan_step = [&](s32 rec) {
        s32 new_ps = nm::view::AiRecordView(rec).plan_step() + 1;
        nm::view::AiRecordView(rec).plan_step() = new_ps;
    };

    auto apply_built_buttons = [&]() {
        s32 ai_record_7 = nm::ref<s32>(nm::addr::ai_record_now);
        u8 special_byte_14 = static_cast<u8>(nm::view::AiRecordView(ai_record_7).special_byte_14());
        nm::view::AiRecordView(ai_record_7).buttons_held() = nm::view::AiRecordView(ai_record_7).built_buttons();
        nm::view::AiRecordView(ai_record_7).special_byte_13() = special_byte_14;
    };

    switch (plan_step) {
    // Steps 0-1: line up opposite the target.
    case 0: {
        s32 wrestler_3 = nm::ref<s32>(nm::addr::ai_target_now);
        s32 area_bits = nm::view::WrestlerView(wrestler_3).area_bits();
        if ((area_bits & 4) != 0) {
            s32 ai_record = nm::ref<s32>(nm::addr::ai_record_now);
            if (nm::view::AiRecordView(ai_record).target_situation() != 0x30) {
                s32 q = nm::view::AiRecordView(ai_record).target_vector_quadrant();
                s32 q_below_2 = q < 2;
                bool do_x = false;
                bool do_z = false;
                if (q == 1) {
                    do_z = true;
                } else {
                    if (q_below_2 == 0) {
                        if (q == 2) {
                            do_x = true;
                        } else if (q == 3) {
                            do_z = true;
                        }
                    } else if (q == 0) {
                        do_x = true;
                    }
                }
                if (do_x) {
                    f32 delta_x = nm::ai_own_x() - nm::ai_target_x();
                    f64 double_80150210 = nm::f64_50_9();
                    f64 delta_x_f64 = (f64)delta_x;
                    if (double_80150210 <= delta_x_f64) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x200U;
                    }
                    f64 double_80150218 = nm::f64_minus_50();
                    if (delta_x_f64 <= double_80150218) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x100U;
                    }
                    f32 magnitude = native::misc_abs_float(delta_x);
                    if ((f64)magnitude < double_80150210) {
                        advance_plan_step(nm::ref<s32>(nm::addr::ai_record_now));
                    }
                } else if (do_z) {
                    f32 delta_z = nm::ai_own_z() - nm::ai_target_z();
                    f64 double_80150220 = nm::f64_50_10();
                    f64 delta_z_f64 = (f64)delta_z;
                    if (double_80150220 <= delta_z_f64) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x400U;
                    }
                    f64 double_80150228 = nm::f64_minus_50_2();
                    if (delta_z_f64 <= double_80150228) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x800U;
                    }
                    f32 magnitude_2 = native::misc_abs_float(delta_z);
                    if ((f64)magnitude_2 < double_80150220) {
                        advance_plan_step(nm::ref<s32>(nm::addr::ai_record_now));
                    }
                }
            } else {
                native::ai_set_plan(0);
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    case 1: {
        s32 wrestler = nm::ref<s32>(nm::addr::ai_target_now);
        s32 area_bits_2 = nm::view::WrestlerView(wrestler).area_bits();
        if ((area_bits_2 & 4) != 0) {
            s32 ai_record_2 = nm::ref<s32>(nm::addr::ai_record_now);
            if (nm::view::AiRecordView(ai_record_2).target_situation() != 0x30) {
                s32 q = nm::view::AiRecordView(ai_record_2).target_vector_quadrant();
                s32 q_below_2 = q < 2;
                bool advance_step = false;
                if (q != 1) {
                    if (q_below_2 == 0) {
                        if (q != 2) {
                            if (q == 3) {
                                f32 ai_own_x = nm::ai_own_x();
                                f64 double_80150248 = nm::f64_100_12();
                                if (double_80150248 < (f64)ai_own_x) {
                                    nm::view::AiRecordView(ai_record_2).buttons_held() = 0x200U;
                                } else {
                                    advance_step = true;
                                }
                            }
                        } else {
                            f32 ai_own_z = nm::ai_own_z();
                            f64 double_80150240 = nm::f64_100_11();
                            if (double_80150240 < (f64)ai_own_z) {
                                nm::view::AiRecordView(ai_record_2).buttons_held() = 0x400U;
                            } else {
                                advance_step = true;
                            }
                        }
                    } else if (q == 0) {
                        f32 ai_own_z_2 = nm::ai_own_z();
                        f64 double_80150230 = nm::f64_minus_100();
                        if ((f64)ai_own_z_2 < double_80150230) {
                            nm::view::AiRecordView(ai_record_2).buttons_held() = 0x800U;
                        } else {
                            advance_step = true;
                        }
                    }
                } else {
                    f32 ai_own_x_2 = nm::ai_own_x();
                    f64 double_80150238 = nm::f64_minus_100_2();
                    if ((f64)ai_own_x_2 < double_80150238) {
                        nm::view::AiRecordView(ai_record_2).buttons_held() = 0x100U;
                    } else {
                        advance_step = true;
                    }
                }
                if (advance_step) {
                    advance_plan_step(ai_record_2);
                }
            } else {
                native::ai_set_plan(0);
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Step 2: commit to the plan's variant of the dive.
    case 2: {
        s32 ai_record_3 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 target_vector_quadrant_3 = nm::view::AiRecordView(ai_record_3).target_vector_quadrant();
        s32 side_stick_bits_2_entry = *P<u16>(nm::addr::side_stick_bits_2 + (u32)(target_vector_quadrant_3 * 2));
        s32 plan = nm::view::AiRecordView(ai_record_3).plan();
        nm::view::AiRecordView(ai_record_3).buttons_held() = (u16)(side_stick_bits_2_entry | 4);
        if (plan == 0x3F) {
            nm::view::AiRecordView(ai_record_3).built_buttons() = 0x8000U;
            nm::view::AiRecordView(ai_record_3).special_byte_14() = 0U;
        }
        s32 ai_record_4 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 plan_2 = nm::view::AiRecordView(ai_record_4).plan();
        if (plan_2 == 0x40) {
            nm::view::AiRecordView(ai_record_4).built_buttons() = 0;
            nm::view::AiRecordView(ai_record_4).special_byte_14() = 0x50;
        }
        advance_plan_step(nm::ref<s32>(nm::addr::ai_record_now));
        break;
    }
    // Steps 3-6: run, dive and wait for the landing.
    case 3: {
        s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation = nm::view::AiRecordView(ai_record_11).own_situation();
        if (own_situation != 2) {
            if (own_situation == 4) {
                advance_plan_step(ai_record_11);
            } else {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    case 4: {
        s32 ai_record_5 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 cur_situation = nm::view::AiRecordView(ai_record_5).own_situation();
        s32 sit_below_5 = cur_situation < 5;
        if (cur_situation == 4) {
            apply_built_buttons();
        } else if (sit_below_5 != 0) {
            if (cur_situation == 2) {
                s32 wrestler_2 = nm::ref<s32>(nm::addr::ai_target_now);
                s32 area_bits_3 = nm::view::WrestlerView(wrestler_2).area_bits();
                if ((area_bits_3 & 4) != 0) {
                    if (nm::view::AiRecordView(ai_record_5).target_situation() == 0x30) {
                        nm::view::AiRecordView(ai_record_5).buttons_pressed() = 0xF00;
                    } else {
                        apply_built_buttons();
                    }
                } else {
                    nm::view::AiRecordView(ai_record_5).buttons_pressed() = 0xF00;
                }
            } else {
                native::ai_set_plan(0);
            }
        } else {
            if (cur_situation != 0x1A) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    case 5: {
        s32 ai_record_9 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_2 = nm::view::AiRecordView(ai_record_9).own_situation();
        if (own_situation_2 == 0x1A) {
            nm::view::AiRecordView(ai_record_9).stick_x() = 0;
            s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ai_record_10).special_byte_13() = 0x50;
        } else {
            if (own_situation_2 != 0x2B) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    case 6: {
        s32 ai_record_8 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 cur_situation = nm::view::AiRecordView(ai_record_8).own_situation();
        if (cur_situation != 0x1A) {
            native::ai_set_plan(0);
        }
        break;
    }
    }
}

// func_80113C3C (height_weight_page_enter)
// Builds the editor's height / weight page: glides the page box into place and creates the
// labels, range bar, minimum and maximum readouts, the weight class markers (weight page) or
// scale lines (height page), and the up/down arrows.
void gce_height_weight_page_enter(P<void> editor) {
    u8 out_buf[0x30];
    const u32 path_colors[2] = { 0x7F3FFF3Fu, 0x7F3FFF3Fu };

    s32 page_kind = nm::page_kind();

    s32 header_widget_id;
    // Height page: start from the model's current height.
    if (page_kind == 0) {
        s32 height = nm::view::EditorStateView(editor).profile_height();
        nm::ref<u32>(nm::addr::height_weight_value) = (u32)height;
        header_widget_id = 6;
        s32 height_to_model_scale = native::eng_height_to_model_scale(height);
        P<void> pa(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).wanted_size() = (s16)height_to_model_scale;
    } else {
        s32 weight = nm::view::EditorStateView(editor).profile_weight();
        header_widget_id = 7;
        nm::ref<u32>(nm::addr::height_weight_value) = (u32)weight;
    }

    native::hfs_glide_page_box_to(0, 0x32, 0x140, 0x89);

    native::gwm_menu_widget_command(1, header_widget_id, 0x10, 2, 0, 1);

    native::gwm_widget_glide_to(1, header_widget_id, 5, 45.0f, 120.0f, 0);

    native::gwm_widget_glide_to(1, header_widget_id, 5, 125.0f, 120.0f, 2);

    // Minimum and maximum labels with their bars and readouts.
    native::gwm_make_text_widget(1, 0x1C, 0x2D, 0x93, 0xA, 0xC, (s32)nm::addr::height_weight_label_0, 5, -1, -1);

    native::gla_make_picture_widget(1, 0x1E, 0x7D, 0x94, 0x5A, 0xA, 0x4A12, 0x4A11, 0x1C, -1, 0);

    native::gwm_menu_widget_command(1, 0x1E, 0, 0x80, 0x64, 0);

    s32 page_kind_2 = nm::page_kind();
    if (page_kind_2 == 0) {
        native::awa_format_height_text_host(0u, out_buf, sizeof(out_buf), 0, 0);
    } else {
        native::tfs_format_weight_text_host(0u, out_buf, sizeof(out_buf), 0);
    }

    native::gwm_make_text_widget_host(1, 0x20, 0x7D, 0x93, 0xA, 0xC, out_buf, 5, 0x1C, -1);

    native::gwm_menu_widget_command(1, 0x20, 0xA, -0x64, 0, 0);

    native::gwm_make_text_widget(1, 0x1D, 0x2D, 0x5D, 0xA, 0xC, (s32)nm::addr::height_weight_label_1, 5, -1, 0x1C);

    native::gla_make_picture_widget(1, 0x1F, 0x7D, 0x5E, 0x5A, 0xA, 0x4A12, 0x4A11, 0x1D, -1, 0);

    native::gwm_menu_widget_command(1, 0x1F, 0xA, 0x64, 0, 0);

    s32 page_kind_3 = nm::page_kind();
    if (page_kind_3 == 0) {
        native::awa_format_height_text_host(0x23u, out_buf, sizeof(out_buf), 0, 0);
    } else {
        native::tfs_format_weight_text_host(0x1F3u, out_buf, sizeof(out_buf), 0);
    }

    native::gwm_make_text_widget_host(1, 0x21, 0x7D, 0x5D, 0xA, 0xC, out_buf, 5, 0x1D, -1);

    native::gwm_menu_widget_command(1, 0x21, 0xA, -0x64, 0, 0);

    // Page-specific markers.
    if (nm::page_kind() == 0) {
        const s32 pts_0[4] = { 0xBE, 0x3B, 0x12C, 0x3B };
        gce_make_path_widget_host(1, 0x22, 2, pts_0, path_colors, 1, -1, -1);

        native::gwm_make_text_widget(1, 0x23, 0x118, 0x38, 9, 9, (s32)nm::addr::height_weight_label_2, 5, 0x22, -1);

        const s32 pts_1[4] = { 0xBE, 0x4A, 0x12C, 0x4A };
        gce_make_path_widget_host(1, 0x24, 2, pts_1, path_colors, 1, -1, 0x22);

        native::gwm_make_text_widget(1, 0x25, 0x118, 0x4D, 9, 9, (s32)nm::addr::height_weight_label_3, 5, 0x24, -1);
    } else {
        native::gwm_make_text_widget(1, 0x22, 0x10E, 0x5A, 8, 0xC, (s32)nm::addr::height_weight_label_4, 5, -1, -1);

        native::gwm_make_text_widget(1, 0x23, 0x10E, 0x69, 8, 0xC, (s32)nm::addr::height_weight_label_5, 5, -1, 0x22);

        native::gwm_make_text_widget(1, 0x24, 0x10E, 0x78, 8, 0xC, (s32)nm::addr::height_weight_label_6, 5, -1, 0x22);

        native::gwm_menu_widget_command(1, 0x22, 0x14, 1, 0, 3);

        u32 height_weight_value_u32 = nm::ref<u32>(nm::addr::height_weight_value);
        s32 below_56 = height_weight_value_u32 < 0x38U;
        s32 weight_class_idx = 2;
        if (below_56 == 0) {
            s32 in_light_heavy_range = (u32)(s32)(height_weight_value_u32 - 0x38) < 0x4BU;
            if (in_light_heavy_range == 0) {
                s32 weight_over_131 = (s32)(height_weight_value_u32 - 0x83);
                if (((height_weight_value_u32 == 0x1F4) | (s32)(height_weight_value_u32 == 0x1F7)) == 0) {
                    s32 in_heavy_range = (u32)weight_over_131 < 0xA9U;
                    weight_class_idx = 1;
                    if (in_heavy_range == 0) {
                        weight_class_idx = 0;
                        if (height_weight_value_u32 == 0x1F5) {
                            weight_class_idx = 1;
                        }
                    }
                }
            }
        }
        native::gwm_menu_widget_command(1, weight_class_idx + 0x22, 0x14, 0, 0, 0);
    }

    native::gwm_menu_widget_command(1, 0x22, 0, 0x8005, 0, 3);

    native::gwm_menu_widget_command(1, 0x1C, 0x10, 0xA, 0, 3);

    // Up / down arrows, greyed at the ends of the range.
    native::gla_make_picture_widget(1, 0x28, 0x7D, 0x6A, 0x20, 8, 0x49B3, 0x49B2, 0x19, -1, 0x1000);

    native::gla_make_picture_widget(1, 0x29, 0x7E, 0x86, 0x20, 8, 0x49B3, 0x49B2, 0x19, -1, 0x1000);

    native::gwm_menu_widget_command(1, 0x28, 5, 0xB4, 0, 0);

    native::gwm_menu_widget_command(1, 0x29, 5, 0, 0, 0);

    native::gwm_menu_widget_command(1, 0x28, 0x28, 0, 0, 0);

    native::gwm_menu_widget_command(1, 0x29, 0x28, 0, 0, 0);

    s32 command_3;
    s32 up_arrow_param;
    if (nm::page_kind() == 0) {
        u32 val = nm::ref<u32>(nm::addr::height_weight_value);
        s32 command = (val == 0) ? 7 : 0x10;
        s32 height_down_param = (val == 0) ? 0xFF : 0xA;
        native::gwm_menu_widget_command(1, 0x29, command, height_down_param, 0, 0);

        if (nm::ref<u32>(nm::addr::height_weight_value) == 0x27U) {
            command_3 = 7;
            up_arrow_param = 0xFF;
        } else {
            command_3 = 0x10;
            up_arrow_param = 0xA;
        }
    } else {
        u32 val = nm::ref<u32>(nm::addr::height_weight_value);
        s32 command_2 = (val == 0) ? 7 : 0x10;
        s32 weight_down_param = (val == 0) ? 0xFF : 0xA;
        native::gwm_menu_widget_command(1, 0x29, command_2, weight_down_param, 0, 0);

        if (nm::ref<u32>(nm::addr::height_weight_value) == 0x1F7U) {
            command_3 = 7;
            up_arrow_param = 0xFF;
        } else {
            command_3 = 0x10;
            up_arrow_param = 0xA;
        }
    }
    native::gwm_menu_widget_command(1, 0x28, command_3, up_arrow_param, 0, 0);

    native::gwm_widget_glide_to(0, 0xA, 5, 125.0f, 120.0f, 0);

    P<void> preview_actors(nm::view::EditorStateView(editor).actors());
    nm::view::SceneActorView(preview_actors).x() = 60.0f;
    s32 preview_actors_2 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
    nm::view::SceneActorView(preview_actors_2).y() = 90.0f;
    s32 preview_actors_3 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
    nm::view::SceneActorView(preview_actors_3).z() = -750.0f;
    s32 preview_actors_4 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
    nm::view::SceneActorView(preview_actors_4).facing() = 0x8E3;
    P<s32> next_screen_ptr(static_cast<u32>(nm::view::EditorStateView(editor).next_screen_words()));
    nm::view::EditorStateView(editor).actor_draw_flags() = 4;
    *next_screen_ptr = -0xF;
    nm::page_input_delay() = 0xA;
}

// func_80130234 (preview_mall_item)
// Shows a Smackdown Mall item in the editor preview: looks up the item's entry, updates the
// info widgets, and loads or builds the matching preview (a superstar costume, a created-wrestler
// part or another item type) on the preview actor.
void gce_preview_mall_item(P<void> editor, s32 item) {
    u8 item_type_char = 0u;
    s16 item_data_id = 0;
    s16 item_extra_anim = 0;

    s32 file = nm::mall_category();
    // Look up the item's type and preview data.
    gce_mall_item_preview_fields_host(file, item, item_type_char, item_data_id, item_extra_anim);

    s32 next_screen_words = static_cast<s32>(nm::view::EditorStateView(editor).next_screen_words());
    *P<s32>(P<void>(next_screen_words)) = -0xF;
    s32 next_screen_words_2 = static_cast<s32>(nm::view::EditorStateView(editor).next_screen_words());
    u32 type_code = item_type_char;
    *P<s32>(P<void>(next_screen_words_2) + 4) = -0xF;

    s32 draw_flags = 0x80;
    if (type_code != 0x41U) {
        s32 pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).x() = 120.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).y() = 60.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).z() = -750.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).facing() = 0x960;
        draw_flags = 4;
    }
    nm::view::EditorStateView(editor).actor_draw_flags() = draw_flags;

    u32 type_code_2 = item_type_char;
    s32 item_at_least_33 = item >= 0x21;
    s32 anim_pair_offset = 0;

    if ((type_code_2 == 0x4DU) & item_at_least_33) {
        s32 pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).x() = 180.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).y() = 60.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).z() = -500.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).facing() = 0x960;
        nm::view::EditorStateView(editor).actor_flags_4c8() = 0x80;
    } else if (type_code_2 == 0x4DU) {
        s32 pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).x() = 160.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).y() = 60.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).z() = -300.0f;
        pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(pa).facing() = 0x200;

        auto place_second_actor = [&](f32 delta_xz, s32 facing_val, bool set_s2) {
            s32 p0 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
            *P<f32>(P<void>(p0) + 0x56C) = *P<f32>(P<void>(p0) + 0x254) + delta_xz;
            p0 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
            *P<f32>(P<void>(p0) + 0x570) = *P<f32>(P<void>(p0) + nm::field::EditorState::superstar);
            p0 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
            *P<f32>(P<void>(p0) + 0x574) = *P<f32>(P<void>(p0) + nm::field::EditorState::costume) + delta_xz;
            p0 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
            if (set_s2) {
                anim_pair_offset = 1;
            }
            *P<s32>(P<void>(p0) + 0x578) = facing_val;
            nm::view::EditorStateView(editor).actor_flags_4c8() = 4;
        };

        if (item < 0x20) {
            if (item < 0x1F) {
                if (item < 0x19) {
                    if (item < 0x17) {
                        if (item < 0x15) {
                            s32 item_below_14 = item < 0xE;
                            if (item_below_14 == 0) {
                                place_second_actor(21.21285f, 0x200, false);
                            } else if (item >= 0) {
                                place_second_actor(51.971485f, -0x600, false);
                            }
                        } else {
                            place_second_actor(70.7095f, -0x600, true);
                        }
                    } else {
                        place_second_actor(49.49665f, 0x200, true);
                    }
                } else {
                    place_second_actor(51.971485f, -0x600, false);
                }
            } else {
                place_second_actor(91.922356f, -0x600, false);
            }
        } else {
            place_second_actor(91.922356f, 0x200, false);
        }
    } else {
        nm::view::EditorStateView(editor).actor_flags_4c8() = 0x80;
    }

    // Hide the previous item's info widgets.
    native::gwm_menu_widget_command(1, 0xE, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0xF, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x10, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x11, 0, 0x80, 0, 0);

    u32 type_code_3 = item_type_char;
    nm::mall_previewed_item() = (s16)item;
    nm::mall_preview_animation() = 0;
    nm::mall_preview_anim_step() = 0;
    nm::editor_preview_flags() = 0;

    s32 type_below_d = (s32)type_code_3 < 0x44;
    // Apply the item to the preview actor according to its type.
    if (type_code_3 != 0x43U) {
        if (type_below_d != 0) {
            if (type_code_3 != 0x41U) {
            } else {
                s32 badge_widget_id;
                if ((s16)item_data_id == 9) {
                    native::gwm_menu_widget_command(1, 0xE, 0, 0x8005, 0, 0);
                    badge_widget_id = 0xF;
                } else {
                    native::gwm_menu_widget_command(1, 0x10, 0, 0x8005, 0, 0);
                    badge_widget_id = 0x11;
                }
                native::gwm_menu_widget_command(1, badge_widget_id, 0, 0x8005, 0, 0);
            }
        } else if (type_code_3 != 0x4DU) {
            if (type_code_3 == 0x57U) {
                u8 rec[0x4E] = {};
                native::menu_load_roster_files();
                native::roster_build_record_host((s32)item_data_id, 0, rec);
                native::menu_free_roster_files();
                // Stage the 0x17-byte packed looks block briefly through editor+0x268 so
                // parts_unpack sees folder/built-in/extended key hooks without stack scratch.
                const u32 stage_addr = editor.a + 0x268u;
                u8 saved_stage[0x17];
                for (u32 i = 0; i < 0x17u; ++i) {
                    saved_stage[i] = *P<u8>(stage_addr + i);
                    *P<u8>(stage_addr + i) = rec[0x31u + i];
                }
                native::parts_unpack((s32)stage_addr, P<void>(static_cast<s32>(nm::view::EditorStateView(editor).actors()) + 0x2AF));
                for (u32 i = 0; i < 0x17u; ++i) {
                    *P<u8>(stage_addr + i) = saved_stage[i];
                }
            }
        } else {
            native::hfs_fill_preset_looks(static_cast<s32>(nm::view::EditorStateView(editor).actors()) + 0x2AF, 1);
            s32 pa_41 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
            u32 base_move_id = (u16)(s16)item_data_id;
            s32 anim_offset_byte = anim_pair_offset & 0xFF;
            nm::view::SceneActorView(pa_41).wanted_animation() = (s16)(s32)(base_move_id + (u32)(anim_offset_byte + 0x3322));
            s32 pa_42 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
            nm::view::SceneActorView(pa_42).anim_change() = 0;
            s32 nsw_3 = static_cast<s32>(nm::view::EditorStateView(editor).next_screen_words());
            *P<s32>(P<void>(nsw_3)) = -0x10;
            if (item < 0x21) {
                u32 partner_move_id = (u16)(s16)item_data_id;
                s32 pa_43 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                *P<s16>(P<void>(pa_43) + 0x616) = (s16)(s32)(partner_move_id + (u32)(anim_offset_byte + 0x3323));
                s32 pa_44 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                *P<s16>(P<void>(pa_44) + 0x618) = 0;
                s32 nsw_4 = static_cast<s32>(nm::view::EditorStateView(editor).next_screen_words());
                *P<s32>(P<void>(nsw_4) + 4) = -0x10;
            }
            s32 extra_anim_id = (s16)item_extra_anim;
            if (extra_anim_id != 0) {
                s32 preview_anim_file = extra_anim_id + 0x3322;
                nm::mall_preview_animation() = (s16)preview_anim_file;
            }
        }
    } else {
        native::hfs_fill_preset_looks(static_cast<s32>(nm::view::EditorStateView(editor).actors()) + 0x2AF, 1);
        native::caa_apply_mall_item_looks((s32)editor.a, P<void>(static_cast<s32>(nm::view::EditorStateView(editor).actors()) + 0x2AF), (s32)(s16)item_data_id);
    }
}

// func_8012C474 (touch_and_push_worker)
// Collision worker: builds the wrestler's contact list and, for each man or prop he overlaps
// (filtered by side mask and exception), pushes him out along the line between them. Returns the
// first contact's id, or -1 if he touched nothing.
s32 gce_touch_and_push_worker(s32 wrestler, s32 man, f32 radius, s32 side_mask, s32 except, s32 mode) {
    nm::Vec3f step{};
    nm::Vec3f push{0.0f, 0.0f, 0.0f};
    s32 x_mask = 0;

    s32 contact_record = 0;
    s32 mask = side_mask;
    s32 mask_low_half = mask & 0xFFFF;
    if (mask_low_half == 0) {
        mask = 0xF00;
    }

    // Gather everything close enough to touch.
    s32 cur_s0 = static_cast<s32>(native::six_rw_contacts_base_addr());
    s32 contacts_buf = cur_s0;
    native::rom_fill_contact_list(static_cast<u32>(wrestler), static_cast<u32>(contacts_buf));

    s32 first_contact = -1;
    f64 double_80151040 = nm::f64_20_2();
    s32 contacts_base = cur_s0;
    x_mask = mask & 0x300;
    push = {0.0f, 0.0f, 0.0f};

    // Resolve each contact in turn.
    for (;;) {
        s32 entry_ptr = cur_s0;
        s32 contact_id = *P<s32>(P<void>(entry_ptr));
        s32 entry_ptr_skip = cur_s0;
        s32 next_entry_ptr;
        if (contact_id == -1) {
            next_entry_ptr = entry_ptr_skip + 0x28;
        } else {
            s32 ellipse = contacts_base + 0x4E4;
            if (contact_id != except) {
                s32 entry_ptr_rad1 = cur_s0;
                f32 ellipse_radius_toward = native::pmc_ellipse_radius_toward(P<void>((u32)ellipse), entry_ptr_rad1 + 0x18);
                s32 entry_ptr_rad2 = cur_s0;
                s32 ellipse_2 = entry_ptr_rad2 + 0xC;
                f32 ellipse_radius_toward_2 = native::pmc_ellipse_radius_toward(P<void>((u32)ellipse_2), contacts_base + 0x4F0);
                s32 entry_ptr_id = cur_s0;
                s32 other_id = *P<s32>(P<void>(entry_ptr_id));
                f32 overlap = -1.0f;
                s32 is_wrestler = other_id < 0x64;
                f32 reach = ellipse_radius_toward + ellipse_radius_toward_2;
                if (is_wrestler != 0) {
                    contact_record = (s32)nm::view::WrestlerView(nm::addr::wrestler_records)[other_id].addr();
                    s32 other_lying_flag = (s32)nm::view::WrestlerView(contact_record).flags_80() & 8;
                    if (other_lying_flag == 0) {
                        s32 contact_record_half_8a = nm::view::WrestlerView(contact_record).flags_8a();
                        s32 contact_record_half_8a_bit14 = contact_record_half_8a & 0x4000;
                        bool check_lying = false;
                        if ((contact_record_half_8a & 0x2000) == 0) {
                            s32 other_climb_area = (s32)nm::view::WrestlerView(contact_record).area_bits() & 0x400;
                            contact_record_half_8a_bit14 = contact_record_half_8a & 0x4000;
                            if (other_climb_area != 0) {
                                check_lying = true;
                            }
                        } else {
                            check_lying = true;
                        }
                        if (check_lying && (contact_record_half_8a_bit14 == 0)) {
                            if (native::sh_end_pose_is_lying(P<void>((u32)contact_record)) != 0) {
                                reach = (f32)((f64)reach + double_80151040);
                            }
                        }
                    } else {
                        reach = (f32)((f64)reach + double_80151040);
                    }
                }
                f32 contact_dist = *P<f32>(P<void>(cur_s0) + 8);
                if (contact_dist <= reach) {
                    overlap = reach - contact_dist;
                }
                f64 double_80151048 = nm::f64_minus_1_3();
                s32 entry_ptr_no_hit = cur_s0;
                if ((f64)overlap == double_80151048) {
                    next_entry_ptr = entry_ptr_no_hit + 0x28;
                } else {
                    if (mode != 0) {
                        s32 area_bits = nm::view::WrestlerView(wrestler).area_bits();
                        s32 area_bits_bit10 = area_bits & 0x400;
                        if (area_bits_bit10 != 0) {
                            s32 entry_ptr_climb = cur_s0;
                            s32 angle = *P<s32>(P<void>(entry_ptr_climb) + 4);
                            s32 angle_2 = native::math_add_angles(angle, 0x800);
                            step = native::math_vector_from_angle_native(angle_2, __builtin_bit_cast(f32, static_cast<u32>(__builtin_bit_cast(s32, overlap))));
                            s32 body_quadrant_bit0 = nm::view::WrestlerView(wrestler).body_quadrant() & 1;
                            f32 climb_axis_step;
                            if (body_quadrant_bit0 != 0) {
                                climb_axis_step = step.x;
                                step.x = 0.0f;
                            } else {
                                climb_axis_step = step.z;
                                step.z = 0.0f;
                            }
                            step.y = climb_axis_step;
                            f32 step_z_2 = step.z;
                            step.x /= radius;
                            step.z = step_z_2 / radius;
                            step.y = climb_axis_step / radius;
                            s32 state = nm::view::WrestlerView(wrestler).state();
                            if (state == 0x6E) {
                                step.y = 0.0f;
                            }
                            native::qcs_move_wrestler_by_vec(wrestler, step);
                            if (man != 0) {
                                native::qcs_move_wrestler_by_vec(man, step);
                            }
                        } else {
                            s32 facing = nm::view::WrestlerView(wrestler).facing();
                            s32 entry_ptr_ang = cur_s0;
                            s32 b = *P<s32>(P<void>(entry_ptr_ang) + 4);
                            s32 angle_difference = native::math_angle_difference(facing, b);
                            s32 magnitude = native::math_iabs(angle_difference);
                            s32 push_angle;
                            if (magnitude < 0x200) {
                                push_angle = nm::view::WrestlerView(wrestler).facing();
                            } else {
                                s32 entry_ptr_ang2 = cur_s0;
                                push_angle = *P<s32>(P<void>(entry_ptr_ang2) + 4);
                            }
                            if (mode == 2) {
                                s32 entry_ptr_mode2 = cur_s0;
                                s32 mode2_is_wrestler = *P<s32>(P<void>(entry_ptr_mode2)) < 0x64;
                                u32 contact_record_byte_e9 = 0;
                                s32 contact_record_byte_e9_bit4 = 0;
                                if ((mode2_is_wrestler != 0) &&
                                    (contact_record_byte_e9 = nm::view::WrestlerView(contact_record).control_flags(),
                                     contact_record_byte_e9_bit4 = (s32)(contact_record_byte_e9 & 0x10U),
                                     (contact_record_byte_e9_bit4 != 0))) {
                                    s32 entry_ptr_m2_ang = cur_s0;
                                    push_angle = *P<s32>(P<void>(entry_ptr_m2_ang) + 4);
                                } else {
                                    s32 entry_ptr_m2_alt = cur_s0;
                                    s32 angle_3 = *P<s32>(P<void>(entry_ptr_m2_alt) + 4);
                                    push_angle = native::math_add_angles(angle_3, -0x200);
                                }
                            }
                            s32 angle_4 = native::math_add_angles(push_angle, 0x800);
                            step = native::math_vector_from_angle_native(angle_4, __builtin_bit_cast(f32, static_cast<u32>(__builtin_bit_cast(s32, overlap))));
                            s32 x_mask_2 = x_mask;
                            if (x_mask_2 == 0) {
                                step.x = 0.0f;
                            } else {
                                step.x /= radius;
                            }
                            s32 z_mask = mask & 0xC00;
                            if (z_mask == 0) {
                                step.z = 0.0f;
                            } else {
                                step.z /= radius;
                            }
                            step.y = 0.0f;
                            push = native::math_vec3_add_native(push, step);
                        }
                    }
                    if (first_contact == -1) {
                        first_contact = *P<s32>(P<void>(cur_s0));
                    }
                    s32 entry_ptr_prop = cur_s0;
                    s32 hit_entity_id = *P<s32>(P<void>(entry_ptr_prop));
                    s32 hit_is_wrestler = hit_entity_id < 0x64;
                    if (hit_is_wrestler == 0) {
                        nm::view::WrestlerView(wrestler).contact_44() = hit_entity_id;
                    }
                    next_entry_ptr = cur_s0 + 0x28;
                }
            } else {
                next_entry_ptr = cur_s0 + 0x28;
            }
        }
        cur_s0 = next_entry_ptr;
        if (next_entry_ptr < (contacts_base + 0x4D8)) {
            continue;
        }
        break;
    }

    // After the loop: apply the accumulated push (mode-dependent).
    if (first_contact != -1) {
        if (mode != 0) {
            s32 area_bits_2 = nm::view::WrestlerView(wrestler).area_bits();
            if ((area_bits_2 & 0x400) == 0) {
                f32 length_xz = native::math_length_xz(push.x, push.z);
                f64 double_80151050 = nm::f64_15_3();
                if (double_80151050 <= (f64)length_xz) {
                    native::math_vec3_normalize_native(push);
                    push = native::math_vec3_scale_native(push, __builtin_bit_cast(f32, static_cast<u32>(0x40F00000)));
                }
                native::qcs_move_wrestler_by_vec(wrestler, push);
                if (man != 0) {
                    native::qcs_move_wrestler_by_vec(man, push);
                }
            }
        }
    }
    return first_contact;
}

// func_80039430 (gb_pak_check_connector)
// Checks that a Game Boy cartridge is properly seated in the GB Pak: reads the pak status
// (retrying once), powers the cartridge on if needed, then reads cartridge data in chunks and
// compares repeated reads to detect a loose connector. Returns 0 on success or a pak error code.
s32 gce_gb_pak_check_connector(s32 pfs, s32 status) {
    u8 read_bufs[3][4][32]{};
    u8 page_loaded[3][4]{};
    const s32 status_ptr = status;
    s32 prev_slot = 0;
    s32 cur_slot = 1;
    u16 test_addr = 0;
    u16 prev_addr = 0;

    auto gb_pak_read_32 = [&](s32 address, u8* out_buf) -> s32 {
        const u32 bank = ((u32)address & 0xFFFFu) >> 14;
        const u8 cur_bank = nm::view::OSPfsView(P<void>((u32)pfs)).banks();
        const s32 bank_byte = (s32)(bank & 0xFFu);
        if (bank_byte != (s32)cur_bank) {
            const s32 st = native::pmc_gb_pak_set_bank(P<void>((u32)pfs), bank_byte);
            if (st != 0) {
                return st;
            }
        }
        const u32 page_addr = (((u32)address | 0xC000u) & 0xFFFFu) >> 5;
        const s32 q = static_cast<s32>(P<void>(nm::view::OSPfsView(P<void>((u32)pfs)).queue()).a);
        const s32 ch = nm::view::OSPfsView(P<void>((u32)pfs)).channel();
        s32 st = native::gcf_cont_ram_read_host(q, ch, (s32)(page_addr & 0xFFFFu), out_buf);
        if (st == 2) {
            st = 4;
        }
        return st;
    };

    // Get the pak status, retrying once if the pak was just changed.
    s32 status_ret = native::gam_gb_pak_get_status(pfs, status);
    if (status_ret == 0xD) {
        status_ret = native::gam_gb_pak_get_status(pfs, status_ptr);
        if (status_ret == 0xD) {
            return 4;
        }
    }

    if (status_ret != 0) {
        return status_ret;
    }

    s32 power_on_bit = (s32)*P<u8>(P<void>(status_ptr)) & 1;
    // Make sure the cartridge is powered before reading it.
    if (power_on_bit == 0) {
        s32 gb_pak_power = native::hfs_gb_pak_power(P<void>((u32)pfs), 1);
        if (gb_pak_power != 0) {
            return gb_pak_power;
        }
    }

    test_addr = 0x80;

    // Read and cross-check blocks of cartridge data.
    for (;;) {
        s32 slot_idx = cur_slot;
        s32 chunk_idx = 0;
        s32 offset = 0;

        bool io_err = false;
        s32 io_err_code = 0;

        for (;;) {
            u32 cur_rom_addr = test_addr;
            s32 chunk_u16 = chunk_idx & 0xFFFF;
            s32 gb_pak_read_write_2 = gb_pak_read_32((s32)((cur_rom_addr + (u32)offset) & 0xFFFFu), read_bufs[slot_idx][chunk_u16]);
            if (gb_pak_read_write_2 != 0) {
                return gb_pak_read_write_2;
            }
            page_loaded[slot_idx][chunk_u16] = 1u;
            if (page_loaded[prev_slot][chunk_u16] == 0u) {
                u32 prev_rom_addr = prev_addr;
                s32 io_ret = gb_pak_read_32((s32)((prev_rom_addr + (u32)offset) & 0xFFFFu), read_bufs[prev_slot][chunk_u16]);
                if (io_ret != 0) {
                    io_err = true;
                    io_err_code = io_ret;
                    break;
                }
                page_loaded[prev_slot][chunk_u16] = 1u;
            }
            s32 compare_bytes = (std::memcmp(read_bufs[slot_idx][chunk_u16], read_bufs[prev_slot][chunk_u16], 0x20) != 0) ? 1 : 0;
            offset += 0x20;
            if (compare_bytes == 0) {
                s32 more_chunks = (u32)(chunk_idx & 0xFFFF) < 3U;
                chunk_idx += 1;
                if (more_chunks == 0) {
                    break;
                }
                continue;
            }
            chunk_idx = 0;
            break;
        }

        if (io_err) {
            return io_err_code;
        }

        if ((chunk_idx & 0xFFFF) != 0) {
            return 4;
        }

        s32 matched_chunks = chunk_idx & 0xFFFF;
        if (prev_slot != 0) {
            s32 slot_idx_0 = cur_slot;
            s32 chunk_idx_0 = 0;
            s32 offset_0 = 0;
            for (;;) {
                s32 chunk_u16_0 = chunk_idx_0 & 0xFFFF;
                if (page_loaded[slot_idx_0][chunk_u16_0] == 0u) {
                    u32 cur_rom_addr_0 = test_addr;
                    s32 io_ret = gb_pak_read_32((s32)((cur_rom_addr_0 + (u32)offset_0) & 0xFFFFu), read_bufs[slot_idx_0][chunk_u16_0]);
                    if (io_ret != 0) {
                        io_err = true;
                        io_err_code = io_ret;
                        break;
                    }
                    page_loaded[slot_idx_0][chunk_u16_0] = 1u;
                }
                if (page_loaded[0][chunk_u16_0] == 0u) {
                    s32 io_ret = gb_pak_read_32(offset_0 & 0xFFFF, read_bufs[0][chunk_u16_0]);
                    if (io_ret != 0) {
                        io_err = true;
                        io_err_code = io_ret;
                        break;
                    }
                    page_loaded[0][chunk_u16_0] = 1u;
                }
                offset_0 += 0x20;
                if (std::memcmp(read_bufs[slot_idx_0][chunk_u16_0], read_bufs[0][chunk_u16_0], 0x20) == 0) {
                    s32 more_chunks_0 = (u32)(chunk_idx_0 & 0xFFFF) < 3U;
                    chunk_idx_0 += 1;
                    if (more_chunks_0 == 0) {
                        break;
                    }
                    continue;
                }
                chunk_idx_0 = 0;
                break;
            }
            if (io_err) {
                return io_err_code;
            }
            matched_chunks = chunk_idx_0 & 0xFFFF;
        }

        if (matched_chunks != 0) {
            return 4;
        }

        if (prev_slot != 0) {
            std::memset(page_loaded[prev_slot], 0, 4);
        }
        u32 saved_test_addr = test_addr;
        prev_slot = cur_slot;
        prev_addr = (u16)saved_test_addr;
        cur_slot = prev_slot ^ 3;
        u32 prev_test_addr = test_addr;
        s32 next_test_addr = (s32)(prev_test_addr * 2);
        test_addr = (u16)next_test_addr;
        u32 cur_test_addr = test_addr;
        s32 within_rom_limit = cur_test_addr < 0x4001U;
        if (within_rom_limit != 0) {
            continue;
        }

        s32 dir_size = nm::view::OSPfsView(pfs).dir_size();
        bool do_ram_check = true;
        if (dir_size < 2) {
            s32 version = nm::view::OSPfsView(pfs).version();
            if (version != 2) {
                do_ram_check = false;
            }
        }

        bool do_final_status = !do_ram_check;
        s32 final_ret = 0;
        if (do_ram_check) {
            s32 ram_chunk_idx = 0;
            s32 offset_2 = 0;
            s32 ram_slot_idx = cur_slot;
            for (;;) {
                s32 ram_chunk_u16 = ram_chunk_idx & 0xFFFF;
                s32 io_ret = gb_pak_read_32((offset_2 + 0xA000) & 0xFFFF, read_bufs[ram_slot_idx][ram_chunk_u16]);
                if ((io_ret == 0) &&
                    ((io_ret = gb_pak_read_32((offset_2 + 0x2000) & 0xFFFF, read_bufs[prev_slot][ram_chunk_u16])),
                     (io_ret == 0))) {
                    offset_2 += 0x20;
                    if (std::memcmp(read_bufs[ram_slot_idx][ram_chunk_u16], read_bufs[prev_slot][ram_chunk_u16], 0x20) == 0) {
                        s32 more_ram_chunks = (u32)(ram_chunk_idx & 0xFFFF) < 3U;
                        ram_chunk_idx += 1;
                        if (more_ram_chunks != 0) {
                            continue;
                        }
                    } else {
                        ram_chunk_idx = 0;
                    }
                    if ((ram_chunk_idx & 0xFFFF) == 0) {
                        final_ret = 4;
                        do_final_status = true;
                    } else {
                        final_ret = 4;
                    }
                } else {
                    final_ret = io_ret;
                }
                break;
            }
        }

        if (do_final_status) {
            s32 io_ret = native::gam_gb_pak_get_status(pfs, status_ptr);
            if (io_ret == 0xD) {
                io_ret = 4;
            }
            final_ret = io_ret;
        }
        return final_ret;
    }
}

// func_80103AA8 (ai_plan_39_walk_to_spot)
// Computer-player plan 39 (walk to a chosen spot): heads toward the destination, steering
// around walls it sees ahead, and ends the plan on arrival or when its situation changes.
void gce_ai_plan_39_walk_to_spot(void) {
    P<void> ai_record_2 = nm::ai_record_now();
    s32 plan_step = nm::view::AiRecordView(ai_record_2).plan_step();

    // Later steps: keep walking, looking ahead for walls.
    if (plan_step != 0) {
        if (plan_step == 1) {
            s32 own_situation = nm::view::AiRecordView(ai_record_2).own_situation();
            s32 ai_record_2_step_counter = 0;
            s32 ai_record_2_step_counter_minus_1 = 0;
            if ((own_situation == plan_step) &&
                (ai_record_2_step_counter = nm::view::AiRecordView(ai_record_2).step_counter(),
                 ai_record_2_step_counter_minus_1 = ai_record_2_step_counter - 1,
                 nm::view::AiRecordView(ai_record_2).step_counter() = ai_record_2_step_counter_minus_1,
                 (ai_record_2_step_counter_minus_1 > 0))) {
                f32 estimate_of_68 = nm::view::AiRecordView(ai_record_2).estimate_of_68();
                f64 double_801500e0 = nm::f64_180_8();
                if ((f64)estimate_of_68 < double_801500e0) {
                    s32 plan_step_count = nm::view::AiRecordView(ai_record_2).plan_step_count();
                    if (plan_step_count == 0) {
                        native::ai_set_plan(0);
                    }
                }
                P<void> ai_record_4 = nm::ai_record_now();
                s32 target_state_at_plan = nm::view::AiRecordView(ai_record_4).target_state_at_plan();
                P<void> target_now = nm::ai_target_now();
                s32 target_state = nm::view::WrestlerView(target_now).state();
                if (target_state_at_plan != target_state) {
                    native::ai_set_plan(0);
                }
                P<void> wrestler_9 = nm::ai_wrestler_now();
                s32 area_bits = nm::view::WrestlerView(wrestler_9).area_bits();
                s32 area_bits_bit2 = area_bits & 4;
                P<void> ai_record_now_2;
                s32 ai_record_now_word_9c = 0;
                u32 wrestler_9_apron_stick_bits = 0;
                if ((area_bits_bit2 == 0) ||
                    (
                     ai_record_now_2 = nm::ai_record_now(),
                     ai_record_now_word_9c = nm::view::AiRecordView(ai_record_now_2).plan_step_count(),
                     (ai_record_now_word_9c != 0)) ||
                    (wrestler_9_apron_stick_bits = nm::view::WrestlerView(wrestler_9).apron_stick_bits(),
                     (wrestler_9_apron_stick_bits == 0U))) {
                    s32 match_rules_bit13 = nm::match_rules() & 0x2000;
                    if (match_rules_bit13 == 0) {
                        P<void> wrestler_5 = nm::ai_wrestler_now();
                        s32 nearest_wall = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler_5).nearest_wall()).a);
                        if (nearest_wall != 0) {
                            s32 nearest_wall_wall_number = nm::view::WallRecordView(nearest_wall).wall_number();
                            bool do_wall_dir = false;
                            if ((s32)((u32)(nearest_wall_wall_number - 0x2E) < 3U) == 0) {
                                s32 wall_over_188 = nearest_wall_wall_number - 0xBC;
                                if ((s32)((u32)(nearest_wall_wall_number - 0x33) < 3U) == 0) {
                                    s32 is_backstage_wall = (u32)wall_over_188 < 8U;
                                    if (is_backstage_wall != 0) {
                                        do_wall_dir = true;
                                    }
                                } else {
                                    do_wall_dir = true;
                                }
                            } else {
                                do_wall_dir = true;
                            }
                            if (do_wall_dir) {
                                P<void> wrestler = nm::ai_wrestler_now();
                                const nm::Vec3f own_pos{
                                    nm::view::WrestlerView(wrestler).x(),
                                    0.0f,
                                    nm::view::WrestlerView(wrestler).z(),
                                };
                                s32 nearest_wall_2 = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).nearest_wall()).a);
                                s32 nearest_wall_corner_x = *P<s16>(P<void>(nearest_wall_2));
                                s32 wall_x_sum = nearest_wall_corner_x + *P<s16>(P<void>(nearest_wall_2) + 6);
                                s32 nearest_wall_3 = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).nearest_wall()).a);
                                s32 nearest_wall_half_4 = *P<s16>(P<void>(nearest_wall_3) + 4);
                                s32 wall_z_sum = nearest_wall_half_4 + *P<s16>(P<void>(nearest_wall_3) + 0xA);
                                const nm::Vec3f wall_mid{
                                    (f32)wall_x_sum * 0.5f,
                                    0.0f,
                                    (f32)wall_z_sum * 0.5f,
                                };
                                s32 direction_to = nm_arg<s32>(native::math_angle_octant(native::math_angle_to_native(own_pos, wall_mid)));
                                P<void> ai_record_9 = nm::ai_record_now();
                                u16 new_built_buttons = *P<u16>(nm::addr::direction_stick_bits + (u32)(direction_to * 2));
                                s32 buttons_pressed = nm::view::AiRecordView(ai_record_9).buttons_pressed();
                                nm::view::AiRecordView(ai_record_9).built_buttons() = new_built_buttons;
                                nm::view::AiRecordView(ai_record_9).buttons_pressed() = (u16)(buttons_pressed | 2);
                            }
                        }
                    }

                    P<void> ai_record = nm::ai_record_now();
                    s32 place_bits = nm::view::AiRecordView(ai_record).place_bits();
                    u16 built_buttons = nm::view::AiRecordView(ai_record).built_buttons();
                    s32 place_bits_bit8 = place_bits & 0x100;
                    nm::view::AiRecordView(ai_record).buttons_held() = built_buttons;

                    bool check_41 = true;
                    bool run_42 = false;
                    if (place_bits_bit8 != 0) {
                        s32 plan_step_count_2 = nm::view::AiRecordView(ai_record).plan_step_count();
                        if (plan_step_count_2 == 0) {
                            s32 own_vector_quadrant = nm::view::AiRecordView(ai_record).own_vector_quadrant();
                            s32 target_vector_quadrant = nm::view::AiRecordView(ai_record).target_vector_quadrant();
                            s32 target_vector_quadrant_times_2 = target_vector_quadrant * 2;
                            if (own_vector_quadrant != target_vector_quadrant) {
                                s32 side_stick_bits_entry = *P<u16>(nm::addr::side_stick_bits + (u32)target_vector_quadrant_times_2);
                                nm::view::AiRecordView(ai_record).buttons_held() = (u16)side_stick_bits_entry;
                            } else {
                            }
                        } else {
                            check_41 = false;
                            run_42 = true;
                        }
                    }
                    if (check_41) {
                        P<void> ai_record_3 = nm::ai_record_now();
                        s32 plan_step_count_3 = nm::view::AiRecordView(ai_record_3).plan_step_count();
                        if (plan_step_count_3 != 0) {
                            run_42 = true;
                        }
                    }
                    if (run_42) {
                        s32 is_ring_area = nm::match_area() < 0xA;
                        P<void> ai_wrestler_now;
                        u32 ai_wrestler_now_half_82 = 0;
                        s32 ai_wrestler_now_half_82_bit6 = 0;
                        if ((is_ring_area == 0) ||
                            (
                             ai_wrestler_now = nm::ai_wrestler_now(),
                             ai_wrestler_now_half_82 = nm::view::WrestlerView(ai_wrestler_now).area_bits(),
                             ai_wrestler_now_half_82_bit6 = (s32)(ai_wrestler_now_half_82 & 0x40U),
                             (ai_wrestler_now_half_82_bit6 != 0))) {
                            P<void> ai_record_now = nm::ai_record_now();
                            s32 updated_buttons = (s32)nm::view::AiRecordView(ai_record_now).buttons_pressed() | 8;
                            nm::view::AiRecordView(ai_record_now).buttons_pressed() = (u16)updated_buttons;
                        }
                    }
                } else {
                    native::ai_set_plan(0);
                }
            } else {
                native::ai_set_plan(0);
            }
        }
    } else {
        s32 own_situation_2 = nm::view::AiRecordView(ai_record_2).own_situation();
        if (own_situation_2 == 1) {
            P<void> wrestler_6 = nm::ai_target_now();
            P<void> wrestler_2 = nm::ai_wrestler_now();
            nm::view::AiRecordView(ai_record_2).buttons_held() = 0;
            nm::Vec3f probe_vec{
                nm::view::WrestlerView(wrestler_6).x() - nm::view::WrestlerView(wrestler_2).x(),
                0.0f,
                nm::view::WrestlerView(wrestler_6).z() - nm::view::WrestlerView(wrestler_2).z(),
            };
            f32 probe_dist_x = 0.0f;
            f32 probe_dist_z = 0.0f;
            s32 probe_hit = 0;
            // Stage the 12-byte movement probe through ai_own_x..z (untouched by walls_look_ahead_vec)
            // and restore it immediately before any AI direction helper runs.
            const nm::Vec3f saved_ai_own = native::math_read_vec3(nm::addr::ai_own_x);
            native::math_write_vec3(nm::addr::ai_own_x, probe_vec);
            s32 direct_blocked = native::walls_look_ahead_vec(wrestler_2, static_cast<s32>(nm::addr::ai_own_x), &probe_dist_x, &probe_hit);
            if (direct_blocked != 0) {
                P<void> ai_record_5 = nm::ai_record_now();
                P<void> wrestler_7 = nm::ai_wrestler_now();
                nm::view::AiRecordView(ai_record_5).built_buttons() = 0;
                probe_vec.z = 0.0f;
                f32 x = nm::view::WrestlerView(wrestler_7).x();
                f32 zero_x = probe_vec.z;
                s32 x_dir_buttons = 0x100;
                if (x < zero_x) {
                    probe_vec.x = 300.0f;
                } else {
                    x_dir_buttons = 0x200;
                    probe_vec.x = -300.0f;
                }
                nm::view::AiRecordView(ai_record_5).built_buttons() = (s16)x_dir_buttons;
                P<void> wrestler_3 = nm::ai_wrestler_now();
                native::math_write_vec3(nm::addr::ai_own_x, probe_vec);
                s32 x_blocked = native::walls_look_ahead_vec(wrestler_3, static_cast<s32>(nm::addr::ai_own_x), &probe_dist_x, &probe_hit);
                if (x_blocked == 0) {
                    probe_dist_x = 300.0f;
                }
                P<void> wrestler_8 = nm::ai_wrestler_now();
                probe_vec.x = 0.0f;
                f32 zero_z = probe_vec.x;
                f32 z_4 = nm::view::WrestlerView(wrestler_8).z();
                P<void> ai_record_10 = nm::ai_record_now();
                s32 xz_dir_buttons;
                if (z_4 < zero_z) {
                    probe_vec.z = 300.0f;
                    xz_dir_buttons = (s32)nm::view::AiRecordView(ai_record_10).built_buttons() | 0x800;
                } else {
                    probe_vec.z = -300.0f;
                    xz_dir_buttons = (s32)nm::view::AiRecordView(ai_record_10).built_buttons() | 0x400;
                }
                nm::view::AiRecordView(ai_record_10).built_buttons() = (s16)xz_dir_buttons;
                P<void> wrestler_4 = nm::ai_wrestler_now();
                native::math_write_vec3(nm::addr::ai_own_x, probe_vec);
                s32 z_blocked = native::walls_look_ahead_vec(wrestler_4, static_cast<s32>(nm::addr::ai_own_x), &probe_dist_z, &probe_hit);
                native::math_write_vec3(nm::addr::ai_own_x, saved_ai_own);
                if (z_blocked == 0) {
                    probe_dist_z = 300.0f;
                }
                f32 clear_dist_x = probe_dist_x;
                f32 clear_dist_z = probe_dist_z;
                P<void> ai_record_11 = nm::ai_record_now();
                s32 chosen_dir_buttons;
                if (clear_dist_z < clear_dist_x) {
                    chosen_dir_buttons = (s32)nm::view::AiRecordView(ai_record_11).built_buttons() & 0x300;
                } else {
                    chosen_dir_buttons = (s32)nm::view::AiRecordView(ai_record_11).built_buttons() & 0xC00;
                }
                nm::view::AiRecordView(ai_record_11).built_buttons() = (s16)chosen_dir_buttons;
                s32 random = native::math_random_0_to_999();
                P<void> ai_record_6 = nm::ai_record_now();
                nm::view::AiRecordView(ai_record_6).step_counter() = random & 0x1D;
                nm::view::AiRecordView(ai_record_6).plan_step_count() = 1;
            } else {
                native::math_write_vec3(nm::addr::ai_own_x, saved_ai_own);
                s32 new_built_buttons_2 = native::ctrl_ai_dpad_toward_target();
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = (u16)new_built_buttons_2;
                s32 random_2 = native::math_random_0_to_999();
                P<void> ai_record_7 = nm::ai_record_now();
                nm::view::AiRecordView(ai_record_7).step_counter() = random_2 & 0x16;
                nm::view::AiRecordView(ai_record_7).plan_step_count() = 0;
            }
            P<void> ai_record_8 = nm::ai_record_now();
            s32 new_plan_step = nm::view::AiRecordView(ai_record_8).plan_step() + 1;
            nm::view::AiRecordView(ai_record_8).plan_step() = new_plan_step;
        } else {
            native::ai_set_plan(0);
        }
    }
}

// func_80106D44 (ai_plan_67_attack_from_apron)
// Computer-player plan 67 (attack from the apron): when the rules and partner situation allow
// it, turns toward the target from the apron and attacks at the right moment, otherwise drops
// the plan.
void gce_ai_plan_67_attack_from_apron(void) {
    s32 ai_record_4 = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_record_4).plan_step());
    s32 plan_step_below_6 = plan_step < 6U;
    s32 plan_step_off = (s32)(plan_step * 4);

    if (plan_step_below_6 == 0) {
        return;
    }

    switch (plan_step) {
    // Step 0: check whether an illegal man is free to act and roll the chance to try.
    case 0: {
        s32 match_rules_bit10 = nm::match_rules() & 0x400;
        if (match_rules_bit10 == 0) {
            P<void> wrestler_3 = nm::ai_wrestler_now();
            s32 area_bits = nm::view::WrestlerView(wrestler_3).area_bits();
            s32 area_bits_bit1 = area_bits & 2;
            if ((area_bits & 3) != 0) {
                if (area_bits_bit1 != 0) {
                    s32 ai_record_now_s32 = nm::ref<s32>(nm::addr::ai_record_now);
                    s32 ai_flag_bit5 = (s32)nm::view::AiRecordView(ai_record_now_s32).ai_flags() & 0x20;
                    if (ai_flag_bit5 != 0) {
                        s32 tag_bits_bit7 = (s32)nm::view::WrestlerView(wrestler_3).tag_bits() & 0x80;
                        if (tag_bits_bit7 != 0) {
                            s32 slot = nm::view::WrestlerView(wrestler_3).slot();
                            s32 non_legal_man_free_to_act = native::pmc_non_legal_man_free_to_act(slot);
                            s32 ai_partner_now_s32 = 0;
                            s32 ai_partner_now_s32_half_aa = 0;
                            s32 partner_now_low_stamina = 0;
                            s32 ai_partner = 0;
                            s32 ai_partner_half_aa = 0;
                            s32 partner_low_stamina = 0;
                            if ((non_legal_man_free_to_act != 0) &&
                                ((
                                  ai_partner_now_s32 = nm::ref<s32>(nm::addr::ai_partner_now),
                                  ai_partner_now_s32_half_aa = nm::view::WrestlerView(ai_partner_now_s32).stamina(),
                                  partner_now_low_stamina = ai_partner_now_s32_half_aa < 0x80,
                                  (partner_now_low_stamina != 0)) ||
                                 (
                                  ai_partner = nm::ai_partner(),
                                  ai_partner_half_aa = nm::view::WrestlerView(ai_partner).stamina(),
                                  partner_low_stamina = ai_partner_half_aa < 0x80,
                                  (partner_low_stamina != 0))) &&
                                (native::core_chance_in_1000(0xC8) != 0)) {
                                ai_record_now_s32 = nm::ref<s32>(nm::addr::ai_record_now);
                                nm::view::AiRecordView(ai_record_now_s32).plan_step() = 3;
                            }
                        }
                    } else {
                        nm::view::AiRecordView(ai_record_now_s32).plan_step() = 3;
                    }
                } else {
                    s32 ai_record = nm::ref<s32>(nm::addr::ai_record_now);
                    s32 target_vector_quadrant = nm::view::AiRecordView(ai_record).target_vector_quadrant();
                    u32 plan_step_2 = static_cast<u32>(nm::view::AiRecordView(ai_record).plan_step());
                    s32 side_stick_bits_entry = *P<u16>(nm::addr::side_stick_bits + (u32)(target_vector_quadrant * 2));
                    nm::view::AiRecordView(ai_record).plan_step() = plan_step_2 + 1U;
                    s32 apron_move_buttons = side_stick_bits_entry | 0xC;
                    nm::view::AiRecordView(ai_record).built_buttons() = (u16)apron_move_buttons;
                    nm::view::AiRecordView(ai_record).buttons_held() = (u16)apron_move_buttons;
                }
            } else {
                native::ai_set_plan(0);
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Steps 1-2: wait for a usable situation.
    case 1: {
        s32 ai_record_5 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation = nm::view::AiRecordView(ai_record_5).own_situation();
        u32 own_situation_minus_1 = (u32)(own_situation - 1);
        s32 own_situation_minus_1_times_4 = (s32)(own_situation_minus_1 * 4U);
        if (own_situation_minus_1 < 0x31U) {
            switch (own_situation) {
            case 2:
            case 42: {
                s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 built_buttons = nm::view::AiRecordView(ai_record_10).built_buttons();
                nm::view::AiRecordView(ai_record_10).buttons_held() = (u16)built_buttons;
                break;
            }
            case 4:
                native::ai_set_plan(0x77);
                break;
            case 1: {
                P<void> wrestler_4 = nm::ai_wrestler_now();
                s32 area_bits_bit1_2 = (s32)nm::view::WrestlerView(wrestler_4).area_bits() & 2;
                if (area_bits_bit1_2 != 0) {
                    s32 ai_record_now_s32 = nm::ref<s32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(ai_record_now_s32).plan_step() = 3;
                } else {
                    native::ai_set_plan(0);
                }
                break;
            }
            case 49:
                break;
            default:
                native::ai_set_plan(0);
                break;
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    case 2: {
        s32 ai_record_2 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_2 = nm::view::AiRecordView(ai_record_2).own_situation();
        if (own_situation_2 == 1) {
            P<void> wrestler_5 = nm::ai_wrestler_now();
            s32 apron_stick_bits = nm::view::WrestlerView(wrestler_5).apron_stick_bits();
            if ((apron_stick_bits & 0x400) != 0) {
                nm::view::AiRecordView(ai_record_2).plan_step() = 3;
            } else {
                nm::view::AiRecordView(ai_record_2).buttons_held() = 0x400;
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Step 3: face the target and attack when lined up.
    case 3: {
        s32 ai_record_6 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_3 = nm::view::AiRecordView(ai_record_6).own_situation();
        P<void> ai_wrestler_now;
        u32 ai_wrestler_now_half_82 = 0;
        s32 ai_wrestler_now_half_82_bit1 = 0;
        s32 ai_target_now_s32 = 0;
        u32 ai_target_now_s32_half_82 = 0;
        s32 ai_target_now_s32_half_82_bit0 = 0;
        if ((own_situation_3 == 1) &&
            (
             ai_wrestler_now = nm::ai_wrestler_now(),
             ai_wrestler_now_half_82 = nm::view::WrestlerView(ai_wrestler_now).area_bits(),
             ai_wrestler_now_half_82_bit1 = (s32)(ai_wrestler_now_half_82 & 2U),
             (ai_wrestler_now_half_82_bit1 != 0)) &&
            (
             ai_target_now_s32 = nm::ref<s32>(nm::addr::ai_target_now),
             ai_target_now_s32_half_82 = nm::view::WrestlerView(ai_target_now_s32).area_bits(),
             ai_target_now_s32_half_82_bit0 = (s32)(ai_target_now_s32_half_82 & 1U),
             (ai_target_now_s32_half_82_bit0 != 0))) {
            s32 angle_to = native::math_angle_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
            s32 b = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::AiRecordView(nm::ai_record_now()).own_vector_quadrant() * 4));
            s32 diff = native::math_angle_difference(angle_to, b);
            s32 magnitude = native::math_iabs(diff);
            if (magnitude < 0x155) {
                s32 wrestler_2 = nm::ref<s32>(nm::addr::ai_target_now);
                s32 flags_80 = nm::view::WrestlerView(wrestler_2).flags_80();
                if ((flags_80 & 5) == 0) {
                    s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
                    u32 plan_step_3 = static_cast<u32>(nm::view::AiRecordView(ai_record_11).plan_step());
                    nm::view::AiRecordView(ai_record_11).plan_step() = plan_step_3 + 1U;
                }
                s32 wrestler = nm::ref<s32>(nm::addr::ai_target_now);
                s32 state = nm::view::WrestlerView(wrestler).state();
                if ((state == 0x82) && (nm::view::WrestlerView(wrestler).phase() == 2)) {
                    s32 ai_record_8 = nm::ref<s32>(nm::addr::ai_record_now);
                    s32 new_plan_step_2 = (s32)(static_cast<u32>(nm::view::AiRecordView(ai_record_8).plan_step()) + 1U);
                    nm::view::AiRecordView(ai_record_8).plan_step() = (u32)new_plan_step_2;
                }
            } else {
                s32 ai_record_9 = nm::ref<s32>(nm::addr::ai_record_now);
                u32 own_vector_quadrant = static_cast<u16>(nm::view::AiRecordView(ai_record_9).own_vector_quadrant());
                if ((own_vector_quadrant & 1U) != 0U) {
                    if (nm::ai_target_z() < nm::ai_own_z()) {
                        nm::view::AiRecordView(ai_record_9).buttons_held() = 0x400U;
                    } else {
                        nm::view::AiRecordView(ai_record_9).buttons_held() = 0x800U;
                    }
                } else {
                    if (nm::ai_target_x() < nm::ai_own_x()) {
                        nm::view::AiRecordView(ai_record_9).buttons_held() = 0x200U;
                    } else {
                        nm::view::AiRecordView(ai_record_9).buttons_held() = 0x100U;
                    }
                }
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Steps 4-5: finish and release the plan.
    case 4: {
        s32 ai_record_3 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_vector_quadrant_2 = nm::view::AiRecordView(ai_record_3).own_vector_quadrant();
        u16 new_buttons_held = *P<u16>(nm::addr::side_stick_bits_2 + (u32)(own_vector_quadrant_2 * 2));
        u32 plan_step_5 = static_cast<u32>(nm::view::AiRecordView(ai_record_3).plan_step());
        nm::view::AiRecordView(ai_record_3).buttons_pressed() = (s16)0x8000;
        s32 new_plan_step_3 = (s32)(plan_step_5 + 1U);
        nm::view::AiRecordView(ai_record_3).plan_step() = (u32)new_plan_step_3;
        nm::view::AiRecordView(ai_record_3).buttons_held() = new_buttons_held;
        break;
    }
    case 5: {
        s32 ai_record_7 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_4 = nm::view::AiRecordView(ai_record_7).own_situation();
        if (own_situation_4 != 0x1A) {
            native::ai_set_plan(0);
        }
        break;
    }
    }
}

// func_800D9990 (run_match)
// Runs a whole match from load to teardown: stops the menu music, allocates match memory and
// builds the area, pause menu and HUD, then loops once per frame (input, fades, area changes,
// pause menu, the match step, entrance and winner music) until the match is done, and finally
// fades the sound, drains a few frames and frees everything.
void gce_run_match(void) {
    const s32 default_hud_count = nm_slot_count();

    s32 byte_800a10f0 = nm::ref<u8>(nm::addr::match_song);
    nm::match_fading_in() = 1;
    nm::match_fade_in_delay() = 1;
    nm::match_song_fade_frames() = 0x1E;
    nm::match_winner_song_delay() = 0x5A;
    nm::match_music_song() = 0;
    nm::match_music_started() = 0;
    nm::match_kept_entrant_song() = (u16)-1;
    nm::rumble_entrant_song_frames() = -1;
    nm::match_base_song() = (u16)byte_800a10f0;

    u32 i = 0;
    // Silence the front end and set up memory, hand meshes, the match area and the pause menu.
    native::media_play_song(0, 2, 0);
    do {
        native::sls_stop_all_sounds_over(3, 2);
        i += 1U;
        native::misc_wait_for_graphics_thread();
    } while (i < 4U);

    native::wr_reset_all_rumble(0);
    native::ctrl_set_active_controllers(0xF);
    native::hooks_match_memory_setup(0);
    native::maf_load_hand_meshes(0);
    native::cfg_set_up_match_area((s32)nm::match_venue());
    native::maf_set_up_pause_menu();

    s32 match_flags = nm::match_flags();
    nm::hud_player_count() = 1;
    nm::match_paused() = 0;
    nm::match_pause_requester() = 0;
    nm::match_quit() = 0;
    nm::match_done() = 0;
    nm::match_leave_frames() = 0;
    *P<s16>(nm::addr::run_match_reset_short) = 0;
    nm::area_change_pending() = 0;
    nm::area_change_fading() = 0;
    nm::match_area_changed() = 0;
    nm::door_shove_fade_delay() = 0x12;

    s32 hud_count = default_hud_count;
    // Decide how many player HUDs this match type shows (always honor expanded slot counts > 4).
    if (!(match_flags & 0x6000) && hud_count <= 4) {
        u32 base_hud_count = 2;
        if ((match_flags & 0x1000) || (base_hud_count = 3, ((match_flags & 0x28000) != 0))) {
            nm::hud_player_count() = (u8)base_hud_count;
        }
        if (nm::match_flags() & 0x80000) {
            hud_count = nm::hud_player_count() + 1;
            nm::hud_player_count() = (u8)hud_count;
        }
    } else {
        nm::hud_player_count() = (u8)hud_count;
    }

    s32 hud_player_count_s8 = nm::ref<s8>(nm::addr::hud_player_count);
    nm::hud_player_pads() = 0;
    u32 j = 0;
    if (hud_player_count_s8 != 0) {
        P<s32> entry_at(nm::addr::match_slot_controllers);
        do {
            s32 entry = *entry_at;
            j += 1U;
            if (entry != 0) {
                nm::hud_player_pads() = (u16)(nm::hud_player_pads() | (1 << ((entry - 1) & 31)));
            }
            entry_at += 4;
        } while (j < (u32)hud_player_count_s8);
    }
    if (nm::ref<s16>(nm::addr::hud_player_pads) == 0) {
        nm::hud_player_pads() = 0xFU;
    }
    if (nm::match_flags() & 0x80000) {
        nm::hud_player_pads() = (u16)((nm::hud_player_pads() * 2) | 1);
    }

    native::misc_wait_for_graphics_thread();
    // Main loop: one pass per frame until the match is flagged done.
    if ((s32)nm::match_done() == 0) {
        do {
            native::ctrl_update_state(0);
            if (nm::match_paused() == 0) {
                if (!(nm::match_flags() & 0x08000000)) {
                    if (nm::match_fading_in() != 0) {
                        s32 byte_80151ed1 = nm::match_fade_in_delay();
                        if (byte_80151ed1 < 0) {
                            nm::match_fading_in() = (s8)nm_arg<s32>(native::ui_fade_out_overlay_quad(0xFF, 0xFF, 0xFF, 8));
                        } else {
                            nm::match_fade_in_delay() = (s8)(byte_80151ed1 - 1);
                        }
                    }
                    if ((nm::match_fade_flags() & 0x80) && (native::ui_fade_in_overlay_quad(0xFF, 0xFF, 0xFF, 8) == 0)) {
                        nm::match_done() = 1;
                    }
                } else if (nm::match_fade_flags() & 0x80) {
                    nm::match_done() = 1;
                }

                s32 anyone_in_door_shove = native::sls_anyone_in_door_shove();
                bool do_area_change = false;
                bool check_area_change = true;
                if (anyone_in_door_shove != 0) {
                    if (nm::area_change_pending() == 0) {
                        s32 half_80151eec = nm::door_shove_fade_delay();
                        if (half_80151eec == 0) {
                            native::wr_reset_all_rumble(1);
                            native::ui_fade_in_overlay_quad(0, 0, 0, 0x20);
                        } else {
                            nm::door_shove_fade_delay() = (u16)(half_80151eec - 1);
                        }
                    } else {
                        check_area_change = false;
                        do_area_change = true;
                    }
                }
                if (check_area_change && (nm::area_change_pending() != 0)) {
                    do_area_change = true;
                }
                if (do_area_change) {
                    s32 fade_in_overlay_quad_result = native::ui_fade_in_overlay_quad(0, 0, 0, 0x30);
                    if (fade_in_overlay_quad_result == 0) {
                        s32 restart_flag = nm::match_restart();
                        (void)restart_flag;
                        nm::area_change_fading() = 1;
                        nm::area_change_pending() = 0;
                        native::awa_free_pause_menu();
                        native::wr_free_match_scene();
                        native::maf_free_hand_meshes();
                        nm::match_area_changed() = 1;
                        native::hooks_match_memory_setup(1);
                        native::maf_load_hand_meshes(0);
                        native::cfg_set_up_match_area(nm::area_change_target());
                        native::maf_set_up_pause_menu();
                        nm::match_area_changed() = 0;
                        nm::door_shove_fade_delay() = 0x12U;
                        native::wr_reset_all_rumble(1);
                    }
                } else if (nm::area_change_fading() != 0) {
                    nm::area_change_fading() = (s16)nm_arg<s32>(native::ui_fade_out_overlay_quad(0, 0, 0, 0x20));
                }

                if (nm::match_done() == 0) {
                    native::hooks_match_step();
                }
            }

            if (!(nm::match_flags() & 0x08000000)) {
                s32 player = nm::match_pause_requester();
                s32 run_pause_menu_result = native::gcf_run_pause_menu(player);
                nm::match_paused() = (s16)run_pause_menu_result;
                s32 run_pause_menu_result_2 = (s32)(s16)run_pause_menu_result;
                if (run_pause_menu_result_2 >= 2) {
                    if (run_pause_menu_result_2 != 2) {
                        if (run_pause_menu_result_2 == 3) {
                            nm::match_restart() = 1;
                        } else if (run_pause_menu_result_2 == 5) {
                            nm::match_quit() = 1;
                        }
                        nm::match_leave_frames() = 0x3C;
                    }
                    nm::match_pause_requester() = 0;
                }
            }

            s32 match_leave_frames = nm::match_leave_frames();
            bool skip_to_stop_sounds = false;
            if (match_leave_frames != 0) {
                if (match_leave_frames >= 2) {
                    nm::match_leave_frames() = (s16)(match_leave_frames - 1);
                } else {
                    s32 match_fade_flags = nm::match_fade_flags();
                    nm::match_base_song() = 0U;
                    nm::match_music_song() = 0U;
                    nm::match_fade_flags() = (u8)(match_fade_flags | 0x80);
                    native::sls_stop_all_sounds_over(1, 0x3C);
                }
            } else if (!(nm::match_flags() & 0x08000000)) {
                s32 half_80151ede = nm::match_pause_requester();
                if (half_80151ede == 0) {
                    if ((nm::match_fading_in() == 0) && !(nm::match_fade_flags() & 0x80) && (nm::hud_count_message_pending() == 0)) {
                        s32 any_wrestler_changing_area = native::wrs_any_wrestler_changing_area();
                        if (any_wrestler_changing_area == 0) {
                            u32 k = 0;
                            if (!(nm::match_flags() & 0x02000000)) {
                                s32 hud_player_count_s8_2 = nm::ref<s8>(nm::addr::hud_player_count);
                                if (hud_player_count_s8_2 != 0) {
                                    s32 hud_player_pads_s16 = nm::ref<s16>(nm::addr::hud_player_pads);
                                    s32 offset = 0;
                                    do {
                                        if (((hud_player_pads_s16 >> (k & 31)) & 1) && (*P<u16>(nm::addr::controller_pressed + (u32)offset) & 0x1000)) {
                                            nm::match_pause_requester() = (s16)(k + 1U);
                                        }
                                        k += 1U;
                                        offset += 0xC;
                                    } while (k < (u32)hud_player_count_s8_2);
                                }
                            } else {
                                s32 offset_2 = 0;
                                do {
                                    k += 1U;
                                    if (*P<u16>(nm::addr::controller_pressed + (u32)offset_2) & 0xF03F) {
                                        nm::match_leave_frames() = 5;
                                    }
                                    offset_2 += 0xC;
                                } while (k < 4U);
                            }
                        }
                    }
                } else if (*P<u16>(nm::addr::controller_pressed + (u32)((half_80151ede - 1) * 0xC)) & 0x5000) {
                    nm::match_pause_requester() = 0;
                }
            } else {
                skip_to_stop_sounds = true;
            }

            if (skip_to_stop_sounds || (nm::match_flags() & 0x08000000)) {
                native::tfs_stop_tracked_sounds();
            } else {
                native::ringstage_match_frame((s32)nm::match_paused());
                if (nm::match_music_started() != 0) {
                    s32 song_fade_frames;
                    if (nm::result_up() != 0) {
                        if ((nm::animation_sound_events() != 0) && (native::sh_scene_word_bit_1_set() != 0)) {
                            nm::animation_sound_events() = 0;
                        }
                        if ((nm::match_quit() != 0) || (nm::match_leave_frames() != 0)) {
                            nm::match_music_song() = 0U;
                        } else {
                            s32 byte_80151ed4 = nm::match_winner_song_delay();
                            if (byte_80151ed4 > 0) {
                                nm::match_winner_song_delay() = (s8)(byte_80151ed4 - 1);
                            } else {
                                nm::match_music_song() = static_cast<u16>(native::media_winner_song());
                            }
                        }
                        song_fade_frames = 8;
                    } else {
                        u32 rumble_entrant_song_2 = (u32)native::aud_rumble_entrant_song();
                        nm::match_music_song() = (u16)rumble_entrant_song_2;
                        if (rumble_entrant_song_2 & 0x8000U) {
                            s32 half_80151eea = nm::rumble_entrant_song_frames();
                            if (half_80151eea < 0) {
                                nm::match_music_song() = nm::match_base_song();
                            } else {
                                u16 half_80151ee8 = nm::match_kept_entrant_song();
                                nm::rumble_entrant_song_frames() = (s16)(half_80151eea - 1);
                                nm::match_music_song() = half_80151ee8;
                            }
                            song_fade_frames = 0x1E;
                        } else {
                            nm::rumble_entrant_song_frames() = 0x12C;
                            song_fade_frames = 8;
                            nm::match_kept_entrant_song() = (u16)rumble_entrant_song_2;
                        }
                    }
                    nm::match_song_fade_frames() = (s8)song_fade_frames;
                    native::media_play_song((s32)nm::ref<s16>(nm::addr::match_music_song), (s32)nm::match_song_fade_frames(), -0x80);
                } else if (nm::hud_count_message_pending() == 0) {
                    u16 half_80151ed8 = nm::match_base_song();
                    nm::match_music_started() = 1;
                    nm::match_music_song() = half_80151ed8;
                }
            }
        } while (nm::match_done() == 0);
    }

    // Match over: stop sounds and music unless the match is being chained into another.
    if (!(nm::match_flags() & 0x08000000)) {
        if ((nm::match_quit() == 0) && (nm::match_leave_frames() != 0)) {
            nm::match_result_bits() = 0;
        }
        native::tfs_stop_tracked_sounds();
        if (nm::ref<s16>(nm::addr::match_music_song) < 0x16) {
            native::media_play_song(0, 0, 0);
            native::sls_stop_all_sounds_over(3, 2);
        }
    }

    if (nm::match_flags() & 0x02000000) {
        native::sls_stop_all_sounds_over(3, 4);
        native::misc_wait_for_graphics_thread();
    }

    // Stop rumble, let a few frames drain, then free all match resources.
    native::wr_reset_all_rumble(1);
    u32 drain_frame = 0;
    do {
        native::ctrl_update_state(0);
        drain_frame += 1U;
        native::misc_wait_for_graphics_thread();
    } while (drain_frame < 3U);

    native::wr_free_match_memory();
    native::awa_free_pause_menu();
    native::wr_free_match_scene();
    native::maf_free_hand_meshes();
}

// func_800E5EB8 (wrestler_state_1_standing)
// Wrestler state 1 (standing / free movement). Handles match-start and fade situations,
// retargeting, eliminated or illegal tag men, entering and leaving the ring, rest recovery and
// walking by stick, and finally tests every button action available from a neutral stance.
void gce_wrestler_state_1_standing(P<void> step, s32 arg2, s32 arg3) {
    const s32 wrestler_count = nm_slot_count();

    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 match_fade_flags = nm::match_fade_flags();
    s32 flags_8a = nm::view::WrestlerView(his_record).flags_8a();
    s32 new_flags_8a = flags_8a | 0x100;
    nm::view::WrestlerView(his_record).flags_8a() = (u16)new_flags_8a;

    // During the match fade: only turn and walk, no actions.
    if (match_fade_flags & 0x40) {
        s32 his_record_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 match_flags = nm::view::WrestlerView(his_record_2).match_flags();
        if ((match_flags & 4) != 0) {
            s32 area_bits = nm::view::WrestlerView(his_record_2).area_bits();
            s32 area_bits_bit1 = area_bits & 2;
            if (area_bits_bit1 != 0) {
                s32 zone_index = nm::view::WrestlerView(his_record_2).zone_index();
                s32 new_nearest_wall = *P<s32>(nm::addr::standing_zone_nearest_walls + (u32)(zone_index * 4));
                nm::view::WrestlerView(P<void>(his_record_2)).nearest_wall() = P<void>(new_nearest_wall);                native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x6F);
            } else {
                native::wh_change_state(his_record_2, 0x1B);
            }
        } else {
            s32 area_bits_2 = nm::view::WrestlerView(his_record_2).area_bits();
            s32 turnable_area = area_bits_2 & 0x3C5;
            if ((area_bits_2 & 0x3C7) != 0) {
                if (turnable_area != 0) {
                    s32 target_angle = nm::view::WrestlerView(his_record_2).travel_angle();
                    native::pmc_turn_toward(his_record_2, target_angle, 0x155, 0x200);
                }
                native::gla_walk_by_stick((s32)step.a, 0, 2);
            } else {
                native::wh_change_state(his_record_2, 0xC7);
            }
        }
        return;
    }

    s32 wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 match_flags_2 = nm::view::WrestlerView(wrestler).match_flags();
    s32 new_match_flags = match_flags_2 | 2;
    if ((match_flags_2 & 1) != 0) {
        nm::view::WrestlerView(wrestler).match_flags() = (u16)new_match_flags;
        wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    }

    // Pick a new target if the current one is no longer valid.
    s32 turned_to_nearest = native::nm_teams_retarget(wrestler, (s32)nm::view::StepContextView(step).controls_pressed(), arg2, arg3);

    if (turned_to_nearest != 0) {
        return;
    }

    bool do_block_17 = false;
    bool do_block_36 = false;
    bool do_block_37 = false;

    s32 his_record_16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 is_eliminated = (s32)nm::view::WrestlerView(his_record_16).match_flags() & 1;
    // Eliminated men drop what they hold and leave (unless currently in a Rumble frustrated revenge return).
    if (is_eliminated != 0 &&
        !native::logic_rr_revenge_may_enter(static_cast<s32>(nm::view::WrestlerView(his_record_16).slot()))) {
        s32 his_record_half_82 = nm::view::WrestlerView(his_record_16).area_bits();
        s32 his_record_half_82_bit1 = his_record_half_82 & 2;
        if ((his_record_half_82 & 1) != 0) {
            native::cfg_release_held_object(his_record_16, 0);
            native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x96);
        } else {
            if (his_record_half_82_bit1 == 0) {
                do_block_17 = true;
            } else {
                do_block_36 = true;
            }
        }
    } else {
        do_block_17 = true;
    }

    if (do_block_17) {
        bool do_block_29 = false;
        s32 his_record_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 run_in_bits = nm::view::WrestlerView(his_record_3).run_in_bits();
        s32 run_in_bits_bit4 = run_in_bits & 0x10;
        s32 i = 0;
        if (run_in_bits_bit4 != 0) {
            nm::view::WrestlerView(his_record_3).run_in_bits() = (u8)(run_in_bits & 0xEF);
            s32 his_record_4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
            s32 slot = nm::view::WrestlerView(his_record_4).slot();
            s32 more_wrestlers = 0;
            for (;;) {
                bool advance = false;
                if (i != slot) {
                    auto other = wrestlers[i];
                    s32 other_area_bits = other.area_bits();
                    more_wrestlers = i < wrestler_count;
                    if ((other_area_bits & 4) != 0) {
                        s32 other_match_flags = other.match_flags();
                        more_wrestlers = i < wrestler_count;
                        if ((other_match_flags & 1) != 0) {
                            s32 other_run_in_bits = other.run_in_bits();
                            more_wrestlers = i < wrestler_count;
                            if ((other_run_in_bits & 1) == 0) {
                                s32 other_state = other.state();
                                more_wrestlers = i < wrestler_count;
                                if (other_state != 0xA3) {
                                    advance = true;
                                }
                            }
                        }
                    }
                    if (!advance) {
                    }
                } else {
                    advance = true;
                }
                if (advance) {
                    i += 1;
                    s32 has_next_slot = i < wrestler_count;
                    if (has_next_slot != 0) {
                        continue;
                    }
                    more_wrestlers = i < wrestler_count;
                }
                break;
            }
            if (more_wrestlers == 0) {
                s32 his_record_5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 match_flags_3 = nm::view::WrestlerView(his_record_5).match_flags();
                s32 new_match_flags_2 = match_flags_3 | 0x100;
                nm::view::WrestlerView(his_record_5).match_flags() = (u16)new_match_flags_2;
                native::aud_play_menu_sound(1);
            } else {
                do_block_29 = true;
            }
        } else {
            do_block_29 = true;
        }

        if (do_block_29) {
            s32 tag_man_must_return_result = native::wrs_tag_man_must_return(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a));
            if (tag_man_must_return_result != 0) {
                native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x92);
            } else {
                s32 his_record_6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 control_flags = nm::view::WrestlerView(his_record_6).control_flags();
                s32 control_flags_low_2_bits = control_flags & 3;
                if ((control_flags_low_2_bits != 0) && (native::gcf_may_enter_ring(his_record_6) == 0)) {
                    his_record_16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    s32 his_record_half_82_2 = nm::view::WrestlerView(his_record_16).area_bits();
                    s32 his_record_half_82_bit1_2 = his_record_half_82_2 & 2;
                    if ((his_record_half_82_2 & 1) != 0) {
                        native::wh_change_state(his_record_16, 0xA4);
                    } else {
                        if (his_record_half_82_bit1_2 != 0) {
                            do_block_36 = true;
                        } else {
                            do_block_37 = true;
                        }
                    }
                } else {
                    do_block_37 = true;
                }
            }
        }
    }

    // Zone changes and tag men who must get back to their corner.
    if (do_block_36) {
        s32 zone_wall_off = nm::view::WrestlerView(his_record_16).zone_index() * 4;
        s32 zone_wall = *P<s32>(nm::addr::standing_zone_nearest_walls + (u32)zone_wall_off);
        nm::view::WrestlerView(P<void>(his_record_16)).nearest_wall() = P<void>(zone_wall);        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x6E);
    } else if (do_block_37) {
        s32 his_record_7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 run_in_bits_2 = nm::view::WrestlerView(his_record_7).run_in_bits();
        if ((run_in_bits_2 & 1) != 0) {
            nm::view::StepContextView(step).controls_held() = 0U;
            nm::view::StepContextView(step).controls_pressed() = 0U;
            nm::view::StepContextView(step).taunt_input() = 0;
        }
        s32 match_rules_bit10 = nm::match_rules() & 0x400;
        if (match_rules_bit10 != 0) {
            s32 his_record_8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 area_bits_3 = nm::view::WrestlerView(his_record_8).area_bits();
            if ((area_bits_3 & 4) != 0) {
                s32 match_flags_4 = nm::view::WrestlerView(his_record_8).match_flags();
                if ((match_flags_4 & 1) == 0) {
                    s32 flags_80 = nm::view::WrestlerView(his_record_8).flags_80();
                    nm::view::WrestlerView(his_record_8).flags_80() = (u16)(flags_80 | 1);
                    s32 his_record_9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    s32 match_flags_5 = nm::view::WrestlerView(his_record_9).match_flags();
                    nm::view::WrestlerView(his_record_9).match_flags() = (u16)(match_flags_5 | 0x10);
                    nm::view::StepContextView(step).controls_held() = 0U;
                    nm::view::StepContextView(step).controls_pressed() = 0U;
                    nm::view::StepContextView(step).taunt_input() = 0;
                }
            }
        }
        s32 his_record_10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_10).recovery_level() = 0;
        s32 his_record_11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_11).unknown_b8() = 0;
        s32 his_record_12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_12).last_hopped() = -1;
        s32 his_record_13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_13).unknown_bc() = -1;

        s32 wrestler_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 area_bits_4 = nm::view::WrestlerView(wrestler_2).area_bits();
        s32 can_turn_area = area_bits_4 & 0x3E5;
        if (can_turn_area != 0) {
            s32 target_angle_2 = nm::view::WrestlerView(wrestler_2).travel_angle();
            native::pmc_turn_toward(wrestler_2, target_angle_2, 0x155, 0x200);
            wrestler_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        // Normal case: recover, update the spirit meter, walk by stick, then try each action in turn.
        native::qcs_tick_rest_recovery(wrestler_2, 1);
        native::gea_update_spirit_meter(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 1);
        native::phys_mark_tag_man_apron_bits(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        s32 controls_held = nm::view::StepContextView(step).controls_held();
        s32 new_apron_stick_bits = native::gla_walk_by_stick((s32)step.a, controls_held, 2);
        s32 his_record_14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_14).apron_stick_bits() = (u16)new_apron_stick_bits;
        s32 try_turn_apron_corner_result = native::ama_try_turn_apron_corner((s32)step.a);
        s32 his_record_15 = 0;
        u32 his_record_half_98 = 0;
        if ((try_turn_apron_corner_result == 0) &&
            (!native::hiac_try_roof_hole_descent_from_step(step.a)) &&
            ((his_record_15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a),
              his_record_half_98 = nm::view::WrestlerView(his_record_15).apron_stick_bits(),
              (his_record_half_98 == 0U)) ||
             ((native::gam_try_climb_turnbuckle((s32)step.a) == 0) &&
              (native::gam_try_a_at_ropes((s32)step.a) == 0) &&
              (native::gce_try_c_up_at_ropes((s32)step.a) == 0) &&
              (native::gam_try_object_wall_action((s32)step.a) == 0) &&
              (native::ama_try_c_left_at_object_wall((s32)step.a) == 0) &&
              (native::tfs_try_climb_cage_from_ring((s32)step.a) == 0))) &&
            (!native::hiac_try_roof_dive_from_step(step.a)) &&
            (native::ssd_try_c_down_run((s32)step.a) == 0) &&
            (native::gea_try_r_button_action((s32)step.a) == 0) &&
            (native::sls_try_a_button_action((s32)step.a) == 0) &&
            (native::glc_try_b_strike((s32)step.a) == 0) &&
            (native::gwm_try_l_button_action((s32)step.a) == 0) &&
            (native::gce_try_c_left_action((s32)step.a) == 0) &&
            (native::wh_try_c_up_tag((s32)step.a) == 0) &&
            (native::ssd_try_mount_ladder((s32)step.a) == 0)) {
            // Native In-Crowd Fighting: standing right in front of an open barricade facing it + tapping C-Up (neutral stick).
            bool vaulted_barricade = false;
            if ((nm::view::StepContextView(step).controls_pressed() & 8u) != 0 && native::arena_crowd_brawl_active()) {
                const u32 hr_bar = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                const auto wv_bar = nm::view::WrestlerView(hr_bar);
                if ((wv_bar.area_bits() & 4u) != 0 && (wv_bar.area_bits() & 1u) == 0) {
                    const nm::Vec3f fwd = native::math_vector_from_angle_native(wv_bar.facing(), 1.0f);
                    u32 bar_wall = 0u;
                    bool found_bar = native::arena_find_nearby_vault_barricade(wv_bar.x(), wv_bar.z(), fwd.x, fwd.z, 54.0f, &bar_wall, nullptr, nullptr);
                    if (!found_bar) {
                        const u16 held_d = static_cast<u16>(nm::view::StepContextView(step).controls_held());
                        f32 sx_d = ((held_d & 0x100u) ? 1.0f : 0.0f) - ((held_d & 0x200u) ? 1.0f : 0.0f);
                        f32 sz_d = ((held_d & 0x800u) ? 1.0f : 0.0f) - ((held_d & 0x400u) ? 1.0f : 0.0f);
                        if (sx_d != 0.0f || sz_d != 0.0f) {
                            const f32 dl = std::sqrt(sx_d * sx_d + sz_d * sz_d);
                            found_bar = native::arena_find_nearby_vault_barricade(wv_bar.x(), wv_bar.z(), sx_d / dl, sz_d / dl, 54.0f, &bar_wall, nullptr, nullptr);
                        }
                    }
                    if (found_bar) {
                        vaulted_barricade = native::crowd_try_start_barricade_vault(step, bar_wall);
                    }
                }
            }
            if (!vaulted_barricade) {
                native::awa_try_taunt(P<void>((s32)step.a));
            }
        }
    }
}

// func_80107A64 (ai_plan_77_81_lift_then_strike)
// Computer-player plans 77-81 (pick the opponent up, then attack): approaches the downed man,
// lifts him, lines up by distance and facing, and chooses the follow-up, dropping the plan when
// the situation changes.
void gce_ai_plan_77_81_lift_then_strike(void) {
    auto advance_plan_step = [&](s32 ai_rec) {
        s32 next_step = nm::view::AiRecordView(ai_rec).plan_step() + 1;
        nm::view::AiRecordView(ai_rec).plan_step() = next_step;
    };

    auto set_plan_step_3 = [&]() {
        s32 ai_rec = nm::ref<s32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ai_rec).plan_step() = 3;
    };

    s32 ai_record_2 = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_record_2).plan_step());
    s32 plan_step_off = (s32)(plan_step * 4u);
    if (plan_step < 8u) {
        switch (plan_step) {
        // Step 0: check the starting situation and pick the variant.
        case 0: {
            s32 ai_record_4 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 plan = nm::view::AiRecordView(ai_record_4).plan();
            nm::view::AiRecordView(ai_record_4).follow_up_plan() = 0;
            u32 plan_rel = (u32)(plan - 0x4D);
            s32 plan_rel_off = (s32)(plan_rel * 4u);
            if (plan_rel < 5u) {
                switch (plan) {
                case 0x4D: {
                    s32 ai_record_6 = nm::ref<s32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(ai_record_6).plan_step() = 4;
                    break;
                }
                case 0x4E:
                case 0x50: {
                    s32 wrestler_3 = nm::ref<s32>(nm::addr::ai_target_now);
                    s32 flags_8a_bit0 = (s32)nm::view::WrestlerView(wrestler_3).flags_8a() & 1;
                    if (flags_8a_bit0 != 0) {
                        s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
                        u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_record_10).plan_step());
                        nm::view::AiRecordView(ai_record_10).buttons_held() = 2u;
                        nm::view::AiRecordView(ai_record_10).plan_step() = (s32)(cur_step + 1u);
                    } else {
                        set_plan_step_3();
                    }
                    break;
                }
                case 0x4F:
                case 0x51: {
                    s32 wrestler = nm::ref<s32>(nm::addr::ai_target_now);
                    s32 flags_8a_bit0_2 = (s32)nm::view::WrestlerView(wrestler).flags_8a() & 1;
                    if (flags_8a_bit0_2 != 0) {
                        set_plan_step_3();
                    } else {
                        s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
                        u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_record_10).plan_step());
                        nm::view::AiRecordView(ai_record_10).buttons_held() = 2;
                        nm::view::AiRecordView(ai_record_10).plan_step() = (s32)(cur_step + 1u);
                    }
                    break;
                }
                }
            } else {
            }
            break;
        }
        case 1: {
            s32 ai_record_9 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_situation = nm::view::AiRecordView(ai_record_9).own_situation();
            if (own_situation != 0x35) {
                native::ai_set_plan(0);
            } else {
                advance_plan_step(ai_record_9);
            }
            break;
        }
        case 2: {
            s32 ai_record_9 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_situation_2 = nm::view::AiRecordView(ai_record_9).own_situation();
            s32 own_situation_below_48 = own_situation_2 < 0x30;
            if (own_situation_2 != 0x2F) {
                if (own_situation_below_48 != 0) {
                    if (own_situation_2 != 1) {
                        native::ai_set_plan(0);
                    } else {
                        advance_plan_step(ai_record_9);
                    }
                } else {
                    if (own_situation_2 != 0x35) {
                        native::ai_set_plan(0);
                    }
                }
            } else {
            }
            break;
        }
        // Steps 3-5: move into position, checking distance and angle to the target.
        case 3: {
            s32 wrestler_2 = nm::ref<s32>(nm::addr::ai_target_now);
            s32 flags_80 = nm::view::WrestlerView(wrestler_2).flags_80();
            s32 flags_80_bit3 = flags_80 & 8;
            if (flags_80_bit3 != 0) {
                s32 ai_record_9 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 plan_2 = nm::view::AiRecordView(ai_record_9).plan();
                s32 plan_below_78 = plan_2 < 0x4E;
                s32 plan_below_80 = plan_2 < 0x50;
                if (plan_below_78 == 0) {
                    s32 plan_below_82 = plan_2 < 0x52;
                    if (plan_below_80 == 0) {
                        s32 flags_80_bit4 = flags_80 & 0x10;
                        if (plan_below_82 != 0) {
                            if (flags_80_bit4 == 0) {
                                nm::view::AiRecordView(ai_record_9).follow_up_plan() = (s16)plan_2;
                                native::ai_set_plan(0x14);
                            } else {
                                advance_plan_step(ai_record_9);
                            }
                        } else {
                        }
                    } else {
                        advance_plan_step(ai_record_9);
                    }
                } else {
                }
            } else {
                native::ai_set_plan(0);
            }
            break;
        }
        case 4: {
            s32 dir_octant = native::sh_direction_to((s32)nm::addr::ai_target_x, (s32)nm::addr::ai_own_x);
            f32 x = nm::ai_own_x();
            f32 z = nm::ai_own_z();
            f32 len = native::math_length_xz(x, z);
            if (nm::ref<f64>(nm::addr::gallery_turn_delay) < (f64)len) {
                f32 x_2 = nm::ai_own_x();
                f32 z_2 = nm::ai_own_z();
                s32 ang = native::math_angle_of_vector(x_2, z_2);
                s32 oct = native::math_angle_octant(ang);
                s32 a = *P<s32>(nm::addr::whip_side_angles + (u32)(oct * 4));
                s32 dir_angle_off = dir_octant * 4;
                s32 b = *P<s32>(nm::addr::whip_side_angles + (u32)dir_angle_off);
                s32 diff = native::math_angle_difference(a, b);
                s32 magnitude = native::math_iabs(diff) < 0x300;
                if (magnitude != 0) {
                    s32 roll_won = native::core_chance_in_1000(0x1F4) == 0;
                    s32 step_delta = ((-roll_won) & ~1) | 2;
                    dir_octant = (dir_octant + step_delta) & 7;
                }
            }
            s32 ai_record_8 = nm::ref<s32>(nm::addr::ai_record_now);
            u16 new_built_buttons = *P<u16>(nm::addr::direction_stick_bits + (u32)(dir_octant * 2));
            s32 plan_step_3 = nm::view::AiRecordView(ai_record_8).plan_step();
            nm::view::AiRecordView(ai_record_8).built_buttons() = new_built_buttons;
            s32 new_plan_step_2 = plan_step_3 + 1;
            nm::view::AiRecordView(ai_record_8).plan_step() = new_plan_step_2;
            break;
        }
        case 5: {
            P<void> wrestler_4 = nm::ai_wrestler_now();
            s32 state = nm::view::WrestlerView(wrestler_4).state();
            if (state == 1) {
                s32 ai_record_5 = nm::ref<s32>(nm::addr::ai_record_now);
                f32 reach_distance = nm::view::AiRecordView(ai_record_5).reach_distance();
                f64 double_80150478 = nm::ref<f64>(nm::addr::gallery_item_slots);
                f32 target_dist = nm::view::AiRecordView(ai_record_5).target_distance();
                if (((f64)reach_distance + double_80150478) < (f64)target_dist) {
                    u32 ps4 = static_cast<u32>(nm::view::AiRecordView(ai_record_5).plan_step());
                    nm::view::AiRecordView(ai_record_5).plan_step() = ps4 + 1u;
                } else {
                    s32 apron_stick_bits = nm::view::WrestlerView(wrestler_4).apron_stick_bits();
                    if (apron_stick_bits == 0) {
                        u16 built_buttons = nm::view::AiRecordView(ai_record_5).built_buttons();
                        nm::view::AiRecordView(ai_record_5).buttons_held() = built_buttons;
                    } else {
                        native::ai_set_plan(0);
                    }
                }
            } else {
                native::ai_set_plan(0);
            }
            s32 ai_record_3 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 target_situation = nm::view::AiRecordView(ai_record_3).target_situation();
            if (target_situation != 0xF) {
                native::ai_set_plan(0);
            }
            break;
        }
        // Steps 6-7: perform the attack and finish.
        case 6: {
            s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
            u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_record_10).plan_step());
            nm::view::AiRecordView(ai_record_10).buttons_held() = 4;
            nm::view::AiRecordView(ai_record_10).plan_step() = (s32)(cur_step + 1u);
            break;
        }
        case 7: {
            s32 ai_record = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_situation_3 = nm::view::AiRecordView(ai_record).own_situation();
            s32 own_situation_below_5 = own_situation_3 < 5;
            if (own_situation_3 != 4) {
                if (own_situation_below_5 != 0) {
                    if (own_situation_3 != 2) {
                        native::ai_set_plan(0);
                    } else {
                        f32 ai_target_distance = nm::view::AiRecordView(ai_record).target_distance();
                        f32 reach_distance_2 = nm::view::AiRecordView(ai_record).reach_distance();
                        if (ai_target_distance < reach_distance_2) {
                            nm::view::AiRecordView(ai_record).buttons_pressed() = 0x4000;
                            nm::view::AiRecordView(ai_record).buttons_held() = 0x4000;
                        }
                    }
                } else {
                    if (own_situation_3 != 0xA) {
                        native::ai_set_plan(0);
                    }
                }
            } else {
                native::ai_set_plan(0x77);
            }
            break;
        }
        }
    } else {
    }
}

// func_80123BD4 (wrestler_state_40_97_98_strike_lying_man)
// Wrestler states 40/97/98 (striking a man on the ground, with or without a weapon). Phase 0
// chooses the strike and starts it, phase 1 finds the target and applies the hit (weapon hits
// play the object's sound and may draw a disqualification), phase 2 follows through.
void gce_wrestler_state_40_97_98_strike_lying_man(P<void> step) {
    P<void> his_record = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(his_record).phase();
    bool run_phase_2 = false;

    // Phase 1: look for a strike target and apply the hit.
    if (phase == 1) {
        s32 slot_2 = nm::view::StepContextView(step).slot();
        P<void> his_record_9 = nm::view::StepContextView(step).his_record();
        s32 scene_word = nm::scene_word();
        s32 slot_replay_bit = *P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot_2 * 4));
        s32 state_3 = nm::view::WrestlerView(his_record_9).state();
        s32 replay_clear_mask = ~slot_replay_bit;
        s32 new_scene_word = scene_word & replay_clear_mask;
        nm::scene_word() = new_scene_word;

        s32 kind = 2;
        if (state_3 == 0x28) {
            kind = 4;
        }
        s32 strike_target = native::gla_find_strike_target(P<void>((s32)his_record_9.a), 0, kind);
        s32 strike_target_2 = strike_target * 8;
        if (strike_target != -1) {
            P<void> his_record_10 = nm::view::StepContextView(step).his_record();
            auto strike_wrestler = nm::view::WrestlerView(nm::addr::wrestler_records)[strike_target];
            s32 wrestler = (s32)strike_wrestler.addr();
            native::wh_copy_move_to_other((s32)his_record_10.a, wrestler);

            P<void> his_record_11 = nm::view::StepContextView(step).his_record();
            s32 his_state = nm::view::WrestlerView(his_record_11).state();
            s32 hit_stat_kind = 0;
            if (his_state == 0x28) {
                s32 slot_3 = nm::view::WrestlerView(his_record_11).slot();
                s32 ladder = nm::view::WrestlerView(his_record_11).ladder();
                native::wr_play_object_sound(slot_3, ladder, 0);
                hit_stat_kind = 2;
                P<void> cur_his = nm::view::StepContextView(step).his_record();
                native::wr_call_weapon_disqualification((s32)cur_his.a, wrestler);
            }
            P<void> his_record_12 = nm::view::StepContextView(step).his_record();
            s32 target_record_4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            game::count_hit_stat_native(nm_arg<P<void>>((s32)his_record_12.a), nm_arg<P<void>>(target_record_4), nm_arg<u32>(hit_stat_kind));

            s32 slot_4 = nm::view::StepContextView(step).slot();
            strike_wrestler.link_slot() = slot_4;
            s32 slot_5 = nm::view::StepContextView(step).slot();
            strike_wrestler.target_slot() = slot_5;
            native::wh_change_state((s32)strike_wrestler.addr(), 0x63);

            P<void> cur_his = nm::view::StepContextView(step).his_record();
            s32 anim_param = nm::view::WrestlerView(cur_his).anim_param();
            s32 anim_frame = nm::view::WrestlerView(cur_his).anim_frame();
            s32 diff = anim_param - anim_frame;
            s32 down_timer_penalty = (diff < 0x1E) ? (0x1E - diff) : 0;
            s32 target_record_5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 target_down_timer_2 = (s32)static_cast<u16>(nm::view::WrestlerView(target_record_5).down_timer()) - down_timer_penalty;
            nm::view::WrestlerView(target_record_5).down_timer() = (u16)target_down_timer_2;

            P<void> cur_his_2 = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(cur_his_2).timed_flag() = 0;

            P<void> his_record_15 = nm::view::StepContextView(step).his_record();
            s32 next_phase = nm::view::WrestlerView(his_record_15).phase() + 1;
            nm::view::WrestlerView(his_record_15).phase() = next_phase;
        } else {
        }
        run_phase_2 = true;
    } else if (phase >= 2) {
        if (phase == 2) {
            run_phase_2 = true;
        }
    } else {
        // Phase 0: choose the strike (weapon kind decides the animation) and start it.
        if (phase == 0) {
            s32 state = nm::view::WrestlerView(his_record).state();
            bool weapon_running_strike = false;
            if (state == 0x62) {
                u32 held_flags = nm::view::WrestlerView(his_record).held_flags();
                s32 held_flags_bit0 = (s32)(held_flags & 1u);
                if (held_flags_bit0 != 0) {
                    weapon_running_strike = true;
                }
            }
            if (weapon_running_strike) {
                s32 weapon_kind = native::pmc_held_weapon_kind(P<void>((s32)his_record.a));
                P<void> his_record_2 = nm::view::StepContextView(step).his_record();
                native::ama_start_animation((s32)his_record_2.a, (weapon_kind * 5) + 0x30CE, 3);
                P<void> cur_his = nm::view::StepContextView(step).his_record();
                native::wrs_set_current_move((s32)cur_his.a, 0x68);
            } else {
                P<void> his_record_3 = nm::view::StepContextView(step).his_record();
                s32 state_2 = nm::view::WrestlerView(his_record_3).state();
                if (state_2 == 0x28) {
                    s32 weapon_kind_2 = native::pmc_held_weapon_kind(P<void>((s32)his_record_3.a));
                    P<void> his_record_4 = nm::view::StepContextView(step).his_record();
                    native::ama_start_animation((s32)his_record_4.a, (weapon_kind_2 * 5) + 0x30CD, 3);
                    P<void> cur_his = nm::view::StepContextView(step).his_record();
                    native::wrs_set_current_move((s32)cur_his.a, 0x6E);
                } else {
                    u32 move_table_addr = nm::addr::lying_strike_moveset_entries;
                    if (state_2 == 0x62) {
                        move_table_addr = nm::addr::running_lying_strike_entries;
                    }
                    s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    s32 target_flags_80 = nm::view::WrestlerView(target_record).flags_80();
                    if ((target_flags_80 & 0x10) != 0) {
                        u16 sc = nm::view::WrestlerView(his_record_3).state_counter();
                        move_table_addr += 4u;
                        nm::view::WrestlerView(his_record_3).state_counter() = (u16)(sc | 1u);
                    }
                    s32 target_record_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    s32 target_flags_8a_bit0 = (s32)nm::view::WrestlerView(target_record_2).flags_8a() & 1;
                    if (target_flags_8a_bit0 != 0) {
                        move_table_addr += 2u;
                    }
                    P<void> his_record_5 = nm::view::StepContextView(step).his_record();
                    s32 slot = nm::view::StepContextView(step).slot();
                    s32 move_slot = *P<s16>(move_table_addr);
                    native::gameplay_wrestler_set_move((s32)his_record_5.a, slot, move_slot);
                    P<void> cur_his = nm::view::StepContextView(step).his_record();
                    s32 file = native::movex_anim((s32)cur_his.a, 0);
                    P<void> his_record_6 = nm::view::StepContextView(step).his_record();
                    native::ama_start_animation((s32)his_record_6.a, file, 3);
                }
            }
            P<void> his_record_7 = nm::view::StepContextView(step).his_record();
            s32 target_record_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 win_end = nm::view::WrestlerView(his_record_7).window_end_frame();
            u16 target_down = static_cast<u16>(nm::view::WrestlerView(target_record_3).down_timer());
            nm::view::WrestlerView(target_record_3).down_timer() = (u16)(target_down + win_end);

            P<void> his_record_8 = nm::view::StepContextView(step).his_record();
            s32 new_phase = nm::view::WrestlerView(his_record_8).phase() + 1;
            nm::view::WrestlerView(his_record_8).phase() = new_phase;
        }
    }

    // Phase 2: stop on contact, stay out of walls and wait for the animation to end.
    if (run_phase_2) {
        P<void> his_record_16 = nm::view::StepContextView(step).his_record();
        s32 probe_contact = native::pmc_probe_contact_moved_by((s32)his_record_16.a, 0, -1);
        if (probe_contact != -1) {
            bool fallback_touch = true;
            if (probe_contact < 0x64) {
                s32 flags_80_bit3 = (s32)nm::view::WrestlerView(nm::addr::wrestler_records)[probe_contact].flags_80() & 8;
                if (flags_80_bit3 != 0) {
                    fallback_touch = false;
                    P<void> wrestler_2 = nm::view::StepContextView(step).his_record();
                    s32 cur_frame = nm::view::WrestlerView(wrestler_2).anim_frame();
                    s32 win_end = nm::view::WrestlerView(wrestler_2).window_end_frame();
                    s32 before_end = cur_frame < win_end;
                    if (before_end != 0) {
                        s32 sc_bit0 = (s32)nm::view::WrestlerView(wrestler_2).state_counter() & 1;
                        if (sc_bit0 != 0) {
                            native::wh_find_touching_wrestler((s32)wrestler_2.a, 0x40800000);
                        }
                    } else {
                        native::wh_find_touching_wrestler((s32)wrestler_2.a, 0x41000000);
                    }
                }
            }
            if (fallback_touch) {
                P<void> his_record_17 = nm::view::StepContextView(step).his_record();
                s32 new_flags = (s32)nm::view::WrestlerView(his_record_17).flags_8a() | 0x6000;
                nm::view::WrestlerView(his_record_17).flags_8a() = (u16)new_flags;
                P<void> wrestler_2 = nm::view::StepContextView(step).his_record();
                native::wh_find_touching_wrestler((s32)wrestler_2.a, 0x40800000);
            }
        } else {
            P<void> wrestler_2 = nm::view::StepContextView(step).his_record();
            s32 anim_frame_3 = nm::view::WrestlerView(wrestler_2).anim_frame();
            s32 win_end = nm::view::WrestlerView(wrestler_2).window_end_frame();
            s32 past_end = win_end < anim_frame_3;
            if (past_end != 0) {
                native::wh_find_touching_wrestler((s32)wrestler_2.a, 0x41000000);
            }
        }
        P<void> his_record_18 = nm::view::StepContextView(step).his_record();
        s32 final_flags = (s32)nm::view::WrestlerView(his_record_18).flags_8a() | 0x6000;
        nm::view::WrestlerView(his_record_18).flags_8a() = (u16)final_flags;
        P<void> cur_his = nm::view::StepContextView(step).his_record();
        native::core_push_out_of_walls_striking((s32)cur_his.a);
        native::maf_on_animation_ending((s32)step.a, 0);
    }
}

// func_80133CC0 (wrestler_state_56_pull_up_lying_man)
// Wrestler state 56 (pulling a lying man up). Walks to the right spot beside him, turns, plays
// the pick-up with the man attached, and ends in the standing grapple or back in neutral if the
// man got away.
void gce_wrestler_state_56_pull_up_lying_man(P<void> step) {
    P<void> his_record = nm::view::StepContextView(step).his_record();
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    P<void> target_record = nm::view::StepContextView(step).target_record();

    auto start_anim_and_advance = [&](P<void> wrestler, s32 anim_file, s32 mode) {
        native::ama_start_animation((s32)wrestler.a, anim_file, mode);
        u32 cur_phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
        s32 next_phase = (s32)(cur_phase + 1u);
        nm::view::WrestlerView(his_record).phase() = (u32)next_phase;
    };

    s32 phase_off = (s32)(phase * 4u);
    if (phase < 8u) {
        switch (phase) {
        // Phase 0: choose the movement animation.
        case 0: {
            u16 flags_80 = nm::view::WrestlerView(his_record).flags_80();
            u16 flags_8a = nm::view::WrestlerView(his_record).flags_8a();
            s32 new_flags_80 = (s32)flags_80 | 1;
            nm::view::WrestlerView(his_record).flags_80() = (u16)new_flags_80;
            nm::view::WrestlerView(his_record).flags_8a() = (u16)(flags_8a | 0x100u);
            s32 anim_file = native::cfg_pick_movement_file((s32)step.a, 0, 0);
            start_anim_and_advance(his_record, anim_file, 3);
            break;
        }
        // Phase 1: walk to the pick-up spot beside the man.
        case 1: {
            s32 target_facing = nm::view::WrestlerView(target_record).facing();
            s32 travel_angle = nm::view::WrestlerView(his_record).travel_angle();
            s32 angle_diff = native::math_angle_difference(target_facing, travel_angle);
            s32 delta = -0x400;
            f32 side_offset_x;
            s32 pull_row_idx;
            if (angle_diff < 0) {
                side_offset_x = -80.0f;
                delta = 0x400;
                pull_row_idx = 0;
            } else {
                side_offset_x = 80.0f;
                pull_row_idx = 1;
            }
            nm::Vec3f offset{side_offset_x, 0.0f, 0.0f};
            if ((nm::view::WrestlerView(target_record).flags_8a() & 1u) != 0u) {
                s32 bit4 = (s32)nm::view::WrestlerView(target_record).flags_80() & 0x10;
                pull_row_idx += 2;
                offset.z = (bit4 == 0) ? -9.0f : 9.0f;
            } else {
                s32 bit4 = (s32)nm::view::WrestlerView(target_record).flags_80() & 0x10;
                offset.z = (bit4 != 0) ? 0.0f : 9.0f;
            }
            s32 target_facing_2 = nm::view::WrestlerView(target_record).facing();
            nm::Vec3f origin = native::math_read_vec3((target_record + 0x120).a);
            nm::Vec3f spot{0.0f, nm::view::WrestlerView(his_record).y(), 0.0f};
            native::math_rotate_offset_xz_native(&origin, offset, target_facing_2, spot);
            native::maf_walk_toward_spot_vec(step, spot, 0);

            s32 target_facing_3 = nm::view::WrestlerView(target_record).facing();
            s32 new_wanted_facing = native::math_add_angles(target_facing_3, delta);
            nm::view::WrestlerView(his_record).wanted_facing() = new_wanted_facing;

            s32 row_base;
            s32 row_off;
            if ((nm::view::WrestlerView(target_record).flags_80() & 0x10u) != 0u) {
                row_base = (s32)nm::addr::pull_up_step_rows_flag_10;
                row_off = pull_row_idx * 6;
            } else {
                row_off = pull_row_idx * 0xA;
                row_base = (s32)nm::addr::pull_up_step_rows;
            }
            nm::view::WrestlerView(his_record).unknown_c4() = (s32)((u32)row_base + (u32)row_off);
            nm::view::WrestlerView(his_record).phase() = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
            [[fallthrough]];
        }
        // Phase 2: turn to face him.
        case 2: {
            u16 flags_80_2 = nm::view::WrestlerView(his_record).flags_80();
            u16 flags_8a_2 = nm::view::WrestlerView(his_record).flags_8a();
            s32 new_flags_80_2 = (s32)flags_80_2 | 1;
            nm::view::WrestlerView(his_record).flags_80() = (u16)new_flags_80_2;
            nm::view::WrestlerView(his_record).flags_8a() = (u16)(flags_8a_2 | 0x100u);

            P<void> his_record_2 = nm::view::StepContextView(step).his_record();
            P<void> points3 = his_record_2 + 0x264;
            native::misc_push_out_of_walls_with_points((s32)his_record.a, (s32)target_record.a, 0x40000000, (s32)points3.a, 2);

            s32 walk_res = native::maf_walk_toward_spot((s32)step.a, 0, 1);
            s32 target_angle = nm::view::WrestlerView(his_record).wanted_facing();
            s32 turn_res = native::pmc_turn_toward((s32)his_record.a, target_angle, 0x38, 0);
            if ((walk_res + turn_res) == 2) {
                if ((nm::view::WrestlerView(target_record).flags_80() & 0x10u) != 0u) {
                    u16 bf = nm::view::WrestlerView(his_record).break_flags();
                    nm::view::WrestlerView(his_record).phase() = 4u;
                    nm::view::WrestlerView(his_record).break_flags() = (u16)(bf | 8u);
                } else {
                    nm::view::WrestlerView(his_record).phase() = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
                }
                s32 c4_ptr = nm::view::WrestlerView(his_record).unknown_c4();
                s32 c4_next = c4_ptr + 2;
                nm::view::WrestlerView(his_record).unknown_c4() = c4_next;
                s32 file = *P<s16>(P<void>(c4_ptr));
                native::ama_start_animation((s32)his_record.a, file, 2);
                s32 new_bf = (s32)nm::view::WrestlerView(his_record).break_flags() | 1;
                nm::view::WrestlerView(his_record).break_flags() = (u16)new_bf;
            }
            break;
        }
        // Phases 3-5: lift him, keeping the pair out of walls, then pick the resulting state.
        case 3: {
            native::ama_push_out_of_walls_with_partners((s32)his_record.a, (s32)target_record.a, 0, 0);
            s32 anim_frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
            if (anim_frames_left <= 0) {
                if ((nm::view::StepContextView(step).controls_held() & 0x10u) != 0u) {
                    nm::view::WrestlerView(his_record).phase() = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
                } else {
                    s32 c4_ptr = nm::view::WrestlerView(his_record).unknown_c4();
                    u16 bf = nm::view::WrestlerView(his_record).break_flags();
                    nm::view::WrestlerView(his_record).phase() = 7u;
                    nm::view::WrestlerView(his_record).unknown_c4() = c4_ptr + 6;
                    nm::view::WrestlerView(his_record).break_flags() = (u16)(bf | 4u);
                }
                s32 c4_ptr = nm::view::WrestlerView(his_record).unknown_c4();
                s32 c4_next = c4_ptr + 2;
                nm::view::WrestlerView(his_record).unknown_c4() = c4_next;
                s32 file_2 = *P<s16>(P<void>(c4_ptr));
                native::ama_start_animation((s32)his_record.a, file_2, 0);
            }
            break;
        }
        case 4: {
            native::ama_push_out_of_walls_with_partners((s32)his_record.a, (s32)target_record.a, 0, 0);
            s32 anim_frames_left_2 = nm::view::WrestlerView(his_record).anim_frames_left();
            if (anim_frames_left_2 <= 0) {
                u16 bf4 = nm::view::WrestlerView(his_record).break_flags();
                if ((bf4 & 2u) != 0u) {
                    if ((nm::view::WrestlerView(target_record).flags_8a() & 1u) != 0u) {
                        nm::view::WrestlerView(his_record).break_flags() = (u16)(bf4 | 0x10u);
                    }
                    nm::view::WrestlerView(his_record).unknown_c4() = nm::view::WrestlerView(his_record).unknown_c4() + 2;
                }
                s32 c4_ptr = nm::view::WrestlerView(his_record).unknown_c4();
                s32 c4_next = c4_ptr + 2;
                nm::view::WrestlerView(his_record).unknown_c4() = c4_next;
                s32 anim_file = *P<s16>(P<void>(c4_ptr));
                start_anim_and_advance(his_record, anim_file, 0);
            }
            break;
        }
        case 5: {
            native::ama_push_out_of_walls_with_partners((s32)his_record.a, (s32)target_record.a, 0, 0);
            s32 anim_frames_left_3 = nm::view::WrestlerView(his_record).anim_frames_left();
            if (anim_frames_left_3 <= 0) {
                native::wrs_finish_animation_file((s32)his_record.a);
                s32 bf5 = nm::view::WrestlerView(his_record).break_flags();
                s32 bf5_bit4 = bf5 & 0x10;
                if (bf5_bit4 != 0) {
                    start_anim_and_advance(his_record, 0x2E85, 1);
                } else {
                    s32 bf5_bit1 = bf5 & 2;
                    if (bf5_bit1 != 0) {
                        native::gcf_state_after_animation((s32)his_record.a);
                    } else {
                        native::wh_change_state((s32)his_record.a, 0x30);
                    }
                    native::wh_clear_partner_links((s32)his_record.a);
                }
            }
            break;
        }
        // Phases 6-7: play out the ending animation.
        case 6: {
            s32 file_3 = native::movex_anim((s32)target_record.a, 1);
            native::ama_start_animation((s32)his_record.a, file_3, 1);
            break;
        }
        case 7: {
            native::ama_push_out_of_walls_with_partners((s32)his_record.a, (s32)target_record.a, 0, 0);
            native::maf_on_animation_ending((s32)step.a, 0);
            break;
        }
        }
    } else {
    }
}

// func_80105354 (ai_plan_54_while_knocked_down)
// Computer-player plan 54 (while knocked down): decides how to get up -- stay down, roll away,
// or rise attacking -- from random rolls weighted by skill, the attacker's distance and angle,
// and presses C-Right to roll when that is the choice.
void gce_ai_plan_54_while_knocked_down(void) {
    s32 slot_count = nm_slot_count();
    P<void> ai = nm::ai_record_now();
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    // Later steps: wait for the knockdown to resolve, then roll for what to do.
    if (plan_step != 0) {
        if (plan_step == 1) {
            s32 ai_own_situation = nm::view::AiRecordView(ai).own_situation();
            if (ai_own_situation != plan_step) {
                if (ai_own_situation != 0x18) {
                    native::ai_set_plan(0);
                }
            } else {
                s32 ai_skill_chance = nm::view::AiRecordView(ai).skill_chance();
                s32 roll_won = native::core_chance_in_1000(ai_skill_chance);
                if (roll_won != 0) {
                    P<void> ai_record = nm::ai_record_now();
                    s32 target_situation = nm::view::AiRecordView(ai_record).target_situation();
                    if (target_situation != 8) {
                        s32 next_plan = 0;
                        if (target_situation == 0xB) {
                            next_plan = 0x2A;
                            if (native::core_chance_in_1000(0x1F4) != 0) {
                                next_plan = 0x2B;
                            }
                        }
                        native::ai_set_plan(next_plan);
                        return;
                    }
                    nm::view::AiRecordView(ai_record).buttons_held() = 0x10u;
                } else {
                    native::ai_set_plan(0);
                }
            }
        }
        return;
    }

    auto check_own_situation_18 = [&]() {
        P<void> ai_record_3 = nm::ai_record_now();
        s32 own_situation = nm::view::AiRecordView(ai_record_3).own_situation();
        if (own_situation != 0x18) {
            native::ai_set_plan(0);
        }
    };

    auto set_buttons_and_clear_plan = [&](P<void> ai_rec, s32 buttons) {
        nm::view::AiRecordView(ai_rec).word_c() = (s16)buttons;
        native::ai_set_plan(0);
    };

    auto roll_strike_or_grab_button = [&](s32 chance) {
        s32 roll_won_4 = native::core_chance_in_1000(chance);
        s32 button = (roll_won_4 != 0) ? 0x4000 : 0x8000;
        P<void> ai_record_9 = nm::ai_record_now();
        s32 next_buttons = (s32)nm::view::AiRecordView(ai_record_9).buttons_held() | button;
        set_buttons_and_clear_plan(ai_record_9, next_buttons);
    };

    auto hold_l_and_advance = [&]() {
        P<void> ai_record_2 = nm::ai_record_now();
        s32 plan_step_4 = nm::view::AiRecordView(ai_record_2).plan_step();
        nm::view::AiRecordView(ai_record_2).buttons_held() = (u16)(nm::view::AiRecordView(ai_record_2).buttons_held() | 0x20u);
        nm::view::AiRecordView(ai_record_2).plan_step() = plan_step_4 + 1;
    };

    auto check_target_flags_and_advance = [&]() {
        s32 wrestler = nm::ref<s32>(nm::addr::ai_target_now);
        s32 flags_80 = nm::view::WrestlerView(wrestler).flags_80();
        s32 flags_80_low_3 = flags_80 & 7;
        if ((flags_80 & 0xC0) != 0) {
            P<void> ai_record_10 = nm::ai_record_now();
            s32 next_plan_step = nm::view::AiRecordView(ai_record_10).plan_step() + 1;
            nm::view::AiRecordView(ai_record_10).plan_step() = next_plan_step;
        } else {
            if (flags_80_low_3 != 0) {
                P<void> ai_record_10 = nm::ai_record_now();
                s32 next_plan_step = nm::view::AiRecordView(ai_record_10).plan_step() + 1;
                nm::view::AiRecordView(ai_record_10).plan_step() = next_plan_step;
            }
        }
    };

    P<void> own_man = nm::ai_wrestler_now();
    s32 own_phase = nm::view::WrestlerView(own_man).phase();
    if (own_phase != 2) {
        if (own_phase < 2) {
            s32 roll_won_2 = native::core_chance_in_1000(nm::view::AiRecordView(ai).skill_chance());
            if (roll_won_2 != 0) {
                P<void> ai_record_7 = nm::ai_record_now();
                f32 est = nm::view::AiRecordView(ai_record_7).estimate_of_68();
                f64 limit = nm::f64_160_38();
                if ((f64)est < limit) {
                    nm::view::AiRecordView(ai_record_7).buttons_held() = 0x10;
                }
            }
        } else {
            nm::view::AiRecordView(ai).plan_step() = 1;
        }
        check_own_situation_18();
        return;
    }

    f32 ai_estimate_of_68 = nm::view::AiRecordView(ai).estimate_of_68();
    f64 double_80150148 = nm::f64_160_36();
    // Attacker is close: weigh rolling away against getting up.
    if ((f64)ai_estimate_of_68 < double_80150148) {
        s32 ai_place_bits = nm::view::AiRecordView(ai).place_bits();
        if ((ai_place_bits & 0x101) != 0) {
            nm::view::AiRecordView(ai).buttons_held() = 0x10;
            s32 own_man_facing = nm::view::WrestlerView(own_man).facing();
            s32 ai_heading = nm::view::AiRecordView(ai).heading();
            s32 ang_diff = native::math_angle_difference(own_man_facing, ai_heading);
            s32 magnitude = native::math_iabs(ang_diff);
            s32 magnitude_below_170 = magnitude < 0xAA;
            if (magnitude_below_170 != 0) {
                P<void> ai_record_8 = nm::ai_record_now();
                s32 move_list = nm::view::AiRecordView(ai_record_8).move_list();
                s32 aggressive_flag = *P<s32>(P<void>(move_list) + 0x1EA4) & 0x8000;
                s32 chance = (aggressive_flag != 0) ? 0x320 : 0x1F4;
                s32 skill_chance = nm::view::AiRecordView(ai_record_8).skill_chance();
                s32 roll_won_3 = native::core_chance_in_1000(skill_chance);
                if (roll_won_3 != 0) {
                    P<void> ai_record_4 = nm::ai_record_now();
                    s32 target_situation_2 = nm::view::AiRecordView(ai_record_4).target_situation();
                    u32 ts_minus_1 = (u32)(target_situation_2 - 1);
                    if (ts_minus_1 < 0xFu) {
                        switch (target_situation_2) {
                        case 8:
                            hold_l_and_advance();
                            break;
                        case 1:
                            roll_strike_or_grab_button(chance);
                            break;
                        case 13:
                        case 12:
                        case 10:
                        case 9:
                        case 7:
                        case 6:
                        case 5:
                        case 4:
                        case 3:
                        case 2:
                            check_target_flags_and_advance();
                            break;
                        case 11: {
                            P<void> ai_record_9 = nm::ai_record_now();
                            s32 next_buttons = (s32)nm::view::AiRecordView(ai_record_9).buttons_held() | 0x4000;
                            set_buttons_and_clear_plan(ai_record_9, next_buttons);
                            break;
                        }
                        case 14: {
                            P<void> ai_record_9 = nm::ai_record_now();
                            s32 next_buttons = (s32)nm::view::AiRecordView(ai_record_9).buttons_held() | 0x8000;
                            set_buttons_and_clear_plan(ai_record_9, next_buttons);
                            break;
                        }
                        case 15: {
                            P<void> ai_record_10 = nm::ai_record_now();
                            s32 next_plan_step = nm::view::AiRecordView(ai_record_10).plan_step() + 1;
                            nm::view::AiRecordView(ai_record_10).plan_step() = next_plan_step;
                            break;
                        }
                        }
                    } else {
                        check_target_flags_and_advance();
                    }
                } else {
                    s32 rnd = native::math_random_0_to_999();
                    s32 below_450 = rnd < 0x1C2;
                    s32 below_900 = rnd < 0x384;
                    if (below_450 != 0) {
                        roll_strike_or_grab_button(chance);
                    } else if (below_900 != 0) {
                        hold_l_and_advance();
                    } else {
                        P<void> ai_record_10 = nm::ai_record_now();
                        s32 plan_step_5 = nm::view::AiRecordView(ai_record_10).plan_step();
                        nm::view::AiRecordView(ai_record_10).buttons_held() = 0u;
                        s32 next_plan_step = plan_step_5 + 1;
                        nm::view::AiRecordView(ai_record_10).plan_step() = next_plan_step;
                    }
                }
                check_own_situation_18();
            }
        } else {
            check_own_situation_18();
        }
    } else {
        s32 match_flags_bit13 = nm::match_flags() & 0x2000;

        bool press_c_right = false;
        if (match_flags_bit13 != 0) {
            P<void> ai_other_man = nm::ai_other_man();
            u32 own_area = nm::view::WrestlerView(own_man).area_bits();
            s32 shared_area_bits = (s32)(own_area & nm::view::WrestlerView(ai_other_man).area_bits());
            s32 both_in_ring = shared_area_bits & 1;
            if (both_in_ring != 0) {
                f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(ai_other_man + 0x120).a);
                if ((f64)dist < nm::f64_130_26()) {
                    press_c_right = true;
                }
            }
        }

        if (!press_c_right) {
            if ((nm::match_flags() & 0xC000) != 0) {
                nm::view::WrestlerView wrestlers(nm::first_wrestler());
                f64 double_80150198 = nm::f64_160_37();
                s32 i = 0;
                for (;;) {
                    auto other = wrestlers[i];
                    if ((s32)other.superstar_s() != -1) {
                        P<void> wrestler_4 = nm::ai_wrestler_now();
                        s32 other_slot = other.slot();
                        s32 slot = nm::view::WrestlerView(wrestler_4).slot();
                        if (other_slot != slot) {
                            s32 wrestler_3 = nm::ref<s32>(nm::addr::ai_target_now);
                            s32 slot_2 = nm::view::WrestlerView(wrestler_3).slot();
                            if (other_slot != slot_2) {
                                f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)other.field_ptr<f32>(nm::field::Wrestler::body_x).a);
                                if ((f64)dist < double_80150198) {
                                    press_c_right = true;
                                    break;
                                }
                            }
                        }
                    }
                    i += 1;
                    if (i >= slot_count) {
                        break;
                    }
                }
            }
            if (!press_c_right) {
                P<void> ai_record_5 = nm::ai_record_now();
                s32 new_plan_step = nm::view::AiRecordView(ai_record_5).plan_step() + 1;
                nm::view::AiRecordView(ai_record_5).plan_step() = new_plan_step;
            }
        }

        if (press_c_right) {
            P<void> ai_record_6 = nm::ai_record_now();
            nm::view::AiRecordView(ai_record_6).buttons_held() = 0x10;
            native::ai_press_c_right_when_free();
        }
    }
}

// Host-DL mirror of cfg_load_tinted_menu_picture (dimensions unused by caller).
static s32 gce_load_tinted_menu_picture_dl(u32& gfx, s32 points, s32 file, u8 palette, u8 arg6, s32 tint) {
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

    s32 w2 = nm::view::PictureFileView(pic).width();
    nm::view::GfxView(gfx)[17].w0() = (s32)((((((w2 >> 1) + 7) >> 3) & 0x1FF) << 9) | 0xF5600000u);
    nm::view::GfxView(gfx)[17].w1() = 0x00080200;

    s32 w3 = nm::view::PictureFileView(pic).width();
    s32 h3 = nm::view::PictureFileView(pic).height();
    nm::view::GfxView(gfx)[18].w0() = (s32)0xF2000000u;
    nm::view::GfxView(gfx)[18].w1() = (s32)(((((w3 - 1) * 4) & 0xFFF) << 12) | (((h3 - 1) * 4) & 0xFFF));

    nm::view::GfxView(gfx)[19].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[19].w1() = 0;
    gfx += 0xA0u;
    return 1;
}

// func_80116F40 (draw_intro_layer)
// Draws one layer of the intro / title sequence: positions it (fixed or relative to the menu
// camera), fetches its picture or text texture, applies the pre-effect, draws the image by the
// layer's draw mode (scaled, tiled or 1:1, with optional tint), then the post-effect and wipe.
void gce_draw_intro_layer(P<P<void>> dl, P<void> layer) {
    s32 text_pic = 0;
    s32 pic_pixels = 0;
    s32 pic_palette = 0;
    u32 dl_slot = dl.a;
    P<void> gfx_5(*P<u32>(dl_slot));
    s32 shown = nm::view::IntroLayerView(layer).shown();
    s32 draw_mode = 0;
    nm::view::IntroLayerView(layer).bone_display_list() = gfx_5;

    // Hidden layers are skipped; otherwise set up the layer's placement.
    if ((shown & 0x30) == 0) {
        nm::view::IntroLayerView(layer).bone_hidden() = (u8)(nm::view::IntroLayerView(layer).bone_hidden() | 0x80u);
        nm::view::GfxView(gfx_5).w0() = (s32)0xDF000000u;
        nm::view::GfxView(gfx_5).w1() = 0;
        return;
    }

    P<void> pic_init = nm::view::IntroLayerView(layer).picture();
    if ((nm::view::IntroPicDimView(pic_init).wa() & 0x80u) != 0u) {
        native::math_gu_position_f((s32)(layer + 0x1C).a, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    } else {
        native::cam_position_at_menu_target((s32)(layer + 0x1C).a);
    }

    P<void> layer_word_14;
    s32 depth_val;
    if ((nm::view::IntroLayerView(layer).shown() & 0x10u) == 0u) {
        s32 frame_cnt = nm::view::IntroLayerView(layer).frame_count();
        layer_word_14 = nm::view::IntroLayerView(layer).bone_draw_object();
        nm::view::IntroLayerView(layer).bone_hidden() = 5u;
        depth_val = -(frame_cnt * 0x64) - 0x7530;
    } else {
        s32 frame_cnt = nm::view::IntroLayerView(layer).frame_count();
        layer_word_14 = nm::view::IntroLayerView(layer).bone_draw_object();
        nm::view::IntroLayerView(layer).bone_hidden() = 0u;
        depth_val = -(frame_cnt * 0x64) + 0x7530;
    }
    nm::view::DrawObjectView(layer_word_14).depth_bias() = (f32)depth_val;

    P<void> gfx_4(*P<u32>(dl_slot));
    nm::view::GfxView(gfx_4)[0].w0() = (s32)0xDE000000u;
    nm::view::GfxView(gfx_4)[0].w1() = 0xF36C8;
    nm::view::GfxView(gfx_4)[1].w0() = (s32)0xE2001E01u;
    nm::view::GfxView(gfx_4)[1].w1() = 0;
    nm::view::GfxView(gfx_4)[2].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(gfx_4)[2].w1() = 0x5041C8;
    nm::view::GfxView(gfx_4)[3].w0() = (s32)0xE3001201u;
    nm::view::GfxView(gfx_4)[3].w1() = 0x2000;
    s32 pic_flags_pre = nm::view::PictureFileView(nm::view::IntroLayerView(layer).picture()).colour_count();
    *P<u32>(dl_slot) = gfx_4.a + 0x20u;
    // Effects that draw underneath the picture.
    if ((pic_flags_pre & 0x1F) != 0) {
        native::cfg_draw_intro_layer_effect(P<P<void>>(dl_slot), (s32)layer.a, 1);
    }

    u32 layer_half_ea = static_cast<u16>(nm::view::IntroLayerView(layer).y_pos());
    u32 alpha = (layer_half_ea < 0x100u) ? layer_half_ea : 0xFFu;
    P<void> picture = nm::view::IntroLayerView(layer).picture();
    // Get the pixels: a generated text picture or a picture file.
    if ((nm::view::IntroPicDimView(picture).wa() & 0x1000u) != 0u) {
        s32 picture_2 = *P<s32>(nm::addr::intro_layer_pictures_by_file + (u32)(*P<u16>(picture) * 4u));
        text_pic = native::tfs_menu_text_picture(picture_2, 0x8000);
        if (text_pic == 0) {
            alpha = 0u;
        } else {
            pic_pixels = nm::view::TextTextureView(text_pic).picture_i();
        }
    } else {
        const nm::PictureData pd = native::eng_picture_file_palette_and_pixels_native((s32)*P<u16>(picture));
        if (pd.picture != 0) {
            pic_pixels = pd.pixels;
            pic_palette = pd.palette;
        }
        alpha &= (u32)(-(s32)(pd.picture != 0));
    }

    P<void> scale = nm::view::IntroLayerView(layer).picture();
    s32 picture_2_flags = static_cast<u16>(nm::view::MoveListEntryView(scale).word_a());
    // Draw the picture according to its flags.
    if ((((picture_2_flags >> 0xF) ^ 1) & (alpha != 0u)) != 0) {
        s32 draw_width;
        s32 draw_height;
        s32 src_width;
        s32 src_height;
        if ((picture_2_flags & 0x1000) != 0) {
            s32 text_pic_w = nm::view::TextTextureView(text_pic).pitch();
            s32 sc_val = nm::view::IntroLayerView(layer).scale();
            s32 scaled_w_raw = text_pic_w * sc_val;
            if (scaled_w_raw < 0) {
                scaled_w_raw += 0xFF;
            }
            s32 text_pic_h = nm::view::TextTextureView(text_pic).height();
            s32 scaled_h_raw = text_pic_h * sc_val;
            draw_width = scaled_w_raw >> 8;
            if (scaled_h_raw < 0) {
                scaled_h_raw += 0xFF;
            }
            draw_height = scaled_h_raw >> 8;
            src_width = text_pic_w;
            src_height = text_pic_h;
        } else {
            s32 scale_2 = nm::view::IntroLayerView(layer).scale();
            s32 pic_scaled_w = (s32)nm::view::MoveListEntryView(scale).animation() * scale_2;
            if (pic_scaled_w < 0) {
                pic_scaled_w += 0xFF;
            }
            s32 pic_scaled_h = (s32)static_cast<u16>(nm::view::MoveListEntryView(scale).word_8()) * scale_2;
            draw_width = pic_scaled_w >> 8;
            if (pic_scaled_h < 0) {
                pic_scaled_h += 0xFF;
            }
            draw_height = pic_scaled_h >> 8;
            src_width = nm::view::MoveListEntryView(scale).kind();
            src_height = static_cast<u16>(nm::view::MoveListEntryView(scale).word_4());
        }

        P<void> gfx_pic = nm::view::IntroLayerView(layer).picture();
        s32 picture_3_flags = static_cast<u16>(nm::view::MoveListEntryView(gfx_pic).word_a());
        if ((picture_3_flags & 0x800) != 0) {
            draw_mode = 0x800;
        } else if ((picture_3_flags & 0x400) != 0) {
            if (nm::view::IntroLayerView(layer).angle() != 0) {
                draw_mode = 0x400;
            } else {
                s32 aspect_base_w = ((picture_3_flags & 0x1000) != 0)
                    ? (s32)nm::view::TextTextureView(text_pic).pitch()
                    : (s32)nm::view::MoveListEntryView(gfx_pic).animation();
                s32 aspect_scaled_w = aspect_base_w * (s32)nm::view::IntroLayerView(layer).scale();
                if (aspect_scaled_w < 0) {
                    aspect_scaled_w += 0xFF;
                }
                draw_width = ((aspect_scaled_w >> 8) * 0x1E0) / 320;
            }
        } else if (draw_width == (s32)nm::view::MoveListEntryView(gfx_pic).kind() && draw_height == (s32)static_cast<u16>(nm::view::MoveListEntryView(gfx_pic).word_4())) {
            draw_mode = 0x800;
        }

        if ((draw_mode & 0x800) != 0) {
            P<void> gfx_9(*P<u32>(dl_slot));
            *P<u32>(dl_slot) = gfx_9.a + 8u;
            nm::view::GfxView(gfx_9).w0() = (s32)0xDE000000u;
            nm::view::GfxView(gfx_9).w1() = 0xF37B0;
        } else {
            P<void> gfx_10(*P<u32>(dl_slot));
            nm::view::GfxView(gfx_10)[0].w1() = 0xF3780;
            nm::view::GfxView(gfx_10)[0].w0() = (s32)0xDE000000u;
            *P<u32>(dl_slot) = gfx_10.a + 0x10u;
            nm::view::GfxView(gfx_10)[1].w0() = (s32)0xDE000000u;
            nm::view::GfxView(gfx_10)[1].w1() = 0xF3748;
        }

        s32 tile_fmt;
        if ((nm::view::PictureFileView(nm::view::IntroLayerView(layer).picture()).colour_count() & 0x2000u) != 0u) {
            P<void> gfx_2(*P<u32>(dl_slot));
            nm::view::GfxView(gfx_2)[0].w1() = 0x131398;
            nm::view::GfxView(gfx_2)[0].w0() = (s32)0xDE000000u;
            nm::view::GfxView(gfx_2)[1].w0() = (s32)0xDE000000u;
            nm::view::GfxView(gfx_2)[1].w1() = 0x12E2A8;
            s32 tint_pic_flags = nm::view::PictureFileView(nm::view::IntroLayerView(layer).picture()).colour_count();
            *P<u32>(dl_slot) = gfx_2.a + 0x20u;
            s32 prim_color;
            if ((tint_pic_flags & 0x4000) != 0) {
                nm::view::GfxView(gfx_2)[2].w0() = (s32)0xFB000000u;
                nm::view::GfxView(gfx_2)[2].w1() = (s32)0xFF0000FFu;
                nm::view::GfxView(gfx_2)[3].w0() = (s32)0xFA000000u;
                prim_color = (s32)((alpha & 0xFFu) | 0xFF000000u);
            } else {
                nm::view::GfxView(gfx_2)[2].w0() = (s32)0xFB000000u;
                nm::view::GfxView(gfx_2)[2].w1() = -1;
                nm::view::GfxView(gfx_2)[3].w0() = (s32)0xFA000000u;
                prim_color = (s32)(alpha | ~0xFFu);
            }
            nm::view::GfxView(gfx_2)[3].w1() = prim_color;
            tile_fmt = 0;
        } else {
            P<void> gfx_3(*P<u32>(dl_slot));
            nm::view::GfxView(gfx_3)[0].w0() = (s32)0xFB000000u;
            nm::view::GfxView(gfx_3)[1].w0() = (s32)0xFA000000u;
            nm::view::GfxView(gfx_3)[0].w1() = 0;
            nm::view::GfxView(gfx_3)[1].w1() = (s32)(alpha & 0xFFu);
            s32 pal_pic_flags = nm::view::PictureFileView(nm::view::IntroLayerView(layer).picture()).colour_count();
            *P<u32>(dl_slot) = gfx_3.a + 0x10u;
            if ((pal_pic_flags & 0x1000) != 0) {
                native::awa_load_shared_palette(P<P<s32>>(dl_slot));
                tile_fmt = 0;
            } else if ((nm::view::IntroLayerView(layer).shown() & 0x80u) != 0u) {
                tile_fmt = 0;
                nm::view::GfxView(gfx_3)[2].w0() = (s32)0xFD100000u;
                nm::view::GfxView(gfx_3)[2].w1() = 0x12ECAC;
                nm::view::GfxView(gfx_3)[3].w0() = (s32)0xE8000000u;
                nm::view::GfxView(gfx_3)[3].w1() = 0;
                nm::view::GfxView(gfx_3)[4].w1() = 0x07000000;
                nm::view::GfxView(gfx_3)[4].w0() = (s32)0xF5000100u;
                nm::view::GfxView(gfx_3)[5].w0() = (s32)0xE6000000u;
                nm::view::GfxView(gfx_3)[5].w1() = 0;
                nm::view::GfxView(gfx_3)[6].w0() = (s32)0xF0000000u;
                nm::view::GfxView(gfx_3)[6].w1() = 0x0703C000;
                nm::view::GfxView(gfx_3)[7].w0() = (s32)0xE7000000u;
                nm::view::GfxView(gfx_3)[7].w1() = 0;
                *P<u32>(dl_slot) = gfx_3.a + 0x40u;
            } else {
                s32 tlut_count_cmd;
                s32 palette_ptr = pic_palette;
                if ((pal_pic_flags & 0x4000) != 0) {
                    tlut_count_cmd = 0x073FC000;
                    tile_fmt = 1;
                } else {
                    tlut_count_cmd = 0x0703C000;
                    tile_fmt = 0;
                }
                nm::view::GfxView(gfx_3)[2].w0() = (s32)0xFD100000u;
                nm::view::GfxView(gfx_3)[3].w0() = (s32)0xE8000000u;
                nm::view::GfxView(gfx_3)[3].w1() = 0;
                nm::view::GfxView(gfx_3)[4].w1() = 0x07000000;
                nm::view::GfxView(gfx_3)[4].w0() = (s32)0xF5000100u;
                nm::view::GfxView(gfx_3)[5].w0() = (s32)0xE6000000u;
                nm::view::GfxView(gfx_3)[5].w1() = 0;
                nm::view::GfxView(gfx_3)[6].w0() = (s32)0xF0000000u;
                nm::view::GfxView(gfx_3)[6].w1() = tlut_count_cmd;
                nm::view::GfxView(gfx_3)[7].w0() = (s32)0xE7000000u;
                nm::view::GfxView(gfx_3)[7].w1() = 0;
                nm::view::GfxView(gfx_3)[2].w1() = (s32)((u32)palette_ptr - 0x80000000u);
                *P<u32>(dl_slot) = gfx_3.a + 0x40u;
            }
        }

        if ((draw_mode & 0x800) != 0) {
            native::htm_draw_image_in_tiles(P<P<void>>(dl_slot), pic_pixels, tile_fmt, (s32)nm::view::IntroLayerView(layer).x() - ((s32)(draw_width + (s32)((u32)draw_width >> 0x1F)) >> 1), (s32)nm::view::IntroLayerView(layer).y() - (draw_height / 2), src_width, src_height, src_width, src_height);
        } else {
            s32 image_width = src_width - 1;
            if ((draw_mode & 0x400) != 0) {
                native::cfg_draw_image_in_tiles_rotated(P<P<void>>(dl_slot), pic_pixels, tile_fmt, (s32)nm::view::IntroLayerView(layer).x(), (s32)nm::view::IntroLayerView(layer).y(), image_width, src_height - 1, draw_width, draw_height, src_width, (s32)nm::view::IntroLayerView(layer).angle());
            } else {
                native::rom_draw_image_in_tiles_scaled(P<P<void>>(dl_slot), pic_pixels, tile_fmt, (s32)nm::view::IntroLayerView(layer).x() - ((s32)(draw_width + (s32)((u32)draw_width >> 0x1F)) >> 1), (s32)nm::view::IntroLayerView(layer).y() - (draw_height / 2), image_width, src_height - 1, draw_width, draw_height, src_width);
            }
        }

        if ((nm::view::PictureFileView(nm::view::IntroLayerView(layer).picture()).colour_count() & 0x2000u) != 0u) {
            P<void> gfx_6(*P<u32>(dl_slot));
            *P<u32>(dl_slot) = gfx_6.a + 8u;
            nm::view::GfxView(gfx_6).w0() = (s32)0xDE000000u;
            nm::view::GfxView(gfx_6).w1() = 0x12E360;
        }
    }

    // Effects and wipes that draw on top.
    if ((nm::view::PictureFileView(nm::view::IntroLayerView(layer).picture()).colour_count() & 0x1Fu) != 0u) {
        native::cfg_draw_intro_layer_effect(P<P<void>>(dl_slot), (s32)layer.a, 0);
    }
    if ((nm::view::PictureFileView(nm::view::IntroLayerView(layer).picture()).colour_count() & 0x300u) != 0u) {
        native::cfg_draw_intro_layer_wipe(P<P<void>>(dl_slot), (s32)layer.a);
    }

    P<void> gfx_7(*P<u32>(dl_slot));
    nm::view::GfxView(gfx_7)[0].w0() = (s32)0xDE000000u;
    u32 dl_end = gfx_7.a + 0x10u;
    nm::view::GfxView(gfx_7)[0].w1() = (s32)nm::addr::front_end_sprite_display_list;
    nm::view::GfxView(gfx_7)[1].w0() = (s32)0xDF000000u;
    nm::view::GfxView(gfx_7)[1].w1() = 0;
    *P<u32>(dl_slot) = dl_end;
}

// func_801212D8 (draw_keyboard_keys_row)
// Draws the on-screen keyboard grid row: the cursor highlight and its red outline, an optional
// tinted backing, the scroll bar for long layouts, and the grid of key labels.
void gce_draw_keyboard_keys_row(P<P<s32>> display_list, P<void> row) {
    s32 highlight_vtx = 0;
    s32 x_span0 = 0;
    s32 x_span1 = 0;
    s32 y_span0 = 0;
    s32 y_span1 = 0;
    u32 gfx_8 = *P<u32>(display_list.a);
    nm::keyboard_keys_frame_counter() = nm::keyboard_keys_frame_counter() + 1;

    u32 gfx = gfx_8 + 0x10u;
    nm::view::GfxView(gfx_8)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx_8)[0].w1() = 0;
    nm::view::GfxView(gfx_8)[1].w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(gfx_8)[1].w1() = 0x112CFE7F;
    u32 dl_cur = gfx_8 + 0x18u;
    native::ui_write_grey_prim_colour((s32)gfx, 0, (s32)((u8)(nm::view::MenuRowView(row).alpha()) >> 1));

    s32 label_index = nm::view::MenuRowView(row).label_index();
    P<void> row_style_point = nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points();
    s32 scroll_top = (label_index == 0x45) ? (s32)nm::view::MenuRowView(row).list_top() : (s32)nm::view::MenuRowView(row).kind_data();

    s32 cursor_mode;
    // Work out the highlighted cell's rectangle for this keyboard layout.
    if (nm::page_word_a() < 0xF) {
        switch (label_index) {
        case 0x40: {
            s32 pwa = nm::page_word_a();
            s32 pwa_p1 = pwa + 1;
            s32 right_sign = (s32)(pwa_p1 * 0xD0) >> 0x1F;
            x_span0 = (pwa * 0xD0) / 5;
            s32 right_adj = ((pwa_p1 * 0xD0) / 5) + ((s32)(pwa_p1 * 0xD0) >> 31);
            x_span1 = right_adj - right_sign;
            break;
        }
        case 0x44:
        case 0x48: {
            s32 pwa = nm::page_word_a();
            x_span0 = (pwa * 0xD0) / 6;
            x_span1 = ((pwa + 1) * 0xD0) / 6;
            break;
        }
        case 0x45: {
            s32 pwa = nm::page_word_a();
            s32 pwa_p1 = pwa + 1;
            x_span0 = (pwa * 0xD0) / 7;
            s32 right_adj = ((pwa_p1 * 0xD0) / 7) + ((s32)(pwa_p1 * 0xD0) >> 31);
            s32 right_sign = (s32)(pwa_p1 * 0xD0) >> 0x1F;
            x_span1 = right_adj - right_sign;
            break;
        }
        case 0x49: {
            s32 pwa = nm::page_word_a();
            x_span0 = (pwa * 0xD0) / 3;
            x_span1 = ((pwa + 1) * 0xD0) / 3;
            break;
        }
        default: {
            s32 pwa = nm::page_word_a();
            s32 col = pwa * 2;
            if ((label_index & 0x80) != 0) {
                col = pwa * 2 + 2;
            } else {
                if (pwa >= 5) {
                    col = pwa * 2 + 1;
                }
                if (pwa >= 0xA) {
                    col += 1;
                }
            }
            s32 left_scaled = col * 0xD0;
            s32 col_right = col + 2;
            if (left_scaled < 0) {
                left_scaled += 0x1F;
            }
            x_span0 = left_scaled >> 5;
            x_span1 = (col_right * 0xD0) / 32;
            break;
        }
        }

        s32 frame_cnt = nm::keyboard_keys_frame_counter();
        s32 vtx_cur = nm::menu_vertex_cursor();
        s32 page_word_b = nm::page_word_b();
        u32 gfx_5 = dl_cur;
        s32 y_bottom = ((page_word_b * 2) + 2) * 7;
        y_span1 = y_bottom;
        y_span0 = page_word_b * 0xE;
        dl_cur = gfx_5 + 8u;
        nm::view::Span2iView(gfx_5).start() = 0x0100C040;
        s32 new_w1 = native::os_virtual_to_physical(vtx_cur);
        s32 vtx_cur_2 = nm::menu_vertex_cursor();
        nm::view::Span2iView(gfx_5).end() = new_w1;

        nm::menu_vertex_cursor() = vtx_cur_2 + 0x10;
        native::awa_fill_quad_vertices(vtx_cur_2, x_span0 - 5, y_span0 - 5, x_span1 + 5, y_span1 + 5, 0, 0, 0x18, 0x18);

        s32 vtx_cur_3 = nm::menu_vertex_cursor();
        s32 pad = (((frame_cnt / 2) & 3) + 3) & 0xFF;
        highlight_vtx = vtx_cur_3 + 0x30;
        nm::menu_vertex_cursor() = vtx_cur_3 + 0x40;
        native::awa_fill_quad_vertices(highlight_vtx, x_span0 - pad, y_span0 - pad, x_span1 + pad, y_span1 + pad, 0, 0, 0x40, 0x40);

        s32 vtx_cur_4 = nm::menu_vertex_cursor();
        nm::menu_vertex_cursor() = vtx_cur_4 + 0x40;
        native::qcs_fill_red_quad_vertices(P<void>(vtx_cur_4 + 0x30), (x_span0 - pad) + 1, (y_span0 - pad) + 1, (x_span1 + pad) - 1, (y_bottom + pad) - 1);

        s32 label = nm::view::MenuRowView(row).label();
        nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
        cursor_mode = (-(s32)((label & 0x40) != 0)) | 1;
    } else {
        cursor_mode = 0;
    }

    u32 gfx_9 = dl_cur;
    dl_cur = gfx_9 + 8u;
    nm::view::Span2iView(gfx_9).start() = (s32)0xE3001201u;
    nm::view::Span2iView(gfx_9).end() = 0x2000;

    // Tinted backing picture under the cursor.
    if (cursor_mode > 0) {
        s32 loaded = gce_load_tinted_menu_picture_dl(dl_cur, highlight_vtx, 0x459A, 0xA, 0xFF, -1);
        if (loaded != 0) {
            u32 gfx_10 = dl_cur;
            nm::view::GfxView(gfx_10)[0].w0() = 0x07303236;
            nm::view::GfxView(gfx_10)[0].w1() = 0x303634;
            nm::view::GfxView(gfx_10)[1].w1() = 0x8000;
            nm::view::GfxView(gfx_10)[1].w0() = (s32)0xE3001001u;
            nm::view::GfxView(gfx_10)[2].w0() = (s32)0xFA000000u;
            nm::view::GfxView(gfx_10)[2].w1() = (s32)nm::view::MenuRowView(row).alpha();
            dl_cur = gfx_10 + 0x18u;
        }
    }

    u32 gfx_4 = dl_cur;
    dl_cur = gfx_4 + 8u;
    native::ui_write_grey_prim_colour((s32)gfx_4, 0, (s32)nm::view::MenuRowView(row).alpha());

    // Scroll bar when the layout has more rows than fit.
    if (cursor_mode != 0 && nm::keyboard_grid_row() >= 7) {
        s32 total = nm::keyboard_grid_row();
        x_span0 = nm::view::RowStylePointView(row_style_point)[2].x();
        y_span0 = nm::view::RowStylePointView(row_style_point)[2].y();
        x_span1 = nm::view::RowStylePointView(row_style_point)[3].x();
        y_span1 = nm::view::RowStylePointView(row_style_point)[3].y();
        native::rom_draw_scroll_bar_dl(dl_cur, scroll_top, 6, total, x_span0, x_span1, y_span0, y_span1);
    }

    // Key labels.
    native::awa_load_shared_palette_dl(dl_cur);
    s32 grid = native::hfs_build_text_grid_for_label(label_index, scroll_top);
    if (grid != 0) {
        u32 gfx_11 = dl_cur;
        nm::view::Span2iView(gfx_11).start() = (s32)0xE3001201u;
        nm::view::Span2iView(gfx_11).end() = 0;
        x_span0 = nm::view::RowStylePointView(row_style_point)[4].x();
        x_span1 = nm::view::RowStylePointView(row_style_point)[5].x();
        dl_cur = gfx_11 + 8u;

        s32 row_y_top = 0;
        s32 row_y_bot = 0xE;
        for (s32 i = 0; i < 6; ++i) {
            s32 pic_flags = ((-(s32)((label_index & 0x40) == 0)) & 0x34) | 0x30;
            s32 picture_2 = native::tfs_menu_text_picture(grid + (i << 6), pic_flags);
            if (picture_2 != 0) {
                u32 gfx_12 = dl_cur;
                nm::view::GfxView(gfx_12)[0].w0() = (s32)0xFD500000u;
                s32 picture_word_4 = static_cast<s32>(P<void>(nm::view::TextTextureRecordView(picture_2).texture()).a);
                nm::view::GfxView(gfx_12)[1].w0() = (s32)0xF5500000u;
                nm::view::GfxView(gfx_12)[2].w0() = (s32)0xE6000000u;
                nm::view::GfxView(gfx_12)[3].w0() = (s32)0xF3000000u;
                nm::view::GfxView(gfx_12)[1].w1() = 0x07000000;
                nm::view::GfxView(gfx_12)[2].w1() = 0;
                nm::view::GfxView(gfx_12)[0].w1() = (s32)((u32)picture_word_4 - 0x80000000u);
                s32 picture_half_c = nm::view::TextTextureRecordView(picture_2).width();
                u32 gfx_7 = gfx_12 + 0x18u;
                dl_cur = gfx_12 + 0x20u;

                s32 width_aligned = (picture_half_c < 0) ? (picture_half_c + 0xF) : picture_half_c;
                s32 tmem_words_per_row = width_aligned >> 4;
                s32 dxt_num = (tmem_words_per_row > 0) ? (tmem_words_per_row + 0x7FF) : 0x800;

                s32 picture_half_c_2 = nm::view::TextTextureRecordView(picture_2).width();
                s32 load_texels = (((picture_half_c_2 * (s32)nm::view::TextTextureRecordView(picture_2).height()) + 3) >> 2) - 1;
                if (load_texels >= 0x800) {
                    load_texels = 0x7FF;
                }
                s32 width_aligned_2 = (picture_half_c_2 < 0) ? (picture_half_c_2 + 0xF) : picture_half_c_2;
                s32 tmem_words_2 = width_aligned_2 >> 4;
                s32 dxt_val = (tmem_words_2 <= 0) ? (dxt_num & 0xFFF) : (gce_safe_div(dxt_num, tmem_words_2) & 0xFFF);

                u32 gfx_2 = dl_cur;
                nm::view::GfxView(gfx_7).w1() = (s32)((((u32)(load_texels & 0xFFF)) << 0xC) | 0x07000000u | (u32)dxt_val);
                nm::view::GfxView(gfx_2)[0].w0() = (s32)0xE7000000u;
                nm::view::GfxView(gfx_2)[0].w1() = 0;
                u32 picture_half_c_3 = static_cast<u16>(nm::view::TextTextureRecordView(picture_2).width());
                nm::view::GfxView(gfx_2)[2].w0() = (s32)0xF2000000u;
                nm::view::GfxView(gfx_2)[1].w1() = 0;
                s32 line_words = ((((s32)(picture_half_c_3 << 0x10) >> 0x11) + 7) >> 3) & 0x1FF;
                nm::view::GfxView(gfx_2)[1].w0() = (s32)(((u32)line_words << 9) | 0xF5400000u);
                s32 picture_half_c_4 = nm::view::TextTextureRecordView(picture_2).width();
                dl_cur = gfx_2 + 0x18u;
                s32 lrs = ((picture_half_c_4 - 1) * 4) & 0xFFF;
                s32 lrt = (((s32)nm::view::TextTextureRecordView(picture_2).height() - 1) * 4) & 0xFFF;
                nm::view::GfxView(gfx_2)[2].w1() = (s32)(((u32)lrs << 0xC) | (u32)lrt);
                y_span0 = (i == 2) ? (row_y_top - 1) : row_y_top;
                y_span1 = row_y_bot;
                native::tfs_draw_quad_from_spans_dl(dl_cur, x_span0, x_span1, y_span0, y_span1, 0, 0, 0xE1, 0x11);
            }
            row_y_bot += 0xE;
            row_y_top += 0xE;
        }
    }

    u32 gfx_6 = dl_cur;
    u32 gfx_3 = gfx_6 + 8u;
    nm::view::Span2iView(gfx_6).start() = (s32)0xE7000000u;
    nm::view::Span2iView(gfx_6).end() = 0;
    *display_list = P<s32>(gfx_3);
}

// func_8002EFC0 (dev_mgr_main)
// Device manager thread main loop: waits for I/O requests, and services them either with raw
// cartridge-bus reads/writes (for devices with their own handle) or by starting a DMA and
// waiting for its completion event, then posts the reply to the requester's queue.
void gce_dev_mgr_main(recomp_context* ctx, P<void> manager) {
    LiftFrame frame(ctx, 0x48);

    *P<s32>(frame.at(0x18)) = 0;
    // Wait for the next request.
    for (;;) {
        s32 cmd_q = nm::view::OSDevMgrView(manager).command_queue();
        native::os_recv_mesg(cmd_q, (s32)frame.at(0x18), 1);

        s32 req_msg = *P<s32>(frame.at(0x18));
        P<void> dev_handle = *P<P<void>>(P<void>(req_msg) + 0x14);
        // Requests carrying a device handle are handled with raw bus I/O under the access lock.
        if (dev_handle.a != 0u) {
            if ((s32)nm::view::OSPiHandleView(dev_handle).type() == 2) {
                if (nm::view::OSPiHandleView(dev_handle).transfer_count() < 2u) {
                    s32 cmd_idx = nm::view::OSPiHandleView(dev_handle).cmd_index();
                    nm::view::OSPiHandleView(dev_handle).status() = -1;
                    P<void> cmd_slot = dev_handle + (cmd_idx * 0x24) + 0x2C;
                    if ((s32)nm::view::OSPiHandleView(dev_handle).cmd_kind() != 3) {
                        nm::view::OSIoMesgView(cmd_slot).hdr_pri() = nm::view::OSIoMesgView(cmd_slot).hdr_pri() - nm::view::OSIoMesgView(cmd_slot).hdr_ret_queue();
                    }
                    s32 cmd_kind = nm::view::OSPiHandleView(dev_handle).cmd_kind();
                    s32 wait_second_event = 0;
                    if (cmd_kind == 2) {
                        s32 req_2 = *P<s32>(frame.at(0x18));
                        s32 req_w14 = *P<s32>(P<void>(req_2) + 0x14);
                        s32 req_w14_w14 = *P<s32>(P<void>(req_w14) + 0x14);
                        wait_second_event = (req_w14_w14 == 0);
                    }

                    s32 access_q = nm::view::OSDevMgrView(manager).access_queue();
                    native::os_recv_mesg(access_q, (s32)frame.at(0x1C), 1);

                    native::misc_reset_global_int_mask(0x100401);

                    s32 req_3 = *P<s32>(frame.at(0x18));
                    s32 io_cfg_word = nm::view::OSPiHandleView(dev_handle).transfer_domain();
                    s32 handle = *P<s32>(P<void>(req_3) + 0x14);
                    s32 data = (s32)((u32)io_cfg_word | 0x80000000u);
                    native::ssd_epi_raw_write_io(handle, 0x05000510, data);

                    for (;;) {
                        s32 event_q = nm::view::OSDevMgrView(manager).event_queue();
                        native::os_recv_mesg(event_q, (s32)frame.at(0x20), 1);

                        s32 req_4 = *P<s32>(frame.at(0x18));
                        P<void> req_w14_2 = *P<P<void>>(P<void>(req_4) + 0x14);
                        s32 off = (s32)nm::view::OSIoMesgView(req_w14_2).dev_type() * 0x24;
                        P<void> active_slot_base = req_w14_2 + off;
                        if (nm::view::OSIoMesgView(active_slot_base).size() == 0x1D) {
                            s32 w24 = nm::view::OSIoMesgView(req_w14_2).dram_addr();
                            s32 data_2 = w24 | 0x10000000;
                            native::ssd_epi_raw_write_io(P<void>((s32)req_w14_2.a), 0x05000510, data_2);

                            s32 req_5 = *P<s32>(frame.at(0x18));
                            s32 data_3 = nm::view::OSIoMesgView(req_w14_2).dram_addr();
                            s32 handle_2 = *P<s32>(P<void>(req_5) + 0x14);
                            native::ssd_epi_raw_write_io(handle_2, 0x05000510, data_3);

                            s32 req_6 = *P<s32>(frame.at(0x18));
                            s32 handle_3 = *P<s32>(P<void>(req_6) + 0x14);
                            native::ssd_epi_raw_read_io(handle_3, 0x05000508, P<s32>(frame.at(0x24)));

                            s32 status_io = *P<s32>(frame.at(0x24));
                            if ((status_io & 0x02000000) != 0) {
                                s32 req_7 = *P<s32>(frame.at(0x18));
                                s32 w24_2 = nm::view::OSIoMesgView(req_w14_2).dram_addr();
                                s32 handle_4 = *P<s32>(P<void>(req_7) + 0x14);
                                s32 data_4 = w24_2 | 0x01000000;
                                native::ssd_epi_raw_write_io(handle_4, 0x05000510, data_4);
                            }
                            nm::view::OSIoMesgView(active_slot_base).size() = 4;
                            *P<s32>(0xA4600010u) = 2;
                            native::misc_set_global_int_mask(0x100C01);
                        }

                        s32 req_8 = *P<s32>(frame.at(0x18));
                        s32 req_w4 = *P<s32>(P<void>(req_8) + 0x4);
                        native::os_send_mesg(req_w4, req_8, 0);

                        if (wait_second_event == 1) {
                            s32 req_9 = *P<s32>(frame.at(0x18));
                            s32 req_w14_3 = *P<s32>(P<void>(req_9) + 0x14);
                            s32 req_w2c = *P<s32>(P<void>(req_w14_3) + 0x2C);
                            wait_second_event = 0;
                            if (req_w2c == 0) {
                                continue;
                            }
                        }
                        break;
                    }

                    s32 access_q_2 = nm::view::OSDevMgrView(manager).access_queue();
                    native::os_send_mesg(access_q_2, 0, 0);

                    s32 req_10 = *P<s32>(frame.at(0x18));
                    s32 req_w14_4 = *P<s32>(P<void>(req_10) + 0x14);
                    s32 half_1a = *P<u16>(P<void>(req_w14_4) + 0x1A);
                    if (half_1a == 1) {
                        native::misc_yield_thread();
                    }
                    continue;
                }
            }
            req_msg = *P<s32>(frame.at(0x18));
        }

        s32 req_type = *P<u16>(P<void>(req_msg) + 0x0);
        u32 type_minus_10 = (u32)(req_type - 0xA);
        s32 req_type_off = (s32)(type_minus_10 * 4u);
        s32 dma_status = -1;

        // Ordinary requests: start the transfer for the request type.
        if (type_minus_10 < 7u) {
            switch (req_type) {
            case 11: {
                s32 access_q = nm::view::OSDevMgrView(manager).access_queue();
                native::os_recv_mesg(access_q, (s32)frame.at(0x1C), 1);
                s32 req_11 = *P<s32>(frame.at(0x18));
                s32 fn_11 = nm::view::OSDevMgrView(manager).dma();
                dma_status = nm_lookup_r2(ctx, (u32)fn_11);
                break;
            }
            case 12: {
                s32 access_q = nm::view::OSDevMgrView(manager).access_queue();
                native::os_recv_mesg(access_q, (s32)frame.at(0x1C), 1);
                s32 req_12 = *P<s32>(frame.at(0x18));
                s32 fn_12 = nm::view::OSDevMgrView(manager).dma();
                dma_status = nm_lookup_r2(ctx, (u32)fn_12);
                break;
            }
            case 15: {
                s32 access_q = nm::view::OSDevMgrView(manager).access_queue();
                native::os_recv_mesg(access_q, (s32)frame.at(0x1C), 1);
                s32 req_13 = *P<s32>(frame.at(0x18));
                s32 req_w10 = nm::view::TextItemNodeView(req_13).style();
                s32 fn_13 = nm::view::OSDevMgrView(manager).edma();
                *P<s32>(frame.at(0x10)) = req_w10;
                dma_status = nm_lookup_r2(ctx, (u32)fn_13);
                break;
            }
            case 16: {
                s32 access_q = nm::view::OSDevMgrView(manager).access_queue();
                native::os_recv_mesg(access_q, (s32)frame.at(0x1C), 1);
                s32 req_14 = *P<s32>(frame.at(0x18));
                s32 req_w10 = nm::view::TextItemNodeView(req_14).style();
                s32 fn_14 = nm::view::OSDevMgrView(manager).edma();
                *P<s32>(frame.at(0x10)) = req_w10;
                dma_status = nm_lookup_r2(ctx, (u32)fn_14);
                break;
            }
            case 10: {
                s32 req_15 = *P<s32>(frame.at(0x18));
                s32 req_w4 = *P<s32>(P<void>(req_15) + 0x4);
                native::os_send_mesg(req_w4, req_15, 0);
                [[fallthrough]];
            }
            case 13:
            case 14:
                dma_status = -1;
                break;
            }
        } else {
            dma_status = -1;
        }

        // Wait for completion and reply.
        if (dma_status == 0) {
            s32 event_q_2 = nm::view::OSDevMgrView(manager).event_queue();
            native::os_recv_mesg(event_q_2, (s32)frame.at(0x20), 1);

            s32 req_16 = *P<s32>(frame.at(0x18));
            s32 req_w4_3 = *P<s32>(P<void>(req_16) + 0x4);
            native::os_send_mesg(req_w4_3, req_16, 0);

            s32 access_q_7 = nm::view::OSDevMgrView(manager).access_queue();
            native::os_send_mesg(access_q_7, 0, 0);
        }
    }
}

// func_80118390 (play_intro_script)
// Runs the intro / attract sequence for one frame: sets the scene lighting for the current
// stage, updates the logo cards, and performs the current scene's timed events (sounds, ticks,
// step changes, the credits roll) keyed on the script frame.
void gce_play_intro_script(void) {
    auto play_sound_and_inc_tick = [&](s32 sound_id) {
        native::aud_play_intro_sound(sound_id);
        nm::intro_tick_count() = nm::intro_tick_count() + 1;
    };

    u32 elapsed = (u32)(nm::intro_time() - nm::intro_start());
    s32 elapsed_adj = (s32)(elapsed + (elapsed >> 0x1F));
    s32 scene_stage = nm::scene_stage();
    s32 script_frame = elapsed_adj >> 1;

    s32 dir_y;
    s32 dir_z;
    s32 diffuse;
    s32 ambient;
    // Light direction and ambient level depend on how far the sequence has progressed.
    if (scene_stage < 0xA) {
        dir_y = 0x3E8;
        dir_z = 0;
        diffuse = 0xFF;
        ambient = 0x80;
    } else if (scene_stage < 0x14) {
        dir_y = 0x1F4;
        dir_z = -0x1F4;
        diffuse = 0xFF;
        ambient = 0x60;
    } else {
        dir_y = 0x12C;
        dir_z = 0;
        diffuse = 0xFF;
        ambient = 0xC0;
    }
    native::cam_set_actor_light(-1, 0, dir_y, dir_z, diffuse, ambient);

    // Update the logo cards for the current and following entries.
    if (nm::intro_next_entry() == nm::intro_entry_index()) {
        native::sls_update_intro_logo_card(script_frame, P<void>(nm::intro_entry_now()));
    }
    native::sls_update_intro_logo_card(-3, P<void>(nm::intro_entry_now() + 0x1C));

    s32 intro_entry_4 = nm::intro_entry_now();
    nm::intro_frame() = script_frame;
    s32 scene = *P<u8>(P<void>(intro_entry_4) + 0x0);

    // Scene-specific timed events.
    switch (scene) {
    case 0x0: {
        s32 step = nm::view::IntroEntryView(nm::intro_entry_now()).step();
        if (step == 0) {
            s32 start_t = nm::intro_start();
            nm::intro_song_choice() = 0;
            nm::credits_start_time() = start_t;
        } else if (step == 3) {
            s32 start_t = nm::intro_start();
            s32 tick = nm::intro_tick_count();
            nm::intro_song_choice() = -1;
            nm::credits_start_time() = start_t;
            s32 off = tick * 4;
            if (tick < 2 && script_frame >= (s32)*P<u16>(nm::addr::intro_step_3_sound_cues + (u32)off)) {
                native::aud_play_intro_sound((s32)*P<u16>(nm::addr::intro_step_3_sound_cues + (u32)off + 2u));
                s32 cur_tick = nm::intro_tick_count();
                if (cur_tick == 0) {
                    nm::screen_fade() = 0xFF;
                    nm::intro_fade_step() = 8;
                }
                nm::intro_tick_count() = cur_tick + 1;
            }
        } else if (step == 4) {
            s32 tick = nm::intro_tick_count();
            nm::intro_song_choice() = 0;
            if (tick == 0) {
                nm::screen_fade() = 0xFF;
                nm::intro_fade_step() = 8;
                play_sound_and_inc_tick(0x414);
            }
        } else if (step == 5) {
            s32 tick = nm::intro_tick_count();
            s32 off = tick * 4;
            if (tick < 3 && script_frame >= (s32)*P<u16>(nm::addr::intro_step_5_sound_cues + (u32)off)) {
                native::aud_play_intro_sound((s32)*P<u16>(nm::addr::intro_step_5_sound_cues + (u32)off + 2u));
                nm::intro_tick_count() = nm::intro_tick_count() + 1;
            }
            s32 tick2 = nm::intro_tick_count();
            if ((tick2 == 3) && (script_frame >= 0xC2)) {
                s32 start_t = nm::intro_start();
                nm::intro_song_choice() = 1;
                nm::intro_tick_count() = tick2 + 1;
                nm::credits_start_time() = start_t + 0xC2;
            }
        }
        break;
    }
    case 0x1: {
        s32 step = nm::view::IntroEntryView(nm::intro_entry_now()).step();
        if (step == 1) {
            if (nm::intro_tick_count() == 0) {
                play_sound_and_inc_tick(0x41D);
            }
        } else if (step > 0 && step < 4) {
            s32 tick = nm::intro_tick_count();
            switch (tick) {
            case 0:
                if (script_frame >= 0xF) {
                    play_sound_and_inc_tick(0x41E);
                }
                break;
            case 1:
                if (script_frame >= 0x1E) {
                    native::aud_play_intro_sound(0x415);
                    s32 cam_pg = static_cast<u16>(nm::view::IntroEntryView(nm::intro_entry_now()).camera_page());
                    native::cam_start_menu_move(0, cam_pg + 1);
                    s32 cur_tick = nm::intro_tick_count();
                    nm::scene_fade_value() = 0xA0;
                    nm::intro_tick_count() = cur_tick + 1;
                }
                break;
            case 2:
                if (script_frame >= 0x26) {
                    nm::scene_fade_value() = 0;
                    nm::intro_tick_count() = 3;
                }
                break;
            default:
                native::aud_tick_intro_sound((s32)nm::view::IntroEntryView(nm::intro_entry_now()).step() - 2, script_frame - 0x26, 3);
                break;
            }
        }
        break;
    }
    case 0x4: {
        if (nm::view::IntroEntryView(nm::intro_entry_now()).step() != 0) {
            s32 tick = nm::intro_tick_count();
            switch (tick) {
            case 0:
                play_sound_and_inc_tick(0x41D);
                break;
            case 1:
                if (script_frame >= 5) {
                    native::tfs_trigger_effect_group(0);
                    nm::intro_tick_count() = nm::intro_tick_count() + 1;
                }
                break;
            case 2:
                if (script_frame >= 0xF) {
                    play_sound_and_inc_tick(0x41E);
                }
                break;
            case 3:
                if (script_frame >= 0x1E) {
                    play_sound_and_inc_tick(0x415);
                }
                break;
            default:
                native::aud_tick_intro_sound(2, script_frame - 0x26, 4);
                break;
            }
        }
        break;
    }
    case 0xA:
        if (nm::intro_tick_count() == 0 && script_frame >= 0x2D) {
            play_sound_and_inc_tick(0x415);
        }
        break;
    case 0x9:
        if (nm::intro_tick_count() == 0) {
            native::tfs_trigger_effect_group((s32)nm::view::IntroEntryView(nm::intro_entry_now()).step());
            nm::intro_tick_count() = nm::intro_tick_count() + 1;
        }
        break;
    case 0x17:
        if (nm::intro_tick_count() == 0 && script_frame >= 0x14) {
            s32 cam_pg = static_cast<u16>(nm::view::IntroEntryView(nm::intro_entry_now()).camera_page());
            native::cam_start_menu_move(0, cam_pg + 1);
            nm::intro_tick_count() = nm::intro_tick_count() + 1;
        }
        break;
    case 0x19:
    case 0x27: {
        s32 intro_entry = nm::intro_entry_now();
        if (*P<s8>(P<void>(intro_entry) + 0x1) == 2) {
            if (nm::intro_tick_count() == 0) {
                s32 sound_id = ((-(s32)(*P<u8>(P<void>(intro_entry) + 0x0) != 0x19)) & 0x415) | 0x414;
                play_sound_and_inc_tick(sound_id);
            } else {
                s32 entry = (*P<u8>(P<void>(intro_entry) + 0x0) == 0x19) ? 3 : 4;
                native::aud_tick_intro_sound(entry, script_frame, 1);
            }
        }
        break;
    }
    case 0x1C:
        if (nm::view::IntroEntryView(nm::intro_entry_now()).step() == 2 && nm::intro_tick_count() == 0) {
            play_sound_and_inc_tick(0x418);
        }
        break;
    case 0x1D:
        if (nm::intro_tick_count() == 0 && script_frame >= 0x14) {
            native::tfs_trigger_effect_group(0);
            nm::intro_tick_count() = nm::intro_tick_count() + 1;
        }
        break;
    case 0x2B:
        if (nm::view::IntroEntryView(nm::intro_entry_now()).step() == 2 && nm::intro_tick_count() == 0) {
            play_sound_and_inc_tick(0x414);
        }
        break;
    case 0x2E: {
        s32 tick = nm::intro_tick_count();
        s32 tick_p1 = tick + 1;
        if (tick < 3 && script_frame >= (tick_p1 * 0xA)) {
            if (tick == 2) {
                nm::scene_fade_value() = 0x80;
            }
            s32 entry = nm::intro_entry_now();
            s32 cam_pg = *P<u16>(P<void>(entry) + 0x6);
            nm::intro_tick_count() = tick_p1;
            native::cam_start_menu_move(0, cam_pg + tick_p1);
        }
        break;
    }
    case 0x34:
        if (nm::intro_tick_count() == 0 && script_frame >= 0xF) {
            s32 cam_pg = static_cast<u16>(nm::view::IntroEntryView(nm::intro_entry_now()).camera_page());
            native::cam_start_menu_move(0, cam_pg + 1);
            nm::intro_tick_count() = nm::intro_tick_count() + 1;
        }
        break;
    case 0x81:
        if (nm::view::IntroEntryView(nm::intro_entry_now()).step() != 0) {
            nm::intro_song_choice() = 2;
            s32 x;
            if (script_frame < 0x28) {
                x = (0x14 - (script_frame % 20)) * 0x30;
            } else if (script_frame < 0x32) {
                x = (script_frame - 0x28) * 0x18;
            } else {
                x = 0xF0;
            }
            native::hooks_sprite_request(0xF511, x, 0x78, 0x30, 0x801);
        } else {
            u16 lvl = nm::intro_credits_level();
            nm::intro_song_choice() = 0;
            nm::intro_credits_level() = (u16)(lvl + 1u);
        }
        break;
    // Credits roll scene.
    case 0x82: {
        s32 entry = nm::intro_entry_now();
        nm::intro_skippable() = 1;
        if (*P<s8>(P<void>(entry) + 0x1) == 0) {
            nm::credits_start_time() = nm::intro_start();
        }
        s32 res = native::gea_draw_credits_roll();
        if (res != -1) {
            if (res == 1) {
                s32 lvl = nm::ref<s16>(nm::addr::intro_credits_level);
                if (lvl < 0xA) {
                    nm::intro_credits_level() = (u16)(lvl + 1);
                }
            } else {
                s32 lvl = nm::ref<s16>(nm::addr::intro_credits_level);
                if (lvl != 0) {
                    nm::intro_credits_level() = (u16)(lvl - 1);
                }
            }
        } else {
            nm::intro_entry_index() = nm::intro_entry_index() + 1;
        }
        break;
    }
    case 0x83:
        nm::intro_song_choice() = -2;
        break;
    case 0x84:
        if (nm::intro_tick_count() == 0 && script_frame >= 0xDC) {
            play_sound_and_inc_tick(0x420);
        }
        break;
    }

    native::glc_set_intro_light(-1);
}

// func_8011A9C8 (item_gallery_page_run)
// Per-frame handler for the editor's item gallery (5-wide photo grid): runs any pending page
// step, moves the cursor with the D-pad, turns pages with L/R, refreshes the photo previews, and
// handles A (select) and B (back).
void gce_item_gallery_page_run(s32 editor) {
    s32 gallery_page_step = nm::gallery_page_step();
    u32 step_minus_1 = (u32)(gallery_page_step - 1);
    // Pending page-step handlers run instead of input.
    if (step_minus_1 < 5u) {
        switch (gallery_page_step) {
        case 1:
            native::gta_item_gallery_hide_frame(editor);
            break;
        case 2:
            native::htm_build_item_gallery(editor);
            break;
        case 3:
            native::gta_close_item_gallery();
            break;
        case 4:
            native::chs_item_gallery_rebuild_frame();
            break;
        case 5: {
            s32 page = nm::view::EditorStateView(editor).page();
            s32 back_page = nm::view::EditorPageView(page).back_page();
            nm::view::EditorStateView(editor).page() = back_page;
            break;
        }
        }
        return;
    }

    s32 turn_delay = nm::gallery_turn_delay();
    if (turn_delay > 0) {
        s32 next_delay = turn_delay - 1;
        nm::gallery_turn_delay() = (s8)next_delay;
        s32 shifted = (s32)((u32)next_delay << 0x18);
        if (shifted == 0) {
            native::misc_wait_for_graphics_thread();
            s32 gp = nm::gallery_page();
            s32 gpc = nm::gallery_page_count();
            s32 gp_p1 = gp + 1;
            u8 page_buf[0x30];
            native::eng_format_string_host(page_buf, sizeof(page_buf), (s32)nm::addr::fmt_page_counter, gp_p1, gpc);

            native::gwm_make_text_widget_host(1, 0x39, 0xFA, 0xBE, 0xE, 0x10, page_buf, 5, 0x37, -1);

            native::gwm_menu_widget_command(1, 0x39, 0, 0x8005, 0, 0);

            s32 gp2 = nm::gallery_page();
            s32 count = native::roster_caw_photo_grid(gp2, (s32)nm::addr::gallery_item_slots, 1);
            s32 page_2 = nm::view::EditorStateView(editor).page();
            s32 cursor = nm::view::EditorPageView(page_2).cursor();
            nm::parameter_points_left() = count;
            if (cursor >= count) {
                nm::view::EditorPageView(page_2).cursor() = count - 1;
            }
            nm::page_input_delay() = 0xA;
        }
        return;
    }

    s32 page_3 = nm::view::EditorStateView(editor).page();
    s32 cursor_item = nm::gallery_cursor_item();
    s32 cursor_2 = nm::view::EditorPageView(page_3).cursor();
    native::roster_caw_photo_preview(cursor_2, cursor_item, 1);

    s32 page_4 = nm::view::EditorStateView(editor).page();
    s32 repeating = nm::view::EditorStateView(editor).repeating();
    s32 cursor_3 = nm::view::EditorPageView(page_4).cursor();
    s32 cursor_plus_5 = cursor_3 + 5;
    // D-pad: move within the grid, wrapping at the edges of each row and column.
    if ((repeating & 0x400) != 0) {
        if (cursor_plus_5 < nm::parameter_points_left()) {
            nm::view::EditorPageView(page_4).cursor() = cursor_plus_5;
        } else {
            s32 over_5 = cursor_3 / 5;
            nm::view::EditorPageView(page_4).cursor() = cursor_3 % 5;
        }
    }

    if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0u) {
        s32 page_5 = nm::view::EditorStateView(editor).page();
        s32 cursor_4 = nm::view::EditorPageView(page_5).cursor();
        s32 cursor_minus_5 = cursor_4 - 5;
        if (cursor_minus_5 < 0) {
            s32 ppl = nm::parameter_points_left();
            s32 rows = (ppl - 1) / 5;
            s32 over_5_2 = nm::view::EditorPageView(page_5).cursor() / 5;
            s32 mod_5 = nm::view::EditorPageView(page_5).cursor() % 5;
            nm::view::EditorPageView(page_5).cursor() = (rows * 5) + mod_5;

            s32 page_6 = nm::view::EditorStateView(editor).page();
            s32 cursor_5 = nm::view::EditorPageView(page_6).cursor();
            if (cursor_5 >= ppl) {
                nm::view::EditorPageView(page_6).cursor() = cursor_5 - 5;
            }
        } else {
            nm::view::EditorPageView(page_5).cursor() = cursor_minus_5;
        }
    }

    if ((nm::view::EditorStateView(editor).repeating() & 0x200u) != 0u) {
        s32 page_7 = nm::view::EditorStateView(editor).page();
        nm::view::EditorPageView(page_7).cursor() = nm::view::EditorPageView(page_7).cursor() - 1;
        s32 page_8 = nm::view::EditorStateView(editor).page();
        s32 cursor_7 = nm::view::EditorPageView(page_8).cursor();
        s32 cp5_2 = cursor_7 + 5;
        s32 q = cp5_2 / 5;
        if ((q * 5) == (cp5_2 - 4)) {
            nm::view::EditorPageView(page_8).cursor() = cp5_2;
            s32 page_9 = nm::view::EditorStateView(editor).page();
            s32 ppl_2 = nm::parameter_points_left();
            s32 cursor_8 = nm::view::EditorPageView(page_9).cursor();
            if (ppl_2 < cursor_8) {
                nm::view::EditorPageView(page_9).cursor() = ppl_2 - 1;
            }
        }
    }

    s32 repeating_4 = nm::view::EditorStateView(editor).repeating();
    if ((repeating_4 & 0x100) != 0) {
        s32 page_10 = nm::view::EditorStateView(editor).page();
        nm::view::EditorPageView(page_10).cursor() = nm::view::EditorPageView(page_10).cursor() + 1;
        s32 page_11 = nm::view::EditorStateView(editor).page();
        s32 cursor_10 = nm::view::EditorPageView(page_11).cursor();
        s32 cp5_3 = cursor_10 + 5;
        s32 q = cp5_3 / 5;
        if (cp5_3 == (q * 5)) {
            nm::view::EditorPageView(page_11).cursor() = cursor_10 - 5;
        }
        s32 page_12 = nm::view::EditorStateView(editor).page();
        s32 ppl_3 = nm::parameter_points_left();
        s32 cursor_11 = nm::view::EditorPageView(page_12).cursor();
        if (cursor_11 >= ppl_3) {
            s32 over_5_3 = nm::view::EditorPageView(page_12).cursor() / 5;
            nm::view::EditorPageView(page_12).cursor() = over_5_3 * 5;
        }
    }

    s32 page_13 = nm::view::EditorStateView(editor).page();
    s32 cursor_12 = nm::view::EditorPageView(page_13).cursor();
    // Cursor moved: tick sound and photo preview update.
    if (cursor_12 != cursor_3) {
        native::menu_play_sound_panned(0x401, 0x80);
        native::roster_caw_photo_preview(cursor_3, 0, 0);
    }

    s32 pressed = nm::view::EditorStateView(editor).pressed();
    s32 pressed_bit5 = pressed & 0x20;
    bool page_turned = false;
    // L / R: turn the gallery page.
    if (pressed_bit5 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        u32 gp_u8 = nm::ref<u8>(nm::addr::gallery_page);
        s32 gp_m1 = (s32)(gp_u8 - 1u);
        nm::gallery_page() = (s8)gp_m1;
        if ((gp_m1 & 0x80) != 0) {
            s32 last_pg = (s32)nm::gallery_page_count() - 1;
            nm::gallery_page() = (s8)last_pg;
        }
        page_turned = true;
    } else {
        s32 pressed_bit4 = pressed & 0x10;
        if (pressed_bit4 != 0) {
            native::menu_play_sound_panned(0x407, 0x80);
            u32 gp_u8_2 = nm::ref<u8>(nm::addr::gallery_page);
            s32 gpc_2 = nm::gallery_page_count();
            s32 gp_p1 = (s32)(gp_u8_2 + 1u);
            nm::gallery_page() = (s8)gp_p1;
            s32 in_range = ((s32)(s8)gp_p1) < gpc_2;
            if (in_range == 0) {
                nm::gallery_page() = 0;
            }
            page_turned = true;
        }
    }

    // After a page turn: rebuild the photo grid; then handle A and B.
    if (page_turned) {
        native::roster_caw_photo_grid(0, (s32)nm::addr::gallery_item_slots, 0);
        native::gwm_menu_widget_command(1, 0x3A, 0, 0x80, 0, 1);
        nm::gallery_turn_delay() = 5;
    } else {
        s32 page_14 = nm::view::EditorStateView(editor).page();
        s32 gp_3 = nm::gallery_page();
        s32 cursor_13 = nm::view::EditorPageView(page_14).cursor();
        s32 pressed_2 = nm::view::EditorStateView(editor).pressed();
        s32 slot_val = *P<s8>(nm::addr::gallery_item_slots + (u32)((gp_3 * 0x19) + cursor_13));
        nm::gallery_cursor_item() = slot_val;

        s32 pressed_bit15 = pressed_2 & 0x8000;
        if (pressed_bit15 != 0) {
            native::menu_play_sound_panned(0x402, 0x80);
            P<void> preview_actors(nm::view::EditorStateView(editor).actors());
            nm::view::SceneActorView(preview_actors).wanted_photo() = (s8)nm::gallery_cursor_item();
            P<void> preview_actors_2(nm::view::EditorStateView(editor).actors());
            nm::view::SceneActorView(preview_actors_2).built_photo() = (s8)nm::gallery_cursor_item();
            nm::gallery_page_step() = 3;
            return;
        }
        s32 pressed_bit14 = pressed_2 & 0x4000;
        if (pressed_bit14 != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            nm::gallery_page_step() = 3;
        }
    }
}

// func_80107E4C (ai_plan_82_85_ground_move)
// Computer-player plans 82-85 (attack a man on the ground): walks to the chosen end of the
// downed opponent, waits to be lined up, performs the ground move and finishes, dropping the plan
// if the opponent gets up or the situation changes.
void gce_ai_plan_82_85_ground_move(void) {
    auto advance_plan_step = [&](s32 ai_rec) {
        u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_rec).plan_step());
        s32 next_step = (s32)(cur_step + 1u);
        nm::view::AiRecordView(ai_rec).plan_step() = next_step;    };

    auto hold_a_and_advance = [&](s32 ai_rec) {
        u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_rec).plan_step());
        nm::view::AiRecordView(ai_rec).buttons_held() = static_cast<u16>((s16)0x8000);        s32 next_step = (s32)(cur_step + 1u);
        nm::view::AiRecordView(ai_rec).plan_step() = next_step;    };

    s32 ai_record_3 = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_record_3).plan_step());
    s32 plan_step_off = (s32)(plan_step * 4u);
    if (plan_step < 8u) {
        switch (plan_step) {
        // Steps 0-1: validate the situation and choose where to stand.
        case 0: {
            s32 ai_record_2 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 target_situation = nm::view::AiRecordView(ai_record_2).target_situation();
            nm::view::AiRecordView(ai_record_2).step_counter() = 0;
            nm::view::AiRecordView(ai_record_2).follow_up_plan() = 0;
            if (target_situation == 0xF) {
                s32 wrestler_6 = nm::ref<s32>(nm::addr::ai_target_now);
                if ((nm::view::WrestlerView(wrestler_6).flags_80() & 0x10u) != 0u) {
                    s32 plan = nm::view::AiRecordView(ai_record_2).plan();
                    nm::view::AiRecordView(ai_record_2).follow_up_plan() = (s16)plan;
                    native::ai_set_plan(0x16);
                } else {
                    s32 next_step = nm::view::AiRecordView(ai_record_2).plan_step() + 1;
                    nm::view::AiRecordView(ai_record_2).plan_step() = next_step;
                }
            } else {
                native::ai_set_plan(0);
            }
            break;
        }
        case 1: {
            auto set_step_2_hold_2 = [&]() {
                s32 ai_rec5 = nm::ref<s32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ai_rec5).buttons_held() = 2;
                nm::view::AiRecordView(ai_rec5).plan_step() = 2u;
            };
            auto set_step_4 = [&]() {
                s32 ai_rec10 = nm::ref<s32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ai_rec10).plan_step() = 4;
            };

            s32 ai_record_4 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 plan_2 = nm::view::AiRecordView(ai_record_4).plan();
            if (plan_2 == 0x52 || plan_2 == 0x54) {
                if (plan_2 == 0x52) {
                }
                s32 wrestler = nm::ref<s32>(nm::addr::ai_target_now);
                s32 flags_8a_bit0 = (s32)nm::view::WrestlerView(wrestler).flags_8a() & 1;
                if (flags_8a_bit0 != 0) {
                    set_step_2_hold_2();
                } else {
                    set_step_4();
                }
            } else if (plan_2 == 0x53 || plan_2 == 0x55) {
                if (plan_2 == 0x55) {
                }
                s32 wrestler_2 = nm::ref<s32>(nm::addr::ai_target_now);
                s32 flags_8a_bit0_2 = (s32)nm::view::WrestlerView(wrestler_2).flags_8a() & 1;
                if (flags_8a_bit0_2 != 0) {
                    set_step_4();
                } else {
                    set_step_2_hold_2();
                }
            } else if (plan_2 < 0x54) {
            } else {
            }
            break;
        }
        case 2: {
            s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_situation = nm::view::AiRecordView(ai_record_11).own_situation();
            if (own_situation != 0x35) {
                native::ai_set_plan(0);
            } else {
                advance_plan_step(ai_record_11);
            }
            break;
        }
        case 3: {
            s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_situation_2 = nm::view::AiRecordView(ai_record_11).own_situation();
            s32 own_situation_below_48 = own_situation_2 < 0x30;
            if (own_situation_2 != 0x2F) {
                if (own_situation_below_48 != 0) {
                    if (own_situation_2 != 1) {
                        native::ai_set_plan(0);
                    } else {
                        advance_plan_step(ai_record_11);
                    }
                } else {
                    if (own_situation_2 != 0x35) {
                        native::ai_set_plan(0);
                    }
                }
            } else {
            }
            break;
        }
        // Step 4: close in on the spot.
        case 4: {
            s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 target_situation_2 = nm::view::AiRecordView(ai_record_11).target_situation();
            if (target_situation_2 != 0xF) {
                native::ai_set_plan(0);
                break;
            }
            s32 wrestler_3 = nm::ref<s32>(nm::addr::ai_wrestler_now);
            if (nm::view::WrestlerView(wrestler_3).apron_stick_bits() != 0u) {
                s32 sc_p1 = nm::view::AiRecordView(ai_record_11).step_counter() + 1;
                nm::view::AiRecordView(ai_record_11).step_counter() = sc_p1;
                if (sc_p1 >= 0x10) {
                    hold_a_and_advance(ai_record_11);
                    break;
                }
            }

            s32 ai_record_6 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 ang_diff = native::math_angle_difference(nm::view::AiRecordView(ai_record_6).heading(), nm::view::WrestlerView(nm::ai_target_now()).facing());
            s32 magnitude_2 = native::math_iabs(ang_diff);

            ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 plan_3 = nm::view::AiRecordView(ai_record_11).plan();
            if (plan_3 == 0x52 || plan_3 == 0x55) {
                s32 angle_close = magnitude_2 < 0x31C;
                if (plan_3 == 0x52) {
                }
                if (angle_close != 0) {
                    s32 ai_record_7 = nm::ref<s32>(nm::addr::ai_record_now);
                    u32 ps3 = static_cast<u32>(nm::view::AiRecordView(ai_record_7).plan_step());
                    nm::view::AiRecordView(ai_record_7).buttons_held() = (s16)0x8000;
                    nm::view::AiRecordView(ai_record_7).plan_step() = ps3 + 1u;
                } else if (magnitude_2 >= 0x6E4) {
                    s32 ai_record_8 = nm::ref<s32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(ai_record_8).buttons_held() = 4;
                    nm::view::AiRecordView(ai_record_8).plan_step() = 6u;
                } else {
                    s32 wrestler_5 = nm::ref<s32>(nm::addr::ai_target_now);
                    s32 oct2 = native::math_angle_octant(nm::view::WrestlerView(wrestler_5).facing());
                    s32 ai_record_12 = nm::ref<s32>(nm::addr::ai_record_now);
                    s32 idx = (oct2 ^ 4) & 0xFFFF;
                    u16 stick_bits = *P<u16>(nm::addr::direction_stick_bits + (u32)(idx * 2));
                    nm::view::AiRecordView(ai_record_12).buttons_held() = stick_bits;
                }
            } else if (plan_3 == 0x53 || plan_3 == 0x54) {
                if (magnitude_2 >= 0x4E4) {
                    hold_a_and_advance(ai_record_11);
                } else if (magnitude_2 < 0x11C) {
                    nm::view::AiRecordView(ai_record_11).buttons_held() = 4;
                    nm::view::AiRecordView(ai_record_11).plan_step() = 6u;
                } else {
                    s32 wrestler_4 = nm::ref<s32>(nm::addr::ai_target_now);
                    s32 oct = native::math_angle_octant(nm::view::WrestlerView(wrestler_4).facing());
                    s32 ai_record_12 = nm::ref<s32>(nm::addr::ai_record_now);
                    s32 idx = oct & 0xFFFF;
                    u16 stick_bits = *P<u16>(nm::addr::direction_stick_bits + (u32)(idx * 2));
                    nm::view::AiRecordView(ai_record_12).buttons_held() = stick_bits;
                }
            } else {
                s32 angle_close = magnitude_2 < 0x31C;
            }
            break;
        }
        case 5: {
            s32 ai_record_9 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_situation_3 = nm::view::AiRecordView(ai_record_9).own_situation();
            if (own_situation_3 != 0x39) {
                native::ai_set_plan(0);
            }
            break;
        }
        // Steps 6-7: perform the move and end the plan.
        case 6: {
            s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_situation_4 = nm::view::AiRecordView(ai_record_11).own_situation();
            s32 below_3 = own_situation_4 < 3;
            if (own_situation_4 > 0) {
                if (below_3 == 0) {
                    if (own_situation_4 != 0x2A) {
                        native::ai_set_plan(0);
                    } else {
                        advance_plan_step(ai_record_11);
                    }
                } else {
                    nm::view::AiRecordView(ai_record_11).buttons_held() = 4;
                }
            } else {
                native::ai_set_plan(0);
            }
            break;
        }
        case 7: {
            s32 ai_record = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_situation_5 = nm::view::AiRecordView(ai_record).own_situation();
            s32 below_3 = own_situation_5 < 3;
            if (own_situation_5 != 2) {
                if (below_3 != 0) {
                    if (own_situation_5 != 1) {
                        native::ai_set_plan(0);
                    } else {
                        nm::view::AiRecordView(ai_record).plan_step() = 4;
                    }
                } else {
                    if (own_situation_5 != 0x2A) {
                        native::ai_set_plan(0);
                    }
                }
            } else {
            }
            break;
        }
        }
    } else {
    }
}

// func_80108C54 (run_menu_frame)
// Runs one frame of the front-end menus: handles pending screen changes and page colour fades,
// runs the menu main loop, updates and draws the row objects of every active screen, then draws
// sprites, page decoration and the backdrop and ages the sprite cache. Returns the
// front-end result for this frame.
s32 gce_run_menu_frame(void) {
    s32 menu_pulse = nm::menu_pulse();
    s32 next_pulse = ((menu_pulse & 0x80) != 0) ? (menu_pulse - 0x10) : (menu_pulse - 4);
    nm::menu_pulse() = (u8)next_pulse;

    s32 menu_pulse_2 = nm::menu_pulse();
    s32 pulse_level = ((menu_pulse_2 & 0x80) != 0) ? ((0xFF - menu_pulse_2) * 2) : (menu_pulse_2 * 2);
    nm::menu_pulse_level() = (s8)pulse_level;

    s32 menu_display_lists = nm::menu_display_lists();
    s32 word_80147f2c = nm::menu_main_page_change_ready();
    s32 buffer_bank = nm::menu_buffer_bank() ^ 1;
    P<void> dl_base = P<void>((u32)menu_display_lists + (u32)(buffer_bank * 0x9000));
    nm::menu_buffer_bank() = buffer_bank;
    s32 menu_vertices = nm::menu_vertices();
    nm::menu_display_list() = dl_base;
    nm::view::GfxView(dl_base).w1() = 0;
    P<void> new_menu_display_list = dl_base + 8;
    nm::menu_display_list() = new_menu_display_list;
    nm::menu_vertex_cursor() = menu_vertices + (buffer_bank * 0x5000);
    nm::view::GfxView(dl_base).w0() = (s32)0xDF000000u;

    // A screen change is pending.
    if (word_80147f2c != 0) {
        s32 cur_screen = nm::menu_screen();
        s32 screen_below_2 = cur_screen < 2;
        if (cur_screen == 1) {
            s32 pending_page_change_u8 = static_cast<u8>(nm::pending_page_change());
            s32 new_menu_screen = (s32)(s8)pending_page_change_u8;
            nm::menu_screen() = (s16)new_menu_screen;
            native::otf_open_main_menu_page((s32)(s8)pending_page_change_u8);
            s32 pending_page_change_u8_2 = static_cast<u8>(nm::pending_page_change());
            s32 byte_800f2970 = nm::menu_backdrop_shown();
            nm::page_colour() = 1;
            nm::menu_main_page_change_ready() = 0;
            nm::menu_byte_9461() = (s8)(pending_page_change_u8_2 + 4);
            if (byte_800f2970 != 0) {
                native::menu_show_backdrop(1);
            }
        } else {
            if (screen_below_2 == 0) {
                nm::menu_main_page_change_ready() = 0;
            }
        }
    }

    s32 page_colour = nm::page_colour();
    // Page colour fade in or out.
    if (page_colour != 0) {
        s32 next_colour_frames = nm::page_colour_frames() + 1;
        nm::page_colour_frames() = next_colour_frames;
        s32 inv_colour = ~page_colour;
        if (page_colour < 0) {
            s32 colour_cam_off = inv_colour * 4;
            s32 from_page = *P<s16>(nm::addr::menu_page_colour_camera_from + (u32)colour_cam_off);
            s32 to_page = *P<s16>(nm::addr::menu_page_colour_camera_to + (u32)colour_cam_off);
            native::cam_start_menu_move(from_page, to_page);
            nm::page_colour() = 0;
            nm::page_colour_frames() = 0;
        } else {
            native::brc_step_menu_backdrop();
            if ((s32)nm::page_colour() == 1) {
                s32 menu_byte_9461 = nm::menu_byte_9461();
                s32 menu_byte_9461_times_4 = menu_byte_9461 * 4;
                s32 from_page_2;
                s32 to_page_2;
                if (menu_byte_9461 >= 0) {
                    from_page_2 = *P<s16>(nm::addr::menu_page_change_camera_from + (u32)menu_byte_9461_times_4);
                    to_page_2 = *P<s16>(nm::addr::menu_page_change_camera_to + (u32)menu_byte_9461_times_4);
                } else {
                    s32 pending_page_change = nm::pending_page_change();
                    s32 pending_page_change_times_4 = pending_page_change * 4;
                    from_page_2 = *P<s16>(nm::addr::menu_pending_change_camera_from + (u32)pending_page_change_times_4);
                    to_page_2 = *P<s16>(nm::addr::menu_pending_change_camera_to + (u32)pending_page_change_times_4);
                }
                native::cam_start_menu_move(from_page_2, to_page_2);
                u32 menu_screen_u16 = static_cast<u16>(nm::menu_screen());
                u32 page_colour_u8 = static_cast<u8>(nm::page_colour());
                nm::menu_screen() = 0x29;
                nm::menu_screen_after_camera_move() = (u16)menu_screen_u16;
                nm::page_colour() = (s8)(page_colour_u8 + 1);
            } else {
                s32 move_menu_camera_result = native::cam_move_menu(-1, -1);
                if (move_menu_camera_result == 0) {
                    s32 new_menu_screen_2 = nm::menu_screen_after_camera_move();
                    nm::page_colour() = 0;
                    nm::page_colour_frames() = 0;
                    nm::menu_screen() = (s16)new_menu_screen_2;
                }
            }
        }
    } else {
        // Menu logic, then update the row objects of each screen.
        native::menus_main_loop();
    }

    s32 i = 0;
    s32 menu_screen_times_312 = (s32)nm::menu_screen() * 0x138;
    s32 menu_screen = menu_screen_times_312 + (s32)nm::addr::menu_records;
    s32 cursor = nm::view::MenuScreenView(menu_screen).cursor();
    s32 rows = static_cast<s32>(P<void>(nm::view::MenuScreenView(menu_screen).rows()).a);
    s32 menu_screen_2 = (s32)nm::addr::menu_records;
    P<void> record_at(nm::addr::menu_screen_0_draw_state);
    nm::menu_cursor_row() = rows + (cursor * 0x88);

    do {
        s32 screen_draw_flags = (i == (s32)nm::menu_screen());
        s32 is_overlay_screen = (u32)(i - 0x26) < 2U;
        if (is_overlay_screen != 0) {
            screen_draw_flags |= 0x10;
        }
        s32 update_page_row_objects_result = native::gea_update_page_row_objects(menu_screen_2, screen_draw_flags);
        if ((update_page_row_objects_result == 0) && (screen_draw_flags == 0)) {
            nm::view::MenuScreenView(menu_screen_2).draw_state() = 0;
        } else {
            s32 page_entry = static_cast<s32>(P<void>(nm::view::MenuScreenView(menu_screen_2).page_entry()).a);
            s32 page_entry_count = *P<u8>(P<void>(page_entry) + 0x4);
            s32 menu_row = static_cast<s32>(P<void>(nm::view::MenuScreenView(menu_screen_2).rows()).a);
            s32 j = 0;
            if (page_entry_count > 0) {
                s32 more_rows;
                do {
                    s32 row_draw_flags = native::menu_row_draw_flags(j, menu_row, menu_screen_2, screen_draw_flags);
                    s32 scale = nm::ref<s32>(nm::addr::menu_row_scale);
                    nm::MenuRowPlacement row_place{};
                    native::hooks_update_menu_row_host(menu_row, row_draw_flags, &row_place, nm_arg<f32>(scale), menu_screen_2);
                    native::gam_place_and_draw_menu_row_host(menu_row, &row_place, row_draw_flags, j, i);
                    s32 page_entry_2 = static_cast<s32>(P<void>(nm::view::MenuScreenView(menu_screen_2).page_entry()).a);
                    j += 1;
                    more_rows = j < (s32)*P<u8>(P<void>(page_entry_2) + 0x4);
                    menu_row += 0x88;
                } while (more_rows != 0);
            }
        }
        i += 1;
        record_at += 0x138;
        menu_screen_2 += 0x138;
    } while (i < 0x2B);

    s32 front_end_mode = nm::front_end_mode();
    if (front_end_mode == 0) {
        s32 front_end_sequence = nm::front_end_sequence();
        if (front_end_sequence == 0) {
            s32 screen_fade = nm::screen_fade();
            if (screen_fade <= 0) {
                s32 screen_fade_plus_16 = screen_fade + 0x10;
                nm::screen_fade() = screen_fade_plus_16;
                if (screen_fade_plus_16 > 0) {
                    nm::screen_fade() = 0;
                }
            } else {
                s32 next_screen_fade = screen_fade - 0x20;
                nm::screen_fade() = next_screen_fade;
                if (next_screen_fade < 0) {
                    nm::screen_fade() = 0;
                }
            }
        }
    }

    // Sprites and page decoration.
    native::hooks_menu_sprites((s32)nm::addr::menu_display_list, (s32)nm::screen_fade());
    s32 screen = nm::menu_screen();
    native::htm_draw_menu_page_decoration(P<P<void>>(nm::addr::menu_display_list), screen);

    s32 front_end_mode_2 = nm::front_end_mode();
    u32 front_end_mode_plus_10 = (u32)(front_end_mode_2 + 0xA);
    // Leaving the menus: finish fades and release what the menus own.
    if (front_end_mode_2 != 0) {
        if (front_end_mode_plus_10 < 0xAU) {
            switch (front_end_mode_2) {
            case -2:
                nm::game_loop_route_flags() = 0x12;
                break;
            case -1:
                nm::game_loop_route_flags() = 3;
                break;
            case -3:
                nm::game_loop_route_flags() = 6;
                break;
            case -8:
            case -4:
                nm::game_loop_route_flags() = 0x22;
                break;
            case -5: {
                s32 match_flags = nm::match_flags();
                nm::game_loop_route_flags() = 1;
                s32 new_match_flags = match_flags | 0x08000000;
                nm::match_flags() = new_match_flags;
                break;
            }
            case -6: {
                s32 match_flags = nm::match_flags();
                nm::game_loop_route_flags() = 1;
                s32 new_match_flags = match_flags | 0x02000000;
                nm::match_flags() = new_match_flags;
                break;
            }
            case -7:
                nm::game_loop_route_flags() = 0x40;
                break;
            case -9:
                nm::game_loop_route_flags() = 0x18;
                break;
            case -10:
                nm::game_loop_route_flags() = 2;
                break;
            }
        } else {
            nm::game_loop_route_flags() = 0x12;
        }
        if ((s32)nm::menu_backdrop_shown() != 0) {
            native::awa_free_menu_backdrop();
            native::menu_show_backdrop(0);
            nm::menu_backdrop_shown() = 0;
        }
        return -1;
    } else {
        native::tfs_age_sprite_cache();
        return 0;
    }
}

// func_80135728 (set_up_match_slots)
// Fills the four match slots (superstar, costume, controller) for the match about to start,
// from the source that fits the menu context: exhibition picks, card entry, story cast,
// tournament bracket entrants or title match. With clear set, the slots are emptied first.
void gce_set_up_match_slots(s32 clear) {
    s32 context = native::ovl_menu_context();
    nm::vs_card_moving() = 0;
    nm::vs_card_cursor() = 0;
    // Start from empty slots or from the bracket entrants' saved picks.
    if (clear != 0) {
        native::awa_clear_match_slots();
    } else if (context == 0xE) {
        native::wh_copy_pick_extra_to_slot((s32)nm::bracket_entrant_a(), 0);
        native::wh_copy_pick_extra_to_slot((s32)nm::bracket_entrant_b(), 1);
    } else {
        if (context != 8) {
            native::ovl_reset_pick_extra(P<void>(nm::addr::slot_extras));
            native::ovl_reset_pick_extra(P<void>(nm::addr::slot_extras_1));
            native::ovl_reset_pick_extra(P<void>(nm::addr::slot_extras_2));
            native::ovl_reset_pick_extra(P<void>(nm::addr::slot_extras_3));
        }
    }

    s32 match_type_bit20 = nm::match_type() & 0x100000;
    s32 context_below_16 = (u32)context < 0x10U;
    if (match_type_bit20 != 0) {
        return;
    }

    s32 context_times_4 = context * 4;
    bool do_bracket_setup = false;
    // Source of the slots by menu context.
    if (context_below_16 != 0) {
        switch (context) {
        case 3:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
            do_bracket_setup = true;
            break;
        case 0:
        case 1:
        case 5:
        case 6: {
            s32 picks_count = native::core_count_picks();
            if (picks_count == 0) {
                s32 match_type = nm::match_type();
                if ((match_type & 1) != 0) {
                    nm::picks_wanted() = 2;
                } else if ((match_type & 0x202) == 0) {
                    nm::picks_wanted() = 3;
                } else if (!(context == 1 && (match_type & 0x20200) == 0x20200 &&
                             (match_type & 0x50000) == 0 && nm::picks_wanted() == 0)) {
                    nm::picks_wanted() = 4;
                }
            }
            break;
        }
        case 4: {
            s32 picks_count_2 = native::core_count_picks();
            if (picks_count_2 == 0) {
                s32 match_type_bit0 = nm::match_type() & 1;
                if (match_type_bit0 != 0) {
                    nm::picks_wanted() = 3;
                } else {
                    nm::picks_wanted() = 4;
                }
            }
            break;
        }
        case 7:
            nm::picks_wanted() = 4;
            break;
        case 2: {
            s32 match_type_2 = nm::match_type();
            nm::vs_card_cursor() = 1;
            if ((match_type_2 & 0x80) != 0) {
                if ((match_type_2 & 1) != 0) {
                    s32 off = (s32)nm::card_preset() * 0x22;
                    nm::view::PresetRecordView preset(nm::addr::card_entries + static_cast<u32>(off));
                    native::wh_put_player_1_superstar_in_slot(0, (s32)preset.superstar(1u), (s32)preset.costume(1u));
                    off = (s32)nm::card_preset() * 0x22;
                    preset = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off));
                    native::wh_put_player_1_superstar_in_slot(1, (s32)preset.superstar(2u), (s32)preset.costume(2u));
                    off = (s32)nm::card_preset() * 0x22;
                    preset = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off));
                    s32 id = preset.superstar(0u);
                    s32 costume = preset.costume(0u);
                    native::wh_put_player_1_superstar_in_slot(2, id, costume);
                    nm::match_slot_superstar_3() = -1;
                    break;
                }
                s32 off = (s32)nm::card_preset() * 0x22;
                nm::view::PresetRecordView preset(nm::addr::card_entries + static_cast<u32>(off));
                native::wh_put_player_1_superstar_in_slot(0, (s32)preset.superstar(1u), (s32)preset.costume(1u));
                off = (s32)nm::card_preset() * 0x22;
                preset = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off));
                native::wh_put_player_1_superstar_in_slot(1, (s32)preset.superstar(2u), (s32)preset.costume(2u));
                off = (s32)nm::card_preset() * 0x22;
                preset = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off));
                native::wh_put_player_1_superstar_in_slot(2, (s32)preset.superstar(3u), (s32)preset.costume(3u));
                off = (s32)nm::card_preset() * 0x22;
                preset = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off));
                s32 slot3_superstar = preset.superstar(0u);
                u32 slot3_costume = preset.costume(0u);
                native::wh_put_player_1_superstar_in_slot(3, slot3_superstar, (s32)slot3_costume);
                break;
            }
            s32 off = (s32)nm::card_preset() * 0x22;
            nm::view::PresetRecordView preset(nm::addr::card_entries + static_cast<u32>(off));
            native::wh_put_player_1_superstar_in_slot(0, (s32)preset.superstar(0u), (s32)preset.costume(0u));
            off = (s32)nm::card_preset() * 0x22;
            preset = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off));
            native::wh_put_player_1_superstar_in_slot(1, (s32)preset.superstar(1u), (s32)preset.costume(1u));
            if ((nm::match_type() & 0x20E) != 0) {
                off = (s32)nm::card_preset() * 0x22;
                preset = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off));
                native::wh_put_player_1_superstar_in_slot(2, (s32)preset.superstar(2u), (s32)preset.costume(2u));
                if ((nm::match_type() & 0x202) != 0) {
                    off = (s32)nm::card_preset() * 0x22;
                    preset = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off));
                    s32 slot3_superstar = preset.superstar(3u);
                    u32 slot3_costume = preset.costume(3u);
                    native::wh_put_player_1_superstar_in_slot(3, slot3_superstar, (s32)slot3_costume);
                } else {
                    nm::match_slot_superstar_3() = -1;
                }
            } else {
                nm::match_slot_superstar_3() = -1;
                nm::match_slot_superstar_2() = -1;
            }
            break;
        }
        case 15: {
            s32 match_type_bit1 = nm::match_type() & 2;
            s32 slot;
            s32 pick;
            if (match_type_bit1 != 0) {
                native::wh_put_pick_in_slot_as(0, 0, 1);
                native::wh_put_pick_in_slot_as(1, 1, 1);
                native::wh_put_pick_in_slot_as(2, 2, 2);
                slot = 3;
                pick = 3;
            } else {
                native::wh_put_pick_in_slot_as(0, 0, 1);
                slot = 1;
                pick = 1;
            }
            native::wh_put_pick_in_slot_as(slot, pick, 2);
            s32 fewer_than_2_pads = nm::connected_controllers() < 2;
            if (fewer_than_2_pads != 0) {
                s32 menu_row = static_cast<s32>(nm::vs_card_rows());
                *P<s16>(P<void>(menu_row) + 0xEA) = 2;
                nm::vs_card_cursor() = 1;
                return;
            }
            break;
        }
        }
    } else {
        do_bracket_setup = true;
    }

    // Tournament / bracket matches: use the two current entrants.
    if (do_bracket_setup) {
        s32 bracket_match = nm::bracket_match();
        s32 match_type_3 = nm::match_type();
        nm::entrant_list_count() = bracket_match;
        s32 next_player_num = 1;
        s32 first_entrant;
        s32 second_entrant;
        bool use_direct_entrants = true;

        bool check_tournament = !(match_type_3 & 0x80000);
        if (!check_tournament) {
            s32 entrant_count = nm::entrant_count();
            check_tournament = (entrant_count != 2);
        }
        if (check_tournament) {
            s32 bracket_match_times_8 = bracket_match * 8;
            if (nm::tournament_phase() == 1) {
                first_entrant = *P<s8>(nm::addr::bracket_match_entrant_a + (u32)bracket_match_times_8);
                second_entrant = *P<s8>(nm::addr::bracket_match_entrant_b + (u32)bracket_match_times_8);
                use_direct_entrants = false;
            }
        }
        if (use_direct_entrants) {
            first_entrant = nm::bracket_entrant_a();
            second_entrant = nm::bracket_entrant_b();
        }

        s32 context_2 = native::ovl_menu_context();
        if (context_2 == 3) {
            s32 entrant_count_minus_2 = (s32)nm::entrant_count() - 2;
            s32 title_kind = -1;
            if (nm::entrant_list_count() == entrant_count_minus_2) {
                title_kind = nm::saved_progress_kind();
            }
            nm::title_on_the_line() = title_kind;
        }

        if ((nm::match_type() & 0x11) != 0) {
            s32 ctrl_a = *P<u8>(nm::addr::select_pick_controller + (u32)(first_entrant * 0xC));
            if (ctrl_a != 0) {
                native::wh_put_pick_in_slot_as(0, first_entrant, 1);
                next_player_num = 2;
            } else {
                native::wh_put_pick_in_slot_as(0, first_entrant, 0);
            }
            s32 ctrl_b = *P<u8>(nm::addr::select_pick_controller + (u32)(second_entrant * 0xC));
            if (ctrl_b != 0) {
                native::wh_put_pick_in_slot_as(1, second_entrant, next_player_num);
                next_player_num += 1;
            } else {
                native::wh_put_pick_in_slot_as(1, second_entrant, 0);
            }
        } else {
            s32 first_entrant_times_2 = first_entrant * 2;
            s32 first_entrant_offset = first_entrant * 0x18;
            s32 team_a_ctrl = *P<u8>(nm::addr::select_pick_controller + (u32)first_entrant_offset);
            if (team_a_ctrl != 0) {
                native::wh_put_pick_in_slot_as(0, first_entrant_times_2, 1);
                s32 team_a_ctrl_2 = *P<u8>(nm::addr::select_pick_controller + (u32)first_entrant_offset);
                s32 team_a_two_players = (team_a_ctrl_2 == 2);
                s32 team_a_p2_num = team_a_two_players + 1;
                native::wh_put_pick_in_slot_as(1, first_entrant_times_2 | 1, team_a_p2_num);
                next_player_num = team_a_p2_num + 1;
            } else {
                native::wh_put_pick_in_slot_as(0, first_entrant_times_2, 0);
                native::wh_put_pick_in_slot_as(1, first_entrant_times_2 | 1, 0);
            }

            s32 second_entrant_times_2 = second_entrant * 2;
            s32 second_entrant_offset = second_entrant * 0x18;
            s32 team_b_ctrl = *P<u8>(nm::addr::select_pick_controller + (u32)second_entrant_offset);
            if (team_b_ctrl != 0) {
                native::wh_put_pick_in_slot_as(2, second_entrant_times_2, next_player_num);
                s32 team_b_ctrl_2 = *P<u8>(nm::addr::select_pick_controller + (u32)second_entrant_offset);
                s32 team_b_two_players = (team_b_ctrl_2 == 2);
                next_player_num += team_b_two_players;
                native::wh_put_pick_in_slot_as(3, second_entrant_times_2 | 1, next_player_num);
                next_player_num += 1;
            } else {
                native::wh_put_pick_in_slot_as(2, second_entrant_times_2, 0);
                native::wh_put_pick_in_slot_as(3, second_entrant_times_2 | 1, 0);
            }
        }

        s32 human_count = next_player_num - 1;
        s32 not_enough_pads = nm::connected_controllers() < human_count;
        bool mark_cursor = (not_enough_pads != 0);
        if (!mark_cursor) {
            s32 match_type_4 = nm::match_type();
            s32 match_type_bit19 = match_type_4 & 0x80000;
            if (match_type_bit19 != 0) {
                s32 entrant_count_2 = nm::entrant_count();
                s32 is_two_entrants = (entrant_count_2 == 2);
                s32 is_cpu_only_finals = is_two_entrants & (next_player_num == 1);
                mark_cursor = (is_cpu_only_finals != 0);
            }
        }
        if (mark_cursor) {
            s32 menu_row_2 = static_cast<s32>(nm::vs_card_rows());
            *P<s16>(P<void>(menu_row_2) + 0xEA) = (s16)human_count;
            nm::vs_card_cursor() = 1;
        }
    }
}

// func_800E7CA0 (wrestler_state_48_back_to_standing)
// Wrestler state 48 (getting back to a stance after an animation). Chooses the recovery
// animation from the pose the last animation ended in and where he is, starts it, and returns to
// the appropriate neutral state when it ends.
void gce_wrestler_state_48_back_to_standing(P<void> step) {
    P<void> his_record = nm::view::StepContextView(step).his_record();
    s32 area_bits = nm::view::WrestlerView(his_record).area_bits();
    // Special areas go straight to their own state.
    if ((area_bits & 8) != 0) {
        s32 state = (nm::view::WrestlerView(his_record).rung() == 5) ? 0xB1 : 0xAE;
        native::wh_change_state((s32)his_record.a, state);
        return;
    }

    s32 flags_80 = nm::view::WrestlerView(his_record).flags_80();
    s32 phase = nm::view::WrestlerView(his_record).phase();
    nm::view::WrestlerView(his_record).flags_80() = (u16)(flags_80 | 1);

    if (phase != 0) {
        if (phase == 1) {
            s32 ended_pose = nm::view::WrestlerView(his_record).ended_pose();
            bool do_default = !((u32)ended_pose < 0x32U);
            if (!do_default) {
                switch (ended_pose) {
                case 0:
                case 1:
                case 13:
                case 49: {
                    s32 flags_8e_bit6 = (s32)nm::view::WrestlerView(his_record).flags_8e() & 0x40;
                    if (flags_8e_bit6 != 0) {
                        P<void> his_record_2 = nm::view::StepContextView(step).his_record();
                        native::ama_start_animation((s32)his_record_2.a, 0x3114, 3);
                        native::wh_change_state((s32)his_record.a, 0x50);
                        nm::view::WrestlerView(his_record).phase() = 5;
                    } else {
                        native::wh_change_state((s32)his_record.a, 1);
                    }
                    break;
                }
                case 2: {
                    s32 flags_8a_bit4 = nm::view::WrestlerView(his_record).flags_8a() & 0x10;
                    if (flags_8a_bit4 != 0) {
                        native::wh_change_state((s32)his_record.a, 0x4F);
                        nm::view::WrestlerView(his_record).slide_steps() = 0x3C;
                    } else {
                        native::wh_change_state((s32)his_record.a, 0x4E);
                    }
                    nm::view::WrestlerView(his_record).phase() = 2;
                    break;
                }
                case 3:
                    native::wh_change_state((s32)his_record.a, 0x33);
                    break;
                case 4:
                    native::wh_change_state((s32)his_record.a, 0x32);
                    break;
                case 9:
                    native::wh_change_state((s32)his_record.a, 0xA);
                    nm::view::WrestlerView(his_record).phase() = 3;
                    nm::view::WrestlerView(his_record).slide_steps() = 0;
                    nm::view::WrestlerView(his_record).flight_frames() = 0;
                    break;
                case 12:
                    native::wh_change_state((s32)his_record.a, 0xA5);
                    break;
                default:
                    do_default = true;
                    break;
                }
            }
            if (do_default) {
                u32 ended_pose_2 = static_cast<u8>(nm::view::WrestlerView(his_record).ended_pose());
                s32 is_lying_pose = (u32)(s32)(ended_pose_2 - 0x14) < 0x1CU;
                s32 state_2;
                if (is_lying_pose != 0) {
                    s32 flags_8a_bit4_2 = nm::view::WrestlerView(his_record).flags_8a() & 0x10;
                    state_2 = (flags_8a_bit4_2 == 0) ? 0x4E : 0x4F;
                } else {
                    state_2 = 1;
                }
                native::wh_change_state((s32)his_record.a, state_2);
            }
            s32 new_flags_8a = nm::view::WrestlerView(his_record).flags_8a() & 0xFFEF;
            nm::view::WrestlerView(his_record).flags_8a() = (u16)new_flags_8a;
        }
        return;
    }

    s32 end_pose = nm::view::WrestlerView(his_record).end_pose();
    nm::view::WrestlerView(his_record).ended_pose() = (s8)end_pose;
    s32 end_pose_2 = (s32)(s8)end_pose;

    auto pick_standing_file = [&]() -> s32 {
        s32 ended_pose_3 = nm::view::WrestlerView(his_record).ended_pose();
        return (ended_pose_3 == 1) ? 0x30E7 : 0x31C9;
    };

    bool do_start_anim = true;
    bool do_default_pose = !((u32)end_pose_2 < 0x32U);
    s32 file = 0;

    // Choose the recovery animation by end pose.
    if (!do_default_pose) {
        switch (end_pose_2) {
        case 0:
        case 1:
        case 13:
        case 49: {
            s32 held_flags_bit0 = nm::view::WrestlerView(his_record).held_flags() & 1;
            if (held_flags_bit0 != 0) {
                file = native::cfg_pick_movement_file((s32)step.a, 1, 0);
            } else {
                s32 area_bits_2 = nm::view::WrestlerView(his_record).area_bits();
                s32 area_bits_bit1 = area_bits_2 & 2;
                s32 area_bits_bit10 = area_bits_2 & 0x400;
                if (area_bits_bit1 != 0) {
                    native::phys_snap_to_apron_side((s32)his_record.a);
                    file = 0x2DE1;
                } else if (area_bits_bit10 != 0) {
                    file = 0x3204;
                } else {
                    file = pick_standing_file();
                }
            }
            break;
        }
        case 2:
            file = 0x2F8B;
            break;
        case 3:
            native::wh_change_state((s32)his_record.a, 0x33);
            do_start_anim = false;
            break;
        case 4: {
            s32 area_bits_bit1_2 = nm::view::WrestlerView(his_record).area_bits() & 2;
            if (area_bits_bit1_2 != 0) {
                native::phys_snap_to_apron_side((s32)his_record.a);
                file = 0x310E;
            } else {
                file = pick_standing_file();
            }
            break;
        }
        case 9:
            file = 0x2F3C;
            break;
        case 12: {
            P<void> target_record = nm::view::StepContextView(step).target_record();
            s32 target_flags_8c = nm::view::WrestlerView(target_record).flags_8c();
            s32 new_flags_8c = target_flags_8c | 0x200;
            nm::view::WrestlerView(target_record).flags_8c() = (u16)new_flags_8c;
            file = native::cfg_pick_movement_file((s32)step.a, 5, 0);
            break;
        }
        default:
            do_default_pose = true;
            break;
        }
    }

    if (do_default_pose) {
        u32 ended_pose_4 = static_cast<u8>(nm::view::WrestlerView(his_record).ended_pose());
        s32 ended_pose_bit0 = (s32)(ended_pose_4 & 1u);
        if ((u32)(s32)(ended_pose_4 - 0x14) < 0x1CU) {
            s32 flags_8a = nm::view::WrestlerView(his_record).flags_8a();
            s32 ended_pose_5 = nm::view::WrestlerView(his_record).ended_pose();
            s32 updated_flags_8a = (ended_pose_bit0 != 0) ? (flags_8a | 1) : (flags_8a & 0xFFFE);
            nm::view::WrestlerView(his_record).flags_8a() = (u16)updated_flags_8a;
            file = *P<s16>(nm::addr::getting_up_files + (u32)(ended_pose_5 * 2));
        } else {
            file = 0x30E7;
        }
    }

    // Start the chosen animation.
    if (do_start_anim) {
        s32 area_bits_4 = nm::view::WrestlerView(his_record).area_bits();
        s32 area_bits_bit1_3 = area_bits_4 & 2;
        s32 anim_flags = 0;
        if (area_bits_bit1_3 == 0) {
            s32 area_bits_bit10_2 = area_bits_4 & 0x400;
            s32 climb_anim_bits = (-(s32)(area_bits_bit10_2 != 0)) & 9;
            anim_flags = climb_anim_bits | 1;
        }
        native::ama_start_animation((s32)his_record.a, file, anim_flags);
        s32 new_phase = nm::view::WrestlerView(his_record).phase() + 1;
        nm::view::WrestlerView(his_record).phase() = new_phase;
    }
}

// func_8010A474 (ai_plan_110_position_for_ground_move)
// Computer-player plan 110 (get into position for a follow-up on a downed opponent): compares
// the distances to the man's head and feet, checks that the planned move fits there and that he
// will stay down long enough, then hands over to the follow-up plan or gives up.
void gce_ai_plan_110_position_for_ground_move(void) {
    auto advance_plan_step = [&]() {
        P<void> rec = nm::ai_record_now();
        s32 next_step = nm::view::AiRecordView(rec).plan_step() + 1;
        nm::view::AiRecordView(rec).plan_step() = next_step;
    };

    P<void> ai_record = nm::ai_record_now();
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    s32 plan_step_below_2 = plan_step < 2;

    if (plan_step == 1) {
        s32 own_situation_3 = nm::view::AiRecordView(ai_record).own_situation();
        if (own_situation_3 == plan_step) {
            nm::view::AiRecordView(ai_record).buttons_held() = 2;
            f32 x_5 = nm::ai_target_x();
            f32 z_5 = nm::ai_target_z();
            s32 vec_ang = native::math_angle_of_vector(x_5, z_5);
            s32 added = native::math_add_angles(vec_ang, 0x800);
            s32 angle_octant_2 = native::math_angle_octant(added);
            P<void> ai_record_5 = nm::ai_record_now();
            s32 dir_bits = *P<u16>(nm::addr::direction_stick_bits + (u32)(angle_octant_2 * 2));
            s32 buttons_held = nm::view::AiRecordView(ai_record_5).buttons_held();
            s32 new_plan_step_3 = nm::view::AiRecordView(ai_record_5).plan_step() + 1;
            nm::view::AiRecordView(ai_record_5).buttons_held() = (u16)(buttons_held | dir_bits);
            nm::view::AiRecordView(ai_record_5).plan_step() = new_plan_step_3;
        } else {
            s32 plan = nm::view::AiRecordView(ai_record).follow_up_plan();
            native::ai_set_plan(plan);
        }
        return;
    }

    if (plan_step_below_2 == 0) {
        if (plan_step != 2) {
            if (plan_step != 3) {
            } else {
                s32 own_situation = nm::view::AiRecordView(ai_record).own_situation();
                if (own_situation != 0x2F) {
                    if (own_situation != 0x39) {
                        s32 plan = nm::view::AiRecordView(ai_record).follow_up_plan();
                        native::ai_set_plan(plan);
                    }
                } else {
                }
            }
        } else {
            s32 own_situation_2 = nm::view::AiRecordView(ai_record).own_situation();
            if (own_situation_2 == 0x39) {
                f32 x = nm::ai_target_x();
                f32 z = nm::ai_target_z();
                f32 length_xz = native::math_length_xz(x, z);
                f64 double_80150588 = nm::f64_60_7();
                if (!((f64)length_xz < double_80150588)) {
                    P<void> rec_now = nm::ai_record_now();
                    nm::view::AiRecordView(rec_now).buttons_held() = 2;
                    f32 x_2 = nm::ai_target_x();
                    f32 z_2 = nm::ai_target_z();
                    s32 vec_ang = native::math_angle_of_vector(x_2, z_2);
                    s32 added = native::math_add_angles(vec_ang, 0x800);
                    s32 angle_octant = native::math_angle_octant(added);
                    P<void> ai_record_2 = nm::ai_record_now();
                    s32 dir_bits = *P<u16>(nm::addr::direction_stick_bits + (u32)(angle_octant * 2));
                    nm::view::AiRecordView(ai_record_2).buttons_held() = (u16)(nm::view::AiRecordView(ai_record_2).buttons_held() | dir_bits);
                } else {
                    advance_plan_step();
                }
            } else {
                s32 plan = nm::view::AiRecordView(ai_record).follow_up_plan();
                native::ai_set_plan(plan);
            }
        }
        return;
    }

    if (plan_step != 0) {
        return;
    }

    s32 place_bits_bit0 = nm::view::AiRecordView(ai_record).place_bits() & 1;
    if (place_bits_bit0 == 0) {
        s32 plan = nm::view::AiRecordView(ai_record).follow_up_plan();
        native::ai_set_plan(plan);
        return;
    }

    f32 x_3 = nm::ai_own_x();
    f32 z_3 = nm::ai_own_z();
    // Distances to the two ends of the downed man.
    f32 length_xz_2 = native::math_length_xz(x_3, z_3);

    f32 x_4 = nm::ai_target_x();
    f32 z_4 = nm::ai_target_z();
    f32 length_xz_4 = native::math_length_xz(x_4, z_4);

    P<void> ai_record_10 = nm::ai_record_now();
    s32 follow_up_plan = nm::view::AiRecordView(ai_record_10).follow_up_plan();
    if ((follow_up_plan == 8) && (native::ai_target_at_enemy_tag_corner() != 0)) {
        advance_plan_step();
        return;
    }

    P<void> entry_at(nm::addr::ai_follow_up_plan_move_slots);
    s32 i = 0;
    f64 double_80150578 = nm::f64_60_5();
    P<void> ai_record_3;
    bool found_slot = false;
    // Find the planned follow-up in the table and check its space needs.
    for (;;) {
        ai_record_3 = nm::ai_record_now();
        s32 entry_at_half_2 = nm::view::RowStylePointView(entry_at)[0].y();
        if (nm::view::AiRecordView(ai_record_3).follow_up_plan() != entry_at_half_2) {
            i += 1;
            s32 i_below_12 = i < 0xC;
            entry_at += 4;
            if (i_below_12 == 0) {
                break;
            }
            continue;
        }
        found_slot = true;
        break;
    }
    if (found_slot) {
        s32 entry_at_half_0 = nm::view::RowStylePointView(entry_at)[0].x();
        s32 move_list = nm::view::AiRecordView(ai_record_3).move_list();
        s32 move_flags = *P<s32>(P<void>((entry_at_half_0 * 0x24) + move_list) + 0x20);
        s32 move_needs_space = move_flags & 0x200;
        if (move_needs_space != 0) {
            if ((native::ai_target_at_enemy_tag_corner() != 0) || (double_80150578 < (f64)length_xz_4)) {
                advance_plan_step();
                return;
            }
        }
    }

    f64 double_80150580 = nm::f64_60_6();
    if ((f64)length_xz_4 < double_80150580) {
        P<void> ai_record_6 = nm::ai_record_now();
        s32 plan = nm::view::AiRecordView(ai_record_6).follow_up_plan();
        native::ai_set_plan(plan);
        return;
    }
    if (length_xz_4 < length_xz_2) {
        P<void> ai_record_7 = nm::ai_record_now();
        s32 plan = nm::view::AiRecordView(ai_record_7).follow_up_plan();
        native::ai_set_plan(plan);
        return;
    }

    P<void> ai_record_4 = nm::ai_record_now();
    bool special_52 = false;
    if (nm::view::AiRecordView(ai_record_4).follow_up_plan() == 0x52) {
        s32 ai_wrestler_now_s32 = nm::ref<s32>(nm::addr::ai_wrestler_now);
        s32 slot_9e = nm::view::WrestlerView(ai_wrestler_now_s32).slot();
        s32 slot_9e_times_1096 = slot_9e * 0x448;
        s32 move_table_idx = *P<s16>(nm::addr::slot_move_table_entry_236 + (u32)slot_9e_times_1096);
        s32 move_id_off = move_table_idx * 2;
        s32 move_id_base = *P<s16>(nm::addr::match_move_id_table + (u32)move_id_off);
        s32 move_anim_id = move_id_base + 0x3322;
        special_52 = (move_anim_id == 0x3E3D);
    }

    if (special_52) {
        s32 new_plan_step = nm::view::AiRecordView(ai_record_4).plan_step() + 1;
        nm::view::AiRecordView(ai_record_4).plan_step() = new_plan_step;
        return;
    }

    P<void> ai_record_11 = nm::ai_record_now();
    s32 place_bits_bit0_2 = nm::view::AiRecordView(ai_record_11).place_bits() & 1;
    bool bail_to_follow_up = (place_bits_bit0_2 == 0);
    if (!bail_to_follow_up) {
        s32 match_rules = nm::match_rules();
        s32 match_rules_bit1 = match_rules & 2;
        if (match_rules_bit1 == 0) {
            bail_to_follow_up = true;
        } else {
            s32 difficulty = nm::view::AiRecordView(ai_record_11).difficulty();
            s32 difficulty_below_2 = difficulty < 2;
            bail_to_follow_up = (difficulty_below_2 != 0);
        }
    }
    if (bail_to_follow_up) {
        P<void> ai_record_8 = nm::ai_record_now();
        s32 plan = nm::view::AiRecordView(ai_record_8).follow_up_plan();
        native::ai_set_plan(plan);
        return;
    }

    s32 target_down_time = nm::view::AiRecordView(ai_record_11).target_down_time();
    s32 target_down_time_below_31 = target_down_time < 0x1F;
    s32 chance = 0;
    // Not enough down time left: reconsider.
    if (target_down_time_below_31 == 0) {
        s32 follow_up_plan_2 = nm::view::AiRecordView(ai_record_11).follow_up_plan();
        s32 j = 0;
        if (follow_up_plan_2 == 8) {
            s32 wrestler_2 = nm::ref<s32>(nm::addr::ai_wrestler_now);
            s32 slot = nm::view::WrestlerView(wrestler_2).slot();
            s32 pref = *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot);
            chance = (pref != 0) ? 0x12C : 0x96;
        } else {
            P<void> entry_at_2(nm::addr::ai_follow_up_plan_move_slots);
            s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
            s32 ai_remembered_attack_kind = nm::ai_remembered_attack_kind();
            s32 ai_kind_chance_lying = nm::ai_kind_chance_lying();
            for (;;) {
                if (follow_up_plan_2 != (s32)nm::view::RowStylePointView(entry_at_2)[0].y()) {
                    j += 1;
                    s32 j_below_12 = j < 0xC;
                    entry_at_2 += 4;
                    if (j_below_12 != 0) {
                        continue;
                    }
                } else {
                    s32 entry_at_half_0_2 = nm::view::RowStylePointView(entry_at_2)[0].x();
                    s32 move_list_2 = nm::view::AiRecordView(ai_record_11).move_list();
                    s32 follow_move_flags = *P<s32>(P<void>((entry_at_half_0_2 * 0x24) + move_list_2) + 0x20);
                    s32 follow_move_dir_bits = follow_move_flags & 0x1E00;
                    if (follow_move_dir_bits != 0) {
                        s32 slot_2 = nm::view::WrestlerView(wrestler).slot();
                        s32 prefers_move_kind = *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot_2);
                        s32 slot_times_4 = slot_2 * 4;
                        if (prefers_move_kind != 0) {
                            s32 ai_slot_move_kind_entry = *P<s32>(nm::addr::ai_slot_move_kind + (u32)slot_times_4);
                            chance = (ai_slot_move_kind_entry == entry_at_half_0_2) ? 0x3E8 : 0x96;
                        } else {
                            if (ai_remembered_attack_kind == 1) {
                                chance = 0xC8;
                            } else {
                                chance = (ai_kind_chance_lying == 1) ? 0xC8 : 0x32;
                            }
                        }
                    }
                }
                break;
            }
        }
    }

    // Final skill roll before committing.
    s32 roll_won = native::core_chance_in_1000(chance);
    if (roll_won == 0) {
        P<void> ai_record_9 = nm::ai_record_now();
        s32 plan = nm::view::AiRecordView(ai_record_9).follow_up_plan();
        native::ai_set_plan(plan);
        return;
    }
    advance_plan_step();
}

// func_8011241C (compute_down_time)
// Computes how long a wrestler stays down after being hit, by kind of knockdown: starts from
// his spirit and body damage and applies the per-kind rules (attacker involvement, special
// states, minimums). Never returns a negative time.
s32 gce_compute_down_time(P<void> wrestler, P<void> other, u32 kind, s32 a3_in) {
    s32 hits = 0;
    s32 tally_average = 0;

    s32 down_time = a3_in;

    auto finish_from_other_spirit = [&](s32 base_from_other_spirit) {
        s32 spirit_now = nm::view::WrestlerView(wrestler).spirit();
        if (spirit_now < 0) {
            spirit_now += 3;
        }
        s32 stamina_3 = nm::view::WrestlerView(wrestler).stamina();
        s32 quarter_spirit_plus_stamina = (spirit_now >> 2) + stamina_3;
        s32 difference = base_from_other_spirit - quarter_spirit_plus_stamina;
        s32 difference_rounded = difference + (s32)((u32)difference >> 0x1F);
        down_time = difference_rounded >> 1;
    };

    auto compute_case_3_6 = [&]() {
        u32 other_spirit_2 = static_cast<u16>(nm::view::WrestlerView(other).spirit());
        s32 base_from_other_spirit = ((s32)((s32)(s16)other_spirit_2 + (s32)((other_spirit_2 << 0x10) >> 0x1F)) >> 1) + 0x12C;
        finish_from_other_spirit(base_from_other_spirit);
    };

    // Per-kind rules.
    if (kind < 0xBU) {
        switch (kind) {
        case 0: {
            s32 meter_flags_bit2 = nm::view::WrestlerView(wrestler).meter_flags() & 4;
            down_time = 0;
            if (meter_flags_bit2 == 0) {
                if ((nm::view::WrestlerView(wrestler).flags_8c() & 0x800) != 0) {
                    nm::view::WrestlerView(wrestler).punishment_count() = 0xB4;
                }
                s32 base_term = (nm::view::WrestlerView(wrestler).punishment_count() * 3) + 0xB4;
                s32 stamina_plus_spirit = (s32)nm::view::WrestlerView(wrestler).stamina() + (s32)nm::view::WrestlerView(wrestler).spirit();
                s32 second_term = (s32)(stamina_plus_spirit + (s32)((u32)stamina_plus_spirit >> 0x1F)) >> 1;
                s32 recovery_level = nm::view::WrestlerView(wrestler).recovery_level();
                if ((nm::view::WrestlerView(other).flags_8c() & 4) != 0) {
                    recovery_level -= 2;
                }
                s32 third_term = recovery_level * 0x50;
                s32 match_flags_bit13 = nm::match_flags() & 0x2000;
                down_time = (base_term - second_term) - third_term;
                if (match_flags_bit13 != 0) {
                    s32 area_bits_bit2 = nm::view::WrestlerView(wrestler).area_bits() & 4;
                    if (area_bits_bit2 != 0) {
                        down_time = LIFT_TRUNC_W_D((f64)down_time * nm::f64_1p5_9());
                    }
                }
                if ((nm::view::WrestlerView(wrestler).area_bits() & 2) != 0) {
                    down_time = LIFT_TRUNC_W_D((f64)down_time * nm::f64_0p65());
                }
            }
            break;
        }
        case 1: {
            s32 punishment_count_2 = nm::view::WrestlerView(wrestler).punishment_count();
            s32 row = 0;
            if ((s32)nm::down_time_punishment_rows() < punishment_count_2) {
                s32 offset = 0;
                s32 loop_again;
                do {
                    offset += 4;
                    s32 row_limit = *P<s16>(nm::addr::down_time_punishment_rows + (u32)offset);
                    loop_again = row_limit < punishment_count_2;
                    row += 1;
                } while (loop_again != 0);
            }
            s32 other_spirit = static_cast<u16>(nm::view::WrestlerView(other).spirit());
            s32 other_spirit_s16 = (s32)(s16)other_spirit;
            s32 other_spirit_over_5 = other_spirit_s16 / 5;
            s32 row_time = *P<s16>(nm::addr::down_time_punishment_rows_0_time + (u32)(row * 4));
            s32 base_term = (s32)(s16)other_spirit_over_5 + (row_time + 0x5F);
            s32 second_term = (s32)nm::view::WrestlerView(wrestler).times_pinned() * 2;
            u32 spirit = static_cast<u16>(nm::view::WrestlerView(wrestler).spirit());
            u32 stamina_2 = static_cast<u16>(nm::view::WrestlerView(wrestler).stamina());
            s32 half_stamina = (s32)((s32)(s16)stamina_2 + (s32)((stamina_2 << 0x10) >> 0x1F)) >> 1;
            s32 third_term = (s32)(s16)((s32)(s16)spirit / 3) + half_stamina;
            native::rom_sum_move_tally_native(P<void>((s32)wrestler.a), hits, tally_average);
            s32 fourth_term = (s32)tally_average - 0xF;
            if (fourth_term < 0) {
                fourth_term = 0;
            }
            down_time = ((base_term + second_term) - third_term) + fourth_term;
            if (!(down_time < 0x5A)) {
                s32 spirit_2 = nm::view::WrestlerView(wrestler).spirit();
                s32 spirit_below_90 = spirit_2 < 0x5A;
                if (spirit_below_90 == 0) {
                    down_time = 0x57;
                }
            }
            break;
        }
        case 2:
        case 9: {
            s32 meter_flags_bit2_2 = nm::view::WrestlerView(wrestler).meter_flags() & 4;
            down_time = 0;
            if (meter_flags_bit2_2 == 0) {
                u32 spirit_3 = static_cast<u16>(nm::view::WrestlerView(wrestler).spirit());
                s32 stamina_now = nm::view::WrestlerView(wrestler).stamina();
                if (stamina_now < 0) {
                    stamina_now += 3;
                }
                s32 half_spirit_plus_quarter_stamina = ((s32)((s32)(s16)spirit_3 + (s32)((spirit_3 << 0x10) >> 0x1F)) >> 1) + (stamina_now >> 2);
                down_time = 0x64 - half_spirit_plus_quarter_stamina;
            }
            break;
        }
        case 3: {
            s32 meter_flags_bit2_3 = nm::view::WrestlerView(wrestler).meter_flags() & 4;
            down_time = 0x3C;
            if (meter_flags_bit2_3 == 0) {
                compute_case_3_6();
            }
            break;
        }
        case 4: {
            s32 meter_flags_bit2_4 = nm::view::WrestlerView(wrestler).meter_flags() & 4;
            down_time = 0;
            if (meter_flags_bit2_4 == 0) {
                u32 spirit_4 = static_cast<u16>(nm::view::WrestlerView(wrestler).spirit());
                s32 stamina_now_2 = nm::view::WrestlerView(wrestler).stamina();
                if (stamina_now_2 < 0) {
                    stamina_now_2 += 3;
                }
                s32 half_spirit_plus_quarter_stamina_2 = ((s32)((s32)(s16)spirit_4 + (s32)((spirit_4 << 0x10) >> 0x1F)) >> 1) + (stamina_now_2 >> 2);
                down_time = 0xB4 - half_spirit_plus_quarter_stamina_2;
                if (((s32)nm::match_scene_bits() & 1) != 0) {
                    s32 six_or_more_taking_part = (nm::taking_part_count() >= 6);
                    s32 all_ones_if_six_or_more = -six_or_more_taking_part;
                    down_time &= all_ones_if_six_or_more;
                }
            }
            break;
        }
        case 5: {
            s32 meter_flags_bit2_5 = nm::view::WrestlerView(wrestler).meter_flags() & 4;
            down_time = 0;
            if (meter_flags_bit2_5 == 0) {
                u32 other_spirit_3 = static_cast<u16>(nm::view::WrestlerView(other).spirit());
                u32 other_spirit_sign = (other_spirit_3 << 0x10) >> 0x1F;
                s32 base_from_other_spirit = ((s32)((s32)(s16)other_spirit_3 + (s32)other_spirit_sign) >> 1) + 0xC8;
                finish_from_other_spirit(base_from_other_spirit);
            }
            break;
        }
        case 6: {
            s32 meter_flags_bit2_6 = nm::view::WrestlerView(wrestler).meter_flags() & 4;
            down_time = 0;
            if (meter_flags_bit2_6 == 0) {
                compute_case_3_6();
            }
            break;
        }
        case 7: {
            s32 meter_flags_bit2_7 = nm::view::WrestlerView(wrestler).meter_flags() & 4;
            down_time = 0;
            if (meter_flags_bit2_7 == 0) {
                u32 spirit_5 = static_cast<u16>(nm::view::WrestlerView(wrestler).spirit());
                s32 stamina_now_3 = nm::view::WrestlerView(wrestler).stamina();
                if (stamina_now_3 < 0) {
                    stamina_now_3 += 3;
                }
                s32 half_spirit_plus_quarter_stamina_3 = ((s32)((s32)(s16)spirit_5 + (s32)((spirit_5 << 0x10) >> 0x1F)) >> 1) + (stamina_now_3 >> 2);
                s32 grab_flags = nm::view::WrestlerView(wrestler).grab_flags();
                s32 hundred_minus_term = 0x64 - half_spirit_plus_quarter_stamina_3;
                down_time = ((grab_flags & 4) != 0) ? (hundred_minus_term * 8) : (hundred_minus_term * 4);
            }
            break;
        }
        case 8:
            break;
        case 10: {
            s32 meter_flags_bit2_8 = nm::view::WrestlerView(wrestler).meter_flags() & 4;
            down_time = 0;
            if (meter_flags_bit2_8 == 0) {
                u32 spirit_6 = static_cast<u16>(nm::view::WrestlerView(wrestler).spirit());
                s32 stamina_now_4 = nm::view::WrestlerView(wrestler).stamina();
                if (stamina_now_4 < 0) {
                    stamina_now_4 += 3;
                }
                s32 hundred_minus_term_2 = 0x64 - (((s32)((s32)(s16)spirit_6 + (s32)((spirit_6 << 0x10) >> 0x1F)) >> 1) + (stamina_now_4 >> 2));
                down_time = hundred_minus_term_2 * 4;
            }
            break;
        }
        }
    }

    s32 down_time_complement = ~down_time;
    s32 complement_sign = down_time_complement >> 0x1F;
    return down_time & complement_sign;
}

// func_8011E2F0 (wrestler_state_112_over_top_rope)
// Wrestler state 112 (being thrown over the top rope). Starts the fall with a computed down
// time and mash tracking, follows the animation through the rope and floor contact frames, and
// lands in the outside-the-ring down state.
void gce_wrestler_state_112_over_top_rope(P<void> step) {
    auto apply_down_time_and_mash = [&]() {
        P<void> his_record_20 = nm::view::StepContextView(step).his_record();
        s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 down_time = native::gce_compute_down_time(P<void>((s32)his_record_20.a), P<void>((u32)target_record), 0u, 0);
        P<void> his_record_slide = nm::view::StepContextView(step).his_record();
        nm::view::WrestlerView(his_record_slide).slide_steps() = (s16)down_time;
        P<void> his_record_21 = nm::view::StepContextView(step).his_record();
        native::gcf_track_mash_presses(P<void>((s32)his_record_21.a), 0, 0, 0);
    };

    auto start_anim_and_advance_phase = [&](P<void> w, s32 file, s32 kind) {
        native::ama_start_animation((s32)w.a, file, kind);
        P<void> his_record_23 = nm::view::StepContextView(step).his_record();
        s32 new_phase = nm::view::WrestlerView(his_record_23).phase() + 1;
        nm::view::WrestlerView(his_record_23).phase() = new_phase;
    };

    P<void> wrestler = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    s32 phase_below_2 = phase < 2;

    // Phases other than 1: set-up and the hang on the ropes.
    if (phase != 1) {
        if (phase_below_2 == 0) {
            if (phase == 2) {
                s32 new_flags_8a = nm::view::WrestlerView(wrestler).flags_8a() | 0x6000;
                nm::view::WrestlerView(wrestler).flags_8a() = (u16)new_flags_8a;
                P<void> his_rec_touch = nm::view::StepContextView(step).his_record();
                native::wh_find_touching_wrestler((s32)his_rec_touch.a, 0x41000000);
                P<void> his_record = nm::view::StepContextView(step).his_record();
                native::eng_push_out_of_walls((s32)his_record.a, 0x40000000, 0, 0xFFFFE);
                if (native::maf_on_animation_ending((s32)step.a, 0x200) != 0) {
                    apply_down_time_and_mash();
                }
            }
        } else if (phase == 0) {
            const s32 flip_slot = static_cast<s32>(nm::view::WrestlerView(wrestler).slot());
            if (native::crowd_anim_slot_kind(flip_slot) == native::CrowdAnimKind::kFlip) {
                const f32 wx = nm::view::WrestlerView(wrestler).x();
                const f32 wz = nm::view::WrestlerView(wrestler).z();
                // Aim the backwards flip (0x2F70 travels 155u opposite facing) squarely into the open
                // corner fighting pocket so the victim NEVER lands inside the front-row audience/seats.
                f32 land_x = 0.0f, land_z = 0.0f;
                crowd_brawl::corner_landing_target(wx, wz, land_x, land_z);
                const f32 dx = wx - land_x;
                const f32 dz = wz - land_z;
                nm::view::WrestlerView(wrestler).facing() = native::math_angle_of_vector(dx, dz);
                nm::view::WrestlerView(wrestler).area_bits() = (u16)((nm::view::WrestlerView(wrestler).area_bits() & 0xF800u) | 4u);
                nm::view::WrestlerView(wrestler).zone_override() = (s32)LIFT_BASE(arena_zone_plane, nm::addr::arena_zone_plane_default, nm::addr::arena_zone_plane_default);
                start_anim_and_advance_phase(wrestler, 0x2F70, 2);
                nm::view::WrestlerView(wrestler).end_level() = 0u;
                native::crowd_add_to_spirit((s32)wrestler.a, -10);
                return;
            }
            s32 file;
            s32 state_counter_bit0 = nm::view::WrestlerView(wrestler).state_counter() & 1;
            if (state_counter_bit0 != 0) {
                s32 match_flags_bit16 = nm::match_flags() & 0x10000;
                file = (match_flags_bit16 != 0) ? 0x2F78 : 0x2F77;
            } else {
                s32 area_bits = nm::view::WrestlerView(wrestler).area_bits();
                s32 area_bits_bit1 = area_bits & 2;
                s32 new_area_bits = area_bits & 0xF800;
                if (area_bits_bit1 != 0) {
                    nm::view::WrestlerView(wrestler).area_bits() = (u16)new_area_bits;
                    P<void> his_record_2 = nm::view::StepContextView(step).his_record();
                    nm::view::WrestlerView(his_record_2).area_bits() = (u16)(nm::view::WrestlerView(his_record_2).area_bits() | 4);
                    P<void> his_record_3 = nm::view::StepContextView(step).his_record();
                    s32 zone_index = nm::view::WrestlerView(his_record_3).zone_index();
                    s32 new_facing = *P<s32>(nm::addr::side_angles_2 + (u32)(zone_index * 4));
                    nm::view::WrestlerView(his_record_3).facing() = new_facing;
                    P<void> his_record_4 = nm::view::StepContextView(step).his_record();
                    native::phys_snap_to_rope_line((s32)his_record_4.a, (s32)(his_record_4 + 0xFC).a);
                    P<void> his_record_5 = nm::view::StepContextView(step).his_record();
                    s32 hit_flags = nm::view::WrestlerView(his_record_5).hit_flags();
                    s32 hit_flags_bit12 = hit_flags & 0x1000;
                    file = 0x326F;
                    if (hit_flags_bit12 == 0) {
                        s32 hit_flags_bit10 = hit_flags & 0x400;
                        if (hit_flags_bit10 != 0) {
                            file = 0x326C;
                        } else {
                            // Play the barricade-crash animation (0x326D) only when a ringside wall/barricade
                            // actually sits at the stock +-530 crash distance (~265u outward from the +-265 rope
                            // line). On wider arenas (WWE '13 / Enhanced Stock Arenas with +-627/-855 barricades)
                            // or open entrance aisles, fall cleanly to the ringside floor (0x326C) instead of
                            // bouncing off thin air at +-530.
                            const s32 zone_index_2 = nm::view::WrestlerView(his_record_5).zone_index();
                            static constexpr f32 kOutX[4] = { 0.0f, 1.0f, 0.0f, -1.0f };
                            static constexpr f32 kOutZ[4] = { 1.0f, 0.0f, -1.0f, 0.0f };
                            const f32 px = nm::view::WrestlerView(his_record_5).x();
                            const f32 pz = nm::view::WrestlerView(his_record_5).z();
                            const f32 ox = (zone_index_2 >= 0 && zone_index_2 < 4) ? kOutX[zone_index_2] : 0.0f;
                            const f32 oz = (zone_index_2 >= 0 && zone_index_2 < 4) ? kOutZ[zone_index_2] : 0.0f;
                            const nm::Vec3f ray_start{ px + ox * 100.0f, 50.0f, pz + oz * 100.0f };
                            const nm::Vec3f ray_end{ px + ox * 295.0f, 50.0f, pz + oz * 295.0f };
                            file = native::walls_segment_hits_ringside(ray_start, ray_end) ? 0x326D : 0x326C;
                        }
                    }
                } else {
                    native::glc2_start_placement_slide(P<void>((s32)wrestler.a), 0, 0);
                    s32 roll_won = native::core_chance_in_1000(0xC8);
                    if (roll_won != 0) {
                        P<void> his_record_6 = nm::view::StepContextView(step).his_record();
                        nm::view::WrestlerView(his_record_6).area_bits() = (u16)(nm::view::WrestlerView(his_record_6).area_bits() & 0xF800);
                        P<void> his_record_7 = nm::view::StepContextView(step).his_record();
                        nm::view::WrestlerView(his_record_7).area_bits() = (u16)(nm::view::WrestlerView(his_record_7).area_bits() | 4);
                        P<void> his_record_8 = nm::view::StepContextView(step).his_record();
                        s32 hit_flags_bit25 = nm::view::WrestlerView(his_record_8).hit_flags() & 0x02000000;
                        file = (hit_flags_bit25 != 0) ? 0x2F6F : 0x2F70;
                    } else {
                        P<void> his_record_9 = nm::view::StepContextView(step).his_record();
                        nm::view::WrestlerView(his_record_9).area_bits() = (u16)(nm::view::WrestlerView(his_record_9).area_bits() & 0xF800);
                        P<void> his_record_10 = nm::view::StepContextView(step).his_record();
                        nm::view::WrestlerView(his_record_10).area_bits() = (u16)(nm::view::WrestlerView(his_record_10).area_bits() | 2);
                        P<void> his_record_11 = nm::view::StepContextView(step).his_record();
                        s32 hit_flags_bit25_2 = nm::view::WrestlerView(his_record_11).hit_flags() & 0x02000000;
                        file = (hit_flags_bit25_2 != 0) ? 0x2F71 : 0x2F72;
                    }
                }
                wrestler = nm::view::StepContextView(step).his_record();
            }
            start_anim_and_advance_phase(wrestler, file, 2);
        }
        return;
    }

    s32 anim_file = nm::view::WrestlerView(wrestler).anim_file();
    s32 anim_below_326e = anim_file < 0x326E;
    s32 anim_below_326c = anim_file < 0x326C;
    bool check_late_frame = false;

    // Animation-specific events during the fall.
    if (anim_below_326e != 0) {
        s32 anim_below_2f73 = anim_file < 0x2F73;
        if (anim_below_326c != 0) {
            s32 anim_below_2f6f = anim_file < 0x2F6F;
            const bool is_crowd_flip = (native::crowd_anim_slot_kind(static_cast<s32>(nm::view::WrestlerView(wrestler).slot())) == native::CrowdAnimKind::kFlip);
            if (anim_below_2f73 != 0 && !is_crowd_flip) {
                if (anim_below_2f6f == 0) {
                    P<void> rec_slide = nm::view::StepContextView(step).his_record();
                    native::chs_step_timed_slide((s32)rec_slide.a, 0);
                    P<void> his_record_12 = nm::view::StepContextView(step).his_record();
                    s32 corner_bit0 = static_cast<u16>(nm::view::WrestlerView(his_record_12).corner()) & 1;
                    s32 wall_mask = 0x300;
                    if (corner_bit0 != 0) {
                        wall_mask = 0xC00;
                    }
                    s32 new_area_bits_7 = nm::view::WrestlerView(his_record_12).area_bits() | 1;
                    nm::view::WrestlerView(his_record_12).area_bits() = (u16)new_area_bits_7;
                    P<void> his_record_13 = nm::view::StepContextView(step).his_record();
                    native::eng_push_out_of_walls((s32)his_record_13.a, 0x40000000, wall_mask, 0xFFFFE);
                    P<void> his_record_14 = nm::view::StepContextView(step).his_record();
                    nm::view::WrestlerView(his_record_14).area_bits() = (u16)(nm::view::WrestlerView(his_record_14).area_bits() & 0xFFFE);
                }
            }
        } else {
            check_late_frame = true;
        }
    } else if (anim_file == 0x326F) {
        check_late_frame = true;
    }

    if (check_late_frame) {
        P<void> his_record_15 = nm::view::StepContextView(step).his_record();
        s32 anim_frame = nm::view::WrestlerView(his_record_15).anim_frame();
        if (!(anim_frame < 0x16)) {
            s32 new_flags_8a_2 = nm::view::WrestlerView(his_record_15).flags_8a() | 0x6000;
            nm::view::WrestlerView(his_record_15).flags_8a() = (u16)new_flags_8a_2;
            P<void> rec_touch = nm::view::StepContextView(step).his_record();
            native::wh_find_touching_wrestler((s32)rec_touch.a, 0x41000000);
            P<void> his_record_16 = nm::view::StepContextView(step).his_record();
            native::eng_push_out_of_walls((s32)his_record_16.a, 0x40000000, 0, 0xFFFFE);
        }
    }

    P<void> his_record_17 = nm::view::StepContextView(step).his_record();
    s32 anim_frames_left = nm::view::WrestlerView(his_record_17).anim_frames_left();
    // Animation finished: settle on the floor outside.
    if (anim_frames_left <= 0) {
        const s32 end_slot = static_cast<s32>(nm::view::WrestlerView(his_record_17).slot());
        const bool was_crowd_flip = (native::crowd_anim_slot_kind(end_slot) == native::CrowdAnimKind::kFlip);
        if (was_crowd_flip) {
            native::crowd_slot_set_crowd_side(end_slot, true);
            native::crowd_anim_set_slot(end_slot, native::CrowdAnimKind::kNone);
            nm::view::WrestlerView(his_record_17).zone_override() = 0;
        }
        native::wrs_finish_animation_file((s32)his_record_17.a);
        if (was_crowd_flip) {
            nm::view::WrestlerView(his_record_17).area_bits() = (u16)((nm::view::WrestlerView(his_record_17).area_bits() & 0xF800u) | 4u);
            nm::view::WrestlerView(his_record_17).y() = 0.0f;
            native::eng_push_out_of_walls((s32)his_record_17.a, 0x40000000, 0, 0xFFFFE);
        }
        P<void> his_record_18 = nm::view::StepContextView(step).his_record();
        if ((nm::view::WrestlerView(his_record_18).area_bits() & 2) != 0) {
            native::wrs_set_current_move((s32)his_record_18.a, 0x12);
            P<void> his_record_19 = nm::view::StepContextView(step).his_record();
            native::wh_copy_move_to_other((s32)his_record_19.a, (s32)his_record_19.a);
            P<void> rec_dmg = nm::view::StepContextView(step).his_record();
            native::cfg_apply_move_damage((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)rec_dmg.a);
            P<void> rec_st = nm::view::StepContextView(step).his_record();
            native::wh_change_state((s32)rec_st.a, 0x30);
            apply_down_time_and_mash();
        } else {
            s32 anim_file_2 = nm::view::WrestlerView(his_record_18).anim_file();
            s32 move;
            if (anim_file_2 != 0x326C) {
                move = (anim_file_2 == 0x326D) ? 0x18 : 0x11;
            } else {
                move = 0x17;
            }
            P<void> rec_mv = nm::view::StepContextView(step).his_record();
            native::wrs_set_current_move((s32)rec_mv.a, move);
            P<void> his_record_22 = nm::view::StepContextView(step).his_record();
            native::wh_copy_move_to_other((s32)his_record_22.a, (s32)his_record_22.a);
            P<void> rec_dmg = nm::view::StepContextView(step).his_record();
            native::cfg_apply_move_damage((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)rec_dmg.a);
            P<void> wrestler_2 = nm::view::StepContextView(step).his_record();
            s32 area_bits_bit2 = nm::view::WrestlerView(wrestler_2).area_bits() & 4;
            if (area_bits_bit2 != 0) {
                s32 effective_stamina = native::wh_effective_stamina((s32)wrestler_2.a);
                s32 effective_stamina_below_25 = effective_stamina < 0x19;
                bool stay_down = false;
                if (effective_stamina_below_25 != 0) {
                    P<void> rec_chk = nm::view::StepContextView(step).his_record();
                    stay_down = (native::core_still_counts_in_match((s32)rec_chk.a) != 0);
                }
                if (stay_down) {
                    P<void> rec_pose = nm::view::StepContextView(step).his_record();
                    native::gta_apply_lying_end_pose((s32)rec_pose.a);
                    wrestler = nm::view::StepContextView(step).his_record();
                    s32 flags_8a_3 = nm::view::WrestlerView(wrestler).flags_8a();
                    s32 file = (-(flags_8a_3 & 1) & 0x2F83) | 0x2F82;
                    start_anim_and_advance_phase(wrestler, file, 1);
                } else {
                    wrestler_2 = nm::view::StepContextView(step).his_record();
                    native::gcf_state_after_animation((s32)wrestler_2.a);
                }
            } else {
                native::gcf_state_after_animation((s32)wrestler_2.a);
            }
        }
    }
}

// func_80125900 (wrestler_state_80_front_grapple_attempt)
// Wrestler state 80 (front grapple attempt). Reads the attack input, optionally steps in, plays
// the grab, looks for a man to grab at the contact frame, and either locks up (choosing the
// grapple move by relative facing) or whiffs.
void gce_wrestler_state_80_front_grapple_attempt(P<void> step) {
    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 phase_times_4 = (s32)(phase * 4);
    if (!(phase < 9U)) {
        return;
    }


    auto set_phase_4 = [&]() {
        s32 wrestler_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(wrestler_3).phase() = 4;
    };

    switch (phase) {
    // Phases 0-1: clear stale input and check the special meter.
    case 0: {
        native::sh_clear_previous_controls((s32)nm::view::StepContextView(step).slot());
        s32 his_record_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_2).phase() = static_cast<u32>(nm::view::WrestlerView(his_record_2).phase()) + 1;
        [[fallthrough]];
    }
    case 1: {
        s32 his_record_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_3).grab_flags() = 0;
        s32 his_record_4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(his_record_4).meter_flags() & 4) != 0) {
            nm::view::WrestlerView(his_record_4).grab_flags() = nm::view::WrestlerView(his_record_4).grab_flags() | 1;
        }
        s32 his_record_5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_5).flight_frames() = 0U;
        s32 his_record_6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_6).phase() = static_cast<u32>(nm::view::WrestlerView(his_record_6).phase()) + 1;
        [[fallthrough]];
    }
    // Phase 2: step toward the target and read the attack input.
    case 2: {
        s32 his_record_7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_7).flight_frames() = (u16)(static_cast<u16>(nm::view::WrestlerView(his_record_7).flight_frames()) + 1);
        s32 his_record_8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 flags_8a = nm::view::WrestlerView(his_record_8).flags_8a();
        s32 flags_8a_bit7 = flags_8a & 0x80;

        bool do_walk = true;
        bool do_attack_input = true;

        if (flags_8a_bit7 != 0) {
            s32 area_bits_bit1 = nm::view::WrestlerView(his_record_8).area_bits() & 2;
            s32 new_flags_8a = flags_8a | 0x800;
            if (area_bits_bit1 != 0) {
                nm::view::WrestlerView(his_record_8).flags_8a() = (u16)new_flags_8a;
            }
            native::wh_find_touching_wrestler((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            s32 his_record_9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::eng_push_out_of_walls(his_record_9, 0x40800000, 0, 0xFFFFE);
            s32 his_record_10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 anim_frames_left = nm::view::WrestlerView(his_record_10).anim_frames_left();
            bool snapped = false;
            s32 his_record_21 = 0;
            if (anim_frames_left <= 0) {
                u32 his_record_10_flags_8a = nm::view::WrestlerView(his_record_10).flags_8a();
                s32 cleared_flags_8a = (s32)(his_record_10_flags_8a & 0xFF7Fu);
                nm::view::WrestlerView(his_record_10).flags_8a() = (u16)cleared_flags_8a;
                his_record_21 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u32 his_record_half_8a = nm::view::WrestlerView(his_record_21).flags_8a();
                s32 his_record_half_8a_bit11 = (s32)(his_record_half_8a & 0x800u);
                snapped = (his_record_half_8a_bit11 != 0);
            }
            if (snapped) {
                native::phys_snap_to_rope_line(his_record_21, P<void>(his_record_21 + 0xFC));
                s32 his_record_11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::ama_start_animation(his_record_11, 0x2E12, 2);
                do_walk = false;
                do_attack_input = false;
            } else {
                s32 his_record_12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 flags_8a_bit7_2 = nm::view::WrestlerView(his_record_12).flags_8a() & 0x80;
                do_walk = (flags_8a_bit7_2 == 0);
            }
        }

        if (do_walk) {
            s32 controls_held = nm::view::StepContextView(step).controls_held();
            native::gla_walk_by_stick((s32)step.a, controls_held, 2);
            s32 his_record_13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 area_bits_bit1_2 = nm::view::WrestlerView(his_record_13).area_bits() & 2;
            if (area_bits_bit1_2 == 0) {
                s32 target_angle = nm::view::WrestlerView(his_record_13).travel_angle();
                native::pmc_turn_toward(his_record_13, target_angle, 0x155, 0x200);
            }
        }

        if (do_attack_input) {
            native::glc_read_attack_input((s32)nm::view::StepContextView(step).slot(), (s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0xED);
            if (native::htm_try_double_team_catch_runner(P<void>((s32)step.a)) == 0) {
                s32 his_record_14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 attack_input = nm::view::WrestlerView(his_record_14).attack_input();
                s32 attack_input_bit3 = attack_input & 8;
                if ((attack_input & 3) != 0) {
                    s32 attack_input_bit0 = attack_input & 1;
                    if (attack_input_bit3 != 0) {
                        native::wh_change_state(his_record_14, 0x22);
                        s32 wrestler_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                        nm::view::WrestlerView(wrestler_3).phase() = 1;
                    } else {
                        if (attack_input_bit0 != 0) {
                            s32 new_grab_flags_2 = nm::view::WrestlerView(his_record_14).grab_flags() | 4;
                            nm::view::WrestlerView(his_record_14).grab_flags() = new_grab_flags_2;
                        }
                        native::eng_set_phase((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 3);
                    }
                } else {
                }
            }
        }
        break;
    }
    // Phase 3: drop any held object and start the grab animation.
    case 3: {
        native::cfg_release_held_object((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
        native::caa_start_grab_animation((s32)step.a);
        s32 wrestler_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(wrestler_3).phase()) + 1);
        nm::view::WrestlerView(wrestler_3).phase() = next_phase;
        break;
    }
    // Phase 4: at the grab frame, look for a target.
    case 4: {
        s32 wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 grab_lock_bits = nm::view::WrestlerView(wrestler).grab_flags() & 0x68;
        if (grab_lock_bits == 0) {
            s32 anim_frame = nm::view::WrestlerView(wrestler).anim_frame();
            s32 past_turn_window = (s32)nm::view::WrestlerView(wrestler).window_end_frame() < anim_frame;
            if (past_turn_window == 0) {
                s32 target_angle_2 = nm::view::WrestlerView(wrestler).travel_angle();
                native::pmc_turn_toward(wrestler, target_angle_2, 0x22, 0);
                wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            }
        }
        s32 grab_target_2 = native::glc2_find_grab_target(wrestler);
        bool missed_grab = (grab_target_2 == -1);
        if (!missed_grab) {
            s32 grabber = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            missed_grab = (native::gla_pick_grab_outcome(grabber, static_cast<s32>(nm::view::WrestlerView(nm::addr::wrestler_records)[grab_target_2].addr())) == 0);
        }
        if (missed_grab) {
            s32 his_record_22 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 on_apron = (s32)nm::view::WrestlerView(his_record_22).area_bits() & 2;
            if (on_apron == 0) {
                native::wh_find_touching_wrestler(his_record_22, 0x40000000);
                his_record_22 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                if ((s32)nm::view::WrestlerView(his_record_22).anim_file() != 0x2E7D) {
                    native::eng_push_out_of_walls(his_record_22, 0x3F800000, 0, 2);
                    his_record_22 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                }
            }
            s32 grab_advance_bit = nm::view::WrestlerView(his_record_22).grab_flags() & 0x40;
            if (grab_advance_bit != 0) {
                s32 his_record_half_a4 = nm::view::WrestlerView(his_record_22).anim_frame();
                s32 past_grab_window = (s32)nm::view::WrestlerView(his_record_22).window_end_frame() < his_record_half_a4;
                if (past_grab_window != 0) {
                    s32 advanced_phase = nm::view::WrestlerView(his_record_22).phase() + 1;
                    nm::view::WrestlerView(his_record_22).phase() = advanced_phase;
                }
            }
            native::maf_on_animation_ending((s32)step.a, 0);
        }
        break;
    }
    // Phase 5: missed; follow through.
    case 5: {
        native::wh_find_touching_wrestler((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
        s32 his_record_15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::eng_push_out_of_walls(his_record_15, 0x3F800000, 0, 2);
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    }
    // Phases 7-8: connected; choose the grapple by relative facing and start it.
    case 7: {
        s32 his_record_16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_16).grab_flags() = 0x810;
        s32 his_record_17 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 meter_flags_bit2_2 = nm::view::WrestlerView(his_record_17).meter_flags() & 4;
        if (meter_flags_bit2_2 != 0) {
            s32 new_grab_flags_3 = nm::view::WrestlerView(his_record_17).grab_flags() | 5;
            nm::view::WrestlerView(his_record_17).grab_flags() = new_grab_flags_3;
        }
        s32 his_record_18 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation(his_record_18, 0x2E76, 3);
        set_phase_4();
        break;
    }
    case 8: {
        s32 relative_facing_flags = native::qcs_relative_facing_flags((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), (s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a));
        s32 his_record_19 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 slot = nm::view::StepContextView(step).slot();
        s32 relative_facing_flags_bit3 = relative_facing_flags & 8;
        s32 rear_move_bit = (-(s32)(relative_facing_flags_bit3 != 0)) & 0x69;
        s32 grapple_move_slot = rear_move_bit | 0x68;
        native::gameplay_wrestler_set_move(his_record_19, slot, grapple_move_slot);
        s32 wrestler_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 shared_area_bits = nm::view::WrestlerView(wrestler_2).area_bits() & nm::view::WrestlerView(target_record).area_bits();
        s32 file = 0x2E80;
        if ((shared_area_bits & 0x3C5) != 0) {
            if ((nm::view::WrestlerView(target_record).posture() & 0x19) == 0) {
                file = native::movex_anim(wrestler_2, 0);
                wrestler_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            }
        }
        native::ama_start_animation(wrestler_2, file, 3);
        s32 his_record_20 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_20).grab_flags() = 0x840;
        set_phase_4();
        break;
    }
    }
}

// func_80123288 (wrestler_state_34_striking)
// Wrestler state 34 (start of a strike). After the wind-up, reads the attack input and routes
// to the right attack for the situation: apron attack, attack on a man on the turnbuckle, cage or
// elevated target, weapon swing, strike on a downed or kneeling man, or an ordinary standing
// strike.
void gce_wrestler_state_34_striking(P<void> step) {
    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_below_2 = phase < 2;
    bool run_phase_1 = false;

    if (phase == 1) {
        run_phase_1 = true;
    } else {
        if (phase_below_2 == 0) {
            if (phase != 2) {
                if (phase == 3) {
                    native::wh_find_touching_wrestler((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
                    native::core_push_out_of_walls_striking((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a));
                    native::maf_on_animation_ending((s32)step.a, 0);
                }
            } else {
                s32 slot = nm::view::StepContextView(step).slot();
                s32 slot_replay_bit = *P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4));
                s32 scene_word = nm::scene_word();
                s32 his_record_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::scene_word() = scene_word & (~slot_replay_bit);
                s32 window_start_frame = nm::view::WrestlerView(his_record_2).window_start_frame();
                s32 anim_frame = nm::view::WrestlerView(his_record_2).anim_frame();
                s32 in_early_window = anim_frame < (s32)(u32)(window_start_frame >> 1);
                s32 max_step = 0x16;
                bool do_turn = false;
                if (in_early_window != 0) {
                    do_turn = true;
                } else {
                    s32 in_turn_window = anim_frame < window_start_frame;
                    max_step = 0xB;
                    if (in_turn_window != 0) {
                        do_turn = true;
                    }
                }
                if (do_turn) {
                    s32 travel_angle = nm::view::WrestlerView(his_record_2).travel_angle();
                    native::pmc_turn_toward(his_record_2, travel_angle, max_step, 0);
                }
                s32 his_record_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 strike_target_2 = native::gla_find_strike_target(his_record_3, 0, 1);
                if (strike_target_2 != -1) {
                    s32 his_record_4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    s32 new_phase = nm::view::WrestlerView(his_record_4).phase() + 1;
                    nm::view::WrestlerView(his_record_4).phase() = new_phase;
                    s32 his_record_5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    native::glb_apply_strike_to_target(his_record_5, strike_target_2, 1);
                }
                native::wh_find_touching_wrestler((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
                native::core_push_out_of_walls_striking((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a));
                native::maf_on_animation_ending((s32)step.a, 0);
            }
        } else if (phase == 0) {
            native::sh_clear_previous_controls((s32)nm::view::StepContextView(step).slot());
            s32 his_record_6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 new_phase_2 = nm::view::WrestlerView(his_record_6).phase() + 1;
            nm::view::WrestlerView(his_record_6).phase() = new_phase_2;
            run_phase_1 = true;
        }
    }

    if (!run_phase_1) {
        return;
    }

    s32 his_record_7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 flags_8a = nm::view::WrestlerView(his_record_7).flags_8a();
    bool do_walk = true;
    if ((flags_8a & 0x80) != 0) {
        s32 anim_frames_left = nm::view::WrestlerView(his_record_7).anim_frames_left();
        if (anim_frames_left <= 0) {
            nm::view::WrestlerView(his_record_7).flags_8a() = (u16)(flags_8a & 0xFF7F);
        }
        s32 his_record_8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 flags_8a_bit7_2 = nm::view::WrestlerView(his_record_8).flags_8a() & 0x80;
        do_walk = (flags_8a_bit7_2 == 0);
    }
    if (do_walk) {
        s32 his_record_9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 area_bits_bit1 = nm::view::WrestlerView(his_record_9).area_bits() & 2;
        if (area_bits_bit1 == 0) {
            s32 controls_held = nm::view::StepContextView(step).controls_held();
            native::gla_walk_by_stick((s32)step.a, controls_held, 2);
            s32 his_record_10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 target_angle = nm::view::WrestlerView(his_record_10).travel_angle();
            native::pmc_turn_toward(his_record_10, target_angle, 0x155, 0x200);
        }
    }

    // Read the attack input.
    native::glc_read_attack_input((s32)nm::view::StepContextView(step).slot(), (s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0xED);
    s32 his_record_11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 attack_input = nm::view::WrestlerView(his_record_11).attack_input();
    s32 attack_input_low_2_bits = attack_input & 3;
    if (attack_input_low_2_bits == 0) {
        return;
    }

    auto w11 = nm::view::WrestlerView(his_record_11);
    s32 posture = static_cast<s32>(
        (static_cast<u32>(static_cast<u8>(w11.posture())) << 24) |
        (static_cast<u32>(static_cast<u8>(w11.attack_input())) << 16) |
        (static_cast<u32>(static_cast<u8>(w11.meter_flags())) << 8) |
        static_cast<u32>(static_cast<u8>(w11.held_flags())));
    s32 attack_input_bit0 = attack_input & 1;
    if ((posture & 0xC0000) == 0x40000) {
        native::wh_change_state(his_record_11, 0x50);
        s32 his_record_12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_12).phase() = 1;
        return;
    }

    if (attack_input_bit0 != 0) {
        s32 area_bits_bit1_2 = nm::view::WrestlerView(his_record_11).area_bits() & 2;
        if (area_bits_bit1_2 == 0) {
            s32 held_flags_bit0 = nm::view::WrestlerView(his_record_11).held_flags() & 1;
            native::wh_change_state(his_record_11, static_cast<s32>((held_flags_bit0 != 0) ? 0x27 : 0x23));
        } else {
            native::ama_start_apron_attack((s32)step.a);
        }
        return;
    }

    s32 area_bits_3 = nm::view::WrestlerView(his_record_11).area_bits();
    s32 area_bits_bit1_3 = area_bits_3 & 2;
    s32 area_bits_bit0 = area_bits_3 & 1;
    // Situational attacks, tested in priority order.
    if (area_bits_bit1_3 != 0) {
        native::ama_start_apron_attack((s32)step.a);
        return;
    }

    bool do_state_c9 = false;
    if (area_bits_bit0 != 0) {
        P<void> target_record_2 = nm::view::StepContextView(step).target_record();
        u32 target_record_half_82 = nm::view::WrestlerView(target_record_2).area_bits();
        s32 target_record_half_82_bit10 = (s32)(target_record_half_82 & 0x400u);
        if ((target_record_half_82_bit10 != 0) && ((f64)nm::view::WrestlerView(his_record_11).target_distance() < nm::ref<f64>(nm::addr::row_effect_colours_kind_0_1))) {
            s32 target_record_word_60 = nm::view::WrestlerView(target_record_2).zone_index();
            s32 his_record_11_travel_angle = nm::view::WrestlerView(his_record_11).travel_angle();
            s32 target_record_word_60_times_4 = target_record_word_60 * 4;
            s32 side_angles_entry = *P<s32>(nm::addr::side_angles + (u32)target_record_word_60_times_4);
            s32 diff = native::math_angle_difference(side_angles_entry, his_record_11_travel_angle);
            s32 magnitude = native::math_iabs(diff);
            s32 within_climb_arc = magnitude < 0x400;
            do_state_c9 = (within_climb_arc != 0);
        }
    }
    if (do_state_c9) {
        native::wh_change_state((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xC9);
        return;
    }

    s32 his_record_13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 held_flags_bit0_2 = nm::view::WrestlerView(his_record_13).held_flags() & 1;
    if (held_flags_bit0_2 != 0) {
        native::wh_change_state(his_record_13, 0x26);
        return;
    }

    s32 in_elevated_area = nm::view::WrestlerView(his_record_13).area_bits() & 0x3C0;
    bool do_state_bf = false;
    if (in_elevated_area != 0) {
        P<void> target_record_3 = nm::view::StepContextView(step).target_record();
        u32 target_record_half_82_2 = nm::view::WrestlerView(target_record_3).area_bits();
        s32 target_record_half_82_bit2 = (s32)(target_record_half_82_2 & 4u);
        if ((target_record_half_82_bit2 != 0) && ((f64)nm::view::WrestlerView(his_record_13).target_distance() < nm::f64_160_42())) {
            s32 travel_angle = nm::view::WrestlerView(his_record_13).travel_angle();
            s32 facing = nm::view::WrestlerView(his_record_13).facing();
            s32 diff = native::math_angle_difference(travel_angle, facing);
            s32 magnitude_2 = native::math_iabs(diff);
            s32 within_edge_arc = magnitude_2 < 0x400;
            do_state_bf = (within_edge_arc != 0);
        }
    }
    if (do_state_bf) {
        native::wh_change_state((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xBF);
        return;
    }

    P<void> target_record = nm::view::StepContextView(step).target_record();
    s32 target_flags_80_bit5 = nm::view::WrestlerView(target_record).flags_80() & 0x20;
    bool do_state_24 = false;
    if (target_flags_80_bit5 != 0) {
        s32 his_record_17 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 target_area_bits = nm::view::WrestlerView(target_record).area_bits();
        u32 his_record_half_82 = nm::view::WrestlerView(his_record_17).area_bits();
        s32 shared_area_bits = (s32)(his_record_half_82 & target_area_bits);
        s32 shared_floor_area = shared_area_bits & 0x3C5;
        if (shared_floor_area != 0) {
            s32 his_record_word_10c = nm::view::WrestlerView(his_record_17).facing();
            s32 target_facing = nm::view::WrestlerView(target_record).facing();
            s32 diff = native::math_angle_difference(his_record_word_10c, target_facing);
            s32 magnitude_3 = native::math_iabs(diff);
            s32 facing_within_range = magnitude_3 < 0x601;
            do_state_24 = (facing_within_range == 0);
        }
    }
    if (do_state_24) {
        native::wh_change_state((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x24);
        return;
    }

    P<void> wrestler_2 = nm::view::StepContextView(step).target_record();
    if ((nm::view::WrestlerView(wrestler_2).posture() & 1) != 0) {
        s32 his_record_14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 both_in_ring_post1 = (nm::view::WrestlerView(his_record_14).area_bits() & nm::view::WrestlerView(wrestler_2).area_bits()) & 1;
        if ((both_in_ring_post1 != 0) && ((f64)nm::view::WrestlerView(his_record_14).target_distance() < nm::f64_180_15())) {
            native::wh_change_state(his_record_14, 0x2B);
            return;
        }
        wrestler_2 = nm::view::StepContextView(step).target_record();
    }

    s32 wrestler;
    if ((nm::view::WrestlerView(wrestler_2).posture() & 8) != 0) {
        wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 both_in_ring_post8 = (nm::view::WrestlerView(wrestler).area_bits() & nm::view::WrestlerView(wrestler_2).area_bits()) & 1;
        if ((both_in_ring_post8 != 0) && ((f64)nm::view::WrestlerView(wrestler).target_distance() < nm::f64_180_16())) {
            native::wh_change_state(wrestler, 0x2C);
            return;
        }
    } else {
        wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    }

    f32 target_distance = nm::view::WrestlerView(wrestler).target_distance();
    f64 double_80150e10 = nm::f64_100_18();
    s32 base_move_slot = 0xAE;
    // Ordinary strike: choose near or far version and start its animation.
    if ((f64)target_distance < double_80150e10) {
        base_move_slot = 0xAC;
    }
    s32 attack_input_2 = nm::view::WrestlerView(wrestler).attack_input();
    s32 slot_2 = nm::view::StepContextView(step).slot();
    s32 strike_move_slot = base_move_slot + (s32)((attack_input_2 & 0x20) != 0);
    native::gameplay_wrestler_set_move(wrestler, slot_2, strike_move_slot);
    s32 file = native::movex_anim((s32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
    s32 his_record_15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    native::ama_start_animation(his_record_15, file, 3);
    s32 his_record_16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 new_phase_3 = nm::view::WrestlerView(his_record_16).phase() + 1;
    nm::view::WrestlerView(his_record_16).phase() = new_phase_3;
}

// func_801068AC (ai_plan_65_66_climb_turnbuckle_and_dive)
// Computer-player plans 65/66 (climb the turnbuckle and dive): goes to the corner, climbs,
// waits on top for the target to be in a hittable situation, then dives or climbs down.
void gce_ai_plan_65_66_climb_turnbuckle_and_dive(void) {
    s32 ai_record_4 = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_record_4).plan_step());
    s32 plan_step_off = (s32)(plan_step * 4);
    if (!(plan_step < 5U)) {
        return;
    }


    auto advance_plan_step = [&](s32 rec) {
        s32 new_plan_step = nm::view::AiRecordView(rec).plan_step() + 1;
        nm::view::AiRecordView(rec).plan_step() = new_plan_step;
    };

    switch (plan_step) {
    // Step 0: work out how to reach the corner from where he is.
    case 0: {
        s32 ai_record = nm::ref<s32>(nm::addr::ai_record_now);
        P<void> wrestler_4 = nm::ai_wrestler_now();
        nm::view::AiRecordView(ai_record).step_counter() = 0;
        s32 area_bits = nm::view::WrestlerView(wrestler_4).area_bits();
        s32 area_bits_bit2 = area_bits & 4;

        auto start_climb_buttons = [&]() {
            s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
            s32 target_corner = nm::view::AiRecordView(rec).target_corner();
            nm::view::AiRecordView(rec).buttons_pressed() = 4;
            s32 cur_step = nm::view::AiRecordView(rec).plan_step();
            s32 corner_bits = *P<u16>(nm::addr::corner_stick_bits + (u32)(target_corner * 2));
            s32 next_step = cur_step + 1;
            nm::view::AiRecordView(rec).plan_step() = next_step;
            s32 btn = corner_bits | 4;
            nm::view::AiRecordView(rec).built_buttons() = (s16)btn;
            nm::view::AiRecordView(rec).buttons_held() = (s16)btn;
        };

        if (area_bits_bit2 != 0) {
            native::ai_set_plan(0);
            break;
        }
        s32 area_bits_bit0 = area_bits & 1;
        s32 area_bits_bit1 = area_bits & 2;
        if (area_bits_bit0 != 0) {
            if (native::sls_ai_corner_is_free((s32)nm::view::AiRecordView(ai_record).target_corner()) == 0) {
                native::ai_set_plan(0);
            } else {
                start_climb_buttons();
            }
        } else if (area_bits_bit1 != 0) {
            s32 ai_flags_bit5 = nm::view::AiRecordView(ai_record).ai_flags() & 0x20;
            bool can_climb = (ai_flags_bit5 == 0);
            if (!can_climb) {
                u32 tag_bits = nm::view::WrestlerView(wrestler_4).tag_bits();
                s32 tag_legal_bits = (s32)(tag_bits & 0xC0u);
                can_climb = (tag_legal_bits == 0);
            }
            if (can_climb) {
                start_climb_buttons();
            } else {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    // Steps 1-3: get to the corner and climb.
    case 1: {
        s32 ai_record_2 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation = nm::view::AiRecordView(ai_record_2).own_situation();
        if (own_situation == 2) {
            advance_plan_step(nm::ref<s32>(nm::addr::ai_record_now));
        } else if (own_situation < 3) {
            if (own_situation != 1) {
                native::ai_set_plan(0);
                break;
            }
            s32 step_counter_plus_1 = nm::view::AiRecordView(ai_record_2).step_counter() + 1;
            nm::view::AiRecordView(ai_record_2).step_counter() = step_counter_plus_1;
            if (step_counter_plus_1 < 0x1F) {
                s32 built_buttons = nm::view::AiRecordView(ai_record_2).built_buttons();
                nm::view::AiRecordView(ai_record_2).buttons_pressed() = 4;
                nm::view::AiRecordView(ai_record_2).buttons_held() = (u16)built_buttons;
            } else {
                native::ai_set_plan(0);
            }
        } else {
            if (own_situation != 0xA) {
                native::ai_set_plan(0);
            } else {
                advance_plan_step(nm::ref<s32>(nm::addr::ai_record_now));
            }
        }
        break;
    }
    case 2: {
        P<void> wrestler_5 = nm::ai_wrestler_now();
        s32 state = nm::view::WrestlerView(wrestler_5).state();
        s32 state_below_11 = state < 0xB;

        auto hold_built_buttons = [&]() {
            s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
            s32 bb = nm::view::AiRecordView(rec).built_buttons();
            nm::view::AiRecordView(rec).buttons_held() = (u16)bb;
        };

        if (state == 0xA) {
            advance_plan_step(nm::ref<s32>(nm::addr::ai_record_now));
        } else if (state_below_11 != 0) {
            if (state == 3) {
                hold_built_buttons();
            } else {
                native::ai_set_plan(static_cast<s32>((state == 4) ? 0x77 : 0));
            }
        } else {
            s32 state_below_160 = state < 0xA0;
            s32 state_below_158 = state < 0x9E;
            if ((state_below_160 != 0) && (state_below_158 == 0)) {
                hold_built_buttons();
            } else {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    case 3: {
        P<void> wrestler_3 = nm::ai_wrestler_now();
        s32 state_2 = nm::view::WrestlerView(wrestler_3).state();
        if (state_2 == 0xA) {
            s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ai_record_11).buttons_held() = 4U;
            s32 turnbuckle_bits_bit1 = nm::view::WrestlerView(wrestler_3).turnbuckle_bits() & 2;
            if (turnbuckle_bits_bit1 != 0) {
                advance_plan_step(ai_record_11);
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Step 4: on top; dive when the target's situation allows, otherwise bail out.
    case 4: {
        s32 ai_record_3 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_2 = nm::view::AiRecordView(ai_record_3).own_situation();
        if (own_situation_2 != 0x19) {
            native::ai_set_plan(0);
            break;
        }
        P<void> wrestler_6 = nm::ai_wrestler_now();
        if ((nm::view::WrestlerView(wrestler_6).turnbuckle_bits() & 8) != 0) {
            nm::view::AiRecordView(ai_record_3).buttons_held() = 4;
            break;
        }

        auto hold_button_4 = [&]() {
            s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec).buttons_held() = 4;
        };

        auto press_dive_buttons = [&]() {
            s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec).buttons_held() = 4U;
            nm::view::AiRecordView(rec).buttons_pressed() = 0x10;
        };

        auto handle_default_target_sit = [&]() {
            s32 wrestler = nm::ref<s32>(nm::addr::ai_target_now);
            if ((nm::view::WrestlerView(wrestler).flags_80() & 1) != 0) {
                hold_button_4();
            } else {
                s32 ai_record_9 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 level_values = nm::view::AiRecordView(ai_record_9).level_values();
                f64 estimate_of_68_2 = (f64)nm::view::AiRecordView(ai_record_9).estimate_of_68();
                bool trigger = !(estimate_of_68_2 < ((f64)*P<f32>(P<void>(level_values) + 0x60) + nm::ai_plan_65_66_f64_50()));
                if (!trigger) {
                    f64 double_80150300 = nm::ai_plan_65_66_f64_130();
                    if (!(double_80150300 < estimate_of_68_2) || (nm::view::WrestlerView(wrestler).state() == 3)) {
                        trigger = true;
                    }
                }
                if (trigger) {
                    press_dive_buttons();
                }
            }
        };

        s32 target_situation = nm::view::AiRecordView(ai_record_3).target_situation();
        u32 target_situation_minus_15 = (u32)(target_situation - 0xF);
        if (target_situation_minus_15 < 0x23U) {
            switch (target_situation) {
            case 48:
            case 49:
                press_dive_buttons();
                break;
            case 19: {
                s32 ai_record_7 = nm::ref<s32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ai_record_7).buttons_held() = 4;
                [[fallthrough]];
            }
            case 15:
            case 16: {
                if ((s32)nm::ai_personality_2() != 2) {
                    P<void> wrestler_7 = nm::ai_wrestler_now();
                    s32 meter_flags_bit1 = nm::view::WrestlerView(wrestler_7).meter_flags() & 2;
                    if (meter_flags_bit1 == 0) {
                        s32 ai_record_5 = nm::ref<s32>(nm::addr::ai_record_now);
                        s32 target_down_time_below_31 = nm::view::AiRecordView(ai_record_5).target_down_time() < 0x1F;
                        if (target_down_time_below_31 == 0) {
                            s32 roll_won = native::core_chance_in_1000(0xC8);
                            if (roll_won != 0) {
                                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 4U;
                                native::rom_ai_pick_taunt_stick_direction();
                            }
                        }
                    }
                }
                break;
            }
            case 38: {
                s32 wrestler_2 = nm::ref<s32>(nm::addr::ai_target_now);
                s32 flags_80_bit7 = nm::view::WrestlerView(wrestler_2).flags_80() & 0x80;
                if (flags_80_bit7 == 0) {
                    hold_button_4();
                }
                break;
            }
            default:
                handle_default_target_sit();
                break;
            }
        } else {
            handle_default_target_sit();
        }
        break;
    }
    }
}

// func_80120D98 (build_action_target_list)
// Builds the list of candidate targets (other wrestlers, and for most kinds also match objects)
// for an action of the given kind: clears the list, selects the eligibility test for the kind,
// collects every other slot that passes, then orders the entries.
void gce_build_action_target_list(P<void> wrestler, s32 arg1, u32 kind, s32 list) {
    s32 slot_count = nm_slot_count();

    s32 clear_idx = 0xA;
    s32 gfx_cursor_3 = list + 0x28;
    do {
        *P<s32>(P<void>(gfx_cursor_3) + 0x0) = -1;
        clear_idx -= 1;
        gfx_cursor_3 -= 4;
    } while (clear_idx >= 0);

    s32 exclude_flags_80 = 0;
    s32 exclude_area_bits = 0;
    s32 require_flags_mask = -1;
    s32 include_state = -1;

    // Choose the eligibility rule for this kind of action.
    if (kind < 0x20U) {
        switch (kind) {
        case 0: {
            s32 grab_flags = nm::view::WrestlerView(wrestler).grab_flags();
            s32 grab_flags_bit3 = grab_flags & 8;
            s32 grab_flags_bit5 = grab_flags & 0x20;
            if (grab_flags_bit3 != 0) {
                exclude_flags_80 = 0xC3;
                exclude_area_bits = 0x1A;
                require_flags_mask = 0x20;
            } else {
                exclude_flags_80 = 3;
                if (grab_flags_bit5 != 0) {
                    exclude_area_bits = 6;
                } else {
                    s32 area_bits = nm::view::WrestlerView(wrestler).area_bits();
                    s32 area_bits_bit0 = area_bits & 1;
                    include_state = 0x52;
                    if (area_bits_bit0 != 0) {
                        exclude_area_bits = 4;
                    } else {
                        if ((area_bits & 0x3C0) != 0) {
                            exclude_area_bits = 4;
                        }
                    }
                }
            }
            break;
        }
        case 1:
        case 3:
        case 21:
        case 22:
        case 25:
        case 28:
        case 29:
        case 30: {
            s32 area_bits_2 = nm::view::WrestlerView(wrestler).area_bits();
            s32 area_bits_bit0_2 = area_bits_2 & 1;
            exclude_flags_80 = 0xD;
            if (area_bits_bit0_2 != 0) {
                exclude_area_bits = 4;
            } else {
                s32 area_bits_bit2 = area_bits_2 & 4;
                if (area_bits_bit2 != 0) {
                    exclude_area_bits = 0x3C1;
                }
            }
            include_state = 9;
            break;
        }
        case 10:
        case 13: {
            s32 area_bits_3 = nm::view::WrestlerView(wrestler).area_bits();
            s32 area_bits_bit0_3 = area_bits_3 & 1;
            exclude_flags_80 = 0xD;
            if (area_bits_bit0_3 != 0) {
                exclude_area_bits = 4;
            } else {
                s32 area_bits_bit1 = area_bits_3 & 2;
                if (area_bits_bit1 == 0) {
                    exclude_area_bits = 3;
                } else {
                }
            }
            break;
        }
        case 5:
        case 8:
        case 9:
        case 12:
        case 31: {
            s32 anim_frame = nm::view::WrestlerView(wrestler).anim_frame();
            s32 window_end_frame = nm::view::WrestlerView(wrestler).window_end_frame();
            exclude_flags_80 = 5;
            bool widen_mask = (anim_frame < window_end_frame);
            if (!widen_mask) {
                s32 move_record = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
                s32 move_record_word_20 = nm::view::MoveRecordView(move_record).flags();
                s32 move_record_word_20_bit8 = move_record_word_20 & 0x100;
                widen_mask = (move_record_word_20_bit8 != 0);
            }
            if (widen_mask) {
                exclude_flags_80 = 0xD;
            } else if (anim_frame == window_end_frame) {
                require_flags_mask = 8;
            }
            s32 area_bits_4 = nm::view::WrestlerView(wrestler).area_bits();
            s32 area_bits_bit0_4 = area_bits_4 & 1;
            s32 area_bits_bit2_chk = area_bits_4 & 4;
            if (area_bits_bit0_4 != 0) {
                exclude_area_bits = 0x404;
            } else if (area_bits_bit2_chk != 0) {
                exclude_area_bits = 3;
            }
            include_state = 0x82;
            break;
        }
        case 6:
        case 7:
        case 11:
        case 14: {
            s32 anim_frame_2 = nm::view::WrestlerView(wrestler).anim_frame();
            s32 window_end_frame_2 = nm::view::WrestlerView(wrestler).window_end_frame();
            exclude_flags_80 = 5;
            if (anim_frame_2 < window_end_frame_2) {
                require_flags_mask = 0x80000;
            } else if (anim_frame_2 == window_end_frame_2) {
                require_flags_mask = 8;
            }
            s32 area_bits_5 = nm::view::WrestlerView(wrestler).area_bits();
            s32 area_bits_bit0_5 = area_bits_5 & 1;
            s32 area_bits_bit2_2 = area_bits_5 & 4;
            if (area_bits_bit0_5 != 0) {
                exclude_area_bits = 4;
            } else if (area_bits_bit2_2 != 0) {
                exclude_area_bits = 3;
            } else {
            }
            break;
        }
        case 15:
        case 16: {
            s32 area_bits_6 = nm::view::WrestlerView(wrestler).area_bits();
            s32 area_bits_bit0_6 = area_bits_6 & 1;
            exclude_flags_80 = 5;
            if (area_bits_bit0_6 != 0) {
                exclude_area_bits = 4;
            } else {
                s32 area_bits_bit2_chk = area_bits_6 & 4;
                if (area_bits_bit2_chk != 0) {
                    exclude_area_bits = 3;
                }
            }
            include_state = 0x82;
            break;
        }
        case 17:
            exclude_flags_80 = 0xD;
            exclude_area_bits = 6;
            break;
        case 18:
            exclude_flags_80 = 5;
            exclude_area_bits = 5;
            break;
        case 19:
            exclude_flags_80 = 0xD;
            exclude_area_bits = 3;
            break;
        case 2:
        case 4:
            exclude_flags_80 = 5;
            require_flags_mask = 8;
            break;
        case 23:
            exclude_flags_80 = 0xD;
            break;
        case 20:
            exclude_flags_80 = 0x205;
            require_flags_mask = 0x100;
            break;
        case 24:
            exclude_flags_80 = 0xD;
            include_state = 9;
            break;
        case 26:
            exclude_flags_80 = 0xD;
            require_flags_mask = 0x80000;
            break;
        case 27:
            exclude_flags_80 = 0xD;
            exclude_area_bits = 0x3C3;
            break;
        }
    }

    s32 exclude_area_hi = exclude_area_bits << 0x10;
    nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 target_count = 0;
    s32 i = 0;
    s32 gfx_cursor_2 = list;
    do {
        s32 slot = nm::view::WrestlerView(wrestler).slot();
        // Collect every other wrestler that passes the rule.
        if (i != slot) {
            auto cand = wrestlers[i];
            s32 superstar_id = cand.superstar_s();
            if (superstar_id != -1) {
                bool ok = !(native::hiac_is_active() && !native::hiac_same_plane(slot, i));
                if (ok && kind == 0x18) {
                    s32 prop_entry_base = (arg1 * 0xB4) + (s32)0x80170000u;
                    s32 prop_owner_slot = *P<s32>(P<void>(prop_entry_base) - 0x51E0);
                    ok = (i != prop_owner_slot);
                }
                if (ok) {
                    u32 wrestler_area_bits = cand.area_bits();
                    u32 wrestler_flags_80 = cand.flags_80();
                    s32 wrestler_state = cand.state();
                    s32 wrestler_area_hi = (s32)(wrestler_area_bits << 0x10);
                    s32 wrestler_combined_bits = (s32)wrestler_flags_80 | wrestler_area_hi;
                    bool state_match = (wrestler_state == include_state);
                    if (!state_match) {
                        s32 excluded_bits = wrestler_combined_bits & (exclude_flags_80 | exclude_area_hi);
                        if (excluded_bits == 0) {
                            s32 required_bits = wrestler_combined_bits & require_flags_mask;
                            state_match = (required_bits != 0);
                        }
                    }
                    ok = state_match;
                }
                if (ok && (kind == 0)) {
                    s32 wrestler_word_c = nm::view::WrestlerView(wrestler).partner_slot_c();
                    ok = (i != wrestler_word_c);
                }
                if (ok) {
                    *P<s32>(P<void>(gfx_cursor_2) + 0x0) = i;
                    gfx_cursor_2 += 4;
                    target_count += 1;
                }
            }
        }
        i += 1;
    } while (i < slot_count);

    // Most kinds also consider the match objects.
    if (!((u32)(s32)(kind - 0x19) < 2U)) {
        s32 j = 0;
        f64 double_80150da0 = nm::f64_150_9();
        P<void> match_object(nm::addr::match_objects);
        u32 prop_cursor = static_cast<u32>((target_count * 4) + list);
        do {
            if (nm::view::MatchObjectView(match_object).kind() == 0x19) {
                s32 flags = nm::view::MatchObjectView(match_object).flags_w();
                s32 ladder_ready_bits = flags & 0x41040000;
                if (ladder_ready_bits == 0x01040000) {
                    f32 y = nm::view::MatchObjectView(match_object).y();
                    f32 y_2 = nm::view::WrestlerView(wrestler).y();
                    s32 magnitude = (f64)native::misc_abs_float(static_cast<f32>(y - y_2)) < double_80150da0;
                    if (!magnitude) {
                        if (kind == 0x18) {
                            prop_cursor = native::six_rw_prop_append_at(static_cast<u32>(list), prop_cursor, j + 0x64);
                        }
                    } else {
                        prop_cursor = native::six_rw_prop_append_at(static_cast<u32>(list), prop_cursor, j + 0x64);
                    }
                }
            }
            j += 1;
            match_object += 0xB4;
        } while (j < 7);
    }

    // Order the collected entries.
    if (*P<s32>(P<void>(list) + 0x0) != -1) {
        s32 gfx_cursor_4 = list;
        for (;;) {
            s32 next = *P<s32>(P<void>(gfx_cursor_4) + 0x0);
            s32 target_slot = nm::view::WrestlerView(wrestler).target_slot();
            if (next != target_slot) {
                gfx_cursor_4 += 4;
                s32 next_2 = *P<s32>(P<void>(gfx_cursor_4) + 0x0);
                if (next_2 != -1) {
                    continue;
                }
            } else if (gfx_cursor_4 != list) {
                s32 list_next = *P<s32>(P<void>(list) + 0x0);
                *P<s32>(P<void>(list) + 0x0) = next;
                *P<s32>(P<void>(gfx_cursor_4) + 0x0) = list_next;
            }
            break;
        }
    }
}

// Host-array mirror of gce_build_action_target_list: fills out_list[0..max_entries-1] with -1,
// collects eligible wrestlers and (capped at kContactListEntries) match objects, and moves
// the wrestler's current target_slot to the front when present.
void gce_build_action_target_list_host(P<void> wrestler, s32 arg1, u32 kind, s32* out_list, s32 max_entries) {
    if (out_list == nullptr || max_entries <= 0) {
        return;
    }
    for (s32 c = 0; c < max_entries; ++c) {
        out_list[c] = -1;
    }

    s32 slot_count = nm_slot_count();
    s32 exclude_flags_80 = 0;
    s32 exclude_area_bits = 0;
    s32 require_flags_mask = -1;
    s32 include_state = -1;

    // Choose the eligibility rule for this kind of action.
    if (kind < 0x20U) {
        switch (kind) {
        case 0: {
            s32 grab_flags = nm::view::WrestlerView(wrestler).grab_flags();
            s32 grab_flags_bit3 = grab_flags & 8;
            s32 grab_flags_bit5 = grab_flags & 0x20;
            if (grab_flags_bit3 != 0) {
                exclude_flags_80 = 0xC3;
                exclude_area_bits = 0x1A;
                require_flags_mask = 0x20;
            } else {
                exclude_flags_80 = 3;
                if (grab_flags_bit5 != 0) {
                    exclude_area_bits = 6;
                } else {
                    s32 area_bits = nm::view::WrestlerView(wrestler).area_bits();
                    s32 area_bits_bit0 = area_bits & 1;
                    include_state = 0x52;
                    if (area_bits_bit0 != 0) {
                        exclude_area_bits = 4;
                    } else if ((area_bits & 0x3C0) != 0) {
                        exclude_area_bits = 4;
                    }
                }
            }
            break;
        }
        case 1:
        case 3:
        case 21:
        case 22:
        case 25:
        case 28:
        case 29:
        case 30: {
            s32 area_bits_2 = nm::view::WrestlerView(wrestler).area_bits();
            s32 area_bits_bit0_2 = area_bits_2 & 1;
            exclude_flags_80 = 0xD;
            if (area_bits_bit0_2 != 0) {
                exclude_area_bits = 4;
            } else if ((area_bits_2 & 4) != 0) {
                exclude_area_bits = 0x3C1;
            }
            include_state = 9;
            break;
        }
        case 10:
        case 13: {
            s32 area_bits_3 = nm::view::WrestlerView(wrestler).area_bits();
            s32 area_bits_bit0_3 = area_bits_3 & 1;
            exclude_flags_80 = 0xD;
            if (area_bits_bit0_3 != 0) {
                exclude_area_bits = 4;
            } else if ((area_bits_3 & 2) == 0) {
                exclude_area_bits = 3;
            }
            break;
        }
        case 5:
        case 8:
        case 9:
        case 12:
        case 31: {
            s32 anim_frame = nm::view::WrestlerView(wrestler).anim_frame();
            s32 window_end_frame = nm::view::WrestlerView(wrestler).window_end_frame();
            exclude_flags_80 = 5;
            bool widen_mask = (anim_frame < window_end_frame);
            if (!widen_mask) {
                s32 move_record = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
                s32 move_record_word_20 = nm::view::MoveRecordView(move_record).flags();
                widen_mask = ((move_record_word_20 & 0x100) != 0);
            }
            if (widen_mask) {
                exclude_flags_80 = 0xD;
            } else if (anim_frame == window_end_frame) {
                require_flags_mask = 8;
            }
            s32 area_bits_4 = nm::view::WrestlerView(wrestler).area_bits();
            if ((area_bits_4 & 1) != 0) {
                exclude_area_bits = 0x404;
            } else if ((area_bits_4 & 4) != 0) {
                exclude_area_bits = 3;
            }
            include_state = 0x82;
            break;
        }
        case 6:
        case 7:
        case 11:
        case 14: {
            s32 anim_frame_2 = nm::view::WrestlerView(wrestler).anim_frame();
            s32 window_end_frame_2 = nm::view::WrestlerView(wrestler).window_end_frame();
            exclude_flags_80 = 5;
            if (anim_frame_2 < window_end_frame_2) {
                require_flags_mask = 0x80000;
            } else if (anim_frame_2 == window_end_frame_2) {
                require_flags_mask = 8;
            }
            s32 area_bits_5 = nm::view::WrestlerView(wrestler).area_bits();
            if ((area_bits_5 & 1) != 0) {
                exclude_area_bits = 4;
            } else if ((area_bits_5 & 4) != 0) {
                exclude_area_bits = 3;
            }
            break;
        }
        case 15:
        case 16: {
            s32 area_bits_6 = nm::view::WrestlerView(wrestler).area_bits();
            exclude_flags_80 = 5;
            if ((area_bits_6 & 1) != 0) {
                exclude_area_bits = 4;
            } else if ((area_bits_6 & 4) != 0) {
                exclude_area_bits = 3;
            }
            include_state = 0x82;
            break;
        }
        case 17:
            exclude_flags_80 = 0xD;
            exclude_area_bits = 6;
            break;
        case 18:
            exclude_flags_80 = 5;
            exclude_area_bits = 5;
            break;
        case 19:
            exclude_flags_80 = 0xD;
            exclude_area_bits = 3;
            break;
        case 2:
        case 4:
            exclude_flags_80 = 5;
            require_flags_mask = 8;
            break;
        case 23:
            exclude_flags_80 = 0xD;
            break;
        case 20:
            exclude_flags_80 = 0x205;
            require_flags_mask = 0x100;
            break;
        case 24:
            exclude_flags_80 = 0xD;
            include_state = 9;
            break;
        case 26:
            exclude_flags_80 = 0xD;
            require_flags_mask = 0x80000;
            break;
        case 27:
            exclude_flags_80 = 0xD;
            exclude_area_bits = 0x3C3;
            break;
        }
    }

    s32 exclude_area_hi = exclude_area_bits << 0x10;
    nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 target_count = 0;
    s32 i = 0;
    do {
        s32 slot = nm::view::WrestlerView(wrestler).slot();
        if (i != slot) {
            auto cand = wrestlers[i];
            if (cand.superstar_s() != -1) {
                bool ok = !(native::hiac_is_active() && !native::hiac_same_plane(slot, i));
                if (ok && kind == 0x18) {
                    s32 prop_entry_base = (arg1 * 0xB4) + (s32)0x80170000u;
                    s32 prop_owner_slot = *P<s32>(P<void>(prop_entry_base) - 0x51E0);
                    ok = (i != prop_owner_slot);
                }
                if (ok) {
                    u32 wrestler_area_bits = cand.area_bits();
                    u32 wrestler_flags_80 = cand.flags_80();
                    s32 wrestler_state = cand.state();
                    s32 wrestler_combined_bits = (s32)wrestler_flags_80 | (s32)(wrestler_area_bits << 0x10);
                    bool state_match = (wrestler_state == include_state);
                    if (!state_match) {
                        if ((wrestler_combined_bits & (exclude_flags_80 | exclude_area_hi)) == 0) {
                            state_match = ((wrestler_combined_bits & require_flags_mask) != 0);
                        }
                    }
                    ok = state_match;
                }
                if (ok && (kind == 0)) {
                    ok = (i != nm::view::WrestlerView(wrestler).partner_slot_c());
                }
                if (ok && (target_count + 1 < max_entries)) {
                    out_list[target_count] = i;
                    target_count += 1;
                }
            }
        }
        i += 1;
    } while (i < slot_count);

    // Most kinds also consider the match objects, capped at kContactListEntries entries.
    if (!((u32)(s32)(kind - 0x19) < 2U)) {
        const s32 prop_cap = static_cast<s32>(nm::consts::Replay::kContactListEntries);
        s32 j = 0;
        f64 double_80150da0 = nm::f64_150_9();
        P<void> match_object(nm::addr::match_objects);
        s32 prop_idx = target_count;
        auto append_prop = [&](s32 entry) {
            if (prop_idx < prop_cap && (prop_idx + 1 < max_entries)) {
                out_list[prop_idx] = entry;
                prop_idx += 1;
            }
        };
        do {
            if (nm::view::MatchObjectView(match_object).kind() == 0x19) {
                s32 flags = nm::view::MatchObjectView(match_object).flags_w();
                if ((flags & 0x41040000) == 0x01040000) {
                    f32 y = nm::view::MatchObjectView(match_object).y();
                    f32 y_2 = nm::view::WrestlerView(wrestler).y();
                    bool within_y = (f64)native::misc_abs_float(static_cast<f32>(y - y_2)) < double_80150da0;
                    if (within_y || kind == 0x18) {
                        append_prop(j + 0x64);
                    }
                }
            }
            j += 1;
            match_object += 0xB4;
        } while (j < 7);
    }

    // Order the collected entries: move current target_slot to index 0 when present.
    if (out_list[0] != -1) {
        s32 idx = 0;
        for (;;) {
            s32 next = out_list[idx];
            s32 target_slot = nm::view::WrestlerView(wrestler).target_slot();
            if (next != target_slot) {
                idx += 1;
                if (idx < max_entries && out_list[idx] != -1) {
                    continue;
                }
            } else if (idx != 0) {
                s32 first = out_list[0];
                out_list[0] = next;
                out_list[idx] = first;
            }
            break;
        }
    }
}

// func_8013EE00 (try_c_left_action)
// Handles the C-Left button from a neutral stance: weapon pick-up or pull, context actions on
// the target (pin or submission attempts on a downed man, helping a partner), a foul that plays
// the warning sound, or a taunt-type fallback. Returns non-zero when an action was started.
s32 gce_try_c_left_action(P<void> step) {
    s32 wrestler_count = nm_slot_count();
    u16 controls_held = nm::view::StepContextView(step).controls_held();
    if ((controls_held & 2) == 0) {
        return 0;
    }

    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 control_flags_bit2 = nm::view::WrestlerView(his_record).control_flags() & 4;
    // Look for an object within reach to pick up.
    if (control_flags_bit2 != 0) {
        nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 i = 0;
        s32 scan_limit = wrestler_count;
        for (;;) {
            auto other = wrestlers[i];
            bool active_other = false;
            if (other.superstar_s() != -1) {
                s32 his_rec_cur = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s16 his_slot = nm::view::WrestlerView(his_rec_cur).slot();
                if (i != his_slot && (other.control_flags() & 0x10u) != 0) {
                    active_other = true;
                }
            }
            if (active_other) {
                scan_limit = wrestler_count;
                if ((other.flags_8c() & 0x800u) == 0) {
                    break;
                }
            }
            i += 1;
            if (i >= wrestler_count) {
                scan_limit = wrestler_count;
                break;
            }
        }
        if (i == scan_limit) {
            s32 j = 0;
            do {
                auto other = wrestlers[j];
                if (other.superstar_s() != -1) {
                    s32 his_rec_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    s16 slot = nm::view::WrestlerView(his_rec_2).slot();
                    if (j != slot && (other.control_flags() & 0x10u) != 0) {
                        other.match_flags() = (u16)(other.match_flags() | 0x200u);
                    }
                }
                j += 1;
            } while (j < wrestler_count);
            native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
            native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0xA9);
            return 1;
        }
    }

    // Ringside weapon pull takes priority when available.
    if (native::ringstage_weapon_pull(P<void>((u32)step)) != 0) {
        return 1;
    }

    s32 his_record_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    P<void> target_record(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a));
    u16 area_bits = nm::view::WrestlerView(his_record_3).area_bits();
    u16 target_area_bits = nm::view::WrestlerView(target_record).area_bits();

    s32 wrestler_3 = 0;
    bool have_wrestler_3 = false;
    // Actions on the current target when both men share an area.
    if (((area_bits & target_area_bits) & 0x3C5) != 0) {
        u8 control_flags_2 = nm::view::WrestlerView(his_record_3).control_flags();
        if ((control_flags_2 & 4) != 0) {
            s32 target_flags_8c_bit11 = nm::view::WrestlerView(target_record).flags_8c() & 0x800;
            if (target_flags_8c_bit11 != 0) {
                s32 target_cf_bit4 = nm::view::WrestlerView(target_record).control_flags() & 0x10;
                if (target_cf_bit4 != 0) {
                    if (native::agm_within_reach(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 200.0f, 0, 0) != 0) {
                        P<void> target_record_2(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a));
                        s32 new_match_flags = nm::view::WrestlerView(target_record_2).match_flags() | 0x200;
                        nm::view::WrestlerView(target_record_2).match_flags() = (u16)new_match_flags;
                        native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
                        native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0xA9);
                        return 1;
                    }
                }
            }
            if (native::gwm_try_tag_partner_save((s32)step) != 0) {
                return 1;
            }
        }

        P<void> target_record_3(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a));
        const bool hiac_blocked = native::hiac_is_active() && !native::hiac_same_plane(
            static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(his_record_3).slot())),
            static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(target_record_3).slot())));
        s32 flags_80_masked = nm::view::WrestlerView(target_record_3).flags_80_word() & 0x90000;
        if (!hiac_blocked && flags_80_masked == 0x80000) {
            if (native::agm_within_reach(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 100.0f, 0, 0) != 0) {
                native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
                native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x36, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x37);
                return 1;
            }
        }

        P<void> target_record_4(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a));
        s32 target_state = nm::view::WrestlerView(target_record_4).state();
        if (!hiac_blocked && target_state == 0x32) {
            wrestler_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            have_wrestler_3 = true;
            if ((f64)nm::view::WrestlerView(wrestler_3).target_distance() < nm::f64_85_2()) {
                native::cfg_release_held_object(wrestler_3, 0);
                native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x97, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x98);
                return 1;
            }
        }
    }

    if (!have_wrestler_3) {
        wrestler_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    }
    P<void> target_record_5(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a));
    u16 area_bits_2 = nm::view::WrestlerView(wrestler_3).area_bits();
    u16 target_area_bits_2 = nm::view::WrestlerView(target_record_5).area_bits();
    if (((area_bits_2 & target_area_bits_2) & 1) != 0) {
        u8 target_posture = nm::view::WrestlerView(target_record_5).posture();
        s32 target_posture_bit0 = target_posture & 1;
        s32 target_posture_bit1 = target_posture & 2;
        if (target_posture_bit0 != 0 && target_posture_bit1 == 0 &&
            (f64)nm::view::WrestlerView(wrestler_3).target_distance() < nm::f64_120_12()) {
            native::cfg_release_held_object(wrestler_3, 0);
            native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x3C, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x3D);
            return 1;
        }
    }

    s32 his_record_4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if ((nm::view::WrestlerView(his_record_4).control_flags() & 4) == 0) {
        return 0;
    }

    P<void> target_record_6(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a));
    s32 target_slot = nm::view::WrestlerView(target_record_6).target_slot();
    u16 target_flags_8c_2 = nm::view::WrestlerView(target_record_6).flags_8c();
    auto target_partner = nm::view::WrestlerView(nm::addr::wrestler_records)[target_slot];
    u16 wrestler_flags_8c = target_partner.flags_8c();
    // Fouls flagged on either man: go to state 0xA9 with the warning sound.
    if (((target_flags_8c_2 | wrestler_flags_8c) & 0x3000) != 0) {
        s32 target_flags_8c_bit12 = target_flags_8c_2 & 0x1000;
        bool write_partner_record;
        if ((target_flags_8c_2 & 0x3000) != 0) {
            write_partner_record = (target_flags_8c_bit12 == 0);
        } else {
            write_partner_record = ((wrestler_flags_8c & 0x1000) != 0);
        }
        if (write_partner_record) {
            target_partner.match_flags() = (u16)(target_partner.match_flags() | 0x400u);
        } else {
            s32 updated_flags = nm::view::WrestlerView(target_record_6).match_flags() | 0x400;
            nm::view::WrestlerView(target_record_6).match_flags() = (u16)updated_flags;
        }
        native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0xA9);
        native::aud_play_menu_sound(1);
        return 1;
    }

    u16 controls_pressed = nm::view::StepContextView(step).controls_pressed();
    s32 controls_pressed_bit1 = controls_pressed & 2;
    bool can_a8 = false;
    if (controls_pressed_bit1 != 0) {
        u32 match_scene_bits = nm::match_scene_bits();
        s32 msb_bit0 = (s32)(match_scene_bits & 1u);
        if (msb_bit0 != 0) {
            u32 his_area = nm::view::WrestlerView(his_record_4).area_bits();
            s32 his_area_bit0 = (s32)(his_area & 1u);
            if (his_area_bit0 != 0) {
                u32 tgt_area = nm::view::WrestlerView(target_record_6).area_bits();
                s32 tgt_area_masked = (s32)(tgt_area & 0x3C4u);
                if (tgt_area_masked != 0) {
                    u32 tgt_cf = nm::view::WrestlerView(target_record_6).control_flags();
                    s32 tgt_cf_bit4 = (s32)(tgt_cf & 0x10u);
                    if (tgt_cf_bit4 != 0) {
                        can_a8 = true;
                    }
                }
            }
        }
    }
    // Remaining fallbacks: states 0xA8 and 0x1B.
    if (can_a8) {
        native::cfg_release_held_object(his_record_4, 0);
        native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0xA8);
        return 1;
    }

    s32 his_record_5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if (((s32)nm::view::WrestlerView(his_record_5).state_byte_f5() & 1) == 0 &&
        (nm::view::WrestlerView(his_record_5).area_bits() & 0x3C5) != 0) {
        native::cfg_release_held_object(his_record_5, 0);
        native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x1B);
        s32 his_record_6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(his_record_6).state_byte_f5() = 1;
        return 1;
    }
    return 0;
}

// func_80109244 (ai_plan_96_99_ground_move)
// Computer-player plans 96-99 (ground attack variants on a downed man): presses the button for
// the chosen variant, checks at each step that the expected situation followed, lines up by
// angle to the target, and ends or abandons the plan accordingly.
void gce_ai_plan_96_99_ground_move(void) {
    s32 ai_record_3 = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_record_3).plan_step());
    s32 step_times_4 = (s32)(plan_step * 4u);
    if (plan_step >= 8u) {
        return;
    }

    auto advance_plan_step = [&](s32 rec, u32 cur_step) {
        s32 next_step = (s32)(cur_step + 1u);
        nm::view::AiRecordView(rec).plan_step() = next_step;
    };

    switch (plan_step) {
    // Step 0: target must be down; press the input for this plan's variant.
    case 0: {
        s32 ai_record = nm::ref<s32>(nm::addr::ai_record_now);
        s32 target_situation = nm::view::AiRecordView(ai_record).target_situation();
        nm::view::AiRecordView(ai_record).step_counter() = 0;
        nm::view::AiRecordView(ai_record).follow_up_plan() = 0;
        if (target_situation != 0xF) {
            native::ai_set_plan(0);
            break;
        }
        s32 plan = nm::view::AiRecordView(ai_record).plan();
        bool press_button_2 = false;
        if (plan == 0x60 || plan == 0x62) {
            s32 wrestler_7 = nm::ref<s32>(nm::addr::ai_target_now);
            press_button_2 = ((nm::view::WrestlerView(wrestler_7).flags_8a() & 1) != 0);
        } else if (plan == 0x61 || plan == 0x63) {
            s32 wrestler_6 = nm::ref<s32>(nm::addr::ai_target_now);
            s32 flags_8a_bit0 = nm::view::WrestlerView(wrestler_6).flags_8a() & 1;
            press_button_2 = (flags_8a_bit0 == 0);
        }
        if (press_button_2) {
            s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
            u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_record_11).plan_step());
            nm::view::AiRecordView(ai_record_11).buttons_held() = 2;
            nm::view::AiRecordView(ai_record_11).plan_step() = (s32)(cur_step + 1u);
        } else {
            s32 ai_record_8 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ai_record_8).plan_step() = 3;
        }
        break;
    }
    case 1: {
        s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation = nm::view::AiRecordView(ai_record_10).own_situation();
        if (own_situation != 0x35) {
            native::ai_set_plan(0);
        } else {
            advance_plan_step(ai_record_10, static_cast<u32>(nm::view::AiRecordView(ai_record_10).plan_step()));
        }
        break;
    }
    // Steps 1-3: confirm the attack started as expected.
    case 2: {
        s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_2 = nm::view::AiRecordView(ai_record_10).own_situation();
        s32 below_48 = (own_situation_2 < 0x30) ? 1 : 0;
        if (own_situation_2 == 0x2F) {
        } else if (below_48 != 0) {
            if (own_situation_2 != 1) {
                native::ai_set_plan(0);
            } else {
                advance_plan_step(ai_record_10, static_cast<u32>(nm::view::AiRecordView(ai_record_10).plan_step()));
            }
        } else {
            if (own_situation_2 != 0x35) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    case 3: {
        s32 wrestler = nm::ref<s32>(nm::addr::ai_target_now);
        u16 flags_80 = nm::view::WrestlerView(wrestler).flags_80();
        s32 flags_80_bit3 = flags_80 & 8;
        s32 flags_80_bit4 = flags_80 & 0x10;
        if (flags_80_bit3 != 0) {
            if (flags_80_bit4 != 0) {
                s32 ai_record_9 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 next_step = (s32)(static_cast<u32>(nm::view::AiRecordView(ai_record_9).plan_step()) + 1u);
                nm::view::AiRecordView(ai_record_9).plan_step() = (u32)next_step;
            } else {
                s32 ai_record_4 = nm::ref<s32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ai_record_4).follow_up_plan() = (s16)nm::view::AiRecordView(ai_record_4).plan();
                native::ai_set_plan(0x14);
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Step 4: check alignment with the target and choose the finishing input.
    case 4: {
        s32 wrestler_2 = nm::ref<s32>(nm::addr::ai_target_now);
        s32 flags_masked = nm::view::WrestlerView(wrestler_2).flags_80_word() & 0x180000;
        if (flags_masked != 0x180000) {
            native::ai_set_plan(0);
            break;
        }
        s32 wrestler_3 = nm::ref<s32>(nm::addr::ai_wrestler_now);
        if (nm::view::WrestlerView(wrestler_3).apron_stick_bits() != 0) {
            s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 next_counter = nm::view::AiRecordView(ai_record_10).step_counter() + 1;
            nm::view::AiRecordView(ai_record_10).step_counter() = next_counter;
            if (next_counter >= 0x10) {
                u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_record_10).plan_step());
                nm::view::AiRecordView(ai_record_10).buttons_held() = (s16)0x8000;
                advance_plan_step(ai_record_10, cur_step);
                break;
            }
        }
        s32 ai_record_5 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 ang_diff = native::math_angle_difference(nm::view::AiRecordView(ai_record_5).heading(), nm::view::WrestlerView(nm::ai_target_now()).facing());
        s32 magnitude = native::math_iabs(ang_diff);
        s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 plan_2 = nm::view::AiRecordView(ai_record_10).plan();
        if (plan_2 == 0x60 || plan_2 == 0x63) {
            s32 below_739 = (magnitude < 0x2E3) ? 1 : 0;
            if (plan_2 == 0x60) {
            }
            if (below_739 != 0) {
                s32 ai_record_11 = nm::ref<s32>(nm::addr::ai_record_now);
                u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_record_11).plan_step());
                nm::view::AiRecordView(ai_record_11).buttons_held() = (s16)0x8000;
                nm::view::AiRecordView(ai_record_11).plan_step() = (s32)(cur_step + 1u);
            } else if (magnitude >= 0x6E4) {
                s32 ai_record_6 = nm::ref<s32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ai_record_6).buttons_held() = 4;
                nm::view::AiRecordView(ai_record_6).plan_step() = 6u;
            } else {
                s32 wrestler_5 = nm::ref<s32>(nm::addr::ai_target_now);
                s32 octant = native::math_angle_octant(nm::view::WrestlerView(wrestler_5).facing());
                s32 ai_record_12 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 opp_octant = octant ^ 4;
                u16 stick_bits = *P<u16>(nm::addr::direction_stick_bits + (u32)((opp_octant & 0xFFFF) * 2));
                nm::view::AiRecordView(ai_record_12).buttons_held() = stick_bits;
            }
        } else if (plan_2 >= 0x61 && plan_2 < 0x63) {
            if (magnitude >= 0x51D) {
                u32 cur_step = static_cast<u32>(nm::view::AiRecordView(ai_record_10).plan_step());
                nm::view::AiRecordView(ai_record_10).buttons_held() = (s16)0x8000;
                advance_plan_step(ai_record_10, cur_step);
            } else if (magnitude < 0x11C) {
                nm::view::AiRecordView(ai_record_10).buttons_held() = 4;
                nm::view::AiRecordView(ai_record_10).plan_step() = 6u;
            } else {
                s32 wrestler_4 = nm::ref<s32>(nm::addr::ai_target_now);
                s32 octant = native::math_angle_octant(nm::view::WrestlerView(wrestler_4).facing());
                s32 ai_record_12 = nm::ref<s32>(nm::addr::ai_record_now);
                u16 stick_bits = *P<u16>(nm::addr::direction_stick_bits + (u32)((octant & 0xFFFF) * 2));
                nm::view::AiRecordView(ai_record_12).buttons_held() = stick_bits;
            }
        } else {
        }
        break;
    }
    // Steps 5-7: wait for the move to finish, then release the plan.
    case 5: {
        s32 ai_record_7 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_3 = nm::view::AiRecordView(ai_record_7).own_situation();
        if (own_situation_3 != 0x39) {
            native::ai_set_plan(0);
        }
        break;
    }
    case 6: {
        s32 ai_record_10 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_4 = nm::view::AiRecordView(ai_record_10).own_situation();
        s32 below_3 = (own_situation_4 < 3) ? 1 : 0;
        if (own_situation_4 > 0) {
            if (below_3 == 0) {
                if (own_situation_4 != 0x2A) {
                    native::ai_set_plan(0);
                } else {
                    advance_plan_step(ai_record_10, static_cast<u32>(nm::view::AiRecordView(ai_record_10).plan_step()));
                }
            } else {
                nm::view::AiRecordView(ai_record_10).buttons_held() = 4;
            }
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    case 7: {
        s32 ai_record_2 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_situation_5 = nm::view::AiRecordView(ai_record_2).own_situation();
        s32 below_3 = (own_situation_5 < 3) ? 1 : 0;
        if (own_situation_5 == 2) {
        } else if (below_3 != 0) {
            if (own_situation_5 != 1) {
                native::ai_set_plan(0);
            } else {
                nm::view::AiRecordView(ai_record_2).plan_step() = 4;
            }
        } else {
            if (own_situation_5 != 0x2A) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    }
}

// func_800282C0 (run_channel_script)
// Advances one sound channel's music script to its next note: executes script commands until a
// note is reached, reads the note's velocity and length, looks up its instrument or drum sound,
// restarts the envelope and auto-pan, starts or ties the voice, and updates the reverb send.
void gce_run_channel_script(P<void> channel, s32 voice) {
    s32 script = nm::view::SoundChannelView(channel).script();
    // Run script commands until one yields a note (or the script ends).
    if (script != 0) {
        for (;;) {
            u8 script_byte_0 = *P<u8>(P<void>(script));
            if ((u32)script_byte_0 >= 0x80u) {
                s32 handler_off = ((s32)script_byte_0 & 0x7F) * 4;
                u32 handler_addr = *P<u32>(nm::addr::sound_script_command_handlers + (u32)handler_off);
                script = native::dispatch_sound_script_cmd(handler_addr, channel, P<void>(script + 1));
                if (script != 0) {
                    continue;
                }
            }
            break;
        }
    }
    nm::view::SoundChannelView(channel).script() = script;

    // Script ended: stop the voice.
    if (script == 0) {
        u8 voice_playing_2 = nm::view::SoundChannelView(channel).voice_playing();
        if (voice_playing_2 != 0) {
            nm::view::SoundChannelView(channel).voice_playing() = 0u;
            s32 duration_2 = nm::sound_frame_microseconds();
            s32 voice_offset = voice * 0x1C;
            s32 voice_4 = nm::sound_voices() + voice_offset;
            native::qcs_n_al_syn_set_vol(voice_4, 0, duration_2);
            s32 voice_5 = nm::sound_voices() + voice_offset;
            native::gta_n_al_syn_stop_voice(voice_5);
        }
        return;
    }

    f32 glide_pitch = nm::view::SoundChannelView(channel).glide_pitch();
    s32 cur_script = nm::view::SoundChannelView(channel).script();
    u8 velocity_per_note = static_cast<u8>(nm::view::SoundChannelView(channel).velocity_per_note());
    nm::view::SoundChannelView(channel).glide_from() = glide_pitch;
    nm::view::SoundChannelView(channel).script() = cur_script + 1;
    u32 note = *P<u8>(P<void>(cur_script));
    // Per-note velocity and note length.
    if (velocity_per_note != 0) {
        nm::view::SoundChannelView(channel).script() = cur_script + 2;
        u32 vel = nm::view::AudioScriptByteView(cur_script).arg1();
        if (vel >= 0x80u) {
            vel &= 0x7Fu;
            nm::view::SoundChannelView(channel).velocity_per_note() = 0u;
            nm::view::SoundChannelView(channel).fixed_velocity() = (u8)vel;
        }
        if (note != 0x60u) {
            nm::view::SoundChannelView(channel).velocity() = (u8)vel;
        }
    } else {
        nm::view::SoundChannelView(channel).velocity() = nm::view::SoundChannelView(channel).fixed_velocity();
    }

    u32 fixed_len = static_cast<u16>(nm::view::SoundChannelView(channel).fixed_note_length());
    if (fixed_len != 0) {
        if (nm::view::SoundChannelView(channel).next_note_has_length() != 0) {
            s32 script_2 = nm::view::SoundChannelView(channel).script();
            nm::view::SoundChannelView(channel).next_note_has_length() = 0u;
            nm::view::SoundChannelView(channel).script() = script_2 + 1;
            u32 len_byte = *P<u8>(P<void>(script_2));
            if (len_byte < 0x80u) {
                nm::view::SoundChannelView(channel).note_length() = (u16)len_byte;
            } else {
                nm::view::SoundChannelView(channel).script() = script_2 + 2;
                u32 full_len = (u32)nm::view::AudioScriptByteView(script_2).arg1() + ((len_byte & 0x7Fu) << 8);
                nm::view::SoundChannelView(channel).note_length() = (u16)full_len;
            }
        } else {
            nm::view::SoundChannelView(channel).note_length() = (u16)fixed_len;
        }
    } else {
        s32 script_2 = nm::view::SoundChannelView(channel).script();
        nm::view::SoundChannelView(channel).script() = script_2 + 1;
        u32 len_byte = *P<u8>(P<void>(script_2));
        if (len_byte < 0x80u) {
            nm::view::SoundChannelView(channel).note_length() = (u16)len_byte;
        } else {
            nm::view::SoundChannelView(channel).script() = script_2 + 2;
            u32 full_len = (u32)nm::view::AudioScriptByteView(script_2).arg1() + ((len_byte & 0x7Fu) << 8);
            nm::view::SoundChannelView(channel).note_length() = (u16)full_len;
        }
    }

    s32 note_end = nm::view::SoundChannelView(channel).note_end();
    s32 note_end_2 = nm::view::SoundChannelView(channel).note_end();
    u8 gate_off = nm::view::SoundChannelView(channel).gate_off_frames();
    s32 song = nm::view::SoundChannelView(channel).song();
    nm::view::SoundChannelView(channel).note_start() = note_end;
    s32 note_length = static_cast<u16>(nm::view::SoundChannelView(channel).note_length());
    nm::view::SoundChannelView(channel).frames_played() = 0;
    nm::view::SoundChannelView(channel).gate_state() = 0;
    nm::view::SoundChannelView(channel).gate_timer() = gate_off;
    nm::view::SoundChannelView(channel).note_end() = note_end_2 + (note_length << 8);

    // Resolve the wave to play from the song's instrument table or the drum map.
    if (song != 0 && nm::view::SoundChannelView(channel).drum_map() == 0) {
        u16 instrument = nm::view::SoundChannelView(channel).instrument();
        s32 entry_addr = ((s32)instrument * 2) + *P<s32>(P<void>(song) + 0x20);
        if (*P<u16>(P<void>(entry_addr)) == 0xFFFFu) {
            note = 0x60u;
        }
    }

    if (note == 0x60u) {
        u8 envelope_stage = nm::view::SoundChannelView(channel).envelope_stage();
        if ((u32)envelope_stage < 4u) {
            s32 new_release_time = nm::view::SoundChannelView(channel).clock();
            u8 envelope_level = nm::view::SoundChannelView(channel).envelope_level();
            nm::view::SoundChannelView(channel).envelope_stage() = 4u;
            nm::view::SoundChannelView(channel).envelope_counter() = 1;
            nm::view::SoundChannelView(channel).release_time() = new_release_time;
            nm::view::SoundChannelView(channel).release_level() = envelope_level;
        } else {
        }
        return;
    }

    s32 drum_map_2 = nm::view::SoundChannelView(channel).drum_map();
    P<void> wave_data(static_cast<u32>(nm::view::SoundChannelView(channel).wave_data()));
    if (drum_map_2 != 0) {
        s32 note_times_6 = (s32)(note * 6u);
        u16 new_instrument = *P<u16>(P<void>(note_times_6 + drum_map_2));
        s32 drum_map_3 = nm::view::SoundChannelView(channel).drum_map();
        nm::view::SoundChannelView(channel).instrument() = new_instrument;
        u8 raw_pan = *P<u8>(P<void>(note_times_6 + drum_map_3) + 4);
        s32 drum_map_4 = nm::view::SoundChannelView(channel).drum_map();
        nm::view::SoundChannelView(channel).pan() = (s8)(raw_pan >> 1);
        s32 song_2 = nm::view::SoundChannelView(channel).song();
        u16 env_idx = *P<u16>(P<void>(note_times_6 + drum_map_4) + 2);
        s32 env_addr = ((s32)env_idx * 7) + *P<s32>(P<void>(song_2) + 0x18);
        u32 env_ts = *P<u8>(P<void>(env_addr));
        if (env_ts == 0u) {
            env_ts = 1u;
        }
        s32 new_time_scale = gce_safe_div(0x400, (s32)env_ts);
        nm::view::SoundChannelView(channel).envelope_time_scale() = (u8)env_ts;
        nm::view::SoundChannelView(channel).time_scale() = new_time_scale;
        nm::view::SoundChannelView(channel).envelope_start() = nm::view::SoundEnvelopeView(env_addr).attack_vol();
        u8 attack_frames = nm::view::SoundEnvelopeView(env_addr).decay_time();
        f64 f64_1_9_val = nm::f64_1_9();
        u8 env_start = nm::view::SoundChannelView(channel).envelope_start();
        nm::view::SoundChannelView(channel).attack_frames() = attack_frames;
        u8 env_peak = nm::view::SoundEnvelopeView(env_addr).decay_vol();
        s32 atk_delta = (s32)env_peak - (s32)env_start;
        nm::view::SoundChannelView(channel).envelope_peak() = env_peak;
        nm::view::SoundChannelView(channel).attack_rate() = (f32)((f64_1_9_val / (f64)(f32)(s32)attack_frames) * (f64)(f32)atk_delta);
        u8 decay_frames = nm::view::SoundEnvelopeView(env_addr).release_time();
        u8 env_peak_2 = nm::view::SoundChannelView(channel).envelope_peak();
        nm::view::SoundChannelView(channel).decay_frames() = decay_frames;
        u8 env_sustain = nm::view::SoundEnvelopeView(env_addr).release_vol();
        s32 dec_delta = (s32)env_sustain - (s32)env_peak_2;
        nm::view::SoundChannelView(channel).envelope_sustain() = env_sustain;
        nm::view::SoundChannelView(channel).decay_rate() = (f32)((f64_1_9_val / (f64)(f32)(s32)decay_frames) * (f64)(f32)dec_delta);
        u8 release_frames = nm::view::SoundEnvelopeView(env_addr).flags();
        s32 drum_map_5 = nm::view::SoundChannelView(channel).drum_map();
        s32 drum_entry = note_times_6 + drum_map_5;
        nm::view::SoundChannelView(channel).release_frames() = release_frames;
        nm::view::SoundChannelView(channel).release_rate() = (f32)(f64_1_9_val / (f64)(f32)(s32)release_frames);
        note = *P<u8>(P<void>(drum_entry) + 5);
    }

    u8 envelope_hold = nm::view::SoundChannelView(channel).envelope_hold();
    // Restart envelope and auto-pan unless held.
    if (envelope_hold == 0) {
        native::sls_start_channel_envelope((s32)channel);
    }

    u8 auto_pan_speed = nm::view::SoundChannelView(channel).auto_pan_speed();
    if (auto_pan_speed != 0) {
        native::misc_reset_channel_auto_pan((s32)channel);
    }

    s32 song_3 = nm::view::SoundChannelView(channel).song();
    u16 instrument_2 = nm::view::SoundChannelView(channel).instrument();
    s32 inst_table;
    if (song_3 != 0) {
        inst_table = *P<s32>(P<void>(song_3) + 0x20);
    } else {
        s32 bank = nm::view::SoundChannelView(channel).bank();
        inst_table = *P<s32>(P<void>(bank) + 0x14);
    }
    s32 wave_idx = *P<u16>(P<void>((s32)instrument_2 * 2 + inst_table));
    // Start the voice unless this note is tied to the previous one.
    if (static_cast<u8>(nm::view::SoundChannelView(channel).tie()) == 0) {
        s32 wt_entry_addr = (wave_idx * 4) + nm::view::WaveDataRecView(wave_data).w2c();
        s32 new_wave_table = *P<s32>(P<void>(wt_entry_addr));
        u8 voice_playing = nm::view::SoundChannelView(channel).voice_playing();
        nm::view::SoundChannelView(channel).wave_table() = new_wave_table;
        bool mute_playing = false;
        if (voice_playing != 0) {
            u32 last_volume = nm::view::SoundChannelView(channel).last_volume();
            mute_playing = (last_volume != 0u);
        }
        if (mute_playing) {
            s32 duration = nm::sound_frame_microseconds();
            s32 sound_voices = nm::sound_voices();
            nm::view::SoundChannelView(channel).last_volume() = 0u;
            s32 voice_2 = sound_voices + (voice * 0x1C);
            native::qcs_n_al_syn_set_vol(voice_2, 0, duration);
        } else {
            native::aud_start_channel_voice((s32)channel, voice);
        }
    }

    s32 wave_data_word_28 = nm::view::WaveDataRecView(wave_data).w28();
    s32 ignore_transpose = nm::view::SoundChannelView(channel).ignore_transpose();
    s32 transpose = static_cast<u8>(nm::view::SoundChannelView(channel).transpose());
    s32 effective_transpose = transpose * (1 - ignore_transpose);
    f32 base_pitch = *P<f32>(P<void>((wave_idx * 4) + wave_data_word_28));
    f32 note_pitch = (f32)(s32)note + base_pitch;
    nm::view::SoundChannelView(channel).note_pitch() = note_pitch;
    s32 signed_transpose = ((effective_transpose & 0x80) != 0) ? ((effective_transpose & 0xFF) - 0x100) : (effective_transpose & 0xFF);
    nm::view::SoundChannelView(channel).note_pitch() = note_pitch + (f32)signed_transpose;

    u8 script_reverb = nm::view::SoundChannelView(channel).script_reverb();
    u8 last_reverb = nm::view::SoundChannelView(channel).last_reverb();
    s32 script_reverb_low = (s32)script_reverb & 0xFF;
    // Update the voice's effect mix when the script's reverb amount changed.
    if (script_reverb_low != (s32)last_reverb) {
        s32 reverb_send = nm::view::SoundChannelView(channel).reverb_send();
        nm::view::SoundChannelView(channel).last_reverb() = script_reverb;
        s32 voice_3 = nm::sound_voices() + (voice * 0x1C);
        s32 scaled = ((0x80 - reverb_send) * script_reverb_low) >> 7;
        s32 amount = (reverb_send + scaled) & 0xFF;
        native::qcs_n_al_syn_set_fx_mix(voice_3, amount);
    } else {
    }
}

// func_80138F54 (start_dive_flight)
// Starts the flight of a dive toward a man: picks the body point to aim at from the diver's
// state, measures the distance and angle, applies the move's rules for acceptable angles and
// facing, clamps the distance to the move's range and stores the landing point. Special dives
// (flag 0x80) get extra handling such as landing on a table.
void gce_start_dive_flight(P<void> diver, s32 man) {
    f32 out[9]{};
    f32& dive_dist = out[4];
    f32& dive_angle = out[7];

    s32 landing_frames = nm::view::WrestlerView(diver).landing_frames();
    s32 takeoff_frames = nm::view::WrestlerView(diver).takeoff_frames();
    s32 flight = (landing_frames - takeoff_frames) + 1;
    nm::view::WrestlerView(diver).flight_frames() = (s16)flight;
    if (flight <= 0) {
        nm::view::WrestlerView(diver).flight_frames() = 1;
    }

    u8 dive_flags = nm::view::WrestlerView(diver).dive_flags();
    u16 area_bits = nm::view::WrestlerView(diver).area_bits();
    nm::view::WrestlerView(diver).turn_steps() = 6;
    u32 dive_flags_bit3 = (u32)(dive_flags & 8u);
    nm::view::WrestlerView(diver).dive_flags() = (u8)dive_flags_bit3;
    nm::view::WrestlerView(diver).dive_flags() = (u8)((area_bits & 8u) ? (dive_flags_bit3 | 0xC0u) : (dive_flags_bit3 | 0x40u));

    s32 state = nm::view::WrestlerView(diver).state();
    f32 min_dist = 0.0f;
    // Aim point and flight time by dive state.
    switch (state) {
    case 0x79:
    case 0x7B:
    case 0x7C: {
        u8 df = nm::view::WrestlerView(diver).dive_flags();
        nm::view::WrestlerView(diver).area_bits() = (u16)((nm::view::WrestlerView(diver).area_bits() & 0xFFFB) | 3);
        if ((df & 0x80) != 0) {
            min_dist = 120.0f;
            f64 step_h = (nm::f64_90_8() - ((f64)nm::view::WrestlerView(diver).y() - nm::f64_23p7())) /
                         (f64)(f32)nm::view::WrestlerView(diver).flight_frames();
            nm::view::WrestlerView(diver).dive_height_step() = (f32)step_h;
        } else {
            min_dist = 60.0f;
            nm::view::WrestlerView(diver).dive_height_step() = 0.0f;        }
        break;
    }
    case 0x7A:
    case 0x7D: {
        u8 df = nm::view::WrestlerView(diver).dive_flags();
        nm::view::WrestlerView(diver).area_bits() = (u16)((nm::view::WrestlerView(diver).area_bits() & 0xFFFE) | 6);
        f64 step_h;
        if ((df & 0x80) != 0) {
            min_dist = 120.0f;
            step_h = (nm::f64_23p7_2() - (f64)nm::view::WrestlerView(diver).y()) / (f64)(f32)nm::view::WrestlerView(diver).flight_frames();
        } else {
            step_h = nm::f64_minus_90() / (f64)(f32)nm::view::WrestlerView(diver).flight_frames();
            min_dist = 60.0f;
        }
        nm::view::WrestlerView(diver).dive_height_step() = (f32)step_h;
        break;
    }
    case 0x72:
    case 0x75: {
        u8 df = nm::view::WrestlerView(diver).dive_flags();
        nm::view::WrestlerView(diver).area_bits() = (u16)((nm::view::WrestlerView(diver).area_bits() & 0xF800) | 4);
        nm::view::WrestlerView(diver).dive_flags() = (u8)(df & 0xBF);
        break;
    }
    case 0x76:
        min_dist = 100.0f;
        nm::view::WrestlerView(diver).area_bits() = (u16)((nm::view::WrestlerView(diver).area_bits() & 0xFFFD) | 4);
        break;
    case 0x73:
    case 0x78:
        min_dist = 100.0f;
        break;
    case 0x74:
        min_dist = 60.0f;
        break;
    case 0x77:
        min_dist = 100.0f;
        nm::view::WrestlerView(diver).area_bits() = (u16)((nm::view::WrestlerView(diver).area_bits() & 0xF800) | 1);
        break;
    case 0xC0:
        min_dist = 60.0f;
        nm::view::WrestlerView(diver).area_bits() = 4u;
        break;
    }

    s32 body_point = static_cast<s8>(nm::view::MoveRecordView(nm::view::WrestlerView(diver).move_record()).body_point_10());
    // Measure distance and direction to the aim point.
    native::math_measure_between_points_native(
        native::math_read_vec3(diver.a + 0x120u),
        native::math_read_vec3(static_cast<u32>(man + ((body_point * 0xC) + 0x114))),
        out);

    auto apply_corner_dive_facing = [&]() {
        P<void> move_rec(static_cast<u32>(P<void>(nm::view::WrestlerView(diver).move_record()).a));
        s32 wf = LIFT_TRUNC_W_S((f32)dive_angle);
        nm::view::WrestlerView(diver).wanted_facing() = wf;
        if ((nm::view::MoveRecordView(move_rec).flags() & 8) != 0) {
            nm::view::WrestlerView(diver).wanted_facing() = native::math_add_angles(wf, 0x800);
        }
    };

    s16 move_index = nm::view::WrestlerView(diver).move_index();
    // Per-move limits on dive angle and the facing to take.
    switch (move_index) {
    case 0x4B:
        nm::view::WrestlerView(diver).wanted_facing() = LIFT_TRUNC_W_S((f32)dive_angle);
        break;
    case 0x105:
    case 0x106:
        nm::view::WrestlerView(diver).dive_flags() = (u8)(nm::view::WrestlerView(diver).dive_flags() | 2);
        [[fallthrough]];
    case 0x100:
    case 0x101:
    case 0x117:
        if ((nm::view::WrestlerView(diver).dive_flags() & 0x80) == 0) {
            s32 base_ang = *P<s32>(nm::addr::corner_angles_2 + (u32)(nm::view::WrestlerView(diver).corner() * 4));
            s32 diff = native::math_angle_difference(base_ang, LIFT_TRUNC_W_S((f32)dive_angle));
            if (native::math_iabs(diff) >= 0x1C8) {
                s32 delta = (diff < 0) ? 0x1C7 : -0x1C7;
                dive_angle = (f32)native::math_add_angles(base_ang, delta);
            }
        }
        apply_corner_dive_facing();
        break;
    case 0x108:
        nm::view::WrestlerView(diver).dive_flags() = (u8)(nm::view::WrestlerView(diver).dive_flags() | 2);
        [[fallthrough]];
    case 0x107:
    case 0x118:
        if ((nm::view::WrestlerView(diver).dive_flags() & 0x80) == 0) {
            s32 base_ang = *P<s32>(nm::addr::corner_angles + (u32)(nm::view::WrestlerView(diver).corner() * 4));
            s32 diff = native::math_angle_difference(base_ang, LIFT_TRUNC_W_S((f32)dive_angle));
            if (native::math_iabs(diff) >= 0x4E4) {
                s32 delta = (diff < 0) ? 0x4E3 : -0x4E3;
                dive_angle = (f32)native::math_add_angles(base_ang, delta);
            }
        }
        apply_corner_dive_facing();
        break;
    case 0x10D:
    case 0x116: {
        s32 side_ang = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(diver).corner() * 4));
        s32 diff = native::math_angle_difference(side_ang, LIFT_TRUNC_W_S((f32)dive_angle));
        if (native::math_iabs(diff) >= 0xE4) {
            s32 delta = (diff < 0) ? 0xE3 : -0xE3;
            dive_angle = (f32)native::math_add_angles(side_ang, delta);
        }
        nm::view::WrestlerView(diver).wanted_facing() = native::math_add_angles(LIFT_TRUNC_W_S((f32)dive_angle), 0x800);
        break;
    }
    case 0x10E: {
        s32 corner_ang = *P<s32>(nm::addr::corner_angles_2 + (u32)(nm::view::WrestlerView(diver).corner() * 4));
        s32 diff = native::math_angle_difference(corner_ang, LIFT_TRUNC_W_S((f32)dive_angle));
        if (native::math_iabs(diff) >= 0xE4) {
            s32 delta = (diff < 0) ? 0xE3 : -0xE3;
            dive_angle = (f32)native::math_add_angles(corner_ang, delta);
        }
        nm::view::WrestlerView(diver).wanted_facing() = native::math_add_angles(LIFT_TRUNC_W_S((f32)dive_angle), 0x800);
        break;
    }
    case 0x110: {
        s32 zone_idx = ((nm::view::WrestlerView(diver).flags_8a() & 4) != 0)
                           ? ((nm::view::WrestlerView(diver).zone_index() - 1) & 3)
                           : nm::view::WrestlerView(diver).zone_index();
        const nm::Vec3f corner_target_pos = native::math_vector_from_angle_native(*P<s32>(nm::addr::corner_angles + (u32)(zone_idx * 4)), 480.8326f);
        s32 ang_to = native::math_angle_to_native(native::math_read_vec3(diver.a + 0x120u), corner_target_pos);
        s32 diff = native::math_angle_difference(ang_to, LIFT_TRUNC_W_S((f32)dive_angle));
        if ((nm::view::WrestlerView(diver).flags_8a() & 4) != 0) {
            if (diff > 0) {
                dive_angle = (f32)ang_to;
            } else if (diff < -0x200) {
                dive_angle = (f32)native::math_add_angles(ang_to, 0x200);
            }
        } else if (diff < 0) {
            dive_angle = (f32)ang_to;
        } else if (diff >= 0x201) {
            dive_angle = (f32)native::math_add_angles(ang_to, -0x200);
        }
        nm::view::WrestlerView(diver).wanted_facing() = LIFT_TRUNC_W_S((f32)dive_angle);
        break;
    }
    case 0x111:
    case 0x112:
    case 0x113:
    case 0x119: {
        s32 facing = nm::view::WrestlerView(diver).facing();
        s32 diff = native::math_angle_difference(facing, LIFT_TRUNC_W_S((f32)dive_angle));
        if (native::math_iabs(diff) >= 0x156) {
            s32 delta = (diff < 0) ? 0x155 : -0x155;
            dive_angle = (f32)native::math_add_angles(facing, delta);
        }
        nm::view::WrestlerView(diver).wanted_facing() = LIFT_TRUNC_W_S((f32)dive_angle);
        break;
    }
    default:
        break;
    }

    f32 cur_dist = dive_dist;
    s16 move_reach = *P<s16>(P<void>(static_cast<u32>(P<void>(nm::view::WrestlerView(diver).move_record()).a)) + 2);
    s32 weight_class = static_cast<s8>(static_cast<u8>(nm::view::AbilityProfileView(nm::view::WrestlerView(diver).match_info()).stat_12()));
    f32 max_dist = (f32)(2.0 * (f64)move_reach * (f64)*P<f32>(nm::addr::dive_reach_weight_factors + (u32)(weight_class * 4)));
    // Clamp to the move's reach and compute the landing position.
    if (max_dist <= cur_dist) {
        dive_dist = max_dist;
        nm::view::WrestlerView(diver).dive_flags() = (u8)(nm::view::WrestlerView(diver).dive_flags() | 1);
        cur_dist = dive_dist;
    }
    if (cur_dist <= min_dist) {
        dive_dist = min_dist;
    }

    const nm::Vec3f dive_dir_vec = native::math_vector_from_angle_native(LIFT_TRUNC_W_S(dive_angle), 1.0f);
    nm::Vec3f dive_step_vec = native::math_vec3_scale_native(dive_dir_vec, dive_dist);
    native::math_write_vec3(diver.a + 0x2A0u, native::math_vec3_add_native(native::math_read_vec3(diver.a + 0x120u), dive_step_vec));

    // Table-to-table A-dive (state 0xC0): if diving from one announce table onto an opponent on the other table,
    // keep area_bits = 0x40 when the landing spot hits an intact table top so the dive lands on and breaks it.
    if (nm::view::WrestlerView(diver).state() == 0xC0 && (nm::view::WrestlerView(man).area_bits() & 0x40u) != 0u) {
        native::otf_dive_lands_on_table_top((s32)diver, man);
    }

    // Special dives: extra checks per state.
    if ((nm::view::WrestlerView(diver).dive_flags() & 0x80) != 0) {
        s32 state_2 = nm::view::WrestlerView(diver).state();
        switch (state_2) {
        case 0x79:
        case 0x7B:
        case 0x7C:
            if (native::otf_dive_lands_on_table_top((s32)diver, man) == 0) {
                f64 lim_280 = nm::f64_280_11();
                if (lim_280 < (f64)native::misc_abs_float(nm::view::WrestlerView(diver).landing_x()) ||
                    lim_280 < (f64)native::misc_abs_float(nm::view::WrestlerView(diver).landing_z())) {
                    f64 step_h = (nm::f64_23p7_3() - (f64)nm::view::WrestlerView(diver).y()) / (f64)(f32)nm::view::WrestlerView(diver).flight_frames();
                    nm::view::WrestlerView(diver).area_bits() = 6u;
                    nm::view::WrestlerView(diver).dive_height_step() = (f32)step_h;
                    break;
                }
                f64 lim_230 = nm::f64_230_9();
                if (lim_230 < (f64)native::misc_abs_float(nm::view::WrestlerView(diver).landing_x()) ||
                    lim_230 < (f64)native::misc_abs_float(nm::view::WrestlerView(diver).landing_z())) {
                    dive_step_vec = native::math_vec3_scale_native(dive_dir_vec, -50.0f);
                    const u32 landing_pos = diver.a + 0x2A0u;
                    native::math_write_vec3(landing_pos, native::math_vec3_add_native(native::math_read_vec3(landing_pos), dive_step_vec));
                    if (lim_280 < (f64)native::misc_abs_float(nm::view::WrestlerView(diver).x()) ||
                        lim_280 < (f64)native::misc_abs_float(nm::view::WrestlerView(diver).z())) {
                        f64 step_h = (nm::f64_23p7_4() - (f64)nm::view::WrestlerView(diver).y()) / (f64)(f32)nm::view::WrestlerView(diver).flight_frames();
                        nm::view::WrestlerView(diver).area_bits() = 6u;
                        nm::view::WrestlerView(diver).dive_height_step() = (f32)step_h;
                    }
                }
            }
            break;
        case 0x7A:
        case 0x7D:
            if (native::otf_dive_lands_on_table_top((s32)diver, man) == 0) {
                bool lands_in_ring = false;
                f64 lim_230 = nm::f64_230_10();
                if ((f64)native::misc_abs_float(nm::view::WrestlerView(diver).landing_x()) < lim_230 &&
                    (f64)native::misc_abs_float(nm::view::WrestlerView(diver).landing_z()) < lim_230) {
                    lands_in_ring = true;
                } else {
                    f64 lim_280 = nm::f64_280_12();
                    if ((f64)native::misc_abs_float(nm::view::WrestlerView(diver).landing_x()) < lim_280 &&
                        (f64)native::misc_abs_float(nm::view::WrestlerView(diver).landing_z()) < lim_280) {
                        dive_step_vec = native::math_vec3_scale_native(dive_dir_vec, -50.0f);
                        const u32 landing_pos = diver.a + 0x2A0u;
                        native::math_write_vec3(landing_pos, native::math_vec3_add_native(native::math_read_vec3(landing_pos), dive_step_vec));
                        if ((f64)native::misc_abs_float(nm::view::WrestlerView(diver).x()) < lim_280 &&
                            (f64)native::misc_abs_float(nm::view::WrestlerView(diver).z()) < lim_280) {
                            lands_in_ring = true;
                        }
                    }
                }
                if (lands_in_ring) {
                    f64 step_h = (nm::f64_90_9() - ((f64)nm::view::WrestlerView(diver).y() - nm::f64_23p7_5())) /
                                 (f64)(f32)nm::view::WrestlerView(diver).flight_frames();
                    nm::view::WrestlerView(diver).area_bits() = 1u;
                    nm::view::WrestlerView(diver).dive_height_step() = (f32)step_h;
                }
            }
            break;
        }
    }
}

// func_80140A84 (move_match_objects)
// Per-frame physics for loose match objects: collides each active object with the walls, moves
// the ladder, applies thrown-object hits, integrates position and spin, lets a falling ladder
// fold its legs, and resets objects that have come to rest or left play.
// Host-vector mirror of otf_collide_object_with_walls using floor_zone_at_vec.
static void gce_collide_object_with_walls_vec(s32 obj_index, nm::Vec3f& out_delta) {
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

    s32 zone_list_raw = 0;
    native::floor_zone_at_vec(origin.x, origin.z, &zone_list_raw);
    P<s32> zone_list(static_cast<u32>(zone_list_raw));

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
    out_delta = native::math_vec3_sub_native(obj_pos_vec, world_pts[shape_pt_count]);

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

void gce_move_match_objects(void) {
    nm::Vec3f move_delta{};

    f64 f64_1_35_val = nm::f64_1_35();

    s32 i = 0;
    s32 offset = 0;
    s32 loop_again;
    do {
        P<void> match_object(nm::addr::match_objects + (u32)offset);
        u16 flags = nm::view::MatchObjectView(match_object).flags();
        // Only objects flagged as active are simulated.
        if ((flags & 4) != 0) {
            s32 kind = nm::view::MatchObjectView(match_object).kind();
            nm::view::MatchObjectView(match_object).velocity_x() = 0.0f;            nm::view::MatchObjectView(match_object).velocity_z() = 0.0f;            nm::view::MatchObjectView(match_object).gravity() = 0.0f;            nm::view::MatchObjectView(match_object).unknown_84() = 0.0f;            if (kind != 0x19) {
                gce_collide_object_with_walls_vec(i, move_delta);
            }
            native::htm_move_ladder(i);
        } else {
            bool run_post = true;
            if ((flags & 8) != 0) {
                s32 flags_bit7 = flags & 0x80;
                s32 flags_bit10 = flags & 0x400;
                if (flags_bit7 != 0 && flags_bit10 == 0 &&
                    native::ringstage_thrown_object_hits(i) != 0) {
                    run_post = false;
                }
                if (run_post) {
                    gce_collide_object_with_walls_vec(i, move_delta);
                    P<void> pos = match_object + 0x44;
                    native::math_write_vec3(pos.a, native::math_vec3_add_native(native::math_read_vec3(pos.a), move_delta));
                    P<void> vel = match_object + 0x60;
                    native::math_vec3_add((s32)vel, (s32)(match_object + 0x7C), (s32)vel);
                    s32 new_angle_5c = native::math_add_angles(nm::view::MatchObjectView(match_object).angle_5c(), nm::view::MatchObjectView(match_object).spin_i());
                    f32 vel_x = nm::view::MatchObjectView(match_object).velocity_x();
                    f32 vel_z = nm::view::MatchObjectView(match_object).velocity_z();
                    s32 spin_word = nm::view::MatchObjectView(match_object).spin_i();
                    s32 spin_step = nm::view::MatchObjectView(match_object).spin_94();
                    nm::view::MatchObjectView(match_object).angle_5c() = new_angle_5c;
                    nm::view::MatchObjectView(match_object).spin_i() = spin_word + spin_step;
                    f32 speed_xz = native::math_length_xz(vel_x, vel_z);
                    f32 grav_x = nm::view::MatchObjectView(match_object).gravity();
                    f32 grav_z = nm::view::MatchObjectView(match_object).unknown_84();
                    f32 accel_xz = native::math_length_xz(grav_x, grav_z);
                    if (speed_xz <= accel_xz || (f64)speed_xz < nm::f64_1p5_10()) {
                        nm::view::MatchObjectView(match_object).velocity_x() = 0.0f;                        nm::view::MatchObjectView(match_object).velocity_z() = 0.0f;                        nm::view::MatchObjectView(match_object).gravity() = 0.0f;                        nm::view::MatchObjectView(match_object).unknown_84() = 0.0f;                    }

                    u16 flags_2 = nm::view::MatchObjectView(match_object).flags();
                    s32 flags_bit11 = flags_2 & 0x800;
                    if ((flags_2 & 0x400) != 0) {
                        if (flags_bit11 != 0) {
                            if ((flags_2 & 0x100) != 0) {
                                f32 y = nm::view::MatchObjectView(match_object).y();
                                f64 f64_153_val = nm::f64_153();
                                nm::view::MatchObjectView(match_object).flags() = 0x2104u;
                                nm::view::MatchObjectView(match_object).tip_count() = 0;
                                nm::view::MatchObjectView(match_object).y() = (f64_153_val <= (f64)y) ? 216.0f : 126.0f;
                            } else {
                                s32 flags_bit9 = flags_2 & 0x200;
                                if (flags_bit9 != 0) {
                                    s32 tip_count = nm::view::MatchObjectView(match_object).tip_count();
                                    if (tip_count < 5) {
                                        f32 vx_2 = nm::view::MatchObjectView(match_object).velocity_x();
                                        s32 tip_count_2 = nm::view::MatchObjectView(match_object).tip_count();
                                        f32 spin_f = (f32)nm::view::MatchObjectView(match_object).spin_i();
                                        s32 tip_count_3 = nm::view::MatchObjectView(match_object).tip_count();
                                        f32 vz_2 = nm::view::MatchObjectView(match_object).velocity_z();
                                        s32 rem_tips = 5 - tip_count_3;
                                        nm::view::MatchObjectView(match_object).spin_i() = LIFT_TRUNC_W_S(spin_f - (spin_f / (f32)(5 - tip_count_2)));
                                        nm::view::MatchObjectView(match_object).velocity_x() = vx_2 - (vx_2 / (f32)(5 - tip_count));
                                        nm::view::MatchObjectView(match_object).velocity_z() = vz_2 - (vz_2 / (f32)rem_tips);
                                    } else {
                                        nm::view::MatchObjectView(match_object).flags() = 4u;
                                        nm::view::MatchObjectView(match_object).velocity_x() = 0.0f;                                        nm::view::MatchObjectView(match_object).velocity_z() = 0.0f;                                        nm::view::MatchObjectView(match_object).gravity() = 0.0f;                                        nm::view::MatchObjectView(match_object).unknown_84() = 0.0f;                                        nm::view::MatchObjectView(match_object).velocity_y() = -5.25f;
                                        nm::view::MatchObjectView(match_object).unknown_80() = -1.75f;
                                    }
                                    nm::view::MatchObjectView(match_object).tip_count() = nm::view::MatchObjectView(match_object).tip_count() + 1;
                                } else {
                                    s32 diff_50 = native::math_angle_difference(0, nm::view::MatchObjectView(match_object).angle_50());
                                    s32 mag_50 = native::math_iabs(diff_50);
                                    s32 ang_58 = nm::view::MatchObjectView(match_object).angle_58();
                                    s32 diff_58 = native::math_angle_difference(0, ang_58);
                                    s32 mag_58 = native::math_iabs(diff_58);
                                    if (mag_58 >= mag_50) {
                                        s32 mag50_lt_400 = (mag_50 < 0x400) ? 1 : 0;
                                        P<void> ang_ptr;
                                        s32 target;
                                        if (mag_50 != 0 && mag_50 != 0x800) {
                                            ang_ptr = match_object + 0x50;
                                            target = (mag50_lt_400 != 0) ? 0 : 0x800;
                                        } else {
                                            s32 mag58_lt_400 = (mag_58 < 0x400) ? 1 : 0;
                                            ang_ptr = match_object + 0x58;
                                            target = (mag58_lt_400 != 0) ? 0 : 0x800;
                                        }
                                        native::math_turn_angle_toward((s32)ang_ptr, target, 0x71);
                                    } else {
                                        s32 mag58_lt_400 = (mag_58 < 0x400) ? 1 : 0;
                                        P<void> ang_ptr;
                                        s32 target;
                                        if (mag_58 != 0 && mag_58 != 0x800) {
                                            ang_ptr = match_object + 0x58;
                                            target = (mag58_lt_400 != 0) ? 0 : 0x800;
                                        } else {
                                            s32 mag50_lt_400 = (mag_50 < 0x400) ? 1 : 0;
                                            ang_ptr = match_object + 0x50;
                                            target = (mag50_lt_400 != 0) ? 0 : 0x800;
                                        }
                                        native::math_turn_angle_toward((s32)ang_ptr, target, 0x71);
                                    }

                                    s32 mag_3 = native::math_iabs(native::math_angle_difference(nm::view::MatchObjectView(match_object).angle_50(), 0));
                                    s32 ang_50_cur = nm::view::MatchObjectView(match_object).angle_50();
                                    s32 mag_4 = native::math_iabs(native::math_angle_difference(ang_50_cur, 0x800));
                                    s32 mag_5 = native::math_iabs(native::math_angle_difference(nm::view::MatchObjectView(match_object).angle_58(), 0));
                                    s32 ang_58_cur = nm::view::MatchObjectView(match_object).angle_58();
                                    s32 mag_6 = native::math_iabs(native::math_angle_difference(ang_58_cur, 0x800));
                                    s32 settle_50 = ((mag_3 < 0xB) ? 1 : 0) | ((mag_4 < 0xB) ? 1 : 0);
                                    if (settle_50 != 0) {
                                        if ((((mag_5 < 0xB) ? 1 : 0) | ((mag_6 < 0xB) ? 1 : 0)) != 0) {
                                            nm::view::MatchObjectView(match_object).flags() = (u16)(nm::view::MatchObjectView(match_object).flags() | 0x200);
                                        }
                                    }
                                }
                            }
                        }
                        s32 kind_2 = nm::view::MatchObjectView(match_object).kind();
                        nm::view::MatchObjectView(match_object).climber_side_0() = -1;
                        nm::view::MatchObjectView(match_object).climber_side_1() = -1;
                        if (kind_2 == 0x19) {
                            s32 flags_bit8_2 = nm::view::MatchObjectView(match_object).flags() & 0x100;
                            if (flags_bit8_2 == 0) {
                                native::wr_set_ladder_legs_target(1, 1);
                                s32 cleared_flags = nm::view::MatchObjectView(match_object).flags() & 0x7FFF;
                                nm::view::MatchObjectView(match_object).flags() = (u16)cleared_flags;
                            }
                        }
                    } else {
                    }
                    if ((f64)nm::view::MatchObjectView(match_object).y() < nm::f64_minus_20_2()) {
                        native::wr_reset_match_object(i);
                    }
                }
            }

            if (run_post) {
                s32 flags_low2 = nm::view::MatchObjectView(match_object).flags() & 3;
                if (flags_low2 != 0) {
                    s32 ang = nm::view::MatchObjectView(match_object).angle_5c();
                    s32 len_bits = nm::view::MatchObjectView(match_object).effect_speed_98_i();
                    move_delta = native::math_vector_from_angle_native(ang, nm_arg<f32>(len_bits));
                    P<void> pos = match_object + 0x44;
                    f32 spd_a0 = nm::view::MatchObjectView(match_object).effect_speed_a0();
                    move_delta.y = spd_a0;
                    native::math_write_vec3(pos.a, native::math_vec3_add_native(native::math_read_vec3(pos.a), move_delta));
                    f32 next_spd_98 = nm::view::MatchObjectView(match_object).effect_speed_98() + nm::view::MatchObjectView(match_object).effect_speed_9c();
                    nm::view::MatchObjectView(match_object).effect_speed_98() = next_spd_98;
                    if ((f64)next_spd_98 <= f64_1_35_val) {
                        nm::view::MatchObjectView(match_object).effect_speed_98() = 1.0f;
                    }
                    f32 next_spd_a0 = nm::view::MatchObjectView(match_object).effect_speed_a0() + nm::view::MatchObjectView(match_object).effect_speed_a0_step();
                    nm::view::MatchObjectView(match_object).effect_speed_a0() = next_spd_a0;
                    if ((f64)next_spd_a0 <= f64_1_35_val) {
                        nm::view::MatchObjectView(match_object).effect_speed_a0() = 1.0f;
                    }
                }
                native::htm_move_ladder(i);
            }
        }
        i += 1;
        loop_again = (i < 7) ? 1 : 0;
        offset += 0xB4;
    } while (loop_again != 0);
}

// func_80135720 (wrestler_state_166_partner_save_166)
// Wrestler state 166 (acting on a pin in progress). While the target stays pinned (states
// 0x44 / 0x4A) he turns and moves in, then plays the count animations, updating the HUD pin count
// at frame 5 of each, with the crowd's near-fall and rope-break reactions and the matching
// ending animation.
void gce_wrestler_state_166_partner_save_166(P<void> step) {
    P<void> target_record(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a));
    s32 target_state = nm::view::WrestlerView(target_record).state();
    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);

    P<void> wrestler_3;
    P<void> wrestler_4;
    // Give up as soon as the pin he is reacting to is over.
    if (target_state != 0x44) {
    }
    if (target_state == 0x44 || target_state == 0x4A) {
        wrestler_3 = target_record;
        s32 target_slot_2 = nm::view::WrestlerView(wrestler_3).target_slot();
        wrestler_4 = nm::view::WrestlerView(nm::addr::wrestler_records)[target_slot_2].ptr();
    } else {
        wrestler_4 = target_record;
        s32 target_slot = nm::view::WrestlerView(wrestler_4).target_slot();
        wrestler_3 = nm::view::WrestlerView(nm::addr::wrestler_records)[target_slot].ptr();
    }

    native::eng_push_out_of_walls(his_record, 0x40800000, 0, 0xFFFFE);

    if ((nm::view::WrestlerView(his_record).state_counter() & 4) != 0) {
        nm::view::WrestlerView(his_record).phase() = 9u;
    }

    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 phase_times_4 = (s32)(phase * 4u);
    if (phase >= 0xAu) {
        return;
    }

    auto finish_anim_to_phase_2 = [&]() {
        s16 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (frames_left <= 0) {
            native::eng_set_phase(his_record, 2);
        }
    };

    switch (phase) {
    // Phases 0-2: turn toward the pin and get down beside it.
    case 0: {
        u8 bits_f6 = nm::view::WrestlerView(his_record).state_bits_f6();
        nm::view::WrestlerView(his_record).flight_frames() = 0;
        nm::view::WrestlerView(his_record).state_bits_f6() = (u8)(bits_f6 | 1);
        s32 break_bit8 = nm::view::WrestlerView(wrestler_3).break_flags() & 0x100;
        if (break_bit8 == 0) {
            s8 ended_pose = nm::view::WrestlerView(his_record).ended_pose();
            bool to_phase_1 = (ended_pose == 2);
            if (!to_phase_1) {
                native::ama_start_animation(his_record, 0x2F88, 3);
                s32 travel_ang = nm::view::WrestlerView(his_record).travel_angle();
                native::pmc_turn_toward(his_record, travel_ang, 0xE3, 0);
                s16 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
                to_phase_1 = (frames_left <= 0);
            }
            if (to_phase_1) {
                native::eng_set_phase(his_record, 1);
            }
        } else {
            native::eng_set_phase(his_record, 7);
        }
        break;
    }
    case 1: {
        s32 travel_ang = nm::view::WrestlerView(his_record).travel_angle();
        native::pmc_turn_toward(his_record, travel_ang, 0xE3, 0);
        s32 break_bit8 = nm::view::WrestlerView(wrestler_3).break_flags() & 0x100;
        if (break_bit8 != 0) {
            native::eng_set_phase(his_record, 7);
            break;
        }
        native::ama_start_animation(his_record, 0x3285, 3);
        finish_anim_to_phase_2();
        break;
    }
    case 2: {
        native::ama_start_animation(his_record, 0x3286, 3);
        s32 travel_ang = nm::view::WrestlerView(his_record).travel_angle();
        native::pmc_turn_toward(his_record, travel_ang, 0xE3, 0);
        u16 controls_pressed = nm::view::StepContextView(step).controls_pressed();
        bool do_count = ((controls_pressed & 2) != 0);
        if (!do_count) {
            u16 sc_2 = nm::view::WrestlerView(his_record).state_counter();
            s32 other_btns = controls_pressed & 0xEF3F;
            if ((sc_2 & 2) != 0) {
                do_count = true;
            } else {
                bool cancel_pin = (other_btns != 0);
                if (!cancel_pin) {
                    s32 taunt_in = nm::view::StepContextView(step).taunt_input();
                    if (taunt_in != 0) {
                        cancel_pin = true;
                    } else {
                        s32 break_low5 = nm::view::WrestlerView(wrestler_3).break_flags() & 0x1F;
                        cancel_pin = (break_low5 != 0);
                    }
                }
                if (cancel_pin) {
                    native::eng_set_phase(his_record, 6);
                }
            }
        }
        if (do_count) {
            u16 sc_3 = nm::view::WrestlerView(his_record).state_counter();
            s16 flight_frames = nm::view::WrestlerView(his_record).flight_frames();
            s32 next_phase = (flight_frames >= 2) ? 4 : 3;
            s32 cleared_sc = sc_3 & 0xFFFD;
            nm::view::WrestlerView(his_record).state_counter() = (u16)cleared_sc;
            native::eng_set_phase(his_record, next_phase);
        }
        break;
    }
    // Phases 3-5: the three counts; each shows its number on the HUD.
    case 3: {
        native::ama_start_animation(his_record, 0x3289, 3);
        if ((nm::view::WrestlerView(wrestler_3).break_flags() & 0x1F) != 0) {
            native::eng_set_phase(his_record, 6);
            break;
        }
        if (nm::view::WrestlerView(his_record).anim_frame() == 5) {
            u32 ff = static_cast<u16>(nm::view::WrestlerView(his_record).flight_frames());
            s32 ff_plus_1 = (s32)(ff + 1u);
            nm::view::WrestlerView(his_record).flight_frames() = (s16)ff_plus_1;
            native::hfs_show_pin_count((s32)(s16)ff_plus_1);
            if (nm::view::WrestlerView(wrestler_4).stamina() < 0x32) {
                s32 ff_cur = nm::view::WrestlerView(his_record).flight_frames();
                s16 slot = nm::view::WrestlerView(wrestler_4).slot();
                s32 ff_x4 = ff_cur * 4;
                native::gce_play_wrestler_sound((s32)slot, (s32)*P<s16>(nm::addr::pin_count_calls + (u32)ff_x4));
            }
        }
        s32 anim_below_5 = (nm::view::WrestlerView(his_record).anim_frame() < 5) ? 1 : 0;
        if (anim_below_5 == 0) {
            s32 pressed_bit1 = nm::view::StepContextView(step).controls_pressed() & 2;
            if (pressed_bit1 != 0) {
                s32 next_sc = nm::view::WrestlerView(his_record).state_counter() | 2;
                nm::view::WrestlerView(his_record).state_counter() = (u16)next_sc;
            }
        }
        finish_anim_to_phase_2();
        break;
    }
    case 4: {
        native::ama_start_animation(his_record, 0x328A, 3);
        if ((nm::view::WrestlerView(wrestler_3).break_flags() & 0x1F) != 0) {
            s32 next_sc = nm::view::WrestlerView(his_record).state_counter() | 1;
            nm::view::WrestlerView(his_record).state_counter() = (u16)next_sc;
            native::eng_set_phase(his_record, 6);
        } else {
            s16 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
            if (frames_left <= 0) {
                native::eng_set_phase(his_record, 5);
            }
        }
        break;
    }
    case 5: {
        native::ama_start_animation(his_record, 0x328B, 3);
        s16 anim_frame_2 = nm::view::WrestlerView(his_record).anim_frame();
        if (anim_frame_2 == 5) {
            u32 ff = static_cast<u16>(nm::view::WrestlerView(his_record).flight_frames());
            s32 ff_plus_1 = (s32)(ff + 1u);
            nm::view::WrestlerView(his_record).flight_frames() = (s16)ff_plus_1;
            native::hfs_show_pin_count((s32)(s16)ff_plus_1);
            if (nm::view::WrestlerView(wrestler_4).stamina() < 0x32) {
                s32 ff_cur = nm::view::WrestlerView(his_record).flight_frames();
                s16 slot = nm::view::WrestlerView(wrestler_4).slot();
                s32 ff_x4 = ff_cur * 4;
                native::gce_play_wrestler_sound((s32)slot, (s32)*P<s16>(nm::addr::pin_count_calls + (u32)ff_x4));
            }
            s32 next_mf = nm::view::WrestlerView(wrestler_4).match_flags() | 8;
            nm::view::WrestlerView(wrestler_4).match_flags() = (u16)next_mf;
        }
        native::maf_on_animation_ending((s32)step, 0);
        break;
    }
    // Phases 6-9: reactions and endings (near fall, rope break, getting back up).
    case 6: {
        s32 file;
        if ((nm::view::WrestlerView(his_record).state_counter() & 1) != 0) {
            file = 0x328C;
            if (nm::view::WrestlerView(his_record).anim_frame() == 1) {
                native::crowd_near_fall();
                s32 low_stamina = (nm::view::WrestlerView(wrestler_4).stamina() < 0x32) ? 1 : 0;
                if (low_stamina != 0) {
                    native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(wrestler_4).slot(), 0x49);
                    native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(wrestler_4).slot(), -1);
                }
            }
        } else {
            file = 0x3287;
        }
        native::ama_start_animation(his_record, file, 3);
        native::maf_on_animation_ending((s32)step, 0);
        break;
    }
    case 7: {
        native::ama_start_animation(his_record, 0x329C, 3);
        u16 bf = nm::view::WrestlerView(wrestler_3).break_flags();
        nm::view::WrestlerView(wrestler_3).break_flags() = (u16)((bf | 4) & 0xFEFF);
        s32 both_cf_bit4 = (nm::view::WrestlerView(wrestler_3).control_flags() & nm::view::WrestlerView(wrestler_4).control_flags()) & 0x10;
        if (both_cf_bit4 != 0) {
            native::crowd_rope_break();
        }
        s32 next_phase = (s32)(static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u);
        nm::view::WrestlerView(his_record).phase() = (u32)next_phase;
        break;
    }
    case 8: {
        s32 travel_ang = nm::view::WrestlerView(his_record).travel_angle();
        native::pmc_turn_toward(his_record, travel_ang, 0xE3, 0);
        native::maf_on_animation_ending((s32)step, 0);
        break;
    }
    case 9:
        native::ama_start_animation(his_record, 0x3288, 3);
        native::maf_on_animation_ending((s32)step, 0x200);
        break;
    }
}

struct GcePfsCheckCache {
    u8 inode[0x100];
    u8 loaded_bank;
    u8 map[0x100];
};

static inline u16 gce_be16_load(const u8* p) {
    return static_cast<u16>((static_cast<u32>(p[0]) << 8) | static_cast<u32>(p[1]));
}

static inline void gce_be16_store(u8* p, u16 v) {
    p[0] = static_cast<u8>(v >> 8);
    p[1] = static_cast<u8>(v & 0xFFu);
}

static inline s32 gce_be32_load(const u8* p) {
    return static_cast<s32>((static_cast<u32>(p[0]) << 24) |
                            (static_cast<u32>(p[1]) << 16) |
                            (static_cast<u32>(p[2]) << 8) |
                            static_cast<u32>(p[3]));
}

// Host-buffer mirror of ama_pfs_corrupted_init.
static s32 gce_pfs_corrupted_init_host(P<void> pfs, GcePfsCheckCache& cache) {
    std::memset(cache.map, 0, sizeof(cache.map));
    cache.loaded_bank = 0xFFu;

    u8 banks = nm::view::OSPfsView(pfs).banks();
    if (banks == 0) {
        return 0;
    }
    u8 inode[0x100]{};
    for (u32 b = 0; b < (u32)banks; ++b) {
        s32 start_pg = (b == 0) ? nm::view::OSPfsView(pfs).inode_start_page() : 1;
        s32 err = native::maf_pfs_rw_inode_host(pfs, inode, 0, b);
        if (err != 0 && err != 3) {
            return err;
        }
        s32 inode_start = nm::view::OSPfsView(pfs).inode_start_page();
        for (s32 pg = start_pg; pg < 0x80; ++pg) {
            u32 entry = gce_be16_load(inode + (u32)(pg * 2));
            if ((s32)entry >= inode_start) {
                u32 target_bank = entry >> 8;
                if (target_bank != b) {
                    u32 off = ((entry & 0x7Fu) >> 2) + ((target_bank & 7u) << 5);
                    cache.map[off] = static_cast<u8>(cache.map[off] | (1u << (b & 7u)));
                }
            }
        }
        banks = nm::view::OSPfsView(pfs).banks();
    }
    return 0;
}

// Host-buffer mirror of glc_pfs_corrupted.
static s32 gce_pfs_corrupted_host(P<void> pfs, s32 page, GcePfsCheckCache& cache) {
    s32 page_hi = page >> 0x10;
    u32 page_u16 = (u32)page_hi & 0xFFFFu;
    u32 target_bank = page_u16 >> 8;
    s32 match_count = 0;

    if (nm::view::OSPfsView(pfs).banks() == 0u) {
        return 0;
    }

    for (u32 bank_idx = 0;; ++bank_idx) {
        u32 bank = bank_idx & 0xFFu;
        if (bank >= (u32)nm::view::OSPfsView(pfs).banks()) {
            return match_count;
        }
        s32 start_page = (bank == 0u) ? nm::view::OSPfsView(pfs).inode_start_page() : 1;
        u32 map_offset = ((u32)(page_hi & 0xFF) >> 2) + ((target_bank & 7u) << 5);
        u8 map_byte = cache.map[map_offset];
        if (bank == target_bank || (((s32)map_byte >> (bank & 7u)) & 1) != 0) {
            if (bank != (u32)cache.loaded_bank) {
                s32 rw_err = native::maf_pfs_rw_inode_host(pfs, cache.inode, 0, bank);
                if (rw_err != 0 && rw_err != 3) {
                    return rw_err;
                }
                cache.loaded_bank = (u8)bank_idx;
            }
            for (s32 idx = start_page; match_count < 2 && idx < 0x80; ++idx) {
                if (gce_be16_load(cache.inode + (u32)(idx * 2)) == page_u16) {
                    match_count += 1;
                }
            }
            if (match_count >= 2) {
                return 2;
            }
        }
    }
}

// func_8003E7E0 (pfs_checker)
// Controller Pak file system check and repair: validates the pak id, then walks the directory
// entries and the inode tables of every bank, fixing inconsistent chains and removing damaged
// notes. Returns 0 on success or the first pak error.
s32 gce_pfs_checker(s32 pfs) {
    s32 chain_page = 0;
    u8 rebuilt_inode[0x100]{};
    u8 inode[0x100]{};
    u8 dir_entry[0x20]{};
    u16 dir_start_pages[32]{};
    GcePfsCheckCache cache{};

    s32 fixed_count = 0;
    u32 loaded_bank = 0xFEu;

    // Validate (or re-read) the pak id and prepare the inode cache.
    s32 err = native::sls_pfs_check_id(pfs);
    if (err == 2) {
        err = native::gam_pfs_get_id(pfs);
    }
    if (err != 0) {
        return err;
    }

    s32 init_err = gce_pfs_corrupted_init_host(P<void>(pfs), cache);
    if (init_err != 0) {
        return init_err;
    }

    s32 has_dirs = (0 < nm::view::OSPfsView(pfs).dir_size()) ? 1 : 0;
    // Pass 1: check each directory entry's page chain.
    if (has_dirs != 0) {
        s32 j = 0;
        for (;;) {
            s32 status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (nm::view::OSPfsView(pfs).dir_table() + j) & 0xFFFF, dir_entry);
            if (status != 0) {
                return status;
            }

            s32 corrupt_status = 0;
            bool check_corrupt = true;
            u32 company_code = gce_be16_load(dir_entry + 4);
            if (company_code == 0u) {
                s32 game_code = gce_be32_load(dir_entry);
                if (game_code != 0) {
                    corrupt_status = -1;
                } else {
                    check_corrupt = false;
                }
            } else {
                s32 game_code = gce_be32_load(dir_entry);
                if (game_code == 0) {
                    corrupt_status = -1;
                } else {
                    chain_page = (s32)gce_be16_load(dir_entry + 6);
                    s32 chain_started = 0;
                    s32 inode_start_page = nm::view::OSPfsView(pfs).inode_start_page();
                    u32 cur_bank = 0xFFu;
                    for (;;) {
                        s32 page_u16 = chain_page & 0xFFFF;
                        u32 page_bank = (u32)page_u16 >> 8;
                        if (page_u16 < inode_start_page) {
                            break;
                        }
                        s32 page_idx = chain_page & 0xFF;
                        if (page_bank >= (u32)nm::view::OSPfsView(pfs).banks()) {
                            break;
                        }
                        s32 idx_lt_128 = ((u32)page_idx < 0x80u) ? 1 : 0;
                        if (!((page_idx != 0) & idx_lt_128)) {
                            break;
                        }
                        s32 bank_byte = (s32)(page_bank & 0xFFu);
                        s32 loaded_byte = (s32)(loaded_bank & 0xFFu);
                        if ((s32)(cur_bank & 0xFFu) != bank_byte) {
                            cur_bank = page_bank;
                            if (loaded_byte != bank_byte) {
                                status = native::maf_pfs_rw_inode_host(P<void>(pfs), inode, 0, (u32)bank_byte);
                                loaded_bank = cur_bank;
                            }
                            if (status != 0 && status != 3) {
                                return status;
                            }
                        }
                        s32 corrupted = gce_pfs_corrupted_host(P<void>(pfs), chain_page << 0x10, cache);
                        corrupt_status = corrupted - chain_started;
                        s32 next_idx = chain_page & 0xFF;
                        if (corrupt_status == 0) {
                            chain_page = (s32)gce_be16_load(inode + (u32)(next_idx * 2));
                            inode_start_page = nm::view::OSPfsView(pfs).inode_start_page();
                            chain_started = 1;
                            continue;
                        }
                        break;
                    }
                }
            }

            if (check_corrupt) {
                bool need_zero = (corrupt_status != 0);
                if (!need_zero) {
                    need_zero = ((chain_page & 0xFFFF) != 1);
                }
                if (need_zero) {
                    std::memset(dir_entry, 0, sizeof(dir_entry));
                    u8 activebank = nm::view::OSPfsView(pfs).activebank();
                    if (activebank != 0) {
                        s32 sel_err = native::qcs_pfs_select_bank(pfs, 0);
                        if (sel_err != 0) {
                            return sel_err;
                        }
                    }
                    err = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (nm::view::OSPfsView(pfs).dir_table() + j) & 0xFFFF, dir_entry, 0);
                    fixed_count += 1;
                    if (err != 0) {
                        return err;
                    }
                }
            }

            j += 1;
            s32 more_dirs = (j < nm::view::OSPfsView(pfs).dir_size()) ? 1 : 0;
            if (more_dirs == 0) {
                break;
            }
        }
    }

    s32 dir_size = nm::view::OSPfsView(pfs).dir_size();
    // Pass 2: clear entries that failed the check.
    if (dir_size > 0) {
        s32 k = 0;
        for (;;) {
            s32 status_3 = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (nm::view::OSPfsView(pfs).dir_table() + k) & 0xFFFF, dir_entry);
            if (status_3 != 0) {
                return status_3;
            }
            if (gce_be16_load(dir_entry + 4) == 0u) {
                dir_start_pages[k] = 0u;
            } else {
                s32 game_code = gce_be32_load(dir_entry);
                if (game_code == 0) {
                    dir_start_pages[k] = 0u;
                } else {
                    u32 start_page = gce_be16_load(dir_entry + 6);
                    if (start_page < (u32)*P<u16>(P<void>(pfs) + 0x62)) {
                        dir_start_pages[k] = 0u;
                    } else {
                        dir_start_pages[k] = (u16)start_page;
                    }
                }
            }
            k += 1;
            s32 more_k = (k < nm::view::OSPfsView(pfs).dir_size()) ? 1 : 0;
            if (more_k == 0) {
                break;
            }
        }
    }

    s32 banks = nm::view::OSPfsView(pfs).banks();
    // Pass 3: rebuild each bank's inode table from the surviving chains.
    if (banks != 0) {
        s32 bank_idx = 0;
        for (;;) {
            s32 bank_byte = bank_idx & 0xFF;
            s32 rw_err = native::maf_pfs_rw_inode_host(P<void>(pfs), inode, 0, (u32)bank_byte);
            if (rw_err != 0 && rw_err != 3) {
                return rw_err;
            }
            s32 keep_count = (bank_byte == 0) ? nm::view::OSPfsView(pfs).inode_start_page() : 1;
            s32 page_i = 0;
            if (keep_count > 0) {
                do {
                    u16 val = gce_be16_load(inode + (u32)(page_i * 2));
                    gce_be16_store(rebuilt_inode + (u32)(page_i * 2), val);
                    page_i += 1;
                } while (page_i < keep_count);
            }
            if (page_i < 0x80) {
                do {
                    gce_be16_store(rebuilt_inode + (u32)(page_i * 2), 3u);
                    page_i += 1;
                } while (page_i < 0x80);
            }

            s32 dir_size_2 = nm::view::OSPfsView(pfs).dir_size();
            if (dir_size_2 > 0) {
                s32 target_bank = bank_idx & 0xFF;
                s32 dir_i = 0;
                s32 more_dir;
                do {
                    if ((s32)(dir_start_pages[dir_i] >> 8) == target_bank) {
                        for (;;) {
                            u32 cur_page = dir_start_pages[dir_i];
                            if (cur_page >= (u32)*P<u16>(P<void>(pfs) + 0x62)) {
                                s32 cur_idx = (s32)(cur_page & 0xFFu);
                                u16 next_val = gce_be16_load(inode + (u32)(cur_idx * 2));
                                gce_be16_store(rebuilt_inode + (u32)(cur_idx * 2), next_val);
                                dir_start_pages[dir_i] = next_val;
                                u32 next_bank = (u32)(next_val >> 8);
                                if (next_bank == (u32)target_bank) {
                                    continue;
                                }
                            }
                            break;
                        }
                    }
                    dir_i += 1;
                    more_dir = (dir_i < nm::view::OSPfsView(pfs).dir_size()) ? 1 : 0;
                } while (more_dir != 0);
            }

            err = native::maf_pfs_rw_inode_host(P<void>(pfs), rebuilt_inode, 1, (u32)(bank_idx & 0xFF));
            bank_idx += 1;
            if (err != 0) {
                return err;
            }
            s32 more_banks = ((u32)(bank_idx & 0xFF) < (u32)nm::view::OSPfsView(pfs).banks()) ? 1 : 0;
            if (more_banks == 0) {
                break;
            }
        }
    }

    s32 pfs_status = nm::view::OSPfsView(pfs).status();
    nm::view::OSPfsView(pfs).status() = (fixed_count != 0) ? (pfs_status | 2) : (pfs_status & ~2);
    return 0;
}

static s32 g_story_scene_speaker_slot = -1;
void story_scene_set_speaker_slot(s32 slot) { g_story_scene_speaker_slot = (slot >= 0 && slot < native::kStorySceneMaxSlots) ? slot : -1; }
s32 story_scene_get_speaker_slot() { return g_story_scene_speaker_slot; }

// Keeps multi-actor story cutscenes from stacking two wrestlers on identical stock marks
// (e.g. Ring at 1/6 or 4/5, Boiler Room at 2/3, Locker Room at 1/5, Stage at 2/4).
static void story_scene_deoverlap_slot(s32 slot, u32 mark) {
    if (slot < 0 || slot >= native::kStorySceneMaxSlots) return;
    auto& dov = native::scene_ext_state().deoverlap[slot];
    if (dov.active && dov.mark == mark) {
        native::scene_place_set(slot, dov.place);
        return;
    }

    const auto pl = native::scene_place_get(slot);
    const u16 onscreen = nm::scene_onscreen_mask();
    auto min_dist_others = [&](f32 x, f32 z) -> f32 {
        f32 best = 1e9f;
        for (s32 o = 0; o < native::kStorySceneMaxSlots; ++o) {
            if (o == slot || ((onscreen >> o) & 1u) == 0u) continue;
            const auto opl = native::scene_place_get(o);
            const f32 dx = x - opl.x;
            const f32 dz = z - opl.z;
            const f32 d = std::sqrt(dx * dx + dz * dz);
            if (d < best) best = d;
        }
        return best;
    };

    if (min_dist_others(pl.x, pl.z) >= 62.0f) {
        dov.active = true;
        dov.mark = mark;
        dov.place = pl;
        return;
    }

    struct Cand { f32 x, z; };
    Cand cands[12]{};
    int n_cands = 0;
    const bool is_stage = ent::in_full_arena_frame() || ent::story_stage_is_pending();
    const s16 st = nm::scene_stage();

    if (is_stage) {
        static constexpr f32 kStageOff[6] = { 82.0f, -82.0f, 158.0f, -158.0f, 228.0f, -228.0f };
        for (int i = 0; i < 6; ++i) cands[n_cands++] = { pl.x + kStageOff[i], pl.z };
    } else if (st < 10) {
        static constexpr Cand kRing[10] = {
            { -115.0f, 35.0f }, { 115.0f, 40.0f }, { -30.0f, 120.0f }, { 35.0f, -120.0f },
            { -120.0f, -110.0f }, { 120.0f, -110.0f }, { -115.0f, 115.0f }, { 115.0f, 115.0f },
            { -145.0f, -35.0f }, { 145.0f, 35.0f }
        };
        for (const auto& c : kRing) cands[n_cands++] = c;
    } else if (st == 20) {
        static constexpr Cand kHall[6] = {
            { -75.0f, 0.0f }, { 65.0f, 0.0f }, { -75.0f, 80.0f },
            { 65.0f, -75.0f }, { -75.0f, -80.0f }, { 65.0f, 80.0f }
        };
        for (const auto& c : kHall) cands[n_cands++] = c;
    } else if (st == 21) {
        static constexpr Cand kLocker[7] = {
            { 305.0f, -90.0f }, { 225.0f, -180.0f }, { 155.0f, -100.0f },
            { 85.0f, -100.0f }, { 235.0f, -15.0f }, { 305.0f, -175.0f }, { 85.0f, -20.0f }
        };
        for (const auto& c : kLocker) cands[n_cands++] = c;
    } else if (st == 22) {
        static constexpr Cand kBoiler[5] = {
            { -120.0f, 40.0f }, { -45.0f, -90.0f }, { -185.0f, 5.0f },
            { -35.0f, 55.0f }, { -105.0f, -100.0f }
        };
        for (const auto& c : kBoiler) cands[n_cands++] = c;
    } else if (st == 23) {
        static constexpr Cand kPool[5] = {
            { -115.0f, 140.0f }, { 120.0f, 140.0f }, { -30.0f, 210.0f },
            { 45.0f, 115.0f }, { -100.0f, 205.0f }
        };
        for (const auto& c : kPool) cands[n_cands++] = c;
    } else if (st == 24) {
        static constexpr Cand kParking[5] = {
            { -80.0f, -200.0f }, { 120.0f, -190.0f }, { 0.0f, -195.0f },
            { 60.0f, -20.0f }, { -80.0f, -20.0f }
        };
        for (const auto& c : kParking) cands[n_cands++] = c;
    }

    native::ScenePlace4 chosen = pl;
    f32 best_score = -1e9f;
    for (int i = 0; i < n_cands; ++i) {
        const f32 md = min_dist_others(cands[i].x, cands[i].z);
        const f32 d_orig = std::sqrt((cands[i].x - pl.x) * (cands[i].x - pl.x) +
                                     (cands[i].z - pl.z) * (cands[i].z - pl.z));
        // Strongly prefer spots with >= 70u clearance; among clear spots pick the closest to the original mark.
        const f32 score = (md >= 70.0f ? 1000.0f : md * 10.0f) - d_orig * 0.35f;
        if (score > best_score) {
            best_score = score;
            chosen.x = cands[i].x;
            chosen.z = cands[i].z;
        }
    }

    if (is_stage) {
        chosen.facing = 0x800;
    } else {
        // Face the centroid of the other onscreen actors so the group looks naturally at each other.
        f32 cx = 0.0f, cz = 0.0f;
        int cnt = 0;
        for (s32 o = 0; o < native::kStorySceneMaxSlots; ++o) {
            if (o == slot || ((onscreen >> o) & 1u) == 0u) continue;
            const auto opl = native::scene_place_get(o);
            cx += opl.x; cz += opl.z; cnt++;
        }
        if (cnt > 0) {
            const f32 dx = (cx / static_cast<f32>(cnt)) - chosen.x;
            const f32 dz = (cz / static_cast<f32>(cnt)) - chosen.z;
            if (dx * dx + dz * dz > 1.0f) {
                const f32 rad = std::atan2(dx, dz);
                chosen.facing = static_cast<s32>(std::lround(rad * (4096.0f / 6.2831853f))) & 0xFFF;
            }
        }
    }

    native::scene_place_set(slot, chosen);
    dov.active = true;
    dov.mark = mark;
    dov.place = chosen;
}

// func_8010D29C (run_scene_commands)
// Executes story scene script commands starting at 'position' until one has to wait: fades,
// actor and camera set-up, text, sounds, choices, effects and branches are dispatched by opcode.
// Returns the index of the next command to run.
s32 gce_run_scene_commands(s32 position) {
    s32 cmd_index = position;
    nm::scene_running_effect() = -1;
    nm::light_ease_step() = 4;
    nm::scene_question_text() = 0u;
    nm::scene_text() = 0;
    nm::save_state() = 0;
    nm::scene_command_frames() = 0;
    nm::scene_fade_target() = 0;
    nm::scene_fade_step() = 0x10;

    for (;;) {
        P<void> cmd_ptr(native::story_cmd_addr(static_cast<u32>(cmd_index)));
        s32 cmd_byte = nm::view::SceneCommandView(cmd_ptr).opcode();
        u32 wait_frames = nm::view::SceneCommandView(cmd_ptr).wait_frames();
        s32 sub_arg = cmd_byte & 0xF;
        s32 opcode = cmd_byte & 0xF0;

        bool valid_cmd = true;
        // Dispatch on the command's opcode (high nibble).
        switch (opcode) {
        case 0x10: {
            story_scene_set_speaker_slot(-1);
            native::scene_reset_deoverlap();
            nm::match_rules() = 0x200000;
            nm::match_flags() = 0;
            s32 scene;
            if (sub_arg == 7) {
                scene = (s32)nm::venue() + 0x10;
            } else if (sub_arg == 8) {
                nm::match_flags() = 0x10000;
                scene = (s32)nm::venue() + 0x10;
            } else if (sub_arg == 6) {
                scene = (s32)nm::venue() + 6;
            } else {
                scene = sub_arg;
            }
            s32 fade_mode = nm::view::SceneCommandView(cmd_ptr).word_2();
            nm::scene_onscreen_mask() = 0u;
            s32 fade_lt_2 = (fade_mode < 2) ? 1 : 0;
            if (fade_mode == 1) {
                nm::screen_fade() = 0xFF;
            } else if (fade_lt_2 != 0) {
                if (fade_mode == 0) {
                    nm::scene_fade_step() = 0x40;
                    nm::screen_fade() = -0xFF;
                }
            } else if (fade_mode == 2) {
                nm::screen_fade() = -0xFF;
            } else {
                if (fade_mode == 3) {
                    native::ui_start_fade_from_full_b();
                }
            }
            native::scene_set_stage(scene);
            break;
        }
        case 0x20: {
            if (sub_arg < 0 || sub_arg >= native::kStorySceneMaxSlots) break;
            s32 new_mask = (s32)nm::scene_onscreen_mask() | (1 << (sub_arg & 31));
            nm::scene_onscreen_mask() = (u16)new_mask;
            native::scene_actor_anim_set(sub_arg, (s16)nm::view::SceneCommandView(cmd_ptr).byte_3());
            native::scene_actor_mark_set(sub_arg, (u32)((s32)nm::view::SceneCommandView(cmd_ptr).word_2() >> 8));
            native::scene_walk_path_set(sub_arg, 0);
            native::scene_actor_phase_set(sub_arg, 0);
            native::scene_preview_anim_set(sub_arg, 0);
            native::scene_frames_left_set(sub_arg, 1);
            native::scene_stream_restart_set(sub_arg, 1);
            s32 anim_idx = native::scene_actor_anim_get(sub_arg);
            s32 anim_flags = *P<u16>(nm::addr::scene_animation_flags + (u32)(anim_idx * 4));
            if (sub_arg >= 0 && sub_arg < native::kStorySceneMaxSlots && anim_idx > 1 && (anim_flags & 0x700) == 0) {
                story_scene_set_speaker_slot(sub_arg);
            }
            s32 entrance_bits = anim_flags & 0x700;
            if (entrance_bits != 0) {
                native::caa_start_scene_entrance(sub_arg, anim_flags);
            } else {
                u32 mark = native::scene_actor_mark_get(sub_arg);
                native::scene_put_slot_on_mark(sub_arg < 4 ? sub_arg : (sub_arg + 4), (s32)mark);
                s32 pair_bit = anim_flags & 0x800;
                if (pair_bit != 0) {
                    native::scene_preview_anim_set(sub_arg, 1);
                    s32 next_cmd_byte = nm::view::SceneCommandView(cmd_ptr).byte_4();
                    if (next_cmd_byte == (s32)nm::view::SceneCommandView(cmd_ptr).opcode()) {
                        s32 next_arg = nm::view::SceneCommandView(cmd_ptr).word_6();
                        s32 cur_anim = native::scene_actor_anim_get(sub_arg);
                        if ((next_arg & 0xFF) == cur_anim) {
                            cmd_ptr += 4;
                            u32 cur_mark = native::scene_actor_mark_get(sub_arg);
                            native::scene_actor_phase_set(sub_arg, (s32)((u32)(next_arg >> 8) - cur_mark));
                            wait_frames = nm::view::SceneCommandView(cmd_ptr).wait_frames();
                            cmd_index += 1;
                        } else {
                            native::scene_actor_phase_set(sub_arg, 1);
                        }
                    } else {
                        native::scene_actor_phase_set(sub_arg, 1);
                    }
                    s32 mark_2 = (s32)native::scene_actor_mark_get(sub_arg);
                    native::scene_put_slot_on_mark(sub_arg < 4 ? (sub_arg + 4) : (sub_arg + 8), mark_2 + native::scene_preview_anim_get(sub_arg));
                } else {
                    story_scene_deoverlap_slot(sub_arg, mark);
                }
            }
            break;
        }
        case 0x30: {
            s32 q_text = nm::view::SceneCommandView(cmd_ptr).word_2();
            nm::ref<s16>(nm::addr::text_box_kind) = (s16)sub_arg;
            nm::text_box_state() = 0;
            nm::scene_question_text() = (u16)q_text;
            break;
        }
        case 0x40: {
            s32 tb_kind = sub_arg | 0x80;
            u16 q_text = nm::view::SceneCommandView(cmd_ptr).word_2();
            nm::ref<s16>(nm::addr::text_box_kind) = (s16)tb_kind;
            nm::text_box_state() = 0;
            nm::scene_skipped() = 0;
            nm::scene_question_text() = q_text;
            wait_frames = 0xFFu;
            break;
        }
        case 0x50: {
            nm::scene_running_effect() = (s16)sub_arg;
            if ((u32)sub_arg < 0xBu) {
                switch (sub_arg) {
                case 0:
                    nm::screen_fade() = 0xFF;
                    nm::scene_fade_step() = 0x30;
                    native::aud_play_menu_sound(0x15);
                    wait_frames = 0u;
                    break;
                case 1:
                    native::aud_play_menu_sound(0x4A);
                    wait_frames = 0u;
                    break;
                case 2:
                    native::aud_play_menu_sound(0x49);
                    wait_frames = 0u;
                    break;
                case 4:
                    nm::scene_song() = 0x37;
                    native::media_video_select(0x20);
                    break;
                case 5:
                    native::entrance_effect_sets((s32)nm::scene_stage(), 0, 8);
                    break;
                case 6: {
                    s16 stage = nm::scene_stage();
                    native::entrance_effect_sets((s32)stage, 0, 5);
                    nm::light_ease_step() = 8;
                    break;
                }
                case 7:
                    nm::scene_song() = 7;
                    wait_frames = 0u;
                    break;
                case 8:
                    nm::scene_song() = 0;
                    wait_frames = 0u;
                    break;
                case 9:
                    nm::scene_song() = 0;
                    break;
                case 10:
                    native::entrance_effect_sets((s32)nm::scene_stage(), 0, 0xA);
                    break;
                default:
                    break;
                }
            }
            break;
        }
        case 0x60: {
            native::cam_reset_shot_memory();
            s32 cam_arg = nm::view::SceneCommandView(cmd_ptr).word_2();
            if (cam_arg == 0x008A) {
                story_scene_set_speaker_slot(-1);
            } else if (sub_arg > 0 && (sub_arg & (sub_arg - 1)) == 0) {
                for (s32 s = 0; s < 4; ++s) {
                    if (sub_arg == (1 << s)) {
                        story_scene_set_speaker_slot(s);
                        break;
                    }
                }
            }
            nm::scene_shot() = 0;
            nm::scene_shot() = sub_arg;
            native::scene_ext_state().cam_focus_mask = static_cast<u16>(sub_arg & 0xFu);
            nm::camera_focus_blend() = 0;
            nm::scene_shot_camera_arg() = cam_arg;
            break;
        }
        case 0x70: {
            if (native::story_scene_cond((s32)cmd_ptr) != 0) {
                cmd_index += (s32)wait_frames;
            }
            wait_frames = 0u;
            break;
        }
        case 0x80: {
            s32 arg_val = nm::view::SceneCommandView(cmd_ptr).word_2();
            s32 low3 = arg_val & 7;
            s32 id;
            s32 partner;
            if ((arg_val & 0xF) == 0xF) {
                id = 0;
                partner = 0;
            } else {
                id = *P<u16>(nm::addr::text_cast_names + (u32)(low3 * 2));
                s32 part_off = (s32)(((u32)(arg_val >> 3)) & 0xEu);
                partner = *P<u16>(nm::addr::text_cast_names + (u32)part_off);
            }
            wait_frames = 0u;
            native::save_set_story_participant(id, partner);
            break;
        }
        case 0x90: {
            s32 cast_off_1 = (s32)nm::view::SceneCommandView(cmd_ptr).word_2() * 2;
            u16 cast_1 = *P<u16>(nm::addr::text_cast_names + (u32)cast_off_1);
            *P<s16>(nm::addr::story_champion + (u32)(sub_arg * 2)) = (s16)(cast_1 & 0xFFF);
            s32 cast_off_2 = (s32)nm::view::SceneCommandView(cmd_ptr).word_2() * 2;
            u16 cast_2 = *P<u16>(nm::addr::text_cast_names + (u32)cast_off_2);
            s32 costume = (s32)(((u32)cast_2 >> 0xC) & 3u);
            *P<s8>(nm::addr::story_cast_costumes + (u32)sub_arg) = (s8)costume;
            wait_frames = 0u;
            break;
        }
        case 0xA0: {
            if (!native::logic_story_money_enabled()) {
                wait_frames = 0u;
                break;
            }
            s32 delta = nm::view::SceneCommandView(cmd_ptr).word_2();
            s32 base_money = nm::story_money();
            if ((delta & 0x8000) != 0) {
                base_money += (s32)0xFFFF0000u;
            }
            s32 total = delta + base_money;
            nm::story_money_won() = -1;
            wait_frames = (u32)-1;
            nm::text_box_state() = (total >= 0) ? (s16)total : 0;
            break;
        }
        default:
            valid_cmd = false;
            break;
        }

        // Stop at an invalid command, or at one that must wait for input or time.
        if (!valid_cmd) {
            if ((s32)nm::scene_skipped() < 0) {
                nm::scene_fade_target() = 0xFF;
                nm::screen_fade() = 0xFF;
            }
            return 0;
        }

        s32 not_skipped = ((s32)nm::scene_skipped() == 0) ? 1 : 0;
        s32 should_wait = not_skipped & ((wait_frames != 0u) ? 1 : 0);
        if (should_wait == 0) {
            cmd_index += 1;
            continue;
        }
        nm::scene_waiting_command() = (s16)(s32)nm::view::SceneCommandView(cmd_ptr).opcode();
        u32 wait_cnt = (wait_frames != 0xFFu) ? (u32)nm::view::SceneCommandView(cmd_ptr).wait_frames() : (u32)-1;
        nm::scene_wait_count() = (s16)wait_cnt;
        return cmd_index + 1;
    }
}

// func_8012201C (resolve_strike_reversal)
// Resolves a strike that the defender ('man') may reverse or counter: rules out partners and
// ineligible states, then picks the outcome pair of states from the attacker's state and move
// (grab reversal, special counters, or the standard reversal), playing the reversal sound.
s32 gce_resolve_strike_reversal(P<void> man, P<void> attacker) {
    s32 reversal_flags_bit20 = nm::view::WrestlerView(man).reversal_flags() & 0x100000;
    if (reversal_flags_bit20 == 0) {
        s16 attacker_slot = nm::view::WrestlerView(attacker).slot();
        s32 partner_slot_c = nm::view::WrestlerView(man).partner_slot_c();
        if (partner_slot_c == attacker_slot) {
            return 0;
        }
    }

    // Defender is in a blocking state: decide whether a reversal happens at all.
    if ((nm::view::WrestlerView(man).flags_8a() & 2) != 0) {
        if (nm::view::WrestlerView(man).state() == 0x4C) {
            return 0;
        }
        if (reversal_flags_bit20 != 0) {
            native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(man).slot(), 0x15);
            native::wh_change_state((s32)man, 0x68);
            return 1;
        }

        s32 attacker_state = nm::view::WrestlerView(attacker).state();
        bool do_reverse = false;
        if (attacker_state == 0x20 || attacker_state == 0xBF || attacker_state == 0xCC) {
            do_reverse = true;
        } else if (attacker_state == 7 || attacker_state == 8 ||
                   attacker_state == 0x22 || attacker_state == 0x23 ||
                   attacker_state == 0x26 || attacker_state == 0x27) {
            if (((nm::view::WrestlerView(attacker).area_bits() & nm::view::WrestlerView(man).area_bits()) & 0x3C5) != 0) {
                do_reverse = true;
            }
        }
        if (do_reverse) {
            native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(man).slot(), 0x15);
            native::wh_change_state((s32)man, 0x68);
            return 1;
        }
        return 0;
    }

    if (reversal_flags_bit20 != 0) {
        native::wh_change_state((s32)man, 0x90);
        return 1;
    }

    s32 attacker_state_2 = nm::view::WrestlerView(attacker).state();
    // Special cases by the attacker's state.
    if (attacker_state_2 == 0xB7) {
        native::awa_set_pair_states((s32)man, 0xBA, (s32)attacker, 0xBB);
        return 1;
    }

    if ((nm::view::WrestlerView(man).area_bits() & 8) != 0) {
        return 0;
    }

    nm::view::WrestlerView(man).reversed_move_bits() = 0;
    s32 attacker_state_3 = nm::view::WrestlerView(attacker).state();
    if (attacker_state_3 == 0xCC) {
        native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(man).slot(), 0x116);
        native::awa_set_pair_states((s32)man, 0xCD, (s32)attacker, 0xCE);
        return 1;
    }

    bool do_counter = false;
    if (attacker_state_3 == 0x20 || attacker_state_3 == 0xBF) {
        do_counter = true;
    } else if ((attacker_state_3 == 7 && nm::view::WrestlerView(attacker).move_index() != 0xCC) ||
               attacker_state_3 == 8 ||
               attacker_state_3 == 0x22 || attacker_state_3 == 0x23 ||
               attacker_state_3 == 0x26 || attacker_state_3 == 0x27) {
        if (((nm::view::WrestlerView(attacker).area_bits() & nm::view::WrestlerView(man).area_bits()) & 0x3C5) != 0) {
            do_counter = true;
        }
    }
    if (!do_counter) {
        return 0;
    }

    u32 attacker_move_u16 = static_cast<u16>(nm::view::WrestlerView(attacker).move_index());
    if ((u32)(s32)(attacker_move_u16 - 0xAEu) < 2u) {
        nm::view::WrestlerView(man).reversed_move_bits() = nm::view::WrestlerView(man).reversed_move_bits() | 1;
    }

    s32 move_bit = 0;
    // Map the attacker's move to its reversal-ability bit.
    switch (nm::view::WrestlerView(attacker).move_index()) {
    case 0x49: move_bit = 0x4000; break;
    case 0x6B: move_bit = 0x800; break;
    case 0x6C: move_bit = 0x1000; break;
    case 0x6D: move_bit = 0x2000; break;
    case 0xBA: move_bit = 2; break;
    case 0xBC: move_bit = 4; break;
    case 0xBE: move_bit = 8; break;
    case 0xC0: move_bit = 0x10; break;
    case 0xC2: move_bit = 0x20; break;
    case 0xC4: move_bit = 0x40; break;
    case 0xC6: move_bit = 0x80; break;
    case 0xC8: move_bit = 0x100; break;
    case 0xCA: move_bit = 0x200; break;
    case 0xDB: move_bit = 0x400; break;
    default: move_bit = 0; break;
    }

    s32 new_rev_bits = nm::view::WrestlerView(man).reversed_move_bits() | move_bit;
    s16 man_slot = nm::view::WrestlerView(man).slot();
    nm::view::WrestlerView(man).reversed_move_bits() = new_rev_bits;
    // Reversal succeeds: sound and paired states.
    native::gce_play_wrestler_sound((s32)man_slot, 0x15);

    s32 cur_rev_bits = nm::view::WrestlerView(man).reversed_move_bits();
    s32 mask_3800 = cur_rev_bits & 0x3800;
    if (mask_3800 != 0) {
        native::awa_set_pair_states((s32)man, 0x66, (s32)attacker, 0x67);
        return 1;
    }

    s32 mask_4400 = cur_rev_bits & 0x4400;
    if (mask_4400 != 0) {
        native::awa_set_pair_states((s32)man, 0x86, (s32)attacker, 0x87);
        nm::view::WrestlerView(man).grab_flags() = ((nm::view::WrestlerView(man).reversed_move_bits() & 0x400) != 0) ? 0x04020000 : 0x04000000;
    } else {
        game::count_hit_stat_native(nm_arg<P<void>>((s32)man), nm_arg<P<void>>((s32)attacker), nm_arg<u32>(1));
        s32 rev_bit0 = nm::view::WrestlerView(man).reversed_move_bits() & 1;
        s32 st_man = (rev_bit0 != 0) ? 0x69 : 0x64;
        s32 st_att = (rev_bit0 != 0) ? 0x6A : 0x65;
        native::awa_set_pair_states((s32)man, st_man, (s32)attacker, st_att);
    }
    return 1;
}

// func_800078B8 (unpack_abilities)
// Unpacks a superstar's packed ability/parameter block into the 55-entry table used by the
// editor: reads the bit fields into a scratch record, then converts each entry to its 16-bit
// table value (a few entries combine or rescale several fields).
void gce_unpack_abilities(s32 packed, P<u16> out) {
    for (s32 i = 0; i < 0x37; ++i) {
        out[i] = 0u;
    }

    // Decode the packed bit fields.
    nm::AbilityProfile ab{};
    native::ssd_read_ability_fields_native(ab, packed);
    const s32 flag_bits = static_cast<s32>(ab.flags);

    P<u16> out_at = out;
    // Convert each of the 0x37 entries.
    for (s32 idx = 0; idx < 0x37; ++idx) {
        switch (idx) {
        case 0x0: {
            if ((flag_bits & 1) != 0) {
                *out_at = 0u;
            }
            if ((flag_bits & 2) != 0) {
                *out_at = 1u;
            }
            break;
        }
        case 0x1: {
            if ((flag_bits & 8) != 0) {
                *out_at = 0u;
            }
            if ((flag_bits & 0x20) != 0) {
                *out_at = 1u;
            }
            if ((flag_bits & 0x10) != 0) {
                *out_at = 2u;
            }
            if ((flag_bits & 0x80) != 0) {
                *out_at = 3u;
            }
            if ((flag_bits & 0x200) != 0) {
                *out_at = 4u;
            }
            break;
        }
        case 0x2: {
            if ((flag_bits & 0x400) != 0) {
                *out_at = 0u;
            }
            if ((flag_bits & 0x800) != 0) {
                *out_at = 1u;
            }
            if ((flag_bits & 0x1000) != 0) {
                *out_at = 2u;
            }
            break;
        }
        case 0x3:
            *out_at = (u16)((s32)ab.bytes[0x00] - 1);
            break;
        case 0x4:
            *out_at = (u16)(s32)ab.bytes[0x01];
            break;
        case 0x5:
            *out_at = ((flag_bits & 0x2000) != 0) ? 0u : 1u;
            break;
        case 0x6:
            *out_at = 0u;
            break;
        case 0x7:
            *out_at = (u16)(s32)ab.bytes[0x16];
            break;
        case 0x8: {
            if ((flag_bits & 0xF8000) != 0) {
                if ((flag_bits & 0x8000) != 0) {
                    *out_at = 1u;
                }
                if ((flag_bits & 0x10000) != 0) {
                    *out_at = 2u;
                }
                if ((flag_bits & 0x20000) != 0) {
                    *out_at = 3u;
                }
                if ((flag_bits & 0x40000) != 0) {
                    *out_at = 4u;
                }
                if ((flag_bits & 0x80000) != 0) {
                    *out_at = 5u;
                }
            } else {
                *out_at = 0u;
            }
            break;
        }
        case 0x9: {
            if ((flag_bits & 0x700000) != 0) {
                if ((flag_bits & 0x100000) != 0) {
                    *out_at = 0u;
                }
                if ((flag_bits & 0x200000) != 0) {
                    *out_at = 1u;
                }
                if ((flag_bits & 0x400000) != 0) {
                    *out_at = 2u;
                }
            } else {
                *out_at = 3u;
            }
            break;
        }
        case 0xA:
            *out_at = (u16)(s32)ab.bytes[0x17];
            break;
        case 0xB: {
            s8 val = ab.bytes[0x03];
            if (val == 2) {
                *out_at = 0u;
            } else if (val == 4) {
                *out_at = 1u;
            } else if (val == 6) {
                *out_at = 2u;
            }
            break;
        }
        case 0xC: {
            s8 val = ab.bytes[0x02];
            if (val == 1) {
                *out_at = 0u;
            } else if (val == 2) {
                *out_at = 1u;
            } else if (val == 3) {
                *out_at = 2u;
            } else if (val == 0) {
                *out_at = 3u;
            }
            break;
        }
        case 0xD:
            *out_at = (u16)(s32)ab.bytes[0x05];
            break;
        case 0xE:
            *out_at = (u16)((s32)ab.bytes[0x07] - 1);
            break;
        case 0xF: {
            if ((flag_bits & 0x800000) != 0) {
                *out_at = 0u;
            }
            if ((flag_bits & 0x01000000) != 0) {
                *out_at = 1u;
            }
            break;
        }
        case 0x10: {
            if ((flag_bits & 0x02000000) != 0) {
                *out_at = 0u;
            }
            if ((flag_bits & 0x04000000) != 0) {
                *out_at = 1u;
            }
            break;
        }
        case 0x11: *out_at = (u16)(s32)ab.bytes[0x14]; break;
        case 0x12: *out_at = (u16)(s32)ab.bytes[0x06]; break;
        case 0x13: *out_at = (u16)(s32)ab.bytes[0x09]; break;
        case 0x14: *out_at = (u16)(s32)ab.bytes[0x08]; break;
        case 0x15: *out_at = (u16)(s32)ab.bytes[0x0A]; break;
        case 0x16: *out_at = (u16)(s32)ab.bytes[0x0B]; break;
        case 0x17: *out_at = (u16)(s32)ab.bytes[0x0C]; break;
        case 0x18: *out_at = (u16)(s32)ab.bytes[0x0D]; break;
        case 0x19: *out_at = (u16)(s32)ab.bytes[0x0E]; break;
        case 0x1A: *out_at = (u16)(s32)ab.bytes[0x0F]; break;
        case 0x1B: *out_at = (u16)(s32)ab.bytes[0x10]; break;
        case 0x1C: *out_at = (u16)(s32)ab.bytes[0x11]; break;
        case 0x1D: *out_at = (u16)(s32)ab.bytes[0x12]; break;
        case 0x1E: *out_at = (u16)(s32)ab.bytes[0x13]; break;
        case 0x1F: *out_at = (u16)ab.ai_word[0]; break;
        case 0x20: *out_at = (u16)ab.ai_word[1]; break;
        case 0x21: *out_at = (u16)ab.ai_word[2]; break;
        case 0x22: *out_at = (u16)ab.ai_word[3]; break;
        case 0x23: *out_at = (u16)(u8)ab.ai_byte[0]; break;
        case 0x24: *out_at = (u16)(u8)ab.ai_byte[1]; break;
        case 0x25: *out_at = (u16)(u8)ab.ai_byte[2]; break;
        case 0x26: *out_at = (u16)(u8)ab.ai_byte[3]; break;
        case 0x27:
            *out_at = ((flag_bits & 0x08000000) != 0) ? 0u : 1u;
            break;
        case 0x28: *out_at = (u16)(s32)ab.bytes[0x15]; break;
        case 0x29: *out_at = (u16)(u8)ab.extra_byte; break;
        case 0x2A: *out_at = (u16)(s32)ab.bytes[0x18]; break;
        case 0x2B: *out_at = (u16)(s32)ab.bytes[0x19]; break;
        case 0x2C: *out_at = (u16)(s32)ab.bytes[0x1A]; break;
        case 0x2D: *out_at = (u16)ab.move_word_0; break;
        case 0x2E: *out_at = (u16)(s32)ab.param_1e; break;
        case 0x2F: *out_at = (u16)(s32)ab.param_1f; break;
        case 0x30: *out_at = (u16)ab.move_word_1; break;
        case 0x31: *out_at = (u16)(s32)ab.param_22; break;
        case 0x32: *out_at = (u16)(s32)ab.param_23; break;
        case 0x33: *out_at = (u16)(s32)ab.param_24; break;
        case 0x34: *out_at = (u16)(s32)ab.param_25; break;
        case 0x35: *out_at = (u16)(s32)ab.param_26; break;
        case 0x36: *out_at = (u16)(s32)ab.param_27; break;
        default:
            break;
        }
        out_at += 2;
    }
}

} // namespace native
