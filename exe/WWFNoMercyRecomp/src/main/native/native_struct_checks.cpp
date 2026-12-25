// native_struct_checks.cpp -- Compile-time layout verification for native data structs.
//
// Cross-checks every native struct draft in nm_native_structs_draft.h and every
// record-size and field-offset constant in nm_constants.h against the live RDRAM
// field offsets (nm_fields.h) and view strides (nm_views.h).
//
// This translation unit contains only static_assert declarations and emits zero
// runtime code or data.

#include <concepts>
#include <cstddef>
#include <type_traits>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-copy-with-user-provided-copy"
#endif
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#include "nm_cell.h"
#include "nm_constants.h"
#include "nm_host_bridge.h"
#include "nm_native_state.h"
#include "nm_native_structs_draft.h"

// =============================================================================
// Memory model and record-size cross-checks
// =============================================================================

static_assert(nm::consts::Memory::kRdramBase == nm::native_data::kRdramBase);
static_assert(nm::consts::Memory::kGuestPointerBytes == sizeof(nm::native_data::GuestPtr<void>));

static_assert(nm::consts::RecordSize::kWrestler == nm::view::WrestlerView::kStride);
static_assert(nm::consts::RecordSize::kWrestler == sizeof(nm::native_data::Wrestler));
static_assert(nm::consts::RecordSize::kMatchInfo == sizeof(nm::native_data::MatchInfo));
static_assert(nm::consts::RecordSize::kBone == sizeof(nm::native_data::Bone));
static_assert(nm::consts::RecordSize::kModelPart == sizeof(nm::native_data::ModelPart));
static_assert(nm::consts::RecordSize::kMenuRow == nm::view::MenuRowView::kStride);
static_assert(nm::consts::RecordSize::kMenuRow == sizeof(nm::native_data::MenuRow));
static_assert(nm::consts::RecordSize::kHudSprite == nm::view::HudSpriteView::kStride);
static_assert(nm::consts::RecordSize::kHudSprite == sizeof(nm::native_data::HudSprite));
static_assert(nm::consts::RecordSize::kSceneActor == nm::view::SceneActorView::kStride);
static_assert(nm::consts::RecordSize::kSceneActor == sizeof(nm::native_data::SceneActor));
static_assert(nm::consts::RecordSize::kVertex == nm::view::VertexView::kStride);
static_assert(nm::consts::RecordSize::kVertex == sizeof(nm::native_data::Vertex));
static_assert(nm::consts::RecordSize::kGfx == nm::view::GfxView::kStride);
static_assert(nm::consts::RecordSize::kGfx == sizeof(nm::native_data::Gfx));
static_assert(nm::consts::RecordSize::kVec3f == nm::view::Vec3fView::kStride);
static_assert(nm::consts::RecordSize::kVec3f == sizeof(nm::native_data::Vec3f));
static_assert(nm::consts::RecordSize::kMtxF == sizeof(nm::native_data::MtxF));

// Field-offset constants in nm_constants.h cross-checked against nm_fields.h and nm_native_structs_draft.h.
static_assert(nm::consts::RecordSize::kBoneMatrixOffset == nm::field::Bone::x);
static_assert(nm::consts::RecordSize::kBoneMatrixOffset == offsetof(nm::native_data::Bone, x));
static_assert(nm::field::Bone::flag_f4 == nm::consts::RecordSize::kBone + nm::field::Bone::hidden);
static_assert(nm::field::Bone::flag_1d0 == 2u * nm::consts::RecordSize::kBone + nm::field::Bone::hidden);
static_assert(nm::consts::MatchRules::kPinfallOffset == nm::field::MatchRules::pinfall);
static_assert(nm::consts::MatchRules::kSubmissionOffset == nm::field::MatchRules::submission);
static_assert(nm::consts::MatchRules::kTkoOffset == nm::field::MatchRules::tko);
static_assert(nm::consts::MatchRules::kRopeBreakOffset == nm::field::MatchRules::rope_break);
static_assert(nm::consts::MatchRules::kDqOffset == nm::field::MatchRules::dq);
static_assert(nm::consts::MatchRules::kCountOutOffset == nm::field::MatchRules::count_out);
static_assert(nm::consts::MatchRules::kBloodOffset == nm::field::MatchRules::blood);
static_assert(nm::consts::WrestlerFlags::RunFlags::kWordOffset == nm::field::Wrestler::state_counter);
static_assert(nm::consts::WrestlerFlags::RunFlags::kHalfOffset == nm::field::Wrestler::run_flags);

// =============================================================================
// Per-struct member offset cross-checks (all 34 structs in nm::native_data)
// =============================================================================

// Wrestler (201 fields)
static_assert(offsetof(nm::native_data::Wrestler, link_slot) == nm::field::Wrestler::link_slot);
static_assert(offsetof(nm::native_data::Wrestler, partner_slot) == nm::field::Wrestler::partner_slot);
static_assert(offsetof(nm::native_data::Wrestler, target_slot) == nm::field::Wrestler::target_slot);
static_assert(offsetof(nm::native_data::Wrestler, partner_slot_c) == nm::field::Wrestler::partner_slot_c);
static_assert(offsetof(nm::native_data::Wrestler, last_hopped) == nm::field::Wrestler::last_hopped);
static_assert(offsetof(nm::native_data::Wrestler, state) == nm::field::Wrestler::state);
static_assert(offsetof(nm::native_data::Wrestler, phase) == nm::field::Wrestler::phase);
static_assert(offsetof(nm::native_data::Wrestler, prev_state) == nm::field::Wrestler::prev_state);
static_assert(offsetof(nm::native_data::Wrestler, prev_phase) == nm::field::Wrestler::prev_phase);
static_assert(offsetof(nm::native_data::Wrestler, travel_angle) == nm::field::Wrestler::travel_angle);
static_assert(offsetof(nm::native_data::Wrestler, run_heading) == nm::field::Wrestler::run_heading);
static_assert(offsetof(nm::native_data::Wrestler, wanted_facing) == nm::field::Wrestler::wanted_facing);
static_assert(offsetof(nm::native_data::Wrestler, team_partner_slot) == nm::field::Wrestler::team_partner_slot);
static_assert(offsetof(nm::native_data::Wrestler, team_man_slot) == nm::field::Wrestler::team_man_slot);
static_assert(offsetof(nm::native_data::Wrestler, move_tally_index) == nm::field::Wrestler::move_tally_index);
static_assert(offsetof(nm::native_data::Wrestler, ladder) == nm::field::Wrestler::ladder);
static_assert(offsetof(nm::native_data::Wrestler, side) == nm::field::Wrestler::side);
static_assert(offsetof(nm::native_data::Wrestler, contact_44) == nm::field::Wrestler::contact_44);
static_assert(offsetof(nm::native_data::Wrestler, rung) == nm::field::Wrestler::rung);
static_assert(offsetof(nm::native_data::Wrestler, apron_turn_steps) == nm::field::Wrestler::apron_turn_steps);
static_assert(offsetof(nm::native_data::Wrestler, dive_target) == nm::field::Wrestler::dive_target);
static_assert(offsetof(nm::native_data::Wrestler, out_of_place_count) == nm::field::Wrestler::out_of_place_count);
static_assert(offsetof(nm::native_data::Wrestler, unknown_58) == nm::field::Wrestler::unknown_58);
static_assert(offsetof(nm::native_data::Wrestler, state_file) == nm::field::Wrestler::state_file);
static_assert(offsetof(nm::native_data::Wrestler, zone_index) == nm::field::Wrestler::zone_index);
static_assert(offsetof(nm::native_data::Wrestler, body_quadrant) == nm::field::Wrestler::body_quadrant);
static_assert(offsetof(nm::native_data::Wrestler, touching) == nm::field::Wrestler::touching);
static_assert(offsetof(nm::native_data::Wrestler, fouled_slot) == nm::field::Wrestler::fouled_slot);
static_assert(offsetof(nm::native_data::Wrestler, reversal_flags) == nm::field::Wrestler::reversal_flags);
static_assert(offsetof(nm::native_data::Wrestler, hit_flags) == nm::field::Wrestler::hit_flags);
static_assert(offsetof(nm::native_data::Wrestler, grab_flags) == nm::field::Wrestler::grab_flags);
static_assert(offsetof(nm::native_data::Wrestler, reversed_move_bits) == nm::field::Wrestler::reversed_move_bits);
static_assert(offsetof(nm::native_data::Wrestler, flags_80) == nm::field::Wrestler::flags_80);
static_assert(offsetof(nm::native_data::Wrestler, area_bits) == nm::field::Wrestler::area_bits);
static_assert(offsetof(nm::native_data::Wrestler, state_counter) == nm::field::Wrestler::state_counter);
static_assert(offsetof(nm::native_data::Wrestler, run_flags) == nm::field::Wrestler::run_flags);
static_assert(offsetof(nm::native_data::Wrestler, flags_88) == nm::field::Wrestler::flags_88);
static_assert(offsetof(nm::native_data::Wrestler, flags_8a) == nm::field::Wrestler::flags_8a);
static_assert(offsetof(nm::native_data::Wrestler, flags_8c) == nm::field::Wrestler::flags_8c);
static_assert(offsetof(nm::native_data::Wrestler, flags_8e) == nm::field::Wrestler::flags_8e);
static_assert(offsetof(nm::native_data::Wrestler, flags_90) == nm::field::Wrestler::flags_90);
static_assert(offsetof(nm::native_data::Wrestler, aftermath_bits) == nm::field::Wrestler::aftermath_bits);
static_assert(offsetof(nm::native_data::Wrestler, match_flags) == nm::field::Wrestler::match_flags);
static_assert(offsetof(nm::native_data::Wrestler, tag_bits) == nm::field::Wrestler::tag_bits);
static_assert(offsetof(nm::native_data::Wrestler, apron_stick_bits) == nm::field::Wrestler::apron_stick_bits);
static_assert(offsetof(nm::native_data::Wrestler, dive_side_mask) == nm::field::Wrestler::dive_side_mask);
static_assert(offsetof(nm::native_data::Wrestler, break_flags) == nm::field::Wrestler::break_flags);
static_assert(offsetof(nm::native_data::Wrestler, slot) == nm::field::Wrestler::slot);
static_assert(offsetof(nm::native_data::Wrestler, superstar) == nm::field::Wrestler::superstar);
static_assert(offsetof(nm::native_data::Wrestler, anim_frames_left) == nm::field::Wrestler::anim_frames_left);
static_assert(offsetof(nm::native_data::Wrestler, anim_frame) == nm::field::Wrestler::anim_frame);
static_assert(offsetof(nm::native_data::Wrestler, anim_file) == nm::field::Wrestler::anim_file);
static_assert(offsetof(nm::native_data::Wrestler, state_steps) == nm::field::Wrestler::state_steps);
static_assert(offsetof(nm::native_data::Wrestler, stamina) == nm::field::Wrestler::stamina);
static_assert(offsetof(nm::native_data::Wrestler, stamina_max) == nm::field::Wrestler::stamina_max);
static_assert(offsetof(nm::native_data::Wrestler, spirit) == nm::field::Wrestler::spirit);
static_assert(offsetof(nm::native_data::Wrestler, special_timer) == nm::field::Wrestler::special_timer);
static_assert(offsetof(nm::native_data::Wrestler, slide_steps) == nm::field::Wrestler::slide_steps);
static_assert(offsetof(nm::native_data::Wrestler, down_timer) == nm::field::Wrestler::down_timer);
static_assert(offsetof(nm::native_data::Wrestler, spirit_floor) == nm::field::Wrestler::spirit_floor);
static_assert(offsetof(nm::native_data::Wrestler, unknown_b8) == nm::field::Wrestler::unknown_b8);
static_assert(offsetof(nm::native_data::Wrestler, times_pinned) == nm::field::Wrestler::times_pinned);
static_assert(offsetof(nm::native_data::Wrestler, unknown_bc) == nm::field::Wrestler::unknown_bc);
static_assert(offsetof(nm::native_data::Wrestler, punishment_count) == nm::field::Wrestler::punishment_count);
static_assert(offsetof(nm::native_data::Wrestler, meter_bit5_timer) == nm::field::Wrestler::meter_bit5_timer);
static_assert(offsetof(nm::native_data::Wrestler, unknown_c4) == nm::field::Wrestler::unknown_c4);
static_assert(offsetof(nm::native_data::Wrestler, rest_counter) == nm::field::Wrestler::rest_counter);
static_assert(offsetof(nm::native_data::Wrestler, lying_hit_total) == nm::field::Wrestler::lying_hit_total);
static_assert(offsetof(nm::native_data::Wrestler, corner) == nm::field::Wrestler::corner);
static_assert(offsetof(nm::native_data::Wrestler, recovery_level) == nm::field::Wrestler::recovery_level);
static_assert(offsetof(nm::native_data::Wrestler, flight_frames) == nm::field::Wrestler::flight_frames);
static_assert(offsetof(nm::native_data::Wrestler, turn_steps) == nm::field::Wrestler::turn_steps);
static_assert(offsetof(nm::native_data::Wrestler, move_value) == nm::field::Wrestler::move_value);
static_assert(offsetof(nm::native_data::Wrestler, rumble_entrant) == nm::field::Wrestler::rumble_entrant);
static_assert(offsetof(nm::native_data::Wrestler, unknown_da) == nm::field::Wrestler::unknown_da);
static_assert(offsetof(nm::native_data::Wrestler, legal_time) == nm::field::Wrestler::legal_time);
static_assert(offsetof(nm::native_data::Wrestler, tag_stamina) == nm::field::Wrestler::tag_stamina);
static_assert(offsetof(nm::native_data::Wrestler, climb_hold_steps) == nm::field::Wrestler::climb_hold_steps);
static_assert(offsetof(nm::native_data::Wrestler, ended_pose) == nm::field::Wrestler::ended_pose);
static_assert(offsetof(nm::native_data::Wrestler, timed_flag) == nm::field::Wrestler::timed_flag);
static_assert(offsetof(nm::native_data::Wrestler, roll_factor) == nm::field::Wrestler::roll_factor);
static_assert(offsetof(nm::native_data::Wrestler, lying_hit_count) == nm::field::Wrestler::lying_hit_count);
static_assert(offsetof(nm::native_data::Wrestler, hurt_part) == nm::field::Wrestler::hurt_part);
static_assert(offsetof(nm::native_data::Wrestler, unknown_e8) == nm::field::Wrestler::unknown_e8);
static_assert(offsetof(nm::native_data::Wrestler, control_flags) == nm::field::Wrestler::control_flags);
static_assert(offsetof(nm::native_data::Wrestler, dive_flags) == nm::field::Wrestler::dive_flags);
static_assert(offsetof(nm::native_data::Wrestler, grapple_flags) == nm::field::Wrestler::grapple_flags);
static_assert(offsetof(nm::native_data::Wrestler, posture) == nm::field::Wrestler::posture);
static_assert(offsetof(nm::native_data::Wrestler, attack_input) == nm::field::Wrestler::attack_input);
static_assert(offsetof(nm::native_data::Wrestler, meter_flags) == nm::field::Wrestler::meter_flags);
static_assert(offsetof(nm::native_data::Wrestler, held_flags) == nm::field::Wrestler::held_flags);
static_assert(offsetof(nm::native_data::Wrestler, tie_up_bits) == nm::field::Wrestler::tie_up_bits);
static_assert(offsetof(nm::native_data::Wrestler, run_in_bits) == nm::field::Wrestler::run_in_bits);
static_assert(offsetof(nm::native_data::Wrestler, tag_flags) == nm::field::Wrestler::tag_flags);
static_assert(offsetof(nm::native_data::Wrestler, look_bits) == nm::field::Wrestler::look_bits);
static_assert(offsetof(nm::native_data::Wrestler, turnbuckle_bits) == nm::field::Wrestler::turnbuckle_bits);
static_assert(offsetof(nm::native_data::Wrestler, state_byte_f5) == nm::field::Wrestler::state_byte_f5);
static_assert(offsetof(nm::native_data::Wrestler, state_bits_f6) == nm::field::Wrestler::state_bits_f6);
static_assert(offsetof(nm::native_data::Wrestler, cage_bits) == nm::field::Wrestler::cage_bits);
static_assert(offsetof(nm::native_data::Wrestler, rumble_index) == nm::field::Wrestler::rumble_index);
static_assert(offsetof(nm::native_data::Wrestler, x) == nm::field::Wrestler::x);
static_assert(offsetof(nm::native_data::Wrestler, y) == nm::field::Wrestler::y);
static_assert(offsetof(nm::native_data::Wrestler, z) == nm::field::Wrestler::z);
static_assert(offsetof(nm::native_data::Wrestler, angle_108) == nm::field::Wrestler::angle_108);
static_assert(offsetof(nm::native_data::Wrestler, facing) == nm::field::Wrestler::facing);
static_assert(offsetof(nm::native_data::Wrestler, angle_110) == nm::field::Wrestler::angle_110);
static_assert(offsetof(nm::native_data::Wrestler, body_quad_x) == nm::field::Wrestler::body_quad_x);
static_assert(offsetof(nm::native_data::Wrestler, pos_y_118) == nm::field::Wrestler::pos_y_118);
static_assert(offsetof(nm::native_data::Wrestler, body_quad_z) == nm::field::Wrestler::body_quad_z);
static_assert(offsetof(nm::native_data::Wrestler, body_pts) == nm::field::Wrestler::body_x);
static_assert(offsetof(nm::native_data::Wrestler, walk_target_x) == nm::field::Wrestler::walk_target_x);
static_assert(offsetof(nm::native_data::Wrestler, walk_target_y) == nm::field::Wrestler::walk_target_y);
static_assert(offsetof(nm::native_data::Wrestler, walk_target_z) == nm::field::Wrestler::walk_target_z);
static_assert(offsetof(nm::native_data::Wrestler, walk_mid_x) == nm::field::Wrestler::walk_mid_x);
static_assert(offsetof(nm::native_data::Wrestler, walk_mid_y) == nm::field::Wrestler::walk_mid_y);
static_assert(offsetof(nm::native_data::Wrestler, walk_mid_z) == nm::field::Wrestler::walk_mid_z);
static_assert(offsetof(nm::native_data::Wrestler, walk_end_x) == nm::field::Wrestler::walk_end_x);
static_assert(offsetof(nm::native_data::Wrestler, walk_end_y) == nm::field::Wrestler::walk_end_y);
static_assert(offsetof(nm::native_data::Wrestler, walk_end_z) == nm::field::Wrestler::walk_end_z);
static_assert(offsetof(nm::native_data::Wrestler, slide_x) == nm::field::Wrestler::slide_x);
static_assert(offsetof(nm::native_data::Wrestler, dive_height_step) == nm::field::Wrestler::dive_height_step);
static_assert(offsetof(nm::native_data::Wrestler, slide_z) == nm::field::Wrestler::slide_z);
static_assert(offsetof(nm::native_data::Wrestler, slide_turn) == nm::field::Wrestler::slide_turn);
static_assert(offsetof(nm::native_data::Wrestler, landing_x) == nm::field::Wrestler::landing_x);
static_assert(offsetof(nm::native_data::Wrestler, landing_y) == nm::field::Wrestler::landing_y);
static_assert(offsetof(nm::native_data::Wrestler, landing_z) == nm::field::Wrestler::landing_z);
static_assert(offsetof(nm::native_data::Wrestler, word_2ac) == nm::field::Wrestler::word_2ac);
static_assert(offsetof(nm::native_data::Wrestler, join_heading) == nm::field::Wrestler::join_heading);
static_assert(offsetof(nm::native_data::Wrestler, word_2b4) == nm::field::Wrestler::word_2b4);
static_assert(offsetof(nm::native_data::Wrestler, target_distance) == nm::field::Wrestler::target_distance);
static_assert(offsetof(nm::native_data::Wrestler, walk_progress) == nm::field::Wrestler::walk_progress);
static_assert(offsetof(nm::native_data::Wrestler, walk_progress_step) == nm::field::Wrestler::walk_progress_step);
static_assert(offsetof(nm::native_data::Wrestler, body_part_health) == nm::field::Wrestler::body_part_health);
static_assert(offsetof(nm::native_data::Wrestler, vertical_speed) == nm::field::Wrestler::vertical_speed);
static_assert(offsetof(nm::native_data::Wrestler, gravity) == nm::field::Wrestler::gravity);
static_assert(offsetof(nm::native_data::Wrestler, match_info) == nm::field::Wrestler::match_info);
static_assert(offsetof(nm::native_data::Wrestler, anim_rec) == nm::field::Wrestler::anim_record);
static_assert(offsetof(nm::native_data::Wrestler, file_frames) == nm::field::Wrestler::file_frames);
static_assert(offsetof(nm::native_data::Wrestler, move_owner) == nm::field::Wrestler::move_owner);
static_assert(offsetof(nm::native_data::Wrestler, move_306) == nm::field::Wrestler::move_306);
static_assert(offsetof(nm::native_data::Wrestler, move_index) == nm::field::Wrestler::move_index);
static_assert(offsetof(nm::native_data::Wrestler, move) == nm::field::Wrestler::move);
static_assert(offsetof(nm::native_data::Wrestler, move_variant) == nm::field::Wrestler::move_variant);
static_assert(offsetof(nm::native_data::Wrestler, move_30e) == nm::field::Wrestler::move_30e);
static_assert(offsetof(nm::native_data::Wrestler, move_record) == nm::field::Wrestler::move_record);
static_assert(offsetof(nm::native_data::Wrestler, taken_move_owner) == nm::field::Wrestler::taken_move_owner);
static_assert(offsetof(nm::native_data::Wrestler, taken_move_306) == nm::field::Wrestler::taken_move_306);
static_assert(offsetof(nm::native_data::Wrestler, taken_move_index) == nm::field::Wrestler::taken_move_index);
static_assert(offsetof(nm::native_data::Wrestler, taken_move) == nm::field::Wrestler::taken_move);
static_assert(offsetof(nm::native_data::Wrestler, taken_move_variant) == nm::field::Wrestler::taken_move_variant);
static_assert(offsetof(nm::native_data::Wrestler, taken_move_30e) == nm::field::Wrestler::taken_move_30e);
static_assert(offsetof(nm::native_data::Wrestler, taken_rec) == 0x320u);
static_assert(offsetof(nm::native_data::Wrestler, alt_damage_move_id) == nm::field::Wrestler::alt_damage_move_id);
static_assert(offsetof(nm::native_data::Wrestler, taken_record_flags) == nm::field::Wrestler::taken_record_flags);
static_assert(offsetof(nm::native_data::Wrestler, move_tally) == nm::field::Wrestler::move_tally);
static_assert(offsetof(nm::native_data::Wrestler, nearest_wall) == nm::field::Wrestler::nearest_wall);
static_assert(offsetof(nm::native_data::Wrestler, second_wall) == nm::field::Wrestler::second_wall);
static_assert(offsetof(nm::native_data::Wrestler, zone_override) == nm::field::Wrestler::zone_override);
static_assert(offsetof(nm::native_data::Wrestler, pull_wall) == nm::field::Wrestler::pull_wall);

