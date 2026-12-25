// native_rom_pfs_menus_combat.cpp -- Clean native C++ PFS/pak/audio-filter helpers,
// menu/card/widget/keyboard/font rendering, save packing, scene bones, and wrestler
// combat/tag/state helpers (Batch 82: 80 functions).

#include <cmath>
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"

extern "C" {
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_8010791C(uint8_t* rdram, recomp_context* ctx); // set_row_layer
}

namespace native {

namespace {

constexpr u32 kAddrMatchObjects                = nm::addr::match_objects; // MatchObject[]
constexpr u32 kAddrSavePakPfs                  = nm::addr::save_pak_pfs; // OSPfs
constexpr u32 kAddrTextError                   = nm::addr::rom_label_error; // char
constexpr u32 kAddrWrestlers                   = nm::addr::wrestler_records; // Wrestler[]

// Clamps a 16-bit signed value to the byte range 0..255.
inline s32 pmc_clamp_byte_i16(s32 raw) {
    s32 v16 = (s32)(s16)raw;
    if (v16 < 0) return 0;
    if (v16 >= 0x100) return 0xFF;
    return raw;
}

// Builds an orthographic projection matrix (matching math_gu_ortho_f).
void pmc_build_ortho_f(f32 m[4][4], f32 left, f32 right, f32 bottom, f32 top, f32 near_p, f32 far_p, f32 scale) {
    native::math_mtx_identity_native(m);
    const f32 w = right - left;
    const f32 h = top - bottom;
    const f32 d = far_p - near_p;
    m[0][0] = 2.0f / w;
    m[1][1] = 2.0f / h;
    m[2][2] = -2.0f / d;
    m[3][0] = -(right + left) / w;
    m[3][1] = -(top + bottom) / h;
    m[3][2] = -(far_p + near_p) / d;
    m[3][3] = 1.0f;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            m[r][c] *= scale;
        }
    }
}

// Builds a look-at view matrix (matching rom_gu_look_at_f).
void pmc_build_look_at_f(f32 m[4][4], f32 eye_x, f32 eye_y, f32 eye_z,
                         f32 at_x, f32 at_y, f32 at_z, f32 up_in_x, f32 up_in_y, f32 up_in_z) {
    native::math_mtx_identity_native(m);
    const f32 dx = at_x - eye_x;
    const f32 dy = at_y - eye_y;
    const f32 dz = at_z - eye_z;
    const f32 fwd_len_sq = (dx * dx) + (dy * dy) + (dz * dz);
    f32 fwd_len = std::sqrt(fwd_len_sq);
    if (fwd_len != fwd_len) {
        fwd_len = native::math_sqrtf(fwd_len_sq);
    }
    const f32 inv_fwd = static_cast<f32>(*P<f64>(nm::addr::f64_lookat_inv_fwd_a) / static_cast<f64>(fwd_len));
    const f32 fwd_x = dx * inv_fwd;
    const f32 fwd_y = dy * inv_fwd;
    const f32 fwd_z = dz * inv_fwd;

    const f32 side_raw_x = (up_in_y * fwd_z) - (up_in_z * fwd_y);
    const f32 side_raw_y = (up_in_z * fwd_x) - (up_in_x * fwd_z);
    const f32 side_raw_z = (up_in_x * fwd_y) - (up_in_y * fwd_x);
    const f32 side_len_sq = (side_raw_x * side_raw_x) + (side_raw_y * side_raw_y) + (side_raw_z * side_raw_z);
    f32 side_len = std::sqrt(side_len_sq);
    if (side_len != side_len) {
        side_len = native::math_sqrtf(side_len_sq);
    }
    const s32 one_hi = *P<s32>(nm::addr::f64_lookat_one_hi_a);
    const s32 one_lo = *P<s32>(nm::addr::f64_lookat_one_lo_a);
    const f64 one_val = GLUE_F64(one_hi, one_lo);
    const f32 inv_side = static_cast<f32>(one_val / static_cast<f64>(side_len));
    const f32 side_x = side_raw_x * inv_side;
    const f32 side_y = side_raw_y * inv_side;
    const f32 side_z = side_raw_z * inv_side;

    const f32 up_raw_x = (fwd_y * side_z) - (fwd_z * side_y);
    const f32 up_raw_y = (fwd_z * side_x) - (fwd_x * side_z);
    const f32 up_raw_z = (fwd_x * side_y) - (fwd_y * side_x);
    const f32 up_len_sq = (up_raw_x * up_raw_x) + (up_raw_y * up_raw_y) + (up_raw_z * up_raw_z);
    f32 up_len = std::sqrt(up_len_sq);
    if (up_len != up_len) {
        up_len = native::math_sqrtf(up_len_sq);
    }
    const f32 inv_up = static_cast<f32>(one_val / static_cast<f64>(up_len));
    const f32 up_x = up_raw_x * inv_up;
    const f32 up_y = up_raw_y * inv_up;
    const f32 up_z = up_raw_z * inv_up;

    m[0][0] = side_x; m[0][1] = up_x; m[0][2] = fwd_x; m[0][3] = 0.0f;
    m[1][0] = side_y; m[1][1] = up_y; m[1][2] = fwd_y; m[1][3] = 0.0f;
    m[2][0] = side_z; m[2][1] = up_z; m[2][2] = fwd_z; m[2][3] = 0.0f;
    m[3][0] = -((eye_x * side_x) + (eye_y * side_y) + (eye_z * side_z));
    m[3][1] = -((eye_x * up_x)   + (eye_y * up_y)   + (eye_z * up_z));
    m[3][2] = -((eye_x * fwd_x)  + (eye_y * fwd_y)  + (eye_z * fwd_z));
    m[3][3] = 1.0f;
}

} // namespace

// func_8003749C (cont_data_crc)
// Computes the 8-bit CRC of a 32-byte Controller Pak data block (bitwise, polynomial 0x85).
s32 pmc_cont_data_crc(P<u8> data) {
    s32 crc = 0;
    u32 rem = 0x20;
    P<u8> p = data;
    do {
        u32 mask = 0x80;
        u32 byte = *p;
        s32 bit = (s32)(byte & 0x80u);
        do {
            crc *= 2;
            if (bit != 0) {
                if (!(crc & 0x100)) {
                    crc += 1;
                } else {
                    crc ^= 0x84;
                }
            } else if (crc & 0x100) {
                crc ^= 0x85;
            }
            mask >>= 1;
            bit = (s32)(byte & mask);
        } while (mask != 0);
        rem -= 1;
        p += 1;
    } while (rem != 0);
    do {
        crc *= 2;
        if (crc & 0x100) {
            crc ^= 0x85;
        }
        rem += 1;
    } while (rem < 8u);
    return crc & 0xFF;
}

// func_8003AB8C (pfs_request_data)
// Fills the PIF command buffer with one "request status" style packet per controller channel,
// carrying `command`, and terminates it with 0xFE. Also records the command as the last one sent.
void pmc_pfs_request_data(s32 command) {
    s32 channels = (s32)nm::controller_channels();
    P<s8> dst(nm::addr::pak_pif_buffer);
    nm::pak_pif_status() = 1;
    nm::ref<s8>(nm::addr::pif_last_command) = (s8)command;
    s32 i = 0;
    if (channels > 0) {
        do {
            nm::view::PifCmdPacketView(dst).tx_len() = static_cast<s8>(0xFF);            nm::view::PifCmdPacketView(dst).rx_len() = static_cast<s8>(0x01);            nm::view::PifCmdPacketView(dst).cmd() = 0x03;            nm::view::PifCmdPacketView(dst).arg0() = static_cast<s8>((u8)command);            nm::view::PifCmdPacketView(dst).arg1() = static_cast<s8>(0xFF);            nm::view::PifCmdPacketView(dst).arg2() = static_cast<s8>(0xFF);            nm::view::PifCmdPacketView(dst).byte_6() = 0xFF;
            nm::view::PifCmdPacketView(dst).byte_7() = 0xFF;
            i += 1;
            dst += 8;
        } while (i < (s32)nm::controller_channels());
    }
    *dst = (s8)0xFE;
}

// func_8003AC30 (pfs_get_init_data)
// Decodes the PIF replies after a status request: for each channel stores the error bits and, when
// there is no error, the device type word and status byte. *pattern receives the bitmask of channels that answered.
void pmc_pfs_get_init_data(P<s8> pattern, P<s16> data) {
    s32 mask = 0;
    u32 src = nm::addr::pak_pif_buffer;
    s32 i = 0;
    P<s16> data_at = data;
    if ((s32)nm::controller_channels() > 0) {
        P<void> entry_at = data + 2;
        do {
            u32 b2 = nm::view::PifContReplyView(src).b2();
            u32 err = (b2 & 0xC0u) >> 4;
            nm::view::CharPairView(entry_at).c1_s() = (s8)err;
            if (err == 0) {
                u32 b4 = nm::view::PifContReplyView(src).b4();
                u32 b5 = nm::view::PifContReplyView(src).b5();
                u32 b6 = nm::view::PifContReplyView(src).b6();
                *data_at = (s16)(b4 | (b5 << 8));
                mask |= 1 << (i & 31);
                *P<u8>(entry_at) = (u8)b6;
            }
            i += 1;
            src += 8;
            entry_at += 4;
            data_at += 4;
        } while (i < (s32)nm::controller_channels());
    }
    *pattern = (s8)mask;
}

// func_800DCF74 (draw_menu_text_stretched)
// Draws a piece of menu text stretched: fetches its cached text picture, wraps the draw in the
// menu's setup/teardown display lists and advances *display_list. Nothing is drawn if the picture is missing.
void pmc_draw_menu_text_stretched_dl(u32& dl, s32 text, s32 x, s32 y, s32 level, s32 style, s32 flags) {
    s32 picture = native::tfs_menu_text_picture(text, style);
    if (picture != 0) {
        u32 g = dl;
        nm::view::GfxView(g)[0].w0() = (s32)0xDE000000;
        nm::view::GfxView(g)[0].w1() = 0xF3780;
        nm::view::GfxView(g)[1].w0() = (s32)0xDE000000;
        nm::view::GfxView(g)[1].w1() = 0xF3748;
        g += 0x10u;
        native::awa_load_shared_palette_dl(g);
        native::rom_draw_text_texture_stretched_dl(g, static_cast<s32>(P<void>(nm::view::TextTextureView(picture).picture()).a), x, y, (s32)nm::view::TextTextureView(picture).pitch(), (s32)nm::view::TextTextureView(picture).height(), (s32)nm::view::TextTextureView(picture).width(), level, style, flags);
        nm::view::GfxView(g).w0() = (s32)0xDE000000;
        nm::view::GfxView(g).w1() = 0xF37B0;
        dl = g + 8u;
    }
}

void pmc_draw_menu_text_stretched(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 level, s32 style, s32 flags) {
    u32 dl = *P<u32>(display_list.a);
    pmc_draw_menu_text_stretched_dl(dl, text, x, y, level, style, flags);
    *display_list = P<void>(dl);
}

// func_800E2E88 (load_options_from_save)
// Unpacks the options stored in the save image: the 24-bit packed option word (display, camera, sound,
// music volume, arena choice) and the four 24-bit controller button layouts (eight 3-bit fields each).
void pmc_load_options_from_save(void) {
    P<void> save_img = nm::save_image();
    u32 packed = (u32)nm::view::SaveImageView(save_img).options_packed_0()
               | ((u32)nm::view::SaveImageView(save_img).options_packed_1() << 8)
               | ((u32)nm::view::SaveImageView(save_img).options_packed_2() << 16);
    nm::ref<s8>(nm::addr::option_9468) = (s8)(packed & 7u);
    nm::ref<s8>(nm::addr::option_9469) = (s8)((packed >> 3) & 1u);
    nm::ref<s8>(nm::addr::option_946a) = (s8)((packed >> 4) & 1u);
    nm::camera_mode_option() = static_cast<u8>((packed >> 5) & 1u);
    nm::ref<s8>(nm::addr::sound_mode_option) = (s8)((packed >> 6) & 1u);
    nm::ref<s8>(nm::addr::sound_screen_middle_option) = (s8)((packed >> 7) & 7u);
    nm::ref<s8>(nm::addr::music_volume_option) = (s8)((packed >> 10) & 3u);
    nm::ref<s8>(nm::addr::select_arena) = (s8)((packed >> 12) & 0xFu);
    nm::option_byte_8() = (s8)((packed >> 16) & 3u);

    // Four button layouts, three bytes each, starting at save offset 0x6B5B.
    s32 entry_at = 0x6B5B;
    s32 offset = 0;
    for (s32 i = 0; i < 4; i++) {
        P<void> layout = nm::save_image() + entry_at;
        entry_at += 3;
        u32 pl = (u32)nm::view::ColourRgb8View(layout).r()
               | ((u32)nm::view::ColourRgb8View(layout).g() << 8)
               | ((u32)nm::view::ColourRgb8View(layout).b() << 16);
        *P<s8>(nm::addr::button_layouts + offset) = (s8)(pl & 7u);
        *P<s8>(nm::addr::button_layout_value_1 + offset) = (s8)((pl >> 3) & 7u);
        *P<s8>(nm::addr::button_layout_value_2 + offset) = (s8)((pl >> 6) & 7u);
        *P<s8>(nm::addr::button_layout_value_3 + offset) = (s8)((pl >> 9) & 7u);
        *P<s8>(nm::addr::button_layout_value_4 + offset) = (s8)((pl >> 12) & 7u);
        *P<s8>(nm::addr::button_layout_value_5 + offset) = (s8)((pl >> 15) & 7u);
        *P<s8>(nm::addr::button_layout_value_6 + offset) = (s8)((pl >> 18) & 7u);
        *P<s8>(nm::addr::button_layout_value_7 + offset) = (s8)(pl >> 21);
        offset += 9;
    }
}

