// Native C++ Batch 88: combat/wrestler states, AI decision/plan handlers,
// menu/bracket/card/rules/story screens, effects/intro/HUD drawing, and audio synth/DSP.
// 80 clean native C++ overrides (prefix: caa_).

// The functions fall into five groups: wrestler state steps (taunts, ladder and cage states,
// grapple set-up), CPU plan steps and choosers, front-end pages (rules, select, card,
// tournament bracket, story chart, editor), drawing helpers for menus / intro / effects, and
// the audio library (synth construction, resampler, envelope rate, Transfer Pak access).
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include <algorithm>
#include "native_direct_call.h"
#include "native_belts.h"
#include "native_targeting.h"
#include "native_roster.h"
#include "native_story_rt.h"
#include "native_fullent_plan.h"
namespace fullent { bool enabled(); }
#include "../arcade_hd_overlay.h"
#include "../arcade_name_art.h"

#include <cstdint>
#include <cstring>

extern "C" {
void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);

void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_8002E7D0(uint8_t* rdram, recomp_context* ctx); // n_al_save_pull
void func_8010FE8C(uint8_t* rdram, recomp_context* ctx); // advance_bracket_winner
void func_80131C40(uint8_t* rdram, recomp_context* ctx); // walk_step_length
void func_80147A20(uint8_t* rdram, recomp_context* ctx); // bracket_match_points
}

namespace native {

// Signed division that mirrors the MIPS result for a zero divisor instead of trapping.
static inline s32 caa_div(s32 a, s32 b) {
    if (b == 0) return a < 0 ? 1 : -1;
    return (s32)((s64)a / (s64)b);
}

// Signed remainder; a zero divisor returns the dividend unchanged.
static inline s32 caa_rem(s32 a, s32 b) {
    if (b == 0) return a;
    return (s32)((s64)a % (s64)b);
}

// Raw bit pattern of a float, for passing floats through integer argument slots.
static inline s32 caa_f32_bits(f32 v) {
    s32 bits;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

// Host-vector mirror of gam_ray_to_ropes: intersects a ray from `pt` along `angle` with the +-230 rope square.
static nm::Vec3f caa_ray_to_ropes_native(const nm::Vec3f& pt, s32 angle) {
    nm::Vec3f vec{0.0f, 90.0f, 0.0f};
    if (angle == 0) {
        vec.x = pt.x;
        vec.z = 230.0f;
    } else if (angle == -0x800) {
        vec.x = pt.x;
        vec.z = -230.0f;
    } else if (angle == -0x400) {
        vec.x = -230.0f;
        vec.z = pt.z;
    } else if (angle == 0x400) {
        vec.x = 230.0f;
        vec.z = pt.z;
    } else if (angle == 0x800) {
        vec.x = pt.x;
        vec.z = -230.0f;
    } else {
        s32 in_front = ((u32)(angle + 0x3FF) < 0x7FFu) ? 1 : 0;
        f32 edge_z = (in_front != 0) ? 230.0f : -230.0f;
        f32 dz = native::misc_abs_float(static_cast<f32>(edge_z - pt.z));
        f32 rad1 = native::math_angle_to_radians(angle);
        f32 dist = native::misc_abs_float(dz / native::math_cosf(rad1));
        f32 rad2 = native::math_angle_to_radians(angle);
        f32 hit_x = (dist * native::math_sinf(rad2)) + pt.x;
        f64 hit_x_d = (f64)hit_x;
        if (nm::f64_minus_230_3() <= hit_x_d && hit_x_d <= nm::f64_230_7()) {
            vec.x = hit_x;
            vec.z = edge_z;
        } else {
            f32 edge_x = (angle >= 0) ? 230.0f : -230.0f;
            f32 dx = native::misc_abs_float(static_cast<f32>(edge_x - pt.x));
            f32 rad3 = native::math_angle_to_radians(angle);
            f32 dist_x = native::misc_abs_float(dx / native::math_sinf(rad3));
            f32 rad4 = native::math_angle_to_radians(angle);
            f32 hit_z = (dist_x * native::math_cosf(rad4)) + pt.z;
            vec.x = edge_x;
            vec.z = hit_z;
        }
    }
    vec.y = 90.0f;
    return vec;
}

// Host-vector mirror of phys_snap_to_rope_line.
static nm::Vec3f caa_snap_to_rope_line_native(u32 wrestler) {
    const auto w = nm::view::WrestlerView(wrestler);
    nm::Vec3f out{w.body_x(), 0.0f, w.body_z()};
    switch (w.zone_index()) {
    case 0: out.z = 265.0f; break;
    case 1: out.x = 265.0f; break;
    case 2: out.z = -265.0f; break;
    case 3: out.x = -265.0f; break;
    default: break;
    }
    return out;
}

// func_80106210 (ai_run_at_ropes_toward_target)
// Plan step that makes the CPU run at the ropes on the side facing its target. Substep 0
// compares the two corners next to the target's direction, picks the one whose rope run is
// shorter and holds that direction with the run button; later substeps track the run via
// the own-situation code. Returns 1 while the plan should continue, 0 when it broke off.
s32 caa_ai_run_at_ropes_toward_target(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 substep = nm::view::AiRecordView(rec).plan_substep();
    if (substep != 1) {
        if (substep < 2) {
            if (substep != 0) {
                return 1;
            }
            // Substep 0: measure the rope distance from the two neighbouring corners and start running.
            s32 q1 = (s32)nm::view::AiRecordView(rec).target_vector_quadrant() + 1;
            s32 idx1 = (q1 != 4) ? q1 : 0;
            u32 pt1 = nm::addr::corner_points + (u32)(idx1 * 0xC);
            s32 ang1 = native::math_angle_to((s32)pt1, (s32)nm::addr::ai_target_x);
            nm::Vec3f p1 = native::math_read_vec3(pt1);
            nm::Vec3f hit1 = caa_ray_to_ropes_native(p1, ang1);
            f32 dist1 = native::math_distance_xz_native(p1, hit1);

            u32 rec_now = nm::ref<u32>(nm::addr::ai_record_now);
            s32 idx2 = (s32)(s16)((u16)static_cast<u16>(nm::view::AiRecordView(rec_now).target_vector_quadrant()) ^ 2U);
            u32 pt2 = nm::addr::corner_points + (u32)(idx2 * 0xC);
            s32 ang2 = native::math_angle_to((s32)pt2, (s32)nm::addr::ai_target_x);
            nm::Vec3f p2 = native::math_read_vec3(pt2);
            nm::Vec3f hit2 = caa_ray_to_ropes_native(p2, ang2);
            f32 dist2 = native::math_distance_xz_native(p2, hit2);

            u32 bits = (dist2 < dist1)
                ? (u32)*P<u16>(nm::addr::corner_stick_bits + (u32)(idx1 * 2))
                : (u32)*P<u16>(nm::addr::corner_stick_bits + (u32)(idx2 * 2));
            u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec2).buttons_held() = (s16)(bits | 4U);
            nm::view::AiRecordView(rec2).plan_substep() = nm::view::AiRecordView(rec2).plan_substep() + 1;
            return 1;
        }
        // Substeps 2-3: follow the run / rebound situations until the run ends.
        if (substep != 2) {
            if (substep != 3) {
                return 1;
            }
            s32 sit = nm::view::AiRecordView(rec).own_situation();
            if (sit != 2) {
                return (sit == 4) ? 1 : 0;
            }
            nm::view::AiRecordView(rec).buttons_pressed() = 0xF00;
            return 1;
        }
        s32 sit = nm::view::AiRecordView(rec).own_situation();
        if (sit != 2) {
            if (sit >= 3) {
                if (sit != 4) {
                    return 0;
                }
                nm::view::AiRecordView(rec).plan_substep() = 3;
                return 1;
            }
            if (sit != 1) {
                return 0;
            }
            nm::view::AiRecordView(rec).plan_step() = nm::view::AiRecordView(rec).plan_step() + 1;
        }
        return 1;
    }
    s32 sit = nm::view::AiRecordView(rec).own_situation();
    if (sit != 2) {
        if (sit != 4) {
            return 0;
        }
        nm::view::AiRecordView(rec).plan_substep() = 3;
    } else {
        nm::view::AiRecordView(rec).plan_substep() = 2;
    }
    return 1;
}

// func_80133DF8 (init_rules_page)
// Prepares the rules page for the current menu context: loads the context's rules (or clears
// them), copies them to the working choices, labels the rows for this rules page kind,
// hides unused rows and resets the cursor.
void caa_init_rules_page(void) {
    s32 mode = 0;
    s32 context = native::ovl_menu_context();
    if (context != 2) {
        if ((context >= 7 && context < 9) || nm::remembered_choice_3() < 0) {
            mode = 1;
        }
    } else {
        s32 rem;
        if ((s32)nm::card_mode() != context && (rem = (s32)nm::remembered_choice_3(), rem != -1)) {
            mode = (rem == 0) ? 2 : 0;
        } else {
            mode = 1;
        }
    }

    // Load or clear the twelve rule choices, then mirror them into the working copy.
    if (mode != 0) {
        if (mode == 1) {
            native::glc_load_rules_for_context(0);
        } else {
            for (s32 k = 0xB; k >= 0; --k) {
                *P<s8>(nm::addr::rules_page_choices + (u32)k) = 0;
            }
        }
        for (s32 j = 0; j < 0xC; ++j) {
            *P<u8>(nm::addr::rule_choices + (u32)j) = *P<u8>(nm::addr::rules_page_choices + (u32)j);
        }
        // Label the rows this page kind uses and hide the rest.
        s32 kind = native::ama_rules_page_kind() & 0xFFFF;
        s32 count = kind & 0xFF;
        u32 label_ptr = *P<u32>(nm::addr::rules_page_kind_label_lists + (u32)((kind >> 8) * 4));
        u32 row = static_cast<u32>(nm::rules_page_rows());
        for (s32 i = 0; i < count; ++i) {
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);
            nm::view::MenuRowView(row).label() = *P<u16>(label_ptr);
            label_ptr += 2;
            row += 0x88;
        }
        for (s32 i = count; i < 9; ++i) {
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 2U);
            row += 0x88;
        }
    }

    nm::rules_screen_cursor() = 0;
    nm::page_editable() = (s8)native::awa_rules_page_has_back_row();
    if (native::ovl_menu_context() == 8) {
        nm::menu_byte_9461() = 1;
        nm::page_colour() = -3;
    }
}

// func_80137468 (fill_select_page_rows)
// Fills the nine rows of a wrestler-select page. In state 0x83 rows are fixed ids for the
// screen; otherwise each offered superstar of the shown page gets a row with its first free
// costume, greyed out when all costumes are taken or the select state disallows it.
// Unused rows are blanked.
void caa_fill_select_page_rows(s32 screen) {
    u32 row = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_records + (u32)(screen * 0x138)).rows()).a);
    s32 i = 0;
    if (native::roster_sel_in_pack_grid()) {
        const s32 p_page = native::roster_sel_pack_page_now();
        for (s32 j = 0; j < 9; ++j) {
            const s32 pack_idx = native::roster_sel_pack_at_slot(p_page, j);
            if (pack_idx >= 0) {
                nm::view::MenuRowView(row).label() = (u16)(((j & 0xF) * 0x10) | 0x3000);
                nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);
                nm::view::MenuRowView(row).kind_data() = (s16)(0xF000u | static_cast<u32>(pack_idx & 0x0FFF));
                nm::view::MenuRowView(row).wobble_phase() = 0xFF;
                row += 0x88;
                ++i;
            }
        }
        while (i < 9) {
            u16 fl = nm::view::MenuRowView(row).flags();
            nm::view::MenuRowView(row).label() = 0x3000;
            nm::view::MenuRowView(row).kind_data() = 0;
            nm::view::MenuRowView(row).flags() = (u16)((fl & 0xFFFBU) | 1U);
            row += 0x88;
            ++i;
        }
        return;
    }
    for (s32 j = 0; j < 9; ++j) {
        s32 state = nm::select_state();
        nm::view::MenuRowView(row).label() = (u16)(((j & 0xF) * 0x10) | 0x3000);
        if (state == 0x83) {
            s32 row_id = ((screen - 0x1A) * 9) + (j + 0xA01);
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);
            s32 fc = native::gta_first_free_costume(row_id);
            nm::view::MenuRowView(row).kind_data() = (s16)row_id;
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFFBU);
            nm::view::MenuRowView(row).label() = (u16)(nm::view::MenuRowView(row).label() | (u16)fc);
            row += 0x88;
            ++i;
        } else {
            s32 sid = static_cast<s32>(native::mn_select_page_superstar((s32)nm::select_shown_page(), j));
            if (sid != 0 && native::qcs_not_current_title_holder(sid) != 0) {
                if (native::lkd_superstar_offered(sid) != 0) {
                    nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);
                    s32 fc = native::gta_first_free_costume(sid);
                    u16 lbl;
                    if (fc < 0) {
                        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 4U);
                        s32 pick_c = native::menu_first_picks_costume_of(sid);
                        lbl = (u16)(nm::view::MenuRowView(row).label() | (u16)pick_c);
                    } else {
                        lbl = (u16)(nm::view::MenuRowView(row).label() | (u16)fc);
                        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFFBU);
                    }
                    nm::view::MenuRowView(row).label() = lbl;
                    nm::view::MenuRowView(row).kind_data() = (s16)sid;
                    nm::view::MenuRowView(row).wobble_phase() = 0xFF;
                    if (native::menu_select_state_allows_id(sid) == 0) {
                        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 4U);
                    }
                    row += 0x88;
                    ++i;
                }
            }
        }
    }
    // Blank the rows that received no entry.
    while (i < 9) {
        u16 fl = nm::view::MenuRowView(row).flags();
        nm::view::MenuRowView(row).label() = 0x3000;
        nm::view::MenuRowView(row).kind_data() = 0;
        nm::view::MenuRowView(row).flags() = (u16)((fl & 0xFFFBU) | 1U);
        row += 0x88;
        ++i;
    }
}

void gwm_build_model_from_looks_host(s32 slot, const u8 looks[0x40], s32 size);

// func_80015B68 (update_slot_loading)
// Advances the staged loading of each model slot (count in r28): copy the requested id and
// costume, unpack looks and build the model, then run two further load steps; a finished
// slot's state becomes -1.
void caa_update_slot_loading(void) {
    s32 limit = nm_slot_count();
    s32 i = 0;
    s32 slot_hi = 0;
    do {
        u32 state_addr = nm::addr::model_slot_load_states + (u32)i;
        u32 req_cost_addr = nm::addr::model_slot_requested_costumes + (u32)(i * 2);
        u32 id_addr = nm::addr::model_slot_ids + (u32)(i * 2);
        u32 sup_addr = nm::addr::model_slot_superstars + (u32)(i * 2);
        s8 st = *P<s8>(state_addr);
        if (st >= 0) {
            native::misc_wait_for_graphics_thread_80003094();
            s32 cur = (s32)*P<s8>(state_addr);
            s32 next_st;
            // Stage 0: latch the requested superstar and costume.
            if (cur == 0) {
                *P<u16>(sup_addr) = *P<u16>(id_addr);
                *P<s8>(nm::addr::model_slot_costumes + (u32)i) = (s8)*P<u16>(req_cost_addr);
                next_st = (s32)*P<u8>(state_addr) + 1;
            // Stage 1: unpack the looks (or preset looks) and build the model at the right size.
            } else if (cur == 1) {
                u8 looks[0x40]{};
                s16 id = *P<s16>(id_addr);
                s16 costume = *P<s16>(req_cost_addr);
                if (id > 0) {
                    s32 packed = native::core_superstar_packed_looks((s32)id, (s32)costume);
                    native::parts_unpack_host(packed, looks);
                }
                looks[nm::field::Looks::entrance_attire] = 0u;
                s16 id2 = *P<s16>(id_addr);
                s16 cost2 = *P<s16>(req_cost_addr);
                nm::model_build_area_change() = 0;
                s16 sz = (s16)static_cast<s32>(native::core_superstar_size((s32)id2, (s32)cost2));
                native::gwm_build_model_from_looks_host(slot_hi >> 16, looks, (s32)sz);
                next_st = (s32)*P<u8>(state_addr) + 1;
            // Stages 2-3: per-slot load steps, then done.
            } else if (cur == 2) {
                native::wh_run_slot_load_step(slot_hi >> 16, 0);
                next_st = (s32)*P<u8>(state_addr) + 1;
            } else if (cur == 3) {
                native::wh_run_slot_load_step(slot_hi >> 16, 1);
                next_st = (s32)*P<u8>(state_addr) + 1;
            } else {
                next_st = -1;
            }
            *P<s8>(state_addr) = (s8)next_st;
        }
        slot_hi += 0x10000;
        ++i;
    } while (i < limit);
}

// func_800E7380 (wrestler_state_28_taunt_with_man)
// State 28 (taunt with a man): phase 0 sets the taunt move, starts its animation and
// placement slide, updates spirit and extends the lying target's down time; afterwards it
// steps the slide and, when the animation ends, reports the move to the crowd logic.
void caa_wrestler_state_28_taunt_with_man(P<void> step) {
    u32 st = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    nm::view::WrestlerView(man).flags_80() = (u16)(nm::view::WrestlerView(man).flags_80() | 1U);
    man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
    } else {
        u16 f8c = (u16)(nm::view::WrestlerView(man).flags_8c() & 0xFF7FU);
        nm::view::WrestlerView(man).flags_8c() = f8c;
        u32 m3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        native::gameplay_wrestler_set_move((s32)m3, (s32)nm::view::WrestlerView(m3).slot(), 0xE8);
        u32 m4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        u16 f8a = (u16)(nm::view::WrestlerView(m4).flags_8a() & 0xFFFEU);
        nm::view::WrestlerView(m4).flags_8a() = f8a;
        s32 file = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0);
        u32 m5 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        native::ama_start_animation((s32)m5, file, 2);
        u32 m6 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        native::glc2_start_placement_slide((s32)m6, 0, 0);
        native::gea_update_spirit_meter((s32)static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a), 5);
        native::misc_add_file_down_time_to_lying_target((s32)st);
        u32 m7 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 next_p = nm::view::WrestlerView(m7).phase() + 1;
        nm::view::WrestlerView(m7).phase() = next_p;
    }
    // Every phase: step the slide and finish when the animation ends.
    native::chs_step_timed_slide((s32)static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0);
    if (native::maf_on_animation_ending((s32)st, 0) != 0) {
        u32 m8 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        native::wh_copy_move_to_other((s32)m8, (s32)m8);
        u32 m9 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a);
        native::crowd_move((s32)m9, tgt, (s32)m9);
        u32 m10 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        u16 f8c2 = (u16)(nm::view::WrestlerView(m10).flags_8c() | 0x80U);
        nm::view::WrestlerView(m10).flags_8c() = f8c2;
    }
}

// func_8010CFA8 (start_scene_entrance)
// Starts a story-scene entrance for cast member `actor` (and partner when flag 0x400):
// fills the match slots from the cast table, picks the stage set, assigns title belts to
// carry, and hands over to the entrance sequence (front-end step 0x2B).
void caa_start_scene_entrance(s32 actor, s32 flags) {
    s32 partner;
    if (flags & 0x400) {
        nm::match_type() = 2;
        partner = 1;
    } else {
        nm::match_type() = 1;
        partner = 0;
    }
    s32 count = partner + 1;
    // Cast entries pack the superstar id and costume. Also populate match_slot_controllers
    // so pick_entrance_step(5, 1) never aborts to 0x1A due to stale/empty controller slots.
    for (s32 i = 0; i < 4; ++i) {
        if (i < count) {
            u16 entry = *P<u16>(nm::addr::text_cast_names + (u32)((actor + i) * 2));
            *P<s32>(nm::addr::match_slot_superstars + (u32)(i * 4)) = (s32)(entry & 0xFFFU);
            *P<s32>(nm::addr::match_slot_costumes + (u32)(i * 4)) = (s32)((entry >> 12) & 3U);
            *P<s32>(nm::addr::match_slot_controllers + (u32)(i * 4)) = 0;
        } else {
            *P<s32>(nm::addr::match_slot_controllers + (u32)(i * 4)) = -1;
        }
    }
    // Career Mode stage callout entrance: if the entering Superstar has an assigned valet/manager
    // (ability 0x22 / costume 0x26), place the valet in slot 2 so No Mercy's native entrance cast
    // walks them out onto the stage together!
    if ((flags & 0x400) == 0 && native::story_stage_promo_mode()) {
        const s32 lead_id = *P<s32>(nm::addr::match_slot_superstars);
        if (lead_id > 0) {
            const s32 vid = native::misc_superstar_ability(lead_id, 0x22);
            const s32 vcos = native::misc_superstar_ability(lead_id, 0x26);
            if (vid > 0 && vid != lead_id &&
                (native::ovl_item_unlock_state(0, (s32)(s16)vid, 0) & 0xFF) != 0) {
                *P<s32>(nm::addr::match_slot_superstars + 8u) = vid;
                *P<s32>(nm::addr::match_slot_costumes + 8u) = vcos & 3;
                *P<s32>(nm::addr::match_slot_controllers + 8u) = 0;
            }
        }
    }
    native::brc_reset_entrance_sequence();
    nm::animation_sound_events() = 1;
    nm::front_end_actor_mode() = 1;
    nm::scene_song() = -1;
    s32 mode;
    // Stage variant and entrance sequence kind.
    if (flags & 0x100) {
        native::scene_set_stage((s32)nm::venue() + 0x10);
        mode = 6;
    } else {
        native::scene_set_stage((s32)nm::venue() + 6);
        mode = 5;
    }
    nm::scene_entrance_sequence() = mode;
    nm::belt_carrier_titles_3() = -1;
    nm::belt_carrier_titles_2() = -1;
    nm::belt_carrier_titles_1() = -1;
    nm::belt_carrier_titles() = -1;

    // Belt flags for each entrant from the story node and cast.
    for (s32 j = 0; j < count; ++j) {
        u32 belt_addr = nm::addr::entrant_belt_flags + (u32)(j * 4);
        *P<s32>(belt_addr) = (*P<u16>(nm::ref<u32>(nm::addr::story_node_now) + 0x10) & 4U) ? 0x4000 : 0;
        u8 cast_byte = *P<u8>(nm::addr::story_cast_belts + (u32)(actor + j));
        if (cast_byte != 0) {
            s32 bf = native::save_set_belt_carrier(*P<s32>(nm::addr::match_slot_superstars + (u32)(j * 4)), *P<s32>(nm::addr::match_slot_costumes + (u32)(j * 4)), j, (s32)cast_byte - 1);
            *P<s32>(belt_addr) = *P<s32>(belt_addr) | bf;
        }
    }
    nm::scene_entrance_sequence() = native::pick_entrance_step(nm::scene_entrance_sequence(), 1);
    nm::front_end_sequence() = 0x2B;
}

// func_80130888 (next_tournament_match)
// Sets up the bracket screen for the next tournament match according to the tournament
// phase (league tally, final, or normal bracket layout), resets the row widgets and scrolls
// the bracket to the right column or match. Returns the next screen code (0xA).
s32 caa_next_tournament_match(void) {
    s32 phase = nm::tournament_phase();
    u32 widgets = static_cast<u32>(nm::bracket_widgets());
    nm::entrant_list_count() = 0;
    if (phase != 1) {
        // Phase 2: the final - fixed entrants and the two finalist rows restyled.
        if (phase == 2) {
            nm::bracket_entrant_b() = 5;
            nm::bracket_match() = 0;
            nm::bracket_entrant_a() = 0;
            nm::bracket_match_entrant_a() = 0;
            nm::bracket_match_entrant_b() = 5;
            nm::view::MenuRowView(widgets)[15].flags() = (u16)(nm::view::MenuRowView(widgets)[15].flags() | 1U);
            u32 w3 = static_cast<u32>(nm::bracket_widgets());
            nm::view::MenuRowView(w3)[16].flags() = (u16)(nm::view::MenuRowView(w3)[16].flags() | 1U);
            u32 w4 = static_cast<u32>(nm::bracket_widgets());
            u32 r20 = w4 + 20 * 0x88;
            u32 def20a = static_cast<u32>(P<void>(nm::view::MenuRowView(r20).def()).a);
            nm::view::MenuRowView(r20).style() = P<void>(nm::addr::menu_row_style_76);            u32 def20b = static_cast<u32>(P<void>(nm::view::MenuRowView(r20).def()).a);
            nm::view::MenuRowView(r20).x() = (f32)*P<s16>(def20a);
            nm::view::MenuRowView(r20).y() = (f32)nm::view::MenuRowDefView(def20b).y();
            u32 w5 = static_cast<u32>(nm::bracket_widgets());
            u32 r22 = w5 + 22 * 0x88;
            u32 def22a = static_cast<u32>(P<void>(nm::view::MenuRowView(r22).def()).a);
            nm::view::MenuRowView(r22).style() = P<void>(nm::addr::menu_row_style_76);            u32 def22b = static_cast<u32>(P<void>(nm::view::MenuRowView(r22).def()).a);
            nm::view::MenuRowView(r22).x() = (f32)*P<s16>(def22a);
            nm::view::MenuRowView(r22).y() = (f32)nm::view::MenuRowDefView(def22b).y();
        } else {
            native::caa_layout_bracket_page(1);
            native::ama_step_tournament_match(2);
        }
    // Phase 1: league - next match's entrants, then tally points.
    } else {
        s32 bm = native::sh_always_minus_one_8012FD8C();
        nm::bracket_match() = bm;
        u32 moff = (u32)(bm * 8);
        nm::bracket_entrant_a() = (s16)(s8)*P<u8>(nm::addr::bracket_match_entrant_a + moff);
        nm::bracket_entrant_b() = (s16)(s8)*P<u8>(nm::addr::bracket_match_entrant_b + moff);
        native::ssd_tally_league_points();
    }

    // Reset the sixteen bracket rows and the cursor.
    u32 rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a);
    nm::view::MenuRowView(rows).kind_data_s() = 0;
    u32 row = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a) + 0x88;
    for (s32 i = 0; i < 0x10; ++i) {
        if (nm::tournament_phase() == 0) {
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 1U);
        } else {
            u16 fl = nm::view::MenuRowView(row).flags();
            nm::view::MenuRowView(row).label() = (u16)(nm::view::MenuRowView(row).label() & 0xFF9FU);
            nm::view::MenuRowView(row).flags() = (u16)(fl | 8U);
        }
        row += 0x88;
    }
    nm::bracket_cursor() = 0x14;
    native::menu_set_bracket_button_labels();
    s32 phase2 = nm::tournament_phase();
    nm::result_reveal_phase() = 1;
    // Scroll the view to the column / match before showing it.
    if (phase2 == 0) {
        while (native::menu_scroll_bracket_to_column((s32)nm::view::MenuRowView(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).choice()) != 0) {
        }
        return 0xA;
    }
    if (phase2 == 1) {
        while (native::gcf_scroll_bracket_to_match() != 0) {
        }
    }
    return 0xA;
}

// func_80131C40 (walk_step_length)
// Walking step length for a wrestler. The row is chosen from his walk style and lowered
// while his leg health is under the row's threshold; flags then pick or override the
// value (doubling, fixed speeds on the apron and in special situations).
// Bit 0 of `flags` selects the second length of the pair.
f32 caa_walk_step_length(P<void> wrestler, s32 flags) {
    u32 man = wrestler.a;
    s32 step_row = (s32)static_cast<s8>(nm::view::MatchInfoView(nm::view::WrestlerView(man).match_info()).walk_row());
    if (step_row < 0) step_row = 0;
    if (step_row > 3) step_row = 3;
    if (step_row > 0) {
        s32 threshold = 0;
        if (step_row == 2) {
            threshold = (s32)nm::addr::walk_step_thresholds_2;
        } else if (step_row == 1) {
            threshold = (s32)nm::addr::walk_step_thresholds_1;
        } else {
            threshold = (s32)nm::addr::dialog_gbc_plugged_first_line;
        }
        // Drop to slower rows while leg health is below the threshold.
        while (step_row > 0) {
            f32 health = native::wh_body_part_health(P<void>(man), 3);
            f32 thr = *P<f32>((u32)threshold);
            threshold += 4;
            if (!(thr <= health)) {
                step_row -= 1;
                continue;
            }
            break;
        }
    }
    u32 off = (u32)(step_row * 8);
    f32 step_a = *P<f32>(nm::addr::walk_step_length_pairs + off);
    f32 step_b = *P<f32>(nm::addr::walk_step_length_pairs_0_second + off);
    f32 out_step = step_b;
    // Flag overrides.
    s32 doubled = flags & 8;
    if (doubled != 0) {
        f64 d = 2.0 * (f64)step_b;
        step_a = (f32)(2.0 * (f64)step_a);
        out_step = (f32)d;
    }
    if (flags & 0x10) {
        step_a = 1.5f;
    }
    if (flags & 0x20) {
        step_a = 1.5f;
    }
    if (nm::view::WrestlerView(man).area_bits() & 2U) {
        if (flags & 2) {
            step_a = 3.0f;
        }
        if (doubled != 0) {
            step_a = 12.0f;
        }
    }
    if (flags & 0x40) {
        step_a = 8.0f;
    }
    return (flags & 1) ? out_step : step_a;
}

// func_80139E90 (card_page_action)
// Handles an action on the card page: opening a match for editing, renaming fields,
// changing the number of matches, or leaving. Returns the next screen code.
s32 caa_card_page_action(s32 action) {
    u32 rows = static_cast<u32>(nm::card_screen_rows());
    s32 next_screen = 0xF;
    s32 label;
    if (action != 0x8800) {
        if (action <= 0x8800) {
            if (action != 0x642) {
                if (action != 0x643) {
                    return 0xF;
                }
                s32 res = (s32)nm::menu_screen();
                nm::page_to_open() = 2;
                nm::front_end_sequence() = 0x74;
                return res;
            }
            // Action 0x642: enter match selection and set the button row by how many matches are filled.
            native::pmc_place_card_rows(1);
            u32 r6 = rows + 6 * 0x88;
            u32 def6a = static_cast<u32>(P<void>(nm::view::MenuRowView(r6).def()).a);
            nm::view::MenuRowView(r6).flags() = (u16)(nm::view::MenuRowView(r6).flags() & 0xFFF0U);
            u32 def6b = static_cast<u32>(P<void>(nm::view::MenuRowView(r6).def()).a);
            u16 fl6 = nm::view::MenuRowView(r6).flags();
            nm::view::MenuRowView(r6).x() = (f32)*P<s16>(def6a);
            s16 y6 = nm::view::MenuRowDefView(def6b).y();
            nm::view::MenuRowView(r6).flags() = (u16)(fl6 & 0xFFF7U);
            nm::view::MenuRowView(r6).y() = (f32)y6;
            nm::card_page_cursor() = 6;
            nm::card_mode() = 1u;
            native::chs_select_card_match(-1);
            s32 card = (s32)nm::card();
            s32 mcount = (s32)*P<u8>(nm::addr::card_match_count + (u32)(card * 0x36));
            s32 filled = 0;
            for (s32 i = 0; i < mcount; ++i) {
                if (*P<s8>(nm::addr::card_match_filled + (u32)i) != 0) {
                    ++filled;
                }
            }
            s32 set = (filled >= (s32)*P<u8>(nm::addr::card_match_count + (u32)((s32)nm::card() * 0x36))) ? 0x505 : 0x104;
            native::tfs_set_button_row_labels(set);
            s16 hist = nm::screen_history_count();
            nm::card_current_match() = 0;
            if (hist > 0) {
                nm::screen_history_count() = (s16)(hist - 1);
            }
            nm::menu_sound() = 0x402;
            return next_screen;
        }
        // Remaining actions: back, number setup, or a field editor.
        if (action != 0x8802) {
            if (action < 0x8802) {
                nm::menu_sound() = 0x402;
                return 5;
            }
            if (action != 0x8803) {
                return 0xF;
            }
            next_screen = native::hooks_number_setup();
            nm::menu_sound() = 0x402;
            return next_screen;
        }
        label = 0x510F;
    } else {
        label = 0x510D;
    }
    next_screen = native::sls_open_field_editor(label);
    nm::menu_sound() = 0x402;
    return next_screen;
}

