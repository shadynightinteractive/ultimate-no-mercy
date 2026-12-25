// native_rom_goto_large_b.cpp -- Clean native C++ overrides for large gameplay,
// combat, AI, HUD, story, printf, and editor menu functions
// (Batch 98B: 27 functions, prefix: glb_).
// Contents: match HUD construction, the two-man ring camera, story card panels, the hit
// reaction and strike resolution, the Game Boy transfer and appearance editor pages, the
// printf formatter, held/whip/turnbuckle/dive wrestler states, the front-grapple action
// picker and its AI counterpart, and the menu widget command dispatcher.

#include <bit>
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"
#include "native_hiac.h"
#include "native_printf.h"
#include "native_logic_settings.h"
#include "native_logic_rumble.h"
#include "../crowd_brawl_layout.h"

namespace game {
void reset_rumble_final_hud(void);
}

extern "C" {
void rw_namebuf_s1(uint8_t* rdram, recomp_context* ctx);
void rw_sltu_v0_v1_k8(uint8_t* rdram, recomp_context* ctx);

void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
void func_80116130(uint8_t* rdram, recomp_context* ctx); // camera_slot_mask
} // extern "C"

namespace {

// Stores a value into an integer register sign-extended to 64 bits (pointer wrappers contribute their address).
template <class T>
inline void glb_set_reg(gpr& reg, T value) {
    auto v = lift_plain(value);
    u32 word;
    if constexpr (std::is_class_v<decltype(v)>) {
        word = v.a;
    } else {
        word = static_cast<u32>(v);
    }
    reg = static_cast<gpr>(static_cast<int64_t>(static_cast<s32>(word)));
}

// Stores a float's raw bits into a 32-bit FPU register word.
inline void glb_set_f32(uint32_t& bits, f32 value) {
    bits = __builtin_bit_cast(uint32_t, value);
}

// Stores a double's raw bits into an FPU register pair.
inline void glb_set_f64(fpr& pair, f64 value) {
    const uint64_t bits = __builtin_bit_cast(uint64_t, value);
    pair.u32l = static_cast<uint32_t>(bits);
    pair.u32h = static_cast<uint32_t>(bits >> 32);
}

// Upper 16 bits of an address as a lui/addiu pair would load them.
inline u32 glb_hi(u32 addr) {
    return (addr + 0x8000u) & 0xFFFF0000u;
}

// Reads a big-endian 32-bit word one byte at a time (alignment-safe).
inline u32 glb_unaligned_load32(u32 addr) {
    const u32 b0 = nm::ref<u8>(addr + 0u);
    const u32 b1 = nm::ref<u8>(addr + 1u);
    const u32 b2 = nm::ref<u8>(addr + 2u);
    const u32 b3 = nm::ref<u8>(addr + 3u);
    return (b0 << 24) | (b1 << 16) | (b2 << 8) | b3;
}

// Writes a big-endian 32-bit word one byte at a time (alignment-safe).
inline void glb_unaligned_store32(u32 addr, u32 val) {
    nm::ref<u8>(addr + 0u) = static_cast<u8>(val >> 24);
    nm::ref<u8>(addr + 1u) = static_cast<u8>(val >> 16);
    nm::ref<u8>(addr + 2u) = static_cast<u8>(val >> 8);
    nm::ref<u8>(addr + 3u) = static_cast<u8>(val);
}

// Host-buffer mirror of gwm_make_path_widget: builds a multi-segment path widget from
// host-side (x, y) point pairs and RGBA colour words.
void glb_make_path_widget_host(s32 pool, s32 index, s32 count, const s32* points, const u32* colours, s32 thickness, s32 parent, s32 after) {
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

// Global variable addresses (verified against lifted.cpp)
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;

// Dialog / UI text string addresses in RDRAM
constexpr u32 kAddrText1pControllerPakIsDamaged = nm::addr::rom_msg_pak_damaged;
constexpr u32 kAddrTextDecision2 = nm::addr::rom_label_decision;
constexpr u32 kAddrTextNoData2 = nm::addr::rom_label_no_data;
constexpr u32 kAddrTextOverwriteThisSuperstar = nm::addr::rom_msg_overwrite_superstar;
constexpr u32 kAddrTextPctC = nm::addr::rom_fmt_char;
constexpr u32 kAddrTextPctD = nm::addr::rom_fmt_int;
constexpr u32 kAddrTextPctS = nm::addr::rom_fmt_string;
constexpr u32 kAddrTextRepairFailed = nm::addr::rom_msg_repair_failed;
constexpr u32 kAddrTextXPctD2 = nm::addr::rom_fmt_count;

// Struct field offsets
namespace off {
namespace Wrestler {
constexpr u32 kPhase = 0x18u;
constexpr u32 kFlags80 = 0x80u;
constexpr u32 kAreaBits = 0x82u;
constexpr u32 kMatchFlags = 0x94u;
constexpr u32 kBreakFlags = 0x9Cu;
constexpr u32 kY = 0x100u;
constexpr u32 kFacing = 0x10Cu;
constexpr u32 kBodyX = 0x120u;
constexpr u32 kSlideTurn = 0x298u;
constexpr u32 kBodyPartHealth5 = 0x2D8u;
constexpr u32 kPullWall = 0x354u;
constexpr u32 kStride = 0x358u;
} // namespace Wrestler

namespace Step {
constexpr u32 kSlot = 0x00u;
constexpr u32 kHisRecord = 0x2Cu;
constexpr u32 kTargetRecord = 0x30u;
} // namespace Step


namespace EditorState {
constexpr u32 kPage = 0x18u;
} // namespace EditorState

namespace Widget {
constexpr u32 kFirstChild = 0x00u;
constexpr u32 kNext = 0x04u;
constexpr u32 kVertices = 0x14u;
constexpr u32 kDrawObject = 0x1Cu;
constexpr u32 kX = 0xECu;
constexpr u32 kY = 0xF0u;
constexpr u32 kAngle = 0xF4u;
constexpr u32 kScaleX = 0xF8u;
constexpr u32 kScaleY = 0xFCu;
constexpr u32 kStepX = 0x108u;
constexpr u32 kSpinStep = 0x110u;
constexpr u32 kFadeStep = 0x11Cu;
} // namespace Widget



namespace MatchInfo {
constexpr u32 kAbilityBits = 0x34u;
constexpr u32 kSpecialMoveBits = 0x3Cu;
} // namespace MatchInfo



namespace WallRecord {
constexpr u32 kFlags = 0x28u;
} // namespace WallRecord


namespace DrawObject {
constexpr u32 kDepthBias = 0x24u;
} // namespace DrawObject

} // namespace off

} // namespace

namespace native {

// func_800DDB10 (set_up_match_hud)
// Builds the whole in-match HUD for the given area: decides how many player panels to place,
// resets counters and popups, loads the HUD pictures and palettes, builds every quad part and
// screen bone (count popups, rumble countdown, player panels, spirit bars, icons, name plates)
// and finally draws the wrestler names into their plates.
void glb_set_up_match_hud(s32 area) {
    s32 r17 = 0;

    const u32 slot_count = static_cast<u32>(nm_slot_count());
    const u16 greyscale_kept = nm::greyscale_mode();
    const s32 match_flags = nm::match_flags();
    nm::greyscale_mode() = 0u;
    nm::hud_placed_players() = static_cast<u16>(area & 0xFF);

    // How many player panels: all slots in multi-man/expanded matches, otherwise by match type (+1 when match flag
    // 0x80000 is set).
    if ((match_flags & 0x6000) || slot_count > 4) {
        nm::hud_placed_players() = static_cast<u16>(slot_count);
    } else {
        u32 placed_players = 3u;
        if ((match_flags & 0x28000) || (placed_players = 2u, (match_flags & 0x11000) != 0)) {
            nm::hud_placed_players() = static_cast<u16>(placed_players);
        }
        if (nm::match_flags() & 0x80000) {
            nm::hud_placed_players() = static_cast<u16>(nm::hud_placed_players() + 1u);
        }
    }

    // A fresh match starts with the count message pending and the panels hidden; an area change keeps them on.
    if (nm::match_area_changed() == 0) {
        nm::hud_count_message_pending() = 1;
        nm::hud_panels_enabled() = 0;
    } else {
        nm::hud_count_message_pending() = 0;
        nm::hud_panels_enabled() = 1;
    }

    nm::result_up() = 0;
    nm::referee_count() = 0;
    nm::count_out_number() = 0;
    ::game::reset_rumble_final_hud();

    u32 player = 0u;
    u32 slot_marks_at = nm::addr::rw_rumble_count_digits;
    s32 player_bones_offset = 0;
    // Hide every bone of the HUD's bone tables before building.
    do {
        u32 i = 0u;
        u32 mark_at = slot_marks_at;
        r17 = static_cast<s32>(player_bones_offset);
        s32 bone_at = static_cast<s32>(nm::addr::player_hud_number_bones);
        do {
            // Reserve extra DL capacity on bone (0, 0) for native Royal Rumble Final 4/3/2 countdown labels.
            const s32 dl_cmds = (player == 0u && i == 0u) ? 0x140 : 0x20;
            native::gta_set_up_hidden_bone_at(player_bones_offset + bone_at, dl_cmds);
            const s32 s1_in = r17;
            const s32 draw_obj = *P<s32>(static_cast<u32>(s1_in) + nm::addr::hud_number_draw_objects);
            const s32 s1_in_2 = r17;
            r17 = static_cast<s32>(s1_in_2 + 0xDC);
            bone_at += 0xDC;
            i += 1u;
            *P<s32>(static_cast<u32>(draw_obj)) = *P<s32>(static_cast<u32>(draw_obj)) | 0x80;
            *P<s8>(mark_at) = -1;
            mark_at += 1u;
        } while (i < 3u);
        slot_marks_at += 3u;
        player += 1u;
        player_bones_offset += 0x294;
    } while (player < slot_count);

    u32 j = 0u;
    u32 bone_at_2 = nm::addr::hud_extra_bones;
    do {
        native::gta_set_up_hidden_bone_at(static_cast<s32>(bone_at_2), 0x20);
        j += 1u;
        bone_at_2 += 0xDCu;
    } while (j < 5u);

    u32 k = 0u;
    s32 file_high = 0x02DC0000;
    r17 = static_cast<s32>(0x02DC0000);
    u32 picture_at = nm::addr::hud_digit_pictures;
    // Load the count/popup pictures and build their quad parts and bones.
    do {
        native::sls_load_picture_and_palette(static_cast<s32>(picture_at), file_high >> 16, 0x2DB);
        file_high = r17 + 0x10000;
        r17 = static_cast<s32>(file_high);
        k += 1u;
        picture_at += 8u;
    } while (k < 0xBu);

    u32 part_index = 0u;
    s32 file_a_high = 0x02E80000;
    r17 = static_cast<s32>(nm::addr::pin_count_sprite_b_1);
    s32 file_b_high = 0x02EC0000;
    u32 part_at = nm::addr::pin_count_sprite_1;
    do {
        native::ama_build_hud_quad_part(static_cast<s32>(part_at), 2);
        native::chs_set_hud_part_picture_tinted(static_cast<s32>(part_at), file_b_high >> 16, 0x2EB, 0x10);
        const s32 part_b = r17;
        native::ama_build_hud_quad_part(part_b, 2);
        const s32 part_b2 = r17;
        native::chs_set_hud_part_picture_tinted(part_b2, file_a_high >> 16, 0x2E7, 0x10);
        file_a_high += 0x10000;
        r17 = static_cast<s32>(r17 + 0x34);
        file_b_high += 0x10000;
        part_index += 1u;
        part_at += 0x34u;
    } while (part_index < 3u);

    native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::hud_popup_2_bone));
    native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::hud_popup_1_bone));

    u32 digit_group = 0u;
    s32 popup_bone_off = 0;
    s32 digit_group_off = 0;
    do {
        u32 digit = 0u;
        const s32 group_base = digit_group_off;
        s32 pal_b_high = 0x02EF0000;
        s32 pic_b_high = 0x02F00000;
        u32 record_at = nm::addr::count_out_digit_parts_b;
        s32 pal_a_high = 0x03030000;
        s32 pic_a_high = 0x03040000;
        s32 part_a_base = static_cast<s32>(nm::addr::count_out_first_digit_parts);
        r17 = static_cast<s32>(nm::addr::count_out_first_digit_parts);
        do {
            const s32 part_a = group_base + part_a_base;
            native::ama_build_hud_quad_part(part_a, 2);
            native::chs_set_hud_part_picture_tinted(part_a, pic_a_high >> 16, pal_a_high >> 16, 0x10);
            const s32 part_b = group_base + static_cast<s32>(record_at);
            native::ama_build_hud_quad_part(part_b, 2);
            native::chs_set_hud_part_picture_tinted(part_b, pic_b_high >> 16, pal_b_high >> 16, 0x10);
            pal_b_high += 0x20000;
            pic_b_high += 0x20000;
            record_at += 0x34u;
            pal_a_high += 0x20000;
            pic_a_high += 0x20000;
            digit += 1u;
            part_a_base = r17 + 0x34;
            r17 = static_cast<s32>(part_a_base);
        } while (digit < 0xAu);
        native::chs_set_up_hud_screen_bone(popup_bone_off + static_cast<s32>(nm::addr::hud_popup_4_bone));
        native::chs_set_up_hud_screen_bone(popup_bone_off + static_cast<s32>(nm::addr::hud_popup_3_bone));
        popup_bone_off += 0xDC;
        digit_group += 1u;
        digit_group_off += 0x208;
    } while (digit_group < 2u);

    // Reset the count-out and count message state.
    nm::count_out_number() = -1;
    nm::count_out_popup_frames() = -1;
    nm::hud_queued_count_message() = static_cast<u16>(-1);
    nm::hud_queued_message_delay() = 0;
    nm::hud_count_message_frames() = -1;
    nm::hud_count_value() = -1;
    nm::hud_count_shown() = -1;

    u32 rumble_idx = 0u;
    s32 rumble_pal_high = 0x04410000;
    s32 rumble_pic_high = 0x04420000;
    r17 = static_cast<s32>(0x04420000);
    u32 rumble_pic_at = nm::addr::rumble_countdown_pictures;
    // Rumble countdown pictures, parts and bones.
    do {
        native::sls_load_picture_and_palette(static_cast<s32>(rumble_pic_at), rumble_pic_high >> 16, rumble_pal_high >> 16);
        rumble_pal_high += 0x20000;
        rumble_pic_high = r17 + 0x20000;
        r17 = static_cast<s32>(rumble_pic_high);
        rumble_idx += 1u;
        rumble_pic_at += 8u;
    } while (rumble_idx < 0xCu);

    r17 = static_cast<s32>(nm::addr::rumble_countdown_frame_part);
    native::ama_build_hud_quad_part(static_cast<s32>(nm::addr::rumble_countdown_frame_part), 1);
    native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::rumble_countdown_panel_bone));
    native::ama_build_hud_quad_part(static_cast<s32>(nm::addr::rumble_countdown_part), 1);
    native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::rumble_countdown_number_bone));
    nm::rumble_countdown_shown() = -1;
    nm::rumble_countdown_offset() = 0x6E;
    native::core_set_part_picture_pointers(static_cast<s32>(nm::addr::rumble_countdown_part), static_cast<s32>(nm::addr::rumble_countdown_pictures));
    const s32 rumble_frame_part = r17;
    native::core_set_part_picture_pointers(rumble_frame_part, static_cast<s32>(nm::addr::rumble_countdown_pictures_11));

    u32 copy_off = 0u;
    s32 below_slot_count = 0;
    do {
        *P<s32>(nm::addr::hud_player_picture_copies + copy_off) = 0;
        *P<s32>(nm::addr::player_hud_picture_palettes + copy_off) = 0;
        copy_off += 8u;
        below_slot_count = game::below_slot_count_x8();
    } while (below_slot_count != 0);

    // Player panel source pictures, palettes and the mark/special/danger icons.
    native::sls_load_picture_and_palette(static_cast<s32>(nm::addr::player_hud_source_pictures), 0x348, 0x33C);
    native::sls_load_picture_and_palette(static_cast<s32>(nm::addr::player_hud_source_pictures_1), 0x349, 0x33C);

    u32 pal_idx = 0u;
    u32 entry_at = nm::addr::hud_palette_table;
    r17 = static_cast<s32>(nm::addr::hud_palette_pairs);
    u32 pal_pair_off = 0u;
    s32 pal_pair_ptr = static_cast<s32>(nm::addr::hud_palette_pairs);
    do {
        *P<s32>(nm::addr::hud_palette_pairs + pal_pair_off) = 0;
        const s32 palette = *P<s16>(entry_at);
        entry_at += 2u;
        r17 = static_cast<s32>(r17 + 8);
        pal_pair_off += 8u;
        pal_idx += 1u;
        native::sls_load_picture_and_palette(pal_pair_ptr, 0, palette);
        pal_pair_ptr = r17;
    } while (pal_idx < 0x14u);

    native::sls_load_picture_and_palette(static_cast<s32>(nm::addr::player_hud_mark_picture), 0x34B, 0x34A);
    native::sls_load_picture_and_palette(static_cast<s32>(nm::addr::player_hud_special_picture), 0x34F, 0x34E);
    native::sls_load_picture_and_palette(static_cast<s32>(nm::addr::player_hud_danger_picture), 0x351, 0x350);

    r17 = static_cast<s32>(((nm::match_flags() & 0x02000000) == 0) ? nm::addr::hud_panel_picture_files : nm::addr::hud_panel_picture_files_alt);
    u32 panel_pic_idx = 0u;
    u32 panel_pair_at = nm::addr::hud_panel_picture_pairs;
    do {
        const s32 pair_dst = static_cast<s32>(panel_pair_at);
        const s32 file_id = *P<u16>(static_cast<u32>(r17));
        r17 = static_cast<s32>(r17 + 2);
        panel_pair_at += 8u;
        panel_pic_idx += 1u;
        native::sls_load_picture_and_palette(pair_dst, static_cast<s32>(static_cast<s16>(file_id + 1)), static_cast<s32>(static_cast<s16>(file_id)));
    } while (panel_pic_idx < 4u);

    native::ama_build_hud_quad_part(static_cast<s32>(nm::addr::hud_top_left_quad_part), 1);
    r17 = static_cast<s32>(nm::addr::hud_extra_quad_bone);
    native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::hud_extra_quad_bone));
    native::core_set_part_picture_pointers(static_cast<s32>(nm::addr::hud_top_left_quad_part), static_cast<s32>(nm::addr::hud_panel_picture_pairs_1));
    const s32 extra_quad_bone = r17;

    r17 = static_cast<s32>(glb_hi(nm::addr::match_slot_controllers));
    r17 = static_cast<s32>(nm::addr::match_slot_controllers);

    nm::HudSpriteData quad{};
    quad.x = 0x40;
    quad.y = 0x18;
    quad.anchor_x = 0.0f;
    quad.anchor_y = 0.0f;
    quad.scale_x = 2.0f;
    quad.scale_y = 1.0f;
    quad.red = 0xFFu;
    quad.green = 0xFFu;
    quad.blue = 0xFFu;
    quad.alpha = 0xFFu;
    native::maf_place_hud_quad_points_native(P<void>(extra_quad_bone), P<void>(nm::addr::hud_top_left_quad_part), quad);

    u32 slot_idx = 0u;
    u32 superstar_entry = nm::addr::match_slot_superstars;
    u32 bone_off = 0u;
    u32 panel_part_at = nm::addr::player_hud_panel_parts;
    u32 part_off = 0u;
    // One panel per slot: choose its picture by match type and slot, then build the panel, spirit bar and icon parts.
    do {
        native::ama_build_hud_quad_part(static_cast<s32>(panel_part_at), 1);
        const bool is_left_panel = (slot_count > 4u) ? ((slot_idx & 2u) == 0u) : (slot_idx < 2u);
        s32 pic_file = is_left_panel ? 0x348 : 0x349;
        u32 pal_file = 0x33Du;
        if (*P<s32>(superstar_entry) > 0) {
            const s32 mflags = nm::match_flags();
            if (!(mflags & 0x11000)) {
                const bool is_first_pair = is_left_panel;
                const s32 pad_idx = *P<s32>(static_cast<u32>(r17));
                if (mflags & 0xC000) {
                    const u32 pad_table = is_first_pair ? nm::addr::hud_panel_picture_by_pad_a : nm::addr::hud_panel_picture_by_pad_b;
                    pic_file = static_cast<s32>(*P<s8>(pad_table + static_cast<u32>(pad_idx))) + 0x340;
                    pal_file = *P<u16>(nm::addr::hud_palette_table + static_cast<u32>(pad_idx * 4));
                } else {
                    u8 pad_val;
                    if (is_first_pair) {
                        pad_val = *P<u8>(nm::addr::hud_panel_picture_by_pad_a + static_cast<u32>(pad_idx));
                        pal_file = 0x32Du;
                    } else {
                        pad_val = *P<u8>(nm::addr::hud_panel_picture_by_pad_b + static_cast<u32>(pad_idx));
                        pal_file = 0x331u;
                    }
                    pic_file = static_cast<s32>(static_cast<s8>(pad_val)) + 0x340;
                }
            } else {
                u8 pad_val;
                if (slot_idx != 0u) {
                    pal_file = 0x330u;
                    const s32 pad_idx = *P<s32>(static_cast<u32>(r17));
                    pad_val = *P<u8>(nm::addr::hud_panel_picture_by_pad_b + static_cast<u32>(pad_idx));
                } else {
                    const s32 pad0 = nm::match_slot_controllers();
                    pad_val = *P<u8>(nm::addr::hud_panel_picture_by_pad_a + static_cast<u32>(pad0));
                    pal_file = 0x32Cu;
                }
                pic_file = static_cast<s32>(static_cast<s8>(pad_val)) + 0x340;
            }
        }
        const s32 pair_dst = static_cast<s32>(nm::addr::hud_player_picture_copies + slot_idx * 8u);
        native::sls_load_picture_and_palette(pair_dst, static_cast<s32>(static_cast<s16>(pic_file)), static_cast<s32>(static_cast<s16>(pal_file)));
        native::core_set_part_picture_pointers(static_cast<s32>(panel_part_at), pair_dst);
        native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::player_hud_panel_bones + bone_off));
        native::ama_build_hud_quad_part(static_cast<s32>(nm::addr::player_hud_spirit_bar_parts + part_off), 1);
        native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::player_hud_spirit_bar_bones + bone_off));
        native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::hud_special_quad_bones + bone_off));

        const s32 mark_part = static_cast<s32>(nm::addr::player_hud_mark_parts + part_off);
        native::ama_build_hud_quad_part(mark_part, 0);
        native::core_set_part_picture_pointers(mark_part, static_cast<s32>(nm::addr::player_hud_mark_picture));

        const s32 spec_part = static_cast<s32>(nm::addr::player_hud_special_parts + part_off);
        native::ama_build_hud_quad_part(spec_part, 0);
        native::core_set_part_picture_pointers(spec_part, static_cast<s32>(nm::addr::player_hud_special_picture));

        const s32 danger_part = static_cast<s32>(nm::addr::player_hud_danger_parts + part_off);
        native::ama_build_hud_quad_part(danger_part, 0);
        native::core_set_part_picture_pointers(danger_part, static_cast<s32>(nm::addr::player_hud_danger_picture));

        native::chs_set_up_hud_screen_bone(static_cast<s32>(nm::addr::player_hud_icon_bones + bone_off));

        const s32 quad3_part = static_cast<s32>(nm::addr::hud_player_quad3_parts + part_off);
        native::ama_build_hud_quad_part(quad3_part, 1);
        if (!(nm::match_flags() & 0x110000)) {
            if (*P<s32>(superstar_entry) > 0) {
                native::core_set_part_picture_pointers(quad3_part, static_cast<s32>(nm::addr::hud_panel_picture_pairs));
            }
        } else {
            native::core_set_part_picture_pointers(quad3_part, static_cast<s32>(nm::addr::hud_panel_picture_pairs_2));
        }

        superstar_entry += 4u;
        bone_off += 0xDCu;
        panel_part_at += 0x34u;
        part_off += 0x34u;
        slot_idx += 1u;
        r17 = static_cast<s32>(r17 + 4);
    } while (slot_idx < slot_count);

    // Read the small font and name plate data, then build a plate per player.
    native::files_read_native(0x396, static_cast<s32>(nm::addr::small_font_glyph_sheet));
    native::files_read_native(0x394, static_cast<s32>(nm::addr::hud_name_plate_palette));
    r17 = static_cast<s32>(nm::addr::rumble_entrant_name_plate);
    native::files_read_native(0x395, static_cast<s32>(nm::addr::rumble_entrant_name_plate));

    u32 plate_idx = 0u;
    u32 plate_pic_pair = nm::addr::rumble_name_plate_pictures;
    u32 plate_part_at = nm::addr::player_hud_name_plate_parts;
    u32 plate_bone_at = nm::addr::player_hud_name_plate_bones;
    u32 plate_off = 0u;
    r17 = static_cast<s32>(native::six_rw_namebuf_addr());
    do {
        const s32 buf_ptr = r17;
        native::files_read_native(0x395, buf_ptr);
        const s32 buf_ptr2 = r17;
        *P<s32>(nm::addr::rumble_name_plate_pictures + plate_off) = buf_ptr2;
        *P<s32>(nm::addr::rumble_name_plate_palettes + plate_off) = static_cast<s32>(nm::addr::hud_name_plate_palette);
        native::chs_set_up_hud_screen_bone(static_cast<s32>(plate_bone_at));
        native::ama_build_hud_quad_part(static_cast<s32>(plate_part_at), 1);
        native::core_set_part_picture_pointers(static_cast<s32>(plate_part_at), static_cast<s32>(plate_pic_pair));
        plate_pic_pair += 8u;
        plate_part_at += 0x34u;
        plate_bone_at += 0xDCu;
        plate_off += 8u;
        plate_idx += 1u;
        r17 = static_cast<s32>(r17 + 0x410);
    } while (plate_idx < slot_count);

    // Final placement, HUD sprites, and the names drawn into the plates.
    native::gcf_place_player_hud_parts();
    native::hfs_init_hud_sprites();
    nm::greyscale_mode() = greyscale_kept;

    u32 name_idx = 0u;
    s32 shifted_idx = 0;
    do {
        native::hfs_draw_name_into_plate(shifted_idx >> 16);
        name_idx += 1u;
        shifted_idx = static_cast<s32>(name_idx << 16);
    } while (name_idx < slot_count);
}