// func_80106FF0 (init_scene_layer_bones)
// Builds the three scene layer bones (front, middle, back) under `parent`, each with its own draw
// object on the draw list; the back layer links on to the intro layers. Returns the front layer bone.
s32 pmc_init_scene_layer_bones(s32 parent) {
    native::eng_init_bone((s32)nm::addr::scene_front_layer_bone, 0, 0, 0, 0);
    nm::scene_front_layer_bone_next() = (s32)nm::addr::scene_middle_layer_bone;
    nm::scene_front_layer_bone() = parent;
    nm::scene_front_layer_bone_vertices() = (s32)nm::addr::scene_layer_bone_vertices;
    nm::scene_front_layer_bone_list() = (s32)nm::addr::scene_layer_bone_display_list;
    native::eng_give_bone_draw_object((s32)nm::addr::scene_front_layer_bone, 1);
    native::qcs_add_to_draw_list_once((s32)nm::addr::scene_front_layer_bone);
    nm::view::DrawObjectView(nm::scene_front_layer_bone_draw_object()).depth_bias() = 32767.0f;

    native::eng_init_bone((s32)nm::addr::scene_middle_layer_bone, 3, 0, 0, 0);
    nm::scene_middle_layer_bone_next() = (s32)nm::addr::scene_back_layer_bone;
    nm::scene_middle_layer_bone() = parent;
    nm::scene_middle_layer_bone_vertices() = (s32)nm::addr::scene_layer_bone_vertices;
    nm::scene_middle_layer_bone_list() = (s32)nm::addr::scene_layer_bone_display_list;
    native::eng_give_bone_draw_object((s32)nm::addr::scene_middle_layer_bone, 1);
    native::qcs_add_to_draw_list_once((s32)nm::addr::scene_middle_layer_bone);
    nm::view::DrawObjectView(nm::scene_middle_layer_bone_draw_object()).depth_bias() = 32767.0f;

    native::eng_init_bone((s32)nm::addr::scene_back_layer_bone, 5, 0, 0, 0);
    nm::scene_back_layer_bone_next() = native::agm_init_intro_layers(parent);
    nm::scene_back_layer_bone() = parent;
    nm::scene_back_layer_bone_vertices() = (s32)nm::addr::scene_layer_bone_vertices;
    nm::scene_back_layer_bone_list() = (s32)nm::addr::scene_layer_bone_display_list;
    native::eng_give_bone_draw_object((s32)nm::addr::scene_back_layer_bone, 1);
    native::qcs_add_to_draw_list_once((s32)nm::addr::scene_back_layer_bone);
    nm::view::DrawObjectView(nm::scene_back_layer_bone_draw_object()).depth_bias() = -32767.0f;
    return (s32)nm::addr::scene_front_layer_bone;
}

// func_8010B4A0 (swap_picks)
// Swaps match picks a and b (12-byte records). When match type bit 1 is set the picks are stored
// in 24-byte pairs and both halves are swapped.
void pmc_swap_picks(s32 a, s32 b) {
    auto swap12 = [](u32 x, u32 y) {
        for (u32 i = 0; i < 0xCu; ++i) {
            const u8 t = *P<u8>(x + i);
            *P<u8>(x + i) = *P<u8>(y + i);
            *P<u8>(y + i) = t;
        }
    };
    u32 base = nm::addr::select_picks;
    u32 p_a;
    u32 p_b;
    if (nm::match_type() & 2) {
        u32 a_off = (u32)(a * 0x18);
        u32 b_off = (u32)(b * 0x18);
        swap12(base + a_off, base + b_off);
        u32 base2 = nm::addr::select_pick_1;
        p_a = base2 + a_off;
        p_b = base2 + b_off;
    } else {
        p_a = base + (u32)(a * 0xC);
        p_b = base + (u32)(b * 0xC);
    }
    swap12(p_a, p_b);
}

// func_8010E928 (wrestler_state_64_at_man_seated_in_corner)
// Wrestler state handler (state 64, at a man seated in the corner): phase 0 starts animation 0x2F2D
// and a placement slide towards the target; then each frame steps the slide and checks for the animation's end.
void pmc_wrestler_state_64_at_man_seated_in_corner(P<void> step) {
    P<void> wrestler = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
    } else {
        native::ama_start_animation((s32)wrestler, 0x2F2D, 2);
        P<void> his = nm::view::StepContextView(step).his_record();
        s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::glc2_start_placement_slide((s32)his, target, 0);
        P<void> his2 = nm::view::StepContextView(step).his_record();
        s32 new_phase = nm::view::WrestlerView(his2).phase() + 1;
        nm::view::WrestlerView(his2).phase() = new_phase;
        wrestler = nm::view::StepContextView(step).his_record();
    }
    native::chs_step_timed_slide((s32)wrestler, 0);
    native::maf_on_animation_ending((s32)step, 0);
}

// func_8011C948 (draw_quad)
// Emits a textured quad: loads four vertices from the menu vertex buffer, fills them from the
// given corners and texture coordinates, and adds two triangles. Advances *display_list.
void pmc_draw_quad(P<P<s32>> display_list, s32 x0, s32 arg2, s32 arg3, s32 arg4, s32 s0, s32 t0, s32 s1, s32 t1) {
    P<s32> g = *display_list;
    s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::Quad4iView(g).w0() = 0x01004008;
    s32 phys = native::os_virtual_to_physical(vtx_cur);
    s32 vtx_cur2 = nm::menu_vertex_cursor();
    nm::view::Quad4iView(g).w1() = phys;
    nm::menu_vertex_cursor() = vtx_cur2 + 0x10;
    native::awa_fill_quad_vertices(vtx_cur2, x0, arg2, arg3, arg4, s0, t0, s1, t1);
    nm::view::Quad4iView(g).w2() = 0x07000206;
    nm::view::Quad4iView(g).w3() = 0x604;
    nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
    *display_list = g + 0x10;
}

// func_801380F8 (try_tag_corner_wait)
// Tag match helper: sends a wrestler to the "wait at the tag corner" state (0x95) when appropriate.
// A wrestler in state 1 goes when he is at his own corner; otherwise an illegal man goes depending
// on his control flags and corner value. Returns 1 if the state was changed.
s32 pmc_try_tag_corner_wait(P<void> wrestler) {
    if (nm::view::WrestlerView(wrestler).state() == 1) {
        if ((nm::match_flags() & 0x2000) && !(nm::match_rules() & 0x40)) {
            if (native::phys_at_own_tag_corner((s32)wrestler) != 0) {
                native::wh_change_state((s32)wrestler, 0x95);
                return 1;
            }
        }
        return 0;
    }
    if (nm::match_flags() & 0x2000) {
        u8 ctrl = nm::view::WrestlerView(wrestler).control_flags();
        if (!(ctrl & 0x10u)) {
            if (ctrl & 0x20u) {
                if (nm::view::WrestlerView(wrestler).corner() != 0) {
                    return 0;
                }
                native::wh_change_state((s32)wrestler, 0x95);
                nm::view::WrestlerView(wrestler).phase() = 2;
                return 1;
            }
            if (nm::view::WrestlerView(wrestler).corner() == 2) {
                native::wh_change_state((s32)wrestler, 0x95);
                nm::view::WrestlerView(wrestler).phase() = 2;
                return 1;
            }
        }
    }
    return 0;
}

static void pmc_set_card_rows_y_impl(s32 row, s32 y) {
    if (row == 0) {
        P<void> row_at = nm::card_screen_rows() + 0x330;
        for (s32 r = 6; r < 9; r++) {
            if (nm::view::MenuRowView(row_at).alpha() != 0) {
                pmc_set_card_rows_y_impl((s32)row_at, 0);
                nm::view::MenuRowView(row_at).y() = (f32)y;
            }
            row_at += 0x88;
        }
        return;
    }
    nm::view::MenuRowView(row).y() = -40.0f;
    s32 add;
    if (y != 0) {
        u16 flags = nm::view::MenuRowView(row).flags();
        nm::view::MenuRowView(row).alpha() = (s8)0xFF;
        nm::view::MenuRowView(row).flags() = (u16)(flags & 0xFFF0u);
        native::menu_start_row_slide(row, 3, 0x50, 0xA0);
        add = 0;
    } else {
        native::menu_start_row_slide(row, 0, 0x30, 0xC0);
        add = 1;
    }
    native::mn_set_row_layer(P<void>((u32)row), add);
}

// func_80138FBC (set_card_rows_y)
// Positions card screen rows. With row 0 it restarts each visible row 6-8 and sets its height to y.
// With a row pointer it moves the row to y = -40 and starts a row slide: type 3 with the row made
// fully opaque and enabled when y is non-zero, otherwise type 0. The row's layer is set to match.
s32 pmc_set_card_rows_y(s32 row, s32 y) {
    pmc_set_card_rows_y_impl(row, y);
    return 0;
}

// func_80139C28 (place_card_rows)
// Places the four card rows at their table positions and starts a row slide on each: type 0 when
// `slide` is non-zero, otherwise type 3 with the row made fully opaque and enabled.
void pmc_place_card_rows(s32 slide) {
    s32 menu_row = static_cast<s32>(nm::card_screen_rows());
    P<s16> x_at(nm::addr::card_row_places_x);
    P<s16> y_at(nm::addr::card_row_places_y);
    for (s32 i = 0; i < 4; i++) {
        nm::view::MenuRowView(menu_row).x() = (f32)*x_at;
        nm::view::MenuRowView(menu_row).y() = (f32)*y_at;
        if (slide != 0) {
            native::menu_start_row_slide(menu_row, 0, 0x30, 0xC0);
        } else {
            native::menu_start_row_slide(menu_row, 3, 0x50, 0xA0);
            u16 flags = nm::view::MenuRowView(menu_row).flags();
            nm::view::MenuRowView(menu_row).alpha() = (s8)0xFF;
            nm::view::MenuRowView(menu_row).flags() = (u16)(flags & 0xFFF0u);
        }
        menu_row += 0x88;
        x_at += 4;
        y_at += 4;
    }
}

// func_80142E24 (held_weapon_kind)
// Returns the kind of weapon the wrestler holds from his held flags: -1 if none, 1, 2 or 3 for
// flags 4, 8 and 0x20, 0 when flag 2 or 0x10 is set; otherwise the caller's v1 register value passes through.
s32 pmc_held_weapon_kind(P<void> wrestler) {
    s32 in_v1 = 0;
    s32 held = (s32)nm::view::WrestlerView(wrestler).held_flags();
    s32 kind;
    if ((held & 1) == 0) {
        kind = -1;
    } else {
        s32 mask1 = -(s32)((held & 2) == 0);
        s32 kind_so_far = in_v1 & mask1;
        if (held & 4) kind_so_far = 1;
        if (held & 8) kind_so_far = 2;
        s32 mask4 = -(s32)((held & 0x10) == 0);
        kind = kind_so_far & mask4;
        if (held & 0x20) kind = 3;
    }
    return kind;
}

// func_8000C7EC (point_colours_to_greyscale)
// In greyscale mode, converts the colours of `count` 16-byte points to grey using weighted green
// and blue and the average of the three channels.
void pmc_point_colours_to_greyscale(s32 points, s32 count) {
    if ((s32)nm::greyscale_mode() != 1) {
        return;
    }
    s32 count2 = (s32)(s16)count;
    if (count2 <= 0) {
        return;
    }
    f64 w_g = nm::f64_0p7_2();
    f64 w_b = nm::f64_0p4_2();
    f64 w_avg = nm::f64_0p3333333333333333_2();
    P<void> rec(points + 0xE);
    s32 idx = 0;
    do {
        s32 g = *P<s8>(rec - 1);
        s32 b = *P<s8>(rec);
        s32 r = *P<s8>(rec - 2);
        *P<s8>(rec - 1) = (s8)LIFT_TRUNC_W_D((f64)g * w_g);
        s32 g2 = *P<s8>(rec - 1);
        s32 b_scaled = LIFT_TRUNC_W_D((f64)b * w_b);
        s32 grey = LIFT_TRUNC_W_D((f64)(r + g2 + (s32)(s8)b_scaled) * w_avg);
        *P<s8>(rec - 2) = (s8)grey;
        u8 grey_u = *P<u8>(rec - 2);
        *P<s8>(rec - 1) = (s8)grey;
        *P<s8>(rec) = (s8)grey_u;
        idx += 1;
        rec += 0x10;
    } while ((idx & 0xFFFF) < count2);
}

// func_80028D64 (channel_auto_pan_step)
// Advances a sound channel's auto-pan until its pan clock catches up with the channel clock: the
// pan sweeps by the pan speed and reverses direction at either end (0 and 0x7F).
void pmc_channel_auto_pan_step(P<void> channel) {
    s32 pan_speed = (s32)nm::view::SoundChannelView(channel).auto_pan_speed();
    do {
        u32 frac = (u32)((s32)nm::view::SoundChannelView(channel).auto_pan_fraction() + pan_speed);
        nm::view::SoundChannelView(channel).auto_pan_clock() = nm::view::SoundChannelView(channel).auto_pan_clock() + 0x100;
        if (frac < 0x40u) {
            nm::view::SoundChannelView(channel).auto_pan_fraction() = (u8)frac;
        } else {
            u8 dir = nm::view::SoundChannelView(channel).auto_pan_direction();
            u32 delta = frac >> 6;
            nm::view::SoundChannelView(channel).auto_pan_fraction() = (u8)(frac & 0x3Fu);
            if (dir == 0) {
                u32 pan = (u32)static_cast<u8>(nm::view::SoundChannelView(channel).pan()) + delta;
                nm::view::SoundChannelView(channel).pan() = (u8)pan;
                if ((pan & 0xFFu) >= 0x80u) {
                    nm::view::SoundChannelView(channel).pan() = 0x7Fu;
                    nm::view::SoundChannelView(channel).auto_pan_direction() = 1u;
                }
            } else {
                u32 pan = (u32)static_cast<u8>(nm::view::SoundChannelView(channel).pan()) - delta;
                nm::view::SoundChannelView(channel).pan() = (u8)pan;
                u32 pan_b = pan & 0xFFu;
                if (pan_b >= 0x80u || pan_b == 0) {
                    nm::view::SoundChannelView(channel).pan() = 0u;
                    nm::view::SoundChannelView(channel).auto_pan_direction() = 0u;
                }
            }
        }
    } while ((s32)(nm::view::SoundChannelView(channel).auto_pan_clock() - nm::view::SoundChannelView(channel).clock()) < 0);
}

