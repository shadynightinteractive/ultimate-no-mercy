// native_rom_goto_large_d.cpp -- Clean native C++ gameplay, combat, editor,
// move preview, and Controller Pak overrides (Batch 98D: 6 functions, prefix: gld_).
//
// Overview: six large state-machine style routines, each run once per frame.
//   - Editor pages: parameter points, name entry, and the Controller Pak (created wrestler
//     data) page.
//   - Move preview: staging the preview wrestlers for a moveset slot and animating them.
//   - Match: the taunt state of a wrestler.
// The helpers at the top deal with register hand-off and unaligned memory copies.

#include <bit>
#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"

namespace native {

namespace {

constexpr u32 kAddrTextPctD = nm::addr::rom_fmt_int;                     // char
constexpr u32 kAddrTextPctC = nm::addr::rom_fmt_char;                     // char
constexpr u32 kAddrTextNoData2 = nm::addr::rom_label_no_data;                  // char

// Upper half of an address as a MIPS lui/addiu pair would split it.
inline constexpr u32 gld_hi(u32 addr) {
    return (addr + 0x8000u) & 0xFFFF0000u;
}

// Saves a general-purpose register on construction and restores it on scope exit.
struct GldRegGuard {
    gpr& reg;
    gpr saved;
    explicit GldRegGuard(gpr& r) : reg(r), saved(r) {}
    ~GldRegGuard() { reg = saved; }
};

// Writes a signed 32-bit result into a register, sign-extended.
inline void gld_out(gpr& reg, s32 v) { reg = (gpr)(int64_t)v; }
// Writes an unsigned 32-bit result into a register (sign-extended from 32 bits).
inline void gld_out(gpr& reg, u32 v) { reg = (gpr)(int64_t)(s32)v; }
// Writes a game pointer into a register.
template <class T> inline void gld_out(gpr& reg, P<T> v) { reg = (gpr)(int64_t)(s32)v.a; }
// Stores a float's raw bits into a float register slot.
inline void gld_out_f32(uint32_t& bits, f32 v) { std::memcpy(&bits, &v, 4); }

// Returns the raw IEEE bits of a float as s32.
inline s32 gld_f32_bits(f32 v) {
    s32 bits;
    std::memcpy(&bits, &v, 4);
    return bits;
}

// Reads a big-endian 32-bit word from an address that need not be 4-byte aligned.
inline u32 gld_unaligned_load32(u32 a) {
    u32 shift = (a & 3u) * 8u;
    u32 first = nm::ref<u32>(a & ~3u);
    u32 last = nm::ref<u32>((a + 3u) & ~3u);
    return shift == 0u ? first : (first << shift) | (last >> (32u - shift));
}

// Writes a big-endian 32-bit word one byte at a time, so any alignment works.
inline void gld_unaligned_store32(u32 a, u32 v) {
    nm::ref<u8>(a) = (u8)(v >> 24);
    nm::ref<u8>(a + 1u) = (u8)(v >> 16);
    nm::ref<u8>(a + 2u) = (u8)(v >> 8);
    nm::ref<u8>(a + 3u) = (u8)v;
}

// Host-buffer mirror of gwm_make_path_widget: builds a multi-segment path widget from
// host-side (x, y) point pairs and RGBA colour words.
void gld_make_path_widget_host(s32 pool, s32 index, s32 count, const s32* points, const u32* colours, s32 thickness, s32 parent, s32 after) {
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

} // namespace

// func_8010FEFC (parameter_points_page_run)
// Runs the editor's parameter points page: ten ratings in two columns of five, sharing a
// pool of 30 points. C-Up/C-Down raise or lower the rating under the cursor (1..5), the
// D-pad moves, L/R switch page, B leaves and START asks to reset. Also draws the line from
// the selected row to the body part it governs.
void gld_parameter_points_page_run(s32 editor) {
    u8 text_buf[0x40];
    u32 path_cols[3] = {
        (u32)nm::parameter_row_bones_10(),
        (u32)nm::view::ParamRowBonesView(nm::addr::parameter_row_bones_10).b1(),
        (u32)nm::view::ParamRowBonesView(nm::addr::parameter_row_bones_10).b2(),
    };

    // A pending question (reset / leave) takes over until it is answered.
    u8 mode = nm::reset_choice();
    s32 streak_dir = 0;
    s32 q_res = native::gla_run_editor_question((s32)mode, editor);
    s32 q_low = q_res & 0xFF;
    if (q_low != 0) {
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

    // Points still unspent: 30 minus all ten ratings.
    auto sum_points_left = [&]() -> s32 {
        s32 pts = 0x1E;
        s32 idx = 0;
        s32 at = editor;
        for (;;) {
            idx += 1;
            pts -= (s32)nm::view::EditorStateView(at).move_rating_0_u();
            at = idx + editor;
            if (idx < 5) {
                continue;
            }
            break;
        }
        idx = 0;
        at = editor;
        for (;;) {
            idx += 1;
            pts -= (s32)nm::view::EditorStateView(at).move_rating_5_u();
            if (idx < 5) {
                at = idx + editor;
                continue;
            }
            break;
        }
        return pts;
    };

    // Redraws the changed rating's number and the points-left counter.
    auto refresh_param_widgets = [&](s32 widget_id, s32 col_x, s32 row_in_col, s32 pts_display) {
        s32 pg = nm::view::EditorStateView(editor).page();
        s32 cur = nm::view::EditorPageView(pg).cursor();
        s32 y = (row_in_col * 0xD) + 0x6E;
        native::gwm_make_text_widget_host(1, widget_id, col_x, y, 0xA, 0xC, text_buf, 5, cur, -1);

        s32 pg_cmd = nm::view::EditorStateView(editor).page();
        s32 cur_cmd = nm::view::EditorPageView(pg_cmd).cursor();
        native::gwm_menu_widget_command(1, cur_cmd + 0xA, 0, 0x8005, 0, 0);

        native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)kAddrTextPctD, pts_display, 0);

        native::gwm_make_text_widget_host(1, 0x18, 0x118, 0xB7, 0xA, 0xC, text_buf, 5, 0x17, -1);

        native::gwm_menu_widget_command(1, 0x18, 0, 0x8005, -0x7D0, 0);
    };

    // Rating changes (not in view-only mode): lower with one button, raise with the other.
    if ((s32)nm::editor_view_only() == 0) {
        u16 repeating = nm::view::EditorStateView(editor).repeating();
        if ((repeating & 4u) != 0u) {
            s32 page = nm::view::EditorStateView(editor).page();
            s32 cursor = nm::view::EditorPageView(page).cursor();
            bool col0 = (cursor < 5);
            s32 param_at = cursor + editor;
            s32 below_2 = ((u32)nm::view::EditorStateView(param_at).move_rating_0_u() < 2u) ? 1 : 0;
            if (below_2 == 0) {
                native::menu_play_sound_panned(0x404, 0x80);
                s32 page_w = nm::view::EditorStateView(editor).page();
                s32 p_at = nm::view::EditorPageView(page_w).cursor() + editor;
                nm::view::EditorStateView(p_at).move_rating_0_u() = (u8)((s32)nm::view::EditorStateView(p_at).move_rating_0_u() - 1);
                s32 points_left = sum_points_left();

                s32 page_r = nm::view::EditorStateView(editor).page();
                s32 cur_r = nm::view::EditorPageView(page_r).cursor();
                s32 p_at_r = cur_r + editor;
                u8 p_val = nm::view::EditorStateView(p_at_r).move_rating_0_u();
                native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)kAddrTextPctD, (s32)p_val, 0);

                s32 page_pos = nm::view::EditorStateView(editor).page();
                s32 col_x = col0 ? 0x64 : 0x104;
                s32 cur_pos = nm::view::EditorPageView(page_pos).cursor();
                s32 row_idx = col0 ? cur_pos : (cur_pos - 5);
                refresh_param_widgets(cur_pos + 0xA, col_x, row_idx, points_left);
            }
        }

        u16 repeating_2 = nm::view::EditorStateView(editor).repeating();
        if ((repeating_2 & 8u) != 0u) {
            s32 page = nm::view::EditorStateView(editor).page();
            s32 cursor = nm::view::EditorPageView(page).cursor();
            bool col0 = (cursor < 5);
            s32 points_left = sum_points_left();
            if (points_left > 0) {
                s32 page_v = nm::view::EditorStateView(editor).page();
                s32 cur_v = nm::view::EditorPageView(page_v).cursor();
                u8 cur_param = nm::view::EditorStateView(cur_v + editor).move_rating_0_u();
                s32 below_5 = ((u32)cur_param < 5u) ? 1 : 0;
                if (below_5 != 0) {
                    native::menu_play_sound_panned(0x404, 0x80);
                    s32 page_w = nm::view::EditorStateView(editor).page();
                    s32 p_at = nm::view::EditorPageView(page_w).cursor() + editor;
                    nm::view::EditorStateView(p_at).move_rating_0_u() = (u8)((s32)nm::view::EditorStateView(p_at).move_rating_0_u() + 1);

                    s32 page_r = nm::view::EditorStateView(editor).page();
                    s32 cur_r = nm::view::EditorPageView(page_r).cursor();
                    s32 p_at_r = cur_r + editor;
                    u8 p_val = nm::view::EditorStateView(p_at_r).move_rating_0_u();
                    native::eng_format_string_host(text_buf, sizeof(text_buf), (s32)kAddrTextPctD, (s32)p_val, 0);

                    s32 page_pos = nm::view::EditorStateView(editor).page();
                    s32 col_x = col0 ? 0x64 : 0x104;
                    s32 cur_pos = nm::view::EditorPageView(page_pos).cursor();
                    s32 row_idx = col0 ? cur_pos : (cur_pos - 5);
                    refresh_param_widgets(cur_pos + 0xA, col_x, row_idx, points_left - 1);
                }
            }
        }
    }

    // D-pad: move within a column (wrapping) or across to the other column.
    s32 page_19 = nm::view::EditorStateView(editor).page();
    u16 repeating_3 = nm::view::EditorStateView(editor).repeating();
    s32 old_cursor = nm::view::EditorPageView(page_19).cursor();
    if ((repeating_3 & 0x400u) != 0u) {
        nm::view::EditorPageView(page_19).cursor() = old_cursor + 1;
        s32 page_20 = nm::view::EditorStateView(editor).page();
        s32 c = nm::view::EditorPageView(page_20).cursor();
        streak_dir = 2;
        if (c == ((c / 5) * 5)) {
            nm::view::EditorPageView(page_20).cursor() = c - 5;
        }
    }

    u16 repeating_4 = nm::view::EditorStateView(editor).repeating();
    if ((repeating_4 & 0x800u) != 0u) {
        s32 page_21 = nm::view::EditorStateView(editor).page();
        nm::view::EditorPageView(page_21).cursor() = nm::view::EditorPageView(page_21).cursor() - 1;
        s32 page_22 = nm::view::EditorStateView(editor).page();
        s32 c = nm::view::EditorPageView(page_22).cursor();
        s32 c_plus_5 = c + 5;
        if (((c_plus_5 / 5) * 5) == (c_plus_5 - 4)) {
            nm::view::EditorPageView(page_22).cursor() = c_plus_5;
        }
        streak_dir = 0;
    }

    u16 repeating_5 = nm::view::EditorStateView(editor).repeating();
    if ((repeating_5 & 0x200u) != 0u) {
        s32 page_23 = nm::view::EditorStateView(editor).page();
        nm::view::EditorPageView(page_23).cursor() = nm::view::EditorPageView(page_23).cursor() - 5;
        s32 page_24 = nm::view::EditorStateView(editor).page();
        s32 c = nm::view::EditorPageView(page_24).cursor();
        if (c < 0) {
            nm::view::EditorPageView(page_24).cursor() = c + 0xA;
        }
    }

    u16 repeating_6 = nm::view::EditorStateView(editor).repeating();
    if ((repeating_6 & 0x100u) != 0u) {
        s32 page_25 = nm::view::EditorStateView(editor).page();
        nm::view::EditorPageView(page_25).cursor() = nm::view::EditorPageView(page_25).cursor() + 5;
        s32 page_26 = nm::view::EditorStateView(editor).page();
        s32 max_items = nm::parameter_points_left();
        s32 c = nm::view::EditorPageView(page_26).cursor();
        if (c >= max_items) {
            nm::view::EditorPageView(page_26).cursor() = c - 0xA;
        }
    }

    // Cursor moved: glide the highlight there and spawn streaks around it.
    s32 page_27 = nm::view::EditorStateView(editor).page();
    s32 new_cursor = nm::view::EditorPageView(page_27).cursor();
    if (new_cursor != old_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        s32 page_28 = nm::view::EditorStateView(editor).page();
        s32 col = nm::view::EditorPageView(page_28).cursor() / 5;
        f32 cursor_x = (f32)((col * 0xA0) + 0x64);

        s32 page_29 = nm::view::EditorStateView(editor).page();
        s32 c24 = nm::view::EditorPageView(page_29).cursor();
        s32 cy_i = ((c24 % 5) * 0xD) + 0x6E;
        f32 cursor_y = (f32)cy_i;
        native::gwm_widget_glide_to(0, 0xA, 2, cursor_x, cursor_y, 0);

        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(cursor_x), LIFT_TRUNC_W_S(cursor_y) - 5, 0, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(cursor_x), LIFT_TRUNC_W_S(cursor_y) + 5, 0, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(cursor_x) - 5, LIFT_TRUNC_W_S(cursor_y), 1, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(cursor_x) + 5, LIFT_TRUNC_W_S(cursor_y), 1, streak_dir);

        nm::appearance_marker_stale() = 1u;
    }

    // L / R: jump to the neighbouring editor pages.
    u16 repeating_7 = nm::view::EditorStateView(editor).repeating();
    s32 rep_bit4 = (s32)(repeating_7 & 0x10u);
    if (rep_bit4 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        s32 next_page = editor + 0xD4;
        nm::view::EditorStateView(editor).page() = next_page;
        return;
    }

    s32 rep_bit5 = (s32)(repeating_7 & 0x20u);
    if (rep_bit5 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        s32 next_page = editor + 0xAC;
        nm::view::EditorStateView(editor).page() = next_page;
        return;
    }

    // B: leave the page (directly for edit kind 7, otherwise via a question).
    u16 pressed_2 = nm::view::EditorStateView(editor).pressed();
    s32 pressed_a = (s32)(pressed_2 & 0x8000u);
    s32 pressed_b = (s32)(pressed_2 & 0x4000u);
    if (pressed_a == 0 && pressed_b != 0) {
        native::menu_play_sound_panned(0x403, 0x80);
        if (nm::view::EditorStateView(editor).edit_kind() == 7) {
            s32 idx = 0;
            do {
                native::gwm_menu_widget_command(0, idx + 0x17, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, idx + 0x1D, 0xF, 5, 0, 0);
                idx += 1;
                s32 again = (idx < 6) ? 1 : 0;
            } while (idx < 6);

            native::gwm_menu_widget_command(0, 0x23, 0xF, 5, 0, 3);
            native::gwm_menu_widget_command(0, 0x2D, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x2E, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x2B, 0x12, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x33, 0x12, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x4A, 0x12, 5, 0, 0);

            s32 page_30 = nm::view::EditorStateView(editor).page();
            nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
            s32 back_page = nm::view::EditorPageView(page_30).back_page();
            nm::view::EditorStateView(editor).page() = back_page;
        } else {
            nm::reset_choice() = 3u;
        }
        return;
    }

    // Marker line from the cursor row to its body part; hidden while easing or if unmapped.
    s32 page_31 = nm::view::EditorStateView(editor).page();
    s32 cur_31 = nm::view::EditorPageView(page_31).cursor();
    u32 bone_entry = nm::addr::parameter_row_bones + (u32)(cur_31 * 8);
    s32 bone_id = *P<s32>(bone_entry);

    bool hide_marker = (bone_id == -1);
    if (!hide_marker) {
        s32 ease = nm::line_ease_frames();
        if (ease > 0) {
            hide_marker = true;
        }
    }

    if (hide_marker) {
        native::gwm_menu_widget_command(1, 0x19, 0, 0x80, 0, 0);
        s32 ease_2 = nm::line_ease_frames();
        s32 ease_next = ease_2 - 1;
        if (ease_2 > 0) {
            nm::line_ease_frames() = ease_next;
        }
    } else {
        u8 stale = nm::appearance_marker_stale();
        if (stale != 0u) {
            s32 alternate = nm::view::PairWordView(bone_entry).second();
            native::pmc_bone_screen_position(bone_id, alternate, P<f32>(nm::addr::parameter_marker_screen_x), P<f32>(nm::addr::parameter_marker_screen_y));
            nm::appearance_marker_stale() = 0u;
        }

        s32 path_pts[6];
        s32 page_32 = nm::view::EditorStateView(editor).page();
        s32 cur_32 = nm::view::EditorPageView(page_32).cursor();
        if (cur_32 < 5) {
            path_pts[0] = 0x6E;
            s32 page_33 = nm::view::EditorStateView(editor).page();
            f32 my = nm::parameter_marker_screen_y();
            s32 cur_33 = nm::view::EditorPageView(page_33).cursor();
            path_pts[4] = LIFT_TRUNC_W_S(nm::parameter_marker_screen_x());
            path_pts[5] = LIFT_TRUNC_W_S(my);
            path_pts[1] = (cur_33 * 0xD) + 0x6E;
        } else {
            f32 mx = nm::parameter_marker_screen_x();
            f32 my = nm::parameter_marker_screen_y();
            path_pts[4] = 0xFA;
            path_pts[0] = LIFT_TRUNC_W_S(mx);
            path_pts[1] = LIFT_TRUNC_W_S(my);
            s32 page_34 = nm::view::EditorStateView(editor).page();
            s32 cur_minus_5 = nm::view::EditorPageView(page_34).cursor() - 5;
            path_pts[5] = (cur_minus_5 * 0xD) + 0x6E;
        }

        s32 x_sum = path_pts[0] + path_pts[4];
        path_pts[2] = (s32)(x_sum + (s32)((u32)x_sum >> 0x1F)) >> 1;
        path_pts[3] = path_pts[1];
        gld_make_path_widget_host(1, 0x19, 3, path_pts, path_cols, 1, -1, -1);
        native::gwm_menu_widget_command(1, 0x19, 0, 5, 0, 0);
    }
}

