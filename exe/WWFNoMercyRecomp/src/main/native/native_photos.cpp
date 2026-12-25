// native_photos.cpp -- native overrides for extended 0..255 photo TEX/CI4/TLUT file resolution
// migrated from mod/gen/patches.py:
//   photos_edit_slot_preview  (func_80110B30)
//   photos_match_card_row     (func_8012BBB0)
//   photos_championship_panel (func_80123588)
//   photos_caw_main_preview   (func_80109954)
//
// Registered in tools/lift/native_overrides.json ("tier": "native").
// Groups: three helpers that map an extended photo number (0..255) to its texture, CI4 and palette
// file numbers, followed by the menu draw routines that use them (edit-slot preview, match card row,
// championship panel, edit main preview and the VS screen panel).
#ifndef LIFT_BUILT_WITH_FWRAPV
#error "native_photos.cpp must be compiled with -fwrapv -fno-strict-aliasing -ffp-contract=off"
#endif
#include <cstdint>
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_belts.h"
#include "native_roster.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_pack_logos.h"
#include "nm_custom_groups.h"

extern "C" {
void func_8000A3B8(uint8_t* rdram, recomp_context* ctx);
void func_800DABC0(uint8_t* rdram, recomp_context* ctx);
void func_8011C004(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
}

namespace {

// File number of the full-colour photo texture for photo p: the game's own range for 0..99, then two
// extension file ranges for 100..127 and 128..255.
inline u16 photo_tex_file(u32 p) {
    if (p < 100u) return static_cast<u16>(0x45B3u + p);
    if (static_cast<u32>(p + 0x45B3u) < 0x45B3u + 128u) return static_cast<u16>(0x4C03u + (p - 100u));
    return static_cast<u16>(0x7C00u + (p - 128u));
}

// File number of the CI4 (small menu) photo picture; the argument is twice the photo number. Same
// three ranges as photo_tex_file.
inline s32 photo_ci4_file(u32 two_p) {
    const u32 rd = two_p + 0x4AAEu;
    if (two_p < 200u) return static_cast<s32>(static_cast<s16>(rd));
    if (rd < 0x4AAEu + 256u) return static_cast<s32>(static_cast<s16>(two_p + 0x4C20u - 200u));
    return static_cast<s32>(static_cast<s16>(two_p + 0x7C81u - 256u));
}

// File number of the palette that goes with photo_ci4_file's picture.
inline s32 photo_tlut_file(u32 two_p) {
    const u32 rd = two_p + 0x4AADu;
    if (two_p < 200u) return static_cast<s32>(static_cast<s16>(rd));
    if (rd < 0x4AADu + 256u) return static_cast<s32>(static_cast<s16>(two_p + 0x4C1Fu - 200u));
    return static_cast<s32>(static_cast<s16>(two_p + 0x7C80u - 256u));
}

// Host-buffer mirror of pmc_copy_superstar_list_name.
inline void photos_copy_superstar_list_name_host(s32 index, u8* out, size_t cap) {
    if (out == nullptr || cap == 0) return;
    const s32 data = native::qcs_load_page_text_file(0x4A55);
    const u8 count = nm::view::DataTableHeaderView(data).count_byte();
    if (index < 0) {
        out[0] = count;
        return;
    }
    if (index >= static_cast<s32>(count)) {
        native::eng_format_string_host(out, cap, static_cast<s32>(nm::addr::rom_label_error), 0, 0);
        return;
    }
    P<u8> p(static_cast<u32>(data + 9));
    for (s32 i = index; i != 0; --i) {
        p += 1;
        while (*p != 0) {
            p += 1;
        }
        p += 1;
    }
    out[0] = *p;
    u32 str = (p + 1).a;
    size_t k = 1;
    while (k + 1 < cap) {
        const u8 ch = *P<u8>(str++);
        out[k++] = ch;
        if (ch == 0) return;
    }
    out[cap - 1] = 0;
}

// Host-buffer mirror of gea_music_entry_by_id / gea_video_entry_by_id (count = 0, unlocked = null).
inline s32 photos_copy_av_entry_by_id_host(s32 file_id, s32 id, u8* out, size_t cap) {
    const u32 file = static_cast<u32>(native::qcs_load_page_text_file(file_id));
    u32 p = file + 9u;
    const s32 total = static_cast<s32>(nm::view::DataTableHeaderView(file).count_byte());
    s32 i = 0;
    s32 visible_idx = 0;
    while (i < total) {
        const s32 entry_id = static_cast<s32>(*P<u8>(p));
        if (id == entry_id) {
            break;
        }
        ++visible_idx;
        ++p;
        while (*P<u8>(p) != 0) {
            ++p;
        }
        ++p;
        ++i;
    }
    if (i != total && out != nullptr && cap > 0) {
        out[0] = *P<u8>(p);
        u32 str = p + 1u;
        size_t k = 1;
        while (k + 1 < cap) {
            const u8 ch = *P<u8>(str++);
            out[k++] = ch;
            if (ch == 0) return visible_idx;
        }
        out[cap - 1] = 0;
    } else if (out != nullptr && cap > 1) {
        out[0] = 0;
        const char* label = "Custom";
        size_t k = 1;
        while (k + 1 < cap && label[k - 1] != '\0') {
            out[k] = static_cast<u8>(label[k - 1]);
            ++k;
        }
        out[k] = 0;
    }
    return visible_idx;
}

// Host-span equivalent of brc_fill_quad_vertices_from_spans.
inline void photos_fill_quad_vertices_from_spans(u32 v, s32 x0_s, s32 x1_s, s32 y0_s, s32 y1_s, s32 s0, s32 t0, s32 s1, s32 t1) {
    const u16 x0 = static_cast<u16>(x0_s);
    const u16 x1 = static_cast<u16>(x1_s);
    const u16 y0 = static_cast<u16>(y0_s);
    const u16 y1 = static_cast<u16>(y1_s);
    const s16 sf0 = static_cast<s16>(s0 << 5);
    const s16 sf1 = static_cast<s16>(s1 << 5);
    const s16 tf0 = static_cast<s16>(t0 << 5);
    const s16 tf1 = static_cast<s16>(t1 << 5);
    nm::view::VertexView(v)[0].x() = x0; nm::view::VertexView(v)[0].y() = y0; nm::view::VertexView(v)[0].z() = 0; nm::view::VertexView(v)[0].s() = sf0; nm::view::VertexView(v)[0].t() = tf0;
    nm::view::VertexView(v)[1].x() = x1; nm::view::VertexView(v)[1].y() = y0; nm::view::VertexView(v)[1].z() = 0; nm::view::VertexView(v)[1].s() = sf1; nm::view::VertexView(v)[1].t() = tf0;
    nm::view::VertexView(v)[2].x() = x0; nm::view::VertexView(v)[2].y() = y1; nm::view::VertexView(v)[2].z() = 0; nm::view::VertexView(v)[2].s() = sf0; nm::view::VertexView(v)[2].t() = tf1;
    nm::view::VertexView(v)[3].x() = x1; nm::view::VertexView(v)[3].y() = y1; nm::view::VertexView(v)[3].z() = 0; nm::view::VertexView(v)[3].s() = sf1; nm::view::VertexView(v)[3].t() = tf1;
}

// Host-DL equivalent of cfg_load_tinted_menu_picture.
inline s32 photos_load_tinted_menu_picture_dl(u32& dl, s32 points, s32 file, s32& out_w, s32& out_h, u8 palette, u8 alpha, s32 tint) {
    const nm::PictureData pd = native::menu_text_picture_data_native(file & 0xFFFF);
    const u32 pic = static_cast<u32>(pd.picture);
    if (pic == 0u) {
        return 0;
    }
    const u32 gfx = dl;
    nm::view::GfxView(gfx)[0].w0() = (s32)0xFC5196A3u; nm::view::GfxView(gfx)[0].w1() = 0x112CFE7F;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xE3000C00u; nm::view::GfxView(gfx)[1].w1() = 0x00080000;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xE200001Cu; nm::view::GfxView(gfx)[2].w1() = 0x00504240;
    nm::view::GfxView(gfx)[3].w0() = (s32)0xFB000000u; nm::view::GfxView(gfx)[3].w1() = 0x000000FF;

    native::brc_palette_brightest_and_grey(pd.palette, 0, 0.3333f);
    native::ui_set_quad_colour_from_table(points, static_cast<s32>((tint >= 0) ? tint : 4));

    u32 prim_rgb;
    switch (tint) {
    case 2:  prim_rgb = 0xF9F9F900u; break;
    case 3:  prim_rgb = 0x00DF9F00u; break;
    case 4:  prim_rgb = 0x6E00DF00u; break;
    case 6:  prim_rgb = 0xD6000600u; break;
    default: prim_rgb = 0xFF00FF00u; break;
    }

    nm::view::GfxView(gfx)[4].w0() = (s32)0xFA000000u; nm::view::GfxView(gfx)[4].w1() = (s32)((u32)alpha | prim_rgb);
    nm::view::GfxView(gfx)[5].w0() = (s32)0xE3001001u; nm::view::GfxView(gfx)[5].w1() = 0x0000C000;
    nm::view::GfxView(gfx)[6].w0() = (s32)0xFD100000u; nm::view::GfxView(gfx)[6].w1() = ((s32)((u32)palette << 24) >> 19) + (s32)nm::addr::menu_tint_palettes;
    nm::view::GfxView(gfx)[7].w0() = (s32)0xE8000000u; nm::view::GfxView(gfx)[7].w1() = 0;
    nm::view::GfxView(gfx)[8].w0() = (s32)0xF5000100u; nm::view::GfxView(gfx)[8].w1() = 0x07000000;
    nm::view::GfxView(gfx)[9].w0() = (s32)0xE6000000u; nm::view::GfxView(gfx)[9].w1() = 0;
    nm::view::GfxView(gfx)[10].w0() = (s32)0xF0000000u; nm::view::GfxView(gfx)[10].w1() = 0x0703C000;
    nm::view::GfxView(gfx)[11].w0() = (s32)0xE7000000u; nm::view::GfxView(gfx)[11].w1() = 0;
    nm::view::GfxView(gfx)[12].w0() = (s32)0xFD700000u; nm::view::GfxView(gfx)[12].w1() = pd.pixels;
    nm::view::GfxView(gfx)[13].w0() = (s32)0xF5700000u; nm::view::GfxView(gfx)[13].w1() = 0x07080200;
    nm::view::GfxView(gfx)[14].w0() = (s32)0xE6000000u; nm::view::GfxView(gfx)[14].w1() = 0;

    const s32 w = nm::view::PictureFileView(pic).width();
    const s32 h = nm::view::PictureFileView(pic).height();
    const u32 dxt_div = static_cast<u32>(w) >> 4;
    const s32 dxt_num = (dxt_div != 0u) ? (static_cast<s32>(dxt_div) + 0x7FF) : 0x800;
    s32 texels = (((w * h) + 3) >> 2) - 1;
    if (texels >= 0x800) {
        texels = 0x7FF;
    }
    const s32 dxt = (dxt_div != 0u) ? (LIFT_DIV(dxt_num, static_cast<s32>(dxt_div)) & 0xFFF) : (dxt_num & 0xFFF);

    nm::view::GfxView(gfx)[15].w0() = (s32)0xF3000000u;
    nm::view::GfxView(gfx)[15].w1() = (s32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt);
    nm::view::GfxView(gfx)[16].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[16].w1() = 0;
    nm::view::GfxView(gfx)[17].w0() = (s32)((((((w >> 1) + 7) >> 3) & 0x1FF) << 9) | 0xF5600000u);
    nm::view::GfxView(gfx)[17].w1() = 0x00080200;
    nm::view::GfxView(gfx)[18].w0() = (s32)0xF2000000u;
    nm::view::GfxView(gfx)[18].w1() = (s32)(((((w - 1) * 4) & 0xFFF) << 12) | (((h - 1) * 4) & 0xFFF));

    out_w = w;
    out_h = h;

    nm::view::GfxView(gfx)[19].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[19].w1() = 0;
    dl = gfx + 0xA0u;
    return 1;
}

// Host equivalent of misc_wave_table_offsets.
inline void photos_wave_table_offsets(s32 phase, s32& x0, s32& x1, s32& y0, s32& y1) {
    const s32 p3 = phase - 3;
    const s32 p4 = p3 - 1;
    x0 = -static_cast<s32>(nm::ref<s32>(nm::addr::wobble_table + static_cast<u32>((phase & 0xF) * 4)));
    x1 = static_cast<s32>(nm::ref<s32>(nm::addr::wobble_table + static_cast<u32>((p3 & 0xF) * 4)));
    y0 = -static_cast<s32>(nm::ref<s32>(nm::addr::wobble_table + static_cast<u32>((p4 & 0xF) * 4)));
    y1 = static_cast<s32>(nm::ref<s32>(nm::addr::wobble_table + static_cast<u32>(((p4 - 3) & 0xF) * 4)));
}

// Host-DL equivalent of htm_draw_label_quad.
inline s32 photos_draw_label_quad_dl(u32& dl, s32 points, s32 picture, s32 wx0, s32 wx1, s32 wy0, s32 wy1, s32 corner_mode, s32 lit) {
    const s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::GfxView(dl).w0() = 0x01004008;
    nm::view::GfxView(dl).w1() = native::os_virtual_to_physical(vtx_cur);
    dl += 8u;

    const s32 first_idx = (static_cast<s32>(static_cast<s8>(corner_mode)) != 1) ? 2 : 0;
    const s32 growth = (lit == 1) ? 2 : 0;
    const f64 d3 = nm::f64_3_3();
    const f64 gd = static_cast<f64>(growth);
    s16 px[2], py[2];
    u16 ps[2], pt[2];
    for (s32 k = 0; k < 2; ++k) {
        const u32 paddr = static_cast<u32>(points + (first_idx + k) * 8);
        const s32 sx = static_cast<s32>(nm::view::VertexView(paddr).x());
        const s32 sy = static_cast<s32>(nm::view::VertexView(paddr).y());
        if (k == 0) {
            px[0] = static_cast<s16>(LIFT_TRUNC_W_D(static_cast<f64>(sx) - gd * d3));
            py[0] = static_cast<s16>(LIFT_TRUNC_W_D(static_cast<f64>(sy) - gd));
        } else {
            px[1] = static_cast<s16>(LIFT_TRUNC_W_D(static_cast<f64>(sx) + gd * d3));
            py[1] = static_cast<s16>(LIFT_TRUNC_W_D(static_cast<f64>(sy) + gd));
        }
        ps[k] = static_cast<u16>(nm::view::VertexView(paddr).z());
        pt[k] = nm::view::VertexView(paddr).flag();
    }

    const s32 vtx_cur2 = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = vtx_cur2 + 0x10;
    const s32 x0 = static_cast<s32>(px[0]) + wx0;
    const s32 y0 = static_cast<s32>(py[0]) + wy0;
    const s32 x1 = static_cast<s32>(px[1]) + wx1;
    const s32 y1 = static_cast<s32>(py[1]) + wy1;
    s32 s0, t0, s1, t1;
    if (picture != 0) {
        s0 = 0;
        t0 = 0;
        s1 = static_cast<s32>(nm::view::PictureFileView(static_cast<u32>(picture)).width());
        t1 = static_cast<s32>(nm::view::PictureFileView(static_cast<u32>(picture)).height());
    } else {
        s0 = static_cast<s32>(static_cast<s16>(ps[0])) >> 5;
        t0 = static_cast<s32>(static_cast<s16>(pt[0])) >> 5;
        s1 = static_cast<s32>(static_cast<s16>(ps[1])) >> 5;
        t1 = static_cast<s32>(static_cast<s16>(pt[1])) >> 5;
    }
    native::awa_fill_quad_vertices(vtx_cur2, x0, y0, x1, y1, s0, t0, s1, t1);
    nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
    return picture != 0 ? 1 : 0;
}

}  // namespace

namespace native {

// func_80110B30 replacement: builds the edit-mode slot list page (four slots with photo, name and
// labels) using the extended photo file numbering.
void photos_edit_slot_preview(P<void> arg0) {
    f32 cursor_x_f = 0.0f;
    f32 cursor_y_f = 0.0f;
    P<void> editor_state(0);
    P<s32> dst_ptr;
    f32 cursor_x_val;
    f32 cursor_y_val;
    s32 copy_word2;
    s32 wrestler_id;
    s32 name_wrestler_id;
    s32 copy_word3;
    s32 costume_id;
    s32 name_costume_id;
    s32 outer_bar_x;
    s32 inner_bar_x;
    s32 outer_bar_y;
    s32 inner_bar_y;
    s32 cursor_y_int;
    s32 cursor_x_int;
    s32 color_cmd_ret;
    s32 tab_highlight_ret;
    s32 cursor_cmd_ret;
    s32 final_cmd_ret;
    s32 photo_widget_id;
    s32 inner_bar_id;
    s32 outer_bar_id;
    s32 has_more_tabs;
    s32 has_more_dims;
    s32 has_more_tints;
    s32 page_cursor_ptr;
    s32 cursor_x_offset;
    s32 cursor_row_ptr;
    s32 is_view_only;
    s32 view_only_flag;
    s32 copy_word0;
    s32 bar_offset_bytes;
    s32 has_more_photos;
    s32 photo_index;
    s32 photo_pair_index;
    s32 tlut_file_id;
    s32 has_more_names;
    s32 copy_word1;
    s32 active_row;
    s32 text_widget_id;
    s32 dim_widget_id;
    s32 tint_widget_id;
    s32 dim_cmd_op;
    s32 prompt_cmd_op;
    s32 text_widget_y;
    s32 dim_cmd_arg;
    s32 tint_color;
    s32 prompt_cmd_arg;
    s32 name_widget_id;
    s32 tab_index;
    s32 photo_slot_idx;
    s32 name_slot_idx;
    s32 dim_slot_idx;
    s32 tint_tab_idx;
    s32 photo_row_y;
    s32 name_row_y;
    s32 placeholder_text_addr;
    s32 row_div_adj;
    s32 state_mode;
    s32 actor_flags;
    s32 dim_slot_flag;
    s32 slot_empty_flag;
    P<void> preview_actor_ptr;
    P<void> bar_pos_ptr;
    P<void> state_ptr;
    P<void> name_state_ptr;
    P<void> dim_state_ptr;
    P<void> cursor_state_ptr;
    P<void> final_state_ptr;
    P<void> name_flag_ptr;
    P<void> dim_flag_ptr;
    P<void> active_slot_ptr;
    P<void> src_ptr;
    P<void> name_slot_ptr;
    P<void> photo_slot_ptr;

    editor_state = arg0;
    // Reset the widget pool and page-list state, and retire the buttons of the previous page.
    native::brc_flip_widget_pool();
    nm::page_list_last_widget() = 3;
    nm::page_list_widget() = 0;
    nm::parameter_points_left() = 4;
    if (native::gwm_menu_widget_command(0, 0x2F, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x2F, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x4C, 0xF, 5, 0, 0);
    }
    tab_index = 0;
    // First visit: create the six slanted tab bars and the tab header pictures.
    if (native::gwm_menu_widget_command(0, 0x17, 0x16, 0, 0, 0) == 0) {
        do {
            outer_bar_id = tab_index + 0x17;
            bar_offset_bytes = tab_index * 8;
            bar_pos_ptr = P<s32>(nm::addr::credits_picture_table + static_cast<u32>(bar_offset_bytes));
            inner_bar_id = tab_index + 0x1D;
            tab_index += 1;
            outer_bar_x = nm::view::PairWordView(bar_pos_ptr).first() + 0xA0;
            outer_bar_y = nm::view::PairWordView(bar_pos_ptr).second() + 0x3B;
            native::cfg_make_slanted_bar_widget(0, outer_bar_id, outer_bar_x, outer_bar_y, 0);
            inner_bar_x = nm::view::PairWordView(bar_pos_ptr).first() + 0xA0;
            inner_bar_y = nm::view::PairWordView(bar_pos_ptr).second() + 0x3B;
            native::cfg_make_slanted_bar_widget(0, inner_bar_id, inner_bar_x, inner_bar_y, 0);
            native::gwm_menu_widget_command(0, inner_bar_id, 8, -0x01000000, 0, 0);
            native::gwm_widget_set_scale(0, inner_bar_id, 0.95f, 0.8f, 0);
            native::gwm_menu_widget_command(0, outer_bar_id, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, inner_bar_id, 0x10, 0xA, 0, 0);
            has_more_tabs = tab_index < 6;
        } while (has_more_tabs != 0);
        native::gla_make_picture_widget(0, 0x23, 0x50, 0x37, 0x4B, 0xF, 0x4A3A, 0x4A39, -1, -1, 0);
        native::gla_make_picture_widget(0, 0x24, 0xA0, 0x37, 0x4B, 0xF, 0x4A3C, 0x4A3B, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x25, 0xF0, 0x37, 0x4B, 0xF, 0x4A3E, 0x4A3D, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x26, 0x50, 0x43, 0x4B, 0xF, 0x4A40, 0x4A3F, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x27, 0xA0, 0x43, 0x4B, 0xF, 0x4A42, 0x4A41, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x28, 0xF0, 0x43, 0x4B, 0xF, 0x4A44, 0x4A43, -1, 0x23, 0);
        native::gwm_menu_widget_command(0, 0x23, 0x10, 0xA, 0, 3);
        native::gwm_menu_widget_command(0, 0x2D, 2, 0x1E, 0x35, 0);
        native::gwm_menu_widget_command(0, 0x2D, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x2E, 2, 0x122, 0x41, 0);
        native::gwm_menu_widget_command(0, 0x2E, 0x10, 0xA, 0, 0);
    }
    state_ptr = editor_state;
    state_mode = nm::view::EditorStateView(state_ptr).edit_kind();
    // Bottom-row buttons (not in mode 7) and the select mode for this page.
    if (state_mode != 7) {
        if (native::gwm_menu_widget_command(0, 0x2B, 0x16, 0, 0, 0) == 0) {
            native::gwm_menu_widget_command(0, 0x2B, 2, 0xFA, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x2B, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, 0x33, 2, 0x116, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x33, 0x10, 0xA, 0, 0);
        }
        state_mode = nm::view::EditorStateView(editor_state).edit_kind();
    }
    if (state_mode == 1) {
        nm::select_mode() = 0;
        state_mode = nm::view::EditorStateView(editor_state).edit_kind();
    } else {
    }
    if (state_mode == 2) {
        nm::select_mode() = 3;
    }
    native::hfs_glide_page_box_to(0, 0x50, 0x140, 0x7F);
    if (native::gwm_menu_widget_command(0, 0x36, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x36, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x35, 0xF, 5, 0, 0);
    }
    // Row labels for the four slots.
    photo_row_y = 0x64;
    native::gwm_make_text_widget(1, 0, 0x37, 0x64, 0xA, 0xB, nm::addr::caw_profile_label_0, 5, -1, -1);
    native::gwm_make_text_widget(1, 1, 0x37, 0x7F, 0xA, 0xB, nm::addr::caw_profile_label_1, 5, -1, 0);
    native::gwm_make_text_widget(1, 2, 0x37, 0x9A, 0xA, 0xB, nm::addr::caw_profile_label_2, 5, -1, 0);
    native::gwm_make_text_widget(1, 3, 0x37, 0xBA, 8, 0xB, nm::addr::caw_profile_label_3, 5, -1, 0);
    color_cmd_ret = native::gwm_menu_widget_command(1, 3, 8, -0x7D7D01, 0, 0);
    photo_slot_idx = 0;
    photo_slot_ptr = editor_state;
    // One photo widget per slot, with its frame; the picture and palette files come from the extended
    // photo helpers.
    do {
        wrestler_id = (nm::view::EditorStateView(photo_slot_ptr).move_param_0());
        costume_id = (nm::view::EditorStateView(photo_slot_ptr).move_param_4());
        photo_widget_id = photo_slot_idx + 7;
        photo_index = native::roster_photo_clamp(wrestler_id, costume_id);
        photo_pair_index = photo_index * 2;
        tlut_file_id = photo_tlut_file(static_cast<u32>(photo_pair_index));
        native::gla_make_picture_widget(1, photo_widget_id, 0x73, photo_row_y, 0x1A, 0x1A, static_cast<u16>(photo_ci4_file(static_cast<u32>(photo_pair_index))), tlut_file_id, photo_slot_idx, -1, 0x1000);
        native::gla_make_picture_widget(1, photo_slot_idx + 0xB, 0x73, photo_row_y, 0x1C, 0x1C, 0x4A94, 0x4A93, photo_widget_id, -1, 0);
        if (photo_slot_idx != 2) {
            photo_row_y += 0x1B;
        } else {
            photo_row_y += 0x20;
        }
        photo_slot_idx += 1;
        has_more_photos = photo_slot_idx < 4;
        photo_slot_ptr += 4;
    } while (has_more_photos != 0);
    // Placeholder text ("random"/"none") and frames for each slot.
    native::gwm_make_text_widget(1, 0xF, 0x9B, 0x64, 0x24, 0xB, nm::addr::rom_label_random, 6, 0, -1);
    native::gwm_make_text_widget(1, 0x10, 0x9B, 0x7F, 0x24, 0xB, nm::addr::rom_label_random, 6, 1, -1);
    native::gwm_make_text_widget(1, 0x11, 0x9B, 0x9A, 0x24, 0xB, nm::addr::rom_label_random, 6, 2, -1);
    native::gwm_make_text_widget(1, 0x12, 0x9B, 0xBA, 0x24, 0xB, nm::addr::rom_label_none, 6, 3, -1);
    native::gla_make_picture_widget(1, 0x13, 0x9B, 0x64, 0x20, 0x1C, 0x4A94, 0x4A93, 0xF, -1, 0);
    native::gla_make_picture_widget(1, 0x14, 0x9B, 0x7F, 0x20, 0x1C, 0x4A94, 0x4A93, 0x10, -1, 0);
    native::gla_make_picture_widget(1, 0x15, 0x9B, 0x9A, 0x20, 0x1C, 0x4A94, 0x4A93, 0x11, -1, 0);
    native::gla_make_picture_widget(1, 0x16, 0x9B, 0xBA, 0x20, 0x1C, 0x4A94, 0x4A93, 0x12, -1, 0);
    name_row_y = 0x5F;
    name_slot_idx = 0;
    name_widget_id = 0x17;
    name_slot_ptr = editor_state;
    // Name column: the wrestler's short name for a filled slot, or the placeholder text.
    do {
        name_state_ptr = editor_state;
        name_flag_ptr = name_state_ptr + name_slot_idx;
        slot_empty_flag = nm::view::EditorStateView(name_flag_ptr).ally_slot_468();
        if (slot_empty_flag != 0) {
            if (slot_empty_flag == 1) {
                if (name_slot_idx == 3) {
                    text_widget_id = 0x1A;
                    placeholder_text_addr = nm::addr::rom_label_none;
                    text_widget_y = name_row_y;
                } else {
                    text_widget_id = name_widget_id;
                    text_widget_y = name_row_y;
                    placeholder_text_addr = nm::addr::rom_label_random;
                }
                native::gwm_make_text_widget(1, text_widget_id, 0xB9, text_widget_y, 9, 0xB, placeholder_text_addr, 9, name_slot_idx, -1);
            }
        } else {
            name_wrestler_id = (nm::view::EditorStateView(name_slot_ptr).move_param_0());
            name_costume_id = (nm::view::EditorStateView(name_slot_ptr).move_param_4());
            const s32 short_name_addr = native::menu_superstar_short_name(name_wrestler_id, name_costume_id);
            text_widget_id = name_widget_id;
            text_widget_y = name_row_y;
            native::gwm_make_text_widget(1, text_widget_id, 0xB9, text_widget_y, 9, 0xB, short_name_addr, 9, name_slot_idx, -1);
        }
        if (name_slot_idx != 2) {
            name_row_y += 0x1B;
        } else {
            name_row_y += 0x20;
        }
        name_widget_id += 1;
        name_slot_idx += 1;
        has_more_names = name_slot_idx < 4;
        name_slot_ptr += 4;
    } while (has_more_names != 0);
    native::gwm_make_text_widget(1, 4, 0x118, 0x64, 9, 0xB, nm::addr::caw_profile_label_4, 5, 0, -1);
    native::gwm_make_text_widget(1, 5, 0x118, 0x7F, 9, 0xB, nm::addr::caw_profile_label_5, 5, 1, -1);
    native::gwm_make_text_widget(1, 6, 0x118, 0x9A, 9, 0xB, nm::addr::caw_profile_label_6, 5, 2, -1);
    native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 3);
    dim_slot_idx = 0;
    // Hide or grey out the parts of each row that do not apply to its slot state.
    do {
        dim_state_ptr = editor_state;
        dim_flag_ptr = dim_state_ptr + dim_slot_idx;
        dim_slot_flag = nm::view::EditorStateView(dim_flag_ptr).ally_slot_468();
        if (dim_slot_flag != 0) {
            dim_widget_id = dim_slot_idx + 7;
            if (dim_slot_flag == 1) {
                dim_cmd_op = 0x18;
                dim_cmd_arg = 0;
                native::gwm_menu_widget_command(1, dim_widget_id, dim_cmd_op, dim_cmd_arg, 0, 0);
            }
        } else {
            dim_widget_id = dim_slot_idx + 0xF;
            dim_cmd_op = 8;
            dim_cmd_arg = -0x808081;
            native::gwm_menu_widget_command(1, dim_widget_id, dim_cmd_op, dim_cmd_arg, 0, 0);
        }
        dim_slot_idx += 1;
        has_more_dims = dim_slot_idx < 4;
    } while (has_more_dims != 0);
    tint_tab_idx = 0;
    // Tint the tabs so the last one reads as the active tab.
    do {
        if (tint_tab_idx == 5) {
            native::gwm_menu_widget_command(0, 0x1C, 8, -0xBFBFC0, 0, 0);
            tint_widget_id = 0x22;
            tint_color = -0x5F5F60;
        } else {
            native::gwm_menu_widget_command(0, tint_tab_idx + 0x17, 8, -0x5F5F60, 0, 0);
            tint_widget_id = tint_tab_idx + 0x1D;
            tint_color = -0xBFBFC0;
        }
        native::gwm_menu_widget_command(0, tint_widget_id, 8, tint_color, 0, 0);
        tint_tab_idx += 1;
        has_more_tints = tint_tab_idx < 6;
    } while (has_more_tints != 0);
    native::gwm_menu_widget_command(0, 0x23, 0x19, 0, 0, 3);
    tab_highlight_ret = native::gwm_menu_widget_command(0, 0x28, 0x19, 1, 0, 0);
    // Cursor picture positioned on the active slot.
    cursor_state_ptr = editor_state;
    page_cursor_ptr = nm::view::EditorStateView(cursor_state_ptr).page();
    active_slot_ptr = static_cast<s32>(nm::view::EditorPageView(page_cursor_ptr).cursor()) + cursor_state_ptr;
    cursor_x_offset = static_cast<s32>(nm::view::EditorStateView(active_slot_ptr).ally_slot_468()) * 0x28;
    cursor_x_f = (f32) (cursor_x_offset + 0x73);
    cursor_row_ptr = nm::view::EditorStateView(cursor_state_ptr).page();
    active_row = nm::view::EditorPageView(cursor_row_ptr).cursor();
    if (active_row == 3) {
        cursor_y_f = 186.0f;
    } else {
        row_div_adj = active_row;
        if (active_row < 0) {
            row_div_adj = active_row + 3;
        }
        cursor_y_f = (f32) (((active_row - ((row_div_adj >> 2) * 4)) * 0x1B) + 0x64);
    }
    cursor_x_val = cursor_x_f;
    cursor_y_val = cursor_y_f;
    cursor_x_int = LIFT_TRUNC_W_S(cursor_x_val);
    cursor_y_int = LIFT_TRUNC_W_S(cursor_y_val);
    native::gla_make_picture_widget(0, 0xA, cursor_x_int, cursor_y_int, 0x32, 0x32, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    cursor_cmd_ret = native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);
    // Preview actor flags, input delay and the view-only prompt.
    final_state_ptr = editor_state;
    preview_actor_ptr = P<void>(nm::view::EditorStateView(final_state_ptr).actors());
    nm::view::EditorStateView(final_state_ptr).actor_draw_flags() = 0x80;
    actor_flags = nm::view::SceneActorView(preview_actor_ptr).show_request();
    nm::page_input_delay() = 0xA;
    nm::view::SceneActorView(preview_actor_ptr).show_request() = (u16) (actor_flags & 0xFFFD);
    is_view_only = (s32) (nm::view::EditorStateView(final_state_ptr).edit_mode()) < 2U;
    nm::editor_view_only() = static_cast<u8>(is_view_only);
    view_only_flag = is_view_only & 0xFF;
    if (view_only_flag != 0) {
        prompt_cmd_op = 0x13;
        prompt_cmd_arg = 0xA;
    } else {
        prompt_cmd_op = 0x12;
        prompt_cmd_arg = 5;
    }
    final_cmd_ret = nm_arg<s32>(native::gwm_menu_widget_command(0, 0x4A, prompt_cmd_op, prompt_cmd_arg, 0, 0));
}

// func_8012BBB0 replacement: draws one row of the match card - a framed photo for every wrestler, the
// "VS" lettering for the match type and, once the match has a result, the winner/loser markers. Photos
// use the extended texture file numbering.
void photos_match_card_row(P<P<s32>> arg0, P<void> arg1, P<void> arg2, s32 arg3) {
    const s32 lift_in_s5 = 0;
    const s32 lift_in_s6 = 0;
    const s32 lift_in_s7 = 0;
    s32 quad_x0 = 0;
    s32 quad_x1 = 0;
    s32 quad_y0 = 0;
    s32 quad_y1 = 0;
    u32 dl_cursor = 0;
    s32 pic_w = 0;
    s32 pic_h = 0;
    P<void> match_desc(0);
    s32 row_alpha = 0;
    s32 slot_count = 0;
    u32 loser_slot = 0;
    s32 loser_x_idx = 0;
    s32 loser_y_idx = 0;
    u8 outcome_mask = 0;
    s32 alpha_byte = 0;
    s32 photo_y1;
    s32 raw_x1;
    s32 raw_x0;
    s32 lose_y1;
    s32 raw_y1;
    s32 win_y1;
    s32 draw_y1;
    s32 raw_y0;
    P<P<s32>> frame_dl_ptr;
    P<P<s32>> badge_dl_ptr;
    P<P<s32>> icon_dl_ptr;
    P<P<s32>> out_dl_slot;
    P<s32> badge_y_ptr;
    P<s32> win_prim_dl;
    P<s32> lose_prim_dl;
    P<s32> badge_w_ptr;
    P<s32> icon_y_ptr;
    P<s32> frame_dl;
    P<s32> badge_dl;
    P<s32> draw_dl;
    P<s32> frame_h_ptr;
    P<s32> badge_h_ptr;
    P<s32> final_dl;
    P<s32> frame_tri_dl;
    P<s32> photo_prim_dl;
    P<s32> badge_tri_dl;
    P<s32> icon_prim_dl;
    P<s32> vs_prim_dl;
    P<s32> draw_prim_dl;
    s32 frame_vtx;
    s32 frame_vtx_fill;
    s32 badge_vtx;
    s32 badge_vtx_fill;
    s32 draw_vtx;
    s32 badge_vtx_arg;
    s32 frame_loaded;
    s32 draw_vtx_phys;
    s32 frame_vtx_phys;
    s32 base_pic_ret;
    s32 photo_idx;
    s32 badge_loaded;
    s32 badge_vtx_phys;
    s32 draw_alpha;
    s32 win_alpha;
    s32 lose_alpha;
    s32 lose_y_idx;
    s32 photo_alpha;
    s32 icon_alpha;
    s32 vs_alpha;
    s32 frame_tex_w;
    s32 badge_tex_w;
    s32 frame_tex_h;
    s32 badge_tex_h;
    s32 tag4_win_bits;
    s32 tag4_lose_bits;
    s32 case11_win_bits;
    s32 case11_lose_bits;
    s32 is_champion_slot;
    s32 vs_tex_id;
    s32 triple_tex_id;
    s32 default_tex_id;
    s32 vs_layer_idx;
    s32 slot_idx;
    s32 vs_pair_idx;
    s32 triple_layer_idx;
    s32 default_layer_idx;
    s32 winner_y_idx;
    s32 winner_x_idx;
    s32 winner_slot;
    s32 wrestler_count;
    u32 loser_slot_val;
    u32 lose_slot_val;
    P<u8> layout_entry;
    s32 init_outcome;
    s32 match_type;
    s32 vs_match_type;
    s32 outcome_rule;
    u32 outcome_case10;
    u32 outcome_triple;
    u32 outcome_4way;
    u32 outcome_tag4;
    u32 outcome_case11;
    P<void> init_desc;
    P<void> slot_desc;
    P<void> vs_desc;
    P<void> lose_y_rect;
    P<void> win_x_rect;
    P<void> win_y_rect;
    P<void> lose_x_rect;
    P<void> layout_tail;
    P<void> rule_desc;

    winner_y_idx = lift_in_s5;
    winner_x_idx = lift_in_s6;
    winner_slot = lift_in_s7;
    match_desc = arg2;
    row_alpha = arg3;
    init_desc = match_desc;
    dl_cursor = *P<u32>(arg0.a);
    init_outcome = nm::view::PresetRecordView(init_desc).kind();
    outcome_mask = init_outcome;
    // With a result recorded, work out the winner and loser slots and which layout points their
    // markers use for this match type.
    if (init_outcome != 0) {
        auto set_both_unused = [&]() {
            winner_slot = -1;
            winner_x_idx = -1;
            winner_y_idx = -1;
            loser_slot = -1U;
            loser_x_idx = -1;
            loser_y_idx = -1;
        };
        rule_desc = match_desc;
        outcome_rule = nm::view::PresetRecordView(rule_desc).mode();
        switch (outcome_rule) {
        case 0:
        case 5:
        case 6:
        case 13:
            if (outcome_mask != 3) {
                winner_slot = 1;
                if (outcome_mask == 1) {
                    winner_slot = 0;
                    winner_x_idx = 0x24;
                    winner_y_idx = 0x24;
                    loser_slot = 1;
                    loser_x_idx = 0x28;
                    loser_y_idx = 0x24;
                } else {
                    winner_x_idx = 0x28;
                    winner_y_idx = 0x24;
                    loser_x_idx = 0x24;
                    loser_slot = 0;
                    loser_y_idx = 0x24;
                }
            } else {
                set_both_unused();
            }
            break;
        case 10:
            outcome_case10 = outcome_mask;
            if (outcome_case10 != 3) {
                winner_slot = 1;
                if (outcome_case10 == 1) {
                    winner_slot = 0;
                    winner_x_idx = 0x24;
                    winner_y_idx = 0x26;
                    loser_slot = 1;
                    loser_x_idx = 0x28;
                    loser_y_idx = 0x26;
                } else {
                    winner_x_idx = 0x28;
                    winner_y_idx = 0x26;
                    loser_x_idx = 0x24;
                    loser_slot = 0;
                    loser_y_idx = 0x26;
                }
            } else {
                set_both_unused();
            }
            break;
        case 3:
        case 8:
        case 15:
            if (outcome_mask != 0xF) {
                outcome_tag4 = outcome_mask;
                tag4_win_bits = outcome_tag4 & 3;
                if (tag4_win_bits == 1) {
                    winner_slot = 0;
                    winner_x_idx = 0x22;
                    winner_y_idx = 0x24;
                    outcome_tag4 = outcome_mask;
                } else if (tag4_win_bits == 2) {
                    winner_slot = 1;
                    winner_x_idx = 0x26;
                    winner_y_idx = 0x24;
                    outcome_tag4 = outcome_mask;
                } else if (tag4_win_bits == 3) {
                    winner_slot = 2;
                    winner_x_idx = 0x2A;
                    winner_y_idx = 0x24;
                    outcome_tag4 = outcome_mask;
                }
                tag4_lose_bits = outcome_tag4 & 0xC;
                if (tag4_lose_bits == 4) {
                    loser_x_idx = 0x22;
                    loser_slot = 0;
                    loser_y_idx = 0x24;
                } else if (tag4_lose_bits == 8) {
                    loser_slot = 1;
                    loser_x_idx = 0x26;
                    loser_y_idx = 0x24;
                } else if (tag4_lose_bits == 0xC) {
                    loser_slot = 2;
                    loser_x_idx = 0x2A;
                    loser_y_idx = 0x24;
                }
            } else {
                set_both_unused();
            }
            break;
        case 11:
            if (outcome_mask != 0xF) {
                outcome_case11 = outcome_mask;
                case11_win_bits = outcome_case11 & 3;
                if (case11_win_bits == 1) {
                    winner_slot = 0;
                    winner_x_idx = 0x22;
                    winner_y_idx = 0x26;
                    outcome_case11 = outcome_mask;
                } else if (case11_win_bits == 2) {
                    winner_slot = 1;
                    winner_x_idx = 0x26;
                    winner_y_idx = 0x26;
                    outcome_case11 = outcome_mask;
                } else if (case11_win_bits == 3) {
                    winner_slot = 2;
                    winner_x_idx = 0x2A;
                    winner_y_idx = 0x26;
                    outcome_case11 = outcome_mask;
                }
                case11_lose_bits = outcome_case11 & 0xC;
                if (case11_lose_bits == 4) {
                    loser_x_idx = 0x22;
                    loser_slot = 0;
                    loser_y_idx = 0x26;
                } else if (case11_lose_bits == 8) {
                    loser_slot = 1;
                    loser_x_idx = 0x26;
                    loser_y_idx = 0x26;
                } else if (case11_lose_bits == 0xC) {
                    loser_slot = 2;
                    loser_x_idx = 0x2A;
                    loser_y_idx = 0x26;
                }
            } else {
                set_both_unused();
            }
            break;
        case 4:
        case 9:
        case 16:
            outcome_triple = outcome_mask;
            if (outcome_triple != 3) {
                winner_slot = 2;
                if (outcome_triple == 1) {
                    winner_slot = 0;
                    winner_x_idx = 0x24;
                    winner_y_idx = 0x24;
                    loser_slot = 2;
                    loser_x_idx = 0x2A;
                    loser_y_idx = 0x24;
                } else {
                    winner_x_idx = 0x2A;
                    winner_y_idx = 0x24;
                    loser_x_idx = 0x24;
                    loser_slot = 0;
                    loser_y_idx = 0x24;
                }
            } else {
                set_both_unused();
            }
            break;
        case 1:
        case 7:
        case 14:
            if (outcome_mask != 3) {
                winner_slot = 2;
                if (outcome_mask == 1) {
                    winner_slot = 0;
                    winner_x_idx = 0x24;
                    winner_y_idx = 0x24;
                    loser_slot = 2;
                    loser_x_idx = 0x28;
                    loser_y_idx = 0x24;
                } else {
                    winner_x_idx = 0x28;
                    winner_y_idx = 0x24;
                    loser_x_idx = 0x24;
                    loser_slot = 0;
                    loser_y_idx = 0x24;
                }
            } else {
                set_both_unused();
            }
            break;
        case 12:
            if (outcome_mask == 3) {
                set_both_unused();
            } else {
                winner_slot = 2;
                if (outcome_mask == 1) {
                    winner_slot = 0;
                    winner_x_idx = 0x24;
                    winner_y_idx = 0x24;
                    loser_slot = 2;
                    loser_x_idx = 0x28;
                    loser_y_idx = 0x26;
                } else {
                    winner_x_idx = 0x28;
                    winner_y_idx = 0x26;
                    loser_x_idx = 0x24;
                    loser_slot = 0;
                    loser_y_idx = 0x24;
                }
            }
            break;
        case 2:
            outcome_4way = outcome_mask;
            loser_slot = -1U;
            loser_x_idx = -1;
            loser_y_idx = -1;
            if (outcome_4way != 2) {
                if ((s32) outcome_4way < 3) {
                    if (outcome_4way == 1) {
                        winner_slot = 0;
                        winner_x_idx = 0x22;
                        winner_y_idx = 0x22;
                    }
                } else if (outcome_4way != 3) {
                    if (outcome_4way == 4) {
                        winner_slot = 3;
                        winner_x_idx = 0x2A;
                        winner_y_idx = 0x22;
                    }
                } else {
                    winner_slot = 2;
                    winner_x_idx = 0x28;
                    winner_y_idx = 0x26;
                }
            } else {
                winner_slot = 1;
                winner_x_idx = 0x24;
                winner_y_idx = 0x26;
            }
            break;
        }
    }
    rule_desc = match_desc;
    match_type = nm::view::PresetRecordView(rule_desc).mode();
    // Pick the photo layout table and wrestler count for the match type.
    switch (match_type) {                              
    case 2:                                         
        layout_entry = (P<u8> )nm::addr::match_card_layout_b;
        wrestler_count = 4;
        break;
    case 1:                                         
    case 7:                                         
    case 14:                                        
        layout_entry = (P<u8> )nm::addr::special_shot_f64_minus_pi;
        wrestler_count = 4;
        break;
    case 11:                                        
        layout_entry = (P<u8> )nm::addr::special_shot_f64_pi_over_180_2;
        wrestler_count = 4;
        break;
    case 12:                                        
        layout_entry = (P<u8> )nm::addr::special_shot_f64_pi;
        wrestler_count = 4;
        break;
    case 10:                                        
        layout_entry = (P<u8> )nm::addr::match_card_layout_c;
        wrestler_count = 3;
        break;
    case 3:                                         
    case 4:                                         
    case 8:                                         
    case 9:                                         
    case 15:                                        
    case 16:                                        
        layout_entry = (P<u8> )nm::addr::special_shot_f64_pi_over_180;
        wrestler_count = 3;
        break;
    default:                                        
        layout_entry = (P<u8> )nm::addr::match_card_layout_a;
        wrestler_count = 2;
        break;
    }
    slot_count = wrestler_count;
    slot_idx = 0;
    if (wrestler_count != 0) {
        layout_tail = layout_entry + 3;
        alpha_byte = row_alpha & 0xFF;
        // Per wrestler: tinted frame, the photo itself and, for slot 0 of match types 10..12, the
        // champion badge.
        do {
            slot_desc = match_desc;
            is_champion_slot = 0;
            if ((u32) (nm::view::PresetRecordView(slot_desc).mode() - 0xA) < 3U) {
                is_champion_slot = slot_idx == 0;
            }
            raw_x0 = nm::view::RowStylePointView(arg1)[static_cast<u8>(*layout_entry)].x();
            raw_x1 = nm::view::RowStylePointView(arg1)[static_cast<u8>(nm::ref<u8>((layout_tail - 2).a))].x();
            raw_y0 = nm::view::RowStylePointView(arg1)[static_cast<u8>(nm::ref<u8>((layout_tail - 1).a))].y();
            raw_y1 = nm::view::RowStylePointView(arg1)[static_cast<u8>(nm::ref<u8>(layout_tail.a))].y();
            quad_x0 = raw_x0 - 4;
            quad_x1 = raw_x1 + 4;
            quad_y0 = raw_y0 - 4;
            quad_y1 = raw_y1 + 4;
            frame_loaded = photos_load_tinted_menu_picture_dl(dl_cursor, nm::menu_vertex_cursor(), 0x459A, pic_w, pic_h, 3, static_cast<u8>((row_alpha / 2) & 0xFF), static_cast<s32>((-is_champion_slot & 6) | 2));
            if (frame_loaded != 0) {
                const u32 fdl = dl_cursor;
                frame_vtx = nm::menu_vertex_cursor();
                dl_cursor = fdl + 8u;
                nm::view::GfxView(fdl).w0() = 0x01004008;
                frame_vtx_phys = native::os_virtual_to_physical(frame_vtx);
                frame_vtx_fill = nm::menu_vertex_cursor();
                nm::view::GfxView(fdl).w1() = frame_vtx_phys;
                frame_tex_w = pic_w;
                frame_tex_h = pic_h;
                nm::menu_vertex_cursor() = (s32) (frame_vtx_fill + 0x10);
                photos_fill_quad_vertices_from_spans(static_cast<u32>(frame_vtx_fill), quad_x0, quad_x1, quad_y0, quad_y1, 0, 0, frame_tex_w, frame_tex_h);
                const u32 ft_dl = dl_cursor;
                nm::menu_vertex_cursor() = (s32) (nm::menu_vertex_cursor() + 0x30);
                nm::view::GfxView(ft_dl)[0].w1() = 0x604;      nm::view::GfxView(ft_dl)[0].w0() = 0x07000206;
                nm::view::GfxView(ft_dl)[1].w0() = 0xE7000000; nm::view::GfxView(ft_dl)[1].w1() = 0;
                nm::view::GfxView(ft_dl)[2].w0() = 0xE3001001; nm::view::GfxView(ft_dl)[2].w1() = 0x8000;
                dl_cursor = ft_dl + 0x18u;
            }
            quad_x0 = (s32) nm::view::RowStylePointView(arg1)[static_cast<u8>(*layout_entry)].x();
            quad_x1 = (s32) nm::view::RowStylePointView(arg1)[static_cast<u8>(nm::ref<u8>((layout_tail - 2).a))].x();
            quad_y0 = (s32) nm::view::RowStylePointView(arg1)[static_cast<u8>(nm::ref<u8>((layout_tail - 1).a))].y();
            photo_y1 = nm::view::RowStylePointView(arg1)[static_cast<u8>(nm::ref<u8>(layout_tail.a))].y();
            quad_y1 = (s32) photo_y1;
            nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
            nm::view::GfxView(dl_cursor).w1() = alpha_byte;
            dl_cursor += 8u;
            base_pic_ret = native::tfs_menu_text_picture(0x45B3, 0);
            photo_idx = native::roster_photo_unsigned((s32) nm::ref<s16>((match_desc + (slot_idx * 2) + 2).a), nm::ref<u8>((match_desc + slot_idx + 0xA).a) & 3);
            native::eng_draw_picture_in_quad_dl(dl_cursor, static_cast<s32>(photo_tex_file(static_cast<u32>(photo_idx) & 0xFFu)), quad_x0, quad_x1, quad_y0, quad_y1);
            if (is_champion_slot != 0) {
                badge_vtx_arg = nm::menu_vertex_cursor();
                quad_x0 = (s32) nm::view::RowStylePointView(arg1)[32].x();
                quad_y0 = (s32) nm::view::RowStylePointView(arg1)[32].y();
                quad_x1 = (s32) nm::view::RowStylePointView(arg1)[33].x();
                quad_y1 = (s32) nm::view::RowStylePointView(arg1)[33].y();
                badge_loaded = photos_load_tinted_menu_picture_dl(dl_cursor, badge_vtx_arg, 0x45B0, pic_w, pic_h, 5, static_cast<u8>(row_alpha & 0xFF), 6);
                if (badge_loaded != 0) {
                    const u32 bdl = dl_cursor;
                    badge_vtx = nm::menu_vertex_cursor();
                    dl_cursor = bdl + 8u;
                    nm::view::GfxView(bdl).w0() = 0x01004008;
                    badge_vtx_phys = native::os_virtual_to_physical(badge_vtx);
                    badge_vtx_fill = nm::menu_vertex_cursor();
                    nm::view::GfxView(bdl).w1() = badge_vtx_phys;
                    badge_tex_w = pic_w;
                    badge_tex_h = pic_h;
                    nm::menu_vertex_cursor() = (s32) (badge_vtx_fill + 0x10);
                    photos_fill_quad_vertices_from_spans(static_cast<u32>(badge_vtx_fill), quad_x0, quad_x1, quad_y0, quad_y1, 0, 0, badge_tex_w, badge_tex_h);
                    const u32 bt_dl = dl_cursor;
                    nm::menu_vertex_cursor() = (s32) (nm::menu_vertex_cursor() + 0x30);
                    nm::view::GfxView(bt_dl)[0].w1() = 0x604;      nm::view::GfxView(bt_dl)[0].w0() = 0x07000206;
                    nm::view::GfxView(bt_dl)[1].w0() = 0xE7000000; nm::view::GfxView(bt_dl)[1].w1() = 0;
                    nm::view::GfxView(bt_dl)[2].w0() = 0xE3001001; nm::view::GfxView(bt_dl)[2].w1() = 0x8000;
                    dl_cursor = bt_dl + 0x18u;
                }
                nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
                nm::view::GfxView(dl_cursor).w1() = alpha_byte;
                dl_cursor += 8u;
                native::eng_draw_picture_in_quad_dl(dl_cursor, 0x45AF, quad_x0, quad_x1, quad_y0, quad_y1);
            }
            layout_tail += 4;
            slot_idx += 1;
            layout_entry += 4;
        } while (slot_idx < slot_count);
    }
    nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
    nm::view::GfxView(dl_cursor).w1() = (s32) (row_alpha & 0xFF);
    dl_cursor += 8u;
    vs_desc = match_desc;
    vs_match_type = nm::view::PresetRecordView(vs_desc).mode();
    // "VS" lettering between the sides; its position and count depend on the match type.
    switch (vs_match_type) {                            
    case 2:                                         
        break;
    case 3:                                         
    case 8:                                         
    case 11:                                        
    case 15:                                        
        vs_pair_idx = 0;
        vs_layer_idx = 0;
        do {
            do {
                if (vs_pair_idx != 0) {
                    quad_x0 = (s32) nm::view::RowStylePointView(arg1)[48].x();
                    quad_y0 = (s32) nm::view::RowStylePointView(arg1)[48].y();
                    quad_x1 = (s32) nm::view::RowStylePointView(arg1)[49].x();
                    quad_y1 = (s32) nm::view::RowStylePointView(arg1)[49].y();
                } else {
                    quad_x0 = (s32) nm::view::RowStylePointView(arg1)[46].x();
                    quad_y0 = (s32) nm::view::RowStylePointView(arg1)[46].y();
                    quad_x1 = (s32) nm::view::RowStylePointView(arg1)[47].x();
                    quad_y1 = (s32) nm::view::RowStylePointView(arg1)[47].y();
                }
                vs_tex_id = 0x4848;
                if (vs_layer_idx != 0) {
                    vs_tex_id = 0x459E;
                }
                native::tfs_menu_text_picture(vs_tex_id, 0);
                native::eng_draw_picture_in_quad_dl(dl_cursor, vs_tex_id, quad_x0, quad_x1, quad_y0, quad_y1);
                vs_layer_idx += 1;
            } while (vs_layer_idx < 2);
            vs_pair_idx += 1;
            vs_layer_idx = 0;
        } while (vs_pair_idx < 2);
        break;
    case 4:                                         
    case 9:                                         
    case 16:                                        
        quad_x0 = (s32) nm::view::RowStylePointView(arg1)[50].x();
        quad_y0 = (s32) nm::view::RowStylePointView(arg1)[50].y();
        quad_x1 = (s32) nm::view::RowStylePointView(arg1)[51].x();
        triple_layer_idx = 0;
        quad_y1 = (s32) nm::view::RowStylePointView(arg1)[51].y();
        native::tfs_menu_text_picture(0x45AE, 0);
        native::eng_draw_picture_in_quad_dl(dl_cursor, 0x45AE, quad_x0, quad_x1, quad_y0, quad_y1);
        do {
            triple_tex_id = 0x4848;
            if (triple_layer_idx != 0) {
                triple_tex_id = 0x459E;
            }
            quad_x0 = (s32) nm::view::RowStylePointView(arg1)[48].x();
            quad_y0 = (s32) nm::view::RowStylePointView(arg1)[48].y();
            quad_x1 = (s32) nm::view::RowStylePointView(arg1)[49].x();
            triple_layer_idx += 1;
            quad_y1 = (s32) nm::view::RowStylePointView(arg1)[49].y();
            native::tfs_menu_text_picture(triple_tex_id, 0);
            native::eng_draw_picture_in_quad_dl(dl_cursor, triple_tex_id, quad_x0, quad_x1, quad_y0, quad_y1);
        } while (triple_layer_idx < 2);
        break;
    default:                                        
        default_layer_idx = 0;
        do {
            default_tex_id = 0x4848;
            if (default_layer_idx != 0) {
                default_tex_id = 0x459E;
            }
            quad_x0 = (s32) nm::view::RowStylePointView(arg1)[44].x();
            quad_y0 = (s32) nm::view::RowStylePointView(arg1)[44].y();
            quad_x1 = (s32) nm::view::RowStylePointView(arg1)[45].x();
            default_layer_idx += 1;
            quad_y1 = (s32) nm::view::RowStylePointView(arg1)[45].y();
            native::tfs_menu_text_picture(default_tex_id, 0);
            native::eng_draw_picture_in_quad_dl(dl_cursor, default_tex_id, quad_x0, quad_x1, quad_y0, quad_y1);
        } while (default_layer_idx < 2);
        break;
    }
    // Result overlay: a text line when there is neither winner nor loser, otherwise the winner and
    // loser marker pictures.
    if (outcome_mask != 0) {
        loser_slot_val = loser_slot;
        if (((u32) winner_slot >> 0x1F) & (loser_slot_val >> 0x1F)) {
            draw_vtx = nm::menu_vertex_cursor();
            quad_x0 = (s32) nm::view::RowStylePointView(arg1)[10].x();
            quad_y0 = (s32) nm::view::RowStylePointView(arg1)[10].y();
            quad_x1 = (s32) nm::view::RowStylePointView(arg1)[11].x();
            quad_y1 = (s32) nm::view::RowStylePointView(arg1)[11].y();
            nm::view::GfxView(dl_cursor).w0() = 0x01004008;
            nm::view::GfxView(dl_cursor).w1() = native::os_virtual_to_physical(draw_vtx);
            dl_cursor += 8u;
            nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
            nm::view::GfxView(dl_cursor).w1() = (s32) ((row_alpha & 0xFF) | 0x8000);
            dl_cursor += 8u;
            native::qcs_draw_styled_text_in_span_dl(dl_cursor, native::story_card_text(0xF1B0), 0x34, quad_x0, quad_x1, quad_y0, quad_y1, 0x8000, 0x50);
        } else {
            if (winner_slot >= 0) {
                nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
                nm::view::GfxView(dl_cursor).w1() = (s32) ((row_alpha & 0xFF) | 0x8000);
                dl_cursor += 8u;
                win_x_rect = (winner_x_idx * 8) + arg1;
                quad_x0 = (s32) nm::view::RowStylePointView(win_x_rect)[0].x();
                quad_x1 = (s32) nm::view::RowStylePointView(win_x_rect)[1].x();
                win_y_rect = (winner_y_idx * 8) + arg1;
                quad_y0 = (s32) nm::view::RowStylePointView(win_y_rect)[0].y();
                quad_y1 = (s32) nm::view::RowStylePointView(win_y_rect)[1].y();
                native::tfs_menu_text_picture(0x4855, 0);
                native::eng_draw_picture_in_quad_dl(dl_cursor, 0x4855, quad_x0, quad_x1, quad_y0, quad_y1);
            }
            lose_slot_val = loser_slot;
            if ((s32) lose_slot_val >= 0) {
                nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
                nm::view::GfxView(dl_cursor).w1() = (s32) (row_alpha & 0xFF);
                dl_cursor += 8u;
                lose_x_rect = (loser_x_idx * 8) + arg1;
                lose_y_idx = loser_y_idx;
                quad_x0 = (s32) nm::view::RowStylePointView(lose_x_rect)[0].x();
                quad_x1 = (s32) nm::view::RowStylePointView(lose_x_rect)[1].x();
                lose_y_rect = (lose_y_idx * 8) + arg1;
                quad_y0 = (s32) nm::view::RowStylePointView(lose_y_rect)[0].y();
                quad_y1 = (s32) nm::view::RowStylePointView(lose_y_rect)[1].y();
                native::tfs_menu_text_picture(0x4857, 0);
                native::eng_draw_picture_in_quad_dl(dl_cursor, 0x4857, quad_x0, quad_x1, quad_y0, quad_y1);
            }
        }
    }
    *P<u32>(arg0.a) = dl_cursor;
}

// func_80123588 replacement: draws one row of the championship screen - the belt picture, story
// progress bar, the holders' names or the holders' photos depending on the row label - with photos
// taken from the extended texture file numbering.
void photos_championship_panel(P<s32> arg0, P<void> arg1, s32 arg2) {
    s32 quad_x0 = 0;
    s32 quad_x1 = 0;
    s32 quad_y0 = 0;
    s32 quad_y1 = 0;
    u32 dl_cursor = 0;
    s32 pic_w = 0;
    s32 pic_h = 0;
    s32 belt_wobble;
    s32 def_wobble;
    s32 bar_bg_x0;
    s32 bar_fill_x0;
    s32 name_max_w;
    s32 bar_bg_y0;
    s32 bar_fill_y0;
    s32 bg_uv_x0;
    s32 bar_bg_x1;
    s32 photo_raw_y0;
    s32 photo_raw_x0;
    s32 photo_raw_y1;
    s32 inner_x0;
    s32 inner_y0;
    s32 inner_x1;
    s32 name_x0;
    s32 name_y0;
    s32 name_x1;
    s32 name_y1;
    s32 name_max_h;
    s32 bg_x0;
    s32 bg_y0;
    s32 bg_x1;
    s32 bg_uv_y0;
    s32 bg_uv_x1;
    s32 belt_cap_x0;
    s32 belt_cap_y0;
    s32 belt_cap_x1;
    s32 belt_cap_y1;
    s32 bar_bg_y1;
    s32 bar_fill_y1;
    s32 pct_lbl_x0;
    s32 pct_lbl_y0;
    s32 pct_lbl_x1;
    s32 pct_lbl_y1;
    s32 screen_id;
    s32 pct_num_x0;
    s32 pct_num_y0;
    s32 pct_num_x1;
    s32 pct_num_y1;
    s32 photo_raw_x1;
    s32 inner_y1;
    s32 bg_y1;
    s32 bg_uv_y1;
    P<s32> portrait_dl_ptr;
    P<s32> border_dl_ptr;
    P<s32> out_dl_slot;
    s32 init_dl;
    s32 border_vtx;
    s32 border_vtx_fill;
    s32 portrait_vtx;
    s32 portrait_vtx_fill;
    s32 final_dl_next;
    s32 lit_prim_dl;
    s32 bg_vtx;
    s32 bg_vtx_fill;
    s32 world_holder_id;
    s32 name_end_off;
    s32 def_style_ptr;
    s32 border_vtx_arg;
    s32 frame_rect;
    s32 alt_tbl_off;
    s32 bar_fill_x1;
    s32 holder0_name_id;
    s32 belt_quad_ret;
    s32 pct_seen_ret;
    s32 alt_pic_ret;
    s32 def_pic_ret;
    s32 def_quad_ret;
    s32 holder0_photo_id;
    s32 holder1_photo_id;
    s32 photo_idx;
    s32 border_loaded;
    s32 border_vtx_phys;
    s32 portrait_vtx_phys;
    s32 portrait_pic_ret;
    s32 holder1_name_id;
    s32 name_pic_ret;
    s32 name_flush_ret;
    s32 belt_title_ret;
    s32 bg_pic_loaded;
    s32 belt_menu_ctx;
    s32 bg_vtx_dl;
    s32 border_vtx_dl;
    s32 portrait_vtx_dl;
    s32 photo_start_off;
    s32 photo_end_off;
    s32 photo_style_y0;
    s32 photo_start_ptr2;
    s32 photo_style_x1;
    s32 photo_end_ptr;
    s32 photo_style_y1;
    s32 photo_rects_y1;
    s32 lit_prim_rgba;
    s32 border_vtx_dl_next;
    s32 border_tex_w;
    s32 border_vtx_next;
    s32 border_vtx_cur;
    s32 inner_style_x0;
    s32 inner_start_ptr;
    s32 inner_style_y0;
    s32 inner_start_ptr2;
    s32 inner_style_x1;
    s32 inner_end_ptr;
    s32 inner_style_y1;
    s32 inner_rects_y1;
    s32 portrait_vtx_dl_next;
    s32 portrait_pic_blk;
    s32 portrait_vtx_next;
    s32 portrait_vtx_cur;
    s32 has_more_photo_holders;
    s32 final_sync_dl;
    s32 name_title_idx;
    s32 name_title_valid;
    s32 name_rec_off;
    s32 superstar_name_id;
    s32 name_pic_ptr;
    s32 name_style_x0;
    s32 name_start_ptr;
    s32 name_style_y0;
    s32 name_rects_y0;
    s32 name_style_x1;
    s32 name_end_ptr;
    s32 name_style_y1;
    s32 name_end_ptr2;
    s32 name_style_w;
    s32 name_rects_w;
    s32 name_draw_w;
    s32 is_dim_row;
    s32 has_more_name_holders;
    s32 is_below_belt_label;
    s32 belt_comb_dl;
    s32 belt_comb_dl_next;
    s32 belt_title_valid;
    s32 has_more_bg_tiles;
    s32 grey_dl_next;
    s32 bg_vtx_dl_next;
    s32 bg_vtx_next;
    s32 bg_vtx_cur;
    s32 bg_sync_dl;
    s32 belt_has_title;
    s32 belt_draw_valid;
    s32 belt_tbl_off;
    s32 belt_pic_block;
    s32 pct_seen;
    s32 alt_entry_addr;
    s32 def_entry_addr;
    s32 photo_title_idx;
    s32 photo_title_valid;
    s32 photo_rec_off;
    s32 photo_style_x0;
    s32 photo_start_ptr;
    s32 name_prim_dl;
    s32 belt_tri_dl;
    s32 pct_prim_dl;
    s32 def_prim_dl;
    s32 def_comb_dl;
    s32 def_tri_dl;
    s32 photo_prim_dl;
    s32 border_tex_h;
    s32 border_tri_dl;
    s32 portrait_prim_dl;
    s32 portrait_tri_dl;
    s32 name_start_off;
    s32 name_style_h;
    s32 name_rects_h;
    s32 belt_style_ptr;
    s32 bg_tri_dl;
    s32 name_rect_end;
    s32 def_rect_ptr;
    s32 photo_rect_end;
    s32 is_lit;
    s32 name_holder_idx;
    s32 bg_tile_idx;
    s32 photo_holder_idx;
    s32 name_holder_count;
    s32 photo_holder_count;
    s32 name_wrestler_id;
    s32 def_pic_block;
    s32 photo_wrestler_id;
    s32 name_rect_start;
    s32 photo_rect_start;
    s32 alt_pic_id;
    s32 alt_rect_idx;
    s32 portrait_tex_w;
    s32 portrait_tex_h;
    u32 belt_pic_id;
    u32 row_label;
    u32 grey_half_alpha;
    u32 belt_title_idx;
    u32 bar_bg_alpha;
    u32 bar_fill_alpha;
    s32 world_holder_ord;
    s32 portrait_alpha;
    s32 name_prim_alpha;
    s32 def_prim_alpha;
    s32 photo_prim_alpha;
    s32 border_alpha;
    u32 name_costume;
    u32 photo_costume;
    P<void> name_title_rec;
    P<void> belt_rect_tbl;
    P<void> photo_title_rec;
    P<void> bg_tile_rect;

    init_dl = *arg0;
    dl_cursor = static_cast<u32>(init_dl);
    // Row colour: grey or plain alpha when unlit; pulsing frame and highlight colour when lit.
    if ((s32) (nm::view::MenuRowView(arg1).unlit()) != 0) {
        is_dim_row = (s32) (nm::view::MenuRowView(arg1).flags()) & 8;
        is_lit = 0;
        if (is_dim_row != 0) {
            grey_half_alpha = (s32) (nm::view::MenuRowView(arg1).alpha()) >> 1;
            native::ui_write_grey_prim_colour(static_cast<s32>(dl_cursor), 0x80, (s32) grey_half_alpha);
            dl_cursor += 8u;
        } else {
            nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
            nm::view::GfxView(dl_cursor).w1() = (s32) (nm::view::MenuRowView(arg1).alpha());
            dl_cursor += 8u;
        }
    } else {
        screen_id = nm::menu_screen();
        is_lit = 1;
        if (screen_id != 1) {
            frame_rect = nm::superstar_photo_row_frame_rect();
            *arg0 = static_cast<s32>(dl_cursor);
            native::maf_draw_pulsing_row_frame(P<P<void>>(arg0.a), (s32) arg1, frame_rect);
            dl_cursor = static_cast<u32>(*arg0);
        }
        nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
        lit_prim_rgba = (s32) (nm::view::MenuRowView(arg1).alpha()) | 0x6FFF00;
        nm::view::GfxView(dl_cursor).w1() = lit_prim_rgba;
        dl_cursor += 8u;
    }
    row_label = (nm::view::MenuRowView(arg1).label());
    if (row_label != 0x851A) {
        bool run_default_panel = false;
        if ((s32) ((s32) row_label > 0x851A) != 0) {
            name_holder_count = 1;
            if (row_label != 0x851B) {
                run_default_panel = true;
            } else {
                nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
                name_prim_alpha = (nm::view::MenuRowView(arg1).alpha());
                nm::view::GfxView(dl_cursor).w1() = (s32) name_prim_alpha;
                dl_cursor += 8u;
                // Name row: draw the name picture of each current holder of the title under the
                // cursor.
                name_title_idx = native::qcs_cursor_row_title_index();
                if (native::belts_index_is_tag(name_title_idx)) {
                    name_holder_count = 2;
                }
                name_title_valid = ((u32) name_title_idx < 7U) || native::belts_is_imported_index(name_title_idx);
                if (name_title_valid != 0) {
                    u16 h0_id = 0u, h1_id = 0u;
                    u8 h0_cos = 0u, h1_cos = 0u;
                    native::belts_get_holder(name_title_idx, h0_id, h0_cos, h1_id, h1_cos);
                    name_holder_idx = 0;
                    if (name_holder_count != 0) {
                        do {
                            if (name_holder_idx == 0) {
                                name_wrestler_id = static_cast<s32>(h0_id);
                                name_costume = h0_cos;
                            } else {
                                name_wrestler_id = static_cast<s32>(h1_id);
                                name_costume = h1_cos;
                            }
                            superstar_name_id = native::menu_superstar_name(name_wrestler_id & 0xFFFF, (s32) name_costume);
                            if (superstar_name_id != 0) {
                                name_pic_ret = native::tfs_menu_text_picture(superstar_name_id, 0x30);
                                name_pic_ptr = name_pic_ret;
                                if (name_pic_ptr != 0) {
                                    native::awa_load_shared_palette_dl(dl_cursor);
                                    name_rect_start = 0;
                                    if (name_holder_count == 1) {
                                        name_rect_end = 1;
                                    } else {
                                        name_rect_start = 4;
                                        if (name_holder_idx == 0) {
                                            name_rect_start = 2;
                                            name_rect_end = 3;
                                        } else {
                                            name_rect_end = 5;
                                        }
                                    }
                                    name_style_x0 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                                    name_start_off = name_rect_start * 8;
                                    name_start_ptr = name_start_off + static_cast<s32>(P<void>(nm::view::RowStyleView(name_style_x0).points()).a);
                                    name_x0 = nm::view::RowStylePointView(name_start_ptr).x();
                                    quad_x0 = (s32) name_x0;
                                    name_style_y0 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                                    name_rects_y0 = static_cast<s32>(P<void>(nm::view::RowStyleView(name_style_y0).points()).a);
                                    name_y0 = nm::view::RowStylePointView(name_start_off + name_rects_y0).y();
                                    quad_y0 = (s32) name_y0;
                                    name_style_x1 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                                    name_end_off = name_rect_end * 8;
                                    name_end_ptr = name_end_off + static_cast<s32>(P<void>(nm::view::RowStyleView(name_style_x1).points()).a);
                                    name_x1 = nm::view::RowStylePointView(name_end_ptr).x();
                                    quad_x1 = (s32) name_x1;
                                    name_style_y1 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                                    name_end_ptr2 = name_end_off + static_cast<s32>(P<void>(nm::view::RowStyleView(name_style_y1).points()).a);
                                    name_y1 = nm::view::RowStylePointView(name_end_ptr2).y();
                                    quad_y1 = (s32) name_y1;
                                    name_style_w = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                                    name_style_h = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                                    name_rects_w = static_cast<s32>(P<void>(nm::view::RowStyleView(name_style_w).points()).a);
                                    name_rects_h = static_cast<s32>(P<void>(nm::view::RowStyleView(name_style_h).points()).a);
                                    name_max_w = nm::view::RowStylePointView(name_end_off + name_rects_w).x2();
                                    name_max_h = nm::view::RowStylePointView(name_end_off + name_rects_h).y2();
                                    pic_w = (s32) name_max_w;
                                    pic_h = (s32) name_max_h;
                                    name_draw_w = native::qcs_narrow_span_to_width_native(P<void>((u32)name_pic_ptr), quad_x0, quad_x1, (s32) name_max_w);
                                    native::rom_draw_menu_picture_in_span_dl(dl_cursor, P<void>((u32)name_pic_ptr), quad_x0, quad_x1, quad_y0, quad_y1, 0, name_draw_w);
                                }
                            }
                            name_holder_idx += 1;
                            has_more_name_holders = name_holder_idx < name_holder_count;
                        } while (has_more_name_holders != 0);
                    }
                }
            }
        } else {
            is_below_belt_label = (s32) row_label < 0x8518;
            if (is_below_belt_label == 0) {
                nm::view::GfxView(dl_cursor).w0() = 0xFC5196A3;
                nm::view::GfxView(dl_cursor).w1() = 0x112CFE7F;
                belt_style_ptr = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                dl_cursor += 8u;
                belt_rect_tbl = nm::view::RowStyleView(belt_style_ptr).points();
                // Belt rows: tiled background, then the belt picture or the story completion bar with
                // its percentage.
                belt_title_ret = native::qcs_cursor_row_title_index();
                belt_title_idx = belt_title_ret;
                const bool belt_is_imported = native::belts_is_imported_index((s32)belt_title_idx);
                belt_title_valid = (belt_title_idx < 7U) || belt_is_imported;
                if (belt_title_valid != 0) {
                    bg_tile_idx = 0;
                    bg_tile_rect = belt_rect_tbl;
                    do {
                        const auto tile_pts = nm::view::RowStylePointView::from(bg_tile_rect);
                        bg_x0 = tile_pts[0].x();
                        bg_vtx = nm::menu_vertex_cursor();
                        quad_x0 = (s32) bg_x0;
                        bg_y0 = tile_pts[0].y();
                        quad_y0 = (s32) bg_y0;
                        bg_x1 = tile_pts[1].x();
                        quad_x1 = (s32) bg_x1;
                        bg_y1 = tile_pts[1].y();
                        quad_y1 = (s32) bg_y1;
                        nm::view::GfxView(dl_cursor).w0() = 0x01004008;
                        nm::view::GfxView(dl_cursor).w1() = native::os_virtual_to_physical(bg_vtx);
                        dl_cursor += 8u;
                        bg_pic_loaded = native::gta_load_menu_picture_block_dl(dl_cursor, 0x458D);
                        if (bg_pic_loaded != 0) {
                            bg_uv_y0 = tile_pts[0].y2();
                            bg_uv_x0 = tile_pts[0].x2();
                            bg_vtx_fill = nm::menu_vertex_cursor();
                            bg_uv_x1 = tile_pts[1].x2();
                            bg_uv_y1 = tile_pts[1].y2();
                            bg_vtx_next = bg_vtx_fill + 0x10;
                            nm::menu_vertex_cursor() = bg_vtx_next;
                            photos_fill_quad_vertices_from_spans(static_cast<u32>(bg_vtx_fill), quad_x0, quad_x1, quad_y0, quad_y1, (s32) bg_uv_x0, (s32) bg_uv_y0, (s32) bg_uv_x1, (s32) bg_uv_y1);
                            bg_vtx_cur = nm::menu_vertex_cursor();
                            nm::menu_vertex_cursor() = bg_vtx_cur + 0x30;
                            nm::view::GfxView(dl_cursor).w0() = 0x07000206;
                            nm::view::GfxView(dl_cursor).w1() = 0x604;
                            dl_cursor += 8u;
                        }
                        bg_tile_idx += 1;
                        has_more_bg_tiles = bg_tile_idx < 3;
                        bg_tile_rect += 0x10;
                    } while (has_more_bg_tiles != 0);
                    nm::view::GfxView(dl_cursor).w0() = 0xE7000000;
                    nm::view::GfxView(dl_cursor).w1() = 0;
                    dl_cursor += 8u;
                }
                belt_has_title = belt_title_idx < 7U;
                if ((s32) (nm::view::MenuRowView(arg1).label()) == 0x8518) {
                    belt_wobble = (nm::view::MenuRowView(arg1).wobble_phase());
                    photos_wave_table_offsets((s32) belt_wobble, quad_x0, quad_x1, quad_y0, quad_y1);
                    belt_draw_valid = (belt_title_idx < 7U) || belt_is_imported;
                    belt_tbl_off = belt_title_idx * 2;
                    if (belt_draw_valid != 0) {
                        if (belt_is_imported) {
                            belt_pic_id = native::belts_icon_file_for_index((s32)belt_title_idx);
                        } else {
                            belt_pic_id = nm::ref<u16>(nm::addr::belt_picture_ids + static_cast<u32>(belt_tbl_off));
                            belt_menu_ctx = native::ovl_menu_context();
                            if ((belt_menu_ctx != static_cast<s32>(nm::consts::MenuContext::kMultiEntrantList)) && (belt_title_idx == 0)) {
                                world_holder_ord = nm::title_0_holder();
                                world_holder_id = native::roster_ord_to_id((s32) world_holder_ord) & 0xFFFF;
                                if (world_holder_id == 2) {
                                    belt_pic_id = 0x4627;
                                } else if (native::misc_superstar_ability(world_holder_id, 0x29) != 0) {
                                    belt_pic_id = 0x4626;
                                }
                            }
                        }
                        belt_pic_block = native::gta_load_menu_picture_block_dl(dl_cursor, (s32) belt_pic_id);
                        belt_quad_ret = photos_draw_label_quad_dl(dl_cursor, (s32) (belt_rect_tbl + 0x30), belt_pic_block, quad_x0, quad_x1, quad_y0, quad_y1, 1, 0);
                        if (belt_quad_ret != 0) {
                            nm::view::GfxView(dl_cursor).w0() = 0x07000206;
                            nm::view::GfxView(dl_cursor).w1() = 0x604;
                            dl_cursor += 8u;
                        }
                        belt_cap_x0 = nm::view::RowStylePointView(belt_rect_tbl)[10].x();
                        quad_x0 = (s32) belt_cap_x0;
                        belt_cap_y0 = nm::view::RowStylePointView(belt_rect_tbl)[10].y();
                        quad_y0 = (s32) belt_cap_y0;
                        belt_cap_x1 = nm::view::RowStylePointView(belt_rect_tbl)[11].x();
                        quad_x1 = (s32) belt_cap_x1;
                        belt_cap_y1 = nm::view::RowStylePointView(belt_rect_tbl)[11].y();
                        quad_y1 = (s32) belt_cap_y1;
                        native::tfs_menu_text_picture(0x4629, 0);
                        native::eng_draw_picture_in_quad_dl(dl_cursor, 0x4629, quad_x0, quad_x1, quad_y0, quad_y1);
                    }
                } else if (belt_has_title != 0) {
                    bar_bg_x0 = nm::view::RowStylePointView(belt_rect_tbl)[8].x();
                    bar_bg_y0 = nm::view::RowStylePointView(belt_rect_tbl)[8].y();
                    bar_bg_x1 = nm::view::RowStylePointView(belt_rect_tbl)[9].x();
                    bar_bg_y1 = nm::view::RowStylePointView(belt_rect_tbl)[9].y();
                    bar_bg_alpha = (s32) (nm::view::MenuRowView(arg1).alpha()) >> 1;
                    native::ssd_draw_coloured_quad_dl(dl_cursor, (s32) bar_bg_x0, (s32) bar_bg_y0, (s32) bar_bg_x1, (s32) bar_bg_y1, 0, 0, 0xFF, (s32) bar_bg_alpha, 1);
                    pct_seen_ret = native::rom_story_championship_percent_seen((s32) belt_title_idx);
                    pct_seen = pct_seen_ret;
                    if (pct_seen != 0) {
                        bar_fill_x0 = nm::view::RowStylePointView(belt_rect_tbl)[8].x();
                        bar_fill_y0 = nm::view::RowStylePointView(belt_rect_tbl)[8].y();
                        bar_fill_y1 = nm::view::RowStylePointView(belt_rect_tbl)[9].y();
                        bar_fill_x1 = bar_fill_x0 + pct_seen;
                        bar_fill_alpha = (s32) (nm::view::MenuRowView(arg1).alpha()) >> 1;
                        native::ssd_draw_coloured_quad_dl(dl_cursor, (s32) bar_fill_x0, (s32) bar_fill_y0, bar_fill_x1, (s32) bar_fill_y1, 0xFF, 0, 0, (s32) bar_fill_alpha, 1);
                    }
                    nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
                    nm::view::GfxView(dl_cursor).w1() = (s32) (nm::view::MenuRowView(arg1).alpha());
                    dl_cursor += 8u;
                    pct_lbl_x0 = nm::view::RowStylePointView(belt_rect_tbl)[10].x();
                    quad_x0 = (s32) pct_lbl_x0;
                    pct_lbl_y0 = nm::view::RowStylePointView(belt_rect_tbl)[10].y();
                    quad_y0 = (s32) pct_lbl_y0;
                    pct_lbl_x1 = nm::view::RowStylePointView(belt_rect_tbl)[11].x();
                    quad_x1 = (s32) pct_lbl_x1;
                    pct_lbl_y1 = nm::view::RowStylePointView(belt_rect_tbl)[11].y();
                    quad_y1 = (s32) pct_lbl_y1;
                    native::tfs_menu_text_picture(0x462A, 0);
                    native::eng_draw_picture_in_quad_dl(dl_cursor, 0x462A, quad_x0, quad_x1, quad_y0, quad_y1);
                    pct_num_x0 = nm::view::RowStylePointView(belt_rect_tbl)[12].x();
                    quad_x0 = (s32) pct_num_x0;
                    pct_num_y0 = nm::view::RowStylePointView(belt_rect_tbl)[12].y();
                    quad_y0 = (s32) pct_num_y0;
                    pct_num_x1 = nm::view::RowStylePointView(belt_rect_tbl)[13].x();
                    quad_x1 = (s32) pct_num_x1;
                    pct_num_y1 = nm::view::RowStylePointView(belt_rect_tbl)[13].y();
                    quad_y1 = (s32) pct_num_y1;
                    native::qcs_draw_styled_text_in_span_dl(dl_cursor, pct_seen * 0xA, 0xB0, quad_x0, quad_x1, quad_y0, quad_y1, 0x8000, 0x30);
                }
            } else {
                row_label = (nm::view::MenuRowView(arg1).label());
                run_default_panel = true;
            }
        }
        // Any other label: the row's wobbling label picture (stock table covers 0x8500..0x8530).
        if (run_default_panel && arg2 >= 0 && arg2 <= 0x30) {
            if (row_label == 0x8530) {
                nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
                def_prim_alpha = (nm::view::MenuRowView(arg1).alpha());
                nm::view::GfxView(dl_cursor).w1() = (s32) def_prim_alpha;
                dl_cursor += 8u;
            }
            def_wobble = (nm::view::MenuRowView(arg1).wobble_phase());
            photos_wave_table_offsets((s32) def_wobble, quad_x0, quad_x1, quad_y0, quad_y1);
            alt_tbl_off = arg2 * 4;
            nm::view::GfxView(dl_cursor).w0() = 0xFC5196A3;
            nm::view::GfxView(dl_cursor).w1() = 0x112CFE7F;
            alt_rect_idx = nm::ref<u16>(nm::addr::menu_row_picture_alt_index + static_cast<u32>(alt_tbl_off));
            dl_cursor += 8u;
            if (alt_rect_idx != 0) {
                alt_entry_addr = alt_tbl_off + nm::addr::menu_row_picture_alt_index;
                alt_pic_id = nm::ref<u16>(static_cast<u32>(alt_entry_addr) - 2u);
                alt_pic_ret = native::gta_load_menu_picture_block_dl(dl_cursor, (s32) alt_pic_id);
                def_pic_block = alt_pic_ret;
                def_rect_ptr = nm::ref<s32>(nm::addr::variant_quads + static_cast<u32>(alt_rect_idx * 4));
            } else {
                def_entry_addr = alt_tbl_off + nm::addr::menu_row_picture_alt_index;
                def_pic_ret = native::gta_load_menu_picture_block_dl(dl_cursor, (s32) static_cast<u16>(nm::ref<u16>(static_cast<u32>(def_entry_addr) - 2u)));
                def_pic_block = def_pic_ret;
                def_style_ptr = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                def_rect_ptr = (def_style_ptr != 0) ? static_cast<s32>(P<void>(nm::view::RowStyleView(def_style_ptr).points()).a) : 0;
            }
            if (def_rect_ptr != 0) {
                def_quad_ret = photos_draw_label_quad_dl(dl_cursor, def_rect_ptr, def_pic_block, quad_x0, quad_x1, quad_y0, quad_y1, 1, is_lit);
                nm::view::GfxView(dl_cursor).w0() = 0x07000206;
                nm::view::GfxView(dl_cursor).w1() = 0x604;
                dl_cursor += 8u;
            }
        }
    } else {
        // Photo row: a bordered portrait for each holder of the title under the cursor.
        nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
        photo_prim_alpha = (nm::view::MenuRowView(arg1).alpha());
        photo_holder_count = 1;
        nm::view::GfxView(dl_cursor).w1() = (s32) photo_prim_alpha;
        dl_cursor += 8u;
        photo_title_idx = native::qcs_cursor_row_title_index();
        if (native::belts_index_is_tag(photo_title_idx)) {
            photo_holder_count = 2;
        }
        photo_title_valid = ((u32) photo_title_idx < 7U) || native::belts_is_imported_index(photo_title_idx);
        if (photo_title_valid != 0) {
            u16 ph0_id = 0u, ph1_id = 0u;
            u8 ph0_cos = 0u, ph1_cos = 0u;
            native::belts_get_holder(photo_title_idx, ph0_id, ph0_cos, ph1_id, ph1_cos);
            photo_holder_idx = 0;
            if (photo_holder_count != 0) {
                do {
                    if (photo_holder_idx == 0) {
                        photo_wrestler_id = static_cast<s32>(ph0_id);
                        photo_costume = ph0_cos;
                    } else {
                        photo_wrestler_id = static_cast<s32>(ph1_id);
                        photo_costume = ph1_cos;
                    }
                    if ((photo_wrestler_id & 0xFFFF) == 0) {
                        // Vacant belt: never fall through to photo_idx 0 (The Rock 0x45B3).
                        photo_holder_idx += 1;
                        has_more_photo_holders = photo_holder_idx < photo_holder_count;
                        continue;
                    }
                    photo_idx = native::roster_photo_unsigned(photo_wrestler_id & 0xFFFF, (s32) photo_costume);
                    photo_rect_start = 0;
                    if (photo_holder_count == 1) {
                        photo_rect_end = 1;
                    } else {
                        photo_rect_start = 4;
                        if (photo_holder_idx == 0) {
                            photo_rect_start = 2;
                            photo_rect_end = 3;
                        } else {
                            photo_rect_end = 5;
                        }
                    }
                    photo_style_x0 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                    photo_start_off = photo_rect_start * 8;
                    photo_start_ptr = photo_start_off + static_cast<s32>(P<void>(nm::view::RowStyleView(photo_style_x0).points()).a);
                    photo_raw_x0 = nm::view::RowStylePointView(photo_start_ptr).x();
                    photo_style_y0 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                    photo_start_ptr2 = photo_start_off + static_cast<s32>(P<void>(nm::view::RowStyleView(photo_style_y0).points()).a);
                    photo_raw_y0 = nm::view::RowStylePointView(photo_start_ptr2).y();
                    photo_style_x1 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                    photo_end_off = photo_rect_end * 8;
                    photo_end_ptr = photo_end_off + static_cast<s32>(P<void>(nm::view::RowStyleView(photo_style_x1).points()).a);
                    photo_raw_x1 = nm::view::RowStylePointView(photo_end_ptr).x();
                    photo_style_y1 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                    photo_rects_y1 = static_cast<s32>(P<void>(nm::view::RowStyleView(photo_style_y1).points()).a);
                    border_vtx_arg = nm::menu_vertex_cursor();
                    photo_raw_y1 = nm::view::RowStylePointView(photo_end_off + photo_rects_y1).y();
                    quad_x0 = photo_raw_x0 - 6;
                    quad_x1 = photo_raw_x1 + 6;
                    quad_y0 = photo_raw_y0 - 6;
                    quad_y1 = photo_raw_y1 + 6;
                    border_alpha = (nm::view::MenuRowView(arg1).alpha());
                    border_loaded = photos_load_tinted_menu_picture_dl(dl_cursor, border_vtx_arg, 0x459A, pic_w, pic_h, 3, static_cast<u8>(border_alpha >> 1), 2);
                    if (border_loaded != 0) {
                        const u32 bdl = dl_cursor;
                        border_vtx = nm::menu_vertex_cursor();
                        dl_cursor = bdl + 8u;
                        nm::view::GfxView(bdl).w0() = 0x01004008;
                        border_vtx_phys = native::os_virtual_to_physical(border_vtx);
                        border_vtx_fill = nm::menu_vertex_cursor();
                        nm::view::GfxView(bdl).w1() = border_vtx_phys;
                        border_tex_w = pic_w;
                        border_tex_h = pic_h;
                        border_vtx_next = border_vtx_fill + 0x10;
                        nm::menu_vertex_cursor() = border_vtx_next;
                        photos_fill_quad_vertices_from_spans(static_cast<u32>(border_vtx_fill), quad_x0, quad_x1, quad_y0, quad_y1, 0, 0, border_tex_w, border_tex_h);
                        border_vtx_cur = nm::menu_vertex_cursor();
                        const u32 bt_dl = dl_cursor;
                        nm::menu_vertex_cursor() = border_vtx_cur + 0x30;
                        nm::view::GfxView(bt_dl)[0].w1() = 0x604;
                        nm::view::GfxView(bt_dl)[0].w0() = 0x07000206;
                        nm::view::GfxView(bt_dl)[1].w0() = 0xE3001001;
                        nm::view::GfxView(bt_dl)[1].w1() = 0x8000;
                        dl_cursor = bt_dl + 0x10u;
                    }
                    inner_style_x0 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                    inner_start_ptr = photo_start_off + static_cast<s32>(P<void>(nm::view::RowStyleView(inner_style_x0).points()).a);
                    inner_x0 = nm::view::RowStylePointView(inner_start_ptr).x();
                    quad_x0 = (s32) inner_x0;
                    inner_style_y0 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                    inner_start_ptr2 = photo_start_off + static_cast<s32>(P<void>(nm::view::RowStyleView(inner_style_y0).points()).a);
                    inner_y0 = nm::view::RowStylePointView(inner_start_ptr2).y();
                    quad_y0 = (s32) inner_y0;
                    inner_style_x1 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                    inner_end_ptr = photo_end_off + static_cast<s32>(P<void>(nm::view::RowStyleView(inner_style_x1).points()).a);
                    inner_x1 = nm::view::RowStylePointView(inner_end_ptr).x();
                    quad_x1 = (s32) inner_x1;
                    inner_style_y1 = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).style()).a));
                    inner_rects_y1 = static_cast<s32>(P<void>(nm::view::RowStyleView(inner_style_y1).points()).a);
                    portrait_vtx = nm::menu_vertex_cursor();
                    inner_y1 = nm::view::RowStylePointView(photo_end_off + inner_rects_y1).y();
                    quad_y1 = (s32) inner_y1;
                    nm::view::GfxView(dl_cursor).w0() = 0x01004008;
                    nm::view::GfxView(dl_cursor).w1() = native::os_virtual_to_physical(portrait_vtx);
                    dl_cursor += 8u;
                    nm::view::GfxView(dl_cursor).w0() = 0xFA000000;
                    portrait_alpha = (nm::view::MenuRowView(arg1).alpha());
                    nm::view::GfxView(dl_cursor).w1() = (s32) portrait_alpha;
                    dl_cursor += 8u;
                    portrait_pic_ret = native::gta_load_menu_picture_block_dl(dl_cursor, static_cast<s32>(photo_tex_file(static_cast<u32>(photo_idx) & 0xFFu)));
                    portrait_pic_blk = portrait_pic_ret;
                    if (portrait_pic_blk != 0) {
                        portrait_vtx_fill = nm::menu_vertex_cursor();
                        portrait_tex_w = nm::view::PictureFileView(portrait_pic_blk).width();
                        portrait_tex_h = nm::view::PictureFileView(portrait_pic_blk).height();
                        portrait_vtx_next = portrait_vtx_fill + 0x10;
                        nm::menu_vertex_cursor() = portrait_vtx_next;
                        photos_fill_quad_vertices_from_spans(static_cast<u32>(portrait_vtx_fill), quad_x0, quad_x1, quad_y0, quad_y1, 0, 0, (s32) portrait_tex_w, (s32) portrait_tex_h);
                        portrait_vtx_cur = nm::menu_vertex_cursor();
                        nm::menu_vertex_cursor() = portrait_vtx_cur + 0x30;
                        nm::view::GfxView(dl_cursor).w0() = 0x07000206;
                        nm::view::GfxView(dl_cursor).w1() = 0x604;
                        dl_cursor += 8u;
                    }
                    photo_holder_idx += 1;
                    has_more_photo_holders = photo_holder_idx < photo_holder_count;
                } while (has_more_photo_holders != 0);
            }
        }
    }
    nm::view::GfxView(dl_cursor).w0() = 0xE7000000;
    nm::view::GfxView(dl_cursor).w1() = 0;
    *arg0 = static_cast<s32>(dl_cursor + 8u);
}