// func_80142730 (object_span_from_wrestler)
// Measures a match object against a wrestler: finds the object's nearest and farthest sample
// points from his body, writes the midpoint (with the lowest height) to `out`, and returns
// half the span between them.
f32 caa_object_span_from_wrestler(s32 wrestler, s32 object, P<void> out) {
    nm::Vec3f nearest_pt{0.0f, 0.0f, 0.0f};
    nm::Vec3f farthest_pt{0.0f, 0.0f, 0.0f};
    const nm::Vec3f wrestler_body = native::math_read_vec3(static_cast<u32>(wrestler + 0x120));

    f32 min_y = 1000.0f;
    f32 max_d = 0.0f;
    f32 min_d = 1000.0f;
    s32 count = (s32)nm::view::ObjectShapeView(nm::addr::object_shapes + (u32)(object * 0x8C)).kind_entry();
    for (s32 i = 0; i < count; ++i) {
        u32 obj_off = (u32)(object * 0x8C);
        u32 pt_off = obj_off + (u32)(i * 0xC);
        const nm::Vec3f sample_pt{
            -*P<f32>(nm::addr::object_shape_points + pt_off),
            *P<f32>(nm::addr::object_shape_point_y + pt_off),
            *P<f32>(nm::addr::object_shape_point_z + pt_off),
        };
        f32 d = native::math_distance_xz_native(wrestler_body, sample_pt);
        if (d < min_d) {
            min_d = d;
            nearest_pt = sample_pt;
        }
        if (max_d < d) {
            max_d = d;
            farthest_pt = sample_pt;
        }
        if (sample_pt.y < min_y) {
            min_y = sample_pt.y;
        }
        count = (s32)nm::view::ObjectShapeView(nm::addr::object_shapes + obj_off).kind_entry();
    }
    f64 half = nm::f64_0p5_35();
    nm::view::Vec3fView(out).y() = min_y;
    nm::view::Vec3fView(out).x() = (f32)((f64)(nearest_pt.x + farthest_pt.x) * half);
    nm::view::Vec3fView(out).z() = (f32)((f64)(nearest_pt.z + farthest_pt.z) * half);
    f32 span = native::math_distance_xz_native(nearest_pt, farthest_pt);
    return (f32)((f64)span * half);
}

// func_8002FC40 (voice_get_status)
// Queries a controller-port voice / pak device status over the SI bus, retrying on a
// device-changed error; writes the status byte and returns the error code.
u32 caa_voice_get_status_native(s32 queue, s32 channel, u8& status_out) {
    u32 err = 0;
    u32 ptr = nm::addr::pif_ram_buffer;
    s32 retries = 2;
    native::core_si_get_access();
    // Send the request block and read the reply back.
    for (;;) {
        if (err != 4) {
            nm::pif_buffer_status() = 1;
            for (s32 i = 0; i < channel; ++i) {
                *P<s8>(ptr) = 0;
                ptr += 1;
            }
            nm::view::PifCmdPacketView(ptr).tx_len() = 1;            nm::view::PifCmdPacketView(ptr).rx_len() = 3;            nm::view::PifCmdPacketView(ptr).cmd() = static_cast<u8>(0);            nm::view::PifCmdPacketView(ptr).byte_6_s() = (s8)0xFE;
            nm::ref<s8>(nm::addr::pif_last_command) = (s8)0xFE;
            native::os_si_raw_start_dma(1, (s32)nm::addr::pif_ram_buffer);
            native::os_recv_mesg(queue, 0, 1);
        }
        native::os_si_raw_start_dma(0, (s32)nm::addr::pif_ram_buffer);
        native::os_recv_mesg(queue, 0, 1);
        ptr = nm::addr::pif_ram_buffer + (u32)channel;
        u8 b1 = static_cast<u8>(nm::view::PifCmdPacketView(ptr).rx_len());
        u8 b3 = static_cast<u8>(nm::view::PifCmdPacketView(ptr).arg0());
        u8 b4 = static_cast<u8>(nm::view::PifCmdPacketView(ptr).arg1());
        u8 b5 = static_cast<u8>(nm::view::PifCmdPacketView(ptr).arg2());
        err = (u32)(b1 & 0xC0U) >> 4;
        status_out = b5;
        // Decode the reply: wrong device, no device, or the status byte.
        if (err == 0) {
            if (b3 != 0 || b4 != 1) {
                err = 0xB;
            } else if (b5 & 4U) {
                err = 4;
            }
        } else {
            err = (err & 8U) ? 1U : 4U;
        }
        s32 prev = retries;
        if (err == 4) {
            retries -= 1;
            if (prev >= 0) {
                continue;
            }
        }
        break;
    }
    native::sh_si_release_access();
    return err;
}

u32 caa_voice_get_status(s32 queue, s32 channel, P<u8> status_out) {
    u8 status = 0;
    u32 err = caa_voice_get_status_native(queue, channel, status);
    *P<u8>(status_out.a) = status;
    return err;
}

// func_800E1024 (load_menu_text_texture)
// Builds the picture for a menu string in the given style and emits the display-list
// commands that load it as the current texture (in one or several strips). Returns the
// picture, or 0 if the string has none.
s32 caa_load_menu_text_texture(P<P<s32>> display_list, s32 text, s32 style) {
    u32 dl = *P<u32>(display_list.a);
    s32 pic = native::ui_menu_string_picture(text & 0x3FFFFF, style);
    if (pic == 0) {
        return 0;
    }
    // Styled text shares one palette; then set up the texture load.
    if (style >= 0) {
        native::awa_load_shared_palette_dl(dl);
    }
    u32 g = dl;
    nm::view::GfxView(g)[0].w0() = (s32)0xFD500000u;
    nm::view::GfxView(g)[0].w1() = static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a) - (s32)0x80000000u;
    nm::view::GfxView(g)[1].w0() = (s32)0xF5500000u;
    nm::view::GfxView(g)[1].w1() = 0x07000000;
    nm::view::GfxView(g)[2].w0() = (s32)0xE6000000u;
    nm::view::GfxView(g)[2].w1() = 0;
    nm::view::GfxView(g)[3].w0() = (s32)0xF3000000u;
    dl = g + 0x20u;

    s32 w = (s32)nm::view::TextTextureView(pic).pitch();
    s32 q1 = ((w < 0) ? (w + 0xF) : w) >> 4;
    s32 dxt_num = (q1 > 0) ? (q1 + 0x7FF) : 0x800;

    s32 w2 = (s32)nm::view::TextTextureView(pic).pitch();
    s32 h2 = (s32)nm::view::TextTextureView(pic).height();
    s32 texels = ((w2 * h2 + 3) >> 2) - 1;
    // Large pictures are loaded with the block-load variant.
    if (texels >= 0x800) {
        texels = 0x7FF;
    }
    s32 q2 = ((w2 < 0) ? (w2 + 0xF) : w2) >> 4;
    s32 dxt = (q2 <= 0) ? (dxt_num & 0xFFF) : (caa_div(dxt_num, q2) & 0xFFF);
    nm::view::GfxView(g)[3].w1() = (s32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt);

    u32 g2 = dl;
    nm::view::GfxView(g2)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g2)[0].w1() = 0;
    u32 w3 = (u32)static_cast<u16>(nm::view::TextTextureView(pic).pitch());
    nm::view::GfxView(g2)[1].w0() = (s32)((((((s32)(w3 << 16) >> 17) + 7) >> 3) & 0x1FF) << 9) | (s32)0xF5400000u;
    nm::view::GfxView(g2)[1].w1() = 0;
    nm::view::GfxView(g2)[2].w0() = (s32)0xF2000000u;
    s32 w4 = (s32)nm::view::TextTextureView(pic).pitch();
    s32 h4 = (s32)nm::view::TextTextureView(pic).height();
    nm::view::GfxView(g2)[2].w1() = (s32)(((((w4 - 1) * 4) & 0xFFF) << 12) | (((h4 - 1) * 4) & 0xFFF));
    *P<u32>(display_list.a) = g2 + 0x18u;
    return pic;
}

// func_800F6FA4 (ai_answer_target_strike)
// CPU reaction to a strike from its target. Depending on the target's state, range,
// difficulty and a skill roll it chooses to counter (plan 0x2F), block (0x2E), run an
// attack, back off (0x20) or pick from the strike-answer tables.
void caa_ai_answer_target_strike(void) {
    u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
    if (nm::view::WrestlerView(tgt).target_slot() != (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) {
        return;
    }
    // Target in state 7: a quick counter-or-block roll.
    if (nm::view::WrestlerView(tgt).state() == 7) {
        s32 base = (s32)*P<s16>(nm::addr::runner_answer_chances + (u32)((s32)nm::ai_difficulty_index() * 2));
        f64 mult = (nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() >= 0x64)
            ? nm::f64_1p15_2()
            : nm::f64_1p3_3();
        s32 plan = (native::core_chance_in_1000(LIFT_TRUNC_W_D((f64)base * mult)) != 0) ? 0x2F : 0x2E;
        native::ai_set_plan(plan);
        return;
    }
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    // Out of range: answer from the roll tables or with a running attack.
    if (nm::f64_200_5() < (f64)nm::view::AiRecordView(rec).estimate_of_68()) {
        s32 ch = LIFT_TRUNC_W_S((f32)*P<s16>(nm::addr::ai_strike_answer_chances + (u32)((s32)nm::ai_difficulty_index() * 2))
                              * *P<f32>(nm::addr::ai_strike_answer_factors + (u32)((s32)nm::ai_chance_index() * 4)));
        if (native::core_chance_in_1000(ch) != 0) {
            native::ai_pick_plan_from_table((s32)nm::addr::ai_strike_answer_roll_plan_table);
            return;
        }
        if (native::core_chance_in_1000(0xC8) != 0) {
            native::gcf_ai_choose_running_attack_plan(2);
            return;
        }
        native::ai_pick_plan_from_table((s32)nm::addr::ai_strike_answer_plan_table);
        return;
    }
    // In range: maybe retreat, otherwise weigh a counter against a block by strike kind.
    if (nm::view::AiRecordView(rec).difficulty() != 6
        && ((s32)nm::view::AiRecordView(rec).own_stamina_estimate() - (s32)nm::view::AiRecordView(rec).target_stamina_estimate()) >= 0x65
        && native::core_chance_in_1000(0x258) != 0) {
        native::ai_set_plan(0x20);
        return;
    }
    u32 rec_now = nm::ref<u32>(nm::addr::ai_record_now);
    f64 m12 = nm::f64_1p2_8();
    s32 tstate = nm::view::WrestlerView(nm::ai_target_now()).state();
    s32 val = LIFT_TRUNC_W_D((f64)(nm::view::AiRecordView(rec_now).skill_chance() + (s32)nm::view::AiRecordView(rec_now).own_spirit_estimate())
                             * m12 * (f64)*P<f32>(nm::addr::ai_strike_answer_factors + (u32)((s32)nm::ai_chance_index() * 4)));
    if (tstate == 0x23 || tstate == 0x26) {
        val = LIFT_TRUNC_W_D((f64)val * m12);
    } else if (tstate == 0x27) {
        val = LIFT_TRUNC_W_D((f64)val * nm::f64_1p35());
    }
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 diff = nm::view::AiRecordView(rec2).difficulty();
    if (diff >= 5 && diff < 7
        && (nm::view::WrestlerView(nm::ai_target_now()).control_flags() & 8U)
        && ((s32)nm::view::AiRecordView(rec2).target_stamina_estimate() - (s32)nm::view::AiRecordView(rec2).own_stamina_estimate()) >= 0x29) {
        val = 0x3E8;
    }
    if (native::core_chance_in_1000(val) != 0) {
        s32 ch = (nm::view::WrestlerView(nm::ai_target_now()).held_flags() & 1U)
            ? (s32)*P<s16>(nm::addr::runner_answer_chances + (u32)((s32)nm::ai_difficulty_index() * 2))
            : (s32)*P<s16>(nm::addr::ai_strike_answer_chances + (u32)((s32)nm::ai_difficulty_index() * 2));
        s32 plan = (native::core_chance_in_1000(ch) != 0) ? 0x2F : 0x2E;
        native::ai_set_plan(plan);
    }
}

// func_8010735C (ai_plan_69_wait_then_a_or_b)
// Plan 69: wait a random number of frames (range by difficulty, shorter when the target's
// special is ready), then press A or B at even odds; ends once situation 0x22 is over.
void caa_ai_plan_69_wait_then_a_or_b(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep != 1) {
        s32 below2 = (pstep < 2) ? 1 : 0;
        if (below2 == 0) {
            if (pstep == 2 && nm::view::AiRecordView(rec).own_situation() != 0x22) {
                native::ai_set_plan(0);
            }
        // Step 0: choose the random delay.
        } else if (pstep == 0) {
            u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
            s32 bit2 = (s32)(nm::view::WrestlerView(tgt).meter_flags() & 4U);
            s32 wbase = 0xF;
            s32 wspread;
            if (bit2 != 0) {
                wspread = 7;
            } else {
                s32 di2 = (s32)nm::ai_difficulty_index() * 2;
                wbase = (s32)*P<s16>(nm::addr::ai_plan_69_wait_bases + (u32)di2);
                wspread = (s32)*P<s16>(nm::addr::ai_plan_69_wait_spreads + (u32)di2);
                if (native::core_chance_in_1000(0x64) != 0) {
                    wbase = 0xF;
                    wspread = 5;
                }
            }
            s32 rnd = native::math_random_0_to_999();
            u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 next_ps = nm::view::AiRecordView(rec2).plan_step() + 1;
            nm::view::AiRecordView(rec2).plan_step() = next_ps;
            nm::view::AiRecordView(rec2).step_counter() = (wbase + caa_rem(rnd, wspread * 2)) - wspread;
        }
    // Step 1: count down, then press A or B.
    } else {
        s32 cnt = nm::view::AiRecordView(rec).step_counter() - 1;
        nm::view::AiRecordView(rec).step_counter() = cnt;
        if (cnt < 0) {
            s32 won = native::core_chance_in_1000(0x1F4);
            u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec3).buttons_pressed() = (won != 0) ? (s16)0x8000 : (s16)0x4000;
            u32 rec4 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 next_ps = nm::view::AiRecordView(rec4).plan_step() + 1;
            nm::view::AiRecordView(rec4).plan_step() = next_ps;
        }
    }
}

// func_8014110C (edited_superstar_changed)
// Checks whether the edited superstar differs from the stored roster record (name fields),
// then writes the edited moves, abilities and all four costumes back and saves that roster
// entry. Returns the "changed" result.
s32 caa_edited_superstar_changed(void) {
    s32 result = 0;
    u32 pick = (u32)native::mn_cursor_pick();
    s16 id = *P<s16>(pick);
    u32 copies = nm::ref<u32>(nm::addr::costume_copies);
    u32 roster = (u32)native::mn_superstar_roster_record((s32)id, 0);

    // Compare the two name strings with the stored ones.
    for (s32 k = 0; k < 0x14; ++k) {
        u8 a = *P<u8>(roster + (u32)k);
        u8 b = *P<u8>(copies + (u32)k);
        if (a == 0 && b == 0) {
            break;
        }
        if (a != b) {
            result = 1;
            break;
        }
    }
    for (s32 k = 0; k < 0xA; ++k) {
        u8 a = *P<u8>(roster + 0x15 + (u32)k);
        u8 b = *P<u8>(copies + 0x15 + (u32)k);
        if (a == 0 && b == 0) {
            break;
        }
        if (a != b) {
            result = 1;
            break;
        }
    }
    // Pack moves and abilities, copy the costumes and moveset, and save.
    native::wh_pack_moveset_moves(nm::editor_moves(), nm::moveset_copy());
    native::wh_pack_moveset_abilities(nm::editor_abilities(), static_cast<s32>(nm::moveset_copy() + 0xB8));
    for (s32 i = 0; i < 4; ++i) {
        s32 rec = native::mn_superstar_roster_record((s32)*P<s16>(pick), i);
        native::mem_copy_memory((s32)(nm::ref<u32>(nm::addr::costume_copies) + (u32)(i * 0x4E)), rec, 0x4E);
    }
    s32 ms = native::wh_superstar_moveset((s32)*P<s16>(pick));
    native::mem_copy_memory(nm::moveset_copy(), ms, 0xD8);
    native::roster_save_one((s32)*P<s16>(pick));
    return result;
}

// func_800E7658 (wrestler_state_30_after_dodge)
// State 30 (after a dodge): phase 0 drops any held object, plays the recovery animation and
// applies the move's effect; then the running/wall step runs until the timer ends and the
// wrestler returns to state 3.
void caa_wrestler_state_30_after_dodge(P<void> step) {
    u32 st = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
    } else {
        native::cfg_release_held_object((s32)man, 0);
        u32 m2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        native::ama_start_animation((s32)m2, 0x2ECA, 2);
        u32 m3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        u16 rf = (u16)(nm::view::WrestlerView(m3).run_flags() | 0x1A0U);
        nm::view::WrestlerView(m3).run_flags() = rf;
        native::wrs_set_current_move((s32)static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0x1F);
        u32 m4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        native::wh_copy_move_to_other((s32)m4, (s32)m4);
        native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a), (s32)static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a));
        u32 m5 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 next_p = nm::view::WrestlerView(m5).phase() + 1;
        nm::view::WrestlerView(m5).phase() = next_p;
    }
    // Later phases: keep moving, then leave the state when the timer runs out.
    native::ringstage_running_wall_step((s32)st, 1);
    u32 m6 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s16 left = nm::view::WrestlerView(m6).anim_frames_left();
    if (left <= 0) {
        nm::view::WrestlerView(m6).run_flags() = (u16)(nm::view::WrestlerView(m6).run_flags() & 0xFEFFU);
        u32 m7 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        if (nm::view::WrestlerView(m7).unknown_b8() <= 0) {
            nm::view::WrestlerView(m7).spirit_floor() = 0;
        } else {
            nm::view::WrestlerView(m7).run_flags() = (u16)(nm::view::WrestlerView(m7).run_flags() & 0xFF7FU);
        }
        u32 m8 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 b8 = (s32)static_cast<u16>(nm::view::WrestlerView(m8).unknown_b8()) + 1;
        nm::view::WrestlerView(m8).unknown_b8() = (s16)b8;
        native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a), 3);
        u32 m9 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        nm::view::WrestlerView(m9).phase() = 2;
        u32 m10 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        u8 tb = (u8)(nm::view::WrestlerView(m10).tie_up_bits() & 0xFDU);
        nm::view::WrestlerView(m10).tie_up_bits() = tb;
    }
}

// func_801158A8 (draw_menu_text_id_at)
// Draws the menu text with id `text` at (x, y) in a style, fitted into width `arg4` (scaled
// down or clipped according to flags). Returns the drawn width, or 0 if there is no text.
s32 caa_draw_menu_text_id_at_dl(u32& dl, s32 text, s32 x, s32 y, s32 arg4, s32 flags) {
    if (text == 0) {
        return 0;
    }
    {
        ArcadeMenuNameTag tag{};
        if (arcade_name_art_lookup_text(text, &tag)) {
            const std::filesystem::path menu_art = arcade_name_art_menu(tag.sup, tag.costume, tag.is_short);
            if (!menu_art.empty()) {
                const float out_h = ((flags & 2) || (flags & 1)) ? 15.0f : 16.0f;
                const float max_w = (arg4 > 0) ? float(arg4) : 160.0f;
                const float bx0 = (flags & 0x20) ? float(x)
                                : (flags & 0x10) ? float(x) - max_w
                                : float(x) - 0.5f * max_w;
                const float bx1 = bx0 + max_w;
                const float by0 = float(y) - 0.5f * out_h;
                const float by1 = by0 + out_h;
                const int align = (flags & 0x20) ? -1 : ((flags & 0x10) ? 1 : 0);
                arcade_hd::OverlayCmd c;
                c.path = menu_art;
                arcade_name_art_fit_rect(bx0, bx1, by0, by1, arcade_name_art_png_aspect(menu_art), align,
                                         &c.x0, &c.x1, &c.y0, &c.y1);
                c.alpha = 1.0f;
                c.rgb = 1.0f;
                c.flags = arcade_hd::NONE;
                nm::view::GfxView(dl)[0].w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                nm::view::GfxView(dl)[0].w1_u() = arcade_view_queue_hd_overlay(c);
                dl += 8u;
                return static_cast<s32>(c.x1 - c.x0 + 0.5f);
            }
        }
    }
    s32 base_style = ((flags & 0x40) != 0) ? 0x31 : 0;
    s32 bit0 = flags & 1;
    s32 style = (bit0 != 0) ? (base_style | 0x8030) : (base_style | 0x30);
    s32 pic = native::tfs_menu_text_picture(text, style);
    if (pic == 0) {
        return 0;
    }
    s32 scaled = 0;
    s32 out_w;
    s32 out_h;
    // Work out the output width and alignment from the flags.
    if ((flags & 2) || bit0 != 0) {
        scaled = 1;
        s32 ph = (s32)nm::view::TextTextureView(pic).height();
        out_w = caa_div((s32)nm::view::TextTextureView(pic).width() * 0x16, ph);
        out_h = 0xF;
    } else {
        out_w = (s32)nm::view::TextTextureView(pic).width();
        out_h = (s32)nm::view::TextTextureView(pic).height();
    }
    if (arg4 < out_w) {
        scaled = 1;
        out_w = arg4;
    }
    s32 draw_x = x;
    if (!(flags & 0x20)) {
        draw_x = (flags & 0x10) ? (x - out_w) : (x - (out_w / 2));
    }
    nm::view::GfxView(dl)[0].w0() = (s32)0xFA000000u;
    nm::view::GfxView(dl)[0].w1() = (flags & 0x80) ? (s32)0xD60006FFu : 0xFF;
    dl += 8u;

    // Draw at natural size or scaled.
    if (scaled == 0) {
        nm::view::GfxView(dl)[0].w0() = (s32)0xE3000C00u;
        nm::view::GfxView(dl)[0].w1() = 0;
        dl += 8u;
        native::htm_draw_image_in_tiles_dl(dl, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, draw_x, y - (out_h / 2), (s32)nm::view::TextTextureView(pic).pitch(), (s32)nm::view::TextTextureView(pic).height(), (s32)nm::view::TextTextureView(pic).pitch(), (s32)nm::view::TextTextureView(pic).height());
    } else {
        nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000u;
        nm::view::GfxView(dl)[0].w1() = 0xF3748;
        nm::view::GfxView(dl)[1].w0() = (s32)0xE3000C00u;
        nm::view::GfxView(dl)[1].w1() = 0x80000;
        dl += 0x10u;
        native::rom_draw_image_in_tiles_scaled_dl(dl, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, draw_x, y - (out_h / 2), (s32)nm::view::TextTextureView(pic).width(), (s32)nm::view::TextTextureView(pic).height(), out_w, out_h, (s32)nm::view::TextTextureView(pic).pitch());
    }
    return out_w;
}

s32 caa_draw_menu_text_id_at(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 arg4, s32 flags) {
    u32 dl = *P<u32>(display_list.a);
    const u32 orig_dl = dl;
    const s32 ret = caa_draw_menu_text_id_at_dl(dl, text, x, y, arg4, flags);
    if (dl != orig_dl) {
        *P<u32>(display_list.a) = dl;
    }
    return ret;
}

// func_8012B4B0 (wrestler_state_185_strike_on_ladder)
// State 185 (strike on a ladder): stays attached to the ladder, picks a strike animation by
// the direction to the target, applies the strike when it connects, and ends with the
// animation.
void caa_wrestler_state_185_strike_on_ladder(P<void> step) {
    u32 st = step.a;
    if (native::maf_attach_to_ladder(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a))) != 0) {
        return;
    }
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    s32 below2 = (phase < 2) ? 1 : 0;
    if (phase != 1) {
        if (below2 == 0) {
            if (phase == 2) {
                native::maf_on_animation_ending((s32)st, 0);
            }
        // Phase 0: choose the strike direction relative to the facing and start it.
        } else if (phase == 0) {
            s32 diff = native::math_angle_difference(nm::view::WrestlerView(man).facing(), nm::view::WrestlerView(man).travel_angle());
            s32 mag = (native::math_iabs(diff) < 0x756) ? 1 : 0;
            u32 dir;
            if (mag == 0) {
                dir = 2;
            } else {
                s32 mag2 = (native::math_iabs(diff) < 0xAA) ? 1 : 0;
                s32 inv = ~diff;
                dir = (mag2 != 0) ? 2U : ((u32)inv >> 31);
            }
            native::wrs_set_current_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), (s32)(dir | 0x54U));
            s32 m3 = static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            native::ama_start_animation(m3, (s32)(dir + 0x32AFU), 6);
            u32 m4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            s32 next_p = nm::view::WrestlerView(m4).phase() + 1;
            nm::view::WrestlerView(m4).phase() = next_p;
        }
    // Phase 1: hit detection.
    } else {
        s32 tgt = native::gla_find_strike_target((s32)man, 0, 0x19);
        if (tgt != -1) {
            u32 m5 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            s32 next_p = nm::view::WrestlerView(m5).phase() + 1;
            nm::view::WrestlerView(m5).phase() = next_p;
            s32 m6 = static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            native::glb_apply_strike_to_target(m6, tgt, 1);
        }
        native::maf_on_animation_ending((s32)st, 0);
    }
}

// func_8002985C (start_sound_on_free_channel)
// Starts a sound on a free general channel (4 and up), or steals the lowest-priority one if
// the new sound outranks it. Sets the channel up from the bank entry and returns the new
// sound handle, or 0 when no channel could be used.
s32 caa_start_sound_on_free_channel(P<void> bank, s32 sound, s32 volume, s32 pan, s32 priority) {
    u32 best_ch = 0u;
    s32 prio = priority;
    if (prio == -1) {
        prio = *P<s32>(bank.a + (u32)(sound * 8) + 0x1C);
    }
    s32 ch_idx = 4;
    u32 ch = nm::ref<u32>(nm::addr::sound_channels_b);
    s32 lowest_prio = prio + 1;
    // Look for an idle channel, remembering the lowest-priority busy one.
    if (nm::sound_channel_count() > 4) {
        for (;;) {
            if (nm::view::SoundChannelView(ch).script() == 0) {
                native::agm_reset_sound_channel((s32)ch);
                s32 handle = nm::sound_handle_counter();
                nm::view::SoundChannelView(ch).sound() = (s16)sound;
                nm::view::SoundChannelView(ch).bank() = bank.a;
                nm::view::SoundChannelView(ch).volume() = (s16)volume;
                nm::view::SoundChannelView(ch).pan_scale() = (s16)pan;
                nm::view::SoundChannelView(ch).priority() = prio;
                nm::view::SoundChannelView(ch).handle() = handle;
                s32 wave = nm::view::SoundBankView(bank.a).sound_array();
                nm::sound_handle_counter() = handle + 1;
                if (wave != 0) {
                    nm::view::SoundChannelView(ch).wave_data() = wave;
                }
                s32 scr = *P<s32>(bank.a + (u32)(sound * 8) + 0x18);
                s32 res = nm::view::SoundChannelView(ch).handle();
                nm::view::SoundChannelView(ch).script_start() = scr;
                nm::view::SoundChannelView(ch).script() = scr;
                return res;
            }
            ++ch_idx;
            if (static_cast<u32>(nm::view::SoundChannelView(ch).bank()) != 0) {
                s32 cp = nm::view::SoundChannelView(ch).priority();
                if (cp < lowest_prio) {
                    lowest_prio = cp;
                    best_ch = ch;
                }
            }
            ch += 0x13C;
            if (ch_idx >= nm::sound_channel_count()) {
                break;
            }
        }
    }
    // None idle: steal the remembered channel if its priority is lower.
    if (lowest_prio < prio) {
        native::agm_reset_sound_channel((s32)best_ch);
        s32 handle = nm::sound_handle_counter();
        nm::view::SoundChannelView(best_ch).sound() = (s16)sound;
        nm::view::SoundChannelView(best_ch).bank() = bank.a;
        nm::view::SoundChannelView(best_ch).volume() = (s16)volume;
        nm::view::SoundChannelView(best_ch).pan_scale() = (s16)pan;
        nm::view::SoundChannelView(best_ch).priority() = prio;
        nm::view::SoundChannelView(best_ch).handle() = handle;
        s32 wave = nm::view::SoundBankView(bank.a).sound_array();
        nm::sound_handle_counter() = handle + 1;
        if (wave != 0) {
            nm::view::SoundChannelView(best_ch).wave_data() = wave;
        }
        s32 scr = *P<s32>(bank.a + (u32)(sound * 8) + 0x18);
        s32 res = nm::view::SoundChannelView(best_ch).handle();
        nm::view::SoundChannelView(best_ch).script_start() = scr;
        nm::view::SoundChannelView(best_ch).script() = scr;
        return res;
    }
    return 0;
}

// func_800E99D0 (start_move_preview)
// Starts a move preview in the editor: launches the animations, then places and turns the
// two or three preview men according to the flags the move returns (distance, angle,
// third man, mirrored set-ups).
void caa_start_move_preview(s32 choice) {
    s32 res = native::pmc_start_move_preview_animations(choice);
    if (res & 0x1000) {
        nm::move_preview_flags() = nm::move_preview_flags() | 0x01000000;
    }
    // Starting distance and angle.
    if (res & 0x4000) {
        nm::preview_place_distance() = 0xC8;
        nm::preview_place_distance_2() = -0x200;
    } else {
        nm::preview_place_distance() = 0x28;
        nm::preview_place_distance_2() = -0x280;
    }
    nm::preview_place_angle() = (res & 0x2000) ? 0 : 0x40;
    s32 dist = res & 0xFF;
    nm::preview_man_2_z() = (s16)(-dist);
    nm::preview_man_1_z() = (s16)(-dist);
    nm::actor_mark_2() = 0x400;
    nm::entrance_walk_path() = dist;
    nm::preview_man_2_x() = 0;
    nm::preview_man_1_x() = 0;
    nm::preview_man_places() = 0;
    nm::preview_man_2_y() = 0;
    nm::preview_man_1_y() = 0;
    nm::preview_man_0_y() = 0;
    nm::preview_man_0_z() = (s16)dist;
    nm::preview_man_angles() = -0x400;
    nm::preview_man_1_angle() = 0x400;
    // Third participant: his angle and the alternative triangle layout.
    if (res & 0x800) {
        nm::preview_man_2_angle() = (nm::scene_men_count() & 0x100) ? -0x400 : 0x400;
        if (nm::scene_men_count() & 0x200) {
            nm::preview_man_0_z() = (s16)dist;
            nm::preview_man_1_z() = (s16)(-dist);
            nm::preview_man_2_z() = 0;
        } else {
            s32 wp = nm::entrance_walk_path();
            nm::preview_man_angles() = -0x2AB;
            nm::preview_man_1_angle() = -0x555;
            nm::preview_man_places() = 0x32;
            nm::preview_man_1_x() = -0x32;
            nm::preview_man_1_z() = (s16)wp;
            nm::preview_man_2_z() = (s16)(-wp);
        }
    } else {
        s32 mc = nm::scene_men_count();
        if (mc & 0x200) {
            nm::preview_man_angles() = 0x400;
        }
        if (mc & 0x100) {
            nm::preview_man_1_angle() = -0x400;
        }
    }
    // Apply the places to the three preview actors.
    for (s32 i = 0; i < 3; ++i) {
        u32 off = (u32)(i * 0x10);
        *P<u16>(nm::addr::preview_actor_angles + off) = *P<u16>(nm::addr::preview_man_angles + off);
        *P<u16>(nm::addr::preview_man_turned_x + off) = *P<u16>(nm::addr::preview_man_places + off);
        *P<u16>(nm::addr::preview_man_turned_y + off) = *P<u16>(nm::addr::preview_man_0_y + off);
        *P<u16>(nm::addr::preview_man_turned_z + off) = *P<u16>(nm::addr::preview_man_0_z + off);
        *P<s32>(nm::addr::entrance_actor_phases + (u32)(i * 4)) = -2;
    }
}