// func_800E67F0 (wrestler_state_27_taunt)
// State 27: taunting. Phase 0 picks the taunt (stick direction, apron, held weapon,
// special ready, or a victory taunt), phases 1 and 3 play it while allowing it to be
// interrupted by other actions, and later phases handle the victory pose and turn-around.
// A completed taunt can raise the crowd, feed the spirit meter and let a downed man rise.
void gld_wrestler_state_27_taunt(P<void> step) {
    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    P<void> target_record(nm::view::StepContextView(step).target_record());

    native::phys_mark_tag_man_apron_bits(his_record);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_times_4 = phase * 4;
    if ((u32)phase >= 9u) {
        return;
    }

    // Starts the follow-up half of a two-part taunt animation.
    auto start_taunt_second_anim = [&]() {
        s16 anim_file = nm::view::WrestlerView(his_record).anim_file();
        native::ama_start_animation(his_record, (s32)anim_file + 1, 1);
        u16 sc = nm::view::WrestlerView(his_record).state_counter();
        s32 new_sc = (s32)sc | 4;
        nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc;
    };

    switch (phase) {
    // Phase 0: choose which taunt to perform and start it.
    case 0: {
        auto finish_taunt_start = [&](s32 anim_file) {
            native::ama_start_animation(his_record, static_cast<u32>(anim_file), 3);
            s32 move_record = static_cast<s32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
            s32 move_flags = nm::view::MoveRecordView(move_record).flags();
            if ((move_flags & 0x01000000) == 0) {
                u16 sc = nm::view::WrestlerView(his_record).state_counter();
                nm::view::WrestlerView(his_record).state_counter() = (u16)((s32)sc | 4);
            }
            u16 mv = nm::view::WrestlerView(his_record).move_variant();
            s32 ph = nm::view::WrestlerView(his_record).phase();
            nm::view::WrestlerView(his_record).move_variant() = 0u;
            s32 next_ph = ph + 1;
            nm::view::WrestlerView(his_record).flight_frames() = mv;
            nm::view::WrestlerView(his_record).phase() = next_ph;
        };

        u16 flags_8c = nm::view::WrestlerView(his_record).flags_8c();
        s32 new_flags_8c = (s32)flags_8c & 0xFF7F;
        s32 f5_bit0 = (s32)nm::view::WrestlerView(his_record).state_byte_f5() & 1;
        nm::view::WrestlerView(his_record).flags_8c() = (u16)new_flags_8c;
        if (f5_bit0 != 0) {
            s32 file_4 = native::ctrl_dpad_vertical_code((s32)nm::view::StepContextView(step).controls_held()) + 0x329E;
            finish_taunt_start(file_4);
            break;
        }

        f32 x = static_cast<f32>(static_cast<s32>(nm::step_stick_x()));
        f32 z = static_cast<f32>(static_cast<s32>(nm::step_stick_y()));
        s32 vec_angle = native::math_angle_of_vector(x, z);

        s32 slot_x4 = nm::view::StepContextView(step).slot() * 4;
        *P<s32>(nm::addr::taunt_turn_angles + (u32)slot_x4) = vec_angle;

        s32 slot2_x4 = nm::view::StepContextView(step).slot() * 4;
        s32 stored_angle = *P<s32>(nm::addr::taunt_turn_angles + (u32)slot2_x4);
        s32 angle_quad = native::math_angle_quadrant(stored_angle);

        s32 fade_bit6 = (s32)nm::match_fade_flags() & 0x40;
        if (fade_bit6 != 0) {
            native::cfg_release_held_object(his_record, 0);
            u8 mf = nm::match_fade_flags();
            nm::view::WrestlerView(his_record).phase() = 4;
            s32 new_mf = (s32)mf | 0x20;
            nm::match_fade_flags() = (u8)new_mf;
            break;
        }

        s32 held_bit0 = (s32)nm::view::WrestlerView(his_record).held_flags() & 1;
        if (held_bit0 != 0) {
            if (native::gea_update_spirit_meter(his_record, 5) != 0) {
                u16 sc = nm::view::WrestlerView(his_record).state_counter();
                s32 new_sc = (s32)sc | 3;
                nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc;
                native::misc_add_file_down_time_to_lying_target((s32)step.a);
            }
            native::wrs_set_current_move(his_record, 0x69);
            s32 wpn_anim = native::pmc_held_weapon_kind(P<void>((u32)his_record)) + 0x30DE;
            native::ama_start_animation(his_record, wpn_anim, 3);
            u16 sc2 = nm::view::WrestlerView(his_record).state_counter();
            nm::view::WrestlerView(his_record).move_variant() = 0u;
            nm::view::WrestlerView(his_record).flight_frames() = 0u;
            nm::view::WrestlerView(his_record).phase() = 1;
            s32 new_sc2 = (s32)sc2 | 0x24;
            nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc2;
            break;
        }

        u16 area_bits = nm::view::WrestlerView(his_record).area_bits();
        if ((area_bits & 2u) == 0u) {
            if (angle_quad == 2) {
                nm::view::WrestlerView(his_record).phase() = 7;
                break;
            }
        } else {
        }

        if (native::gea_update_spirit_meter(his_record, 5) != 0) {
            u16 sc3 = nm::view::WrestlerView(his_record).state_counter();
            u16 ab2 = nm::view::WrestlerView(his_record).area_bits();
            s32 new_sc3 = (s32)sc3 | 3;
            s32 ab2_bit1 = (s32)ab2 & 2;
            nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc3;
            s32 anim_file;
            if (ab2_bit1 != 0) {
                s32 sl = nm::view::StepContextView(step).slot();
                native::gameplay_wrestler_set_move(his_record, sl, 0xEA);
                anim_file = nm_arg<s32>(native::movex_anim(his_record, 0));
            } else {
                s32 sl = nm::view::StepContextView(step).slot();
                native::gameplay_wrestler_set_move(his_record, sl, 0xE6);
                anim_file = native::movex_anim(his_record, 0);
                u16 sc4 = nm::view::WrestlerView(his_record).state_counter();
                s32 new_sc4 = (s32)sc4 | 0x10;
                nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc4;
            }
            native::misc_add_file_down_time_to_lying_target((s32)step.a);
            nm::view::WrestlerView(target_record).recovery_level() = 0;
            finish_taunt_start(anim_file);
            break;
        }

        s32 move_entry;
        if (((s32)nm::view::WrestlerView(his_record).meter_flags() & 4) != 0) {
            s32 ab3_bit1 = (s32)nm::view::WrestlerView(his_record).area_bits() & 2;
            move_entry = 0xEA;
            if (ab3_bit1 == 0) {
                u16 sc5 = nm::view::WrestlerView(his_record).state_counter();
                move_entry = 0xE6;
                s32 new_sc5 = (s32)sc5 | 0x10;
                nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc5;
            }
        } else {
            if (((s32)nm::view::WrestlerView(his_record).area_bits() & 2) != 0) {
                move_entry = 0xEA;
            } else if (angle_quad != 1) {
                move_entry = (angle_quad == 3) ? 0xE4 : 0xE3;
            } else {
                move_entry = 0xE5;
            }
        }

        s32 slot_5 = nm::view::StepContextView(step).slot();
        native::gameplay_wrestler_set_move(his_record, slot_5, move_entry);
        s32 file_4 = native::movex_anim(his_record, 0);

        s32 ab5_bit1 = (s32)nm::view::WrestlerView(his_record).area_bits() & 2;
        if (ab5_bit1 == 0) {
            P<void> other_rec(nm::view::StepContextView(step).other_record_1());
            s16 his_slot = nm::view::WrestlerView(his_record).slot();
            s16 other_slot = nm::view::WrestlerView(other_rec).slot();
            if (his_slot != other_slot) {
                u8 ocf = nm::view::WrestlerView(other_rec).control_flags();
                s32 ocf_bit0 = (s32)ocf & 1;
                if (ocf_bit0 == 0) {
                    s32 ostate = nm::view::WrestlerView(other_rec).state();
                    if (ostate == 0x1B) {
                        s16 oframe = nm::view::WrestlerView(other_rec).anim_frame();
                        s32 below_10 = (oframe < 0xA) ? 1 : 0;
                        if (below_10 != 0) {
                            s16 omove = nm::view::WrestlerView(other_rec).move_index();
                            if (omove == move_entry) {
                                s32 partner_slot = nm::view::WrestlerView(his_record).partner_slot_c();
                                native::gameplay_wrestler_set_move(his_record, partner_slot, move_entry);
                                file_4 = nm_arg<s32>(native::movex_anim(his_record, 0));
                            }
                        }
                    }
                }
            }
        }
        finish_taunt_start(file_4);
        break;
    }

    // Phase 1: taunt playing; may copy the opponent's taunt, be cancelled, or finish.
    case 1: {
        if (((s32)nm::view::WrestlerView(his_record).area_bits() & 2) != 0) {
            u16 f8a = nm::view::WrestlerView(his_record).flags_8a();
            s32 new_f8a = (s32)f8a | 0x800;
            nm::view::WrestlerView(his_record).flags_8a() = (u16)new_f8a;
        } else {
            s32 tcf_bit0 = (s32)nm::view::WrestlerView(target_record).control_flags() & 1;
            if (tcf_bit0 == 0) {
                s32 f5_bit0 = (s32)nm::view::WrestlerView(his_record).state_byte_f5() & 1;
                if (f5_bit0 == 0) {
                    s32 sc_mask = (s32)nm::view::WrestlerView(his_record).state_counter() & 0x29;
                    if (sc_mask == 0) {
                        s32 af_below_7 = (nm::view::WrestlerView(his_record).anim_frame() < 7) ? 1 : 0;
                        if (af_below_7 != 0) {
                            s32 taunt_in = nm::view::StepContextView(step).taunt_input();
                            if (taunt_in != 0) {
                                f32 x = static_cast<f32>(static_cast<s32>(nm::step_stick_x()));
                                f32 z = static_cast<f32>(static_cast<s32>(nm::step_stick_y()));
                                s32 vec_angle = native::math_angle_of_vector(x, z);

                                s32 slot_x4 = nm::view::StepContextView(step).slot() * 4;
                                s32 prev_angle = *P<s32>(nm::addr::taunt_turn_angles + (u32)slot_x4);
                                s32 diff = native::math_angle_difference(prev_angle, vec_angle);
                                s32 mag = native::math_iabs(diff);
                                s32 mag_below = (mag < 0x601) ? 1 : 0;
                                if (mag_below == 0) {
                                    s32 tmf_bit2 = (s32)nm::view::WrestlerView(target_record).meter_flags() & 4;
                                    s32 steal_entry = 0xE6;
                                    if (tmf_bit2 == 0) {
                                        s32 r = native::math_random_0_to_999() & 3;
                                        if (r == 3) {
                                            r = 4;
                                        }
                                        steal_entry = r + 0xE3;
                                    }
                                    s16 tslot = nm::view::WrestlerView(target_record).slot();
                                    native::gameplay_wrestler_set_move(his_record, (s32)tslot, steal_entry);
                                    s32 anim_file = native::movex_anim(his_record, 0);
                                    native::ama_start_animation(his_record, static_cast<u32>(anim_file), 3);

                                    u16 sc8 = nm::view::WrestlerView(his_record).state_counter();
                                    s32 mr2 = static_cast<s32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
                                    u32 sc_base = ((u32)sc8 | 1u) & 0xFFFBu;
                                    nm::view::WrestlerView(his_record).state_counter() = (u16)sc_base;
                                    s32 mf2 = nm::view::MoveRecordView(mr2).flags();
                                    if ((mf2 & 0x01000000) == 0) {
                                        nm::view::WrestlerView(his_record).state_counter() = (u16)(sc_base | 4u);
                                    }
                                    u16 mv2 = nm::view::WrestlerView(his_record).move_variant();
                                    nm::view::WrestlerView(his_record).move_variant() = 0u;
                                    nm::view::WrestlerView(his_record).flight_frames() = mv2;
                                }
                            }
                        }
                    }
                }
            }
        }

        if (native::ssd_try_c_down_run((s32)step.a) != 0 ||
            native::gea_try_r_button_action((s32)step.a) != 0) {
            native::phys_snap_to_rope_line_if_marked(his_record);
            break;
        }
        if (native::sls_try_a_button_action((s32)step.a) != 0) {
            break;
        }
        if (native::glc_try_b_strike((s32)step.a) != 0 ||
            native::gwm_try_l_button_action((s32)step.a) != 0 ||
            native::gce_try_c_left_action((s32)step.a) != 0) {
            native::phys_snap_to_rope_line_if_marked(his_record);
            break;
        }

        s32 f5_bit0_3 = (s32)nm::view::WrestlerView(his_record).state_byte_f5() & 1;
        if (f5_bit0_3 != 0 && native::awa_try_taunt((s32)step.a) != 0) {
            break;
        }

        s32 softness = 0x40800000;
        native::wh_find_touching_wrestler(his_record, 0x40800000);
        s32 ab7_bit1 = (s32)nm::view::WrestlerView(his_record).area_bits() & 2;
        if (ab7_bit1 != 0) {
            softness = 0x3F800000;
        }
        native::eng_push_out_of_walls(his_record, softness, 0, 0xFFFFE);

        if (((s32)nm::view::WrestlerView(his_record).state_counter() & 4) != 0) {
            u8 ap = nm::view::WrestlerView(his_record).anim_param();
            f64 d_0p9 = nm::f64_0p9_2();
            s16 af2 = nm::view::WrestlerView(his_record).anim_frame();
            if (((f64)(s32)ap * d_0p9) <= (f64)af2) {
                nm::view::WrestlerView(his_record).move_variant() = static_cast<u16>(nm::view::WrestlerView(his_record).flight_frames());
            }
        }

        s16 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (frames_left <= 0) {
            native::wrs_finish_animation_file(his_record);
            s32 sc_bit2 = (s32)nm::view::WrestlerView(his_record).state_counter() & 4;
            if (sc_bit2 == 0) {
                s16 af = nm::view::WrestlerView(his_record).anim_file();
                native::ama_start_animation(his_record, (s32)af + 1, 1);
                u16 sc11 = nm::view::WrestlerView(his_record).state_counter();
                s32 new_sc11 = (s32)sc11 | 0xC;
                nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc11;
            } else {
                u16 f8c2 = nm::view::WrestlerView(his_record).flags_8c();
                u16 ab8 = nm::view::WrestlerView(his_record).area_bits();
                s32 ab8_mask = (s32)ab8 & 0x3C4;
                nm::view::WrestlerView(his_record).flags_8c() = (u16)((s32)f8c2 | 0x80);

                bool award_spirit = (ab8_mask == 0);
                if (!award_spirit) {
                    u16 tab = nm::view::WrestlerView(target_record).area_bits();
                    s32 tab_low2 = (s32)tab & 3;
                    award_spirit = (tab_low2 == 0);
                }

                bool check_rise = true;
                if (award_spirit) {
                    s32 f5_bit0_4 = (s32)nm::view::WrestlerView(his_record).state_byte_f5() & 1;
                    if (f5_bit0_4 == 0) {
                        native::wh_copy_move_to_other(his_record, his_record);
                        native::crowd_move(his_record, (s32)target_record.a, his_record);
                    } else {
                        check_rise = false;
                    }
                }

                if (check_rise) {
                    s32 f5_bit0_5 = (s32)nm::view::WrestlerView(his_record).state_byte_f5() & 1;
                    if (f5_bit0_5 == 0) {
                        s32 sc_bit4 = (s32)nm::view::WrestlerView(his_record).state_counter() & 0x10;
                        if (sc_bit4 == 0) {
                            native::core_maybe_let_lying_man_rise(his_record, (s32)target_record.a);
                        }
                    }
                }

                if (native::phys_snap_to_rope_line_if_marked(his_record) != 0) {
                    native::ama_set_wrestler_state(his_record, 1);
                    native::ama_start_animation(his_record, 0x2DE1, 2);
                } else {
                    native::wh_change_state(his_record, 1);
                }
            }
        }
        break;
    }

    // Phase 2: start the facing-away taunt (move 0xE7).
    case 2: {
        s32 slot_8 = nm::view::StepContextView(step).slot();
        native::gameplay_wrestler_set_move(his_record, slot_8, 0xE7);
        s32 file_2 = native::movex_anim(his_record, 0);
        native::ama_start_animation(his_record, file_2, 1);

        s32 mr3 = static_cast<s32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
        s32 mf3 = nm::view::MoveRecordView(mr3).flags();
        s32 mf3_bit24 = mf3 & 0x01000000;
        if (mf3_bit24 == 0) {
            u16 sc13 = nm::view::WrestlerView(his_record).state_counter();
            s32 new_sc13 = (s32)sc13 | 4;
            nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc13;
        }
        if (native::gea_update_spirit_meter(his_record, 5) != 0) {
            u16 sc14 = nm::view::WrestlerView(his_record).state_counter();
            s32 new_sc14 = (s32)sc14 | 3;
            nm::view::WrestlerView(his_record).state_counter() = (u16)new_sc14;
            native::misc_add_file_down_time_to_lying_target((s32)step.a);
        }
        u16 mv3 = nm::view::WrestlerView(his_record).move_variant();
        s32 ph3 = nm::view::WrestlerView(his_record).phase();
        nm::view::WrestlerView(his_record).move_variant() = 0u;
        s32 next_ph = ph3 + 1;
        nm::view::WrestlerView(his_record).flight_frames() = mv3;
        nm::view::WrestlerView(his_record).phase() = next_ph;
        break;
    }

    // Phase 3: play it; cancellable, ends in state 0x30.
    case 3: {
        bool cancelled = (native::ssd_try_c_down_run((s32)step.a) != 0);
        if (!cancelled) {
            u16 cp = nm::view::StepContextView(step).controls_pressed();
            s32 cp_bit4 = (s32)cp & 0x10;
            if (cp_bit4 != 0 && native::gea_try_r_button_action((s32)step.a) != 0) {
                cancelled = true;
            }
        }
        if (!cancelled &&
            native::sls_try_a_button_action((s32)step.a) == 0 &&
            native::glc_try_b_strike((s32)step.a) == 0 &&
            native::gwm_try_l_button_action((s32)step.a) == 0 &&
            native::gce_try_c_left_action((s32)step.a) == 0) {
            native::wh_find_touching_wrestler(his_record, 0x40800000);
            native::eng_push_out_of_walls(his_record, 0x40800000, 0, 0xFFFFE);

            if (((s32)nm::view::WrestlerView(his_record).state_counter() & 4) != 0) {
                u8 ap2 = nm::view::WrestlerView(his_record).anim_param();
                f64 d_0p9 = nm::f64_0p9_3();
                s16 af3 = nm::view::WrestlerView(his_record).anim_frame();
                if (((f64)(s32)ap2 * d_0p9) <= (f64)af3) {
                    nm::view::WrestlerView(his_record).move_variant() = static_cast<u16>(nm::view::WrestlerView(his_record).flight_frames());
                }
            }

            s16 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
            if (frames_left <= 0) {
                native::wrs_finish_animation_file(his_record);
                s32 sc_bit2 = (s32)nm::view::WrestlerView(his_record).state_counter() & 4;
                if (sc_bit2 != 0) {
                    u16 f8c3 = nm::view::WrestlerView(his_record).flags_8c();
                    u16 ab9 = nm::view::WrestlerView(his_record).area_bits();
                    s32 new_f8c3 = (s32)f8c3 | 0x80;
                    s32 ab9_mask = (s32)ab9 & 0x3C4;
                    nm::view::WrestlerView(his_record).flags_8c() = (u16)new_f8c3;

                    bool award_spirit = (ab9_mask == 0);
                    if (!award_spirit) {
                        u16 tab2 = nm::view::WrestlerView(target_record).area_bits();
                        s32 tab2_low2 = (s32)tab2 & 3;
                        award_spirit = (tab2_low2 == 0);
                    }
                    if (award_spirit) {
                        native::wh_copy_move_to_other(his_record, his_record);
                        native::crowd_move(his_record, (s32)target_record.a, his_record);
                    }
                    native::core_maybe_let_lying_man_rise(his_record, (s32)target_record.a);
                    native::wh_change_state(his_record, 0x30);
                } else {
                    start_taunt_second_anim();
                }
            }
        }
        break;
    }

    // Phase 4: start the victory taunt (move 0xEB).
    case 4: {
        s16 slot_9 = nm::view::WrestlerView(his_record).slot();
        native::gameplay_wrestler_set_move(his_record, (s32)slot_9, 0xEB);
        s32 file_3 = native::movex_anim(his_record, 0);
        native::ama_start_animation(his_record, file_3, 3);

        s32 mr4 = static_cast<s32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
        s32 mf4 = nm::view::MoveRecordView(mr4).flags();
        if ((mf4 & 0x01000000) == 0) {
            u16 sc18 = nm::view::WrestlerView(his_record).state_counter();
            nm::view::WrestlerView(his_record).state_counter() = (u16)((s32)sc18 | 4);
        }
        s32 ph4 = nm::view::WrestlerView(his_record).phase();
        nm::view::WrestlerView(his_record).slide_steps() = 0u;
        s32 next_ph = ph4 + 1;
        nm::view::WrestlerView(his_record).phase() = next_ph;
        break;
    }

    // Phase 5: victory taunt playing; signals the scene when the winner reaches frame 30.
    case 5: {
        u16 ss = static_cast<u16>(nm::view::WrestlerView(his_record).slide_steps());
        s32 ss_next = (s32)ss + 1;
        nm::view::WrestlerView(his_record).slide_steps() = (u16)ss_next;
        s32 ss_signed = (s32)(s16)ss_next;
        if (ss_signed == 0x1E) {
            s16 sl10 = nm::view::WrestlerView(his_record).slot();
            s32 winner = nm::match_winner_slot();
            if ((s32)sl10 == winner) {
                s32 sw = nm::scene_word() | 4;
                nm::scene_word() = sw;
            }
        }

        native::wh_find_touching_wrestler(his_record, 0x40800000);
        native::eng_push_out_of_walls(his_record, 0x40800000, 0, 0xFFFFE);

        s16 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (frames_left <= 0) {
            native::wrs_finish_animation_file(his_record);
            s32 sc_bit2 = (s32)nm::view::WrestlerView(his_record).state_counter() & 4;
            if (sc_bit2 != 0) {
                u8 ap3 = nm::view::WrestlerView(his_record).anim_param();
                u32 wait_steps = ((s32)ap3 < 0xB5) ? (u32)(0xC3 - (s32)ap3) : 0xFu;
                s16 sl11 = nm::view::WrestlerView(his_record).slot();
                s32 winner = nm::match_winner_slot();
                nm::view::WrestlerView(his_record).slide_steps() = (u16)wait_steps;
                if ((s32)sl11 == winner) {
                    s32 sw = nm::scene_word() | 4;
                    nm::scene_word() = sw;
                }
                s32 mv_file = native::cfg_pick_movement_file((s32)step.a, 7, 0);
                native::ama_start_animation(his_record, mv_file, 3);
                s32 ph5 = nm::view::WrestlerView(his_record).phase();
                s32 next_ph = ph5 + 1;
                nm::view::WrestlerView(his_record).phase() = next_ph;
            } else {
                start_taunt_second_anim();
            }
        }
        break;
    }

    // Phase 6: hold after the victory taunt, then let the scene move on.
    case 6: {
        u16 ss2 = static_cast<u16>(nm::view::WrestlerView(his_record).slide_steps());
        s32 ss_dec = (s32)ss2 - 1;
        nm::view::WrestlerView(his_record).slide_steps() = (u16)ss_dec;
        if ((u16)ss_dec == 0u) {
            s16 sl12 = nm::view::WrestlerView(his_record).slot();
            if ((s32)sl12 == nm::match_winner_slot()) {
                s32 sw = nm::scene_word();
                s32 new_sw = sw | 1;
                if ((sw & 0x100) != 0) {
                    u8 mf2 = nm::match_fade_flags();
                    nm::scene_word() = new_sw;
                    nm::match_fade_flags() = (u8)((s32)mf2 & 0xDF);
                }
            }
        }
        s16 ss3 = nm::view::WrestlerView(his_record).slide_steps();
        if (ss3 < -0x1D) {
            nm::view::WrestlerView(his_record).slide_steps() = (u16)-0x1E;
        }
        break;
    }

    // Phase 7: start the turn-around animation.
    case 7: {
        u16 f80 = nm::view::WrestlerView(his_record).flags_80();
        s32 new_f80 = (s32)f80 | 1;
        nm::view::WrestlerView(his_record).flags_80() = (u16)new_f80;
        native::ama_start_animation(his_record, 0x2F88, 3);
        s32 ph6 = nm::view::WrestlerView(his_record).phase();
        s32 next_ph = ph6 + 1;
        nm::view::WrestlerView(his_record).phase() = next_ph;
        break;
    }

    // Phase 8: finish turning, then go to phase 2.
    case 8: {
        u16 f80_2 = nm::view::WrestlerView(his_record).flags_80();
        s32 new_f80_2 = (s32)f80_2 | 1;
        nm::view::WrestlerView(his_record).flags_80() = (u16)new_f80_2;
        native::wh_find_touching_wrestler(his_record, 0x40800000);
        native::eng_push_out_of_walls(his_record, 0x40800000, 0, 0xFFFFE);
        s16 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (frames_left <= 0) {
            native::wrs_finish_animation_file(his_record);
            nm::view::WrestlerView(his_record).phase() = 2;
        }
        break;
    }
    }
}

