// native_rom_gfx_ui.cpp -- Native C++ ROM graphics, drawing, geometry, and UI formatting functions (Batch 51).
//
// Each ROM routine is implemented as an impl_* function in the anonymous namespace (matrix builders,
// tiled and stretched picture drawing, intro layer animation, card/keyboard/bracket panel drawing,
// number, money and symbol text formatting); the native::rom_* wrappers at the end of the file expose
// them to the rest of the native code.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_belts.h"
#include "native_rom_direct.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_name_art.h"

struct LiftAbiOut {
    gpr& r;
    template <class T> const LiftAbiOut& operator=(T value) const {
        auto v = lift_plain(value);
        static_assert(!std::is_floating_point_v<decltype(v)>, "float in int reg");
        u32 word;
        if constexpr (std::is_class_v<decltype(v)>) word = v.a;
        else word = (u32)v;
        r = (gpr)(int64_t)(s32)word;
        return *this;
    }
};
struct LiftAbiOutFloat {
    uint32_t& bits;
    const LiftAbiOutFloat& operator=(f32 value) const { bits = __builtin_bit_cast(uint32_t, value); return *this; }
};
struct LiftAbiOutDouble {
    fpr& pair;
    const LiftAbiOutDouble& operator=(f64 value) const {
        const uint64_t bits = __builtin_bit_cast(uint64_t, value);
        pair.u32l = (uint32_t)bits;
        pair.u32h = (uint32_t)(bits >> 32);
        return *this;
    }
};
struct LiftAbiKeep {
    gpr& r;
    gpr was;
    explicit LiftAbiKeep(gpr& reg) : r(reg), was(reg) {}
    ~LiftAbiKeep() { r = was; }
};
struct LiftAbiKeepFloat {
    uint32_t& bits;
    uint32_t was;
    explicit LiftAbiKeepFloat(uint32_t& b) : bits(b), was(b) {}
    ~LiftAbiKeepFloat() { bits = was; }
};

extern "C" {
  uint32_t wcw_rt_emit_camera(uint8_t* rdram, uint32_t gfx);
  void func_80002BB4(uint8_t* rdram, recomp_context* ctx);
  void func_80002DE4(uint8_t* rdram, recomp_context* ctx);
  void func_80038820(uint8_t* rdram, recomp_context* ctx);
  void func_80038880(uint8_t* rdram, recomp_context* ctx);
  void func_80038A60(uint8_t* rdram, recomp_context* ctx);
  void func_800DB9E8(uint8_t* rdram, recomp_context* ctx);
  void func_80118C2C(uint8_t* rdram, recomp_context* ctx);
  void func_80118DC0(uint8_t* rdram, recomp_context* ctx);
  void func_8011BD60(uint8_t* rdram, recomp_context* ctx);
  void func_8011BF68_ovl_c(uint8_t* rdram, recomp_context* ctx);
  void func_8011CE80(uint8_t* rdram, recomp_context* ctx);
  void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
}

// Starts the frame display list for a viewport through the frame-list hook, then lets the renderer
// bridge add its camera data; returns the display list position to continue from.
static s32 begin_viewport_display_list(s32 picture, s32 clear) {
    const u32 dl = static_cast<u32>(native::hooks_frame_list_begin(static_cast<u32>(picture), clear));
    /* [nomercy][rt] after the frame DL head is returned in v0 */
    extern uint32_t wcw_rt_emit_camera(uint8_t* rdram, uint32_t gfx);
    return static_cast<s32>(wcw_rt_emit_camera(lift_rdram, dl));
}

// The compiler's division checks, where the N64 code made them: a zero divisor, or the most negative number divided by -1,
// stops the game there, as the original's `break` does (tools/lift/lift.py DIVISION_HELPERS).
static inline void lift_div_check(s32 dividend, s32 divisor) {
    if (divisor == 0 || (divisor == -1 && dividend == (s32)0x80000000)) do_break(0);
}
#define LIFT_DIV_CHECK(p, q) lift_div_check((s32)(p), (s32)(q))
#define LIFT_DIVU_CHECK(q) lift_div_check(0, (s32)(q))


namespace {

// func_800017D0 (centre_draw_object_on_mesh)
// Sets a draw object's centre (at +0xC..+0x14) to the average of its mesh's vertex positions.
// Nothing is written when the mesh has no vertex buffer.
void impl_centre_draw_object_on_mesh(P<void> arg0) {
    f32 inv_count;
    f32 sum_y;
    f32 sum_x;
    f32 sum_z;
    f64 count_d;
    P<s16> vtx_x;
    s32 z_val;
    s32 vtx_count;
    u32 i;
    P<void> mesh;
    P<void> vtx_z;

    mesh = (*P<P<void>>(P<void>(arg0) + 4));
    vtx_x = (*P<P<s16>>(P<void>(mesh) + 0xC));
    if (vtx_x != NULL) {
        sum_y = 0.0f;
        vtx_count = (*P<s8>(P<void>(mesh) + 0x1B));
        sum_x = 0.0f;
        sum_z = 0.0f;
        if (vtx_count != 0) {
            i = 0;
            if (vtx_count != 0) {
                vtx_z = vtx_x + 4;
                do {
                    z_val = (*P<s16>(vtx_z));
                    sum_x += (f32) *vtx_x;
                    vtx_x += 0x10;
                    i += 1;
                    sum_y += (f32) (*P<s16>(P<void>(vtx_z) + (-2)));
                    vtx_z += 0x10;
                    sum_z += (f32) z_val;
                } while (i < (u32) vtx_count);
            }
            count_d = (f64) vtx_count;
            if (vtx_count < 0) {
                count_d += *(P<f64> )nm::addr::f64_ui_count_bias;
            }
            inv_count = (f32) (*(P<f64> )nm::addr::f64_ui_unit_one / count_d);
            sum_x *= inv_count;
            sum_y *= inv_count;
            sum_z *= inv_count;
        }
        (*P<f32>(P<void>(arg0) + 0xC)) = sum_x;
        (*P<f32>(P<void>(arg0) + 0x10)) = sum_y;
        (*P<f32>(P<void>(arg0) + 0x14)) = sum_z;
    }
}

// func_80002FA4 (build_frame)
// Builds the display list for one frame/viewport: begins the list (clearing only for viewport 0),
// emits the scene's draw groups and closes the list. Returns the number of groups emitted.
s32 impl_build_frame(s32 arg0, s32 arg1, s32 arg2) {
    P<s32> flag_ptr;
    s32 dl_start;
    s32 raw_group_count;
    s32 group_count;
    s32 viewport_idx;
    s32 finish_flag;

    viewport_idx = (s32) (s16) arg2;
    dl_start = begin_viewport_display_list(arg0, viewport_idx == 0);
    flag_ptr = (*P<P<s32>>(P<void>(nm::addr::draw_build_queue + static_cast<u32>((viewport_idx * 4)))));
    // Stage the 4-byte display-list cursor through the idle OSScTask::next slot of this frame's block,
    // which is untouched by gameplay_scene_emit and overwritten by hooks_frame_list_end.
    const u32 frame_block = nm::ref<u32>(
        nm::addr::graphics_task_record_ptrs + static_cast<u32>(nm::colour_tint_frame() * 4));
    const u32 dl_slot = frame_block + 0x2EE0u;
    const s32 saved_slot = *P<s32>(dl_slot);
    *P<s32>(dl_slot) = dl_start;
    finish_flag = *flag_ptr;
    raw_group_count = native::gameplay_scene_emit(P<P<void>>(dl_slot), (s32) (s16) arg1, viewport_idx);
    const s32 dl_head = *P<s32>(dl_slot);
    *P<s32>(dl_slot) = saved_slot;
    group_count = (s32) (s16) raw_group_count;
    native::hooks_frame_list_end(P<s32>(arg0), dl_head, group_count >= nm::draw_group_count(), (s32) (s16) finish_flag);
    return group_count;
}

// func_80009594 (number_unit_suffix)
// Returns the unit suffix string for a formatted number, chosen by flag bits 0x8C0 of arg0
// ("st", "nd", "rd", "th", two alternates) or the empty suffix.
s32 impl_number_unit_suffix(s32 arg0) {
    s32 unit_flags;

    unit_flags = arg0 & 0x8C0;
    if (unit_flags != 0xC0) {
        if (unit_flags < 0xC1) {
            if (unit_flags != 0x40) {
                if (unit_flags != 0x80) {
                    return nm::addr::number_no_unit_suffix;
                }
                return nm::addr::unit_suffix_st;
            }
            return nm::addr::unit_suffix_th;
        }
        if (unit_flags != 0x840) {
            if (unit_flags < 0x841) {
                if (unit_flags != 0x800) {
                    return nm::addr::number_no_unit_suffix;
                }
                return nm::addr::unit_suffix_nd;
            }
            if (unit_flags != 0x8C0) {
                return nm::addr::number_no_unit_suffix;
            }
            return nm::addr::unit_suffix_rd;
        }
        return nm::addr::unit_suffix_alt_a;
    }
    return nm::addr::unit_suffix_alt_b;
}

// func_8000F3B0 (draw_picture_tiled)
// Draws a rectangular region of a picture as a grid of texture tiles. arg1 is the texture, arg2 its
// format, arg3 the pixel size (0 = 4-bit, 1 = 8-bit, 2 = 16-bit), arg4 the texture width, arg6/arg7 the
// tile size, arg8..arg11 the source region and arg12/arg13 the screen position. Advances dl.
void impl_draw_picture_tiled_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, u32 arg4, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10, s32 arg11, f32 arg12, f32 arg13) {
    s32 tex_addr;
    u32 max_u;
    u32 max_v;
    u32 half_stride;
    s32 set_timg_4b;
    s32 stride_mask;
    s32 set_timg_8b;
    u32 screen_bottom_limit;
    f64 half_pixel;
    s32 line_4b_bits;
    s32 uls_8b;
    s32 uls_16b;
    s32 ult_4b;
    s32 prev_y;
    s32 clamped_y;
    s32 ult_8b;
    s32 ult_16b;
    s32 lrt_4b;
    s32 tex_phys;
    s32 prev_x;
    s32 clamped_x;
    s32 fmt_bits;
    s32 stride_bits;
    s32 tile_cmd_8b;
    s32 tile_cmd_16b;
    s32 lrs_cmd;
    s32 set_tile_size_w0;
    s32 lrt_cmd;
    s32 dl_addr;
    s32 src_x;
    s32 dst_x;
    s32 src_y;
    s32 dst_y;
    s32 in_y_bounds;
    u32 remain_x1;
    u32 rect_x1;
    u32 tile_v1;
    u32 tile_u1;
    u32 rect_y1;
    P<void> dl_8b_1;
    P<void> dl_16b_4;
    P<void> dl_16b_5;
    P<void> dl_16b_6;
    P<void> dl_4b_1;
    P<void> dl_4b_2;
    P<void> dl_4b_3;
    P<void> dl_4b_4;
    P<void> dl_4b_5;
    P<void> dl_4b_6;
    P<void> dl_rect_1;
    P<void> dl_rect_2;
    P<void> dl_8b_2;
    P<void> dl_8b_3;
    P<void> dl_8b_4;
    P<void> dl_8b_5;
    P<void> dl_8b_6;
    P<void> dl_16b_1;
    P<void> dl_16b_2;
    P<void> dl_16b_3;
    P<void> dl_cursor;

    tex_addr = arg1;
    dl_addr = static_cast<s32>(dl);
    src_y = arg9;
    dst_y = LIFT_TRUNC_W_S(arg13);
    if (src_y < arg11) {
        max_u = arg10 - 1;
        half_pixel = *(P<f64> )nm::addr::f64_ui_half_pixel;
        max_v = arg11 - 1;
        fmt_bits = (arg2 & 7) << 0x15;
        half_stride = arg4 >> 1;
        // One row of tiles per pass, top to bottom.
        do {
            src_x = arg8;
            dst_x = LIFT_TRUNC_W_S(arg12);
            if (src_x < arg10) {
                set_timg_4b = fmt_bits | (((half_stride - 1) & 0xFFF) | 0xFD080000);
                tex_phys = tex_addr - 0x80000000;
                dl_cursor = dl_addr - 4;
                stride_bits = (arg4 - 1) & 0xFFF;
                stride_mask = stride_bits;
                set_timg_8b = fmt_bits | (stride_bits | 0xFD080000);
                screen_bottom_limit = dst_y + (arg11 - src_y);
                do {
                    // Tile bounds in the texture, with a one-texel border on the top/left and clamped to the picture.
                    prev_x = src_x - 1;
                    clamped_x = prev_x & ((s32) ~prev_x >> 0x1F);
                    tile_u1 = src_x + arg6;
                    if (max_u < tile_u1) {
                        tile_u1 = max_u;
                    }
                    prev_y = src_y - 1;
                    tile_v1 = src_y + arg7;
                    clamped_y = prev_y & ((s32) ~prev_y >> 0x1F);
                    if (max_v < tile_v1) {
                        tile_v1 = max_v;
                    }
                    // Load the tile: the command sequence differs per pixel size (8-bit, 16-bit, 4-bit).
                    if (arg3 == 1) {
                        dl_8b_1 = dl_cursor + 8;
                        tile_cmd_8b = fmt_bits | (((((s32) ((tile_u1 - clamped_x) + 8) >> 3) & 0x1FF) << 9) | 0xF5080000);
                        uls_8b = ((clamped_x * 4) & 0xFFF) << 0xC;
                        ult_8b = (clamped_y * 4) & 0xFFF;
                        lrs_cmd = ((tile_u1 * 4) & 0xFFF) << 0xC;
                        lrt_cmd = (tile_v1 * 4) & 0xFFF;
                        dl_addr += 0x38;
                        set_tile_size_w0 = uls_8b | (ult_8b | 0xF2000000);
                        (*P<s32>(P<void>(dl_cursor) + 8)) = tex_phys;
                        (*P<s32>(P<void>(dl_8b_1) + (-4))) = set_timg_8b;
                        dl_8b_2 = dl_8b_1 + 8;
                        (*P<s32>(P<void>(dl_8b_2) + (-4))) = tile_cmd_8b;
                        (*P<s32>(P<void>(dl_8b_1) + 8)) = 0x07080200;
                        dl_8b_3 = dl_8b_2 + 8;
                        (*P<s32>(P<void>(dl_8b_3) + (-4))) = 0xE6000000;
                        (*P<s32>(P<void>(dl_8b_2) + 8)) = 0;
                        dl_8b_4 = dl_8b_3 + 8;
                        (*P<s32>(P<void>(dl_8b_4) + (-4))) = (s32) (uls_8b | (ult_8b | 0xF4000000));
                        (*P<s32>(P<void>(dl_8b_3) + 8)) = (s32) (lrs_cmd | (lrt_cmd | 0x07000000));
                        dl_8b_5 = dl_8b_4 + 8;
                        (*P<s32>(P<void>(dl_8b_5) + (-4))) = 0xE7000000;
                        (*P<s32>(P<void>(dl_8b_4) + 8)) = 0;
                        dl_8b_6 = dl_8b_5 + 8;
                        (*P<s32>(P<void>(dl_8b_6) + (-4))) = tile_cmd_8b;
                        (*P<s32>(P<void>(dl_8b_5) + 8)) = 0x80200;
                        dl_cursor = dl_8b_6 + 8;
                        (*P<s32>(P<void>(dl_cursor) + (-4))) = set_tile_size_w0;
                        (*P<s32>(dl_cursor)) = (s32) (lrs_cmd | lrt_cmd);
                    } else if (arg3 == 2) {
                        dl_16b_1 = dl_cursor + 8;
                        uls_16b = ((clamped_x * 4) & 0xFFF) << 0xC;
                        ult_16b = (clamped_y * 4) & 0xFFF;
                        lrs_cmd = ((tile_u1 * 4) & 0xFFF) << 0xC;
                        lrt_cmd = (tile_v1 * 4) & 0xFFF;
                        dl_addr += 0x38;
                        (*P<s32>(P<void>(dl_cursor) + 8)) = tex_phys;
                        (*P<s32>(P<void>(dl_16b_1) + (-4))) = (s32) (fmt_bits | (stride_mask | 0xFD100000));
                        dl_16b_2 = dl_16b_1 + 8;
                        tile_cmd_16b = fmt_bits | (((((s32) (((tile_u1 - clamped_x) * 2) + 9) >> 3) & 0x1FF) << 9) | 0xF5100000);
                        (*P<s32>(P<void>(dl_16b_2) + (-4))) = tile_cmd_16b;
                        (*P<s32>(P<void>(dl_16b_1) + 8)) = 0x07080200;
                        dl_16b_3 = dl_16b_2 + 8;
                        (*P<s32>(P<void>(dl_16b_3) + (-4))) = 0xE6000000;
                        (*P<s32>(P<void>(dl_16b_2) + 8)) = 0;
                        dl_16b_4 = dl_16b_3 + 8;
                        (*P<s32>(P<void>(dl_16b_4) + (-4))) = (s32) (uls_16b | (ult_16b | 0xF4000000));
                        (*P<s32>(P<void>(dl_16b_3) + 8)) = (s32) (lrs_cmd | (lrt_cmd | 0x07000000));
                        dl_16b_5 = dl_16b_4 + 8;
                        (*P<s32>(P<void>(dl_16b_5) + (-4))) = 0xE7000000;
                        (*P<s32>(P<void>(dl_16b_4) + 8)) = 0;
                        dl_16b_6 = dl_16b_5 + 8;
                        (*P<s32>(P<void>(dl_16b_6) + (-4))) = tile_cmd_16b;
                        (*P<s32>(P<void>(dl_16b_5) + 8)) = 0x80200;
                        dl_cursor = dl_16b_6 + 8;
                        set_tile_size_w0 = uls_16b | (ult_16b | 0xF2000000);
                        (*P<s32>(P<void>(dl_cursor) + (-4))) = set_tile_size_w0;
                        (*P<s32>(dl_cursor)) = (s32) (lrs_cmd | lrt_cmd);
                    } else if (arg3 == 0) {
                        dl_4b_1 = dl_cursor + 8;
                        line_4b_bits = (((s32) (((s32) ((tile_u1 - clamped_x) + 1) >> 1) + 7) >> 3) & 0x1FF) << 9;
                        ult_4b = (clamped_y * 4) & 0xFFF;
                        lrt_4b = (tile_v1 * 4) & 0xFFF;
                        dl_addr += 0x38;
                        (*P<s32>(P<void>(dl_cursor) + 8)) = tex_phys;
                        (*P<s32>(P<void>(dl_4b_1) + (-4))) = set_timg_4b;
                        dl_4b_2 = dl_4b_1 + 8;
                        (*P<s32>(P<void>(dl_4b_2) + (-4))) = (s32) (fmt_bits | (line_4b_bits | 0xF5080000));
                        (*P<s32>(P<void>(dl_4b_1) + 8)) = 0x07080200;
                        dl_4b_3 = dl_4b_2 + 8;
                        (*P<s32>(P<void>(dl_4b_3) + (-4))) = 0xE6000000;
                        (*P<s32>(P<void>(dl_4b_2) + 8)) = 0;
                        dl_4b_4 = dl_4b_3 + 8;
                        (*P<s32>(P<void>(dl_4b_4) + (-4))) = (s32) ((((clamped_x * 2) & 0xFFF) << 0xC) | (ult_4b | 0xF4000000));
                        (*P<s32>(P<void>(dl_4b_3) + 8)) = (s32) ((((tile_u1 * 2) & 0xFFF) << 0xC) | (lrt_4b | 0x07000000));
                        dl_4b_5 = dl_4b_4 + 8;
                        (*P<s32>(P<void>(dl_4b_5) + (-4))) = 0xE7000000;
                        (*P<s32>(P<void>(dl_4b_4) + 8)) = 0;
                        dl_4b_6 = dl_4b_5 + 8;
                        (*P<s32>(P<void>(dl_4b_6) + (-4))) = (s32) (fmt_bits | (line_4b_bits | 0xF5000000));
                        (*P<s32>(P<void>(dl_4b_5) + 8)) = 0x80200;
                        dl_cursor = dl_4b_6 + 8;
                        (*P<s32>(P<void>(dl_cursor) + (-4))) = (s32) ((((clamped_x * 4) & 0xFFF) << 0xC) | (ult_4b | 0xF2000000));
                        (*P<s32>(P<void>(dl_4b_6) + 8)) = (s32) ((((tile_u1 * 4) & 0xFFF) << 0xC) | lrt_4b);
                    }
                    // Screen rectangle for the tile, clipped to the source region and to the 480x240 screen.
                    rect_x1 = dst_x + arg6;
                    remain_x1 = dst_x + (arg10 - src_x);
                    if (remain_x1 < rect_x1) {
                        rect_x1 = remain_x1;
                    }
                    if ((s32) rect_x1 >= 0x1E1) {
                        rect_x1 = 0x1E0;
                    }
                    rect_y1 = dst_y + arg7;
                    in_y_bounds = (s32) rect_y1 < 0xF1;
                    if (screen_bottom_limit < rect_y1) {
                        rect_y1 = screen_bottom_limit;
                        in_y_bounds = (s32) rect_y1 < 0xF1;
                    }
                    if (in_y_bounds == 0) {
                        rect_y1 = 0xF0;
                    }
                    dl_rect_1 = dl_cursor + 8;
                    (*P<s32>(P<void>(dl_rect_1) + (-4))) = (s32) ((((rect_x1 * 4) & 0xFFF) << 0xC) | (((rect_y1 * 4) & 0xFFF) | 0xE4000000));
                    (*P<s32>(P<void>(dl_cursor) + 8)) = (s32) ((((dst_x * 4) & 0xFFF) << 0xC) | ((dst_y * 4) & 0xFFF));
                    dl_rect_2 = dl_rect_1 + 8;
                    dl_addr += 0x18;
                    (*P<s32>(P<void>(dl_rect_2) + (-4))) = 0xE1000000;
                    (*P<s32>(P<void>(dl_rect_1) + 8)) = (s32) ((LIFT_TRUNC_W_S(((f32) ((f64) (f32) src_x - half_pixel) * 32.0f)) << 0x10) | (LIFT_TRUNC_W_S(((f32) ((f64) (f32) src_y - half_pixel) * 32.0f)) & 0xFFFF));
                    dl_cursor = dl_rect_2 + 8;
                    (*P<s32>(P<void>(dl_cursor) + (-4))) = 0xF1000000;
                    (*P<s32>(P<void>(dl_rect_2) + 8)) = 0x04000400;
                    src_x += arg6;
                    dst_x += arg6;
                } while (src_x < arg10);
            }
            src_y += arg7;
            dst_y += arg7;
        } while (src_y < arg11);
    }
    dl = static_cast<u32>(dl_addr);
}

void impl_draw_picture_tiled(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3, u32 arg4, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10, s32 arg11, f32 arg12, f32 arg13) {
    u32 dl = static_cast<u32>(*arg0);
    impl_draw_picture_tiled_dl(dl, arg1, arg2, arg3, arg4, arg6, arg7, arg8, arg9, arg10, arg11, arg12, arg13);
    *arg0 = static_cast<s32>(dl);
}

// func_80034B50 (gu_align_f)
// guAlignF: builds a float matrix that rotates by arg1 degrees and aligns to the axis (x, y, z)
// after normalizing it. An axis with no X/Z extent leaves the matrix as identity.
void impl_gu_align_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4) {
    f32 ax = arg2;
    f32 ay = arg3;
    f32 az = arg4;
    f32 sin_a;
    f32 cos_a;
    f32 xz_len_sq;
    f32 neg_y;
    f32 z_sin;
    f32 m10_num;
    f32 m10;
    f32 inv_xz_len;
    f32 angle_rad;
    f32 y_cos;
    f32 xz_len;
    // Normalize the axis and take the sine/cosine of the angle.
    native::math_gu_normalize_native(ax, ay, az);
    angle_rad = arg1 * (f32) *(P<f32> )nm::addr::deg_to_rad_factor;
    sin_a = native::math_sinf(angle_rad);
    cos_a = native::math_cosf(angle_rad);
    xz_len_sq = (ax * ax) + (az * az);
    xz_len = sqrtf(xz_len_sq);
    if (xz_len != xz_len) {
        xz_len = nm_arg<f32>(native::math_sqrtf(xz_len_sq));
    }
    // Fill the rotation part of the matrix from the axis and angle.
    native::math_mtx_identity(P<void>(arg0));
    if (xz_len != 0.0f) {
        inv_xz_len = 1.0f / xz_len;
        nm::view::MtxFView(arg0).m00() = (f32) (((-az * cos_a) - (sin_a * ay * ax)) * inv_xz_len);
        z_sin = az * sin_a;
        y_cos = cos_a * ay;
        m10_num = z_sin - (y_cos * ax);
        m10 = m10_num * inv_xz_len;
        nm::view::MtxFView(arg0).m31() = 0.0f;
        nm::view::MtxFView(arg0).m32() = 0.0f;
        nm::view::MtxFView(arg0).m03() = 0.0f;
        nm::view::MtxFView(arg0).m13() = 0.0f;
        nm::view::MtxFView(arg0).m23() = 0.0f;
        nm::view::MtxFView(arg0).m33() = 1.0f;
        nm::view::MtxFView(arg0).m01() = (f32) (sin_a * xz_len);
        nm::view::MtxFView(arg0).m11() = (f32) (cos_a * xz_len);
        neg_y = -ay;
        nm::view::MtxFView(arg0).m30() = 0.0f;
        nm::view::MtxFView(arg0).m21() = neg_y;
        nm::view::MtxFView(arg0).m22() = (f32) -az;
        nm::view::MtxFView(arg0).m20() = (f32) -ax;
        nm::view::MtxFView(arg0).m10() = m10;
        nm::view::MtxFView(arg0).m02() = (f32) (((cos_a * ax) - (sin_a * ay * az)) * inv_xz_len);
        nm::view::MtxFView(arg0).m12() = (f32) (((-sin_a * ax) - (y_cos * az)) * inv_xz_len);
    }
}

// func_80034D1C (gu_rotate_f)
// guRotateF-style helper in fixed point: builds the same alignment matrix as impl_gu_align_f
// and converts it to a fixed-point matrix at arg0.
void impl_gu_rotate_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4) {
    f32 m[4][4];
    f32 axis_x;
    f32 axis_y;
    f32 axis_z;
    f32 cos_a;
    f32 xz_len_sq;
    f32 ny;
    f32 inv_xz_len;
    f32 angle_rad;
    f32 neg_nz;
    f32 sin_a;
    f32 nx;
    f32 ny_cos;
    f32 ny_sin;
    f32 nz;
    f32 sin_ret;
    f32 cos_ret;
    f32 xz_len;
    // Normalize the axis and take the sine/cosine of the angle.
    axis_x = arg2;
    axis_y = arg3;
    axis_z = arg4;
    native::math_gu_normalize_native(axis_x, axis_y, axis_z);
    angle_rad = arg1 * *(P<f32> )nm::addr::deg_to_rad_factor;
    sin_ret = native::math_sinf(angle_rad);
    sin_a = sin_ret;
    cos_ret = native::math_cosf(angle_rad);
    cos_a = cos_ret;
    xz_len_sq = (axis_x * axis_x) + (axis_z * axis_z);
    xz_len = sqrtf(xz_len_sq);
    if (xz_len != xz_len) {
        xz_len = nm_arg<f32>(native::math_sqrtf(xz_len_sq));
    }
    // Fill the float matrix, then convert it.
    native::math_mtx_identity_native(m);
    if (xz_len != 0.0f) {
        ny = axis_y;
        ny_sin = sin_a * ny;
        ny_cos = cos_a * ny;
        nz = axis_z;
        neg_nz = -nz;
        m[2][2] = neg_nz;
        nx = axis_x;
        inv_xz_len = 1.0f / xz_len;
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
        m[0][3] = 0.0f;
        m[1][3] = 0.0f;
        m[2][3] = 0.0f;
        m[3][3] = 1.0f;
        m[2][1] = -ny;
        m[0][1] = sin_a * xz_len;
        m[1][1] = cos_a * xz_len;
        m[2][0] = -nx;
        m[0][0] = ((neg_nz * cos_a) - (ny_sin * nx)) * inv_xz_len;
        m[1][0] = ((nz * sin_a) - (ny_cos * nx)) * inv_xz_len;
        m[0][2] = ((cos_a * nx) - (ny_sin * nz)) * inv_xz_len;
        m[1][2] = ((-sin_a * nx) - (ny_cos * nz)) * inv_xz_len;
    }
    native::math_mtx_f2l_native(m, P<void>(arg0));
}