// func_800E38A4 (two_man_ring_camera)
// Match camera for a shot framing two wrestlers. Works out the midpoint and the distance
// between them, the zoom to use, picks or keeps a camera shot (random angles during moves,
// fixed views otherwise), limits how far the eye may swing in one go, and eases the camera
// toward the result. Mode bit 0x80 snaps instead of easing; the low bits can force a shot.
void glb_two_man_ring_camera_pair(u32 mode, u16 slot_a, u16 slot_b) {
    const u16 mode_u16 = static_cast<u16>(mode);
    const u32 first_off = static_cast<u32>(slot_a) * 0x14u;
    const u32 second_off = static_cast<u32>(slot_b) * 0x14u;

    // Separation of the pair on each axis and their midpoint.
    const f32 mag_x = native::math_fabsf(*P<f32>(nm::addr::slot_place_x + first_off) - *P<f32>(nm::addr::slot_place_x + second_off));
    const f32 gap_x = static_cast<f32>(static_cast<f64>(mag_x) * nm::f64_1p1_3());
    const f32 gap_y = native::math_fabsf(*P<f32>(nm::addr::slot_place_y + first_off) - *P<f32>(nm::addr::slot_place_y + second_off));
    const f32 mag_z = native::math_fabsf(*P<f32>(nm::addr::slot_place_z + first_off) - *P<f32>(nm::addr::slot_place_z + second_off));

    f32 gap = mag_z;
    if (mag_z < gap_x) {
        gap = gap_x;
    }
    if (gap < gap_y) {
        gap = gap_y;
    }

    const u32 off0 = static_cast<u32>(slot_a) * 0x14u;
    const u32 off1 = static_cast<u32>(slot_b) * 0x14u;
    const f64 half = nm::f64_0p5_22();
    const f64 scaled_gap = static_cast<f64>(static_cast<f32>(static_cast<f64>(gap) * nm::f64_0p02_4()));
    f32 mid_x = static_cast<f32>(static_cast<f64>(*P<f32>(nm::addr::slot_place_x + off0) + *P<f32>(nm::addr::slot_place_x + off1)) * half);
    f32 mid_y = static_cast<f32>(static_cast<f64>(*P<f32>(nm::addr::slot_place_y + off0) + *P<f32>(nm::addr::slot_place_y + off1)) * half);
    f32 mid_neg_z = static_cast<f32>(static_cast<f64>(-(*P<f32>(nm::addr::slot_place_z + off0) + *P<f32>(nm::addr::slot_place_z + off1))) * half);

    f32 wanted_zoom;
    // Wanted zoom from the separation and how far up-stage the pair is.
    if (scaled_gap < nm::f64_5_3()) {
        wanted_zoom = (static_cast<f64>(gap_y) < nm::f64_150()) ? 2.0f : 4.0f;
    } else {
        const f64 mid_neg_z_d = static_cast<f64>(mid_neg_z);
        if (nm::f64_minus_280_2() <= mid_neg_z_d) {
            if (scaled_gap < nm::f64_12()) {
                wanted_zoom = 8.0f;
            } else if (scaled_gap < nm::f64_19()) {
                wanted_zoom = 16.0f;
                mid_x = static_cast<f32>(static_cast<f64>(mid_x) * half);
                mid_neg_z = static_cast<f32>(mid_neg_z_d * half);
            } else {
                wanted_zoom = 21.0f;
                mid_neg_z = 0.0f;
                mid_x = 0.0f;
            }
        } else {
            wanted_zoom = static_cast<f32>(scaled_gap * nm::f64_0p8_3());
        }
    }

    if (!(mode_u16 & 0x80u)) {
        const f32 cur_zoom = nm::camera_zoom();
        nm::camera_zoom() = static_cast<f32>(static_cast<f64>(cur_zoom) - (static_cast<f64>(cur_zoom - wanted_zoom) * nm::f64_0p1_5()));
    } else {
        nm::camera_zoom() = wanted_zoom;
    }

    const f32 dist_xz = native::math_sqrtf(static_cast<f32>((gap_x * gap_x) + (mag_z * mag_z)));
    const u32 p0_off = static_cast<u32>(slot_a) * 0x14u;
    const s32 in_bounds_0 = native::phys_inside_area_bounds(*P<f32>(nm::addr::slot_place_x + p0_off), *P<f32>(nm::addr::slot_place_z + p0_off));
    const u32 p1_off = static_cast<u32>(slot_b) * 0x14u;
    const s32 in_bounds_1 = native::phys_inside_area_bounds(*P<f32>(nm::addr::slot_place_x + p1_off), *P<f32>(nm::addr::slot_place_z + p1_off));
    const s32 either_outside = ((in_bounds_0 << 16) == 0) | ((in_bounds_1 << 16) == 0);

    // Shot selection: a forced shot from the caller, or one chosen from the pair's animation pose.
    if ((static_cast<u32>(mode_u16) << 16) != 0u) {
        if ((nm::two_man_camera_view_chosen() == 0u) || (nm::two_man_camera_shot() != static_cast<s32>(mode_u16 & 0x3Fu))) {
            nm::two_man_camera_view_frames() = 0u;
            nm::two_man_camera_shot() = static_cast<s16>(mode_u16 & 0x3Fu);
            nm::two_man_camera_view_chosen() = 1u;
        } else {
            nm::two_man_camera_view_frames() = static_cast<u16>(nm::two_man_camera_view_frames() + 1u);
        }
    } else {
        s32 pose_bits = 0;
        game::camera_slot_mask_any_count();
        const s32 mask_s5 = nm::rw_cam_view();
        const u16 pair_slots[2] = { slot_a, slot_b };
        for (u32 i = 0u; i < 2u; i += 1u) {
            const s32 target_slot = native::wh_target_slot_of(static_cast<s32>(pair_slots[i]));
            if ((mask_s5 >> (target_slot & 31)) & 1) {
                pose_bits |= nm_arg<s32>(native::movex_anim_pose_now(static_cast<s32>(static_cast<s16>(pair_slots[i]))));
            }
        }
        const u32 pose_u16 = static_cast<u32>(pose_bits) & 0xFFFFu;
        if (pose_u16 != 0u) {
            if (nm::two_man_camera_view_chosen() == 0u) {
                nm::two_man_camera_view_chosen() = 1u;
                if (pose_u16 < 9u) {
                    s32 picked;
                    s32 last_shot;
                    do {
                        const s32 rnd = native::math_next_random();
                        picked = (rnd % 5) + 7;
                        last_shot = nm::two_man_camera_last_shot();
                        nm::two_man_camera_shot() = static_cast<s16>(picked);
                    } while (static_cast<s32>(static_cast<s16>(picked)) == last_shot);
                    nm::two_man_camera_last_shot() = static_cast<s16>(picked);
                    if (pose_u16 != 8u) {
                        if (nm::f64_180_2() < static_cast<f64>(dist_xz)) {
                            nm::two_man_camera_shot() = 0;
                        }
                    } else {
                        const s32 bits0 = native::cam_state_bits(static_cast<s32>(slot_a));
                        const s32 bits1 = native::cam_state_bits(static_cast<s32>(slot_b));
                        if ((bits0 | bits1) & 0x10) {
                            if (nm::two_man_camera_shot() == 0xA) {
                                nm::two_man_camera_shot() = 0xD;
                            }
                            const s32 bits0_b = native::cam_state_bits(static_cast<s32>(slot_a));
                            const u32 f0 = static_cast<u32>(slot_a) * 0x14u;
                            const u32 f1 = static_cast<u32>(slot_b) * 0x14u;
                            const f32 dy = (bits0_b & 0x10)
                                ? (*P<f32>(nm::addr::slot_place_x + f0) - *P<f32>(nm::addr::slot_place_x + f1))
                                : (*P<f32>(nm::addr::slot_place_x + f1) - *P<f32>(nm::addr::slot_place_x + f0));
                            nm::camera_pair_angle() = nm_arg<f32>(native::math_atan2f(dy, static_cast<f32>(-mag_z)));
                        } else {
                            nm::two_man_camera_view_chosen() = 0u;
                            nm::two_man_camera_shot() = 0;
                        }
                    }
                } else {
                    nm::two_man_camera_shot() = 0;
                    if (pose_u16 == 9u) {
                        const s32 rnd = native::math_next_random();
                        const s32 adj = (rnd < 0) ? (rnd + 3) : rnd;
                        nm::two_man_camera_shot() = static_cast<s16>((rnd - ((adj >> 2) * 4)) + 0xF);
                    }
                }
                nm::two_man_camera_view_frames() = 0u;
            } else {
                nm::two_man_camera_view_frames() = static_cast<u16>(nm::two_man_camera_view_frames() + 1u);
            }
        } else {
            nm::two_man_camera_view_chosen() = 0u;
            nm::two_man_camera_shot() = 0;
        }
    }

    f32 eye_x = 0.0f;
    f32 eye_y = 0.0f;
    f32 eye_z = 0.0f;
    const s32 shot_case = static_cast<s32>(static_cast<s16>(static_cast<u16>(nm::two_man_camera_shot()) - 1u));
    // Eye position for the chosen shot.
    switch (shot_case) {
    case 0:
        eye_x = mid_x - 380.0f;
        eye_y = 300.0f;
        eye_z = mid_neg_z + 380.0f;
        break;
    case 1:
        eye_x = mid_x - 600.0f;
        eye_y = 500.0f;
        eye_z = mid_neg_z + 600.0f;
        break;
    case 2:
        eye_x = mid_x - 700.0f;
        eye_y = 800.0f;
        eye_z = mid_neg_z + 700.0f;
        break;
    case 3:
        eye_x = mid_x - 100.0f;
        eye_y = (either_outside == 0) ? 130.0f : 400.0f;
        eye_z = mid_neg_z + 300.0f;
        break;
    case 4:
        mid_x = 0.0f;
        eye_x = -500.0f;
        eye_y = 500.0f;
        mid_neg_z = 0.0f;
        mid_y = 200.0f;
        nm::match_camera_at_x() = 0.0f;
        nm::match_camera_at_z() = 0.0f;
        nm::camera_state() = -500.0f;
        nm::match_camera_eye_y() = 500.0f;
        nm::match_camera_eye_z() = -500.0f;
        nm::match_camera_at_y() = 200.0f;
        eye_z = -500.0f;
        break;
    case 5:
        eye_x = 250.0f;
        eye_y = 350.0f;
        eye_z = 250.0f;
        break;
    case 6:
        eye_x = mid_x + 100.0f;
        eye_y = mid_y + 300.0f;
        eye_z = mid_neg_z + 200.0f;
        break;
    case 7:
        eye_y = (either_outside == 0) ? 200.0f : 300.0f;
        eye_z = mid_neg_z;
        eye_x = mid_x + 400.0f;
        break;
    case 8:
        eye_x = mid_x - 400.0f;
        eye_y = (either_outside == 0) ? 150.0f : 300.0f;
        eye_z = mid_neg_z + 100.0f;
        break;
    case 9:
        eye_y = (either_outside == 0) ? 130.0f : 400.0f;
        eye_x = mid_x;
        eye_z = mid_neg_z + 300.0f;
        break;
    case 10:
        eye_x = mid_x;
        eye_z = mid_neg_z + 100.0f;
        eye_y = (either_outside == 0) ? (700.0f - mid_y) : 400.0f;
        break;
    case 11:
        eye_x = mid_x + 10.0f;
        eye_z = mid_neg_z + 100.0f;
        if (either_outside == 0) {
            eye_y = 180.0f - mid_y;
            if (eye_y < 60.0f) {
                eye_z = (mid_neg_z + 300.0f) - mid_y;
            } else {
                eye_y = 400.0f;
            }
            if (nm::two_man_camera_view_frames() >= 0x29u) {
                nm::two_man_camera_shot() = static_cast<s16>((native::math_next_random() % 5) + 7);
            }
        } else {
            eye_y = 400.0f;
        }
        break;
    case 12: {
        const f32 s = native::math_sinf(nm::camera_pair_angle());
        eye_x = mid_x + (s * 300.0f);
        eye_y = (either_outside == 0) ? 130.0f : 400.0f;
        eye_z = mid_neg_z - (native::math_cosf(nm::camera_pair_angle()) * 300.0f);
        break;
    }
    case 13:
        mid_y = nm::slot_1_place_y();
        mid_neg_z = 30.0f - nm::slot_1_place_z();
        mid_x = nm::slot_1_place_x();
        eye_y = 50.0f - mid_y;
        eye_x = mid_x;
        eye_z = mid_neg_z + 20.0f;
        break;
    case 14:
        if (mid_y >= 230.0f) {
            eye_x = mid_x + 200.0f;
            eye_y = 120.0f;
            eye_z = mid_neg_z + 200.0f;
        } else {
            eye_y = 400.0f;
            eye_x = mid_x;
            eye_z = mid_neg_z + 400.0f;
        }
        break;
    case 15:
        eye_y = mid_y + 400.0f;
        eye_x = mid_x;
        eye_z = mid_neg_z + 200.0f;
        break;
    case 16:
        eye_y = 150.0f;
        eye_x = 0.0f;
        if (mid_neg_z >= 0.0f) {
            eye_z = 430.0f;
        } else {
            eye_x = (mid_x >= 0.0f) ? 430.0f : -430.0f;
            eye_z = 0.0f;
        }
        break;
    case 17:
        if (mid_y >= 230.0f) {
            eye_x = (mid_x >= 0.0f) ? 430.0f : -430.0f;
            eye_y = 600.0f;
            eye_z = (mid_neg_z >= 0.0f) ? 430.0f : -430.0f;
        } else {
            eye_x = (mid_x >= 0.0f) ? 480.0f : -480.0f;
            eye_y = 120.0f;
            eye_z = mid_neg_z + 150.0f;
        }
        break;
    default: {
        const s32 mid_in = native::phys_inside_area_bounds(mid_x, mid_neg_z);
        if ((mid_in << 16) == 0) {
            const f64 s09 = nm::f64_0p9();
            mid_neg_z = static_cast<f32>(static_cast<f64>(mid_neg_z) * s09);
            mid_x = static_cast<f32>(static_cast<f64>(mid_x) * s09);
        }
        const f32 zoom2 = nm::camera_zoom();
        const u32 p0 = slot_a;
        eye_y = (zoom2 * 40.0f) + 200.0f;
        eye_x = mid_x;
        eye_z = mid_neg_z + 350.0f + (zoom2 * 80.0f);
        const bool cond_p0 = (*P<f32>(nm::addr::slot_bone_world_y + p0 * 0xB24u) == 0.0f)
            && (nm::f64_280_4() <= static_cast<f64>(*P<f32>(nm::addr::slot_place_z + p0 * 0x14u)));
        bool cond_either = cond_p0;
        if (!cond_either) {
            const u32 p1 = slot_b;
            cond_either = (*P<f32>(nm::addr::slot_bone_world_y + p1 * 0xB24u) == 0.0f)
                && (nm::f64_280_5() <= static_cast<f64>(*P<f32>(nm::addr::slot_place_z + p1 * 0x14u)));
        }
        if (cond_either) {
            const f64 lim400 = nm::f64_400_2();
            const u32 q0 = slot_a;
            const u32 q1 = slot_b;
            if ((static_cast<f64>(*P<f32>(nm::addr::slot_place_z + q0 * 0x14u)) <= lim400)
                || (static_cast<f64>(*P<f32>(nm::addr::slot_place_z + q1 * 0x14u)) <= lim400)) {
                eye_y += 200.0f;
                eye_z -= 200.0f;
                mid_neg_z = static_cast<f32>(static_cast<f64>(mid_neg_z + 50.0f) * nm::f64_1p3());
            }
        }
        break;
    }
    }

    const f32 cur_eye_x = nm::camera_state();
    const f32 cur_at_x = nm::match_camera_at_x();
    const f32 cur_at_z = nm::match_camera_at_z();
    const f32 cur_eye_z = nm::match_camera_eye_z();
    // Keep the eye from swinging more than a quarter turn round the pair at once.
    const f32 cur_ang = native::rom_wrap_radians(native::math_atan2f(static_cast<f32>(cur_eye_x - cur_at_x), static_cast<f32>(cur_eye_z - cur_at_z)));
    const f32 new_ang = native::rom_wrap_radians(native::math_atan2f(static_cast<f32>(eye_x - mid_x), static_cast<f32>(eye_z - mid_neg_z)));
    f32 ang_diff = cur_ang - new_ang;
    const f64 ang_diff_d = static_cast<f64>(ang_diff);
    if (nm::f64_pi() < ang_diff_d) {
        ang_diff = static_cast<f32>(ang_diff_d - nm::f64_2_pi_4());
    } else if (ang_diff_d < nm::f64_minus_3p141592653589793()) {
        ang_diff = static_cast<f32>(ang_diff_d + nm::f64_2_pi_5());
    }
    const f32 abs_diff = native::math_fabsf(ang_diff);
    if (nm::f64_pi_over_2_4() < static_cast<f64>(abs_diff)) {
        const f64 blend = nm::ref<f64>(nm::addr::card_names_layout_two);
        const f32 dz = eye_z - mid_neg_z;
        const f32 dx = eye_x - mid_x;
        const f32 clamped_ang = static_cast<f32>(static_cast<f64>(new_ang) + (static_cast<f64>(ang_diff) * blend));
        const f32 rad = native::math_sqrtf(static_cast<f32>((dx * dx) + (dz * dz)));
        eye_x = mid_x + (rad * native::math_sinf(clamped_ang));
        eye_z = mid_neg_z + (rad * native::math_cosf(clamped_ang));
    } else if ((static_cast<f64>(cur_ang) != 0.0) && (nm::two_man_camera_shot() == 0)) {
        nm::two_man_camera_shot() = 0x13;
    }

    const f32 d_ex = nm::camera_state() - eye_x;
    const f32 d_ay = nm::match_camera_at_y() - mid_y;
    const f32 d_ez = nm::match_camera_eye_z() - eye_z;
    if ((nm::two_man_camera_shot() >= 4) || (native::math_sqrtf(static_cast<f32>((d_ex * d_ex) + (d_ay * d_ay) + (d_ez * d_ez))) >= 80.0f)) {
        nm::camera_shot_eye() = eye_x;
        nm::match_camera_shot_eye_y() = eye_y;
        nm::match_camera_shot_eye_z() = eye_z;
        nm::match_camera_shot_at_x() = mid_x;
        nm::match_camera_shot_at_y() = mid_y;
        nm::match_camera_shot_at_z() = mid_neg_z;
    }
    if (mid_y >= 250.0f) {
        nm::match_camera_shot_at_y() = static_cast<f32>(static_cast<f64>(mid_y) * nm::ref<f64>(nm::addr::card_names_layout_kind_2));
    }

    // Ease (or snap) the live camera toward the shot and publish it for the frame.
    if (!(mode_u16 & 0x80u)) {
        native::gta_ease_toward(static_cast<s32>(nm::addr::camera_shot_eye), static_cast<s32>(nm::addr::camera_state));
        native::gta_ease_toward(static_cast<s32>(nm::addr::match_camera_shot_eye_y), static_cast<s32>(nm::addr::match_camera_eye_y));
        native::gta_ease_toward(static_cast<s32>(nm::addr::match_camera_shot_eye_z), static_cast<s32>(nm::addr::match_camera_eye_z));
        native::gta_ease_toward(static_cast<s32>(nm::addr::match_camera_shot_at_x), static_cast<s32>(nm::addr::match_camera_at_x));
        native::gta_ease_toward(static_cast<s32>(nm::addr::match_camera_shot_at_y), static_cast<s32>(nm::addr::match_camera_at_y));
        native::gta_ease_toward(static_cast<s32>(nm::addr::match_camera_shot_at_z), static_cast<s32>(nm::addr::match_camera_at_z));
    } else {
        nm::camera_state() = nm::camera_shot_eye();
        nm::match_camera_eye_y() = nm::match_camera_shot_eye_y();
        nm::match_camera_eye_z() = nm::match_camera_shot_eye_z();
        nm::match_camera_at_x() = nm::match_camera_shot_at_x();
        nm::match_camera_at_y() = nm::match_camera_shot_at_y();
        nm::match_camera_at_z() = nm::match_camera_shot_at_z();
    }

    nm::camera_copy() = nm::camera_state();
    nm::camera_copy_eye_y() = nm::match_camera_eye_y();
    nm::camera_copy_eye_z() = nm::match_camera_eye_z();
    nm::camera_copy_at_x() = nm::match_camera_at_x();
    nm::camera_copy_at_y() = nm::match_camera_at_y();
    nm::camera_copy_at_z() = nm::match_camera_at_z();
    native::cam_set_frame(static_cast<s32>(nm::addr::camera_copy));
}

void glb_two_man_ring_camera(u32 mode, P<u16> pair) {
    glb_two_man_ring_camera_pair(mode, *P<u16>(pair.a), nm::view::CameraPairView(pair.a).slot_b());
}

// func_800F2028 (draw_story_panels)
// Draws the story mode card: advances each panel's slide-in animation, then draws every panel
// of the current set (title, chapter number, champion names, money, story text with retry
// count, the chapter chart, choice prompts) into the display list.
void glb_draw_story_panels(P<s32> display_list) {
    const u32 commands_addr = display_list.a;
    const s32 panel_set = nm::scene_panel_set();

    // A new panel set was requested: start or snap each panel's slide.
    if (panel_set > 0) {
        s32 entry_at = *P<s32>(nm::addr::story_panel_set_scripts + static_cast<u32>(panel_set * 4));
        u32 entry_idx = *P<u8>(static_cast<u32>(entry_at));
        if (entry_idx < 0xDu) {
            u32 entry_at_2 = static_cast<u32>(entry_at) + 1u;
            do {
                const u32 panel_off = entry_idx * 8u;
                const u32 panel_addr = nm::addr::story_panels + panel_off;
                nm::view::StoryPanelView(panel_addr).target() = nm::view::CharPairView(entry_at_2).w1_u16();
                const u8 target_y = *P<u8>(entry_at_2);
                const u16 prev_cnt = nm::view::StoryPanelView(panel_addr).counter();
                nm::view::StoryPanelView(panel_addr).target_y() = target_y;

                bool snap = (prev_cnt >= 0x200u);
                if (!snap) {
                    if (prev_cnt == 0u) {
                        nm::view::StoryPanelView(panel_addr).x() = static_cast<u16>(nm::view::StoryPanelView(panel_addr).target() & 0x1FFu);
                        nm::view::StoryPanelView(panel_addr).y() = nm::view::StoryPanelView(panel_addr).target_y();
                    }
                    const s32 next_cnt = static_cast<s32>(nm::view::StoryPanelView(panel_addr).counter()) + 0x20;
                    nm::view::StoryPanelView(panel_addr).counter() = static_cast<u16>(next_cnt);
                    if ((static_cast<u32>(next_cnt) & 0xFFFFu) >= 0x100u) {
                        if (nm::view::StoryPanelView(panel_addr).x() == (nm::view::StoryPanelView(panel_addr).target() & 0x1FFu)) {
                            if (nm::view::StoryPanelView(panel_addr).y() == nm::view::StoryPanelView(panel_addr).target_y()) {
                                nm::view::StoryPanelView(panel_addr).counter() = 0x200u;
                            }
                        }
                    }
                    const s32 still_sliding = (nm::view::StoryPanelView(panel_addr).counter() < 0x200u) ? 1 : 0;
                    if (still_sliding == 0) {
                        snap = true;
                    }
                }
                if (snap) {
                    const u16 tgt = nm::view::StoryPanelView(panel_addr).target();
                    const u8 ty = nm::view::StoryPanelView(panel_addr).target_y();
                    nm::view::StoryPanelView(panel_addr).counter() = 0x200u;
                    nm::view::StoryPanelView(panel_addr).x() = static_cast<u16>(tgt & 0x1FFu);
                    nm::view::StoryPanelView(panel_addr).y() = ty;
                }
                entry_at += 4;
                nm::view::StoryPanelView(panel_addr).counter() = static_cast<u16>(nm::view::StoryPanelView(panel_addr).counter() | 0x800u);
                entry_idx = *P<u8>(static_cast<u32>(entry_at));
                entry_at_2 += 4u;
            } while (entry_idx < 0xDu);
        }
    }

    auto draw_squeezed = [&](s32 text_ptr, u32 px, u32 py, s32 flags) {
        native::hfs_draw_text_squeezed_to_width(P<P<void>>(commands_addr), text_ptr, static_cast<s32>(px), static_cast<s32>(py), 0xF0, 0x8030, flags);
    };

    auto draw_big_font = [&](s32 text_ptr, u32 px, u32 py, s32 scale, s32 flags) {
        native::gea_draw_big_font_text_at(P<P<void>>(commands_addr), text_ptr, static_cast<s32>(px), static_cast<s32>(py), scale, flags);
    };

    auto draw_choices = [&](s32 text_ptr, u32 px, s32 py, s32 tb_state) {
        native::cfg_draw_choice_lines(P<P<void>>(commands_addr), text_ptr, static_cast<s32>(px), static_cast<s32>(py), tb_state, 0);
    };

    u32 kind = 0u;
    u32 panel_x_addr = nm::addr::story_panels;
    u32 panel_tgt_addr = nm::addr::story_panel_targets;
    // Per panel: step its slide toward the target and work out its alpha.
    do {
        u32 counter_val = nm::view::StoryPanelTargetView(panel_tgt_addr).counter();
        s32 counter_low = static_cast<s32>(counter_val & 0x7FFu);
        if ((counter_val & 0x800u) == 0u) {
            if (counter_val >= 0x201u) {
                nm::view::StoryPanelTargetView(panel_tgt_addr).counter() = 0u;
            }
            const s32 dec = static_cast<s32>(nm::view::StoryPanelTargetView(panel_tgt_addr).step_byte()) - 0x20;
            const s32 mask = (~dec) >> 31;
            nm::view::StoryPanelTargetView(panel_tgt_addr).counter() = static_cast<u16>(dec & mask);
            counter_val = nm::view::StoryPanelTargetView(panel_tgt_addr).counter();
            counter_low = static_cast<s32>(counter_val & 0x7FFu);
        }
        nm::view::StoryPanelTargetView(panel_tgt_addr).counter() = static_cast<u16>(counter_low);

        if (counter_low != 0) {
            u32 alpha = counter_val & 0xFFu;
            u32 x;
            u32 y;
            if ((counter_val & 0x100u) != 0u) {
                const u16 tgt_val = *P<u16>(panel_tgt_addr);
                const u32 px_val = *P<u16>(panel_x_addr);
                s32 dx = static_cast<s32>((tgt_val & 0x1FFu) - px_val) * static_cast<s32>(alpha);
                if (dx < 0) {
                    dx += 0xFF;
                }
                const s32 py_val = nm::view::StoryPanelTargetView(panel_tgt_addr).target_x();
                s32 dy = (static_cast<s32>(nm::view::StoryPanelTargetView(panel_tgt_addr).target_y()) - py_val) * static_cast<s32>(alpha);
                x = px_val + static_cast<u32>(dx >> 8);
                if (dy < 0) {
                    dy += 0xFF;
                }
                const s32 dy_step = dy >> 8;
                y = static_cast<u32>(py_val + dy_step);
                alpha = 0xFFu;
            } else {
                x = *P<u16>(panel_x_addr);
                y = nm::view::StoryPanelTargetView(panel_tgt_addr).target_x();
                if (static_cast<u32>(counter_low) >= 0x100u) {
                    alpha = 0xFFu;
                }
            }

            const u16 tgt_flags = *P<u16>(panel_tgt_addr);
            s32 draw_flags = (static_cast<s32>(tgt_flags) * 4) & 0x800;
            if ((tgt_flags & 0x400u) != 0u) {
                draw_flags |= 0x100;
            }
            if ((tgt_flags & 0x8000u) != 0u) {
                draw_flags |= 1;
            }

            const u32 cmd = static_cast<u32>(*P<s32>(commands_addr));
            nm::view::GfxView(cmd)[0].w0() = static_cast<s32>(0xFA000000u);
            nm::view::GfxView(cmd).w1() = alpha;
            nm::view::GfxView(cmd)[1].w0() = static_cast<s32>(0xFB000000u);
            nm::view::GfxView(cmd)[1].w1() = -0x100;
            *P<s32>(commands_addr) = static_cast<s32>(cmd + 0x10u);

            if (kind < 0xDu) {
                // Panel contents by kind.
                switch (kind) {
                case 0: {
                    const s32 champ = nm::story_championship();
                    const s32 str = native::story_card_text(champ + 0xF6A8);
                    draw_squeezed(str, x, y, draw_flags);
                    kind += 1u;
                    break;
                }
                case 1: {
                    const s32 chapter = nm::story_chapter();
                    kind += 1u;
                    const s32 str = native::eng_prefixed_number_text(chapter);
                    native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), str, static_cast<s32>(x), static_cast<s32>(y), 0x8030, draw_flags);
                    break;
                }
                case 2: {
                    if (nm::story_championship() == 1u) {
                        const s32 partner_name = native::menu_superstar_name(static_cast<s32>(nm::story_partner()), static_cast<s32>(nm::story_partner_costume()));
                        const s32 y2 = static_cast<s32>(y) + 0x18;
                        native::hfs_draw_text_squeezed_to_width(P<P<void>>(commands_addr), partner_name, static_cast<s32>(x), y2, 0xF0, 0x8030, draw_flags);
                    }
                    const s32 champ_name = native::menu_superstar_name(static_cast<s32>(nm::story_champion()), static_cast<s32>(nm::story_cast_costumes()));
                    draw_squeezed(champ_name, x, y, draw_flags);
                    kind += 1u;
                    break;
                }
                case 3:
                    if (native::logic_story_money_enabled()) {
                        native::maf_draw_story_money_panel(P<P<void>>(commands_addr), static_cast<s32>(x), static_cast<s32>(y), draw_flags);
                    }
                    kind += 1u;
                    break;
                case 4: {
                    const s32 str = native::eng_prefixed_number_text(static_cast<s32>(nm::story_chapter()));
                    draw_big_font(str, x, y, 0x150, draw_flags);
                    kind += 1u;
                    break;
                }
                case 5: {
                    const s32 node = nm::story_node_now();
                    const s32 str = native::story_card_text(static_cast<s32>(*P<u16>(static_cast<u32>(node))));
                    draw_big_font(str, x, y, 0x100, draw_flags);
                    kind += 1u;
                    break;
                }
                case 6: {
                    const s32 node = nm::story_node_now();
                    s32 line_ptr = native::story_card_text(static_cast<s32>(*P<u16>(static_cast<u32>(node) + 4u)));
                    if (line_ptr != 0) {
                        const s32 line_count = native::chs_count_text_lines(line_ptr);
                        s32 bottom_y = static_cast<s32>(y) + (line_count * 0x10);
                        if (*P<u8>(static_cast<u32>(nm::story_node_now()) + 0xFu) & 0xFu) {
                            bottom_y += 0x18;
                        }
                        const u32 c3 = static_cast<u32>(*P<s32>(commands_addr));
                        const s32 y_m2 = static_cast<s32>(y) - 2;
                        nm::view::GfxView(c3)[0].w0() = static_cast<s32>(0xFCFFFFFFu);
                        nm::view::GfxView(c3)[0].w1() = static_cast<s32>(0xFFFDF6FBu);
                        nm::view::GfxView(c3)[1].w0() = static_cast<s32>(0xFA000000u);
                        nm::view::GfxView(c3)[1].w1() = static_cast<s32>(alpha >> 1);
                        *P<s32>(commands_addr) = static_cast<s32>(c3 + 0x10u);
                        const s32 bottom_p2 = bottom_y + 2;
                        native::hfs_draw_screen_rectangle(P<P<s32>>(commands_addr), 0, y_m2, 0x1DF, bottom_p2);

                        const u32 c4 = static_cast<u32>(*P<s32>(commands_addr));
                        nm::view::GfxView(c4)[0].w0() = static_cast<s32>(0xE7000000u);
                        nm::view::GfxView(c4)[0].w1() = 0;
                        nm::view::GfxView(c4)[1].w0() = static_cast<s32>(0xFA000000u);
                        nm::view::GfxView(c4)[1].w1() = static_cast<s32>(alpha);
                        const s32 c4_next = static_cast<s32>(c4 + 0x10u);
                        *P<s32>(commands_addr) = c4_next;

                        s32 i = 0;
                        if (line_count > 0) {
                            do {
                                if (i != 0) {
                                    line_ptr = nm_arg<s32>(native::chs_skip_text_line(line_ptr));
                                }
                                native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), line_ptr, static_cast<s32>(x), static_cast<s32>(y), 0x31, 0x800);
                                i += 1;
                                const s32 more = (i < line_count) ? 1 : 0;
                                y += 0x10u;
                            } while (i < line_count);
                        }
                        const u8 retries_byte = *P<u8>(static_cast<u32>(nm::story_node_now()) + 0xFu);
                        const s32 max_retries = static_cast<s32>(retries_byte & 0xFu);
                        kind = static_cast<u32>(i + 1);
                        if (max_retries != 0) {
                            const s32 used = nm::story_retries_used();
                            const s32 y_p8 = static_cast<s32>(y) + 8;
                            const s32 left = max_retries - used;
                            const s32 lbl = native::story_card_text(0xF6A7);
                            const s32 x2 = static_cast<s32>(x) + 0x40;
                            native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), lbl, x2, y_p8, 0x30, 0x100);
                            const s32 x3 = static_cast<s32>(x) + 0x48;
                            s32 colour = 0x30;
                            if (left == 0) {
                                colour = 0x130;
                            }
                            native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), left | static_cast<s32>(0xC0000000u), x3, y_p8, colour, 0);
                            kind = static_cast<u32>(left + 1);
                        }
                    } else {
                        kind += 1u;
                    }
                    break;
                }
                case 7: {
                    const s32 sx = nm::chart_scroll_x();
                    const s32 y3 = static_cast<s32>(y) - static_cast<s32>(nm::chart_scroll_y());
                    native::htm_draw_story_chart_panel(P<P<void>>(commands_addr), static_cast<s32>(x) - sx, y3, static_cast<s32>(alpha));
                    kind += 1u;
                    break;
                }
                case 8:
                    kind += 1u;
                    break;
                case 9: {
                    const s32 str = native::story_card_text(0xF6A1);
                    native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), str, static_cast<s32>(x), static_cast<s32>(y), 0x8000, 0x800);
                    kind += 1u;
                    break;
                }
                case 10: {
                    const s32 t3 = native::story_card_text(0xF6A2);
                    native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), t3, static_cast<s32>(x), static_cast<s32>(y), 0x8030, 0x100);
                    const s32 t4 = native::story_card_text(0xF6A3);
                    const s32 xp8 = static_cast<s32>(x) + 8;
                    const s32 yp10 = static_cast<s32>(y) + 0xA;
                    native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), t4, xp8, yp10, 0x30, 0);
                    const s32 node4 = nm::story_node_now();
                    const s32 used2 = nm::story_retries_used();
                    const s32 x4 = static_cast<s32>(x) + 0x30;
                    const s32 rem = static_cast<s32>(*P<u8>(static_cast<u32>(node4) + 0xFu) & 0xFu) - used2;
                    native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), rem | static_cast<s32>(0xC0000000u), x4, yp10, 0x30, 0);
                    const s32 choices_str = native::story_card_text(0xF6A4);
                    draw_choices(choices_str, x, static_cast<s32>(y) + 0x20, nm::text_box_state());
                    kind += 1u;
                    break;
                }
                case 11: {
                    const s32 str = native::story_card_text(0xF6A5);
                    native::gea_draw_big_font_text_at(P<P<void>>(commands_addr), str, static_cast<s32>(x), static_cast<s32>(y), 0x200, 0xC00);
                    kind += 1u;
                    break;
                }
                case 12: {
                    const u32 c5 = static_cast<u32>(*P<s32>(commands_addr));
                    nm::view::Vec3iView(c5).x() = static_cast<s32>(0xFCFFFFFFu);
                    nm::view::Vec3iView(c5).y() = static_cast<s32>(0xFFFDF6FBu);
                    nm::view::Vec3iView(c5).z() = static_cast<s32>(0xFA000000u);
                    nm::view::Vec3iView(c5).w_u() = alpha >> 1;
                    *P<s32>(commands_addr) = static_cast<s32>(c5 + 0x10u);
                    native::hfs_draw_screen_rectangle(P<P<s32>>(commands_addr), 0, 0, 0x1DF, 0xEF);

                    const u32 c6 = static_cast<u32>(*P<s32>(commands_addr));
                    nm::view::Vec3iView(c6).x() = static_cast<s32>(0xE7000000u);
                    nm::view::Vec3iView(c6).y() = 0;
                    nm::view::Vec3iView(c6).z() = static_cast<s32>(0xFA000000u);
                    nm::view::Vec3iView(c6).w_u() = alpha;
                    const s32 c6_next = static_cast<s32>(c6 + 0x10u);
                    *P<s32>(commands_addr) = c6_next;

                    const s32 t5 = native::story_card_text(0xF69C);
                    native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), t5, static_cast<s32>(x), static_cast<s32>(y), 0x8030, 0xC00);
                    const s32 t6 = native::story_card_text(0xF69D);
                    const s32 y4 = static_cast<s32>(y) + 0x18;
                    native::ui_draw_text_at_alpha(static_cast<s32>(commands_addr), t6, static_cast<s32>(x), y4, 0x8030, 0xC00);
                    const s32 choices_str = native::story_card_text(0xF6A4);
                    draw_choices(choices_str, x, static_cast<s32>(y) + 0x2C, nm::text_box_state());
                    kind += 1u;
                    break;
                }
                }
            } else {
                kind += 1u;
            }
        } else {
            kind += 1u;
        }
        panel_tgt_addr += 8u;
        panel_x_addr += 8u;
    } while (static_cast<s32>(kind) < 0xD);

    nm::scene_panel_set() = -1;
}