// func_80030EE4 (al_load_new)
// Creates an audio load filter: sets its handlers, allocates its ADPCM state and loop state
// blocks, and obtains the DMA callback by calling dma_new.
void pmc_al_load_new(s32 filter, s32 dma_new, s32 heap) {
    native::misc_al_filter_new(P<void>((u32)filter), (s32)nm::addr::fn_al_load_pull, (s32)nm::addr::fn_al_load_param, 0);
    s32 block = native::mem_al_heap_alloc(P<void>((u32)heap), 1, 0x20);
    nm::view::ALLoadFilterView(filter).state() = P<void>(block);
    s32 block2 = native::mem_al_heap_alloc(P<void>((u32)heap), 1, 0x20);
    nm::view::ALLoadFilterView(filter).loop_state() = P<void>(block2);
    nm::view::ALLoadFilterView(filter).dma() = native::dispatch_al_dma_new_native((u32)dma_new, filter + 0x34);
    nm::view::ALLoadFilterView(filter).last_sample() = 0;
    nm::view::ALLoadFilterView(filter).first() = 1;
    nm::view::ALLoadFilterView(filter).mem_in() = 0;
}

// func_800DBB88 (set_up_name_boxes)
// Sets up the name boxes: loads the fonts, creates the name box bone with an orthographic
// 480x240 screen matrix, terminates both display list buffers and resets the upper and lower boxes.
void pmc_set_up_name_boxes(void) {
    f32 ortho_mtx[4][4];
    f32 look_at_mtx[4][4];
    f32 screen_mtx[4][4];
    native::hfs_load_fonts(1);
    native::eng_init_bone((s32)nm::addr::name_box_bone, 5, 0, 0, 0);
    native::eng_give_bone_draw_object((s32)nm::addr::name_box_bone, 0);
    native::qcs_add_to_draw_list_once((s32)nm::addr::name_box_bone);
    pmc_build_ortho_f(ortho_mtx, 0.0f, 480.0f, 0.0f, 240.0f, -1.0f, 10.0f, 1.0f);
    pmc_build_look_at_f(look_at_mtx, 0.0f, 240.0f, -1.0f, 0.0f, 240.0f, 0.0f, 0.0f, -1.0f, 0.0f);
    native::math_mtx_cat_f_native(look_at_mtx, ortho_mtx, screen_mtx);
    for (u32 r = 0; r < 4u; ++r) {
        for (u32 c = 0; c < 4u; ++c) {
            *P<f32>(nm::addr::name_box_screen_matrix + (r * 4u + c) * 4u) = screen_mtx[r][c];
        }
    }
    P<s32> screen_bone = nm::name_box_screen_bone();
    nm::name_box_bone_own_display_list() = 1;
    *screen_bone |= 0x80;
    nm::view::DrawObjectView(nm::name_box_screen_bone()).depth_bias() = -5000.0f;
    *P<f32>(nm::name_box_screen_bone() + 0x20) = 100.0f;
    P<void> rec(nm::addr::name_box_list_buffers);
    for (u32 i = 0; i < 2u; i++) {
        nm::view::GfxView(rec).w0() = (s32)0xDF000000u;
        nm::view::GfxView(rec).w1() = 0;
        rec += 0x800;
    }
    *P<s16>(nm::addr::name_boxes_reset_short) = 0;
    native::mn_reset_lower_name_box();
    native::mn_reset_upper_name_box();
}

// func_800E175C (glyph_width)
// Measures a small-font glyph by scanning its 10x16 cell in the glyph sheet for set pixels;
// returns leftmost + rightmost used column + 2.
s32 pmc_glyph_width(s32 character) {
    s32 max_col = 0;
    s32 min_col = 5;
    s32 idx = native::gta_font_glyph_index(character & 0xFF) & 0xFF;
    s32 gx = (idx & 0xF) * 0xA;
    s32 gy = idx & 0xF0;
    for (s32 i = 0; i < 0x10; i++) {
        for (s32 j = 0; j < 0xA; j++) {
            s32 bit = native::misc_bitmap_bit((s32)nm::addr::small_font_glyph_sheet, gx + j, gy + i);
            if (bit & 0xFF) {
                if (j < min_col) min_col = j;
                if (max_col < j) max_col = j;
            }
        }
    }
    return min_col + max_col + 2;
}

// func_800EA368 (league_result)
// Works out the league result from the standings: the entrant in first place, or -1 / -2 when the
// placings indicate a tie for first or second. Sets save-state bit 4 when exactly two rows share that tied place.
u32 pmc_league_result(void) {
    u32 result = nm::league_standings_entrant();
    P<u8> standing(nm::addr::league_standings_entrant - 1);
    if (nm::save_state() & 2) {
        if (nm::league_standings_row_2_place() != 1) {
            u8 p1 = nm::league_standings_row_1_place();
            if (p1 == 2 && nm::view::Bytes4View(nm::addr::league_standings_entrant).b3() == p1) {
                result = (u32)-2;
            }
        } else {
            result = (u32)-1;
        }
    } else if (nm::league_standings_row_1_place() == 1) {
        result = (u32)-1;
    }
    s32 rows = nm::entrant_count();
    s32 tied = 0;
    for (s32 row = 0; row < rows; row++) {
        if ((result == (u32)-1 && *standing == 1) || (result == (u32)-2 && *standing == 2)) {
            tied += 1;
        }
        standing += 2;
    }
    if (tied == 2) {
        nm::save_state() |= 4;
    }
    return result;
}

// func_800EA504 (reveal_text_lines)
// Reveals story card text line by line: each non-empty line is requested as a sprite 14 pixels
// apart, and lines appear one at a time as the front-end timer advances.
void pmc_reveal_text_lines(s32 text, s32 x, s32 first) {
    s32 shown = first;
    s32 line = native::story_card_text(text);
    if (line == 0) {
        return;
    }
    u8 ch = *P<u8>(line);
    if (ch == 0) {
        return;
    }
    s32 y = first * 0xE + 0x2A;
    for (;;) {
        if (nm::front_end_timer() < shown) {
            break;
        }
        if (ch != 0xA) {
            native::hooks_sprite_request(line, x + 0x30, y, 0x31, 4);
            shown += 1;
        }
        line = static_cast<s32>(native::chs_skip_text_line(line).a);
        ch = *P<u8>(line);
        y += 0xE;
        if (ch == 0) {
            break;
        }
    }
}

// func_8010E550 (wrestler_state_2_round_apron_corner)
// Wrestler state handler (state 2, round the apron corner): phase 0 starts animation 0x2E13 or
// 0x2E14 depending on flag bit 4; phase 1 waits for the animation to end.
void pmc_wrestler_state_2_round_apron_corner(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::maf_on_animation_ending((s32)step, 0);
        }
        return;
    }
    s32 bit2 = nm::view::WrestlerView(his).flags_8a() & 4;
    s32 file = (bit2 != 0) ? 0x2E13 : 0x2E14;
    native::ama_start_animation((s32)his, file, 0);
    P<void> his2 = nm::view::StepContextView(step).his_record();
    s32 new_phase = nm::view::WrestlerView(his2).phase() + 1;
    nm::view::WrestlerView(his2).phase() = new_phase;
}

// func_8011388C (build_menu_bone_chain)
// Builds the three-bone menu chain (outer, middle, inner) under `root`, each with a draw object;
// the inner bone links on to `draw_list`. Returns the outer bone.
s32 pmc_build_menu_bone_chain(s32 root, s32 draw_list) {
    native::eng_init_bone((s32)nm::addr::menu_chain_bone_outer, 0, 0, 0, 0);
    nm::menu_chain_bone_outer_next() = (s32)nm::addr::menu_chain_bone_middle;
    nm::menu_chain_bone_outer() = root;
    nm::menu_chain_bone_outer_vertices() = (s32)nm::addr::scene_layer_bone_vertices;
    nm::menu_chain_bone_outer_display_list() = (s32)nm::addr::scene_layer_bone_display_list;
    native::eng_give_bone_draw_object((s32)nm::addr::menu_chain_bone_outer, 1);
    native::qcs_add_to_draw_list_once((s32)nm::addr::menu_chain_bone_outer);
    nm::view::DrawObjectView(nm::menu_chain_bone_outer_draw_object()).depth_bias() = 16384.0f;

    native::eng_init_bone((s32)nm::addr::menu_chain_bone_middle, 3, 0, 0, 0);
    nm::menu_chain_bone_middle_next() = (s32)nm::addr::menu_chain_bone_inner;
    nm::menu_chain_bone_middle() = root;
    nm::menu_chain_bone_middle_vertices() = (s32)nm::addr::scene_layer_bone_vertices;
    nm::menu_chain_bone_middle_display_list() = (s32)nm::addr::scene_layer_bone_display_list;
    native::eng_give_bone_draw_object((s32)nm::addr::menu_chain_bone_middle, 1);
    native::qcs_add_to_draw_list_once((s32)nm::addr::menu_chain_bone_middle);
    nm::view::DrawObjectView(nm::menu_chain_bone_middle_draw_object()).depth_bias() = 16384.0f;

    native::eng_init_bone((s32)nm::addr::menu_chain_bone_inner, 5, 0, 0, 0);
    nm::menu_chain_bone_inner_next() = draw_list;
    nm::menu_chain_bone_inner() = root;
    nm::menu_chain_bone_inner_vertices() = (s32)nm::addr::scene_layer_bone_vertices;
    nm::menu_chain_bone_inner_display_list() = (s32)nm::addr::scene_layer_bone_display_list;
    native::eng_give_bone_draw_object((s32)nm::addr::menu_chain_bone_inner, 1);
    native::qcs_add_to_draw_list_once((s32)nm::addr::menu_chain_bone_inner);
    nm::view::DrawObjectView(nm::menu_chain_bone_inner_draw_object()).depth_bias() = -16384.0f;
    return (s32)nm::addr::menu_chain_bone_outer;
}

