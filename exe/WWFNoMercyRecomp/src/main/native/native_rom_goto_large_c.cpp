// native_rom_goto_large_c.cpp -- Clean native C++ gameplay, combat, AI,
// dialog, and editor overrides (Batch 98C: 7 functions, prefix: glc2_).
// Contents: the grab target search, the Controller Pak / Transfer Pak / file dialog builder,
// the ground-grapple set-up state, the AI's ladder-climb plan, the placement slide used to line
// wrestlers up for moves, the AI's top-level plan chooser by location, and the entry routine
// of the edit-wrestler parts page.

#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_logic_rumble.h"
#include "native_caw.h"
#include "native_hiac.h"

extern "C" {
void rw_tl_call(uint8_t* rdram, recomp_context* ctx);

void func_800F1740(uint8_t* rdram, recomp_context* ctx); // ai_choose_in_ring
void func_800F2BBC(uint8_t* rdram, recomp_context* ctx); // ai_choose_in_ring_target_outside
void func_800F312C(uint8_t* rdram, recomp_context* ctx); // ai_choose_on_apron_target_outside
void func_800F356C(uint8_t* rdram, recomp_context* ctx); // ai_choose_on_apron_target_in_ring
void func_800F4164(uint8_t* rdram, recomp_context* ctx); // ai_choose_outside_target_in_ring
void func_800F473C(uint8_t* rdram, recomp_context* ctx); // ai_choose_both_on_apron
void func_800FB64C(uint8_t* rdram, recomp_context* ctx); // ai_choose_target_on_cage_wall
void func_800FBA08(uint8_t* rdram, recomp_context* ctx); // ai_choose_on_cage_wall_target_in_ring
void func_800FBBC0(uint8_t* rdram, recomp_context* ctx); // ai_choose_both_on_cage_wall
}

namespace native {

bool movex_chain_forces_feet(s32 slot);

namespace {

// Upper 16 bits of an address as a lui/addiu pair would load them.
inline constexpr u32 glc2_hi(u32 addr) {
    return (addr + 0x8000u) & 0xFFFF0000u;
}

// Register writers that store a value sign-extended to 64 bits, as the original code left it.
inline void glc2_out(gpr& reg, s32 v) { reg = (gpr)(int64_t)v; }
inline void glc2_out(gpr& reg, u32 v) { reg = (gpr)(int64_t)(s32)v; }
template <class T> inline void glc2_out(gpr& reg, P<T> v) { reg = (gpr)(int64_t)(s32)v.a; }
// Stores a float's raw bits into a 32-bit FPU register word.
inline void glc2_out_f32(uint32_t& bits, f32 v) { std::memcpy(&bits, &v, 4); }
// Stores a double's raw bits into an FPU register pair (low word, high word).
inline void glc2_out_f64(fpr& pair, f64 v) {
    u64 bits;
    std::memcpy(&bits, &v, 8);
    pair.u32l = (u32)bits;
    pair.u32h = (u32)(bits >> 32);
}

// Reads a big-endian 32-bit word from a possibly unaligned address.
inline u32 glc2_unaligned_load32(u32 a) {
    u32 shift = (a & 3u) * 8u;
    u32 first = nm::ref<u32>(a & ~3u);
    u32 last = nm::ref<u32>((a + 3u) & ~3u);
    return shift == 0 ? first : (first << shift) | (last >> (32u - shift));
}

// Writes a 32-bit word byte by byte so the address need not be aligned.
inline void glc2_unaligned_store32(u32 a, u32 v) {
    nm::ref<u8>(a) = (u8)(v >> 24);
    nm::ref<u8>(a + 1u) = (u8)(v >> 16);
    nm::ref<u8>(a + 2u) = (u8)(v >> 8);
    nm::ref<u8>(a + 3u) = (u8)v;
}

// Emulates the MIPS "load word left" merge of memory bytes into the upper part of reg.
inline u32 glc2_lwl(u32 reg, u32 a) {
    u32 shift = (a & 3u) * 8u;
    return (static_cast<u32>(nm::ref<u32>(a & ~3u)) << shift) | (reg & ((1u << shift) - 1u));
}

// Emulates the MIPS "load word right" merge of memory bytes into the lower part of reg.
inline u32 glc2_lwr(u32 reg, u32 a) {
    u32 shift = (3u - (a & 3u)) * 8u;
    return (static_cast<u32>(nm::ref<u32>(a & ~3u)) >> shift) | (reg & ~(0xFFFFFFFFu >> shift));
}

// Global variable addresses (verified against b98c_vars.txt)
constexpr u32 kAddrText1pControllerPakIsDamaged = nm::addr::rom_msg_pak_damaged;
constexpr u32 kAddrTextDecision2 = nm::addr::rom_label_decision;
constexpr u32 kAddrTextOverwriteThisSuperstar = nm::addr::rom_msg_overwrite_superstar;
constexpr u32 kAddrTextPctS = nm::addr::rom_fmt_string;
constexpr u32 kAddrTextRepairFailed = nm::addr::rom_msg_repair_failed;
} // namespace

// func_80126384 (find_grab_target)
// Finds who a grab attempt catches. Only valid inside the grab window of the animation.
// Walks the grabber's candidate list (closest first) and returns the first slot that passes
// the test selected by the grab flags, or -1 when nobody is in reach.
s32 glc2_find_grab_target(P<void> grabber) {
    s32 targets[32];
    nm::Vec3f pt_a{0.0f, 0.0f, 0.0f};
    nm::Vec3f pt_b{0.0f, 0.0f, 0.0f};
    nm::Vec3f reach_off{0.0f, 0.0f, 0.0f};
    nm::Vec3f probe_pos{0.0f, 0.0f, 0.0f};

    s32 anim_frame = (s32)nm::view::WrestlerView(grabber).anim_frame();
    if (anim_frame < (s32)nm::view::WrestlerView(grabber).window_start_frame() || anim_frame > (s32)nm::view::WrestlerView(grabber).window_end_frame()) {
        return -1;
    }

    native::teams_target_list_host(grabber.a, 0, 0u, targets, 32);
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    const s32 grabber_slot = static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(grabber).slot()));
    const bool hiac_on = native::hiac_is_active();
    s32 grab_flags = nm::view::WrestlerView(grabber).grab_flags();

    // Flag 8: anyone within a fixed distance and roughly in front of the grabber.
    if (grab_flags & 8) {
        if (targets[0] == -1) {
            return -1;
        }
        P<void> body_pos = grabber + 0x120;
        f64 max_dist = nm::f64_90_7();
        for (s32 idx = 0; idx < 32; ++idx) {
            s32 cand = targets[idx];
            if (cand == -1) {
                return -1;
            }
            if (cand < 0x64) {
                if (hiac_on && !native::hiac_same_plane(grabber_slot, cand)) continue;
                s32 target_pt = static_cast<s32>(wrestlers[cand].field_ptr<f32>(nm::field::Wrestler::body_x).a);
                if ((f64)native::math_distance_xz((s32)body_pos.a, target_pt) <= max_dist) {
                    s32 ang = native::math_angle_to((s32)body_pos.a, target_pt);
                    s32 diff = native::math_angle_difference(nm::view::WrestlerView(grabber).facing(), ang);
                    if (native::math_iabs(diff) < 0xE3) {
                        return cand;
                    }
                }
            }
        }
        return -1;
    }

    // Flag 0x40: a hit when one of the move's three body points overlaps the candidate's radius.
    if (grab_flags & 0x40) {
        if (targets[0] == -1) {
            return -1;
        }
        for (s32 idx = 0; idx < 32; ++idx) {
            s32 cand = targets[idx];
            if (cand == -1) {
                return -1;
            }
            if (cand < 0x64) {
                if (hiac_on && !native::hiac_same_plane(grabber_slot, cand)) continue;
                for (s32 i = 0; i < 3; ++i) {
                    f32 r_target = *P<f32>(nm::addr::body_part_radii_part_1 + (u32)(cand * 0x70));
                    s32 pt = (s32)*P<s8>(P<void>(static_cast<s32>(P<void>(nm::view::WrestlerView(grabber).move_record()).a) + i) + 0xD);
                    f32 r_self = *P<f32>(nm::addr::wrestler_body_part_radii + (u32)((nm::view::WrestlerView(grabber).slot() * 0x70) + (pt * 4)));
                    f32 dist = native::math_distance_xz((s32)(grabber + ((pt * 0xC) + 0x114)).a, static_cast<s32>(wrestlers[cand].field_ptr<f32>(nm::field::Wrestler::body_x).a));
                    if (dist <= (r_self + r_target)) {
                        return cand;
                    }
                }
            }
        }
        return -1;
    }

    // Default tests: prepare the two hand/grab points, then check each candidate in turn.
    {
        auto gv = nm::view::WrestlerView(grabber);
        pt_a.x = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_x_180()));
        pt_a.y = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_y_184()));
        pt_a.z = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_z_188()));
        pt_b.x = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_x()));
        pt_b.y = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_y()));
        pt_b.z = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_z()));
    }

    if (targets[0] == -1) {
        return -1;
    }

    auto check_two_points = [&](s32 cand, f32 max_dist) -> bool {
        const nm::Vec3f target_pt = native::math_read_vec3(wrestlers[cand].field_ptr<f32>(nm::field::Wrestler::body_x).a);
        if (native::math_distance_xz_native(pt_a, target_pt) <= max_dist) {
            return true;
        }
        return native::math_distance_xz_native(pt_b, target_pt) <= max_dist;
    };

    P<void> hand_pos = grabber + 0x180;
    P<void> body_pos = grabber + 0x120;
    f64 limit_y = nm::f64_320_2();

    for (s32 idx = 0; idx < 32; ++idx) {
        s32 cand = targets[idx];
        if (cand == -1) {
            return -1;
        }
        if (cand >= 0x64) {
            continue;
        }
        if (hiac_on && !native::hiac_same_plane(grabber_slot, cand)) {
            continue;
        }
        const auto cand_view = wrestlers[cand];

        // Grabber on the floor and candidate's area bits within 0x3C1: only a 45-unit reach with the alternate
        // grab points counts (never when the candidate has area bit 8).
        if (nm::view::WrestlerView(grabber).area_bits() & 4) {
            s32 w_area = static_cast<s32>(cand_view.area_bits());
            if (w_area & 0x3C1) {
                if (!(w_area & 8)) {
                    auto gv = nm::view::WrestlerView(grabber);
                    pt_a.x = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_x()));
                    pt_a.y = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_y()));
                    pt_a.z = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_z()));
                    pt_b.x = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_1f8()));
                    pt_b.y = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_1fc()));
                    pt_b.z = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_200()));
                    if (check_two_points(cand, 45.0f)) {
                        return cand;
                    }
                }
                continue;
            }
        }

        if ((cand_view.area_bits() & 8u) != 0u && cand_view.rung() >= 4) {
            continue;
        }

        // Flag 0x20: test the grab point and the target point within 35 units.
        if (nm::view::WrestlerView(grabber).grab_flags() & 0x20) {
            auto gv = nm::view::WrestlerView(grabber);
            pt_a.x = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_x()));
            pt_a.y = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_y()));
            pt_a.z = __builtin_bit_cast(f32, static_cast<s32>(gv.grab_point_z()));
            pt_b.x = __builtin_bit_cast(f32, static_cast<s32>(gv.target_x_1ec()));
            pt_b.y = __builtin_bit_cast(f32, static_cast<s32>(gv.target_y_1f0()));
            pt_b.z = __builtin_bit_cast(f32, static_cast<s32>(gv.target_z_1f4()));
            if (check_two_points(cand, 35.0f)) {
                return cand;
            }
            continue;
        }

        // Otherwise probe a point ahead of the body by the reach minus half the hand span, against
        // the candidate's body part 3 and then part 1 (with a height limit for a candidate on a cage wall).
        f32 span_hand = native::math_distance_xz((s32)(grabber + 0x1E0).a, (s32)hand_pos.a);
        f32 half_span = (f32)((f64)span_hand * nm::ref<f64>(nm::addr::row_effect_alt_colours_kind_4_up));
        f32 reach = native::math_distance_xz((s32)hand_pos.a, (s32)body_pos.a);
        reach_off = {0.0f, 0.0f, reach - half_span};
        const nm::Vec3f body_vec = native::math_read_vec3(body_pos.a);
        native::math_rotate_offset_xz_native(&body_vec, reach_off, nm::view::WrestlerView(grabber).facing(), probe_pos);
        probe_pos.y = __builtin_bit_cast(f32, static_cast<s32>(nm::view::WrestlerView(grabber).grab_y_184()));

        f32 dist3 = native::math_distance_xz_native(probe_pos, native::math_read_vec3(cand_view.field_ptr<f32>(nm::field::Wrestler::body_quad_x + 0x24).a));
        bool reject3 = !(dist3 <= (*P<f32>(nm::addr::body_part_radii_part_3 + (u32)(cand * 0x70)) + half_span)) ||
            (((nm::view::WrestlerView(grabber).area_bits() & 1) != 0) &&
             ((cand_view.area_bits() & 0x400u) != 0u) &&
             !(static_cast<f64>(cand_view.y()) < limit_y));
        if (!reject3) {
            return cand;
        }

        f32 dist4 = native::math_distance_xz_native(probe_pos, native::math_read_vec3(cand_view.field_ptr<f32>(nm::field::Wrestler::body_x).a));
        if ((f64)dist4 <= (((f64)*P<f32>(nm::addr::body_part_radii_part_1 + (u32)(cand * 0x70)) * nm::f64_0p8_6()) + (f64)half_span)) {
            if (nm::view::WrestlerView(grabber).area_bits() & 1) {
                if ((cand_view.area_bits() & 0x400u) == 0u) {
                    return cand;
                }
                if (static_cast<f64>(cand_view.y()) < limit_y) {
                    return cand;
                }
                continue;
            }
            return cand;
        }
    }
    return -1;
}