// MatchInfo / AbilityProfile (0x40 bytes)
static_assert(offsetof(nm::native_data::MatchInfo, bytes_00_1a) == nm::field::MatchInfo::walk_row);
static_assert(offsetof(nm::native_data::MatchInfo, move_word_0) == nm::field::AbilityProfile::move_word_0);
static_assert(offsetof(nm::native_data::MatchInfo, move_word_1) == nm::field::AbilityProfile::move_word_1);
static_assert(offsetof(nm::native_data::MatchInfo, ai_word_0) == nm::field::AbilityProfile::ai_word_0);
static_assert(offsetof(nm::native_data::MatchInfo, ai_word_3) == nm::field::AbilityProfile::ai_word_3);
static_assert(offsetof(nm::native_data::MatchInfo, ai_byte_3) == nm::field::AbilityProfile::ai_byte_3);
static_assert(offsetof(nm::native_data::MatchInfo, ability_bits) == nm::field::MatchInfo::ability_bits);
static_assert(offsetof(nm::native_data::MatchInfo, move_bits) == nm::field::MatchInfo::move_bits);
static_assert(offsetof(nm::native_data::MatchInfo, special_move_bits) == nm::field::MatchInfo::special_move_bits);
static_assert(offsetof(nm::native_data::MatchInfo, extra_byte) == nm::field::AbilityProfile::extra_byte);

// StepContext (12 fields)
static_assert(offsetof(nm::native_data::StepContext, slot) == nm::field::StepContext::slot);
static_assert(offsetof(nm::native_data::StepContext, target_slot) == nm::field::StepContext::target_slot);
static_assert(offsetof(nm::native_data::StepContext, taunt_input) == nm::field::StepContext::taunt_input);
static_assert(offsetof(nm::native_data::StepContext, controls_held) == nm::field::StepContext::controls_held);
static_assert(offsetof(nm::native_data::StepContext, controls_pressed) == nm::field::StepContext::controls_pressed);
static_assert(offsetof(nm::native_data::StepContext, stick_heading) == nm::field::StepContext::stick_heading);
static_assert(offsetof(nm::native_data::StepContext, word_28) == nm::field::StepContext::word_28);
static_assert(offsetof(nm::native_data::StepContext, his_record) == nm::field::StepContext::his_record);
static_assert(offsetof(nm::native_data::StepContext, target_record) == nm::field::StepContext::target_record);
static_assert(offsetof(nm::native_data::StepContext, other_record_1) == nm::field::StepContext::other_record_1);
static_assert(offsetof(nm::native_data::StepContext, other_record_2) == nm::field::StepContext::other_record_2);
static_assert(offsetof(nm::native_data::StepContext, other_record_3) == nm::field::StepContext::other_record_3);

// AiRecord (47 fields)
static_assert(offsetof(nm::native_data::AiRecord, plan) == nm::field::AiRecord::plan);
static_assert(offsetof(nm::native_data::AiRecord, plan_step) == nm::field::AiRecord::plan_step);
static_assert(offsetof(nm::native_data::AiRecord, plan_substep) == nm::field::AiRecord::plan_substep);
static_assert(offsetof(nm::native_data::AiRecord, buttons_held) == nm::field::AiRecord::buttons_held);
static_assert(offsetof(nm::native_data::AiRecord, buttons_pressed) == nm::field::AiRecord::buttons_pressed);
static_assert(offsetof(nm::native_data::AiRecord, built_buttons) == nm::field::AiRecord::built_buttons);
static_assert(offsetof(nm::native_data::AiRecord, special_byte_13) == nm::field::AiRecord::special_byte_13);
static_assert(offsetof(nm::native_data::AiRecord, special_byte_14) == nm::field::AiRecord::special_byte_14);
static_assert(offsetof(nm::native_data::AiRecord, step_counter) == nm::field::AiRecord::step_counter);
static_assert(offsetof(nm::native_data::AiRecord, difficulty) == nm::field::AiRecord::difficulty);
static_assert(offsetof(nm::native_data::AiRecord, skill_chance) == nm::field::AiRecord::skill_chance);
static_assert(offsetof(nm::native_data::AiRecord, own_situation) == nm::field::AiRecord::own_situation);
static_assert(offsetof(nm::native_data::AiRecord, own_stamina_estimate) == nm::field::AiRecord::own_stamina_estimate);
static_assert(offsetof(nm::native_data::AiRecord, own_spirit_estimate) == nm::field::AiRecord::own_spirit_estimate);
static_assert(offsetof(nm::native_data::AiRecord, own_quadrant) == nm::field::AiRecord::own_quadrant);
static_assert(offsetof(nm::native_data::AiRecord, own_vector_quadrant) == nm::field::AiRecord::own_vector_quadrant);
static_assert(offsetof(nm::native_data::AiRecord, own_last_state) == nm::field::AiRecord::own_last_state);
static_assert(offsetof(nm::native_data::AiRecord, target_situation) == nm::field::AiRecord::target_situation);
static_assert(offsetof(nm::native_data::AiRecord, target_stamina_estimate) == nm::field::AiRecord::target_stamina_estimate);
static_assert(offsetof(nm::native_data::AiRecord, target_spirit_estimate) == nm::field::AiRecord::target_spirit_estimate);
static_assert(offsetof(nm::native_data::AiRecord, target_down_time) == nm::field::AiRecord::target_down_time);
static_assert(offsetof(nm::native_data::AiRecord, target_corner) == nm::field::AiRecord::target_corner);
static_assert(offsetof(nm::native_data::AiRecord, target_vector_quadrant) == nm::field::AiRecord::target_vector_quadrant);
static_assert(offsetof(nm::native_data::AiRecord, target_state_at_plan) == nm::field::AiRecord::target_state_at_plan);
static_assert(offsetof(nm::native_data::AiRecord, word_5c) == nm::field::AiRecord::word_5c);
static_assert(offsetof(nm::native_data::AiRecord, punishment_countdown) == nm::field::AiRecord::punishment_countdown);
static_assert(offsetof(nm::native_data::AiRecord, estimate_of_68) == nm::field::AiRecord::estimate_of_68);
static_assert(offsetof(nm::native_data::AiRecord, heading) == nm::field::AiRecord::heading);
static_assert(offsetof(nm::native_data::AiRecord, target_distance) == nm::field::AiRecord::target_distance);
static_assert(offsetof(nm::native_data::AiRecord, corner_distance) == nm::field::AiRecord::corner_distance);
static_assert(offsetof(nm::native_data::AiRecord, corner_distance_1) == nm::field::AiRecord::corner_distance_1);
static_assert(offsetof(nm::native_data::AiRecord, corner_distance_2) == nm::field::AiRecord::corner_distance_2);
static_assert(offsetof(nm::native_data::AiRecord, corner_distance_3) == nm::field::AiRecord::corner_distance_3);
static_assert(offsetof(nm::native_data::AiRecord, reach_distance) == nm::field::AiRecord::reach_distance);
static_assert(offsetof(nm::native_data::AiRecord, ai_flags) == nm::field::AiRecord::ai_flags);
static_assert(offsetof(nm::native_data::AiRecord, place_bits) == nm::field::AiRecord::place_bits);
static_assert(offsetof(nm::native_data::AiRecord, choice_bits) == nm::field::AiRecord::choice_bits);
static_assert(offsetof(nm::native_data::AiRecord, follow_up_plan) == nm::field::AiRecord::follow_up_plan);
static_assert(offsetof(nm::native_data::AiRecord, move_list) == nm::field::AiRecord::move_list);
static_assert(offsetof(nm::native_data::AiRecord, level_values) == nm::field::AiRecord::level_values);
static_assert(offsetof(nm::native_data::AiRecord, reading_90) == nm::field::AiRecord::reading_90);
static_assert(offsetof(nm::native_data::AiRecord, plan_counter_9a) == nm::field::AiRecord::plan_counter_9a);
static_assert(offsetof(nm::native_data::AiRecord, plan_step_count) == nm::field::AiRecord::plan_step_count);
static_assert(offsetof(nm::native_data::AiRecord, plan_distance) == nm::field::AiRecord::plan_distance);
static_assert(offsetof(nm::native_data::AiRecord, plan_point_x) == nm::field::AiRecord::plan_point_x);
static_assert(offsetof(nm::native_data::AiRecord, plan_point_y) == nm::field::AiRecord::plan_point_y);
static_assert(offsetof(nm::native_data::AiRecord, plan_point_z) == nm::field::AiRecord::plan_point_z);

// MatchObject (45 fields)
static_assert(offsetof(nm::native_data::MatchObject, holder) == nm::field::MatchObject::holder);
static_assert(offsetof(nm::native_data::MatchObject, kind) == nm::field::MatchObject::kind);
static_assert(offsetof(nm::native_data::MatchObject, held_by) == nm::field::MatchObject::held_by);
static_assert(offsetof(nm::native_data::MatchObject, last_holder) == nm::field::MatchObject::last_holder);
static_assert(offsetof(nm::native_data::MatchObject, link_10) == nm::field::MatchObject::link_10);
static_assert(offsetof(nm::native_data::MatchObject, climber_side_0) == nm::field::MatchObject::climber_side_0);
static_assert(offsetof(nm::native_data::MatchObject, climber_side_1) == nm::field::MatchObject::climber_side_1);
static_assert(offsetof(nm::native_data::MatchObject, tip_count) == nm::field::MatchObject::tip_count);
static_assert(offsetof(nm::native_data::MatchObject, flags) == nm::field::MatchObject::flags);
static_assert(offsetof(nm::native_data::MatchObject, wobble_time) == nm::field::MatchObject::wobble_time);
static_assert(offsetof(nm::native_data::MatchObject, wobble_x) == nm::field::MatchObject::wobble_x);
static_assert(offsetof(nm::native_data::MatchObject, wobble_y) == nm::field::MatchObject::wobble_y);
static_assert(offsetof(nm::native_data::MatchObject, wobble_z) == nm::field::MatchObject::wobble_z);
static_assert(offsetof(nm::native_data::MatchObject, kept_angle_34) == nm::field::MatchObject::kept_angle_34);
static_assert(offsetof(nm::native_data::MatchObject, kept_angle_38) == nm::field::MatchObject::kept_angle_38);
static_assert(offsetof(nm::native_data::MatchObject, kept_angle_3c) == nm::field::MatchObject::kept_angle_3c);
static_assert(offsetof(nm::native_data::MatchObject, kept_angle_40) == nm::field::MatchObject::kept_angle_40);
static_assert(offsetof(nm::native_data::MatchObject, x) == nm::field::MatchObject::x);
static_assert(offsetof(nm::native_data::MatchObject, y) == nm::field::MatchObject::y);
static_assert(offsetof(nm::native_data::MatchObject, z) == nm::field::MatchObject::z);
static_assert(offsetof(nm::native_data::MatchObject, angle_50) == nm::field::MatchObject::angle_50);
static_assert(offsetof(nm::native_data::MatchObject, angle_54) == nm::field::MatchObject::angle_54);
static_assert(offsetof(nm::native_data::MatchObject, angle_58) == nm::field::MatchObject::angle_58);
static_assert(offsetof(nm::native_data::MatchObject, angle_5c) == nm::field::MatchObject::angle_5c);
static_assert(offsetof(nm::native_data::MatchObject, velocity_x) == nm::field::MatchObject::velocity_x);
static_assert(offsetof(nm::native_data::MatchObject, velocity_y) == nm::field::MatchObject::velocity_y);
static_assert(offsetof(nm::native_data::MatchObject, velocity_z) == nm::field::MatchObject::velocity_z);
static_assert(offsetof(nm::native_data::MatchObject, spin_6c) == nm::field::MatchObject::spin_6c);
static_assert(offsetof(nm::native_data::MatchObject, spin_70) == nm::field::MatchObject::spin_70);
static_assert(offsetof(nm::native_data::MatchObject, spin_74) == nm::field::MatchObject::spin_74);
static_assert(offsetof(nm::native_data::MatchObject, spin) == nm::field::MatchObject::spin);
static_assert(offsetof(nm::native_data::MatchObject, gravity) == nm::field::MatchObject::gravity);
static_assert(offsetof(nm::native_data::MatchObject, unknown_80) == nm::field::MatchObject::unknown_80);
static_assert(offsetof(nm::native_data::MatchObject, unknown_84) == nm::field::MatchObject::unknown_84);
static_assert(offsetof(nm::native_data::MatchObject, spin_step_88) == nm::field::MatchObject::spin_step_88);
static_assert(offsetof(nm::native_data::MatchObject, spin_step_8c) == nm::field::MatchObject::spin_step_8c);
static_assert(offsetof(nm::native_data::MatchObject, spin_step_90) == nm::field::MatchObject::spin_step_90);
static_assert(offsetof(nm::native_data::MatchObject, spin_94) == nm::field::MatchObject::spin_94);
static_assert(offsetof(nm::native_data::MatchObject, effect_speed_98) == nm::field::MatchObject::effect_speed_98);
static_assert(offsetof(nm::native_data::MatchObject, effect_speed_9c) == nm::field::MatchObject::effect_speed_9c);
static_assert(offsetof(nm::native_data::MatchObject, effect_speed_a0) == nm::field::MatchObject::effect_speed_a0);
static_assert(offsetof(nm::native_data::MatchObject, effect_speed_a0_step) == nm::field::MatchObject::effect_speed_a0_step);
static_assert(offsetof(nm::native_data::MatchObject, kept_x) == nm::field::MatchObject::kept_x);
static_assert(offsetof(nm::native_data::MatchObject, kept_y) == nm::field::MatchObject::kept_y);
static_assert(offsetof(nm::native_data::MatchObject, kept_z) == nm::field::MatchObject::kept_z);

// MatchRules (7 fields)
static_assert(offsetof(nm::native_data::MatchRules, pinfall) == nm::field::MatchRules::pinfall);
static_assert(offsetof(nm::native_data::MatchRules, submission) == nm::field::MatchRules::submission);
static_assert(offsetof(nm::native_data::MatchRules, tko) == nm::field::MatchRules::tko);
static_assert(offsetof(nm::native_data::MatchRules, rope_break) == nm::field::MatchRules::rope_break);
static_assert(offsetof(nm::native_data::MatchRules, dq) == nm::field::MatchRules::dq);
static_assert(offsetof(nm::native_data::MatchRules, count_out) == nm::field::MatchRules::count_out);
static_assert(offsetof(nm::native_data::MatchRules, blood) == nm::field::MatchRules::blood);