// func_8012878C (stage_move_preview)
// Sets up the move preview for a moveset slot: places up to three preview wrestlers with
// positions, facings and starting animations that suit the slot (standing pair, behind,
// corner, apron, running, three-man and so on), stores the move entry being previewed and
// shows its rating. Moves with no animation use the generic category preview instead.
void gld_stage_move_preview_host(s32 editor, u32 slot, const u8* move) {
    auto move_be16 = [&](u32 off) -> u16 {
        return static_cast<u16>((static_cast<u32>(move[off]) << 8) | static_cast<u32>(move[off + 1u]));
    };

    if (static_cast<s16>(move_be16(6u)) == -1) {
        s32 category = nm::move_category();
        s32 sub = nm::move_subcategory();
        s32 extra = nm::move_slots_chosen_slot();
        native::gla_set_up_move_preview(category, sub, extra, editor);
        return;
    }

    nm::move_preview_fixed_staging() = 0;
    s32 actor_count = 0;

    // Places one active wrestler and parks the other two (animation 0x3089).
    auto place_single_actor = [&](s32 mode, f32 x, f32 z, s32 facing, s32 anim) {
        native::menu_place_preview_actor(editor, 0, mode, x, 90.0f, z, facing, anim);
        native::menu_place_preview_actor(editor, 1, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 1;
    };

    // Stage the wrestlers for this slot group.
    switch (slot) {
    case 0x0:
    case 0x1:
    case 0x2:
    case 0x3:
    case 0x4:
    case 0x5:
    case 0x6:
    case 0x7:
    case 0x8:
    case 0x9:
    case 0xA:
    case 0xB:
    case 0xC:
    case 0xD:
    case 0xE:
    case 0xF:
    case 0x10: {
        u16 kind = move_be16(2u);
        bool fixed_stage = false;
        f32 p1_x = 0.0f;
        f32 p1_z = 0.0f;
        s32 p1_facing = 0;
        if ((kind & 0x80u) != 0u) {
            if ((kind & 0x400u) != 0u) {
                native::menu_place_preview_actor(editor, 0, 1, -63.25f, 90.0f, 0.0f, -0x400, 0x2E81);
                p1_x = -136.75f;
                p1_facing = 0x400;
            } else {
                native::menu_place_preview_actor(editor, 0, 1, -136.75f, 90.0f, 0.0f, 0x400, 0x2E81);
                p1_x = -63.25f;
                p1_facing = -0x400;
            }
            p1_z = 0.0f;
            fixed_stage = true;
        } else if ((kind & 0x100u) != 0u) {
            if ((kind & 0x400u) != 0u) {
                native::menu_place_preview_actor(editor, 0, 1, -44.01426f, 90.0f, -44.01426f, -0x600, 0x2E81);
                p1_x = -95.98574f;
                p1_facing = 0x200;
            } else {
                native::menu_place_preview_actor(editor, 0, 1, -95.98574f, 90.0f, -95.98574f, 0x200, 0x2E81);
                p1_x = -44.01426f;
                p1_facing = -0x600;
            }
            p1_z = p1_x;
            fixed_stage = true;
        }

        if (fixed_stage) {
            native::menu_place_preview_actor(editor, 1, 1, p1_x, 90.0f, p1_z, p1_facing, 0x2E82);
            native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
            nm::move_preview_fixed_staging() = 1;
        } else {
            native::menu_place_preview_actor(editor, 0, 1, -36.75f, 90.0f, 0.0f, 0x400, 0x2E81);
            native::menu_place_preview_actor(editor, 1, 1, 36.75f, 90.0f, 0.0f, -0x400, 0x2E82);
            native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
            nm::move_preview_fixed_staging() = 0;
        }
        actor_count = 2;
        break;
    }

    case 0x11:
    case 0x12:
    case 0x13:
    case 0x14:
    case 0x15:
    case 0x16:
    case 0x17:
    case 0x18:
    case 0x19:
        native::menu_place_preview_actor(editor, 0, 1, -26.75f, 90.0f, 0.0f, 0x400, 0x2E85);
        native::menu_place_preview_actor(editor, 1, 1, 26.75f, 90.0f, 0.0f, 0x400, 0x2E86);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x1A:
    case 0x1B:
        native::menu_place_preview_actor(editor, 0, 1, 26.75f, 90.0f, 0.0f, 0x400, 0x2E86);
        native::menu_place_preview_actor(editor, 1, 1, -26.75f, 90.0f, 0.0f, 0x400, 0x2E85);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x23:
        place_single_actor(1, 0.0f, 0.0f, 0x400, 0x2F8B);
        break;

    case 0x24:
    case 0x25:
    case 0x26:
    case 0x27:
    case 0x28: {
        u16 a0 = move_be16(6u);
        native::menu_place_preview_actor(editor, 0, 2, -50.25f, 90.0f, 0.0f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3322)));
        u16 a1 = move_be16(6u);
        native::menu_place_preview_actor(editor, 1, 2, 50.25f, 90.0f, 0.0f, -0x400, static_cast<u16>((s32)(s16)(a1 + 0x3323)));
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;
    }

    case 0x29: {
        u16 a0 = move_be16(6u);
        place_single_actor(1, 0.0f, 0.0f, 0x400, (s32)(s16)(a0 + 0x3322));
        break;
    }

    case 0x2A:
    case 0x2B:
    case 0x2C:
    case 0x2D:
    case 0x30:
    case 0x31:
    case 0x32:
    case 0x33:
    case 0x34: {
        u8 stand_kind = nm::view::EditorStateView(editor).stand_style();
        s32 anim = native::menu_preview_movement_file((s32)stand_kind);
        place_single_actor(1, -180.0f, 0.0f, 0x400, (s32)(s16)anim);
        break;
    }

    case 0x2E: {
        u16 kind = move_be16(2u);
        f32 p1_x;
        f32 p1_z;
        if ((kind & 0x20u) != 0u) {
            u16 a0 = move_be16(6u);
            native::menu_place_preview_actor(editor, 0, 2, -26.0f, 90.0f, 16.5f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3323)));
            p1_x = 26.0f;
            p1_z = -16.5f;
        } else if ((kind & 0x40u) != 0u) {
            u16 a0 = move_be16(6u);
            native::menu_place_preview_actor(editor, 0, 2, -26.0f, 90.0f, -16.5f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3323)));
            p1_x = 26.0f;
            p1_z = 16.5f;
        } else {
            u16 a0 = move_be16(6u);
            native::menu_place_preview_actor(editor, 0, 2, -50.0f, 90.0f, 0.0f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3323)));
            p1_x = 50.0f;
            p1_z = 0.0f;
        }
        u16 a1 = move_be16(6u);
        native::menu_place_preview_actor(editor, 1, 2, p1_x, 90.0f, p1_z, -0x400, static_cast<u16>((s32)(s16)(a1 + 0x3324)));
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;
    }

    case 0x2F: {
        u16 kind = move_be16(2u);
        f32 p1_x;
        f32 p1_z;
        if ((kind & 0x20u) != 0u) {
            u16 a0 = move_be16(6u);
            native::menu_place_preview_actor(editor, 0, 2, -26.0f, 90.0f, 16.5f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3323)));
            p1_x = 26.0f;
            p1_z = -16.5f;
        } else if ((kind & 0x40u) != 0u) {
            u16 a0 = move_be16(6u);
            native::menu_place_preview_actor(editor, 0, 2, -26.0f, 90.0f, -16.5f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3323)));
            p1_x = 26.0f;
            p1_z = 16.5f;
        } else {
            u16 a0 = move_be16(6u);
            native::menu_place_preview_actor(editor, 0, 2, -35.0f, 90.0f, 0.0f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3323)));
            p1_x = 35.0f;
            p1_z = 0.0f;
        }
        u16 a1 = move_be16(6u);
        native::menu_place_preview_actor(editor, 1, 2, p1_x, 90.0f, p1_z, 0x400, static_cast<u16>((s32)(s16)(a1 + 0x3324)));
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;
    }

    case 0x35:
    case 0x39:
        native::menu_place_preview_actor(editor, 0, 1, -65.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
        native::menu_place_preview_actor(editor, 1, 1, 65.0f, 90.0f, 0.0f, 0x400, 0x324D);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x36:
    case 0x3A:
        native::menu_place_preview_actor(editor, 0, 1, -65.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
        native::menu_place_preview_actor(editor, 1, 1, 65.0f, 90.0f, 0.0f, -0x400, 0x324E);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x37:
        native::menu_place_preview_actor(editor, 0, 1, -40.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
        native::menu_place_preview_actor(editor, 1, 1, 40.0f, 90.0f, 0.0f, 0x400, 0x2FAA);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x38:
        native::menu_place_preview_actor(editor, 0, 1, -65.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
        native::menu_place_preview_actor(editor, 1, 1, 65.0f, 90.0f, 0.0f, -0x400, 0x2FC3);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x3B:
    case 0x3D:
        native::menu_place_preview_actor(editor, 0, 1, -75.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
        native::menu_place_preview_actor(editor, 1, 1, 75.0f, 90.0f, 0.0f, -0x400, 0x324D);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x3C:
    case 0x3E:
        native::menu_place_preview_actor(editor, 0, 1, -75.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
        native::menu_place_preview_actor(editor, 1, 1, 75.0f, 90.0f, 0.0f, 0x400, 0x324E);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x43:
    case 0x44:
    case 0x48:
    case 0x49: {
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 140.0f, 140.0f, 0x200, (s32)(s16)anim);
        break;
    }

    case 0x45:
    case 0x46:
    case 0x4A: {
        s32 anim = native::menu_preview_movement_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 0.0f, 0.0f, 0x200, (s32)(s16)anim);
        break;
    }

    case 0x47: {
        s32 anim = native::menu_preview_movement_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 103.63374f, 103.63374f, 0x200, (s32)(s16)anim);
        break;
    }

    case 0x4B:
    case 0x4C:
    case 0x4D:
    case 0x4E:
    case 0x4F:
        native::menu_place_preview_actor(editor, 0, 1, 153.5f, 90.0f, 157.2f, 0x200, 0x2E89);
        native::menu_place_preview_actor(editor, 1, 1, 203.8f, 90.0f, 206.7f, -0x600, 0x2E8A);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x50:
    case 0x51:
    case 0x52:
    case 0x53:
    case 0x54:
        native::menu_place_preview_actor(editor, 0, 1, 178.0f, 90.0f, 178.5f, 0x200, 0x2E8D);
        native::menu_place_preview_actor(editor, 1, 1, 199.4f, 90.0f, 199.7f, 0x200, 0x2E8E);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x55: {
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        native::menu_place_preview_actor(editor, 0, 1, 165.0f, 90.0f, 165.0f, 0x200, static_cast<u16>((s32)(s16)anim));
        native::menu_place_preview_actor(editor, 1, 1, 230.0f, 90.0f, 230.0f, -0x600, 0x2F3C);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;
    }

    case 0x56: {
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        native::menu_place_preview_actor(editor, 0, 1, 165.0f, 90.0f, 165.0f, 0x200, static_cast<u16>((s32)(s16)anim));
        native::menu_place_preview_actor(editor, 1, 1, 222.0f, 90.0f, 222.0f, 0x200, 0x2F3C);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;
    }

    case 0x57:
    case 0x59:
    case 0x5A:
    case 0x5C: {
        bool alt = ((move_be16(2u) & 4u) != 0u);
        f32 pos = alt ? 222.0f : 230.0f;
        place_single_actor(1, pos, pos, alt ? 0x200 : -0x600, 0x2F3C);
        break;
    }

    case 0x58:
    case 0x5B: {
        bool alt = ((move_be16(2u) & 4u) != 0u);
        f32 px = alt ? 222.0f : 230.0f;
        f32 pz = alt ? -222.0f : -230.0f;
        place_single_actor(1, px, pz, alt ? 0x200 : -0x600, 0x2F3C);
        break;
    }

    case 0x5D: {
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 178.0f, 178.0f, 0x200, (s32)(s16)anim);
        break;
    }

    case 0x5E: {
        bool rev = ((move_be16(2u) & 2u) != 0u);
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 178.0f, 178.0f, rev ? -0x600 : 0x200, (s32)(s16)anim);
        break;
    }

    case 0x5F:
        place_single_actor(1, 230.0f, 230.0f, -0x600, 0x2F3C);
        break;

    case 0x60:
    case 0x61:
    case 0x62:
        native::menu_place_preview_actor(editor, 0, 1, 190.7f, 90.0f, 0.0f, 0x400, 0x2E91);
        native::menu_place_preview_actor(editor, 1, 1, 265.0f, 90.0f, 0.0f, -0x400, 0x2E92);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x63:
        native::menu_place_preview_actor(editor, 0, 1, 190.7f, 90.0f, 0.0f, 0x400, 0x2E96);
        native::menu_place_preview_actor(editor, 1, 1, 265.0f, 90.0f, 0.0f, -0x400, 0x2E95);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x64:
    case 0x65: {
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 200.0f, 0.0f, 0x400, (s32)(s16)anim);
        break;
    }

    case 0x66:
    case 0x67: {
        bool left = ((move_be16(2u) & 8u) != 0u);
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, left ? -145.0f : 35.0f, 0.0f, 0x400, (s32)(s16)anim);
        break;
    }

    case 0x68: {
        s32 anim = native::menu_preview_movement_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, -58.0f, 0.0f, 0x400, (s32)(s16)anim);
        break;
    }

    case 0x69: {
        s32 anim = native::menu_preview_movement_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 72.0f, 0.0f, 0x400, (s32)(s16)anim);
        break;
    }

    case 0x6A:
    case 0x6B:
    case 0x70:
    case 0x72:
    case 0x73:
    case 0x74:
    case 0x75:
    case 0x89:
        place_single_actor(1, 265.0f, 0.0f, -0x400, 0x2DE1);
        break;

    case 0x6C:
    case 0x6D:
    case 0x6E: {
        s8 fixed_val = ((move_be16(2u) & 0x180u) != 0u) ? 1 : 0;
        native::menu_place_preview_actor(editor, 0, 1, 265.0f, 90.0f, 0.0f, -0x400, 0x2E95);
        native::menu_place_preview_actor(editor, 1, 1, 190.7f, 90.0f, 0.0f, 0x400, 0x2E96);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        nm::move_preview_fixed_staging() = fixed_val;
        actor_count = 2;
        break;
    }

    case 0x6F:
        native::menu_place_preview_actor(editor, 0, 1, 265.0f, 90.0f, 0.0f, -0x400, 0x2E92);
        native::menu_place_preview_actor(editor, 1, 1, 190.7f, 90.0f, 0.0f, 0x400, 0x2E91);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    case 0x71:
        place_single_actor(1, 265.0f, 100.0f, 0x800, 0x2E44);
        break;

    case 0x77:
    case 0x78:
    case 0x79:
    case 0x7A:
    case 0x7B: {
        u16 a0 = move_be16(6u);
        native::menu_place_preview_actor(editor, 0, 2, -40.0f, 90.0f, 0.0f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3322)));
        u16 a1 = move_be16(6u);
        native::menu_place_preview_actor(editor, 1, 2, 40.0f, 90.0f, 0.0f, -0x400, static_cast<u16>((s32)(s16)(a1 + 0x3323)));
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;
    }

    case 0x7C:
    case 0x7D:
    case 0x7E:
    case 0x7F:
    case 0x81: {
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 0.0f, 0.0f, 0x800, (s32)(s16)anim);
        break;
    }

    case 0x82: {
        u16 a0 = move_be16(6u);
        place_single_actor(2, 0.0f, 0.0f, 0x800, (s32)(s16)(a0 + 0x3322));
        break;
    }

    case 0x80:
        place_single_actor(1, 0.0f, 0.0f, 0x800, 0x2F8B);
        break;

    case 0x83: {
        s32 anim0 = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        native::menu_place_preview_actor(editor, 0, 1, -40.0f, 90.0f, 50.0f, 0x555, static_cast<u16>((s32)(s16)anim0));
        s32 anim1 = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        native::menu_place_preview_actor(editor, 1, 1, -40.0f, 90.0f, -50.0f, 0x2AA, static_cast<u16>((s32)(s16)anim1));
        native::menu_place_preview_actor(editor, 2, 1, 40.0f, 90.0f, 0.0f, -0x400, 0x310C);
        actor_count = 3;
        break;
    }

    case 0x84: {
        s32 anim0 = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        native::menu_place_preview_actor(editor, 0, 1, -40.0f, 90.0f, 50.0f, 0x555, static_cast<u16>((s32)(s16)anim0));
        s32 anim1 = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        native::menu_place_preview_actor(editor, 1, 1, -40.0f, 90.0f, -50.0f, 0x2AA, static_cast<u16>((s32)(s16)anim1));
        native::menu_place_preview_actor(editor, 2, 1, 40.0f, 90.0f, 0.0f, 0x400, 0x310C);
        actor_count = 3;
        break;
    }

    case 0x85: {
        s32 anim0 = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        native::menu_place_preview_actor(editor, 0, 1, -80.0f, 90.0f, 0.0f, 0x400, static_cast<u16>((s32)(s16)anim0));
        s32 anim1 = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        native::menu_place_preview_actor(editor, 1, 1, 80.0f, 90.0f, 0.0f, -0x400, static_cast<u16>((s32)(s16)anim1));
        native::menu_place_preview_actor(editor, 2, 1, 0.0f, 90.0f, 0.0f, -0x400, 0x310C);
        actor_count = 3;
        break;
    }

    case 0x86: {
        u16 a0 = move_be16(6u);
        native::menu_place_preview_actor(editor, 0, 2, -50.0f, 90.0f, 50.0f, 0x555, static_cast<u16>((s32)(s16)(a0 + 0x331F)));
        u16 a1 = move_be16(6u);
        native::menu_place_preview_actor(editor, 1, 2, -50.0f, 90.0f, -50.0f, 0x2AA, static_cast<u16>((s32)(s16)(a1 + 0x3320)));
        u16 a2 = move_be16(6u);
        native::menu_place_preview_actor(editor, 2, 2, 50.0f, 90.0f, 0.0f, -0x400, static_cast<u16>((s32)(s16)(a2 + 0x3321)));
        actor_count = 3;
        break;
    }

    case 0x87:
        place_single_actor(1, 230.0f, 230.0f, -0x600, 0x2F3C);
        break;

    case 0x88:
        place_single_actor(1, 230.0f, -230.0f, -0x600, 0x2F3C);
        break;

    case 0x8A:
        native::menu_place_preview_actor(editor, 0, 1, 0.0f, 90.0f, 0.0f, 0x800, 0x316E);
        native::menu_place_preview_actor(editor, 1, 1, 0.0f, 90.0f, -5.0f, 0x800, 0x316D);
        native::menu_place_preview_actor(editor, 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        actor_count = 2;
        break;

    default: {
        s32 anim = native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single_actor(1, 0.0f, 0.0f, 0x400, (s32)(s16)anim);
        break;
    }
    }

    // Remember the slot and copy the move entry (0x4C bytes) for the preview to use.
    nm::preview_actor_count() = actor_count;
    nm::ref<u32>(nm::addr::move_preview_slot) = slot;

    for (u32 k = 0; k < 0x4Cu; ++k) {
        *P<u8>(nm::addr::move_preview_entry + k) = move[k];
    }

    // Find the move's slot record and show its rating, or clear it when there is no move.
    s32 i = 0;
    s16 move_id = nm::move_preview_move_id();
    u32 rec = nm::addr::move_slot_table;
    for (;;) {
        if (nm::view::MoveRecordView(rec).word_66() != move_id) {
            i += 1;
            rec += 0x68u;
            if (i < 0x8B) {
                continue;
            }
        }
        break;
    }

    if (move_id != 0) {
        s16 files[5];
        {
            const u32 entry = nm::addr::move_slot_table + static_cast<u32>(i * 0x68);
            u32 keep_zero = nm::view::MoveSlotRecordView(entry).slot_0();
            files[0] = static_cast<s16>(nm::view::MoveSlotRecordView(entry).slot_1());
            files[1] = static_cast<s16>(nm::view::MoveSlotRecordView(entry).slot_2());
            files[2] = static_cast<s16>(nm::view::MoveSlotRecordView(entry).slot_3());
            files[3] = static_cast<s16>(nm::view::MoveSlotRecordView(entry).slot_4());
            files[4] = 0;
            for (s32 fi = 0; fi < 5; ++fi) {
                if (files[fi] == 0) {
                    if (keep_zero == 0u) {
                        files[fi] = -1;
                    } else {
                        keep_zero = 0u;
                    }
                }
            }
            for (s32 fi = 1; fi < 5; ++fi) {
                if (files[fi] == 0) {
                    for (s32 fj = fi; fj > 0; --fj) {
                        files[fj] = files[fj - 1];
                    }
                    files[0] = 0;
                    break;
                }
            }
        }
        {
            s32 remaining = static_cast<s32>(*P<s16>((i * 2) + editor + 0x2F6));
            const P<void> out(nm::addr::preview_move_entry);
            for (s32 fi = 0; fi < 5; ++fi) {
                const s16 file_idx = files[fi];
                if (file_idx < 0) {
                    continue;
                }
                const u32 base = static_cast<u32>(native::qcs_load_page_text_file(static_cast<s32>(static_cast<s16>(file_idx + 0x4B79))));
                const s32 count = nm::view::DataTableHeaderView(base).count_byte();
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
                nm::view::MoveListEntryView(out).byte_0() = nm::view::PackedMoveBytesView(p).b0();
                nm::view::MoveListEntryView(out).kind() = static_cast<s16>((static_cast<u32>(nm::view::PackedMoveBytesView(p).b1()) << 8) | static_cast<u32>(nm::view::PackedMoveBytesView(p).b2()));
                nm::view::MoveListEntryView(out).word_4() = static_cast<s16>((static_cast<u32>(nm::view::PackedMoveBytesView(p).b3()) << 8) | static_cast<u32>(nm::view::PackedMoveBytesView(p).b4()));
                nm::view::MoveListEntryView(out).animation() = static_cast<s16>((static_cast<u32>(nm::view::PackedMoveBytesView(p).b5()) << 8) | static_cast<u32>(nm::view::PackedMoveBytesView(p).b6()));
                nm::view::MoveListEntryView(out).word_8() = static_cast<s16>((static_cast<u32>(nm::view::PackedMoveBytesView(p).b7()) << 8) | static_cast<u32>(nm::view::PackedMoveBytesView(p).b8()));
                const s16 word_a = static_cast<s16>((static_cast<u32>(nm::view::PackedMoveBytesView(p).b9()) << 8) | static_cast<u32>(nm::view::PackedMoveBytesView(p).b10()));
                nm::view::MoveListEntryView(out).word_a() = (word_a == -1) ? static_cast<s16>(0) : word_a;
                const u32 name_ptr = p + 0xBu;
                const s32 len = native::str_length(static_cast<s32>(name_ptr));
                native::mem_copy_memory(static_cast<s32>(name_ptr), static_cast<s32>((out + 0xC).a), len + 1);
                break;
            }
        }
        native::maf_show_move_rating(nm::addr::preview_move_entry, 3, 0);
    } else {
        native::mem_zero_bytes((s32)nm::addr::preview_move_entry, 0x4C);
        nm::ref<s16>(nm::addr::preview_idle_base) = -1;
        nm::preview_move_second_anim_base() = -1;
    }

    s32 ridx = 2;
    P<s16> reaction_p(nm::addr::preview_actor_reaction_state_2);
    do {
        *reaction_p = 0;
        ridx -= 1;
        reaction_p -= 2;
    } while (ridx >= 0);

    // Slots 0x24-0x28 and 0x77-0x7B: re-stage moves that start from a set spot or diagonal.
    if (((s32)slot >= 0x24 && (s32)slot < 0x29) || ((s32)slot >= 0x77 && (s32)slot < 0x7C)) {
        u16 pkind = nm::preview_move_entry_kind();
        bool restage_p1 = false;
        f32 p1_x = 0.0f;
        f32 p1_z = 0.0f;
        s32 p1_facing = 0;
        if ((pkind & 0x80u) != 0u) {
            if ((pkind & 0x400u) != 0u) {
                u16 a0 = move_be16(6u);
                native::menu_place_preview_actor(editor, 0, 2, -49.75f, 90.0f, 0.0f, -0x400, static_cast<u16>((s32)(s16)(a0 + 0x3322)));
                p1_x = -150.25f;
                p1_facing = 0x400;
            } else {
                u16 a0 = move_be16(6u);
                native::menu_place_preview_actor(editor, 0, 2, -150.25f, 90.0f, 0.0f, 0x400, static_cast<u16>((s32)(s16)(a0 + 0x3322)));
                p1_x = -49.75f;
                p1_facing = -0x400;
            }
            p1_z = 0.0f;
            restage_p1 = true;
        } else if ((pkind & 0x100u) != 0u) {
            if ((pkind & 0x400u) != 0u) {
                u16 a0 = move_be16(6u);
                native::menu_place_preview_actor(editor, 0, 2, -34.468475f, 90.0f, -34.468475f, -0x600, static_cast<u16>((s32)(s16)(a0 + 0x3322)));
                p1_x = -105.531525f;
                p1_facing = 0x200;
            } else {
                u16 a0 = move_be16(6u);
                native::menu_place_preview_actor(editor, 0, 2, -105.531525f, 90.0f, -105.531525f, 0x200, static_cast<u16>((s32)(s16)(a0 + 0x3322)));
                p1_x = -34.468475f;
                p1_facing = -0x600;
            }
            p1_z = p1_x;
            restage_p1 = true;
        }

        if (restage_p1) {
            u16 a1 = move_be16(6u);
            native::menu_place_preview_actor(editor, 1, 2, p1_x, 90.0f, p1_z, p1_facing, static_cast<u16>((s32)(s16)(a1 + 0x3323)));
            nm::move_preview_fixed_staging() = 1;
        }
    }

    nm::move_preview_restage_timer() = -1;
}