// func_80124AE4 (wrestler_state_45_hit_reaction)
// State 45: reaction to being hit. Phase 0 applies the move's damage, resolves special cases
// (reversal animations, height-specific reactions, wall or rope hits) and starts the reaction
// animation; phase 1 runs it, checking for rope contact, until the animation ends.
void glb_wrestler_state_45_hit_reaction(P<void> step) {
    const u32 step_addr = step.a;
    s32 anim_id = 0;
    const s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
    const s32 phase = nm::view::WrestlerView(his_record).phase();

    // Phase 1: reaction animation in progress.
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
        if (native::sh_end_pose_is_lying(P<void>((u32)his_record)) != 0) {
            const u32 w = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
            const u8 param = nm::view::WrestlerView(w).anim_param();
            const s16 cur_frame = nm::view::WrestlerView(w).anim_frame();
            if (cur_frame >= LIFT_TRUNC_W_D(static_cast<f64>(static_cast<s32>(param)) * nm::f64_0p75())) {
                nm::view::WrestlerView(w).flags_8a() = static_cast<u16>(nm::view::WrestlerView(w).flags_8a() | 0x2000u);
            }
        }
        const u32 w3 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
        if (nm::view::WrestlerView(w3).anim_file() == 0x2F2F) {
            nm::view::WrestlerView(w3).posture() = static_cast<u8>(nm::view::WrestlerView(w3).posture() | 8u);
        }
        u32 w6 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
        const u32 anim2 = static_cast<u16>(nm::view::WrestlerView(w6).anim_file());
        if (static_cast<u32>(static_cast<s32>(anim2 - 0x2F1Eu)) < 2u) {
            nm::view::WrestlerView(w6).posture() = static_cast<u8>(nm::view::WrestlerView(w6).posture() | 1u);
            w6 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
        }
        const u32 anim3 = static_cast<u16>(nm::view::WrestlerView(w6).anim_file());
        if ((static_cast<u32>(anim3 - 0x311Fu) < 2u) || (static_cast<u32>(anim3 - 0x3136u) < 2u)) {
            nm::view::WrestlerView(w6).flags_8c() = static_cast<u16>(nm::view::WrestlerView(w6).flags_8c() | 0x20u);
        }

        const u32 w4 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
        // Hell in a Cell: ANY strong strike or running strike against an opponent slumped groggy against
        // the closed commentary-side corner panel OR closed ramp-side Cell door blasts them straight through!
        if ((nm::view::WrestlerView(w4).area_bits() & 4) != 0 &&
            native::hiac_is_active() &&
            nm::view::WrestlerView(w4).anim_frame() < 8) {
            const s32 vslot = static_cast<s32>(nm::view::WrestlerView(w4).slot());
            const u32 atk_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).other_record_2()).a);
            u32 hiac_wall = 0u;
            if (native::hiac_wall_groggy_active(vslot, &hiac_wall) && hiac_wall != 0u &&
                native::crowd_running_hit_recent(vslot, atk_rec)) {
                if (native::hiac_try_crash_through_wall(w4, hiac_wall)) {
                    return;
                }
            }
        }
        // Native In-Crowd Fighting: ANY running strike (clothesline, lariat, shoulder tackle, weapon strike —
        // regardless of hit_flags & 0x13 knockdown bits) against an opponent slumped over one of the 4 rounded
        // barricade corners topples them cleanly OVER the barricade into the crowd!
        if ((nm::view::WrestlerView(w4).area_bits() & 4) != 0 &&
            native::arena_crowd_brawl_active() &&
            nm::view::WrestlerView(w4).anim_frame() < 8) {
            const s32 vslot = static_cast<s32>(nm::view::WrestlerView(w4).slot());
            const u32 atk_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).other_record_2()).a);
            u32 bar_wall = 0u;
            if (native::crowd_groggy_active(vslot, &bar_wall) && bar_wall != 0u &&
                native::crowd_running_hit_recent(vslot, atk_rec)) {
                if (native::crowd_try_clothesline_over_barricade(w4, bar_wall)) {
                    return;
                }
            }
        }
        const s32 hf_low = nm::view::WrestlerView(w4).hit_flags() & 0x13;
        if (hf_low == 0) {
            native::wh_find_touching_wrestler(static_cast<s32>(w4), 0x40800000);
            const u32 w5 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
            const s32 hf_low2 = nm::view::WrestlerView(w5).hit_flags() & 0x13;
            if (hf_low2 == 0) {
                const s32 wall_res = native::eng_push_out_of_walls(static_cast<s32>(w5), 0x40000000, 0, 0xFFFFE);
                const s32 wall_low = wall_res & 0xFFFF;
                if (wall_low != 0) {
                    const u32 w_rope = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
                    const s32 in_ring = nm::view::WrestlerView(w_rope).area_bits() & 1;
                    if (in_ring != 0) {
                        const s32 hf_rope = nm::view::WrestlerView(w_rope).hit_flags() & 0x281C0;
                        if (hf_rope != 0) {
                            const s32 early = (nm::view::WrestlerView(w_rope).anim_frame() < 5) ? 1 : 0;
                            if (early != 0) {
                                const s32 mf16 = nm::match_flags() & 0x10000;
                                if (mf16 == 0) {
                                    if (native::phys_at_ropes_back_square(P<void>(w_rope)) != 0) {
                                        const s32 w_dst = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
                                        native::wh_change_state(w_dst, 0x70);
                                        return;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        native::maf_on_animation_ending(P<void>(step_addr), 0x200);
        return;
    }

    // phase == 0
    native::crowd_running_hit_mark(
        static_cast<s32>(nm::view::WrestlerView(his_record).slot()),
        static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).other_record_2()).a));
    auto start_and_advance = [&](s32 w_dst, s32 file_id, s32 kind) {
        native::ama_start_animation(P<void>((u32)w_dst), (u32)file_id, kind);
        const u32 w_adv = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
        const s32 next_phase = nm::view::WrestlerView(w_adv).phase() + 1;
        nm::view::WrestlerView(w_adv).phase() = next_phase;
    };

    const s32 hf19 = nm::view::WrestlerView(his_record).hit_flags() & 0x80000;
    if (hf19 == 0) {
        native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).other_record_2()).a), P<void>((u32)his_record));
    }

    u32 w2 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
    // Reversal flag 0x800 set: choose the outcome path from the move id.
    if (nm::view::WrestlerView(w2).reversal_flags() & 0x800) {
        enum class RevPath { kBlock26, kBlock27, kBlock32, kBlock34 };
        RevPath path = RevPath::kBlock32;

        const u32 other2 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).other_record_2()).a));
        const s32 m = nm::view::WrestlerView(other2).move_index();
        if (m < 0x10B) {
            if (m < 0x109) {
                if (m < 0x102) {
                    if (m < 0x100) {
                        if (m == 0x3D || m == 0x4B) {
                            path = RevPath::kBlock27;
                        } else {
                            path = RevPath::kBlock32;
                        }
                    } else {
                        path = RevPath::kBlock27;
                    }
                } else {
                    const s32 below_264 = (m < 0x108) ? 1 : 0;
                    if (m != 0x107) {
                        const s32 below_261 = (m < 0x105) ? 1 : 0;
                        if (below_264 != 0 && below_261 != 0) {
                            path = RevPath::kBlock32;
                        } else {
                            path = RevPath::kBlock34;
                        }
                    } else {
                        path = RevPath::kBlock26;
                    }
                }
            } else {
                anim_id = 0x3152;
                const s32 new_hf = nm::view::WrestlerView(w2).hit_flags() | 0x420000;
                nm::view::WrestlerView(w2).hit_flags() = new_hf;
                path = RevPath::kBlock32;
            }
        } else {
            if (m < 0x112) {
                if (m < 0x10F && m != 0x10C) {
                    path = (m != 0x10D) ? RevPath::kBlock32 : RevPath::kBlock34;
                } else {
                    path = RevPath::kBlock26;
                }
            } else if (m == 0x113) {
                path = RevPath::kBlock26;
            } else if (m < 0x113) {
                path = RevPath::kBlock34;
            } else {
                const s32 below_278 = (m < 0x116) ? 1 : 0;
                if (m < 0x11A && below_278 == 0) {
                    path = RevPath::kBlock26;
                } else {
                    path = RevPath::kBlock32;
                }
            }
        }

        if (path == RevPath::kBlock26) {
            w2 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
            path = RevPath::kBlock27;
        }
        if (path == RevPath::kBlock27) {
            nm::view::WrestlerView(w2).hit_flags() = nm::view::WrestlerView(w2).hit_flags() | 0x20000;
            const u32 o2 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).other_record_2()).a));
            const u32 mr = static_cast<u32>(static_cast<s32>(P<void>(nm::view::WrestlerView(o2).move_record()).a));
            const u32 w5 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
            s32 add_bit;
            if (nm::view::MoveRecordView(mr).flags() & 0x40) {
                anim_id = 0x3152;
                add_bit = 0x400000;
            } else {
                anim_id = 0x3115;
                add_bit = 0x100000;
            }
            nm::view::WrestlerView(w5).hit_flags() = nm::view::WrestlerView(w5).hit_flags() | add_bit;
            path = RevPath::kBlock32;
        }
        if (path == RevPath::kBlock32) {
            const u32 w7 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
            const s32 in_ring = nm::view::WrestlerView(w7).area_bits() & 1;
            if (in_ring != 0 && native::core_chance_in_1000(0x64) != 0) {
                path = RevPath::kBlock34;
            }
        }
        if (path == RevPath::kBlock34) {
            const u32 w8 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
            nm::view::WrestlerView(w8).hit_flags() = nm::view::WrestlerView(w8).hit_flags() | 0x190000;
            const s32 w9 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            native::wh_change_state(w9, 0x35);
        } else {
            const s32 w_dst = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 hf = nm::view::WrestlerView(w_dst).hit_flags();
            const s32 file_id = anim_id + static_cast<s32>((static_cast<u32>(hf) >> 25) & 1u);
            start_and_advance(w_dst, file_id, 3);
        }
        return;
    }

    // Normal hit: choose the reaction file from the hit flags and hit height.
    if (nm::view::WrestlerView(w2).hit_flags() & 0x40000) {
        const s32 height = nm::view::WrestlerView(w2).thrown_hit_height();
        if (static_cast<u32>(height) < 7u) {
            switch (height) {
            case 1: anim_id = 0x30F5; break;
            case 2: anim_id = 0x30F7; break;
            case 3: anim_id = 0x30F9; break;
            case 4: anim_id = 0x311F; break;
            case 5: anim_id = 0x30FB; break;
            default: anim_id = 0x30F3; break;
            }
        } else {
            anim_id = 0x30F3;
        }
    }

    u32 w3 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
    const s32 hf_react = nm::view::WrestlerView(w3).hit_flags() & 0x20040;
    if (hf_react != 0) {
        anim_id = native::pmc_hit_reaction_file(P<void>(w3), his_record);
        w3 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
    }

    const s32 hf10 = nm::view::WrestlerView(w3).hit_flags();
    if (hf10 & 0x8000) {
        anim_id = static_cast<s32>(nm::view::WrestlerView(w3).unknown_337()) * 2 + 0x3134;
    }
    if (hf10 & 0x80) {
        anim_id = static_cast<s32>(nm::view::WrestlerView(w3).unknown_337()) + 0x3154;
    }
    if (hf10 & 0x20) {
        anim_id = 0x2F20;
    }
    if (hf10 & 4) {
        anim_id = 0x2F20;
        if (hf10 & 8) {
            nm::view::WrestlerView(w3).hit_flags() = (hf10 & 0x02000000) ? (hf10 & static_cast<s32>(0xFDFFFFFFu)) : (hf10 | 0x02000000);
        }
    }

    u32 w4 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
    const s32 hf_b4 = nm::view::WrestlerView(w4).hit_flags() & 0x10;
    if (hf_b4 != 0) {
        anim_id = (native::gla_roll_chance_by_kind(static_cast<s32>(w4), P<void>(0u), 0x10u) != 0) ? 0x2F20 : 0x2F1E;
        w4 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
    }

    const s32 hf_b0 = nm::view::WrestlerView(w4).hit_flags() & 1;
    if (hf_b0 != 0) {
        anim_id = (native::gla_roll_chance_by_kind(static_cast<s32>(w4), P<void>(0u), 0x11u) != 0) ? 0x2F30 : 0x2F2F;
    }

    const u32 w10 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
    const s32 hf13 = nm::view::WrestlerView(w10).hit_flags();
    if (hf13 & 2) {
        anim_id = 0x2F30;
    }
    if (hf13 & 0x100) {
        anim_id = 0x3155;
    }
    const s32 hf_wall = hf13 & 0x08000000;
    if (hf_wall != 0) {
        anim_id = 0x3244;
        const u32 nw_hit = static_cast<u32>(P<void>(nm::view::WrestlerView(w10).nearest_wall()).a);
        const s32 snd = native::brc_hit_sound_for_record(P<void>(static_cast<s32>(nw_hit)));
        const u32 w11 = static_cast<u32>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a));
        const s32 slot_num = nm::view::WrestlerView(w11).slot();
        const s32 snd16 = static_cast<s32>(static_cast<s16>(snd));
        native::gce_play_wrestler_sound(slot_num, (u32)snd16);
        if (nw_hit != 0u && native::hiac_is_active()) {
            native::hiac_on_wall_impact(nw_hit, slot_num, 0.90f);
        }
    }

    s32 w_final = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
    const s32 hf14 = nm::view::WrestlerView(w_final).hit_flags();
    // Decide the follow-up: snap to the rope line, stay in this state, or go to the rope state.
    if (hf14 & 0x200) {
        const s32 zone = nm::view::WrestlerView(w_final).zone_index();
        const s32 ang = *P<s32>(nm::addr::side_angles_2 + static_cast<u32>(zone * 4));
        nm::view::WrestlerView(w_final).facing() = ang;
        const s32 w_snap = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 pos_ptr = w_snap + 0xFC;
        native::phys_snap_to_rope_line(P<void>((u32)w_snap), P<void>((u32)pos_ptr));
        w_final = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        start_and_advance(w_final, 0x326B, 2);
    } else if ((hf14 & 0x1C00) == 0) {
        if ((hf14 & 0x201C3) == 0) {
            anim_id += static_cast<s32>((static_cast<u32>(hf14) >> 25) & 1u);
        }
        const s32 low_mask = hf14 & 0x13;
        const s32 kind = (low_mask != 0) ? 2 : 3;
        start_and_advance(w_final, anim_id, kind);
    } else {
        native::wh_change_state(w_final, 0x70);
    }
}

// func_80121330 (apply_strike_to_target)
// Resolves a strike that has connected. Targets numbered 0x64 and up are match objects and are
// simply knocked. For a wrestler it checks that he can be hit, lets guards and reversals
// answer, handles special places (corner, cage wall, apron), and then chooses the state the
// victim is knocked into from the strike's flags, his stamina and weighted chance.
void glb_apply_strike_to_target(P<void> attacker, s32 target, s32 hit_flags) {
    const u32 atk_addr = attacker.a;
    // Match objects: knock them along the line from the attacker.
    if (target >= 0x64) {
        s32 knock = (-((hit_flags & 0x4418) == 0) & 5) | 4;
        if (hit_flags & 0x106) {
            knock = 6;
        }
        if (hit_flags & 0x200) {
            knock = (nm::view::WrestlerView(atk_addr).state() == 0x27) ? 8 : 7;
        }
        const s32 ang = native::math_angle_to(static_cast<s32>(atk_addr + off::Wrestler::kBodyX), static_cast<s32>(nm::addr::match_object_x_by_target + static_cast<u32>(target * 0xB4)));
        const nm::Vec3f knock_dir = native::math_vector_from_angle_native(ang, 1.0f);
        native::gwm_knock_match_object_vec(target - 0x64, (u32)knock, knock_dir, 0);
        return;
    }

    const u32 vic_addr = kAddrWrestlers + static_cast<u32>(target) * off::Wrestler::kStride;
    const u16 vic_flags80 = nm::view::WrestlerView(vic_addr).flags_80();
    // The victim cannot be hit in his current condition.
    if (!((!(vic_flags80 & 0xC0u) || (vic_flags80 & 0x200u)) && !(nm::view::WrestlerView(vic_addr).state_bits_f6() & 5u))) {
        return;
    }

    const s16 atk_slot = nm::view::WrestlerView(atk_addr).slot();
    nm::view::WrestlerView(atk_addr).timed_flag() = 0;
    const s16 vic_slot = nm::view::WrestlerView(vic_addr).slot();
    nm::view::WrestlerView(vic_addr).link_slot() = static_cast<s32>(atk_slot);
    if (nm::view::WrestlerView(atk_addr).partner_slot_c() != static_cast<s32>(vic_slot)) {
        nm::view::WrestlerView(vic_addr).target_slot() = static_cast<s32>(nm::view::WrestlerView(atk_addr).slot());
    }
    nm::view::WrestlerView(vic_addr).reversal_flags() = hit_flags;
    nm::view::WrestlerView(vic_addr).hit_flags() = 0;
    native::cfg_release_held_object(static_cast<s32>(vic_addr), 0);

    if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x100000) {
        native::gam_mark_dive_from_behind(static_cast<s32>(atk_addr), static_cast<s32>(vic_addr), 1);
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x04000000;
    } else {
        native::gam_mark_dive_from_behind(static_cast<s32>(atk_addr), static_cast<s32>(vic_addr), 0);
        native::wh_copy_move_to_other(static_cast<s32>(atk_addr), static_cast<s32>(vic_addr));
    }

    s32 height_bit;
    // Hit height bit from the victim's thrown-hit height.
    switch (nm::view::WrestlerView(vic_addr).thrown_hit_height()) {
    case 0: height_bit = 0x100000; break;
    case 1: height_bit = 0x200000; break;
    case 2:
    case 5: height_bit = 0x400000; break;
    case 6: height_bit = 0x01000000; break;
    default: height_bit = 0x800000; break;
    }
    nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | height_bit;

    // What the victim was doing: guards, reversal windows and some states end the strike here.
    switch (nm::view::WrestlerView(vic_addr).state()) {
    case 9:
        if ((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x360B) && (nm::view::WrestlerView(atk_addr).area_bits() & 1u)) {
            return;
        }
        break;
    case 0x17:
        nm::view::WrestlerView(vic_addr).reversal_flags() = nm::view::WrestlerView(vic_addr).reversal_flags() | 0x80000;
        break;
    case 0x18:
        if (nm::view::WrestlerView(vic_addr).posture() & 1u) {
            nm::view::WrestlerView(vic_addr).reversal_flags() = nm::view::WrestlerView(vic_addr).reversal_flags() | 0x20000;
        }
        break;
    case 0x1B:
        native::crowd_add_to_spirit(static_cast<s32>(vic_addr), -0xA);
        break;
    case 0x32:
    case 0x33:
    case 0x35:
        if (native::gwm_track_reversal_buttons(static_cast<s32>(vic_addr), 0, 0, 2) != 0) {
            if (native::gce_resolve_strike_reversal(static_cast<s32>(vic_addr), static_cast<s32>(atk_addr)) != 0) {
                return;
            }
        }
        break;
    case 0x34:
        nm::view::WrestlerView(vic_addr).reversal_flags() = nm::view::WrestlerView(vic_addr).reversal_flags() | 0x40000;
        break;
    case 0x4C:
        if (!(nm::view::WrestlerView(vic_addr).control_flags() & 1u)) {
            if (nm::view::WrestlerView(vic_addr).slide_steps() < 3 && native::gce_resolve_strike_reversal(static_cast<s32>(vic_addr), static_cast<s32>(atk_addr)) != 0) {
                return;
            }
            const s32 rf = nm::view::WrestlerView(vic_addr).reversal_flags();
            if (!(rf & 0x100600) && !(nm::view::WrestlerView(vic_addr).flags_8a() & 2u) && (!(rf & 0x40) || !(nm::view::WrestlerView(vic_addr).area_bits() & 0x10u))) {
                native::wh_change_state(static_cast<s32>(vic_addr), 0x4D);
                if (nm::view::WrestlerView(vic_addr).area_bits() & 8u) {
                    nm::view::WrestlerView(vic_addr).phase() = 4;
                }
                return;
            }
        }
        break;
    case 0x4D:
        if (!(nm::view::WrestlerView(vic_addr).control_flags() & 1u)) {
            const s32 rf = nm::view::WrestlerView(vic_addr).reversal_flags();
            if (!(rf & 0x100600) && !(nm::view::WrestlerView(vic_addr).flags_8a() & 2u) && (!(rf & 0x40) || !(nm::view::WrestlerView(vic_addr).area_bits() & 0x10u))) {
                return;
            }
        }
        break;
    case 0xC1:
        nm::view::WrestlerView(vic_addr).reversal_flags() = nm::view::WrestlerView(vic_addr).reversal_flags() | 0x400000;
        break;
    default:
        break;
    }

    s32 hit_stat_kind = 0;
    // Weapon strikes: sound and possible disqualification.
    if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x100600) {
        hit_stat_kind = 2;
        if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x600) {
            native::wr_play_object_sound(static_cast<s32>(nm::view::WrestlerView(atk_addr).slot()), nm::view::WrestlerView(atk_addr).ladder(), 0);
        }
    }
    game::count_hit_stat_native(nm_arg<P<void>>(static_cast<s32>(atk_addr)), nm_arg<P<void>>(static_cast<s32>(vic_addr)), nm_arg<u32>(hit_stat_kind));
    nm::view::WrestlerView(atk_addr).flags_8e() = static_cast<u16>(nm::view::WrestlerView(atk_addr).flags_8e() & 0xFFBFu);
    if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x100600) {
        native::wr_call_weapon_disqualification(static_cast<s32>(atk_addr), static_cast<s32>(vic_addr));
    }

    const u16 vic_area = nm::view::WrestlerView(vic_addr).area_bits();
    // Victim at area bit 8, on a cage wall (0x400) or on the apron (2): dedicated reactions.
    if (vic_area & 8u) {
        native::wh_change_state_letting_go(static_cast<s32>(vic_addr), 0xB2);
        if (!(nm::view::WrestlerView(vic_addr).reversal_flags() & 0x61)) {
            nm::view::WrestlerView(vic_addr).state_counter() = static_cast<u16>(nm::view::WrestlerView(vic_addr).state_counter() | 1u);
        }
        if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x4418) {
            nm::view::WrestlerView(vic_addr).state_counter() = static_cast<u16>(nm::view::WrestlerView(vic_addr).state_counter() | 2u);
        }
        if ((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x200) && (nm::view::WrestlerView(atk_addr).state() == 0x27)) {
            nm::view::WrestlerView(vic_addr).state_counter() = static_cast<u16>(nm::view::WrestlerView(vic_addr).state_counter() | 2u);
        }
        return;
    }
    if (vic_area & 0x400u) {
        if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x800000) {
            nm::view::WrestlerView(atk_addr).cage_bits() = static_cast<u8>(nm::view::WrestlerView(atk_addr).cage_bits() | 2u);
        }
        return;
    }
    if (vic_area & 2u) {
        s32 rope_bit = 0;
        if (nm::view::WrestlerView(vic_addr).reversal_flags() & 1) {
            rope_bit = (native::core_chance_in_1000(0x2BC) != 0) ? 0x200 : 0x400;
        }
        if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0xE0) {
            rope_bit = (native::core_chance_in_1000(0x320) != 0) ? 0x200 : 0x400;
        }
        const s32 rf8 = nm::view::WrestlerView(vic_addr).reversal_flags();
        if (rf8 & 0x100306) {
            rope_bit = 0x400;
        }
        if (rf8 & 0x4418) {
            rope_bit = (nm::view::WrestlerView(atk_addr).area_bits() & 4u) ? 0x400 : 0x800;
        }
        if (rope_bit == 0) {
            rope_bit = 0x400;
        }
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | rope_bit;
        native::wh_change_state_letting_go(static_cast<s32>(vic_addr), 0x2D);
        return;
    }

    // Roll whether the strike has its full effect, then pick the reaction by strike type.
    if (!((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x140000) || (native::gam_roll_move_aftermath(static_cast<s32>(atk_addr), static_cast<s32>(atk_addr), static_cast<s32>(vic_addr), 0) == 0))) {
        return;
    }

    if (!(nm::view::WrestlerView(vic_addr).reversal_flags() & 0x100000)) {
        const u8 tf = static_cast<u8>(static_cast<u8>(nm::view::WrestlerView(vic_addr).timed_flag()) + 1u);
        nm::view::WrestlerView(vic_addr).timed_flag() = tf;
        if (static_cast<s32>(static_cast<s8>(tf)) >= 5) {
            nm::view::WrestlerView(vic_addr).timed_flag() = 4u;
        }
    }
    native::eng_tick_e3_timer(static_cast<s32>(vic_addr), 0);

    if ((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x20010) == 0x20010) {
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x10020;
    }
    if ((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x10010) == 0x10) {
        const s32 hf = nm::view::WrestlerView(vic_addr).hit_flags();
        if (!(hf & 0x20)) {
            nm::view::WrestlerView(vic_addr).hit_flags() = hf | 0x80;
        }
    }
    if ((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x44000) == 0x44000) {
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 2;
    }
    if ((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x10008) == 8) {
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x80;
    }
    if ((nm::view::WrestlerView(vic_addr).reversal_flags() & 2) && (nm::view::WrestlerView(vic_addr).unknown_337() != 0)) {
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x8000;
    }
    if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x8000) {
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x40;
        if (native::core_chance_in_1000(0x1F4) != 0) {
            nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x10000;
        }
    }
    if ((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x70400) == 0x400) {
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x100;
    }

    s32 rf10 = nm::view::WrestlerView(vic_addr).reversal_flags();
    if (rf10 & 0x1000) {
        if (rf10 & 0x20000) {
            nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x10;
        } else {
            nm::view::WrestlerView(vic_addr).reversal_flags() = (rf10 & ~0x1000) | 1;
        }
        rf10 = nm::view::WrestlerView(vic_addr).reversal_flags();
    }
    if (rf10 & 0x2000) {
        if (rf10 & 0x40000) {
            nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 1;
        } else {
            nm::view::WrestlerView(vic_addr).reversal_flags() = (rf10 & ~0x2000) | 1;
        }
    }

    const s32 rf3 = nm::view::WrestlerView(vic_addr).reversal_flags();
    if (rf3 & 0x80000) {
        if (rf3 & 0x20) {
            nm::view::WrestlerView(vic_addr).reversal_flags() = rf3 & static_cast<s32>(0xFFF7FFFFu);
        } else if (!(rf3 & 1) || (native::gla_roll_chance_by_kind(static_cast<s32>(vic_addr), 0, 0x12) != 0)) {
            native::wh_change_state(static_cast<s32>(vic_addr), 0x70);
            nm::view::WrestlerView(vic_addr).state_counter() = static_cast<u16>(nm::view::WrestlerView(vic_addr).state_counter() | 1u);
            return;
        } else {
            native::wh_change_state(static_cast<s32>(vic_addr), 0x17);
            nm::view::WrestlerView(vic_addr).phase() = 6;
            return;
        }
    }

    const s32 hf2 = nm::view::WrestlerView(vic_addr).hit_flags();
    s32 next_state = 0x35;
    if (hf2 & 0x10000) {
        native::wh_change_state_letting_go(static_cast<s32>(vic_addr), next_state);
        return;
    }
    if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x20000) {
        const s32 rf4 = nm::view::WrestlerView(vic_addr).reversal_flags();
        nm::view::WrestlerView(vic_addr).hit_flags() = (rf4 & 0x20) ? (hf2 | 0xC) : (hf2 | 4);
    }
    if (nm::view::WrestlerView(vic_addr).reversal_flags() & 0x40000) {
        const s32 hf3 = nm::view::WrestlerView(vic_addr).hit_flags();
        if (!(hf3 & 1)) {
            nm::view::WrestlerView(vic_addr).hit_flags() = hf3 | 2;
        }
    }

    const s32 rf5 = nm::view::WrestlerView(vic_addr).reversal_flags();
    if ((rf5 & 0x400000) && (*P<u16>(static_cast<u32>(nm::view::WrestlerView(vic_addr).pull_wall()) + off::WallRecord::kFlags) & 4u)) {
        const s32 bit = (rf5 & 1) ? 0x2000 : 0x4000;
        nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | bit;
        nm::view::WrestlerView(vic_addr).phase() = 4;
        return;
    }

    const s32 hf4 = nm::view::WrestlerView(vic_addr).hit_flags();
    // Default: weighted choice between stagger, knock-down and similar outcomes by remaining stamina.
    if (hf4 & 0x81F7) {
        next_state = 0x2D;
    } else {
        const s32 rf6 = nm::view::WrestlerView(vic_addr).reversal_flags();
        if (rf6 & 0x4418) {
            if ((rf6 & 0x100) && (nm::view::WrestlerView(vic_addr).thrown_hit_height() == 4)) {
                nm::view::WrestlerView(vic_addr).hit_flags() = hf4 | 0x40000;
            } else {
                nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x20000;
            }
            next_state = 0x2D;
        } else if (nm::view::WrestlerView(vic_addr).thrown_hit_height() == 4) {
            nm::view::WrestlerView(vic_addr).hit_flags() = hf4 | 0x40000;
            next_state = 0x2D;
        } else if (rf6 & 0x01000000) {
            if (nm::view::WrestlerView(atk_addr).meter_flags() & 4u) {
                if (native::core_chance_in_1000(0x12C) != 0) {
                    nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x40000;
                    next_state = 0x2D;
                } else if (native::core_chance_in_1000(0x352) != 0) {
                    next_state = 0x35;
                    nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x10000;
                } else {
                    nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x20000;
                    next_state = 0x2D;
                }
            } else if (native::core_chance_in_1000(0x320) != 0) {
                nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x40000;
                next_state = 0x2D;
            } else {
                next_state = 0x35;
                nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x10000;
            }
        } else {
            const s32 stamina = native::wh_effective_stamina(static_cast<s32>(vic_addr));
            s32 i = 0;
            u32 lim_at = nm::addr::strike_outcome_stamina_limits;
            while (i < 4 && stamina < *P<s16>(lim_at)) {
                i += 1;
                lim_at += 2u;
            }
            const s32 rf7 = nm::view::WrestlerView(vic_addr).reversal_flags();
            u32 table_at;
            if (rf7 & 0x40) {
                table_at = nm::addr::strike_outcome_weights_flag_40 + static_cast<u32>(i * 4);
            } else if (nm::view::WrestlerView(vic_addr).flags_80() & 0x20u) {
                if (rf7 & 0x100202) {
                    table_at = nm::addr::strike_outcome_weights_f80_b100202 + static_cast<u32>(i * 4);
                } else if (rf7 & 4) {
                    table_at = nm::addr::strike_outcome_weights_f80_b2;
                } else if (rf7 & 1) {
                    table_at = nm::addr::strike_outcome_weights_f80_b0 + static_cast<u32>(i * 4);
                } else {
                    table_at = nm::addr::strike_outcome_weights_f80_plain;
                }
            } else {
                const s32 vst = nm::view::WrestlerView(vic_addr).state();
                if (vst == 0x33) {
                    if (rf7 & 0x100202) {
                        table_at = nm::addr::strike_outcome_weights_state_51_b100202 + static_cast<u32>(i * 4);
                    } else if (rf7 & 4) {
                        table_at = nm::addr::strike_outcome_weights_state_51_b2;
                    } else if (rf7 & 1) {
                        table_at = nm::addr::strike_outcome_weights_state_51_b0 + static_cast<u32>(i * 4);
                    } else {
                        table_at = nm::addr::strike_outcome_weights_state_51_plain;
                    }
                } else if (vst == 0x32) {
                    if (rf7 & 0x100202) {
                        table_at = nm::addr::strike_outcome_weights_state_50_b100202 + static_cast<u32>(i * 4);
                    } else if (rf7 & 4) {
                        table_at = nm::addr::strike_outcome_weights_state_50_b2;
                    } else if (rf7 & 1) {
                        table_at = nm::addr::strike_outcome_weights_state_50_b0 + static_cast<u32>(i * 6);
                    } else {
                        table_at = nm::addr::strike_outcome_weights_state_50_plain;
                    }
                } else if (rf7 & 0x100202) {
                    table_at = nm::addr::strike_outcome_weights_std_b100202 + static_cast<u32>(i * 4);
                } else if (rf7 & 4) {
                    table_at = nm::addr::strike_outcome_weights_std_b2;
                } else if (rf7 & 1) {
                    table_at = nm::addr::strike_outcome_weights_std_b0 + static_cast<u32>(i * 4) + static_cast<u32>(static_cast<s32>(nm::view::WrestlerView(vic_addr).timed_flag()) * 0x10);
                } else {
                    table_at = nm::addr::strike_outcome_weights_std_plain;
                }
            }

            s32 roll = native::math_random_0_to_999();
            s32 j = 0;
            u32 w_at = table_at;
            while (j < 4) {
                const s32 weight = *P<s16>(w_at);
                if (weight < roll) {
                    roll -= weight;
                    j += 1;
                    w_at += 2u;
                } else {
                    break;
                }
            }

            const s32 outcome = j + (((nm::view::WrestlerView(vic_addr).reversal_flags() & 0x100306) != 0) ? 1 : 0);
            if (outcome == 1) {
                next_state = 0x35;
                nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x10000;
            } else if (outcome == 2) {
                nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x20000;
                next_state = 0x2D;
            } else if (outcome == 0) {
                nm::view::WrestlerView(vic_addr).hit_flags() = nm::view::WrestlerView(vic_addr).hit_flags() | 0x40000;
                next_state = 0x2D;
            } else {
                next_state = 0x2D;
            }
        }
    }
    // Enter the chosen state, letting go of anyone held.
    native::wh_change_state_letting_go(static_cast<s32>(vic_addr), next_state);
}