// func_80123E40 (select_picture_widgets)
// Creates (show != 0) or removes the Superstar picture widgets on the select screen; the paired
// select modes 4 and 5 get a second picture and a small centre picture.
void pmc_select_picture_widgets(s32 show) {
    if (show & 0xFF) {
        s32 pic_x = ((u32)(nm::select_mode() - 4) < 2u) ? 0x46 : 0x78;
        native::gla_make_picture_widget(1, 0x27, 0x104, pic_x, 0x50, 0x50, 0x4A96, 0x4A95, -1, -1, 0x1001);
        native::gwm_menu_widget_command(1, 0x27, 8, -0xE1E1E2, 0, 0);
        native::gwm_menu_widget_command(1, 0x27, 0x10, 0xA, 0, 0);
        if ((u32)(nm::select_mode() - 4) < 2u) {
            native::gla_make_picture_widget(1, 0x2A, 0x104, pic_x + 0x46, 0x50, 0x50, 0x4A96, 0x4A95, -1, -1, 0x1001);
            native::gwm_menu_widget_command(1, 0x2A, 8, -0xE1E1E2, 0, 0);
            native::gwm_menu_widget_command(1, 0x2A, 0x10, 0xA, 0, 0);
            native::gla_make_picture_widget(1, 0x38, 0x104, pic_x + 0x23, 0x18, 0x18, 0x4A9E, 0x4A9D, -1, -1, 0);
            native::gwm_menu_widget_command(1, 0x38, 0x10, 0xA, 0, 0);
        }
    } else {
        native::gwm_menu_widget_command(1, 0x27, 0xF, 5, 0, 0);
        if ((u32)(nm::select_mode() - 4) < 2u) {
            native::gwm_menu_widget_command(1, 0x2A, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(1, 0x38, 0xF, 5, 0, 0);
        }
    }
}

// func_8012FCF8 (fill_round_robin_matches)
// Fills the tournament match records with every pairing (i, j) of the entrants for a round-robin
// league and clears each entrant's standing.
void pmc_fill_round_robin_matches(s32 first) {
    s32 limit = (s32)nm::entrant_count() - 1;
    if (limit <= 0) {
        return;
    }
    s32 first_x8 = first * 8;
    s32 i = 0;
    s32 loop_again;
    do {
        s32 j = i + 1;
        if (j < (s32)nm::entrant_count()) {
            P<void> rec(nm::addr::tournament_match_records + first_x8);
            do {
                nm::view::StorySaveTextRecView(rec).b6() = (s8)i;
                nm::view::StorySaveTextRecView(rec).b7() = (s8)j;
                nm::view::StorySaveTextRecView(rec).b2() = 0;
                j += 1;
            } while (j < (s32)nm::entrant_count());
        }
        *P<s8>(nm::addr::entrant_standings + i) = 0;
        i += 1;
        loop_again = (i < ((s32)nm::entrant_count() - 1)) ? 1 : 0;
    } while (loop_again != 0);
}

// func_80141D34 (menu_widget_pointer)
// Returns the address of menu widget `index` (0x13C bytes each) in a widget pool. Flag bits
// 0x1000, 0x2000 and 0x4000 in the index select pool 0, 1 or 2 instead; an unknown pool returns 0.
s32 pmc_menu_widget_pointer(s32 pool, s32 index) {
    s32 p = pool;
    s32 idx = index;
    if (idx & 0x1000) {
        idx &= ~0x1000;
        p = 0;
    }
    if (idx & 0x2000) {
        idx &= ~0x2000;
        p = 1;
    }
    if (idx & 0x4000) {
        idx &= ~0x4000;
        p = 2;
    }
    if (p == 1) {
        u32 half = nm::widget_pool_half();
        return *P<s32>(nm::addr::widget_double_pool + half * 4) + idx * 0x13C;
    }
    s32 base;
    if (p == 0) {
        base = nm::widget_pool_0();
    } else if (p == 2) {
        base = nm::widget_pool_3();
    } else if (p == 3) {
        base = nm::widget_pool_4();
    } else {
        return 0;
    }
    return base + idx * 0x13C;
}

// func_80142B08 (step_widget_flicker)
// Pulses a widget's alpha: sets every vertex alpha from a sine of the widget's fade phase
// (roughly 10..250) and advances the phase, wrapping at 2*pi.
void pmc_step_widget_flicker(P<void> widget) {
    f32 s = native::math_sinf(nm::view::WidgetView(widget).fade_step());
    s32 alpha = pmc_clamp_byte_i16(LIFT_TRUNC_W_S(s * 120.5f + 130.0f));
    s32 count = nm::view::WidgetView(widget).vertex_count();
    P<void> vtx(static_cast<u32>(nm::view::WidgetView(widget).vertices()));
    for (s32 i = 0; i < count; i++) {
        nm::view::VtxView(vtx).a_() = (s8)alpha;
        vtx += 0x10;
        count = nm::view::WidgetView(widget).vertex_count();
    }
    f32 step = (f32)((f64)nm::view::WidgetView(widget).fade_step() + nm::f64_0p06283185482025147());
    if (step >= 6.2831855f) {
        step -= 6.2831855f;
    }
    nm::view::WidgetView(widget).fade_step() = step;
}

// func_8000B354 (set_up_edit_buffers)
// Allocates and fills the edit buffers: for each of the 18 editable Superstars (ids 0xB01 up) builds
// the four costume records and loads the moveset, using the roster files loaded for the duration.
void pmc_set_up_edit_buffers(void) {
    s32 rec_blk = static_cast<s32>(native::mem_heap_alloc(0x15F0).a);
    nm::edit_records() = rec_blk;
    s32 mv_blk = static_cast<s32>(native::mem_heap_alloc(0xF30).a);
    nm::edit_movesets() = mv_blk;
    native::mem_zero_bytes(nm::edit_records(), 0x15F0);
    native::mem_zero_bytes(nm::edit_movesets(), 0xF30);
    native::menu_load_roster_files();
    for (s32 i = 0; i < 0x12; i++) {
        s32 edit_id = (i % 18) + 0xB01;
        for (s32 j = 0; j < 4; j++) {
            native::roster_build_record(edit_id, j, rec_blk);
            rec_blk += 0x4E;
        }
        native::roster_load_moves(edit_id, mv_blk);
        mv_blk += 0xD8;
    }
    native::menu_free_roster_files();
}

// func_8002A2C4 (script_jump_with_tracks)
// Sound script command: jumps to a 16-bit offset from the script start and restarts the level and
// bend tracks at their own 16-bit offsets. Returns the new script pointer.
s32 pmc_script_jump_with_tracks(P<void> channel, P<void> script) {
    s32 b0 = nm::view::PackedMoveBytesView(script).b0();
    s32 b1 = nm::view::PackedMoveBytesView(script).b1();
    s32 b2 = nm::view::PackedMoveBytesView(script).b2();
    s32 b3 = nm::view::PackedMoveBytesView(script).b3();
    s32 b4 = nm::view::PackedMoveBytesView(script).b4();
    s32 b5 = nm::view::PackedMoveBytesView(script).b5();
    nm::view::SoundChannelView(channel).level_track_counter() = 1;
    nm::view::SoundChannelView(channel).level_track() = nm::view::SoundChannelView(channel).level_track_base() + ((b2 << 8) + b3);
    s32 jump_off = (b0 << 8) + b1;
    s32 bend_off = (b4 << 8) + b5;
    nm::view::SoundChannelView(channel).bend_track_counter() = 1;
    nm::view::SoundChannelView(channel).bend_track() = nm::view::SoundChannelView(channel).bend_track_base() + bend_off;
    return static_cast<s32>(nm::view::SoundChannelView(channel).script_start() + jump_off);
}

// func_8002F9D0 (cont_data_crc_of_length)
// Same CRC as pmc_cont_data_crc, over `length` bytes instead of a fixed 32.
s32 pmc_cont_data_crc_of_length(P<u8> data, u32 length) {
    s32 crc = 0;
    u32 rem = length;
    P<u8> p = data;
    if (rem != 0) {
        do {
            u32 mask = 0x80;
            u32 byte = *p;
            s32 bit = (s32)(byte & 0x80u);
            do {
                crc *= 2;
                if (bit != 0) {
                    if (!(crc & 0x100)) {
                        crc += 1;
                    } else {
                        crc ^= 0x84;
                    }
                } else if (crc & 0x100) {
                    crc ^= 0x85;
                }
                mask >>= 1;
                bit = (s32)(byte & mask);
            } while (mask != 0);
            rem -= 1;
            p += 1;
        } while (rem != 0);
    }
    do {
        crc *= 2;
        if (crc & 0x100) {
            crc ^= 0x85;
        }
        rem += 1;
    } while (rem < 8u);
    return crc & 0xFF;
}

// func_800339D0 (al_save_pull)
// Audio save filter pull: asks the source filter for its commands, then appends commands that
// interleave the result and save it to the filter's output buffer. Returns the advanced command pointer.
s32 pmc_al_save_pull_host(P<void> filter, s16& outp, s32 count, s32 offset, s32 commands) {
    u32 source = static_cast<u32>(P<void>(nm::view::ALLoadFilterView(filter).source()).a);
    u32 handler = static_cast<u32>(nm::view::ALFilterView(source).handler());
    s32 cmd = native::dispatch_al_filter_pull_host(handler, P<void>(source), outp, count, offset, commands);
    nm::view::GfxView(cmd)[0].w0() = 0x08000000;
    nm::view::GfxView(cmd)[0].w1() = (count * 2) & 0xFFFF;
    nm::view::GfxView(cmd)[1].w0() = 0x0D000000;
    nm::view::GfxView(cmd)[1].w1() = 0x04400580;
    nm::view::GfxView(cmd)[2].w0() = 0x08000000;
    nm::view::GfxView(cmd)[2].w1() = (count * 4) & 0xFFFF;
    nm::view::GfxView(cmd)[3].w0() = 0x06000000;
    s32 dram_out = static_cast<s32>(P<void>(nm::view::ALLoadFilterView(filter).state()).a);
    nm::view::GfxView(cmd)[3].w1() = dram_out;
    return cmd + 32;
}

s32 pmc_al_save_pull(recomp_context* ctx, P<void> filter, s32 count, s32 commands) {
    u32 outp_addr = static_cast<u32>(ctx->r5);
    s32 offset = static_cast<s32>(ctx->r7);
    s16 outp = (outp_addr != 0u) ? *P<s16>(outp_addr) : 0;
    s32 res = pmc_al_save_pull_host(filter, outp, count, offset, commands);
    if (outp_addr != 0u) {
        *P<s16>(outp_addr) = outp;
    }
    return res;
}

// func_8003E720 (gb_pak_set_bank)
// Selects a Game Boy Pak RAM bank (0-2) by writing the bank byte block at 0x500, re-initializing the
// pak once if it reports a change. Returns the pfs error code (5 for a bad bank) and records the bank on success.
s32 pmc_gb_pak_set_bank(P<void> pfs, s32 bank) {
    if ((u32)(bank & 0xFF) >= 3u) {
        return 5;
    }
    u8 buf[32];
    for (s32 i = 0x1F; i >= 0; i--) {
        buf[i] = static_cast<u8>(bank);
    }
    s32 res = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0x500, buf, 0);
    if (res == 2) {
        res = native::caa_gb_pak_init(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), pfs, nm::view::OSPfsView(pfs).channel());
        if (res == 0) {
            res = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0x500, buf, 0);
            if (res == 2) {
                res = 4;
            }
            if (res == 0) {
                nm::view::OSPfsView(pfs).banks() = (s8)bank;
            }
        }
    } else if (res == 0) {
        nm::view::OSPfsView(pfs).banks() = (s8)bank;
    }
    return res;
}

// func_800DD994 (format_date)
// Formats a packed date (year in bits 9+, month in bits 5-8, day in bits 0-4) as year, month and
// day joined by the date separator; with `pad`, single-digit months and days get a leading space.
void pmc_format_date(s32 out, s32 date, s32 pad) {
    s32 r_year = (date < 0) ? (date + 0x1FF) : date;
    s32 cur = static_cast<s32>(native::str_copy(P<u8>(static_cast<s32>(native::glc_format_number(out, static_cast<s32>(((r_year >> 9) % 100) + 0x79E), 0))), (s32)nm::addr::date_separator_text).a);
    s32 r_month = (date < 0) ? (date + 0x1F) : date;
    s32 month = (r_month >> 5) - ((r_year >> 9) * 0x10);
    if (pad != 0 && (month / 10) == 0) {
        *P<s8>(cur) = 0x20;
        cur += 1;
    }
    s32 cur2 = static_cast<s32>(native::str_copy(P<u8>(static_cast<s32>(native::glc_format_number(cur, month, 0))), (s32)nm::addr::date_separator_text).a);
    s32 r_day = (date < 0) ? (date + 0x1F) : date;
    s32 day = date - ((r_day >> 5) << 5);
    if (pad != 0 && (day / 10) == 0) {
        *P<s8>(cur2) = 0x20;
        cur2 += 1;
    }
    native::glc_format_number(cur2, day, 0);
}

// func_800E1658 (draw_glyph)
// Draws one small-font glyph into a 4-bit picture at column x by copying the set pixels of its
// 10x16 cell; returns the x position for the next glyph.
s32 pmc_draw_glyph(s32 picture, s32 x, s32 character) {
    s32 max_col = 0;
    s32 min_col = 5;
    s32 idx = native::gta_font_glyph_index(character & 0xFF) & 0xFF;
    s32 gx = (idx & 0xF) * 0xA;
    s32 gy = idx & 0xF0;
    for (s32 i = 0; i < 0x10; i++) {
        for (s32 j = 0; j < 0xA; j++) {
            if (native::misc_bitmap_bit((s32)nm::addr::small_font_glyph_sheet, gx + j, gy + i) & 0xFF) {
                native::eng_set_picture_pixel_4bit(picture, x + j, i, 0xF);
                if (j < min_col) min_col = j;
                if (max_col < j) max_col = j;
            }
        }
    }
    return x + min_col + max_col + 2;
}

// func_800E4E6C (find_game_note)
// Finds the game's save note on the Controller Pak in `channel`, re-initializing the pak once if
// it was swapped. Returns the pfs result code, also stored in the global result.
s32 pmc_find_game_note(s32 channel) {
    nm::pak_reinit_flags() = 0;
    s32 sel = native::ctrl_select_controller_pak(channel);
    nm::pfs_result() = sel;
    if (sel == 0) {
        s32 found = native::maf_pfs_find_file((s32)kAddrSavePakPfs, 0x3738, 0x4E573445, P<u8>(nm::addr::pak_note_name), P<u8>(nm::addr::pak_note_extension), P<s32>(nm::addr::pak_note_number));
        nm::pfs_result() = found;
        if (found == 2) {
            nm::pak_channel() = (s8)0xFF;
            nm::pak_reinit_flags() |= 1;
            s32 init_res = native::ctrl_init_controller_pak(channel);
            nm::pfs_result() = init_res;
            if (init_res == 0) {
                nm::pak_channel() = (s8)channel;
                nm::pfs_result() = nm_arg<s32>(native::maf_pfs_find_file((s32)kAddrSavePakPfs, 0x3738, 0x4E573445, P<u8>(nm::addr::pak_note_name), P<u8>(nm::addr::pak_note_extension), P<s32>(nm::addr::pak_note_number)));
            }
        }
    }
    return static_cast<s32>(nm::pfs_result());
}

// func_800E9908 (start_move_preview_animations)
// Sets up a move preview for a move choice: stores the staging flags, the move flags and the two
// animations (attacker and partner), using the alternate pair when staging bit 0x400 applies. Returns the staging word.
s32 pmc_start_move_preview_animations(s32 choice) {
    s32 staging = native::glc_move_preview_staging(choice);
    nm::scene_men_count() = staging & 0xFF00;
    nm::move_preview_flags() = native::wrs_slot_choice_move_flags(-1, choice);
    s32 anim;
    s32 other_choice;
    if ((staging & 0x400) != 0 && choice == (choice / 10) * 10) {
        anim = native::wrs_slot_choice_animation(-1, choice + 2);
        other_choice = choice + 3;
    } else {
        anim = native::wrs_slot_choice_animation(-1, choice);
        other_choice = choice + 1;
    }
    nm::preview_man_animation() = anim;
    nm::preview_man_animation_2() = native::wrs_slot_choice_animation(-1, other_choice);
    return static_cast<s32>(staging);
}

