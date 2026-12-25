// native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler combat states,
// AI planners, menu/bracket/keyboard helpers, model/effect routines, audio channel
// steppers, and pak/printf utilities (Batch 96: 80 functions, prefix: gwm_).
//
// Overview: 80 larger routines from across the game, in no particular order:
//   - Wrestler state handlers (wrestler_state_NN_*): one frame of a given wrestler state.
//   - CPU opponent logic: ai_choose_* pick a plan from the situation, ai_plan_NN_* carry a
//     plan out step by step by setting the CPU's stick and button inputs.
//   - Menu building blocks: widget constructors and commands, bracket/seeding/keyboard input.
//   - Models and effects: building a wrestler model from looks, match objects, ropes.
//   - System helpers: sound player tick, Controller Pak files, printf number formatting.

#include <bit>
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
#include "native_printf.h"
#include "native_caw.h"
#include "native_logic_rumble.h"
#include "native_weapons.h"
#include "../crowd_brawl_layout.h"

extern "C" {
void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_800EC484(uint8_t* rdram, recomp_context* ctx); // turn_to_nearest_wrestler
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
void func_800EDCF4(uint8_t* rdram, recomp_context* ctx); // start_area_change
void func_80139F10(uint8_t* rdram, recomp_context* ctx); // check_dive_contact
void func_8013F820(uint8_t* rdram, recomp_context* ctx); // corner_group_free
void func_80141D70(uint8_t* rdram, recomp_context* ctx); // knock_match_object
void osGetCount_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
}

namespace native {

namespace {
// Saves a general-purpose register on construction and restores it on scope exit.
struct gwm_keep_gpr {
    gpr& r;
    gpr was;
    explicit gwm_keep_gpr(gpr& reg) : r(reg), was(reg) {}
    ~gwm_keep_gpr() { r = was; }
};

// Host-buffer helper mirroring ssd_pfs_free_blocks.
s32 gwm_pfs_free_blocks_host(P<void> pfs, s32& bytes_free) {
    u8 inode[0x100];
    const u32 p = pfs.a;
    if ((nm::view::OSPfsView(p).status() & 1) == 0) {
        return 5;
    }
    s32 status = native::sls_pfs_check_id(static_cast<s32>(p));
    if (status != 0) {
        return status;
    }
    s32 free_pages = 0;
    const u8 banks = nm::view::OSPfsView(p).banks();
    for (u32 bank = 0; bank < banks; ++bank) {
        status = native::maf_pfs_rw_inode_host(pfs, inode, 0, bank);
        if (status != 0) {
            return status;
        }
        s32 page = (bank == 0u) ? nm::view::OSPfsView(p).inode_start_page() : 1;
        for (; page < 0x80; ++page) {
            const u16 entry = static_cast<u16>((static_cast<u16>(inode[page * 2]) << 8) | static_cast<u16>(inode[page * 2 + 1]));
            if (entry == 3u) {
                ++free_pages;
            }
        }
    }
    bytes_free = free_pages << 8;
    return 0;
}

// Host-buffer helper mirroring agm_pfs_declare_pages.
s32 gwm_pfs_declare_pages_host(P<void> pfs, u8 inode[0x100], s32 page_count, s32& first_page, u8 bank,
                               s32& declared, s32& last_page) {
    const s32 start = (bank == 0u) ? nm::view::OSPfsView(pfs).inode_start_page() : 1;
    s32 page = start;
    while (page < 0x80 && ((static_cast<u16>(inode[page * 2]) << 8) | static_cast<u16>(inode[page * 2 + 1])) != 3u) {
        page += 1;
    }
    if (page == 0x80) {
        first_page = -1;
        return 0;
    }
    declared = 1;
    s32 prev = page;
    const s32 first = page;
    s32 cur = prev + 1;
    if (page_count > 1 && cur < 0x80) {
        do {
            if (((static_cast<u16>(inode[cur * 2]) << 8) | static_cast<u16>(inode[cur * 2 + 1])) == 3u) {
                inode[prev * 2] = bank;
                inode[prev * 2 + 1] = static_cast<u8>(cur);
                prev = cur;
                declared += 1;
            }
            cur += 1;
        } while (declared < page_count && cur < 0x80);
    }
    first_page = first;
    if (cur == 0x80 && declared < page_count) {
        last_page = prev;
    } else {
        inode[prev * 2] = 0u;
        inode[prev * 2 + 1] = 1u;
        last_page = 0;
    }
    return 0;
}

// Host-array helper mirroring hfs_draw_text_box_lines.
void gwm_draw_text_box_lines_host(u32& gfx, const s32* lines, s32 count) {
    s32 y = 0x68 - count * 0x10;
    for (s32 i = 0; i < count; ++i) {
        const P<void> pic(lines[i]);
        const s32 w = nm::view::TextTextureView(pic).pitch();
        const s32 h = nm::view::TextTextureView(pic).height();
        const s32 x = (0x1E0 - w) / 2;
        native::htm_draw_image_in_tiles_dl(gfx, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, x, y, w, h, w, h);
        y += 0x10;
    }
}

// Host-array helper mirroring agm_draw_text_lines_typed.
s32 gwm_draw_text_lines_typed_host(u32& gfx, const s32* lines, s32 x, s32 y, s32 count, s32 shown, s32 centre) {
    s32 cur_x = x;
    s32 cur_y = y;
    s32 chars = 0;
    for (s32 i = 0; i < count; ++i) {
        const u32 ln = static_cast<u32>(lines[i]);
        if (shown >= chars) {
            if (centre != 0) {
                cur_x = (0x1E0 - nm::view::TextRequestView(ln).width()) / 2;
            }
            s32 w;
            if ((chars + static_cast<s32>(nm::view::TextRequestView(ln).length())) < shown) {
                w = nm::view::TextRequestView(ln).width();
            } else {
                w = native::misc_measure_text(nm::view::TextRequestView(ln).text(), static_cast<s32>(nm::view::TextRequestView(ln).flags()), static_cast<s32>((shown - chars) + 1)) & 0xFFFF;
            }
            const s32 h = nm::view::TextRequestView(ln).height();
            native::htm_draw_image_in_tiles_dl(gfx, nm::view::TextRequestView(ln).style(), 0, cur_x, cur_y, static_cast<s32>(nm::view::TextRequestView(ln).width()), h, w, h);
        }
        chars += static_cast<s32>(*P<u16>(ln + 0x14u));
        cur_y += 0x10;
    }
    return chars;
}

// Saves a float register's raw bits on construction and restores them on scope exit.
struct gwm_keep_f32 {
    uint32_t& bits;
    uint32_t was;
    explicit gwm_keep_f32(uint32_t& b) : bits(b), was(b) {}
    ~gwm_keep_f32() { bits = was; }
};
} // namespace

// func_8012EF7C (init_tournament_entrants)
// Prepares the entrant list for the next tournament stage. A fresh tournament gets default
// standings and picks; later stages collect the entrants whose standing matches the round
// (two for a final-type round, all matching ones otherwise). If nobody qualifies the
// tournament is marked finished.
void gwm_init_tournament_entrants(void) {
    s32 count = 0;
    s32 kind_low = nm::tournament_kind() & 0x7F;
    // New tournament: default standings, order and placeholder picks.
    if (kind_low == 0) {
        if ((s32)nm::entrant_count() > 0) {
            s32 i = 0;
            do {
                *P<s8>(nm::addr::entrant_standings + (u32)i) = 0xF;
                *P<s8>(nm::addr::entrant_order + (u32)i) = (s8)i;
                i += 1;
            } while (i < (s32)nm::entrant_count());
        }
        s32 match_type = nm::match_type();
        s32 pick_count = nm::entrant_count();
        if ((match_type & 2) != 0) {
            pick_count *= 2;
        }
        if (pick_count > 0) {
            s32 j = 0;
            do {
                s32 superstar = native::roster_ord_to_id(1);
                native::sh_set_pick(j, static_cast<s32>(superstar), 0);
                j += 1;
            } while (j < pick_count);
        }
        return;
    }

    if (kind_low == 0x40) {
        nm::entrant_count() = 2;
        return;
    }

    // Later round: which standing value qualifies, and whether it is a two-entrant round.
    s32 standing_filter = -1;
    switch (kind_low) {
    case 17: standing_filter = 2; count = 2; break;
    case 18: standing_filter = 4; break;
    case 19: standing_filter = 6; count = 2; break;
    case 20: standing_filter = 8; break;
    case 21: standing_filter = 0xA; count = 2; break;
    default: standing_filter = -1; break;
    }

    // Two-entrant round: find the two entrants with that standing.
    if (count == 2) {
        s32 mode_number = nm::mode_number();
        nm::bracket_entrant_b() = -1;
        nm::bracket_entrant_a() = -1;
        if (mode_number > 0) {
            s32 limit = nm::mode_number();
            for (s32 k = 0; k < limit; ++k) {
                if ((s32)*P<u8>(nm::addr::entrant_standings + (u32)k) == standing_filter) {
                    if (nm::bracket_entrant_a() >= 0) {
                        nm::bracket_entrant_b() = (s16)k;
                        break;
                    }
                    nm::bracket_entrant_a() = (s16)k;
                }
            }
        }
        if (nm::bracket_entrant_a() < 0 || nm::bracket_entrant_b() < 0) {
            count = 0;
        }
    } else {
        // Otherwise gather every qualifying entrant (and partner, for tag) into the picks.
        u32 idx = 0;
        if ((s32)nm::mode_number() > 0) {
            s32 partner_slot = (count * 2) + 1;
            u32 order_ptr = nm::addr::entrant_order + (u32)count;
            do {
                if (standing_filter < 0 || (s32)*P<u8>(nm::addr::entrant_standings + idx) == standing_filter) {
                    u32 entry_idx;
                    if ((nm::tournament_kind() & 0x80) != 0) {
                        entry_idx = *P<u8>(order_ptr);
                    } else {
                        *P<u8>(order_ptr) = (u8)idx;
                        entry_idx = idx & 0xFFu;
                    }
                    u32 superstar;
                    u32 costume;
                    s32 pick_slot;
                    if ((nm::match_type() & 2) != 0) {
                        s32 off = (s32)(entry_idx * 0x18u);
                        native::sh_store_pick(count * 2, (s32)*P<u16>(nm::addr::tournament_entry_superstars + (u32)off), (s32)*P<u8>(nm::addr::tournament_entry_costumes + (u32)off));
                        superstar = *P<u16>(nm::addr::tournament_entry_partner_superstars + (u32)off);
                        costume = *P<u8>(nm::addr::tournament_entry_partner_costumes + (u32)off);
                        pick_slot = partner_slot;
                    } else {
                        s32 off = (s32)(entry_idx * 0x18u);
                        superstar = *P<u16>(nm::addr::tournament_entry_superstars + (u32)off);
                        costume = *P<u8>(nm::addr::tournament_entry_costumes + (u32)off);
                        pick_slot = count;
                    }
                    partner_slot += 2;
                    native::sh_store_pick(pick_slot, (s32)superstar, (s32)costume);
                    order_ptr += 1u;
                    count += 1;
                }
                idx += 1u;
            } while ((s32)idx < (s32)nm::mode_number());
        }
        if (count == 2) {
            s32 b = nm::entrant_order_1();
            nm::bracket_entrant_a() = (s16)nm::entrant_order();
            nm::bracket_entrant_b() = (s16)b;
        }
    }

    // Nobody left to play: close the tournament and settle the remaining standings.
    if (count == 0) {
        s32 mode_number = nm::mode_number();
        nm::tournament_kind() = 0x40;
        nm::entrant_count() = 2;
        nm::bracket_entrant_b() = -1;
        nm::bracket_entrant_a() = -1;
        if (0 < mode_number) {
            s32 i = 0;
            u32 p = nm::addr::entrant_standings;
            do {
                if ((u32)(*P<u8>(p) - 0xBu) < 3u) {
                    *P<u8>(p) = 0xEu;
                }
                i += 1;
                p += 1u;
            } while (i < (s32)nm::mode_number());
        }
    } else {
        nm::entrant_count() = (s16)count;
    }
}

// func_8012835C (steer_grapple_pair_by_stick)
// Lets the attacker steer a held opponent with the stick during a grapple. After the stick
// has been held for 7 frames the pair either turns and walks as a unit (free grapple) or
// slides sideways along the ropes (rope grapples), staying out of walls.
void gwm_steer_grapple_pair_by_stick(P<void> step, P<void> offset) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    // Wait until a direction has been held long enough to count as steering.
    if ((nm::view::WrestlerView(his_record).state_counter() & 2u) == 0) {
        if ((nm::view::StepContextView(step).controls_held() & 0xF00u) == 0) {
            nm::view::WrestlerView(his_record).flight_frames() = 0u;
        } else {
            u32 next_frames = (u32)static_cast<u16>(nm::view::WrestlerView(his_record).flight_frames()) + 1u;
            nm::view::WrestlerView(his_record).flight_frames() = (u16)next_frames;
            if ((s32)(s16)next_frames >= 7) {
                u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr2).state_counter() = (u16)(nm::view::WrestlerView(hr2).state_counter() | 2u);
            }
        }
        if ((nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).state_counter() & 2u) == 0) {
            return;
        }
    }

    u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 grab_flags = nm::view::WrestlerView(hr3).grab_flags();
    // Free grapple: turn the pair toward the stick, or step forward/back along the facing.
    if ((grab_flags & 0x800) != 0) {
        s32 dir = native::ctrl_dpad_direction_8((s32)nm::view::StepContextView(step).controls_held());
        s32 length;
        if (dir != 0) {
            s32 b = *P<s32>(nm::addr::stick_angles + (u32)(dir * 4));
            s32 a = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing();
            s32 diff = native::math_angle_difference(a, b);
            if (native::math_iabs(diff) >= 0xE4 &&
                native::math_iabs(diff) < 0x71D) {
                s32 turn = (diff < 0) ? -0x2D : 0x2D;
                s32 nf1 = native::math_add_angles(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing(), turn);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing() = nf1;
                s32 nf2 = native::math_add_angles(nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing(), turn);
                nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing() = nf2;
                s32 angle = nm::view::GrappleOffsetRecView(offset).w10();
                length = 0;
                nm::view::GrappleOffsetRecView(offset).w10() = native::math_add_angles(angle, turn);
            } else {
                length = (s32)0xC0000000u;
                if (native::math_iabs(diff) < 0x400) {
                    length = 0x40000000;
                }
            }
        } else {
            length = 0;
        }
        const nm::Vec3f tgt_origin = native::math_read_vec3(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a) + 0xFCu);
        const nm::Vec3f grapple_off = native::math_read_vec3(offset.a);
        nm::Vec3f target_pos{};
        native::math_rotate_offset_xz_native(&tgt_origin, grapple_off, nm::view::GrappleOffsetRecView(offset).w10(), target_pos);
        target_pos.y = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).y();
        nm::Vec3f move_delta = native::math_vec3_sub_native(
            native::math_read_vec3(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0xFCu),
            target_pos);
        native::qcs_move_wrestler_by_vec((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), move_delta);
        move_delta = native::math_vector_from_angle_native(
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing(),
            nm_arg<f32>(length));
        native::qcs_move_wrestler_by_vec((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), move_delta);
        native::qcs_move_wrestler_by_vec((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a), move_delta);
        s32 bits = native::core_push_out_of_walls_carrying((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), (s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x40800000, 0xFFFFE);
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).apron_stick_bits() = (s16)bits;
        return;
    }

    // Against the ropes: slide left or right along the rope line for the current zone.
    if ((grab_flags & 0x600) != 0) {
        s32 zone = ((grab_flags & 0x200) != 0)
            ? nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).zone_index()
            : nm::view::WrestlerView(hr3).zone_index();
        s32 off = zone * 2;
        nm::Vec3f move_delta{0.0f, 0.0f, 0.0f};
        u32 held = nm::view::StepContextView(step).controls_held();
        bool reload_held = true;
        if ((*P<u16>(nm::addr::grapple_rope_slide_masks_a + (u32)off) & held) != 0) {
            switch (zone) {
            case 0: move_delta.x = 2.0f; break;
            case 1: move_delta.z = -2.0f; break;
            case 2: move_delta.x = -2.0f; break;
            case 3: move_delta.z = 2.0f; break;
            default:
                if (zone < 0) {
                    reload_held = false;
                }
                break;
            }
        }
        if (reload_held) {
            held = nm::view::StepContextView(step).controls_held();
        }
        if ((*P<u16>(nm::addr::grapple_rope_slide_masks_b + (u32)off) & held) != 0) {
            switch (zone) {
            case 0: move_delta.x = -2.0f; break;
            case 1: move_delta.z = 2.0f; break;
            case 2: move_delta.x = 2.0f; break;
            case 3: move_delta.z = -2.0f; break;
            default: break;
            }
        }
        native::qcs_move_wrestler_by_vec((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), move_delta);
        native::qcs_move_wrestler_by_vec((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a), move_delta);
        u32 w1, w2;
        if ((nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() & 0x200) != 0) {
            w1 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        } else {
            w1 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        }
        native::core_push_out_of_walls_carrying((s32)w1, (s32)w2, 0, 0x40800000, 0xFFFFE);
    }
}

// func_8013F2B4 (try_tag_partner_save)
// Tag match: on C-Left, lets the partner on the apron come in to break up a pin or
// submission on his team-mate. Checks reach, rules and that the hold can be broken, then
// puts him in the save state (0xA6 or 0xA7). Returns 1 if the save started.
s32 gwm_try_tag_partner_save(P<void> step) {
    // Preconditions: button, same area, tag partner, target pinned or held, within reach.
    if ((nm::view::StepContextView(step).controls_held() & 2u) == 0) {
        return 0;
    }
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 target_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    if (((nm::view::WrestlerView(his_record).area_bits() & nm::view::WrestlerView(target_record).area_bits()) & 0x3C5u) == 0) {
        return 0;
    }
    if ((nm::view::WrestlerView(his_record).control_flags() & 4u) == 0) {
        return 0;
    }
    u16 target_flags_80 = nm::view::WrestlerView(target_record).flags_80();
    if ((target_flags_80 & 0xC0u) == 0 || (target_flags_80 & 0x600u) != 0) {
        return 0;
    }

    u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 tr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 reach = native::agm_within_reach((s32)hr2, (s32)tr2, 200.0f, 0, 0);
    if (reach == 0) {
        u32 tr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 tslot = nm::view::WrestlerView(tr3).target_slot();
        u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 reach2 = native::agm_within_reach((s32)hr3, (s32)(nm::addr::wrestler_records + (u32)(tslot * 0x358)), 200.0f, 0, 0);
        if (reach2 == 0) {
            return 0;
        }
    }

    if ((nm::match_rules() & 0x4000) == 0) {
        u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 bit0 = nm::view::WrestlerView(hr4).area_bits() & 1u;
        if (bit0 == 0) {
            return 0;
        }
    }

    u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 tslot2 = nm::view::WrestlerView(wrestler).target_slot();
    u8 cf2 = nm::view::WrestlerView(wrestler).control_flags();
    u8 wcf = nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(tslot2 * 0x358)).control_flags();
    if ((cf2 & wcf & 0x10u) == 0) {
        return 0;
    }

    // Find the wrestler whose move must be broken, depending on the target's state.
    s32 state = nm::view::WrestlerView(wrestler).state();
    if (state != 0x48) {
        if (state < 0x49) {
            if (state != 0x44) {
                u32 tr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                wrestler = nm::addr::wrestler_records + (u32)(nm::view::WrestlerView(tr4).target_slot() * 0x358);
            }
        } else if (state == 0x4A) {
            wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        } else {
            u32 tr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            wrestler = nm::addr::wrestler_records + (u32)(nm::view::WrestlerView(tr4).target_slot() * 0x358);
        }
    }

    // Pins and submissions use different save states, each gated by its own rule/flag.
    u32 tr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 target_state = nm::view::WrestlerView(tr5).state();
    s32 save_state = 0;
    bool in_range = false;
    if (target_state < 0x4A) {
        s32 below_72 = (target_state < 0x48) ? 1 : 0;
        in_range = (below_72 == 0);
    }
    if (in_range) {
        if ((nm::match_rules() & 0x10) != 0) {
            u32 move_rec = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
            save_state = ((nm::view::MoveRecordView(move_rec).flags() & 0x80) != 0) ? 0xA7 : 0;
        }
        if ((nm::view::WrestlerView(wrestler).break_flags() & 0x200u) != 0) {
            save_state = 0xA7;
        }
    } else {
        if ((nm::match_rules() & 0x20) != 0) {
            save_state = 0xA6;
        }
        if ((nm::view::WrestlerView(wrestler).break_flags() & 0x100u) != 0) {
            save_state = 0xA6;
        }
    }

    if (save_state != 0) {
        native::cfg_release_held_object((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
        u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_set_wrestler_state((s32)hr5, save_state);
        return 1;
    }
    return 0;
}

// func_801112F0 (resolve_running_contact)
// Resolves what a running wrestler has just run into: another wrestler (collision, both
// knocked down, a counter, a hop over a lying man, a rope clash) or a match object (knocked
// over or crashed into). Returns 1 if the runner's state was changed.
s32 gwm_resolve_running_contact(s32 runner, s32 mode, s32 buttons) {
    // Nothing touched.
    s32 contact = native::pmc_probe_contact_moved_by(runner, 0, -1);
    nm::view::WrestlerView(runner).touching() = contact;
    if (contact == -1) {
        nm::view::WrestlerView((u32)runner).last_hopped() = contact;
        return 0;
    }

    // Touched a wrestler: note who has his back turned, then find the matching outcome.
    if (contact < 0x64) {
        nm::view::WrestlerView((u32)runner).flags_8a() = (u16)(nm::view::WrestlerView((u32)runner).flags_8a() & 0xFFFDu);
        s32 w_off = contact * 0x358;
        u32 w = nm::addr::wrestler_records + (u32)w_off;
        nm::view::WrestlerView(w).flags_8a() = (u16)(nm::view::WrestlerView(w).flags_8a() & 0xFFFDu);
        s32 rel = native::qcs_relative_facing_flags(runner, (s32)w);
        if ((rel & 2) != 0) {
            nm::view::WrestlerView((u32)runner).flags_8a() = (u16)(nm::view::WrestlerView((u32)runner).flags_8a() | 2u);
        }
        if ((rel & 8) != 0) {
            nm::view::WrestlerView(w).flags_8a() = (u16)(nm::view::WrestlerView(w).flags_8a() | 2u);
        }

        if ((nm::view::WrestlerView(w).flags_80() & 0x20u) != 0) {
            if ((nm::view::WrestlerView((u32)runner).area_bits() & 2u) != 0) {
                native::wh_set_state_letting_go(runner, 0x2D);
                native::wh_set_state_letting_go((s32)w, 0x2D);
                nm::view::WrestlerView((u32)runner).reversal_flags() = 0;
                nm::view::WrestlerView((u32)runner).hit_flags() = 0x80400;
                nm::view::WrestlerView((u32)runner).link_slot() = (s32)nm::view::WrestlerView(w).slot();
                nm::view::WrestlerView(w).reversal_flags() = 0;
                nm::view::WrestlerView(w).hit_flags() = 0x80400;
                nm::view::WrestlerView(w).link_slot() = (s32)nm::view::WrestlerView((u32)runner).slot();
                return 1;
            }
            native::cfg_release_held_object(runner, 0);
            native::cfg_release_held_object((s32)w, 0);
            native::ama_set_wrestler_state(runner, 5);
            native::ama_set_wrestler_state((s32)w, 5);
            return 1;
        }

        if ((u32)(nm::view::WrestlerView(w).state() - 0x4C) < 2u && (nm::view::WrestlerView(w).flags_8a() & 2u) == 0) {
            native::cfg_release_held_object(runner, 0);
            native::ama_set_wrestler_state(runner, 5);
            native::ama_set_wrestler_state((s32)w, 0x4D);
            nm::view::WrestlerView(w).phase() = 2;
            return 1;
        }

        if ((nm::view::WrestlerView((u32)runner).run_flags() & 0x20u) != 0) {
            if (nm::view::WrestlerView(w).state() == 0x18) {
                native::ama_set_wrestler_state(runner, 5);
                native::wh_set_state_letting_go((s32)w, 0x2D);
                nm::view::WrestlerView(w).reversal_flags() = 0;
                nm::view::WrestlerView(w).hit_flags() = 4;
                return 1;
            }
            if ((nm::view::WrestlerView(w).posture() & 0x10u) != 0) {
                native::ama_set_wrestler_state(runner, 5);
                native::wh_change_state((s32)w, 0x70);
                nm::view::WrestlerView(w).state_counter() = (u16)(nm::view::WrestlerView(w).state_counter() | 1u);
                return 1;
            }
            if ((nm::view::WrestlerView(w).area_bits() & 8u) != 0) {
                native::wrs_set_current_move(runner, 0x5C);
                native::wh_copy_move_to_other(runner, runner);
                nm::view::WrestlerView((u32)runner).reversal_flags() = 0;
                nm::view::WrestlerView((u32)runner).hit_flags() = 0x08000000;
                s32 st = (native::core_chance_in_1000(0x64) != 0) ? 0x2D : 0x35;
                native::wh_change_state(runner, st);
                native::wh_change_state_letting_go((s32)w, 0xB2);
                u16 sc = nm::view::WrestlerView(w).state_counter();
                nm::view::WrestlerView(w).state_counter() = (u16)(sc | 5u);
                if ((nm::view::WrestlerView((u32)runner).run_flags() & 0x40u) != 0) {
                    nm::view::WrestlerView(w).state_counter() = (u16)(sc | 7u);
                }
                return 1;
            }
        }

        // Lying man ahead: hop over him if asked.
        s32 hop = native::brc_try_hop_over_lying_man(runner, (s32)w, buttons & 0xFFFF);
        if (hop != 0) {
            if (hop == 1) {
                native::cfg_release_held_object(runner, 0);
                native::wh_change_state(runner, 0x9F);
                return 1;
            }
            return 0;
        }

        // Plain collision: stop the run (on the apron both men may be knocked off).
        if (((nm::view::WrestlerView((u32)runner).run_flags() & 0x80u) == 0 ||
             contact != nm::view::WrestlerView((u32)runner).link_slot() ||
             nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(contact * 0x358)).state() != 0x1D) &&
            (nm::view::WrestlerView(w).state() != 0x1D || (nm::view::WrestlerView(w).state_counter() & 1u) == 0)) {
            if ((nm::view::WrestlerView((u32)runner).area_bits() & 2u) != 0) {
                if ((nm::view::WrestlerView(w).flags_80_word() & 0x10800) == 0) {
                    native::wh_set_state_letting_go(runner, 0x2D);
                    nm::view::WrestlerView((u32)runner).reversal_flags() = 0;
                    nm::view::WrestlerView((u32)runner).hit_flags() = 0x80200;
                    native::wh_set_state_letting_go((s32)w, 0x2D);
                    nm::view::WrestlerView(w).reversal_flags() = 0;
                    nm::view::WrestlerView(w).hit_flags() = 0x80400;
                    nm::view::WrestlerView(w).link_slot() = (s32)nm::view::WrestlerView((u32)runner).slot();
                    return 1;
                }
                if (mode == 0) {
                    u8 tie = nm::view::WrestlerView((u32)runner).tie_up_bits();
                    nm::view::WrestlerView((u32)runner).slide_x_i() = 0;
                    nm::view::WrestlerView((u32)runner).slide_z_i() = 0;
                    nm::view::WrestlerView((u32)runner).tie_up_bits() = (u8)(tie | 2u);
                    return 0;
                }
                native::wh_change_state(runner, 3);
                nm::view::WrestlerView((u32)runner).phase() = 3;
                return 1;
            }
            native::wh_change_state(runner, 3);
            nm::view::WrestlerView((u32)runner).phase() = 3;
            return 1;
        }
        return 0;
    }

    // Touched a match object: crash through a table-type object, or knock it and stop.
    s32 obj_idx = nm::view::WrestlerView((u32)runner).contact_44() - 0x64;
    if ((nm::view::WrestlerView((u32)runner).run_flags() & 0x20u) != 0) {
        s32 obj_off = obj_idx * 0xB4;
        if (nm::view::MatchObjectView(nm::addr::match_objects + (u32)obj_off).kind() == 0x19) {
            native::wrs_set_current_move(runner, 0x5C);
            native::wh_copy_move_to_other(runner, runner);
            nm::view::WrestlerView((u32)runner).reversal_flags() = 0;
            nm::view::WrestlerView((u32)runner).hit_flags() = 0x08000000;
            s32 st = (native::core_chance_in_1000(0x64) != 0) ? 0x2D : 0x35;
            native::wh_change_state(runner, st);
            u16 run_flags = nm::view::WrestlerView((u32)runner).run_flags();
            s32 ang = native::math_angle_to(runner + 0x120, (s32)(nm::addr::match_object_positions + (u32)obj_off));
            const nm::Vec3f push_dir = native::math_vector_from_angle_native(ang, 1.0f);
            s32 knock_mode = (((run_flags & 0x40u) != 0) ? 0xB : 0) | 0xA;
            native::gwm_knock_match_object_vec(obj_idx, (u32)knock_mode, push_dir, 0);
            return 1;
        }
        native::wh_change_state(runner, 3);
        nm::view::WrestlerView((u32)runner).phase() = 3;
        return 1;
    }

    native::gwm_knock_match_object(obj_idx, 0u, P<void>(0u), 0);
    native::wh_change_state(runner, 3);
    nm::view::WrestlerView((u32)runner).phase() = 3;
    return 1;
}

// func_8010AC3C (ai_plan_114_dodge_runner)
// CPU plan 114: dodge an opponent running at him. Step 0 picks the side to dodge toward,
// step 1 waits until the runner is close and facing him and then presses L to dodge,
// steps 2-3 wait for the dodge to play out before choosing a new plan.
void gwm_ai_plan_114_dodge_runner(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    s32 plan_step_below_2 = (plan_step < 2) ? 1 : 0;

    // Steps 0, 2 and 3.
    if (plan_step != 1) {
        if (plan_step_below_2 == 0) {
            if (plan_step == 2) {
                s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
                if (own_sit != 0x3A) {
                    native::ai_set_plan(0);
                    return;
                }
                nm::view::AiRecordView(ai_record).plan_step() = 3;
            } else if (plan_step == 3) {
                s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
                if (own_sit != 0x2F) {
                    if (own_sit != 0x3A) {
                        native::ai_set_plan(0xF);
                    }
                } else {
                }
            } else {
            }
        } else if (plan_step == 0) {
            u32 dir = (u32)native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
            s32 side = ((s32)((dir >> 31) + dir) >> 1) ^ 2;
            f32 dist = native::math_distance_to_rope_side(side, (s32)nm::addr::ai_own_x);
            u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
            u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)(side * 2));
            s32 flag6 = nm::view::AiRecordView(ar2).ai_flags() & 0x40;
            nm::view::AiRecordView(ar2).plan_step_count() = (s32)stick;
            if (flag6 != 0 && (f64)dist < nm::f64_200_16() &&
                native::core_chance_in_1000(0x2BC) != 0) {
                u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 ps2 = nm::view::AiRecordView(ar4).plan_step();
                nm::view::AiRecordView(ar4).built_buttons() = (s16)nm::view::AiRecordView(ar4).plan_step_count();
                nm::view::AiRecordView(ar4).plan_step() = ps2 + 1;
            } else {
                u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 ps6 = nm::view::AiRecordView(ar6).plan_step();
                nm::view::AiRecordView(ar6).built_buttons() = 0;
                s32 next_ps = ps6 + 1;
                nm::view::AiRecordView(ar6).plan_step() = next_ps;
            }
        }
        return;
    }

    // Step 1: dodge when the runner is facing him and near; give up if he stops running.
    s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
    if (own_sit != plan_step) {
        native::ai_set_plan(0);
        return;
    }

    u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    s32 facing = nm::view::WrestlerView(w3).facing();
    s32 b = nm::view::WrestlerView(nm::ai_target_now()).facing();
    s32 diff = native::math_angle_difference(facing, b);
    s32 mag = native::math_iabs(diff);
    u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
    bool dodged = false;
    if (mag >= 0x401) {
        f32 est = nm::view::AiRecordView(ar5).estimate_of_68();
        f64 lim = nm::f64_260_3();
        if ((f64)est < lim) {
            u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            nm::view::AiRecordView(ar5).buttons_held() = 0x20u;
            u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w4).match_info()).a);
            if ((nm::view::MatchInfoView(mi).ability_bits() & 0x100000) != 0) {
                nm::view::AiRecordView(ar5).buttons_held() = (u16)(nm::view::AiRecordView(ar5).plan_step_count() | 0x20);
            }
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u32 mi2 = static_cast<u32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
            s32 ab22 = nm::view::MatchInfoView(mi2).ability_bits() & 0x400000;
            if (ab22 != 0 && native::core_chance_in_1000(0x1F4) != 0) {
                u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar3).buttons_held() = (u16)(nm::view::AiRecordView(ar3).buttons_held() | (u16)nm::view::AiRecordView(ar3).plan_step_count());
            }
            u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 next_ps = nm::view::AiRecordView(ar6).plan_step() + 1;
            nm::view::AiRecordView(ar6).plan_step() = next_ps;
            dodged = true;
        }
    }
    if (!dodged) {
        s32 tsit = nm::view::AiRecordView(ar5).target_situation();
        s32 trun = ((u32)(tsit - 2) < 2u) ? 1 : 0;
        if (trun == 0) {
            native::ai_set_plan(0);
        } else {
            u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u16 built = nm::view::AiRecordView(ar5).built_buttons();
            u16 apron = nm::view::WrestlerView(w2).apron_stick_bits();
            s32 toward = (s32)(built & apron);
            if (toward == 0) {
                nm::view::AiRecordView(ar5).buttons_held() = built;
            }
        }
    }
}

// func_8011C9CC (wrestler_state_208_shove_through_door)
// State 208: shoving a held opponent through a doorway. Slides into the hold keeping the
// other man at arm's length in front, then drives both through the nearest wall opening
// and triggers the area change.
void gwm_wrestler_state_208_shove_through_door(P<void> step) {
    u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    // Phases 0-1: take hold and slide into place, carrying the other man in front.
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            native::ama_start_animation((s32)wrestler, 0x2F08, 2);
            f32 dist = native::math_distance_xz((s32)(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0xFCu), (s32)(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a) + 0xFCu));
            u32 hr9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr9).body_part_health_5() = dist;
            u32 hr10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 tr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::glc2_start_placement_slide((s32)hr10, tr2, 0);
            u32 hr11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 np2 = nm::view::WrestlerView(hr11).phase() + 1;
            nm::view::WrestlerView(hr11).phase() = np2;
            wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        } else {
        }

        if (native::chs_step_timed_slide((s32)wrestler, 0) != 0) {
            u32 hr12 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr12).phase() = nm::view::WrestlerView(hr12).phase() + 1;
        }
        u32 hr13 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 nf = native::math_add_angles(nm::view::WrestlerView(hr13).facing(), 0x800);
        nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing() = nf;
        u32 hr14 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        const nm::Vec3f local_off{0.0f, 0.0f, static_cast<f32>(nm::view::WrestlerView(hr14).body_part_health_5())};
        u32 hr15 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 facing = nm::view::WrestlerView(hr15).facing();
        const nm::Vec3f his_pos = native::math_read_vec3(hr15 + 0xFCu);
        nm::Vec3f target_pos{};
        native::math_rotate_offset_xz_native(&his_pos, local_off, facing, target_pos);
        u32 tr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        target_pos.y = nm::view::WrestlerView(tr3).y();
        u32 tr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        const nm::Vec3f move_delta = native::math_vec3_sub_native(native::math_read_vec3(tr4 + 0xFCu), target_pos);
        native::qcs_move_wrestler_by_vec((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a), move_delta);
        return;
    }

    // Phase 2: as the animation ends, aim both men through the wall (9 units per frame).
    if (phase == 2) {
        s32 left = nm::view::WrestlerView(wrestler).anim_frames_left();
        s32 below_2 = (left < 2) ? 1 : 0;
        if (below_2 != 0) {
            u32 nw1 = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler).nearest_wall()).a);
            nm::view::WrestlerView(wrestler).slide_x() = -nm::view::WallRecordView(nw1).normal_x();
            u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u32 nw2 = static_cast<u32>(P<void>(nm::view::WrestlerView(hr3).nearest_wall()).a);
            nm::view::WrestlerView(hr3).dive_height_step() = -nm::view::WallRecordView(nw2).normal_y();
            u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u32 nw3 = static_cast<u32>(P<void>(nm::view::WrestlerView(hr4).nearest_wall()).a);
            nm::view::WrestlerView(hr4).slide_z() = -nm::view::WallRecordView(nw3).normal_z();
            u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u32 slide_ptr = hr5 + 0x288u;
            native::math_vec3_scale((s32)slide_ptr, 9.0f, (s32)slide_ptr);
            u32 tr = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 sx = nm::view::WrestlerView(hr6).slide_x_i();
            s32 sy = nm::view::WrestlerView(hr6).dive_height_step_i();
            s32 sz = nm::view::WrestlerView(hr6).slide_z_i();
            nm::view::WrestlerView(tr).slide_x_i() = sx;
            nm::view::WrestlerView(tr).dive_height_step_i() = sy;
            nm::view::WrestlerView(tr).slide_z_i() = sz;
            u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr7).flight_frames() = 0xA;
            u32 hr8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 np = nm::view::WrestlerView(hr8).phase() + 1;
            nm::view::WrestlerView(hr8).phase() = np;
        }
        // Phase 3: carry both through for ten frames, then change area.
    } else if (phase == 3) {
        native::ama_start_animation((s32)wrestler, 0x2F0A, 1);
        u32 hr = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::qcs_move_wrestler_by((s32)hr, (s32)(hr + 0x288u));
        native::qcs_move_wrestler_by((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0x288u));
        u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 ff = (s32)static_cast<u16>(nm::view::WrestlerView(hr2).flight_frames()) - 1;
        nm::view::WrestlerView(hr2).flight_frames() = (u16)ff;
        s32 shifted = (s32)((u32)ff << 16);
        if (shifted == 0) {
            native::ringstage_area_change(nm_arg<P<void>>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)), nm_arg<s32>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
        }
    } else if (phase > 3) {
    }
}

// func_8014310C (wrestler_state_138_weapon_pull)
// State 138: pulling a weapon out from under the ring or from the crowd. Walks to the
// spot, plays the reach animation (which one depends on the wall), may come up holding a
// weapon, then stands up.
void gwm_wrestler_state_138_weapon_pull(s32 step) {

    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    // Phases 0-1: drop a held type-3 weapon if any and slide to the pull spot.
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 held_bit0 = nm::view::WrestlerView(his_record).held_flags() & 1;
            if (held_bit0 != 0) {
                s32 wkind = native::pmc_held_weapon_kind(P<void>(his_record));
                if (wkind == 3) {
                    native::cfg_release_held_object((s32)his_record, 0);
                }
            }
            s32 mv = native::cfg_pick_movement_file(step, 1, 0);
            native::ama_start_animation((s32)his_record, mv, 2);
            native::glc2_start_placement_slide((s32)his_record, 0, 0);
            s32 np = nm::view::WrestlerView(his_record).phase() + 1;
            nm::view::WrestlerView(his_record).phase() = np;
        }
        s32 nf80 = nm::view::WrestlerView(his_record).flags_80() | 1;
        nm::view::WrestlerView(his_record).flags_80() = (u16)nf80;
        if (native::chs_step_timed_slide((s32)his_record, 0) != 0) {
            native::eng_set_phase((s32)his_record, 2);
        }
        return;
    }

    // Phase 2: reach in; a successful roll hands him a weapon when the animation ends.
    if (phase == 2) {
        u32 pull_wall = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).pull_wall()).a);
        bool use_3056 = true;
        s32 file_2 = 0x3306;
        if ((nm::view::WallRecordView(pull_wall).kind() & 8u) == 0) {
            u16 wnum = nm::view::WallRecordView(pull_wall).wall_number();
            s32 sub_16f = (s32)wnum - 0x16F;
            if ((u32)((s32)wnum - 0xAE) < 0xEu) {
            } else if ((u32)sub_16f < 0xDu) {
            } else {
                s32 wnum_s16 = (s32)(s16)wnum;
                if (wnum_s16 != 0x93) {
                    use_3056 = false;
                }
            }
        }
        if (use_3056) {
            file_2 = 0x3056;
            s32 nsc = nm::view::WrestlerView(his_record).state_counter() | 1;
            nm::view::WrestlerView(his_record).state_counter() = (u16)nsc;
        }
        native::ama_start_animation((s32)his_record, file_2, 2);
        s32 left1 = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left1 == 2) {
            native::cfg_release_held_object((s32)his_record, 4);
        }
        s32 left2 = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left2 <= 0) {
            u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).match_info()).a);
            s32 wchance = nm::view::MatchInfoView(mi).weapon_plan_chance();
            if (wchance != 0) {
                if (native::gla_roll_chance_by_kind((s32)his_record, 0, 9) != 0) {
                    native::rom_give_wrestler_object(P<void>(his_record), 1);
                }
            }
            native::eng_set_phase((s32)his_record, 3);
        }
        // Phase 3: stand back up, with or without the weapon.
    } else if (phase == 3) {
        s32 file;
        if ((nm::view::WrestlerView(his_record).held_flags() & 1u) != 0) {
            s32 ladder = nm::view::WrestlerView(his_record).ladder();
            s32 loff = ladder * 0xB4;
            s32 nkind = nm::view::MatchObjectView(nm::addr::match_objects + (u32)loff).holder();
            nm::view::MatchObjectView(nm::addr::match_objects + (u32)loff).kind() = nkind;
            s32 sc0 = nm::view::WrestlerView(his_record).state_counter() & 1;
            s32 base = (sc0 != 0) ? 0x3058 : 0x3307;
            file = base + native::pmc_held_weapon_kind(P<void>(his_record));
        } else {
            s32 sc0 = nm::view::WrestlerView(his_record).state_counter() & 1;
            file = (sc0 != 0) ? 0x3057 : 0x330A;
        }
        native::ama_start_animation((s32)his_record, file, 1);
        native::maf_on_animation_ending(step, 0);
    } else if (phase > 3) {
    }
}

// func_800F4164 (ai_choose_outside_target_in_ring)
// CPU plan chooser for when the CPU is outside the ring and its target is inside. Weighs
// returning to the ring (plans 0x21/0x22), attacking a target near the ropes, fetching a
// weapon and the personality tables, with random rolls scaled by personality and skill.
void gwm_ai_choose_outside_target_in_ring(void) {
    if (native::ringstage_ai_back_to_ring() != 0 ||
        native::ai_try_special_choosers() != 0) {
        return;
    }

    auto pick_21_or_22 = [&]() {
        if (native::core_chance_in_1000(0x1F4) != 0) {
            native::ai_set_plan(0x21);
        } else {
            native::ai_set_plan(0x22);
        }
    };

    // Special situations: run-in target, target up top, or recent repeats of a state.
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 1u) != 0) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(tgt).control_flags() & 2u) != 0 && (nm::view::WrestlerView(tgt).run_in_bits() & 2u) != 0) {
            native::ai_set_plan(0x22);
            return;
        }
    }

    if ((u32)(nm::view::AiRecordView(nm::ai_record_now()).target_situation() - 0x19) < 2u) {
        native::glc_ai_react_to_target_up_top();
        return;
    }

    if (static_cast<s32>(native::qcs_count_recent_states((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot(), 0xF, 0xA, 1)) != 0) {
        pick_21_or_22();
        return;
    }

    if (static_cast<s32>(native::qcs_count_recent_states((s32)nm::view::WrestlerView(nm::ai_target_now()).slot(), 0x6F, 0x10, 1)) != 0 ||
        static_cast<s32>(native::qcs_count_recent_states((s32)nm::view::WrestlerView(nm::ai_target_now()).slot(), 0x9B, 0x10, 1)) != 0) {
        s32 rnd = native::math_random_0_to_999();
        if (rnd < 0x190) {
            native::ai_set_plan(static_cast<s32>((rnd < 0xC8) ? 0x21 : 0x22));
            return;
        }
    }

    // Failed skill roll: just take a plan from the general table.
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) == 0) {
        native::ai_pick_plan_from_table((s32)nm::addr::ai_outside_to_ring_plan_table);
        return;
    }

    u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w2).control_flags() & 0x10u) != 0) {
        if ((nm::view::WrestlerView(w2).held_flags() & 1u) != 0 &&
            nm::ai_personality() == 3 &&
            (nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 1u) != 0) {
            native::ai_set_plan(0x22);
            return;
        }
        if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 2u) != 0) {
            pick_21_or_22();
            return;
        }
    }

    // Target is close (under 160 units): attack at the ropes or pick a near-range plan.
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    f64 est = (f64)nm::view::AiRecordView(ai_record).estimate_of_68();
    if (est < nm::f64_160_9()) {
        if (nm::view::AiRecordView(ai_record).target_situation() != 0xF &&
            (nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 3u) == 0 &&
            native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_outside_to_ring_plan_9_chances + (u32)(nm::ai_personality() * 2))) != 0) {
            u16 area = nm::view::WrestlerView(nm::ai_target_now()).area_bits();
            if ((area & 1u) == 0) {
                if ((area & 2u) != 0) {
                    if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_outside_to_ring_plan_9_chances_2 + (u32)(nm::ai_difficulty() * 2))) != 0) {
                        native::ai_set_plan(((nm::view::AiRecordView(nm::ai_record_now()).target_situation() == 0x10) ? 9 : 6));
                        return;
                    }
                    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) == 0) {
                        native::ai_set_plan(1);
                    }
                }
            } else if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) == 0) {
                native::ai_set_plan(1);
            }
            return;
        }

        s32 tsit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
        s32 chance = *P<s16>(nm::addr::ai_outside_to_ring_chances + (u32)(nm::ai_personality() * 2));
        if (tsit == 8) {
            if (nm::view::WrestlerView(nm::ai_target_now()).target_slot() == (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) {
                if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_outside_to_ring_strike_chances + (u32)(nm::ai_chance_index() * 2))) != 0) {
                    native::ai_set_plan(0x2E);
                } else {
                    native::ai_set_plan(0x2F);
                }
                return;
            }
            native::ai_pick_plan_from_table((s32)nm::addr::ai_outside_to_ring_near_plan_table);
            return;
        }
        if (tsit == 0xF || tsit == 0x10 || tsit == 0x13) {
            if (native::core_chance_in_1000(chance * 2) != 0) {
                pick_21_or_22();
                return;
            }
            native::ai_pick_plan_from_table((s32)nm::addr::ai_outside_to_ring_near_plan_table);
            return;
        }
        s32 half = (s32)(chance + (s32)((u32)chance >> 31)) >> 1;
        if (native::core_chance_in_1000(half) == 0) {
            native::ai_pick_plan_from_table((s32)nm::addr::ai_outside_to_ring_near_plan_table);
            return;
        }
        pick_21_or_22();
        return;
    }

    // Target is further away: running attack, weapon fetch, return to ring, or the table.
    u32 w3 = nm::ref<u32>(nm::addr::ai_target_now);
    if ((nm::view::WrestlerView(w3).flags_80() & 5u) == 0 &&
        (nm::view::WrestlerView(w3).area_bits() & 2u) != 0 &&
        nm::view::AiRecordView(ai_record).own_vector_quadrant() == nm::view::AiRecordView(ai_record).target_vector_quadrant() &&
        nm::f64_220() < est &&
        native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_outside_to_ring_strike_chances + (u32)(nm::ai_chance_index() * 2))) != 0) {
        native::ai_set_plan(0xA);
        return;
    }

    u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w).held_flags() & 1u) == 0) {
        f32 base_c = (f32)*P<s16>(nm::addr::ai_outside_to_ring_plan_101_chances + (u32)(nm::ai_personality() * 2));
        f32 factor = *P<f32>(nm::addr::ai_outside_to_ring_weapon_factors + (u32)(nm::view::MatchInfoView(nm::view::WrestlerView(w).match_info()).weapon_plan_chance() * 4));
        s32 c101 = (s32)(s16)LIFT_TRUNC_W_S(base_c * factor) & -((nm::view::WrestlerView(w).match_flags() & 1u) == 0);
        if ((nm::view::AiRecordView(nm::ai_record_now()).ai_flags() & 0x20u) != 0) {
            c101 &= -(native::pmc_non_legal_man_free_to_act((s32)nm::view::WrestlerView(w).slot()) != 0);
        }
        if (native::core_chance_in_1000(c101) != 0) {
            native::ai_set_plan(0x65);
            return;
        }
    }

    if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_outside_to_ring_chances + (u32)(nm::ai_personality() * 2))) != 0) {
        pick_21_or_22();
        return;
    }
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) == 0 &&
        native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_outside_to_ring_plan_38_chances + (u32)(nm::ai_personality_2() * 2))) != 0) {
        native::ai_set_plan(0x26);
        return;
    }
    native::ai_pick_plan_from_table((s32)nm::addr::ai_outside_to_ring_plan_table);
}

void parts_build_model_host(const u8 looks_buf[0x40], P<void> arg1);

// Host-buffer variant of gwm_build_model_from_looks: builds the 3D model in a model slot from
// a host-side unpacked looks buffer.
static void gwm_build_model_from_looks_host_ex(s32 slot, const u8 looks_in[0x40], s32 size, bool caw_editor_buffer) {
    // [CAW-EXT B1] the looks the game's builder gets never hold a token; the extended parts are readied for B2
    u8 caw_clean[0x40];
    const u8* looks = native::caw_build_begin(slot, looks_in, caw_clean, caw_editor_buffer);
    s32 morph_idx = 0;
    if (looks == nullptr) {
        return;
    }
    auto looks_s = [&](int off) -> s8 { return static_cast<s8>(looks[off]); };

    s32 slot_s16 = (s32)(s16)slot;
    native::sh_reset_mesh_pool((s32)(nm::addr::model_slot_mesh_pools + (u32)(slot_s16 * 0x10)));
    if ((s32)nm::model_build_area_change() == 0 && slot_s16 >= 0 && slot_s16 < 16) {
        nm::ptr<u8>(nm::addr::model_slot_blood_level)[slot_s16] = 0u;
    }
    s32 slot_off = slot_s16 * 0x270;
    native::parts_build_model_host(looks, (s32)(nm::addr::model_slot_records + (u32)slot_off));
    // [CAW-EXT B2] the chosen extended parts over the descriptor the game has just made, before the skeleton reads it
    native::caw_build_overlay(slot);

    // Venue mode 3: detect the two looks that have a head morph and note its files.
    if ((s32)nm::venue_mode() == 3) {
        for (u32 i = 0; i < 2u; ++i) {
            if (static_cast<s32>(looks_s(nm::field::Looks::face)) != (s32)*P<u8>(nm::addr::head_morph_face_ids + i)) {
                continue;
            }
            morph_idx = (s32)i;
            bool matched = false;
            if (morph_idx == 0) {
                matched = (looks_s(nm::field::Looks::entrance_attire) == 0 &&
                           looks_s(nm::field::Looks::entrance_attire_colour_1) == 0 &&
                           looks_s(nm::field::Looks::entrance_attire_colour_2) == 0 &&
                           *P<s8>(nm::addr::slot_looks_model_mode + (u32)slot_off) == 0 &&
                           looks_s(nm::field::Looks::head) == 1 &&
                           looks_s(nm::field::Looks::hair) == 8 &&
                           looks_s(nm::field::Looks::hair_colour) == 5 &&
                           looks_s(nm::field::Looks::front_hair) == 5 &&
                           looks_s(nm::field::Looks::facial_hair) == 3 &&
                           looks_s(nm::field::Looks::mask) == 0 &&
                           looks_s(nm::field::Looks::hat) == 0 &&
                           looks_s(nm::field::Looks::hat_colour) == 0);
            } else {
                s8 head = looks_s(nm::field::Looks::head);
                s8 hair = looks_s(nm::field::Looks::hair);
                matched = (looks_s(nm::field::Looks::entrance_attire) == 0x11 &&
                           looks_s(nm::field::Looks::entrance_attire_colour_1) == 0 &&
                           looks_s(nm::field::Looks::entrance_attire_colour_2) == 0 &&
                           *P<s8>(nm::addr::slot_looks_model_mode + (u32)slot_off) == 3 &&
                           head == 5 &&
                           hair == 8 &&
                           looks_s(nm::field::Looks::hair_colour) == head &&
                           looks_s(nm::field::Looks::front_hair) == hair &&
                           looks_s(nm::field::Looks::facial_hair) == 0xC &&
                           looks_s(nm::field::Looks::mask) == 0 &&
                           looks_s(nm::field::Looks::hat) == 0 &&
                           looks_s(nm::field::Looks::hat_colour) == 0);
            }
            if (matched) {
                *P<s8>(nm::addr::model_slot_flags + (u32)slot_off) = (s8)(*P<u8>(nm::addr::model_slot_flags + (u32)slot_off) | 2u);
                break;
            }
        }
        if ((*P<u8>(nm::addr::model_slot_flags + (u32)slot_off) & 2u) != 0) {
            s32 moff = morph_idx * 6;
            *P<u16>(nm::addr::model_slot_head_morph_file_b + (u32)slot_off) = *P<u16>(nm::addr::head_morph_shape_b_files + (u32)moff);
            *P<u16>(nm::addr::model_slot_head_morph_entry + (u32)slot_off) = *P<u16>(nm::addr::head_morph_entries + (u32)moff);
            *P<s16>(nm::addr::model_slot_head_morph_next + (u32)slot_off) = (s16)(*P<u16>(nm::addr::head_morph_entries + (u32)moff) + 1u);
        }
    }

    // Skeleton, bounds, scale and body type.
    native::skel_setup((s32)(nm::addr::model_slot_records + (u32)slot_off), slot_s16);
    native::phys_compute_slot_bone_bounds(slot_s16);
    native::wh_set_slot_model_size(slot_s16, (s32)(s16)size);
    native::wh_set_slot_body_class(slot_s16, (s32)*P<s8>(nm::addr::looks_body_type_sizes + (u32)(static_cast<s32>(looks_s(nm::field::Looks::body_type)) * 2)));
    u8 venue = nm::venue_mode();
    *P<u16>(nm::addr::model_slot_body_type + (u32)(slot_s16 * 2)) = *P<u16>(nm::addr::looks_body_type_entries + (u32)(static_cast<s32>(looks_s(nm::field::Looks::body_type)) * 2));
    // Morphing heads load their two shapes and draw at a reduced head-bone scale; other
    // looks restore the normal scale if a morph was used in this slot before.
    if ((s32)venue == 3) {
        if ((*P<u8>(nm::addr::model_slot_flags + (u32)slot_off) & 2u) != 0) {
            s32 moff = morph_idx * 6;
            s32 part = (s32)(nm::addr::model_slot_head_part + (u32)(slot_s16 * 0x5B0));
            native::glc_load_morph_shapes(slot_s16, part, (s32)*P<s16>(nm::addr::head_morph_shape_a_files + (u32)moff), (s32)*P<s16>(nm::addr::head_morph_shape_b_files + (u32)moff));
            native::math_mtx_scale((s32)(nm::addr::model_slot_head_bone_scale + (u32)(slot_s16 * 0x1810)), 0x3CCCCCCD, 0x3CCCCCCD, 0x3CCCCCCD);
            native::pmc_morph_part_points(slot_s16, part, 0.0f);
            *P<s8>(nm::addr::model_slot_morph_scaled + (u32)slot_s16) = 1;
            return;
        }
        if (*P<u8>(nm::addr::model_slot_morph_scaled + (u32)slot_s16) == 1u) {
            *P<s8>(nm::addr::model_slot_morph_scaled + (u32)slot_s16) = 0;
            native::math_mtx_scale((s32)(nm::addr::model_slot_head_bone_scale + (u32)(slot_s16 * 0x1810)), 0x3F800000, 0x3F800000, 0x3F800000);
        }
    }
}

// func_800148F0 (build_model_from_looks)
// Builds the 3D model in a model slot from an appearance ("looks") block: parts, skeleton,
// bone bounds, size and body class. In venue mode 3 two specific faces with their default
// look also get a head morph (animated face) set up.
void gwm_build_model_from_looks_host(s32 slot, const u8 looks[0x40], s32 size) {
    gwm_build_model_from_looks_host_ex(slot, looks, size, false);
}

void gwm_build_model_from_looks(s32 slot, s32 looks, s32 size) {
    if (looks == 0) {
        return;
    }
    u8 looks_buf[0x40]{};
    const u32 base = static_cast<u32>(looks);
    for (u32 i = 0; i < 0x3Fu; ++i) {
        looks_buf[i] = *P<u8>(base + i);
    }
    // [CAW-EXT B1] is this the editor's own looks buffer (quick edit or SmackDown Mall preview actor)?
    const bool caw_editor_buffer = native::caw_is_editor_looks_addr(base);
    gwm_build_model_from_looks_host_ex(slot, looks_buf, size, caw_editor_buffer);
}

// func_800F2BBC (ai_choose_in_ring_target_outside)
// CPU plan chooser for when the CPU is in the ring and its target is outside. Chooses
// between going out after him (plan 0x24), a dive over the ropes or from the top, a taunt,
// tag-specific plans, or a plan from the personality table.
void gwm_ai_choose_in_ring_target_outside(void) {
    s32 wrestler_count = nm_slot_count();
    if (native::ai_try_special_choosers() != 0) {
        return;
    }

    // Tag-specific early outs.
    u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w2).control_flags() & 0x10u) == 0 && (nm::view::WrestlerView(nm::ai_target_now()).control_flags() & 0x10u) == 0) {
        if ((nm::view::WrestlerView(w2).tag_bits() & 0xC0u) != 0) {
            native::ai_set_plan(static_cast<s32>((native::core_chance_in_1000(0x1F4) != 0) ? 0x29 : 0x20));
            return;
        }
        native::ai_set_plan(0x24);
        return;
    }

    // Every other wrestler is already outside: follow, unless he only just came back in.
    if ((nm::match_flags() & 0x2000) != 0) {
        u32 w3 = static_cast<u32>(nm::first_wrestler());
        s32 own_slot = nm::view::WrestlerView(nm::ai_wrestler_now()).slot();
        s32 outside_count = 0;
        s32 i = 0;
        do {
            if (i != own_slot) {
                outside_count += ((nm::view::WrestlerView(w3).area_bits() & 4u) != 0) ? 1 : 0;
            }
            i += 1;
            w3 += 0x358u;
        } while (i < wrestler_count);
        if (outside_count == wrestler_count - 1 &&
            (native::chs_was_recent_plan(0x21, 0xA) << 24) == 0 &&
            (native::chs_was_recent_plan(0x22, 0xA) << 24) == 0) {
            native::ai_set_plan(0x24);
            return;
        }
    }

    // Base chances to go out or to dive; higher when he is in special, lower when the
    // target is.
    s32 c_leave = *P<s16>(nm::addr::ai_ring_target_outside_chances + (u32)(nm::ai_personality() * 2));
    if ((nm::match_rules() & 0x4000) != 0) {
        c_leave += 0x96;
    }
    s32 c_dive = *P<s16>(nm::addr::ai_ring_target_outside_chances_2 + (u32)(nm::ai_personality() * 2));
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0) {
        f64 f = nm::f64_1p5_6();
        c_leave = LIFT_TRUNC_W_D((f64)c_leave * f);
        c_dive = LIFT_TRUNC_W_D((f64)c_dive * f);
    }
    if ((nm::view::WrestlerView(nm::ai_target_now()).meter_flags() & 4u) != 0) {
        f64 f = nm::f64_0p5_26();
        c_leave = LIFT_TRUNC_W_D((f64)c_leave * f);
        c_dive = LIFT_TRUNC_W_D((f64)c_dive * f);
    }

    if (nm::view::AiRecordView(nm::ai_record_now()).target_situation() == 0x26 &&
        native::ai_try_corner_plan() != 0) {
        return;
    }

    if (static_cast<s32>(native::qcs_count_recent_states((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot(), 0xD, 0xA, 1)) != 0 &&
        (nm::view::WrestlerView(nm::ai_target_now()).meter_flags() & 4u) == 0) {
        native::ai_set_plan(0x24);
        return;
    }

    // Skill roll passed: try a dive that suits the target's situation, then going out.
    s32 opt2 = native::ai_option_byte_is_2();
    bool run_fallback = true;
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
        s32 tsit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
        switch (tsit) {
        case 15:
            if (opt2 != 0) {
                c_dive += 0xC8;
            }
            if (native::core_chance_in_1000(c_dive) != 0 &&
                native::gam_ai_pick_dive_at_lying_target_outside((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) != 0) {
                return;
            }
            break;
        case 16:
        case 19:
            if (opt2 != 0) {
                c_dive += 0x12C;
            }
            if (native::core_chance_in_1000(c_dive) != 0 &&
                native::gam_ai_pick_dive_at_rising_target_outside((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) != 0) {
                return;
            }
            break;
        case 17:
        case 18:
            if (opt2 != 0) {
                c_dive += 0xC8;
            }
            c_dive = c_dive / 2;
            c_leave = (s32)(c_leave + (s32)((u32)c_leave >> 31)) >> 1;
            break;
        case 11:
            c_dive = 0;
            c_leave = 0;
            if (nm::view::WrestlerView(nm::ai_target_now()).target_slot() == (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot() &&
                (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68() < nm::f64_160_4() &&
                native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_ring_target_outside_plan_44_chances + (u32)(nm::ai_mash_level() * 2))) != 0) {
                native::ai_set_plan(0x2C);
                return;
            }
            break;
        default:
            if (opt2 != 0) {
                c_dive += 0xC8;
            }
            c_dive = c_dive / 2;
            break;
        }

        if (native::core_chance_in_1000(c_dive) != 0 &&
            ((native::core_chance_in_1000(0x12C) != 0 && native::ama_ai_try_dive_over_ropes(2) != 0) ||
             native::gam_ai_pick_dive_at_rising_target_outside((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) != 0)) {
            run_fallback = false;
        } else {
            s8 co_kind = nm::count_out_kind();
            if (co_kind == 1) {
                s32 lim = *P<s16>(nm::addr::ai_outside_plan_36_men_limits + (u32)(nm::ai_personality() * 2));
                c_leave &= -((nm::taking_part_count() - lim) > 0);
            } else if (co_kind == 2) {
                s32 lim = *P<s16>(nm::addr::ai_outside_plan_36_men_limits_2 + (u32)(nm::ai_personality() * 2));
                c_leave &= -((nm::taking_part_count() - lim) > 0);
            }
            if (native::core_chance_in_1000(c_leave) != 0 &&
                (native::chs_was_recent_plan(0x21, 0xA) << 24) == 0 &&
                (native::chs_was_recent_plan(0x22, 0xA) << 24) == 0) {
                native::ai_set_plan(0x24);
                return;
            }
        }
    }

    // Fallback: taunt (plan 0x31) or the general table.
    if (run_fallback) {
        if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_ring_target_outside_plan_49_chances + (u32)(nm::ai_personality_2() * 2))) != 0 &&
            (nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 2u) == 0) {
            native::ai_set_plan(0x31);
            return;
        }
        native::ai_pick_plan_from_table((s32)nm::addr::ai_ring_target_outside_plan_table);
    }
}

// func_801241E0 (wrestler_state_41_42_stomp_downed_man)
// States 41/42: stomping (or striking with a held weapon) a man on the mat. Starts the
// strike, watches for it to land, credits the hit and flags a pin or hold it interrupts,
// then waits for the animation to end.
void gwm_wrestler_state_41_42_stomp_downed_man(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    // Phase 0: choose the move (weapon strike, or the stomp for this state) and start it.
    if (phase == 0) {
        s32 held_bit0 = nm::view::WrestlerView(his_record).held_flags() & 1;
        u32 wrestler;
        s32 file;
        if (held_bit0 != 0) {
            native::wrs_set_current_move((s32)his_record, 0x68);
            s32 wkind = native::pmc_held_weapon_kind(P<void>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
            wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            file = (wkind * 5) + 0x30CE;
        } else {
            s32 state = nm::view::WrestlerView(his_record).state();
            s32 slot = nm::view::StepContextView(step).slot();
            s32 entry = ((state == 0x2A) ? 0xDF : 0) | 0xDE;
            native::gameplay_wrestler_set_move((s32)his_record, slot, entry);
            file = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
            wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        native::ama_start_animation((s32)wrestler, file, 3);
        u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 np = nm::view::WrestlerView(hr2).phase() + 1;
        nm::view::WrestlerView(hr2).phase() = np;
        return;
    }

    // Phase 1: look for the strike to connect and apply its effect on the man hit.
    if (phase == 1) {
        s32 slot2 = nm::view::StepContextView(step).slot();
        s32 bit = *P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot2 * 4));
        s32 sw = nm::scene_word();
        u32 target_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 nsw = sw & ~bit;
        nm::scene_word() = nsw;
        s32 tcf2 = nm::view::WrestlerView(target_record).control_flags() & 4;

        const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        bool hit = false;
        if (tcf2 != 0) {
            u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 st = native::gla_find_strike_target((s32)hr3, 0, 0x17);
            if (st != -1) {
                const auto struck = wrestlers[st];
                if ((struck.state_bits_f6() & 5u) != 0u) {
                    u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    u32 tr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    game::count_hit_stat_native(nm_arg<P<void>>((s32)hr4), nm_arg<P<void>>((s32)tr2), nm_arg<u32>(0));
                    struck.state_counter() = static_cast<u16>(struck.state_counter() | 4u);
                }
                hit = true;
            }
        } else {
            u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 st = native::gla_find_strike_target((s32)hr5, 0, 0x14);
            if (st != -1) {
                u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u32 tr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                game::count_hit_stat_native(nm_arg<P<void>>((s32)hr6), nm_arg<P<void>>((s32)tr3), nm_arg<u32>(0));
                const auto struck = wrestlers[st];
                if ((struck.flags_80() & 0x40u) != 0u) {
                    if (struck.state() == 0x81) {
                        struck.break_flags() = static_cast<u16>(struck.break_flags() | 4u);
                        u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                        struck.link_slot() = static_cast<s32>(nm::view::WrestlerView(hr7).slot());
                    } else {
                        struck.break_flags() = static_cast<u16>(struck.break_flags() | 0x10u);
                    }
                } else {
                    const s32 tslot = struck.target_slot();
                    wrestlers[tslot].break_flags() = static_cast<u16>(wrestlers[tslot].break_flags() | 0x10u);
                }
                hit = true;
            }
        }

        if (hit) {
            u32 hr8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr8).timed_flag() = 0;
            u32 hr9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 np2 = nm::view::WrestlerView(hr9).phase() + 1;
            nm::view::WrestlerView(hr9).phase() = np2;
        }
        native::core_push_out_of_walls_striking((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        native::maf_on_animation_ending((s32)step, 0);
        return;
    }

    // Phase 2: follow through until the animation ends.
    if (phase_below_2 == 0) {
        if (phase == 2) {
            native::core_push_out_of_walls_striking((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
            native::maf_on_animation_ending((s32)step, 0);
        }
    }
}

// func_800F75A8 (ai_choose_at_target_in_corner)
// CPU plan chooser for a target who is in a corner. Follows the slot's preferred move
// choice when one is set; otherwise decides by weapon in hand, special state, how beaten
// the target is and the distance to him (approach, strike, grapple, whip or taunt).
void gwm_ai_choose_at_target_in_corner(void) {
    if (nm::view::AiRecordView(nm::ai_record_now()).target_situation() == 0x14 &&
        (nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 2u) != 0) {
        native::ai_set_plan(0x32);
        return;
    }

    // A preferred move is set for this slot: use its choice bits to pick the plan.
    u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)nm::view::WrestlerView(w).slot()) != 0) {
        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
        u16 cb = nm::view::AiRecordView(ar3).choice_bits();
        if ((cb & 0x2000u) != 0) {
            u32 w2 = nm::ref<u32>(nm::addr::ai_target_now);
            if ((nm::view::WrestlerView(w2).posture() & 8u) == 0 &&
                ((cb & 8u) == 0 || (nm::view::WrestlerView(w).meter_flags() & 4u) != 0)) {
                if ((cb & 0x400u) != 0) {
                    native::ai_set_plan(0x33);
                    return;
                }
                if ((cb & 0x100u) != 0) {
                    f64 dist = (f64)nm::view::AiRecordView(ar3).target_distance();
                    if (nm::f64_170_14() < dist) {
                        native::ai_set_plan(0x28);
                        return;
                    }
                    if (nm::f64_130_6() < dist) {
                        native::ai_set_plan(0x30);
                        return;
                    }
                    bool flag8a0 = (nm::view::WrestlerView(w2).flags_8a() & 1u) != 0;
                    bool want_flag = (cb & 0x10u) != 0;
                    if (want_flag != flag8a0) {
                        native::ai_set_plan(0x5E);
                        return;
                    }
                    native::ai_set_plan(static_cast<s32>(((cb & 0x4000u) == 0) ? 1 : 2));
                    return;
                }
            }
        } else if ((cb & 8u) == 0 || (nm::view::WrestlerView(w).meter_flags() & 4u) != 0) {
            f64 dist = (f64)nm::view::AiRecordView(ar3).target_distance();
            if (nm::f64_170_15() < dist) {
                native::ai_set_plan(0x28);
                return;
            }
            if (nm::f64_130_7() < dist) {
                native::ai_set_plan(0x30);
                return;
            }
            native::ai_set_plan(0x14);
            return;
        }
    }

    // Armed (personality 3): weapon plans by distance.
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) != 0 && nm::ai_personality() == 3) {
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        f64 dist = (f64)nm::view::AiRecordView(ar4).target_distance();
        if (nm::f64_170_16() < dist) {
            if (native::core_chance_in_1000(nm::view::AiRecordView(ar4).skill_chance()) != 0) {
                native::ai_pick_plan_from_table((s32)nm::addr::ai_corner_target_far_plan_table);
                return;
            }
            native::ai_set_plan(0x27);
            return;
        }
        if (dist < nm::f64_160_21()) {
            native::ai_pick_plan_from_table((s32)nm::addr::ai_corner_target_near_plan_table);
            return;
        }
        native::ai_set_plan(0x27);
        return;
    }

    // Target has just been whipped into the corner.
    u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(ar).target_situation() == 0x1E) {
        if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_corner_whipped_walk_chances + (u32)(nm::ai_chance_index() * 2))) != 0) {
            native::ai_set_plan(0x27);
            return;
        }
        native::ai_pick_plan_from_table((s32)nm::addr::ai_corner_target_far_plan_table);
        return;
    }

    // In special against a standing target: close in for a strong grapple.
    u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w3).meter_flags() & 4u) != 0 && (nm::view::WrestlerView(nm::ai_target_now()).posture() & 8u) == 0) {
        f64 dist = (f64)nm::view::AiRecordView(ar).target_distance();
        if (nm::f64_170_17() < dist) {
            native::ai_set_plan(0x28);
            return;
        }
        if (nm::f64_130_8() < dist) {
            native::ai_set_plan(0x30);
            return;
        }
        if ((*P<s32>(static_cast<u32>(P<void>(nm::view::WrestlerView(w3).match_info()).a) + 0x3Cu) & 0x600000) == 0 &&
            native::core_chance_in_1000(0x12C) != 0) {
            native::ai_set_plan(0x14);
            return;
        }
        native::ai_set_plan(2);
        return;
    }

    // Target badly worn down: maybe taunt.
    u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(ar5).target_down_time() >= 0x5B &&
        nm::view::AiRecordView(ar5).target_stamina_estimate() < 0x28 &&
        native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_corner_target_taunt_chances + (u32)(nm::ai_personality_2() * 2))) != 0) {
        native::ai_set_plan(0x31);
        return;
    }

    // Otherwise go by distance: far table, walk in, or a close-range corner plan.
    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
    f64 dist2 = (f64)nm::view::AiRecordView(ar2).target_distance();
    if (nm::f64_170_18() < dist2) {
        s32 table = (native::core_chance_in_1000(nm::view::AiRecordView(ar2).skill_chance()) != 0)
            ? (s32)nm::addr::ai_corner_target_far_plan_table
            : (s32)nm::addr::ai_corner_target_far_alt_plan_table;
        native::ai_pick_plan_from_table(table);
        return;
    }
    if (nm::f64_130_9() < dist2) {
        native::ai_set_plan(0x30);
        return;
    }
    if ((nm::view::WrestlerView(nm::ai_target_now()).posture() & 8u) != 0) {
        if (*P<s16>(nm::addr::ai_corner_target_down_limits + (u32)(nm::ai_chance_index() * 2)) < nm::view::AiRecordView(ar2).target_down_time()) {
            native::ai_set_plan(9);
            return;
        }
        native::ai_pick_plan_from_table((s32)nm::addr::ai_corner_target_near_plan_table);
        return;
    }
    s32 combo_chance = *P<s16>(nm::addr::ai_corner_target_combo_chances + (u32)(nm::ai_difficulty() * 2));
    if (*P<s16>(nm::addr::ai_corner_target_down_limits + (u32)(nm::ai_chance_index() * 2)) < nm::view::AiRecordView(ar2).target_down_time()) {
        native::ai_set_plan(static_cast<s32>((native::core_chance_in_1000(combo_chance) != 0) ? 9 : 2));
        return;
    }
    s32 table = (native::core_chance_in_1000(combo_chance) != 0)
        ? (s32)nm::addr::ai_corner_target_near_plan_table
        : (s32)nm::addr::ai_corner_target_close_alt_plan_table;
    native::ai_pick_plan_from_table(table);
}

// func_801254C4 (wrestler_state_130_grapple_reverser)
// State 130: the wrestler reversing a grapple. After the reversal animation the two men
// are locked up; he works a mash timer to turn the lock-up into his reversal move, while
// reacting to the other man letting go, a break-up by a third man, or other break flags.
void gwm_wrestler_state_130_grapple_reverser(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    u32 target_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 phase_times_4 = (s32)(phase * 4u);
    if (phase >= 7u) {
        return;
    }

    switch (phase) {
    // Phase 0: start the reversal (the uncontested version if the attacker failed his roll).
    case 0: {
        s32 file_3 = 0x317A;
        s32 np2;
        if ((nm::view::WrestlerView(target_record).break_flags() & 8u) != 0) {
            np2 = 6;
        } else {
            file_3 = 0x316C;
            np2 = (s32)(static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u);
        }
        nm::view::WrestlerView(his_record).phase() = (u32)np2;
        native::ama_start_animation((s32)his_record, file_3, 3);
        break;
    }
    // Phase 1: when the reversal lands, lock up and start the mash timer.
    case 1: {
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left <= 0) {
            native::ama_start_animation((s32)his_record, 0x316E, 1);
            s32 dt = native::gce_compute_down_time(P<void>(his_record), P<void>(target_record), 6u, 0);
            nm::view::WrestlerView(his_record).down_timer() = (s16)dt;
            native::gcf_track_mash_presses(P<void>(his_record), 0, 0, 0);
            s32 np = (s32)(static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u);
            nm::view::WrestlerView(his_record).phase() = (u32)np;
        }
        break;
    }
    // Phase 2: locked up. React to a release or break-up, or finish the reversal move.
    case 2: {
        nm::view::WrestlerView(his_record).flags_80() = (u16)(nm::view::WrestlerView(his_record).flags_80() | 0x180u);
        native::misc_push_out_of_walls_carrying_until_frame((s32)his_record, (s32)target_record, 0, 0x40800000, 0, 0xFFFFE);
        u16 tbf = nm::view::WrestlerView(target_record).break_flags();
        s32 bit0 = tbf & 1;
        if (bit0 != 0) {
            native::ama_start_animation((s32)his_record, 0x3170, 1);
            s32 np = (s32)(static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u);
            nm::view::WrestlerView(his_record).phase() = (u32)np;
            break;
        }
        s32 bit4 = tbf & 0x10;
        s32 bit2 = tbf & 4;
        if (bit4 != 0) {
            s32 f8a1 = nm::view::WrestlerView(his_record).flags_8a() & 2;
            s32 f2 = (f8a1 != 0) ? 0x3178 : 0x3176;
            native::ama_start_animation((s32)his_record, f2, 1);
            s32 ps = nm::view::WrestlerView(his_record).partner_slot();
            nm::view::WrestlerView(his_record).phase() = 4u;
            nm::view::WrestlerView(his_record).target_slot() = ps;
        } else {
            if (bit2 != 0) {
                native::ama_start_animation((s32)his_record, 0x3172, 1);
                nm::view::WrestlerView(his_record).phase() = 5u;
            } else {
                s32 bit1 = tbf & 2;
                if (bit1 != 0) {
                    s32 file = native::movex_anim((s32)his_record, 0);
                    native::ama_start_animation((s32)his_record, file, 1);
                    native::awa_set_pair_states((s32)his_record, 0x5F, (s32)target_record, 0x60);
                } else if (native::core_count_down_timer_mashing(P<void>(his_record), (s32)nm::view::StepContextView(step).controls_pressed(), 0) != 0) {
                    s32 taunt = nm::view::StepContextView(step).taunt_input();
                    if (taunt != 0) {
                        nm::view::WrestlerView(his_record).down_timer() = 0;
                    } else if ((nm::view::WrestlerView(his_record).control_flags() & 1u) != 0) {
                        s32 nbf = nm::view::WrestlerView(target_record).break_flags() | 1;
                        nm::view::WrestlerView(target_record).break_flags() = (u16)nbf;
                    } else {
                        s32 nbf2 = nm::view::WrestlerView(target_record).break_flags() | 2;
                        nm::view::WrestlerView(target_record).break_flags() = (u16)nbf2;
                        s32 slot = nm::view::StepContextView(step).slot();
                        native::gameplay_wrestler_set_move((s32)his_record, slot, 0xA8);
                    }
                }
            }
        }
        break;
    }
    // Phases 3-6: release / broken-up animations; wait for them to end.
    case 4:
        native::eng_push_out_of_walls((s32)his_record, 0x40000000, 0, 2);
        native::maf_on_animation_ending((s32)step, 0x7A00);
        break;
    case 3:
    case 5:
    case 6:
        native::ama_push_out_of_walls_with_partners((s32)his_record, (s32)target_record, 0, 0);
        native::maf_on_animation_ending((s32)step, 0);
        break;
    }
}

// func_800FDA7C (ai_plan_2_grapple_with_follow_up)
// CPU plan 2: grapple, with an optional follow-up. Step 0 may first divert to a special
// plan (remembering this one to return to), step 1 presses A, step 2 holds A while the
// grapple connects and drops the plan if it does not.
void gwm_ai_plan_2_grapple_with_follow_up(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();

    // Step 1: press A.
    if (plan_step == 1) {
        nm::view::AiRecordView(ai_record).follow_up_plan() = 0;
        nm::view::AiRecordView(ai_record).buttons_held() = (s16)0x8000;
        nm::view::AiRecordView(ai_record).plan_step() = plan_step + 1;
        return;
    }

    // Step 2: keep A held during the grab; otherwise pick another plan.
    if (plan_step >= 2) {
        if (plan_step == 2) {
            u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 state = nm::view::WrestlerView(w3).state();
            if (state != 1) {
                if (state == 0x50) {
                    nm::view::AiRecordView(ai_record).buttons_held() = (s16)0x8000;
                } else {
                    native::ai_set_plan(0);
                }
            } else {
                native::ai_set_plan(1);
                u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar5).plan_step() = state;
            }
        }
        return;
    }

    if (plan_step != 0) {
        return;
    }

    // Step 0: some target situations call for a special plan first.
    s32 tsit = nm::view::AiRecordView(ai_record).target_situation();
    bool check_place_bit3 = false;
    if (tsit == 0x10) {
        check_place_bit3 = true;
        if ((nm::view::AiRecordView(ai_record).place_bits() & 0x101u) != 0) {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 mf2 = nm::view::WrestlerView(w).meter_flags() & 4;
            if (mf2 != 0) {
                u32 him = nm::ref<u32>(nm::addr::ai_target_now);
                if (native::misc_not_behind_him((s32)w, (s32)him) == 0) {
                    u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                    u32 mi3 = static_cast<u32>(P<void>(nm::view::WrestlerView(w2).match_info()).a);
                    u16 smb = nm::view::MatchInfoView(mi3).special_move_bits();
                    s32 bit0 = smb & 1;
                    if ((smb & 2u) == 0 && bit0 != 0) {
                        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
                        nm::view::AiRecordView(ar3).follow_up_plan() = (s16)nm::view::AiRecordView(ar3).plan();
                        native::ai_set_plan(0x64);
                        return;
                    }
                } else {
                    check_place_bit3 = false;
                }
            }
        }
    } else {
        if (tsit == 0x14) {
            u32 w5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(w5).meter_flags() & 4u) != 0) {
                u32 w4 = nm::ref<u32>(nm::addr::ai_target_now);
                u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w5).match_info()).a);
                s32 sbits = *P<s32>(mi + nm::field::MatchInfo::special_move_bits) & 0x600000;
                s32 want = ((nm::view::WrestlerView(w4).flags_8a() & 1u) != 0) ? 0x200000 : 0x400000;
                if (sbits == want) {
                    s32 cur_plan = nm::view::AiRecordView(ai_record).plan();
                    nm::view::AiRecordView(ai_record).follow_up_plan() = (s16)cur_plan;
                    native::ai_set_plan(0x5E);
                    return;
                }
            } else {
                s32 slot = nm::view::WrestlerView(w5).slot();
                s32 pref = *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot);
                if (pref == 0 && native::core_chance_in_1000(0x96) != 0) {
                    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(ar2).follow_up_plan() = (s16)nm::view::AiRecordView(ar2).plan();
                    native::ai_set_plan(0x5E);
                    return;
                }
            }
        }
    }

    if (check_place_bit3) {
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 pb3 = nm::view::AiRecordView(ar4).place_bits() & 8;
        if (pb3 != 0 &&
            native::misc_not_behind_him((s32)nm::ref<u32>(nm::addr::ai_wrestler_now), (s32)nm::ref<u32>(nm::addr::ai_target_now)) == 0) {
            native::ai_set_plan(0);
            return;
        }
    }

    u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 nps = nm::view::AiRecordView(ar6).plan_step() + 1;
    nm::view::AiRecordView(ar6).plan_step() = nps;
}

// func_801011E4 (ai_pick_grapple_action)
// While holding an opponent in a grapple, turns the CPU's chosen move kind (choice bits)
// into inputs: an Irish whip direction, a corner direction, a special, a button press or a
// switch to another plan. Returns 1 if it set something up, 0 if the choice does not apply.
s32 gwm_ai_pick_grapple_action(void) {
    u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w4).grab_flags() & 0x600) != 0) {
        return 0;
    }
    if ((nm::view::AiRecordView(nm::ai_record_now()).choice_bits() & 8u) != 0 && (nm::view::WrestlerView(w4).meter_flags() & 4u) == 0) {
        return 0;
    }

    u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
    if ((nm::view::AiRecordView(ar4).place_bits() & 1u) == 0) {
        return 0;
    }

    // Queue a stick direction with C-Down and move to the next plan step.
    auto set_built_and_advance = [&](u32 stick_bits) -> s32 {
        u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 ps = nm::view::AiRecordView(ar5).plan_step();
        nm::view::AiRecordView(ar5).built_buttons() = (s16)(stick_bits | 4u);
        nm::view::AiRecordView(ar5).plan_step() = ps + 1;
        return 1;
    };

    // If the slot's stored move kind matches, trigger it and move to the next plan step.
    auto check_move_kind = [&](s32 kind_val, s32 expected) -> s32 {
        if (kind_val == expected) {
            nm::view::AiRecordView(ar4).special_byte_14() = 0x50;
            u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar2).plan_step() = nm::view::AiRecordView(ar2).plan_step() + 1;
            return 1;
        }
        return 0;
    };

    u16 cb = nm::view::AiRecordView(ar4).choice_bits();
    // Whip choice.
    if ((cb & 0x1000u) != 0) {
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 gf = nm::view::WrestlerView(w).grab_flags();
        if ((gf & 0x180) != 0 || (nm::view::AiRecordView(ar4).ai_flags() & 0x10u) == 0) {
            return 0;
        }
        if ((cb & 8u) != 0) {
            if ((nm::view::WrestlerView(w).meter_flags() & 4u) != 0) {
                s32 side = native::glc_ai_pick_whip_side();
                return set_built_and_advance(*P<u16>(nm::addr::side_stick_bits + (u32)(side * 2)));
            }
            return 0;
        }
        bool has_gf2 = (gf & 4) != 0;
        bool want_gf2 = (cb & 0x4000u) != 0;
        if (has_gf2 != want_gf2) {
            return 0;
        }
        if ((nm::view::AiRecordView(nm::ai_record_now()).choice_bits() & 0xC00u) == 0) {
            s32 side = native::glc_ai_pick_whip_side();
            u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
            s32 ps = nm::view::AiRecordView(ar).plan_step();
            nm::view::AiRecordView(ar).built_buttons() = (s16)(*P<u16>(nm::addr::side_stick_bits + (u32)(side * 2)) | 4u);
            nm::view::AiRecordView(ar).plan_step() = ps + 1;
            return 1;
        }
        native::ai_set_plan(0x78);
        return 1;
    }

    // Corner choice.
    if ((cb & 0x2000u) != 0) {
        u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 gf2 = nm::view::WrestlerView(w2).grab_flags();
        if ((gf2 & 0x100) != 0) {
            if ((cb & 8u) != 0) {
                if ((gf2 & 5) == 5) {
                    s32 mk = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(nm::view::WrestlerView(w2).slot() * 4));
                    return check_move_kind(mk, ((gf2 & 0x80) != 0) ? 0x8A : 0x80);
                }
                return 0;
            }
            native::ai_set_plan(0x1A);
            return 1;
        }
        if ((gf2 & 0x684) == 0 && (nm::view::AiRecordView(ar4).ai_flags() & 0x10u) != 0) {
            s32 rnd = native::math_random_0_to_999();
            s32 adj = (rnd < 0) ? (rnd + 3) : rnd;
            s32 rem = rnd - ((adj >> 2) * 4);
            return set_built_and_advance(*P<u16>(nm::addr::corner_stick_bits + (u32)(rem * 2)));
        }
        return 0;
    }

    // Special-move choice.
    if ((cb & 8u) != 0) {
        u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 gf3 = nm::view::WrestlerView(w3).grab_flags();
        if ((gf3 & 0x105) == 5) {
            bool has_gf7 = (gf3 & 0x80) != 0;
            bool want_gf7 = (cb & 0x10u) != 0;
            if (has_gf7 == want_gf7) {
                s32 mk = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(nm::view::WrestlerView(w3).slot() * 4));
                return check_move_kind(mk, want_gf7 ? 0x51 : 0x46);
            }
            nm::view::AiRecordView(ar4).buttons_pressed() = 0x20;
            nm::view::AiRecordView(ar4).buttons_held() = 0x20;
            nm::view::AiRecordView(ar4).plan_step() = 3;
            return 1;
        }
        return 0;
    }

    // Plain front/back grapple choice.
    bool has_gf2 = (nm::view::WrestlerView(nm::ai_wrestler_now()).grab_flags() & 4) != 0;
    bool want_gf2 = (cb & 0x4000u) != 0;
    if (has_gf2 != want_gf2) {
        return 0;
    }

    u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
    if ((nm::view::AiRecordView(ar3).choice_bits() & 0x10u) != 0) {
        if ((nm::view::WrestlerView(nm::ai_wrestler_now()).grab_flags() & 0x80) == 0) {
            nm::view::AiRecordView(ar3).buttons_pressed() = 0x20;
            nm::view::AiRecordView(ar3).buttons_held() = 0x20;
            nm::view::AiRecordView(ar3).plan_step() = 3;
            return 1;
        }
        native::ai_set_plan(0x1A);
        return 1;
    }
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).grab_flags() & 0x80) == 0) {
        native::ai_set_plan(0x1A);
        return 1;
    }
    return 0;
}

// func_800FE508 (ai_plan_6_strike)
// CPU plan 6: strike. Step 0 chooses the strike button (weapon swing if armed), step 1
// confirms the strike started, step 2 decides what follows once he is free again: a
// running attack, another strike, a grapple or a new plan.
void gwm_ai_plan_6_strike(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    s32 plan_step_below_2 = (plan_step < 2) ? 1 : 0;

    // Step 0: pick the button(s) for the strike.
    if (plan_step == 0) {
        if ((nm::view::AiRecordView(ai_record).place_bits() & 0xE0FEu) == 0) {
            u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(w2).held_flags() & 1u) != 0) {
                if ((nm::match_rules() & 0x2000) != 0) {
                    nm::view::AiRecordView(ai_record).buttons_held() = 0x10;
                } else {
                    nm::view::AiRecordView(ai_record).buttons_held() = 0x4000;
                }
            } else {
                s32 kind = 0;
                if (nm::view::AiRecordView(ai_record).target_situation() == 0x14) {
                    u32 w3 = nm::ref<u32>(nm::addr::ai_target_now);
                    s32 p3 = nm::view::WrestlerView(w3).posture() & 8;
                    kind = (p3 == 0) ? 4 : 5;
                }
                s32 btn = static_cast<s32>(native::maf_ai_pick_strike_buttons(1, kind, 0));
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (s16)btn;
            }
        } else {
            nm::view::AiRecordView(ai_record).buttons_held() = 0x4000;
        }
        u32 ar7 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 nps = nm::view::AiRecordView(ar7).plan_step() + 1;
        nm::view::AiRecordView(ar7).plan_step() = nps;
        return;
    }

    // Step 1: carry on only if the strike is actually under way.
    if (plan_step == 1) {
        if (nm::view::AiRecordView(ai_record).own_situation() == 8) {
            nm::view::AiRecordView(ai_record).plan_step() = 2;
        } else {
            native::ai_set_plan(0);
        }
    } else {
        if (plan_step_below_2 != 0) {
            return;
        }
        if (plan_step != 2) {
            return;
        }
    }

    // Step 2: once standing free again, choose the follow-up.
    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 own_sit = nm::view::AiRecordView(ar2).own_situation();
    if (own_sit != 1) {
        return;
    }

    s32 tsit = nm::view::AiRecordView(ar2).target_situation();
    s32 tsit_below_19 = (tsit < 0x13) ? 1 : 0;
    s32 tsit_below_17 = (tsit < 0x11) ? 1 : 0;
    if (tsit_below_19 != 0) {
        if (tsit_below_17 == 0) {
            u32 pb = nm::view::AiRecordView(ar2).place_bits();
            s32 pb_mask = (s32)(pb & 0x103u);
            if (pb_mask != 0 &&
                nm::f64_170_25() < (f64)nm::view::AiRecordView(ar2).estimate_of_68() &&
                native::core_chance_in_1000(nm::view::AiRecordView(ar2).skill_chance()) != 0) {
                native::gcf_ai_choose_running_attack_plan(1);
                return;
            }
        }
    }

    u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan = 0;
    if ((f64)nm::view::AiRecordView(ar4).estimate_of_68() < nm::f64_160_30()) {
        if (native::core_chance_in_1000(nm::view::AiRecordView(ar4).skill_chance()) != 0 &&
            native::core_chance_in_1000(0xFA) != 0) {
            u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar5).plan_step() = 0;
            return;
        }
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 hf0 = nm::view::WrestlerView(w).held_flags() & 1;
        if (hf0 == 0) {
            u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
            if (native::core_chance_in_1000(nm::view::AiRecordView(ar6).skill_chance()) != 0) {
                u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 ts2 = nm::view::AiRecordView(ar3).target_situation();
                if (ts2 == 8) {
                    nm::view::AiRecordView(ar3).buttons_held() = 0x10;
                } else if (ts2 < 9) {
                    plan = (ts2 == 1) ? 1 : 0;
                } else if (ts2 == 0xB) {
                    if (native::core_chance_in_1000(0x1F4) != 0) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (s16)0x8000;
                    } else {
                        u32 ar8 = nm::ref<u32>(nm::addr::ai_record_now);
                        nm::view::AiRecordView(ar8).buttons_held() = 0x20;
                    }
                } else {
                    plan = (ts2 == 0xE) ? 1 : 0;
                }
            } else {
            }
        }
    }
    native::ai_set_plan(plan);
}

// func_800EF950 (wrestler_state_200_climb_cage_from_ring)
// State 200: climbing the cage from inside the ring. Slides to the wall and climbs on;
// then the player must keep pressing buttons to keep climbing. Enough presses (fewer with
// more spirit) let him go over the top; stopping makes him drop back down.
void gwm_wrestler_state_200_climb_cage_from_ring(P<void> step_context) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 phase_times_4 = (s32)(phase * 4u);
    if (phase >= 5u) {
        return;
    }

    auto advance_phase = [&]() {
        u32 hr = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        u32 np = static_cast<u32>(nm::view::WrestlerView(hr).phase()) + 1u;
        nm::view::WrestlerView(hr).phase() = np;
    };

    switch (phase) {
    // Phase 0: head for the wall and work out how many presses the climb will need.
    case 0: {
        u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        native::glc2_start_placement_slide((s32)hr2, 0, 0);
        u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        native::ama_start_animation((s32)hr3, 0x3238, 2);
        u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        s32 diff = 0x8C - (s32)nm::view::WrestlerView(hr4).spirit();
        if (diff < 0) {
            diff += 7;
        }
        nm::view::WrestlerView(hr4).flight_frames() = (s16)(diff >> 3);
        u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        nm::view::WrestlerView(hr5).turn_steps() = 0u;
        u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        u32 nw = static_cast<u32>(P<void>(nm::view::WrestlerView(hr6).nearest_wall()).a);
        nm::view::WrestlerView(hr6).corner() = (s16)((s32)nm::view::WallRecordView(nw).wall_number() - 1);
        advance_phase();
        [[fallthrough]];
    }
    // Phase 1: slide into position.
    case 1:
        if (native::chs_step_timed_slide((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a), 0) != 0) {
            advance_phase();
        }
        break;
    // Phase 2: getting onto the wall.
    case 2: {
        u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        s32 left = nm::view::WrestlerView(w).anim_frames_left();
        if (left == 1) {
            native::ama_start_animation((s32)w, 0x3239, 1);
            advance_phase();
        }
        break;
    }
    // Phase 3: climbing loop, driven by button presses; no press in a loop means let go.
    case 3: {
        u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        if (nm::view::WrestlerView(w).anim_frames_left() == 1) {
            u16 sc = nm::view::WrestlerView(w).state_counter();
            s32 nsc = sc & 0xFFFE;
            if ((sc & 1u) == 0) {
                native::ama_start_animation((s32)w, 0x323A, 3);
                advance_phase();
                break;
            }
            nm::view::WrestlerView(w).state_counter() = (u16)nsc;
        }
        s32 pressed_mask = nm::view::StepContextView(step_context).controls_pressed() & 0xC031;
        if (pressed_mask != 0) {
            u32 hr9 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
            nm::view::WrestlerView(hr9).state_counter() = (u16)(nm::view::WrestlerView(hr9).state_counter() | 1u);
            u32 hr10 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
            nm::view::WrestlerView(hr10).turn_steps() = (u16)(static_cast<u16>(nm::view::WrestlerView(hr10).turn_steps()) + 1u);
            u32 hr11 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
            s32 ts2 = (s32)(s16)static_cast<u16>(nm::view::WrestlerView(hr11).turn_steps());
                    s32 q = ts2 / 6;
            if (((ts2 % 6) << 16) == 0) {
                u32 tr = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).target_record()).a);
                if ((nm::view::WrestlerView(tr).area_bits() & 0x400u) != 0) {
                    s32 corner = nm::view::WrestlerView(hr11).corner();
                    s32 tz = nm::view::WrestlerView(tr).zone_index();
                    if (tz == corner) {
                        native::crowd_add_to_spirit((s32)hr11, 1);
                        native::crowd_add_to_spirit((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step_context).target_record()).a), -1);
                    }
                }
            }
            u32 hr12 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
            s32 ts3 = nm::view::WrestlerView(hr12).turn_steps();
            s32 ff = nm::view::WrestlerView(hr12).flight_frames();
            s32 lt = (ff < ts3) ? 1 : 0;
            if (lt != 0) {
                nm::view::WrestlerView(hr12).cage_bits() = (u8)(nm::view::WrestlerView(hr12).cage_bits() | 1u);
                u32 hr13 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
                nm::view::WrestlerView(hr13).turn_steps() = 0u;
            }
        }
        break;
    }
    // Phase 4: dropping back off the wall.
    case 4:
        native::maf_on_animation_ending((s32)step_context, 0);
        break;
    }
}

// func_8010C188 (ai_plan_127_128_129_climb_onto_cage)
// CPU plans 127-129: get onto the cage wall. Chooses which wall to use, walks along until
// lined up with it, then pushes toward it with C-Up to start climbing.
void gwm_ai_plan_127_128_129_climb_onto_cage(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();

    // Step 0: pick the wall direction (own side, the target's side, or straight up).
    if (plan_step == 0) {
        s32 plan = nm::view::AiRecordView(ai_record).plan();
        if (plan == 0x7F || plan == 0x80) {
            if (plan == 0x7F) {
            }
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 mf1 = nm::view::WrestlerView(w).meter_flags() & 2;
            if (mf1 != 0) {
                native::ai_set_plan(0x32);
                return;
            }
            s32 off;
            if (plan == 0x7F) {
                off = nm::view::AiRecordView(ai_record).own_vector_quadrant() * 2;
            } else {
                u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
                off = nm::view::WrestlerView(tgt).body_quadrant() * 2;
            }
            u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)off);
            nm::view::AiRecordView(ai_record).plan_step() = 1;
            nm::view::AiRecordView(ai_record).built_buttons() = stick;
        } else if (plan == 0x81) {
            nm::view::AiRecordView(ai_record).built_buttons() = 0x800u;
            nm::view::AiRecordView(ai_record).plan_step() = 2;
        } else if (plan < 0x81) {
        } else {
        }
        return;
    }

    // Step 1: move along the wall until within 180 units of its middle.
    if (plan_step == 1) {
        s32 plan2 = nm::view::AiRecordView(ai_record).plan();
        u8 qbyte;
        if (plan2 == 0x7F) {
            qbyte = nm::view::AiRecordView(ai_record).flag_43();
        } else {
            if (plan2 != 0x80) {
                native::ai_set_plan(0);
                return;
            }
            u32 w2 = nm::ref<u32>(nm::addr::ai_target_now);
            qbyte = nm::view::WrestlerView(w2).byte_67();
        }
        u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 state2 = nm::view::WrestlerView(w3).state();
        if (state2 != 1) {
            native::ai_set_plan(0);
            return;
        }
        s32 q = (s32)(s8)qbyte;
        s32 q_lt_2 = (q < 2) ? 1 : 0;
        auto advance_step = [&]() {
            u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 nps = nm::view::AiRecordView(ar2).plan_step() + 1;
            nm::view::AiRecordView(ar2).plan_step() = nps;
        };
        if (q == 0 || q == 2) {
            if (q == 2) {
            }
            f64 x = (f64)nm::ai_own_x();
            if (nm::ai_plan_127_129_f64_180() < x) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x200u;
            } else {
                if (x < nm::f64_minus_180_3()) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x100u;
                } else {
                    advance_step();
                }
            }
        } else if (q == 1 || q == 3) {
            if (q == 3) {
            }
            f64 z = (f64)nm::ai_own_z();
            if (nm::f64_180_10() < z) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x400u;
            } else {
                if (z < nm::f64_minus_180_4()) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x800u;
                } else {
                    advance_step();
                }
            }
        } else if (q >= 2) {
        }
        return;
    }

    // Step 2: press C-Up while pushing toward the wall.
    if (plan_step >= 2) {
        if (plan_step == 2) {
            u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 state = nm::view::WrestlerView(w4).state();
            if (state != 1) {
                native::ai_set_plan(0);
                return;
            }
            u16 built = nm::view::AiRecordView(ai_record).built_buttons();
            nm::view::AiRecordView(ai_record).buttons_pressed() = 8;
            nm::view::AiRecordView(ai_record).buttons_held() = built;
        }
    }
}

// func_8003B528 (pfs_repair_pack_id)
// Rebuilds a damaged Controller Pak ID block: makes a new ID from the old serial and a
// fresh random value, probes how many memory banks the pak really has, fills in the
// checksums and writes the ID to its four locations. Returns a pfs error code or 0.
s32 gwm_pfs_repair_pack_id(P<void> pfs, P<void> arg1, P<u16> new_id) {
    u8 block_buf[0x20];
    u8 buffer[0x20];
    static constexpr u16 kIdPages[4] = {1u, 3u, 4u, 6u};

    // New ID: mark as repaired, new random part, serial copied from the old ID.
    nm::view::OSPackIdView(new_id).repaired() = -1;
    nm::view::OSPackIdView(new_id).random() = native::os_get_count();
    s32 mid_lo = nm::view::OSPackIdView(arg1).serial_mid_low();
    nm::view::OSPackIdView(new_id).serial_mid_high() = nm::view::OSPackIdView(arg1).serial_mid_high();
    nm::view::OSPackIdView(new_id).serial_mid_low() = mid_lo;
    s32 lo_lo = nm::view::OSPackIdView(arg1).serial_low_low();
    nm::view::OSPackIdView(new_id).serial_low_high() = nm::view::OSPackIdView(arg1).serial_low_high();
    nm::view::OSPackIdView(new_id).serial_low_low() = lo_lo;

    s32 status = 0;
    if (nm::view::OSPfsView(pfs).activebank() != 0) {
        status = native::qcs_pfs_select_bank((s32)pfs, 0);
        if (status != 0) {
            return status;
        }
    }

    // Probe each bank: write a marker block, read it back, and stop at the first mismatch.
    s32 i = 0;
    for (;;) {
        status = native::qcs_pfs_select_bank((s32)pfs, i & 0xFF);
        if (status != 0) {
            return status;
        }
        status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, block_buf);
        if (status != 0) {
            return status;
        }
        block_buf[0] = (u8)(i | 0x80);
        for (u32 off = 1u; off < 0x20u; ++off) {
            block_buf[off] = (u8)(~block_buf[off]);
        }
        status = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, block_buf, 0);
        if (status != 0) {
            return status;
        }
        status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, buffer);
        if (status != 0) {
            return status;
        }
        s32 j = 0;
        while (j < 0x20 && buffer[j] == block_buf[j]) {
            j += 1;
        }
        if (j != 0x20) {
            break;
        }
        if (i > 0) {
            status = native::qcs_pfs_select_bank((s32)pfs, 0);
            if (status != 0) {
                return status;
            }
            status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, block_buf);
            if (status != 0) {
                return status;
            }
            if (block_buf[0] != 0x80u) {
                break;
            }
        }
        i += 1;
        if (i >= 0x3E) {
            break;
        }
    }

    if (nm::view::OSPfsView(pfs).activebank() != 0) {
        status = native::qcs_pfs_select_bank((s32)pfs, 0);
        if (status != 0) {
            return status;
        }
    }

    // Bank count, device id, version and the two checksums.
    u16 dev_id = nm::view::OSPackIdView(arg1).device_id();
    nm::view::OSPackIdView(new_id).banks() = (s8)i;
    nm::view::OSPackIdView(new_id).device_id() = (s16)(((i > 0) ? 1 : 0) | (dev_id & 0xFFFE));
    u8 ver = nm::view::OSPackIdView(arg1).version();
    nm::view::OSPackIdView(new_id).inverted_checksum() = 0u;
    nm::view::OSPackIdView(new_id).checksum() = 0u;
    nm::view::OSPackIdView(new_id).version() = ver;

    for (u32 off = 0u; off < 0x1Cu; off += 2u) {
        u32 word = *P<u16>(new_id + (s32)off);
        nm::view::OSPackIdView(new_id).checksum() = (u16)(nm::view::OSPackIdView(new_id).checksum() + word);
        nm::view::OSPackIdView(new_id).inverted_checksum() = (u16)(nm::view::OSPackIdView(new_id).inverted_checksum() + ~word);
    }

    // Write the new ID to its four pages, then read one back to verify it.
    for (s32 k = 0; k < 4; ++k) {
        status = native::gcf_cont_ram_write(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (s32)kIdPages[k], (s32)new_id, 1);
        if (status != 0) {
            return status;
        }
    }

    status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 1, block_buf);
    if (status != 0) {
        return status;
    }
    for (u32 off = 0u; off < 0x20u; ++off) {
        if (block_buf[off] != *P<u8>(new_id + (s32)off)) {
            return 0xB;
        }
    }
    return 0;
}

// func_80104E18 (ai_plan_51_running_attack_into_corner)
// CPU plan 51: running attack on a man in the corner. Step 0 lines up with him, step 1
// starts the run and decides which strike to use and from how far, step 2 presses the
// strike on reaching that distance (or occasionally pulls out of the run).
void gwm_ai_plan_51_running_attack_into_corner(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    s32 plan_step_below_2 = (plan_step < 2) ? 1 : 0;

    // Step 1: start running (C-Down) and choose the strike and its trigger distance.
    if (plan_step == 1) {
        u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        nm::view::AiRecordView(ai_record).buttons_held() = 4u;
        s32 slot = nm::view::WrestlerView(w4).slot();
        bool use_weapon = false;
        if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot) == 0) {
            u32 hf = nm::view::WrestlerView(w4).held_flags();
            s32 hf0 = (s32)(hf & 1u);
            use_weapon = (hf0 != 0);
        }
        if (use_weapon) {
            u16 btn = ((nm::match_rules() & 0x2000) != 0) ? 0x10u : 0x4000u;
            nm::view::AiRecordView(ai_record).built_buttons() = btn;
            u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar4).plan_distance() = *P<f32>(static_cast<u32>(nm::view::AiRecordView(ar4).level_values()) + 0x70u);
        } else {
            u32 w = nm::ref<u32>(nm::addr::ai_target_now);
            s32 p3 = nm::view::WrestlerView(w).posture() & 8;
            s32 kind = (p3 != 0) ? 7 : 6;
            s32 idx = 0;
            s32 btn = static_cast<s32>(native::maf_ai_pick_strike_buttons_native(1, static_cast<u32>(kind), idx));
            nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = (u16)btn;
            u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar3).plan_distance() = *P<f32>(static_cast<u32>(nm::view::AiRecordView(ar3).level_values()) + (u32)(idx * 8));
        }
        u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 nps = nm::view::AiRecordView(ar6).plan_step() + 1;
        nm::view::AiRecordView(ar6).plan_step() = nps;
        return;
    }

    // Step 0: sidestep toward the target's side until far enough away to run.
    if (plan_step_below_2 != 0) {
        if (plan_step == 0) {
            if (!((f64)nm::view::AiRecordView(ai_record).estimate_of_68() < nm::f64_220_2())) {
                nm::view::AiRecordView(ai_record).plan_step() = 1;
            } else {
                s32 q = nm::view::AiRecordView(ai_record).target_vector_quadrant();
                u16 stick = *P<u16>(nm::addr::ai_quadrant_side_sticks + (u32)(q * 2));
                nm::view::AiRecordView(ai_record).buttons_held() = stick;
            }
        }
        return;
    }

    // Step 2: mid-run; strike when in range, otherwise sometimes break off.
    if (plan_step != 2) {
        return;
    }

    s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
    s32 own_lt_5 = (own_sit < 5) ? 1 : 0;
    if (own_sit == 4) {
        native::ai_set_plan(0x77);
        return;
    }
    if (own_lt_5 == 0) {
        if (own_sit == 5) {
        } else {
            if (own_sit != 8) {
                native::ai_set_plan(0);
            }
        }
        return;
    }

    if (own_sit != plan_step) {
        native::ai_set_plan(0);
        return;
    }

    u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    s32 phase = nm::view::WrestlerView(w2).phase();
    if (phase != own_sit) {
        return;
    }

    if ((f64)nm::view::AiRecordView(ai_record).target_distance() < ((f64)nm::view::AiRecordView(ai_record).plan_distance() + nm::f64_20())) {
        u16 built = nm::view::AiRecordView(ai_record).built_buttons();
        nm::view::AiRecordView(ai_record).buttons_held() = built;
        return;
    }

    s32 tsit = nm::view::AiRecordView(ai_record).target_situation();
    if (tsit == 0x14) {
        return;
    }
    if (tsit == 0x1E) {
        return;
    }
    if (native::core_chance_in_1000(nm::view::AiRecordView(ai_record).skill_chance()) == 0) {
        return;
    }
    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
    if (!(nm::f64_160_35() < (f64)nm::view::AiRecordView(ar2).estimate_of_68())) {
        return;
    }
    u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w3).held_flags() & 1u) != 0) {
        if (nm::ai_personality() == 3) {
            nm::view::AiRecordView(ar2).buttons_pressed() = 0xF00;
            return;
        }
    } else {
    }
    if (native::core_chance_in_1000(0x1F4) != 0) {
        nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = 0xF00;
    } else {
        u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ar5).buttons_held() = 0x10;
    }
}

// func_8010E9E8 (wrestler_state_24_in_corner)
// State 24: thrown into the corner. Hits the turnbuckle, takes the move's damage, then
// stays slumped until a mash-out timer expires (or the match ends) and recovers. A hard
// whip that sets run flag 0x40 makes him rebound out instead.
void gwm_wrestler_state_24_in_corner(P<void> step, s32 arg3) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 phase_times_4 = (s32)(phase * 4u);
    if (phase >= 7u) {
        return;
    }

    auto start_and_advance = [&](s32 file, s32 mode) {
        native::ama_start_animation((s32)his_record, (u32)file, mode);
        s32 np = nm::view::WrestlerView(his_record).phase() + 1;
        nm::view::WrestlerView(his_record).phase() = np;
    };

    switch (phase) {
    // Phase 0: snap to the corner spot, play the impact and turn to face out.
    case 0: {
        s32 corner = nm::view::WrestlerView(his_record).corner();
        s32 spot = native::brc_place_at_fixed_spot(P<void>(his_record), corner, 0);
        u16 f8a = nm::view::WrestlerView(his_record).flags_8a();
        native::ama_start_animation((s32)his_record, static_cast<u32>(((-(s32)(f8a & 1u)) & 0x2F13) | 0x2F12), 2);
        if (native::pmc_turn_toward((s32)his_record, spot, 0x155, 0) != 0) {
            s32 f8a0 = nm::view::WrestlerView(his_record).flags_8a() & 1;
            bool special_6 = false;
            if (f8a0 == 0) {
                u32 rf = nm::view::WrestlerView(his_record).run_flags();
                s32 rf6 = (s32)(rf & 0x40u);
                special_6 = (rf6 != 0);
            }
            if (special_6) {
                native::ama_start_animation((s32)his_record, 0x2F1C, 2);
                nm::view::WrestlerView(his_record).phase() = 6;
            } else {
                u16 f8a3 = nm::view::WrestlerView(his_record).flags_8a();
                start_and_advance(((-(s32)(f8a3 & 1u)) & 0x2F15) | 0x2F14, 2);
            }
        }
        break;
    }
    // Phase 1: when the impact animation ends, apply the corner move's damage.
    case 1: {
        s32 pos = nm::view::WrestlerView(his_record).posture() | 1;
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        nm::view::WrestlerView(his_record).posture() = (u8)pos;
        if (left <= 0) {
            native::wrs_set_current_move((s32)his_record, 0xD);
            native::wh_copy_move_to_other((s32)his_record, (s32)his_record);
            native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)his_record);
            native::eng_set_phase((s32)his_record, 2);
        }
        break;
    }
    // Phases 2-3: start the dazed loop and its escape timer.
    case 2: {
        s32 dt = native::gce_compute_down_time((s32)his_record, 0, 2, arg3);
        nm::view::WrestlerView(his_record).down_timer() = (s16)dt;
        nm::view::WrestlerView(his_record).roll_factor() = 0u;
        native::gcf_track_mash_presses(P<void>(his_record), 0, 0, 0);
        s32 np = nm::view::WrestlerView(his_record).phase() + 1;
        nm::view::WrestlerView(his_record).phase() = np;
        [[fallthrough]];
    }
    case 3: {
        s32 corner = nm::view::WrestlerView(his_record).corner();
        native::brc_place_at_fixed_spot((s32)his_record, corner, 1);
        u16 f8a4 = nm::view::WrestlerView(his_record).flags_8a();
        native::ama_start_animation((s32)his_record, static_cast<u32>(((-(s32)(f8a4 & 1u)) & 0x2F19) | 0x2F18), 0);
        nm::view::WrestlerView(his_record).roll_factor() = (u8)(static_cast<u8>(nm::view::WrestlerView(his_record).roll_factor()) + 1u);
        nm::view::WrestlerView(his_record).phase() = nm::view::WrestlerView(his_record).phase() + 1;
        [[fallthrough]];
    }
    // Phase 4: dazed in the corner; mashing shortens the wait.
    case 4: {
        nm::view::WrestlerView(his_record).posture() = (u8)(nm::view::WrestlerView(his_record).posture() | 5u);
        s32 mff6 = nm::match_fade_flags() & 0x40;
        if (mff6 != 0) {
            s32 mf2 = nm::view::WrestlerView(his_record).match_flags() & 4;
            if (mf2 != 0) {
                u16 f8a5 = nm::view::WrestlerView(his_record).flags_8a();
                start_and_advance(((-(s32)(f8a5 & 1u)) & 0x2F1B) | 0x2F1A, 2);
                break;
            }
        }
        if (native::core_count_down_timer_mashing(P<void>(his_record), (s32)nm::view::StepContextView(step).controls_pressed(), 0) != 0) {
            s32 taunt = nm::view::StepContextView(step).taunt_input();
            if (taunt != 0) {
                nm::view::WrestlerView(his_record).down_timer() = 0;
            } else {
                u16 f8a5 = nm::view::WrestlerView(his_record).flags_8a();
                start_and_advance(((-(s32)(f8a5 & 1u)) & 0x2F1B) | 0x2F1A, 0);
            }
        }
        break;
    }
    // Phase 5: coming out of the corner.
    case 5: {
        s32 pos3 = nm::view::WrestlerView(his_record).posture() | 3;
        nm::view::WrestlerView(his_record).posture() = (u8)pos3;
        native::eng_push_out_of_walls((s32)his_record, 0x40000000, 0, 2);
        native::maf_on_animation_ending((s32)step, 0);
        break;
    }
    // Phase 6: rebounding straight back out.
    case 6: {
        s32 f8c = nm::view::WrestlerView(his_record).flags_8c() | 0x40;
        nm::view::WrestlerView(his_record).flags_8c() = (u16)f8c;
        native::wh_find_touching_wrestler((s32)his_record, 0x40800000);
        native::maf_on_animation_ending((s32)step, 0x200);
        break;
    }
    }
}

// func_8011A06C (wrestler_state_128_held_struggling)
// State 128: caught in a hold applied from a grapple (the holder is in state 127). Slides
// into the held position, then struggles on a mash timer; winning it flags the holder to
// release. Plays the matching release animation at the end.
void gwm_wrestler_state_128_held_struggling(s32 step, s32 arg2, s32 arg3) {

    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    u32 target_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 phase_times_4 = (s32)(phase * 4u);
    if (phase >= 6u) {
        return;
    }

    auto advance_phase = [&]() {
        s32 np = nm::view::WrestlerView(his_record).phase() + 1;
        nm::view::WrestlerView(his_record).phase() = np;
    };

    switch (phase) {
    // Phases 0-1: move into the held position (not needed for holds without flag 0x20).
    case 0: {
        s32 gf5 = nm::view::WrestlerView(target_record).grab_flags() & 0x20;
        if (gf5 == 0) {
            native::ama_start_animation((s32)his_record, 0x3162, 6);
            nm::view::WrestlerView(his_record).phase() = 2;
            break;
        }
        native::glc2_start_placement_slide((s32)his_record, (s32)target_record, 0);
        s32 taf = nm::view::WrestlerView(target_record).anim_file();
        native::ama_start_animation((s32)his_record, taf + 1, 2);
        advance_phase();
        [[fallthrough]];
    }
    case 1:
        if (native::chs_step_timed_slide((s32)his_record, 0) != 0) {
            advance_phase();
        }
        break;
    // Phase 2: hold applied; start the struggle loop and the escape timer.
    case 2: {
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left <= 0) {
            s32 taf = nm::view::WrestlerView(target_record).anim_file();
            native::ama_start_animation((s32)his_record, taf + 1, 0);
            s32 dt = native::gce_compute_down_time(P<void>(his_record), P<void>(target_record), 5u, 0);
            nm::view::WrestlerView(his_record).down_timer() = (s16)dt;
            s32 gf2 = nm::view::WrestlerView(target_record).grab_flags() & 4;
            if (gf2 != 0) {
                s32 ndt = dt + (((s32)(s16)dt + (s32)((u32)(dt << 16) >> 31)) >> 1);
                nm::view::WrestlerView(his_record).down_timer() = (s16)ndt;
            }
            native::gcf_track_mash_presses(P<void>(his_record), 0, 0, 0);
            advance_phase();
        }
        break;
    }
    // Phase 3: struggling until the hold is broken, released or escaped.
    case 3: {
        if ((nm::view::WrestlerView(target_record).grab_flags() & 0x20) == 0) {
            nm::view::WrestlerView(his_record).flags_80() = (u16)(nm::view::WrestlerView(his_record).flags_80() | 0x280u);
        }
        s32 tstate = nm::view::WrestlerView(target_record).state();
        if (tstate != 0x7F) {
            advance_phase();
            break;
        }
        s32 bf2 = nm::view::WrestlerView(target_record).break_flags() & 4;
        if (bf2 != 0) {
            native::eng_set_phase((s32)his_record, -1);
        } else if (static_cast<s32>(native::core_count_down_timer_mashing((s32)his_record, (s32)nm::view::StepContextView((u32)step).controls_pressed(), arg3)) != 0) {
            if (nm::view::StepContextView((u32)step).taunt_input() != 0) {
                nm::view::WrestlerView(his_record).down_timer() = 0;
            } else {
                nm::view::WrestlerView(target_record).break_flags() = (u16)(nm::view::WrestlerView(target_record).break_flags() | 2u);
            }
        }
        s32 gf5 = nm::view::WrestlerView(target_record).grab_flags() & 0x20;
        if (gf5 == 0) {
            native::core_push_out_of_walls_carrying((s32)his_record, (s32)target_record, 0, 0x40000000, 2);
        }
        break;
    }
    // Phases 4-5: release animation, then back to normal.
    case 4: {
        s32 gf5 = nm::view::WrestlerView(target_record).grab_flags() & 0x20;
        s32 file = 0x3160;
        if (gf5 == 0) {
            s32 tstate2 = nm::view::WrestlerView(target_record).state();
            file = 0x3168;
            if (tstate2 == 0x7F) {
                s32 bf0 = nm::view::WrestlerView(target_record).break_flags() & 1;
                if (bf0 != 0) {
                    file = 0x3166;
                }
            }
        }
        native::ama_start_animation((s32)his_record, file, 0);
        nm::view::WrestlerView(his_record).phase() = nm::view::WrestlerView(his_record).phase() + 1;
        [[fallthrough]];
    }
    case 5: {
        s32 nf80 = nm::view::WrestlerView(his_record).flags_80() | 1;
        nm::view::WrestlerView(his_record).flags_80() = (u16)nf80;
        native::eng_push_out_of_walls((s32)his_record, 0x40000000, 0, 2);
        native::maf_on_animation_ending(step, 0);
        break;
    }
    }
}

// func_8013FBB8 (wrestler_state_79_knocked_down)
// State 79: knocked down. Lies through the knockdown animation; afterwards the player may
// stay down by holding R (for up to 60 frames) and act from the mat, or get up, turning
// toward his travel direction as he rises.
void gwm_wrestler_state_79_knocked_down(P<void> step, s32 arg2, s32 arg3) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 phase_times_4 = (s32)(phase * 4u);

    auto push_walls = [&]() {
        native::eng_push_out_of_walls((s32)his_record, 0x40000000, 0, 0xFFFFE);
    };

    if (phase >= 6u) {
        push_walls();
        return;
    }

    switch (phase) {
    // Phases 0-1: fall and lie until the animation ends.
    case 0: {
        s32 file = native::gameplay_knocked_down_animation((s32)his_record);
        native::ama_start_animation((s32)his_record, file, 6);
        nm::view::WrestlerView(his_record).slide_steps() = 0x3Cu;
        u32 np = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
        nm::view::WrestlerView(his_record).phase() = np;
        [[fallthrough]];
    }
    case 1: {
        native::wh_find_touching_wrestler((s32)his_record, 0x41000000);
        s32 nf8a = nm::view::WrestlerView(his_record).flags_8a() | 0x6000;
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        nm::view::WrestlerView(his_record).flags_8a() = (u16)nf8a;
        if (left <= 0) {
            native::wrs_finish_animation_file((s32)his_record);
            bool started_hold = false;
            if (native::pmc_match_play_on_hold() == 0) {
                s32 b4 = nm::view::StepContextView(step).controls_held() & 0x10;
                if (b4 != 0) {
                    native::ama_start_animation((s32)his_record, 0x2F8B, 1);
                    u32 np = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
                    nm::view::WrestlerView(his_record).phase() = np;
                    started_hold = true;
                }
            }
            if (!started_hold) {
                native::eng_set_phase((s32)his_record, 3);
            }
        }
        push_walls();
        break;
    }
    // Phase 2: staying down on purpose; can taunt, roll, or grab from the mat.
    case 2: {
        native::nm_teams_retarget((s32)his_record, (s32)nm::view::StepContextView(step).controls_pressed(), arg2, arg3);
        s32 tang = nm::view::WrestlerView(his_record).travel_angle();
        native::pmc_turn_toward((s32)his_record, tang, 0x71, 0x200);
        s32 taunt = nm::view::StepContextView(step).taunt_input();
        if (taunt != 0) {
            native::wh_change_state((s32)his_record, 0x1B);
            nm::view::WrestlerView(his_record).phase() = 2u;
            break;
        }
        s32 b5 = nm::view::StepContextView(step).controls_held() & 0x20;
        if (b5 != 0) {
            u32 cf = nm::view::WrestlerView(his_record).control_flags();
            s32 cf0 = (s32)(cf & 1u);
            if (cf0 == 0) {
                native::ama_start_animation((s32)his_record, 0x2F8C, 1);
                nm::view::WrestlerView(his_record).phase() = 5u;
                break;
            }
        }
        u32 ss = (u32)static_cast<u16>(nm::view::WrestlerView(his_record).slide_steps()) - 1u;
        nm::view::WrestlerView(his_record).slide_steps() = (u16)ss;
        u16 held = nm::view::StepContextView(step).controls_held();
        if ((held & 0x10u) == 0) {
            u32 np = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
            nm::view::WrestlerView(his_record).phase() = np;
            push_walls();
        } else if ((ss & 0x8000u) != 0) {
            u32 np = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
            nm::view::WrestlerView(his_record).phase() = np;
        } else {
            s32 b14 = held & 0x4000;
            if ((held & 0x8000u) != 0) {
                native::wh_change_state((s32)his_record, 0x50);
                nm::view::WrestlerView(his_record).phase() = 7u;
            } else if (b14 != 0) {
                native::wh_change_state((s32)his_record, 0x25);
            } else {
                push_walls();
            }
        }
        break;
    }
    // Phase 3: start getting up, spreading the turn over the animation.
    case 3: {
        native::ama_start_animation((s32)his_record, 0x2F7D, 1);
        s32 diff = native::math_angle_difference(nm::view::WrestlerView(his_record).travel_angle(), nm::view::WrestlerView(his_record).facing());
        s32 ap = nm::view::WrestlerView(his_record).anim_param();
        s32 sturn = LIFT_DIV(diff, ap);
        nm::view::WrestlerView(his_record).phase() = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
        nm::view::WrestlerView(his_record).slide_turn() = sturn;
        push_walls();
        break;
    }
    // Phases 4-5: rising; finished by the knockdown-end handler.
    case 4:
        nm::view::WrestlerView(his_record).facing() = native::math_add_angles(nm::view::WrestlerView(his_record).facing(), nm::view::WrestlerView(his_record).slide_turn());
        [[fallthrough]];
    case 5: {
        native::wh_find_touching_wrestler((s32)his_record, 0x40800000);
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left <= 0) {
            native::tfs_end_knockdown_by_input((s32)step);
        }
        push_walls();
        break;
    }
    }
}

// func_800EF258 (wrestler_state_196_climb_over_cage_top)
// State 196: on top of the cage wall. Climbs up to sit on top, where button presses run
// down a timer before he can go over; holding down long enough (or the match ending)
// makes him climb back, and sitting there slowly costs spirit.
void gwm_wrestler_state_196_climb_over_cage_top(P<void> step_context) {
    u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
    s32 sc_off = (nm::view::WrestlerView(wrestler).state_counter() & 1) * 4;
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    auto advance_phase = [&]() {
        u32 hr = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
        s32 np = nm::view::WrestlerView(hr).phase() + 1;
        nm::view::WrestlerView(hr).phase() = np;
    };

    // Phases 0-1: climb onto the top and set how long he must stay there.
    if (phase == 0) {
        native::ama_start_animation((s32)wrestler, sc_off + 0x3245, 0xE);
        advance_phase();
        return;
    }

    if (phase == 1) {
        s32 left = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (left == phase) {
            native::ama_start_animation((s32)wrestler, sc_off + 0x3246, 9);
            u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
            u8 mf2 = nm::view::WrestlerView(hr6).meter_flags();
            s32 rnd = native::math_random_0_to_999();
            u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
                s32 rem = rnd % 10;
            nm::view::WrestlerView(hr7).flight_frames() = (s16)((((mf2 & 4u) == 0 ? 0x1E : 0) | 0x14) - 5 + rem);
            u32 hr8 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
            nm::view::WrestlerView(hr8).climb_hold_steps() = 0u;
            advance_phase();
        }
        return;
    }

    if (phase_below_2 != 0) {
        return;
    }

    // Phase 2: sitting on top; go over, climb back down, or keep waiting.
    if (phase == 2) {
        nm::view::WrestlerView(wrestler).cage_bits() = (u8)(nm::view::WrestlerView(wrestler).cage_bits() | 8u);
        s32 mff6 = nm::match_fade_flags() & 0x40;
        bool run_block_21 = false;
        if (mff6 != 0) {
            native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a), 0xC7);
            run_block_21 = true;
        } else {
            u32 hr = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
            s32 ff = nm::view::WrestlerView(hr).flight_frames();
            if (ff < 0) {
                s32 mf = nm::view::WrestlerView(hr).match_flags() & 0x1001;
                if (mf == 0) {
                    u32 tr = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).target_record()).a);
                    s32 ts = nm::view::WrestlerView(tr).state();
                    if (ts != 0xC5) {
                        s32 sc0 = nm::view::WrestlerView(hr).state_counter() & 1;
                        if (sc0 != 0) {
                            native::ama_set_wrestler_state((s32)hr, 0xC5);
                        } else {
                            native::ama_set_wrestler_state((s32)hr, 0xC4);
                            u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
                            s32 nsc = nm::view::WrestlerView(hr2).state_counter() | 1;
                            nm::view::WrestlerView(hr2).state_counter() = (u16)nsc;
                        }
                    }
                }
            } else {
                if ((nm::view::StepContextView(step_context).controls_pressed() & 0xC030u) != 0) {
                    nm::view::WrestlerView(hr).flight_frames() = (s16)(ff - 1);
                }
                run_block_21 = true;
            }
        }
        if (run_block_21) {
            s32 hb = static_cast<s32>(((static_cast<u32>(nm::view::StepContextView(step_context).controls_held()) << 16) | static_cast<u32>(nm::view::StepContextView(step_context).controls_pressed())) & 0x04000008u);
            bool climb_down = (hb == 0x04000008);
            if (!climb_down) {
                if ((nm::view::StepContextView(step_context).controls_held() & 0x400u) != 0) {
                    u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
                    s32 hs = (s32)nm::view::WrestlerView(hr3).climb_hold_steps() + 1;
                    nm::view::WrestlerView(hr3).climb_hold_steps() = (u16)hs;
                    s32 lt21 = ((s32)(s16)hs < 0x15) ? 1 : 0;
                    if (lt21 == 0) {
                        climb_down = true;
                    }
                } else {
                    nm::view::WrestlerView(nm::view::StepContextView(step_context).his_record()).climb_hold_steps() = 0u;
                }
            }
            if (climb_down) {
                u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
                native::ama_start_animation((s32)w, sc_off + 0x3247, 0xE);
                advance_phase();
            } else {
                u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
                s32 left = nm::view::WrestlerView(w2).anim_frames_left();
                if (left == 1) {
                    native::crowd_add_to_spirit((s32)w2, -5);
                    w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
                }
                s32 mf0 = nm::view::WrestlerView(w2).meter_flags() & 1;
                if (mf0 != 0) {
                    s32 file = native::phys_cage_fall_file((s32)w2);
                    u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
                    native::ama_start_animation((s32)hr5, file, 0xE);
                    native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a), 0xC6);
                }
            }
        }
    } else {
        // Phase 3: climbing back down.
        if (phase == 3) {
            native::maf_on_animation_ending((s32)step_context, 0);
        }
    }
}

// func_80024F84 (set_match_object_model)
// Updates a match object's (weapon, ladder, table...) model: switches its mesh when the
// kind changes, attaches it to a wrestler's hand bone when picked up, or leaves it in the
// world at the hand's last position when dropped. `place` receives or supplies the world
// placement when given.
void gwm_set_match_object_model_native(s32 object, s32 holder, s32 kind, nm::ObjectPlacement* place) {
    s32 kind_kept = kind;
    s32 changed = 0;
    s32 obj_s16 = (s32)(s16)object;
    s32 bone_off = obj_s16 * 0xDC;
    u32 model = nm::addr::match_object_bones + (u32)bone_off;
    s32 shape_off = obj_s16 * 0x8C;
    s32 kind_s16 = (s32)(s16)kind;

    // Kind or non-destructive weapon variant changed: swap the mesh / texture animation, or hide it for kinds 0x21 and up.
    if (kind_s16 != *P<s8>(nm::addr::object_shape_kind + (u32)shape_off) ||
        (kind_s16 >= 0 && kind_s16 < 0x1F && native::weapons_slot_changed(obj_s16))) {
        if ((u32)(kind & 0xFFFF) >= 0x21u) {
            kind_kept = -1;
            *P<s8>(nm::addr::object_shape_kind_entry + (u32)shape_off) = 0;
            u32 dobj = static_cast<u32>(static_cast<P<void>>(nm::view::BoneView(model).draw_object()).a);
            *P<s32>(dobj) = *P<s32>(dobj) | 0x80;
        } else {
            *P<u8>(nm::addr::object_shape_kind_entry + (u32)shape_off) = *P<u8>(nm::addr::match_object_point_counts + (u32)kind_s16);
            if (kind_s16 < 0x1F) {
                if (kind_s16 == 0x19) {
                    u32 la = nm::ref<u32>(nm::addr::ladder_piece_a);
                    *P<s32>(la) &= ~0x80;
                    u32 lb = nm::ref<u32>(nm::addr::ladder_piece_b);
                    *P<s32>(lb) &= ~0x80;
                } else {
                    u32 dobj = static_cast<u32>(static_cast<P<void>>(nm::view::BoneView(model).draw_object()).a);
                    *P<s32>(dobj) &= ~0x80;
                    if (!native::weapons_on_set_model(obj_s16, kind_s16, model)) {
                        s32 koff = kind_s16 * 4;
                        native::gta_attach_part_mesh_from_pool((s32)model, *P<s32>(nm::addr::match_object_kind_meshes + (u32)koff), *P<s32>(nm::addr::object_model_pools + (u32)koff), 0);
                    }
                }
            } else if (kind_s16 == 0x1F) {
                u32 dobj = static_cast<u32>(static_cast<P<void>>(nm::view::BoneView(model).draw_object()).a);
                *P<s32>(dobj) &= ~0x80;
                native::wr_set_object_texture_animation(obj_s16, 6);
            } else {
                u32 dobj = static_cast<u32>(static_cast<P<void>>(nm::view::BoneView(model).draw_object()).a);
                s8 b = *P<s8>(nm::addr::anim_stream_pause_flag);
                *P<s32>(dobj) &= ~0x80;
                if (b == 0) {
                    s32 r = native::math_next_random();
                    s32 adj = (r < 0) ? (r + 7) : r;
                    *P<s8>(nm::addr::match_object_texture_variant + (u32)obj_s16) = (s8)(r - ((adj >> 3) * 8));
                }
                native::wr_set_object_texture_animation(obj_s16, (s32)*P<u8>(nm::addr::object_texture_variant_anims + (u32)*P<s8>(nm::addr::match_object_texture_variant + (u32)obj_s16)));
            }
        }
        changed = 1;
        *P<s8>(nm::addr::object_shapes + (u32)shape_off) = 0;
        *P<s8>(nm::addr::object_shape_kind + (u32)shape_off) = (s8)kind_kept;
    }

    // Holder changed: parent to the new holder's hand, or release into the world.
    s32 cur_holder = (s32)(s8)*P<u8>(nm::addr::object_shape_holder + (u32)shape_off);
    s32 holder_s16 = (s32)(s16)holder;
    if (holder_s16 == cur_holder) {
        if (cur_holder == -1 && *P<s8>(nm::addr::object_shape_kind + (u32)shape_off) != -1 && place != nullptr) {
            *P<f32>(nm::addr::object_shape_pos_x + (u32)shape_off) = -place->x;
            *P<f32>(nm::addr::object_shape_pos_y + (u32)shape_off) = place->y;
            *P<f32>(nm::addr::object_shape_pos_z + (u32)shape_off) = place->z;
            *P<s32>(nm::addr::object_shape_rot_x + (u32)shape_off) = place->rot_x;
            *P<s32>(nm::addr::object_shape_rot_y + (u32)shape_off) = place->rot_y;
            *P<s32>(nm::addr::object_shape_rot_z + (u32)shape_off) = place->rot_z;
            *P<s32>(nm::addr::object_shape_turn_y + (u32)shape_off) = place->turn_y;
        }
    } else {
        if (holder_s16 >= 0) {
            nm::view::BoneView(model).parent() = P<void>((s32)(nm::addr::model_slot_hand_bone + (u32)(holder_s16 * 0x1810)));            *P<s32>(nm::addr::object_shape_turn_y + (u32)shape_off) = 0;
            *P<s32>(nm::addr::object_shape_rot_x + (u32)shape_off) = 0;
            *P<s32>(nm::addr::object_shape_rot_y + (u32)shape_off) = 0;
            *P<s32>(nm::addr::object_shape_rot_z + (u32)shape_off) = 0;
            changed = 1;
        } else {
            nm::view::BoneView(model).parent() = P<void>(0);            f64 scale = nm::f64_11p377777777777778();
            s32 h2 = *P<s8>(nm::addr::object_shape_holder + (u32)shape_off);
            s32 h3 = *P<s8>(nm::addr::object_shape_holder + (u32)shape_off);
            *P<s32>(nm::addr::object_shape_turn_y + (u32)shape_off) = LIFT_TRUNC_W_D((f64)*P<f32>(nm::addr::wrestler_model_heading + (u32)(h2 * 0xB24)) * scale);
            s32 h4 = *P<s8>(nm::addr::object_shape_holder + (u32)shape_off);
            *P<s32>(nm::addr::object_shape_rot_x + (u32)shape_off) = LIFT_TRUNC_W_D((f64)*P<f32>(nm::addr::slot_hand_bone_angle_x + (u32)(h3 * 0xB24)) * scale);
            s32 h5 = *P<s8>(nm::addr::object_shape_holder + (u32)shape_off);
            *P<s32>(nm::addr::object_shape_rot_y + (u32)shape_off) = LIFT_TRUNC_W_D((f64)*P<f32>(nm::addr::slot_hand_bone_angle_y + (u32)(h4 * 0xB24)) * scale);
            f32 az = *P<f32>(nm::addr::slot_hand_bone_angle_z + (u32)(h5 * 0xB24));
            f32 rz = *P<f32>(nm::addr::object_shape_release_z + (u32)shape_off);
            f32 ry = *P<f32>(nm::addr::object_shape_release_y + (u32)shape_off);
            *P<f32>(nm::addr::object_shape_pos_x + (u32)shape_off) = *P<f32>(nm::addr::object_shape_world_x + (u32)shape_off);
            *P<f32>(nm::addr::object_shape_pos_z + (u32)shape_off) = rz;
            *P<f32>(nm::addr::object_shape_pos_y + (u32)shape_off) = ry;
            *P<s32>(nm::addr::object_shape_rot_z + (u32)shape_off) = LIFT_TRUNC_W_D((f64)az * scale);
            if (place != nullptr) {
                place->x = -*P<f32>(nm::addr::object_shape_pos_x + (u32)shape_off);
                place->y = *P<f32>(nm::addr::object_shape_pos_y + (u32)shape_off);
                place->z = *P<f32>(nm::addr::object_shape_pos_z + (u32)shape_off);
                place->rot_x = *P<s32>(nm::addr::object_shape_rot_x + (u32)shape_off);
                place->rot_y = *P<s32>(nm::addr::object_shape_rot_y + (u32)shape_off);
                place->rot_z = *P<s32>(nm::addr::object_shape_rot_z + (u32)shape_off);
                place->turn_y = *P<s32>(nm::addr::object_shape_turn_y + (u32)shape_off);
            }
        }
        *P<s8>(nm::addr::object_shape_holder + (u32)shape_off) = (s8)holder;
    }

    // Newly held: set the grip offset that suits this kind of object.
    if (holder_s16 >= 0 && changed != 0) {
        s32 sk = *P<s8>(nm::addr::object_shape_kind + (u32)shape_off);
        if (sk == 0x19 || sk >= 0x1F) {
            *P<s32>(nm::addr::object_shape_pos_x + (u32)shape_off) = 0;
            *P<s32>(nm::addr::object_shape_pos_y + (u32)shape_off) = 0;
            *P<s32>(nm::addr::object_shape_pos_z + (u32)shape_off) = 0;
        } else {
            f32 ox, oz;
            if (sk < 0xB) {
                ox = -20.0f; oz = 30.0f;
            } else if (sk == 0x16) {
                ox = 5.0f; oz = 45.0f;
            } else if (sk == 0x1D) {
                ox = -20.0f; oz = -10.0f;
            } else if (sk < 0x1A) {
                ox = 10.0f; oz = 40.0f;
            } else {
                ox = -20.0f; oz = 30.0f;
            }
            *P<f32>(nm::addr::object_shape_pos_x + (u32)shape_off) = ox;
            *P<f32>(nm::addr::object_shape_pos_y + (u32)shape_off) = -5.0f;
            *P<f32>(nm::addr::object_shape_pos_z + (u32)shape_off) = oz;
        }
    }
}

void gwm_set_match_object_model(s32 object, s32 holder, s32 kind, P<void> place) {
    if (place == P<void>(0)) {
        gwm_set_match_object_model_native(object, holder, kind, nullptr);
        return;
    }
    s32 shape_off = (s32)(s16)object * 0x8C;
    s32 cur_holder = (s32)(s8)*P<u8>(nm::addr::object_shape_holder + (u32)shape_off);
    s32 holder_s16 = (s32)(s16)holder;
    nm::ObjectPlacement local{};
    if (holder_s16 == cur_holder) {
        auto pv = nm::view::PlacementView(place);
        local.x = pv.x();
        local.y = pv.y();
        local.z = pv.z();
        local.rot_x = pv.angle_c();
        local.rot_y = pv.angle_10();
        local.rot_z = pv.angle_14();
        local.turn_y = pv.word_18_i();
    }
    gwm_set_match_object_model_native(object, holder, kind, &local);
    if (holder_s16 != cur_holder && holder_s16 < 0) {
        auto pv = nm::view::PlacementView(place);
        pv.x() = local.x;
        pv.y() = local.y;
        pv.z() = local.z;
        pv.angle_c() = local.rot_x;
        pv.angle_10() = local.rot_y;
        pv.angle_14() = local.rot_z;
        pv.word_18_i() = local.turn_y;
    }
}

// func_8013F18C (keyboard_button_column_input)
// Name-entry keyboard: input while the cursor is on the column of buttons beside the key
// grid. Up/down return to the grid, left/right move between buttons, A activates the
// button (character set, done, cancel), B and START jump to cancel / done.
// Returns the page result, changed when entry is finished or cancelled.
s32 gwm_keyboard_button_column_input(s32 result) {
    s32 res = result;
    s32 row = nm::page_word_b();
    u32 screen = static_cast<u32>(nm::keyboard_page_rows());
    u16 pressed = nm::pad_repeat();
    nm::keyboard_button_row() = (s16)row;
    u32 row_record = screen + 0x440u;

    // D-pad.
    if ((pressed & 0x800u) != 0) {
        nm::page_word_a() = (row == 4) ? 0 : 5;
        s32 grow = nm::keyboard_grid_row();
        nm::menu_sound() = 0x401;
        nm::page_word_b() = grow - 1;
    } else if ((pressed & 0x400u) != 0) {
        nm::page_word_a() = (row == 4) ? 0 : 5;
        nm::page_word_b() = 0;
        nm::menu_sound() = 0x401;
    } else if ((pressed & 0x200u) != 0) {
        native::ctrl_keyboard_cursor_to_buttons(-1);
        nm::menu_sound() = 0x406;
    } else if ((pressed & 0x100u) != 0) {
        native::ctrl_keyboard_cursor_to_buttons(1);
        nm::menu_sound() = 0x406;
    } else {
        // A, B and START.
        u16 held = nm::pad_pressed();
        if ((held & 0x8000u) != 0) {
            if ((u32)row < 6u) {
                switch (row) {
                case 0:
                    if (nm::calendar_mode() != 0) {
                        nm::keyboard_mode() = 0;
                        native::ama_layout_keyboard_rows();
                    } else {
                        nm::view::MenuRowView(row_record).label_s() = 0x7C02;
                    }
                    nm::menu_sound() = 0x40A;
                    break;
                case 1:
                    if (nm::calendar_mode() != 0) {
                        nm::keyboard_mode() = 1;
                        native::ama_layout_keyboard_rows();
                    } else {
                        nm::view::MenuRowView(row_record).label_s() = 0x7C02;
                    }
                    nm::menu_sound() = 0x40A;
                    break;
                case 2:
                    if (nm::calendar_mode() != 0) {
                        nm::keyboard_mode() = 2;
                        native::ama_layout_keyboard_rows();
                    } else {
                        nm::view::MenuRowView(row_record).label_s() = 0x7C02;
                    }
                    nm::menu_sound() = 0x40A;
                    break;
                case 3:
                    nm::view::MenuRowView(row_record).label_s() = 0x7C02;
                    nm::menu_sound() = 0x40A;
                    break;
                case 4:
                    res = native::gcf_field_entry_done(res);
                    break;
                case 5:
                    res = native::pmc_field_entry_cancelled();
                    break;
                }
            } else {
                res = native::gcf_field_entry_done(res);
            }
        } else {
            s32 hb14 = held & 0x4000;
            if (hb14 != 0) {
                if (row == 5) {
                    res = native::pmc_field_entry_cancelled();
                } else if ((nm::view::MenuRowView(screen)[5u].flags() & 0xFu) == 0) {
                    nm::page_word_b() = 5;
                    nm::menu_sound() = 0x406;
                } else if ((nm::view::MenuRowView(screen)[4u].flags() & 0xFu) == 0) {
                    nm::page_word_b() = 4;
                    nm::menu_sound() = 0x406;
                }
            } else if ((held & 0x1000u) != 0) {
                if (row == 4) {
                    res = native::gcf_field_entry_done(res);
                } else if (row == 5) {
                    res = native::pmc_field_entry_cancelled();
                } else {
                    u32 rows = static_cast<u32>(nm::keyboard_page_rows());
                    if ((nm::view::MenuRowView(rows)[4u].flags() & 0xFu) == 0) {
                        nm::page_word_b() = 4;
                        nm::menu_sound() = 0x406;
                    } else if ((nm::view::MenuRowView(rows)[5u].flags() & 0xFu) == 0) {
                        nm::page_word_b() = 5;
                        nm::menu_sound() = 0x406;
                    }
                }
            }
        }
    }

    s32 pwa = nm::page_word_a();
    s32 gcol = nm::keyboard_grid_column();
    if (pwa >= gcol && pwa < 0xF) {
        nm::page_word_a() = gcol;
    }
    return static_cast<s32>(res);
}

// func_80146AF0 (step_effect_segments)
// Steps and draws a two-part segment effect. Re-initialises when the segment counts in
// `arg2` change; a button on controller 3 starts a shift, which is drawn each frame, grown
// at frames 0x20 and 0x40, and then moves on to the next stage.
void gwm_step_effect_segments(P<s32> arg0, P<s32> arg1, P<void> arg2) {
    // Segment counts changed: reset both lists and start again from stage 0.
    if (nm::effect_segment_total() != (nm::view::EffectSegmentLinkView(arg2).prev() + nm::view::EffectSegmentLinkView(arg2).next())) {
        s32 ca = nm::effect_segment_count_a();
        if (ca > 0) {
            s32 off = ca * 4;
            native::tfs_reset_effect_segments(P<void>(*P<s32>(nm::addr::effect_segments_a + (u32)off)), P<void>(*P<s32>(nm::addr::effect_segment_records + (u32)off)), ca, 0);
        }
        s32 cb = nm::effect_segment_count_b();
        if (cb > 0) {
            s32 off = cb * 4;
            native::tfs_reset_effect_segments(P<void>(*P<s32>(nm::addr::effect_segments_b + (u32)off)), P<void>(*P<s32>(nm::addr::effect_segment_records + (u32)off)), cb, 1);
        }
        s32 v4 = nm::view::EffectSegmentLinkView(arg2).prev();
        s32 v8 = nm::view::EffectSegmentLinkView(arg2).next();
        nm::effect_segment_stage() = 0;
        nm::effect_segment_total() = v4 + v8;
        nm::effect_segment_count_a() = v4;
        nm::effect_segment_count_b() = v8;
        for (s32 i = 0; i < 2; ++i) {
            s32 tot = nm::effect_segment_total();
            s32 toff = tot * 4;
            native::awa_shift_records_down(P<void>(*P<s32>(nm::addr::effect_segment_lists + (u32)toff)), P<void>(*P<s32>(nm::addr::effect_segment_shift_sources + (u32)toff)), tot);
        }
    }

    // Run the current stage.
    s32 stage = nm::effect_segment_stage();
    if (stage != -1) {
        if (nm::effect_segment_shift_mode() == 0) {
            u16 pad3 = nm::controller_3_pressed();
            if ((pad3 & 0x8000u) != 0) {
                nm::effect_segment_shift_mode() = 1;
            } else if ((pad3 & 0x4000u) != 0) {
                nm::effect_segment_shift_mode() = 2;
            }
        }
        if (nm::effect_segment_shift_mode() != 0) {
            s32 mode = nm::effect_segment_shift_mode();
            if (mode == 1 || mode == 2) {
                s32 cb = nm::effect_segment_count_b();
                s32 ca = nm::effect_segment_count_a();
                s32 tot = nm::effect_segment_total();
                s32 off_a23 = nm::bracket_effect_offsets_a_23();
                s32 off_b01 = nm::bracket_effect_offsets_b_01();
                s32 off_b23 = nm::bracket_effect_offsets_b_23();
                s32 sframe = nm::effect_segment_stage_frame();
                s32 ca4 = ca * 4;
                s32 cb4 = cb * 4;
                s32 w11c0 = *P<s32>(nm::addr::effect_seg_width_ref);
                native::gla_draw_effect_segment(arg0, arg1, tot, ca, *P<s32>(nm::addr::effect_segments_a + (u32)ca4), *P<s32>(nm::addr::effect_segments_b + (u32)cb4), *P<s32>(nm::addr::effect_segment_records + (u32)ca4), *P<s32>(nm::addr::effect_segment_records + (u32)cb4), *P<s32>(nm::addr::effect_segment_lists + (u32)(tot * 4)), mode, nm::effect_segment_stage(), w11c0, off_a23, off_b01, off_b23, sframe);
            }
            nm::effect_segment_stage_frame() = nm::effect_segment_stage_frame() + 1;
        }
        s32 sframe = nm::effect_segment_stage_frame();
        if (sframe == 0x20 || sframe == 0x40) {
            s32 mode2 = nm::effect_segment_shift_mode();
            if (mode2 == 1 || mode2 == 2) {
                s32 cb = nm::effect_segment_count_b();
                s32 ca = nm::effect_segment_count_a();
                s32 tot = nm::effect_segment_total();
                s32 cb4 = cb * 4;
                s32 ca4 = ca * 4;
                native::gcf_grow_effect_segment(tot, ca, *P<s32>(nm::addr::effect_segments_a + (u32)ca4), *P<s32>(nm::addr::effect_segments_b + (u32)cb4), *P<s32>(nm::addr::effect_segment_records + (u32)ca4), *P<s32>(nm::addr::effect_segment_records + (u32)cb4), *P<s32>(nm::addr::effect_segment_lists + (u32)(tot * 4)), mode2, nm::effect_segment_stage(), sframe);
            }
        }
        if (nm::effect_segment_stage_frame() == 0x40) {
            s32 st = nm::effect_segment_stage();
            s32 tot = nm::effect_segment_total();
            nm::effect_segment_stage_frame() = 0;
            nm::effect_segment_shift_mode() = 0;
            s32 nst = st + 1;
            nm::effect_segment_stage() = (nst >= tot - 1) ? -1 : nst;
        }
    }
}

// func_800225BC (push_ropes)
// Makes the ring ropes on one side react to a push of the given kind (a wrestler leaning,
// rebounding, climbing, being thrown in and so on). `along` is the position along the
// ropes, clamped to +/-180; each kind pushes its own set of ropes by its own amount.
void gwm_push_ropes(s32 kind, s32 side, f32 along) {
    s32 mapped_side = *P<u8>(nm::addr::rope_side_flip_map + (u32)(s32)(s16)side);
    f32 pos = along;
    if (mapped_side < 2) {
        pos = -pos;
    }
    if (pos > 180.0f) {
        pos = 180.0f;
    }
    if (pos < -180.0f) {
        pos = -180.0f;
    }
    s32 pos_bits = __builtin_bit_cast(s32, pos);
    s32 kind_s16 = (s32)(s16)kind;
    s32 base_off = mapped_side * 0x78;

    // Each kind starts one or more rope pushes (top, middle, bottom; this side or all).
    switch ((s32)(s16)(kind - 1)) {
    case 0:
        native::phys_start_rope_push((s32)(nm::addr::rope_push_rope_2 + (u32)base_off), kind_s16, 6, pos_bits, 0.0f, -10.0f);
        return;
    case 1:
        native::phys_start_rope_push((s32)(nm::addr::rope_push_rope_2 + (u32)base_off), kind_s16, 0xC, pos_bits, 0.0f, 10.0f);
        native::phys_start_rope_push((s32)(nm::addr::middle_rope_push_record + (u32)base_off), kind_s16, 0xC, pos_bits, 0.0f, -10.0f);
        return;
    case 2:
        native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + (u32)base_off), kind_s16, 0xC, pos_bits, 0.0f, 10.0f);
        return;
    case 3:
    case 4: {
        u32 rec = ((s32)(s16)(kind - 1) == 3) ? nm::addr::rope_push_rope_2 : nm::addr::middle_rope_push_record;
        native::phys_start_rope_push((s32)(rec + (u32)base_off), kind_s16, 0xA, pos_bits, 0.0f, 15.0f);
        native::phys_start_rope_push((s32)(rec - 0x28u + (u32)base_off), kind_s16, 0xA, pos_bits, 0.0f, -15.0f);
        return;
    }
    case 5:
        native::phys_start_rope_push((s32)(nm::addr::rope_push_rope_2 + (u32)base_off), kind_s16, 0xC, pos_bits, 60.0f, 0.0f);
        native::phys_start_rope_push((s32)(nm::addr::middle_rope_push_record + (u32)base_off), kind_s16, 0xC, pos_bits, 40.0f, 0.0f);
        native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + (u32)base_off), kind_s16, 0xC, pos_bits, 20.0f, 0.0f);
        return;
    case 11:
        native::phys_start_rope_push((s32)(nm::addr::rope_push_rope_2 + (u32)base_off), kind_s16, 0xC, pos_bits, -60.0f, 0.0f);
        native::phys_start_rope_push((s32)(nm::addr::middle_rope_push_record + (u32)base_off), kind_s16, 0xC, pos_bits, -40.0f, 0.0f);
        native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + (u32)base_off), kind_s16, 0xC, pos_bits, -20.0f, 0.0f);
        return;
    case 6:
        native::phys_start_rope_push((s32)(nm::addr::rope_push_rope_2 + (u32)base_off), kind_s16, 7, pos_bits, 65.0f, -3.0f);
        native::phys_start_rope_push((s32)(nm::addr::middle_rope_push_record + (u32)base_off), kind_s16, 7, pos_bits, 40.0f, -3.0f);
        native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + (u32)base_off), kind_s16, 7, pos_bits, 20.0f, 0.0f);
        return;
    case 7:
        for (u32 i = 0; i < 3u; ++i) {
            native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + (u32)base_off + i * 0x28u), kind_s16, 6, pos_bits, 0.0f, 10.0f);
        }
        return;
    case 8: {
        for (u32 j = 0; j < 3u; ++j) {
            native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + (u32)base_off + j * 0x28u), kind_s16, 4, -0x3CA40000, 10.0f, -5.0f);
        }
        s32 prev_off = ((mapped_side - 1) & 3) * 0x78;
        for (u32 k = 0; k < 3u; ++k) {
            native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + (u32)prev_off + k * 0x28u), kind_s16, 4, 0x435C0000, 10.0f, -5.0f);
        }
        return;
    }
    case 9:
        for (u32 s = 0; s < 4u; ++s) {
            for (u32 r = 0; r < 3u; ++r) {
                native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + s * 0x78u + r * 0x28u), kind_s16, 4, 0, 0.0f, 6.0f);
            }
        }
        return;
    case 10:
        for (u32 r = 0; r < 3u; ++r) {
            native::phys_start_rope_push((s32)(nm::addr::rope_push_kind + (u32)base_off + r * 0x28u), 0, 0, 0, 0.0f, 0.0f);
        }
        return;
    default:
        return;
    }
}

// func_800E8F1C (wrestler_state_85_move_attacker)
// State 85: the attacker performing a grapple move. Handles a turn-around start, keeps
// the pair out of walls (with special handling for moves done against the ropes or
// corner), lets a counter by the victim take over, and applies the move's side effects.
void gwm_wrestler_state_85_move_attacker(s32 step) {
    if (native::hfs_start_move_turnaround(step) != 0) {
        return;
    }

    u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 gf = nm::view::WrestlerView(wrestler).grab_flags();
    // Wall handling; moves done on the ropes or in a corner also update his area bits.
    if ((gf & 0x100) == 0) {
        if ((gf & 0x600) != 0) {
            u32 el = nm::view::WrestlerView(wrestler).end_level();
            if (el == 1u) {
                nm::view::WrestlerView(wrestler).area_bits() = (u16)(nm::view::WrestlerView(wrestler).area_bits() & 0xF800u);
                u32 hr = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr).area_bits() = (u16)(nm::view::WrestlerView(hr).area_bits() | 1u);
                wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                el = nm::view::WrestlerView(wrestler).end_level();
            }
            if (el == 3u) {
                nm::view::WrestlerView(wrestler).area_bits() = (u16)(nm::view::WrestlerView(wrestler).area_bits() & 0xF800u);
                u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr2).area_bits() = (u16)(nm::view::WrestlerView(hr2).area_bits() | 2u);
            }
            u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            if (nm::view::WrestlerView(hr3).end_level() == 2u) {
                nm::view::WrestlerView(hr3).area_bits() = (u16)(nm::view::WrestlerView(hr3).area_bits() & 0xF800u);
                u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr4).area_bits() = (u16)(nm::view::WrestlerView(hr4).area_bits() | 4u);
            }
            u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 wall_mask = ((static_cast<u16>(nm::view::WrestlerView(hr5).corner()) & 1u) != 0) ? 0xC00 : 0x300;
            if (nm::view::WrestlerView(hr5).anim_frame() < (s32)nm::view::WrestlerView(hr5).impact_frame()) {
                nm::view::WrestlerView(hr5).area_bits() = (u16)(nm::view::WrestlerView(hr5).area_bits() & 0xF800u);
                u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u16 saved_f80 = nm::view::WrestlerView(hr5).flags_80();
                s32 nab = nm::view::WrestlerView(hr6).area_bits() | 1;
                nm::view::WrestlerView(hr6).area_bits() = (u16)nab;
                u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 tr = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                native::misc_push_out_of_walls_carrying_until_frame((s32)hr7, tr, 0, 0x40800000, wall_mask, 0xFFFFE);
                nm::view::WrestlerView(nm::view::StepContextView((u32)step).his_record()).flags_80() = saved_f80;
            } else {
                u32 hr9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 tr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                native::misc_push_out_of_walls_carrying_until_frame((s32)hr9, tr2, 0, 0x40C00000, wall_mask, 0xFFFFE);
            }
        } else {
            s32 tr3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::ama_push_out_of_walls_with_partners((s32)wrestler, tr3, 0, 0);
        }
    }

    // A counter by the victim at the join frame switches to the countered animation.
    u32 tr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    u8 ttb = nm::view::WrestlerView(tr4).tie_up_bits();
    s32 ttb0 = ttb & 1;
    u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if (ttb0 == 0) {
        s32 af = nm::view::WrestlerView(w2).anim_frame();
        s32 jf = nm::view::WrestlerView(w2).join_frame();
        s32 ttb1 = ttb & 2;
        if (af == jf && ttb1 != 0) {
            s32 ntb = nm::view::WrestlerView(w2).tie_up_bits() | 1;
            nm::view::WrestlerView(w2).tie_up_bits() = (u8)ntb;
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 1);
            u32 hr10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation((s32)hr10, file, 1);
            return;
        }
    }

    // Side effects (breakables, effect objects, blood) and the end-of-animation handler.
    native::maf_break_backstage_object_at_impact((s32)w2);
    u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 left = nm::view::WrestlerView(w3).anim_frames_left();
    if (left == 1) {
        u32 mrec = static_cast<u32>(P<void>(nm::view::WrestlerView(w3).move_record()).a);
        s32 mf19 = nm::view::MoveRecordView(mrec).flags() & 0x80000;
        if (mf19 != 0) {
            u32 tr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 nf8c = nm::view::WrestlerView(tr5).flags_8c() | 0x400;
            nm::view::WrestlerView(tr5).flags_8c() = (u16)nf8c;
            w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
    }
    s32 tr6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    native::ama_spawn_move_effect_object((s32)w3, tr6, 0);
    native::wh_mark_man_after_move_effect((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
    native::maf_on_animation_ending(step, 0x2480);
}

s32 story_scene_get_speaker_slot();
void story_bubble_set_tail_x(s32 tail_x);

// Helper: project a cutscene actor's 3D head bone into 480x240 speech-bubble X coordinate.
static s32 gwm_project_actor_screen_x(s32 slot) {
    if (slot < 0 || slot >= 8) return -1;
    const u32 head_bone = nm::addr::model_slot_bones + static_cast<u32>(slot) * 0x1810u + 5u * 0xDCu;
    const f32 px = *P<f32>(head_bone + 0x5Cu + 48u);
    const f32 py = *P<f32>(head_bone + 0x5Cu + 52u);
    const f32 pz = *P<f32>(head_bone + 0x5Cu + 56u);
    if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz)) return -1;
    const f32 ex = nm::camera_eye_x(), ey = nm::camera_eye_y(), ez = nm::camera_eye_z();
    const f32 tx = nm::camera_target_x(), ty = nm::camera_target_y(), tz = nm::camera_target_z();
    f32 fx = tx - ex, fy = ty - ey, fz = tz - ez;
    const f32 fl = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (fl < 1e-3f) return -1;
    fx /= fl; fy /= fl; fz /= fl;
    // Right = forward x up(0,1,0) = (-fz, 0, fx)
    f32 rx = -fz, ry = 0.0f, rz = fx;
    const f32 rl = std::sqrt(rx * rx + rz * rz);
    if (rl < 1e-4f) return -1;
    rx /= rl; rz /= rl;
    const f32 dx = px - ex, dy = py - ey, dz = pz - ez;
    const f32 vz = dx * fx + dy * fy + dz * fz;
    if (vz < 8.0f) return -1;
    const f32 vx = dx * rx + dy * ry + dz * rz;
    const f32 fov_deg = 45.0f;
    const f32 half_w = vz * std::tan(fov_deg * 0.5f * 3.14159265f / 180.0f) * (4.0f / 3.0f);
    if (half_w < 1e-3f) return -1;
    const f32 ndc_x = vx / half_w;
    const s32 sx = static_cast<s32>(std::lround((ndc_x * 0.5f + 0.5f) * 480.0f));
    return (sx >= 24 && sx <= 456) ? sx : (sx < 24 ? 24 : 456);
}

// func_800F00C0 (draw_story_text_box)
// Draws the story/scene text box: splits the scene text into up to ten lines, then draws
// either a prompt with selectable choices or a plain box whose position depends on the box
// kind, typing the text out over time. Also advances the box's reveal state.
void gwm_draw_story_text_box(P<P<void>> list) {
    s32 prompt_lines = 0;
    s32 line_ptrs[10]{};
    s32 lines[10]{};
    s32 box_x = 0;
    s32 typed_mode = 0;

    u16 tbk = nm::text_box_kind();
    if ((tbk & 0x80u) == 0 && nm::text_box_state() == -1) {
        return;
    }

    // Fetch the text, count its lines and measure the widest line picture.
    s32 text = native::ui_scene_text_or_empty((s32)nm::scene_text());
    if (text == 0) {
        return;
    }

    s32 total_lines = native::chs_count_text_lines(text);
    s32 line_count = (total_lines >= 0xB) ? 0xA : total_lines;
    line_ptrs[0] = text;

    s32 max_w = 0;
    s32 style;
    if (nm::text_box_kind() == 0u) {
        style = 0x500;
        typed_mode = 0;
    } else {
        style = 0x30;
        typed_mode = 1;
    }

    u16 tbk2 = nm::text_box_kind();
    if ((tbk2 & 0x80u) != 0) {
        prompt_lines = line_count - (s32)(tbk2 & 0xFu);
    }

    bool draw_box = true;
    if (line_count > 0) {
        for (s32 idx = 0; idx < line_count; ++idx) {
            if (idx != 0) {
                line_ptrs[idx] = nm_arg<s32>(native::chs_skip_text_line(line_ptrs[idx - 1]));
            }
            if (((nm::text_box_kind() >> 7) & 1u) != 0 && idx >= prompt_lines) {
                break;
            }
            s32 pic = native::tfs_menu_text_picture(line_ptrs[idx], style | 1);
            lines[idx] = pic;
            if (pic == 0) {
                draw_box = false;
                break;
            }
            s16 pw = *P<s16>((u32)pic + 0xCu);
            if (max_w < (s32)pw) {
                max_w = pw;
            }
        }
    }

    if (!draw_box) {
        return;
    }

    u32 gfx = *P<u32>(list.a);
    u16 tbk3 = nm::text_box_kind();
    nm::view::GfxView(gfx)[0].w0() = (s32)0xFB000000u;
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xFA000000u;
    nm::view::GfxView(gfx)[1].w1() = 0xFF;
    gfx += 0x10u;

    // Choice box: prompt lines followed by the choices.
    if ((tbk3 & 0x80u) != 0) {
        native::awa_load_shared_palette_dl(gfx);
        nm::view::Span2iView(gfx).start() = (s32)0xE3000C00u;
        nm::view::Span2iView(gfx).end() = 0;
        gfx += 8u;
        gwm_draw_text_box_lines_host(gfx, lines, prompt_lines);
        *P<u32>(list.a) = gfx;
        s32 tbs = nm::text_box_state();
        native::cfg_draw_choice_lines(list, line_ptrs[prompt_lines], 0xF0, 0x78, tbs, 1);
        return;
    }

    // Plain box: fade level, vertical placement by kind, then the typed-out lines.
    s32 tbs2 = nm::text_box_state();
    s32 alpha = tbs2;
    if (tbs2 >= 8) {
        alpha = (tbs2 >= 0x800) ? (0x808 - tbs2) : 8;
    }
    u16 tbk4 = nm::text_box_kind();
    s32 y;
    s32 speaker_name_pic = 0;
    if (tbk4 == 0u) {
        y = 0x1E;
        s32 speaker_slot = native::story_scene_get_speaker_slot();
        // Commentary lines prefixed "JR: " or "KING: " use centered commentary bubble without actor nameplate.
        if (text != 0) {
            const u8 c0 = *P<u8>(static_cast<u32>(text));
            const u8 c1 = *P<u8>(static_cast<u32>(text) + 1u);
            const u8 c2 = *P<u8>(static_cast<u32>(text) + 2u);
            if ((c0 == 'J' && c1 == 'R' && c2 == ':') || (c0 == 'K' && c1 == 'I' && c2 == 'N')) {
                speaker_slot = -1;
            }
        }
        if (speaker_slot >= 0 && speaker_slot < 8) {
            const u16 raw_id = *P<u16>(nm::addr::entrant_ids + static_cast<u32>(speaker_slot) * 2u);
            const u32 wid = static_cast<u32>(raw_id & 0x0FFFu);
            if (wid != 0u) {
                const s32 ord = native::roster_id_to_ord(wid);
                if (ord >= 0) {
                    const u32 rec = static_cast<u32>(native::roster_record(ord, 0));
                    if (rec >= 0x80000000u && rec < 0x84000000u) {
                        const u32 name_ptr = rec + static_cast<u32>(nm::field::RosterRecord::name);
                        if (*P<u8>(name_ptr) != 0u) {
                            speaker_name_pic = native::tfs_menu_text_picture(static_cast<s32>(name_ptr), 0xC30 | 1);
                        }
                    }
                }
            }
        }
        s32 tail_x = (speaker_slot >= 0) ? gwm_project_actor_screen_x(speaker_slot) : -1;
        box_x = (0x1E0 - max_w) / 2;
        if (tail_x >= 0) {
            // Gently bias speech bubble horizontally toward the speaking actor while keeping full text safely on-screen.
            const s32 ideal_x = tail_x - (max_w / 2);
            const s32 biased_x = box_x + ((ideal_x - box_x) * 2) / 3;
            const s32 min_x = 18;
            const s32 max_x = (0x1E0 - max_w - 18) > min_x ? (0x1E0 - max_w - 18) : min_x;
            box_x = (biased_x < min_x) ? min_x : (biased_x > max_x ? max_x : biased_x);
            native::story_bubble_set_tail_x(tail_x);
        } else {
            native::story_bubble_set_tail_x(-1);
        }
        *P<u32>(list.a) = gfx;
        native::htm_draw_text_bubble_frame(P<P<s32>>(list.a), box_x, y, max_w, total_lines * 0x10, alpha);
        gfx = *P<u32>(list.a);
    } else if (tbk4 == 1u) {
        y = 0x18;
    } else if (tbk4 == 3u) {
        y = 0xD8 - (line_count * 0x10);
    } else if (tbk4 == 4u) {
        *P<u32>(list.a) = gfx;
        native::awa_draw_screen_fade(P<s32>(list.a), static_cast<s32>(-(alpha * 0x10)));
        gfx = *P<u32>(list.a);
        nm::view::GfxView(gfx).w0() = (s32)0xFA000000u;
        nm::view::GfxView(gfx).w1() = 0xFF;
        gfx += 8u;
        y = 0xD8 - (line_count * 0x10);
    } else {
        y = (0xF0 - (line_count * 0x10)) >> 1;
    }

    s32 typed_end = 0x800;
    if ((u32)((u32)nm::ref<u16>(nm::addr::text_box_state) - 8u) < 0x7F8u) {
        native::awa_load_shared_palette_dl(gfx);
        s32 tbs3 = nm::text_box_state();
        nm::view::Span2iView(gfx).start() = (s32)0xE3000C00u;
        nm::view::Span2iView(gfx).end() = 0;
        gfx += 8u;
        typed_end = gwm_draw_text_lines_typed_host(gfx, lines, box_x, y, line_count, tbs3 - 8, typed_mode);
        if (speaker_name_pic != 0 && tbk4 == 0u) {
            const u32 sp = static_cast<u32>(speaker_name_pic);
            const s32 sw = static_cast<s32>(nm::view::TextRequestView(sp).width());
            const s32 sh = static_cast<s32>(nm::view::TextRequestView(sp).height());
            native::htm_draw_image_in_tiles_dl(gfx, nm::view::TextRequestView(sp).style(), 0, box_x, y - 0x15, sw, sh, sw, sh);
        }
    }
    // Advance the reveal timer; hold once all text is shown.
    s32 tbs4 = nm::text_box_state();
    if (tbs4 >= typed_end + 8 && tbs4 < 0x800) {
        nm::text_box_state() = 0x400;
    } else {
        u32 u = nm::ref<u16>(nm::addr::text_box_state);
        if ((u32)(u - 0x400u) >= 0x400u) {
            nm::text_box_state() = (s16)(u + 2u);
        }
    }

    *P<u32>(list.a) = gfx;
}

// func_80107854 (ai_plan_73_76_lift_for_ground_move)
// CPU plans 73-76: set up a move on a downed target. Turns him over first when he is
// lying the wrong way up for the chosen plan, waits for that to finish, checks he is
// still down (and positioned as needed), then presses B.
void gwm_ai_plan_73_76_lift_for_ground_move(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_record).plan_step());
    s32 ps4 = (s32)(plan_step * 4u);
    if (plan_step >= 6u) {
        return;
    }

    auto advance_step = [&](u32 ar) {
        s32 nps = nm::view::AiRecordView(ar).plan_step() + 1;
        nm::view::AiRecordView(ar).plan_step() = nps;
    };

    switch (plan_step) {
    // Step 0: decide whether the target must be turned over (C-Left) first.
    case 0: {
        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 plan = nm::view::AiRecordView(ar3).plan();
        nm::view::AiRecordView(ar3).follow_up_plan() = 0;
        if (plan == 0x49 || plan == 0x4B) {
            if (plan == 0x49) {
            }
            u32 w3 = nm::ref<u32>(nm::addr::ai_target_now);
            if ((nm::view::WrestlerView(w3).flags_8a() & 1u) != 0) {
                u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar6).buttons_held() = 2;
                nm::view::AiRecordView(ar6).plan_step() = (s32)(static_cast<u32>(nm::view::AiRecordView(ar6).plan_step()) + 1u);
            } else {
                u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar4).plan_step() = 3;
            }
        } else if (plan == 0x4A || plan == 0x4C) {
            if (plan == 0x4C) {
            }
            u32 w4 = nm::ref<u32>(nm::addr::ai_target_now);
            if ((nm::view::WrestlerView(w4).flags_8a() & 1u) != 0) {
                u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar4).plan_step() = 3;
            } else {
                u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar6).buttons_held() = 2;
                nm::view::AiRecordView(ar6).plan_step() = (s32)(static_cast<u32>(nm::view::AiRecordView(ar6).plan_step()) + 1u);
            }
        } else if (plan < 0x4B) {
        } else {
        }
        break;
    }
    // Steps 1-2: wait for the turn-over to start and finish.
    case 1: {
        u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(ar5).own_situation();
        if (own_sit != 0x35) {
            native::ai_set_plan(0);
        } else {
            advance_step(ar5);
        }
        break;
    }
    case 2: {
        u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(ar5).own_situation();
        s32 lt30 = (own_sit < 0x30) ? 1 : 0;
        if (own_sit == 0x2F) {
        } else if (lt30 != 0) {
            if (own_sit != 1) {
                native::ai_set_plan(0);
            } else {
                advance_step(ar5);
            }
        } else {
            if (own_sit != 0x35) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    // Step 3: target must still be down; plans 75/76 may need a lift first (plan 20).
    case 3: {
        u32 w = nm::ref<u32>(nm::addr::ai_target_now);
        u16 f80 = nm::view::WrestlerView(w).flags_80();
        s32 bit3 = f80 & 8;
        if (bit3 == 0) {
            native::ai_set_plan(0);
            break;
        }
        u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 plan2 = nm::view::AiRecordView(ar5).plan();
        s32 lt73 = (plan2 < 0x49) ? 1 : 0;
        s32 lt75 = (plan2 < 0x4B) ? 1 : 0;
        if (lt73 != 0) {
        } else {
            s32 lt77 = (plan2 < 0x4D) ? 1 : 0;
            if (lt75 != 0) {
                advance_step(ar5);
            } else {
                s32 bit4 = f80 & 0x10;
                if (lt77 != 0) {
                    if (bit4 == 0) {
                        nm::view::AiRecordView(ar5).follow_up_plan() = (s16)plan2;
                        native::ai_set_plan(0x14);
                    } else {
                        advance_step(ar5);
                    }
                }
            }
        }
        break;
    }
    // Steps 4-5: press B and confirm the move started.
    case 4: {
        u32 w2 = nm::ref<u32>(nm::addr::ai_target_now);
        s32 bit3 = nm::view::WrestlerView(w2).flags_80() & 8;
        if (bit3 != 0) {
            u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar6).buttons_held() = 0x4000;
            nm::view::AiRecordView(ar6).plan_step() = (s32)(static_cast<u32>(nm::view::AiRecordView(ar6).plan_step()) + 1u);
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    case 5: {
        u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(ar2).own_situation();
        if (own_sit != 9) {
            native::ai_set_plan(0);
        }
        break;
    }
    }
}

// func_80119328 (tally_match_result)
// Records a decision in the match statistics. `first_slots` are the winners and
// `second_slots` the men they beat (both lists end in -1); `how` says how the win came
// about. Updates win counts, the bonus counter for that kind of win, who-beat-whom counts
// and the losers' loss counts, with separate tallies for CPU and player wrestlers.
void gwm_tally_match_result_native(const s32* first_slots, const s32* second_slots, s32 how) {
    const s32* first_at = first_slots;
    const s32* second_at = second_slots;
    s32 second_count = 0;
    if (second_at != nullptr && *second_at != -1) {
        const s32* p = second_at;
        do {
            p += 1;
            second_count += 1;
        } while (*p != -1);
    }

    if ((nm::match_flags() & 0x4000) == 0) {
        return;
    }

    // Winners: win count, bonus for this kind of win, and one beat per loser.
    if (first_at != nullptr && *first_at != -1) {
        do {
            s32 s = *first_at;
            s32 s28 = s * 0x1C;
            s32 w_off = s * 0x358;
            if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)w_off).match_flags() & 1u) == 0) {
                u32 rec = nm::addr::slot_result_records + (u32)s28;
                if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)w_off).control_flags() & 8u) != 0) {
                    nm::view::TallyResultRecView(rec).b2() = (s8)(*P<u8>(nm::addr::slot_tally_cpu_count + (u32)s28) + 1u);
                } else {
                    nm::view::TallyResultRecView(rec).b16() = (s8)(*P<u8>(nm::addr::match_rating + (u32)s28) + 1u);
                }
            }

            bool skip_flag_check = false;
            if ((how & 0x4000) != 0) {
                s32 fs = *first_at;
                s32 fs28 = fs * 0x1C;
                if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(fs * 0x358)).control_flags() & 8u) != 0) {
                    *P<s8>(nm::addr::match_cpu_bonus_count_1 + (u32)fs28) = (s8)(*P<u8>(nm::addr::match_cpu_bonus_count_1 + (u32)fs28) + second_count);
                } else {
                    *P<s8>(nm::addr::match_bonus_count_1 + (u32)fs28) = (s8)(*P<u8>(nm::addr::match_bonus_count_1 + (u32)fs28) + second_count);
                }
            } else if ((how & 0x2000) != 0) {
                s32 fs = *first_at;
                s32 fs28 = fs * 0x1C;
                if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(fs * 0x358)).control_flags() & 8u) != 0) {
                    *P<s8>(nm::addr::match_cpu_bonus_count_2 + (u32)fs28) = (s8)(*P<u8>(nm::addr::match_cpu_bonus_count_2 + (u32)fs28) + second_count);
                } else {
                    *P<s8>(nm::addr::match_bonus_count_2 + (u32)fs28) = (s8)(*P<u8>(nm::addr::match_bonus_count_2 + (u32)fs28) + second_count);
                }
            } else if ((how & 0x10000) != 0) {
                s32 fs = *first_at;
                s32 fs28 = fs * 0x1C;
                if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(fs * 0x358)).control_flags() & 8u) != 0) {
                    *P<s8>(nm::addr::match_cpu_bonus_count_3 + (u32)fs28) = (s8)(*P<u8>(nm::addr::match_cpu_bonus_count_3 + (u32)fs28) + second_count);
                } else {
                    *P<s8>(nm::addr::match_bonus_count_3 + (u32)fs28) = (s8)(*P<u8>(nm::addr::match_bonus_count_3 + (u32)fs28) + second_count);
                }
            } else if ((how & 0x80000) != 0) {
                s32 fs = *first_at;
                s32 fs28 = fs * 0x1C;
                if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(fs * 0x358)).control_flags() & 8u) != 0) {
                    *P<s8>(nm::addr::match_cpu_bonus_count_4 + (u32)fs28) = (s8)(*P<u8>(nm::addr::match_cpu_bonus_count_4 + (u32)fs28) + second_count);
                    s32 fs8 = *first_at;
                    s32 fs8_28 = fs8 * 0x1C;
                    if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(fs8 * 0x358)).match_flags() & 1u) != 0) {
                        *P<s8>(nm::addr::match_cpu_bonus_count_4_extra + (u32)fs8_28) = (s8)(*P<u8>(nm::addr::match_cpu_bonus_count_4_extra + (u32)fs8_28) + second_count);
                    } else {
                        skip_flag_check = true;
                    }
                } else {
                    *P<s8>(nm::addr::match_bonus_count_4 + (u32)fs28) = (s8)(*P<u8>(nm::addr::match_bonus_count_4 + (u32)fs28) + second_count);
                    s32 fs9 = *first_at;
                    s32 fs9_28 = fs9 * 0x1C;
                    if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(fs9 * 0x358)).match_flags() & 1u) != 0) {
                        *P<s8>(nm::addr::match_bonus_count_4_extra + (u32)fs9_28) = (s8)(*P<u8>(nm::addr::match_bonus_count_4_extra + (u32)fs9_28) + second_count);
                    } else {
                        skip_flag_check = true;
                    }
                }
            }

            if (skip_flag_check || (nm::view::WrestlerView(nm::addr::wrestler_records)[*first_at].match_flags() & 1u) == 0u) {
                s32 fs10 = *first_at;
                if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(fs10 * 0x358)).control_flags() & 8u) != 0) {
                    if (second_at != nullptr && *second_at != -1) {
                        const s32* p = second_at;
                        do {
                            s32 v = *p;
                            if ((u32)v < 4u) {
                                s32 off = *first_at * 0x1C;
                                *P<s8>(nm::addr::slot_tally_cpu_beat_slots + (u32)off + (u32)v) = (s8)(*P<u8>(nm::addr::slot_tally_cpu_beat_slots + (u32)off + (u32)v) + 1u);
                            }
                            p += 1;
                        } while (*p != -1);
                    }
                } else {
                    if (second_at != nullptr && *second_at != -1) {
                        const s32* p = second_at;
                        do {
                            s32 v = *p;
                            if ((u32)v < 4u) {
                                s32 off = *first_at * 0x1C;
                                *P<s8>(nm::addr::slot_tally_player_beat_slots + (u32)off + (u32)v) = (s8)(*P<u8>(nm::addr::slot_tally_player_beat_slots + (u32)off + (u32)v) + 1u);
                            }
                            p += 1;
                        } while (*p != -1);
                    }
                }
            }
            first_at += 1;
        } while (*first_at != -1);
    }

    // Losers: one loss each.
    if (second_at != nullptr && *second_at != -1) {
        do {
            s32 s = *second_at;
            s32 s28 = s * 0x1C;
            if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(s * 0x358)).control_flags() & 8u) != 0) {
                *P<s8>(nm::addr::slot_tally_cpu_losses + (u32)s28) = (s8)(*P<u8>(nm::addr::slot_tally_cpu_losses + (u32)s28) + 1u);
            } else {
                *P<s8>(nm::addr::slot_tally_player_losses + (u32)s28) = (s8)(*P<u8>(nm::addr::slot_tally_player_losses + (u32)s28) + 1u);
            }
            second_at += 1;
        } while (*second_at != -1);
    }
}

void gwm_tally_match_result(P<s32> first_slots, P<s32> second_slots, s32 how) {
    if ((nm::match_flags() & 0x4000) == 0) {
        return;
    }
    s32 first_buf[64];
    s32 second_buf[64];
    const s32* first_ptr = nullptr;
    const s32* second_ptr = nullptr;
    if (first_slots.a != 0) {
        u32 n = 0;
        P<s32> p = first_slots;
        while (n < 63u) {
            s32 v = *p;
            if (v == -1) {
                break;
            }
            first_buf[n++] = v;
            p += 4;
        }
        first_buf[n] = -1;
        first_ptr = first_buf;
    }
    if (second_slots.a != 0) {
        u32 n = 0;
        P<s32> p = second_slots;
        while (n < 63u) {
            s32 v = *p;
            if (v == -1) {
                break;
            }
            second_buf[n++] = v;
            p += 4;
        }
        second_buf[n] = -1;
        second_ptr = second_buf;
    }
    gwm_tally_match_result_native(first_ptr, second_ptr, how);
}

// func_80027FD0 (sound_player_tick)
// One tick of the sound player: runs queued sound commands, then steps every sequenced
// channel (all but the last four): its script, level and bend tracks, fade-out countdown,
// envelope, auto-pan, vibrato and gate, finishing with pitch, volume and pan updates.
s32 gwm_sound_player_tick(void) {
    // Drain the command ring buffer.
    if (nm::sound_command_read() != nm::sound_command_write()) {
        do {
            s32 rd = nm::sound_command_read();
            s32 ring = nm::sound_command_ring();
            native::awa_run_sound_command(P<void>(ring + (rd * 8)));
            s32 next = nm::sound_command_read() + 1;
            nm::sound_command_read() = (next == nm::sound_command_ring_size()) ? 0 : next;
        } while (nm::sound_command_read() != nm::sound_command_write());
    }

    // Step each active, unpaused channel.
    s32 ch_count = nm::sound_channel_count();
    s32 idx = -4;
    u32 ch = nm::ref<u32>(nm::addr::sound_channels);
    if (ch_count - 4 > -4) {
        s32 voice_off = -0x70;
        do {
            if (nm::view::SoundChannelView(ch).script() != 0 && (nm::view::SoundChannelView(ch).flags() & 1) == 0) {
                s32 wt = nm::view::SoundChannelView(ch).wave_table();
                if (wt != 0) {
                    native::aud_start_channel_voice((s32)ch, idx);
                }
                u16 cstep = static_cast<u16>(nm::view::SoundChannelView(ch).clock_step());
                s32 clk = nm::view::SoundChannelView(ch).clock() + (s32)cstep;
                u16 nlen = static_cast<u16>(nm::view::SoundChannelView(ch).note_length());
                nm::view::SoundChannelView(ch).clock() = clk;

                bool run_tracks = true;
                // Run the note script until the clock is inside the current note again.
                if (nlen != 0x7FFFu) {
                    bool check_script = true;
                    if (nm::view::SoundChannelView(ch).note_end() - clk < 0) {
                        for (;;) {
                            s32 scr = nm::view::SoundChannelView(ch).script();
                            if (scr == 0) {
                                run_tracks = false;
                                check_script = false;
                                break;
                            }
                            native::gce_run_channel_script((s32)ch, idx);
                            s32 diff = nm::view::SoundChannelView(ch).note_end() - nm::view::SoundChannelView(ch).clock();
                            if (diff >= 0) {
                                break;
                            }
                        }
                    }
                    if (check_script) {
                        s32 scr2 = nm::view::SoundChannelView(ch).script();
                        if (scr2 == 0) {
                            run_tracks = false;
                        }
                    }
                }

                if (run_tracks) {
                    if (nm::view::SoundChannelView(ch).level_track() != 0) {
                        s32 d = nm::view::SoundChannelView(ch).level_track_clock() - nm::view::SoundChannelView(ch).clock();
                        if (d < 0) {
                            native::hfs_channel_level_track_step((s32)ch);
                        }
                    }
                    if (nm::view::SoundChannelView(ch).bend_track() != 0) {
                        s32 d = nm::view::SoundChannelView(ch).bend_track_clock() - nm::view::SoundChannelView(ch).clock();
                        if (d < 0) {
                            native::agm_channel_bend_track_step((s32)ch);
                        }
                    }

                    // Fade-out countdown: when it expires the channel is cleared.
                    bool run_voice = true;
                    s32 scd = nm::view::SoundChannelView(ch).stop_countdown();
                    if (scd != -1) {
                        s32 scd1 = scd - 1;
                        nm::view::SoundChannelView(ch).stop_countdown() = scd1;
                        if (scd1 == -1) {
                            u8 vp = nm::view::SoundChannelView(ch).voice_playing();
                            nm::view::SoundChannelView(ch).level_track() = 0;
                            nm::view::SoundChannelView(ch).bend_track() = 0;
                            nm::view::SoundChannelView(ch).song() = 0;
                            nm::view::SoundChannelView(ch).bank() = 0;
                            nm::view::SoundChannelView(ch).handle() = 0;
                            nm::view::SoundChannelView(ch).wave_table() = 0;
                            nm::view::SoundChannelView(ch).script() = 0;
                            if (vp != 0) {
                                nm::view::SoundChannelView(ch).voice_playing() = 0u;
                                native::gta_n_al_syn_stop_voice(P<void>(nm::sound_voices() + voice_off));
                            } else {
                                run_voice = false;
                            }
                        }
                    }

                    // Per-voice modulation, then push pitch, volume and pan to the synth.
                    if (run_voice && nm::view::SoundChannelView(ch).voice_playing() != 0) {
                        u8 env = nm::view::SoundChannelView(ch).envelope_stage();
                        if (env != 0) {
                            native::ama_channel_envelope_step((s32)ch);
                        }
                        if (nm::view::SoundChannelView(ch).auto_pan_speed() != 0) {
                            s32 d = nm::view::SoundChannelView(ch).auto_pan_clock() - nm::view::SoundChannelView(ch).clock();
                            if (d < 0) {
                                native::pmc_channel_auto_pan_step((s32)ch);
                            }
                        }
                        u8 vib = nm::view::SoundChannelView(ch).vibrato_period();
                        f32 pitch = nm::view::SoundChannelView(ch).pitch_offset();
                        if (vib != 0) {
                            pitch += native::chs_channel_vibrato((s32)ch);
                        }
                        u8 gate = nm::view::SoundChannelView(ch).gate_on_frames();
                        if (gate != 0) {
                            pitch += nm_arg<f32>(native::eng_channel_gate_step((s32)ch));
                        }
                        s32 wt2 = nm::view::SoundChannelView(ch).wave_table();
                        if (wt2 == 0) {
                            s32 pbits = __builtin_bit_cast(s32, pitch);
                            native::agm_update_channel_pitch((s32)ch, idx, nm_arg<f32>(pbits));
                            native::hfs_apply_channel_volume_and_pan((s32)ch, idx);
                        }
                    }

                    s32 played = nm::view::SoundChannelView(ch).clock() - nm::view::SoundChannelView(ch).note_start();
                    nm::view::SoundChannelView(ch).frames_played() = (s16)((u32)played >> 8);
                }
            }
            voice_off += 0x1C;
            idx += 1;
            ch += 0x13Cu;
        } while (idx < nm::sound_channel_count() - 4);
    }

    return nm::sound_frame_microseconds();
}

// func_8012A888 (wrestler_state_170_mount_ladder)
// State 170: getting onto a ladder. Claims one side of the ladder, walks to its foot and
// turns to face it (nudging the ladder if walls push him), then steps onto the first rung.
// Gives up if the ladder has been flagged unusable in the meantime.
void gwm_wrestler_state_170_mount_ladder(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    // Phases 0-1: claim the side, walk to the foot of the ladder and face it.
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 mv = native::cfg_pick_movement_file((s32)step, 0, 0);
            native::ama_start_animation((s32)his_record, mv, 3);
            s32 lad = nm::view::WrestlerView(his_record).ladder();
            s32 slot = nm::view::WrestlerView(his_record).slot();
            s32 side = nm::view::WrestlerView(his_record).side();
            nm::view::MatchObjectView(nm::addr::match_objects + (u32)(lad * 0xB4)).climber_side(side) = slot;
            s32 lad3 = nm::view::WrestlerView(his_record).ladder();
            nm::view::WrestlerView(his_record).rung() = 0;
            nm::WallQuad quads[2]{};
            native::cfg_build_object_wall_quads_native(lad3, quads);
            s32 side2 = nm::view::WrestlerView(his_record).side();
            const nm::WallQuad& quad = quads[side2];
            const nm::Vec3f offset_vec = native::math_vec3_scale_native(quad.normal, 80.0f);
            s32 lad4 = nm::view::WrestlerView(his_record).ladder();
            nm::Vec3f spot_pos = native::math_vec3_add_native(
                native::math_read_vec3(nm::addr::match_object_positions + (u32)(lad4 * 0xB4)),
                offset_vec);
            spot_pos.y = nm::view::WrestlerView(his_record).y();
            native::maf_walk_toward_spot_vec(step, spot_pos, 0);
            s32 ang = native::math_angle_of_vector(quad.normal.x, quad.normal.z);
            nm::view::WrestlerView(his_record).wanted_facing() = native::math_add_angles(ang, 0x800);
            nm::view::WrestlerView(his_record).phase() = nm::view::WrestlerView(his_record).phase() + 1;
        }

        s32 nf80 = nm::view::WrestlerView(his_record).flags_80() | 1;
        nm::view::WrestlerView(his_record).flags_80() = (u16)nf80;
        s32 wres = native::maf_walk_toward_spot((s32)step, 0, 1);
        s32 tang = nm::view::WrestlerView(his_record).wanted_facing();
        s32 tres = native::pmc_turn_toward((s32)his_record, tang, 0xE3, 0);
        bool push_ladder = true;
        if (wres + tres == 2) {
            s32 lad5 = nm::view::WrestlerView(his_record).ladder();
            s32 loff = lad5 * 0xB4;
            s32 f14 = (s32)nm::view::MatchObjectView(nm::addr::match_objects + (u32)loff).flags() & 0x4000;
            if (f14 != 0) {
                s32 s3 = nm::view::WrestlerView(his_record).side();
                nm::view::MatchObjectView(nm::addr::match_objects + (u32)loff).climber_side(s3) = -1;
                native::wh_change_state((s32)his_record, 1);
                push_ladder = false;
            } else {
                native::ama_start_animation((s32)his_record, 0x32A7, 2);
                s32 np = nm::view::WrestlerView(his_record).phase() + 1;
                nm::view::WrestlerView(his_record).phase() = np;
            }
        }
        if (push_ladder) {
            const nm::Vec3f prev_pos = native::math_read_vec3(his_record + 0xFCu);
            u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::eng_push_out_of_walls((s32)hr3, 0x41000000, 0, 2);
            const nm::Vec3f offset_vec = native::math_vec3_sub_native(prev_pos, native::math_read_vec3(his_record + 0xFCu));
            s32 lad6 = nm::view::WrestlerView(his_record).ladder();
            u32 pos_addr = nm::addr::match_object_positions + (u32)(lad6 * 0xB4);
            native::math_write_vec3(pos_addr, native::math_vec3_add_native(native::math_read_vec3(pos_addr), offset_vec));
        }
        return;
    }

    // Phase 2: stepping on; once attached and the animation ends he is one rung up.
    if (phase_below_2 == 0) {
        if (phase == 2) {
            nm::view::WrestlerView(his_record).area_bits() = (u16)(nm::view::WrestlerView(his_record).area_bits() | 8u);
            const nm::Vec3f prev_pos = native::math_read_vec3(his_record + 0xFCu);
            u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::eng_push_out_of_walls((s32)hr2, 0x41000000, 0, 2);
            const nm::Vec3f offset_vec = native::math_vec3_sub_native(prev_pos, native::math_read_vec3(his_record + 0xFCu));
            s32 lad = nm::view::WrestlerView(his_record).ladder();
            u32 pos_addr = nm::addr::match_object_positions + (u32)(lad * 0xB4);
            native::math_write_vec3(pos_addr, native::math_vec3_add_native(native::math_read_vec3(pos_addr), offset_vec));
            if (native::maf_attach_to_ladder((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)) == 0 &&
                native::maf_on_animation_ending((s32)step, 0) != 0) {
                s32 nr = nm::view::WrestlerView(his_record).rung() + 1;
                nm::view::WrestlerView(his_record).rung() = nr;
            }
        }
    }
}

// func_801409D4 (menu_widget_command)
// Sends a command to menu widgets. `scope` selects the targets: 0 one widget, 1 a widget
// and its children, 2 only its children, 3 the widget's whole tree, 4/5 every widget in
// the current / other half of the double pool, 6-8 a whole fixed pool, 9 and 10 several
// pools at once. Returns the command's result for single-widget scopes.
s32 gwm_menu_widget_command(s32 pool, s32 index, s32 command, s32 a, s32 b, s32 scope) {
    if ((u32)scope >= 0xBu) {
        return -1;
    }

    switch (scope) {
    case 0: {
        s32 w = native::pmc_menu_widget_pointer(pool, index);
        return native::glb_do_widget_command(w, command, a, b);
    }
    case 1: {
        s32 w = native::pmc_menu_widget_pointer(pool, index);
        s32 child = static_cast<s32>(P<void>(nm::view::WidgetView(w).first_child()).a);
        native::menu_widget_tree_command(child, command, a, b);
        return native::glb_do_widget_command(w, command, a, b);
    }
    case 2: {
        s32 w = native::pmc_menu_widget_pointer(pool, index);
        s32 child = static_cast<s32>(P<void>(nm::view::WidgetView(w).first_child()).a);
        return native::menu_widget_tree_command(child, command, a, b);
    }
    case 3: {
        s32 w = native::pmc_menu_widget_pointer(pool, index);
        return native::menu_widget_tree_command(w, command, a, b);
    }
    case 4: {
        s32 offset = 0;
        for (s32 i = 0; i < 0x41; ++i) {
            s32 idx = (s32)nm::widget_pool_half() * 4;
            s32 base = *P<s32>(nm::addr::widget_double_pool + (u32)idx);
            native::glb_do_widget_command(base + offset, command, a, b);
            offset += 0x13C;
        }
        return 0;
    }
    case 5: {
        s32 offset = 0;
        for (s32 j = 0; j < 0x41; ++j) {
            s32 idx = ((s32)nm::widget_pool_half() ^ 1) * 4;
            s32 base = *P<s32>(nm::addr::widget_double_pool + (u32)idx);
            native::glb_do_widget_command(base + offset, command, a, b);
            offset += 0x13C;
        }
        return 0;
    }
    case 6: {
        s32 offset = 0;
        for (s32 k = 0; k < 0x50; ++k) {
            s32 base = nm::widget_pool_0();
            native::glb_do_widget_command(base + offset, command, a, b);
            offset += 0x13C;
        }
        return 0;
    }
    case 7: {
        s32 offset = 0;
        for (s32 k = 0; k < 0x19; ++k) {
            s32 base = nm::widget_pool_3();
            native::glb_do_widget_command(base + offset, command, a, b);
            offset += 0x13C;
        }
        return 0;
    }
    case 8: {
        s32 offset = 0;
        for (s32 k = 0; k < 3; ++k) {
            s32 base = nm::widget_pool_4();
            native::glb_do_widget_command(base + offset, command, a, b);
            offset += 0x13C;
        }
        return 0;
    }
    case 9:
        for (s32 s = 4; s <= 7; ++s) {
            native::gwm_menu_widget_command(0, 0, command, a, b, s);
        }
        return 0;
    case 10:
    default:
        for (s32 s = 4; s <= 8; ++s) {
            native::gwm_menu_widget_command(0, 0, command, a, b, s);
        }
        return 0;
    }
}

namespace {
template <typename Fn>
s32 gwm_widget_tree_apply(s32 widget, Fn&& fn) {
    s32 result = 0;
    if (widget != 0) {
        gwm_widget_tree_apply(static_cast<s32>(P<void>(nm::view::WidgetView(widget).first_child()).a), fn);
        gwm_widget_tree_apply(static_cast<s32>(P<void>(nm::view::WidgetView(widget).next()).a), fn);
        result = fn(widget);
    }
    return result;
}

template <typename Fn>
s32 gwm_widget_scope_apply(s32 pool, s32 index, s32 scope, Fn&& fn) {
    if ((u32)scope >= 0xBu) {
        return -1;
    }
    switch (scope) {
    case 0:
        return fn(native::pmc_menu_widget_pointer(pool, index));
    case 1: {
        const s32 w = native::pmc_menu_widget_pointer(pool, index);
        gwm_widget_tree_apply(static_cast<s32>(P<void>(nm::view::WidgetView(w).first_child()).a), fn);
        return fn(w);
    }
    case 2: {
        const s32 w = native::pmc_menu_widget_pointer(pool, index);
        return gwm_widget_tree_apply(static_cast<s32>(P<void>(nm::view::WidgetView(w).first_child()).a), fn);
    }
    case 3:
        return gwm_widget_tree_apply(native::pmc_menu_widget_pointer(pool, index), fn);
    case 4: {
        s32 offset = 0;
        for (s32 i = 0; i < 0x41; ++i) {
            const s32 base = *P<s32>(nm::addr::widget_double_pool + static_cast<u32>((s32)nm::widget_pool_half() * 4));
            fn(base + offset);
            offset += 0x13C;
        }
        return 0;
    }
    case 5: {
        s32 offset = 0;
        for (s32 j = 0; j < 0x41; ++j) {
            const s32 base = *P<s32>(nm::addr::widget_double_pool + static_cast<u32>(((s32)nm::widget_pool_half() ^ 1) * 4));
            fn(base + offset);
            offset += 0x13C;
        }
        return 0;
    }
    case 6: {
        s32 offset = 0;
        for (s32 k = 0; k < 0x50; ++k) {
            fn(nm::widget_pool_0() + offset);
            offset += 0x13C;
        }
        return 0;
    }
    case 7: {
        s32 offset = 0;
        for (s32 k = 0; k < 0x19; ++k) {
            fn(nm::widget_pool_3() + offset);
            offset += 0x13C;
        }
        return 0;
    }
    case 8: {
        s32 offset = 0;
        for (s32 k = 0; k < 3; ++k) {
            fn(nm::widget_pool_4() + offset);
            offset += 0x13C;
        }
        return 0;
    }
    case 9:
        for (s32 s = 4; s <= 7; ++s) {
            gwm_widget_scope_apply(0, 0, s, fn);
        }
        return 0;
    case 10:
    default:
        for (s32 s = 4; s <= 8; ++s) {
            gwm_widget_scope_apply(0, 0, s, fn);
        }
        return 0;
    }
}
}  // namespace

s32 gwm_widget_set_pos_f(s32 pool, s32 index, f32 x, f32 y, s32 scope) {
    return gwm_widget_scope_apply(pool, index, scope, [&](s32 w) { return native::glb_widget_set_pos_f(w, x, y); });
}

s32 gwm_widget_set_scale(s32 pool, s32 index, f32 sx, f32 sy, s32 scope) {
    return gwm_widget_scope_apply(pool, index, scope, [&](s32 w) { return native::glb_widget_set_scale(w, sx, sy); });
}

s32 gwm_widget_glide_to(s32 pool, s32 index, s32 frames, f32 tx, f32 ty, s32 scope) {
    return gwm_widget_scope_apply(pool, index, scope, [&](s32 w) { return native::glb_widget_glide_to(w, frames, tx, ty); });
}

s32 gwm_widget_glide_by(s32 pool, s32 index, s32 frames, f32 dx, f32 dy, s32 scope) {
    return gwm_widget_scope_apply(pool, index, scope, [&](s32 w) { return native::glb_widget_glide_by(w, frames, dx, dy); });
}

s32 gwm_widget_scale_to(s32 pool, s32 index, s32 frames, f32 tsx, f32 tsy, s32 scope) {
    return gwm_widget_scope_apply(pool, index, scope, [&](s32 w) { return native::glb_widget_scale_to(w, frames, tsx, tsy); });
}

s32 gwm_widget_set_palette_colors(s32 pool, s32 index, const u16* colors, s32 count, s32 scope) {
    return gwm_widget_scope_apply(pool, index, scope, [&](s32 w) { return native::glb_widget_set_palette_colors(w, colors, count); });
}

s32 gwm_widget_get_pos(s32 pool, s32 index, f32* out_x, f32* out_y, s32 scope) {
    return gwm_widget_scope_apply(pool, index, scope, [&](s32 w) { return native::glb_widget_get_pos(w, out_x, out_y); });
}

// func_800E97B8 (wrestler_state_99_lying_man_hit)
// State 99: a man on the mat being hit again. Applies the damage and keeps a running
// total of hits taken while down; enough punishment may make him react more strongly.
// Plays the matching reaction and then returns to the lying/rising state.
void gwm_wrestler_state_99_lying_man_hit(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 f80_or_9 = nm::view::WrestlerView(his_record).flags_80() | 9;
    nm::view::WrestlerView(his_record).flags_80() = (u16)f80_or_9;

    auto advance_phase = [&]() {
        s32 np = nm::view::WrestlerView(his_record).phase() + 1;
        nm::view::WrestlerView(his_record).phase() = np;
    };

    // Phase 0: take the damage and add it to the lying-hit totals.
    if (phase == 0) {
        s32 dmg = native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a), P<void>((u32)his_record));
        nm::view::WrestlerView(his_record).lying_hit_total() = (u16)(static_cast<u16>(nm::view::WrestlerView(his_record).lying_hit_total()) + (u16)dmg);
        nm::view::WrestlerView(his_record).lying_hit_count() = (u8)(nm::view::WrestlerView(his_record).lying_hit_count() + 1u);
        native::wrs_advance_animation((s32)his_record);
        advance_phase();
        return;
    }

    // Phase 1: choose the reaction animation (stronger once the roll on total damage hits).
    if (phase == 1) {
        if ((f80_or_9 & 0x10) != 0) {
            u32 tr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            if (nm::view::WrestlerView(tr2).state() == 0x61 && static_cast<s8>(nm::view::WrestlerView(his_record).lying_hit_count()) < 5) {
                s16 total = nm::view::WrestlerView(his_record).lying_hit_total();
                s32 idx = 0;
                u32 off = 0;
                for (;;) {
                    s32 lt = (*P<s16>(nm::addr::lying_hit_total_thresholds + off) < total) ? 1 : 0;
                    off += 4u;
                    if (lt == 0) {
                        break;
                    }
                    idx += 1;
                }
                s32 idx4 = idx * 4;
                if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::lying_hit_total_chances + (u32)idx4)) != 0) {
                    nm::view::WrestlerView(his_record).state_counter() = (u16)(nm::view::WrestlerView(his_record).state_counter() | 1u);
                }
            }
        }
        if ((nm::view::WrestlerView(his_record).state_counter() & 1u) == 0) {
            nm::view::WrestlerView(his_record).lying_hit_total() = 0u;
            nm::view::WrestlerView(his_record).lying_hit_count() = 0u;
        }
        s32 file;
        if ((nm::view::WrestlerView(his_record).flags_80() & 0x10u) != 0) {
            s32 f8a0 = nm::view::WrestlerView(his_record).flags_8a() & 1;
            s32 base;
            if ((nm::view::WrestlerView(his_record).state_counter() & 1u) != 0) {
                base = (f8a0 != 0) ? 0x2FD3 : 0x2FBA;
            } else {
                base = (f8a0 != 0) ? 0x2FC5 : 0x2FAC;
            }
            s32 diff = native::math_angle_difference(nm::view::WrestlerView(his_record).facing(), nm::view::WrestlerView(his_record).travel_angle());
            s32 ge = (native::math_iabs(diff) >= 0x401) ? 1 : 0;
            file = base + ge;
        } else {
            s32 pc = nm::view::WrestlerView(his_record).punishment_count();
            s32 tier = (pc >= 0x1F) ? 2 : ((pc >= 0xB) ? 1 : 0);
            s32 f8a0 = nm::view::WrestlerView(his_record).flags_8a() & 1;
            file = tier + ((f8a0 == 0) ? 0x3265 : 0x3268);
        }
        native::ama_start_animation((s32)his_record, file, 6);
        native::gta_apply_lying_end_pose((s32)his_record);
        advance_phase();
        return;
    }

    s32 phase_below_2 = (phase < 2) ? 1 : 0;
    // Phase 2: when the reaction ends, go back to lying down and adjust the down timer.
    if (phase_below_2 == 0) {
        if (phase == 2) {
            native::eng_push_out_of_walls((s32)his_record, 0x40800000, 0, 0xFFFFE);
            s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
            if (left <= 0) {
                native::wrs_finish_animation_file((s32)his_record);
                native::wh_change_state((s32)his_record, 0x31);
                s32 sc0 = nm::view::WrestlerView(his_record).state_counter() & 1;
                nm::view::WrestlerView(his_record).phase() = 1;
                if (sc0 == 0) {
                    s32 or2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a);
                    if (native::gam_roll_move_aftermath(or2, or2, (s32)his_record, 1) == 0) {
                        s32 f8c14 = nm::view::WrestlerView(his_record).flags_8c() & 0x4000;
                        if (f8c14 != 0) {
                            s32 tr = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                            nm::view::WrestlerView(his_record).down_timer() = (u16)native::gce_compute_down_time(P<void>(his_record), P<void>((u32)tr), 0u, 0);
                        } else {
                            s32 ndt = (s32)static_cast<u16>(nm::view::WrestlerView(his_record).down_timer()) - 0xF;
                            nm::view::WrestlerView(his_record).down_timer() = (u16)ndt;
                        }
                    }
                }
            }
        }
    }
}

// func_8013F53C (make_outline_widget)
// Builds an outline (hollow rectangle) widget: links it under `parent` or after a sibling,
// sets its position, and creates eight coloured vertices and the display list for a frame
// `arg6` units thick.
void gwm_make_outline_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, s32 arg6, u32 colour, s32 parent, s32 after) {

    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    // Link into the widget tree and reset the widget.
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

    u32 dobj = static_cast<u32>(P<void>(nm::view::WidgetView(widget).draw_object()).a);
    nm::view::WidgetView((u32)widget).mode() = (s8)0x80;
    nm::view::WidgetView((u32)widget).effects() = 0;
    if (dobj != 0) {
        nm::view::DrawObjectView(dobj).depth_bias_i() = 0;
    }
    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(widget).display_list()).a);
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    if (nm::view::WidgetView((u32)widget).vertex_count() < 8) {
        s32 verts = nm::view::WidgetView((u32)widget).vertices();
        if (verts != 0) {
            native::mem_heap_free(verts);
            nm::view::WidgetView((u32)widget).vertices() = 0;
        }
        nm::view::WidgetView((u32)widget).vertex_count() = 8;
        nm::view::WidgetView((u32)widget).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x80));
    }

    nm::view::WidgetView((u32)widget).scale_x() = 1.0f;
    s32 sx = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView((u32)widget).scale_x()));
    nm::view::WidgetView((u32)widget).x() = (f32)x;
    nm::view::WidgetView((u32)widget).unknown_21() = 1;
    nm::view::WidgetView((u32)widget).y() = (f32)y;
    nm::view::WidgetView((u32)widget).angle() = 0.0f;
    nm::view::WidgetView((u32)widget).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, static_cast<f32>(nm::view::WidgetView((u32)widget).x()), static_cast<f32>(nm::view::WidgetView((u32)widget).y()), static_cast<f32>(nm::view::WidgetView((u32)widget).angle()), nm_arg<f32>(sx), static_cast<f32>(nm::view::WidgetView((u32)widget).scale_y()));
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    // Outer and inner corner vertices, all in the outline colour.
    s32 hw = width >> 1;
    s32 nhw = -hw;
    s32 hh = height >> 1;
    s32 nhh = -hh;
    s8 r = (s8)((colour >> 16) & 0xFFu);
    s8 g = (s8)((colour & 0xFF00u) >> 8);
    s8 b = (s8)(colour & 0xFFu);
    s8 a = (s8)(colour >> 24);

    const s16 vx[8] = {
        (s16)nhw, (s16)hw, (s16)(nhw + arg6), (s16)(hw - arg6),
        (s16)(nhw + arg6), (s16)(hw - arg6), (s16)nhw, (s16)hw
    };
    const s16 vy[8] = {
        (s16)nhh, (s16)nhh, (s16)(nhh + arg6), (s16)(nhh + arg6),
        (s16)(hh - arg6), (s16)(hh - arg6), (s16)hh, (s16)hh
    };
    u32 vbase = static_cast<u32>(nm::view::WidgetView(widget).vertices());
    for (u32 i = 0; i < 8u; ++i) {
        u32 v = vbase + i * 0x10u;
        nm::view::VertexView(v).x() = vx[i];
        nm::view::VertexView(v).y() = vy[i];
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).flag() = 0;
        nm::view::VertexView(v).s() = 0;
        nm::view::VertexView(v).t() = 0;
        nm::view::VertexView(v).r() = r;
        nm::view::VertexView(v).g() = g;
        nm::view::VertexView(v).b() = b;
        nm::view::VertexView(v).a_() = a;
    }

    // Display list: render modes, load the vertices, draw the four sides as triangles.
    u32 dl2 = static_cast<u32>(P<void>(nm::view::WidgetView(widget).display_list()).a);
    nm::view::GfxView(dl2)[0].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(dl2)[0].w1() = 0;
    nm::view::GfxView(dl2)[1].w0() = (s32)0xFCFFFFFFu;
    nm::view::GfxView(dl2)[1].w1() = (s32)0xFFFE793Cu;
    nm::view::GfxView(dl2)[2].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(dl2)[2].w1() = 0x504240;
    nm::view::GfxView(dl2)[3].w0() = 0x01008010;
    nm::view::GfxView(dl2)[3].w1() = native::os_virtual_to_physical(nm::view::WidgetView((u32)widget).vertices());
    nm::view::GfxView(dl2)[4].w0() = 0x06000406;
    nm::view::GfxView(dl2)[4].w1() = 0x602;
    nm::view::GfxView(dl2)[5].w0() = 0x06000C08;
    nm::view::GfxView(dl2)[5].w1() = 0x804;
    nm::view::GfxView(dl2)[6].w0() = 0x06060A0E;
    nm::view::GfxView(dl2)[6].w1() = 0x60E02;
    nm::view::GfxView(dl2)[7].w0() = 0x06080C0A;
    nm::view::GfxView(dl2)[7].w1() = 0xA0C0E;
    nm::view::GfxView(dl2)[8].w0() = (s32)0xE7000000u;
    nm::view::GfxView(dl2)[8].w1() = 0;
    nm::view::GfxView(dl2)[9].w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl2)[9].w1() = 0;
}

// func_80109BCC (ai_plan_103_whip_with_stick)
// CPU plan 103 (ring only): walk a held opponent to the ropes. Step 0 picks the direction
// of the far side, step 1 pushes that way until someone touches the ropes, step 2 slides
// along them toward the middle, step 3 presses C-Up toward the ropes.
void gwm_ai_plan_103_whip_with_stick(void) {
    s32 in_ring = (nm::match_area() < 0xA) ? 1 : 0;
    if (in_ring == 0) {
        native::ai_set_plan(0);
        return;
    }

    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    s32 ps_lt_2 = (plan_step < 2) ? 1 : 0;

    auto advance_step = [&]() {
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 nps = nm::view::AiRecordView(ar4).plan_step() + 1;
        nm::view::AiRecordView(ar4).plan_step() = nps;
    };

    // Step 0: aim across the ring from where he stands.
    if (plan_step == 0) {
        f32 x = nm::ai_own_x();
        f32 z = nm::ai_own_z();
        s32 ang = native::math_angle_of_vector(x, z);
        s32 oct = native::math_angle_octant(native::math_add_angles(ang, 0x800));
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ar4).built_buttons() = *P<u16>(nm::addr::direction_stick_bits + (u32)(oct * 2));
        advance_step();
        return;
    }

    // Step 1: push the pair toward the ropes.
    if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
        if (own_sit != 0xD) {
            native::ai_set_plan(0);
            return;
        }
        u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if (nm::view::WrestlerView(w2).apron_stick_bits() != 0) {
            nm::view::AiRecordView(ai_record).plan_step() = 2;
            return;
        }
        u32 w = nm::ref<u32>(nm::addr::ai_target_now);
        if (nm::view::WrestlerView(w).apron_stick_bits() != 0) {
            s32 q = nm::view::AiRecordView(ai_record).own_vector_quadrant();
            if (q == 0 || q == 2) {
                if (q == 2) {
                }
                u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
                u16 extra = (nm::ai_target_x() < nm::ai_own_x()) ? 0x100u : 0x200u;
                nm::view::AiRecordView(ar3).built_buttons() = (s16)(*P<u16>(nm::addr::side_stick_bits_2 + (u32)(nm::view::AiRecordView(ar3).own_vector_quadrant() * 2)) | extra);
            } else if (q == 1 || q == 3) {
                if (q == 3) {
                }
                u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
                u16 extra = (nm::ai_target_z() < nm::ai_own_z()) ? 0x800u : 0x400u;
                nm::view::AiRecordView(ar3).built_buttons() = (s16)(*P<u16>(nm::addr::side_stick_bits_2 + (u32)(nm::view::AiRecordView(ar3).own_vector_quadrant() * 2)) | extra);
            } else if (q >= 2) {
            }
        }
        u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
        u16 built = nm::view::AiRecordView(ar2).built_buttons();
        nm::view::AiRecordView(ar2).buttons_held() = built;
        return;
    }

    // Step 2: move along the ropes until within 230 units of the middle.
    if (plan_step == 2) {
        s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
        if (own_sit != 0xD) {
            native::ai_set_plan(0);
            return;
        }
        s32 q = nm::view::AiRecordView(ai_record).own_vector_quadrant();
        s32 q_lt_2 = (q < 2) ? 1 : 0;
        if (q == 0 || q == 2) {
            if (q == 2) {
            }
            f64 x = (f64)nm::ai_own_x();
            if (nm::ai_plan_103_f64_230() < x) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x200u;
            } else {
                if (x < nm::f64_minus_230()) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x100u;
                } else {
                    advance_step();
                }
            }
        } else if (q == 1 || q == 3) {
            if (q == 3) {
            }
            f64 z = (f64)nm::ai_own_z();
            if (nm::f64_230_6() < z) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x400u;
            } else {
                if (z < nm::f64_minus_230_2()) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x800u;
                } else {
                    advance_step();
                }
            }
        } else if (q >= 2) {
        }
        return;
    }

    // Step 3: C-Up with the stick toward the ropes.
    if (plan_step == 3) {
        s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
        if (own_sit == 0xD) {
            s32 q = nm::view::AiRecordView(ai_record).own_vector_quadrant();
            u16 stick = *P<u16>(nm::addr::side_stick_bits_2 + (u32)(q * 2));
            nm::view::AiRecordView(ai_record).buttons_pressed() = 8;
            nm::view::AiRecordView(ai_record).buttons_held() = stick;
        } else {
            if (own_sit != 0x1C) {
                native::ai_set_plan(0);
            }
        }
        return;
    }

    if (plan_step >= 2) {
    }
}

// func_8012E578 (wrestler_body_extent)
// Works out a box around a wrestler's body from his tracked body points: its centre,
// half-length (at least 29.7), fixed half-width of 36 and heading. On the cage wall four
// fixed points are used with the axes swapped for the wall he is on; otherwise the longest
// of four limb-to-limb spans decides the box.
void gwm_wrestler_body_extent_native(P<void> wrestler, nm::BodyExtent& out) {
    nm::Vec3f mid_origin{0.0f, 0.0f, 0.0f};
    nm::Vec3f mid_offset{0.0f, 0.0f, 0.0f};
    f32 mid_z;

    // On the cage wall: four body points, remapped to the wall's plane.
    if ((nm::view::WrestlerView(wrestler).area_bits() & 0x400u) != 0) {
        nm::Vec3f cage_pt[4];
        s32 q = nm::view::WrestlerView(wrestler).body_quadrant();
        for (s32 i = 0; i < 4; ++i) {
            u32 src = wrestler.a + (u32)(*P<s8>(nm::addr::body_extent_point_indexes + (u32)i) * 0xC) + 0x114u;
            cage_pt[i] = native::math_read_vec3(src);
            if (q == 0 || q == 2) {
                f32 tmp = cage_pt[i].z;
                cage_pt[i].z = cage_pt[i].y;
                cage_pt[i].y = tmp;
            } else if (q == 1 || q == 3) {
                f32 tmp = cage_pt[i].x;
                cage_pt[i].x = cage_pt[i].y;
                cage_pt[i].y = tmp;
            }
        }
        f32 m0a[9], m0b[9];
        native::math_measure_between_points_native(cage_pt[0], cage_pt[3], m0a);
        native::math_measure_between_points_native(cage_pt[1], cage_pt[2], m0b);
        u32 adiff = (u32)native::math_angle_difference(LIFT_TRUNC_W_S(m0a[7]), LIFT_TRUNC_W_S(m0b[7]));
        out.angle = native::math_add_angles((s32)((adiff >> 31) + adiff) >> 1, LIFT_TRUNC_W_S(m0b[7]));
        out.x = 36.0f;
        out.z = (f32)((f64)(m0a[4] + m0b[4]) * nm::f64_0p25());
        out.y = 0.0f;
        if ((f64)out.z < nm::f64_29p7()) {
            out.z = 29.7f;
        }
        f64 half = nm::f64_0p5_29();
        f32 f158 = cage_pt[0].z;
        f32 f164 = cage_pt[1].z;
        f32 f150 = cage_pt[0].x;
        f32 f15C = cage_pt[1].x;
        mid_origin.y = 0.0f;
        mid_offset.x = 0.0f;
        mid_offset.y = 0.0f;
        mid_z = (f32)(((f64)(f164 - f158) * half) + (f64)f158);
        mid_origin.x = (f32)(((f64)(f15C - f150) * half) + (f64)f150);
        // Elsewhere: measure four pairs of spans and keep the longest.
    } else {
        nm::Vec3f p1c8 = native::math_read_vec3(wrestler.a + 0x1C8u);
        nm::Vec3f p150 = native::math_read_vec3(wrestler.a + 0x150u);
        nm::Vec3f p174 = native::math_read_vec3(wrestler.a + 0x174u);
        nm::Vec3f p120 = native::math_read_vec3(wrestler.a + 0x120u);
        nm::Vec3f p1e0 = native::math_read_vec3(wrestler.a + 0x1E0u);
        nm::Vec3f p180 = native::math_read_vec3(wrestler.a + 0x180u);
        f32 m0a[9], m0b[9], m1a[9], m1b[9], m2a[9], m2b[9], m3a[9], m3b[9];
        native::math_measure_between_points_native(p1c8, p150, m0a);
        native::math_measure_between_points_native(p174, p150, m0b);
        native::math_measure_between_points_native(p1c8, p120, m1a);
        native::math_measure_between_points_native(p174, p120, m1b);
        native::math_measure_between_points_native(p1e0, p1c8, m2a);
        native::math_measure_between_points_native(p180, p174, m2b);
        native::math_measure_between_points_native(p1e0, p150, m3a);
        native::math_measure_between_points_native(p180, p150, m3b);

        const f32* b1;
        const f32* b0;
        if ((m1a[4] + m1b[4]) < (m0a[4] + m0b[4])) {
            b1 = m0a;
            b0 = m0b;
        } else {
            b1 = m1a;
            b0 = m1b;
        }
        s32 idx_b = 0xF;
        s32 idx_a = 8;
        if ((b1[4] + b0[4]) < (m2a[4] + m2b[4])) {
            b1 = m2a;
            b0 = m2b;
            idx_b = 0x11;
            idx_a = 9;
        }
        if ((b1[4] + b0[4]) < (m3a[4] + m3b[4])) {
            b1 = m3a;
            b0 = m3b;
            idx_b = 0x11;
            idx_a = 9;
        }
        u32 adiff = (u32)native::math_angle_difference(LIFT_TRUNC_W_S(b1[7]), LIFT_TRUNC_W_S(b0[7]));
        out.angle = native::math_add_angles((s32)((adiff >> 31) + adiff) >> 1, LIFT_TRUNC_W_S(b0[7]));
        out.x = 36.0f;
        out.z = (f32)((f64)(b1[4] + b0[4]) * nm::f64_0p25_2());
        out.y = 0.0f;
        if ((f64)out.z < nm::f64_29p7_2()) {
            out.z = 29.7f;
        }
        u32 pa = wrestler.a + (u32)(idx_a * 0xC) + 0x114u;
        u32 pb = wrestler.a + (u32)(idx_b * 0xC) + 0x114u;
        f64 half = nm::f64_0p5_30();
        f32 pbx = nm::view::Vec3fView(pb).x();
        mid_origin.x = (f32)(((f64)(nm::view::Vec3fView(pa).x() - pbx) * half) + (f64)pbx);
        f32 pbz = nm::view::Vec3fView(pb).z();
        mid_origin.y = 0.0f;
        mid_offset.x = 0.0f;
        mid_offset.y = 0.0f;
        mid_z = (f32)(((f64)(nm::view::Vec3fView(pa).z() - pbz) * half) + (f64)pbz);
    }

    // Centre of the box: midpoint of the chosen points, pushed out along the heading.
    mid_origin.z = mid_z;
    mid_offset.z = out.z;
    out.center.y = 0.0f;
    native::math_rotate_offset_xz_native(&mid_origin, mid_offset, out.angle, out.center);
}

void gwm_wrestler_body_extent(P<void> wrestler, P<void> out) {
    nm::BodyExtent ext{};
    gwm_wrestler_body_extent_native(wrestler, ext);
    nm::view::PlacementView(out).x() = ext.x;
    nm::view::PlacementView(out).y() = ext.y;
    nm::view::PlacementView(out).z() = ext.z;
    native::math_write_vec3(out.a + 0xCu, ext.center);
    nm::view::PlacementView(out).word_18_i() = ext.angle;
}

// func_8013BE70 (wrestler_state_207_dive_off_cage_wall)
// State 207: diving off the cage wall. Launches, falls under gravity while checking for
// contact with the target, and lands; a dive that hits nobody hurts the diver instead.
void gwm_wrestler_state_207_dive_off_cage_wall(P<void> step, s32 radius) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    auto advance_phase = [&]() {
        u32 hr = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 np = nm::view::WrestlerView(hr).phase() + 1;
        nm::view::WrestlerView(hr).phase() = np;
    };

    // Phase 0: start the dive move and its launch animation.
    if (phase == 0) {
        s32 nf8a = nm::view::WrestlerView(his_record).flags_8a() | 0x40;
        nm::view::WrestlerView(his_record).flags_8a() = (u16)nf8a;
        native::wrs_set_current_move((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x3D);
        u32 hr15 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation((s32)hr15, 0x322B, 0xE);
        advance_phase();
        return;
    }

    // Phase 1: leave the wall and begin falling.
    if (phase == 1) {
        nm::view::WrestlerView(his_record).flags_8a() = (u16)(nm::view::WrestlerView(his_record).flags_8a() | 0x40u);
        u32 hr17 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 left = nm::view::WrestlerView(hr17).anim_frames_left();
        if (left == phase) {
            nm::view::WrestlerView(hr17).slide_x() = 0.0f;            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).dive_height_step() = -8.0f;
            u32 hr19 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr19).slide_z() = 0.0f;            u32 hr20 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation((s32)hr20, 0x322C, 9);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).area_bits() = 1;
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).window_start_frame() = 0;
            u32 hr23 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr23).window_end_frame() = (s8)0xFF;
            native::eng_set_phase((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 2);
        }
        return;
    }

    if (phase_below_2 != 0) {
        return;
    }

    // Phase 2: falling; look for contact until he reaches mat height.
    if (phase == 2) {
        s32 nf8a = nm::view::WrestlerView(his_record).flags_8a() | 0x40;
        nm::view::WrestlerView(his_record).flags_8a() = (u16)nf8a;
        u32 hr8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::eng_push_out_of_walls((s32)hr8, 0x40800000, 0, 0xFFFFE);
        u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 sc0 = nm::view::WrestlerView(w).state_counter() & 1;
        if (sc0 == 0) {
            if (native::gcf_check_dive_contact((s32)w, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0) != 0) {
                u32 hr9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 nsc = nm::view::WrestlerView(hr9).state_counter() | 1;
                nm::view::WrestlerView(hr9).state_counter() = (u16)nsc;
            }
            w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        native::qcs_move_wrestler_by((s32)w, (s32)(w + 0x288u));
        u32 hr10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(hr10).dive_height_step() = (f32)((f64)nm::view::WrestlerView(hr10).dive_height_step() + nm::f64_minus_3_5());
        u32 hr11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((f64)nm::view::WrestlerView(hr11).y() <= nm::f64_161p5()) {
            nm::view::WrestlerView(hr11).y() = 161.5f;
            u32 hr12 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation((s32)hr12, 0x322D, 9);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).window_start_frame() = 1;
            u32 hr14 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr14).window_end_frame() = 2;
            advance_phase();
        }
    } else {
        // Phase 3: landing; on a miss apply crash damage to himself when it ends.
        if (phase == 3) {
            s32 sc0 = nm::view::WrestlerView(his_record).state_counter() & 1;
            if (sc0 == 0 && native::gcf_check_dive_contact((s32)his_record, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), radius) != 0) {
                u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr2).state_counter() = (u16)(nm::view::WrestlerView(hr2).state_counter() | 1u);
            }
            u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 nf8a = nm::view::WrestlerView(hr3).flags_8a() | 0x2000;
            nm::view::WrestlerView(hr3).flags_8a() = (u16)nf8a;
            native::wh_find_touching_wrestler((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::eng_push_out_of_walls((s32)hr4, 0x40800000, 0, 0xFFFFE);
            u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 sc0_2 = nm::view::WrestlerView(hr5).state_counter() & 1;
            if (sc0_2 != 0) {
                native::maf_on_animation_ending((s32)step, 0);
            } else {
                s32 left = nm::view::WrestlerView(hr5).anim_frames_left();
                if (left <= 0) {
                    u32 mrec = static_cast<u32>(P<void>(nm::view::WrestlerView(hr5).move_record()).a);
                    native::crowd_add_to_spirit((s32)hr5, (s32)nm::view::MoveRecordView(mrec).byte_18());
                    native::wrs_set_current_move((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x19);
                    u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    native::wh_copy_move_to_other((s32)hr6, (s32)hr6);
                    u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    native::cfg_apply_move_damage((s32)hr7, (s32)hr7);
                    native::gcf_state_after_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
                }
            }
        }
    }
}

// func_80119E00 (wrestler_state_127_hold_from_grapple)
// State 127: holding an opponent after a grapple (the held man is in state 128). Applies
// the hold, then lets the holder walk the held man around with the stick until he lets go
// with R, play is stopped, or the hold is broken; then plays the release.
void gwm_wrestler_state_127_hold_from_grapple(s32 step) {

    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 phase_times_4 = (s32)(phase * 4u);
    if (phase >= 5u) {
        return;
    }

    auto advance_phase = [&]() {
        u32 np = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
        nm::view::WrestlerView(his_record).phase() = np;
    };

    switch (phase) {
    // Phases 0-1: apply the hold and remember the distance between the two men.
    case 0: {
        s32 gf = nm::view::WrestlerView(his_record).grab_flags();
        nm::view::WrestlerView(his_record).flags_80() = (u16)(nm::view::WrestlerView(his_record).flags_80() | 1u);
        s32 file = ((gf & 0x20) != 0) ? 0x315B : 0x3161;
        if ((gf & 0x180) == 0x180) {
            s32 nsc = nm::view::WrestlerView(his_record).state_counter() | 0x20;
            nm::view::WrestlerView(his_record).state_counter() = (u16)nsc;
            s32 tr = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::glc2_start_placement_slide((s32)his_record, tr, 0);
        }
        native::ama_start_animation((s32)his_record, file, 2);
        nm::view::WrestlerView(his_record).phase() = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
        [[fallthrough]];
    }
    case 1: {
        s32 sc5 = nm::view::WrestlerView(his_record).state_counter() & 0x20;
        if (sc5 != 0) {
            native::chs_step_timed_slide((s32)his_record, 0);
        }
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left <= 0) {
            f32 dist = native::math_distance_xz((s32)(his_record + 0xFCu), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a) + 0xFC);
            s32 slot = nm::view::StepContextView(step).slot();
            *P<f32>(nm::addr::hold_grapple_distances + (u32)(slot * 4)) = dist;
            s32 gf5 = nm::view::WrestlerView(his_record).grab_flags() & 0x20;
            s32 f2 = (gf5 != 0) ? 0x315D : 0x3163;
            native::ama_start_animation((s32)his_record, f2, 0);
            advance_phase();
        }
        break;
    }
    // Phase 2: holding; walk with the stick, release on R or when a break flag is set.
    case 2: {
        if ((nm::view::WrestlerView(his_record).grab_flags() & 0x20) == 0) {
            nm::view::WrestlerView(his_record).flags_80() = (u16)(nm::view::WrestlerView(his_record).flags_80() | 0x240u);
        }
        u32 tr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 ts = nm::view::WrestlerView(tr2).state();
        if (ts != 0x80) {
            native::wh_clear_partner_links((s32)his_record);
            advance_phase();
            break;
        }
        s32 slot2 = nm::view::StepContextView(step).slot();
        u16 held = nm::view::StepContextView((u32)step).controls_held();
        s32 s4 = slot2 * 4;
        s32 dist_bits = *P<s32>(nm::addr::hold_grapple_distances + (u32)s4);
        native::maf_walk_with_held_man((s32)his_record, (s32)tr2, (s32)held, nm_arg<f32>(dist_bits));
        s32 cp4 = nm::view::StepContextView((u32)step).controls_pressed() & 0x10;
        if (cp4 != 0 || native::pmc_match_play_on_hold() != 0) {
            nm::view::WrestlerView(his_record).break_flags() = (u16)(nm::view::WrestlerView(his_record).break_flags() | 1u);
        }
        u16 bf2 = nm::view::WrestlerView(his_record).break_flags();
        s32 nbf = bf2 | 4;
        if ((bf2 & 3u) != 0) {
            nm::view::WrestlerView(his_record).break_flags() = (u16)nbf;
            native::eng_set_phase((s32)his_record, -1);
        }
        break;
    }
    // Phases 3-4: release animation.
    case 3: {
        s32 gf5 = nm::view::WrestlerView(his_record).grab_flags() & 0x20;
        s32 f3 = 0x315F;
        if (gf5 == 0) {
            u32 tr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 ts2 = nm::view::WrestlerView(tr3).state();
            f3 = 0x3167;
            if (ts2 == 0x80) {
                s32 bf0 = nm::view::WrestlerView(his_record).break_flags() & 1;
                s32 fbit = (bf0 == 0) ? 0x3167 : 0;
                f3 = fbit | 0x3165;
            }
        }
        native::ama_start_animation((s32)his_record, f3, 0);
        nm::view::WrestlerView(his_record).phase() = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
        [[fallthrough]];
    }
    case 4: {
        s32 nf80 = nm::view::WrestlerView(his_record).flags_80() | 1;
        nm::view::WrestlerView(his_record).flags_80() = (u16)nf80;
        native::eng_push_out_of_walls((s32)his_record, 0x40000000, 0, 2);
        native::maf_on_animation_ending(step, 0);
        break;
    }
    }
}

// func_80125190 (wrestler_state_129_grapple_reversed_attacker)
// State 129: the attacker whose grapple is being reversed (the reverser is in state 130).
// Rolls to resist; failing it he goes straight into the losing animation. Otherwise the
// two lock up, and he can steer the pair with the stick or let go with R until the
// reversal is resolved by one of the break flags.
void gwm_wrestler_state_129_grapple_reversed_attacker(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 phase_times_4 = (s32)(phase * 4u);
    if (phase >= 7u) {
        return;
    }

    switch (phase) {
    // Phase 0: resistance roll decides between the lock-up and an immediate loss.
    case 0: {
        s32 slot = nm::view::StepContextView(step).slot();
        s32 tslot = nm::view::StepContextView(step).target_slot();
        s32 s4 = slot * 4;
        *P<s32>(nm::addr::grapple_reversal_target_slot + (u32)s4) = tslot;
        s32 file2 = 0x316B;
        if (native::gla_roll_chance_by_kind((s32)his_record, target_record, 0xA) != 0) {
            s32 np = nm::view::WrestlerView(his_record).phase() + 1;
            nm::view::WrestlerView(his_record).phase() = np;
        } else {
            file2 = 0x3179;
            nm::view::WrestlerView(his_record).phase() = 6;
            nm::view::WrestlerView(his_record).break_flags() = (u16)(nm::view::WrestlerView(his_record).break_flags() | 8u);
        }
        native::ama_start_animation((s32)his_record, file2, 3);
        break;
    }
    // Phase 1: reversal animation, then into the lock-up loop.
    case 1: {
        native::misc_push_out_of_walls_carrying_until_frame((s32)his_record, target_record, 0, 0x40800000, 0, 0xFFFFE);
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left <= 0) {
            native::ama_start_animation((s32)his_record, 0x316D, 1);
            s32 nbf = nm::view::WrestlerView(his_record).break_flags() & 0xFFEB;
            nm::view::WrestlerView(his_record).break_flags() = (u16)nbf;
            nm::view::WrestlerView(his_record).phase() = nm::view::WrestlerView(his_record).phase() + 1;
        }
        break;
    }
    // Phase 2: locked up; release, get broken up, take the reversal move, or steer.
    case 2: {
        u16 bf3 = nm::view::WrestlerView(his_record).break_flags();
        nm::view::WrestlerView(his_record).flags_80() = (u16)(nm::view::WrestlerView(his_record).flags_80() | 0x140u);
        bool release = (bf3 & 1u) != 0;
        if (!release) {
            s32 cp4 = nm::view::StepContextView(step).controls_pressed() & 0x10;
            if (cp4 != 0 || native::pmc_match_play_on_hold() != 0) {
                release = true;
            }
        }
        if (release) {
            s32 nbf = nm::view::WrestlerView(his_record).break_flags() | 1;
            nm::view::WrestlerView(his_record).break_flags() = (u16)nbf;
            native::ama_start_animation((s32)his_record, 0x316F, 1);
            s32 np = nm::view::WrestlerView(his_record).phase() + 1;
            nm::view::WrestlerView(his_record).phase() = np;
        } else {
            u16 bf4 = nm::view::WrestlerView(his_record).break_flags();
            s32 b4 = bf4 & 0x10;
            if (b4 != 0) {
                u16 f8a = nm::view::WrestlerView(his_record).flags_8a();
                native::ama_start_animation((s32)his_record, static_cast<u32>((((f8a & 2u) != 0) ? 0x3177 : 0) | 0x3175), 1);
                nm::view::WrestlerView(his_record).phase() = 4;
            } else {
                s32 b2 = bf4 & 4;
                if (b2 != 0) {
                    native::ama_start_animation((s32)his_record, 0x3171, 1);
                    nm::view::WrestlerView(his_record).phase() = 5;
                } else {
                    s32 b1 = bf4 & 2;
                    if (b1 != 0) {
                        s32 file = native::movex_anim(target_record, 1);
                        native::ama_start_animation((s32)his_record, file, 1);
                    } else {
                        s32 s2 = nm::view::StepContextView(step).slot();
                        s32 ts = *P<s32>(nm::addr::grapple_reversal_target_slot + (u32)(s2 * 4));
                        u16 held = nm::view::StepContextView(step).controls_held();
                        native::caa_steer_reversed_grapple_pair((s32)his_record, (s32)(nm::addr::wrestler_records + (u32)(ts * 0x358)), (s32)held);
                    }
                }
            }
        }
        break;
    }
    // Phases 3-6: the various endings, each waiting for its animation to finish.
    case 3:
        native::ama_push_out_of_walls_with_partners((s32)his_record, target_record, 0, 0);
        native::maf_on_animation_ending((s32)step, 0);
        break;
    case 4:
        native::eng_push_out_of_walls((s32)his_record, 0x40000000, 0, 2);
        native::maf_on_animation_ending((s32)step, 0);
        break;
    case 5: {
        s32 s3 = nm::view::StepContextView(step).slot();
        s32 ts = *P<s32>(nm::addr::grapple_reversal_target_slot + (u32)(s3 * 4));
        native::ama_push_out_of_walls_with_partners((s32)his_record, (s32)(nm::addr::wrestler_records + (u32)(ts * 0x358)), 0, 0);
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left == 1) {
            native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a), (s32)his_record);
        }
        native::maf_on_animation_ending((s32)step, 0x200);
        break;
    }
    case 6:
        native::ama_push_out_of_walls_with_partners((s32)his_record, target_record, 0, 0);
        native::maf_on_animation_ending((s32)step, 0x259);
        break;
    }
}

// func_8012F518 (layout_seeding_page_rows)
// Lays out the tournament seeding / standings page: one row per entrant (in two columns
// for a new tournament, grouped by standing afterwards), hides the unused rows, positions
// the bottom row, sets the page labels and puts the cursor in its starting place.
s32 gwm_layout_seeding_page_rows(void) {
    s32 tkind = nm::tournament_kind();
    u32 menu_row = static_cast<u32>(nm::seeding_page_rows());
    s32 row_idx = 0;

    // New tournament: entrants in order, only the chosen seed row selectable.
    if (tkind == 0) {
        if ((s32)nm::entrant_count() > 0) {
            s32 choice = nm::seeding_choice();
            f64 d64 = nm::f64_64_2();
            do {
                u16 fl = (u16)(nm::view::MenuRowView(menu_row).flags() & 0xFFF0u);
                if (row_idx != choice) {
                    fl = (u16)(fl | 8u);
                }
                nm::view::MenuRowView(menu_row).flags() = fl;
                nm::view::MenuRowView(menu_row).label() = (s16)(row_idx + 0x6700);
                nm::view::MenuRowView(menu_row).y() = (f32)(((row_idx >> 1) - 1) * 0xE);
                nm::view::MenuRowView(menu_row).style() = P<void>((s32)nm::addr::menu_row_style_70);                nm::view::MenuRowView(menu_row).x() = (f32)((f64)(((row_idx & 1) * 2) - 1) * d64);
                menu_row += 0x88u;
                row_idx += 1;
            } while (row_idx < (s32)nm::entrant_count());
        }
        // Tournament under way: list entrants by standing.
    } else {
        f64 d64 = nm::f64_64_3();
        for (s32 i = 0; i < 0x10; ++i) {
            if ((s32)nm::mode_number() > 0) {
                s32 lbl = 0x6700;
                s32 j = 0;
                do {
                    if ((s32)*P<u8>(nm::addr::entrant_standings + (u32)j) == i) {
                        nm::view::MenuRowView(menu_row).label() = (s16)lbl;
                        nm::view::MenuRowView(menu_row).flags() = (u16)(nm::view::MenuRowView(menu_row).flags() & 0xFFF0u);
                        if ((nm::tournament_kind() & 0x40) == 0) {
                            nm::view::MenuRowView(menu_row).y() = (f32)(((row_idx >> 1) - 1) * 0xE);
                            nm::view::MenuRowView(menu_row).style() = P<void>((s32)nm::addr::menu_row_style_70);                            nm::view::MenuRowView(menu_row).x() = (f32)((f64)(((row_idx & 1) * 2) - 1) * d64);
                        } else {
                            u32 def = static_cast<u32>(P<void>(nm::view::MenuRowView(menu_row).def()).a);
                            nm::view::MenuRowView(menu_row).x() = (f32)nm::view::RowStylePointView(def)[0].x();
                            f32 dy = (f32)nm::view::RowStylePointView(def)[0].y();
                            nm::view::MenuRowView(menu_row).y() = dy;
                            if ((nm::tournament_kind() & 0x80) != 0) {
                                f32 ny;
                                if (row_idx == 0) {
                                    ny = dy - 7.0f;
                                } else if (row_idx >= 0xB) {
                                    ny = dy - 21.0f;
                                } else {
                                    ny = dy - 14.0f;
                                }
                                nm::view::MenuRowView(menu_row).y() = ny;
                            }
                            u32 def3 = static_cast<u32>(P<void>(nm::view::MenuRowView(menu_row).def()).a);
                            nm::view::MenuRowView(menu_row).style() = P<void>((s32)(nm::addr::menu_row_styles + (u32)(nm::view::MenuRowDefView(def3).style() * 0xC)));                        }
                        menu_row += 0x88u;
                        row_idx += 1;
                    }
                    j += 1;
                    lbl += 1;
                } while (j < (s32)nm::mode_number());
            }
        }
    }

    // Hide the rows that are not used, then place the row beneath the list.
    while (row_idx < 0x10) {
        nm::view::MenuRowView(menu_row).flags() = (u16)(nm::view::MenuRowView(menu_row).flags() | 1u);
        row_idx += 1;
        menu_row += 0x88u;
    }

    s32 set = 1;
    if ((nm::tournament_kind() & 0x80) != 0) {
        u32 def = static_cast<u32>(P<void>(nm::view::MenuRowView(menu_row).def()).a);
        s32 ny = (s32)nm::view::RowStylePointView(def)[0].y() - 0xE;
        nm::view::MenuRowView(menu_row).y() = (f32)ny;
    } else {
        u32 def = static_cast<u32>(P<void>(nm::view::MenuRowView(menu_row).def()).a);
        nm::view::MenuRowView(menu_row).y() = (f32)nm::view::RowStylePointView(def)[0].y();
        s32 tk2 = nm::tournament_kind();
        s32 bit4 = tk2 & 0x10;
        if (tk2 == 1) {
            set = 0x83;
        } else {
            set = (bit4 != 0) ? 4 : 0x80;
        }
    }

    native::awa_set_seeding_page_labels(set);
    // Starting cursor: the chosen seed row for a new tournament, else a bottom button.
    bool set_choice_cursor = false;
    if (nm::tournament_kind() == 0) {
        if ((s32)nm::mode_number() > 0) {
            s32 k = 0;
            do {
                *P<s8>(nm::addr::entrant_standings + (u32)k) = 0xF;
                k += 1;
            } while (k < (s32)nm::mode_number());
        }
        if (nm::tournament_kind() == 0) {
            s32 ec = nm::entrant_count();
            s32 sc2 = nm::seeding_choice();
            if (sc2 < ec) {
                nm::seeding_screen_cursor() = (s16)sc2;
                nm::seeding_first_pick_made() = 0u;
                set_choice_cursor = true;
            }
        }
    }
    if (!set_choice_cursor) {
        s32 tk4 = nm::tournament_kind();
        s16 cur = 0x11;
        if ((tk4 & 0x90) == 0 && tk4 != 1) {
            cur = ((tk4 & 0x40) == 0) ? 0x10 : 1;
        }
        nm::seeding_screen_cursor() = cur;
        nm::seeding_first_pick_made() = 0u;
    }
    return 0x10;
}

// func_80141D70 (knock_match_object)
// Hits a standing match object (a ladder, for example). Depending on the strength of the
// knock and whether anyone is on it, it either topples (with a velocity along `direction`
// and a random spin) or just wobbles for a moment.
void gwm_knock_match_object_vec(s32 object, u32 strength, const nm::Vec3f& direction, s32 arg3) {
    s32 chance = arg3;
    u32 kind = strength;
    u32 record = nm::addr::match_objects + (u32)(object * 0xB4);
    s32 c0 = nm::view::MatchObjectView(record).climber_side_0();
    s32 has_climber = (c0 != -1 || nm::view::MatchObjectView(record).climber_side_1() != c0) ? 1 : 0;

    // Chance to topple by knock strength; reduced when a wrestler is on the object.
    switch (kind) {
    case 0:
    case 1:
    case 5:
        chance = 0;
        break;
    case 2:
    case 3:
    case 4:
    case 11:
        chance = 0x3E8;
        break;
    case 6:
    case 7:
        chance = (has_climber != 0) ? 0xFA : 0x3E8;
        break;
    case 8:
    case 9:
    case 10:
        chance = (has_climber != 0) ? 0x1F4 : 0x3E8;
        break;
    default:
        break;
    }

    // Topple: clear its motion, then give it travel (if unoccupied) and spin.
    if (native::core_chance_in_1000(chance) != 0) {
        u32 velocity = record + 0x60u;
        nm::view::MatchObjectView(record).flags() = (u16)((nm::view::MatchObjectView(record).flags() | 0x4000u) & 0xDFFFu);
        native::mem_zero_bytes((s32)velocity, 0x1C);
        native::mem_zero_bytes((s32)(record + 0x7Cu), 0x1C);
        s32 rnd = native::math_random_0_to_999();
        s32 spin_mag = (rnd % 15) + 0xA;
        s32 cs0 = nm::view::MatchObjectView(record).climber_side_0();
        if (cs0 == -1 && nm::view::MatchObjectView(record).climber_side_1() == cs0) {
            nm::view::MatchObjectView(record).velocity_x() = direction.x;
            nm::view::MatchObjectView(record).velocity_y() = direction.y;
            nm::view::MatchObjectView(record).velocity_z() = direction.z;
            native::math_vec3_normalize((s32)velocity);
            spin_mag *= 2;
            f32 spd = (f32)((native::math_random_0_to_999() % 3) + 5);
            native::math_vec3_scale((s32)velocity, spd, (s32)velocity);
            f32 vx = nm::view::MatchObjectView(record).velocity_x();
            f64 c = nm::f64_0p025_3();
            f64 vz = (f64)nm::view::MatchObjectView(record).velocity_z();
            f64 prod = -(vz * c);
            nm::view::MatchObjectView(record).velocity_y() = 0.0f;            f32 fprod = (f32)prod;
            nm::view::MatchObjectView(record).gravity() = (f32)-((f64)vx * c);
            nm::view::MatchObjectView(record).unknown_84() = fprod;
        }

        s32 ang_sum = native::math_add_angles(nm::view::MatchObjectView(record).angle_58(), nm::view::MatchObjectView(record).angle_5c());
        s32 dir_ang = native::math_angle_of_vector(direction.x, direction.z);
        s32 adiff = native::math_angle_difference(static_cast<s32>(-ang_sum), dir_ang);
        if (native::math_iabs(adiff) < 0x11D ||
            native::math_iabs(adiff) >= 0x6E3) {
            nm::view::MatchObjectView(record).spin_70() = (native::math_iabs(adiff) < 0x401) ? spin_mag : -spin_mag;
        } else {
            nm::view::MatchObjectView(record).spin_6c() = (adiff > 0) ? -spin_mag : spin_mag;
        }

        f64 sixth = nm::f64_0p16666666666666666_4();
        s32 s6c = nm::view::MatchObjectView(record).spin_6c();
        s32 s70 = nm::view::MatchObjectView(record).spin_70();
        f64 s70_scaled = (f64)s70 * sixth;
        nm::view::MatchObjectView(record).spin_step_88_i() = LIFT_TRUNC_W_D((f64)s6c * sixth);
        nm::view::MatchObjectView(record).spin_step_8c_i() = LIFT_TRUNC_W_D(s70_scaled);
        nm::view::MatchObjectView(record).wobble_x() = nm::view::MatchObjectView(record).x();        nm::view::MatchObjectView(record).wobble_y() = nm::view::MatchObjectView(record).y();        nm::view::MatchObjectView(record).wobble_z() = nm::view::MatchObjectView(record).z();        nm::view::MatchObjectView(record).kept_angle_34() = nm::view::MatchObjectView(record).angle_50();
        nm::view::MatchObjectView(record).kept_angle_38() = nm::view::MatchObjectView(record).angle_54();
        nm::view::MatchObjectView(record).kept_angle_3c() = nm::view::MatchObjectView(record).angle_58();
        nm::view::MatchObjectView(record).kept_angle_40() = nm::view::MatchObjectView(record).angle_5c();
        f64 wy = (f64)nm::view::MatchObjectView(record).wobble_y();
        if (!(nm::f64_153_2() <= wy)) {
            nm::view::MatchObjectView(record).wobble_y() = 0.0f;            return;
        }
        nm::view::MatchObjectView(record).wobble_y() = 90.0f;
        // No topple: start a short wobble unless it is already falling.
    } else {
        u16 fl = nm::view::MatchObjectView(record).flags();
        if ((fl & 0x4000u) == 0) {
            nm::view::MatchObjectView(record).flags() = (u16)(fl | 0x2000u);
            s32 wt = (kind == 0u)
                ? ((native::math_random_0_to_999() % 10) + 9)
                : ((native::math_random_0_to_999() % 20) + 0x14);
            nm::view::MatchObjectView(record).wobble_time() = wt;
            nm::view::MatchObjectView(record).wobble_x() = nm::view::MatchObjectView(record).x();            nm::view::MatchObjectView(record).wobble_y() = nm::view::MatchObjectView(record).y();            nm::view::MatchObjectView(record).wobble_z() = nm::view::MatchObjectView(record).z();            nm::view::MatchObjectView(record).kept_angle_34() = nm::view::MatchObjectView(record).angle_50();
            nm::view::MatchObjectView(record).kept_angle_38() = nm::view::MatchObjectView(record).angle_54();
            nm::view::MatchObjectView(record).kept_angle_3c() = nm::view::MatchObjectView(record).angle_58();
            nm::view::MatchObjectView(record).kept_angle_40() = nm::view::MatchObjectView(record).angle_5c();
        }
    }
}

void gwm_knock_match_object(s32 object, u32 strength, P<void> direction, s32 arg3) {
    const nm::Vec3f dir = (direction.a != 0u) ? native::math_read_vec3(direction.a) : nm::Vec3f{ 0.0f, 0.0f, 0.0f };
    gwm_knock_match_object_vec(object, strength, dir, arg3);
}

// func_80039C20 (pfs_allocate_file)
// Creates a new file (note) on the Controller Pak: checks that no such file exists, that
// there is room and a free directory entry, claims the needed pages (chaining across
// memory banks) and writes the directory entry. Returns 0 or a pfs error code.
s32 gwm_pfs_allocate_file(s32 pfs, u32 company, s32 game_code, s32 game_name, s32 ext_name, s32 length, s32 file_no) {
    u8 cur_inode[0x100]{};
    u8 prev_inode[0x100]{};
    u8 dir_entry[0x20]{};
    s32 start_page_ref = 0;
    s32 free_bytes = 0;
    s32 first_page = -1;
    s32 declared_pages = 0;
    s32 last_page = 0;

    const u16 comp_u16 = static_cast<u16>(company);
    const u32 comp = static_cast<u32>(comp_u16);
    s32 prev_last_page = 0;
    s32 prev_bank = 0;
    s32 i = 0;
    const s32 bad = static_cast<s32>(comp == 0u) | static_cast<s32>(game_code == 0);
    if (bad != 0) {
        return 5;
    }

    // Size in pages, then the checks: not already there, enough space, a free entry.
    s32 rounded = length + 0xFF;
    if (rounded < 0) {
        rounded = length + 0x1FE;
    }
    s32 pages = rounded >> 8;

    const s32 r1 = nm_arg<s32>(native::maf_pfs_find_file(pfs, static_cast<s32>(comp), game_code, P<u8>(game_name), ext_name, file_no));
    if (r1 != 0 && r1 != 5) {
        return r1;
    }

    if (*P<s32>(static_cast<u32>(file_no)) != -1) {
        return 9;
    }

    gwm_pfs_free_blocks_host(P<void>(pfs), free_bytes);
    if (free_bytes < length) {
        return 7;
    }
    if (pages == 0) {
        return 5;
    }

    const s32 r2 = nm_arg<s32>(native::maf_pfs_find_file(pfs, 0, 0, 0, 0, file_no));
    if (r2 != 0 && r2 != 5) {
        return r2;
    }

    if (*P<s32>(static_cast<u32>(file_no)) == -1) {
        return 8;
    }

    // Claim pages bank by bank, linking each bank's last page to the next bank's first.
    const u8 banks = nm::view::OSPfsView(static_cast<u32>(pfs)).banks();
    if (banks != 0u) {
        s32 j = 0;
        for (;;) {
            const u32 j_lo = static_cast<u32>(j & 0xFF);
            s32 st = native::maf_pfs_rw_inode_host(P<void>(pfs), cur_inode, 0, j_lo);
            if (st != 0) {
                return st;
            }
            st = gwm_pfs_declare_pages_host(P<void>(pfs), cur_inode, pages, first_page, static_cast<u8>(j_lo), declared_pages, last_page);
            if (st != 0) {
                return st;
            }
            if (first_page != -1) {
                if (i != 0) {
                    prev_inode[prev_last_page * 2] = static_cast<u8>(j);
                    prev_inode[prev_last_page * 2 + 1] = static_cast<u8>(first_page);
                    const s32 werr = native::maf_pfs_rw_inode_host(P<void>(pfs), prev_inode, 1, static_cast<u32>(prev_bank & 0xFF));
                    if (werr != 0) {
                        return werr;
                    }
                } else {
                    start_page_ref = (j << 8) | (first_page & 0xFF);
                }
                if (declared_pages >= pages) {
                    pages = 0;
                    const s32 werr = native::maf_pfs_rw_inode_host(P<void>(pfs), cur_inode, 1, j_lo);
                    if (werr != 0) {
                        return werr;
                    }
                    break;
                }
                std::memcpy(prev_inode, cur_inode, sizeof(prev_inode));
                prev_last_page = last_page;
                prev_bank = j;
                i += 1;
                pages -= declared_pages;
            }
            j += 1;
            if (static_cast<u32>(j & 0xFF) >= static_cast<u32>(nm::view::OSPfsView(static_cast<u32>(pfs)).banks())) {
                break;
            }
        }
    }

    // Fill in and write the directory entry.
    if (pages > 0 || first_page == -1) {
        return 3;
    }
    const u32 gc = static_cast<u32>(game_code);
    dir_entry[0] = static_cast<u8>(gc >> 24);
    dir_entry[1] = static_cast<u8>(gc >> 16);
    dir_entry[2] = static_cast<u8>(gc >> 8);
    dir_entry[3] = static_cast<u8>(gc);
    dir_entry[4] = static_cast<u8>(comp_u16 >> 8);
    dir_entry[5] = static_cast<u8>(comp_u16);
    const u16 sp = static_cast<u16>(start_page_ref);
    dir_entry[6] = static_cast<u8>(sp >> 8);
    dir_entry[7] = static_cast<u8>(sp);
    dir_entry[10] = 0u;
    dir_entry[11] = 0u;
    for (u32 k = 0; k < 4u; ++k) {
        dir_entry[0x0Cu + k] = *P<u8>(static_cast<u32>(ext_name) + k);
    }
    for (u32 k = 0; k < 0x10u; ++k) {
        dir_entry[0x10u + k] = *P<u8>(static_cast<u32>(game_name) + k);
    }
    const s32 dir_table = nm::view::OSPfsView(static_cast<u32>(pfs)).dir_table();
    const s32 fno = *P<s32>(static_cast<u32>(file_no));
    return native::gcf_cont_ram_write_host(
        static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a),
        nm::view::OSPfsView(static_cast<u32>(pfs)).channel(),
        (dir_table + fno) & 0xFFFF,
        dir_entry,
        0);
}

// func_8010A1D0 (ai_plan_105_109_running_attack)
// CPU plans 105-109: running attacks. Step 0 looks up the attack's button and trigger
// distance and starts the run toward the target; steps 1-2 wait for the run to get going;
// step 3 presses the attack when close enough (or reacts with L to certain situations).
void gwm_ai_plan_105_109_running_attack(void) {
    u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ar3).plan_step();

    // Step 0: attack button and distance for this plan, then start running.
    if (plan_step == 0) {
        s32 plan = nm::view::AiRecordView(ar3).plan();
        nm::view::AiRecordView(ar3).plan_distance() = 0.0f;        if (plan == 0x6D) {
            nm::view::AiRecordView(ar3).built_buttons() = 0x8000u;
            nm::view::AiRecordView(ar3).plan_distance() = 160.0f;
        } else {
            u32 rec = nm::addr::ai_plan_105_109_rows;
            for (s32 i = 1; i <= 4; ++i) {
                if ((s32)*P<s16>(rec) == plan) {
                    s32 idx = nm::view::AiPlanEntryView(rec).w2();
                    u32 lv = static_cast<u32>(nm::view::AiRecordView(ar3).level_values());
                    nm::view::AiRecordView(ar3).plan_distance() = *P<f32>(lv + (u32)(idx * 8));
                    nm::view::AiRecordView(ar3).built_buttons() = nm::view::AiPlanEntryView(rec).w4();
                    break;
                }
                s32 lt4 = (i < 4) ? 1 : 0;
                rec += 6u;
                if (lt4 == 0) {
                    break;
                }
            }
        }
        u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 plan2 = nm::view::AiRecordView(ar2).plan();
        s32 lt107 = (plan2 < 0x6B) ? 1 : 0;
        if (plan2 < 0x69) {
        } else if (lt107 != 0) {
            nm::view::AiRecordView(ar2).buttons_held() = 4u;
            nm::view::AiRecordView(ar2).plan_step() = 3;
        } else {
            s32 lt110 = (plan2 < 0x6E) ? 1 : 0;
            if (lt110 != 0) {
                u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
                s32 st = nm::view::WrestlerView(w).state();
                if (st == 3) {
                    nm::view::AiRecordView(ar2).plan_step() = st;
                } else {
                    u32 dir = (u32)native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
                    s32 half = (s32)((dir >> 31) + dir) >> 1;
                    u16 stick = *P<u16>(nm::addr::side_stick_bits_2 + (u32)(half * 2));
                    u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(ar5).buttons_held() = (s16)(stick | 4u);
                    nm::view::AiRecordView(ar5).plan_step() = 1;
                }
            }
        }
        return;
    }

    // Steps 1-2: wait while the run starts up or rebounds off the ropes.
    if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(ar3).own_situation();
        if (own_sit != 2) {
            if (own_sit == 4) {
                nm::view::AiRecordView(ar3).plan_step() = 2;
            } else {
                native::ai_set_plan(0);
            }
        }
        return;
    }

    if (plan_step == 2) {
        s32 own_sit = nm::view::AiRecordView(ar3).own_situation();
        if (own_sit == 2) {
            nm::view::AiRecordView(ar3).plan_step() = 3;
        } else if (own_sit != 4) {
            native::ai_set_plan(0);
        }
        return;
    }

    // Step 3: running; trigger the attack at the planned distance.
    if (plan_step >= 2) {
        if (plan_step == 3) {
            s32 own_sit = nm::view::AiRecordView(ar3).own_situation();
            u32 sub = (u32)(own_sit - 2);
            s32 off = (s32)(sub * 4u);
            if (sub >= 0xAu) {
                native::ai_set_plan(0);
                return;
            }
            switch (own_sit) {
            case 3:
            case 6:
            case 7:
            case 9:
            case 10:
                native::ai_set_plan(0);
                return;
            case 2: {
                u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                s32 phase = nm::view::WrestlerView(w2).phase();
                if (phase != 2) {
                    return;
                }
                u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
                bool check_dist = true;
                if ((f64)nm::view::AiRecordView(ar4).estimate_of_68() < nm::f64_170_35()) {
                    if (native::core_chance_in_1000(nm::view::AiRecordView(ar4).skill_chance()) != 0) {
                        u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
                        s32 tsit = nm::view::AiRecordView(ar).target_situation();
                        if (tsit == 8) {
                            nm::view::AiRecordView(ar).buttons_held() = 0x20u;
                            check_dist = false;
                        } else {
                            if (tsit == 0xB) {
                                nm::view::AiRecordView(ar).buttons_held() = 0x20u;
                                check_dist = false;
                            }
                        }
                    } else {
                    }
                }
                if (check_dist) {
                    u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
                    if ((f64)nm::view::AiRecordView(ar6).target_distance() < ((f64)nm::view::AiRecordView(ar6).plan_distance() + nm::f64_100_14())) {
                        u16 built = nm::view::AiRecordView(ar6).built_buttons();
                        nm::view::AiRecordView(ar6).buttons_held() = built;
                    }
                }
                return;
            }
            case 4:
                native::ai_set_plan(0x77);
                return;
            default:
                return;
            }
        }
    } else {
    }
}

// func_801336D4 (place_ringside_grapple_pair)
// Starts a grapple that happens at the ropes, on the apron or at ringside: works out where
// this wrestler must stand and which way to face (attacker in states 134/156, otherwise
// the man being grabbed), then starts a six-frame slide into place with the right animation.
void gwm_place_ringside_grapple_pair(P<void> step) {
    nm::Vec3f local_off{};
    nm::Vec3f target_pos{};

    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 state = nm::view::WrestlerView(his_record).state();
    s32 file = 0;
    s32 kind = 3;
    u32 wrestler;
    bool do_slide = true;

    // Attacker: position relative to the other man, by where each of them is standing.
    if (state == 0x86 || state == 0x9C) {
        s32 gf = nm::view::WrestlerView(his_record).grab_flags();
        if ((gf & 0x20000) != 0) {
            local_off.x = 0.0f;
            local_off.y = 0.0f;
            file = 0x2E72;
            if ((nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() & 0x04000000) != 0) {
                local_off.z = -50.0f;
            } else {
                local_off.z = -77.0f;
                u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::gameplay_wrestler_set_move((s32)hr2, (s32)nm::view::WrestlerView(hr2).slot(), 0x9A);
                file = nm_arg<s32>(native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0));
            }
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).wanted_facing() = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).zone_index() * 4));
            const nm::Vec3f origin = native::math_read_vec3(static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a) + 0x120u);
            native::math_rotate_offset_xz_native(&origin, local_off, nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).wanted_facing(), target_pos);
        } else {
            u32 tr = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            if ((nm::view::WrestlerView(tr).area_bits() & 0x3C0u) != 0) {
                if ((gf & 0x04000000) != 0) {
                    local_off.x = 0.0f;
                    local_off.y = 0.0f;
                    local_off.z = 90.0f;
                    u32 tr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    const nm::Vec3f origin = native::math_read_vec3(tr2 + 0x120u);
                    native::math_rotate_offset_xz_native(&origin, local_off, nm::view::WrestlerView(tr2).facing(), target_pos);
                    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).wanted_facing() = native::math_add_angles(nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing(), 0x800);
                    u32 tr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    file = 0x330E;
                    nm::view::WrestlerView(tr3).state_counter() = (u16)(nm::view::WrestlerView(tr3).state_counter() | 4u);
                } else {
                    target_pos.x = nm::view::WrestlerView(his_record).body_x();
                    target_pos.y = nm::view::WrestlerView(his_record).body_y();
                    target_pos.z = nm::view::WrestlerView(his_record).body_z();
                    u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    nm::view::WrestlerView(hr3).wanted_facing() = nm::view::WrestlerView(hr3).travel_angle();
                    file = 0x3312;
                    if ((nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() & 0x80) == 0) {
                        u32 tr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                        file = 0x3310;
                        nm::view::WrestlerView(tr4).state_counter() = (u16)(nm::view::WrestlerView(tr4).state_counter() | 2u);
                    }
                }
            } else {
                target_pos.x = nm::view::WrestlerView(tr).body_x();
                target_pos.y = nm::view::WrestlerView(tr).body_y();
                target_pos.z = nm::view::WrestlerView(tr).body_z();
                s32 z = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).zone_index();
                switch (z) {
                case 0: target_pos.z = std::bit_cast<f32>(0x43AC8000u); break;
                case 1: target_pos.x = std::bit_cast<f32>(0x43AC8000u); break;
                case 2: target_pos.z = std::bit_cast<f32>(0xC3AC8000u); break;
                case 3: target_pos.x = std::bit_cast<f32>(0xC3AC8000u); break;
                default: break;
                }
                u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr4).wanted_facing() = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(hr4).zone_index() * 4));
                file = (((nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() & 0x80) != 0) ? 0x3272 : 0) | 0x3270;
            }
        }
        target_pos.y = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).body_y();
        // The man being grabbed: stay put or line up against the ropes.
    } else {
        s32 tgf = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags();
        if ((tgf & 0x20000) != 0) {
            do_slide = false;
            nm::view::WrestlerView(his_record).slide_x() = 0.0f;
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).dive_height_step() = 0.0f;
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_z() = 0.0f;
            u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(hr5).wanted_facing() = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(hr5).zone_index() * 4));
            file = 0x2E73;
            if ((nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags() & 0x04000000) != 0) {
                wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                kind = 6;
            } else {
                native::wh_snap_position_to_body((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
                file = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a), 1);
                wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                kind = 2;
            }
        } else if ((nm::view::WrestlerView(his_record).area_bits() & 0x3C0u) != 0) {
            if ((tgf & 0x04000000) == 0) {
                local_off.x = 0.0f;
                local_off.y = 0.0f;
                local_off.z = 125.0f;
                u32 tr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                const nm::Vec3f origin = native::math_read_vec3(tr5 + 0x120u);
                native::math_rotate_offset_xz_native(&origin, local_off, nm::view::WrestlerView(tr5).wanted_facing(), target_pos);
                target_pos.y = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).body_y();
                s32 nwf = native::math_add_angles(nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).wanted_facing(), static_cast<s32>(((s32)nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).state_counter() << 10) & 0x800));
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).wanted_facing() = nwf;
            } else {
                target_pos.x = nm::view::WrestlerView(his_record).body_x();
                target_pos.y = nm::view::WrestlerView(his_record).body_y();
                target_pos.z = nm::view::WrestlerView(his_record).body_z();
                u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr6).wanted_facing() = nm::view::WrestlerView(hr6).facing();
            }
            file = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).anim_file() + 1;
        } else {
            target_pos.x = nm::view::WrestlerView(his_record).body_x();
            target_pos.y = nm::view::WrestlerView(his_record).body_y();
            target_pos.z = nm::view::WrestlerView(his_record).body_z();
            s32 z = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).zone_index();
            switch (z) {
            case 0: target_pos.z = std::bit_cast<f32>(0x433E0000u); break;
            case 1: target_pos.x = std::bit_cast<f32>(0x433E0000u); break;
            case 2: target_pos.z = std::bit_cast<f32>(0xC33E0000u); break;
            case 3: target_pos.x = std::bit_cast<f32>(0xC33E0000u); break;
            default: break;
            }
            u32 tr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            if ((nm::view::WrestlerView(tr6).grab_flags() & 0x80) != 0) {
                file = 0x3273;
                u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(hr7).state_counter() = (u16)(nm::view::WrestlerView(hr7).state_counter() | 1u);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).wanted_facing() = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).zone_index() * 4));
            } else {
                file = 0x3271;
                s32 nwf = native::math_add_angles(*P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(tr6).zone_index() * 4)), 0x800);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).wanted_facing() = nwf;
            }
        }
    }

    // Slide into place over six frames, turning to the wanted facing as he goes.
    if (do_slide) {
        u32 hr8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        const nm::Vec3f from = native::math_read_vec3(hr8 + 0x120u);
        native::awa_set_slide_vector_vec(P<void>(hr8), from, target_pos, 6);
        wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        kind = 3;
    }

    native::ama_start_animation((s32)wrestler, file, kind);
    u32 hr9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 adiff = native::math_angle_difference(nm::view::WrestlerView(hr9).wanted_facing(), nm::view::WrestlerView(hr9).facing());
    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_turn() = adiff / 6;
    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).flight_frames() = 0;
}

// func_800E8A70 (wrestler_state_76_guarding)
// State 76: guarding. Raises the guard, holds it while R is held (at least a few frames),
// then lowers it. Phases 3-4 play the guard being knocked aside; phases 5-7 are the same
// guard performed while standing on a ladder.
void gwm_wrestler_state_76_guarding(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_lt_5 = (phase < 5) ? 1 : 0;
    // On the ground the guard flag stays up and he keeps clear of walls and bodies.
    if (phase_lt_5 != 0) {
        s32 nf8a = nm::view::WrestlerView(his_record).flags_8a() | 0x100;
        nm::view::WrestlerView(his_record).flags_8a() = (u16)nf8a;
        native::wh_find_touching_wrestler((s32)his_record, 0x40800000);
        native::eng_push_out_of_walls((s32)his_record, 0x3F800000, 0, 2);
    } else if (native::maf_attach_to_ladder((s32)his_record) != 0) {
        return;
    }

    s32 phase2 = nm::view::WrestlerView(his_record).phase();
    s32 p4 = phase2 * 4;
    if ((u32)phase2 >= 8u) {
        return;
    }

    auto finish_guard = [&](s32 anim_file, s32 anim_mode) {
        native::ama_start_animation((s32)his_record, (u32)anim_file, anim_mode);
        s32 p = nm::view::WrestlerView(his_record).phase();
        nm::view::WrestlerView(his_record).slide_steps() = 0x64u;
        s32 np = p + 1;
        nm::view::WrestlerView(his_record).phase() = np;
    };

    switch (phase2) {
    // Phases 0-2: raise, hold while R is down, lower.
    case 0: {
        s32 mv = native::cfg_pick_movement_file((s32)step, 2, 0);
        native::ama_start_animation((s32)his_record, mv, 3);
        s32 p = nm::view::WrestlerView(his_record).phase();
        nm::view::WrestlerView(his_record).slide_steps() = 0u;
        s32 np = p + 1;
        nm::view::WrestlerView(his_record).phase() = np;
        break;
    }
    case 1: {
        s32 tang = nm::view::WrestlerView(his_record).travel_angle();
        native::pmc_turn_toward((s32)his_record, tang, 0x155, 0x200);
        s32 ss = (s32)static_cast<u16>(nm::view::WrestlerView(his_record).slide_steps()) + 1;
        nm::view::WrestlerView(his_record).slide_steps() = (u16)ss;
        s32 ss16 = (s32)(s16)ss;
        s32 lt100 = (ss16 < 0x64) ? 1 : 0;
        if (ss16 < 5) {
            break;
        }
        if (lt100 == 0) {
            nm::view::WrestlerView(his_record).slide_steps() = 0x64u;
        }
        s32 b4 = nm::view::StepContextView(step).controls_held() & 0x10;
        if (b4 == 0 || native::pmc_match_play_on_hold() != 0) {
            s32 mv = native::cfg_pick_movement_file((s32)step, 1, 0);
            finish_guard(mv, 3);
        }
        break;
    }
    case 2: {
        s32 tang = nm::view::WrestlerView(his_record).travel_angle();
        native::pmc_turn_toward((s32)his_record, tang, 0x155, 0x200);
        s32 ss = (s32)static_cast<u16>(nm::view::WrestlerView(his_record).slide_steps()) + 1;
        nm::view::WrestlerView(his_record).slide_steps() = (u16)ss;
        s32 lt = ((s32)(s16)ss < 0x6A) ? 1 : 0;
        if (lt == 0) {
            native::wh_change_state((s32)his_record, 1);
        }
        break;
    }
    // Phases 3-4: guard broken.
    case 3: {
        s32 nf8a = nm::view::WrestlerView(his_record).flags_8a() & 0xFEFF;
        nm::view::WrestlerView(his_record).flags_8a() = (u16)nf8a;
        native::ama_start_animation((s32)his_record, 0x2F49, 3);
        s32 np = nm::view::WrestlerView(his_record).phase() + 1;
        nm::view::WrestlerView(his_record).phase() = np;
        break;
    }
    case 4: {
        s32 nf8a = nm::view::WrestlerView(his_record).flags_8a() & 0xFEFF;
        nm::view::WrestlerView(his_record).flags_8a() = (u16)nf8a;
        native::maf_on_animation_ending((s32)step, 0x47);
        break;
    }
    // Phases 5-7: guarding on a ladder; also ends if the ladder starts to fall.
    case 5: {
        native::ama_start_animation((s32)his_record, 0x32BE, 6);
        s32 p = nm::view::WrestlerView(his_record).phase();
        nm::view::WrestlerView(his_record).slide_steps() = 0u;
        s32 np = p + 1;
        nm::view::WrestlerView(his_record).phase() = np;
        break;
    }
    case 6: {
        s32 ss = (s32)static_cast<u16>(nm::view::WrestlerView(his_record).slide_steps()) + 1;
        nm::view::WrestlerView(his_record).slide_steps() = (u16)ss;
        s32 ss16 = (s32)(s16)ss;
        s32 lt100 = (ss16 < 0x64) ? 1 : 0;
        if (ss16 < 5) {
            break;
        }
        if (lt100 == 0) {
            nm::view::WrestlerView(his_record).slide_steps() = 0x64u;
        }
        s32 b4 = nm::view::StepContextView(step).controls_held() & 0x10;
        bool stop = (b4 == 0);
        if (!stop && native::pmc_match_play_on_hold() != 0) {
            stop = true;
        }
        if (!stop) {
            s32 lad = nm::view::WrestlerView(his_record).ladder();
            s32 loff = lad * 0xB4;
            s32 f14 = (s32)nm::view::MatchObjectView(nm::addr::match_objects + (u32)loff).flags() & 0x4000;
            if (f14 != 0) {
                stop = true;
            }
        }
        if (stop) {
            finish_guard(0x32BD, 6);
        }
        break;
    }
    case 7: {
        s32 ss = (s32)static_cast<u16>(nm::view::WrestlerView(his_record).slide_steps()) + 1;
        nm::view::WrestlerView(his_record).slide_steps() = (u16)ss;
        s32 lt = ((s32)(s16)ss < 0x6A) ? 1 : 0;
        if (lt == 0) {
            native::wh_change_state((s32)his_record, 0xB1);
        }
        break;
    }
    }
}

// func_801086AC (ai_plan_89_rope_run_at_rising_target)
// CPU plan 89: bounce off the ropes to hit a target who is down or getting up. Step 0
// checks the run lines up and how long it takes, step 1 waits so the hit lands as he
// rises, step 2 starts the run toward the ropes, step 3 presses A during the run.
static s32 gwm_ai_rope_run_lines_up_native(s32& out_side, s32& out_steps) {
    f32 step_len = native::caa_walk_step_length(P<void>(nm::ref<s32>(nm::addr::ai_wrestler_now)), 8);
    f32 min_d = (f32)((f64)(step_len * 7.0f) + nm::f64_60_2());
    u32 dir = (u32)native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
    s32 half = (s32)((dir >> 31) + dir) >> 1;
    s32 side = half ^ 2;
    f32 d_rope = native::math_distance_to_rope_side(side, P<void>(nm::addr::ai_own_x));
    if (!(min_d < d_rope)) {
        return 0;
    }
    nm::Vec3f rope_point{0.0f, 0.0f, 0.0f};
    if (side == 0) {
        rope_point.x = nm::ai_own_x();
        rope_point.z = 230.0f;
    } else if (side == 1) {
        rope_point.x = 230.0f;
        rope_point.z = nm::ai_own_z();
    } else if (side == 2) {
        rope_point.x = nm::ai_own_x();
        rope_point.z = -230.0f;
    } else if (side == 3) {
        rope_point.x = -230.0f;
        rope_point.z = nm::ai_own_z();
    }
    rope_point.y = 0.0f;
    const nm::Vec3f ai_target = native::math_read_vec3(nm::addr::ai_target_x);
    s32 ang = native::math_angle_to_native(rope_point, ai_target);
    s32 sang = *P<s32>(nm::addr::side_angles_2 + (u32)(side * 4));
    if (native::math_iabs(native::math_angle_difference(ang, sang)) >= 0xE3) {
        return 0;
    }
    f32 dxz = native::math_distance_xz_native(rope_point, ai_target);
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    f32 lv68 = *P<f32>(static_cast<u32>(nm::view::AiRecordView(rec).level_values()) + 0x68);
    if (!((f64)dxz < ((f64)lv68 + nm::f64_50_7()))) {
        return 0;
    }
    out_side = side;
    out_steps = LIFT_TRUNC_W_D(((f64)d_rope - nm::f64_60_3()) / (f64)step_len);
    return 1;
}

void gwm_ai_plan_89_rope_run_at_rising_target(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    s32 ps_lt_2 = (plan_step < 2) ? 1 : 0;

    // Step 0: find the rope side and run length; skip the plan if the timing cannot work.
    if (plan_step == 0) {
        s32 side = 0;
        s32 steps = 0;
        s32 lines_up = gwm_ai_rope_run_lines_up_native(side, steps) << 24;
        if (lines_up == 0) {
            native::ai_set_plan(0);
            return;
        }
        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
        u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)(side * 2));
        s32 tsit = nm::view::AiRecordView(ar3).target_situation();
        nm::view::AiRecordView(ar3).built_buttons() = stick;
        nm::view::AiRecordView(ar3).plan_step_count() = steps;
        if (tsit == 0x10) {
            s32 tdt = nm::view::AiRecordView(ar3).target_down_time();
            if (steps < tdt) {
                nm::view::AiRecordView(ar3).plan_step() = 2;
            } else {
                native::ai_set_plan(0);
            }
        } else {
            if (tsit == 0x13) {
                s32 left = nm::view::WrestlerView(nm::ai_target_now()).anim_frames_left();
                nm::view::AiRecordView(ar3).plan_step() = (steps < left) ? 1 : 2;
            } else {
                native::ai_set_plan(0);
            }
        }
        return;
    }

    // Step 1: wait (staying lined up within 50 units) until the timing is right.
    if (plan_step == 1) {
        s32 tsit = nm::view::AiRecordView(ai_record).target_situation();
        if (tsit == 0x10) {
            nm::view::AiRecordView(ai_record).plan_step() = 2;
            return;
        }
        if (tsit != 0x13) {
            native::ai_set_plan(0);
            return;
        }
        u16 bb = nm::view::AiRecordView(ai_record).built_buttons();
        f32 f0, f12;
        if (bb == 0x400u || bb == 0x800u) {
            f0 = nm::ai_own_x();
            f12 = nm::ai_target_x();
        } else {
            if (bb == 0x200u) {
            } else if ((s32)bb < 0x201) {
            } else {
            }
            f0 = nm::ai_own_z();
            f12 = nm::ai_target_z();
        }
        f32 diff = f0 - f12;
        f32 mag = native::misc_abs_float(diff);
        if (nm::f64_50_11() < (f64)mag) {
            native::ai_set_plan(0);
            return;
        }
        u32 w = nm::ref<u32>(nm::addr::ai_target_now);
        u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 left = nm::view::WrestlerView(w).anim_frames_left();
        s32 lt = (nm::view::AiRecordView(ar2).plan_step_count() < left) ? 1 : 0;
        if (lt == 0) {
            s32 nps = nm::view::AiRecordView(ar2).plan_step() + 1;
            nm::view::AiRecordView(ar2).plan_step() = nps;
        }
        return;
    }

    // Step 2: run at the ropes (direction + C-Down).
    if (plan_step == 2) {
        s32 tsit = nm::view::AiRecordView(ai_record).target_situation();
        if (tsit != 0x10) {
            if (tsit != 0x13) {
                native::ai_set_plan(0);
                return;
            }
        }
        s32 nh = nm::view::AiRecordView(ai_record).built_buttons() | 4;
        s32 nps = nm::view::AiRecordView(ai_record).plan_step() + 1;
        nm::view::AiRecordView(ai_record).buttons_held() = (s16)nh;
        nm::view::AiRecordView(ai_record).plan_step() = nps;
        return;
    }

    // Step 3: press A while running.
    if (plan_step == 3) {
        s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
        s32 own_lt_5 = (own_sit < 5) ? 1 : 0;
        if (own_sit == 4) {
            native::ai_set_plan(0x77);
        } else if (own_lt_5 == 0) {
            if (own_sit != 0x1A) {
                native::ai_set_plan(0);
            }
        } else {
            if (own_sit != 2) {
                native::ai_set_plan(0);
                return;
            }
            nm::view::AiRecordView(ai_record).buttons_pressed() = (s16)0x8000;
        }
        return;
    }

    if (plan_step >= 2) {
    }
}

// func_8011BBD0 (part_option_entry)
// Editor: fetches selectable option number `arg2` for a body part from the part's text
// file. Skips to option group `n`, then counts only entries allowed by the mask `arg3` and
// not excluded (ids listed in `arg6`, or extras already used by other attire choices).
// Writes the entry's id, extra byte and name to `arg4`; an error label if none is found.
P<void> gwm_part_option_entry(s32 part, s32 n, s32 arg2, s32 arg3, P<void> arg4, s32 arg5, P<s16> arg6) {
    // [CAW-EXT] Imported-game filter mode: return the selected game's parts directly from index 0.
    if (native::caw_game_picker_imported_only()) {
        if (native::caw_list_past_end(part, n, 0, arg2, arg4.a)) return arg4;
        nm::view::BytePairView(arg4).b0() = 0u;
        const s32 err_len = native::str_length(P<s8>(nm::addr::rom_label_error));
        native::mem_copy_memory(static_cast<s32>(nm::addr::rom_label_error), static_cast<s32>(arg4.a + 1u), err_len + 1);
        return arg4;
    }
    // [CAW-EXT P1] how many of this list's entries are the game's own (the call below ends in P3, which notes it)
    if (native::caw_list_wants_count()) {
        native::CawCounting counting;
        gwm_part_option_entry(part, n, 0x7FFF, arg3, arg4, arg5, arg6);
    }
    s32 remaining = arg2;
    s32 file = *P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2));
    u32 p = (u32)native::qcs_load_page_text_file(file) + 0xAu;
    s32 filter_count = (arg6 != P<s16>(0)) ? arg5 : 0;

    // Skip the groups before the wanted one.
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

    bool found = false;
    u32 src = nm::addr::rom_label_error;
    u32 dst = arg4.a + 1u;
    s32 len = 0;

    // Walk the group's entries until the wanted allowed entry is reached.
    for (u32 j = 0; j < entry_count; ++j) {
        u8 id_byte = *P<u8>(entry_ptr);
        u32 name_ptr = entry_ptr + 1u;
        u32 scan = name_ptr;
        while (*P<u8>(scan) != 0u) {
            scan += 1u;
        }
        u8 mask_byte = nm::view::PartColourPairView(scan).col_a();
        u8 extra_byte = nm::view::PartColourPairView(scan).col_b();
        entry_ptr = scan + 3u;

        if ((arg3 & (s32)mask_byte) != 0) {
            s32 excluded = 0;
            if (arg6 != P<s16>(0)) {
                for (s32 k = 0; k < filter_count; ++k) {
                    if (*P<s16>(arg6 + (k * 2)) == (s32)id_byte) {
                        excluded = 1;
                        break;
                    }
                }
                if (excluded == 0) {
                    u32 list1 = nm::ref<u32>(nm::addr::part_edit_upper_body_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list1 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
                if (excluded == 0) {
                    u32 list2 = nm::ref<u32>(nm::addr::part_edit_ring_attire_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list2 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
                if (excluded == 0) {
                    u32 list3 = nm::ref<u32>(nm::addr::part_edit_entrance_attire_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list3 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
            }
            if ((excluded & 0xFF) == 0) {
                remaining -= 1;
                if (remaining < 0) {
                    nm::view::BytePairView(arg4).b0() = id_byte;
                    nm::view::BytePairView(arg4).b1() = extra_byte;
                    native::caw_list_stock_entry(part, n, id_byte);            // [CAW-EXT P2]
                    len = native::str_length(P<s8>(name_ptr));
                    src = name_ptr;
                    dst = arg4.a + 2u;
                    found = true;
                    break;
                }
            }
        }
    }

    // Out of range: return the error label.
    if (!found) {
        // [CAW-EXT P3] past the game's own entries: `remaining` is how far past, `arg2 - remaining` how many there are
        if (native::caw_list_past_end(part, n, arg2 - remaining, remaining, arg4.a)) return arg4;
        nm::view::BytePairView(arg4).b0() = 0u;
        len = native::str_length(P<s8>(nm::addr::rom_label_error));
        src = nm::addr::rom_label_error;
        dst = arg4.a + 1u;
    }

    native::mem_copy_memory((s32)src, (s32)dst, len + 1);
    return arg4;
}

// func_800F4BAC (ai_try_switch_target)
// Decides whether the CPU should change its target this frame, and if so presses C-Right.
// The rules depend on the match type: tag partners and run-ins, eliminated men, someone
// caught in a hold, and (in multi-man matches) a nearby third wrestler. Returns 1 if it
// asked for a switch.
s32 gwm_ai_try_switch_target(void) {
    s32 wrestler_count = nm_slot_count();
    s32 match_flags = nm::match_flags();

    // Tag matches.
    if ((match_flags & 0x1000) != 0) {
        u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(own).control_flags() & 0x10u) != 0 &&
            (nm::view::WrestlerView(tgt).control_flags() & 0x10u) == 0 &&
            (nm::view::WrestlerView(tgt).area_bits() & 1u) == 0) {
            native::ai_press_c_right_when_free();
            return 1;
        }
        own = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(own).control_flags() & 1u) != 0) {
            s32 opp_slot = (s32)(s16)(static_cast<u16>(nm::view::WrestlerView(own).slot()) ^ 1u);
            u32 opp = (u32)nm::first_wrestler() + (u32)(opp_slot * 0x358);
            if (static_cast<s16>(nm::view::WrestlerView(opp).superstar()) != -1 &&
                (nm::view::WrestlerView(opp).control_flags() & 2u) != 0 &&
                (nm::view::WrestlerView(opp).run_in_bits() & 2u) != 0 &&
                nm::view::WrestlerView(own).target_slot() != opp_slot &&
                (nm::view::WrestlerView(own).tag_bits() & 0xC0u) == 0) {
                native::ai_press_c_right_when_free();
                return 1;
            }
        }
        if ((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 2u) != 0 &&
            (nm::view::WrestlerView(nm::ai_target_now()).control_flags() & 0x10u) == 0) {
            s32 tsit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
            if (tsit == 0xF || tsit == 0x10 || tsit == 0x13) {
                native::ai_press_c_right_when_free();
                return 1;
            }
        }
        return 0;
    }

    if ((match_flags & 0x20000) != 0) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(tgt).control_flags() & 2u) != 0 && (nm::view::WrestlerView(tgt).run_in_bits() & 2u) == 0) {
            native::ai_press_c_right_when_free();
            return 1;
        }
    }

    // He is out of the match himself: look for anyone else out or nearby.
    // Exception: a Rumble frustrated revenge fighter stays locked on their eliminator and fights normally.
    u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
    const s32 own_slot = static_cast<s32>(nm::view::WrestlerView(own).slot());
    if ((nm::view::WrestlerView(own).match_flags() & 1u) != 0) {
        if (native::logic_rr_revenge_may_enter(own_slot) != 0) {
            const s32 rev_tgt = native::logic_rr_revenge_target(own_slot);
            if (rev_tgt >= 0 && nm::view::WrestlerView(own).target_slot() == rev_tgt) {
                return 0;
            }
        } else {
            u32 base = (u32)nm::first_wrestler();
            f64 lim = nm::f64_160_10();
            for (s32 i = 0; i < wrestler_count; ++i) {
                u32 w = base + (u32)(i * 0x358);
                if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1) {
                    s16 slot = nm::view::WrestlerView(w).slot();
                    if (slot != nm::view::WrestlerView(nm::ai_wrestler_now()).slot() &&
                        slot != nm::view::WrestlerView(nm::ai_target_now()).slot()) {
                        if ((nm::view::WrestlerView(w).match_flags() & 1u) != 0 ||
                            (f64)native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(w + 0x120u)) < lim) {
                            native::ai_press_c_right_when_free();
                            return 1;
                        }
                    }
                }
            }
            return 0;
        }
    }

    const s32 tgt_now_slot = static_cast<s32>(nm::view::WrestlerView(nm::ai_target_now()).slot());
    if ((nm::view::WrestlerView(nm::ai_target_now()).match_flags() & 1u) != 0 &&
        native::logic_rr_revenge_fighting(tgt_now_slot) == 0 &&
        ((nm::view::WrestlerView(own).area_bits() & 4u) == 0 ||
         nm::f64_160_11() < (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68())) {
        native::ai_press_c_right_when_free();
        return 1;
    }

    // Another pair is locked in a hold (states 128 / 130): go for them.
    u32 base = (u32)nm::first_wrestler();
    u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    u32 w5 = nm::ref<u32>(nm::addr::ai_target_now);
    u32 w6 = nm::ref<u32>(nm::addr::ai_partner_now);
    for (s32 j = 0; j < wrestler_count; ++j) {
        u32 w = base + (u32)(j * 0x358);
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) == -1) {
            continue;
        }
        s32 st = nm::view::WrestlerView(w).state();
        if (st == 0x80 || st == 0x82) {
            s16 slot = nm::view::WrestlerView(w).slot();
            if (slot != nm::view::WrestlerView(w4).slot() &&
                slot != nm::view::WrestlerView(w5).slot() &&
                slot != nm::view::WrestlerView(w6).slot()) {
                native::ai_press_c_right_when_free();
                return 1;
            }
            return 0;
        }
    }

    // Multi-man matches: prefer men still in the match and in the ring.
    if ((nm::match_flags() & 0xC000) != 0) {
        if (native::ai_self_in_with_two_out() != 0 &&
            (nm::view::WrestlerView(nm::ai_target_now()).match_flags() & 1u) == 0) {
            return 0;
        }
        if ((nm::match_flags() & 0x4000) != 0) {
            u32 tgt3 = nm::ref<u32>(nm::addr::ai_target_now);
            if (nm::view::WrestlerView(tgt3).state() == 0xA3 || (nm::view::WrestlerView(tgt3).run_in_bits() & 1u) != 0) {
                native::ai_press_c_right_when_free();
                return 1;
            }
        }
        u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
        if ((nm::view::AiRecordView(ar).ai_flags() & 0x40u) != 0) {
            if ((nm::view::AiRecordView(ar).place_bits() & 2u) != 0) {
                return 0;
            }
            if ((nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 4u) != 0) {
                native::ai_press_c_right_when_free();
                return 1;
            }
        }
    }

    // Chance to turn on a third man who is close, especially one behind or targeting him.
    if ((nm::match_flags() & 0x8C000) != 0) {
        u32 chance = 0;
        u32 w3 = (u32)nm::first_wrestler();
        for (s32 k = 0; k < wrestler_count; ++k, w3 += 0x358u) {
            if (static_cast<s16>(nm::view::WrestlerView(w3).superstar()) != -1) {
                s16 slot3 = nm::view::WrestlerView(w3).slot();
                if (slot3 != nm::view::WrestlerView(nm::ai_wrestler_now()).slot() &&
                    slot3 != nm::view::WrestlerView(nm::ai_target_now()).slot() &&
                    (nm::view::WrestlerView(w3).control_flags() & 4u) == 0 &&
                    (nm::view::WrestlerView(w3).flags_80() & 0xC0u) == 0) {
                    if (nm::view::WrestlerView(w3).state() != 0xA3 && (nm::view::WrestlerView(w3).run_in_bits() & 1u) == 0) {
                        if ((f64)native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(w3 + 0x120u)) < nm::f64_160_12()) {
                            if (native::misc_not_behind_him((s32)nm::ref<u32>(nm::addr::ai_wrestler_now), (s32)w3) == 0) {
                                chance = 0x3E8u;
                            } else {
                                chance = (nm::view::WrestlerView(w3).target_slot() == (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) ? 0x320u : 0x190u;
                            }
                            s32 tsit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
                            if (tsit == 0xF || tsit == 0x10 || tsit == 0x13) {
                                chance = (u32)(((s32)chance + (s32)(chance >> 31)) >> 1);
                            }
                        }
                    }
                    if ((f64)native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(w3 + 0x120u)) < nm::f64_200_3() &&
                        (nm::view::AiRecordView(nm::ai_record_now()).ai_flags() & 0x40u) != 0 &&
                        (nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 1u) != 0 &&
                        (nm::view::WrestlerView(w3).area_bits() & 2u) != 0) {
                        chance = 0x3E8u;
                        break;
                    }
                }
            }
            if (chance != 0u) {
                break;
            }
        }
        if (nm::f64_160_13() < (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68() &&
            native::core_chance_in_1000((s32)chance) != 0) {
            native::ai_press_c_right_when_free();
            return 1;
        }
    }
    return 0;
}

// func_8013EB58 (try_l_button_action)
// Handles the L button for a free-standing wrestler by picking the action that fits the
// situation: a weapon action when armed, a counter against a runner, an action on a man
// who is down, sitting or in the corner when close enough, or the default L action for
// the area he is in. Returns 1 if it changed his state.
s32 gwm_try_l_button_action(P<void> step) {
    u16 held = nm::view::StepContextView(step).controls_held();
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 target_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    if ((held & 0x20u) == 0) {
        return 0;
    }

    // Armed: weapon action.
    s32 hf0 = nm::view::WrestlerView(his_record).held_flags() & 1;
    if (hf0 != 0) {
        native::wh_change_state((s32)his_record, 0x8B);
        return 1;
    }

    // Able wrestlers can answer a runner coming straight at them.
    u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).match_info()).a);
    if ((nm::view::MatchInfoView(mi).ability_bits() & 0x700000) != 0) {
        u16 ab = nm::view::WrestlerView(his_record).area_bits();
        u16 tab = nm::view::WrestlerView(target_record).area_bits();
        if ((ab & tab & 1u) != 0 && (nm::view::WrestlerView(target_record).flags_80() & 0x20u) != 0) {
            s32 trf5 = nm::view::WrestlerView(target_record).run_flags() & 0x20;
            if (trf5 != 0) {
                s32 adiff = native::math_angle_difference(nm::view::WrestlerView(target_record).facing(), nm::view::WrestlerView(his_record).travel_angle());
                s32 mag = native::math_iabs(adiff) - 0x71;
                s32 lt = ((u32)mag < 0x71Fu) ? 1 : 0;
                if (lt == 0) {
                    native::wh_change_state((s32)his_record, 0x1D);
                    return 1;
                }
            }
        }
    }

    // Close-range actions on the target, by the target's state and posture.
    const bool hiac_blocked = native::hiac_is_active() && !native::hiac_same_plane(
        static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(his_record).slot())),
        static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(target_record).slot())));
    if (!hiac_blocked && nm::view::WrestlerView(target_record).state() == 0x32) {
        u16 ab = nm::view::WrestlerView(his_record).area_bits();
        u16 tab = nm::view::WrestlerView(target_record).area_bits();
        s32 shared = (ab & tab) & 0x3C5;
        if (shared != 0 && (f64)nm::view::WrestlerView(his_record).target_distance() < nm::f64_85()) {
            native::awa_set_pair_states((s32)his_record, 0x97, (s32)target_record, 0x98);
            return 1;
        }
    }

    if (!hiac_blocked && (nm::view::WrestlerView(his_record).control_flags() & 3u) == 0) {
        if ((nm::view::WrestlerView(his_record).area_bits() & nm::view::WrestlerView(target_record).area_bits() & 0x3C5u) != 0) {
            u16 tf80 = nm::view::WrestlerView(target_record).flags_80();
            if ((tf80 & 8u) != 0) {
                s32 b0 = tf80 & 1;
                if (b0 == 0 && native::agm_within_reach((s32)his_record, (s32)target_record, 100.0f, 0, 0) != 0) {
                    s32 nf8a = nm::view::WrestlerView(his_record).flags_8a() & 0xFFF7;
                    nm::view::WrestlerView(his_record).flags_8a() = (u16)nf8a;
                    native::awa_set_pair_states((s32)his_record, 0x42, (s32)target_record, 0x43);
                    return 1;
                }
            }
        }
    }

    u16 ab4 = nm::view::WrestlerView(his_record).area_bits();
    u16 tab4 = nm::view::WrestlerView(target_record).area_bits();
    if (!hiac_blocked && (ab4 & tab4 & 1u) != 0) {
        u8 tp = nm::view::WrestlerView(target_record).posture();
        if ((tp & 1u) != 0) {
            s32 tp1 = tp & 2;
            if (tp1 == 0 && (f64)nm::view::WrestlerView(his_record).target_distance() < nm::f64_120_10()) {
                native::awa_set_pair_states((s32)his_record, 0x3C, (s32)target_record, 0x3D);
                return 1;
            }
        }
        s32 tp3 = nm::view::WrestlerView(target_record).posture() & 8;
        if (tp3 != 0 && (f64)nm::view::WrestlerView(his_record).target_distance() < nm::f64_120_11()) {
            native::awa_set_pair_states((s32)his_record, 0x40, (s32)target_record, 0x41);
            return 1;
        }
    }

    // Nothing specific: default action in the ring/ringside areas, or on the apron.
    if ((nm::view::WrestlerView(his_record).area_bits() & 0x3C5u) != 0) {
        s32 cf0 = nm::view::WrestlerView(his_record).control_flags() & 1;
        if (cf0 == 0) {
            native::wh_change_state((s32)his_record, 0x6B);
            return 1;
        }
    }

    s32 ab1 = nm::view::WrestlerView(his_record).area_bits() & 2;
    if (ab1 != 0) {
        native::wh_change_state((s32)his_record, 9);
        return 1;
    } else {
        return 0;
    }
}

// func_800FBF54 (ai_choose_away_from_ring)
// General CPU plan chooser used away from the ring centre. Tries the special choosers and
// a tag, reacts to being at the ropes, hands over to the up-top and corner choosers,
// considers joining or leaving an ally's grapple, and finally chooses by distance and by
// the target's situation.
void gwm_ai_choose_away_from_ring(void) {
    s32 wrestler_count = nm_slot_count();
    if (native::ai_try_special_choosers() != 0) {
        return;
    }
    if (native::glc_ai_should_tag_partner(P<void>(nm::ref<s32>(nm::addr::ai_wrestler_now))) != 0) {
        native::ai_set_plan(0x3D);
        return;
    }

    // At the ropes: maybe a running move, or leave the ring.
    u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
    if ((nm::view::AiRecordView(ar4).place_bits() & 2u) != 0) {
        if ((nm::view::AiRecordView(ar4).ai_flags() & 0x40u) != 0 && nm::f64_170_19() < (f64)nm::view::AiRecordView(ar4).estimate_of_68()) {
            native::ai_set_plan(0xA);
            return;
        }
        if ((nm::match_rules() & 0x400) == 0 && native::core_chance_in_1000(0xC8) != 0) {
            if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_off_ring_leave_chances + (u32)(nm::ai_personality() * 2))) != 0 &&
                (native::chs_was_recent_plan(0x21, 0xA) << 24) == 0 &&
                (native::chs_was_recent_plan(0x22, 0xA) << 24) == 0) {
                native::ai_set_plan(0x24);
                return;
            }
            if (nm::f64_170_20() < (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68()) {
                native::ai_set_plan(0xA);
                return;
            }
        }
    }

    // Target up top, in a corner, or otherwise in a special spot: use those choosers.
    u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tsit = nm::view::AiRecordView(ar5).target_situation();
    if ((u32)(tsit - 0x19) < 2u) {
        native::glc_ai_react_to_target_up_top();
        return;
    }
    if (tsit == 0x14 || tsit == 0x1E) {
        native::gwm_ai_choose_at_target_in_corner();
        return;
    }
    if (tsit == 0x26 && native::ai_try_corner_plan() != 0) {
        return;
    }

    u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(ar).target_situation() == 0x28) {
        f64 est = (f64)nm::view::AiRecordView(ar).estimate_of_68();
        if (nm::f64_170_21() < est) {
            native::gcf_ai_choose_running_attack_plan(1);
            return;
        }
        if (est < nm::f64_130_19()) {
            if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_off_ring_combo_chances + (u32)(nm::ai_chance_index() * 2))) != 0) {
                native::ai_set_plan(9);
            } else {
                native::ai_set_plan(1);
            }
            return;
        }
        native::ai_set_plan(0x30);
        return;
    }

    if ((nm::view::AiRecordView(ar).place_bits() & 2u) != 0 && (nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0) {
        native::ai_set_plan(((nm::f64_130_20() < (f64)nm::view::AiRecordView(ar).estimate_of_68()) ? 0x30 : 2));
        return;
    }

    if (native::ai_defend_against_armed_target() != 0) {
        return;
    }

    // Someone already has a strong grapple on a target: join in or turn to their victim.
    s32 match_flags = nm::match_flags();
    if ((match_flags & 0x3000) != 0) {
        s32 ally_slot = 0;
        if ((match_flags & 0x1000) != 0) {
            ally_slot = (s32)(s16)(static_cast<u16>(nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) ^ 2u);
        }
        if ((match_flags & 0x2000) != 0) {
            ally_slot = nm::view::WrestlerView(nm::ai_partner_now()).slot();
        }
        u32 ally = (u32)nm::first_wrestler() + (u32)(ally_slot * 0x358);
        if (static_cast<s16>(nm::view::WrestlerView(ally).superstar()) != -1 &&
            (nm::view::WrestlerView(ally).area_bits() & 1u) != 0 &&
            nm::view::WrestlerView(ally).state() == 0x50 &&
            (nm::view::WrestlerView(ally).grab_flags() & 4) != 0) {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(ally).meter_flags() & nm::view::WrestlerView(w).meter_flags() & 4u) == 0) {
                if (nm::view::WrestlerView(w).target_slot() == nm::view::WrestlerView(ally).target_slot()) {
                    if ((f64)native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x) < nm::f64_160_25()) {
                        native::ai_set_plan(1);
                        return;
                    }
                } else if ((f64)native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(ally + 0x120u)) < nm::f64_160_26()) {
                    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
                    s32 ts2 = nm::view::AiRecordView(ar2).target_situation();
                    s32 sc = (ts2 == 0xF || ts2 == 0x10 || ts2 == 0x13)
                        ? nm::view::AiRecordView(ar2).skill_chance()
                        : (nm::view::AiRecordView(ar2).skill_chance() / 2);
                    if (native::core_chance_in_1000(sc) != 0) {
                        native::ai_press_c_right_when_free();
                        return;
                    }
                }
            }
        }
    } else {
        u32 base = (u32)nm::first_wrestler();
        f64 lim = nm::f64_160_27();
        for (s32 i = 0; i < wrestler_count; ++i) {
            u32 w = base + (u32)(i * 0x358);
            u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(w).meter_flags() & nm::view::WrestlerView(own).meter_flags() & 4u) == 0 &&
                static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 &&
                nm::view::WrestlerView(w).slot() != nm::view::WrestlerView(own).slot() &&
                (nm::view::WrestlerView(w).match_flags() & 1u) == 0 &&
                nm::view::WrestlerView(w).state() == 0x50 &&
                (nm::view::WrestlerView(w).grab_flags() & 4) != 0) {
                s32 ts = nm::view::WrestlerView(w).target_slot();
                if (ts == nm::view::WrestlerView(own).target_slot()) {
                    if ((nm::view::WrestlerView(own).area_bits() & nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 0x7FFu) != 0 &&
                        (f64)native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x) < lim) {
                        native::ai_set_plan(1);
                        return;
                    }
                } else {
                    s32 toff = ts * 0x358;
                    if ((f64)native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)((u32)nm::first_wrestler() + (u32)toff + 0x120u)) < lim &&
                        (nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & nm::view::WrestlerView((u32)nm::first_wrestler() + (u32)toff).area_bits() & 0x7FFu) != 0) {
                        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
                        s32 ts3 = nm::view::AiRecordView(ar3).target_situation();
                        s32 sc = (ts3 == 0xF || ts3 == 0x10 || ts3 == 0x13)
                            ? nm::view::AiRecordView(ar3).skill_chance()
                            : (nm::view::AiRecordView(ar3).skill_chance() / 2);
                        if (native::core_chance_in_1000(sc) != 0) {
                            native::ai_press_c_right_when_free();
                            return;
                        }
                    }
                }
            }
        }
    }

    // Default: by distance, by the target's special state, or by his situation.
    if (native::ama_ai_choose_from_distance() == 0 &&
        ((nm::view::WrestlerView(nm::ai_target_now()).meter_flags() & 4u) == 0 ||
         native::sls_ai_react_to_target_special() == 0)) {
        native::gwm_ai_choose_by_target_situation();
    }
}

// func_800E873C (wrestler_state_53_staggering_back)
// State 53: staggering backwards after a hit. Takes the damage and picks the stagger
// animation; while reeling he can try a reversal, and what he backs into decides what
// happens next: the ropes, a corner, a cage wall, or simply recovering.
void gwm_wrestler_state_53_staggering_back(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();

    // Phase 0: damage, impact sound for wall hits, and the stagger animation.
    if (phase == 0) {
        s32 hf19 = nm::view::WrestlerView(his_record).hit_flags() & 0x80000;
        native::crowd_running_hit_mark(
            static_cast<s32>(nm::view::WrestlerView(his_record).slot()),
            static_cast<u32>(P<void>(nm::view::StepContextView(step).other_record_2()).a));
        if (hf19 == 0) {
            native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a), (s32)his_record);
        }
        s32 hf2 = nm::view::WrestlerView(his_record).hit_flags();
        s32 hf5 = hf2 & 0x20;
        s32 base = 0x2F1C;
        if (hf5 == 0) {
            if ((hf2 & 0x08000000) != 0) {
                base = 0x3243;
                const u32 nw_hit = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).nearest_wall()).a);
                s32 snd = native::brc_hit_sound_for_record(P<void>(static_cast<s32>(nw_hit)));
                s32 slot = nm::view::WrestlerView(his_record).slot();
                native::gce_play_wrestler_sound(slot, (s32)(s16)snd);
                if (nw_hit != 0u && native::hiac_is_active()) {
                    native::hiac_on_wall_impact(nw_hit, slot, 0.90f);
                }
            } else if ((hf2 & 0x01300000) != 0) {
                base = 0x30FD;
            } else {
                s32 hf22 = hf2 & 0x400000;
                base = (hf22 != 0) ? 0x30FF : 0x3101;
            }
        }
        s32 hf3 = nm::view::WrestlerView(his_record).hit_flags();
        native::ama_start_animation((s32)his_record, base + (s32)(((u32)hf3 >> 25) & 1u), 3);
        s32 np = nm::view::WrestlerView(his_record).phase() + 1;
        nm::view::WrestlerView(his_record).phase() = np;
        return;
    }

    if (phase != 1) {
        return;
    }

    // Phase 1: reversal input, then see whether he has backed into something.
    u16 held = nm::view::StepContextView(step).controls_held();
    u16 pressed = nm::view::StepContextView(step).controls_pressed();
    native::gwm_track_reversal_buttons((s32)his_record, (s32)held, (s32)pressed, 1);
    native::wh_find_touching_wrestler((s32)his_record, 0x40800000);
    s32 rf17 = nm::view::WrestlerView(his_record).reversal_flags() & 0x20000;
    if (rf17 != 0) {
        native::maf_on_animation_ending((s32)step, 0x200);
        return;
    }

    s32 push_lo = native::eng_push_out_of_walls((s32)his_record, 0x40000000, 0, 0x4082) & 0xFFFF;
    if ((nm::view::WrestlerView(his_record).area_bits() & 4u) != 0 && native::hiac_is_active()) {
        // Hell in a Cell: ANY strong strike or running strike against a wall-groggy opponent at the
        // commentary-side corner panel or ramp-side Cell door blasts them straight through onto the outside floor!
        const s32 af = nm::view::WrestlerView(his_record).anim_frame();
        const s32 vslot = static_cast<s32>(nm::view::WrestlerView(his_record).slot());
        const u32 atk_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).other_record_2()).a);
        u32 hiac_wall = 0u;
        if (af < 0xB &&
            native::hiac_wall_groggy_active(vslot, &hiac_wall) && hiac_wall != 0u &&
            native::crowd_running_hit_recent(vslot, atk_rec)) {
            if (native::hiac_try_crash_through_wall(his_record, hiac_wall)) {
                return;
            }
        }
    }
    if ((nm::view::WrestlerView(his_record).area_bits() & 4u) != 0 && native::arena_crowd_brawl_active()) {
        // Native In-Crowd Fighting: ONLY a running strike against a wrestler slumped over one of the 4 rounded
        // barricade corners topples them over the barricade into the crowd!
        const s32 af = nm::view::WrestlerView(his_record).anim_frame();
        const s32 vslot = static_cast<s32>(nm::view::WrestlerView(his_record).slot());
        const u32 atk_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).other_record_2()).a);
        u32 bar_wall = 0u;
        if (af < 0xB &&
            native::crowd_groggy_active(vslot, &bar_wall) && bar_wall != 0u &&
            native::crowd_running_hit_recent(vslot, atk_rec)) {
            if (native::crowd_try_clothesline_over_barricade(his_record, bar_wall)) {
                return;
            }
        }
    }
    if (push_lo == 0) {
        native::maf_on_animation_ending((s32)step, 0x200);
        return;
    }

    const nm::Vec3f facing_vec = native::math_vector_from_angle_native(nm::view::WrestlerView(his_record).facing(), 1.0f);
    const u32 stag_wall = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).nearest_wall()).a);
    const nm::Vec3f wall_normal = native::math_read_vec3(stag_wall + 0x18u);
    f32 cos_b = native::math_vec3_cos_between_native(wall_normal, facing_vec);
    if (stag_wall != 0u && native::hiac_is_active() &&
        nm::view::WrestlerView(his_record).anim_frame() < 0xB && cos_b > 0.5f) {
        native::hiac_on_wall_impact(stag_wall, static_cast<s32>(nm::view::WrestlerView(his_record).slot()), 0.70f);
    }

    // In the ring, early in the stagger: rebound off the ropes, hang on them, or hit a corner.
    bool run_wall_check = true;
    if ((nm::view::WrestlerView(his_record).area_bits() & 1u) != 0) {
        s32 af = nm::view::WrestlerView(his_record).anim_frame();
        s32 af_lt_5 = (af < 5) ? 1 : 0;
        if (af < 0xB) {
            if (af_lt_5 == 0 &&
                native::core_chance_in_1000(0x320) != 0 &&
                nm::f64_0p93969262() < (f64)cos_b) {
                native::wh_change_state((s32)his_record, 0x17);
                run_wall_check = false;
            } else {
                s32 mf16 = nm::match_flags() & 0x10000;
                if (mf16 == 0 && native::phys_at_ropes_back_square((s32)his_record) != 0) {
                    native::wh_change_state((s32)his_record, 0x70);
                    run_wall_check = false;
                } else {
                    s32 corner = native::agm_ring_corner_near((s32)(his_record + 0x120u), 0);
                    nm::view::WrestlerView(his_record).corner() = (s16)corner;
                    s32 corner_s16 = (s32)(s16)corner;
                    if (corner_s16 != -1 && game::group_free_of_blocking_states(nm_arg<P<void>>((s32)his_record)) != 0) {
                        s32 c4 = nm::view::WrestlerView(his_record).corner() * 4;
                        s32 facing2 = nm::view::WrestlerView(his_record).facing();
                        s32 adiff = native::math_angle_difference(*P<s32>(nm::addr::corner_angles_2 + (u32)c4), facing2);
                        s32 mag = native::math_iabs(adiff);
                        s32 lt768 = (mag < 0x300) ? 1 : 0;
                        if ((u32)(mag - 0x300) >= 0x201u) {
                            s32 nf8a = (lt768 != 0) ? (nm::view::WrestlerView(his_record).flags_8a() & 0xFFFE) : (nm::view::WrestlerView(his_record).flags_8a() | 1);
                            nm::view::WrestlerView(his_record).flags_8a() = (u16)nf8a;
                            nm::view::WrestlerView(his_record).run_flags() = 0;
                            native::wh_change_state((s32)his_record, 0x18);
                            run_wall_check = false;
                        } else {
                        }
                    }
                }
            }
        }
    } else if ((nm::view::WrestlerView(his_record).area_bits() & 4u) != 0 && native::arena_crowd_brawl_active()) {
        // Native In-Crowd Fighting: ONLY a running strike against a wrestler slumped over one of the 4 rounded
        // barricade corners topples them over the barricade into the crowd!
        const s32 af = nm::view::WrestlerView(his_record).anim_frame();
        const s32 vslot = static_cast<s32>(nm::view::WrestlerView(his_record).slot());
        const u32 atk_rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).other_record_2()).a);
        u32 bar_wall = 0u;
        if (af < 0xB &&
            native::crowd_groggy_active(vslot, &bar_wall) && bar_wall != 0u &&
            native::crowd_running_hit_recent(vslot, atk_rec)) {
            if (native::crowd_try_clothesline_over_barricade(his_record, bar_wall)) {
                return;
            }
        }
    }

    // A climbable wall met squarely sends him onto it; otherwise ride out the animation.
    // Never trigger stock stage-edge teeter (0xC1) on top of Hell in a Cell (handled explicitly on Irish whips only).
    if (run_wall_check) {
        const s32 hslot = static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(his_record).slot()));
        const bool on_hiac_roof = native::hiac_is_active() && native::hiac_slot_is_on_roof(hslot);
        u32 nw = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).nearest_wall()).a);
        s32 wf10 = on_hiac_roof ? 0 : (nm::view::WallRecordView(nw).flags() & 0x400);
        if (wf10 != 0) {
            f32 mag2 = native::misc_abs_float(cos_b);
            if (nm::f64_0p707106781() < (f64)mag2) {
                native::wh_change_state((s32)his_record, 0xC1);
                if ((f64)cos_b < 0.0) {
                    s32 nsc = nm::view::WrestlerView(his_record).state_counter() | 1;
                    nm::view::WrestlerView(his_record).state_counter() = (u16)nsc;
                }
                return;
            }
        }
        native::maf_on_animation_ending((s32)step, 0x200);
    }
}

// func_80111AF0 (wrestler_state_54_lift_attacker)
// State 54: picking a downed man up. Walks to the nearer side of him, turns to face him,
// bends down, then plays the lift that matches that side and which way up he is lying.
void gwm_wrestler_state_54_lift_attacker(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 p4 = (s32)(phase * 4u);
    if (phase >= 5u) {
        return;
    }

    auto advance_phase = [&]() {
        u32 hr = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 np = static_cast<u32>(nm::view::WrestlerView(hr).phase()) + 1u;
        nm::view::WrestlerView(hr).phase() = np;
    };

    switch (phase) {
    // Phase 0: start moving.
    case 0: {
        u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(hr2).flags_80() = (u16)(nm::view::WrestlerView(hr2).flags_80() | 1u);
        u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 nf8a = nm::view::WrestlerView(hr3).flags_8a() | 0x100;
        nm::view::WrestlerView(hr3).flags_8a() = (u16)nf8a;
        s32 mv = native::cfg_pick_movement_file((s32)step, 0, 0);
        u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation((s32)hr4, mv, 3);
        advance_phase();
        break;
    }
    // Phases 1-2: choose the side, walk to the spot beside him and face him.
    case 1: {
        u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 side = native::gta_side_of_man(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), nm::view::WrestlerView(hr6).travel_angle());
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).corner() = (s16)side;
        s32 soff = (s32)(s16)side * 0xC;
        nm::Vec3f side_off{
            *P<f32>(nm::addr::lift_side_spot_x + (u32)soff),
            0.0f,
            *P<f32>(nm::addr::lift_side_spot_z + (u32)soff),
        };
        u32 tr = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 nwf = native::math_add_angles(*P<s32>(nm::addr::lift_side_spot_angle + (u32)soff), nm::view::WrestlerView(tr).facing());
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).wanted_facing() = nwf;
        u32 tr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 tf8a0 = nm::view::WrestlerView(tr2).flags_8a() & 1;
        if (tf8a0 != 0) {
            side_off.x = -side_off.x;
            side_off.z = -side_off.z;
            u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 nwf2 = native::math_add_angles(nm::view::WrestlerView(hr7).wanted_facing(), 0x800);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).wanted_facing() = nwf2;
        }
        u32 tr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 tf = nm::view::WrestlerView(tr3).facing();
        const nm::Vec3f origin = native::math_read_vec3(tr3 + 0xFCu);
        nm::Vec3f spot_pos{};
        native::math_rotate_offset_xz_native(&origin, side_off, tf, spot_pos);
        u32 hr8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        spot_pos.y = nm::view::WrestlerView(hr8).y();
        native::maf_walk_toward_spot_vec(step, spot_pos, 0);
        u32 hr9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(hr9).phase() = static_cast<u32>(nm::view::WrestlerView(hr9).phase()) + 1u;
        [[fallthrough]];
    }
    case 2: {
        u32 hr10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(hr10).flags_80() = (u16)(nm::view::WrestlerView(hr10).flags_80() | 1u);
        u32 hr11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 nf8a = nm::view::WrestlerView(hr11).flags_8a() | 0x100;
        nm::view::WrestlerView(hr11).flags_8a() = (u16)nf8a;
        u32 hr12 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 hr13 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tr4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 pts = (s32)(hr12 + 0x264u);
        native::misc_push_out_of_walls_with_points((s32)hr13, tr4, 0x40000000, pts, 2);
        s32 wres = native::maf_walk_toward_spot((s32)step, 0, 1);
        u32 hr14 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tang = nm::view::WrestlerView(hr14).wanted_facing();
        s32 tres = native::pmc_turn_toward((s32)hr14, tang, 0x71, 0);
        if (wres + tres == 2) {
            u32 hr15 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation((s32)hr15, 0x2F88, 2);
            advance_phase();
        }
        break;
    }
    // Phase 3: bend done; start the lift animation and flag the man as being lifted.
    case 3: {
        u32 hr16 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 left = nm::view::WrestlerView(hr16).anim_frames_left();
        if (left <= 0) {
            s32 side = native::gta_side_of_man(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), nm::view::WrestlerView(hr16).travel_angle());
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).corner() = (s16)side;
            u32 hr17 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u32 tr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 c2 = nm::view::WrestlerView(hr17).corner() * 2;
            s32 tf8a0 = nm::view::WrestlerView(tr5).flags_8a() & 1;
            s32 file = c2 + ((tf8a0 != 0) ? 0x3046 : 0x304E);
            native::ama_start_animation((s32)hr17, file, 0);
            u32 hr18 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 nbf = nm::view::WrestlerView(hr18).break_flags() | 1;
            nm::view::WrestlerView(hr18).break_flags() = (u16)nbf;
            advance_phase();
        }
        break;
    }
    // Phase 4: lifting until the animation ends.
    case 4: {
        u32 hr19 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tr6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::ama_push_out_of_walls_with_partners((s32)hr19, tr6, 0, 0);
        native::maf_on_animation_ending((s32)step, 0);
        break;
    }
    }
}


// func_80132FFC (track_reversal_buttons)
// Tracks the timing of reversal presses (A, R or L) for a wrestler being attacked.
// Mode 0 disarms tracking; mode 1 records which button was pressed, how long it has been
// held and which kind of attack window is open; modes 2-4 test whether the right button
// was pressed recently enough (under 3 frames). A timely press by a player then rolls
// for the reversal; returns 1 if it succeeds.
s32 gwm_track_reversal_buttons(P<void> wrestler, s32 held, s32 pressed, u32 mode) {
    s32 reversal_hit = 0;
    if (mode < 5u) {
        switch (mode) {
        case 0: {
            s32 slot_offset = nm::view::WrestlerView(wrestler).slot() * 2;
            *P<u16>(nm::addr::reversal_button_bits + (u32)slot_offset) = (u16)(*P<u16>(nm::addr::reversal_button_bits + (u32)slot_offset) & 0xFFFEu);
            break;
        }
        // Mode 1: remember the newest press, count held frames, note the open window.
        case 1: {
            s32 held_rev_bits = held & 0x8030;
            if ((pressed & 0x8030) != 0) {
                s32 slot2 = nm::view::WrestlerView(wrestler).slot();
                *P<s16>(nm::addr::reversal_counts + (u32)(slot2 * 2)) = 0;
                s32 pressed_rev_bit;
                if ((pressed & 0x10) != 0) {
                    pressed_rev_bit = 8;
                } else {
                    pressed_rev_bit = 4;
                    if ((pressed & 0x20) != 0) {
                        pressed_rev_bit = 0x10;
                    }
                }
                s32 slot3 = nm::view::WrestlerView(wrestler).slot();
                *P<s16>(nm::addr::reversal_button_bits + (u32)(slot3 * 2)) = (s16)pressed_rev_bit;
                held_rev_bits = held & 0x8030;
            }
            s32 held_bit4 = held & 0x10;
            if (held_rev_bits != 0) {
                bool inc_count = false;
                s32 held_bit5 = held & 0x20;
                if (held_bit4 != 0) {
                    u16 bits = *P<u16>(nm::addr::reversal_button_bits + (u32)(nm::view::WrestlerView(wrestler).slot() * 2));
                    held_bit5 = held & 0x20;
                    if ((bits & 8u) != 0) {
                        inc_count = true;
                    }
                }
                if (!inc_count) {
                    s32 held_bit15 = held & 0x8000;
                    if (held_bit5 != 0) {
                        u16 bits = *P<u16>(nm::addr::reversal_button_bits + (u32)(nm::view::WrestlerView(wrestler).slot() * 2));
                        held_bit15 = held & 0x8000;
                        if ((bits & 0x10u) != 0) {
                            inc_count = true;
                        }
                    }
                    if (!inc_count && held_bit15 != 0) {
                        u16 bits = *P<u16>(nm::addr::reversal_button_bits + (u32)(nm::view::WrestlerView(wrestler).slot() * 2));
                        if ((bits & 4u) != 0) {
                            inc_count = true;
                        }
                    }
                }
                if (inc_count) {
                    s32 off = nm::view::WrestlerView(wrestler).slot() * 2;
                    *P<u16>(nm::addr::reversal_counts + (u32)off) = (u16)(*P<u16>(nm::addr::reversal_counts + (u32)off) + 1u);
                }
            } else {
                s32 slot8 = nm::view::WrestlerView(wrestler).slot();
                *P<s16>(nm::addr::reversal_button_bits + (u32)(slot8 * 2)) = 0;
            }
            s32 off3 = nm::view::WrestlerView(wrestler).slot() * 2;
            *P<u16>(nm::addr::reversal_button_bits + (u32)off3) = (u16)(*P<u16>(nm::addr::reversal_button_bits + (u32)off3) | 1u);
            s32 state = nm::view::WrestlerView(wrestler).state();
            s32 state_rev_bit = 0;
            if (state != 0x33) {
                if (state < 0x34) {
                    if (state == 0x32) {
                        state_rev_bit = 0x40;
                        if (nm::view::WrestlerView(wrestler).phase() == 1) {
                            state_rev_bit = 0x20;
                        }
                    }
                } else if (state == 0x35) {
                    state_rev_bit = 0x80;
                }
            } else {
                state_rev_bit = 0x100;
            }
            s32 off4 = nm::view::WrestlerView(wrestler).slot() * 2;
            *P<u16>(nm::addr::reversal_button_bits + (u32)off4) = (u16)(*P<u16>(nm::addr::reversal_button_bits + (u32)off4) | (u16)state_rev_bit);
            break;
        }
        // Modes 2-4: was the matching button (R, L or A) pressed within the last 3 frames?
        case 2:
        case 3:
        case 4: {
            s32 slot_off = nm::view::WrestlerView(wrestler).slot() * 2;
            s32 mask = (mode == 2u) ? 8 : (mode == 3u) ? 0x10 : 4;
            s32 matched_rev_bit = *P<u16>(nm::addr::reversal_button_bits + (u32)slot_off) & mask;
            if (matched_rev_bit != 0) {
                s32 lt3 = (*P<s16>(nm::addr::reversal_counts + (u32)slot_off) < 3) ? 1 : 0;
                if (lt3 != 0) {
                    reversal_hit = 2;
                }
            }
            break;
        }
        }
    }

    // A timely press by a player-controlled wrestler: roll with the window's kind.
    if ((nm::view::WrestlerView(wrestler).control_flags() & 1u) == 0 && reversal_hit != 0) {
        u16 bits5 = *P<u16>(nm::addr::reversal_button_bits + (u32)(nm::view::WrestlerView(wrestler).slot() * 2));
        if ((bits5 & 1u) != 0) {
            s32 kind = 0;
            if ((bits5 & 0x20u) != 0) kind = 0xC;
            if ((bits5 & 0x40u) != 0) kind = 0xD;
            if ((bits5 & 0x80u) != 0) kind = 0xE;
            if ((bits5 & 0x100) != 0) kind = 0xF;
            return (native::gla_roll_chance_by_kind((s32)wrestler.a, 0, kind) != 0) ? 1 : 0;
        }
    }
    return 0;
}

// func_800EE768 (move_on_cage_wall_by_stick)
// Moves a wrestler on the cage wall according to the stick. A direction starts or
// continues a climbing step that way (left/right mirrored on the far wall), which costs
// spirit; no direction makes him hang in place, slowly losing spirit. An exhausted
// wrestler falls off. Returns the wall-contact bits from the final push-out.
s32 gwm_move_on_cage_wall_by_stick(P<void> step, s32 stick) {
    s32 raw_dir = 0;
    s32 stick_dir_bits = stick & 0xF00;

    u32 wrestler_2;
    // Stick held: work out the climb direction and step that way.
    if (stick_dir_bits != 0) {
        u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 base_anim = ((nm::view::WrestlerView(his_record).meter_flags() & 4u) != 0) ? 0x320E : 0x3207;
        if ((stick & 0x100) != 0) {
            raw_dir = 2;
        }
        if ((stick & 0x200) != 0) {
            raw_dir = 3;
        }
        s32 climb_dir = raw_dir & (-(s32)((stick & 0x800) == 0));
        if ((stick & 0x400) != 0) {
            climb_dir = 1;
        }
        if (nm::view::WrestlerView(his_record).zone_index() == 2 && climb_dir >= 2) {
            climb_dir ^= 1;
        }
        u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 anim_file = nm::view::WrestlerView(wrestler).anim_file();
        s32 lt_3208 = (anim_file < 0x3208) ? 1 : 0;
        s32 lt_320b = (anim_file < 0x320B) ? 1 : 0;
        bool do_block_16 = false;
        bool do_block_20 = false;
        if (lt_3208 == 0) {
            s32 lt_3217 = (anim_file < 0x3217) ? 1 : 0;
            if (lt_320b == 0) {
                s32 lt_320e = (anim_file < 0x320E) ? 1 : 0;
                if (lt_3217 != 0 && lt_320e == 0) {
                    do_block_16 = true;
                } else {
                    do_block_20 = true;
                }
            } else {
                do_block_16 = true;
            }
        } else {
            do_block_20 = true;
        }

        if (do_block_16) {
            native::qcs_move_wrestler_by((s32)wrestler, (s32)(wrestler + 0x288u));
            native::wh_find_touching_wrestler((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            native::htm_cage_climber_hit_outcome(P<void>((s32)step.a), 1);
            wrestler_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 anim_frames_left = nm::view::WrestlerView(wrestler_2).anim_frames_left();
            s32 target_anim = base_anim + climb_dir;
            if (anim_frames_left <= 0) {
                s32 anim_file_2 = nm::view::WrestlerView(wrestler_2).anim_file();
                if (anim_file_2 != target_anim) {
                    nm::view::WrestlerView(wrestler_2).climb_hold_steps() = 0;
                }
                native::wh_restart_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), target_anim, 0xE);
                wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                do_block_20 = true;
            }
        }

        if (do_block_20) {
            s32 file = native::gcf_set_cage_climb_step((s32)wrestler, climb_dir);
            native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), file, 0xE);
            u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::qcs_move_wrestler_by((s32)hr2, (s32)(hr2 + 0x288u));
            native::wh_find_touching_wrestler((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).climb_hold_steps() = 0;
            u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 diff = (s32)(s16)((u32)static_cast<u16>(nm::view::WrestlerView(hr4).anim_file()) - 0x3207u);
            if ((u32)diff < 0x10u) {
                switch (diff) {
                case 0:
                case 11:
                case 12:
                case 13:
                case 14:
                case 15:
                    native::crowd_add_to_spirit((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), -5);
                    break;
                case 2:
                case 3:
                    native::crowd_add_to_spirit((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), -3);
                    break;
                }
            }
            wrestler_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 mf0 = nm::view::WrestlerView(wrestler_2).meter_flags() & 1;
            if (mf0 != 0) {
                native::ama_start_animation((s32)wrestler_2, 0x323D, 0xE);
                native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xC6);
                wrestler_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            }
        }
        // No stick: settle into the hanging pose.
    } else {
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).climb_hold_steps() = 0;
        u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 anim_file_4 = nm::view::WrestlerView(hr6).anim_file();
        if (anim_file_4 != 0x3204) {
            native::qcs_move_wrestler_by((s32)hr6, (s32)(hr6 + 0x288u));
            native::wh_find_touching_wrestler((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 left2 = nm::view::WrestlerView(hr7).anim_frames_left();
            if (left2 <= 0) {
                native::ama_start_animation((s32)hr7, 0x3204, 0xE);
            }
            native::htm_cage_climber_hit_outcome(P<void>((s32)step.a), 1);
        } else {
            if (nm::view::WrestlerView(hr6).anim_frames_left() == 1) {
                native::crowd_add_to_spirit((s32)hr6, -2);
            }
            wrestler_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 mf0 = nm::view::WrestlerView(wrestler_2).meter_flags() & 1;
            if (mf0 != 0) {
                native::ama_start_animation((s32)wrestler_2, 0x323D, 0xE);
                native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xC6);
            } else {
                u32 tr = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                s32 tstate = nm::view::WrestlerView(tr).state();
                if (tstate == 0x6E) {
                    s32 bq = nm::view::WrestlerView(wrestler_2).body_quadrant();
                    s32 tbq = nm::view::WrestlerView(tr).body_quadrant();
                    if (bq == tbq) {
                        native::wh_find_touching_wrestler((s32)wrestler_2, 0x40C00000);
                    }
                }
                native::htm_cage_climber_hit_outcome(P<void>((s32)step.a), 0);
            }
        }
        wrestler_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    }

    s32 res = native::eng_push_out_of_walls((s32)wrestler_2, 0x3F800000, 0, 2);
    return static_cast<s32>(res & 0xFFFF);
}

// func_8010FD18 (update_entrance_actor)
// Per-frame update for one wrestler in an entrance or pre-match scene: stores who should
// be shown, picks the animation for the current scene mode and phase (stage taunts,
// walking, posing), restarts it on change, shows the model once it has loaded and keeps
// any carried object in step.
void gwm_update_entrance_actor(s32 actor, s32 superstar, s32 costume) {
    u32 scene_actor = nm::ref<u32>(nm::addr::scene_actors);
    u32 record = scene_actor + (u32)(actor * 0x318);
    native::awa_move_entrance_actor_by_mode(actor);
    nm::view::SceneActorView(record).mode_value_268() = (s16)superstar;
    nm::view::SceneActorView(record).mode_value_26e() = (s16)costume;
    native::core_finish_actor_model_load(actor);

    // Wanted animation by scene mode.
    s32 mode = nm::actor_mode();
    switch (mode) {
    case -4: {
        nm::view::SceneActorView(record).anim_change() = 2;
        u32 phase = *P<u32>(nm::addr::entrance_actor_phases + (u32)(actor * 4));
        switch (phase) {
        case 6:
            if (*P<s32>(nm::addr::entrance_actor_phases + (u32)(actor * 4)) == nm::scene_men_count()) {
                s32 w = nm::view::SceneActorView(record).built_weapon() - 1;
                s32 anim;
                if (w != 0x1B) {
                    anim = 0x3201;
                    if (w != 0x1D) {
                        anim = native::entrance_stage_taunt_query((s32)nm::view::SceneActorView(record).wanted_superstar(), 0x7F);
                    }
                } else {
                    anim = 0x3200;
                }
                if ((s32)nm::view::SceneActorView(record).wanted_animation() != (anim & 0xFFFF)) {
                    nm::view::SceneActorView(record).wanted_animation() = (s16)anim;
                } else if (nm::view::SceneActorView(record).frame() >= nm::view::SceneActorView(record).length()) {
                    native::wh_place_actor_at_wrestler(actor, 0);
                    nm::view::SceneActorView(record).wanted_animation() = -9;
                    nm::view::SceneActorView(record).anim_change() = 0;
                    *P<s32>(nm::addr::entrance_actor_phases + (u32)(actor * 4)) = *P<s32>(nm::addr::entrance_actor_phases + (u32)(actor * 4)) + 1;
                }
            } else {
                nm::view::SceneActorView(record).wanted_animation() = -5;
            }
            break;
        case 3:
        case 4:
        case 8: {
            const s32 my_phase = *P<s32>(nm::addr::entrance_actor_phases + (u32)(actor * 4));
            if (my_phase == nm::scene_men_count() ||
                (actor >= 2 && (my_phase == 4 || my_phase == 8))) {
                s32 anim;
                if ((nm::view::SceneActorView(record).built_weapon() - 1) == 0x1D) {
                    anim = 0x3202;
                } else {
                    anim = native::entrance_stage_taunt_query((s32)nm::view::SceneActorView(record).wanted_superstar(), 0x80);
                }
                nm::view::SceneActorView(record).wanted_animation() = (s16)anim;
            }
            break;
        }
        case 0:
        case 1:
        case 2:
        case 7:
            nm::view::SceneActorView(record).wanted_animation() = -5;
            break;
        }
        break;
    }
    case -10:
        native::entrances_actor_phases(actor, (s32)record);
        break;
    case -11: {
        nm::view::SceneActorView(record).anim_change() = 2;
        u32 phase_addr = nm::addr::entrance_actor_phases + (u32)(actor * 4);
        s32 ph = *P<s32>(phase_addr);
        if (ph == 4) {
            nm::view::SceneActorView(record).wanted_animation() = 0xE2;
            *P<s32>(phase_addr) = *P<s32>(phase_addr) + 1;
        } else if (ph < 5) {
            nm::view::SceneActorView(record).wanted_animation() = (ph == -10) ? -5 : 0xE1;
        } else if (ph == 5) {
            if (nm::view::SceneActorView(record).frame() >= nm::view::SceneActorView(record).length()) {
                if ((nm::view::SceneActorView(record).move_flags() & 1u) == 0) {
                    native::wh_place_actor_at_wrestler(actor, 0);
                    nm::view::SceneActorView(record).wanted_animation() = 0xE1;
                    nm::view::SceneActorView(record).anim_change() = 0;
                    *P<s32>(phase_addr) = 7;
                } else {
                    nm::view::SceneActorView(record).anim_change() = 0;
                    nm::view::SceneActorView(record).wanted_animation() = -8;
                    *P<s32>(phase_addr) = *P<s32>(phase_addr) + 1;
                }
            }
        } else if (ph == 6) {
            if (nm::view::SceneActorView(record).frame() >= nm::view::SceneActorView(record).length()) {
                native::wh_place_actor_at_wrestler(actor, 0);
                nm::view::SceneActorView(record).wanted_animation() = -9;
                nm::view::SceneActorView(record).anim_change() = 0;
                *P<s32>(phase_addr) = 7;
            }
        } else {
            nm::view::SceneActorView(record).wanted_animation() = 0xE1;
        }
        break;
    }
    case -14: {
        nm::view::SceneActorView(record).anim_change() = 2;
        u32 cast_addr = nm::addr::scene_cast_values + (u32)(actor * 4);
        s32 cv = *P<s32>(cast_addr);
        if (cv == -2) {
            if (nm::view::SceneActorView(record).frame() >= nm::view::SceneActorView(record).length()) {
                native::wh_place_actor_at_wrestler(actor, 0);
                nm::view::SceneActorView(record).wanted_animation() = -9;
                nm::view::SceneActorView(record).anim_change() = 0;
                *P<s32>(cast_addr) = -3;
            }
        } else if (cv < -1) {
            if (cv == -3) {
                nm::view::SceneActorView(record).wanted_animation() = -5;
            } else {
                nm::view::SceneActorView(record).wanted_animation() = (s16)*P<s32>(cast_addr);
            }
        } else if (cv == -1) {
            nm::view::SceneActorView(record).wanted_animation() = 0xE2;
            *P<s32>(cast_addr) = -2;
        } else if (cv == 0) {
            nm::view::SceneActorView(record).wanted_animation() = -5;
        } else {
            nm::view::SceneActorView(record).wanted_animation() = (s16)*P<s32>(cast_addr);
        }
        break;
    }
    case -9:
    case -8:
    case -5:
    case -3: {
        s32 nwa = *P<s32>(nm::addr::scene_cast_values + (u32)(actor * 4));
        nm::view::SceneActorView(record).anim_change() = 2;
        nm::view::SceneActorView(record).wanted_animation() = (s16)nwa;
        break;
    }
    }

    // Animation changed: restart from frame 0, UNLESS the new symbolic animation ID resolves
    // to the exact same underlying animation file already playing (e.g., raw stage walk 0x446A
    // handing off to symbolic ramp walk 0x00E1 across a camera cut).
    s16 wanted_anim = nm::view::SceneActorView(record).wanted_animation();
    if (nm::view::SceneActorView(record).animation() != wanted_anim) {
        u16 af = static_cast<u16>(nm::view::SceneActorView(record).anim_file());
        const s32 resolved_af = (af != 0u)
            ? static_cast<s32>(native::ssd_actor_animation_file((s32)record, (s32)wanted_anim))
            : -1;
        nm::view::SceneActorView(record).animation() = wanted_anim;
        if (resolved_af > 0 && static_cast<u16>(resolved_af) == af &&
            nm::view::SceneActorView(record).frame() > 0) {
            // Same animation file already mid-stride: keep continuous phase without backward snap.
        } else {
            nm::view::SceneActorView(record).frame() = 0;
            nm::view::SceneActorView(record).last_file() = af;
        }
    }

    // Show the actor once loaded, starting its animation stream the first time.
    s32 draw_flags = 0x80;
    if (superstar >= 0 && nm::view::SceneActorView(record).loaded_superstar() >= 0) {
        if (nm::view::SceneActorView(record).load_countdown() == 0) {
            draw_flags = 4;
            if (nm::view::SceneActorView(record).draw_flags() == 0x80) {
                native::hfs_copy_slot_part_state((s32)(s16)actor, static_cast<s32>((actor * 0x2A) + (s32)nm::addr::scene_actor_part_states));
                s32 anim2 = nm::view::SceneActorView(record).animation();
                u32 af = (u32)static_cast<s32>(native::ssd_actor_animation_file((s32)record, anim2));
                nm::view::SceneActorView(record).anim_file() = (u16)af;
                s32 nlen = native::movex_anim_frames((s32)(s16)af);
                s32 am = nm::actor_mode();
                nm::view::SceneActorView(record).length() = (s16)nlen;
                if (!((am == -0xD) & (actor != 0))) {
                    nm::view::SceneActorView(record).frame() = 0;
                } else {
                    nm::view::SceneActorView(record).frame() = nm::view::SceneActorView(nm::ref<u32>(nm::addr::scene_actors)).frame();
                }
                s32 af2 = nm::view::SceneActorView(record).anim_file();
                s32 sf = nm::view::SceneActorView(record).frame();
                nm::view::SceneActorView(record).start_frame() = static_cast<u16>(nm::view::SceneActorView(record).frame());
                native::chs_start_animation_stream((s32)(s16)actor, af2, sf);
                nm::view::SceneActorView(record).light_request() = 1;
                draw_flags = 4;
            }
            nm::view::SceneActorView(record).draw_flags() = draw_flags;
        }
    } else {
        nm::view::SceneActorView(record).draw_flags() = draw_flags;
    }

    // Carried object (belt, weapon) follows the actor.
    s32 bw = nm::view::SceneActorView(record).built_weapon();
    s32 kind = (bw != 0) ? (bw - 1) : -1;
    native::gwm_set_match_object_model((s32)(s16)actor, (s32)(s16)actor, kind, 0);
}

// func_800FFB98 (ai_plan_15_answer_runner)
// CPU plan 15: answer an opponent who is running at him. Waits for the run to start, then
// picks a response: tag out, dodge (plan 114), a rope-run counter (plan 90) or a running
// attack of his own, by ability, difficulty and random rolls.
void gwm_ai_plan_15_answer_runner(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();

    // Step 0: stand and wait for the target to start running.
    if (plan_step == 0) {
        s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
        if (own_sit != 1) {
            if (own_sit != 0x1C) {
                native::ai_set_plan(0);
            }
        } else {
            s32 tsit = nm::view::AiRecordView(ai_record).target_situation();
            if (tsit != 0x1D) {
                if (tsit == 3) {
                    nm::view::AiRecordView(ai_record).plan_step() = own_sit;
                } else {
                    native::ai_set_plan(0);
                }
            } else {
            }
        }
        return;
    }

    if (plan_step != 1) {
        return;
    }

    // Step 1: choose the answer.
    u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
    s32 ab2 = nm::view::WrestlerView(w).area_bits() & 4;
    if (ab2 != 0) {
        native::ai_set_plan(0);
        return;
    }

    if ((nm::view::AiRecordView(ai_record).place_bits() & 1u) != 0) {
        u32 w7 = nm::ref<u32>(nm::addr::ai_target_now);
        s32 rf5 = nm::view::WrestlerView(w7).run_flags() & 0x20;
        if (rf5 != 0 && native::ai_partner_in_ring_near() != 0) {
            native::ai_set_plan(0x10);
            return;
        }

        s32 mf12 = nm::match_flags() & 0x1000;
        bool try_plan_72 = (mf12 != 0);
        if (!try_plan_72) {
            u32 arn = nm::ref<u32>(nm::addr::ai_record_now);
            u32 b80 = nm::view::AiRecordView(arn).ai_flags();
            s32 bit6 = (s32)(b80 & 0x40u);
            try_plan_72 = (bit6 != 0);
        }
        if (try_plan_72) {
            u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w2).match_info()).a);
            s32 abits = nm::view::MatchInfoView(mi).ability_bits() & 0x700000;
            if (abits != 0) {
                s32 rec = native::chs_was_recent_plan(0x72, 5) << 24;
                if (rec == 0) {
                    u32 dir = (u32)native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
                    f32 dist = native::math_distance_to_rope_side((s32)((dir >> 31) + dir) >> 1, (s32)nm::addr::ai_own_x);
                    if (nm::f64_260() < (f64)dist) {
                        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
                        if (nm::view::AiRecordView(ar4).difficulty() >= 2) {
                            s32 af6 = nm::view::AiRecordView(ar4).ai_flags() & 0x40;
                            s32 chance = 0x1C2;
                            if (af6 == 0) {
                                u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                                u32 mi2 = static_cast<u32>(P<void>(nm::view::WrestlerView(w3).match_info()).a);
                                s32 b18 = nm::view::MatchInfoView(mi2).byte_18();
                                chance = (b18 == 2) ? 0x1C2 : 0x96;
                            }
                            if (native::core_chance_in_1000(chance) != 0) {
                                native::ai_set_plan(0x72);
                                return;
                            }
                        }
                    }
                }
            }
        }

        u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        u32 mi3 = static_cast<u32>(P<void>(nm::view::WrestlerView(w4).match_info()).a);
        s32 mb19 = nm::view::MatchInfoView(mi3).move_bits() & 0x80000;
        if (mb19 != 0) {
            s32 room = native::ai_room_to_run_from_ropes(P<void>(0u)) << 24;
            if (room != 0) {
                u32 w5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                s32 slot = nm::view::WrestlerView(w5).slot();
                s32 chance2;
                bool use_fallback = true;
                if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot) != 0) {
                    s32 mk = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(slot * 4));
                    if (mk == 0x116) {
                        chance2 = 0x3E8;
                        use_fallback = false;
                    }
                }
                if (use_fallback) {
                    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
                    u32 ml = (u32)nm::view::AiRecordView(ar2).move_list();
                    s32 bit15 = nm::view::MoveListRecView(ml).s2738() & 0x8000;
                    chance2 = (bit15 != 0) ? 0x190 : 0xC8;
                }
                if (native::core_chance_in_1000(chance2) != 0) {
                    native::ai_set_plan(0x5A);
                    return;
                }
            }
        }
    }

    u32 w6 = nm::ref<u32>(nm::addr::ai_target_now);
    u16 rf2 = nm::view::WrestlerView(w6).run_flags();
    s32 rf2_5 = rf2 & 0x20;
    if (rf2_5 != 0) {
        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 pb0 = nm::view::AiRecordView(ar3).place_bits() & 1;
        s32 rf6 = rf2 & 0x40;
        if (pb0 != 0) {
            s32 plan = native::gcf_ai_pick_running_attack(static_cast<s32>((rf6 != 0) ? 1 : 0));
            native::ai_set_plan(plan);
        } else {
            native::ai_set_plan(0);
        }
    }
}

// func_800FF288 (ai_plan_11_12_running_attack)
// CPU plans 11-12: running attack from a standing start. Step 0 picks which way to run,
// step 1 backs off if too close and otherwise sets the attack (B for plan 11, A+B for
// plan 12) and starts running, step 2 presses it on reaching the planned distance, or
// blocks / counters / gives up if the target has gone down.
void gwm_ai_plan_11_12_running_attack(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    s32 ps_lt_2 = (plan_step < 2) ? 1 : 0;

    // Step 1: make room if needed, then set the attack and start the run.
    if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
        if (own_sit != plan_step) {
            native::ai_set_plan(0);
            return;
        }
        if ((f64)nm::view::AiRecordView(ai_record).target_distance() < nm::f64_185()) {
            u16 bb = nm::view::AiRecordView(ai_record).built_buttons();
            nm::view::AiRecordView(ai_record).buttons_held() = bb;
        } else {
            f32 vf0;
            u32 vv0;
            if (nm::view::AiRecordView(ai_record).plan() == 0xB) {
                vf0 = *P<f32>((u32)nm::view::AiRecordView(ai_record).level_values() + 0x18u);
                vv0 = 0x4000u;
            } else {
                vf0 = *P<f32>((u32)nm::view::AiRecordView(ai_record).level_values() + 0x20u);
                vv0 = 0xC000u;
            }
            nm::view::AiRecordView(ai_record).built_buttons() = (u16)vv0;
            nm::view::AiRecordView(ai_record).plan_distance() = vf0;
            u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 ps3 = nm::view::AiRecordView(ar3).plan_step();
            nm::view::AiRecordView(ar3).buttons_held() = 4u;
            nm::view::AiRecordView(ar3).plan_step() = ps3 + 1;
        }
        return;
    }

    // Step 0: choose the run direction, away from the target and not into nearby ropes.
    if (ps_lt_2 != 0) {
        if (plan_step == 0) {
            s32 run_dir = native::sh_direction_to((s32)nm::addr::ai_target_x, (s32)nm::addr::ai_own_x);
            f32 x = nm::ai_own_x();
            f32 z = nm::ai_own_z();
            f32 lxz = native::math_length_xz(x, z);
            if (nm::ref<f64>(nm::addr::row_frame_pulse_rising) < (f64)lxz) {
                f32 x2 = nm::ai_own_x();
                f32 z2 = nm::ai_own_z();
                s32 aov = native::math_angle_of_vector(x2, z2);
                s32 oct = native::math_angle_octant(aov);
                s32 a = *P<s32>(nm::addr::whip_side_angles + (u32)(oct * 4));
                s32 off = run_dir * 4;
                s32 b = *P<s32>(nm::addr::whip_side_angles + (u32)off);
                s32 ad = native::math_angle_difference(a, b);
                s32 mag = (native::math_iabs(ad) < 0x300) ? 1 : 0;
                if (mag != 0) {
                    s32 rw2 = (native::core_chance_in_1000(0x1F4) == 0) ? 1 : 0;
                    run_dir = (run_dir + (((-rw2) & ~1) | 2)) & 7;
                }
            }
            u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar5).plan_distance() = 0.0f;            u16 nbb = *P<u16>(nm::addr::direction_stick_bits + (u32)(run_dir * 2));
            s32 nps = nm::view::AiRecordView(ar5).plan_step() + 1;
            nm::view::AiRecordView(ar5).built_buttons() = nbb;
            nm::view::AiRecordView(ar5).plan_step() = nps;
        }
        return;
    }

    // Step 2: running; attack at the planned distance.
    if (plan_step != 2) {
        return;
    }

    s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
    s32 own_lt_5 = (own_sit < 5) ? 1 : 0;
    if (own_sit == 4) {
        native::ai_set_plan(0x77);
        return;
    }
    if (own_lt_5 == 0) {
        if (own_sit != 5 && own_sit != 8) {
            native::ai_set_plan(0);
        }
        return;
    }
    if (own_sit != plan_step) {
        native::ai_set_plan(0);
        return;
    }

    u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
    s32 phase = nm::view::WrestlerView(w).phase();
    if (phase != own_sit) {
        return;
    }

    bool do_block_36 = true;
    if ((f64)nm::view::AiRecordView(ai_record).estimate_of_68() < nm::f64_170_28()) {
        if (native::core_chance_in_1000(nm::view::AiRecordView(ai_record).skill_chance()) != 0) {
            u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 tsit = nm::view::AiRecordView(ar2).target_situation();
            if (tsit == 8) {
                nm::view::AiRecordView(ar2).buttons_held() = 0x20u;
                do_block_36 = false;
            } else {
                if (tsit == 0xB) {
                    nm::view::AiRecordView(ar2).buttons_held() = 0x20u;
                    return;
                }
            }
        } else {
        }
    }

    if (do_block_36) {
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        f32 pd = nm::view::AiRecordView(ar4).plan_distance();
        f64 d25 = nm::f64_25();
        f32 td = nm::view::AiRecordView(ar4).target_distance();
        if ((f64)td < ((f64)pd + d25)) {
            u32 w2 = nm::ref<u32>(nm::addr::ai_target_now);
            s32 f80 = nm::view::WrestlerView(w2).flags_80() & 5;
            if (f80 != 0) {
                if (native::core_chance_in_1000(nm::view::AiRecordView(ar4).skill_chance()) != 0) {
                    s32 rnd = native::math_random_0_to_999();
                    if (rnd < 0xC8) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x10u;
                    } else if (rnd < 0x258) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x20u;
                    } else {
                        native::ai_set_plan(0x77);
                    }
                } else {
                    native::ai_set_plan(0x77);
                }
            } else {
                u16 bb = nm::view::AiRecordView(ar4).built_buttons();
                nm::view::AiRecordView(ar4).buttons_held() = bb;
            }
        }
    }
}

// func_8003F634 (printf_gen_ld)
// printf support: lays out the digits of a floating-point number for %e, %f or %g in the
// print field record. `digits` holds `count` significant digits and `exponent` the decimal
// exponent; the routine fills the text buffer and the zero-padding counts around it.
void gwm_printf_gen_ld(P<void> field, s32 code, P<u8> digits, s32 count, s32 exponent) {
    u32 digit_ptr = digits.a;
    s32 fmt_code = code;
    s32 digit_count = count;
    s32 exp_val = exponent;

    // No digits means zero; %g chooses between fixed and exponent form.
    if ((count << 16) <= 0) {
        digit_count = 1;
        digit_ptr = nm::addr::printf_zero_text;
    }

    s32 code_2 = (s32)(s8)code;
    bool use_fixed = (code_2 == 0x66);
    if (!use_fixed && ((code_2 == 0x67) | (code_2 == 0x47)) != 0) {
        s32 exp2 = (s32)(s16)exponent;
        if (exp2 >= -4 && exp2 < nm::view::PftView(field).precision()) {
            use_fixed = true;
        } else {
            s32 tv0 = (fmt_code << 24) >> 24;
            s32 is_g = (tv0 == 0x67) ? 1 : 0;
            if ((is_g | (tv0 == 0x47)) != 0) {
                s32 c16 = (s32)(s16)digit_count;
                if (c16 < nm::view::PftView(field).precision()) {
                    nm::view::PftView(field).precision() = c16;
                }
                s32 pm1 = nm::view::PftView(field).precision() - 1;
                nm::view::PftView(field).precision() = pm1;
                if (pm1 < 0) {
                    nm::view::PftView(field).precision() = 0;
                }
                fmt_code = ((-is_g) & 0x65) | 0x45;
            }
        }
    }

    // Exponent form: d.ddd, the exponent letter, sign and at least two exponent digits.
    if (!use_fixed) {
        s32 n1 = nm::view::PftView(field).n1();
        nm::view::PftView(field).n1() = n1 + 1;
        *P<u8>((u32)(nm::view::PftView(field).s() + n1)) = *P<u8>(digit_ptr);
        if (nm::view::PftView(field).precision() > 0 || (nm::view::PftView(field).flags() & 8) != 0) {
            s32 n1_2 = nm::view::PftView(field).n1();
            s32 s = nm::view::PftView(field).s();
            nm::view::PftView(field).n1() = n1_2 + 1;
            *P<s8>((u32)(s + n1_2)) = 0x2E;
        }
        s32 prec = nm::view::PftView(field).precision();
        s32 rem = digit_count - 1;
        if (prec > 0) {
            s32 cnt = (prec < (s32)(s16)rem) ? prec : rem;
            s32 ts0 = (s32)(s16)cnt;
            native::mem_copy_bytes(P<u8>(nm::view::PftView(field).s() + nm::view::PftView(field).n1()), (s32)(digit_ptr + 1u), ts0);
            s32 prec2 = nm::view::PftView(field).precision();
            nm::view::PftView(field).n1() = nm::view::PftView(field).n1() + ts0;
            nm::view::PftView(field).nz1() = prec2 - ts0;
        }
        u32 ts2 = (u32)(nm::view::PftView(field).s() + nm::view::PftView(field).n1());
        *P<s8>(ts2) = (s8)fmt_code;
        u32 p = ts2 + 2u;
        if ((exp_val & 0x8000) == 0) {
            nm::view::CharPairView(ts2).c1_s() = 0x2B;
        } else {
            nm::view::CharPairView(ts2).c1_s() = 0x2D;
            exp_val = -exp_val;
        }
        s32 e16 = (s32)(s16)exp_val;
        if (e16 >= 0x64) {
            if (e16 >= 0x3E8) {
                *P<s8>(p) = (s8)(((s32)(s16)exp_val / 1000) + 0x30);
                p += 1u;
                exp_val = (s32)(s16)exp_val % 1000;
            }
            *P<s8>(p) = (s8)(((s32)(s16)exp_val / 100) + 0x30);
            p += 1u;
            exp_val = (s32)(s16)exp_val % 100;
        }
        *P<s8>(p) = (s8)(((s32)(s16)exp_val / 10) + 0x30);
        nm::view::CharPairView(p).c1_s() = (s8)(((s32)(s16)exp_val % 10) + 0x30);
        nm::view::PftView(field).n2() = (s32)((p + 2u) - (u32)(nm::view::PftView(field).s() + nm::view::PftView(field).n1()));
        // Fixed form: values below 1, values with trailing integer zeros, or the usual mix.
    } else {
        s32 int_digits = exponent + 1;
        if (code_2 != 0x66) {
            if ((nm::view::PftView(field).flags() & 8) == 0) {
                s32 c16 = (s32)(s16)digit_count;
                if (c16 < nm::view::PftView(field).precision()) {
                    nm::view::PftView(field).precision() = c16;
                }
            }
            s32 np = nm::view::PftView(field).precision() - (s32)(s16)int_digits;
            nm::view::PftView(field).precision() = np;
            if (np < 0) {
                nm::view::PftView(field).precision() = 0;
            }
        }
        s32 ts3 = (s32)(s16)int_digits;
        if (ts3 <= 0) {
            s32 n1_3 = nm::view::PftView(field).n1();
            s32 s2 = nm::view::PftView(field).s();
            nm::view::PftView(field).n1() = n1_3 + 1;
            *P<s8>((u32)(s2 + n1_3)) = 0x30;
            if (nm::view::PftView(field).precision() > 0 || (nm::view::PftView(field).flags() & 8) != 0) {
                s32 n1_4 = nm::view::PftView(field).n1();
                s32 s3 = nm::view::PftView(field).s();
                nm::view::PftView(field).n1() = n1_4 + 1;
                *P<s8>((u32)(s3 + n1_4)) = 0x2E;
            }
            s32 prec3 = nm::view::PftView(field).precision();
            if (prec3 < -((int_digits << 16) >> 16)) {
                int_digits = -prec3;
            }
            s32 prec4 = nm::view::PftView(field).precision();
            s32 tv0_5 = (s32)(s16)int_digits;
            nm::view::PftView(field).nz1() = -tv0_5;
            s32 ta0_9 = prec4 + tv0_5;
            nm::view::PftView(field).precision() = ta0_9;
            if (ta0_9 < (s32)(s16)digit_count) {
                digit_count = ta0_9;
            }
            s32 s4 = nm::view::PftView(field).s();
            s32 n1_5 = nm::view::PftView(field).n1();
            s32 ts0_2 = (s32)(s16)digit_count;
            nm::view::PftView(field).n2() = ts0_2;
            native::mem_copy_bytes(P<u8>(s4 + n1_5), (s32)digit_ptr, ts0_2);
            nm::view::PftView(field).nz2() = nm::view::PftView(field).precision() - ts0_2;
        } else {
            s32 ts0_3 = (s32)(s16)digit_count;
            if (ts0_3 < ts3) {
                native::mem_copy_bytes(P<u8>(nm::view::PftView(field).s() + nm::view::PftView(field).n1()), (s32)digit_ptr, ts0_3);
                s32 n1_6 = nm::view::PftView(field).n1();
                s32 prec5 = nm::view::PftView(field).precision();
                nm::view::PftView(field).nz1() = ts3 - ts0_3;
                nm::view::PftView(field).n1() = n1_6 + ts0_3;
                if (prec5 > 0 || (nm::view::PftView(field).flags() & 8) != 0) {
                    *P<s8>((u32)(nm::view::PftView(field).s() + nm::view::PftView(field).n1())) = 0x2E;
                    nm::view::PftView(field).n2() = nm::view::PftView(field).n2() + 1;
                }
                nm::view::PftView(field).nz2() = nm::view::PftView(field).precision();
            } else {
                native::mem_copy_bytes(P<u8>(nm::view::PftView(field).s() + nm::view::PftView(field).n1()), (s32)digit_ptr, ts3);
                s32 prec6 = nm::view::PftView(field).precision();
                s32 frac_digits = digit_count - int_digits;
                s32 ta2 = nm::view::PftView(field).n1() + ts3;
                nm::view::PftView(field).n1() = ta2;
                if (prec6 > 0 || (nm::view::PftView(field).flags() & 8) != 0) {
                    s32 s5 = nm::view::PftView(field).s();
                    nm::view::PftView(field).n1() = ta2 + 1;
                    *P<s8>((u32)(s5 + ta2)) = 0x2E;
                }
                s32 prec7 = nm::view::PftView(field).precision();
                if (prec7 < (s32)(s16)frac_digits) {
                    frac_digits = prec7;
                }
                s32 ts0_4 = (s32)(s16)frac_digits;
                native::mem_copy_bytes(P<u8>(nm::view::PftView(field).s() + nm::view::PftView(field).n1()), (s32)(digit_ptr + (u32)(s32)(s16)int_digits), ts0_4);
                s32 prec8 = nm::view::PftView(field).precision();
                nm::view::PftView(field).n1() = nm::view::PftView(field).n1() + ts0_4;
                nm::view::PftView(field).nz1() = prec8 - ts0_4;
            }
        }
    }

    // Zero flag without left-justify: pad with leading zeros up to the field width.
    if ((nm::view::PftView(field).flags() & 0x14) == 0x10) {
        s32 width = nm::view::PftView(field).width();
        s32 total = nm::view::PftView(field).n0() + nm::view::PftView(field).n1() + nm::view::PftView(field).nz1() + nm::view::PftView(field).n2() + nm::view::PftView(field).nz2();
        if (total < width) {
            nm::view::PftView(field).nz0() = width - total;
        }
    }
}

// func_8011F590 (wrestler_state_153_roll_away)
// State 153: a man on the mat rolling away to the ropes. Picks the ring side he is on and
// the roll direction, turns as he rolls and slides out to the rope line (185 units from
// the centre) over the length of the roll animation, then settles.
void gwm_wrestler_state_153_roll_away(P<void> step) {
    s32 target_angle = 0;
    s32 roll_anim = 0;
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    auto advance_phase = [&]() {
        u32 hr = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 np = nm::view::WrestlerView(hr).phase() + 1;
        nm::view::WrestlerView(hr).phase() = np;
    };

    // Phase 1: first part done; start the roll itself with its turn and slide per frame.
    if (phase == 1) {
        native::eng_push_out_of_walls((s32)his_record, 0x40000000, 0, 0xFFFFE);
        u32 hr5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 left2 = nm::view::WrestlerView(hr5).anim_frames_left();
        if (left2 > 0) {
            return;
        }
        s32 f8a0 = nm::view::WrestlerView(hr5).flags_8a() & 1;
        if (f8a0 == 0) {
            s32 nf = native::math_add_angles(nm::view::WrestlerView(hr5).facing(), 0x800);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing() = nf;
        }
        native::wrs_finish_animation_file((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 af = nm::view::WrestlerView(w2).anim_file();
        s32 lt_2f67 = (af < 0x2F67) ? 1 : 0;
        s32 file_2 = 0;
        if (lt_2f67 == 0) {
            if (af < 0x2F69) {
                s32 c3 = nm::view::WrestlerView(w2).corner();
                roll_anim = 0x2F6B;
                s32 idx = ((c3 + 1) & 3) * 4;
                target_angle = *P<s32>(nm::addr::side_angles + (u32)idx);
            } else {
                s32 lt_2f6b = (af < 0x2F6B) ? 1 : 0;
                if (lt_2f6b != 0) {
                    s32 c2 = nm::view::WrestlerView(w2).corner();
                    roll_anim = 0x2F6C;
                    s32 idx = ((c2 - 1) & 3) * 4;
                    target_angle = *P<s32>(nm::addr::side_angles + (u32)idx);
                }
            }
            w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            file_2 = roll_anim;
        }
        native::ama_start_animation((s32)w2, file_2, 1);
        u32 hr6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 facing2 = nm::view::WrestlerView(hr6).facing();
        s32 anim_param = nm::view::WrestlerView(hr6).anim_param();
        s32 ad2 = native::math_angle_difference(target_angle, facing2);
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_turn() = LIFT_DIV(ad2, anim_param);
        u32 hr7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 c4 = nm::view::WrestlerView(hr7).corner();
        s32 c4_lt_2 = (c4 < 2) ? 1 : 0;
        if (c4 == 1) {
            nm::view::WrestlerView(hr7).slide_x() = (f32)((nm::f64_185_4() - (f64)nm::view::WrestlerView(hr7).body_x()) / (f64)anim_param);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_z() = 0.0f;
        } else if (c4_lt_2 == 0) {
            if (c4 == 2) {
                nm::view::WrestlerView(hr7).slide_x() = 0.0f;                u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(w3).slide_z() = (f32)((nm::f64_minus_185() - (f64)nm::view::WrestlerView(w3).body_z()) / (f64)anim_param);
            } else {
                if (c4 == 3) {
                    nm::view::WrestlerView(hr7).slide_x() = (f32)((nm::f64_minus_185_2() - (f64)nm::view::WrestlerView(hr7).body_x()) / (f64)anim_param);
                    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_z() = 0.0f;
                }
            }
        } else if (c4 == 0) {
            nm::view::WrestlerView(hr7).slide_x() = 0.0f;            u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w3).slide_z() = (f32)((nm::f64_185_3() - (f64)nm::view::WrestlerView(w3).body_z()) / (f64)anim_param);
        }
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).dive_height_step() = 0.0f;
        advance_phase();
        return;
    }

    // Phases 2-3: rolling, then the settle animation.
    if (phase_lt_2 == 0) {
        if (phase != 2) {
            if (phase == 3) {
                native::maf_on_animation_ending((s32)step.a, 0x200);
            }
        } else {
            s32 nf = native::math_add_angles(nm::view::WrestlerView(his_record).facing(), nm::view::WrestlerView(his_record).slide_turn());
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing() = nf;
            u32 hr2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::qcs_move_wrestler_by((s32)hr2, (s32)(hr2 + 0x288u));
            u32 hr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::eng_push_out_of_walls((s32)hr3, 0x40000000, 0, 0xFFFFE);
            u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 left = nm::view::WrestlerView(w).anim_frames_left();
            if (left <= 0) {
                s32 file = nm::view::WrestlerView(w).anim_file() + 2;
                native::ama_start_animation((s32)w, file, 1);
                advance_phase();
            }
        }
        // Phase 0: which side of the ring, and the roll that leads toward it.
    } else if (phase == 0) {
        s32 q = native::math_quadrant_of_vector((s32)(his_record + 0xFCu));
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).corner() = (s16)q;
        u32 hr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 c4 = nm::view::WrestlerView(hr4).corner() * 4;
        s32 facing = nm::view::WrestlerView(hr4).facing();
        s32 ad = native::math_angle_difference(facing, *P<s32>(nm::addr::side_angles + (u32)c4));
        s32 file;
        if ((nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).flags_8a() & 1u) != 0) {
            s32 lt1 = (ad < 1) ? 1 : 0;
            s32 tv0 = (-lt1) & 0x2F6A;
            file = tv0 | 0x2F68;
        } else {
            file = (ad > 0) ? 0x2F69 : 0x2F67;
        }
        u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation((s32)w, file, 6);
        advance_phase();
    }
}

// func_80137044 (wrestler_state_72_hold)
// State 72: applying a submission hold. Starts the hold move, keeps it on while watching
// the break flags (the holder letting go with R, play being stopped, a rope break, or a
// break-up by another wrestler), then plays the matching release.
void gwm_wrestler_state_72_hold(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    auto advance_phase = [&]() {
        s32 np = nm::view::WrestlerView(his_record).phase() + 1;
        nm::view::WrestlerView(his_record).phase() = np;
    };

    // Phase 1: hold applied; update break flags and release when the hold ends or breaks.
    if (phase == 1) {
        u16 f80 = nm::view::WrestlerView(his_record).flags_80();
        u32 mr4 = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
        nm::view::WrestlerView(his_record).flags_80() = (u16)(f80 | 0x140u);
        if ((nm::view::MoveRecordView(mr4).flags() & 8) != 0) {
            nm::view::WrestlerView(his_record).flags_80() = (u16)(f80 | 0x540u);
        }
        if (nm::view::StepContextView(step).taunt_input() != 0) {
            nm::view::WrestlerView(his_record).break_flags() = (u16)(nm::view::WrestlerView(his_record).break_flags() | 0x100u);
        } else {
            nm::view::WrestlerView(his_record).break_flags() = (u16)(nm::view::WrestlerView(his_record).break_flags() & 0xFEFFu);
        }
        u32 mr5 = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
        s32 mf22 = nm::view::MoveRecordView(mr5).flags() & 0x400000;
        if (mf22 == 0) {
            s32 tr2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(his_record).apron_stick_bits() = (s16)native::ama_push_out_of_walls_with_partners((s32)his_record, tr2, 0, 0);
        }
        s32 bf_low5 = nm::view::WrestlerView(his_record).break_flags() & 0x1F;
        if (bf_low5 == 0) {
            u16 cp = nm::view::StepContextView(step).controls_pressed();
            s32 cp4 = cp & 0x10;
            if (cp4 != 0 || native::pmc_match_play_on_hold() != 0) {
                nm::view::WrestlerView(his_record).break_flags() = (u16)(nm::view::WrestlerView(his_record).break_flags() | 1u);
                u32 tr3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                nm::view::WrestlerView(tr3).break_flags() = (u16)(nm::view::WrestlerView(tr3).break_flags() | 1u);
            }
        }
        u16 bf5 = nm::view::WrestlerView(his_record).break_flags();
        if ((bf5 & 8u) != 0) {
            nm::view::WrestlerView(his_record).break_flags() = ((bf5 & 0x400u) != 0) ? 0x408u : 8u;
            u32 tr4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(tr4).break_flags() = nm::view::WrestlerView(his_record).break_flags();
        }
        s32 left2 = nm::view::WrestlerView(his_record).anim_frames_left();
        bool trigger = (left2 <= 0);
        if (!trigger) {
            u16 bf9 = nm::view::WrestlerView(his_record).break_flags();
            s32 b4 = bf9 & 0x10;
            trigger = (b4 != 0);
        }
        if (trigger) {
            u16 bf7 = nm::view::WrestlerView(his_record).break_flags();
            s32 low5 = bf7 & 0x1F;
            u32 nb = (u32)bf7 | 0x20u;
            if (low5 != 0) {
                nm::view::WrestlerView(his_record).break_flags() = (u16)nb;
                s32 break_anim_off;
                if ((nb & 0x10u) != 0) {
                    break_anim_off = 6;
                } else {
                    break_anim_off = ((nb & 8u) != 0) ? 4 : 2;
                }
                s32 st = nm::view::WrestlerView(his_record).state();
                s32 file2;
                if (st == 0x44) {
                    s32 af = nm::view::WrestlerView(his_record).anim_file();
                    file2 = break_anim_off + af;
                } else {
                    file2 = nm_arg<s32>(native::movex_anim((s32)his_record, break_anim_off));
                }
                native::ama_start_animation((s32)his_record, file2, 0);
                advance_phase();
            }
        }
        return;
    }

    // Phase 2: release animation, then back to standing or the move's follow-on state.
    if (phase_lt_2 == 0) {
        if (phase != 2) {
            return;
        }
        u32 mr = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
        s32 mf22 = nm::view::MoveRecordView(mr).flags() & 0x400000;
        bool do_push = (mf22 == 0);
        if (!do_push) {
            s32 afrm = nm::view::WrestlerView(his_record).anim_frame();
            u32 b2f9 = nm::view::WrestlerView(his_record).anim_byte_2f9();
            s32 lt = ((s32)b2f9 < afrm) ? 1 : 0;
            do_push = (lt != 0);
        }
        if (do_push) {
            s32 tr = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::ama_push_out_of_walls_with_partners((s32)his_record, tr, 0, 0);
        }
        native::maf_break_backstage_object_at_impact((s32)his_record);
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left <= 0) {
            native::wrs_finish_animation_file((s32)his_record);
            native::wh_clear_partner_links((s32)his_record);
            s32 low_stam = (native::wh_effective_stamina((s32)his_record) < 0x31) ? 1 : 0;
            if (low_stam != 0) {
                native::crowd_add_to_spirit((s32)his_record, 3);
            }
            u32 mr2 = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
            s32 mf1 = nm::view::MoveRecordView(mr2).flags() & 2;
            bool after_anim = (mf1 != 0);
            if (!after_anim) {
                u16 bf8 = nm::view::WrestlerView(his_record).break_flags();
                s32 bf4 = bf8 & 0x10;
                after_anim = (bf4 != 0);
            }
            if (after_anim) {
                native::gcf_state_after_animation((s32)his_record);
            } else {
                native::wh_change_state((s32)his_record, 0x30);
            }
        }
        // Phase 0: select the hold's move entry and start its animation.
    } else if (phase == 0) {
        u16 f80 = nm::view::WrestlerView(his_record).flags_80();
        s32 owner = nm::view::WrestlerView(his_record).move_owner();
        s32 midx = nm::view::WrestlerView(his_record).move_index();
        nm::view::WrestlerView(his_record).flags_80() = (u16)(f80 | 0x140u);
        u32 rec_addr = nm::addr::slot_move_records + (u32)(owner * 0x224) + (u32)midx;
        s32 entry = (s32)*P<u8>(rec_addr) + 0x124;
        native::gameplay_wrestler_set_move((s32)his_record, owner, entry);
        s32 file = native::movex_anim((s32)his_record, 0);
        native::ama_start_animation((s32)his_record, file, 1);
        u32 mr3 = static_cast<u32>(P<void>(nm::view::WrestlerView(his_record).move_record()).a);
        s32 mf3 = nm::view::MoveRecordView(mr3).flags() & 8;
        if (mf3 != 0) {
            s32 nf = nm::view::WrestlerView(his_record).flags_80() | 0x400;
            nm::view::WrestlerView(his_record).flags_80() = (u16)nf;
        }
        advance_phase();
    }
}

// func_801312CC (bracket_phase_input)
// Handles pad input on the tournament bracket screen. Depending on the row under the
// cursor it steps through the bracket's matches, walks the cursor over the entrants on
// either side of the bracket, or cycles the bracket view with L/R. Returns the screen
// action to perform (-1 for none, 0xA when the cursor moved).
s32 gwm_bracket_phase_input(s32 action) {
    s32 bracket_cursor = nm::bracket_cursor();
    s32 entrant_count = nm::entrant_count();
    u32 menu_row_2 = static_cast<u32>(nm::bracket_widgets());
    s32 input_action = -1;
    u32 menu_row = menu_row_2 + (u32)(bracket_cursor * 0x88);

    // Number of bracket views available for this many entrants.
    s32 max_bracket_choice;
    if (entrant_count >= 10) {
        max_bracket_choice = 6;
    } else if (entrant_count >= 9) {
        max_bracket_choice = 5;
    } else {
        max_bracket_choice = (entrant_count >= 5) ? 2 : 1;
    }

    // Match browsing: up/down step to the previous / next match and show its entrants.
    if ((nm::view::MenuRowView(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows())[1].flags() & 0xFu) != 0) {
        s32 bm = nm::bracket_match();
        if (bm >= 0) {
            if ((action & 0x800) != 0) {
                native::ama_step_tournament_match(-1);
            } else if ((action & 0x400) != 0) {
                native::ama_step_tournament_match(1);
            }
            s32 bm2 = nm::bracket_match();
            s32 bm8 = bm2 * 8;
            if (bm != bm2) {
                nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)(s32)(s8)*P<u8>(nm::addr::bracket_match_entrant_a + (u32)bm8);
                nm::bracket_entrant_b() = (s16)(s32)(s8)*P<u8>(nm::addr::bracket_match_entrant_b + (u32)bm8);
                nm::view::MenuRowView(menu_row_2).choice() = (s8)static_cast<s32>(native::mn_bracket_entry_byte_3(bm2));                native::menu_set_bracket_button_labels();
                nm::menu_sound() = 0x401;
            }
        }
    }

    s32 row_action = nm::view::MenuRowDefView(nm::view::MenuRowView(menu_row).def()).action();
    // Entrant rows: up/down move along one side, L/R hop across to the other side.
    if (row_action == 0x44B) {
        if ((action & 0x800) != 0) {
            u32 rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a);
            u32 prev = (u32)nm::ref<u16>(nm::addr::bracket_entrant_a) - 1u;
            nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)prev;
            if ((nm::view::MenuRowView(rows)[20u].flags() & 0xFu) != 0) {
                if ((prev & 0x8000u) != 0) {
                    nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)((nm::bracket_half_b() + nm::bracket_half_a()) - 1);
                }
            } else if (nm::view::MenuScreenView(nm::addr::tournament_screen_record).cursor() >= 9) {
                if ((s32)(s16)prev < nm::bracket_half_b()) {
                    nm::ref<u16>(nm::addr::bracket_entrant_a) = 0xFFFFu;
                }
            } else if ((prev & 0x8000u) != 0) {
                nm::ref<u16>(nm::addr::bracket_entrant_a) = 0xFFFFu;
            }
        } else if ((action & 0x400) != 0) {
            u32 rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a);
            u32 next = (u32)nm::ref<u16>(nm::addr::bracket_entrant_a) + 1u;
            nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)next;
            if ((nm::view::MenuRowView(rows)[20u].flags() & 0xFu) != 0) {
                if ((s32)(s16)next >= (nm::bracket_half_b() + nm::bracket_half_a())) {
                    nm::ref<u16>(nm::addr::bracket_entrant_a) = 0u;
                }
            } else if (nm::view::MenuScreenView(nm::addr::tournament_screen_record).cursor() >= 9) {
                if ((s32)(s16)next >= (nm::bracket_half_b() + nm::bracket_half_a())) {
                    nm::ref<u16>(nm::addr::bracket_entrant_a) = 0xFFFFu;
                }
            } else if ((s32)(s16)next >= nm::bracket_half_b()) {
                nm::ref<u16>(nm::addr::bracket_entrant_a) = 0xFFFFu;
            }
        } else {
            input_action = native::glc_bracket_row_input((s32)menu_row);
            if (input_action < 0) {
                s32 ha = nm::bracket_half_a();
                if (ha != 0) {
                    if ((action & 0x30) != 0) {
                        s32 v2, lim;
                        if (nm::view::MenuScreenView(nm::addr::tournament_screen_record).cursor() >= 9) {
                            lim = nm::bracket_half_b();
                            u32 tv = (u32)nm::ref<u16>(nm::addr::bracket_entrant_a) - (u32)lim;
                            nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)tv;
                            v2 = (s32)(s16)tv;
                        } else {
                            s32 hb = nm::bracket_half_b();
                            u32 tv = (u32)nm::ref<u16>(nm::addr::bracket_entrant_a) + (u32)hb;
                            nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)tv;
                            v2 = (s32)(s16)tv;
                            lim = hb + ha;
                        }
                        if (v2 >= lim) {
                            nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)(lim - 1);
                        }
                    } else if ((nm::view::MenuRowView(static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a) + (u32)(nm::view::MenuScreenView(nm::addr::tournament_screen_record).cursor() * 0x88)).flags() & 0xFu) != 0) {
                        s32 ea = nm::bracket_entrant_a();
                        s32 hb2 = nm::bracket_half_b();
                        u32 nv;
                        if (ea < (hb2 / 2)) {
                            nv = (u32)(ea + 1);
                        } else {
                            nv = (u32)(ea - 1);
                            if (ea >= hb2) {
                                nv = (u32)(ea + 1);
                                if (ea >= (hb2 + (ha / 2))) {
                                    nv = (u32)(ea - 1);
                                }
                            }
                        }
                        nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)nv;
                    }
                }
            }
        }

        // Turn the chosen entrant back into a screen cursor row.
        s32 new_cur = 0x14;
        if (nm::bracket_entrant_a() >= 0) {
            s32 ea2 = nm::bracket_entrant_a();
            s32 hb3 = nm::bracket_half_b();
            new_cur = (ea2 < hb3) ? (ea2 + 1) : ((ea2 - hb3) + 9);
        }
        if (nm::view::MenuScreenView(nm::addr::tournament_screen_record).cursor() != new_cur) {
            input_action = 0xA;
            nm::view::MenuScreenView(nm::addr::tournament_screen_record).cursor() = (s16)new_cur;
            nm::menu_sound() = 0x401;
        }
        nm::bracket_entrant_b() = -1;
        return input_action;
    }

    // View row: up/down drop onto the entrants, L/R cycle the bracket view.
    s32 result = -1;
    if (row_action == 0x44A) {
        if (nm::view::MenuRowView(static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a) + 20u * 0x88u).label() == 0x642u) {
            s32 ea3 = nm::bracket_entrant_a();
            if ((action & 0x800) != 0) {
                s32 base = (nm::view::MenuRowView(menu_row_2).choice() >= 4)
                    ? (nm::bracket_half_b() + nm::bracket_half_a())
                    : nm::bracket_half_b();
                nm::ref<u16>(nm::addr::bracket_entrant_a) = (u16)(base - 1);
            } else if ((action & 0x400) != 0) {
                nm::ref<u16>(nm::addr::bracket_entrant_a) = (nm::view::MenuRowView(menu_row_2).choice() < 4) ? 0u : (u16)nm::bracket_half_b();
            }
            s32 ea4 = nm::bracket_entrant_a();
            if (ea3 != ea4) {
                s32 hb4 = nm::bracket_half_b();
                s32 cur = (ea4 < hb4) ? (ea4 + 1) : ((ea4 - hb4) + 9);
                nm::view::MenuScreenView(nm::addr::tournament_screen_record).cursor() = (s16)cur;
                nm::menu_sound() = 0x401;
                input_action = 0xA;
            }
        }
        result = input_action;
        if (input_action < 0) {
            if ((action & 0x20) != 0) {
                s32 ch = nm::view::MenuRowView(menu_row_2).choice();
                nm::view::MenuRowView(menu_row_2).choice() = (ch != 0) ? (s8)(ch - 1) : (s8)max_bracket_choice;                nm::menu_sound() = 0x40A;
                return input_action;
            }
            if ((action & 0x10) != 0) {
                s32 cp1 = (s32)static_cast<u8>(nm::view::MenuRowView(menu_row_2).choice()) + 1;
                nm::view::MenuRowView(menu_row_2).choice() = (s8)cp1;                if (max_bracket_choice < (s32)(s8)cp1) {
                    nm::view::MenuRowView(menu_row_2).choice() = 0;                }
                nm::menu_sound() = 0x40A;
            }
        }
    }
    return result;
}

// func_800F1740 (ai_choose_in_ring)
// General CPU plan chooser for when both men are in the ring. Same overall order as the
// away-from-ring chooser (special cases, tag, ropes, up-top and corner choosers, helping
// with a grapple in progress), plus the cage-climb option, before falling back to choosing
// by distance and by the target's situation.
void gwm_ai_choose_in_ring(void) {
    s32 wrestler_limit = nm_slot_count();
    if (native::ai_try_special_choosers() != 0) {
        return;
    }
    if (native::glc_ai_should_tag_partner((s32)nm::ref<u32>(nm::addr::ai_wrestler_now)) != 0) {
        native::ai_set_plan(0x3D);
        return;
    }

    // At the ropes: maybe a running move, or leave the ring.
    u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
    u32 ar6 = 0;
    bool have_ar6 = false;
    if ((nm::view::AiRecordView(ar5).place_bits() & 2u) != 0) {
        if ((nm::view::AiRecordView(ar5).ai_flags() & 0x40u) != 0 && nm::f64_170() < (f64)nm::view::AiRecordView(ar5).estimate_of_68()) {
            native::ai_set_plan(0xA);
            return;
        }
        if ((nm::match_rules() & 0x400) == 0 && native::core_chance_in_1000(0xC8) != 0) {
            if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_in_ring_plan_36_chances + (u32)(nm::ai_personality() * 2))) != 0 &&
                (native::chs_was_recent_plan(0x21, 0xA) << 24) == 0 &&
                (native::chs_was_recent_plan(0x22, 0xA) << 24) == 0) {
                native::ai_set_plan(0x24);
                return;
            }
            ar6 = nm::ref<u32>(nm::addr::ai_record_now);
            have_ar6 = true;
            if (nm::f64_170_2() < (f64)nm::view::AiRecordView(ar6).estimate_of_68()) {
                native::ai_set_plan(0xA);
                return;
            }
        }
    }
    if (!have_ar6) {
        ar6 = nm::ref<u32>(nm::addr::ai_record_now);
    }

    // Target up top, in a corner, or otherwise in a special spot: use those choosers.
    s32 tsit = nm::view::AiRecordView(ar6).target_situation();
    if ((u32)(tsit - 0x19) < 2u) {
        native::glc_ai_react_to_target_up_top();
        return;
    }
    if (tsit == 0x14 || tsit == 0x1E) {
        native::gwm_ai_choose_at_target_in_corner();
        return;
    }
    if (tsit == 0x26 && native::ai_try_corner_plan() != 0) {
        return;
    }

    u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(ar).target_situation() == 0x28) {
        f64 est = (f64)nm::view::AiRecordView(ar).estimate_of_68();
        if (nm::f64_170_3() < est) {
            native::gcf_ai_choose_running_attack_plan(1);
            return;
        }
        if (est < nm::f64_130()) {
            if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_in_ring_plan_9_chances + (u32)(nm::ai_chance_index() * 2))) != 0) {
                native::ai_set_plan(9);
                return;
            }
            native::ai_set_plan(1);
            return;
        }
        native::ai_set_plan(0x30);
        return;
    }

    if ((nm::view::AiRecordView(ar).place_bits() & 2u) != 0 && (nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0) {
        if (nm::f64_130_2() < (f64)nm::view::AiRecordView(ar).estimate_of_68()) {
            native::ai_set_plan(0x30);
            return;
        }
        native::ai_set_plan(2);
        return;
    }

    if (native::ai_defend_against_armed_target() != 0) {
        return;
    }

    // Someone already has a strong grapple on a target: join in or turn to their victim.
    s32 mf = nm::match_flags();
    if ((mf & 0x3000) != 0) {
        s32 idx = 0;
        if ((mf & 0x1000) != 0) {
            idx = (s32)(s16)(static_cast<u16>(nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) ^ 2u);
        }
        if ((mf & 0x2000) != 0) {
            idx = nm::view::WrestlerView(nm::ai_partner_now()).slot();
        }
        u32 p = (u32)nm::first_wrestler() + (u32)(idx * 0x358);
        if (static_cast<s16>(nm::view::WrestlerView(p).superstar()) != -1 && (nm::view::WrestlerView(p).area_bits() & 1u) != 0 && nm::view::WrestlerView(p).state() == 0x50) {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(p).meter_flags() & nm::view::WrestlerView(w).meter_flags() & 4u) == 0 && (nm::view::WrestlerView(p).grab_flags() & 4) != 0) {
                if (nm::view::WrestlerView(w).target_slot() == nm::view::WrestlerView(p).target_slot()) {
                    f32 d = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
                    if ((f64)d < nm::f64_160()) {
                        native::ai_set_plan(1);
                        return;
                    }
                } else {
                    f32 d2 = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(p + 0x120u));
                    if ((f64)d2 < nm::f64_160_2()) {
                        u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
                        s32 ts2 = nm::view::AiRecordView(ar2).target_situation();
                        s32 chance = (ts2 >= 0xF && (ts2 < 0x11 || ts2 == 0x13))
                            ? nm::view::AiRecordView(ar2).skill_chance()
                            : (nm::view::AiRecordView(nm::ai_record_now()).skill_chance() / 2);
                        if (native::core_chance_in_1000(chance) != 0) {
                            native::ai_press_c_right_when_free();
                            return;
                        }
                    }
                }
            }
        }
    } else {
        u32 base = (u32)nm::first_wrestler();
        f64 lim = nm::f64_160_3();
        s32 i = 0;
        u32 rec = base;
        do {
            u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(rec).meter_flags() & nm::view::WrestlerView(w2).meter_flags() & 4u) == 0 &&
                static_cast<s16>(nm::view::WrestlerView(rec).superstar()) != -1 &&
                nm::view::WrestlerView(rec).slot() != nm::view::WrestlerView(w2).slot() &&
                (nm::view::WrestlerView(rec).match_flags() & 1u) == 0 &&
                nm::view::WrestlerView(rec).state() == 0x50 &&
                (nm::view::WrestlerView(rec).grab_flags() & 4) != 0) {
                s32 tslot = nm::view::WrestlerView(rec).target_slot();
                if (tslot == nm::view::WrestlerView(w2).target_slot()) {
                    if ((nm::view::WrestlerView(w2).area_bits() & nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 0x7FFu) != 0) {
                        if ((f64)native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x) < lim) {
                            native::ai_set_plan(1);
                            return;
                        }
                    }
                } else {
                    s32 toff = tslot * 0x358;
                    f32 d3 = native::math_distance_xz((s32)nm::addr::ai_own_x, static_cast<s32>(nm::first_wrestler() + toff + 0x120));
                    if ((f64)d3 < lim &&
                        (nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & nm::view::WrestlerView((u32)nm::first_wrestler() + (u32)toff).area_bits() & 0x7FFu) != 0) {
                        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
                        s32 ts3 = nm::view::AiRecordView(ar3).target_situation();
                        s32 chance2 = (ts3 >= 0xF && (ts3 < 0x11 || ts3 == 0x13))
                            ? nm::view::AiRecordView(ar3).skill_chance()
                            : (nm::view::AiRecordView(nm::ai_record_now()).skill_chance() / 2);
                        if (native::core_chance_in_1000(chance2) != 0) {
                            native::ai_press_c_right_when_free();
                            return;
                        }
                    }
                }
            }
            i += 1;
            rec += 0x358u;
        } while (i < wrestler_limit);
    }

    // Cage match: with enough spirit and the target down long enough, go for the cage.
    if ((nm::match_flags() & 0x10000) != 0) {
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 ts4 = nm::view::AiRecordView(ar4).target_situation();
        if (ts4 >= 0xF && (ts4 < 0x11 || ts4 == 0x13) && nm::view::AiRecordView(ar4).own_spirit_estimate() >= 0x47) {
            s32 idx = (s32)(s16)((s32)(s16)static_cast<u16>(nm::view::AiRecordView(ar4).target_stamina_estimate()) / 50);
            if (idx >= 6) {
                idx = 5;
            }
            if ((s32)*P<s8>(nm::addr::ai_in_ring_plan_127_down_times + (u32)idx) < nm::view::AiRecordView(ar4).target_down_time() &&
                (native::chs_was_recent_plan(0x13, 5) << 24) == 0) {
                native::ai_set_plan(0x7F);
                return;
            }
        }
    }

    // Default: by distance, by the target's special state, or by his situation.
    if (native::ama_ai_choose_from_distance() == 0 &&
        ((nm::view::WrestlerView(nm::ai_target_now()).meter_flags() & 4u) == 0 || native::sls_ai_react_to_target_special() == 0)) {
        native::gwm_ai_choose_by_target_situation();
    }
}


// Host-string variant of gwm_make_text_widget.
s32 gwm_make_text_widget_host(s32 pool, s32 index, s32 x, s32 y, s32 spacing, s32 height, const u8* text, u32 flags, s32 parent, s32 after) {
    s32 char_spacing = spacing;

    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return -1;
    }

    // Link into the widget tree, reset the widget and set its matrix.
    if (parent != -1) {
        s32 w2 = native::pmc_menu_widget_pointer(pool, parent);
        if (w2 == 0) {
            return -1;
        }
        native::menu_add_widget_child(w2, widget);
    } else if (after != parent) {
        s32 w3 = native::pmc_menu_widget_pointer(pool, after);
        if (w3 == 0) {
            return -1;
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
    nm::view::WidgetView(uw).scale_x() = 1.0f;
    s32 scale_x = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).scale_x()));
    nm::view::WidgetView(uw).x() = (f32)x;
    nm::view::WidgetView(uw).unknown_21() = 1;
    nm::view::WidgetView(uw).y() = (f32)y;
    nm::view::WidgetView(uw).angle() = 0.0f;
    nm::view::WidgetView(uw).scale_y() = 1.0f;
    s32 scale_y = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).scale_y()));
    f32 wx = nm::view::WidgetView(uw).x();
    f32 wy = nm::view::WidgetView(uw).y();
    s32 angle = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).angle()));
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, wx, wy, nm_arg<f32>(angle), nm_arg<f32>(scale_x), nm_arg<f32>(scale_y));
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    // Build the glyph quads.
    s32 length = static_cast<s32>(std::strlen(reinterpret_cast<const char*>(text)));
    s32 flags_bit1 = (s32)(flags & 2u);
    if (length == 0) {
        return -1;
    }
    if (flags_bit1 != 0) {
        char_spacing = LIFT_DIV(char_spacing, length);
    }

    s32 flags_bit12 = (s32)(flags & 0x1000u);
    s32 not_flag_2000 = (s32)(((flags >> 0xD) ^ 1u) & 1u);
    s32 text_width = (flags_bit12 != 0)
        ? native::cfg_build_big_font_text_host(P<void>(widget + 8), char_spacing, height, text, not_flag_2000)
        : native::cfg_build_small_font_text_host(P<void>(widget + 8), char_spacing, height, text, not_flag_2000);

    s32 built_width = text_width;
    if (text_width == -1) {
        return -1;
    }

    // Optional squeezing to a maximum width (three independent limits).
    if ((((flags >> 7) & 1u) & (u32)(built_width >= 0x8D)) != 0u) {
        u32 v = static_cast<u32>(nm::view::WidgetView(uw).vertices());
        s32 i = 0;
        if (nm::view::WidgetView(uw).vertex_count() > 0) {
            do {
                s32 vx = nm::view::VertexView(v).x();
                nm::view::VertexView(v).x() = (s16)LIFT_TRUNC_W_S((f32)vx * (140.0f / (f32)built_width));
                i += 1;
                v += 0x10u;
            } while (i < nm::view::WidgetView(uw).vertex_count());
        }
        text_width = 0x8C;
    }

    if ((((flags >> 5) & 1u) & (u32)(text_width >= 0x65)) != 0u) {
        u32 v = static_cast<u32>(nm::view::WidgetView(uw).vertices());
        s32 j = 0;
        if (nm::view::WidgetView(uw).vertex_count() > 0) {
            do {
                s32 vx = nm::view::VertexView(v).x();
                nm::view::VertexView(v).x() = (s16)LIFT_TRUNC_W_S((f32)vx * (100.0f / (f32)text_width));
                j += 1;
                v += 0x10u;
            } while (j < nm::view::WidgetView(uw).vertex_count());
        }
        text_width = 0x64;
    }

    if ((((flags >> 6) & 1u) & (u32)(text_width >= 0x41)) != 0u) {
        u32 v = static_cast<u32>(nm::view::WidgetView(uw).vertices());
        s32 k = 0;
        if (nm::view::WidgetView(uw).vertex_count() > 0) {
            do {
                s32 vx = nm::view::VertexView(v).x();
                nm::view::VertexView(v).x() = (s16)LIFT_TRUNC_W_S((f32)vx * (64.0f / (f32)text_width));
                k += 1;
                v += 0x10u;
            } while (k < nm::view::WidgetView(uw).vertex_count());
        }
        text_width = 0x40;
    }

    // Optional centring on the widget's origin.
    s32 half_w = text_width >> 1;
    s32 half_h = height >> 1;
    if ((flags & 4u) != 0u) {
        u32 v = static_cast<u32>(nm::view::WidgetView(uw).vertices());
        if ((((flags >> 4) & 1u) & (u32)(half_w >= 0x29)) != 0u) {
            half_w = 0x28;
        }
        s32 vi = 0;
        if (nm::view::WidgetView(uw).vertex_count() > 0) {
            do {
                nm::view::VertexView(v).x() = (u16)((s32)static_cast<u16>(nm::view::VertexView(v).x()) - half_w);
                nm::view::VertexView(v).y() = (u16)((s32)static_cast<u16>(nm::view::VertexView(v).y()) - half_h);
                vi += 1;
                v += 0x10u;
            } while (vi < nm::view::WidgetView(uw).vertex_count());
        }
    }
    return built_width + char_spacing;
}

// func_8013AB54 (make_text_widget)
// Builds a text widget: links it under `parent` or after a sibling, positions it, and
// creates the glyphs for `text` in the small or big font. Flag bits can divide the spacing
// by the text length, squeeze over-wide text to 140, 100 or 64 pixels, and centre it.
// Returns the built width plus spacing, or -1 on failure or empty text.
s32 gwm_make_text_widget(s32 pool, s32 index, s32 x, s32 y, s32 spacing, s32 height, s32 text, u32 flags, s32 parent, s32 after) {
    s32 char_spacing = spacing;

    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return -1;
    }

    // Link into the widget tree, reset the widget and set its matrix.
    if (parent != -1) {
        s32 w2 = native::pmc_menu_widget_pointer(pool, parent);
        if (w2 == 0) {
            return -1;
        }
        native::menu_add_widget_child(w2, widget);
    } else if (after != parent) {
        s32 w3 = native::pmc_menu_widget_pointer(pool, after);
        if (w3 == 0) {
            return -1;
        }
        native::menu_append_widget_sibling(w3, widget);
    }

    u32 uw = (u32)widget;
    u32 draw_obj = static_cast<u32>(P<void>(nm::view::WidgetView(uw).draw_object()).a);
    nm::view::WidgetView(uw).mode() = (s8)0x80;
    nm::view::WidgetView(uw).effects() = 0;
    if (draw_obj != 0u) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(uw).display_list()).a);
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;
    nm::view::WidgetView(uw).scale_x() = 1.0f;
    s32 scale_x = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).scale_x()));
    nm::view::WidgetView(uw).x() = (f32)x;
    nm::view::WidgetView(uw).unknown_21() = 1;
    nm::view::WidgetView(uw).y() = (f32)y;
    nm::view::WidgetView(uw).angle() = 0.0f;    nm::view::WidgetView(uw).scale_y() = 1.0f;
    s32 scale_y = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).scale_y()));
    f32 wx = nm::view::WidgetView(uw).x();
    f32 wy = nm::view::WidgetView(uw).y();
    s32 angle = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).angle()));
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, wx, wy, nm_arg<f32>(angle), nm_arg<f32>(scale_x), nm_arg<f32>(scale_y));
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    // Build the glyph quads.
    s32 length = native::str_length(text);
    s32 flags_bit1 = (s32)(flags & 2u);
    if (length == 0) {
        return -1;
    }
    if (flags_bit1 != 0) {
        char_spacing = LIFT_DIV(char_spacing, length);
    }

    s32 flags_bit12 = (s32)(flags & 0x1000u);
    s32 not_flag_2000 = (s32)(((flags >> 0xD) ^ 1u) & 1u);
    s32 text_width = (flags_bit12 != 0)
        ? native::cfg_build_big_font_text(P<void>(widget + 8), char_spacing, height, text, not_flag_2000)
        : native::cfg_build_small_font_text(P<void>(widget + 8), char_spacing, height, text, not_flag_2000);

    s32 built_width = text_width;
    if (text_width == -1) {
        return -1;
    }

    // Optional squeezing to a maximum width (three independent limits).
    if ((((flags >> 7) & 1u) & (u32)(built_width >= 0x8D)) != 0u) {
        u32 v = static_cast<u32>(nm::view::WidgetView(uw).vertices());
        s32 i = 0;
        if (nm::view::WidgetView(uw).vertex_count() > 0) {
            do {
                s32 vx = nm::view::VertexView(v).x();
                nm::view::VertexView(v).x() = (s16)LIFT_TRUNC_W_S((f32)vx * (140.0f / (f32)built_width));
                i += 1;
                v += 0x10u;
            } while (i < nm::view::WidgetView(uw).vertex_count());
        }
        text_width = 0x8C;
    }

    if ((((flags >> 5) & 1u) & (u32)(text_width >= 0x65)) != 0u) {
        u32 v = static_cast<u32>(nm::view::WidgetView(uw).vertices());
        s32 j = 0;
        if (nm::view::WidgetView(uw).vertex_count() > 0) {
            do {
                s32 vx = nm::view::VertexView(v).x();
                nm::view::VertexView(v).x() = (s16)LIFT_TRUNC_W_S((f32)vx * (100.0f / (f32)text_width));
                j += 1;
                v += 0x10u;
            } while (j < nm::view::WidgetView(uw).vertex_count());
        }
        text_width = 0x64;
    }

    if ((((flags >> 6) & 1u) & (u32)(text_width >= 0x41)) != 0u) {
        u32 v = static_cast<u32>(nm::view::WidgetView(uw).vertices());
        s32 k = 0;
        if (nm::view::WidgetView(uw).vertex_count() > 0) {
            do {
                s32 vx = nm::view::VertexView(v).x();
                nm::view::VertexView(v).x() = (s16)LIFT_TRUNC_W_S((f32)vx * (64.0f / (f32)text_width));
                k += 1;
                v += 0x10u;
            } while (k < nm::view::WidgetView(uw).vertex_count());
        }
        text_width = 0x40;
    }

    // Optional centring on the widget's origin.
    s32 half_w = text_width >> 1;
    s32 half_h = height >> 1;
    if ((flags & 4u) != 0u) {
        u32 v = static_cast<u32>(nm::view::WidgetView(uw).vertices());
        if ((((flags >> 4) & 1u) & (u32)(half_w >= 0x29)) != 0u) {
            half_w = 0x28;
        }
        s32 vi = 0;
        if (nm::view::WidgetView(uw).vertex_count() > 0) {
            do {
                nm::view::VertexView(v).x() = (u16)((s32)static_cast<u16>(nm::view::VertexView(v).x()) - half_w);
                nm::view::VertexView(v).y() = (u16)((s32)static_cast<u16>(nm::view::VertexView(v).y()) - half_h);
                vi += 1;
                v += 0x10u;
            } while (vi < nm::view::WidgetView(uw).vertex_count());
        }
    }
    return built_width + char_spacing;
}

// func_800FEE64 (ai_plan_10_running_strike)
// CPU plan 10: running strike. Step 0 starts the run and chooses the strike (weapon swing,
// a rope-rebound strike or a normal running strike) with the distance to throw it from;
// step 1 presses it when in range, or reacts if the target does something first.
void gwm_ai_plan_10_running_strike(void) {
    u32 ar7 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ar7).plan_step();
    // Step 0: start running and decide the strike and its trigger distance.
    if (plan_step == 0) {
        u16 place_bits = nm::view::AiRecordView(ar7).place_bits();
        nm::view::AiRecordView(ar7).plan_distance() = 0.0f;        nm::view::AiRecordView(ar7).buttons_held() = 4u;
        if ((place_bits & 0x80u) != 0u) {
            nm::view::AiRecordView(ar7).built_buttons() = 0x4000u;
            nm::view::AiRecordView(ar7).plan_distance() = 175.0f;
        } else {
            u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 slot = nm::view::WrestlerView(w4).slot();
            s32 pref = *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot);
            bool use_weapon = false;
            if (pref == 0) {
                u32 hf = nm::view::WrestlerView(w4).held_flags();
                s32 hf0 = (s32)(hf & 1u);
                use_weapon = (hf0 != 0);
            }
            if (use_weapon) {
                u32 vv0 = ((nm::match_rules() & 0x2000) == 0) ? 0x4000u : 0x10u;
                nm::view::AiRecordView(ar7).built_buttons() = (u16)vv0;
                u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar3).plan_distance() = *P<f32>(static_cast<u32>(nm::view::AiRecordView(ar3).level_values()) + 0x70u);
            } else {
                s32 heading = native::ai_heading_side_or_corner();
                s32 strike_tier = 1;
                if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) == 0 &&
                    (nm::view::AiRecordView(nm::ai_record_now()).ai_flags() & 1u) == 0) {
                    strike_tier = 2;
                }
                s32 picked_slot = 0;
                if (heading == -1) {
                    s32 nbb = static_cast<s32>(native::maf_ai_pick_strike_buttons_native(strike_tier, 2u, picked_slot));
                    nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = (u16)nbb;
                } else {
                    s32 nbb2 = static_cast<s32>(native::maf_ai_pick_strike_buttons_native(strike_tier, 3u, picked_slot));
                    s32 picked = picked_slot;
                    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(ar2).built_buttons() = (u16)nbb2;
                    if ((u32)(picked - 5) < 2u) {
                        u16 stick = *P<u16>(nm::addr::direction_stick_bits + (u32)(heading * 2));
                        nm::view::AiRecordView(ar2).buttons_held() = (u16)(nm::view::AiRecordView(ar2).buttons_held() | stick);
                    }
                }
                ar7 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 picked2 = picked_slot;
                u32 lv = static_cast<u32>(nm::view::AiRecordView(ar7).level_values());
                nm::view::AiRecordView(ar7).plan_distance() = *P<f32>(lv + (u32)(picked2 * 8));
            }
        }
        u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 nps = nm::view::AiRecordView(ar5).plan_step() + 1;
        nm::view::AiRecordView(ar5).plan_step() = nps;
        return;
    }

    // Step 1: running; throw the strike at the planned distance.
    if (plan_step != 1) {
        return;
    }

    s32 own_sit = nm::view::AiRecordView(ar7).own_situation();
    s32 own_lt_5 = (own_sit < 5) ? 1 : 0;
    if (own_sit == 4) {
        native::ai_set_plan(0x77);
        return;
    }
    if (own_lt_5 == 0) {
        if (own_sit != 5 && own_sit != 8) {
            native::ai_set_plan(0);
        }
        return;
    }

    if (own_sit != 2) {
        native::ai_set_plan(0);
        return;
    }

    u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
    s32 phase = nm::view::WrestlerView(w).phase();
    if (phase != own_sit) {
        return;
    }

    bool do_block_38 = true;
    if ((f64)nm::view::AiRecordView(ar7).estimate_of_68() < nm::f64_170_27()) {
        if (native::core_chance_in_1000(nm::view::AiRecordView(ar7).skill_chance()) != 0) {
            u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
            s32 tsit = nm::view::AiRecordView(ar).target_situation();
            bool hit_35 = (tsit == 8);
            if (!hit_35) {
                hit_35 = (tsit == 0xB);
            }
            if (hit_35) {
                u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                if ((nm::view::WrestlerView(w2).held_flags() & 1u) != 0u) {
                    nm::view::AiRecordView(ar).buttons_pressed() = 0xF00;
                } else {
                    nm::view::AiRecordView(ar).buttons_held() = 0x20u;
                }
                do_block_38 = false;
            }
        } else {
        }
    }

    if (do_block_38) {
        // In range. If the target is tied up (flags_80 bits 0/2), a skill roll picks R, L
        // or the follow-up plan 0x77; otherwise press the strike chosen in step 0.
        u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
        if ((f64)nm::view::AiRecordView(ar6).target_distance() < ((f64)nm::view::AiRecordView(ar6).plan_distance() + nm::ref<f64>(nm::addr::keyboard_keys_frame_counter))) {
            u32 w3 = nm::ref<u32>(nm::addr::ai_target_now);
            s32 f80 = nm::view::WrestlerView(w3).flags_80() & 5;
            if (f80 != 0) {
                if (native::core_chance_in_1000(nm::view::AiRecordView(ar6).skill_chance()) != 0) {
                    s32 rnd = native::math_random_0_to_999();
                    if (rnd < 0xC8) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x10u;
                    } else if (rnd < 0x258) {
                        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x20u;
                    } else {
                        native::ai_set_plan(0x77);
                    }
                } else {
                    native::ai_set_plan(0x77);
                }
            } else {
                u16 bb = nm::view::AiRecordView(ar6).built_buttons();
                nm::view::AiRecordView(ar6).buttons_held() = bb;
            }
        }
    }
}

// func_8013C4B4 (make_path_widget)
// Builds a widget that draws a thick multi-segment path. Each pair of neighbouring points
// becomes one quad, widened by `thickness` at right angles to the segment, with a colour
// per point. The widget is linked under `parent` or after a sibling like the other makers.
void gwm_make_path_widget(s32 pool, s32 index, s32 count, P<s32> points, P<void> colours, s32 thickness, s32 parent, s32 after) {

    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    // Link into the widget tree.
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
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(uw).display_list()).a);
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    // Grow the vertex buffer if this path needs more vertices than the widget owns.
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
    nm::view::WidgetView(uw).x() = 0.0f;    nm::view::WidgetView(uw).y() = 0.0f;    nm::view::WidgetView(uw).angle() = 0.0f;    nm::view::WidgetView(uw).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(uw).x(), nm::view::WidgetView(uw).y(), nm::view::WidgetView(uw).angle(), nm_arg<f32>(scale_x), nm::view::WidgetView(uw).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    // Four vertices per segment: the two end points and their sideways-shifted copies.
    u32 vertex = (u32)nm::view::WidgetView(uw).vertices();
    u32 point_at = points.a;
    u32 colours_at = colours.a;
    if (last_voff > 0) {
        u32 entry_at = colours_at + 4u;
        u32 record_at = point_at + 0xCu;
        s32 offset = 0;
        do {
            s32 r0 = *P<s32>(record_at);
            s32 prev_x = *P<s32>(record_at - 8u);
            s32 prev_y = *P<s32>(record_at - 4u);
            s32 first_x = *P<s32>(point_at);
            offset += 4;
            f32 ang = native::math_atan2f((f32)(r0 - prev_x), (f32)(prev_y - first_x));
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
                nm::view::VertexView(vaddr).r() = (s8)((*P<u32>(col_rga) & 0xFF0000u) >> 16);
                nm::view::VertexView(vaddr).g() = nm::view::Bytes4View(col_rga).b2();
                nm::view::VertexView(vaddr).b() = nm::view::Bytes4View(col_b).b3();
                nm::view::VertexView(vaddr).a_() = (s8)((*P<u32>(col_rga) & 0xFF000000u) >> 24);
            };

            write_vtx(vertex + 0x00u, (s16)*P<s32>(point_at), (s16)*P<s32>(record_at - 8u), colours_at, colours_at);
            write_vtx(vertex + 0x10u, (s16)LIFT_TRUNC_W_S((f32)*P<s32>(point_at) + side_x), (s16)LIFT_TRUNC_W_S((f32)*P<s32>(record_at - 8u) + side_y), colours_at, colours_at);
            write_vtx(vertex + 0x20u, (s16)*P<s32>(record_at - 4u), (s16)*P<s32>(record_at), entry_at, colours_at);
            write_vtx(vertex + 0x30u, (s16)LIFT_TRUNC_W_S((f32)*P<s32>(record_at - 4u) + side_x), (s16)LIFT_TRUNC_W_S((f32)*P<s32>(record_at) + side_y), entry_at, colours_at);

            point_at += 8u;
            vertex += 0x40u;
            record_at += 8u;
            colours_at += 4u;
            entry_at += 4u;
        } while (offset < last_voff);
    }

    // Display list: render mode setup, load the vertices, then two triangles per segment.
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

// func_8003F150 (format_double_for_printf)
// Floating-point half of the printf engine (%e, %f, %g and their capitals). Splits the
// value into decimal digits and a decimal exponent, rounds to the requested precision
// and lays out the digits in the print field record. Infinity and NaN are written as their
// three-letter texts.
void gwm_format_double_for_printf(P<void> args, s32 conversion) {
    fmt::Field f{};
    fmt::field_load_from_pft(args.a, f);
    const s32 orig_n1 = f.n1;
    fmt::double_to_text(f, static_cast<s8>(conversion));
    const s32 total_written = (f.n1 + f.n2) - orig_n1;
    fmt::field_store_to_pft(args.a, f, orig_n1, total_written);
}

// func_8013E30C (make_marker_row_widget)
// Builds a widget that draws a centred row of `count` small markers (6 x 10 boxes spaced
// 8 apart) at (x, y). All vertices are written black and transparent; the caller colours
// them later. Linked under `parent` or after a sibling like the other makers.
void gwm_make_marker_row_widget(s32 pool, s32 index, s32 x, s32 y, s32 count, s32 parent, s32 after) {

    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    // Link into the widget tree.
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
    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(uw).display_list()).a);
    u32 draw_obj = static_cast<u32>(P<void>(nm::view::WidgetView(uw).draw_object()).a);
    nm::view::WidgetView(uw).mode() = (s8)0x80;
    nm::view::WidgetView(uw).effects() = 0;
    if (draw_obj != 0u) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    // Grow the vertex buffer to four vertices per marker if needed.
    s32 count4 = count * 4;
    if (nm::view::WidgetView(uw).vertex_count() < count4) {
        s32 verts = nm::view::WidgetView(uw).vertices();
        if (verts != 0) {
            native::mem_heap_free(verts);
            nm::view::WidgetView(uw).vertices() = 0;
        }
        nm::view::WidgetView(uw).vertex_count() = (s8)count4;
        nm::view::WidgetView(uw).vertices() = nm_arg<s32>(native::mem_heap_alloc((s32)(count << 26) >> 20));
    }

    nm::view::WidgetView(uw).scale_x() = 1.0f;
    s32 scale_x = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).scale_x()));
    nm::view::WidgetView(uw).x() = (f32)x;
    nm::view::WidgetView(uw).unknown_21() = 1;
    nm::view::WidgetView(uw).y() = (f32)y;
    nm::view::WidgetView(uw).angle() = 0.0f;    nm::view::WidgetView(uw).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(uw).x(), nm::view::WidgetView(uw).y(), nm::view::WidgetView(uw).angle(), nm_arg<f32>(scale_x), nm::view::WidgetView(uw).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    // Lay the markers out left to right, centred on the widget origin.
    u32 vertex = (u32)nm::view::WidgetView(uw).vertices();
    f32 row_left = -(f32)(count - 1) * 4.0f;
    if (count > 0) {
        s32 mw = 3;
        s32 ml = -3;
        auto write_zero_vtx = [](u32 vaddr, s16 vx, s16 vy) {
            nm::view::VertexView(vaddr).x() = vx;
            nm::view::VertexView(vaddr).y() = vy;
            nm::view::VertexView(vaddr).z() = 0;
            nm::view::VertexView(vaddr).flag() = 0;
            nm::view::VertexView(vaddr).s() = 0;
            nm::view::VertexView(vaddr).t() = 0;
            nm::view::VertexView(vaddr).r() = 0;
            nm::view::VertexView(vaddr).g() = 0;
            nm::view::VertexView(vaddr).b() = 0;
            nm::view::VertexView(vaddr).a_() = 0;
        };
        for (s32 i = 0; i < count; ++i) {
            f32 mr_off = (f32)mw;
            f32 ml_f = (f32)ml + row_left;
            mw += 8;
            ml += 8;
            s16 lv = (s16)LIFT_TRUNC_W_S(ml_f);
            s16 rv = (s16)LIFT_TRUNC_W_S(mr_off + row_left);
            write_zero_vtx(vertex + 0x00u, lv, -5);
            write_zero_vtx(vertex + 0x10u, rv, -5);
            write_zero_vtx(vertex + 0x20u, lv, 5);
            write_zero_vtx(vertex + 0x30u, rv, 5);
            vertex += 0x40u;
        }
    }

    // Display list: the first eight markers, then a second vertex load for any beyond.
    u32 dl2 = static_cast<u32>(P<void>(nm::view::WidgetView(uw).display_list()).a);
    nm::view::GfxView(dl2)[0].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(dl2)[0].w1() = 0;
    nm::view::GfxView(dl2)[1].w0() = (s32)0xFCFFFFFFu;
    nm::view::GfxView(dl2)[1].w1() = (s32)0xFFFE793Cu;
    nm::view::GfxView(dl2)[2].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(dl2)[2].w1() = 0x504240;
    nm::view::GfxView(dl2)[3].w0() = 0x01020040;
    nm::view::GfxView(dl2)[3].w1() = native::os_virtual_to_physical(nm::view::WidgetView(uw).vertices());

    u32 gfx = dl2 + 0x20u;
    auto emit_quads = [&](s32 n) {
        s32 vd = 6;
        s32 vb = 2;
        s32 vc = 4;
        for (s32 q = 0; q < n; ++q) {
            s32 db = vd & 0xFF; vd += 8;
            s32 bb = vb & 0xFF; vb += 8;
            s32 cb = vc & 0xFF; vc += 8;
            s32 cs = cb << 8;
            nm::view::GfxView(gfx)[0].w0() = (((q * 8) & 0xFF) << 16) | cs | bb | 0x06000000;
            nm::view::GfxView(gfx)[0].w1() = (bb << 16) | cs | db;
            gfx += 8u;
        }
    };
    emit_quads(8);

    if (count >= 9) {
        s32 extra = (count * 4) - 0x20;
        nm::view::GfxView(gfx)[0].w0() = ((extra & 0xFF) << 12) | ((extra & 0x7F) * 2) | 0x01000000;
        nm::view::GfxView(gfx)[0].w1() = native::os_virtual_to_physical(nm::view::WidgetView(uw).vertices() + 0x200);
        gfx += 8u;
        emit_quads(count - 8);
    }

    nm::view::GfxView(gfx)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xDF000000u;
    nm::view::GfxView(gfx)[1].w1() = 0;
}

// func_80112FE0 (wrestler_state_66_pin_attacker)
// State 66: the attacker going for a pin. He walks round to the nearer side of the
// downed target, turns to face across him, rolls him over first if the target's
// flags_8a bit 0 is set, then drops into the cover and signals the target's record
// through its break flags.
void gwm_wrestler_state_66_pin_attacker(P<void> step) {
    u32 his_record = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his_record).phase());
    s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 p4 = (s32)(phase * 4u);
    if (phase >= 7u) {
        return;
    }

    auto advance_phase = [&]() {
        u32 np = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
        nm::view::WrestlerView(his_record).phase() = np;
    };
    auto start_and_advance = [&](s32 file, s32 mode) {
        native::ama_start_animation((s32)his_record, file, mode);
        advance_phase();
    };

    switch (phase) {
    // Phase 0: start walking (or the alternative animation when flags_8a bit 3 is set).
    case 0: {
        s32 b3 = nm::view::WrestlerView(his_record).flags_8a() & 8;
        s32 file;
        if (b3 != 0) {
            file = 0x2F8D;
        } else {
            s32 nf80 = nm::view::WrestlerView(his_record).flags_80() | 1;
            nm::view::WrestlerView(his_record).flags_80() = (u16)nf80;
            nm::view::WrestlerView(his_record).flags_8a() = (u16)(nm::view::WrestlerView(his_record).flags_8a() | 0x100u);
            file = native::cfg_pick_movement_file((s32)step.a, 0, 0);
        }
        start_and_advance(file, 3);
        break;
    }
    // Phase 1: pick the side he is on and work out the cover spot beside the target.
    case 1: {
        s32 side = native::gta_side_of_man(target_record, nm::view::WrestlerView(his_record).travel_angle());
        nm::view::WrestlerView(his_record).corner() = (s16)side;
        nm::Vec3f cover_off{
            *P<f32>(nm::addr::pin_cover_side_spot_x + (u32)((side << 16) >> 13)),
            0.0f,
            *P<f32>(nm::addr::pin_cover_side_spot_z + (u32)(nm::view::WrestlerView(his_record).corner() * 8)),
        };
        s32 c4 = nm::view::WrestlerView(his_record).corner() * 4;
        s32 wf = native::math_add_angles(*P<s32>(nm::addr::side_angles + (u32)c4), nm::view::WrestlerView((u32)target_record).facing());
        nm::view::WrestlerView(his_record).wanted_facing() = wf;
        s32 tf0 = nm::view::WrestlerView((u32)target_record).flags_8a() & 1;
        if (tf0 != 0) {
            cover_off.x = -cover_off.x;
            cover_off.z = -cover_off.z;
            nm::view::WrestlerView(his_record).wanted_facing() = native::math_add_angles(nm::view::WrestlerView(his_record).wanted_facing(), 0x800);
        }
        s32 tf2 = nm::view::WrestlerView((u32)target_record).facing();
        const nm::Vec3f origin = native::math_read_vec3((u32)target_record + 0xFCu);
        nm::Vec3f cover_pos{};
        native::math_rotate_offset_xz_native(&origin, cover_off, tf2, cover_pos);
        cover_pos.y = nm::view::WrestlerView(his_record).y();
        native::maf_walk_toward_spot_vec(step, cover_pos, 0);
        nm::view::WrestlerView(his_record).phase() = static_cast<u32>(nm::view::WrestlerView(his_record).phase()) + 1u;
        [[fallthrough]];
    }
    // Phase 2: walk to the spot and turn; once both are done, start getting down.
    case 2: {
        u16 f80 = nm::view::WrestlerView(his_record).flags_80();
        u16 f8a = nm::view::WrestlerView(his_record).flags_8a();
        nm::view::WrestlerView(his_record).flags_80() = (u16)(f80 | 1u);
        if ((f8a & 8u) == 0u) {
            nm::view::WrestlerView(his_record).flags_8a() = (u16)(f8a | 0x100u);
        }
        u32 pts = his_record + 0x264u;
        native::misc_push_out_of_walls_with_points((s32)his_record, target_record, 0x40800000, (s32)pts, 0xFFFFE);
        s32 wr = native::maf_walk_toward_spot((s32)step.a, 0, 1);
        s32 tang = nm::view::WrestlerView(his_record).wanted_facing();
        s32 tr = native::pmc_turn_toward((s32)his_record, tang, 0x71, 0);
        if ((wr + tr) == 2) {
            s32 b3 = nm::view::WrestlerView(his_record).flags_8a() & 8;
            if (b3 == 0) {
                start_and_advance(0x2F88, 2);
            } else {
                advance_phase();
            }
        }
        break;
    }
    // Phase 3: when ready, either roll the target over (then phase 4) or go to the cover.
    case 3: {
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        bool done = (left <= 0);
        if (!done) {
            u16 f8a = nm::view::WrestlerView(his_record).flags_8a();
            s32 b3 = f8a & 8;
            done = (b3 != 0);
        }
        if (done) {
            s32 tf0 = nm::view::WrestlerView((u32)target_record).flags_8a() & 1;
            if (tf0 != 0) {
                s32 c3 = nm::view::WrestlerView(his_record).corner();
                native::ama_start_animation((s32)his_record, (c3 * 2) + 0x3046, 0);
                s32 nbf = nm::view::WrestlerView((u32)target_record).break_flags() | 1;
                nm::view::WrestlerView((u32)target_record).break_flags() = (u16)nbf;
                advance_phase();
            } else {
                native::eng_set_phase((s32)his_record, 5);
            }
        }
        break;
    }
    // Phase 4: roll-over animation finished; restart the state from its first phase.
    case 4: {
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left <= 0) {
            native::eng_set_phase((s32)his_record, -1);
        }
        break;
    }
    // Phase 5: start the cover animation for this side.
    case 5: {
        nm::view::WrestlerView((u32)target_record).break_flags() = (u16)(nm::view::WrestlerView((u32)target_record).break_flags() | 2u);
        s32 c4 = nm::view::WrestlerView(his_record).corner();
        start_and_advance((c4 * 0xA) + 0x2FE0, 0);
        break;
    }
    // Phase 6: covering; flag the target on the last animation frame.
    case 6: {
        native::core_push_out_of_walls_carrying((s32)his_record, target_record, 0, 0x40800000, 0xFFFFE);
        native::maf_break_backstage_object_at_impact((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        s32 left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (left == 1) {
            s32 nbf = nm::view::WrestlerView((u32)target_record).break_flags() | 4;
            nm::view::WrestlerView((u32)target_record).break_flags() = (u16)nbf;
        }
        break;
    }
    }
}

// func_80137E40 (set_up_rumble_slots)
// Plays out a quick random simulation of a rumble-style match to seed the four slots'
// result records: over and over it picks a slot to be eliminated and another slot to get
// the credit, bumps the matching win / loss / bonus tallies (CPU or player side), and
// brings the next entrant into the emptied slot. Finally records each slot's last
// entrant and which slots still hold a listed entrant.
void gwm_set_up_rumble_slots(void) {
    s32 slot_entrants[4]{};
    s32 slot_cpu_flags[4]{};
    s32 eliminated_slot = 0;
    s32 winner_slot = 0;

    // Start from the saved opening entrants; slots with no controller count as CPU.
    for (u32 i = 0; i < 4u; ++i) {
        slot_entrants[i] = *P<s32>(nm::addr::rumble_sim_start_entrants + i * 4u);
        slot_cpu_flags[i] = *P<s32>(nm::addr::rumble_sim_start_cpu_flags + i * 4u);
    }

    native::mem_zero_bytes((s32)nm::addr::slot_result_records, 0x70);

    for (u32 i = 0; i < 4u; ++i) {
        if (*P<s32>(nm::addr::match_slot_controllers + i * 4u) == 0) {
            slot_cpu_flags[i] = 1;
        }
    }

    auto rand_mod4 = [&]() -> s32 {
        s32 r = native::math_next_random();
        s32 adj = (r < 0) ? (r + 3) : r;
        return r - ((adj >> 2) * 4);
    };

    // One elimination per pass until every entrant has come in.
    s32 next_entrant = 4;
    if (nm::entrant_list_count() + 3 > 4) {
        do {
            eliminated_slot = (eliminated_slot + rand_mod4()) & 3;
            while (slot_entrants[eliminated_slot] >= nm::entrant_list_count()) {
                eliminated_slot = (eliminated_slot + rand_mod4()) & 3;
            }
            do {
                winner_slot = (winner_slot + rand_mod4()) & 3;
            } while (winner_slot == eliminated_slot);

            // Credit the winner's slot: beat count, result record and a bonus tally.
            u32 beat_base = (slot_cpu_flags[winner_slot] != 0) ? nm::addr::slot_tally_cpu_beat_slots : nm::addr::slot_tally_player_beat_slots;
            u32 beat_addr = beat_base + (u32)(winner_slot * 0x1C) + (u32)eliminated_slot;
            *P<u8>(beat_addr) = (u8)(*P<u8>(beat_addr) + 1u);

            u32 off3 = (u32)(winner_slot * 0x1C);
            u32 rec3 = nm::addr::slot_result_records + off3;
            u32 bonus_base;
            bool do_rand_bonus = false;
            if (slot_cpu_flags[winner_slot] != 0) {
                u8 cnt = *P<u8>(nm::addr::slot_tally_cpu_count + off3);
                *P<s8>(nm::addr::match_slot_record_cpu_ran + off3) = 1;
                nm::view::AppearanceView(rec3).ring_attire() = (s8)(cnt + 1u);
                bonus_base = nm::addr::match_cpu_bonus_count_1 + off3;
                if (slot_entrants[winner_slot] >= nm::entrant_list_count()) {
                    nm::view::AppearanceView(rec3).left_knee() = (s8)(*P<u8>(nm::addr::match_cpu_bonus_count_4_extra + off3) + 1u);
                } else {
                    do_rand_bonus = true;
                }
            } else {
                u8 rat = *P<u8>(nm::addr::match_rating + off3);
                *P<s8>(nm::addr::slot_result_records + off3) = 1;
                nm::view::AppearanceView(rec3).left_knee_colour() = (s8)(rat + 1u);
                bonus_base = nm::addr::match_bonus_count_1 + off3;
                if (slot_entrants[winner_slot] >= nm::entrant_list_count()) {
                    nm::view::AppearanceView(rec3).right_elbow_colour() = (s8)(*P<u8>(nm::addr::match_bonus_count_4_extra + off3) + 1u);
                } else {
                    do_rand_bonus = true;
                }
            }
            if (do_rand_bonus) {
                u32 baddr = bonus_base + (u32)rand_mod4();
                *P<u8>(baddr) = (u8)(*P<u8>(baddr) + 1u);
            }

            // Charge the loss to the eliminated slot.
            u32 off2 = (u32)(eliminated_slot * 0x1C);
            if (slot_cpu_flags[eliminated_slot] != 0) {
                u8 loss = *P<u8>(nm::addr::slot_tally_cpu_losses + off2);
                *P<s8>(nm::addr::match_slot_record_cpu_ran + off2) = 1;
                nm::view::SlotResultRecView(nm::addr::slot_result_records + off2).b3() = (s8)(loss + 1u);
            } else {
                u8 loss = *P<u8>(nm::addr::slot_tally_player_losses + off2);
                *P<s8>(nm::addr::slot_result_records + off2) = 1;
                nm::view::SlotResultRecView(nm::addr::slot_result_records + off2).b17() = (s8)(loss + 1u);
            }

            // One time in four the replacement swaps between CPU and player control.
            if ((native::math_next_random() & 3) == 0) {
                slot_cpu_flags[eliminated_slot] = slot_cpu_flags[eliminated_slot] ^ 1;
            }
            slot_entrants[eliminated_slot] = next_entrant;
            next_entrant += 1;
        } while (next_entrant < (nm::entrant_list_count() + 3));
    }

    // Final entrant per slot: from the team sizes if set, otherwise the last four listed.
    if (nm::ref<u8>(nm::addr::team_sizes) != 0u) {
        s32 acc = 0;
        for (s32 j = 0; j < 4; ++j) {
            acc += (s32)*P<u8>(nm::addr::team_sizes + (u32)j);
            *P<s32>(nm::addr::slot_result_entrant + (u32)(j * 0x1C)) = acc - 1;
        }
    } else {
        s32 elc = nm::entrant_list_count();
        for (s32 j = 0; j < 4; ++j) {
            *P<s32>(nm::addr::slot_result_entrant + (u32)(j * 0x1C)) = elc + (j - 4);
        }
    }

    s32 elc3 = nm::entrant_list_count();
    for (s32 k = 0; k < 4; ++k) {
        if (slot_entrants[k] < elc3) {
            nm::match_result_bits() = 1 << k;
        }
    }
}

// func_800F5770 (ai_choose_help_for_partner)
// CPU chooser for the man not directly in the action: decides whether and how to help
// his partner, based on where the partner is (place code), the tag state bits, what the
// target is doing and how worn the partner is. Options include running in to attack,
// switching target, breaking up a pin, or moving in / out of the ring to reach him.
// Returns 1 when a plan (or target switch) was chosen, 0 to let other choosers decide.
s32 gwm_ai_choose_help_for_partner(void) {
    s32 bprq = native::phys_body_point_ring_quadrant((s32)nm::ref<u32>(nm::addr::ai_partner_now));
    s32 qv = native::math_quadrant_of_vector((s32)nm::ref<u32>(nm::addr::ai_partner_now) + 0x120);
    s32 place_code = native::ai_place_quadrant_code((s32)nm::view::WrestlerView(nm::ai_partner_now()).area_bits(), bprq, qv);

    auto pick_1_or_6 = [&]() -> s32 {
        s32 p = (native::core_chance_in_1000(0x1F4) == 0) ? 1 : 6;
        native::ai_set_plan(p);
        return 1;
    };

    // Partner in place codes 2-4: help according to the tag bits and the target's state.
    if (place_code != 1) {
        if (place_code < 2 || place_code >= 5) {
            return 0;
        }
        u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        u16 tb = nm::view::WrestlerView(w2).tag_bits();
        if ((tb & 0xC0u) == 0u) {
            return 0;
        }
        if ((tb & 0x40u) != 0u) {
            u32 part = nm::ref<u32>(nm::addr::ai_partner_now);
            s32 st = nm::view::WrestlerView(part).state();
            if (st == 0x7F || st == 0x81) {
                return 0;
            }
            if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 0x80u) != 0u) {
                if (place_code == 4) {
                    native::ai_set_plan(0x28);
                } else {
                    native::ai_press_c_right_when_free();
                }
                return 1;
            }
            if (place_code == 2) {
                u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
                if ((nm::view::AiRecordView(ar).place_bits() & 0x101u) != 0u) {
                    if (nm::f64_170_6() < (f64)nm::view::AiRecordView(ar).target_distance()) {
                        s32 ang = native::math_angle_to((s32)(w2 + 0x120u), (s32)(part + 0x120u));
                        s32 diff = native::math_angle_difference(ang, nm::view::AiRecordView(nm::ai_record_now()).heading());
                        if (native::math_iabs(diff) < 0x200) {
                            native::ai_set_plan(0x29);
                        } else {
                            native::gcf_ai_choose_running_attack_plan(1);
                        }
                        return 1;
                    }
                    return pick_1_or_6();
                }
                native::ai_set_plan(static_cast<s32>((native::core_chance_in_1000(0x28A) != 0) ? 0x27 : 0x29));
                return 1;
            }
            if (place_code == 4 && nm::view::AiRecordView(nm::ai_record_now()).own_vector_quadrant() != qv) {
                native::ai_set_plan(0x28);
                return 1;
            }
            u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
            if ((nm::view::AiRecordView(ar2).place_bits() & 0x100u) != 0u) {
                if (nm::f64_170_7() < (f64)nm::view::AiRecordView(ar2).target_distance()) {
                    native::gcf_ai_choose_running_attack_plan(1);
                    return 1;
                }
                return pick_1_or_6();
            }
            native::ai_set_plan(static_cast<s32>((native::core_chance_in_1000(0x1F4) != 0) ? 0x27 : 0x29));
            return 1;
        }
        if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 0x40u) != 0u) {
            if (place_code == 4) {
                native::ai_set_plan(0x28);
                return 1;
            }
            if (nm::f64_170_8() < (f64)nm::view::AiRecordView(nm::ai_record_now()).target_distance()) {
                f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(nm::ref<u32>(nm::addr::ai_other_man) + 0x120u));
                bool ok = !((f64)dist < nm::f64_130_5());
                if (!ok) {
                    s32 ang2 = native::math_angle_to((s32)nm::addr::ai_own_x, (s32)(nm::ref<u32>(nm::addr::ai_other_man) + 0x120u));
                    s32 diff2 = native::math_angle_difference(ang2, nm::view::AiRecordView(nm::ai_record_now()).heading());
                    ok = (native::math_iabs(diff2) >= 0x200);
                }
                if (ok) {
                    native::ai_set_plan(0x44);
                    return 1;
                }
            }
            native::ai_set_plan(6);
            return 1;
        }
        native::ai_press_c_right_when_free();
        return 1;
    }

    // Partner in place code 1: only step in when his stamina or spirit is low.
    if (nm::view::WrestlerView(nm::ai_partner_now()).stamina() >= 0x40 &&
        nm::view::WrestlerView(nm::ai_partner()).stamina() >= 0x40) {
        return 0;
    }

    // Partner is pinning and the others are positioned for it: plan 0x76.
    u32 w5 = 0;
    bool have_w5 = false;
    if ((nm::view::AiRecordView(nm::ai_record_now()).ai_flags() & 0x20u) != 0u &&
        native::pmc_non_legal_man_free_to_act((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) == 0 &&
        native::ai_partner_is_pinning() != 0) {
        w5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(w5).area_bits() & 2u) != 0u) {
            bool own_ok = ((static_cast<u16>(nm::view::WrestlerView(w5).slot()) & 2u) != 0u)
                ? ((nm::view::WrestlerView(w5).zone_index() & 2) == 0)
                : ((nm::view::WrestlerView(w5).zone_index() & 2) != 0);
            if (own_ok) {
                u32 v1 = nm::ref<u32>(nm::addr::ai_target_now);
                if ((nm::view::WrestlerView(v1).control_flags() & 0x10u) != 0u) {
                    v1 = nm::ref<u32>(nm::addr::ai_other_man);
                }
                if ((nm::view::WrestlerView(v1).area_bits() & 2u) != 0u) {
                    bool v1_ok = ((static_cast<u16>(nm::view::WrestlerView(v1).slot()) & 2u) != 0u)
                        ? ((nm::view::WrestlerView(v1).zone_index() & 2) == 0)
                        : ((nm::view::WrestlerView(v1).zone_index() & 2) != 0);
                    if (v1_ok) {
                        native::ai_set_plan(0x76);
                        return 1;
                    }
                }
            }
        } else {
            have_w5 = true;
        }
    }

    if (!have_w5) {
        w5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    }

    if ((nm::view::WrestlerView(w5).tag_bits() & 0xC0u) == 0u) {
        return 0;
    }
    if ((nm::view::AiRecordView(nm::ai_record_now()).ai_flags() & 0x20u) != 0u &&
        native::pmc_non_legal_man_free_to_act((s32)nm::view::WrestlerView(w5).slot()) == 0) {
        return 0;
    }

    // Otherwise attack, switch target, or travel to wherever the partner is.
    u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w4).tag_bits() & 0x40u) != 0u) {
        if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 0xC0u) == 0u) {
            u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
            if ((nm::view::AiRecordView(ar3).place_bits() & 1u) != 0u) {
                if (nm::f64_170_9() < (f64)nm::view::AiRecordView(ar3).target_distance()) {
                    native::gcf_ai_choose_running_attack_plan(1);
                    return 1;
                }
                s32 p = (native::core_chance_in_1000(0x1F4) != 0) ? 6 : 1;
                native::ai_set_plan(p);
                return 1;
            }
        } else if ((nm::view::WrestlerView(w4).area_bits() & nm::view::WrestlerView(nm::ai_other_man()).area_bits() & 1u) != 0u) {
            native::ai_press_c_right_when_free();
            return 1;
        }
    }

    if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 0xC0u) == 0u) {
        native::ai_press_c_right_when_free();
        return 1;
    }
    u16 pab = nm::view::WrestlerView(nm::ai_partner_now()).area_bits();
    if ((pab & 1u) != 0u) {
        s32 p = ((nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 4u) != 0u) ? 0x22 : 0x21;
        native::ai_set_plan(p);
        return 1;
    }
    if ((nm::match_rules() & 0x4000) != 0 && (pab & 4u) != 0u) {
        u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        u16 ab = nm::view::WrestlerView(w3).area_bits();
        s32 p;
        if ((ab & 1u) != 0u) {
            p = 0x24;
        } else if ((ab & 2u) != 0u) {
            p = ((qv ^ 2) == nm::view::WrestlerView(w3).zone_index()) ? 0x21 : 0x23;
        } else {
            p = 0x22;
        }
        native::ai_set_plan(p);
        return 1;
    }
    return 0;
}


// func_80102660 (ai_plan_31_mash_by_situation)
// CPU plan 31: button mashing while caught in something. Step 0 works out a D-pad
// direction toward the target when in state 73; step 1 then, for the situations that can
// be mashed out of, presses A/B/L/R with a chance scaled by skill and mash rate, and
// drops back to plan 0 once the situation no longer applies.
void gwm_ai_plan_31_mash_by_situation(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();

    // Step 0: in state 73, choose left/right or up/down toward the target by side.
    if (plan_step == 0) {
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if (nm::view::WrestlerView(w).state() == 0x49) {
            s32 q = nm::view::AiRecordView(ai_record).own_vector_quadrant();
            if (q == 0 || q == 2) {
                if (q == 2) {
                }
                if (nm::ai_target_x() < nm::ai_own_x()) {
                    nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x100u;
                } else {
                    nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x200;
                }
            } else if (q == 1 || q == 3) {
                if (q == 3) {
                }
                if (nm::ai_target_z() < nm::ai_own_z()) {
                    nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x800u;
                } else {
                    nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x400;
                }
            } else if (q >= 2) {
            }
        }
        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 nps = nm::view::AiRecordView(ar3).plan_step() + 1;
        nm::view::AiRecordView(ar3).plan_step() = nps;
        return;
    }

    // Step 1: mash while the situation lasts.
    if (plan_step != 1) {
        return;
    }

    s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
    u32 os_m7 = (u32)(own_sit - 7);
    s32 os_t4 = (s32)(os_m7 * 4u);
    if (os_m7 >= 0x37u) {
        native::ai_set_plan(0);
        return;
    }

    // One mash attempt: hold the chosen direction if the target is pushing this side,
    // then roll for a press. Mid difficulties always press when well behind on stamina
    // against a target with control flag 8.
    auto run_mash = [&]() {
        u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 st2 = nm::view::WrestlerView(w2).state();
        u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
        if (st2 == 0x49) {
            u32 w5 = nm::ref<u32>(nm::addr::ai_target_now);
            s32 q = nm::view::AiRecordView(ar5).own_vector_quadrant();
            u16 asb = nm::view::WrestlerView(w5).apron_stick_bits();
            u16 ssb = *P<u16>(nm::addr::side_stick_bits + (u32)(q * 2));
            s32 hit = ssb & asb;
            if (hit != 0) {
                u16 bb = nm::view::AiRecordView(ar5).built_buttons();
                nm::view::AiRecordView(ar5).buttons_held() = bb;
                ar5 = nm::ref<u32>(nm::addr::ai_record_now);
            }
        }
        f32 rate = native::ai_mash_rate((s32)ar5);
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 diff = nm::view::AiRecordView(ar4).difficulty();
        s32 chance = LIFT_TRUNC_W_S((f32)nm::view::AiRecordView(ar4).skill_chance() * rate);
        s32 lt5 = (diff < 5) ? 1 : 0;
        if (diff < 7 && lt5 == 0) {
            u32 w3 = nm::ref<u32>(nm::addr::ai_target_now);
            s32 cf3 = nm::view::WrestlerView(w3).control_flags() & 8;
            if (cf3 != 0) {
                s32 delta = nm::view::AiRecordView(ar4).target_stamina_estimate() - nm::view::AiRecordView(ar4).own_stamina_estimate();
                s32 lt41 = (delta < 0x29) ? 1 : 0;
                if (lt41 == 0) {
                    chance = 0x3E8;
                }
            }
        }
        if (native::core_chance_in_1000(chance) != 0) {
            nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = (s16)0xC030;
        } else {
        }
    };

    switch (own_sit) {
    case 0x7:
    case 0xF:
    case 0x14:
    case 0x26:
    case 0x28:
    case 0x3B:
    case 0x3C:
        run_mash();
        break;
    case 0x3D: {
        u32 w4 = nm::ref<u32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(w4).area_bits() & 0x400u) == 0u) {
            native::ai_set_plan(0);
            return;
        }
        s32 st = nm::view::WrestlerView(w4).state();
        if (st == 0xC6) {
            u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 lt51 = (nm::view::AiRecordView(ar2).own_spirit_estimate() < 0x33) ? 1 : 0;
            if (lt51 != 0) {
                run_mash();
            } else {
                native::ai_set_plan(0);
            }
        } else {
            if (st == 0xC7) {
                native::ai_set_plan(0);
            } else {
                run_mash();
            }
        }
        break;
    }
    default:
        native::ai_set_plan(0);
        break;
    }
}

// func_80104860 (ai_plan_47_timed_r)
// CPU plan 47: a single timed R press against an incoming move (target situations 8,
// 0x19 and 0x1A). Step 0 notes how long the target's move has left and which of his body
// points to watch; step 1 counts down and presses R at the end, waiting extra frames
// while those points are all still well above; step 2 waits for the result to finish.
void gwm_ai_plan_47_timed_r(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();

    // Step 1: count down, then press R (or keep waiting while the target is still high).
    auto run_step_1 = [&]() {
        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
        u32 w4 = nm::ref<u32>(nm::addr::ai_target_now);
        s32 sc_m1 = nm::view::AiRecordView(ar3).step_counter() - 1;
        s32 ts2 = nm::view::AiRecordView(ar3).target_situation();
        nm::view::AiRecordView(ar3).step_counter() = sc_m1;
        if (ts2 == 8) {
            if (sc_m1 <= 0) {
                s32 nps = nm::view::AiRecordView(ar3).plan_step() + 1;
                nm::view::AiRecordView(ar3).buttons_held() = 0x10;
                nm::view::AiRecordView(ar3).plan_step() = nps;
            }
            return;
        }
        s32 lt8 = (ts2 < 8) ? 1 : 0;
        s32 lt27 = (ts2 < 0x1B) ? 1 : 0;
        if (lt8 != 0) {
            native::ai_set_plan(0);
            return;
        }
        s32 lt25 = (ts2 < 0x19) ? 1 : 0;
        if (lt27 == 0 || lt25 != 0) {
            native::ai_set_plan(0);
            return;
        }
        if (sc_m1 > 0) {
            return;
        }
        s32 cnt = nm::view::AiRecordView(ar3).plan_counter_9a();
        s32 high_parts_count = 0;
        if (cnt > 0) {
            u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            f64 d50 = nm::f64_50_8();
            f32 wf154 = nm::view::WrestlerView(w2).speed_154();
            s32 k = 0;
            for (;;) {
                s32 off = (s32)nm::view::AiRecordView(ar3).body_point_at(k) * 0xC;
                f32 tf0 = nm::ref<f32>((w4 + 0x118u) + static_cast<u32>(off));
                if (d50 < (f64)(tf0 - wf154)) {
                    high_parts_count += 1;
                }
                k += 1;
                if (k < cnt) {
                } else {
                    break;
                }
            }
        }
        u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
        if (high_parts_count == nm::view::AiRecordView(ar2).plan_counter_9a()) {
            s32 nsc = nm::view::AiRecordView(ar2).step_counter() + 1;
            nm::view::AiRecordView(ar2).step_counter() = nsc;
        } else {
            s32 nps = nm::view::AiRecordView(ar2).plan_step() + 1;
            nm::view::AiRecordView(ar2).buttons_held() = 0x10;
            nm::view::AiRecordView(ar2).plan_step() = nps;
        }
    };

    if (plan_step == 1) {
        run_step_1();
        return;
    }

    // Step 2: done once own situation is no longer 0xE.
    if (plan_step >= 2) {
        if (plan_step == 2 && nm::view::AiRecordView(ai_record).own_situation() != 0xE) {
            native::ai_set_plan(0);
        }
        return;
    }

    if (plan_step != 0) {
        return;
    }

    // Step 0: only for the right target situations (0x1A also needs a listed state/phase).
    s32 tsit = nm::view::AiRecordView(ai_record).target_situation();
    s32 ts_lt_26 = (tsit < 0x1A) ? 1 : 0;
    bool enter_20 = false;
    if (tsit == 0x19) {
        enter_20 = true;
    } else if (ts_lt_26 != 0) {
        if (tsit != 8) {
            native::ai_set_plan(0);
            return;
        }
        enter_20 = true;
    } else {
        if (tsit != 0x1A) {
            native::ai_set_plan(0);
            return;
        }
        u32 w = nm::ref<u32>(nm::addr::ai_target_now);
        s32 st = nm::view::WrestlerView(w).state();
        s32 i = 0;
        u32 off = 0;
        for (;;) {
            if (st == *P<s16>(nm::addr::ai_timed_r_dive_state_phases + off)) {
                s32 want_p = *P<s16>(nm::addr::ai_timed_r_dive_state_phases_0_phase + off);
                if (nm::view::WrestlerView(w).phase() == want_p) {
                    break;
                }
            }
            i += 1;
            s32 lt6 = (i < 6) ? 1 : 0;
            off += 4u;
            if (lt6 == 0) {
                break;
            }
        }
        if (i != 6) {
            enter_20 = true;
        }
    }

    // Set the timer from the target's move and copy its body-point list (code 0x14
    // expands to points 9 and 0x11), then run step 1 straight away.
    if (enter_20) {
        s32 nsc = native::sls_ai_frames_left_in_target_move();
        u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ar6).step_counter() = nsc;
        nm::view::AiRecordView(ar6).plan_counter_9a() = 0;
        for (s32 j = 0; j < 3; ++j) {
            u32 w3 = nm::ref<u32>(nm::addr::ai_target_now);
            u32 mr = static_cast<u32>(P<void>(nm::view::WrestlerView(w3).move_record()).a);
            s8 b = *P<s8>(mr + (u32)j + 0xDu);
            if (b == 0x14) {
                u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar4).body_point_at(nm::view::AiRecordView(ar4).plan_counter_9a()) = 9;
                u32 ar7 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 c1 = (s32)(s16)((u32)static_cast<u16>(nm::view::AiRecordView(ar7).plan_counter_9a()) + 1u);
                nm::view::AiRecordView(ar7).plan_counter_9a() = (s16)c1;
                nm::view::AiRecordView(ar7).body_point_at(c1) = 0x11;
            } else {
                u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(ar5).body_point_at(nm::view::AiRecordView(ar5).plan_counter_9a()) = b;
            }
            u32 ar8 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ar8).plan_counter_9a() = (s16)((u32)static_cast<u16>(nm::view::AiRecordView(ar8).plan_counter_9a()) + 1u);
        }
        u32 ar9 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 nps = nm::view::AiRecordView(ar9).plan_step() + 1;
        nm::view::AiRecordView(ar9).plan_step() = nps;
        run_step_1();
    }
}

// func_800F1EA4 (ai_choose_by_target_situation)
// CPU chooser keyed on what the target is doing. Split by whether the target is near
// or far (estimate against 170): each half first handles the held_flags bit 0 case for
// personalities 2/3, then switches on the target's situation to answer strikes and
// grapples, go after a downed or rising man, use a special, or fall back to plan tables.
void gwm_ai_choose_by_target_situation(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    // Target near.
    if ((f64)nm::view::AiRecordView(ai).estimate_of_68() < nm::f64_170_4()) {
        if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) != 0u) {
            s8 pers = nm::ai_personality();
            if (pers == 3 || (pers == 2 && (nm::view::AiRecordView(ai).place_bits() & 0x100u) != 0u)) {
                if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 1u) == 0u) {
                    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
                        u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
                        if (nm::view::AiRecordView(ar).target_situation() == 0xF) {
                            native::ai_set_plan(((nm::view::AiRecordView(ar).reach_distance() < nm::view::AiRecordView(ar).target_distance()) ? 0x30 : 0x16));
                            return;
                        }
                        native::ai_set_plan(static_cast<s32>((native::core_chance_in_1000(0x2BC) != 0) ? 9 : 6));
                        return;
                    }
                    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
                        native::ai_set_plan(0x29);
                        return;
                    }
                }
                native::ai_set_plan(0x20);
                return;
            }
        }

        // Choose by the target's situation.
        s32 sit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
        switch (sit) {
        case 2:
            break;
        case 24:
            native::ai_use_special_or_pick();
            return;
        case 18:
            native::ai_use_special_or_pick_c();
            return;
        case 17:
            native::ai_use_special_or_pick_b();
            return;
        case 45:
            native::ai_set_plan(0x20);
            return;
        case 15:
            native::sls_ai_choose_at_lying_target();
            return;
        case 16:
        case 19:
        case 22:
        case 23:
            native::ai_choose_at_rising_target();
            return;
        case 8:
        case 11: {
            u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 chance = nm::view::AiRecordView(ar3).skill_chance();
            if (nm::view::AiRecordView(ar3).target_situation() == 0xB) {
                f64 sc = ((nm::view::WrestlerView(nm::ai_target_now()).grab_flags() & 0x44) != 0)
                    ? nm::f64_1p2_4()
                    : nm::f64_0p8_4();
                chance = LIFT_TRUNC_W_D((f64)chance * sc);
            }
            if (native::core_chance_in_1000(chance) != 0) {
                if (nm::view::AiRecordView(nm::ai_record_now()).target_situation() != 0xB) {
                    native::caa_ai_answer_target_strike();
                } else {
                    native::ama_ai_answer_target_grapple();
                }
                return;
            }
            if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
                native::ai_pick_plan_from_table((s32)nm::addr::ai_target_situation_skill_plan_table);
                return;
            }
            native::ai_set_plan(0x29);
            return;
        }
        default:
            if ((nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 2u) != 0u) {
                native::ai_pick_plan_from_table((s32)nm::addr::ai_on_apron_plan_table);
                return;
            }
            if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 1u) == 0u) {
                native::gea_ai_choose_at_target_near();
                return;
            }
            native::ai_set_plan(0x20);
            return;
        }
        return;
    }

    // Target far: if he is tied up (flags_80 bit 0), just plan 0x20 or 0x30.
    if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 1u) != 0u) {
        native::ai_set_plan(((native::core_chance_in_1000(nm::view::AiRecordView(ai).skill_chance()) == 0) ? 0x20 : 0x30));
        return;
    }

    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) != 0u) {
        s8 pers = nm::ai_personality();
        if (pers == 3 || (pers == 2 && (nm::view::AiRecordView(ai).place_bits() & 0x100u) != 0u)) {
            u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
            if (nm::view::AiRecordView(ar2).target_situation() == 0xF) {
                native::ai_set_plan(0x30);
                return;
            }
            if (native::core_chance_in_1000(nm::view::AiRecordView(ar2).skill_chance()) != 0) {
                native::ai_set_plan(0xA);
                return;
            }
            native::ai_pick_plan_from_table((s32)nm::addr::ai_target_far_plan_table);
            return;
        }
    }

    // Far fallback: a small chance of a running attack, otherwise the far plan tables.
    auto fallback_far = [&]() {
        if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0 &&
            native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_target_far_running_chances + (u32)(nm::ai_chance_index() * 2))) != 0 &&
            native::core_chance_in_1000(0x64) != 0) {
            native::gcf_ai_choose_running_attack_plan(1);
            return;
        }
        s32 tbl = ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 6u) != 0u) ? (s32)nm::addr::ai_target_far_meter_plan_table : (s32)nm::addr::ai_target_far_plan_table;
        native::ai_pick_plan_from_table(tbl);
    };

    // Skill roll passed: choose by the target's situation; otherwise use the fallback.
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
        s32 sit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
        switch (sit) {
        case 2:
            break;
        case 15:
        case 16:
        case 19: {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(w).meter_flags() & 2u) != 0u) {
                native::ai_set_plan(0x32);
                return;
            }
            if ((nm::view::WrestlerView(w).area_bits() & 1u) == 0u || native::gam_ai_choose_at_down_target_far() == 0) {
                native::ai_set_plan(0x30);
                fallback_far();
            }
            break;
        }
        case 17:
        case 22:
        case 23:
            native::ai_use_special_or_pick_b();
            return;
        case 18:
            native::ai_use_special_or_pick_c();
            return;
        case 24:
            native::ai_use_special_or_pick();
            return;
        case 8:
        case 11: {
            u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 chance = nm::view::AiRecordView(ar4).skill_chance();
            if (nm::view::AiRecordView(ar4).target_situation() == 0xB) {
                f64 sc = ((nm::view::WrestlerView(nm::ai_target_now()).grab_flags() & 0x44) != 0)
                    ? nm::f64_1p2_5()
                    : nm::f64_0p8_5();
                chance = LIFT_TRUNC_W_D((f64)chance * sc);
            }
            if (native::core_chance_in_1000(chance) != 0) {
                if (nm::view::AiRecordView(nm::ai_record_now()).target_situation() == 0xB) {
                    native::ama_ai_answer_target_grapple();
                } else {
                    native::caa_ai_answer_target_strike();
                }
                return;
            }
            [[fallthrough]];
        }
        default:
            if ((nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 2u) != 0u) {
                native::ai_pick_plan_from_table((s32)nm::addr::ai_on_apron_plan_table);
                return;
            }
            fallback_far();
            break;
        }
    } else {
        fallback_far();
    }
}

// func_80103690 (ai_plan_37_attack_man_outside)
// CPU plan 37 (and the plans sharing this routine): attack a man outside from inside
// the ring. Step 0 walks to the ropes on the target's side, step 1 slides along them
// until level with him, step 2 presses A toward that side, and step 3 waits for the
// resulting move (own situation 0x1A) to finish. Gives up if the positions stop fitting.
void gwm_ai_plan_37_attack_man_outside(void) {
    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan = nm::view::AiRecordView(ar2).plan();
    // Preconditions: own area bit 0 set, and for plan 0x25 the target's area bit 2 too.
    if (plan == 0x25) {
        u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 ab0 = nm::view::WrestlerView(w4).area_bits() & 1;
        if (ab0 == 0) {
            native::ai_set_plan(0);
            return;
        }
        u32 w2 = nm::ref<u32>(nm::addr::ai_target_now);
        s32 ab2 = nm::view::WrestlerView(w2).area_bits() & 4;
        if (ab2 == 0) {
            native::ai_set_plan(0);
            return;
        }
        s32 cf4 = nm::view::WrestlerView(w4).control_flags() & 0x10;
        if (cf4 != 0) {
            s32 msb0 = nm::match_scene_bits() & 1;
            if (msb0 != 0) {
                s32 lt4 = (nm::taking_part_count() < 4) ? 1 : 0;
                if (lt4 != 0) {
                    native::ai_set_plan(0);
                    return;
                }
            }
        }
    } else {
        u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 ab0 = nm::view::WrestlerView(w3).area_bits() & 1;
        if (ab0 == 0) {
            native::ai_set_plan(0);
            return;
        }
    }

    // The target must still be within the floor area this plan can reach.
    f32 tx = nm::ai_target_x();
    f64 d230 = nm::f64_230_5();
    f32 mag = native::misc_abs_float(tx);
    bool in_range = !(d230 < (f64)mag);
    if (!in_range) {
        f32 tz = nm::ai_target_z();
        in_range = !(d230 < (f64)native::misc_abs_float(tz));
    }
    if (in_range) {
        f32 tz2 = nm::ai_target_z();
        f64 d530 = nm::f64_530_5();
        in_range = !(d530 < (f64)tz2);
    }
    if (!in_range) {
        native::ai_set_plan(0);
        return;
    }

    u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
    s32 step = nm::view::AiRecordView(ar).plan_step();
    s32 step_lt_2 = (step < 2) ? 1 : 0;

    // Step 1: on the same side as the target; shuffle along until within 30 of him.
    if (step == 1) {
        s32 os = nm::view::AiRecordView(ar).own_situation();
        if (os != 1) {
            native::ai_set_plan(0);
            return;
        }
        s32 q = nm::view::AiRecordView(ar).own_vector_quadrant();
        if (q != nm::view::AiRecordView(ar).target_vector_quadrant()) {
            native::ai_set_plan(0);
            return;
        }
        if (nm::view::AiRecordView(ar).target_situation() == 0x30) {
            native::ai_set_plan(0);
            return;
        }
        s32 q_lt_2 = (q < 2) ? 1 : 0;
        bool advance_step = false;
        if (q == 0 || q == 2) {
            if (q == 2) {
            }
            f32 dx = nm::ai_own_x() - nm::ai_target_x();
            f32 mag2 = native::misc_abs_float(dx);
            if ((f64)mag2 < nm::f64_30_3()) {
                advance_step = true;
            } else {
                if (nm::ai_target_x() < nm::ai_own_x()) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x200u;
                } else {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x100;
                }
            }
        } else if (q == 1 || q == 3) {
            if (q == 3) {
            }
            f32 dz = nm::ai_own_z() - nm::ai_target_z();
            f32 mag3 = native::misc_abs_float(dz);
            if ((f64)mag3 < nm::f64_30_4()) {
                advance_step = true;
            } else {
                if (nm::ai_target_z() < nm::ai_own_z()) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x400u;
                } else {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x800;
                }
            }
        } else if (q >= 2) {
        }
        if (advance_step) {
            u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 nps = nm::view::AiRecordView(ar5).plan_step() + 1;
            nm::view::AiRecordView(ar5).plan_step() = nps;
        }
        return;
    }

    // Step 0: head toward the target until pressed against the ropes on his side.
    if (step_lt_2 != 0) {
        if (step == 0) {
            s32 os = nm::view::AiRecordView(ar).own_situation();
            if (os != 1) {
                native::ai_set_plan(0);
                return;
            }
            s32 bh = native::ctrl_ai_dpad_toward_target();
            u32 arn = nm::ref<u32>(nm::addr::ai_record_now);
            u32 w5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            nm::view::AiRecordView(arn).buttons_held() = (u16)bh;
            u16 asb = nm::view::WrestlerView(w5).apron_stick_bits();
            s32 low = asb & 0xF00;
            if (low != 0) {
                s32 tvq = nm::view::AiRecordView(arn).target_vector_quadrant();
                s32 hit = *P<u16>(nm::addr::side_stick_bits + (u32)(tvq * 2)) & asb;
                if (hit != 0) {
                    s32 nps = nm::view::AiRecordView(arn).plan_step() + 1;
                    nm::view::AiRecordView(arn).plan_step() = nps;
                } else {
                    native::ai_set_plan(0);
                }
            }
        }
        return;
    }

    // Step 2: press A with the stick toward that side; step 3: wait for the move to end.
    if (step == 2) {
        s32 os = nm::view::AiRecordView(ar).own_situation();
        if (os == 1) {
            u32 w = nm::ref<u32>(nm::addr::ai_target_now);
            s32 f80_0 = nm::view::WrestlerView(w).flags_80() & 1;
            if (f80_0 == 0) {
                u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)(nm::view::AiRecordView(ar).target_vector_quadrant() * 2));
                nm::view::AiRecordView(ar).buttons_pressed() = (s16)0x8000;
                nm::view::AiRecordView(ar).buttons_held() = stick;
            }
        } else {
            if (os == 0x1A) {
                nm::view::AiRecordView(ar).plan_step() = 3;
            } else {
                native::ai_set_plan(0);
            }
        }
    } else {
        if (step == 3 && nm::view::AiRecordView(ar).own_situation() != 0x1A) {
            native::ai_set_plan(0);
        }
    }
}

// func_8013BB54 (make_shaded_box_widget)
// Builds a plain rectangle widget of `width` x `height` centred on (x, y), with one
// colour per corner so it can be shaded. A size of 1 gives a one-pixel line from the
// origin. Linked under `parent` or after a sibling like the other makers.
void gwm_make_shaded_box_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, P<void> colours, s32 parent, s32 after) {

    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    // Link into the widget tree.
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
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    u32 dl = static_cast<u32>(P<void>(nm::view::WidgetView(uw).display_list()).a);
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    if (nm::view::WidgetView(uw).vertex_count() < 4) {
        s32 verts = nm::view::WidgetView(uw).vertices();
        if (verts != 0) {
            native::mem_heap_free(verts);
            nm::view::WidgetView(uw).vertices() = 0;
        }
        nm::view::WidgetView(uw).vertex_count() = 4;
        nm::view::WidgetView(uw).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x40));
    }

    nm::view::WidgetView(uw).scale_x() = 1.0f;
    s32 scale_x = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(uw).scale_x()));
    nm::view::WidgetView(uw).x() = (f32)x;
    nm::view::WidgetView(uw).unknown_21() = 1;
    nm::view::WidgetView(uw).y() = (f32)y;
    nm::view::WidgetView(uw).angle() = 0.0f;    nm::view::WidgetView(uw).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(uw).x(), nm::view::WidgetView(uw).y(), nm::view::WidgetView(uw).angle(), nm_arg<f32>(scale_x), nm::view::WidgetView(uw).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));

    // Corner coordinates, then the four coloured vertices.
    s16 x0, x1, y0, y1;
    if (width == 1) {
        x0 = 0;
        x1 = 1;
    } else {
        s32 hw = width >> 1;
        x0 = (s16)(-hw);
        x1 = (s16)hw;
    }
    if (height == 1) {
        y0 = 0;
        y1 = 1;
    } else {
        s32 hh = height >> 1;
        y0 = (s16)(-hh);
        y1 = (s16)hh;
    }

    s16 xs[4] = { x0, x1, x0, x1 };
    s16 ys[4] = { y0, y0, y1, y1 };
    u32 vbase = (u32)nm::view::WidgetView(uw).vertices();
    for (u32 i = 0; i < 4u; ++i) {
        u32 v = vbase + i * 0x10u;
        u32 c = colours.a + i * 4u;
        nm::view::VertexView(v).x() = xs[i];
        nm::view::VertexView(v).y() = ys[i];
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).flag() = 0;
        nm::view::VertexView(v).s() = 0;
        nm::view::VertexView(v).t() = 0;
        nm::view::VertexView(v).r() = (s8)((*P<u32>(c) & 0xFF0000u) >> 16);
        nm::view::VertexView(v).g() = nm::view::ColourRgba8View(c).b();
        nm::view::VertexView(v).b() = nm::view::ColourRgba8View(c).alpha();
        nm::view::VertexView(v).a_() = nm::view::ColourRgba8View(c).r();
    }

    // Display list: render mode setup, load four vertices, draw the quad.
    u32 dl2 = static_cast<u32>(P<void>(nm::view::WidgetView(uw).display_list()).a);
    nm::view::GfxView(dl2)[0].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(dl2)[0].w1() = 0;
    nm::view::GfxView(dl2)[1].w0() = (s32)0xFCFFFFFFu;
    nm::view::GfxView(dl2)[1].w1() = (s32)0xFFFE793Cu;
    nm::view::GfxView(dl2)[2].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(dl2)[2].w1() = 0x504240;
    nm::view::GfxView(dl2)[3].w0() = 0x01004008;
    nm::view::GfxView(dl2)[3].w1() = native::os_virtual_to_physical(nm::view::WidgetView(uw).vertices());
    nm::view::GfxView(dl2)[4].w0() = 0x06000402;
    nm::view::GfxView(dl2)[4].w1() = 0x00020406;
    nm::view::GfxView(dl2)[5].w0() = (s32)0xE7000000u;
    nm::view::GfxView(dl2)[5].w1() = 0;
    nm::view::GfxView(dl2)[6].w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl2)[6].w1() = 0;
}

// func_800F312C (ai_choose_on_apron_target_outside)
// CPU chooser for a man on the apron whose target is outside the ring. After the
// forced return-to-ring and special-chooser cases, a skill roll decides between
// getting down after him (plan 0x23), a dive from the apron or turnbuckle weighted
// by the target's situation, a taunt, or going back in the ring.
void gwm_ai_choose_on_apron_target_outside(void) {
    // Forced or special cases first.
    s32 mr10 = nm::match_rules() & 0x400;
    if (mr10 != 0) {
        u32 w2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 b4 = nm::view::WrestlerView(w2).control_flags() & 0x10;
        if (b4 != 0) {
            native::ai_set_plan(0x21);
            return;
        }
    }

    if (native::ai_try_special_choosers() != 0) {
        return;
    }

    u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 af5 = nm::view::AiRecordView(ar6).ai_flags() & 0x20;
    if (af5 != 0) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        s32 tb4 = nm::view::WrestlerView(tgt).control_flags() & 0x10;
        if (tb4 == 0) {
            u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if (native::pmc_non_legal_man_free_to_act((s32)nm::view::WrestlerView(w3).slot()) != 0) {
                native::ai_set_plan(0x23);
                return;
            }
        }
    }

    u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 ts = nm::view::AiRecordView(ar2).target_situation();
    if (ts == 0x26 && native::ai_try_corner_plan() != 0) {
        return;
    }

    u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 af5_2 = nm::view::AiRecordView(ar3).ai_flags() & 0x20;
    if (af5_2 != 0 && native::ai_off_own_corner() != 0) {
        native::ai_set_plan(0x3C);
        return;
    }

    s32 mf14 = nm::match_flags() & 0x4000;
    if (mf14 == 0) {
        u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 b4 = nm::view::WrestlerView(w4).control_flags() & 0x10;
        if (b4 != 0) {
            s32 msb0 = nm::match_scene_bits() & 1;
            if (msb0 != 0) {
                s32 lt5 = (nm::taking_part_count() < 5) ? 1 : 0;
                if (lt5 != 0) {
                    native::ai_set_plan(0x21);
                    return;
                }
            }
        }
    }

    // Personality-based chances for getting down and for attacking.
    s32 opt2 = native::ai_option_byte_is_2();
    s32 run_chance;
    if ((nm::match_rules() & 0x4000) != 0) {
        run_chance = *P<s16>(nm::addr::ai_apron_target_outside_run_chances + (u32)(nm::ai_personality() * 2)) + 0x96;
    } else {
        run_chance = *P<s16>(nm::addr::ai_apron_target_outside_run_chances + (u32)(nm::ai_personality() * 2));
    }

    u32 ar7 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 p2 = nm::ai_personality() * 2;
    s32 attack_chance = *P<s16>(nm::addr::ai_apron_target_outside_attack_chances + (u32)p2);

    // Shared ending: plan 0x68 if he recently went out, else back in when control bit 4 is set.
    auto run_block_55 = [&]() {
        s32 r23 = native::chs_was_recent_plan(0x23, 0xA) << 24;
        if (r23 != 0) {
            native::ai_set_plan(0x68);
            return;
        }
        s32 r24 = native::chs_was_recent_plan(0x24, 0xA) << 24;
        if (r24 != 0) {
            native::ai_set_plan(0x68);
            return;
        }
        u32 w6 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 b4 = nm::view::WrestlerView(w6).control_flags() & 0x10;
        if (b4 != 0) {
            native::ai_set_plan(0x21);
        }
    };

    if (native::core_chance_in_1000(nm::view::AiRecordView(ar7).skill_chance()) == 0) {
        run_block_55();
        return;
    }

    // Target on a different side: maybe get down to the floor, or return to the ring.
    u32 ar = nm::ref<u32>(nm::addr::ai_record_now);
    s32 oq = nm::view::AiRecordView(ar).own_vector_quadrant();
    s32 tq = nm::view::AiRecordView(ar).target_vector_quadrant();
    if (oq != tq) {
        if (native::core_chance_in_1000(run_chance) != 0) {
            s32 r21 = native::chs_was_recent_plan(0x21, 0xA) << 24;
            if (r21 == 0) {
                s32 r22 = native::chs_was_recent_plan(0x22, 0xA) << 24;
                if (r22 == 0) {
                    native::ai_set_plan(0x23);
                    return;
                }
            }
        }
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 b4 = nm::view::WrestlerView(w).control_flags() & 0x10;
        if (b4 != 0) {
            native::ai_set_plan(0x21);
            return;
        }
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 af5_3 = nm::view::AiRecordView(ar4).ai_flags() & 0x20;
        if (af5_3 != 0 && native::pmc_non_legal_man_free_to_act((s32)nm::view::WrestlerView(w).slot()) != 0) {
            native::ai_set_plan(0x21);
            return;
        }
        run_block_55();
        return;
    }

    // Same side: adjust the chances by the target's situation and pick the dive type.
    s32 ts2 = nm::view::AiRecordView(ar).target_situation();
    u32 ts_m15 = (u32)(ts2 - 0xF);
    s32 dive_move_mask = 0x80;
    if (ts_m15 < 5u) {
        switch (ts2) {
        case 15:
            if (opt2 != 0) {
                attack_chance += 0xC8;
            }
            dive_move_mask = 0x100;
            break;
        case 16:
        case 19: {
            u32 ar5 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 ts3 = nm::view::AiRecordView(ar5).target_situation();
            if (ts3 == 0x13) {
                s32 p2_2 = nm::ai_personality_2() * 2;
                s32 ch = *P<s16>(nm::addr::ai_apron_target_outside_plan_49_chances + (u32)p2_2);
                if (native::core_chance_in_1000(ch) != 0) {
                    u32 w5 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                    s32 ee2 = nm::view::WrestlerView(w5).meter_flags() & 4;
                    if (ee2 == 0) {
                        native::ai_set_plan(0x31);
                        return;
                    }
                }
            }
            if (opt2 != 0) {
                attack_chance += 0x12C;
            }
            break;
        }
        case 17:
        case 18: {
            if (opt2 != 0) {
                attack_chance += 0xC8;
            }
            attack_chance = (attack_chance + (s32)((u32)attack_chance >> 31)) >> 1;
            s32 tv53 = run_chance + (s32)((u32)run_chance >> 31);
            run_chance = tv53 >> 1;
            break;
        }
        }
    } else {
        if (opt2 != 0) {
            attack_chance += 0xC8;
        }
        s32 tv55 = attack_chance + (s32)((u32)attack_chance >> 31);
        attack_chance = tv55 >> 1;
    }

    // Try a dive; if none is started, maybe get down, else the shared ending.
    bool do_block_50 = true;
    if (native::core_chance_in_1000(attack_chance) != 0) {
        if (native::core_chance_in_1000(0x1F4) != 0) {
            if (native::gam_ai_try_dive_from_apron() != 0) {
                do_block_50 = false;
            }
        } else {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
            s32 hit = nm::view::MatchInfoView(mi).move_bits() & dive_move_mask;
            if (hit != 0 && native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                do_block_50 = false;
            }
        }
    }

    if (do_block_50) {
        if (native::core_chance_in_1000(run_chance) != 0) {
            s32 r21 = native::chs_was_recent_plan(0x21, 0xA) << 24;
            if (r21 == 0) {
                s32 r22 = native::chs_was_recent_plan(0x22, 0xA) << 24;
                if (r22 == 0) {
                    native::ai_set_plan(0x23);
                    return;
                }
            }
        }
        run_block_55();
    }
}

// func_801028F0 (ai_plan_32_wait_and_watch)
// CPU plan 32: stand and watch for a short random time (8-35 frames). Ends early if his
// own situation changes, he may no longer roam, or the target changes state. While
// waiting it may launch a running attack at a far target, and for target states 3, 4
// and 12 occasionally teams up with or switches away from his partner's target.
void gwm_ai_plan_32_wait_and_watch(void) {
    u32 ai_record = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();

    // Step 0: pick the waiting time.
    if (plan_step == 0) {
        s32 rnd = native::math_random_0_to_999();
        u32 ar4 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ar4).plan_step() = nm::view::AiRecordView(ar4).plan_step() + 1;
        s32 nsc = (rnd % 28) + 8;
        nm::view::AiRecordView(ar4).step_counter() = nsc;
        return;
    }

    // Step 1: keep watching while nothing has changed.
    if (plan_step != 1) {
        return;
    }

    s32 os = nm::view::AiRecordView(ai_record).own_situation();
    if (os != plan_step) {
        native::ai_set_plan(0);
        return;
    }

    s32 sc_m1 = nm::view::AiRecordView(ai_record).step_counter() - 1;
    nm::view::AiRecordView(ai_record).step_counter() = sc_m1;
    if (sc_m1 <= 0) {
        native::ai_set_plan(0);
        return;
    }

    if (native::glc_tag_man_may_roam((s32)nm::ref<u32>(nm::addr::ai_wrestler_now)) == 0) {
        native::ai_set_plan(0);
        return;
    }

    u32 ar6 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tsap = nm::view::AiRecordView(ar6).target_state_at_plan();
    s32 tst = nm::view::WrestlerView(nm::ai_target_now()).state();
    if (tsap != tst) {
        native::ai_set_plan(0);
        return;
    }

    // Far target at the ropes: a 20% chance per frame of a running attack.
    auto do_block_27 = [&]() {
        u32 ar3 = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::f64_170_31() < (f64)nm::view::AiRecordView(ar3).estimate_of_68()) {
            s32 pb = nm::view::AiRecordView(ar3).place_bits() & 0x101;
            if (pb != 0) {
                u32 w3 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                s32 chance2;
                if ((nm::view::WrestlerView(w3).held_flags() & 1u) != 0u) {
                    if (nm::ai_personality() == 3) {
                        s32 tv38 = -(s32)(nm::view::AiRecordView(ar3).target_situation() != 0xF);
                        chance2 = tv38 & 0xC8;
                    } else {
                        chance2 = 0xC8;
                    }
                } else {
                    chance2 = 0xC8;
                }
                if (native::core_chance_in_1000(chance2) != 0) {
                    native::gcf_ai_choose_running_attack_plan(1);
                }
            }
        }
    };

    // What to do depends on the target's state when the plan began.
    u32 idx = (u32)(tsap - 1);
    s32 idx4 = (s32)(idx * 4u);
    if (idx >= 0x2Eu) {
        do_block_27();
        return;
    }

    if (tsap == 1 || tsap == 27 || tsap == 28 || tsap == 46) {
        return;
    }
    if (tsap != 3 && tsap != 4 && tsap != 12) {
        do_block_27();
        return;
    }

    // Rarely, look at the partner: join him on the same target (plan 0x8F) or switch.
    if (native::core_chance_in_1000(0x32) != 0) {
        s32 mf = nm::match_flags();
        s32 mf12_13 = mf & 0x3000;
        if (mf12_13 != 0) {
            s32 partner_slot = 0;
            if ((mf & 0x1000) != 0) {
                partner_slot = (s32)(s16)(static_cast<u16>(nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) ^ 2u);
            }
            if ((mf & 0x2000) != 0) {
                partner_slot = nm::view::WrestlerView(nm::ai_partner_now()).slot();
            }
            u32 p = (u32)nm::first_wrestler() + (u32)(partner_slot * 0x358);
            if (static_cast<s16>(nm::view::WrestlerView(p).superstar()) != -1) {
                u16 pab = nm::view::WrestlerView(p).area_bits();
                s32 pab0 = pab & 1;
                if (pab0 != 0) {
                    u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
                    s32 ee = (nm::view::WrestlerView(p).meter_flags() & nm::view::WrestlerView(w).meter_flags()) & 4;
                    if (ee == 0) {
                        s32 p_tslot = nm::view::WrestlerView(p).target_slot();
                        if (nm::view::WrestlerView(w).target_slot() == p_tslot) {
                            native::ai_set_plan(0x8F);
                            return;
                        }
                        u32 ar2 = nm::ref<u32>(nm::addr::ai_record_now);
                        s32 ts = nm::view::AiRecordView(ar2).target_situation();
                        s32 chance;
                        if (ts >= 0xF && (ts < 0x11 || ts == 0x13)) {
                            chance = nm::view::AiRecordView(ar2).skill_chance();
                        } else {
                            if (ts >= 0x11) {
                            }
                            s32 sc = nm::view::AiRecordView(nm::ai_record_now()).skill_chance();
                            s32 adj = sc + (s32)((u32)sc >> 31);
                            chance = adj >> 1;
                        }
                        if (native::core_chance_in_1000(chance) != 0) {
                            native::ai_press_c_right_when_free();
                            return;
                        }
                    }
                }
            }
        }
    }
    do_block_27();
}

} // namespace native