// func_8010E7F4 (wrestler_state_63_being_seated_in_corner)
// State 63 (being seated in the corner): phase 0 starts the seating animation (paired with
// the attacker when there is one), the timed phase finishes it and moves to state 0x34,
// and phase 2 computes the down time when the animation ends.
void caa_wrestler_state_63_being_seated_in_corner(P<void> step) {
    u32 st = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    s32 below2 = (phase < 2) ? 1 : 0;
    if (phase != 1) {
        if (below2 == 0) {
            if (phase == 2) {
                if (native::maf_on_animation_ending((s32)st, 0x25D) != 0) {
                    u32 m2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                    s32 dt = native::gce_compute_down_time(P<void>(m2), P<void>(0u), 2u, 0);
                    nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).down_timer() = (s16)dt;
                    u32 m3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                    nm::view::WrestlerView(m3).roll_factor() = 0;
                }
            }
        // Phase 0: start the animation, pairing states with the attacker if present.
        } else if (phase == 0) {
            s32 tb = (s32)(nm::view::WrestlerView(man).tie_up_bits() & 6U);
            if (tb != 0) {
                native::ama_start_animation((s32)man, 0x2F32, 3);
                u32 m4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a);
                native::awa_set_pair_states((s32)m4, 0x3E, tgt, 0x3F);
                nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).phase() = 1;
                u32 tgt2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
                nm::view::WrestlerView(tgt2).phase() = 2;
            } else {
                u32 tgt3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
                s32 af = (s32)nm::view::WrestlerView(tgt3).anim_file();
                native::ama_start_animation((s32)man, af + 1, 3);
                u32 tgt4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
                u32 m6 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                nm::view::WrestlerView(m6).grab_flags() = nm::view::WrestlerView(tgt4).grab_flags();
                u32 m7 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                s32 next_p = nm::view::WrestlerView(m7).phase() + 1;
                nm::view::WrestlerView(m7).phase() = next_p;
            }
        }
    // Timed phase: finish and change state.
    } else {
        s16 left = nm::view::WrestlerView(man).anim_frames_left();
        if (left == phase) {
            native::wrs_finish_animation_file((s32)man);
            native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0x34);
        }
    }
}

// Host-array mirror of ama_bracket_advance_line_points.
static s32 caa_bracket_advance_line_points_native(s16 out_pts[4], s32 arg3) {
    s16 match_pts[6]{};
    s32 ecount = (s32)nm::entrant_count();
    s32 result;
    if (nm::bracket_match() == ecount - 2 && ecount >= 9) {
        s32 mres = nm::match_result();
        out_pts[3] = 0x18;
        out_pts[2] = 0;
        s32 base_byte = (s32)nm::view::CharPairView(nm::addr::entrant_count).c1();
        if (mres == 1) {
            native::gce_bracket_match_points_native(P<void>(nm::addr::tournament_phase), (s32)(s8)(base_byte - 4), match_pts, arg3);
            result = 1;
        } else {
            native::gce_bracket_match_points_native(P<void>(nm::addr::tournament_phase), (s32)(s8)(base_byte - 3), match_pts, arg3);
            result = 0;
        }
        out_pts[0] = match_pts[4];
        out_pts[1] = match_pts[5];
    } else {
        native::gce_bracket_match_points_native(P<void>(nm::addr::tournament_phase), (s32)nm::bracket_match_low_byte(), match_pts, arg3);
        out_pts[2] = match_pts[4];
        out_pts[3] = match_pts[5];
        s16 x0 = match_pts[0];
        s16 x1 = match_pts[2];
        if (x0 != x1) {
            if ((x0 < 0 && x0 < x1) || (x0 > 0 && x1 < x0)) {
                match_pts[0] = x1;
            } else {
                match_pts[2] = x0;
            }
        }
        if (nm::match_result() == 1) {
            out_pts[0] = match_pts[0];
            out_pts[1] = match_pts[1];
            result = 1;
        } else {
            out_pts[0] = match_pts[2];
            out_pts[1] = match_pts[3];
            result = 0;
        }
    }
    return result;
}

// Host-array mirror of hfs_move_bracket_marker_along_line.
static void caa_move_bracket_marker_along_line_native(const s16 line[4]) {
    s32 x0 = line[0];
    s32 y0 = line[1];
    s32 x1 = line[2];
    s32 y1 = line[3];
    s32 dx = (x0 - x1 < 0) ? (x1 - x0) : (x0 - x1);
    s32 dy = (y0 - y1 < 0) ? (y1 - y0) : (y0 - y1);
    s32 scaled = (dx + dy) * nm::result_reveal_progress();
    if (scaled < 0) scaled += 0xFF;
    s32 dist = scaled >> 8;
    s32 px;
    s32 py;
    if (dist < dx) {
        px = x0 - LIFT_DIV((x0 - x1) * dist, dx);
        py = y0;
    } else {
        px = x1;
        py = y0 - LIFT_DIV((y0 - y1) * (dist - dx), dy);
    }
    P<void> marker(static_cast<s32>(nm::bracket_widgets()) + 0x88);
    nm::view::MenuRowView(marker).x() = (f32)(nm::select_slide_offset() + px);
    nm::view::MenuRowView(marker).y() = (f32)((f64)py + nm::f64_24());
}

// func_8010FE8C (advance_bracket_winner)
// Advances a knock-out bracket after a result: reveals the winner along the bracket line,
// records the result, and moves on to the next match or the final. Returns the next match
// code (or the unchanged result while the reveal is still animating).
s32 caa_advance_bracket_winner(P<void> match, s32 arg2, s32 arg3) {
    s16 line_points[4]{};
    s32 dir = caa_bracket_advance_line_points_native(line_points, arg3);
    s32 result = -1;
    s32 winner;
    s32 loser;
    if (dir != 0) {
        winner = (s32)nm::view::TournamentMatchRecView(match.a).entrant_a();
        loser = (s32)nm::view::TournamentMatchRecView(match.a).entrant_b();
    } else {
        winner = (s32)nm::view::TournamentMatchRecView(match.a).entrant_b();
        loser = (s32)nm::view::TournamentMatchRecView(match.a).entrant_a();
    }
    nm::bracket_entrant_a() = -1;
    nm::bracket_entrant_b() = -1;
    u32 widgets = static_cast<u32>(nm::bracket_widgets());
    u32 row1 = widgets + 0x88;

    // Reveal finished: move to the next match, or set up the final pairing.
    if (nm::result_reveal_phase() == 2) {
        if (native::eng_step_result_reveal_progress(0) != 0) {
            s32 next_code = static_cast<s32>(native::mn_bracket_entry_byte_2(nm::bracket_match()));
            if (next_code != 0) {
                u32 idx_off = (u32)((next_code & 0xF) * 8);
                if (next_code & 0x80) {
                    *P<s8>(nm::addr::bracket_match_entrant_b + idx_off) = (s8)winner;
                } else {
                    *P<s8>(nm::addr::bracket_match_entrant_a + idx_off) = (s8)winner;
                }
                native::ama_step_tournament_match(2);
            } else {
                s32 ec = (s32)nm::entrant_count();
                nm::bracket_entrant_a() = (s16)winner;
                nm::bracket_entrant_b() = (s16)loser;
                s32 last = ec - 1;
                nm::bracket_match() = last;
                *P<s8>(nm::addr::bracket_match_entrant_a + (u32)(last * 8)) = (s8)winner;
                result = winner;
                *P<s8>(nm::addr::bracket_match_entrant_b + (u32)(nm::bracket_match() * 8)) = (s8)loser;
            }
            nm::result_reveal_phase() = 1;
        }
    } else {
        // First call for this result: fill the result record and start the reveal.
        s32 mr = nm::match_result();
        s32 bm = nm::bracket_match();
        s32 filt = ((u32)(mr - 3) >= 2U) ? mr : 0;
        native::eng_fill_result_record((s32)(nm::addr::tournament_match_records + (u32)(bm * 8)), filt);
        if (filt != 0) {
            nm::result_reveal_progress() = 1;
            nm::result_reveal_step() = 8;
            nm::result_reveal_phase() = 2;
            nm::view::MenuRowView(row1).label() = (s16)(winner | 0x1300);
            if (winner >= nm::bracket_half_b()) {
                nm::view::MenuRowView(row1).label() = (s16)(winner | 0x1380);
            }
        }
    }

    // While revealing, slide the marker along the line.
    if (nm::result_reveal_progress() != 0) {
        u16 fl = nm::view::MenuRowView(row1).flags();
        nm::view::MenuRowView(row1).alpha() = (s8)0xFF;
        nm::view::MenuRowView(row1).flags() = (u16)(fl & 0xFFF0U);
        caa_move_bracket_marker_along_line_native(line_points);
        return result;
    }
    nm::view::MenuRowView(row1).flags() = (u16)(nm::view::MenuRowView(row1).flags() | 1U);
    return result;
}

// func_80140D48 (step_menu_widget)
// Steps one menu widget: waits out its start delay, runs every effect whose bit is set
// (glide, spin, fade, pulse, scale, dissolve, orbit, glow, flashes, flicker, palette
// cycle) and rebuilds its matrix.
void caa_step_menu_widget(P<void> widget) {
    u32 w = widget.a;
    u8 delay = nm::view::WidgetView(w).delay();
    if (delay != 0) {
        nm::view::WidgetView(w).delay() = (u8)(delay - 1);
        return;
    }
    if (static_cast<u8>(nm::view::WidgetView(w).mode()) == 0x80) {
        return;
    }
    s32 fx = nm::view::WidgetView(w).effects();
    if (fx == 0) {
        return;
    }
    if (fx & 1) native::sls_step_widget_glide(P<void>(w));
    if (fx & 2) native::gta_step_widget_spin(P<void>(w));
    if (fx & 8) native::hfs_step_widget_fade(P<void>(w));
    if (fx & 4) native::hfs_step_widget_fade(P<void>(w));
    if (fx & 0x10) native::chs_step_widget_pulse((s32)w);
    if (fx & 0x20) native::sls_step_widget_scale(P<void>(w));
    if (fx & 0x40) native::ama_step_widget_dissolve((s32)w);
    if (fx & 0x80) native::awa_step_widget_orbit((s32)w);
    if (fx & 0x200) native::brc_step_widget_glow((s32)w);
    if (fx & 0x400) native::pmc_step_widget_green_flash((s32)w);
    if (fx & 0x800) native::pmc_step_widget_blue_flash((s32)w);
    if (fx & 0x1000) native::pmc_step_widget_flicker((s32)w);
    if (fx & 0x2000) native::gta_step_widget_palette_cycle(P<void>(w));
    f32 m[4][4];
    native::chs_make_widget_matrix_native(m, nm::view::WidgetView(w).x(), nm::view::WidgetView(w).y(), nm::view::WidgetView(w).angle(), nm::view::WidgetView(w).scale_x(), nm::view::WidgetView(w).scale_y());
    native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, w + 0xA4u);
}

// func_80114E50 (weapon_entry_at)
// Writes the name of the n-th weapon shown in the editor list into `out` (after a length
// byte). Entries below 21 skip weapons that are not in the `unlocked` list.
void caa_weapon_entry_at(u32 n, P<u8> out, s32 count, P<s16> unlocked) {
    s32 src;
    s32 len;
    if (n >= 0x15U) {
        *P<u8>(out.a) = 0xFF;
        src = (s32)nm::addr::rom_label_error;
        len = nm_arg<s32>(native::str_length(src));
    } else {
        s32 rem = (s32)n;
        s32 i = 0;
        for (; i < 0x15; ++i) {
            u8 wid = *P<u8>(nm::addr::weapon_list_ids + (u32)i);
            s32 j = 0;
            for (; j < count; ++j) {
                if ((s32)wid == (s32)*P<s16>(unlocked.a + (u32)(j * 2))) {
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
        *P<u8>(out.a) = *P<u8>(nm::addr::weapon_list_ids + (u32)i);
        src = *P<s32>(nm::addr::weapon_name_pointers + (u32)(i * 4));
        len = nm_arg<s32>(native::str_length(src));
    }
    native::mem_copy_memory(src, (s32)(out.a + 1), len + 1);
}

// func_8011CB80 (draw_effect_record_sprite)
// Emits the texture load and vertices for one frame of an effect record's sprite; does
// nothing if the frame has no texture.
void caa_draw_effect_record_sprite(s32 list, P<void> record, s32 frame_index) {
    u32 rec = record.a;
    u32 sprite = static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).sprite()).a);
    u32 cur = *P<u32>((u32)list);
    s32 tex = native::ovl_effect_frame_texture((s32)nm::view::EffectSpriteRecView(sprite).flags() + frame_index);
    if (tex != 0) {
        nm::view::GfxView(cur)[0].w0() = (s32)0xFD500000u;
        nm::view::GfxView(cur)[0].w1() = tex - (s32)0x80000000u;
        nm::view::GfxView(cur)[1].w0() = (s32)0xF5500000u;
        u32 sp2 = static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).sprite()).a);
        nm::view::GfxView(cur)[1].w1() = (s32)(((nm::view::EffectSpriteRecView(sp2).b_e() & 0xFU) << 14) | (((nm::view::EffectSpriteRecView(sp2).b_d() & 0xFU) * 0x10U) | 0x07000000U));
        nm::view::GfxView(cur)[2].w0() = (s32)0xE6000000u;
        nm::view::GfxView(cur)[2].w1() = 0;
        nm::view::GfxView(cur)[3].w0() = (s32)0xF3000000u;

        s32 w1 = 1 << (*P<u8>(static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).sprite()).a) + 0xD) & 31);
        s32 q1 = ((w1 < 0) ? (w1 + 0xF) : w1) >> 4;
        s32 dxt_num = (q1 > 0) ? (q1 + 0x7FF) : 0x800;

        u32 sp3 = static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).sprite()).a);
        s32 w2 = 1 << (nm::view::EffectSpriteRecView(sp3).b_d() & 31);
        s32 texels = (((w2 << (nm::view::EffectSpriteRecView(sp3).b_e() & 31)) + 3) >> 2) - 1;
        if (texels >= 0x800) {
            texels = 0x7FF;
        }
        s32 q2 = ((w2 < 0) ? (w2 + 0xF) : w2) >> 4;
        s32 dxt = (q2 <= 0) ? (dxt_num & 0xFFF) : (caa_div(dxt_num, q2) & 0xFFF);
        nm::view::GfxView(cur)[3].w1() = (s32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt);

        nm::view::GfxView(cur)[4].w0() = (s32)0xE7000000u;
        nm::view::GfxView(cur)[4].w1() = 0;
        s32 w3 = 1 << (*P<u8>(static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).sprite()).a) + 0xD) & 31);
        nm::view::GfxView(cur)[5].w0() = (s32)((((((w3 >> 1) + 7) >> 3) & 0x1FF) << 9) | (s32)0xF5400000u);
        u32 sp4 = static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).sprite()).a);
        nm::view::GfxView(cur)[5].w1() = (s32)(((nm::view::EffectSpriteRecView(sp4).b_e() & 0xFU) << 14) | ((nm::view::EffectSpriteRecView(sp4).b_d() & 0xFU) * 0x10U));
        nm::view::GfxView(cur)[6].w0() = (s32)0xF2000000u;
        u32 sp5 = static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).sprite()).a);
        nm::view::GfxView(cur)[6].w1() = (s32)((((((1 << (nm::view::EffectSpriteRecView(sp5).b_d() & 31)) - 1) * 4) & 0xFFF) << 12)
                                  | (((((1 << (nm::view::EffectSpriteRecView(sp5).b_e() & 31)) - 1) * 4) & 0xFFF)));
        nm::view::GfxView(cur)[7].w0() = (s32)0xDE000000u;
        nm::view::GfxView(cur)[7].w1() = *P<s32>(static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).sprite()).a));
        cur += 0x40;
    }
    *P<u32>((u32)list) = cur;
}

// func_8012B1EC (wrestler_state_182_jump_from_ladder)
// State 182 (jump from a ladder): take-off (knocking the ladder), a timed rise, the fall
// until the wrestler reaches the floor, then the landing animation.
void caa_wrestler_state_182_jump_from_ladder(P<void> step) {
    u32 st = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    s32 below2 = (phase < 2) ? 1 : 0;
    if (phase != 1) {
        if (below2 == 0) {
            if (phase != 2) {
                if (phase == 3) {
                    native::ama_start_animation((s32)man, 0x32AE, 1);
                    native::eng_push_out_of_walls((s32)man, 0x40800000, 0, 0xFFFFE);
                    native::maf_on_animation_ending((s32)st, 0);
                }
            // Phase 2: falling - move by the jump vector until the floor is reached.
            } else {
                native::ama_start_animation((s32)man, 0x32AD, 9);
                native::eng_push_out_of_walls((s32)man, 0x40800000, 0, 0xFFFFE);
                native::qcs_move_wrestler_by((s32)man, (s32)(man + 0x288));
                f32 dh = nm::view::WrestlerView(man).dive_height_step();
                f64 m3 = nm::f64_minus_3_3();
                s32 bit0 = (s32)(nm::view::WrestlerView(man).area_bits() & 1U);
                nm::view::WrestlerView(man).dive_height_step() = (f32)((f64)dh + m3);
                f32 floor_y = (bit0 != 0) ? 100.0f : 10.0f;
                if (nm::view::WrestlerView(man).height_1cc() <= floor_y) {
                    nm::view::WrestlerView(man).y() = (f32)((f64)floor_y - nm::f64_10_5());
                    native::eng_set_phase((s32)man, 3);
                }
            }
        // Phase 0: take-off, and the ladder is knocked.
        } else if (phase == 0) {
            native::ama_start_animation((s32)man, 0x32AC, 9);
            u32 m2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            native::gwm_knock_match_object(nm::view::WrestlerView(m2).ladder(), 1u, P<void>(0u), 0);
            u16 ab = nm::view::WrestlerView(man).area_bits();
            s32 lad = nm::view::WrestlerView(man).ladder();
            nm::view::WrestlerView(man).area_bits() = (u16)(ab & 0xFFE7U);
            s32 side = nm::view::WrestlerView(man).side();
            nm::view::MatchObjectView(nm::addr::match_objects + (u32)(lad * 0xB4)).climber_side(side) = -1;
            s32 next_p = nm::view::WrestlerView(man).phase() + 1;
            nm::view::WrestlerView(man).phase() = next_p;
        }
    } else {
        s16 left = nm::view::WrestlerView(man).anim_frames_left();
        if (left == phase) {
            nm::view::WrestlerView(man).slide_x() = 0.0f;            nm::view::WrestlerView(man).slide_z() = 0.0f;            nm::view::WrestlerView(man).dive_height_step() = -20.0f;
            native::eng_set_phase((s32)man, 2);
        }
    }
}

// func_801430DC (open_parts_page)
// Opens the editor page for one body part: positions and slides in the part rows, unpacks
// the colour row, sends the other rows to the back layer, and keeps linked parts' colours
// in step.
void caa_open_parts_page(s32 action) {
    native::util_actor_looks(0);
    u32 rows = static_cast<u32>(nm::part_page_rows());
    u32 row9 = rows + 9 * 0x88;
    s32 part_idx = (s32)nm::view::MenuRowView(row9).label_index();
    u32 cursor_row = rows + (u32)nm::view::MenuRowView(rows)[9].flag_63() * 0x88;
    nm::view::MenuRowView(cursor_row).kind_data() = (s16)nm::view::MenuRowView(cursor_row).flag_63();
    // Re-opening vs. first opening: clamp choices or set the cursor to the current choice.
    if (action != 0) {
        s32 idx = (s32)nm::view::MenuRowView(row9).choice() + (s32)nm::view::MenuRowView(row9).list_top();
        u8 ch = *P<u8>(nm::addr::cursor_part_choices + (u32)idx);
        nm::view::MenuRowView(cursor_row).kind_data() = (s16)ch;
        *P<u8>(nm::addr::part_choices + (u32)part_idx) = ch;
        u16 w78 = static_cast<u16>(nm::view::MenuRowView(row9).word_78());
        nm::view::MenuRowView(row9).word_7a() = static_cast<u16>(nm::view::MenuRowView(row9).list_count());
        nm::view::MenuRowView(row9).word_7c() = w78;
        native::hfs_clamp_part_choices();
    } else {
        nm::view::MenuRowView(row9).flags() = (u16)(nm::view::MenuRowView(row9).flags() | 2U);
        native::mn_set_cursor_part_choice((s32)*P<s8>(nm::addr::part_choices + (u32)part_idx));
        nm::view::MenuRowView(cursor_row).list_count() = static_cast<u16>(nm::view::MenuRowView(row9).word_7a());
        nm::view::MenuRowView(cursor_row).word_78() = nm::view::MenuRowView(row9).word_7c();
    }
    u32 cdef = static_cast<u32>(P<void>(nm::view::MenuRowView(cursor_row).def()).a);
    nm::view::MenuRowView(row9).x() = (f32)*P<s16>(cdef);
    nm::view::MenuRowView(row9).y() = (f32)nm::view::MenuRowDefView(nm::view::MenuRowView(cursor_row).def()).y();
    native::menu_start_row_slide((s32)row9, 0, 0x30, 0xC0);
    native::menu_start_row_slide((s32)cursor_row, 3, 0x50, 0xA0);

    u32 rows2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a);
    u32 row10 = rows2 + 0x550;
    native::awa_unpack_part_row_colours((s32)row10);
    u16 kd10 = nm::view::MenuRowView(row10).kind_data();
    if ((kd10 & 0x300U) == 0x100U) {
        nm::view::MenuRowView(row10).kind_data() = (u16)((kd10 & 0xFCFFU) | 0x200U);
    }
    nm::view::MenuRowView(row10).x() = (f32)nm::view::MenuRowDefView(nm::view::MenuRowView(row10).def()).x();
    nm::view::MenuRowView(row10).y() = (f32)nm::view::MenuRowDefView(nm::view::MenuRowView(cursor_row).def()).y();
    native::menu_start_row_slide((s32)row10, 0, 0x30, 0xC0);

    u32 r6 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a);
    // Push the non-selected rows behind the page.
    for (s32 i = 0; i < 8; ++i) {
        if (i != (s32)static_cast<u8>(nm::view::MenuRowView(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows())[9].flag_63())) {
            nm::view::MenuRowView(r6).flags() = (u16)(nm::view::MenuRowView(r6).flags() & 0xFFFDU);
            native::mn_set_row_layer((s32)r6, 0);
        }
        r6 += 0x88;
    }
    u32 r5 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a);
    nm::view::MenuRowView(r5)[14].flags() = (u16)(nm::view::MenuRowView(r5)[14].flags() & 0xFFFDU);
    native::mn_set_row_layer(P<void>(static_cast<s32>(nm::frame_overlay_rows()) + 0x880), 0);

    // Parts that share colours copy them across.
    if (part_idx == 0xD) {
        nm::part_colours() = nm::part_colours_part_13();
    } else if (part_idx == 0) {
        nm::part_colours_part_13() = nm::part_colours();
    } else if (part_idx == 0xF) {
        nm::part_colours_part_16() = nm::part_colours_part_15();
    } else if (part_idx == 0x10) {
        nm::part_colours_part_15() = nm::part_colours_part_16();
    }
}

// func_8002365C (step_object_texture_animation)
// Advances a match object's animated texture: on the timer, loads the next frame (with
// greyscale variants), rebuilds the quad commands and re-points the object's bone mesh;
// past the last frame the animation is reset.
void caa_step_object_texture_animation(s32 object) {
    s32 obj = (s32)(s16)object;
    u32 obj_off = (u32)(obj * 0x608);
    *P<s8>(nm::addr::match_object_texture_timer + obj_off) = (s8)(*P<u8>(nm::addr::match_object_texture_timer + obj_off) - 1);
    if (*P<s8>(nm::addr::match_object_texture_timer + obj_off) < 0) {
        s32 list_idx = (s32)*P<u8>(nm::addr::object_texture_anim_list_index + obj_off);
        s32 frame = (s32)*P<u8>(nm::addr::object_texture_anim_frame + obj_off);
        u32 dl = nm::addr::object_anim_display_lists + obj_off + (u32)(list_idx << 9);
        s32 anim_no = (s32)*P<u8>(nm::addr::object_texture_anim_number + obj_off);
        u32 anim_u = (u32)(anim_no & 0xFFFF);
        // Still within the frame count: build the texture load for this frame.
        if ((u32)frame < (u32)*P<u8>(nm::addr::object_texture_anim_frame_counts + anim_u)) {
            nm::view::GfxView(dl).w0() = (s32)0xFA000000u;
            if (nm::greyscale_mode() != 1) {
                nm::view::GfxView(dl).w1() = (s32)(((u32)*P<u8>(nm::addr::effect_colour_red + anim_u) << 24)
                                      | ((u32)*P<u8>(nm::addr::effect_colour_green + anim_u) << 16)
                                      | ((u32)*P<u8>(nm::addr::effect_colour_blue + anim_u) << 8)
                                      | (u32)*P<u8>(nm::addr::effect_colour_alpha + anim_u));
            } else if (anim_u == 6) {
                nm::view::GfxView(dl).w1() = -0x81;
            } else {
                nm::view::GfxView(dl).w1() = 0x7F7F7F7F;
            }
            u32 first = (u32)*P<u8>(nm::addr::object_texture_anim_first_frames + anim_u);
            u32 g = (u32)static_cast<s32>(native::maf_write_effect_texture_load((s32)(nm::addr::object_texture_frame_loads + ((u32)frame + first) * 8), (s32)(dl + 8), (s32)anim_u).a);
            nm::view::GfxView(g)[0].w0() = (s32)0xD9DFFFFBu;
            nm::view::GfxView(g)[0].w1() = 0;
            nm::view::GfxView(g)[1].w0() = (s32)0xE3001001u;
            nm::view::GfxView(g)[1].w1() = 0xC000;
            nm::view::GfxView(g)[2].w0() = 0x01004008;
            nm::view::GfxView(g)[2].w1() = native::os_virtual_to_physical((s32)nm::addr::object_texture_quad_vertices);
            nm::view::GfxView(g)[3].w0() = 0x06000204;
            nm::view::GfxView(g)[3].w1() = 0x40206;
            nm::view::GfxView(g)[4].w0() = (s32)0xE7000000u;
            nm::view::GfxView(g)[4].w1() = 0;
            nm::view::GfxView(g)[5].w0() = (s32)0xD9FFFFFFu;
            nm::view::GfxView(g)[5].w1() = 0x200004;
            nm::view::GfxView(g)[6].w0() = (s32)0xE2001E01u;
            nm::view::GfxView(g)[6].w1() = 0;
            nm::view::GfxView(g)[7].w0() = (s32)0xE3001001u;
            nm::view::GfxView(g)[7].w1() = 0x8000;
            nm::view::GfxView(g)[8].w0() = (s32)0xDF000000u;
            nm::view::GfxView(g)[8].w1() = 0;
            *P<s8>(nm::addr::object_texture_anim_frame + obj_off) = (s8)(*P<u8>(nm::addr::object_texture_anim_frame + obj_off) + 1);
        // Finished: reset the animation.
        } else {
            u32 shape_off = (u32)(obj * 0x8C);
            nm::view::ObjectShapeRecView(nm::addr::object_shapes + shape_off).b0() = 1;
            nm::view::ObjectShapeRecView(nm::addr::object_shapes + shape_off).b3() = -1;
            nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
            nm::view::GfxView(dl).w1() = 0;
        }
        native::eng_set_bone_mesh_direct((s32)(nm::addr::match_object_bones + (u32)(obj * 0xDC)), (s32)nm::addr::object_texture_quad_vertices, (s32)(nm::addr::object_anim_display_lists + obj_off + ((u32)(list_idx & 0xFFFF) << 9)), 4);
        *P<s8>(nm::addr::match_object_texture_timer + obj_off) = 1;
        *P<s8>(nm::addr::object_texture_anim_list_index + obj_off) = (s8)((u32)((list_idx + 1) & 0xFFFF) % 3U);
    }
}

// func_80102404 (ai_plan_29_mash_buttons)
// Plan 29: mash buttons to escape. The press chance comes from own stamina, difficulty and
// the target's condition; the plan ends when the wrestler leaves situation 6.
void caa_ai_plan_29_mash_buttons(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 ml = (s32)nm::ai_mash_level();
    s32 own_stam = (s32)nm::view::AiRecordView(rec).own_stamina_estimate();
    f32 factor = *P<f32>(nm::addr::ai_mash_level_factors + (u32)(ml * 4));
    if (own_stam < 0x80) {
        s32 diff = nm::view::AiRecordView(rec).difficulty();
        f64 mult;
        if (own_stam >= 0x41) {
            mult = (diff < 3) ? nm::f64_1p15_3() : nm::f64_1p2_9();
        } else {
            mult = (diff < 3) ? nm::f64_1p25_2() : nm::f64_1p3_4();
        }
        factor = (f32)((f64)factor * mult);
    }
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 diff = nm::view::AiRecordView(rec).difficulty();
    if (diff >= 5 && diff < 7) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(tgt).control_flags() & 8U) && ((s32)nm::view::AiRecordView(rec).target_stamina_estimate() - (s32)nm::view::AiRecordView(rec).own_stamina_estimate()) >= 0x29) {
            factor = (f32)((f64)factor * nm::f64_1p2_10());
        }
    }
    f32 cf = *P<f32>(nm::addr::ai_mash_chance_factors + (u32)((s32)nm::ai_chance_index() * 4));
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 sc = nm::view::AiRecordView(rec2).skill_chance();
    if (native::core_chance_in_1000(LIFT_TRUNC_W_S((f32)sc * (factor * cf))) != 0) {
        nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = (s16)0xC030;
    }
    u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(rec3).own_situation() != 6) {
        native::ai_set_plan(0);
    }
}

// func_801152E8 (draw_intro_stink_spiral)
// Draws the intro's spiral effect: loads its picture and draws one rotated quad per elapsed
// frame of the layer, each placed further round and out along a spiral.
void caa_draw_intro_stink_spiral(P<P<void>> list, P<void> layer) {
    u32 gfx = *P<u32>(list.a);
    const nm::PictureData pd = native::eng_picture_file_palette_and_pixels_native(0xEC);
    if (pd.picture != 0) {
        s32 pix = pd.pixels;
        nm::view::GfxView(gfx)[0].w0() = (s32)0xDE000000u;
        nm::view::GfxView(gfx)[0].w1() = 0xF3780;
        nm::view::GfxView(gfx)[1].w0() = (s32)0xDE000000u;
        nm::view::GfxView(gfx)[1].w1() = 0xF3748;
        nm::view::GfxView(gfx)[2].w0() = (s32)0xDE000000u;
        nm::view::GfxView(gfx)[2].w1() = 0x12E2A8;
        nm::view::GfxView(gfx)[3].w0() = (s32)0xFB000000u;
        nm::view::GfxView(gfx)[3].w1() = -1;
        nm::view::GfxView(gfx)[4].w0() = (s32)0xFA000000u;
        nm::view::GfxView(gfx)[4].w1() = -1;
        nm::view::GfxView(gfx)[5].w0() = (s32)0xFD500000u;
        nm::view::GfxView(gfx)[5].w1() = pix - (s32)0x80000000u;
        nm::view::GfxView(gfx)[6].w0() = (s32)0xF5500000u;
        nm::view::GfxView(gfx)[6].w1() = 0x07000000;
        nm::view::GfxView(gfx)[7].w0() = (s32)0xE6000000u;
        nm::view::GfxView(gfx)[7].w1() = 0;
        nm::view::GfxView(gfx)[8].w0() = (s32)0xF3000000u;
        nm::view::GfxView(gfx)[8].w1() = 0x071FF200;
        nm::view::GfxView(gfx)[9].w0() = (s32)0xE7000000u;
        nm::view::GfxView(gfx)[9].w1() = 0;
        nm::view::GfxView(gfx)[10].w0() = (s32)0xF5400800u;
        nm::view::GfxView(gfx)[10].w1() = 0;
        nm::view::GfxView(gfx)[11].w0() = (s32)0xF2000000u;
        nm::view::GfxView(gfx)[11].w1() = 0xFC07C;
        gfx += 0x60u;

        s32 radius = 0xA0;
        s32 angle = 0;
        s32 copy = 0;
        // One turned quad per frame so far.
        if (nm::view::IntroLayerView(layer).frame() > 0) {
            f64 scale = nm::f64_0p0017453277777777778_4();
            do {
                f32 rad_ang = (f32)((f64)angle * scale);
                f32 sn = native::math_sinf(rad_ang);
                f32 rf = (f32)radius;
                s32 qx = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).x() + (rf * sn * 1.5f));
                f32 cs = native::math_cosf(rad_ang);
                radius -= 1;
                s32 qy = LIFT_TRUNC_W_S((f32)nm::view::IntroLayerView(layer).y() + (rf * cs));
                native::agm_draw_turned_screen_quad_dl(gfx, qx, qy, angle, 0x40, 0x20, 0x40, 0x20);
                copy += 1;
                angle += 0x41E;
            } while (copy < (s32)nm::view::IntroLayerView(layer).frame());
        }
    }
    *P<u32>(list.a) = gfx;
}