// func_800E9F90 (wrestler_state_104_evade_blow)
// Wrestler state handler (state 104, evade blow): sets flag bit 0 each frame; phase 0 starts animation
// 0x2E6F, phase 1 keeps him out of the walls and waits for the animation to end.
void pmc_wrestler_state_104_evade_blow(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    nm::view::WrestlerView(his).flags_80() = (u16)(nm::view::WrestlerView(his).flags_80() | 1u);
    P<void> his2 = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(his2).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::eng_push_out_of_walls((s32)his2, 0x3F800000, 0, 0xFFFFE);
            native::maf_on_animation_ending((s32)step, 0);
        }
        return;
    }
    native::ama_start_animation((s32)his2, 0x2E6F, 3);
    P<void> his3 = nm::view::StepContextView(step).his_record();
    s32 new_phase = nm::view::WrestlerView(his3).phase() + 1;
    nm::view::WrestlerView(his3).phase() = new_phase;
}

// func_800EBA84 (turn_toward)
// Turns a wrestler towards target_angle by at most max_step. On arrival it snaps to the angle, sets
// done_flag in his flags and returns 1; otherwise returns 0.
s32 pmc_turn_toward(P<void> wrestler, s32 target_angle, s32 max_step, s32 done_flag) {
    s32 facing = nm::view::WrestlerView(wrestler).facing();
    s32 diff = native::math_angle_difference(target_angle, facing);
    s32 mag = native::math_iabs(diff);
    if (mag < max_step) {
        nm::view::WrestlerView(wrestler).facing() = target_angle;
        s32 new_flags = (s32)nm::view::WrestlerView(wrestler).flags_8a() | done_flag;
        nm::view::WrestlerView(wrestler).flags_8a() = (u16)new_flags;
        return 1;
    }
    s32 step = (diff < 0) ? -max_step : max_step;
    nm::view::WrestlerView(wrestler).facing() = native::math_add_angles(nm::view::WrestlerView(wrestler).facing(), step);
    return 0;
}

// func_80116774 (draw_results_box)
// Draws the results box at (x, y): loads its texture and emits two textured rectangles, the right
// half mirrored from the left.
void pmc_draw_results_box(P<P<void>> display_list, s32 x, s32 y) {
    P<void> g0 = *display_list;
    nm::view::Span2iView(g0).start() = (s32)0xE3000C00u;
    nm::view::Span2iView(g0).end() = 0;
    *display_list = g0 + 8;
    native::brc_load_results_box_texture((s32)display_list.a);
    P<void> g = *display_list;
    s32 rect_w = (((y + 0x10) * 4) & 0xFFF) | (s32)0xE4000000u;
    s32 top_y = ((y - 0x10) * 4) & 0xFFF;
    nm::view::GfxView(g)[0].w0() = ((((x - 0x30) * 4) & 0xFFF) << 12) | rect_w;
    nm::view::GfxView(g)[0].w1() = ((((x - 0x40) * 4) & 0xFFF) << 12) | top_y;
    nm::view::GfxView(g)[1].w0() = (s32)0xE1000000u;
    nm::view::GfxView(g)[1].w1() = 0;
    nm::view::GfxView(g)[2].w0() = (s32)0xF1000000u;
    nm::view::GfxView(g)[2].w1() = 0x04000400;
    nm::view::GfxView(g)[3].w0() = ((((x + 0x40) * 4) & 0xFFF) << 12) | rect_w;
    nm::view::GfxView(g)[3].w1() = ((((x + 0x30) * 4) & 0xFFF) << 12) | top_y;
    nm::view::GfxView(g)[4].w0() = (s32)0xE1000000u;
    nm::view::GfxView(g)[4].w1() = 0x02000000;
    nm::view::GfxView(g)[5].w0() = (s32)0xF1000000u;
    nm::view::GfxView(g)[5].w1() = (s32)0xFC000400u;
    *display_list = g + 0x30;
}

// func_8011B2CC (copy_superstar_list_name)
// Copies entry `index` of the Superstar list text file to `out` (leading byte then the
// null-terminated name). A negative index writes just the entry count; an index past the end writes the error label.
s32 pmc_copy_superstar_list_name(s32 index, s32 out) {
    s32 data = native::qcs_load_page_text_file(0x4A55);
    u8 count = nm::view::DataTableHeaderView(data).count_byte();
    if (index < 0) {
        *P<u8>(out) = count;
        return out;
    }
    if (index >= (s32)count) {
        native::eng_format_string(out, (s32)kAddrTextError, 0, 0);
        return out;
    }
    P<u8> p(data + 9);
    for (s32 i = index; i != 0; i--) {
        p += 1;
        while (*p != 0) {
            p += 1;
        }
        p += 1;
    }
    *P<u8>(out) = *p;
    s32 str = (s32)(p + 1);
    s32 len = native::str_length(str);
    native::mem_copy_memory(str, out + 1, len + 1);
    return out;
}

// func_8011BB20 (part_option_byte)
// Reads an option byte from a part's page text file: skips n option groups (each a name, a
// sub-count and that many sub-entries), then returns the first or second byte after the next name.
u32 pmc_part_option_byte(s32 part, s32 n, s32 which) {
    s32 file = (s32)*P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2));
    s32 data = native::qcs_load_page_text_file(file);
    P<u8> p(data + 0xA);
    for (s32 k = n; k != 0; k--) {
        while (*p != 0) {
            p += 1;
        }
        p += 1;
        u32 sub_count = *p;
        p += 3;
        for (u32 i = 0; i < sub_count; i++) {
            do {
                p += 1;
            } while (*p != 0);
            p += 3;
        }
    }
    while (*p != 0) {
        p += 1;
    }
    return *P<u8>(p + 2 + (which == 1 ? 1 : 0));
}

// func_801225CC (mark_attacker_side)
// Marks from which side an attacker approaches a man: clears flag bits 2 and 4, then sets bit 2 when
// the attacker is behind him (angle 0x400 or more from his facing) and bit 4 when the angle difference is negative.
void pmc_mark_attacker_side(P<void> man, s32 attacker) {
    u16 f = (u16)(nm::view::WrestlerView(man).flags_8a() & 0xFFF9u);
    nm::view::WrestlerView(man).flags_8a() = f;
    s32 ang = native::math_angle_to((s32)(man + 0x120), attacker + 0x120);
    s32 diff1 = native::math_angle_difference(nm::view::WrestlerView(man).facing(), ang);
    s32 mag = native::math_iabs(diff1);
    if (mag >= 0x400) {
        nm::view::WrestlerView(man).flags_8a() = (u16)(nm::view::WrestlerView(man).flags_8a() | 2u);
    }
    s32 diff2 = native::math_angle_difference(nm::view::WrestlerView(man).facing(), ang);
    if (diff2 < 0) {
        u16 f3 = (u16)(nm::view::WrestlerView(man).flags_8a() | 4u);
        nm::view::WrestlerView(man).flags_8a() = f3;
    }
}

// func_8012BF50 (probe_contact_moved_by)
// Tests for contact as if the wrestler were displaced by `delta`: moves him, runs the touch-and-push
// worker for `kind`, then moves him back. Returns the worker's result.
s32 pmc_probe_contact_moved_by(s32 wrestler, s32 delta, s32 kind) {
    nm::Vec3f move{0.0f, 0.0f, 0.0f};
    if (delta != 0) {
        move = native::math_read_vec3(static_cast<u32>(delta));
    }
    native::qcs_move_wrestler_by_vec(wrestler, move);
    s32 contact = native::gce_touch_and_push_worker(wrestler, 0, 0.0f, 0, kind, 0);
    move = {-move.x, -move.y, -move.z};
    native::qcs_move_wrestler_by_vec(wrestler, move);
    return static_cast<s32>(contact);
}

// func_8012EB48 (open_options_page)
// Opens the options page: reloads the options from the save, copies them to the working copy
// and adjusts the rows or button labels for the page kind. Returns screen 0x12.
s32 pmc_open_options_page(s32 kind) {
    native::pmc_load_options_from_save();
    for (s32 i = 0; i < 7; i++) {
        *P<u8>(nm::addr::options_working_copy + i) = *P<u8>(nm::addr::option_9468 + i);
    }
    nm::page_editable() = 1;
    if (kind >= 3) {
        if (kind == 3) {
            native::tfs_set_button_row_labels(0x11);
        }
    } else if (kind <= 0) {
        if (kind == 0) {
            P<u16> rec(nm::options_screen_rows() + 0x48A);
            for (s32 j = 0; j < 3; j++) {
                *rec |= 2;
                rec += 0x88;
            }
        }
    } else {
        native::tfs_set_button_row_labels(0x10);
    }
    nm::options_cursor() = 0;
    return 0x12;
}

// func_8012F34C (close_mall)
// Closes the mall page: hides or fades its widgets, closes the scroll lists, hides the actor and
// sets the mall page step to 4.
void pmc_close_mall(P<void> editor) {
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
    native::pmc_close_scroll_list_widgets();
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    nm::mall_page_step() = 4;
}

// func_80133170 (screen_19_run)
// Runs screen 0x13's list row: up/down move the highlighted entry, left/right toggle a setting, and
// moving off either end leaves the list. Returns 0x13 (with a menu sound) on any input, else -1.
s32 pmc_screen_19_run(void) {
    P<void> rows = nm::screen_19_rows();
    P<void> row3 = rows + 0x198;
    s32 next_screen = -1;
    if (nm::screen_19_state() == 3) {
        u16 pad = nm::pad_repeat();
        if (pad & 0x800u) {
            next_screen = 0x13;
            nm::view::MenuRowView(row3).list_top() = (u16)(static_cast<u16>(nm::view::MenuRowView(row3).list_top()) - 1u);
        } else if (pad & 0x400u) {
            next_screen = 0x13;
            nm::view::MenuRowView(row3).list_top() = (u16)(static_cast<u16>(nm::view::MenuRowView(row3).list_top()) + 1u);
        } else if (pad & 0x300u) {
            next_screen = 0x13;
            nm::view::MenuRowView(row3).list_count() = (u16)(static_cast<u16>(nm::view::MenuRowView(row3).list_count()) ^ 1u);
        }
        if (static_cast<u16>(nm::view::MenuRowView(row3).list_top()) >= 8u) {
            nm::view::MenuRowView(row3).list_top() = (u16)-1;
            nm::screen_19_state() = 4;
        }
    } else {
        u16 pad = nm::pad_repeat();
        if (pad & 0xC00u) {
            nm::view::MenuRowView(row3).list_top() = (pad & 0x400u) ? 0u : 7u;
            nm::screen_19_state() = 3;
            next_screen = 0x13;
        }
    }
    if (next_screen == 0x13) {
        nm::menu_sound() = 0x404;
    }
    return next_screen;
}

// func_801333C0 (close_pak_page_to_editor)
// Closes the Controller Pak page on the way back to the editor: hides or fades all its widgets,
// hides the actor and sets the pak page step to 6.
void pmc_close_pak_page_to_editor(P<void> editor) {
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(1, 1, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(1, 2, 0xF, 5, 0, 0);
    for (s32 i = 0; i < 0x24; i++) {
        native::gwm_menu_widget_command(1, i + 3, 0xF, 5, 0, 0);
    }
    native::gwm_menu_widget_command(1, 0x27, 0xF, 5, 0, 3);
    native::gwm_menu_widget_command(1, 0x2C, 0xF, 5, 0, 3);
    native::gwm_menu_widget_command(1, 0x2F, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x31, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x30, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x32, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x36, 0x12, 5, 0, 0);
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    nm::view::EditorStateView(editor).actor_flags_4c8() = 0x80;
    nm::pak_page_step() = 6;
}

// func_801351E4 (start_slide_off_wall)
// Starts sliding a wrestler away from his nearest wall over `steps` frames: the target lies along
// the wall normal, scaled by how far he already is from the wall, and he turns to the wall's
// angle plus `turn` at an even rate.
void pmc_start_slide_off_wall(P<void> wrestler, s32 steps, s32 turn, s32 distance) {
    const P<void> nearest_wall = nm::view::WrestlerView(wrestler).nearest_wall();
    const nm::Vec3f a = native::math_short_vec_to_float_native(nearest_wall);
    const nm::Vec3f wall_normal = native::math_read_vec3(nearest_wall.a + 0x18u);
    const nm::Vec3f body_pos = native::math_read_vec3((wrestler + 0x120).a);
    const f32 proj = native::core_projection_along_native(a, wall_normal, body_pos);
    const f32 dist_f = __builtin_bit_cast(f32, (u32)distance);
    nm::Vec3f push_offset = native::math_vec3_scale_native(wall_normal, dist_f);
    const f32 scale = (f32)(nm::f64_1_33() - (f64)(proj / dist_f));
    push_offset = native::math_vec3_scale_native(push_offset, scale);
    nm::Vec3f slide_target = native::math_vec3_add_native(body_pos, push_offset);
    native::wh_snap_position_to_body((s32)wrestler);
    slide_target.y = nm::view::WrestlerView(wrestler).y();
    native::awa_set_slide_vector_vec(wrestler, native::math_read_vec3((wrestler + 0xFC).a), slide_target, steps);

    s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).nearest_wall()).a);
    s32 wall_ang = native::math_angle_of_vector(nm::view::WallRecordView(wall).normal_x(), nm::view::WallRecordView(wall).normal_z());
    s32 target_ang = native::math_add_angles(wall_ang, turn);
    s32 diff = native::math_angle_difference(target_ang, nm::view::WrestlerView(wrestler).facing());
    nm::view::WrestlerView(wrestler).slide_steps() = (s16)steps;
    nm::view::WrestlerView(wrestler).slide_turn() = (s32)LIFT_DIV(diff, steps);
}