// func_801352A4 (game_boy_page_run)
// Per-frame handler for the Game Boy (Transfer Pak) page: runs the sub-steps and dialog,
// animates the money and item counters after a transfer, moves the cursor between the three
// rows, cycles the imported wrestler preview, and performs the transfer, import or exit.
void glb_game_boy_page_run(s32 editor) {
    u8 fmt_buf[0x40];

    const u32 ed = static_cast<u32>(editor);
    const s32 pak_page_step = nm::pak_page_step();

    // Page sub-steps (build menu, hide frame, close, back) have their own handlers.
    if (pak_page_step == 2) {
        native::cfg_build_controller_pak_menu(editor);
        return;
    }
    if (pak_page_step < 3) {
        if (pak_page_step == 1) {
            native::gta_pak_page_hide_frame(editor);
            return;
        }
    } else if (pak_page_step == 3) {
        native::agm_close_pak_page(editor);
        return;
    } else {
        if (pak_page_step == 4) {
            native::tfs_pak_page_back(editor);
            return;
        }
    }

    if (native::gam_run_page_dialog(editor) == 1) {
        return;
    }

    const s8 count_step = nm::gb_transfer_count_step();
    // Counting animation after a transfer: money first, then the item and medal counts.
    if (count_step == 1) {
        const s32 shown_amt = nm::gb_shown_amount();
        const s32 target_amt = nm::gb_amount_target();
        if (shown_amt == target_amt) {
            nm::gb_transfer_count_step() = 2;
        } else {
            const s32 step_a = native::gta_signed_count_step(target_amt - shown_amt);
            const s32 money_val = nm::view::EditorStateView(ed).money();
            const s32 shown_money = nm::gb_shown_money();
            nm::gb_shown_amount() = nm::gb_shown_amount() + step_a;
            const s32 step_m = native::gta_signed_count_step(money_val - shown_money);
            nm::gb_shown_money() = nm::gb_shown_money() + step_m;
            native::menu_play_sound_panned(0x404, 0x80);

            native::rom_format_money_host(nm::gb_shown_amount(), fmt_buf);
            native::gla_make_text_and_picture_widget_host(1, 7, 0x5E, 0xB2, 0xC, 0xA, fmt_buf, 5, -0x14, 0, 0x60, 0xE, 0x4A10, 0x4A0F, -1, -1);

            native::rom_format_money_host(nm::gb_shown_money(), fmt_buf);
            native::gla_make_text_and_picture_widget_host(1, 0x13, 0x10A, 0xB2, 0xC, 0xA, fmt_buf, 5, -0x14, 0, 0x60, 0xE, 0x4A10, 0x4A0F, -1, -1);

            native::gwm_menu_widget_command(1, 7, 0, 0x8005, -0xC8, 0);
            native::gwm_menu_widget_command(1, 0x13, 0, 0x8005, -0xC8, 0);
        }
        return;
    }

    if (count_step == 2) {
        const s32 shown_cnt = nm::gb_shown_count();
        const s32 xfer_cnt = nm::gb_transfer_count();
        if (shown_cnt == xfer_cnt) {
            nm::gb_transfer_count_step() = 0;
        } else {
            const s32 step_c = native::gta_signed_count_step(static_cast<s32>(xfer_cnt - shown_cnt));
            const s32 shown_med = nm::gb_shown_medals();
            nm::gb_shown_count() = static_cast<s8>(static_cast<u8>(nm::gb_shown_count()) + static_cast<u32>(step_c));
            const s32 ed_med = nm::view::EditorStateView(ed).mall_discount();
            const s32 step_med = native::gta_signed_count_step(ed_med - shown_med);
            nm::gb_shown_medals() = static_cast<s8>(static_cast<u8>(nm::gb_shown_medals()) + static_cast<u32>(step_med));
            native::menu_play_sound_panned(0x404, 0x80);

            const s32 sc2 = nm::gb_shown_count();
            native::eng_format_string_host(fmt_buf, sizeof(fmt_buf), static_cast<s32>(kAddrTextXPctD2), sc2, 0);
            native::gwm_make_text_widget_host(1, 0xA, 0x5A, 0xC5, 0xC, 0x10, fmt_buf, 5, -1, -1);

            const s32 sm2 = nm::gb_shown_medals();
            native::eng_format_string_host(fmt_buf, sizeof(fmt_buf), static_cast<s32>(kAddrTextXPctD2), sm2, 0);
            native::gwm_make_text_widget_host(1, 0x16, 0x106, 0xC5, 0xC, 0x10, fmt_buf, 5, -1, -1);

            native::gwm_menu_widget_command(1, 0xA, 0, 0x8005, 0, 0);
            native::gwm_menu_widget_command(1, 0x16, 0, 0x8005, 0, 0);
        }
        return;
    }

    const u32 page_ptr = static_cast<u32>(nm::view::EditorStateView(ed).page());
    const s32 old_cursor = nm::view::EditorPageView(page_ptr).cursor();
    // D-pad up/down moves between the rows; row 2 shows the Game Boy wrestler preview.
    if (nm::view::EditorStateView(ed).repeating() & 0x400u) {
        const s32 next = old_cursor + 1;
        nm::view::EditorPageView(page_ptr).cursor() = next;
        if (next >= 3) {
            nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor() = 0;
        }
    }
    if (nm::view::EditorStateView(ed).repeating() & 0x800u) {
        const u32 p3 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        const s32 prev = nm::view::EditorPageView(p3).cursor() - 1;
        nm::view::EditorPageView(p3).cursor() = prev;
        if (prev < 0) {
            nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor() = 2;
        }
    }

    const s32 cur_cursor = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
    if (cur_cursor != old_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        native::gwm_menu_widget_command(1, old_cursor + 0x19, 8, -0x808081, 0, 0);

        const u32 p2 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        const s32 p2_val = nm::view::EditorPageView(p2).cursor();
        native::gwm_menu_widget_command(1, p2_val + 0x19, 8, -1, 0, 0);

        if (old_cursor == 2) {
            const s32 ids[10] = {5, 6, 7, 8, 9, 0x11, 0x12, 0x13, 0x14, 0x15};
            const s32 a4s[10] = {0, 0, -0xC8, -0x12C, 0, 0, 0, -0xC8, -0x12C, 0};
            const s32 a5s[10] = {1, 1, 0, 0, 3, 1, 1, 0, 0, 3};
            for (int k = 0; k < 10; ++k) {
                native::gwm_menu_widget_command(1, ids[k], 0, 5, a4s[k], a5s[k]);
            }
            nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
            nm::view::EditorStateView(ed).actor_flags_4c8() = 0x80;
            native::gea_show_gb_superstar(editor, 0, 0xFF, 0);
        }

        const s32 p3_val = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
        if (p3_val == 2) {
            const s32 ids[10] = {5, 6, 7, 8, 9, 0x11, 0x12, 0x13, 0x14, 0x15};
            const s32 a5s[10] = {1, 1, 3, 3, 3, 1, 1, 3, 3, 3};
            for (int k = 0; k < 10; ++k) {
                native::gwm_menu_widget_command(1, ids[k], 0, 0x80, 0, a5s[k]);
            }
            const s32 save_ptr = nm::gb_page_save_pointer();
            nm::gb_superstar_index() = 0u;
            nm::gb_page_superstar_shown() = static_cast<u8>(native::gea_show_gb_superstar(editor, save_ptr, 0, 1));
        }
    }

    const u16 pressed = nm::view::EditorStateView(ed).pressed();
    // L / R step through the wrestlers stored on the cartridge.
    if (pressed & 0x20u) {
        const s32 pv = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
        if (pv == 2) {
            const s32 next_idx = static_cast<s32>(nm::gb_superstar_index()) - 1;
            nm::gb_superstar_index() = static_cast<u8>(next_idx);
            if (next_idx & 0x80) {
                nm::gb_superstar_index() = 6u;
            }
            const s32 save_ptr = nm::gb_page_save_pointer();
            const u32 idx_u = nm::gb_superstar_index();
            nm::gb_page_superstar_shown() = static_cast<u8>(native::gea_show_gb_superstar(editor, save_ptr, static_cast<s32>(idx_u), 0));
        }
        return;
    }

    if (pressed & 0x10u) {
        const s32 pv = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
        if (pv == 2) {
            const s32 next_idx = static_cast<s32>(nm::gb_superstar_index()) + 1;
            nm::gb_superstar_index() = static_cast<u8>(next_idx);
            const s32 below7 = (static_cast<s32>(static_cast<s8>(next_idx)) < 7) ? 1 : 0;
            if (below7 == 0) {
                nm::gb_superstar_index() = 0u;
            }
            const s32 save_ptr = nm::gb_page_save_pointer();
            const u32 idx_u = nm::gb_superstar_index();
            nm::gb_page_superstar_shown() = static_cast<u8>(native::gea_show_gb_superstar(editor, save_ptr, static_cast<s32>(idx_u), 0));
        }
        return;
    }

    // A: transfer the earnings (row 1), import the shown wrestler (row 2) or leave (row 0).
    if (pressed & 0x8000u) {
        const s32 pv = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
        const s32 below2 = (pv < 2) ? 1 : 0;
        if (pv == 1) {
            native::menu_play_sound_panned(0x402, 0x80);
            const s32 gb_err = native::hfs_read_gb_save();
            if (gb_err != 0) {
                native::glc2_show_page_dialog(gb_err, 1);
                return;
            }
            const s32 save_ptr = nm::gb_page_save_pointer();
            nm::gb_shown_amount() = 0;
            s32 ptr_i = save_ptr;
            for (s32 i = 0; i < 4; ++i) {
                const s32 b = *P<u8>(static_cast<u32>(ptr_i) + 0x30u);
                nm::gb_shown_amount() = nm::gb_shown_amount() | (b << ((i * 8) & 31));
                ptr_i = save_ptr + (i + 1);
                if (i + 1 < 4) {
                }
            }
            const s32 save_ptr3 = nm::gb_page_save_pointer();
            const s8 xfer_cnt = nm::gb_transfer_count();
            const u8 raw20 = *P<u8>(static_cast<u32>(save_ptr3) + 0x20u);
            nm::gb_shown_count() = static_cast<s8>(raw20);
            const s32 raw20_s = static_cast<s32>(static_cast<s8>(raw20));
            if (raw20_s != static_cast<s32>(xfer_cnt)) {
                native::glc2_show_page_dialog(7, 2);
                return;
            }
            const s32 amt_tgt = nm::gb_amount_target();
            const s32 money_val = nm::view::EditorStateView(ed).money();
            nm::gb_shown_count() = xfer_cnt;
            nm::gb_shown_amount() = amt_tgt;
            nm::gb_shown_money() = money_val;
            const u8 ed_med_u = static_cast<u8>(nm::view::EditorStateView(ed).mall_discount());
            const s32 sum_money = amt_tgt + money_val;
            nm::gb_shown_medals() = static_cast<s8>(ed_med_u);
            if (sum_money <= 0x05F5E0F5) {
                nm::view::EditorStateView(ed).money() = sum_money;
                nm::gb_amount_target() = 0;
            } else {
                nm::gb_amount_target() = static_cast<s32>(static_cast<u32>(sum_money) + 0xFA0A1F0Au);
                nm::view::EditorStateView(ed).money() = 0x05F5E0F6;
            }
            const s32 tc3 = nm::gb_transfer_count();
            const s32 em3 = nm::view::EditorStateView(ed).mall_discount();
            if ((tc3 + em3) < 5) {
                nm::view::EditorStateView(ed).mall_discount() = static_cast<s8>(em3 + tc3);
                nm::gb_transfer_count() = 0;
            } else {
                nm::gb_transfer_count() = static_cast<s8>((em3 + tc3) - 5);
                nm::view::EditorStateView(ed).mall_discount() = 5;
            }

            const bool same_amt = (nm::gb_shown_amount() == nm::gb_amount_target());
            const bool same_cnt = (nm::gb_shown_count() == nm::gb_transfer_count());
            if (same_amt) {
            }
            if (!same_amt || !same_cnt) {
                nm::gb_transfer_count_step() = 1;
                for (s32 j = 0; j < 4; ++j) {
                    const u32 dst = static_cast<u32>(nm::gb_page_save_pointer() + j);
                    nm::view::GbPakHeaderView(dst).byte_30() = static_cast<s8>(nm::gb_amount_target() >> ((j * 4) & 31));
                }
                const u32 sp4 = static_cast<u32>(nm::gb_page_save_pointer());
                const u8 tc4 = static_cast<u8>(nm::gb_transfer_count());
                nm::view::GbPakHeaderView(sp4).byte_20() = tc4;
                const s32 wr_err = native::save_write_gb_flags();
                native::sh_empty_801388D0();
                native::glc2_show_page_dialog(wr_err, 1);
                if (wr_err == 0) {
                    nm::money() = nm::view::EditorStateView(ed).money();
                    const u8 med4 = static_cast<u8>(nm::view::EditorStateView(ed).mall_discount());
                    nm::mall_discount_level() = med4;
                    native::gta_store_money_in_save();
                }
            }
        } else if (below2 == 0) {
            if (pv == 2) {
                const u8 shown = nm::gb_page_superstar_shown();
                if (shown != 0u) {
                    native::menu_play_sound_panned(0x402, 0x80);
                    const s32 in_story = native::save_story_uses_special_superstar() & 0xFF;
                    if (in_story != 0) {
                        native::glc2_show_page_dialog(3, 2);
                        return;
                    }
                    const s32 idx_s = static_cast<s8>(nm::gb_superstar_index());
                    const s32 save_p = nm::gb_page_save_pointer();
                    const s32 off = (idx_s << 7) + 0x40;
                    native::rom_import_gb_superstar_as_c00(P<void>(save_p + off + 0x80), static_cast<s32>(static_cast<s8>(idx_s + 1)), editor);
                    const s32 save_p2 = nm::gb_page_save_pointer();
                    const u32 idx_u = nm::gb_superstar_index();
                    nm::gb_page_superstar_shown() = static_cast<u8>(native::gea_show_gb_superstar(editor, save_p2, static_cast<s32>(idx_u), 1));
                }
            }
        } else if (pv == 0) {
            native::menu_play_sound_panned(0x402, 0x80);
            nm::pak_page_step() = 3;
        }
        return;
    }

    const s32 b_btn = pressed & 0x4000u;
    // B leaves the page.
    if (b_btn != 0) {
        nm::gb_page_superstar_shown() = 0u;
        native::menu_play_sound_panned(0x403, 0x80);
        nm::pak_page_step() = 3;
    }
}

// func_8010C450 (appearance_page_run)
// Per-frame handler for the appearance page of the wrestler editor: exit/reset questions,
// cursor movement across the body-part grid with its highlight and streaks, preview flags
// for the last two rows, page flips with L/R, opening the part edit page, backing out, and
// the pointer line from the list to the body part on the model.
void glb_appearance_page_run(s32 editor) {
    const u32 ed = static_cast<u32>(editor);

    const s32 mode = nm::reset_choice();
    s32 streak_dir = 0;
    const s32 q_res = native::gla_run_editor_question(mode, editor) & 0xFF;
    if (q_res != 0) {
        return;
    }

    const u16 pressed = nm::view::EditorStateView(ed).pressed();
    nm::reset_choice() = 0u;
    // START raises the exit question; C-up raises question 6 for a roster wrestler.
    if (pressed & 0x1000u) {
        if (nm::view::EditorStateView(ed).edit_kind() != 7) {
            native::menu_play_sound_panned(0x402, 0x80);
            nm::reset_choice() = 1u;
            return;
        }
    }

    const u8 roster_flag = nm::editor_roster_superstar();
    if (roster_flag != 0u) {
        const u32 p3 = nm::view::EditorStateView(ed).pressed();
        const s32 bit3 = static_cast<s32>(p3 & 8u);
        if (bit3 != 0) {
            native::menu_play_sound_panned(0x402, 0x80);
            nm::reset_choice() = 6u;
            return;
        }
    }

    const u32 page_ptr = static_cast<u32>(nm::view::EditorStateView(ed).page());
    const s32 old_cursor = nm::view::EditorPageView(page_ptr).cursor();

    // D-pad left/right/down/up move the cursor through the grid with its special-case jumps.
    if (nm::view::EditorStateView(ed).repeating() & 0x200u) {
        s32 next_cur;
        if (old_cursor == 0xD && nm::appearance_body_option_kind() == 2) {
            next_cur = 5;
        } else {
            if (old_cursor == 0xD) {
            }
            const s32 c2 = nm::view::EditorPageView(page_ptr).cursor();
            if (static_cast<u32>(c2 - 7) < 2u) {
                next_cur = c2 - 0xA;
            } else if (static_cast<u32>(c2 - 0xF) < 2u) {
                next_cur = c2 - 8;
            } else {
                next_cur = c2 - 9;
            }
        }
        nm::view::EditorPageView(page_ptr).cursor() = next_cur;
        const u32 p2 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        const s32 c3 = nm::view::EditorPageView(p2).cursor();
        streak_dir = 3;
        if (c3 < 0) {
            nm::view::EditorPageView(p2).cursor() = c3 + 0x12;
        }
    }

    if (nm::view::EditorStateView(ed).repeating() & 0x100u) {
        const u32 p3 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 c = nm::view::EditorPageView(p3).cursor();
        s32 next_cur;
        if (c == 0xD && nm::appearance_body_option_kind() == 2) {
            next_cur = 0x17;
        } else {
            if (c == 0xD) {
                c = nm::view::EditorPageView(p3).cursor();
            }
            if (static_cast<u32>(c - 7) < 2u) {
                next_cur = c + 8;
            } else if (static_cast<u32>(c - 0xF) < 2u) {
                next_cur = c + 0xA;
            } else {
                next_cur = c + 9;
            }
        }
        nm::view::EditorPageView(p3).cursor() = next_cur;
        const u32 p4 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        const s32 c4 = nm::view::EditorPageView(p4).cursor();
        streak_dir = 1;
        if (c4 >= 0x11) {
            nm::view::EditorPageView(p4).cursor() = c4 - 0x12;
        }
    }

    if (nm::view::EditorStateView(ed).repeating() & 0x400u) {
        const u32 p5 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        nm::view::EditorPageView(p5).cursor() = nm::view::EditorPageView(p5).cursor() + 1;
        const u32 p6 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        if (nm::view::EditorPageView(p6).cursor() == 4 && nm::appearance_body_option_kind() == 2) {
            nm::view::EditorPageView(p6).cursor() = 5;
        }
        const u32 p7 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        if (nm::view::EditorPageView(p7).cursor() == 9) {
            nm::view::EditorPageView(p7).cursor() = 0;
        }
        const u32 p8 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        if (nm::view::EditorPageView(p8).cursor() == 0x11) {
            nm::view::EditorPageView(p8).cursor() = 9;
        }
        streak_dir = 2;
    }

    if (nm::view::EditorStateView(ed).repeating() & 0x800u) {
        const u32 p9 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        nm::view::EditorPageView(p9).cursor() = nm::view::EditorPageView(p9).cursor() - 1;
        const u32 p10 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        if (nm::view::EditorPageView(p10).cursor() == 4 && nm::appearance_body_option_kind() == 2) {
            nm::view::EditorPageView(p10).cursor() = 3;
        }
        const u32 p11 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        if (nm::view::EditorPageView(p11).cursor() == 8) {
            nm::view::EditorPageView(p11).cursor() = 0x10;
        }
        const u32 p12 = static_cast<u32>(nm::view::EditorStateView(ed).page());
        if (nm::view::EditorPageView(p12).cursor() == -1) {
            nm::view::EditorPageView(p12).cursor() = 8;
        }
        streak_dir = 0;
    }

    const s32 cur_cursor = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
    // Cursor moved: sound, highlight glide and the four streaks.
    if (cur_cursor != old_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        const s32 c14 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
        f32 glide_x;
        s32 row_idx;
        if (c14 < 9) {
            glide_x = 70.0f;
            row_idx = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
        } else if (c14 < 0xF) {
            glide_x = 250.0f;
            row_idx = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor() - 9;
        } else {
            glide_x = 250.0f;
            row_idx = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor() - 8;
        }
        const s32 y_int = (row_idx * 10) + 0x69;
        const f32 glide_y = static_cast<f32>(y_int);
        native::gwm_widget_glide_to(0, 0xA, 2, glide_x, glide_y, 0);

        const s32 sx = LIFT_TRUNC_W_S(glide_x);
        const s32 sy = LIFT_TRUNC_W_S(glide_y);
        native::gcf_spawn_page_streak(sx, sy - 6, 0, streak_dir);
        native::gcf_spawn_page_streak(sx, sy + 5, 0, streak_dir);
        native::gcf_spawn_page_streak(sx - 0x24, sy, 1, streak_dir);
        native::gcf_spawn_page_streak(sx + 0x23, sy, 1, streak_dir);

        nm::appearance_marker_stale() = 1u;
    }

    const s32 c15 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
    if (c15 == 0xF) {
        nm::editor_preview_flags() = 1;
    } else if (c15 == 0x10) {
        nm::editor_preview_flags() = 3;
    } else {
        nm::editor_preview_flags() = 0;
    }

    const u16 rep5 = nm::view::EditorStateView(ed).repeating();
    const s32 rep_b4 = rep5 & 0x10u;
    // R / L flip to the neighbouring editor pages.
    if (rep_b4 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        const s32 next_page = editor + 0x98;
        nm::view::EditorStateView(ed).page() = next_page;
        nm::editor_preview_flags() = 0;
        return;
    }

    const s32 rep_b5 = rep5 & 0x20u;
    if (rep_b5 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        const s32 next_page = editor + 0x70;
        nm::view::EditorStateView(ed).page() = next_page;
        nm::editor_preview_flags() = 0;
        return;
    }

    const u16 pressed2 = nm::view::EditorStateView(ed).pressed();
    const s32 a_btn = pressed2 & 0x8000u;
    // A opens the part edit page for the selected part.
    if (a_btn != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        const s32 c16 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
        const u32 sub_page = ed + 0x14Cu;
        nm::view::EditorStateView(ed).page() = sub_page;
        const s32 new_pk = c16 + 4;
        nm::page_kind() = new_pk;
        if (sub_page != 0u) {
            const s32 pnum = nm::view::EditorStateView(ed).page_number();
            nm::view::EditorStateView(ed).page_return_150() = pnum;
        }
        native::qcs_fade_out_editor_side_widgets();
        return;
    }

    const s32 b_btn = pressed2 & 0x4000u;
    // B backs out (edit kind 7 fades the page, otherwise the exit question is raised).
    if (b_btn != 0) {
        native::menu_play_sound_panned(0x403, 0x80);
        if (nm::view::EditorStateView(ed).edit_kind() == 7) {
            for (s32 i = 0; i < 6; ++i) {
                native::gwm_menu_widget_command(0, i + 0x17, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, i + 0x1D, 0xF, 5, 0, 0);
            }
            native::gwm_menu_widget_command(0, 0x23, 0xF, 5, 0, 3);
            const s32 f_ids[4] = {0x2D, 0x2E, 0x36, 0x35};
            for (int k = 0; k < 4; ++k) {
                native::gwm_menu_widget_command(0, f_ids[k], 0xF, 5, 0, 0);
            }
            const s32 h_ids[5] = {0x2B, 0x33, 0x2F, 0x4C, 0x4A};
            for (int k = 0; k < 5; ++k) {
                native::gwm_menu_widget_command(0, h_ids[k], 0x12, 5, 0, 0);
            }
            const u32 p20 = static_cast<u32>(nm::view::EditorStateView(ed).page());
            nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
            const s32 back_pg = nm::view::EditorPageView(p20).back_page();
            nm::view::EditorStateView(ed).page() = back_pg;
        } else {
            nm::reset_choice() = 3u;
        }
        return;
    }

    const f32 stick_x = nm::view::EditorStateView(ed).stick_x();
    const u32 preview_actors = nm::view::EditorStateView(ed).actors();
    nm::view::SceneActorView(preview_actors).facing() = LIFT_TRUNC_W_S(static_cast<f32>(nm::view::SceneActorView(preview_actors).facing()) - (stick_x * 80.0f));
    // Pointer line: hidden while easing, otherwise redrawn to the selected bone's screen position.
    if (nm::view::EditorStateView(ed).stick_x() != 0.0f) {
        nm::appearance_marker_stale() = 1u;
    }

    const s32 c17 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
    nm::view::EditorStateView(ed).actor_draw_flags() = 4;
    const u32 next_screen_ptr = nm::view::EditorStateView(ed).next_screen_words();
    *P<s32>(next_screen_ptr) = *P<s32>(nm::addr::appearance_row_next_screen_words + static_cast<u32>(c17 * 0x14));

    const s32 c18 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
    const u32 cur_off = static_cast<u32>(c18 * 8);
    const s32 bone_id = *P<s32>(nm::addr::appearance_row_marker_bones + cur_off);
    bool hide_line = (bone_id == -1);
    if (!hide_line) {
        const s32 ease = nm::appearance_line_ease_frames();
        hide_line = (ease > 0);
    }

    if (hide_line) {
        native::gwm_menu_widget_command(1, 0x11, 0, 0x80, 0, 0);
        const s32 ease2 = nm::appearance_line_ease_frames();
        const s32 ease_dec = ease2 - 1;
        if (ease2 > 0) {
            nm::appearance_line_ease_frames() = ease_dec;
        }
    } else {
        const u8 stale = nm::appearance_marker_stale();
        if (stale != 0u) {
            const s32 alt = *P<s32>(nm::addr::appearance_row_marker_alternates + cur_off);
            native::pmc_bone_screen_position(bone_id, alt, static_cast<s32>(nm::addr::appearance_marker_screen_x), static_cast<s32>(nm::addr::appearance_marker_screen_y));
            nm::appearance_marker_stale() = 0u;
        }
        s32 path_pts[6];
        const s32 c19 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
        if (c19 < 9) {
            path_pts[0] = 0x64;
            const u32 p24 = static_cast<u32>(nm::view::EditorStateView(ed).page());
            const f32 my = nm::appearance_marker_screen_y();
            const s32 c20 = nm::view::EditorPageView(p24).cursor();
            path_pts[4] = LIFT_TRUNC_W_S(nm::appearance_marker_screen_x());
            path_pts[5] = LIFT_TRUNC_W_S(my);
            path_pts[1] = (c20 * 0xA) + 0x69;
        } else {
            const f32 mx = nm::appearance_marker_screen_x();
            const f32 my = nm::appearance_marker_screen_y();
            path_pts[4] = 0xDC;
            path_pts[0] = LIFT_TRUNC_W_S(mx);
            path_pts[1] = LIFT_TRUNC_W_S(my);
            const s32 cur_r = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(ed).page())).cursor();
            const s32 row = (c19 < 0xF) ? (cur_r - 9) : (cur_r - 8);
            path_pts[5] = (row * 0xA) + 0x69;
        }
        const s32 x_sum = path_pts[0] + path_pts[4];
        path_pts[2] = static_cast<s32>(x_sum + static_cast<s32>(static_cast<u32>(x_sum) >> 31)) >> 1;
        path_pts[3] = path_pts[1];
        const u32 line_cols[3] = {
            *P<u32>(nm::addr::appearance_marker_line_colours + 0u),
            *P<u32>(nm::addr::appearance_marker_line_colours + 4u),
            *P<u32>(nm::addr::appearance_marker_line_colours + 8u),
        };
        glb_make_path_widget_host(1, 0x11, 3, path_pts, line_cols, 1, -1, -1);
        native::gwm_menu_widget_command(1, 0x11, 0, 5, 0, 0);
    }
}

// func_8003D810 (printf_engine)
// The C library's printf core. Walks the format string, sending literal text straight to the
// output callback and, for each conversion, parsing flags, width, precision and size, having
// the field converted, then emitting padding, prefix, zeros, digits and suffix in order.
// Returns the number of characters written (the count kept in `state`), or stops early if the
// output callback fails.
s32 glb_printf_engine(recomp_context* ctx, s32 output, s32 state, s32 format, s32 arguments) {
    static_assert(nm::addr::fn_printf_put_char == 0x80036B28u);
    fmt::GuestVaList args(static_cast<u32>(arguments));
    if (static_cast<u32>(output) == nm::addr::fn_printf_put_char) {
        fmt::GuestBufferSink out(static_cast<u32>(state));
        return fmt::run(out, static_cast<u32>(format), args);
    }
    LiftFrame frame(ctx, 0x30);
    fmt::GuestCallbackSink out(ctx, static_cast<u32>(output), state, frame.at(0x10));
    return fmt::run(out, static_cast<u32>(format), args);
}

