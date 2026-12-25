// native_rom_goto_large_a.cpp -- Clean native C++ gameplay, combat, AI, audio,
// menu, editor, and HUD overrides (Batch 98A: 30 functions, prefix: gla_).
//
// Large state machines lifted from the ROM: CPU attack plans, wrestler state handlers, the per-frame
// match step, n_audio envelope mixing, scripted scenes, and the editor, mall, keyboard and widget
// construction pages. Each function keeps the original's phases; the inline notes mark them.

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
#include "native_story_scene_slots.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"
#include "native_roster.h"
#include "native_belts.h"
#include "native_hiac.h"
#include "native_tron.h"
#include "nm_show_opening.h"

namespace ent { void frame_off(); }

extern "C" {
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void rw_t1_a1_n20(uint8_t* rdram, recomp_context* ctx);
void rw_tl_call(uint8_t* rdram, recomp_context* ctx);
void rw_wrap_s1_v0(uint8_t* rdram, recomp_context* ctx);
void rw_wrap_v0_v0(uint8_t* rdram, recomp_context* ctx);

void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_80032314(uint8_t* rdram, recomp_context* ctx); // envmixer_pull_sub_frame
void func_8003296C(uint8_t* rdram, recomp_context* ctx); // al_get_vol
void func_800340C8(uint8_t* rdram, recomp_context* ctx); // free_param
void func_800E5660(uint8_t* rdram, recomp_context* ctx); // save_to_controller_pak
void func_8012FEDC(uint8_t* rdram, recomp_context* ctx); // copy_body_points
void func_8013092C(uint8_t* rdram, recomp_context* ctx); // record_replay_frame
}

namespace native {

namespace {

// Upper half of a guest address as the original code's "lui" would load it (rounded for a signed low half).
inline constexpr u32 gla_hi(u32 addr) {
    return (addr + 0x8000u) & 0xFFFF0000u;
}

struct GlaRegGuard {
    gpr& reg;
    gpr saved;
    explicit GlaRegGuard(gpr& r) : reg(r), saved(r) {}
    ~GlaRegGuard() { reg = saved; }
};

struct GlaF32Guard {
    uint32_t& bits;
    uint32_t saved;
    explicit GlaF32Guard(uint32_t& b) : bits(b), saved(b) {}
    ~GlaF32Guard() { bits = saved; }
};

// Stores a signed 32-bit value in a guest register, sign-extended.
inline void gla_out(gpr& reg, s32 v) { reg = (gpr)(int64_t)v; }
// Stores an unsigned 32-bit value in a guest register, sign-extended as the CPU would.
inline void gla_out(gpr& reg, u32 v) { reg = (gpr)(int64_t)(s32)v; }
// Stores a guest pointer in a guest register.
template <class T> inline void gla_out(gpr& reg, P<T> v) { reg = (gpr)(int64_t)(s32)v.a; }
// Stores a float's bit pattern in a float register word.
inline void gla_out_f32(uint32_t& bits, f32 v) { std::memcpy(&bits, &v, 4); }
// Stores raw bits in a float register word.
inline void gla_out_f32_bits(uint32_t& bits, u32 v) { bits = v; }
// Stores a double across the two halves of a float register pair.
inline void gla_out_f64(fpr& pair, f64 v) {
    u64 bits;
    std::memcpy(&bits, &v, 8);
    pair.u32l = (u32)bits;
    pair.u32h = (u32)(bits >> 32);
}

// Returns the raw bit pattern of a float.
inline s32 gla_f32_bits(f32 v) {
    s32 bits;
    std::memcpy(&bits, &v, 4);
    return bits;
}

} // namespace

// func_8010D93C (ai_plan_139_attack_man_on_ladder)
// CPU plan 139 (attack a man on the ladder). Step 0 decides how to approach and picks the strike;
// step 1 walks towards the free-standing ladder; step 2 waits (or steers to the ring centre) for up
// to 60 frames; step 3 runs in and presses the chosen strike, or dodges if the target attacks first.
void gla_ai_plan_139_attack_man_on_ladder(void) {
    // Helper: add the run button to the buttons held.
    auto hold_run_button = [&]() {
        P<void> ai = nm::ai_record_now();
        s32 new_held = (s32)nm::view::AiRecordView(ai).buttons_held() | 4;
        nm::view::AiRecordView(ai).buttons_held() = (u16)new_held;
    };

    P<void> ai_record = nm::ai_record_now();
    s32 plan_step = nm::view::AiRecordView(ai_record).plan_step();
    s32 below_2 = plan_step < 2;

    // Step 1: while standing or on the ladder approach, walk to within 120 of the ladder, then use plan 9.
    if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
        if (own_sit != 1) {
            s32 below_50 = own_sit < 0x32;
            bool valid_sit = false;
            if (own_sit > 0) {
                s32 below_48 = own_sit < 0x30;
                if (below_50 != 0 && below_48 == 0) {
                    valid_sit = true;
                }
            }
            if (!valid_sit) {
                native::ai_set_plan(0);
                return;
            }
        }
        s32 held_by = nm::ladder_object_held_by();
        s32 plan = 0;
        if (held_by == -1) {
            s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
            f32 dx = nm::ladder_object_x() - nm::view::WrestlerView(wrestler).body_x();
            f32 dz = nm::ladder_object_z() - nm::view::WrestlerView(wrestler).body_z();
            f32 dist = native::math_length_xz(dx, dz);
            f64 limit = nm::f64_120_6();
            plan = 9;
            if (!((f64)dist < limit)) {
                f32 abs_dx = native::misc_abs_float(dx);
                if (nm::f64_70_3() < (f64)abs_dx) {
                    P<void> ai = nm::ai_record_now();
                    s32 bits = (s32)nm::view::AiRecordView(ai).buttons_held() | ((dx < 0.0f) ? 0x200 : 0x100);
                    nm::view::AiRecordView(ai).buttons_held() = (s16)bits;
                }
                f32 abs_dz = native::misc_abs_float(dz);
                if (nm::f64_70_4() < (f64)abs_dz) {
                    P<void> ai = nm::ai_record_now();
                    s32 bits = (s32)nm::view::AiRecordView(ai).buttons_held() | ((dz < 0.0f) ? 0x400 : 0x800);
                    nm::view::AiRecordView(ai).buttons_held() = (s16)bits;
                }
                s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
                u32 touching = nm::view::WrestlerView(w).touching();
                s32 under_100 = touching < 0x64u;
                if (under_100 != 0) {
                    s32 first_w = nm::first_wrestler();
                    s32 mask = (s32)*P<u16>(P<void>((s32)(touching * 0x358u) + first_w) + 0x80) & 0x18;
                    if (mask == 0) {
                        native::ai_set_plan(0);
                        return;
                    }
                    hold_run_button();
                }
                return;
            }
        }
        native::ai_set_plan(plan);
        return;
    }

    // Step 0: roll (by difficulty) whether to attack at once when within 200, and choose the strike buttons.
    if (below_2 != 0) {
        if (plan_step != 0) {
            native::ai_set_plan(0);
            return;
        }
        s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
        f32 dx = nm::ladder_object_x() - nm::view::WrestlerView(wrestler).body_x();
        f32 dz = nm::ladder_object_z() - nm::view::WrestlerView(wrestler).body_z();
        f32 dist = native::math_length_xz(dx, dz);
        if (dist < 200.0f) {
            P<void> ai = nm::ai_record_now();
            s32 diff_x4 = nm::view::AiRecordView(ai).difficulty() * 4;
            s32 chance = LIFT_TRUNC_W_S(*P<f32>(nm::addr::ai_ladder_man_attack_factors + (u32)diff_x4) * 10.0f);
            s32 won = native::core_chance_in_1000(chance);
            P<void> ai_after = nm::ai_record_now();
            nm::view::AiRecordView(ai_after).plan_step_count() = (won != 0) ? 1 : 0;
        } else {
            P<void> ai = nm::ai_record_now();
            nm::view::AiRecordView(ai).plan_step_count() = 1;
        }
        P<void> ai4 = nm::ai_record_now();
        s32 step_cnt = nm::view::AiRecordView(ai4).plan_step_count();
        nm::view::AiRecordView(ai4).plan_step() = (step_cnt != 0) ? 2 : 1;
        s32 idx = 0;
        s32 buttons = static_cast<s32>(native::maf_ai_pick_strike_buttons_native(2, 2u, idx));
        P<void> ai2 = nm::ai_record_now();
        s32 levels = nm::view::AiRecordView(ai2).level_values();
        nm::view::AiRecordView(ai2).built_buttons() = (u16)buttons;
        f32 pdist = *P<f32>(P<void>((idx * 8) + levels));
        nm::view::AiRecordView(ai2).step_counter() = 0x3C;
        nm::view::AiRecordView(ai2).plan_distance() = pdist;
        return;
    }

    // Step 2: count down; near the ladder steer towards the ring centre, running if touching a man in the way.
    if (plan_step == 2) {
        s32 cnt = nm::view::AiRecordView(ai_record).step_counter() - 1;
        nm::view::AiRecordView(ai_record).step_counter() = cnt;
        if (cnt < 0) {
            nm::view::AiRecordView(ai_record).buttons_held() = 4u;
            nm::view::AiRecordView(ai_record).plan_step() = 3;
            return;
        }
        s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
        if (own_sit == 1) {
            s32 held_by = nm::ladder_object_held_by();
            if (held_by == -1) {
                s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
                f32 dx = nm::ladder_object_x() - nm::view::WrestlerView(w).body_x();
                f32 dz = nm::ladder_object_z() - nm::view::WrestlerView(w).body_z();
                f32 dist = native::math_length_xz(dx, dz);
                if (dist > 200.0f) {
                    P<void> ai = nm::ai_record_now();
                    s32 cur_step = nm::view::AiRecordView(ai).plan_step();
                    nm::view::AiRecordView(ai).buttons_held() = 4u;
                    nm::view::AiRecordView(ai).plan_step() = cur_step + 1;
                } else {
                    s32 w3 = nm::ref<s32>(nm::addr::ai_wrestler_now);
                    f32 bx = nm::view::WrestlerView(w3).body_x();
                    P<void> ai11 = nm::ai_record_now();
                    nm::view::AiRecordView(ai11).buttons_held() = (s16)((s32)nm::view::AiRecordView(ai11).buttons_held() | ((bx < 0.0f) ? 0x200 : 0x100));

                    s32 w4 = nm::ref<s32>(nm::addr::ai_wrestler_now);
                    f32 bz = nm::view::WrestlerView(w4).body_z();
                    P<void> ai12 = nm::ai_record_now();
                    nm::view::AiRecordView(ai12).buttons_held() = (s16)((s32)nm::view::AiRecordView(ai12).buttons_held() | ((bz < 0.0f) ? 0x400 : 0x800));

                    s32 w5 = nm::ref<s32>(nm::addr::ai_wrestler_now);
                    u32 touching = nm::view::WrestlerView(w5).touching();
                    s32 under_100 = touching < 0x64u;
                    if (under_100 != 0) {
                        s32 first_w = nm::first_wrestler();
                        s32 mask = (s32)*P<u16>(P<void>((s32)(touching * 0x358u) + first_w) + 0x80) & 0x18;
                        if (mask != 0) {
                            hold_run_button();
                        } else {
                            native::ai_set_plan(0);
                        }
                    }
                }
                return;
            }
        }
        native::ai_set_plan(0);
        return;
    }

    // Step 3: once running, press the built strike when in range, or guard if the target is attacking.
    if (plan_step != 3) {
        native::ai_set_plan(0);
        return;
    }

    s32 own_sit = nm::view::AiRecordView(ai_record).own_situation();
    s32 below_5 = own_sit < 5;
    if (own_sit == 4) {
        native::ai_set_plan(0x77);
        return;
    }
    if (below_5 == 0) {
        if (own_sit != 5 && own_sit != 8) {
            native::ai_set_plan(0);
        }
        return;
    }
    if (own_sit != 2) {
        native::ai_set_plan(0);
        return;
    }
    s32 wrestler = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    if (phase != own_sit) {
        return;
    }

    bool press_built = true;
    if ((f64)nm::view::AiRecordView(ai_record).estimate_of_68() < nm::f64_170_36()) {
        s32 roll = native::core_chance_in_1000(nm::view::AiRecordView(ai_record).skill_chance());
        if (roll != 0) {
            P<void> ai3 = nm::ai_record_now();
            s32 tgt_sit = nm::view::AiRecordView(ai3).target_situation();
            if (tgt_sit == 8) {
                nm::view::AiRecordView(ai3).buttons_held() = 0x20u;
                press_built = false;
            } else {
                if (tgt_sit == 0xB) {
                    nm::view::AiRecordView(ai3).buttons_held() = 0x20u;
                    return;
                }
            }
        } else {
        }
    }
    if (press_built) {
        P<void> ai5 = nm::ai_record_now();
        u16 built = nm::view::AiRecordView(ai5).built_buttons();
        nm::view::AiRecordView(ai5).buttons_held() = built;
        nm::view::AiRecordView(ai5).buttons_pressed() = built;
    }
}

// func_800E7FC0 (wrestler_state_49_lying_on_mat)
// Wrestler state handler (state 49, lying on the mat). Phase 0 works out how long he stays down;
// phases 1-2 play the lying pose; phase 3 counts the down time (button mashing shortens it) and
// gets him up; the later phases play the roll-over and special get-up animations.
void gla_wrestler_state_49_lying_on_mat(P<void> step, s32 arg3) {
    P<void> his = nm::view::StepContextView(step).his_record();
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 9u) {
        return;
    }

    auto inc_phase = [&]() {
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
        nm::view::WrestlerView(his).phase() = next_phase;
    };

    switch (phase) {
    // Phase 0: recovery bookkeeping, down time, and the roll that may flip him face up/down.
    case 0: {
        s32 rec = (s32)static_cast<u16>(nm::view::WrestlerView(his).recovery_level());
        nm::view::WrestlerView(his).timed_flag() = 0;
        nm::view::WrestlerView(his).unknown_b8() = 0;
        nm::view::WrestlerView(his).unknown_bc() = -1;
        s32 new_rec = rec + 1;
        nm::view::WrestlerView(his).recovery_level() = (u16)new_rec;
        s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 down_time = native::gce_compute_down_time((s32)his.a, tgt, 0, arg3);
        u16 mflags = nm::view::WrestlerView(his).match_flags();
        nm::view::WrestlerView(his).down_timer() = (s16)down_time;
        if ((mflags & 0x79u) != 0 && (mflags & 2u) == 0) {
            nm::view::WrestlerView(his).down_timer() = 0xF;
        }
        u16 f8c = nm::view::WrestlerView(his).flags_8c();
        s32 cleared = (s32)(f8c & 0xFDFFu);
        if ((f8c & 0x200u) != 0) {
            u16 sc = nm::view::WrestlerView(his).state_counter();
            s32 nf = cleared | 0x100;
            nm::view::WrestlerView(his).flags_8c() = (u16)nf;
            nm::view::WrestlerView(his).state_counter() = (u16)(sc | 2u);
        } else {
        }
        native::gcf_track_mash_presses(P<void>((s32)his.a), 0, 0, 0);
        s32 sc_bit1 = (s32)nm::view::WrestlerView(his).state_counter() & 2;
        if (sc_bit1 == 0 &&
            native::pmc_match_play_on_hold() == 0 &&
            (nm::view::WrestlerView(his).run_in_bits() & 1u) == 0 &&
            (nm::view::WrestlerView(his).flags_80() & 0x10u) == 0) {
            s32 b11 = (s32)nm::view::WrestlerView(his).flags_8c() & 0x800;
            if (b11 == 0 && native::core_still_counts_in_match((s32)his.a) != 0) {
                if (native::gla_roll_chance_by_kind((s32)his.a, 0, 7) != 0) {
                    u16 f8c3 = nm::view::WrestlerView(his).flags_8c();
                    if ((f8c3 & 0x100u) != 0) {
                        nm::view::WrestlerView(his).flags_8c() = (u16)(f8c3 & 0xFEFFu);
                    } else {
                        u16 sc3 = nm::view::WrestlerView(his).state_counter();
                        nm::view::WrestlerView(his).flags_8c() = (u16)(f8c3 | 0x100u);
                        nm::view::WrestlerView(his).state_counter() = (u16)(sc3 | 1u);
                    }
                }
            }
        }
        nm::view::WrestlerView(his).phase() = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
        [[fallthrough]];
    }
    // Phase 1: choose the lying pose and start its animation.
    case 1: {
        nm::view::WrestlerView(his).flags_80() = (u16)(nm::view::WrestlerView(his).flags_80() | 9u);
        u32 ep = static_cast<u8>(nm::view::WrestlerView(his).ended_pose());
        if ((u32)(ep - 0x14u) >= 0x1Cu) {
            nm::view::WrestlerView(his).ended_pose() = ((nm::view::WrestlerView(his).flags_8a() & 1u) != 0) ? 0x2Fu : 0x2Eu;
        }
        s32 ep_x2 = (s32)nm::view::WrestlerView(his).ended_pose() * 2;
        s32 file = *P<s16>(nm::addr::getting_up_files + (u32)ep_x2);
        native::ama_start_animation((s32)his.a, file, 1);
        u16 mf = nm::view::WrestlerView(his).match_flags();
        if ((mf & 1u) != 0) {
            nm::view::WrestlerView(his).match_flags() = (u16)(mf | 2u);
        }
        inc_phase();
        break;
    }
    // Phase 2: settle on the mat; in some rule sets a man lying outside is flagged instead.
    case 2: {
        u16 sc = nm::view::WrestlerView(his).state_counter();
        nm::view::WrestlerView(his).flags_80() = (u16)(nm::view::WrestlerView(his).flags_80() | 8u);
        if ((sc & 1u) != 0) {
            nm::view::WrestlerView(his).phase() = 4u;
            break;
        }
        u32 ep = static_cast<u8>(nm::view::WrestlerView(his).ended_pose());
        if ((u32)(ep - 0x2Eu) < 2u) {
            s32 ep_s = (s32)(s8)ep;
            s32 anim = (ep_s == 0x2E) ? 0x324D : 0x324E;
            native::ama_start_animation((s32)his.a, anim, 6);
        }
        s32 rules_b10 = nm::match_rules() & 0x400;
        bool pinned_out = false;
        if (rules_b10 != 0) {
            u32 ab = nm::view::WrestlerView(his).area_bits();
            s32 ab_b2 = (s32)(ab & 4u);
            if (ab_b2 != 0) {
                u32 mf = nm::view::WrestlerView(his).match_flags();
                s32 mf_b0 = (s32)(mf & 1u);
                if (mf_b0 == 0) {
                    s32 nf = (s32)nm::view::WrestlerView(his).flags_80() | 1;
                    u16 mf2 = nm::view::WrestlerView(his).match_flags();
                    nm::view::WrestlerView(his).flags_80() = (u16)nf;
                    nm::view::WrestlerView(his).match_flags() = (u16)(mf2 | 0x10u);
                    pinned_out = true;
                }
            }
        }
        if (!pinned_out) {
            inc_phase();
        }
        break;
    }
    // Phase 3: wait out the down timer; mashing, taunts and incoming dives decide when and how he rises.
    case 3: {
        s32 nf = (s32)nm::view::WrestlerView(his).flags_80() | 8;
        nm::view::WrestlerView(his).flags_80() = (u16)nf;
        native::eng_push_out_of_walls((s32)his.a, 0x40800000, 0, 0xFFFFE);
        if ((nm::match_fade_flags() & 0x40u) != 0) {
            s32 mf_b2 = (s32)nm::view::WrestlerView(his).match_flags() & 4;
            if (mf_b2 != 0) {
                native::wh_change_state((s32)his.a, 0x4F);
            }
            s32 mf_b0 = (s32)nm::view::WrestlerView(his).match_flags() & 1;
            if (mf_b0 == 0) {
                if (native::core_count_down_timer_mashing(P<void>((s32)his.a), (s32)nm::view::StepContextView(step).controls_pressed(), 0) != 0) {
                    s32 taunt = nm::view::StepContextView(step).taunt_input();
                    if (taunt != 0 || native::awa_mark_dive_at_lying_man((s32)his.a) != 0) {
                        nm::view::WrestlerView(his).down_timer() = 0;
                    } else {
                        native::wh_change_state((s32)his.a, 0x4F);
                    }
                }
            }
        } else {
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            bool skip_block = false;
            if (nm::view::WrestlerView(tgt).state() == 0x1B) {
                u32 tsc = nm::view::WrestlerView(tgt).state_counter();
                s32 tsc_b4 = (s32)(tsc & 0x10u);
                if (tsc_b4 != 0) {
                    skip_block = true;
                }
            }
            if (!skip_block) {
                u16 sc5 = nm::view::WrestlerView(his).state_counter();
                s32 sc_b1 = (s32)(sc5 & 2u);
                if (sc_b1 != 0) {
                    s32 nsc = (s32)(sc5 & 0xFFFDu);
                    if ((nm::view::WrestlerView(tgt).flags_80() & 0x20u) == 0) {
                        nm::view::WrestlerView(his).state_counter() = (u16)nsc;
                    }
                } else if (native::core_count_down_timer_mashing(P<void>((s32)his.a), (s32)nm::view::StepContextView(step).controls_pressed(), 0) != 0) {
                    s32 taunt = nm::view::StepContextView(step).taunt_input();
                    bool do_get_up = true;
                    if (taunt != 0) {
                        s32 ri_b0 = (s32)nm::view::WrestlerView(his).run_in_bits() & 1;
                        if (ri_b0 == 0) {
                            nm::view::WrestlerView(his).down_timer() = 0;
                            do_get_up = false;
                        }
                    }
                    if (do_get_up) {
                        if (native::awa_mark_dive_at_lying_man((s32)his.a) != 0) {
                            nm::view::WrestlerView(his).down_timer() = 0;
                        } else {
                            s32 mf_b0 = (s32)nm::view::WrestlerView(his).match_flags() & 1;
                            s32 next_state = 0x4F;
                            if (mf_b0 != 0 &&
                                native::logic_rr_revenge_may_enter(static_cast<s32>(nm::view::WrestlerView(his).slot())) == 0) {
                                u32 ab = nm::view::WrestlerView(his).area_bits();
                                s32 ab_b0 = (s32)(ab & 1u);
                                if (ab_b0 != 0) {
                                    next_state = 0x99;
                                }
                            }
                            native::wh_change_state((s32)his.a, next_state);
                        }
                    }
                }
            }
        }
        break;
    }
    // Phases 4-8: turn-over and special get-up animations, each waiting for its animation to end.
    case 4:
        native::wrs_advance_animation((s32)his.a);
        inc_phase();
        break;
    case 5: {
        s32 f8a = (s32)nm::view::WrestlerView(his).flags_8a();
        native::ama_start_animation((s32)his.a, static_cast<u32>((-(f8a & 1) & 0x2F83) | 0x2F82), 6);
        inc_phase();
        break;
    }
    case 6:
        native::eng_push_out_of_walls((s32)his.a, 0x40000000, 0, 0xFFFFE);
        native::maf_on_animation_ending((s32)step.a, 0x200);
        break;
    case 7: {
        s32 b0 = (s32)nm::view::WrestlerView(his).flags_8a() & 1;
        s32 file = 0x2F4C;
        if (b0 == 0) {
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 mv = static_cast<s32>(P<void>(nm::view::WrestlerView(tgt).move_record()).a);
            s32 mflags_b4 = nm::view::MoveRecordView(mv).flags() & 0x10;
            s32 sel = (-(s32)(mflags_b4 == 0)) & 0x2F4B;
            file = sel | 0x2F4A;
        }
        native::ama_start_animation((s32)his.a, file, 6);
        inc_phase();
        [[fallthrough]];
    }
    case 8:
        native::eng_push_out_of_walls((s32)his.a, 0x40000000, 0, 0xFFFFE);
        native::maf_on_animation_ending((s32)step.a, 0x81);
        break;
    }
}

// func_8010E648 (play_scene_script)
// Runs one frame of a scripted story/victory scene for front-end sequence arg0 (41-46): sets the
// scene up and casts its four men, waits on scene commands, hands over to an entrance, shows the
// title screen before a title match, stages the winner's victory scene, and fades out at the end.
// The scene music is updated on every call.
void gla_play_scene_script(s32 arg0) {
    nm::front_end_controller() = 0;
    if (nm::front_end_timer() >= 0x7FFF) {
        nm::front_end_timer() = 0x7FFF;
    }
    native::util_always_zero_800DD668();

    u32 idx = (u32)(arg0 - 0x29);
    s32 out_v0 = (s32)(idx * 4u);

    // Helper: when the scene command stream has ended, move on to sequence 0x2E.
    auto finish_scene_cmd = [&](u32 res) {
        out_v0 = 0x2E;
        if ((res << 16) == 0) {
            nm::front_end_sequence() = 0x2E;
        }
    };
    // Helper: run scene commands from a position and store where they stopped.
    auto run_victory_cmd = [&](s16 pos) {
        u32 res = (u32)native::gce_run_scene_commands((s32)pos);
        nm::ref<u16>(nm::addr::victory_scene) = (u16)res;
        finish_scene_cmd(res);
    };

    if (idx < 6u) {
        switch (arg0) {
        // Sequence 41: first call resets the stage and casts the men (with belts); then fades in and starts the commands.
        case 41:
            if (nm::save_screen_kind() == 0 && native::show_opening_try_begin((s32)nm::venue())) {
                nm::front_end_sequence() = 0x22;
                nm::front_end_timer() = 0;
                break;
            }
            if (nm::save_screen_kind() == 0) {
                native::tron_story_scene_reset();
                native::nameplate_font((s32)nm::venue());
                u16 new_vs = nm::story_scene_victory_scene();
                nm::front_end_actor_mode() = 5;
                native::scene_reset_ext_slots();
                nm::ref<s16>(nm::addr::scene_onscreen_mask) = 0xFF;
                nm::intro_set() = 0x3FF;
                nm::effects_flag() = 0;
                nm::victory_scene_looks() = 0;
                nm::scene_text() = 0;
                nm::scene_skipped() = 0;
                nm::scene_song() = 0;
                nm::built_stage() = 0xFF;
                nm::scene_stage() = 0xFF;
                nm::built_stage_cage() = 0;
                nm::stage_pending() = 0;
                nm::ref<u16>(nm::addr::victory_scene) = new_vs;
                native::scene_set_stage(0);
                native::ui_load_story_text_bank((s32)nm::story_championship());
                P<u16> cast_p(nm::addr::text_cast_names);
                for (s32 i = 0; i < native::kStorySceneMaxSlots; ++i) {
                    u16 entry = *cast_p;
                    s16 sup = (s16)(entry & 0xFFFu);
                    s32 cos_val = ((s32)entry >> 12) & 3;
                    if ((*P<u16>(nm::ref<P<void>>(nm::addr::story_node_now) + 0x10) & 4u) != 0) {
                        cos_val |= 0x4000;
                    }
                    u8 belt = native::scene_cast_belt_get(i);
                    if (belt != 0) {
                        s32 bres = native::save_set_belt_carrier((s32)sup, cos_val, i, (s32)belt - 1);
                        cos_val = (s32)((u16)cos_val | (u16)bres);
                    }
                    native::scene_men_superstar_set(i, sup);
                    native::scene_men_costume_set(i, (s16)cos_val);
                    cast_p += 2;
                }
                out_v0 = 1;
                nm::save_screen_kind() = 1;
                nm::front_end_timer() = 0;
            } else {
                native::cam_update_scene_view();
                if (nm::story_phase() != 8u) {
                    native::chs_step_fade_toward(0, 0x10);
                    if (nm::front_end_timer() < 0x3D) {
                        native::util_set_scene_panel_set(4);
                        if (nm::front_end_timer() == 0x3C) {
                            native::ui_start_fade_from_full_b();
                        }
                    } else {
                        native::ui_step_fade_down_b();
                    }
                    if (nm::front_end_timer() >= 0x46) {
                        nm::save_screen_kind() = 0;
                    }
                } else {
                    nm::save_screen_kind() = 0;
                }
                out_v0 = 0x2A;
                if (nm::save_screen_kind() == 0) {
                    s16 vs = nm::victory_scene();
                    nm::ref<s16>(nm::addr::scene_onscreen_mask) = 0;
                    nm::front_end_sequence() = 0x2A;
                    nm::save_screen_kind() = 0;
                    nm::front_end_timer() = 0;
                    run_victory_cmd(vs);
                }
            }
            break;
        // Sequence 42: wait for the current scene command, then run the next ones.
        case 42:
            native::cam_update_scene_view();
            out_v0 = native::gce_wait_scene_command(0);
            if (out_v0 != 0) {
                s16 pos = nm::victory_scene();
                u32 res = (u32)native::gce_run_scene_commands((s32)pos);
                nm::ref<u16>(nm::addr::victory_scene) = (u16)res;
                nm::front_end_timer() = 0;
                nm::save_screen_kind() = 0;
                finish_scene_cmd(res);
            }
            break;
        // Sequence 43: play an entrance inside the scene, returning to the script when it finishes.
        case 43: {
            native::hooks_scene_request(0);
            s32 seq = nm::scene_entrance_sequence();
            nm::front_end_sequence() = seq;
            native::run_entrance_step(seq);
            out_v0 = 0x2B;
            if ((nm::save_screen_kind() & 1) != 0 || nm::front_end_sequence() != seq) {
                ent::frame_off();
                native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x80);
                nm::screen_fade() = 0;
                nm::scene_fade_target() = 0;
                nm::scene_fade_value() = 0;
                if (nm::front_end_sequence() >= 0x1A) {
                    nm::scene_fade_target() = 0xFF;
                }
                s16 vs = nm::victory_scene();
                nm::front_end_actor_mode() = 5;
                nm::front_end_sequence() = 0x2A;
                nm::entrant_word() = 0;
                nm::front_end_timer() = 0;
                nm::save_screen_kind() = 0;
                nm::scene_song() = -1;
                run_victory_cmd(vs);
            } else {
                nm::front_end_sequence() = 0x2B;
            }
            break;
        }
        // Sequence 44: title screen with the belt picture: set up, wait for the page (or START), fade out to the entrance.
        case 44: {
            s32 ssk = nm::save_screen_kind();
            nm::scene_song() = 0;
            out_v0 = ssk < 2;
            if (ssk == 1) {
                nm::ref<u16>(nm::addr::scene_frame_count) = (u16)(nm::ref<u16>(nm::addr::scene_frame_count) + 1u);
                out_v0 = native::chs_step_fade_toward(0, 0x10);
                if (out_v0 == 0) {
                    if (native::hooks_page_wait(0) != 0) {
                        if ((nm::pad_pressed() & 0x1000u) != 0) {
                            nm::save_request() = ssk;
                        }
                        out_v0 = nm::save_screen_kind() + 1;
                        nm::save_screen_kind() = out_v0;
                    } else {
                        out_v0 = nm::front_end_timer() < 0xC8;
                        if (out_v0 == 0) {
                            out_v0 = nm::save_screen_kind() + 1;
                            nm::save_screen_kind() = out_v0;
                        }
                    }
                }
            } else if (out_v0 == 0) {
                out_v0 = 2;
                if (ssk == 2) {
                    if (native::chs_step_fade_toward(0xFF, 0x10) == 0) {
                        nm::picture_script_now() = -1;
                        nm::ref<u16>(nm::addr::scene_frame_count) = 0u;
                        native::scene_show_arena(0);
                        s32 step_arg = (nm::save_request() != 0) ? 0x1A : 3;
                        out_v0 = native::pick_entrance_step(step_arg, 0);
                        nm::front_end_sequence() = out_v0;
                        nm::front_end_timer() = 0;
                        nm::save_screen_kind() = 0;
                        nm::save_state() = 0;
                        nm::save_request() = 0;
                    } else {
                        out_v0 = (s32)nm::ref<u16>(nm::addr::scene_frame_count) + 1;
                        nm::ref<u16>(nm::addr::scene_frame_count) = (u16)out_v0;
                    }
                }
            } else if (ssk == 0) {
                native::close_scene_show(0);
                native::scene_show_arena(1);
                s32 totl = nm::title_on_the_line();
                nm::ref<u16>(nm::addr::scene_frame_count) = 0u;
                s32 pic_script_slot = (totl & 0xF);
                if (const native::ImportedBeltInfo* imp = native::belts_imported_at(totl)) {
                    native::belts_sync_active_from_title_index(totl);
                    const s32 mapped = native::belts_stock_slot_for_id(imp->id);
                    pic_script_slot = (mapped >= 0 && mapped < 7) ? mapped : 0;
                }
                nm::picture_script_now() = static_cast<s16>(pic_script_slot);
                native::cam_move_menu(0x37, 0x89);
                nm::belt_carrier_titles_3() = -1;
                nm::belt_carrier_titles_2() = -1;
                nm::belt_carrier_titles_1() = -1;
                nm::belt_carrier_titles() = -1;
                if (nm::menu_context() == 8) {
                    u16 part = nm::story_participant();
                    if (part == 0u) {
                        nm::belt_carrier_superstars() = 0;
                        nm::ref<s8>(nm::addr::belt_carrier_costumes) = 0;
                        nm::belt_carrier_titles() = 0;
                    } else {
                        P<s32> cos_at(nm::addr::match_slot_costumes);
                        P<s32> sup_at(nm::addr::match_slot_superstars);
                        for (s32 j = 0; j < 4; ++j) {
                            u8 belt = *P<u8>(nm::addr::story_cast_belts + (u32)j);
                            if (belt != 0) {
                                native::save_set_belt_carrier(static_cast<s32>(*sup_at), static_cast<s32>(*cos_at), j, (s32)belt - 1);
                            }
                            cos_at += 4;
                            sup_at += 4;
                        }
                    }
                }
                s32 ssk2 = nm::save_screen_kind();
                nm::save_request() = 0;
                out_v0 = ssk2 + 1;
                nm::save_screen_kind() = out_v0;
            }
            break;
        }
        // Sequence 45: winner's scene: cast the winner (or the three men of scene 0x204A), run it, then fade out and leave.
        case 45: {
            s32 ssk = nm::save_screen_kind();
            out_v0 = ssk < 2;
            if (ssk == 1) {
                native::cam_update_scene_view();
                out_v0 = native::gce_wait_scene_command(1);
                if (out_v0 != 0) {
                    s16 pos = nm::victory_scene();
                    u32 res = (u32)native::gce_run_scene_commands((s32)pos);
                    nm::ref<u16>(nm::addr::victory_scene) = (u16)res;
                    nm::front_end_timer() = 0;
                    out_v0 = 2;
                    if ((res << 16) == 0) {
                        nm::save_screen_kind() = 2;
                    }
                }
            } else if (out_v0 == 0) {
                out_v0 = 2;
                if (ssk == 2) {
                    out_v0 = native::chs_step_fade_toward(0xFF, 0x20);
                    if (out_v0 == 0) {
                        native::tfs_stop_tracked_sounds();
                        native::aud_fade_out_all_sounds();
                        out_v0 = -8;
                        nm::front_end_mode() = -8;
                    }
                }
            } else if (ssk == 0) {
                native::crowd_cue(0);
                s16 vs = nm::victory_scene();
                nm::front_end_actor_mode() = 5;
                nm::built_stage() = 0xFF;
                nm::scene_stage() = 0xFF;
                nm::victory_scene_looks() = 1;
                nm::built_stage_cage() = 0;
                nm::stage_pending() = 0;
                nm::ref<s16>(nm::addr::scene_onscreen_mask) = 0;
                nm::save_screen_kind() = 1;
                nm::front_end_timer() = 0;
                nm::save_state() = 0;
                if (vs == 0x204A) {
                    P<s8> ext_p(nm::addr::slot_extras_byte_6);
                    P<u16> sup_p(nm::addr::scene_men_superstars);
                    P<s16> cos_p(nm::addr::scene_men_costumes);
                    P<u16> src_p(nm::addr::victory_scene_entry_3_superstar);
                    for (s32 k = 0; k < 3; ++k) {
                        s32 sr = nm::save_request();
                        *sup_p = *src_p;
                        *cos_p = 3;
                        if ((s32)*P<s16>(sup_p.a) != *P<s32>(nm::addr::match_slot_superstars + (u32)(sr * 4))) {
                            *ext_p = 0;
                        } else {
                            *ext_p = (s8)nm::scene_winner_extras_byte_6();
                        }
                        ext_p += 8;
                        sup_p += 2;
                        cos_p += 2;
                        src_p += 6;
                    }
                    nm::scene_man_3_superstar() = 0;
                    native::media_play_song(0, 0, 0);
                } else {
                    s32 sr_x4 = nm::save_request() * 4;
                    nm::scene_men_superstars() = (s16)*P<s32>(nm::addr::match_slot_superstars + (u32)sr_x4);
                    u16 w_ext = nm::scene_winner_extras_byte_6();
                    s32 mcos = *P<s32>(nm::addr::match_slot_costumes + (u32)sr_x4);
                    nm::scene_man_3_superstar() = 0;
                    nm::scene_man_2_superstar() = 0;
                    nm::scene_man_1_superstar() = 0;
                    nm::ref<s8>(nm::addr::slot_extras_byte_6) = (s8)w_ext;
                    nm::scene_men_costumes() = (s16)mcos;
                }
                s16 pos2 = nm::victory_scene();
                nm::ref<u16>(nm::addr::victory_scene) = (u16)native::gce_run_scene_commands((s32)pos2);
                out_v0 = 1;
                nm::scene_shot() = 1;
            }
            break;
        }
        // Sequence 46: fade out, stop the sounds, advance the story phase and leave the front end.
        case 46:
            native::cam_update_scene_view();
            out_v0 = native::chs_step_fade_toward(0xFF, 0x10);
            if (out_v0 == 0) {
                native::tfs_stop_tracked_sounds();
                native::aud_fade_out_all_sounds();
                u16 sp = nm::story_phase();
                if (sp == 3u) {
                    nm::story_phase() = 4u;
                } else if (sp == 8u) {
                    nm::story_phase() = 9u;
                }
                out_v0 = -8;
                nm::front_end_mode() = -8;
            }
            break;
        }
    }

    native::eng_play_scene_music();
}

// func_801318E0 (team_phase_input)
// Handles input on the team/bracket page. On the team entry row (cursor 0x11) each of the two
// players picks, confirms or cancels a team slot; on entrant rows up/down move within the column;
// on the match row they step between matches or wrap to an entrant. Returns the screen code to
// redraw (0xA), another action code, or -1 when nothing changed.
s32 gla_team_phase_input(s32 action) {
    s32 bcur = nm::bracket_cursor();
    s32 widgets = static_cast<s32>(nm::bracket_widgets());
    s32 ret_val = -1;
    P<void> cur_row(widgets + (bcur * 0x88));

    // Team entry row: one pass per player pad.
    if (bcur == 0x11) {
        s32 out_code = 0xA;
        if (nm::page_word_a() != 0) {
            nm::bracket_entrant_b() = -1;
            nm::bracket_entrant_a() = -1;
        } else {
            s32 offset = 0;
            P<void> row_at = cur_row;
            s32 pad_off = 0;
            s32 row_off = 0;
            for (s32 i = 0; i < 2; ++i) {
                u16 pad = *P<u16>(nm::addr::front_end_pad_repeats + (u32)pad_off);
                s32 pressed_a = (s32)(pad & 0x8000u);
                s32 count = (i == 0) ? (s32)nm::entrant_count() : (s32)nm::mode_number();

                // A: confirm the highlighted slot (or leave when "back" is highlighted).
                if (pressed_a != 0) {
                    s16 v74 = nm::view::MenuRowView(row_at).list_top();
                    bool set_row15_bit2 = false;
                    if (v74 == 5) {
                        nm::view::MenuRowView(row_at).list_top() = -1;
                        set_row15_bit2 = true;
                    } else if (count >= 2 && v74 >= 0) {
                        s16 v78 = nm::view::MenuRowView(row_at).word_78();
                        s32 col = (s32)v78 + offset;
                        if (v78 < 0) {
                            nm::view::MenuRowView(row_at).word_78() = v74;
                            native::hfs_mark_bracket_row(0, (s32)v74 + offset);
                            s16 slot = nm::view::MenuRowView(row_at).list_top();
                            s16 taken = nm::view::MenuRowView(row_at).word_78();
                            nm::view::MenuRowView(row_at).list_top() = (s16)native::rom_step_team_slot((s32)slot, count, (s32)taken, 1);
                            set_row15_bit2 = true;
                        } else {
                            nm::keyboard_grid_column() = col;
                            s32 mwc = (s32)nm::view::MenuRowView(row_at).list_top() + offset;
                            nm::measure_whole_cursor() = mwc;
                            native::hfs_mark_bracket_row(1, mwc);
                        }
                    }
                    if (set_row15_bit2) {
                        P<void> rbase = nm::bracket_widgets() + row_off;
                        nm::view::MenuRowView(rbase)[15].flags() = (u16)(nm::view::MenuRowView(rbase)[15].flags() | 4u);
                    }
                    nm::menu_sound() = 0x402;
                } else if ((pad & 0x4000u) != 0) {
                    // B: release a confirmed slot, or move to "back"; B on "back" leaves with code 0x200.
                    s16 v74 = nm::view::MenuRowView(row_at).list_top();
                    nm::menu_sound() = 0x403;
                    if (v74 == 5) {
                        out_code = 0x200;
                    } else {
                        P<void> rbase;
                        u16 new_flags;
                        if (v74 >= 0 && nm::view::MenuRowView(row_at).word_78() >= 0) {
                            s16 v78 = nm::view::MenuRowView(row_at).word_78();
                            native::hfs_mark_bracket_row(-1, (s32)v78 + offset);
                            u16 old78 = static_cast<u16>(nm::view::MenuRowView(row_at).word_78());
                            nm::view::MenuRowView(row_at).word_78() = -1;
                            nm::view::MenuRowView(row_at).list_top() = (s16)old78;
                            rbase = nm::bracket_widgets() + row_off;
                            new_flags = (u16)(nm::view::MenuRowView(rbase)[15].flags() & 0xFFFBu);
                        } else {
                            nm::view::MenuRowView(row_at).list_top() = 5;
                            rbase = nm::bracket_widgets() + row_off;
                            u16 fl = nm::view::MenuRowView(rbase)[15].flags();
                            nm::menu_sound() = 0x404;
                            new_flags = (u16)(fl & 0xFFFBu);
                        }
                        nm::view::MenuRowView(rbase)[15].word_4a() = (s16)new_flags;
                    }
                } else if (count >= 2) {
                    // Up/down: step to the next free slot.
                    s32 cur_slot = nm::view::MenuRowView(row_at).list_top();
                    if (cur_slot >= 0) {
                        s32 b10 = (s32)(pad & 0x400u);
                        s32 step_dir = 0;
                        if (b10 != 0) {
                            step_dir = 1;
                        } else {
                            s32 b11 = (s32)(pad & 0x800u);
                            if (b11 != 0) {
                                step_dir = -1;
                            }
                        }
                        if (step_dir != 0) {
                            s16 taken = nm::view::MenuRowView(row_at).word_78();
                            cur_slot = native::rom_step_team_slot(cur_slot, count, (s32)taken, step_dir);
                        }
                        if (cur_slot != (s32)nm::view::MenuRowView(row_at).list_top()) {
                            s32 below_6 = 1;
                            if (cur_slot < 0) {
                                cur_slot = 5;
                            } else {
                                s32 ge_cnt = cur_slot >= count;
                                below_6 = cur_slot < 6;
                                if (((cur_slot < 5) & ge_cnt) != 0) {
                                    cur_slot = 5;
                                    below_6 = 1;
                                }
                            }
                            nm::view::MenuRowView(row_at).list_top() = (s16)(cur_slot & -below_6);
                            nm::menu_sound() = 0x404;
                        }
                    }
                }

                // Record which entrant each player now points at.
                if (nm::page_word_a() != 0) {
                    break;
                }
                s16 v74_end = nm::view::MenuRowView(row_at).list_top();
                s32 entrant = (v74_end < 0) ? -1 : ((v74_end == 5) ? (i + 0xA) : ((s32)v74_end + offset));
                offset += 5;
                if (i != 0) {
                    nm::bracket_entrant_b() = (s16)entrant;
                } else {
                    nm::bracket_entrant_a() = (s16)entrant;
                }
                row_at += 2;
                pad_off += 2;
                s32 more = (i + 1) < 2;
                row_off += 0x88;
            }
        }
        // Both players done: push the screen history and run the page action.
        if (nm::view::MenuRowView(cur_row).list_top() < 0 && nm::view::MenuRowView(cur_row).list_count() < 0) {
            native::save_push_screen_history((s32)nm::menu_screen(), (s32)nm::bracket_cursor());
            P<void> rows = nm::bracket_widgets();
            nm::view::MenuRowView(rows).kind_data_s() = 1;
            s32 act_ret = native::gce_tournament_page_action(0x642);
            nm::view::MenuRowView(cur_row).list_count() = 5;
            nm::view::MenuRowView(cur_row).list_top() = 5;
            P<void> r2 = nm::bracket_widgets();
            nm::view::MenuRowView(r2)[15].flags() = (u16)(nm::view::MenuRowView(r2)[15].flags() & 0xFFFBu);
            P<void> r3 = nm::bracket_widgets();
            nm::view::MenuRowView(r3)[16].flags() = (u16)(nm::view::MenuRowView(r3)[16].flags() & 0xFFFBu);
            nm::menu_sound() = 0x402;
            return act_ret;
        }
        return out_code;
    }

    // Entrant rows (row action 0x44B): move within the column, or drop to the bottom row when leaving it.
    s32 def = static_cast<s32>(P<void>(nm::view::MenuRowView(cur_row).def()).a);
    s16 def_action = nm::view::MenuRowDefView(def).action();
    if (def_action == 0x44B) {
        s32 idx = bcur - 1;
        s32 lo = 0;
        s32 hi;
        if (idx < 5) {
            hi = nm::entrant_count();
            nm::view::MenuRowView(widgets).kind_data() = 0u;
        } else {
            s32 mn = nm::mode_number();
            lo = 5;
            nm::view::MenuRowView(widgets).kind_data() = 1u;
            hi = mn + 5;
        }
        s32 next = ((action & 0x800) != 0) ? (idx - 1) : (idx + (((action & 0x400) != 0) ? 1 : 0));
        if (next < lo || next >= hi) {
            nm::bracket_entrant_a() = -1;
            u16 kd = nm::view::MenuRowView(widgets).kind_data();
            ret_val = 0xA;
            nm::menu_sound() = 0x404;
            nm::bracket_cursor() = (s16)(((-(s32)(kd != 0u)) & 0x16) | 0x14);
        } else {
            s16 cur = nm::bracket_cursor();
            s32 ncur = next + 1;
            if (cur != ncur) {
                nm::bracket_entrant_a() = (s16)next;
                nm::bracket_cursor() = (s16)ncur;
                nm::menu_sound() = 0x404;
                ret_val = 0xA;
            }
        }
        return ret_val;
    }

    // Match row (row action 0x44A): wrap into the entrant column, or step to the next match that has both entrants.
    if (def_action != 0x44A) {
        return -1;
    }

    u16 label = nm::view::MenuRowView(cur_row).label();
    s32 b11 = action & 0x800;
    if (label == 0x642u) {
        u16 kd = nm::view::MenuRowView(widgets).kind_data();
        s32 cnt = (kd != 0u) ? (s32)nm::mode_number() : (s32)nm::entrant_count();
        if (cnt >= 2) {
            if ((action & 0x800) != 0) {
                if (nm::view::MenuRowView(widgets).kind_data() != 0u) {
                    nm::bracket_entrant_a() = (s16)(cnt + 4);
                    nm::bracket_cursor() = (s16)(cnt + 5);
                } else {
                    nm::bracket_entrant_a() = (s16)(cnt - 1);
                    nm::bracket_cursor() = (s16)cnt;
                }
                nm::menu_sound() = 0x404;
                return 0xA;
            }
            if ((action & 0x400) != 0) {
                s32 ncur;
                if (nm::view::MenuRowView(widgets).kind_data() != 0u) {
                    nm::bracket_entrant_a() = 5;
                    ncur = 6;
                } else {
                    nm::bracket_entrant_a() = 0;
                    ncur = 1;
                }
                nm::bracket_cursor() = (s16)ncur;
                nm::menu_sound() = 0x404;
                return 0xA;
            }
        }
        return -1;
    }

    s32 match = -1;
    bool step_match = false;
    s32 dir = 1;
    if (b11 != 0) {
        dir = -1;
        step_match = true;
    } else {
        s32 b10 = action & 0x400;
        if (b10 != 0) {
            step_match = true;
        }
    }
    if (step_match) {
        ret_val = 0xA;
        match = native::sls_next_bracket_match_with_entrants(dir);
    }
    if (match >= 0) {
        if (nm::bracket_match() != match) {
            nm::bracket_match() = match;
            s32 off = match * 8;
            nm::bracket_entrant_a() = (s16)*P<s8>(nm::addr::bracket_match_entrant_a + (u32)off);
            nm::menu_sound() = 0x404;
            nm::bracket_entrant_b() = (s16)*P<s8>(nm::addr::bracket_match_entrant_b + (u32)off);
        }
    }
    return ret_val;
}

// func_8013BABC (title_history_action)
// Handles an action on the title history page. Small codes select a title row, confirm it (0xB),
// begin a new reign entry after a title win (0xC), return to the title list (0xD) or save and step
// back (0xE); row label codes 0x62D-0x642 switch tabs, clear the choice, save or confirm. Action 0x7F is ignored.
s32 gla_title_history_action(s32 action) {

    s32 row_base = static_cast<s32>(nm::screen_record_now());
    s32 ret_s5 = 0xB;

    if (action == 0x7F) {
        return ret_s5;
    }

    // Helper: select a title: slide the eight title rows away (keeping the chosen one marked) and bring in the detail row.
    auto do_select_title = [&]() {
        s32 cur_row = row_base;
        nm::title_on_the_line() = action;
        for (s32 j = 0; j < 8; ++j) {
            s16 cur = static_cast<s16>(nm::title_history_screen_cursor());
            s32 layer;
            nm::view::MenuRowView rv(cur_row);
            if (j == cur) {
                u16 fl = rv.flags();
                u16 lbl = rv.label();
                layer = -1;
                s32 nfl = (s32)fl | 8;
                rv.flags() = (u16)nfl;
                rv.label() = (u16)(lbl | 0x80u);
            } else {
                layer = 0;
                s32 nfl = (s32)rv.flags() | 0xA;
                rv.flags() = (u16)nfl;
            }
            native::mn_set_row_layer(cur_row, layer);
            native::menu_start_row_slide(cur_row, 0, 0x10, 0xE0);
            rv.y() = -32.0f;
            cur_row += 0x88;
        }
        native::ctrl_set_title_page_buttons(1);
        s32 rows = static_cast<s32>(nm::screen_record_now());
        nm::view::MenuRowView(rows)[10].label_s() = (s16)(action | 0x7900);
        u16 cur_u = nm::title_history_screen_cursor();
        u16 fl10 = nm::view::MenuRowView(rows)[10].flags();
        nm::view::MenuRowView(rows)[10].byte_56() = (s8)0xFF;
        nm::view::MenuRowView(rows)[10].kind_data() = cur_u;
        nm::view::MenuRowView(rows)[10].flags() = (u16)(fl10 & 0xFFF0u);
        native::menu_start_row_slide(P<void>(rows + 0x550), 3, 0x50, 0xA0);
        s16 cur2 = static_cast<s16>(nm::title_history_screen_cursor());
        s32 rows2 = static_cast<s32>(nm::screen_record_now());
        s32 def2 = static_cast<s32>(P<void>(nm::view::MenuRowView(P<void>(rows2 + (cur2 * 0x88))).def()).a);
        nm::view::MenuRowView(rows)[10].y() = (f32)(s32)*P<s16>(P<void>(def2) + 2);
        nm::title_history_screen_cursor() = 8u;
    };

    // Helper: confirm: either write the edited titles to the save or move to the next page for the chosen title.
    auto do_confirm_title = [&]() -> s32 {
        s32 rows = static_cast<s32>(nm::screen_record_now());
        u16 kd10 = nm::view::MenuRowView(rows)[10].kind_data();
        s32 out_s5;
        if (kd10 == 0x800u) {
            native::ssd_write_titles_to_save();
            s32 rows7 = static_cast<s32>(nm::screen_record_now());
            nm::view::MenuRowView(rows7)[10].kind_data() = 0u;
            P<void> ovl = nm::frame_overlay_rows();
            nm::results_page_moving() = 0;
            s32 nfl = (s32)nm::view::MenuRowView(ovl)[12].flags() | 2;
            nm::view::MenuRowView(ovl)[12].flags() = (u16)nfl;
            s32 mctx = native::ovl_menu_context();
            if (mctx == 3) {
                out_s5 = 2;
            } else {
                out_s5 = 0x464;
                if (mctx == 0xD) {
                    out_s5 = 2;
                }
            }
        } else {
            out_s5 = native::wr_next_page_after_title_choice();
            s16 shc = nm::screen_history_count();
            if (shc > 0) {
                nm::screen_history_count() = (s16)(shc - 1);
            }
        }
        nm::menu_sound() = 0x402;
        return out_s5;
    };

    if (action < 0x80) {
        // Action 0xC: start a reign entry for the match winner (Rumble, tag or singles) and name its holder,
        // using the difficulty name for a CPU winner or opening the name field for a player.
        if (action == 0xC) {
            s32 off52 = nm::title_on_the_line() * 0x34;
            u16 cnt = nm::view::TitleRecordView(nm::addr::title_records + static_cast<u32>(off52)).holder_u();
            native::wr_title_reign_entry(P<void>(off52 + (s32)nm::addr::title_records), (s32)cnt);
            s32 off52_2 = nm::title_on_the_line() * 0x34;
            s32 nreign = (s32)nm::view::TitleRecordView(nm::addr::title_records + static_cast<u32>(off52_2)).holder_u() + 1;
            nm::title_reign_entry() = nreign;
            native::mem_zero_bytes((s32)nm::addr::edited_reign_record, 8);
            s32 mtype = nm::match_type();
            u32 diff_idx = 0xFFFFFFFFu;
            if ((mtype & 0x200) != 0) {
                s32 w_off = nm::winner_slot() * 0x1C;
                s32 ent = *P<s32>(nm::addr::slot_result_entrant + (u32)w_off);
                s32 ord = native::roster_id_to_ord((s32)*P<u16>(nm::addr::entrant_ids + (u32)(ent * 2)));
                s32 ws = nm::winner_slot();
                nm::edited_reign_champion() = (s8)ord;
                s32 ws_off = ws * 0x1C;
                s32 ent2 = *P<s32>(nm::addr::slot_result_entrant + (u32)ws_off);
                nm::edited_reign_partner_costume() = 0;
                nm::edited_reign_partner() = 0;
                nm::edited_reign_costume() = *P<u8>(nm::addr::entrant_costumes + (u32)ent2);
                u8 hum = *P<u8>(nm::addr::slot_result_records + (u32)ws_off);
                if (hum == 0u) {
                    s32 ent3 = *P<s32>(nm::addr::slot_result_entrant + (u32)ws_off);
                    diff_idx = *P<u8>(nm::addr::entrant_difficulty + (u32)ent3);
                }
            } else {
                if ((mtype & 2) != 0) {
                    s32 w_x4 = nm::winner_slot() * 4;
                    s32 ord1 = native::roster_id_to_ord(*P<s32>(nm::addr::match_slot_superstars + (u32)w_x4));
                    s32 ws2 = nm::winner_slot();
                    nm::edited_reign_champion() = (s8)ord1;
                    s32 ord2 = native::roster_id_to_ord(*P<s32>(nm::addr::match_slot_superstar_1 + (u32)(ws2 * 4)));
                    s32 ws3 = nm::winner_slot();
                    nm::edited_reign_partner() = (s8)ord2;
                    s32 w3_x4 = ws3 * 4;
                    nm::edited_reign_costume() = (u8)*P<s32>(nm::addr::match_slot_costumes + (u32)w3_x4);
                    nm::edited_reign_partner_costume() = (s8)*P<s32>(nm::addr::match_slot_costume_1 + (u32)w3_x4);
                } else {
                    s32 w_x4 = nm::winner_slot() * 4;
                    s32 ord1 = native::roster_id_to_ord(*P<s32>(nm::addr::match_slot_superstars + (u32)w_x4));
                    s32 ws4 = nm::winner_slot();
                    nm::edited_reign_champion() = (s8)ord1;
                    s32 cos4 = *P<s32>(nm::addr::match_slot_costumes + (u32)(ws4 * 4));
                    nm::edited_reign_partner_costume() = 0;
                    nm::edited_reign_partner() = 0;
                    nm::edited_reign_costume() = (u8)cos4;
                }
                s32 ws5 = nm::winner_slot();
                s32 ctrl = *P<s32>(nm::addr::match_slot_controllers + (u32)(ws5 * 4));
                if (ctrl == 0) {
                    s32 ws_x2 = ws5 * 2;
                    diff_idx = (u32)(s32)*P<s16>(nm::addr::slot_difficulty + (u32)ws_x2);
                }
            }
            native::mem_zero_bytes((s32)nm::addr::profile_name_buffer, 0xD);
            if ((s32)diff_idx >= 0) {
                s32 txt = native::story_card_text((s32)diff_idx + 0xF12D);
                native::str_copy(P<u8>(nm::addr::profile_name_buffer), txt);
            } else {
                ret_s5 = native::sls_open_field_editor(0x5116);
            }
            return ret_s5;
        }
        s32 below_13 = action < 0xD;
        if (below_13 == 0) {
            // Action 0xD: bring the title list back and restore the cursor.
            if (action == 0xD) {
                s32 cur_row = row_base;
                for (s32 i = 0; i < 8; ++i) {
                    s16 cur = static_cast<s16>(nm::title_history_screen_cursor());
                    nm::view::MenuRowView rv(cur_row);
                    if (i == cur) {
                        u16 lbl = rv.label();
                        u16 fl = rv.flags();
                        s32 nlbl = (s32)(lbl & 0xFF7Fu);
                        rv.label() = (u16)nlbl;
                        rv.flags() = (u16)(fl & 0xFFF7u);
                    } else {
                        u16 lbl = rv.label();
                        if (lbl != 0xFFFFu) {
                            if (native::hfs_title_state((s32)(lbl & 0xFFu), 0) != 0) {
                                rv.flags() = (u16)(static_cast<u16>(rv.flags()) | 4u);
                            }
                            s32 nfl = (s32)(static_cast<u16>(rv.flags()) & 0xFFF5u);
                            rv.flags() = (u16)nfl;
                        }
                    }
                    native::menu_start_row_slide(cur_row, 3, 0x50, 0xA0);
                    cur_row += 0x88;
                }
                nm::view::MenuRowView(cur_row).label_s() = 0x62D;
                P<void> row9(cur_row + 0x88);
                nm::view::MenuRowView(row9).label_s() = 0x62F;
                P<void> row10 = row9 + 0x88;
                native::menu_start_row_slide(P<void>((s32)row10.a), 0, 0x30, 0xC0);
                u16 kd = nm::view::MenuRowView(row10).kind_data();
                s32 rows = static_cast<s32>(nm::screen_record_now());
                s32 def = static_cast<s32>(P<void>(nm::view::MenuRowView(rows)[(s32)kd].def()).a);
                s16 dy = nm::view::MenuRowDefView(def).y();
                u16 kd2 = nm::view::MenuRowView(row10).kind_data();
                nm::view::MenuRowView(row10).y() = (f32)(s32)dy;
                nm::title_history_screen_cursor() = kd2;
                nm::view::MenuRowView(row10).kind_data() = 0u;
                return ret_s5;
            }
            // Action 0xE: save the titles and step back through the screen history.
            if (action != 0xE) {
                do_select_title();
                return ret_s5;
            }
            native::ssd_write_titles_to_save();
            s16 shc = nm::screen_history_count();
            if (shc > 0) {
                s32 shc1 = shc - 1;
                nm::screen_history_count() = (s16)shc1;
                if ((shc1 << 16) > 0) {
                    nm::screen_history_count() = (s16)(shc - 2);
                }
            }
            return 0x200;
        }
        if (action == 0xB) {
            return do_confirm_title();
        }
        do_select_title();
        return ret_s5;
    }

    // Row label actions (0x62D and up).
    s32 below_630 = action < 0x630;
    if (action == 0x62F) {
        s32 out_s5 = native::gta_switch_data_page_tab(0);
        nm::menu_sound() = 0x402;
        return out_s5;
    }
    if (below_630 != 0) {
        if (action == 0x62D) {
            nm::title_on_the_line() = -1;
            nm::title_reign_entry() = -1;
            s32 out_s5 = native::wr_next_page_after_title_choice();
            nm::menu_sound() = 0x402;
            return out_s5;
        }
        if (action == 0x62E) {
            return do_confirm_title();
        }
        do_select_title();
        return ret_s5;
    }
    if (action == 0x633) {
        native::title_save_screen(0x409, 0);
        return ret_s5;
    }
    if (action == 0x642) {
        return do_confirm_title();
    }
    do_select_title();
    return ret_s5;
}

// func_80031D40 (al_envmixer_pull)
// Audio envelope mixer pull: walks the filter's timed parameter list for this frame, mixing the
// samples before each parameter (via the sub-frame helper) and then applying it: start voice (13),
// volume/pan/effect-mix changes (11, 12, 16), pitch (14), stop (15), free voice (0) or pass-through.
// The remainder of the frame is mixed at the end. Returns the advanced command pointer.
s32 gla_al_envmixer_pull(P<void> filter, s32 count, s32 offset, s32 commands) {
    s16 sub_in_off = 0;
    u16 sub_out_off = 0u;

    s32 cmd = commands;
    s32 ctrl = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
    s32 rem = count;
    s32 cur_off = offset;

    // Process every parameter that falls inside this frame, in time order.
    while (ctrl != 0) {
        s32 cl = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
        s32 cl_delta = nm::view::ALParamView(cl).delta();
        s32 step_cnt = cl_delta - cur_off;
        s32 too_far = rem < step_cnt;
        cur_off = cl_delta;
        if (too_far != 0) {
            break;
        }

        s16 ctype = nm::view::ALParamView(cl).type();

        switch (ctype) {
        // Start voice: reset the source, set pitch, and initialise volume, pan and wet/dry amounts.
        case 13: {
            s32 cl3 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
            s16 unity = nm::view::ALParamView(cl3).unity();
            if (unity != 0) {
                native::dispatch_al_filter_param_native((u32)nm::view::ALEnvMixerView(filter).set_param(), filter, 8, 0);
            }
            native::dispatch_al_filter_param_native((u32)nm::view::ALEnvMixerView(filter).set_param(), filter, 5, *P<s32>(P<void>(cl3) + nm::field::ALParam::pitch));

            native::dispatch_al_filter_param_native((u32)nm::view::ALEnvMixerView(filter).set_param(), filter, 9, 0);

            nm::view::ALEnvMixerView(filter).first() = 1;
            nm::view::ALEnvMixerView(filter).delta() = 0;
            nm::view::ALEnvMixerView(filter).segment_end() = nm::view::ALParamView(cl3).samples();
            s32 vol = nm::view::ALParamView(cl3).volume();
            nm::view::ALEnvMixerView(filter).volume() = (s16)((vol * vol) >> 15);
            nm::view::ALEnvMixerView(filter).pan() = (s16)nm::view::ALParamView(cl3).pan();
            s32 fx = (s32)nm::view::ALParamView(cl3).fx_mix();
            nm::view::ALEnvMixerView(filter).dry_amount() = *P<u16>(nm::addr::pan_table + (u32)(fx * 2));
            s32 inv_fx = 0x7F - (s32)nm::view::ALParamView(cl3).fx_mix();
            nm::view::ALEnvMixerView(filter).wet_amount() = *P<u16>(nm::addr::pan_table + (u32)(inv_fx * 2));

            s32 samps = nm::view::ALParamView(cl3).samples();
            if (samps != 0) {
                nm::view::ALEnvMixerView(filter).cvol_l() = 1u;
                nm::view::ALEnvMixerView(filter).cvol_r() = 1u;
            } else {
                s32 pan = nm::view::ALEnvMixerView(filter).pan();
                s32 fv = nm::view::ALEnvMixerView(filter).volume();
                s32 pt1 = *P<s16>(nm::addr::pan_table + (u32)(pan * 2));
                s32 inv_p = 0x7F - (s32)nm::view::ALEnvMixerView(filter).pan();
                nm::view::ALEnvMixerView(filter).cvol_l() = (u16)((fv * pt1) >> 15);
                s32 fv2 = nm::view::ALEnvMixerView(filter).volume();
                s32 pt2 = *P<s16>(nm::addr::pan_table + (u32)(inv_p * 2));
                s32 cr = (fv2 * pt2) >> 15;
                nm::view::ALEnvMixerView(filter).cvol_r() = (u16)cr;
            }
            s32 src = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).source()).a);
            if (src != 0) {
                native::dispatch_al_filter_param_native((u32)nm::view::ALFilterView(src).set_param(), P<void>(src), 7, nm::view::ALParamView(cl3).data());
            }
            break;
        }
        // Volume, pan or effect-mix change: mix up to this point, settle the current ramp, then load the new target.
        case 11:
        case 12:
        case 16: {
            cmd = native::htm_envmixer_pull_sub_frame_host(filter, sub_in_off, sub_out_off, step_cnt, offset, cmd);
            s32 delta = nm::view::ALEnvMixerView(filter).delta();
            s32 below_end = delta < nm::view::ALEnvMixerView(filter).segment_end();
            if (below_end == 0) {
                s32 pan = nm::view::ALEnvMixerView(filter).pan();
                s32 fv = nm::view::ALEnvMixerView(filter).volume();
                s32 pt1 = *P<s16>(nm::addr::pan_table + (u32)(pan * 2));
                s32 inv_p = 0x7F - (s32)nm::view::ALEnvMixerView(filter).pan();
                nm::view::ALEnvMixerView(filter).ltgt() = (u16)((fv * pt1) >> 15);
                s32 fv2 = nm::view::ALEnvMixerView(filter).volume();
                s32 pt2 = *P<s16>(nm::addr::pan_table + (u32)(inv_p * 2));
                s32 seg_end = nm::view::ALEnvMixerView(filter).segment_end();
                nm::view::ALEnvMixerView(filter).rtgt() = (u16)((fv2 * pt2) >> 15);
                u16 lt = static_cast<u16>(nm::view::ALEnvMixerView(filter).ltgt());
                u16 rt = static_cast<u16>(nm::view::ALEnvMixerView(filter).rtgt());
                nm::view::ALEnvMixerView(filter).delta() = seg_end;
                nm::view::ALEnvMixerView(filter).cvol_l() = lt;
                nm::view::ALEnvMixerView(filter).cvol_r() = rt;
            } else {
                s16 lratm = nm::view::ALEnvMixerView(filter).lratm();
                s16 cvl = nm::view::ALEnvMixerView(filter).cvol_l();
                u16 lratl = nm::view::ALEnvMixerView(filter).lratl();
                f32 cvl_f = (f32)cvl;
                f32 gl = native::qcs_al_get_vol(cvl_f, delta, (s32)lratm, (s32)lratl);
                s32 delta2 = nm::view::ALEnvMixerView(filter).delta();
                s16 rratm = nm::view::ALEnvMixerView(filter).rratm();
                u16 rratl = nm::view::ALEnvMixerView(filter).rratl();
                s16 cvr = nm::view::ALEnvMixerView(filter).cvol_r();
                s32 ncvl = LIFT_TRUNC_W_S(gl);
                f32 cvr_f = (f32)cvr;
                nm::view::ALEnvMixerView(filter).cvol_l() = (u16)ncvl;
                s32 ncvr = LIFT_TRUNC_W_S(native::qcs_al_get_vol(cvr_f, delta2, (s32)rratm, (s32)rratl));
                nm::view::ALEnvMixerView(filter).cvol_r() = (u16)ncvr;
            }
            if (nm::view::ALEnvMixerView(filter).cvol_l() == 0) {
                nm::view::ALEnvMixerView(filter).cvol_l() = 1u;
            }
            if (nm::view::ALEnvMixerView(filter).cvol_r() == 0) {
                nm::view::ALEnvMixerView(filter).cvol_r() = 1u;
            }
            s32 cl4 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
            if (nm::view::ALParamView(cl4).type() == 0xC) {
                nm::view::ALEnvMixerView(filter).pan() = (s16)nm::view::ALParamView(cl4).data();
            }
            s32 cl5 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
            if (*P<s16>(P<void>(cl5) + 8) == 0xB) {
                s32 cl6 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
                nm::view::ALEnvMixerView(filter).delta() = 0;
                s32 d = *P<s32>(P<void>(cl6) + 0xC);
                s32 cl7 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
                nm::view::ALEnvMixerView(filter).volume() = (s16)((d * d) >> 15);
                nm::view::ALEnvMixerView(filter).segment_end() = *P<s32>(P<void>(cl7) + 0x10);
            }
            s32 cl8 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
            s16 t8 = nm::view::ALParamView(cl8).type();
            if (t8 == 0x10) {
                s32 d8 = nm::view::ALParamView(cl8).data();
                s32 cl9 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
                nm::view::ALEnvMixerView(filter).dry_amount() = *P<u16>(nm::addr::pan_table + (u32)(d8 * 2));
                s32 inv_d = 0x7F - *P<s32>(P<void>(cl9) + 0xC);
                u16 pt5 = *P<u16>(nm::addr::pan_table + (u32)(inv_d * 2));
                nm::view::ALEnvMixerView(filter).wet_amount() = pt5;
            }
            nm::view::ALEnvMixerView(filter).first() = 1;
            break;
        }
        // Pitch change and stop, then free-voice and pass-through parameters.
        case 14: {
            s32 cl10 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
            s16 unity = *P<s16>(P<void>(cl10) + 0xA);
            if (unity != 0) {
                native::dispatch_al_filter_param_native((u32)nm::view::ALEnvMixerView(filter).set_param(), filter, 8, 0);
            }
            native::dispatch_al_filter_param_native((u32)nm::view::ALEnvMixerView(filter).set_param(), filter, 5, *P<s32>(P<void>(cl10) + 0xC));

            native::dispatch_al_filter_param_native((u32)nm::view::ALEnvMixerView(filter).set_param(), filter, 9, 0);
            break;
        }
        case 15: {
            cmd = native::htm_envmixer_pull_sub_frame_host(filter, sub_in_off, sub_out_off, step_cnt, offset, cmd);
            native::dispatch_al_filter_param_native((u32)nm::view::ALEnvMixerView(filter).set_param(), filter, 4, 0);
            break;
        }
        case 0: {
            s32 cl11 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
            s32 synth = nm::al_globals();
            s32 d11 = *P<s32>(P<void>(cl11) + 0xC);
            *P<s32>(P<void>(d11) + 0xD8) = 0;
            s32 voice = *P<s32>(P<void>(cl11) + 0xC);
            native::aud_free_physical_voice(synth, voice);
            break;
        }
        default: {
            cmd = native::htm_envmixer_pull_sub_frame_host(filter, sub_in_off, sub_out_off, step_cnt, offset, cmd);
            s32 cl12 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
            native::dispatch_al_filter_param_native((u32)nm::view::ALEnvMixerView(filter).set_param(), filter, (s32)nm::view::ALParamView(cl12).type(), nm::view::ALParamView(cl12).data());
            break;
        }
        }

        // Unlink and free the handled parameter.
        s32 cl13 = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
        rem -= step_cnt;
        u32 cur1a = sub_out_off;
        s32 nxt = *P<s32>(P<void>(cl13));
        s32 step_x2 = step_cnt * 2;
        s32 n1a = (s32)cur1a + step_x2;
        sub_out_off = (u16)n1a;
        nm::view::ALEnvMixerView(filter).ctrl_list() = P<void>(nxt);        if (nxt == 0) {
            nm::view::ALEnvMixerView(filter).ctrl_tail() = P<void>(0);        }
        native::sh_free_param(P<M2C_UNK>((u32)cl13));
        ctrl = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_list()).a);
    }

    // Mix whatever is left of the frame.
    s32 final_cmd = native::htm_envmixer_pull_sub_frame_host(filter, sub_in_off, sub_out_off, rem, offset, cmd);
    s32 delta3 = nm::view::ALEnvMixerView(filter).delta();
    s32 seg_end2 = nm::view::ALEnvMixerView(filter).segment_end();
    s32 end_lt = seg_end2 < delta3;
    if (end_lt != 0) {
        nm::view::ALEnvMixerView(filter).delta() = seg_end2;
    }
    return final_cmd;
}

// func_801269DC (pick_grab_outcome)
// Decides what happens when `grabber` catches `man` in a grapple attempt: nothing (returns 0), a
// corner or apron grapple, a double-team hold with the partner, a reversal by the man, or a normal
// grapple chosen by position (returns 1 when a grapple begins).
s32 gla_pick_grab_outcome(s32 grabber, s32 man) {
    if (native::hiac_is_active()) {
        const s32 gslot = static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(grabber).slot()));
        const s32 mslot = static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(man).slot()));
        if (!native::hiac_same_plane(gslot, mslot)) {
            return 0;
        }
    }
    s32 rel = native::qcs_relative_facing_flags(grabber, man);
    // Note a grab from behind, take spirit from a guarding man, and bail out for men who cannot be grabbed.
    if ((rel & 8) != 0) {
        nm::view::WrestlerView(grabber).grab_flags() = nm::view::WrestlerView(grabber).grab_flags() | 0x80;
    }
    if (nm::view::WrestlerView(man).state() == 0x1B) {
        native::crowd_add_to_spirit(man, -0xA);
    }
    u16 f80 = nm::view::WrestlerView(man).flags_80();
    if ((f80 & 8u) != 0) {
        return 0;
    }
    if ((f80 & 0xC0u) != 0 && (f80 & 0x200u) == 0) {
        return 0;
    }
    if ((nm::view::WrestlerView(man).state_bits_f6() & 5u) != 0) {
        return 0;
    }
    native::cfg_release_held_object(man, 0);

    // Helper: grapple a man seated or leaning in the corner.
    auto do_corner_grab = [&]() -> s32 {
        if ((nm::view::WrestlerView(grabber).area_bits() & 1u) != 0 && (nm::view::WrestlerView(grabber).grab_flags() & 0x40) == 0) {
            nm::view::WrestlerView(grabber).grab_flags() = ((nm::view::WrestlerView(man).turnbuckle_bits() & 2u) != 0) ? 0x08000000 : 0;
            native::awa_set_pair_states(grabber, 0x88, man, 0x89);
            return 1;
        }
        return 0;
    };

    if ((nm::view::WrestlerView(man).turnbuckle_bits() & 0xFu) != 0) {
        return do_corner_grab();
    }

    s32 st2 = nm::view::WrestlerView(man).state();
    if (st2 == 0x95) {
        if (nm::view::WrestlerView(man).phase() == 3) {
            return do_corner_grab();
        }
    }
    if ((nm::view::WrestlerView(man).flags_80() & 1u) == 0) {
        s32 in_range = (u32)(st2 - 0x79) < 5u;
        if (in_range != 0) {
            return do_corner_grab();
        }
    }

    // Flag-8 grabs: a plain front hold, or the three-man double-team when the partner already has him.
    s32 gflags = nm::view::WrestlerView(grabber).grab_flags();
    if ((gflags & 8) != 0) {
        if ((gflags & 0x80) == 0) {
            s32 b12 = gflags & 0x1000;
            if (b12 == 0) {
                native::awa_set_pair_states(grabber, 0x5B, man, 0x5C);
                return 1;
            }
            s32 pslot = nm::view::WrestlerView(grabber).partner_slot();
            P<void> pw(nm::addr::wrestler_records + (u32)(pslot * 0x358));
            if (nm::view::WrestlerView(pw).state() == 0x50 && nm::view::WrestlerView(pw).phase() == 4) {
                native::wh_set_state_letting_go(grabber, 0x83);
                native::wh_set_state_letting_go((s32)pw.a, 0x84);
                native::wh_set_state_letting_go(man, 0x85);
                nm::view::WrestlerView(grabber).flags_80() = (u16)(nm::view::WrestlerView(grabber).flags_80() | 1u);
                nm::view::WrestlerView(pw).flags_80() = (u16)(nm::view::WrestlerView(pw).flags_80() | 1u);
                nm::view::WrestlerView(man).flags_80() = (u16)(nm::view::WrestlerView(man).flags_80() | 1u);
                nm::view::WrestlerView(grabber).flags_88() = (u16)(nm::view::WrestlerView(grabber).flags_88() | 6u);
                nm::view::WrestlerView(pw).flags_88() = (u16)(nm::view::WrestlerView(pw).flags_88() | 2u);
                nm::view::WrestlerView(man).flags_88() = (u16)(nm::view::WrestlerView(man).flags_88() | 2u);
                nm::view::WrestlerView(grabber).team_partner_slot() = (s32)nm::view::WrestlerView(pw).slot();
                nm::view::WrestlerView(grabber).team_man_slot() = (s32)nm::view::WrestlerView(man).slot();
                nm::view::WrestlerView(grabber).target_slot() = (s32)nm::view::WrestlerView(man).slot();
                nm::view::WrestlerView(pw).target_slot() = (s32)nm::view::WrestlerView(man).slot();
                nm::view::WrestlerView(pw).partner_slot() = (s32)nm::view::WrestlerView(grabber).slot();
                nm::view::WrestlerView(man).target_slot() = (s32)nm::view::WrestlerView(grabber).slot();
                nm::view::WrestlerView(man).link_slot() = (s32)nm::view::WrestlerView(grabber).slot();
                nm::view::WrestlerView(man).partner_slot() = (s32)nm::view::WrestlerView(pw).slot();
                return 1;
            }
        }
        return 0;
    }

    // Helper: final resolution by the man's state: no grapple, a ground hold, a double-team or a positional grapple.
    auto do_state_resolution = [&](s32 st6, bool from_block53) -> s32 {
        if (!from_block53) {
            st6 = nm::view::WrestlerView(man).state();
            if (st6 != 0x52) {
                if ((nm::view::WrestlerView(man).flags_80() & 1u) != 0) {
                    return 0;
                }
                st6 = nm::view::WrestlerView(man).state();
            }
        } else {
        }

        if (st6 == 0x81) {
            return 0;
        }
        if (st6 == 0x34) {
            if (((nm::view::WrestlerView(grabber).area_bits() & nm::view::WrestlerView(man).area_bits()) & 1u) != 0) {
                s32 p3 = (s32)nm::view::WrestlerView(man).posture() & 8;
                if (p3 != 0) {
                    native::awa_set_pair_states(grabber, 0x40, man, 0x41);
                }
            }
            return 0;
        }
        if (st6 == 0x52 && (nm::view::WrestlerView(man).grab_flags() & 0x200000) != 0) {
            return 0;
        }

        if ((nm::view::WrestlerView(grabber).area_bits() & 4u) != 0 && (nm::view::WrestlerView(man).area_bits() & 2u) != 0) {
            bool skip_early = (nm::view::WrestlerView(man).state() == 0x52);
            if (!skip_early) {
                s32 gf7 = nm::view::WrestlerView(grabber).grab_flags();
                s32 b6 = gf7 & 0x40;
                if (b6 != 0) {
                    skip_early = true;
                }
            }
            if (!skip_early) {
                native::gam_start_grapple_by_place(grabber, man);
                return 1;
            }
        }

        s32 cf0 = (s32)nm::view::WrestlerView(grabber).control_flags() & 1;
        if (cf0 == 0) {
            s32 gf8 = nm::view::WrestlerView(grabber).grab_flags();
            s32 b6 = gf8 & 0x40;
            if (b6 == 0 && native::qcs_try_join_double_team(grabber, man) != 0) {
                return 1;
            }
        }
        if (nm::view::WrestlerView(man).state() != 0x52) {
            native::gam_start_grapple_by_place(grabber, man);
            return 1;
        }
        return 0;
    };

    if ((nm::view::WrestlerView(man).control_flags() & 1u) != 0) {
        return do_state_resolution(0, false);
    }

    // Front grab on a free man: he may counter it (states 0x6C/0x6D) if his reversal input is in time.
    bool do_block40 = ((gflags & 0x80) != 0);
    if (!do_block40) {
        s32 st4 = nm::view::WrestlerView(man).state();
        if (st4 == 0x6B) {
            if (((nm::view::WrestlerView(grabber).area_bits() & nm::view::WrestlerView(man).area_bits()) & 0x3C5u) != 0) {
                if (nm::view::WrestlerView(man).slide_steps() <= 4) {
                    s32 b6 = gflags & 0x40;
                    if (b6 != 0) {
                        native::awa_set_pair_states(man, 0x5B, grabber, 0x5C);
                        native::gameplay_wrestler_set_move(man, (s32)nm::view::WrestlerView(man).slot(), 0x5A);
                    } else {
                        native::awa_set_pair_states(man, 0x6C, grabber, 0x6D);
                    }
                }
            }
            return 0;
        }
        if (st4 == 0x52 || native::gwm_track_reversal_buttons(man, 0, 0, 3) == 0) {
            do_block40 = true;
        } else {
            native::awa_set_pair_states(man, 0x6C, grabber, 0x6D);
            return 0;
        }
    }

    // Otherwise check for a simultaneous grab or a late reversal, then resolve.
    if (do_block40) {
        s32 cf0 = (s32)nm::view::WrestlerView(man).control_flags() & 1;
        if (cf0 == 0) {
            s32 gf3 = nm::view::WrestlerView(grabber).grab_flags();
            s32 c0 = gf3 & 0xC0;
            if (c0 == 0) {
                if (((nm::view::WrestlerView(grabber).area_bits() & nm::view::WrestlerView(man).area_bits()) & 0x3C5u) != 0) {
                    if (nm::view::WrestlerView(man).state() == 0x50) {
                        if (nm::view::WrestlerView(man).phase() == 4) {
                            if (nm::view::WrestlerView(man).anim_frame() < 3) {
                                s32 ngf = gf3 | 0x200000;
                                nm::view::WrestlerView(grabber).grab_flags() = ngf;
                                native::gam_start_grapple_by_place(grabber, man);
                                return 1;
                            }
                        }
                    }
                    if (native::gwm_track_reversal_buttons(man, 0, 0, 4) != 0) {
                        s32 st6 = nm::view::WrestlerView(man).state();
                        if (st6 != 0x52) {
                            s32 ngf = nm::view::WrestlerView(grabber).grab_flags() | 0x200000;
                            nm::view::WrestlerView(grabber).grab_flags() = ngf;
                            native::gam_start_grapple_by_place(grabber, man);
                            return 1;
                        }
                        return do_state_resolution(st6, true);
                    }
                } else {
                }
            }
        }
        return do_state_resolution(0, false);
    }
    return 0;
}

// func_8012D408 (set_up_move_preview)
// Places the editor's preview actors for a move category and sub-type: one, two or three actors
// at fixed positions and facings with the stance, movement or partner animation that suits the
// category (ring centre, corner, apron, ropes and so on). Category -1 and unknown categories clear the preview.
void gla_set_up_move_preview(s32 category, u32 sub, s32 extra, P<void> editor) {
    P<void> actors(nm::view::EditorStateView(editor).actors());
    nm::view::SceneActorView(actors).anim_change() = 0;
    nm::view::SceneActorView(actors)[1].anim_change() = 0;
    nm::view::SceneActorView(actors)[2].anim_change() = 0;

    // Helpers: the stance animation for the edited style, clear all three actors, and place one or two actors.
    auto stand_file = [&]() -> s32 {
        return (s32)(s16)nm_arg<s32>(native::menu_preview_stand_file((s32)nm::view::EditorStateView(editor).stand_style()));
    };
    auto clear_all = [&](s32 a2) {
        native::menu_place_preview_actor(P<void>((s32)editor.a), 0, a2, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        native::menu_place_preview_actor(P<void>((s32)editor.a), 1, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        native::menu_place_preview_actor(P<void>((s32)editor.a), 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        nm::ref<u32>(nm::addr::preview_actor_count) = 0u;
    };
    auto place_single = [&](s32 x_bits, f32 y_val, s32 z_bits, s32 facing, s32 anim) {
        native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, nm_arg<f32>(x_bits), y_val, nm_arg<f32>(z_bits), facing, anim);
        native::menu_place_preview_actor(P<void>((s32)editor.a), 1, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        native::menu_place_preview_actor(P<void>((s32)editor.a), 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        nm::ref<u32>(nm::addr::preview_actor_count) = 1u;
    };
    auto place_second = [&](f32 x_val, f32 y_val, s32 z_bits, s32 facing, s32 anim) {
        native::menu_place_preview_actor(P<void>((s32)editor.a), 1, 0x1C, x_val, y_val, nm_arg<f32>(z_bits), facing, anim);
        native::menu_place_preview_actor(P<void>((s32)editor.a), 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
        nm::ref<u32>(nm::addr::preview_actor_count) = 2u;
    };

    // One case per move category; `sub` and `extra` pick the exact staging.
    switch (category) {
    case -1:
        clear_all(0x1C);
        return;
    case 0:
        native::cam_update_edit();
        switch (sub) {
        case 0:
        case 1:
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -36.75f, 90.0f, 0.0f, 0x400, 0x2E81);
            place_second(36.75f, 90.0f, 0, -0x400, 0x2E82);
            return;
        case 2:
        case 3:
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -26.75f, 90.0f, 0.0f, 0x400, 0x2E85);
            place_second(26.75f, 90.0f, 0, 0x400, 0x2E86);
            return;
        case 4:
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 26.75f, 90.0f, 0.0f, 0x400, 0x2E86);
            place_second(-26.75f, 90.0f, 0, 0x400, 0x2E85);
            return;
        default:
            return;
        }
    case 1:
        native::cam_update_edit();
        switch (sub) {
        case 0:
        case 1:
        case 4:
            place_single(0, 90.0f, 0, 0x400, stand_file());
            return;
        case 2:
            place_single(0, 90.0f, 0, 0x400, 0x2F8B);
            return;
        case 3:
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -50.25f, 90.0f, 0.0f, 0x400, static_cast<u16>(stand_file()));
            place_second(50.25f, 90.0f, 0, -0x400, stand_file());
            return;
        default:
            return;
        }
    case 2: {
        native::cam_update_edit();
        s32 anim = (s32)(s16)native::menu_preview_movement_file((s32)nm::view::EditorStateView(editor).stand_style());
        place_single(gla_f32_bits(-180.0f), 90.0f, 0, 0x400, anim);
        return;
    }
    case 3:
        native::cam_update_edit();
        if (sub == 0u) {
            if (extra == 5) {
                native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -65.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
                place_second(65.0f, 90.0f, 0, -0x400, 0x324E);
            } else {
                native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -65.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
                place_second(65.0f, 90.0f, 0, 0x400, 0x324D);
            }
        } else if (sub == 1u) {
            if (extra == 3) {
                native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -75.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
                place_second(75.0f, 90.0f, 0, 0x400, 0x324E);
            } else {
                native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -75.0f, 90.0f, 0.0f, 0x400, 0x2F8B);
                place_second(75.0f, 90.0f, 0, -0x400, 0x324D);
            }
        } else if (sub == 2u) {
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 0.0f, 90.0f, 0.0f, 0x400, static_cast<u16>(stand_file()));
            native::menu_place_preview_actor(P<void>((s32)editor.a), 1, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
            native::menu_place_preview_actor(P<void>((s32)editor.a), 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
            nm::ref<u32>(nm::addr::preview_actor_count) = 1u;
        }
        return;
    case 4:
        native::cam_update_edit();
        switch (sub) {
        case 0:
        case 1:
        case 2:
        case 8:
            place_single(gla_f32_bits(140.0f), 90.0f, gla_f32_bits(140.0f), 0x200, stand_file());
            return;
        case 7:
            place_single(gla_f32_bits(178.0f), 90.0f, gla_f32_bits(178.0f), 0x200, stand_file());
            return;
        case 3:
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 153.5f, 90.0f, 157.2f, 0x200, 0x2E89);
            place_second(203.8f, 90.0f, gla_f32_bits(206.7f), -0x600, 0x2E8A);
            return;
        case 4:
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 178.0f, 90.0f, 178.5f, 0x200, 0x2E8D);
            place_second(199.4f, 90.0f, gla_f32_bits(199.7f), 0x200, 0x2E8E);
            return;
        case 5:
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 165.0f, 90.0f, 165.0f, 0x200, static_cast<u16>(stand_file()));
            place_second(230.0f, 90.0f, gla_f32_bits(230.0f), -0x600, 0x2F3C);
            return;
        case 6: {
            f32 z_val = (extra == 1 || extra == 4) ? -230.0f : 230.0f;
            place_single(gla_f32_bits(230.0f), 90.0f, gla_f32_bits(z_val), -0x600, 0x2F3C);
            return;
        }
        default:
            return;
        }
    case 5:
        native::cam_update_edit();
        if (sub == 0u) {
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 190.7f, 90.0f, 0.0f, 0x400, 0x2E91);
            place_second(265.0f, 90.0f, 0, -0x400, 0x2E92);
        } else if ((s32)sub >= 0 && (s32)sub < 5) {
            place_single(gla_f32_bits(200.0f), 90.0f, 0, 0x400, stand_file());
        }
        return;
    case 6:
        native::cam_update_edit();
        if (sub == 1u) {
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 265.0f, 90.0f, 0.0f, -0x400, 0x2E95);
            place_second(190.7f, 90.0f, 0, 0x400, 0x2E96);
        } else if (sub == 0u || ((s32)sub >= 2 && (s32)sub < 5)) {
            place_single(gla_f32_bits(265.0f), 90.0f, 0, -0x400, 0x2DE1);
        }
        return;
    case 7:
        native::cam_update_edit();
        if (sub == 0u) {
            place_single(0, 90.0f, 0, 0x400, stand_file());
        } else if (sub == 1u) {
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -35.0f, 90.0f, 0.0f, 0x400, static_cast<u16>(stand_file()));
            s32 anim2 = (s32)(s16)native::menu_preview_movement_file((s32)nm::view::EditorStateView(editor).stand_style());
            place_second(35.0f, 90.0f, 0, -0x400, anim2);
        }
        return;
    case 8:
        native::cam_update_edit();
        switch (sub) {
        case 0:
        case 1:
        case 3:
        case 4:
            place_single(0, 90.0f, 0, 0x800, stand_file());
            return;
        case 2:
            place_single(0, 90.0f, 0, 0x800, 0x2F8B);
            return;
        default:
            return;
        }
    case 9:
        native::cam_update_edit();
        if (sub == 0u) {
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, -50.0f, 90.0f, 60.0f, 0x555, static_cast<u16>(stand_file()));
            native::menu_place_preview_actor(P<void>((s32)editor.a), 1, 0x1C, -50.0f, 90.0f, -60.0f, 0x2AA, static_cast<u16>(stand_file()));
            native::menu_place_preview_actor(P<void>((s32)editor.a), 2, 0x1C, 50.0f, 90.0f, 0.0f, -0x400, 0x310C);
            nm::ref<u32>(nm::addr::preview_actor_count) = 3u;
        } else if (sub == 1u) {
            if (extra == 0) {
                native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 230.0f, 90.0f, 230.0f, -0x600, 0x2F3C);
            } else if (extra == 1) {
                native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 230.0f, 90.0f, -230.0f, -0x600, 0x2F3C);
            } else if (extra == 2) {
                native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 265.0f, 90.0f, 0.0f, -0x400, 0x2DE1);
            } else {
                return;
            }
            native::menu_place_preview_actor(P<void>((s32)editor.a), 1, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
            native::menu_place_preview_actor(P<void>((s32)editor.a), 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
            nm::ref<u32>(nm::addr::preview_actor_count) = sub;
        } else if (sub == 2u) {
            native::menu_place_preview_actor(P<void>((s32)editor.a), 0, 0x1C, 0.0f, 90.0f, 0.0f, 0x800, 0x316E);
            native::menu_place_preview_actor(P<void>((s32)editor.a), 1, 0x1C, 0.0f, 90.0f, -5.0f, 0x800, 0x316D);
            native::menu_place_preview_actor(P<void>((s32)editor.a), 2, 0, 0.0f, 0.0f, 0.0f, 0, 0x3089);
            nm::ref<u32>(nm::addr::preview_actor_count) = sub;
        }
        return;
    default:
        clear_all(0);
        return;
    }
}

// Host-string variant of gla_make_text_and_picture_widget.
void gla_make_text_and_picture_widget_host(s32 pool, s32 index, s32 widget_x, s32 widget_y, s32 text_size, s32 text_height, const u8* text, u32 flags, s32 box_x, s32 box_y, s32 box_width, s32 box_height, u16 picture_file, u16 palette_file, s32 parent, s32 after) {
    s32 length = static_cast<s32>(std::strlen(reinterpret_cast<const char*>(text)));
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    // Link into the widget tree.
    if (parent != -1) {
        s32 parent_w = native::pmc_menu_widget_pointer(pool, parent);
        if (parent_w == 0) {
            return;
        }
        native::menu_add_widget_child(parent_w, widget);
    } else if (after != -1) {
        s32 after_w = native::pmc_menu_widget_pointer(pool, after);
        if (after_w == 0) {
            return;
        }
        native::menu_append_widget_sibling(after_w, widget);
    }

    // Reset the widget and make sure it has room for four picture vertices plus four per character.
    P<void> w(widget);
    P<void> draw_obj = nm::view::WidgetView(w).draw_object();
    nm::view::WidgetView(w).mode() = (s8)0x80;
    nm::view::WidgetView(w).effects() = 0;
    if (draw_obj != P<void>(0u)) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;
    }
    P<void> dl = nm::view::WidgetView(w).display_list();
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    s32 vtx_needed = (length * 4) + 4;
    if (nm::view::WidgetView(w).vertex_count() < vtx_needed) {
        s32 old_v = nm::view::WidgetView(w).vertices();
        if (old_v != 0) {
            native::mem_heap_free(old_v);
            nm::view::WidgetView(w).vertices() = 0;
        }
        nm::view::WidgetView(w).vertex_count() = (s8)vtx_needed;
        nm::view::WidgetView(w).vertices() = native::mem_heap_alloc((s32)(vtx_needed << 24) >> 20);
    }

    // Placement matrix, then the picture and its palette.
    nm::view::WidgetView(w).scale_x() = 1.0f;
    s32 sx_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(w).scale_x()));
    nm::view::WidgetView(w).unknown_21() = 1;
    nm::view::WidgetView(w).x() = (f32)widget_x;
    nm::view::WidgetView(w).y() = (f32)widget_y;
    nm::view::WidgetView(w).angle() = 0.0f;
    nm::view::WidgetView(w).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(w).x(), nm::view::WidgetView(w).y(), nm::view::WidgetView(w).angle(), nm_arg<f32>(sx_bits), nm::view::WidgetView(w).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));

    s32 handle = widget + 0xE4;
    native::sls_release_widget_picture(handle);
    nm::view::WidgetView(w).picture_file() = picture_file;
    nm::view::WidgetView(w).palette_file() = palette_file;
    native::glc_get_widget_picture((s32)(s16)picture_file, (s32)(s16)palette_file, handle, 0);

    P<void> pic = nm::view::WidgetView(w).picture();
    s32 pb0 = nm::view::ColourRgb8View(pic).r();
    s32 pb1 = nm::view::ColourRgb8View(pic).g();
    s32 pb2 = nm::view::ColourRgb8View(pic).b();
    s32 pw = pb0 + 1;
    s32 ph = pb1 + 1;
    s16 s_max = (s16)(pw << 5);
    s16 t_max = (s16)(ph << 5);

    // Picture quad corners around the box centre.
    s32 half_w = box_width >> 1;
    s32 half_h = box_height >> 1;
    s16 left = (s16)(box_x - half_w);
    s16 right = (s16)(half_w + box_x);
    s16 top = (s16)(box_y - half_h);
    s16 bottom = (s16)(half_h + box_y);

    auto write_vtx = [&](s32 idx_v, s16 vx, s16 vy, s16 vs, s16 vt) {
        P<void> vp(nm::view::WidgetView(w).vertices() + (idx_v * 0x10));
        nm::view::VertexView(vp).x() = vx;
        nm::view::VertexView(vp).y() = vy;
        nm::view::VertexView(vp).z() = 0;
        nm::view::VertexView(vp).flag() = 0;
        nm::view::VertexView(vp).s() = vs;
        nm::view::VertexView(vp).t() = vt;
        nm::view::VertexView(vp).r() = (s8)0xFF;
        nm::view::VertexView(vp).g() = (s8)0xFF;
        nm::view::VertexView(vp).b() = (s8)0xFF;
        nm::view::VertexView(vp).a_() = 0;
    };
    write_vtx(0, left, top, 0, 0);
    write_vtx(1, right, top, s_max, 0);
    write_vtx(2, left, bottom, 0, t_max);
    write_vtx(3, right, bottom, s_max, t_max);

    // Display list: render setup, palette load, texture load (8-bit or 4-bit by the picture's type byte), then the quad.
    P<void> dl2 = nm::view::WidgetView(w).display_list();
    s32 verts2 = nm::view::WidgetView(w).vertices();
    nm::view::GfxView(dl2)[0].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(dl2)[0].w1() = 0;
    nm::view::GfxView(dl2)[1].w0() = (s32)0xFA000000u;
    nm::view::GfxView(dl2)[1].w1() = 1;
    nm::view::GfxView(dl2)[2].w0() = (s32)0xFC40C281u;
    nm::view::GfxView(dl2)[2].w1() = (s32)0xFF87F7FBu;
    nm::view::GfxView(dl2)[3].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(dl2)[3].w1() = 0x504240;
    nm::view::GfxView(dl2)[4].w0() = (s32)0xE3001001u;
    nm::view::GfxView(dl2)[4].w1() = 0x8000;

    nm::view::GfxView(dl2)[5].w0() = (s32)0xFD100000u;
    nm::view::GfxView(dl2)[5].w1() = (s32)((u32)nm::view::WidgetView(w).palette() - 0x80000000u);
    nm::view::GfxView(dl2)[6].w0() = (s32)0xE8000000u;
    nm::view::GfxView(dl2)[6].w1() = 0;
    nm::view::GfxView(dl2)[7].w0() = (s32)0xF5000100u;
    nm::view::GfxView(dl2)[7].w1() = 0x07000000;
    nm::view::GfxView(dl2)[8].w0() = (s32)0xE6000000u;
    nm::view::GfxView(dl2)[8].w1() = 0;
    nm::view::GfxView(dl2)[9].w0() = (s32)0xF0000000u;
    nm::view::GfxView(dl2)[10].w0() = (s32)0xE7000000u;
    nm::view::GfxView(dl2)[10].w1() = 0;
    nm::view::GfxView(dl2)[11].w0() = (s32)0xFD500000u;
    nm::view::GfxView(dl2)[11].w1() = (s32)(static_cast<u32>(P<void>(nm::view::WidgetView(w).picture()).a) - 0x80000000u + 0x8u);
    nm::view::GfxView(dl2)[12].w0() = (s32)0xF5500000u;
    nm::view::GfxView(dl2)[12].w1() = 0x07080200;
    nm::view::GfxView(dl2)[13].w0() = (s32)0xE6000000u;
    nm::view::GfxView(dl2)[13].w1() = 0;
    nm::view::GfxView(dl2)[14].w0() = (s32)0xF3000000u;
    nm::view::GfxView(dl2)[15].w0() = (s32)0xE7000000u;
    nm::view::GfxView(dl2)[15].w1() = 0;

    u32 line_bits;
    u32 set_tile_word;
    if (pb2 == 1) {
        nm::view::GfxView(dl2)[9].w1() = 0x073FC000;
        s32 w_rnd = (pw < 0) ? (pw + 7) : pw;
        s32 rwords = w_rnd >> 3;
        s32 num = (rwords > 0) ? (rwords + 0x7FF) : 0x800;
        s32 last_t = (((pw * ph) + 1) >> 1) - 1;
        if (last_t >= 0x800) {
            last_t = 0x7FF;
        }
        s32 dxt = ((rwords > 0) ? LIFT_DIV(num, rwords) : num) & 0xFFF;
        nm::view::GfxView(dl2)[14].w1() = (s32)(((last_t & 0xFFF) << 12) | 0x07000000 | dxt);
        line_bits = ((u32)(pw + 7) >> 3) << 9;
        set_tile_word = 0xF5480000u;
    } else {
        nm::view::GfxView(dl2)[9].w1() = 0x0703C000;
        s32 w_rnd = (pw < 0) ? (pw + 0xF) : pw;
        s32 rwords = w_rnd >> 4;
        s32 num = (rwords > 0) ? (rwords + 0x7FF) : 0x800;
        s32 last_t = (((pw * ph) + 3) >> 2) - 1;
        if (last_t >= 0x800) {
            last_t = 0x7FF;
        }
        s32 dxt = ((rwords > 0) ? LIFT_DIV(num, rwords) : num) & 0xFFF;
        nm::view::GfxView(dl2)[14].w1() = (s32)(((last_t & 0xFFF) << 12) | 0x07000000 | dxt);
        line_bits = ((u32)((pw >> 1) + 7) >> 3) << 9;
        set_tile_word = 0xF5400000u;
    }

    P<void> g9 = dl2 + 0x80;
    P<void> g10 = dl2 + 0x88;
    P<void> g11 = dl2 + 0x90;
    P<void> g7 = dl2 + 0x98;
    P<void> g8 = dl2 + 0xA0;
    nm::view::Span2iView(g9).start() = (s32)(line_bits | set_tile_word);
    nm::view::Span2iView(g9).end() = 0x80200;
    nm::view::GfxView(g10).w0() = (s32)0xF2000000u;
    nm::view::GfxView(g10).w1() = (s32)(((((pw - 1) * 4) & 0xFFF) << 12) | (((ph - 1) * 4) & 0xFFF));
    nm::view::GfxView(g11).w0() = 0x01004008;
    nm::view::GfxView(g11).w1() = native::os_virtual_to_physical(nm::view::WidgetView(w).vertices());
    nm::view::GfxView(g7).w0() = 0x06000402;
    nm::view::GfxView(g7).w1() = 0x20406;
    nm::view::GfxView(g8).w0() = (s32)0xE7000000u;
    nm::view::GfxView(g8).w1() = 0;

    nm::view::WidgetView(w).display_list() = g8 + 8;
    nm::view::WidgetView(w).vertices() = nm::view::WidgetView(w).vertices() + 0x40;

    // Text: build the glyph quads, limit the width (140, 100 or 64 by flags) and centre when flag 4 is set.
    s32 len2 = static_cast<s32>(std::strlen(reinterpret_cast<const char*>(text)));
    if (len2 == 0) {
        return;
    }
    if ((flags & 2u) != 0) {
        text_size = LIFT_DIV(text_size, len2);
    }
    s32 prop = (s32)(((flags >> 13) ^ 1u) & 1u);
    s32 tw = ((flags & 0x1000u) != 0)
                 ? native::cfg_build_big_font_text_host(P<void>(widget + 8), text_size, text_height, text, prop)
                 : native::cfg_build_small_font_text_host(P<void>(widget + 8), text_size, text_height, text, prop);
    if (tw == -1) {
        return;
    }

    auto scale_text_x = [&](f32 target_w) {
        s32 v = nm::view::WidgetView(w).vertices();
        if ((nm::view::WidgetView(w).vertex_count() - 4) > 0) {
            for (s32 i = 0; i < (nm::view::WidgetView(w).vertex_count() - 4); ++i) {
                s16 vx = *P<s16>(P<void>(v));
                *P<s16>(P<void>(v)) = (s16)LIFT_TRUNC_W_S((f32)vx * (target_w / (f32)tw));
                v += 0x10;
            }
        }
    };

    s32 tw_below_101 = tw < 0x65;
    if (((flags >> 7) & 1u) != 0 && tw >= 0x8D) {
        scale_text_x(140.0f);
        tw = 0x8C;
        tw_below_101 = 0;
    }
    if (((flags >> 5) & 1u) != 0 && tw_below_101 == 0) {
        scale_text_x(100.0f);
        tw = 0x64;
    }
    if (((flags >> 6) & 1u) != 0 && tw >= 0x41) {
        scale_text_x(64.0f);
        tw = 0x40;
    }

    s32 half_tw = tw >> 1;
    if ((flags & 4u) != 0) {
        s32 v4 = nm::view::WidgetView(w).vertices();
        if (((flags >> 4) & 1u) != 0 && half_tw >= 0x29) {
            half_tw = 0x28;
        }
        if ((nm::view::WidgetView(w).vertex_count() - 4) > 0) {
            P<u16> vy(v4 + 2);
            for (s32 k = 0; k < (nm::view::WidgetView(w).vertex_count() - 4); ++k) {
                *P<u16>(P<void>(v4)) = (u16)(*P<u16>(P<void>(v4)) - (u16)half_tw);
                *vy = (u16)(*vy - (u16)(text_height >> 1));
                v4 += 0x10;
                vy += 0x10;
            }
        }
    }

    nm::view::WidgetView(w).vertices() = verts2;
    nm::view::WidgetView(w).display_list() = dl2;
}

// func_8013B0D8 (make_text_and_picture_widget)
// Builds a menu widget that shows a picture in a box with a line of text over it. It links the widget
// under `parent` or after a sibling, sizes the vertex buffer, loads the picture/palette, writes the
// picture quad and its display list, then builds the text glyphs (small or big font by flag 0x1000)
// and squeezes and centres them according to the flag bits.
void gla_make_text_and_picture_widget(s32 pool, s32 index, s32 widget_x, s32 widget_y, s32 text_size, s32 text_height, s32 text, u32 flags, s32 box_x, s32 box_y, s32 box_width, s32 box_height, u16 picture_file, u16 palette_file, s32 parent, s32 after) {
    s32 length = native::str_length(text);
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    // Link into the widget tree.
    if (parent != -1) {
        s32 parent_w = native::pmc_menu_widget_pointer(pool, parent);
        if (parent_w == 0) {
            return;
        }
        native::menu_add_widget_child(parent_w, widget);
    } else if (after != -1) {
        s32 after_w = native::pmc_menu_widget_pointer(pool, after);
        if (after_w == 0) {
            return;
        }
        native::menu_append_widget_sibling(after_w, widget);
    }

    // Reset the widget and make sure it has room for four picture vertices plus four per character.
    P<void> w(widget);
    P<void> draw_obj = nm::view::WidgetView(w).draw_object();
    nm::view::WidgetView(w).mode() = (s8)0x80;
    nm::view::WidgetView(w).effects() = 0;
    if (draw_obj != P<void>(0u)) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    P<void> dl = nm::view::WidgetView(w).display_list();
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    s32 vtx_needed = (length * 4) + 4;
    if (nm::view::WidgetView(w).vertex_count() < vtx_needed) {
        s32 old_v = nm::view::WidgetView(w).vertices();
        if (old_v != 0) {
            native::mem_heap_free(old_v);
            nm::view::WidgetView(w).vertices() = 0;
        }
        nm::view::WidgetView(w).vertex_count() = (s8)vtx_needed;
        nm::view::WidgetView(w).vertices() = native::mem_heap_alloc((s32)(vtx_needed << 24) >> 20);
    }

    // Placement matrix, then the picture and its palette.
    nm::view::WidgetView(w).scale_x() = 1.0f;
    s32 sx_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(w).scale_x()));
    nm::view::WidgetView(w).unknown_21() = 1;
    nm::view::WidgetView(w).x() = (f32)widget_x;
    nm::view::WidgetView(w).y() = (f32)widget_y;
    nm::view::WidgetView(w).angle() = 0.0f;    nm::view::WidgetView(w).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(w).x(), nm::view::WidgetView(w).y(), nm::view::WidgetView(w).angle(), nm_arg<f32>(sx_bits), nm::view::WidgetView(w).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));

    s32 handle = widget + 0xE4;
    native::sls_release_widget_picture(handle);
    nm::view::WidgetView(w).picture_file() = picture_file;
    nm::view::WidgetView(w).palette_file() = palette_file;
    native::glc_get_widget_picture((s32)(s16)picture_file, (s32)(s16)palette_file, handle, 0);

    P<void> pic = nm::view::WidgetView(w).picture();
    s32 pb0 = nm::view::ColourRgb8View(pic).r();
    s32 pb1 = nm::view::ColourRgb8View(pic).g();
    s32 pb2 = nm::view::ColourRgb8View(pic).b();
    s32 pw = pb0 + 1;
    s32 ph = pb1 + 1;
    s16 s_max = (s16)(pw << 5);
    s16 t_max = (s16)(ph << 5);

    // Picture quad corners around the box centre.
    s32 half_w = box_width >> 1;
    s32 half_h = box_height >> 1;
    s16 left = (s16)(box_x - half_w);
    s16 right = (s16)(half_w + box_x);
    s16 top = (s16)(box_y - half_h);
    s16 bottom = (s16)(half_h + box_y);

    auto write_vtx = [&](s32 idx_v, s16 vx, s16 vy, s16 vs, s16 vt) {
        P<void> vp(nm::view::WidgetView(w).vertices() + (idx_v * 0x10));
        nm::view::VertexView(vp).x() = vx;
        nm::view::VertexView(vp).y() = vy;
        nm::view::VertexView(vp).z() = 0;
        nm::view::VertexView(vp).flag() = 0;
        nm::view::VertexView(vp).s() = vs;
        nm::view::VertexView(vp).t() = vt;
        nm::view::VertexView(vp).r() = (s8)0xFF;
        nm::view::VertexView(vp).g() = (s8)0xFF;
        nm::view::VertexView(vp).b() = (s8)0xFF;
        nm::view::VertexView(vp).a_() = 0;
    };
    write_vtx(0, left, top, 0, 0);
    write_vtx(1, right, top, s_max, 0);
    write_vtx(2, left, bottom, 0, t_max);
    write_vtx(3, right, bottom, s_max, t_max);

    // Display list: render setup, palette load, texture load (8-bit or 4-bit by the picture's type byte), then the quad.
    P<void> dl2 = nm::view::WidgetView(w).display_list();
    s32 verts2 = nm::view::WidgetView(w).vertices();
    nm::view::GfxView(dl2)[0].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(dl2)[0].w1() = 0;
    nm::view::GfxView(dl2)[1].w0() = (s32)0xFA000000u;
    nm::view::GfxView(dl2)[1].w1() = 1;
    nm::view::GfxView(dl2)[2].w0() = (s32)0xFC40C281u;
    nm::view::GfxView(dl2)[2].w1() = (s32)0xFF87F7FBu;
    nm::view::GfxView(dl2)[3].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(dl2)[3].w1() = 0x504240;
    nm::view::GfxView(dl2)[4].w0() = (s32)0xE3001001u;
    nm::view::GfxView(dl2)[4].w1() = 0x8000;

    nm::view::GfxView(dl2)[5].w0() = (s32)0xFD100000u;
    nm::view::GfxView(dl2)[5].w1() = (s32)((u32)nm::view::WidgetView(w).palette() - 0x80000000u);
    nm::view::GfxView(dl2)[6].w0() = (s32)0xE8000000u;
    nm::view::GfxView(dl2)[6].w1() = 0;
    nm::view::GfxView(dl2)[7].w0() = (s32)0xF5000100u;
    nm::view::GfxView(dl2)[7].w1() = 0x07000000;
    nm::view::GfxView(dl2)[8].w0() = (s32)0xE6000000u;
    nm::view::GfxView(dl2)[8].w1() = 0;
    nm::view::GfxView(dl2)[9].w0() = (s32)0xF0000000u;
    nm::view::GfxView(dl2)[10].w0() = (s32)0xE7000000u;
    nm::view::GfxView(dl2)[10].w1() = 0;
    nm::view::GfxView(dl2)[11].w0() = (s32)0xFD500000u;
    nm::view::GfxView(dl2)[11].w1() = (s32)(static_cast<u32>(P<void>(nm::view::WidgetView(w).picture()).a) - 0x80000000u + 0x8u);
    nm::view::GfxView(dl2)[12].w0() = (s32)0xF5500000u;
    nm::view::GfxView(dl2)[12].w1() = 0x07080200;
    nm::view::GfxView(dl2)[13].w0() = (s32)0xE6000000u;
    nm::view::GfxView(dl2)[13].w1() = 0;
    nm::view::GfxView(dl2)[14].w0() = (s32)0xF3000000u;
    nm::view::GfxView(dl2)[15].w0() = (s32)0xE7000000u;
    nm::view::GfxView(dl2)[15].w1() = 0;

    u32 line_bits;
    u32 set_tile_word;
    if (pb2 == 1) {
        nm::view::GfxView(dl2)[9].w1() = 0x073FC000;
        s32 w_rnd = (pw < 0) ? (pw + 7) : pw;
        s32 rwords = w_rnd >> 3;
        s32 num = (rwords > 0) ? (rwords + 0x7FF) : 0x800;
        s32 last_t = (((pw * ph) + 1) >> 1) - 1;
        if (last_t >= 0x800) {
            last_t = 0x7FF;
        }
        s32 dxt = ((rwords > 0) ? LIFT_DIV(num, rwords) : num) & 0xFFF;
        nm::view::GfxView(dl2)[14].w1() = (s32)(((last_t & 0xFFF) << 12) | 0x07000000 | dxt);
        line_bits = ((u32)(pw + 7) >> 3) << 9;
        set_tile_word = 0xF5480000u;
    } else {
        nm::view::GfxView(dl2)[9].w1() = 0x0703C000;
        s32 w_rnd = (pw < 0) ? (pw + 0xF) : pw;
        s32 rwords = w_rnd >> 4;
        s32 num = (rwords > 0) ? (rwords + 0x7FF) : 0x800;
        s32 last_t = (((pw * ph) + 3) >> 2) - 1;
        if (last_t >= 0x800) {
            last_t = 0x7FF;
        }
        s32 dxt = ((rwords > 0) ? LIFT_DIV(num, rwords) : num) & 0xFFF;
        nm::view::GfxView(dl2)[14].w1() = (s32)(((last_t & 0xFFF) << 12) | 0x07000000 | dxt);
        line_bits = ((u32)((pw >> 1) + 7) >> 3) << 9;
        set_tile_word = 0xF5400000u;
    }

    P<void> g9 = dl2 + 0x80;
    P<void> g10 = dl2 + 0x88;
    P<void> g11 = dl2 + 0x90;
    P<void> g7 = dl2 + 0x98;
    P<void> g8 = dl2 + 0xA0;
    nm::view::Span2iView(g9).start() = (s32)(line_bits | set_tile_word);
    nm::view::Span2iView(g9).end() = 0x80200;
    nm::view::GfxView(g10).w0() = (s32)0xF2000000u;
    nm::view::GfxView(g10).w1() = (s32)(((((pw - 1) * 4) & 0xFFF) << 12) | (((ph - 1) * 4) & 0xFFF));
    nm::view::GfxView(g11).w0() = 0x01004008;
    nm::view::GfxView(g11).w1() = native::os_virtual_to_physical(nm::view::WidgetView(w).vertices());
    nm::view::GfxView(g7).w0() = 0x06000402;
    nm::view::GfxView(g7).w1() = 0x20406;
    nm::view::GfxView(g8).w0() = (s32)0xE7000000u;
    nm::view::GfxView(g8).w1() = 0;

    nm::view::WidgetView(w).display_list() = g8 + 8;
    nm::view::WidgetView(w).vertices() = nm::view::WidgetView(w).vertices() + 0x40;

    // Text: build the glyph quads, limit the width (140, 100 or 64 by flags) and centre when flag 4 is set.
    s32 len2 = native::str_length(text);
    if (len2 == 0) {
        return;
    }
    if ((flags & 2u) != 0) {
        text_size = LIFT_DIV(text_size, len2);
    }
    s32 prop = (s32)(((flags >> 13) ^ 1u) & 1u);
    s32 tw = ((flags & 0x1000u) != 0)
                 ? native::cfg_build_big_font_text(P<void>(widget + 8), text_size, text_height, text, prop)
                 : native::cfg_build_small_font_text(P<void>(widget + 8), text_size, text_height, text, prop);
    if (tw == -1) {
        return;
    }

    auto scale_text_x = [&](f32 target_w) {
        s32 v = nm::view::WidgetView(w).vertices();
        if ((nm::view::WidgetView(w).vertex_count() - 4) > 0) {
            for (s32 i = 0; i < (nm::view::WidgetView(w).vertex_count() - 4); ++i) {
                s16 vx = *P<s16>(P<void>(v));
                *P<s16>(P<void>(v)) = (s16)LIFT_TRUNC_W_S((f32)vx * (target_w / (f32)tw));
                v += 0x10;
            }
        }
    };

    s32 tw_below_101 = tw < 0x65;
    if (((flags >> 7) & 1u) != 0 && tw >= 0x8D) {
        scale_text_x(140.0f);
        tw = 0x8C;
        tw_below_101 = 0;
    }
    if (((flags >> 5) & 1u) != 0 && tw_below_101 == 0) {
        scale_text_x(100.0f);
        tw = 0x64;
    }
    if (((flags >> 6) & 1u) != 0 && tw >= 0x41) {
        scale_text_x(64.0f);
        tw = 0x40;
    }

    s32 half_tw = tw >> 1;
    if ((flags & 4u) != 0) {
        s32 v4 = nm::view::WidgetView(w).vertices();
        if (((flags >> 4) & 1u) != 0 && half_tw >= 0x29) {
            half_tw = 0x28;
        }
        if ((nm::view::WidgetView(w).vertex_count() - 4) > 0) {
            P<u16> vy(v4 + 2);
            for (s32 k = 0; k < (nm::view::WidgetView(w).vertex_count() - 4); ++k) {
                *P<u16>(P<void>(v4)) = (u16)(*P<u16>(P<void>(v4)) - (u16)half_tw);
                *vy = (u16)(*vy - (u16)(text_height >> 1));
                v4 += 0x10;
                vy += 0x10;
            }
        }
    }

    nm::view::WidgetView(w).vertices() = verts2;
    nm::view::WidgetView(w).display_list() = dl2;
}

// func_80145060 (set_up_scroll_list)
// Sets up a scroll list from a spec (item count, visible rows, position, row builder): copies the
// spec, clamps the rows and cursor, positions the window so the cursor is visible, builds each
// visible row through the row builder callback, and creates or removes the scroll bar and arrows.
void gla_set_up_scroll_list_host(const u32 spec[13]) {
    s32 w4 = static_cast<s32>(spec[1]);
    if (w4 <= 0) {
        return;
    }
    s32 w0 = static_cast<s32>(spec[0]);
    if (w0 <= 0) {
        return;
    }

    native::misc_wait_for_graphics_thread();
    for (s32 s = 5; s >= 0; --s) {
        *P<s8>(nm::addr::scroll_list_row_locks + (u32)s) = 0;
    }

    // Copy the spec and clamp the row count and starting cursor.
    for (u32 k = 0; k < 13u; ++k) {
        *P<u32>(nm::addr::scroll_list_items + k * 4u) = spec[k];
    }

    if (nm::scroll_list_rows() >= 6) {
        nm::scroll_list_rows() = 5;
    }
    s32 rows = nm::scroll_list_rows();
    s32 items = nm::scroll_list_items();
    if (items < rows) {
        nm::scroll_list_rows() = items;
    }
    s32 start_cur = nm::scroll_list_start_cursor();
    nm::scroll_list_cursor() = start_cur;
    if (start_cur < 0) {
        nm::scroll_list_cursor() = 0;
    } else {
        s32 past = (items - 1) < start_cur;
        if (past != 0) {
            nm::scroll_list_cursor() = 0;
        }
    }

    // Find the window (top/bottom) that contains the cursor, leaving one row above it when possible.
    s32 items2 = nm::scroll_list_items();
    s32 rows2 = nm::scroll_list_rows();
    s32 cur = nm::scroll_list_cursor();
    s32 items_m1 = items2 - 1;
    s32 last_top = items2 - rows2;
    nm::scroll_list_top() = last_top;
    nm::scroll_list_bottom() = items_m1;
    s32 before_top = cur < last_top;
    s32 past_end = items_m1 < cur;
    if (before_top == 0) {
    }
    if (before_top != 0 || past_end != 0) {
        for (;;) {
            s32 top = nm::scroll_list_top() - 1;
            s32 bot = nm::scroll_list_bottom() - 1;
            s32 c2 = nm::scroll_list_cursor();
            nm::scroll_list_top() = top;
            nm::scroll_list_bottom() = bot;
            s32 above = c2 < top;
            s32 again = bot < c2;
            if (above != 0) {
                continue;
            }
            if (again == 0) {
                break;
            }
        }
    }

    s32 top2 = nm::scroll_list_top();
    if (top2 > 0) {
        s32 c3 = nm::scroll_list_cursor();
        if (c3 == top2) {
            nm::scroll_list_top() = c3 - 1;
            nm::scroll_list_bottom() = nm::scroll_list_bottom() - 1;
        }
    }

    // Build and glide in each visible row; hide the unused row widgets and mark the selected row.
    s32 rows3 = nm::scroll_list_rows();
    s32 i = 0;
    s32 glide_frames = 0xA;
    f32 glide_y = 0.0f;
    if (rows3 > 0) {
        P<void> lf(nm::addr::scroll_list_rows + 0x2Cu);
        do {
            s32 top3 = nm::scroll_list_top();
            u32 row_builder_fn = (u32)nm::scroll_list_row_builder();
            s32 lock_val = native::dispatch_scroll_list_row_builder(row_builder_fn, i, top3 + i, *P<s32>(lf - 4));
            *P<s8>(nm::addr::scroll_list_row_locks + (u32)i) = (s8)lock_val;
            s32 a = *P<s32>(lf - 0x28);
            s32 b = *P<s32>(lf - 0x24);
            native::gwm_menu_widget_command(2, i, 4, a, b, 1);

            native::gwm_menu_widget_command(2, i, 0x10, glide_frames, 0, 1);

            native::gwm_widget_glide_by(2, i, glide_frames, 0.0f, glide_y, 1);

            f32 gy = glide_y;
            s32 step_y = *P<s32>(lf - 0x1C);
            i += 1;
            s32 more = i < *P<s32>(lf - 0x2C);
            glide_y = gy + (f32)step_y;
            if (more == 0) {
                break;
            }
        } while (true);
    }

    s32 i_lt_6 = i < 6;
    if (i_lt_6 != 0) {
        do {
            native::gwm_menu_widget_command(2, i, 0, 0x80, 0, 1);
            i += 1;
            s32 again = i < 6;
            if (again == 0) {
                break;
            }
        } while (true);
    }

    for (s32 j = 0; j < 5; ++j) {
        s32 rel_cur = nm::scroll_list_cursor() - nm::scroll_list_top();
        u32 lock_b = *P<u8>(nm::addr::scroll_list_row_locks + (u32)j);
        s32 sel = (j == rel_cur) ? 1 : 0;
        native::gwm_menu_widget_command(2, j, 0x23, sel, (s32)lock_b, 1);
    }

    // More items than rows: create the bar, thumb and the two arrow widgets; otherwise remove them.
    s32 rows4 = nm::scroll_list_rows();
    s32 tot_items = nm::scroll_list_items();
    nm::scroll_list_ring_offset() = 0;
    s32 ovf = rows4 < tot_items;
    nm::scroll_list_overflows() = (s8)ovf;
    s32 ovf_b = ovf & 0xFF;
    if (ovf_b != 0) {
        s32 rows_m1 = rows4 - 1;
        if (nm::scroll_list_bar_y() == 0) {
            s32 lw10 = *P<s32>(nm::addr::scroll_list_row_step);
            s32 lw08 = nm::scroll_list_y();
            nm::scroll_list_bar_y() = LIFT_TRUNC_W_S((f32)rows_m1 * ((f32)lw10 * 0.5f)) + lw08;
        }
        if (nm::scroll_list_bar_track_length() == 0) {
            nm::scroll_list_bar_track_length() = *P<s32>(nm::addr::scroll_list_row_step) * rows_m1;
        }
        s32 bx = nm::scroll_list_bar_x();
        s32 by = nm::scroll_list_bar_y();
        s32 bw = nm::scroll_list_bar_width();
        s32 bh = nm::scroll_list_bar_track_length();
        native::gla_make_picture_part_widget(2, 0x13, bx, by, bw, bh, 0x49E0, 0x49DF, 0x20, 0, 0x30, 0x10, -1, -1, 0);

        native::gwm_menu_widget_command(2, 0x13, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(2, 0x13, 0xA, 0, 0, 0);

        f32 thumb_h = ((f32)nm::scroll_list_bar_track_length() * (f32)nm::scroll_list_rows()) / (f32)nm::scroll_list_items();
        if (thumb_h < 2.0f) {
            thumb_h = 2.0f;
        }
        s32 bw2 = nm::scroll_list_bar_width();
        native::gla_make_picture_part_widget(2, 0x12, 0, 0, LIFT_TRUNC_W_S((f32)bw2 * 0.9f), LIFT_TRUNC_W_S(thumb_h), 0x49E0, 0x49DF, 0x10, 0, 0x20, 0x10, -1, -1, 0);

        native::gwm_menu_widget_command(2, 0x12, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(2, 0x12, 0xA, -0x64, 0, 0);

        s32 x2 = nm::scroll_list_bar_x();
        s32 h24 = nm::scroll_list_bar_track_length();
        s32 bw3 = nm::scroll_list_bar_width();
        s32 y1c = nm::scroll_list_bar_y();
        s32 bh3 = nm::scroll_list_bar_width();
        s32 half_span = (h24 + bw3) >> 1;
        s32 y2 = (y1c - half_span) - 1;
        native::gla_make_picture_widget(2, 0x14, x2, y2, bw3, bh3, 0x49B3, 0x49B2, -1, -1, 0x1000);

        s32 x3 = nm::scroll_list_bar_x();
        s32 y1c_2 = nm::scroll_list_bar_y();
        s32 bw4 = nm::scroll_list_bar_width();
        s32 bh4 = nm::scroll_list_bar_width();
        s32 y3 = y1c_2 + half_span;
        native::gla_make_picture_widget(2, 0x15, x3, y3, bw4, bh4, 0x49B3, 0x49B2, -1, -1, 0x1000);

        native::gwm_menu_widget_command(2, 0x14, 5, 0xB4, 0, 0);
        native::gwm_menu_widget_command(2, 0x14, 0x28, 0, 0, 0);
        native::gwm_menu_widget_command(2, 0x15, 0x28, 0, 0, 0);
        native::gea_update_scroll_list_arrows();
    } else {
        native::gwm_menu_widget_command(2, 0x13, 0x12, 0xA, 0, 0);
        native::gwm_menu_widget_command(2, 0x12, 0x12, 0xA, 0, 0);
        native::gwm_menu_widget_command(2, 0x14, 0x12, 0xA, 0, 0);
        native::gwm_menu_widget_command(2, 0x15, 0x12, 0xA, 0, 0);
    }

    nm::scroll_list_repeat_delay() = 0xC;
}

void gla_set_up_scroll_list(P<s32> list_spec) {
    if (nm::view::ScrollListConfigView(list_spec).rows() <= 0 ||
        nm::view::ScrollListConfigView(list_spec).items() <= 0) {
        return;
    }
    u32 spec[13];
    for (u32 k = 0; k < 13u; ++k) {
        spec[k] = *P<u32>(list_spec.a + k * 4u);
    }
    gla_set_up_scroll_list_host(spec);
}

// func_800FF5CC (ai_plan_13_14_attack_rising_target_by_kind)
// CPU plans 13 and 14 (attack a rising target with a running move): lines up along the target's
// row or column, runs at the ropes, rebounds and, when in range, presses the attack built for the
// plan; while running it may instead guard or dodge an attack and falls back to plan 0x77.
void gla_ai_plan_13_14_attack_rising_target_by_kind(void) {
    s32 ai8 = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai8).plan_step());
    s32 step_x4 = (s32)(plan_step * 4u);
    if (plan_step >= 7u) {
        return;
    }

    // Helpers: advance the plan step, and hold the buttons built earlier.
    auto inc_plan_step = [&](s32 ai) {
        s32 nps = nm::view::AiRecordView(ai).plan_step() + 1;
        nm::view::AiRecordView(ai).plan_step() = nps;
    };
    auto hold_built = [&](s32 ai) {
        u16 bb = nm::view::AiRecordView(ai).built_buttons();
        nm::view::AiRecordView(ai).buttons_held() = bb;
    };

    switch (plan_step) {
    // Step 0: pick the rope side behind the target; if there is no room first step away for a moment.
    case 0: {
        s32 ai9 = nm::ref<s32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(P<void>(ai9)).plan_distance() = 0.0f;        s32 ang = native::math_angle_to((s32)nm::addr::ai_target_x, (s32)nm::addr::ai_own_x);
        s32 quad = native::math_angle_quadrant(ang);
        f64 lim = nm::f64_170_29();
        nm::view::AiRecordView(nm::ai_record_now()).plan_step_count() = quad;
        f32 dist = native::math_distance_to_rope_side(quad, (s32)nm::addr::ai_target_x);
        if (lim < (f64)dist) {
            s32 ai10 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ai10).step_counter() = 0;
            nm::view::AiRecordView(ai10).plan_step() = 2u;
        } else {
            s32 ai = nm::ref<s32>(nm::addr::ai_record_now);
            s32 psc = nm::view::AiRecordView(ai).plan_step_count();
            nm::view::AiRecordView(ai).step_counter() = 0xF;
            s32 psc_x4 = psc * 4;
            f32 dist2 = native::math_distance_to_rope_side(*P<s32>(nm::addr::ai_rising_attack_rope_sides + (u32)psc_x4), (s32)nm::addr::ai_target_x);
            if (lim < (f64)dist2) {
                s32 ai4 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 psc2 = nm::view::AiRecordView(ai4).plan_step_count();
                P<void> w3 = nm::ai_wrestler_now();
                u16 btn = *P<u16>(nm::addr::ai_quadrant_stick_buttons + (u32)(psc2 * 2));
                nm::view::AiRecordView(ai4).built_buttons() = btn;
                if ((btn & nm::view::WrestlerView(w3).apron_stick_bits()) != 0u) {
                    s32 psc3 = nm::view::AiRecordView(ai4).plan_step_count();
                    nm::view::AiRecordView(ai4).step_counter() = 0x2D;
                    nm::view::AiRecordView(ai4).built_buttons() = *P<u16>(nm::addr::ai_quadrant_stick_buttons + (u32)((psc3 ^ 2) * 2));
                }
            } else {
                s32 ai5 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 psc4 = nm::view::AiRecordView(ai5).plan_step_count();
                P<void> w4 = nm::ai_wrestler_now();
                u16 btn = *P<u16>(nm::addr::ai_rising_attack_spot_sticks + (u32)(psc4 * 2));
                nm::view::AiRecordView(ai5).built_buttons() = btn;
                if ((btn & nm::view::WrestlerView(w4).apron_stick_bits()) != 0u) {
                    s32 psc5 = nm::view::AiRecordView(ai5).plan_step_count();
                    nm::view::AiRecordView(ai5).step_counter() = 0x2D;
                    nm::view::AiRecordView(ai5).built_buttons() = *P<u16>(nm::addr::ai_quadrant_stick_buttons + (u32)((psc5 ^ 2) * 2));
                }
            }
            s32 ai11 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ai11).plan_step() = 1;
        }
        break;
    }
    // Step 1: hold the step-away direction for a short count, then start over.
    case 1: {
        s32 ai6 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own = nm::view::AiRecordView(ai6).own_situation();
        if (own != 1) {
            native::ai_set_plan(0);
        } else {
            s32 cnt = nm::view::AiRecordView(ai6).step_counter() - 1;
            nm::view::AiRecordView(ai6).step_counter() = cnt;
            if (cnt > 0) {
                hold_built(ai6);
            } else {
                nm::view::AiRecordView(ai6).plan_step() = 0;
            }
        }
        break;
    }
    // Steps 2-3: walk until level with the target on the other axis, then start the run and build the attack buttons.
    case 2: {
        s32 ai12 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own = nm::view::AiRecordView(ai12).own_situation();
        if (own != 1) {
            native::ai_set_plan(0);
            break;
        }
        s32 psc = nm::view::AiRecordView(ai12).plan_step_count();
        if (psc >= 2) {
        }
        if (psc == 0 || psc == 2) {
            if (nm::ai_target_x() < nm::ai_own_x()) {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x200u;
            } else {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x100;
            }
        } else if (psc == 1 || psc == 3) {
            if (nm::ai_target_z() < nm::ai_own_z()) {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x400u;
            } else {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x800;
            }
        }
        inc_plan_step(nm::ref<s32>(nm::addr::ai_record_now));
        break;
    }
    case 3: {
        s32 ai13 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own = nm::view::AiRecordView(ai13).own_situation();
        if (own != 1) {
            native::ai_set_plan(0);
            break;
        }
        s32 psc = nm::view::AiRecordView(ai13).plan_step_count();
        s32 below2 = psc < 2;
        if (psc != 1 && below2 == 0) {
        }
        f32 diff = (psc == 0 || psc == 2)
                       ? (nm::ai_own_x() - nm::ai_target_x())
                       : (nm::ai_own_z() - nm::ai_target_z());
        f32 mag = native::misc_abs_float(diff);
        if ((f64)mag < nm::f64_15_2()) {
            s32 ai7 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 psc8 = nm::view::AiRecordView(ai7).plan_step_count();
            u16 sbits = *P<u16>(nm::addr::side_stick_bits + (u32)(psc8 * 2));
            s32 plan = nm::view::AiRecordView(ai7).plan();
            nm::view::AiRecordView(ai7).buttons_held() = (s16)(sbits | 4u);
            f32 pdist;
            u32 bbtn;
            if (plan == 0xD) {
                pdist = *P<f32>(P<void>(nm::view::AiRecordView(ai7).level_values()) + 0x28);
                bbtn = 0x4000u;
            } else {
                pdist = *P<f32>(P<void>(nm::view::AiRecordView(ai7).level_values()) + 0x30);
                bbtn = 0xC000u;
            }
            nm::view::AiRecordView(ai7).built_buttons() = (u16)bbtn;
            nm::view::AiRecordView(ai7).plan_distance() = pdist;
            inc_plan_step(nm::ref<s32>(nm::addr::ai_record_now));
        } else {
            hold_built(nm::ref<s32>(nm::addr::ai_record_now));
        }
        break;
    }
    // Steps 4-5: wait for the rope rebound and the run back.
    case 4: {
        s32 ai15 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own = nm::view::AiRecordView(ai15).own_situation();
        if (own == 4) {
            inc_plan_step(ai15);
        } else if (own != 2) {
            native::ai_set_plan(0);
        }
        break;
    }
    case 5: {
        s32 ai15 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own = nm::view::AiRecordView(ai15).own_situation();
        if (own == 2) {
            inc_plan_step(ai15);
        } else if (own != 4) {
            native::ai_set_plan(0);
        }
        break;
    }
    // Step 6: running at the target: guard on a skill roll if he strikes or grabs, otherwise attack when within range.
    case 6: {
        s32 ai2 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own = nm::view::AiRecordView(ai2).own_situation();
        s32 below5 = own < 5;
        if (own == 4) {
            native::ai_set_plan(0x77);
            break;
        }
        if (below5 == 0) {
            if (own != 5 && own != 8) {
                native::ai_set_plan(0);
            }
            break;
        }
        if (own != 2) {
            native::ai_set_plan(0);
            break;
        }
        P<void> w2 = nm::ai_wrestler_now();
        s32 ph = nm::view::WrestlerView(w2).phase();
        if (ph != own) {
            break;
        }

        bool do_range = true;
        if ((f64)nm::view::AiRecordView(ai2).estimate_of_68() < nm::f64_170_30()) {
            if (native::core_chance_in_1000(nm::view::AiRecordView(ai2).skill_chance()) != 0) {
                s32 ai3 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 ts = nm::view::AiRecordView(ai3).target_situation();
                if (ts == 8) {
                    nm::view::AiRecordView(ai3).buttons_held() = 0x20;
                    do_range = false;
                } else {
                    if (ts == 0xB) {
                        nm::view::AiRecordView(ai3).buttons_held() = 0x20;
                        do_range = false;
                    }
                }
            } else {
            }
        }

        if (do_range) {
            s32 ai16 = nm::ref<s32>(nm::addr::ai_record_now);
            f32 pd = nm::view::AiRecordView(ai16).plan_distance();
            f64 d25 = nm::f64_25_2();
            f32 td = nm::view::AiRecordView(ai16).target_distance();
            if ((f64)td < ((f64)pd + d25)) {
                s32 tgt = nm::ref<s32>(nm::addr::ai_target_now);
                s32 mask = (s32)nm::view::WrestlerView(tgt).flags_80() & 5;
                if (mask != 0) {
                    if (native::core_chance_in_1000(nm::view::AiRecordView(ai16).skill_chance()) != 0) {
                        s32 rnd = native::math_random_0_to_999();
                        if (rnd < 0xC8) {
                            nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x10;
                        } else if (rnd < 0x258) {
                            nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x20;
                        } else {
                            native::ai_set_plan(0x77);
                        }
                    } else {
                        native::ai_set_plan(0x77);
                    }
                } else {
                    hold_built(ai16);
                }
            }
        }
        break;
    }
    }
}

// func_8013F8C4 (keyboard_page_run)
// Runs the keyboard / date entry page for one frame: moves the cursor over the key grid or the button
// column, inserts, deletes and steps the caret, switches the calendar part with L/R, and keeps the
// confirm button enabled only while there is something to confirm.
s32 gla_keyboard_page_run(void) {
    P<void> rows = nm::keyboard_page_rows();
    s32 ret_s3 = 0x1E;
    s32 pwa = nm::page_word_a();
    s16 kbr = nm::keyboard_button_row();
    u8 old_li8 = nm::view::MenuRowView(rows)[8].label_index();
    P<void> row8 = rows + 0x440;

    // Cursor in the button column: delegate, then keep the grid row valid.
    if (pwa == 0xF) {
        ret_s3 = native::gwm_keyboard_button_column_input(0x1E);
        if (nm::page_word_a() < nm::keyboard_grid_column()) {
            s32 pwb = nm::page_word_b();
            s32 kgr = nm::keyboard_grid_row();
            if (pwb >= kgr) {
                nm::page_word_b() = kgr - 1;
            }
            if (nm::calendar_mode() == 2u && nm::page_word_b() == 4) {
                nm::page_word_b() = 3;
            }
        }
    } else {
        // Up/down on the grid, skipping the gaps of the calendar layouts and wrapping into the button column.
        u16 rep = nm::pad_repeat();
        nm::keyboard_button_row() = 8;
        if ((rep & 0x800u) != 0u) {
            s32 pwb = nm::page_word_b() - 1;
            u16 cm = nm::calendar_mode();
            nm::menu_sound() = 0x406;
            nm::page_word_b() = pwb;
            bool handled = false;
            if (cm == 2u) {
                if (pwb == 4) {
                    nm::page_word_b() = 3;
                    handled = true;
                } else {
                }
            }
            if (!handled) {
                if (nm::calendar_mode() == 3u) {
                    if (nm::page_word_b() == 2) {
                        nm::page_word_b() = 1;
                        handled = true;
                    } else {
                    }
                }
            }
            if (!handled && nm::page_word_b() < 0) {
                s32 kgr = nm::keyboard_grid_row();
                s32 a2 = nm::page_word_a();
                nm::page_word_b() = kgr - 1;
                if (a2 < 5) {
                    nm::page_word_a() = 0xF;
                    nm::page_word_b() = 4;
                } else if (a2 < 0xA) {
                    nm::page_word_a() = 0xF;
                    nm::page_word_b() = 5;
                } else {
                    nm::page_word_b() = 5;
                }
            }
        } else if ((rep & 0x400u) != 0u) {
            nm::menu_sound() = 0x406;
            nm::page_word_b() = nm::page_word_b() + 1;
            native::menu_wrap_calendar_cursor(-1);
            bool handled = false;
            if (nm::calendar_mode() == 2u) {
                if (nm::page_word_b() == 4) {
                    nm::page_word_b() = 5;
                    handled = true;
                } else {
                }
            }
            if (!handled) {
                u16 mv = nm::calendar_mode();
                if (mv == 3u) {
                    if (nm::page_word_b() == 2) {
                        nm::page_word_b() = 3;
                        handled = true;
                    }
                }
            }
            if (!handled) {
                s32 kgr = nm::keyboard_grid_row();
                bool wrapped = false;
                if (kgr < 6) {
                    s32 lt = nm::page_word_b() < kgr;
                    if (lt == 0) {
                        nm::page_word_b() = 0;
                        wrapped = true;
                    }
                }
                if (!wrapped && nm::page_word_b() >= 6) {
                    s32 a3 = nm::page_word_a();
                    if (a3 < 5) {
                        nm::page_word_a() = 0xF;
                        nm::page_word_b() = 4;
                    } else if (a3 < 0xA) {
                        nm::page_word_a() = 0xF;
                        nm::page_word_b() = 5;
                    } else {
                        nm::page_word_b() = 0;
                    }
                }
            }
        } else if ((rep & 0x200u) != 0u) {
            // Left/right on the grid with wrap-around.
            s32 a_m1 = pwa - 1;
            nm::page_word_a() = a_m1;
            if (a_m1 < 0) {
                s32 na = nm::keyboard_grid_column() - 1;
                nm::page_word_a() = na;
            }
            native::menu_wrap_calendar_cursor(-1);
            nm::menu_sound() = 0x406;
        } else if ((rep & 0x100u) != 0u) {
            s32 a_p1 = pwa + 1;
            s32 kgc = nm::keyboard_grid_column();
            nm::page_word_a() = a_p1;
            if (a_p1 == kgc) {
                nm::page_word_a() = 0;
            }
            s32 past = kgc < nm::page_word_a();
            if (past != 0) {
                nm::page_word_a() = 0;
            }
            native::menu_wrap_calendar_cursor(1);
            nm::menu_sound() = 0x406;
        } else {
            // Buttons: A enters, B and C-right delete (or jump to the buttons), R/L move the caret or calendar part, START jumps to confirm.
            u16 prs = nm::pad_pressed();
            if ((prs & 0x8000u) != 0u) {
                u16 cm2 = nm::calendar_mode();
                if (cm2 == 1u) {
                    native::sls_update_keyboard_value();
                } else if (cm2 == 2u) {
                    native::qcs_commit_measure_entry();
                } else {
                    native::pmc_keyboard_insert_char();
                }
                nm::menu_sound() = 0x405;
            } else if ((prs & 0x4000u) != 0u) {
                if ((nm::view::MenuRowView(rows)[8].label() & 0x40u) != 0u) {
                    nm::page_word_a() = 0xF;
                    nm::page_word_b() = 5;
                    nm::menu_sound() = 0x401;
                } else {
                    native::awa_keyboard_backspace();
                    nm::menu_sound() = 0x403;
                }
            } else if ((prs & 1u) != 0u) {
                if ((nm::view::MenuRowView(rows)[8].label() & 0x40u) != 0u) {
                    nm::page_word_a() = 0xF;
                    nm::page_word_b() = 5;
                    nm::menu_sound() = 0x401;
                } else {
                    native::chs_keyboard_delete_char();
                    nm::menu_sound() = 0x405;
                    if (native::core_keyboard_can_step_right() != 0) {
                        nm::keyboard_mode() = nm::keyboard_mode() + 1;
                    }
                }
            } else if ((prs & 0x10u) != 0u) {
                if (nm::calendar_mode() == 1u) {
                    s32 km = nm::keyboard_mode() + 1;
                    nm::keyboard_mode() = km;
                    s32 lt3 = km < 3;
                    if (lt3 == 0) {
                        nm::keyboard_mode() = 0;
                    }
                    native::ama_layout_keyboard_rows();
                    nm::menu_sound() = 0x40A;
                } else {
                    if (nm::calendar_mode() == 2u) {
                        nm::keyboard_mode() = nm::keyboard_mode() ^ 1;
                        native::menu_keyboard_cursor_from_value();
                        nm::menu_sound() = 0x40A;
                    } else if (native::core_keyboard_can_step_right() != 0) {
                        nm::menu_sound() = 0x403;
                        nm::keyboard_mode() = nm::keyboard_mode() + 1;
                    }
                }
            } else if ((prs & 0x20u) != 0u) {
                u16 cm3 = nm::calendar_mode();
                if (cm3 == 1u) {
                    s32 km = nm::keyboard_mode() - 1;
                    nm::keyboard_mode() = km;
                    if (km < 0) {
                        nm::keyboard_mode() = 2;
                    }
                    native::ama_layout_keyboard_rows();
                    nm::menu_sound() = 0x40A;
                } else if (cm3 == 2u) {
                    nm::keyboard_mode() = nm::keyboard_mode() ^ 1;
                    native::menu_keyboard_cursor_from_value();
                    nm::menu_sound() = 0x40A;
                } else {
                    s32 km2 = nm::keyboard_mode();
                    if (km2 != 0) {
                        nm::keyboard_mode() = km2 - 1;
                        nm::menu_sound() = 0x403;
                    }
                }
            } else if ((prs & 4u) == 0u && (prs & 8u) == 0u && (prs & 2u) == 0u && (prs & 0x1000u) != 0u) {
                nm::page_word_a() = 0xF;
                nm::page_word_b() = 4;
                nm::menu_sound() = 0x401;
            }
        }
        if (nm::page_word_a() != nm::keyboard_grid_column() && nm::calendar_mode() == 2u) {
            nm::keyboard_mode() = (nm::page_word_b() == 5) ? 1 : 0;
        }
    }

    // A changed key label re-places the key row; a changed button row slides the new one in.
    u8 new_li8 = nm::view::MenuRowView(row8).label_index();
    if (old_li8 != new_li8) {
        native::hfs_keyboard_key_place(P<void>((s32)row8.a));
        s32 lb7 = (s32)nm::view::MenuRowView(row8).label() & 0x80;
        if (lb7 != 0) {
            s32 az = native::util_always_zero_80113574();
            nm::view::MenuRowView(row8).kind_data() = (s16)az;
            s32 kgr4 = nm::keyboard_grid_row();
            s32 az_lo = az & 0xFFFF;
            s32 kgr_m6 = kgr4 - 6;
            if (az_lo >= kgr_m6) {
                nm::page_word_b() = (az_lo + 6) - kgr4;
                nm::view::MenuRowView(row8).kind_data() = (s16)kgr_m6;
            }
        }
    }

    s16 cur_now = nm::keyboard_button_row();
    if (kbr != cur_now) {
        s32 r2 = static_cast<s32>(nm::keyboard_page_rows());
        native::menu_start_row_slide(P<void>(r2 + ((s32)cur_now * 0x88)), 6, 0x90, 0x60);
    }

    // Text entry: enable the confirm row only when the text is not blank.
    u16 mv_end = nm::calendar_mode();
    s32 r_end = static_cast<s32>(nm::keyboard_page_rows());
    if (mv_end == 0u) {
        if (nm::field_label() == 0x5114) {
            nm::view::MenuRowView(r_end)[4].flags() = (u16)(nm::view::MenuRowView(r_end)[4].flags() & 0xFFFBu);
            nm::view::MenuRowView(r_end)[4].label_s() = (nm::keyboard_buffer() != 0u) ? (s16)0x67F : (s16)0x680;
            return ret_s3;
        }
        if (native::qcs_text_is_not_blank(P<u8>(nm::addr::keyboard_buffer)) != 0) {
            nm::view::MenuRowView(r_end)[4].flags() = (u16)(nm::view::MenuRowView(r_end)[4].flags() & 0xFFFBu);
            return ret_s3;
        }
        nm::view::MenuRowView(r_end)[4].flags() = (u16)(nm::view::MenuRowView(r_end)[4].flags() | 4u);
        if (nm::keyboard_button_row() == 4) {
            nm::keyboard_button_row() = 5;
        }
    }
    return ret_s3;
}

// func_8012F5DC (mall_page_run)
// Runs the shop ("mall") page for one frame. Steps 1-4 are the build/close transitions; otherwise
// it handles list scrolling, the item preview delay, tab changes with L/R, buying with A (which
// opens the purchase question when the item is affordable and not yet owned) and leaving with B.
void gla_mall_page_run(s32 editor) {
    s32 step = nm::mall_page_step();
    if (step == 2) {
        native::cfg_build_mall(editor);
        return;
    }
    if (step == 1) {
        native::gta_mall_hide_frame(editor);
        return;
    }
    if (step == 3) {
        native::pmc_close_mall(editor);
        return;
    }
    if (step == 4) {
        native::agm_mall_rebuild_frame(editor);
        return;
    }

    // Delayed preview of the highlighted item, then the purchase question if one is open.
    s8 delay = nm::mall_preview_delay();
    if (delay > 0) {
        s8 nd = (s8)(delay - 1);
        nm::mall_preview_delay() = nd;
        if (nd == 1) {
            s32 idx = native::sls_scroll_list_input(6);
            native::gce_preview_mall_item(editor, idx);
        }
    }

    bool run_preview = true;
    u8 mq = nm::mall_question();
    if (mq != 0u) {
        nm::mall_question() = (u8)nm_arg<s32>(native::maf_mall_purchase_question(editor, (s32)mq));
    } else {
        // List input: up/down, page up/down; a new selection shows its text and restarts the preview delay.
        s32 prev_sel = native::sls_scroll_list_input(6);
        if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0u) {
            native::sls_scroll_list_input(0);
        }
        s32 rep10 = (s32)nm::view::EditorStateView(editor).repeating() & 0x400;
        if (rep10 != 0) {
            native::sls_scroll_list_input(1);
        }
        s32 rep3 = (s32)nm::view::EditorStateView(editor).repeating() & 8;
        if (rep3 != 0) {
            native::sls_scroll_list_input(2);
        }
        s32 rep2 = (s32)nm::view::EditorStateView(editor).repeating() & 4;
        if (rep2 != 0) {
            native::sls_scroll_list_input(3);
        }
        if (prev_sel != native::sls_scroll_list_input(6)) {
            s32 cur_sel = native::sls_scroll_list_input(6);
            native::awa_show_mall_item_text(cur_sel);
            nm::mall_preview_delay() = 6;
        }

        // R / L: next or previous shop tab.
        u16 prs = nm::view::EditorStateView(editor).pressed();
        if ((prs & 0x10u) != 0u) {
            s32 tab = (s32)nm::mall_tab_cursor() + 1;
            nm::mall_tab_cursor() = (u8)tab;
            s32 lt3 = ((s32)(s8)tab) < 3;
            if (lt3 == 0) {
                nm::mall_tab_cursor() = 0u;
            }
            native::ama_set_mall_category((s32)nm::ref<s8>(nm::addr::mall_tab_cursor), editor);
            native::menu_play_sound_panned(0x407, 0x80);
            return;
        }
        if ((prs & 0x20u) != 0u) {
            s32 tab = (s32)nm::mall_tab_cursor() - 1;
            nm::mall_tab_cursor() = (u8)tab;
            if ((tab & 0x80) != 0) {
                nm::mall_tab_cursor() = 2u;
            }
            native::ama_set_mall_category((s32)nm::ref<s8>(nm::addr::mall_tab_cursor), editor);
            native::menu_play_sound_panned(0x407, 0x80);
            run_preview = false;
        } else {
            // A: look the item up and, if it can be bought, build the purchase question widgets.
            s32 b14 = (s32)(prs & 0x4000u);
            if ((prs & 0x8000u) != 0u) {
                s32 item = native::sls_scroll_list_input(6);
                s16 cat = nm::mall_category();
                s32 item_price = 0;
                u8 item_flag_bit = 0u;
                {
                    const u32 data = static_cast<u32>(native::qcs_load_page_text_file(static_cast<s32>(cat)));
                    const u32 count = static_cast<u32>(nm::view::DataTableHeaderView(data).count_byte());
                    u32 p = data + 9u;
                    if (item >= 0 && item < static_cast<s32>(count)) {
                        for (s32 skip = 0; skip < item; ++skip) {
                            p += 0xAu;
                            while (*P<u8>(p++) != 0u) {}
                            while (*P<u8>(p++) != 0u) {}
                        }
                        item_price = static_cast<s32>(
                            (static_cast<u32>(nm::view::PackedMoveBytesView(p).b0()) << 24) |
                            (static_cast<u32>(nm::view::PackedMoveBytesView(p).b1()) << 16) |
                            (static_cast<u32>(nm::view::PackedMoveBytesView(p).b2()) << 8) |
                            static_cast<u32>(nm::view::PackedMoveBytesView(p).b3()));
                        item_flag_bit = nm::view::PackedMoveBytesView(p).b4();
                    }
                }
                u32 bit = item_flag_bit;
                if ((native::core_flag_bit_set((s32)bit) & 0xFF) == 0) {
                    if (nm::view::EditorStateView(editor).money() >= item_price) {
                        nm::mall_question() = 1u;
                        native::gla_make_panel_widget(0, 0x3F, 0xA0, 0x78, 0xC8, 0x64, -1, -1, 0);
                        native::gwm_menu_widget_command(0, 0x3F, 0xA, -0x1388, 0, 0);
                        u32 b_val = item_flag_bit;
                        native::gwm_make_text_widget(0, 0x40, 0xA0, 0x69, 0xA, 0xA, (s32)nm::addr::mall_confirm_prompt_a, 5, -1, -1);
                        u32 msg2 = (b_val < 0xCu) ? nm::addr::mall_confirm_prompt_b : nm::addr::mall_confirm_prompt_c;
                        native::gwm_make_text_widget(0, 0x41, 0xA0, 0x73, 0xA, 0xA, (s32)msg2, 5, -1, -1);

                        auto mwc = [&](s32 w_id, s32 cmd, s32 a3, s32 a4) {
                            native::gwm_menu_widget_command(0, w_id, cmd, a3, a4, 0);
                        };
                        mwc(0x46, 2, 0x78, 0x98);
                        mwc(0x48, 2, 0x78, 0x98);
                        mwc(0x40, 0xA, -0x2710, 0);
                        mwc(0x41, 0xA, -0x2710, 0);
                        mwc(0x3F, 0x10, 3, 0);
                        mwc(0x46, 0x10, 3, 0);
                        mwc(0x48, 0x10, 3, 0);
                        mwc(0x47, 0x10, 3, 0);
                        mwc(0x49, 0x10, 3, 0);
                        mwc(0x40, 0x10, 3, 0);
                        mwc(0x41, 0x10, 3, 0);
                        nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = 1;
                        mwc(0x48, 0x24, 0, 0);
                        mwc(0x49, 0x24, 1, 0);
                    }
                }
            } else {
                // B: fade the page's widgets, store the money and settings in the save and start closing.
                if (b14 != 0) {
                    auto mwc = [&](s32 pool, s32 w_id, s32 cmd, s32 a3, s32 a5) {
                        native::gwm_menu_widget_command(pool, w_id, cmd, a3, 0, a5);
                    };
                    for (s32 i = 0; i < 3; ++i) {
                        mwc(0, i + 0x17, 0xF, 5, 0);
                        mwc(0, i + 0x1D, 0xF, 5, 0);
                        mwc(0, i + 0x23, 0xF, 5, 0);
                    }
                    mwc(0, 0x2D, 0xF, 5, 0);
                    mwc(0, 0x2E, 0xF, 5, 0);
                    mwc(1, 0, 0xF, 5, 3);
                    mwc(1, 4, 0, 0x80, 0);
                    mwc(1, 5, 0xF, 5, 3);
                    mwc(1, 8, 0xF, 5, 0);
                    mwc(1, 0xC, 0xF, 5, 0);
                    mwc(1, 0xA, 0x12, 5, 0);
                    mwc(1, 0xB, 0x12, 5, 0);
                    mwc(1, 6, 0, 0x80, 0);
                    mwc(1, 7, 0, 0x80, 0);
                    nm::view::EditorStateView(editor).edit_kind() = 0;
                    mwc(1, 0xE, 0, 0x80, 0);
                    mwc(1, 0xF, 0, 0x80, 0);
                    mwc(1, 0x10, 0, 0x80, 0);
                    mwc(1, 0x11, 0, 0x80, 0);
                    nm::money() = nm::view::EditorStateView(editor).money();
                    u8 disc = static_cast<u8>(nm::view::EditorStateView(editor).mall_discount());
                    nm::view::EditorStateView(editor).actor_flags_4c8() = 0x80;
                    nm::mall_discount_level() = disc;
                    native::gta_store_money_in_save();
                    native::sh_front_end_store_settings();
                    nm::editor_preview_flags() = 0;
                    nm::mall_page_step() = 3;
                }
            }
        }
    }

    if (!run_preview) {
        return;
    }

    // Preview upkeep: move previews chain their animations when both actors finish; otherwise the stick turns the actor.
    if (nm::mall_category() == 0x4AAB) {
        s32 actors = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        if (nm::view::SceneActorView(actors)[1].draw_flags() == 4) {
            s32 done_cnt = 0;
            for (s32 k = 0; k < 2; ++k) {
                s32 off = k * 0x318;
                s32 act = static_cast<s32>(nm::view::EditorStateView(editor).actors()) + off;
                s32 nf = native::movex_anim_frames((s32)nm::view::SceneActorView(act).anim_file());
                P<void> act2(static_cast<s32>(nm::view::EditorStateView(editor).actors()) + off);
                s16 cur_f = nm::view::SceneActorView(act2).frame();
                if (cur_f == (s16)nf) {
                    nm::view::SceneActorView(act2).frame() = (s16)(cur_f - 1);
                    done_cnt += 1;
                }
            }
            if (done_cnt == 2) {
                s16 anim = nm::mall_preview_animation();
                if (anim != 0) {
                    s8 astep = nm::mall_preview_anim_step();
                    if (astep == 1) {
                        s32 a7 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                        nm::view::SceneActorView(a7).wanted_animation() = (s16)(anim + 2);
                        s32 a8 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                        nm::mall_preview_anim_step() = (s8)(astep + 1);
                        s32 a_p3 = (s32)anim + 3;
                        nm::view::SceneActorView(a8)[1].wanted_animation() = (s16)a_p3;
                    } else {
                        s32 lt2 = astep < 2;
                        if (lt2 != 0) {
                            if (astep == 0) {
                                nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).anim_change() = 1;
                                nm::view::SceneActorView(static_cast<u32>(static_cast<s32>(nm::view::EditorStateView(editor).actors())))[1].anim_change() = 1;
                                nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).wanted_animation() = anim;
                                s32 a6 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                                nm::mall_preview_anim_step() = (s8)(astep + 1);
                                s32 a_p1 = (s32)anim + 1;
                                nm::view::SceneActorView(a6)[1].wanted_animation() = (s16)a_p1;
                            }
                        } else if (astep == 2) {
                            native::gce_preview_mall_item(editor, (s32)nm::mall_previewed_item());
                        }
                    }
                } else {
                    nm::view::SceneActorView(nm::view::EditorStateView(editor).actors()).frame() = 0;
                    s32 a10 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
                    nm::view::SceneActorView(a10)[1].frame() = 0;
                }
            }
        }
    } else {
        f32 sx = nm::view::EditorStateView(editor).stick_x();
        s32 a11 = static_cast<s32>(nm::view::EditorStateView(editor).actors());
        nm::view::SceneActorView(a11).facing() = LIFT_TRUNC_W_S((f32)nm::view::SceneActorView(a11).facing() - (sx * 80.0f));
    }
}

// func_801472C4 (draw_effect_segment)
// Emits the two quads of one animated effect segment (the strips drawn behind menu rows). It links
// the segment's node into the chain, picks the piece to draw for the current half of the animation
// from node set A or B, and writes eight vertices whose edges slide with `progress` according to the
// piece kind. Several working values arrive in registers t1, t3, t4, t6 and t9. Advances both cursors.
void gla_draw_effect_segment(P<s32> display_list, P<s32> vertex_cursor, s32 total_nodes, s32 nodes_a_count, s32 pieces_a, s32 pieces_b, s32 nodes_a, s32 nodes_b, s32 links, s32 side, s32 link_value, s32 offsets_a_kind_01, s32 offsets_a_kind_23, s32 offsets_b_kind_01, s32 offsets_b_kind_23, s32 progress) {
    s32 node = 0;
    s32 piece = 0;
    s32 offsets_at = 0;
    s32 from_b = 0;
    s32 colour_at = 0;
    s32 gfx = *display_list;
    s32 vertices = *vertex_cursor;

    // Resolve the node for this side and record it in the link chain.
    if (side == 1) {
        node = *P<s32>(P<void>((link_value * 0x14) + links));
    }
    if (side == 2) {
        node = *P<s32>(P<void>((link_value * 0x14) + links) + 4);
    }
    P<void> lrec((link_value * 0x14) + links);
    s32 link_next = nm::view::EffectSegmentLinkView(lrec).parent();
    if (link_next != -1) {
        if (nm::view::EffectSegmentLinkView(lrec).flag() == 0) {
            *P<s32>(P<void>((link_next * 0x14) + links)) = node;
        } else {
            *P<s32>(P<void>((link_next * 0x14) + links) + 4) = node;
        }
    }
    nm::view::EffectSegmentLinkView(lrec).next() = node;

    // Choose the piece: from the node's own step table, in set A or set B, for the first or second half.
    s32 no_piece = 0;
    s32 pieces = pieces_a;
    if (nodes_a_count >= total_nodes) {
        P<void> nrec((node * 0x10) + nodes_a);
        s32 nstep = *P<s32>(nrec);
        s32 first_half = progress < 0x20;
        if (nstep != nm::view::EffectSegmentLinkView(nrec).next()) {
            s32 entry_at = (nstep * 8) + nm::view::EffectSegmentLinkView(nrec).parent();
            piece = *P<s32>(P<void>(entry_at) + (first_half ? 0 : 4));
            pieces = pieces_a;
            from_b = 0;
        } else {
        }
    } else {
        s32 node_in_a = node < nodes_a_count;
        if (nm::view::EffectSegmentLinkView(lrec).parent() == -1) {
            no_piece = 1;
        } else if (node_in_a != 0) {
            P<void> nrec((node * 0x10) + nodes_a);
            s32 nstep = *P<s32>(nrec);
            s32 in_rng = nstep < nm::view::EffectSegmentLinkView(nrec).next();
            s32 first_half = progress < 0x20;
            if (in_rng != 0) {
                s32 entry_at = (nstep * 8) + nm::view::EffectSegmentLinkView(nrec).parent();
                piece = *P<s32>(P<void>(entry_at) + (first_half ? 0 : 4));
                pieces = pieces_a;
                from_b = 0;
            } else {
            }
        } else {
            P<void> nrec(((node - nodes_a_count) * 0x10) + nodes_b);
            s32 bstep = nm::view::EffectSegmentLinkView(nrec).prev();
            pieces = pieces_b;
            s32 in_rng = bstep < nm::view::EffectSegmentLinkView(nrec).next();
            s32 first_half = progress < 0x20;
            if (in_rng != 0) {
                s32 entry_at = (bstep * 8) + nm::view::EffectSegmentLinkView(nrec).parent();
                piece = *P<s32>(P<void>(entry_at) + (first_half ? 0 : 4));
                from_b = 1;
            } else {
            }
        }
    }

    // Pick the colour and offset tables by piece kind, then build two quads of four vertices each.
    if (no_piece == 0) {
        s32 prec = (piece * 0x14) + pieces;
        u8 pk = *P<u8>(P<void>(prec) + 0x10);
        if (pk < 2u) {
            colour_at = (s32)nm::addr::row_effect_alt_colours_kind_4_up;
            s32 idx_off = (s32)*P<u8>(P<void>(prec) + 0x11) << 6;
            offsets_at = ((from_b & 0xFF) == 0 ? offsets_a_kind_01 : offsets_b_kind_01) + idx_off;
        } else if (pk < 4u) {
            colour_at = (s32)nm::addr::row_effect_alt_colours_kind_0_3;
            s32 idx_off = (s32)*P<u8>(P<void>(prec) + 0x11) << 6;
            offsets_at = ((from_b & 0xFF) == 0 ? offsets_a_kind_23 : offsets_b_kind_23) + idx_off;
        }

        s32 prec2 = (piece * 0x14) + pieces;
        u8 pk2 = nm::view::EffectSegmentNodeView(prec2).active();
        s32 prog_m32 = progress - 0x20;
        P<void> gt6(gfx - 4);
        P<s32> rec_at(*P<u32>(nm::addr::row_effect_piece_kind_tables + (u32)pk2 * 4u));

        for (s32 quad = 0; quad < 2; ++quad) {
            s32 vcur = vertices;
            P<s32> off_y(offsets_at + 4);
            P<s32> rec_y = rec_at + 4;
            for (s32 i = 0; i < 4; ++i) {
                for (s32 j = 0; j < 4; ++j) {
                    *P<s8>(P<void>(vcur + j) + 0xC) = (s8)*P<s32>(P<void>(colour_at));
                    colour_at += 4;
                }
                // Piece kinds 0-3 grow or shrink the quad from the left, right, top or bottom as progress advances.
                if (pk2 == 0u) {
                    s32 bx = *rec_at + *P<s32>(P<void>(offsets_at));
                    f32 py;
                    if ((i & 1) != 0) {
                        f32 x1 = nm::view::EffectSegmentNodeView(prec2).z();
                        f32 x0 = nm::view::EffectSegmentNodeView(prec2).x();
                        *P<s16>(P<void>(vcur)) = (s16)LIFT_TRUNC_W_S((f32)bx + x0 + ((x1 - x0) * ((f32)prog_m32 * 0.03125f)));
                        py = nm::view::EffectSegmentNodeView(prec2).radius();
                    } else {
                        f32 x0 = nm::view::EffectSegmentNodeView(prec2).x();
                        *P<s16>(P<void>(vcur)) = (s16)LIFT_TRUNC_W_S((f32)bx + x0);
                        py = nm::view::EffectSegmentNodeView(prec2).y();
                    }
                    s32 by = *rec_y + *off_y;
                    nm::view::Vec3sView(vcur).y() = (s16)LIFT_TRUNC_W_S((f32)by + py);
                }
                if (pk2 == 1u) {
                    s32 bx = *rec_at + *P<s32>(P<void>(offsets_at));
                    f32 py;
                    if ((i & 1) != 0) {
                        f32 x1 = nm::view::EffectSegmentNodeView(prec2).z();
                        *P<s16>(P<void>(vcur)) = (s16)LIFT_TRUNC_W_S((f32)bx + x1);
                        py = nm::view::EffectSegmentNodeView(prec2).radius();
                    } else {
                        f32 x1 = nm::view::EffectSegmentNodeView(prec2).z();
                        f32 x0 = nm::view::EffectSegmentNodeView(prec2).x();
                        *P<s16>(P<void>(vcur)) = (s16)LIFT_TRUNC_W_S(((f32)bx + x1) - ((x1 - x0) * ((f32)prog_m32 * 0.03125f)));
                        py = nm::view::EffectSegmentNodeView(prec2).y();
                    }
                    s32 by = *rec_y + *off_y;
                    nm::view::Vec3sView(vcur).y() = (s16)LIFT_TRUNC_W_S((f32)by + py);
                }
                if (pk2 == 2u) {
                    s32 bx = *rec_at + *P<s32>(P<void>(offsets_at));
                    f32 yf;
                    f32 yg;
                    if ((i & 2) != 0) {
                        *P<s16>(P<void>(vcur)) = (s16)LIFT_TRUNC_W_S((f32)bx + nm::view::EffectSegmentNodeView(prec2).z());
                        f32 y1 = nm::view::EffectSegmentNodeView(prec2).radius();
                        f32 y0 = nm::view::EffectSegmentNodeView(prec2).y();
                        yg = (y1 - y0) * ((f32)progress * 0.03125f);
                        s32 by = *rec_y + *off_y;
                        yf = (f32)by + y0;
                    } else {
                        *P<s16>(P<void>(vcur)) = (s16)LIFT_TRUNC_W_S((f32)bx + nm::view::EffectSegmentNodeView(prec2).x());
                        yg = nm::view::EffectSegmentNodeView(prec2).y();
                        s32 by = *rec_y + *off_y;
                        yf = (f32)by;
                    }
                    nm::view::Vec3sView(vcur).y() = (s16)LIFT_TRUNC_W_S(yf + yg);
                }
                if (pk2 == 3u) {
                    s32 bx = *rec_at + *P<s32>(P<void>(offsets_at));
                    f32 yf;
                    if ((i & 2) != 0) {
                        *P<s16>(P<void>(vcur)) = (s16)LIFT_TRUNC_W_S((f32)bx + nm::view::EffectSegmentNodeView(prec2).z());
                        f32 y1 = nm::view::EffectSegmentNodeView(prec2).radius();
                        s32 by = *rec_y + *off_y;
                        yf = (f32)by + y1;
                    } else {
                        *P<s16>(P<void>(vcur)) = (s16)LIFT_TRUNC_W_S((f32)bx + nm::view::EffectSegmentNodeView(prec2).x());
                        f32 y1 = nm::view::EffectSegmentNodeView(prec2).radius();
                        f32 y0 = nm::view::EffectSegmentNodeView(prec2).y();
                        s32 by = *rec_y + *off_y;
                        yf = ((f32)by + y1) - ((y1 - y0) * ((f32)progress * 0.03125f));
                    }
                    nm::view::Vec3sView(vcur).y() = (s16)LIFT_TRUNC_W_S(yf);
                }
                nm::view::Vec3sView(vcur).z() = 0;
                rec_y += 8;
                rec_at += 8;
                off_y += 8;
                offsets_at += 8;
                vcur += 0x10;
            }

            // Vertex load, combiner and the two triangles for this quad.
            P<void> g1 = gt6 + 8;
            *P<s32>(g1 - 4) = 0x01004008;
            nm::view::DrawObjectView(gt6).next_i() = (s32)((u32)vertices - 0x80000000u);
            P<void> g2 = g1 + 8;
            *P<s32>(g2 - 4) = (s32)0xFC51FEA3u;
            nm::view::DrawObjectView(g1).next_i() = 0x44FE773B;
            gt6 = g2 + 8;
            gfx += 0x18;
            *P<s32>(gt6 - 4) = 0x07000206;
            nm::view::DrawObjectView(g2).next_i() = 0x604;
            vertices += 0x40;
        }
    }
    *display_list = gfx;
    *vertex_cursor = vertices;
}

// func_80117F28 (update_match_wrestlers_step)
// Per-frame wrestler update for the match (slot count in register gp). Phase 0 clears the state
// histories. Phase 1 runs every slot's control step in priority passes (starting from a slot that
// rotates each frame), moves the match objects, turns locked-on wrestlers towards their targets,
// poses all wrestlers, records the replay frame and pushes state changes into each slot's history.
void gla_update_match_wrestlers_step(s32 phase) {
    const s32 slot_count = nm_slot_count();
    const s32 pad_button_in = 0;

    if (phase == 0) {
        nm::wrestler_step_start_slot() = 0;
        s32 rec = static_cast<s32>(nm::addr::wrestler_state_histories);
        for (s32 k = 0; k < slot_count; ++k, rec += 0x20) {
            for (s32 s = 0xF; s >= 0; --s) {
                *P<s16>(P<void>(rec + s * 2)) = 0;
            }
        }
        return;
    }

    if (phase != 1) {
        return;
    }

    // Clear the per-frame flag bits and refresh the body points from the models.
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    for (s32 i = 0; i < slot_count; ++i) {
        wrestlers[i].flags_88() = static_cast<u16>(wrestlers[i].flags_88() & 0xFFEDu);
    }

    game::copy_body_points_from_models();

    auto next_slot = [&](s32 s) -> s32 {
        const u32 v = static_cast<u32>(s + 1);
        const u32 gp = static_cast<u32>(slot_count);
        return static_cast<s32>(v < gp ? v : v - gp);
    };

    // Pass 1: slots flagged 4 (and the men they hold); pass 2: everyone not yet done; then flag-1 slots.
    s32 slot = nm::wrestler_step_start_slot();
    do {
        const auto cur = wrestlers[slot];
        const u16 f88 = cur.flags_88();
        if ((f88 & 4u) != 0u && (f88 & 2u) == 0u) {
            native::htm_read_slot_controls(slot, pad_button_in);
            for (s32 j = 0; j < 2; ++j) {
                const s32 hs = (j == 0) ? static_cast<s32>(cur.team_partner_slot())
                                        : static_cast<s32>(cur.team_man_slot());
                if (hs != -1 && (wrestlers[hs].flags_88() & 2u) == 0u) {
                    native::htm_read_slot_controls(hs, pad_button_in);
                }
            }
        }
        slot = next_slot(slot);
    } while (slot != nm::wrestler_step_start_slot());

    do {
        if ((wrestlers[slot].flags_88() & 2u) == 0u) {
            native::htm_read_slot_controls(slot, pad_button_in);
        }
        slot = next_slot(slot);
    } while (slot != nm::wrestler_step_start_slot());

    do {
        if ((wrestlers[slot].flags_88() & 1u) != 0u) {
            native::htm_read_slot_controls(slot, pad_button_in);
        }
        slot = next_slot(slot);
    } while (slot != nm::wrestler_step_start_slot());

    // Move the match objects, then give flag-1 slots a final pass and rotate the starting slot.
    if ((nm::match_start_flags() & 8) != 0) {
        native::gce_move_match_objects();
    }

    slot = nm::wrestler_step_start_slot();
    do {
        if ((wrestlers[slot].flags_88() & 1u) != 0u) {
            native::htm_read_slot_controls(slot, pad_button_in);
        }
        slot = next_slot(slot);
    } while (slot != nm::wrestler_step_start_slot());

    nm::wrestler_step_start_slot() = next_slot(slot);

    // Wrestlers flagged to track their target turn towards it.
    for (s32 ns = 0; ns < slot_count; ++ns) {
        const auto cur = wrestlers[ns];
        if ((cur.flags_8a() & 0x200u) != 0u) {
            const s32 tslot = cur.target_slot();
            const s32 pt_a = static_cast<s32>(cur.field_ptr<f32>(nm::field::Wrestler::body_x).a);
            const s32 pt_b = static_cast<s32>(wrestlers[tslot].field_ptr<f32>(nm::field::Wrestler::body_x).a);
            const s32 ang = native::math_angle_to(pt_a, pt_b);
            native::pmc_turn_toward(cur.ptr(), ang, 0x155, 0);
        }
    }

    // Effects, landings, player/CPU flags, posing and replay recording.
    native::awa_free_spent_effects_and_sync_objects();
    native::htm_check_landing_on_objects();

    P<s8> flag_at(nm::addr::slot_human_flags);
    for (s32 ns = 0; ns < slot_count; ++ns) {
        *flag_at = ((wrestlers[ns].control_flags() & 8u) == 0u) ? 1 : 0;
        flag_at += 1;
    }

    native::glc_pose_all_wrestlers();
    game::record_replay_frame_any_count();

    // Push each slot's state into its 16-entry history when it changes (states 1 and 0x30 are not recorded).
    s32 hist_ptr = (s32)nm::addr::wrestler_state_histories;
    s32 ns = 0;
    do {
        const auto cur = wrestlers[ns];
        const s32 cur_st = cur.state();
        if (cur_st != 1 && cur_st != 0x30) {
            const s16 last_st = *P<s16>(P<void>(hist_ptr));
            const bool do_push = (cur_st != static_cast<s32>(last_st)) ||
                ((cur.flags_88() & 0x10u) != 0u);
            if (do_push) {
                s32 hat = hist_ptr + 0x1E;
                for (s32 cnt = 0xF; cnt > 0; --cnt) {
                    *P<u16>(P<void>(hat)) = *P<u16>(P<void>(hat - 2));
                    hat -= 2;
                }
                *P<s16>(P<void>(hist_ptr)) = static_cast<s16>(cur.state());
            }
        }
        hist_ptr += 0x20;
        ++ns;
    } while (ns < slot_count);
}

// func_80131E08 (walk_by_stick)
// Moves a wrestler by the D-pad for this frame. On a cage wall the cage routine takes over; on the
// apron he sidesteps along it; in the ring he steps towards or away from his target (slower when
// backing off, on diagonals and in mode 4) and may push a dazed opponent. Chooses the matching walk
// animation and keeps him out of the walls. Returns the wall-push result.
s32 gla_walk_by_stick(P<void> step, s32 dpad, s32 mode) {
    s32 his = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 ab10 = (s32)nm::view::WrestlerView(his).area_bits() & 0x400;
    if (ab10 != 0) {
        return native::gwm_move_on_cage_wall_by_stick(P<void>((s32)step.a), dpad & 0xFFFF) & 0xFFFF;
    }

    // A direction is held: work out the step.
    s32 dpad_dir = dpad & 0xF00;
    if (dpad_dir != 0) {
        nm::Vec3f move_delta{0.0f, 0.0f, 0.0f};
        f32 step_fwd = native::caa_walk_step_length(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 2);
        f32 step_back = native::caa_walk_step_length(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 3);
        s32 his2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        // On the apron: fixed-speed sidestep with its own animation.
        if ((nm::view::WrestlerView(his2).area_bits() & 2u) != 0u) {
            if ((dpad & 0x800) != 0) {
                move_delta.z = step_fwd;
            }
            if ((dpad & 0x100) != 0) {
                move_delta.x = step_fwd;
            }
            s32 b9 = dpad & 0x200;
            if ((dpad & 0x400) != 0) {
                move_delta.z = -step_fwd;
            }
            if (b9 != 0) {
                move_delta.x = -step_fwd;
            }
            native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), move_delta);
            s32 adir = native::ctrl_apron_stick_direction(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), dpad & 0xFFFF);
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<u32>((adir != 0) ? 0x2E12 : 0x2DE1), 2);
            s32 tw = native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            s32 his4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(his4).touching() = tw;
            return native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x3F800000, 0, 2) & 0xFFFF;
        }

        // In the ring: forward steps towards the target, shorter steps away from it; scale diagonals and slow mode.
        if ((dpad & 0x800) != 0) {
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            move_delta.z = (nm::view::WrestlerView(his2).body_z() < nm::view::WrestlerView(tgt).body_z()) ? step_fwd : step_back;
        }
        if ((dpad & 0x100) != 0) {
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 his5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            move_delta.x = (nm::view::WrestlerView(his5).body_x() < nm::view::WrestlerView(tgt).body_x()) ? step_fwd : step_back;
        }
        if ((dpad & 0x400) != 0) {
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 his6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            move_delta.z = (nm::view::WrestlerView(tgt).body_z() < nm::view::WrestlerView(his6).body_z()) ? -step_fwd : -step_back;
        }
        s32 b9_2 = dpad & 0x200;
        if (b9_2 != 0) {
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 his7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            move_delta.x = (nm::view::WrestlerView(tgt).body_x() < nm::view::WrestlerView(his7).body_x()) ? -step_fwd : -step_back;
        }

        s32 dir8 = native::ctrl_dpad_direction_8(dpad & 0xFFFF);
        if ((dir8 & 1) == 0) {
            f64 d = nm::f64_0p707106781_4();
            move_delta.x = (f32)((f64)move_delta.x * d);
            move_delta.z = (f32)((f64)move_delta.z * d);
        }
        if ((mode & 4) != 0) {
            f64 d = nm::f64_0p125();
            move_delta.x = (f32)((f64)move_delta.x * d);
            move_delta.z = (f32)((f64)move_delta.z * d);
        }

        // Already pushing: keep shoving a dazed target (state 0x32) while still facing him, otherwise stop pushing.
        s32 his8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 dir8_x4 = dir8 * 4;
        if ((nm::view::WrestlerView(his8).flags_8a() & 0x20u) != 0u) {
            s32 ang_diff = native::math_angle_difference(nm::view::WrestlerView(his8).facing(), *P<s32>(nm::addr::stick_angles + (u32)dir8_x4));
            s32 mag = native::math_iabs(ang_diff);
            s32 lt257 = mag < 0x101;
            bool pushed = false;
            if (lt257 != 0) {
                s32 tgt7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                s32 tst = nm::view::WrestlerView(tgt7).state();
                if (tst == 0x32) {
                    f64 d = nm::f64_0p5_31();
                    move_delta.x = (f32)((f64)move_delta.x * d);
                    move_delta.z = (f32)((f64)move_delta.z * d);
                    native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), move_delta);
                    native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), move_delta);
                    pushed = true;
                }
            }
            if (!pushed) {
                s32 his9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 nf = (s32)(nm::view::WrestlerView(his9).flags_8a() & 0xFFDFu);
                nm::view::WrestlerView(his9).flags_8a() = (u16)nf;
                native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), move_delta);
                s32 mf = native::cfg_pick_movement_file(P<void>((s32)step.a), 0, 0);
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), mf, 1);
            }
            return native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x3F800000, 0, 2) & 0xFFFF;
        }

        // Normal walk: move, note who he touches, start pushing a dazed target he walks straight into, and pick the walk animation.
        s32 vec_ang = native::math_angle_of_vector(move_delta.x, move_delta.z);
        native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), move_delta);
        s32 mb1 = mode & 2;
        if (mb1 != 0) {
            s32 tw = native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).touching() = tw;
            s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 tslot = nm::view::WrestlerView(w2).target_slot();
            if (tw == tslot) {
                s32 tgt5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                s32 tst = nm::view::WrestlerView(tgt5).state();
                if (tst == 0x32) {
                    s32 hf0 = (s32)nm::view::WrestlerView(w2).held_flags() & 1;
                    if (hf0 == 0) {
                        s32 at = native::math_angle_to(w2 + 0x120, tgt5 + 0x120);
                        s32 his12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                        s32 ad2 = native::math_angle_difference(nm::view::WrestlerView(his12).facing(), at);
                        s32 mag2 = native::math_iabs(ad2);
                        s32 d4 = dir8 * 4;
                        if (mag2 < 0x17) {
                            s32 his13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                            s32 ad3 = native::math_angle_difference(nm::view::WrestlerView(his13).facing(), *P<s32>(nm::addr::stick_angles + (u32)d4));
                            if (native::math_iabs(ad3) < 0x101) {
                                s32 his14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                                nm::view::WrestlerView(his14).flags_8a() = (u16)(nm::view::WrestlerView(his14).flags_8a() | 0x20u);
                            }
                        }
                        w2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    }
                }
            }
            s32 b5 = (s32)nm::view::WrestlerView(w2).flags_8a() & 0x20;
            s32 file2 = 0x2E2D;
            if (b5 == 0) {
                file2 = native::cfg_pick_movement_file(P<void>((s32)step.a), 0, vec_ang);
                w2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            }
            native::ama_start_animation(w2, file2, 3);
            s32 w3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            bool do_bump = true;
            if ((nm::view::WrestlerView(w3).flags_8e() & 1u) != 0u) {
                s16 af = nm::view::WrestlerView(w3).anim_frame();
                if (af != 1) {
                    do_bump = false;
                }
            }
            if (do_bump) {
                native::tfs_play_object_bump_sound(w3);
                s32 his15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 nf8e = (s32)nm::view::WrestlerView(his15).flags_8e() | 1;
                nm::view::WrestlerView(his15).flags_8e() = (u16)nf8e;
            }
        }
    } else {
        // No direction: stop pushing, refresh the touch check and settle into the standing animation.
        nm::view::WrestlerView(his).flags_8a() = (u16)(nm::view::WrestlerView(his).flags_8a() & 0xFFDFu);
        s32 his16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 ab0 = (s32)nm::view::WrestlerView(his16).area_bits() & 1;
        bool do_touch = true;
        if (ab0 != 0) {
            s32 tgt6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            if ((nm::view::WrestlerView(tgt6).area_bits() & 0x400u) != 0u) {
                do_touch = false;
            } else {
            }
        }
        if (do_touch) {
            s32 tw3 = native::wh_find_touching_wrestler(his16, 0x40800000);
            s32 his17 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(his17).touching() = tw3;
        }
        s32 mb1 = mode & 2;
        if (mb1 != 0) {
            s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 ab1 = (s32)nm::view::WrestlerView(w).area_bits() & 2;
            if (ab1 != 0) {
                native::ama_start_animation(w, 0x2DE1, 2);
            } else if (native::sls_early_in_walk_file(w) == 0) {
                s32 mf3 = native::cfg_pick_movement_file(P<void>((s32)step.a), 1, 0);
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), mf3, 3);
            }
        }
    }

    return native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x3F800000, 0, 2) & 0xFFFF;
}

// func_8011D630 (run_editor_question)
// Runs the editor's yes/no question box. `mode` selects the question (0 = none); a new mode builds
// the panel and its two text lines, left/right move between No and Yes, B or "No" cancels, and "Yes"
// carries the action out (store or discard the edit, reload the record, or leave the page).
// Returns 1 while the question is in control, else 0.
s32 gla_run_editor_question(u32 mode, s32 editor) {
    // Handle the two preview-transition modes (7 and 8).
    u8 cur_mode = nm::editor_question_mode();
    if (cur_mode == 7u) {
        native::menu_hide_page_for_preview(editor, P<s8>(nm::addr::editor_question_mode));
        return 1;
    }

    u32 mode_b = mode & 0xFFu;
    if (cur_mode == 8u) {
        native::gta_restore_page_after_preview(editor, P<s8>(nm::addr::editor_question_mode));
        if (nm::editor_question_mode() == 0u) {
            nm::ref<s8>(nm::addr::reset_choice) = 0;
        }
        return 1;
    }
    if (mode_b == 0u) {
        return 0;
    }

    // Helpers: send a widget command; close the question's widgets.
    auto mwc = [&](s32 id, s32 cmd, s32 a3, s32 a4 = 0, s32 a5 = 0) {
        native::gwm_menu_widget_command(0, id, cmd, a3, a4, a5);
    };
    auto close_q_widgets = [&]() {
        mwc(0x3F, 0xF, 5);
        mwc(0x40, 0xF, 5);
        mwc(0x41, 0xF, 5);
        mwc(0x46, 0xF, 5);
        mwc(0x48, 0xF, 5);
        mwc(0x47, 0xF, 5);
        mwc(0x49, 0xF, 5);
    };

    // New question: build the panel, both text lines and the Yes/No buttons.
    if (mode_b != (u32)cur_mode) {
        u32 m_m1 = mode_b - 1u;
        nm::editor_question_mode() = (u8)mode;
        nm::editor_question_choice() = 0u;
        s32 panel_style = 0;
        if (m_m1 < 6u) {
            if (mode_b == 3u || mode_b == 4u) {
                panel_style = 1;
            }
        }
        native::gla_make_panel_widget(0, 0x3F, 0xA0, 0x78, 0xC8, 0x64, -1, -1, panel_style);
        mwc(0x3F, 0xA, -0x1388);

        P<void> entry(nm::addr::editor_question_mode_texts + mode_b * 8u);
        s32 t1 = *P<s32>(entry);
        native::gwm_make_text_widget(0, 0x40, 0xA0, 0x69, 0xA, 0xA, t1, 5, -1, -1);
        s32 t2 = nm::view::PairWordView(entry).second();
        native::gwm_make_text_widget(0, 0x41, 0xA0, 0x73, 0xA, 0xA, t2, 5, -1, -1);

        mwc(0x40, 0xA, -0x2710);
        mwc(0x41, 0xA, -0x2710);
        mwc(0x48, 0x24, 0);
        mwc(0x49, 0x24, 1);
        mwc(0x46, 2, 0x78, 0x98);
        mwc(0x48, 2, 0x78, 0x98);
        mwc(0x3F, 0x10, 3);
        mwc(0x40, 0x10, 3);
        mwc(0x41, 0x10, 3);
        mwc(0x46, 0x10, 3);
        mwc(0x48, 0x10, 3);
        mwc(0x47, 0x10, 3);
        mwc(0x49, 0x10, 3);
        return 1;
    }

    // Left/right: move the highlight between the two answers.
    if ((nm::view::EditorStateView(editor).pressed() & 0x200u) != 0u) {
        u8 ch = nm::editor_question_choice();
        if (ch == 0u) {
            native::menu_play_sound_panned(0x401, 0x80);
            nm::editor_question_choice() = 1u;
            mwc(0x48, 0x24, 1);
            mwc(0x49, 0x24, 0);
        }
    }
    if ((nm::view::EditorStateView(editor).pressed() & 0x100u) != 0u) {
        u8 ch = nm::editor_question_choice();
        if (ch != 0u) {
            native::menu_play_sound_panned(0x401, 0x80);
            nm::editor_question_choice() = 0u;
            mwc(0x48, 0x24, 0);
            mwc(0x49, 0x24, 1);
        }
    }

    // Helpers: finish (clearing the editor's input block when no question remains) and cancel.
    auto do_block49 = [&]() -> s32 {
        if (nm::editor_question_mode() == 0u) {
            if (!nm::state::zero_editor_pad_at(static_cast<u32>(editor + 4))) { native::mem_zero_bytes(editor + 4, 0x14); }
            return 0;
        }
        return 1;
    };
    auto do_cancel = [&]() -> s32 {
        native::menu_play_sound_panned(0x403, 0x80);
        close_q_widgets();
        nm::editor_question_mode() = 0u;
        return do_block49();
    };

    // A on "Yes": perform the action for this question.
    u16 prs = nm::view::EditorStateView(editor).pressed();
    if ((prs & 0x8000u) == 0u) {
        s32 b14 = (s32)(prs & 0x4000u);
        return (b14 != 0) ? do_cancel() : do_block49();
    }

    u8 ch3 = nm::editor_question_choice();
    if (ch3 == 0u) {
        return do_cancel();
    }

    bool do_leave_page = false;
    if (mode_b < 7u) {
        switch (mode_b) {
        case 1:
        case 2: {
            nm::editor_preview_flags() = 0;
            native::menu_play_sound_panned(0x413, 0x80);
            s32 ek = nm::view::EditorStateView(editor).edit_kind();
            if (ek == 1) {
                const s32 esup = nm::view::EditorStateView(editor).superstar();
                native::roster_editor_moves_capture(esup, static_cast<u32>(editor + 0x580));
                native::menu_load_editor_record_and_moves(editor, esup, nm::view::EditorStateView(editor).costume());
                native::chs_store_edited_looks(0, 0);
                ek = nm::view::EditorStateView(editor).edit_kind();
            }
            if (ek == 2) {
                const s32 esup = nm::view::EditorStateView(editor).superstar() & 0x7FFF;
                native::roster_editor_moves_capture(esup, static_cast<u32>(editor + 0x580));
                native::menu_load_editor_record_and_moves(editor, esup, nm::view::EditorStateView(editor).costume());
                for (s32 nc = 1; nc < 4; ++nc) {
                    s32 rec = native::mn_superstar_roster_record(nm::view::EditorStateView(editor).superstar() & 0x7FFF, nc);
                    native::mem_copy_memory(editor + 0x268, rec, 0x4E);
                }
                native::chs_store_edited_looks(0, 1);
            }
            mwc(0x31, 0x12, 5);
            mwc(0x34, 0x12, 5);
            do_leave_page = true;
            break;
        }
        case 3:
        case 4:
            mwc(0x31, 0x12, 5);
            mwc(0x34, 0x12, 5);
            nm::editor_preview_flags() = 0;
            do_leave_page = true;
            break;
        case 5:
            native::ovl_reload_roster_record_into_editor(editor, 1);
            close_q_widgets();
            if (!nm::state::zero_editor_pad_at(static_cast<u32>(editor + 4))) { native::mem_zero_bytes(editor + 4, 0x14); }
            mwc(0x36, 0xF, 5);
            native::brc_flip_widget_pool();
            native::photos_caw_main_preview(editor);
            nm::editor_question_mode() = 0u;
            break;
        case 6:
            native::ovl_reload_roster_record_into_editor(editor, 2);
            close_q_widgets();
            if (!nm::state::zero_editor_pad_at(static_cast<u32>(editor + 4))) { native::mem_zero_bytes(editor + 4, 0x14); }
            nm::editor_question_mode() = 0u;
            break;
        default:
            do_leave_page = true;
            break;
        }
    } else {
        do_leave_page = true;
    }

    // Leaving the page: fade its widgets, restore the scene for the preview modes and go back a page.
    if (do_leave_page) {
        nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
        for (s32 i = 0; i < 6; ++i) {
            mwc(i + 0x17, 0xF, 5);
            mwc(i + 0x1D, 0xF, 5);
        }
        mwc(0x23, 0xF, 5, 0, 3);
        mwc(0x2D, 0xF, 5);
        mwc(0x2E, 0xF, 5);
        mwc(0x36, 0xF, 5);
        mwc(0x35, 0xF, 5);
        mwc(0x2B, 0x12, 5);
        mwc(0x33, 0x12, 5);
        mwc(0x2F, 0x12, 5);
        mwc(0x4C, 0x12, 5);
        close_q_widgets();
        s32 is_4 = (mode_b == 4u);
        if (mode_b == 2u || is_4 != 0) {
            native::cam_set_edit_mode(0);
            native::gla_set_up_move_preview(-1, 0, 0, editor);
            native::scene_show_arena(0);
            native::qcs_show_page_box(1);
            if (nm::view::EditorStateView(editor).edit_kind() == 1) {
                mwc(4, 0, 0x80);
                mwc(5, 0, 0x80);
                mwc(6, 0, 0x80);
                mwc(7, 0, 0x80);
            }
            for (s32 sl = 0; sl < 4; ++sl) {
                native::wh_clear_slot_loaded(sl);
            }
            native::mn_set_widget_close_frames(1);
        }
        mwc(0x4A, 0x12, 5);
        if (nm::view::EditorStateView(editor).edit_kind() == 2) {
            nm::editor_question_mode() = 7u;
            return 1;
        }
        s32 bp = nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).back_page();
        nm::editor_question_mode() = 0u;
        nm::view::EditorStateView(editor).page() = bp;
        return do_block49();
    }
    return 0;
}

// func_80108A5C (editor_top_page_run)
// Runs the editor's top page for one frame: handles its dialogs (Controller Pak save and repair),
// moves the cursor up/down with a glide and streak effects, opens the chosen sub-page with A (the
// third entry first reads the Game Boy cartridge or Controller Pak data) and goes back with B.
void gla_editor_top_page_run(s32 editor) {
    s32 menu_pages[4] = {
        nm::editor_top_menu_pages(),
        *P<s32>(nm::addr::editor_top_param_0),
        *P<s32>(nm::addr::editor_top_param_1),
        *P<s32>(nm::addr::editor_top_param_2),
    };

    s32 streak_dir = 0;
    // A page dialog is running or has just finished: act on its result.
    s32 dlg_run = native::gam_run_page_dialog(editor);
    if (dlg_run == 1) {
        return;
    }

    if (dlg_run == 3) {
        s32 res = native::mn_page_dialog_result();
        s32 lt6 = res < 6;
        if (res == 5) {
            s32 sres = native::ctrl_save_to_controller_pak(0);
            native::sh_empty_801388D0();
            native::glc2_show_page_dialog(sres, 0);
            return;
        }
        if (lt6 != 0) {
            if (res == -2) {
                native::glc2_show_page_dialog(4, 2);
                return;
            }
        } else {
            s32 lt12 = res < 0xC;
            s32 lt10 = res < 0xA;
            if (lt12 != 0 && lt10 == 0) {
                s32 rep = native::save_repair_pak_id();
                native::sh_empty_801388D0();
                s32 is5 = rep == 5;
                if (rep == 0xA || is5 != 0) {
                    native::glc2_show_page_dialog(4, 2);
                } else if (rep == 0) {
                    native::glc2_show_page_dialog(6, 2);
                } else {
                    native::glc2_show_page_dialog(static_cast<s32>(rep), 0);
                }
                return;
            }
        }
    }

    // Up/down: move the cursor with wrap-around, re-highlight the row, glide the pointer and spawn streaks.
    u32 pg = static_cast<u32>(nm::view::EditorStateView(editor).page());
    u16 rep = nm::view::EditorStateView(editor).repeating();
    s32 old_cur = nm::view::EditorPageView(pg).cursor();
    if ((rep & 0x400u) != 0u) {
        s32 nxt = old_cur + 1;
        nm::view::EditorPageView(pg).cursor() = nxt;
        streak_dir = 2;
        if (nxt >= nm::parameter_points_left()) {
            nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = 0;
        }
    }
    if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0u) {
        u32 pg3 = static_cast<u32>(nm::view::EditorStateView(editor).page());
        s32 prev = nm::view::EditorPageView(pg3).cursor() - 1;
        nm::view::EditorPageView(pg3).cursor() = prev;
        if (prev < 0) {
            nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor() = nm::parameter_points_left() - 1;
        }
        streak_dir = 0;
    }

    s32 cur3 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
    if (cur3 != old_cur) {
        native::menu_play_sound_panned(0x401, 0x80);
        native::gwm_menu_widget_command(1, static_cast<s32>(nm::page_list_widget() + old_cur), 0x17, 0, 0, 0);
        s32 cur_pg6 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        native::gwm_menu_widget_command(1, static_cast<s32>(nm::page_list_widget() + cur_pg6), 0x17, 1, 0, 0);
        f32 glide_x = 80.0f;
        s32 cur_pg7 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        f32 glide_y = ((f32)cur_pg7 * 20.0f) + 70.0f;
        native::gwm_widget_glide_to(0, 0xA, 1, glide_x, glide_y, 0);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x), LIFT_TRUNC_W_S(glide_y) - 8, 0, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x), LIFT_TRUNC_W_S(glide_y) + 8, 0, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x) - 0x32, LIFT_TRUNC_W_S(glide_y), 1, streak_dir);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x) + 0x32, LIFT_TRUNC_W_S(glide_y), 1, streak_dir);
    }

    // A: set the header picture and music for the chosen entry and switch to its page.
    u16 prs = nm::view::EditorStateView(editor).pressed();
    s32 b15 = (s32)(prs & 0x8000u);
    if (b15 != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        const bool shop_on = native::logic_shop_enabled() != 0;
        s32 cur6 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
        s32 logical_cur = (!shop_on && cur6 == 1) ? 2 : cur6;
        s32 pg_idx = menu_pages[logical_cur];
        P<s32> next_pg(editor + (pg_idx * 0x14 + 0x20));

        bool do_transition = true;
        if (logical_cur == 1) {
            native::gla_make_picture_widget(0, 0x38, 0x9B, 0x1E, 0x40, 0x10, 0x4A2C, 0x4A2B, -1, -1, 0);
            nm::view::EditorStateView(editor).music() = 0x13;
        } else {
            s32 lt2 = logical_cur < 2;
            if (lt2 != 0) {
                if (logical_cur == 0) {
                    native::gla_make_picture_widget(0, 0x38, 0xAB, 0x1E, 0x60, 0x10, 0x4A38, 0x4A37, -1, -1, 0);
                    nm::view::EditorStateView(editor).music() = 0x14;
                }
            } else if (logical_cur != 2) {
            } else {
                // Third entry: read the saved data first and choose the page by where it came from; errors show a dialog.
                nm::page_streaks_off() = 1;
                s32 gb = native::hfs_read_gb_save();
                next_pg = P<s32>(editor + 0x200);
                bool pak_ok = false;
                if (gb == 0) {
                    nm::view::EditorStateView(editor).edit_kind() = 8;
                    pak_ok = true;
                } else {
                    s32 tp = native::util_transfer_pak_result();
                    s32 gb_mask = gb & 0xB;
                    bool check_pak = false;
                    if (gb_mask != 0) {
                        s32 tp11 = (tp == 0xB);
                        if (tp == 1 || tp11 != 0) {
                            check_pak = true;
                        }
                    }
                    if (check_pak) {
                        s32 lres = native::gea_load_created_superstars_from_pak(0);
                        next_pg = P<s32>(editor + 0x1EC);
                        if (lres == 0) {
                            nm::view::EditorStateView(editor).edit_kind() = 7;
                            pak_ok = true;
                        } else {
                            native::sh_empty_801388D0();
                            native::glc2_show_page_dialog(lres, 0);
                            do_transition = false;
                        }
                    } else {
                        native::sh_empty_801388D0();
                        native::glc2_show_page_dialog(2, 2);
                        do_transition = false;
                    }
                }
                if (pak_ok) {
                    native::gla_make_picture_widget(0, 0x38, 0x9B, 0x1E, 0x40, 0x10, 0x4A06, 0x4A05, -1, -1, 0);
                    nm::view::EditorStateView(editor).music() = 0x15;
                    nm::view::EditorStateView(editor).edit_mode() = 0;
                }
            }
        }

        // Fade the other entries, slide the header in and make the new page current.
        if (do_transition) {
            s32 ppl = nm::parameter_points_left();
            if (ppl > 0) {
                s32 i = 0;
                do {
                    s32 c7 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).cursor();
                    s32 cmd;
                    s32 a3;
                    s32 wid;
                    if (i != c7) {
                        cmd = 0xF;
                        a3 = 5;
                        wid = nm::page_list_widget() + i;
                    } else if (i == 3) {
                        cmd = 0xF;
                        a3 = 5;
                        wid = nm::page_list_widget() + 3;
                    } else {
                        cmd = 0x1B;
                        a3 = 0;
                        wid = nm::page_list_widget() + i;
                    }
                    i += 1;
                    native::gwm_menu_widget_command(1, wid, cmd, a3, 0, 0);
                    s32 more = i < nm::parameter_points_left();
                    if (more == 0) {
                        break;
                    }
                } while (true);
            }
            native::gwm_menu_widget_command(0, 0x38, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(0, 0x38, 0, 0, -0xC8, 0);
            nm::view::EditorStateView(editor).page() = static_cast<s32>(next_pg.a);
            if (next_pg != P<s32>(0u)) {
                nm::view::EditorPageView(next_pg).back_page() = nm::view::EditorStateView(editor).page_number();
            }
            s32 pnum = nm::view::EditorStateView(editor).page_number();
            s32 pcur = nm::view::EditorPageView(pnum).cursor();
            s32 plogical = (!shop_on && pcur == 1) ? 2 : pcur;
            if (menu_pages[plogical] == 0x10) {
                P<void> rec(editor + 0x160);
                for (s32 s0 = 0x10; s0 < 0x13; ++s0) {
                    nm::view::EditorPageView(rec).back_page() = nm::view::EditorStateView(editor).page_number();
                    rec += 0x14;
                }
            }
        }
        return;
    }

    // B: fade the list and return to the previous page.
    s32 b14 = (s32)(prs & 0x4000u);
    if (b14 != 0) {
        native::menu_play_sound_panned(0x403, 0x80);
        s32 plw = nm::page_list_widget();
        native::gwm_menu_widget_command(1, plw, 0xF, 5, 0, nm::parameter_points_left());
        s32 bp = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(editor).page())).back_page();
        nm::view::EditorStateView(editor).page() = bp;
    }
}

// func_80113860 (wrestler_state_69_75_pin_count_man)
// Wrestler state handler (states 69-75, the man being pinned or held for a count). Phase 0 starts
// the pin animation and sets how long he stays down; phase 1 counts it down (mashing speeds the
// kick-out) and reacts to rope breaks and the count; phase 2 plays the result; phases 3-4 handle a
// dive landing on the pin and turning with the attacker.
void gla_wrestler_state_69_75_pin_count_man(P<void> step) {
    s32 his = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 push_res = native::ama_push_out_of_walls_with_partners(his, tgt, 0, 0);

    u32 phase = static_cast<u32>(nm::view::WrestlerView(his).phase());
    if (phase >= 5u) {
        return;
    }

    auto inc_phase = [&]() {
        u32 np = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
        nm::view::WrestlerView(his).phase() = np;
    };

    switch (phase) {
    // Phase 0: pin animation, down time, pin tally and whether this pin can be counted.
    case 0: {
        nm::view::WrestlerView(his).flags_80() = (u16)(nm::view::WrestlerView(his).flags_80() | 0x180u);
        s32 st = nm::view::WrestlerView(his).state();
        s32 file;
        if (st == 0x45) {
            s16 taf = nm::view::WrestlerView(tgt).anim_file();
            s32 sc0 = (s32)nm::view::WrestlerView(his).state_counter() & 1;
            file = (s32)taf + 1;
            if (sc0 == 0) {
                nm::view::WrestlerView(his).move_value() = -1;
            }
        } else {
            file = nm_arg<s32>(native::movex_anim(tgt, 1));
        }
        native::ama_start_animation(his, file, 1);
        s32 slot_x4 = nm::view::StepContextView(step).slot() * 4;
        *P<s32>(nm::addr::pin_hold_damage_timer + (u32)slot_x4) = 0;
        s32 dt = native::gce_compute_down_time(P<void>((u32)his), P<void>((u32)tgt), 1u, 0);
        u16 tp = static_cast<u16>(nm::view::WrestlerView(his).times_pinned());
        s32 rules = nm::match_rules();
        nm::view::WrestlerView(his).down_timer() = (s16)dt;
        nm::view::WrestlerView(his).times_pinned() = (u16)(tp + 1u);
        if ((rules & 0x20) != 0) {
            s32 rb14 = rules & 0x4000;
            bool allow = (rb14 != 0);
            if (!allow) {
                u32 ab = nm::view::WrestlerView(his).area_bits();
                s32 ab0 = (s32)(ab & 1u);
                allow = (ab0 != 0);
            }
            if (allow && ((nm::view::WrestlerView(his).control_flags() & nm::view::WrestlerView(tgt).control_flags()) & 0x10u) != 0u) {
                nm::view::WrestlerView(his).flags_8a() = (u16)(nm::view::WrestlerView(his).flags_8a() | 0x400u);
            }
        }
        if (nm::view::WrestlerView(his).down_timer() < 0xF) {
            nm::view::WrestlerView(his).down_timer() = 0xF;
        }
        native::gcf_track_mash_presses(P<void>((u32)his), 0, 0, 0);
        nm::view::WrestlerView(his).phase() = static_cast<u32>(nm::view::WrestlerView(his).phase()) + 1u;
        [[fallthrough]];
    }
    // Phase 1: mash to cut the timer; at zero he kicks out. A held pin hurts every 30 frames, and a rope touch breaks it.
    case 1: {
        s32 nf80 = (s32)nm::view::WrestlerView(his).flags_80() | 0x180;
        nm::view::WrestlerView(his).flags_80() = (u16)nf80;
        s32 mash = native::gcf_track_mash_presses(P<void>((u32)his), (s32)nm::view::StepContextView(step).controls_pressed(), 1, 0);
        if (mash == 1) {
            nm::view::WrestlerView(his).down_timer() = (s16)(static_cast<u16>(nm::view::WrestlerView(his).down_timer()) - 1u);
        } else if (mash == 3) {
            nm::view::WrestlerView(his).down_timer() = (s16)(static_cast<u16>(nm::view::WrestlerView(his).down_timer()) - 2u);
        } else if (mash == 4) {
            nm::view::WrestlerView(his).down_timer() = (s16)(static_cast<u16>(nm::view::WrestlerView(his).down_timer()) - 3u);
        }
        u32 dt_m1 = (u32)static_cast<u16>(nm::view::WrestlerView(his).down_timer()) - 1u;
        nm::view::WrestlerView(his).down_timer() = (s16)dt_m1;
        if ((dt_m1 & 0x8000u) != 0u) {
            if (nm::view::StepContextView(step).taunt_input() != 0) {
                nm::view::WrestlerView(his).down_timer() = 0;
            }
            if (nm::view::WrestlerView(his).down_timer() < 0) {
                u16 tbf = nm::view::WrestlerView(tgt).break_flags();
                if ((tbf & 0x1Fu) == 0u) {
                    s32 nbf = (s32)(tbf | 2u);
                    nm::view::WrestlerView(tgt).break_flags() = (u16)nbf;
                    native::wrs_set_current_move(his, 0x13);
                    native::wh_copy_move_to_other(his, his);
                    native::crowd_move(tgt, his, his);
                }
            }
        }
        if (nm::view::WrestlerView(his).state() == 0x4B) {
            s32 sl_off = nm::view::StepContextView(step).slot() * 4;
            *P<s32>(nm::addr::pin_hold_damage_timer + (u32)sl_off) = *P<s32>(nm::addr::pin_hold_damage_timer + (u32)sl_off) + 1;
            s32 gt30 = *P<s32>(nm::addr::pin_hold_damage_timer + (u32)(nm::view::StepContextView(step).slot() * 4)) > 0x1E;
            if (gt30 != 0) {
                native::wh_copy_move_to_other(tgt, his);
                native::cfg_apply_move_damage(tgt, his);
                *P<s32>(nm::addr::pin_hold_damage_timer + (u32)(nm::view::StepContextView(step).slot() * 4)) = 0;
            }
        }
        bool clear_f8a_b10 = false;
        if ((push_res & 0xFFFF) != 0) {
            u16 tbf2 = nm::view::WrestlerView(tgt).break_flags();
            s32 low5 = (s32)(tbf2 & 0x1Fu);
            if (low5 == 0) {
                s32 rb1 = nm::match_rules() & 2;
                if (rb1 != 0) {
                    s32 ab0 = (s32)nm::view::WrestlerView(his).area_bits() & 1;
                    if (ab0 != 0) {
                        if ((nm::match_flags() & 0x80000) != 0) {
                            s32 nbf = (s32)(tbf2 | 0x100u);
                            nm::view::WrestlerView(tgt).break_flags() = (u16)nbf;
                        } else {
                            nm::view::WrestlerView(tgt).break_flags() = (u16)(tbf2 | 4u);
                            s32 cf4 = (s32)((nm::view::WrestlerView(his).control_flags() & nm::view::WrestlerView(tgt).control_flags()) & 0x10u);
                            if (cf4 != 0) {
                                native::crowd_rope_break();
                            }
                        }
                    }
                }
                clear_f8a_b10 = ((nm::view::WrestlerView(tgt).break_flags() & 0x1Fu) != 0u);
            } else {
                clear_f8a_b10 = true;
            }
        } else {
            clear_f8a_b10 = ((nm::view::WrestlerView(tgt).break_flags() & 0x1Fu) != 0u);
        }
        if (clear_f8a_b10) {
            nm::view::WrestlerView(his).flags_8a() = (u16)(nm::view::WrestlerView(his).flags_8a() & 0xFBFFu);
        }
        // The count has been decided: play the matching animation.
        u16 tbf4 = nm::view::WrestlerView(tgt).break_flags();
        if ((tbf4 & 0x20u) != 0u) {
            s32 file2;
            if (nm::view::WrestlerView(his).state() == 0x45) {
                s16 taf2 = nm::view::WrestlerView(tgt).anim_file();
                file2 = (s32)taf2 + 1;
            } else {
                s32 b3 = (s32)(tbf4 & 8u);
                s32 slot_arg = ((tbf4 & 0x10u) != 0u) ? 7 : ((b3 != 0) ? 5 : 3);
                file2 = nm_arg<s32>(native::movex_anim(tgt, slot_arg));
            }
            native::ama_start_animation(his, file2, 6);
            inc_phase();
        } else {
        }
        break;
    }
    // Phase 2: when the animation ends, go to the next state (staying down when the fall counted).
    case 2: {
        native::maf_break_backstage_object_at_impact(his);
        s16 afl = nm::view::WrestlerView(his).anim_frames_left();
        if (afl <= 0) {
            native::wrs_finish_animation_file(his);
            if ((nm::match_rules() & 0x80000) != 0) {
                s32 nf = (s32)nm::view::WrestlerView(his).flags_8a() | 0x10;
                nm::view::WrestlerView(his).flags_8a() = (u16)nf;
                native::wh_change_state(his, 0x30);
                s32 nmf = (s32)(nm::view::WrestlerView(his).match_flags() & 0xFFFCu);
                nm::view::WrestlerView(his).match_flags() = (u16)nmf;
            } else {
                bool after_anim = false;
                if (nm::view::WrestlerView(his).state() == 0x45) {
                    s32 mfb0 = (s32)nm::view::WrestlerView(his).match_flags() & 1;
                    after_anim = (mfb0 != 0);
                } else {
                    s32 ab_m = (s32)nm::view::WrestlerView(his).area_bits() & 0x3C4;
                    if (ab_m != 0) {
                        after_anim = true;
                    } else {
                        s32 tmr = static_cast<s32>(P<void>(nm::view::WrestlerView(tgt).move_record()).a);
                        s32 mw20 = nm::view::MoveRecordView(tmr).flags();
                        s32 mb2 = mw20 & 4;
                        if (mb2 != 0) {
                            after_anim = true;
                        } else {
                            u32 bf = nm::view::WrestlerView(his).break_flags();
                            s32 bfb6 = (s32)(bf & 0x40u);
                            if (bfb6 != 0) {
                                after_anim = true;
                            } else {
                                u32 mf3 = nm::view::WrestlerView(his).match_flags();
                                s32 mfb0 = (s32)(mf3 & 1u);
                                after_anim = (mfb0 != 0);
                            }
                        }
                    }
                }
                if (after_anim) {
                    native::gcf_state_after_animation(his);
                } else {
                    s32 nf = (s32)nm::view::WrestlerView(his).flags_8a() | 0x10;
                    nm::view::WrestlerView(his).flags_8a() = (u16)nf;
                    native::wh_change_state(his, 0x30);
                }
            }
        }
        break;
    }
    // Phases 3-4: take the damage of a move landing on the pin, then turn alongside the attacker until it is over.
    case 3: {
        s32 nf80 = (s32)nm::view::WrestlerView(his).flags_80() | 9;
        nm::view::WrestlerView(his).flags_80() = (u16)nf80;
        native::ama_start_animation(his, 0x3265, 1);
        native::wh_copy_move_to_other(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a)), his);
        s32 other2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a);
        s32 df7 = (s32)nm::view::WrestlerView(other2).dive_flags() & 0x80;
        if (df7 != 0) {
            s8 mds = nm::view::WrestlerView(his).move_damage_scale();
            s32 nmds = LIFT_TRUNC_W_D((f64)mds * nm::f64_1p25_3());
            nm::view::WrestlerView(his).move_damage_scale() = (s8)nmds;
        }
        native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a), his);
        inc_phase();
        break;
    }
    case 4: {
        s32 nf80 = (s32)nm::view::WrestlerView(his).flags_80() | 9;
        s32 facing = nm::view::WrestlerView(his).facing();
        nm::view::WrestlerView(his).flags_80() = (u16)nf80;
        s32 adiff = native::math_angle_difference(facing, nm::view::WrestlerView(tgt).facing());
        s32 tang = native::math_add_angles(nm::view::WrestlerView(tgt).facing(), static_cast<s32>((adiff < 0) ? -0x400 : 0x400));
        native::pmc_turn_toward(his, tang, 0x16, 0);
        if (nm::view::WrestlerView(his).anim_frames_left() <= 0 && nm::view::WrestlerView(tgt).phase() != 3) {
            native::eng_set_phase(his, 0);
            s32 nsc = (s32)nm::view::WrestlerView(his).state_counter() | 1;
            nm::view::WrestlerView(his).state_counter() = (u16)nsc;
        }
        break;
    }
    }
}

// func_80139B90 (make_picture_part_widget)
// Builds a menu widget showing part of a picture: a quad of the given size centred on (x, y) with
// texture coordinates (u, arg9)-(arg10, arg11). `flags` selects the draw kind (plain, alpha mask
// built from the palette, or tinted) and is passed to the picture loader.
void gla_make_picture_part_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, u16 picture_file, u16 palette_file, s32 u, s32 arg9, s32 arg10, s32 arg11, s32 parent, s32 after, s32 flags) {
    // Find the widget, link it into the tree and reset it with room for four vertices.
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }
    if (parent != -1) {
        s32 pw = native::pmc_menu_widget_pointer(pool, parent);
        if (pw == 0) {
            return;
        }
        native::menu_add_widget_child(P<s32>(pw), widget);
    } else if (after != -1) {
        s32 aw = native::pmc_menu_widget_pointer(pool, after);
        if (aw == 0) {
            return;
        }
        native::menu_append_widget_sibling(aw, widget);
    }

    P<void> w(widget);
    P<void> draw_obj = nm::view::WidgetView(w).draw_object();
    nm::view::WidgetView(w).mode() = (s8)0x80;
    nm::view::WidgetView(w).effects() = 0;
    if (draw_obj != P<void>(0u)) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    P<void> dl = nm::view::WidgetView(w).display_list();
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    if (nm::view::WidgetView(w).vertex_count() < 4) {
        s32 old_v = nm::view::WidgetView(w).vertices();
        if (old_v != 0) {
            native::mem_heap_free(old_v);
            nm::view::WidgetView(w).vertices() = 0;
        }
        nm::view::WidgetView(w).vertex_count() = 4;
        nm::view::WidgetView(w).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x40));
    }

    // Placement matrix, picture and palette, then the four corner vertices.
    nm::view::WidgetView(w).scale_x() = 1.0f;
    s32 sx_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(w).scale_x()));
    nm::view::WidgetView(w).x() = (f32)x;
    nm::view::WidgetView(w).unknown_21() = 1;
    nm::view::WidgetView(w).y() = (f32)y;
    nm::view::WidgetView(w).angle() = 0.0f;    nm::view::WidgetView(w).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(w).x(), nm::view::WidgetView(w).y(), nm::view::WidgetView(w).angle(), nm_arg<f32>(sx_bits), nm::view::WidgetView(w).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));

    s32 handle = widget + 0xE4;
    native::sls_release_widget_picture(handle);
    nm::view::WidgetView(w).picture_file() = picture_file;
    nm::view::WidgetView(w).palette_file() = palette_file;
    native::glc_get_widget_picture((s32)(s16)picture_file, (s32)(s16)palette_file, handle, flags);

    P<void> pic = nm::view::WidgetView(w).picture();
    u32 pw = (u32)nm::view::ColourRgb8View(pic).r() + 1u;
    s32 ph = (s32)nm::view::ColourRgb8View(pic).g() + 1;
    s32 pb2 = nm::view::ColourRgb8View(pic).b();

    s16 hw = (s16)(width >> 1);
    s16 mhw = (s16)(-(width >> 1));
    s16 hh = (s16)(height >> 1);
    s16 mhh = (s16)(-(height >> 1));
    s16 s0 = (s16)(u << 5);
    s16 t0 = (s16)(arg9 << 5);
    s16 s1 = (s16)(arg10 << 5);
    s16 t1 = (s16)(arg11 << 5);

    auto write_vtx = [&](s32 iv, s16 vx, s16 vy, s16 vs, s16 vt) {
        P<void> vp(nm::view::WidgetView(w).vertices() + iv * 0x10);
        nm::view::VertexView(vp).x() = vx;
        nm::view::VertexView(vp).y() = vy;
        nm::view::VertexView(vp).z() = 0;
        nm::view::VertexView(vp).flag() = 0;
        nm::view::VertexView(vp).s() = vs;
        nm::view::VertexView(vp).t() = vt;
        nm::view::VertexView(vp).r() = (s8)0xFF;
        nm::view::VertexView(vp).g() = (s8)0xFF;
        nm::view::VertexView(vp).b() = (s8)0xFF;
        nm::view::VertexView(vp).a_() = 0;
    };
    write_vtx(0, mhw, mhh, s0, t0);
    write_vtx(1, hw, mhh, s1, t0);
    write_vtx(2, mhw, hh, s0, t1);
    write_vtx(3, hw, hh, s1, t1);

    // Draw-kind setup, then the display list: render state, palette load, texture load and the quad.
    s32 draw_kind = flags & ~0x1000;
    if (draw_kind == 1 || draw_kind == 3) {
        s32 mask = native::rom_palette_to_alpha_mask(handle, draw_kind);
        native::glb_do_widget_command(widget, 8, mask, 0);
        draw_kind = 1;
    } else if (draw_kind == 4) {
        native::glb_do_widget_command(widget, 8, -0x505051, 0);
    }

    P<void> g = nm::view::WidgetView(w).display_list();
    auto emit = [&](u32 w0, u32 w1) {
        nm::view::GfxView(g).w0() = (s32)w0;
        nm::view::GfxView(g).w1() = (s32)w1;
        g += 8;
    };
    emit(0xE3000A01u, 0u);
    emit(0xFA000000u, 1u);
    emit(0xFC40C281u, 0xFF87F7FBu);
    if (draw_kind == 2) {
        emit(0xF8000000u, 0xFFFFFFFFu);
        emit(0xE200001Cu, 0x055A4340u);
    } else {
        emit(0xE200001Cu, 0x00504240u);
    }
    emit(0xE3001001u, (draw_kind == 1) ? 0xC000u : 0x8000u);

    emit(0xFD100000u, (u32)nm::view::WidgetView(w).palette() - 0x80000000u);
    emit(0xE8000000u, 0u);
    emit(0xF5000100u, 0x07000000u);
    emit(0xE6000000u, 0u);
    emit(0xF0000000u, (pb2 == 1) ? 0x073FC000u : 0x0703C000u);
    emit(0xE7000000u, 0u);

    u32 pic_phys = static_cast<u32>(P<void>(nm::view::WidgetView(w).picture()).a) - 0x80000000u + 0x8u;
    emit((draw_kind == 1) ? 0xFD700000u : 0xFD500000u, pic_phys);
    emit((draw_kind == 1) ? 0xF5700000u : 0xF5500000u, 0x07080200u);
    emit(0xE6000000u, 0u);

    u32 row_words = (pb2 == 1) ? (pw >> 3) : (pw >> 4);
    u32 num = (row_words != 0u) ? (row_words + 0x7FFu) : 0x800u;
    u32 last_t = (pb2 == 1)
                     ? (((pw * (u32)ph + 1u) >> 1) - 1u)
                     : (((pw * (u32)ph + 3u) >> 2) - 1u);
    if (last_t >= 0x800u) {
        last_t = 0x7FFu;
    }
    u32 dxt = ((row_words != 0u) ? LIFT_DIVU(num, row_words) : num) & 0xFFFu;
    emit(0xF3000000u, ((last_t & 0xFFFu) << 12) | 0x07000000u | dxt);
    emit(0xE7000000u, 0u);

    u32 line_bits = (pb2 == 1)
                        ? (((pw + 7u) >> 3) << 9)
                        : ((((pw >> 1) + 7u) >> 3) << 9);
    u32 tile_w0 = (pb2 == 1)
                      ? ((draw_kind == 1) ? 0xF5680000u : 0xF5480000u)
                      : ((draw_kind == 1) ? 0xF5600000u : 0xF5400000u);
    emit(line_bits | tile_w0, 0x00080200u);
    emit(0xF2000000u, (((((pw - 1u) * 4u) & 0xFFFu) << 12) | (((u32)(ph - 1) * 4u) & 0xFFFu)));
    emit(0x01004008u, (u32)native::os_virtual_to_physical(nm::view::WidgetView(w).vertices()));
    emit(0x06000402u, 0x00020406u);
    emit(0xE7000000u, 0u);
    emit(0xDF000000u, 0u);
}

// func_8013EC90 (make_panel_widget)
// Builds a framed panel widget of the given size from a 3x3 grid of quads, so the 16-texel border
// of the panel picture keeps its size while the middle stretches. Style 1 uses the alternate panel picture.
void gla_make_panel_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, s32 parent, s32 after, s32 style) {
    // Find the widget, link it into the tree and reset it with room for sixteen vertices.
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }
    if (parent != -1) {
        s32 pw = native::pmc_menu_widget_pointer(pool, parent);
        if (pw == 0) {
            return;
        }
        native::menu_add_widget_child(pw, widget);
    } else if (after != -1) {
        s32 aw = native::pmc_menu_widget_pointer(pool, after);
        if (aw == 0) {
            return;
        }
        native::menu_append_widget_sibling(aw, widget);
    }

    P<void> w(widget);
    P<void> draw_obj = nm::view::WidgetView(w).draw_object();
    nm::view::WidgetView(w).mode() = (s8)0x80;
    nm::view::WidgetView(w).effects() = 0;
    if (draw_obj != P<void>(0u)) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    P<void> dl = nm::view::WidgetView(w).display_list();
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    if (nm::view::WidgetView(w).vertex_count() < 0x10) {
        s32 old_v = nm::view::WidgetView(w).vertices();
        if (old_v != 0) {
            native::mem_heap_free(old_v);
            nm::view::WidgetView(w).vertices() = 0;
        }
        nm::view::WidgetView(w).vertex_count() = 0x10;
        nm::view::WidgetView(w).vertices() = nm_arg<s32>(native::mem_heap_alloc(0x100));
    }

    // Placement matrix and picture; then a 4x4 grid of vertices with fixed-width borders.
    nm::view::WidgetView(w).scale_x() = 1.0f;
    s32 sx_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(w).scale_x()));
    nm::view::WidgetView(w).x() = (f32)x;
    nm::view::WidgetView(w).unknown_21() = 1;
    nm::view::WidgetView(w).y() = (f32)y;
    nm::view::WidgetView(w).angle() = 0.0f;    nm::view::WidgetView(w).scale_y() = 1.0f;
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm::view::WidgetView(w).x(), nm::view::WidgetView(w).y(), nm::view::WidgetView(w).angle(), nm_arg<f32>(sx_bits), nm::view::WidgetView(w).scale_y());
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));

    s32 handle = widget + 0xE4;
    native::sls_release_widget_picture(handle);
    nm::view::WidgetView(w).picture_file() = 0x4A4C;
    nm::view::WidgetView(w).palette_file() = 0x4A4B;
    s32 pic_file = (style == 1) ? 0x4A4E : 0x4A4C;
    s32 pal_file = (style == 1) ? 0x4A4D : 0x4A4B;
    native::glc_get_widget_picture(pic_file, pal_file, handle, 0);

    P<void> pic = nm::view::WidgetView(w).picture();
    s32 pw = (s32)nm::view::SmallPictureHeaderView(pic).width_minus1() + 1;
    s32 ph = (s32)nm::view::SmallPictureHeaderView(pic).height_minus1() + 1;
    s32 hw = width >> 1;
    s32 hh = height >> 1;
    s16 xs[4] = {(s16)(-hw), (s16)(-hw + 0x10), (s16)(hw - 0x10), (s16)hw};
    s16 ys[4] = {(s16)(-hh), (s16)(-hh + 0x10), (s16)(hh - 0x10), (s16)hh};
    s16 ss[4] = {0, 0x200, (s16)((pw - 0x10) << 5), (s16)(pw << 5)};
    s16 ts[4] = {0, 0x200, (s16)((ph - 0x10) << 5), (s16)(ph << 5)};

    P<void> vp(nm::view::WidgetView(w).vertices());
    for (s32 row = 0; row < 4; ++row) {
        for (s32 col = 0; col < 4; ++col) {
            nm::view::VertexView(vp).x() = xs[col];
            nm::view::VertexView(vp).y() = ys[row];
            nm::view::VertexView(vp).z() = 0;
            nm::view::VertexView(vp).flag() = 0;
            nm::view::VertexView(vp).s() = ss[col];
            nm::view::VertexView(vp).t() = ts[row];
            nm::view::VertexView(vp).r() = (s8)0xFF;
            nm::view::VertexView(vp).g() = (s8)0xFF;
            nm::view::VertexView(vp).b() = (s8)0xFF;
            nm::view::VertexView(vp).a_() = 0;
            vp += 0x10;
        }
    }

    // Display list: render state, palette and texture load, then eighteen triangles for the nine cells.
    P<void> g = nm::view::WidgetView(w).display_list();
    auto emit = [&](u32 w0, u32 w1) {
        nm::view::GfxView(g).w0() = (s32)w0;
        nm::view::GfxView(g).w1() = (s32)w1;
        g += 8;
    };
    emit(0xE3000A01u, 0u);
    emit(0xFA000000u, 1u);
    emit(0xFC40C281u, 0xFF87F7FBu);
    emit(0xE200001Cu, 0x00504240u);
    emit(0xE3001001u, 0x8000u);
    emit(0xFD100000u, (u32)nm::view::WidgetView(w).palette() - 0x80000000u);
    emit(0xE8000000u, 0u);
    emit(0xF5000100u, 0x07000000u);
    emit(0xE6000000u, 0u);
    emit(0xF0000000u, 0x0703C000u);
    emit(0xE7000000u, 0u);
    emit(0xFD500000u, static_cast<u32>(P<void>(nm::view::WidgetView(w).picture()).a) - 0x80000000u + 0x8u);
    emit(0xF5500000u, 0x07080200u);
    emit(0xE6000000u, 0u);

    s32 w_rnd = (pw < 0) ? (pw + 0xF) : pw;
    s32 row_words = w_rnd >> 4;
    s32 num = (row_words > 0) ? (row_words + 0x7FF) : 0x800;
    s32 last_t = (((pw * ph) + 3) >> 2) - 1;
    if (last_t >= 0x800) {
        last_t = 0x7FF;
    }
    s32 dxt = ((row_words > 0) ? LIFT_DIV(num, row_words) : num) & 0xFFF;
    emit(0xF3000000u, (u32)(((last_t & 0xFFF) << 12) | 0x07000000 | dxt));
    emit(0xE7000000u, 0u);
    emit((((u32)((pw >> 1) + 7) >> 3) << 9) | 0xF5400000u, 0x00080200u);
    emit(0xF2000000u, (u32)(((((pw - 1) * 4) & 0xFFF) << 12) | (((ph - 1) * 4) & 0xFFF)));
    emit(0x01010020u, (u32)native::os_virtual_to_physical(nm::view::WidgetView(w).vertices()));

    for (s32 r = 0; r < 3; ++r) {
        for (s32 c = 0; c < 3; ++c) {
            s32 cv = c + r * 4;
            u32 vc = (u32)((cv + 4) << 9) & 0xFE00u;
            u32 vb = (u32)((cv + 1) * 2) & 0xFFu;
            u32 w0 = (((u32)(cv * 2) & 0xFFu) << 16) | vc | vb | 0x06000000u;
            u32 w1 = (vb << 16) | vc | ((u32)((cv + 5) * 2) & 0xFFu);
            emit(w0, w1);
        }
    }
    emit(0xE7000000u, 0u);
    emit(0xDF000000u, 0u);
}

// func_801278C4 (wrestler_state_82_grappled_man)
// Wrestler state handler (state 82, the man caught in a grapple). Phases 0-1 lock up with the
// attacker; phase 2 is the held tie-up, where he struggles and waits for the attacker's move, a
// release or a reversal; the later phases play being thrown into the move, a reversal of the hold
// (swapping roles with the attacker) and the break-away animations.
void gla_wrestler_state_82_grappled_man(P<void> step) {
    P<void> his0 = nm::view::StepContextView(step).his_record();
    nm::view::WrestlerView(his0).flags_8a() = (u16)(nm::view::WrestlerView(his0).flags_8a() | 0x2000u);

    P<void> his2 = nm::view::StepContextView(step).his_record();
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his2).phase());
    if (phase >= 0xBu) {
        return;
    }

    auto inc_phase = [&]() {
        P<void> h = nm::view::StepContextView(step).his_record();
        u32 np = static_cast<u32>(nm::view::WrestlerView(h).phase()) + 1u;
        nm::view::WrestlerView(h).phase() = np;
    };

    switch (phase) {
    // Phases 0-1: start and step the lock-up; a late counter-grab jumps to the role swap (phase 8).
    case 0: {
        P<void> h = nm::view::StepContextView(step).his_record();
        s32 ntb = (s32)nm::view::WrestlerView(h).tie_up_bits() & 0xF0;
        nm::view::WrestlerView(h).tie_up_bits() = (u8)ntb;
        native::gea_start_grapple_tie_up_man(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_steps() = 0u;
        inc_phase();
        [[fallthrough]];
    }
    case 1: {
        P<void> h6 = nm::view::StepContextView(step).his_record();
        s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        u16 cp = nm::view::StepContextView(step).controls_pressed();
        native::wrs_roll_grapple_struggle((s32)h6.a, tgt, (s32)cp);
        P<void> h7 = nm::view::StepContextView(step).his_record();
        s32 nss = (s32)static_cast<u16>(nm::view::WrestlerView(h7).slide_steps()) + 1;
        nm::view::WrestlerView(h7).slide_steps() = (u16)nss;
        if (native::wrs_step_grapple_tie_up_man(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a))) != 0) {
            if ((nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags() & 0x200000) != 0) {
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 8u;
            } else {
                inc_phase();
            }
        }
        break;
    }
    // Phase 2: held. Roll the struggle each frame and branch on the attacker's break flags.
    case 2: {
        s32 tgt3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        if ((nm::view::WrestlerView(tgt3).grab_flags() & 0x800) != 0) {
            P<void> h9 = nm::view::StepContextView(step).his_record();
            s32 tgt4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 asb = native::core_push_out_of_walls_carrying((s32)h9.a, tgt4, 0, 0x40800000, 0xFFFFE);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).apron_stick_bits() = (s16)asb;
        } else {
        }
        P<void> h10 = nm::view::StepContextView(step).his_record();
        s32 tgt5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        u16 cp2 = nm::view::StepContextView(step).controls_pressed();
        native::wrs_roll_grapple_struggle((s32)h10.a, tgt5, (s32)cp2);
        P<void> h11 = nm::view::StepContextView(step).his_record();
        nm::view::WrestlerView(h11).slide_steps() = (u16)(static_cast<u16>(nm::view::WrestlerView(h11).slide_steps()) + 1u);
        s32 tgt6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 bf0 = (s32)nm::view::WrestlerView(tgt6).break_flags() & 1;
        if (bf0 != 0) {
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<u32>((s32)nm::view::WrestlerView(tgt6).anim_file() + 1), 1);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 7;
        }
        s32 tgt7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        u16 tbf2 = nm::view::WrestlerView(tgt7).break_flags();
        if ((tbf2 & 8u) != 0u) {
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 9u;
        } else {
            s32 bf1 = (s32)(tbf2 & 2u);
            if (bf1 != 0) {
                native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 4);
            }
        }
        break;
    }
    // Phases 3-4: the attacker chose a move: follow into it, be pushed away, or go back to the hold.
    case 3:
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = static_cast<u32>(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase()) + 1u;
        [[fallthrough]];
    case 4: {
        s32 tgt8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        bool back_to_2 = false;
        if (nm::view::WrestlerView(tgt8).state() == 0x51) {
            u32 bf = nm::view::WrestlerView(tgt8).break_flags();
            s32 bf1 = (s32)(bf & 2u);
            if (bf1 == 0) {
                back_to_2 = true;
            }
        }
        if (back_to_2) {
            P<void> h14 = nm::view::StepContextView(step).his_record();
            u32 np = static_cast<u32>(nm::view::WrestlerView(h14).phase()) - 2u;
            nm::view::WrestlerView(h14).phase() = np;
        } else {
            s32 tgt9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 bf2 = (s32)nm::view::WrestlerView(tgt9).break_flags() & 4;
            if (bf2 != 0) {
                s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 1);
                native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x55);
                native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0x56);
                native::wh_clear_partner_links(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
                P<void> h16 = nm::view::StepContextView(step).his_record();
                nm::view::WrestlerView(h16).flags_88() = (u16)(nm::view::WrestlerView(h16).flags_88() | 4u);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).team_partner_slot() = nm::view::StepContextView(step).target_slot();
                nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).link_slot() = nm::view::StepContextView(step).slot();
                s32 tgf = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags();
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() = tgf;
            } else {
                s32 tgf4 = nm::view::WrestlerView(tgt9).grab_flags();
                bool started_anim = false;
                if ((tgf4 & 0x100) != 0) {
                    s32 tmr = static_cast<s32>(P<void>(nm::view::WrestlerView(tgt9).move_record()).a);
                    s32 mb20 = nm::view::MoveRecordView(tmr).flags() & 0x100000;
                    if (mb20 != 0) {
                        s32 anim = (-((tgf4 & 0x80) != 0) & 0x2F46) | 0x2F44;
                        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), anim, 1);
                        inc_phase();
                        started_anim = true;
                    }
                }
                if (!started_anim) {
                    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 6;
                }
            }
        }
        break;
    }
    // Phases 5-7: finish the push-away or release animations.
    case 5: {
        P<void> h20 = nm::view::StepContextView(step).his_record();
        if (nm::view::WrestlerView(h20).anim_frames_left() == 1) {
            s32 np = nm::view::WrestlerView(h20).phase() + 1;
            nm::view::WrestlerView(h20).phase() = np;
        }
        break;
    }
    case 6: {
        s32 tgt12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 m180 = nm::view::WrestlerView(tgt12).grab_flags() & 0x180;
        s32 file2 = native::movex_anim(tgt12, 1);
        s32 kind = (m180 != 0) ? 1 : 3;
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file2, kind);
        native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x56);
        break;
    }
    case 7: {
        s32 tgt13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 m700 = nm::view::WrestlerView(tgt13).grab_flags() & 0x700;
        if (m700 == 0) {
            native::misc_push_out_of_walls_carrying_until_frame(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 0, 2);
        }
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    }
    // Phase 8: reversal: when the animation ends the two swap roles (states 0x51/0x52) with a fresh hold timer.
    case 8: {
        P<void> h22 = nm::view::StepContextView(step).his_record();
        s16 afl = nm::view::WrestlerView(h22).anim_frames_left();
        if (afl <= 0) {
            native::wrs_finish_animation_file((s32)h22.a);
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x2E85, 1);
            P<void> h24 = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(h24).tie_up_bits() = (u8)(nm::view::WrestlerView(h24).tie_up_bits() & 0xF0u);
            s32 tgt15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 ntb3 = (s32)(nm::view::WrestlerView(tgt15).tie_up_bits() & 0xF0u);
            nm::view::WrestlerView(tgt15).tie_up_bits() = (u8)ntb3;
            s32 tgt16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x51, tgt16, 0x52);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).phase() = 2u;
            nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).phase() = 2;
            nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).slide_steps() = 0;
            s32 tgt19 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(tgt19).grab_flags() = nm::view::WrestlerView(tgt19).grab_flags() & 0x804;
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() = nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).grab_flags() | 0x80;
            P<void> h28 = nm::view::StepContextView(step).his_record();
            u16 ss = ((nm::view::WrestlerView(h28).grab_flags() & 4) != 0) ? 0xD2u : 0x96u;
            nm::view::WrestlerView(h28).slide_steps() = ss;
        }
        break;
    }
    // Phases 9-10: follow the attacker's repositioning animation, then return to the hold.
    case 9: {
        s32 tgt21 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s16 taf = nm::view::WrestlerView(tgt21).anim_file();
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (s32)taf + 1, 3);
        inc_phase();
        break;
    }
    case 10: {
        native::misc_push_out_of_walls_carrying_until_frame(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 0, 2);
        P<void> h30 = nm::view::StepContextView(step).his_record();
        s16 afl = nm::view::WrestlerView(h30).anim_frames_left();
        if (afl <= 0) {
            native::wrs_finish_animation_file((s32)h30.a);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_steps() = 0u;
            P<void> h32 = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(h32).tie_up_bits() = (u8)(nm::view::WrestlerView(h32).tie_up_bits() & 0xF0u);
            s32 tgt23 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s16 taf2 = nm::view::WrestlerView(tgt23).anim_file();
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (s32)taf2 + 1, 1);
            P<void> h34 = nm::view::StepContextView(step).his_record();
            nm::view::WrestlerView(h34).phase() = 2u;
        }
        break;
    }
    }
}


// func_800FDEB8 (ai_plan_4_5_rope_run_attack)
// CPU plans 4 and 5 (run off the ropes and attack): requires the running moves in the moveset.
// Lines up with the target, runs to the ropes behind it and rebounds; once running back within
// range it presses A, or on a skill roll holds a shoulder button or switches to plan 0x77. If the
// plan no longer matches the side of the target he is on, it hands over to plan 0x64.
void gla_ai_plan_4_5_rope_run_attack(void) {
    s32 ai_rec = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai_rec).plan_step());
    s32 step_x4 = (s32)(plan_step * 4u);
    if (plan_step >= 8u) {
        return;
    }

    // Helper: advance the plan step.
    auto inc_plan_step = [&]() {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 next_step = nm::view::AiRecordView(rec).plan_step() + 1;
        nm::view::AiRecordView(rec).plan_step() = next_step;
    };

    switch (plan_step) {
    // Step 0: check the moveset and pick the rope side; with no room, step away first.
    case 0: {
        s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
        s32 mi = static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
        s32 mb = nm::view::MatchInfoView(mi).move_bits() & 0x01800000;
        if (mb == 0) {
            native::ai_set_plan(0);
            break;
        }
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 ts = nm::view::AiRecordView(rec).target_situation();
        if (ts == 0xF) {
            native::ai_set_plan(0);
            break;
        }
        s32 ang = native::math_angle_to((s32)nm::addr::ai_target_x, (s32)nm::addr::ai_own_x);
        s32 quad = native::math_angle_quadrant(ang);
        f64 lim = nm::f64_170_23();
        nm::view::AiRecordView(nm::ai_record_now()).plan_step_count() = quad;
        f32 dist = native::math_distance_to_rope_side(quad, (s32)nm::addr::ai_target_x);
        if (lim < (f64)dist) {
            s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec2).step_counter() = 0;
            nm::view::AiRecordView(rec2).plan_step() = 2u;
        } else {
            s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 psc = nm::view::AiRecordView(rec2).plan_step_count();
            nm::view::AiRecordView(rec2).step_counter() = 0xF;
            s32 psc_x4 = psc * 4;
            f32 dist2 = native::math_distance_to_rope_side(*P<s32>(nm::addr::ai_rope_run_rope_sides + (u32)psc_x4), (s32)nm::addr::ai_target_x);
            if (lim < (f64)dist2) {
                s32 rec3 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 psc2 = nm::view::AiRecordView(rec3).plan_step_count();
                s32 w4 = nm::ref<s32>(nm::addr::ai_wrestler_now);
                u16 stick = *P<u16>(nm::addr::rope_run_sticks_a + (u32)(psc2 * 2));
                nm::view::AiRecordView(rec3).built_buttons() = stick;
                if (((s32)stick & (s32)nm::view::WrestlerView(w4).apron_stick_bits()) != 0) {
                    s32 psc3 = nm::view::AiRecordView(rec3).plan_step_count();
                    nm::view::AiRecordView(rec3).step_counter() = 0x2D;
                    nm::view::AiRecordView(rec3).built_buttons() = *P<u16>(nm::addr::rope_run_sticks_a + (u32)((psc3 ^ 2) * 2));
                }
            } else {
                s32 rec3 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 psc2 = nm::view::AiRecordView(rec3).plan_step_count();
                s32 w5 = nm::ref<s32>(nm::addr::ai_wrestler_now);
                u16 stick = *P<u16>(nm::addr::rope_run_sticks_b + (u32)(psc2 * 2));
                nm::view::AiRecordView(rec3).built_buttons() = stick;
                if (((s32)stick & (s32)nm::view::WrestlerView(w5).apron_stick_bits()) != 0) {
                    s32 psc3 = nm::view::AiRecordView(rec3).plan_step_count();
                    nm::view::AiRecordView(rec3).step_counter() = 0x2D;
                    nm::view::AiRecordView(rec3).built_buttons() = *P<u16>(nm::addr::rope_run_sticks_a + (u32)((psc3 ^ 2) * 2));
                }
            }
            s32 rec4 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec4).plan_step() = 1;
        }
        break;
    }
    // Steps 1-3: step away for a moment, then walk until level with the target on the other axis.
    case 1: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 1) {
            native::ai_set_plan(0);
            break;
        }
        s32 cnt = nm::view::AiRecordView(rec).step_counter() - 1;
        nm::view::AiRecordView(rec).step_counter() = cnt;
        if (cnt > 0) {
            u16 bb = nm::view::AiRecordView(rec).built_buttons();
            nm::view::AiRecordView(rec).buttons_held() = bb;
        } else {
            nm::view::AiRecordView(rec).plan_step() = 0;
        }
        break;
    }
    case 2: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 1) {
            native::ai_set_plan(0);
            break;
        }
        s32 psc = nm::view::AiRecordView(rec).plan_step_count();
        if (psc == 0 || psc == 2) {
            if (nm::ai_target_x() < nm::ai_own_x()) {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x200u;
            } else {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x100;
            }
        } else if (psc == 1 || psc == 3) {
            if (nm::ai_target_z() < nm::ai_own_z()) {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x400u;
            } else {
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = 0x800;
            }
        }
        inc_plan_step();
        break;
    }
    case 3: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 1) {
            native::ai_set_plan(0);
            break;
        }
        s32 psc = nm::view::AiRecordView(rec).plan_step_count();
        if (psc != 1 && !(psc < 2)) {
        }
        f32 f0_val, f12_val;
        if (psc == 0 || psc == 2) {
            f0_val = nm::ai_own_x();
            f12_val = nm::ai_target_x();
        } else {
            f0_val = nm::ai_own_z();
            f12_val = nm::ai_target_z();
        }
        f32 diff = f0_val - f12_val;
        f32 mag = native::misc_abs_float(diff);
        if ((f64)mag < nm::f64_15()) {
            inc_plan_step();
        } else {
            s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
            u16 bb = nm::view::AiRecordView(rec2).built_buttons();
            nm::view::AiRecordView(rec2).buttons_held() = bb;
        }
        break;
    }
    // Step 4: confirm front/back still matches the plan, then start the run towards the ropes.
    case 4: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 ts = nm::view::AiRecordView(rec).target_situation();
        if (ts == 0xF) {
            native::ai_set_plan(0);
            break;
        }
        s32 me = nm::ref<s32>(nm::addr::ai_wrestler_now);
        s32 him = nm::ref<s32>(nm::addr::ai_target_now);
        nm::view::AiRecordView(rec).follow_up_plan() = 0;
        s32 nbh = native::misc_not_behind_him(me, him);
        s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 plan = nm::view::AiRecordView(rec2).plan();
        s32 expected = (nbh != 0) ? 4 : 5;
        if (plan != expected) {
            s32 rec3 = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(rec3).follow_up_plan() = (s16)nm::view::AiRecordView(rec3).plan();
            native::ai_set_plan(0x64);
            break;
        }
        s32 psc = nm::view::AiRecordView(rec2).plan_step_count();
        s32 ps = nm::view::AiRecordView(rec2).plan_step();
        u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)(psc * 2));
        nm::view::AiRecordView(rec2).plan_step() = ps + 1;
        s32 held = (s32)stick | 4;
        nm::view::AiRecordView(rec2).buttons_held() = (s16)held;
        break;
    }
    // Steps 5-6: wait for the rebound and the run back.
    case 5: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 2) {
            if (own_sit != 4) {
                native::ai_set_plan(0);
            } else {
                inc_plan_step();
            }
        }
        break;
    }
    case 6: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit == 2) {
            inc_plan_step();
        } else if (own_sit != 4) {
            native::ai_set_plan(0);
        }
        break;
    }
    // Step 7: running back: react to the target's situation or attack when within 130.
    case 7: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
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
        s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
        s32 phase = nm::view::WrestlerView(w).phase();
        if (phase != own_sit) {
            break;
        }
        bool do_dist_check = true;
        s32 rec16 = 0;
        if ((f64)nm::view::AiRecordView(rec).estimate_of_68() < nm::f64_170_24()) {
            s32 won = native::core_chance_in_1000(nm::view::AiRecordView(rec).skill_chance());
            if (won != 0) {
                rec16 = nm::ref<s32>(nm::addr::ai_record_now);
                s32 ts3 = nm::view::AiRecordView(rec16).target_situation();
                if (ts3 == 8) {
                    nm::view::AiRecordView(rec16).buttons_held() = 0x20u;
                    do_dist_check = false;
                } else {
                    if (ts3 == 0xB) {
                        nm::view::AiRecordView(rec16).buttons_held() = 0x20u;
                        do_dist_check = false;
                    }
                }
            } else {
                rec16 = nm::ref<s32>(nm::addr::ai_record_now);
            }
        } else {
            rec16 = nm::ref<s32>(nm::addr::ai_record_now);
        }
        if (do_dist_check && (f64)nm::view::AiRecordView(rec16).target_distance() < nm::f64_130_24()) {
            s32 tgt = nm::ref<s32>(nm::addr::ai_target_now);
            u16 f80 = nm::view::WrestlerView(tgt).flags_80();
            bool do_roll = false;
            if ((f80 & 3u) == 0u) {
                if (nm::view::AiRecordView(rec16).target_situation() == 0xF) {
                    do_roll = true;
                } else {
                    nm::view::AiRecordView(rec16).buttons_held() = (s16)0x8000;
                }
            } else {
                do_roll = true;
            }
            if (do_roll) {
                if (native::core_chance_in_1000(nm::view::AiRecordView(rec16).skill_chance()) != 0) {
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
            }
        }
        break;
    }
    }
}

// func_80102C4C (ai_plan_33_34_run_off_ropes)
// CPU plans 33 and 34 (get away along the ropes / run off them). A non-legal tag partner may only do
// this when free to act. The CPU drops what it holds, heads for the side of the ring away from the
// centre, runs (plan 0x22) or climbs out, and reacts to the target on the way.
void gla_ai_plan_33_34_run_off_ropes(void) {
    // Tag check: a non-legal man who is not free to act gives the plan up (or falls back to plan 0x21).
    s32 rec0 = nm::ref<s32>(nm::addr::ai_record_now);
    s32 ai_f5 = (s32)nm::view::AiRecordView(rec0).ai_flags() & 0x20;

    bool proceed = (ai_f5 == 0);
    s32 fallback_plan = 0;
    if (!proceed) {
        s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
        s16 slot = nm::view::WrestlerView(w).slot();
        if (native::pmc_non_legal_man_free_to_act((s32)slot) != 0) {
            proceed = true;
        } else {
            s32 w2 = nm::ref<s32>(nm::addr::ai_wrestler_now);
            u32 ab = nm::view::WrestlerView(w2).area_bits();
            s32 ab1 = (s32)(ab & 2u);
            fallback_plan = 0;
            if (ab1 == 0) {
                s32 rec_now = nm::ref<s32>(nm::addr::ai_record_now);
                s32 plan_word = nm::view::AiRecordView(rec_now).plan();
                fallback_plan = 0x21;
                if (plan_word != 0x22) {
                    proceed = true;
                }
            }
        }
    }

    if (!proceed) {
        native::ai_set_plan(fallback_plan);
        return;
    }

    s32 rec8 = nm::ref<s32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(rec8).plan_step());
    s32 step_x4 = (s32)(plan_step * 4u);
    if (plan_step >= 6u) {
        return;
    }

    // Helper: advance the plan step.
    auto inc_plan_step = [&]() {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        u32 next_ps = static_cast<u32>(nm::view::AiRecordView(rec).plan_step()) + 1u;
        nm::view::AiRecordView(rec).plan_step() = next_ps;
    };

    switch (plan_step) {
    // Step 0: only from a standing situation; put down a held object first.
    case 0: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit == 1) {
            s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
            s32 mf0 = (s32)nm::view::WrestlerView(w).match_flags() & 1;
            if (mf0 != 0) {
                native::ai_set_plan(0);
                return;
            }
            nm::view::AiRecordView(rec).step_counter() = 0;
            u8 hf = nm::view::WrestlerView(w).held_flags();
            if ((hf & 1u) != 0u) {
                if ((hf & 0x20u) == 0u) {
                    if (nm::ai_personality() == 3) {
                        u32 np = static_cast<u32>(nm::view::AiRecordView(rec).plan_step()) + 1u;
                        nm::view::AiRecordView(rec).plan_step() = np;
                    } else {
                        nm::view::AiRecordView(rec).buttons_held() = 0x10;
                    }
                } else {
                    inc_plan_step();
                }
            } else {
                inc_plan_step();
            }
        } else {
            if (own_sit != 0xE) {
                native::ai_set_plan(0);
                return;
            }
        }
        break;
    }
    // Step 1: on a timer, aim away from the ring centre; plan 0x22 starts running, otherwise keep pressing towards the ropes.
    case 1: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 cnt = nm::view::AiRecordView(rec).step_counter() - 1;
        nm::view::AiRecordView(rec).step_counter() = cnt;
        bool run_step_body = true;
        if (cnt <= 0) {
            s32 plan = nm::view::AiRecordView(rec).plan();
            if (plan < 0x23 && !(plan < 0x21)) {
                s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
                f32 x = nm::view::WrestlerView(w).x();
                f32 z = nm::view::WrestlerView(w).z();
                s32 ang = native::math_angle_of_vector(x, z);
                s32 opp = native::sh_opposite_direction_index(ang);
                s32 rec14 = nm::ref<s32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(rec14).built_buttons() = *P<u16>(nm::addr::direction_stick_bits + (u32)(opp * 2));
            }
            s32 rec_a = nm::ref<s32>(nm::addr::ai_record_now);
            if (nm::view::AiRecordView(rec_a).plan() == 0x22) {
                u16 bb = nm::view::AiRecordView(rec_a).built_buttons();
                u32 ps4 = static_cast<u32>(nm::view::AiRecordView(rec_a).plan_step());
                s32 held = (s32)bb | 4;
                nm::view::AiRecordView(rec_a).buttons_held() = (u16)held;
                nm::view::AiRecordView(rec_a).plan_step() = ps4 + 1u;
                run_step_body = false;
            } else {
                nm::view::AiRecordView(rec_a).step_counter() = 0x20;
            }
        }
        if (run_step_body) {
            s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
            s32 own_sit = nm::view::AiRecordView(rec2).own_situation();
            if (own_sit != 1) {
                if (own_sit == 0x30) {
                    s32 plan3 = nm::view::AiRecordView(rec2).plan();
                    bool can_press = false;
                    if (plan3 == 0x21) {
                        s32 w3 = nm::ref<s32>(nm::addr::ai_wrestler_now);
                        u32 b_e9 = nm::view::WrestlerView(w3).control_flags();
                        s32 b_e9_4 = (s32)(b_e9 & 0x10u);
                        can_press = (b_e9_4 != 0);
                    }
                    if (can_press) {
                        if (native::core_chance_in_1000(0x15E) != 0) {
                            nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = 8;
                        } else {
                            s32 rec9 = nm::ref<s32>(nm::addr::ai_record_now);
                            nm::view::AiRecordView(rec9).plan_step() = 3;
                        }
                    } else {
                        s32 rec9 = nm::ref<s32>(nm::addr::ai_record_now);
                        nm::view::AiRecordView(rec9).plan_step() = 3;
                    }
                } else {
                    native::ai_set_plan(0);
                    return;
                }
            } else {
                u16 bb2 = nm::view::AiRecordView(rec2).built_buttons();
                s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
                nm::view::AiRecordView(rec2).buttons_pressed() = 8;
                nm::view::AiRecordView(rec2).buttons_held() = bb2;
                s32 ab2 = (s32)nm::view::WrestlerView(w).area_bits() & 4;
                if (ab2 != 0) {
                    s32 tgt = nm::ref<s32>(nm::addr::ai_target_now);
                    s16 slot = nm::view::WrestlerView(w).slot();
                    s32 tslot = nm::view::WrestlerView(tgt).target_slot();
                    if (tslot == (s32)slot) {
                        s32 ts = nm::view::AiRecordView(rec2).target_situation();
                        s32 in_25_26 = ((u32)(ts - 0x19) < 2u) ? 1 : 0;
                        if (in_25_26 != 0) {
                            native::ai_set_plan(0);
                            return;
                        }
                        f32 est = nm::view::AiRecordView(rec2).estimate_of_68();
                        f64 lim = nm::f64_170_32();
                        if ((f64)est < lim) {
                            if (nm::view::WrestlerView(tgt).state() == 0x20) {
                                native::ai_set_plan(0);
                                return;
                            }
                            s32 pb = (s32)nm::view::AiRecordView(rec2).place_bits() & 0x101;
                            if (pb != 0) {
                                s32 ts_is_8 = (ts == 8) ? 1 : 0;
                                if (((ts == 0xB) | ts_is_8) != 0) {
                                    native::ai_set_plan(0);
                                    return;
                                }
                            }
                        }
                    }
                }
            }
        }
        break;
    }
    // Step 2: running: keep holding the direction (button 0x20 instead on a skill roll in situations 8/0xB).
    case 2: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        u32 idx = (u32)(own_sit - 2);
        s32 idx_x4 = (s32)(idx * 4u);
        if (idx >= 0x30u) {
            native::ai_set_plan(0);
            return;
        }
        if (own_sit == 48 || own_sit == 49) {
            inc_plan_step();
        } else if (own_sit == 2) {
            s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
            s32 phase = nm::view::WrestlerView(w).phase();
            bool do_hold = true;
            if (phase == 2) {
                s32 rec2 = nm::ref<s32>(nm::addr::ai_record_now);
                if ((f64)nm::view::AiRecordView(rec2).estimate_of_68() < nm::f64_170_33()) {
                    s32 won = native::core_chance_in_1000(nm::view::AiRecordView(rec2).skill_chance());
                    if (won != 0) {
                        s32 rec3 = nm::ref<s32>(nm::addr::ai_record_now);
                        s32 ts2 = nm::view::AiRecordView(rec3).target_situation();
                        if (ts2 == 8) {
                            nm::view::AiRecordView(rec3).buttons_held() = 0x20u;
                            do_hold = false;
                        } else {
                            if (ts2 == 0xB) {
                                nm::view::AiRecordView(rec3).buttons_held() = 0x20u;
                                do_hold = false;
                            }
                        }
                    } else {
                    }
                }
            }
            if (do_hold) {
                s32 rec10 = nm::ref<s32>(nm::addr::ai_record_now);
                u16 bb3 = nm::view::AiRecordView(rec10).built_buttons();
                s32 held = (s32)bb3 | 4;
                nm::view::AiRecordView(rec10).buttons_held() = (u16)held;
            }
        } else if (own_sit == 4) {
            native::ai_set_plan(0x77);
            return;
        } else if (own_sit != 5) {
            native::ai_set_plan(0);
            return;
        }
        break;
    }
    // Steps 3-5: outside (situation 0x30): decide by a skill roll how to answer an approaching target, then hold that response.
    case 3: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 0x30) {
            native::ai_set_plan(0);
            return;
        }
        if ((f64)nm::view::AiRecordView(rec).estimate_of_68() < nm::f64_160_31()) {
            s32 ts3 = nm::view::AiRecordView(rec).target_situation();
            s32 ts_is_8 = (ts3 == 8) ? 1 : 0;
            if (((ts3 == 0xB) | ts_is_8) != 0) {
                if (native::core_chance_in_1000(nm::view::AiRecordView(rec).skill_chance()) != 0) {
                    nm::view::AiRecordView(nm::ai_record_now()).plan_step() = 4u;
                } else {
                    s32 rec11 = nm::ref<s32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(rec11).plan_step() = 5;
                }
            }
        }
        break;
    }
    case 4: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 0x30) {
            native::ai_set_plan(0);
            return;
        }
        s32 w = nm::ref<s32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(w).area_bits() & 2u) == 0u) {
            s32 ts = nm::view::AiRecordView(rec).target_situation();
            if (ts == 0xB) {
                nm::view::AiRecordView(rec).buttons_held() = 0x20u;
                rec = nm::ref<s32>(nm::addr::ai_record_now);
                ts = nm::view::AiRecordView(rec).target_situation();
            }
            if (ts == 8) {
                nm::view::AiRecordView(rec).buttons_held() = 0x10;
            }
        } else {
            nm::view::AiRecordView(rec).buttons_held() = 0x10;
        }
        break;
    }
    case 5: {
        s32 rec = nm::ref<s32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(rec).own_situation();
        if (own_sit != 0x30) {
            native::ai_set_plan(0);
            return;
        }
        break;
    }
    }
}

// func_80129128 (wrestler_state_89_move_turnaround_attacker)
// Wrestler state handler (state 89, the attacker in a turn-around carry move). He turns with the
// held opponent kept in front of him, and if the opponent's join frame comes up it becomes a
// shared move (state 0x56). Otherwise he applies the move, walks the pair along (towards his
// corner when the move asks for it) until a wall or corner is reached, then plays the finish.
void gla_wrestler_state_89_move_turnaround_attacker(P<void> step) {
    s32 his = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).flags_80() = (u16)(nm::view::WrestlerView(his).flags_80() | 1u);
    his = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).flags_8a() = (u16)(nm::view::WrestlerView(his).flags_8a() | 0x2000u);

    his = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(his).phase());
    s32 phase_x4 = (s32)(phase * 4u);
    if (phase >= 5u) {
        return;
    }

    // Helper: advance to the next phase.
    auto inc_phase = [&]() {
        s32 h = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 np = static_cast<u32>(nm::view::WrestlerView(h).phase()) + 1u;
        nm::view::WrestlerView(h).phase() = np;
    };

    // Helper: start one of the move's animations and advance the phase.
    auto start_move_anim_and_inc = [&](s32 w_addr, s32 anim_kind) {
        s32 file = native::movex_anim(P<void>((u32)w_addr), anim_kind);
        s32 h = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation(h, file, 3);
        inc_phase();
    };

    switch (phase) {
    // Phase 0: start the first animation, record the pair distance and spread the turn over its length.
    case 0: {
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        s32 h4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation(h4, file, 2);
        s32 slot = nm::view::StepContextView(step).slot();
        *P<s32>(nm::addr::turnaround_partner_offset + (u32)(slot * 0x18)) = 0;
        s32 slot2 = nm::view::StepContextView(step).slot();
        s32 s24 = slot2 * 0x18;
        *P<s32>(nm::addr::match_fx_slot_flags + (u32)s24) = 0;
        f32 dist = native::math_distance_xz(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0xFC, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a) + 0xFC);
        s32 slot3 = nm::view::StepContextView(step).slot();
        s32 s24_2 = slot3 * 0x18;
        *P<f32>(nm::addr::turnaround_pair_distance + (u32)s24_2) = dist;
        s32 aim = native::htm_aim_move_carry(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
        *P<s32>(nm::addr::turnaround_turn_angle + (u32)(nm::view::StepContextView(step).slot() * 0x18)) = aim;
        s32 slot4 = nm::view::StepContextView(step).slot();
        s32 h5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 s24_3 = slot4 * 0x18;
        s32 ad = native::math_angle_difference(*P<s32>(nm::addr::turnaround_turn_angle + (u32)s24_3), nm::view::WrestlerView(h5).facing());
        s32 h6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 afl = nm::view::WrestlerView(h6).anim_frames_left();
        nm::view::WrestlerView(h6).slide_turn() = LIFT_DIV(ad, (s32)afl);
        s32 h7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(h7).phase() = static_cast<u32>(nm::view::WrestlerView(h7).phase()) + 1u;
        [[fallthrough]];
    }
    // Phase 1: turn and drag the opponent along; join on the join frame, else apply the move when the animation ends.
    case 1: {
        s32 h8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(h8).break_flags() & 0x40u) == 0u) {
            s32 h9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::core_push_out_of_walls_carrying(h9, tgt, 0, 0x3F800000, 2);
            s32 h10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 nf = native::math_add_angles(nm::view::WrestlerView(h10).facing(), nm::view::WrestlerView(h10).slide_turn());
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing() = nf;
            s32 h11 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 nf2 = native::math_add_angles(nm::view::WrestlerView(h11).facing(), 0x800);
            nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing() = nf2;
            s32 h12 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 slot5 = nm::view::StepContextView(step).slot();
            s32 fac = nm::view::WrestlerView(h12).facing();
            const nm::Vec3f h12_pos = native::math_read_vec3(static_cast<u32>(h12 + 0xFC));
            const nm::Vec3f partner_off = native::math_read_vec3(nm::addr::turnaround_partner_offset + (u32)(slot5 * 0x18));
            nm::Vec3f target_pos{};
            native::math_rotate_offset_xz_native(&h12_pos, partner_off, fac, target_pos);
            s32 tgt2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            target_pos.y = nm::view::WrestlerView(tgt2).y();
            s32 tgt3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            const nm::Vec3f delta = native::math_vec3_sub_native(native::math_read_vec3(static_cast<u32>(tgt3 + 0xFC)), target_pos);
            native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), delta);
        }
        s32 h13 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 af = nm::view::WrestlerView(h13).anim_frame();
        u8 jf = nm::view::WrestlerView(h13).join_frame();
        bool joined = false;
        s32 tgt10 = 0;
        if ((s32)af == (s32)jf) {
            tgt10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            u32 bf0 = nm::view::WrestlerView(tgt10).tie_up_bits();
            s32 b1 = (s32)(bf0 & 2u);
            joined = (b1 != 0);
        }
        if (joined) {
            s32 file2 = native::movex_anim(tgt10, 1);
            s32 h14 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation(h14, file2, 1);
            native::ama_set_wrestler_state(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x56);
            s32 h15 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(h15).break_flags() = (u16)(nm::view::WrestlerView(h15).break_flags() | 8u);
            s32 h16 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 tslot = nm::view::StepContextView(step).target_slot();
            nm::view::WrestlerView(h16).link_slot() = tslot;
        } else {
            s32 h17 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s16 afl2 = nm::view::WrestlerView(h17).anim_frames_left();
            if (afl2 <= 0) {
                native::wh_copy_move_to_other(h17, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
                native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
                s32 h18 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s8 mo = nm::view::WrestlerView(h18).move_owner();
                s16 mi = nm::view::WrestlerView(h18).move_index();
                s32 rec_byte_addr = (s32)(nm::addr::slot_move_records + (u32)((s32)mo * 0x224) + (u32)(s32)mi);
                s32 entry = (s32)*P<u8>(rec_byte_addr) + 0x124;
                native::gameplay_wrestler_set_move(h18, (s32)mo, entry);
                start_move_anim_and_inc(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
            }
        }
        break;
    }
    // Phase 2: measure the pair again, store distance and angle for this slot and start the walk.
    case 2: {
        s32 h21 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 tgt4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        f32 out[9]{};
        native::math_measure_between_points_native(
            native::math_read_vec3(static_cast<u32>(h21 + 0xFC)),
            native::math_read_vec3(static_cast<u32>(tgt4 + 0xFC)),
            out);
        *P<s32>(nm::addr::turnaround_partner_offset + (u32)(nm::view::StepContextView(step).slot() * 0x18)) = 0;
        s32 s24_4 = nm::view::StepContextView(step).slot() * 0x18;
        *P<s32>(nm::addr::match_fx_slot_flags + (u32)s24_4) = 0;
        *P<f32>(nm::addr::turnaround_pair_distance + (u32)(nm::view::StepContextView(step).slot() * 0x18)) = out[4];
        s32 h22 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 ad2 = native::math_angle_difference(LIFT_TRUNC_W_S(out[7]), nm::view::WrestlerView(h22).facing());
        *P<s32>(nm::addr::turnaround_turn_angle + (u32)(nm::view::StepContextView(step).slot() * 0x18)) = ad2;
        native::qcs_walk_pair_with_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a));
        inc_phase();
        break;
    }
    // Phase 3: walk with the opponent, looping the animation; reaching the corner or the right wall sets break flag 1 and starts the finish.
    case 3: {
        s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 afl3 = nm::view::WrestlerView(w2).anim_frames_left();
        if (afl3 <= 0) {
            s32 file4 = native::movex_anim(w2, 0);
            s32 h23 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::wh_restart_animation(h23, file4, 0);
            w2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        s32 mr = static_cast<s32>(P<void>(nm::view::WrestlerView(w2).move_record()).a);
        s32 mf12 = nm::view::MoveRecordView(mr).flags() & 0x1000;
        if (mf12 != 0) {
            s32 bf6 = (s32)nm::view::WrestlerView(w2).break_flags() & 0x40;
            if (bf6 == 0) {
                s16 corner = nm::view::WrestlerView(w2).corner();
                s32 ang = native::math_angle_to(w2 + 0x120, (s32)(nm::addr::corner_points + (u32)((s32)corner * 0xC)));
                s32 flags2 = nm::view::MoveRecordView(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).move_record()).flags();
                if ((flags2 & 0x20000) != 0) {
                    ang = native::math_add_angles(ang, 0x800);
                }
                s32 h24 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::pmc_turn_toward(h24, ang, 0x16, 0);
                s32 h25 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 nf3 = native::math_add_angles(nm::view::WrestlerView(h25).facing(), 0x800);
                nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).facing() = nf3;
                s32 h26 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 s24_5 = nm::view::StepContextView(step).slot() * 0x18;
                s32 ang2 = native::math_add_angles(nm::view::WrestlerView(h26).facing(), *P<s32>(nm::addr::turnaround_turn_angle + (u32)s24_5));
                s32 h27 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 slot10 = nm::view::StepContextView(step).slot();
                const nm::Vec3f h27_pos = native::math_read_vec3(static_cast<u32>(h27 + 0xFC));
                const nm::Vec3f partner_off = native::math_read_vec3(nm::addr::turnaround_partner_offset + (u32)(slot10 * 0x18));
                nm::Vec3f target_pos{};
                native::math_rotate_offset_xz_native(&h27_pos, partner_off, ang2, target_pos);
                s32 tgt5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                target_pos.y = nm::view::WrestlerView(tgt5).y();
                s32 tgt6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                const nm::Vec3f delta = native::math_vec3_sub_native(native::math_read_vec3(static_cast<u32>(tgt6 + 0xFC)), target_pos);
                native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), delta);
            }
        }
        native::qcs_walk_pair_with_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a));
        s32 h28 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 mf2 = nm::view::MoveRecordView(nm::view::WrestlerView(h28).move_record()).flags();
        if ((mf2 & 0x1000) != 0) {
            s32 mf18 = mf2 & 0x40000;
            if (mf18 == 0) {
                s32 rc = native::agm_ring_corner_near(h28 + 0x120, 1);
                if (rc != -1) {
                    s32 h29 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    if (rc == (s32)nm::view::WrestlerView(h29).corner()) {
                        nm::view::WrestlerView(h29).break_flags() = (u16)(nm::view::WrestlerView(h29).break_flags() | 1u);
                    }
                }
            }
            s32 h30 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            if ((nm::view::WrestlerView(h30).break_flags() & 0x40u) == 0u) {
                s32 h31 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 tgt7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                native::core_push_out_of_walls_carrying(h31, tgt7, 0, 0x3F800000, 2);
            }
        } else {
            s32 h32 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 tgt8 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 walls = native::core_push_out_of_walls_carrying(h32, tgt8, 0, 0x3F800000, 2);
            if ((walls & 0xFFFF) != 0) {
                s32 h33 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s16 corner3 = nm::view::WrestlerView(h33).corner();
                if (((s32)*P<u16>(nm::addr::side_stick_bits + (u32)((s32)corner3 * 2)) & walls) != 0) {
                    nm::view::WrestlerView(h33).break_flags() = (u16)(nm::view::WrestlerView(h33).break_flags() | 1u);
                }
            }
        }
        s32 h34 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u16 bf7 = nm::view::WrestlerView(h34).break_flags();
        s32 new_bf4 = (s32)bf7 | 2;
        if ((bf7 & 1u) != 0u) {
            nm::view::WrestlerView(h34).break_flags() = (u16)new_bf4;
            start_move_anim_and_inc(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 2);
        }
        break;
    }
    // Phase 4: keep the pair out of the walls and wait for the finishing animation to end.
    case 4: {
        s32 h35 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u8 ek = nm::view::WrestlerView(h35).effect_kind();
        if (ek != 1u) {
            s32 bf6 = (s32)nm::view::WrestlerView(h35).break_flags() & 0x40;
            if (bf6 == 0) {
                s32 tgt9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                native::ama_push_out_of_walls_with_partners(h35, tgt9, 0, 0);
            }
        }
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    }
    }
}

// func_801390A8 (make_picture_widget)
// Sets up a menu widget as a textured picture: links it under a parent or after a sibling, resets
// its transform, loads the picture and palette files, builds a four-vertex quad of the requested
// size and writes the display list that loads the texture and draws the quad. The flags value
// selects the draw kind (blend and tile format) and may request an alpha mask.
void gla_make_picture_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, u16 picture_file, u16 palette_file, s32 parent, s32 after, s32 flags) {
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }
    if (parent != -1) {
        s32 pw = native::pmc_menu_widget_pointer(pool, parent);
        if (pw == 0) {
            return;
        }
        native::menu_add_widget_child(P<s32>(pw), widget);
    } else if (after != -1) {
        s32 aw = native::pmc_menu_widget_pointer(pool, after);
        if (aw == 0) {
            return;
        }
        native::menu_append_widget_sibling(aw, widget);
    }

    // Reset the widget and end its display list for now.
    P<void> w(widget);
    P<void> draw_obj = nm::view::WidgetView(w).draw_object();
    nm::view::WidgetView(w).mode() = (s8)0x80;
    nm::view::WidgetView(w).effects() = 0;
    if (draw_obj != P<void>(0u)) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    P<void> dl = nm::view::WidgetView(w).display_list();
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    // Make sure there is room for four vertices.
    if (nm::view::WidgetView(w).vertex_count() < 4) {
        s32 old_v = nm::view::WidgetView(w).vertices();
        if (old_v != 0) {
            native::mem_heap_free(old_v);
            nm::view::WidgetView(w).vertices() = 0;
        }
        nm::view::WidgetView(w).vertex_count() = 4;
        nm::view::WidgetView(w).vertices() = native::mem_heap_alloc(0x40);
    }

    // Position, unit scale and no rotation, then build the widget matrix.
    nm::view::WidgetView(w).scale_x() = 1.0f;
    s32 sx_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(w).scale_x()));
    nm::view::WidgetView(w).x() = (f32)x;
    nm::view::WidgetView(w).unknown_21() = 1;
    nm::view::WidgetView(w).y() = (f32)y;
    nm::view::WidgetView(w).angle() = 0.0f;    nm::view::WidgetView(w).scale_y() = 1.0f;
    s32 sy_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(w).scale_y()));
    f32 xf = nm::view::WidgetView(w).x();
    f32 yf = nm::view::WidgetView(w).y();
    s32 ang = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(w).angle()));
    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, xf, yf, nm_arg<f32>(ang), nm_arg<f32>(sx_bits), nm_arg<f32>(sy_bits));
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));

    // Swap in the requested picture and palette.
    s32 handle = widget + 0xE4;
    native::sls_release_widget_picture(handle);
    nm::view::WidgetView(w).picture_file() = picture_file;
    nm::view::WidgetView(w).palette_file() = palette_file;
    native::glc_get_widget_picture((s32)(s16)picture_file, (s32)(s16)palette_file, handle, flags);

    // Picture size comes from the picture header; the quad is centred on the widget.
    P<void> pic = nm::view::WidgetView(w).picture();
    s32 b0 = nm::view::ColourRgb8View(pic).r();
    s32 b1 = nm::view::ColourRgb8View(pic).g();
    s32 b2 = nm::view::ColourRgb8View(pic).b();
    u32 pw = (u32)(b0 + 1);
    s32 ph = b1 + 1;
    s32 pw32 = (s32)(pw << 5);
    s32 ph32 = ph << 5;
    s32 hw = width >> 1;
    s32 hh = height >> 1;
    s16 mhw = (s16)(-hw);
    s16 mhh = (s16)(-hh);

    P<void> vp(nm::view::WidgetView(w).vertices());
    // Helper: fill one vertex (position, texture coordinate, white colour).
    auto set_v = [&](s32 idx, s16 vx, s16 vy, s16 vs, s16 vt) {
        P<void> v = vp + idx * 0x10;
        nm::view::VertexView(v).x() = vx;
        nm::view::VertexView(v).y() = vy;
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).flag() = 0;
        nm::view::VertexView(v).s() = vs;
        nm::view::VertexView(v).t() = vt;
        nm::view::VertexView(v).r() = (s8)0xFF;
        nm::view::VertexView(v).g() = (s8)0xFF;
        nm::view::VertexView(v).b() = (s8)0xFF;
        nm::view::VertexView(v).a_() = 0;
    };
    set_v(0, mhw, mhh, 0, 0);
    set_v(1, (s16)hw, mhh, (s16)pw32, 0);
    set_v(2, mhw, (s16)hh, 0, (s16)ph32);
    set_v(3, (s16)hw, (s16)hh, (s16)pw32, (s16)ph32);

    // Draw kinds 1 and 3 use an alpha mask made from the palette; kind 4 uses a fixed colour.
    s32 draw_kind = flags & ~0x1000;
    if (((draw_kind == 1) | (draw_kind == 3)) != 0) {
        s32 mask = native::rom_palette_to_alpha_mask(handle, draw_kind);
        native::glb_do_widget_command(widget, 8, mask, 0);
        draw_kind = 1;
    } else if (draw_kind == 4) {
        native::glb_do_widget_command(widget, 8, -0x505051, 0);
    }

    P<void> g = nm::view::WidgetView(w).display_list();
    // Helper: append one display list command.
    auto emit = [&](u32 w0, u32 w1) {
        nm::view::GfxView(g).w0() = (s32)w0;
        nm::view::GfxView(g).w1() = (s32)w1;
        g += 8;
    };
    // Render mode and combiner setup.
    emit(0xE3000A01u, 0u);
    emit(0xFA000000u, 1u);
    emit(0xFC40C281u, 0xFF87F7FBu);
    if (draw_kind == 2) {
        emit(0xF8000000u, 0xFFFFFFFFu);
        emit(0xE200001Cu, 0x055A4340u);
    } else {
        emit(0xE200001Cu, 0x00504240u);
    }
    emit(0xE3001001u, (draw_kind == 1) ? 0xC000u : 0x8000u);

    // Load the palette.
    emit(0xFD100000u, (u32)nm::view::WidgetView(w).palette() - 0x80000000u);
    emit(0xE8000000u, 0u);
    emit(0xF5000100u, 0x07000000u);
    emit(0xE6000000u, 0u);
    emit(0xF0000000u, (b2 == 1) ? 0x073FC000u : 0x0703C000u);
    emit(0xE7000000u, 0u);

    // Load the picture as a texture block.
    emit((draw_kind == 1) ? 0xFD700000u : 0xFD500000u, static_cast<u32>(P<void>(nm::view::WidgetView(w).picture()).a) - 0x80000000u + 0x8u);
    emit((draw_kind == 1) ? 0xF5700000u : 0xF5500000u, 0x07080200u);
    emit(0xE6000000u, 0u);

    u32 row_words = (b2 == 1) ? (pw >> 3) : (pw >> 4);
    u32 dxt_num = (row_words != 0u) ? (row_words + 0x7FFu) : 0x800u;
    u32 last_t = (b2 == 1)
        ? (((u32)((s32)(pw * (u32)ph) + 1) >> 1) - 1u)
        : (((u32)((s32)(pw * (u32)ph) + 3) >> 2) - 1u);
    if (last_t >= 0x800u) {
        last_t = 0x7FFu;
    }
    u32 dxt = ((row_words != 0u) ? LIFT_DIVU(dxt_num, row_words) : dxt_num) & 0xFFFu;
    emit(0xF3000000u, ((last_t & 0xFFFu) << 12) | 0x07000000u | dxt);
    emit(0xE7000000u, 0u);

    // Tile settings, then the vertices and the two triangles.
    u32 line_bits = (b2 == 1)
        ? (((pw + 7u) >> 3) << 9)
        : ((((pw >> 1) + 7u) >> 3) << 9);
    u32 set_tile_w = (b2 == 1)
        ? ((draw_kind == 1) ? 0xF5680000u : 0xF5480000u)
        : ((draw_kind == 1) ? 0xF5600000u : 0xF5400000u);
    emit(line_bits | set_tile_w, 0x00080200u);
    emit(0xF2000000u, (((((pw - 1u) * 4u) & 0xFFFu) << 12) | (((u32)(ph - 1) * 4u) & 0xFFFu)));
    emit(0x01004008u, (u32)native::os_virtual_to_physical(nm::view::WidgetView(w).vertices()));
    emit(0x06000402u, 0x00020406u);
    emit(0xE7000000u, 0u);
    emit(0xDF000000u, 0u);
}


// func_801119AC (ally_enemy_page_run)
// Runs one frame of the ally/enemy page of the editor. Left and right switch the highlighted
// slot between its two settings and redraw its label, up and down move through the four
// slots, the shoulder buttons change page, A opens the superstar picker for a slot that is
// switched off, and B leaves the page (or asks the reset question).
void gla_ally_enemy_page_run(P<void> editor) {
    // A pending question box takes the frame; Start asks the first question unless edit kind is 7.
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    u8 mode = nm::reset_choice();
    s32 dir_var = 0;
    s32 q_res = native::gla_run_editor_question((s32)mode, (s32)editor.a) & 0xFF;
    if (q_res != 0) {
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

    // Left/right: change the slot's setting (not in view-only mode).
    s32 page = nm::view::EditorStateView(editor).page();
    s32 prev_cursor = nm::view::EditorPageView(page).cursor();
    P<void> slot_ptr = editor + prev_cursor;
    if (nm::editor_view_only() == 0u) {
        u16 rep = nm::view::EditorStateView(editor).repeating();
        u8 prev_flag = nm::view::EditorStateView(slot_ptr).ally_slot_468();
        if ((rep & 0x200u) != 0u) {
            nm::view::EditorStateView(slot_ptr).ally_slot_468() = 0u;
            dir_var = 3;
        }
        u16 rep2 = nm::view::EditorStateView(editor).repeating();
        if ((rep2 & 0x100u) != 0u) {
            s32 p2 = nm::view::EditorStateView(editor).page();
            s32 cur = nm::view::EditorPageView(p2).cursor();
            dir_var = 1;
            nm::view::EditorStateView(editor + cur).ally_slot_468_s() = 1;
        }
        s32 p3 = nm::view::EditorStateView(editor).page();
        s32 cur2 = nm::view::EditorPageView(p3).cursor();
        u8 new_flag = nm::view::EditorStateView(editor + cur2).ally_slot_468();
        s32 old_flag = (s32)prev_flag;
        // The setting changed: update the slot's widgets and rebuild its text label.
        if ((s32)new_flag != old_flag) {
            native::menu_play_sound_panned(0x405, 0x80);
            native::misc_wait_for_graphics_thread();
            bool emit_text = false;
            s32 widget_id = 0;
            s32 text_y = 0;
            s32 text_ptr = 0;
            s32 parent = 0;

            if (old_flag == 1) {
                s32 p4 = nm::view::EditorStateView(editor).page();
                s32 cur3 = nm::view::EditorPageView(p4).cursor();
                native::gwm_menu_widget_command(1, cur3 + 7, 0x18, 1, 0, 0);
                s32 p5 = nm::view::EditorStateView(editor).page();
                s32 cur4 = nm::view::EditorPageView(p5).cursor();
                native::gwm_menu_widget_command(1, cur4 + 0xF, 8, -0x808081, 0, 0);
                s32 p6 = nm::view::EditorStateView(editor).page();
                s32 cur5 = nm::view::EditorPageView(p6).cursor();
                P<void> entry = editor + cur5 * 4;
                s32 id = nm::view::EditorStateView(entry).move_param_0();
                s32 cos = nm::view::EditorStateView(entry).move_param_4();
                s32 short_name_ptr = native::menu_superstar_short_name(id, cos);
                s32 p7 = nm::view::EditorStateView(editor).page();
                s32 cur6 = nm::view::EditorPageView(p7).cursor();
                s32 ep = nm::view::EditorStateView(editor).page();
                widget_id = cur6 + 0x17;
                text_ptr = short_name_ptr;
                parent = nm::view::EditorPageView(ep).cursor();
                text_y = cur6 * 0x1B + 0x5F;
                emit_text = true;
            } else if (old_flag == 0) {
                s32 p8 = nm::view::EditorStateView(editor).page();
                s32 cur7 = nm::view::EditorPageView(p8).cursor();
                native::gwm_menu_widget_command(1, cur7 + 7, 0x18, 0, 0, 0);
                s32 p9 = nm::view::EditorStateView(editor).page();
                s32 cur8 = nm::view::EditorPageView(p9).cursor();
                native::gwm_menu_widget_command(1, cur8 + 0xF, 8, -1, 0, 0);
                s32 p10 = nm::view::EditorStateView(editor).page();
                s32 cur9 = nm::view::EditorPageView(p10).cursor();
                if (cur9 == 3) {
                    s32 p11 = nm::view::EditorStateView(editor).page();
                    widget_id = 0x1A;
                    text_ptr = (s32)nm::addr::rom_label_none;
                    parent = nm::view::EditorPageView(p11).cursor();
                    text_y = 0xB0;
                } else {
                    widget_id = cur9 + 0x17;
                    text_ptr = (s32)nm::addr::rom_label_random;
                    s32 ep = nm::view::EditorStateView(editor).page();
                    parent = nm::view::EditorPageView(ep).cursor();
                    text_y = cur9 * 0x1B + 0x5F;
                }
                emit_text = true;
            }

            if (emit_text) {
                native::gwm_make_text_widget(1, widget_id, 0xB9, text_y, 9, 0xB, text_ptr, 9, parent, -1);
            }
            s32 p12 = nm::view::EditorStateView(editor).page();
            s32 cur10 = nm::view::EditorPageView(p12).cursor();
            native::gwm_menu_widget_command(1, cur10 + 0x17, 0, 0x8005, 0, 0);
            prev_cursor = -1;
        }
    }

    // Down/up: move the cursor through the four slots, wrapping around.
    u16 rep3 = nm::view::EditorStateView(editor).repeating();
    if ((rep3 & 0x400u) != 0u) {
        s32 p13 = nm::view::EditorStateView(editor).page();
        s32 next_cur = nm::view::EditorPageView(p13).cursor() + 1;
        nm::view::EditorPageView(p13).cursor() = next_cur;
        dir_var = 2;
        if (next_cur >= 4) {
            nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() = 0;
        }
    }
    u16 rep4 = nm::view::EditorStateView(editor).repeating();
    if ((rep4 & 0x800u) != 0u) {
        s32 p15 = nm::view::EditorStateView(editor).page();
        s32 next_cur = nm::view::EditorPageView(p15).cursor() - 1;
        nm::view::EditorPageView(p15).cursor() = next_cur;
        if (next_cur < 0) {
            nm::view::EditorPageView(nm::view::EditorStateView(editor).page()).cursor() = 3;
        }
        dir_var = 0;
    }

    // The cursor moved or the slot changed: move the highlight and spawn four streak effects around it.
    s32 p17 = nm::view::EditorStateView(editor).page();
    s32 cur13 = nm::view::EditorPageView(p17).cursor();
    if (cur13 != prev_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        s32 p18 = nm::view::EditorStateView(editor).page();
        s32 cur14 = nm::view::EditorPageView(p18).cursor();
        const f32 glide_x = (f32)((s32)nm::view::EditorStateView(editor + cur14).ally_slot_468() * 0x28 + 0x73);
        s32 p19 = nm::view::EditorStateView(editor).page();
        s32 cur15 = nm::view::EditorPageView(p19).cursor();
        f32 glide_y;
        if (cur15 == 3) {
            glide_y = 186.0f;
        } else {
            s32 q = (cur15 < 0) ? (cur15 + 3) : cur15;
            s32 rem = cur15 - ((q >> 2) * 4);
            glide_y = (f32)(rem * 0x1B + 0x64);
        }
        native::gwm_widget_glide_to(0, 0xA, 2, glide_x, glide_y, 0);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x), LIFT_TRUNC_W_S(glide_y) - 0xF, 0, dir_var);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x), LIFT_TRUNC_W_S(glide_y) + 0xF, 0, dir_var);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x) - 0xF, LIFT_TRUNC_W_S(glide_y), 1, dir_var);
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(glide_x) + 0xF, LIFT_TRUNC_W_S(glide_y), 1, dir_var);
    }

    // R and L jump to the neighbouring pages.
    u16 rep5 = nm::view::EditorStateView(editor).repeating();
    s32 rep_b4 = (s32)(rep5 & 0x10u);
    if (rep_b4 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        s32 np = (s32)(editor + 0x70).a;
        nm::view::EditorStateView(editor).page() = np;
        return;
    }

    s32 rep_b5 = (s32)(rep5 & 0x20u);
    if (rep_b5 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        s32 np = (s32)(editor + 0xC0).a;
        nm::view::EditorStateView(editor).page() = np;
        return;
    }

    // Helper: close this page's widgets.
    auto close_ally_widgets = [&]() {
        for (s32 i = 0; i < 6; ++i) {
            native::gwm_menu_widget_command(0, i + 0x17, 0xF, 5, 0, 0);
            native::gwm_menu_widget_command(0, i + 0x1D, 0xF, 5, 0, 0);
        }
        native::gwm_menu_widget_command(0, 0x23, 0xF, 5, 0, 3);
        native::gwm_menu_widget_command(0, 0x2D, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x2E, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x2B, 0x12, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x33, 0x12, 5, 0, 0);
    };

    // A (when editing is allowed): pick a superstar for a slot whose setting is 0.
    u16 pressed2 = nm::view::EditorStateView(editor).pressed();
    bool do_confirm = false;
    if ((pressed2 & 0x8000u) != 0u) {
        u32 vo = nm::editor_view_only();
        do_confirm = (vo == 0u);
    }
    if (do_confirm) {
        s32 p20 = nm::view::EditorStateView(editor).page();
        u8 flg = *P<u8>(editor + nm::view::EditorPageView(p20).cursor() + 0x468);
        if (flg == 0u) {
            native::menu_play_sound_panned(0x402, 0x80);
            s32 p21 = nm::view::EditorStateView(editor).page();
            s32 sup = nm::view::EditorStateView(editor).superstar();
            s32 p22 = nm::view::EditorStateView(editor).page();
            s32 cur16 = nm::view::EditorPageView(p21).cursor();
            s32 cur17 = nm::view::EditorPageView(p22).cursor();
            P<void> res_sup = editor + (cur16 * 4 + 0x448);
            nm::ally_result_superstar() = res_sup;
            nm::ally_result_costume() = editor + (cur17 * 4 + 0x458);
            native::mn_set_select_held_pick(sup, -1);
            nm::view::EditorStateView(editor).page() = (s32)(editor + 0x48).a;
            nm::select_mode() = 1;
            close_ally_widgets();
        }
        return;
    }

    // B: go back to the previous page when edit kind is 7, otherwise raise question 3.
    u16 pressed3 = nm::view::EditorStateView(editor).pressed();
    s32 p_b14 = (s32)(pressed3 & 0x4000u);
    if (p_b14 != 0) {
        native::menu_play_sound_panned(0x403, 0x80);
        if (nm::view::EditorStateView(editor).edit_kind() == 7) {
            close_ally_widgets();
            native::gwm_menu_widget_command(0, 0x4A, 0x12, 5, 0, 0);
            s32 p23 = nm::view::EditorStateView(editor).page();
            nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
            s32 bp = nm::view::EditorPageView(p23).back_page();
            nm::view::EditorStateView(editor).page() = bp;
        } else {
            nm::reset_choice() = 3u;
        }
    }
}

// func_8010EFB0 (wrestler_state_3_running)
// Wrestler state handler (state 3, running). Chooses the run heading, turns into the run, then
// runs each frame testing for walls, ropes and running actions. The later phases cover stopping,
// a slide-style move (animations 0x2E4A/0x2E4B) and its recovery.
void gla_wrestler_state_3_running(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    s32 nf80 = (s32)nm::view::WrestlerView(his).flags_80() | 0x20;
    nm::view::WrestlerView(his).flags_80() = (u16)nf80;
    native::phys_mark_tag_man_apron_bits((s32)his.a);

    s32 phase = nm::view::WrestlerView(his).phase();
    s32 phase_x4 = phase * 4;
    if ((u32)phase >= 7u) {
        return;
    }

    // Helper: advance to the next phase.
    auto inc_phase = [&]() {
        s32 np = nm::view::WrestlerView(his).phase() + 1;
        nm::view::WrestlerView(his).phase() = np;
    };

    // Helper: the turn-in phase: turn towards the heading, then begin the running animation.
    auto run_phase_1 = [&]() {
        u16 rf2 = nm::view::WrestlerView(his).run_flags();
        s16 afl2 = nm::view::WrestlerView(his).anim_frames_left();
        nm::view::WrestlerView(his).run_flags() = (u16)(rf2 | 0x2000u);
        if (afl2 <= 0) {
            s32 slot4 = nm::view::StepContextView(step).slot();
            s32 nf = *P<s32>(nm::addr::slot_run_headings + (u32)(slot4 * 4));
            s32 ab1 = (s32)nm::view::WrestlerView(his).area_bits() & 2;
            nm::view::WrestlerView(his).facing() = nf;
            if (ab1 != 0) {
                s32 mf2 = native::cfg_pick_movement_file((s32)step.a, 5, 0);
                native::ama_start_animation((s32)his.a, mf2, 0);
                native::qcs_move_wrestler_by((s32)his.a, (s32)(his + 0x288).a);
                native::eng_push_out_of_walls((s32)his.a, 0x3F800000, 0, 2);
            } else {
                nm::view::WrestlerView(his).flags_88() = (u16)(nm::view::WrestlerView(his).flags_88() | 1u);
            }
            inc_phase();
        } else {
            s32 ab_m = (s32)nm::view::WrestlerView(his).area_bits() & 0x3C5;
            if (ab_m != 0) {
                nm::view::WrestlerView(his).facing() = native::math_add_angles(nm::view::WrestlerView(his).facing(), nm::view::WrestlerView(his).slide_turn());
            }
            if (native::ringstage_running_wall_step((s32)step.a, 0) == 0) {
                s32 s5_x4 = nm::view::StepContextView(step).slot() * 4;
                if (native::gea_try_running_through_ropes((s32)step.a, *P<s32>(nm::addr::slot_run_headings + (u32)s5_x4)) != 0) {
                    s32 nst = *P<s32>(nm::addr::slot_run_headings + (u32)(nm::view::StepContextView(step).slot() * 4));
                    nm::view::WrestlerView(his).slide_turn() = nst;
                }
            }
        }
    };

    switch (phase) {
    // Phase 0: pick the heading; with none available go back to standing (state 1).
    case 0: {
        s32 slot = nm::view::StepContextView(step).slot();
        s32 rh = native::gce_choose_run_heading((s32)step.a, (s32)(nm::addr::slot_run_headings + (u32)(slot * 4)));
        if (rh == 0) {
            if ((nm::view::WrestlerView(his).area_bits() & 2u) != 0u) {
                s16 af = nm::view::WrestlerView(his).anim_file();
                if (af != 0x2E12 && af != 0x2DE1) {
                    native::ama_start_animation((s32)his.a, 0x2DE1, 2);
                }
            } else {
            }
            native::ama_set_wrestler_state((s32)his.a, 1);
            s32 nf80_2 = (s32)nm::view::WrestlerView(his).flags_80() & 0xFFFE;
            s32 nf8a = (s32)nm::view::WrestlerView(his).flags_8a() | 0x100;
            nm::view::WrestlerView(his).flags_80() = (u16)nf80_2;
            nm::view::WrestlerView(his).flags_8a() = (u16)nf8a;
        } else {
            s32 rf12 = (s32)nm::view::WrestlerView(his).run_flags() & 0x1000;
            nm::view::WrestlerView(his).unknown_bc() = -1;
            if (rf12 != 0) {
                native::wh_change_state((s32)his.a, 4);
                nm::view::WrestlerView(his).phase() = 5;
            } else {
                s32 slot2 = nm::view::StepContextView(step).slot();
                s32 hd = *P<s32>(nm::addr::slot_run_headings + (u32)(slot2 * 4));
                s32 t18 = (-(s32)((nm::view::WrestlerView(his).area_bits() & 2u) == 0u)) & 3;
                s32 kind2 = t18 | 2;
                nm::view::WrestlerView(his).run_heading() = hd;
                s32 mf = native::cfg_pick_movement_file((s32)step.a, 4, 0);
                native::ama_start_animation((s32)his.a, mf, kind2);
                s32 s3_off = nm::view::StepContextView(step).slot() * 4;
                s32 fac = nm::view::WrestlerView(his).facing();
                s32 ad = native::math_angle_difference(*P<s32>(nm::addr::slot_run_headings + (u32)s3_off), fac);
                s16 afl = nm::view::WrestlerView(his).anim_frames_left();
                s32 st = LIFT_DIV(ad, (s32)afl);
                nm::view::WrestlerView(his).phase() = nm::view::WrestlerView(his).phase() + 1;
                nm::view::WrestlerView(his).slide_turn() = st;
                run_phase_1();
            }
        }
        break;
    }
    // Phase 1: finish turning into the run.
    case 1:
        run_phase_1();
        break;
    // Phase 2: running: stop if a tag man must return; otherwise handle walls, ropes and running actions.
    case 2: {
        if (native::wrs_tag_man_must_return((s32)his.a) != 0) {
            inc_phase();
            break;
        }
        s32 ab1 = (s32)nm::view::WrestlerView(his).area_bits() & 2;
        s32 file = native::cfg_pick_movement_file((s32)step.a, 5, 0);
        s32 kind = (ab1 != 0) ? 0 : 1;
        native::ama_start_animation((s32)his.a, file, kind);
        s32 rf3 = (s32)nm::view::WrestlerView(his).run_flags() & 8;
        if (rf3 != 0) {
            s16 corner = nm::view::WrestlerView(his).corner();
            nm::view::WrestlerView(his).facing() = native::math_angle_to((s32)(his + 0x120).a, (s32)(nm::addr::corner_points + (u32)((s32)corner * 0xC)));
            f32 wsl = native::caa_walk_step_length(P<void>((s32)his.a), 8);
            s32 fac3 = nm::view::WrestlerView(his).facing();
            P<void> out = his + 0x288;
            native::math_vector_from_angle(fac3, wsl, (s32)out.a);
        }
        if (native::ringstage_running_wall_step((s32)step.a, 1) == 0) {
            s32 f8e0 = (s32)nm::view::WrestlerView(his).flags_8e() & 1;
            bool play_bump = (f8e0 == 0);
            if (!play_bump) {
                s16 af = nm::view::WrestlerView(his).anim_frame();
                play_bump = (af == 1);
            }
            if (play_bump) {
                native::tfs_play_object_bump_sound((s32)his.a);
                s32 nf8e = (s32)nm::view::WrestlerView(his).flags_8e() | 1;
                nm::view::WrestlerView(his).flags_8e() = (u16)nf8e;
            }
            if (native::gea_try_running_through_ropes((s32)step.a, nm::view::WrestlerView(his).facing()) != 0) {
                s32 fac4 = nm::view::WrestlerView(his).facing();
                nm::view::WrestlerView(his).slide_turn() = fac4;
            } else {
                if (native::hiac_try_omg4_wall_break_from_step(static_cast<u32>(step.a))) {
                    return;
                }
                if (native::hiac_try_roof_dive_from_step(static_cast<u32>(step.a))) {
                    return;
                }
                if (native::gcf_try_running_action((s32)step.a) != 0) {
                    s32 st = nm::view::WrestlerView(his).state();
                    if (st != 8) {
                        s32 ne62 = (st != 0x62) ? 1 : 0;
                        s32 ne2a = (st != 0x2A) ? 1 : 0;
                        s32 both = ne62 & ne2a;
                        bool do_rel = (both != 0);
                        if (!do_rel) {
                            u32 hf = nm::view::WrestlerView(his).held_flags();
                            s32 hf0 = (s32)(hf & 1u);
                            do_rel = (hf0 == 0);
                        }
                        if (do_rel) {
                            native::cfg_release_held_object((s32)his.a, 0);
                        }
                    }
                }
                s32 tb1 = (s32)nm::view::WrestlerView(his).tie_up_bits() & 2;
                if (tb1 != 0) {
                    inc_phase();
                }
            }
        }
        break;
    }
    // Phase 3: slowing down; a running ground strike may start, else wait for the animation to end.
    case 3: {
        s32 mf3 = native::cfg_pick_movement_file((s32)step.a, 6, 0);
        s32 ab_is_0 = ((nm::view::WrestlerView(his).area_bits() & 2u) == 0u) ? 1 : 0;
        native::ama_start_animation((s32)his.a, mf3, ab_is_0);
        native::wh_find_touching_wrestler((s32)his.a, 0x40800000);
        native::eng_push_out_of_walls((s32)his.a, 0x3F800000, 0, 2);
        if (native::brc_try_running_ground_strike((s32)step.a) == 0) {
            native::maf_on_animation_ending((s32)step.a, 0);
        }
        break;
    }
    // Phases 4-5: the special running move; within its window it can flag a target who is in a matching state and facing.
    case 4: {
        native::ama_start_animation((s32)his.a, 0x2E4A, 3);
        s32 np3 = nm::view::WrestlerView(his).phase() + 1;
        nm::view::WrestlerView(his).phase() = np3;
        [[fallthrough]];
    }
    case 5: {
        native::qcs_move_wrestler_by((s32)his.a, (s32)(his + 0x288).a);
        native::wh_find_touching_wrestler((s32)his.a, 0x40800000);
        native::eng_push_out_of_walls((s32)his.a, 0x3F800000, 0, 0x22);
        if ((s32)nm::view::WrestlerView(his).anim_frame() >= (s32)nm::view::WrestlerView(his).anim_byte_2f6()) {
            P<void> tgt = nm::view::StepContextView(step).target_record();
            if (((nm::view::WrestlerView(his).area_bits() & nm::view::WrestlerView(tgt).area_bits()) & 5u) != 0u) {
                if (nm::view::WrestlerView(tgt).target_slot() == (s32)nm::view::WrestlerView(his).slot()) {
                    s32 tst = nm::view::WrestlerView(tgt).state();
                    s32 tst_m7 = tst - 7;
                    if ((u32)tst_m7 < 0x21u) {
                        bool check_win = false;
                        if (tst == 34) {
                            P<void> tgt2 = nm::view::StepContextView(step).target_record();
                            s32 below2 = (nm::view::WrestlerView(tgt2).phase() < 2) ? 1 : 0;
                            check_win = (below2 == 0);
                        } else if (tst == 7 || tst == 8 || (tst >= 35 && tst <= 39)) {
                            check_win = true;
                        }
                        if (check_win) {
                            P<void> tgt3 = nm::view::StepContextView(step).target_record();
                            s16 taf = nm::view::WrestlerView(tgt3).anim_frame();
                            s32 lt_start = ((s32)taf < (s32)nm::view::WrestlerView(tgt3).window_start_frame()) ? 1 : 0;
                            if (lt_start == 0) {
                                s32 gt_end = ((s32)nm::view::WrestlerView(tgt3).window_end_frame() < (s32)taf) ? 1 : 0;
                                if (gt_end == 0 && (f64)nm::view::WrestlerView(his).target_distance() < nm::f64_120_7()) {
                                    s32 ad = native::math_angle_difference(nm::view::WrestlerView(his).facing(), nm::view::WrestlerView(tgt3).facing());
                                    s32 mag = native::math_iabs(ad);
                                    s32 lt683 = (mag < 0x2AB) ? 1 : 0;
                                    if (lt683 == 0) {
                                        s32 ad2 = native::math_angle_difference(nm::view::WrestlerView(his).facing(), nm::view::WrestlerView(his).travel_angle());
                                        s32 in_arc = ((u32)(ad2 + 0x5FF) < 0x51Cu) ? 1 : 0;
                                        if (in_arc != 0) {
                                            P<void> tgt4 = nm::view::StepContextView(step).target_record();
                                            s32 nf8e = (s32)nm::view::WrestlerView(tgt4).flags_8e() | 0x40;
                                            nm::view::WrestlerView(tgt4).flags_8e() = (u16)nf8e;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        // On frame 0xB, letting go of button 0x20 switches to the ending animation; at the end return to running.
        s16 af3 = nm::view::WrestlerView(his).anim_frame();
        if (af3 == 0xB) {
            s32 ch5 = (s32)nm::view::StepContextView(step).controls_held() & 0x20;
            if (ch5 == 0) {
                native::ama_start_animation((s32)his.a, 0x2E4B, 1);
                nm::view::WrestlerView(his).phase() = nm::view::WrestlerView(his).phase() + 1;
            }
        }
        if (nm::view::WrestlerView(his).anim_frames_left() <= 0) {
            nm::view::WrestlerView(his).phase() = 2;
        }
        break;
    }
    // Phase 6: ending animation.
    case 6: {
        native::wh_find_touching_wrestler((s32)his.a, 0x40800000);
        native::eng_push_out_of_walls((s32)his.a, 0x3F800000, 0, 0x22);
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    }
    }
}

// Host-vector mirror of caa_object_span_from_wrestler.
static f32 gla_object_span_from_wrestler_host(s32 wrestler, s32 object, nm::Vec3f& out) {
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
    out.y = min_y;
    out.x = (f32)((f64)(nearest_pt.x + farthest_pt.x) * half);
    out.z = (f32)((f64)(nearest_pt.z + farthest_pt.z) * half);
    f32 span = native::math_distance_xz_native(nearest_pt, farthest_pt);
    return (f32)((f64)span * half);
}

// func_8012069C (find_strike_target)
// Finds the first thing a strike or object of the given kind can hit. Outside kind 0x18 the wrestler
// must be inside his animation's hit window. It walks the candidate list (wrestlers below 100,
// match objects above) and tests each by the rule for the kind: horizontal reach plus a height
// check against the candidate. Returns the candidate id, or -1 when nothing is hit.
s32 gla_find_strike_target(P<void> wrestler, s32 object, s32 kind) {
    f32 strike_radius = 0.0f;
    f32 object_radius = 0.0f;
    s32 candidate_record = 0;

    s32 targets[32];
    nm::Vec3f strike_pos{0.0f, 0.0f, 0.0f};
    nm::Vec3f cand_pos{0.0f, 0.0f, 0.0f};
    nm::Vec3f point_pos{0.0f, 0.0f, 0.0f};

    // Only inside the hit window (kind 0x18 is exempt).
    s32 kind_kept = kind;
    if (kind != 0x18) {
        s16 af = nm::view::WrestlerView(wrestler).anim_frame();
        if ((s32)af < (s32)nm::view::WrestlerView(wrestler).window_start_frame() || (s32)nm::view::WrestlerView(wrestler).window_end_frame() < (s32)af) {
            return -1;
        }
    }

    // Build the candidate list and the strike origin.
    native::teams_target_list_host(wrestler.a, object, static_cast<u32>(kind_kept), targets, 32);
    if (kind_kept == 0x18) {
        strike_radius = gla_object_span_from_wrestler_host((s32)wrestler.a, object, strike_pos);
    } else {
        auto wv = nm::view::WrestlerView(wrestler);
        strike_pos.x = __builtin_bit_cast(f32, static_cast<s32>(wv.body_x_bits()));
        strike_pos.y = wv.body_y();
        strike_pos.z = __builtin_bit_cast(f32, static_cast<s32>(wv.body_z_bits()));
    }

    s32 candidate = targets[0];
    s32 target_index = 0;
    if (candidate == -1) {
        return -1;
    }

    u32 kind_case = (u32)(kind_kept - 1);
    // Per candidate: work out its position and its vertical extent.
    for (;;) {
        f32 candidate_low, candidate_high;
        if (candidate < 0x64) {
            candidate_record = (s32)(nm::addr::wrestler_records + (u32)(candidate * 0x358));
            auto cand_w = nm::view::WrestlerView(candidate_record);
            cand_pos.x = __builtin_bit_cast(f32, static_cast<s32>(cand_w.body_x_bits()));
            cand_pos.y = cand_w.body_y();
            cand_pos.z = __builtin_bit_cast(f32, static_cast<s32>(cand_w.body_z_bits()));
            candidate_low = 10000.0f;
            for (s32 pi = 1; pi < 0x14; ++pi) {
                f32 py = cand_w.body_pt(static_cast<u32>((pi - 1) * 3 + 1));
                if (py < candidate_low) {
                    candidate_low = py;
                }
            }
            f32 ch = *P<f32>(nm::addr::body_part_radii_0_height + (u32)(candidate * 0x70));
            candidate_high = candidate_low + ch;
        } else {
            s32 obj_rec = (s32)(nm::addr::match_objects_by_id_base + (u32)(candidate * 0xB4));
            cand_pos.x = __builtin_bit_cast(f32, static_cast<s32>(nm::view::MatchObjectView(obj_rec).x_i()));
            cand_pos.y = nm::view::MatchObjectView(obj_rec).y();
            cand_pos.z = __builtin_bit_cast(f32, static_cast<s32>(nm::view::MatchObjectView(obj_rec).z_i()));
            f32 obj_y = nm::view::MatchObjectView(obj_rec).y();
            f64 h126 = nm::f64_126();
            f64 obj_yd = (f64)obj_y;
            f64 obj_low = obj_yd - h126;
            object_radius = 60.0f;
            candidate_high = (f32)(obj_yd + h126);
            candidate_low = (f32)obj_low;
        }

        s32 in_table = (kind_case < 0x1Fu) ? 1 : 0;
        bool advance_candidate = (in_table == 0);

        if (!advance_candidate) {
            // Helper: is this height within the candidate's vertical extent?
            auto check_vertical = [&](f32 py) -> bool {
                if (!(py <= candidate_high)) {
                    return false;
                }
                return (candidate_low <= py);
            };

            switch (kind_case) {
            // Kinds 20 and 23: any wrestler counts; objects are skipped.
            case 19:
            case 22: {
                s32 lt100 = (candidate < 0x64) ? 1 : 0;
                if (lt100 != 0) {
                } else {
                    advance_candidate = true;
                }
                break;
            }
            // Kinds 2 and 4: only his current target, and only while they share an area.
            case 1:
            case 3: {
                s32 lt100 = (candidate < 0x64) ? 1 : 0;
                bool hit = false;
                if (lt100 != 0) {
                    s32 tslot = nm::view::WrestlerView(wrestler).target_slot();
                    if (candidate == tslot) {
                        s32 shared = ((s32)nm::view::WrestlerView(wrestler).area_bits() & (s32)nm::view::WrestlerView(candidate_record).area_bits()) & 0x3C5;
                        if (shared != 0) {
                            hit = true;
                        }
                    }
                }
                if (!hit) {
                    advance_candidate = true;
                }
                break;
            }
            // Body strikes: test every body point listed for the move against the candidate's target points (or the object's radius).
            case 4:
            case 5:
            case 6:
            case 7:
            case 8:
            case 9:
            case 10:
            case 11:
            case 12:
            case 13:
            case 14:
            case 15:
            case 27:
            case 30: {
                f32 dist = native::math_distance_xz_native(strike_pos, cand_pos);
                f64 dist_d = (f64)dist;
                if (!(dist_d <= nm::f64_460_2())) {
                    advance_candidate = true;
                    break;
                }
                s32 cand_radii_off = candidate * 0x70;
                bool found = false;
                for (s32 i = 0;;) {
                    s32 mr = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
                    s8 pli = static_cast<s8>(nm::view::MoveRecordView(mr + i).body_point());
                    P<s8> plist = *P<P<s8>>(nm::addr::strike_body_point_lists + (u32)((s32)pli * 4));
                    if (*plist != -1) {
                        s32 pbyte = (s32)*P<u8>(plist) << 24;
                        for (;;) {
                            s32 pt = pbyte >> 24;
                            P<void> prec = wrestler + pt * 0xC + 0x114;
                            point_pos.x = __builtin_bit_cast(f32, static_cast<s32>(nm::view::Vec3iView(prec).x()));
                            point_pos.y = nm::view::Vec3fView(prec).y();
                            point_pos.z = __builtin_bit_cast(f32, static_cast<s32>(nm::view::Vec3iView(prec).z()));
                            s16 wslot = nm::view::WrestlerView(wrestler).slot();
                            strike_radius = *P<f32>(nm::addr::wrestler_body_part_radii + (u32)((s32)wslot * 0x70) + (u32)(pt * 4));
                            s32 lt100 = (candidate < 0x64) ? 1 : 0;
                            if (lt100 != 0) {
                                s8 tp = nm::strike_target_points();
                                s32 tp_idx = 0;
                                while (tp != -1) {
                                    const nm::Vec3f target_pt = native::math_read_vec3(static_cast<u32>(candidate_record + (s32)tp * 0xC + 0x114));
                                    f32 d2 = native::math_distance_xz_native(point_pos, target_pt);
                                    s32 rad_addr = (s32)(nm::addr::wrestler_body_part_radii + (u32)cand_radii_off + (u32)((s32)tp * 4));
                                    f32 crad = *P<f32>(rad_addr);
                                    tp_idx += 1;
                                    if (d2 <= (strike_radius + crad) && check_vertical(point_pos.y)) {
                                        found = true;
                                        break;
                                    }
                                    tp = *P<s8>(nm::addr::strike_target_points + (u32)tp_idx);
                                }
                            } else {
                                f32 d3 = native::math_distance_xz_native(point_pos, cand_pos);
                                if (d3 <= (strike_radius + object_radius) && check_vertical(point_pos.y)) {
                                    found = true;
                                }
                            }
                            if (found) {
                                break;
                            }
                            plist += 1;
                            s8 plv = *plist;
                            pbyte = (s32)*P<u8>(plist) << 24;
                            if (plv == -1) {
                                break;
                            }
                        }
                    }
                    if (found) {
                        break;
                    }
                    i += 1;
                    s32 ib3 = (i < 3) ? 1 : 0;
                    if (ib3 == 0) {
                        advance_candidate = true;
                        break;
                    }
                }
                break;
            }
            // Other kinds: test up to four move points, the carried ladder (kind 3) or the object itself (kind 0x18).
            case 0:
            case 2:
            case 16:
            case 17:
            case 18:
            case 20:
            case 21:
            case 23:
            case 24:
            case 25:
            case 26:
            case 28:
            case 29: {
                f32 dist4 = native::math_distance_xz_native(strike_pos, cand_pos);
                f64 dist4_d = (f64)dist4;
                if (!(dist4_d <= nm::f64_460_3())) {
                    advance_candidate = true;
                    break;
                }
                s32 is_special = ((kind_kept == 3) | (kind_kept == 0x18)) ? 1 : 0;
                s32 v39 = (-(s32)(is_special == 0)) & 3;
                s32 point_count = v39 | 1;
                s32 cand_radii_off = candidate * 0x70;
                bool found = false;
                for (s32 pnum = 0;;) {
                    if (kind_kept == 3) {
                        strike_radius = gla_object_span_from_wrestler_host((s32)wrestler.a, nm::view::WrestlerView(wrestler).ladder(), point_pos);
                    } else if (kind_kept == 0x18) {
                        point_pos = strike_pos;
                    } else {
                        s32 mr2 = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
                        s8 pt2 = static_cast<s8>(nm::view::MoveRecordView(mr2 + pnum).body_point());
                        P<void> prec2 = wrestler + (s32)pt2 * 0xC + 0x114;
                        point_pos.x = __builtin_bit_cast(f32, static_cast<s32>(nm::view::Vec3iView(prec2).x()));
                        point_pos.y = nm::view::Vec3fView(prec2).y();
                        point_pos.z = __builtin_bit_cast(f32, static_cast<s32>(nm::view::Vec3iView(prec2).z()));
                        s16 wslot2 = nm::view::WrestlerView(wrestler).slot();
                        strike_radius = *P<f32>(nm::addr::wrestler_body_part_radii + (u32)((s32)wslot2 * 0x70) + (u32)((s32)pt2 * 4));
                    }

                    s32 lt100 = (candidate < 0x64) ? 1 : 0;
                    if (lt100 != 0) {
                        s8 tp2 = nm::strike_target_points();
                        s32 tp_idx2 = 0;
                        while (tp2 != -1) {
                            const nm::Vec3f target_pt = native::math_read_vec3(static_cast<u32>(candidate_record + (s32)tp2 * 0xC + 0x114));
                            f32 d5 = native::math_distance_xz_native(point_pos, target_pt);
                            s32 rad_addr2 = (s32)(nm::addr::wrestler_body_part_radii + (u32)cand_radii_off + (u32)((s32)tp2 * 4));
                            f32 crad2 = *P<f32>(rad_addr2);
                            tp_idx2 += 1;
                            if (d5 <= (strike_radius + crad2) && check_vertical(point_pos.y)) {
                                found = true;
                                break;
                            }
                            tp2 = *P<s8>(nm::addr::strike_target_points + (u32)tp_idx2);
                        }
                    } else {
                        f32 d6 = native::math_distance_xz_native(point_pos, cand_pos);
                        if (d6 <= (strike_radius + object_radius) && check_vertical(point_pos.y)) {
                            found = true;
                        }
                    }
                    if (found) {
                        break;
                    }
                    pnum += 1;
                    s32 pnb = (pnum < point_count) ? 1 : 0;
                    if (pnb == 0) {
                        advance_candidate = true;
                        break;
                    }
                }
                break;
            }
            }
        }

        // A hit ends the search; otherwise move on to the next candidate.
        if (!advance_candidate) {
            return candidate;
        }
        target_index += 1;
        if (target_index >= 32) {
            return -1;
        }
        candidate = targets[target_index];
        if (candidate == -1) {
            return -1;
        }
    }
}

// func_801128C8 (roll_chance_by_kind)
// Rolls a chance out of 1000 for one of twenty kinds of event. Each kind works out its chance
// from tables or formulas using spirit, stamina, weight classes and move data of the wrestler
// and the other man; the value is clamped to 0..1000 before the roll. Returns the roll result.
s32 gla_roll_chance_by_kind(s32 wrestler, P<void> other, u32 kind) {
    s32 chance = 0;
    u32 kind_now = kind;

    // Helper: clamp the chance to 0..1000 and roll it.
    auto finish_roll = [&](s32 c) -> s32 {
        s32 in_range = (c < 0x3E9) ? 1 : 0;
        if (in_range == 0) {
            c = 0x3E8;
        }
        return native::core_chance_in_1000(static_cast<s32>(c & ((s32)~c >> 31)));
    };

    // Helper: turn a fraction into a chance out of 1000 and roll it.
    auto finish_fraction = [&](f64 frac) -> s32 {
        f64 scaled = frac * nm::f64_1000_4();
        return finish_roll(LIFT_TRUNC_W_D(scaled));
    };

    for (;;) {
        s32 stamina = native::wh_effective_stamina(wrestler);
        if (kind_now >= 0x14u) {
            return finish_roll(chance);
        }
        switch (kind_now) {
        // Kind 0: chance from a table indexed by spirit.
        case 0: {
            if ((s32)nm::view::WrestlerView(wrestler).spirit() >= (s32)nm::roll_chance_kind_0_rows()) {
                chance = nm::roll_chance_kind_0_rows_0_chance();
            } else {
                s32 row = 1;
                s32 roff;
                do {
                    roff = row * 4;
                    row += 1;
                } while ((s32)nm::view::WrestlerView(wrestler).spirit() < (s32)*P<s16>(nm::addr::roll_chance_kind_0_rows + (u32)roff));
                chance = *P<s16>(nm::addr::roll_chance_kind_0_rows_0_chance + (u32)roff);
            }
            return finish_roll(chance);
        }
        // Kind 1: spirit table, doubled for a heavier weight class and raised by stamina against a flagged opponent; with ability bit 0x1000 it re-rolls as kind 8.
        case 1: {
            s32 mi = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
            u8 hw = nm::view::MatchInfoView(mi).weight_class();
            s32 omi = static_cast<s32>(P<void>(nm::view::WrestlerView(other).match_info()).a);
            u8 ow = nm::view::MatchInfoView(omi).weight_class();
            s32 ow_cls = (s32)(s8)ow / 3;
            s32 roff = 0;
            for (;;) {
                s32 below = ((s32)nm::view::WrestlerView(wrestler).spirit() < (s32)*P<s16>(nm::addr::roll_chance_kind_1_rows + (u32)roff)) ? 1 : 0;
                if (below != 0) {
                    roff += 4;
                    continue;
                }
                break;
            }
            chance = *P<s16>(nm::addr::roll_chance_kind_1_rows_0_chance + (u32)roff);
            if (((s32)(s8)((s32)(s8)hw / 3) - (s32)(s8)ow_cls) > 0) {
                chance *= 2;
            }
            s32 gf2 = nm::view::WrestlerView(other).grab_flags() & 4;
            if (gf2 != 0) {
                s32 es2 = native::wh_effective_stamina(wrestler);
                if (es2 < 0xC0) {
                    if (es2 >= 0x80) {
                        chance *= 2;
                    }
                } else {
                    chance *= 4;
                }
            }
            s32 mi2 = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
            s32 ab12 = nm::view::MatchInfoView(mi2).ability_bits() & 0x1000;
            kind_now = 8u;
            if (ab12 != 0) {
                continue;
            }
            return finish_roll(chance);
        }
        // Kind 2: stamina table; never while meter flag 4 is set.
        case 2: {
            if ((nm::view::WrestlerView(wrestler).meter_flags() & 4u) != 0u) {
                return 0;
            }
            s32 below0 = (stamina < (s32)nm::roll_chance_kind_2_rows()) ? 1 : 0;
            if (below0 == 0) {
                f32 fval = nm::f32_3p90625();
                chance = LIFT_TRUNC_W_S(fval);
            } else {
                s32 row = 1;
                s32 roff;
                s32 again;
                do {
                    roff = row * 8;
                    again = (stamina < (s32)*P<s16>(nm::addr::roll_chance_kind_2_rows + (u32)roff)) ? 1 : 0;
                    row += 1;
                } while (again != 0);
                f32 rc = *P<f32>(nm::addr::f32_3p90625 + (u32)roff);
                chance = LIFT_TRUNC_W_S(rc);
            }
            return finish_roll(chance);
        }
        // Kind 3: chance from a table indexed by spirit.
        case 3: {
            if ((s32)nm::view::WrestlerView(wrestler).spirit() >= (s32)nm::roll_chance_kind_3_rows()) {
                chance = nm::roll_chance_kind_3_rows_0_chance();
            } else {
                s32 row = 1;
                s32 roff;
                do {
                    roff = row * 4;
                    row += 1;
                } while ((s32)nm::view::WrestlerView(wrestler).spirit() < (s32)*P<s16>(nm::addr::roll_chance_kind_3_rows + (u32)roff));
                chance = *P<s16>(nm::addr::roll_chance_kind_3_rows_0_chance + (u32)roff);
            }
            return finish_roll(chance);
        }
        // Kinds 4-6: formulas from move bytes, the other man's stamina and match info values.
        case 4: {
            u16 sp6 = static_cast<u16>(nm::view::WrestlerView(wrestler).spirit());
            P<void> mr = nm::view::WrestlerView(wrestler).move_record();
            s32 omi2 = static_cast<s32>(P<void>(nm::view::WrestlerView(other).match_info()).a);
            f64 d1 = nm::f64_1_26();
            s8 mrb9 = nm::view::MoveRecordView(mr).b9_s();
            s8 omib2 = static_cast<s8>(static_cast<u8>(nm::view::AbilityProfileView(omi2).style_2()));
            s32 sp_div30 = (s32)(s16)((s32)(s16)sp6 / 30);
            f64 frac = d1 / (f64)(((0xF - (s32)omib2) - (s32)mrb9) - sp_div30);
            return finish_fraction(frac);
        }
        case 5: {
            s32 es3 = nm_arg<s32>(native::wh_effective_stamina(P<void>((s32)other.a)));
            s32 lt25 = (es3 < 0x19) ? 1 : 0;
            chance = 0;
            if (lt25 != 0) {
                P<void> mr2 = nm::view::WrestlerView(wrestler).move_record();
                s32 off = (s32)nm::view::MoveRecordView(mr2).b10_s() * 4;
                f32 mc = *P<f32>(nm::addr::roll_chance_kind_5_move_chances + (u32)off);
                chance = LIFT_TRUNC_W_S(mc);
            }
            return finish_roll(chance);
        }
        case 6: {
            s32 mi3 = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
            s32 w58 = nm::view::WrestlerView(wrestler).unknown_58();
            s8 b7 = nm::view::MatchInfoView(mi3).byte_7();
            f64 d1 = nm::f64_1_27();
            s8 pbonus = *P<s8>(nm::addr::roll_chance_kind_6_bonuses + (u32)(s32)b7);
            s32 lterm = (w58 - 1) * 6;
            s32 div_v = (s32)pbonus + lterm;
            f64 div_d = (f64)(f32)div_v;
            f64 d1000 = nm::f64_1000_2();
            s32 qc = LIFT_TRUNC_W_D((d1 / div_d) * d1000);
            return finish_roll(qc);
        }
        // Kind 7: stamina table factor against the spirit shortfall; never while meter flag 4 is set.
        case 7: {
            if ((nm::view::WrestlerView(wrestler).meter_flags() & 4u) != 0u) {
                return 0;
            }
            f64 d1000 = nm::f64_1000_3();
            s32 row4 = 0;
            for (;;) {
                s32 below = (stamina < (s32)*P<s16>(nm::addr::roll_chance_kind_7_rows + (u32)row4)) ? 1 : 0;
                if (below != 0) {
                    row4 += 8;
                    continue;
                }
                break;
            }
            s16 sp7 = nm::view::WrestlerView(wrestler).spirit();
            f32 rf = *P<f32>(nm::addr::roll_chance_kind_7_rows_0_factor + (u32)row4);
            s32 gap40 = (0x64 - (s32)sp7) / 40;
            f32 ratio = (f32)gap40 / rf;
            f64 scaled = (f64)ratio * d1000;
            return finish_roll(LIFT_TRUNC_W_D(scaled));
        }
        // Kind 8: 500 minus ten times the spirit lead of the other man.
        case 8: {
            s32 gap = (s32)nm::view::WrestlerView(other).spirit() - (s32)nm::view::WrestlerView(wrestler).spirit();
            s32 clamped = gap & ((~gap) >> 31);
            s32 gap10 = clamped * 0xA;
            return finish_roll(0x1F4 - gap10);
        }
        // Kind 9: one in (4 - weapon plan chance).
        case 9: {
            s32 mi4 = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
            s8 wpc = nm::view::MatchInfoView(mi4).weapon_plan_chance();
            f64 d1 = nm::f64_1_28();
            s32 denom = 4 - (s32)wpc;
            f64 frac = d1 / (f64)denom;
            return finish_fraction(frac);
        }
        // Kind 10: certain while meter flag 4 is set; otherwise a table by weight gap and the other man's stamina.
        case 10: {
            s32 mf2 = (s32)nm::view::WrestlerView(wrestler).meter_flags() & 4;
            chance = 0x3E8;
            if (mf2 == 0) {
                s32 omi3 = static_cast<s32>(P<void>(nm::view::WrestlerView(other).match_info()).a);
                u8 ow3 = nm::view::MatchInfoView(omi3).weight_class();
                s32 mi5 = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
                u8 hw5 = nm::view::MatchInfoView(mi5).weight_class();
                s32 hw_cls = (s32)(s8)((s32)(s8)hw5 / 3);
                s32 wgap = (s32)(s8)((s32)(s8)ow3 / 3) - hw_cls;
                s32 wgap_p1 = (wgap < 0) ? 0 : (wgap + 1);
                s32 es5 = nm_arg<s32>(native::wh_effective_stamina(P<void>((s32)other.a)));
                s32 entry_at = wgap_p1 * 0x14;
                if (es5 < (s32)*P<s16>(nm::addr::roll_chance_weight_gap_rows + (u32)entry_at)) {
                    do {
                        entry_at += 4;
                    } while (es5 < (s32)*P<s16>(nm::addr::roll_chance_weight_gap_rows + (u32)entry_at));
                }
                chance = *P<s16>(nm::addr::roll_chance_weight_gap_rows_0_chance + (u32)entry_at);
            }
            return finish_roll(chance);
        }
        // Kinds 11-12: tables indexed by spirit and by the down timer.
        case 11: {
            if ((s32)nm::view::WrestlerView(wrestler).spirit() >= (s32)nm::roll_chance_kind_11_rows()) {
                chance = nm::roll_chance_kind_11_rows_0_chance();
            } else {
                s32 row = 1;
                s32 roff;
                do {
                    roff = row * 4;
                    row += 1;
                } while ((s32)nm::view::WrestlerView(wrestler).spirit() < (s32)*P<s16>(nm::addr::roll_chance_kind_11_rows + (u32)roff));
                chance = *P<s16>(nm::addr::roll_chance_kind_11_rows_0_chance + (u32)roff);
            }
            return finish_roll(chance);
        }
        case 12: {
            if ((s32)nm::view::WrestlerView(wrestler).down_timer() >= (s32)nm::roll_chance_kind_12_rows()) {
                chance = nm::roll_chance_kind_12_rows_0_chance();
            } else {
                s32 row = 1;
                s32 roff;
                do {
                    roff = row * 4;
                    row += 1;
                } while ((s32)nm::view::WrestlerView(wrestler).down_timer() < (s32)*P<s16>(nm::addr::roll_chance_kind_12_rows + (u32)roff));
                chance = *P<s16>(nm::addr::roll_chance_kind_12_rows_0_chance + (u32)roff);
            }
            return finish_roll(chance);
        }
        // Kinds 13-15: fixed chances; 16-18 use the wrestler's roll factor; 19 compares spirit plus a ladder rung bonus.
        case 13:
            return finish_roll(0x2BC);
        case 14:
            return finish_roll(0x1F4);
        case 15:
            return finish_roll(0x258);
        case 16:
        case 17:
        case 18: {
            s8 rf = nm::view::WrestlerView(wrestler).roll_factor();
            return finish_roll((s32)rf * 0x64);
        }
        case 19: {
            u16 osp2 = static_cast<u16>(nm::view::WrestlerView(other).spirit());
            u16 own_spirit = static_cast<u16>(nm::view::WrestlerView(wrestler).spirit());
            s32 rung = nm::view::WrestlerView(wrestler).rung();
            s8 rbonus = *P<s8>(nm::addr::roll_chance_ladder_rung_bonuses + (u32)rung);
            s32 sp_div5 = (s32)(s16)((s32)(s16)own_spirit / 5);
            s32 tenths = (s32)rbonus + ((s32)(s16)((s32)(s16)osp2 / 5) - sp_div5);
            return finish_roll(tenths * 0xA);
        }
        }
    }
}

} // namespace native