// func_80139A44 (return_to_card_after_match)
// Returns to the card screen after a match: reloads the presets, resets the row states and, when
// there is a result, updates the audience, records the result and saves. Returns the next screen.
s32 pmc_return_to_card_after_match(s32 result) {
    P<void> row = nm::card_screen_rows();
    s32 next_screen = 0xF;
    native::tfs_load_presets_from_save((s32)nm::addr::card_presets);
    nm::card_mode() = 2u;
    for (s32 i = 0; i < 6; i++) {
        nm::view::MenuRowView(row).flags() |= 1u;
        row += 0x88;
    }
    nm::view::MenuRowView(row).flags() &= 0xFFF0u;
    nm::view::MenuRowView(row)[1].flags() |= 1u;
    nm::view::MenuRowView(row)[2].flags() |= 1u;
    if (result != 0) {
        native::chs_update_card_audience();
        native::wr_record_card_match_result(result);
        native::pmc_write_presets_to_save((s32)nm::addr::card_presets);
        next_screen = native::rom_after_match_next_screen(0, 9, 0xF, 0, 0xF);
    }
    nm::card_page_cursor() = 9;
    native::awa_set_card_page_buttons();
    nm::card_page_set_up() = 1;
    return next_screen;
}

// func_8013AE64 (lacks_ability_2)
// Returns -1 if the Superstar lacks ability 2, else 0. With a negative id it checks every pick
// and returns -1 only if all of them lack it.
s32 pmc_lacks_ability_2(s32 id) {
    if (id < 0) {
        s32 count = nm::entrant_count();
        if (nm::match_type() & 2) {
            count *= 2;
        }
        s32 offset = 0;
        for (s32 i = 0; i < count; i++) {
            s32 lacks = native::pmc_lacks_ability_2((s32)*P<s16>(nm::addr::select_picks + offset));
            if (lacks == 0) {
                return 0;
            }
            offset += 0xC;
        }
        return -1;
    }
    return (native::misc_superstar_ability(id, 2) != 0) ? 0 : -1;
}

// func_8013F064 (field_entry_cancelled)
// Handles cancelling a text field entry, depending on the field's label: the title history field
// clears the edited reign count, the seeding fields step back one screen. Plays the cancel sound.
s32 pmc_field_entry_cancelled(void) {
    s32 label = nm::field_label();
    s32 ret;
    if (label == 0x5117) {
        nm::ref<s16>(nm::addr::edited_reign_count) = 0;
        ret = native::gla_title_history_action(0xC);
    } else if (label < 0x5117 || label >= 0x511A) {
        ret = 0xF;
    } else {
        s16 hist = nm::screen_history_count();
        if (hist > 0) {
            nm::screen_history_count() = (s16)(hist - 1);
        }
        ret = native::gwm_layout_seeding_page_rows();
    }
    nm::menu_sound() = 0x403;
    return static_cast<s32>(ret);
}

// func_800022D8 (compute_draw_object_depths)
// Computes the sort depth of every object on the frame draw list: visible objects get their bone
// matrix combined with the camera, their centre transformed, and depth = scaled bias + distance;
// hidden ones get the scaled bias only.
void pmc_compute_draw_object_depths(void) {
    if (nm::draw_list_count() == 0) {
        return;
    }
    f64 scale = nm::f64_1024();
    P<P<void>> entry(nm::addr::frame_draw_list);
    u32 idx = 0;
    do {
        P<void> obj = *entry;
        P<void> bone = *P<P<void>>(obj + nm::field::MatchObject::kind);
        if (!(nm::view::BoneView(bone).draw_flags_i() & (s32)0x80FF0000u)) {
            P<void> combined = bone + 0x9C;
            native::nm_mtx_mul_f((s32)(bone + 0x5C), (s32)nm::addr::camera_matrix, (s32)combined);
            native::math_mtx_transform_point((s32)combined, nm_arg<f32>(nm::view::MatchObjectView(obj).last_holder()), nm_arg<f32>(nm::view::MatchObjectView(obj).link_10()), nm_arg<f32>(nm::view::MatchObjectView(obj).climber_side_0()), (s32)(obj + 0x18), (s32)(obj + 0x1C), (s32)(obj + 0x20));
            f32 px = *P<f32>(obj + nm::field::MatchObject::climber_side_1);
            f32 py = *P<f32>(obj + nm::field::MatchObject::tip_count);
            nm::view::MatchObjectView(obj).wobble_x() = (f32)((f64)(*P<f32>(obj + nm::field::MatchObject::wobble_time) + *P<f32>(obj + nm::field::MatchObject::flags)) * scale);
            f32 dist = native::math_sqrtf(static_cast<f32>(px * px + py * py));
            nm::view::MatchObjectView(obj).wobble_x() = nm::view::MatchObjectView(obj).wobble_x() + dist;
        } else {
            nm::view::MatchObjectView(obj).wobble_x() = (f32)((f64)*P<f32>(obj + nm::field::MatchObject::wobble_time) * scale);
        }
        idx += 1;
        entry += 4;
    } while (idx < (u32)(s32)nm::draw_list_count());
}

// func_80010C84 (morph_part_points)
// Morphs a model part's points: each point's x/y/z is interpolated between two stored shapes by
// `blend`. Does nothing while morph shapes are switched off.
void pmc_morph_part_points(s32 shape, P<void> part, f32 blend) {
    if (nm::morph_shapes_off() != 0) {
        return;
    }
    P<s16> vtx(static_cast<u32>(nm::view::ModelPartView(part).points()));
    s32 tbl_off = ((s32)(shape << 16)) >> 14;
    P<s16> pts_a = *P<P<s16>>(nm::addr::morph_points_a + tbl_off);
    P<s16> pts_b = *P<P<s16>>(nm::addr::morph_points_b + tbl_off);
    s32 count = nm::view::ModelPartView(part).point_count();
    if (count == 0) {
        return;
    }
    u32 i = 0;
    do {
        P<s16> va = vtx;
        P<s16> pa = pts_a;
        P<s16> pb = pts_b;
        for (u32 j = 0; j < 3u; j++) {
            s32 a_val = *pa;
            f32 interp = (f32)a_val + ((f32)(*pb - a_val) * blend);
            *va = (s16)LIFT_TRUNC_W_S(interp);
            va += 2;
            pa += 2;
            pb += 2;
        }
        vtx += 0x10;
        pts_a += 0x10;
        pts_b += 0x10;
        i += 1;
    } while (i < (u32)(s32)nm::view::ModelPartView(part).point_count());
}

// func_80011EE0 (free_animation_streams)
// Frees the animation stream buffers of `count` slots (count comes in register gp), first waiting
// for any read still pending, then frees the animation records and morph shapes.
void pmc_free_animation_streams(void) {
    u32 count = static_cast<u32>(nm_slot_count());
    P<s32> buf_a(nm::addr::anim_stream_buffer_a);
    P<s32> buf_b(nm::addr::anim_stream_buffer_b);
    s32 queues = (s32)nm::addr::anim_stream_queues;
    s32 offset = 0;
    u32 slot = 0;
    do {
        if (*P<u8>(nm::addr::anim_stream_read_pending + offset) != 0) {
            u32 idx = (*P<u8>(nm::addr::anim_stream_buffer_index + offset)) ^ 1u;
            native::os_recv_mesg(queues + (s32)(idx * 0x18u), 0, 1);
        }
        s32 a = *buf_a;
        queues += 0xC0;
        offset += 0xC0;
        native::mem_heap_free(a);
        *buf_a = 0;
        s32 b = *buf_b;
        slot += 1;
        buf_a += 0xC0;
        native::mem_heap_free(b);
        *buf_b = 0;
        buf_b += 0xC0;
    } while (slot < count);
    native::wh_free_animation_records();
    native::brc_free_morph_shapes();
}

// func_800DBD40 (draw_name_boxes)
// Builds the name box display list for this frame into the current half of the double buffer,
// hides the screen bone when nothing was drawn, and swaps halves. Returns 0.
s32 pmc_draw_name_boxes(void) {
    if (nm::ref<u16>(nm::addr::upper_name_box_drawn) == 0) {
        u32 cmds = ((u32)nm::name_box_buffer_half() << 11) + nm::addr::name_box_list_buffers;
        native::ama_draw_lower_name_box_dl(cmds);
        native::menu_draw_upper_name_box_dl(cmds);
        u32 base_now = ((u32)nm::name_box_buffer_half() << 11) + nm::addr::name_box_list_buffers;
        P<s32> screen_bone = nm::name_box_screen_bone();
        if (cmds == base_now) {
            *screen_bone |= 0x80;
        } else {
            *screen_bone &= ~0x80;
        }
        u8 half = nm::name_box_buffer_half();
        nm::view::GfxView(cmds).w0() = (s32)0xDF000000u;
        nm::view::GfxView(cmds).w1() = 0;
        nm::name_box_display_list() = (s32)(((u32)half << 11) + nm::addr::name_box_list_buffers);
        nm::name_box_buffer_half() = (u8)((half + 1u) & 1u);
    } else {
        if (native::sh_scene_word_bit_1_set() != 0) {
            P<s32> screen_bone = nm::name_box_screen_bone();
            *screen_bone |= 0x80;
        }
    }
    nm::text_texture_total() = 0;
    return 0;
}

// func_800E3CE0 (pack_story_records)
// Packs the 16 tournament/story match records into the save format: six fields per record are
// bit-packed with the widths from the story record width table, five output bytes per record.
void pmc_pack_story_records(s32 packed) {
    P<u8> rec(nm::addr::tournament_match_records);
    P<void> text_rec(nm::addr::tournament_match_text_code);
    s32 out = packed;
    for (s32 i = 0; i < 0x10; i++) {
        s32 bit_pos = 0;
        native::qcs_pack_bits_native((s32)nm::view::StorySaveTextRecView(text_rec).b2(), (s32)nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w0(), out, bit_pos);
        native::qcs_pack_bits_native((s32)nm::view::StorySaveTextRecView(text_rec).b3(), (s32)nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w1(), out, bit_pos);
        u32 val0 = *rec;
        rec += 8;
        native::qcs_pack_bits_native((s32)val0, (s32)nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w2(), out, bit_pos);
        native::qcs_pack_bits_native((s32)*P<u8>(text_rec - 3), (s32)nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w3(), out, bit_pos);
        native::qcs_pack_bits_native((s32)*P<s8>(text_rec - 2), (s32)nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w4(), out, bit_pos);
        u16 code = nm::view::StorySaveTextRecView(text_rec).id();
        s32 cur_out = out;
        out += 5;
        text_rec += 8;
        native::qcs_pack_bits_native((s32)code, (s32)nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w5(), cur_out, bit_pos);
    }
}

// func_800E4218 (write_presets_to_save)
// Writes the card presets to the save image: the two 7-bit packed names, three preset bytes and,
// for each of the 15 card entries, its kind, packed rules and packed preset. Then writes the save.
void pmc_write_presets_to_save(s32 names) {
    P<void> save_img = nm::save_image();
    s32 saved = (s32)(save_img + 0x6E60);
    native::mem_zero_bytes(saved, 0xF9);
    native::tfs_pack_text_7bit(saved, names, 0x14);
    native::tfs_pack_text_7bit((s32)(save_img + 0x6E72), P<u8>(names + 0x16), 0x14);
    nm::view::SaveImageView(save_img).preset_byte_0() = nm::view::PresetNames3View(names).b2c();
    nm::view::SaveImageView(save_img).preset_byte_1() = nm::view::PresetNames3View(names).b2d();
    nm::view::SaveImageView(save_img).preset_byte_2() = nm::view::PresetNames3View(names).b2e();

    P<u8> preset_at(nm::addr::card_entries);
    P<u8> rec_at = save_img + 0x6E84;
    P<void> rules_at(nm::addr::card_entry_rules);
    for (s32 i = 0; i < 0xF; i++) {
        nm::view::PresetRecordView preset(preset_at);
        *rec_at = static_cast<u8>(preset.title_slot_u());
        P<void> rows = rules_at;
        u8 kind = *P<u8>(nm::addr::card_entry_rules_kinds + static_cast<u32>(static_cast<u8>(preset.mode())));
        rules_at += 0x22;
        native::wr_pack_rules((s32)(rec_at + 0xA), (s32)rows, (s32)kind);
        native::ssd_pack_preset((s32)(rec_at + 1), (s32)preset_at);
        rec_at += 0xE;
        preset_at += 0x22;
    }
    native::gameplay_save_write();
}

// func_800EA24C (run_league_end_question)
// Runs the end-of-league screen: first a yes/no question (returns its negative answer code if
// declined), then the standings table reveal driven by the front-end timer. Returns the page-wait result.
s32 pmc_run_league_end_question(void) {
    if (nm::league_end_question_done() == 0) {
        native::hooks_sprite_request(0xF65B, 0xF0, 0x48, 0x8030, 0xC22);
        native::hooks_sprite_request(0xF65C, 0xF0, 0x60, 0x8030, 0xC22);
        s32 ans = native::hfs_run_yes_no_choice(0xF5C2, 7);
        if (ans == 0) {
            return 0;
        }
        if (ans >= 0) {
            nm::front_end_timer() = 0;
            nm::league_end_question_done() = 1;
            return 0;
        }
        return ans;
    }
    s32 st = nm::save_state();
    s32 t = nm::front_end_timer();
    if (t >= (nm::entrant_count() * 8 + 0x10) && t < 0x80) {
        nm::front_end_timer() = 0x80;
    }
    s32 tick = nm::front_end_timer();
    if (nm::save_request() < 0 && tick >= 0x80) {
        tick = 0x7F;
    }
    native::gam_draw_league_standings(tick, static_cast<s32>(((st & 1) == 0) ? 0xF65D : 0), 0);
    return native::hooks_page_wait(0);
}

// func_800EA4F0 (wrestler_state_109_shoved_off_grapple)
// Wrestler state handler (state 109, shoved off a grapple): kept out of the walls each frame;
// phase 0 starts the animation following the target's current one, phase 1 waits for it to end.
void pmc_wrestler_state_109_shoved_off_grapple(P<void> step) {
    s32 his = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    native::eng_push_out_of_walls(his, 0x3F800000, 0, 2);
    s32 his2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his2).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::maf_on_animation_ending((s32)step, 0x200);
        }
        return;
    }
    s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 anim = nm::view::WrestlerView(target).anim_file();
    native::ama_start_animation(his2, anim + 1, 3);
    s32 his3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 new_phase = nm::view::WrestlerView(his3).phase() + 1;
    nm::view::WrestlerView(his3).phase() = new_phase;
}