// func_80129144 (draw_move_row_cell_text)
// Draws one cell of a move-list row: the shaded background quad when the cell has no text
// flag, otherwise the cell's text picture fitted or narrowed into the cell's span.
void caa_draw_move_row_cell_text_dl(u32& dl, P<s16> cells, s32 cell, s32 text, s32 width, s32 arg5, s32 flags) {
    u32 pt = cells.a + (u32)(cell * 8);
    s32 x0 = (s32)*P<s16>(cells.a);
    s32 y0 = arg5 - 6;
    s32 x1 = (s32)nm::view::RowStylePointView(pt)[0].x();
    s32 y1 = (s32)nm::view::RowStylePointView(pt)[0].y() + arg5;

    // Background-only cell.
    if (!(flags & 1)) {
        u32 g = dl;
        s32 vcur = nm::menu_vertex_cursor();
        nm::view::GfxView(g).w0() = 0x01004008;
        nm::view::GfxView(g).w1() = native::os_virtual_to_physical(vcur);
        s32 vcur2 = nm::menu_vertex_cursor();
        nm::menu_vertex_cursor() = vcur2 + 0x10;
        native::qcs_fill_diagonal_shaded_quad_vertices(vcur2, x0, y0, x1, y1, 0x40, 0x80, 0xBF, 0x80);
        u32 g3 = g + 8u;
        nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
        nm::view::GfxView(g3).w0() = 0x07000206;
        nm::view::GfxView(g3).w1() = 0x604;
        dl = g3 + 8u;
        return;
    }
    // Text cell: fetch the picture and fit it to the cell.
    if (text != 0) {
        s32 tid = (text >= 0) ? (text | (s32)0x80000000u) : text;
        s32 pic = native::tfs_menu_text_picture(tid, flags & 0x9734);
        if (pic != 0) {
            if (flags & 0x8000) {
                x0 += 2;
                y0 += 1;
                x1 -= 2;
                y1 -= 1;
            }
            s32 w = width;
            if (flags & 2) {
                w = native::qcs_narrow_span_to_width_native(P<void>(static_cast<u32>(pic)), x0, x1, w);
            } else {
                s32 pw = (s32)*P<s16>((u32)pic + 0x10);
                if (pw >= w) {
                    w = pw;
                }
            }
            native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic)), x0, x1, y0, y1, 0, w);
        }
    }
}

void caa_draw_move_row_cell_text(P<P<void>> display_list, P<s16> cells, s32 cell, s32 text, s32 width, s32 arg5, s32 flags) {
    u32 dl = *P<u32>(display_list.a);
    const u32 orig_dl = dl;
    caa_draw_move_row_cell_text_dl(dl, cells, cell, text, width, arg5, flags);
    if (dl != orig_dl) {
        *P<u32>(display_list.a) = dl;
    }
}

// func_8012FD9C (layout_league_table_page)
// Lays out the league table page: row spacing and columns for up to 8 or up to 16 entrants,
// shows one row per entrant, hides the rest and resets scrolling.
void caa_layout_league_table_page(void) {
    u32 w = static_cast<u32>(nm::bracket_widgets());
    nm::view::MenuRowView(w)[17].flags() = (u16)(nm::view::MenuRowView(w)[17].flags() & 0xFFF0U);
    nm::view::MenuRowView(w)[18].flags() = (u16)(nm::view::MenuRowView(w)[18].flags() & 0xFFF0U);
    s32 ec = (s32)nm::entrant_count();
    s32 top_gap;
    if (ec < 8) {
        nm::view::MenuRowView(w)[17].x() = (f32)((f64)(ec * 0xE) + nm::f64_minus_30_3());
        top_gap = (8 - (s32)nm::entrant_count()) * 7;
    } else {
        top_gap = 0;
        nm::view::MenuRowView(w)[17].x() = 82.0f;
    }
    f64 d28 = nm::f64_28_2();
    f64 dm28 = nm::f64_minus_28_2();
    f64 tg = (f64)top_gap;
    nm::view::MenuRowView(w).label() = 0x1000;
    nm::view::MenuRowView(w).kind_data() = 0;
    nm::view::MenuRowView(nm::view::MenuRowView(w)[18].addr()).kind_data() = 0;
    nm::view::MenuRowView(nm::view::MenuRowView(w)[17].addr()).kind_data() = 0;
    nm::view::MenuRowView(w).x() = 26.0f;
    nm::view::MenuRowView(w)[18].x() = -30.0f;
    f32 r18y = (f32)(tg + dm28);
    nm::view::MenuRowView(w).y() = (f32)(tg + d28);
    nm::view::MenuRowView(w)[18].y() = r18y;
    nm::view::MenuRowView(w)[17].y() = r18y;
    if (nm::entrant_count() >= 9) {
        f32 x17 = nm::view::MenuRowView(w)[17].x();
        nm::view::MenuRowView(nm::view::MenuRowView(w)[19].addr()).label() = 0xC00;
        nm::view::MenuRowView(w)[19].flags() = (u16)(nm::view::MenuRowView(w)[19].flags() & 0xFFF0U);
        nm::view::MenuRowView(w)[19].x() = (f32)((f64)x17 + nm::f64_40());
        nm::view::MenuRowView(nm::view::MenuRowView(w)[19].addr()).kind_data() = (s16)((nm::ref<u16>(nm::addr::entrant_count) << 8) | 8U);
    } else {
        nm::view::MenuRowView(w)[19].flags() = (u16)(nm::view::MenuRowView(w)[19].flags() | 1U);
    }

    u32 row = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a) + 0x88;
    s32 i = 0;
    // One row per entrant.
    if (nm::entrant_count() > 0) {
        f64 dm21 = nm::f64_minus_21_2();
        s32 gy = top_gap;
        do {
            nm::view::MenuRowView(row).label() = (s16)((i + 0x1300) | 0x60);
            nm::view::MenuRowView(row).help_text() = (s16)0xF451;
            nm::view::MenuRowView(row).x() = -78.0f;
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);
            nm::view::MenuRowView(row).y() = (f32)((f64)gy + dm21);
            nm::view::MenuRowView(row).choice() = (s8)(nm::match_type() & 2);
            nm::view::MenuRowView(row).kind_data() = (i >= 8) ? 1 : 0;
            gy += 0xE;
            ++i;
            row += 0x88;
        } while (i < (s32)nm::entrant_count());
    }
    // Hide the remaining rows.
    while (i < 0x10) {
        nm::view::MenuRowView(row).label() = 0;
        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 1U);
        ++i;
        row += 0x88;
    }
    nm::bracket_scroll_speed() = 0;
    nm::select_slide_speed() = 0;
    nm::bracket_scroll_y() = 0;
    nm::select_slide_offset() = 0;
}

// func_80104648 (ai_plan_45_back_away)
// Plan 45: back away from the target. Step 0 picks a direction away from the target
// (avoiding walking into a corner) and a random duration; step 1 holds it while the
// situation allows, then returns to plan 0.
void caa_ai_plan_45_back_away(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep != 0) {
        if (pstep != 1) {
            return;
        }
        s32 sit = nm::view::AiRecordView(rec).own_situation();
        if (sit == pstep) {
            s32 sc = nm::view::AiRecordView(rec).step_counter();
            s32 nsc = sc - 1;
            nm::view::AiRecordView(rec).step_counter() = nsc;
            if (sc > 0) {
                u16 bb = nm::view::AiRecordView(rec).built_buttons();
                nm::view::AiRecordView(rec).buttons_held() = bb;
                return;
            }
        }
        native::ai_set_plan(0);
        return;
    }
    // Step 0: direction straight away from the target, adjusted near the ring edge.
    s32 dir = native::sh_direction_to((s32)nm::addr::ai_target_x, (s32)nm::addr::ai_own_x);
    f32 ox = nm::ai_own_x();
    f32 oz = nm::ai_own_z();
    f32 len = native::math_length_xz(ox, oz);
    if (nm::f64_100_10() < (f64)len) {
        f32 ox2 = nm::ai_own_x();
        f32 oz2 = nm::ai_own_z();
        s32 ang = native::math_angle_of_vector(ox2, oz2);
        s32 oct = native::math_angle_octant(ang);
        s32 a = *P<s32>(nm::addr::whip_side_angles + (u32)(oct * 4));
        u32 d4 = (u32)(dir * 4);
        s32 b = *P<s32>(nm::addr::whip_side_angles + d4);
        s32 mag = (native::math_iabs(native::math_angle_difference(a, b)) < 0x300) ? 1 : 0;
        if (mag != 0) {
            s32 lost = (native::core_chance_in_1000(0x1F4) == 0) ? 1 : 0;
            dir = (dir + (((-lost) & ~1) | 2)) & 7;
        }
    }
    u32 rec3 = nm::ref<u32>(nm::addr::ai_record_now);
    u16 sbits = *P<u16>(nm::addr::direction_stick_bits + (u32)(dir * 2));
    nm::view::AiRecordView(rec3).built_buttons() = sbits;
    nm::view::AiRecordView(rec3).buttons_held() = sbits;
    s32 rnd = native::math_random_0_to_999();
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 nsc = (rnd & 0xF) + 0xF;
    nm::view::AiRecordView(rec2).step_counter() = nsc;
    nm::view::AiRecordView(rec2).plan_step() = nm::view::AiRecordView(rec2).plan_step() + 1;
}

// func_80038BD0 (gb_pak_init)
// Detects and initialises a Transfer Pak on a controller port: writes and reads back the
// probe patterns, checks the status and waits on a timer for the cartridge to power up.
// Returns 0 on success or a pak error code.
s32 caa_gb_pak_init(s32 queue, P<void> pfs, s32 channel) {
    u8 buf[0x20];
    nm::view::OSPfsView(pfs).status() = 0;
    // First probe: write 0xFE pattern and read it back.
    for (s32 k = 0x1F; k >= 0; --k) {
        buf[k] = 0xFE;
    }
    s32 st = native::gcf_cont_ram_write_host(queue, channel, 0x400, buf, 0);
    if (st == 2) {
        st = native::gcf_cont_ram_write_host(queue, channel, 0x400, buf, 0);
    }
    if (st != 0) {
        return st;
    }
    s32 r1 = native::gcf_cont_ram_read_host(queue, channel, 0x400, buf);
    if (r1 == 2) {
        r1 = 4;
    }
    if (r1 != 0) {
        return r1;
    }
    u32 b3f = (u32)buf[0x1F];
    if (b3f == 0xFE) {
        return 0xB;
    }
    // Second probe: write 0x84 pattern and confirm it.
    for (s32 k = 0x1F; k >= 0; --k) {
        buf[k] = 0x84;
    }
    s32 w2 = native::gcf_cont_ram_write_host(queue, channel, 0x400, buf, 0);
    if (w2 == 2) {
        w2 = 4;
    }
    if (w2 != 0) {
        return w2;
    }
    s32 r2 = native::gcf_cont_ram_read_host(queue, channel, 0x400, buf);
    if (r2 == 2) {
        r2 = 4;
    }
    if (r2 != 0) {
        return r2;
    }
    u32 b3f2 = (u32)buf[0x1F];
    if (b3f2 != 0x84) {
        return 0xB;
    }
    // Pak present: check status and wait for power-up.
    s32 pfs_err = native::rom_pfs_get_status((u32)queue, channel);
    if (pfs_err == 0) {
        native::os_create_mesg_queue((s32)nm::addr::gb_pak_timer_queue, (s32)nm::addr::gb_pak_timer_message, 1);
        native::agm_set_timer(P<void>(nm::addr::gb_pak_timer), 0, 0x895440, 0, 0, (s32)nm::addr::gb_pak_timer_queue, (s32)nm::addr::gb_pak_timer_message);
        native::os_recv_mesg((s32)nm::addr::gb_pak_timer_queue, 0, 1);
        nm::view::OSPfsView(pfs).status() = 0x10;
        nm::view::OSPfsView(pfs).activebank() = (s8)0x84;
        nm::view::OSPfsView(pfs).banks() = (s8)0xFF;
        nm::view::OSPfsView(pfs).queue() = P<void>(queue);        nm::view::OSPfsView(pfs).channel() = channel;
        nm::view::OSPfsView(pfs).version() = 0xFF;
        nm::view::OSPfsView(pfs).dir_size() = 0xFF;
        return 0;
    }
    return pfs_err;
}

// func_800E0E04 (draw_styled_text)
// Draws nothing itself: builds the picture for a styled string and emits the commands that
// load it as the current texture. Returns the picture, or 0 if the string has none.
s32 caa_draw_styled_text_dl(u32& dl, s32 text, s32 style) {
    s32 tid = (text < 0) ? text : ((text & 0x3FFFFF) | (s32)0xC0000000u);
    s32 pic = native::tfs_menu_text_picture(tid, style);
    if (pic == 0) {
        return 0;
    }
    if (style >= 0) {
        native::awa_load_shared_palette_dl(dl);
    }
    u32 g = dl;
    nm::view::GfxView(g)[0].w0() = (s32)0xFD500000u;
    nm::view::GfxView(g)[0].w1() = static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a) - (s32)0x80000000u;
    nm::view::GfxView(g)[1].w0() = (s32)0xF5500000u;
    nm::view::GfxView(g)[1].w1() = 0x07000000;
    nm::view::GfxView(g)[2].w0() = (s32)0xE6000000u;
    nm::view::GfxView(g)[2].w1() = 0;
    nm::view::GfxView(g)[3].w0() = (s32)0xF3000000u;
    dl = g + 0x20u;

    s32 w = (s32)nm::view::TextTextureView(pic).pitch();
    s32 q1 = ((w < 0) ? (w + 0xF) : w) >> 4;
    s32 dxt_num = (q1 > 0) ? (q1 + 0x7FF) : 0x800;

    s32 w2 = (s32)nm::view::TextTextureView(pic).pitch();
    s32 h2 = (s32)nm::view::TextTextureView(pic).height();
    s32 texels = ((w2 * h2 + 3) >> 2) - 1;
    // Large pictures use the block-load path.
    if (texels >= 0x800) {
        texels = 0x7FF;
    }
    s32 q2 = ((w2 < 0) ? (w2 + 0xF) : w2) >> 4;
    s32 dxt = (q2 <= 0) ? (dxt_num & 0xFFF) : (caa_div(dxt_num, q2) & 0xFFF);
    nm::view::GfxView(g)[3].w1() = (s32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt);

    u32 g2 = dl;
    nm::view::GfxView(g2)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g2)[0].w1() = 0;
    u32 w3 = (u32)static_cast<u16>(nm::view::TextTextureView(pic).pitch());
    nm::view::GfxView(g2)[1].w0() = (s32)((((((s32)(w3 << 16) >> 17) + 7) >> 3) & 0x1FF) << 9) | (s32)0xF5400000u;
    nm::view::GfxView(g2)[1].w1() = 0;
    nm::view::GfxView(g2)[2].w0() = (s32)0xF2000000u;
    s32 w4 = (s32)nm::view::TextTextureView(pic).pitch();
    s32 h4 = (s32)nm::view::TextTextureView(pic).height();
    nm::view::GfxView(g2)[2].w1() = (s32)(((((w4 - 1) * 4) & 0xFFF) << 12) | (((h4 - 1) * 4) & 0xFFF));
    dl = g2 + 0x18u;
    return pic;
}

s32 caa_draw_styled_text(P<P<s32>> display_list, s32 text, s32 style) {
    u32 dl = *P<u32>(display_list.a);
    const s32 pic = caa_draw_styled_text_dl(dl, text, style);
    if (pic != 0) {
        *P<u32>(display_list.a) = dl;
    }
    return pic;
}

// func_80109650 (ai_plan_100_l_at_rising_target)
// Plan 100: walk up to a rising target while its state is unchanged, hold L once in range,
// then wait out situation 0x33 and continue with the follow-up plan.
void caa_ai_plan_100_l_at_rising_target(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep == 1) {
        nm::view::AiRecordView(rec).buttons_held() = 0x20;
        s32 next_ps = nm::view::AiRecordView(rec).plan_step() + 1;
        nm::view::AiRecordView(rec).plan_step() = next_ps;
        return;
    }
    s32 below2 = (pstep < 2) ? 1 : 0;
    if (below2 != 0) {
        // Step 0: close the distance while the target stays in the expected state.
        if (pstep == 0) {
            if ((f64)nm::view::AiRecordView(rec).target_distance() < nm::ref<f64>(nm::addr::select_boxes)) {
                nm::view::AiRecordView(rec).plan_step() = 1;
            }
            u32 r2 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 tstat = nm::view::WrestlerView(nm::ai_target_now()).state();
            if ((s32)nm::view::AiRecordView(r2).target_state_at_plan() != tstat) {
                native::ai_set_plan(0);
            }
            s32 btns = native::ctrl_ai_dpad_toward_target();
            nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (s16)btns;
        }
    // Later steps: wait for the situation to resolve, then continue with the follow-up plan.
    } else if (pstep != 2) {
        if (pstep == 3 && nm::view::AiRecordView(rec).own_situation() != 0x33) {
            native::ai_set_plan((s32)nm::view::AiRecordView(rec).follow_up_plan());
            u32 r2 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 fup = (s32)nm::view::AiRecordView(r2).follow_up_plan();
            s32 fup_b2 = (fup < 2) ? 1 : 0;
            if (fup == 2) {
                nm::view::AiRecordView(r2).plan_step() = 1;
            } else {
                s32 fup_b6 = (fup < 6) ? 1 : 0;
                if (fup_b2 == 0) {
                    s32 fup_b4 = (fup < 4) ? 1 : 0;
                    if (fup_b6 != 0) {
                        if (fup_b4 == 0) {
                            nm::view::AiRecordView(r2).plan_step() = 4;
                            return;
                        }
                    } else {
                    }
                } else {
                }
            }
        }
    } else {
        if (nm::view::AiRecordView(rec).own_situation() != 0x33) {
            nm::view::AiRecordView(rec).follow_up_plan() = 0;
            native::ai_set_plan(0);
        } else {
            nm::view::AiRecordView(rec).plan_step() = 3;
        }
    }
}

// func_80114FD0 (weapon_list_entry)
// Finds `weapon` in the unlocked weapon list and writes its name to `out`. Returns its
// position in the list; if it is not found, writes the error label and returns 0.
s32 caa_weapon_list_entry(s32 weapon, P<s8> out, s32 count, P<s16> unlocked) {
    s32 skipped = 0;
    s32 i = 0;
    for (;;) {
        u8 wid = *P<u8>(nm::addr::weapon_list_ids + (u32)i);
        for (s32 j = 0; j < count; ++j) {
            if ((s32)*P<s16>(unlocked.a + (u32)(j * 2)) == (s32)wid) {
                skipped += 1;
                break;
            }
        }
        if (weapon == (s32)wid) {
            break;
        }
        i += 1;
        if (i >= 0x15) {
            *P<s8>(out.a) = 0;
            s32 elen = native::str_length((s32)nm::addr::rom_label_error);
            native::mem_copy_memory((s32)nm::addr::rom_label_error, (s32)(out.a + 1), elen + 1);
            nm::weapon_preview_delay() = 1;
            return 0;
        }
    }
    *P<s8>(out.a) = (s8)weapon;
    s32 name_ptr = *P<s32>(nm::addr::weapon_name_pointers + (u32)(i * 4));
    s32 len = native::str_length(name_ptr);
    native::mem_copy_memory(name_ptr, (s32)(out.a + 1), len + 1);
    return i - skipped;
}

// Host-array mirror of brc_draw_bracket_match_entrant.
static void caa_draw_bracket_match_entrant_native(P<s32> dl_ptr, P<void> menu_row, const s16 pts[6], P<void> match, s32 flags) {
    const s16 x0 = pts[0];
    const s16 x2 = pts[2];
    const s8 res = nm::view::TournamentMatchRecView(match).slot();
    s8 entrant;
    s32 lose_res;
    s16 ox, oy;
    if ((x0 < 0 && x0 < x2) || (x0 > 0 && x2 < x0)) {
        ox = pts[2];
        oy = pts[1];
        entrant = nm::view::TournamentMatchRecView(match).entrant_a();
        lose_res = 2;
    } else {
        ox = pts[0];
        oy = pts[3];
        entrant = nm::view::TournamentMatchRecView(match).entrant_b();
        lose_res = 1;
    }
    s32 fl = flags;
    if ((s32)res == lose_res) {
        fl |= 0x200;
    }
    native::rom_draw_bracket_entrant_plate_xy(dl_ptr, menu_row, ox, oy, (s32)entrant, (u32)fl);
}

// func_80126624 (draw_bracket_row)
// Draws one row of the tournament bracket: the row effect, then each match's connecting
// lines, entrant plates and (for the current match) highlights, with a different final
// layout for more than eight entrants.
void caa_draw_bracket_row(P<P<s32>> display_list, P<void> row) {
    s16 match_pts[6]{};
    const P<s32> dl_s32(display_list.a);
    const P<P<void>> dl_void(display_list.a);

    s32 active_match = (nm::result_reveal_phase() == 1) ? nm::bracket_match() : -1;
    *P<s32>(nm::addr::scene_audio_flag) = 0;
    *P<s32>(nm::addr::bracket_row_alpha_mirror) = (s32)nm::view::MenuRowView(row).alpha();
    native::ssd_draw_bracket_row_effect(dl_void, P<s32>(nm::addr::menu_vertex_cursor), (s32)nm::addr::tournament_phase);

    u32 g = *P<u32>(display_list.a);
    nm::view::GfxView(g).w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(g).w1() = 0x112CFE7F;
    *P<u32>(display_list.a) = g + 8;

    s32 flags = (nm::view::MenuRowView(row).kind_data() != 0)
        ? (nm::bracket_half_b() | 0x800)
        : nm::bracket_half_b();
    s32 ec = (s32)nm::entrant_count();
    s32 idx;
    // Final column: large brackets use the dedicated final plates.
    if (ec >= 9) {
        native::tfs_draw_bracket_final_plates((s32)display_list.a, (s32)row.a, active_match, flags);
        match_pts[4] = 0;
        match_pts[5] = 0x18;
        idx = (s32)nm::entrant_count() - 3;
    } else {
        native::gce_bracket_match_points_native(P<void>(nm::addr::tournament_phase), (s32)(s8)(ec - 2), match_pts, 0);
        idx = (s32)nm::entrant_count() - 2;
    }
    s32 last = (s32)nm::entrant_count() - 1;
    s32 entrant = (s32)*P<s8>(nm::addr::bracket_match_entrant_a + (u32)(last * 8));
    native::rom_draw_bracket_entrant_plate_xy(dl_s32, row, match_pts[4], match_pts[5], entrant, static_cast<u32>(flags | ((active_match == last) << 8)));
    // Walk the row's matches from the last to the first.
    while (idx >= 0) {
        u32 mrec = nm::addr::tournament_match_records + (u32)(idx * 8);
        native::gce_bracket_match_points_native(P<void>(nm::addr::tournament_phase), (s32)(s8)idx, match_pts, 0);
        u32 g3 = *P<u32>(display_list.a);
        nm::view::GfxView(g3)[0].w0() = (s32)0xE7000000u;
        nm::view::GfxView(g3)[0].w1() = 0;
        nm::view::GfxView(g3)[1].w0() = (s32)0xFC5196A3u;
        nm::view::GfxView(g3)[1].w1() = 0x112CFE7F;
        *P<u32>(display_list.a) = g3 + 0x10;
        s32 mf = nm::bracket_half_b()
               | ((nm::view::MenuRowView(row).kind_data() != 0) << 11)
               | ((nm::view::TournamentMatchRecView(mrec).slot() != 0) << 10)
               | ((idx == active_match) << 8);
        if (match_pts[0] != match_pts[2]) {
            caa_draw_bracket_match_entrant_native(dl_s32, row, match_pts, P<void>(mrec), mf);
        }
        idx -= 1;
        native::rom_draw_bracket_entrant_plate_xy(dl_s32, row, match_pts[0], match_pts[1], (s32)nm::view::TournamentMatchRecView(mrec).entrant_a(), static_cast<u32>(mf | ((nm::view::TournamentMatchRecView(mrec).slot() == 2) << 9)));
        native::rom_draw_bracket_entrant_plate_xy(dl_s32, row, match_pts[2], match_pts[3], (s32)nm::view::TournamentMatchRecView(mrec).entrant_b(), static_cast<u32>(mf | ((nm::view::TournamentMatchRecView(mrec).slot() == 1) << 9)));
    }
    u32 g4 = *P<u32>(display_list.a);
    nm::view::GfxView(g4).w0() = (s32)0xE7000000u;
    nm::view::GfxView(g4).w1() = 0;
    *P<u32>(display_list.a) = g4 + 8;
}

// func_80032B80 (al_resample_pull)
// Audio resampler pull: asks the upstream filter for the needed input samples (more or
// fewer than `count` depending on the pitch ratio) and emits the resample command.
// Returns the advanced command pointer.
s32 caa_al_resample_pull_host(P<void> filter, s16& outp, s32 count, s32 commands) {
    s16 in_off = 0x140;
    s32 cmd = commands;
    s32 source = static_cast<s32>(P<void>(nm::view::ALResamplerView(filter).source()).a);
    if (count != 0) {
        s32 up = nm::view::ALResamplerView(filter.a).unity_pitch();
        // Unity pitch passes straight through; otherwise compute the input sample count.
        if (up != 0) {
            u32 fn = static_cast<u32>(nm::view::ALFilterView(source).handler());
            s32 p = native::dispatch_al_filter_pull_host(fn, P<void>(source), in_off, count, 0, cmd);
            s32 in_a = (s32)in_off;
            cmd = p + 8;
            nm::view::Quad4iView(p).w0() = (in_a & 0xFFFFFF) | 0x0A000000;
            u32 ov = (u32)static_cast<u16>(outp);
            nm::view::Quad4iView(p).w1() = (s32)((ov << 16) | (u32)((count * 2) & 0xFFFF));
        } else {
            f32 ratio = nm::view::ALResamplerView(filter.a).ratio();
            if (nm::f64_1p99996_2() < (f64)ratio) {
                nm::view::ALResamplerView(filter.a).ratio() = 1.99996f;
            }
            s32 qratio = LIFT_TRUNC_W_S(nm::view::ALResamplerView(filter.a).ratio() * 32768.0f);
            f32 rf = (f32)qratio / 32768.0f;
            f32 adv = nm::view::ALResamplerView(filter.a).delta() + (rf * (f32)count);
            s32 needed = LIFT_TRUNC_W_S(adv);
            nm::view::ALResamplerView(filter.a).ratio() = rf;
            nm::view::ALResamplerView(filter.a).delta() = adv - (f32)needed;

            u32 fn = static_cast<u32>(nm::view::ALFilterView(source).handler());
            s32 p = native::dispatch_al_filter_pull_host(fn, P<void>(source), in_off, needed, 0, cmd);

            f32 ratio2 = nm::view::ALResamplerView(filter.a).ratio();
            u32 in_u = (u32)static_cast<u16>(in_off);
            nm::view::Quad4iView(p).w0() = (s32)(in_u | 0x08000000U);
            u32 ov = (u32)static_cast<u16>(outp);
            s32 c2 = (count * 2) & 0xFFFF;
            nm::view::Quad4iView(p).w1() = (s32)((ov << 16) | (u32)c2);
            s32 fb = (s32)nm::view::ALResamplerView(filter.a).first_byte() << 16;
            s32 pitch_w = (LIFT_TRUNC_W_S(ratio2 * 32768.0f) & 0xFFFF) | 0x05000000;
            nm::view::Quad4iView(p).w2() = fb | pitch_w;
            s32 st = static_cast<s32>(P<void>(nm::view::ALResamplerView(filter).state()).a);
            cmd = p + 0x10;
            nm::view::Quad4iView(p).w3() = native::os_virtual_to_physical(st);
            nm::view::ALResamplerView(filter.a).first() = 0;
        }
    }
    return cmd;
}

s32 caa_al_resample_pull(P<void> filter, P<u16> out, s32 count, s32 commands) {
    if (count == 0) {
        return commands;
    }
    s16 out_val = static_cast<s16>(*out);
    return caa_al_resample_pull_host(filter, out_val, count, commands);
}

// func_80125748 (steer_reversed_grapple_pair)
// Moves a grappling pair as one while the grapple is being reversed: the D-pad moves the
// leader by a walk step, both are kept out of walls, the partner follows by the same
// offset, and both facings turn together.
void caa_steer_reversed_grapple_pair(P<void> wrestler, P<void> man, s32 buttons) {
    const nm::view::WrestlerView w(wrestler);
    const nm::Vec3f start_pos{w.x(), w.y(), w.z()};

    s32 dpad = buttons & 0xF00;
    // D-pad input: build the move vector and step the leader.
    if (dpad != 0) {
        nm::Vec3f move_delta{0.0f, 0.0f, 0.0f};
        f32 step = native::caa_walk_step_length(P<void>((s32)wrestler.a), 0x10);
        if (buttons & 0x800) move_delta.z = step;
        if (buttons & 0x100) move_delta.x = step;
        s32 b9 = buttons & 0x200;
        if (buttons & 0x400) move_delta.z = -step;
        if (b9 != 0) move_delta.x = -step;
        s32 dir8 = native::ctrl_dpad_direction_8(buttons & 0xFFFF);
        s32 odd = dir8 & 1;
        if (odd == 0) {
            f64 diag = nm::f64_0p707106781_3();
            move_delta.x = (f32)((f64)move_delta.x * diag);
            move_delta.z = (f32)((f64)move_delta.z * diag);
        }
        native::qcs_move_wrestler_by_vec((s32)wrestler.a, move_delta);
    }
    // Collisions, then carry the partner along and turn both.
    native::wh_find_touching_wrestler_except((s32)wrestler.a, (s32)nm::view::WrestlerView(man).slot(), 0x40800000);
    native::eng_push_out_of_walls((s32)wrestler.a, 0x3F800000, 0, 2);
    const nm::Vec3f cur_pos = native::math_read_vec3(wrestler.a + 0xFCu);
    const nm::Vec3f follow_delta = native::math_vec3_sub_native(start_pos, cur_pos);
    native::qcs_move_wrestler_by_vec((s32)man.a, follow_delta);
    native::core_push_out_of_walls_carrying((s32)man.a, (s32)wrestler.a, 0, 0x3F800000, 2);

    s32 turn = (buttons & 0x8000) ? 0x22 : 0;
    s32 b14 = buttons & 0x4000;
    if (b14 != 0) {
        turn -= 0x22;
    }
    nm::view::WrestlerView(wrestler).facing() = native::math_add_angles(nm::view::WrestlerView(wrestler).facing(), turn);
    nm::view::WrestlerView(man).facing() = native::math_add_angles(nm::view::WrestlerView(man).facing(), turn);
}