// func_80035040 (gu_look_at_f)
// guLookAtF: builds a float view matrix at arg0 from an eye position (arg1..arg3), a target
// (arg4..arg6) and an up vector (arg7..arg9).
void impl_gu_look_at_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4, f32 arg5, f32 arg6, f32 arg7, f32 arg8, f32 arg9) {
    f32 fwd_len_sq;
    f32 side_len_sq;
    f32 up_len_sq;
    f32 dz;
    f32 fwd_z;
    f32 up_x;
    f32 inv_fwd_len;
    f32 inv_side_len;
    f32 inv_up_len;
    f32 up_y;
    f32 side_raw_z;
    f32 side_z;
    f32 side_raw_y;
    f32 side_y;
    f32 side_raw_x;
    f32 side_x;
    f32 up_raw_z;
    f32 up_z;
    f32 dx;
    f32 fwd_x;
    f32 dy;
    f32 fwd_y;
    f32 up_raw_x;
    f32 up_raw_y;
    f32 side_len;
    f32 up_len;
    f32 fwd_len;
    s32 one_hi;
    s32 one_lo;
    s32 one_lo_cur;
    s32 one_hi_cur;

    native::math_mtx_identity(arg0);
    // Forward vector: target minus eye, normalized.
    dx = arg4 - arg1;
    dy = arg5 - arg2;
    dz = arg6 - arg3;
    fwd_len_sq = (dx * dx) + (dy * dy) + (dz * dz);
    fwd_len = sqrtf(fwd_len_sq);
    if (fwd_len != fwd_len) {
        fwd_len = nm_arg<f32>(native::math_sqrtf(fwd_len_sq));
    }
    inv_fwd_len = (f32) (*(P<f64> )nm::addr::f64_lookat_inv_fwd_a / (f64) fwd_len);
    fwd_x = dx * inv_fwd_len;
    fwd_z = dz * inv_fwd_len;
    fwd_y = dy * inv_fwd_len;
    // Side vector: up x forward, normalized.
    side_raw_x = (arg8 * fwd_z) - (arg9 * fwd_y);
    side_raw_y = (arg9 * fwd_x) - (arg7 * fwd_z);
    side_raw_z = (arg7 * fwd_y) - (arg8 * fwd_x);
    side_len_sq = (side_raw_x * side_raw_x) + (side_raw_y * side_raw_y) + (side_raw_z * side_raw_z);
    side_len = sqrtf(side_len_sq);
    if (side_len != side_len) {
        side_len = nm_arg<f32>(native::math_sqrtf(side_len_sq));
    }
    one_hi = *(P<s32> )nm::addr::f64_lookat_one_hi_a;
    one_lo = *(P<s32> )nm::addr::f64_lookat_one_lo_a;
    one_lo_cur = one_lo;
    inv_side_len = (f32) (GLUE_F64(one_hi, one_lo_cur) / (f64) side_len);
    side_x = side_raw_x * inv_side_len;
    side_z = side_raw_z * inv_side_len;
    side_y = side_raw_y * inv_side_len;
    // True up vector: forward x side, normalized.
    up_raw_x = (fwd_y * side_z) - (fwd_z * side_y);
    up_raw_y = (fwd_z * side_x) - (fwd_x * side_z);
    up_raw_z = (fwd_x * side_y) - (fwd_y * side_x);
    up_len_sq = (up_raw_x * up_raw_x) + (up_raw_y * up_raw_y) + (up_raw_z * up_raw_z);
    up_len = sqrtf(up_len_sq);
    one_hi_cur = one_hi;
    if (up_len != up_len) {
        up_len = native::math_sqrtf(up_len_sq);
        one_lo_cur = one_lo;
        one_hi_cur = one_hi;
    }
    inv_up_len = (f32) (GLUE_F64(one_hi_cur, one_lo_cur) / (f64) up_len);
    up_x = up_raw_x * inv_up_len;
    up_y = up_raw_y * inv_up_len;
    up_z = up_raw_z * inv_up_len;
    // Write the three axes and the eye translation.
    nm::view::MtxFView(arg0).m00() = side_x;
    nm::view::MtxFView(arg0).m10() = side_y;
    nm::view::MtxFView(arg0).m20() = side_z;
    nm::view::MtxFView(arg0).m02() = fwd_x;
    nm::view::MtxFView(arg0).m12() = fwd_y;
    (*P<s32>(P<void>(arg0) + 0x28)) = __builtin_bit_cast(s32, lift_plain(fwd_z));
    nm::view::MtxFView(arg0).m03() = 0.0f;    nm::view::MtxFView(arg0).m13() = 0.0f;    nm::view::MtxFView(arg0).m23() = 0.0f;    nm::view::MtxFView(arg0).m21() = up_z;
    (*P<s32>(P<void>(arg0) + 4)) = __builtin_bit_cast(s32, lift_plain(up_x));
    (*P<s32>(P<void>(arg0) + 0x14)) = __builtin_bit_cast(s32, lift_plain(up_y));
    nm::view::MtxFView(arg0).m33() = 1.0f;
    nm::view::MtxFView(arg0).m30() = (f32) -((arg1 * side_x) + (arg2 * side_y) + (arg3 * side_z));
    nm::view::MtxFView(arg0).m32() = (f32) -((arg1 * fwd_x) + (arg2 * fwd_y) + (arg3 * fwd_z));
    nm::view::MtxFView(arg0).m31() = (f32) -((arg1 * up_x) + (arg2 * up_y) + (arg3 * up_z));
}

// func_800353C0 (gu_look_at)
// guLookAt: the same view matrix as impl_gu_look_at_f, built locally and converted to a
// fixed-point matrix at arg0.
void impl_gu_look_at(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4, f32 arg5, f32 arg6, f32 arg7, f32 arg8, f32 arg9) {
    f32 m[4][4];
    f32 up_raw_z;
    f32 fwd_len_sq;
    f32 side_len_sq;
    f32 up_len_sq;
    f32 up_y;
    f32 inv_fwd_len;
    f32 inv_side_len;
    f32 inv_up_len;
    f32 up_x;
    f32 up_z;
    f32 side_raw_z;
    f32 side_z;
    f32 side_raw_y;
    f32 side_y;
    f32 side_raw_x;
    f32 side_x;
    f32 dx;
    f32 fwd_x;
    f32 dy;
    f32 fwd_y;
    f32 dz;
    f32 fwd_z;
    f32 up_raw_x;
    f32 up_raw_y;
    f32 side_len;
    f32 up_len;
    f32 fwd_len;
    s32 one_hi;
    s32 one_lo;

    native::math_mtx_identity_native(m);
    // Forward, side and up vectors, each normalized.
    dx = arg4 - arg1;
    dy = arg5 - arg2;
    dz = arg6 - arg3;
    fwd_len_sq = (dx * dx) + (dy * dy) + (dz * dz);
    fwd_len = sqrtf(fwd_len_sq);
    if (fwd_len != fwd_len) {
        fwd_len = nm_arg<f32>(native::math_sqrtf(fwd_len_sq));
    }
    inv_fwd_len = (f32) (*(P<f64> )nm::addr::f64_lookat_inv_fwd_b / (f64) fwd_len);
    fwd_x = dx * inv_fwd_len;
    fwd_z = dz * inv_fwd_len;
    fwd_y = dy * inv_fwd_len;
    side_raw_x = (arg8 * fwd_z) - (arg9 * fwd_y);
    side_raw_y = (arg9 * fwd_x) - (arg7 * fwd_z);
    side_raw_z = (arg7 * fwd_y) - (arg8 * fwd_x);
    side_len_sq = (side_raw_x * side_raw_x) + (side_raw_y * side_raw_y) + (side_raw_z * side_raw_z);
    side_len = sqrtf(side_len_sq);
    if (side_len != side_len) {
        side_len = nm_arg<f32>(native::math_sqrtf(side_len_sq));
    }
    one_hi = *(P<s32> )nm::addr::f64_lookat_one_hi_b;
    one_lo = *(P<s32> )nm::addr::f64_lookat_one_lo_b;
    inv_side_len = (f32) (GLUE_F64(one_hi, one_lo) / (f64) side_len);
    side_x = side_raw_x * inv_side_len;
    side_z = side_raw_z * inv_side_len;
    side_y = side_raw_y * inv_side_len;
    up_raw_x = (fwd_y * side_z) - (fwd_z * side_y);
    up_raw_y = (fwd_z * side_x) - (fwd_x * side_z);
    up_raw_z = (fwd_x * side_y) - (fwd_y * side_x);
    up_len_sq = (up_raw_x * up_raw_x) + (up_raw_y * up_raw_y) + (up_raw_z * up_raw_z);
    up_len = sqrtf(up_len_sq);
    if (up_len != up_len) {
        up_len = nm_arg<f32>(native::math_sqrtf(up_len_sq));
    }
    inv_up_len = (f32) (GLUE_F64(one_hi, one_lo) / (f64) up_len);
    up_x = up_raw_x * inv_up_len;
    up_y = up_raw_y * inv_up_len;
    // Fill the float matrix and convert it.
    m[0][0] = side_x;
    m[1][0] = side_y;
    up_z = up_raw_z * inv_up_len;
    m[2][0] = side_z;
    m[0][2] = fwd_x;
    m[1][2] = fwd_y;
    m[2][2] = fwd_z;
    m[0][3] = 0.0f;
    m[1][3] = 0.0f;
    m[2][3] = 0.0f;
    m[0][1] = up_x;
    m[1][1] = up_y;
    m[3][3] = 1.0f;
    m[2][1] = up_z;
    m[3][0] = -((arg1 * side_x) + (arg2 * side_y) + (arg3 * side_z));
    m[3][2] = -((arg1 * fwd_x) + (arg2 * fwd_y) + (arg3 * fwd_z));
    m[3][1] = -((arg1 * up_x) + (arg2 * up_y) + (arg3 * up_z));
    native::math_mtx_f2l_native(m, P<void>(arg0));
}

// func_800DB9E8 (draw_image_in_tiles_scaled)
// Emits display-list commands for four quad vertices' screen positions and texture coordinates
// (starting at `first`) and draws them as a quad, advancing `dl`.
void emit_quad_screen_and_texture_dl(u32& dl, s32 first, s32 left, s32 top, s32 right, s32 bottom, s32 s0, s32 t0, s32 s1, s32 t1) {
    u32 g = dl;
    u32 v0 = (u32)(first * 2) & 0xFFFFu;
    u32 v1 = (u32)((first + 1) * 2) & 0xFFFFu;
    u32 v2 = (u32)((first + 2) * 2) & 0xFFFFu;
    u32 v3 = (u32)((first + 3) * 2) & 0xFFFFu;

    u32 y_top = ((u32)(top << 18)) >> 16;
    u32 y_bot = ((u32)(bottom << 18)) >> 16;
    u32 x_l = (u32)(left << 18);
    u32 x_r = (u32)(right << 18);
    u32 st_t0 = ((u32)(t0 << 21)) >> 16;
    u32 st_t1 = ((u32)(t1 << 21)) >> 16;
    u32 st_s0 = (u32)(s0 << 21);
    u32 st_s1 = (u32)(s1 << 21);

    nm::view::GfxView(g)[0].w0() = (s32)(v0 | 0x02180000u);
    nm::view::GfxView(g)[0].w1() = (s32)(y_top | x_l);
    nm::view::GfxView(g)[1].w0() = (s32)(v1 | 0x02180000u);
    nm::view::GfxView(g)[1].w1() = (s32)(y_top | x_r);
    nm::view::GfxView(g)[2].w0() = (s32)(v2 | 0x02180000u);
    nm::view::GfxView(g)[2].w1() = (s32)(y_bot | x_l);
    nm::view::GfxView(g)[3].w0() = (s32)(v3 | 0x02180000u);
    nm::view::GfxView(g)[3].w1() = (s32)(y_bot | x_r);

    nm::view::GfxView(g)[4].w0() = (s32)(v0 | 0x02140000u);
    nm::view::GfxView(g)[4].w1() = (s32)(st_t0 | st_s0);
    nm::view::GfxView(g)[5].w0() = (s32)(v1 | 0x02140000u);
    nm::view::GfxView(g)[5].w1() = (s32)(st_t0 | st_s1);
    nm::view::GfxView(g)[6].w0() = (s32)(v2 | 0x02140000u);
    nm::view::GfxView(g)[6].w1() = (s32)(st_t1 | st_s0);
    nm::view::GfxView(g)[7].w0() = (s32)(v3 | 0x02140000u);
    nm::view::GfxView(g)[7].w1() = (s32)(st_t1 | st_s1);

    u32 b0 = (v0 & 0xFFu) << 16;
    u32 b3 = v3 & 0xFFu;
    nm::view::GfxView(g)[8].w0() = (s32)(b0 | ((v1 & 0xFFu) << 8) | b3 | 0x07000000u);
    nm::view::GfxView(g)[8].w1() = (s32)(b0 | (b3 << 8) | (v2 & 0xFFu));
    dl = g + 0x48u;
}

// Draws a picture scaled to a screen rectangle as a grid of 64-texel-wide tiles (48 rows tall, or 24
// when arg2 is non-zero). arg1 is the texture, arg3/arg4 the screen position, arg5/arg6 the source
// size, arg7/arg8 the drawn size and arg9 the texture pitch. Advances dl.
void impl_draw_image_in_tiles_scaled_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9) {
    P<void> dl_cur;
    s32 tex_addr;
    s32 tex_fmt;
    s32 dst_x;
    f32 scale_y;
    f32 dst_x_f;
    f32 dst_right;
    f32 dst_bottom;
    f32 quad_y0;
    f32 quad_x0;
    f32 scale_x;
    f32 dst_y_f;
    f32 quad_y1;
    f32 quad_x1;
    f32 cur_scale_y;
    s32 cur_tex;
    s32 cur_fmt;
    s32 max_v;
    s32 max_u;
    s32 tile_y_end;
    s32 prev_v;
    s32 fmt_mode;
    s32 tile_x_end;
    s32 tile_x;
    s32 tile_y;
    s32 quad_v1;
    s32 quad_u1;
    s32 tile_h;
    s32 prev_u;
    s32 load_v1;
    s32 load_u1;
    s32 src_h;
    s32 x0_neg;
    s32 y0_neg;
    s32 x0_past;
    s32 y0_past;
    s32 empty_w;
    s32 x1_neg;
    s32 y1_neg;
    s32 x1_past;
    s32 y1_past;
    s32 empty_h;
    P<void> dl_start;
    P<void> dl_sync;

    src_h = arg6;
    tex_addr = arg1;
    tex_fmt = arg2;
    dst_x = arg3;
    dl_start = P<void>(dl);
    fmt_mode = tex_fmt;
    tile_h = 0x30;
    dl_cur = dl_start;
    scale_x = (f32) ((f64) arg7 / (f64) arg5);
    scale_y = (f32) ((f64) arg8 / (f64) src_h);
    if (fmt_mode != 0) {
        tile_h = 0x18;
    }
    tile_y = 0;
    dl_cur = dl_start + 8;
    (*P<s32>(dl_start)) = 0xDE000000;
    (*P<s32>(P<void>(dl_start) + 4)) = 0xF3748;
    if (src_h >= 0) {
        max_u = arg5 - 1;
        max_v = src_h - 1;
        // Walk the source in tiles, row by row.
        do {
            tile_x = 0;
            if (arg5 >= 0) {
                tile_y_end = tile_y + tile_h;
                prev_u = -1;
                do {
                    // Texel bounds to load and to draw for this tile, clamped to the picture.
                    prev_v = tile_y - 1;
                    load_u1 = tile_x + 0x40;
                    if (max_u < load_u1) {
                        load_u1 = max_u;
                    }
                    load_v1 = tile_y + tile_h;
                    if (max_v < load_v1) {
                        load_v1 = max_v;
                    }
                    tile_x_end = tile_x + 0x40;
                    quad_u1 = tile_x_end - 1;
                    if (max_u < quad_u1) {
                        quad_u1 = max_u;
                    }
                    quad_v1 = tile_y_end - 1;
                    if (max_v < quad_v1) {
                        quad_v1 = max_v;
                    }
                    // Screen corners of the tile, limited to the destination rectangle.
                    dst_x_f = (f32) dst_x;
                    cur_scale_y = scale_y;
                    quad_x1 = dst_x_f + ((f32) tile_x_end * scale_x);
                    quad_x0 = dst_x_f + ((f32) tile_x * scale_x);
                    dst_right = (f32) (dst_x + arg7);
                    dst_y_f = (f32) arg4;
                    quad_y0 = dst_y_f + ((f32) tile_y * cur_scale_y);
                    if (!(quad_x1 <= dst_right)) {
                        quad_x1 = dst_right;
                        cur_scale_y = scale_y;
                    }
                    quad_y1 = dst_y_f + ((f32) tile_y_end * cur_scale_y);
                    dst_bottom = (f32) (arg4 + arg8);
                    if (!(quad_y1 <= dst_bottom)) {
                        quad_y1 = dst_bottom;
                    }
                    // Skip tiles that are entirely off the 480x240 screen or have no area; otherwise load and draw.
                    x0_neg = 1;
                    if (!(quad_x0 < 0.0f)) {
                        x0_neg = 0;
                    }
                    x1_neg = 1;
                    if (!(quad_x1 < 0.0f)) {
                        x1_neg = 0;
                    }
                    if (!(x0_neg & x1_neg)) {
                        y0_neg = 1;
                        if (!(quad_y0 < 0.0f)) {
                            y0_neg = 0;
                        }
                        y1_neg = 1;
                        if (!(quad_y1 < 0.0f)) {
                            y1_neg = 0;
                        }
                        if (!(y0_neg & y1_neg)) {
                            x0_past = 1;
                            if (!(quad_x0 >= 480.0f)) {
                                x0_past = 0;
                            }
                            x1_past = 1;
                            if (!(quad_x1 >= 480.0f)) {
                                x1_past = 0;
                            }
                            if (!(x0_past & x1_past)) {
                                y0_past = 1;
                                if (!(quad_y0 >= 240.0f)) {
                                    y0_past = 0;
                                }
                                y1_past = 1;
                                if (!(quad_y1 >= 240.0f)) {
                                    y1_past = 0;
                                }
                                if (!(y0_past & y1_past)) {
                                    empty_w = 1;
                                    if (quad_x0 != quad_x1) {
                                        empty_w = 0;
                                    }
                                    empty_h = 1;
                                    if (quad_y0 != quad_y1) {
                                        empty_h = 0;
                                    }
                                    if ((empty_w | empty_h) == 0) {
                                        cur_tex = tex_addr;
                                        dl_sync = dl_cur;
                                        cur_fmt = tex_fmt;
                                        dl_cur = dl_sync + 8;
                                        (*P<s32>(dl_sync)) = 0xE7000000;
                                        (*P<s32>(P<void>(dl_sync) + 4)) = 0;
                                        u32 dl_cur_u32 = dl_cur.a;
                                        native::gcf_load_texture_tile_dl(dl_cur_u32, cur_tex, cur_fmt, arg9, static_cast<s32>(prev_u & ((s32) ~prev_u >> 0x1F)), static_cast<s32>(prev_v & ((s32) ~prev_v >> 0x1F)), load_u1, load_v1);
                                        emit_quad_screen_and_texture_dl(dl_cur_u32, 0, LIFT_TRUNC_W_S(quad_x0), LIFT_TRUNC_W_S(quad_y0), LIFT_TRUNC_W_S(quad_x1), LIFT_TRUNC_W_S(quad_y1), tile_x, tile_y, quad_u1, quad_v1);
                                        dl_cur = P<void>(dl_cur_u32);
                                    }
                                }
                            }
                        }
                    }
                    tile_x += 0x40;
                    prev_u = tile_x - 1;
                } while (arg5 >= tile_x);
            }
            tile_y += tile_h;
        } while (src_h >= tile_y);
    }
    dl = dl_cur.a;
}

void impl_draw_image_in_tiles_scaled(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9) {
    u32 dl = *P<u32>(arg0.a);
    impl_draw_image_in_tiles_scaled_dl(dl, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
    *arg0 = P<void>(dl);
}

// func_800DCD28 (draw_text_texture_stretched)
// Draws a text texture centred at (arg2, arg3) with reveal level arg7 (0-255): the texture is cropped
// horizontally, or from the bottom when flag 0x200 is set. Flag 0x10 doubles the size, style bit 0x8000
// widens by 1.5, and very wide text is fitted to 405 pixels. Advances *arg0.
void impl_draw_text_texture_stretched_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9) {
    s32 scaled_crop_h_num;
    s32 scaled_crop_w_num;
    s32 scaled_h_num;
    s32 draw_h;
    s32 draw_w;
    s32 crop_src_w;
    s32 crop_dst_h;
    s32 crop_src_h;
    s32 crop_dst_w;
    s32 center_y;
    s32 is_vertical_reveal;

    center_y = arg3;
    // Work out the full drawn size.
    if (arg8 & 0x8000) {
        draw_w = (s32) (arg6 * 0x1E0) / 320;
    } else {
        draw_w = arg6;
    }
    draw_h = arg5 * 2;
    if (arg9 & 0x10) {
        draw_w *= 2;
    } else {
        draw_h = arg5;
    }
    is_vertical_reveal = arg9 & 0x200;
    if (draw_w >= 0x196) {
        scaled_h_num = draw_h * 0x195;
        LIFT_DIV_CHECK(scaled_h_num, draw_w);
        draw_h = LIFT_DIV(scaled_h_num, draw_w);
        draw_w = 0x195;
        is_vertical_reveal = arg9 & 0x200;
    }
    // Crop the source and destination by the reveal level, then draw if anything is left.
    if (is_vertical_reveal != 0) {
        crop_src_h = (s32) (arg5 * arg7) / 255;
        scaled_crop_h_num = draw_h * crop_src_h;
        LIFT_DIV_CHECK(scaled_crop_h_num, arg5);
        crop_dst_h = LIFT_DIV(scaled_crop_h_num, arg5);
        crop_src_w = arg4;
        crop_dst_w = draw_w;
        center_y += draw_h - crop_dst_h;
    } else {
        crop_src_w = (s32) (arg4 * arg7) / 255;
        scaled_crop_w_num = draw_w * crop_src_w;
        crop_src_h = arg5;
        crop_dst_h = draw_h;
        LIFT_DIV_CHECK(scaled_crop_w_num, arg4);
        crop_dst_w = LIFT_DIV(scaled_crop_w_num, arg4);
    }
    if ((((crop_src_w == 0) | (crop_src_h == 0)) == 0) && (((crop_dst_w == 0) | (crop_dst_h == 0)) == 0)) {
        impl_draw_image_in_tiles_scaled_dl(dl, arg1, 0, arg2 - (draw_w / 2), center_y - ((s32) (draw_h + ((u32) draw_h >> 0x1F)) >> 1), crop_src_w, crop_src_h, crop_dst_w, crop_dst_h, arg4);
    }
}