// func_80137364 (wrestler_state_73_held)
// State 73: the victim of a hold (pin or submission). Phase 0 starts the held animation and
// works out how long he stays down; phase 1 counts that time down as the player mashes,
// applies the hold's damage, checks for rope breaks and submission; phase 2 plays the ending
// and awards the fall or returns both wrestlers to normal states.
void glb_wrestler_state_73_held(P<void> step, s32 arg2, s32 arg3) {
    const u32 step_addr = step.a;
    const u32 his_addr = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
    const u32 tgt_addr = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
    const s32 slot = nm::view::WrestlerView(his_addr).slot();
    const s32 phase = nm::view::WrestlerView(his_addr).phase();
    const u32 slot_off = static_cast<u32>(slot * 4);

    auto advance_phase = [&]() {
        const s32 next_p = nm::view::WrestlerView(his_addr).phase() + 1;
        nm::view::WrestlerView(his_addr).phase() = next_p;
    };

    // Phase 1: in the hold.
    if (phase == 1) {
        const u16 f80 = nm::view::WrestlerView(his_addr).flags_80();
        nm::view::WrestlerView(his_addr).flags_80() = static_cast<u16>(f80 | 0x180u);
        const u32 mr = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
        const u16 f80_580 = static_cast<u16>(f80 | 0x580u);
        if (nm::view::MoveRecordView(mr).flags() & 8) {
            nm::view::WrestlerView(his_addr).flags_80() = f80_580;
        }

        native::core_count_down_timer_mashing(static_cast<s32>(his_addr), static_cast<s32>(nm::view::StepContextView(step_addr).controls_pressed()), arg3);
        if (nm::view::WrestlerView(his_addr).down_timer() < 0) {
            if (nm::view::StepContextView(step_addr).taunt_input() != 0) {
                nm::view::WrestlerView(his_addr).down_timer() = 0;
            }
            if (nm::view::WrestlerView(his_addr).down_timer() < 0) {
                const u16 tbf = nm::view::WrestlerView(tgt_addr).break_flags();
                if ((tbf & 0x1Fu) == 0u) {
                    nm::view::WrestlerView(tgt_addr).break_flags() = static_cast<u16>(tbf | 2u);
                }
            }
        }

        const s32 next_step_cnt = *P<s32>(nm::addr::held_damage_step_count + slot_off) + 1;
        *P<s32>(nm::addr::held_damage_step_count + slot_off) = next_step_cnt;
        const s32 below31 = (next_step_cnt < 0x1F) ? 1 : 0;
        if (below31 == 0) {
            native::wh_copy_move_to_other(static_cast<s32>(tgt_addr), static_cast<s32>(his_addr));
            native::cfg_apply_move_damage(static_cast<s32>(tgt_addr), static_cast<s32>(his_addr));
            *P<s32>(nm::addr::held_damage_step_count + slot_off) = 0;
            const u16 tbf2 = nm::view::WrestlerView(tgt_addr).break_flags();
            if (((tbf2 & 0x100u) == 0u) && ((tbf2 & 0x1Fu) == 0u)) {
                const u32 mr7 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
                if ((nm::view::MoveRecordView(mr7).flags() & 0x80) && (nm::view::WrestlerView(his_addr).spirit() < 0x5B)) {
                    const u32 part_idx = static_cast<u32>(static_cast<s32>(nm::view::MoveRecordView(mr7).byte_c()));
                    const f32 part_hp = nm::view::WrestlerView(his_addr).body_part_health_at(part_idx);
                    if (static_cast<f64>(part_hp) <= 0.0) {
                        const s32 mrules = nm::match_rules();
                        nm::view::WrestlerView(tgt_addr).break_flags() = static_cast<u16>(tbf2 | 8u);
                        if ((mrules & 0x10) && !(nm::match_flags() & 0x80000)) {
                            bool in_ring_ok = ((mrules & 0x4000) != 0);
                            if (!in_ring_ok) {
                                const u32 ab4 = nm::view::WrestlerView(his_addr).area_bits();
                                const s32 b0 = static_cast<s32>(ab4 & 1u);
                                in_ring_ok = (b0 != 0);
                            }
                            if (in_ring_ok) {
                                const u8 both_cf = static_cast<u8>(nm::view::WrestlerView(his_addr).control_flags() & nm::view::WrestlerView(tgt_addr).control_flags());
                                if (both_cf & 0x10u) {
                                    nm::view::WrestlerView(tgt_addr).break_flags() = static_cast<u16>(tbf2 | 0x408u);
                                }
                            }
                        }
                    }
                }
            }
        }

        const u32 mr8 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
        if (!(nm::view::MoveRecordView(mr8).flags() & 0x200000)) {
            if (nm::match_rules() & 2) {
                const s32 cp = nm::view::StepContextView(step_addr).controls_pressed() & 0xC03F;
                if (cp != 0) {
                    const s32 ch = nm::view::StepContextView(step_addr).controls_held();
                    native::gea_move_hold_pair_toward_ropes(static_cast<s32>(his_addr), static_cast<s32>(tgt_addr), ch);
                }
            }
        }

        const u32 mr9 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
        const s32 mf_b22 = nm::view::MoveRecordView(mr9).flags() & 0x400000;
        if (mf_b22 == 0) {
            const s32 apron_bits = native::ama_push_out_of_walls_with_partners(static_cast<s32>(his_addr), static_cast<s32>(tgt_addr), 0, 0);
            nm::view::WrestlerView(his_addr).apron_stick_bits() = static_cast<s16>(apron_bits);
            if (((nm::view::WrestlerView(tgt_addr).break_flags() & 0x1Fu) == 0u) && (nm::match_rules() & 2) && (nm::view::WrestlerView(his_addr).area_bits() & 1u)) {
                const u32 mr10 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
                const s32 mf_b8 = nm::view::MoveRecordView(mr10).flags() & 0x100;
                if (mf_b8 != 0) {
                    const f64 lim230 = nm::f64_230_8();
                    s32 bone_idx = 1;
                    u32 rec_off = 0x7Cu;
                    bool touched_rope = false;
                    while (bone_idx < 0x14) {
                        const u32 pt_base = static_cast<u32>(bone_idx - 1) * 3u;
                        const f32 v1 = nm::view::WrestlerView(his_addr).body_pt(pt_base);
                        const f32 m1 = native::misc_abs_float(v1);
                        if (lim230 < static_cast<f64>(m1)) {
                            touched_rope = true;
                            break;
                        }
                        const f32 v2 = nm::view::WrestlerView(his_addr).body_pt(pt_base + 2u);
                        const f32 m2 = native::misc_abs_float(v2);
                        if (lim230 < static_cast<f64>(m2)) {
                            touched_rope = true;
                            break;
                        }
                        const s32 off_x = static_cast<s32>(rec_off) + (nm::view::WrestlerView(his_addr).slot() * 0xB24);
                        const f32 v3 = *P<f32>(nm::addr::slot_bone_second_place_x + static_cast<u32>(off_x));
                        const f32 m3 = native::misc_abs_float(v3);
                        if (lim230 < static_cast<f64>(m3)) {
                            touched_rope = true;
                            break;
                        }
                        const s32 off_z = static_cast<s32>(rec_off) + (nm::view::WrestlerView(his_addr).slot() * 0xB24);
                        const f32 v4 = *P<f32>(nm::addr::slot_bone_second_place_z + static_cast<u32>(off_z));
                        const f32 m4 = native::misc_abs_float(v4);
                        if (lim230 < static_cast<f64>(m4)) {
                            touched_rope = true;
                            break;
                        }
                        rec_off += 0x7Cu;
                        bone_idx += 1;
                    }
                    if (touched_rope) {
                        if (nm::match_flags() & 0x80000) {
                            nm::view::WrestlerView(tgt_addr).break_flags() = static_cast<u16>(nm::view::WrestlerView(tgt_addr).break_flags() | 0x200u);
                        } else {
                            const u8 tcf = nm::view::WrestlerView(tgt_addr).control_flags();
                            nm::view::WrestlerView(tgt_addr).break_flags() = static_cast<u16>(nm::view::WrestlerView(tgt_addr).break_flags() | 4u);
                            const s32 both10 = static_cast<s32>((nm::view::WrestlerView(his_addr).control_flags() & tcf) & 0x10u);
                            if (both10 != 0) {
                                native::crowd_rope_break();
                            }
                        }
                    }
                }
            }
        }

        const u16 tbf6 = nm::view::WrestlerView(tgt_addr).break_flags();
        const s32 tbf_b5 = static_cast<s32>(tbf6 & 0x20u);
        if (tbf_b5 != 0) {
            if (!(nm::match_flags() & 0x80000)) {
                const u32 mr11 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
                if ((nm::view::MoveRecordView(mr11).flags() & 0x80) && ((tbf6 & 0xCu) == 0u)) {
                    const s32 both10 = static_cast<s32>((nm::view::WrestlerView(his_addr).control_flags() & nm::view::WrestlerView(tgt_addr).control_flags()) & 0x10u);
                    if (both10 != 0) {
                        native::util_empty_800E1510();
                    }
                }
            }
            const u16 tbf7 = nm::view::WrestlerView(tgt_addr).break_flags();
            const s32 bit3 = static_cast<s32>(tbf7 & 8u);
            const s32 slot_anim = (tbf7 & 0x10u) ? 7 : ((bit3 != 0) ? 5 : 3);
            const s32 anim = native::movex_anim(static_cast<s32>(tgt_addr), slot_anim);
            native::ama_start_animation(static_cast<s32>(his_addr), anim, 0);
            advance_phase();
        }
        return;
    }

    const s32 below2 = (phase < 2) ? 1 : 0;
    // Phase 2: the hold is ending.
    if (below2 == 0) {
        if (phase != 2) {
            return;
        }
        const u32 mr = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
        const s32 mf_b22 = nm::view::MoveRecordView(mr).flags() & 0x400000;
        bool do_push = (mf_b22 == 0);
        if (!do_push) {
            const s16 af = nm::view::WrestlerView(his_addr).anim_frame();
            const u32 b2f9 = nm::view::WrestlerView(his_addr).anim_byte_2f9();
            const s32 past = (static_cast<s32>(b2f9) < static_cast<s32>(af)) ? 1 : 0;
            do_push = (past != 0);
        }
        if (do_push) {
            native::ama_push_out_of_walls_with_partners(static_cast<s32>(his_addr), static_cast<s32>(tgt_addr), 0, 0);
        }

        const u16 bf = nm::view::WrestlerView(his_addr).break_flags();
        const s32 bf_b10 = static_cast<s32>(bf & 0x400u);
        if ((bf & 8u) && (bf_b10 != 0)) {
            if (nm::view::WrestlerView(his_addr).anim_frame() == static_cast<s32>(native::awa_animation_event_frame(static_cast<s32>(nm::view::WrestlerView(tgt_addr).anim_file()), 2))) {
                native::aud_play_menu_sound(1);
                const s32 mrules = nm::match_rules();
                nm::view::WrestlerView(his_addr).state_counter() = static_cast<u16>(nm::view::WrestlerView(his_addr).state_counter() | 1u);
                if (mrules & 0x80000) {
                    native::eng_award_fall(static_cast<s32>(his_addr), nm::view::WrestlerView(his_addr).target_slot());
                    const u32 mr2 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
                    const u32 part_idx = static_cast<u32>(static_cast<s32>(nm::view::MoveRecordView(mr2).byte_c()));
                    nm::view::WrestlerView(his_addr).body_part_health_at(part_idx) = 5.0f;
                } else {
                    nm::view::WrestlerView(his_addr).match_flags() = static_cast<u16>(nm::view::WrestlerView(his_addr).match_flags() | 0x20u);
                }
            }
            const s16 rem = nm::view::WrestlerView(his_addr).anim_frames_left();
            if (rem <= 0) {
                const s32 mf21 = static_cast<s32>(nm::view::WrestlerView(his_addr).match_flags() & 0x21u);
                if (mf21 == 0) {
                    const s32 sc0 = static_cast<s32>(nm::view::WrestlerView(his_addr).state_counter() & 1u);
                    if (sc0 == 0) {
                        native::aud_play_menu_sound(1);
                        const s32 mr19 = nm::match_rules() & 0x80000;
                        if (mr19 != 0) {
                            native::eng_award_fall(static_cast<s32>(his_addr), nm::view::WrestlerView(his_addr).target_slot());
                            const u32 mr3 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
                            const u32 part_idx = static_cast<u32>(static_cast<s32>(nm::view::MoveRecordView(mr3).byte_c()));
                            nm::view::WrestlerView(his_addr).body_part_health_at(part_idx) = 5.0f;
                        } else {
                            const s32 nmf = static_cast<s32>(nm::view::WrestlerView(his_addr).match_flags() | 0x20u);
                            nm::view::WrestlerView(his_addr).match_flags() = static_cast<u16>(nmf);
                        }
                    }
                }
            }
        }

        native::maf_break_backstage_object_at_impact(static_cast<s32>(his_addr));
        const s16 rem2 = nm::view::WrestlerView(his_addr).anim_frames_left();
        if (rem2 <= 0) {
            native::wrs_finish_animation_file(static_cast<s32>(his_addr));
            bool ko_fall = false;
            if (nm::match_rules() & 0x80000) {
                const s32 bf_w = nm::view::WrestlerView(his_addr).word_9c();
                const s32 masked = bf_w & 0x04080000;
                ko_fall = (masked == 0x04080000);
            }
            if (ko_fall) {
                const s32 nf = static_cast<s32>(nm::view::WrestlerView(his_addr).flags_8a() | 0x10u);
                nm::view::WrestlerView(his_addr).flags_8a() = static_cast<u16>(nf);
                native::wh_change_state(static_cast<s32>(his_addr), 0x30);
            } else {
                bool use_after = ((nm::view::WrestlerView(his_addr).area_bits() & 0x3C4u) != 0u);
                if (!use_after) {
                    const s32 mr12 = static_cast<s32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
                    const s32 w20 = *P<s32>(static_cast<u32>(mr12) + 0x20u);
                    const s32 b2 = w20 & 4;
                    use_after = (b2 != 0);
                }
                if (!use_after) {
                    const u32 mf5 = nm::view::WrestlerView(his_addr).match_flags();
                    const s32 b0 = static_cast<s32>(mf5 & 1u);
                    use_after = (b0 != 0);
                }
                if (!use_after) {
                    const u32 bf4 = nm::view::WrestlerView(his_addr).break_flags();
                    const s32 b3 = static_cast<s32>(bf4 & 8u);
                    use_after = (b3 != 0);
                }
                if (use_after) {
                    const s32 bf_w = nm::view::WrestlerView(his_addr).word_9c() & 0x04080000;
                    if (bf_w == 0x80000) {
                        const s32 nf8c = static_cast<s32>(nm::view::WrestlerView(his_addr).flags_8c() | 0x800u);
                        nm::view::WrestlerView(his_addr).flags_8c() = static_cast<u16>(nf8c);
                    }
                    native::gcf_state_after_animation(static_cast<s32>(his_addr));
                } else {
                    const s32 nf8a = static_cast<s32>(nm::view::WrestlerView(his_addr).flags_8a() | 0x10u);
                    nm::view::WrestlerView(his_addr).flags_8a() = static_cast<u16>(nf8a);
                    native::wh_change_state(static_cast<s32>(his_addr), 0x30);
                }
                const s32 mf_w = nm::view::WrestlerView(his_addr).word_94() & 0x30000;
                if (mf_w != 0x10000) {
                    native::gam_roll_move_aftermath(static_cast<s32>(tgt_addr), static_cast<s32>(tgt_addr), static_cast<s32>(his_addr), 2);
                }
            }
        }
        return;
    }

    // Phase 0: begin the hold.
    if (phase == 0) {
        const u16 f80 = nm::view::WrestlerView(his_addr).flags_80();
        nm::view::WrestlerView(his_addr).flags_80() = static_cast<u16>(f80 | 0x180u);
        const u32 mr4 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
        const u16 f80_580 = static_cast<u16>(f80 | 0x580u);
        if (nm::view::MoveRecordView(mr4).flags() & 8) {
            nm::view::WrestlerView(his_addr).flags_80() = f80_580;
        }
        const s32 anim = native::movex_anim(static_cast<s32>(tgt_addr), 1);
        native::ama_start_animation(static_cast<s32>(his_addr), anim, 1);
        *P<s32>(nm::addr::held_damage_step_count + slot_off) = 0;
        const s32 dt = native::gce_compute_down_time(P<void>(his_addr), P<void>(tgt_addr), 3u, 0);
        nm::view::WrestlerView(his_addr).down_timer() = static_cast<s16>(dt);
        native::gcf_track_mash_presses(P<void>(his_addr), 0, 0, 0);

        const s32 mf19 = nm::match_flags() & 0x80000;
        if (mf19 == 0) {
            const u32 mr5 = static_cast<u32>(P<void>(nm::view::WrestlerView(tgt_addr).move_record()).a);
            const s32 mf_b7 = nm::view::MoveRecordView(mr5).flags() & 0x80;
            if (mf_b7 != 0) {
                const s32 mr3 = nm::match_rules();
                const s32 mr14 = mr3 & 0x4000;
                bool ok = (mr14 != 0);
                if (!ok) {
                    const u32 ab3 = nm::view::WrestlerView(his_addr).area_bits();
                    const s32 b0 = static_cast<s32>(ab3 & 1u);
                    ok = (b0 != 0);
                }
                if (ok) {
                    const s32 both10 = static_cast<s32>((nm::view::WrestlerView(his_addr).control_flags() & nm::view::WrestlerView(tgt_addr).control_flags()) & 0x10u);
                    if (both10 != 0) {
                        native::ui_set_hud_count(4, 0);
                    }
                }
            }
        }
        advance_phase();
    }
}

// func_8011A580 (wrestler_state_11_whipper)
// State 11: the attacker's side of an Irish whip. Eight phases covering the choice of whip
// direction and animation, turning with the opponent, the release, special variants (corner,
// wall, reversal by the opponent) and the recovery.
void glb_wrestler_state_11_whipper(P<void> step_context) {
    const u32 step_addr = step_context.a;

    const u32 his0 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
    const u32 phase = static_cast<u32>(nm::view::WrestlerView(his0).phase());
    const s32 phase_x4 = static_cast<s32>(phase * 4u);
    if (phase >= 8u) {
        return;
    }

    auto push_carrying = [&]() {
        const u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        if (!(nm::view::WrestlerView(w).grab_flags() & 0x100)) {
            const s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 t2 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            native::core_push_out_of_walls_carrying(static_cast<s32>(w2), static_cast<s32>(t2), 0, 0x3F800000, 2);
        }
    };

    switch (phase) {
    // Phase 0: decide the whip (direction, wall/corner variants, reversal) and start its animation.
    case 0: {
        const u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        nm::view::WrestlerView(w2).tie_up_bits() = static_cast<u8>(nm::view::WrestlerView(w2).tie_up_bits() & 0xFBu);
        const u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        nm::view::WrestlerView(w3).flags_8a() = static_cast<u16>(nm::view::WrestlerView(w3).flags_8a() & 0xFFFDu);
        const u32 t0 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        nm::view::WrestlerView(t0).flags_8a() = static_cast<u16>(nm::view::WrestlerView(t0).flags_8a() & 0xFFFDu);

        const u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w4).match_info()).a);
        if (!(nm::view::MatchInfoView(mi).ability_bits() & 0x2000)) {
            nm::view::WrestlerView(w4).grab_flags() = nm::view::WrestlerView(w4).grab_flags() | 0x01000000;
        }
        const u32 t2 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        const u32 tmi = static_cast<u32>(P<void>(nm::view::WrestlerView(t2).match_info()).a);
        if (!(nm::view::MatchInfoView(tmi).ability_bits() & 0x2000)) {
            const u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            nm::view::WrestlerView(w5).grab_flags() = nm::view::WrestlerView(w5).grab_flags() | 0x02000000;
        }
        const u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 gf2 = nm::view::WrestlerView(w6).grab_flags();
        if (gf2 & 1) {
            const u32 t3 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            if (!(nm::view::WrestlerView(t3).meter_flags() & 4u)) {
                nm::view::WrestlerView(w6).grab_flags() = gf2 & static_cast<s32>(0xFDFFFFFFu);
            }
        }
        const u32 t4 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        nm::view::WrestlerView(t4).run_flags() = 0x21;

        const u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 gf_b2 = nm::view::WrestlerView(w7).grab_flags() & 4;
        if (gf_b2 != 0) {
            const u32 t5 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            const s32 nrf = static_cast<s32>(nm::view::WrestlerView(t5).run_flags() | 0x40u);
            nm::view::WrestlerView(t5).run_flags() = static_cast<u16>(nrf);
        }

        const f32 dist = native::math_distance_xz(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a) + 0xFC, static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a) + 0xFC);
        nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).his_record()).a).body_part_health_5() = dist;

        const u32 w9 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 gf_b8 = nm::view::WrestlerView(w9).grab_flags() & 0x100;
        const s32 anim = (gf_b8 != 0) ? 0x2ED7 : 0x2ECD;
        native::ama_start_animation(static_cast<s32>(w9), anim, 2);

        const s32 whip_dir = native::maf_pick_whip_direction(static_cast<s32>(step_addr));
        if (native::glc_try_whip_into_wall_or_corner(static_cast<s32>(step_addr), whip_dir) != 0) {
            nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).his_record()).a).phase() = 4;
            break;
        }

        const u32 w10 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 gf5 = nm::view::WrestlerView(w10).grab_flags();
        if (gf5 & 0x02000000) {
            const s32 b8 = gf5 & 0x100;
            const s32 f2 = (b8 != 0) ? 0x2ED9 : 0x2ED5;
            native::ama_start_animation(static_cast<s32>(w10), f2, 2);
            nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).his_record()).a).phase() = 7;
            break;
        }

        bool corner_whip = false;
        if ((whip_dir & 1) && (nm::view::WrestlerView(w10).area_bits() & 1u)) {
            const u32 t6 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            nm::view::WrestlerView(t6).run_flags() = static_cast<u16>(nm::view::WrestlerView(t6).run_flags() & 0xFFFEu);
            const u32 t7 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            const s32 nrf3 = static_cast<s32>(nm::view::WrestlerView(t7).run_flags() | 8u);
            nm::view::WrestlerView(t7).run_flags() = static_cast<u16>(nrf3);
            corner_whip = true;
        }

        if (!corner_whip) {
            const u32 w12 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            if (nm::view::WrestlerView(w12).grab_flags() & 0x10000000) {
                const u32 t8 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
                const u32 sign_bit = static_cast<u32>(whip_dir) >> 31;
                if (!(nm::view::WrestlerView(t8).run_flags() & 8u)) {
                    const s32 nc = static_cast<s32>(whip_dir + static_cast<s32>(sign_bit)) >> 1;
                    nm::view::WrestlerView(w12).corner() = static_cast<s16>(nc);
                    const s32 w13 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
                    const s32 t9 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
                    native::awa_set_pair_states(w13, 0xC2, t9, 0xC3);
                    break;
                }
            }

            const u32 w14 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 cur_fac = nm::view::WrestlerView(w14).facing();
            const s32 dir_x4 = whip_dir * 4;
            const s32 side_ang = *P<s32>(nm::addr::whip_side_angles + static_cast<u32>(dir_x4));
            const s32 opp_fac = native::math_add_angles(cur_fac, 0x800);
            const s32 adiff = native::math_angle_difference(side_ang, opp_fac);
            const u32 w15 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 ap = static_cast<s32>(nm::view::WrestlerView(w15).anim_param());
            nm::view::WrestlerView(w15).slide_turn() = LIFT_DIV(adiff, ap);
        }

        const u32 t10 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        nm::view::WrestlerView(t10).corner() = static_cast<s16>(static_cast<s32>(whip_dir + static_cast<s32>(static_cast<u32>(whip_dir) >> 31)) >> 1);
        const u32 w16 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const u32 np = static_cast<u32>(nm::view::WrestlerView(w16).phase()) + 1u;
        nm::view::WrestlerView(w16).phase() = np;
        break;
    }
    // Phase 1: swing round with the opponent until the animation ends, then release or go on.
    case 1: {
        const u32 w17 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        if (!(nm::view::WrestlerView(w17).grab_flags() & 0x01000000)) {
            const u32 t11 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            if (nm::view::WrestlerView(t11).run_flags() & 8u) {
                const s32 tc = nm::view::WrestlerView(t11).corner();
                const s32 ato = native::math_angle_to(static_cast<s32>(t11 + 0x120u), static_cast<s32>(nm::addr::corner_points + static_cast<u32>(tc * 0xC)));
                const s32 adiff = native::math_angle_difference(ato, nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).target_record()).a).facing());
                const u32 w18 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
                s32 rem = nm::view::WrestlerView(w18).anim_frames_left();
                if (rem == 0) {
                    rem = 1;
                }
                nm::view::WrestlerView(w18).slide_turn() = LIFT_DIV(adiff, rem);
            }

            const u32 w19 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 nf1 = native::math_add_angles(nm::view::WrestlerView(w19).facing(), nm::view::WrestlerView(w19).slide_turn());
            nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).his_record()).a).facing() = nf1;

            const u32 t12 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            const s32 nf2 = native::math_add_angles(nm::view::WrestlerView(t12).facing(), nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).his_record()).a).slide_turn());
            nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).target_record()).a).facing() = nf2;

            const u32 w20 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const nm::Vec3f offset{0.0f, 0.0f, static_cast<f32>(nm::view::WrestlerView(w20).body_part_health_5())};
            const u32 t13 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            const s32 tfac = nm::view::WrestlerView(t13).facing();
            const nm::Vec3f tgt_pos = native::math_read_vec3(t13 + 0xFCu);
            nm::Vec3f desired_pos{};
            native::math_rotate_offset_xz_native(&tgt_pos, offset, tfac, desired_pos);

            const u32 w21 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            desired_pos.y = static_cast<f32>(nm::view::WrestlerView(w21).y());
            const u32 w22 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const nm::Vec3f delta = native::math_vec3_sub_native(native::math_read_vec3(w22 + 0xFCu), desired_pos);
            native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a), delta);
        }

        const u32 w23 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        if (nm::view::WrestlerView(w23).anim_frames_left() <= 0) {
            const s32 gf_b8 = nm::view::WrestlerView(w23).grab_flags() & 0x100;
            if (gf_b8 != 0) {
                native::wrs_line_up_whipped_man(static_cast<s32>(step_addr));
            }
            const u32 t14 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            const s32 tu_b2 = static_cast<s32>(nm::view::WrestlerView(t14).tie_up_bits() & 4u);
            if (tu_b2 != 0) {
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a)), 0x2ED2, 0);
                break;
            }
            const u32 w25 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 gf_b24 = nm::view::WrestlerView(w25).grab_flags() & 0x01000000;
            const s32 f3 = (gf_b24 != 0) ? 0x2ED3 : 0x2ECF;
            native::ama_start_animation(static_cast<s32>(w25), f3, 0);
            const u32 w_inc = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 np = static_cast<s32>(static_cast<u32>(nm::view::WrestlerView(w_inc).phase()) + 1u);
            nm::view::WrestlerView(w_inc).phase() = np;
        }
        push_carrying();
        break;
    }
    // Phase 2: wait for the release animation to end.
    case 2: {
        const u32 w28 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 gf_b8 = nm::view::WrestlerView(w28).grab_flags() & 0x100;
        if (gf_b8 == 0) {
            const s32 w29 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 t16 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            native::core_push_out_of_walls_carrying(w29, t16, 0, 0x3F800000, 2);
        }
        native::maf_on_animation_ending(static_cast<s32>(step_addr), 0);
        break;
    }
    // Phase 3: when the animation ends, set move 4, turn both wrestlers round, line them up and start the next
    // animation.
    case 3: {
        const u32 w30 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s16 rem = nm::view::WrestlerView(w30).anim_frames_left();
        if (rem <= 0) {
            native::wrs_set_current_move(static_cast<s32>(w30), 4);
            const s32 w31 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            native::wh_copy_move_to_other(w31, w31);
            const s32 w32 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 t17 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            native::crowd_move(w32, t17, w32);

            const u32 w33 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 nf3 = native::math_add_angles(nm::view::WrestlerView(w33).facing(), 0x800);
            nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).his_record()).a).facing() = nf3;

            const u32 t18 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            const s32 nf4 = native::math_add_angles(nm::view::WrestlerView(t18).facing(), 0x800);
            nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).target_record()).a).facing() = nf4;

            native::wrs_line_up_whipped_man(static_cast<s32>(step_addr));
            const u32 t19 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            const s32 tgf_b24 = nm::view::WrestlerView(t19).grab_flags() & 0x01000000;
            s32 f4 = 0x2ECF;
            if (tgf_b24 != 0) {
                native::wrs_set_current_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a)), 5);
                f4 = 0x2ED3;
            }
            const s32 w34 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            native::ama_start_animation(w34, f4, 0);
            const u32 w_dec = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 np = static_cast<s32>(static_cast<u32>(nm::view::WrestlerView(w_dec).phase()) - 1u);
            nm::view::WrestlerView(w_dec).phase() = np;
        }
        push_carrying();
        break;
    }
    // Phase 4: start the slide that lines the pair up.
    case 4: {
        const f32 dist2 = native::math_distance_xz(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a) + 0xFC, static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a) + 0xFC);
        const u32 w35 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        nm::view::WrestlerView(w35).body_part_health_5() = dist2;
        const s32 w36 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 t20 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        native::glc2_start_placement_slide(w36, t20, 0);
        const u32 w37 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const u32 np2 = static_cast<u32>(nm::view::WrestlerView(w37).phase()) + 1u;
        nm::view::WrestlerView(w37).phase() = np2;
        [[fallthrough]];
    }
    // Phase 5: run the slide, keeping the opponent attached.
    case 5: {
        if (native::chs_step_timed_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a)), 0) != 0) {
            const u32 w38 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            nm::view::WrestlerView(w38).phase() = static_cast<u32>(nm::view::WrestlerView(w38).phase()) + 1u;
        }
        const u32 w39 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 nf5 = native::math_add_angles(nm::view::WrestlerView(w39).facing(), 0x800);
        nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).target_record()).a).facing() = nf5;

        const u32 w40 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const nm::Vec3f offset{0.0f, 0.0f, static_cast<f32>(nm::view::WrestlerView(w40).body_part_health_5())};
        const u32 w41 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 fac2 = nm::view::WrestlerView(w41).facing();
        const nm::Vec3f his_pos = native::math_read_vec3(w41 + 0xFCu);
        nm::Vec3f desired_pos{};
        native::math_rotate_offset_xz_native(&his_pos, offset, fac2, desired_pos);

        const u32 t21 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        desired_pos.y = static_cast<f32>(nm::view::WrestlerView(t21).y());
        const u32 t22 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        const nm::Vec3f delta = native::math_vec3_sub_native(native::math_read_vec3(t22 + 0xFCu), desired_pos);
        native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a), delta);
        [[fallthrough]];
    }
    // Phases 6 and 7: finishing animations.
    case 6: {
        const u32 t23 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        if (nm::view::WrestlerView(t23).break_flags() & 0x18u) {
            const s32 w42 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            const s32 t24 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
            native::misc_push_out_of_walls_carrying_until_frame(w42, t24, 0, 0x40800000, 0, 2);
        }
        native::maf_on_animation_ending(static_cast<s32>(step_addr), 0x80);
        break;
    }
    case 7: {
        const s32 w43 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
        const s32 t25 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        native::misc_push_out_of_walls_carrying_until_frame(w43, t25, 0, 0x3F800000, 0, 2);
        native::maf_on_animation_ending(static_cast<s32>(step_addr), 0);
        break;
    }
    }
}