// func_80136C7C (show_page_dialog)
// Opens or closes the modal page dialog. message -1 fades the dialog widgets out; message 0
// or an already open dialog does nothing. Otherwise the text lines for (kind, message) are
// created, the dialog kind (line count, OK or Yes/No buttons) is recorded and the panel is built.
void glc2_show_page_dialog(s32 message, s32 kind) {
    auto make_line = [&](s32 widget_id, s32 y, u32 text_addr) {
        native::gwm_make_text_widget(0, widget_id, 0xA0, y, 0xA, 0xA, (s32)text_addr, 5, -1, -1);
    };

    // Close request: fade out the panel, its text lines and whichever buttons it had.
    if (message == -1) {
        nm::page_dialog_up() = 0u;
        native::gwm_menu_widget_command(0, 0x3F, 0xF, 5, 0, 0);
        s32 low4 = (s32)nm::dialog_kind() & 0xF;
        if (low4 > 0) {
            s32 i = 0;
            s32 again;
            do {
                native::gwm_menu_widget_command(0, i + 0x40, 0xF, 5, 0, 0);
                i += 1;
                again = (i < ((s32)nm::dialog_kind() & 0xF)) ? 1 : 0;
            } while (again != 0);
        }
        s32 bit4 = (s32)nm::dialog_kind() & 0x10;
        if (bit4 != 0) {
            native::gwm_menu_widget_command(0, 0x46, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x48, 0xF, 5, 0, 0);
        }
        s32 bit5 = (s32)nm::dialog_kind() & 0x20;
        if (bit5 != 0) {
            native::gwm_menu_widget_command(0, 0x46, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x47, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x48, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x49, 0xF, 5, 0, 0);
        }
        return;
    }

    if (message == 0) {
        return;
    }

    if ((s32)nm::page_dialog_up() != 0) {
        return;
    }

    nm::page_dialog_up() = 1u;
    native::misc_wait_for_graphics_thread();
    nm::page_dialog_pak_fix_question() = 0;

    s32 kind_low = kind & 0xFF;

    // Kind 0: Controller Pak messages.
    if (kind_low == 0) {
        u32 msg_m1 = (u32)(message - 1);
        s32 msg_m1_x4 = (s32)(msg_m1 * 4u);
        if (msg_m1 >= 0x40u) {
            nm::page_dialog_up() = 0u;
            return;
        }
        switch (message) {
        case 0x1:
            make_line(0x40, 0x6E, nm::addr::text_no_controller_pak_detected);
            nm::dialog_kind() = 0x11u;
            nm::page_dialog_message() = message;
            break;
        case 0x5:
            make_line(0x40, 0x5A, nm::addr::text_controller_pak_detected);
            make_line(0x40, 0x5A, nm::addr::text_no_no_mercy_note_found);
            make_line(0x41, 0x64, nm::addr::text_no_mercy_requires35_pages);
            make_line(0x42, 0x6E, nm::addr::text_and1_note_to_save);
            make_line(0x43, 0x78, nm::addr::text_do_you_wish_to_create);
            make_line(0x44, 0x82, nm::addr::text_a_new_note_now);
            nm::page_dialog_pak_fix_question() = 1;
            nm::dialog_kind() = 0x25u;
            nm::page_dialog_message() = message;
            break;
        case 0xB:
            make_line(0x40, 0x55, nm::addr::text_controller_pak_is);
            make_line(0x41, 0x5F, nm::addr::text_physically_damaged_or);
            make_line(0x42, 0x69, nm::addr::text_an_unsupported_device);
            make_line(0x43, 0x73, nm::addr::text_is_attached);
            make_line(0x44, 0x7D, nm::addr::text_would_you_like_to_repair);
            make_line(0x45, 0x87, nm::addr::text_data_may_be_lost);
            nm::dialog_kind() = 0x26u;
            nm::page_dialog_pak_fix_question() = 1;
            nm::page_dialog_message() = message;
            break;
        case 0x7:
            make_line(0x40, 0x5F, nm::addr::text_not_enough_pages_on_the);
            make_line(0x41, 0x69, nm::addr::text_controller_pak_to_save);
            make_line(0x42, 0x73, nm::addr::text_no_mercy_requires35_pages);
            make_line(0x43, 0x7D, nm::addr::text_and1_note_to_save);
            nm::dialog_kind() = 0x14u;
            nm::page_dialog_message() = message;
            break;
        case 0x8:
            make_line(0x40, 0x5F, nm::addr::text_controller_pak_is_full);
            make_line(0x41, 0x69, nm::addr::text_game_cannot_be_saved);
            make_line(0x42, 0x73, nm::addr::text_no_mercy_requires35_pages);
            make_line(0x43, 0x7D, nm::addr::text_and1_note_to_save);
            nm::dialog_kind() = 0x14u;
            nm::page_dialog_message() = message;
            break;
        case 0xA:
            make_line(0x40, 0x64, nm::addr::text_controller_pak_is_corrupt);
            make_line(0x41, 0x6E, nm::addr::text_would_you_like_to_repair);
            make_line(0x42, 0x78, nm::addr::text_data_may_be_lost);
            nm::page_dialog_pak_fix_question() = 1;
            nm::dialog_kind() = 0x23u;
            nm::page_dialog_message() = message;
            break;
        case 0x40:
            make_line(0x40, 0x5F, nm::addr::text_rumble_pak_detected);
            make_line(0x41, 0x69, nm::addr::text_game_cannot_be_saved);
            make_line(0x42, 0x73, nm::addr::text_please_insert_a_controller_pak);
            make_line(0x43, 0x7D, nm::addr::text_to_save);
            nm::dialog_kind() = 0x14u;
            nm::page_dialog_message() = message;
            break;
        default:
            nm::page_dialog_up() = 0u;
            return;
        }
    // Kind 1: Transfer Pak / Game Boy cartridge messages, chosen with the transfer pak result.
    } else if (kind_low == 1) {
        s32 tpak = native::util_transfer_pak_result();
        u32 msg_m1 = (u32)(message - 1);
        s32 msg_m1_x4 = (s32)(msg_m1 * 4u);
        if (msg_m1 >= 0x10u) {
            nm::page_dialog_up() = 0u;
            return;
        }

        auto finish_tpak = [&](u8 dkind) {
            nm::dialog_kind() = dkind;
            nm::page_dialog_message() = tpak;
        };
        auto show_insert_tpak = [&]() {
            make_line(0x40, 0x69, nm::addr::text_please_insert_the_transfer_pak);
            make_line(0x41, 0x73, nm::addr::text_into_the_controller);
            finish_tpak(0x12u);
        };

        switch (message) {
        case 8: {
            u32 res_m1 = (u32)(tpak - 1);
            s32 res_m1_x4 = (s32)(res_m1 * 4u);
            if (res_m1 >= 0xDu) {
                nm::page_dialog_up() = 0u;
                return;
            }
            switch (tpak) {
            case 11:
                make_line(0x40, 0x5A, nm::addr::text_there_is_something_other_than);
                make_line(0x41, 0x64, nm::addr::text_the_transfer_pak_inserted);
                make_line(0x42, 0x6E, nm::addr::text_into_the_controller);
                make_line(0x43, 0x78, nm::addr::text_please_insert_the_transfer_pak);
                make_line(0x44, 0x82, nm::addr::text_into_the_controller);
                finish_tpak(0x15u);
                break;
            case 4:
                make_line(0x40, 0x5F, nm::addr::text_the_transfer_pak_in_not);
                make_line(0x41, 0x69, nm::addr::text_inserted_properly);
                make_line(0x42, 0x73, nm::addr::text_please_re_insert_the);
                make_line(0x43, 0x7D, nm::addr::text_transfer_pak);
                finish_tpak(0x14u);
                break;
            case 12:
                make_line(0x40, 0x5F, nm::addr::text_the_gameboy_cartridge_was);
                make_line(0x41, 0x69, nm::addr::text_removed_during_access);
                make_line(0x42, 0x73, nm::addr::text_please_re_insert_the_cartridge);
                make_line(0x43, 0x7D, nm::addr::text_and_try_again);
                finish_tpak(0x14u);
                break;
            case 13:
                make_line(0x40, 0x64, nm::addr::text_the_gameboy_cartridge_was);
                make_line(0x41, 0x6E, nm::addr::text_inserted_again);
                make_line(0x42, 0x78, nm::addr::text_accessing_again);
                finish_tpak(0x13u);
                break;
            case 1:
                show_insert_tpak();
                break;
            default:
                nm::page_dialog_up() = 0u;
                return;
            }
            break;
        }
        case 1:
        case 2:
            if (tpak == 4) {
                make_line(0x40, 0x5A, nm::addr::text_the_connection_of_the_gameboy);
                make_line(0x41, 0x64, nm::addr::text_cartridge_is_abnormal);
                make_line(0x42, 0x6E, nm::addr::text_please_insert_the_gameboy);
                make_line(0x43, 0x78, nm::addr::text_version_of_no_mercy_gbc);
                make_line(0x43, 0x82, nm::addr::text_into_the_transfer_pak);
                finish_tpak(0x15u);
            } else if (tpak < 5) {
                if (tpak != 1) {
                    nm::page_dialog_up() = 0u;
                    return;
                }
                show_insert_tpak();
            } else if (tpak == 0xB) {
                make_line(0x40, 0x64, nm::addr::text_there_is_something_other_than);
                make_line(0x42, 0x6E, nm::addr::text_the_transfer_pak_inserted);
                make_line(0x41, 0x78, nm::addr::text_into_the_controller);
                finish_tpak(0x13u);
            } else {
                if (tpak != 0xC) {
                    nm::page_dialog_up() = 0u;
                    return;
                }
                make_line(0x40, 0x64, nm::addr::text_please_insert_the_gameboy);
                make_line(0x41, 0x6E, nm::addr::text_versionof_no_mercy_gbc);
                make_line(0x42, 0x78, nm::addr::text_into_the_transfer_pak);
                finish_tpak(0x13u);
            }
            break;
        case 4:
            make_line(0x40, 0x55, nm::addr::text_the_gameboy_version_of);
            make_line(0x41, 0x5F, nm::addr::text_no_mercy_gbc_is_not_plugged);
            make_line(0x42, 0x69, nm::addr::text_into_the_transfer_pak);
            make_line(0x43, 0x73, nm::addr::text_please_insert_the_gameboy);
            make_line(0x44, 0x7D, nm::addr::text_version_of_no_mercy_gbc);
            make_line(0x45, 0x87, nm::addr::text_into_the_transfer_pak);
            nm::dialog_kind() = 0x16u;
            nm::page_dialog_message() = message;
            break;
        case 16:
            make_line(0x40, 0x5F, nm::addr::text_due_to_possibility_of_the);
            make_line(0x41, 0x69, nm::addr::text_controller_transfer_pak_being);
            make_line(0x42, 0x73, nm::addr::text_disconnected_during_access);
            make_line(0x43, 0x7D, nm::addr::text_accessing_again2);
            nm::dialog_kind() = 0x14u;
            nm::page_dialog_message() = message;
            break;
        default:
            nm::page_dialog_up() = 0u;
            return;
        }
    // Kind 2: file and edit-wrestler messages (delete, overwrite, repair failed, in use).
    } else if (kind_low == 2) {
        u32 msg_m1 = (u32)(message - 1);
        s32 msg_m1_x4 = (s32)(msg_m1 * 4u);
        if (msg_m1 >= 8u) {
            nm::page_dialog_up() = 0u;
            return;
        }
        switch (message) {
        case 1:
            make_line(0x40, 0x69, nm::addr::text_are_you_sure);
            make_line(0x41, 0x73, nm::addr::text_you_want_to_delete_the_file);
            nm::dialog_kind() = 0x22u;
            break;
        case 2:
            make_line(0x40, 0x55, nm::addr::text_controller_pak_is);
            make_line(0x41, 0x5F, nm::addr::text_physically_damaged_or);
            make_line(0x42, 0x69, nm::addr::text_an_unsupported_device);
            make_line(0x43, 0x73, nm::addr::text_is_attached);
            make_line(0x44, 0x7D, nm::addr::text_would_you_like_to_repair);
            make_line(0x45, 0x87, nm::addr::text_data_may_be_lost);
            nm::dialog_kind() = 0x26u;
            break;
        case 3:
            make_line(0x40, 0x55, nm::addr::text_this_superstar_is_being_used);
            make_line(0x41, 0x5F, nm::addr::text_in_a_championship_mode);
            make_line(0x42, 0x69, nm::addr::text_so_it_can_not_be_overwrote);
            make_line(0x43, 0x73, nm::addr::text_if_you_want_to_overwrite_it);
            make_line(0x44, 0x7D, nm::addr::text_please_finish_your_gbc_course);
            make_line(0x45, 0x87, nm::addr::text_or_start_another_cource);
            nm::dialog_kind() = 0x16u;
            break;
        case 4:
            make_line(0x40, 0x64, kAddrTextRepairFailed);
            make_line(0x41, 0x6E, kAddrText1pControllerPakIsDamaged);
            make_line(0x42, 0x78, nm::addr::text_game_cannot_be_saved);
            nm::dialog_kind() = 0x13u;
            break;
        case 5:
            make_line(0x40, 0x69, nm::addr::text_do_you_want_to_overwrite);
            make_line(0x41, 0x73, nm::addr::text_the_existing_file);
            nm::dialog_kind() = 0x22u;
            break;
        case 6:
            make_line(0x40, 0x6E, nm::addr::walk_step_thresholds_1);
            nm::dialog_kind() = 0x11u;
            break;
        case 7:
            make_line(0x40, 0x55, nm::addr::dialog_gbc_plugged_first_line);
            make_line(0x41, 0x5F, nm::addr::text_no_mercy_gbc_is_plugged);
            make_line(0x42, 0x69, nm::addr::text_into_the_transfer_pak);
            nm::dialog_kind() = 0x13u;
            break;
        case 8:
            make_line(0x40, 0x6E, kAddrTextOverwriteThisSuperstar);
            nm::dialog_kind() = 0x21u;
            break;
        }
        s32 neg_msg = -message;
        nm::page_dialog_message() = neg_msg;
    } else {
    }

    // Build the panel and slide the text lines in.
    native::gla_make_panel_widget(0, 0x3F, 0xA0, 0x78, 0xC8, 0x64, -1, -1, 0);
    native::gwm_menu_widget_command(0, 0x3F, 0xA, -0x1388, 0, 0);
    native::gwm_menu_widget_command(0, 0x3F, 0x11, 3, 0, 0);

    s32 low4 = (s32)nm::dialog_kind() & 0xF;
    if (low4 > 0) {
        s32 j = 0;
        s32 again;
        do {
            s32 wid = j + 0x40;
            native::gwm_menu_widget_command(0, wid, 0x11, 3, 0, 0);
            native::gwm_menu_widget_command(0, wid, 0xA, -0x2710, 0, 0);
            j += 1;
            again = (j < ((s32)nm::dialog_kind() & 0xF)) ? 1 : 0;
        } while (again != 0);
    }

    // Dialogs with an OK button.
    if (((s32)nm::dialog_kind() & 0x10) != 0) {
        native::gwm_make_text_widget(0, 0x46, 0xA0, 0x98, 0xE, 0xC, (s32)nm::addr::text_ok, 5, -1, -1);
        native::gla_make_picture_widget(0, 0x48, 0xA0, 0x98, 0x40, 0x10, 0x4A24, 0x4A23, -1, -1, 0);
        native::gwm_menu_widget_command(0, 0x46, 0xA, -0x1B58, 0, 0);
        native::gwm_menu_widget_command(0, 0x48, 0xA, -0x1770, 0, 0);
        native::gwm_menu_widget_command(0, 0x46, 0x11, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x48, 0x11, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x48, 0x24, 1, 0, 0);
    }

    // Dialogs with Yes/No buttons; the choice starts on the second button.
    s32 bit5 = (s32)nm::dialog_kind() & 0x20;
    if (bit5 != 0) {
        native::gwm_make_text_widget(0, 0x46, 0x78, 0x98, 0xE, 0xC, (s32)nm::addr::text_yes_2, 5, -1, -1);
        native::gla_make_picture_widget(0, 0x48, 0x78, 0x98, 0x40, 0x10, 0x4A24, 0x4A23, -1, -1, 0);
        native::gwm_menu_widget_command(0, 0x46, 0xA, -0x1B58, 0, 0);
        native::gwm_menu_widget_command(0, 0x48, 0xA, -0x1770, 0, 0);
        native::gwm_menu_widget_command(0, 0x46, 0x11, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x48, 0x11, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x47, 0x11, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x49, 0x11, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x48, 0x24, 0, 0, 0);
        native::gwm_menu_widget_command(0, 0x49, 0x24, 1, 0, 0);
        nm::ref<s8>(nm::addr::page_dialog_choice) = 1;
    }
}