void impl_draw_text_texture_stretched(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9) {
    u32 dl = static_cast<u32>(*arg0);
    impl_draw_text_texture_stretched_dl(dl, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
    *arg0 = static_cast<s32>(dl);
}

// func_800DD5F4 (draw_count_out_digit)
// Animates one count-out digit and its glow on the HUD. The digit colour depends on how far the
// count has got (10-count or 20-count); over the timer arg2 the glow fades in, the digit holds and
// fades out, and both are hidden at the end. Returns 1 once the digit is finished or hidden, else 0.
s32 impl_draw_count_out_digit(P<void> arg0, f32 arg1, s32 arg2, s32 arg3) {
    nm::HudSpriteData sprite{};
    f32 glow_alpha_f;
    f32 main_alpha_f;
    f64 fade_out_rate_d;
    P<s32> glow_flags;
    s32 count20_s16;
    s32 count10_s16;
    s32 fade_in_step;
    s32 timer;
    s32 glow_obj;
    s32 glow_part;
    s32 main_part;
    s32 count20;
    s32 count10;
    s32 count20_shifted;
    s32 is_mid_tier;
    s32 count10_shifted;
    s32 main_alpha_i;
    s32 target_r;
    s32 target_b;
    s32 target_g;
    u32 fade_out_rate;
    u32 hold_frames;
    P<void> main_obj;
    P<void> main_flags;
    P<void> main_obj_cur;

    // Target colour and hold time from the count: later counts turn yellow, then red, and hold longer.
    target_r = 0;
    target_g = 0xFF;
    target_b = 0xAF;
    main_obj = (*P<P<void>>(arg0));
    glow_obj = (nm::view::EffectSegmentLinkView(arg0).next());
    main_part = (nm::view::EffectSegmentLinkView(arg0).prev());
    glow_part = (nm::view::EffectSegmentLinkView(arg0).parent());
    if (nm::count_out_kind() == 2) {
        count20 = (s32) (s16) arg3;
        if (count20 >= 0x13) {
            target_r = 0xFF;
            target_g = 0;
            target_b = 0;
        } else if (count20 >= 0x10) {
            target_r = 0xFF;
            target_b = 0;
        }
        count20_shifted = arg3 << 0x10;
        count20_s16 = count20_shifted >> 0x10;
        hold_frames = 0x1C;
        if (((count20_s16 < 0xF) | (count20_s16 == 0x14)) == 0) {
            hold_frames = 0x58;
            is_mid_tier = count20_s16 < 0x12;
            if (is_mid_tier != 0) {
                hold_frames = 0x3A;
            }
        }
    } else {
        count10 = (s32) (s16) arg3;
        if (count10 >= 9) {
            target_r = 0xFF;
            target_g = 0;
            target_b = 0;
        } else if (count10 >= 6) {
            target_r = 0xFF;
            target_b = 0;
        }
        count10_shifted = arg3 << 0x10;
        count10_s16 = count10_shifted >> 0x10;
        hold_frames = 0x1C;
        if (((count10_s16 < 5) | (count10_s16 == 0xA)) == 0) {
            hold_frames = 0x58;
            is_mid_tier = count10_s16 < 8;
            if (is_mid_tier != 0) {
                hold_frames = 0x3A;
            }
        }
    }
    // Still visible: place both quads for the current stage of the animation.
    if (!((*P<s32>((*P<P<s32>>(P<void>(main_obj) + 0x14)))) & 0x80)) {
        sprite.x = (s16) LIFT_TRUNC_W_S((arg1 - 160.0f));
        timer = (s32) (s16) arg2;
        sprite.y = (s16) LIFT_TRUNC_W_S(16.0f);
        sprite.anchor_y = 0.0f;
        sprite.red = 0xFFu;
        sprite.green = 0xFFu;
        sprite.blue = 0xFFu;
        sprite.alpha = 0xFFu;
        sprite.anchor_x = 0.5f;
        sprite.scale_x = 1.5f;
        sprite.scale_y = 1.5f;
        // First frames: digit invisible, glow at full strength.
        if (timer < 3) {
            sprite.alpha = 0u;
            native::maf_place_hud_quad_points_native(main_obj, P<void>(main_part), sprite);
            sprite.alpha = 0xFFu;
            native::maf_place_hud_quad_points_native(P<void>(glow_obj), P<void>(glow_part), sprite);
            return 0;
        }
        // Fade-in: the glow fades out while its colour moves from white to the target colour.
        if (timer < 0x1E) {
            native::maf_place_hud_quad_points_native(main_obj, P<void>(main_part), sprite);
            fade_in_step = timer - 3;
            glow_alpha_f = 255.0f - ((f32) fade_in_step * 9.0f);
            sprite.red = static_cast<u8>(~(((s32) (0xFF - target_r) / 24) * fade_in_step));
            sprite.green = static_cast<u8>(~(((s32) (0xFF - target_g) / 24) * fade_in_step));
            sprite.blue = static_cast<u8>(~(((s32) (0xFF - target_b) / 24) * fade_in_step));
            if (!(glow_alpha_f >= 2.1474836e9f)) {
                sprite.alpha = static_cast<u8>(LIFT_TRUNC_W_S(glow_alpha_f));
            } else {
                sprite.alpha = static_cast<u8>(LIFT_TRUNC_W_S((glow_alpha_f - 2.1474836e9f)) | 0x80000000);
            }
            native::maf_place_hud_quad_points_native(P<void>(glow_obj), P<void>(glow_part), sprite);
            return 0;
        }
        // Hold: the digit fades out over the hold time.
        if (timer < (s32) (hold_frames + 0x1E)) {
            fade_out_rate = LIFT_DIVU(0xFFU, hold_frames);
            LIFT_DIVU_CHECK(hold_frames);
            fade_out_rate_d = (f64) (s32) fade_out_rate;
            if ((s32) fade_out_rate < 0) {
                fade_out_rate_d += *(P<f64> )nm::addr::f64_count_out_fade_step;
            }
            main_alpha_f = 255.0f - ((f32) (timer - 0x1E) * (f32) fade_out_rate_d);
            if (main_alpha_f >= 2.1474836e9f) {
                main_alpha_i = LIFT_TRUNC_W_S((main_alpha_f - 2.1474836e9f)) | 0x80000000;
            } else {
                main_alpha_i = LIFT_TRUNC_W_S(main_alpha_f);
            }
            main_obj_cur = main_obj;
            sprite.alpha = static_cast<u8>(main_alpha_i);
            native::maf_place_hud_quad_points_native(main_obj_cur, P<void>(main_part), sprite);
            sprite.red = static_cast<u8>(target_r);
            sprite.green = static_cast<u8>(target_g);
            sprite.blue = static_cast<u8>(target_b);
            sprite.alpha = 0u;
            native::maf_place_hud_quad_points_native(P<void>(glow_obj), P<void>(glow_part), sprite);
            return 0;
        }
        // Finished: hide both quads.
        sprite.alpha = 0u;
        native::maf_place_hud_quad_points_native(main_obj, P<void>(main_part), sprite);
        sprite.red = static_cast<u8>(target_r);
        sprite.green = static_cast<u8>(target_g);
        sprite.blue = static_cast<u8>(target_b);
        native::maf_place_hud_quad_points_native(P<void>(glow_obj), P<void>(glow_part), sprite);
        main_flags = (*P<P<void>>(P<void>(main_obj) + 0x14));
        (*P<s32>(main_flags)) = (s32) ((*P<s32>(main_flags)) | 0x80);
        glow_flags = (*P<P<s32>>(P<void>(glow_obj) + 0x14));
        *glow_flags |= 0x80;
        
        return 1;
    }
    return 1;
}

// func_800DDCE8 (format_price)
// Formats a price into arg0: an optional prefix string, up to five digits without leading zeros and
// with a comma after the third digit position, then the suffix string.
void impl_format_price(s32 arg0, s32 arg1, s32 arg2) {
    s32 digit;
    s32 end_ptr;
    s32 out_ptr;
    s32 digit_idx;
    s32 place_value;
    s32 remaining;
    s32 started;

    out_ptr = arg0;
    remaining = arg1;
    place_value = 0x2710;
    started = 0;
    if (arg2 != 0) {
        out_ptr = nm_arg<s32>(native::str_copy(out_ptr, nm::addr::price_fmt_prefix_str));
    }
    digit_idx = 0;
    do {
        digit = LIFT_DIV(remaining, place_value);
        LIFT_DIV_CHECK(remaining, place_value);
        if (digit != 0) {
            (*P<s8>(out_ptr)) = (s8) (digit + 0x30);
            out_ptr += 1;
            started = 1;
        } else if (started != 0) {
            (*P<s8>(out_ptr)) = 0x30;
            out_ptr += 1;
        }
        if ((digit_idx == 2) && (started != 0)) {
            (*P<s8>(out_ptr)) = 0x2C;
            out_ptr += 1;
        }
        digit_idx += 1;
        LIFT_DIV_CHECK(remaining, place_value);
        remaining = LIFT_REM(remaining, place_value);
        place_value = place_value / 10;
    } while (digit_idx < 5);
    end_ptr = nm_arg<s32>(native::str_copy(out_ptr, nm::addr::price_fmt_suffix_str));
}

// Host output mirror of agm_step_picture_script_track (6-byte PictureScriptOut record).
struct PictureScriptTrackOut {
    s16 x = 0;
    u8 y = 0;
    s8 angle = 0;
    u8 fade = 0;
};

static void step_picture_script_track_host(PictureScriptTrackOut& out, P<void> entry, P<void> cursor) {
    u32 cur = cursor.a;
    u32 key = nm::view::PairWordView(entry.a).second_u() + static_cast<u32>(nm::view::PictureScriptKeyView(cur).param_23() * 6);
    s32 dur = nm::view::PictureScriptKeyView(key).duration();
    if (dur == 0) {
        out.x = nm::view::PictureScriptKeyView(key).value();
        out.y = nm::view::PictureScriptKeyView(key).param_2();
        out.angle = nm::view::PictureScriptKeyView(key).param_3();
        out.fade = nm::view::PictureScriptKeyView(key).param_4();
        return;
    }
    s32 v0 = nm::view::PictureScriptKeyView(key).value();
    s32 t = nm::view::PictureScriptKeyView(cur).value();
    out.x = static_cast<s16>(v0 + LIFT_DIV((nm::view::PictureScriptKeyView(key).next_value() - v0) * t, dur));
    s32 v2 = nm::view::PictureScriptKeyView(key).param_2();
    out.y = static_cast<u8>(static_cast<s8>(v2 + LIFT_DIV((nm::view::PictureScriptKeyView(key).next_param_2() - v2) * nm::view::PictureScriptKeyView(cur).value(), static_cast<s32>(nm::view::PictureScriptKeyView(key).duration()))));
    s32 v3 = nm::view::PictureScriptKeyView(key).param_3();
    out.angle = static_cast<s8>(v3 + LIFT_DIV((nm::view::PictureScriptKeyView(key).next_param_3() - v3) * nm::view::PictureScriptKeyView(cur).value(), static_cast<s32>(nm::view::PictureScriptKeyView(key).duration())));
    s32 v4 = nm::view::PictureScriptKeyView(key).param_4();
    out.fade = static_cast<u8>(static_cast<s8>(v4 + LIFT_DIV((nm::view::PictureScriptKeyView(key).next_param_4() - v4) * nm::view::PictureScriptKeyView(cur).value(), static_cast<s32>(nm::view::PictureScriptKeyView(key).duration()))));
    s16 next_t = static_cast<s16>(static_cast<u16>(nm::view::PictureScriptKeyView(cur).value()) + 1);
    nm::view::PictureScriptKeyView(cur).value() = next_t;
    if (static_cast<s32>(next_t) >= static_cast<s32>(nm::view::PictureScriptKeyView(key).duration())) {
        u16 step_idx = nm::view::PictureScriptKeyView(cur).param_23_u();
        nm::view::PictureScriptKeyView(cur).value() = 0;
        nm::view::PictureScriptKeyView(cur).param_23() = static_cast<s16>(step_idx + 1);
    }
}

// func_800F0748 (draw_picture_script)
// Plays the current picture script: a list of up to four picture tracks, each stepped along its
// path and drawn as a rotated, fading picture (a text picture or a frame of a looping picture).
// The track state is reset whenever the script changes. Advances *arg0.
void impl_draw_picture_script(P<P<s32>> arg0) {
    PictureScriptTrackOut track{};
    s32 tex_addr = 0;
    s32 pal_addr = 0;
    P<s32> dl_cur;
    s32 script_id;
    s32 cur_frame;
    s32 cur_scene_frame;
    s32 prev_script_id;
    s32 loop_frame;
    P<s32> dl_final;
    P<s32> dl_init;
    P<s32> dl_pal;
    s32 cur_pal;
    s32 reveal_w_num;
    s32 loop_limit;
    s32 reveal_frames;
    s32 scaled_w_num;
    s32 draw_w;
    s32 track_cursor;
    s32 pic_info;
    s32 state_off;
    P<u16> entry_ptr;
    P<u16> flags_ptr;
    u32 first_pic_id;
    s32 pic_w;
    u32 entry_flags;
    u32 entry_flags_post;
    u32 fade_val;
    P<void> track_state;

    // New script (or first frame): reset the frame counter and the four track states.
    script_id = nm::picture_script_now();
    prev_script_id = *(P<s16> )nm::addr::scene_overlay_flag;
    dl_cur = *arg0;
    if ((script_id != prev_script_id) || (nm::scene_frame_count() == 0)) {
        track_state = (P<void> )nm::addr::intro_track_state;
        state_off = 0;
        *(P<s16> )nm::addr::scene_overlay_flag = script_id;
        nm::scene_frame_count() = 0;
        do {
            (*P<s16>(P<void>(track_state) + 2)) = 0;
            (*P<s16>(P<void>(nm::addr::intro_track_state + static_cast<u32>(state_off)))) = 0;
            state_off += 4;
            track_state += 4;
        } while (state_off < 0x10);
    }
    // Non-WWF championship match intro (WCW / VPW): replace WWF's spinning WWF logo & WWF title banners
    // with authentic promotion emblem, imported championship belt icon, and championship title text.
    if (native::belts_active_is_non_wwf() && script_id >= 0 && script_id <= 6) {
        const s32 fc = nm::scene_frame_count();
        s32 alpha = 0xFF;
        if (fc < 14) alpha = (fc * 0xFF) / 14;
        else if (fc > 135) alpha = (fc >= 160) ? 0 : ((160 - fc) * 0xFF) / 25;
        if (alpha > 0) {
            u32 g = dl_cur.a;
            nm::view::GfxView(g)[0].w0() = (s32)0xDE000000u;
            nm::view::GfxView(g)[0].w1() = 0x000F37B0;
            nm::view::GfxView(g)[1].w0() = (s32)0xFA000000u;
            nm::view::GfxView(g)[1].w1() = alpha & 0xFF;
            g += 0x10u;
            *arg0 = P<s32>(g);

            const u16 logo_fid = native::belts_active_logo_file_id();
            const u16 icon_fid = native::belts_active_icon_file_id();
            const u16 banner_fid = native::belts_active_banner_file_id();
            const s32 pop = (fc < 14) ? (0xA0 + (fc * 0x60) / 14) : 0x100;
            if (logo_fid != 0u) {
                native::gam_draw_menu_picture_at(P<P<void>>(arg0.a), static_cast<s32>(logo_fid), 0x0F0, 0x3A, pop, 0xC00);
            }
            if (icon_fid != 0u) {
                native::gam_draw_menu_picture_at(P<P<void>>(arg0.a), static_cast<s32>(icon_fid), 0x0F0, 0x7A, (pop * 5) / 4, 0xC00);
            }
            if (banner_fid != 0u) {
                native::gam_draw_menu_picture_at(P<P<void>>(arg0.a), static_cast<s32>(banner_fid), 0x0F0, 0xAA, (pop * 5) / 4, 0xC00);
            }
            g = static_cast<P<s32>>(*arg0).a;
            nm::view::GfxView(g)[0].w0() = (s32)0xDE000000u;
            nm::view::GfxView(g)[0].w1() = 0x000F37B0;
            nm::view::GfxView(g)[1].w0() = (s32)0xFA000000u;
            nm::view::GfxView(g)[1].w1() = alpha & 0xFF;
            g += 0x10u;
            native::ssd_draw_text_centred_scaled_dl(
                g, native::belts_active_title_rdram(false), 0x0F0,
                banner_fid != 0u ? 0xCE : 0xAE, alpha, 0xC30, 0x190, 0x14);
            native::ssd_draw_text_centred_scaled_dl(
                g, native::belts_active_subtitle_rdram(), 0x0F0,
                banner_fid != 0u ? 0xE2 : 0xC8, alpha, 0x430, 0x160, 0x0E);
            *arg0 = P<s32>(g);
        }
        return;
    }

    // Common setup, then one pass per script entry until the terminating zero.
    dl_init = dl_cur;
    entry_ptr = (*P<P<u16>>(P<void>(nm::addr::picture_script_tables + static_cast<u32>((nm::picture_script_now() * 4)))));
    (*P<s32>(dl_init)) = 0xFA000000;
    (nm::view::GfxView(dl_init).w1()) = 0xFF;
    (nm::view::GfxView(dl_init)[1].w0()) = 0xFB000000;
    (nm::view::GfxView(dl_init)[1].w1()) = 0;
    (nm::view::GfxView(dl_init)[2].w0()) = 0xE3000C00;
    (nm::view::GfxView(dl_init)[2].w1()) = 0x80000;
    first_pic_id = *entry_ptr;
    track_cursor = nm::addr::intro_track_state;
    dl_cur = dl_init + 8;
    dl_cur = dl_init + 0x10;
    dl_cur = dl_init + 0x18;
    if (first_pic_id != 0) {
        flags_ptr = entry_ptr + 2;
        do {
            // Step the track, then fetch its picture: a looping picture frame (flags 0x300) or a text picture.
            step_picture_script_track_host(track, entry_ptr, P<void>(static_cast<u32>(track_cursor)));
            entry_flags = *flags_ptr;
            if (entry_flags & 0x300) {
                loop_limit = entry_flags & 0xFF;
                if (entry_flags & 0x100) {
                    loop_frame = nm::scene_frame_count();
                } else {
                    cur_frame = nm::scene_frame_count();
                    if (loop_limit < cur_frame) {
                        loop_frame = 0;
                    } else {
                        loop_frame = cur_frame - (loop_limit - 0x3C);
                    }
                }
                native::tfs_menu_text_picture(((loop_frame + 1) % 60) + 0x193, 0);
                const nm::PictureData d = native::menu_text_picture_data_native((loop_frame % 60) + 0x193);
                pic_info = d.picture;
                if (d.picture != 0) {
                    tex_addr = d.pixels;
                    pal_addr = d.palette;
                }
            } else {
                const nm::PictureData d = native::menu_text_picture_data_native((s32) *entry_ptr);
                pic_info = d.picture;
                if (d.picture != 0) {
                    tex_addr = d.pixels;
                    pal_addr = d.palette;
                }
            }
            // Visible entry: load its palette, size it by the fade value (and by the reveal time when flag
            // 0x400 is set) and draw it rotated.
            if ((pic_info != 0) && (track.fade < 0xFFU)) {
                dl_pal = dl_cur;
                cur_pal = pal_addr;
                nm::view::GfxView(dl_pal)[0].w0() = 0xDE000000;
                nm::view::GfxView(dl_pal)[0].w1() = 0xF3780;
                nm::view::GfxView(dl_pal)[1].w0() = 0xFD100000;
                nm::view::GfxView(dl_pal)[2].w0() = 0xE8000000;
                nm::view::GfxView(dl_pal)[3].w1() = 0x07000000;
                nm::view::GfxView(dl_pal)[4].w0() = 0xE6000000;
                nm::view::GfxView(dl_pal)[5].w0() = 0xF0000000;
                nm::view::GfxView(dl_pal)[1].w1() = (s32) (cur_pal - 0x80000000);
                nm::view::GfxView(dl_pal)[2].w1() = 0;
                nm::view::GfxView(dl_pal)[3].w0() = 0xF5000100;
                nm::view::GfxView(dl_pal)[4].w1() = 0;
                nm::view::GfxView(dl_pal)[5].w1() = 0x0703C000;
                nm::view::GfxView(dl_pal)[6].w0() = 0xE7000000;
                nm::view::GfxView(dl_pal)[6].w1() = 0;
                pic_w = (nm::view::PictureFileView(pic_info).width());
                fade_val = track.fade;
                dl_cur = dl_pal + 8;
                dl_cur = dl_pal + 0x10;
                scaled_w_num = pic_w * (0x100 - fade_val);
                dl_cur = dl_pal + 0x18;
                dl_cur = dl_pal + 0x20;
                dl_cur = dl_pal + 0x28;
                dl_cur = dl_pal + 0x30;
                dl_cur = dl_pal + 0x38;
                if (scaled_w_num < 0) {
                    scaled_w_num += 0x7F;
                }
                entry_flags_post = *flags_ptr;
                draw_w = scaled_w_num >> 7;
                if (entry_flags_post & 0x400) {
                    cur_scene_frame = nm::scene_frame_count();
                    reveal_frames = entry_flags_post & 0xFF;
                    if (cur_scene_frame < reveal_frames) {
                        reveal_w_num = draw_w * cur_scene_frame;
                        LIFT_DIV_CHECK(reveal_w_num, reveal_frames);
                        draw_w = LIFT_DIV(reveal_w_num, reveal_frames);
                    }
                }
                if (track.angle == 0) {
                    draw_w = (s32) (draw_w * 0x1E0) / 320;
                }
                *arg0 = dl_cur;
                native::cfg_draw_image_in_tiles_rotated(P<P<void>>(arg0.a), tex_addr, 0, (s32) track.x, (s32) track.y, (s32) (nm::view::PictureFileView(pic_info).width()), (s32) (nm::view::PictureFileView(pic_info).height()), draw_w, static_cast<u32>(((s32) ((nm::view::PictureFileView(pic_info).height()) * (0x100 - track.fade)) / 128) + 1), (s32) (nm::view::PictureFileView(pic_info).width()), static_cast<s32>(track.angle * 0xA));
                dl_cur = *arg0;
            }
            entry_ptr += 8;
            track_cursor += 4;
            flags_ptr += 8;
        } while (*entry_ptr != 0);
    }
    dl_final = dl_cur;
    *arg0 = dl_final;
}

// func_80107AD0 (draw_text_picture_fitted)
// Draws a text picture centred on (arg2, arg3), arg5 pixels tall, with its width fitted to the
// column width arg4 (stretched by 1.5 for the wide screen). Advances *arg0.
void impl_draw_text_picture_fitted(P<s32> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4, u32 arg5) {
    s32 pic_w;
    s32 fitted_w_num;
    s32 draw_w;
    u32 h_sign;

    pic_w = (nm::view::TextTextureView(arg1).width());
    if (pic_w < arg4) {
        fitted_w_num = ((s32) (arg4 * 0x1E0) / 320) * pic_w;
        LIFT_DIV_CHECK(fitted_w_num, arg4);
        draw_w = LIFT_DIV(fitted_w_num, arg4);
    } else {
        draw_w = (s32) (arg4 * 0x1E0) / 320;
    }
    h_sign = arg5 >> 0x1F;
    impl_draw_image_in_tiles_scaled(P<P<void>>(arg0.a), (nm::view::TextTextureView(arg1).picture_i()), 0, arg2 - ((s32) (draw_w + ((u32) draw_w >> 0x1F)) >> 1), arg3 - ((s32) (arg5 + h_sign) >> 1), (s32) (nm::view::TextTextureView(arg1).width()), (s32) (nm::view::TextTextureView(arg1).height()), draw_w, (s32) arg5, (s32) (nm::view::TextTextureView(arg1).pitch()));
}

// func_801113B4 (draw_intro_feature_picture)
// Intro: preloads the five feature pictures, then draws one of them (picked by arg1 modulo 5) half
// transparent as a quad that widens with arg2. Calls with arg2 of 0x1000 or more return right after
// the preload, because the loop count tested there is always odd.
void impl_draw_intro_feature_picture(P<P<void>> arg0, s32 arg1, s32 arg2) {
    P<void> dl_cur;
    s32 y_top_bits;
    s32 y_bot_bits;
    s32 load_ret;
    s32 tex_loaded;
    s32 half_offset;
    s32 pic_idx;
    s32 slot_idx;
    P<u16> pic_id_ptr;
    u32 pic_id;
    u32 x_left_bits;
    u32 x_right_bits;
    P<void> dl_start;
    P<void> dl_quad;
    P<void> dl_final;
    P<void> dl_opaque;
    P<void> dl_translucent;

    dl_start = *arg0;
    slot_idx = 0;
    pic_id_ptr = (P<u16> )nm::addr::ui_picture_file_table;
    dl_cur = dl_start;
    // Preload all five pictures.
    do {
        pic_id = *pic_id_ptr;
        pic_id_ptr += 2;
        slot_idx += 1;
        load_ret = nm_arg<s32>(native::files_ovlb_pic_load((s32) pic_id));
    } while (slot_idx < 5);
    if (arg2 >= 0x1000) {
        if (slot_idx & 1) {
            return;
        }
        dl_opaque = dl_cur;
        pic_idx = (((u32) arg2 >> 0xC) & 7) - 1;
        dl_cur = dl_opaque + 8;
        (*P<s32>(dl_opaque)) = 0xFA000000;
        (*P<s32>(P<void>(dl_opaque) + 4)) = 0xFF;
    } else {
        dl_translucent = dl_cur;
        dl_cur = dl_translucent + 8;
        (*P<s32>(dl_translucent)) = 0xFA000000;
        (*P<s32>(P<void>(dl_translucent) + 4)) = 0x80;
        pic_idx = arg1 % 5;
    }
    half_offset = arg2 / 2;
    *arg0 = dl_cur;
    tex_loaded = native::htm_load_picture_file_texture(arg0, (s32) (*P<u16>(P<void>(nm::addr::ui_picture_file_table + static_cast<u32>((pic_idx * 2))))));
    dl_cur = *arg0;
    // Texture loaded: emit the quad's four vertex positions and texture coordinates in place, then the triangles.
    if (tex_loaded != 0) {
        dl_quad = dl_cur;
        dl_cur = dl_quad + 8;
        nm::view::GfxView(dl_quad)[0].w1() = 0x112CFE7F;
        nm::view::GfxView(dl_quad)[0].w0() = 0xFC5196A3;
        dl_cur = dl_quad + 0x10;
        nm::view::GfxView(dl_quad)[1].w1() = 0xF3780;
        nm::view::GfxView(dl_quad)[1].w0() = 0xDE000000;
        dl_cur = dl_quad + 0x18;
        nm::view::GfxView(dl_quad)[2].w1() = 0xF3748;
        nm::view::GfxView(dl_quad)[2].w0() = 0xDE000000;
        dl_cur = dl_quad + 0x20;
        x_left_bits = (u32) ((0xA0 - half_offset) << 0x12) >> 0x10;
        y_top_bits = (arg2 + 8) << 0x12;
        nm::view::GfxView(dl_quad)[3].w0() = 0x02180000;
        nm::view::GfxView(dl_quad)[3].w1() = (s32) (x_left_bits | y_top_bits);
        dl_cur = dl_quad + 0x28;
        nm::view::GfxView(dl_quad)[4].w0() = 0x02180002;
        y_bot_bits = (arg2 + 0x68) << 0x12;
        nm::view::GfxView(dl_quad)[4].w1() = (s32) (x_left_bits | y_bot_bits);
        x_right_bits = (u32) ((half_offset + 0xA0) << 0x12) >> 0x10;
        dl_cur = dl_quad + 0x30;
        nm::view::GfxView(dl_quad)[5].w0() = 0x02180004;
        nm::view::GfxView(dl_quad)[5].w1() = (s32) (x_right_bits | y_top_bits);
        dl_cur = dl_quad + 0x38;
        nm::view::GfxView(dl_quad)[6].w0() = 0x02180006;
        nm::view::GfxView(dl_quad)[6].w1() = (s32) (x_right_bits | y_bot_bits);
        dl_cur = dl_quad + 0x40;
        nm::view::GfxView(dl_quad)[7].w0() = 0x02140000;
        nm::view::GfxView(dl_quad)[7].w1() = 0;
        dl_cur = dl_quad + 0x48;
        nm::view::GfxView(dl_quad)[8].w1() = 0x08000000;
        nm::view::GfxView(dl_quad)[8].w0() = 0x02140002;
        dl_cur = dl_quad + 0x50;
        nm::view::GfxView(dl_quad)[9].w1() = 0x800;
        nm::view::GfxView(dl_quad)[9].w0() = 0x02140004;
        dl_cur = dl_quad + 0x58;
        nm::view::GfxView(dl_quad)[10].w0() = 0x02140006;
        nm::view::GfxView(dl_quad)[10].w1() = 0x08000800;
        dl_cur = dl_quad + 0x60;
        nm::view::GfxView(dl_quad)[11].w0() = 0x07000206;
        nm::view::GfxView(dl_quad)[11].w1() = 0x604;
    }
    dl_final = dl_cur;
    *arg0 = dl_final;
}

// func_80112B40 (draw_intro_picture_echo)
// Intro: draws a layer's picture as five fading "echo" copies that grow along one axis; the
// layer's loop frame gives the echo step and the axis (bit 0x4000).
void impl_draw_intro_picture_echo(P<P<void>> arg0, P<void> arg1) {
    P<void> dl_cur;
    s32 pic_ret;
    s32 echo_step;
    s32 pic_data;
    s32 echo_dx_num;
    s32 echo_dy_num;
    s32 dxt_num;
    s32 echo_delta;
    s32 echo_idx;
    s32 scale_x;
    s32 scale_y;
    s32 color_r;
    s32 color_g;
    s32 color_b;
    s32 dxt;
    s32 echo_sx_num;
    s32 echo_sy_num;
    s32 texels_m1;
    s32 base_scale_y_num;
    s32 base_scale_x_num;
    s32 pic_id;
    s32 tex_w;
    s32 tile_tex_w;
    s32 loop_flags;
    s32 pic_flags;
    s32 loop_frame_raw;
    u32 row_qwords;
    P<void> dl_tile;
    P<void> dl_final;
    P<void> pic_desc;
    P<void> dl_load_blk;
    P<void> pic_desc_tile;
    P<void> dl_setup;
    P<void> dl_prim;
    P<void> dl_end;

    scale_x = 0;
    scale_y = 0;
    pic_id = (*P<u16>(P<void>(nm::view::IntroLayerView(arg1).picture())));
    dl_cur = *arg0;
    pic_ret = native::files_ovlb_pic_load((s32) pic_id);
    pic_data = pic_ret;
    // Tint from the picture's colour flags, then the common render setup and texture load.
    if (pic_data != 0) {
        pic_flags = (nm::view::PictureFileView(nm::view::IntroLayerView(arg1).picture()).colour_count());
        color_b = 0;
        if (pic_flags & 0x2000) {
            color_g = 0;
            color_r = 0;
        } else {
            color_r = 0xFF;
            if (pic_flags & 0x4000) {
                color_b = 0;
                color_g = 0;
            } else {
                color_b = 0xFF;
                color_g = 0xFF;
            }
        }
        dl_setup = dl_cur;
        nm::view::GfxView(dl_setup)[0].w1() = 0xF36C8;
        nm::view::GfxView(dl_setup)[1].w1() = 0xF3780;
        nm::view::GfxView(dl_setup)[2].w1() = 0xF3748;
        nm::view::GfxView(dl_setup)[3].w1() = 0x131398;
        nm::view::GfxView(dl_setup)[4].w1() = 0x12E2A8;
        nm::view::GfxView(dl_setup)[5].w0() = 0xFB000000;
        nm::view::GfxView(dl_setup)[0].w0() = 0xDE000000;
        nm::view::GfxView(dl_setup)[1].w0() = 0xDE000000;
        nm::view::GfxView(dl_setup)[2].w0() = 0xDE000000;
        nm::view::GfxView(dl_setup)[3].w0() = 0xDE000000;
        nm::view::GfxView(dl_setup)[4].w0() = 0xDE000000;
        nm::view::GfxView(dl_setup)[5].w1() = (s32) ((color_r << 0x18) | (color_g << 0x10) | (color_b << 8) | 0xFF);
        nm::view::GfxView(dl_setup)[6].w0() = 0xFD500000;
        nm::view::GfxView(dl_setup)[7].w0() = 0xF5500000;
        nm::view::GfxView(dl_setup)[8].w0() = 0xE6000000;
        nm::view::GfxView(dl_setup)[6].w1() = (s32) (pic_data - 0x80000000u + 0x30u);
        nm::view::GfxView(dl_setup)[7].w1() = 0x07000000;
        nm::view::GfxView(dl_setup)[8].w1() = 0;
        nm::view::GfxView(dl_setup)[9].w0() = 0xF3000000;
        pic_desc = (nm::view::IntroLayerView(arg1).picture());
        tex_w = (nm::view::IntroPicSpecView(pic_desc).pic_id());
        dxt_num = 0x800;
        dl_cur = dl_setup + 8;
        dl_cur = dl_setup + 0x10;
        dl_cur = dl_setup + 0x18;
        dl_cur = dl_setup + 0x20;
        dl_cur = dl_setup + 0x28;
        dl_cur = dl_setup + 0x30;
        dl_cur = dl_setup + 0x38;
        dl_cur = dl_setup + 0x40;
        dl_load_blk = dl_setup + 0x48;
        dl_cur = dl_load_blk;
        // Texture load block size and the tile description for the picture.
        row_qwords = tex_w >> 4;
        dl_cur = dl_setup + 0x50;
        if (row_qwords != 0) {
            dxt_num = row_qwords + 0x7FF;
        }
        texels_m1 = ((s32) ((tex_w * (nm::view::IntroPicSpecView(pic_desc).pal_id())) + 3) >> 2) - 1;
        if (texels_m1 >= 0x800) {
            texels_m1 = 0x7FF;
        }
        if (row_qwords != 0) {
            LIFT_DIV_CHECK(dxt_num, row_qwords);
            dxt = LIFT_DIV(dxt_num, (s32) row_qwords) & 0xFFF;
        } else {
            dxt = dxt_num & 0xFFF;
        }
        dl_tile = dl_cur;
        (*P<s32>(P<void>(dl_load_blk) + 4)) = (s32) (((texels_m1 & 0xFFF) << 0xC) | 0x07000000 | dxt);
        (*P<s32>(dl_tile)) = 0xE7000000;
        (nm::view::GfxView(dl_tile).w1()) = 0;
        tile_tex_w = (*P<u16>(P<void>((nm::view::IntroLayerView(arg1).picture())) + (2)));
        (nm::view::GfxView(dl_tile)[2].w0()) = 0xF2000000;
        (nm::view::GfxView(dl_tile)[1].w1()) = 0;
        (nm::view::GfxView(dl_tile)[1].w0()) = (s32) (((((s32) ((tile_tex_w >> 1) + 7) >> 3) & 0x1FF) << 9) | 0xF5400000);
        pic_desc_tile = (nm::view::IntroLayerView(arg1).picture());
        (nm::view::GfxView(dl_tile)[2].w1()) = (s32) ((((((nm::view::IntroPicSpecView(pic_desc_tile).pic_id()) - 1) * 4) & 0xFFF) << 0xC) | ((((nm::view::IntroPicSpecView(pic_desc_tile).pal_id()) - 1) * 4) & 0xFFF));
        // Base scale on the fixed axis; the other axis grows with each echo.
        loop_frame_raw = (static_cast<u16>(nm::view::IntroLayerView(arg1).loop_frame()));
        dl_cur = dl_tile + 8;
        dl_cur = dl_tile + 0x10;
        echo_step = loop_frame_raw & 0xFFF;
        dl_cur = dl_tile + 0x18;
        if (loop_frame_raw & 0x4000) {
            base_scale_y_num = (*P<u16>(P<void>((nm::view::IntroLayerView(arg1).picture())) + (8))) * (nm::view::IntroLayerView(arg1).scale());
            if (base_scale_y_num < 0) {
                base_scale_y_num += 0x1FF;
            }
            scale_y = base_scale_y_num >> 9;
        } else {
            base_scale_x_num = (nm::view::PictureFileView(nm::view::IntroLayerView(arg1).picture()).height()) * (nm::view::IntroLayerView(arg1).scale());
            if (base_scale_x_num < 0) {
                base_scale_x_num += 0x1FF;
            }
            scale_x = base_scale_x_num >> 9;
        }
        echo_idx = 4;
        echo_delta = echo_step * 4;
        // Five echoes, from the largest and faintest to the picture itself.
        do {
            dl_prim = dl_cur;
            (*P<s32>(dl_prim)) = 0xFA000000;
            (*P<s32>(P<void>(dl_prim) + 4)) = (s32) ((color_r << 0x18) | (color_g << 0x10) | (color_b << 8) | (~(echo_idx << 5) & 0xFF));
            loop_flags = (static_cast<u16>(nm::view::IntroLayerView(arg1).loop_frame()));
            dl_cur = dl_prim + 8;
            if (loop_flags & 0x4000) {
                echo_dx_num = echo_delta;
                if (echo_delta < 0) {
                    echo_dx_num = echo_delta + 0xF;
                }
                echo_sx_num = ((nm::view::PictureFileView(nm::view::IntroLayerView(arg1).picture()).height()) + (echo_dx_num >> 4)) * (nm::view::IntroLayerView(arg1).scale());
                if (echo_sx_num < 0) {
                    echo_sx_num += 0xFF;
                }
                scale_x = echo_sx_num >> 8;
            } else {
                echo_dy_num = echo_delta;
                if (echo_delta < 0) {
                    echo_dy_num = echo_delta + 0xF;
                }
                echo_sy_num = ((*P<u16>(P<void>((nm::view::IntroLayerView(arg1).picture())) + (8))) + (echo_dy_num >> 4)) * (nm::view::IntroLayerView(arg1).scale());
                if (echo_sy_num < 0) {
                    echo_sy_num += 0xFF;
                }
                scale_y = echo_sy_num >> 8;
            }
            echo_delta -= echo_step;
            echo_idx -= 1;
            u32 gfx = dl_cur.a;
            native::agm_draw_turned_screen_quad_dl(gfx, (s32) (nm::view::IntroLayerView(arg1).x()), (s32) (nm::view::IntroLayerView(arg1).y()), (s32) (nm::view::IntroLayerView(arg1).angle()), scale_x, scale_y, (s32) (*P<u16>(P<void>((nm::view::IntroLayerView(arg1).picture())) + (2))), (s32) (nm::view::PictureFileView(nm::view::IntroLayerView(arg1).picture()).width()));
            dl_cur = P<void>(gfx);
        } while (echo_idx >= 0);
        dl_end = dl_cur;
        dl_final = dl_end + 8;
        dl_cur = dl_final;
        (*P<s32>(dl_end)) = 0xDE000000;
        (*P<s32>(P<void>(dl_end) + 4)) = 0x12E360;
        *arg0 = dl_final;
    }
}

// Host-buffer mirror of misc_measure_text / gam_measure_text_lines_host.
s32 measure_host_text(const u8* str, s32 style, s32 max_lines) {
    s32 step_bytes = 0;
    s32 stopped = 0;
    s32 byte_pos = 0;
    s32 line_x = 0;
    s32 single_line = style & 1;
    s32 char_w = 0;
    const u8* cur = str;

    for (;;) {
        u8 ch = *cur;
        char_w = 4;
        switch (ch) {
        case 0x24: // '$'
            char_w = 0x14;
            step_bytes = 2;
            break;
        case 0x25: // '%'
            step_bytes = 4;
            if (cur[1] == ch) {
                char_w = native::agm_character_pixel_width_char(ch, style & 0xFFFF);
                step_bytes = 2;
            }
            break;
        case 0x40: // '@'
            char_w = 0;
            step_bytes = 2;
            break;
        case 0x23: // '#'
            step_bytes = 2;
            char_w = native::core_digit_value((s32)cur[1]);
            break;
        case 0x0A: // '\n'
            if (single_line == 0) {
                char_w = 0;
                line_x = 0;
                step_bytes = 1;
            } else {
                stopped = 1;
            }
            break;
        default: {
            char_w = native::agm_character_pixel_width_char(ch, style & 0xFFFF);
            u8 hi = (u8)(ch & 0xF0u);
            step_bytes = (hi == 0x80u || hi == 0x90u || hi == 0xE0u || hi == 0xF0u) ? 2 : 1;
            break;
        }
        }

        if (byte_pos < max_lines && (((*cur == 0u) ? 1 : 0) | stopped) == 0) {
            cur += step_bytes;
            byte_pos += step_bytes;
            line_x += char_w;
            continue;
        }
        break;
    }

    return (line_x & 0xFFFF) | (char_w << 16);
}

// func_80112C6C (write_record_stats_text)
// Writes a line of record statistics into arg0: for each field a right-aligned number (padded with
// space escapes to its column width) followed by its suffix text. With arg2 set, the extra first
// and last fields are included. Returns the end of the text.
s32 impl_write_record_stats_text(s32 arg0, P<void> arg1, s32 arg2) {
    u8 num_buf[64]{};
    s32 stat_val;
    s32 prefix_end;
    s32 text_width;
    s32 col_width;
    s32 suffix_id;
    s32 out_ptr;
    s32 field_idx;
    s32 field_end;

    out_ptr = arg0;
    if (arg2 != 0) {
        field_idx = 0;
        field_end = 5;
    } else {
        field_idx = 1;
        field_end = 4;
    }
    while (field_idx < field_end) {
        switch (field_idx) {
        case 1:
            suffix_id = 0xF1AB;
            stat_val = (*P<s16>(arg1));
            col_width = 0x14;
            break;
        case 2:
            stat_val = (nm::view::FramePanelRecView(arg1).x());
            suffix_id = 0xF1AC;
            col_width = 0x14;
            break;
        case 3:
            stat_val = (nm::view::FramePanelRecView(arg1).y());
            suffix_id = 0xF1AD;
            col_width = 0x14;
            break;
        case 4:
            prefix_end = native::ui_copy_text_string(out_ptr, 0xF1AE);
            out_ptr = prefix_end;
            stat_val = (*P<s16>(P<void>(arg1) + 8));
            suffix_id = 0;
            col_width = 0x34;
            break;
        default:
            stat_val = (nm::view::FramePanelRecView(arg1).w());
            suffix_id = 0xF1AA;
            col_width = 0x1E;
            break;
        }
        s32 num_len = native::glc_format_number_host(num_buf, (s32) stat_val, static_cast<s32>((suffix_id == 0) << 7));
        text_width = measure_host_text(num_buf, 0, 0x100) & 0xFFFF;
        if (text_width < col_width) {
            out_ptr = static_cast<s32>(native::awa_write_space_escapes(out_ptr, col_width - text_width).a);
        }
        for (s32 i = 0; i <= num_len; ++i) {
            *P<u8>(static_cast<u32>(out_ptr) + static_cast<u32>(i)) = num_buf[i];
        }
        out_ptr += num_len;
        if (suffix_id != 0) {
            out_ptr = native::ui_copy_text_string(out_ptr, suffix_id);
        }
        field_idx += 1;
    }
    return out_ptr;
}

// func_80113124 (write_place_text)
// Writes a placing such as "1st" into arg0: the low byte of arg1 plus one, followed by the ordinal
// suffix for 1, 2, 3 or the general one. Returns the end of the text.
s32 impl_write_place_text(s32 arg0, s32 arg1) {
    s32 num_end;
    s32 out_end;
    s32 place;
    s32 suffix_str;

    place = (arg1 & 0xFF) + 1;
    num_end = static_cast<s32>(native::glc_format_number(arg0, place, 0).a);
    if (place != 2) {
        if (place < 3) {
            if (place != 1) {
                suffix_str = nm::addr::menu_name_suffix_str;
                out_end = static_cast<s32>(native::str_copy(num_end, suffix_str).a);
                return out_end;
            }
            suffix_str = nm::addr::place_suffix_str_a;
        } else if (place != 3) {
            suffix_str = nm::addr::menu_name_suffix_str;
        } else {
            suffix_str = nm::addr::place_suffix_str_b;
        }
    } else {
        suffix_str = nm::addr::place_suffix_str_c;
    }
    out_end = static_cast<s32>(native::str_copy(num_end, suffix_str).a);
    return out_end;
}

// func_8011851C (draw_header_picture)
// Draws the page header's two badge pictures (ids arg1 and arg2 from the badge picture table): the
// 128x32 primary and the 96x16 secondary (128 wide when arg3 is set), each loaded with its palette
// and drawn on the menu frame quad with positions from the header rectangle tables. Advances *arg0.
void impl_draw_header_picture(P<P<s32>> arg0, u32 arg1, u32 arg2, s32 arg3) {
    u8 primary_id;
    u8 secondary_id;
    P<s16> rect_y_ptr;
    P<s32> dl_start;
    P<s32> dl_head;
    s32 row_qwords;
    s32 wide_secondary;
    s32 cur_pal;
    s32 cur_tex;
    s32 texels_m1;
    s32 row_w_adj;
    s32 tex_w;
    s32 tex_h;
    s32 pass_idx;
    s32 dxt;
    s32 dxt_num;
    s32 pic_id;
    u32 table_idx;
    P<void> dl_pal_timg;
    P<void> dl_tex_blk;
    P<void> dl_tex_pipe;
    P<void> dl_tex_set;
    P<void> dl_tex_size;
    P<void> dl_vtx_pipe;
    P<void> dl_vtx_load;
    P<void> dl_vtx_p0;
    P<void> dl_vtx_p1;
    P<void> dl_vtx_p2;
    P<void> dl_vtx_p3;
    P<void> dl_vtx_uv0;
    P<void> dl_vtx_uv1;
    P<void> dl_vtx_uv2;
    P<void> dl_vtx_uv3;
    P<void> dl_pal_sync;
    P<void> dl_pal_tile;
    P<void> dl_pal_load_sync;
    P<void> dl_pal_tlut;
    P<void> dl_pal_pipe;
    P<void> dl_tex_timg;
    P<void> dl_tex_tile;
    P<void> dl_tex_load_sync;
    P<void> dl_load_blk;
    P<void> dl_tail;
    P<void> rect_tbl;

    primary_id = (u8)arg1;
    secondary_id = (u8)arg2;
    dl_start = *arg0;
    pass_idx = 0;
    wide_secondary = (s32) (s8) arg3;
    dl_head = dl_start + 8;
    dl_tail = dl_head - 4;
    (*P<s32>(dl_start)) = 0xDE000000;
    (*P<s32>(P<void>(dl_start) + 4)) = 0x14A3B8;
    // Two passes: primary badge, then secondary.
    do {
        tex_h = 0x20;
        if (pass_idx == 0) {
            table_idx = primary_id;
            tex_w = 0x80;
        } else {
            table_idx = secondary_id;
            tex_w = 0x60;
            if (wide_secondary != 0) {
                tex_w = 0x80;
            }
            tex_h = 0x10;
        }
        pic_id = (*P<u16>(P<void>(nm::addr::menu_badge_picture_table + static_cast<u32>(((s32) (table_idx << 0x18) >> 0x17)))));
        if (pic_id != 0) {
            const nm::PictureData pd = native::menu_text_picture_data_native((s32) pic_id);
            if (pd.picture != 0) {
                // Load the palette and then the texture block for this badge.
                dl_pal_timg = dl_tail + 8;
                dl_load_blk = dl_head + 0x48;
                cur_pal = pd.palette;
                row_w_adj = tex_w;
                (*P<s32>(P<void>(dl_pal_timg) + (-4))) = 0xFD100000;
                (*P<s32>(P<void>(dl_tail) + 8)) = cur_pal;
                dl_pal_sync = dl_pal_timg + 8;
                (*P<s32>(P<void>(dl_pal_sync) + (-4))) = 0xE8000000;
                (*P<s32>(P<void>(dl_pal_timg) + 8)) = 0;
                dl_pal_tile = dl_pal_sync + 8;
                (*P<s32>(P<void>(dl_pal_tile) + (-4))) = 0xF5000100;
                (*P<s32>(P<void>(dl_pal_sync) + 8)) = 0x07000000;
                dl_pal_load_sync = dl_pal_tile + 8;
                (*P<s32>(P<void>(dl_pal_load_sync) + (-4))) = 0xE6000000;
                (*P<s32>(P<void>(dl_pal_tile) + 8)) = 0;
                dl_pal_tlut = dl_pal_load_sync + 8;
                (*P<s32>(P<void>(dl_pal_tlut) + (-4))) = 0xF0000000;
                (*P<s32>(P<void>(dl_pal_load_sync) + 8)) = 0x0703C000;
                dl_pal_pipe = dl_pal_tlut + 8;
                (*P<s32>(P<void>(dl_pal_pipe) + (-4))) = 0xE7000000;
                (*P<s32>(P<void>(dl_pal_tlut) + 8)) = 0;
                cur_tex = pd.pixels;
                dl_tex_timg = dl_pal_pipe + 8;
                (*P<s32>(P<void>(dl_tex_timg) + (-4))) = 0xFD500000;
                (*P<s32>(P<void>(dl_pal_pipe) + 8)) = cur_tex;
                dl_tex_tile = dl_tex_timg + 8;
                (*P<s32>(P<void>(dl_tex_tile) + (-4))) = 0xF5500000;
                (*P<s32>(P<void>(dl_tex_timg) + 8)) = 0x07080200;
                dl_tex_load_sync = dl_tex_tile + 8;
                (*P<s32>(P<void>(dl_tex_load_sync) + (-4))) = 0xE6000000;
                (*P<s32>(P<void>(dl_tex_tile) + 8)) = 0;
                dl_tex_blk = dl_tex_load_sync + 8;
                (*P<s32>(P<void>(dl_tex_blk) + (-4))) = 0xF3000000;
                if (tex_w < 0) {
                    row_w_adj = tex_w + 0xF;
                }
                row_qwords = row_w_adj >> 4;
                dxt_num = 0x800;
                if (row_qwords > 0) {
                    dxt_num = row_qwords + 0x7FF;
                }
                texels_m1 = ((u32) (tex_w * tex_h) >> 2) - 1;
                if (texels_m1 >= 0x800) {
                    texels_m1 = 0x7FF;
                }
                if (row_qwords > 0) {
                    LIFT_DIV_CHECK(dxt_num, row_qwords);
                    dxt = LIFT_DIV(dxt_num, row_qwords) & 0xFFF;
                } else {
                    dxt = dxt_num & 0xFFF;
                }
                (*P<s32>(P<void>(dl_load_blk) + 4)) = (s32) (((texels_m1 & 0xFFF) << 0xC) | 0x07000000 | dxt);
                dl_tex_pipe = dl_tex_blk + 8;
                (*P<s32>(P<void>(dl_tex_pipe) + (-4))) = 0xE7000000;
                (*P<s32>(P<void>(dl_tex_blk) + 8)) = 0;
                dl_tex_set = dl_tex_pipe + 8;
                (*P<s32>(P<void>(dl_tex_set) + (-4))) = (s32) ((tex_w << 5) | 0xF5400000);
                (*P<s32>(P<void>(dl_tex_pipe) + 8)) = 0x80200;
                dl_tex_size = dl_tex_set + 8;
                (*P<s32>(P<void>(dl_tex_size) + (-4))) = 0xF2000000;
                (*P<s32>(P<void>(dl_tex_set) + 8)) = (s32) (((((tex_w - 1) * 4) & 0xFFF) << 0xC) | (((tex_h - 1) * 4) & 0xFFF));
                dl_vtx_pipe = dl_tex_size + 8;
                (*P<s32>(P<void>(dl_vtx_pipe) + (-4))) = 0xE7000000;
                (*P<s32>(P<void>(dl_tex_size) + 8)) = 0;
                dl_vtx_load = dl_vtx_pipe + 8;
                (*P<s32>(P<void>(dl_vtx_load) + (-4))) = 0x01004008;
                (*P<s32>(P<void>(dl_vtx_pipe) + 8)) = nm::addr::menu_frame_quad_vertices;
                // Patch the quad's four corner positions and texture coordinates from the rectangle table and draw it.
                if (pass_idx == 0) {
                    rect_tbl = (P<void> )nm::addr::header_pic_rect_tbl_a;
                    rect_y_ptr = (P<s16> )nm::addr::header_pic_rect_y_a;
                } else {
                    rect_tbl = (P<void> )nm::addr::header_pic_rect_tbl_b;
                    rect_y_ptr = (P<s16> )nm::addr::header_pic_rect_y_b;
                    if (wide_secondary != 0) {
                        rect_tbl = (P<void> )nm::addr::header_pic_rect_tbl_c;
                        rect_y_ptr = (P<s16> )nm::addr::header_pic_rect_y_c;
                    }
                }
                dl_vtx_p0 = dl_vtx_load + 8;
                (*P<s32>(P<void>(dl_vtx_p0) + (-4))) = 0x02180000;
                (*P<s32>(P<void>(dl_vtx_load) + 8)) = (s32) (((u32) ((*P<s16>(P<void>(rect_tbl) + (-0xA))) << 0x12) >> 0x10) | (*rect_y_ptr << 0x12));
                dl_vtx_p1 = dl_vtx_p0 + 8;
                (*P<s32>(P<void>(dl_vtx_p1) + (-4))) = 0x02180002;
                dl_head = dl_load_blk + 8 + 0x28 + 0x48;
                (*P<s32>(P<void>(dl_vtx_p0) + 8)) = (s32) (((u32) ((*P<s16>(P<void>(rect_tbl) + (-0xA))) << 0x12) >> 0x10) | ((*P<s16>(P<void>(rect_tbl) + (-4))) << 0x12));
                dl_vtx_p2 = dl_vtx_p1 + 8;
                (*P<s32>(P<void>(dl_vtx_p2) + (-4))) = 0x02180004;
                (*P<s32>(P<void>(dl_vtx_p1) + 8)) = (s32) (((u32) ((*P<s16>(P<void>(rect_tbl) + (-2))) << 0x12) >> 0x10) | (*rect_y_ptr << 0x12));
                dl_vtx_p3 = dl_vtx_p2 + 8;
                (*P<s32>(P<void>(dl_vtx_p3) + (-4))) = 0x02180006;
                (*P<s32>(P<void>(dl_vtx_p2) + 8)) = (s32) (((u32) ((*P<s16>(P<void>(rect_tbl) + (-2))) << 0x12) >> 0x10) | ((*P<s16>(P<void>(rect_tbl) + (-4))) << 0x12));
                dl_vtx_uv0 = dl_vtx_p3 + 8;
                (*P<s32>(P<void>(dl_vtx_uv0) + (-4))) = 0x02140000;
                (*P<s32>(P<void>(dl_vtx_p3) + 8)) = (s32) (((u32) ((*P<s16>(P<void>(rect_tbl) + (-6))) << 0x15) >> 0x10) | ((*P<s16>(P<void>(rect_tbl) + (-8))) << 0x15));
                dl_vtx_uv1 = dl_vtx_uv0 + 8;
                (*P<s32>(P<void>(dl_vtx_uv1) + (-4))) = 0x02140002;
                (*P<s32>(P<void>(dl_vtx_uv0) + 8)) = (s32) (((u32) ((*P<s16>(P<void>(rect_tbl) + (-6))) << 0x15) >> 0x10) | ((*P<s16>(rect_tbl)) << 0x15));
                dl_vtx_uv2 = dl_vtx_uv1 + 8;
                (*P<s32>(P<void>(dl_vtx_uv2) + (-4))) = 0x02140004;
                (*P<s32>(P<void>(dl_vtx_uv1) + 8)) = (s32) (((u32) ((*P<s16>(P<void>(rect_tbl) + 2)) << 0x15) >> 0x10) | ((*P<s16>(P<void>(rect_tbl) + (-8))) << 0x15));
                dl_vtx_uv3 = dl_vtx_uv2 + 8;
                (*P<s32>(P<void>(dl_vtx_uv3) + (-4))) = 0x02140006;
                (*P<s32>(P<void>(dl_vtx_uv2) + 8)) = (s32) (((u32) ((*P<s16>(P<void>(rect_tbl) + 2)) << 0x15) >> 0x10) | ((*P<s16>(rect_tbl)) << 0x15));
                dl_tail = dl_vtx_uv3 + 8;
                (*P<s32>(P<void>(dl_tail) + (-4))) = 0x07000206;
                (*P<s32>(P<void>(dl_vtx_uv3) + 8)) = 0x604;
            }
        }
        pass_idx += 1;
    } while (pass_idx < 2);
    *arg0 = dl_head;
}

// func_80118C2C (slide_intro_layer)
// Slides an intro layer along the path defined for the current intro entry: finds the entry's row
// in the slide table and interpolates the layer's position (+0xE0/+0xE2) by time arg1, holding the
// end point once the duration has passed. Does nothing if the table is empty or has no matching row.
void impl_slide_intro_layer(P<void> arg0, s32 arg1) {
    s32 start_y;
    s32 start_x;
    s32 dx_num;
    s32 dy_num;
    P<u16> duration_ptr;
    s32 duration;
    s32 duration_y;
    P<u8> entry_id_ptr;
    P<void> cur_entry;

    entry_id_ptr = (P<u8> )nm::addr::intro_layer_entry_ids;
    if ((s32) *(P<u16> )nm::addr::menu_mode_override_16 != 0) {
        cur_entry = P<void>(nm::intro_entry_now());
        duration_ptr = (P<u16> )nm::addr::menu_mode_override_16;
        for (;;) {
            if ((*entry_id_ptr != (*P<u8>(cur_entry))) || ((*P<u8>(P<void>(duration_ptr) + (-9))) != (*P<s8>(P<void>(cur_entry) + 1)))) {
                duration_ptr += 0xC;
                entry_id_ptr += 0xC;
                if (*duration_ptr != 0) {
                    continue;
                }
            } else {
                duration = (*P<u16>(duration_ptr));
                if (arg1 < (s32) duration) {
                    start_x = (*P<s16>(P<void>(duration_ptr) + (-8)));
                    dx_num = ((*P<s16>(P<void>(duration_ptr) + (-4))) - start_x) * arg1;
                    LIFT_DIV_CHECK(dx_num, duration);
                    nm::view::IntroLayerView(arg0).x() = (s16) (start_x + LIFT_DIV(dx_num, (s32) duration));
                    start_y = (*P<s16>(P<void>(duration_ptr) + (-6)));
                    dy_num = ((*P<s16>(P<void>(duration_ptr) + (-2))) - start_y) * arg1;
                    duration_y = (*P<u16>(duration_ptr));
                    LIFT_DIV_CHECK(dy_num, duration_y);
                    nm::view::IntroLayerView(arg0).y() = (s16) (start_y + LIFT_DIV(dy_num, (s32) duration_y));
                    return;
                }
                nm::view::IntroLayerView(arg0).x() = (s16) (*P<u16>(P<void>(duration_ptr) + (-4)));
                nm::view::IntroLayerView(arg0).y() = (s16) (*P<u16>(P<void>(duration_ptr) + (-2)));
            }
            break;
        }
    }
}

// func_80118DC0 (time_in_window)
// Sets an intro layer's level (+0xEA) for a time window: 0 outside it (returning 0), full during
// the lead-in of arg4 frames before arg2, then fading out over the arg3 frames after arg2 (returning -1).
s32 impl_time_in_window(P<void> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4) {
    s32 window_end;

    if ((arg1 < (s32) (arg2 - arg4)) || (window_end = arg2 + arg3, ((arg1 < window_end) == 0))) {
        nm::view::IntroLayerView(arg0).y_pos() = 0;
        return 0;
    }
    if (arg1 < arg2) {
        nm::view::IntroLayerView(arg0).y_pos() = 0xFF;
        return -1;
    }
    LIFT_DIV_CHECK(0x100, arg3);
    nm::view::IntroLayerView(arg0).y_pos() = (s16) ((window_end - (arg1 + 1)) * LIFT_DIV(0x100, arg3));
    return -1;
}

// func_801190D4 (animate_intro_layers)
// Animates the four intro layers for intro frame arg0. Each layer's visibility, frame, scale,
// position, angle and level are set by a per-scene recipe selected by the intro scene number, with
// the layer index picking the role within that scene.
void impl_animate_intro_layers(s32 arg0) {
    s32 frame_x256_m20;
    s32 frame_x256_m30;
    s32 frame_m30;
    s32 frame_x480_m35;
    s32 frame_x60_m30;
    f32 wave_sin;
    f32 wave2_sin;
    f64 wave_amp;
    f64 wave_val;
    s32 zoom_t;
    s32 step_t_y;
    s32 next_loop;
    s32 sub_t;
    s32 step_t;
    s32 step_t_angle;
    s32 step_t_scale;
    s32 credits_level;
    s32 flash_t;
    s32 win_frame;
    s32 mot_frame;
    s32 t;
    s32 t_x8;
    s32 wipe_scale;
    s32 anim_val;
    s32 wave_scale;
    s32 pop_scale;
    s32 flash_div_hi;
    s32 rand_x;
    s32 rand_y;
    s32 rand_jx;
    s32 rand_jy;
    s32 slide_x;
    s32 slide_x_ref;
    s32 pulse_num;
    s32 pan_num;
    s32 pan_num_sign;
    s32 t_x256;
    s32 flash_step;
    s32 before_pop_41;
    s32 pulse_rem_41;
    s32 scene_id;
    s32 in_fade_in;
    s32 before_pop;
    s32 pulse_rem;
    s32 entry_t;
    s32 entry_t_flash;
    s32 flash_slot;
    s32 sub_scene;
    s32 slide_rem;
    s32 grow_t;
    s32 win_layer;
    s32 mot_layer;
    s32 motion_layer;
    s32 mot_mode;
    s32 win_start;
    s32 mot_start;
    s32 t_x480;
    s32 layer_idx;
    s32 layer_base;
    s32 t_x4;
    s32 pulse_sign;
    s32 spin_step;
    s32 pan_base;
    s32 fade_steps;
    s32 rot_delta;
    s32 entry_frames;
    s32 pulse_quot;
    s32 pulse_div;
    s32 pan_sub;
    s32 fade_end;
    u32 base_y;
    u32 late_frame;
    s32 base_x_r;
    s32 base_x_l;
    s32 base_x_pan;
    s32 pic_y_2;
    u32 target_x;
    u32 wipe_x;
    u32 stagger_t;
    u32 end_t;
    P<u8> entry_ptr;
    s32 cur_flags;
    s32 entry_id;
    u32 layer_flags;
    P<void> pic_ref_l2;
    P<void> pic_ref_l1;
    P<void> pic_ref_rot;
    P<void> pic_ref_b;
    P<void> pic_ref_r;
    P<void> pic_ref_l;
    P<void> pic_ref_2;
    P<void> pic_ref_a;
    P<void> pic_ref;

    // Precomputed multiples and offsets of the frame number used by several scenes.
    t = arg0;
    layer_base = nm::addr::intro_layers;
    layer_idx = 0;
    t_x256 = t << 8;
    frame_x256_m20 = t_x256 - 0x1400;
    t_x8 = t * 8;
    frame_x256_m30 = t_x256 - 0x1E00;
    t_x480 = t * 0x1E0;
    frame_m30 = t - 0x1E;
    t_x4 = t * 4;
    frame_x480_m35 = t_x480 - 0x41A0;
    frame_x60_m30 = (t * 0x3C) - 0x708;
    // Helper: apply a time-window fade (impl_time_in_window) to the current layer.
    auto call_intro_anim = [&](s32 a2, s32 sp10_val) {
        win_layer = layer_base;
        win_frame = t;
        win_start = a2;
        native::rom_time_in_window(win_layer, (s32) win_frame, win_start, 8, sp10_val);
    };
    // Helper: set the layer's frame/motion mode and slide it along the entry's path.
    auto set_layer_frame_and_motion = [&](s32 a1, s32 a2, s32 a3, s32 sp10_val) {
        mot_layer = layer_base;
        mot_mode = a1;
        mot_frame = a2;
        mot_start = a3;
        native::eng_set_intro_layer_frame(mot_layer, mot_mode, (s32) mot_frame, mot_start, sp10_val);
        native::rom_slide_intro_layer(layer_base, (s32) t);
    };
    // Helper: shake the layer by up to 2 pixels around its picture's home position.
    auto jitter_layer_pos = [&]() {
        rand_jx = native::math_next_random();
        nm::view::IntroLayerView(layer_base).x() = (u16) (((nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x()) + (rand_jx % 5)) - 2);
        rand_jy = native::math_next_random();
        nm::view::IntroLayerView(layer_base).y() = (u16) (((u16) (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).y()) + (rand_jy % 5)) - 2);
    };
    // Helper: spinning zoom that repeats every 8 frames.
    auto apply_spin_zoom = [&]() {
        spin_step = t & 7;
        nm::view::IntroLayerView(layer_base).scale() = (s16) (spin_step << 5);
        nm::view::IntroLayerView(layer_base).frame() = t;
        nm::view::IntroLayerView(layer_base).angle() = -0x96;
    };
    do {
        // Per-layer loop: layers without a picture are hidden; others get defaults and then the scene recipe.
        if (P<void>(nm::view::IntroLayerView(layer_base).picture()) == P<void>(0u)) {
            nm::view::IntroLayerView(layer_base).shown() = 0U;
        } else {
            layer_flags = 0x20;
            if (*(P<s32> )nm::addr::intro_layer_frame_cap >= (s32) (nm::view::IntroLayerView(layer_base).frame_count())) {
                layer_flags = 0x10;
            }
            nm::view::IntroLayerView(layer_base).shown() = layer_flags;
            scene_id = nm::intro_scene();
            nm::view::IntroLayerView(layer_base).frame() = t;
            nm::view::IntroLayerView(layer_base).scale() = 0x100;
            switch (scene_id) {
            // Scenes 2-4: staggered fades between layers.
            case 2:
                if (t >= 0x3C) {
                    nm::intro_skippable() = 1;
                    stagger_t = (t - (layer_idx * 0x60)) + 4;
                    if (stagger_t < 0x80U) {
                        if ((s32) stagger_t < 0x20) {
                            nm::view::IntroLayerView(layer_base).y_pos() = (s16) (stagger_t * 8);
                        } else if ((s32) stagger_t >= 0x60) {
                            fade_steps = 0x7F - stagger_t;
                            nm::view::IntroLayerView(layer_base).y_pos() = (s16) (fade_steps * 8);
                        } else {
                            nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        }
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    }
                } else if (layer_idx != 0) {
                    nm::view::IntroLayerView(layer_base).y_pos() = 0;
                } else {
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                }
                break;
            case 3:
                in_fade_in = t < 0x20;
                if (layer_idx != 0) {
                    if (in_fade_in != 0) {
                        nm::view::IntroLayerView(layer_base).y_pos() = t_x8;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    }
                } else if (in_fade_in != 0) {
                    fade_steps = 0x20 - t;
                    nm::view::IntroLayerView(layer_base).y_pos() = (s16) (fade_steps * 8);
                } else {
                    nm::view::IntroLayerView(layer_base).y_pos() = 0;
                }
                break;
            case 4:
                nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                break;
            // Scenes 5-6: looping pictures started at fixed times, and a zoom with a short flash.
            case 5:
                if (layer_idx == 1) {
                    nm::view::IntroLayerView(layer_base).scale() = 0x20;
                    nm::view::IntroLayerView(layer_base).frame() = 0;
                    if (t < 0x13B) {
                        nm::view::IntroLayerView(layer_base).loop_frame() = -1;
                    } else {
                        nm::view::IntroLayerView(layer_base).loop_frame() = (s16) ((u16) (static_cast<u16>(nm::view::IntroLayerView(layer_base).loop_frame())) + 1);
                    }
                } else if (layer_idx == 2) {
                    if (t >= 0x1FE) {
                        sub_t = t - 0x1FE;
                        nm::view::IntroLayerView(layer_base).loop_frame() = sub_t;
                        nm::view::IntroLayerView(layer_base).scale() = (s16) (((s32) (s16) sub_t * 3) + 0x20);
                    } else {
                        nm::view::IntroLayerView(layer_base).loop_frame() = -1;
                    }
                } else {
                    nm::view::IntroLayerView(layer_base).loop_frame() = (s16) ((u16) (static_cast<u16>(nm::view::IntroLayerView(layer_base).loop_frame())) + 1);
                }
                break;
            case 6:
                nm::view::IntroLayerView(layer_base).loop_frame() = t;
                if (layer_idx == 0) {
                    zoom_t = (nm::view::IntroLayerView(layer_base).loop_frame());
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    nm::view::IntroLayerView(layer_base).scale() = (s16) (0x800 - (zoom_t * 0xC0));
                } else {
                    flash_t = (nm::view::IntroLayerView(layer_base).loop_frame());
                    nm::view::IntroLayerView(layer_base).scale() = 0x200;
                    if (flash_t < 4) {
                        nm::view::IntroLayerView(layer_base).y_pos() = (s16) (0xFF - (flash_t << 5));
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    }
                }
                break;
            // Scenes 7-10: timed fades, scripted layer motion and slides.
            case 7:
                nm::view::IntroLayerView(layer_base).loop_frame() = t;
                if (((layer_idx != 0) & (t >= 0x96)) && (t < 0xA2)) {
                    nm::view::IntroLayerView(layer_base).scale() = (s16) (((0xA2 - t) * 0x10) + 0x100);
                }
                if (layer_idx == 1) {
                    call_intro_anim(0x9A, 3);
                } else if (layer_idx == 2) {
                    call_intro_anim(0x96, 0);
                } else if (t >= 0xC2) {
                    rot_delta = t - 0xC2;
                    anim_val = rot_delta * 0x10;
                    nm::view::IntroLayerView(layer_base).frame() = anim_val;
                } else {
                    nm::view::IntroLayerView(layer_base).frame() = 0;
                }
                break;
            case 8:
                motion_layer = layer_base;
                native::glc_set_intro_layer_motion(motion_layer, (s32) t);
                break;
            case 9:
                nm::view::IntroLayerView(layer_base).loop_frame() = t;
                if (layer_idx == 0) {
                    if (t < 0x10) {
                        rot_delta = 0x10 - t;
                        anim_val = rot_delta * 0x10;
                        nm::view::IntroLayerView(layer_base).frame() = anim_val;
                    } else {
                        nm::view::IntroLayerView(layer_base).frame() = 0;
                    }
                } else if (layer_idx == 1) {
                    call_intro_anim(0x14, 0);
                } else if (layer_idx == 2) {
                    call_intro_anim(0x1C, 0);
                }
                break;
            case 10:
                if (layer_idx == 1) {
                    call_intro_anim(0x14, 0);
                } else if (layer_idx == 2) {
                    call_intro_anim(0x1C, 0);
                } else {
                    set_layer_frame_and_motion(0, t, 0, 0);
                }
                break;
            // Scenes 11-13: one layer slides in from the side after a delay while the others follow the entry's path.
            case 11:
                if (layer_idx == 1) {
                    if (t < 0x1E) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        if (t < 0x26) {
                            slide_x = frame_x60_m30;
                            nm::view::IntroLayerView(layer_base).x() = (u16) (slide_x - 0xF0);
                        } else {
                            nm::view::IntroLayerView(layer_base).x() = 0xF0U;
                        }
                    }
                } else {
                    set_layer_frame_and_motion(3, t + 8, 0x17, 0x26);
                }
                break;
            case 12:
                if (layer_idx == 1) {
                    if (t < 0x1E) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        if (t >= 0x26) {
                            pic_ref = (nm::view::IntroLayerView(layer_base).picture());
                            nm::view::IntroLayerView(layer_base).x() = (u16) (nm::view::IntroPictureView(pic_ref).x());
                        } else {
                            slide_x_ref = frame_x60_m30;
                            nm::view::IntroLayerView(layer_base).x() = (u16) (slide_x_ref - (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x()));
                        }
                    }
                } else {
                    set_layer_frame_and_motion(1, t + 8, 0x17, 0x26);
                }
                break;
            case 13:
                if (layer_idx == 1) {
                    if (t < 0xF) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        if (t < 0x26) {
                            slide_x_ref = frame_x60_m30;
                            nm::view::IntroLayerView(layer_base).x() = (u16) (slide_x_ref - (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x()));
                        } else {
                            pic_ref = (nm::view::IntroLayerView(layer_base).picture());
                            nm::view::IntroLayerView(layer_base).x() = (u16) (nm::view::IntroPictureView(pic_ref).x());
                        }
                    }
                } else {
                    set_layer_frame_and_motion(4, t, 0xF, 0x1E);
                }
                break;
            // Scene 14: tilted, shaking layers plus a rotated text layer timed from the entry.
            case 14:
                if (layer_idx == 0) {
                    nm::view::IntroLayerView(layer_base).angle() = 0x96;
                    nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                    nm::view::IntroLayerView(layer_base).scale() = 0x150;
                } else if (layer_idx == 1) {
                    rand_x = native::math_next_random();
                    nm::view::IntroLayerView(layer_base).x() = (u16) (((nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x()) + (rand_x % 5)) - 2);
                    rand_y = native::math_next_random();
                    base_y = (u16) (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).y());
                    nm::view::IntroLayerView(layer_base).angle() = 0x96;
                    nm::view::IntroLayerView(layer_base).scale() = 0x150;
                    nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                    nm::view::IntroLayerView(layer_base).y() = (u16) ((base_y + (rand_y % 5)) - 2);
                } else if (layer_idx == 2) {
                    pic_ref_2 = (nm::view::IntroLayerView(layer_base).picture());
                    nm::view::IntroLayerView(layer_base).x() = (u16) (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x());
                    pic_y_2 = (nm::view::IntroPictureView(pic_ref_2).y());
                    nm::view::IntroLayerView(layer_base).angle() = (s16) (t + 0x64);
                    nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                    nm::view::IntroLayerView(layer_base).scale() = 0x100;
                    nm::view::IntroLayerView(layer_base).y() = pic_y_2;
                } else {
                    entry_ptr = P<u8>(nm::intro_entry_now());
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    nm::view::IntroLayerView(layer_base).angle() = 0x12C;
                    if (*entry_ptr == 0x25) {
                        entry_frames = nm::intro_entry_frames() + 0x3C;
                    } else {
                        entry_frames = nm::intro_entry_frames();
                    }
                    nm::view::IntroLayerView(layer_base).frame() = (s16) entry_frames;
                    pic_ref_rot = (nm::view::IntroLayerView(layer_base).picture());
                    native::qcs_place_intro_layer_rotated(layer_base, (s32) (s16) (nm::view::TextTextureView(pic_ref_rot).pitch()), (s32) (nm::view::TextTextureView(pic_ref_rot).height()), 0, 0x100 - ((nm::view::IntroLayerView(layer_base).frame()) * 3));
                }
                break;
            // Scenes 15-16: two layers swing in from opposite sides; a waving loop; a grow-in.
            case 15:
                if (layer_idx == 1) {
                    if (t >= 0x37) {
                        pic_ref = (nm::view::IntroLayerView(layer_base).picture());
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        nm::view::IntroLayerView(layer_base).angle() = 0;
                        nm::view::IntroLayerView(layer_base).x() = (u16) (nm::view::IntroPictureView(pic_ref).x());
                    } else if (t < 0x19) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        pic_ref_l1 = (nm::view::IntroLayerView(layer_base).picture());
                        nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                        nm::view::IntroLayerView(layer_base).angle() = (s16) ((t - 0x37) * 0x32);
                        nm::view::IntroLayerView(layer_base).x() = (u16) ((nm::view::IntroPictureView(pic_ref_l1).x()) + ((s32) ((0x37 - t) * 0x1E0) / 25));
                    }
                } else if (layer_idx == 2) {
                    if ((u32) (t - 0x19) < 0x1EU) {
                        slide_rem = 0x37 - t;
                        pic_ref_l2 = (nm::view::IntroLayerView(layer_base).picture());
                        nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                        nm::view::IntroLayerView(layer_base).angle() = (s16) (slide_rem * 0x32);
                        nm::view::IntroLayerView(layer_base).x() = (u16) ((nm::view::IntroPictureView(pic_ref_l2).x()) - ((s32) (slide_rem * 0x1E0) / 25));
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    }
                } else {
                    wave_sin = native::math_sinf((f32) ((f64) t_x4 * *(P<f64> )nm::addr::f64_intro_wave1_freq));
                    wave_amp = *(P<f64> )nm::addr::f64_intro_wave1_amp;
                    wave_val = ((f64) wave_sin * wave_amp) + wave_amp;
                    wave_scale = 0x200;
                    nm::view::IntroLayerView(layer_base).scale() = wave_scale;
                    nm::view::IntroLayerView(layer_base).angle() = 0;
                    nm::view::IntroLayerView(layer_base).loop_frame() = (s16) LIFT_TRUNC_W_D(wave_val);
                }
                break;
            case 16:
                if (t < 0x19) {
                    nm::view::IntroLayerView(layer_base).y_pos() = 0;
                } else {
                    grow_t = t - 0x19;
                    nm::view::IntroLayerView(layer_base).y_pos() = (s16) (grow_t * 0x33);
                    nm::view::IntroLayerView(layer_base).scale() = (s16) ((s32) (grow_t << 8) / 5);
                }
                break;
            // Scene 17: layers drift apart horizontally, with an alternating position for the third (some entries start later).
            case 17:
                entry_id = (*P<u8>(P<u8>(nm::intro_entry_now())));
                if (entry_id == 0x13) {
                    frame_x256_m20 += 0xF00;
                    frame_x256_m30 += 0xF00;
                    frame_m30 += 0xF;
                    t_x8 += 0x78;
                    t_x480 += 0x1C20;
                    frame_x480_m35 += 0x1C20;
                    t_x4 += 0x3C;
                    t += 0xF;
                    frame_x60_m30 += 0x384;
                }
                if ((entry_id == 0x13) || (entry_id == 0xF)) {
                    frame_x256_m20 += 0xF00;
                    frame_x256_m30 += 0xF00;
                    frame_m30 += 0xF;
                    t_x8 += 0x78;
                    t_x480 += 0x1C20;
                    frame_x480_m35 += 0x1C20;
                    t_x4 += 0x3C;
                    t += 0xF;
                    frame_x60_m30 += 0x384;
                }
                if (layer_idx != 1) {
                    if (layer_idx != 2) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        if ((t / 10) & 1) {
                            pic_ref_a = (nm::view::IntroLayerView(layer_base).picture());
                            nm::view::IntroLayerView(layer_base).x() = (u16) ((nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x()) + 0x54);
                            nm::view::IntroLayerView(layer_base).y() = (u16) ((nm::view::IntroPictureView(pic_ref_a).y()) + 0x64);
                        } else {
                            pic_ref_b = (nm::view::IntroLayerView(layer_base).picture());
                            nm::view::IntroLayerView(layer_base).x() = (u16) ((nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x()) + 0x36);
                            nm::view::IntroLayerView(layer_base).y() = (u16) ((nm::view::IntroPictureView(pic_ref_b).y()) - 0xE);
                        }
                    } else {
                        base_x_r = (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x());
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        nm::view::IntroLayerView(layer_base).x() = (u16) (base_x_r + t_x4);
                    }
                } else {
                    base_x_l = (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x());
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    nm::view::IntroLayerView(layer_base).x() = (u16) (base_x_l - t_x4);
                }
                break;
            // Scenes 18-19: pop-in with a scale bounce and shake; three-way flashing.
            case 18:
                before_pop = t < 0x14;
                if (layer_idx == 0) {
                    if (before_pop != 0) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                        if (t < 0x17) {
                            pop_scale = (frame_x256_m30 / 3) + 0x110;
                        } else if (t < 0x1A) {
                            pop_scale = ((s32) ((0x1A - t) << 8) / 3) + 0x110;
                        } else {
                            pop_scale = 0x110;
                        }
                        nm::view::IntroLayerView(layer_base).scale() = pop_scale;
                    }
                    jitter_layer_pos();
                } else {
                    if (before_pop != 0) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                        if (t < 0x19) {
                            pulse_quot = (frame_x256_m20 / 5) + ((s32) frame_x256_m20 >> 31);
                            pulse_num = frame_x256_m20;
                            nm::view::IntroLayerView(layer_base).scale() = (s16) ((pulse_quot - (pulse_num >> 0x1F)) + 0x100);
                        } else if (t < 0x1E) {
                            pulse_rem = 0x1E - t;
                            pulse_sign = (s32) (pulse_rem << 8) >> 0x1F;
                            pulse_div = ((s32) (pulse_rem << 8) / 5) + ((s32) (s32) (pulse_rem << 8) >> 31);
                            nm::view::IntroLayerView(layer_base).scale() = (s16) ((pulse_div - pulse_sign) + 0x100);
                        } else {
                            nm::view::IntroLayerView(layer_base).scale() = 0x100;
                        }
                    }
                }
                break;
            case 19:
                if (layer_idx == 0) {
                    entry_t = nm::intro_entry_frames();
                    nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                    if (entry_t >= 9) {
                        cur_flags = (nm::view::IntroLayerView(layer_base).shown());
                        nm::view::IntroLayerView(layer_base).angle() = -0x12C;
                        nm::view::IntroLayerView(layer_base).shown() = (u8) (cur_flags | 0x80);
                    } else {
                        nm::view::IntroLayerView(layer_base).angle() = 0;
                    }
                } else {
                    entry_t_flash = nm::intro_entry_frames();
                    flash_div_hi = ((s32) nm::intro_entry_frames() / 3) + ((s32) (s32) nm::intro_entry_frames() >> 31);
                    flash_step = (s32) nm::intro_entry_frames() / 3;
                    flash_slot = flash_step & 3;
                    nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    if (flash_slot != 1) {
                        if (flash_slot != 3) {
                            nm::view::IntroLayerView(layer_base).scale() = 0x200;
                            if (layer_idx == 1) {
                                nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                            }
                        } else {
                            nm::view::IntroLayerView(layer_base).scale() = 0x400;
                            if (layer_idx == flash_slot) {
                                nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                            }
                        }
                    } else {
                        nm::view::IntroLayerView(layer_base).scale() = 0x400;
                        if (layer_idx == 2) {
                            nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        }
                    }
                }
                break;
            // Scenes 20-21 (and 30-31): spinning zoom background with layers sliding in from both sides.
            case 20:
            case 30:
                if (layer_idx == 0) {
                    apply_spin_zoom();
                } else if (layer_idx == 1) {
                    if (t < 0xF) {
                        target_x = (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x()) - ((0xF - t) << 5);
                    } else {
                        target_x = (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x());
                    }
                    nm::view::IntroLayerView(layer_base).x() = target_x;
                    nm::view::IntroLayerView(layer_base).scale() = 0x100;
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                } else if (layer_idx == 2) {
                    if (t < 0xF) {
                        target_x = (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x()) + ((0xF - t) << 5);
                    } else {
                        target_x = (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x());
                    }
                    nm::view::IntroLayerView(layer_base).x() = target_x;
                    nm::view::IntroLayerView(layer_base).scale() = 0x100;
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                } else {
                    nm::view::IntroLayerView(layer_base).loop_frame() = (s16) ((u16) (static_cast<u16>(nm::view::IntroLayerView(layer_base).loop_frame())) + 1);
                }
                break;
            case 21:
            case 31:
                if (layer_idx == 0) {
                    apply_spin_zoom();
                } else if ((layer_idx < 0) || (layer_idx >= 3)) {
                    anim_val = t + 0x200A;
                    if (nm::intro_scene() == 0x1F) {
                        anim_val = t + 0x600A;
                    }
                    nm::view::IntroLayerView(layer_base).frame() = anim_val;
                } else {
                    nm::view::IntroLayerView(layer_base).scale() = 0x100;
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                }
                break;
            // Scenes 22-29: cuts, horizontal drifts, wipes and zooming pans.
            case 22:
                if (layer_idx == 0) {
                    if (t >= 5) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    }
                } else if (layer_idx == 1) {
                    if (t < 5) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    }
                } else if (layer_idx == 2) {
                    pic_ref_l = (nm::view::IntroLayerView(layer_base).picture());
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    nm::view::IntroLayerView(layer_base).x() = (u16) ((nm::view::IntroPictureView(pic_ref_l).x()) - t_x4);
                } else if (layer_idx == 3) {
                    pic_ref_r = (nm::view::IntroLayerView(layer_base).picture());
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    nm::view::IntroLayerView(layer_base).x() = (u16) ((nm::view::IntroPictureView(pic_ref_r).x()) + t_x4);
                }
                break;
            case 23:
                if (t < 8) {
                    nm::view::IntroLayerView(layer_base).loop_frame() = (s16) (((8 - t) << 7) | 0x4000);
                    wipe_scale = 0x100;
                } else {
                    wipe_scale = (0x10 - t) << 5;
                    nm::view::IntroLayerView(layer_base).loop_frame() = 0;
                }
                nm::view::IntroLayerView(layer_base).scale() = wipe_scale;
                nm::view::IntroLayerView(layer_base).angle() = 0;
                break;
            case 24:
                if (layer_idx == 0) {
                    nm::view::IntroLayerView(layer_base).frame() = t;
                } else {
                    motion_layer = layer_base;
                    native::glc_set_intro_layer_motion(motion_layer, (s32) t);
                }
                break;
            case 25:
                nm::view::IntroLayerView(layer_base).frame() = t_x8;
                break;
            case 26:
            case 27:
            case 28:
                if (layer_idx == 0) {
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    nm::view::IntroLayerView(layer_base).angle() = (s16) (t_x4 + t);
                    nm::view::IntroLayerView(layer_base).scale() = (s16) (t_x8 + 0x100);
                } else {
                    sub_scene = nm::intro_scene();
                    if (sub_scene != 0x1A) {
                        if (sub_scene != 0x1B) {
                            base_x_pan = (nm::view::IntroPictureView(nm::view::IntroLayerView(layer_base).picture()).x());
                            nm::view::IntroLayerView(layer_base).scale() = 0x300;
                            nm::view::IntroLayerView(layer_base).x() = (u16) (base_x_pan + (t * 0x10));
                        } else {
                            nm::view::IntroLayerView(layer_base).angle() = 0;
                            nm::view::IntroLayerView(layer_base).scale() = (s16) (0x400 - (t << 5));
                        }
                    } else {
                        step_t = (t & 0xFC) + 4;
                        nm::view::IntroLayerView(layer_base).frame() = step_t;
                        step_t_y = (nm::view::IntroLayerView(layer_base).frame());
                        step_t_angle = (nm::view::IntroLayerView(layer_base).frame());
                        nm::view::IntroLayerView(layer_base).x() = (u16) (0x1C0 - (step_t * 0x10));
                        step_t_scale = (nm::view::IntroLayerView(layer_base).frame());
                        nm::view::IntroLayerView(layer_base).y() = (u16) ((step_t_y * 8) + 0x10);
                        nm::view::IntroLayerView(layer_base).angle() = (s16) ((step_t_angle * 0xA) - 0x96);
                        nm::view::IntroLayerView(layer_base).scale() = (s16) ((step_t_scale << 6) + 0x100);
                    }
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                }
                break;
            case 29:
                nm::view::IntroLayerView(layer_base).frame() = t;
                break;
            // Scenes 32-37: waving loop, fades and wide pans across the screen.
            case 32:
                if (layer_idx == 0) {
                    apply_spin_zoom();
                } else {
                    wave2_sin = native::math_sinf((f32) ((f64) t_x4 * *(P<f64> )nm::addr::f64_intro_wave2_freq));
                    wave_val = ((f64) wave2_sin * *(P<f64> )nm::addr::f64_intro_wave2_amp) + *(P<f64> )nm::addr::f64_intro_wave2_bias;
                    wave_scale = 0x100;
                    nm::view::IntroLayerView(layer_base).scale() = wave_scale;
                    nm::view::IntroLayerView(layer_base).angle() = 0;
                    nm::view::IntroLayerView(layer_base).loop_frame() = (s16) LIFT_TRUNC_W_D(wave_val);
                }
                break;
            case 33:
                if (t < 0xF) {
                    nm::view::IntroLayerView(layer_base).y_pos() = 0;
                } else {
                    nm::view::IntroLayerView(layer_base).y_pos() = (s16) ((s32) ((t - 0xF) * 0xFF) / 16);
                }
                break;
            case 34:
                if (layer_idx == 2) {
                    if (t < 0x23) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        pan_num = frame_x480_m35;
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        nm::view::IntroLayerView(layer_base).scale() = 0x400;
                        pan_num_sign = frame_x480_m35;
                        nm::view::IntroLayerView(layer_base).x() = (u16) (0x1E0 - (((pan_num / 25) + ((s32) pan_num >> 31)) - (pan_num_sign >> 0x1F)));
                    }
                } else if (t < 0x2D) {
                    if (t >= 0x1E) {
                        nm::view::IntroLayerView(layer_base).y_pos() = (s16) ((0x2D - t) * 0x10);
                        nm::view::IntroLayerView(layer_base).x() = 0xF0U;
                    } else {
                        if (t >= 0xF) {
                            if (layer_idx != 0) {
                                wipe_x = (t - 0xF) * 0x10;
                            } else {
                                wipe_x = 0x1E0 - ((t - 0xF) * 0x10);
                            }
                            nm::view::IntroLayerView(layer_base).x() = wipe_x;
                            nm::view::IntroLayerView(layer_base).y() = 0x78U;
                        } else if (layer_idx != 0) {
                            nm::view::IntroLayerView(layer_base).y() = (u16) t_x8;
                            nm::view::IntroLayerView(layer_base).x() = 0U;
                        } else {
                            nm::view::IntroLayerView(layer_base).y() = (u16) (0xF0 - t_x8);
                            nm::view::IntroLayerView(layer_base).x() = 0x1E0U;
                        }
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    }
                } else {
                    nm::view::IntroLayerView(layer_base).y_pos() = 0;
                }
                break;
            case 35:
            case 36:
            case 37:
                if (layer_idx != 0) {
                    nm::view::IntroLayerView(layer_base).y_pos() = 0;
                } else {
                    if (nm::intro_scene() == 0x24) {
                        pan_sub = t_x480 / 25;
                        pan_base = 0x1E0;
                    } else {
                        pan_sub = t_x480 >> 0x1F;
                        pan_base = (t_x480 / 25) + ((s32) t_x480 >> 31);
                    }
                    nm::view::IntroLayerView(layer_base).x() = (u16) (pan_base - pan_sub);
                    nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    nm::view::IntroLayerView(layer_base).scale() = 0x400;
                }
                break;
            // Scenes 38-43: late-starting frames, cross-fades, pop-ins, timed loops and the credits level.
            case 38:
                if (t >= 0x48) {
                    anim_val = (t - 0x48) << 5;
                    nm::view::IntroLayerView(layer_base).frame() = anim_val;
                } else {
                    nm::view::IntroLayerView(layer_base).frame() = 0;
                }
                break;
            case 39:
                if (t < 0x1E) {
                    nm::view::IntroLayerView(layer_base).frame() = 0;
                } else {
                    late_frame = static_cast<u16>(frame_m30);
                    nm::view::IntroLayerView(layer_base).frame() = (s16) late_frame;
                }
                target_x = 0x200 - t_x8;
                nm::view::IntroLayerView(layer_base).x() = target_x;
                nm::view::IntroLayerView(layer_base).scale() = 0x100;
                nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                break;
            case 40:
                if (layer_idx == 0) {
                    nm::view::IntroLayerView(layer_base).scale() = 0x300;
                    nm::view::IntroLayerView(layer_base).angle() = 0x64;
                    if (t < 0x28) {
                        if (t >= 0xA) {
                            fade_end = 0x28;
                            nm::view::IntroLayerView(layer_base).y_pos() = (s16) ((s32) ((fade_end - t) * 0xFF) / 30);
                        } else {
                            nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        }
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    }
                } else if (layer_idx == 1) {
                    nm::view::IntroLayerView(layer_base).scale() = 0x300;
                    nm::view::IntroLayerView(layer_base).angle() = -0x64;
                    if ((u32) (t - 5) < 0x28U) {
                        if (t >= 0xF) {
                            fade_end = 0x2D;
                            nm::view::IntroLayerView(layer_base).y_pos() = (s16) ((s32) ((fade_end - t) * 0xFF) / 30);
                        } else {
                            nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        }
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    }
                } else {
                    if (t < 0x14) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                    }
                    nm::view::IntroLayerView(layer_base).scale() = 0x200;
                }
                break;
            case 41:
                if (layer_idx == 0) {
                    nm::view::IntroLayerView(layer_base).angle() = 0x96;
                    if (t < 0x14) {
                        nm::view::IntroLayerView(layer_base).y_pos() = (s16) ((s32) ((0x14 - t) * 0xFF) / 20);
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    }
                } else {
                    before_pop_41 = t < 0x14;
                    if (layer_idx == 1) {
                        if (before_pop_41 != 0) {
                            nm::view::IntroLayerView(layer_base).y_pos() = 0;
                        } else {
                            nm::view::IntroLayerView(layer_base).y_pos() = 0x80;
                            if (t < 0x19) {
                                pop_scale = (frame_x256_m30 / 5) + 0x110;
                                nm::view::IntroLayerView(layer_base).scale() = pop_scale;
                            } else if (t < 0x1E) {
                                nm::view::IntroLayerView(layer_base).scale() = (s16) (((s32) ((0x1E - t) << 8) / 5) + 0x110);
                            } else {
                                pop_scale = 0x110;
                                nm::view::IntroLayerView(layer_base).scale() = pop_scale;
                            }
                        }
                        jitter_layer_pos();
                    } else if (before_pop_41 != 0) {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).y_pos() = 0xFF;
                        if (t < 0x1E) {
                            pulse_quot = (frame_x256_m20 / 10) + ((s32) frame_x256_m20 >> 31);
                            pulse_num = frame_x256_m20;
                            nm::view::IntroLayerView(layer_base).scale() = (s16) ((pulse_quot - (pulse_num >> 0x1F)) + 0x100);
                        } else if (t < 0x28) {
                            pulse_rem_41 = 0x28 - t;
                            pulse_sign = (s32) (pulse_rem_41 << 8) >> 0x1F;
                            pulse_div = ((s32) (pulse_rem_41 << 8) / 10) + ((s32) (s32) (pulse_rem_41 << 8) >> 31);
                            nm::view::IntroLayerView(layer_base).scale() = (s16) ((pulse_div - pulse_sign) + 0x100);
                        } else {
                            nm::view::IntroLayerView(layer_base).scale() = 0x100;
                        }
                    }
                }
                break;
            case 42:
                if (layer_idx == 0) {
                    if (t >= 0xA) {
                        next_loop = (u16) (static_cast<u16>(nm::view::IntroLayerView(layer_base).loop_frame())) + 1;
                        nm::view::IntroLayerView(layer_base).loop_frame() = next_loop;
                        if ((s32) (s16) next_loop >= 0x2F) {
                            nm::view::IntroLayerView(layer_base).loop_frame() = 0x2E;
                        }
                    } else {
                        nm::view::IntroLayerView(layer_base).loop_frame() = -1;
                    }
                } else if (layer_idx == 1) {
                    if (t < 0x14) {
                        nm::view::IntroLayerView(layer_base).loop_frame() = 0;
                    } else {
                        nm::view::IntroLayerView(layer_base).loop_frame() = (s16) ((u16) (static_cast<u16>(nm::view::IntroLayerView(layer_base).loop_frame())) + 1);
                    }
                    if (t < 0x80) {
                        nm::view::IntroLayerView(layer_base).scale() = t;
                    } else {
                        nm::view::IntroLayerView(layer_base).scale() = 0x80;
                    }
                    end_t = t - 0x82;
                    if (end_t < 8U) {
                        nm::view::IntroLayerView(layer_base).frame() = (s16) end_t;
                    } else {
                        nm::view::IntroLayerView(layer_base).frame() = 0;
                    }
                } else if (t >= 0x82) {
                    anim_val = t - 0x82;
                    nm::view::IntroLayerView(layer_base).frame() = anim_val;
                } else {
                    nm::view::IntroLayerView(layer_base).frame() = 0;
                }
                break;
            case 43:
                credits_level = nm::ref<s16>(nm::addr::intro_credits_level);
                if (credits_level != 0) {
                    nm::view::IntroLayerView(layer_base).frame() = (s16) ((s32) (credits_level * 0xFF) / 10);
                } else {
                    nm::view::IntroLayerView(layer_base).frame() = 0;
                }
                break;
            default:
                break;
            }
        }
        layer_idx += 1;
        layer_base += 0xF0;
    } while (layer_idx < 4);
}