// func_8012888C (pick_front_grapple_action)
// Decides what the attacker does from a front (or rear) grapple this frame, from the buttons
// held and the grab flags: a grapple move, a special, a whip, a turn to the other side, a
// double-team with a partner, or releasing. Returns an action code: 0 a move was selected,
// 1 both wrestlers were switched to new states, 3 the selected move starts now, 2 or 4 no move.
s32 glb_pick_front_grapple_action(P<void> step) {
    const u32 step_addr = step.a;
    const u32 his_addr = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
    const s32 grab_flags = nm::view::WrestlerView(his_addr).grab_flags();
    const s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);

    auto start_entry_and_return_zero = [&](s32 slot_arg, s32 entry) -> s32 {
        native::gameplay_wrestler_set_move(static_cast<s32>(his_addr), slot_arg, entry);
        return 0;
    };

    auto finish_entry_check_start = [&](s32 slot_arg, s32 entry) -> s32 {
        native::gameplay_wrestler_set_move(static_cast<s32>(his_addr), slot_arg, entry);
        // Every path into sls_grapple_move_starts_now has at least one of grab_flags bits
        // 0x100/0x200/0x400/0x800 set, so its third argument is never read.
        const s32 started = (native::sls_grapple_move_starts_now(P<void>(his_addr), P<void>((u32)target_record), 0) != 0) ? 1 : 0;
        return (-started) & 3;
    };

    auto check_rear_escape_buttons = [&]() -> s32 {
        const s32 gf11 = nm::view::WrestlerView(his_addr).grab_flags();
        if (gf11 & 0x80) {
            const u16 btns = nm::view::StepContextView(step_addr).buttons();
            const s32 b3 = static_cast<s32>(btns & 8u);
            if (b3 != 0) {
                native::awa_set_pair_states(static_cast<s32>(his_addr), 0x81, target_record, 0x82);
                return 1;
            }
            const s32 b2 = static_cast<s32>(btns & 4u);
            if (b2 != 0) {
                native::awa_set_pair_states(static_cast<s32>(his_addr), 0x7F, target_record, 0x80);
                return 1;
            }
        }
        return 2;
    };

    // Grab flag combinations that force a particular move entry.
    if ((grab_flags & 0x240) == 0x240) {
        native::gameplay_wrestler_set_move(static_cast<s32>(his_addr), nm::view::StepContextView(step_addr).slot(), 0x91);
        if (native::sls_grapple_move_starts_now(P<void>(his_addr), P<void>((u32)target_record), 0) != 0) {
            return 3;
        }
        const u32 mr = static_cast<u32>(P<void>(nm::view::WrestlerView(his_addr).move_record()).a);
        if (nm::view::MoveRecordView(mr).flags() & 0x1800) {
            const s32 ab1 = static_cast<s32>(nm::view::WrestlerView(his_addr).area_bits() & 2u);
            if (ab1 != 0) {
                native::awa_set_pair_states(static_cast<s32>(his_addr), 0x59, target_record, 0x5A);
                return 1;
            }
        }
        return 0;
    }

    if ((grab_flags & 0x140) == 0x140) {
        const s32 b7 = grab_flags & 0x80;
        return finish_entry_check_start(nm::view::StepContextView(step_addr).slot(), (b7 != 0) ? 0x82 : 0x6C);
    }

    // Grab flags 0x600: a special when available, an A/B move, or the whip pair states.
    if (grab_flags & 0x600) {
        const s32 b9 = grab_flags & 0x200;
        if (grab_flags & 0x400000) {
            const s32 sel = (-(b9 == 0)) & 0x97;
            const s32 spec_entry = sel | 0x93;
            if (native::gam_special_move_available(static_cast<s32>(his_addr), 0, spec_entry) != 0) {
                return start_entry_and_return_zero(nm::view::StepContextView(step_addr).slot(), spec_entry);
            }
        }
        const u16 btns = nm::view::StepContextView(step_addr).buttons();
        const s32 b2 = static_cast<s32>(btns & 4u);
        if (btns & 0xC000u) {
            const s32 gf2 = nm::view::WrestlerView(his_addr).grab_flags();
            const s32 gf2_b2 = gf2 & 4;
            s32 entry;
            if (gf2 & 0x200) {
                entry = (gf2_b2 != 0) ? 0x92 : 0x91;
            } else {
                entry = (gf2_b2 != 0) ? 0x96 : 0x95;
            }
            native::gameplay_wrestler_set_move(static_cast<s32>(his_addr), nm::view::StepContextView(step_addr).slot(), entry);
            if (native::sls_grapple_move_starts_now(P<void>(his_addr), P<void>((u32)target_record), 0) != 0) {
                return 3;
            }
            const u32 mr2 = static_cast<u32>(P<void>(nm::view::WrestlerView(his_addr).move_record()).a);
            if (nm::view::MoveRecordView(mr2).flags() & 0x1800) {
                const s32 ab1 = static_cast<s32>(nm::view::WrestlerView(his_addr).area_bits() & 2u);
                if (ab1 != 0) {
                    native::awa_set_pair_states(static_cast<s32>(his_addr), 0x59, target_record, 0x5A);
                    return 1;
                }
            }
            return 0;
        }
        if (b2 != 0) {
            const s32 gf3_b9 = nm::view::WrestlerView(his_addr).grab_flags() & 0x200;
            if (gf3_b9 != 0) {
                native::awa_set_pair_states(static_cast<s32>(his_addr), 0x11, target_record, 0x12);
            } else {
                native::awa_set_pair_states(static_cast<s32>(his_addr), 0x13, target_record, 0x14);
            }
            return 1;
        }
    }

    // block_26
    s32 gf12 = nm::view::WrestlerView(his_addr).grab_flags();
    // Corner grapples: specials, double-team entries, and moves from the corner table.
    if (gf12 & 0x100) {
        if (gf12 & 0x400000) {
            const s32 b2 = gf12 & 4;
            if (b2 != 0) {
                const s32 entry = (-((gf12 & 0x80) != 0) & 0x8A) | 0x80;
                return start_entry_and_return_zero(nm::view::StepContextView(step_addr).slot(), entry);
            }
        }
        bool check_c000 = true;
        if (gf12 & 1) {
            const s32 b2_6 = gf12 & 4;
            if ((nm::view::StepContextView(step_addr).buttons() & 0xC030u) == 0xC030u) {
                if (b2_6 != 0) {
                    if (nm::match_flags() & 0x2000) {
                        const s32 my_slot = nm::view::WrestlerView(his_addr).slot();
                        const s32 p_slot = nm::view::WrestlerView(his_addr).partner_slot_c();
                        if (p_slot != my_slot) {
                            const s32 entry = (-((gf12 & 0x80) != 0) & 0x8A) | 0x80;
                            return start_entry_and_return_zero(p_slot, entry);
                        }
                        gf12 = nm::view::WrestlerView(his_addr).grab_flags();
                    } else {
                    }
                } else {
                    check_c000 = false;
                }
            } else {
            }
        } else {
            gf12 = nm::view::WrestlerView(his_addr).grab_flags();
        }

        if (check_c000 && ((gf12 & 4) != 0) && ((gf12 & 1) != 0) && ((nm::view::StepContextView(step_addr).buttons() & 0xC000u) == 0xC000u)) {
            const s32 tcf0 = static_cast<s32>(nm::view::WrestlerView(target_record).control_flags() & 1u);
            if (tcf0 == 0) {
                const s32 entry = (-((gf12 & 0x80) != 0) & 0x8A) | 0x80;
                return start_entry_and_return_zero(nm::view::StepContextView(step_addr).target_slot(), entry);
            }
        }

        if (nm::view::StepContextView(step_addr).buttons() & 0x20u) {
            const s32 gf4_b7 = nm::view::WrestlerView(his_addr).grab_flags() & 0x80;
            if (gf4_b7 == 0) {
                native::awa_set_pair_states(static_cast<s32>(his_addr), 0x3E, target_record, 0x3F);
                return 1;
            }
        }

        const u16 btns2 = nm::view::StepContextView(step_addr).buttons();
        if (btns2 & 0xC000u) {
            const s32 gf5 = nm::view::WrestlerView(his_addr).grab_flags();
            const u32 tbl_addr = nm::addr::corner_grapple_moveset_entries
                + static_cast<u32>(((btns2 & 0x8000u) == 0u ? 2 : 0) + (gf5 & 4) + static_cast<s32>((static_cast<u32>(gf5) >> 4) & 8u));
            return finish_entry_check_start(nm::view::StepContextView(step_addr).slot(), *P<s16>(tbl_addr));
        }
    }

    // C-down: switch to the whip pair states (0xB/0xC, or 0xD0/0xD1 depending on the whip target).
    if (nm::view::StepContextView(step_addr).buttons() & 4u) {
        const s32 mask680 = nm::view::WrestlerView(his_addr).grab_flags() & 0x680;
        if (mask680 == 0) {
            if (native::gce_pick_whip_target(static_cast<s32>(step_addr)) == 2) {
                native::awa_set_pair_states(static_cast<s32>(his_addr), 0xD0, target_record, 0xD1);
            } else {
                native::awa_set_pair_states(static_cast<s32>(his_addr), 0xB, target_record, 0xC);
            }
            return 1;
        }
    }

    // C-up: whip target selection for team moves.
    if (nm::view::StepContextView(step_addr).buttons() & 8u) {
        const s32 gf7 = nm::view::WrestlerView(his_addr).grab_flags();
        const s32 b7 = gf7 & 0x80;
        if (((gf7 & 0x700) == 0) && (b7 == 0)) {
            const s32 wt = native::gce_pick_whip_target(static_cast<s32>(step_addr));
            if (wt == 1) {
                return 1;
            }
        }
    }

    // block_57
    s32 gf13 = 0;
    s32 gf13_b11 = 0;
    bool loaded_gf13 = false;
    // C-right in matches with flag 0x10000: the 0xB/0xC pair states when the grab flags allow.
    if ((nm::view::StepContextView(step_addr).buttons() & 1u) && (nm::match_flags() & 0x10000)) {
        gf13 = nm::view::WrestlerView(his_addr).grab_flags();
        gf13_b11 = gf13 & 0x800;
        if ((gf13 & 0x180) == 0) {
            const s32 ngf = gf13 | 0x10000000;
            nm::view::WrestlerView(his_addr).grab_flags() = ngf;
            native::awa_set_pair_states(static_cast<s32>(his_addr), 0xB, target_record, 0xC);
            return 1;
        }
        loaded_gf13 = true;
    }
    if (!loaded_gf13) {
        gf13 = nm::view::WrestlerView(his_addr).grab_flags();
        gf13_b11 = gf13 & 0x800;
    }

    if (gf13_b11 == 0) {
        return check_rear_escape_buttons();
    }

    if ((gf13 & 0x400000) && (gf13 & 4)) {
        const s32 b7 = gf13 & 0x80;
        return start_entry_and_return_zero(nm::view::StepContextView(step_addr).slot(), (b7 != 0) ? 0x51 : 0x46);
    }

    const s32 gf8 = nm::view::WrestlerView(his_addr).grab_flags();
    if (gf8 & 1) {
        const s32 b0_2 = gf8 & 1;
        if (((nm::view::StepContextView(step_addr).buttons() & 0xC030u) == 0xC030u) && ((gf8 & 4) != 0) && ((nm::match_flags() & 0x2000) != 0)) {
            const s32 slot2 = nm::view::WrestlerView(his_addr).slot();
            const s32 pslot = nm::view::WrestlerView(his_addr).partner_slot_c();
            const s32 b7 = gf8 & 0x80;
            if (pslot != slot2) {
                return start_entry_and_return_zero(pslot, (b7 != 0) ? 0x51 : 0x46);
            }
        }
        if (b0_2 != 0) {
            const s32 b2 = gf8 & 4;
            if (((nm::view::StepContextView(step_addr).buttons() & 0xC000u) == 0xC000u) && (b2 != 0)) {
                const s32 b7 = gf8 & 0x80;
                if ((nm::view::WrestlerView(target_record).control_flags() & 1u) == 0u) {
                    return start_entry_and_return_zero(nm::view::StepContextView(step_addr).target_slot(), (b7 != 0) ? 0x51 : 0x46);
                }
            }
        }
    }

    // block_87
    const u32 his2 = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
    // L pressed while state-counter bit 8 is clear returns code 4; with no attack button the rear-grapple
    // switch buttons are checked.
    if ((nm::view::WrestlerView(his2).state_counter() & 8u) == 0u) {
        if ((nm::view::StepContextView(step_addr).buttons() & 0x20u) != 0u) {
            return 4;
        }
    }

    // block_90
    const u16 btns3 = nm::view::StepContextView(step_addr).buttons();
    const s32 ab_mask = static_cast<s32>(btns3 & 0xC000u);
    if (ab_mask == 0) {
        return check_rear_escape_buttons();
    }

    const s32 gf9 = nm::view::WrestlerView(his_addr).grab_flags();
    s32 dir_idx;
    u32 base_addr;
    s32 btn_off;
    if (gf9 & 0x80) {
        dir_idx = ((nm::view::StepContextView(step_addr).controls_held() & 0xF00u) != 0u) ? 1 : 0;
        base_addr = nm::addr::rear_grapple_moveset_entries + static_cast<u32>((gf9 * 2) & 8);
        btn_off = ((btns3 & 0x8000u) == 0u) ? 4 : 0;
    } else {
        const u16 held = nm::view::StepContextView(step_addr).controls_held();
        if (held & 0x800u) {
            dir_idx = 2;
        } else if (held & 0x400u) {
            dir_idx = 3;
        } else {
            dir_idx = ((held & 0x300u) != 0u) ? 1 : 0;
        }
        base_addr = nm::addr::front_grapple_moveset_entries + (((gf9 & 4) != 0) ? 0x10u : 0u);
        btn_off = ((btns3 & 0x8000u) == 0u) ? 8 : 0;
    }

    const u32 entry_ptr = base_addr + static_cast<u32>(btn_off + (dir_idx * 2));
    native::gameplay_wrestler_set_move(static_cast<s32>(his_addr), nm::view::StepContextView(step_addr).slot(), static_cast<s32>(*P<s16>(entry_ptr)));

    const u32 tmi = static_cast<u32>(P<void>(nm::view::WrestlerView(target_record).match_info()).a);
    const s32 ab12 = nm::view::MatchInfoView(tmi).ability_bits() & 0x1000;
    if (ab12 != 0) {
        const u32 mr3 = static_cast<u32>(P<void>(nm::view::WrestlerView(his_addr).move_record()).a);
        const s32 mf13 = nm::view::MoveRecordView(mr3).flags() & 0x2000;
        if (mf13 == 0) {
            const s32 gf10_b7 = nm::view::WrestlerView(his_addr).grab_flags() & 0x80;
            return finish_entry_check_start(nm::view::StepContextView(step_addr).slot(), (gf10_b7 != 0) ? 0xA1 : 0x9F);
        }
    }
    const s32 started = (native::sls_grapple_move_starts_now(P<void>(his_addr), P<void>((u32)target_record), 0) != 0) ? 1 : 0;
    return (-started) & 3;
}

// func_8013A9D4 (wrestler_state_10_up_on_turnbuckle)
// State 10: on the turnbuckle. Seven phases: climbing up (from the ring or the apron), the
// slide into position, waiting on top (taunt, climb down, tag, or launch a turnbuckle move
// at a standing or lying target) and the climb-down animations.
void glb_wrestler_state_10_up_on_turnbuckle(s32 step_context) {

    s32 file_2 = 0;
    s32 state = 0;

    const u32 step_addr = static_cast<u32>(step_context);
    const u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
    native::phys_mark_tag_man_apron_bits(static_cast<s32>(wrestler));

    const u32 phase = static_cast<u32>(nm::view::WrestlerView(wrestler).phase());
    const s32 phase_x4 = static_cast<s32>(phase * 4u);
    if (phase >= 7u) {
        return;
    }

    switch (phase) {
    // Phase 0: release any held object and start the climb.
    case 0: {
        native::cfg_release_held_object(static_cast<s32>(wrestler), 0);
        if (nm::view::WrestlerView(wrestler).area_bits() & 2u) {
            const u16 f8a = nm::view::WrestlerView(wrestler).flags_8a();
            nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 1u);
            s32 fl_frames = 4;
            s32 file3;
            if (f8a & 4u) {
                file3 = (-((f8a & 0x1000u) != 0u) & 0x2F3F) | 0x2F3D;
            } else {
                fl_frames = 5;
                file3 = (f8a & 0x1000u) ? 0x2F40 : 0x2F3E;
            }
            const u16 nf8a = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_8a() & 0xEFFFu);
            nm::view::WrestlerView(wrestler).flight_frames() = static_cast<s16>(fl_frames);
            nm::view::WrestlerView(wrestler).flags_8a() = nf8a;
            native::ama_start_animation(static_cast<s32>(wrestler), file3, 3);
            nm::view::WrestlerView(wrestler).phase() = 2u;
            break;
        }
        const s32 move_idx = nm::view::WrestlerView(wrestler).move_index();
        const u16 nsc2 = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 1u);
        nm::view::WrestlerView(wrestler).state_counter() = nsc2;
        native::gameplay_wrestler_set_move(static_cast<s32>(wrestler), nm::view::StepContextView(step_addr).slot(), move_idx);

        const u32 mr = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
        const u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
        const s32 b3_zero = ((nm::view::MoveRecordView(mr).flags() & 8) == 0) ? 1 : 0;
        const s32 fl_idx = (b3_zero * 2) + static_cast<s32>(*P<u8>(mi + off::MatchInfo::kAbilityBits) & 1u);
        nm::view::WrestlerView(wrestler).flight_frames() = static_cast<s16>(fl_idx);
        native::ama_start_animation(static_cast<s32>(wrestler), fl_idx + 0x2F34, 2);

        const u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);
        const s32 tf80_b3 = static_cast<s32>(nm::view::WrestlerView(tgt).flags_80() & 8u);
        if (tf80_b3 != 0) {
            const s32 ndt = static_cast<s32>(static_cast<u16>(nm::view::WrestlerView(tgt).down_timer())) + static_cast<s32>(nm::view::WrestlerView(wrestler).anim_param());
            nm::view::WrestlerView(tgt).down_timer() = static_cast<u16>(ndt);
        }
        native::glc2_start_placement_slide(static_cast<s32>(wrestler), 0, 0);
        nm::view::WrestlerView(wrestler).phase() = static_cast<u32>(nm::view::WrestlerView(wrestler).phase()) + 1u;
        [[fallthrough]];
    }
    // Phase 1: run the slide into position.
    case 1: {
        if (nm::view::StepContextView(step_addr).controls_pressed() & 0x10u) {
            nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
        }
        const s32 ti = nm::view::StepContextView(step_addr).taunt_input();
        if (ti != 0) {
            const u16 nsc = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 4u);
            nm::view::WrestlerView(wrestler).state_counter() = nsc;
        }
        if (native::chs_step_timed_slide(static_cast<s32>(wrestler), 0) != 0) {
            const u32 np = ((nm::view::WrestlerView(wrestler).state_counter() & 1u) == 0u) ? 5u : (static_cast<u32>(nm::view::WrestlerView(wrestler).phase()) + 1u);
            nm::view::WrestlerView(wrestler).phase() = np;
        }
        break;
    }
    // Phase 2: when the climb animation ends, start the standing-on-top animation.
    case 2: {
        nm::view::WrestlerView(wrestler).turnbuckle_bits() = static_cast<u8>(nm::view::WrestlerView(wrestler).turnbuckle_bits() | 1u);
        if (nm::view::StepContextView(step_addr).controls_pressed() & 0x10u) {
            nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
        }
        if (nm::view::StepContextView(step_addr).taunt_input() != 0) {
            nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 4u);
        }
        const s16 rem = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (rem <= 0) {
            const s32 ff = nm::view::WrestlerView(wrestler).flight_frames();
            const s32 lt2 = (ff < 2) ? 1 : 0;
            if (ff >= 0) {
                if (lt2 != 0) {
                    const s32 c = nm::view::WrestlerView(wrestler).corner();
                    const s32 nf = *P<s32>(nm::addr::corner_angles + static_cast<u32>(c * 4));
                    nm::view::WrestlerView(wrestler).facing() = nf;
                } else {
                    const s32 lt6 = (ff < 6) ? 1 : 0;
                    if (lt6 != 0) {
                        const s32 c2 = nm::view::WrestlerView(wrestler).corner();
                        const s32 nf2 = *P<s32>(nm::addr::corner_angles_2 + static_cast<u32>(c2 * 4));
                        nm::view::WrestlerView(wrestler).facing() = nf2;
                    }
                }
            }
            native::ama_start_animation(static_cast<s32>(wrestler), 0x2F3C, 1);
            const u16 nf80 = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_80() | 1u);
            const u32 p4 = static_cast<u32>(nm::view::WrestlerView(wrestler).phase());
            nm::view::WrestlerView(wrestler).slide_steps() = 0;
            nm::view::WrestlerView(wrestler).flags_80() = nf80;
            nm::view::WrestlerView(wrestler).phase() = p4 + 1u;
        }
        break;
    }
    // Phase 3: on top - taunt, tag, come down, or pick and start a turnbuckle move.
    case 3: {
        const u8 ntb = static_cast<u8>(nm::view::WrestlerView(wrestler).turnbuckle_bits() | 2u);
        nm::view::WrestlerView(wrestler).turnbuckle_bits() = ntb;
        nm::view::WrestlerView(wrestler).flags_80() = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_80() | 4u);
        nm::view::WrestlerView(wrestler).area_bits() = static_cast<u16>(nm::view::WrestlerView(wrestler).area_bits() | 0x800u);
        nm::view::WrestlerView(wrestler).flags_8a() = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_8a() | 0x100u);

        if (native::pmc_match_play_on_hold() != 0) {
            nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
        }
        if (nm::view::StepContextView(step_addr).controls_pressed() & 0x10u) {
            nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
        }
        if (nm::view::StepContextView(step_addr).taunt_input() != 0) {
            nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 4u);
        }

        const u16 sc11 = nm::view::WrestlerView(wrestler).state_counter();
        const s32 sc_b2 = static_cast<s32>(sc11 & 4u);
        bool run_block_48 = ((sc11 & 2u) != 0u);
        if (!run_block_48) {
            if ((sc_b2 != 0) && (nm::view::WrestlerView(wrestler).slide_steps() < 0x96)) {
                const u16 nsc = static_cast<u16>(sc11 & 0xFFFBu);
                nm::view::WrestlerView(wrestler).state_counter() = nsc;
                native::gameplay_wrestler_set_move(static_cast<s32>(wrestler), nm::view::StepContextView(step_addr).slot(), 0xE9);
                const s32 f = native::movex_anim(static_cast<s32>(wrestler), 0);
                native::ama_start_animation(static_cast<s32>(wrestler), f, 1);
                native::gea_update_spirit_meter(static_cast<s32>(wrestler), 5);
                const u16 nf8c = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_8c() & 0xFF7Fu);
                nm::view::WrestlerView(wrestler).flags_8c() = nf8c;
                native::misc_add_file_down_time_to_lying_target(step_context);
                nm::view::WrestlerView(wrestler).phase() = 6u;
                break;
            }
            const s32 cp28 = static_cast<s32>(nm::view::StepContextView(step_addr).controls_pressed() & 0x28u);
            bool tag_ok = (cp28 == 0);
            if (!tag_ok) {
                const u32 cf2 = nm::view::WrestlerView(wrestler).control_flags();
                const s32 b4 = static_cast<s32>(cf2 & 0x10u);
                tag_ok = (b4 != 0) || ((native::gam_try_corner_tag(step_context) == 0) && (native::pmc_try_tag_corner_wait(static_cast<s32>(wrestler)) == 0));
            }
            if (tag_ok) {
                const u32 ch = nm::view::StepContextView(step_addr).controls_held();
                const s32 ch_mask = static_cast<s32>(ch & 0xC004u);
                if (ch_mask == 0) {
                    run_block_48 = true;
                } else {
                    const u32 ss = static_cast<u16>(nm::view::WrestlerView(wrestler).slide_steps());
                    const s32 ss_p1 = static_cast<s32>(ss) + 1;
                    nm::view::WrestlerView(wrestler).slide_steps() = static_cast<s16>(ss_p1);
                    const s32 ss_s16 = static_cast<s32>(static_cast<s16>(ss_p1));
                    const s32 lt150 = (ss_s16 < 0x96) ? 1 : 0;
                    run_block_48 = (lt150 == 0);
                }
            }
        } else {
        }

        if (run_block_48) {
            if (native::glc_tag_man_may_roam(static_cast<s32>(wrestler)) == 0) {
                if (nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).target_record()).a).area_bits() & 1u) {
                    nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
                }
            }
            const u32 his_rec = P<void>(nm::view::StepContextView(step_addr).his_record()).a;
            if ((nm::view::WrestlerView(his_rec).match_flags() & 1u) != 0u &&
                native::logic_rr_revenge_may_enter(static_cast<s32>(nm::view::WrestlerView(his_rec).slot())) == 0) {
                if (nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).target_record()).a).area_bits() & 1u) {
                    nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
                }
            }
            bool check_cage = ((nm::match_rules() & 0x400) != 0);
            if (!check_cage) {
                const s32 mf2 = nm::match_flags();
                const s32 b16 = mf2 & 0x10000;
                check_cage = (b16 != 0);
            }
            if (check_cage && (nm::view::WrestlerView(P<void>(nm::view::StepContextView(step_addr).target_record()).a).area_bits() & 0x406u) && (nm::view::WrestlerView(wrestler).control_flags() & 0x14u)) {
                nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
            }

            const s32 sc_b1 = static_cast<s32>(nm::view::WrestlerView(wrestler).state_counter() & 2u);
            if (sc_b1 != 0) {
                const s32 ff2 = nm::view::WrestlerView(wrestler).flight_frames();
                const s32 lt6 = (static_cast<u32>(ff2) < 6u) ? 1 : 0;
                if (lt6 != 0) {
                    switch (ff2) {
                    case 0:
                    case 1: file_2 = 0x2F3A; break;
                    case 2:
                    case 3: file_2 = 0x2F39; break;
                    case 4: file_2 = 0x2F42; break;
                    case 5: file_2 = 0x2F41; break;
                    }
                }
                native::ama_start_animation(static_cast<s32>(wrestler), file_2, 1);
                const u32 np = static_cast<u32>(nm::view::WrestlerView(wrestler).phase()) + 1u;
                nm::view::WrestlerView(wrestler).phase() = np;
                break;
            }

            const s32 tb_move = native::gcf_pick_turnbuckle_move(static_cast<s32>(wrestler), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a)));
            if (tb_move != 0) {
                native::gameplay_wrestler_set_move(static_cast<s32>(wrestler), nm::view::StepContextView(step_addr).slot(), tb_move);
                const s32 rel = tb_move - 0x100;
                if (static_cast<u32>(rel) < 0x19u) {
                    switch (tb_move) {
                    case 0x100:
                    case 0x101: state = 0x79; break;
                    case 0x107:
                    case 0x108: state = 0x7A; break;
                    case 0x105:
                    case 0x106: state = 0x7B; break;
                    case 0x117: state = 0x7C; break;
                    case 0x118: state = 0x7D; break;
                    }
                }
                native::wh_change_state(static_cast<s32>(wrestler), state);
            } else {
                const u16 nsc14 = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
                nm::view::WrestlerView(wrestler).state_counter() = nsc14;
            }
        }
        break;
    }
    // Phases 4-6: follow-up animations run to their end (phase 6 also spawns the move's effect object).
    case 4: {
        const u8 ntb = static_cast<u8>(nm::view::WrestlerView(wrestler).turnbuckle_bits() | 4u);
        const s16 af = nm::view::WrestlerView(wrestler).anim_frame();
        const u8 b2f6 = nm::view::WrestlerView(wrestler).anim_byte_2f6();
        nm::view::WrestlerView(wrestler).turnbuckle_bits() = ntb;
        if (af < static_cast<s32>(b2f6)) {
            const u16 nf80 = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_80() | 4u);
            nm::view::WrestlerView(wrestler).flags_80() = nf80;
            nm::view::WrestlerView(wrestler).area_bits() = static_cast<u16>(nm::view::WrestlerView(wrestler).area_bits() | 0x800u);
        }
        native::maf_on_animation_ending(step_context, 0);
        break;
    }
    case 5:
        native::maf_on_animation_ending(step_context, 0x4A);
        break;
    case 6: {
        const u8 ntb = static_cast<u8>(nm::view::WrestlerView(wrestler).turnbuckle_bits() | 8u);
        const u16 ss = static_cast<u16>(nm::view::WrestlerView(wrestler).slide_steps());
        const u16 nab = static_cast<u16>(nm::view::WrestlerView(wrestler).area_bits() | 0x800u);
        nm::view::WrestlerView(wrestler).turnbuckle_bits() = ntb;
        nm::view::WrestlerView(wrestler).flags_80() = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_80() | 4u);
        nm::view::WrestlerView(wrestler).area_bits() = nab;
        nm::view::WrestlerView(wrestler).slide_steps() = static_cast<s16>(ss + 1u);
        native::ama_spawn_move_effect_object(static_cast<s32>(wrestler), 0, 1);
        if (nm::view::StepContextView(step_addr).controls_pressed() & 0x10u) {
            nm::view::WrestlerView(wrestler).state_counter() = static_cast<u16>(nm::view::WrestlerView(wrestler).state_counter() | 2u);
        }
        const s16 rem = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (rem <= 0) {
            const u16 nf8c = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_8c() | 0x80u);
            nm::view::WrestlerView(wrestler).flags_8c() = nf8c;
            const s32 h2 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            native::wh_copy_move_to_other(h2, h2);
            const s32 h3 = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
            native::crowd_move(h3, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a)), h3);
            native::ama_start_animation(static_cast<s32>(wrestler), 0x2F3C, 1);
            nm::view::WrestlerView(wrestler).phase() = 3u;
        }
        break;
    }
    }
}

// func_80141034 (do_widget_command)
// Executes one command on a menu widget and returns 0 except for the query commands.
// Commands set the mode, position, angle, scale and vertex colours, start glides, spins,
// scales and fades, query visibility, swap or grey the picture, and free the widget.
static void glb_rebuild_widget_matrix(u32 w) {
    f32 m[4][4];
    native::chs_make_widget_matrix_native(m, static_cast<f32>(nm::view::WidgetView(w).x()), static_cast<f32>(nm::view::WidgetView(w).y()), static_cast<f32>(nm::view::WidgetView(w).angle()), static_cast<f32>(nm::view::WidgetView(w).scale_x()), static_cast<f32>(nm::view::WidgetView(w).scale_y()));
    native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, w + 0xA4u);
}

static void glb_start_widget_glide(u32 w, s32 frames, f32 tx, f32 ty) {
    nm::view::WidgetView(w).target_x() = tx;
    nm::view::WidgetView(w).target_y() = ty;
    f64 fx_d = static_cast<f64>(frames);
    if (frames < 0) {
        fx_d += nm::f64_2_pow_32_8();
    }
    nm::view::WidgetView(w).step_x() = (tx - nm::view::WidgetView(w).x()) / static_cast<f32>(fx_d);
    f64 fy_d = static_cast<f64>(frames);
    if (frames < 0) {
        fy_d += nm::f64_2_pow_32_9();
    }
    nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 1;
    nm::view::WidgetView(w).step_y() = (ty - nm::view::WidgetView(w).y()) / static_cast<f32>(fy_d);
}