// func_80109954 replacement: builds the main edit-mode profile page (tabs, header,
// name/height/weight/music/video rows and the portrait), using the extended photo file numbering for
// the portrait.
void photos_caw_main_preview(P<void> arg0) {
    u8 text_buf[64]{};
    P<void> editor_state = arg0;

    // Reset the widget pool and page state, and note whether the edited wrestler is a roster
    // superstar.
    native::brc_flip_widget_pool();
    nm::page_list_widget() = 0xA;
    nm::page_list_last_widget() = 0x11;
    nm::parameter_points_left() = 8;
    native::hfs_glide_page_box_to(0, 0x50, 0x140, 0x7F);
    if ((s32)nm::view::EditorStateView(editor_state).edit_kind() == 1) {
        if ((s32)nm::view::EditorStateView(editor_state).superstar() < 0xA00) {
            nm::editor_roster_superstar() = 1;
        } else {
            nm::editor_roster_superstar() = 0U;
        }
    } else {
        nm::editor_roster_superstar() = 0U;
    }
    // First visit: create the six slanted tab bars and tab header pictures.
    if (native::gwm_menu_widget_command(0, 0x17, 0x16, 0, 0, 0) == 0) {
        for (s32 tab_index = 0; tab_index < 6; ++tab_index) {
            const s32 outer_bar_id = tab_index + 0x17;
            const s32 inner_bar_id = tab_index + 0x1D;
            const P<void> bar_pos_ptr(nm::addr::credits_picture_table + static_cast<u32>(tab_index * 8));
            const s32 bar_x = nm::view::PairWordView(bar_pos_ptr).first() + 0xA0;
            const s32 bar_y = nm::view::PairWordView(bar_pos_ptr).second() + 0x3B;
            native::cfg_make_slanted_bar_widget(0, outer_bar_id, bar_x, bar_y, 0);
            native::cfg_make_slanted_bar_widget(0, inner_bar_id, bar_x, bar_y, 0);
            native::gwm_menu_widget_command(0, inner_bar_id, 8, -0x01000000, 0, 0);
            native::gwm_widget_set_scale(0, inner_bar_id, 0.95f, 0.8f, 0);
            native::gwm_menu_widget_command(0, outer_bar_id, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, inner_bar_id, 0x10, 0xA, 0, 0);
        }
        native::gla_make_picture_widget(0, 0x23, 0x50, 0x37, 0x4B, 0xF, 0x4A3A, 0x4A39, -1, -1, 0);
        native::gla_make_picture_widget(0, 0x24, 0xA0, 0x37, 0x4B, 0xF, 0x4A3C, 0x4A3B, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x25, 0xF0, 0x37, 0x4B, 0xF, 0x4A3E, 0x4A3D, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x26, 0x50, 0x43, 0x4B, 0xF, 0x4A40, 0x4A3F, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x27, 0xA0, 0x43, 0x4B, 0xF, 0x4A42, 0x4A41, -1, 0x23, 0);
        native::gla_make_picture_widget(0, 0x28, 0xF0, 0x43, 0x4B, 0xF, 0x4A44, 0x4A43, -1, 0x23, 0);
        native::gwm_menu_widget_command(0, 0x23, 0x10, 0xA, 0, 3);
        native::gwm_menu_widget_command(0, 0x2D, 2, 0x1E, 0x35, 0);
        native::gwm_menu_widget_command(0, 0x2D, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x2E, 2, 0x122, 0x41, 0);
        native::gwm_menu_widget_command(0, 0x2E, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x34, 2, 0xD0, 0xDA, 0);
    }
    // Header: costume number and the wrestler's name, in the costume's colours.
    if (native::gwm_menu_widget_command(0, 0x36, 0x16, 0, 0, 0) == 0) {
        const s32 costume_num = (s32)nm::view::EditorStateView(editor_state).costume() + 1;
        native::eng_format_string_host(text_buf, sizeof(text_buf), nm::addr::rom_fmt_type, costume_num, 0);
        native::gwm_make_text_widget_host(0, 0x36, 0x50, 0x5A, 0xC, 0xC, text_buf, 5, -1, -1);
        native::gwm_menu_widget_command(0, 0x36, 0x10, 0xA, 0, 0);
        const P<void> header_name_ptr = editor_state + 0x27D;
        native::eng_format_string_host(text_buf, sizeof(text_buf), nm::addr::rom_fmt_string, (s32)header_name_ptr, 0);
        native::gwm_make_text_widget_host(0, 0x35, 0xA0, 0x5A, 0xC, 0xC, text_buf, 5, -1, -1);
        native::gwm_menu_widget_command(0, 0x35, 0x10, 0xA, 0, 0);
        const s32 costume_color1 = nm::ref<s32>(nm::addr::appearance_costume_colours + static_cast<u32>((s32)nm::view::EditorStateView(editor_state).costume() * 4));
        native::gwm_menu_widget_command(0, 0x36, 8, costume_color1, 0, 0);
        const s32 costume_color2 = nm::ref<s32>(nm::addr::appearance_costume_colours + static_cast<u32>((s32)nm::view::EditorStateView(editor_state).costume() * 4));
        native::gwm_menu_widget_command(0, 0x35, 8, costume_color2, 0, 0);
    }
    // Bottom-row buttons (extra ones for a roster superstar).
    if ((s32)nm::view::EditorStateView(editor_state).edit_kind() != 7) {
        if (native::gwm_menu_widget_command(0, 0x2B, 0x16, 0, 0, 0) == 0) {
            native::gwm_menu_widget_command(0, 0x2B, 2, 0xFA, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x2B, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, 0x33, 2, 0x116, 0xDA, 0);
            native::gwm_menu_widget_command(0, 0x33, 0x10, 0xA, 0, 0);
        }
        if (nm::editor_roster_superstar() != 0) {
            if (native::gwm_menu_widget_command(0, 0x2F, 0x16, 0, 0, 0) == 0) {
                native::gwm_menu_widget_command(0, 0x2F, 2, 0xB4, 0xDA, 0);
                native::gwm_menu_widget_command(0, 0x2F, 0x10, 0xA, 0, 0);
                native::gwm_menu_widget_command(0, 0x4C, 2, 0xD0, 0xDA, 0);
                native::gwm_menu_widget_command(0, 0x4C, 0x10, 0xA, 0, 0);
            }
        }
    }
    for (s32 tint_tab_idx = 0; tint_tab_idx < 6; ++tint_tab_idx) {
        s32 tint_widget_id;
        s32 tint_color;
        if (tint_tab_idx == 0) {
            native::gwm_menu_widget_command(0, 0x17, 8, -0xBFBFC0, 0, 0);
            tint_widget_id = 0x1D;
            tint_color = -0x5F5F60;
        } else {
            native::gwm_menu_widget_command(0, tint_tab_idx + 0x17, 8, -0x5F5F60, 0, 0);
            tint_widget_id = tint_tab_idx + 0x1D;
            tint_color = -0xBFBFC0;
        }
        native::gwm_menu_widget_command(0, tint_widget_id, 8, tint_color, 0, 0);
    }
    native::gwm_menu_widget_command(0, 0x23, 0x19, 0, 0, 3);
    native::gwm_menu_widget_command(0, 0x23, 0x19, 1, 0, 0);
    // Profile row labels.
    native::gwm_make_text_widget(1, 2, 0x46, 0x69, 0xC, 0xC, nm::addr::label_text_name, 5, -1, -1);
    native::gwm_make_text_widget(1, 3, 0x46, 0x75, 0xC, 0xC, nm::addr::label_text_short_name, 5, -1, 2);
    native::gwm_make_text_widget(1, 5, 0x46, 0x81, 0xC, 0xC, nm::addr::label_text_alias, 5, -1, 2);
    native::gwm_make_text_widget(1, 4, 0x46, 0x8D, 0xC, 0xC, nm::addr::profile_label_height, 5, -1, 2);
    native::gwm_make_text_widget(1, 6, 0x46, 0x99, 0xC, 0xC, nm::addr::profile_label_weight, 5, -1, 2);
    native::gwm_make_text_widget(1, 7, 0x46, 0xA5, 0xC, 0xC, nm::addr::profile_label_music, 5, -1, 2);
    native::gwm_make_text_widget(1, 8, 0x46, 0xB1, 0xC, 0xC, nm::addr::profile_label_titan, 5, -1, 2);
    native::gwm_make_text_widget(1, 9, 0x46, 0xBD, 0xC, 0xC, nm::addr::menu_row_style_76, 5, -1, 2);
    constexpr s32 col_base_x = 0x91;
    s32 bar_row_y = 0x8E;
    for (s32 bar_row_idx = 3; bar_row_idx < 8; ++bar_row_idx, bar_row_y += 0xC) {
        const s32 bar_widget_id = bar_row_idx + 0xA;
        const s32 bar_parent_id = bar_row_idx + 2;
        native::gla_make_picture_widget(1, bar_widget_id, col_base_x + 0xA, bar_row_y, 0x5A, 0xA, 0x4A10, 0x4A0F, bar_parent_id, -1, 0);
        native::gwm_menu_widget_command(1, bar_widget_id, 0, 0x80, 0x64, 0);
    }
    s32 portrait_base_y = 0x69;
    // Full name, short name and nickname, each with a backing bar sized to the text.
    const s32 full_name_w = native::gwm_make_text_widget(1, 0x12, 0x9B, 0x69, 9, 0xC, (s32)(editor_state + 0x268), 0x15, 2, -1);
    const s32 full_name_bar_x = (full_name_w < 0x5B) ? 0x9B : (((full_name_w - 0x5A) >> 1) + 0x9B);
    const s32 full_name_bar_w = (full_name_w < 0x5B) ? 0x5A : full_name_w;
    native::gla_make_picture_widget(1, 0xA, full_name_bar_x, 0x6A, full_name_bar_w, 0xA, 0x4A10, 0x4A0F, 2, -1, 0);

    const s32 short_name_x = col_base_x + 0xA;
    const s32 short_name_w = native::gwm_make_text_widget(1, 0x13, short_name_x, 0x75, 9, 0xC, (s32)(editor_state + 0x27D), 0x15, 3, -1);
    const s32 short_name_bar_x = (short_name_w < 0x5B) ? short_name_x : (col_base_x + ((short_name_w - 0x5A) >> 1) + 0xA);
    const s32 short_name_bar_w = (short_name_w < 0x5B) ? 0x5A : short_name_w;
    native::gla_make_picture_widget(1, 0xB, short_name_bar_x, 0x76, short_name_bar_w, 0xA, 0x4A10, 0x4A0F, 3, -1, 0);

    const P<void> nick_ptr = editor_state + 0x288;
    const s32 nick_len = native::str_length((s32)nick_ptr);
    const s32 nick_x = col_base_x | 0xA;
    const s32 nick_spacing = (nick_len != 0) ? 9 : 0xA;
    const s32 nick_text = (nick_len != 0) ? (s32)nick_ptr : static_cast<s32>(nm::addr::rom_label_none);
    const s32 nick_w = native::gwm_make_text_widget(1, 0x14, nick_x, 0x81, nick_spacing, 0xC, nick_text, 0x15, 5, -1);
    const s32 nick_bar_x = (nick_w < 0x5B) ? (col_base_x | 0xA) : (col_base_x + ((nick_w - 0x5A) >> 1) + 0xA);
    const s32 nick_bar_w = (nick_w < 0x5B) ? 0x5A : nick_w;
    native::gla_make_picture_widget(1, 0xC, nick_bar_x, 0x82, nick_bar_w, 0xA, 0x4A10, 0x4A0F, 5, -1, 0);
    native::gwm_menu_widget_command(1, 0xA, 0xA, 0x64, 0, 0);
    native::gwm_menu_widget_command(1, 0xB, 0xA, 0x64, 0, 0);
    native::gwm_menu_widget_command(1, 0xC, 0xA, 0x64, 0, 0);

    const s32 actor_ptr = static_cast<s32>(nm::view::EditorStateView(editor_state).actors());
    // Read wanted_photo unsigned (0..255) so extended/folder photos >= 128 don't sign-extend
    // and fall back to photo 0 (The Rock).
    const s32 selected_photo_id = static_cast<s32>(static_cast<u8>(nm::view::SceneActorView(actor_ptr).wanted_photo()));
    const s32 list_col_x = col_base_x + 0xA;

    // Value column: photo name, height, weight, entrance music and video.
    const s32 photo_list_data = native::qcs_load_page_text_file(0x4A55);
    const s32 photo_list_count = static_cast<s32>(nm::view::DataTableHeaderView(photo_list_data).count_byte());
    if (selected_photo_id >= 0 && selected_photo_id < photo_list_count) {
        photos_copy_superstar_list_name_host(selected_photo_id, text_buf, sizeof(text_buf));
    } else {
        // Extended / folder wrestler photo beyond stock 0..99 list: show the wrestler's short name.
        text_buf[0] = 0;
        u32 src = (editor_state + 0x27D).a;
        size_t k = 1;
        while (k + 1 < sizeof(text_buf)) {
            const u8 ch = *P<u8>(src++);
            text_buf[k++] = ch;
            if (ch == 0) break;
        }
        text_buf[sizeof(text_buf) - 1] = 0;
    }
    native::gwm_make_text_widget_host(1, 0x15, list_col_x, 0x8D, 0xA, 0xC, text_buf + 1, 5, 4, -1);
    const s32 style_id_1 = nm::view::EditorStateView(editor_state).profile_height();
    native::awa_format_height_text_host(static_cast<u32>(style_id_1), text_buf, sizeof(text_buf), 0, 0);
    native::gwm_make_text_widget_host(1, 0x16, list_col_x, 0x99, 0xA, 0xC, text_buf, 5, 6, -1);
    const s32 style_id_2 = nm::view::EditorStateView(editor_state).profile_weight();
    native::tfs_format_weight_text_host(static_cast<u32>(style_id_2), text_buf, sizeof(text_buf), 0);
    native::gwm_make_text_widget_host(1, 0x17, list_col_x, 0xA5, 0xA, 0xC, text_buf, 5, 7, -1);
    const s32 music_id = nm::view::EditorStateView(editor_state).profile_music_flag();
    photos_copy_av_entry_by_id_host(0x4A53, music_id, text_buf, sizeof(text_buf));
    native::gwm_make_text_widget_host(1, 0x18, list_col_x, 0xB1, 0xA, 0xC, text_buf + 1, 5, 8, -1);
    const s32 video_id = nm::view::EditorStateView(editor_state).profile_video_flag();
    photos_copy_av_entry_by_id_host(0x4A54, video_id, text_buf, sizeof(text_buf));
    native::gwm_make_text_widget_host(1, 0x19, list_col_x, 0xBD, 0xA, 0xC, text_buf + 1, 5, 9, -1);

    if (nick_w >= 0x69) {
        portrait_base_y = 0x81;
    }
    const s32 portrait_y = portrait_base_y + 0x26;
    const s32 portrait_x = col_base_x + 0x64;
    // Portrait frame and the photo picture (extended CI4/palette files).
    native::gla_make_picture_widget(1, 0x1B, portrait_x, portrait_y, 0x50, 0x50, 0x4A96, 0x4A95, 0x15, -1, 0x1001);
    const s32 portrait_pair_idx = selected_photo_id * 2;
    native::gla_make_picture_widget(1, 0x1A, portrait_x, portrait_y, 0x38, 0x38, static_cast<u16>(photo_ci4_file(static_cast<u32>(portrait_pair_idx))), static_cast<u16>(photo_tlut_file(static_cast<u32>(portrait_pair_idx))), 0x15, -1, 0x1000);
    native::gwm_menu_widget_command(1, 0x1B, 8, -0xE1E1E2, 0, 0);
    native::gwm_menu_widget_command(1, 0x1B, 0xA, -0x3E8, 0, 0);
    native::gwm_menu_widget_command(1, 0x1A, 0xA, -0x7D0, 0, 0);
    native::gwm_menu_widget_command(1, 2, 0x10, 0xA, 0, 3);
    nm::view::EditorStateView(editor_state).actor_draw_flags() = 0x80;
    const s32 cursor_page_ptr = nm::view::EditorStateView(editor_state).page();
    const f32 cursor_y_f = ((f32)(s32)nm::view::EditorPageView(cursor_page_ptr).cursor() * 12.0f) + 106.0f;
    const s32 cursor_y_int = LIFT_TRUNC_W_S(cursor_y_f);
    // Row cursor, the preview button scale and the audio/video page buttons.
    native::gla_make_picture_widget(0, 0xA, 0x9B, cursor_y_int, 0x78, 0x1E, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x3E8, 0);
    native::gwm_widget_set_scale(0, 0x31, 1.0f, 1.0f, 0);
    const s32 preview_page_ptr = nm::view::EditorStateView(editor_state).page();
    const s32 preview_page_off = (s32)nm::view::EditorPageView(preview_page_ptr).cursor() - 6;
    if ((u32)preview_page_off < 2U) {
        s32 av_btn_x;
        if (nm::editor_roster_superstar() != 0) {
            native::gwm_menu_widget_command(0, 0x31, 2, 0x6E, 0xDA, 0);
            av_btn_x = 0x8A;
        } else {
            native::gwm_menu_widget_command(0, 0x31, 2, 0xB4, 0xDA, 0);
            av_btn_x = 0xD0;
        }
        native::gwm_menu_widget_command(0, 0x34, 2, av_btn_x, 0xDA, 0);
        native::gwm_menu_widget_command(0, 0x31, 0x13, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0x34, 0x13, 0xA, 0, 0);
    } else {
        if (native::gwm_menu_widget_command(0, 0x31, 0x16, 0, 0, 0) != 0) {
            native::gwm_menu_widget_command(0, 0x31, 0, 0x80, 0, 0);
            native::gwm_menu_widget_command(0, 0x34, 0, 0x80, 0, 0);
        }
    }
    const s32 is_view_only = (s32)nm::view::EditorStateView(editor_state).edit_mode() == 0;
    nm::editor_view_only() = static_cast<u8>(is_view_only);
    // View-only prompt and final input delay.
    if ((is_view_only & 0xFF) != 0) {
        native::gwm_menu_widget_command(0, 0x4A, 0x13, 0xA, 0, 0);
    } else {
        native::gwm_menu_widget_command(0, 0x4A, 0x12, 5, 0, 0);
    }
    P<void> link_entry_ptr = editor_state + 0x64;
    for (s32 link_idx = 5; link_idx < 0xA; ++link_idx, link_entry_ptr += 0x14) {
        if ((s32)nm::view::EditorStateView(editor_state).edit_kind() == 2) {
            nm::view::EditorPageView(link_entry_ptr + 0x20).back_page() = static_cast<s32>((editor_state + 0x34).a);
        } else {
            const s32 link_page_ptr = nm::view::EditorStateView(editor_state).page();
            const s32 link_parent_ptr = nm::view::EditorPageView(link_page_ptr).back_page();
            nm::view::EditorPageView(link_entry_ptr + 0x20).back_page() = link_parent_ptr;
        }
    }
    nm::page_input_delay() = 0xA;
}