void gld_stage_move_preview(s32 editor, u32 slot, P<void> move) {
    u8 host_move[0x4C];
    for (u32 k = 0; k < 0x4Cu; ++k) {
        host_move[k] = *P<u8>(move.a + k);
    }
    gld_stage_move_preview_host(editor, slot, host_move);
}

// func_80112ADC (name_entry_page_run)
// Runs the name entry page: a 15-column key grid with OK (cursor 0x5A) and Back (0x5B)
// buttons beneath it. A types the highlighted key, B deletes, L/R move the caret, C-Right
// inserts a space, START jumps to or presses OK. OK is only available once the name has
// reached the required length.
void gld_name_entry_page_run(P<void> editor) {
    f32 cursor_x = 0.0f;
    f32 cursor_y = 0.0f;
    u8 ch_buf[0x20];

    // Dim OK and keep the cursor off it while the name is still too short.
    s32 page = nm::view::EditorStateView(editor).page();
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    s32 letter_cursor_kept = nm::name_entry_text_cursor();
    s32 old_cursor = nm::view::EditorPageView(page).cursor();

    s32 trimmed_len = native::menu_trimmed_name_length((s32)nm::addr::name_entry_text_buffer);
    if (trimmed_len < nm::name_entry_max_length()) {
        native::gwm_menu_widget_command(1, 1, 8, -0x808081, 0, 0);
        s32 page_2 = nm::view::EditorStateView(editor).page();
        if (nm::view::EditorPageView(page_2).cursor() == 0x5A) {
            nm::view::EditorPageView(page_2).cursor() = 0x5B;
        }
    } else {
        s32 page_3 = nm::view::EditorStateView(editor).page();
        if (nm::view::EditorPageView(page_3).cursor() != 0x5A) {
            native::gwm_menu_widget_command(1, 1, 8, -1, 0, 0);
        }
    }

    // Rebuild the highlight at button size after the cursor reached OK/Back last frame.
    u8 btn_pressed = nm::name_entry_button_pressed();
    if (btn_pressed != 0u) {
        native::misc_wait_for_graphics_thread();
        native::gwm_widget_get_pos(0, 0xA, &cursor_x, &cursor_y, 0);

        s32 cx_i = LIFT_TRUNC_W_S(cursor_x);
        s32 cy_i = LIFT_TRUNC_W_S(cursor_y);
        native::gla_make_picture_widget(0, 0xA, cx_i, cy_i, 0x64, 0x1E, 0x4A02, 0x4A01, -1, -1, 1);

        native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
        native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
        native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);
    }

    // D-pad: move over the key grid, wrapping, with the two buttons below the last row.
    u16 repeating = nm::view::EditorStateView(editor).repeating();
    nm::name_entry_button_pressed() = 0u;
    if ((repeating & 0x200u) != 0u) {
        s32 pg = nm::view::EditorStateView(editor).page();
        s32 cur = nm::view::EditorPageView(pg).cursor();
        if (cur == 0x5A) {
            nm::view::EditorPageView(pg).cursor() = 0x5B;
        } else if (cur == 0x5B) {
            if (trimmed_len >= nm::name_entry_max_length()) {
                nm::view::EditorPageView(pg).cursor() = 0x5A;
            }
        } else {
            nm::view::EditorPageView(pg).cursor() = cur - 1;
            s32 pg5 = nm::view::EditorStateView(editor).page();
            s32 c5 = nm::view::EditorPageView(pg5).cursor();
            s32 c_plus_15 = c5 + 0xF;
            if (((c_plus_15 / 15) * 0xF) == (c_plus_15 - 0xE)) {
                nm::view::EditorPageView(pg5).cursor() = c_plus_15;
            }
        }
    }

    u16 repeating_2 = nm::view::EditorStateView(editor).repeating();
    if ((repeating_2 & 0x100u) != 0u) {
        s32 pg = nm::view::EditorStateView(editor).page();
        s32 cur = nm::view::EditorPageView(pg).cursor();
        if (cur == 0x5A) {
            nm::view::EditorPageView(pg).cursor() = 0x5B;
        } else if (cur == 0x5B) {
            if (trimmed_len >= nm::name_entry_max_length()) {
                nm::view::EditorPageView(pg).cursor() = 0x5A;
            }
        } else {
            nm::view::EditorPageView(pg).cursor() = cur + 1;
            s32 pg7 = nm::view::EditorStateView(editor).page();
            s32 c7 = nm::view::EditorPageView(pg7).cursor();
            if (c7 == ((c7 / 15) * 0xF)) {
                nm::view::EditorPageView(pg7).cursor() = c7 - 0xF;
            }
        }
    }

    u16 repeating_3 = nm::view::EditorStateView(editor).repeating();
    if ((repeating_3 & 0x400u) != 0u) {
        s32 pg = nm::view::EditorStateView(editor).page();
        s32 cur = nm::view::EditorPageView(pg).cursor();
        if (cur == 0x5A) {
            nm::view::EditorPageView(pg).cursor() = 0;
        } else if (cur == 0x5B) {
            nm::view::EditorPageView(pg).cursor() = 5;
        } else {
            nm::view::EditorPageView(pg).cursor() = cur + 0xF;
            s32 pg9 = nm::view::EditorStateView(editor).page();
            s32 max_keys = nm::parameter_points_left();
            s32 c9 = nm::view::EditorPageView(pg9).cursor();
            if (c9 >= max_keys) {
                bool go_ok = false;
                if (c9 < (max_keys + 5)) {
                    s32 max_len = nm::name_entry_max_length();
                    s32 below_max = (trimmed_len < max_len) ? 1 : 0;
                    go_ok = (below_max == 0);
                }
                if (go_ok) {
                    nm::view::EditorPageView(pg9).cursor() = 0x5A;
                } else {
                    s32 pg10 = nm::view::EditorStateView(editor).page();
                    s32 max_keys2 = nm::parameter_points_left();
                    s32 c10 = nm::view::EditorPageView(pg10).cursor();
                    nm::view::EditorPageView(pg10).cursor() = (c10 < (max_keys2 + 0xA)) ? 0x5B : (c10 - max_keys2);
                }
            }
        }
    }

    u16 repeating_4 = nm::view::EditorStateView(editor).repeating();
    if ((repeating_4 & 0x800u) != 0u) {
        s32 pg = nm::view::EditorStateView(editor).page();
        s32 cur = nm::view::EditorPageView(pg).cursor();
        if (cur == 0x5A) {
            nm::view::EditorPageView(pg).cursor() = 0x4B;
        } else if (cur == 0x5B) {
            nm::view::EditorPageView(pg).cursor() = 0x50;
        } else {
            nm::view::EditorPageView(pg).cursor() = cur - 0xF;
            s32 pg12 = nm::view::EditorStateView(editor).page();
            s32 c12 = nm::view::EditorPageView(pg12).cursor();
            if (c12 < 0) {
                bool go_ok = false;
                if (c12 < -0xA) {
                    s32 max_len = nm::name_entry_max_length();
                    s32 below_max = (trimmed_len < max_len) ? 1 : 0;
                    go_ok = (below_max == 0);
                }
                if (go_ok) {
                    nm::view::EditorPageView(pg12).cursor() = 0x5A;
                } else {
                    s32 c13 = nm::view::EditorPageView(pg12).cursor();
                    nm::view::EditorPageView(pg12).cursor() = (c13 < -5) ? 0x5B : (c13 + nm::parameter_points_left());
                }
            }
        }
    }

    // Shared endings: back out, cancel with a sound, or accept the name.
    auto go_back_page = [&]() {
        s32 pg = nm::view::EditorStateView(editor).page();
        s32 back_pg = nm::view::EditorPageView(pg).back_page();
        nm::view::EditorStateView(editor).page() = back_pg;
    };

    auto cancel_with_sound = [&]() {
        native::menu_play_sound_panned(0x403, 0x80);
        go_back_page();
    };

    auto confirm_name = [&]() {
        native::menu_play_sound_panned(0x413, 0x80);
        native::qcs_copy_trimmed_name(P<u8>((s32)nm::name_entry_field()), (s32)nm::addr::name_entry_text_buffer);
        s32 next_pg = nm::name_entry_next_page();
        if (next_pg >= 0) {
            u32 target_pg = editor.a + (u32)((next_pg * 0x14) + 0x20);
            nm::view::EditorStateView(editor).page() = target_pg;
        } else {
            go_back_page();
        }
    };

    // START: press OK or Back if on them, otherwise jump to OK when the name is complete.
    u16 pressed = nm::view::EditorStateView(editor).pressed();
    if ((pressed & 0x1000u) != 0u) {
        s32 pg13 = nm::view::EditorStateView(editor).page();
        s32 c14 = nm::view::EditorPageView(pg13).cursor();
        if (c14 == 0x5A) {
            confirm_name();
            return;
        }
        if (c14 == 0x5B) {
            s32 back_pg = nm::view::EditorPageView(pg13).back_page();
            nm::view::EditorStateView(editor).page() = back_pg;
            return;
        }
        s32 below_max = (trimmed_len < nm::name_entry_max_length()) ? 1 : 0;
        if (below_max == 0) {
            nm::view::EditorPageView(pg13).cursor() = 0x5A;
        }
    }

    // B with nothing typed: step the caret back, or move to the Back button.
    u16 pressed_2 = nm::view::EditorStateView(editor).pressed();
    s32 pressed_b = (s32)(pressed_2 & 0x4000u);
    if (pressed_b != 0) {
        if (native::menu_trimmed_name_length((s32)nm::addr::name_entry_text_buffer) == 0) {
            s32 pg14 = nm::view::EditorStateView(editor).page();
            s32 c15 = nm::view::EditorPageView(pg14).cursor();
            if (c15 != 0x5B) {
                native::menu_play_sound_panned(0x403, 0x80);
                s32 lcur = nm::name_entry_text_cursor();
                s32 lcur_dec = lcur - 1;
                if (lcur != 0) {
                    nm::name_entry_text_cursor() = lcur_dec;
                } else {
                    s32 pg15 = nm::view::EditorStateView(editor).page();
                    nm::view::EditorPageView(pg15).cursor() = 0x5B;
                }
                if (!nm::state::zero_editor_pad_at(editor.a + 4u)) { native::mem_zero_bytes((s32)(editor.a + 4u), 0x14); }
            }
        }
    }

    // Cursor moved: slide the highlight, resizing it between key and button shapes.
    s32 pg16 = nm::view::EditorStateView(editor).page();
    s32 cur16 = nm::view::EditorPageView(pg16).cursor();
    if (cur16 != old_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        s32 was_button = ((u32)(old_cursor - 0x5A) < 2u) ? 1 : 0;
        if (was_button != 0) {
            native::gwm_menu_widget_command(1, old_cursor - 0x57, 8, -0x808081, 0, 0);
        }

        s32 pg17 = nm::view::EditorStateView(editor).page();
        s32 c17 = nm::view::EditorPageView(pg17).cursor();
        if (c17 == 0x5A) {
            cursor_x = 76.0f;
            cursor_y = 210.0f;
        } else if (c17 == 0x5B) {
            cursor_x = 160.0f;
            cursor_y = 210.0f;
        } else {
            s32 key_row = c17 / 15;
            s32 key_col = c17 % 15;
            s32 col_off = (key_col < 5) ? (key_col - 8) : ((key_col < 0xA) ? (key_col - 7) : (key_col - 6));
            cursor_x = (f32)((col_off * 0xE) + 0xA0);

            s32 pg18 = nm::view::EditorStateView(editor).page();
            s32 c18 = nm::view::EditorPageView(pg18).cursor();
            cursor_y = (f32)(((c18 / 15) * 0x10) + 0x64);
        }

        s32 pg19 = nm::view::EditorStateView(editor).page();
        s32 c19 = nm::view::EditorPageView(pg19).cursor();
        s32 is_button = ((u32)(c19 - 0x5A) < 2u) ? 1 : 0;
        if (is_button != 0) {
            native::gwm_menu_widget_command(1, c19 - 0x57, 8, -1, 0, 0);
        }

        f32 cx3 = cursor_x;
        f32 cy3 = cursor_y;
        s32 cx_i = LIFT_TRUNC_W_S(cx3);
        native::gwm_menu_widget_command(0, 0xA, 2, cx_i, LIFT_TRUNC_W_S(cy3), 0);

        if (was_button != 0) {
            s32 pg20 = nm::view::EditorStateView(editor).page();
            s32 c20 = nm::view::EditorPageView(pg20).cursor();
            s32 below_90 = ((u32)c20 < 0x5Au) ? 1 : 0;
            if (below_90 != 0) {
                native::misc_wait_for_graphics_thread();
                native::gwm_widget_get_pos(0, 0xA, &cursor_x, &cursor_y, 0);

                s32 cx4_i = LIFT_TRUNC_W_S(cursor_x);
                s32 cy4_i = LIFT_TRUNC_W_S(cursor_y);
                native::gla_make_picture_widget(0, 0xA, cx4_i, cy4_i, 0x14, 0x14, 0x4A02, 0x4A01, -1, -1, 1);

                native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
                native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
                native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);
            }
        } else {
            s32 pg21 = nm::view::EditorStateView(editor).page();
            s32 c21 = nm::view::EditorPageView(pg21).cursor();
            if ((u32)(c21 - 0x5A) < 2u) {
                nm::name_entry_button_pressed() = 1u;
            }
        }
    }

    // L / R: move the caret within the typed text.
    u16 pressed_3 = nm::view::EditorStateView(editor).pressed();
    if ((pressed_3 & 0x20u) != 0u) {
        s32 lcur = nm::name_entry_text_cursor();
        if (lcur > 0) {
            native::menu_play_sound_panned(0x405, 0x80);
            nm::name_entry_text_cursor() = nm::name_entry_text_cursor() - 1;
        }
    }

    u16 pressed_4 = nm::view::EditorStateView(editor).pressed();
    s32 pressed_r = (s32)(pressed_4 & 0x10u);
    if (pressed_r != 0) {
        s32 tlen3 = native::menu_trimmed_name_length((s32)nm::addr::name_entry_text_buffer);
        s32 lcur = nm::name_entry_text_cursor();
        if (lcur < (nm::name_entry_count() - 1)) {
            s32 can_step = (lcur < tlen3) ? 1 : 0;
            if (can_step != 0) {
                native::menu_play_sound_panned(0x405, 0x80);
                nm::name_entry_text_cursor() = nm::name_entry_text_cursor() + 1;
            }
        }
    }

    // C-Right: insert a space at the caret, shifting later letters right.
    u16 pressed_5 = nm::view::EditorStateView(editor).pressed();
    s32 pressed_space = (s32)(pressed_5 & 1u);
    if (pressed_space != 0) {
        native::menu_play_sound_panned(0x405, 0x80);
        s32 cnt = nm::name_entry_count();
        s32 cnt_m1 = cnt - 1;
        s32 idx = cnt_m1;
        s32 has_shift = (nm::name_entry_text_cursor() < idx) ? 1 : 0;
        s32 letters_x = 0xA0 - LIFT_TRUNC_W_S((f32)cnt_m1 * 5.0f);
        if (has_shift != 0) {
            s32 wx = (idx * 0xA) + letters_x;
            s32 wid = cnt + 0xC;
            do {
                u8 ch = *P<u8>(nm::addr::name_entry_letters_shift_base + (u32)wid);
                idx -= 1;
                *P<u8>(nm::addr::name_entry_letters_base + (u32)wid) = ch;
                native::eng_format_string_host(ch_buf, sizeof(ch_buf), (s32)kAddrTextPctC, (s32)ch, 0);
                native::gwm_make_text_widget_host(1, wid, wx, 0x50, 0xA, 0xC, ch_buf, 0x2005, -1, -1);
                native::gwm_menu_widget_command(1, wid, 0, 0x8005, 0, 0);
                wx -= 0xA;
                wid -= 1;
            } while (nm::name_entry_text_cursor() < idx);
        }

        s32 lcur4 = nm::name_entry_text_cursor();
        *P<s8>(nm::addr::name_entry_text_buffer + (u32)lcur4) = 0x20;
        s32 lcur5 = nm::name_entry_text_cursor();
        s32 space_x = letters_x + (lcur5 * 0xA);
        native::gwm_make_text_widget(1, lcur5 + 0xD, space_x, 0x50, 0xA, 0xC, (s32)nm::addr::name_entry_space_text, 0x2005, -1, -1);

        s32 lcur6 = nm::name_entry_text_cursor();
        native::gwm_menu_widget_command(1, lcur6 + 0xD, 0, 0x8005, 0, 0);

        s32 cnt2 = nm::name_entry_count();
        s32 lcur7 = nm::name_entry_text_cursor();
        s32 lcur_inc = lcur7 + 1;
        if (lcur7 < (cnt2 - 1)) {
            nm::name_entry_text_cursor() = lcur_inc;
        }
    }

    // A: type the key or press a button. B: delete at the caret, closing the gap.
    s32 tlen4 = native::menu_trimmed_name_length((s32)nm::addr::name_entry_text_buffer);
    u16 pressed_6 = nm::view::EditorStateView(editor).pressed();
    s32 pressed_a = (s32)(pressed_6 & 0x8000u);
    s32 pressed_b2 = (s32)(pressed_6 & 0x4000u);

    if (pressed_a != 0) {
        s32 pg22 = nm::view::EditorStateView(editor).page();
        s32 c22 = nm::view::EditorPageView(pg22).cursor();
        s32 below_90 = ((u32)c22 < 0x5Au) ? 1 : 0;
        if (below_90 != 0) {
            native::menu_play_sound_panned(0x405, 0x80);
            s32 pg23 = nm::view::EditorStateView(editor).page();
            s32 cnt3 = nm::name_entry_count();
            s32 c23 = nm::view::EditorPageView(pg23).cursor();
            s32 lcur8 = nm::name_entry_text_cursor();
            u8 picked = *P<u8>(nm::addr::text_abcdefghijklmnopqrstuvwxyz + (u32)c23);
            *P<u8>(nm::addr::name_entry_text_buffer + (u32)lcur8) = picked;

            s32 lcur9 = nm::name_entry_text_cursor();
            u8 ch = *P<u8>(nm::addr::name_entry_text_buffer + (u32)lcur9);
            native::eng_format_string_host(ch_buf, sizeof(ch_buf), (s32)kAddrTextPctC, (s32)ch, 0);

            s32 lcur10 = nm::name_entry_text_cursor();
            s32 lx = (0xA0 - LIFT_TRUNC_W_S((f32)(cnt3 - 1) * 5.0f)) + (lcur10 * 0xA);
            native::gwm_make_text_widget_host(1, lcur10 + 0xD, lx, 0x50, 0xA, 0xC, ch_buf, 0x2005, -1, -1);

            s32 lcur11 = nm::name_entry_text_cursor();
            native::gwm_menu_widget_command(1, lcur11 + 0xD, 0, 0x8005, 0, 0);

            s32 lcur12 = nm::name_entry_text_cursor();
            s32 cnt4 = nm::name_entry_count();
            s32 lcur_next = lcur12 + 1;
            nm::name_entry_text_cursor() = lcur_next;
            s32 lcur_cap = cnt4 - 1;
            if (lcur_next >= cnt4) {
                nm::name_entry_text_cursor() = lcur_cap;
            }
        } else {
            bool do_confirm = false;
            if (c22 == 0x5A) {
                s32 max_len = nm::name_entry_max_length();
                s32 below_max = (tlen4 < max_len) ? 1 : 0;
                do_confirm = (below_max == 0);
            }
            if (do_confirm) {
                confirm_name();
                return;
            }
            s32 pg24 = nm::view::EditorStateView(editor).page();
            s32 c24 = nm::view::EditorPageView(pg24).cursor();
            if (c24 == 0x5B) {
                cancel_with_sound();
                return;
            }
        }
    } else if (pressed_b2 != 0) {
        s32 pg25 = nm::view::EditorStateView(editor).page();
        s32 c25 = nm::view::EditorPageView(pg25).cursor();
        if (c25 == 0x5B) {
            cancel_with_sound();
            return;
        }

        s32 tlen5 = native::menu_trimmed_name_length((s32)nm::addr::name_entry_text_buffer);
        s32 lcur13 = nm::name_entry_text_cursor();
        s32 in_text = (lcur13 < tlen5) ? 1 : 0;
        if (in_text != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            s32 idx = nm::name_entry_text_cursor();
            s32 cnt6 = nm::name_entry_count();
            if (idx < cnt6) {
                s32 rec_x = idx * 0xA;
                s32 wid = idx + 0xD;
                do {
                    u8 ch = *P<u8>(nm::addr::style_row_cursor + (u32)wid);
                    idx += 1;
                    *P<u8>(nm::addr::name_entry_letters_base + (u32)wid) = ch;
                    s32 half_w = LIFT_TRUNC_W_S((f32)(cnt6 - 1) * 5.0f);
                    native::eng_format_string_host(ch_buf, sizeof(ch_buf), (s32)kAddrTextPctC, (s32)ch, 0);
                    s32 wx = (0xA0 - half_w) + rec_x;
                    native::gwm_make_text_widget_host(1, wid, wx, 0x50, 0xA, 0xC, ch_buf, 0x2005, -1, -1);
                    native::gwm_menu_widget_command(1, wid, 0, 0x8005, 0, 0);
                    cnt6 = nm::name_entry_count();
                    rec_x += 0xA;
                    s32 again = (idx < cnt6) ? 1 : 0;
                    wid += 1;
                } while (idx < cnt6);
            } else {
            }
        } else {
            s32 lcur_dec = lcur13 - 1;
            if (tlen5 != 0) {
                s32 cnt5 = nm::name_entry_count();
                s32 idx = lcur_dec;
                nm::name_entry_text_cursor() = idx;
                if (idx < cnt5) {
                    s32 rec_x = idx * 0xA;
                    s32 wid = lcur13 + 0xC;
                    do {
                        native::menu_play_sound_panned(0x403, 0x80);
                        s32 cnt_m1 = nm::name_entry_count() - 1;
                        u8 ch = *P<u8>(nm::addr::style_row_cursor + (u32)wid);
                        idx += 1;
                        *P<u8>(nm::addr::name_entry_letters_base + (u32)wid) = ch;
                        s32 half_w = LIFT_TRUNC_W_S((f32)cnt_m1 * 5.0f);
                        native::eng_format_string_host(ch_buf, sizeof(ch_buf), (s32)kAddrTextPctC, (s32)ch, 0);
                        s32 wx = (0xA0 - half_w) + rec_x;
                        native::gwm_make_text_widget_host(1, wid, wx, 0x50, 0xA, 0xC, ch_buf, 0x2005, -1, -1);
                        native::gwm_menu_widget_command(1, wid, 0, 0x8005, 0, 0);
                        rec_x += 0xA;
                        s32 again = (idx < nm::name_entry_count()) ? 1 : 0;
                        wid += 1;
                    } while (idx < nm::name_entry_count());
                }
            }
        }
    }

    // Show the caret only while on the key grid, and keep it under the current letter.
    s32 pg27 = nm::view::EditorStateView(editor).page();
    s32 c26 = nm::view::EditorPageView(pg27).cursor();
    s32 caret_flag = (c26 < 0x5A) ? 5 : 0x80;
    native::gwm_menu_widget_command(1, 6, 0, caret_flag, 0x64, 0);

    s32 lcur14 = nm::name_entry_text_cursor();
    if (lcur14 != (s32)letter_cursor_kept) {
        s32 cnt_m1 = nm::name_entry_count() - 1;
        s32 base_x = (lcur14 * 0xA) + 0xA0;
        s32 half_w = LIFT_TRUNC_W_S((f32)cnt_m1 * 5.0f);
        s32 final_x = base_x - half_w;
        native::gwm_menu_widget_command(1, 6, 2, final_x, 0x50, 0);
    }

    s32 next_sw = static_cast<s32>(nm::view::EditorStateView(editor).next_screen_words());
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    *P<s32>(next_sw) = -0x12;
}