// func_801196E8 (draw_card_page_panel)
// Draws the card page's top panel: three stepped title bars with their tag icons and centred texts
// (card name, subtitle and venue), a divider with two icons, and the row of fifteen match slots with
// the current match highlighted and numbered. Advances *arg0. One label pointer arrives in register s8.
void impl_draw_card_page_panel(P<P<void>> arg0) {
    u32 dl_cur = *P<u32>(arg0.a);
    s32 row_y = 0x14;
    s32 cur_pal;
    s32 rect_x0;
    s32 rect_y0_b;
    s32 rect_x0_b;
    s32 rect_y1_b;
    s32 cur_tex;
    s32 rect_x1;
    s32 rect_x1_b;
    s32 rect_off;
    s32 text_y;
    s32 bar_x0_bits;
    s32 cur_row_y;
    s32 rect_y0;
    s32 rect_y1;
    s32 slot_x0;
    s32 label_str;
    s32 slot_center;
    s32 slot_left_cur;
    s32 slot_right_cur;
    s32 slot_left_prev;
    s32 slot_right_next;
    s32 row_idx;
    s32 icon_idx;
    s32 match_idx;
    s32 bar_bottom;
    s32 bar_right;
    s32 icon_off;
    s32 cur_match;
    u32 bar_y0_bits;
    u32 bar_y1_bits;
    s32 match_count;
    P<void> rect_ptr;
    P<void> dl_start;
    P<void> dl_row;
    P<void> dl_text_col;
    P<void> dl_div_col;
    P<void> dl_icon_cc;
    P<void> dl_icon;

    label_str = 0;
    bar_right = 0xA0;
    bar_bottom = 0x17;
    dl_start = P<void>(dl_cur);
    row_idx = 0;
    (*P<s32>(dl_start)) = 0xFB000000;
    nm::view::EffectSegmentLinkView(dl_start).prev() = 0xFF;
    nm::view::EffectSegmentLinkView(dl_start).next() = 0xE200001C;
    nm::view::EffectSegmentLinkView(dl_start).parent() = 0x504240;
    dl_cur = (dl_start + 0x10).a;
    // Three title rows: a shaded bar quad, its end-cap picture and tag icon, then the row's text.
    do {
        dl_row = P<void>(dl_cur);
        nm::view::GfxView(dl_row)[0].w0() = 0xFC51FEA3;
        nm::view::GfxView(dl_row)[0].w1() = 0x44FE773B;
        nm::view::GfxView(dl_row)[1].w0() = 0xE200001C;
        nm::view::GfxView(dl_row)[1].w1() = 0x504240;
        nm::view::GfxView(dl_row)[2].w0() = 0xDE000000;
        nm::view::GfxView(dl_row)[2].w1() = 0xF3748;
        nm::view::GfxView(dl_row)[3].w0() = 0xFA000000;
        nm::view::GfxView(dl_row)[3].w1() = -0x80;
        nm::view::GfxView(dl_row)[4].w0() = 0x02100000;
        nm::view::GfxView(dl_row)[4].w1() = -0x80;
        nm::view::GfxView(dl_row)[5].w1() = -0x80;
        nm::view::GfxView(dl_row)[5].w0() = 0x02100002;
        nm::view::GfxView(dl_row)[6].w1() = -0x80;
        nm::view::GfxView(dl_row)[6].w0() = 0x02100004;
        nm::view::GfxView(dl_row)[7].w0() = 0x02100006;
        nm::view::GfxView(dl_row)[7].w1() = -0x80;
        nm::view::GfxView(dl_row)[8].w0() = 0x02180000;
        cur_row_y = row_y;
        bar_x0_bits = (bar_right - 0xA) << 0x12;
        bar_y0_bits = (u32) (cur_row_y << 0x12) >> 0x10;
        nm::view::GfxView(dl_row)[8].w1() = (s32) (bar_y0_bits | bar_x0_bits);
        nm::view::GfxView(dl_row)[9].w1() = (s32) (bar_y0_bits | 0x07800000);
        bar_y1_bits = (u32) (bar_bottom << 0x12) >> 0x10;
        nm::view::GfxView(dl_row)[9].w0() = 0x02180002;
        nm::view::GfxView(dl_row)[10].w0() = 0x02180004;
        nm::view::GfxView(dl_row)[10].w1() = (s32) (bar_y1_bits | bar_x0_bits);
        nm::view::GfxView(dl_row)[11].w0() = 0x02180006;
        nm::view::GfxView(dl_row)[11].w1() = (s32) (bar_y1_bits | 0x07800000);
        nm::view::GfxView(dl_row)[12].w1() = 0x604;
        nm::view::GfxView(dl_row)[12].w0() = 0x07000206;
        nm::view::GfxView(dl_row)[13].w0() = 0xE7000000;
        nm::view::GfxView(dl_row)[13].w1() = 0;
        nm::view::GfxView(dl_row)[14].w0() = 0xFC5196A3;
        nm::view::GfxView(dl_row)[14].w1() = 0x112CFE7F;
        nm::view::GfxView(dl_row)[15].w0() = 0xFA000000;
        nm::view::GfxView(dl_row)[15].w1() = 0xFF;
        dl_cur = (dl_row + 0x80).a;
        native::gea_draw_screen_picture_dl(dl_cur, 0x4846, 0, bar_bottom - 6, bar_right, bar_bottom + 6, 0xFF);
        native::gea_draw_screen_picture_dl(dl_cur, (s32) (*P<u16>(P<void>(nm::addr::tag_icon_picture_table + static_cast<u32>((row_idx * 2))))), bar_right - 0x50, bar_bottom - 0xA, bar_right - 0xF, bar_bottom + 5, 0xFF);
        if (row_idx != 1) {
            if (row_idx >= 2) {
                if (row_idx == 2) {
                    label_str = nm_arg<s32>(native::mn_entry_in_table_80069798((s32) nm::card_venue()));
                }
            } else if (row_idx == 0) {
                label_str = nm::addr::card_presets;
            }
        } else {
            label_str = nm::addr::card_preset_subtitle;
        }
        text_y = row_y;
        bar_right += 0x2D;
        dl_text_col = P<void>(dl_cur);
        bar_bottom += 0xF;
        row_idx += 1;
        row_y = text_y + 0xF;
        (*P<s32>(dl_text_col)) = 0xFA000000;
        (*P<s32>(P<void>(dl_text_col) + 4)) = 0x6FFFFF;
        dl_cur = (dl_text_col + 8).a;
        native::ssd_draw_text_centred_scaled_dl(dl_cur, label_str, 0x136, text_y, 0xFF, 0x30, 0x118, 0xD);
    } while (row_idx < 3);
    // Divider strip, then the two panel icons drawn as textured quads at their table rectangles.
    icon_idx = 0;
    dl_div_col = P<void>(dl_cur);
    (*P<s32>(dl_div_col)) = 0xFA000000;
    (*P<s32>(P<void>(dl_div_col) + 4)) = 0xFF;
    dl_cur = (dl_div_col + 8).a;
    native::gea_draw_screen_picture_dl(dl_cur, 0x4847, 0, 0x4E, 0x1E0, 0x5A, 0xFF);
    dl_icon_cc = P<void>(dl_cur);
    (*P<s32>(dl_icon_cc)) = 0xFC5196A3;
    (*P<s32>(P<void>(dl_icon_cc) + 4)) = 0x112CFE7F;
    dl_cur = (dl_icon_cc + 8).a;
    icon_off = 0 * 2;
    do {
        const nm::PictureData icon_pd = native::menu_text_picture_data_native((s32) (*P<u16>(P<void>(nm::addr::menu_icon_picture_table + static_cast<u32>(icon_off)))));
        if (icon_pd.picture != 0) {
            dl_icon = P<void>(dl_cur);
            cur_pal = icon_pd.palette;
            cur_tex = icon_pd.pixels;
            nm::view::MatchObjectView(dl_icon).holder() = 0xFD100000;
            nm::view::MatchObjectView(dl_icon).kind() = cur_pal;
            nm::view::MatchObjectView(dl_icon).held_by() = 0xE8000000;
            nm::view::MatchObjectView(dl_icon).last_holder() = 0;
            nm::view::MatchObjectView(dl_icon).climber_side_0() = 0x07000000;
            nm::view::MatchObjectView(dl_icon).link_10() = 0xF5000100;
            nm::view::MatchObjectView(dl_icon).climber_side_1() = 0xE6000000;
            nm::view::MatchObjectView(dl_icon).tip_count() = 0;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::flags)) = 0xF0000000;
            nm::view::MatchObjectView(dl_icon).wobble_time() = 0x0703C000;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::wobble_x)) = 0xE7000000;
            nm::view::MatchObjectView(P<void>(dl_icon)).wobble_y() = 0.0f;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::wobble_z)) = 0xFD500000;
            nm::view::MatchObjectView(dl_icon).kept_angle_34() = cur_tex;
            nm::view::MatchObjectView(dl_icon).kept_angle_38() = 0xF5500000;
            nm::view::MatchObjectView(dl_icon).kept_angle_3c() = 0x07080200;
            nm::view::MatchObjectView(dl_icon).kept_angle_40() = 0xE6000000;
            nm::view::MatchObjectView(P<void>(dl_icon)).x() = 0.0f;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::y)) = 0xF3000000;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::z)) = 0x0703F800;
            nm::view::MatchObjectView(dl_icon).angle_50() = 0xE7000000;
            nm::view::MatchObjectView(dl_icon).angle_54() = 0;
            nm::view::MatchObjectView(dl_icon).angle_58() = 0xF5400200;
            nm::view::MatchObjectView(dl_icon).angle_5c() = 0x80200;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::velocity_x)) = 0xF2000000;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::velocity_y)) = 0x3C03C;
            nm::view::MatchObjectView(dl_icon).spin_6c() = nm::addr::menu_frame_quad_vertices;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::velocity_z)) = 0x01004008;
            rect_off = icon_idx * 0x10;
            nm::view::MatchObjectView(dl_icon).spin_70() = 0x02180000;
            rect_ptr = rect_off + nm::addr::menu_panel_rect_table;
            rect_y0 = (nm::view::MenuFrameRectView(rect_ptr).bottom());
            rect_x0 = (*P<s32>((nm::addr::menu_panel_rect_table + rect_off)));
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::spin)) = 0x02180002;
            nm::view::MatchObjectView(dl_icon).spin_74() = (s32) (((u32) (rect_y0 << 0x12) >> 0x10) | (rect_x0 << 0x12));
            rect_y0_b = (nm::view::MenuFrameRectView(rect_ptr).bottom());
            rect_x1 = (nm::view::MenuFrameRectView(rect_ptr).left());
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::unknown_80)) = 0x02180004;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::gravity)) = (s32) (((u32) (rect_y0_b << 0x12) >> 0x10) | (rect_x1 << 0x12));
            rect_y1 = (nm::view::MenuFrameRectView(rect_ptr).right());
            rect_x0_b = (*P<s32>((nm::addr::menu_panel_rect_table + rect_off)));
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::spin_step_88)) = 0x02180006;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::unknown_84)) = (s32) (((u32) (rect_y1 << 0x12) >> 0x10) | (rect_x0_b << 0x12));
            rect_y1_b = (nm::view::MenuFrameRectView(rect_ptr).right());
            rect_x1_b = (nm::view::MenuFrameRectView(rect_ptr).left());
            nm::view::MatchObjectView(dl_icon).spin_step_90() = 0x02140000;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::spin_step_8c)) = (s32) (((u32) (rect_y1_b << 0x12) >> 0x10) | (rect_x1_b << 0x12));
            nm::view::MatchObjectView(dl_icon).spin_94() = 0;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::effect_speed_9c)) = 0x02000000;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::effect_speed_98)) = 0x02140002;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::effect_speed_a0_step)) = 0x200;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::effect_speed_a0)) = 0x02140004;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::kept_x)) = 0x02140006;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::kept_y)) = 0x02000200;
            (*P<s32>(P<void>(dl_icon) + 0xB4)) = 0x604;
            (*P<s32>(P<void>(dl_icon) + nm::field::MatchObject::kept_z)) = 0x07000206;
            (*P<s32>(P<void>(dl_icon) + 0xB8)) = 0xE7000000;
            (*P<s32>(P<void>(dl_icon) + 0xBC)) = 0;
            dl_cur = (dl_icon + 0xC0).a;
        }
        icon_idx += 1;
        icon_off = icon_idx * 2;
    } while (icon_idx < 2);
    // Fifteen match slots: the current one is drawn larger with its place text; earlier slots are solid,
    // later ones dimmed when beyond the number of matches on the card.
    match_idx = 0;
    slot_right_next = 0x69;
    slot_left_prev = 0x4B;
    slot_right_cur = 0x6E;
    slot_left_cur = 0x46;
    slot_center = 0x5A;
    do {
        cur_match = nm::card_current_match();
        if (match_idx == cur_match) {
            native::gea_draw_screen_picture_dl(dl_cur, 0x4858, slot_left_cur, 0x3C, slot_right_cur, 0x4C, 0xFF);
            slot_right_next += 0x16;
            native::ssd_draw_text_centred_scaled_dl(dl_cur, native::eng_place_text((s32) nm::card_current_match()), slot_center, 0x44, 0xFF, 0x30, 0x26, 0xC);
        } else {
            s32 slot_x1;
            s32 slot_y1;
            u8 slot_alpha;
            if (match_idx < cur_match) {
                slot_x0 = slot_left_prev;
                slot_x1 = slot_center;
                slot_y1 = 0x40;
                slot_alpha = 0xFFu;
            } else {
                match_count = nm::card_match_count();
                slot_x0 = slot_center;
                slot_x1 = slot_right_next;
                slot_y1 = 0x40;
                slot_alpha = static_cast<u8>((-(match_idx < (s32) match_count) & 0xFF) | 0x80);
            }
            slot_right_next += 0x16;
            native::gea_draw_screen_picture_dl(dl_cur, 0x4858, slot_x0, 0x48, slot_x1, slot_y1, slot_alpha);
        }
        slot_left_prev += 0x16;
        slot_right_cur += 0x16;
        slot_left_cur += 0x16;
        match_idx += 1;
        slot_center += 0x16;
    } while (match_idx < 0xF);
    *arg0 = P<void>(dl_cur);
}