// func_80114CC4 (set_weight_class)
// Sets a wrestler's weight class from the Superstar's weight (special weight codes 0x1F4-0x1F7 map
// to fixed weights): stores weight / 42 and one of three weight bits (light, middle, heavy) in the ability bits.
void pmc_set_weight_class(P<void> wrestler, s32 id, s32 costume) {
    s32 weight = static_cast<s32>(native::eng_superstar_weight(id, costume));
    if (weight == 0x1F4 || weight == 0x1F7) {
        weight = 0x78;
    } else if (weight == 0x1F5) {
        weight = 0x8C;
    } else if (weight == 0x1F6) {
        weight = 0x12C;
    }
    P<void> mi = nm::view::WrestlerView(wrestler).match_info();
    nm::view::MatchInfoView(mi).weight_class() = (s8)(weight / 42);
    s32 bits = nm::view::MatchInfoView(mi).ability_bits() & ~0x1C00;
    if (weight >= 0x12C) {
        bits |= 0x1000;
    } else if (weight >= 0x83) {
        bits |= 0x800;
    } else {
        bits |= 0x400;
    }
    nm::view::MatchInfoView(mi).ability_bits() = bits;
}

// func_8011C2CC (fill_grey_strip_vertices)
// Fills six vertices forming a horizontal strip 6 units tall between (arg1, arg2) and (arg3, arg4):
// the centre pair uses grey arg5 / alpha arg6 and the outer pairs grey arg7 / alpha arg8.
void pmc_fill_grey_strip_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 arg5, u8 arg6, u8 arg7, u8 arg8) {
    static constexpr s32 kLeftIdx[3] = {0, 2, 4};
    static constexpr s32 kRightIdx[3] = {1, 3, 5};
    for (s32 k = 0; k < 3; k++) {
        nm::view::VertexView(vtx)[kLeftIdx[k]].x() = (s16)arg1;
        nm::view::VertexView(vtx)[kRightIdx[k]].x() = (s16)arg3;
    }
    for (s32 i = 0; i < 6; i++) {
        nm::view::VertexView(vtx)[i].z() = 0;
        u8 c = (i == 2 || i == 3) ? arg5 : arg7;
        u8 a = (i == 2 || i == 3) ? arg6 : arg8;
        nm::view::VertexView(vtx)[i].r() = c;
        nm::view::VertexView(vtx)[i].g() = c;
        nm::view::VertexView(vtx)[i].b() = c;
        nm::view::VertexView(vtx)[i].a_() = a;
    }
    nm::view::VertexView(vtx)[0].y() = (s16)(arg2 - 3);
    nm::view::VertexView(vtx)[1].y() = (s16)(arg4 - 3);
    nm::view::VertexView(vtx)[2].y() = (s16)arg2;
    nm::view::VertexView(vtx)[3].y() = (s16)arg4;
    nm::view::VertexView(vtx)[4].y() = (s16)(arg2 + 3);
    nm::view::VertexView(vtx)[5].y() = (s16)(arg4 + 3);
}

// func_801250C4 (hit_reaction_file)
// Picks the hit reaction animation from the wrestler's hit flags (five body-area bits, with an
// alternate set when flag 0x02000000 is set); adds 0xE when his stamina is below 100. Defaults to `file`.
s32 pmc_hit_reaction_file(P<void> wrestler, s32 file) {
    s32 res = file;
    s32 flags = nm::view::WrestlerView(wrestler).hit_flags();
    if (flags & 0x02000000) {
        if (flags & 0x00100000) res = 0x3116;
        if (flags & 0x00200000) res = 0x3118;
        if (flags & 0x00400000) res = 0x311A;
        if (flags & 0x00800000) res = 0x311C;
        if (flags & 0x01000000) res = 0x311E;
    } else {
        if (flags & 0x00100000) res = 0x3115;
        if (flags & 0x00200000) res = 0x3117;
        if (flags & 0x00400000) res = 0x3119;
        if (flags & 0x00800000) res = 0x311B;
        if (flags & 0x01000000) res = 0x311D;
    }
    if (nm::view::WrestlerView(wrestler).stamina() < 0x64) {
        res += 0xE;
    }
    return res;
}

// func_8012E434 (ellipse_radius_toward)
// Returns the radius of an ellipse (half-axes x and z, rotated by its angle) in the direction of
// `point` from its centre. Zero axes are nudged to 0.1 first.
f32 pmc_ellipse_radius_toward(P<void> ellipse, s32 point) {
    if ((f64)nm::view::PlacementView(ellipse).x() == 0.0) {
        nm::view::PlacementView(ellipse).x() = 0.1f;    }
    if ((f64)nm::view::PlacementView(ellipse).z() == 0.0) {
        nm::view::PlacementView(ellipse).z() = 0.1f;    }
    nm::Vec3f rel_offset = native::math_vec3_sub_native(
        native::math_read_vec3(static_cast<u32>((ellipse + 0xC).a)),
        native::math_read_vec3(static_cast<u32>(point)));
    s32 ang = native::math_angle_difference(0, nm::view::PlacementView(ellipse).word_18_i());
    nm::Vec3f local_pos{0.0f, 0.0f, 0.0f};
    native::math_rotate_offset_xz_native(nullptr, rel_offset, ang, local_pos);
    f32 rx = local_pos.x;
    if ((f64)rx == 0.0) {
        return nm::view::PlacementView(ellipse).z();
    }
    f32 rz = local_pos.z;
    if ((f64)rz != 0.0) {
        f32 slope = rz / rx;
        f32 a = nm::view::PlacementView(ellipse).x();
        f32 a2 = a * a;
        f32 b = nm::view::PlacementView(ellipse).z();
        f32 b2 = b * b;
        f32 x2 = b2 / ((b2 / a2) + (slope * slope));
        return native::math_sqrtf(static_cast<f32>(x2 + (f32)((nm::f64_1_29() - (f64)(x2 / a2)) * (f64)b2)));
    }
    return nm::view::PlacementView(ellipse).x();
}

// func_80138B14 (non_legal_man_free_to_act)
// Tag match check: returns 1 if the non-legal man in `slot` is currently free to act (tag match,
// rule 0x40 off, not flagged 0x10, has a partner), based on his tag bits or whether he may roam or is already in the ring.
s32 pmc_non_legal_man_free_to_act(s32 slot) {
    P<void> w(kAddrWrestlers + (u32)(slot * 0x358));
    if (!(nm::match_flags() & 0x2000)) {
        return 0;
    }
    if (nm::match_rules() & 0x40) {
        return 0;
    }
    if (nm::view::WrestlerView(w).control_flags() & 0x10u) {
        return 0;
    }
    if (nm::view::WrestlerView(w).partner_slot_c() == (s32)nm::view::WrestlerView(w).slot()) {
        return 0;
    }
    u16 tb = nm::view::WrestlerView(w).tag_bits();
    if (tb & 0xC0u) {
        return !(tb & 0x400u) ? 1 : 0;
    }
    if (native::glc_tag_man_may_roam((s32)w) != 0) {
        return 1;
    }
    return (native::glc_non_legal_man_already_in_ring((s32)w) != 0) ? 1 : 0;
}

// func_8014292C (step_widget_green_flash)
// Flashes a widget green: red and blue of every vertex follow a sine of the fade phase while green
// stays full; advances the phase, wrapping at 2*pi.
void pmc_step_widget_green_flash(P<void> widget) {
    f32 s = native::math_sinf(nm::view::WidgetView(widget).fade_step());
    s32 c = pmc_clamp_byte_i16(LIFT_TRUNC_W_S(s * 127.5f + 127.5f));
    s32 count = nm::view::WidgetView(widget).vertex_count();
    if (count > 0) {
        P<void> rec(static_cast<u32>(nm::view::WidgetView(widget).vertices()) + 0xE);
        s32 i = 0;
        do {
            *P<s8>(rec - 2) = (s8)c;
            *P<s8>(rec - 1) = (s8)0xFF;
            *P<s8>(rec) = (s8)c;
            i += 1;
            rec += 0x10;
        } while (i < nm::view::WidgetView(widget).vertex_count());
    }
    f32 step = (f32)((f64)nm::view::WidgetView(widget).fade_step() + nm::f64_0p3141592741012573_2());
    if (step >= 6.2831855f) {
        step -= 6.2831855f;
    }
    nm::view::WidgetView(widget).fade_step() = step;
}

// func_80142A10 (step_widget_blue_flash)
// Flashes a widget blue: blue follows a sine of the spin phase, red and green follow at half that
// plus 0x20; advances the phase, wrapping at 2*pi.
void pmc_step_widget_blue_flash(P<void> widget) {
    f32 s = native::math_sinf(nm::view::WidgetView(widget).spin_step());
    s32 b = pmc_clamp_byte_i16(LIFT_TRUNC_W_S(s * 127.5f + 127.5f));
    if (nm::view::WidgetView(widget).vertex_count() > 0) {
        s32 rg = (((s32)(s16)b + (s32)((u32)(b << 16) >> 31)) >> 1) + 0x20;
        P<void> rec(static_cast<u32>(nm::view::WidgetView(widget).vertices()) + 0xE);
        s32 i = 0;
        do {
            *P<s8>(rec - 2) = (s8)rg;
            *P<s8>(rec - 1) = (s8)rg;
            *P<s8>(rec) = (s8)b;
            i += 1;
            rec += 0x10;
        } while (i < nm::view::WidgetView(widget).vertex_count());
    }
    f32 step = (f32)((f64)nm::view::WidgetView(widget).spin_step() + nm::f64_0p3141592741012573_3());
    if (step >= 6.2831855f) {
        step -= 6.2831855f;
    }
    nm::view::WidgetView(widget).spin_step() = step;
}

// func_80145754 (close_scroll_list_widgets)
// Closes the scroll list: each of the 18 entry widgets that is shown glides to the list origin and
// fades over 10 frames, and the four frame widgets (18-21) fade as well.
void pmc_close_scroll_list_widgets(void) {
    const f32 glide_x = (f32)nm::scroll_list_x();
    const f32 glide_y = (f32)nm::scroll_list_y();
    for (s32 i = 0; i < 0x12; i++) {
        if (native::gwm_menu_widget_command(2, i, 0x16, 0, 0, 0) != 0) {
            native::gwm_widget_glide_to(2, i, 0xA, glide_x, glide_y, 1);
            native::gwm_menu_widget_command(2, i, 0xF, 0xA, 0, 1);
        }
        native::gwm_menu_widget_command(2, i, 0x26, 0, 0, 0);
    }
    for (s32 w = 0x12; w < 0x16; w++) {
        if (native::gwm_menu_widget_command(2, w, 0x16, 0, 0, 0) != 0) {
            native::gwm_menu_widget_command(2, w, 0xF, 0xA, 0, 1);
        }
    }
}

// func_8002B9B0 (n_al_aux_bus_pull)
// n_audio auxiliary bus pull: emits a clear-buffer command, then pulls every source voice of the
// main bus through its envelope mixer. Returns the advanced command pointer.
s32 pmc_n_al_aux_bus_pull(s32 sample_offset, s32 commands) {
    s32 synth = nm::ref<s32>(nm::addr::n_synth);
    P<void> main_bus = *P<P<void>>(synth + 0x34);
    P<s32> sources = *P<P<s32>>(main_bus + 0x1C);
    nm::view::GfxView(commands).w0() = 0x020007C0;
    nm::view::GfxView(commands).w1() = 0x2E0;
    s32 cmd = commands + 8;
    if (nm::view::NAuxBusView(main_bus).source_count() > 0) {
        P<s32> entry = sources;
        s32 i = 0;
        do {
            s32 voice = *entry;
            entry += 4;
            cmd = native::cfg_n_al_envmixer_pull(voice, sample_offset, cmd);
            i += 1;
        } while (i < nm::view::NAuxBusView(main_bus).source_count());
    }
    return static_cast<s32>(cmd);
}

// func_80040190 (float_to_s64)
// Converts a float to a signed 64-bit integer and returns its upper word (0 for magnitudes below 1,
// 0x80000000 on overflow). One branch reuses the caller's v0 register, as the original code does.
u32 pmc_float_to_s64(recomp_context* ctx, f32 arg0) {
    s32 in_v0 = (s32)ctx->r2;
    u32 bits = __builtin_bit_cast(u32, arg0);
    u32 exp = (bits >> 23) & 0xFFu;
    if (exp < 0x7Fu) {
        return 0u;
    }
    u32 unbiased = exp - 0x7Fu;
    if (unbiased >= 0x40u) {
        return 0x80000000u;
    }
    u32 lo = (bits & 0x7FFFFFu) | 0x800000u;
    u32 hi = 0u;
    u32 sh = unbiased - 0x17u;
    if (unbiased >= 0x17u) {
        if (sh != 0) {
            s32 sh32 = (s32)sh - 0x20;
            if (sh >= 0x20u) {
                lo = 0u;
                hi = (u32)in_v0 >> (sh32 & 31);
            } else {
                hi = lo >> (-sh32 & 31);
                lo <<= (sh & 31);
            }
        }
    } else {
        lo >>= (-(s32)sh & 31);
    }
    if (bits & 0x80000000u) {
        hi = (~hi) + (((~lo) + 1u) == 0u ? 1u : 0u);
    }
    return hi;
}

// func_800E285C (wrap_float_fragment)
// Retired unreachable split fragment (sole caller func_800E2864 is a dead split stub).
void pmc_wrap_float_fragment(void) {
}