// func_8013086C (apply_mall_item_looks)
// Applies a shop (mall) item to the edited looks: every non-zero field of the item's
// appearance entry overwrites the matching looks field, and attire changes set the
// preview-refresh flags.
void caa_apply_mall_item_looks(P<void> editor, P<void> looks, s32 item) {
    u32 base = (u32)native::qcs_load_page_text_file(0x4AAC) + 8 + (u32)(item * 0xC);
    u8 v;
    if ((v = nm::view::AppearanceView(base).body_type()) != 0) nm::view::LooksView(looks.a).ring_attire() = v;
    if ((v = nm::view::AppearanceView(base).skin()) != 0) nm::view::LooksView(looks.a).upper_body() = v;
    if ((v = nm::view::AppearanceView(base).ring_attire()) != 0) {
        nm::view::LooksView(looks).entrance_attire() = v;
        *P<s32>(nm::view::EditorStateView(editor).next_screen_words()) = -0x18;
        nm::editor_preview_flags() = 1;
    }
    if ((v = nm::view::AppearanceView(base).ring_attire_colour_1()) != 0) nm::view::LooksView(looks.a).body_type() = v;
    if ((v = nm::view::AppearanceView(base).ring_attire_colour_2()) != 0) nm::view::LooksView(looks.a).tattoo() = v;
    if ((v = nm::view::AppearanceView(base).upper_body()) != 0) nm::view::LooksView(looks.a).face() = v;
    if ((v = nm::view::AppearanceView(base).upper_body_colour_1()) != 0) nm::view::LooksView(looks.a).mask() = v;
    if ((v = nm::view::AppearanceView(base).upper_body_colour_2()) != 0) nm::view::LooksView(looks.a).gloves() = v;
    if ((v = nm::view::AppearanceView(base).entrance_attire()) != 0) nm::view::LooksView(looks.a).wrist() = v;
    if ((v = nm::view::AppearanceView(base).entrance_attire_colour_1()) != 0) {
        nm::view::LooksView(looks).left_knee() = v;
        nm::view::LooksView(looks).right_knee() = nm::view::AppearanceView(base).entrance_attire_colour_1();
    }
    if ((v = nm::view::AppearanceView(base).entrance_attire_colour_2()) != 0) nm::view::LooksView(looks.a).boots() = v;
    v = nm::view::AppearanceView(base).weapon();
    if (v != 0) {
        nm::view::LooksView(looks).weapon() = v;
        *P<s32>(nm::view::EditorStateView(editor).next_screen_words()) = -0x19;
        nm::editor_preview_flags() = 2;
    }
    nm::state::on_rdram_write_range(looks.a, 0x3Fu);
}

// func_80142C60 (init_menu_fonts)
// Host-pair mirrors of sls_load_picture_and_palette, gam_outline_font_picture, and gea_measure_big_font_glyphs.
static void caa_load_pic_pal(s32& pic, s32& pal, s32 picture, s32 palette) {
    if ((picture << 16) != 0) {
        const nm::FileInfo pic_info = native::files_info_native((u32)(picture & 0xFFFF));
        s32 pic_sz = pic_info.size;
        bool need_alloc = (pic == 0);
        if (!need_alloc && pic_sz >= 0x809) {
            native::mem_heap_free(pic);
            pic = 0;
            need_alloc = true;
        }
        if (need_alloc) {
            if (pic_sz < 0x808) pic_sz = 0x808;
            pic = static_cast<s32>(native::mem_heap_alloc(pic_sz).a);
        }
        native::files_read_native(picture & 0xFFFF, pic);
    }
    if ((palette << 16) != 0) {
        const nm::FileInfo pal_info = native::files_info_native((u32)(palette & 0xFFFF));
        s32 pal_sz = pal_info.size;
        bool need_alloc = (pal == 0);
        if (!need_alloc && pal_sz >= 0x21) {
            native::mem_heap_free(pal);
            pal = 0;
            need_alloc = true;
        }
        if (need_alloc) {
            if (pal_sz < 0x20) pal_sz = 0x20;
            pal = static_cast<s32>(native::mem_heap_alloc(pal_sz).a);
        }
        native::files_read_native(palette & 0xFFFF, pal);
    }
}

static void caa_outline_font_picture(s32 pic, s32 pal, s32 width, s32 height) {
    u32 pal_dst = static_cast<u32>(pal);
    for (u32 i = 0u; i < 16u; ++i) {
        u32 src = nm::addr::font_outline_palette + (i * 2u);
        *P<u16>(pal_dst + (i * 2u)) = static_cast<u16>((static_cast<u32>(*P<u8>(src)) << 8) | static_cast<u32>(*P<u8>(src + 1u)));
    }
    s32 pixels = pic + 8;
    for (s32 y = 0; y < height; ++y) {
        for (s32 x = 0; x < width; ++x) {
            if ((static_cast<s32>(native::misc_get_4bit_pixel(pixels, x, y)) & 0xFF) != 1) {
                continue;
            }
            s32 outline_val = 0;
            for (s32 dy = -1; dy < 2; ++dy) {
                s32 ny = y + dy;
                for (s32 dx = -1; dx < 2; ++dx) {
                    if (ny >= 0 && ny < height) {
                        s32 nx = x + dx;
                        if (nx >= 0 && nx < width &&
                            (static_cast<s32>(native::misc_get_4bit_pixel(pixels, nx, ny)) & 0xFF) == 0) {
                            outline_val = 2;
                        }
                    }
                }
                if (outline_val != 0) {
                    break;
                }
            }
            if (outline_val != 0) {
                native::core_set_4bit_pixel(pixels, x, y, outline_val);
            }
        }
    }
}

static void caa_measure_big_font_glyphs(s32 pic) {
    s32 pix_base = pic + 8;
    u32 row_off = 0;
    for (s32 i = 0; i < 0x16; ++i, row_off += 0x28) {
        s32 half_i = i / 2;
        s32 even_i = half_i * 2;
        s32 base_y = (even_i + half_i) * 8;
        for (s32 j = 0; j < 5; ++j) {
            u32 dst = nm::addr::big_font_glyph_margins + row_off + (u32)(j * 8);
            s32 min_x = 0x18;
            s32 max_x = -1;
            s32 base_x = (((i - even_i) * 5) + j) * 0x18;
            for (s32 k = 0; k < 0x18; ++k) {
                for (s32 x = 0; x < 0x18; ++x) {
                    s32 px = static_cast<s32>(native::misc_get_4bit_pixel(pix_base, base_x + x, base_y + k));
                    if ((px & 0xFF) != 1) {
                        if (x < min_x) min_x = x;
                        if (max_x < x) max_x = x;
                    }
                }
            }
            if (max_x < min_x) {
                min_x = 7;
                max_x = 0x10;
            }
            nm::view::Span2iView(dst).end() = 0x17 - max_x;
            nm::view::Span2iView(dst).start() = min_x;
        }
    }
}

// Loads and prepares the menu fonts: the small font (outlined, split into seven glyph
// blocks, glyph widths measured), the big font (22 glyph blocks), and the twelve shared
// menu pictures.
void caa_init_menu_fonts(void) {
    s32 pic = 0;
    s32 pal = 0;
    // Small font.
    caa_load_pic_pal(pic, pal, 0x4A52, 0x4A51);
    s32 src_pix = pic + 8;
    caa_outline_font_picture(pic, pal, 0x100, 0x70);
    s32 spal = static_cast<s32>(native::mem_heap_alloc(0x20).a);
    nm::small_font_palette() = spal;
    native::mem_copy_memory(pal, spal, 0x20);
    for (s32 i = 0; i < 7; ++i) {
        s32 blk = static_cast<s32>(native::mem_heap_alloc(0x800).a);
        *P<s32>(nm::addr::small_font_glyph_blocks + (u32)(i * 4)) = blk;
        native::mem_copy_memory(src_pix, blk, 0x800);
        s32 pixels = *P<s32>(nm::addr::small_font_glyph_blocks + (u32)(i * 4));
        src_pix += 0x800;
        native::ama_measure_small_font_glyphs(pixels, i);
    }
    native::agm_even_small_font_digits();
    native::gea_even_big_font_digits();
    if (pic != 0) {
        native::mem_heap_free(pic);
        pic = 0;
    }
    if (pal != 0) {
        native::mem_heap_free(pal);
        pal = 0;
    }

    // Big font.
    caa_load_pic_pal(pic, pal, 0x4A50, 0x4A4F);
    s32 big_base = pic;
    caa_outline_font_picture(pic, pal, 0x100, 0x108);
    s32 bpal = static_cast<s32>(native::mem_heap_alloc(0x20).a);
    nm::big_font_palette() = bpal;
    native::mem_copy_memory(pal, bpal, 0x20);
    caa_measure_big_font_glyphs(pic);
    for (s32 j = 0; j < 0x16; ++j) {
        s32 blk = static_cast<s32>(native::mem_heap_alloc(0x600).a);
        *P<s32>(nm::addr::big_font_glyph_blocks + (u32)(j * 4)) = blk;
        s32 row_src = big_base + 8 + ((j / 2) * 0xC00) + ((j % 2) * 0x3C);
        for (s32 k = 0; k < 0x18; ++k) {
            native::mem_copy_memory(row_src, *P<s32>(nm::addr::big_font_glyph_blocks + (u32)(j * 4)) + (k << 6), 0x3C);
            row_src += 0x80;
        }
    }
    if (pic != 0) {
        native::mem_heap_free(pic);
        pic = 0;
    }
    if (pal != 0) {
        native::mem_heap_free(pal);
        pal = 0;
    }

    // Shared menu pictures.
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_0, 0x49E4, 0x49E3);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_1, 0x49E6, 0x49E5);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_2, 0x49E8, 0x49E7);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_3, 0x49E2, 0x49E1);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_4, 0x49EA, 0x49E9);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_5, 0x49F2, 0x49F1);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_6, 0x49F6, 0x49F5);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_7, 0x49F8, 0x49F7);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_8, 0x49FA, 0x49F9);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_9, 0x4A0A, 0x4A09);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_10, 0x49BE, 0x49BD);
    native::sls_load_picture_and_palette((s32)nm::addr::menu_picture_handle_11, 0x49BC, 0x49BB);
}

// func_80010170 (mirror_picture)
// Mirrors a picture left-to-right in place, one row at a time through a scratch row;
// 4-bit pictures swap nibbles, 8-bit pictures swap bytes.
void caa_mirror_picture(P<void> picture) {
    u32 pic = picture.a;
    u32 w = 1U << (nm::view::PartPicHeaderView(pic).width() & 31);
    u32 h = 1U << (nm::view::PartPicHeaderView(pic).height() & 31);
    u32 row_buf = (u32)static_cast<s32>(native::mem_heap_alloc((s32)w).a);
    u32 pix = pic + 8;
    if (nm::view::PartPicHeaderView(pic).kind() != 1) {
        u32 half_w = w >> 1;
        for (u32 i = 0; i < h; ++i) {
            u32 row_off = i * half_w;
            for (u32 x = 0; x < half_w; ++x) {
                u8 b = *P<u8>(pix + row_off + x);
                *P<u8>(row_buf + (half_w - 1 - x)) = (u8)((b >> 4) | (b << 4));
            }
            for (u32 x = 0; x < half_w; ++x) {
                *P<u8>(pix + row_off + x) = *P<u8>(row_buf + x);
            }
        }
    } else {
        for (u32 i = 0; i < h; ++i) {
            u32 row_off = i * w;
            for (u32 x = 0; x < w; ++x) {
                *P<u8>(row_buf + (w - 1 - x)) = *P<u8>(pix + row_off + x);
            }
            for (u32 x = 0; x < w; ++x) {
                *P<u8>(pix + row_off + x) = *P<u8>(row_buf + x);
            }
        }
    }
    native::mem_heap_free((s32)row_buf);
}

// func_800E815C (set_slot_move)
// Assigns move-list row `row` to moveset slot `slot`. Also updates the slot's paired
// partner slot and keeps slots 0x2D / 0x2E consistent with each other. Returns the
// resulting row state.
s32 caa_set_slot_move(s32 slot, s32 row) {
    u32 row_off = (u32)(row * 2);
    u32 rec = (u32)native::wrs_slot_choice_move_record(-1, (s32)*P<u16>(nm::ref<u32>(nm::addr::move_choice_list) + row_off));
    u32 slot_off = (u32)(slot * 2);
    u32 spick = nm::ref<u32>(nm::addr::edited_moveset) + slot_off;
    u32 sorted = nm::ref<u32>(nm::addr::sorted_choice_list);
    u16 cur = (u16)(*P<u16>(spick) & 0x8000U);
    *P<u16>(spick) = cur;
    cur = (u16)(cur | (*P<u16>(sorted + row_off) & 0xFFFU));
    *P<u16>(spick) = cur;
    if (!(nm::view::MoveSlotRecView(rec).flags() & 0x1E80)) {
        if (nm::view::MoveSlotRecView(rec).b2() != 0) {
            *P<u16>(spick) = (u16)(cur | 0x2000U);
        }
        if (nm::view::MoveSlotRecView(rec).b1() != 0) {
            u32 sp2 = nm::ref<u32>(nm::addr::edited_moveset) + slot_off;
            *P<u16>(sp2) = (u16)(*P<u16>(sp2) | 0x4000U);
        }
    }
    u32 sp3 = nm::ref<u32>(nm::addr::edited_moveset) + slot_off;
    *P<u16>(sp3) = (u16)(*P<u16>(sp3) | 0x1000U);

    s32 partner_row = (row == 0) ? 1 : row;
    u32 off = 0;
    u8 pval = nm::moves_slot_pair_list();
    // Apply the same choice to a paired slot.
    while (pval != 0) {
        if ((s32)pval == slot) {
            native::caa_set_slot_move((s32)*P<u8>(nm::addr::moves_slot_pair_partners + off), partner_row);
            break;
        }
        off += 2;
        pval = *P<u8>(nm::addr::moves_slot_pair_list + off);
    }

    s32 ret = 0x2E;
    // Slots 0x2D and 0x2E are linked.
    if (slot == 0x2D) {
        s32 other = (s32)(*P<u16>(nm::ref<u32>(nm::addr::edited_moveset) + 0x5C) & 0xFFFU);
        if (row == 0) {
            ret = (other != 0) ? native::caa_set_slot_move(0x2E, 0) : other;
        } else {
            ret = (other == 0) ? native::caa_set_slot_move(0x2E, 1) : other;
        }
    } else if (slot == 0x2E) {
        s32 other = (s32)(*P<u16>(nm::ref<u32>(nm::addr::edited_moveset) + 0x5A) & 0xFFFU);
        if (row == 0) {
            ret = (other != 0) ? native::caa_set_slot_move(0x2D, 0) : other;
        } else {
            ret = (other == 0) ? native::caa_set_slot_move(0x2D, 1) : other;
        }
    }
    return ret;
}

// func_8012FABC (seeding_page_action)
// Handles an action on the tournament seeding page: cancel, picking two entrants to swap,
// confirming the seeding, or starting the tournament. Returns the next screen code.
s32 caa_seeding_page_action(s32 action) {
    s32 cur = (s32)nm::seeding_screen_cursor();
    s32 screen = (s32)nm::menu_screen();
    u32 row = static_cast<u32>(nm::seeding_page_rows()) + (u32)(cur * 0x88);
    // Cancel or confirm buttons.
    if (action != 0x45C) {
        if (action < 0x45D) {
            if (action != -0x45C) {
                return screen;
            }
            nm::bracket_entrant_a() = -1;
            nm::seeding_first_pick_made() = 0;
            native::pmc_mark_seeding_targets(-1);
            return screen;
        }
        if (action != 0x45D) {
            return screen;
        }
        u16 lbl = nm::view::MenuRowView(row).label();
        if (lbl == 0x643) {
            return 0x200;
        }
        s32 tk = nm::tournament_kind();
        if (tk == 1) {
            return 0x15;
        }
        if (tk & 0x80) {
            if (lbl == 0x619) {
                s16 hist = nm::screen_history_count();
                nm::entrant_count() = 0x10;
                if (hist > 0) {
                    nm::screen_history_count() = (s16)(hist - 1);
                }
                nm::menu_sound() = 0x402;
                return 5;
            }
            if (lbl == 0x61A) {
                if (tk & 0x40) {
                    nm::tournament_kind() = tk & ~0x80;
                    native::chs_slide_in_seeding_rows();
                    native::pmc_mark_seeding_targets(-1);
                    nm::seeding_screen_cursor() = 1;
                    nm::bracket_entrant_b() = -1;
                    nm::bracket_entrant_a() = -1;
                    nm::seeding_first_pick_made() = 0;
                } else {
                    screen = native::brc_begin_tournament_from_picks();
                    nm::tournament_kind() = nm::tournament_kind() & ~0x80;
                }
                nm::screen_history_count() = 0;
                return screen;
            }
            return screen;
        }
    } else {
        // Row picked: first pick marks targets, second pick completes the pair.
        if (nm::tournament_kind() == 0) {
            return native::sls_open_field_editor(0x5119);
        }
        if (nm::seeding_first_pick_made() == 0) {
            s32 pick = (s32)(nm::view::MenuRowView(row).label() & 0xFU);
            nm::seeding_first_pick_made() = 1;
            nm::bracket_entrant_a() = (s16)pick;
            s32 val = (s32)*P<u8>(nm::addr::entrant_standings + (u32)pick);
            nm::seeding_screen_cursor() = (s16)native::pmc_mark_seeding_targets(val);
            return 0x10;
        }
        nm::bracket_entrant_b() = (s16)(nm::view::MenuRowView(row).label() & 0xFU);
    }
    return native::brc_begin_tournament_from_picks();
}

// func_8011DCD8 (emit_effect_particles)
// Every N frames (N from the effect set) spawns one particle at a random offset around the
// emitter, using a line, ring or box distribution depending on the emitter mode.
void caa_emit_effect_particles(s32 frame_number) {
    u32 em = nm::ref<u32>(nm::addr::effect_particle_emitter);
    s32 every_raw = (s32)(s16)static_cast<u16>(nm::view::VertexView(em).x());
    if (every_raw == 0) {
        return;
    }
    s32 mode = nm::effects_flag();
    s32 every = (mode == 2) ? (every_raw / 3) : every_raw;
    if (caa_rem(frame_number, every) != 0) {
        return;
    }
    f32 ex = (f32)nm::view::VertexView(em).z();
    f32 spread = (f32)nm::view::VertexView(em).y();
    s32 ey = (s32)static_cast<s16>(nm::view::VertexView(em).flag());
    f32 ez = (f32)nm::view::VertexView(em).s();
    f32 x;
    f32 kind;
    s32 rate;
    s32 particle_speed;
    s32 life;
    s32 fade;
    // Distribution by emitter mode.
    if (mode == 2) {
        s32 rnd = native::math_next_random();
        s32 s0 = (rnd % 511) - 0x100;
        rate = 0xA;
        particle_speed = 0;
        life = 0xE0;
        fade = 0x60;
        kind = (f32)(0x400 - s0);
        x = (f32)((f64)ex + ((f64)(spread * (f32)s0) * nm::f64_0p01171875()));
    } else if (mode == 3) {
        s32 rnd = native::math_next_random();
        s32 s0 = (rnd % 1023) + 0x200;
        s32 q = (s0 < 0) ? (s0 + 7) : s0;
        f32 ang = (f32)((f64)((q >> 3) & 0xFF) * nm::f64_0p024543671875_2());
        ez += spread * native::math_sinf(ang);
        kind = (f32)s0;
        rate = 5;
        particle_speed = 0x50;
        life = 0x100;
        fade = 0x30;
        x = ex + (spread * native::math_cosf(ang) * 0.5f);
    } else {
        s32 rnd = native::math_next_random();
        s32 s0 = (rnd % 1023) + 0x200;
        s32 q = (s0 < 0) ? (s0 + 7) : s0;
        f32 ang = (f32)((f64)((q >> 3) & 0xFF) * nm::f64_0p024543671875_3());
        x = ex + (spread * native::math_sinf(ang));
        kind = (f32)s0;
        rate = 5;
        particle_speed = 0x50;
        life = 0x100;
        fade = 0x30;
        ez += 2.0f * (spread * native::math_cosf(ang)) * 0.33333334f;
    }
    native::tfs_start_effect_particle(LIFT_TRUNC_W_S(x), ey, LIFT_TRUNC_W_S(ez), LIFT_TRUNC_W_S(kind), rate, particle_speed, life, fade);
}

// func_8012F328 (point_in_wall_quad)
// Tests whether a point lies on a wall quad: compares the quad's area with the sum of the
// four triangles formed by the point and each edge. Returns 1 when they match.
s32 caa_point_in_wall_quad_native(const nm::Vec3f corners[4], const nm::Vec3f& pt) {
    auto cross_len = [](const nm::Vec3f& a, const nm::Vec3f& b) -> f32 {
        const nm::Vec3f c = native::math_vec3_scale_native(native::math_vec3_cross_native(a, b), 0.01f);
        return native::math_sqrtf(static_cast<f32>((c.x * c.x) + (c.y * c.y) + (c.z * c.z)));
    };
    const nm::Vec3f e0 = native::math_vec3_sub_native(corners[0], corners[1]);
    const nm::Vec3f e1 = native::math_vec3_sub_native(corners[0], corners[2]);
    const nm::Vec3f e2 = native::math_vec3_sub_native(corners[0], corners[3]);
    const f32 r1 = cross_len(e0, e1);
    const f32 r2 = cross_len(e1, e2);

    const nm::Vec3f p0 = native::math_vec3_sub_native(pt, corners[0]);
    const nm::Vec3f p1 = native::math_vec3_sub_native(pt, corners[1]);
    const nm::Vec3f p2 = native::math_vec3_sub_native(pt, corners[2]);
    const nm::Vec3f p3 = native::math_vec3_sub_native(pt, corners[3]);
    const f32 r3 = cross_len(p0, p1);
    const f32 r4 = cross_len(p1, p2);
    const f32 r5 = cross_len(p2, p3);
    const f32 r6 = cross_len(p3, p0);

    const f32 diff = native::misc_abs_float(static_cast<f32>((r1 + r2) - (((r3 + r4) + r5) + r6)));
    return ((f64)diff <= nm::f64_1_30()) ? 1 : 0;
}

s32 caa_point_in_wall_quad(s32 wall, s32 point) {
    const nm::Vec3f corners[4] = {
        native::math_short_vec_to_float_native(P<void>(wall + 0x0)),
        native::math_short_vec_to_float_native(P<void>(wall + 0x6)),
        native::math_short_vec_to_float_native(P<void>(wall + 0xC)),
        native::math_short_vec_to_float_native(P<void>(wall + 0x12)),
    };
    return caa_point_in_wall_quad_native(corners, native::math_read_vec3(static_cast<u32>(point)));
}

// func_8010CC24 (apply_remembered_match_settings)
// Restores the remembered match settings when a match-setup menu opens: player choice,
// rules, title on the line (validated against the save), and the number of entrants or
// team size clamped for the mode. Finishes by setting the match flags for the kind.
void caa_apply_remembered_match_settings(void) {
    s32 kept = 0;
    s32 context = native::ovl_menu_context();
    if (context >= 0 && (context < 2 || (context >= 3 && context < 7))) {
        if (native::ovl_menu_context() != 3) {
            s32 player = (s32)nm::remembered_player();
            if (player < 0) {
                player = (s32)*P<s8>(nm::ref<u32>(nm::addr::match_type_settings) + 0);
            }
            native::ama_apply_player_choice(player);
        }
        // Rules and the title at stake.
        if (nm::remembered_choice_3() < 0) {
            native::caa_init_rules_page();
        }
        s32 rem_title = (s32)nm::remembered_title();
        nm::title_on_the_line() = (rem_title >= -1) ? rem_title : (s32)*P<s8>(nm::ref<u32>(nm::addr::match_type_settings) + 1);
        if (nm::title_on_the_line() >= 7 && !native::belts_is_imported_index(nm::title_on_the_line())) {
            nm::title_on_the_line() = -1;
        }
        s32 totl = nm::title_on_the_line();
        if (totl >= 0 && native::belts_index_is_tag(totl) && native::menus_is_large_tag_match()) {
            nm::title_on_the_line() = -1;
            totl = -1;
        }
        if (totl >= 0 && totl < 7) {
            native::gea_load_titles_from_save();
            if (nm::view::TitleRecordView(nm::addr::title_records + static_cast<u32>(nm::title_on_the_line() * 0x34)).state_s() != 0) {
                nm::title_on_the_line() = -1;
            }
            totl = nm::title_on_the_line();
        }
        nm::remembered_title() = (s8)totl;
        native::belts_sync_active_from_title_index(totl);

        // Entrant / team count for the modes that have one.
        s32 ctx3 = native::ovl_menu_context();
        if (ctx3 == 1 || ctx3 == 3) {
            s32 pnum = (s32)nm::pages_number();
            kept = pnum;
            if (pnum <= 0) {
                s32 sb2 = (s32)*P<s8>(nm::ref<u32>(nm::addr::match_type_settings) + 2);
                kept = sb2;
                if (sb2 > 0) {
                    nm::pages_number() = (s8)kept;
                } else {
                    kept = (native::ovl_menu_context() == 3) ? 0x10 : 4;
                }
            }
        }
        s32 ctx4 = native::ovl_menu_context();
        if (ctx4 == 1) {
            if (kept >= 0x29) kept = 0x28;
            if (kept < 4) kept = 4;
            nm::mode_number() = (s16)kept;
            native::sls_store_team_sizes(1);
        } else if (ctx4 == 3) {
            if (kept >= 0x11) kept = 0x10;
            if (kept < 3) kept = 3;
            s32 mt = nm::match_type();
            nm::entrant_count() = (s16)kept;
            nm::bracket_entrant_a() = 0;
            nm::bracket_entrant_b() = 0;
            nm::picks_wanted() = (mt & 2) ? (s16)((s32)(kept << 16) >> 15) : (s16)kept;
        }
    }
    native::gce_set_match_flags_from_kind();
}

// func_80112FBC (draw_intro_letterbox)
// Draws the intro's letterbox: the border picture strips plus solid rectangles that mask
// the screen edges.
void caa_draw_intro_letterbox(P<P<void>> list) {
    u32 dl = *P<u32>(list.a);
    s32 pic = native::files_ovlb_pic_load(0xC5);
    if (pic != 0) {
        u32 g = dl;
        nm::view::MatchObjectView(g).holder() = (s32)0xDE000000u; nm::view::MatchObjectView(g).kind() = 0xF3780;
        nm::view::MatchObjectView(g).held_by() = (s32)0xDE000000u; nm::view::MatchObjectView(g).last_holder() = 0xF3748;
        nm::view::MatchObjectView(g).link_10() = (s32)0xDE000000u; nm::view::MatchObjectView(g).climber_side_0() = 0x131398;
        nm::view::MatchObjectView(g).climber_side_1() = (s32)0xDE000000u; nm::view::MatchObjectView(g).tip_count() = 0x12E3A0;
        *P<s32>(g + nm::field::MatchObject::flags) = (s32)0xFD500000u; nm::view::MatchObjectView(g).wobble_time() = pic - 0x80000000u + 0x30u;
        *P<s32>(g + nm::field::MatchObject::wobble_x) = (s32)0xF5500000u; *P<s32>(g + nm::field::MatchObject::wobble_y) = 0x07000000;
        *P<s32>(g + nm::field::MatchObject::wobble_z) = (s32)0xE6000000u; nm::view::MatchObjectView(g).kept_angle_34() = 0;
        nm::view::MatchObjectView(g).kept_angle_38() = (s32)0xF3000000u; nm::view::MatchObjectView(g).kept_angle_3c() = 0x073FF100;
        nm::view::MatchObjectView(g).kept_angle_40() = (s32)0xE7000000u; *P<s32>(g + nm::field::MatchObject::x) = 0;
        *P<s32>(g + nm::field::MatchObject::y) = (s32)0xF5401000u; *P<s32>(g + nm::field::MatchObject::z) = 0;
        nm::view::MatchObjectView(g).angle_50() = (s32)0xF2000000u; nm::view::MatchObjectView(g).angle_54() = 0x1FC07C;
        nm::view::MatchObjectView(g).angle_58() = 0x02180000;       nm::view::MatchObjectView(g).angle_5c() = (s32)0xFFC00060u;
        *P<s32>(g + nm::field::MatchObject::velocity_x) = 0x02180002;       *P<s32>(g + nm::field::MatchObject::velocity_y) = 0x07C00060;
        *P<s32>(g + nm::field::MatchObject::velocity_z) = 0x02180004;       nm::view::MatchObjectView(g).spin_6c() = (s32)0xFFC00360u;
        nm::view::MatchObjectView(g).spin_70() = 0x02180006;       nm::view::MatchObjectView(g).spin_74() = 0x07C00360;
        *P<s32>(g + nm::field::MatchObject::spin) = 0x02140000;       *P<s32>(g + nm::field::MatchObject::gravity) = 0;
        *P<s32>(g + nm::field::MatchObject::unknown_80) = 0x02140002;       *P<s32>(g + nm::field::MatchObject::unknown_84) = 0x10000000;
        *P<s32>(g + nm::field::MatchObject::spin_step_88) = 0x02140004;       *P<s32>(g + nm::field::MatchObject::spin_step_8c) = 0x400;
        nm::view::MatchObjectView(g).spin_step_90() = 0x02140006;       nm::view::MatchObjectView(g).spin_94() = 0x10000400;
        *P<s32>(g + nm::field::MatchObject::effect_speed_98) = 0x07000206;       *P<s32>(g + nm::field::MatchObject::effect_speed_9c) = 0x604;
        *P<s32>(g + nm::field::MatchObject::effect_speed_a0) = (s32)0xDE000000u; *P<s32>(g + nm::field::MatchObject::effect_speed_a0_step) = 0x12E360;
        *P<s32>(g + nm::field::MatchObject::kept_x) = (s32)0xFCFFFFFFu; *P<s32>(g + nm::field::MatchObject::kept_y) = (s32)0xFFFDF6FBu;
        dl = g + 0xB0u;
        native::hfs_draw_screen_rectangle_dl(dl, 0x1F0, 0, 0x1DF, 0xEF);
        native::hfs_draw_screen_rectangle_dl(dl, 0, 0, 0x1DF, 0x18);
        native::hfs_draw_screen_rectangle_dl(dl, 0, 0xD8, 0x1DF, 0xEF);
        *P<u32>(list.a) = dl;
    }
}

// func_8012AE3C (wrestler_state_178_hit_on_ladder)
// State 178 (hit while on a ladder): applies the damage, knocks the ladder in the facing
// direction, then either falls (state 0xB3) or plays a hit reaction and stays on.
void caa_wrestler_state_178_hit_on_ladder(P<void> step) {
    u32 st = step.a;
    if (native::maf_attach_to_ladder(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a))) != 0) {
        return;
    }
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::maf_on_animation_ending((s32)st, 0);
        }
        return;
    }
    s32 sc2 = (s32)(nm::view::WrestlerView(man).state_counter() & 4U);
    // Phase 0: damage and the push on the ladder.
    if (sc2 == 0) {
        native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a), (s32)man);
    }
    u32 m2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 sc1 = (s32)(nm::view::WrestlerView(m2).state_counter() & 2U);
    s32 kstr = (sc1 != 0) ? 2 : 1;
    const nm::Vec3f push_dir = native::math_vector_from_angle_native(nm::view::WrestlerView(m2).facing(), 1.0f);
    u32 m3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    native::gwm_knock_match_object_vec(nm::view::WrestlerView(m3).ladder(), (u32)kstr, push_dir, 0);

    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 sc0 = (s32)(nm::view::WrestlerView(w).state_counter() & 1U);
    // Decide between falling off and hanging on.
    if (sc0 != 0) {
        native::wh_change_state((s32)w, 0xB3);
        return;
    }
    if (native::gla_roll_chance_by_kind((s32)w, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0x13) != 0) {
        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0xB3);
        return;
    }
    u32 m4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    if (nm::view::WrestlerView(m4).prev_state() == 0xBD) {
        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0xB3);
        return;
    }
    s32 file = (nm::view::WrestlerView(m4).rung() == 5) ? 0x32C3 : 0x32B2;
    native::ama_start_animation((s32)m4, file, 6);
    u32 m5 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 next_p = nm::view::WrestlerView(m5).phase() + 1;
    nm::view::WrestlerView(m5).phase() = next_p;
}