// RopePush (9 fields)
static_assert(offsetof(nm::native_data::RopePush, kind) == nm::field::RopePush::kind);
static_assert(offsetof(nm::native_data::RopePush, frames) == nm::field::RopePush::frames);
static_assert(offsetof(nm::native_data::RopePush, place) == nm::field::RopePush::place);
static_assert(offsetof(nm::native_data::RopePush, current_y) == nm::field::RopePush::current_y);
static_assert(offsetof(nm::native_data::RopePush, current_z) == nm::field::RopePush::current_z);
static_assert(offsetof(nm::native_data::RopePush, target_y) == nm::field::RopePush::target_y);
static_assert(offsetof(nm::native_data::RopePush, target_z) == nm::field::RopePush::target_z);
static_assert(offsetof(nm::native_data::RopePush, step_y) == nm::field::RopePush::step_y);
static_assert(offsetof(nm::native_data::RopePush, step_z) == nm::field::RopePush::step_z);

// WallRecord (12 fields)
static_assert(offsetof(nm::native_data::WallRecord, corner_x) == nm::field::WallRecord::corner_x);
static_assert(offsetof(nm::native_data::WallRecord, corner0_y) == nm::field::WallRecord::corner0_y);
static_assert(offsetof(nm::native_data::WallRecord, corner1_y) == nm::field::WallRecord::corner1_y);
static_assert(offsetof(nm::native_data::WallRecord, corner2_y) == nm::field::WallRecord::corner2_y);
static_assert(offsetof(nm::native_data::WallRecord, corner3_y) == nm::field::WallRecord::corner3_y);
static_assert(offsetof(nm::native_data::WallRecord, normal_x) == nm::field::WallRecord::normal_x);
static_assert(offsetof(nm::native_data::WallRecord, normal_y) == nm::field::WallRecord::normal_y);
static_assert(offsetof(nm::native_data::WallRecord, normal_z) == nm::field::WallRecord::normal_z);
static_assert(offsetof(nm::native_data::WallRecord, wall_number) == nm::field::WallRecord::wall_number);
static_assert(offsetof(nm::native_data::WallRecord, kind) == nm::field::WallRecord::kind);
static_assert(offsetof(nm::native_data::WallRecord, flags) == nm::field::WallRecord::flags);
static_assert(offsetof(nm::native_data::WallRecord, next) == nm::field::WallRecord::next);

// ControlHistory (11 fields, 0x38 stride)
static_assert(offsetof(nm::native_data::ControlHistory, held_ring) == nm::field::ControlHistory::held_history);
static_assert(offsetof(nm::native_data::ControlHistory, pressed_ring) == nm::field::ControlHistory::pressed_history);
static_assert(offsetof(nm::native_data::ControlHistory, held) == nm::field::ControlHistory::held);
static_assert(offsetof(nm::native_data::ControlHistory, pressed) == nm::field::ControlHistory::pressed);
static_assert(offsetof(nm::native_data::ControlHistory, stick_x) == nm::field::ControlHistory::stick_x);
static_assert(offsetof(nm::native_data::ControlHistory, stick_y) == nm::field::ControlHistory::stick_y);
static_assert(offsetof(nm::native_data::ControlHistory, w36) == nm::field::ControlHistRec::w36);

// SlotExtras (8 fields)
static_assert(offsetof(nm::native_data::SlotExtras, spirit_rate) == nm::field::SlotExtras::spirit_rate);
static_assert(offsetof(nm::native_data::SlotExtras, stat_1) == nm::field::SlotExtras::stat_1);
static_assert(offsetof(nm::native_data::SlotExtras, stat_2) == nm::field::SlotExtras::stat_2);
static_assert(offsetof(nm::native_data::SlotExtras, stat_3) == nm::field::SlotExtras::stat_3);
static_assert(offsetof(nm::native_data::SlotExtras, stat_4) == nm::field::SlotExtras::stat_4);
static_assert(offsetof(nm::native_data::SlotExtras, stat_5) == nm::field::SlotExtras::stat_5);
static_assert(offsetof(nm::native_data::SlotExtras, flags_6) == nm::field::SlotExtras::flags_6);
static_assert(offsetof(nm::native_data::SlotExtras, flags_7) == nm::field::SlotExtras::flags_7);

// MoveRecord (12 fields)
static_assert(offsetof(nm::native_data::MoveRecord, reach) == nm::field::MoveRecord::reach);
static_assert(offsetof(nm::native_data::MoveRecord, b6) == nm::field::MoveRecord::b6);
static_assert(offsetof(nm::native_data::MoveRecord, byte_7) == nm::field::MoveRecord::byte_7);
static_assert(offsetof(nm::native_data::MoveRecord, b9) == nm::field::MoveRecord::b9);
static_assert(offsetof(nm::native_data::MoveRecord, b10) == nm::field::MoveRecord::b10);
static_assert(offsetof(nm::native_data::MoveRecord, byte_c) == nm::field::MoveRecord::byte_c);
static_assert(offsetof(nm::native_data::MoveRecord, body_point) == nm::field::MoveRecord::body_point);
static_assert(offsetof(nm::native_data::MoveRecord, body_point_10) == nm::field::MoveRecord::body_point_10);
static_assert(offsetof(nm::native_data::MoveRecord, byte_11) == nm::field::MoveRecord::byte_11);
static_assert(offsetof(nm::native_data::MoveRecord, byte_18) == nm::field::MoveRecord::byte_18);
static_assert(offsetof(nm::native_data::MoveRecord, flags) == nm::field::MoveRecord::flags);
static_assert(offsetof(nm::native_data::MoveRecord, word_66) == nm::field::MoveRecord::word_66);

// Clock (3 fields)
static_assert(offsetof(nm::native_data::Clock, minutes) == nm::field::Clock::minutes);
static_assert(offsetof(nm::native_data::Clock, seconds) == nm::field::Clock::seconds);
static_assert(offsetof(nm::native_data::Clock, sub_steps) == nm::field::Clock::sub_steps);

// SlotClock (3 fields)
static_assert(offsetof(nm::native_data::SlotClock, minutes) == nm::field::SlotClock::minutes);
static_assert(offsetof(nm::native_data::SlotClock, seconds) == nm::field::SlotClock::seconds);
static_assert(offsetof(nm::native_data::SlotClock, ticks) == nm::field::SlotClock::ticks);

// MenuRow (27 fields)
static_assert(offsetof(nm::native_data::MenuRow, row_word_8) == nm::field::MenuRow::row_word_8);
static_assert(offsetof(nm::native_data::MenuRow, row_word_18) == nm::field::MenuRow::row_word_18);
static_assert(offsetof(nm::native_data::MenuRow, x) == nm::field::MenuRow::x);
static_assert(offsetof(nm::native_data::MenuRow, y) == nm::field::MenuRow::y);
static_assert(offsetof(nm::native_data::MenuRow, slide_offset) == nm::field::MenuRow::slide_offset);
static_assert(offsetof(nm::native_data::MenuRow, flags) == nm::field::MenuRow::flags);
static_assert(offsetof(nm::native_data::MenuRow, choice) == nm::field::MenuRow::choice);
static_assert(offsetof(nm::native_data::MenuRow, value) == nm::field::MenuRow::value);
static_assert(offsetof(nm::native_data::MenuRow, stored_choice) == nm::field::MenuRow::stored_choice);
static_assert(offsetof(nm::native_data::MenuRow, slide_speed) == nm::field::MenuRow::slide_speed);
static_assert(offsetof(nm::native_data::MenuRow, bar_position) == nm::field::MenuRow::bar_position);
static_assert(offsetof(nm::native_data::MenuRow, wobble_phase) == nm::field::MenuRow::wobble_phase);
static_assert(offsetof(nm::native_data::MenuRow, alpha) == nm::field::MenuRow::alpha);
static_assert(offsetof(nm::native_data::MenuRow, unlit) == nm::field::MenuRow::unlit);
static_assert(offsetof(nm::native_data::MenuRow, help_text) == nm::field::MenuRow::help_text);
static_assert(offsetof(nm::native_data::MenuRow, word_5c) == nm::field::MenuRow::word_5c);
static_assert(offsetof(nm::native_data::MenuRow, layer) == nm::field::MenuRow::layer);
static_assert(offsetof(nm::native_data::MenuRow, label) == nm::field::MenuRow::label);
static_assert(offsetof(nm::native_data::MenuRow, kind_data) == nm::field::MenuRow::kind_data);
static_assert(offsetof(nm::native_data::MenuRow, def) == nm::field::MenuRow::def);
static_assert(offsetof(nm::native_data::MenuRow, style) == nm::field::MenuRow::style);
static_assert(offsetof(nm::native_data::MenuRow, draw_object) == nm::field::MenuRow::draw_object);
static_assert(offsetof(nm::native_data::MenuRow, list_top) == nm::field::MenuRow::list_top);
static_assert(offsetof(nm::native_data::MenuRow, list_count) == nm::field::MenuRow::list_count);
static_assert(offsetof(nm::native_data::MenuRow, word_78) == nm::field::MenuRow::word_78);
static_assert(offsetof(nm::native_data::MenuRow, word_7a) == nm::field::MenuRow::word_7a);
static_assert(offsetof(nm::native_data::MenuRow, word_7c) == nm::field::MenuRow::word_7c);

// MenuRowDef (14 fields)
static_assert(offsetof(nm::native_data::MenuRowDef, x) == nm::field::MenuRowDef::x);
static_assert(offsetof(nm::native_data::MenuRowDef, y) == nm::field::MenuRowDef::y);
static_assert(offsetof(nm::native_data::MenuRowDef, word_4) == nm::field::MenuRowDef::word_4);
static_assert(offsetof(nm::native_data::MenuRowDef, up) == nm::field::MenuRowDef::up);
static_assert(offsetof(nm::native_data::MenuRowDef, down) == nm::field::MenuRowDef::down);
static_assert(offsetof(nm::native_data::MenuRowDef, left) == nm::field::MenuRowDef::left);
static_assert(offsetof(nm::native_data::MenuRowDef, right) == nm::field::MenuRowDef::right);
static_assert(offsetof(nm::native_data::MenuRowDef, label) == nm::field::MenuRowDef::label);
static_assert(offsetof(nm::native_data::MenuRowDef, help_text) == nm::field::MenuRowDef::help_text);
static_assert(offsetof(nm::native_data::MenuRowDef, style) == nm::field::MenuRowDef::style);
static_assert(offsetof(nm::native_data::MenuRowDef, anim_flags) == nm::field::MenuRowDef::anim_flags);
static_assert(offsetof(nm::native_data::MenuRowDef, linked_item) == nm::field::MenuRowDef::linked_item);
static_assert(offsetof(nm::native_data::MenuRowDef, action) == nm::field::MenuRowDef::action);
static_assert(offsetof(nm::native_data::MenuRowDef, flags) == nm::field::MenuRowDef::flags);

// MenuScreen (12 fields)
static_assert(offsetof(nm::native_data::MenuScreen, page_entry) == nm::field::MenuScreen::page_entry);
static_assert(offsetof(nm::native_data::MenuScreen, cursor) == nm::field::MenuScreen::cursor);
static_assert(offsetof(nm::native_data::MenuScreen, cleared_at_start) == nm::field::MenuScreen::cleared_at_start);
static_assert(offsetof(nm::native_data::MenuScreen, moving) == nm::field::MenuScreen::moving);
static_assert(offsetof(nm::native_data::MenuScreen, x_offset) == nm::field::MenuScreen::x_offset);
static_assert(offsetof(nm::native_data::MenuScreen, ease_value) == nm::field::MenuScreen::ease_value);
static_assert(offsetof(nm::native_data::MenuScreen, ease_step) == nm::field::MenuScreen::ease_step);
static_assert(offsetof(nm::native_data::MenuScreen, rows) == nm::field::MenuScreen::rows);
static_assert(offsetof(nm::native_data::MenuScreen, bone) == nm::field::MenuScreen::bone);
static_assert(offsetof(nm::native_data::MenuScreen, draw_state) == nm::field::MenuScreen::draw_state);
static_assert(offsetof(nm::native_data::MenuScreen, matrix) == nm::field::MenuScreen::matrix);
static_assert(offsetof(nm::native_data::MenuScreen, draw_state_134) == nm::field::MenuScreen::draw_state_134);

// PageEntry (2 fields)
static_assert(offsetof(nm::native_data::PageEntry, defs) == nm::field::PageEntry::defs);
static_assert(offsetof(nm::native_data::PageEntry, count) == nm::field::PageEntry::count);

// HudSprite (10 fields)
static_assert(offsetof(nm::native_data::HudSprite, x) == nm::field::HudSprite::x);
static_assert(offsetof(nm::native_data::HudSprite, y) == nm::field::HudSprite::y);
static_assert(offsetof(nm::native_data::HudSprite, anchor_x) == nm::field::HudSprite::anchor_x);
static_assert(offsetof(nm::native_data::HudSprite, anchor_y) == nm::field::HudSprite::anchor_y);
static_assert(offsetof(nm::native_data::HudSprite, scale_x) == nm::field::HudSprite::scale_x);
static_assert(offsetof(nm::native_data::HudSprite, scale_y) == nm::field::HudSprite::scale_y);
static_assert(offsetof(nm::native_data::HudSprite, red) == nm::field::HudSprite::red);
static_assert(offsetof(nm::native_data::HudSprite, green) == nm::field::HudSprite::green);
static_assert(offsetof(nm::native_data::HudSprite, blue) == nm::field::HudSprite::blue);
static_assert(offsetof(nm::native_data::HudSprite, alpha) == nm::field::HudSprite::alpha);

// Widget (32 fields)
static_assert(offsetof(nm::native_data::Widget, first_child) == nm::field::Widget::first_child);
static_assert(offsetof(nm::native_data::Widget, next) == nm::field::Widget::next);
static_assert(offsetof(nm::native_data::Widget, vertices) == nm::field::Widget::vertices);
static_assert(offsetof(nm::native_data::Widget, display_list) == nm::field::Widget::display_list);
static_assert(offsetof(nm::native_data::Widget, draw_object) == nm::field::Widget::draw_object);
static_assert(offsetof(nm::native_data::Widget, mode) == nm::field::Widget::mode);
static_assert(offsetof(nm::native_data::Widget, unknown_21) == nm::field::Widget::unknown_21);
static_assert(offsetof(nm::native_data::Widget, vertex_count) == nm::field::Widget::vertex_count);
static_assert(offsetof(nm::native_data::Widget, matrix) == nm::field::Widget::matrix);
static_assert(offsetof(nm::native_data::Widget, picture) == nm::field::Widget::picture);
static_assert(offsetof(nm::native_data::Widget, palette) == nm::field::Widget::palette);
static_assert(offsetof(nm::native_data::Widget, x) == nm::field::Widget::x);
static_assert(offsetof(nm::native_data::Widget, y) == nm::field::Widget::y);
static_assert(offsetof(nm::native_data::Widget, angle) == nm::field::Widget::angle);
static_assert(offsetof(nm::native_data::Widget, scale_x) == nm::field::Widget::scale_x);
static_assert(offsetof(nm::native_data::Widget, scale_y) == nm::field::Widget::scale_y);
static_assert(offsetof(nm::native_data::Widget, alpha) == nm::field::Widget::alpha);
static_assert(offsetof(nm::native_data::Widget, effects) == nm::field::Widget::effects);
static_assert(offsetof(nm::native_data::Widget, step_x) == nm::field::Widget::step_x);
static_assert(offsetof(nm::native_data::Widget, step_y) == nm::field::Widget::step_y);
static_assert(offsetof(nm::native_data::Widget, spin_step) == nm::field::Widget::spin_step);
static_assert(offsetof(nm::native_data::Widget, scale_step_x) == nm::field::Widget::scale_step_x);
static_assert(offsetof(nm::native_data::Widget, scale_step_y) == nm::field::Widget::scale_step_y);
static_assert(offsetof(nm::native_data::Widget, fade_step) == nm::field::Widget::fade_step);
static_assert(offsetof(nm::native_data::Widget, target_x) == nm::field::Widget::target_x);
static_assert(offsetof(nm::native_data::Widget, target_y) == nm::field::Widget::target_y);
static_assert(offsetof(nm::native_data::Widget, target_scale_x) == nm::field::Widget::target_scale_x);
static_assert(offsetof(nm::native_data::Widget, target_scale_y) == nm::field::Widget::target_scale_y);
static_assert(offsetof(nm::native_data::Widget, shattering) == nm::field::Widget::shattering);
static_assert(offsetof(nm::native_data::Widget, picture_file) == nm::field::Widget::picture_file);
static_assert(offsetof(nm::native_data::Widget, palette_file) == nm::field::Widget::palette_file);
static_assert(offsetof(nm::native_data::Widget, delay) == nm::field::Widget::delay);

// TitleRecord + TitleHistoryEntry
static_assert(offsetof(nm::native_data::TitleHistoryEntry, b2) == nm::field::TitleRecord::holder);
static_assert(offsetof(nm::native_data::TitleHistoryEntry, b3) == nm::field::TitleRecord::partner);
static_assert(offsetof(nm::native_data::TitleHistoryEntry, b4) == nm::field::TitleRecord::holder_costume);
static_assert(offsetof(nm::native_data::TitleHistoryEntry, b5) == nm::field::TitleRecord::partner_costume);
static_assert(offsetof(nm::native_data::TitleRecord, holder_u) == nm::field::TitleRecord::holder_u);
static_assert(offsetof(nm::native_data::TitleRecord, state) == nm::field::TitleRecord::state);

// PresetRecord
static_assert(offsetof(nm::native_data::PresetRecord, mode) == nm::field::PresetRecord::mode);
static_assert(offsetof(nm::native_data::PresetRecord, arena) == nm::field::PresetRecord::arena);
static_assert(offsetof(nm::native_data::PresetRecord, rules) == nm::field::PresetRecord::rules);
static_assert(offsetof(nm::native_data::PresetRecord, kind) == nm::field::PresetRecord::kind);
static_assert(offsetof(nm::native_data::PresetRecord, flags) == nm::field::PresetRecord::flags);