// func_8012ADBC (update_preview_scene)
// Per-frame update of the move preview scene: the stick orbits and zooms the camera, then
// each preview wrestler's animation is stepped according to the slot being previewed
// (approach, move, reaction, idle). When all of them have finished, the preview is
// re-staged after a short countdown so it loops.
void gld_update_preview_scene(P<void> editor) {
    f32 turn = nm::view::EditorStateView(editor).stick_x() * 3.0f;
    f32 zoom = nm::view::EditorStateView(editor).stick_y() * 30.0f;
    native::cam_orbit_edit(turn, zoom);

    // State 0x1C: just keep the actors visible.
    if ((s32)nm::preview_anim_states() == 0x1C) {
        s32 cnt = nm::preview_actor_count();
        if (cnt > 0) {
            s32 offset = 0;
            P<void> ed_at = editor;
            for (s32 i = 0; i < cnt; i += 1) {
                nm::view::EditorStateView(ed_at).actor_draw_flags() = 4;
                ed_at += 4;
                P<void> actors(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(actors + offset).draw_flags() = 4;
                offset += 0x318;
            }
        }
        return;
    }

    // Restore any position / facing components flagged to snap back.
    s32 cnt2 = nm::preview_actor_count();
    if (cnt2 > 0) {
        P<u16> react_p(nm::addr::preview_actor_reaction_states);
        P<void> kept_p(nm::addr::preview_actor_kept_place_x);
        s32 offset = 0;
        for (s32 j = 0; j < cnt2; j += 1) {
            if ((*react_p & 1u) != 0u) {
                P<void> actors(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(actors + offset).x() = nm::view::Vec3fView(kept_p).x();
                *react_p &= (u16)~1u;
            }
            if ((*react_p & 2u) != 0u) {
                P<void> actors(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(actors + offset).y() = nm::view::Vec3fView(kept_p).y();
                *react_p &= (u16)~2u;
            }
            if ((*react_p & 4u) != 0u) {
                P<void> actors(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(actors + offset).z() = nm::view::Vec3fView(kept_p).z();
                *react_p &= (u16)~4u;
            }
            if ((*react_p & 8u) != 0u) {
                P<void> actors(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(actors + offset).facing() = nm::view::ScenePlaceView(kept_p).facing();
                *react_p &= (u16)~8u;
            }
            react_p += 2;
            kept_p += 0x10;
            offset += 0x318;
        }
    }

    // Apply pending turns to each actor's facing (wrapped to one revolution).
    nm::preview_anim_one_short() = 0;
    {
        P<s16> kind_p(nm::addr::preview_animation_kinds);
        s32 offset = 0;
        for (s32 k = 0; k < 3; k += 1) {
            P<void> actor0(nm::view::EditorStateView(editor).actors());
            P<void> a = actor0 + offset;
            nm::view::SceneActorView(a).facing() = nm::view::SceneActorView(a).facing() + (s32)*kind_p;
            *kind_p = 0;
            P<void> a2 = P<void>(nm::view::EditorStateView(editor).actors()) + offset;
            s32 facing = nm::view::SceneActorView(a2).facing();
            kind_p += 2;
            if (facing >= 0x1000) {
                nm::view::SceneActorView(a2).facing() = facing - 0x1000;
            }
            offset += 0x318;
        }
    }

    // Helpers shared by the per-slot stepping below.
    auto start_both_idle_d = [&]() {
        native::menu_note_preview_animation_kind((s32)editor.a, 1);
        native::mn_start_preview_idle((s32)editor.a, 1);
        nm::preview_anim_states() = 0xD;
        nm::preview_anim_state_1() = 0xD;
    };

    auto handle_move_idle_or_step1 = [&]() {
        native::mn_start_preview_idle((s32)editor.a, 0);
        if ((native::menu_animation_in_preview_ranges((s32)nm::move_preview_move_id()) & 0xFF) == 0) {
            native::cfg_step_preview_animation((s32)editor.a, 1);
            P<void> actors(nm::view::EditorStateView(editor).actors());
            if (nm::view::SceneActorView(actors)[1].wanted_animation() != 0x3112) {
                nm::preview_anim_state_1() = 0x13;
            } else {
                nm::preview_anim_state_1() = 0x16;
            }
        } else {
            start_both_idle_d();
        }
    };

    auto trigger_actor1_event_3115 = [&]() {
        nm::preview_anim_state_1() = 0x18;
        P<void> actors(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(actors)[1].wanted_animation() = 0x3115;
        P<void> actors2(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(actors2)[1].anim_change() = 1;
    };

    auto step_actor0_if_done = [&]() {
        if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
            native::cfg_step_preview_animation((s32)editor.a, 0);
        }
    };

    auto move_during_and_step0 = [&](s32 a2, s32 a3, s32 a4) {
        native::brc_move_preview_actor_during((s32)editor.a, 0, nm_arg<f32>(a2), nm_arg<f32>(a3), nm_arg<f32>(a4));
        step_actor0_if_done();
    };

    auto set_pair_anim_pair = [&](s16 st, s16 a0_anim, s16 a1_anim) {
        nm::preview_anim_states() = st;
        nm::preview_anim_state_1() = st;
        nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = a0_anim;
        nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].wanted_animation() = a1_anim;
        nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = 1;
        nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].anim_change() = 1;
    };

    auto finish_reaction_state = [&]() {
        if ((native::glc_preview_move_reaction((s32)editor.a, 0) & 0xFF) == 0) {
            nm::preview_anim_states() = 0x14;
        } else {
            nm::preview_anim_states() = 0x15;
        }
    };

    // Fixed staging: both wrestlers travel together into position before the move plays.
    s32 slot_after = 0;
    if (nm::ref<u8>(nm::addr::move_preview_fixed_staging) != 0u) {
        s32 pslot = nm::move_preview_slot();
        if (pslot >= 0x6C && pslot < 0x6F) {
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                if (nm::preview_anim_states() == 2) {
                    nm::preview_anim_states() = 0x19;
                }
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
                if (nm::preview_anim_state_1() == 2) {
                    nm::preview_anim_state_1() = 0x19;
                }
            }
            if (nm::preview_anim_states() == 0x1A) {
                P<void> a0(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(a0).z() = nm::view::SceneActorView(a0).z() + 4.0f;
                P<void> a1(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(a1)[1].z() = nm::view::SceneActorView(a1)[1].z() + 4.0f;
                if ((native::sls_preview_actor_slot_ready((s32)editor.a, 2) & 0xFF) != 0) {
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = (s16)(nm::preview_anim_base() + 0x3326);
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].wanted_animation() = (s16)(nm::preview_anim_base() + 0x3327);
                    nm::preview_anim_states() = 0x1B;
                    nm::preview_anim_state_1() = 0x1B;
                }
            }
        } else if (pslot >= 0 && pslot < 0x11) {
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                if (nm::preview_anim_states() == 2) {
                    nm::preview_anim_states() = 0x19;
                }
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
                if (nm::preview_anim_state_1() == 2) {
                    nm::preview_anim_state_1() = 0x19;
                }
            }
            if (nm::preview_anim_states() == 0x1A) {
                u16 flags = nm::preview_anim_flags();
                f32 move_speed = ((flags & 0x200u) != 0u) ? 12.0f : 6.0f;
                s32 ready_slot;
                if ((flags & 0x100u) != 0u) {
                    f32 d = move_speed * 0.707095f;
                    P<void> pa3(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa3).x() = nm::view::SceneActorView(pa3).x() + d;
                    P<void> pa4(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa4).z() = nm::view::SceneActorView(pa4).z() + d;
                    P<void> pa5(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa5)[1].x() = nm::view::SceneActorView(pa5)[1].x() + d;
                    P<void> pa6(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa6)[1].z() = nm::view::SceneActorView(pa6)[1].z() + d;
                    ready_slot = 0;
                } else {
                    P<void> pa7(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa7).x() = nm::view::SceneActorView(pa7).x() + move_speed;
                    P<void> pa8(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa8)[1].x() = nm::view::SceneActorView(pa8)[1].x() + move_speed;
                    ready_slot = 1;
                }
                if ((native::sls_preview_actor_slot_ready((s32)editor.a, ready_slot) & 0xFF) != 0) {
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = (s16)(nm::preview_anim_base() + 0x3326);
                    u16 base = nm::preview_anim_base();
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].wanted_animation() = (s16)(base + 0x3327);
                    nm::preview_anim_states() = 0x1B;
                    nm::preview_anim_state_1() = 0x1B;
                }
            }
            if (nm::preview_anim_states() == 0x1B) {
                native::gam_keep_preview_actors_in_view((s32)editor.a, nm::preview_actor_count(), 1);
            }
        } else if ((pslot >= 0x24 && pslot < 0x29) || (pslot >= 0x77 && pslot < 0x7C)) {
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                if ((u32)((u16)nm::preview_anim_states() - 0x12u) < 2u) {
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = (s16)(nm::preview_idle_base() + 0x3322);
                    nm::preview_anim_states() = 0x19;
                }
                if (nm::preview_anim_states() == 0x1A) {
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = (s16)(nm::preview_idle_base() + 0x3324);
                }
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
                if (nm::preview_anim_state_1() == 0x13 || nm::preview_anim_states() == 0x12) {
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].wanted_animation() = (s16)(nm::preview_idle_base() + 0x3323);
                    nm::preview_anim_state_1() = 0x19;
                }
                if (nm::preview_anim_state_1() == 0x1A) {
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].wanted_animation() = (s16)(nm::preview_idle_base() + 0x3325);
                }
            }
            if (nm::preview_anim_states() == 0x1A) {
                u16 kind = nm::preview_move_entry_kind();
                f32 move_speed = ((kind & 0x200u) != 0u) ? 12.0f : 6.0f;
                s32 ready_slot;
                if ((kind & 0x100u) != 0u) {
                    f32 d = move_speed * 0.707095f;
                    P<void> pa9(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa9).x() = nm::view::SceneActorView(pa9).x() + d;
                    P<void> pa10(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa10).z() = nm::view::SceneActorView(pa10).z() + d;
                    P<void> pa11(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa11)[1].x() = nm::view::SceneActorView(pa11)[1].x() + d;
                    P<void> pa12(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa12)[1].z() = nm::view::SceneActorView(pa12)[1].z() + d;
                    ready_slot = 3;
                } else {
                    P<void> pa13(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa13).x() = nm::view::SceneActorView(pa13).x() + move_speed;
                    P<void> pa14(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(pa14)[1].x() = nm::view::SceneActorView(pa14)[1].x() + move_speed;
                    ready_slot = 4;
                }
                if ((native::sls_preview_actor_slot_ready((s32)editor.a, ready_slot) & 0xFF) != 0) {
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = (s16)(nm::preview_idle_base() + 0x3326);
                    u16 ibase = nm::preview_idle_base();
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].wanted_animation() = (s16)(ibase + 0x3327);
                    nm::preview_anim_states() = 0x1B;
                    nm::preview_anim_state_1() = 0x1B;
                }
            }
            if (nm::preview_anim_states() == 0x1B) {
                native::gam_keep_preview_actors_in_view((s32)editor.a, nm::preview_actor_count(), 1);
            }
        }
        slot_after = nm::move_preview_slot();
    } else {
        // Normal staging: step the animations by slot group.
        s32 pslot = nm::move_preview_slot();
        switch (pslot) {
        case 0x29:
        case 0x82:
            break;

        case 0x0:
        case 0x1:
        case 0x2:
        case 0x3:
        case 0x4:
        case 0x5:
        case 0x6:
        case 0x7:
        case 0x8:
        case 0x9:
        case 0xA:
        case 0xB:
        case 0xC:
        case 0xD:
        case 0xE:
        case 0xF:
        case 0x10:
        case 0x11:
        case 0x12:
        case 0x13:
        case 0x14:
        case 0x15:
        case 0x16:
        case 0x17:
        case 0x18:
        case 0x19:
        case 0x24:
        case 0x25:
        case 0x26:
        case 0x27:
        case 0x28:
        case 0x77:
        case 0x78:
        case 0x79:
        case 0x7A:
        case 0x7B: {
            bool did_idle = false;
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                if ((u32)((u16)nm::preview_anim_states() - 0x12u) < 2u &&
                    nm::move_preview_move_id() != 0) {
                    handle_move_idle_or_step1();
                    did_idle = true;
                }
            }
            if (!did_idle) {
                if ((native::ovl_preview_actor_at_event_frame(P<void>((s32)editor.a), 0) & 0xFF) != 0) {
                    trigger_actor1_event_3115();
                } else if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                    native::cfg_step_preview_animation((s32)editor.a, 1);
                }
            }
            break;
        }

        case 0x1A:
        case 0x1B: {
            bool did_idle = false;
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                if ((u32)((u16)nm::preview_anim_states() - 0x12u) < 2u &&
                    nm::move_preview_move_id() != 0) {
                    native::mn_start_preview_idle((s32)editor.a, 0);
                    nm::preview_anim_states() = 0xD;
                    native::cfg_step_preview_animation((s32)editor.a, 1);
                    P<void> actors(nm::view::EditorStateView(editor).actors());
                    nm::preview_anim_state_1() = (nm::view::SceneActorView(actors)[1].wanted_animation() == 0x3112) ? 0x16 : 0x13;
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].anim_change() = 1;
                    did_idle = true;
                }
            }
            if (!did_idle) {
                if ((native::ovl_preview_actor_at_event_frame(P<void>((s32)editor.a), 0) & 0xFF) != 0) {
                    trigger_actor1_event_3115();
                } else if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                    native::cfg_step_preview_animation((s32)editor.a, 1);
                }
            }
            break;
        }

        case 0x2E:
        case 0x2F:
        case 0x35:
        case 0x36:
        case 0x37:
        case 0x38:
        case 0x39:
        case 0x3A:
        case 0x3B:
        case 0x3C:
        case 0x3D:
        case 0x3E:
        case 0x3F:
        case 0x40:
        case 0x41:
        case 0x42:
        case 0x43:
        case 0x44:
        case 0x48:
        case 0x49:
        case 0x55:
        case 0x56:
        case 0x60:
        case 0x61:
        case 0x62:
        case 0x63:
        case 0x6C:
        case 0x6D:
        case 0x6E:
        case 0x6F:
        case 0x8A:
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
            }
            break;

        case 0x45:
        case 0x46:
        case 0x4A:
            if (nm::preview_anim_states() == 1) {
                P<void> pa15(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(pa15).x() = nm::view::SceneActorView(pa15).x() + 8.48514f;
                P<void> pa16(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(pa16).z() = nm::view::SceneActorView(pa16).z() + 8.48514f;
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
            }
            break;

        case 0x47: {
            s16 st4 = nm::preview_anim_states();
            if (st4 == 1) {
                P<void> pa17(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(pa17).x() = nm::view::SceneActorView(pa17).x() + 8.48514f;
                P<void> pa18(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(pa18).z() = nm::view::SceneActorView(pa18).z() + 8.48514f;
                st4 = nm::preview_anim_states();
            }
            if (st4 == 2 && (nm::preview_anim_flags() & 0x10u) == 0u) {
                P<void> pa19(nm::view::EditorStateView(editor).actors());
                f32 cur_facing = (f32)nm::view::SceneActorView(pa19).facing();
                if (cur_facing < 2560.0f) {
                    nm::view::SceneActorView(pa19).facing() = LIFT_TRUNC_W_S(cur_facing + 341.33334f);
                    P<void> pa20(nm::view::EditorStateView(editor).actors());
                    if ((f32)nm::view::SceneActorView(pa20).facing() > 2560.0f) {
                        nm::view::SceneActorView(pa20).facing() = 0xA00;
                    }
                }
            }
            step_actor0_if_done();
            break;
        }

        case 0x4B:
        case 0x4C:
        case 0x4D:
        case 0x4E:
        case 0x4F: {
            bool handled = false;
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                s16 st = nm::preview_anim_states();
                if (st == 2 && (nm::preview_anim_flags() & 0x10u) != 0u) {
                    set_pair_anim_pair(8, 0x2F43, 0x2F44);
                    handled = true;
                } else if (st == 8) {
                    u16 base = nm::preview_anim_base();
                    set_pair_anim_pair(2, (s16)(base + 0x3322), (s16)(base + 0x3323));
                    handled = true;
                }
            }
            if (!handled && (native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
            }
            break;
        }

        case 0x50:
        case 0x51:
        case 0x52:
        case 0x53:
        case 0x54: {
            bool handled = false;
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                s16 st = nm::preview_anim_states();
                if (st == 2 && (nm::preview_anim_flags() & 0x10u) != 0u) {
                    set_pair_anim_pair(8, 0x2F45, 0x2F46);
                    handled = true;
                } else if (st == 8) {
                    u16 base = nm::preview_anim_base();
                    set_pair_anim_pair(2, (s16)(base + 0x3322), (s16)(base + 0x3323));
                    handled = true;
                }
            }
            if (!handled && (native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
            }
            break;
        }

        case 0x57:
        case 0x59:
        case 0x87:
            move_during_and_step0(-0x3D380000, 0, -0x3D380000);
            break;

        case 0x58:
        case 0x88:
            move_during_and_step0(-0x3D380000, -0x3D4C0000, -0x3D380000);
            break;

        case 0x5A:
        case 0x5C: {
            native::brc_move_preview_actor_during((s32)editor.a, 0, -100.0f, 0.0f, -100.0f);
            nm::preview_anim_one_short() = 1;
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                u16 st = (u16)nm::preview_anim_states();
                if ((u32)(st - 0x12u) < 2u) {
                    u8 entry_b = nm::move_preview_entry();
                    nm::preview_anim_states() = 8;
                    P<void> sa(nm::view::EditorStateView(editor).actors());
                    s16 wanted = ((entry_b & 4u) != 0u)
                        ? (s16)(nm::preview_anim_base() + 0x3326)
                        : (s16)(nm::preview_anim_base() + 0x3323);
                    nm::view::SceneActorView(sa).wanted_animation() = wanted;
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = 1;
                } else if ((s16)st == 8) {
                    finish_reaction_state();
                }
            }
            break;
        }

        case 0x5B: {
            native::brc_move_preview_actor_during((s32)editor.a, 0, -100.0f, -90.0f, -100.0f);
            nm::preview_anim_one_short() = 1;
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                u16 st = (u16)nm::preview_anim_states();
                if ((u32)(st - 0x12u) < 2u) {
                    u8 entry_b = nm::move_preview_entry();
                    nm::preview_anim_states() = 8;
                    P<void> sa(nm::view::EditorStateView(editor).actors());
                    s16 wanted = ((entry_b & 4u) != 0u)
                        ? (s16)(nm::preview_anim_base() + 0x3326)
                        : (s16)(nm::preview_anim_base() + 0x3323);
                    nm::view::SceneActorView(sa).wanted_animation() = wanted;
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = 1;
                } else if ((s16)st == 8) {
                    finish_reaction_state();
                }
            }
            break;
        }

        case 0x5D:
            move_during_and_step0(-0x3DB80000, 0, -0x3DB80000);
            break;

        case 0x64:
            move_during_and_step0(-0x3D4C0000, 0, 0);
            break;

        case 0x65:
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                s16 st = nm::preview_anim_states();
                if (st == 2) {
                    nm::preview_anim_states() = 8;
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = 0x2F47;
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = 1;
                } else if (st == 8) {
                    nm::preview_anim_states() = 2;
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = (s16)(nm::preview_anim_base() + 0x3322);
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = 1;
                }
            }
            break;

        case 0x2A:
        case 0x2B:
        case 0x2C:
        case 0x2D:
        case 0x30:
        case 0x31:
        case 0x32:
        case 0x33:
        case 0x34:
        case 0x68:
            if (nm::preview_anim_states() == 1) {
                P<void> pa21(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(pa21).x() = nm::view::SceneActorView(pa21).x() + 12.0f;
            }
            step_actor0_if_done();
            break;

        case 0x66:
        case 0x67: {
            nm::preview_anim_one_short() = 1;
            bool done0 = (native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0;
            if (!done0) {
                s16 af = nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_file();
                done0 = ((s32)(s16)native::movex_anim_frames((s32)af) == 1);
            }
            if (done0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                bool enter_react = ((u32)((u16)nm::preview_anim_states() - 0x12u) < 2u);
                if (!enter_react) {
                    s16 af = nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_file();
                    enter_react = ((s32)(s16)native::movex_anim_frames((s32)af) == 1);
                }
                if (enter_react) {
                    nm::preview_anim_states() = 8;
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = (s16)(nm::preview_anim_base() + 0x3323);
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = 1;
                    nm::preview_actor_reaction_states() = 0;
                } else if (nm::preview_anim_states() == 8) {
                    finish_reaction_state();
                }
            }
            break;
        }

        case 0x69:
            if (nm::preview_anim_states() == 1) {
                P<void> pa22(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(pa22).x() = nm::view::SceneActorView(pa22).x() + 12.0f;
            }
            move_during_and_step0(-0x3D600000, 0, 0);
            break;

        case 0x71:
            if (nm::preview_anim_states() == 1) {
                P<void> pa23(nm::view::EditorStateView(editor).actors());
                nm::view::SceneActorView(pa23).z() = nm::view::SceneActorView(pa23).z() - 12.0f;
            }
            move_during_and_step0(0x42C80000, 0, 0x42C80000);
            break;

        case 0x72:
        case 0x73:
        case 0x74:
        case 0x89:
            move_during_and_step0(-0x3D380000, 0, 0);
            break;

        case 0x6A:
        case 0x6B:
        case 0x75:
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                if ((u32)((u16)nm::preview_anim_states() - 0x12u) < 2u) {
                    nm::preview_anim_states() = 0x13;
                }
            }
            break;

        case 0x7C:
        case 0x7D:
        case 0x7E:
        case 0x7F:
        case 0x81:
            if (nm::preview_anim_states() == 8) {
                nm::preview_anim_one_short() = 1;
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                u16 st = (u16)nm::preview_anim_states();
                if ((u32)(st - 0x12u) < 2u) {
                    if ((nm::preview_anim_flags() & 1u) != 0u) {
                        nm::preview_anim_states() = 8;
                        nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = (s16)(nm::preview_anim_base() + 0x3323);
                        nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = 1;
                    }
                } else if ((s16)st == 8) {
                    if ((native::glc_preview_move_reaction((s32)editor.a, 0) & 0xFF) != 0) {
                        nm::preview_anim_states() = 0x15;
                    } else {
                        nm::preview_anim_states() = 0x14;
                    }
                }
            }
            break;

        case 0x83:
        case 0x84:
        case 0x85:
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
                s16 ch = (nm::preview_anim_states() == 2) ? 2 : 1;
                nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = ch;
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
                s16 ch = (nm::preview_anim_state_1() == 2) ? 2 : 1;
                nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[1].anim_change() = ch;
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 2) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 2);
                s16 ch = (nm::ref<s16>(nm::addr::f64_180_11) == 2) ? 2 : 1;
                *P<s16>(P<void>(nm::view::EditorStateView(editor).actors()) + 0x630 + 0x300) = ch;
            }
            break;

        case 0x86:
            if ((native::tfs_preview_animation_done((s32)editor.a, 0) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 0);
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 1) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 1);
            }
            if ((native::tfs_preview_animation_done((s32)editor.a, 2) & 0xFF) != 0) {
                native::cfg_step_preview_animation((s32)editor.a, 2);
            }
            break;

        default:
            step_actor0_if_done();
            break;
        }
        slot_after = nm::move_preview_slot();
    }

    // Keep the wrestlers in camera view for the slot groups that need it.
    if (slot_after >= 0x76) {
        if ((slot_after < 0x87 || slot_after >= 0x8A) && nm::ref<u8>(nm::addr::move_preview_fixed_staging) == 0u) {
            native::gam_keep_preview_actors_in_view((s32)editor.a, nm::preview_actor_count(), 0);
        }
    } else if (slot_after < 0x4B && slot_after != 0x47) {
        if (nm::ref<u8>(nm::addr::move_preview_fixed_staging) == 0u) {
            native::gam_keep_preview_actors_in_view((s32)editor.a, nm::preview_actor_count(), 0);
        }
    }

    // Loop: once every actor is done, hide them briefly and re-stage the preview.
    s16 restage_timer = nm::move_preview_restage_timer();
    s32 done_count = 0;
    if (restage_timer == -1) {
        s32 cnt5 = nm::preview_actor_count();
        if (cnt5 > 0) {
            P<s16> st_p(nm::addr::preview_anim_states);
            for (s32 idx = 0; idx < cnt5; idx += 1) {
                s16 val = *st_p;
                if (val == 0x15 || val == 0x13 || (u32)((val - 0x16) & 0xFFFF) < 2u) {
                    done_count += 1;
                }
                st_p += 2;
            }
            cnt5 = nm::preview_actor_count();
        }
        if (done_count == cnt5) {
            nm::move_preview_restage_timer() = 0xA;
        }
        restage_timer = nm::move_preview_restage_timer();
    }

    if (restage_timer == 2) {
        s32 cnt3 = nm::preview_actor_count();
        if (cnt3 > 0) {
            s32 offset = 0;
            P<void> ed_at = editor;
            for (s32 idx = 0; idx < cnt3; idx += 1) {
                nm::view::EditorStateView(ed_at).actor_draw_flags() = 0x80;
                ed_at += 4;
                *P<s32>(P<void>(nm::view::EditorStateView(editor).actors()) + offset + 0x308) = 0x80;
                offset += 0x318;
            }
        }
        restage_timer = nm::move_preview_restage_timer();
    }

    if (restage_timer == -1) {
        s32 cnt4 = nm::preview_actor_count();
        if (cnt4 > 0) {
            s32 offset = 0;
            P<void> ed_at = editor;
            for (s32 idx = 0; idx < cnt4; idx += 1) {
                nm::view::EditorStateView(ed_at).actor_draw_flags() = 4;
                ed_at += 4;
                *P<s32>(P<void>(nm::view::EditorStateView(editor).actors()) + offset + 0x308) = 4;
                offset += 0x318;
            }
        }
    }

    s16 timer_end = nm::move_preview_restage_timer();
    if (timer_end > 0) {
        s16 timer_dec = (s16)(timer_end - 1);
        nm::move_preview_restage_timer() = timer_dec;
        if (timer_dec == 0) {
            native::gld_stage_move_preview((s32)editor.a, nm::move_preview_slot(), P<void>(nm::addr::move_preview_entry));
        }
    }
}