// func_80136240 (wrestler_state_70_ground_grapple_set_up)
// State 70: the attacker sets up a grapple on a grounded opponent. A nine-phase sequence:
// start the approach, work out where to stand, walk and turn there, take hold (or drag),
// pick and play the ground move, and tidy up when the animations end.
void glc2_wrestler_state_70_ground_grapple_set_up(P<void> step) {
    nm::Vec3f approach_off{0.0f, 0.0f, 0.0f};
    nm::Vec3f target_spot{0.0f, 0.0f, 0.0f};
    nm::Vec3f target_body{0.0f, 0.0f, 0.0f};

    auto advance_phase = [&]() {
        P<void> h = nm::view::StepContextView(step).his_record();
        u32 next = static_cast<u32>(nm::view::WrestlerView(h).phase()) + 1u;
        nm::view::WrestlerView(h).phase() = next;
    };

    auto start_anim_and_advance = [&](s32 w_addr, s32 anim, s32 mode) {
        native::ama_start_animation(P<void>((u32)w_addr), anim, mode);
        advance_phase();
    };

    P<void> his_rec = nm::view::StepContextView(step).his_record();
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_rec).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 9u) {
        return;
    }

    switch (phase) {
    // Phase 0: start the approach animation.
    case 0: {
        s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 bit3 = (s32)nm::view::WrestlerView(w).flags_8a() & 8;
        s32 anim = 0x2F8D;
        if (bit3 == 0) {
            nm::view::WrestlerView(w).flags_80() = (u16)(nm::view::WrestlerView(w).flags_80() | 1);
            s32 h2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 new_8a = (s32)nm::view::WrestlerView(h2).flags_8a() | 0x100;
            nm::view::WrestlerView(h2).flags_8a() = (u16)new_8a;
            anim = native::cfg_pick_movement_file((s32)step.a, 0, 0);
            w = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        start_anim_and_advance(w, anim, 3);
        break;
    }
    // Phase 1: choose the spot beside the target (head or feet, by relative angle) and begin walking to it.
    case 1: {
        s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        if (nm::view::WrestlerView(tgt).flags_8a() & 1) {
            P<void> h4 = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(h4).grapple_flags() = (u8)(nm::view::WrestlerView(h4).grapple_flags() | 2);
        }
        s32 tgt2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 bit4 = (s32)nm::view::WrestlerView(tgt2).flags_80() & 0x10;
        if (bit4 != 0) {
            nm::BodyExtent extent{};
            native::gwm_wrestler_body_extent_native(P<void>(tgt2), extent);
            target_body = extent.center;
        } else {
            const auto tgt2_v = nm::view::WrestlerView(tgt2);
            target_body = {tgt2_v.body_x(), tgt2_v.body_y(), tgt2_v.body_z()};
        }
        const u32 his_body_addr = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0x120u;
        const nm::Vec3f his_body{
            nm::view::Vec3fView(his_body_addr).x(),
            nm::view::Vec3fView(his_body_addr).y(),
            nm::view::Vec3fView(his_body_addr).z(),
        };
        s32 ang = native::math_angle_to_native(his_body, target_body);
        s32 diff = native::math_angle_difference(nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing(), ang);
        s32 mag = native::math_iabs(diff);

        bool set_bit0 = false;
        const s32 his_slot = static_cast<s32>(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slot());
        if (native::movex_chain_forces_feet(his_slot)) {
            // Chained lower-body special (Sting Scorpion Death Lock / Bret Hart Sharpshooter /
            // Chris Jericho Walls of Jericho / Dean Malenko Texas Cloverleaf):
            // In ground_grapple_moves (0x8014DC90), bit 0 == 0 is FEET/LOWER BODY (approach_off.z = +150,
            // slots 240/157), while bit 0 == 1 is HEAD/UPPER BODY (approach_off.z = -130, slots 236/155).
            P<void> h5 = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(h5).grapple_flags() = (u8)(nm::view::WrestlerView(h5).grapple_flags() & ~1u);
            set_bit0 = false;
        } else if (nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).flags_8a() & 1) {
            s32 below_1025 = (mag < 0x401) ? 1 : 0;
            set_bit0 = (below_1025 == 0);
        } else {
            set_bit0 = (mag < 0x400);
        }
        if (set_bit0) {
            P<void> h5 = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(h5).grapple_flags() = (u8)(nm::view::WrestlerView(h5).grapple_flags() | 1);
        }

        approach_off.x = 0.0f;
        approach_off.y = 0.0f;
        P<void> h6 = nm::view::StepContextView(step).his_record();
        s32 gf3 = (s32)nm::view::WrestlerView(h6).grapple_flags();
        if (gf3 & 1) {
            bool far_case = (gf3 & 0x20) != 0;
            P<void> t19 = 0;
            if (!far_case) {
                t19 = nm::view::StepContextView(step).target_record();
                u32 h80 = (u32)nm::view::WrestlerView(t19).flags_80();
                s32 b4 = (s32)(h80 & 0x10u);
                far_case = (b4 == 0);
            }
            if (far_case) {
                approach_off.z = -130.0f;
            } else {
                approach_off.z = (nm::view::WrestlerView(t19).flags_8a() & 1) ? -130.0f : -80.0f;
            }
        } else {
            bool far_case = (gf3 & 0x20) != 0;
            P<void> t20 = 0;
            if (!far_case) {
                t20 = nm::view::StepContextView(step).target_record();
                u32 h80 = (u32)nm::view::WrestlerView(t20).flags_80();
                s32 b4 = (s32)(h80 & 0x10u);
                far_case = (b4 == 0);
            }
            if (far_case) {
                approach_off.z = 150.0f;
            } else {
                approach_off.z = (nm::view::WrestlerView(t20).flags_8a() & 1) ? 110.0f : 140.0f;
            }
        }

        s32 t8a_bit0 = (s32)nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).flags_8a() & 1;
        if (t8a_bit0 != 0) {
            approach_off.z = -approach_off.z;
        }

        s32 tgt4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 tgt_facing = nm::view::WrestlerView(tgt4).facing();
        const nm::Vec3f tgt_origin{
            nm::view::Vec3fView(static_cast<u32>(tgt4) + 0xFCu).x(),
            nm::view::Vec3fView(static_cast<u32>(tgt4) + 0xFCu).y(),
            nm::view::Vec3fView(static_cast<u32>(tgt4) + 0xFCu).z(),
        };
        native::math_rotate_offset_xz_native(&tgt_origin, approach_off, tgt_facing, target_spot);

        s32 h7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        target_spot.y = nm::view::WrestlerView(h7).y();
        native::maf_walk_toward_spot_vec(step, target_spot, 0);

        P<void> h8 = nm::view::StepContextView(step).his_record();
        nm::view::WrestlerView(h8).phase() = static_cast<u32>(nm::view::WrestlerView(h8).phase()) + 1u;
        [[fallthrough]];
    }
    // Phase 2: keep walking and turning; when both are done move on.
    case 2: {
        P<void> h9 = nm::view::StepContextView(step).his_record();
        nm::view::WrestlerView(h9).flags_80() = (u16)(nm::view::WrestlerView(h9).flags_80() | 1);
        P<void> h10 = nm::view::StepContextView(step).his_record();
        s32 f8a = (s32)nm::view::WrestlerView(h10).flags_8a();
        if ((f8a & 8) == 0) {
            nm::view::WrestlerView(h10).flags_8a() = (u16)(f8a | 0x100);
        }
        s32 h11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 h12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 pts3 = h11 + 0x264;
        native::misc_push_out_of_walls_with_points(h12, tgt5, 0x40800000, pts3, 0xFFFFE);

        s32 walk_res = native::maf_walk_toward_spot((s32)step.a, 0, 1);

        s32 h13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 travel_ang = nm::view::WrestlerView(h13).travel_angle();
        s32 turn_res = native::pmc_turn_toward(h13, travel_ang, 0x155, 0x200);

        if ((walk_res + turn_res) == 2) {
            s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 bit3 = (s32)nm::view::WrestlerView(w).flags_8a() & 8;
            if (bit3 == 0) {
                start_anim_and_advance(w, 0x2F88, 2);
            } else {
                advance_phase();
            }
        }
        break;
    }
    // Phase 3: once the animation is over, either start a drag or switch both wrestlers into the hold.
    case 3: {
        s32 h14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 left = (s32)nm::view::WrestlerView(h14).anim_frames_left();
        bool ready = (left <= 0);
        if (!ready) {
            u32 h8a = (u32)nm::view::WrestlerView(h14).flags_8a();
            s32 b3 = (s32)(h8a & 8u);
            ready = (b3 != 0);
        }
        if (ready) {
            s32 gf_b5 = (s32)nm::view::WrestlerView(h14).grapple_flags() & 0x20;
            if (gf_b5 != 0) {
                s32 ctrl_b1 = (s32)nm::view::StepContextView(step).controls_held() & 2;
                bool can_drag = false;
                if (ctrl_b1 != 0) {
                    u32 ab = (u32)nm::view::WrestlerView(h14).area_bits();
                    s32 ab_m = (s32)(ab & 5u);
                    can_drag = (ab_m != 0);
                }
                if (can_drag) {
                    s32 tgt6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    const nm::Vec3f tgt6_pos{
                        nm::view::Vec3fView(static_cast<u32>(tgt6) + 0xFCu).x(),
                        nm::view::Vec3fView(static_cast<u32>(tgt6) + 0xFCu).y(),
                        nm::view::Vec3fView(static_cast<u32>(tgt6) + 0xFCu).z(),
                    };
                    const nm::Vec3f h14_pos{
                        nm::view::Vec3fView(static_cast<u32>(h14) + 0xFCu).x(),
                        nm::view::Vec3fView(static_cast<u32>(h14) + 0xFCu).y(),
                        nm::view::Vec3fView(static_cast<u32>(h14) + 0xFCu).z(),
                    };
                    f32 meas[9];
                    native::math_measure_between_points_native(tgt6_pos, h14_pos, meas);

                    s32 slot1 = nm::view::StepContextView(step).slot();
                    *P<s32>(nm::addr::ground_grapple_offset_records + (u32)(slot1 * 0x18)) = 0;

                    s32 off2 = nm::view::StepContextView(step).slot() * 0x18;
                    *P<s32>(nm::addr::ground_grapple_offset_y + (u32)off2) = 0;

                    s32 off3 = nm::view::StepContextView(step).slot() * 0x18;
                    *P<f32>(nm::addr::ground_grapple_offset_z + (u32)off3) = meas[4];

                    s32 off4 = nm::view::StepContextView(step).slot() * 0x18;
                    *P<s32>(nm::addr::ground_grapple_turn_angle + (u32)off4) = LIFT_TRUNC_W_S(meas[7]);

                    native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 6);
                } else {
                    s32 h15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    s32 tgt7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    native::wh_change_pair_states(h15, 0x36, tgt7, 0x37);
                    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 3;
                    nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).phase() = 1;
                }
            } else {
                native::eng_set_phase(h14, -1);
            }
        }
        break;
    }
    // Phase 4: pick the ground grapple move and start its animation.
    case 4: {
        s32 h17 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::misc_push_out_of_walls_carrying_until_frame(h17, tgt9, 0, 0x40800000, 0, 0xFFFFE);
        s32 move_ok = native::ama_pick_ground_grapple_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
        if (move_ok != 0) {
            P<void> h18 = nm::view::StepContextView(step).his_record();
            s32 new_bf = (s32)nm::view::WrestlerView(h18).break_flags() | 2;
            nm::view::WrestlerView(h18).break_flags() = (u16)new_bf;
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 1);
            s32 h19 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation(h19, file, 2);
        } else {
            P<void> h20 = nm::view::StepContextView(step).his_record();
            s32 new_bf = (s32)nm::view::WrestlerView(h20).break_flags() | 1;
            nm::view::WrestlerView(h20).break_flags() = (u16)new_bf;
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
            start_anim_and_advance(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), file, 2);
        }
        break;
    }
    // Phase 5: play the move, breaking backstage objects at impact, until the animation ends.
    case 5: {
        native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        s32 h22 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::misc_push_out_of_walls_carrying_until_frame(h22, tgt10, 0, 0x40800000, 0, 0xFFFFE);
        native::maf_on_animation_ending((s32)step.a, 0x2480);
        break;
    }
    // Phase 6: start the drag animation and wait for it.
    case 6: {
        P<void> h23 = nm::view::StepContextView(step).his_record();
        nm::view::WrestlerView(h23).break_flags() = (u16)(nm::view::WrestlerView(h23).break_flags() | 4);
        s32 h24 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 gf5 = (s32)nm::view::WrestlerView(h24).grapple_flags();
        s32 sel = (-(s32)((gf5 & 1) == 0)) & 0x302E;
        s32 anim = sel | 0x3026;
        if (gf5 & 2) {
            anim += 0x10;
        }
        native::ama_start_animation(h24, anim, 0);
        s32 h25 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::core_push_out_of_walls_carrying(h25, tgt11, 0, 0x40800000, 0xFFFFE);
        s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 left = (s32)nm::view::WrestlerView(w).anim_frames_left();
        if (left <= 0) {
            start_anim_and_advance(w, (s32)nm::view::WrestlerView(w).anim_file() + 2, 0);
        }
        break;
    }
    // Phase 7: dragging - steer with the D-pad, keep the pair together, and stop when the button is released.
    case 7: {
        s32 tgt_bf_b4 = (s32)nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).break_flags() & 0x10;
        if (tgt_bf_b4 == 0) {
            s32 turned = 0;
            s32 dir8 = native::ctrl_dpad_direction_8((s32)nm::view::StepContextView(step).controls_held());
            if (dir8 != 0) {
                s32 h26 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 stick_ang = *P<s32>(nm::addr::stick_angles + (u32)(dir8 * 4));
                s32 diff = native::math_angle_difference(nm::view::WrestlerView(h26).facing(), stick_ang);
                s32 mag2 = native::math_iabs(diff);
                if (mag2 < 0x600) {
                    s32 step_ang = (diff < 0) ? -0xE : 0xE;
                    s32 h27 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    s32 new_f = native::math_add_angles(nm::view::WrestlerView(h27).facing(), step_ang);
                    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing() = new_f;

                    s32 tgt13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    s32 new_tf = native::math_add_angles(nm::view::WrestlerView(tgt13).facing(), step_ang);
                    nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing() = new_tf;

                    s32 off_turn = nm::view::StepContextView(step).slot() * 0x18;
                    s32 new_turn = native::math_add_angles(*P<s32>(nm::addr::ground_grapple_turn_angle + (u32)off_turn), step_ang);
                    turned = 1;
                    *P<s32>(nm::addr::ground_grapple_turn_angle + (u32)(nm::view::StepContextView(step).slot() * 0x18)) = new_turn;
                }
            }

            s32 tgt14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 slot_off = nm::view::StepContextView(step).slot() * 0x18;
            s32 ang = *P<s32>(nm::addr::ground_grapple_turn_angle + (u32)slot_off);
            const nm::Vec3f tgt14_origin{
                nm::view::Vec3fView(static_cast<u32>(tgt14) + 0xFCu).x(),
                nm::view::Vec3fView(static_cast<u32>(tgt14) + 0xFCu).y(),
                nm::view::Vec3fView(static_cast<u32>(tgt14) + 0xFCu).z(),
            };
            const u32 off_rec = nm::addr::ground_grapple_offset_records + static_cast<u32>(slot_off);
            const nm::Vec3f slot_vec{
                nm::view::Vec3fView(off_rec).x(),
                nm::view::Vec3fView(off_rec).y(),
                nm::view::Vec3fView(off_rec).z(),
            };
            native::math_rotate_offset_xz_native(&tgt14_origin, slot_vec, ang, target_spot);

            s32 h28 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            target_spot.y = nm::view::WrestlerView(h28).y();

            s32 h29 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            const nm::Vec3f h29_pos{
                nm::view::Vec3fView(static_cast<u32>(h29) + 0xFCu).x(),
                nm::view::Vec3fView(static_cast<u32>(h29) + 0xFCu).y(),
                nm::view::Vec3fView(static_cast<u32>(h29) + 0xFCu).z(),
            };
            const nm::Vec3f delta1 = native::math_vec3_sub_native(h29_pos, target_spot);
            native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), delta1);

            if (turned != 0) {
                s32 h30 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 f2 = nm::view::WrestlerView(h30).facing();
                const nm::Vec3f delta2 = native::math_vector_from_angle_native(f2, 2.0f);
                native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), delta2);
                native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), delta2);
            }
        }

        if ((s32)nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).anim_frames_left() <= 0) {
            if ((nm::view::StepContextView(step).controls_held() & 2) == 0) {
                P<void> tgt15 = nm::view::StepContextView(step).target_record();
                nm::view::WrestlerView(tgt15).break_flags() = (u16)(nm::view::WrestlerView(tgt15).break_flags() | 8);
            }
            s32 tbf_m = (s32)nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).break_flags() & 0x18;
            if (tbf_m != 0) {
                P<void> h32 = nm::view::StepContextView(step).his_record();
                s32 new_bf = (s32)nm::view::WrestlerView(h32).break_flags() | 0x20;
                nm::view::WrestlerView(h32).break_flags() = (u16)new_bf;
                s32 h33 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::ama_start_animation(h33, static_cast<u32>((s32)nm::view::WrestlerView(h33).anim_file() + 4), 1);
                P<void> h34 = nm::view::StepContextView(step).his_record();
                nm::view::WrestlerView(h34).phase() = static_cast<u32>(nm::view::WrestlerView(h34).phase()) + 1u;
            } else {
                s32 h35 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 af = (s32)nm::view::WrestlerView(h35).anim_file();
                native::wh_restart_animation(h35, af, 1);
            }
        }

        s32 h36 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt17 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 apron_bits = native::core_push_out_of_walls_carrying(h36, tgt17, 0, 0x3F800000, 0xFFFFE);
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).apron_stick_bits() = (s16)apron_bits;
        break;
    }
    // Phase 8: finish and return to the normal state when the animation ends.
    case 8: {
        s32 h37 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt18 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::ama_push_out_of_walls_with_partners(h37, tgt18, 0, 0);
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    }
    }
}