// SceneActor (57 fields)
static_assert(offsetof(nm::native_data::SceneActor, moveset_flags) == nm::field::SceneActor::moveset_flags);
static_assert(offsetof(nm::native_data::SceneActor, move_slot_0) == nm::field::SceneActor::move_slot_0);
static_assert(offsetof(nm::native_data::SceneActor, move_slot_1) == nm::field::SceneActor::move_slot_1);
static_assert(offsetof(nm::native_data::SceneActor, move_slot_2) == nm::field::SceneActor::move_slot_2);
static_assert(offsetof(nm::native_data::SceneActor, move_flags) == nm::field::SceneActor::move_flags);
static_assert(offsetof(nm::native_data::SceneActor, x) == nm::field::SceneActor::x);
static_assert(offsetof(nm::native_data::SceneActor, y) == nm::field::SceneActor::y);
static_assert(offsetof(nm::native_data::SceneActor, z) == nm::field::SceneActor::z);
static_assert(offsetof(nm::native_data::SceneActor, facing) == nm::field::SceneActor::facing);
static_assert(offsetof(nm::native_data::SceneActor, wanted_superstar) == nm::field::SceneActor::wanted_superstar);
static_assert(offsetof(nm::native_data::SceneActor, loaded_superstar) == nm::field::SceneActor::loaded_superstar);
static_assert(offsetof(nm::native_data::SceneActor, mode_value_268) == nm::field::SceneActor::mode_value_268);
static_assert(offsetof(nm::native_data::SceneActor, item_flags) == nm::field::SceneActor::item_flags);
static_assert(offsetof(nm::native_data::SceneActor, costume) == nm::field::SceneActor::costume);
static_assert(offsetof(nm::native_data::SceneActor, mode_value_26e) == nm::field::SceneActor::mode_value_26e);
static_assert(offsetof(nm::native_data::SceneActor, built_looks) == nm::field::SceneActor::built_looks);
static_assert(offsetof(nm::native_data::SceneActor, built_weapon) == nm::field::SceneActor::built_weapon);
static_assert(offsetof(nm::native_data::SceneActor, built_photo) == nm::field::SceneActor::built_photo);
static_assert(offsetof(nm::native_data::SceneActor, wanted_looks) == nm::field::SceneActor::wanted_looks);
static_assert(offsetof(nm::native_data::SceneActor, wanted_ring_attire) == nm::field::SceneActor::wanted_ring_attire);
static_assert(offsetof(nm::native_data::SceneActor, wanted_ring_attire_colour_1) == nm::field::SceneActor::wanted_ring_attire_colour_1);
static_assert(offsetof(nm::native_data::SceneActor, wanted_ring_attire_colour_2) == nm::field::SceneActor::wanted_ring_attire_colour_2);
static_assert(offsetof(nm::native_data::SceneActor, wanted_upper_body) == nm::field::SceneActor::wanted_upper_body);
static_assert(offsetof(nm::native_data::SceneActor, wanted_entrance_attire) == nm::field::SceneActor::wanted_entrance_attire);
static_assert(offsetof(nm::native_data::SceneActor, wanted_left_elbow) == nm::field::SceneActor::wanted_left_elbow);
static_assert(offsetof(nm::native_data::SceneActor, wanted_left_elbow_colour) == nm::field::SceneActor::wanted_left_elbow_colour);
static_assert(offsetof(nm::native_data::SceneActor, wanted_left_elbow_2) == nm::field::SceneActor::wanted_left_elbow_2);
static_assert(offsetof(nm::native_data::SceneActor, wanted_right_elbow) == nm::field::SceneActor::wanted_right_elbow);
static_assert(offsetof(nm::native_data::SceneActor, wanted_right_elbow_colour) == nm::field::SceneActor::wanted_right_elbow_colour);
static_assert(offsetof(nm::native_data::SceneActor, wanted_right_elbow_2) == nm::field::SceneActor::wanted_right_elbow_2);
static_assert(offsetof(nm::native_data::SceneActor, wanted_left_knee) == nm::field::SceneActor::wanted_left_knee);
static_assert(offsetof(nm::native_data::SceneActor, wanted_left_knee_colour) == nm::field::SceneActor::wanted_left_knee_colour);
static_assert(offsetof(nm::native_data::SceneActor, wanted_left_knee_2) == nm::field::SceneActor::wanted_left_knee_2);
static_assert(offsetof(nm::native_data::SceneActor, wanted_right_knee) == nm::field::SceneActor::wanted_right_knee);
static_assert(offsetof(nm::native_data::SceneActor, wanted_right_knee_colour) == nm::field::SceneActor::wanted_right_knee_colour);
static_assert(offsetof(nm::native_data::SceneActor, wanted_right_knee_2) == nm::field::SceneActor::wanted_right_knee_2);
static_assert(offsetof(nm::native_data::SceneActor, weapon) == nm::field::SceneActor::weapon);
static_assert(offsetof(nm::native_data::SceneActor, wanted_looks_3a) == nm::field::SceneActor::wanted_looks_3a);
static_assert(offsetof(nm::native_data::SceneActor, wanted_looks_3b) == nm::field::SceneActor::wanted_looks_3b);
static_assert(offsetof(nm::native_data::SceneActor, wanted_photo) == nm::field::SceneActor::wanted_photo);
static_assert(offsetof(nm::native_data::SceneActor, built_size) == nm::field::SceneActor::built_size);
static_assert(offsetof(nm::native_data::SceneActor, wanted_size) == nm::field::SceneActor::wanted_size);
static_assert(offsetof(nm::native_data::SceneActor, animation) == nm::field::SceneActor::animation);
static_assert(offsetof(nm::native_data::SceneActor, anim_file) == nm::field::SceneActor::anim_file);
static_assert(offsetof(nm::native_data::SceneActor, frame) == nm::field::SceneActor::frame);
static_assert(offsetof(nm::native_data::SceneActor, start_frame) == nm::field::SceneActor::start_frame);
static_assert(offsetof(nm::native_data::SceneActor, length) == nm::field::SceneActor::length);
static_assert(offsetof(nm::native_data::SceneActor, load_countdown) == nm::field::SceneActor::load_countdown);
static_assert(offsetof(nm::native_data::SceneActor, wanted_animation) == nm::field::SceneActor::wanted_animation);
static_assert(offsetof(nm::native_data::SceneActor, anim_change) == nm::field::SceneActor::anim_change);
static_assert(offsetof(nm::native_data::SceneActor, last_file) == nm::field::SceneActor::last_file);
static_assert(offsetof(nm::native_data::SceneActor, show_request) == nm::field::SceneActor::show_request);
static_assert(offsetof(nm::native_data::SceneActor, draw_flags) == nm::field::SceneActor::draw_flags);
static_assert(offsetof(nm::native_data::SceneActor, light_request) == nm::field::SceneActor::light_request);
static_assert(offsetof(nm::native_data::SceneActor, light_310) == nm::field::SceneActor::light_310);
static_assert(offsetof(nm::native_data::SceneActor, light_311) == nm::field::SceneActor::light_311);
static_assert(offsetof(nm::native_data::SceneActor, light_dir_x) == nm::field::SceneActor::light_direction);

// ScenePlace (4 fields)
static_assert(offsetof(nm::native_data::ScenePlace, x) == nm::field::ScenePlace::x);
static_assert(offsetof(nm::native_data::ScenePlace, y) == nm::field::ScenePlace::y);
static_assert(offsetof(nm::native_data::ScenePlace, z) == nm::field::ScenePlace::z);
static_assert(offsetof(nm::native_data::ScenePlace, facing) == nm::field::ScenePlace::facing);

// Bone (13 fields)
static_assert(offsetof(nm::native_data::Bone, parent) == nm::field::Bone::parent);
static_assert(offsetof(nm::native_data::Bone, child) == nm::field::Bone::child);
static_assert(offsetof(nm::native_data::Bone, next) == nm::field::Bone::next);
static_assert(offsetof(nm::native_data::Bone, vertices) == nm::field::Bone::vertices);
static_assert(offsetof(nm::native_data::Bone, display_list) == nm::field::Bone::display_list);
static_assert(offsetof(nm::native_data::Bone, draw_object) == nm::field::Bone::draw_object);
static_assert(offsetof(nm::native_data::Bone, hidden) == nm::field::Bone::hidden);
static_assert(offsetof(nm::native_data::Bone, own_display_list) == nm::field::Bone::own_display_list);
static_assert(offsetof(nm::native_data::Bone, part_flag_6) == nm::field::Bone::part_flag_6);
static_assert(offsetof(nm::native_data::Bone, vertex_count) == nm::field::Bone::vertex_count);
static_assert(offsetof(nm::native_data::Bone, x) == nm::field::Bone::x);
static_assert(offsetof(nm::native_data::Bone, y) == nm::field::Bone::y);
static_assert(offsetof(nm::native_data::Bone, z) == nm::field::Bone::z);

// DrawObject (15 fields)
static_assert(offsetof(nm::native_data::DrawObject, flags) == nm::field::DrawObject::flags);
static_assert(offsetof(nm::native_data::DrawObject, word_4) == nm::field::DrawObject::word_4);
static_assert(offsetof(nm::native_data::DrawObject, next_u) == nm::field::DrawObject::next_u);
static_assert(offsetof(nm::native_data::DrawObject, centre_x) == nm::field::DrawObject::centre_x);
static_assert(offsetof(nm::native_data::DrawObject, centre_y) == nm::field::DrawObject::centre_y);
static_assert(offsetof(nm::native_data::DrawObject, centre_z) == nm::field::DrawObject::centre_z);
static_assert(offsetof(nm::native_data::DrawObject, byte_1a) == nm::field::DrawObject::byte_1a);
static_assert(offsetof(nm::native_data::DrawObject, float_20) == nm::field::DrawObject::float_20);
static_assert(offsetof(nm::native_data::DrawObject, depth_bias) == nm::field::DrawObject::depth_bias);
static_assert(offsetof(nm::native_data::DrawObject, depth) == nm::field::DrawObject::depth);
static_assert(offsetof(nm::native_data::DrawObject, point_count) == nm::field::DrawObject::point_count);
static_assert(offsetof(nm::native_data::DrawObject, first_point) == nm::field::DrawObject::first_point);
static_assert(offsetof(nm::native_data::DrawObject, mesh) == nm::field::DrawObject::mesh);
static_assert(offsetof(nm::native_data::DrawObject, pool) == nm::field::DrawObject::pool);
static_assert(offsetof(nm::native_data::DrawObject, word_120_u) == nm::field::DrawObject::word_120_u);

// ModelPart (19 fields)
static_assert(offsetof(nm::native_data::ModelPart, loaded) == nm::field::ModelPart::loaded);
static_assert(offsetof(nm::native_data::ModelPart, triangle_count) == nm::field::ModelPart::triangle_count);
static_assert(offsetof(nm::native_data::ModelPart, point_count) == nm::field::ModelPart::point_count);
static_assert(offsetof(nm::native_data::ModelPart, first_point) == nm::field::ModelPart::first_point);
static_assert(offsetof(nm::native_data::ModelPart, first_group_size) == nm::field::ModelPart::first_group_size);
static_assert(offsetof(nm::native_data::ModelPart, second_group_size) == nm::field::ModelPart::second_group_size);
static_assert(offsetof(nm::native_data::ModelPart, flag_6) == nm::field::ModelPart::flag_6);
static_assert(offsetof(nm::native_data::ModelPart, texture_width) == nm::field::ModelPart::texture_width);
static_assert(offsetof(nm::native_data::ModelPart, texture_height) == nm::field::ModelPart::texture_height);
static_assert(offsetof(nm::native_data::ModelPart, picture_size) == nm::field::ModelPart::picture_size);
static_assert(offsetof(nm::native_data::ModelPart, block) == nm::field::ModelPart::block);
static_assert(offsetof(nm::native_data::ModelPart, points) == nm::field::ModelPart::points);
static_assert(offsetof(nm::native_data::ModelPart, commands) == nm::field::ModelPart::commands);
static_assert(offsetof(nm::native_data::ModelPart, triangle_commands) == nm::field::ModelPart::triangle_commands);
static_assert(offsetof(nm::native_data::ModelPart, picture) == nm::field::ModelPart::picture);
static_assert(offsetof(nm::native_data::ModelPart, palette) == nm::field::ModelPart::palette);
static_assert(offsetof(nm::native_data::ModelPart, group_a) == nm::field::ModelPart::group_a);
static_assert(offsetof(nm::native_data::ModelPart, group_b) == nm::field::ModelPart::group_b);
static_assert(offsetof(nm::native_data::ModelPart, pool) == nm::field::ModelPart::pool);

// MeshPool (6 fields)
static_assert(offsetof(nm::native_data::MeshPool, points) == nm::field::MeshPool::points);
static_assert(offsetof(nm::native_data::MeshPool, point_room) == nm::field::MeshPool::point_room);
static_assert(offsetof(nm::native_data::MeshPool, points_used) == nm::field::MeshPool::points_used);
static_assert(offsetof(nm::native_data::MeshPool, commands) == nm::field::MeshPool::commands);
static_assert(offsetof(nm::native_data::MeshPool, command_room) == nm::field::MeshPool::command_room);
static_assert(offsetof(nm::native_data::MeshPool, commands_used) == nm::field::MeshPool::commands_used);

// Vertex (10 fields)
static_assert(offsetof(nm::native_data::Vertex, x) == nm::field::Vertex::x);
static_assert(offsetof(nm::native_data::Vertex, y) == nm::field::Vertex::y);
static_assert(offsetof(nm::native_data::Vertex, z) == nm::field::Vertex::z);
static_assert(offsetof(nm::native_data::Vertex, flag) == nm::field::Vertex::flag);
static_assert(offsetof(nm::native_data::Vertex, s) == nm::field::Vertex::s);
static_assert(offsetof(nm::native_data::Vertex, t) == nm::field::Vertex::t);
static_assert(offsetof(nm::native_data::Vertex, r) == nm::field::Vertex::r);
static_assert(offsetof(nm::native_data::Vertex, g) == nm::field::Vertex::g);
static_assert(offsetof(nm::native_data::Vertex, b) == nm::field::Vertex::b);
static_assert(offsetof(nm::native_data::Vertex, a) == nm::field::Vertex::a);

// Gfx (2 fields)
static_assert(offsetof(nm::native_data::Gfx, w0) == nm::field::Gfx::w0);
static_assert(offsetof(nm::native_data::Gfx, w1) == nm::field::Gfx::w1);

// GfxCursor (1 fields)
static_assert(offsetof(nm::native_data::GfxCursor, next) == nm::field::GfxCursor::next);

// MtxF (16 fields)
static_assert(offsetof(nm::native_data::MtxF, m00) == nm::field::MtxF::m00);
static_assert(offsetof(nm::native_data::MtxF, m01) == nm::field::MtxF::m01);
static_assert(offsetof(nm::native_data::MtxF, m02) == nm::field::MtxF::m02);
static_assert(offsetof(nm::native_data::MtxF, m03) == nm::field::MtxF::m03);
static_assert(offsetof(nm::native_data::MtxF, m10) == nm::field::MtxF::m10);
static_assert(offsetof(nm::native_data::MtxF, m11) == nm::field::MtxF::m11);
static_assert(offsetof(nm::native_data::MtxF, m12) == nm::field::MtxF::m12);
static_assert(offsetof(nm::native_data::MtxF, m13) == nm::field::MtxF::m13);
static_assert(offsetof(nm::native_data::MtxF, m20) == nm::field::MtxF::m20);
static_assert(offsetof(nm::native_data::MtxF, m21) == nm::field::MtxF::m21);
static_assert(offsetof(nm::native_data::MtxF, m22) == nm::field::MtxF::m22);
static_assert(offsetof(nm::native_data::MtxF, m23) == nm::field::MtxF::m23);
static_assert(offsetof(nm::native_data::MtxF, m30) == nm::field::MtxF::m30);
static_assert(offsetof(nm::native_data::MtxF, m31) == nm::field::MtxF::m31);
static_assert(offsetof(nm::native_data::MtxF, m32) == nm::field::MtxF::m32);
static_assert(offsetof(nm::native_data::MtxF, m33) == nm::field::MtxF::m33);

// Vec3f (3 fields)
static_assert(offsetof(nm::native_data::Vec3f, x) == nm::field::Vec3f::x);
static_assert(offsetof(nm::native_data::Vec3f, y) == nm::field::Vec3f::y);
static_assert(offsetof(nm::native_data::Vec3f, z) == nm::field::Vec3f::z);

// Vec3s (7 fields)
static_assert(offsetof(nm::native_data::Vec3s, x) == nm::field::Vec3s::x);
static_assert(offsetof(nm::native_data::Vec3s, y) == nm::field::Vec3s::y);
static_assert(offsetof(nm::native_data::Vec3s, z) == nm::field::Vec3s::z);
static_assert(offsetof(nm::native_data::Vec3s, s3) == nm::field::Vec3s::s3);
static_assert(offsetof(nm::native_data::Vec3s, s4) == nm::field::Vec3s::s4);
static_assert(offsetof(nm::native_data::Vec3s, wc) == nm::field::Vec3s::wc);
static_assert(offsetof(nm::native_data::Vec3s, w10) == nm::field::Vec3s::w10);

// Vec3i (4 fields)
static_assert(offsetof(nm::native_data::Vec3i, x) == nm::field::Vec3i::x);
static_assert(offsetof(nm::native_data::Vec3i, y) == nm::field::Vec3i::y);
static_assert(offsetof(nm::native_data::Vec3i, z) == nm::field::Vec3i::z);
static_assert(offsetof(nm::native_data::Vec3i, w_u) == nm::field::Vec3i::w_u);

// Colour (4 fields)
static_assert(offsetof(nm::native_data::Colour, alpha) == nm::field::Colour::alpha);
static_assert(offsetof(nm::native_data::Colour, red) == nm::field::Colour::red);
static_assert(offsetof(nm::native_data::Colour, green) == nm::field::Colour::green);
static_assert(offsetof(nm::native_data::Colour, blue) == nm::field::Colour::blue);

// =============================================================================
// Cell<T, Mode> and ShadowRegistry compile-time contract checks (Step A1)
// =============================================================================