// func_8012FBD0 (aim_head_at_target)
// Turns a wrestler's head toward his target. Computes the yaw and pitch to the target and
// moves the look angles toward them by limited steps (8 and 4 degrees), clamped to
// +/-67.5 and +/-30. Returns 1; the look is zeroed when head tracking is off.
s32 caa_aim_head_at_target(s32 slot, P<void> look) {
    u32 w = nm::addr::wrestler_records + (u32)(slot * 0x358);
    {
        f32 aim_x = 0.0f, aim_y = 0.0f, aim_z = 0.0f;
        if (native::targeting_head_aim_point(slot, &aim_x, &aim_y, &aim_z)) {
            f32 sp_out[9]{};
            const nm::Vec3f aim_pt{ aim_x, aim_y, aim_z };
            native::math_measure_between_points_native(
                native::math_read_vec3(w + 0x150u),
                aim_pt,
                sp_out);
            const s32 ad1 = native::math_angle_difference(LIFT_TRUNC_W_S(sp_out[7]), nm::view::WrestlerView(w).facing());
            const f32 goal_y = std::clamp(static_cast<f32>(static_cast<f64>(ad1) * nm::f64_0p087890625_7()), -67.5f, 67.5f);
            const f32 prev_y = nm::view::Vec3fView(look.a).y();
            const f32 dy = std::clamp(goal_y - prev_y, -10.0f, 10.0f);
            nm::view::Vec3fView(look.a).y() = std::clamp(prev_y + dy, -67.5f, 67.5f);

            const s32 vang = native::math_angle_of_vector(static_cast<f32>(static_cast<f64>(sp_out[4]) * nm::f64_1p25_5()), sp_out[1]);
            const s32 ad2 = native::math_angle_difference(vang, 0x400);
            const f32 goal_x = std::clamp(static_cast<f32>(-(static_cast<f64>(ad2) * nm::f64_0p087890625_8())), -30.0f, 30.0f);
            const f32 prev_x = nm::view::Vec3fView(look.a).x();
            const f32 dx = std::clamp(goal_x - prev_x, -5.0f, 5.0f);
            nm::view::Vec3fView(look.a).x() = std::clamp(prev_x + dx, -30.0f, 30.0f);
            nm::view::Vec3fView(look.a).z() = 0.0f;
            return 1;
        }
    }
    if (!(nm::view::WrestlerView(w).flags_8a() & 0x100U)) {
        nm::view::Vec3fView(look).x() = 0.0f;        nm::view::Vec3fView(look).y() = 0.0f;        nm::view::Vec3fView(look).z() = 0.0f;        return 0;
    }
    f32 sp_out[9];
    u32 tgt = nm::addr::wrestler_records + (u32)(nm::view::WrestlerView(w).target_slot() * 0x358);
    // Yaw toward the target.
    native::math_measure_between_points_native(
        native::math_read_vec3(w + 0x150u),
        native::math_read_vec3(tgt + 0x150u),
        sp_out);

    s32 ad1 = native::math_angle_difference(LIFT_TRUNC_W_S(sp_out[7]), nm::view::WrestlerView(w).facing());
    f32 goal_y = (f32)((f64)ad1 * nm::f64_0p087890625_7());
    f32 step_y = goal_y;
    if (nm::f64_8_2() < (f64)goal_y) step_y = 8.0f;
    if ((f64)step_y < nm::f64_minus_8()) step_y = -8.0f;
    f32 cur_y = nm::view::Vec3fView(look.a).y() + step_y;
    nm::view::Vec3fView(look.a).y() = cur_y;
    if (native::misc_abs_float(goal_y) < native::misc_abs_float(cur_y)) {
        nm::view::Vec3fView(look.a).y() = goal_y;
    }
    if (nm::f64_67p5() < (f64)nm::view::Vec3fView(look.a).y()) nm::view::Vec3fView(look.a).y() = 67.5f;
    if ((f64)nm::view::Vec3fView(look.a).y() < nm::f64_minus_67p5()) nm::view::Vec3fView(look.a).y() = -67.5f;
    if (!(nm::view::WrestlerView(w).area_bits() & 0xAU) && nm::view::WrestlerView(w).anim_file() != 0x2F3C) {
        nm::view::Vec3fView(look).y() = 0.0f;    }

    // Pitch toward the target.
    s32 vang = native::math_angle_of_vector((f32)((f64)sp_out[4] * nm::f64_1p25_5()), sp_out[1]);
    s32 ad2 = native::math_angle_difference(vang, 0x400);
    f32 goal_x = (f32)-((f64)ad2 * nm::f64_0p087890625_8());
    f32 step_x = goal_x;
    if (nm::f64_4_2() < (f64)goal_x) step_x = 4.0f;
    if ((f64)step_x < nm::f64_minus_4()) step_x = -4.0f;
    f32 cur_x = nm::view::Vec3fView(look.a).x() + step_x;
    nm::view::Vec3fView(look.a).x() = cur_x;
    if (native::misc_abs_float(goal_x) < native::misc_abs_float(cur_x)) {
        nm::view::Vec3fView(look.a).x() = goal_x;
    }
    if (nm::f64_30_8() < (f64)nm::view::Vec3fView(look.a).x()) nm::view::Vec3fView(look.a).x() = 30.0f;
    if ((f64)nm::view::Vec3fView(look.a).x() < nm::f64_minus_30()) nm::view::Vec3fView(look.a).x() = -30.0f;
    return 1;
}

// func_8002E4E0 (n_al_audio_frame)
// Builds one audio frame's command list: runs every client whose event time falls inside
// the frame, then pulls samples through the bus chain in chunks until `samples` are
// produced, and recycles finished voices. Returns the advanced command pointer.
s32 caa_n_al_audio_frame(s32 commands, P<s32> count, s32 out_buffer, s32 samples) {
    u32 synth = nm::ref<u32>(nm::addr::n_synth);
    s32 left = samples;
    s32 plist = nm::view::NSynthView(synth).player_list();
    s32 cmd = commands;
    s32 out = out_buffer;
    if (plist == 0) {
        *P<s32>(count.a) = 0;
    } else {
        s32 ptime = nm::view::ALPlayerView(plist).sample_time();
        s32 nct = nm::view::NSynthView(synth).next_call_time();
        // Run client handlers that are due.
        if ((ptime - nct) < left) {
            do {
                u32 s5 = nm::ref<u32>(nm::addr::n_synth);
                s32 ct = ptime & ~0xF;
                nm::view::NSynthView(s5).current_time() = ct;
                u32 fn = static_cast<u32>(nm::view::ALPlayerView(plist).client_data());
                s32 micros = 0;
                switch (fn) {
                case nm::addr::match_tick_callback_fn:
                    micros = native::gwm_sound_player_tick();
                    break;
                default:
                    break;
                }
                s32 ns = native::util_n_time_to_samples_no_round(micros);
                u32 s1 = nm::ref<u32>(nm::addr::n_synth);
                s32 next_pt = nm::view::ALPlayerView(plist).sample_time() + ns;
                nm::view::ALPlayerView(plist).sample_time() = next_pt;
                ptime = next_pt;
                nct = nm::view::NSynthView(s1).next_call_time();
            } while ((ptime - nct) < left);
        }
        u32 s4 = nm::ref<u32>(nm::addr::n_synth);
        nm::view::NSynthView(s4).current_time() = nm::view::NSynthView(s4).current_time() & ~0xF;
        // Pull the output in chunks.
        while (left > 0) {
            u32 s6 = nm::ref<u32>(nm::addr::n_synth);
            s32 chunk = nm::view::NSynthView(s6).max_out_samples();
            s32 below = (left < chunk) ? 1 : 0;
            if (below != 0) {
                chunk = left;
            }
            s32 nct3 = nm::view::NSynthView(s6).next_call_time();
            nm::view::NSynthView(s6).output_buffer() = out;
            cmd = static_cast<s32>(native::eng_n_al_save_pull(nct3, cmd, 0, 0).a);
            u32 s2 = nm::ref<u32>(nm::addr::n_synth);
            left -= chunk;
            out += chunk * 4;
            nm::view::NSynthView(s2).next_call_time() = nm::view::NSynthView(s2).next_call_time() + chunk;
        }
        s32 cnt = (cmd - commands) >> 3;
        *P<s32>(count.a) = cnt;
        native::eng_n_collect_pvoices();
    }
    return cmd;
}

// func_8011C03C (load_effect_sprite_texture)
// Emits the texture load for one frame of an effect sprite. Returns -1 when loaded, 0 when
// the frame has no texture.
s32 caa_load_effect_sprite_texture_dl(u32& dl, P<void> sprite, s32 frame_index) {
    u32 sp = sprite.a;
    u32 next = dl;
    s32 tex = native::ovl_effect_frame_texture((s32)static_cast<u16>(nm::view::VertexView(sp).t()) + frame_index);
    if (tex == 0) {
        return 0;
    }
    nm::view::GfxView(next)[0].w0() = (s32)0xFD500000u;
    nm::view::GfxView(next)[0].w1() = tex - (s32)0x80000000u;
    nm::view::GfxView(next)[1].w0() = (s32)0xF5500000u;
    u8 be = nm::view::VertexView(sp).b();
    u8 bd = nm::view::VertexView(sp).g();
    nm::view::GfxView(next)[1].w1() = (s32)(((be & 0xFU) << 14) | (((bd & 0xFU) * 0x10U) | 0x07000000U));
    nm::view::GfxView(next)[2].w0() = (s32)0xE6000000u;
    nm::view::GfxView(next)[2].w1() = 0;
    nm::view::GfxView(next)[3].w0() = (s32)0xF3000000u;

    s32 w = 1 << (nm::view::VertexView(sp).g() & 31);
    s32 q1 = ((w < 0) ? (w + 0xF) : w) >> 4;
    s32 dxt_num = (q1 > 0) ? (q1 + 0x7FF) : 0x800;

    s32 w2 = 1 << (nm::view::VertexView(sp).g() & 31);
    s32 texels = (((w2 << (nm::view::VertexView(sp).b() & 31)) + 3) >> 2) - 1;
    if (texels >= 0x800) {
        texels = 0x7FF;
    }
    s32 q2 = ((w2 < 0) ? (w2 + 0xF) : w2) >> 4;
    s32 dxt = (q2 <= 0) ? (dxt_num & 0xFFF) : (caa_div(dxt_num, q2) & 0xFFF);
    nm::view::GfxView(next)[3].w1() = (s32)(((texels & 0xFFF) << 12) | 0x07000000 | dxt);

    nm::view::GfxView(next)[4].w0() = (s32)0xE7000000u;
    nm::view::GfxView(next)[4].w1() = 0;
    s32 w3 = 1 << (nm::view::VertexView(sp).g() & 31);
    nm::view::GfxView(next)[5].w0() = (s32)((((((w3 >> 1) + 7) >> 3) & 0x1FF) << 9) | (s32)0xF5400000u);
    nm::view::GfxView(next)[5].w1() = (s32)(((nm::view::VertexView(sp).b() & 0xFU) << 14) | ((nm::view::VertexView(sp).g() & 0xFU) * 0x10U));
    nm::view::GfxView(next)[6].w0() = (s32)0xF2000000u;
    nm::view::GfxView(next)[6].w1() = (s32)((((((1 << (nm::view::VertexView(sp).g() & 31)) - 1) * 4) & 0xFFF) << 12)
                               | (((((1 << (nm::view::VertexView(sp).b() & 31)) - 1) * 4) & 0xFFF)));
    dl = next + 0x38u;
    return -1;
}

s32 caa_load_effect_sprite_texture(s32 list, P<void> sprite, s32 frame_index) {
    u32 dl = *P<u32>(static_cast<u32>(list));
    const s32 ret = caa_load_effect_sprite_texture_dl(dl, sprite, frame_index);
    if (ret != 0) {
        *P<u32>(static_cast<u32>(list)) = dl;
    }
    return ret;
}

// func_8013533C (start_slide_off_cage_wall)
// Starts a wrestler sliding down off the cage wall: computes a landing point out from the
// wall, nudges it clear of the other wrestler when he is in the way, sets the slide and
// turns to face away from the wall.
void caa_start_slide_off_cage_wall(P<void> wrestler, P<void> other) {
    u32 w = wrestler.a;
    u32 o = other.a;
    // Landing point: out from the wall along its normal.
    const u32 wall_addr = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
    const nm::Vec3f wall_origin = native::math_short_vec_to_float_native(P<void>(wall_addr));
    const nm::Vec3f body = native::math_read_vec3(w + 0x120u);
    const nm::Vec3f wall_normal = native::math_read_vec3(wall_addr + 0x18u);
    f32 proj = native::core_projection_along_native(wall_origin, wall_normal, body);
    nm::Vec3f push_offset = native::math_vec3_scale_native(wall_normal, 60.0f);
    f32 scale = (f32)(nm::f64_1_34() - ((f64)proj * nm::f64_0p016666666666666666()));
    push_offset = native::math_vec3_scale_native(push_offset, scale);
    nm::Vec3f slide_target = native::math_vec3_add_native(body, push_offset);
    native::wh_snap_position_to_body((s32)w);
    slide_target.y = nm::view::WrestlerView(w).y();

    // Keep clear of the other wrestler below.
    if (nm::view::WrestlerView(o).area_bits() & 0x400U) {
        u32 nw = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
        s32 wang = native::math_angle_of_vector(nm::view::WallRecordView(nw).normal_x(), nm::view::WallRecordView(nw).normal_z());
        s32 quad = native::math_angle_quadrant(native::math_add_angles(wang, 0x800));
        if (nm::view::WrestlerView(o).zone_index() == quad && (f64)nm::view::WrestlerView(o).body_y() < nm::f64_400_4()) {
            f32 sep = (quad & 1)
                ? (nm::view::WrestlerView(o).body_z() - nm::view::WrestlerView(w).body_z())
                : (nm::view::WrestlerView(o).body_x() - nm::view::WrestlerView(w).body_x());
            f32 mag = native::misc_abs_float(sep);
            f64 d25 = nm::f64_25_3();
            if ((f64)mag < d25) {
                f64 sd = (f64)sep;
                if (quad & 1) {
                    f64 cur = (f64)slide_target.z;
                    slide_target.z = (f32)(!(sd < 0.0) ? (cur - (d25 - sd)) : (cur + (sd + d25)));
                    f32 m2 = native::misc_abs_float(slide_target.z);
                    if (nm::f64_185_5() < (f64)m2) {
                        f64 v = (f64)slide_target.z;
                        slide_target.z = (f32)((v < 0.0) ? (v + nm::f64_50_13()) : (v - nm::f64_50_14()));
                    }
                } else {
                    f64 cur = (f64)slide_target.x;
                    slide_target.x = (f32)(!(sd < 0.0) ? (cur - (d25 - sd)) : (cur + (sd + d25)));
                    f32 m3 = native::misc_abs_float(slide_target.x);
                    if (nm::f64_185_6() < (f64)m3) {
                        f64 v = (f64)slide_target.x;
                        slide_target.x = (f32)((v < 0.0) ? (v + nm::f64_50_15()) : (v - nm::f64_50_16()));
                    }
                }
            }
        }
    }
    // Start the slide and the turn.
    native::awa_set_slide_vector_vec(wrestler, native::math_read_vec3(w + 0xFCu), slide_target, 6);
    u32 nw2 = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
    s32 wang2 = native::math_angle_of_vector(nm::view::WallRecordView(nw2).normal_x(), nm::view::WallRecordView(nw2).normal_z());
    s32 goal_ang = native::math_add_angles(wang2, 0x800);
    s32 ad = native::math_angle_difference(goal_ang, nm::view::WrestlerView(w).facing());
    nm::view::WrestlerView(w).slide_steps() = 6;
    nm::view::WrestlerView(w).slide_turn() = ad / 6;
}

// func_800EBFDC (story_match_role_man)
// Returns the cast entry (from `record`) for a role in a story match. The role-to-slot
// mapping depends on the match kind byte and which side the player is on.
u32 caa_story_match_role_man(s32 role, P<void> record) {
    s32 slots[4] = {
        nm::story_role_man_defaults(),
        *P<s32>(nm::addr::story_match_role_arg_0),
        *P<s32>(nm::addr::story_match_role_arg_1),
        *P<s32>(nm::addr::story_match_role_arg_2)
    };
    u8 b8 = nm::view::StoryMatchRoleView(record.a).b8();
    u8 b9 = nm::view::StoryMatchRoleView(record.a).b9();
    switch (b8) {
    case 0: case 4: case 5: case 10: case 14: case 15: case 17:
        if (b9 == 2) { slots[0] = 1; slots[2] = 0; }
        else         { slots[0] = 0; slots[2] = 1; }
        break;
    case 1: case 6:
        if (b9 == 2) { slots[0] = 2; slots[1] = 3; slots[2] = 0; slots[3] = 1; }
        else         { slots[0] = 0; slots[1] = 1; slots[2] = 2; slots[3] = 3; }
        break;
    case 2: case 7: case 11: {
        u8 lo = b9 & 3U;
        slots[0] = (lo == 2) ? 1 : (lo == 3 ? 2 : 0);
        u8 hi = b9 & 0xCU;
        slots[2] = (hi == 4) ? 0 : (hi == 8 ? 1 : 2);
        break;
    }
    case 3: case 8: case 12: case 16: case 18: case 19:
        if (b9 == 2) { slots[0] = 2; slots[2] = 0; slots[3] = 1; }
        else         { slots[0] = 0; slots[1] = 1; slots[2] = 2; }
        break;
    case 9: case 13:
        if (b9 != 0) { slots[0] = 0; slots[1] = 1; slots[2] = 3; slots[3] = 2; }
        break;
    default:
        break;
    }
    return (u32)*P<u16>(record.a + (u32)(slots[role & 3] * 2));
}

// func_801085AC (draw_picture_over_screen)
// Draws a full-screen picture: 8-bit pictures as four horizontal bands with a palette,
// other formats as a single stretched quad.
void caa_draw_picture_over_screen(P<P<void>> list, P<void> record, s32 pixels, s32 palette) {
    u32 g = *P<u32>(list.a);
    if (nm::view::DataTableHeaderView(record.a).count_byte() == 8) {
        nm::view::GfxView(g)[0].w0() = (s32)0xFD100000u; nm::view::GfxView(g)[0].w1() = palette - (s32)0x80000000u;
        nm::view::GfxView(g)[1].w0() = (s32)0xE8000000u; nm::view::GfxView(g)[1].w1() = 0;
        nm::view::GfxView(g)[2].w0() = (s32)0xF5000100u; nm::view::GfxView(g)[2].w1() = 0x07000000;
        nm::view::GfxView(g)[3].w0() = (s32)0xE6000000u; nm::view::GfxView(g)[3].w1() = 0;
        nm::view::GfxView(g)[4].w0() = (s32)0xF0000000u; nm::view::GfxView(g)[4].w1() = 0x073FC000;
        nm::view::GfxView(g)[5].w0() = (s32)0xE7000000u; nm::view::GfxView(g)[5].w1() = 0;
        *P<u32>(list.a) = g + 0x30u;
        // 8-bit: four bands.
        for (s32 band = 0; band < 4; ++band) {
            s32 b16 = band * 0x10;
            s32 btop = b16 - (band != 0);
            native::gcf_load_texture_tile(P<P<s32>>(list.a), pixels, 1, 0x40, 0, btop, 0x3F, static_cast<s32>(btop + 0x10 + (band < 3)));
            s32 top = band * 0x3C;
            native::ama_set_quad_screen_and_texture(P<P<s32>>(list.a), 0, 0, top, 0x1E0, (band + 1) * 0x3C, 0, b16, 0x3F, b16 + 0x10);
            u32 g3 = *P<u32>(list.a);
            nm::view::GfxView(g3).w0() = 0x07000206;
            nm::view::GfxView(g3).w1() = 0x604;
            *P<u32>(list.a) = g3 + 8u;
        }
    } else {
        nm::view::GfxView(g)[0].w0() = (s32)0xFD100000u; nm::view::GfxView(g)[0].w1() = palette - (s32)0x80000000u;
        nm::view::GfxView(g)[1].w0() = (s32)0xE8000000u; nm::view::GfxView(g)[1].w1() = 0;
        nm::view::GfxView(g)[2].w0() = (s32)0xF5000100u; nm::view::GfxView(g)[2].w1() = 0x07000000;
        nm::view::GfxView(g)[3].w0() = (s32)0xE6000000u; nm::view::GfxView(g)[3].w1() = 0;
        nm::view::GfxView(g)[4].w0() = (s32)0xF0000000u; nm::view::GfxView(g)[4].w1() = 0x0703C000;
        nm::view::GfxView(g)[5].w0() = (s32)0xE7000000u; nm::view::GfxView(g)[5].w1() = 0;
        nm::view::GfxView(g)[6].w0() = (s32)0xFD500000u; nm::view::GfxView(g)[6].w1() = pixels - (s32)0x80000000u;
        nm::view::GfxView(g)[7].w0() = (s32)0xF5500000u; nm::view::GfxView(g)[7].w1() = 0x07000000;
        nm::view::GfxView(g)[8].w0() = (s32)0xE6000000u; nm::view::GfxView(g)[8].w1() = 0;
        nm::view::GfxView(g)[9].w0() = (s32)0xF3000000u; nm::view::GfxView(g)[9].w1() = 0x073FF200;
        nm::view::GfxView(g)[10].w0() = (s32)0xE7000000u; nm::view::GfxView(g)[10].w1() = 0;
        nm::view::GfxView(g)[11].w0() = (s32)0xF5400800u; nm::view::GfxView(g)[11].w1() = 0;
        nm::view::GfxView(g)[12].w0() = (s32)0xF2000000u; nm::view::GfxView(g)[12].w1() = 0xFC0FC;
        *P<u32>(list.a) = g + 0x68u;
        native::ama_set_quad_screen_and_texture(P<P<s32>>(list.a), 0, 0, 0, 0x1E0, 0xF0, 0, 0, 0x3F, 0x3F);
        u32 g4 = *P<u32>(list.a);
        nm::view::Span2iView(g4).start() = 0x07000206;
        nm::view::Span2iView(g4).end() = 0x604;
        *P<u32>(list.a) = g4 + 8u;
    }
}

// func_80127DCC (start_grapple_tie_up_attacker)
// Puts the attacker into a grapple tie-up with `man`: works out the facing he must turn to
// from the grab flags (front, back, side, mirrored), where he must slide to stand at the
// right distance (or on the rope line), and starts the matching animation.
void caa_start_grapple_tie_up_attacker(P<void> wrestler, P<void> man) {
    nm::Vec3f standoff_vec{0.0f, 0.0f, 0.0f};

    u32 w = wrestler.a;
    u32 m = man.a;
    s32 file = 0;
    nm::view::WrestlerView(w).wanted_facing() = native::math_angle_to((s32)(w + 0x120), (s32)(m + 0x120));
    nm::view::WrestlerView(w).turn_steps() = 6;

    s32 gf = nm::view::WrestlerView(w).grab_flags();
    // Facing by grab type.
    if (gf & 0x800) {
        if (gf & 0x80) {
            file = 0x2E85;
            standoff_vec.z = 53.5f;
        } else {
            file = 0x2E81;
            standoff_vec.z = 73.5f;
        }
        gf = nm::view::WrestlerView(w).grab_flags();
    }
    if (gf & 0x100) {
        if (gf & 0x80) {
            file = 0x2E8D;
            standoff_vec.z = 30.0f;
            nm::view::WrestlerView(w).wanted_facing() = nm::view::WrestlerView(m).facing();
        } else {
            file = 0x2E89;
            standoff_vec.z = 72.1f;
            nm::view::WrestlerView(w).wanted_facing() = native::math_add_angles(nm::view::WrestlerView(m).facing(), 0x800);
        }
    }
    if (nm::view::WrestlerView(w).grab_flags() & 0x200) {
        s32 zi = nm::view::WrestlerView(m).zone_index();
        nm::view::WrestlerView(w).corner() = (s16)zi;
        nm::view::WrestlerView(m).corner() = (s16)zi;
        file = 0x2E91;
        nm::view::WrestlerView(w).wanted_facing() = *P<s32>(nm::addr::side_angles + (u32)(zi * 4));
        standoff_vec.z = 76.0f;
    }
    if (nm::view::WrestlerView(w).grab_flags() & 0x400) {
        s32 zi = nm::view::WrestlerView(w).zone_index();
        nm::view::WrestlerView(w).corner() = (s16)zi;
        nm::view::WrestlerView(m).corner() = (s16)zi;
        file = 0x2E95;
        nm::view::WrestlerView(w).wanted_facing() = nm::view::WrestlerView(w).facing();
    }
    gf = nm::view::WrestlerView(w).grab_flags();
    if (gf & 0x200000) {
        file = 0x2EA1;
    }
    // Standing-off position and slide.
    if (gf & 0x400) {
        nm::view::WrestlerView(w).slide_x() = 0.0f;        nm::view::WrestlerView(w).dive_height_step() = 0.0f;        nm::view::WrestlerView(w).slide_z() = 0.0f;    } else {
        nm::Vec3f origin = (gf & 0x200)
            ? caa_snap_to_rope_line_native(m)
            : native::math_read_vec3(m + 0x120u);
        s32 ang = native::math_add_angles(nm::view::WrestlerView(w).wanted_facing(), 0x800);
        nm::Vec3f slide_target{0.0f, 0.0f, 0.0f};
        native::math_rotate_offset_xz_native(&origin, standoff_vec, ang, slide_target);
        slide_target.y = nm::view::WrestlerView(w).body_y();
        native::awa_set_slide_vector_vec(P<void>(w), native::math_read_vec3(w + 0x120u), slide_target, (s32)nm::view::WrestlerView(w).turn_steps());
        nm::view::WrestlerView(w).x() = nm::view::WrestlerView(w).body_x();
        nm::view::WrestlerView(w).z() = nm::view::WrestlerView(w).body_z();
    }
    s32 ad = native::math_angle_difference(nm::view::WrestlerView(w).wanted_facing(), nm::view::WrestlerView(w).facing());
    nm::view::WrestlerView(w).slide_turn() = caa_div(ad, (s32)nm::view::WrestlerView(w).turn_steps());
    native::ama_start_animation((s32)w, file, 2);
    nm::view::WrestlerView(w).slide_steps() = 0;
}

// func_80129B2C (draw_move_list_scroll_bar)
// Draws the scroll bar of a move list for the three list kinds, with its faded background.
void caa_draw_move_list_scroll_bar(P<s32> display_list, P<void> menu_row, s32 arg2) {
    u32 row = menu_row.a;
    u32 style = static_cast<u32>(P<void>(nm::view::MenuRowView(row).style()).a);
    u32 g = *P<u32>(display_list.a);
    u32 pts = nm::view::WidgetStyleView(style).points();
    s32 bar_x0 = (s32)nm::view::RowStylePointView(pts)[16].x();
    s32 y16 = (s32)nm::view::RowStylePointView(pts)[16].y();
    s32 bar_y0 = y16;
    s32 bar_x1 = (s32)nm::view::RowStylePointView(pts)[19].x();
    s32 bar_y1 = y16 + arg2;
    u32 dl = g + 0x20u;

    nm::view::GfxView(g)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(g)[1].w1() = 0x112CFE7F;
    nm::view::GfxView(g)[2].w0() = (s32)0xE3001001u;
    nm::view::GfxView(g)[2].w1() = 0x8000;
    s32 alpha = (s32)nm::view::MenuRowView(row).alpha();
    native::ui_write_grey_prim_colour((s32)(g + 0x18), 0, alpha);

    s32 kind = (s32)(nm::view::MenuRowView(row).label() & 0xFF00U);
    // Position and length by list kind.
    if (kind == 0x5A00 || kind == 0x5900 || kind == 0x5B00) {
        s32 shown = 6;
        if (kind == 0x5900) {
            bar_x0 -= 0x1C;
            bar_x1 -= 0x1C;
            shown = 8;
        } else if (kind == 0x5B00) {
            shown = 9;
        }
        s32 first = (s32)nm::view::MenuRowView(row).list_top();
        s32 lcnt = (s32)nm::view::MenuRowView(row).list_count();
        native::rom_draw_scroll_bar_dl(dl, first, shown, lcnt, bar_x0, bar_x1, bar_y0, bar_y1);
    }
    *P<u32>(display_list.a) = dl;
}

// func_80001B10 (shade_bone_tree)
// Recomputes per-vertex shading for a bone and its whole subtree: lights each draw object's
// vertices by the angle between the vertex direction and the light, clamped to 0..255,
// then recurses into children and continues along siblings.
void caa_shade_bone_tree(s32 bone) {
    if (bone == 0) {
        return;
    }
    f32 light_x = 0.0f, light_y = 0.0f, light_z = 0.0f;
    f32 origin_x = 0.0f, origin_y = 0.0f, origin_z = 0.0f;
    f32 norm_x = 0.0f, norm_y = 0.0f, norm_z = 0.0f;

    u32 b = (u32)bone;
    do {
        u32 dobj = static_cast<u32>(static_cast<P<void>>(nm::view::BoneView(b).draw_object()).a);
        // Shaded parts only: light direction for this object.
        if (dobj != 0 && nm::view::BoneView(b).part_flag_6() != 0) {
            native::math_mtx_transform_point_out(P<void>(b + 0x5Cu), nm::view::DrawObjectView(dobj).centre_x(), nm::view::DrawObjectView(dobj).centre_y(), nm::view::DrawObjectView(dobj).centre_z(), light_x, light_y, light_z);
            light_x = nm::point_light_x() - light_x;
            light_y = nm::point_light_y() - light_y;
            light_z = nm::point_light_z() - light_z;
            native::math_gu_normalize_native(light_x, light_y, light_z);
            do {
                native::math_mtx_transform_point_out(P<void>(nm::view::DrawObjectView(dobj).word_4() + 0x5C), 0.0f, 0.0f, 0.0f, origin_x, origin_y, origin_z);
                u32 vcount = (u32)(s32)nm::view::DrawObjectView(dobj).point_count();
                u32 vptr = static_cast<u32>(nm::view::DrawObjectView(dobj).mesh());
                if (vcount != 0) {
                    u32 vtx = vptr + 0xF;
                    // Per-vertex brightness.
                    for (u32 i = 0; i < (u32)(s32)nm::view::DrawObjectView(dobj).point_count(); ++i) {
                        native::math_mtx_transform_point_out(P<void>(nm::view::DrawObjectView(dobj).word_4() + 0x5C), (f32)*P<s8>(vtx - 3), (f32)*P<s8>(vtx - 2), (f32)*P<s8>(vtx - 1), norm_x, norm_y, norm_z);
                        norm_x -= origin_x;
                        norm_y -= origin_y;
                        norm_z -= origin_z;
                        native::math_gu_normalize_native(norm_x, norm_y, norm_z);
                        f32 dot = (light_x * norm_x)
                                + (light_y * norm_y)
                                + (light_z * norm_z);
                        f32 shade = nm::point_light_base();
                        if (dot > 0.0f) {
                            shade += nm::point_light_strength() * dot;
                            if (nm::f64_255() < (f64)shade) {
                                shade = 255.0f;
                            }
                        }
                        if (shade >= 2.1474836e9f) {
                            *P<s8>(vtx) = (s8)(LIFT_TRUNC_W_S(shade - 2.1474836e9f) | (s32)0x80000000u);
                        } else {
                            *P<s8>(vtx) = (s8)LIFT_TRUNC_W_S(shade);
                        }
                        vtx += 0x10;
                    }
                }
                dobj = nm::view::DrawObjectView(dobj).next_u();
            } while (dobj != 0);
        }
        s32 child = static_cast<s32>(static_cast<P<void>>(nm::view::BoneView(b).child()).a);
        // Children, then siblings.
        if (child != 0) {
            native::caa_shade_bone_tree(child);
        }
        b = static_cast<u32>(static_cast<P<void>>(nm::view::BoneView(b).next()).a);
    } while (b != 0);
}