// func_8010CC0C (ai_plan_135_climb_ladder)
// AI plan 135: go to the ladder and climb it. Cancelled (plan 0) when the ladder is not set up
// or whenever the AI's situation stops matching what the current step expects.
void glc2_ai_plan_135_climb_ladder(void) {

    s32 ladder_ready = (s32)nm::ladder_object_flags() & 0x100;
    if (ladder_ready == 0) {
        native::ai_set_plan(0);
        return;
    }

    P<void> ai5 = nm::ai_record_now();
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai5).plan_step());
    s32 step_x4 = (s32)(plan_step * 4u);
    if (plan_step >= 8u) {
        native::ai_set_plan(0);
        return;
    }

    auto hold_run_button = [&](P<void> ai_rec) {
        s32 bits = (s32)nm::view::AiRecordView(ai_rec).buttons_held() | 4;
        nm::view::AiRecordView(ai_rec).buttons_held() = (u16)bits;    };

    switch (plan_step) {
    // Step 0: reset the plan's distance counter and fall through.
    case 0: {
        P<void> ai8 = nm::ai_record_now();
        u32 cur = static_cast<u32>(nm::view::AiRecordView(ai8).plan_step());
        nm::view::AiRecordView(ai8).plan_distance() = 0.0f;        nm::view::AiRecordView(ai8).plan_step() = cur + 1u;
        [[fallthrough]];
    }
    // Step 1: walk toward the ladder, choosing D-pad directions from the X/Z offsets.
    case 1: {
        P<void> ai = nm::ai_record_now();
        s32 own_sit = nm::view::AiRecordView(ai).own_situation();
        if (own_sit != 1) {
            if (own_sit != 0x2A) {
                native::ai_set_plan(0);
                return;
            }
        }

        s32 state = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
        if ((u32)(state - 0x9E) < 2u) {
            nm::view::AiRecordView(ai).plan_distance() = nm::view::AiRecordView(ai).plan_distance() + 1.0f;
        }

        s32 w2 = nm::ref<s32>(nm::addr::ai_wrestler_now);
        f32 dx = nm::view::MatchObjectView(nm::addr::ladder_match_object).x() - nm::view::WrestlerView(w2).body_x();
        f32 dz = nm::view::MatchObjectView(nm::addr::ladder_match_object).z() - nm::view::WrestlerView(w2).body_z();
        f32 dist = native::math_length_xz(dx, dz);
        f64 lim_far = nm::f64_150_6();

        bool check_touch = false;
        if (lim_far < (f64)dist) {
            if (native::misc_abs_float(dx) > 5.0f) {
                P<void> ai15 = nm::ai_record_now();
                s32 bits = (s32)nm::view::AiRecordView(ai15).buttons_held() | ((dx < 0.0f) ? 0x200 : 0x100);
                nm::view::AiRecordView(ai15).buttons_held() = (s16)bits;
            }
            if (native::misc_abs_float(dz) > 5.0f) {
                P<void> aiz = nm::ai_record_now();
                s32 bits = (s32)nm::view::AiRecordView(aiz).buttons_held() | ((dz < 0.0f) ? 0x400 : 0x800);
                nm::view::AiRecordView(aiz).buttons_held() = (u16)bits;
            }
            check_touch = true;
        } else {
            f32 dist2 = native::math_length_xz(dx, dz);
            if ((f64)dist2 < nm::f64_140_2()) {
                if (native::misc_abs_float(dx) > 5.0f) {
                    P<void> ai16 = nm::ai_record_now();
                    s32 bits = (s32)nm::view::AiRecordView(ai16).buttons_held() | ((dx < 0.0f) ? 0x100 : 0x200);
                    nm::view::AiRecordView(ai16).buttons_held() = (s16)bits;
                }
                if (native::misc_abs_float(dz) > 5.0f) {
                    P<void> aiz = nm::ai_record_now();
                    s32 bits = (s32)nm::view::AiRecordView(aiz).buttons_held() | ((dz < 0.0f) ? 0x800 : 0x400);
                    nm::view::AiRecordView(aiz).buttons_held() = (u16)bits;
                }
                check_touch = true;
            } else {
                P<void> ai11 = nm::ai_record_now();
                u32 next_step = static_cast<u32>(nm::view::AiRecordView(ai11).plan_step()) + 1u;
                nm::view::AiRecordView(ai11).plan_step() = next_step;
            }
        }

        if (check_touch) {
            u32 touching = nm::view::WrestlerView(nm::ai_wrestler_now()).touching();
            s32 under_100 = (touching < 0x64u) ? 1 : 0;
            if (under_100 != 0) {
                s32 first_w = nm::first_wrestler();
                s32 mask = (s32)*P<u16>(P<void>((s32)(touching * 0x358u) + first_w) + 0x80) & 0x18;
                if (mask != 0) {
                    P<void> ai17 = nm::ai_record_now();
                    if (nm::view::AiRecordView(ai17).plan_distance() > 40.0f) {
                        nm::view::AiRecordView(ai17).plan_step() = 5u;
                    } else {
                        hold_run_button(ai17);
                    }
                } else {
                    native::ai_set_plan(0);
                    return;
                }
            }
        }
        break;
    }
    // Step 2: build the ladder's wall quads and compare the distances to its two sides.
    case 2: {
        nm::WallQuad quads[2]{};
        native::cfg_build_object_wall_quads_native(6, quads);
        f32 q0x = quads[0].normal.x;
        f64 scale = nm::ref<f64>(nm::addr::preview_move_entry);
        f32 q0z = quads[0].normal.z;
        f32 lx = nm::view::MatchObjectView(nm::addr::ladder_match_object).x();
        s32 w5 = nm::ref<s32>(nm::addr::ai_wrestler_now);
        f32 lz = nm::view::MatchObjectView(nm::addr::ladder_match_object).z();
        f64 df12 = (f64)lx;
        df12 = df12 + ((f64)q0x * scale);
        f32 bx2 = nm::view::WrestlerView(w5).body_x();
        f64 df14 = (f64)lz;
        df14 = df14 + ((f64)q0z * scale);
        df12 = df12 - (f64)bx2;
        df14 = df14 - (f64)nm::view::WrestlerView(w5).body_z();
        f32 sx0 = (f32)df12;
        f32 sz0 = (f32)df14;
        f32 dist0 = native::math_length_xz(sx0, sz0);

        f32 q1x = quads[1].normal.x;
        f32 q1z = quads[1].normal.z;
        f32 lx2 = nm::view::MatchObjectView(nm::addr::ladder_match_object).x();
        s32 w6 = nm::ref<s32>(nm::addr::ai_wrestler_now);
        f32 lz2 = nm::view::MatchObjectView(nm::addr::ladder_match_object).z();
        f64 df12_2 = (f64)lx2;
        df12_2 = df12_2 + ((f64)q1x * scale);
        f32 bx3 = nm::view::WrestlerView(w6).body_x();
        f64 df14_2 = (f64)lz2;
        df14_2 = df14_2 + ((f64)q1z * scale);
        f32 bz2 = nm::view::WrestlerView(w6).body_z();
        df12_2 = df12_2 - (f64)bx3;
        df14_2 = df14_2 - (f64)bz2;
        f32 sx1 = (f32)df12_2;
        f32 sz1 = (f32)df14_2;
        f32 dist1 = native::math_length_xz(sx1, sz1);

        P<void> ai12 = nm::ai_record_now();
        nm::view::AiRecordView(ai12).plan_step_count() = (dist0 < dist1) ? 0 : 1;

        P<void> ai13 = nm::ai_record_now();
        u32 cur = static_cast<u32>(nm::view::AiRecordView(ai13).plan_step());
        nm::view::AiRecordView(ai13).plan_distance() = 0.0f;        nm::view::AiRecordView(ai13).plan_step() = cur + 1u;
        [[fallthrough]];
    }
    // Step 3: walk to the chosen side until within 20 units.
    case 3: {
        P<void> ai2 = nm::ai_record_now();
        s32 own_sit = nm::view::AiRecordView(ai2).own_situation();
        s32 below_3 = (own_sit < 3) ? 1 : 0;
        if (own_sit <= 0) {
            native::ai_set_plan(0);
            return;
        }
        if (below_3 == 0) {
            if (own_sit != 0x2A) {
                native::ai_set_plan(0);
                return;
            }
        }

        s32 state2 = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
        if ((u32)(state2 - 0x9E) < 2u) {
            nm::view::AiRecordView(ai2).plan_distance() = nm::view::AiRecordView(ai2).plan_distance() + 1.0f;
        }

        s32 side = nm::view::AiRecordView(nm::ai_record_now()).plan_step_count();
        s32 below_2 = (side < 2) ? 1 : 0;
        if (below_2 == 0) {
            native::ai_set_plan(0);
            return;
        }

        nm::WallQuad quads[2]{};
        native::cfg_build_object_wall_quads_native(6, quads);
        s32 side2 = nm::view::AiRecordView(nm::ai_record_now()).plan_step_count();
        f32 qx = quads[side2].normal.x;
        f64 scale = nm::ref<f64>(nm::addr::preview_move_second_anim_base);
        f32 qz = quads[side2].normal.z;
        f32 lx = nm::view::MatchObjectView(nm::addr::ladder_match_object).x();
        P<void> w15 = nm::ai_wrestler_now();
        f32 lz = nm::view::MatchObjectView(nm::addr::ladder_match_object).z();
        f32 dx = (f32)(((f64)lx + ((f64)qx * scale)) - (f64)nm::view::WrestlerView(w15).body_x());
        f32 dz = (f32)(((f64)lz + ((f64)qz * scale)) - (f64)nm::view::WrestlerView(w15).body_z());
        f32 dist = native::math_length_xz(dx, dz);

        if (dist < 20.0f) {
            P<void> ai14 = nm::ai_record_now();
            u32 cur = static_cast<u32>(nm::view::AiRecordView(ai14).plan_step());
            nm::view::AiRecordView(ai14).plan_distance() = 0.0f;            nm::view::AiRecordView(ai14).plan_step_count() = 0;
            nm::view::AiRecordView(ai14).plan_step() = (s32)(cur + 1u);
        } else {
            if (native::misc_abs_float(dx) > 5.0f) {
                P<void> ai18 = nm::ai_record_now();
                s32 bits = (s32)nm::view::AiRecordView(ai18).buttons_held() | ((dx < 0.0f) ? 0x200 : 0x100);
                nm::view::AiRecordView(ai18).buttons_held() = (s16)bits;
            }
            if (native::misc_abs_float(dz) > 5.0f) {
                P<void> ai19 = nm::ai_record_now();
                s32 bits = (s32)nm::view::AiRecordView(ai19).buttons_held() | ((dz < 0.0f) ? 0x400 : 0x800);
                nm::view::AiRecordView(ai19).buttons_held() = (s16)bits;
            }
            u32 touching = nm::view::WrestlerView(nm::ai_wrestler_now()).touching();
            s32 under_100 = (touching < 0x64u) ? 1 : 0;
            if (under_100 != 0) {
                s32 first_w = nm::first_wrestler();
                s32 mask = (s32)*P<u16>(P<void>((s32)(touching * 0x358u) + first_w) + 0x80) & 0x18;
                if (mask != 0) {
                    P<void> ai17 = nm::ai_record_now();
                    if (nm::view::AiRecordView(ai17).plan_distance() > 40.0f) {
                        nm::view::AiRecordView(ai17).plan_step_count() = 0;
                        nm::view::AiRecordView(ai17).plan_step() = 5u;
                    } else {
                        hold_run_button(ai17);
                    }
                } else {
                    native::ai_set_plan(0);
                    return;
                }
            }
        }
        break;
    }
    // Step 4: line up at the ladder for up to 0x1F steps.
    case 4: {
        P<void> ai20 = nm::ai_record_now();
        s32 own_sit = nm::view::AiRecordView(ai20).own_situation();
        if (own_sit != 1) {
            if (own_sit != 0x2A) {
                native::ai_set_plan(0);
                return;
            }
        }
        s32 next_cnt = nm::view::AiRecordView(ai20).plan_step_count() + 1;
        nm::view::AiRecordView(ai20).plan_step_count() = next_cnt;
        if (next_cnt < 0x1F) {
            s32 state3 = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
            if ((u32)(state3 - 0x9E) < 2u) {
                nm::view::AiRecordView(ai20).plan_distance() = nm::view::AiRecordView(ai20).plan_distance() + 1.0f;
            }
            P<void> w11 = nm::ai_wrestler_now();
            f32 dx = nm::view::MatchObjectView(nm::addr::ladder_match_object).x() - nm::view::WrestlerView(w11).body_x();
            f32 dz = nm::view::MatchObjectView(nm::addr::ladder_match_object).z() - nm::view::WrestlerView(w11).body_z();
            {
                P<void> ai21 = nm::ai_record_now();
                s32 bits = (s32)nm::view::AiRecordView(ai21).buttons_held() | ((dx < 0.0f) ? 0x200 : 0x100);
                nm::view::AiRecordView(ai21).buttons_held() = (s16)bits;
            }
            {
                P<void> ai22 = nm::ai_record_now();
                s32 bits = (s32)nm::view::AiRecordView(ai22).buttons_held() | ((dz < 0.0f) ? 0x400 : 0x800);
                nm::view::AiRecordView(ai22).buttons_held() = (s16)bits;
            }
            u32 touching = nm::view::WrestlerView(nm::ai_wrestler_now()).touching();
            if (touching < 0x64u) {
                s32 first_w = nm::first_wrestler();
                s32 mask = (s32)*P<u16>(P<void>((s32)(touching * 0x358u) + first_w) + 0x80) & 0x18;
                if (mask != 0) {
                    ai20 = nm::ai_record_now();
                    if (nm::view::AiRecordView(ai20).plan_distance() > 40.0f) {
                        nm::view::AiRecordView(ai20).plan_step() = 5;
                        nm::view::AiRecordView(ai20).plan_step_count() = 0;
                        break;
                    }
                    hold_run_button(ai20);
                } else {
                    native::ai_set_plan(0);
                }
            }
            P<void> ai7 = nm::ai_record_now();
            nm::view::AiRecordView(ai7).buttons_pressed() = 8;
        } else {
            nm::view::AiRecordView(ai20).plan_step() = 5;
            nm::view::AiRecordView(ai20).plan_step_count() = 0;
        }
        break;
    }
    // Step 5: for up to 0x1F steps, move toward a lying target; otherwise end the plan.
    case 5: {
        P<void> ai3 = nm::ai_record_now();
        s32 next_cnt = nm::view::AiRecordView(ai3).plan_step_count() + 1;
        nm::view::AiRecordView(ai3).plan_step_count() = next_cnt;
        if (next_cnt < 0x1F) {
            if (nm::view::AiRecordView(ai3).target_situation() == 0xF) {
                if (nm::view::AiRecordView(ai3).reach_distance() < nm::view::AiRecordView(ai3).target_distance()) {
                    s32 dpad_bits = native::ctrl_ai_dpad_toward_target();
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (u16)dpad_bits;
                } else {
                    u32 next_step = static_cast<u32>(nm::view::AiRecordView(ai3).plan_step()) + 1u;
                    nm::view::AiRecordView(ai3).plan_step() = next_step;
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
    // Step 6: press R (0x10) to start climbing.
    case 6: {
        P<void> ai14 = nm::ai_record_now();
        u32 cur = static_cast<u32>(nm::view::AiRecordView(ai14).plan_step());
        nm::view::AiRecordView(ai14).buttons_held() = 0x10u;
        nm::view::AiRecordView(ai14).plan_step() = (s32)(cur + 1u);
        break;
    }
    // Step 7: keep R held while in the climbing state (0x38) before phase 4; otherwise end the plan.
    case 7: {
        P<void> w = nm::ai_wrestler_now();
        s32 st = nm::view::WrestlerView(w).state();
        if (st == 0x38) {
            if (nm::view::WrestlerView(w).phase() < 4) {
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

// func_80134420 (start_placement_slide)
// Begins the short slide that moves a wrestler into the exact spot and facing a move needs.
// The state decides the reference point (a corner, the other wrestler, a wall), the offset,
// the facing and the number of steps; the slide vector and per-step turn are then stored.
void glc2_start_placement_slide(P<void> wrestler, P<void> other, s32 dpad) {
    nm::Vec3f base{0.0f, 0.0f, 0.0f};
    nm::Vec3f offset{0.0f, 0.0f, 0.0f};
    nm::Vec3f target{0.0f, 0.0f, 0.0f};

    s32 target_facing = 0;
    s32 offset_angle = 0;
    s32 steps = 0;

    auto set_corner_angles = [&](s32 c) {
        s32 c4 = c * 4;
        target_facing = *P<s32>(nm::addr::corner_angles + (u32)c4);
        offset_angle = *P<s32>(nm::addr::corner_angles_2 + (u32)c4);
    };

    auto set_other_facing_offset = [&](s32 other_f, s32 f_off) {
        target_facing = native::math_add_angles(other_f, f_off);
        offset_angle = nm::view::WrestlerView(other).facing();
    };

    auto load_corner_base = [&]() {
        s32 c12 = (s32)nm::view::WrestlerView(wrestler).corner() * 0xC;
        base.x = *P<f32>(nm::addr::corner_points + (u32)c12);
        base.y = *P<f32>(nm::addr::corner_points_y + (u32)c12);
        base.z = *P<f32>(nm::addr::corner_points_z + (u32)c12);
    };

    s32 state = nm::view::WrestlerView(wrestler).state();
    s32 placement_kind = 1;

    // Per-state placement rules.
    switch (state) {
    case 0xA:
        offset.z = std::bit_cast<f32>(0x42931406u);
        load_corner_base();
        steps = 8;
        set_corner_angles((s32)nm::view::WrestlerView(wrestler).corner());
        break;
    case 0x88:
        offset.z = std::bit_cast<f32>(0x42B7D907u);
        load_corner_base();
        steps = 0xA;
        set_corner_angles((s32)nm::view::WrestlerView(wrestler).corner());
        break;
    case 0x89: {
        placement_kind = 0;
        steps = 6;
        s32 c = (s32)nm::view::WrestlerView(wrestler).corner();
        if (nm::view::WrestlerView(other).grab_flags() & 0x80) {
            target_facing = *P<s32>(nm::addr::corner_angles + (u32)(c * 4));
            if (c == 0) {
                target.x = 229.15f;
                target.z = 229.15f;
            } else if (c == 1) {
                target.x = 229.15f;
                target.z = -229.15f;
            } else if (c == 2) {
                target.x = -229.15f;
                target.z = -229.15f;
            } else if (c == 3) {
                target.x = -229.15f;
                target.z = 229.15f;
            }
        } else {
            target_facing = *P<s32>(nm::addr::corner_angles_2 + (u32)(c * 4));
            if (c == 0) {
                target.x = 230.85f;
                target.z = 230.85f;
            } else if (c == 1) {
                target.x = 230.85f;
                target.z = -230.85f;
            } else if (c == 2) {
                target.x = -230.85f;
                target.z = -230.85f;
            } else if (c == 3) {
                target.x = -230.85f;
                target.z = 230.85f;
            }
        }
        break;
    }
    case 0x5C: {
        offset.x = 0.0f;
        offset.z = std::bit_cast<f32>(0x42A00000u);
        const auto other_v = nm::view::WrestlerView(other);
        base.x = other_v.body_x();
        base.y = other_v.body_y();
        base.z = other_v.body_z();
        s32 of = other_v.facing();
        steps = 6;
        set_other_facing_offset(of, 0x800);
        break;
    }
    case 0x8A:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 8, 0x800, 0x425C0000);
        break;
    case 0x65: {
        offset.x = 0.0f;
        offset.z = std::bit_cast<f32>(0x42C80000u);
        const auto other_v = nm::view::WrestlerView(other);
        base.x = other_v.x();
        base.z = other_v.z();
        s32 of = other_v.facing();
        steps = 6;
        set_other_facing_offset(of, 0x800);
        break;
    }
    case 0x72:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 7, 0x800, 0x423C0000);
        break;
    case 0x73:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 7, 0x800, 0x42480000);
        break;
    case 0x74:
        offset.z = std::bit_cast<f32>(0x42931406u);
        load_corner_base();
        steps = 7;
        set_corner_angles((s32)nm::view::WrestlerView(wrestler).corner());
        break;
    case 0x70:
        placement_kind = 2;
        target_facing = (s32)((static_cast<u32>(nm::view::WrestlerView(wrestler).hit_flags()) >> 0xE) & 0x800u);
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 6, target_facing, 0x425C0000);
        break;
    case 0x6E: {
        s32 area_bits = (s32)nm::view::WrestlerView(wrestler).area_bits();
        placement_kind = 2;
        if (area_bits & 0x3E0) {
            native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 6, 0x800, 0x41F00000);
        } else if (area_bits & 0x400) {
            native::caa_start_slide_off_cage_wall(P<void>((s32)wrestler.a), P<void>((s32)other.a));
        } else {
            native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 6, 0x800, 0x425C0000);
        }
        break;
    }
    case 0x6F: {
        s32 sc = (s32)nm::view::WrestlerView(wrestler).state_counter();
        if (sc & 0xC) {
            placement_kind = 0;
            steps = 6;
            f32 coord;
            if (sc & 4) {
                coord = 370.74875f;
                target_facing = -0x600;
            } else {
                coord = -370.74875f;
                target_facing = 0x200;
            }
            target.x = coord;
            target.z = coord;
        } else {
            placement_kind = 2;
            s32 dist_bits = (sc & 0x33) ? 0x42820000 : 0x425C0000;
            native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 6, 0x800, dist_bits);
        }
        break;
    }
    case 0x11:
    case 0x13: {
        steps = (s32)nm::view::WrestlerView(wrestler).anim_param();
        target_facing = nm::view::WrestlerView(wrestler).facing();
        target.x = nm::view::WrestlerView(wrestler).body_x();
        target.z = nm::view::WrestlerView(wrestler).body_z();
        s32 c = (s32)nm::view::WrestlerView(wrestler).corner();
        placement_kind = 0;
        if (c == 0 || c == 2) {
            if (dpad & 0x200) {
                if ((f64)nm::view::WrestlerView(wrestler).body_x() < nm::ref<f64>(nm::addr::bracket_layout_3_entrants)) {
                    target.x = -125.0f;
                }
            }
            if (dpad & 0x100) {
                if (nm::f64_125_2() < (f64)nm::view::WrestlerView(wrestler).body_x()) {
                    target.x = 125.0f;
                }
            }
        } else if (c == 1 || c == 3) {
            if (dpad & 0x400) {
                if ((f64)nm::view::WrestlerView(wrestler).body_z() < nm::f64_minus_125_3()) {
                    target.z = -125.0f;
                }
            }
            if (dpad & 0x800) {
                if (nm::f64_125_3() < (f64)nm::view::WrestlerView(wrestler).body_z()) {
                    target.z = 125.0f;
                }
            }
        }
        break;
    }
    case 0x94: {
        steps = 0xC;
        offset.z = std::bit_cast<f32>(0x42A00000u);
        const auto other_v = nm::view::WrestlerView(other);
        base.x = other_v.body_x();
        base.y = other_v.body_y();
        base.z = other_v.body_z();
        if (nm::view::WrestlerView(wrestler).phase() < 2) {
            s32 z4 = other_v.zone_index() * 4;
            target_facing = *P<s32>(nm::addr::side_angles + (u32)z4);
            offset_angle = *P<s32>(nm::addr::side_angles_2 + (u32)z4);
        } else {
            s32 c4 = (s32)other_v.corner() * 4;
            target_facing = *P<s32>(nm::addr::corner_angles + (u32)c4);
            offset_angle = *P<s32>(nm::addr::corner_angles_2 + (u32)c4);
        }
        break;
    }
    case 0x66: {
        offset.x = 0.0f;
        offset.z = std::bit_cast<f32>(0x42C80000u);
        const auto other_v = nm::view::WrestlerView(other);
        base.x = other_v.body_x();
        base.z = other_v.body_z();
        s32 of = other_v.facing();
        steps = 6;
        set_other_facing_offset(of, 0x800);
        break;
    }
    case 0x7F: {
        s32 sc2 = (s32)nm::view::WrestlerView(wrestler).state_counter();
        if (sc2 & 0x10) {
            target.x = nm::view::WrestlerView(wrestler).body_x();
            target.z = 266.5f;
            target_facing = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(wrestler).zone_index() * 4));
            placement_kind = 0;
            steps = 6;
        } else if (sc2 & 8) {
            target.x = nm::view::WrestlerView(other).body_x();
            target.z = 193.5f;
            target_facing = *P<s32>(nm::addr::side_angles + (u32)(nm::view::WrestlerView(other).zone_index() * 4));
            placement_kind = 0;
            steps = 6;
        } else {
            offset.x = 0.0f;
            offset.z = std::bit_cast<f32>(0x42560000u);
            const auto other_v = nm::view::WrestlerView(other);
            base.x = other_v.body_x();
            base.z = other_v.body_z();
            target_facing = other_v.facing();
            steps = 6;
            offset_angle = native::math_add_angles(target_facing, 0x800);
        }
        break;
    }
    case 0x80: {
        s32 osc = (s32)nm::view::WrestlerView(other).state_counter();
        if (osc & 0x10) {
            target.x = nm::view::WrestlerView(other).x();
            target.z = 193.5f;
            target_facing = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(other).zone_index() * 4));
            placement_kind = 0;
            steps = 6;
        } else if (osc & 8) {
            target.x = nm::view::WrestlerView(wrestler).body_x();
            target.z = 266.5f;
            target_facing = *P<s32>(nm::addr::side_angles + (u32)(nm::view::WrestlerView(wrestler).zone_index() * 4));
            placement_kind = 0;
            steps = 6;
        } else {
            offset.x = 0.0f;
            offset.z = std::bit_cast<f32>(0x42920000u);
            const auto other_v = nm::view::WrestlerView(other);
            base.x = other_v.x();
            base.z = other_v.z();
            target_facing = other_v.facing();
            steps = 6;
            offset_angle = target_facing;
        }
        break;
    }
    case 0x9B:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 3, 0x800, 0x425C0000);
        break;
    case 0x9A:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 3, 0x800, 0x42A00000);
        break;
    case 0x1C: {
        offset.x = 0.0f;
        offset.z = std::bit_cast<f32>(0x42931406u);
        base.x = *P<f32>(nm::addr::corner_points + (u32)((s32)nm::view::WrestlerView(wrestler).corner() * 0xC));
        base.z = *P<f32>(nm::addr::corner_points_z + (u32)((s32)nm::view::WrestlerView(wrestler).corner() * 0xC));
        s32 c4 = (s32)nm::view::WrestlerView(wrestler).corner() * 4;
        offset_angle = *P<s32>(nm::addr::corner_angles_2 + (u32)c4);
        steps = 8;
        P<void> mrec = nm::view::WrestlerView(wrestler).move_record();
        if (nm::view::MoveRecordView(mrec).flags() & 0x18) {
            target_facing = offset_angle;
        } else {
            target_facing = *P<s32>(nm::addr::corner_angles + (u32)c4);
        }
        break;
    }
    case 0x3A:
    case 0x3C: {
        offset.x = 0.0f;
        offset.z = std::bit_cast<f32>(0x42200000u);
        base.x = nm::view::WrestlerView(other).x();
        base.z = nm::view::WrestlerView(other).z();
        steps = 0xC;
        if (!(nm::view::WrestlerView(other).flags_8a() & 1)) {
            offset_angle = nm::view::WrestlerView(other).facing();
            target_facing = native::math_add_angles(offset_angle, 0x800);
        } else {
            s32 ang = native::math_add_angles(nm::view::WrestlerView(other).facing(), 0x800);
            target_facing = nm::view::WrestlerView(other).facing();
            offset_angle = ang;
        }
        break;
    }
    case 0x40: {
        offset.x = 0.0f;
        offset.z = std::bit_cast<f32>(0x42200000u);
        base.x = nm::view::WrestlerView(other).x();
        base.z = nm::view::WrestlerView(other).z();
        offset_angle = nm::view::WrestlerView(other).facing();
        steps = 0xC;
        target_facing = native::math_add_angles(offset_angle, 0x800);
        break;
    }
    case 0x69:
        placement_kind = 0;
        steps = 6;
        target.x = nm::view::WrestlerView(wrestler).body_x();
        target.z = nm::view::WrestlerView(wrestler).body_z();
        target_facing = native::math_angle_to((s32)(wrestler + 0x120).a, (s32)(other + 0x120).a);
        break;
    case 0x6A:
        offset.x = 0.0f;
        offset.z = std::bit_cast<f32>(0x42C80000u);
        base.x = nm::view::WrestlerView(other).x();
        steps = 6;
        base.z = nm::view::WrestlerView(other).z();
        offset_angle = native::math_angle_to((s32)(other + 0xFC).a, (s32)(wrestler + 0x120).a);
        target_facing = native::math_add_angles(offset_angle, 0x800);
        break;
    case 0xA1: {
        s32 b17 = (s32)*P<s8>(nm::view::WrestlerView(other).move_record() + 0x17);
        if (b17 == 0) {
            offset.x = 0.0f;
            offset.z = (nm::view::WrestlerView(other).move_index() == 0x68)
                ? std::bit_cast<f32>(0x42C80000u)
                : std::bit_cast<f32>(0x428C0000u);
        } else if (b17 == 1) {
            offset.x = std::bit_cast<f32>(0x42040000u);
            offset.z = std::bit_cast<f32>(0x42500000u);
        } else if (b17 == 2) {
            offset.x = std::bit_cast<f32>(0xC2040000u);
            offset.z = std::bit_cast<f32>(0x42500000u);
        }
        base.x = nm::view::WrestlerView(other).x();
        base.z = nm::view::WrestlerView(other).z();
        steps = 6;
        s32 of = nm::view::WrestlerView(other).facing();
        s32 f_off = ((nm::view::WrestlerView(other).grab_flags() & 0x80) == 0 ? 1 : 0) << 0xB;
        set_other_facing_offset(of, f_off);
        break;
    }
    case 0x8E:
    case 0x91:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 6, 0x800, 0x425C0000);
        break;
    case 0xD:
    case 0xF:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 0xF, 0, 0x42200000);
        break;
    case 0xB: {
        s32 obf = (s32)nm::view::WrestlerView(other).break_flags();
        if (obf & 4) {
            offset.z = std::bit_cast<f32>(0x42624630u);
            load_corner_base();
            target_facing = *P<s32>(nm::addr::corner_angles_2 + (u32)((s32)nm::view::WrestlerView(wrestler).corner() * 4));
            steps = 0xF;
            offset_angle = target_facing;
        } else {
            placement_kind = 2;
            s32 dist_bits = (obf & 0x10) ? 0x42480000 : 0x42200000;
            native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 0xF, 0, dist_bits);
        }
        break;
    }
    case 0xD0:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 0xF, 0, 0x42480000);
        break;
    case 0x17:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 7, 0, 0x41F00000);
        break;
    case 0xC8:
        placement_kind = 2;
        native::pmc_start_slide_off_wall(P<void>((s32)wrestler.a), 8, 0x800, 0x42700000);
        break;
    case 0xCD: {
        offset.z = std::bit_cast<f32>(0x42480000u);
        const auto other_v = nm::view::WrestlerView(other);
        base.x = other_v.body_x();
        base.y = other_v.body_y();
        base.z = other_v.body_z();
        target_facing = other_v.facing();
        steps = 0xC;
        offset_angle = native::math_add_angles(target_facing, 0x800);
        break;
    }
    default:
        return;
    }

    // Placement kind 1 offsets the base point by the rotated offset; kind 0 slides to the base itself.
    if (placement_kind != 0) {
        if (placement_kind != 1) {
            return;
        }
        native::wh_snap_position_to_body((s32)wrestler.a);
        native::math_rotate_offset_xz_native(&base, offset, offset_angle, target);
    } else {
        native::wh_snap_position_to_body((s32)wrestler.a);
    }

    const nm::Vec3f from = native::math_read_vec3(wrestler.a + 0xFCu);
    target.y = nm::view::WrestlerView(wrestler).y();
    native::awa_set_slide_vector_vec(P<void>((s32)wrestler.a), from, target, steps);
    s32 angle_diff = nm_arg<s32>(native::math_angle_difference(target_facing, nm::view::WrestlerView(wrestler).facing()));
    nm::view::WrestlerView(wrestler).slide_steps() = (s16)steps;
    nm::view::WrestlerView(wrestler).slide_turn() = LIFT_DIV(angle_diff, steps);
}