// func_8011CE80 (draw_menu_picture_in_span)
// Draws a text picture across the horizontal span [x0, x1] and vertical span [y0, y1],
// treating the text as at least arg5 texels wide. A narrow picture is drawn as one quad; a wide one
// is cut into strips with their own vertices starting at vertex slot arg4. Returns the number of
// vertices used (4 for the single quad), or 0 for a missing picture or too many strips. Advances dl.
s32 impl_draw_menu_picture_in_span_dl(u32& dl, P<void> arg1, s32 x0, s32 x1, s32 y0, s32 y1, s32 arg4, s32 arg5) {
    s32 split_x[8];
    u32 dl_cur = dl;
    if (arg1 == NULL) {
        return 0;
    }
    {
        ArcadeMenuNameTag tag{};
        if (arcade_name_art_lookup_pic(static_cast<s32>(arg1.a), &tag)) {
            const std::filesystem::path menu_art = arcade_name_art_menu(tag.sup, tag.costume, tag.is_short);
            if (!menu_art.empty()) {
                arcade_hd::OverlayCmd c;
                c.path = menu_art;
                arcade_name_art_fit_rect(float(x0), float(x1), float(y0), float(y1),
                                         arcade_name_art_png_aspect(menu_art), 0,
                                         &c.x0, &c.x1, &c.y0, &c.y1);
                c.alpha = 1.0f;
                c.rgb = 1.0f;
                c.flags = arcade_hd::USE_RSP_MTX;
                nm::view::GfxView(dl_cur).w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                nm::view::GfxView(dl_cur).w1_u() = arcade_view_queue_hd_overlay(c);
                dl = dl_cur + 8u;
                return 0;
            }
        }
    }
    // Strip width: 128 texels, or 112 for tall text.
    s32 pic_w = (nm::view::TextTextureView(arg1).width());
    s32 span_w = arg5;
    if (span_w < pic_w) {
        span_w = pic_w;
    }
    s32 pic_h = (nm::view::TextTextureView(arg1).height());
    s32 vtx_count = 4;
    s32 strip_w = 0x80;
    if (pic_h >= 0x14) {
        strip_w = 0x70;
    }
    // Fits in one tile: load the whole texture and draw a single quad.
    if ((nm::view::TextTextureView(arg1).pitch()) < strip_w) {
        P<s32> dl_start(dl_cur);
        (*P<s32>(dl_start)) = 0xFD500000;
        s32 tex_addr = (static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(arg1).picture()).a));
        nm::view::GfxView(dl_start)[1].w0() = 0xF5500000;
        nm::view::GfxView(dl_start)[1].w1() = 0x07000000;
        nm::view::GfxView(dl_start)[2].w0() = 0xE6000000;
        nm::view::GfxView(dl_start)[3].w0() = 0xF3000000;
        nm::view::GfxView(dl_start)[2].w1() = 0;
        nm::view::GfxView(dl_start)[0].w1() = (s32) (tex_addr - 0x80000000);
        s32 tex_stride = (nm::view::TextTextureView(arg1).pitch());
        P<s32> dl_load_blk = dl_start + 0x18;
        dl_cur = (dl_start + 0x20).a;
        s32 stride_adj = tex_stride;
        if (tex_stride < 0) {
            stride_adj = tex_stride + 0xF;
        }
        s32 row_qwords = stride_adj >> 4;
        s32 dxt_num = 0x800;
        if (row_qwords > 0) {
            dxt_num = row_qwords + 0x7FF;
        }
        s32 tex_w = (nm::view::TextTextureView(arg1).pitch());
        s32 texels_m1 = ((s32) ((tex_w * (nm::view::TextTextureView(arg1).height())) + 3) >> 2) - 1;
        if (texels_m1 >= 0x800) {
            texels_m1 = 0x7FF;
        }
        s32 tex_w_adj = tex_w;
        if (tex_w < 0) {
            tex_w_adj = tex_w + 0xF;
        }
        s32 dxt_qwords = tex_w_adj >> 4;
        s32 dxt;
        if (dxt_qwords <= 0) {
            dxt = dxt_num & 0xFFF;
        } else {
            LIFT_DIV_CHECK(dxt_num, dxt_qwords);
            dxt = LIFT_DIV(dxt_num, dxt_qwords) & 0xFFF;
        }
        P<s32> dl_tile(dl_cur);
        (*P<s32>(P<void>(dl_load_blk) + 4)) = (s32) (((texels_m1 & 0xFFF) << 0xC) | 0x07000000 | dxt);
        (*P<s32>(dl_tile)) = 0xE7000000;
        (nm::view::GfxView(dl_tile).w1()) = 0;
        u32 tile_w_u16 = (u16) (static_cast<u16>(nm::view::TextTextureView(arg1).pitch()));
        (nm::view::GfxView(dl_tile)[2].w0()) = 0xF2000000;
        (nm::view::GfxView(dl_tile)[1].w1()) = 0;
        (nm::view::GfxView(dl_tile)[1].w0()) = (s32) (((((s32) (((s32) (tile_w_u16 << 0x10) >> 0x11) + 7) >> 3) & 0x1FF) << 9) | 0xF5400000);
        s32 tile_w_s16 = (nm::view::TextTextureView(arg1).pitch());
        dl_cur = (dl_tile + 0x18).a;
        (nm::view::GfxView(dl_tile)[2].w1()) = (s32) (((((tile_w_s16 - 1) * 4) & 0xFFF) << 0xC) | ((((nm::view::TextTextureView(arg1).height()) - 1) * 4) & 0xFFF));
        native::tfs_draw_quad_from_spans_dl(dl_cur, x0, x1, y0, y1, 0, 0, span_w, (nm::view::TextTextureView(arg1).height()) - 1);
        dl = dl_cur;
        return 4;
    }
    // Work out the screen x of each strip boundary (at most eight strips).
    s32 strip_u = strip_w;
    s32 strip_idx = 0;
    if (strip_u < pic_w) {
        for (;;) {
            s32 split_num = (x1 - x0) * strip_u;
            LIFT_DIV_CHECK(split_num, span_w);
            split_x[strip_idx] = x0 + LIFT_DIV(split_num, span_w);
            strip_idx += 1;
            strip_u += strip_w;
            vtx_count += 2;
            if (strip_idx >= 8) {
                return 0;
            }
            if (strip_u >= (nm::view::TextTextureView(arg1).width())) {
                break;
            }
        }
    }
    // Load the vertex buffer and emit the two left-edge vertices.
    s32 end_num = (x1 - x0) * (s32) (nm::view::TextTextureView(arg1).width());
    LIFT_DIV_CHECK(end_num, span_w);
    P<s32> dl_vtx(dl_cur);
    s32 vtx_base = nm::menu_vertex_cursor();
    s32 total_vtx = vtx_count;
    dl_cur = (dl_vtx + 8).a;
    (*P<s32>(dl_vtx)) = ((total_vtx & 0xFF) << 0xC) | ((((arg4 + total_vtx) & 0x7F) * 2) | 0x01000000);
    s32 end_x = x0 + LIFT_DIV(end_num, span_w);
    s32 vtx_phys = native::os_virtual_to_physical(vtx_base);
    s32 vtx_tl = nm::menu_vertex_cursor();
    (*P<s32>(P<void>(dl_vtx) + 4)) = vtx_phys;
    nm::menu_vertex_cursor() = (s32) (vtx_tl + 0x10);
    native::ovl_init_sprite_rect(vtx_tl, x0, y0, 0, 0);
    s32 vtx_bl = nm::menu_vertex_cursor();
    s32 bl_h = (nm::view::TextTextureView(arg1).height());
    nm::menu_vertex_cursor() = (s32) (vtx_bl + 0x10);
    s32 cur_u = 0;
    native::ovl_init_sprite_rect(vtx_bl, x0, y1, 0, bl_h - 1);
    s32 emitted_vtx = 4;
    strip_idx = 0;
    // Each full strip: load its tile, emit two triangles (wound the other way for style bit 2) and the next vertex pair.
    if (vtx_count > 4) {
        s32 base_vtx_2 = arg4 * 2;
        s32 v1_idx = base_vtx_2 + 2;
        s32 v3_idx = base_vtx_2 + 6;
        s32 v2_idx = base_vtx_2 + 4;
        s32 v0_idx = base_vtx_2;
        do {
            s32 tile_u0 = cur_u - (cur_u != 0);
            cur_u += strip_w;
            native::gcf_load_texture_tile_dl(dl_cur, (static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(arg1).picture()).a)), 0, (s32) (nm::view::TextTextureView(arg1).pitch()), tile_u0, 0, cur_u + 1, (s32) (nm::view::TextTextureView(arg1).height()));
            P<s32> dl_tri(dl_cur);
            dl_cur = (dl_tri + 8).a;
            s32 tri2_hi;
            s32 tri2_last;
            if ((nm::view::TextTextureView(arg1).style()) & 2) {
                s32 flip_tri_hi = (v2_idx & 0xFF) << 0x10;
                s32 flip_v1 = v1_idx & 0xFF;
                tri2_hi = flip_tri_hi | (flip_v1 << 8);
                (*P<s32>(dl_tri)) = flip_tri_hi | ((v0_idx & 0xFF) << 8) | flip_v1 | 0x07000000;
                tri2_last = v3_idx & 0xFF;
            } else {
                s32 norm_tri_hi = (v0_idx & 0xFF) << 0x10;
                s32 norm_v3 = v3_idx & 0xFF;
                tri2_hi = norm_tri_hi | (norm_v3 << 8);
                (*P<s32>(dl_tri)) = norm_tri_hi | ((v2_idx & 0xFF) << 8) | norm_v3 | 0x07000000;
                tri2_last = v1_idx & 0xFF;
            }
            (*P<s32>(P<void>(dl_tri) + 4)) = (s32) (tri2_hi | tri2_last);
            s32 cur_split_x = split_x[strip_idx];
            v1_idx += 4;
            s32 vtx_mid_t = nm::menu_vertex_cursor();
            v3_idx += 4;
            nm::menu_vertex_cursor() = (s32) (vtx_mid_t + 0x10);
            v2_idx += 4;
            v0_idx += 4;
            native::ovl_init_sprite_rect(vtx_mid_t, cur_split_x, y0, cur_u, 0);
            s32 mid_h = (nm::view::TextTextureView(arg1).height());
            s32 vtx_mid_b = nm::menu_vertex_cursor();
            emitted_vtx += 2;
            nm::menu_vertex_cursor() = (s32) (vtx_mid_b + 0x10);
            native::ovl_init_sprite_rect(vtx_mid_b, cur_split_x, y1, cur_u, mid_h - 1);
            strip_idx += 1;
            arg4 += 2;
        } while (emitted_vtx < vtx_count);
    }
    // Last strip: load the remaining tile, emit its triangles and the two right-edge vertices.
    native::gcf_load_texture_tile_dl(dl_cur, (static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(arg1).picture()).a)), 0, (s32) (nm::view::TextTextureView(arg1).pitch()), static_cast<s32>(cur_u - (cur_u != 0)), 0, (s32) (nm::view::TextTextureView(arg1).width()), (s32) (nm::view::TextTextureView(arg1).height()));
    P<s32> dl_last_tri(dl_cur);
    dl_cur = (dl_last_tri + 8).a;
    s32 last_tri2_hi;
    s32 last_tri2_v;
    if ((nm::view::TextTextureView(arg1).style()) & 2) {
        s32 last_flip_hi = (((arg4 + 2) * 2) & 0xFF) << 0x10;
        s32 last_flip_v1 = ((arg4 + 1) * 2) & 0xFF;
        last_tri2_hi = last_flip_hi | (last_flip_v1 << 8);
        (*P<s32>(dl_last_tri)) = last_flip_hi | ((arg4 << 9) & 0xFE00) | last_flip_v1 | 0x07000000;
        last_tri2_v = arg4 + 3;
    } else {
        s32 last_norm_hi = ((arg4 * 2) & 0xFF) << 0x10;
        s32 last_norm_v3 = ((arg4 + 3) * 2) & 0xFF;
        last_tri2_hi = last_norm_hi | (last_norm_v3 << 8);
        (*P<s32>(dl_last_tri)) = last_norm_hi | (((arg4 + 2) << 9) & 0xFE00) | last_norm_v3 | 0x07000000;
        last_tri2_v = arg4 + 1;
    }
    (*P<s32>(P<void>(dl_last_tri) + 4)) = (s32) (last_tri2_hi | ((last_tri2_v * 2) & 0xFF));
    s32 vtx_tr = nm::menu_vertex_cursor();
    s32 tr_w = (nm::view::TextTextureView(arg1).width());
    nm::menu_vertex_cursor() = (s32) (vtx_tr + 0x10);
    native::ovl_init_sprite_rect(vtx_tr, end_x, y0, tr_w - 1, 0);
    s32 vtx_br = nm::menu_vertex_cursor();
    s32 br_h = (nm::view::TextTextureView(arg1).height());
    s32 br_w = (nm::view::TextTextureView(arg1).width());
    nm::menu_vertex_cursor() = (s32) (vtx_br + 0x10);
    native::ovl_init_sprite_rect(vtx_br, end_x, y1, br_w - 1, br_h - 1);
    dl = dl_cur;
    return vtx_count;
}