// func_801337E0 (controller_pak_page_run)
// Runs the created-wrestler data page (game memory and Controller Pak). First a command
// is chosen from five buttons (edit, copy, swap, delete, save and exit); then a slot is
// picked on a grid of four columns of nine (18 game slots, then 18 pak slots), and for
// copy/swap a second slot. Slots used by a saved story cannot be overwritten, swapped or deleted.
void gld_controller_pak_page_run(s32 editor) {
    // Shared endings and widget rebuild helpers.
    auto exit_pak_page_cancel = [&]() {
        native::tfs_rebuild_roster_from_save();
        native::menu_play_sound_panned(0x403, 0x80);
        nm::pak_page_step() = 3;
    };

    auto enter_choice_state_1 = [&](s32 superstar_id) {
        nm::row_slide_table() = (u8)native::gcf_superstar_in_saved_story(superstar_id);
        nm::pak_menu_has_choice() = 1u;
    };

    auto finish_cmd_and_choice_1 = [&](s32 widget_id, s32 cmd, s32 arg3) {
        native::gwm_menu_widget_command(1, widget_id, cmd, arg3, 0, 0);
        enter_choice_state_1(nm::pak_menu_chosen_id());
    };

    auto rebuild_slot_box = [&](s32 cur_box, s32 box_x, s32 text_ptr, s32 text_flags, s32 pic_a, s32 pic_b, s32 tail_val) {
        s32 box_y;
        if (cur_box < 0x12) {
            s32 row = cur_box / 9;
            box_y = (row << 6) | 0x3A;
        } else {
            s32 pak_cur = cur_box - 0x12;
            s32 pak_row = pak_cur / 9;
            box_y = (pak_row << 6) + 0xC6;
        }
        native::gla_make_text_and_picture_widget(1, cur_box + 3, box_y, box_x, 0xA, 0xA, text_ptr, (u32)text_flags, 0, 0, 0x40, 0xC, static_cast<u16>(pic_a), static_cast<u16>(pic_b), tail_val, tail_val);
    };

    auto clear_removed_ally_refs_host = [&](const s32* ids, s32 count) {
        const s32 blk1 = static_cast<s32>(native::mem_heap_alloc(0x6D8).a);
        const s32 blk2 = static_cast<s32>(native::mem_heap_alloc(0x6E).a);
        for (s32 i = 0; i < 0x24; ++i) {
            const s32 id = (i >= 0x12) ? (i + 0xAEF) : (i + 0xA01);
            const s32 mset = native::wh_superstar_moveset(id);
            if (mset != 0) {
                native::hooks_roster_unpack(mset, blk1, mset + 0xB8, blk2);
                for (s32 j = 0; j < count; ++j) {
                    const s32 rem_id = ids[j];
                    if (rem_id < 0xB01) {
                        if (static_cast<s32>(nm::view::AbilitiesRecordView(blk2).ally_id_0()) == rem_id) {
                            nm::view::AbilitiesRecordView(blk2).ally_id_0() = 0;
                            nm::view::AbilitiesRecordView(blk2).ally_role_0() = 0;
                        }
                        if (static_cast<s32>(nm::view::AbilitiesRecordView(blk2).ally_id_1()) == rem_id) {
                            nm::view::AbilitiesRecordView(blk2).ally_id_1() = 0;
                            nm::view::AbilitiesRecordView(blk2).ally_role_1() = 0;
                        }
                        if (static_cast<s32>(nm::view::AbilitiesRecordView(blk2).ally_id_2()) == rem_id) {
                            nm::view::AbilitiesRecordView(blk2).ally_id_2() = 0;
                            nm::view::AbilitiesRecordView(blk2).ally_role_2() = 0;
                        }
                        if (static_cast<s32>(nm::view::AbilitiesRecordView(blk2).ally_id_3()) == rem_id) {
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
    };

    // Steps 1-6 are open/close transitions handled by their own routines.
    s32 page_step = nm::pak_page_step();
    u32 step_m1 = (u32)(page_step - 1);
    s32 step_in_range = (step_m1 < 6u) ? 1 : 0;
    if (step_in_range != 0) {
        switch (page_step) {
        case 1:
            native::gta_pak_page_hide_frame(editor);
            break;
        case 2:
            native::cfg_build_controller_pak_menu(editor);
            break;
        case 3:
            native::agm_close_pak_page(editor);
            break;
        case 4:
            native::tfs_pak_page_back(editor);
            break;
        case 5:
            native::pmc_close_pak_page_to_editor(editor);
            break;
        case 6:
            native::ssd_pak_page_to_editor(editor);
            break;
        }
        return;
    }

    // Leave if the game's note can no longer be found on the pak.
    if (native::core_find_game_note_locked(0) != 0) {
        exit_pak_page_cancel();
        return;
    }

    // A dialog is open, or has just been answered.
    s32 dlg_run = native::gam_run_page_dialog(editor);
    if (dlg_run == 1) {
        return;
    }

    if (dlg_run == 3) {
        s32 dlg_res = native::mn_page_dialog_result();
        // Overwrite confirmed: copy the chosen wrestler over the target slot.
        if (dlg_res == -5) {
            native::qcs_copy_all_costumes(nm::pak_menu_target_id(), nm::pak_menu_chosen_id());
            s32 short_name = native::menu_superstar_short_name(nm::pak_menu_target_id(), 0);
            if (native::str_length(short_name) == 0) {
                short_name = nm::pak_box_blank_name_text();
            }
            s32 page_4 = nm::view::EditorStateView(editor).page();
            s32 cur_4 = nm::view::EditorPageView(page_4).cursor();
            s32 col_x12 = (cur_4 % 9) * 0xC;
            s32 box_x = col_x12 + 0x77;

            native::misc_wait_for_graphics_thread();
            s32 page_5 = nm::view::EditorStateView(editor).page();
            s32 cur_5 = nm::view::EditorPageView(page_5).cursor();
            rebuild_slot_box(cur_5, box_x, short_name, 0x45, 0x4A1A, 0x4A19, -1);

            s32 page_6 = nm::view::EditorStateView(editor).page();
            s32 cur_6 = nm::view::EditorPageView(page_6).cursor();
            native::gwm_menu_widget_command(1, cur_6 + 3, 0, 0x8005, 0, 0);
            finish_cmd_and_choice_1(0x32, 0xF, 5);
            return;
        }

        // Delete confirmed: blank the slot's names, reset its looks and redraw its box.
        if (dlg_res == -1) {
            s32 sname = native::menu_superstar_name(nm::pak_menu_chosen_id(), 0);
            *P<s8>(sname) = 0;
            s32 ssname = native::menu_superstar_short_name(nm::pak_menu_chosen_id(), 0);
            *P<s8>(ssname) = 0;

            s32 page = nm::view::EditorStateView(editor).page();
            s32 cur = nm::view::EditorPageView(page).cursor();
            s32 id_3 = nm::pak_menu_chosen_id();
            s32 col = cur % 9;
            s32 col_x12 = col * 0xC;
            s32 box_x = col_x12 + 0x77;

            s32 roster_looks = native::mn_superstar_roster_record(id_3, 0) + 0x31;
            u8 preset_looks[0x40]{};
            preset_looks[nm::field::Looks::body_type] = 0u;
            preset_looks[nm::field::Looks::ring_attire] = 0x12u;
            preset_looks[nm::field::Looks::face] = 0x56u;
            preset_looks[nm::field::Looks::hair] = 1u;
            preset_looks[nm::field::Looks::hair_colour] = 4u;
            preset_looks[nm::field::Looks::front_hair] = 1u;
            preset_looks[nm::field::Looks::wrist] = 1u;
            preset_looks[nm::field::Looks::boots] = 1u;
            preset_looks[nm::field::Looks::photo] = 0x54u;
            native::gea_pack_looks_host(preset_looks, roster_looks);

            s32 removed_ids[1] = { nm::pak_menu_chosen_id() };
            clear_removed_ally_refs_host(removed_ids, 1);
            native::misc_wait_for_graphics_thread();

            s32 page_2 = nm::view::EditorStateView(editor).page();
            s32 cur_2 = nm::view::EditorPageView(page_2).cursor();
            rebuild_slot_box(cur_2, box_x, (s32)kAddrTextNoData2, 5, 0x4A1C, 0x4A1B, dlg_res);

            s32 page_3 = nm::view::EditorStateView(editor).page();
            s32 cur_3 = nm::view::EditorPageView(page_3).cursor();
            native::gwm_menu_widget_command(1, cur_3 + 3, 0, 0x8005, 0, 0);
            return;
        }
    }

    // No command chosen yet: move along the five command buttons.
    u8 has_choice = nm::pak_menu_has_choice();
    if (has_choice == 0u) {
        u16 pressed = nm::view::EditorStateView(editor).pressed();
        if ((pressed & 0x1000u) != 0u) {
            if (nm::pak_menu_focus_row() == 4) {
                if (!nm::state::zero_editor_pad_at(static_cast<u32>(editor + 4))) { native::mem_zero_bytes(editor + 4, 0x14); }
                nm::view::EditorStateView(editor).pressed() = (u16)(nm::view::EditorStateView(editor).pressed() | 0x8000u);
            }
        }

        s8 old_focus = nm::pak_menu_focus_row();
        if ((nm::view::EditorStateView(editor).repeating() & 0x100u) != 0u) {
            s8 next_f = (s8)(old_focus + 1);
            nm::pak_menu_focus_row() = next_f;
            if (next_f >= 5) {
                nm::pak_menu_focus_row() = 0;
            }
        }
        if ((nm::view::EditorStateView(editor).repeating() & 0x200u) != 0u) {
            s32 prev_f = (s32)(u8)nm::pak_menu_focus_row() - 1;
            nm::pak_menu_focus_row() = (s8)prev_f;
            if ((prev_f & 0x80) != 0) {
                nm::pak_menu_focus_row() = 4;
            }
        }
        if ((nm::view::EditorStateView(editor).pressed() & 0x1000u) != 0u && nm::pak_menu_focus_row() != 4) {
            nm::pak_menu_focus_row() = 4;
        }

        s8 cur_focus = nm::pak_menu_focus_row();
        if (cur_focus != old_focus) {
            native::menu_play_sound_panned(0x401, 0x80);
            native::gwm_menu_widget_command(1, (s32)old_focus + 0x27, 8, -0x808081, 0, 0);
            s8 f4 = nm::pak_menu_focus_row();
            native::gwm_menu_widget_command(1, (s32)f4 + 0x27, 8, -1, 0, 0);
        }

        u16 pressed_4 = nm::view::EditorStateView(editor).pressed();
        s32 pressed_a = (s32)(pressed_4 & 0x8000u);
        if (pressed_a != 0) {
            native::menu_play_sound_panned(0x402, 0x80);
            // Save and exit: pack every slot, write to the pak, report any error.
            if ((s32)nm::pak_menu_focus_row() == 4) {
                for (s32 edit_id = 0xA01; edit_id < 0xA13; edit_id += 1) {
                    native::roster_pack_one(edit_id);
                }
                for (s32 pak_id = 0xB01; pak_id < 0xB13; pak_id += 1) {
                    native::roster_pack_one(pak_id);
                }
                s32 save_res = native::gea_save_created_superstars_to_pak(0);
                if (save_res != 0) {
                    native::glc2_show_page_dialog(save_res, 0);
                } else {
                    native::roster_save_one(0xA01);
                    native::glc_fill_default_title_holders(0);
                    nm::pak_page_step() = 3;
                }
                // Other commands: slide the buttons aside and hand focus to the slot grid.
            } else {
                nm::page_input_delay() = 5;
                for (s32 i = 0; i < 5; i += 1) {
                    s8 f5 = nm::pak_menu_focus_row();
                    if (i == (s32)f5) {
                        native::gwm_widget_glide_to(1, i + 0x27, 5, 200.0f, 52.0f, 0);
                    } else {
                        native::gwm_menu_widget_command(1, i + 0x27, 0xF, 5, 0, 0);
                    }
                }

                native::gwm_widget_glide_by(1, 1, 5, 0.0f, 35.0f, 0);
                native::gwm_widget_glide_by(1, 2, 5, 0.0f, 35.0f, 0);
                for (s32 j = 0; j < 0x24; j += 1) {
                    native::gwm_widget_glide_by(1, j + 3, 5, 0.0f, 35.0f, 0);
                }

                s32 pg7 = nm::view::EditorStateView(editor).page();
                nm::view::EditorPageView(pg7).cursor() = 0;
                s32 pg8 = nm::view::EditorStateView(editor).page();
                s32 cur7 = nm::view::EditorPageView(pg8).cursor();
                native::gwm_menu_widget_command(1, cur7 + 3, 8, -1, 0, 0);

                s32 sname = native::menu_superstar_short_name(0xA01, 0);
                native::otf_select_page_name_of_superstar(0xA01);
                if (native::str_length(sname) == 0) {
                    sname = nm::pak_box_blank_name_text();
                }

                s8 f6 = nm::pak_menu_focus_row();
                s32 last_widget;
                if (f6 == 0 || f6 == 3) {
                    native::gwm_make_outline_widget(1, 0x2F, 0xA0, 0x4E, 0xE6, 0xE, 1, 0xFFFFFF, -1, -1);
                    native::gwm_menu_widget_command(1, 0x2F, 0x10, 0xA, 0, 0);
                    native::gwm_make_text_widget(1, 0x31, 0x32, 0x48, 0xC, 0xC, sname, 9, -1, -1);
                    last_widget = 0x31;
                } else {
                    native::gwm_make_outline_widget(1, 0x2F, 0xA0, 0x44, 0xE6, 0xE, 1, 0xFF0000, -1, -1);
                    native::gwm_make_outline_widget(1, 0x30, 0xA0, 0x58, 0xE6, 0xE, 1, 0xC8FF, -1, -1);
                    native::gwm_menu_widget_command(1, 0x2F, 0x10, 0xA, 0, 0);
                    native::gwm_menu_widget_command(1, 0x30, 0x10, 0xA, 0, 0);
                    native::gwm_make_text_widget(1, 0x31, 0x32, 0x3E, 0xC, 0xC, sname, 9, -1, -1);
                    native::gwm_menu_widget_command(1, 0x31, 8, -0x10000, 0, 0);
                    native::gwm_menu_widget_command(1, 0x31, 0x10, 0xA, 0, 0);
                    native::gla_make_picture_widget(1, 0x36, 0xA0, 0x4E, 0x30, 8, 0x49B3, 0x49B2, -1, -1, 0);
                    native::gwm_menu_widget_command(1, 0x36, 0x28, 0, 0, 0);
                    last_widget = 0x36;
                }
                native::gwm_menu_widget_command(1, last_widget, 0x10, 0xA, 0, 0);
                enter_choice_state_1(0xA01);
            }
        } else {
            s32 pressed_b = (s32)(pressed_4 & 0x4000u);
            if (pressed_b != 0) {
                exit_pak_page_cancel();
            }
        }
        return;
    }

    s32 choice_valid = ((u32)(has_choice - 1u) < 2u) ? 1 : 0;
    if (choice_valid == 0) {
        return;
    }

    // A command is active: move over the slot grid (nine per column, wrapping).
    s32 pg9 = nm::view::EditorStateView(editor).page();
    u16 rep3 = nm::view::EditorStateView(editor).repeating();
    s32 old_cursor = nm::view::EditorPageView(pg9).cursor();
    if ((rep3 & 0x400u) != 0u) {
        nm::view::EditorPageView(pg9).cursor() = old_cursor + 1;
        s32 pg10 = nm::view::EditorStateView(editor).page();
        s32 c = nm::view::EditorPageView(pg10).cursor();
        if (c == ((c / 9) * 9)) {
            nm::view::EditorPageView(pg10).cursor() = c - 9;
        }
    }
    if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0u) {
        s32 pg11 = nm::view::EditorStateView(editor).page();
        nm::view::EditorPageView(pg11).cursor() = nm::view::EditorPageView(pg11).cursor() - 1;
        s32 pg12 = nm::view::EditorStateView(editor).page();
        s32 c = nm::view::EditorPageView(pg12).cursor();
        s32 c_p9 = c + 9;
        if (((c_p9 / 9) * 9) == (c_p9 - 8)) {
            nm::view::EditorPageView(pg12).cursor() = c_p9;
        }
    }
    if ((nm::view::EditorStateView(editor).repeating() & 0x100u) != 0u) {
        s32 pg13 = nm::view::EditorStateView(editor).page();
        nm::view::EditorPageView(pg13).cursor() = nm::view::EditorPageView(pg13).cursor() + 9;
        s32 pg14 = nm::view::EditorStateView(editor).page();
        s32 c = nm::view::EditorPageView(pg14).cursor();
        if (c >= 0x24) {
            nm::view::EditorPageView(pg14).cursor() = c - 0x24;
        }
    }
    if ((nm::view::EditorStateView(editor).repeating() & 0x200u) != 0u) {
        s32 pg15 = nm::view::EditorStateView(editor).page();
        nm::view::EditorPageView(pg15).cursor() = nm::view::EditorPageView(pg15).cursor() - 9;
        s32 pg16 = nm::view::EditorStateView(editor).page();
        s32 c = nm::view::EditorPageView(pg16).cursor();
        if (c < 0) {
            nm::view::EditorPageView(pg16).cursor() = c + 0x24;
        }
    }

    // Cursor moved: update the highlight and the name label for the slot under it.
    s32 pg17 = nm::view::EditorStateView(editor).page();
    s32 new_cursor = nm::view::EditorPageView(pg17).cursor();
    if (new_cursor != old_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        native::misc_wait_for_graphics_thread();
        native::gwm_menu_widget_command(1, old_cursor + 3, 8, -0x808081, 0, 0);

        s32 pg18 = nm::view::EditorStateView(editor).page();
        s32 c16 = nm::view::EditorPageView(pg18).cursor();
        native::gwm_menu_widget_command(1, c16 + 3, 8, -1, 0, 0);

        s32 pg19 = nm::view::EditorStateView(editor).page();
        s32 c17 = nm::view::EditorPageView(pg19).cursor();
        s32 below_18 = (c17 < 0x12) ? 1 : 0;
        s32 slot_id = (below_18 != 0) ? (c17 + 0xA01) : (c17 + 0xAEF);
        s32 sname = native::menu_superstar_short_name(slot_id, 0);
        native::otf_select_page_name_of_superstar(slot_id);
        nm::row_slide_table() = (u8)native::gcf_superstar_in_saved_story(slot_id);
        if (native::str_length(sname) == 0) {
            sname = nm::pak_box_blank_name_text();
        }

        s32 label_wid;
        if ((s32)nm::pak_menu_has_choice() == 1) {
            s8 f7 = nm::pak_menu_focus_row();
            if (f7 == 0 || f7 == 3) {
                native::gwm_make_text_widget(1, 0x31, 0x32, 0x48, 0xC, 0xC, sname, 9, -1, -1);
            } else {
                native::gwm_make_text_widget(1, 0x31, 0x32, 0x3E, 0xC, 0xC, sname, 9, -1, -1);
                native::gwm_menu_widget_command(1, 0x31, 8, -0x10000, 0, 0);
            }
            label_wid = 0x31;
        } else {
            native::gwm_make_text_widget(1, 0x32, 0x32, 0x52, 0xC, 0xC, sname, 9, -1, -1);
            native::gwm_menu_widget_command(1, 0x32, 8, -0xFF3701, 0, 0);
            label_wid = 0x32;
        }
        native::gwm_menu_widget_command(1, label_wid, 0, 0x8005, -0x64, 0);
    }

    // A: pick the source slot, or (copy/swap) the destination slot.
    u16 pressed_5 = nm::view::EditorStateView(editor).pressed();
    if ((pressed_5 & 0x8000u) != 0u) {
        if (nm::pak_menu_has_choice() == 1u) {
            s32 pg20 = nm::view::EditorStateView(editor).page();
            s32 c18 = nm::view::EditorPageView(pg20).cursor();
            s32 chosen = (c18 < 0x12) ? (c18 + 0xA01) : (c18 + 0xAEF);
            nm::pak_menu_chosen_id() = chosen;
            s32 sname = native::menu_superstar_short_name(nm::pak_menu_chosen_id(), 0);
            if (native::str_length(sname) == 0) {
                native::menu_play_sound_panned(0x86, 0x80);
                return;
            }

            s8 f8 = nm::pak_menu_focus_row();
            s32 f_below_3 = ((s32)f8 < 3) ? 1 : 0;
            if (f_below_3 == 0) {
                if (f8 == 3) {
                    u8 in_story = nm::row_slide_table();
                    if (in_story != 0u) {
                        native::menu_play_sound_panned(0x86, 0x80);
                        return;
                    }
                    native::menu_play_sound_panned(0x402, 0x80);
                    native::glc2_show_page_dialog(1, 2);
                }
            } else if (f8 <= 0) {
                if (f8 == 0) {
                    native::menu_play_sound_panned(0x402, 0x80);
                    s32 cid = nm::pak_menu_chosen_id();
                    native::chs_load_superstar_into_editor(editor, cid, 0);
                    s32 nsw = static_cast<s32>(nm::view::EditorStateView(editor).next_screen_words());
                    *P<s32>(nsw) = -2;
                    s32 new_sup = nm::pak_menu_chosen_id();
                    nm::view::EditorStateView(editor).state_260() = 0;
                    nm::view::EditorStateView(editor).costume() = 0;
                    nm::view::EditorStateView(editor).edit_mode() = 0;
                    nm::view::EditorStateView(editor).superstar() = new_sup;
                    native::gwm_menu_widget_command(1, 0x2F, 0x12, 5, 0, 0);
                    native::gwm_menu_widget_command(1, 0x30, 0x12, 5, 0, 0);
                    native::gwm_menu_widget_command(1, 0x31, 0xF, 5, 0, 0);
                    nm::ref<s8>(nm::addr::pak_menu_superstar_loaded) = 1;
                    nm::pak_page_step() = 5;
                }
            } else {
                native::menu_play_sound_panned(0x402, 0x80);
                if (nm::row_slide_table() != 0u && nm::pak_menu_focus_row() == 2) {
                    native::menu_play_sound_panned(0x86, 0x80);
                    return;
                }
                native::otf_select_page_name_of_superstar(nm::pak_menu_chosen_id());
                if (native::str_length(sname) == 0) {
                    sname = nm::pak_box_blank_name_text();
                }
                native::gwm_make_text_widget(1, 0x32, 0x32, 0x52, 0xC, 0xC, sname, 9, -1, -1);
                native::gwm_menu_widget_command(1, 0x32, 8, -0xFF3701, 0, 0);
                native::gwm_menu_widget_command(1, 0x32, 0x10, 0xA, 0, 0);
                nm::pak_menu_has_choice() = 2u;
            }
        } else {
            s32 pg21 = nm::view::EditorStateView(editor).page();
            s32 c19 = nm::view::EditorPageView(pg21).cursor();
            s32 target_id = (c19 < 0x12) ? (c19 + 0xA01) : (c19 + 0xAEF);
            s32 chosen_3 = nm::pak_menu_chosen_id();
            if (chosen_3 == target_id) {
                native::menu_play_sound_panned(0x86, 0x80);
                return;
            }
            u8 in_story = nm::row_slide_table();
            if (in_story != 0u) {
                native::menu_play_sound_panned(0x86, 0x80);
                return;
            }

            nm::pak_menu_target_id() = target_id;
            native::menu_play_sound_panned(0x402, 0x80);
            s8 f9 = nm::pak_menu_focus_row();
            if (f9 == 1) {
                s32 tgt_sname = native::menu_superstar_short_name(nm::pak_menu_target_id(), 0);
                if (native::str_length(tgt_sname) != 0) {
                    native::glc2_show_page_dialog(5, 2);
                } else {
                    native::qcs_copy_all_costumes(target_id, nm::pak_menu_chosen_id());
                    s32 sname = native::menu_superstar_short_name(nm::pak_menu_target_id(), 0);
                    if (native::str_length(sname) == 0) {
                        sname = nm::pak_box_blank_name_text();
                    }
                    s32 pg31 = nm::view::EditorStateView(editor).page();
                    s32 c27 = nm::view::EditorPageView(pg31).cursor();
                    s32 col_x12 = (c27 % 9) * 0xC;
                    s32 box_x = col_x12 + 0x77;
                    native::misc_wait_for_graphics_thread();

                    s32 pg32 = nm::view::EditorStateView(editor).page();
                    s32 c28 = nm::view::EditorPageView(pg32).cursor();
                    rebuild_slot_box(c28, box_x, sname, 0x45, 0x4A1A, 0x4A19, -1);

                    s32 pg33 = nm::view::EditorStateView(editor).page();
                    s32 c29 = nm::view::EditorPageView(pg33).cursor();
                    native::gwm_menu_widget_command(1, c29 + 3, 0, 0x8005, 0, 0);
                    finish_cmd_and_choice_1(0x32, 0xF, 5);
                }
            } else {
                if (f9 == 2) {
                    native::chs_swap_superstar_records(nm::pak_menu_chosen_id(), target_id);
                    s32 sname5 = native::menu_superstar_short_name(target_id, 0);
                    s32 pic_off = 0;
                    if (native::str_length(sname5) == 0) {
                        sname5 = nm::pak_box_blank_name_text();
                        pic_off = 2;
                    }
                    s32 pg22 = nm::view::EditorStateView(editor).page();
                    s32 c20 = nm::view::EditorPageView(pg22).cursor();
                    s32 removed_ids[2] = { nm::pak_menu_chosen_id(), target_id };
                    s32 col3 = c20 % 9;
                    s32 col_x12 = col3 * 0xC;
                    s32 box_x3 = col_x12 + 0x77;

                    clear_removed_ally_refs_host(removed_ids, 2);
                    native::misc_wait_for_graphics_thread();

                    s32 pg23 = nm::view::EditorStateView(editor).page();
                    s32 c21 = nm::view::EditorPageView(pg23).cursor();
                    rebuild_slot_box(c21, box_x3, sname5, 0x45, (s32)(s16)(pic_off + 0x4A1A), (s32)(s16)(pic_off + 0x4A19), -1);

                    s32 pg24 = nm::view::EditorStateView(editor).page();
                    s32 c22 = nm::view::EditorPageView(pg24).cursor();
                    native::gwm_menu_widget_command(1, c22 + 3, 0, 0x8005, 0, 0);

                    s32 pg25 = nm::view::EditorStateView(editor).page();
                    s32 c23 = nm::view::EditorPageView(pg25).cursor();
                    native::gwm_menu_widget_command(1, c23 + 3, 8, -1, 0, 0);

                    s32 chosen_5 = nm::pak_menu_chosen_id();
                    s32 pg26 = nm::view::EditorStateView(editor).page();
                    s32 chosen_cur = (chosen_5 < 0xB01) ? (chosen_5 - 0xA01) : (chosen_5 - 0xAEF);
                    s32 id_6 = nm::pak_menu_chosen_id();
                    nm::view::EditorPageView(pg26).cursor() = chosen_cur;
                    s32 sname6 = native::menu_superstar_short_name(id_6, 0);
                    s32 pic_off2 = 0;
                    if (native::str_length(sname6) == 0) {
                        sname6 = nm::pak_box_blank_name_text();
                        pic_off2 = 2;
                    }

                    s32 pg27 = nm::view::EditorStateView(editor).page();
                    s32 c24 = nm::view::EditorPageView(pg27).cursor();
                    s32 row8 = c24 / 9;
                    s32 box_x4 = ((c24 % 9) * 0xC) + 0x77;
                    rebuild_slot_box(c24, box_x4, sname6, 5, (s32)(s16)(pic_off2 + 0x4A1A), (s32)(s16)(pic_off2 + 0x4A19), -1);

                    s32 pg28 = nm::view::EditorStateView(editor).page();
                    s32 c25 = nm::view::EditorPageView(pg28).cursor();
                    native::gwm_menu_widget_command(1, c25 + 3, 0, 0x8005, 0, 0);

                    s32 pg29 = nm::view::EditorStateView(editor).page();
                    s32 c26 = nm::view::EditorPageView(pg29).cursor();
                    native::gwm_menu_widget_command(1, c26 + 3, 8, -0x808081, 0, 0);

                    s32 pg30 = nm::view::EditorStateView(editor).page();
                    s32 tgt_cur = (target_id < 0xB01) ? (target_id - 0xA01) : (target_id - 0xAEF);
                    nm::view::EditorPageView(pg30).cursor() = tgt_cur;
                }
                finish_cmd_and_choice_1(0x32, 0xF, 5);
            }
        }
    } else {
        // B: go back one level (to the source pick, or to the command buttons).
        s32 pressed_b2 = (s32)(pressed_5 & 0x4000u);
        if (pressed_b2 != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            if ((s32)nm::pak_menu_has_choice() == 1) {
                nm::page_input_delay() = 5;
                s32 btn_x = 0x34;
                for (s32 k = 0; k < 5; k += 1) {
                    s8 f10 = nm::pak_menu_focus_row();
                    if (k == (s32)f10) {
                        native::gwm_widget_glide_to(1, k + 0x27, 5, (f32)btn_x, 205.0f, 0);
                    } else {
                        native::gwm_menu_widget_command(1, k + 0x27, 0x10, 0xA, 0, 0);
                    }
                    btn_x += 0x36;
                }

                native::gwm_widget_glide_by(1, 1, 5, 0.0f, -35.0f, 0);
                native::gwm_widget_glide_by(1, 2, 5, 0.0f, -35.0f, 0);
                for (s32 idx = 0; idx < 0x24; idx += 1) {
                    native::gwm_widget_glide_by(1, idx + 3, 5, 0.0f, -35.0f, 0);
                }

                native::gwm_menu_widget_command(1, 0x2F, 0x12, 5, 0, 0);
                native::gwm_menu_widget_command(1, 0x30, 0x12, 5, 0, 0);
                native::gwm_menu_widget_command(1, 0x31, 0xF, 5, 0, 0);

                s32 pg34 = nm::view::EditorStateView(editor).page();
                s32 c30 = nm::view::EditorPageView(pg34).cursor();
                native::gwm_menu_widget_command(1, c30 + 3, 8, -0x808081, 0, 0);
                native::gwm_menu_widget_command(1, 0x36, 0x12, 5, 0, 0);

                nm::row_slide_table() = (u8)native::gcf_superstar_in_saved_story(0xFFF);
                nm::pak_menu_has_choice() = 0u;
            } else {
                native::gwm_menu_widget_command(1, 0x32, 0xF, 5, 0, 0);

                s32 pg35 = nm::view::EditorStateView(editor).page();
                s32 c31 = nm::view::EditorPageView(pg35).cursor();
                native::gwm_menu_widget_command(1, c31 + 3, 8, -0x808081, 0, 0);

                s32 chosen_6 = nm::pak_menu_chosen_id();
                s32 pg36 = nm::view::EditorStateView(editor).page();
                nm::view::EditorPageView(pg36).cursor() = (chosen_6 < 0xB01) ? (chosen_6 - 0xA01) : (chosen_6 - 0xAEF);

                s32 pg37 = nm::view::EditorStateView(editor).page();
                s32 c32 = nm::view::EditorPageView(pg37).cursor();
                finish_cmd_and_choice_1(c32 + 3, 8, -1);
            }
        }
    }
}

} // namespace native