// func_800F0EF0 (ai_choose_by_place)
// The AI's top-level chooser when it has no plan. Handles run-in and second-man roles first,
// then routes to the chooser for where the AI and its target are (ring, apron, outside,
// cage wall), with special cases for a ready special, ladder matches and other areas.
void glc2_ai_choose_by_place(void) {
    s32 max_slots = nm_slot_count();

    // Helper: is another wrestler currently doing a run-in?
    auto scan_other_run_in = [&](s32 own_slot) -> bool {
        const auto wrestlers = nm::view::WrestlerView(nm::first_wrestler());
        s32 idx = 0;
        s32 end_val = max_slots;
        for (;;) {
            bool found = false;
            if (idx != own_slot) {
                const auto w = wrestlers[idx];
                s32 sup = (s32)w.superstar_s();
                if (sup != -1) {
                    u32 cf = (u32)w.control_flags();
                    s32 cf_b1 = (s32)(cf & 2u);
                    if (cf_b1 != 0) {
                        s32 rib1 = (s32)w.run_in_bits() & 2;
                        end_val = max_slots;
                        if (rib1 != 0) {
                            found = true;
                        }
                    }
                }
            }
            if (found) {
                break;
            }
            idx += 1;
            s32 cont = (idx < max_slots) ? 1 : 0;
            if (cont == 0) {
                end_val = max_slots;
                break;
            }
        }
        return idx == end_val;
    };

    // A managed/second wrestler: react to being punished, chase or stand off, or defer to the second-man chooser.
    bool run_block_41 = false;
    P<void> w23 = nm::ai_wrestler_now();
    if (((s32)nm::view::WrestlerView(w23).control_flags() & 1) == 0) {
        run_block_41 = true;
    } else if (!scan_other_run_in((s32)nm::view::WrestlerView(w23).slot())) {
        run_block_41 = true;
    } else {
        P<void> w22 = nm::ai_wrestler_now();
        s32 state = nm::view::WrestlerView(w22).state();
        u32 st_off = (u32)(state - 0x15);
        bool punished_state = false;
        if (st_off < 0x4Fu) {
            switch (state) {
            case 0x15:
            case 0x16:
            case 0x2D:
            case 0x47:
            case 0x49:
            case 0x4B:
            case 0x56:
            case 0x5A:
            case 0x5C:
            case 0x5E:
            case 0x60:
            case 0x63:
                punished_state = true;
                break;
            default:
                break;
            }
        }
        if (punished_state) {
            P<void> ai = nm::ai_record_now();
            s32 af_b2 = (s32)nm::view::AiRecordView(ai).ai_flags() & 4;
            if (af_b2 == 0) {
                P<void> w11 = nm::ai_wrestler_now();
                s32 st2 = nm::view::WrestlerView(w11).state();
                if ((s32)nm::view::AiRecordView(ai).own_last_state() != st2) {
                    s32 cd = (s32)static_cast<u16>(nm::view::AiRecordView(ai).punishment_countdown());
                    nm::view::AiRecordView(ai).own_last_state() = (s16)st2;
                    s32 cd_m1 = cd - 1;
                    nm::view::AiRecordView(ai).punishment_countdown() = (u16)cd_m1;
                    if (cd_m1 & 0x8000) {
                        s32 new_af = (s32)nm::view::AiRecordView(ai).ai_flags() | 4;
                        nm::view::AiRecordView(ai).ai_flags() = (u8)new_af;
                        s32 rnd = native::math_random_0_to_999();
                        P<void> ai2 = nm::ai_record_now();
                        s32 adj = (rnd < 0) ? (rnd + 7) : rnd;
                        s32 new_cd = rnd - ((adj >> 3) * 8);
                        nm::view::AiRecordView(ai2).punishment_countdown() = (s16)new_cd;
                    }
                }
            }
        } else {
            P<void> w12 = nm::ai_wrestler_now();
            P<void> ai20 = nm::ai_record_now();
            nm::view::AiRecordView(ai20).own_last_state() = (s16)nm::view::WrestlerView(w12).state();
        }

        P<void> ai12 = nm::ai_record_now();
        s32 af3 = (s32)nm::view::AiRecordView(ai12).ai_flags();
        s32 af_b3 = af3 & 8;
        s32 af_b2 = af3 & 4;

        bool run_block_38 = false;
        if (af_b3 != 0) {
            f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
            bool clear_chase = (nm::f64_300() < (f64)dist);
            if (!clear_chase) {
                P<void> aw = nm::ai_wrestler_now();
                P<void> at = nm::ai_target_now();
                u32 w82 = (u32)nm::view::WrestlerView(aw).area_bits();
                s32 shared = (s32)(w82 & (u32)nm::view::WrestlerView(at).area_bits());
                s32 masked = shared & 0x7FF;
                clear_chase = (masked == 0);
            }
            if (clear_chase) {
                P<void> ar = nm::ai_record_now();
                s32 new_af = (s32)nm::view::AiRecordView(ar).ai_flags() & 0xF3;
                nm::view::AiRecordView(ar).ai_flags() = (u8)new_af;
            } else {
                run_block_41 = true;
            }
        } else if (af_b2 != 0) {
            auto set_ai_flag_bit3 = [&]() {
                P<void> ai18 = nm::ai_record_now();
                s32 new_af = (s32)nm::view::AiRecordView(ai18).ai_flags() | 8;
                nm::view::AiRecordView(ai18).ai_flags() = (u8)new_af;
            };

            P<void> w13 = nm::ai_wrestler_now();
            u32 slot2 = (u32)static_cast<u16>(nm::view::WrestlerView(w13).slot());
            s32 first_w = nm::first_wrestler();
            s32 opp_a = (s32)((slot2 & 1u) ^ 1u);
            P<void> w5 = P<void>(first_w) + (opp_a * 0x358);
            s32 tslot = nm::view::WrestlerView(w5).target_slot();

            bool matched_a = false;
            if (tslot == (s32)(s16)slot2) {
                f32 d2 = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(w5 + 0x120).a);
                if ((f64)d2 < nm::f64_120_3()) {
                    matched_a = true;
                    s32 cur_t = nm::view::WrestlerView(nm::ai_wrestler_now()).target_slot();
                    if (cur_t != opp_a) {
                        native::ai_press_c_right_when_free();
                    } else {
                        set_ai_flag_bit3();
                    }
                }
            }

            if (!matched_a) {
                s32 opp_b = opp_a | 2;
                s32 fw3 = nm::first_wrestler();
                P<void> w4 = nm::ai_wrestler_now();
                P<void> w6 = P<void>(fw3) + (opp_b * 0x358);
                s32 own_s = (s32)nm::view::WrestlerView(w4).slot();
                s32 tslot2 = nm::view::WrestlerView(w6).target_slot();
                bool matched_b = false;
                if (tslot2 == own_s) {
                    f32 d3 = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(w6 + 0x120).a);
                    if ((f64)d3 < nm::f64_120_4()) {
                        matched_b = true;
                        s32 cur_t = nm::view::WrestlerView(nm::ai_wrestler_now()).target_slot();
                        if (cur_t != opp_b) {
                            native::ai_press_c_right_when_free();
                            return;
                        }
                        set_ai_flag_bit3();
                    }
                }
                if (!matched_b) {
                    run_block_38 = true;
                }
            }
        } else {
            run_block_38 = true;
        }

        if (run_block_38) {
            s32 below_10 = (nm::match_area() < 0xA) ? 1 : 0;
            if (below_10 == 0) {
                P<void> w16 = nm::ai_wrestler_now();
                s32 t5 = nm::view::WrestlerView(w16).target_slot();
                s32 pc = nm::view::WrestlerView(w16).partner_slot_c();
                if (t5 == pc) {
                    native::ai_press_c_right_when_free();
                }
                run_block_41 = true;
            } else {
                native::gea_ai_choose_for_second_man();
            }
        }
    }

    // Run-in wrestlers whose run-in is over also use the second-man chooser at ringside.
    if (!run_block_41) {
        return;
    }

    P<void> w24 = nm::ai_wrestler_now();
    bool check_run_in_2 = false;
    if (((s32)nm::view::WrestlerView(w24).control_flags() & 2) != 0) {
        u32 rib = (u32)nm::view::WrestlerView(w24).run_in_bits();
        s32 rib_b1 = (s32)(rib & 2u);
        if (rib_b1 == 0) {
            check_run_in_2 = true;
        }
    }

    if (check_run_in_2) {
        if (scan_other_run_in((s32)nm::view::WrestlerView(w24).slot())) {
            s32 below_10 = (nm::match_area() < 0xA) ? 1 : 0;
            if (below_10 != 0) {
                native::gea_ai_choose_for_second_man();
                return;
            }
            P<void> w17 = nm::ai_wrestler_now();
            s32 t6 = nm::view::WrestlerView(w17).target_slot();
            s32 pc2 = nm::view::WrestlerView(w17).partner_slot_c();
            if (t6 == pc2) {
                native::ai_press_c_right_when_free();
            }
        }
    }

    // Regular competitors: wait until able to act, then choose by place.
    P<void> ai3 = nm::ai_record_now();
    s32 own_sit = nm::view::AiRecordView(ai3).own_situation();
    bool sit_ready = (own_sit == 1);
    if (!sit_ready) {
        if (own_sit == 0x2B) {
            sit_ready = true;
        }
    }

    if (!sit_ready) {
        s32 st4 = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
        if (st4 < 5 && !(st4 < 3)) {
            if ((s32)nm::view::AiRecordView(ai3).word_5c() >= 0x97) {
                nm::view::AiRecordView(ai3).buttons_pressed() = 0xF00;
            }
        }
        s32 ab = (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits();
        s32 ab_b4 = ab & 0x10;
        if (ab & 8) {
            native::ai_set_plan(static_cast<s32>((ab_b4 != 0) ? 0x8A : 0x88));
        }
    } else {
        bool prefer = false;
        if ((s32)nm::view::AiRecordView(ai3).target_stamina_estimate() < 0x1E) {
            s32 sp_est = (s32)nm::view::AiRecordView(ai3).target_spirit_estimate();
            s32 below_50 = (sp_est < 0x32) ? 1 : 0;
            if (below_50 != 0) {
                s32 slot5 = (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot();
                if (*P<s32>(nm::addr::ai_slot_move_kind + (u32)(slot5 * 4)) != 0) {
                    *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot5) = 1;
                    prefer = true;
                }
            }
        }
        if (!prefer) {
            s32 slot6 = (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot();
            *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot6) = 0;
        }

        P<void> w25 = nm::ai_wrestler_now();
        s32 tag_b7 = (s32)nm::view::WrestlerView(w25).tag_bits() & 0x80;
        s32 w25_state = nm::view::WrestlerView(w25).state();
        if (tag_b7 != 0) {
            if (w25_state == 0x81) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = 0x10;
                return;
            }
        }

        if (w25_state != 0x81) {
            s32 below_10 = (nm::match_area() < 0xA) ? 1 : 0;
            if (below_10 == 0) {
                native::gwm_ai_choose_away_from_ring();
            } else {
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x1) != 0) {
                    native::gwm_ai_choose_in_ring();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x2) != 0) {
                    native::gwm_ai_choose_in_ring();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x4) != 0) {
                    native::gwm_ai_choose_in_ring_target_outside();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x20) != 0) {
                    native::gwm_ai_choose_on_apron_target_outside();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x8) != 0) {
                    native::gce_ai_choose_on_apron_target_in_ring();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x40) != 0) {
                    native::gwm_ai_choose_outside_target_in_ring();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x80) != 0) {
                    native::gwm_ai_choose_outside_target_in_ring();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x10) != 0) {
                    native::sls_ai_choose_both_on_apron();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x2000) != 0) {
                    native::gam_ai_choose_target_on_cage_wall();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x4000) != 0) {
                    native::ai_choose_on_cage_wall_target_in_ring();
                }
                if (((s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x8000) != 0) {
                    native::glc_ai_choose_both_on_cage_wall();
                }
            }

            if ((nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 0x3C0) != 0) {
                s32 t_ab = (s32)nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 0x3C0;
                if (t_ab != 0) {
                    native::ai_choose_with_special_ready_a();
                } else {
                    native::ai_choose_with_special_ready_b();
                }
            } else {
                s32 t_ab = (s32)nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 0x3C0;
                if (t_ab != 0) {
                    native::ai_choose_with_special_ready_c();
                }
            }

            s32 mf_b20 = nm::match_flags() & 0x100000;
            if (mf_b20 != 0) {
                native::gam_ai_choose_in_ladder_match();
            }
            s32 mf_b14 = nm::match_flags() & 0x4000;
            if (mf_b14 != 0) {
                if (native::ai_self_in_with_two_out() != 0) {
                    s32 t_mf0 = (s32)nm::view::WrestlerView(nm::ai_target_now()).match_flags() & 1;
                    if (t_mf0 != 0 &&
                        native::logic_rr_revenge_fighting(static_cast<s32>(nm::view::WrestlerView(nm::ai_target_now()).slot())) == 0) {
                        native::ai_set_plan(0x90);
                    }
                }
            }
        }

        if (nm::match_area() < 0xA) {
            s32 pb8 = (s32)nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x100;
            if (pb8 != 0) {
                native::ai_choose_elsewhere();
            }
        }
    }

    s32 mr_b13 = nm::match_rules() & 0x2000;
    if (mr_b13 == 0) {
        s32 tsit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
        s32 below_15 = (tsit < 0xF) ? 1 : 0;
        if (tsit < 0x15 && below_15 == 0) {
            s32 in_reach = native::ai_object_within_reach();
            if (in_reach != 0) {
                P<void> ai19 = nm::ai_record_now();
                nm::view::AiRecordView(ai19).buttons_pressed() = 2;
                nm::view::AiRecordView(ai19).buttons_held() = 2;
            }
        }
    }
}