s32 glb_widget_set_pos_f(s32 widget, f32 x, f32 y) {
    const u32 w = static_cast<u32>(widget);
    nm::view::WidgetView(w).x() = x;
    nm::view::WidgetView(w).y() = y;
    glb_rebuild_widget_matrix(w);
    nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & -2;
    return 0;
}

s32 glb_widget_set_scale(s32 widget, f32 sx, f32 sy) {
    const u32 w = static_cast<u32>(widget);
    nm::view::WidgetView(w).scale_x() = sx;
    nm::view::WidgetView(w).scale_y() = sy;
    glb_rebuild_widget_matrix(w);
    nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & -0x21;
    return 0;
}

s32 glb_widget_glide_to(s32 widget, s32 frames, f32 tx, f32 ty) {
    glb_start_widget_glide(static_cast<u32>(widget), frames, tx, ty);
    return 0;
}

s32 glb_widget_glide_by(s32 widget, s32 frames, f32 dx, f32 dy) {
    const u32 w = static_cast<u32>(widget);
    glb_start_widget_glide(w, frames, static_cast<f32>(nm::view::WidgetView(w).x()) + dx, static_cast<f32>(nm::view::WidgetView(w).y()) + dy);
    return 0;
}

s32 glb_widget_scale_to(s32 widget, s32 frames, f32 tsx, f32 tsy) {
    const u32 w = static_cast<u32>(widget);
    nm::view::WidgetView(w).target_scale_x() = tsx;
    nm::view::WidgetView(w).target_scale_y() = tsy;
    f64 fxd = static_cast<f64>(frames);
    if (frames < 0) {
        fxd += nm::f64_2_pow_32_10();
    }
    nm::view::WidgetView(w).scale_step_x() = (tsx - nm::view::WidgetView(w).scale_x()) / static_cast<f32>(fxd);
    f64 fyd = static_cast<f64>(frames);
    if (frames < 0) {
        fyd += nm::f64_2_pow_32_11();
    }
    nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x20;
    nm::view::WidgetView(w).scale_step_y() = (tsy - nm::view::WidgetView(w).scale_y()) / static_cast<f32>(fyd);
    return 0;
}

s32 glb_widget_set_palette_colors(s32 widget, const u16* colors, s32 count) {
    const u32 w = static_cast<u32>(widget);
    f32 def_col[4];
    const u32 c0 = nm::view::RgbaQuadView(nm::addr::widget_default_colours).c0();
    const u32 c1 = nm::view::RgbaQuadView(nm::addr::widget_default_colours).c1();
    const u32 c2 = nm::view::RgbaQuadView(nm::addr::widget_default_colours).c2();
    const u32 c3 = nm::view::RgbaQuadView(nm::addr::widget_default_colours).c3();
    def_col[0] = __builtin_bit_cast(f32, c0);
    def_col[1] = __builtin_bit_cast(f32, c1);
    def_col[2] = __builtin_bit_cast(f32, c2);
    def_col[3] = __builtin_bit_cast(f32, c3);
    u32 vtx = static_cast<u32>(nm::view::WidgetView(w).vertices());
    if (count > 0) {
        const f64 pow32 = nm::f64_2_pow_32_12();
        for (s32 pass = 0; pass < count; ++pass) {
            const u16 h = colors[pass];
            for (s32 ci = 0; ci < 4; ++ci) {
                const s32 rgba = static_cast<s32>(((static_cast<u32>(h) >> 11) << 19) | (((static_cast<u32>(h) << 5) & 0xF800u) | 0xFF000000u) | ((static_cast<u32>(h) * 4u) & 0xF8u));
                const f32 factor = def_col[ci];
                auto clamp_ch = [](s32 v) -> s8 {
                    const s32 v16 = static_cast<s16>(v);
                    if (v16 < 0) {
                        return 0;
                    }
                    if (v16 >= 0x100) {
                        return static_cast<s8>(0xFF);
                    }
                    return static_cast<s8>(v);
                };
                const u32 r = static_cast<u32>(rgba & 0xFF0000) >> 16;
                f64 rd = static_cast<f64>(static_cast<s32>(r));
                if (static_cast<s32>(r) < 0) {
                    rd += pow32;
                }
                const u32 g = static_cast<u32>(rgba & 0xFF00) >> 8;
                f64 gd = static_cast<f64>(static_cast<s32>(g));
                if (static_cast<s32>(g) < 0) {
                    gd += pow32;
                }
                const s32 bl = rgba & 0xFF;
                f64 bd = static_cast<f64>(bl);
                if (bl < 0) {
                    bd += pow32;
                }
                nm::view::VertexView(vtx).r() = clamp_ch(LIFT_TRUNC_W_S(static_cast<f32>(rd) * factor));
                nm::view::VertexView(vtx).g() = clamp_ch(LIFT_TRUNC_W_S(static_cast<f32>(gd) * factor));
                nm::view::VertexView(vtx).b() = clamp_ch(LIFT_TRUNC_W_S(static_cast<f32>(bd) + factor));
                vtx += 0x10u;
            }
        }
    }
    return 0;
}

s32 glb_widget_get_pos(s32 widget, f32* out_x, f32* out_y) {
    const u32 w = static_cast<u32>(widget);
    if (out_x) *out_x = static_cast<f32>(nm::view::WidgetView(w).x());
    if (out_y) *out_y = static_cast<f32>(nm::view::WidgetView(w).y());
    return 0;
}

s32 glb_do_widget_command(s32 widget, s32 command, s32 a, s32 b) {
    const u32 w = static_cast<u32>(widget);
    s32 a_now = a;

    auto rebuild_matrix = [&]() {
        glb_rebuild_widget_matrix(w);
    };

    auto start_glide = [&](f32 tx, f32 ty) {
        glb_start_widget_glide(w, *P<s32>(static_cast<u32>(a_now)), tx, ty);
    };

    switch (command) {
    // Commands 0-1: set the draw mode (and optionally depth bias).
    case 0: {
        if (a_now & 0x8000) {
            a_now &= ~8;
            native::glb_do_widget_command(widget, 7, 0xFF, 0);
        }
        const u32 dobj = static_cast<u32>(P<void>(nm::view::WidgetView(w).draw_object()).a);
        nm::view::WidgetView(w).mode() = static_cast<u8>(a_now);
        if (dobj != 0u) {
            nm::view::DrawObjectView(dobj).depth_bias() = static_cast<f32>(b);
        }
        return 0;
    }
    case 1:
        if (a_now & 0x8000) {
            a_now &= ~8;
            native::glb_do_widget_command(widget, 7, 0xFF, 0);
        }
        nm::view::WidgetView(w).mode() = static_cast<u8>(a_now);
        return 0;
    // Commands 2-6: set or offset position, angle and scale, rebuilding the matrix.
    case 2:
        nm::view::WidgetView(w).x() = static_cast<f32>(a_now);
        nm::view::WidgetView(w).y() = static_cast<f32>(b);
        rebuild_matrix();
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & -2;
        return 0;
    case 3:
        nm::view::WidgetView(w).x() = *P<f32>(static_cast<u32>(a_now));
        nm::view::WidgetView(w).y() = *P<f32>(static_cast<u32>(b));
        rebuild_matrix();
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & -2;
        return 0;
    case 4:
        nm::view::WidgetView(w).x() = nm::view::WidgetView(w).x() + static_cast<f32>(a_now);
        nm::view::WidgetView(w).y() = nm::view::WidgetView(w).y() + static_cast<f32>(b);
        rebuild_matrix();
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & -2;
        return 0;
    case 5:
        nm::view::WidgetView(w).angle() = static_cast<f32>(a_now) * 0.017453294f;
        rebuild_matrix();
        return 0;
    case 6:
        nm::view::WidgetView(w).scale_x() = *P<f32>(static_cast<u32>(a_now));
        nm::view::WidgetView(w).scale_y() = *P<f32>(static_cast<u32>(b));
        rebuild_matrix();
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & -0x21;
        return 0;
    // Commands 7-10: vertex alpha, colour, colour with alpha, and depth bias.
    case 7: {
        u32 vtx = static_cast<u32>(nm::view::WidgetView(w).vertices());
        for (s32 i = 0; i < static_cast<s32>(nm::view::WidgetView(w).vertex_count()); ++i) {
            nm::view::VertexView(vtx).a_() = static_cast<s8>(a_now);
            vtx += 0x10u;
        }
        return 0;
    }
    case 8: {
        u32 vtx = static_cast<u32>(nm::view::WidgetView(w).vertices());
        for (s32 i = 0; i < static_cast<s32>(nm::view::WidgetView(w).vertex_count()); ++i) {
            nm::view::VertexView(vtx).r() = static_cast<s8>((static_cast<u32>(a_now) >> 16) & 0xFFu);
            nm::view::VertexView(vtx).g() = static_cast<s8>((a_now & 0xFF00) >> 8);
            nm::view::VertexView(vtx).b() = static_cast<s8>(a_now);
            vtx += 0x10u;
        }
        return 0;
    }
    case 9: {
        u32 vtx = static_cast<u32>(nm::view::WidgetView(w).vertices());
        for (s32 i = 0; i < static_cast<s32>(nm::view::WidgetView(w).vertex_count()); ++i) {
            nm::view::VertexView(vtx).r() = static_cast<s8>((static_cast<u32>(a_now) >> 16) & 0xFFu);
            nm::view::VertexView(vtx).g() = static_cast<s8>((a_now & 0xFF00) >> 8);
            nm::view::VertexView(vtx).b() = static_cast<s8>(a_now);
            nm::view::VertexView(vtx).a_() = static_cast<s8>(static_cast<u32>(a_now) >> 24);
            vtx += 0x10u;
        }
        return 0;
    }
    case 10: {
        const u32 dobj = static_cast<u32>(P<void>(nm::view::WidgetView(w).draw_object()).a);
        if (dobj != 0u) {
            nm::view::DrawObjectView(dobj).depth_bias() = static_cast<f32>(a_now);
        }
        return 0;
    }
    // Commands 11-14: start a glide, a relative glide, a spin, or a scale change over N frames.
    case 11:
        start_glide(*P<f32>(static_cast<u32>(a_now) + 4u), *P<f32>(static_cast<u32>(a_now) + 8u));
        return 0;
    case 12:
        start_glide(static_cast<f32>(nm::view::WidgetView(w).x()) + *P<f32>(static_cast<u32>(a_now) + 4u), static_cast<f32>(nm::view::WidgetView(w).y()) + *P<f32>(static_cast<u32>(a_now) + 8u));
        return 0;
    case 13:
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 2;
        nm::view::WidgetView(w).spin_step() = 6.2831855f / static_cast<f32>(a_now);
        return 0;
    case 14: {
        const f32 tsx = *P<f32>(static_cast<u32>(a_now) + 4u);
        const f32 tsy = *P<f32>(static_cast<u32>(a_now) + 8u);
        nm::view::WidgetView(w).target_scale_x() = tsx;
        nm::view::WidgetView(w).target_scale_y() = tsy;
        const s32 fx = *P<s32>(static_cast<u32>(a_now));
        f64 fxd = static_cast<f64>(fx);
        if (fx < 0) {
            fxd += nm::f64_2_pow_32_10();
        }
        nm::view::WidgetView(w).scale_step_x() = (tsx - nm::view::WidgetView(w).scale_x()) / static_cast<f32>(fxd);
        const s32 fy = *P<s32>(static_cast<u32>(a_now));
        f64 fyd = static_cast<f64>(fy);
        if (fy < 0) {
            fyd += nm::f64_2_pow_32_11();
        }
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x20;
        nm::view::WidgetView(w).scale_step_y() = (tsy - nm::view::WidgetView(w).scale_y()) / static_cast<f32>(fyd);
        return 0;
    }
    // Commands 15-19: fade out / fade in (and the conditional versions).
    case 15:
        if (b == -1) {
            const f32 af = static_cast<f32>(static_cast<s32>(*P<u8>(static_cast<u32>(nm::view::WidgetView(w).vertices()) + 0xFu)));
            nm::view::WidgetView(w).alpha() = af;
            nm::view::WidgetView(w).fade_step() = -af / static_cast<f32>(a_now);
        } else {
            const f32 step = -255.0f / static_cast<f32>(LIFT_TRUNC_W_S(static_cast<f32>(a_now) - 1.0f));
            nm::view::WidgetView(w).fade_step() = step;
            nm::view::WidgetView(w).alpha() = 255.0f - (2.0f * step);
        }
        nm::view::WidgetView(w).effects() = (nm::view::WidgetView(w).effects() | 4) & -0x209;
        return 0;
    case 16: {
        const f32 step = 255.0f / static_cast<f32>(LIFT_TRUNC_W_S(static_cast<f32>(a_now) - 1.0f));
        nm::view::WidgetView(w).mode() = 5u;
        nm::view::WidgetView(w).effects() = (nm::view::WidgetView(w).effects() | 8) & ~4;
        nm::view::WidgetView(w).fade_step() = step;
        nm::view::WidgetView(w).alpha() = -(2.0f * step);
        return 0;
    }
    case 17:
        nm::view::WidgetView(w).mode() = 5u;
        nm::view::WidgetView(w).effects() = (nm::view::WidgetView(w).effects() | 8) & ~4;
        nm::view::WidgetView(w).fade_step() = 255.0f / static_cast<f32>(LIFT_TRUNC_W_S(static_cast<f32>(a_now) - 1.0f));
        return 0;
    case 18:
        if (native::glb_do_widget_command(widget, 0x16, 0, 0) != 0) {
            native::glb_do_widget_command(widget, 0xF, a_now, b);
        }
        return 0;
    case 19:
        if (native::glb_do_widget_command(widget, 0x16, 0, 0) == 0) {
            native::glb_do_widget_command(widget, 0x10, a_now, b);
        }
        return 0;
    case 20:
        native::glb_do_widget_command(widget, 8, static_cast<s32>((a_now == 0) ? -0x7000 : -1), 0);
        return 0;
    // Commands 21-22: queries - is the widget in use / in use and not fading out.
    case 21:
        return (static_cast<u8>(nm::view::WidgetView(w).mode()) != 0x80u) ? 1 : 0;
    case 22:
        return ((static_cast<u8>(nm::view::WidgetView(w).mode()) != 0x80u) && !(nm::view::WidgetView(w).effects() & 4)) ? 1 : 0;
    case 23: {
        if (a_now != 0) {
            native::glb_do_widget_command(widget, 0x14, 0, 0);
            glb_widget_set_scale(widget, 1.2f, 1.2f);
            const u32 dobj = static_cast<u32>(P<void>(nm::view::WidgetView(w).draw_object()).a);
            if (dobj != 0u) {
                nm::view::DrawObjectView(dobj).depth_bias() = 10.0f;
            }
        } else {
            native::glb_do_widget_command(widget, 0x14, 1, 0);
            glb_widget_set_scale(widget, 1.0f, 1.0f);
            const u32 dobj = static_cast<u32>(P<void>(nm::view::WidgetView(w).draw_object()).a);
            if (dobj != 0u) {
                nm::view::DrawObjectView(dobj).depth_bias() = 20.0f;
            }
        }
        return 0;
    }
    case 24: {
        const s32 pic_dst = widget + 0xE4;
        if (a_now != 0) {
            nm::view::DrawObjectView(static_cast<u32>(P<void>(nm::view::WidgetView(w).draw_object()).a)).depth_bias() = 5.0f;
            const s32 pic = static_cast<s16>(nm::view::WidgetView(w).picture_file());
            const s32 pal = static_cast<s16>(nm::view::WidgetView(w).palette_file());
            native::sls_load_picture_and_palette(pic_dst, pic, pal);
        } else {
            nm::view::DrawObjectView(static_cast<u32>(P<void>(nm::view::WidgetView(w).draw_object()).a)).depth_bias() = 10.0f;
            native::gta_grey_palette(pic_dst);
        }
        return 0;
    }
    case 25:
        native::glb_do_widget_command(widget, 8, static_cast<s32>((a_now != 0) ? -0x3000 : -1), 0);
        return 0;
    case 26:
        nm::view::WidgetView(w).fade_step() = 0.0f;
        nm::view::WidgetView(w).alpha() = 223.0f;
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x10;
        return 0;
    case 27:
        nm::view::WidgetView(w).shattering() = 1;
        nm::view::WidgetView(w).scale_step_x() = 0.1f;
        nm::view::WidgetView(w).scale_step_y() = 0.1f;
        nm::view::WidgetView(w).step_y() = -0.5f;
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x40;
        return 0;
    case 28:
        native::glb_do_widget_command(widget, 7, 0, 0);
        if (nm::view::WidgetView(w).shattering() != 0) {
            const s32 pic = static_cast<s16>(nm::view::WidgetView(w).picture_file());
            const s32 pal = static_cast<s16>(nm::view::WidgetView(w).palette_file());
            nm::view::WidgetView(w).mode() = 0x80u;
            nm::view::WidgetView(w).shattering() = 0;
            nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & ~0x40;
            native::sls_load_picture_and_palette(P<void>(widget + 0xE4), pic, pal);
        }
        return 0;
    case 29:
        if (a_now != 0) {
            nm::view::WidgetView(w).step_x() = 0.0f;
            nm::view::WidgetView(w).step_y() = 1.0f;
        } else {
            nm::view::WidgetView(w).step_x() = 3.1415927f;
            nm::view::WidgetView(w).step_y() = -1.0f;
        }
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x80;
        return 0;
    case 30: {
        f32 def_col[4];
        def_col[0] = __builtin_bit_cast(f32, static_cast<u32>(nm::view::RgbaQuadView(nm::addr::widget_default_colours).c0()));
        def_col[1] = __builtin_bit_cast(f32, static_cast<u32>(nm::view::RgbaQuadView(nm::addr::widget_default_colours).c1()));
        def_col[2] = __builtin_bit_cast(f32, static_cast<u32>(nm::view::RgbaQuadView(nm::addr::widget_default_colours).c2()));
        def_col[3] = __builtin_bit_cast(f32, static_cast<u32>(nm::view::RgbaQuadView(nm::addr::widget_default_colours).c3()));
        u32 vtx = static_cast<u32>(nm::view::WidgetView(w).vertices());
        u32 entry_at = static_cast<u32>(a_now);
        if (b > 0) {
            const f64 pow32 = nm::f64_2_pow_32_12();
            for (s32 pass = 0; pass < b; ++pass) {
                for (s32 ci = 0; ci < 4; ++ci) {
                    const u16 h = *P<u16>(entry_at);
                    const s32 rgba = static_cast<s32>(((static_cast<u32>(h) >> 11) << 19) | (((static_cast<u32>(h) << 5) & 0xF800u) | 0xFF000000u) | ((static_cast<u32>(h) * 4u) & 0xF8u));
                    const f32 factor = def_col[ci];

                    auto clamp_ch = [](s32 v) -> s8 {
                        const s32 v16 = static_cast<s16>(v);
                        if (v16 < 0) {
                            return 0;
                        }
                        if (v16 >= 0x100) {
                            return static_cast<s8>(0xFF);
                        }
                        return static_cast<s8>(v);
                    };

                    const u32 r = static_cast<u32>(rgba & 0xFF0000) >> 16;
                    f64 rd = static_cast<f64>(static_cast<s32>(r));
                    if (static_cast<s32>(r) < 0) {
                        rd += pow32;
                    }
                    const u32 g = static_cast<u32>(rgba & 0xFF00) >> 8;
                    f64 gd = static_cast<f64>(static_cast<s32>(g));
                    if (static_cast<s32>(g) < 0) {
                        gd += pow32;
                    }
                    const s32 bl = rgba & 0xFF;
                    f64 bd = static_cast<f64>(bl);
                    if (bl < 0) {
                        bd += pow32;
                    }
                    nm::view::VertexView(vtx).r() = clamp_ch(LIFT_TRUNC_W_S(static_cast<f32>(rd) * factor));
                    nm::view::VertexView(vtx).g() = clamp_ch(LIFT_TRUNC_W_S(static_cast<f32>(gd) * factor));
                    nm::view::VertexView(vtx).b() = clamp_ch(LIFT_TRUNC_W_S(static_cast<f32>(bd) + factor));
                    vtx += 0x10u;
                }
                entry_at += 2u;
            }
        }
        return 0;
    }
    case 31:
        nm::view::WidgetView(w).delay() = static_cast<s8>(a_now);
        return 0;
    case 32:
        *P<f32>(static_cast<u32>(a_now)) = static_cast<f32>(nm::view::WidgetView(w).x());
        *P<f32>(static_cast<u32>(b)) = static_cast<f32>(nm::view::WidgetView(w).y());
        return 0;
    case 33:
        nm::view::WidgetView(w).fade_step() = 0.0f;
        nm::view::WidgetView(w).alpha() = 223.0f;
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x200;
        return 0;
    case 34:
        if (a_now != 0) {
            nm::view::WidgetView(w).fade_step() = -1.5707964f;
            nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x400;
        } else {
            native::glb_do_widget_command(widget, 8, -1, 0);
            nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & -0x401;
        }
        return 0;
    case 35: {
        s32 col;
        if (a_now != 0) {
            col = (b != 0) ? -0x9C : -1;
        } else {
            col = (b != 0) ? -0x7373C1 : -0x7D7D6A;
        }
        native::glb_do_widget_command(widget, 8, col, 0);
        return 0;
    }
    case 36:
        native::glb_do_widget_command(widget, 8, static_cast<s32>((a_now == 0) ? -0x808081 : -1), 0);
        return 0;
    case 37:
        if (a_now != 0) {
            nm::view::WidgetView(w).spin_step() = -1.5707964f;
            nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x800;
        } else {
            native::glb_do_widget_command(widget, 8, -1, 0);
            nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & -0x801;
        }
        return 0;
    case 38:
        nm::view::WidgetView(w).first_child() = P<void>(0);
        nm::view::WidgetView(w).next() = P<void>(0);
        return 0;
    case 39:
        if (a_now != 0) {
            nm::view::WidgetView(w).fade_step() = 0.0f;
        } else {
            nm::view::WidgetView(w).fade_step() = 3.1415927f;
        }
        nm::view::WidgetView(w).alpha() = 127.0f;
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x1000;
        return 0;
    case 40:
        nm::view::WidgetView(w).spin_step() = 0.0f;
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() | 0x2000;
        return 0;
    // Commands 41-42: release the widget's vertices and picture, and clean up its display list.
    case 41: {
        const u32 verts = static_cast<u32>(nm::view::WidgetView(w).vertices());
        nm::view::WidgetView(w).first_child() = P<void>(0);
        nm::view::WidgetView(w).next() = P<void>(0);
        nm::view::WidgetView(w).effects() = 0;
        nm::view::WidgetView(w).picture_file() = 0;
        nm::view::WidgetView(w).palette_file() = 0;
        if (verts != 0u) {
            native::mem_heap_free(static_cast<s32>(verts));
            nm::view::WidgetView(w).vertices() = 0u;
        }
        nm::view::WidgetView(w).vertex_count() = 0;
        if (a_now == 0) {
            native::sls_release_widget_picture(P<void>(widget + 0xE4));
        } else {
            native::sh_empty_801407C0();
        }
        return 0;
    }
    case 42: {
        const u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(w).display_list()).a);
        if (dl != 0u) {
            nm::view::GfxView(dl).w0() = static_cast<s32>(0xDF000000u);
            nm::view::GfxView(dl).w1() = 0;
        }
        return 0;
    }
    default:
        return 0;
    }
}