s32 impl_draw_menu_picture_in_span(P<P<s32>> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5) {
    if (arg1 == NULL) {
        return 0;
    }
    u32 dl = *P<u32>(arg0.a);
    s32 x0 = *P<s32>(static_cast<u32>(arg2));
    s32 x1 = *P<s32>(static_cast<u32>(arg2) + 4u);
    s32 y0 = *P<s32>(static_cast<u32>(arg3));
    s32 y1 = *P<s32>(static_cast<u32>(arg3) + 4u);
    s32 ret = impl_draw_menu_picture_in_span_dl(dl, arg1, x0, x1, y0, y1, arg4, arg5);
    *P<u32>(arg0.a) = dl;
    return ret;
}

// func_8011E2B4 (draw_scroll_bar)
// Draws a vertical scroll bar inside the box [x0, x1] x [y0, y1]: a track, a thumb
// sized and placed for arg2 visible items starting at arg1 out of arg3, and up/down arrows that are
// drawn only when there is more to scroll that way. Nothing is drawn for an empty list. Advances dl.
void impl_draw_scroll_bar_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 x0, s32 x1, s32 y0, s32 y1) {
    u32 dl_cur = dl;
    if (((arg3 == 0) | (arg2 == 0)) == 0) {
        s32 pic_ok = native::gta_load_menu_picture_block_dl(dl_cur, 0x4592);
        if (pic_ok != 0) {
            // Track geometry: the arrows take one bar-width at each end when there is room.
            s32 bar_bottom = y1;
            s32 bar_top = y0;
            s32 bar_width = x1 - x0;
            s32 track_top = bar_bottom;
            s32 track_bottom;
            if ((bar_bottom - bar_top) < bar_width) {
                track_bottom = bar_top;
            } else {
                track_top = bar_top + bar_width;
                track_bottom = bar_bottom - bar_width;
            }
            s32 track_len = track_bottom - track_top;
            s32 thumb_start_num = track_len * arg1;
            LIFT_DIV_CHECK(thumb_start_num, arg3);
            s32 page_end = arg1 + arg2;
            s32 thumb_end_num = track_len * page_end;
            LIFT_DIV_CHECK(thumb_end_num, arg3);
            // Vertices for the track, thumb and both arrows (with menu wobble applied to the arrows).
            P<void> dl_vtx(dl_cur);
            s32 vtx_base = nm::menu_vertex_cursor();
            dl_cur += 8u;
            (*P<s32>(dl_vtx)) = 0x01010020;
            s32 vtx_phys = native::os_virtual_to_physical(vtx_base);
            s32 vtx_track = nm::menu_vertex_cursor();
            (*P<s32>(P<void>(dl_vtx) + 4)) = vtx_phys;
            nm::menu_vertex_cursor() = (s32) (vtx_track + 0x10);
            native::awa_fill_quad_vertices(vtx_track, x0, track_top, x1, static_cast<u16>(track_bottom), 0x20, 0, 0x2F, 0xF);
            s32 vtx_thumb = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = (s32) (vtx_thumb + 0x40);
            native::awa_fill_quad_vertices(P<void>(vtx_thumb + 0x30), x0, static_cast<s32>(track_top + LIFT_DIV(thumb_start_num, arg3)), x1, static_cast<u16>(track_top + LIFT_DIV(thumb_end_num, arg3)), 0x10, 0, 0x1F, 0xF);
            s32 wobble_cnt = nm::wobble_counter();
            nm::menu_vertex_cursor() = (s32) (nm::menu_vertex_cursor() + 0x30);
            s32 p3 = wobble_cnt - 3;
            s32 p4 = p3 - 1;
            s32 wx0 = x0 - *P<s32>(nm::addr::wobble_table + (u32)((wobble_cnt & 0xF) * 4));
            s32 wx1 = x1 + *P<s32>(nm::addr::wobble_table + (u32)((p3 & 0xF) * 4));
            s32 wy0 = y0 - *P<s32>(nm::addr::wobble_table + (u32)((p4 & 0xF) * 4));
            s32 wy1 = y1 + *P<s32>(nm::addr::wobble_table + (u32)(((p4 - 3) & 0xF) * 4));
            s32 vtx_up_arrow = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = (s32) (vtx_up_arrow + 0x10);
            native::awa_fill_quad_vertices(vtx_up_arrow, wx0, wy0, wx1, static_cast<u16>(track_top), 0, 0, 0xF, 0xF);
            s32 vtx_dn_arrow = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = (s32) (vtx_dn_arrow + 0x40);
            native::awa_fill_quad_vertices(P<void>(vtx_dn_arrow + 0x30), wx0, track_bottom, wx1, static_cast<u16>(wy1), 0x30, 0, 0x3F, 0xF);
            // Triangles: track and thumb always, an arrow only when scrolling that way is possible.
            P<void> dl_tris(dl_cur);
            nm::menu_vertex_cursor() = (s32) (nm::menu_vertex_cursor() + 0x30);
            dl_cur += 0x10u;
            (nm::view::OSIoMesgView(dl_tris).hdr_pri()) = 0x604;
            (*P<s32>(dl_tris)) = 0x07000206;
            (*P<s32>(P<void>(dl_tris) + 8)) = 0x07080A0E;
            (nm::view::OSIoMesgView(dl_tris).hdr_ret_queue()) = 0x80E0C;
            if (arg1 != 0) {
                (*P<s32>(P<void>(dl_tris) + 0x10)) = 0x07101216;
                (*P<s32>(P<void>(dl_tris) + 0x14)) = 0x101614;
                dl_cur += 8u;
            }
            if (page_end < arg3) {
                P<void> dl_dn_tri(dl_cur);
                dl_cur += 8u;
                (*P<s32>(dl_dn_tri)) = 0x07181A1E;
                (*P<s32>(P<void>(dl_dn_tri) + 4)) = 0x181E1C;
            }
            dl = dl_cur;
        }
    }
}