// Host-buffer mirror of gam_find_part_option: searches the part's page text file for `id`
// and writes the group index, two extra bytes and option name into `out` (or -1, 0 and
// the error label at out + 2 if not found).
static void glc2_find_part_option_host(s32 part, s32 id, u8* out, size_t cap) {
    u32 file_base = (u32)native::qcs_load_page_text_file((s32)*P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2)));
    s32 group_count = nm::view::DataTableHeaderView(file_base).count_byte();
    u32 cur = file_base + 0xAu;

    u32 source = 0u;
    size_t dst_off = 0u;
    s32 copy_len = 0;
    bool found = false;

    for (s32 i = 0; i < group_count && !found; ++i) {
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
            u32 extra0 = nm::view::PartColourPairView(scan).col_a();
            u32 extra1 = nm::view::PartColourPairView(scan).col_b();
            cur = scan + 3u;

            if ((s32)(item_id & 0xFFu) == id) {
                out[0] = static_cast<u8>((s8)i);
                out[1] = (u8)extra0;
                out[2] = (u8)extra1;
                copy_len = native::str_length((s32)name_ptr);
                source = name_ptr;
                dst_off = 3u;
                found = true;
                break;
            }
        }
    }

    if (!found) {
        if (native::caw_find_option_host(part, (u8)(id & 0xFF), out, cap)) return;
        out[0] = static_cast<u8>(-1);
        out[1] = 0u;
        copy_len = native::str_length((s32)nm::addr::text_error2);
        source = nm::addr::text_error2;
        dst_off = 2u;
    }

    size_t max_copy = (dst_off < cap) ? (cap - dst_off - 1u) : 0u;
    size_t n = ((size_t)copy_len < max_copy) ? (size_t)copy_len : max_copy;
    for (size_t k = 0; k < n; ++k) {
        out[dst_off + k] = *P<u8>(source + (u32)k);
    }
    if (dst_off + n < cap) {
        out[dst_off + n] = 0u;
    }
}