// func_8002A688 (n_al_syn_new)
// Creates the game's N-audio synthesizer from a config: main bus, sources, optional
// effect (custom reverb path), the physical voices and the parameter-update free list.
void caa_n_al_syn_new_host(const nm::ALSynConfigHost& cfg) {
    u32 synth = nm::ref<u32>(nm::addr::n_synth);
    s32 heap = cfg.heap;
    nm::view::NSynthView(synth).player_list() = 0;
    nm::view::NSynthView(synth).next_call_time() = 0;
    nm::view::NSynthView(synth).current_time() = 0;
    nm::view::NSynthView(synth).voice_count() = cfg.max_pvoices;
    nm::view::NSynthView(synth).max_out_samples() = 0xB8;
    nm::view::NSynthView(synth).output_rate() = cfg.output_rate;
    nm::view::NSynthView(synth).first_frame() = 1;
    nm::view::NSynthView(synth).output_buffer() = 0;
    nm::view::NSynthView(synth).dma_new() = cfg.dma_proc;

    s32 mbus = native::mem_al_heap_alloc(heap, 1, 0x44);
    u32 s6 = nm::ref<u32>(nm::addr::n_synth);
    nm::view::NSynthView(s6).main_bus() = mbus;
    *P<s32>((u32)mbus + 0x14) = 0;
    nm::view::NAuxBusView(nm::view::NSynthView(s6).main_bus()).max_sources() = cfg.max_pvoices;

    s32 srcs = native::mem_al_heap_alloc(heap, cfg.max_pvoices, 4);
    nm::view::NAuxBusView(nm::view::NSynthView(nm::n_synth()).main_bus()).sources() = srcs;

    s32 rec30 = native::mem_al_heap_alloc(heap, 1, 0x14);
    nm::view::NSynthView(nm::n_synth()).record_30() = rec30;
    // With or without an effect on the bus.
    if (cfg.fx_type != 0) {
        u32 main_bus = static_cast<u32>(nm::view::NSynthView(nm::n_synth()).main_bus());
        P<s32> fx_slot(main_bus + 0x24u);
        s32 block = native::mem_al_heap_alloc(heap, 1, 0x2C);
        *fx_slot = block;
        *P<s32>(static_cast<u32>(block) + 0x28u) = static_cast<s32>(nm::addr::fn_al_fx_param);
        s32 n1 = native::eng_largest_first_value();
        nm::reverb_sections_buffer() = native::mem_al_heap_alloc(heap, n1, 0x28);
        s32 n2 = native::eng_largest_second_value();
        nm::reverb_delay_line_buffer() = native::mem_al_heap_alloc(heap, n2, 2);
        nm::reverb_resampler() = native::mem_al_heap_alloc(heap, 1, 0x34);
        nm::reverb_resampler_state() = native::mem_al_heap_alloc(heap, 1, 0x20);
        nm::reverb_low_pass() = native::mem_al_heap_alloc(heap, 1, 0x30);
        nm::reverb_low_pass_state() = native::mem_al_heap_alloc(heap, 1, 8);
        native::gea_load_reverb_params(P<void>(cfg.fx_params));
        u32 s = nm::ref<u32>(nm::addr::n_synth);
        s32 fx = *P<s32>(static_cast<u32>(nm::view::NSynthView(s).main_bus()) + 0x24u);
        *P<s32>(static_cast<u32>(nm::view::NSynthView(s).main_bus()) + 0x20u) = fx;
        *P<s32>(static_cast<u32>(nm::view::NSynthView(s).record_30()) + 4u) = (s32)nm::addr::fn_n_al_syn_pull_param;
    } else {
        *P<s32>((u32)rec30 + 4) = (s32)nm::addr::fn_n_al_syn_set_param;
    }

    u32 s3 = nm::ref<u32>(nm::addr::n_synth);
    nm::view::NSynthView(s3).free_voices() = 0;
    nm::view::NSynthView(s3).free_voices_prev() = 0;
    nm::view::NSynthView(s3).waiting_voices() = 0;
    nm::view::NSynthView(s3).waiting_voices_prev() = 0;
    nm::view::NSynthView(s3).used_voices() = 0;
    nm::view::NSynthView(s3).used_voices_prev() = 0;

    s32 voices = native::mem_al_heap_alloc(heap, cfg.max_pvoices, 0x8C);
    // Create and link each physical voice.
    for (s32 i = 0; i < cfg.max_pvoices; ++i) {
        s32 v = voices + i * 0x8C;
        native::core_al_link(v, P<P<void>>((s32)(nm::ref<u32>(nm::addr::n_synth) + 4)));
        u32 s4 = nm::ref<u32>(nm::addr::n_synth);
        *P<s32>((u32)v + 8) = 0;
        native::ama_n_al_pvoice_new(v, nm::view::NSynthView(s4).dma_new(), heap);
        u32 bus = static_cast<u32>(nm::view::NSynthView(nm::n_synth()).main_bus());
        s32 sc = nm::view::NSynthView(bus).waiting_voices();
        u32 slist = static_cast<u32>(nm::view::NSynthView(bus).current_time());
        nm::view::NSynthView(bus).waiting_voices() = sc + 1;
        *P<s32>(slist + (u32)(sc * 4)) = v;
    }

    s32 params = native::mem_al_heap_alloc(heap, cfg.max_updates, 0x1C);
    u32 s2 = nm::ref<u32>(nm::addr::n_synth);
    nm::view::NSynthView(s2).free_params() = 0;
    // Free list of update records.
    for (s32 j = 0; j < cfg.max_updates; ++j) {
        s32 p = params + j * 0x1C;
        *P<s32>((u32)p) = nm::view::NSynthView(s2).free_params();
        nm::view::NSynthView(s2).free_params() = p;
    }
    *P<s32>(nm::ref<u32>(nm::addr::n_synth) + 0x28) = heap;
}

void caa_n_al_syn_new(P<void> config) {
    u32 cfg_addr = config.a;
    nm::ALSynConfigHost cfg{};
    cfg.max_vvoices = nm::view::ALSynConfigView(cfg_addr).max_vvoices();
    cfg.max_pvoices = nm::view::ALSynConfigView(cfg_addr).max_pvoices();
    cfg.max_updates = nm::view::ALSynConfigView(cfg_addr).max_updates();
    cfg.max_fx_buses = nm::view::ALSynConfigView(cfg_addr).max_fx_buses();
    cfg.dma_proc = nm::view::ALSynConfigView(cfg_addr).dma_proc();
    cfg.heap = nm::view::ALSynConfigView(cfg_addr).heap();
    cfg.output_rate = nm::view::ALSynConfigView(cfg_addr).output_rate();
    cfg.fx_type = nm::view::ALSynConfigView(cfg_addr).fx_type();
    cfg.fx_params = static_cast<u32>(P<void>(nm::view::ALSynConfigView(cfg_addr).fx_params()).a);
    caa_n_al_syn_new_host(cfg);
}

// func_8002E270 (n_al_syn_new_stock)
// Same construction as caa_n_al_syn_new but using the stock effect allocator.
void caa_n_al_syn_new_stock(P<void> config) {
    u32 cfg = config.a;
    u32 synth = nm::ref<u32>(nm::addr::n_synth);
    s32 heap = nm::view::ALSynConfigView(cfg).heap();
    nm::view::NSynthView(synth).player_list() = 0;
    nm::view::NSynthView(synth).next_call_time() = 0;
    nm::view::NSynthView(synth).current_time() = 0;
    nm::view::NSynthView(synth).voice_count() = nm::view::ALSynConfigView(cfg).max_pvoices();
    nm::view::NSynthView(synth).max_out_samples() = 0xB8;
    nm::view::NSynthView(synth).output_rate() = nm::view::ALSynConfigView(cfg).output_rate();
    nm::view::NSynthView(synth).first_frame() = 1;
    nm::view::NSynthView(synth).output_buffer() = 0;
    nm::view::NSynthView(synth).dma_new() = nm::view::ALSynConfigView(cfg).dma_proc();

    s32 mbus = native::mem_al_heap_alloc(heap, 1, 0x44);
    u32 s6 = nm::ref<u32>(nm::addr::n_synth);
    nm::view::NSynthView(s6).main_bus() = mbus;
    *P<s32>((u32)mbus + 0x14) = 0;
    nm::view::NAuxBusView(nm::view::NSynthView(s6).main_bus()).max_sources() = nm::view::ALSynConfigView(cfg).max_pvoices();

    s32 srcs = native::mem_al_heap_alloc(heap, nm::view::ALSynConfigView(cfg).max_pvoices(), 4);
    nm::view::NAuxBusView(nm::view::NSynthView(nm::n_synth()).main_bus()).sources() = srcs;

    s32 rec30 = native::mem_al_heap_alloc(heap, 1, 0x14);
    nm::view::NSynthView(nm::n_synth()).record_30() = rec30;
    // With or without an effect on the bus.
    if (nm::view::ALSynConfigView(cfg).fx_type() != 0) {
        s32 fx = native::misc_n_al_syn_alloc_fx_stock(0, (s32)cfg, heap);
        u32 s = nm::ref<u32>(nm::addr::n_synth);
        *P<s32>(static_cast<u32>(nm::view::NSynthView(s).main_bus()) + 0x20) = fx;
        *P<s32>(static_cast<u32>(nm::view::NSynthView(s).record_30()) + 4) = (s32)nm::addr::fn_n_al_syn_pull_param;
    } else {
        *P<s32>((u32)rec30 + 4) = (s32)nm::addr::fn_n_al_syn_set_param;
    }

    u32 s3 = nm::ref<u32>(nm::addr::n_synth);
    nm::view::NSynthView(s3).free_voices() = 0;
    nm::view::NSynthView(s3).free_voices_prev() = 0;
    nm::view::NSynthView(s3).waiting_voices() = 0;
    nm::view::NSynthView(s3).waiting_voices_prev() = 0;
    nm::view::NSynthView(s3).used_voices() = 0;
    nm::view::NSynthView(s3).used_voices_prev() = 0;

    s32 voices = native::mem_al_heap_alloc(heap, nm::view::ALSynConfigView(cfg).max_pvoices(), 0x8C);
    // Create and link each physical voice.
    for (s32 i = 0; i < nm::view::ALSynConfigView(cfg).max_pvoices(); ++i) {
        s32 v = voices + i * 0x8C;
        native::core_al_link(v, P<P<void>>((s32)(nm::ref<u32>(nm::addr::n_synth) + 4)));
        u32 s4 = nm::ref<u32>(nm::addr::n_synth);
        *P<s32>((u32)v + 8) = 0;
        native::ama_n_al_pvoice_new(v, nm::view::NSynthView(s4).dma_new(), heap);
        u32 bus = static_cast<u32>(nm::view::NSynthView(nm::n_synth()).main_bus());
        s32 sc = nm::view::NSynthView(bus).waiting_voices();
        u32 slist = static_cast<u32>(nm::view::NSynthView(bus).current_time());
        nm::view::NSynthView(bus).waiting_voices() = sc + 1;
        *P<s32>(slist + (u32)(sc * 4)) = v;
    }

    s32 params = native::mem_al_heap_alloc(heap, nm::view::ALSynConfigView(cfg).max_updates(), 0x1C);
    u32 s2 = nm::ref<u32>(nm::addr::n_synth);
    nm::view::NSynthView(s2).free_params() = 0;
    // Free list of update records.
    for (s32 j = 0; j < nm::view::ALSynConfigView(cfg).max_updates(); ++j) {
        s32 p = params + j * 0x1C;
        *P<s32>((u32)p) = nm::view::NSynthView(s2).free_params();
        nm::view::NSynthView(s2).free_params() = p;
    }
    *P<s32>(nm::ref<u32>(nm::addr::n_synth) + 0x28) = heap;
}

// func_800326EC (envmixer_rate)
// Computes the per-sample volume ramp rate for the envelope mixer: the `count`-th root of
// target/volume as a fixed-point whole part (returned) and fraction (via rate_fraction).
s32 caa_envmixer_rate(f64 volume, f64 target, s32 count, P<s16> rate_fraction) {
    f64 from = volume;
    f64 to = target;
    f64 one = nm::envmixer_rate_one();
    // No ramp: unity or zero.
    if (count == 0) {
        if (from <= to) {
            *P<s16>(rate_fraction.a) = (s16)0xFFFF;
            return 0x7FFF;
        }
        *P<s16>(rate_fraction.a) = 0;
        return 0;
    }
    if (to < one) to = one;
    if (from <= 0.0) from = one;

    f64 ratio = to / from;
    s32 power = LIFT_TRUNC_W_D((one / (f64)count) * nm::f64_1073741824());
    s32 exponent = 0;
    // Root by repeated square roots, then raise to the needed power.
    if (ratio != 0.0) {
        f64 mag = (ratio > 0.0) ? ratio : -ratio;
        f64 d1 = nm::f64_1_16();
        if (d1 <= mag) {
            f64 d05 = nm::f64_0p5_8();
            do {
                mag *= d05;
                exponent += 1;
            } while (d1 <= mag);
        }
        f64 d05b = nm::f64_0p5_9();
        if (mag < d05b) {
            do {
                mag *= 2.0;
                exponent -= 1;
            } while (mag < d05b);
        }
        ratio = (ratio > 0.0) ? mag : -mag;
    }
    f64 d16 = nm::f64_16();
    f64 rate = nm::f64_1_17();
    s32 tbl_idx = LIFT_TRUNC_W_D(ratio * d16);
    f64 log_val = *P<f64>(nm::addr::envmixer_rate_table + (u32)(tbl_idx * 8 - 0x40));
    f64 step = (((log_val + (f64)exponent) * nm::f64_0p6931471805599453()) / nm::f64_1073741824_2()) + rate;
    while (power != 0) {
        if (power & 1) {
            rate *= step;
        }
        power = power >> 1;
        step *= step;
    }
    f64 r2 = rate * rate;
    f64 r4 = r2 * r2;
    f64 r8 = r4 * r4;
    s32 whole = (s32)(s16)LIFT_TRUNC_W_D(r8);
    *P<s16>(rate_fraction.a) = (s16)LIFT_TRUNC_W_D((r8 - (f64)(f32)whole) * nm::f64_65535_2());
    return whole;
}

// func_80033C20 (al_syn_new)
// Creates the standard audio library synthesizer: output filter, aux and main buses,
// optional effect, per-voice load / resample / envelope chains, and the update free list.
void caa_al_syn_new(P<void> synth, P<void> config) {
    u32 syn = synth.a;
    u32 cfg = config.a;
    s32 heap = nm::view::ALSynConfigView(cfg).heap();
    nm::view::ALSynthView(syn).clients() = P<void>(0);    nm::view::ALSynthView(syn).current_samples() = 0;
    nm::view::ALSynthView(syn).param_samples() = 0;
    nm::view::ALSynthView(syn).voice_count() = nm::view::ALSynConfigView(cfg).max_pvoices();
    nm::view::ALSynthView(syn).max_out_samples() = 0xA0;
    nm::view::ALSynthView(syn).output_rate() = nm::view::ALSynConfigView(cfg).output_rate();
    nm::view::ALSynthView(syn).dma_new() = nm::view::ALSynConfigView(cfg).dma_proc();

    s32 out_filt = native::mem_al_heap_alloc(heap, 1, 0x1C);
    native::misc_al_save_new(out_filt);
    nm::view::ALSynthView(syn).output_filter() = out_filt;

    s32 aux = native::mem_al_heap_alloc(heap, 1, 0x4C);
    nm::view::ALSynthView(syn).aux_buses() = aux;
    nm::view::ALSynthView(syn).aux_bus_count() = 1;
    s32 aux_srcs = native::mem_al_heap_alloc(heap, nm::view::ALSynConfigView(cfg).max_pvoices(), 4);
    native::core_al_aux_bus_new(nm::view::ALSynthView(syn).aux_buses(), aux_srcs, nm::view::ALSynConfigView(cfg).max_pvoices());

    s32 mbus = native::mem_al_heap_alloc(heap, 1, 0x20);
    nm::view::ALSynthView(syn).main_bus() = mbus;
    s32 mbus_srcs = native::mem_al_heap_alloc(heap, nm::view::ALSynConfigView(cfg).max_pvoices(), 4);
    native::core_al_main_bus_new(nm::view::ALSynthView(syn).main_bus(), mbus_srcs, nm::view::ALSynConfigView(cfg).max_pvoices());

    // Effect bus or direct connection.
    if (nm::view::ALSynConfigView(cfg).fx_type() != 0) {
        native::eng_al_syn_alloc_fx((s32)syn, 0, (s32)cfg, heap);
    } else {
        native::core_al_main_bus_param(P<void>(nm::view::ALSynthView(syn).main_bus()), 2, nm::view::ALSynthView(syn).aux_buses());
    }

    nm::view::ALSynthView(syn).free_voices() = 0;
    nm::view::ALSynthView(syn).free_voices_prev() = 0;
    nm::view::ALSynthView(syn).lame_voices() = 0;
    nm::view::ALSynthView(syn).lame_voices_prev() = 0;
    nm::view::ALSynthView(syn).used_voices() = 0;
    nm::view::ALSynthView(syn).used_voices_prev() = 0;

    s32 voices = native::mem_al_heap_alloc(heap, nm::view::ALSynConfigView(cfg).max_pvoices(), 0xDC);
    // Build each voice's filter chain.
    for (s32 i = 0; i < nm::view::ALSynConfigView(cfg).max_pvoices(); ++i) {
        s32 v = voices + i * 0xDC;
        native::core_al_link(v, P<P<void>>((s32)(syn + 4)));
        *P<s32>((u32)v + 8) = 0;
        s32 load = v + 0x10;
        native::pmc_al_load_new(load, nm::view::ALSynthView(syn).dma_new(), heap);
        native::gcf_al_load_param(load, 1, 0);
        s32 resamp = v + 0x58;
        native::eng_al_resample_new(resamp, heap);
        native::glc_al_resample_param(resamp, 1, load);
        s32 env = v + 0x8C;
        native::awa_al_envmixer_new(env, heap);
        native::glc_al_envmixer_param(env, 1, resamp);
        native::core_al_aux_bus_param(P<void>(nm::view::ALSynthView(syn).aux_buses()), 2, env);
        *P<s32>((u32)v + 0xC) = env;
    }
    native::misc_al_save_param(out_filt, 1, nm::view::ALSynthView(syn).main_bus());
    s32 params = native::mem_al_heap_alloc(heap, nm::view::ALSynConfigView(cfg).max_updates(), 0x1C);
    nm::view::ALSynthView(syn).free_params() = 0;
    // Free list of update records.
    for (s32 j = 0; j < nm::view::ALSynConfigView(cfg).max_updates(); ++j) {
        s32 p = params + j * 0x1C;
        *P<s32>((u32)p) = nm::view::ALSynthView(syn).free_params();
        nm::view::ALSynthView(syn).free_params() = p;
    }
    nm::view::ALSynthView(syn).heap() = heap;
}

// func_800EC9EC (build_story_chart)
// Builds the story chart: for each chapter row counts its nodes, tracks the widest row, and
// assigns a link number to every distinct branch target so connecting lines can be drawn;
// then centres the chart on the current node.
void caa_build_story_chart(void) {
    s32 champ = (s32)nm::story_championship();
    nm::story_chart_rows() = 0;
    nm::story_chart_widest() = 0;
    u32 row_start = nm::addr::story_chapter_starts + (u32)(champ * 0x1C);
    native::mem_zero_bytes((s32)nm::addr::story_chart_branch_links, 0x100);

    u32 link_no = 0;
    u32 rls = nm::addr::story_chart_row_link_starts;
    u32 rnodes = nm::addr::story_chart_row_nodes;
    u32 blink = nm::addr::story_chart_branch_links;
    do {
        *P<u8>(rls) = (u8)link_no;
        u32 s0 = (u32)nm::view::U16PairView(row_start).first();
        u32 s2 = (u32)nm::view::U16PairView(row_start).second();
        u32 diff = s2 - s0;
        if (s0 == s2) {
            *P<u8>(rnodes) = 0;
        } else {
            *P<u8>(rnodes) = (u8)diff;
            if ((u32)nm::story_chart_widest() < (diff & 0xFFU)) {
                nm::story_chart_widest() = (u8)diff;
            }
            // Walk the row's nodes and register each new branch target.
            for (u32 node = nm::view::U16PairView(row_start).first(); (s32)node < (s32)nm::view::U16PairView(row_start).second(); ++node) {
                u32 bidx = (u32)*P<u16>(nm::addr::story_node_branch_index + node * 0x12);
                u32 dst = nm::addr::story_chart_branch_links + link_no;
                u32 br = nm::addr::story_branches + bidx * 8;
                u8 b0;
                do {
                    u16 bh4 = nm::view::StoryBranchView(br).next_node();
                    if (bh4 != 0 && bh4 != 0xFFFFU) {
                        u32 base0 = (u32)nm::view::U16PairView(row_start).first();
                        u32 base2 = (u32)nm::view::U16PairView(row_start).second();
                        s32 code = (s32)(((node - base0) * 0x10U) | ((u32)bh4 - base2));
                        u32 k = (u32)*P<u8>(rls);
                        while ((s32)k < (s32)link_no) {
                            if ((s32)*P<u8>(nm::addr::story_chart_branch_links + k) == code) {
                                break;
                            }
                            ++k;
                        }
                        if (k == link_no) {
                            *P<s8>(dst) = (s8)code;
                            dst += 1;
                            blink += 1;
                            link_no += 1;
                        }
                    }
                    b0 = *P<u8>(br);
                    br += 8;
                } while (b0 != 0);
            }
            nm::story_chart_rows() = (u8)(nm::story_chart_rows() + 1);
        }
        *P<s8>(blink) = (s8)0xFF;
        blink += 1;
        link_no += 1;
        rls += 1;
        row_start += 2;
        rnodes += 1;
    } while ((s32)rls < (s32)nm::addr::story_chart_row_link_starts_end);

    native::brc_centre_story_chart_on_node();
    u16 tx = nm::ref<u16>(nm::addr::chart_scroll_target_x);
    u16 ty = nm::ref<u16>(nm::addr::chart_scroll_target_y);
    nm::ref<s16>(nm::addr::story_chart_scroll_step) = 0;
    nm::ref<s16>(nm::addr::story_chart_scroll_step_2) = 0;
    nm::ref<u16>(nm::addr::chart_scroll_x) = tx;
    nm::ref<u16>(nm::addr::chart_scroll_y) = ty;
}

// func_801044B8 (ai_plan_44_run_away)
// Plan 44: run away from the target. Step 0 picks a direction away (adjusted near the ring
// edge) and a duration; step 1 keeps running and switches to plan 0x77 when it ends.
void caa_ai_plan_44_run_away(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep != 0) {
        if (pstep != 1) {
            return;
        }
        s32 sit = nm::view::AiRecordView(rec).own_situation();
        if (sit != 2) {
            native::ai_set_plan(static_cast<s32>((sit == 4) ? 0x77 : 0));
            return;
        }
        s32 nsc = nm::view::AiRecordView(rec).step_counter() - 1;
        nm::view::AiRecordView(rec).step_counter() = nsc;
        if (nsc < 0) {
            nm::view::AiRecordView(rec).buttons_pressed() = 0xF00;
            native::ai_set_plan(0x77);
        }
        return;
    }
    // Step 0: direction away from the target.
    s32 dir = native::sh_direction_to((s32)nm::addr::ai_target_x, (s32)nm::addr::ai_own_x);
    f32 ox = nm::ai_own_x();
    f32 oz = nm::ai_own_z();
    f32 len = native::math_length_xz(ox, oz);
    s32 d2 = dir * 2;
    if (nm::f64_100_9() < (f64)len) {
        f32 ox2 = nm::ai_own_x();
        f32 oz2 = nm::ai_own_z();
        s32 ang = native::math_angle_of_vector(ox2, oz2);
        s32 oct = native::math_angle_octant(ang);
        s32 a = *P<s32>(nm::addr::whip_side_angles + (u32)(oct * 4));
        u32 d4 = (u32)(dir * 4);
        s32 b = *P<s32>(nm::addr::whip_side_angles + d4);
        s32 mag = (native::math_iabs(native::math_angle_difference(a, b)) < 0x300) ? 1 : 0;
        if (mag != 0) {
            s32 lost = (native::core_chance_in_1000(0x1F4) == 0) ? 1 : 0;
            d2 = ((dir + (((-lost) & ~1) | 2)) & 7) * 2;
        }
    }
    s32 held = (s32)*P<u16>(nm::addr::direction_stick_bits + (u32)d2) | 4;
    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (s16)held;
    s32 rnd = native::math_random_0_to_999();
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 nsc = (rnd & 7) + 8;
    nm::view::AiRecordView(rec2).step_counter() = nsc;
    nm::view::AiRecordView(rec2).plan_step() = nm::view::AiRecordView(rec2).plan_step() + 1;
}

// func_8011A428 (step_intro_timeline)
// Advances the intro sequence by one frame: runs its script, steps fades in and out around
// each entry according to the entry's fade type, moves to the next entry (or ends the
// intro) at the entry's end time, and advances the clock.
void caa_step_intro_timeline(void) {
    native::gce_play_intro_script();
    s32 flvl = nm::intro_fade_level();
    // Step an active fade toward zero.
    if (flvl != 0) {
        if (flvl < 0) {
            s32 nv = flvl + nm::intro_fade_rate();
            nm::intro_fade_level() = (nv > 0) ? 0 : nv;
        } else {
            s32 nv = flvl - nm::intro_fade_rate();
            nm::intro_fade_level() = (nv < 0) ? 0 : nv;
        }
        if (nm::intro_fade_level() == 0 && nm::front_end_mode() == 0) {
            nm::screen_fade() = 0;
        }
    }
    u32 entry = static_cast<u32>(nm::intro_entry_now());
    // Start a fade when the entry's fade window is reached.
    if (nm::view::IntroPicSpecView(entry).pal_id() != 0) {
        u16 ef = nm::view::IntroPicSpecView(entry).pic_id();
        s32 lo = (s32)(ef & 0xFU);
        if (lo == 0xA) {
            nm::intro_fade_level() = 0xFF;
            nm::intro_fade_rate() = 0x20;
        } else {
            s32 ff = 0;
            switch (lo) {
            case 7: case 8: ff = 4; break;
            case 1: case 2: ff = 8; break;
            case 3: case 4: ff = 0x20; break;
            case 5: case 6: ff = 0x40; break;
            default: ff = 0; break;
            }
            if (ff != 0) {
                s32 itime = nm::intro_time();
                s32 start_fade = nm::intro_entry_end() - ff;
                if (start_fade < itime) {
                    s32 lvl = caa_div((itime - start_fade) << 8, ff);
                    nm::intro_fade_rate() = caa_div(0x100, ff);
                    u16 ef2 = nm::view::IntroEntryView(nm::intro_entry_now()).flags();
                    nm::intro_fade_level() = (ef2 & 1U) ? -lvl : lvl;
                }
            }
        }
        // Entry finished: next entry or end of the intro.
        if (nm::intro_time() >= nm::intro_entry_end()) {
            if (nm::view::IntroEntryView(nm::intro_entry_now()).flags() & 0x40U) {
                nm::front_end_mode() = -1;
            } else {
                nm::intro_entry_index() = nm::intro_entry_index() + 1;
            }
        }
        if (nm::intro_time() + nm::front_end_frame_ticks() >= nm::intro_entry_end()) {
            nm::intro_next_entry() = nm::intro_entry_index() + 1;
        }
    }
    // Screen fade follows the intro fade level.
    if (nm::front_end_mode() == 0) {
        s32 fl2 = nm::intro_fade_level();
        if (fl2 != 0) {
            nm::screen_fade() = fl2;
        } else {
            native::chs_step_fade_toward(0, (s32)nm::intro_fade_step());
        }
    }
    nm::intro_time() = nm::intro_time() + nm::front_end_frame_ticks();
    nm::intro_entry_frames() = nm::intro_entry_frames() + 1;
}

// func_801232A4 (draw_screen_39_slot_row)
// Draws the four coloured quads behind a slot row on screen 39, with colour and alpha taken
// from the row's flags and age.
void caa_draw_screen_39_slot_row(P<s32> display_list, P<void> row, s32 slot) {
    u32 dl = *P<u32>(display_list.a);
    u32 slot_off = (u32)(slot * 8);
    u32 srec = nm::addr::screen_39_slots + slot_off;
    s32 age = (s32)*P<s8>(srec);
    u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(row.a).style()).points()).a);
    if (age > 0) {
        s32 half_age = (age + (s32)((u32)(age << 24) >> 31)) >> 1;
        // One quad per quarter of the row.
        for (s32 i = 0; i < 4; ++i) {
            s32 x0, y0, x1, y1;
            s32 span = (s32)*P<s8>(srec + (u32)i + 2);
            u16 fl = nm::view::Screen39SlotView(srec).w6_u();
            if (i & 1) {
                if (i & 2) {
                    s32 px = (s32)nm::view::VertexView(pts).x();
                    x0 = px - 1;
                    x1 = px;
                } else {
                    x0 = (s32)nm::view::VertexView(pts).s();
                    x1 = x0 + 1;
                }
                y0 = 0;
                if (fl & 0x800U) {
                    y1 = ((span * 3) / 10) * age;
                } else {
                    y1 = 0;
                    if (fl & 0x400U) {
                        y0 = -(((span * 3) / 10) * age);
                    } else {
                        s32 d = ((span * 3) / 10) * half_age;
                        y0 = -d;
                        y1 = d;
                    }
                }
            } else {
                if (i & 2) {
                    y0 = (s32)nm::view::VertexView(pts).t();
                    y1 = y0 + 1;
                } else {
                    s32 py = (s32)nm::view::VertexView(pts).y();
                    y0 = py - 1;
                    y1 = py;
                }
                x0 = 0;
                if (fl & 0x200U) {
                    x1 = ((span * 7) / 10) * age;
                } else {
                    x1 = 0;
                    if (fl & 0x100U) {
                        x0 = -(((span * 7) / 10) * age);
                    } else {
                        s32 d = ((span * 7) / 10) * half_age;
                        x0 = -d;
                        x1 = d;
                    }
                }
            }
            s32 alpha = 0xFF - (((s32)*P<s8>(srec) - 1) * 0x10);
            if (alpha >= 0x100) alpha = 0xFF;
            if (alpha < 0) alpha = 0;
            native::ssd_draw_coloured_quad_dl(dl, x0, y0, x1, y1, 0x3F, 0xFF, 0x3F, alpha, 0);
        }
        *P<u8>(srec) = (u8)(*P<u8>(srec) + 1);
    }
    *P<u32>(display_list.a) = dl;
}

// func_80125D44 (start_grab_animation)
// Chooses and starts the grab animation for a wrestler: special grabs on the apron or
// against a running, armed or back-turned target, a blocked version when a wall is in
// the way, otherwise the normal front grab.
void caa_start_grab_animation(P<void> step) {
    u32 st = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    u16 ab = nm::view::WrestlerView(man).area_bits();
    u32 w;
    s32 file;
    s32 kind;
    // On the apron: snap to the rope line.
    if (ab & 2U) {
        nm::view::WrestlerView(man).grab_flags() = nm::view::WrestlerView(man).grab_flags() | 0x20;
        u32 m2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        native::phys_snap_to_rope_line((s32)m2, (s32)(m2 + 0xFC));
        w = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        kind = 2;
        file = (nm::view::WrestlerView(w).grab_flags() & 4) ? 0x2E7F : 0x2E7E;
    } else {
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
        // Target-dependent grabs.
        if ((nm::view::WrestlerView(tgt).flags_80() & 0x20U) && (ab & nm::view::WrestlerView(tgt).area_bits() & 0x3C5U)) {
            if (nm::view::WrestlerView(tgt).run_flags() & 0x220U) {
                nm::view::WrestlerView(man).grab_flags() = nm::view::WrestlerView(man).grab_flags() | 8;
                u32 m3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                s32 gf = nm::view::WrestlerView(m3).grab_flags();
                if (gf & 0x400000) {
                    native::gameplay_wrestler_set_move((s32)m3, (s32)nm::view::WrestlerView(m3).slot(), 0x5E);
                    file = nm_arg<s32>(native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0));
                } else {
                    s32 entry;
                    if (gf & 4) {
                        entry = (nm::view::WrestlerView(nm::view::StepContextView(st).target_record()).run_flags() & 0x40U) ? 0x5C : 0x58;
                    } else {
                        entry = (nm::view::WrestlerView(nm::view::StepContextView(st).target_record()).run_flags() & 0x40U) ? 0x5A : 0x56;
                    }
                    u32 m4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                    native::gameplay_wrestler_set_move((s32)m4, (s32)nm::view::WrestlerView(m4).slot(), entry);
                    file = nm_arg<s32>(native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0));
                }
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), file, 3);
                return;
            }
            if (!(nm::view::WrestlerView(tgt).held_flags() & 1U)) {
                s32 mag = native::math_iabs(native::math_angle_difference(nm::view::WrestlerView(man).facing(), nm::view::WrestlerView(tgt).facing()));
                if (mag >= 0x71D) {
                    u32 m5 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                    nm::view::WrestlerView(m5).grab_flags() = nm::view::WrestlerView(m5).grab_flags() | 8;
                    u32 m6 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                    s32 entry = (nm::view::WrestlerView(m6).grab_flags() & 4) ? 0x58 : 0x56;
                    native::gameplay_wrestler_set_move((s32)m6, (s32)nm::view::WrestlerView(m6).slot(), entry);
                    file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0);
                    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), file, 3);
                    return;
                }
            }
        }
        // Wall in the way?
        s32 blocked = native::qcs_grab_blocked_by_wall((s32)st);
        w = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        if (blocked != 0) {
            file = 0x2E7D;
        } else {
            s32 gf2 = nm::view::WrestlerView(w).grab_flags();
            file = ((gf2 & 1) ? 0x2E78 : 0x2E74) + ((gf2 & 4) != 0);
        }
        kind = 3;
    }
    native::ama_start_animation((s32)w, file, kind);
}