// VS screen portrait + name panel (func_8011DCC4): unsigned 0..255 extended photo TEX files
// and expanded Superstar vs CAW/edit check (0x41..0x65) natively (replaces patches.py func_8011DCC4).
void photos_vs_screen_panel(u32 arg0, u32 arg1, s32 arg2, s32 arg3) {
    const auto row = nm::view::MenuRowView::from(arg1);
    s32 span_x = 0;
    s32 span_x_end = 0;
    s32 span_y = 0;
    s32 span_y_end = 0;
    u32 dl_slot = nm::ref<u32>(arg0);
    s32 tex_w = 0;
    s32 tex_h = 0;

    // Loads one rectangle of the layout table into the span scratch and adds the panel's wobble.
    auto load_rect = [&](u32 src, u32 off) {
        const auto pts = nm::view::RowStylePointView::from(src + off);
        span_x = static_cast<s32>(pts[0].x());
        span_y = static_cast<s32>(pts[0].y());
        span_x_end = static_cast<s32>(pts[1].x());
        span_y_end = static_cast<s32>(pts[1].y());
        native::core_add_table_wobble_native(static_cast<s32>(row.wobble_phase()), span_x, span_x_end, span_y, span_y_end);
    };

    // Emits the quad vertices and triangle commands for a loaded picture record.
    auto draw_quad_tail = [&](u32 tex_rec) {
        const auto pic = nm::view::PictureFileView::from(tex_rec);
        const u32 vtx_addr = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
        const u32 w = pic.width();
        const u32 h = pic.height();
        nm::menu_vertex_cursor() = static_cast<s32>(vtx_addr + nm::consts::RecordSize::kVertex);
        photos_fill_quad_vertices_from_spans(vtx_addr, span_x, span_x_end, span_y, span_y_end, 0, 0, static_cast<s32>(w), static_cast<s32>(h));
        nm::menu_vertex_cursor() = static_cast<s32>(nm::menu_vertex_cursor()) + static_cast<s32>(3u * nm::consts::RecordSize::kVertex);
        const u32 dl = dl_slot;
        dl_slot = dl + nm::consts::RecordSize::kGfx;
        const auto gfx = nm::view::GfxView::from(dl);
        gfx.w0_u() = 0x07101216u;
        gfx.w1_u() = 0x00101614u;
    };

    const u32 rect_tbl = P<void>(nm::view::RowStyleView(row.style()).points()).a;
    const auto gfx0 = nm::view::GfxView::from(dl_slot);
    gfx0.w0_u() = 0xFC5196A3u;
    gfx0.w1_u() = 0x112CFE7Fu;
    dl_slot += nm::consts::RecordSize::kGfx;

    // Resolve the wrestler's photo number and its extended texture file — or render a Level-0 Game/Pack HD logo tile.
    const u32 id = row.kind_data();
    if ((id & 0xF000u) == 0xF000u) {
        const s32 pack_idx = static_cast<s32>(id & 0x0FFFu);
        std::string pname;
        bool is_mod = false;
        s32 wcnt = 0;
        std::filesystem::path logo_p;
        if (native::roster_sel_pack_info(pack_idx, pname, is_mod, wcnt)) {
            logo_p = arcade_pack_logo_path(pname, is_mod);
        }
        const float row_alpha = float(static_cast<u8>(row.alpha())) / 255.0f;
        if (row.unlit() != 0u) {
            load_rect(rect_tbl, 0x00u);
            if (!logo_p.empty() && row_alpha > 0.005f) {
                arcade_hd::OverlayCmd c;
                c.path = logo_p;
                c.x0 = float(span_x);
                c.x1 = float(span_x_end);
                c.y0 = float(span_y);
                c.y1 = float(span_y_end);
                c.alpha = row_alpha;
                c.rgb = 0.78f;
                c.flags = arcade_hd::USE_RSP_MTX;
                const auto gfx_ov = nm::view::GfxView::from(dl_slot);
                gfx_ov.w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                gfx_ov.w1_u() = arcade_view_queue_hd_overlay(c);
                dl_slot += nm::consts::RecordSize::kGfx;
            }
            load_rect(rect_tbl, 0x10u);
            const u32 bg_rec = static_cast<u32>(native::gta_load_menu_picture_block_dl(dl_slot, 0x4599));
            if (bg_rec != 0u) {
                const u32 dl = dl_slot;
                const u32 vtx = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
                const auto gfx = nm::view::GfxView::from(dl);
                gfx[0].w0_u() = 0xFA000000u;
                gfx[0].w1_u() = static_cast<u32>(static_cast<u8>(row.alpha()));
                gfx[1].w0_u() = 0x01004018u;
                dl_slot = dl + 2u * nm::consts::RecordSize::kGfx;
                const u32 phys = static_cast<u32>(native::os_virtual_to_physical(static_cast<s32>(vtx)));
                gfx[1].w1_u() = phys;
                draw_quad_tail(bg_rec);
            }
        } else {
            const u32 dl_hdr = dl_slot;
            dl_slot = dl_hdr + nm::consts::RecordSize::kGfx;
            native::ui_write_grey_prim_colour(static_cast<s32>(dl_hdr), 0, static_cast<s32>(static_cast<u8>(row.alpha())));
            load_rect(rect_tbl, 0x20u);
            if (!logo_p.empty() && row_alpha > 0.005f) {
                arcade_hd::OverlayCmd c;
                c.path = logo_p;
                c.x0 = float(span_x);
                c.x1 = float(span_x_end);
                c.y0 = float(span_y);
                c.y1 = float(span_y_end);
                c.alpha = row_alpha;
                c.rgb = 1.0f;
                c.flags = arcade_hd::USE_RSP_MTX;
                const auto gfx_ov = nm::view::GfxView::from(dl_slot);
                gfx_ov.w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                gfx_ov.w1_u() = arcade_view_queue_hd_overlay(c);
                dl_slot += nm::consts::RecordSize::kGfx;
            }
            load_rect(rect_tbl, 0x30u);
            const s32 name_style = is_mod ? 3 : 4;
            const s32 drew_name = photos_load_tinted_menu_picture_dl(dl_slot, static_cast<s32>(nm::menu_vertex_cursor()), 0x459D, tex_w, tex_h, 0, 0xA0, name_style);
            if (drew_name != 0) {
                const u32 dl = dl_slot;
                const u32 vtx = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
                dl_slot = dl + nm::consts::RecordSize::kGfx;
                const auto gfx = nm::view::GfxView::from(dl);
                gfx.w0_u() = 0x01004018u;
                const u32 phys = static_cast<u32>(native::os_virtual_to_physical(static_cast<s32>(vtx)));
                gfx.w1_u() = phys;
                const u32 vtx2 = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
                nm::menu_vertex_cursor() = static_cast<s32>(vtx2 + nm::consts::RecordSize::kVertex);
                photos_fill_quad_vertices_from_spans(vtx2, span_x, span_x_end, span_y, span_y_end, 0, 0, tex_w, tex_h);
                nm::menu_vertex_cursor() = static_cast<s32>(nm::menu_vertex_cursor()) + static_cast<s32>(3u * nm::consts::RecordSize::kVertex);
                const u32 dl2 = dl_slot;
                const auto gfx2 = nm::view::GfxView::from(dl2);
                gfx2[0].w0_u() = 0x07101216u;
                gfx2[0].w1_u() = 0x00101614u;
                gfx2[1].w0_u() = 0xE3001001u;
                gfx2[1].w1_u() = 0x8000u;
                dl_slot = dl2 + 2u * nm::consts::RecordSize::kGfx;
            }
            const u32 dl_prim = dl_slot;
            dl_slot = dl_prim + nm::consts::RecordSize::kGfx;
            const auto gfx_prim = nm::view::GfxView::from(dl_prim);
            gfx_prim.w0_u() = 0xFA000000u;
            gfx_prim.w1_u() = static_cast<u32>(static_cast<u8>(row.alpha()));
            load_rect(rect_tbl, 0x30u);
            const u32 bg_rec = static_cast<u32>(native::gta_load_menu_picture_block_dl(dl_slot, 0x459C));
            if (bg_rec != 0u) {
                const u32 dl = dl_slot;
                const u32 vtx = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
                dl_slot = dl + nm::consts::RecordSize::kGfx;
                const auto gfx = nm::view::GfxView::from(dl);
                gfx.w0_u() = 0x01004018u;
                const u32 phys = static_cast<u32>(native::os_virtual_to_physical(static_cast<s32>(vtx)));
                gfx.w1_u() = phys;
                draw_quad_tail(bg_rec);
            }
        }
        nm::ref<u32>(arg0) = dl_slot;
        return;
    }
    const s32 costume = static_cast<s32>(static_cast<u16>(row.label()) & 3u);
    const u32 photo = static_cast<u32>(native::roster_photo_unsigned(static_cast<s32>(id), costume)) & 0xFFu;
    const u16 photo_tex = photo_tex_file(photo);
    const s32 slot_arg = arg2 + (arg3 - 0x1A) * 9;

    // Lit panel: the portrait (a blank picture when the wrestler has no name) and its backing plate.
    if (row.unlit() != 0u) {
        load_rect(rect_tbl, 0x00u);
        const s32 name_ptr = native::menu_superstar_name(static_cast<s32>(id), costume);
        const s32 tex_id = (native::str_length(name_ptr) == 0) ? 0x45B2 : static_cast<s32>(photo_tex);
        const u32 tex_rec = static_cast<u32>(native::gta_load_streamed_picture_dl(dl_slot, tex_id, slot_arg));
        if (tex_rec != 0u) {
            const auto pic = nm::view::PictureFileView::from(tex_rec);
            const u32 dl = dl_slot;
            const u32 vtx = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
            dl_slot = dl + nm::consts::RecordSize::kGfx;
            const auto gfx = nm::view::GfxView::from(dl);
            gfx.w0_u() = 0x01004010u;
            const u32 phys = static_cast<u32>(native::os_virtual_to_physical(static_cast<s32>(vtx)));
            gfx.w1_u() = phys;
            const u32 dl2 = dl_slot;
            dl_slot = dl2 + nm::consts::RecordSize::kGfx;
            const auto gfx2 = nm::view::GfxView::from(dl2);
            gfx2.w0_u() = 0xFA000000u;
            gfx2.w1_u() = static_cast<u32>(static_cast<u8>(row.alpha())) | 0x40404000u;
            const u32 vtx2 = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
            nm::menu_vertex_cursor() = static_cast<s32>(vtx2 + nm::consts::RecordSize::kVertex);
            photos_fill_quad_vertices_from_spans(vtx2, span_x, span_x_end, span_y, span_y_end, 0, 0, static_cast<s32>(static_cast<u16>(pic.width())), static_cast<s32>(static_cast<u16>(pic.height())));
            nm::menu_vertex_cursor() = static_cast<s32>(nm::menu_vertex_cursor()) + static_cast<s32>(3u * nm::consts::RecordSize::kVertex);
            const u32 dl3 = dl_slot;
            dl_slot = dl3 + nm::consts::RecordSize::kGfx;
            const auto gfx3 = nm::view::GfxView::from(dl3);
            gfx3.w0_u() = 0x07080A0Eu;
            gfx3.w1_u() = 0x00080E0Cu;
        }
        load_rect(rect_tbl, 0x10u);
        const u32 bg_rec = static_cast<u32>(native::gta_load_menu_picture_block_dl(dl_slot, 0x4599));
        if (bg_rec != 0u) {
            const u32 dl = dl_slot;
            const u32 vtx = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
            const auto gfx = nm::view::GfxView::from(dl);
            gfx[0].w0_u() = 0xFA000000u;
            gfx[0].w1_u() = static_cast<u32>(static_cast<u8>(row.alpha()));
            gfx[1].w0_u() = 0x01004018u;
            dl_slot = dl + 2u * nm::consts::RecordSize::kGfx;
            const u32 phys = static_cast<u32>(native::os_virtual_to_physical(static_cast<s32>(vtx)));
            gfx[1].w1_u() = phys;
            draw_quad_tail(bg_rec);
        }
        if (nm::custom_groups::is_favorite_id(static_cast<u16>(id & 0x0FFFu))) {
            const auto star_p = arcade_favorite_star_icon_path();
            const float row_alpha = float(static_cast<u8>(row.alpha())) / 255.0f;
            if (!star_p.empty() && row_alpha > 0.005f) {
                load_rect(rect_tbl, 0x00u);
                const float bw = float(span_x_end - span_x) * 0.34f;
                const float bh = float(span_y_end - span_y) * 0.34f;
                arcade_hd::OverlayCmd sc;
                sc.path = star_p;
                sc.x0 = float(span_x_end) - bw - 1.0f;
                sc.x1 = float(span_x_end) - 1.0f;
                sc.y0 = float(span_y) + 1.0f;
                sc.y1 = float(span_y) + bh + 1.0f;
                sc.alpha = row_alpha;
                sc.rgb = 0.85f;
                sc.flags = arcade_hd::USE_RSP_MTX;
                const auto gfx_star = nm::view::GfxView::from(dl_slot);
                gfx_star.w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                gfx_star.w1_u() = arcade_view_queue_hd_overlay(sc);
                dl_slot += nm::consts::RecordSize::kGfx;
            }
        }
    } else {
        // Unlit panel: grey colour, portrait, the name plate (its style depends on the roster ordinal
        // range 0x41..0x65) and the backing plate.
        const u32 dl_hdr = dl_slot;
        dl_slot = dl_hdr + nm::consts::RecordSize::kGfx;
        native::ui_write_grey_prim_colour(static_cast<s32>(dl_hdr), 0, static_cast<s32>(static_cast<u8>(row.alpha())));
        load_rect(rect_tbl, 0x20u);
        const s32 name_ptr = native::menu_superstar_name(static_cast<s32>(id), costume);
        const s32 tex_id = (native::str_length(name_ptr) == 0) ? 0x45B2 : static_cast<s32>(photo_tex);
        const u32 tex_rec = static_cast<u32>(native::gta_load_streamed_picture_dl(dl_slot, tex_id, slot_arg));
        if (tex_rec != 0u) {
            const auto pic = nm::view::PictureFileView::from(tex_rec);
            const u32 dl = dl_slot;
            const u32 vtx = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
            dl_slot = dl + nm::consts::RecordSize::kGfx;
            const auto gfx = nm::view::GfxView::from(dl);
            gfx.w0_u() = 0x01004010u;
            const u32 phys = static_cast<u32>(native::os_virtual_to_physical(static_cast<s32>(vtx)));
            gfx.w1_u() = phys;
            const u32 vtx2 = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
            nm::menu_vertex_cursor() = static_cast<s32>(vtx2 + nm::consts::RecordSize::kVertex);
            photos_fill_quad_vertices_from_spans(vtx2, span_x, span_x_end, span_y, span_y_end, 0, 0, static_cast<s32>(static_cast<u16>(pic.width())), static_cast<s32>(static_cast<u16>(pic.height())));
            nm::menu_vertex_cursor() = static_cast<s32>(nm::menu_vertex_cursor()) + static_cast<s32>(3u * nm::consts::RecordSize::kVertex);
            const u32 dl2 = dl_slot;
            dl_slot = dl2 + nm::consts::RecordSize::kGfx;
            const auto gfx2 = nm::view::GfxView::from(dl2);
            gfx2.w0_u() = 0x07080A0Eu;
            gfx2.w1_u() = 0x00080E0Cu;
        }
        load_rect(rect_tbl, 0x30u);
        const u32 ord = static_cast<u32>(native::roster_id_to_ord(static_cast<s32>(static_cast<u16>(row.kind_data()))));
        const s32 name_style = (static_cast<u32>(ord - 0x41u) < 0x25u) ? 3 : 4;
        const s32 drew_name = photos_load_tinted_menu_picture_dl(dl_slot, static_cast<s32>(nm::menu_vertex_cursor()), 0x459D, tex_w, tex_h, 0, 0xA0, name_style);
        if (drew_name != 0) {
            const u32 dl = dl_slot;
            const u32 vtx = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
            dl_slot = dl + nm::consts::RecordSize::kGfx;
            const auto gfx = nm::view::GfxView::from(dl);
            gfx.w0_u() = 0x01004018u;
            const u32 phys = static_cast<u32>(native::os_virtual_to_physical(static_cast<s32>(vtx)));
            gfx.w1_u() = phys;
            const u32 vtx2 = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
            nm::menu_vertex_cursor() = static_cast<s32>(vtx2 + nm::consts::RecordSize::kVertex);
            photos_fill_quad_vertices_from_spans(vtx2, span_x, span_x_end, span_y, span_y_end, 0, 0, tex_w, tex_h);
            nm::menu_vertex_cursor() = static_cast<s32>(nm::menu_vertex_cursor()) + static_cast<s32>(3u * nm::consts::RecordSize::kVertex);
            const u32 dl2 = dl_slot;
            const auto gfx2 = nm::view::GfxView::from(dl2);
            gfx2[0].w0_u() = 0x07101216u;
            gfx2[0].w1_u() = 0x00101614u;
            gfx2[1].w0_u() = 0xE3001001u;
            gfx2[1].w1_u() = 0x8000u;
            dl_slot = dl2 + 2u * nm::consts::RecordSize::kGfx;
        }
        const u32 dl_prim = dl_slot;
        dl_slot = dl_prim + nm::consts::RecordSize::kGfx;
        const auto gfx_prim = nm::view::GfxView::from(dl_prim);
        gfx_prim.w0_u() = 0xFA000000u;
        gfx_prim.w1_u() = static_cast<u32>(static_cast<u8>(row.alpha()));
        load_rect(rect_tbl, 0x30u);
        const u32 bg_rec = static_cast<u32>(native::gta_load_menu_picture_block_dl(dl_slot, 0x459C));
        if (bg_rec != 0u) {
            const u32 dl = dl_slot;
            const u32 vtx = static_cast<u32>(static_cast<s32>(nm::menu_vertex_cursor()));
            dl_slot = dl + nm::consts::RecordSize::kGfx;
            const auto gfx = nm::view::GfxView::from(dl);
            gfx.w0_u() = 0x01004018u;
            const u32 phys = static_cast<u32>(native::os_virtual_to_physical(static_cast<s32>(vtx)));
            gfx.w1_u() = phys;
            draw_quad_tail(bg_rec);
        }
        if (nm::custom_groups::is_favorite_id(static_cast<u16>(id & 0x0FFFu))) {
            const auto star_p = arcade_favorite_star_icon_path();
            const float row_alpha = float(static_cast<u8>(row.alpha())) / 255.0f;
            if (!star_p.empty() && row_alpha > 0.005f) {
                load_rect(rect_tbl, 0x20u);
                const float bw = float(span_x_end - span_x) * 0.36f;
                const float bh = float(span_y_end - span_y) * 0.36f;
                arcade_hd::OverlayCmd sc;
                sc.path = star_p;
                sc.x0 = float(span_x_end) - bw - 1.0f;
                sc.x1 = float(span_x_end) - 1.0f;
                sc.y0 = float(span_y) + 1.0f;
                sc.y1 = float(span_y) + bh + 1.0f;
                sc.alpha = row_alpha;
                sc.rgb = 1.0f;
                sc.flags = arcade_hd::USE_RSP_MTX;
                const auto gfx_star = nm::view::GfxView::from(dl_slot);
                gfx_star.w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                gfx_star.w1_u() = arcade_view_queue_hd_overlay(sc);
                dl_slot += nm::consts::RecordSize::kGfx;
            }
        }
    }
    nm::ref<u32>(arg0) = dl_slot;
}

}  // namespace native