// func_80115A38 (part_edit_page_enter)
// Enters the parts page of the wrestler editor: copies the working looks, builds the row
// widgets for the current part (names, option values, colour marker rows), sets up the colour
// bars and hint icons, and positions the preview model for the part being edited.
void glc2_part_edit_page_enter(P<void> editor) {
    s32 part_name_texts[23];
    s32 part_looks_slots[23];
    u8 opt_buf[0x40];
    s32 row = 0;
    s32 shown_row = 0;

    for (s32 i = 0; i < 23; ++i) {
        part_name_texts[i] = *P<s32>(nm::addr::part_edit_part_name_texts + (u32)(i * 4));
        part_looks_slots[i] = *P<s32>(nm::addr::part_edit_looks_slot_table + (u32)(i * 4));
    }

    {
        u32 preview_actors = (u32)static_cast<s32>(nm::view::EditorStateView(editor).actors());
        s32 ed_sup = nm::view::EditorStateView(editor).superstar();
        s32 ed_cos = nm::view::EditorStateView(editor).costume();
        native::caw_editor_ensure_open(ed_sup, ed_cos, preview_actors + 0x2AFu, false);
        u32 looks_to = editor.a + 0x2B6u;
        u32 looks_from = preview_actors + 0x2AFu;
        u32 looks_from_end = preview_actors + 0x2DFu;
        u32 copied_word = (looks_from | looks_to) & 3u;
        if (copied_word != 0u) {
            do {
                u32 p = glc2_lwl(copied_word, looks_from);
                copied_word = glc2_lwr(p, looks_from + 3u);
                u32 w4 = glc2_unaligned_load32(looks_from + 4u);
                u32 w8 = glc2_unaligned_load32(looks_from + 8u);
                u32 wc = glc2_unaligned_load32(looks_from + 0xCu);
                glc2_unaligned_store32(looks_to, copied_word);
                glc2_unaligned_store32(looks_to + 4u, w4);
                glc2_unaligned_store32(looks_to + 8u, w8);
                glc2_unaligned_store32(looks_to + 0xCu, wc);
                looks_from += 0x10u;
                looks_to += 0x10u;
            } while (looks_from != looks_from_end);
        } else {
            do {
                copied_word = *P<u32>(looks_from);
                u32 w4 = nm::view::CostumeLooksChunkView(looks_from).w4_u();
                u32 w8 = nm::view::CostumeLooksChunkView(looks_from).w8_u();
                u32 wc = nm::view::CostumeLooksChunkView(looks_from).w12_u();
                *P<u32>(looks_to) = copied_word;
                nm::view::CostumeLooksChunkView(looks_to).w4_u() = w4;
                nm::view::CostumeLooksChunkView(looks_to).w8_u() = w8;
                nm::view::CostumeLooksChunkView(looks_to).w12_u() = wc;
                looks_from += 0x10u;
                looks_to += 0x10u;
            } while (looks_from != looks_from_end);
        }
        u32 p2 = glc2_lwl(copied_word, looks_from);
        u32 last_word = glc2_lwr(p2, looks_from + 3u);
        u32 w4 = glc2_unaligned_load32(looks_from + 4u);
        u32 w8 = glc2_unaligned_load32(looks_from + 8u);
        s8 bc = nm::view::CostumeLooksChunkView(looks_from).b12();
        glc2_unaligned_store32(looks_to, last_word);
        glc2_unaligned_store32(looks_to + 4u, w4);
        glc2_unaligned_store32(looks_to + 8u, w8);
        nm::view::CostumeLooksChunkView(looks_to).b12() = bc;
        s8 bd = nm::view::CostumeLooksChunkView(looks_from).b13();
        s8 be = nm::view::CostumeLooksChunkView(looks_from).b14();
        nm::view::CostumeLooksChunkView(looks_to).b13() = bd;
        nm::view::CostumeLooksChunkView(looks_to).b14() = be;
    }

    // Slide the page box in and find which option list the current body part uses.
    native::hfs_glide_page_box_to(0, 0x32, 0x140, 0x9D);

    {
        s32 pa2 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        s32 id = (s32)nm::view::SceneActorView(pa2).wanted_upper_body();
        shown_row = 0;
        glc2_find_part_option_host(0xC, id, opt_buf, sizeof(opt_buf));
        u32 b2 = (u32)opt_buf[2];
        row = 0;
        s32 pa3 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        s32 list_ptr = *P<s32>(nm::addr::part_edit_upper_body_choice_lists + (u32)((s32)(b2 & 0xFu) * 4));
        nm::ref<s32>(nm::addr::part_edit_upper_body_choice_list) = list_ptr;

        s32 id2 = (s32)static_cast<s8>(nm::view::SceneActorView(pa3).wanted_ring_attire());
        glc2_find_part_option_host(0xB, id2, opt_buf, sizeof(opt_buf));
        u32 b2_2 = (u32)opt_buf[2];
        s32 pa4 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        s32 list_ptr2 = *P<s32>(nm::addr::part_edit_ring_attire_choice_lists + (u32)((s32)(b2_2 & 0xFu) * 4));
        nm::ref<s32>(nm::addr::part_edit_ring_attire_choice_list) = list_ptr2;

        s32 id3 = (s32)nm::view::SceneActorView(pa4).wanted_entrance_attire();
        glc2_find_part_option_host(0x13, id3, opt_buf, sizeof(opt_buf));
        u32 b2_3 = (u32)opt_buf[2];
        s32 pa5 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        s32 list_ptr3 = *P<s32>(nm::addr::part_edit_entrance_attire_choice_lists + (u32)((s32)(b2_3 & 0xFu) * 4));
        nm::ref<s32>(nm::addr::part_edit_entrance_attire_choice_list) = list_ptr3;

        s32 looks_id = (s32)static_cast<s8>(nm::view::SceneActorView(pa5).wanted_looks());
        glc2_find_part_option_host(4, looks_id, opt_buf, sizeof(opt_buf));
    }

    {
        u32 opt_b1 = (u32)opt_buf[1];
        s32 pkind = nm::page_kind();
        s32 part_id = pkind - 4;
        nm::part_edit_body_option_kind() = (s32)opt_b1;
        nm::part_edit_part() = part_id;
        native::gwm_menu_widget_command(1, part_id, 0x10, 2, 0, 1);

        s32 cur_part = nm::part_edit_part();
        native::gwm_widget_glide_to(1, cur_part, 5, 80.0f, 70.0f, 0);
    }

    // Reset the page list widget range and the part edit selections.
    nm::page_list_widget() = 0x12;
    nm::page_list_last_widget() = 0x11;
    nm::part_edit_looks_value() = -1;
    nm::part_edit_second_colour() = -1;
    nm::part_edit_option_first() = -1;
    nm::part_edit_option_second() = -1;
    nm::part_edit_marker_row_widget() = -1;
    nm::part_edit_second_marker_row_widget() = -1;

    s32 row_y = 0x55;
    s32 row_widget_first = 0x12;

    // One row per entry (up to 5): special rows (decision, marker rows) or a regular part row with its value text.
    do {
        s32 cur_part = nm::part_edit_part();
        s32 part_4 = *P<s32>(nm::addr::part_edit_row_parts + (u32)(cur_part * 0x14) + (u32)(row * 4));
        u32 part_p1 = (u32)(part_4 + 1);

        bool do_regular_part = false;
        if (part_p1 < 0x20u) {
            switch (part_4) {
            case 30: {
                native::gla_make_text_and_picture_widget(1, row_widget_first, 0x3E, row_y, 0xA, 0xC, (s32)kAddrTextDecision2, 5, 0, 0, 0x40, 0x10, 0x4A24, 0x4A23, -1, -1);
                native::gwm_menu_widget_command(1, row_widget_first, 0x10, 0xA, 0, 0);
                s32 next_last = nm::page_list_last_widget() + 1;
                nm::page_list_last_widget() = next_last;
                break;
            }
            case 27: {
                native::gla_make_picture_widget(1, row_widget_first, 0x50, row_y, 0x64, 0x10, 0x4A14, 0x4A13, -1, -1, 0);
                native::gwm_make_marker_row_widget(1, 0x1C, 0x50, row_y, 8, row_widget_first, -1);
                s32 last = nm::page_list_last_widget();
                nm::part_edit_marker_row_widget() = row_widget_first;
                s32 next_last = last + 1;
                nm::page_list_last_widget() = next_last;
                break;
            }
            case 28: {
                native::gla_make_picture_widget(1, row_widget_first, 0x50, row_y, 0x64, 0x10, 0x4A14, 0x4A13, -1, -1, 0);
                native::gwm_make_marker_row_widget(1, 0x1C, 0x50, row_y, 0xC, row_widget_first, -1);
                s32 last = nm::page_list_last_widget();
                nm::part_edit_marker_row_widget() = row_widget_first;
                s32 next_last = last + 1;
                nm::page_list_last_widget() = next_last;
                break;
            }
            case 29: {
                native::gla_make_picture_widget(1, row_widget_first, 0x50, row_y, 0x64, 0x10, 0x4A14, 0x4A13, -1, -1, 0);
                native::gwm_make_marker_row_widget(1, 0x1D, 0x50, row_y, 0xC, row_widget_first, -1);
                s32 last = nm::page_list_last_widget();
                nm::part_edit_second_marker_row_widget() = row_widget_first;
                s32 next_last = last + 1;
                nm::page_list_last_widget() = next_last;
                break;
            }
            case -1:
                break;
            default:
                do_regular_part = true;
                break;
            }
        } else {
            do_regular_part = true;
        }

        if (do_regular_part) {
            s32 name_word = part_name_texts[part_4 - 4];
            native::gla_make_text_and_picture_widget(1, row_widget_first, 0x46, row_y, 8, 0xC, name_word, 5, 0, 1, 0x50, 0xA, 0x4A12, 0x4A11, -1, -1);
            native::gwm_menu_widget_command(1, row_widget_first, 0x10, 0xA, 0, 0);

            s32 looks_idx = part_looks_slots[part_4 - 4];
            s32 pa6 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
            s32 id4 = (s32)*P<s8>(P<void>((looks_idx * 3) + pa6) + 0x2AF);

            u32 pm4 = (u32)(part_4 - 4);
            if (pm4 < 0x17u) {
                switch (part_4) {
                case 4:
                case 21: {
                    s32 li = part_looks_slots[part_4 - 4];
                    s32 pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                    s32 lb1 = (s32)*P<s8>(P<void>((li * 3) + pa) + 0x2B0);
                    nm::part_edit_looks_value() = lb1;
                    break;
                }
                case 10:
                case 14:
                case 15:
                case 23:
                case 25: {
                    s32 li = part_looks_slots[part_4 - 4];
                    s32 pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                    s32 lb1 = (s32)*P<s8>(P<void>((li * 3) + pa) + 0x2B0);
                    nm::part_edit_looks_value() = lb1;
                    native::qcs_split_option_number((s32)nm::addr::part_edit_looks_value, (s32)nm::addr::part_edit_option_first);
                    break;
                }
                case 24:
                case 26: {
                    s32 li = part_looks_slots[part_4 - 4];
                    s32 pa = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                    s32 lb1 = (s32)*P<s8>(P<void>((li * 3) + pa) + 0x2B0);
                    nm::part_edit_second_colour() = lb1;
                    native::qcs_split_option_number((s32)nm::addr::part_edit_second_colour, (s32)nm::addr::part_edit_option_second);
                    break;
                }
                case 11:
                case 12:
                case 18:
                case 19: {
                    s32 li4 = part_looks_slots[part_4 - 4];
                    s32 pa10 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                    nm::part_edit_looks_value() = (s32)*P<s8>(P<void>((li4 * 3) + pa10) + 0x2B0);
                    s32 pa11 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                    s32 lb2 = (s32)*P<s8>(P<void>((li4 * 3) + pa11) + 0x2B1);
                    nm::part_edit_second_colour() = lb2;
                    native::qcs_split_option_number((s32)nm::addr::part_edit_looks_value, (s32)nm::addr::part_edit_option_first);
                    native::qcs_split_option_number((s32)nm::addr::part_edit_second_colour, (s32)nm::addr::part_edit_option_second);
                    break;
                }
                default:
                    break;
                }
            }

            glc2_find_part_option_host(part_4, id4, opt_buf, sizeof(opt_buf));
            s32 row_widget = shown_row + 0x17;
            native::gla_make_text_and_picture_widget_host(1, row_widget, 0xA0, row_y, 0xA, 0xC, opt_buf + 3, 5, 0, 1, 0x50, 0xA, 0x4A10, 0x4A0F, row_widget_first, -1);
            native::gwm_menu_widget_command(1, row_widget, 0x10, 0xA, 0, 0);

            s32 next_last = nm::page_list_last_widget() + 1;
            shown_row += 1;
            nm::page_list_last_widget() = next_last;
        }

        row_y += 0x14;
        row_widget_first += 1;
        row += 1;
    } while (row < 5);

    // Record the row count and create the two shaded highlight boxes.
    {
        s32 last = nm::page_list_last_widget();
        s32 first = nm::page_list_widget();
        s32 count = (last - first) + 1;
        nm::parameter_points_left() = count;
        native::gwm_make_shaded_box_widget(1, 0x1E, 0, 0, 9, 0xD, (s32)nm::addr::part_edit_box_colours, -1, -1);
        native::gwm_make_shaded_box_widget(1, 0x1F, 0, 0, 9, 0xD, (s32)nm::addr::part_edit_box_colours, -1, -1);
    }

    // Update the colour bars and place the colour markers.
    {
        s32 first2 = nm::part_edit_option_first();
        s32 second = nm::part_edit_option_second();
        s32 pkind = nm::page_kind();
        s32 mrow1 = nm::part_edit_marker_row_widget();
        s32 mrow2 = nm::part_edit_second_marker_row_widget();
        s32 shown_bars = native::cfg_update_part_colour_bars((s32)editor.a, pkind, first2, second, mrow1, mrow2);

        s32 pkind2 = nm::page_kind();
        s32 lv = nm::part_edit_looks_value();
        s32 sc = nm::part_edit_second_colour();
        nm::part_edit_colour_bars_shown() = (s8)shown_bars;
        s32 which = shown_bars & 0xFF;
        native::gam_place_part_colour_markers(pkind2, lv, sc, which);
    }

    // Title picture, hint icons and the brightness label.
    native::gla_make_picture_widget(0, 0xA, 0x46, 0x55, 0x78, 0x1A, 0x4A02, 0x4A01, -1, -1, 1);

    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);

    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);

    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    native::gla_make_picture_widget(1, 0x20, 0xF0, 0xDA, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);

    native::gwm_menu_widget_command(1, 0x20, 5, 0x10E, 0, 0);

    native::gla_make_picture_widget(1, 0x22, 0xDC, 0xDA, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);

    native::gla_make_picture_widget(1, 0x23, 0xED, 0xD9, 0x10, 0x10, 0x49E8, 0x49E7, -1, -1, 0);

    native::gwm_menu_widget_command(1, 0x23, 5, 0xB4, 0, 0);

    native::gwm_make_text_widget(1, 0x24, 0x113, 0xDA, 8, 0x10, (s32)nm::addr::text_brightness, 5, -1, -1);

    // Put the cursor on the first row and move the preview model to that part's viewing position.
    nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = 0;
    s32 cur_part3 = nm::part_edit_part();
    s32 cursor = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
    shown_row = cursor;

    P<s32> part_at(nm::addr::part_edit_row_parts + (u32)(cur_part3 * 0x14) + (u32)(shown_row * 4));
    s32 camera_part;
    do {
        camera_part = *part_at;
        part_at -= 4;
    } while (((u32)(camera_part - 0x1B) < 2u) || (camera_part == 0x1D));

    if (camera_part != 0x1E) {
        s32 cam_off = camera_part * 0x10;
        P<void> pa12(static_cast<s32>(nm::view::EditorStateView(editor).actors()));
        s32 nx = *P<s32>(nm::addr::part_edit_actor_place_x + (u32)cam_off);
        s32 ny = *P<s32>(nm::addr::part_edit_actor_place_y + (u32)cam_off);
        s32 nz = *P<s32>(nm::addr::part_edit_actor_place_z + (u32)cam_off);
        s32 nf = *P<s32>(nm::addr::part_edit_actor_place_facing + (u32)cam_off);
        nm::view::SceneActorView(pa12).x_i() = nx;
        nm::view::SceneActorView(pa12).y_i() = ny;
        nm::view::SceneActorView(pa12).z_i() = nz;
        nm::view::SceneActorView(pa12).facing() = nf;
    }

    nm::view::EditorStateView(editor).actor_draw_flags() = 4;
    *P<s32>(nm::addr::menu_scroll_state) = 0;
    nm::page_input_delay() = 0xA;
    *P<s8>(nm::addr::part_edit_auto_step_flag) = 0;
}

} // namespace native