void impl_draw_scroll_bar(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3, P<void> arg4, P<void> arg5) {
    if (((arg3 == 0) | (arg2 == 0)) != 0) {
        return;
    }
    u32 dl = *P<u32>(arg0.a);
    s32 x0 = *P<s32>(arg4);
    s32 x1 = *P<s32>(P<void>(arg4) + 4);
    s32 y0 = *P<s32>(arg5);
    s32 y1 = *P<s32>(P<void>(arg5) + 4);
    impl_draw_scroll_bar_dl(dl, arg1, arg2, arg3, x0, x1, y0, y1);
    *arg0 = P<void>(dl);
}

// Host-span mirror of agm_fill_white_black_quad_from_spans.
void fill_white_black_quad_xy(u32 v, s32 x0_i, s32 x1_i, s32 y0_i, s32 y1_i, s32 arg3, s32 arg4, s32 arg5, s32 arg6) {
    u16 x0 = static_cast<u16>(x0_i);
    u16 x1 = static_cast<u16>(x1_i);
    u16 y0 = static_cast<u16>(y0_i);
    u16 y1 = static_cast<u16>(y1_i);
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

// func_80121BA0 (draw_keyboard_panel_row)
// Draws one row of the keyboard (text entry) panel: the label background, the entry field with one
// cell per character, the caret highlight, the entered text and the field's label. The row's flags
// choose the field and its label text. Advances *arg0.
void impl_draw_keyboard_panel_row(P<P<void>> arg0, P<void> arg1) {
    s32 span_x0;
    s32 span_x1;
    s32 span_y0;
    s32 span_y1;
    u32 dl_cur;
    P<P<void>> dl_out;
    P<void> panel_ptr;
    s32 text_pic;
    s32 text_buf;
    s32 field_id;
    s32 has_cursor;
    s32 cursor_x1;
    s32 cell_vtx_cmd;
    s32 field_x1;
    s32 field_x0;
    s32 field_y0;
    s32 label_y1;
    s32 pic_w;
    s32 text_span_w;
    s32 bg_vtx_base;
    s32 cursor_vtx_dst;
    s32 box_vtx_base;
    s32 box_vtx_outer;
    s32 vtx_label_bg;
    s32 vtx_field_tr;
    s32 vtx_field_br;
    s32 cell_vtx_base;
    s32 cell_vtx_dst;
    s32 cursor_vtx_base;
    s32 cur_x0;
    s32 field_right;
    s32 cur_x0_b;
    s32 cell_base_x;
    s32 cur_cursor_x1;
    s32 inner_x1;
    s32 cell_x0_num;
    s32 cell_x1_num;
    s32 cursor_x0_num;
    s32 cursor_x1_num;
    s32 max_len_ret;
    s32 extra_ret;
    s32 cursor_vtx_phys;
    s32 box_vtx_phys;
    s32 bg_vtx_phys;
    s32 pic_ret;
    s32 cell_vtx_phys;
    s32 cell_span_num;
    s32 next_char_idx;
    s32 vtx_cmd_val;
    s32 cur_cursor_end;
    s32 draw_cursor_box;
    s32 outer_x1;
    s32 max_chars;
    s32 pic_handle;
    s32 field_extra;
    s32 mode_off;
    s32 cursor_span_num;
    s32 vtx_skip;
    s32 box_vtx_inner;
    s32 label_id;
    s32 tri_w1;
    s32 tri_w0;
    s32 cursor_x0;
    s32 char_idx;
    s32 field_w;
    s32 label_text;
    s32 buf_addr;
    s32 cursor_end;
    s32 scaled_field_num;
    s32 panel_flags;
    s32 cursor_alpha;
    u32 bg_alpha;
    u32 cursor_start;
    P<P<void>> dl_out_ptr;
    P<void> dl_text_col;
    P<void> dl_prim_col;
    P<void> dl_cursor_col;
    P<void> dl_bg_vtx;
    P<void> dl_cell_vtx;
    P<void> dl_cursor_vtx;
    P<void> dl_box_vtx;
    P<void> layout_rects;
    P<void> cur_panel;
    P<void> cur_panel_alpha;
    P<void> cur_panel_cursor;
    P<void> cur_panel_text;
    P<void> dl_pipe;
    P<void> dl_text_setup;
    P<void> dl_bg_tri;
    P<void> dl_cell_tri;
    P<void> dl_box_call;
    P<void> dl_tri_cmd;

    cursor_x0 = 0;
    dl_out = arg0;
    panel_ptr = arg1;
    // Pick the label text and the text buffer for this field.
    panel_flags = (*P<u16>(P<void>(arg1) + 0x60));
    dl_cur = *P<u32>(arg0.a);
    field_id = (panel_flags & 0x7F) | 0x5100;
    if (panel_flags & 0x80) {
        buf_addr = nm::addr::profile_field_text_buffer;
        label_text = nm_arg<s32>(native::story_card_text(0xF16F));
    } else {
        switch (field_id) {
        case 0x5115:
            label_id = 0xF19A;
            break;
        case 0x5116:
            label_id = 0xF19B;
            break;
        case 0x5117:
            label_id = 0xF19C;
            break;
        case 0x510D:
            label_id = 0xF18E;
            break;
        case 0x510F:
            label_id = 0xF190;
            break;
        case 0x5111:
            label_id = 0xF192;
            break;
        case 0x5113:
            label_id = 0xF194;
            break;
        case 0x5112:
            label_id = 0xF193;
            break;
        case 0x5114:
            label_id = 0xF195;
            break;
        default:
            label_id = 0xF170;
            break;
        }
        label_text = native::story_card_text(label_id);
        buf_addr = nm::addr::keyboard_buffer;
    }
    text_buf = buf_addr;
    // Background vertices: the label box and the field, the field sized to its maximum length.
    max_len_ret = native::sh_field_max_length(field_id);
    max_chars = max_len_ret;
    dl_bg_vtx = P<void>(dl_cur);
    bg_vtx_base = nm::menu_vertex_cursor();
    dl_cur = dl_bg_vtx.a + 8u;
    (*P<s32>(dl_bg_vtx)) = 0x0100600C;
    bg_vtx_phys = native::os_virtual_to_physical(bg_vtx_base);
    (*P<s32>(P<void>(dl_bg_vtx) + 4)) = bg_vtx_phys;
    cur_panel = panel_ptr;
    layout_rects = (*P<P<void>>(P<void>(nm::view::MenuRowView(cur_panel).style()) + (4)));
    vtx_label_bg = nm::menu_vertex_cursor();
    span_x0 = (s32) (*P<s16>(layout_rects));
    span_y0 = (s32) nm::view::RowStylePointView(layout_rects)[0].y();
    span_x1 = (s32) nm::view::RowStylePointView(layout_rects)[1].x();
    label_y1 = nm::view::RowStylePointView(layout_rects)[1].y();
    nm::menu_vertex_cursor() = (s32) (vtx_label_bg + 0x10);
    span_y1 = (s32) label_y1;
    fill_white_black_quad_xy(static_cast<u32>(vtx_label_bg), span_x0, span_x1, span_y0, span_y1, 0, 0, 0x7F, 0x1F);
    field_x0 = nm::view::RowStylePointView(layout_rects)[2].x();
    vtx_skip = nm::menu_vertex_cursor();
    span_x0 = (s32) field_x0;
    field_y0 = nm::view::RowStylePointView(layout_rects)[2].y();
    nm::menu_vertex_cursor() = (s32) (vtx_skip + 0x30);
    span_y0 = (s32) field_y0;
    field_x1 = nm::view::RowStylePointView(layout_rects)[3].x();
    span_x1 = (s32) field_x1;
    text_span_w = (max_chars * 0xE) + 4;
    span_y1 = (s32) nm::view::RowStylePointView(layout_rects)[3].y();
    if (max_chars < 0x10) {
        scaled_field_num = (field_x1 - field_x0) * max_chars;
        if (scaled_field_num < 0) {
            scaled_field_num += 0xF;
        }
        field_w = scaled_field_num >> 4;
    } else {
        field_w = field_x1 - field_x0;
    }
    cur_x0 = span_x0;
    vtx_field_tr = nm::menu_vertex_cursor();
    field_right = cur_x0 + field_w;
    nm::menu_vertex_cursor() = (s32) (vtx_field_tr + 0x10);
    span_x1 = field_right;
    native::misc_fill_grey_textured_vertex(vtx_field_tr, field_right, -7, 0x7F, 0, 0xFF);
    vtx_field_br = nm::menu_vertex_cursor();
    cur_x0_b = span_x0;
    nm::menu_vertex_cursor() = (s32) (vtx_field_br + 0x10);
    native::misc_fill_grey_textured_vertex(vtx_field_br, cur_x0_b + field_w, 7, 0x7F, 0xF, 0);
    // Dim background colour, then the field background.
    dl_pipe = P<void>(dl_cur);
    dl_prim_col = dl_pipe + 8;
    dl_cur = dl_prim_col.a;
    (*P<s32>(dl_pipe)) = 0xE7000000;
    (*P<s32>(P<void>(dl_pipe) + 4)) = 0;
    cur_panel_alpha = panel_ptr;
    dl_cur = dl_pipe.a + 0x10u;
    bg_alpha = (*P<u8>(P<void>(cur_panel_alpha) + 0x56));
    if ((s32) bg_alpha < 0) {
        bg_alpha += 3;
    }
    native::ui_write_grey_prim_colour((s32) dl_prim_col, 0, (s32) (bg_alpha >> 2));
    dl_bg_tri = P<void>(dl_cur);
    text_pic = 0;
    has_cursor = 0;
    dl_cur = dl_bg_tri.a + 8u;
    (*P<s32>(dl_bg_tri)) = 0xFC51FEA3;
    nm::view::EffectSegmentLinkView(dl_bg_tri).prev() = 0x44FE773B;
    dl_cur = dl_bg_tri.a + 0x10u;
    nm::view::EffectSegmentLinkView(dl_bg_tri).next() = 0x07000206;
    nm::view::EffectSegmentLinkView(dl_bg_tri).parent() = 0x604;
    // With a text buffer: fetch the text picture, then draw the character cells (or one plain quad for profile fields).
    if (text_buf != 0) {
        pic_ret = native::tfs_menu_text_picture(text_buf, (0x80000000u | 0x34u));
        pic_handle = pic_ret;
        text_pic = pic_handle;
        if (pic_handle == 0) {
            return;
        }
        if ((*P<u16>(P<void>(panel_ptr) + 0x60)) & 0x80) {
            tri_w0 = 0x0702080A;
            dl_tri_cmd = P<void>(dl_cur);
            tri_w1 = 0x20A06;
            dl_cur = dl_tri_cmd.a + 8u;
            (*P<s32>(dl_tri_cmd)) = tri_w0;
            (*P<s32>(P<void>(dl_tri_cmd) + 4)) = tri_w1;
        } else {
            char_idx = 0;
            if (has_cursor < max_chars) {
                cell_vtx_cmd = 0x01004018;
                cell_span_num = field_w * 0xE;
                do {
                    dl_cell_vtx = P<void>(dl_cur);
                    cell_vtx_base = nm::menu_vertex_cursor();
                    vtx_cmd_val = cell_vtx_cmd;
                    dl_cur = dl_cell_vtx.a + 8u;
                    (*P<s32>(dl_cell_vtx)) = vtx_cmd_val;
                    cell_vtx_phys = native::os_virtual_to_physical(cell_vtx_base);
                    cell_x0_num = char_idx * cell_span_num;
                    LIFT_DIV_CHECK(cell_x0_num, text_span_w);
                    next_char_idx = char_idx + 1;
                    cell_x1_num = next_char_idx * cell_span_num;
                    LIFT_DIV_CHECK(cell_x1_num, text_span_w);
                    cell_vtx_dst = nm::menu_vertex_cursor();
                    (*P<s32>(P<void>(dl_cell_vtx) + 4)) = cell_vtx_phys;
                    cell_base_x = span_x0;
                    char_idx = next_char_idx;
                    nm::menu_vertex_cursor() = (s32) (cell_vtx_dst + 0x10);
                    native::qcs_fill_diagonal_grey_quad_vertices(cell_vtx_dst, static_cast<s32>(cell_base_x + LIFT_DIV(cell_x0_num, text_span_w) + 1), -6, static_cast<s32>(cell_base_x + LIFT_DIV(cell_x1_num, text_span_w) + 1), 8, 0, 0xFF);
                    dl_cell_tri = P<void>(dl_cur);
                    nm::menu_vertex_cursor() = (s32) (nm::menu_vertex_cursor() + 0x30);
                    dl_cur = dl_cell_tri.a + 8u;
                    (*P<s32>(dl_cell_tri)) = 0x07101216;
                    (*P<s32>(P<void>(dl_cell_tri) + 4)) = 0x101614;
                } while (char_idx < max_chars);
            }
            // Blinking caret: the cells it covers depend on the field kind (single character, date part or table-driven).
            if ((nm::page_word_a() < 0xF) && (nm::ref<u8>(nm::addr::menu_pulse_level) & 0xC0)) {
                extra_ret = native::sh_field_extra(field_id);
                field_extra = extra_ret;
                if (field_extra & 1) {
                    mode_off = nm::keyboard_mode() * 2;
                    cursor_start = (*P<u8>(P<void>(nm::addr::bracket_mode_cursor_start + static_cast<u32>(mode_off))));
                    cursor_x1 = (s32) (*P<u8>(P<void>(nm::addr::bracket_mode_cursor_x1 + static_cast<u32>(mode_off))));
                } else {
                    if (field_extra & 2) {
                        cursor_start = nm::keyboard_mode() * 3;
                        cursor_end = cursor_start + 2;
                    } else {
                        cursor_start = nm::keyboard_mode();
                        cursor_end = cursor_start + 1;
                    }
                    cursor_x1 = cursor_end;
                }
                cursor_span_num = field_w * 0xE;
                cursor_x0_num = cursor_start * cursor_span_num;
                LIFT_DIV_CHECK(cursor_x0_num, text_span_w);
                cur_cursor_end = cursor_x1;
                cursor_x1_num = cur_cursor_end * cursor_span_num;
                LIFT_DIV_CHECK(cursor_x1_num, text_span_w);
                dl_cursor_col = P<void>(dl_cur);
                has_cursor = 1;
                cur_panel_cursor = panel_ptr;
                dl_cur = dl_cursor_col.a + 8u;
                cursor_alpha = (*P<u8>(P<void>(cur_panel_cursor) + 0x56));
                cursor_x0 = span_x0 + LIFT_DIV(cursor_x0_num, text_span_w) + 1;
                cursor_x1 = span_x0 + LIFT_DIV(cursor_x1_num, text_span_w) + 1;
                native::ui_write_grey_prim_colour((s32) dl_cursor_col, 0, (s32) (cursor_alpha >> 1));
                dl_cursor_vtx = P<void>(dl_cur);
                cursor_vtx_base = nm::menu_vertex_cursor();
                dl_cur = dl_cursor_vtx.a + 8u;
                (*P<s32>(dl_cursor_vtx)) = 0x01004028;
                cursor_vtx_phys = native::os_virtual_to_physical(cursor_vtx_base);
                cursor_vtx_dst = nm::menu_vertex_cursor();
                cur_cursor_x1 = cursor_x1;
                (*P<s32>(P<void>(dl_cursor_vtx) + 4)) = cursor_vtx_phys;
                nm::menu_vertex_cursor() = (s32) (cursor_vtx_dst + 0x10);
                native::qcs_fill_white_green_quad_vertices(cursor_vtx_dst, cursor_x0, -6, cur_cursor_x1, 8);
                tri_w0 = 0x07202226;
                dl_tri_cmd = P<void>(dl_cur);
                tri_w1 = 0x202624;
                nm::menu_vertex_cursor() = (s32) (nm::menu_vertex_cursor() + 0x30);
                dl_cur = dl_tri_cmd.a + 8u;
                (*P<s32>(dl_tri_cmd)) = tri_w0;
                (*P<s32>(P<void>(dl_tri_cmd) + 4)) = tri_w1;
            }
        }
        pic_w = (*P<s16>(P<void>(text_pic) + 0x10));
        if (text_span_w < pic_w) {
            text_span_w = pic_w;
        }
    }
    // Draw the entered text in the field, then the label text in its box.
    dl_text_setup = P<void>(dl_cur);
    dl_cur = dl_text_setup.a + 8u;
    dl_text_col = dl_text_setup + 0x10;
    (*P<s32>(dl_text_setup)) = 0xE7000000;
    nm::view::EffectSegmentLinkView(dl_text_setup).prev() = 0;
    dl_cur = dl_text_col.a;
    nm::view::EffectSegmentLinkView(dl_text_setup).next() = 0xFC5196A3;
    nm::view::EffectSegmentLinkView(dl_text_setup).parent() = 0x112CFE7F;
    cur_panel_text = panel_ptr;
    dl_cur = dl_text_setup.a + 0x18u;
    native::ui_write_grey_prim_colour((s32) dl_text_col, 0, (s32) (*P<u8>(P<void>(cur_panel_text) + 0x56)));
    native::awa_load_shared_palette_dl(dl_cur);
    if (text_buf != 0) {
        impl_draw_menu_picture_in_span_dl(dl_cur, P<void>(text_pic), span_x0, span_x1, span_y0, span_y1, 4, (s32) text_span_w);
    }
    span_x0 = (s32) (*P<s16>(layout_rects));
    span_y0 = (s32) nm::view::RowStylePointView(layout_rects)[0].y();
    span_x1 = (s32) nm::view::RowStylePointView(layout_rects)[1].x();
    span_y1 = (s32) nm::view::RowStylePointView(layout_rects)[1].y();
    native::qcs_draw_styled_text_in_span_dl(dl_cur, label_text, 0x30, span_x0, span_x1, span_y0, span_y1, 4, 0x30);
    // Outline around the caret cells.
    draw_cursor_box = has_cursor;
    if (draw_cursor_box != 0) {
        dl_box_vtx = P<void>(dl_cur);
        box_vtx_base = nm::menu_vertex_cursor();
        dl_cur = dl_box_vtx.a + 8u;
        (*P<s32>(dl_box_vtx)) = 0x01008040;
        box_vtx_phys = native::os_virtual_to_physical(box_vtx_base);
        box_vtx_outer = nm::menu_vertex_cursor();
        outer_x1 = cursor_x1;
        (*P<s32>(P<void>(dl_box_vtx) + 4)) = box_vtx_phys;
        nm::menu_vertex_cursor() = (s32) (box_vtx_outer + 0x10);
        native::qcs_fill_red_quad_vertices(box_vtx_outer, cursor_x0 - 1, -7, outer_x1 + 1, 9);
        box_vtx_inner = nm::menu_vertex_cursor();
        inner_x1 = cursor_x1;
        nm::menu_vertex_cursor() = (s32) (box_vtx_inner + 0x40);
        native::qcs_fill_red_quad_vertices(P<void>(box_vtx_inner + 0x30), cursor_x0, -6, inner_x1, 8);
        dl_box_call = P<void>(dl_cur);
        nm::menu_vertex_cursor() = (s32) (nm::menu_vertex_cursor() + 0x30);
        dl_cur = dl_box_call.a + 8u;
        (*P<s32>(dl_box_call)) = 0xDE000000;
        (*P<s32>(P<void>(dl_box_call) + 4)) = 0x14E538;
    }
    dl_out_ptr = dl_out;
    *dl_out_ptr = P<void>(dl_cur);
}

// func_80126124 (draw_bracket_entrant_plate)
// Draws one entrant's name plate on the bracket page at the given offset, unless the entrant index is
// negative or flag 0x800 is set. Flags mark the two entrants of the selected match and entrants
// beyond the active count (low byte of arg4). Advances *arg0.
void impl_draw_bracket_entrant_plate_xy(P<s32> arg0, P<void> arg1, s16 off_x, s16 off_y, s32 arg3, u32 arg4) {
    s32 dl_start;
    s32 plate_flags;
    s32 active_limit;
    s32 plate_alpha;
    P<void> plate_rect;

    dl_start = *arg0;
    plate_rect = *(P<P<void>> )nm::addr::bracket_plate_rect_ptr;
    if ((arg3 >= 0) && !(arg4 & 0x800)) {
        plate_alpha = (*P<u8>(P<void>(arg1) + 0x56));
        native::ui_write_grey_prim_colour(P<void>(dl_start), 0, (s32) plate_alpha);
        *arg0 = dl_start + 8;
        plate_flags = (arg3 & 0xF) | (arg4 & 0xE00);
        if ((((arg4 >> 0xB) ^ 1) & 1 & ((u32) ~arg3 >> 0x1F)) && (arg4 & 0x100)) {
            if (!(*(P<s32> )nm::addr::scene_audio_flag & (1 << (arg3 & 31)))) {
                if (arg3 == nm::bracket_entrant_a()) {
                    plate_flags |= 0x100;
                } else if (arg3 == nm::bracket_entrant_b()) {
                    plate_flags |= 0x100;
                }
            }
        }
        active_limit = arg4 & 0xFF;
        if (arg3 >= active_limit) {
            plate_flags |= 0x80;
        }
        if ((arg3 < 0) || (arg4 & 0x800)) {
            plate_flags |= 0x800;
        }
        native::htm_draw_entrant_name_plate(P<P<void>>(arg0.a), (s32) arg1, (s32) plate_rect, plate_flags, 0x4584, (s32) off_x, (s32) off_y, 0);
    }
}

void impl_draw_bracket_entrant_plate(P<s32> arg0, P<void> arg1, P<void> arg2, s32 arg3, u32 arg4) {
    if ((arg3 >= 0) && !(arg4 & 0x800)) {
        impl_draw_bracket_entrant_plate_xy(arg0, arg1, *P<s16>(arg2), *P<s16>(P<void>(arg2) + 2), arg3, arg4);
    }
}

// func_80130DF0 (format_money)
// Formats a money amount as text at arg1 using the money digit glyphs, inserting the separator glyph
// (index 10) after every three digits. Digits are produced right to left by shifting the string along.
// Returns arg1.
s32 impl_format_money_host(s32 arg0, u8* dst) {
    s32 str_len;
    s32 quot;
    s32 rem;
    s32 glyph_byte;
    s32 remaining;
    s32 len_adj;
    s32 div10_hi;
    s32 glyph_idx;
    s32 len = 0;

    remaining = arg0;
    div10_hi = MULT_HI(remaining, 0x66666667);
    do {
        quot = (div10_hi >> 2) - (remaining >> 0x1F);
        rem = remaining - (quot * 0xA);
        remaining = quot;
        glyph_idx = rem;
        do {
            for (s32 shift = len; shift > 0; --shift) {
                dst[shift] = dst[shift - 1];
            }
            len += 1;
            glyph_byte = glyph_idx & 0xFF;
            glyph_idx = 0xA;
            str_len = len;
            len_adj = str_len;
            dst[0] = (u8) (*P<u8>((nm::addr::money_digit_glyph_table + glyph_byte)));
            if (str_len < 0) {
                len_adj = str_len + 3;
            }
        } while (((str_len - ((len_adj >> 2) * 4)) == 3) & (remaining > 0));
        div10_hi = MULT_HI(remaining, 0x66666667);
    } while (remaining > 0);
    dst[len] = 0;
    return len + 1;
}

u32 impl_format_money(s32 arg0, u32 arg1) {
    u8 buf[32];
    const s32 n = impl_format_money_host(arg0, buf);
    for (s32 i = 0; i < n; ++i) {
        *P<u8>(arg1 + static_cast<u32>(i)) = buf[i];
    }
    return arg1;
}

// func_80140400 (step_results_table_reveal)
// Advances the results table reveal by one stage. The stage is kept in bits 8 and up of arg0:
// stages 0-8 reveal one cell each, stage 9 reveals all ten, and from stage 10 the value is returned
// unchanged. The four slot counters are capped along the way. Returns the updated stage word.
s32 impl_step_results_table_reveal(s32 arg0) {
    P<s32> slot_cell_ptr;
    s32 stage;
    s32 slot_idx;
    s32 cell_idx;
    s32 next_stage;
    s32 next_stage_bits;

    stage = arg0 >> 8;
    if (stage >= 0xA) {
        return arg0;
    }
    if (stage == 9) {
        cell_idx = 0;
        do {
            native::maf_reveal_results_table_cell(cell_idx);
            cell_idx += 1;
        } while (cell_idx < 0xA);
        next_stage = 0xA;
    } else {
        native::maf_reveal_results_table_cell(stage);
        next_stage = stage + 1;
    }
    slot_idx = 0;
    slot_cell_ptr = (P<s32> )nm::addr::results_table_slot_last_cell;
    do {
        if (*slot_cell_ptr > 0x3D08FF) {
            *slot_cell_ptr = 0x3D0900;
        }
        slot_idx += 1;
        slot_cell_ptr += 0x2C;
    } while (slot_idx < 4);
    next_stage_bits = next_stage << 8;
    if (0 != 0) {
        native::aud_play_menu_sound(0x404);
        next_stage_bits = next_stage << 8;
    }
    return next_stage_bits | (arg0 & 0xFF);
}

// func_80141F58 (palette_to_alpha_mask)
// Turns a 16-colour palette into an alpha mask: each entry becomes white with alpha taken from its
// weighted brightness (scaled by 1/3, or 1/2 when arg1 is 1). Returns the brightest red, green and
// blue found, packed as an opaque 8-bit-per-channel colour.
s32 impl_palette_to_alpha_mask(P<void> arg0, s32 arg1) {
    f32 luma_scale;
    s32 blue5;
    s32 alpha_raw;
    s32 green5;
    s32 i;
    s32 max_r;
    s32 max_g;
    s32 max_b;
    s32 alpha_val;
    P<u16> pal_ptr;
    u32 red5;
    u32 rgba_shifted;

    luma_scale = 0.333333f;
    if (arg1 == 1) {
        luma_scale = 0.5f;
    }
    pal_ptr = P<u16>(P<void>(nm::view::PicturePairView(arg0).palette()).a);
    max_b = 0;
    max_g = 0;
    max_r = 0;
    i = 0;
    do {
        rgba_shifted = *pal_ptr << 0x10;
        red5 = rgba_shifted >> 0x1B;
        green5 = ((s32) rgba_shifted >> 0x16) & 0x1F;
        blue5 = ((s32) rgba_shifted >> 0x11) & 0x1F;
        if (max_r < (s32) red5) {
            max_r = red5;
        }
        if (max_g < green5) {
            max_g = green5;
        }
        if (max_b < blue5) {
            max_b = blue5;
        }
        alpha_raw = LIFT_TRUNC_W_S((((f32) (s32) red5 + ((f32) green5 * 0.7f) + ((f32) blue5 * 0.3f)) * luma_scale * 8.0f));
        alpha_val = alpha_raw;
        if ((s32) (s16) alpha_raw >= 0x100) {
            alpha_val = 0xFF;
        }
        *pal_ptr = alpha_val | ~0xFF;
        i += 1;
        pal_ptr += 2;
    } while (i < 0x10);
    return (max_r << 0x13) | ((max_g << 0xB) | 0xFF000000) | (max_b * 8);
}

// Host-cursor mirror of caa_add_symbol_quad.
void add_symbol_quad_cur(u32& cursor, s32 kind, s32 index, f32 shift, u8 variant) {
    s32 half_w = (variant == 1) ? 7 : ((variant == 2) ? 0xC : 5);
    s32 x0 = LIFT_TRUNC_W_S((f32)(index * 0xA - half_w) + shift);
    s32 x1 = LIFT_TRUNC_W_S((f32)(index * 0xA + half_w) + shift);
    u32 tc = nm::addr::symbol_quad_tex_coords + (u32)(((kind & 0xFF) * 0x10) + ((u32)variant << 6));

    const s16 xs[4] = { (s16)x0, (s16)x1, (s16)x0, (s16)x1 };
    const s16 ys[4] = { -5, -5, 5, 5 };
    u32 v = cursor;
    for (s32 i = 0; i < 4; ++i) {
        nm::view::VertexView(v).x() = xs[i];
        nm::view::VertexView(v).y() = ys[i];
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).flag() = 0;
        nm::view::VertexView(v).s() = (s16)(*P<u16>(tc + (u32)(i * 4 + 0)) << 5);
        nm::view::VertexView(v).t() = (s16)(*P<u16>(tc + (u32)(i * 4 + 2)) << 5);
        nm::view::VertexView(v).r() = (s8)0xFF;
        nm::view::VertexView(v).g() = (s8)0xFF;
        nm::view::VertexView(v).b() = (s8)0xFF;
        nm::view::VertexView(v).a_() = 0;
        v += 0x10;
        cursor = v;
    }
}

