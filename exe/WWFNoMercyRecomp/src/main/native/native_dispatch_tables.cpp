// native_dispatch_tables.cpp -- Direct C++ switch dispatchers for closed function-pointer tables.
// Replaces indirect LOOKUP_FUNC / nm_lookup_* MIPS-ABI calls with direct typed native calls.
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_direct_call.h"

namespace native {

// AI plan handler (112 known targets)
void dispatch_ai_plan(u32 fn_addr) {
    switch (fn_addr) {
    case 0x800F9C6Cu: native::ai_plan_19_unless_target_taken(); return;
    case 0x800FD970u: native::hooks_plan0_choose(); return;
    case 0x800FD98Cu: native::ssd_ai_plan_1_grapple(); return;
    case 0x800FDA7Cu: native::gwm_ai_plan_2_grapple_with_follow_up(); return;
    case 0x800FDCD8u: native::gcf_ai_plan_3_run_attack(); return;
    case 0x800FDEB8u: native::gla_ai_plan_4_5_rope_run_attack(); return;
    case 0x800FE508u: native::gwm_ai_plan_6_strike(); return;
    case 0x800FEA94u: native::ai_plan_7_defend_briefly(); return;
    case 0x800FEB14u: native::gam_ai_plan_8_lift_then_l(); return;
    case 0x800FEC98u: native::gcf_ai_plan_9_strike_combo(); return;
    case 0x800FEE64u: native::gwm_ai_plan_10_running_strike(); return;
    case 0x800FF288u: native::gwm_ai_plan_11_12_running_attack(); return;
    case 0x800FF5CCu: native::gla_ai_plan_13_14_attack_rising_target_by_kind(); return;
    case 0x800FFB98u: native::gwm_ai_plan_15_answer_runner(); return;
    case 0x80100174u: native::gcf_ai_plan_16_17_18_grab_runner(); return;
    case 0x80100398u: native::ssd_ai_plan_19_pull_up_lying_target(); return;
    case 0x80100478u: native::ai_plan_20_pull_up_then_follow_up(); return;
    case 0x8010051Cu: native::ama_ai_plan_21_l_stance_against_grapple(); return;
    case 0x80100624u: native::ai_plan_22_strike_lying_target(); return;
    case 0x801006E0u: native::caa_ai_plan_23_24_ground_grapple(); return;
    case 0x801009B0u: native::glb_ai_plan_25_in_front_grapple(); return;
    case 0x80101590u: native::gcf_ai_plan_26_grapple_move_input(); return;
    case 0x801023CCu: native::ai_plan_27_choose_again(); return;
    case 0x801023E8u: native::ai_plan_28_choose_again(); return;
    case 0x80102404u: native::caa_ai_plan_29_mash_buttons(); return;
    case 0x8010257Cu: native::ai_plan_30_while_whipped(); return;
    case 0x80102660u: native::gwm_ai_plan_31_mash_by_situation(); return;
    case 0x801028F0u: native::gwm_ai_plan_32_wait_and_watch(); return;
    case 0x80102C4Cu: native::gla_ai_plan_33_34_run_off_ropes(); return;
    case 0x80103120u: native::maf_ai_plan_35_through_ropes_from_apron(); return;
    case 0x80103310u: native::gce_ai_plan_36_leave_ring(); return;
    case 0x80103690u: native::gwm_ai_plan_37_attack_man_outside(); return;
    case 0x80103A5Cu: native::ai_plan_38_quick_taunt(); return;
    case 0x80103AA8u: native::gce_ai_plan_39_walk_to_spot(); return;
    case 0x80103F4Cu: native::ssd_ai_plan_40_run(); return;
    case 0x80104024u: native::cfg_ai_plan_41_walk_about_target(); return;
    case 0x801042F4u: native::ai_plan_42_timed_l_stance(); return;
    case 0x80104428u: native::ai_plan_43_timed_grapple_back(); return;
    case 0x801044B8u: native::caa_ai_plan_44_run_away(); return;
    case 0x80104648u: native::caa_ai_plan_45_back_away(); return;
    case 0x801047C4u: native::ai_plan_46_guard_strike(); return;
    case 0x80104860u: native::gwm_ai_plan_47_timed_r(); return;
    case 0x80104BB8u: native::ama_ai_plan_48_walk_up_to_target(); return;
    case 0x80104CDCu: native::gam_ai_plan_49_50_taunt(); return;
    case 0x80104E18u: native::gwm_ai_plan_51_running_attack_into_corner(); return;
    case 0x801050D0u: native::ai_plan_52_lift_lying_target(); return;
    case 0x80105134u: native::cfg_ai_plan_53_attack_while_rising(); return;
    case 0x80105354u: native::gce_ai_plan_54_while_knocked_down(); return;
    case 0x801057BCu: native::ai_plan_55_wait_for_target(); return;
    case 0x80105854u: native::agm_ai_plan_56_back_off_from_man_up_top(); return;
    case 0x80105934u: native::gcf_ai_plan_57_58_run_at_man_up_top(); return;
    case 0x80105AD0u: native::ama_ai_plan_59_strike_runner(); return;
    case 0x80105BDCu: native::gam_ai_plan_60_walk_back_along_apron(); return;
    case 0x80105D14u: native::gcf_ai_plan_61_go_tag_partner(); return;
    case 0x80105FC8u: native::htm_ai_plan_62_dive_over_ropes(); return;
    case 0x80106438u: native::gce_ai_plan_63_64_dive_over_ropes(); return;
    case 0x801068ACu: native::gce_ai_plan_65_66_climb_turnbuckle_and_dive(); return;
    case 0x80106D44u: native::gce_ai_plan_67_attack_from_apron(); return;
    case 0x8010711Cu: native::maf_ai_plan_68_run_in_and_strike(); return;
    case 0x8010735Cu: native::caa_ai_plan_69_wait_then_a_or_b(); return;
    case 0x801074E4u: native::ai_plan_70_answer_strike_counter(); return;
    case 0x8010761Cu: native::ai_plan_71_walk_down_until_z(); return;
    case 0x80107668u: native::gam_ai_plan_72_walk_by_quadrant(); return;
    case 0x80107854u: native::gwm_ai_plan_73_76_lift_for_ground_move(); return;
    case 0x80107A64u: native::gce_ai_plan_77_81_lift_then_strike(); return;
    case 0x80107E4Cu: native::gce_ai_plan_82_85_ground_move(); return;
    case 0x80108238u: native::glc_ai_plan_86_sidestep(); return;
    case 0x8010838Cu: native::cfg_ai_plan_87_dive_from_ropes_outside(); return;
    case 0x801085D8u: native::sls_ai_plan_88_running_dive_from_apron(); return;
    case 0x801086ACu: native::gwm_ai_plan_89_rope_run_at_rising_target(); return;
    case 0x801088ECu: native::maf_ai_plan_90_rope_run_at_runner(); return;
    case 0x80108B38u: native::htm_ai_plan_91_rope_dive_at_lying_target(); return;
    case 0x80108E28u: native::maf_ai_plan_92_top_dive_at_lying_target(); return;
    case 0x80108FECu: native::ai_plan_93_choose_again(); return;
    case 0x80109008u: native::ai_plan_94_l_at_man_in_corner(); return;
    case 0x801090D4u: native::gam_ai_plan_95_guard_armed_target(); return;
    case 0x80109244u: native::gce_ai_plan_96_99_ground_move(); return;
    case 0x80109650u: native::caa_ai_plan_100_l_at_rising_target(); return;
    case 0x801097A8u: native::maf_ai_plan_101_pick_up_weapon(); return;
    case 0x80109980u: native::gcf_ai_plan_102_whip_c_right(); return;
    case 0x80109BCCu: native::gwm_ai_plan_103_whip_with_stick(); return;
    case 0x80109F50u: native::glc_ai_plan_104_walk_along_apron(); return;
    case 0x8010A1D0u: native::gwm_ai_plan_105_109_running_attack(); return;
    case 0x8010A474u: native::gce_ai_plan_110_position_for_ground_move(); return;
    case 0x8010A9F4u: native::ai_plan_111_112_grapple_press(); return;
    case 0x8010AA5Cu: native::gcf_ai_plan_113_run(); return;
    case 0x8010AC3Cu: native::gwm_ai_plan_114_dodge_runner(); return;
    case 0x8010AEDCu: native::gea_ai_plan_115_strike_man_going_over(); return;
    case 0x8010B004u: native::gcf_ai_plan_116_run_over_lying_target(); return;
    case 0x8010B1C4u: native::gce_ai_plan_117_after_whip(); return;
    case 0x8010B544u: native::cfg_ai_plan_118_climb_in(); return;
    case 0x8010B8B0u: native::ai_plan_119_steer_run(); return;
    case 0x8010B8F8u: native::gce_ai_plan_120_steer_in_grapple(); return;
    case 0x8010BCC4u: native::gea_ai_plan_121_122_run_at_cage_wall(); return;
    case 0x8010BE00u: native::gam_ai_plan_123_to_cage_wall(); return;
    case 0x8010BFC8u: native::maf_ai_plan_124_125_126_hold_up_or_down(); return;
    case 0x8010C188u: native::gwm_ai_plan_127_128_129_climb_onto_cage(); return;
    case 0x8010C434u: native::ai_plan_130_c_up_with_down(); return;
    case 0x8010C48Cu: native::ai_plan_131_guard_while_close(); return;
    case 0x8010C51Cu: native::ai_plan_132_strike_from_cage_wall(); return;
    case 0x8010C58Cu: native::gce_ai_plan_133_take_ladder(); return;
    case 0x8010C9D8u: native::gcf_ai_plan_134_place_ladder(); return;
    case 0x8010CC0Cu: native::glc2_ai_plan_135_climb_ladder(); return;
    case 0x8010D57Cu: native::maf_ai_plan_136_climb_ladder_striking(); return;
    case 0x8010D6F0u: native::ai_plan_137_choose_again(); return;
    case 0x8010D70Cu: native::cfg_ai_plan_138_climb_ladder_for_prize(); return;
    case 0x8010D93Cu: native::gla_ai_plan_139_attack_man_on_ladder(); return;
    case 0x8010DED4u: native::ai_unreferenced_plan_reset_a(); return;
    case 0x8010DEF0u: native::cfg_ai_unreferenced_fetch_weapon_step(); return;
    case 0x8010E250u: native::ai_unreferenced_plan_reset_b(); return;
    case 0x8010E26Cu: native::glc_ai_unreferenced_go_to_ally_step(); return;
    case 0x8010E3F4u: native::gam_ai_unreferenced_go_to_next_man_step(); return;
    default: return;
    }
}

// wrestler state handler (182 known targets)
void dispatch_wrestler_state(u32 fn_addr, s32 step) {
    switch (fn_addr) {
    case 0x800E5DA0u: native::gea_wrestler_state_0_inactive(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E5EB8u: native::gce_wrestler_state_1_standing(lift_arg<P<void>>((gpr)(int64_t)step), 0, 0); return;
    case 0x800E638Cu: native::pmc_wrestler_state_9_apron_r_or_l(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E6424u: native::gcf_wrestler_state_21_crash_into_wall(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E6638u: native::gcf_wrestler_state_23_staggered_into_ropes(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x800E67F0u: native::gld_wrestler_state_27_taunt(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E7380u: native::caa_wrestler_state_28_taunt_with_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E7498u: native::gcf_wrestler_state_29_dodge_running_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E7658u: native::caa_wrestler_state_30_after_dodge(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E7778u: native::gce_wrestler_state_46_dazed_after_move(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E7AD4u: native::cfg_wrestler_state_47_starts_bleeding(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E7CA0u: native::gce_wrestler_state_48_back_to_standing(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E7FC0u: native::gla_wrestler_state_49_lying_on_mat(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x800E848Cu: native::gcf_wrestler_state_50_rising(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E866Cu: native::glc_wrestler_state_51_stagger_recover(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E873Cu: native::gwm_wrestler_state_53_staggering_back(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E8A70u: native::gwm_wrestler_state_76_guarding(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E8D28u: native::maf_wrestler_state_77_guard_hit(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E8F1Cu: native::gwm_wrestler_state_85_move_attacker(lift_arg<s32>((gpr)(int64_t)step)); return;
    case 0x800E9174u: native::cfg_wrestler_state_86_move_receiver(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E93D8u: native::agm_wrestler_state_91_catch_running_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E9480u: native::agm_wrestler_state_92_caught_while_running(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E9534u: native::ssd_wrestler_state_93_counterable_move_attacker(lift_arg<s32>((gpr)(int64_t)step)); return;
    case 0x800E95E0u: native::hfs_wrestler_state_94_counterable_move_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E9680u: native::agm_wrestler_state_95_move_continues_attacker(lift_arg<s32>((gpr)(int64_t)step)); return;
    case 0x800E9724u: native::agm_wrestler_state_96_move_continues_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E97B8u: native::gwm_wrestler_state_99_lying_man_hit(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E9A54u: native::htm_wrestler_state_100_strike_reversal_attacker(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x800E9C44u: native::gam_wrestler_state_101_strike_reversed_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E9DA8u: native::gam_wrestler_state_102_take_weapon_away(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E9EC8u: native::glc_wrestler_state_103_weapon_taken_away(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800E9F90u: native::pmc_wrestler_state_104_evade_blow(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EA01Cu: native::cfg_wrestler_state_105_strike_counter_attacker(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EA1E4u: native::cfg_wrestler_state_106_strike_countered_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EA3CCu: native::ssd_wrestler_state_107_l_stance(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EA474u: native::brc_wrestler_state_108_grapple_shove(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EA4F0u: native::pmc_wrestler_state_109_shoved_off_grapple(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EA574u: native::gcf_wrestler_state_131_double_team_lead(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x800EA6E4u: native::gam_wrestler_state_132_double_team_partner(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x800EA814u: native::ama_wrestler_state_133_double_teamed_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EA8FCu: native::gea_wrestler_state_136_catch_man_in_air(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EAA08u: native::ama_wrestler_state_137_caught_in_air(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EAAE4u: native::caa_wrestler_state_151_at_rising_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EAC40u: native::glc_wrestler_state_152_rising_man_stopped(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EAD70u: native::gam_wrestler_state_158_step_over_lying_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EAEDCu: native::gcf_wrestler_state_159_hop_over_lying_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EB0DCu: native::otf_wrestler_state_190_change_area(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x800EB334u: native::otf_wrestler_state_193_teeter_at_edge(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EB51Cu: native::ssd_wrestler_state_210_ring_center_pose_test(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EED7Cu: native::gce_wrestler_state_194_cage_whip_corner_attacker(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EF0ACu: native::gcf_wrestler_state_195_cage_whip_corner_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EF258u: native::gwm_wrestler_state_196_climb_over_cage_top(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EF4E0u: native::gcf_wrestler_state_197_drop_from_cage_top(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EF66Cu: native::caa_wrestler_state_198_knocked_on_cage_wall(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x800EF7D4u: native::gam_wrestler_state_199_on_cage_wall(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EF950u: native::gwm_wrestler_state_200_climb_cage_from_ring(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EFB70u: native::glc_wrestler_state_202_jolted_on_cage_wall(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x800EFC6Cu: native::gam_wrestler_state_203_running_attack_at_cage_climber(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EFDB4u: native::glc_wrestler_state_205_pull_man_off_cage(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x800EFE90u: native::ama_wrestler_state_206_pulled_off_cage(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E550u: native::pmc_wrestler_state_2_round_apron_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E5C8u: native::agm_wrestler_state_58_r_at_man_in_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E660u: native::brc_wrestler_state_59_61_65_man_in_corner_answer(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E6D0u: native::agm_wrestler_state_60_l_at_man_in_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E768u: native::pmc_wrestler_state_62_seat_man_in_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E7F4u: native::caa_wrestler_state_63_being_seated_in_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E928u: native::pmc_wrestler_state_64_at_man_seated_in_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E9ACu: native::wh_state_22_crash_by_ring_post(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010E9E8u: native::gwm_wrestler_state_24_in_corner(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8010EC90u: native::hfs_wrestler_state_25_corner_bump(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010ED30u: native::gcf_wrestler_state_52_seated_in_corner(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8010EFB0u: native::gla_wrestler_state_3_running(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010F624u: native::teams_rope_rebound(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010FB2Cu: native::gcf_wrestler_state_5_running_collision(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010FCDCu: native::pmc_wrestler_state_6_running_roll(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8010FD74u: native::htm_wrestler_state_165_turn_into_run(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80111AF0u: native::gwm_wrestler_state_54_lift_attacker(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80111DA8u: native::gam_wrestler_state_55_lifted_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80112FE0u: native::gwm_wrestler_state_66_pin_attacker(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80113308u: native::gcf_wrestler_state_67_pinned_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80113474u: native::gce_wrestler_state_68_74_pin_count_attacker(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80113860u: native::gla_wrestler_state_69_75_pin_count_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80119E00u: native::gwm_wrestler_state_127_hold_from_grapple(lift_arg<s32>((gpr)(int64_t)step)); return;
    case 0x8011A06Cu: native::gwm_wrestler_state_128_held_struggling(lift_arg<s32>((gpr)(int64_t)step), 0, 0); return;
    case 0x8011A580u: native::glb_wrestler_state_11_whipper(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011AC94u: native::cfg_wrestler_state_12_whipped(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011B5B0u: native::otf_wrestler_state_13_15_slam_man_into_prop(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011B934u: native::htm_wrestler_state_14_16_slammed_into_prop(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011BAC4u: native::gce_wrestler_state_17_19_grapple_walk_along_ropes(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011BDD8u: native::gcf_wrestler_state_18_20_walked_along_ropes(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011C9CCu: native::gwm_wrestler_state_208_shove_through_door(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011CC08u: native::brc_wrestler_state_209_shoved_through_door(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011D848u: native::rrcam_walk_in(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011E2F0u: native::gce_wrestler_state_112_over_top_rope(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011E748u: native::otf_wrestler_state_110_go_through_ropes(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8011EBC0u: native::otf_wrestler_state_111_climb_into_ring(lift_arg<s32>((gpr)(int64_t)step), 0); return;
    case 0x8011F2D0u: native::ama_wrestler_state_126_walk_to_ring_to_climb(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011F3A4u: native::ama_wrestler_state_150_walk_to_ropes_to_leave(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011F470u: native::gea_wrestler_state_164_tag_man_walk_out(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011F590u: native::gwm_wrestler_state_153_roll_away(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011F8D8u: native::cfg_wrestler_state_146_tag_man_back_to_apron(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8011FDE8u: native::otf_wrestler_state_154_155_through_ropes_running(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80122B6Cu: native::gcf_wrestler_state_26_running_corner_attack(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80122D24u: native::gce_wrestler_state_7_running_strike(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80123058u: native::cfg_wrestler_state_31_32_33_apron_attack(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x80123288u: native::gce_wrestler_state_34_striking(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801237A4u: native::gcf_wrestler_state_35_strike_follow_up(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012394Cu: native::glc_wrestler_state_36_strike_running_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80123A78u: native::gam_wrestler_state_37_getting_up_from_knockdown(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80123BD4u: native::gce_wrestler_state_40_97_98_strike_lying_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80123FDCu: native::gea_wrestler_state_38_39_weapon_strike(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801240F4u: native::glc_wrestler_state_8_running_weapon_strike(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801241E0u: native::gwm_wrestler_state_41_42_stomp_downed_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801244C0u: native::glc_wrestler_state_43_strike_man_in_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801245F0u: native::glc_wrestler_state_44_strike_man_seated_in_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80124720u: native::glc_wrestler_state_191_strike_down_at_man_outside(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80124850u: native::glc_wrestler_state_201_strike_man_on_cage_wall(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80124974u: native::gam_wrestler_state_204_strike_from_cage_wall(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80124AE4u: native::glb_wrestler_state_45_hit_reaction(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80125190u: native::gwm_wrestler_state_129_grapple_reversed_attacker(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801254C4u: native::gwm_wrestler_state_130_grapple_reverser(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80125900u: native::gce_wrestler_state_80_front_grapple_attempt(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80127390u: native::cfg_wrestler_state_81_grapple_attacker(lift_arg<s32>((gpr)(int64_t)step)); return;
    case 0x801278C4u: native::gla_wrestler_state_82_grappled_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80129128u: native::gla_wrestler_state_89_move_turnaround_attacker(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801297E0u: native::gce_wrestler_state_90_move_turnaround_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80129F04u: native::gam_wrestler_state_160_running_grapple_attacker(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012A034u: native::glc_wrestler_state_161_running_grappled_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012A648u: native::htm_wrestler_state_174_177_on_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012A888u: native::gwm_wrestler_state_170_mount_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012ABD4u: native::hfs_wrestler_state_171_step_off_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012AC9Cu: native::wr_state_172_climb_ladder_rung(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012ACFCu: native::wr_state_173_descend_ladder_rung(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012AD5Cu: native::tfs_wrestler_state_175_climb_to_ladder_top(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012ADCCu: native::tfs_wrestler_state_176_leave_ladder_top(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012AE3Cu: native::caa_wrestler_state_178_hit_on_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012AF68u: native::maf_wrestler_state_179_181_falling_off_ladder(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8012B17Cu: native::tfs_wrestler_state_180_grab_man_on_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012B1ECu: native::caa_wrestler_state_182_jump_from_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012B3D8u: native::ama_wrestler_state_183_strike_from_ladder_top(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012B4B0u: native::caa_wrestler_state_185_strike_on_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012B5DCu: native::wr_state_186_reverses_ladder_top_strike(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012B638u: native::wr_state_187_ladder_top_strike_reversed(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012B680u: native::cfg_wrestler_state_184_dive_from_ladder_top(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012B86Cu: native::gam_wrestler_state_188_falling_with_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8012BA50u: native::gce_wrestler_state_189_grab_prize_atop_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801332F0u: native::glc_wrestler_state_134_grapple_from_outside(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801333E4u: native::gcf_wrestler_state_135_grappled_from_outside(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80133584u: native::sls_wrestler_state_156_grapple_man_on_apron(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80133624u: native::sls_wrestler_state_157_grappled_on_apron(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80133CC0u: native::gce_wrestler_state_56_pull_up_lying_man(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80134114u: native::cfg_wrestler_state_57_pulled_up(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80135720u: native::gce_wrestler_state_166_partner_save_166(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80135C1Cu: native::gce_wrestler_state_167_partner_save_167(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80136094u: native::ssd_wrestler_state_168_reach_for_tag(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801361C0u: native::qcs_wrestler_state_169_tag_partner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80136240u: native::glc2_wrestler_state_70_ground_grapple_set_up(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80136AA8u: native::gce_wrestler_state_71_ground_grappled_man(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x80137044u: native::gwm_wrestler_state_72_hold(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80137364u: native::glb_wrestler_state_73_held(lift_arg<P<void>>((gpr)(int64_t)step), 0, 0); return;
    case 0x80138588u: native::gcf_wrestler_state_149_tag_corner_wait(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8013874Cu: native::teams_tagged_in(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801388B0u: native::sls_wrestler_state_148_tagging_out_at_corner(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8013A9D4u: native::glb_wrestler_state_10_up_on_turnbuckle(lift_arg<s32>((gpr)(int64_t)step)); return;
    case 0x8013B0B4u: native::teams_outside_dive(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8013B34Cu: native::gcf_wrestler_state_115_116_rope_dive_at_lying_man(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8013B538u: native::gcf_wrestler_state_117_118_192_dive_at_man_outside(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8013B704u: native::gcf_wrestler_state_119_springboard_attack(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8013B9E0u: native::gcf_wrestler_state_120_springboard_attack_b(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8013BB78u: native::teams_dive_over_ropes(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8013BE70u: native::gwm_wrestler_state_207_dive_off_cage_wall(lift_arg<P<void>>((gpr)(int64_t)step), 0); return;
    case 0x8013C164u: native::glb_wrestler_state_121_125_dive_from_turnbuckle(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8013F9DCu: native::gcf_wrestler_state_78_recovering(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8013FBB8u: native::gwm_wrestler_state_79_knocked_down(lift_arg<P<void>>((gpr)(int64_t)step), 0, 0); return;
    case 0x8014310Cu: native::gwm_wrestler_state_138_weapon_pull(lift_arg<s32>((gpr)(int64_t)step)); return;
    case 0x80143378u: native::awa_wrestler_state_139_drop_weapon(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801433E8u: native::gce_wrestler_state_140_weapon_pull_b(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80143750u: native::ssd_wrestler_state_141_set_up_ladder(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80143840u: native::glc_wrestler_state_142_put_held_object_down(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x8014391Cu: native::agm_wrestler_state_143_throw_weapon(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x801439C0u: native::tfs_wrestler_state_144_catch_thrown_weapon(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    case 0x80143A34u: native::gam_wrestler_state_145_pick_up_object(lift_arg<P<void>>((gpr)(int64_t)step)); return;
    default: return;
    }
}

// editor page handler (78 known targets)
void dispatch_editor_page(u32 fn_addr, P<void> editor) {
    switch (fn_addr) {
    case 0x801085BCu: native::htm_editor_top_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80108A5Cu: native::gla_editor_top_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x801090DCu: native::maf_edit_kind_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010955Cu: native::mn_edit_kind_page_leave(); return;
    case 0x80109564u: native::cfg_edit_kind_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010AC6Cu: native::menu_edit_main_page_leave(); return;
    case 0x8010AE24u: native::ovl_edit_main_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010B690u: native::cfg_appearance_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010C400u: native::menu_appearance_page_leave(); return;
    case 0x8010C450u: native::glb_appearance_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010CED4u: native::cfg_move_categories_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010D76Cu: native::menu_move_categories_page_leave(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010D7BCu: native::cfg_move_categories_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010E208u: native::cfg_fighting_style_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010EC30u: native::qcs_fighting_style_page_leave(); return;
    case 0x80109954u: native::photos_caw_main_preview(editor); return;
    case 0x8010ECC4u: native::cfg_fighting_style_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010F478u: native::cfg_parameters_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8010FE8Cu: native::ovl_parameters_page_leave(); return;
    case 0x8010FEFCu: native::gld_parameter_points_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80110B30u: native::photos_edit_slot_preview(editor); return;
    case 0x80111978u: native::menu_ally_enemy_page_leave(); return;
    case 0x801119ACu: native::gla_ally_enemy_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8011217Cu: native::cfg_name_entry_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8011294Cu: native::ssd_name_entry_page_leave(); return;
    case 0x80112ADCu: native::gld_name_entry_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80113C3Cu: native::gce_height_weight_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8011449Cu: native::chs_height_weight_page_leave(); return;
    case 0x801145E4u: native::gce_height_weight_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80114A8Cu: native::htm_weapon_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80115164u: native::awa_weapon_page_leave(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x801151E0u: native::maf_weapon_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80115338u: native::maf_music_video_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80115764u: native::aud_music_video_page_leave(); return;
    case 0x801157C4u: native::gcf_music_video_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80115A38u: native::glc2_part_edit_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x801166B0u: native::agm_part_edit_page_leave(); return;
    case 0x80116CC4u: native::rom_part_edit_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8011929Cu: native::otf_stables_name_page_enter(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80119624u: native::menu_stables_name_page_leave(); return;
    case 0x80119658u: native::otf_stables_name_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8011A050u: native::mn_item_gallery_page_enter(); return;
    case 0x8011A9C0u: native::mn_item_gallery_page_leave(); return;
    case 0x8011A9C8u: native::gce_item_gallery_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8011E914u: native::mn_superstar_select_page_enter(); return;
    case 0x8011F404u: native::mn_superstar_select_page_leave(); return;
    case 0x8011F40Cu: native::rom_ovl_d_superstar_select_run(editor.a); return;
    case 0x80124AA4u: native::cfg_costume_copy_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80125270u: native::awa_costume_copy_page_leave(); return;
    case 0x80125314u: native::gce_costume_copy_page_run(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80125B90u: native::htm_moves_subcategory_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x801260FCu: native::awa_moves_subcategory_page_leave(); return;
    case 0x80126178u: native::htm_moves_subcategory_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80126400u: native::htm_move_slots_page_enter(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80126864u: native::wrs_move_slots_page_leave(); return;
    case 0x801268F0u: native::gce_move_slots_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80127BD0u: native::htm_move_choice_page_enter(lift_arg<P<void>>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x80127FD4u: native::wrs_move_choice_page_leave(); return;
    case 0x80128074u: native::gcf_move_choice_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8012E4D0u: native::ama_team_size_page_run(); return;
    case 0x8012E610u: native::mn_mall_page_enter(); return;
    case 0x8012F5D4u: native::mn_mall_page_leave(); return;
    case 0x8012F5DCu: native::gla_mall_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x801320B0u: native::htm_tournament_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x801337B0u: native::ctrl_pak_page_enter(); return;
    case 0x801337D8u: native::ctrl_pak_page_leave(); return;
    case 0x801337E0u: native::gld_controller_pak_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x801343D4u: native::gcf_button_layout_page_run(); return;
    case 0x80135274u: native::mn_game_boy_page_enter(); return;
    case 0x8013529Cu: native::mn_game_boy_page_leave(); return;
    case 0x801352A4u: native::glb_game_boy_page_run(lift_arg<s32>((gpr)(int64_t)(s32)editor.a)); return;
    case 0x8013A8B0u: native::ama_card_page_run(); return;
    case 0x8013F450u: native::brc_rules_page_run(); return;
    case 0x8013F584u: native::htm_options_page_run(); return;
    case 0x8013F8C4u: native::gla_keyboard_page_run(); return;
    case 0x801404D8u: native::wrs_results_table_page_run(); return;
    case 0x8014175Cu: native::gam_profile_page_run(0); return;
    case 0x80142CACu: native::htm_parts_page_run(); return;
    case 0x80143EA0u: native::gam_moves_page_run(); return;
    case 0x8014434Cu: native::gcf_parameters_page_run(); return;
    case 0x80144E74u: native::glc_menu_move_choice_page_run(); return;
    default: return;
    }
}

// sound script command handler (47 known targets)
s32 dispatch_sound_script_cmd(u32 fn_addr, P<void> channel, P<void> script) {
    switch (fn_addr) {
    case 0x80026D40u: return nm_arg<s32>(native::ama_script_use_song_envelope(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x80026E8Cu: return nm_arg<s32>(native::ssd_script_loop_end(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x80027C44u: native::eng_set_script_reverb_control(lift_arg<s32>((gpr)(int64_t)(s32)channel.a)); return 0;
    case 0x800293DCu: return nm_arg<s32>(native::aud_script_random(lift_arg<s32>((gpr)(int64_t)(s32)channel.a)));
    case 0x80029CD0u: return nm_arg<s32>(native::misc_script_end(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a)));
    case 0x80029CF0u: return nm_arg<s32>(native::eng_script_set_instrument(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x80029D20u: return nm_arg<s32>(native::misc_script_set_glide(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x80029D40u: return nm_arg<s32>(native::sh_script_glide_off(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x80029D4Cu: return nm_arg<s32>(native::ssd_script_set_envelope(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x80029E74u: return nm_arg<s32>(native::agm_set_song_tempo(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x80029F58u: return nm_arg<s32>(native::misc_script_set_release_gap(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x80029F6Cu: return nm_arg<s32>(native::misc_script_set_hold_time(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x80029F90u: return nm_arg<s32>(native::core_script_set_vibrato(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A000u: return nm_arg<s32>(native::core_script_set_inverted_vibrato(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A074u: return nm_arg<s32>(native::sh_script_vibrato_off(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A084u: return nm_arg<s32>(native::core_script_set_note_length(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A0B4u: return nm_arg<s32>(native::sh_script_next_note_has_length(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A0C4u: return nm_arg<s32>(native::sh_script_set_transpose(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A0D4u: return nm_arg<s32>(native::sh_script_ignore_transpose(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A0E4u: return nm_arg<s32>(native::eng_script_set_fine_tune(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A13Cu: return nm_arg<s32>(native::aud_script_envelope_hold_on(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A14Cu: return nm_arg<s32>(native::aud_script_envelope_hold_off(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A158u: return nm_arg<s32>(native::sh_script_tie_on(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A168u: return nm_arg<s32>(native::sh_script_tie_off(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A174u: return nm_arg<s32>(native::qcs_script_loop_start(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A1E0u: return nm_arg<s32>(native::misc_script_set_gate(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A208u: return nm_arg<s32>(native::sh_script_gate_off(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A214u: return nm_arg<s32>(native::sh_script_velocity_per_note_on(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A224u: return nm_arg<s32>(native::sh_script_velocity_per_note_off(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A230u: return nm_arg<s32>(native::misc_script_set_velocity(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A244u: return nm_arg<s32>(native::misc_script_set_pan(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A260u: return nm_arg<s32>(native::util_script_skip_2(lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A268u: return nm_arg<s32>(native::chs_script_set_drum_map(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A2B0u: return nm_arg<s32>(native::sh_script_drum_map_off(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A2BCu: return nm_arg<s32>(native::util_script_skip_1(lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A2C4u: return nm_arg<s32>(native::pmc_script_jump_with_tracks(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A334u: return nm_arg<s32>(native::aud_script_set_reverb_amount(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A344u: return nm_arg<s32>(native::core_script_random_transpose(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A394u: return nm_arg<s32>(native::core_script_random_level(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A3E4u: return nm_arg<s32>(native::core_script_random_pan(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A434u: return nm_arg<s32>(native::sh_script_set_level(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A444u: return nm_arg<s32>(native::ama_script_start_sub_sound(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A514u: return nm_arg<s32>(native::core_script_set_bend_range(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A550u: return nm_arg<s32>(native::sh_script_set_auto_pan_speed(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A560u: return nm_arg<s32>(native::aud_script_select_reverb(lift_arg<P<u8>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A5A4u: return nm_arg<s32>(native::qcs_script_sound_event(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<P<void>>((gpr)(int64_t)(s32)script.a)));
    case 0x8002A614u: return nm_arg<s32>(native::sh_script_note_length_off(lift_arg<P<void>>((gpr)(int64_t)(s32)channel.a), lift_arg<s32>((gpr)(int64_t)(s32)script.a)));
    default: return 0;
    }
}

// scroll-list row builder (7 known targets)
s32 dispatch_scroll_list_row_builder(u32 fn_addr, s32 a0, s32 a1, s32 a2) {
    switch (fn_addr) {
    case 0x80114D54u: return nm_arg<s32>(native::lkd_build_weapon_list_row(lift_arg<s32>((gpr)(int64_t)a0), lift_arg<s32>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2)));
    case 0x8011556Cu: return nm_arg<s32>(native::lkd_build_music_list_row(lift_arg<s32>((gpr)(int64_t)a0), lift_arg<s32>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2)));
    case 0x80115668u: return nm_arg<s32>(native::lkd_build_video_list_row(lift_arg<s32>((gpr)(int64_t)a0), lift_arg<s32>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2)));
    case 0x8011C328u: return nm_arg<s32>(native::lkd_build_part_option_row(lift_arg<s32>((gpr)(int64_t)a0), lift_arg<s32>((gpr)(int64_t)a1), lift_arg<P<void>>((gpr)(int64_t)a2)));
    case 0x80126D88u: native::maf_show_favorite_mark(lift_arg<s32>((gpr)(int64_t)a0), lift_arg<s32>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2)); return 0;
    case 0x80128274u: return nm_arg<s32>(native::lkd_build_move_choice_row(lift_arg<s32>((gpr)(int64_t)a0), lift_arg<s32>((gpr)(int64_t)a1)));
    case 0x801309B4u: return nm_arg<s32>(native::maf_mall_item_row(lift_arg<s32>((gpr)(int64_t)a0), lift_arg<s32>((gpr)(int64_t)a1)));
    default: return 0;
    }
}

s32 caa_al_resample_pull_host(P<void> filter, s16& outp, s32 count, s32 commands);
s32 pmc_al_save_pull_host(P<void> filter, s16& outp, s32 count, s32 offset, s32 commands);

// audio filter pull handler (8 known targets)
s32 dispatch_al_filter_pull(u32 fn_addr, P<void> filter, s32 a1, s32 a2, s32 a3, s32 a4) {
    switch (fn_addr) {
    case 0x80031120u: return nm_arg<s32>(native::cfg_al_adpcm_pull(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<P<s16>>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2), lift_arg<P<void>>((u32)a4)));
    case 0x80031564u: return nm_arg<s32>(native::cfg_al_raw16_pull(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<P<u16>>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2), lift_arg<P<void>>((u32)a4)));
    case 0x80031C30u: return nm_arg<s32>(native::agm_al_aux_bus_pull(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2), lift_arg<s32>((gpr)(int64_t)a3), lift_arg<s32>((u32)a4)));
    case 0x80031D40u: return nm_arg<s32>(native::gla_al_envmixer_pull(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)a2), lift_arg<s32>((gpr)(int64_t)a3), lift_arg<s32>((u32)a4)));
    case 0x80032A10u: return nm_arg<s32>(native::ama_al_main_bus_pull(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2), lift_arg<s32>((gpr)(int64_t)a3), lift_arg<s32>((u32)a4)));
    case 0x80032B80u: return nm_arg<s32>(native::caa_al_resample_pull(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<P<u16>>((gpr)(int64_t)a1), lift_arg<s32>((gpr)(int64_t)a2), lift_arg<s32>((u32)a4)));
    case 0x80032E30u: {
        s16 outp = (a1 != 0) ? *P<s16>(static_cast<u32>(a1)) : 0;
        s32 res = native::htm_al_fx_pull_host(filter, outp, a2, a3, a4);
        if (a1 != 0) *P<s16>(static_cast<u32>(a1)) = outp;
        return res;
    }
    case 0x800339D0u: {
        s16 outp = (a1 != 0) ? *P<s16>(static_cast<u32>(a1)) : 0;
        s32 res = native::pmc_al_save_pull_host(filter, outp, a2, a3, a4);
        if (a1 != 0) *P<s16>(static_cast<u32>(a1)) = outp;
        return res;
    }
    default: return 0;
    }
}

// host-reference audio filter pull handler (8 known targets)
s32 dispatch_al_filter_pull_host(u32 fn_addr, P<void> filter, s16& outp, s32 count, s32 offset, s32 commands) {
    switch (fn_addr) {
    case 0x80031120u: return native::cfg_al_adpcm_pull_host(filter, outp, count, commands);
    case 0x80031564u: return native::cfg_al_raw16_pull_host(filter, outp, count, commands);
    case 0x80031C30u: return native::agm_al_aux_bus_pull_host(filter, outp, count, offset, commands);
    case 0x80031D40u: return native::gla_al_envmixer_pull(filter, count, offset, commands);
    case 0x80032A10u: return native::ama_al_main_bus_pull_host(filter, outp, count, offset, commands);
    case 0x80032B80u: return native::caa_al_resample_pull_host(filter, outp, count, commands);
    case 0x80032E30u: return native::htm_al_fx_pull_host(filter, outp, count, offset, commands);
    case 0x800339D0u: return native::pmc_al_save_pull_host(filter, outp, count, offset, commands);
    default: return 0;
    }
}

// audio filter parameter handler (8 known targets)
s32 dispatch_al_filter_param_native(u32 fn_addr, P<void> filter, s32 param_id, s32 param) {
    switch (fn_addr) {
    case 0x80031900u: native::gcf_al_load_param(lift_arg<s32>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)param_id), lift_arg<P<s32>>((gpr)(int64_t)param)); return 0;
    case 0x80031D0Cu: return nm_arg<s32>(native::core_al_aux_bus_param(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)param_id), lift_arg<s32>((gpr)(int64_t)param)));
    case 0x80032240u: return nm_arg<s32>(native::glc_al_envmixer_param(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)param_id), lift_arg<s32>((gpr)(int64_t)param)));
    case 0x80032B50u: return nm_arg<s32>(native::core_al_main_bus_param(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)param_id), lift_arg<s32>((gpr)(int64_t)param)));
    case 0x80032D6Cu: return nm_arg<s32>(native::glc_al_resample_param(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)param_id), lift_arg<s32>((gpr)(int64_t)param)));
    case 0x800331A4u: return nm_arg<s32>(native::sh_al_fx_param(lift_arg<P<s32>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)param_id), lift_arg<s32>((gpr)(int64_t)param)));
    case 0x800331B8u: return nm_arg<s32>(native::maf_al_fx_param_hdl(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)param_id), lift_arg<P<s32>>((gpr)(int64_t)param)));
    case 0x80033A78u: return nm_arg<s32>(native::misc_al_save_param(lift_arg<P<void>>((gpr)(int64_t)(s32)filter.a), lift_arg<s32>((gpr)(int64_t)param_id), lift_arg<s32>((gpr)(int64_t)param)));
    default: return 0;
    }
}

// audio DMA callback (1 known targets)
s32 dispatch_al_dma_callback(u32 fn_addr, s32 a0, s32 a1, s32 a2) {
    switch (fn_addr) {
    case 0x8002B0C0u: return nm_arg<s32>(native::themes_audio_dma(lift_arg<s32>((gpr)(int64_t)a0), lift_arg<s32>((gpr)(int64_t)a1)));
    default: return 0;
    }
}

// audio DMA-new procedure (1 known targets)
s32 dispatch_al_dma_new_native(u32 fn_addr, s32 a0) {
    switch (fn_addr) {
    case 0x8002B0B4u: return nm_arg<s32>(native::aud_dma_new());
    default: (void)a0; return 0;
    }
}

// N-audio synthesizer pull (2 known targets)
s32 dispatch_n_al_syn_pull(u32 fn_addr, s32 sample_offset, s32 commands) {
    switch (fn_addr) {
    case 0x8002D240u: return nm_arg<s32>(native::htm_n_al_fx_pull(lift_arg<s32>((gpr)(int64_t)sample_offset), lift_arg<s32>((gpr)(int64_t)commands)));
    case 0x8002B9B0u: return nm_arg<s32>(native::pmc_n_al_aux_bus_pull(lift_arg<s32>((gpr)(int64_t)sample_offset), lift_arg<s32>((gpr)(int64_t)commands)));
    default: return 0;
    }
}

// printf output callback (1 known targets)
s32 dispatch_printf_output(recomp_context* ctx, u32 fn_addr, s32 dst, s32 src, s32 count) {
    switch (fn_addr) {
    case 0x80036B28u: return nm_arg<s32>(native::misc_sprintf_output(lift_arg<s32>((gpr)(int64_t)dst), lift_arg<s32>((gpr)(int64_t)src), lift_arg<s32>((gpr)(int64_t)count)));
    default: return nm_lookup_r2(ctx, fn_addr, dst, src, count);
    }
}

}  // namespace native