namespace {

template <class R>
struct RefValueType;

template <class T>
struct RefValueType<Ref<T>> {
    using type = T;
};

template <class T, nm::CellMode M>
struct RefValueType<nm::Cell<T, M>> {
    using type = T;
};

template <class T, bool Mirror>
struct RefValueType<nm::HybridMirrorCell<T, Mirror>> {
    using type = T;
};

template <class R>
using RefValue_t = typename RefValueType<R>::type;

template <class C>
concept HasBasicCellOps = requires(const C c, typename C::value_type v, const Ref<typename C::value_type> r) {
    { static_cast<typename C::value_type>(c) } -> std::same_as<typename C::value_type>;
    { c = v } -> std::same_as<const C&>;
    { c = c } -> std::same_as<const C&>;
    { c = r } -> std::same_as<const C&>;
};

template <class C>
concept HasArithmeticCellOps = requires(const C c, typename C::value_type v) {
    { c += v } -> std::same_as<const C&>;
    { c -= v } -> std::same_as<const C&>;
    { c *= v } -> std::same_as<const C&>;
    { c /= v } -> std::same_as<const C&>;
    { ++c } -> std::same_as<typename C::value_type>;
    { --c } -> std::same_as<typename C::value_type>;
    { c++ } -> std::same_as<typename C::value_type>;
    { c-- } -> std::same_as<typename C::value_type>;
};

template <class C>
concept HasIntegralCellOps = requires(const C c, typename C::value_type v, P<void> p, Ref<P<void>> rp) {
    { c %= v } -> std::same_as<const C&>;
    { c |= v } -> std::same_as<const C&>;
    { c &= v } -> std::same_as<const C&>;
    { c ^= v } -> std::same_as<const C&>;
    { c <<= 1 } -> std::same_as<const C&>;
    { c >>= 1 } -> std::same_as<const C&>;
    { c = p } -> std::same_as<const C&>;
    { c = rp } -> std::same_as<const C&>;
};

template <class C>
concept HasGuestAddressOf = requires(const C c) {
    { &c } -> std::same_as<P<typename C::value_type>>;
};

template <class C>
concept HasAnyAddressOf = requires(const C c) { &c; };

template <class C>
concept HasMirrorSyncOps = requires(const C c) {
    { c.pull_from_rdram() } -> std::same_as<void>;
    { c.push_to_rdram() } -> std::same_as<void>;
    { c.matches_rdram() } -> std::same_as<bool>;
};

template <class C>
concept HasPointerCellOps = requires(const C c, s32 n) {
    { c + n } -> std::same_as<typename C::value_type>;
    { c - n } -> std::same_as<typename C::value_type>;
    { c += n } -> std::same_as<const C&>;
    { c -= n } -> std::same_as<const C&>;
    { static_cast<bool>(c) } -> std::same_as<bool>;
    { static_cast<u32>(c) } -> std::same_as<u32>;
};

template <class C>
concept HasDerefPointerCellOps = requires(const C c) {
    *c;
    c[0];
};

template <class T>
consteval bool check_integral_cell_modes() {
    using LegacyC = nm::Cell<T, nm::CellMode::Legacy>;
    using MirrorC = nm::Cell<T, nm::CellMode::Mirror>;
    using NativeC = nm::Cell<T, nm::CellMode::Native>;

    static_assert(sizeof(LegacyC) == sizeof(Ref<T>));
    static_assert(sizeof(NativeC) == sizeof(T*));

    static_assert(std::convertible_to<LegacyC, T>);
    static_assert(std::convertible_to<MirrorC, T>);
    static_assert(std::convertible_to<NativeC, T>);

    static_assert(HasBasicCellOps<LegacyC> && HasBasicCellOps<MirrorC> && HasBasicCellOps<NativeC>);
    static_assert(HasArithmeticCellOps<LegacyC> && HasArithmeticCellOps<MirrorC> && HasArithmeticCellOps<NativeC>);
    static_assert(HasIntegralCellOps<LegacyC> && HasIntegralCellOps<MirrorC> && HasIntegralCellOps<NativeC>);

    static_assert(HasGuestAddressOf<LegacyC>);
    static_assert(HasGuestAddressOf<MirrorC>);
    static_assert(!HasGuestAddressOf<NativeC>);
    static_assert(!HasAnyAddressOf<NativeC>);

    static_assert(!HasMirrorSyncOps<LegacyC>);
    static_assert(HasMirrorSyncOps<MirrorC>);
    static_assert(!HasMirrorSyncOps<NativeC>);

    static_assert(requires(const LegacyC l, const MirrorC m, const NativeC n) {
        l = m;
        l = n;
        m = l;
        m = n;
        n = l;
        n = m;
    });
    return true;
}

template <class T>
consteval bool check_float_cell_modes() {
    using LegacyC = nm::Cell<T, nm::CellMode::Legacy>;
    using MirrorC = nm::Cell<T, nm::CellMode::Mirror>;
    using NativeC = nm::Cell<T, nm::CellMode::Native>;

    static_assert(sizeof(LegacyC) == sizeof(Ref<T>));
    static_assert(sizeof(NativeC) == sizeof(T*));

    static_assert(std::convertible_to<LegacyC, T>);
    static_assert(std::convertible_to<MirrorC, T>);
    static_assert(std::convertible_to<NativeC, T>);

    static_assert(HasBasicCellOps<LegacyC> && HasBasicCellOps<MirrorC> && HasBasicCellOps<NativeC>);
    static_assert(HasArithmeticCellOps<LegacyC> && HasArithmeticCellOps<MirrorC> && HasArithmeticCellOps<NativeC>);
    static_assert(!HasIntegralCellOps<LegacyC> && !HasIntegralCellOps<MirrorC> && !HasIntegralCellOps<NativeC>);

    static_assert(HasGuestAddressOf<LegacyC>);
    static_assert(HasGuestAddressOf<MirrorC>);
    static_assert(!HasAnyAddressOf<NativeC>);

    static_assert(!HasMirrorSyncOps<LegacyC>);
    static_assert(HasMirrorSyncOps<MirrorC>);
    static_assert(!HasMirrorSyncOps<NativeC>);
    return true;
}

template <class U>
consteval bool check_pointer_cell_modes() {
    using Ptr = P<U>;
    using LegacyC = nm::Cell<Ptr, nm::CellMode::Legacy>;
    using MirrorC = nm::Cell<Ptr, nm::CellMode::Mirror>;
    using NativeC = nm::Cell<Ptr, nm::CellMode::Native>;

    static_assert(sizeof(LegacyC) == sizeof(Ref<Ptr>));
    static_assert(std::convertible_to<LegacyC, Ptr>);
    static_assert(std::convertible_to<MirrorC, Ptr>);
    static_assert(std::convertible_to<NativeC, Ptr>);

    static_assert(HasBasicCellOps<LegacyC> && HasBasicCellOps<MirrorC> && HasBasicCellOps<NativeC>);
    static_assert(HasPointerCellOps<LegacyC> && HasPointerCellOps<MirrorC> && HasPointerCellOps<NativeC>);
    if constexpr (!std::is_void_v<U>) {
        static_assert(HasDerefPointerCellOps<LegacyC> && HasDerefPointerCellOps<MirrorC> &&
                      HasDerefPointerCellOps<NativeC>);
    } else {
        static_assert(!HasDerefPointerCellOps<LegacyC> && !HasDerefPointerCellOps<MirrorC> &&
                      !HasDerefPointerCellOps<NativeC>);
    }
    static_assert(HasGuestAddressOf<LegacyC> && HasGuestAddressOf<MirrorC> && !HasAnyAddressOf<NativeC>);
    static_assert(HasMirrorSyncOps<MirrorC> && !HasMirrorSyncOps<LegacyC> && !HasMirrorSyncOps<NativeC>);
    return true;
}

}  // namespace

static_assert(check_integral_cell_modes<s8>());
static_assert(check_integral_cell_modes<u8>());
static_assert(check_integral_cell_modes<s16>());
static_assert(check_integral_cell_modes<u16>());
static_assert(check_integral_cell_modes<s32>());
static_assert(check_integral_cell_modes<u32>());
static_assert(check_integral_cell_modes<s64>());
static_assert(check_integral_cell_modes<u64>());
static_assert(check_float_cell_modes<f32>());
static_assert(check_float_cell_modes<f64>());
static_assert(check_pointer_cell_modes<s32>());
static_assert(check_pointer_cell_modes<void>());

// ShadowRegistry API checks
static_assert(requires(s32* storage, void (*cb)(const char*, u32)) {
    { nm::shadow::register_mirror("test", storage, nm::addr::front_end_mode) } -> std::same_as<bool>;
    { nm::shadow::pull_all() } -> std::same_as<void>;
    { nm::shadow::verify_all(cb) } -> std::same_as<std::size_t>;
    { nm::shadow::verify_all() } -> std::same_as<std::size_t>;
});

// =============================================================================
// Tier 1 native state field-type cross-checks against nm_globals.h
// =============================================================================

static_assert(std::is_same_v<decltype(nm::state::tier1()), nm::state::Tier1State&>);

// SixManState
static_assert(std::is_same_v<decltype(nm::state::SixManState::six_current_count), RefValue_t<decltype(nm::six_current_count())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::six_match_count), RefValue_t<decltype(nm::six_match_count())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_last_match_count), RefValue_t<decltype(nm::rw_last_match_count())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_seq_lock), RefValue_t<decltype(nm::rw_seq_lock())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_cam_play), RefValue_t<decltype(nm::rw_cam_play())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_cam_view), RefValue_t<decltype(nm::rw_cam_view())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_rp_worthy), RefValue_t<decltype(nm::rw_rp_worthy())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_wide_winner_bits), RefValue_t<decltype(nm::rw_wide_winner_bits())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_clock_y), RefValue_t<decltype(nm::rw_clock_y())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_rumble_count_y), RefValue_t<decltype(nm::rw_rumble_count_y())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_results_columns_remapped), RefValue_t<decltype(nm::rw_results_columns_remapped())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_results_columns), RefValue_t<decltype(nm::rw_results_columns())>>);
static_assert(std::is_same_v<decltype(nm::state::SixManState::rw_column_cpu_ran_too), RefValue_t<decltype(nm::rw_column_cpu_ran_too())>>);

// MenuState
static_assert(std::is_same_v<decltype(nm::state::MenuState::front_end_mode), RefValue_t<decltype(nm::front_end_mode())>>);
static_assert(std::is_same_v<decltype(nm::state::MenuState::menu_screen), RefValue_t<decltype(nm::menu_screen())>>);
static_assert(std::is_same_v<decltype(nm::state::MenuState::return_screen), RefValue_t<decltype(nm::return_screen())>>);
static_assert(std::is_same_v<decltype(nm::state::MenuState::return_screen_cursor), RefValue_t<decltype(nm::return_screen_cursor())>>);
static_assert(nm::addr::attract_counter == 0x800457AAu && std::is_same_v<decltype(nm::state::MenuState::attract_counter), u8>);
static_assert(std::is_same_v<decltype(nm::state::MenuState::front_end_started), RefValue_t<decltype(nm::front_end_started())>>);
static_assert(std::is_same_v<decltype(nm::state::MenuState::entrant_list_count), RefValue_t<decltype(nm::entrant_list_count())>>);
static_assert(std::is_same_v<decltype(nm::state::MenuState::current_player), RefValue_t<decltype(nm::current_player())>>);
static_assert(std::is_same_v<decltype(nm::state::MenuState::menu_context), RefValue_t<decltype(nm::menu_context())>>);
// match_type_cursor is the cursor of menu screen record 7 (Exhibition): it is bound to that record,
// not to a MenuState scalar, and is checked with the other record-bound globals at the end of this file.
static_assert(std::is_same_v<decltype(nm::match_type_cursor()), nm::HybridNativeCell<s16>>);
static_assert(std::is_same_v<decltype(nm::state::MenuState::front_end_sequence), RefValue_t<decltype(nm::front_end_sequence())>>);
static_assert(nm::addr::menu_overlay_active_slot == 0x80147F28u && std::is_same_v<decltype(nm::state::MenuState::menu_overlay_active_slot), s32>);

// MatchSetupState
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::match_flags), RefValue_t<decltype(nm::match_flags())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::match_type), RefValue_t<decltype(nm::match_type())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::match_rules), RefValue_t<decltype(nm::match_rules())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::venue), RefValue_t<decltype(nm::venue())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::match_venue), RefValue_t<decltype(nm::match_venue())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::picks_wanted), RefValue_t<decltype(nm::picks_wanted())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::mode_number), RefValue_t<decltype(nm::mode_number())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::time_limit), RefValue_t<decltype(nm::time_limit())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::count_out_kind), RefValue_t<decltype(nm::count_out_kind())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::locked_weapon_bits), RefValue_t<decltype(nm::locked_weapon_bits())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::venue_mode), RefValue_t<decltype(nm::venue_mode())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::picks_placed), RefValue_t<decltype(nm::picks_placed())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchSetupState::tag_out_of_place_limit_choice), RefValue_t<decltype(nm::tag_out_of_place_limit_choice())>>);

// MatchProgressState
static_assert(nm::addr::match_phase_counter == 0x801591FCu &&
              std::is_same_v<decltype(nm::state::MatchProgressState::match_phase_counter),
                             std::underlying_type_t<nm::consts::MatchPhase>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::match_area), RefValue_t<decltype(nm::match_area())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::match_result_bits), RefValue_t<decltype(nm::match_result_bits())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::match_lock_bits), RefValue_t<decltype(nm::match_lock_bits())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::match_start_flags), RefValue_t<decltype(nm::match_start_flags())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::match_fade_flags), RefValue_t<decltype(nm::match_fade_flags())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::match_event_bits), RefValue_t<decltype(nm::match_event_bits())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::match_frames), RefValue_t<decltype(nm::match_frames())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::scene_word), RefValue_t<decltype(nm::scene_word())>>);
static_assert(nm::addr::match_winner_override == 0x801591E8u && std::is_same_v<decltype(nm::state::MatchProgressState::match_winner_override), s32>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::winner_slot), RefValue_t<decltype(nm::winner_slot())>>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::arena_area), RefValue_t<decltype(nm::arena_area())>>);
static_assert(nm::addr::audio_active_mask == 0x8009FDE0u && std::is_same_v<decltype(nm::state::MatchProgressState::audio_active_mask), u16>);
static_assert(std::is_same_v<decltype(nm::state::MatchProgressState::arena_shake_offset), RefValue_t<decltype(nm::arena_shake_offset())>>);

// CameraModeState
static_assert(std::is_same_v<decltype(nm::state::CameraModeState::camera_mode), RefValue_t<decltype(nm::camera_mode())>>);
static_assert(std::is_same_v<decltype(nm::state::CameraModeState::pause_camera_mode), RefValue_t<decltype(nm::pause_camera_mode())>>);
static_assert(std::is_same_v<decltype(nm::state::CameraModeState::camera_mode_option), RefValue_t<decltype(nm::camera_mode_option())>>);
static_assert(std::is_same_v<decltype(nm::state::CameraModeState::camera_area), RefValue_t<decltype(nm::camera_area())>>);
static_assert(std::is_same_v<decltype(nm::state::CameraModeState::camera_shot), RefValue_t<decltype(nm::camera_shot())>>);

// ReplayBookkeepingState
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_slot_a), RefValue_t<decltype(nm::replay_slot_a())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_slot_b), RefValue_t<decltype(nm::replay_slot_b())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_frame), RefValue_t<decltype(nm::replay_frame())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_length), RefValue_t<decltype(nm::replay_length())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::finish_replay_frames_back), RefValue_t<decltype(nm::finish_replay_frames_back())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_ring_position), RefValue_t<decltype(nm::replay_ring_position())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_start_position), RefValue_t<decltype(nm::replay_start_position())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_end_position), RefValue_t<decltype(nm::replay_end_position())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_camera_word), RefValue_t<decltype(nm::replay_camera_word())>>);
static_assert(std::is_same_v<decltype(nm::state::ReplayBookkeepingState::replay_kind), RefValue_t<decltype(nm::replay_kind())>>);

// =============================================================================
// Host-boundary bridge address & type cross-checks against nm_globals.h
// =============================================================================

static_assert(nm::host::addr::front_end_mode == nm::addr::front_end_mode);
static_assert(nm::host::addr::menu_screen == nm::addr::menu_screen);
static_assert(nm::host::addr::match_venue == nm::addr::match_venue);
static_assert(nm::host::addr::front_end_sequence == nm::addr::front_end_sequence);
static_assert(nm::host::addr::match_frames == nm::addr::match_frames);
static_assert(nm::host::addr::scene_word == nm::addr::scene_word);
static_assert(nm::host::addr::audio_active_mask == nm::addr::audio_active_mask);
static_assert(nm::host::addr::arena_shake_offset == nm::addr::arena_shake_offset);
static_assert(nm::host::addr::colour_tint_frame == nm::addr::colour_tint_frame);
static_assert(nm::host::addr::light_colour_red == nm::addr::light_colour_red);
static_assert(nm::host::addr::light_colour_green == nm::addr::light_colour_green);
static_assert(nm::host::addr::light_colour_blue == nm::addr::light_colour_blue);

static_assert(std::is_same_v<decltype(nm::host::front_end_mode()), RefValue_t<decltype(nm::front_end_mode())>>);
static_assert(std::is_same_v<decltype(nm::host::menu_screen()), RefValue_t<decltype(nm::menu_screen())>>);
static_assert(std::is_same_v<decltype(nm::host::match_venue()), RefValue_t<decltype(nm::match_venue())>>);
static_assert(std::is_same_v<decltype(nm::host::front_end_sequence()), RefValue_t<decltype(nm::front_end_sequence())>>);
static_assert(std::is_same_v<decltype(nm::host::match_frames()), RefValue_t<decltype(nm::match_frames())>>);
static_assert(std::is_same_v<decltype(nm::host::scene_word()), u32>);
static_assert(std::is_same_v<decltype(nm::host::audio_active_mask()), decltype(nm::state::MatchProgressState::audio_active_mask)>);
static_assert(std::is_same_v<decltype(nm::host::arena_shake_offset()), RefValue_t<decltype(nm::arena_shake_offset())>>);
static_assert(std::is_same_v<decltype(nm::host::colour_tint_frame(nullptr)), RefValue_t<decltype(nm::colour_tint_frame())>>);
static_assert(std::is_same_v<decltype(nm::host::light_colour_red(nullptr)), RefValue_t<decltype(nm::light_colour_red())>>);
static_assert(std::is_same_v<decltype(nm::host::light_colour_green(nullptr)), RefValue_t<decltype(nm::light_colour_green())>>);
static_assert(std::is_same_v<decltype(nm::host::light_colour_blue(nullptr)), RefValue_t<decltype(nm::light_colour_blue())>>);

// Host-boundary subsystem address cross-checks against nm_globals.h and nm_constants.h
static_assert(nm::host::mem_addr::rdram_base == nm::consts::Memory::kRdramBase);
static_assert(nm::host::mem_addr::rdram_min == nm::addr::rdram_min);
static_assert(nm::host::mem_addr::rdram_min == nm::consts::Memory::kRdramMin);
static_assert(nm::host::mem_addr::ovl_e_bss_end_slot == nm::addr::overlay_descriptor_3_word_4 + 0x10u);
static_assert(nm::host::mem_addr::stock_ovl_e_bss_end == nm::addr::player_hud_slots);
static_assert(nm::host::mem_addr::rdram_watch_end == nm::consts::Memory::kRdramWatchEnd);
static_assert(nm::host::mem_addr::content_top == nm::consts::Memory::kHeapSecondRegionBase);
static_assert(nm::host::mem_addr::readable_end == nm::consts::Memory::kReadableEnd);
static_assert(nm::host::mem_addr::content_base < nm::host::mem_addr::content_top);
static_assert(nm::host::mem_addr::mod_ram_base > nm::host::mem_addr::rdram_watch_end);