// func_800E638C (wrestler_state_9_apron_r_or_l)
// Wrestler state handler (state 9, on the apron): kept out of the walls and marked on the apron
// each frame; phase 0 starts animation 0x2E64, phase 1 returns him to state 1 when it finishes.
void pmc_wrestler_state_9_apron_r_or_l(P<void> step) {
    s32 his = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    native::eng_push_out_of_walls(his, 0x40000000, 0, 0xFFFFE);
    native::phys_mark_tag_man_apron_bits(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
    s32 his2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his2).phase();
    if (phase != 0) {
        if (phase == 1) {
            s16 frames = nm::view::WrestlerView(his2).anim_frames_left();
            if (frames <= 0) {
                native::wh_change_state(his2, 1);
            }
        }
        return;
    }
    native::ama_start_animation(his2, 0x2E64, 2);
    s32 his3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 new_phase = nm::view::WrestlerView(his3).phase() + 1;
    nm::view::WrestlerView(his3).phase() = new_phase;
}

// func_800ED9C4 (match_play_on_hold)
// Returns 1 while match play should be held: during fades or the match start, while locked,
// while any wrestler changes area, or while any man is in state 0xBE, 0xD0 or 0xD1. Man count comes in register gp.
s32 pmc_match_play_on_hold(void) {
    s32 men_count = nm_slot_count();
    if (nm::match_fade_flags() & 0x40u) {
        return 1;
    }
    if (nm::match_start_flags() & 2u) {
        return 1;
    }
    if ((nm::match_lock_bits() & 0x800u) && !(nm::match_flags() & 0x21000)) {
        return 1;
    }
    if (native::wrs_any_wrestler_changing_area() != 0) {
        return 1;
    }
    u32 rec_off = 0;
    for (s32 man = 0; man < men_count; man++) {
        if (static_cast<s16>(nm::view::WrestlerView(kAddrWrestlers + rec_off).superstar()) != -1) {
            s32 state = nm::view::WrestlerView(kAddrWrestlers + rec_off).state();
            if ((u32)(state - 0xD0) < 2u || state == 0xBE) {
                return 1;
            }
        }
        rec_off += 0x358;
    }
    return 0;
}

// func_80106804 (start_scene_overlay)
// Starts a front-end scene overlay: sets the camera paths, resets the fade and scene bones, loads
// the options and prepares either a victory scene (route flags 0x30) or a fresh scene state.
void pmc_start_scene_overlay(void) {
    native::cam_set_menu_paths(P<P<s32>>(nm::addr::scene_camera_moves));
    nm::front_end_mode() = 0;
    nm::screen_fade() = 0xFF;
    nm::scene_display_list_bank() = 0;
    native::misc_init_scene_root_bone();
    if (nm::game_loop_route_flags() != 0x18) {
        native::pmc_load_options_from_save();
    }
    s32 route = nm::game_loop_route_flags();
    if ((route & 0x30) != 0) {
        nm::front_end_actor_mode() = 2;
        if (route == 0x18 && !(nm::match_flags() & 0x08000000)) {
            nm::front_end_sequence() = nm_arg<s32>(native::agm_pick_victory_scene());
        }
    } else {
        nm::match_flags() = 0;
        native::scene_reset_state();
        nm::intro_fade_rate() = 0x20;
    }
    native::tfs_init_scene_effects();
    native::gea_load_ringside_objects();
}

// func_8010E768 (wrestler_state_62_seat_man_in_corner)
// Wrestler state handler (state 62, seat a man in the corner): phase 0 starts animation 0x2F33 if the
// target is tied up (bits 6), else 0x2F2A and advances; then waits for the animation to end.
void pmc_wrestler_state_62_seat_man_in_corner(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
    } else {
        s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        if (nm::view::WrestlerView(target).tie_up_bits() & 6u) {
            native::ama_start_animation((s32)his, 0x2F33, 3);
            return;
        }
        native::ama_start_animation((s32)his, 0x2F2A, 3);
        P<void> his2 = nm::view::StepContextView(step).his_record();
        s32 new_phase = nm::view::WrestlerView(his2).phase() + 1;
        nm::view::WrestlerView(his2).phase() = new_phase;
    }
    native::maf_on_animation_ending((s32)step, 0);
}

// func_8010F5A0 (apply_league_match_result)
// Applies the last match's result to the league. First call stores the pair's result and starts
// the reveal; once the reveal has stepped it tallies points and standings. Returns -1 until then.
u32 pmc_apply_league_match_result(P<void> match) {
    u32 res = (u32)-1;
    if (nm::result_reveal_phase() == 2) {
        if (native::eng_step_result_reveal_progress(0) != 0) {
            s32 bm = native::sh_always_minus_one_8012FD8C();
            if (bm >= 0) {
                nm::bracket_match() = bm;
            }
            nm::result_reveal_phase() = 1;
            native::ssd_tally_league_points();
            if (native::gam_league_standings() & 0xFFFF) {
                res = (u32)~bm >> 31;
            }
        }
    } else {
        s32 mr = nm::match_result();
        s32 a = nm::view::StorySaveTextRecView(match).b6();
        s32 b = nm::view::StorySaveTextRecView(match).b7();
        s32 pair_res = (mr != 4) ? mr : 0;
        native::tfs_set_league_pair_result(a, b, pair_res);
        if (pair_res != 0) {
            nm::result_reveal_progress() = 1;
            nm::result_reveal_step() = 1;
            nm::result_reveal_phase() = 2;
        }
    }
    return res;
}

// func_8010FCDC (wrestler_state_6_running_roll)
// Wrestler state handler (state 6, running roll): phase 0 sets move 0xD0 and starts its animation;
// phase 1 keeps him out of the walls and waits for the animation to end.
void pmc_wrestler_state_6_running_roll(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::eng_push_out_of_walls((s32)his, 0x3F800000, 0, 0xFFFFE);
            native::maf_on_animation_ending((s32)step, 0);
        }
        return;
    }
    s32 slot = nm::view::StepContextView(step).slot();
    native::gameplay_wrestler_set_move((s32)his, slot, 0xD0);
    s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 1);
    P<void> his3 = nm::view::StepContextView(step).his_record();
    s32 new_phase = nm::view::WrestlerView(his3).phase() + 1;
    nm::view::WrestlerView(his3).phase() = new_phase;
}

// func_80117630 (draw_blink_prompt)
// Draws the blinking prompt picture (file 0x458B): a counter bounces between 1 and 40 and sets the
// alpha (8 per step, full from 33 up). Advances the display list pointer.
void pmc_draw_blink_prompt(P<s32> arg0) {
    u32 dl = *P<u32>(arg0.a);
    if (nm::blink_prompt_direction() != 0) {
        s32 next = nm::blink_prompt_counter() + 1;
        nm::blink_prompt_counter() = next;
        if (next >= 0x29) {
            nm::blink_prompt_direction() = 0;
            nm::blink_prompt_counter() = 0x28;
        }
    } else {
        s32 next = nm::blink_prompt_counter() - 1;
        nm::blink_prompt_counter() = next;
        if (next <= 0) {
            nm::blink_prompt_direction() = 1;
            nm::blink_prompt_counter() = 1;
        }
    }
    s32 cnt = nm::blink_prompt_counter();
    s32 alpha = (cnt >= 0x21) ? 0xFF : (cnt * 8);
    if (alpha >= 0x100) {
        alpha = 0xFF;
    }
    native::gea_draw_screen_picture_dl(dl, 0x458B, 0xAA, 0xB4, 0x136, 0xCB, static_cast<u8>(alpha & 0xFF));
    *P<u32>(arg0.a) = dl;
}

// func_8011C458 (bone_screen_position)
// Projects a model slot's bone (its draw object centre, or the slot's top point when `alternate`
// is set) through a look-at view built from the camera eye and target to 320x240 screen coordinates.
void pmc_bone_screen_position(s32 bone, s32 alternate, P<f32> x, P<f32> y) {
    const u32 src = (alternate != 0)
        ? (nm::addr::slot_bone_top_point + static_cast<u32>(bone * 0x7C))
        : static_cast<u32>(*P<s32>(nm::addr::model_slot_bone_draw_objects + static_cast<u32>(bone * 0xDC)) + 0xC);
    const f32 pt_x = nm::view::Vec3fView(src).x();
    const f32 pt_y = nm::view::Vec3fView(src).y();
    const f32 pt_z = nm::view::Vec3fView(src).z();

    const nm::Vec3f eye = native::cam_read_eye_native();
    const nm::Vec3f tgt = native::cam_read_target_native();
    f32 view_m[4][4];
    pmc_build_look_at_f(view_m, eye.x, eye.y, eye.z, tgt.x, tgt.y, tgt.z, 0.0f, 1.0f, 0.0f);

    f32 bone_m[4][4];
    const u32 bone_m_addr = nm::addr::model_slot_bone_matrices + static_cast<u32>(bone * 0xDC);
    for (u32 r = 0; r < 4u; ++r) {
        for (u32 c = 0; c < 4u; ++c) {
            bone_m[r][c] = *P<f32>(bone_m_addr + (r * 4u + c) * 4u);
        }
    }

    f32 comb_m[4][4];
    native::math_mtx_cat_f_native(bone_m, view_m, comb_m);

    f32 tx = 0.0f, ty = 0.0f, tz = 0.0f;
    native::math_mtx_transform_point_native(comb_m, pt_x, pt_y, pt_z, tx, ty, tz);

    const f32 s = native::math_sinf(0.28797933f);
    const f32 c = native::math_cosf(0.28797933f);
    const f32 denom = (-tz * s) / c;
    *x = (tx * 160.0f) / denom + 160.0f;
    *y = 120.0f - ((ty * 120.0f) / denom);
}

// func_8012F9A8 (mark_seeding_targets)
// Marks seeding page rows as unavailable targets for a seed `value`: rows whose standing equals the
// value or lies outside its allowed range get flag 8. A negative value clears the marks. Returns the cursor result.
s32 pmc_mark_seeding_targets(s32 value) {
    s32 rows = static_cast<s32>(nm::seeding_page_rows());
    if (value < 0) {
        if (nm::mode_number() > 0) {
            P<u16> fl(rows + 0x4A);
            s32 i = 0;
            do {
                *fl &= 0xFFF7u;
                i += 1;
                fl += 0x88;
            } while (i < nm::mode_number());
        }
        return nm::view::ScreenRecordView(nm::addr::seeding_page_screen).field_4();
    }
    if (nm::mode_number() > 0) {
        s32 val_off = value * 2;
        P<void> rec(rows);
        s32 j = 0;
        do {
            u8 standing = *P<u8>(nm::addr::entrant_standings + (nm::view::MenuRowView(rec).label() & 0xFu));
            u8 rmax = *P<u8>(nm::addr::seeding_value_range_max + val_off);
            u8 rmin = *P<u8>(nm::addr::seeding_value_range_min + val_off);
            u16 fl = nm::view::MenuRowView(rec).flags();
            if ((s32)standing == value || rmax < standing || standing < rmin) {
                fl |= 8u;
            } else {
                fl &= 0xFFF7u;
            }
            nm::view::MenuRowView(rec).flags() = fl;
            j += 1;
            rec += 0x88;
        } while (j < nm::mode_number());
    }
    return static_cast<s32>(native::menus_move_cursor((s32)nm::addr::seeding_page_screen, 0x400));
}

// func_8013EAD4 (keyboard_insert_char)
// Keyboard: writes the character under the cursor into the field buffer at the caret and advances
// the caret unless it is on the last allowed position. Does nothing in calendar mode.
void pmc_keyboard_insert_char(void) {
    if (nm::calendar_mode() != 0) {
        return;
    }
    s32 ch_ptr = native::awa_keyboard_char_at_cursor();
    if (ch_ptr == 0) {
        return;
    }
    s32 max_len = native::sh_field_max_length(nm::field_label());
    native::sh_release_field_text((s32)nm::addr::keyboard_buffer);
    s32 pos = nm::keyboard_mode();
    *P<u8>(nm::addr::keyboard_buffer + pos) = *P<u8>(ch_ptr);
    s32 cur_pos = nm::keyboard_mode();
    if (cur_pos < max_len - 1) {
        nm::keyboard_mode() = cur_pos + 1;
    }
}

// func_80140000 (sync_match_object_model)
// Refreshes a match object's model: passes a copy of its position and four angles to the model
// setter and stores back whatever it returns.
void pmc_sync_match_object_model(s32 object) {
    nm::ObjectPlacement place{};
    P<void> obj(kAddrMatchObjects + (u32)(object * 0xB4));
    place.x = nm::view::MatchObjectView(obj).x();
    place.y = nm::view::MatchObjectView(obj).y();
    place.z = nm::view::MatchObjectView(obj).z();
    place.rot_x = nm::view::MatchObjectView(obj).angle_50();
    place.rot_y = nm::view::MatchObjectView(obj).angle_54();
    place.rot_z = nm::view::MatchObjectView(obj).angle_58();
    place.turn_y = nm::view::MatchObjectView(obj).angle_5c();
    native::gwm_set_match_object_model_native((s32)(s16)object, (s32)nm::view::MatchObjectView(obj).held_by_low(), (s32)nm::view::MatchObjectView(obj).kind_low(), &place);
    nm::view::MatchObjectView(obj).x() = place.x;
    nm::view::MatchObjectView(obj).y() = place.y;
    nm::view::MatchObjectView(obj).z() = place.z;
    nm::view::MatchObjectView(obj).angle_50() = place.rot_x;
    nm::view::MatchObjectView(obj).angle_54() = place.rot_y;
    nm::view::MatchObjectView(obj).angle_58() = place.rot_z;
    nm::view::MatchObjectView(obj).angle_5c() = place.turn_y;
}

} // namespace native