// func_801009B0 (ai_plan_25_in_front_grapple)
// AI plan 25: what the computer does once it has an opponent in a front grapple. Step 0 sets
// a short random delay; step 1 picks an action by grab type, abilities, special meter and
// weighted chance (move, special, whip, corner or rope options, double team); later steps
// wait for the chosen input to play out.
void glb_ai_plan_25_in_front_grapple(void) {
    const u32 ai_rec0 = nm::ref<u32>(nm::addr::ai_record_now);
    const u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_rec0).plan_step());
    const s32 ps_x4 = static_cast<s32>(plan_step * 4u);
    if (plan_step >= 5u) {
        return;
    }

    switch (plan_step) {
    // Step 0: choose the reaction delay.
    case 0: {
        const u32 ai_rec = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ai_rec).special_byte_14() = 0u;
        const u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        nm::view::AiRecordView(ai_rec).built_buttons() = 0u;
        const s32 mf_b2 = static_cast<s32>(nm::view::WrestlerView(tgt).meter_flags() & 4u);
        s32 base = 0xF;
        s32 spread = 7;
        if (mf_b2 == 0) {
            const u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            const u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
            const s32 wc = static_cast<s32>(nm::view::MatchInfoView(mi).weight_class());
            const s32 wc_div3 = static_cast<s32>(static_cast<s8>(wc)) / 3;
            const s32 idx_off = (wc_div3 << 24) >> 23;
            base = *P<s16>(nm::addr::ai_front_grapple_wait_bases + static_cast<u32>(idx_off));
            spread = *P<s16>(nm::addr::ai_front_grapple_wait_spreads + static_cast<u32>(idx_off));
            if (native::core_chance_in_1000(0x64) != 0) {
                base = 0xF;
                spread = 5;
            }
        }
        const s32 rnd = native::math_random_0_to_999();
        const u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
        const u32 np = static_cast<u32>(nm::view::AiRecordView(ar).plan_step()) + 1u;
        nm::view::AiRecordView(ar).plan_step() = np;
        nm::view::AiRecordView(ar).step_counter() = (base + LIFT_REM(rnd, spread * 2)) - spread;
        break;
    }
    // Step 1: when the delay runs out, choose the grapple action.
    case 1: {
        const u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::view::AiRecordView(ar4).own_situation() != 0xD) {
            native::ai_set_plan(0);
            return;
        }
        const s32 sc_dec = nm::view::AiRecordView(ar4).step_counter() - 1;
        nm::view::AiRecordView(ar4).step_counter() = sc_dec;
        if (sc_dec >= 0) {
            return;
        }
        const u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        const s32 slot_num = nm::view::WrestlerView(w2).slot();
        const s8 pref = *P<s8>(nm::addr::ai_slot_prefers_move_kind + static_cast<u32>(slot_num));
        if (pref != 0 && native::gwm_ai_pick_grapple_action() != 0) {
            return;
        }

        auto do_inc_plan_step = [&]() {
            const u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
            const u32 np = static_cast<u32>(nm::view::AiRecordView(ar).plan_step()) + 1u;
            nm::view::AiRecordView(ar).plan_step() = np;
        };
        auto do_set_special_14 = [&]() {
            const u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar).special_byte_14() = 0x50;
            do_inc_plan_step();
        };
        auto do_press_a = [&]() {
            const u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar).built_buttons() = static_cast<s16>(0x8000);
            do_inc_plan_step();
        };
        auto do_press_b_inc = [&]() {
            const u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
            const u32 ps = static_cast<u32>(nm::view::AiRecordView(ar).plan_step());
            nm::view::AiRecordView(ar).built_buttons() = 0x4000u;
            nm::view::AiRecordView(ar).plan_step() = static_cast<s32>(ps + 1u);
        };
        auto do_block_45 = [&]() {
            const u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar).buttons_pressed() = 0x20u;
            nm::view::AiRecordView(ar).buttons_held() = 0x20u;
            nm::view::AiRecordView(ar).plan_step() = 3u;
        };
        auto do_block_83 = [&](u32 ar, u32 stick_bits) {
            const s32 ps = nm::view::AiRecordView(ar).plan_step();
            const s32 nb = static_cast<s32>(stick_bits | 4u);
            nm::view::AiRecordView(ar).built_buttons() = static_cast<s16>(nb);
            nm::view::AiRecordView(ar).plan_step() = ps + 1;
        };
        auto do_block_86 = [&]() {
            s32 next_plan;
            if (native::glc_ai_partner_free_for_double_team() != 0) {
                next_plan = 0x6F;
            } else if (native::glc_ai_partner_free_for_rear_c_up_team_move() != 0) {
                next_plan = 0x70;
            } else {
                next_plan = 0x1A;
            }
            native::ai_set_plan(next_plan);
        };
        auto do_block_84 = [&]() {
            const u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            const s32 gf8 = nm::view::WrestlerView(w).grab_flags();
            const s32 b2 = gf8 & 4;
            if (gf8 & 0x80) {
                do_block_86();
                return;
            }
            if (b2 == 0) {
                native::ai_set_plan(0x1A);
                return;
            }
            const u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
            const s32 ab1 = nm::view::MatchInfoView(mi).ability_bits() & 2;
            if ((ab1 != 0) && (native::core_chance_in_1000(0x2BC) != 0)) {
                do_press_b_inc();
            } else {
                native::ai_set_plan(0x1A);
            }
        };

        const u32 w0 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        const s32 gf_mask5 = nm::view::WrestlerView(w0).grab_flags() & 5;
        if (gf_mask5 == 5) {
            const u32 mi0 = static_cast<u32>(P<void>(nm::view::WrestlerView(w0).match_info()).a);
            const u16 smb = nm::view::MatchInfoView(mi0).special_move_bits();
            bool try_200 = false;
            if (smb & 1u) {
                const s32 b1 = static_cast<s32>(smb & 2u);
                if (b1 != 0) {
                    try_200 = true;
                }
            }
            if (!try_200) {
                const s32 w3c = *P<s32>(mi0 + off::MatchInfo::kSpecialMoveBits) & 0x30000;
                try_200 = (w3c == 0);
            }
            if (try_200 && native::core_chance_in_1000(0xC8) != 0) {
                const u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                const s32 gf3 = nm::view::WrestlerView(w3).grab_flags();
                const s32 m700 = gf3 & 0x700;
                if (m700 == 0) {
                    do_block_45();
                    return;
                }
            }

            // block_19
            const u32 w9 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            const s32 gf = nm::view::WrestlerView(w9).grab_flags();
            if (gf & 0x100) {
                const u32 ar7 = nm::ref<u32>(nm::addr::ai_record_now);
                const s16 tse = nm::view::AiRecordView(ar7).target_spirit_estimate();
                if (native::core_chance_in_1000(static_cast<s32>(-(tse < 0xA) & 0x64)) != 0) {
                    const u32 ar21 = nm::ref<u32>(nm::addr::ai_record_now);
                    const u32 ps = static_cast<u32>(nm::view::AiRecordView(ar21).plan_step());
                    nm::view::AiRecordView(ar21).built_buttons() = 0xC000u;
                    nm::view::AiRecordView(ar21).plan_step() = static_cast<s32>(ps + 1u);
                    return;
                }
                const u32 w10 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                const u32 mi10 = static_cast<u32>(P<void>(nm::view::WrestlerView(w10).match_info()).a);
                if (nm::view::WrestlerView(w10).grab_flags() & 0x80) {
                    const s32 b6 = static_cast<s32>(nm::view::MatchInfoView(mi10).special_move_bits() & 0x40u);
                    if (b6 == 0) {
                        native::ai_set_plan(0x1A);
                        return;
                    }
                    do_set_special_14();
                    return;
                }
                const s32 b5 = static_cast<s32>(nm::view::MatchInfoView(mi10).special_move_bits() & 0x20u);
                if (b5 != 0) {
                    do_set_special_14();
                } else {
                    native::ai_set_plan(0x1A);
                }
                return;
            }
            if (gf & 0x200) {
                const u32 mi4 = static_cast<u32>(P<void>(nm::view::WrestlerView(w9).match_info()).a);
                const s32 b7 = static_cast<s32>(nm::view::MatchInfoView(mi4).special_move_bits() & 0x80u);
                if (b7 != 0) {
                    do_set_special_14();
                } else {
                    do_press_a();
                }
                return;
            }
            if (gf & 0x400) {
                const u32 mi5 = static_cast<u32>(P<void>(nm::view::WrestlerView(w9).match_info()).a);
                const s32 b8 = static_cast<s32>(nm::view::MatchInfoView(mi5).special_move_bits() & 0x100u);
                if (b8 != 0) {
                    do_set_special_14();
                } else {
                    do_press_a();
                }
                return;
            }
            const u32 mi6 = static_cast<u32>(P<void>(nm::view::WrestlerView(w9).match_info()).a);
            if (nm::view::MatchInfoView(mi6).ability_bits() & 2) {
                const s32 b7 = gf & 0x80;
                if ((b7 == 0) && (native::core_chance_in_1000(0x2BC) != 0)) {
                    do_press_b_inc();
                    return;
                }
            }
            // block_36
            const u32 ar9 = nm::ref<u32>(nm::addr::ai_record_now);
            const s16 tse2 = nm::view::AiRecordView(ar9).target_spirit_estimate();
            if (native::core_chance_in_1000(static_cast<s32>(-(tse2 < 0xA) & 0x64)) != 0) {
                nm::view::AiRecordView(nm::ref<u32>(nm::addr::ai_record_now)).built_buttons() = 0xC000u;
                do_inc_plan_step();
                return;
            }
            const u32 w11 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            const u32 mi11 = static_cast<u32>(P<void>(nm::view::WrestlerView(w11).match_info()).a);
            const s32 spec_bit = (nm::view::WrestlerView(w11).grab_flags() & 0x80)
                ? static_cast<s32>(nm::view::MatchInfoView(mi11).special_move_bits() & 2u)
                : static_cast<s32>(nm::view::MatchInfoView(mi11).special_move_bits() & 1u);
            if (spec_bit == 0) {
                native::ai_set_plan(0x1A);
            } else {
                do_set_special_14();
            }
            return;
        }

        if (native::core_chance_in_1000(0x64) != 0) {
            const u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            const s32 gf4 = nm::view::WrestlerView(w4).grab_flags();
            const s32 m700 = gf4 & 0x700;
            if (m700 == 0) {
                do_block_45();
                return;
            }
        }

        const u32 w4b = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(w4b).grab_flags() & 0x180) == 0x100) {
            const u32 ml = static_cast<u32>(nm::view::AiRecordView(nm::ref<u32>(nm::addr::ai_record_now)).move_list());
            s32 ch = 0x12C;
            const s32 m1 = nm::view::MoveListRecView(ml).s1928() & 0x8000;
            if (m1 == 0) {
                const s32 m2 = nm::view::MoveListRecView(ml).s194c() & 0x8000;
                if (m2 == 0) {
                    const s32 m3 = nm::view::MoveListRecView(ml).s1cd0() & 0x8000;
                    if (m3 == 0) {
                        ch = 0x64;
                    }
                }
            }
            if (native::core_chance_in_1000(ch) != 0) {
                const u32 ar14 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar14).buttons_pressed() = 0x20;
                nm::view::AiRecordView(ar14).buttons_held() = 0x20;
                native::ai_set_plan(0);
                return;
            }
        }

        const u32 w5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        const s32 gf5 = nm::view::WrestlerView(w5).grab_flags();
        const bool rr_elim_ai = ((nm::match_rules() & 0x400) != 0) && (native::logic_rumble_ai_on() != 0);
        if (gf5 & 0x600) {
            const s32 b2 = gf5 & 4;
            // In Over-The-Top-Rope matches, favor shoving/whipping apron opponents (C-Down) rather than pulling them back in.
            const s32 apron_whip_ch = (rr_elim_ai && (gf5 & 0x200) != 0) ? 650 : ((b2 != 0) ? 0x96 : 0x12C);
            if (native::core_chance_in_1000(apron_whip_ch) != 0) {
                nm::view::AiRecordView(nm::ref<u32>(nm::addr::ai_record_now)).built_buttons() = 4u;
                do_inc_plan_step();
            } else {
                do_press_a();
            }
            return;
        }

        const s32 b7 = gf5 & 0x80;
        if (gf5 & 0x100) {
            if (b7 == 0) {
                const s32 af4 = static_cast<s32>(nm::view::AiRecordView(nm::ref<u32>(nm::addr::ai_record_now)).ai_flags() & 0x10u);
                if (af4 != 0 && native::core_chance_in_1000(static_cast<s32>(-((gf5 & 4) == 0) & 0x32)) != 0) {
                    const u32 ar21 = nm::ref<u32>(nm::addr::ai_record_now);
                    const u32 ps = static_cast<u32>(nm::view::AiRecordView(ar21).plan_step());
                    nm::view::AiRecordView(ar21).built_buttons() = 4u;
                    nm::view::AiRecordView(ar21).plan_step() = static_cast<s32>(ps + 1u);
                    return;
                }
            }
            native::ai_set_plan(0x1A);
            return;
        }

        if (b7 != 0) {
            do_block_86();
            return;
        }

        if (!(nm::view::AiRecordView(nm::ref<u32>(nm::addr::ai_record_now)).ai_flags() & 0x10u)) {
            do_block_84();
            return;
        }

        const s32 lt10 = (nm::match_area() < 0xA) ? 1 : 0;
        if (lt10 == 0 && native::core_chance_in_1000(0x320) != 0) {
            const s32 dir = native::ai_direction_toward_area_exit();
            const u32 ar20 = nm::ref<u32>(nm::addr::ai_record_now);
            const u32 bits = *P<u16>(nm::addr::direction_stick_bits + static_cast<u32>(dir * 2));
            do_block_83(ar20, bits);
            return;
        }

        if (native::glc_ai_try_grapple_c_up_plan() != 0) {
            return;
        }

        const s32 gf6_b2 = nm::view::WrestlerView(nm::ref<u32>(nm::addr::ai_wrestler_now)).grab_flags() & 4;
        bool try_free_dir = true;
        if (gf6_b2 != 0) {
            const s32 corner = native::sls_ai_corner_ahead_in_reach();
            if (corner != -1) {
                const u16 cbits = *P<u16>(nm::addr::corner_stick_bits + static_cast<u32>(corner * 2));
                const u32 ar17 = nm::ref<u32>(nm::addr::ai_record_now);
                const s32 nb = static_cast<s32>(cbits | 4u);
                nm::view::AiRecordView(ar17).built_buttons() = static_cast<s16>(nb);
                native::ai_set_plan(0x75);
                return;
            }
            const s32 gf7_b2 = nm::view::WrestlerView(nm::ref<u32>(nm::addr::ai_wrestler_now)).grab_flags() & 4;
            try_free_dir = (gf7_b2 == 0);
        }

        if (try_free_dir && native::core_chance_in_1000(0x4B) != 0) {
            const s32 fdir = native::ai_pick_free_direction();
            const u32 ar20 = nm::ref<u32>(nm::addr::ai_record_now);
            const u32 bits = *P<u16>(nm::addr::direction_stick_bits + static_cast<u32>(fdir * 2));
            do_block_83(ar20, bits);
            return;
        }

        const s32 mf16 = nm::match_flags() & 0x10000;
        if (mf16 != 0 && native::core_chance_in_1000(0x1F4) != 0) {
            const u32 ar21 = nm::ref<u32>(nm::addr::ai_record_now);
            const u32 ps = static_cast<u32>(nm::view::AiRecordView(ar21).plan_step());
            nm::view::AiRecordView(ar21).built_buttons() = 1u;
            nm::view::AiRecordView(ar21).plan_step() = static_cast<s32>(ps + 1u);
            return;
        }

        s32 whip_chance = 0xFA;
        if (rr_elim_ai) {
            const u32 w_me = nm::ref<u32>(nm::addr::ai_wrestler_now);
            const u32 w_tgt = nm::ref<u32>(nm::addr::ai_target_now);
            const bool tgt_danger = (nm::view::WrestlerView(w_tgt).meter_flags() & 1u) != 0u;
            const bool tgt_low = tgt_danger || static_cast<s16>(nm::view::WrestlerView(w_tgt).spirit()) <= 38;
            const bool me_spec = (nm::view::WrestlerView(w_me).meter_flags() & 6u) != 0u;
            if (tgt_danger) whip_chance = 750;
            else if (tgt_low) whip_chance = 650;
            else if (me_spec) whip_chance = 550;
        }
        if (native::core_chance_in_1000(whip_chance) != 0) {
            const s32 side = native::glc_ai_pick_whip_side();
            const u32 ar20 = nm::ref<u32>(nm::addr::ai_record_now);
            const u32 bits = *P<u16>(nm::addr::side_stick_bits + static_cast<u32>(side * 2));
            do_block_83(ar20, bits);
        } else {
            do_block_84();
        }
        break;
    }
    // Steps 2-4: follow-through; the plan ends if the grapple situation is over.
    case 2: {
        const u32 ar18 = nm::ref<u32>(nm::addr::ai_record_now);
        const s32 sit = nm::view::AiRecordView(ar18).own_situation();
        if (sit != 0xD) {
            if (sit != 0x20) {
                native::ai_set_plan(0);
            }
        } else {
            nm::view::AiRecordView(ar18).special_byte_13() = static_cast<u8>(nm::view::AiRecordView(ar18).special_byte_14());
            const u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
            const u16 bb = nm::view::AiRecordView(ar6).built_buttons();
            nm::view::AiRecordView(ar6).buttons_pressed() = bb;
            nm::view::AiRecordView(ar6).buttons_held() = bb;
        }
        break;
    }
    case 3: {
        const u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::view::AiRecordView(ar2).own_situation() != 0xD) {
            native::ai_set_plan(0);
            break;
        }
        const s32 lt10 = (nm::view::WrestlerView(nm::ref<u32>(nm::addr::ai_wrestler_now)).phase() < 0xA) ? 1 : 0;
        if (lt10 == 0) {
            const s32 np = nm::view::AiRecordView(ar2).plan_step() + 1;
            nm::view::AiRecordView(ar2).plan_step() = np;
        }
        break;
    }
    case 4: {
        const u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::view::AiRecordView(ar3).own_situation() != 0xD) {
            native::ai_set_plan(0);
            break;
        }
        const s32 lt10 = (nm::view::WrestlerView(nm::ref<u32>(nm::addr::ai_wrestler_now)).phase() < 0xA) ? 1 : 0;
        if (lt10 != 0) {
            nm::view::AiRecordView(ar3).plan_step() = 0;
        }
        break;
    }
    }
}

// func_8013C164 (wrestler_state_121_125_dive_from_turnbuckle)
// States 121-125: a dive from the turnbuckle. Phases: launch, turn toward the target, look
// for whoever (or whatever) the dive hits, fly and land, then the landing animations with
// their damage and the return to a normal state.
void glb_wrestler_state_121_125_dive_from_turnbuckle(P<void> step_context) {
    const u32 step_addr = step_context.a;
    const u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step_addr).his_record()).a);
    const s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step_addr).target_record()).a);

    nm::view::WrestlerView(wrestler).flags_80() = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_80() | 4u);
    const u32 phase = static_cast<u32>(nm::view::WrestlerView(wrestler).phase());
    const s32 phase_x4 = static_cast<s32>(phase * 4u);
    if (phase >= 7u) {
        return;
    }

    auto knock_object_target = [&](s32 tgt_id) {
        if (!(nm::view::WrestlerView(wrestler).dive_flags() & 0x80u)) {
            const s32 ang = native::math_angle_to(static_cast<s32>(wrestler + 0x120u), static_cast<s32>(nm::addr::match_object_x_by_target + static_cast<u32>(tgt_id * 0xB4)));
            const nm::Vec3f knock_dir = native::math_vector_from_angle_native(ang, 1.0f);
            const s32 dt3 = nm::view::WrestlerView(wrestler).dive_target();
            native::gwm_knock_match_object_vec(dt3 - 0x64, 3u, knock_dir, 0);
        }
    };

    auto start_anim_and_inc = [&](s32 file_id, s32 kind) {
        native::ama_start_animation(static_cast<s32>(wrestler), (u32)file_id, kind);
        const u32 np = static_cast<u32>(nm::view::WrestlerView(wrestler).phase()) + 1u;
        nm::view::WrestlerView(wrestler).phase() = np;
    };

    switch (phase) {
    // Phase 0: start the dive animation and its flight.
    case 0: {
        const s32 ab3 = static_cast<s32>(nm::view::WrestlerView(wrestler).area_bits() & 8u);
        nm::view::WrestlerView(wrestler).dive_flags() = 0u;
        if (ab3 != 0) {
            const s32 f = native::movex_anim(static_cast<s32>(wrestler), 0);
            native::ama_start_animation(static_cast<s32>(wrestler), f, 0);
            native::gce_start_dive_flight(static_cast<s32>(wrestler), target);
            start_anim_and_inc(0x2F3B, 9);
        } else {
            const s32 f2 = native::movex_anim(static_cast<s32>(wrestler), 0);
            native::ama_start_animation(static_cast<s32>(wrestler), f2, 1);
            native::gce_start_dive_flight(static_cast<s32>(wrestler), target);
            start_anim_and_inc(0x2F3B, 1);
        }
        break;
    }
    // Phase 1: turn toward the target first.
    case 1: {
        const s32 tang = nm::view::WrestlerView(wrestler).wanted_facing();
        if (native::pmc_turn_toward(static_cast<s32>(wrestler), tang, 0x88, 0) != 0) {
            const s32 anim = native::movex_anim(static_cast<s32>(wrestler), 0);
            start_anim_and_inc(anim, 1);
        }
        break;
    }
    // Phase 2: find what the dive will hit - a wrestler, a match object, or nothing.
    case 2: {
        if (nm::view::WrestlerView(wrestler).dive_flags() & 2u) {
            const u16 tf80 = nm::view::WrestlerView(target).flags_80();
            const s32 m_c0 = static_cast<s32>(tf80 & 0xC0u);
            if (m_c0 != 0) {
                const s32 ts = nm::view::WrestlerView(target).target_slot();
                nm::view::WrestlerView(target).flags_80() = static_cast<u16>(tf80 | 8u);
                const s32 ts_off = ts * static_cast<s32>(off::Wrestler::kStride);
                const u32 ts_w = kAddrWrestlers + static_cast<u32>(ts_off);
                nm::view::WrestlerView(ts_w).flags_80() = static_cast<u16>(nm::view::WrestlerView(ts_w).flags_80() | 8u);
                nm::view::WrestlerView(wrestler).dive_target() = native::gla_find_strike_target(static_cast<s32>(wrestler), 0, 0xE);
                const u16 tf80_2 = nm::view::WrestlerView(target).flags_80();
                const s32 ts2 = nm::view::WrestlerView(target).target_slot();
                nm::view::WrestlerView(target).flags_80() = static_cast<u16>(tf80_2 & 0xFFF7u);
                const u32 ts2_w = kAddrWrestlers + static_cast<u32>(ts2) * off::Wrestler::kStride;
                nm::view::WrestlerView(ts2_w).flags_80() = static_cast<u16>(nm::view::WrestlerView(ts2_w).flags_80() & 0xFFF7u);
            } else {
                nm::view::WrestlerView(wrestler).dive_target() = native::gla_find_strike_target(static_cast<s32>(wrestler), 0, 0xE);
            }
            const s32 dt = nm::view::WrestlerView(wrestler).dive_target();
            if (dt != -1) {
                if (dt < 0x64) {
                    const u8 df2 = nm::view::WrestlerView(wrestler).dive_flags();
                    const u32 hit_w = kAddrWrestlers + static_cast<u32>(dt) * off::Wrestler::kStride;
                    nm::view::WrestlerView(wrestler).dive_flags() = static_cast<u8>(df2 | 8u);
                    if (nm::view::WrestlerView(hit_w).flags_80_word() & 0xC80000) {
                        const s32 hst = nm::view::WrestlerView(hit_w).state();
                        const u32 rel = static_cast<u32>(hst - 0x44);
                        if (rel < 8u) {
                            switch (hst) {
                            case 0x44:
                            case 0x48:
                            case 0x4A: {
                                nm::view::WrestlerView(hit_w).break_flags() = static_cast<u16>(nm::view::WrestlerView(hit_w).break_flags() | 0x10u);
                                const u8 ndf = static_cast<u8>(nm::view::WrestlerView(wrestler).dive_flags() | 0x20u);
                                nm::view::WrestlerView(wrestler).dive_flags() = ndf;
                                break;
                            }
                            case 0x45:
                            case 0x49:
                            case 0x4B: {
                                const s32 hts_off = nm::view::WrestlerView(hit_w).target_slot() * static_cast<s32>(off::Wrestler::kStride);
                                const u32 hts_w = kAddrWrestlers + static_cast<u32>(hts_off);
                                nm::view::WrestlerView(hts_w).break_flags() = static_cast<u16>(nm::view::WrestlerView(hts_w).break_flags() | 0x10u);
                                const u8 ndf = static_cast<u8>(nm::view::WrestlerView(wrestler).dive_flags() | 0x20u);
                                nm::view::WrestlerView(wrestler).dive_flags() = ndf;
                                break;
                            }
                            default:
                                nm::view::WrestlerView(hit_w).slide_steps() = static_cast<u16>(static_cast<u16>(nm::view::WrestlerView(hit_w).slide_steps()) + 0x1Eu);
                                break;
                            }
                        } else {
                            nm::view::WrestlerView(hit_w).slide_steps() = static_cast<u16>(static_cast<u16>(nm::view::WrestlerView(hit_w).slide_steps()) + 0x1Eu);
                        }
                    } else {
                        const u8 ndf2 = static_cast<u8>(df2 | 0xCu);
                        nm::view::WrestlerView(wrestler).dive_flags() = ndf2;
                        native::htm_dive_lands_on_man(static_cast<s32>(wrestler), static_cast<s32>(hit_w));
                    }
                } else {
                    knock_object_target(dt);
                }
                nm::view::WrestlerView(wrestler).phase() = static_cast<u32>(nm::view::WrestlerView(wrestler).phase()) + 1u;
            }
        } else {
            const s32 st2 = nm::view::WrestlerView(wrestler).state();
            const s32 is_7c_7d = (static_cast<u32>(st2 - 0x7C) < 2u) ? 1 : 0;
            if (is_7c_7d != 0) {
                const s32 dt = native::gla_find_strike_target(static_cast<s32>(wrestler), 0, 0xF);
                nm::view::WrestlerView(wrestler).dive_target() = dt;
                if (dt != -1) {
                    const s32 lt100 = (dt < 0x64) ? 1 : 0;
                    if (lt100 != 0) {
                        const s32 d_idx = nm::view::WrestlerView(wrestler).dive_target();
                        const u8 df13 = nm::view::WrestlerView(wrestler).dive_flags();
                        nm::view::WrestlerView(wrestler).dive_flags() = static_cast<u8>(df13 | 8u);
                        native::htm_dive_lands_on_man(static_cast<s32>(wrestler), static_cast<s32>(kAddrWrestlers + static_cast<u32>(d_idx) * off::Wrestler::kStride));
                    } else {
                        knock_object_target(dt);
                    }
                    nm::view::WrestlerView(wrestler).phase() = static_cast<u32>(nm::view::WrestlerView(wrestler).phase()) + 1u;
                }
            } else {
                const s32 dt = native::gla_find_strike_target(static_cast<s32>(wrestler), 0, 0xD);
                nm::view::WrestlerView(wrestler).dive_target() = dt;
                if (dt != -1) {
                    const s32 lt100 = (dt < 0x64) ? 1 : 0;
                    if (lt100 != 0) {
                        if (native::glc_man_meets_dive(static_cast<s32>(kAddrWrestlers + static_cast<u32>(dt) * off::Wrestler::kStride), static_cast<s32>(wrestler)) == 0) {
                            const s32 d_idx = nm::view::WrestlerView(wrestler).dive_target();
                            const u8 df13 = nm::view::WrestlerView(wrestler).dive_flags();
                            nm::view::WrestlerView(wrestler).dive_flags() = static_cast<u8>(df13 | 8u);
                            native::htm_dive_lands_on_man(static_cast<s32>(wrestler), static_cast<s32>(kAddrWrestlers + static_cast<u32>(d_idx) * off::Wrestler::kStride));
                        }
                    } else {
                        knock_object_target(dt);
                    }
                    nm::view::WrestlerView(wrestler).phase() = static_cast<u32>(nm::view::WrestlerView(wrestler).phase()) + 1u;
                }
            }
        }
        [[fallthrough]];
    }
    // Phase 3: flight and landing; decide the outcome for both wrestlers.
    case 3: {
        if (!(nm::view::WrestlerView(wrestler).dive_flags() & 8u)) {
            const s32 sl = nm::view::StepContextView(step_addr).slot();
            const s32 bit = *P<s32>(nm::addr::rw_slot_replay_bits + static_cast<u32>(sl * 4));
            nm::scene_word() = nm::scene_word() & ~bit;
        }
        const s32 df_b1 = static_cast<s32>(nm::view::WrestlerView(wrestler).dive_flags() & 2u);
        if (df_b1 == 0) {
            native::glc_check_dive_reach_contact(P<void>(wrestler), 0);
        }
        native::maf_step_dive_flight(static_cast<s32>(wrestler), target, 0);

        const s16 rem = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (rem > 0) {
            break;
        }

        if ((nm::view::WrestlerView(wrestler).area_bits() & 0x43u) == 0u) {
            nm::view::WrestlerView(wrestler).y() = 0.0f;
        } else {
                    nm::view::WrestlerView(wrestler).y() = 90.0f;
        }

        auto start_anim4_phase4 = [&]() {
            const s32 f5 = native::movex_anim(static_cast<s32>(wrestler), 4);
            native::ama_start_animation(static_cast<s32>(wrestler), f5, 1);
            nm::view::WrestlerView(wrestler).phase() = 4u;
        };

        auto start_anim3_phase5 = [&]() {
            const s32 f7 = native::movex_anim(static_cast<s32>(wrestler), 3);
            native::ama_start_animation(static_cast<s32>(wrestler), f7, 1);
            nm::view::WrestlerView(wrestler).phase() = 5u;
        };

        const u8 df7 = nm::view::WrestlerView(wrestler).dive_flags();
        const s32 df_b3 = static_cast<s32>(df7 & 8u);
        if ((df7 & 2u) == 0u) {
            native::wrs_finish_animation_file(static_cast<s32>(wrestler));
            const s32 b3_2 = static_cast<s32>(nm::view::WrestlerView(wrestler).dive_flags() & 8u);
            if (b3_2 != 0) {
                game::count_hit_stat_native(nm_arg<P<void>>(static_cast<s32>(wrestler)), nm_arg<P<void>>(target), nm_arg<u32>(0));
                native::wh_change_state(static_cast<s32>(wrestler), 0x30);
            } else {
                native::tfs_finish_dive(static_cast<s32>(wrestler));
            }
            break;
        }

        if (df_b3 == 0) {
            start_anim3_phase5();
            break;
        }

        const u32 dt_off = static_cast<u32>(nm::view::WrestlerView(wrestler).dive_target()) * off::Wrestler::kStride;
        const u32 hit_w = kAddrWrestlers + dt_off;
        const s32 b4 = static_cast<s32>(df7 & 0x10u);
        if (df7 & 4u) {
            start_anim4_phase4();
            break;
        }
        if (b4 != 0) {
            native::wh_change_state(static_cast<s32>(hit_w), 0x31);
            nm::view::WrestlerView(hit_w).phase() = 7;
            const s32 f8a_b0 = static_cast<s32>(nm::view::WrestlerView(hit_w).flags_8a() & 1u);
            nm::view::WrestlerView(hit_w).target_slot() = nm::view::StepContextView(step_addr).slot();
            bool do_p6 = false;
            if (f8a_b0 == 0) {
                const s32 mr2 = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
                const s32 w20 = *P<s32>(static_cast<u32>(mr2) + 0x20u);
                const s32 wb4 = w20 & 0x10;
                do_p6 = (wb4 != 0);
            }
            if (do_p6) {
                const s32 f3 = native::movex_anim(static_cast<s32>(wrestler), 2);
                native::ama_start_animation(static_cast<s32>(wrestler), f3, 1);
                nm::view::WrestlerView(wrestler).phase() = 6u;
            } else {
                start_anim3_phase5();
            }
            break;
        }

        const u32 mr = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
        const s32 df_b5 = static_cast<s32>(df7 & 0x20u);
        if (nm::view::MoveRecordView(mr).flags() & 0x200) {
            if (df_b5 != 0) {
                start_anim4_phase4();
                break;
            }
            const s32 sl3 = nm::view::StepContextView(step_addr).slot();
            if (sl3 != nm::view::WrestlerView(hit_w).partner_slot_c()) {
                nm::view::WrestlerView(hit_w).target_slot() = sl3;
            }
            const s32 sl4 = nm::view::StepContextView(step_addr).slot();
            nm::view::WrestlerView(hit_w).link_slot() = sl4;
            const s32 mag = native::math_iabs(native::math_angle_difference(nm::view::WrestlerView(wrestler).wanted_facing(), nm::view::WrestlerView(target).facing()));

            bool fall_63 = ((nm::view::WrestlerView(wrestler).dive_flags() & 1u) != 0u);
            if (!fall_63) {
                const s32 dt4 = nm::view::WrestlerView(wrestler).dive_target();
                const s32 ts = nm::view::StepContextView(step_addr).target_slot();
                fall_63 = (dt4 != ts);
            }
            if (!fall_63) {
                const u32 hf8a = nm::view::WrestlerView(hit_w).flags_8a();
                const s32 b0 = static_cast<s32>(hf8a & 1u);
                fall_63 = (b0 != 0);
            }
            if (!fall_63) {
                const s32 diff_m = mag - 0x2AB;
                const s32 in_rng = (static_cast<u32>(diff_m) < 0x2ABu) ? 1 : 0;
                fall_63 = (in_rng == 0);
            }

            if (fall_63) {
                native::wh_copy_move_to_other(static_cast<s32>(wrestler), static_cast<s32>(hit_w));
                const s32 b7 = static_cast<s32>(nm::view::WrestlerView(wrestler).dive_flags() & 0x80u);
                if (b7 != 0) {
                    const s32 dmg = nm::view::WrestlerView(hit_w).move_damage_scale();
                    const f64 d0 = static_cast<f64>(dmg);
                    const f64 d1 = d0 * nm::f64_1p25_8();
                    const s32 nd = LIFT_TRUNC_W_D(d1);
                    nm::view::WrestlerView(hit_w).move_damage_scale() = static_cast<s8>(nd);
                }
                native::wh_change_state(static_cast<s32>(hit_w), 0x63);
                start_anim4_phase4();
            } else {
                const s32 f4 = native::movex_anim(static_cast<s32>(wrestler), 1);
                native::ama_start_animation(static_cast<s32>(wrestler), f4, 1);
                nm::view::WrestlerView(wrestler).flags_80() = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_80() | 1u);
                nm::view::WrestlerView(wrestler).flags_88() = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_88() | 6u);
                nm::view::WrestlerView(target).flags_80() = static_cast<u16>(nm::view::WrestlerView(target).flags_80() | 1u);
                nm::view::WrestlerView(target).flags_88() = static_cast<u16>(nm::view::WrestlerView(target).flags_88() | 2u);
                const s32 ts4 = nm::view::StepContextView(step_addr).target_slot();
                nm::view::WrestlerView(wrestler).team_partner_slot() = ts4;
                game::count_hit_stat_native(nm_arg<P<void>>(static_cast<s32>(wrestler)), nm_arg<P<void>>(target), nm_arg<u32>(0));
                native::ama_set_wrestler_state(static_cast<s32>(wrestler), 0x44);
                native::ama_set_wrestler_state(target, 0x45);
                nm::view::WrestlerView(wrestler).phase() = 3u;
                nm::view::WrestlerView(target).phase() = 3;
            }
        } else {
            const s32 f6 = native::movex_anim(static_cast<s32>(wrestler), 1);
            native::ama_start_animation(static_cast<s32>(wrestler), f6, 1);
            if ((nm::view::WrestlerView(wrestler).dive_flags() & 0x20u) == 0u) {
                native::wh_copy_move_to_other(static_cast<s32>(wrestler), static_cast<s32>(hit_w));
                const s32 b7 = static_cast<s32>(nm::view::WrestlerView(wrestler).dive_flags() & 0x80u);
                if (b7 != 0) {
                    const s32 dmg = nm::view::WrestlerView(hit_w).move_damage_scale();
                    const f64 d0 = static_cast<f64>(dmg);
                    const f64 d1 = d0 * nm::f64_1p25_9();
                    const s32 nd = LIFT_TRUNC_W_D(d1);
                    nm::view::WrestlerView(hit_w).move_damage_scale() = static_cast<s8>(nd);
                }
                native::wh_change_state(static_cast<s32>(hit_w), 0x63);
                const s32 sl5 = nm::view::StepContextView(step_addr).slot();
                if (sl5 != nm::view::WrestlerView(hit_w).partner_slot_c()) {
                    nm::view::WrestlerView(hit_w).target_slot() = sl5;
                }
                nm::view::WrestlerView(hit_w).link_slot() = nm::view::StepContextView(step_addr).slot();
            }
            nm::view::WrestlerView(wrestler).phase() = 4u;
        }
        break;
    }
    // Phases 4-6: landing animations, contact checks and the final damage.
    case 4:
        native::glc_check_dive_reach_contact(P<void>(wrestler), 1);
        native::eng_push_out_of_walls(static_cast<s32>(wrestler), 0x40800000, 0, 0xFFFFE);
        native::maf_break_backstage_object_at_impact(static_cast<s32>(wrestler));
        native::maf_on_animation_ending(static_cast<s32>(step_addr), 0x80);
        break;
    case 5: {
        native::glc_check_dive_reach_contact(P<void>(wrestler), 1);
        native::eng_push_out_of_walls(static_cast<s32>(wrestler), 0x40800000, 0, 0xFFFFE);
        native::maf_break_backstage_object_at_impact(static_cast<s32>(wrestler));
        const s16 rem = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (rem <= 0) {
            native::wrs_finish_animation_file(static_cast<s32>(wrestler));
            native::tfs_finish_dive(static_cast<s32>(wrestler));
        }
        break;
    }
    case 6: {
        native::glc_check_dive_reach_contact(P<void>(wrestler), 1);
        native::eng_push_out_of_walls(static_cast<s32>(wrestler), 0x40800000, 0, 0xFFFFE);
        native::maf_break_backstage_object_at_impact(static_cast<s32>(wrestler));
        const s16 rem = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (rem <= 0) {
            native::wrs_set_current_move(static_cast<s32>(wrestler), 0x1A);
            native::wh_copy_move_to_other(static_cast<s32>(wrestler), static_cast<s32>(wrestler));
            const s32 b7 = static_cast<s32>(nm::view::WrestlerView(wrestler).dive_flags() & 0x80u);
            if (b7 != 0) {
                const s32 dmg = nm::view::WrestlerView(wrestler).move_damage_scale();
                const f64 d0 = static_cast<f64>(dmg);
                const f64 d1 = d0 * nm::f64_1p25_10();
                const s32 nd = LIFT_TRUNC_W_D(d1);
                nm::view::WrestlerView(wrestler).move_damage_scale() = static_cast<s8>(nd);
            }
            native::cfg_apply_move_damage(target, static_cast<s32>(wrestler));
            native::wrs_finish_animation_file(static_cast<s32>(wrestler));
            native::gcf_state_after_animation(static_cast<s32>(wrestler));
        }
        break;
    }
    }
}


} // namespace native