static_assert(nm::host::view_addr::camera_matrix == nm::addr::camera_matrix);
static_assert(nm::host::view_addr::tron_frame == nm::addr::tron_frame);
static_assert(nm::host::view_addr::tron_frame_b == nm::addr::tron_frame_b);
static_assert(nm::host::view_addr::tron_matrix_ring_start < nm::host::view_addr::tron_matrix_ring_end);
static_assert(nm::host::view_addr::tron_picture < nm::host::view_addr::tron_masked_picture);

static_assert(nm::host::scene_addr::draw_group_count == nm::addr::draw_group_count);
static_assert(nm::host::scene_addr::colour_tint_amounts == nm::addr::colour_tint_amounts);
static_assert(nm::host::scene_addr::colour_tint_signs == nm::addr::colour_tint_signs);

static_assert(nm::host::arena_addr::front_end_mode == nm::addr::front_end_mode);
static_assert(nm::host::arena_addr::menu_screen == nm::addr::menu_screen);
static_assert(nm::host::arena_addr::match_venue == nm::addr::match_venue);
static_assert(nm::host::arena_addr::front_end_sequence == nm::addr::front_end_sequence);
static_assert(nm::host::arena_addr::content_pack_base == nm::host::mem_addr::content_base);
static_assert(nm::host::arena_addr::content_pack_top == nm::consts::Memory::kHeapSecondRegionBase);

static_assert(nm::host::qa_addr::flight_log == nm::addr::flight);
static_assert(nm::host::qa_addr::flight_frame == nm::addr::flight + 0x04u);
static_assert(nm::host::qa_addr::flight_badmtx == nm::addr::flight_badmtx);
static_assert(nm::host::qa_addr::flight_badmtx_node == nm::addr::flight_badmtx + 0x04u);
static_assert(nm::host::qa_addr::pack_guard_start == nm::host::qa_addr::pack_guard_magic + 0x04u);
static_assert(nm::host::qa_addr::pack_guard_end == nm::host::qa_addr::pack_guard_magic + 0x08u);
static_assert(nm::host::qa_addr::qa_watch_magic == nm::addr::qa_watch_magic);
static_assert(nm::host::qa_addr::qa_watch_slots == nm::addr::qa_watch_slots);
static_assert(nm::host::qa_addr::pal_guard_part == nm::addr::qa_watch_slots + 0x1Cu);
static_assert(nm::host::qa_addr::pal_guard_palette == nm::addr::qa_watch_slots + 0x20u);
static_assert(nm::host::qa_addr::pal_guard_room == nm::addr::qa_watch_slots + 0x24u);
static_assert(nm::host::qa_addr::pal_guard_at_n == nm::addr::qa_watch_slots + 0x28u);
static_assert(nm::host::qa_addr::pal_guard_slot == nm::addr::qa_watch_slots + 0x34u);
static_assert(nm::host::qa_addr::qa_state == nm::addr::qa_state);
static_assert(nm::host::qa_addr::announce_diag_state == nm::addr::announce_diag_state);

// Phase B Wave 3 / Wave 5 Track 4: verify all 17 Tier 1 scalars run in Native mode (host bridge is unconditionally native).
static_assert(std::is_same_v<decltype(nm::front_end_mode()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::menu_screen()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::attract_counter()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::front_end_sequence()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::menu_overlay_active_slot()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::match_flags()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::match_type()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::match_rules()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::venue()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::match_venue()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::mode_number()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::time_limit()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::count_out_kind()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::match_phase_counter()), nm::Cell<u32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::scene_word()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::match_winner_override()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::audio_active_mask()), nm::Cell<u16, nm::CellMode::Native>>);

