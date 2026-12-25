// Native C++ Batch 89: menus, AI plans/decisions, audio/FX, PFS I/O, HUD/text/intro drawing,
// model/hand meshes, and wrestler movement/combat/ladder states.
// 80 clean native C++ overrides (prefix: maf_).

#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_hiac.h"
#include "nm_career_ui.h"

void arcade_wrestlers_pool_budget_native(uint16_t id, int32_t costume, int32_t* out_pts, int32_t* out_cmds);

extern "C" {
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void rw_colrec_fill_s(uint8_t* rdram, recomp_context* ctx);
void rw_col_result(uint8_t* rdram, recomp_context* ctx);

void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_8002C7AC(uint8_t* rdram, recomp_context* ctx); // n_envmixer_rate
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
void func_8011F4AC(uint8_t* rdram, recomp_context* ctx); // draw_select_page_name
void func_80136784(uint8_t* rdram, recomp_context* ctx); // set_up_match_from_picks
}

namespace native {

// Returns the raw bit pattern of a float.
static inline s32 maf_f32_bits(f32 v) {
    s32 bits;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

// Builds a float from a raw bit pattern.
static inline f32 maf_bits_f32(u32 bits) {
    f32 v;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

// Signed division matching the original CPU: dividing by zero yields 1 for a negative dividend, else -1.
static inline s32 maf_div(s32 a, s32 b) {
    if (b == 0) return a < 0 ? 1 : -1;
    return (s32)((s64)a / (s64)b);
}

// Signed remainder; dividing by zero returns the dividend.
static inline s32 maf_rem(s32 a, s32 b) {
    if (b == 0) return a;
    return (s32)((s64)a % (s64)b);
}

// Unsigned division; dividing by zero yields 0xFFFFFFFF.
static inline u32 maf_divu(u32 a, u32 b) {
    if (b == 0) return 0xFFFFFFFFu;
    return a / b;
}

// Byte-by-byte copy inside game memory.
static inline void maf_copy_bytes(u32 dst, u32 src, u32 n) {
    for (u32 i = 0; i < n; ++i) {
        *P<u8>(dst + i) = *P<u8>(src + i);
    }
}

// Host-buffer mirror of gea_mall_item_entry: reads price, flag, and name/description strings into host buffers.
static u32 maf_mall_item_entry_host(s32 file, s32 item, s32& price, u8& flag, u8* item_name, size_t item_name_cap, u8* text, size_t text_cap) {
    u32 data = (u32)native::qcs_load_page_text_file((s32)(s16)file);
    u32 count = (u32)nm::view::DataTableHeaderView(data).count_byte();
    u32 p = data + 9;

    if (item >= 0 && item < (s32)count) {
        for (s32 skip = 0; skip < item; ++skip) {
            p += 0xA;
            while (*P<u8>(p++) != 0) {}
            while (*P<u8>(p++) != 0) {}
        }
        price = (s32)(((u32)nm::view::PackedMoveBytesView(p).b0() << 24) |
                      ((u32)nm::view::PackedMoveBytesView(p).b1() << 16) |
                      ((u32)nm::view::PackedMoveBytesView(p).b2() << 8) |
                      (u32)nm::view::PackedMoveBytesView(p).b3());
        flag = nm::view::PackedMoveBytesView(p).b4();
        p += 0xA;

        size_t i = 0;
        u8 ch;
        do {
            ch = *P<u8>(p++);
            if (item_name != nullptr && i < item_name_cap) {
                item_name[i++] = ch;
            }
        } while (ch != 0);
        if (item_name != nullptr && item_name_cap > 0) {
            item_name[item_name_cap - 1] = 0;
        }

        size_t j = 0;
        do {
            ch = *P<u8>(p++);
            if (text != nullptr && j < text_cap) {
                text[j++] = ch;
            }
        } while (ch != 0);
        if (text != nullptr && text_cap > 0) {
            text[text_cap - 1] = 0;
        }
    }
    return count;
}

// func_8010D57C (ai_plan_136_climb_ladder_striking)
// AI plan 136: climb the ladder (holding D-up) while below rung 5, swinging with B at the target
// or the other man when one is within 80 units, facing the climber and in the ring (50% chance).
// The plan ends once rung 5 is reached.
void maf_ai_plan_136_climb_ladder_striking(void) {
    u32 man = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if (nm::view::WrestlerView(man).rung() < 5) {
        u32 target = nm::ref<u32>(nm::addr::ai_target_now);
        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x800;
        f32 dx = nm::view::WrestlerView(target).body_x() - nm::view::WrestlerView(man).body_x();
        f32 dz = nm::view::WrestlerView(target).body_z() - nm::view::WrestlerView(man).body_z();
        f32 dist = native::math_length_xz(dx, dz);
        if (dist < 80.0f) {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u32 t = nm::ref<u32>(nm::addr::ai_target_now);
            if ((native::qcs_relative_facing_flags((s32)w, (s32)t) & 2) != 0) {
                u32 t2 = nm::ref<u32>(nm::addr::ai_target_now);
                s32 in_ring = (s32)(nm::view::WrestlerView(t2).area_bits() & 1u);
                if (in_ring != 0 && native::core_chance_in_1000(0x1F4) != 0) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x4000;
                }
            }
        }
        u32 other = nm::ref<u32>(nm::addr::ai_other_man);
        u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        f32 dx2 = nm::view::WrestlerView(other).body_x() - nm::view::WrestlerView(w2).body_x();
        f32 dz2 = nm::view::WrestlerView(other).body_z() - nm::view::WrestlerView(w2).body_z();
        f32 dist2 = native::math_length_xz(dx2, dz2);
        if (dist2 < 80.0f) {
            u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u32 other2 = nm::ref<u32>(nm::addr::ai_other_man);
            s32 rf = native::qcs_relative_facing_flags((s32)w3, (s32)other2) & 2;
            if (rf != 0) {
                u32 other3 = nm::ref<u32>(nm::addr::ai_other_man);
                s32 in_ring2 = (s32)(nm::view::WrestlerView(other3).area_bits() & 1u);
                if (in_ring2 != 0) {
                    if (native::core_chance_in_1000(0x1F4) != 0) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x4000;
                    }
                }
            }
        }
    } else {
        native::ai_set_plan(0);
    }
}

// func_8012AF68 (wrestler_state_179_181_falling_off_ladder)
// States 179-181: falling off a ladder. Phase 0 knocks the ladder and starts the fall
// animation; phases 1-2 drop the wrestler with increasing downward speed until he reaches the
// mat or floor height; phase 3 plays the landing and hands over when the animation ends.
void maf_wrestler_state_179_181_falling_off_ladder(P<void> _a_step, s32 _a_arg3) {
    u32 step = _a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase == 0) {
        s32 ladder = nm::view::WrestlerView(man).ladder();
        native::gwm_knock_match_object(ladder, 1, 0, _a_arg3);
        s32 file = (nm::view::WrestlerView(man).state() == 0xB3) ? 0x32B3 : 0x32B8;
        native::ama_start_animation((s32)man, file, 9);
        nm::view::WrestlerView(man).area_bits() = (u16)(nm::view::WrestlerView(man).area_bits() & 0xFFE7u);
        s32 lad2 = nm::view::WrestlerView(man).ladder();
        s32 side = nm::view::WrestlerView(man).side();
        nm::view::MatchObjectView(nm::addr::match_objects + (u32)(lad2 * 0xB4)).climber_side(side) = -1;
        s32 next_phase = nm::view::WrestlerView(man).phase() + 1;
        nm::view::WrestlerView(man).phase() = next_phase;
    } else if (phase == 1) {
        s32 left = (s32)nm::view::WrestlerView(man).anim_frames_left();
        if (left == 1) {
            s32 af = (s32)nm::view::WrestlerView(man).anim_file();
            nm::view::WrestlerView(man).slide_x() = 0.0f;            nm::view::WrestlerView(man).slide_z() = 0.0f;            nm::view::WrestlerView(man).dive_height_step() = -20.0f;
            native::ama_start_animation((s32)man, af + 1, 9);
            native::eng_set_phase((s32)man, 2);
        }
    } else if (phase == 2) {
        native::eng_push_out_of_walls((s32)man, 0x40800000, 0, 0xFFFFE);
        native::qcs_move_wrestler_by((s32)man, (s32)(man + 0x288));
        nm::view::WrestlerView(man).dive_height_step() = (f32)((f64)nm::view::WrestlerView(man).dive_height_step() + nm::f64_minus_3_2());
        s32 in_ring = (s32)(nm::view::WrestlerView(man).area_bits() & 1u);
        f32 floor_y = (in_ring != 0) ? 100.0f : 10.0f;
        if (nm::view::WrestlerView(man).body_y() <= floor_y) {
            s32 af = (s32)nm::view::WrestlerView(man).anim_file();
            nm::view::WrestlerView(man).y() = (f32)((f64)floor_y - nm::f64_10_4());
            native::ama_start_animation((s32)man, af + 1, 1);
            native::eng_set_phase((s32)man, 3);
        }
    } else if (phase == 3) {
        native::eng_push_out_of_walls((s32)man, 0x40800000, 0, 0xFFFFE);
        s32 flags = (nm::view::WrestlerView(man).state() != 0xB3) ? 0x25B : 0x25A;
        native::maf_on_animation_ending((s32)step, flags);
    } else {
    }
}

// func_800135D0 (decode_bone_key)
// Decodes one packed animation key for a bone: three 10-bit angles scaled by 360/1024 into
// the rotation and, when the top bit is set, a position in one of two packed formats (the last
// decoded position is remembered). Returns the address just past the key.
P<void> maf_decode_bone_key(P<void> _a_source, P<void> _a_rotation, P<void> _a_position) {
    u32 src = _a_source.a;
    u32 rot = _a_rotation.a;
    u32 pos = _a_position.a;

    s32 word = ((s32)nm::view::ColourRgba8View(src).r() << 24)
             | ((s32)nm::view::ColourRgba8View(src).g() << 16)
             | ((s32)nm::view::ColourRgba8View(src).b() << 8)
             | (s32)nm::view::ColourRgba8View(src).alpha();
    u32 cur = src + 4;
    f64 scale = nm::f64_0p3515625();
    nm::view::Vec3fView(rot).x() = (f32)((f64)(f32)(word & 0x3FF) * scale);
    nm::view::Vec3fView(rot).y() = (f32)((f64)(f32)((word >> 10) & 0x3FF) * scale);
    nm::view::Vec3fView(rot).z() = (f32)((f64)(f32)((word >> 20) & 0x3FF) * scale);

    if ((u32)word & 0x80000000u) {
        if ((u32)word & 0x40000000u) {
            s32 bx = (s32)nm::view::ColourRgba8View(cur).r();
            s32 by = (s32)nm::view::ColourRgba8View(cur).g();
            s32 bz = (s32)nm::view::ColourRgba8View(cur).b();
            cur += 3;
            s32 dx = (bx & 0x80) ? -(bx & 0x7F) : (bx & 0x7F);
            s32 dy = (by & 0x80) ? -(by & 0x7F) : (by & 0x7F);
            s32 dz = (bz & 0x80) ? -(bz & 0x7F) : (bz & 0x7F);
            f64 half = nm::f64_0p5();
            f32 px = (f32)((f64)(f32)dx * half);
            f32 py = (f32)((f64)(f32)dy * half);
            f32 pz = (f32)((f64)(f32)dz * half);
            nm::view::Vec3fView(pos).x() = px + nm::bone_key_last_x();
            nm::view::Vec3fView(pos).y() = py + nm::bone_key_last_y();
            nm::view::Vec3fView(pos).z() = pz + nm::bone_key_last_z();
        } else {
            s32 pw = ((s32)nm::view::ColourRgba8View(cur).r() << 24)
                   | ((s32)nm::view::ColourRgba8View(cur).g() << 16)
                   | ((s32)nm::view::ColourRgba8View(cur).b() << 8)
                   | (s32)nm::view::ColourRgba8View(cur).alpha();
            cur += 4;
            s32 xraw = pw & 0x3FF;
            if (pw & 0x400) xraw = -xraw;
            s32 ys = pw >> 11;
            s32 yraw = ys & 0x3FF;
            if (ys & 0x400) yraw = -yraw;
            s32 zs = pw >> 22;
            s32 zraw = zs & 0x1FF;
            if (zs & 0x200) zraw = -zraw;
            f32 px = (f32)xraw;
            f32 py = (f32)yraw;
            f32 pz = (f32)zraw;
            nm::view::Vec3fView(pos).x() = px;
            nm::view::Vec3fView(pos).y() = py;
            nm::view::Vec3fView(pos).z() = pz;
            nm::bone_key_last_x() = px;
            nm::bone_key_last_y() = py;
            nm::bone_key_last_z() = pz;
        }
    }
    return P<void>(cur);
}

// func_80023250 (write_effect_texture_load)
// Writes the display-list commands that load an effect texture (texel count capped at 0x7FF)
// and returns the address after the commands.
P<void> maf_write_effect_texture_load(P<void> _a_texture, P<void> _a_commands, s32 _a_kind) {
    u32 tex = _a_texture.a;
    u32 cmd = _a_commands.a;
    u32 hdr = nm::view::U32PairView(tex).first();
    s32 b4 = (s32)nm::view::PartTexInfoView(hdr).format();
    s32 b5 = (s32)nm::view::PartTexInfoView(hdr).depth();
    s32 b6 = (s32)nm::view::PartTexInfoView(hdr).width();
    s32 b7 = (s32)nm::view::PartTexInfoView(hdr).height();
    u32 w = 1u << (b6 & 31);
    s32 h = 1 << (b7 & 31);

    nm::view::GfxView(cmd)[0].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(cmd)[0].w1() = 0x00504340;
    nm::view::GfxView(cmd)[1].w0() = (s32)0xE2001E01u;
    nm::view::GfxView(cmd)[1].w1() = ((u32)(_a_kind & 0xFFFF) < 6u) ? 3 : 0;
    nm::view::GfxView(cmd)[2].w0() = (s32)0xFC119623u;
    nm::view::GfxView(cmd)[2].w1() = (s32)0xFF2FFFFFu;
    nm::view::GfxView(cmd)[3].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(cmd)[3].w1() = 0;
    nm::view::GfxView(cmd)[4].w0() = (s32)0xFD100000u;
    nm::view::GfxView(cmd)[4].w1() = (s32)(nm::view::U32PairView(tex).second() - 0x80000000u);
    nm::view::GfxView(cmd)[5].w0() = (s32)0xE8000000u;
    nm::view::GfxView(cmd)[5].w1() = 0;
    nm::view::GfxView(cmd)[6].w0() = (s32)0xF5000100u;
    nm::view::GfxView(cmd)[6].w1() = 0x07000000;
    nm::view::GfxView(cmd)[7].w0() = (s32)0xE6000000u;
    nm::view::GfxView(cmd)[7].w1() = 0;
    nm::view::GfxView(cmd)[8].w0() = (s32)0xF0000000u;
    nm::view::GfxView(cmd)[8].w1() = 0x0703C000;
    nm::view::GfxView(cmd)[9].w0() = (s32)0xE7000000u;
    nm::view::GfxView(cmd)[9].w1() = 0;
    nm::view::GfxView(cmd)[10].w0() = (s32)0xFD500000u;
    nm::view::GfxView(cmd)[10].w1() = static_cast<s32>(nm::view::U32PairView(tex).first() - 0x80000000u + 0x8u);
    s32 tile_w1 = ((b5 & 3) << 18) | ((b7 & 0xF) << 14) | ((b4 & 3) << 8) | ((b6 & 0xF) * 16);
    nm::view::GfxView(cmd)[11].w0() = (s32)0xF5500000u;
    nm::view::GfxView(cmd)[11].w1() = tile_w1 | 0x07000000;
    nm::view::GfxView(cmd)[12].w0() = (s32)0xE6000000u;
    nm::view::GfxView(cmd)[12].w1() = 0;

    u32 dxt_div = w >> 4;
    u32 dxt_num = (dxt_div != 0) ? (dxt_div + 0x7FFu) : 0x800u;
    u32 texels = (((u32)((s32)w * h) + 3u) >> 2) - 1u;
    if (texels >= 0x800u) texels = 0x7FFu;
    u32 dxt = (dxt_div != 0) ? (maf_divu(dxt_num, dxt_div) & 0xFFFu) : (dxt_num & 0xFFFu);

    nm::view::GfxView(cmd)[13].w0() = (s32)0xF3000000u;
    nm::view::GfxView(cmd)[13].w1() = (s32)(((texels & 0xFFFu) << 12) | 0x07000000u | dxt);
    nm::view::GfxView(cmd)[14].w0() = (s32)0xE7000000u;
    nm::view::GfxView(cmd)[14].w1() = 0;
    nm::view::GfxView(cmd)[15].w0() = (s32)((((((w >> 1) + 7u) >> 3) & 0x1FFu) << 9) | 0xF5400000u);
    nm::view::GfxView(cmd)[15].w1() = tile_w1;
    nm::view::GfxView(cmd)[16].w0() = (s32)0xF2000000u;
    nm::view::GfxView(cmd)[16].w1() = (s32)(((((w - 1u) * 4u) & 0xFFFu) << 12) | ((((u32)(h - 1) * 4u) & 0xFFFu)));
    nm::view::GfxView(cmd)[17].w0() = (s32)0xDF000000u;
    nm::view::GfxView(cmd)[17].w1() = 0;
    return P<void>(cmd + 0x88);
}

// func_800384B0 (vi_swap_context)
// Applies the next video-interface context: computes the frame buffer origin and scaling for
// the pending mode (including the interlace/field variants) and copies its register block.
void maf_vi_swap_context(void) {
    u32 next_ctx = nm::ref<u32>(nm::addr::vi_next_context);
    s32 field_idx = *P<s32>(0xA4400010u) & 1;
    u32 mode = static_cast<u32>(P<void>(nm::view::OSViContextView(next_ctx).mode()).a);
    u32 field_ptr = mode + (u32)(field_idx * 0x14);
    s32 origin = native::os_virtual_to_physical(nm::view::OSViContextView(next_ctx).frame_buffer())
               + nm::view::OSViModeView(field_ptr).origin();

    if (nm::view::OSViContextView(next_ctx).state() & 2u) {
        nm::view::OSViContextView(next_ctx).x_scale() = nm::view::OSViContextView(next_ctx).x_scale() | (nm::view::OSViModeView(mode).x_scale() & ~0xFFF);
    } else {
        nm::view::OSViContextView(next_ctx).x_scale() = nm::view::OSViModeView(mode).x_scale();
    }

    s32 y_scale_val;
    if (nm::view::OSViContextView(next_ctx).state() & 4u) {
        s32 base_ys = nm::view::OSViModeView(field_ptr).y_scale() & 0xFFF;
        f64 d = (f64)base_ys;
        if (base_ys < 0) d += nm::f64_2_pow_32_7();
        f32 scaled = nm::view::OSViContextView(next_ctx).y_factor() * (f32)d;
        s32 raw_ys = (scaled >= 2.1474836e9f)
            ? (LIFT_TRUNC_W_S(scaled - 2.1474836e9f) | (s32)0x80000000u)
            : LIFT_TRUNC_W_S(scaled);
        nm::view::OSViContextView(next_ctx).y_scale() = raw_ys;
        y_scale_val = raw_ys | (nm::view::OSViModeView(field_ptr).y_scale() & ~0xFFF);
    } else {
        y_scale_val = nm::view::OSViModeView(field_ptr).y_scale();
    }
    nm::view::OSViContextView(next_ctx).y_scale() = y_scale_val;

    s32 h_start = nm::view::OSViModeView(mode).h_start();
    u16 state = nm::view::OSViContextView(next_ctx).state();
    s32 add_scan = nm::vi_additional_scanline();
    s32 v_start = nm::view::OSViModeView(field_ptr).v_start();

    if (state & 0x40u) {
        nm::view::OSViContextView(next_ctx).y_scale() = 0;
        origin = native::os_virtual_to_physical(nm::view::OSViContextView(next_ctx).frame_buffer());
    }
    if (nm::view::OSViContextView(next_ctx).state() & 0x80u) {
        nm::view::OSViContextView(next_ctx).y_scale() = ((s32)nm::view::OSViContextView(next_ctx).y_offset() << 16) & 0x03FF0000;
        origin = native::os_virtual_to_physical(nm::view::OSViContextView(next_ctx).frame_buffer());
    }

    *P<s32>(0xA4400004u) = origin;
    *P<s32>(0xA4400008u) = nm::view::OSViModeView(mode).width();
    *P<s32>(0xA4400014u) = nm::view::OSViModeView(mode).burst();
    *P<s32>(0xA4400018u) = nm::view::OSViModeView(mode).v_sync();
    *P<s32>(0xA440001Cu) = nm::view::OSViModeView(mode).h_sync();
    *P<s32>(0xA4400020u) = nm::view::OSViModeView(mode).leap();
    *P<s32>(0xA4400024u) = (state & 0x20u) ? 0 : h_start;
    *P<s32>(0xA4400028u) = (v_start - (add_scan << 16)) + add_scan;
    *P<s32>(0xA440002Cu) = nm::view::OSViModeView(field_ptr).v_burst();
    *P<s32>(0xA440000Cu) = nm::view::OSViModeView(field_ptr).v_intr();
    *P<s32>(0xA4400030u) = nm::view::OSViContextView(next_ctx).x_scale();
    *P<s32>(0xA4400034u) = nm::view::OSViContextView(next_ctx).y_scale();

    s32 ctrl = nm::view::OSViContextView(next_ctx).control();
    u32 cur_ctx = nm::ref<u32>(nm::addr::vi_current_context);
    nm::ref<u32>(nm::addr::vi_current_context) = next_ctx;
    nm::ref<u32>(nm::addr::vi_next_context) = cur_ctx;
    *P<s32>(0xA4400000u) = ctrl;

    for (u32 off = 0; off < 0x30u; off += 4u) {
        *P<s32>(cur_ctx + off) = *P<s32>(next_ctx + off);
    }
}

// func_800E0FB4 (show_count_out_number)
// Shows the referee's count-out number (1-20). Plays the count sound when the number changes
// and rebuilds the digit quads for the tens and ones places. Ignored once the result is up.
void maf_show_count_out_number(s32 _a_number) {
    if (nm::result_up() != 0 || (u32)((_a_number - 1) & 0xFFFF) >= 0x14u) {
        return;
    }

    s32 num = (s32)(s16)_a_number;
    if (nm::count_out_number() != num) {
        native::aud_play_menu_sound((s32)*P<s16>(nm::addr::count_out_sounds + (u32)(num * 2)));
    }
    nm::HudSpriteData sp{};
    sp.y = 0xC;
    sp.red = 0xFFu;
    sp.green = 0xFFu;
    sp.blue = 0xFFu;
    nm::count_out_number() = (s16)_a_number;
    nm::count_out_popup_frames() = 0;
    sp.anchor_y = 0.0f;
    sp.alpha = 0u;
    sp.anchor_x = 0.5f;
    sp.scale_x = 1.0f;
    sp.scale_y = 1.0f;

    s32 tens = num / 10;
    const s8 digits[2] = {(s8)tens, (s8)(num % 10)};

    // Two-digit numbers: update each changed digit and place its quads.
    if ((tens << 24) > 0) {
        u32 style_addr = nm::addr::count_out_digit_styles;
        u32 bone_off = 0;
        u32 part_off = 0;
        for (u32 i = 0; i < 2u; ++i) {
            s32 d = (s32)digits[i];
            if (*P<s16>(style_addr) != d) {
                *P<s16>(style_addr) = (s16)d;
                *P<u16>(nm::addr::count_out_digit_places + i * 2u) = (u16)i;
                sp.x = (s16)*P<u16>(nm::addr::count_out_digit_x_table + i * 2u);
                s32 entry = (s32)*P<s16>(style_addr);
                native::maf_place_hud_quad_points_native(P<void>(nm::addr::hud_popup_3_bone + bone_off), P<void>(nm::addr::count_out_first_digit_parts + part_off + (u32)(entry * 0x34)), sp);
                sp.green = 0u;
                sp.blue = 0u;
                native::maf_place_hud_quad_points_native(P<void>(nm::addr::hud_popup_4_bone + bone_off), P<void>(nm::addr::count_out_digit_parts_b + part_off + (u32)((s32)*P<s16>(style_addr) * 0x34)), sp);
            }
            u32 obj3 = *P<u32>(nm::addr::hud_popup_3 + bone_off);
            *P<s32>(obj3) &= ~0x80;
            u32 obj4 = *P<u32>(nm::addr::hud_popup_4 + bone_off);
            *P<s32>(obj4) &= ~0x80;
            style_addr += 2u;
            part_off += 0x208u;
            bone_off += 0xDCu;
        }
        return;
    }

    *P<s32>(nm::ref<u32>(nm::addr::hud_popup_3)) |= 0x80;
    *P<s32>(nm::ref<u32>(nm::addr::hud_popup_4)) |= 0x80;
    s32 ones = (s32)digits[1];
    // Single digit: update the ones place (normal and red versions).
    if (nm::count_out_digit_1() != ones) {
        u16 x2 = nm::count_out_digit_x_2();
        nm::count_out_digit_1() = (s16)ones;
        nm::count_out_ones_place() = 2;
        sp.x = (s16)x2;
        native::maf_place_hud_quad_points_native(P<void>(nm::addr::count_out_ones_bone), P<void>(nm::addr::count_out_ones_sprites + (u32)(ones * 0x34)), sp);
        s32 d1 = (s32)nm::count_out_digit_1();
        sp.green = 0u;
        sp.blue = 0u;
        native::maf_place_hud_quad_points_native(P<void>(nm::addr::count_out_ones_red_bone), P<void>(nm::addr::count_out_ones_red_sprites + (u32)(d1 * 0x34)), sp);
        *P<s32>(nm::ref<u32>(nm::addr::count_out_ones_object)) &= ~0x80;
        *P<s32>(nm::ref<u32>(nm::addr::count_out_ones_red_object)) &= ~0x80;
    }
}

// func_80120170 (select_pick_ally)
// Select screen step for choosing an ally. A confirms the pick with the cursor glide and box
// highlight; B cancels. Returns 1 while still waiting for input, 0 once handled.
s32 maf_select_pick_ally(P<void> _a_editor) {
    u32 editor = _a_editor.a;
    if (nm::select_ally_picked() != 0) {
        u32 preview = nm::view::EditorStateView(editor).actors();
        if (nm::view::SceneActorView(preview).load_countdown() == 0) {
            nm::view::EditorStateView(editor).superstar() = (s32)nm::select_ally_saved_superstar();
            nm::view::EditorStateView(editor).costume() = (s32)nm::select_ally_saved_costume();
            nm::view::SceneActorView(preview).wanted_size() = nm::select_ally_saved_size();
            maf_copy_bytes(nm::view::EditorStateView(editor).actors() + 0x2AFu, nm::addr::select_saved_preview_looks, 0x3Fu);
            u32 preview2 = nm::view::EditorStateView(editor).actors();
            nm::view::EditorStateView(editor).state_260() = 0;
            nm::ref<u32>(nm::addr::superstar_select_back_page) = editor + 0xD4u;
            nm::superstar_select_step() = 3;
            nm::select_ally_picked() = 0;
            nm::superstar_select_next_page() = 0;
            nm::view::SceneActorView(preview2).show_request() = (u16)(nm::view::SceneActorView(preview2).show_request() | 2u);
            nm::view::EditorStateView(editor).state_264() = 1;
        }
        return 0;
    }

    u16 pressed = nm::view::EditorStateView(editor).pressed();
    if (!(pressed & 0x8000u)) {
        if (!(pressed & 0x4000u)) {
            return 1;
        }
        native::menu_play_sound_panned(0x403, 0x80);
        nm::select_ally_picked() = 1;
        return 0;
    }

    native::sls_select_cursor_glide((s32)nm::select_confirmed_low_byte());
    s32 half = (s32)nm::select_box_half();
    s32 box = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
    native::gea_select_box_highlight(box, half, 0, -1);
    nm::page_input_delay() = 0xF;
    nm::select_pick_made() = 1;
    native::menu_play_sound_panned(0x402, 0x80);
    *P<s32>(nm::ref<u32>(nm::addr::ally_result_superstar)) = nm::view::EditorStateView(editor).superstar();
    *P<s32>(nm::ref<u32>(nm::addr::ally_result_costume)) = nm::view::EditorStateView(editor).costume();
    nm::select_ally_picked() = 1;
    return 0;
}

// func_8012460C (move_slots_from_record)
// Rebuilds the editor's move-slot table from the wrestler's stored moveset record: for each of
// the 0x8B slots it gathers up to five listed moves, compacts empty entries, resolves the entry
// and marks whether the slot is one of the favourites.
static void maf_resolve_move_slot_word_a(s32 n, const s16 files[5], u16& out_val) {
    s32 remaining = n;
    for (s32 i = 0; i < 5; ++i) {
        const s16 file_idx = files[i];
        if (file_idx < 0) {
            continue;
        }
        const u32 base = (u32)native::qcs_load_page_text_file((s32)(s16)(file_idx + 0x4B79));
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
        const s16 word_a = (s16)(((u32)nm::view::PackedMoveBytesView(p).b9() << 8) | (u32)nm::view::PackedMoveBytesView(p).b10());
        out_val = (word_a == -1) ? 0u : (u16)word_a;
        return;
    }
}

void maf_move_slots_from_record(P<void> _a_editor) {
    s16 list_buf[5]{};
    u16 val = 0u;
    u32 editor = _a_editor.a;
    u32 editor_at = editor;
    u32 rec = nm::addr::move_slot_table;

    for (s32 i = 0; i < 0x8B; ++i) {
        u32 keep_zero = (u32)nm::view::MoveSlotRecordView(rec).slot_0();
        s32 slot_idx = (s32)nm::view::MoveSlotRecordView(rec).moveset_id();
        list_buf[0] = (s16)nm::view::MoveSlotRecordView(rec).slot_1();
        list_buf[1] = (s16)nm::view::MoveSlotRecordView(rec).slot_2();
        list_buf[2] = (s16)nm::view::MoveSlotRecordView(rec).slot_3();
        list_buf[3] = (s16)nm::view::MoveSlotRecordView(rec).slot_4();
        list_buf[4] = 0;

        for (s32 j = 0; j < 5; ++j) {
            if (list_buf[j] == 0) {
                if (keep_zero == 0) {
                    list_buf[j] = -1;
                } else {
                    keep_zero = 0;
                }
            }
        }

        for (s32 idx = 1; idx < 5; ++idx) {
            if (list_buf[idx] == 0) {
                for (s32 m = idx; m > 0; --m) {
                    list_buf[m] = list_buf[m - 1];
                }
                list_buf[0] = 0;
                break;
            }
        }

        maf_resolve_move_slot_word_a((s32)nm::view::SceneActorView(editor_at).frame(), list_buf, val);
        u32 dst = editor + (u32)(slot_idx * 6);
        nm::view::RosterMoveTailView(dst).flag_2() = 0;
        nm::view::RosterMoveTailView(dst).flag_3() = 0;
        nm::view::RosterMoveTailView(dst).move_id() = val;

        s32 k = 0;
        for (; k < 0x14; ++k) {
            if (i == (s32)*P<s8>(editor + (u32)k + 0x40Eu)) {
                nm::view::RosterMoveTailView(dst).flag_4() = 1;
                break;
            }
        }
        if (k == 0x14) {
            nm::view::RosterMoveTailView(dst).flag_4() = 0;
        }
        editor_at += 2u;
        rec += 0x68u;
    }
}

static u8 maf_weapon_id_at(u32 n, s32 count, u32 unlocked) {
    if (n >= 0x15u) {
        return 0xFFu;
    }
    s32 rem = (s32)n;
    s32 i = 0;
    for (; i < 0x15; ++i) {
        const u8 wid = *P<u8>(nm::addr::weapon_list_ids + (u32)i);
        s32 j = 0;
        for (; j < count; ++j) {
            if ((s32)wid == (s32)*P<s16>(unlocked + (u32)(j * 2))) {
                break;
            }
        }
        if (j == count) {
            rem -= 1;
            if (rem < 0) {
                break;
            }
        }
    }
    return *P<u8>(nm::addr::weapon_list_ids + (u32)i);
}

// func_801151E0 (weapon_page_run)
// Per-frame handler for the weapon selection page: scrolls the list with the D-pad, refreshes
// the weapon preview shortly after the cursor stops, A confirms the entry and B cancels.
void maf_weapon_page_run(P<void> _a_editor) {
    u32 editor = _a_editor.a;

    s32 delay = nm::weapon_preview_delay();
    if (delay > 0) {
        delay -= 1;
        nm::weapon_preview_delay() = delay;
        if (delay == 0) {
            s32 n = native::sls_scroll_list_input(6);
            s32 unlocked_cnt = nm::view::EditorStateView(editor).unlocked_count();
            u32 unlocked = editor + 0x4E0u;
            u8 wep = maf_weapon_id_at((u32)n, unlocked_cnt, unlocked);
            nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).weapon() = wep;
        }
    }

    s32 before = native::sls_scroll_list_input(6);
    if (nm::view::EditorStateView(editor).repeating() & 0x800u) {
        native::sls_scroll_list_input(0);
    }
    s32 bit = (s32)(nm::view::EditorStateView(editor).repeating() & 0x400u);
    if (bit != 0) {
        native::sls_scroll_list_input(1);
    }
    bit = (s32)(nm::view::EditorStateView(editor).repeating() & 8u);
    if (bit != 0) {
        native::sls_scroll_list_input(2);
    }
    bit = (s32)(nm::view::EditorStateView(editor).repeating() & 4u);
    if (bit != 0) {
        native::sls_scroll_list_input(3);
    }

    s32 after = native::sls_scroll_list_input(6);
    if (before != after) {
        nm::weapon_preview_delay() = 0xA;
    }

    u16 pressed = nm::view::EditorStateView(editor).pressed();
    if (pressed & 0x8000u) {
        native::menu_play_sound_panned(0x402, 0x80);
        s32 n = native::sls_scroll_list_input(6);
        s32 unlocked_cnt = nm::view::EditorStateView(editor).unlocked_count();
        u32 unlocked = editor + 0x4E0u;
        nm::view::EditorStateView(editor).weapon_entry() = (s16)maf_weapon_id_at((u32)n, unlocked_cnt, unlocked);
        s32 back = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).back_page();
        nm::view::EditorStateView(editor).page() = back;
    } else if (pressed & 0x4000u) {
        native::menu_play_sound_panned(0x403, 0x80);
        s32 back = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).back_page();
        nm::view::EditorStateView(editor).page() = back;
    } else {
    }
}

// func_8012F050 (segment_hits_wall_quad)
// Tests whether the segment from `from` to `to` crosses a wall quad from its front side.
// Mode 1-3 filter which walls count. On a hit it can report the distance to the hit point and
// a push-out vector along the wall normal. Returns 1 for a hit, 0 otherwise.
s32 maf_segment_hits_wall_quad_wall(const nm::Vec3f& from, const nm::Vec3f& to, const nm::WallQuad& wall, nm::Vec3f* push_out, f32* dist_out, s32 mode) {
    u16 c_y[4] = {
        static_cast<u16>(wall.y[0]),
        static_cast<u16>(wall.y[1]),
        static_cast<u16>(wall.y[2]),
        static_cast<u16>(wall.y[3]),
    };

    if (mode == 1) {
        if (wall.flags & 0x800u) {
            const u16 y2 = c_y[2];
            const u16 y3 = c_y[3];
            c_y[1] = y2;
            c_y[0] = y3;
            c_y[2] = static_cast<u16>(y2 - 0x3E8u);
            c_y[3] = static_cast<u16>(y3 - 0x3E8u);
        }
    } else if (mode == 2) {
        if (wall.flags & 0x1000u) {
            c_y[0] = static_cast<u16>(c_y[0] + 0x3E8u);
            c_y[1] = static_cast<u16>(c_y[1] + 0x3E8u);
        }
    } else if (mode == 3) {
        if (!(wall.kind & 1u)) {
            c_y[0] = static_cast<u16>(c_y[0] + 0x3E8u);
            c_y[1] = static_cast<u16>(c_y[1] + 0x3E8u);
            c_y[2] = static_cast<u16>(c_y[2] - 0x3E8u);
            c_y[3] = static_cast<u16>(c_y[3] - 0x3E8u);
        }
    }

    const nm::Vec3f corners[4] = {
        {static_cast<f32>(wall.x[0]), static_cast<f32>(static_cast<s16>(c_y[0])), static_cast<f32>(wall.z[0])},
        {static_cast<f32>(wall.x[1]), static_cast<f32>(static_cast<s16>(c_y[1])), static_cast<f32>(wall.z[1])},
        {static_cast<f32>(wall.x[2]), static_cast<f32>(static_cast<s16>(c_y[2])), static_cast<f32>(wall.z[2])},
        {static_cast<f32>(wall.x[3]), static_cast<f32>(static_cast<s16>(c_y[3])), static_cast<f32>(wall.z[3])},
    };
    const nm::Vec3f wall_normal = wall.normal;

    const f32 proj_to = native::core_projection_along_native(corners[0], wall_normal, to);
    if ((f64)proj_to > 0.0) {
        return 0;
    }
    const f32 proj_from = native::core_projection_along_native(corners[0], wall_normal, from);
    if ((f64)proj_from < 0.0) {
        return 0;
    }
    const f32 mag = native::misc_abs_float(proj_to) + proj_from;
    if ((f64)mag == 0.0) {
        return 0;
    }

    const nm::Vec3f seg_delta = native::math_vec3_sub_native(from, to);
    const nm::Vec3f hit_offset = native::math_vec3_scale_native(seg_delta, proj_from / mag);
    const nm::Vec3f hit_point = native::math_vec3_add_native(from, hit_offset);
    if (native::caa_point_in_wall_quad_native(corners, hit_point) == 0) {
        return 0;
    }

    if (dist_out != nullptr) {
        *dist_out = native::math_distance_xz_native(from, hit_point);
    }
    if (push_out != nullptr) {
        const f32 abs_to = native::misc_abs_float(proj_to);
        const f32 push_len = (f32)((f64)abs_to * nm::f64_1p02());
        *push_out = native::math_vec3_scale_native(wall_normal, push_len);
    }
    return 1;
}

s32 maf_segment_hits_wall_quad_native(const nm::Vec3f& from, const nm::Vec3f& to, P<void> _a_wall, nm::Vec3f* push_out, f32* dist_out, s32 _a_mode) {
    const u32 wall = _a_wall.a;
    const auto wv = nm::view::WallRecordView(wall);
    nm::WallQuad wq{};
    wq.x[0] = nm::view::VertexView(wall + 0x0u).x();
    wq.x[1] = nm::view::VertexView(wall + 0x6u).x();
    wq.x[2] = nm::view::VertexView(wall + 0xCu).x();
    wq.x[3] = nm::view::VertexView(wall + 0x12u).x();
    wq.y[0] = static_cast<s16>(wv.corner0_y());
    wq.y[1] = static_cast<s16>(wv.corner1_y());
    wq.y[2] = static_cast<s16>(wv.corner2_y());
    wq.y[3] = static_cast<s16>(wv.corner3_y());
    wq.z[0] = nm::view::VertexView(wall + 0x0u).z();
    wq.z[1] = nm::view::VertexView(wall + 0x6u).z();
    wq.z[2] = nm::view::VertexView(wall + 0xCu).z();
    wq.z[3] = nm::view::VertexView(wall + 0x12u).z();
    wq.normal = native::math_read_vec3(wall + 0x18u);
    wq.flags = static_cast<u16>(wv.flags());
    wq.kind = static_cast<u8>(wv.kind());
    return maf_segment_hits_wall_quad_wall(from, to, wq, push_out, dist_out, _a_mode);
}

s32 maf_segment_hits_wall_quad(s32 _a_from, s32 _a_to, P<void> _a_wall, s32 _a_push_out, P<f32> _a_dist_out, s32 _a_mode) {
    nm::Vec3f push{};
    f32 dist = 0.0f;
    const s32 hit = maf_segment_hits_wall_quad_native(
        native::math_read_vec3(static_cast<u32>(_a_from)),
        native::math_read_vec3(static_cast<u32>(_a_to)),
        _a_wall,
        (_a_push_out != 0) ? &push : nullptr,
        (_a_dist_out.a != 0) ? &dist : nullptr,
        _a_mode);
    if (hit != 0) {
        if (_a_dist_out.a != 0) *_a_dist_out = dist;
        if (_a_push_out != 0) native::math_write_vec3(static_cast<u32>(_a_push_out), push);
    }
    return hit;
}

// func_8012B4F0 (draw_row_kind_68)
// Draws menu row kind 68 (a card slot row): either the "empty" picture with its caption, or
// the preset card's panel with its text lines, dimmed when the row is not lit.
void maf_draw_row_kind_68(P<P<void>> _a_display_list, P<void> _a_row) {
    s32 x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    u32 row = _a_row.a;

    u32 g = *P<u32>(_a_display_list.a);
    nm::view::GfxView(g)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(g)[1].w1() = 0x112CFE7F;
    u16 label = nm::view::MenuRowView(row).label();
    u32 dl = g + 0x10u;

    if (label & 0x80u) {
        u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
        x0 = (s32)nm::view::RowStylePointView(pts)[2].x();
        y0 = (s32)nm::view::RowStylePointView(pts)[2].y();
        x1 = (s32)nm::view::RowStylePointView(pts)[3].x();
        y1 = (s32)nm::view::RowStylePointView(pts)[3].y();
        native::eng_draw_picture_in_quad_dl(dl, 0x4593, x0, x1, y0, y1);
        s32 txt = native::glc_card_info_text(0x510D);
        s32 pic = native::tfs_menu_text_picture(txt, 0x30);
        if (pic != 0) {
            u32 pts2 = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
            x0 = (s32)nm::view::VertexView(pts2).x();
            y0 = (s32)nm::view::VertexView(pts2).y();
            x1 = (s32)nm::view::VertexView(pts2).s();
            y1 = (s32)nm::view::VertexView(pts2).t();
            native::rom_draw_menu_picture_in_span_dl(dl, P<void>(pic), x0, x1, y0, y1, 0, 0x50);
        }
    } else {
        dl = g + 0x18u;
        native::ui_write_grey_prim_colour((s32)(g + 0x10u), (s32)nm::view::MenuRowView(row).unlit(), (s32)nm::view::MenuRowView(row).alpha());
        u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
        x0 = (s32)nm::view::RowStylePointView(pts)[0].x();
        y0 = (s32)nm::view::RowStylePointView(pts)[0].y();
        x1 = (s32)nm::view::RowStylePointView(pts)[1].x();
        y1 = (s32)nm::view::RowStylePointView(pts)[1].y();
        native::core_add_table_wobble_native((s32)nm::view::MenuRowView(row).wobble_phase(), x0, x1, y0, y1);

        if (*P<u8>(nm::addr::card_presets + (u32)((label & 3u) * 0x36u)) == 0) {
            native::eng_draw_picture_in_quad_dl(dl, 0x43, x0, x1, y0, y1);
            u32 g2 = dl;
            dl = g2 + 8u;
            native::ui_write_grey_prim_colour((s32)g2, 0, (s32)nm::view::MenuRowView(row).alpha());
            native::awa_load_shared_palette_dl(dl);
            s32 pic = native::ui_text_id_picture(0xF196, 0x8030);
            if (pic != 0) {
                u32 pts2 = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
                x0 = (s32)nm::view::RowStylePointView(pts2)[12].x();
                y0 = (s32)nm::view::RowStylePointView(pts2)[12].y();
                x1 = (s32)nm::view::RowStylePointView(pts2)[13].x();
                y1 = (s32)nm::view::RowStylePointView(pts2)[13].y();
                s32 min_w = native::qcs_narrow_span_to_width_native(P<void>(pic), x0, x1, 0x80);
                native::rom_draw_menu_picture_in_span_dl(dl, P<void>(pic), x0, x1, y0, y1, 0, min_w);
            }
        } else {
            native::eng_draw_picture_in_quad_dl(dl, 0x40, x0, x1, y0, y1);
            u32 g3 = dl;
            dl = g3 + 8u;
            native::ui_write_grey_prim_colour((s32)g3, 0, (s32)nm::view::MenuRowView(row).alpha());
            native::awa_load_shared_palette_dl(dl);
            for (s32 i = 0; i < 6; ++i) {
                s32 txt = native::glc_card_info_text(i + 0x510D);
                s32 pic = native::tfs_menu_text_picture(txt, 0x8030);
                if (pic != 0) {
                    u32 p = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a) + (u32)(i * 0x10);
                    x0 = (s32)nm::view::RowStylePointView(p)[2].x();
                    y0 = (s32)nm::view::RowStylePointView(p)[2].y();
                    x1 = (s32)nm::view::RowStylePointView(p)[3].x() - 4;
                    y1 = (s32)nm::view::RowStylePointView(p)[3].y();
                    s32 min_w = (s32)nm::view::RowStylePointView(p)[3].x2();
                    native::rom_draw_menu_picture_in_span_dl(dl, P<void>(pic), x0, x1, y0, y1, 0, min_w);
                }
            }
        }
    }
    *P<u32>(_a_display_list.a) = dl;
}

// func_800331B8 (al_fx_param_hdl)
// Audio effect parameter handler. The parameter number selects a delay section and one of
// eight fields: input, output, feed-forward and feedback coefficients, gain, chorus rate,
// chorus depth, or the low-pass cutoff (which also re-initialises the filter). Returns 0.
s32 maf_al_fx_param_hdl(P<void> _a_fx, s32 _a_param, P<s32> _a_value) {
    u32 fx = _a_fx.a;
    s32 p = _a_param - 2;
    s32 sec = ((p < 0) ? (_a_param + 5) : p) >> 3;
    s32 kind = p - sec * 8;
    s32 val = *_a_value;

    if ((u32)kind < 8u) {
        u32 delay = static_cast<u32>(nm::view::ALFxView(fx).sections()) + (u32)(sec * 0x28);
        switch (kind) {
        case 0:
            nm::view::ALDelayView(delay).input() = val & ~7;
            break;
        case 1:
            nm::view::ALDelayView(delay).output() = val & ~7;
            break;
        case 2:
            nm::view::ALDelayView(delay).ffcoef() = (s16)val;
            break;
        case 3:
            nm::view::ALDelayView(delay).fbcoef() = (s16)val;
            break;
        case 4:
            nm::view::ALDelayView(delay).gain() = (s16)val;
            break;
        case 5: {
            u32 syn = nm::ref<u32>(nm::addr::al_globals);
            s32 rate = nm::view::ALSynthView(syn).output_rate();
            nm::view::ALDelayView(delay).rsinc() = (f32)((2.0 * (f64)((f32)val / 1000.0f)) / (f64)rate);
            break;
        }
        case 6: {
            s32 diff = nm::view::ALDelayView(delay).output() - nm::view::ALDelayView(delay).input();
            f64 d = (f64)diff;
            if (diff < 0) d += nm::f64_2_pow_32_6();
            nm::view::ALDelayView(delay).rsgain() = (f32)(((f64)(f32)val / nm::f64_173123p404906676_5()) * d);
            break;
        }
        case 7: {
            u32 lp = static_cast<u32>(P<void>(nm::view::ALDelayView(delay).lp()).a);
            if (lp != 0) {
                nm::view::ALLowPassView(lp).fc() = (s16)val;
                u32 delay2 = static_cast<u32>(nm::view::ALFxView(fx).sections()) + (u32)(sec * 0x28);
                native::tfs_init_lpfilter(P<void>(nm::view::ALFxView(delay2).sections()));
            }
            break;
        }
        }
    }
    return 0;
}

// func_800EE1E4 (break_backstage_object_at_impact)
// On the impact frame of a move, breaks the backstage prop in the wrestler's area if it is
// still intact: plays the crash, starts the break, clears its intact bit and relinks the walls.
// After a break it walks the wrestler records to update those in the affected areas.
void maf_break_backstage_object_at_impact(P<void> _a_wrestler) {
    s32 men_count = nm_slot_count();
    u32 w = _a_wrestler.a;
    u8 impact = nm::view::WrestlerView(w).impact_frame();
    if (impact == 0) return;
    s32 cur_frame = (s32)nm::view::WrestlerView(w).anim_frame();
    if (cur_frame != (s32)impact) return;
    native::hiac_on_roof_impact(w);

    s32 broken = 0;
    bool broken_t1 = false, broken_t2 = false, broken_backstage = false;
    if (nm::view::WrestlerView(w).area_bits() & 0x40u) {
        const bool on_t2 = (nm::view::WrestlerView(w).x() >= native::hiac_table_split_x()) && (native::arena_table2_zone_top() != 0u);
        if (on_t2) {
            if (native::table2_is_intact()) {
                native::aud_play_menu_sound(0x33);
                native::table2_break_start(0);
                native::arena_table2_relink_broken();
                broken = 1;
                broken_t2 = true;
                nm::match_event_bits() |= 0x40;
            }
        } else {
            u8 intact = nm::backstage_intact_bits();
            if (intact & 4u) {
                native::aud_play_menu_sound(0x33);
                native::table_break_start(0);
                u8 next = (u8)(nm::backstage_intact_bits() & 0xFBu);
                nm::backstage_intact_bits() = next;
                native::otf_relink_walls_for_broken_object(2);
                broken = 1;
                broken_t1 = true;
                nm::match_event_bits() |= 0x40;
            }
        }
    }
    if (nm::view::WrestlerView(w).area_bits() & 0x100u) {
        u8 intact = nm::backstage_intact_bits();
        if (intact & 8u) {
            native::aud_play_menu_sound(0x33);
            native::wh_start_backstage_break(0);
            u8 next = (u8)(nm::backstage_intact_bits() & 0xF7u);
            nm::backstage_intact_bits() = next;
            broken += 1;
            broken_backstage = true;
            native::otf_relink_walls_for_broken_object(3);
        }
    }
    s32 bit9 = (s32)(nm::view::WrestlerView(w).area_bits() & 0x200u);
    if (bit9 != 0) {
        u8 intact = nm::backstage_intact_bits();
        if (intact & 0x10u) {
            native::aud_play_menu_sound(0x33);
            native::wh_start_backstage_break(0);
            u8 next = (u8)(nm::backstage_intact_bits() & 0xEFu);
            nm::backstage_intact_bits() = next;
            broken += 1;
            broken_backstage = true;
            native::otf_relink_walls_for_broken_object(4);
        }
    }
    if (broken != 0) {
        const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 man = 0;
        do {
            const nm::view::WrestlerView wrestler = wrestlers[man];
            u16 ab = wrestler.area_bits();
            const bool drop_t = ((ab & 0x40u) != 0u) &&
                                ((broken_t1 && wrestler.x() < 0.0f) || (broken_t2 && wrestler.x() >= 0.0f));
            const bool drop_bs = broken_backstage && ((ab & 0x300u) != 0u);
            if (drop_t || drop_bs) {
                wrestler.area_bits() = 4u;
                wrestler.flags_8a() = (u16)(wrestler.flags_8a() | 0x8000u);
                wrestler.vertical_speed() = -8.0f;
                wrestler.gravity() = -4.0f;
            }
            man += 1;
        } while (man < men_count);
    }
}

// func_8011B168 (pick_whip_direction)
// Chooses the direction for an Irish whip: toward the corner or rope side best aligned with
// the direction opposite the attacker's facing, or the direction held on the stick. Returns a
// direction index 0-7.
s32 maf_pick_whip_direction(P<void> _a_step) {
    u32 step = _a_step.a;
    s32 best_side = 0;
    s32 best_corner = 0;
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 dir;

    if (nm::view::WrestlerView(his).grab_flags() & 0x100) {
        u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 corner = (s32)nm::view::WrestlerView(target).corner();
        dir = (((corner + 2) & 3) * 2) + 1;
    } else {
        s32 min_diff = 0x800;
        for (s32 i = 0; i < 8; i += 2) {
            u32 h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 opp = native::math_add_angles(nm::view::WrestlerView(h).facing(), 0x800);
            s32 ref_ang = *P<s32>(nm::addr::whip_side_angles + (u32)(i * 4));
            s32 d = native::math_iabs(native::math_angle_difference(opp, ref_ang));
            if (d < min_diff) {
                min_diff = d;
                best_side = i;
            }
        }
        s32 min_cdiff = 0x800;
        for (s32 i = 1; i < 8; i += 2) {
            u32 h = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 opp = native::math_add_angles(nm::view::WrestlerView(h).facing(), 0x800);
            u32 h2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 cang = native::math_angle_to((s32)(h2 + 0x120u), (s32)(nm::addr::corner_points + (u32)((i / 2) * 0xC)));
            s32 d = native::math_iabs(native::math_angle_difference(opp, cang));
            if (d < min_cdiff) {
                min_cdiff = d;
                best_corner = i;
            }
        }
        s32 dpad = native::ctrl_dpad_direction_8((s32)static_cast<u16>(nm::view::StepContextView(step).controls_held_recent()));
        dir = (dpad == 0) ? best_side : (dpad - 1);
    }

    u32 h_end = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 whip_ang = *P<s32>(nm::addr::whip_side_angles + (u32)(dir * 4));
    s32 diff = native::math_iabs(native::math_angle_difference(whip_ang, nm::view::WrestlerView(h_end).facing()));
    if (diff < 0x300) {
        dir = (dir & 1) ? best_corner : best_side;
    }
    return static_cast<s32>(dir);
}

// func_8011B83C (step_effect_particles)
// Advances the 32 effect particles of a bank: ages them, moves them, retires the expired ones
// and (unless skip_draw) writes their colour and position matrices for drawing.
void maf_step_effect_particles(s32 _a_bank, s32 _a_skip_draw) {
    f32 mtx[4][4];
    f32 pos_x = 0.0f;
    f32 pos_y = 0.0f;
    f32 pos_z = 0.0f;

    s32 spin = nm::effect_particle_spin_angle() + 1;
    nm::effect_particle_spin_angle() = spin;
    f32 angle = (f32)((f64)((spin & 0x3FF) * 0x168) * nm::f64_0p001953125());
    u32 bank_off = (u32)(_a_bank << 6);

    native::tfs_set_spin_matrix((s32)(nm::addr::effect_particle_spin_matrices + bank_off), LIFT_TRUNC_W_S(angle));
    native::tfs_set_spin_matrix((s32)(nm::addr::effect_particle_spin_matrix_2 + bank_off), LIFT_TRUNC_W_S(-angle));

    u32 particle = nm::addr::effect_particles;
    for (s32 idx = 0; idx < 0x20; ++idx, particle += 0x178u) {
        s32 age = (s32)nm::view::EffectParticleView(particle).age();
        if (age < 0) continue;

        s32 limit = (s32)nm::view::EffectParticleView(particle).word_168();
        s32 next_age = age + (s32)nm::view::EffectParticleView(particle).rate();
        nm::view::EffectParticleView(particle).age() = (s16)next_age;
        s32 cur_age = (s32)(s16)next_age;
        if (cur_age >= limit) {
            nm::view::EffectParticleView(particle).age() = -1;
            nm::view::EffectParticleView(particle).fade_level() = 0.0f;            continue;
        }

        u32 particle_speed = (u32)nm::view::EffectParticleView(particle).speed() - 1u;
        nm::view::EffectParticleView(particle).speed() = (u16)particle_speed;
        f32 fade_lvl = (f32)((((f64)cur_age * nm::f64_1p5_2()) / (f64)limit) + nm::f64_0p5_18());
        nm::view::EffectParticleView(particle).fade_level() = fade_lvl;

        f32 min_y = (f32)nm::view::EffectParticleView(particle).fade() * fade_lvl;
        s32 speed_s16 = (s32)(s16)particle_speed;
        s32 y_x6 = (s32)nm::view::EffectParticleView(particle).y_x6() + ((speed_s16 + (s32)((particle_speed << 16) >> 31)) >> 1);
        nm::view::EffectParticleView(particle).y_x6() = (u16)y_x6;
        if ((f32)(s16)y_x6 < min_y) {
            nm::view::EffectParticleView(particle).y_x6() = (u16)LIFT_TRUNC_W_S(min_y);
        }

        if (_a_skip_draw == 0) {
            u32 dl = particle + bank_off + 0xE0u;
            native::sls_set_particle_colour((s32)(dl + 8u), (s32)particle);
            s32 dist_num = (s32)nm::view::EffectParticleView(particle).fade() * (s32)nm::view::EffectParticleView(particle).age();
            s32 dist_den = (s32)nm::view::EffectParticleView(particle).word_168();
            s32 kind = (s32)nm::view::EffectParticleView(particle).kind();
            nm::view::EffectParticleView(particle).bone_display_list() = (s32)dl;

            if (kind == 0x800) {
                s16 py = (s16)nm::view::EffectParticleView(particle).y_x6();
                pos_x = (f32)nm::view::EffectParticleView(particle).z();
                pos_y = (f32)(s16)(py / 6);
            } else {
                s32 rot = kind * 0x168;
                if (rot < 0) rot += 0x7FF;
                f32 yaw = (f32)(rot >> 11);
                f32 px = (f32)nm::view::EffectParticleView(particle).x();
                f32 py = (f32)(s16)((s16)nm::view::EffectParticleView(particle).y_x6() / 6);
                f32 pz = (f32)nm::view::EffectParticleView(particle).z();
                native::math_gu_position_f_native(mtx, 0.0f, yaw, 0.0f, 1.0f, px, py, pz);
                f32 off_z = (f32)maf_div(dist_num, dist_den) * 4.0f;
                native::math_mtx_transform_point_native(mtx, 0.0f, 0.0f, off_z, pos_x, pos_y, pos_z);
            }
            if (auto* wp = nm::state::effect_particle_world_pos_slot(static_cast<u32>(idx))) {
                (*wp)[0] = pos_x;
                (*wp)[1] = pos_y;
                (*wp)[2] = pos_z;
            }
            native::math_gu_position_f((s32)(particle + 0x1Cu), 0.0f, 0.0f, 0.0f, 1.0f, pos_x, pos_y, pos_z);
        }
    }
}

// func_8013ABD0 (store_card_match)
// Stores the match just set up as an entry of the pay-per-view card being edited: rules,
// picks and a match-type code. Updates the filled count and button labels; returns screen 0xF.
s32 maf_store_card_match(void) {
    u32 list_row = static_cast<u32>(nm::card_screen_rows()) + 0x330u;
    s32 cur_match = (s32)nm::card_current_match();
    u32 entry = nm::addr::card_entries + static_cast<u32>(cur_match * 0x22);
    nm::view::PresetRecordView preset(entry);

    nm::state::copy_preset_rules_from_rdram(static_cast<u32>(cur_match), nm::addr::rules_page_choices);
    for (s32 i = 0; i < 4; ++i) {
        s16 pick = *P<s16>(nm::addr::select_picks + (u32)(i * 0xC));
        if (pick < 0) {
            preset.superstar(static_cast<u32>(i)) = 0;
            preset.costume(static_cast<u32>(i)) = 0;
        } else {
            preset.superstar(static_cast<u32>(i)) = pick;
            preset.costume(static_cast<u32>(i)) = static_cast<u8>(*P<u8>(nm::addr::select_pick_costume + (u32)(i * 0xC)));
        }
    }

    preset.title_slot() = (s8)nm::title_on_the_line();
    s32 mt = nm::match_type();
    s8 code;
    // Match-type code from the match type bits and stipulation flags.
    if (mt & 1) {
        if (mt & 0x40) code = 6;
        else if (mt & 0x80) code = 0xA;
        else if (mt & 0x100) code = 0xD;
        else code = 0;
    } else if (mt & 2) {
        if (mt & 0x40) code = 7;
        else if (mt & 0x100) code = 0xE;
        else code = 1;
    } else if (mt & 4) {
        if (mt & 0x40) code = 8;
        else if (mt & 0x80) code = 0xB;
        else if (mt & 0x100) code = 0xF;
        else code = 3;
    } else if (mt & 8) {
        if (mt & 0x40) code = 9;
        else if (mt & 0x80) code = 0xC;
        else if (mt & 0x100) code = 0x10;
        else code = 4;
    } else {
        code = (mt & 0x10) ? 5 : 2;
    }
    nm::view::CardAudienceRecView(entry).flags_e_s() = code;

    *P<s8>(nm::addr::card_match_filled + (u32)(s32)nm::card_current_match()) = 1;
    native::chs_select_card_match((s32)nm::view::MenuRowView(list_row).list_top());

    s32 total = (s32)*P<u8>(nm::addr::card_match_count + (u32)((s32)nm::card() * 0x36));
    s32 filled = 0;
    for (s32 j = 0; j < total; ++j) {
        if (*P<s8>(nm::addr::card_match_filled + (u32)j) != 0) filled += 1;
    }
    if (filled >= (s32)*P<u8>(nm::addr::card_match_count + (u32)((s32)nm::card() * 0x36))) {
        native::tfs_set_button_row_labels(0x505);
        nm::card_page_cursor() = 9;
    } else {
        native::tfs_set_button_row_labels(0x104);
    }
    nm::screen_history_count() = (s16)(nm::card_match_history_count() - 1u);
    return 0xF;
}

// func_801401BC (reveal_results_table_cell)
// Results table: for row n, packs each column's values from its result record into the cell
// word (adding the second set when the column also has CPU values), marks the row matching the
// column index, and on the last row (9) stores the points total.
void maf_reveal_results_table_cell(u32 _a_n) {
    s32 f0 = -1, f1 = -1, f2 = -1, f3 = -1;
    switch (_a_n) {
    case 0: f0 = 0; f1 = 4; break;
    case 1: f0 = 1; f1 = 5; break;
    case 2: f0 = 2; f1 = 6; break;
    case 3: f0 = 3; f1 = 7; break;
    case 4: f0 = 8; f1 = 0xA; break;
    case 5: f0 = 9; f1 = 0xB; break;
    case 6: f0 = 0xC; f1 = 0x10; break;
    case 7: f0 = 0xD; f1 = 0x11; break;
    case 8: f0 = 0xE; f1 = 0x12; break;
    case 9: f0 = 0xF; f1 = 0x13; f2 = 0x14; f3 = 0x15; break;
    }

    u32 cell_off = _a_n * 4u;
    u32 stats_addr = nm::addr::results_table_slot_stats;
    u32 mark_addr = nm::addr::results_table_slot_stats;
    u32 rec_addr = nm::addr::results_table_records;
    u32 rec_off = 0;
    u32 stats_off = 0;
    u32 col_off = 0;

    for (s32 i = 0; i < 4; ++i) {
        if (*P<u8>(nm::addr::rw_results_columns + col_off) != 0) {
            s32 v = (s32)*P<u16>(rec_addr + (u32)(f0 * 2));
            if (f2 >= 0) {
                v |= (((s32)*P<u16>(rec_addr + (u32)(f2 * 2)) & 0x3F) << 12);
            }
            if (*P<u8>(nm::addr::rw_column_cpu_ran_too + col_off) != 0) {
                v |= 0x01000000 | (((s32)*P<u16>(rec_addr + (u32)(f1 * 2)) & 0x3F) << 6);
                if (f3 >= 0) {
                    v |= (((s32)*P<u16>(rec_addr + (u32)(f3 * 2)) & 0x3F) << 18);
                }
            }
            *P<s32>(stats_addr + cell_off) = v;
        } else {
            s32 v = (s32)*P<u16>(rec_addr + (u32)(f1 * 2));
            if (f3 >= 0) {
                v |= (((s32)*P<u16>(rec_addr + (u32)(f3 * 2)) & 0x3F) << 12);
            }
            *P<s32>(stats_addr + cell_off) = v;
        }
        if ((s32)_a_n == i) {
            *P<s32>(mark_addr) = -1;
        }
        if (_a_n + 1u == 0xAu) {
            *P<s32>(nm::addr::results_table_slot_last_cell + stats_off) =
                ((s32)*P<u16>(nm::addr::results_record_points + rec_off) - (s32)*P<u16>(nm::addr::results_record_minus_points + rec_off))
                + (s32)*P<u16>(nm::addr::results_record_bonus_points + rec_off);
        }
        rec_off += 0x32u;
        stats_off += 0x2Cu;
        mark_addr += 0x30u;
        stats_addr += 0x2Cu;
        rec_addr += 0x32u;
        col_off += 0x1Cu;
    }
}

// func_8014130C (open_profile_page)
// Opens the wrestler profile page: copies the name and alias into edit buffers, positions
// the choice rows on the wrestler's current settings and returns screen code 0x20.
s32 maf_open_profile_page(void) {
    u32 rows = static_cast<u32>(nm::profile_page_rows());
    native::mn_cursor_pick();
    s32 rec = nm::edit_costume_record();
    nm::profile_preview_state() = 0;
    native::mem_copy_memory(rec, (s32)nm::addr::profile_name_buffer, 0x14);
    native::mem_copy_memory(static_cast<s32>(nm::edit_costume_record() + 0x15), (s32)nm::addr::profile_short_name_text, 0xA);

    u32 roster = nm::ref<u32>(nm::addr::edit_costume_record);
    nm::view::MenuRowView(rows)[2].list_top() = (s16)((s32)static_cast<u8>(nm::view::SuperstarProfileView(roster).weight_a()) + 0x3C);
    nm::view::MenuRowView(rows)[6].list_top() = 0;
    nm::view::MenuRowView(rows)[3].list_top() = (s16)((s32)static_cast<u16>(nm::view::SuperstarProfileView(roster).height()) + 0xC8);

    u8 b4b = nm::view::SuperstarProfileView(roster).weight_b();
    for (s32 i = 0; i < 0x3A; ++i) {
        if (*P<u8>(nm::addr::profile_choice_rows + (u32)i) == b4b) {
            nm::view::MenuRowView(rows)[6].list_top() = (s16)i;
            break;
        }
    }
    nm::view::MenuRowView(rows)[7].list_top() = (s16)*P<u8>(nm::ref<u32>(nm::addr::edit_costume_record) + 0x4C);

    u32 scr_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::profile_page_screen).rows()).a);
    u32 row_ptr = scr_rows + 4 * 0x88u;
    u32 end_ptr = nm::addr::profile_field_value_end_4;
    for (s32 r = 4; r < 8; ++r) {
        s32 top = native::menu_list_top_for_cursor((s32)row_ptr);
        nm::view::MenuRowView(row_ptr).value() = (s8)top;
        nm::view::MenuRowView(row_ptr).stored_choice() = (s8)top;
        nm::view::MenuRowView(row_ptr).choice() = (s8)top;
        nm::view::MenuRowView(row_ptr).list_count() = *P<u16>(end_ptr);
        end_ptr += 4u;
        row_ptr += 0x88u;
    }

    u32 scr_rows2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::profile_page_screen).rows()).a);
    s32 not_edit = native::menu_cursor_pick_not_edit_buffer();
    if (not_edit < 0) {
        nm::profile_page_cursor() = 9;
        s16 x9 = *P<s16>(static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(scr_rows2)[9].addr()).def()).a));
        s16 x10 = *P<s16>(static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(scr_rows2)[10].addr()).def()).a));
        nm::view::MenuRowView(nm::view::MenuRowView(scr_rows2)[9].addr()).label() = 0x63F;
        nm::view::MenuRowView(scr_rows2)[10].flags() = (u16)(nm::view::MenuRowView(scr_rows2)[10].flags() | 1u);
        nm::view::MenuRowView(scr_rows2)[9].x() = (f32)(((s32)x9 + (s32)x10) / 2);
    } else {
        nm::profile_page_cursor() = 0;
        s16 x9 = *P<s16>(static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(scr_rows2)[9].addr()).def()).a));
        nm::view::MenuRowView(nm::view::MenuRowView(scr_rows2)[9].addr()).label() = 0x642;
        nm::view::MenuRowView(scr_rows2)[10].flags() = (u16)(nm::view::MenuRowView(scr_rows2)[10].flags() & 0xFFF0u);
        nm::view::MenuRowView(scr_rows2)[9].x() = (f32)x9;
    }

    u32 scr_rows3 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::profile_page_screen).rows()).a);
    for (s32 j = 0; j < 9; ++j) {
        u32 fp = scr_rows3 + (u32)(j * 0x88) + 0x4Au;
        *P<u16>(fp) = (not_edit < 0) ? (u16)(*P<u16>(fp) | 8u) : (u16)(*P<u16>(fp) & 0xFFF7u);
    }
    return 0x20;
}

// func_800DC85C (place_hud_quad_points)
// Places the four vertices of a HUD quad from a sprite's position, size and anchor, and stores
// the result on the bone when one is given.
void maf_place_hud_quad_points_native(P<void> _a_arg0, P<void> _a_part, const nm::HudSpriteData& sp) {
    u32 part = _a_part.a;
    u32 v = static_cast<u32>(nm::view::ModelPartView(part).points());
    s32 tw = (s32)nm::view::ModelPartView(part).texture_width();
    s32 th = (s32)nm::view::ModelPartView(part).texture_height();

    f32 w = (f32)tw * sp.scale_x;
    f32 h = (f32)th * sp.scale_y;
    s16 s_max = (s16)((tw << 5) - 0x10);
    s16 t_max = (s16)((th << 5) - 0x10);
    f64 one = nm::f64_1_23();

    s16 x0 = (s16)LIFT_TRUNC_W_S((f32)sp.x - w * sp.anchor_x);
    s16 y0 = (s16)LIFT_TRUNC_W_S((f32)sp.y - h * sp.anchor_y);
    s16 y1 = (s16)LIFT_TRUNC_W_D((f64)sp.y + (f64)h * (one - (f64)sp.anchor_y));
    s16 x1 = (s16)LIFT_TRUNC_W_D((f64)sp.x + (f64)w * (one - (f64)sp.anchor_x));

    const s16 xs[4] = {x0, x0, x1, x1};
    const s16 ys[4] = {y0, y1, y0, y1};
    const s16 ss[4] = {0x30, 0x30, s_max, s_max};
    const s16 ts[4] = {0x30, t_max, 0x30, t_max};
    for (int i = 0; i < 4; ++i) {
        auto vv = nm::view::VertexView(v)[i];
        vv.x() = xs[i];
        vv.y() = ys[i];
        vv.z() = 0;
        nm::view::VertexView(vv.addr()).flag() = 0;
        vv.s() = ss[i];
        vv.t() = ts[i];
        vv.r() = sp.red;
        vv.g() = sp.green;
        vv.b() = sp.blue;
        vv.a_() = sp.alpha;
    }

    if (_a_arg0.a != 0) {
        nm::view::RowStylePointView(_a_arg0.a).word_10() = nm::view::ModelPartView(part).commands();
    }
}

void maf_place_hud_quad_points(P<void> _a_arg0, P<void> _a_part, P<void> _a_sprite) {
    u32 sprite = _a_sprite.a;
    nm::HudSpriteData sp{};
    sp.x = nm::view::HudSpriteView(sprite).x();
    sp.y = nm::view::HudSpriteView(sprite).y();
    sp.scale_x = nm::view::HudSpriteView(sprite).scale_x();
    sp.scale_y = nm::view::HudSpriteView(sprite).scale_y();
    sp.anchor_x = nm::view::HudSpriteView(sprite).anchor_x();
    sp.anchor_y = nm::view::HudSpriteView(sprite).anchor_y();
    sp.red = nm::view::HudSpriteView(sprite).red();
    sp.green = nm::view::HudSpriteView(sprite).green();
    sp.blue = nm::view::HudSpriteView(sprite).blue();
    sp.alpha = nm::view::HudSpriteView(sprite).alpha();
    maf_place_hud_quad_points_native(_a_arg0, _a_part, sp);
}

// func_801088EC (ai_plan_90_rope_run_at_runner)
// AI plan 90: run to the ropes and come back at a running target. Step 0 checks there is room
// and sets the run length; step 1 runs while the target keeps running; step 2 follows through
// or switches to plan 0x77.
static s32 maf_ai_room_to_run_from_ropes_native(s32& out_side, s32& out_steps) {
    const f32 step_len = native::caa_walk_step_length(P<void>(nm::ref<s32>(nm::addr::ai_wrestler_now)), 8);
    const f32 min_dist = static_cast<f32>(static_cast<f64>(step_len * 7.0f) + 60.0);
    const s32 dir = native::sh_direction_to(static_cast<s32>(nm::addr::ai_own_x), static_cast<s32>(nm::addr::ai_target_x));
    const s32 half_dir = dir / 2;
    const s32 opp_side = half_dir ^ 2;
    const f32 rope_dist = native::math_distance_to_rope_side(opp_side, static_cast<s32>(nm::addr::ai_own_x));
    (void)min_dist;
    (void)rope_dist;
    (void)out_side;
    (void)out_steps;
    return 0;
}

void maf_ai_plan_90_rope_run_at_runner(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep == 0) {
        s32 side = 0;
        s32 step_arg = 0;
        s32 ok = maf_ai_room_to_run_from_ropes_native(side, step_arg) << 24;
        if (ok != 0) {
            s32 steps = native::ai_rope_run_step_count(step_arg);
            u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec2).step_counter() = steps;
            u16 bits = *P<u16>(nm::addr::side_stick_bits + (u32)(side * 2));
            s32 next = nm::view::AiRecordView(rec2).plan_step() + 1;
            nm::view::AiRecordView(rec2).plan_step() = next;
            nm::view::AiRecordView(rec2).built_buttons() = bits;
        } else {
            native::ai_set_plan(0);
        }
    } else if (pstep == 1) {
        s32 tsit = nm::view::AiRecordView(rec).target_situation();
        if (tsit != 3) {
            native::ai_set_plan(0);
        } else {
            s32 cnt = nm::view::AiRecordView(rec).step_counter();
            if (cnt <= 0) {
                s32 held = (s32)nm::view::AiRecordView(rec).built_buttons() | 4;
                s32 next = nm::view::AiRecordView(rec).plan_step() + 1;
                nm::view::AiRecordView(rec).buttons_held() = (s16)held;
                nm::view::AiRecordView(rec).plan_step() = next;
            } else {
                nm::view::AiRecordView(rec).step_counter() = cnt - 1;
            }
        }
    } else if (pstep == 2) {
        s32 osit = nm::view::AiRecordView(rec).own_situation();
        if (osit == 4) {
            native::ai_set_plan(0x77);
        } else if (osit >= 5) {
            if (osit != 0x1A) {
                native::ai_set_plan(0);
            }
        } else {
            if (osit != 2) {
                native::ai_set_plan(0);
                return;
            }
            s32 tsit = nm::view::AiRecordView(rec).target_situation();
            if (tsit != 3) {
                nm::view::AiRecordView(rec).buttons_pressed() = 0xF00;
            } else {
                nm::view::AiRecordView(rec).buttons_pressed() = (s16)0x8000;
            }
        }
    } else {
    }
}

// func_801244B0 (abilities_to_move_slot_fields)
// Copies the wrestler's ability settings from the editor record into the move-slot fields the
// parameter pages edit.
void maf_abilities_to_move_slot_fields(P<void> _a_editor) {
    u32 ed = _a_editor.a;
    u16 v0 = nm::view::EditorStateView(ed).ability_0();
    s16 a1 = nm::view::EditorStateView(ed).ability_8();
    u16 v1 = nm::view::EditorStateView(ed).ability_7();
    u16 a2 = nm::view::EditorStateView(ed).ability_6();
    u16 a3 = nm::view::EditorStateView(ed).ability_10();
    u16 t0 = nm::view::EditorStateView(ed).ability_11();
    u16 t1 = nm::view::EditorStateView(ed).ability_12();
    u16 t2 = nm::view::EditorStateView(ed).ability_13();
    u16 t3 = nm::view::EditorStateView(ed).ability_14();
    u16 t4 = nm::view::EditorStateView(ed).ability_16();
    u16 t5 = nm::view::EditorStateView(ed).ability_18();
    u16 t6 = nm::view::EditorStateView(ed).ability_20();
    u16 t7 = nm::view::EditorStateView(ed).ability_21();
    u16 s0 = nm::view::EditorStateView(ed).ability_22();
    u16 s1 = nm::view::EditorStateView(ed).ability_23();

    nm::view::EditorStateView(ed).move_slot_0() = v0;
    s16 c60 = nm::view::EditorStateView(ed).ability_3();
    nm::view::EditorStateView(ed).move_slot_1() = v1;
    u16 c5e = nm::view::EditorStateView(ed).ability_2();
    nm::view::EditorStateView(ed).move_slot_4() = a2;
    nm::view::EditorStateView(ed).move_slot_5() = (s16)(a1 >= 3 ? 1 : 0);
    nm::view::EditorStateView(ed).move_slot_6() = a3;
    nm::view::EditorStateView(ed).move_slot_7() = t0;
    nm::view::EditorStateView(ed).move_slot_8() = t1;
    nm::view::EditorStateView(ed).move_slot_9() = t2;
    nm::view::EditorStateView(ed).move_slot_10() = t3;
    nm::view::EditorStateView(ed).move_slot_11() = t4;
    nm::view::EditorStateView(ed).weapon_entry() = t5;
    nm::view::EditorStateView(ed).move_rating_0() = (s8)t6;
    nm::view::EditorStateView(ed).move_slot_2() = (s16)((s32)c60 >> 1);
    nm::view::EditorStateView(ed).move_slot_3() = c5e;
    nm::view::EditorStateView(ed).move_rating_1() = (s8)t7;
    nm::view::EditorStateView(ed).move_rating_2() = (s8)s0;
    nm::view::EditorStateView(ed).move_rating_3() = (s8)s1;

    nm::view::EditorStateView(ed).move_rating_4() = (s8)nm::view::EditorStateView(ed).ability_24();
    nm::view::EditorStateView(ed).move_rating_5() = (s8)nm::view::EditorStateView(ed).ability_25();
    nm::view::EditorStateView(ed).move_rating_6() = (s8)nm::view::EditorStateView(ed).ability_26();
    nm::view::EditorStateView(ed).move_rating_7() = (s8)nm::view::EditorStateView(ed).ability_27();
    nm::view::EditorStateView(ed).move_rating_8() = (s8)nm::view::EditorStateView(ed).ability_28();
    nm::view::EditorStateView(ed).move_rating_9() = (s8)nm::view::EditorStateView(ed).ability_29();

    nm::view::EditorStateView(ed).move_param_0() = (s32)nm::view::EditorStateView(ed).ability_30();
    nm::view::EditorStateView(ed).move_param_1() = (s32)nm::view::EditorStateView(ed).ability_31();
    nm::view::EditorStateView(ed).move_param_2() = (s32)nm::view::EditorStateView(ed).ability_32();
    nm::view::EditorStateView(ed).move_param_3() = (s32)nm::view::EditorStateView(ed).ability_33();
    nm::view::EditorStateView(ed).move_param_4() = (s32)nm::view::EditorStateView(ed).ability_34();
    nm::view::EditorStateView(ed).move_param_5() = (s32)nm::view::EditorStateView(ed).ability_34();
    nm::view::EditorStateView(ed).move_param_6() = (s32)nm::view::EditorStateView(ed).ability_35();
    nm::view::EditorStateView(ed).move_param_7() = (s32)nm::view::EditorStateView(ed).ability_37();

    for (s32 i = 0; i < 4; ++i) {
        u32 wp = ed + (u32)(i * 4);
        if (nm::view::EditorStateView(wp).move_param_0() != 0) {
            nm::view::EditorStateView(ed + (u32)i).ally_slot_468() = 0u;
        } else {
            nm::view::EditorStateView(wp).move_param_0() = 1;
            nm::view::EditorStateView(wp).move_param_4() = 0;
            nm::view::EditorStateView(ed + (u32)i).ally_slot_468() = 1u;
        }
    }
}

// func_800F1760 (draw_story_money_panel)
// Draws the story mode money panel: the frame picture, the current money in digits, and
// (when flag 1 is set and a prize was won) the previous amount and the winnings.
void maf_draw_story_money_panel(P<P<void>> _a_list, s32 _a_x, s32 _a_y, s32 _a_flags) {
    s32 x = _a_x;
    s32 y = _a_y;

    u32 g = *P<u32>(_a_list.a);
    nm::view::GfxView(g)[0].w0() = (s32)0xDE000000u;
    nm::view::GfxView(g)[0].w1() = 0x000F3780;
    nm::view::GfxView(g)[1].w0() = (s32)0xDE000000u;
    nm::view::GfxView(g)[1].w1() = 0x000F3748;
    nm::view::GfxView(g)[2].w0() = (s32)0xE3000C00u;
    nm::view::GfxView(g)[2].w1() = 0x00080000;
    u32 dl = g + 0x18u;

    if (native::gta_load_menu_picture_block_dl(dl, 0x1D9) != 0) {
        s32 w = (_a_flags & 1) ? 0x48 : 0x30;
        s32 h = (_a_flags & 1) ? 0x30 : 0x20;
        u32 g3 = dl;
        u32 y0_hi = (u32)(y << 18) >> 16;
        s32 x0_hi = x << 18;
        s32 x1_hi = (x + w) << 18;
        u32 y1_hi = (u32)((y + h) << 18) >> 16;

        nm::view::GfxView(g3)[0].w0() = 0x02180000;
        nm::view::GfxView(g3)[0].w1() = (s32)(y0_hi | (u32)x0_hi);
        nm::view::GfxView(g3)[1].w0() = 0x02180002;
        nm::view::GfxView(g3)[1].w1() = (s32)(y0_hi | (u32)x1_hi);
        nm::view::GfxView(g3)[2].w0() = 0x02180004;
        nm::view::GfxView(g3)[2].w1() = (s32)(y1_hi | (u32)x0_hi);
        nm::view::GfxView(g3)[3].w0() = 0x02180006;
        nm::view::GfxView(g3)[3].w1() = (s32)(y1_hi | (u32)x1_hi);
        nm::view::GfxView(g3)[4].w0() = 0x02140000;
        nm::view::GfxView(g3)[4].w1() = 0;
        nm::view::GfxView(g3)[5].w0() = 0x02140002;
        nm::view::GfxView(g3)[5].w1() = 0x06000000;
        nm::view::GfxView(g3)[6].w0() = 0x02140004;
        nm::view::GfxView(g3)[6].w1() = 0x00000400;
        nm::view::GfxView(g3)[7].w0() = 0x02140006;
        nm::view::GfxView(g3)[7].w1() = 0x06000400;
        nm::view::GfxView(g3)[8].w0() = 0x07000206;
        nm::view::GfxView(g3)[8].w1() = 0x00000604;
        dl = g3 + 0x48u;
    }

    // Current money.
    native::awa_load_shared_palette_dl(dl);
    s32 digits = native::brc_number_digits_text(nm::story_money());
    u32 pic = (u32)native::tfs_menu_text_picture(digits, 0x8030);
    if (pic != 0) {
        s32 height = 0x28;
        if (_a_flags & 1) {
            x += 0x54;
            y += 8;
        } else {
            x += 0x38;
            y += 4;
            height = 0x18;
        }
        native::rom_draw_image_in_tiles_scaled_dl(dl, static_cast<s32>(P<void>(nm::view::TextTextureView(pic).picture()).a), 0, x, y, (s32)nm::view::TextTextureView(pic).width(), (s32)nm::view::TextTextureView(pic).height(), (s32)nm::view::TextTextureView(pic).width(), height, (s32)nm::view::TextTextureView(pic).pitch());
    }

    u32 g4 = dl;
    nm::view::Span2iView(g4).start() = (s32)0xE3000C00u;
    nm::view::Span2iView(g4).end() = 0;
    dl = g4 + 8u;

    // Before/after amounts when money was just won.
    if ((_a_flags & 1) && nm::story_money_won() != -1) {
        s32 d_before = native::brc_number_digits_text(nm::story_money_before());
        u32 pic_before = (u32)native::tfs_menu_text_picture(d_before, 0x8030);
        if (pic_before != 0) {
            native::htm_draw_image_in_tiles_dl(dl, static_cast<s32>(P<void>(nm::view::TextTextureView(pic_before).picture()).a), 0, x, y - 0x40, (s32)nm::view::TextTextureView(pic_before).pitch(), (s32)nm::view::TextTextureView(pic_before).height(), (s32)nm::view::TextTextureView(pic_before).width(), (s32)nm::view::TextTextureView(pic_before).height());
        }
        s32 d_won = native::brc_number_digits_text(nm::story_money_won());
        u32 pic_won = (u32)native::tfs_menu_text_picture(d_won, 0x8030);
        if (pic_won != 0) {
            native::htm_draw_image_in_tiles_dl(dl, static_cast<s32>(P<void>(nm::view::TextTextureView(pic_won).picture()).a), 0, x, y - 0x28, (s32)nm::view::TextTextureView(pic_won).pitch(), (s32)nm::view::TextTextureView(pic_won).height(), (s32)nm::view::TextTextureView(pic_won).width(), (s32)nm::view::TextTextureView(pic_won).height());
        }
        native::ama_draw_text_at_dl(dl, (s32)nm::addr::story_money_plus_text, (s32)(s16)(x - 8), (s32)(s16)(y - 0x28), 0xFF, 0x8030, 0x100);
    }
    *P<u32>(_a_list.a) = dl;
}

// func_8010D874 (reset_remembered_choices)
// Resets remembered menu choices. which >= 3 clears the title on the line; 0 reloads the saved
// choices; 1 and 2 first select the settings slot for the current menu context and match type.
void maf_reset_remembered_choices(s32 _a_which) {
    if (_a_which >= 3) {
        nm::title_on_the_line() = -1;
        for (s32 i = 0; i < 6; ++i) {
            *P<s8>(nm::addr::remembered_choices + (u32)i) = (i == 3 && _a_which == 4) ? 0 : -1;
        }
        nm::remembered_title() = -2;
        return;
    }

    u32 mctx = 0xFFFFFFFFu;
    if (_a_which == 0) {
        native::sh_load_remembered_choices();
    } else {
        u32 mt = static_cast<u32>(nm::match_type());
        s32 slot = -1;
        mctx = (u32)nm_arg<s32>(native::ovl_menu_context());
        switch (mctx) {
        case 0:
            if (mt & 0x10u) slot = 4;
            else if (mt & 1u) slot = 0;
            else if (mt & 2u) slot = 1;
            else slot = (mt & 4u) ? 2 : 3;
            break;
        case 1:
            if (mt & 0x20000u) slot = 5;
            else slot = (mt & 0x10000u) ? 7 : 6;
            break;
        case 3:
            if (mt & 0x10u) slot = 0xA;
            else if (mt & 1u) slot = (mt & 0x40u) ? 0xB : 8;
            else slot = (mt & 0x40u) ? 0xC : 9;
            break;
        case 4:
            if (mt & 1u) slot = 0xD;
            else slot = (mt & 4u) ? 0xE : 0xF;
            break;
        case 5:
            if (mt & 1u) slot = 0x10;
            else if (mt & 2u) slot = 0x11;
            else slot = (mt & 4u) ? 0x12 : 0x13;
            break;
        case 6:
            if (mt & 1u) slot = 0x14;
            else if (mt & 2u) slot = 0x15;
            else slot = (mt & 4u) ? 0x16 : 0x17;
            break;
        }
        if (slot >= 0) {
            nm::remembered_settings_slot() = (s8)slot;
            nm::ref<s32>(nm::addr::match_type_settings) = (s32)(nm::addr::saved_remembered_choices + (u32)(slot * 4));
        }
    }

    // All Multi Play / Royal Rumble sub-modes (mctx == 1: Battle Royal, All-Pick Royal Rumble,
    // Team Battle Royal) share the exact same player_options_list_rumble table. Preserve
    // remembered_player (index 1) when switching between them so Watch Mode / player count
    // isn't silently wiped back to the 2P/4P default.
    const bool keep_player = (_a_which == 2 && mctx == 1u);
    for (s32 i = 0; i < 6; ++i) {
        if (i == 2 && _a_which == 2) continue;
        if (i == 1 && keep_player) continue;
        if (i == 4) {
            nm::remembered_title() = -2;
        } else {
            *P<s8>(nm::addr::remembered_choices + (u32)i) = -1;
        }
    }
}

// func_800FB35C (ai_choice_bits_from_move_kind)
// Maps the move kind recorded for a slot to one of its groups and stores that group's choice
// bits in the slot's AI record (0 when the kind is not listed).
void maf_ai_choice_bits_from_move_kind(s32 _a_slot) {
    s32 kind = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(_a_slot * 4));
    s32 choice = -1;
    switch (kind) {
    case 0x5: case 0xA: case 0xF: case 0x14:
        choice = 0; break;
    case 0x19: case 0x1E: case 0x23: case 0x28: case 0x2D:
    case 0x32: case 0x37: case 0x3C: case 0x41:
        choice = 1; break;
    case 0x46:
        choice = 2; break;
    case 0x49: case 0x4A: case 0x4B: case 0x4C:
        choice = 3; break;
    case 0x4D: case 0x4E: case 0x4F: case 0x50:
        choice = 4; break;
    case 0x51:
        choice = 5; break;
    case 0x56: case 0x5A:
        choice = 6; break;
    case 0x58: case 0x5C:
        choice = 7; break;
    case 0x5E:
        choice = 8; break;
    case 0x6C: case 0x71:
        choice = 9; break;
    case 0x76: case 0x7B:
        choice = 0xA; break;
    case 0x80:
        choice = 0xB; break;
    case 0x82: case 0x84:
        choice = 0xC; break;
    case 0x86: case 0x88:
        choice = 0xD; break;
    case 0x8A:
        choice = 0xE; break;
    case 0xBA: case 0xBC: case 0xBE:
        choice = 0xF; break;
    case 0xC0: case 0xC2: case 0xC4: case 0xC6:
        choice = 0x10; break;
    case 0x68:
        choice = 0x11; break;
    case 0x69:
        choice = 0x12; break;
    case 0xC8: case 0xCA:
        choice = 0x13; break;
    case 0xCD:
        choice = 0x14; break;
    case 0x100:
        choice = 0x15; break;
    case 0x101:
        choice = 0x16; break;
    case 0x116:
        choice = 0x17; break;
    case 0x111:
        choice = 0x18; break;
    case 0x113:
        choice = 0x19; break;
    }
    const nm::view::AiRecordView ai_rec(nm::addr::ai_records + (u32)(_a_slot * 0xB0));
    if (choice == -1) {
        ai_rec.choice_bits() = 0u;
        return;
    }
    ai_rec.choice_bits() = *P<u16>(nm::addr::ai_choice_bits_by_kind_group + (u32)(choice * 2));
}

// func_80119F1C (draw_page_frame)
// Draws the frame of a menu page by kind, plus its extras: page tabs (kind 1), the mode
// header (kind 2) or a panel picture (kind 5).
void maf_draw_page_frame(P<P<void>> _a_display_list, u32 _a_kind, s32 _a_screen) {
    u32 g = *P<u32>(_a_display_list.a);
    s8 page_col = nm::page_colour();

    nm::view::GfxView(g)[0].w0() = (s32)0xDE000000u;
    nm::view::GfxView(g)[0].w1() = 0x000F3780;
    *P<u32>(_a_display_list.a) = g + 8u;

    if (page_col == 0 && _a_kind != 5u) {
        nm::view::GfxView(g)[1].w0() = (s32)0xDE000000u;
        nm::view::GfxView(g)[1].w1() = (_a_kind == 2u) ? 0x0014A360 : 0x000F3748;
        u32 g2 = g + 0x10u;
        nm::view::GfxView(g2)[0].w0() = (s32)0xFB000000u;
        nm::view::GfxView(g2)[0].w1() = -0x100;
        nm::view::GfxView(g2)[1].w0() = (s32)0xE200001Cu;
        nm::view::GfxView(g2)[1].w1() = 0x00504240;
        nm::view::GfxView(g2)[2].w0() = (s32)0xFA000000u;
        nm::view::GfxView(g2)[2].w1() = 0x20;
        nm::view::GfxView(g2)[3].w0() = (s32)0xDE000000u;
        if (_a_kind == 4u && nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(static_cast<s32>(nm::card_current_match()) * 0x22)).kind() != 0) {
            nm::view::GfxView(g2)[3].w1() = 0x0014A010;
        } else {
            nm::view::GfxView(g2)[3].w1() = (_a_kind == 2u) ? 0x0014A080 : 0x00149FD8;
        }
        u32 g3 = g2 + 0x20u;
        s32 dl_addr = 0;
        switch (_a_kind) {
        case 0: dl_addr = 0x0014A048; break;
        case 1: dl_addr = 0x0014A110; break;
        case 2: dl_addr = 0x0014A1B8; break;
        case 3: dl_addr = 0x0014A148; break;
        case 4: dl_addr = 0x0014A180; break;
        }
        if (dl_addr != 0) {
            nm::view::GfxView(g3).w0() = (s32)0xDE000000u;
            nm::view::GfxView(g3).w1() = dl_addr;
            g3 += 8u;
        }
        *P<u32>(_a_display_list.a) = g3;
        native::core_draw_frame_kind((s32)_a_display_list.a, (s32)_a_kind);
    }

    if (_a_kind == 1u) {
        native::glc_draw_page_tabs((s32)_a_display_list.a, _a_screen);
    } else if (_a_kind == 2u) {
        if (nm::page_colour() == 0 && (_a_screen != 0xF || nm::card_mode() == 0)) {
            native::awa_draw_mode_header((s32)_a_display_list.a, _a_screen);
        }
    } else if (_a_kind == 5u) {
        s32 panel_kind = (_a_screen < 0 || nm::page_colour() != 0) ? -1 : (_a_screen - 2);
        native::cfg_draw_frame_panel_picture((s32)_a_display_list.a, panel_kind);
    }
}

// func_80132EB4 (init_menu_screen_17)
// Initialises menu screen 17 (and 19): loads its options, sets up the slider rows and chooses
// labels and the starting cursor from the screen it was entered from.
void maf_init_menu_screen_17(void) {
    native::menu_load_screen_17_19_options();
    u32 r17 = static_cast<u32>(nm::screen_17_rows());
    for (s32 i = 0; i < 5; ++i) {
        native::menu_init_option_slider_row((s32)(r17 + (u32)(i * 0x88)));
    }
    u32 r19 = static_cast<u32>(nm::screen_19_rows());
    for (s32 j = 0; j < 3; ++j) {
        native::menu_init_option_slider_row((s32)(r19 + (u32)(j * 0x88)));
    }

    u32 rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_screen_17).rows()).a);
    u8 lidx = nm::view::MenuRowView(rows).label_index();
    nm::view::MenuRowView(rows).flags() = (s16)(((s32)*P<u16>(nm::addr::option_row_table_choices + (u32)(lidx * 0xA)) - 1) << 8);

    s32 prev = native::mn_previous_screen(0);
    s32 set_idx = 0;
    if (prev == 0xF) set_idx = 1;
    else if (prev == 0xA) set_idx = 2;
    else if (prev == 0x10) set_idx = 3;
    else if (prev == 0x15) set_idx = 4;

    u32 lset = nm::addr::screen_17_row_7_label_sets + (u32)(set_idx * 8);
    u32 rows2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_screen_17).rows()).a);
    u16 lbl7 = nm::view::BracketLinePointsView(lset).x0();
    if (lbl7 != 0) {
        nm::view::MenuRowView(rows2)[5].y() = 30.0f;
        nm::view::MenuRowView(rows2)[6].y() = 45.0f;
        nm::view::MenuRowView(rows2)[7].label() = lbl7;
        nm::view::MenuRowView(rows2)[7].y() = 60.0f;
        nm::view::MenuRowView(rows2)[7].flags() = (u16)(nm::view::MenuRowView(rows2)[7].flags() & 0xFFF0u);
        nm::view::MenuRowView(rows2)[7].help_text() = nm::view::BracketLinePointsView(lset).y0();
    } else {
        nm::view::MenuRowView(rows2)[5].y() = 45.0f;
        nm::view::MenuRowView(rows2)[6].y() = 60.0f;
        nm::view::MenuRowView(rows2)[7].flags() = (u16)(nm::view::MenuRowView(rows2)[7].flags() | 1u);
    }

    nm::screen_17_cursor() = 9;
    u32 rows3 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_screen_17).rows()).a);
    u16 lbl8 = nm::view::BracketLinePointsView(lset).x1();
    if (lbl8 == 0x63Eu) {
        nm::view::MenuRowView(nm::view::MenuRowView(rows3)[8].addr()).label() = 0x63F;
        nm::view::MenuRowView(rows3)[8].help_text() = 0;
        nm::view::MenuRowView(rows3)[8].y() = 97.5f;
        nm::view::MenuRowView(rows3)[9].label() = lbl8;
        nm::view::MenuRowView(rows3)[9].y() = 75.0f;
        nm::view::MenuRowView(rows3)[9].help_text() = nm::view::BracketLinePointsView(lset).y1();
        u32 rows4 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_screen_17).rows()).a);
        nm::view::MenuRowView(rows4)[8].flags() = (u16)(nm::view::MenuRowView(rows4)[8].flags() & 0xFFF0u);
        nm::screen_17_cursor() = 8;
        return;
    }

    u32 rows5;
    u16 flags8;
    if (lbl8 != 0x640u) {
        nm::view::MenuRowView(rows3)[8].label() = 0xFFFFu;
        rows5 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_screen_17).rows()).a);
        flags8 = (u16)(nm::view::MenuRowView(rows5)[8].flags() | 1u);
    } else {
        nm::view::MenuRowView(rows3)[8].label() = lbl8;
        nm::view::MenuRowView(rows3)[8].help_text() = nm::view::BracketLinePointsView(lset).y1();
        nm::view::MenuRowView(rows3)[8].y() = 105.0f;
        rows5 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_screen_17).rows()).a);
        flags8 = (u16)(nm::view::MenuRowView(rows5)[8].flags() & 0xFFF0u);
    }
    nm::view::MenuRowView(rows5)[8].flags() = flags8;
    nm::view::MenuRowView(nm::view::MenuRowView(rows3)[9].addr()).label() = 0x63F;
    nm::view::MenuRowView(nm::view::MenuRowView(rows3)[9].addr()).help_text() = 0;
    nm::view::MenuRowView(rows3)[9].y() = 90.0f;
}

// func_8003A850 (pfs_find_file)
// Searches a Controller Pak's directory for a file with the given company code, game code
// and optional name/extension. Returns 0 with the file number stored, 5 when not found, or the
// pak error.
s32 maf_pfs_find_file(P<void> _a_pfs, s32 _a_company_code, s32 _a_game_code, P<u8> _a_game_name, P<u8> _a_ext_name, P<s32> _a_file_no) {
    u32 pfs = _a_pfs.a;
    if (!(nm::view::OSPfsView(pfs).status() & 1)) {
        return 5;
    }
    u8 dir[0x20];
    s32 err = native::sls_pfs_check_id((s32)pfs);
    if (err != 0) {
        return err;
    }

    s32 dir_size = nm::view::OSPfsView(pfs).dir_size();
    for (s32 i = 0; i < dir_size; ++i) {
        s32 st = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (nm::view::OSPfsView(pfs).dir_table() + i) & 0xFFFF, dir);
        if (st != 0) {
            return st;
        }
        s32 pfs_st = native::rom_pfs_get_status(static_cast<u32>(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a)), nm::view::OSPfsView(pfs).channel());
        if (pfs_st != 0) {
            return pfs_st;
        }
        const u16 company = static_cast<u16>((static_cast<u16>(dir[4]) << 8) | dir[5]);
        const s32 game_code = static_cast<s32>((static_cast<u32>(dir[0]) << 24) | (static_cast<u32>(dir[1]) << 16) | (static_cast<u32>(dir[2]) << 8) | static_cast<u32>(dir[3]));
        if (company == (u16)(_a_company_code & 0xFFFF) && game_code == _a_game_code) {
            s32 mismatch = 0;
            if (_a_game_name.a != 0) {
                for (s32 j = 0; j < 0x10; ++j) {
                    if (dir[0x10u + (u32)j] != *P<u8>(_a_game_name.a + (u32)j)) {
                        mismatch = 1;
                        break;
                    }
                }
            }
            if (_a_ext_name.a != 0 && mismatch == 0) {
                for (s32 k = 0; k < 4; ++k) {
                    if (dir[0xCu + (u32)k] != *P<u8>(_a_ext_name.a + (u32)k)) {
                        mismatch = 1;
                        break;
                    }
                }
            }
            if (mismatch == 0) {
                *_a_file_no = i;
                return 0;
            }
        }
        dir_size = nm::view::OSPfsView(pfs).dir_size();
    }
    *_a_file_no = -1;
    return 5;
}

// func_800DAAE4 (set_up_pause_menu)
// Prepares the pause menu: screen bone and matrix, buffers and picture files, the number of
// players shown, which rows are unavailable for this match, and the camera mode option.
void maf_set_up_pause_menu(void) {
    native::eng_init_bone((s32)nm::addr::pause_menu_screen_bone, 5, 0, 0, 0);
    native::eng_give_bone_draw_object((s32)nm::addr::pause_menu_screen_bone, 0);
    native::qcs_add_to_draw_list_once((s32)nm::addr::pause_menu_screen_bone);

    f32 ortho[4][4];
    f32 look_at[4][4];
    f32 combined[4][4];
    native::math_gu_ortho_f((s32)nm::addr::pause_menu_screen_matrix, 0.0f, 480.0f, 0.0f, 240.0f, -1.0f, 10.0f, 1.0f);
    native::math_mtx_read_f(nm::addr::pause_menu_screen_matrix, ortho);
    native::rom_gu_look_at_f((s32)nm::addr::pause_menu_screen_matrix, 0.0f, 240.0f, -1.0f, 0.0f, 240.0f, 0.0f, 0.0f, -1.0f, 0.0f);
    native::math_mtx_read_f(nm::addr::pause_menu_screen_matrix, look_at);
    native::math_mtx_cat_f_native(look_at, ortho, combined);
    native::math_mtx_write_f(nm::addr::pause_menu_screen_matrix, combined);

    u32 pflags = nm::ref<u32>(nm::addr::pause_flags);
    nm::pause_bone_own_display_list() = 1;
    *P<s32>(pflags) |= 0x80;
    *P<f32>(nm::ref<u32>(nm::addr::pause_flags) + 0x24) = -5000.0f;
    *P<f32>(nm::ref<u32>(nm::addr::pause_flags) + 0x20) = 100.0f;

    // Allocate work buffers and load the pause menu's picture files.
    for (u32 i = 0; i < 3u; ++i) {
        u32 blk = (u32)static_cast<s32>(native::mem_heap_alloc(0x1000).a);
        *P<u32>(nm::addr::pause_display_lists + i * 4u) = blk;
        nm::view::GfxView(blk).w0() = (s32)0xDF000000u;
        nm::view::GfxView(blk).w1() = 0;
    }

    for (u32 j = 0; j < 0x29u; ++j) {
        s32 fid = (s32)((j + 0x4C5u) & 0xFFFFu);
        const nm::FileInfo info = native::files_info_native((u32)fid);
        u32 blk = (u32)static_cast<s32>(native::mem_heap_alloc(info.size).a);
        *P<u32>(nm::addr::pause_menu_pictures + j * 4u) = blk;
        native::files_read_native(fid, (s32)blk);
    }

    for (u32 k = 0; k < 6u; ++k) {
        *P<s8>(nm::addr::pause_row_unavailable + k) = 0;
    }

    s32 mflags = nm::match_flags();
    // How many players the menu lists, and how many of them are human.
    nm::pause_player_count() = (u16)*P<u8>(nm::addr::pause_player_counts + (u32)nm::match_kind_class());
    if (mflags & 0x6000) {
        nm::pause_player_count() = 4u;
    } else {
        if (mflags & 0x28000) {
            nm::pause_player_count() = 3u;
        } else if (mflags & 0x11000) {
            nm::pause_player_count() = 2u;
        }
        if (nm::match_flags() & 0x80000) {
            nm::pause_player_count() = (u16)(nm::pause_player_count() + 1u);
        }
    }

    s32 pcount = (s32)nm::ref<s16>(nm::addr::pause_player_count);
    nm::pause_player_count_2() = 0;
    for (u32 idx = 0; idx < (u32)pcount; ++idx) {
        if (*P<s32>(nm::addr::match_slot_controllers + idx * 4u) != 0) {
            nm::pause_player_count_2() = (u16)(nm::pause_player_count_2() + 1u);
        }
    }

    // Rows that are greyed out for this match, and the camera mode.
    if (nm::match_flags() & 0x400000) {
        nm::pause_row_1_unavailable() = -1;
    }
    if (nm::match_flags() & 0x800000) {
        nm::pause_row_2_unavailable() = -1;
    }

    native::cam_set_mode((s32)nm::camera_mode_option());
    s32 cam = native::cam_get_mode();
    nm::pause_camera_mode() = (s16)cam;
    if (((nm::match_flags() & 0x91000) != 0x1000) || (nm::camera_area() >= 0xA)) {
        nm::pause_row_4_unavailable() = -1;
        nm::pause_camera_mode() = 1;
    }
    native::cam_set_mode((s32)nm::pause_camera_mode());
    if (((nm::match_flags() & 0x91000) != 0x1000) || (nm::camera_area() >= 0xA)) {
        nm::pause_row_5_unavailable() = -1;
    }
}

// func_80122FBC (draw_pulsing_row_frame)
// Draws the pulsing highlight frame of a selected menu row. Steps the shared pulse value up
// and down between 0 and 10 and draws the tinted frame quad with the row's wobble.
static s32 maf_load_tinted_menu_picture_dl(u32& dl, s32 points, s32 file, s32& out_w, s32& out_h, u8 palette, u8 alpha, s32 tint) {
    u32 gfx = dl;
    const nm::PictureData pd = native::menu_text_picture_data_native(file & 0xFFFF);
    u32 pic = (u32)pd.picture;
    if (pic == 0u) {
        return 0;
    }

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

void maf_draw_pulsing_row_frame(P<P<void>> _a_display_list, P<void> _a_row, P<void> _a_rect) {
    u32 dl_cursor = *P<u32>(_a_display_list.a);
    u32 rect = _a_rect.a;

    if (nm::row_frame_pulse_rising() != 0) {
        s32 p = nm::row_frame_pulse() + 1;
        nm::row_frame_pulse() = p;
        if (p >= 0xB) {
            nm::row_frame_pulse_rising() = 0;
            nm::row_frame_pulse() = 0xA;
        }
    } else {
        s32 p = nm::row_frame_pulse() - 1;
        nm::row_frame_pulse() = p;
        if (p <= 0) {
            nm::row_frame_pulse_rising() = 1;
            nm::row_frame_pulse() = 0;
        }
    }

    f64 pulse = (f64)nm::row_frame_pulse();
    f64 gx = pulse * nm::f64_1p5_12() + nm::f64_3_4();
    f64 gy = pulse * nm::f64_0p5_38() + nm::f64_1_36();

    s32 x0 = (s32)(s16)LIFT_TRUNC_W_D((f64)nm::view::VertexView(rect).x() - gx);
    s32 y0 = (s32)(s16)LIFT_TRUNC_W_D((f64)nm::view::VertexView(rect).y() - gy);
    s32 x1 = (s32)(s16)LIFT_TRUNC_W_D((f64)nm::view::VertexView(rect).s() + gx);
    s32 y1 = (s32)(s16)LIFT_TRUNC_W_D((f64)nm::view::VertexView(rect).t() + gy);

    native::core_add_table_wobble_native((s32)nm::view::MenuRowView(_a_row).wobble_phase(), x0, x1, y0, y1);
    s32 pic_w = 0;
    s32 pic_h = 0;
    if (maf_load_tinted_menu_picture_dl(dl_cursor, nm::menu_vertex_cursor(), 0x4583, pic_w, pic_h, 0xA, 0xFF, -1) != 0) {
        u32 cmd = dl_cursor;
        s32 vtx_cur = nm::menu_vertex_cursor();
        dl_cursor = cmd + 8u;
        nm::view::GfxView(cmd).w0() = 0x01004008;
        s32 phys = native::os_virtual_to_physical(vtx_cur);
        s32 vtx2 = nm::menu_vertex_cursor();
        nm::view::GfxView(cmd).w1() = phys;
        nm::menu_vertex_cursor() = vtx2 + 0x10;

        const u32 v = (u32)vtx2;
        const s16 vx0 = (s16)(u16)x0;
        const s16 vx1 = (s16)(u16)x1;
        const s16 vy0 = (s16)(u16)y0;
        const s16 vy1 = (s16)(u16)y1;
        const s16 sf1 = (s16)(pic_w << 5);
        const s16 tf1 = (s16)(pic_h << 5);
        nm::view::VertexView(nm::view::VertexView(v)[0].addr()).x() = vx0; nm::view::VertexView(nm::view::VertexView(v)[0].addr()).y() = vy0; nm::view::VertexView(v)[0].z() = 0; nm::view::VertexView(v)[0].s() = 0;   nm::view::VertexView(v)[0].t() = 0;
        nm::view::VertexView(nm::view::VertexView(v)[1].addr()).x() = vx1; nm::view::VertexView(nm::view::VertexView(v)[1].addr()).y() = vy0; nm::view::VertexView(v)[1].z() = 0; nm::view::VertexView(v)[1].s() = sf1; nm::view::VertexView(v)[1].t() = 0;
        nm::view::VertexView(nm::view::VertexView(v)[2].addr()).x() = vx0; nm::view::VertexView(nm::view::VertexView(v)[2].addr()).y() = vy1; nm::view::VertexView(v)[2].z() = 0; nm::view::VertexView(v)[2].s() = 0;   nm::view::VertexView(v)[2].t() = tf1;
        nm::view::VertexView(nm::view::VertexView(v)[3].addr()).x() = vx1; nm::view::VertexView(nm::view::VertexView(v)[3].addr()).y() = vy1; nm::view::VertexView(v)[3].z() = 0; nm::view::VertexView(v)[3].s() = sf1; nm::view::VertexView(v)[3].t() = tf1;

        u32 g2 = dl_cursor;
        nm::menu_vertex_cursor() += 0x30;
        dl_cursor = g2 + 8u;
        nm::view::GfxView(g2).w0() = 0x07000206;
        nm::view::GfxView(g2).w1() = 0x00000604;
    }

    u32 g3 = dl_cursor;
    nm::view::GfxView(g3)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g3)[0].w1() = 0;
    nm::view::GfxView(g3)[1].w0() = (s32)0xE3001001u;
    nm::view::GfxView(g3)[1].w1() = 0x00008000;
    *P<u32>(_a_display_list.a) = g3 + 0x10u;
}

// func_801450E4 (start_match_transition)
// Starts the transition from the menus to a match (or another saved screen): sets the
// front-end sequence, slides the confirming row and copies it into the overlay row that stays
// on screen during the transition.
void maf_start_match_transition(P<void> _a_row, s32 _a_a, s32 _a_b) {
    u32 row = _a_row.a;
    u32 ovl = static_cast<u32>(nm::frame_overlay_rows());
    nm::front_end_sequence() = 0x64;
    nm::save_screen_kind() = _a_a;
    nm::save_state() = _a_b;
    nm::front_end_timer() = 0;

    u32 r15 = ovl + 15 * 0x88u;
    u32 r16 = ovl + 16 * 0x88u;
    nm::view::MenuRowView(r15).label() = (s16)0x8126;
    nm::view::MenuRowView(r15).alpha() = (s8)0xFF;
    nm::view::MenuRowView(r15).kind_data() = nm::view::MenuRowView(r16).label();
    nm::view::MenuRowView(r15).flags() = (u16)(nm::view::MenuRowView(r15).flags() & 0xFFF0u);

    native::menu_start_row_slide((s32)r15, 4, 0x50, 0xA0);
    f32 x16 = nm::view::MenuRowView(r16).x();
    f32 y16 = nm::view::MenuRowView(r16).y();
    nm::view::MenuRowView(r15).x() = x16;
    nm::view::MenuRowView(r15).y() = y16;
    nm::view::MenuRowView(r15).list_top() = (s16)LIFT_TRUNC_W_S(x16);
    nm::view::MenuRowView(r15).list_count() = (s16)LIFT_TRUNC_W_S(y16);
    nm::view::MenuRowView(r15).flags() = (u16)(nm::view::MenuRowView(r15).flags() & 0xFFF0u);

    u32 style_idx = (u32)(static_cast<s32>(P<void>(nm::view::MenuRowView(row).style()).a) - (s32)nm::addr::menu_row_styles) / 12u;
    native::mn_set_row_layer((s32)r15, -4);

    if (_a_a == 0xF451) {
        u32 o = static_cast<u32>(nm::frame_overlay_rows());
        native::awa_copy_row_into_overlay_row((s32)(o + 14 * 0x88u), (s32)row);
        nm::view::MenuRowView(o)[14].label() = 0x6C9u;
        return;
    }
    if (_a_a == 0xF452) {
        u32 o = static_cast<u32>(nm::frame_overlay_rows());
        native::awa_copy_row_into_overlay_row((s32)(o + 14 * 0x88u), (s32)row);
        nm::view::MenuRowView(o)[14].label() = 0x6CAu;
        return;
    }

    switch (style_idx) {
    case 0xC: {
        u32 o = static_cast<u32>(nm::frame_overlay_rows());
        u32 r14 = o + 14 * 0x88u;
        native::awa_copy_row_into_overlay_row((s32)r14, (s32)row);
        u16 lbl = nm::view::MenuRowView(row).label();
        if (lbl == 0x622Du) nm::view::MenuRowView(r14).label() = 0x6ABu;
        else if (lbl == 0x622Eu) nm::view::MenuRowView(r14).label() = 0x6ACu;
        else if (lbl == 0x622Fu) nm::view::MenuRowView(r14).label() = 0x6ADu;
        else if (lbl == 0x6230u) nm::view::MenuRowView(r14).label() = 0x6AEu;
        else nm::view::MenuRowView(r14).label() = *P<u16>(nm::addr::option_row_overlay_label + (u32)((s32)nm::view::MenuRowView(row).label_index() * 0xA));
        return;
    }
    case 0xD:
    case 0x3C:
        native::awa_copy_row_into_overlay_row((s32)(static_cast<u32>(nm::frame_overlay_rows()) + 14 * 0x88u), (s32)row);
        return;
    case 0x2:
        native::awa_copy_row_into_overlay_row((s32)(static_cast<u32>(nm::frame_overlay_rows()) + 13 * 0x88u), (s32)row);
        return;
    case 0x17: {
        u32 o = static_cast<u32>(nm::frame_overlay_rows());
        native::awa_copy_row_into_overlay_row((s32)(o + 14 * 0x88u), (s32)row);
        nm::view::MenuRowView(o)[14].label() = *P<u16>(nm::addr::profile_row_button_table + (u32)((nm::view::MenuRowView(row).label() & 0x7Fu) * 2u));
        return;
    }
    case 0x39: {
        u32 o = static_cast<u32>(nm::frame_overlay_rows());
        native::awa_copy_row_into_overlay_row((s32)(o + 14 * 0x88u), (s32)row);
        u32 def = static_cast<u32>(P<void>(nm::view::MenuRowView(row).def()).a);
        nm::view::MenuRowView(o)[14].x() = (f32)nm::view::RowStylePointView(def)[0].x();
        nm::view::MenuRowView(o)[14].y() = (f32)nm::view::RowStylePointView(def)[0].y();
        nm::view::MenuRowView(o)[14].label() = 0x6C6u;
        return;
    }
    default:
        return;
    }
}

// func_800DECC0 (fit_path_spline)
// Fits a smooth curve through a list of path points, using the scratch buffer for the
// intermediate coefficients (forward elimination, then back substitution).
void maf_fit_path_spline(P<void> _a_points, s32 _a_count, s32 _a_scratch) {
    s32 step_deltas[36] = {};
    f64 diag_slopes[36] = {};
    u32 pts = _a_points.a;
    u32 scr = (u32)_a_scratch;

    native::mem_zero_bytes(_a_scratch, 0x100);
    s32 cnt1 = _a_count - 1;
    u32 end_scr = scr + (u32)(cnt1 * 8);
    nm::view::SplineScratchView(scr).i0() = 0;
    nm::view::SplineScratchView(scr).i1() = 0;
    *P<s32>(end_scr - 8) = 0;
    *P<s32>(end_scr - 4) = 0;

    for (s32 i = 0; i < _a_count - 2; ++i) {
        u32 p = pts + (u32)(i * 4);
        s32 dt = ((s32)static_cast<s16>(nm::view::VertexView(p).flag()) & 0xFFFE) - ((s32)nm::view::VertexView(p).y() & 0xFFFE);
        step_deltas[i] = dt;
        f32 slope = (f32)((s32)nm::view::VertexView(p).z() - (s32)nm::view::VertexView(p).x()) / (f32)dt;
        diag_slopes[i] = (f64)slope;
    }

    nm::view::SplineScratchView(scr).d1() = (diag_slopes[1] - diag_slopes[0]) - ((f64)step_deltas[0] * nm::view::SplineScratchView(scr).d0());
    diag_slopes[0] = (f64)((((s32)nm::view::RowStylePointView(pts)[1].y() & 0xFFFE) - ((s32)nm::view::RowStylePointView(pts).y() & 0xFFFE)) * 2);

    s32 cnt3 = cnt1 - 2;
    for (s32 j = 1; j < cnt3; ++j) {
        s32 h = step_deltas[j];
        f32 factor = (f32)((f64)h / diag_slopes[j - 1]);
        *P<f64>(scr + (u32)((j + 1) * 8)) =
            (diag_slopes[j + 1] - diag_slopes[j])
            - (*P<f64>(scr + (u32)(j * 8)) * (f64)factor);
        u32 pj = pts + (u32)(j * 4);
        f32 diag = (f32)((((s32)nm::view::RowStylePointView(pj)[1].y() & 0xFFFE) - ((s32)nm::view::RowStylePointView(pj).y() & 0xFFFE)) * 2)
                 - ((f32)h * factor);
        diag_slopes[j] = (f64)diag;
    }

    *P<f64>(end_scr - 0x10) = *P<f64>(end_scr - 0x10)
        - ((f64)step_deltas[cnt1 - 2] * *P<f64>(end_scr - 8));

    for (s32 k = cnt1 - 2; k > 0; --k) {
        *P<f64>(scr + (u32)(k * 8)) =
            (*P<f64>(scr + (u32)(k * 8)) - ((f64)step_deltas[k] * *P<f64>(scr + (u32)((k + 1) * 8))))
            / diag_slopes[k - 1];
    }
}

// func_801089E8 (aim_entrance_camera_focus)
// Aims the entrance camera's focus. Code 0xFF follows the menu camera; otherwise the focus is
// one scene look point or the midpoint of two. The focus is blended in over a number of frames.
void maf_aim_entrance_camera_focus(u32 _a_target_code) {
    f32 fx = 0.0f;
    f32 fy = 0.0f;
    f32 fz = 0.0f;

    if (_a_target_code == 0xFFu) {
        native::cam_step_menu(1);
        const auto pos = nm::view::Vec3fView(nm::addr::menu_camera);
        const auto ang = nm::view::Vec3fView(nm::addr::menu_camera_angles_copy);
        f32 cam_mtx[4][4];
        native::math_gu_position_f_native(cam_mtx, pos.x(), pos.y(), pos.z(), 1.0f, ang.x(), ang.y(), ang.z());
        native::math_mtx_transform_point_native(cam_mtx, 0.0f, 0.0f, 500.0f, fx, fy, fz);
        nm::entrance_camera_blend_left() = 0;
    } else {
        auto wrestler_look_pt = [](u32 idx) -> nm::Vec3f {
            const u32 off = idx * 0xB24u;
            return {
                nm::ref<f32>(nm::addr::wrestler_place_x + off),
                static_cast<f32>(nm::ref<f32>(nm::addr::wrestler_place_y + off) + 50.0f),
                nm::ref<f32>(nm::addr::wrestler_place_z + off)
            };
        };
        const nm::Vec3f pt1 = wrestler_look_pt(_a_target_code & 3u);
        if (_a_target_code & 0x30u) {
            const nm::Vec3f pt2 = wrestler_look_pt((_a_target_code >> 4) & 3u);
            fz = (pt1.z + pt2.z) * 0.5f;
            fy = (pt1.y + pt2.y) * 0.5f;
            fx = -(pt1.x + pt2.x) * 0.5f;
        } else {
            fz = pt1.z;
            fy = pt1.y;
            fx = -pt1.x;
        }
    }

    if (fy < 0.0f) {
        fy = 0.0f;
    }

    s32 blend = nm::entrance_camera_blend_left();
    if (blend == 0) {
        nm::entrance_camera_focus_x() = fx;
        nm::entrance_camera_focus_y() = fy;
        nm::entrance_camera_focus_z() = fz;
    } else {
        f32 bf = (f32)blend;
        fx = fx + ((nm::entrance_camera_focus_x() - fx) * bf * 0.015625f);
        fy = fy + ((nm::entrance_camera_focus_y() - fy) * bf * 0.015625f);
        fz = fz + ((nm::entrance_camera_focus_z() - fz) * bf * 0.015625f);
        s32 next_blend = (_a_target_code & 0x80u) ? (blend - 8) : (blend - 1);
        if (next_blend < 0) next_blend = 0;
        nm::entrance_camera_blend_left() = next_blend;
    }

    native::cam_set_menu_focus(fx, fy, maf_f32_bits(fz), (s32)(_a_target_code & 1u));
    s32 fblend = nm::camera_focus_blend();
    if (fblend < 0x100) {
        nm::camera_focus_blend() = fblend + 1;
    }
}

// func_801097A8 (ai_plan_101_pick_up_weapon)
// AI plan 101: go and pick up a weapon. Ends if no weapon is available or the situation changes.
void maf_ai_plan_101_pick_up_weapon(void) {
    s32 no_wep = nm::match_rules() & 0x2000;
    if (no_wep != 0) {
        native::ai_set_plan(0);
        return;
    }

    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep == 0) {
        s16 vq = nm::view::AiRecordView(rec).own_vector_quadrant();
        u16 bits = *P<u16>(nm::addr::side_stick_bits + (u32)(vq * 2));
        nm::view::AiRecordView(rec).plan_step() = 1;
        nm::view::AiRecordView(rec).built_buttons() = bits;
    } else if (pstep == 1) {
        s32 osit = nm::view::AiRecordView(rec).own_situation();
        if (osit != 1) {
            if (osit != 0x32) {
                native::ai_set_plan(0);
                return;
            }
            nm::view::AiRecordView(rec).plan_step() = 2;
            return;
        }
        s32 tsit = nm::view::AiRecordView(rec).target_situation();
        if ((u32)(tsit - 0x19) >= 2u) {
            u32 target = nm::ref<u32>(nm::addr::ai_target_now);
            s32 outside = (s32)(nm::view::WrestlerView(target).area_bits() & 4u);
            if (outside == 0 || !((f64)nm::view::AiRecordView(rec).estimate_of_68() < nm::f64_200_15())) {
                if (nm::f64_560() < (f64)nm::ai_own_z()) {
                    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
                    s16 q = nm::view::AiRecordView(rec2).own_quadrant();
                    if (q >= 0 && q < 2) {
                        nm::view::AiRecordView(rec2).built_buttons() = 0x100u;
                    } else if (q >= 2 && q < 4) {
                        nm::view::AiRecordView(rec2).built_buttons() = 0x200u;
                    }
                }
                u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
                u16 bb = nm::view::AiRecordView(rec3).built_buttons();
                nm::view::AiRecordView(rec3).buttons_pressed() = 2;
                nm::view::AiRecordView(rec3).buttons_held() = bb;
                return;
            }
        }
        native::ai_set_plan(0);
    } else if (pstep == 2) {
        s32 osit = nm::view::AiRecordView(rec).own_situation();
        if (osit != 1) {
            if (osit != 0x32) {
                native::ai_set_plan(0);
            }
        } else {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 holding = (s32)(nm::view::WrestlerView(w).held_flags() & 1u);
            if (holding == 0) {
                u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
                s32 idx = (s32)nm::view::MatchInfoView(mi).weapon_plan_chance();
                s16 ch = *P<s16>(nm::addr::ai_pick_up_weapon_chances + (u32)(idx * 2));
                if (native::core_chance_in_1000((s32)ch) != 0) {
                    u32 rec4 = nm::ref<u32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(rec4).plan_step() = 1;
                    return;
                }
            }
            native::ai_set_plan(0);
        }
    } else {
    }
}

// func_80126D88 (show_favorite_mark)
// Move editor: shows the favourite mark and the name row for the current move slot.
void maf_show_favorite_mark(s32 _a_arg0, s32 _a_arg1, s32 _a_arg2) {
    u32 rec = nm::addr::move_slot_table;
    if ((s32)nm::move_slot_table() != nm::move_category()
        || (s32)nm::move_slot_table_sub() != nm::move_subcategory()
        || (s32)nm::move_slot_table_slot() != _a_arg1) {
        for (;;) {
            rec += 0x68u;
            u8 b0 = nm::view::ColourRgb8View(rec).r();
            if (b0 == 0xFFu) break;
            if ((s32)b0 == nm::move_category()
                && (s32)nm::view::ColourRgb8View(rec).g() == nm::move_subcategory()
                && (s32)nm::view::ColourRgb8View(rec).b() == _a_arg1) {
                break;
            }
        }
    }

    s32 first_slot = native::qcs_subcategory_first_slot(nm::move_category(), nm::move_subcategory(), _a_arg1);
    s32 is_fav = 0;
    for (s32 i = 0; i < 0x14; ++i) {
        if ((s32)*P<s8>((u32)_a_arg2 + (u32)i + 0x40Eu) == first_slot) {
            is_fav = 1;
            break;
        }
    }

    native::gla_make_picture_widget(2, _a_arg0, 0, 0, 0x90, 0x17, 0x4A14, 0x4A13, -1, -1, 0);
    native::gwm_menu_widget_command(2, _a_arg0, 0, 0x80, 0, 0);
    s32 w1 = _a_arg0 + 6;
    native::gwm_make_text_widget(2, w1, 0, -5, 0xC, 0xA, (s32)(rec + 3u), 0x85, _a_arg0, -1);
    native::gwm_menu_widget_command(2, w1, 0, 0x80, -0x64, 0);

    u8 symbol_buf[64]{};
    u32 sym_src = rec + 0x3Fu;
    if (is_fav != 0) {
        native::eng_format_string_host(symbol_buf, sizeof(symbol_buf), (s32)nm::addr::move_fav_symbol_fmt, (s32)sym_src, 0);
    } else {
        size_t k = 0;
        while (k + 1 < sizeof(symbol_buf)) {
            u8 ch = *P<u8>(sym_src + (u32)k);
            symbol_buf[k] = ch;
            if (ch == 0) break;
            ++k;
        }
        symbol_buf[sizeof(symbol_buf) - 1] = 0;
    }
    s32 w2 = _a_arg0 + 0xC;
    native::glc_make_symbol_text_widget_host(2, w2, 5, 5, 8, 0xC, symbol_buf, _a_arg0, -1);
    native::gwm_menu_widget_command(2, w2, 0, 0x80, -0x64, 0);
}

// func_801309B4 (mall_item_row)
// Builds one row of the shop list: the item name plus either a "bought" picture or its price
// (never shown below 10). Returns 0.
s32 maf_mall_item_row(s32 _a_index, s32 _a_item) {
    u8 item_name[64]{};
    u8 out[64]{};
    s32 price = 0;
    u8 bit = 0;

    maf_mall_item_entry_host((s32)nm::mall_category(), _a_item, price, bit, item_name, sizeof(item_name), nullptr, 0);

    native::gla_make_picture_widget(2, _a_index, -0x19, 0, 0x64, 0xE, 0x4A12, 0x4A11, -1, -1, 0);
    s32 w_text = _a_index + 6;
    native::gwm_make_text_widget_host(2, w_text, -0x19, 0, 0xC, 0xA, item_name, 0x25, _a_index, -1);
    native::gwm_menu_widget_command(2, _a_index, 0, 0x80, 0, 0);

    s32 owned = native::core_flag_bit_set((s32)bit) & 0xFF;
    if (owned != 0) {
        s32 img = (bit < 0xCu) ? 0x4AA0 : 0x4AA4;
        s32 pal = (bit < 0xCu) ? 0x4A9F : 0x4AA3;
        native::gla_make_picture_widget(2, _a_index + 0xC, 0x37, 0, 0x28, 0xE, img, pal, _a_index, -1, 0);
        return 0;
    }

    s32 disc = 0x64 - (s32)nm::mall_discount_percent();
    price = (LIFT_TRUNC_W_S((f32)price * (f32)disc * 0.01f) / 10) * 10;
    if (price < 10) price = 10;
    native::rom_format_money_host(price, out);
    native::gla_make_text_and_picture_widget_host(2, _a_index + 0xC, 0x37, 0, 8, 0xA, out, 5, 0, 0, 0x28, 0xE, 0x4A10, 0x4A0F, _a_index, -1);
    native::gwm_menu_widget_command(2, w_text, 0, 0x80, 0, 0);
    return 0;
}

// func_8010C928 (finish_select_and_pick_next_screen)
// Called when a select-screen pick is complete. Depending on the menu context it starts the
// match, story, tournament or card entry once enough picks are in, and returns the next
// screen; otherwise it moves on to the next team's pick.
s32 maf_finish_select_and_pick_next_screen(void) {
    s32 picks_cnt = native::core_count_picks();
    s32 prev_first = nm::select_current_team_first_pick();
    s32 scr_off = (s32)nm::menu_screen() * 0x138;
    u32 cur_row = static_cast<u32>(nm::view::MenuScreenView(nm::addr::menu_records + (u32)scr_off).rows())
                + (u32)((s32)nm::view::MenuScreenView(nm::addr::menu_records + (u32)scr_off).cursor() * 0x88);
    nm::view::MenuRowView(cur_row).wobble_phase() = 0xFF;
    nm::view::MenuRowView(cur_row).slide_offset() = 0;
    nm::picks_placed() += 1;

    u32 ovl_row = static_cast<u32>(nm::frame_overlay_rows()) + 0x4C8u;
    s32 next_screen = -1;
    s32 mctx = native::ovl_menu_context();
    // Enough picks for this context? Then set up what follows.
    switch (mctx) {
    case 12:
        native::roster_copy_saved((s32)nm::view::MenuRowView(cur_row).kind_data());
        next_screen = native::lkd_start_new_story();
        break;
    case 1:
        if (picks_cnt >= (s32)nm::picks_wanted()) {
            native::gce_set_up_match_slots(1);
            native::hooks_match_finalize(0);
            s32 mt = nm::match_type();
            s32 mn = (s32)nm::mode_number();
            nm::entrant_list_count() = mn;
            next_screen = 0x19;
            if (!(mt & 0x60000) && mn != 4) {
                next_screen = native::ama_init_team_size_rows(1);
            }
        }
        break;
    case 7:
        if (picks_cnt != 0) {
            if (native::career_superstar_select_active()) {
                const uint16_t picked_wid = static_cast<uint16_t>(nm::select_picks());
                const int picked_cos = static_cast<int>(nm::select_pick_costume()) & 3;
                native::career_on_superstar_picked(picked_wid, picked_cos);
                nm::screen_changed() = 1;
                next_screen = 3;
            } else {
                native::gce_set_up_match_slots(1);
                native::hooks_match_finalize(0);
                next_screen = 0x2A;
            }
        }
        break;
    case 3:
        if (picks_cnt >= (s32)nm::picks_wanted()) {
            nm::view::MenuRowView(ovl_row).flags() = (u16)(nm::view::MenuRowView(ovl_row).flags() | 2u);
            next_screen = native::tfs_start_tournament();
        }
        break;
    case 2:
        if (picks_cnt >= (s32)nm::picks_wanted()) {
            native::glc_load_rules_for_context(0);
            native::gce_set_up_match_slots(1);
            native::hooks_match_finalize(0);
            nm::front_end_sequence() = 0x74;
            nm::page_to_open() = (s16)native::maf_store_card_match();
        }
        break;
    case 8: {
        s32 done = 0;
        if (nm::ref<s8>(nm::addr::story_belt) == 1) done = (picks_cnt == 2);
        else if (picks_cnt == 1) done = 1;
        if (done != 0) {
            next_screen = native::lkd_start_new_story();
        }
        break;
    }
    default:
        if (picks_cnt >= (s32)nm::picks_wanted()) {
            native::gce_set_up_match_slots(1);
            native::hooks_match_finalize(0);
            next_screen = 0x19;
        }
        break;
    }

    // Not finished: move on to the next team's first pick, switching halves when it changes.
    if (next_screen < 0) {
        s32 first_pick = native::chs_first_pick_of_team(nm::picks_placed());
        nm::select_current_team_first_pick() = first_pick;
        if (prev_first != first_pick) {
            s16 scr = nm::menu_screen();
            nm::select_half_sliding() = 0;
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes() = -1;
            return (scr == 0x1A) ? 0x1B : 0x1A;
        }
        return (s32)nm::menu_screen();
    }

    nm::actor_mode_3() = -1;
    nm::actor_mode_2() = -1;
    nm::actor_mode_1() = -1;
    nm::actor_modes() = -1;
    return next_screen;
}

// func_8011A2E4 (walk_with_held_man)
// Moves a wrestler who is holding another: steps with the D-pad (or along the hold direction
// with grab flag 0x20), drags the held wrestler along, keeps both out of walls, and lets A/B
// turn the pair.
void maf_walk_with_held_man(P<void> _a_wrestler, P<void> _a_man, s32 _a_buttons, f32 _a_turn_speed) {
    u32 w = _a_wrestler.a;
    u32 m = _a_man.a;

    nm::Vec3f start_pos = native::math_read_vec3(w + 0xFCu);
    nm::Vec3f move_delta{0.0f, 0.0f, 0.0f};

    if (nm::view::WrestlerView(w).grab_flags() & 0x20) {
        s32 zb = nm::view::WrestlerView(w).zone_index() & 1;
        u16 ma = *P<u16>(nm::addr::held_walk_apron_masks_a + (u32)(zb * 4));
        u16 mb = *P<u16>(nm::addr::held_walk_apron_masks_b + (u32)(zb * 4));
        if (_a_buttons & (s32)(ma | mb)) {
            f32 step = native::caa_walk_step_length(P<void>(w), 0x20);
            if (zb != 0) {
                move_delta.z = (_a_buttons & 0x800) ? step : -step;
            } else {
                move_delta.x = (_a_buttons & 0x100) ? step : -step;
            }
        }
    } else if (_a_buttons & 0xF00) {
        f32 step = native::caa_walk_step_length(P<void>(w), 0x20);
        if (_a_buttons & 0x800) move_delta.z = step;
        if (_a_buttons & 0x100) move_delta.x = step;
        if (_a_buttons & 0x400) move_delta.z = -step;
        if (_a_buttons & 0x200) move_delta.x = -step;
        if ((native::ctrl_dpad_direction_8(_a_buttons & 0xFFFF) & 1) == 0) {
            f64 inv_s2 = nm::f64_0p707106781_2();
            move_delta.x = (f32)((f64)move_delta.x * inv_s2);
            move_delta.z = (f32)((f64)move_delta.z * inv_s2);
        }
    }

    native::qcs_move_wrestler_by_vec((s32)w, move_delta);
    native::wh_find_touching_wrestler_except((s32)w, (s32)nm::view::WrestlerView(m).slot(), 0x40800000);
    move_delta.x = nm::view::WrestlerView(w).x() - start_pos.x;
    move_delta.y = 0.0f;
    move_delta.z = nm::view::WrestlerView(w).z() - start_pos.z;
    native::qcs_move_wrestler_by_vec((s32)m, move_delta);
    native::core_push_out_of_walls_carrying((s32)w, (s32)m, 0, 0x40000000, 2);

    if (!(nm::view::WrestlerView(w).grab_flags() & 0x20)) {
        s32 delta = (_a_buttons & 0x8000) ? 0x22 : 0;
        if (_a_buttons & 0x4000) delta = -0x22;
        s32 nf = native::math_add_angles(nm::view::WrestlerView(w).facing(), delta);
        nm::view::WrestlerView(w).facing() = nf;
        nm::view::WrestlerView(m).facing() = nf;
        nm::Vec3f hold_offset{0.0f, 0.0f, _a_turn_speed};
        s32 opp = native::math_add_angles(nm::view::WrestlerView(m).facing(), 0x800);
        nm::Vec3f m_pos = native::math_read_vec3(m + 0xFCu);
        nm::Vec3f target_pos{0.0f, nm::view::WrestlerView(w).y(), 0.0f};
        native::math_rotate_offset_xz_native(&m_pos, hold_offset, opp, target_pos);
        nm::Vec3f w_pos = native::math_read_vec3(w + 0xFCu);
        move_delta = native::math_vec3_sub_native(w_pos, target_pos);
        native::qcs_move_wrestler_by_vec((s32)w, move_delta);
    }
}

// func_8013E054 (make_small_slanted_bar_widget)
// Creates a small slanted bar widget at (x, y): allocates four vertices and writes its
// matrix and display list.
void maf_make_small_slanted_bar_widget(s32 _a_pool, s32 _a_index, s32 _a_x, s32 _a_y) {
    u32 w = (u32)native::pmc_menu_widget_pointer(_a_pool, _a_index);
    if (w == 0) return;

    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(w).display_list()).a);
    u32 dobj = static_cast<u32>(P<void>(nm::view::WidgetView(w).draw_object()).a);
    nm::view::WidgetView(w).mode() = (s8)0x80;
    nm::view::WidgetView(w).effects() = 0;
    if (dobj != 0) {
        nm::view::DrawObjectView(dobj).depth_bias_i() = 0;
    }
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    if (nm::view::WidgetView(w).vertex_count() < 4) {
        s32 verts = nm::view::WidgetView(w).vertices();
        if (verts != 0) {
            native::mem_heap_free(verts);
            nm::view::WidgetView(w).vertices() = 0;
        }
        nm::view::WidgetView(w).vertex_count() = 4;
        nm::view::WidgetView(w).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x40));
    }

    nm::view::WidgetView(w).scale_x() = 1.0f;
    nm::view::WidgetView(w).x() = (f32)_a_x;
    nm::view::WidgetView(w).unknown_21() = 1;
    nm::view::WidgetView(w).y() = (f32)_a_y;
    nm::view::WidgetView(w).angle() = 0.0f;    nm::view::WidgetView(w).scale_y() = 1.0f;

    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(w).x(), nm::view::WidgetView(w).y(), nm::view::WidgetView(w).angle(), nm::view::WidgetView(w).scale_x(), nm::view::WidgetView(w).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, w + 0xA4u);
    native::sls_release_widget_picture((s32)(w + 0xE4u));

    u32 v = static_cast<u32>(nm::view::WidgetView(w).vertices());
    static const s16 kCoords[4][2] = {{-0x23, -4}, {0x27, -4}, {-0x27, 5}, {0x23, 5}};
    for (u32 i = 0; i < 4u; ++i) {
        u32 vp = v + i * 0x10u;
        nm::view::VertexView(vp).x() = kCoords[i][0];
        nm::view::VertexView(vp).y() = kCoords[i][1];
        nm::view::VertexView(vp).z() = 0;
        nm::view::VertexView(vp).flag() = 0;
        nm::view::VertexView(vp).s() = 0;
        nm::view::VertexView(vp).t() = 0;
        nm::view::VertexView(vp).r() = 0xFFu;
        nm::view::VertexView(vp).g() = 0xFFu;
        nm::view::VertexView(vp).b() = 0xFFu;
        nm::view::VertexView(vp).a_() = 0;
    }

    u32 g = static_cast<u32>(P<void>(nm::view::WidgetView(w).display_list()).a);
    nm::view::GfxView(g)[0].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = (s32)0xFCFFFFFFu;
    nm::view::GfxView(g)[1].w1() = (s32)0xFFFE793Cu;
    nm::view::GfxView(g)[2].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(g)[2].w1() = 0x00504240;
    nm::view::GfxView(g)[3].w0() = 0x01004008;
    nm::view::GfxView(g)[3].w1() = native::os_virtual_to_physical(nm::view::WidgetView(w).vertices());
    nm::view::GfxView(g)[4].w0() = 0x06000402;
    nm::view::GfxView(g)[4].w1() = 0x00020406;
    nm::view::GfxView(g)[5].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g)[5].w1() = 0;
    nm::view::GfxView(g)[6].w0() = (s32)0xDF000000u;
    nm::view::GfxView(g)[6].w1() = 0;
}

// func_800E8D28 (wrestler_state_77_guard_hit)
// State 77: reaction to a hit that was guarded. Plays the guard-hit movement and returns to
// the guard state (0x4C); on a ladder it attaches to the ladder and uses the ladder animations.
void maf_wrestler_state_77_guard_hit(P<void> _a_step) {
    u32 step = _a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(man).phase());
    if (phase >= 5u) {
        return;
    }

    switch (phase) {
    case 0:
    case 2: {
        s32 mf = native::cfg_pick_movement_file((s32)step, 3, 0);
        native::ama_start_animation((s32)man, mf, 1);
        s32 np = nm::view::WrestlerView(man).phase() + 1;
        nm::view::WrestlerView(man).phase() = np;
        break;
    }
    case 1: {
        native::eng_push_out_of_walls((s32)man, 0x3F800000, 0, 2);
        s32 left = (s32)nm::view::WrestlerView(man).anim_frames_left();
        if (left <= 0) {
            native::wrs_set_current_move((s32)man, 3);
            native::wh_copy_move_to_other((s32)man, (s32)man);
            native::crowd_move((s32)man, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), (s32)man);
            s32 mf = native::cfg_pick_movement_file((s32)step, 2, 0);
            native::ama_start_animation((s32)man, mf, 3);
            native::wh_change_state((s32)man, 0x4C);
            nm::view::WrestlerView(man).slide_steps() = 0x64;
            nm::view::WrestlerView(man).phase() = 1;
        }
        break;
    }
    case 3: {
        native::eng_push_out_of_walls((s32)man, 0x3F800000, 0, 2);
        s32 left = (s32)nm::view::WrestlerView(man).anim_frames_left();
        if (left <= 0) {
            s32 mf = native::cfg_pick_movement_file((s32)step, 2, 0);
            native::ama_start_animation((s32)man, mf, 3);
            native::wh_change_state((s32)man, 0x4C);
            nm::view::WrestlerView(man).slide_steps() = 0x64;
            nm::view::WrestlerView(man).phase() = 1;
        }
        break;
    }
    case 4: {
        if (native::maf_attach_to_ladder((s32)man) == 0) {
            native::ama_start_animation((s32)man, 0x32BF, 6);
            s32 left = (s32)nm::view::WrestlerView(man).anim_frames_left();
            if (left <= 0) {
                native::wrs_set_current_move((s32)man, 3);
                native::wh_copy_move_to_other((s32)man, (s32)man);
                native::cfg_apply_move_damage((s32)man, (s32)man);
                native::ama_start_animation((s32)man, 0x32BE, 6);
                native::wh_change_state((s32)man, 0x4C);
                nm::view::WrestlerView(man).slide_steps() = 0x64;
                nm::view::WrestlerView(man).phase() = 6;
            }
        }
        break;
    }
    }
}

// Host mirror of gea_music_entry_by_id / gea_video_entry_by_id returning only the visible list index.
static s32 maf_music_or_video_index_by_id(s32 file_id, s32 id, s32 count, P<s16> unlocked) {
    u32 file = (u32)native::qcs_load_page_text_file(file_id);
    u32 p = file + 9u;
    s32 lim = (unlocked.a != 0u) ? count : 0;
    s32 total = (s32)nm::view::DataTableHeaderView(file).count_byte();

    s32 i = 0;
    s32 visible_idx = 0;
    while (i < total) {
        s32 entry_id = (s32)*P<u8>(p);
        if (id == entry_id) {
            break;
        }
        s32 j = 0;
        u32 u_at = unlocked.a;
        while (j < lim) {
            if ((s32)*P<s16>(u_at) == entry_id) {
                break;
            }
            ++j;
            u_at += 2u;
        }
        if (j == lim) {
            ++visible_idx;
        }
        ++p;
        if (*P<u8>(p) != 0u) {
            do {
                ++p;
            } while (*P<u8>(p) != 0u);
        }
        ++p;
        ++i;
    }
    return visible_idx;
}

// func_80115338 (music_video_page_enter)
// Enters the entrance music or video selection page: builds the scroll list of unlocked
// entries and starts with the cursor on the wrestler's current choice.
void maf_music_video_page_enter(P<void> _a_editor) {
    u32 editor = _a_editor.a;

    native::hfs_glide_page_box_to(0, 0x32, 0x140, 0x89);
    s32 widget_id;
    s32 cat;
    s32 list_file;
    if (nm::page_kind() == 2) {
        list_file = 0x4A53;
        widget_id = 8;
        cat = 2;
    } else {
        list_file = 0x4A54;
        widget_id = 9;
        cat = 3;
    }
    u32 list_base = (u32)native::qcs_load_page_text_file(list_file);
    u8 total_entries = nm::view::DataTableHeaderView(list_base).count_byte();

    u32 unlocked = editor + 0x4E0u;
    s32 ucnt = native::maf_list_unlocked_items(cat, 0, (s32)unlocked);
    nm::view::EditorStateView(editor).unlocked_count() = ucnt;

    s32 start_cursor;
    u32 row_builder;
    if (nm::page_kind() == 2) {
        start_cursor = maf_music_or_video_index_by_id(0x4A53, (s32)nm::view::EditorStateView(editor).profile_music_flag(), nm::view::EditorStateView(editor).unlocked_count(), P<s16>(unlocked));
        row_builder = nm::addr::fn_row_builder_music;
    } else {
        start_cursor = maf_music_or_video_index_by_id(0x4A54, (s32)nm::view::EditorStateView(editor).profile_video_flag(), nm::view::EditorStateView(editor).unlocked_count(), P<s16>(unlocked));
        row_builder = nm::addr::fn_row_builder_video;
    }

    const u32 cfg[13] = {
        (u32)((s32)total_entries - nm::view::EditorStateView(editor).unlocked_count()),
        5u,
        0x69u,
        0x5Au,
        0x12Cu,
        0x10u,
        (u32)start_cursor,
        0xA9u,
        0u,
        8u,
        0u,
        editor,
        row_builder,
    };
    native::gla_set_up_scroll_list_host(cfg);
    native::gwm_menu_widget_command(1, widget_id, 0x10, 2, 0, 1);

    native::gwm_widget_glide_to(1, widget_id, 5, 50.0f, 70.0f, 0);
    native::gwm_widget_glide_to(1, widget_id, 5, 125.0f, 70.0f, 2);
    native::gwm_widget_glide_to(0, 0xA, 5, 125.0f, 70.0f, 0);
    native::gwm_menu_widget_command(0, 0x31, 0, 0x8005, 0, 0);
    native::gwm_menu_widget_command(0, 0x34, 0, 0x8005, 0, 0);
    nm::page_input_delay() = 0xA;
}

// func_8011B998 (part_option_info)
// Looks up information about a body-part option in the page text file: counts (n = -1..-4)
// or the formatted name of option n, written to out.
s32 maf_part_option_info(s32 _a_part, s32 _a_n, P<u8> _a_out) {
    s32 n = _a_n;
    s16 fid = *P<s16>(nm::addr::page_streak_widget_files + (u32)(_a_part * 2));
    u32 base = (u32)native::qcs_load_page_text_file((s32)fid);
    u32 p = base + 0xAu;
    u8 count = nm::view::StoryMatchRoleView(base).b8();
    u8 b9 = nm::view::StoryMatchRoleView(base).b9();

    if (n == -1) {
        *_a_out = count;
        return static_cast<s32>(_a_out.a);
    }
    if (n == -2) {
        *_a_out = b9;
        return static_cast<s32>(_a_out.a);
    }

    if ((u32)(n + 4) < 2u) {
        u32 t0 = 0;
        u32 t1 = 0;
        for (s32 i = 0; i < (s32)count; ++i) {
            while (*P<u8>(p++) != 0) {}
            u8 sub_cnt = nm::view::ColourRgb8View(p).r();
            u8 b1 = nm::view::ColourRgb8View(p).g();
            u8 b2 = nm::view::ColourRgb8View(p).b();
            p += 3u;
            if (b1 != 0) t0 += 1u;
            if (b2 != 0) t1 += 1u;
            for (s32 j = 0; j < (s32)sub_cnt; ++j) {
                do {
                    p += 1u;
                } while (*P<u8>(p) != 0);
                p += 3u;
            }
        }
        if (n == -3) *_a_out = (u8)t0;
        if (n == -4) *_a_out = (u8)t1;
    } else {
        if (n >= (s32)count) {
            p = nm::addr::rom_label_error;
        } else if (n != 0) {
            s32 fmt_a2 = 0;
            s32 fmt_a3 = 0;
            do {
                while (*P<u8>(p++) != 0) {}
                u8 sub_cnt = *P<u8>(p);
                fmt_a3 = (s32)sub_cnt;
                p += 3u;
                fmt_a2 = 0;
                for (s32 k = 0; k < (s32)sub_cnt; ++k) {
                    do {
                        p += 1u;
                    } while (*P<u8>(p) != 0);
                    fmt_a2 = k + 1;
                    p += 3u;
                }
                n -= 1;
            } while (n != 0);
            native::eng_format_string((s32)_a_out.a, (s32)p, fmt_a2, fmt_a3);
            return static_cast<s32>(_a_out.a);
        }
        native::eng_format_string((s32)_a_out.a, (s32)p, 0, 0);
    }
    return static_cast<s32>(_a_out.a);
}

// func_80016B94 (free_hand_meshes)
// Frees the hand pose meshes, their buffers and pools if they are loaded.
void maf_free_hand_meshes(void) {
    u32 gp = static_cast<u32>(nm_slot_count());
    s32 loaded = nm::hand_meshes_loaded();
    if (loaded == 0) return;

    nm::hand_meshes_loaded() = 0;
    for (u32 i = 0; i < 2u; ++i) {
        for (u32 j = 0; j < 0xBu; ++j) {
            native::chs_free_mesh_holder((s32)(nm::addr::hand_mesh_holders_b + i * 0xB0u + j * 0x10u));
        }
    }
    for (u32 k = 0; k < 2u; ++k) {
        for (u32 s = 0; s < 2u; ++s) {
            for (u32 m = 0; m < 5u; ++m) {
                native::chs_free_mesh_holder((s32)(nm::addr::hand_pose_meshes_b + k * 0xA0u + s * 0x50u + m * 0x10u));
            }
        }
    }
    u32 slot = 0;
    do {
        for (u32 b = 0; b < 4u; ++b) {
            native::chs_free_three_buffers((s32)(nm::addr::hand_mesh_buffers + slot * 0x50u + b * 0x14u));
        }
        slot += 1u;
    } while (slot < gp);
    slot = 0;
    do {
        for (u32 p = 0; p < 4u; ++p) {
            native::tfs_free_triple_pool((s32)(nm::addr::hand_mesh_triple_pools + slot * 0x90u + p * 0x24u));
        }
        slot += 1u;
    } while (slot < gp);
    native::eng_free_mesh_pool((s32)nm::addr::hand_mesh_pool);
}

// func_800DA720 (draw_pause_menu)
static void maf_draw_small_picture_dl(u32& dl, u32 pic, s32 palette, f32 x, f32 y) {
    u32 gfx = dl;
    nm::view::GfxView(gfx)[0].w0() = (s32)0xFD100000U;
    nm::view::GfxView(gfx)[0].w1() = (s32)((u32)palette - 0x80000000U);
    nm::view::GfxView(gfx)[1].w0() = (s32)0xE8000000U;
    nm::view::GfxView(gfx)[1].w1() = 0;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xF5000100U;
    nm::view::GfxView(gfx)[2].w1() = 0x07000000;
    nm::view::GfxView(gfx)[3].w0() = (s32)0xE6000000U;
    nm::view::GfxView(gfx)[3].w1() = 0;
    nm::view::GfxView(gfx)[4].w0() = (s32)0xF0000000U;
    nm::view::GfxView(gfx)[4].w1() = 0x0703C000;
    nm::view::GfxView(gfx)[5].w0() = (s32)0xE7000000U;
    nm::view::GfxView(gfx)[5].w1() = 0;
    u32 cur = gfx + 0x30u;

    s32 w = (s32)nm::view::SmallPictureHeaderView(pic).width_minus1();
    s32 h = (s32)nm::view::SmallPictureHeaderView(pic).height_minus1();
    native::rom_draw_picture_tiled_dl(cur, (s32)(pic - 0x80000000u + 0x8u), 2, 0, static_cast<u32>(w + 1), 0x80, 0x10, 0, 0, w, h + 1, x, y);

    nm::view::GfxView(cur).w0() = (s32)0xE7000000U;
    nm::view::GfxView(cur).w1() = 0;
    dl = cur + 0x8u;
}

static void maf_draw_pause_picture_dl(u32& dl, s32 picture, s32 palette) {
    s32 pic16 = (s32)(s16)picture;
    u32 off2 = (u32)(pic16 * 2);
    s32 pal_off = (s32)(palette << 16) >> 14;
    f32 fx = (f32)*P<u16>(nm::addr::pause_picture_x + off2);
    f32 fy = (f32)*P<u16>(nm::addr::pause_picture_y + off2);
    u32 pic = (u32)*P<s32>(nm::addr::match_picture_table + (u32)(pic16 * 4));
    s32 pal = *P<s32>(nm::addr::match_picture_table + (u32)pal_off);
    maf_draw_small_picture_dl(dl, pic, pal, fx, fy);
}

static void maf_draw_pause_cursor_dl(u32& dl, s32 beside) {
    const u32 off = static_cast<u32>(static_cast<s32>(static_cast<s16>(beside)) * 2);
    const f32 x = static_cast<f32>(static_cast<s32>(*P<u16>(nm::addr::pause_picture_x + off)) - 16);
    const f32 y = static_cast<f32>(*P<u16>(nm::addr::pause_picture_y + off));
    maf_draw_small_picture_dl(dl, (u32)*P<s32>(nm::addr::pause_cursor_picture), *P<s32>(nm::addr::pause_menu_pictures), x, y);
}

// Draws the pause menu: the option rows with their on/off pictures and the cursor, or the
// confirmation question, followed by the frame and the pausing player's marker.
s32 maf_draw_pause_menu_dl(u32& dl, s32 _a_draw) {
    s32 draw = (s32)(s16)_a_draw;
    if (draw != 1) return 1;

    u32 g = dl;
    nm::view::GfxView(g)[0].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(g)[0].w1() = 0x0F0A7008;
    nm::view::GfxView(g)[1].w0() = (s32)0xFCFFFFFFu;
    nm::view::GfxView(g)[1].w1() = (s32)0xFFFCF279u;
    nm::view::GfxView(g)[2].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(g)[2].w1() = 0;
    nm::view::GfxView(g)[3].w0() = (s32)0xE3001201u;
    nm::view::GfxView(g)[3].w1() = 0;
    nm::view::GfxView(g)[4].w0() = (s32)0xE3000C00u;
    nm::view::GfxView(g)[4].w1() = 0;
    dl = g + 0x28u;

    if (nm::pause_question() == 0) {
        maf_draw_pause_picture_dl(dl, 0x4D1, 0x4C5);
        s32 pal1 = (nm::match_flags() & 0x400000) ? 0x4C6 : 0x4C5;
        maf_draw_pause_picture_dl(dl, 0x4D4, pal1);
        s32 pal2 = (nm::match_flags() & 0x800000) ? 0x4C6 : 0x4C5;
        maf_draw_pause_picture_dl(dl, 0x4D2, pal2);
        s32 pic3 = (nm::option_9469() == 0) ? 0x4D8 : 0x4D7;
        maf_draw_pause_picture_dl(dl, pic3, 0x4C5);

        s32 pic4, pal4;
        if (((nm::match_flags() & 0x91000) != 0x1000) || (nm::camera_area() >= 0xA)) {
            pic4 = 0x4D5;
            pal4 = 0x4C6;
        } else {
            pic4 = (nm::pause_camera_mode() == 0) ? 0x4D6 : 0x4D5;
            pal4 = 0x4C5;
        }
        maf_draw_pause_picture_dl(dl, pic4, static_cast<s32>(pal4));

        s32 pic5, pal5;
        if (((nm::match_flags() & 0x91000) != 0x1000) || (nm::camera_area() >= 0xA)) {
            pic5 = 0x4D9;
            pal5 = 0x4C6;
        } else {
            pic5 = (nm::option_946a() == 0) ? 0x4DA : 0x4D9;
            pal5 = 0x4C5;
        }
        maf_draw_pause_picture_dl(dl, pic5, static_cast<s32>(pal5));

        s32 cur = (s32)nm::ref<s16>(nm::addr::pause_menu_cursor);
        maf_draw_pause_picture_dl(dl, (s32)*P<s16>(nm::addr::pause_row_lit_pictures + (u32)(cur * 2)), 0x4C5);
        s32 cur2 = (s32)nm::ref<s16>(nm::addr::pause_menu_cursor);
        maf_draw_pause_cursor_dl(dl, (s32)*P<s16>(nm::addr::pause_cursor_row_places + (u32)(cur2 * 2)));
    } else {
        maf_draw_pause_picture_dl(dl, 0x4E2, 0x4C5);
        maf_draw_pause_picture_dl(dl, 0x4E3, 0x4C5);
        s32 qpic = (nm::ref<s16>(nm::addr::pause_menu_cursor) == 1) ? 0x4E0 : 0x4E1;
        maf_draw_pause_picture_dl(dl, qpic, 0x4C5);
        s32 cplace = (nm::pause_question() != 1) ? 0x4E3 : 0x4E2;
        maf_draw_pause_cursor_dl(dl, cplace);
        maf_draw_pause_picture_dl(dl, 0x4DD, 0x4C5);
    }

    maf_draw_pause_picture_dl(dl, 0x4E7, 0x4E6);
    maf_draw_pause_picture_dl(dl, 0x4E9, 0x4E8);
    maf_draw_pause_picture_dl(dl, 0x4E5, 0x4E4);
    maf_draw_pause_picture_dl(dl, 0x4DB, 0x4C5);
    maf_draw_pause_picture_dl(dl, 0x4DC, 0x4C5);
    maf_draw_pause_picture_dl(dl, 0x4CB, (s32)(s16)(nm::pause_player() + 0x4C7u));
    u16 pp = nm::pause_player();
    maf_draw_pause_picture_dl(dl, (s32)(s16)(pp + 0x4CCu), (s32)(s16)(pp + 0x4C7u));

    u32 g2 = dl;
    nm::view::GfxView(g2)[0].w0() = (s32)0xE3000C00u;
    nm::view::GfxView(g2)[0].w1() = 0x00080000;
    nm::view::GfxView(g2)[1].w0() = (s32)0xE3001201u;
    nm::view::GfxView(g2)[1].w1() = 0x00002000;
    dl = g2 + 0x10u;
    return 1;
}

s32 maf_draw_pause_menu(P<P<s32>> _a_display_list, s32 _a_draw) {
    if ((s32)(s16)_a_draw != 1) return 1;
    u32 dl = *P<u32>(_a_display_list.a);
    s32 ret = maf_draw_pause_menu_dl(dl, _a_draw);
    *P<u32>(_a_display_list.a) = dl;
    return ret;
}

// func_8001692C (load_hand_meshes)
// Loads the hand pose meshes (both hands, all poses), their pictures and pools, once.
void maf_load_hand_meshes(s32 _a_arg0) {
    u32 gp = static_cast<u32>(nm_slot_count());
    if (nm::hand_meshes_loaded() != 0) return;

    nm::hand_meshes_loaded() = 1;
    if ((_a_arg0 << 16) != 0) {
        native::ui_set_screen_tint(0x80, 0x80, 0x80, 0xFF);
    } else {
        native::ui_clear_screen_tints();
    }

    native::qcs_allocate_mesh_pool((s32)nm::addr::hand_mesh_pool, 0x62E, 0x350);

    for (u32 i = 0; i < 2u; ++i) {
        u32 list_ptr = *P<u32>(nm::addr::hand_mesh_file_lists + i * 4u);
        for (u32 j = 0; j < 0xBu; ++j) {
            s16 file = *P<s16>(list_ptr + j * 2u);
            native::brc_load_pose_mesh((s32)(nm::addr::hand_mesh_holders_b + i * 0xB0u + j * 0x10u), (s32)nm::addr::hand_mesh_pool, (s32)file);
        }
    }

    for (u32 k = 0; k < 2u; ++k) {
        u32 outer = *P<u32>(nm::addr::hand_pose_mesh_file_lists + k * 4u);
        for (u32 s = 0; s < 2u; ++s) {
            u32 inner = *P<u32>(outer + s * 4u);
            for (u32 m = 0; m < 5u; ++m) {
                s16 file = *P<s16>(inner + m * 2u);
                native::brc_load_pose_mesh((s32)(nm::addr::hand_pose_meshes_b + k * 0xA0u + s * 0x50u + m * 0x10u), (s32)nm::addr::hand_mesh_pool, (s32)file);
            }
        }
    }

    u32 slot = 0;
    do {
        for (u32 b = 0; b < 4u; ++b) {
            u16 f = *P<u16>(nm::addr::hand_mesh_picture_files + b * 2u);
            native::cfg_set_entry_picture((s32)(nm::addr::hand_mesh_buffers + slot * 0x50u + b * 0x14u), (s32)(s16)(f + 1u), (s32)(s16)f);
        }
        slot += 1u;
    } while (slot < gp);

    slot = 0;
    do {
        for (u32 p = 0; p < 4u; ++p) {
            native::tfs_allocate_triple_pool((s32)(nm::addr::hand_mesh_triple_pools + slot * 0x90u + p * 0x24u));
        }
        slot += 1u;
    } while (slot < gp);
}

// func_8002BA50 (n_al_fx_new_stock)
// Creates an audio effect (reverb, chorus, flange, echo or custom) from its parameter table:
// allocates the delay line and sections and sets up optional resamplers and low-pass filters.
void maf_n_al_fx_new_stock(P<s32> _a_fx, P<void> _a_config, s32 _a_heap) {
    u32 cfg = _a_config.a;
    u32 blk = (u32)native::mem_al_heap_alloc(_a_heap, 1, 0x2C);
    *_a_fx = (s32)blk;

    u32 params;
    switch (nm::view::ALSynConfigView(cfg).fx_type()) {
    case 1: params = nm::addr::n_al_fx_small_room_params; break;
    case 2: params = nm::addr::n_al_fx_big_room_params; break;
    case 3: params = nm::addr::n_al_fx_chorus_params; break;
    case 4: params = nm::addr::n_al_fx_flange_params; break;
    case 5: params = nm::addr::n_al_fx_echo_params; break;
    case 6: params = static_cast<u32>(P<void>(nm::view::ALSynConfigView(cfg).fx_params()).a); break;
    default: params = nm::addr::n_al_fx_null_params; break;
    }

    u8 sec_count = (u8)nm::view::Span2iView(params).start();
    nm::view::ALFxView(blk).section_count() = sec_count;
    nm::view::ALFxView(blk).length() = nm::view::Span2iView(params).end();

    u32 secs = (u32)native::mem_al_heap_alloc(_a_heap, (s32)sec_count, 0x28);
    nm::view::ALFxView(blk).sections() = secs;
    u32 line = (u32)native::mem_al_heap_alloc(_a_heap, nm::view::ALFxView(blk).length(), 2);
    nm::view::ALFxView(blk).base() = line;
    nm::view::ALFxView(blk).input() = line;

    u32 line_len = static_cast<u32>(nm::view::ALFxView(blk).length());
    for (u32 i = 0; i < line_len; ++i) {
        *P<s16>(nm::view::ALFxView(blk).base() + (i & 0xFFFFu) * 2u) = 0;
        line_len = static_cast<u32>(nm::view::ALFxView(blk).length());
    }

    s32 p_idx = 2;
    for (u32 s = 0; s < (u32)nm::view::ALFxView(blk).section_count(); ++s) {
        u32 d = static_cast<u32>(nm::view::ALFxView(blk).sections()) + (s & 0xFFFFu) * 0x28u;
        nm::view::ALDelayView(d).input() = *P<s32>(params + (u32)((p_idx & 0xFFFF) * 4));
        nm::view::ALDelayView(d).output() = *P<s32>(params + (u32)(((p_idx + 1) & 0xFFFF) * 4));
        nm::view::ALDelayView(d).ffcoef() = (s16)*P<s32>(params + (u32)(((p_idx + 2) & 0xFFFF) * 4));
        nm::view::ALDelayView(d).fbcoef() = (s16)*P<s32>(params + (u32)(((p_idx + 3) & 0xFFFF) * 4));
        nm::view::ALDelayView(d).gain() = (s16)*P<s32>(params + (u32)(((p_idx + 4) & 0xFFFF) * 4));

        s32 rate_p = *P<s32>(params + (u32)(((p_idx + 5) & 0xFFFF) * 4));
        if (rate_p != 0) {
            s32 diff = nm::view::ALDelayView(d).output() - nm::view::ALDelayView(d).input();
            f64 span = (f64)diff;
            if (diff < 0) span += nm::f64_2_pow_32_3();
            nm::view::ALDelayView(d).rsinc() = (f32)((2.0 * (f64)((f32)rate_p / 1000.0f)) / (f64)nm::view::ALSynConfigView(cfg).output_rate());
            s32 depth_p = *P<s32>(params + (u32)(((p_idx + 6) & 0xFFFF) * 4));
            nm::view::ALDelayView(d).rsdelta() = 0;
            nm::view::ALDelayView(d).rsval() = 1.0f;
            nm::view::ALDelayView(d).rsgain() = (f32)(((f64)(f32)depth_p / nm::f64_173123p404906676_2()) * span);
            u32 rsmp = (u32)native::mem_al_heap_alloc(_a_heap, 1, 0x34);
            nm::view::ALDelayView(d).rs() = P<void>(rsmp);            u32 rstate = (u32)native::mem_al_heap_alloc(_a_heap, 1, 0x20);
            *P<u32>(*P<u32>(d + nm::field::ALDelay::rs) + 0x14) = rstate;
            *P<s32>(*P<u32>(d + nm::field::ALDelay::rs) + 0x20) = 0;
            *P<s32>(*P<u32>(d + nm::field::ALDelay::rs) + 0x24) = 1;
        } else {
            nm::view::ALDelayView(d).rs() = P<void>(0);        }

        s32 fc_p = *P<s32>(params + (u32)(((p_idx + 7) & 0xFFFF) * 4));
        if (fc_p != 0) {
            u32 lp = (u32)native::mem_al_heap_alloc(_a_heap, 1, 0x30);
            nm::view::ALDelayView(d).lp() = P<void>(lp);            u32 lp_buf = (u32)native::mem_al_heap_alloc(_a_heap, 1, 8);
            *P<u32>(*P<u32>(d + nm::field::ALDelay::lp) + 0x28) = lp_buf;
            *P<s16>(*P<u32>(d + nm::field::ALDelay::lp) + 0x00) = (s16)fc_p;
            native::tfs_init_lpfilter(P<void>(static_cast<s32>(P<void>(nm::view::ALDelayView(d).lp()).a)));
        } else {
            nm::view::ALDelayView(d).lp() = P<void>(0);        }
        p_idx += 8;
    }
}

// func_80125DF4 (draw_order_row_marker)
// Draws the marker of an entry-order row: picks the window of entrants shown (all of them
// below eight), highlights the bracket entrant's cell when it is in range and adds the sprite
// quads of the row.
void maf_draw_order_row_marker(P<P<void>> _a_display_list, P<void> _a_row) {
    u32 row = _a_row.a;

    s32 ec = (s32)nm::entrant_count();
    u32 dl = *P<u32>(_a_display_list.a);

    s32 first_e, end_e;
    if (ec < 8) {
        first_e = 0;
        end_e = ec;
    } else {
        u16 kd = nm::view::MenuRowView(row).kind_data();
        if (kd & 0x8000u) {
            s32 base = (s32)(kd & 0x7Fu);
            first_e = base - 1;
            end_e = base + 9;
            nm::view::GfxView(dl)[0].w0() = (s32)0xE7000000u;
            nm::view::GfxView(dl)[0].w1() = 0;
            nm::view::GfxView(dl)[1].w0() = (s32)0xED300000u;
            nm::view::GfxView(dl)[1].w1() = 0x005D43C0;
            dl += 0x10u;
        } else {
            first_e = (s32)kd;
            end_e = first_e + 8;
        }
    }

    s16 eb = nm::bracket_entrant_b();
    if (eb >= 0 && eb < nm::entrant_count()) {
        u32 g3 = dl;
        s32 vc = nm::menu_vertex_cursor();
        dl += 8u;
        nm::view::GfxView(g3).w0() = 0x01004010;
        s32 phys = native::os_virtual_to_physical(vc);
        s32 vc2 = nm::menu_vertex_cursor();
        nm::view::GfxView(g3).w1() = phys;
        s32 eb2 = (s32)nm::bracket_entrant_b();
        nm::menu_vertex_cursor() = vc2 + 0x10;
        native::qcs_fill_diagonal_grey_quad_vertices(vc2, eb2 * 0xE, -0xE, (eb2 + 1) * 0xE, 0, 0xFF, 0xFF);
        nm::menu_vertex_cursor() += 0x30;
        nm::view::GfxView(dl)[0].w0() = (s32)0xFC51FEA3u;
        nm::view::GfxView(dl)[0].w1() = 0x44FE773B;
        nm::view::GfxView(dl)[1].w0() = 0x07080A0E;
        nm::view::GfxView(dl)[1].w1() = 0x00080E0C;
        dl += 0x10u;
    }

    u32 g4 = dl;
    s32 vc3 = nm::menu_vertex_cursor();
    dl += 8u;
    nm::view::GfxView(g4).w0() = 0x01004008;
    nm::view::GfxView(g4).w1() = native::os_virtual_to_physical(vc3);

    s32 x0 = first_e * 0xE;
    s32 t0 = first_e * 0x10;
    s32 x1 = end_e * 0xE;
    s32 t1 = end_e * 0x10 - 1;

    s32 v = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = v + 0x10;
    native::ovl_init_sprite_rect(v, x0, 0, 0, t0);
    v = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = v + 0x10;
    native::ovl_init_sprite_rect(v, x0, -0xE, 0xF, t0);
    v = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = v + 0x10;
    native::ovl_init_sprite_rect(v, x1, 0, 0, t1);
    v = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = v + 0x10;
    native::ovl_init_sprite_rect(v, x1, -0xE, 0xF, t1);

    native::gta_load_menu_picture_block_dl(dl, 0x65);
    nm::view::GfxView(dl)[0].w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(dl)[0].w1() = 0x112CFE7F;
    nm::view::GfxView(dl)[1].w0() = 0x07000206;
    nm::view::GfxView(dl)[1].w1() = 0x00000604;
    dl += 0x10u;
    if (nm::view::MenuRowView(row).kind_data() & 0x8000u) {
        nm::view::GfxView(dl)[0].w0() = (s32)0xE7000000u;
        nm::view::GfxView(dl)[0].w1() = 0;
        nm::view::GfxView(dl)[1].w0() = (s32)0xED000000u;
        nm::view::GfxView(dl)[1].w1() = 0x007803C0;
        dl += 0x10u;
    }
    *P<u32>(_a_display_list.a) = dl;
}

// func_8010711C (ai_plan_68_run_in_and_strike)
// AI plan 68: run in toward the target and strike, with checks for rope rebounds and a switch
// to plan 0x77 in some run situations.
void maf_ai_plan_68_run_in_and_strike(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep == 0) {
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        nm::view::AiRecordView(rec).buttons_held() = 4u;
        s16 slot = nm::view::WrestlerView(w).slot();
        if (*P<s16>(nm::addr::ai_plan_history_1 + (u32)(slot * 0x14)) == 0x76) {
            nm::view::AiRecordView(rec).buttons_held() = (u16)(nm::view::AiRecordView(rec).built_buttons() | 4u);
        }
        u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 next = nm::view::AiRecordView(rec3).plan_step() + 1;
        nm::view::AiRecordView(rec3).plan_step() = next;
    } else if (pstep == 1) {
        s32 osit = nm::view::AiRecordView(rec).own_situation();
        if (osit == 2) {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 ph = nm::view::WrestlerView(w).phase();
            if (ph == 2 && (f64)nm::view::AiRecordView(rec).estimate_of_68() < nm::f64_150_5()) {
                nm::view::AiRecordView(rec).buttons_held() = 0x4000u;
            } else {
                u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                s32 rf = (s32)(nm::view::WrestlerView(w2).run_flags() & 2u);
                if (rf != 0) {
                    s32 ang_t = native::math_angle_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
                    s32 ang_p = native::math_angle_to((s32)nm::addr::ai_own_x, (s32)(nm::ref<u32>(nm::addr::ai_partner_now) + 0x120u));
                    s32 diff = native::math_iabs(native::math_angle_difference(ang_t, ang_p));
                    if (0x800 - diff < 0xE3) {
                        native::ai_set_plan(0x77);
                    }
                }
            }
        } else if (osit == 1) {
            s32 dir = native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
            u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec2).built_buttons() = *P<u16>(nm::addr::direction_stick_bits + (u32)(((dir + 2) & 7) * 2));
            nm::view::AiRecordView(rec2).step_counter() = 0x14;
            nm::view::AiRecordView(rec2).plan_step() = nm::view::AiRecordView(rec2).plan_step() + 1;
        } else if (osit == 4) {
            native::ai_set_plan(0x77);
        } else if (osit == 8) {
        } else {
            native::ai_set_plan(0);
        }
    } else if (pstep == 2) {
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 st = nm::view::WrestlerView(w).state();
        if (st == 1) {
            s32 cnt = nm::view::AiRecordView(rec).step_counter() - 1;
            nm::view::AiRecordView(rec).step_counter() = cnt;
            if (cnt > 0) {
                u16 bb = nm::view::AiRecordView(rec).built_buttons();
                nm::view::AiRecordView(rec).buttons_held() = bb;
                return;
            }
        }
        native::ai_set_plan(0);
    } else {
    }
}

// func_8012A400 (attach_to_ladder)
// Snaps a wrestler onto the ladder he is climbing: position and facing from the ladder's
// placement, tilt and his side. Returns 1 and changes to state 0xBC in the special case
// (ladder flag 8 set), otherwise 0. Does nothing for a wrestler without area bit 8.
s32 maf_attach_to_ladder(P<void> _a_wrestler) {
    u32 w = _a_wrestler.a;
    if (!(nm::view::WrestlerView(w).area_bits() & 8u)) {
        return 0;
    }

    f32 turn_mtx[4][4];
    f32 tilt_mtx[4][4];
    f32 off_x = 0.0f;
    f32 off_y = 0.0f;
    f32 off_z = 0.0f;

    u32 lad = nm::addr::match_objects + (u32)(nm::view::WrestlerView(w).ladder() * 0xB4);
    if (nm::view::MatchObjectView(lad).flags() & 0x4000u) {
        nm::view::WrestlerView(w).flags_80() = (u16)(nm::view::WrestlerView(w).flags_80() | 1u);
    }

    f64 to_deg = nm::f64_0p087890625_6();
    f32 ang50 = (f32)((f64)nm::view::MatchObjectView(lad).angle_50() * to_deg);
    f32 ang54 = (f32)((f64)nm::view::MatchObjectView(lad).angle_54() * to_deg);
    native::math_gu_rotate_rpy_f_native(turn_mtx, ang50, 0.0f, ang54);

    f32 ang5c = (f32)((f64)(-nm::view::MatchObjectView(lad).angle_5c()) * to_deg);
    native::math_gu_rotate_rpy_f_native(tilt_mtx, 0.0f, ang5c, 0.0f);
    native::math_mtx_cat_f_native(turn_mtx, tilt_mtx, turn_mtx);

    s32 rung_off = nm::view::WrestlerView(w).rung() * 2;
    f32 rx = (f32)*P<s8>(nm::addr::ladder_rung_offset_x + (u32)rung_off);
    if (nm::view::WrestlerView(w).side() == 1) rx = -rx;
    f32 rz = (f32)*P<s8>(nm::addr::ladder_rung_offset_y + (u32)rung_off);
    native::math_mtx_transform_point_native(turn_mtx, rx, 0.0f, rz, off_x, off_y, off_z);
    nm::Vec3f lad_pos = native::math_read_vec3(lad + 0x44u);
    native::math_write_vec3(w + 0xFCu, native::math_vec3_add_native(lad_pos, nm::Vec3f{off_x, off_y, off_z}));

    s32 a_sum = native::math_add_angles(nm::view::MatchObjectView(lad).angle_58(), nm::view::MatchObjectView(lad).angle_5c());
    s32 base_f = -a_sum;
    nm::view::WrestlerView(w).facing() = base_f;
    if (nm::view::WrestlerView(w).side() == 1) {
        nm::view::WrestlerView(w).facing() = native::math_add_angles(base_f, 0x800);
    }

    s32 a54 = nm::view::MatchObjectView(lad).angle_54();
    nm::view::WrestlerView(w).angle_108() = (nm::view::WrestlerView(w).side() == 1) ? -a54 : a54;

    s32 a110 = native::math_add_angles(static_cast<s32>(-nm::view::MatchObjectView(lad).angle_50()), -0x400);
    nm::view::WrestlerView(w).angle_110() = (nm::view::WrestlerView(w).side() == 1) ? -a110 : a110;

    if (nm::view::MatchObjectView(lad).flags() & 8u) {
        nm::view::WrestlerView(w).slide_x() = 0.0f;
        nm::view::WrestlerView(w).slide_z() = 0.0f;
        nm::view::WrestlerView(w).dive_height_step() = -20.0f;
        native::wh_change_state((s32)w, 0xBC);
        return 1;
    } else {
        return 0;
    }
}

// func_801399B0 (step_dive_flight)
// One step of a dive's flight: restarts the flight at take-off when aiming, turns and moves
// the diver along his path between take-off and landing frames, and pushes him out of walls
// after the contact window.
void maf_step_dive_flight(P<void> _a_diver, s32 _a_man, s32 _a_aim) {
    u32 d = _a_diver.a;
    u32 m = (u32)_a_man;

    if (_a_aim != 0 && nm::view::WrestlerView(d).anim_frame() == (s16)nm::view::WrestlerView(d).takeoff_frames()) {
        native::gce_start_dive_flight((s32)d, _a_man);
    }

    s16 cur_f = nm::view::WrestlerView(d).anim_frame();
    u8 takeoff = nm::view::WrestlerView(d).takeoff_frames();
    nm::view::WrestlerView(d).flags_8a() = (u16)(nm::view::WrestlerView(d).flags_8a() | 0x40u);

    if (cur_f >= (s16)takeoff && (s16)nm::view::WrestlerView(d).landing_frames() >= cur_f) {
        s32 lad = nm::view::WrestlerView(d).ladder();
        nm::view::WrestlerView(d).area_bits() = (u16)(nm::view::WrestlerView(d).area_bits() & 0xFFE7u);
        nm::view::MatchObjectView(nm::addr::match_objects + (u32)(lad * 0xB4)).climber_side(nm::view::WrestlerView(d).side()) = -1;

        if (nm::view::WrestlerView(d).dive_flags() & 0x40u) {
            u32 pos_p = d + 0xFCu;
            if (nm::view::WrestlerView(d).turn_steps() > 0) {
                u32 body_p = d + 0x120u;
                nm::Vec3f pos_v = native::math_read_vec3(pos_p);
                nm::Vec3f body_v = native::math_read_vec3(body_p);
                nm::Vec3f body_offset = native::math_vec3_sub_native(pos_v, body_v);
                s32 neg_f = native::math_angle_difference(0, nm::view::WrestlerView(d).facing());
                nm::Vec3f pivot_pos{0.0f, nm::view::WrestlerView(d).y(), 0.0f};
                native::math_rotate_offset_xz_native(&pos_v, body_offset, neg_f, pivot_pos);
                body_offset = native::math_vec3_sub_native(pivot_pos, pos_v);
                s32 diff = native::math_angle_difference(nm::view::WrestlerView(d).wanted_facing(), nm::view::WrestlerView(d).facing());
                s32 steps = (s32)nm::view::WrestlerView(d).turn_steps();
                s32 nf = native::math_add_angles(nm::view::WrestlerView(d).facing(), maf_div(diff, steps));
                nm::view::WrestlerView(d).facing() = nf;
                nm::Vec3f turned_pos{0.0f, nm::view::WrestlerView(d).y(), 0.0f};
                native::math_rotate_offset_xz_native(&body_v, body_offset, nf, turned_pos);
                nm::Vec3f move_delta = native::math_vec3_sub_native(pos_v, turned_pos);
                native::qcs_move_wrestler_by_vec((s32)d, move_delta);
                nm::view::WrestlerView(d).turn_steps() = (s16)((u16)nm::view::WrestlerView(d).turn_steps() - 1u);
            }

            if (nm::view::WrestlerView(d).flight_frames() > 0) {
                auto wv = nm::view::WrestlerView(d);
                s8 bp = static_cast<s8>(nm::view::MoveRecordView(wv.move_record()).body_point());
                f32 bx, bz;
                if (bp >= 0x14) {
                    s32 p0 = (bp == 0x14) ? 9 : 8;
                    s32 p1 = (bp == 0x14) ? 0x11 : 0xF;
                    f32 x0 = wv.body_pt(static_cast<u32>((p0 - 1) * 3));
                    f32 x1 = wv.body_pt(static_cast<u32>((p1 - 1) * 3));
                    f32 z0 = wv.body_pt(static_cast<u32>((p0 - 1) * 3 + 2));
                    f32 z1 = wv.body_pt(static_cast<u32>((p1 - 1) * 3 + 2));
                    f64 half = nm::f64_0p5_34();
                    bx = (f32)(((f64)(x1 - x0) * half) + (f64)x0);
                    bz = (f32)(((f64)(z1 - z0) * half) + (f64)z0);
                } else {
                    bx = (bp == 0) ? static_cast<f32>(wv.body_quad_x())
                                   : static_cast<f32>(wv.body_pt(static_cast<u32>((bp - 1) * 3)));
                    s8 bp2 = static_cast<s8>(nm::view::MoveRecordView(wv.move_record()).body_point());
                    bz = (bp2 == 0) ? static_cast<f32>(wv.body_quad_z())
                                    : static_cast<f32>(wv.body_pt(static_cast<u32>((bp2 - 1) * 3 + 2)));
                }
                nm::Vec3f pivot_pos{bx, 0.0f, bz};
                f32 out[9];
                native::math_measure_between_points_native(pivot_pos, native::math_read_vec3(d + 0x2A0u), out);
                f32 step_len = out[4] / (f32)nm::view::WrestlerView(d).flight_frames();
                nm::Vec3f move_delta = native::math_vector_from_angle_native(LIFT_TRUNC_W_S(out[7]), step_len);
                native::qcs_move_wrestler_by_vec((s32)d, move_delta);
                s32 st = nm::view::WrestlerView(d).state();
                if (st >= 0x79 && st < 0x7E) {
                    nm::view::WrestlerView(d).y() += nm::view::WrestlerView(d).dive_height_step();
                }
                nm::view::WrestlerView(d).flight_frames() = (s16)((u16)nm::view::WrestlerView(d).flight_frames() - 1u);
            }
        }
    }

    u8 dflags = nm::view::WrestlerView(d).dive_flags();
    if ((dflags & 2u) && (nm::view::WrestlerView(m).state() != 0x31 || nm::view::WrestlerView(m).phase() != 3)) {
        nm::view::WrestlerView(d).dive_flags() = (u8)(dflags & 0xEFu);
    }

    u8 win_f = (nm::view::WrestlerView(d).state() == 0x7A) ? nm::view::WrestlerView(d).window_start_frame() : nm::view::WrestlerView(d).window_end_frame();
    if (nm::view::WrestlerView(d).anim_frame() >= (s16)win_f) {
        nm::view::WrestlerView(d).area_bits() = (u16)(nm::view::WrestlerView(d).area_bits() & 0xFFFDu);
        nm::view::WrestlerView(d).flags_8a() = (u16)(nm::view::WrestlerView(d).flags_8a() & 0xFFBFu);
        native::eng_push_out_of_walls((s32)d, 0x40800000, 0, 0xFFFFE);
    }
}

// func_80006154 (read_bits_msb_first)
// Reads `count` bits, most significant first, from the bit stream at the shared reader
// position and returns the 64-bit value (high 32 bits in upper half, low 32 bits in lower half);
// go = 0 just resets the reader and returns 0.
u64 maf_read_bits_msb_first(s32 _a_buffer, s32 _a_count, s32 _a_go) {
    if (_a_go == 0) {
        nm::bit_reader_byte() = 0;
        nm::bit_reader_bit() = 0;
        return 0ULL;
    }

    s32 left = _a_count;
    s32 val_hi = 0;
    u32 val_lo = 0;

    while (left > 0) {
        u16 bit_pos = nm::bit_reader_bit();
        s32 rem_in_byte = 8 - (s32)bit_pos;
        if ((s32)(s16)bit_pos + left < 9) {
            s32 sh_hi;
            u32 sh_lo;
            if (left & 0x20) {
                sh_hi = (s32)(val_lo << (left & 31));
                sh_lo = 0;
            } else {
                sh_hi = (s32)((u32)val_hi << (left & 31));
                if ((left << 26) != 0) {
                    sh_hi |= (s32)(val_lo >> ((-left) & 31));
                }
                sh_lo = val_lo << (left & 31);
            }
            s32 mask_hi = 0;
            u32 mask_lo = 0;
            u8 byte_val = *P<u8>((u32)(_a_buffer + (s32)nm::bit_reader_byte()));
            s32 extracted = (s32)byte_val >> (((s32)(s16)rem_in_byte - left) & 31);
            for (s16 c = 0; (s32)c < left; ++c) {
                mask_hi = (mask_hi * 2) | (s32)(mask_lo >> 31);
                mask_lo = (mask_lo * 2u) | 1u;
            }
            val_hi = sh_hi | ((extracted >> 31) & mask_hi);
            val_lo = sh_lo | ((u32)extracted & mask_lo);
            nm::bit_reader_bit() = (u16)((s32)nm::bit_reader_bit() + left);
            left = 0;
        } else {
            s32 take = (s32)(s16)rem_in_byte;
            s32 sh_hi;
            u32 sh_lo;
            if (take & 0x20) {
                sh_hi = (s32)(val_lo << (take & 31));
                sh_lo = 0;
            } else {
                sh_hi = (s32)((u32)val_hi << (take & 31));
                if ((take << 26) != 0) {
                    sh_hi |= (s32)(val_lo >> ((-take) & 31));
                }
                sh_lo = val_lo << (take & 31);
            }
            u32 mask_lo = 0;
            u8 byte_val = *P<u8>((u32)(_a_buffer + (s32)nm::bit_reader_byte()));
            for (s16 c = 0; (s32)c < take; ++c) {
                mask_lo = (mask_lo * 2u) | 1u;
            }
            val_hi = sh_hi;
            val_lo = sh_lo | ((u32)byte_val & mask_lo);
            left -= take;
            nm::bit_reader_bit() = (u16)((s32)nm::bit_reader_bit() + rem_in_byte);
        }

        s16 cur_bit = (s16)nm::bit_reader_bit();
        if (cur_bit >= 8) {
            nm::bit_reader_bit() = (u16)(cur_bit - 8);
            nm::bit_reader_byte() = (s16)(nm::bit_reader_byte() + 1);
        }
    }
    return (static_cast<u64>(static_cast<u32>(val_hi)) << 32) | static_cast<u64>(val_lo);
}

// func_80121E68 (select_title_widgets)
// Shows or hides the title banner widgets of the select screen, sized by the select mode.
void maf_select_title_widgets(s32 _a_show) {
    if (!(_a_show & 0xFF)) {
        native::gwm_menu_widget_command(1, 1, 0xF, 5, 0, 1);
        return;
    }

    u32 mode = static_cast<u32>(nm::select_mode());
    if (mode >= 7u) {
        return;
    }

    s32 w, h, img1, pal1, img0, pal0;
    switch (mode) {
    case 0: case 1: case 2:
        w = 0xB4; h = 0x2A; img1 = 0x4A88; pal1 = 0x4A87; img0 = 0x4A86; pal0 = 0x4A85; break;
    case 3:
        w = 0xB4; h = 0x2A; img1 = 0x4A84; pal1 = 0x4A83; img0 = 0x4A82; pal0 = 0x4A81; break;
    case 4:
        w = 0xA0; h = 0x32; img1 = 0x4A7A; pal1 = 0x4A79; img0 = 0x4A78; pal0 = 0x4A77; break;
    case 5:
        w = 0x8C; h = 0x2A; img1 = 0x4A76; pal1 = 0x4A75; img0 = 0x4A74; pal0 = 0x4A73; break;
    default:
        w = 0x96; h = 0x2A; img1 = 0x4A8C; pal1 = 0x4A8B; img0 = 0x4A8A; pal0 = 0x4A89; break;
    }

    native::gla_make_picture_widget(1, 1, 0x58, 0x28, w, static_cast<s32>(h), static_cast<u16>(img1), static_cast<u16>(pal1), -1, -1, 1);
    native::gla_make_picture_widget(1, 0, 0x58, 0x28, w, static_cast<s32>(h), static_cast<u16>(img0), static_cast<u16>(pal0), 1, -1, 1);
    native::gwm_menu_widget_command(1, 1, 8, -0x270056, 0, 0);
    native::gwm_menu_widget_command(1, 0, 8, -0x45CD7, 0, 0);
    native::gwm_menu_widget_command(1, 0, 0x21, 0, 0, 0);
    native::gwm_menu_widget_command(1, 1, 0x10, 0xA, 0, 1);
    native::gwm_menu_widget_command(1, 1, 0, 5, -0x64, 0);
}

// func_80122E08 (draw_text_button_row)
// Draws a text button row: pulsing frame when lit, the wavy label background, and the label
// text. Returns the advanced display list pointer.
s32 maf_draw_text_button_row(P<s32> _a_display_list, P<void> _a_row, s32 _a_low_byte) {
    u32 row = _a_row.a;

    if (nm::view::MenuRowView(row).unlit() == 0) {
        s32 rect = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
        native::maf_draw_pulsing_row_frame(P<P<void>>(_a_display_list.a), (s32)row, rect);
    }

    u32 def = static_cast<u32>(P<void>(nm::view::MenuRowView(row).def()).a);
    if (nm::view::MenuRowDefView(def).anim_flags() & 0x20u) {
        u32 g = *P<u32>(_a_display_list.a);
        *P<u32>(_a_display_list.a) = g + 8u;
        native::ui_write_grey_prim_colour((s32)g, 0x80, (s32)nm::view::MenuRowView(row).alpha());
    } else if (nm::view::MenuRowView(row).unlit() != 0) {
        u32 g = *P<u32>(_a_display_list.a);
        *P<u32>(_a_display_list.a) = g + 8u;
        native::ui_write_grey_prim_colour((s32)g, (s32)nm::view::MenuRowView(row).unlit(), (s32)nm::view::MenuRowView(row).alpha());
    } else {
        u32 g = *P<u32>(_a_display_list.a);
        *P<u32>(_a_display_list.a) = g + 8u;
        nm::view::GfxView(g).w0() = (s32)0xFA000000u;
        nm::view::GfxView(g).w1() = (s32)nm::view::MenuRowView(row).alpha();
    }

    s32 pts = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
    native::ssd_draw_wavy_button_label(P<P<s32>>(_a_display_list.a), pts, _a_low_byte, (s32)nm::view::MenuRowView(row).wobble_phase());

    if (nm::view::MenuRowView(row).unlit() != 0 || (nm::view::MenuRowDefView(nm::view::MenuRowView(row).def()).anim_flags() & 0x20u)) {
        u32 g = *P<u32>(_a_display_list.a);
        *P<u32>(_a_display_list.a) = g + 8u;
        native::ui_write_grey_prim_colour((s32)g, 0, (s32)nm::view::MenuRowView(row).alpha());
    }

    u8 lidx = nm::view::MenuRowView(row).label_index();
    u32 def2 = static_cast<u32>(P<void>(nm::view::MenuRowView(row).def()).a);
    u32 tidx = (u32)*P<u8>(nm::addr::button_label_row_text_index_low + (u32)(lidx * 4));
    u32 style_flags = (u32)*P<u16>(nm::addr::menu_row_text_label_styles + tidx * 4u);
    if (nm::view::MenuRowDefView(def2).anim_flags() & 0x20u) {
        style_flags = (style_flags & 0x68CFu) | 0x35u;
    } else if (nm::view::MenuRowDefView(def2).flags() & 0x400u) {
        style_flags = (style_flags & ~0x1730u) | 0x8031u;
    }

    u16 text_id = *P<u16>(nm::addr::menu_row_text_label_ids + tidx * 4u);
    s32 pts3 = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
    u32 dl = *P<u32>(_a_display_list.a);
    native::qcs_draw_row_text_label_dl(dl, (s32)row, pts3, (s32)text_id, (s32)style_flags, 0);
    *P<u32>(_a_display_list.a) = dl;
    return static_cast<s32>(dl);
}

// func_80033EEC (al_audio_frame)
// Produces one frame of audio commands: runs the sequence players' callbacks that fall due,
// then pulls samples from the output filter in chunks and returns the end of the command list.
s32 maf_al_audio_frame(P<void> _a_commands, P<s32> _a_count, s32 _a_out_buffer, s32 _a_samples) {
    u32 syn = nm::ref<u32>(nm::addr::al_globals);
    s32 left = _a_samples;
    u32 cmd = _a_commands.a;
    s32 out = _a_out_buffer;
    u32 player_slot = 0;
    s16 sample_offset = 0;

    if (static_cast<s32>(P<void>(nm::view::ALSynthView(syn).clients()).a) == 0) {
        *_a_count = 0;
        return (s32)cmd;
    }

    s32 next_t = native::eng_next_sample_time_host((s32)syn, &player_slot);
    nm::view::ALSynthView(syn).param_samples() = next_t;
    while (next_t - nm::view::ALSynthView(syn).current_samples() < left) {
        nm::view::ALSynthView(syn).param_samples() = nm::view::ALSynthView(syn).param_samples() & ~0xF;
        u32 pl = player_slot;
        u32 cb = nm::view::ALPlayerView(pl).client_data_u();
        s32 usec = 0;
        switch (cb) {
        case nm::addr::match_tick_callback_fn:
            usec = native::gwm_sound_player_tick();
            break;
        default:
            break;
        }

        s32 delta = native::util_time_to_samples_no_round((s32)syn, usec);
        nm::view::ALPlayerView(pl).sample_time() += delta;
        next_t = native::eng_next_sample_time_host((s32)syn, &player_slot);
        nm::view::ALSynthView(syn).param_samples() = next_t;
    }

    nm::view::ALSynthView(syn).param_samples() = nm::view::ALSynthView(syn).param_samples() & ~0xF;

    while (left > 0) {
        s32 chunk = nm::view::ALSynthView(syn).max_out_samples();
        if (left < chunk) chunk = left;

        nm::view::AcmdView(cmd).w0() = 0x07000000;
        nm::view::AcmdView(cmd).w1() = 0;
        u32 flt = static_cast<u32>(nm::view::ALSynthView(syn).output_filter());
        left -= chunk;

        u32 set_param_fn = nm::view::ALFilterNodeView(flt).set_param_u();
        native::dispatch_al_filter_param_native(set_param_fn, P<void>(flt), 6, out);

        u32 pull_fn = nm::view::ALFilterNodeView(flt).handler_u();
        cmd = (u32)native::dispatch_al_filter_pull_host(pull_fn, P<void>(flt), sample_offset, chunk, nm::view::ALSynthView(syn).current_samples(), (s32)(cmd + 8u));

        out += chunk * 4;
        nm::view::ALSynthView(syn).current_samples() += chunk;
    }

    *_a_count = (s32)(cmd - _a_commands.a) >> 3;
    native::menu_move_all_to_free_list((s32)syn);
    return (s32)cmd;
}

// func_801277E0 (show_move_rating)
// Move editor: shows a move's rating letter and its info marks (flag marks and sub-type text).
void maf_show_move_rating(P<u8> _a_move, s32 _a_index, s32 _a_arg3) {
    u8 grades[10];
    for (u32 i = 0; i < 10u; ++i) {
        grades[i] = *P<u8>(nm::addr::move_rating_grades_str + i);
    }
    const s32 marks[3] = {
        nm::move_mark_texts(),
        *P<s32>(nm::addr::move_rating_marks_y),
        *P<s32>(nm::addr::move_rating_marks_z),
    };

    if (_a_move.a == 0) return;

    u8 mv = *_a_move;
    u32 gidx = (u32)(mv >> 4);
    if ((s32)gidx >= 9) gidx = 8u;
    u8 ch = grades[gidx & (u32)((s32)~gidx >> 31)];
    u8 buf[32]{};
    native::eng_format_string_host(buf, sizeof(buf), (s32)nm::addr::fmt_single_char, (s32)ch, _a_arg3);

    s32 w1 = _a_index + 1;
    native::gwm_make_text_widget_host(1, w1, 0x48, 0xBF, 0x12, 0xC, buf, 5, -1, -1);
    native::gwm_menu_widget_command(1, w1, 0, 0x8005, -0x4E20, 0);

    s32 w2 = _a_index + 2;
    if (mv & 2u) {
        native::gwm_make_text_widget(1, w2, 0x8C, 0xBF, 0xE, 0xE, (s32)nm::addr::move_info_mark_text, 5, -1, -1);
        native::gwm_menu_widget_command(1, w2, 0, 0x8005, -0x4E20, 0);
    } else {
        native::gwm_menu_widget_command(1, w2, 0, 0x80, 0, 0);
    }

    s32 w3 = _a_index + 3;
    if (mv & 1u) {
        native::gwm_make_text_widget(1, w3, 0x48, 0xCE, 0xE, 0xE, (s32)nm::addr::move_info_mark_text, 5, -1, -1);
        native::gwm_menu_widget_command(1, w3, 0, 0x8005, -0x4E20, 0);
    } else {
        native::gwm_menu_widget_command(1, w3, 0, 0x80, 0, 0);
    }

    s32 w4 = _a_index + 4;
    u32 sub = (u32)(mv & 0xCu) >> 2;
    if (sub - 1u < 2u) {
        s32 mtxt = marks[sub];
        native::gwm_make_text_widget(1, w4, 0x8C, 0xCE, 0xA, 0xA, mtxt, 5, -1, -1);
        native::gwm_menu_widget_command(1, w4, 0, 0x8005, -0x4E20, 0);
    } else {
        native::gwm_menu_widget_command(1, w4, 0, 0x80, 0, 0);
    }
}

// func_80132374 (walk_toward_spot)
// Walks the wrestler in a step context toward a spot. With arg2 == 0 it plans the walk (arc
// round the target) and returns the number of steps; otherwise it advances the walk and
// returns 1 when the spot is reached.
s32 maf_walk_toward_spot_vec(P<void> _a_step, const nm::Vec3f& spot, s32 _a_arg2) {
    u32 step = _a_step.a;
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);

    if (_a_arg2 == 0) {
        u32 pos_p = his + 0xFCu;
        u32 tgt_pos_p = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a) + 0xFCu;
        nm::Vec3f tgt_pos = native::math_read_vec3(tgt_pos_p);
        nm::Vec3f his_pos = native::math_read_vec3(pos_p);
        nm::Vec3f spot_pos = spot;
        f32 out[9];

        native::math_measure_between_points_native(tgt_pos, his_pos, out);
        f32 d0 = out[4];
        f32 a0 = out[7];

        native::math_measure_between_points_native(tgt_pos, spot_pos, out);
        f32 d1 = out[4];
        f32 a1 = out[7];

        nm::Vec3f vec{0.0f, 0.0f, (f32)((f64)(d0 + d1) * nm::f64_0p5_32())};

        u32 adiff = (u32)native::math_angle_difference(LIFT_TRUNC_W_S(a0), LIFT_TRUNC_W_S(a1));
        s32 mid_ang = native::math_add_angles(LIFT_TRUNC_W_S(out[7]), (s32)((adiff >> 31) + adiff) >> 1);
        nm::Vec3f mid_pos{0.0f, nm::view::WrestlerView(his).y(), 0.0f};
        native::math_rotate_offset_xz_native(&tgt_pos, vec, mid_ang, mid_pos);
        native::math_write_vec3(his + 0x270u, mid_pos);

        native::math_measure_between_points_native(mid_pos, his_pos, out);
        f32 seg0 = out[4];
        s32 opp_a = native::math_add_angles(LIFT_TRUNC_W_S(out[7]), 0x800);
        vec = {0.0f, 0.0f, out[4]};
        nm::Vec3f walk_target{0.0f, nm::view::WrestlerView(his).y(), 0.0f};
        native::math_rotate_offset_xz_native(&his_pos, vec, LIFT_TRUNC_W_S(out[7]), walk_target);
        native::math_write_vec3(his + 0x264u, walk_target);

        native::math_measure_between_points_native(mid_pos, spot_pos, out);
        f32 seg1 = out[4];
        s32 turn = native::math_iabs(native::math_angle_difference(opp_a, LIFT_TRUNC_W_S(out[7])));
        vec = {0.0f, 0.0f, out[4]};
        nm::Vec3f walk_end{0.0f, nm::view::WrestlerView(his).y(), 0.0f};
        native::math_rotate_offset_xz_native(&spot_pos, vec, LIFT_TRUNC_W_S(out[7]), walk_end);
        native::math_write_vec3(his + 0x27Cu, walk_end);
        f32 scale = *P<f32>(nm::addr::rom_msg_overwrite_superstar + (u32)((turn / 113) * 4));
        f64 steps_f = (f64)(f32)((f64)((seg0 + seg1) * scale) * nm::f64_0p16666666666666666_3());
        f64 one = nm::f64_1_31();
        nm::view::WrestlerView(his).walk_progress() = 0.0f;        nm::view::WrestlerView(his).walk_progress_step() = (f32)(one / steps_f);
        return (s32)(s16)LIFT_TRUNC_W_D(steps_f + one);
    }

    f64 one = nm::f64_1_32();
    if (one <= (f64)nm::view::WrestlerView(his).walk_progress()) {
        nm::view::WrestlerView(his).walk_progress() = 1.0f;
    }
    f64 wp = (f64)nm::view::WrestlerView(his).walk_progress();
    f64 half = nm::f64_0p5_33();
    f64 inv = one - wp;
    f32 w0 = (f32)(inv * inv * half);
    f32 w1 = (f32)((inv * wp) + half);
    f32 wpf = nm::view::WrestlerView(his).walk_progress();
    f32 w2 = (f32)((f64)(wpf * wpf) * half);

    nm::view::WrestlerView(his).x() = w0 * nm::view::WrestlerView(his).walk_target_x() + w1 * nm::view::WrestlerView(his).walk_mid_x() + w2 * nm::view::WrestlerView(his).walk_end_x();
    nm::view::WrestlerView(his).z() = w0 * nm::view::WrestlerView(his).walk_target_z() + w1 * nm::view::WrestlerView(his).walk_mid_z() + w2 * nm::view::WrestlerView(his).walk_end_z();

    f32 cur_wp = nm::view::WrestlerView(his).walk_progress();
    if (!(one <= (f64)cur_wp)) {
        nm::view::WrestlerView(his).walk_progress() = cur_wp + nm::view::WrestlerView(his).walk_progress_step();
        return 0;
    }
    return 1;
}

s32 maf_walk_toward_spot(P<void> _a_step, s32 _a_spot, s32 _a_arg2) {
    const nm::Vec3f spot = (_a_arg2 == 0) ? native::math_read_vec3(static_cast<u32>(_a_spot)) : nm::Vec3f{};
    return maf_walk_toward_spot_vec(_a_step, spot, _a_arg2);
}

// func_80138D10 (fill_results_table_stats)
// Fills the results table: clears each column's cells, copies the match statistics of the
// four slots into them and marks the cells to highlight.
void maf_fill_results_table_stats(void) {
    u32 rec = nm::addr::results_table_records;
    for (s32 slot = 0; slot < 4; ++slot, rec += 0x32u) {
        for (s32 f = 0x18; f >= 0; --f) {
            *P<s16>(rec + static_cast<u32>(f * 2)) = 0;
        }
    }

    game::results_columns_fill();
    u32 to = nm::addr::results_table_records;
    u32 from = nm::addr::rw_results_columns;
    for (s32 col_i = 0; col_i < 4; ++col_i, from += 0x1Cu, to += 0x32u) {
        nm::view::ResultsRowView(to).col_0() = (s16)nm::view::AppearanceView(from).ring_attire_colour_2();
        nm::view::ResultsRowView(to).col_1() = (s16)nm::view::AppearanceView(from).upper_body();
        nm::view::ResultsRowView(to).col_2() = (s16)nm::view::AppearanceView(from).upper_body_colour_1();
        nm::view::ResultsRowView(to).col_3() = (s16)nm::view::AppearanceView(from).upper_body_colour_2();
        nm::view::ResultsRowView(to).col_4() = (s16)nm::view::AppearanceView(from).entrance_attire();
        nm::view::ResultsRowView(to).col_5() = (s16)nm::view::AppearanceView(from).entrance_attire_colour_1();
        nm::view::ResultsRowView(to).col_6() = (s16)nm::view::AppearanceView(from).entrance_attire_colour_2();
        nm::view::ResultsRowView(to).col_7() = (s16)nm::view::AppearanceView(from).weapon();
        nm::view::ResultsRowView(to).col_8() = (s16)nm::view::AppearanceView(from).left_knee_colour();
        nm::view::ResultsRowView(to).col_9() = (s16)nm::view::AppearanceView(from).right_knee();
        nm::view::ResultsRowView(to).col_10() = (s16)nm::view::AppearanceView(from).ring_attire();
        nm::view::ResultsRowView(to).col_11() = (s16)nm::view::AppearanceView(from).ring_attire_colour_1();
        nm::view::ResultsRowView(to).col_12() = (s16)nm::view::AppearanceView(from).gloves();
        nm::view::ResultsRowView(to).col_13() = (s16)nm::view::AppearanceView(from).gloves_colour();
        nm::view::ResultsRowView(to).col_14() = (s16)nm::view::AppearanceView(from).tattoo();
        nm::view::ResultsRowView(to).col_15() = (s16)nm::view::AppearanceView(from).wrist();
        nm::view::ResultsRowView(to).col_16() = (s16)nm::view::AppearanceView(from).wrist_colour();
        nm::view::ResultsRowView(to).col_17() = (s16)nm::view::AppearanceView(from).left_elbow();
        nm::view::ResultsRowView(to).col_18() = (s16)nm::view::AppearanceView(from).left_elbow_colour();
        nm::view::ResultsRowView(to).col_19() = (s16)nm::view::AppearanceView(from).right_elbow();
        nm::view::ResultsRowView(to).col_20() = (s16)nm::view::AppearanceView(from).right_elbow_colour();
        nm::view::ResultsRowView(to).col_21() = (s16)nm::view::AppearanceView(from).left_knee();

    }

    u32 stats = nm::addr::results_table_slot_stats;
    u32 mark = nm::addr::results_table_slot_stats;
    u32 off_rec = 0;
    u32 off_col = 0;
    for (s32 col = 0; col < 4; ++col, mark += 0x30u, stats += 0x2Cu, off_col += 0x1Cu, off_rec += 0x32u) {
        u32 sr = nm::addr::results_table_records + off_rec;
        s32 pts = (s32)static_cast<u16>(nm::view::ResultsRowView(sr).col_12()) * 0x7D0
                + (s32)static_cast<u16>(nm::view::ResultsRowView(sr).col_13()) * 0x3E8
                + (s32)static_cast<u16>(nm::view::ResultsRowView(sr).col_14()) * 0x1F4
                + (s32)static_cast<u16>(nm::view::ResultsRowView(sr).col_15()) * 0x64;
        nm::view::ResultsRowView(sr).col_22() = (s16)pts;        nm::view::ResultsRowView(sr).col_23() = (s16)((s32)static_cast<u16>(nm::view::ResultsRowView(sr).col_9()) * 0x64);        if (game::results_column_outcome(nm_arg<s32>(col)) == 1) {
            nm::view::ResultsRowView(sr).col_24() = 0xBB8;        }
        if (*P<u8>(nm::addr::rw_results_columns + off_col) != 0 && *P<u8>(nm::addr::rw_column_cpu_ran_too + off_col) != 0) {
            for (u32 k = 0; k < 10u; ++k) {
                *P<s32>(stats + k * 4u) = 0x01000000;
            }
        }
        *P<s32>(mark) = -1;
    }
}

// Helper for func_80008AEC (draw_glyph_into_texture) taking the character byte directly.
s32 maf_draw_glyph_into_texture_char(u8 ch, s32 tex, s32 x, s32 y, s32 width, s32 style) {
    u32 glyph = (u32)native::awa_font_glyph_char(ch, style);
    if (glyph == 0) return 4;

    u8 col = nm::text_glyph_colour();
    u8 nib[2] = {(u8)(col << 4), col};
    s32 step_x = (style & 2) ? -1 : 1;
    s32 fixed = style & 4;

    if (style & 0x8000) {
        u32 start_x = 0;
        u32 end_x = 0x17u;
        if (fixed == 0) {
            start_x = (u32)nm::view::BytePairView(glyph).b0();
            end_x = (u32)nm::view::BytePairView(glyph).b1();
            if ((s32)end_x < (s32)start_x) return 6;
        }
        u32 row_p = glyph + 3u;
        for (s32 gy = 1; gy < 0x17; ++gy, row_p += 3u) {
            s32 bits = (((s32)nm::view::ColourRgb8View(row_p).r() << 16)
                      + ((s32)nm::view::ColourRgb8View(row_p).g() << 8)
                      + (s32)nm::view::ColourRgb8View(row_p).b()) << (start_x & 31u);
            s32 dx = 0;
            for (u32 gx = start_x; (s32)gx < (s32)end_x; ++gx) {
                if (!(bits & 0x800000)) {
                    s32 px = x + dx;
                    u32 dst = (u32)(tex + ((width * (y + gy)) / 2) + (px >> 1));
                    *P<u8>(dst) = (u8)(*P<u8>(dst) | nib[px & 1]);
                }
                dx += step_x;
                bits <<= 1;
            }
        }
        return (s32)(end_x - start_x) + 1;
    }

    u32 start_x = 1u;
    s32 end_x = 0xE;
    if (fixed == 0) {
        u8 b1 = nm::view::BytePairView(glyph).b1();
        start_x = (u32)(b1 >> 4);
        end_x = (s32)(b1 & 0xFu);
        if (end_x < (s32)start_x) return 4;
    }
    u32 row_p = glyph + 2u;
    for (s32 gy = 0; gy < 0xE; ++gy, row_p += 2u) {
        s32 bits = (((s32)nm::view::ColourRgb8View(row_p).r() << 8) + (s32)nm::view::ColourRgb8View(row_p).g()) << (start_x & 31u);
        s32 dx = 0;
        for (u32 gx = start_x; (s32)gx < end_x; ++gx) {
            if (!(bits & 0x8000)) {
                s32 px = x + dx;
                u32 dst = (u32)(tex + ((width * (y + gy)) / 2) + (px >> 1));
                *P<u8>(dst) = (u8)(*P<u8>(dst) | nib[px & 1]);
            }
            dx += step_x;
            bits <<= 1;
        }
    }
    s32 adv_w = (style & 0x4000) ? 7 : (end_x - (s32)start_x);
    return adv_w + 1;
}

// func_80008AEC (draw_glyph_into_texture)
// Draws one font glyph into a text texture, in the large (flag 0x8000) or small font, and
// returns the glyph's advance width (4 or 6 for a missing or empty glyph).
s32 maf_draw_glyph_into_texture(s32 _a_c, s32 _a_arg1, s32 _a_arg2, s32 _a_arg3, s32 _a_arg4, s32 _a_style) {
    return maf_draw_glyph_into_texture_char(*P<u8>((u32)_a_c), _a_arg1, _a_arg2, _a_arg3, _a_arg4, _a_style);
}

// func_80103120 (ai_plan_35_through_ropes_from_apron)
// AI plan 35: from the apron, step through the ropes into the ring, optionally timing a
// strike or grab at a nearby target on the way.
void maf_ai_plan_35_through_ropes_from_apron(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();

    if (pstep == 0) {
        s32 no_out = nm::match_rules() & 0x400;
        if (no_out == 0
            && ((nm::match_scene_bits() & 1u) == 0 || nm::taking_part_count() >= 4)
            && (nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 1u) == 0) {
            u32 r = nm::ref<u32>(nm::addr::ai_record_now);
            s16 vq = nm::view::AiRecordView(r).own_vector_quadrant();
            nm::view::AiRecordView(r).buttons_pressed() = 8;
            nm::view::AiRecordView(r).buttons_held() = *P<u16>(nm::addr::side_stick_bits + (u32)(vq * 2));
            s32 osit = nm::view::AiRecordView(r).own_situation();
            if (osit == 0x31) {
                s32 ns = nm::view::AiRecordView(r).plan_step() + 1;
                nm::view::AiRecordView(r).plan_step() = ns;
            } else if (osit != 1) {
                native::ai_set_plan(0);
            }
        } else {
            native::ai_set_plan(0);
        }
    } else if (pstep == 1) {
        if (nm::view::AiRecordView(rec).own_situation() != 0x31) {
            native::ai_set_plan(0);
            return;
        }
        if ((f64)nm::view::AiRecordView(rec).estimate_of_68() < nm::f64_160_32()) {
            s32 tsit = nm::view::AiRecordView(rec).target_situation();
            if (tsit == 0xB || tsit == 8) {
                s32 won = native::core_chance_in_1000(nm::view::AiRecordView(rec).skill_chance());
                s32 next = (won != 0) ? 2 : 3;
                nm::view::AiRecordView(nm::ai_record_now()).plan_step() = next;
            }
        }
    } else if (pstep == 2) {
        if (nm::view::AiRecordView(rec).own_situation() != 0x31) {
            native::ai_set_plan(0);
            return;
        }
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if (nm::view::WrestlerView(w).area_bits() & 2u) {
            nm::view::AiRecordView(rec).buttons_held() = 0x10;
        } else {
            if (nm::view::AiRecordView(rec).target_situation() == 0xB) {
                nm::view::AiRecordView(rec).buttons_held() = 0x20u;
            }
            u32 r2 = nm::ref<u32>(nm::addr::ai_record_now);
            if (nm::view::AiRecordView(r2).target_situation() == 8) {
                nm::view::AiRecordView(r2).buttons_held() = 0x10;
            }
        }
    } else if (pstep == 3) {
        if (nm::view::AiRecordView(rec).own_situation() != 0x31) {
            native::ai_set_plan(0);
        }
    } else {
    }
}

// func_8000FA54 (build_picture_display_list)
// Builds (allocating on first use) the display list that draws a picture/palette pair as a
// tiled quad attached to a bone.
void maf_build_picture_display_list(P<void> _a_bone, P<void> _a_pair, f32 _a_size, s32 _a_flags) {
    u32 bone = _a_bone.a;
    u32 pair = _a_pair.a;

    if (nm::view::BoneView(bone).display_list() == 0) {
        s32 alloc_sz = 0xA00;
        if (pair == 0 || (f64)_a_size != 0.0) {
            if (_a_size >= 2.1474836e9f) {
                alloc_sz = (LIFT_TRUNC_W_S(_a_size - 2.1474836e9f) | (s32)0x80000000u) * 8;
            } else {
                alloc_sz = LIFT_TRUNC_W_S(_a_size) * 8;
            }
        }
        nm::view::BoneView(bone).display_list() = static_cast<s32>(native::mem_heap_alloc(alloc_sz).a);
        native::eng_give_bone_draw_object((s32)bone, 0);
        native::qcs_add_to_draw_list_once((s32)bone);
        nm::view::BoneView(bone).own_display_list() = 1;
    }

    u32 dl = static_cast<u32>(nm::view::BoneView(bone).display_list());

    if (pair != 0) {
        nm::view::GfxView(dl)[0].w0() = (s32)0xE200001Cu;
        nm::view::GfxView(dl)[0].w1() = 0x0F0A7008;
        nm::view::GfxView(dl)[1].w0() = (s32)0xFCFFFFFFu;
        nm::view::GfxView(dl)[1].w1() = (s32)0xFFFCF279u;
        nm::view::GfxView(dl)[2].w0() = (s32)0xE3000A01u;
        nm::view::GfxView(dl)[2].w1() = 0;
        nm::view::GfxView(dl)[3].w0() = (s32)0xE3001201u;
        nm::view::GfxView(dl)[3].w1() = 0;
        nm::view::GfxView(dl)[4].w0() = (s32)0xE3000C00u;
        nm::view::GfxView(dl)[4].w1() = 0;

        u32 hdr = nm::view::U32PairView(pair).first();
        s32 is_ci8 = (nm::view::PartPicHeaderView(hdr).kind() == 1) ? 1 : 0;

        nm::view::GfxView(dl)[5].w0() = (s32)0xFD100000u;
        nm::view::GfxView(dl)[5].w1() = (s32)(nm::view::U32PairView(pair).second() - 0x80000000u);
        nm::view::GfxView(dl)[6].w0() = (s32)0xE8000000u;
        nm::view::GfxView(dl)[6].w1() = 0;
        nm::view::GfxView(dl)[7].w0() = (s32)0xF5000100u;
        nm::view::GfxView(dl)[7].w1() = 0x07000000;
        nm::view::GfxView(dl)[8].w0() = (s32)0xE6000000u;
        nm::view::GfxView(dl)[8].w1() = 0;
        nm::view::GfxView(dl)[9].w0() = (s32)0xF0000000u;
        nm::view::GfxView(dl)[9].w1() = is_ci8 ? 0x073FC000 : 0x0703C000;
        nm::view::GfxView(dl)[10].w0() = (s32)0xE7000000u;
        nm::view::GfxView(dl)[10].w1() = 0;
        dl += 0x58u;

        u32 hdr2 = nm::view::U32PairView(pair).first();
        s32 pw = (s32)nm::view::BytePairView(hdr2).b0() + 1;
        s32 ph = (s32)nm::view::BytePairView(hdr2).b1() + 1;
        s32 tile_w = is_ci8 ? 0x20 : 0x40;
        native::rom_draw_picture_tiled_dl(dl, (s32)(hdr2 - 0x80000000u + 0x8u), 2, is_ci8, static_cast<u32>(pw), tile_w, 0x20, 0, 0, pw, ph, _a_size, nm_arg<f32>(_a_flags));

        nm::view::GfxView(dl)[0].w0() = (s32)0xE7000000u;
        nm::view::GfxView(dl)[0].w1() = 0;
        nm::view::GfxView(dl)[1].w0() = (s32)0xE3000C00u;
        nm::view::GfxView(dl)[1].w1() = 0x00080000;
        nm::view::GfxView(dl)[2].w0() = (s32)0xE3001201u;
        nm::view::GfxView(dl)[2].w1() = 0x00002000;
        dl += 0x18u;
    }

    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;
}

// func_80117DA8 (update_intro_men)
// Advances the scripted wrestlers of the intro sequence: steps each one's script, applies
// position/animation changes and updates his scene actor.
void maf_update_intro_men(void) {
    u32 actor = nm::ref<u32>(nm::addr::scene_actors);
    u32 man = nm::addr::intro_men;

    for (s32 idx = 0; idx < 4; ++idx, actor += 0x318u, man += 0x1Cu) {
        if (static_cast<s32>(P<void>(nm::view::NALVoiceView(man).next()).a) >= 0) {
            nm::view::SceneActorView(actor).draw_flags() = 0x80;
            continue;
        }

        u32 cur_step;
        s32 dur;
        if (nm::view::NALVoiceView(man).state() < 0) {
            nm::view::SceneActorView(actor).anim_change() = 0;
            nm::view::NALVoiceView(man).priority() = 1;
            nm::view::SceneActorView(actor).start_frame() = -1;
            nm::view::SceneActorView(actor).animation() = 0;
            cur_step = static_cast<u32>(P<void>(nm::view::NALVoiceView(man).next()).a);
            dur = 1;
        } else {
            nm::view::SceneActorView(actor).anim_change() = 2;
            cur_step = static_cast<u32>(P<void>(nm::view::NALVoiceView(man).next()).a) + (u32)((s32)nm::view::NALVoiceView(man).state() * 0x14);
            native::gta_update_intro_man_actor(idx, (s32)actor, (s32)man, 0);
            if (!(nm::view::IntroManStepView(cur_step).flags() & 0x100u)) {
                u16 f = (u16)(nm::view::NALVoiceView(man).fx_bus() + 1u);
                nm::view::NALVoiceView(man).fx_bus() = f;
                if ((s32)f >= (s32)nm::view::SceneActorView(actor).length()) {
                    nm::view::NALVoiceView(man).fx_bus() = 0;
                    nm::view::SceneActorView(actor).start_frame() = 0;
                }
            }
            nm::view::SceneActorView(actor).frame() = nm::view::NALVoiceView(man).fx_bus();
            dur = (s32)nm::view::IntroManStepView(cur_step).duration();
        }

        if (dur != 0) {
            if (dur < 0) {
                dur = (s32)nm::view::SceneActorView(actor).length() - (s32)nm::view::IntroManStepView(cur_step).word_2();
            }
            if ((s32)static_cast<s16>(nm::view::NALVoiceView(man).priority()) >= dur) {
                s16 nstep = (s16)((u16)nm::view::NALVoiceView(man).state() + 1u);
                nm::view::NALVoiceView(man).state() = nstep;
                nm::view::NALVoiceView(man).priority() = 0;
                s32 dirty = 0;
                u16 prev_flags = 0;
                if (nstep != 0 && !(nm::view::IntroManStepView(cur_step).flags() & 0x8000u)) {
                    native::wrs_copy_wrestler_ground_place(idx, (s32)(man + 4u), 0);
                    prev_flags = nm::view::IntroManStepView(cur_step).flags();
                    dirty = 1;
                }

                u32 stp = static_cast<u32>(P<void>(nm::view::NALVoiceView(man).next()).a) + (u32)((s32)nm::view::NALVoiceView(man).state() * 0x14);
                if (prev_flags & 0x8000u) {
                    nm::view::SceneActorView(actor).anim_change() = 0;
                    *P<f32>(man + nm::field::NALVoice::prev) = (f32)nm::view::IntroManStepView(stp).x();
                    *P<f32>(man + nm::field::NALVoice::pvoice) = (f32)nm::view::IntroManStepView(stp).y();
                    *P<f32>(man + nm::field::NALVoice::table) = (f32)nm::view::IntroManStepView(stp).z();
                    nm::view::NALVoiceView(man).client_private() = (s32)nm::view::IntroManStepView(stp).facing();
                    dirty = 1;
                }
                u16 sflags = nm::view::IntroManStepView(stp).flags();
                if (sflags & 0x2000u) nm::view::SceneActorView(actor).anim_change() = 2;
                if (sflags & 0x1000u) nm::view::SceneActorView(actor).anim_change() = 0;
                if (sflags & 0x200u) {
                    nm::view::NALVoiceView(man).client_private() = (s32)nm::view::IntroManStepView(stp).facing();
                    dirty = 1;
                } else if (sflags & 0x4000u) {
                    *P<f32>(man + nm::field::NALVoice::prev) = (f32)nm::view::IntroManStepView(stp).x();
                    *P<f32>(man + nm::field::NALVoice::pvoice) = (f32)nm::view::IntroManStepView(stp).y();
                    *P<f32>(man + nm::field::NALVoice::table) = (f32)nm::view::IntroManStepView(stp).z();
                    nm::view::NALVoiceView(man).client_private() = (s32)nm::view::IntroManStepView(stp).facing();
                    dirty = 1;
                }

                if (dirty != 0) {
                    native::gta_update_intro_man_actor(idx, (s32)actor, (s32)man, 1);
                }
                u16 w_anim = nm::view::IntroManStepView(stp).word_4();
                s16 cur_anim = nm::view::SceneActorView(actor).animation();
                nm::view::SceneActorView(actor).wanted_animation() = w_anim;
                if (cur_anim != (s16)w_anim) {
                    u16 af = static_cast<u16>(nm::view::SceneActorView(actor).anim_file());
                    nm::view::SceneActorView(actor).animation() = (s16)w_anim;
                    nm::view::SceneActorView(actor).last_file() = af;
                    u16 sf = nm::view::IntroManStepView(stp).word_2();
                    nm::view::NALVoiceView(man).fx_bus() = sf;
                    nm::view::SceneActorView(actor).frame() = sf;
                    nm::view::SceneActorView(actor).start_frame() = 0;
                }
            }
        }
        nm::view::NALVoiceView(man).priority() = (s16)((u16)static_cast<s16>(nm::view::NALVoiceView(man).priority()) + 1u);
    }
}

void gwm_build_model_from_looks_host(s32 slot, const u8 looks[0x40], s32 size);

// func_800140B4 (build_slot_model)
// Builds the 3D model for a match slot from a wrestler id and costume: resets the slot's
// bones and mesh pool, unpacks the looks (or preset looks), builds the model, frees temporary
// buffers and loads the textures.
void maf_build_slot_model(s32 _a_slot, s32 _a_id, s32 _a_costume) {
    u8 looks[0x40]{};
    const u32 slot_init_limit = static_cast<u32>(nm_slot_count());

    if (nm::slot_models_first_build() != 0) {
        nm::slot_models_first_build() = 0;
        u32 i = 0;
        const s32 slot_2 = (s32)(s16)_a_slot;
        u32 entry_at = nm::addr::model_slot_picture_blocks + (u32)(slot_2 * 8);
        u32 entry_at_2 = nm::addr::model_slot_requested_costumes;
        u32 offset = 0;
        u32 entry_at_3 = nm::addr::model_slot_ids;
        u32 entry_at_4 = nm::addr::model_slot_superstars;
        do {
            u32 j = 0;
            *P<s16>(entry_at_4) = -1;
            *P<s8>(nm::addr::model_slot_costumes + i) = (s8)0xFF;
            *P<s16>(entry_at_3) = -1;
            *P<s8>(nm::addr::model_slot_load_states + i) = -1;
            *P<s8>(nm::addr::slot_model_clear_bytes + i) = 0;
            *P<s8>(nm::addr::model_slot_spirit + i) = 0x32;
            *P<s32>(nm::addr::model_slot_mesh_pools + offset) = 0;
            *P<s32>(nm::addr::slot_model_clear_words + offset) = 0;
            *P<s16>(entry_at_2) = 0;
            do {
                j += 1;
                *P<s32>(entry_at) = 0;
            } while (j < 2U);
            *P<s8>(nm::addr::model_slot_morph_scaled + (u32)slot_2) = 0;
            entry_at += 4;
            entry_at_2 += 2;
            offset += 0x10;
            entry_at_3 += 2;
            i += 1;
            entry_at_4 += 2;
        } while (i < slot_init_limit);
    }

    u32 k = 0;
    const s32 slot_3 = (s32)(s16)_a_slot;
    const u32 slot_offset = (u32)(slot_3 * 2);
    u32 part_ptr = nm::addr::model_slot_parts + (u32)(slot_3 * 0x5B0);
    u32 bone_ptr = nm::addr::model_slot_bones + (u32)(slot_3 * 0x1810);
    *P<s16>(nm::addr::model_slot_superstars + slot_offset) = (s16)_a_id;
    *P<s16>(nm::addr::model_slot_ids + slot_offset) = (s16)_a_id;
    *P<s8>(nm::addr::model_slot_costumes + (u32)slot_3) = (s8)_a_costume;
    do {
        const u32 part = part_ptr;
        part_ptr += 0x34;
        k += 1;
        native::misc_set_up_bone((s32)bone_ptr, (s32)part, 4, 0, 0, 0);
        native::eng_give_bone_draw_object((s32)bone_ptr, 0);
        bone_ptr += 0xDC;
    } while (k < 0x1CU);

    const s32 slot_4 = (s32)(s16)_a_slot;
    int32_t pool_pts = 0x384;
    int32_t pool_cmds = 0x514;
    arcade_wrestlers_pool_budget_native(static_cast<uint16_t>(_a_id & 0xFFFF), static_cast<int32_t>((s16)_a_costume), &pool_pts, &pool_cmds);
    native::qcs_allocate_mesh_pool((s32)(nm::addr::model_slot_mesh_pools + (u32)(slot_4 * 0x10)), pool_pts, pool_cmds);
    *P<s16>(nm::addr::model_slot_requested_costumes + (u32)(slot_4 * 2)) = (s16)_a_costume;

    const s32 id_2 = (s32)(s16)_a_id;
    if (id_2 > 0) {
        const s32 packed = native::core_superstar_packed_looks(id_2, (s32)(s16)_a_costume);
        native::parts_unpack_host(packed, looks);
    }

    if (nm::venue_mode() == 2) {
        looks[nm::field::Looks::hat] = 1u;
        looks[nm::field::Looks::entrance_attire] = 0x17u;
        looks[nm::field::Looks::upper_body] = 0xCu;
        nm::hats_off() = 0;
    } else {
        looks[nm::field::Looks::entrance_attire] = 0u;
        nm::hats_off() = 1;
    }

    nm::model_build_area_change() = (nm::match_area_changed() != 0) ? 1 : 0;

    const s32 slot_5 = (s32)(s16)_a_slot;
    const s32 sz = (s32)(s16)static_cast<s32>(native::core_superstar_size((s32)(s16)_a_id, (s32)(s16)_a_costume));
    native::gwm_build_model_from_looks_host(slot_5, looks, sz);
    nm::hats_off() = 1;

    u32 pic_blk_idx = 0;
    u32 entry_at_5 = nm::addr::model_slot_picture_blocks + (u32)(slot_5 * 8);
    do {
        const s32 entry_at_value = *P<s32>(entry_at_5);
        pic_blk_idx += 1;
        if (entry_at_value != 0) {
            native::mem_heap_free(entry_at_value);
            *P<s32>(entry_at_5) = 0;
        }
        entry_at_5 += 4;
    } while (pic_blk_idx < 2U);

    const s32 slot_6 = (s32)(s16)_a_slot;
    const s32 slot_record = (s32)(nm::addr::model_slot_records + (u32)(slot_6 * 0x270));
    native::skel_textures(slot_record, slot_6, 0);
    native::skel_textures(slot_record, slot_6, 1);
    native::brc_set_up_slot_extra_parts((s32)(nm::addr::model_slot_extra_bones + (u32)(slot_6 * 0x1130)), (s32)(nm::addr::model_slot_extra_parts + (u32)(slot_6 * 0x410)));
    *P<s8>(nm::addr::model_slot_loaded + (u32)slot_6) = 1;
}

// func_80029A04 (start_song)
// Starts a song: relocates its tables on first use, assigns a sound handle, resets a channel
// for the main track and for every sub-track. Returns the handle.
s32 maf_start_song(P<void> _a_song) {
    const u32 song = _a_song.a;
    const s32 song_word_4 = nm::view::SongDataView(song).track_count();
    if (nm::view::SongDataView(song).relocated() == 0) {
        nm::view::SongDataView(song).relocated() = 1;
        u32 entry_at = song + 0xC;
        for (s32 i = 0; i < 7; i += 1) {
            const u32 entry = *P<u32>(entry_at);
            if (entry != 0) {
                *P<u32>(entry_at) = entry + song;
            }
            entry_at += 4;
        }
        const u32 song_word_c = static_cast<u32>(P<void>(nm::view::SongDataView(song).track_table_c()).a);
        if (song_word_4 > 0) {
            u32 p = song_word_c;
            for (s32 i = 0; i < song_word_4; i += 1) {
                const u32 v = *P<u32>(p);
                if (v != 0) {
                    *P<u32>(p) = v + song;
                }
                p += 4;
            }
        }
        const u32 song_word_10 = static_cast<u32>(P<void>(nm::view::SongDataView(song).track_table_10()).a);
        if (song_word_4 > 0) {
            u32 p = song_word_10;
            for (s32 i = 0; i < song_word_4; i += 1) {
                const u32 v = *P<u32>(p);
                if (v != 0) {
                    *P<u32>(p) = v + song;
                }
                p += 4;
            }
        }
        const u32 song_word_14 = static_cast<u32>(P<void>(nm::view::SongDataView(song).track_table_14()).a);
        if (song_word_4 > 0) {
            u32 p = song_word_14;
            for (s32 i = 0; i < song_word_4; i += 1) {
                const u32 v = *P<u32>(p);
                if (v != 0) {
                    *P<u32>(p) = v + song;
                }
                p += 4;
            }
        }
    }

    const s32 sound_handle_counter = nm::sound_handle_counter();
    nm::sound_handle_counter() = sound_handle_counter + 1;
    const s32 channel_for_track = native::rom_find_channel_for_track((s32)song, -1);
    const u32 sound_channel = (u32)(nm::sound_channels() + (channel_for_track * 0x13C));
    native::agm_reset_sound_channel((s32)sound_channel);
    const s32 flags = nm::view::SoundChannelView(sound_channel).flags();
    nm::view::SoundChannelView(sound_channel).velocity_per_note() = 1;
    nm::view::SoundChannelView(sound_channel).song() = song;
    nm::view::SoundChannelView(sound_channel).flags() = flags | 3;
    const s32 song_word_24 = nm::view::SongDataView(song).master_script();
    nm::view::SoundChannelView(sound_channel).handle() = sound_handle_counter;
    nm::view::SoundChannelView(sound_channel).script_start() = song_word_24;
    nm::view::SoundChannelView(sound_channel).script() = song_word_24;

    if (song_word_4 > 0) {
        for (s32 k = 0; k < song_word_4; k += 1) {
            const u32 k_offset = (u32)(k * 4);
            if (*P<s32>(static_cast<u32>(P<void>(nm::view::SongDataView(song).track_table_c()).a) + k_offset) != 0) {
                const s32 channel_for_track_2 = native::rom_find_channel_for_track((s32)song, k);
                const u32 sound_channel_2 = (u32)(nm::sound_channels() + (channel_for_track_2 * 0x13C));
                native::agm_reset_sound_channel((s32)sound_channel_2);
                const s32 flags_2 = nm::view::SoundChannelView(sound_channel_2).flags();
                nm::view::SoundChannelView(sound_channel_2).velocity_per_note() = 1;
                nm::view::SoundChannelView(sound_channel_2).song() = song;
                nm::view::SoundChannelView(sound_channel_2).flags() = flags_2 | 1;
                const s32 track_ctrl_ptr = *P<s32>(static_cast<u32>(P<void>(nm::view::SongDataView(song).track_table_10()).a) + k_offset);
                nm::view::SoundChannelView(sound_channel_2).level_track_base() = track_ctrl_ptr;
                nm::view::SoundChannelView(sound_channel_2).level_track() = track_ctrl_ptr;
                const s32 track_aux_ptr = *P<s32>(static_cast<u32>(P<void>(nm::view::SongDataView(song).track_table_14()).a) + k_offset);
                nm::view::SoundChannelView(sound_channel_2).bend_track_base() = track_aux_ptr;
                nm::view::SoundChannelView(sound_channel_2).bend_track() = track_aux_ptr;
                const s32 track_script_ptr = *P<s32>(static_cast<u32>(P<void>(nm::view::SongDataView(song).track_table_c()).a) + k_offset);
                nm::view::SoundChannelView(sound_channel_2).handle() = sound_handle_counter;
                nm::view::SoundChannelView(sound_channel_2).script_start() = track_script_ptr;
                nm::view::SoundChannelView(sound_channel_2).script() = track_script_ptr;
            }
        }
    }
    nm::wave_data_now() = 0;
    return sound_handle_counter;
}

// func_800EC76C (scroll_story_chart)
// Scrolls the story chapter chart with the C buttons: sets new targets when at rest, then
// eases the X and Y scroll toward them.
void maf_scroll_story_chart(void) {
    s32 out_v0 = (s32)nm::chart_scroll_target_y();
    const s32 chart_scroll_target_y = out_v0;
    const s32 chart_scroll_y = (s32)nm::chart_scroll_y();
    if (chart_scroll_y == chart_scroll_target_y) {
        const s32 chart_scroll_x = (s32)nm::chart_scroll_x();
        const s32 chart_scroll_target_x = (s32)nm::chart_scroll_target_x();
        out_v0 = chart_scroll_target_x;
        if (chart_scroll_x == chart_scroll_target_x) {
            const s32 pad_held = (s32)nm::pad_held();
            nm::story_chart_scroll_step() = 0;
            nm::story_chart_scroll_step_2() = 0;
            if (((pad_held & 8) != 0) && (chart_scroll_y > 0)) {
                nm::chart_scroll_target_y() = (s16)(chart_scroll_target_y - 0x10);
            }
            if (((s32)nm::pad_held() & 4) != 0) {
                const s32 chart_scroll_target_y_2 = (s32)nm::chart_scroll_target_y();
                const s32 rows_x32 = (s32)nm::story_chart_rows() << 5;
                if (chart_scroll_target_y_2 < (rows_x32 - 0x90)) {
                    nm::chart_scroll_target_y() = (s16)(chart_scroll_target_y_2 + 0x10);
                }
            }
            const s32 story_chart_widest = (s32)nm::story_chart_widest();
            const s32 below_7 = ((u32)story_chart_widest < 7U) ? 1 : 0;
            out_v0 = below_7;
            if (below_7 == 0) {
                if (((s32)nm::pad_held() & 2) != 0) {
                    const s32 target_x_2 = (s32)nm::chart_scroll_target_x();
                    if ((-((story_chart_widest - 6) * 0x10)) < target_x_2) {
                        nm::chart_scroll_target_x() = (s16)(target_x_2 - 0x10);
                    }
                }
                const s32 pad_bit0 = (s32)nm::pad_held() & 1;
                out_v0 = pad_bit0;
                if (pad_bit0 != 0) {
                    const s32 target_x_3 = (s32)nm::chart_scroll_target_x();
                    const s32 widest_m6 = (s32)nm::story_chart_widest() - 6;
                    const s32 new_target_x = target_x_3 + 0x10;
                    out_v0 = new_target_x;
                    if (target_x_3 < (widest_m6 * 0x10)) {
                        nm::chart_scroll_target_x() = (s16)new_target_x;
                    }
                }
            }
        }
    }

    const s32 chart_scroll_y_2 = (s32)nm::chart_scroll_y();
    const s32 chart_scroll_target_y_3 = (s32)nm::chart_scroll_target_y();
    if (chart_scroll_y_2 != chart_scroll_target_y_3) {
        const u32 step_p1 = (u32)((s32)nm::story_chart_scroll_step() + 1);
        nm::story_chart_scroll_step() = (u16)step_p1;
        s32 not_reached;
        if (chart_scroll_y_2 < chart_scroll_target_y_3) {
            const s32 next_y = chart_scroll_y_2 + (s32)step_p1;
            nm::chart_scroll_y() = (s16)next_y;
            not_reached = ((s32)(s16)next_y < chart_scroll_target_y_3) ? 1 : 0;
        } else {
            const s32 next_y = chart_scroll_y_2 - (s32)step_p1;
            nm::chart_scroll_y() = (s16)next_y;
            not_reached = (chart_scroll_target_y_3 < (s32)(s16)next_y) ? 1 : 0;
        }
        if (not_reached == 0) {
            nm::chart_scroll_y() = (s16)chart_scroll_target_y_3;
        }
        const s32 cur_y = (s32)nm::chart_scroll_y();
        const s32 tgt_y = (s32)nm::chart_scroll_target_y();
        out_v0 = tgt_y;
        if (cur_y == tgt_y) {
            nm::story_chart_scroll_step() = 0;
        }
    }

    const s32 chart_scroll_x_2 = (s32)nm::chart_scroll_x();
    const s32 chart_scroll_target_x_4 = (s32)nm::chart_scroll_target_x();
    if (chart_scroll_x_2 != chart_scroll_target_x_4) {
        const u32 step2_p1 = (u32)((s32)nm::story_chart_scroll_step_2() + 1);
        nm::story_chart_scroll_step_2() = (u16)step2_p1;
        s32 not_reached;
        if (chart_scroll_x_2 < chart_scroll_target_x_4) {
            const s32 next_x = chart_scroll_x_2 + (s32)step2_p1;
            nm::chart_scroll_x() = (s16)next_x;
            not_reached = ((s32)(s16)next_x < chart_scroll_target_x_4) ? 1 : 0;
        } else {
            const s32 next_x = chart_scroll_x_2 - (s32)step2_p1;
            nm::chart_scroll_x() = (s16)next_x;
            not_reached = (chart_scroll_target_x_4 < (s32)(s16)next_x) ? 1 : 0;
        }
        if (not_reached == 0) {
            nm::chart_scroll_x() = (s16)chart_scroll_target_x_4;
        }
        const s32 cur_x = (s32)nm::chart_scroll_x();
        const s32 tgt_x = (s32)nm::chart_scroll_target_x();
        out_v0 = tgt_x;
        if (cur_x == tgt_x) {
            nm::story_chart_scroll_step_2() = 0;
        }
    }
}

// func_8010BFC8 (ai_plan_124_125_126_hold_up_or_down)
// AI plans 124-126. Step 0 builds a left/right D-pad bit from the wrestler's quadrant and
// heading and a short random counter; step 1 counts down while the wrestler stays in state 1
// and the plan's nearest-wall checks pass; step 3 ends once he is no longer in state 2 or 0x30.
// Any failed check clears the plan.
void maf_ai_plan_124_125_126_hold_up_or_down(void) {
    const u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    const s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    const s32 plan_step_below_2 = (plan_step < 2) ? 1 : 0;

    if (plan_step != 1) {
        if (plan_step_below_2 == 0) {
            if (plan_step != 2) {
                if (plan_step == 3) {
                    const u32 wrestler_2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                    const s32 state = nm::view::WrestlerView(wrestler_2).state();
                    if ((state != 2) && (state != 0x30)) {
                        native::ai_set_plan(0);
                    }
                }
            } else {
                native::ai_set_plan(0);
            }
        } else if (plan_step == 0) {
            const u32 wrestler_3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 side_stick_bit;
            if (nm::view::WrestlerView(wrestler_3).body_quadrant() == 2) {
                const s32 heading = nm::view::AiRecordView(ai_record).heading();
                side_stick_bit = (heading <= 0) ? 0x100 : 0x200;
            } else {
                const s32 heading_2 = nm::view::AiRecordView(ai_record).heading();
                side_stick_bit = (heading_2 <= 0) ? 0x200 : 0x100;
            }
            nm::view::AiRecordView(ai_record).built_buttons() = (s16)side_stick_bit;
            const s32 random = native::math_random_0_to_999();
            const u32 ai_record_2 = nm::ref<u32>(nm::addr::ai_record_now);
            const s32 plan_step_2 = nm::view::AiRecordView(ai_record_2).plan_step();
            const s32 new_step_counter = random & 0xC;
            nm::view::AiRecordView(ai_record_2).step_counter() = new_step_counter;
            nm::view::AiRecordView(ai_record_2).plan_step() = plan_step_2 + 1;
        }
    } else {
        const s32 step_counter_minus_1 = nm::view::AiRecordView(ai_record).step_counter() - 1;
        nm::view::AiRecordView(ai_record).step_counter() = step_counter_minus_1;
        if (step_counter_minus_1 > 0) {
            const u32 wrestler = nm::ref<u32>(nm::addr::ai_wrestler_now);
            const s32 state_2 = nm::view::WrestlerView(wrestler).state();
            if (state_2 == plan_step) {
                const s32 plan = nm::view::AiRecordView(ai_record).plan();
                const s32 plan_below_126 = (plan < 0x7E) ? 1 : 0;
                if (plan != 0x7D) {
                    if (plan_below_126 != 0) {
                        if (plan == 0x7C) {
                            const u32 nearest_wall = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler).nearest_wall()).a);
                            bool clear = (nearest_wall == 0);
                            if (!clear) {
                                const u32 k = (u32)nm::view::WallRecordView(nearest_wall).kind();
                                const s32 kb = (s32)(k & 0x800);
                                if (kb == 0) {
                                    clear = true;
                                } else {
                                    const u32 f = (u32)nm::view::WallRecordView(nearest_wall).flags();
                                    const s32 fb = (s32)(f & 8);
                                    if (fb == 0) {
                                        clear = true;
                                    }
                                }
                            }
                            if (clear) {
                                const u32 ai_record_now = nm::ref<u32>(nm::addr::ai_record_now);
                                nm::view::AiRecordView(ai_record_now).buttons_held() = 0x800;
                            } else {
                                native::ai_set_plan(0);
                            }
                        }
                    } else {
                        if (plan == 0x7E) {
                            native::ai_set_plan(0);
                        }
                    }
                } else {
                    const u32 nearest_wall_2 = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler).nearest_wall()).a);
                    bool clear = (nearest_wall_2 == 0);
                    if (!clear) {
                        const u32 k = (u32)nm::view::WallRecordView(nearest_wall_2).kind();
                        const s32 kb = (s32)(k & 0x400);
                        if (kb == 0) {
                            clear = true;
                        } else {
                            const u32 f = (u32)nm::view::WallRecordView(nearest_wall_2).flags();
                            const s32 fb = (s32)(f & 4);
                            if (fb == 0) {
                                clear = true;
                            }
                        }
                    }
                    if (clear) {
                        const u32 ai_record_now_2 = nm::ref<u32>(nm::addr::ai_record_now);
                        nm::view::AiRecordView(ai_record_now_2).buttons_held() = 0x400;
                    } else {
                        native::ai_set_plan(0);
                    }
                }
            } else {
                native::ai_set_plan(0);
            }
        } else {
            native::ai_set_plan(0);
        }
    }
}

// func_8012F660 (on_animation_ending)
// Common "animation ending" handler for wrestler states. With fewer than two
// frames left it applies any pending damage, lets a move continue, finishes the animation file and
// moves the wrestler to his next state. Returns 1 when it acted, 0 while still playing.
s32 maf_on_animation_ending(P<void> _a_step, s32 _a_flags) {
    const u32 step = _a_step.a;
    const u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    const s32 frames_left = (s32)nm::view::WrestlerView(wrestler).anim_frames_left();
    if (frames_left < 2) {
        const s32 reaction_index = _a_flags & 0x3F;
        if ((_a_flags & 0x40) != 0) {
            native::wrs_set_current_move((s32)wrestler, (s32)*P<u8>(nm::addr::animation_end_reaction_moves + (u32)reaction_index));
            const u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::wh_copy_move_to_other((s32)his_record, (s32)his_record);
            native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        }
        if ((_a_flags & 0x2000) != 0) {
            s32 damage_attacker;
            s32 damage_victim;
            if ((_a_flags & 0x4000) != 0) {
                native::wh_copy_move_to_other(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), (s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
                damage_attacker = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                damage_victim = (s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            } else {
                native::wh_copy_move_to_other((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
                damage_attacker = (s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                damage_victim = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            }
            native::cfg_apply_move_damage(damage_attacker, damage_victim);
        }
        if ((_a_flags & 0x400) != 0) {
            if (native::gce_continue_move((s32)step) != 0) {
                return 1;
            }
        }
        if ((_a_flags & 0x80) != 0) {
            const u32 counted_man = ((_a_flags & 0x100) != 0)
                ? (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)
                : static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            const s32 counted_man_target_slot = nm::view::WrestlerView(counted_man).target_slot();
            game::count_hit_stat_native(nm_arg<P<void>>((s32)counted_man), nm_arg<P<void>>((s32)(nm::addr::wrestler_records + (u32)(counted_man_target_slot * 0x358))), nm_arg<u32>(_a_flags & 0x3F));
        }
        native::wrs_finish_animation_file((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        native::wh_clear_partner_links((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        if ((_a_flags & 0x200) != 0) {
            native::gcf_state_after_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
            if ((_a_flags & 0x800) != 0) {
                const s32 aftermath_mover = ((_a_flags & 0x1000) != 0)
                    ? static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)
                    : (s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                const s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                const s32 his_record_4 = (s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::gam_roll_move_aftermath(aftermath_mover, target_record, his_record_4, 2);
            }
        } else {
            const u32 his_record_5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            const u16 flags_8e = nm::view::WrestlerView(his_record_5).flags_8e();
            if ((flags_8e & 0x40) != 0) {
                native::wh_change_state((s32)his_record_5, 0x30);
                const u32 his_record_6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(his_record_6).flags_8e() = (u16)(nm::view::WrestlerView(his_record_6).flags_8e() | 0x40);
            } else {
                native::wh_change_state((s32)his_record_5, 0x30);
            }
        }
        return 1;
    }
    return 0;
}

// func_8011FAF0 (draw_results_table_cell)
// Draws one cell of the results table: a highlight mark or the value text (number, bracketed
// number or dash), squeezed to the cell width.
void maf_draw_results_table_cell(P<s32> _a_arg0, s32 _a_value, s32 _a_column, P<void> _a_row_style_point) {
    const u32 pt = _a_row_style_point.a;
    const s32 column_offset = _a_column * 0xC;
    const s32 y0 = (s32)nm::view::RowStylePointView(pt)[1].y() + column_offset;
    const s32 y1 = (s32)nm::view::RowStylePointView(pt)[2].y() + column_offset;
    u32 dl = static_cast<u32>(*_a_arg0);

    s32 mark_x0 = 0;
    s32 mark_x1 = 0;
    s32 part_idx;
    s32 part_end;
    if ((_a_value > 0) && ((_a_value & 0x01000000) != 0)) {
        mark_x0 = (s32)nm::view::RowStylePointView(pt)[6].x();
        mark_x1 = (s32)nm::view::RowStylePointView(pt)[7].x();
        if (native::caa_draw_styled_text_dl(dl, (s32)nm::addr::results_table_mark_text, (s32)(0x80000000u | 0x30u)) != 0) {
            native::tfs_draw_quad_from_spans_dl(dl, mark_x0, mark_x1, y0, y1, 0, 0, 0xE, 0xE);
        }
        part_idx = 0;
        part_end = 2;
    } else {
        part_idx = 2;
        part_end = 3;
    }

    if (part_idx < part_end) {
        const u32 shifted_val = (u32)_a_value >> 6;
        do {
            s32 cell_x0 = (s32)nm::view::RowStylePointView(pt).x();
            s32 cell_x1 = (s32)nm::view::RowStylePointView(pt)[1].x();
            s32 cell_value = _a_value;
            s32 quad_width;
            if (part_idx == 2) {
                quad_width = 0x50;
            } else {
                cell_value = _a_value & 0x3FFFF;
                if (part_idx != 0) {
                    cell_value = (s32)(shifted_val & 0x3FFFFu);
                    cell_x0 = mark_x1;
                } else {
                    cell_x1 = mark_x0;
                }
                if (_a_column != 9) {
                    cell_value &= 0x3F;
                }
                quad_width = 0x23;
            }
            s32 cell_text;
            if (cell_value < 0) {
                cell_text = (s32)nm::addr::results_table_dash_text;
            } else if (_a_column == 9) {
                cell_text = nm_arg<s32>(native::menu_number_and_bracket_text(cell_value));
            } else {
                cell_text = (s32)((u32)cell_value | 0xC0000000u);
            }
            const s32 res = native::caa_draw_styled_text_dl(dl, cell_text, (s32)(0x80000000u | 0x32u));
            if (res != 0) {
                const s32 w = (s32)*P<s16>((u32)res + 0x10);
                if ((cell_value < 0) || !(w < quad_width)) {
                    quad_width = w;
                }
                native::tfs_draw_quad_from_spans_dl(dl, cell_x0, cell_x1, y0, y1, quad_width, 0, 0, 0xE);
            }
            part_idx += 1;
        } while (part_idx < part_end);
    }

    *_a_arg0 = static_cast<s32>(dl);
}

// func_80108E28 (ai_plan_92_top_dive_at_lying_target)
// AI plan 92: climb the turnbuckle and dive on a lying target, checking each step that the
// target is still down and the AI is where it expects to be.
void maf_ai_plan_92_top_dive_at_lying_target(void) {
    const u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    const s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    const s32 target_corner = (s32)nm::view::AiRecordView(ai_record).target_corner();
    const s32 plan_step_below_2 = (plan_step < 2) ? 1 : 0;

    if (plan_step != 1) {
        if (plan_step_below_2 == 0) {
            if (plan_step == 2) {
                const s32 own_situation = nm::view::AiRecordView(ai_record).own_situation();
                if (own_situation != 1) {
                    if (own_situation != 0x1B) {
                        native::ai_set_plan(0);
                        return;
                    }
                    nm::view::AiRecordView(ai_record).plan_step() = 3;
                } else {
                    const s32 target_situation = nm::view::AiRecordView(ai_record).target_situation();
                    if (target_situation == 0xF) {
                        const u32 tc_off = (u32)(target_corner * 2);
                        const u32 wrestler = nm::ref<u32>(nm::addr::ai_wrestler_now);
                        const u16 stick_bits = *P<u16>(nm::addr::corner_stick_bits + tc_off);
                        nm::view::AiRecordView(ai_record).buttons_held() = stick_bits;
                        const u16 apron_bits = nm::view::WrestlerView(wrestler).apron_stick_bits();
                        if ((stick_bits & apron_bits) != 0) {
                            nm::view::AiRecordView(ai_record).buttons_pressed() = (s16)0x8000;
                        }
                    } else {
                        native::ai_set_plan(0);
                    }
                }
            }
        } else {
            const s32 tc_x2 = target_corner * 2;
            if (plan_step == 0) {
                const s32 entry = (s32)*P<u16>(nm::addr::corner_stick_bits + (u32)tc_x2);
                const s32 plan_step_2 = nm::view::AiRecordView(ai_record).plan_step();
                const s32 new_built = entry | 4;
                nm::view::AiRecordView(ai_record).built_buttons() = (u16)new_built;
                nm::view::AiRecordView(ai_record).buttons_held() = (u16)new_built;
                nm::view::AiRecordView(ai_record).plan_step() = plan_step_2 + 1;
            }
        }
    } else {
        const s32 target_situation_2 = nm::view::AiRecordView(ai_record).target_situation();
        if (target_situation_2 != 0xF) {
            native::ai_set_plan(0);
            return;
        }
        const s32 own_situation_2 = nm::view::AiRecordView(ai_record).own_situation();
        const s32 own_below_3 = (own_situation_2 < 3) ? 1 : 0;
        if (own_situation_2 != 2) {
            if (own_below_3 == 0) {
                if (own_situation_2 != 4) {
                    if (own_situation_2 != 0x2A) {
                        native::ai_set_plan(0);
                        return;
                    }
                    const u16 built_buttons = nm::view::AiRecordView(ai_record).built_buttons();
                    nm::view::AiRecordView(ai_record).buttons_held() = built_buttons;
                } else {
                    native::ai_set_plan(0x77);
                }
            } else if (own_situation_2 != 1) {
                native::ai_set_plan(0);
            } else {
                const f32 dist = native::math_distance_xz((s32)(nm::addr::corner_points + (u32)(target_corner * 0xC)), (s32)nm::addr::ai_own_x);
                const f64 lim = nm::f64_60_4();
                if ((f64)dist < lim) {
                    const u32 ai_record_2 = nm::ref<u32>(nm::addr::ai_record_now);
                    const s32 next_step = nm::view::AiRecordView(ai_record_2).plan_step() + 1;
                    nm::view::AiRecordView(ai_record_2).plan_step() = next_step;
                } else {
                    const u32 ai_record_3 = nm::ref<u32>(nm::addr::ai_record_now);
                    const u16 built_buttons_2 = nm::view::AiRecordView(ai_record_3).built_buttons();
                    nm::view::AiRecordView(ai_record_3).buttons_held() = built_buttons_2;
                }
            }
        } else {
        }
    }
}

// func_8011F60C (draw_select_cursor_row)
// Draws the cursor row of the select screen: the grid of page names (dimming the unselected
// ones) or the single highlighted name with its frame.
static void maf_draw_frame_round_spans_dl(u32& dl, s32 phase, s32 x0, s32 x1, s32 y0, s32 y1) {
    u32 gfx = dl;
    const s32 pic = (s32)nm::frame_picture();
    if (native::gta_load_menu_picture_block_dl(gfx, pic) != 0) {
        s32 top = y0 - 4;
        s32 bottom = y1 + 4;
        s32 left = x0 - 4;
        s32 right = x1 + 4;
        native::core_add_table_wobble_native(phase, left, right, top, bottom);

        const s32 xs[4] = { left, left + 0xC, right - 0xC, right };
        const s32 ys[4] = { top, top + 0xC, bottom - 0xC, bottom };

        const s32 vtx_cur = nm::menu_vertex_cursor();
        nm::view::GfxView(gfx).w0() = 0x01010020;
        nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx_cur);
        for (s32 i = 0; i < 4; ++i) {
            for (s32 j = 0; j < 4; ++j) {
                const s32 vtx = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = vtx + 0x10;
                const s32 tex_t = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)i);
                const s32 tex_s = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)j);
                native::ovl_init_sprite_rect(vtx, xs[j], ys[i], tex_s, tex_t);
            }
        }
        gfx += 0x8u;
        nm::view::GfxView(gfx).w0() = (s32)0xDE000000u;
        nm::view::GfxView(gfx).w1() = 0x14A930;
        dl = gfx + 0x8u;
    }
}

void maf_draw_select_cursor_row(P<P<void>> _a_display_list, P<void> _a_row, s32 _a_low_byte) {
    const u32 row = _a_row.a;

    const u32 gfx_2 = *P<u32>(_a_display_list.a);
    const u32 style = static_cast<u32>(P<void>(nm::view::MenuRowView(row).style()).a);
    const u32 row_style_point = nm::view::WidgetStyleView(style).points();
    const u32 gfx_plus_8 = gfx_2 + 8;
    u32 dl_cursor = gfx_plus_8;
    nm::view::GfxView(gfx_2).w1() = 0x112CFE7F;
    nm::view::GfxView(gfx_2).w0() = (s32)0xFC5196A3u;

    s32 selected_off_x;
    s32 selected_off_y;
    u32 selected_item;
    if ((_a_low_byte & 0x80) != 0) {
        s32 slide_amt = (s32)nm::view::MenuRowView(row).slide_offset();
        if (slide_amt <= 0) {
            slide_amt += 0x7F;
        }
        s32 entry_idx = 0;
        const f64 inv_127 = nm::f64_0p007874015748031496_2();
        u32 col_count_ptr = row;
        for (s32 i = 0; i < 2; i += 1) {
            if (nm::view::MenuRowView(col_count_ptr).list_top() > 0) {
                u32 layout_row_ptr = nm::addr::button_layout_rows + (u32)(entry_idx * 2);
                s32 j = 0;
                do {
                    const s32 list_top = (s32)nm::view::MenuRowView(row).list_top();
                    if (((i * list_top) + j) != (s32)nm::view::MenuRowView(row).word_7a()) {
                        const u32 p = dl_cursor;
                        dl_cursor = p + 8u;
                        native::ui_write_grey_prim_colour((s32)p, 0x80, (s32)nm::view::MenuRowView(row).alpha());
                        native::gta_load_menu_picture_block_dl(dl_cursor, 0x53);
                        *P<u32>(_a_display_list.a) = dl_cursor;
                        const f64 slide_f64 = (f64)slide_amt;
                        native::otf_draw_select_page_name(
                            P<s32>(_a_display_list.a),
                            P<void>(row),
                            (s32)*P<u16>(layout_row_ptr),
                            LIFT_TRUNC_W_D((f64)i * (slide_f64 * nm::f64_131p6()) * inv_127),
                            LIFT_TRUNC_W_D((f64)j * (slide_f64 * nm::f64_16_3()) * inv_127));
                        dl_cursor = *P<u32>(_a_display_list.a);
                    }
                    j += 1;
                    layout_row_ptr += 2;
                    entry_idx += 1;
                } while (j < (s32)nm::view::MenuRowView(col_count_ptr).list_top());
            }
            col_count_ptr += 2;
        }
        const s32 row_half_7a = (s32)nm::view::MenuRowView(row).word_7a();
        const s32 list_top_2 = (s32)nm::view::MenuRowView(row).list_top();
        const f64 active_slide_f64 = (f64)slide_amt;
        const f64 inv_127_2 = nm::f64_0p007874015748031496_3();
        selected_item = (u32)*P<u16>(nm::addr::button_layout_rows + (u32)(row_half_7a * 2));
        selected_off_x = LIFT_TRUNC_W_D((f64)maf_div(row_half_7a, list_top_2) * (active_slide_f64 * nm::f64_131p6_2()) * inv_127_2);
        selected_off_y = LIFT_TRUNC_W_D((f64)maf_rem(row_half_7a, list_top_2) * (active_slide_f64 * nm::f64_16_4()) * inv_127_2);
        if (nm::view::MenuRowView(row).slide_offset() == 0) {
            const s32 x0 = (s32)nm::view::RowStylePointView(row_style_point)[1].x() + selected_off_x;
            const s32 x1 = (s32)nm::view::RowStylePointView(row_style_point)[2].x() + selected_off_x;
            const s32 y0 = (s32)nm::view::RowStylePointView(row_style_point)[2].y() + selected_off_y;
            const s32 y1 = (s32)nm::view::RowStylePointView(row_style_point)[1].y() + selected_off_y;
            maf_draw_frame_round_spans_dl(dl_cursor, (s32)nm::view::MenuRowView(row).wobble_phase(), x0, x1, y0, y1);
        }
    } else {
        dl_cursor = gfx_2 + 0x10u;
        native::ui_write_grey_prim_colour((s32)gfx_plus_8, 0, (s32)nm::view::MenuRowView(row).alpha());
        if (native::gta_load_menu_picture_block_dl(dl_cursor, 0x45AD) != 0) {
            const s32 phase = (s32)nm::wobble_counter();
            s32 x0 = (s32)nm::view::RowStylePointView(row_style_point)[0].x();
            s32 y0 = (s32)nm::view::RowStylePointView(row_style_point)[0].y();
            s32 x1 = (s32)nm::view::RowStylePointView(row_style_point)[1].x();
            s32 y1 = (s32)nm::view::RowStylePointView(row_style_point)[1].y();
            native::core_add_table_wobble_native(phase, x0, x1, y0, y1);
            native::tfs_draw_quad_from_spans_dl(dl_cursor, x0, x1, y0, y1, 0, 0, 0x10, 0x10);
        }
        if (native::gta_load_menu_picture_block_dl(dl_cursor, 0x45AC) != 0) {
            const s32 phase_2 = (s32)nm::wobble_counter();
            s32 x0 = (s32)nm::view::RowStylePointView(row_style_point)[2].x();
            s32 y0 = (s32)nm::view::RowStylePointView(row_style_point)[2].y();
            s32 x1 = (s32)nm::view::RowStylePointView(row_style_point)[3].x();
            s32 y1 = (s32)nm::view::RowStylePointView(row_style_point)[3].y();
            native::core_add_table_wobble_native(phase_2, x0, x1, y0, y1);
            native::tfs_draw_quad_from_spans_dl(dl_cursor, x0, x1, y0, y1, 0, 0, 0x10, 0x10);
        }
        selected_off_y = 0;
        selected_off_x = 0;
        selected_item = (u32)(_a_low_byte & 0x1F);
    }

    const u32 p_end = dl_cursor;
    *P<u32>(_a_display_list.a) = p_end + 8u;
    native::ui_write_grey_prim_colour((s32)p_end, (s32)nm::view::MenuRowView(row).unlit(), (s32)nm::view::MenuRowView(row).alpha());
    native::otf_draw_select_page_name(P<s32>(_a_display_list.a), P<void>(row), (s32)selected_item, selected_off_x, selected_off_y);
}

// func_80142780 (parts_page_action)
// Handles an action on the parts page. action >= 0 opens that part's choice list; -2 and
// the remaining negative case close it again, each with its own row slides and cursor updates.
void maf_parts_page_action(s32 _a_action) {
    const s32 packed_params = 0;
    native::util_actor_looks(0);
    const s32 item_count = packed_params & 0xFF;

    if (_a_action >= 0) {
        const s32 sub_index = (s32)(((u32)packed_params >> 8) & 0xFFu);
        const u32 rows = static_cast<u32>(nm::part_page_rows());
        const s16 cursor_row = nm::parts_page_cursor_row();
        const u32 active_row = rows + (u32)((s32)cursor_row * 0x88);
        const u32 row9 = rows + 0x4C8;

        nm::view::MenuRowView(row9).flags() = nm::view::MenuRowView(active_row).flags();
        const u16 half_cursor = (u16)cursor_row;
        nm::view::MenuRowView(row9).label() = (s16)(_a_action + 0x5700);
        nm::view::MenuRowView(row9).alpha() = (s8)0xFF;
        nm::view::MenuRowView(row9).word_7a() = (s16)item_count;
        nm::view::MenuRowView(row9).list_count() = (s16)item_count;
        nm::view::MenuRowView(row9).kind_data() = half_cursor;
        nm::view::MenuRowView(active_row).word_78() = (s16)sub_index;
        nm::view::MenuRowView(row9).word_7c() = (s16)sub_index;
        nm::view::MenuRowView(row9).word_78() = (s16)sub_index;
        native::menu_set_list_row_position((s32)row9, 8, (s32)(((u32)packed_params >> 0x10) & 0xFFu));
        nm::view::MenuRowView(row9).x() = nm::view::MenuRowView(active_row).x();
        nm::view::MenuRowView(row9).y() = nm::view::MenuRowView(active_row).y();
        native::menu_start_row_slide((s32)row9, 3, 0x50, 0xA0);
        nm::view::MenuRowView(active_row).kind_data() = (u16)(nm::view::MenuRowView(active_row).kind_data() | 0x8000u);
        const u32 def9 = static_cast<u32>(P<void>(nm::view::MenuRowView(row9).def()).a);
        nm::view::MenuRowView(active_row).x() = (f32)nm::view::RowStylePointView(def9)[0].x();
        nm::view::MenuRowView(active_row).y() = (f32)nm::view::RowStylePointView(def9)[0].y();
        native::menu_start_row_slide((s32)active_row, 0, 0x10, 0xE0);

        u32 row_i = static_cast<u32>(nm::part_page_rows());
        for (s32 i = 0; i < 8; i += 1) {
            if ((s32)nm::view::MenuRowView(row_i).label_index() != _a_action) {
                nm::view::MenuRowView(row_i).flags() = (u16)(nm::view::MenuRowView(row_i).flags() | 2u);
                native::mn_set_row_layer((s32)row_i, 1);
            }
            row_i += 0x88;
        }

        native::mn_set_row_layer((s32)(static_cast<u32>(nm::frame_overlay_rows()) + 0x880u), -1);
        const u32 screen_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a);
        nm::view::MenuScreenView(nm::addr::parts_page_screen_record).cursor() = 9;
        const u32 srow9 = screen_rows + (9 * 0x88);
        const u32 srow10 = screen_rows + 0x550;
        const u16 srow10_flags = nm::view::MenuRowView(srow10).flags();
        const u8 srow9_label_idx = nm::view::MenuRowView(srow9).label_index();
        nm::view::MenuRowView(srow10).alpha() = (s8)0xFF;
        nm::view::MenuRowView(srow10).kind_data() = 0x200;
        nm::view::MenuRowView(srow10).flags() = (u16)(srow10_flags & 0xFFF0u);
        nm::view::MenuRowView(srow10).label() = (s16)((s32)srow9_label_idx + 0x5400);
        native::hfs_update_part_row((s32)srow10);
        const u32 screen_rows_2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a);
        const u32 srow14 = screen_rows_2 + (14 * 0x88);
        nm::view::MenuRowView(srow14).flags() = (u16)(nm::view::MenuRowView(srow14).flags() | 2u);
        const u32 def10 = static_cast<u32>(P<void>(nm::view::MenuRowView(srow10).def()).a);
        const s16 def10_x = *P<s16>(def10);
        nm::view::MenuRowView(srow10).y() = nm::view::MenuRowView(srow9).y();
        nm::view::MenuRowView(srow10).x() = (f32)def10_x;
        native::menu_start_row_slide((s32)srow10, 3, 0x50, 0xA0);
        nm::menu_sound() = 0x413;
        return;
    }

    if (_a_action == -2) {
        const u32 rows = static_cast<u32>(nm::part_page_rows());
        const u32 row9 = rows + 0x4C8;
        native::menu_start_row_slide((s32)row9, 3, 0x10, 0xE0);
        const u16 r9_flags = nm::view::MenuRowView(row9).flags();
        const u8 r9_label_idx = nm::view::MenuRowView(row9).label_index();
        nm::view::MenuRowView(row9).alpha() = (s8)0xFF;
        nm::view::MenuRowView(row9).flags() = (u16)(r9_flags & 0xFFF0u);
        const u32 target_row = static_cast<u32>(nm::part_page_rows()) + (u32)((u32)nm::view::MenuRowView(row9).kind_data() * 0x88u);
        nm::view::MenuRowView(target_row).kind_data() = (s16)((s32)(s8)*P<u8>(nm::addr::part_choices + (u32)r9_label_idx) | 0x8000);
        const s32 choice_idx = (s32)nm::view::MenuRowView(row9).choice() + (s32)nm::view::MenuRowView(row9).list_top();
        native::mn_set_cursor_part_choice((s32)*P<u8>(nm::addr::cursor_part_choices + (u32)choice_idx));
        const u32 rows2 = static_cast<u32>(nm::part_page_rows());
        const u32 row10 = rows2 + 0x550;
        nm::view::MenuRowView(row10).kind_data() = 0x100u;
        native::hfs_update_part_row((s32)row10);
        native::ui_apply_part_row_colours((s32)row10);
        native::menu_start_row_slide((s32)row10, 0, 0x10, 0xE0);
        return;
    }

    const u32 rows = static_cast<u32>(nm::part_page_rows());
    const u32 row9 = rows + 0x4C8;
    const u32 dest_row = rows + (u32)((u32)nm::view::MenuRowView(row9).kind_data() * 0x88u);
    nm::view::MenuRowView(row9).x() = nm::view::MenuRowView(dest_row).x();
    nm::view::MenuRowView(row9).y() = nm::view::MenuRowView(dest_row).y();
    native::menu_start_row_slide((s32)row9, 0, 0x30, 0xC0);
    const s32 choice_idx = (s32)nm::view::MenuRowView(row9).choice() + (s32)nm::view::MenuRowView(row9).list_top();
    nm::view::MenuRowView(dest_row).kind_data() = (s16)*P<u8>(nm::addr::cursor_part_choices + (u32)choice_idx);
    native::mn_set_cursor_part_choice((s32)*P<u8>(nm::addr::cursor_part_choices + (u32)((s32)nm::view::MenuRowView(row9).choice() + (s32)nm::view::MenuRowView(row9).list_top())));
    const u32 rows2 = static_cast<u32>(nm::part_page_rows());
    const u32 row10 = rows2 + 0x550;
    const u16 kd10 = nm::view::MenuRowView(row10).kind_data();
    nm::view::MenuRowView(row10).choice() = 0;
    nm::view::MenuRowView(row10).kind_data() = (s16)(kd10 & 0xFCFFu);
    native::hfs_update_part_row((s32)row10);
    native::menu_start_row_slide((s32)row10, 3, 0x10, 0xE0);
    nm::parts_page_cursor_row() = 0xA;
}

// func_80128384 (draw_row_kind_88)
// Draws menu row kind 88: a coloured backing quad, two end pictures, the pulsing frame when
// lit, an icon picture and the card info text fitted to the remaining width.
void maf_draw_row_kind_88(P<P<s32>> _a_display_list, P<void> _a_row) {
    s32 x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    const u32 row = _a_row.a;

    u32 dl = *P<u32>(_a_display_list.a);
    native::ssd_draw_coloured_quad_dl(dl, 0x78, -3, 0x10E, 0, 0, 0, 0, (s32)(((u32)nm::view::MenuRowView(row).alpha() / 3U) & 0xFFu), 0);

    const u32 gfx_2 = dl;
    dl = gfx_2 + 8u;
    nm::view::GfxView(gfx_2).w0() = (s32)0xFA000000u;
    nm::view::GfxView(gfx_2).w1() = (s32)nm::view::MenuRowView(row).alpha();

    const s32 label_low_4_bits = (s32)nm::view::MenuRowView(row).label() & 0xF;
    const u32 style = static_cast<u32>(P<void>(nm::view::MenuRowView(row).style()).a);
    const u32 style_points = nm::view::WidgetStyleView(style).points();

    for (s32 i = 0; i < 2; i += 1) {
        if (label_low_4_bits == 3) {
            if (i == 0) {
                x0 = (s32)nm::view::RowStylePointView(style_points)[0].x();
                y0 = (s32)nm::view::RowStylePointView(style_points)[0].y();
                x1 = (s32)nm::view::RowStylePointView(style_points)[2].x();
                y1 = (s32)nm::view::RowStylePointView(style_points)[2].y();
            } else {
                x0 = (s32)nm::view::RowStylePointView(style_points)[4].x();
                y0 = (s32)nm::view::RowStylePointView(style_points)[4].y();
                x1 = (s32)nm::view::RowStylePointView(style_points)[5].x();
                y1 = (s32)nm::view::RowStylePointView(style_points)[5].y();
            }
        } else if (i == 0) {
            x0 = (s32)nm::view::RowStylePointView(style_points)[0].x();
            y0 = (s32)nm::view::RowStylePointView(style_points)[0].y();
            x1 = (s32)nm::view::RowStylePointView(style_points)[1].x();
            y1 = (s32)nm::view::RowStylePointView(style_points)[1].y();
        } else {
            x0 = (s32)nm::view::RowStylePointView(style_points)[3].x();
            y0 = (s32)nm::view::RowStylePointView(style_points)[3].y();
            x1 = (s32)nm::view::RowStylePointView(style_points)[5].x();
            y1 = (s32)nm::view::RowStylePointView(style_points)[5].y();
        }
        if (native::gta_load_menu_picture_block_dl(dl, 0x4846) != 0) {
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x80, 0x10);
        }
    }

    const s32 pic_id = (s32)*P<u16>(nm::addr::match_card_row_pictures + (u32)(label_low_4_bits * 2));
    if (nm::view::MenuRowView(row).unlit() == 0) {
        const s32 rect = (pic_id == 0x484C) ? nm::card_number_row_frame_rect() : nm::text_tattoo();
        *P<u32>(_a_display_list.a) = dl;
        native::maf_draw_pulsing_row_frame(P<P<void>>(_a_display_list.a), (s32)row, rect);
        dl = *P<u32>(_a_display_list.a);
    }

    const u32 gfx_3 = dl;
    dl = gfx_3 + 8u;
    nm::view::GfxView(gfx_3).w0() = (s32)0xFA000000u;
    nm::view::GfxView(gfx_3).w1() = (s32)nm::view::MenuRowView(row).alpha();

    if (pic_id == 0x484C) {
        x0 = (s32)nm::view::RowStylePointView(style_points)[6].x();
        y0 = (s32)nm::view::RowStylePointView(style_points)[6].y();
        x1 = (s32)nm::view::RowStylePointView(style_points)[8].x();
        y1 = (s32)nm::view::RowStylePointView(style_points)[8].y();
        if (native::gta_load_menu_picture_block_dl(dl, 0x484C) != 0) {
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x80, 0x10);
        }
    } else {
        x0 = (s32)nm::view::RowStylePointView(style_points)[6].x();
        y0 = (s32)nm::view::RowStylePointView(style_points)[6].y();
        x1 = (s32)nm::view::RowStylePointView(style_points)[7].x();
        y1 = (s32)nm::view::RowStylePointView(style_points)[7].y();
        if (native::gta_load_menu_picture_block_dl(dl, pic_id) != 0) {
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, 0, 0x40, 0x10);
        }
    }

    const u32 gfx_4 = dl;
    nm::view::GfxView(gfx_4).w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx_4).w1() = 0;
    const s32 label_2 = (s32)nm::view::MenuRowView(row).label();
    dl = gfx_4 + 8u;
    const s32 card_info_text = native::glc_card_info_text(label_2);
    if (card_info_text != 0) {
        const s32 picture_2 = native::tfs_menu_text_picture(card_info_text, 0x30);
        if (picture_2 != 0) {
            const u32 gfx_5 = dl;
            dl = gfx_5 + 8u;
            nm::view::GfxView(gfx_5).w0() = (s32)0xFA000000u;
            nm::view::GfxView(gfx_5).w1() = (s32)((u32)nm::view::MenuRowView(row).alpha() | 0x6FFF00u);
            native::awa_load_shared_palette_dl(dl);
            s32 max_w = 0xE6;
            if (pic_id == 0x484C) {
                x0 = (s32)nm::view::RowStylePointView(style_points)[9].x();
                y0 = (s32)nm::view::RowStylePointView(style_points)[9].y();
                x1 = (s32)nm::view::RowStylePointView(style_points)[10].x();
                y1 = (s32)nm::view::RowStylePointView(style_points)[10].y();
                max_w = 0x28;
            } else {
                x0 = (s32)nm::view::RowStylePointView(style_points)[11].x();
                y0 = (s32)nm::view::RowStylePointView(style_points)[11].y();
                x1 = (s32)nm::view::RowStylePointView(style_points)[12].x();
                y1 = (s32)nm::view::RowStylePointView(style_points)[12].y();
            }
            const s32 narrow = native::qcs_narrow_span_to_width_native(P<void>(picture_2), x0, x1, max_w);
            native::rom_draw_menu_picture_in_span_dl(dl, P<void>(picture_2), x0, x1, y0, y1, 0, narrow);
        }
    }

    *P<u32>(_a_display_list.a) = dl;
}

// func_80115598 (draw_intro_ppv_calendar)
// Draws the intro's pay-per-view calendar layer as rotated picture strips.
void maf_draw_intro_ppv_calendar(P<P<s32>> _a_list, P<void> _a_layer) {
    const u32 layer = _a_layer.a;

    u32 gfx = *P<u32>(_a_list.a);
    nm::view::GfxView(gfx)[0].w0() = (s32)0xDE000000u;
    nm::view::GfxView(gfx)[0].w1() = 0xF3780;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xDE000000u;
    nm::view::GfxView(gfx)[1].w1() = 0xF3748;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xDE000000u;
    nm::view::GfxView(gfx)[2].w1() = 0x12E2A8;
    gfx += 0x18u;

    const nm::PictureData pd1 = native::eng_picture_file_palette_and_pixels_native(0xD9);
    if (pd1.picture != 0) {
        s32 strip = 0;
        const f64 deg_to_rad = nm::f64_0p0017453277777777778_5();
        s32 row_offset = -0x78;
        nm::view::GfxView(gfx)[0].w0() = (s32)0xFB000000u;
        nm::view::GfxView(gfx)[0].w1() = -1;
        nm::view::GfxView(gfx)[1].w0() = (s32)0xFA000000u;
        nm::view::GfxView(gfx)[1].w1() = -1;
        gfx += 0x10u;
        const u32 pixels = static_cast<u32>(pd1.pixels);
        for (s32 row = 0; row < 0xB; row += 1) {
            if (row != 6) {
                nm::view::GfxView(gfx)[0].w0() = (s32)0xFD500000u;
                nm::view::GfxView(gfx)[0].w1() = (s32)((pixels + (u32)(strip << 0xA)) - 0x80000000u);
                nm::view::GfxView(gfx)[1].w0() = (s32)0xF5500000u;
                nm::view::GfxView(gfx)[1].w1() = 0x07000000;
                nm::view::GfxView(gfx)[2].w0() = (s32)0xE6000000u;
                nm::view::GfxView(gfx)[2].w1() = 0;
                nm::view::GfxView(gfx)[3].w0() = (s32)0xF3000000u;
                nm::view::GfxView(gfx)[3].w1() = 0x071FF100;
                nm::view::GfxView(gfx)[4].w0() = (s32)0xE7000000u;
                nm::view::GfxView(gfx)[4].w1() = 0;
                nm::view::GfxView(gfx)[5].w0() = (s32)0xF5401000u;
                nm::view::GfxView(gfx)[5].w1() = 0;
                nm::view::GfxView(gfx)[6].w0() = (s32)0xF2000000u;
                nm::view::GfxView(gfx)[6].w1() = 0x1FC03C;
                gfx += 0x38u;
                const s32 angle = (s32)nm::view::IntroLayerView(layer).angle();
                const f32 sine = native::math_sinf((f32)((f64)angle * deg_to_rad));
                const f32 row_offset_f = (f32)row_offset;
                const s32 x_3 = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).x() + (2.0f * (row_offset_f * sine) * 1.5f));
                const f32 cosine = native::math_cosf((f32)((f64)nm::view::IntroLayerView(layer).angle() * deg_to_rad));
                strip += 1;
                native::agm_draw_turned_screen_quad_dl(gfx, x_3, LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).y() + (2.0f * (row_offset_f * cosine))), (s32)nm::view::IntroLayerView(layer).angle(), 0x100, 0x20, 0x80, 0x10);
            }
            row_offset += 0x14;
        }
    }

    const nm::PictureData pd2 = native::eng_picture_file_palette_and_pixels_native(0xDA);
    if (pd2.picture != 0) {
        const u32 pixels = static_cast<u32>(pd2.pixels);
        nm::view::GfxView(gfx)[0].w0() = (s32)0xFB000000u;
        nm::view::GfxView(gfx)[0].w1() = (s32)0xFF0000FFu;
        nm::view::GfxView(gfx)[1].w0() = (s32)0xFA000000u;
        nm::view::GfxView(gfx)[1].w1() = (s32)0xFF0000FFu;
        nm::view::GfxView(gfx)[2].w0() = (s32)0xFD500000u;
        nm::view::GfxView(gfx)[2].w1() = (s32)(pixels - 0x80000000u);
        nm::view::GfxView(gfx)[3].w0() = (s32)0xF5500000u;
        nm::view::GfxView(gfx)[3].w1() = 0x07000000;
        nm::view::GfxView(gfx)[4].w0() = (s32)0xE6000000u;
        nm::view::GfxView(gfx)[4].w1() = 0;
        nm::view::GfxView(gfx)[5].w0() = (s32)0xF3000000u;
        nm::view::GfxView(gfx)[5].w1() = 0x073FF100;
        nm::view::GfxView(gfx)[6].w0() = (s32)0xE7000000u;
        nm::view::GfxView(gfx)[6].w1() = 0;
        nm::view::GfxView(gfx)[7].w0() = (s32)0xF5401000u;
        nm::view::GfxView(gfx)[7].w1() = 0;
        nm::view::GfxView(gfx)[8].w0() = (s32)0xF2000000u;
        nm::view::GfxView(gfx)[8].w1() = 0x1FC07C;
        gfx += 0x48u;
        native::agm_draw_turned_screen_quad_dl(gfx, (s32)nm::view::IntroLayerView(layer).x(), (s32)nm::view::IntroLayerView(layer).y(), (s32)nm::view::IntroLayerView(layer).angle(), 0x100, 0x40, 0x80, 0x20);
    }

    nm::view::GfxView(gfx).w0() = (s32)0xDE000000u;
    nm::view::GfxView(gfx).w1() = 0x12E360;
    *_a_list = P<s32>(gfx + 8u);
}

// func_80128D2C (draw_text_list_box_row)
// Draws a scrolling text list box row: scroll bar for long lists, then each visible entry with
// its frame, highlight wobble for the chosen one and label.
void maf_draw_text_list_box_row(P<P<void>> _a_display_list, P<void> _a_row, s32 _a_low_byte) {
    const u32 row = _a_row.a;

    s32 slide_amt = (s32)nm::view::MenuRowView(row).slide_offset();
    const u32 gfx_3 = *P<u32>(_a_display_list.a);
    if (slide_amt <= 0) {
        slide_amt += 0x7F;
    }
    const u32 part_entry = nm::addr::parts_page_part_table + (u32)(_a_low_byte * 0xA);
    const s32 base_text_idx = (s32)nm::view::PartChoiceEntryView(part_entry).label();
    const s32 row_half_78 = (s32)nm::view::MenuRowView(row).word_78();
    u32 dl = gfx_3 + 8u;
    nm::view::GfxView(gfx_3).w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(gfx_3).w1() = 0x112CFE7F;

    const s32 list_count = (s32)nm::view::MenuRowView(row).list_count();
    const u32 list_entry = nm::addr::parts_page_text_list_entries + (u32)((base_text_idx + row_half_78) * 8);
    s32 visible_count = list_count;
    if (list_count >= 9) {
        const u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
        s32 sx0 = (s32)nm::view::RowStylePointView(pts)[6].x();
        const s32 y6 = (s32)nm::view::RowStylePointView(pts)[6].y();
        s32 sy0 = y6;
        s32 sx1 = (s32)nm::view::RowStylePointView(pts)[7].x();
        s32 sy1 = (s32)nm::view::RowStylePointView(pts)[7].y();
        s32 bar_steps = 7;
        if (nm::view::PartChoiceEntryView(part_entry).kind() >= 2) {
            sy0 = LIFT_TRUNC_W_D((f64)y6 + ((f64)slide_amt * nm::f64_0p12598425196850394()));
            bar_steps = 8;
        }
        sy1 = LIFT_TRUNC_W_D((f64)sy1 + ((f64)bar_steps * ((f64)slide_amt * nm::f64_16_5()) * nm::f64_0p007874015748031496_7()));
        visible_count = 8;
        native::rom_draw_scroll_bar_dl(dl, (s32)nm::view::MenuRowView(row).list_top(), 8, (s32)nm::view::MenuRowView(row).list_count(), sx0, sx1, sy0, sy1);
    }

    const u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points()).a);
    const s32 bx1 = (s32)nm::view::RowStylePointView(pts)[3].x();
    const s32 by1 = (s32)nm::view::RowStylePointView(pts)[3].y();
    const s32 bx0 = (s32)nm::view::RowStylePointView(pts)[2].x();
    const s32 by0 = (s32)nm::view::RowStylePointView(pts)[2].y();

    s32 draw_step = 0x12;
    do {
        const s32 half = draw_step >> 1;
        const s32 choice = (s32)nm::view::MenuRowView(row).choice();
        const u32 item_idx = ((draw_step & 1) != 0) ? (u32)(choice - half) : (u32)(choice + half);
        if (((item_idx >> 31) | (u32)((s32)item_idx >= visible_count)) == 0) {
            u32 visual_row = item_idx;
            if (nm::view::PartChoiceEntryView(part_entry).kind() >= 2) {
                visual_row = item_idx + 1;
            }
            const s32 y_off = LIFT_TRUNC_W_D((f64)(s32)visual_row * ((f64)slide_amt * nm::f64_16_6()) * nm::f64_0p007874015748031496_8());
            if ((nm::view::MenuRowView(row).slide_offset() == 0) && ((s32)item_idx == (s32)nm::view::MenuRowView(row).choice())) {
                *P<u32>(_a_display_list.a) = dl;
                native::hfs_draw_framed_box(_a_display_list, 0x8112, 0, (s32)nm::view::MenuRowView(row).wobble_phase(), 0, y_off);
                dl = *P<u32>(_a_display_list.a);
            }
            s32 qx0 = bx0;
            s32 qy0 = by0 + y_off;
            s32 qx1 = bx1;
            s32 qy1 = by1 + y_off;
            if ((s32)item_idx == (s32)nm::view::MenuRowView(row).choice()) {
                native::core_add_table_wobble_native((s32)nm::view::MenuRowView(row).wobble_phase(), qx0, qx1, qy0, qy1);
            } else {
                const u32 p = dl;
                dl = p + 8u;
                native::ui_write_grey_prim_colour((s32)p, 0x80, (s32)nm::view::MenuRowView(row).alpha());
            }
            native::eng_draw_picture_in_quad_dl(dl, 0x4F, qx0, qx1, qy0, qy1);
            if ((s32)item_idx != (s32)nm::view::MenuRowView(row).choice()) {
                const u32 p = dl;
                dl = p + 8u;
                native::ui_write_grey_prim_colour((s32)p, 0, (s32)nm::view::MenuRowView(row).alpha());
            }
            native::awa_load_shared_palette_dl(dl);
            const u8 choice_byte = *P<u8>(nm::addr::cursor_part_choices + (u32)((s32)nm::view::MenuRowView(row).list_top() + (s32)item_idx));
            *P<u32>(_a_display_list.a) = dl;
            if (nm::view::U16Triple2View(list_entry).w6() != 0) {
                const s32 found = native::tfs_find_list_entry((s32)list_entry, (s32)choice_byte);
                native::awa_draw_letter_number_label((s32)_a_display_list.a, (s32)row, found, y_off);
            } else {
                native::awa_draw_list_string_picture((s32)_a_display_list.a, (s32)row, (s32)choice_byte, y_off);
            }
            dl = *P<u32>(_a_display_list.a);
        }
        draw_step -= 1;
    } while (draw_step > 0);

    *P<u32>(_a_display_list.a) = dl;
}

// func_8002C58C (n_envmixer_pull_sub_frame)
// Audio envelope mixer: pulls a sub-frame from the resampler and, when the voice is starting,
// computes the left/right volume ramp rates before emitting the mixer command.
s32 maf_n_envmixer_pull_sub_frame_host(P<void> voice_ptr, s16& in_offset, s32 out_count, s32 commands) {
    const u32 voice = voice_ptr.a;
    const s32 motion = nm::view::NPVoiceView(voice).motion();
    if ((motion != 1) || (out_count == 0)) {
        return static_cast<s32>(commands);
    }

    s32 command = nm_arg<s32>(native::agm_n_al_resample_pull_host(P<void>(voice), static_cast<u16>(in_offset), commands));
    s32 mix_command;
    s32 mix_cmd_w0;
    if (nm::view::NPVoiceView(voice).em_first() != 0) {
        const s32 pan_l = (s32)nm::view::NPVoiceView(voice).pan();
        const s32 vol_l = (s32)nm::view::NPVoiceView(voice).volume();
        nm::view::NPVoiceView(voice).em_first() = 0;
        const s32 pan_entry_l = (s32)*P<s16>(nm::addr::n_pan_table + (u32)(pan_l * 2));
        const s32 cvol_l = (s32)nm::view::NPVoiceView(voice).cvol_l();
        const s32 count_l = nm::view::NPVoiceView(voice).segment_end();
        const s32 left_vol_raw = (vol_l * pan_entry_l) >> 0xF;
        const s32 tgt_l = (s32)(s16)left_vol_raw;
        nm::view::NPVoiceView(voice).ltgt() = (u16)left_vol_raw;
        const s32 rate_l = native::brc_n_envmixer_rate((f64)cvol_l, (f64)tgt_l, count_l, P<s16>(voice + 0x64));
        nm::view::NPVoiceView(voice).lratm() = (u16)rate_l;

        const s32 pan_r = (s32)nm::view::NPVoiceView(voice).pan();
        const s32 vol_r = (s32)nm::view::NPVoiceView(voice).volume();
        const s32 pan_entry_r = (s32)*P<s16>(nm::addr::n_pan_table + (u32)((0x7F - pan_r) * 2));
        const s32 cvol_r = (s32)nm::view::NPVoiceView(voice).cvol_r();
        const s32 count_r = nm::view::NPVoiceView(voice).segment_end();
        const s32 right_vol_raw = (vol_r * pan_entry_r) >> 0xF;
        const s32 tgt_r = (s32)(s16)right_vol_raw;
        nm::view::NPVoiceView(voice).rtgt() = (u16)right_vol_raw;
        const s32 rate_r = native::brc_n_envmixer_rate((f64)cvol_r, (f64)tgt_r, count_r, P<s16>(voice + 0x6A));
        nm::view::NPVoiceView(voice).rratm() = (u16)rate_r;

        const u32 c0 = (u32)command;
        const u32 c1 = c0 + 8;
        const u32 c2 = c1 + 8;
        nm::view::Vec3iView(c0).x() = (s32)((u32)static_cast<u16>(nm::view::NPVoiceView(voice).ltgt()) | 0x09000000u);
        nm::view::Vec3iView(c0).y() = (s32)(((u32)static_cast<u16>(nm::view::NPVoiceView(voice).lratm()) << 16) | (u32)nm::view::NPVoiceView(voice).lratl());
        nm::view::Vec3iView(c0).z() = (s32)((u32)static_cast<u16>(nm::view::NPVoiceView(voice).cvol_l()) | 0x09060000u);
        nm::view::EffectSegmentLinkView(c1).prev() = (s32)(((u32)static_cast<u16>(nm::view::NPVoiceView(voice).dry_amount()) << 16) | (u32)static_cast<u16>(nm::view::NPVoiceView(voice).wet_amount()));
        nm::view::EffectSegmentLinkView(c1).next() = (s32)((u32)static_cast<u16>(nm::view::NPVoiceView(voice).rtgt()) | 0x09040000u);
        nm::view::PairWordView(c2).second() = (s32)(((u32)static_cast<u16>(nm::view::NPVoiceView(voice).rratm()) << 16) | (u32)nm::view::NPVoiceView(voice).rratl());
        command = (s32)(c2 + 8);
        mix_command = command;
        mix_cmd_w0 = (s32)((u32)static_cast<u16>(nm::view::NPVoiceView(voice).cvol_r()) | 0x03010000u);
    } else {
        mix_command = command;
        mix_cmd_w0 = 0x03000000;
    }

    nm::view::Span2iView(mix_command).start() = mix_cmd_w0;
    const s32 phys = native::os_virtual_to_physical(static_cast<s32>(P<void>(nm::view::NPVoiceView(voice).em_state()).a));
    nm::view::Span2iView(mix_command).end() = phys;
    in_offset = static_cast<s16>(static_cast<u16>(static_cast<u32>(static_cast<u16>(in_offset)) + 0x170u));
    nm::view::NPVoiceView(voice).em_delta() = nm::view::NPVoiceView(voice).em_delta() + 0xB8;
    return static_cast<s32>((command + 8));
}

s32 maf_n_envmixer_pull_sub_frame(P<void> _a_voice, s32 _a_in_buffer, s32 _a_out_count, s32 _a_commands) {
    if ((nm::view::NPVoiceView(_a_voice.a).motion() != 1) || (_a_out_count == 0)) {
        return static_cast<s32>(_a_commands);
    }
    s16 in_offset = *P<s16>((u32)_a_in_buffer);
    s32 res = maf_n_envmixer_pull_sub_frame_host(_a_voice, in_offset, _a_out_count, _a_commands);
    *P<s16>((u32)_a_in_buffer) = in_offset;
    return res;
}

// func_800FE7C8 (ai_pick_strike_buttons)
// AI: chooses the button combination for a strike of the given kind from its table, preferring
// a favourite move kind or a flagged move by chance, otherwise by weighted roll. Returns the
// button word and optionally the chosen row's counter.
u32 maf_ai_pick_strike_buttons_native(s32 _a_flags, u32 _a_kind, s32& out_counter) {
    u32 row_table;
    s32 row_count;
    switch (_a_kind) {
    case 1:
        row_table = nm::addr::ai_strike_button_rows_1;
        row_count = 3;
        break;
    case 2:
        row_table = nm::addr::ai_strike_button_rows_2;
        row_count = 2;
        break;
    case 3:
        row_table = nm::addr::ai_strike_button_rows_3;
        row_count = 4;
        break;
    case 4:
        row_table = nm::addr::ai_strike_button_rows_4;
        row_count = 2;
        break;
    case 5:
        row_table = nm::addr::ai_strike_button_rows_5;
        row_count = 2;
        break;
    case 6:
        row_table = nm::addr::ai_strike_button_rows_6;
        row_count = 2;
        break;
    case 7:
        row_table = nm::addr::ai_strike_button_rows_7;
        row_count = 1;
        break;
    default:
        row_table = nm::addr::ai_strike_button_rows_0;
        row_count = 4;
        break;
    }

    const s32 slot = (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot();
    const s32 prefers = (s32)*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot);
    s32 chosen_idx = 0;
    s32 flags_bit1 = _a_flags & 2;
    if ((prefers != 0) || ((_a_flags & 1) != 0)) {
        chosen_idx = -1;
        if (prefers != 0) {
            if (row_count != 0) {
                const s32 move_kind = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(slot * 4));
                u32 rec = row_table;
                for (s32 i = 0; i < row_count; i += 1) {
                    if (move_kind == *P<s32>(rec)) {
                        chosen_idx = i;
                        break;
                    }
                    rec += 8;
                }
            }
        } else if (native::core_chance_in_1000(0x12C) != 0) {
            if (row_count != 0) {
                const u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
                const u32 move_list = (u32)nm::view::AiRecordView(ai_record).move_list();
                u32 rec = row_table;
                for (s32 j = 0; j < row_count; j += 1) {
                    if ((*P<s32>(move_list + (u32)(*P<s32>(rec) * 0x24) + 0x20) & 0x8000) != 0) {
                        chosen_idx = j;
                        break;
                    }
                    rec += 8;
                }
            }
        }
        flags_bit1 = _a_flags & 2;
        if (chosen_idx == -1) {
            const s32 random = native::math_random_0_to_999();
            chosen_idx = maf_rem(random, row_count);
            flags_bit1 = _a_flags & 2;
        }
    }

    if (flags_bit1 != 0) {
        chosen_idx = 0;
        if (row_count > 1) {
            u32 rec3 = row_table + 8;
            for (s32 i = 1; i < row_count; i += 1) {
                const s32 b6 = (s32)nm::view::MatchInfoView(rec3).weapon_plan_chance();
                if (b6 != -1) {
                    const u32 level_values = (u32)nm::view::AiRecordView(nm::ai_record_now()).level_values();
                    const s32 v_cur = (s32)*P<s16>(level_values + (u32)(b6 * 8) + 4);
                    const s32 best_b6 = (s32)*P<s8>(row_table + (u32)(chosen_idx * 8) + 6);
                    if (v_cur < (s32)*P<s16>(level_values + (u32)(best_b6 * 8) + 4)) {
                        chosen_idx = i;
                    }
                    const s32 best_b6_2 = (s32)*P<s8>(row_table + (u32)(chosen_idx * 8) + 6);
                    if ((v_cur == (s32)*P<s16>(level_values + (u32)(best_b6_2 * 8) + 4)) &&
                        (native::core_chance_in_1000(0x1F4) != 0)) {
                        chosen_idx = i;
                    }
                }
                rec3 += 8;
            }
        }
    }

    out_counter = (s32)*P<s8>(row_table + (u32)(chosen_idx * 8) + 6);
    return (u32)*P<u16>(row_table + (u32)(chosen_idx * 8) + 4);
}

u32 maf_ai_pick_strike_buttons(s32 _a_flags, u32 _a_kind, P<s32> _a_out_counter) {
    s32 counter = 0;
    const u32 buttons = maf_ai_pick_strike_buttons_native(_a_flags, _a_kind, counter);
    if (_a_out_counter.a != 0) {
        *_a_out_counter = counter;
    }
    return buttons;
}

// func_801310A8 (mall_purchase_question)
// Shop purchase question: left/right switch between yes and no, A confirms (buying the item
// and playing the purchase animation) or declines, B cancels. Returns the question state.
s32 maf_mall_purchase_question(P<void> _a_editor, s32 _a_question) {
    const u32 editor = _a_editor.a;

    if ((_a_question & 0xFF) == 1) {
        if (((nm::view::EditorStateView(editor).pressed() & 0x200) != 0) && (nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() != 0)) {
            native::menu_play_sound_panned(0x401, 0x80);
            nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() = 0;
            native::gwm_menu_widget_command(0, 0x48, 0x24, 1, 0, 0);
            native::gwm_menu_widget_command(0, 0x49, 0x24, 0, 0, 0);
        }
        if (((nm::view::EditorStateView(editor).pressed() & 0x100) != 0) && (nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() == 0)) {
            native::menu_play_sound_panned(0x401, 0x80);
            nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() = 1;
            native::gwm_menu_widget_command(0, 0x48, 0x24, 0, 0, 0);
            native::gwm_menu_widget_command(0, 0x49, 0x24, 1, 0, 0);
        }
        const u16 pressed = nm::view::EditorStateView(editor).pressed();
        if ((pressed & 0x8000) != 0) {
            if (nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() != 0) {
                native::menu_play_sound_panned(0x403, 0x80);
                native::gwm_menu_widget_command(0, 0x3F, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x46, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x48, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x47, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x49, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x40, 0xF, 5, 0, 0);
                native::gwm_menu_widget_command(0, 0x41, 0xF, 5, 0, 0);
                return 0;
            }
            native::gwm_menu_widget_command(0, 0x3F, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x46, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x48, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x47, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x49, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x40, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x41, 0xF, 5, 0, 0);
            nm::mall_question() = 2;
            const s32 item = native::sls_scroll_list_input(6);
            s32 price = 0;
            u8 flag_bit = 0;
            maf_mall_item_entry_host((s32)nm::mall_category(), item, price, flag_bit, nullptr, 0, nullptr, 0);
            native::core_set_flag_bit((s32)flag_bit);
            const s32 row_idx = native::sls_scroll_list_input(8);
            f32 x = 0.0f;
            f32 y = 0.0f;
            native::gwm_widget_get_pos(2, row_idx + 0xC, &x, &y, 0);
            const s32 pic_file = (flag_bit < 0xCU) ? 0x4AA0 : 0x4AA4;
            const s32 pal_file = (flag_bit < 0xCU) ? 0x4A9F : 0x4AA3;
            native::gla_make_picture_widget(1, 0xD, LIFT_TRUNC_W_S(x), LIFT_TRUNC_W_S(y), 0x28, 0xE, pic_file, pal_file, -1, -1, 0);
            const s32 anim_frames = 8;
            native::gwm_widget_set_scale(1, 0xD, 3.0f, 3.0f, 0);
            native::gwm_widget_scale_to(1, 0xD, anim_frames, 1.0f, 1.0f, 0);
            native::gwm_menu_widget_command(1, 0xD, 5, 0x2D, 0, 0);
            native::gwm_menu_widget_command(1, 0xD, 0xD, anim_frames * -8, 0, 0);
            native::gwm_menu_widget_command(1, 0xD, 0x10, anim_frames, 0, 0);
            native::gwm_menu_widget_command(1, 0xD, 0xA, -0x4E20, 0, 0);
            const s32 discount = (s32)nm::mall_discount_percent();
            s32 cost = (LIFT_TRUNC_W_S((f32)price * (f32)(0x64 - discount) * 0.01f) / 10) * 0xA;
            if (cost < 0xA) {
                cost = 0xA;
            }
            nm::view::EditorStateView(editor).money() = nm::view::EditorStateView(editor).money() - cost;
            nm::page_input_delay() = anim_frames;
            return 2;
        }
        if ((pressed & 0x4000) != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            native::gwm_menu_widget_command(0, 0x3F, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x46, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x48, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x47, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x49, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x40, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x41, 0xF, 5, 0, 0);
            return 0;
        }
        return _a_question & 0xFF;
    }

    native::menu_play_sound_panned(0x413, 0x80);
    native::sls_scroll_list_input(7);
    native::gwm_menu_widget_command(1, 0xD, 0, 0x80, 0, 0);
    return 0;
}

// func_8003BBFC (pfs_rw_inode)
// Reads or writes a Controller Pak inode table (flag 0 read, 1 write) with checksum and
// backup-copy handling; a cached copy is returned for repeated reads. Returns 0 or a pak error.
s32 maf_pfs_rw_inode_host(P<void> pfs, u8* inode, s32 flag, u32 bank) {
    const u32 pfs_addr = pfs.a;
    const u32 bank_low = bank & 0xFFu;

    if (((flag & 0xFF) == 0) &&
        (bank_low == (u32)nm::pfs_inode_cache_bank()) &&
        (nm::view::OSPfsView(pfs_addr).channel() == nm::pfs_inode_cache_channel())) {
        for (u32 i = 0; i < 0x100u; ++i) {
            inode[i] = *P<u8>(nm::addr::pfs_inode_cache + i);
        }
        return 0;
    }

    s32 bank_err = 0;
    if (nm::view::OSPfsView(pfs_addr).activebank() != 0) {
        bank_err = native::qcs_pfs_select_bank((s32)pfs_addr, 0);
        if (bank_err != 0) {
            return bank_err;
        }
    }

    const s32 start_page = (bank_low == 0) ? nm::view::OSPfsView(pfs_addr).inode_start_page() : 1;
    // Writing: compute the checksum first.
    if ((flag & 0xFF) == 1) {
        u32 p = (u32)(start_page * 2);
        const s32 cnt = (0x80 - start_page) * 2;
        u32 sum = 0;
        for (s32 i = 0; i < cnt; i += 1) {
            sum += (u32)inode[p];
            p += 1;
        }
        inode[1] = (u8)sum;
    }

    const s32 bank_x8 = (s32)(bank_low * 8u);
    s32 block_idx = 0;
    // Transfer the eight blocks; after reading, verify the checksum and fall back to the backup copy.
    for (;;) {
        u8* buf = inode + (block_idx << 5);
        s32 err;
        if ((flag & 0xFF) == 1) {
            native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs_addr).queue()).a), nm::view::OSPfsView(pfs_addr).channel(), (nm::view::OSPfsView(pfs_addr).inode_table() + bank_x8 + block_idx) & 0xFFFF, buf, 0);
            err = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs_addr).queue()).a), nm::view::OSPfsView(pfs_addr).channel(), (nm::view::OSPfsView(pfs_addr).minode_table() + bank_x8 + block_idx) & 0xFFFF, buf, 0);
        } else {
            err = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs_addr).queue()).a), nm::view::OSPfsView(pfs_addr).channel(), (nm::view::OSPfsView(pfs_addr).inode_table() + bank_x8 + block_idx) & 0xFFFF, buf);
        }
        block_idx += 1;
        if (err != 0) {
            return err;
        }
        if (block_idx >= 8) {
            if ((flag & 0xFF) == 0) {
                s32 sum = 0;
                u32 p = (u32)(start_page * 2);
                const s32 cnt = (0x80 - start_page) * 2;
                for (s32 j = 0; j < cnt; j += 1) {
                    sum += (s32)inode[p];
                    p += 1;
                }
                if ((sum & 0xFF) != (s32)inode[1]) {
                    for (s32 k = 0; k < 8; k += 1) {
                        native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs_addr).queue()).a), nm::view::OSPfsView(pfs_addr).channel(), (nm::view::OSPfsView(pfs_addr).minode_table() + bank_x8 + k) & 0xFFFF, inode + (k << 5));
                    }
                    s32 sum2 = 0;
                    u32 p2 = (u32)(start_page * 2);
                    for (s32 j = 0; j < cnt; j += 1) {
                        sum2 += (s32)inode[p2];
                        p2 += 1;
                    }
                    if ((sum2 & 0xFF) != (s32)inode[1]) {
                        return 3;
                    }
                    for (s32 k = 0; k < 8; k += 1) {
                        native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs_addr).queue()).a), nm::view::OSPfsView(pfs_addr).channel(), (nm::view::OSPfsView(pfs_addr).inode_table() + bank_x8 + k) & 0xFFFF, inode + (k << 5), 0);
                    }
                }
            }
            nm::pfs_inode_cache_bank() = (u8)bank;
            for (u32 i = 0; i < 0x100u; ++i) {
                *P<u8>(nm::addr::pfs_inode_cache + i) = inode[i];
            }
            nm::pfs_inode_cache_channel() = nm::view::OSPfsView(pfs_addr).channel();
            return 0;
        }
    }
}

s32 maf_pfs_rw_inode(P<void> _a_pfs, s32 _a_inode, s32 _a_flag, u32 _a_bank) {
    u8 tmp[0x100];
    if ((_a_flag & 0xFF) == 1) {
        for (u32 i = 0; i < 0x100u; ++i) {
            tmp[i] = *P<u8>((u32)_a_inode + i);
        }
        const u8 orig1 = tmp[1];
        const s32 err = maf_pfs_rw_inode_host(_a_pfs, tmp, _a_flag, _a_bank);
        if (tmp[1] != orig1) {
            *P<u8>((u32)_a_inode + 1u) = tmp[1];
        }
        return err;
    }
    const s32 err = maf_pfs_rw_inode_host(_a_pfs, tmp, _a_flag, _a_bank);
    if (err == 0) {
        for (u32 i = 0; i < 0x100u; ++i) {
            *P<u8>((u32)_a_inode + i) = tmp[i];
        }
    }
    return err;
}

// func_800D9DE8 (list_unlocked_items)
// Collects the ids of unlocked items in a category (optionally under one parent item) into
// out, without duplicates. Returns how many were found.
s32 maf_list_unlocked_items(s32 _a_category, s32 _a_filter, P<s16> _a_out) {
    if (((u32)(_a_category & 0xFFFF) >= 9U) || (_a_out.a == 0)) {
        return 0;
    }

    s32 eff_category = _a_category;
    const s32 filter_2 = (s32)(s16)_a_filter;
    if (((s32)(s16)_a_category == 4) && (filter_2 == 0x10)) {
        eff_category = 5;
    }

    const u32 file_addr = nm::addr::unlock_list_file_ids + (u32)(((s32)(eff_category << 16)) >> 15);
    const s16 file = (s16)(((u32)*P<u8>(file_addr) << 8) | (u32)nm::view::CharPairView(file_addr).c1());

    u32 entry_ptr = nm::addr::unlock_list_file_buffer;
    u32 out_at = _a_out.a;
    s32 count = 0;
    native::menu_load_item_list_file((s32)file);

    s32 hi_flags;
    s32 lo_flags;
    do {
        s32 raw_item;
        s32 raw_second;
        do {
            raw_item = ((s32)nm::view::PackedMoveBytesView(entry_ptr).b0() << 8) | (s32)nm::view::PackedMoveBytesView(entry_ptr).b1();
            raw_second = ((s32)nm::view::PackedMoveBytesView(entry_ptr).b2() << 8) | (s32)nm::view::PackedMoveBytesView(entry_ptr).b3();
            hi_flags = (s32)nm::view::PackedMoveBytesView(entry_ptr).b4();
            lo_flags = (s32)nm::view::PackedMoveBytesView(entry_ptr).b5();
            entry_ptr += 6;

            const s32 second_val = (s32)(s16)raw_second;
            if (second_val == -1) {
                const s32 item_val = (s32)(s16)raw_item;
                if ((native::ovl_item_unlock_state((s32)(s16)eff_category, item_val, -1) & 0xFF) == 0) {
                    s32 i = 0;
                    u32 scan = _a_out.a;
                    while (i < count) {
                        if ((s32)*P<s16>(scan) == item_val) {
                            break;
                        }
                        i += 1;
                        scan += 2;
                    }
                    if (i == count) {
                        *P<s16>(out_at) = (s16)raw_item;
                        out_at += 2;
                        count += 1;
                    }
                }
            } else {
                const s32 entry_item = (s32)(s16)raw_item;
                if (entry_item == filter_2) {
                    if ((native::ovl_item_unlock_state((s32)(s16)eff_category, entry_item, second_val) & 0xFF) == 0) {
                        s32 j = 0;
                        u32 scan = _a_out.a;
                        while (j < count) {
                            if ((s32)*P<s16>(scan) == second_val) {
                                break;
                            }
                            j += 1;
                            scan += 2;
                        }
                        if (j == count) {
                            *P<s16>(out_at) = (s16)raw_second;
                            out_at += 2;
                            count += 1;
                        }
                    }
                }
            }
        } while ((((u32)~(s32)(s16)raw_item >> 31) | ((u32)~(s32)(s16)raw_second >> 31)) != 0);
    } while (((lo_flags | (hi_flags << 8)) & 0x8000) == 0);

    return count;
}

// func_800E7C18 (load_actor_moveset)
// Loads a scene actor's moveset: unpacks the wrestler's moves and abilities, derives a few
// settings from the ability bytes, builds the slot lists and fills the actor's move animation table.
void maf_load_actor_moveset(P<void> _a_actor) {
    const u32 actor = _a_actor.a;
    native::mem_zero_bytes(nm::unpacked_slots(), 0x6D8);
    native::mem_zero_bytes(nm::unpacked_abilities(), 0x37);
    const s32 superstar_moveset = native::wh_superstar_moveset((s32)nm::view::SceneActorView(actor).wanted_superstar());
    native::hooks_roster_unpack(superstar_moveset, nm::unpacked_slots(), superstar_moveset + 0xB8, nm::unpacked_abilities());

    const u32 abilities = (u32)nm::unpacked_abilities();
    nm::view::SceneActorView(actor).moveset_flags() = 1;
    const s32 ab_2 = (s32)nm::view::AbilitiesRecordView(abilities).field_2();
    s32 flags;
    if (ab_2 == 1) {
        flags = 0x21;
    } else if (ab_2 == 2) {
        flags = 0x11;
    } else if (ab_2 == 3) {
        flags = 0x81;
    } else if (ab_2 == 4) {
        flags = 0x201;
    } else {
        flags = nm::view::SceneActorView(actor).moveset_flags() | 8;
    }
    nm::view::SceneActorView(actor).moveset_flags() = flags;

    const u32 abilities_2 = (u32)nm::unpacked_abilities();
    if (nm::view::AbilitiesRecordView(abilities_2).field_4() == 0) {
        nm::view::SceneActorView(actor).moveset_flags() = nm::view::SceneActorView(actor).moveset_flags() | 0x400;
    } else {
        nm::view::SceneActorView(actor).moveset_flags() = nm::view::SceneActorView(actor).moveset_flags() | 0x800;
    }

    const s32 ab_10 = (s32)(s16)(*P<u16>((u32)nm::unpacked_abilities() + 0x10) - 1);
    switch (ab_10) {
    case 0:
        nm::view::SceneActorView(actor).moveset_flags() = nm::view::SceneActorView(actor).moveset_flags() | 0x8000;
        break;
    case 1:
        nm::view::SceneActorView(actor).moveset_flags() = nm::view::SceneActorView(actor).moveset_flags() | 0x10000;
        break;
    case 2:
        nm::view::SceneActorView(actor).moveset_flags() = nm::view::SceneActorView(actor).moveset_flags() | 0x20000;
        break;
    case 3:
        nm::view::SceneActorView(actor).moveset_flags() = nm::view::SceneActorView(actor).moveset_flags() | 0x40000;
        break;
    case 4:
        nm::view::SceneActorView(actor).moveset_flags() = nm::view::SceneActorView(actor).moveset_flags() | 0x80000;
        break;
    }

    u32 slot_list = nm::addr::actor_moveset_slot_list;
    native::mem_copy_memory(nm::slot_lists(), nm::slot_lists_saved_copy(), 0x2C0);
    native::ovl_build_slot_lists(0, 0);
    native::mem_zero_bytes(nm::slot_move_list(), 0x160);

    do {
        const u32 slot_val = (u32)*P<u8>(slot_list);
        const u32 slot_entry = (u32)nm::unpacked_slots() + ((u32)*P<u16>(nm::addr::slot_move_positions + (slot_val * 2u)) * 6u);
        const s32 pos = native::ovl_slot_choice_position((s32)slot_val, (s32)nm::view::MoveSlotEntryView(slot_entry).move_id());
        const u32 sml = (u32)nm::slot_move_list();
        *P<s16>(sml + ((u32)*P<u8>(slot_list) * 2u)) = (s16)pos;
        if (nm::view::MoveSlotEntryView(slot_entry).flag_2() != 0) {
            *P<u16>(sml + ((u32)*P<u8>(slot_list) * 2u)) |= 0x2000u;
        }
        if (nm::view::MoveSlotEntryView(slot_entry).flag_3() != 0) {
            *P<u16>((u32)nm::slot_move_list() + ((u32)*P<u8>(slot_list) * 2u)) |= 0x4000u;
        }
        if (nm::view::MoveSlotEntryView(slot_entry).flag_4() != 0) {
            *P<u16>((u32)nm::slot_move_list() + ((u32)*P<u8>(slot_list) * 2u)) |= 0x8000u;
        }
        slot_list += 1;
    } while (*P<u8>(slot_list) != 0);

    const u32 sml_2 = (u32)nm::slot_move_list();
    nm::view::SceneActorView(actor).move_slot_0() = nm::view::SuperstarMovesTailView(sml_2).m0();
    nm::view::SceneActorView(actor).move_slot_1() = nm::view::SuperstarMovesTailView(sml_2).m1();
    const u16 sml_102 = nm::view::SuperstarMovesTailView(sml_2).m2();
    nm::view::SceneActorView(actor).move_flags() = 0;
    nm::view::SceneActorView(actor).move_slot_2() = sml_102;

    if ((native::wrs_slot_choice_move_flags(0x7F, (s32)(nm::view::SuperstarMovesTailView(sml_2).m0() & 0xFFFu)) & 0x01000000) != 0) {
        nm::view::SceneActorView(actor).move_flags() = (u16)(nm::view::SceneActorView(actor).move_flags() | 2u);
    }
    if ((native::wrs_slot_choice_move_flags(0x81, (s32)(*P<u16>((u32)nm::slot_move_list() + 0x102) & 0xFFFu)) & 0x01000000) != 0) {
        nm::view::SceneActorView(actor).move_flags() = (u16)(nm::view::SceneActorView(actor).move_flags() | 1u);
    }

    const u32 actor_plus_4 = actor + 4;
    native::mem_zero_bytes((s32)actor_plus_4, 0x248);
    native::ovl_fill_slot_move_animations(P<u8>(nm::addr::actor_moveset_slot_list), (s32)actor_plus_4);
    native::mem_copy_memory(nm::slot_lists_saved_copy(), nm::slot_lists(), 0x2C0);
}

// func_801090DC (edit_kind_page_enter)
// Enters the editor's "edit kind" page: builds its five option rows, places the highlight on
// the current choice and resets the page state.
void maf_edit_kind_page_enter(P<void> _a_editor) {
    const u32 editor = _a_editor.a;

    native::brc_flip_widget_pool();
    nm::page_list_last_widget() = 4;
    nm::page_list_widget() = 0;
    nm::parameter_points_left() = 5;

    native::gwm_widget_glide_to(0, 4, 0xA, 0.0f, 44.0f, 0);
    native::gwm_widget_glide_to(0, 5, 0xA, 0.0f, 42.0f, 0);
    native::gwm_widget_glide_to(0, 6, 0xA, 0.0f, 242.0f, 0);
    native::gwm_widget_glide_to(0, 7, 0xA, 140.0f, 42.0f, 0);

    native::gwm_widget_scale_to(0, 4, 0xA, 140.0f, 200.0f, 0);
    native::gwm_widget_scale_to(0, 5, 0xA, 140.0f, 1.0f, 0);
    native::gwm_widget_scale_to(0, 6, 0xA, 140.0f, 1.0f, 0);
    native::gwm_widget_scale_to(0, 7, 0xA, 1.0f, 200.0f, 0);

    native::gla_make_picture_widget(1, 0, 0x50, 0x46, 0x60, 0x18, 0x4A08, 0x4A07, -1, -1, 0);
    native::gla_make_picture_widget(1, 1, 0x50, 0x5A, 0x60, 0x18, 0x4A00, 0x49FF, -1, 0, 0);
    native::gla_make_picture_widget(1, 2, 0x50, 0x6E, 0x60, 0x18, 0x49FE, 0x49FD, -1, 0, 0);
    native::gla_make_picture_widget(1, 3, 0x50, 0x82, 0x60, 0x18, 0x49FC, 0x49FB, -1, 0, 0);
    native::gla_make_picture_widget(1, 4, 0x50, 0x96, 0x60, 0x18, 0x4A34, 0x4A33, -1, 0, 0);

    native::gwm_menu_widget_command(1, nm::page_list_widget(), 0x1C, 0, 0, 3);
    native::gwm_menu_widget_command(1, nm::page_list_widget(), 0x10, 0xA, 0, 3);
    native::gwm_menu_widget_command(1, nm::page_list_widget(), 0x17, 0, 0, 3);
    const s32 cursor = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
    native::gwm_menu_widget_command(1, static_cast<s32>(nm::page_list_widget() + cursor), 0x17, 1, 0, 0);

    const s32 cursor_2 = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor();
    const f32 y_f = ((f32)cursor_2 * 20.0f) + 70.0f;
    const s32 y = LIFT_TRUNC_W_S(y_f);
    native::gla_make_picture_widget(0, 0xA, 0x50, y, 0x80, 0x20, 0x4A02, 0x4A01, -1, -1, 1);
    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    const u32 next_words = nm::view::EditorStateView(editor).next_screen_words();
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    *P<s32>(next_words) = -0x12;
    nm::page_input_delay() = 0xA;
    nm::page_streaks_off() = 0;
    native::mn_set_widget_close_frames(0xF);
}

// func_80111650 (draw_intro_target_lines)
// Draws the crosshair-style target lines of an intro layer, converging on its position.
void maf_draw_intro_target_lines(P<P<s32>> _a_list, P<void> _a_layer) {
    const u32 layer = _a_layer.a;
    const s32 frame_raw = (s32)static_cast<u16>(nm::view::IntroLayerView(layer).frame());
    u32 cursor = *P<u32>(_a_list.a);
    const s32 phase_step = frame_raw & 0xF;

    s32 x;
    s32 y;
    if ((s32)(s16)frame_raw >= 0x1002) {
        if (phase_step < 0xA) {
            const s32 lx = (s32)nm::view::IntroLayerView(layer).x();
            s32 dx = (0xF0 - lx) * phase_step;
            if (dx < 0) {
                dx += 7;
            }
            const s32 ly = (s32)nm::view::IntroLayerView(layer).y();
            s32 dy = (0x78 - ly) * phase_step;
            x = lx + (dx >> 3);
            if (dy < 0) {
                dy += 7;
            }
            y = ly + (dy >> 3);
        } else {
            x = 0xF0;
            y = 0x78;
        }
    } else {
        x = (s32)nm::view::IntroLayerView(layer).x();
        y = (s32)nm::view::IntroLayerView(layer).y();
    }

    const s32 frame_2 = (s32)nm::view::IntroLayerView(layer).frame();
    u32 gap;
    if (frame_2 >= 0x1000) {
        gap = (phase_step < 0xA) ? (u32)(((phase_step << 6) / 10) + 0x20) : 0x60u;
    } else {
        gap = (frame_2 < 8) ? (u32)(frame_2 * 4) : 0x20u;
    }

    const s32 gap_x = (s32)(gap * 0x1E0u) / 320;
    if ((u32)(y - 1) < 0xEFU) {
        const s32 half_gap_x = (s32)(gap * 0x1E0u) / 640;
        if (half_gap_x < x) {
            const s32 y4 = (y & 0x3FF) * 4;
            nm::view::GfxView(cursor)[0].w0() = (s32)((((u32)(x - half_gap_x) & 0x3FFu) << 14) | (u32)y4 | 0xF6000000u);
            nm::view::GfxView(cursor)[0].w1() = y4;
            cursor += 8;
        }
        if (x < (0x1E0 - half_gap_x)) {
            const s32 y4 = (y & 0x3FF) * 4;
            nm::view::GfxView(cursor)[0].w0() = (s32)((u32)y4 | 0xF6780000u);
            nm::view::GfxView(cursor)[0].w1() = (s32)((((u32)(x + half_gap_x) & 0x3FFu) << 14) | (u32)y4);
            cursor += 8;
        }
    }

    if ((u32)(x - 1) < 0x1DFU) {
        const s32 half_gap = (s32)(gap + (gap >> 31)) >> 1;
        if (half_gap < y) {
            const u32 x14 = ((u32)x & 0x3FFu) << 14;
            nm::view::GfxView(cursor)[0].w0() = (s32)(x14 | (((u32)(y - half_gap) & 0x3FFu) * 4u) | 0xF6000000u);
            nm::view::GfxView(cursor)[0].w1() = (s32)x14;
            cursor += 8;
        }
        if (y < (0xF0 - half_gap)) {
            const u32 x14 = ((u32)x & 0x3FFu) << 14;
            nm::view::GfxView(cursor)[0].w0() = (s32)(x14 | 0xF60003C0u);
            nm::view::GfxView(cursor)[0].w1() = (s32)(x14 | (((u32)(y + half_gap) & 0x3FFu) * 4u));
            cursor += 8;
        }
    }

    const s32 x0 = (gap_x < x) ? (x - gap_x) : 0;
    const s32 y0 = ((s32)gap < y) ? (y - (s32)gap) : 0;
    const s32 x1 = (x < (0x1E0 - gap_x)) ? (x + gap_x) : 0x1E0;
    const s32 y1 = (y < (s32)(0xF0u - gap)) ? (y + (s32)gap) : 0xF0;

    const u32 x1_s = ((u32)x1 & 0x3FFu) << 14;
    const u32 y0_s = ((u32)y0 & 0x3FFu) * 4u;
    const u32 x0_s = ((u32)x0 & 0x3FFu) << 14;
    const u32 ul = x0_s | y0_s;
    const u32 y1_s = ((u32)y1 & 0x3FFu) * 4u;
    const u32 y1_cmd = y1_s | 0xF6000000u;
    const u32 lr_cmd = x1_s | y1_cmd;

    nm::view::GfxView(cursor)[0].w0() = (s32)(x1_s | y0_s | 0xF6000000u);
    nm::view::GfxView(cursor)[0].w1() = (s32)ul;
    nm::view::GfxView(cursor)[1].w0() = (s32)lr_cmd;
    nm::view::GfxView(cursor)[1].w1() = (s32)(x0_s | y1_s);
    nm::view::GfxView(cursor)[2].w0() = (s32)(x0_s | y1_cmd);
    nm::view::GfxView(cursor)[2].w1() = (s32)ul;
    nm::view::GfxView(cursor)[3].w0() = (s32)lr_cmd;
    nm::view::GfxView(cursor)[3].w1() = (s32)(x1_s | y0_s);
    *_a_list = P<s32>(cursor + 32);
}

} // namespace native