// func_80143EF0 (build_symbol_text)
// Builds the display list and vertices for a line of button/direction symbols. Each character of
// the string at arg3 selects a symbol picture and rotation (three of them are wide pictures); a space
// only leaves a gap. The object's vertex buffer is grown when needed and at most 31 symbols are drawn.
void impl_build_symbol_text(P<void> arg0, s32 arg3) {
    u32 vtx_cursor;
    s32 str_len;
    f32 origin_x;
    f32 sym_x;
    f32 wide_x;
    s32 old_vtx_buf;
    s32 vtx_off;
    s32 row_qwords;
    s32 dxt_quot;
    s32 vis_count_ret;
    s32 dl_end_1;
    s32 total_len;
    s32 cur_len;
    s32 within_limit;
    s32 tex_phys;
    s32 texels_in_range;
    s32 texels_bits;
    s32 vtx_base;
    s32 dl_end_2;
    s32 needs_alloc;
    s32 vtx_buf;
    s32 more_chars;
    s32 is_symbol;
    s32 row_w_adj;
    s32 texels_m1;
    s32 sym_rot;
    s32 sym_idx;
    s32 wide_idx;
    s32 quad_idx;
    s32 vis_count;
    s32 char_idx;
    s32 tex_w;
    s32 tex_h;
    s32 str_ptr;
    s32 wide_kind;
    s32 dxt;
    s32 dxt_num;
    s32 needed_vtx;
    u32 ch_off;
    s32 ch;
    P<void> dl_pal_sync;
    P<void> dl_tex_pipe;
    P<void> dl_tex_set;
    P<void> dl_tex_size;
    P<void> dl_vtx_load;
    P<void> dl_pal_tile;
    P<void> dl_pal_load_sync;
    P<void> dl_pal_tlut;
    P<void> dl_pal_pipe;
    P<void> dl_tex_timg;
    P<void> dl_tex_tile;
    P<void> dl_tex_load_sync;
    P<void> dl_tex_blk;
    P<void> dl_init_0;
    P<void> dl_init_1;
    P<void> dl_init_2;
    P<void> dl_init_3;
    P<void> dl_init_4;
    P<void> dl_load_blk;
    P<void> dl_tail;
    P<void> dl_pal_timg;
    P<void> dl_head;
    P<void> pic_handle;

    str_ptr = arg3;
    pic_handle = NULL;
    // Count the visible symbols and make sure the vertex buffer is big enough (four vertices each).
    str_len = native::str_length(str_ptr);
    vis_count_ret = native::chs_count_visible_characters(str_ptr);
    vis_count = vis_count_ret;
    within_limit = vis_count < 0x20;
    if (vis_count != 0) {
        if (within_limit == 0) {
            vis_count = 0x1F;
        }
        needed_vtx = vis_count * 4;
        needs_alloc = (s32) (*P<s8>(P<void>(arg0) + 0x1B)) < needed_vtx;
        if (needs_alloc != 0) {
            old_vtx_buf = (*P<s32>(P<void>(arg0) + 0xC));
            if (old_vtx_buf != 0) {
                native::mem_heap_free(old_vtx_buf);
                (*P<s32>(P<void>(arg0) + 0xC)) = 0;
            }
            (*P<s8>(P<void>(arg0) + 0x1B)) = needed_vtx;
            (*P<s32>(P<void>(arg0) + 0xC)) = nm_arg<s32>(native::mem_heap_alloc((s32) (vis_count << 0x1A) >> 0x14));
        }
        // Display list preamble; the symbols are centred around the origin, 10 units apart.
        dl_init_0 = (*P<P<void>>(P<void>(arg0) + 0x10));
        quad_idx = 0;
        char_idx = 0;
        vtx_buf = (*P<s32>(P<void>(arg0) + 0xC));
        dl_init_1 = dl_init_0 + 8;
        dl_init_2 = dl_init_1 + 8;
        dl_init_3 = dl_init_2 + 8;
        dl_init_4 = dl_init_3 + 8;
        vtx_cursor = vtx_buf;
        (*P<s32>(dl_init_0)) = 0xE3000A01;
        (nm::view::EffectSegmentLinkView(dl_init_0).prev()) = 0;
        (nm::view::EffectSegmentLinkView(dl_init_0).next()) = 0xFC40C281;
        (nm::view::EffectSegmentLinkView(dl_init_1).prev()) = 0xFF87FFFF;
        (nm::view::EffectSegmentLinkView(dl_init_1).next()) = 0xE200001C;
        (nm::view::EffectSegmentLinkView(dl_init_2).prev()) = 0x504240;
        (nm::view::EffectSegmentLinkView(dl_init_2).next()) = 0xE3001001;
        (nm::view::EffectSegmentLinkView(dl_init_3).prev()) = 0x8000;
        (nm::view::EffectSegmentLinkView(dl_init_3).next()) = 0xE3000800;
        total_len = str_len;
        dl_head = dl_init_4 + 8;
        (*P<s32>(P<void>(dl_init_4) + 4)) = 0x800000;
        origin_x = -(f32) (total_len - 1) * 5.0f;
        if (total_len > 0) {
            dl_tail = dl_head - 4;
            // Per character: choose the picture, rotation and quad kind.
            do {
                ch = (*P<u8>(str_ptr));
                tex_w = 0x10;
                ch_off = ch - 0x20;
                is_symbol = ch_off < 0x36U;
                tex_h = 0x10;
                bool emit_dl = true;
                if (is_symbol != 0) {
                    int add_quad_mode = 0;
                    switch (ch) {
                    case 0x28:
                        sym_rot = 0;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_6;
                        add_quad_mode = 1;
                        break;
                    case 0x29:
                        sym_rot = 2;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_6;
                        add_quad_mode = 1;
                        break;
                    case 0x41:
                        sym_rot = 0;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_0;
                        add_quad_mode = 1;
                        break;
                    case 0x42:
                        sym_rot = 0;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_1;
                        add_quad_mode = 1;
                        break;
                    case 0x43:
                        sym_rot = 2;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_2;
                        add_quad_mode = 1;
                        break;
                    case 0x33:
                        sym_rot = 0;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_3;
                        add_quad_mode = 1;
                        break;
                    case 0x50:
                        sym_rot = 0;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_4;
                        add_quad_mode = 1;
                        break;
                    case 0x55:
                        sym_rot = 0;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_5;
                        add_quad_mode = 1;
                        break;
                    case 0x44:
                        sym_rot = 2;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_5;
                        add_quad_mode = 1;
                        break;
                    case 0x4C:
                        sym_rot = 3;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_5;
                        add_quad_mode = 1;
                        break;
                    case 0x52:
                        sym_rot = 1;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_5;
                        add_quad_mode = 1;
                        break;
                    case 0x38:
                        sym_rot = 0;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_8;
                        add_quad_mode = 1;
                        break;
                    case 0x32:
                        sym_rot = 2;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_8;
                        add_quad_mode = 1;
                        break;
                    case 0x34:
                        sym_rot = 3;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_8;
                        add_quad_mode = 1;
                        break;
                    case 0x36:
                        sym_rot = 1;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_8;
                        add_quad_mode = 1;
                        break;
                    case 0x2B:
                        sym_rot = 0;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_7;
                        add_quad_mode = 1;
                        break;
                    case 0x46:
                        wide_idx = char_idx;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_9;
                        tex_w = 0x30;
                        tex_h = 0x20;
                        wide_x = origin_x;
                        wide_kind = 1;
                        add_quad_mode = 2;
                        break;
                    case 0x54:
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_10;
                        wide_idx = char_idx;
                        tex_w = 0x20;
                        tex_h = 0x10;
                        wide_x = origin_x;
                        wide_kind = 2;
                        add_quad_mode = 2;
                        break;
                    case 0x48:
                        wide_idx = char_idx;
                        pic_handle = (P<void> )nm::addr::menu_picture_handle_11;
                        tex_w = 0x20;
                        tex_h = 0x10;
                        wide_x = origin_x;
                        wide_kind = 2;
                        add_quad_mode = 2;
                        break;
                    case 0x20:
                        str_ptr += 1;
                        emit_dl = false;
                        break;
                    default:
                        break;
                    }
                    if (add_quad_mode == 1) {
                        sym_x = origin_x;
                        sym_idx = char_idx;
                        add_symbol_quad_cur(vtx_cursor, sym_rot, sym_idx, lift_plain(sym_x), 0);
                    } else if (add_quad_mode == 2) {
                        add_symbol_quad_cur(vtx_cursor, 0, wide_idx, lift_plain(wide_x), wide_kind);
                    }
                }
                // Emit the palette load, texture load and the quad for this symbol.
                if (emit_dl) {
                    dl_pal_timg = dl_tail + 8;
                    (*P<s32>(P<void>(dl_pal_timg) + (-4))) = 0xFD100000;
                    dl_load_blk = dl_head + 0x48;
                    (*P<s32>(dl_pal_timg)) = (s32) ((s32) (*P<s32>(P<void>(pic_handle) + 4)) - 0x80000000);
                    dl_pal_sync = dl_pal_timg + 8;
                    (*P<s32>(P<void>(dl_pal_sync) + (-4))) = 0xE8000000;
                    (*P<s32>(P<void>(dl_pal_timg) + 8)) = 0;
                    dl_pal_tile = dl_pal_sync + 8;
                    (*P<s32>(P<void>(dl_pal_tile) + (-4))) = 0xF5000100;
                    (*P<s32>(P<void>(dl_pal_sync) + 8)) = 0x07000000;
                    dl_pal_load_sync = dl_pal_tile + 8;
                    (*P<s32>(P<void>(dl_pal_load_sync) + (-4))) = 0xE6000000;
                    (*P<s32>(P<void>(dl_pal_tile) + 8)) = 0;
                    dl_pal_tlut = dl_pal_load_sync + 8;
                    (*P<s32>(P<void>(dl_pal_tlut) + (-4))) = 0xF0000000;
                    (*P<s32>(P<void>(dl_pal_load_sync) + 8)) = 0x0703C000;
                    dl_pal_pipe = dl_pal_tlut + 8;
                    (*P<s32>(P<void>(dl_pal_pipe) + (-4))) = 0xE7000000;
                    (*P<s32>(P<void>(dl_pal_tlut) + 8)) = 0;
                    dl_tex_timg = dl_pal_pipe + 8;
                    (*P<s32>(P<void>(dl_tex_timg) + (-4))) = 0xFD500000;
                    row_w_adj = tex_w;
                    tex_phys = (s32) (*P<s32>(pic_handle)) - 0x80000000u + 0x8u;
                    (*P<s32>(P<void>(dl_pal_pipe) + 8)) = tex_phys;
                    dl_tex_tile = dl_tex_timg + 8;
                    (*P<s32>(P<void>(dl_tex_tile) + (-4))) = 0xF5500000;
                    (*P<s32>(P<void>(dl_tex_timg) + 8)) = 0x07080200;
                    dl_tex_load_sync = dl_tex_tile + 8;
                    (*P<s32>(P<void>(dl_tex_load_sync) + (-4))) = 0xE6000000;
                    (*P<s32>(P<void>(dl_tex_tile) + 8)) = 0;
                    dl_tex_blk = dl_tex_load_sync + 8;
                    (*P<s32>(P<void>(dl_tex_blk) + (-4))) = 0xF3000000;
                    if (tex_w < 0) {
                        row_w_adj = tex_w + 0xF;
                    }
                    row_qwords = row_w_adj >> 4;
                    dxt_num = 0x800;
                    if (row_qwords > 0) {
                        dxt_num = row_qwords + 0x7FF;
                    }
                    texels_m1 = ((u32) (tex_w * tex_h) >> 2) - 1;
                    texels_in_range = texels_m1 < 0x800;
                    if (texels_in_range == 0) {
                        texels_m1 = 0x7FF;
                    }
                    texels_bits = (texels_m1 & 0xFFF) << 0xC;
                    if (row_qwords > 0) {
                        dxt_quot = LIFT_DIV(dxt_num, row_qwords);
                        LIFT_DIV_CHECK(dxt_num, row_qwords);
                        dxt = dxt_quot & 0xFFF;
                    } else {
                        dxt = dxt_num & 0xFFF;
                    }
                    (*P<s32>(P<void>(dl_load_blk) + 4)) = texels_bits | 0x07000000 | dxt;
                    dl_tex_pipe = dl_tex_blk + 8;
                    (*P<s32>(P<void>(dl_tex_pipe) + (-4))) = 0xE7000000;
                    (*P<s32>(P<void>(dl_tex_blk) + 8)) = 0;
                    dl_tex_set = dl_tex_pipe + 8;
                    (*P<s32>(P<void>(dl_tex_set) + (-4))) = (s32) ((tex_w << 5) | 0xF5400000);
                    (*P<s32>(P<void>(dl_tex_pipe) + 8)) = 0x80200;
                    dl_tex_size = dl_tex_set + 8;
                    (*P<s32>(P<void>(dl_tex_size) + (-4))) = 0xF2000000;
                    (*P<s32>(P<void>(dl_tex_set) + 8)) = (s32) (((((tex_w - 1) * 4) & 0xFFF) << 0xC) | (((tex_h - 1) * 4) & 0xFFF));
                    dl_vtx_load = dl_tex_size + 8;
                    dl_head = dl_load_blk + 8 + 0x20 + 8;
                    str_ptr += 1;
                    (*P<s32>(P<void>(dl_vtx_load) + (-4))) = 0x01004008;
                    vtx_base = (*P<s32>(P<void>(arg0) + 0xC));
                    vtx_off = quad_idx << 6;
                    quad_idx += 1;
                    (*P<s32>(P<void>(dl_tex_size) + 8)) = native::os_virtual_to_physical(vtx_base + vtx_off);
                    dl_tail = dl_vtx_load + 8;
                    (*P<s32>(P<void>(dl_tail) + (-4))) = 0x06000402;
                    (*P<s32>(P<void>(dl_vtx_load) + 8)) = 0x20406;
                }
                cur_len = str_len;
                char_idx += 1;
                more_chars = char_idx < cur_len;
            } while (more_chars != 0);
        }
        // Close the display list.
        dl_end_1 = (s32) (dl_head + 8);
        (*P<s32>(dl_head)) = 0xE7000000;
        (nm::view::EffectSegmentLinkView(dl_head).prev()) = 0;
        (nm::view::EffectSegmentLinkView(dl_head).next()) = 0xE3000800;
        (nm::view::EffectSegmentLinkView(dl_end_1).prev()) = 0;
        dl_end_2 = dl_end_1 + 8;
        (nm::view::EffectSegmentLinkView(dl_end_1).next()) = 0xDF000000;
        (*P<s32>(P<void>(dl_end_2) + 4)) = 0;
    }
}

}  // namespace

namespace native {

// Native entry for func_800017D0 (centre_draw_object_on_mesh); forwards to impl_centre_draw_object_on_mesh above.
void rom_centre_draw_object_on_mesh(P<void> arg0) {
    impl_centre_draw_object_on_mesh(arg0);
}

// Native entry for func_80002FA4 (build_frame); forwards to impl_build_frame above.
s32 rom_build_frame(s32 arg0, s32 arg1, s32 arg2) {
    return impl_build_frame(arg0, arg1, arg2);
}

// Native entry for func_80009594 (number_unit_suffix); forwards to impl_number_unit_suffix above.
s32 rom_number_unit_suffix(s32 arg0) {
    return impl_number_unit_suffix(arg0);
}

// Native entry for func_8000F3B0 (draw_picture_tiled); forwards to impl_draw_picture_tiled above.
void rom_draw_picture_tiled_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, u32 arg4, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10, s32 arg11, f32 arg12, f32 arg13) {
    impl_draw_picture_tiled_dl(dl, arg1, arg2, arg3, arg4, arg6, arg7, arg8, arg9, arg10, arg11, arg12, arg13);
}

void rom_draw_picture_tiled(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3, u32 arg4, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10, s32 arg11, f32 arg12, f32 arg13) {
    impl_draw_picture_tiled(arg0, arg1, arg2, arg3, arg4, arg6, arg7, arg8, arg9, arg10, arg11, arg12, arg13);
}

// Native entry for func_80034B50 (gu_align_f); forwards to impl_gu_align_f above.
void rom_gu_align_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4) {
    impl_gu_align_f(arg0, arg1, arg2, arg3, arg4);
}

// Native entry for func_80034D1C (gu_rotate_f); forwards to impl_gu_rotate_f above.
void rom_gu_rotate_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4) {
    impl_gu_rotate_f(arg0, arg1, arg2, arg3, arg4);
}

// Native entry for func_80035040 (gu_look_at_f); forwards to impl_gu_look_at_f above.
void rom_gu_look_at_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4, f32 arg5, f32 arg6, f32 arg7, f32 arg8, f32 arg9) {
    impl_gu_look_at_f(arg0, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
}

// Native entry for func_800353C0 (gu_look_at); forwards to impl_gu_look_at above.
void rom_gu_look_at(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4, f32 arg5, f32 arg6, f32 arg7, f32 arg8, f32 arg9) {
    impl_gu_look_at(arg0, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
}

// Native entry for func_800DB9E8 (draw_image_in_tiles_scaled); forwards to impl_draw_image_in_tiles_scaled above.
void rom_draw_image_in_tiles_scaled_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9) {
    impl_draw_image_in_tiles_scaled_dl(dl, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
}

void rom_draw_image_in_tiles_scaled(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9) {
    impl_draw_image_in_tiles_scaled(arg0, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
}

// Native entry for func_800DCD28 (draw_text_texture_stretched); forwards to impl_draw_text_texture_stretched above.
void rom_draw_text_texture_stretched_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9) {
    impl_draw_text_texture_stretched_dl(dl, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
}

void rom_draw_text_texture_stretched(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9) {
    impl_draw_text_texture_stretched(arg0, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
}

// Native entry for func_800DD5F4 (draw_count_out_digit); forwards to impl_draw_count_out_digit above.
s32 rom_draw_count_out_digit(P<void> arg0, f32 arg1, s32 arg2, s32 arg3) {
    return impl_draw_count_out_digit(arg0, arg1, arg2, arg3);
}

// Native entry for func_800DDCE8 (format_price); forwards to impl_format_price above.
void rom_format_price(s32 arg0, s32 arg1, s32 arg2) {
    impl_format_price(arg0, arg1, arg2);
}

// Native entry for func_800F0748 (draw_picture_script); forwards to impl_draw_picture_script above.
void rom_draw_picture_script(P<P<s32>> arg0) {
    impl_draw_picture_script(arg0);
}

// Native entry for func_80107AD0 (draw_text_picture_fitted); forwards to impl_draw_text_picture_fitted above.
void rom_draw_text_picture_fitted(P<s32> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4, u32 arg5) {
    impl_draw_text_picture_fitted(arg0, arg1, arg2, arg3, arg4, arg5);
}

// Native entry for func_801113B4 (draw_intro_feature_picture); forwards to impl_draw_intro_feature_picture above.
void rom_draw_intro_feature_picture(P<P<void>> arg0, s32 arg1, s32 arg2) {
    impl_draw_intro_feature_picture(arg0, arg1, arg2);
}

// Native entry for func_80112B40 (draw_intro_picture_echo); forwards to impl_draw_intro_picture_echo above.
void rom_draw_intro_picture_echo(P<P<void>> arg0, P<void> arg1) {
    impl_draw_intro_picture_echo(arg0, arg1);
}

// Native entry for func_80112C6C (write_record_stats_text); forwards to impl_write_record_stats_text above.
s32 rom_write_record_stats_text(s32 arg0, P<void> arg1, s32 arg2) {
    return impl_write_record_stats_text(arg0, arg1, arg2);
}

// Native entry for func_80113124 (write_place_text); forwards to impl_write_place_text above.
s32 rom_write_place_text(s32 arg0, s32 arg1) {
    return impl_write_place_text(arg0, arg1);
}

// Native entry for func_8011851C (draw_header_picture); forwards to impl_draw_header_picture above.
void rom_draw_header_picture(P<P<s32>> arg0, u32 arg1, u32 arg2, s32 arg3) {
    impl_draw_header_picture(arg0, arg1, arg2, arg3);
}

// Native entry for func_80118C2C (slide_intro_layer); forwards to impl_slide_intro_layer above.
void rom_slide_intro_layer(P<void> arg0, s32 arg1) {
    impl_slide_intro_layer(arg0, arg1);
}

// Native entry for func_80118DC0 (time_in_window); forwards to impl_time_in_window above.
s32 rom_time_in_window(P<void> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4) {
    return impl_time_in_window(arg0, arg1, arg2, arg3, arg4);
}

// Native entry for func_801190D4 (animate_intro_layers); forwards to impl_animate_intro_layers above.
void rom_animate_intro_layers(s32 arg0) {
    impl_animate_intro_layers(arg0);
}

// Native entry for func_801196E8 (draw_card_page_panel); forwards to impl_draw_card_page_panel above.
void rom_draw_card_page_panel(P<P<void>> arg0) {
    impl_draw_card_page_panel(arg0);
}

// Native entry for func_8011CE80 (draw_menu_picture_in_span); forwards to impl_draw_menu_picture_in_span above.
s32 rom_draw_menu_picture_in_span_dl(u32& dl, P<void> picture, s32 x0, s32 x1, s32 y0, s32 y1, s32 arg4, s32 arg5) {
    return impl_draw_menu_picture_in_span_dl(dl, picture, x0, x1, y0, y1, arg4, arg5);
}

s32 rom_draw_menu_picture_in_span(P<P<s32>> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5) {
    return impl_draw_menu_picture_in_span(arg0, arg1, arg2, arg3, arg4, arg5);
}

// Native entry for func_8011E2B4 (draw_scroll_bar); forwards to impl_draw_scroll_bar above.
void rom_draw_scroll_bar_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 x0, s32 x1, s32 y0, s32 y1) {
    impl_draw_scroll_bar_dl(dl, arg1, arg2, arg3, x0, x1, y0, y1);
}

void rom_draw_scroll_bar(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3, P<void> arg4, P<void> arg5) {
    impl_draw_scroll_bar(arg0, arg1, arg2, arg3, arg4, arg5);
}

// Native entry for func_80121BA0 (draw_keyboard_panel_row); forwards to impl_draw_keyboard_panel_row above.
void rom_draw_keyboard_panel_row(P<P<void>> arg0, P<void> arg1) {
    impl_draw_keyboard_panel_row(arg0, arg1);
}

// Native entry for func_80126124 (draw_bracket_entrant_plate); forwards to impl_draw_bracket_entrant_plate above.
void rom_draw_bracket_entrant_plate_xy(P<s32> arg0, P<void> arg1, s16 off_x, s16 off_y, s32 arg3, u32 arg4) {
    impl_draw_bracket_entrant_plate_xy(arg0, arg1, off_x, off_y, arg3, arg4);
}

void rom_draw_bracket_entrant_plate(P<s32> arg0, P<void> arg1, P<void> arg2, s32 arg3, u32 arg4) {
    impl_draw_bracket_entrant_plate(arg0, arg1, arg2, arg3, arg4);
}

// Native entry for func_80130DF0 (format_money); forwards to impl_format_money above.
s32 rom_format_money_host(s32 amount, u8* destination) {
    return impl_format_money_host(amount, destination);
}

u32 rom_format_money(s32 arg0, u32 arg1) {
    return impl_format_money(arg0, arg1);
}

// Native entry for func_80140400 (step_results_table_reveal); forwards to impl_step_results_table_reveal above.
s32 rom_step_results_table_reveal(s32 arg0) {
    return impl_step_results_table_reveal(arg0);
}

// Native entry for func_80141F58 (palette_to_alpha_mask); forwards to impl_palette_to_alpha_mask above.
s32 rom_palette_to_alpha_mask(P<void> arg0, s32 arg1) {
    return impl_palette_to_alpha_mask(arg0, arg1);
}

// Native entry for func_80143EF0 (build_symbol_text); forwards to impl_build_symbol_text above.
void rom_build_symbol_text(P<void> arg0, s32 arg3) {
    impl_build_symbol_text(arg0, arg3);
}

}  // namespace native