// Phase B Wave 4: verify 51 standalone overlay-BSS scalars run in Native mode.
static_assert(nm::addr::match_fading_in == 0x80151ED0u && std::is_same_v<decltype(nm::match_fading_in()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::match_fade_in_delay == 0x80151ED1u && std::is_same_v<decltype(nm::match_fade_in_delay()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::match_music_started == 0x80151ED2u && std::is_same_v<decltype(nm::match_music_started()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::match_song_fade_frames == 0x80151ED3u && std::is_same_v<decltype(nm::match_song_fade_frames()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::match_winner_song_delay == 0x80151ED4u && std::is_same_v<decltype(nm::match_winner_song_delay()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::match_quit == 0x80151ED5u && std::is_same_v<decltype(nm::match_quit()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::match_done == 0x80151ED6u && std::is_same_v<decltype(nm::match_done()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::match_base_song == 0x80151ED8u && std::is_same_v<decltype(nm::match_base_song()), nm::Cell<u16, nm::CellMode::Native>>);
static_assert(nm::addr::match_paused == 0x80151EDCu && std::is_same_v<decltype(nm::match_paused()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::match_pause_requester == 0x80151EDEu && std::is_same_v<decltype(nm::match_pause_requester()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::match_leave_frames == 0x80151EE2u && std::is_same_v<decltype(nm::match_leave_frames()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::area_change_fading == 0x80151EE6u && std::is_same_v<decltype(nm::area_change_fading()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::match_kept_entrant_song == 0x80151EE8u && std::is_same_v<decltype(nm::match_kept_entrant_song()), nm::Cell<u16, nm::CellMode::Native>>);
static_assert(nm::addr::rumble_entrant_song_frames == 0x80151EEAu && std::is_same_v<decltype(nm::rumble_entrant_song_frames()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::door_shove_fade_delay == 0x80151EECu && std::is_same_v<decltype(nm::door_shove_fade_delay()), nm::Cell<u16, nm::CellMode::Native>>);
static_assert(nm::addr::area_change_pending == 0x80151EF8u && std::is_same_v<decltype(nm::area_change_pending()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::effect_sound == 0x801525B6u && std::is_same_v<decltype(nm::effect_sound()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::effect_highest_flag7_group == 0x801525BAu && std::is_same_v<decltype(nm::effect_highest_flag7_group()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::hud_panel_frame_counter == 0x801532C4u && std::is_same_v<decltype(nm::hud_panel_frame_counter()), nm::Cell<u32, nm::CellMode::Native>>);
static_assert(nm::addr::rw_clock_shown_minute_tens == 0x801532C8u && std::is_same_v<decltype(nm::rw_clock_shown_minute_tens()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::rw_clock_shown_minute_units == 0x801532C9u && std::is_same_v<decltype(nm::rw_clock_shown_minute_units()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::rw_clock_shown_colon == 0x801532CAu && std::is_same_v<decltype(nm::rw_clock_shown_colon()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::rw_clock_shown_second_tens == 0x801532CBu && std::is_same_v<decltype(nm::rw_clock_shown_second_tens()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::rw_clock_shown_second_units == 0x801532CCu && std::is_same_v<decltype(nm::rw_clock_shown_second_units()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::referee_count == 0x80153A84u && std::is_same_v<decltype(nm::referee_count()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::rumble_countdown_shown == 0x80157F5Cu && std::is_same_v<decltype(nm::rumble_countdown_shown()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::hud_placed_players == 0x80158E98u && std::is_same_v<decltype(nm::hud_placed_players()), nm::Cell<u16, nm::CellMode::Native>>);
static_assert(nm::addr::two_man_camera_view_frames == 0x80158EA2u && std::is_same_v<decltype(nm::two_man_camera_view_frames()), nm::Cell<u16, nm::CellMode::Native>>);
static_assert(nm::addr::camera_pair_angle == 0x80158EA4u && std::is_same_v<decltype(nm::camera_pair_angle()), nm::Cell<f32, nm::CellMode::Native>>);
static_assert(nm::addr::camera_zoom == 0x80159020u && std::is_same_v<decltype(nm::camera_zoom()), nm::Cell<f32, nm::CellMode::Native>>);
static_assert(nm::addr::match_ended_from_pause == 0x8015920Cu && std::is_same_v<decltype(nm::match_ended_from_pause()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::match_random_state == 0x80159350u && std::is_same_v<decltype(nm::match_random_state()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::match_random_increment == 0x80159354u && std::is_same_v<decltype(nm::match_random_increment()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::hud_count_message_pending == 0x801594D4u && std::is_same_v<decltype(nm::hud_count_message_pending()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::match_winner_slot == 0x80162A84u && std::is_same_v<decltype(nm::match_winner_slot()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::scene_stage == 0x8015C8E0u && std::is_same_v<decltype(nm::scene_stage()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::intro_skippable == 0x8015C8E4u && std::is_same_v<decltype(nm::intro_skippable()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::victory_scene_looks == 0x8015C8ECu && std::is_same_v<decltype(nm::victory_scene_looks()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::intro_frame == 0x8015CCC8u && std::is_same_v<decltype(nm::intro_frame()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::intro_fade_level == 0x8015CCF0u && std::is_same_v<decltype(nm::intro_fade_level()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::scene_display_list_bank == 0x8015CD04u && std::is_same_v<decltype(nm::scene_display_list_bank()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::intro_start == 0x8015CD10u && std::is_same_v<decltype(nm::intro_start()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::video_alpha == 0x8015CD14u && std::is_same_v<decltype(nm::video_alpha()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::built_stage == 0x8015CD30u && std::is_same_v<decltype(nm::built_stage()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::menu_screen_after_camera_move == 0x80155620u && std::is_same_v<decltype(nm::menu_screen_after_camera_move()), nm::Cell<u16, nm::CellMode::Native>>);
static_assert(nm::addr::title_idle == 0x80158150u && std::is_same_v<decltype(nm::title_idle()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::screen_changed == 0x8015B7C8u && std::is_same_v<decltype(nm::screen_changed()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::match_winner == 0x8015B810u && std::is_same_v<decltype(nm::match_winner()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::keyboard_value == 0x8015B820u && std::is_same_v<decltype(nm::keyboard_value()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::measure_value == 0x8015B824u && std::is_same_v<decltype(nm::measure_value()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::addr::select_current_team_first_pick == 0x8015B9E4u && std::is_same_v<decltype(nm::select_current_team_first_pick()), nm::Cell<s32, nm::CellMode::Native>>);

// Phase C Step 1 & 6a: verify RopePush (100% Native) and MatchInfo (HybridMirror) record tables.
static_assert(nm::state::kRopePushBase == nm::addr::rope_push_kind);
static_assert(nm::state::kRopePushStride == sizeof(nm::native_data::RopePush));
static_assert(nm::state::kMatchInfoBase == nm::addr::unpacked_movesets);
static_assert(nm::state::kMatchInfoStride == sizeof(nm::native_data::MatchInfo));
static_assert(std::is_same_v<decltype(nm::view::RopePushView(0u).kind()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::view::RopePushView(0u).place_f()), nm::BitCastCell<f32, s32>>);
static_assert(std::is_same_v<decltype(nm::view::MatchInfoView(0u).ability_bits()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::MatchInfoView(0u).move_variant_table_s()), nm::HybridNativeBitCastCell<s8, u8>>);
static_assert(std::is_same_v<decltype(nm::view::AbilityProfileView(0u).flags()), nm::HybridNativeCell<s32>>);

// Phase C Steps 3 & 4: verify StepContext (0x40) and AiRecord (16 x 0xB0) HybridMirror tables.
static_assert(nm::state::kStepContextBase == nm::addr::step_slot);
static_assert(nm::state::kStepContextStride == sizeof(nm::native_data::StepContext));
static_assert(nm::state::kAiRecordBase == nm::addr::ai_records);
static_assert(nm::state::kAiRecordStride == sizeof(nm::native_data::AiRecord));
static_assert(std::is_same_v<decltype(nm::view::StepContextView(0u).his_record()), nm::HybridNativeGuestPtrCell>);
static_assert(std::is_same_v<decltype(nm::view::StepContextView(0u).buttons()), nm::HybridNativeBeLowHalfCell<u16, s32>>);
static_assert(std::is_same_v<decltype(nm::step_his_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(std::is_same_v<decltype(nm::view::AiRecordView(0u).plan()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::AiRecordView(0u).flag_43()), nm::HybridNativeBeLowByteCell<s16>>);
static_assert(std::is_same_v<decltype(nm::view::AiRecordView(0u).word_c()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(std::is_same_v<decltype(nm::view::AiRecordView(0u).stick_x()), nm::HybridNativeBitCastCell<s8, u8>>);
static_assert(std::is_same_v<decltype(nm::view::AiRecordView(0u).idle_timer_58()), nm::HybridNativeArrayBitCastCell<s32, 4>>);
static_assert(std::is_same_v<decltype(nm::view::WrestlerView(0u).state()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::WrestlerView(0u).phase()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::WrestlerView(0u).area_bits()), nm::HybridNativeCell<u16>>);
static_assert(std::is_same_v<decltype(nm::view::WrestlerView(0u).body_part_health()), nm::HybridNativeCell<f32>>);
static_assert(std::is_same_v<decltype(nm::view::WrestlerView(0u).move_record()), nm::HybridNativeGuestPtrCell>);
static_assert(std::is_same_v<decltype(nm::view::WrestlerView(0u).anim_record_w()), nm::HybridNativeBeByteAnd3BytesCell>);
static_assert(std::is_same_v<decltype(nm::view::MenuScreenView(0u).rows()), nm::HybridNativeGuestPtrCell>);
// ScreenRecordView is a second view of a MenuScreen record: each accessor must sit on the MenuScreen
// member at the same offset (+0x4 cursor, +0xA moving, +0x14 rows).
static_assert(nm::field::ScreenRecord::field_4 == nm::field::MenuScreen::cursor);
static_assert(nm::field::ScreenRecord::field_4_u == nm::field::MenuScreen::cursor);
static_assert(nm::field::ScreenRecord::cursor == nm::field::MenuScreen::moving);
static_assert(nm::field::ScreenRecord::cursor_s == nm::field::MenuScreen::moving);
static_assert(nm::field::ScreenRecord::rows == nm::field::MenuScreen::rows);
static_assert(std::is_same_v<decltype(nm::view::ScreenRecordView(0u).field_4()), nm::HybridNativeCell<s16>>);
static_assert(std::is_same_v<decltype(nm::view::ScreenRecordView(0u).cursor()), nm::HybridNativeCell<u16>>);
static_assert(std::is_same_v<decltype(nm::view::ScreenRecordView(0u).cursor_s()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(std::is_same_v<decltype(nm::view::MatchObjectView(0u).holder()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::MatchObjectView(0u).flags_w()), nm::HybridNativeBeHalfAndBytesCell>);
static_assert(std::is_same_v<decltype(nm::view::SceneActorView(0u).x()), nm::HybridNativeCell<f32>>);
static_assert(std::is_same_v<decltype(nm::view::SceneActorView(0u).draw_flags()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::MenuRowView(0u).flags()), nm::HybridNativeCell<u16>>);
static_assert(sizeof(nm::native_data::EditorPage) == 0x14);
static_assert(sizeof(nm::native_data::EditorState) == 0xCC8);
static_assert(std::is_same_v<decltype(nm::view::EditPadView(0u).stick_x()), nm::HybridNativeCell<f32>>);
static_assert(std::is_same_v<decltype(nm::view::EditorPageView(0u).cursor()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::EditorStateView(0u).page()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::EditorStateView(0u).stand_style()), nm::HybridNativeBeLowByteCell<u16>>);
static_assert(std::is_same_v<decltype(nm::view::EditorStateView(0u).money()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::EditorStateView(0u).move_param_0()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::EditorStateView(0u).ally_slot_468()), nm::HybridNativeCell<u8>>);
static_assert(std::is_same_v<decltype(nm::view::StepContextView(0u).slot()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::StepContextView(0u).his_record()), nm::HybridNativeGuestPtrCell>);
static_assert(std::is_same_v<decltype(nm::view::AiRecordView(0u).corner_distance_at(0)), nm::HybridNativeCell<f32>>);
static_assert(std::is_same_v<decltype(nm::view::PlacementView(0u).x()), nm::HybridNativeCell<f32>>);
static_assert(std::is_same_v<decltype(nm::view::SceneActorView(0u).light_dir_x()), nm::HybridNativeCell<s16>>);
static_assert(std::is_same_v<decltype(nm::view::Vec3iView(0u).x()), nm::HybridNativeBitCastCell<s32, f32>>);
static_assert(std::is_same_v<decltype(nm::view::MoveRecordView(0u).byte_11()), nm::HybridNativeCell<u8>>);
static_assert(std::is_same_v<decltype(nm::view::MoveRecordView(0u).reach()), nm::HybridNativeBeTwoBytesCell<s16, u8, u8>>);
static_assert(std::is_same_v<decltype(nm::costume_records()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::hud_message()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(std::is_same_v<decltype(nm::first_wrestler()), nm::Cell<s32, nm::CellMode::Native>>);
static_assert(nm::f64_2_pow_32_10() == 4294967296.0);
static_assert(std::is_same_v<decltype(nm::view::ControlHistoryView(0u).held()), nm::HybridNativeCell<u16>>);
static_assert(std::is_same_v<decltype(nm::view::ControlFrameInputView(0u).flag_8()), nm::HybridNativeCell<s8>>);
static_assert(std::is_same_v<decltype(nm::view::SlotClockView(0u).ticks()), nm::HybridNativeCell<u8>>);
static_assert(std::is_same_v<decltype(nm::view::SpriteCacheEntryView(0u).file()), nm::HybridNativeCell<s32>>);

// =============================================================================
// Record-bound globals in nm_globals.h: address and binding cross-checks
// =============================================================================
//
// A global whose address lies inside a native record table must read and write the record member at
// that address. A separate scalar at the same address is a second copy that the record views never
// see. Each line below pins one such global to (table base + slot * stride + member offset) and to the
// record-bound cell type its accessor returns, so a wrong slot, a wrong member offset or a return to a
// detached Cell / Ref accessor stops the build.

// Members that record-bound globals use and that had no offset check above.
static_assert(offsetof(nm::native_data::Wrestler, byte_f9) == 0xF9u);
static_assert(offsetof(nm::native_data::AiRecord, gap_012) == 0x12u);
static_assert(offsetof(nm::native_data::SpriteCacheEntry, file) == nm::field::SpriteCacheEntry::file);
static_assert(offsetof(nm::native_data::SpriteCacheEntry, picture) == nm::field::SpriteCacheEntry::picture);
static_assert(offsetof(nm::native_data::SpriteCacheEntry, keep) == nm::field::SpriteCacheEntry::keep);
static_assert(offsetof(nm::native_data::SpriteCacheEntry, flags) == nm::field::SpriteCacheEntry::flags);
static_assert(offsetof(nm::native_data::TitleHistoryEntry, holder) == nm::field::TitleHistoryRecord::holder);
static_assert(offsetof(nm::native_data::TitleHistoryEntry, days) == nm::field::TitleHistoryRecord::days);
static_assert(offsetof(nm::native_data::PresetRecord, title_slot) == 0x0u);
static_assert(offsetof(nm::native_data::PresetRecord, superstars) == 0x2u);
static_assert(offsetof(nm::native_data::PresetRecord, costumes) == 0xAu);
static_assert(offsetof(nm::native_data::PresetRecord, rules_bytes) == 0xFu);
static_assert(offsetof(nm::native_data::EditorPage, cursor) == nm::field::EditorPage::cursor);
static_assert(offsetof(nm::native_data::EditorPage, back_page) == nm::field::EditorPage::back_page);
static_assert(offsetof(nm::native_data::EditorPage, enter) == nm::field::EditorPage::enter);
static_assert(offsetof(nm::native_data::EditorPage, leave) == nm::field::EditorPage::leave);
static_assert(offsetof(nm::native_data::EditorPage, run) == nm::field::EditorPage::run);
static_assert(offsetof(nm::native_data::EditorState, page) == nm::field::EditorState::page);
static_assert(offsetof(nm::native_data::EditorState, page_number) == nm::field::EditorState::page_number);
static_assert(offsetof(nm::native_data::EditorState, pages) == nm::field::EditorState::pages);
static_assert(offsetof(nm::native_data::EditorState, music) == nm::field::EditorState::music);
static_assert(offsetof(nm::native_data::EditorState, actors) == nm::field::EditorState::actors);
static_assert(offsetof(nm::native_data::EditorState, next_screen_words) == nm::field::EditorState::next_screen_words);
static_assert(offsetof(nm::native_data::EditorState, actor_draw_flags_arr) == nm::field::EditorState::actor_draw_flags);
static_assert(offsetof(nm::native_data::EditorState, money) == nm::field::EditorState::money);
static_assert(offsetof(nm::native_data::EditorState, mall_discount) == nm::field::EditorState::mall_discount);

// Table bases named twice in nm_globals.h must agree.
static_assert(nm::addr::menu_records == nm::addr::menu_screen_cursor - nm::field::MenuScreen::cursor);
static_assert(nm::addr::control_histories == nm::addr::control_history_held - nm::field::ControlHistory::held);
static_assert(nm::addr::sprite_cache_entries == nm::addr::sprite_cache_keeps - nm::field::SpriteCacheEntry::keep);
static_assert(nm::addr::middle_rope_push_record == nm::state::kRopePushBase + 1u * nm::state::kRopePushStride);
static_assert(nm::addr::rope_push_rope_2 == nm::state::kRopePushBase + 2u * nm::state::kRopePushStride);
static_assert(nm::addr::rope_holder_slot == nm::state::kRopePushBase + 12u * nm::state::kRopePushStride);

// A title record is six 8-byte history entries followed by holder_u and state. TitleRecordView::save_byte_24
// names byte 4 of entry 4 and must share that entry's native byte.
static_assert(nm::field::TitleRecord::holder_u == 6 * 8);
static_assert(nm::field::TitleRecord::save_byte_24 == 4 * 8 + nm::field::TitleRecord::holder_costume);
static_assert(nm::field::TitleRecord::save_byte_24_s == nm::field::TitleRecord::save_byte_24);
static_assert(nm::field::TitleHistoryRecord::days + 2 == 8);
static_assert(std::is_same_v<decltype(nm::view::TitleRecordView(0u).save_byte_24()), nm::HybridNativeCell<u8>>);
static_assert(std::is_same_v<decltype(nm::view::TitleRecordView(0u).save_byte_24_s()), nm::HybridNativeBitCastCell<s8, u8>>);

// The menu screen table ends where the next global begins, and the screen ids named in nm_constants.h
// select the records their globals are bound to.
static_assert(nm::addr::screen_changed == nm::addr::menu_records + nm::consts::kMenuScreenCount * nm::view::MenuScreenView::kStride);
static_assert(nm::addr::page_cursor == nm::addr::menu_records + static_cast<u32>(nm::consts::MenuScreenId::kArena) * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor);
static_assert(nm::addr::player_page_rows == nm::addr::menu_records + static_cast<u32>(nm::consts::MenuScreenId::kPlayer) * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows);
static_assert(nm::addr::match_type_cursor == nm::addr::menu_records + static_cast<u32>(nm::consts::MenuScreenId::kMatchType) * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor);
static_assert(nm::addr::number_screen_rows == nm::addr::menu_records + static_cast<u32>(nm::consts::MenuScreenId::kNumber) * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows);
static_assert(nm::addr::rules_screen_cursor == nm::addr::menu_records + static_cast<u32>(nm::consts::MenuScreenId::kRules) * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor);

// RopePush: 12 records from rope_push_kind, wholly native (no RDRAM copy). Record 0 fields.
static_assert(std::is_same_v<decltype(nm::rope_push_kind()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::rope_bounce_countdown == nm::addr::rope_push_kind + nm::field::RopePush::frames && std::is_same_v<decltype(nm::rope_bounce_countdown()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::rope_push_place == nm::addr::rope_push_kind + nm::field::RopePush::place && std::is_same_v<decltype(nm::rope_push_place()), nm::BitCastCell<f32, s32>>);
static_assert(nm::addr::rope_bounce_offset == nm::addr::rope_push_kind + nm::field::RopePush::current_y && std::is_same_v<decltype(nm::rope_bounce_offset()), nm::Cell<f32, nm::CellMode::Native>>);
static_assert(nm::addr::rope_push_current_z == nm::addr::rope_push_kind + nm::field::RopePush::current_z && std::is_same_v<decltype(nm::rope_push_current_z()), nm::Cell<f32, nm::CellMode::Native>>);
static_assert(nm::addr::rope_swing == nm::addr::rope_push_kind + nm::field::RopePush::target_y && std::is_same_v<decltype(nm::rope_swing()), nm::Cell<f32, nm::CellMode::Native>>);
static_assert(nm::addr::rope_swing_z == nm::addr::rope_push_kind + nm::field::RopePush::target_z && std::is_same_v<decltype(nm::rope_swing_z()), nm::Cell<f32, nm::CellMode::Native>>);
static_assert(nm::addr::rope_bounce_speed == nm::addr::rope_push_kind + nm::field::RopePush::step_y && std::is_same_v<decltype(nm::rope_bounce_speed()), nm::Cell<f32, nm::CellMode::Native>>);
static_assert(nm::addr::rope_bounce_speed_b == nm::addr::rope_push_kind + nm::field::RopePush::step_z && std::is_same_v<decltype(nm::rope_bounce_speed_b()), nm::Cell<f32, nm::CellMode::Native>>);

// MenuScreen: 43 records from menu_records (slot index * MenuScreenView::kStride).
static_assert(nm::addr::menu_screen_cursor == nm::addr::menu_records + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::menu_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::menu_screen_cleared_at_start == nm::addr::menu_records + nm::field::MenuScreen::cleared_at_start && std::is_same_v<decltype(nm::menu_screen_cleared_at_start()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::menu_screen_rows == nm::addr::menu_records + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::menu_screen_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::menu_screen_0_draw_state == nm::addr::menu_records + nm::field::MenuScreen::draw_state && std::is_same_v<decltype(nm::menu_screen_0_draw_state()), nm::HybridMirrorCell<s32>>);
static_assert(nm::addr::page_cursor == nm::addr::menu_records + 5u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::page_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::page_rows == nm::addr::menu_records + 5u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::page_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::player_page_screen_record == nm::addr::menu_records + 6u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::player_page_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::player_page_rows == nm::addr::menu_records + 6u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::player_page_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::exhibition_screen_record == nm::addr::menu_records + 7u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::exhibition_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::match_type_cursor == nm::addr::menu_records + 7u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::match_type_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::exhibition_screen_rows == nm::addr::menu_records + 7u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::exhibition_screen_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::team_size_screen == nm::addr::menu_records + 8u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::team_size_screen()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::team_size_screen_cursor == nm::addr::menu_records + 8u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::team_size_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::team_size_rows == nm::addr::menu_records + 8u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::team_size_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::number_screen_rows == nm::addr::menu_records + 9u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::number_screen_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::tournament_screen_record == nm::addr::menu_records + 10u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::tournament_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::bracket_cursor == nm::addr::menu_records + 10u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::bracket_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::bracket_widgets == nm::addr::menu_records + 10u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::bracket_widgets()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::title_history_screen_record == nm::addr::menu_records + 11u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::title_history_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::title_history_screen_cursor == nm::addr::menu_records + 11u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::title_history_screen_cursor()), nm::HybridNativeBitCastCell<u16, s16>>);
static_assert(nm::addr::screen_record_now == nm::addr::menu_records + 11u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::screen_record_now()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::data_page_screen_record == nm::addr::menu_records + 13u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::data_page_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::data_page_cursor == nm::addr::menu_records + 13u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::data_page_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::data_page_tab == nm::addr::menu_records + 13u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::data_page_tab()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::data_page_rows == nm::addr::menu_records + 13u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::data_page_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::screen_14_record == nm::addr::menu_records + 14u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::screen_14_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::screen_14_cursor == nm::addr::menu_records + 14u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::screen_14_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::screen_14_top == nm::addr::menu_records + 14u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::screen_14_top()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::screen_14_rows == nm::addr::menu_records + 14u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::screen_14_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::card_screen == nm::addr::menu_records + 15u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::card_screen()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::card_page_cursor == nm::addr::menu_records + 15u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::card_page_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::card_mode == nm::addr::menu_records + 15u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::card_mode()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::card_screen_rows == nm::addr::menu_records + 15u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::card_screen_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::seeding_page_screen == nm::addr::menu_records + 16u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::seeding_page_screen()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::seeding_screen_cursor == nm::addr::menu_records + 16u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::seeding_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::seeding_first_pick_made == nm::addr::menu_records + 16u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::seeding_first_pick_made()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::seeding_page_rows == nm::addr::menu_records + 16u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::seeding_page_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::menu_screen_17 == nm::addr::menu_records + 17u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::menu_screen_17()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::screen_17_cursor == nm::addr::menu_records + 17u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::screen_17_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::screen_17_rows == nm::addr::menu_records + 17u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::screen_17_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::options_cursor == nm::addr::menu_records + 18u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::options_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::options_screen_rows == nm::addr::menu_records + 18u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::options_screen_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::screen_19_state == nm::addr::menu_records + 19u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::screen_19_state()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::screen_19_moving == nm::addr::menu_records + 19u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::screen_19_moving()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::screen_19_rows == nm::addr::menu_records + 19u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::screen_19_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::button_layout_screen_rows == nm::addr::menu_records + 20u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::button_layout_screen_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::rules_screen_record == nm::addr::menu_records + 21u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::rules_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::rules_screen_cursor == nm::addr::menu_records + 21u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::rules_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::rules_screen_moving == nm::addr::menu_records + 21u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::rules_screen_moving()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::rules_page_rows == nm::addr::menu_records + 21u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::rules_page_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::championship_list_screen == nm::addr::menu_records + 22u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::championship_list_screen()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::championship_list_cursor == nm::addr::menu_records + 22u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::championship_list_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::championship_list_rows == nm::addr::menu_records + 22u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::championship_list_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::story_page_screen == nm::addr::menu_records + 23u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::story_page_screen()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::story_page_cursor == nm::addr::menu_records + 23u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::story_page_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::story_page_moving == nm::addr::menu_records + 23u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::story_page_moving()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::story_page_rows == nm::addr::menu_records + 23u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::story_page_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::match_stats_screen_cursor == nm::addr::menu_records + 24u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::match_stats_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::match_stats_screen_rows == nm::addr::menu_records + 24u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::match_stats_screen_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::vs_card_screen == nm::addr::menu_records + 25u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::vs_card_screen()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::vs_card_cursor == nm::addr::menu_records + 25u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::vs_card_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::vs_card_moving == nm::addr::menu_records + 25u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::vs_card_moving()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::vs_card_rows == nm::addr::menu_records + 25u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::vs_card_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::select_screen_26_moving == nm::addr::menu_records + 26u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::select_screen_26_moving()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::select_screen_26_x == nm::addr::menu_records + 26u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::x_offset && std::is_same_v<decltype(nm::select_screen_26_x()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::select_screen_27_moving == nm::addr::menu_records + 27u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::select_screen_27_moving()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::select_screen_27_x == nm::addr::menu_records + 27u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::x_offset && std::is_same_v<decltype(nm::select_screen_27_x()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::results_table_screen_cursor == nm::addr::menu_records + 28u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::results_table_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::results_table_rows == nm::addr::menu_records + 28u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::results_table_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::results_page_screen == nm::addr::menu_records + 29u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::results_page_screen()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::results_page_cursor == nm::addr::menu_records + 29u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::results_page_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::results_page_moving == nm::addr::menu_records + 29u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::results_page_moving()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::results_page_rows == nm::addr::menu_records + 29u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::results_page_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::keyboard_screen_record == nm::addr::menu_records + 30u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::keyboard_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::keyboard_button_row == nm::addr::menu_records + 30u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::keyboard_button_row()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::calendar_mode == nm::addr::menu_records + 30u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::calendar_mode()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::keyboard_page_rows == nm::addr::menu_records + 30u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::keyboard_page_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::superstar_editor_screen_record == nm::addr::menu_records + 31u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::superstar_editor_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::superstar_editor_screen_cursor == nm::addr::menu_records + 31u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::superstar_editor_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::select_cursor_pick == nm::addr::menu_records + 31u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::select_cursor_pick()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::superstar_editor_screen_rows == nm::addr::menu_records + 31u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::superstar_editor_screen_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::profile_page_screen == nm::addr::menu_records + 32u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::profile_page_screen()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::profile_page_cursor == nm::addr::menu_records + 32u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::profile_page_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::profile_page_rows == nm::addr::menu_records + 32u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::profile_page_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::parts_page_screen_record == nm::addr::menu_records + 33u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::parts_page_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::parts_page_cursor_row == nm::addr::menu_records + 33u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::parts_page_cursor_row()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::part_page_rows == nm::addr::menu_records + 33u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::part_page_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::moves_page_screen_record == nm::addr::menu_records + 34u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::moves_page_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::moves_page_cursor == nm::addr::menu_records + 34u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::moves_page_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::moves_page_move == nm::addr::menu_records + 34u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::moves_page_move()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::move_page_rows == nm::addr::menu_records + 34u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::move_page_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::parameters_screen_record == nm::addr::menu_records + 35u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::parameters_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::parameters_screen_cursor == nm::addr::menu_records + 35u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::parameters_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::parameters_page_rows == nm::addr::menu_records + 35u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::parameters_page_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::move_choice_screen_record == nm::addr::menu_records + 36u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::page_entry && std::is_same_v<decltype(nm::move_choice_screen_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::move_choice_screen_cursor == nm::addr::menu_records + 36u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::cursor && std::is_same_v<decltype(nm::move_choice_screen_cursor()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::move_choice_screen_rows == nm::addr::menu_records + 36u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::move_choice_screen_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::sel_model_wait == nm::addr::menu_records + 37u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::draw_state_134 && std::is_same_v<decltype(nm::sel_model_wait()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::frame_overlay_rows == nm::addr::menu_records + 38u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::frame_overlay_rows()), nm::HybridNativeGuestPtrCell>);
static_assert(nm::addr::screen_39_rows == nm::addr::menu_records + 39u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::rows && std::is_same_v<decltype(nm::screen_39_rows()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::screen_40_kept_step == nm::addr::menu_records + 40u * nm::view::MenuScreenView::kStride + nm::field::MenuScreen::moving && std::is_same_v<decltype(nm::screen_40_kept_step()), nm::HybridNativeBitCastCell<s16, u16>>);

// StepContext: one record at step_slot (fields without a StepContext name are the step_extra words).
static_assert(std::is_same_v<decltype(nm::step_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::step_target_slot == nm::addr::step_slot + nm::field::StepContext::target_slot && std::is_same_v<decltype(nm::step_target_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::step_team_mate_slot == nm::addr::step_slot + 0x8u && std::is_same_v<decltype(nm::step_team_mate_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::step_link_slot == nm::addr::step_slot + 0xCu && std::is_same_v<decltype(nm::step_link_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::step_partner_slot == nm::addr::step_slot + 0x10u && std::is_same_v<decltype(nm::step_partner_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::step_taunt_input == nm::addr::step_slot + nm::field::StepContext::taunt_input && std::is_same_v<decltype(nm::step_taunt_input()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::step_stick_x == nm::addr::step_slot + 0x18u && std::is_same_v<decltype(nm::step_stick_x()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::step_stick_y == nm::addr::step_slot + 0x1Cu && std::is_same_v<decltype(nm::step_stick_y()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::step_controls_held == nm::addr::step_slot + nm::field::StepContext::controls_held && std::is_same_v<decltype(nm::step_controls_held()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::step_controls_pressed == nm::addr::step_slot + nm::field::StepContext::controls_pressed && std::is_same_v<decltype(nm::step_controls_pressed()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::step_controls_held_recent == nm::addr::step_slot + nm::field::StepContext::stick_heading && std::is_same_v<decltype(nm::step_controls_held_recent()), nm::HybridNativeBeHighHalfCell<u16, s32>>);
static_assert(nm::addr::step_controls_pressed_recent == nm::addr::step_slot + nm::field::StepContext::buttons && std::is_same_v<decltype(nm::step_controls_pressed_recent()), nm::HybridNativeBeLowHalfCell<u16, s32>>);
static_assert(nm::addr::step_controls_held_previous == nm::addr::step_slot + nm::field::StepContext::word_28 && std::is_same_v<decltype(nm::step_controls_held_previous()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::step_his_record == nm::addr::step_slot + nm::field::StepContext::his_record && std::is_same_v<decltype(nm::step_his_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::step_target_record == nm::addr::step_slot + nm::field::StepContext::target_record && std::is_same_v<decltype(nm::step_target_record()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::step_other_record_1 == nm::addr::step_slot + nm::field::StepContext::other_record_1 && std::is_same_v<decltype(nm::step_other_record_1()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::step_other_record_2 == nm::addr::step_slot + nm::field::StepContext::other_record_2 && std::is_same_v<decltype(nm::step_other_record_2()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::step_other_record_3 == nm::addr::step_slot + nm::field::StepContext::other_record_3 && std::is_same_v<decltype(nm::step_other_record_3()), nm::HybridNativeBitCastCell<s32, u32>>);

// MatchObject: 7 records from match_objects.
static_assert(nm::addr::match_object_0_kind == nm::addr::match_objects + nm::field::MatchObject::kind && std::is_same_v<decltype(nm::match_object_0_kind()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::match_object_0_climber_side_0 == nm::addr::match_objects + nm::field::MatchObject::climber_side_0 && std::is_same_v<decltype(nm::match_object_0_climber_side_0()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::match_object_flags_list == nm::addr::match_objects + nm::field::MatchObject::flags && std::is_same_v<decltype(nm::match_object_flags_list()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::match_object_positions == nm::addr::match_objects + nm::field::MatchObject::x && std::is_same_v<decltype(nm::match_object_positions()), nm::HybridNativeBitCastCell<s32, f32>>);
static_assert(nm::addr::match_object_3 == nm::addr::match_objects + 3u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::holder && std::is_same_v<decltype(nm::match_object_3()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::match_object_3_kind == nm::addr::match_objects + 3u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::kind && std::is_same_v<decltype(nm::match_object_3_kind()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::match_object_3_y == nm::addr::match_objects + 3u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::y && std::is_same_v<decltype(nm::match_object_3_y()), nm::HybridNativeCell<f32>>);
static_assert(nm::addr::match_object_3_angle_50 == nm::addr::match_objects + 3u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::angle_50 && std::is_same_v<decltype(nm::match_object_3_angle_50()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::match_object_3_angle_54 == nm::addr::match_objects + 3u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::angle_54 && std::is_same_v<decltype(nm::match_object_3_angle_54()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::match_object_3_angle_58 == nm::addr::match_objects + 3u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::angle_58 && std::is_same_v<decltype(nm::match_object_3_angle_58()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::ladder_match_object == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::holder && std::is_same_v<decltype(nm::ladder_match_object()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::ladder_object_kind == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::kind && std::is_same_v<decltype(nm::ladder_object_kind()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::ladder_object_held_by == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::held_by && std::is_same_v<decltype(nm::ladder_object_held_by()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::ladder_object_tip_count == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::tip_count && std::is_same_v<decltype(nm::ladder_object_tip_count()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::ladder_object_flags == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::flags && std::is_same_v<decltype(nm::ladder_object_flags()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::ladder_object_x == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::x && std::is_same_v<decltype(nm::ladder_object_x()), nm::HybridNativeCell<f32>>);
static_assert(nm::addr::ladder_object_y == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::y && std::is_same_v<decltype(nm::ladder_object_y()), nm::HybridNativeCell<f32>>);
static_assert(nm::addr::ladder_object_z == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::z && std::is_same_v<decltype(nm::ladder_object_z()), nm::HybridNativeCell<f32>>);
static_assert(nm::addr::ladder_object_angle_50 == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::angle_50 && std::is_same_v<decltype(nm::ladder_object_angle_50()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::ladder_object_angle_54 == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::angle_54 && std::is_same_v<decltype(nm::ladder_object_angle_54()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::ladder_object_angle_58 == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::angle_58 && std::is_same_v<decltype(nm::ladder_object_angle_58()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::ladder_object_angle_5c == nm::addr::match_objects + 6u * nm::view::MatchObjectView::kStride + nm::field::MatchObject::angle_5c && std::is_same_v<decltype(nm::ladder_object_angle_5c()), nm::HybridNativeCell<s32>>);

// ControlHistory: slot 0 of the records from control_histories.
static_assert(nm::addr::control_history_held_1 == nm::addr::control_histories + nm::field::ControlHistory::held_history + 0x2u && std::is_same_v<decltype(nm::control_history_held_1()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::control_history_pressed_1 == nm::addr::control_histories + nm::field::ControlHistory::pressed_history + 0x2u && std::is_same_v<decltype(nm::control_history_pressed_1()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::control_history_held == nm::addr::control_histories + nm::field::ControlHistory::held && std::is_same_v<decltype(nm::control_history_held()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::control_history_pressed == nm::addr::control_histories + nm::field::ControlHistory::pressed && std::is_same_v<decltype(nm::control_history_pressed()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::slot_input_stick_x == nm::addr::control_histories + 0x2Cu && std::is_same_v<decltype(nm::slot_input_stick_x()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::slot_input_stick_y == nm::addr::control_histories + 0x2Eu && std::is_same_v<decltype(nm::slot_input_stick_y()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::control_history_taunt == nm::addr::control_histories + 0x30u && std::is_same_v<decltype(nm::control_history_taunt()), nm::HybridNativeCell<s8>>);
static_assert(nm::addr::control_history_held_recent == nm::addr::control_histories + nm::field::ControlHistory::stick_x && std::is_same_v<decltype(nm::control_history_held_recent()), nm::HybridNativeBitCastCell<u16, s16>>);
static_assert(nm::addr::control_history_pressed_recent == nm::addr::control_histories + nm::field::ControlHistory::stick_y && std::is_same_v<decltype(nm::control_history_pressed_recent()), nm::HybridNativeBitCastCell<u16, s16>>);
static_assert(nm::addr::control_history_held_previous == nm::addr::control_histories + nm::field::ControlHistRec::w36 && std::is_same_v<decltype(nm::control_history_held_previous()), nm::HybridNativeCell<u16>>);

// AiRecord: slot 0 of the records from ai_records.
static_assert(nm::addr::ai_record_0_stick_x == nm::addr::ai_records + 0x12u && std::is_same_v<decltype(nm::ai_record_0_stick_x()), nm::HybridNativeCell<u8>>);

// Wrestler: slot 0 of the records from wrestler_records.
static_assert(nm::addr::wrestler_0_partner_slot == nm::addr::wrestler_records + nm::field::Wrestler::partner_slot && std::is_same_v<decltype(nm::wrestler_0_partner_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::wrestler_target_slot == nm::addr::wrestler_records + nm::field::Wrestler::target_slot && std::is_same_v<decltype(nm::wrestler_target_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::wrestler_0_team_mate_slot == nm::addr::wrestler_records + nm::field::Wrestler::partner_slot_c && std::is_same_v<decltype(nm::wrestler_0_team_mate_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::wrestler_states == nm::addr::wrestler_records + nm::field::Wrestler::state && std::is_same_v<decltype(nm::wrestler_states()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::wrestler_0_team_partner_slot == nm::addr::wrestler_records + nm::field::Wrestler::team_partner_slot && std::is_same_v<decltype(nm::wrestler_0_team_partner_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::wrestler_0_team_man_slot == nm::addr::wrestler_records + nm::field::Wrestler::team_man_slot && std::is_same_v<decltype(nm::wrestler_0_team_man_slot()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::wrestler_0_move_tally_index == nm::addr::wrestler_records + nm::field::Wrestler::move_tally_index && std::is_same_v<decltype(nm::wrestler_0_move_tally_index()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::wrestler_flags_80 == nm::addr::wrestler_records + nm::field::Wrestler::flags_80 && std::is_same_v<decltype(nm::wrestler_flags_80()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestler_0_area_bits == nm::addr::wrestler_records + nm::field::Wrestler::area_bits && std::is_same_v<decltype(nm::wrestler_0_area_bits()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestlers_0_state_counter == nm::addr::wrestler_records + nm::field::Wrestler::state_counter && std::is_same_v<decltype(nm::wrestlers_0_state_counter()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestler_0_run_flags == nm::addr::wrestler_records + nm::field::Wrestler::run_flags && std::is_same_v<decltype(nm::wrestler_0_run_flags()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestler_0_flags_88 == nm::addr::wrestler_records + nm::field::Wrestler::flags_88 && std::is_same_v<decltype(nm::wrestler_0_flags_88()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestler_0_flags_8a == nm::addr::wrestler_records + nm::field::Wrestler::flags_8a && std::is_same_v<decltype(nm::wrestler_0_flags_8a()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestler_0_flags_8c == nm::addr::wrestler_records + nm::field::Wrestler::flags_8c && std::is_same_v<decltype(nm::wrestler_0_flags_8c()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestler_match_flags == nm::addr::wrestler_records + nm::field::Wrestler::match_flags && std::is_same_v<decltype(nm::wrestler_match_flags()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestler_break_flags == nm::addr::wrestler_records + nm::field::Wrestler::break_flags && std::is_same_v<decltype(nm::wrestler_break_flags()), nm::HybridNativeCell<u16>>);
static_assert(nm::addr::wrestler_0_superstar == nm::addr::wrestler_records + nm::field::Wrestler::superstar && std::is_same_v<decltype(nm::wrestler_0_superstar()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::wrestler_0_down_timer == nm::addr::wrestler_records + nm::field::Wrestler::down_timer && std::is_same_v<decltype(nm::wrestler_0_down_timer()), nm::HybridNativeBitCastCell<u16, s16>>);
static_assert(nm::addr::wrestler_corner == nm::addr::wrestler_records + nm::field::Wrestler::corner && std::is_same_v<decltype(nm::wrestler_corner()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::wrestler_control_flags == nm::addr::wrestler_records + nm::field::Wrestler::control_flags && std::is_same_v<decltype(nm::wrestler_control_flags()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::rw_wrestler_0_posture == nm::addr::wrestler_records + nm::field::Wrestler::posture && std::is_same_v<decltype(nm::rw_wrestler_0_posture()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestlers_0_run_in_bits == nm::addr::wrestler_records + nm::field::Wrestler::run_in_bits && std::is_same_v<decltype(nm::wrestlers_0_run_in_bits()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_tag_flags == nm::addr::wrestler_records + nm::field::Wrestler::tag_flags && std::is_same_v<decltype(nm::wrestler_0_tag_flags()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_state_bits_f6 == nm::addr::wrestler_records + nm::field::Wrestler::state_bits_f6 && std::is_same_v<decltype(nm::wrestler_0_state_bits_f6()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_rumble_index == nm::addr::wrestler_records + nm::field::Wrestler::rumble_index && std::is_same_v<decltype(nm::wrestler_0_rumble_index()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_team_entrant_end == nm::addr::wrestler_records + 0xF9u && std::is_same_v<decltype(nm::wrestler_0_team_entrant_end()), nm::HybridNativeBitCastCell<s8, u8>>);
static_assert(nm::addr::wrestler_0_x == nm::addr::wrestler_records + nm::field::Wrestler::x && std::is_same_v<decltype(nm::wrestler_0_x()), nm::HybridNativeBitCastCell<s32, f32>>);
static_assert(nm::addr::wrestler_0_y == nm::addr::wrestler_records + nm::field::Wrestler::y && std::is_same_v<decltype(nm::wrestler_0_y()), nm::HybridNativeCell<f32>>);
static_assert(nm::addr::rw_wrestler_0_facing == nm::addr::wrestler_records + nm::field::Wrestler::facing && std::is_same_v<decltype(nm::rw_wrestler_0_facing()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::wrestler_0_body_points == nm::addr::wrestler_records + nm::field::Wrestler::body_quad_x && std::is_same_v<decltype(nm::wrestler_0_body_points()), nm::HybridNativeBitCastCell<s32, f32>>);
static_assert(nm::addr::wrestler_0_body_x == nm::addr::wrestler_records + nm::field::Wrestler::body_x && std::is_same_v<decltype(nm::wrestler_0_body_x()), nm::HybridNativeCell<f32>>);
static_assert(nm::addr::wrestler_0_body_y == nm::addr::wrestler_records + nm::field::Wrestler::body_x + 0x4u && std::is_same_v<decltype(nm::wrestler_0_body_y()), nm::HybridNativeCell<f32>>);
static_assert(nm::addr::wrestler_0_body_z == nm::addr::wrestler_records + nm::field::Wrestler::body_x + 0x8u && std::is_same_v<decltype(nm::wrestler_0_body_z()), nm::HybridNativeCell<f32>>);
static_assert(nm::addr::wrestler_0_body_part_health == nm::addr::wrestler_records + nm::field::Wrestler::body_part_health && std::is_same_v<decltype(nm::wrestler_0_body_part_health()), nm::HybridNativeBitCastCell<s32, f32>>);
static_assert(nm::addr::wrestler_0_anim_restart == nm::addr::wrestler_records + nm::field::Wrestler::anim_record + 0x5u && std::is_same_v<decltype(nm::wrestler_0_anim_restart()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_anim_event_frame == nm::addr::wrestler_records + nm::field::Wrestler::anim_record + 0xAu && std::is_same_v<decltype(nm::wrestler_0_anim_event_frame()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_flag_window_start == nm::addr::wrestler_records + nm::field::Wrestler::anim_record + 0xEu && std::is_same_v<decltype(nm::wrestler_0_flag_window_start()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_flag_window_end == nm::addr::wrestler_records + nm::field::Wrestler::anim_record + 0xFu && std::is_same_v<decltype(nm::wrestler_0_flag_window_end()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_anim_mark_frame == nm::addr::wrestler_records + nm::field::Wrestler::anim_record + 0x14u && std::is_same_v<decltype(nm::wrestler_0_anim_mark_frame()), nm::HybridNativeCell<u8>>);
static_assert(nm::addr::wrestler_0_move_tally == nm::addr::wrestler_records + nm::field::Wrestler::move_tally && std::is_same_v<decltype(nm::wrestler_0_move_tally()), nm::HybridNativeCell<s32>>);

// MatchInfo: slot 0 of the records from unpacked_movesets.
static_assert(nm::addr::unpacked_moveset_superstar == nm::addr::unpacked_movesets + nm::field::AbilityProfile::ai_word_3 && std::is_same_v<decltype(nm::unpacked_moveset_superstar()), nm::HybridNativeBitCastCell<s16, u16>>);
static_assert(nm::addr::unpacked_moveset_costume == nm::addr::unpacked_movesets + nm::field::AbilityProfile::ai_byte_3 && std::is_same_v<decltype(nm::unpacked_moveset_costume()), nm::HybridNativeCell<u8>>);

// TitleRecord: record 0 from title_records.
static_assert(nm::addr::title_0_holder == nm::addr::title_records + nm::field::TitleRecord::holder && std::is_same_v<decltype(nm::title_0_holder()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::title_reign_count == nm::addr::title_records + nm::field::TitleRecord::holder_u && std::is_same_v<decltype(nm::title_reign_count()), nm::Cell<u16, nm::CellMode::Native>>);

// PresetRecord: record 0 from card_entries.
static_assert(std::is_same_v<decltype(nm::card_entries()), nm::Cell<s8, nm::CellMode::Native>>);
static_assert(nm::addr::card_matches_in_use == nm::addr::card_entries + 0x2u && std::is_same_v<decltype(nm::card_matches_in_use()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::card_match_superstar_1 == nm::addr::card_entries + 0x4u && std::is_same_v<decltype(nm::card_match_superstar_1()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::card_match_superstar_2 == nm::addr::card_entries + 0x6u && std::is_same_v<decltype(nm::card_match_superstar_2()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::card_match_superstar_3 == nm::addr::card_entries + 0x8u && std::is_same_v<decltype(nm::card_match_superstar_3()), nm::Cell<s16, nm::CellMode::Native>>);
static_assert(nm::addr::card_match_costume_0 == nm::addr::card_entries + 0xAu && std::is_same_v<decltype(nm::card_match_costume_0()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::card_match_costume_1 == nm::addr::card_entries + 0xBu && std::is_same_v<decltype(nm::card_match_costume_1()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::card_match_costume_2 == nm::addr::card_entries + 0xCu && std::is_same_v<decltype(nm::card_match_costume_2()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::card_match_costume_3 == nm::addr::card_entries + 0xDu && std::is_same_v<decltype(nm::card_match_costume_3()), nm::Cell<u8, nm::CellMode::Native>>);
static_assert(nm::addr::card_match_result == nm::addr::card_entries + nm::field::PresetRecord::kind && std::is_same_v<decltype(nm::card_match_result()), nm::Cell<u8, nm::CellMode::Native>>);

// SpriteCacheEntry: entry 0 from sprite_cache_entries.
static_assert(nm::addr::sprite_cache_pictures == nm::addr::sprite_cache_entries + nm::field::SpriteCacheEntry::picture && std::is_same_v<decltype(nm::sprite_cache_pictures()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::sprite_cache_keeps == nm::addr::sprite_cache_entries + nm::field::SpriteCacheEntry::keep && std::is_same_v<decltype(nm::sprite_cache_keeps()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::sprite_cache_flags == nm::addr::sprite_cache_entries + nm::field::SpriteCacheEntry::flags && std::is_same_v<decltype(nm::sprite_cache_flags()), nm::HybridNativeCell<s32>>);

// EditorState: the single record at editor_scratch_buf.
static_assert(nm::addr::editor_page == nm::addr::editor_scratch_buf + nm::field::EditorState::page && std::is_same_v<decltype(nm::editor_page()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::editor_page_number == nm::addr::editor_scratch_buf + nm::field::EditorState::page_number && std::is_same_v<decltype(nm::editor_page_number()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::editor_state_pages == nm::addr::editor_scratch_buf + nm::field::EditorState::pages && std::is_same_v<decltype(nm::editor_state_pages()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::editor_state_music == nm::addr::editor_scratch_buf + nm::field::EditorState::music && std::is_same_v<decltype(nm::editor_state_music()), nm::HybridNativeCell<s16>>);
static_assert(nm::addr::editor_actors == nm::addr::editor_scratch_buf + nm::field::EditorState::actors && std::is_same_v<decltype(nm::editor_actors()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::editor_next_screen_words == nm::addr::editor_scratch_buf + nm::field::EditorState::next_screen_words && std::is_same_v<decltype(nm::editor_next_screen_words()), nm::HybridNativeBitCastCell<s32, u32>>);
static_assert(nm::addr::editor_actor_draw_flags == nm::addr::editor_scratch_buf + nm::field::EditorState::actor_draw_flags && std::is_same_v<decltype(nm::editor_actor_draw_flags()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::editor_state_money == nm::addr::editor_scratch_buf + nm::field::EditorState::money && std::is_same_v<decltype(nm::editor_state_money()), nm::HybridNativeCell<s32>>);
static_assert(nm::addr::editor_state_mall_discount == nm::addr::editor_scratch_buf + nm::field::EditorState::mall_discount && std::is_same_v<decltype(nm::editor_state_mall_discount()), nm::HybridNativeBitCastCell<u8, s8>>);

// SlotClock: slot 0 from slot_clocks.
static_assert(std::is_same_v<decltype(nm::slot_clocks()), nm::HybridNativeCell<u8>>);

// PlacementView: angles at +0x0C..+0x18 route through native_s32_angle_ptr.
static_assert(std::is_same_v<decltype(nm::view::PlacementView(0u).angle_10()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::PlacementView(0u).angle_14()), nm::HybridNativeCell<s32>>);
static_assert(std::is_same_v<decltype(nm::view::PlacementView(0u).word_18()), nm::HybridNativeBitCastCell<f32, s32>>);
static_assert(std::is_same_v<decltype(nm::view::PlacementView(0u).word_18_i()), nm::HybridNativeCell<s32>>);

// Renderer/scene host bridge addresses for menu rows and show-intro overhead rig culling.
static_assert(nm::host::view_addr::row_object_pool == nm::addr::row_object_pool);
static_assert(nm::host::scene_addr::arena_screen_bone_2 == nm::addr::arena_screen_bone_2);
static_assert(nm::host::scene_addr::arena_light_flare_bones == nm::addr::arena_light_flare_bones);