// func_80130150 (layout_bracket_page)
// Lays out the two-column bracket page: positions each side's entrant rows (with a
// variation for context 0xF), hides unused rows and resets the pairing.
void caa_layout_bracket_page(s32 keep_scroll) {
    u32 w = static_cast<u32>(nm::bracket_widgets());
    if (keep_scroll == 0) {
        nm::select_slide_offset() = 0x168;
    }
    nm::bracket_scroll_y() = 0;
    nm::view::MenuRowView(w).label() = 0x1200;
    nm::view::MenuRowView(w).choice() = 0;
    nm::view::MenuRowView(w).kind_data() = 1;
    nm::view::MenuRowView(w).x() = (f32)nm::select_slide_offset();
    nm::view::MenuRowView(w).y() = 24.0f;
    nm::view::MenuRowView(w)[17].flags() = (u16)(nm::view::MenuRowView(w)[17].flags() | 1U);
    nm::view::MenuRowView(w)[18].flags() = (u16)(nm::view::MenuRowView(w)[18].flags() | 1U);
    nm::view::MenuRowView(w)[19].flags() = (u16)(nm::view::MenuRowView(w)[19].flags() | 1U);

    s32 halves[2] = { nm::bracket_half_b(), nm::bracket_half_a() };
    s32 choice_val = nm::match_type() & 2;
    if (native::ovl_menu_context() == 0xF) {
        choice_val |= 1;
    }
    u32 row = static_cast<u32>(nm::bracket_widgets()) + 0x88;
    s32 idx = 0;
    // Each side's rows.
    for (s32 i = 0; i < 2; ++i) {
        s32 cnt = halves[i];
        s32 j = 0;
        s32 ybase = -0x20;
        while (j < cnt) {
            u16 fl = nm::view::MenuRowView(row).flags();
            u32 def = static_cast<u32>(P<void>(nm::view::MenuRowView(row).def()).a);
            u16 lbl = (u16)(idx + 0x1300 + (i << 7));
            nm::view::MenuRowView(row).label() = lbl;
            nm::view::MenuRowView(row).flags() = (u16)(fl & 0xFFF0U);
            nm::view::MenuRowView(row).y() = (f32)(ybase + ((8 - cnt) * 8));
            nm::view::MenuRowView(row).choice() = (s8)choice_val;
            nm::view::MenuRowView(row).x() = (f32)((s32)nm::select_slide_offset() + (s32)*P<s16>(def));
            if (!(choice_val & 1)) {
                nm::view::MenuRowView(row).label() = (u16)(nm::view::MenuRowView(row).label() | 0x60U);
            }
            ++idx;
            ybase += 0x10;
            ++j;
            row += 0x88;
        }
        while (j < 8) {
            nm::view::MenuRowView(row).label() = 0;
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 1U);
            ++j;
            row += 0x88;
        }
    }
    nm::bracket_entrant_a() = 0;
    nm::bracket_entrant_b() = -1;
}

// func_800E91D0 (draw_pak_notes_list)
// Draws the Controller Pak notes list: cursor, header, up to eight note rows (name, text
// and size in pages), free space and remaining notes.
void caa_draw_pak_notes_list(s32 blink) {
    s32 used = native::util_pak_notes_used();
    s32 req = nm::save_request();
    s32 top = 0;
    // Scroll position and blinking cursor.
    if (req < 0) {
        if (used >= 8) top = used - 8;
        if (blink != 0) {
            s32 x = (req == -1) ? (0x78 - blink) : (0x78 - (nm::front_end_timer() & 7));
            s32 y = (req == -1) ? 0xB8 : 0xC8;
            native::hooks_sprite_request(0xF15B, x, y, 0x30, 0x101);
        }
    } else {
        if (req >= 8) top = req - 7;
        if (blink != 0) {
            native::hooks_sprite_request(0xF15B, 0x40 - blink, ((req - top) * 0x10) + 0x38, 0x30, 0x101);
        }
    }
    native::hooks_sprite_request(static_cast<s32>(nm::pak_notes_pak() + 0xF5CA), 0xF0, 0x18, 0x30, 0xC01);
    // Empty pak message, or the rows.
    if (used == 0) {
        s32 st = nm::pak_notes_state();
        s32 tid = (st == 0 || st == 5) ? 0xF5C4 : ((st == 0x40) ? 0xF5CF : 0xF5CE);
        native::hooks_sprite_request(tid, 0x60, 0x28, 0x30, 1);
    } else {
        native::gta_show_message_page(0xD);
        s32 shown = (used >= 8) ? 8 : used;
        for (s32 k = 0; k < shown; ++k) {
            s32 row_no = k + 1;
            s32 note = top + k;
            s32 y2 = (row_no * 0x10) + 0x28;
            native::ui_request_string(note + ((row_no << 26) + 1), 0x58, y2, 0x30, 0x101);
            s32 nt = native::sh_pak_note_text(note);
            native::hooks_sprite_request(nt, 0x60, y2, 0x30, 1);
            s32 nsz = native::sh_pak_note_size(note);
            if (nsz < 0) nsz += 0xFF;
            native::ui_request_string(static_cast<s32>((nsz >> 8) + (row_no << 22)), 0x17C, y2, 0x30, 0x101);
        }
        // Free pages and notes left.
        s32 fsp = native::util_pak_free_space();
        if (fsp < 0) fsp += 0xFF;
        native::ui_request_string(fsp >> 8, 0x154, 0xB8, 0x30, 0x101);
        s32 nmax = native::util_pak_notes_max();
        s32 rem = nmax - native::util_pak_notes_used();
        if (rem != 0) {
            native::gta_show_message_page(0xE);
            native::ui_request_string(rem, 0x104, 0xB8, 0x30, 0x101);
        }
    }
    native::gta_show_message_page(0xF);
}

// func_801303B0 (layout_two_sides_page)
// Lays out the two-sides page (for example team lists): positions and layers each side's
// rows and hides the unused ones.
void caa_layout_two_sides_page(void) {
    s32 row_idx = 0;
    u32 w = static_cast<u32>(nm::bracket_widgets());
    f64 d1p5 = nm::f64_1p5_14();
    f64 d52 = nm::f64_52();
    nm::bracket_scroll_y() = 0;
    nm::select_slide_offset() = 0;
    nm::view::MenuRowView(w).label() = 0x1100;
    nm::view::MenuRowView(w).x() = 0.0f;    nm::view::MenuRowView(w).y() = 0.0f;    nm::view::MenuRowView(w)[17].flags() = (u16)(nm::view::MenuRowView(w)[17].flags() | 1U);
    nm::view::MenuRowView(w)[18].flags() = (u16)(nm::view::MenuRowView(w)[18].flags() | 1U);
    nm::view::MenuRowView(w)[19].flags() = (u16)(nm::view::MenuRowView(w)[19].flags() | 1U);

    u32 row = static_cast<u32>(nm::bracket_widgets()) + 0x88;
    s32 side_x = 0;
    // Each side's rows.
    for (s32 i = 0; i < 2; ++i) {
        s32 s1, s3;
        if (i != 0) {
            s1 = 5;
            s3 = (s32)nm::mode_number() + 5;
        } else {
            row_idx = 1;
            s1 = 0;
            s3 = (s32)nm::entrant_count();
        }
        while (s1 < s3) {
            nm::view::MenuRowView(row).help_text() = 0;
            nm::view::MenuRowView(row).word_5c() = 0x400;
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);
            native::mn_set_row_layer((s32)row, 0);
            nm::view::MenuRowView(row).label() = (s16)(s1 + ((i == 0) ? 0x1320 : 0x13A0));
            f64 ny = ((f64)(s1 % 5) - nm::f64_0p5_42()) * nm::f64_21_4();
            nm::view::MenuRowView(row).x() = (f32)(((f64)side_x - d1p5) * d52);
            nm::view::MenuRowView(row).y() = (f32)ny;
            ++row_idx;
            ++s1;
            row += 0x88;
        }
        s32 limit = (i != 0) ? 0x11 : 6;
        while (row_idx < limit) {
            nm::view::MenuRowView(row).label() = 0;
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 1U);
            ++row_idx;
            row += 0x88;
        }
        side_x += 3;
    }
}

// func_801006E0 (ai_plan_23_24_ground_grapple)
// Plans 23/24: ground grapple on a lying target. Step 0 starts it (or switches to plan 0x13
// when the move here would pin); step 1 waits for the grapple situation; step 2 runs
// while the hold lasts and may release under several conditions.
void caa_ai_plan_23_24_ground_grapple(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep == 1) {
        s32 sit = nm::view::AiRecordView(rec).own_situation();
        if (sit != 1) {
            if (sit != 0x39) {
                native::ai_set_plan(0);
            } else {
                nm::view::AiRecordView(rec).plan_step() = 2;
            }
            return;
        }
        if (nm::view::AiRecordView(rec).plan() == 0x17) {
            s32 ts = (s32)nm::view::AiRecordView(rec).target_spirit_estimate();
            s32 lt = (ts < 0xA) ? 1 : 0;
            if (lt != 0 && (nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4U)) {
                nm::view::AiRecordView(rec).buttons_held() = (s16)0xC000;
                return;
            }
        }
        nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (s16)0x8000;
        return;
    }
    // Step 0: start, unless a pin is the better call.
    if (pstep < 2) {
        if (pstep == 0) {
            if (nm::view::AiRecordView(rec).plan() == 0x17 && native::ai_ground_move_here_pins() != 0) {
                native::ai_set_plan(0x13);
            } else {
                u32 rn = nm::ref<u32>(nm::addr::ai_record_now);
                s32 nps = nm::view::AiRecordView(rn).plan_step() + 1;
                nm::view::AiRecordView(rn).plan_step() = nps;
            }
        }
        return;
    }
    // Step 2: during the hold.
    if (pstep == 2) {
        if (nm::view::AiRecordView(rec).own_situation() != 0x39) {
            native::ai_set_plan(0);
            return;
        }
        s32 ab2 = (s32)(nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 4U);
        if (ab2 == 0) return;
        s32 mr14 = nm::match_rules() & 0x4000;
        if (mr14 != 0) return;
        s32 msb0 = (s32)(nm::match_scene_bits() & 1U);
        if (msb0 == 0) return;
        if (nm::taking_part_count() < 3) {
            nm::view::AiRecordView(rec).buttons_pressed() = 0x10;
        }
    }
}

// func_8011209C (draw_name_ticker)
// Draws the scrolling name ticker of the intro: two bands of twelve text items each,
// built from the ticker text for the current tick and drawn as textured quads.
void caa_draw_name_ticker(P<P<void>> dl, P<void> layer) {
    u32 gfx = *P<u32>(dl.a);
    native::awa_load_shared_palette_dl(gfx);
    nm::view::GfxView(gfx)[0].w0() = (s32)0xE3000C00u;
    nm::view::GfxView(gfx)[0].w1() = 0x80000;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xFC127E24u;
    nm::view::GfxView(gfx)[1].w1() = -0xC07;
    gfx += 0x10u;

    u32 vtx = nm::addr::name_ticker_vertices;
    // Two bands scrolling in opposite directions.
    for (s32 i = 0; i < 2; ++i) {
        s32 lf = (s32)(s16)static_cast<u16>(nm::view::IntroLayerView(layer).loop_frame()) << 16;
        s32 pos;
        s32 u0;
        s32 u1;
        if (i == 0) {
            pos = 0x14D - (lf >> 23);
            u0 = 0x100 - ((lf >> 15) & 0xFF);
            u1 = u0 + 0x1100;
        } else {
            pos = (lf >> 23) + 0x13;
            u1 = (lf >> 15) & 0xFF;
            u0 = u1 + 0x1100;
        }
        s32 s4 = u0 << 16;
        s32 s3 = u1 << 16;
        // Each text item of the band.
        for (s32 j = 0; j < 0xC; ++j) {
            s32 base_lf = (s32)nm::view::IntroLayerView(layer).loop_frame();
            s32 tick = ((j < 6) ? base_lf : (base_lf + 0x20)) & 0x3F;
            native::hfs_build_name_ticker_text((s32)nm::addr::name_ticker_text_buffer, tick, pos);
            if (native::caa_draw_styled_text_dl(gfx, (s32)nm::addr::name_ticker_text_buffer, (s32)(0x80000000u | 0x4000u)) != 0) {
                u32 g0 = gfx;
                nm::view::GfxView(g0).w0() = 0x01004008;
                gfx = g0 + 8u;
                nm::view::GfxView(g0).w1() = native::os_virtual_to_physical((s32)vtx);
                u32 g2 = gfx;
                nm::view::GfxView(g2)[0].w0() = 0x02140000; nm::view::GfxView(g2)[0].w1() = s4 | 0x200;
                nm::view::GfxView(g2)[1].w0() = 0x02140002; nm::view::GfxView(g2)[1].w1() = s3 | 0x200;
                nm::view::GfxView(g2)[2].w0() = 0x02140004; nm::view::GfxView(g2)[2].w1() = s4;
                nm::view::GfxView(g2)[3].w0() = 0x02140006; nm::view::GfxView(g2)[3].w1() = s3;
                if (i == 0) {
                    nm::view::GfxView(g2)[4].w0() = 0x07040602;
                    nm::view::GfxView(g2)[4].w1() = 0x40200;
                } else {
                    nm::view::GfxView(g2)[4].w0() = 0x07000206;
                    nm::view::GfxView(g2)[4].w1() = 0x604;
                }
                gfx = g2 + 0x28u;
            }
            pos += 0x13;
            vtx += 0x40;
        }
    }
    *P<u32>(dl.a) = gfx;
}

// func_8011ACBC (start_intro_entry)
// Starts an intro entry: sets its timing and scene, loads its layer pictures, selects the
// set, restarts particles and lights, applies the entry's fade preset and camera move,
// sets up the men and relaxes the ropes.
void caa_start_intro_entry(s32 entry) {
    s32 end_prev = nm::intro_entry_end();
    u32 ie = nm::addr::intro_first_flag + (u32)(entry * 0x1C);
    u16 dur = nm::view::IntroEntryRecView(ie).w4();
    nm::intro_entry_now() = ie;
    s16 scene = nm::view::IntroEntryRecView(ie).w8();
    nm::scene_fade_value() = 0;
    *P<s32>(nm::addr::intro_layer_frame_cap) = 0;
    nm::intro_entry_index() = entry;
    nm::intro_tick_count() = 0;
    nm::intro_entry_frames() = 0;
    nm::intro_start() = end_prev;
    nm::intro_entry_end() = end_prev + ((s32)dur * 2);
    nm::intro_scene() = (s32)scene;

    // Layer pictures.
    for (s32 i = 0; i < 4; ++i) {
        u32 layer = nm::addr::intro_layers + (u32)(i * 0xF0);
        u32 anim_rec = *P<u32>(nm::addr::intro_scene_animations + (u32)(nm::intro_scene() * 4));
        nm::view::IntroLayerView(layer).picture() = P<void>(*P<u32>(anim_rec + (u32)(i * 4)));        nm::view::IntroLayerView(layer).frame_count() = *P<u8>(anim_rec + 0x10 + (u32)i);
        if (!(nm::view::IntroEntryView(nm::intro_entry_now()).flags() & 0x10U)) {
            u32 pic = static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).picture()).a);
            nm::view::IntroLayerView(layer).loop_frame() = 0;
            nm::view::IntroLayerView(layer).shown() = 0;
            nm::view::IntroLayerView(layer).frame() = 0;
            nm::view::IntroLayerView(layer).scale() = 0x100;
            nm::view::IntroLayerView(layer).angle() = 0;
            if (pic != 0) {
                u32 pic2 = static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).picture()).a);
                nm::view::IntroLayerView(layer).x() = nm::view::TextTextureView(pic).pitch_u();
                nm::view::IntroLayerView(layer).y() = nm::view::TextTextureView(pic2).height_u();
            }
        }
    }

    if (nm::intro_scene() == 1) {
        nm::scene_fade_value() = 0xFF;
    }
    s16 set_id = nm::view::IntroEntryView(nm::intro_entry_now()).set();
    // Set, particles and lights.
    if ((s32)set_id & 0x8000) {
        nm::scene_fade_value() = 0xFF;
        nm::intro_set() = 0x3FF;
    } else {
        native::awa_set_intro_set((s32)set_id);
    }
    native::misc_restart_effect_particles();
    nm::menu_camera_fov() = 0x21;
    if (!(nm::view::IntroEntryView(nm::intro_entry_now()).flags() & 0x80U)) {
        native::tfs_trigger_effect_group(-1);
        native::glc_set_intro_light(-1);
    }
    if (nm::view::IntroEntryView(nm::intro_entry_now()).flags() & 0x800U) {
        native::sls_update_intro_logo_card(0, (s32)(nm::addr::intro_first_flag + (u32)(nm::intro_entry_index() * 0x1C)));
    }
    u16 fkind = (u16)(nm::view::IntroEntryView(nm::intro_entry_now()).flags() & 0x300U);
    // Fade preset by kind.
    if (fkind == 0x100) {
        nm::scene_fade_value() = 0x80;
        nm::backdrop_border() = 0;
    } else if (fkind == 0x200) {
        nm::scene_fade_value() = 0xA0;
        nm::backdrop_border() = 0;
    } else if (fkind == 0x300) {
        nm::scene_fade_value() = 0x80;
        nm::backdrop_border() = -8;
    }
    u16 ef = nm::view::IntroEntryView(nm::intro_entry_now()).flags();
    *P<s32>(nm::addr::frontend_screen_bone_state) = 0;
    // Men, camera and ropes.
    nm::actors_load_at_once() = ((s32)ef >> 5) & 1;
    native::ssd_set_up_intro_men();
    u16 cam = static_cast<u16>(nm::view::IntroEntryView(nm::intro_entry_now()).camera_page());
    if (cam != 0) {
        native::cam_start_menu_move(0, (s32)cam);
    }
    native::gwm_push_ropes(0xB, 0, 0.0f);
    native::gwm_push_ropes(0xB, 1, 0.0f);
    native::gwm_push_ropes(0xB, 2, 0.0f);
    native::gwm_push_ropes(0xB, 3, 0.0f);
    nm::intro_fade_step() = 8;
}

// func_80143C00 (add_symbol_quad)
// Appends one symbol quad (four vertices) at the vertex cursor for the given symbol kind
// and index, shifted horizontally by `shift`.
void caa_add_symbol_quad(P<P<void>> cursor, s32 kind, s32 index, f32 shift, u8 variant) {
    s32 half_w = (variant == 1) ? 7 : ((variant == 2) ? 0xC : 5);
    s32 x0 = LIFT_TRUNC_W_S((f32)(index * 0xA - half_w) + shift);
    s32 x1 = LIFT_TRUNC_W_S((f32)(index * 0xA + half_w) + shift);
    u32 tc = nm::addr::symbol_quad_tex_coords + (u32)(((kind & 0xFF) * 0x10) + ((u32)variant << 6));

    const s16 xs[4] = { (s16)x0, (s16)x1, (s16)x0, (s16)x1 };
    const s16 ys[4] = { -5, -5, 5, 5 };
    u32 v = *P<u32>(cursor.a);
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
        *P<u32>(cursor.a) = v;
    }
}

// func_800EAAE4 (wrestler_state_151_at_rising_man)
// State 151 (attack aimed at a rising man): phase 0 chooses the turn toward or away from
// the travel direction and starts the animation; then the facing is turned gradually
// until the animation ends.
void caa_wrestler_state_151_at_rising_man(P<void> step) {
    u32 st = step.a;
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0, 0);
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
    // Phase 0: pick the turn and start.
    } else {
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
        s32 mag = native::math_iabs(native::math_angle_difference(nm::view::WrestlerView(man).travel_angle(), nm::view::WrestlerView(tgt).facing()));
        s32 tturn;
        if (mag < 0x400) {
            u32 m3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            tturn = native::math_add_angles(nm::view::WrestlerView(m3).travel_angle(), 0x800);
        } else {
            tturn = nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).travel_angle();
        }
        nm::view::WrestlerView(nm::view::StepContextView(st).target_record()).slide_turn() = tturn;
        u32 tgt4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
        s32 ad1 = native::math_angle_difference(nm::view::WrestlerView(tgt4).slide_turn(), nm::view::WrestlerView(tgt4).facing());
        s32 fbit = ((~ad1) >> 31) & 0x3111;
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), fbit | 0x3110, 3);
        u32 m6 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 ad2 = native::math_angle_difference(nm::view::WrestlerView(m6).travel_angle(), nm::view::WrestlerView(m6).facing());
        nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).slide_turn() = ad2 / 6;
        nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).slide_steps() = 0;
        u32 m9 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        nm::view::WrestlerView(m9).phase() = nm::view::WrestlerView(m9).phase() + 1;
    }
    u32 m10 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    u16 nsteps = (u16)(static_cast<u16>(nm::view::WrestlerView(m10).slide_steps()) + 1);
    nm::view::WrestlerView(m10).slide_steps() = nsteps;
    s32 lt7 = ((s16)nsteps < 7) ? 1 : 0;
    // Keep turning toward the wanted facing.
    if (lt7 != 0) {
        u32 m11 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 nf = native::math_add_angles(nm::view::WrestlerView(m11).facing(), nm::view::WrestlerView(m11).slide_turn());
        nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).facing() = nf;
    }
    native::maf_on_animation_ending((s32)st, 0);
}

// func_800EF66C (wrestler_state_198_knocked_on_cage_wall)
// State 198 (knocked against the cage wall): the stunned wrestler slides down after a
// delay, can shorten the stun by mashing, loses spirit, and then drops or recovers
// according to the hit outcome.
void caa_wrestler_state_198_knocked_on_cage_wall(P<void> step, s32 arg3) {
    u32 st = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    s32 below2 = (phase < 2) ? 1 : 0;
    if (phase != 1) {
        if (below2 == 0) {
            if (phase == 2) {
                native::maf_on_animation_ending((s32)st, 0);
            }
        // Phase 0: wait, then start the slump with a computed down time.
        } else if (phase == 0) {
            s16 left = nm::view::WrestlerView(man).anim_frames_left();
            if (left <= 0) {
                native::gcf_track_mash_presses((s32)man, 0, 0, arg3);
                u32 m2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                s32 dt = native::gce_compute_down_time(P<void>(m2), P<void>(0u), 0xAu, 0);
                nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).down_timer() = (s16)dt;
                u32 m3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                native::ama_start_animation((s32)m3, 0x323E, 9);
                u32 m4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
                s32 nph = nm::view::WrestlerView(m4).phase() + 1;
                nm::view::WrestlerView(m4).phase() = nph;
            }
        }
        return;
    }
    nm::view::WrestlerView(man).cage_bits() = (u8)(nm::view::WrestlerView(man).cage_bits() | 4U);
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s16 left2 = nm::view::WrestlerView(w).anim_frames_left();
    // Stunned: spirit loss, mashing countdown and the outcome.
    if (left2 == 1) {
        native::crowd_add_to_spirit((s32)w, -2);
        w = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    }
    s32 mf0 = (s32)(nm::view::WrestlerView(w).meter_flags() & 1U);
    if (mf0 != 0) {
        native::wh_change_state((s32)w, 0xC7);
        return;
    }
    if (native::core_count_down_timer_mashing(P<void>(w), (s32)nm::view::StepContextView(st).controls_pressed(), 0) != 0) {
        s32 ti = nm::view::StepContextView(st).taunt_input();
        if (ti != 0) {
            nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).down_timer() = 0;
        } else {
            u32 m6 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            native::ama_start_animation((s32)m6, 0x323F, 0xE);
            u32 m7 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            nm::view::WrestlerView(m7).phase() = nm::view::WrestlerView(m7).phase() + 1;
        }
    }
    s32 fade6 = (s32)(nm::match_fade_flags() & 0x40U);
    if (fade6 != 0) {
        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0xC7);
        return;
    }
    native::htm_cage_climber_hit_outcome((s32)st, 0);
}

// func_80110254 (advance_tournament_after_result)
// After a tournament match result: advances the bracket (or ranking), and when the reveal
// is done routes to the next step - save, next match, winner screen - for the mode.
void caa_advance_tournament_after_result(void) {
    s32 next_match = -1;
    s32 match = (s32)(nm::addr::tournament_match_records + (u32)(nm::bracket_match() * 8));
    s32 context = native::ovl_menu_context();
    // Advance by mode.
    if (context == 3) {
        next_match = native::caa_advance_bracket_winner(P<void>(match), 0, 0);
    } else if (context == 0xF) {
        if (nm::tournament_kind() & 0x40) {
            next_match = native::gcf_apply_ranking_match_result();
        } else if (nm::entrant_count() == 2) {
            s32 mr = nm::match_result();
            nm::result_reveal_progress() = 0;
            next_match = (mr == 1) ? (s32)nm::bracket_entrant_a() : (s32)nm::bracket_entrant_b();
        } else {
            next_match = native::caa_advance_bracket_winner(P<void>(match), 0, 0);
        }
    }
    // Reveal over: decide where to go next.
    if (nm::result_reveal_progress() == 0) {
        s32 ctx2 = native::ovl_menu_context();
        if (ctx2 == 3) {
            if (next_match >= 0) {
                nm::save_request() = next_match;
                s32 nscr = 0xB;
                if (nm::title_on_the_line() < 0) {
                    nscr = 2;
                } else {
                    nm::winner_slot() = 0;
                }
                s32 tp = nm::tournament_phase();
                if (tp == 1) {
                    nm::front_end_sequence() = 0x2F;
                    nm::save_state() = next_match;
                    nm::save_screen_kind() = nscr;
                } else {
                    s32 kind, scr, sflag, fb;
                    if (tp != 2) {
                        native::ovl_put_winner_in_first_slots(next_match);
                        kind = 0;
                        scr = nscr;
                        sflag = 0;
                        fb = (s32)nm::menu_screen();
                    } else {
                        sflag = nm::save_request();
                        fb = (s32)nm::menu_screen();
                        kind = 2;
                        scr = 2;
                    }
                    nm::menu_screen() = (s16)native::rom_after_match_next_screen(3, kind, static_cast<s32>(scr), static_cast<s32>(sflag), static_cast<s32>(fb));
                }
            } else {
                s32 ctx3 = native::ovl_menu_context();
                if ((ctx3 != 0xD || (nm::match_type() & 0x80000)) && native::ovl_menu_context() == ctx2) {
                    native::save_load_saved_progress();
                    native::awa_write_story_and_save();
                }
                u32 moff = (u32)(nm::bracket_match() * 8);
                nm::bracket_entrant_a() = (s16)(s8)*P<u8>(nm::addr::bracket_match_entrant_a + moff);
                nm::bracket_entrant_b() = (s16)(s8)*P<u8>(nm::addr::bracket_match_entrant_b + moff);
                native::menu_set_bracket_button_labels();
            }
        }
        nm::match_result() = 0;
    }
}

// func_800F8594 (ai_rope_run_lines_up)
// Tests whether running to the nearer rope side would line the CPU up with its target:
// needs enough room, the rebound line to pass within range of the target and the angle
// to agree. Optionally writes the rope point to `out`. Returns 1 if it lines up.
s32 caa_ai_rope_run_lines_up(P<void> out) {

    f32 step_len = native::caa_walk_step_length(P<void>(nm::ref<s32>(nm::addr::ai_wrestler_now)), 8);
    f32 min_d = (f32)((f64)(step_len * 7.0f) + nm::f64_60_2());
    u32 dir = (u32)native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
    s32 half = (s32)((dir >> 31) + dir) >> 1;
    s32 side = half ^ 2;
    f32 d_rope = native::math_distance_to_rope_side(side, P<void>(nm::addr::ai_own_x));
    if (!(min_d < d_rope)) {
        return 0;
    }
    // The point on the chosen rope side.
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
    s32 s4 = side * 4;
    s32 sang = *P<s32>(nm::addr::side_angles_2 + (u32)s4);
    // Angle and distance checks.
    s32 lined = (native::math_iabs(native::math_angle_difference(ang, sang)) < 0xE3) ? 1 : 0;
    if (lined == 0) {
        return 0;
    }
    f32 dxz = native::math_distance_xz_native(rope_point, ai_target);
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    f32 lv68 = *P<f32>(static_cast<u32>(nm::view::AiRecordView(rec).level_values()) + 0x68);
    if (!((f64)dxz < ((f64)lv68 + nm::f64_50_7()))) {
        return 0;
    }
    if (out.a != 0) {
        nm::view::Span2iView(out).start() = side;
        nm::view::Span2iView(out).end() = LIFT_TRUNC_W_D(((f64)d_rope - nm::f64_60_3()) / (f64)step_len);
    }
    return 1;
}

// func_80109174 (step_entrance_stage_phases)
// Drives the lead actor's stage phases during an entrance: holds or clamps the sequence
// timer per phase, triggers pyro groups at fixed counts, starts camera moves and advances
// both actors' phases.
void caa_step_entrance_stage_phases(void) {
    const s32 gcnt = std::clamp(fullent::current_group_count(), 2, 4);
    auto act_phases = nm::ptr<s32>(nm::addr::entrance_actor_phases);
    auto prev_anims = nm::ptr<s32>(nm::addr::preview_man_animation);
    u32 lead = static_cast<u32>(nm::scene_men_count());
    switch (lead) {
    case 0:
        if (nm::front_end_timer() >= 0xE0) {
            nm::front_end_timer() = 0x40;
        }
        return;
    case 1:
        for (s32 a = 0; a < gcnt; ++a) act_phases[a] = 4;
        return;
    case 4:
        if (nm::front_end_timer() >= 0xF0) {
            nm::front_end_timer() = 0xF0;
        }
        return;
    case 5:
        if (nm::entrance_style() & 0x1000) {
            nm::entrance_phase_frames() = 0;
            for (s32 a = 0; a < gcnt; ++a) act_phases[a] = 6;
            return;
        }
        for (s32 a = 0; a < gcnt; ++a) act_phases[a] = 8;
        if (!fullent::enabled()) {
            native::cam_start_menu_move(4, 0xD);
        }
        nm::front_end_timer() = 0x100;
        return;
    case 6: {
        if (*P<s32>(nm::addr::entrance_stage_phase_mode) == 0xB) {
            s32 c = nm::entrance_phase_frames();
            if (c == 0x68 || c == 0x78 || c == 0x88) {
                native::tfs_trigger_effect_group(0);
            } else if (c == 0xB0 || c == 0xC0 || c == 0xD0) {
                native::tfs_trigger_effect_group(1);
            }
        }
        if (nm::front_end_timer() < 0x100) nm::front_end_timer() = 0x100;
        if (nm::front_end_timer() >= 0x150) nm::front_end_timer() = 0x150;
        s32 st = nm::front_end_timer();
        nm::entrant_word() = nm::entrant_word() - 0x100 + st;
        if (st == 0x100 && !fullent::enabled()) {
            // In continuous Full Entrances, keep the opening stage shot uninterrupted while
            // the on-screen name graphic overlays (never reset the camera when the nameplate appears).
            native::cam_start_menu_move(4, 0x28);
        }
        nm::entrance_phase_frames() = nm::entrance_phase_frames() + 1;
        return;
    }
    case 7:
        for (s32 a = 0; a < gcnt; ++a) {
            act_phases[a] = 8;
            prev_anims[a] = prev_anims[a] + 1;
        }
        nm::entrant_word() = nm::entrant_word() - 0x100 + nm::front_end_timer();
        if (!fullent::enabled()) {
            native::cam_start_menu_move(4, 0xD);
        }
        return;
    case 8:
        if (nm::front_end_timer() < 0x100) nm::front_end_timer() = 0x100;
        nm::entrant_word() = nm::entrant_word() - 0x100 + nm::front_end_timer();
        return;
    default:
        return;
    }
}

} // namespace native
