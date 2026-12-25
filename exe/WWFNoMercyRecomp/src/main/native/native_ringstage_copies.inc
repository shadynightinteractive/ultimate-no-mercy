// native_ringstage_copies.inc -- native copies of game functions modified by the ring-and-stage feature.
// Included by native_ringstage.cpp.

// Enforces N64 integer division trap checks (zero divisor or INT32_MIN / -1), matching the original break behavior.
static inline void lift_div_check(s32 dividend, s32 divisor) {
    if (divisor == 0 || (divisor == -1 && dividend == INT32_MIN)) do_break(0);
}
#define LIFT_DIV_CHECK(p, q) lift_div_check((s32)(p), (s32)(q))
#define LIFT_DIVU_CHECK(q) lift_div_check(0, (s32)(q))

namespace native {

namespace {

// 12-byte wrestler replay frame entry recorded in each slot's ring buffer
// (scaled s16 position, packed facing/sound word, animation file, and frame/blend/effect flags).
struct ReplayWrestlerFrameView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    Ref<s16> packed_x() const { return at<s16>(0x0); }
    Ref<s16> packed_y() const { return at<s16>(0x2); }
    Ref<s16> packed_z() const { return at<s16>(0x4); }
    Ref<u16> facing_word() const { return at<u16>(0x6); }
    Ref<s16> sound_word() const { return at<s16>(0x6); }
    Ref<s16> anim_file() const { return at<s16>(0x8); }
    Ref<u16> frame_word() const { return at<u16>(0xA); }
};

// 12-byte prop replay frame entry recorded in each prop's ring buffer
// (kind/flags byte, state byte, scaled s16 position, and four packed s8 angles).
struct ReplayPropFrameView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    Ref<u8> kind_byte() const { return at<u8>(0x0); }
    Ref<s8> kind_byte_s8() const { return at<s8>(0x0); }
    Ref<s8> state() const { return at<s8>(0x1); }
    Ref<s16> packed_x() const { return at<s16>(0x2); }
    Ref<s16> packed_y() const { return at<s16>(0x4); }
    Ref<s16> packed_z() const { return at<s16>(0x6); }
    Ref<s8> packed_angle_0() const { return at<s8>(0x8); }
    Ref<s8> packed_angle_1() const { return at<s8>(0x9); }
    Ref<s8> packed_angle_2() const { return at<s8>(0xA); }
    Ref<s8> packed_angle_3() const { return at<s8>(0xB); }
};

}  // namespace

// Poses one wrestler's model (arg0) from his animation frame. His height is raised by the ground under him
// for the pose call and taken back out afterwards, so the stored position stays in the game's own terms.
void ringstage_pose(P<void> arg0, s32 arg1, s32 arg2) {
    const nm::view::WrestlerView wrestler(arg0);
    f32 pose_xyz[3];
    s32 angle_108;
    s32 angle_110;

    pose_xyz[0] = wrestler.x();
    const f32 lift = rs::pose_lift(wrestler.addr());   // (ringstage: the ground under him)
    pose_xyz[1] = lift + wrestler.y();
    pose_xyz[2] = wrestler.z();
    const u32 pose_facing = static_cast<u32>(static_cast<s32>(wrestler.facing()));
    // Area bit 8 passes the two extra angles; otherwise they are zero.
    if (wrestler.area_bits() & 8) {
        angle_108 = wrestler.angle_108();
        angle_110 = wrestler.angle_110();
    } else {
        angle_108 = 0;
        angle_110 = 0;
    }
    s32 slot = wrestler.slot();
    s32 anim_file = wrestler.anim_file();
    s32 anim_frame = wrestler.anim_frame();
    native::bones_anim_drive_host(nm_arg<u32>(slot), anim_file, nm_arg<u32>(anim_frame), pose_xyz, pose_facing, nm_arg<P<void>>(arg1), nm_arg<u8>((s32)(s8)arg2), angle_108, angle_110);
    wrestler.x() = pose_xyz[0];
    wrestler.y() = pose_xyz[1] - lift;
    wrestler.z() = pose_xyz[2];
}

// Plays back one replay step: poses every wrestler and prop from the recorded rings (lifted the same way as
// live play), replays the recorded sound and scene bits, then advances the replay position.
void ringstage_replay_pose(void) {
    using nm::view::WrestlerView;
    constexpr u32 kReplayPosScaleF64 = nm::addr::effect_segment_shift_sources + 0x30u;
    constexpr u32 kReplayPropPosScaleF64 = nm::addr::effect_segment_shift_sources + 0x38u;
    constexpr u32 kReplayPropAngleScaleF64 = nm::addr::effect_segment_shift_sources + 0x40u;
    constexpr u32 kReplayStepCount = nm::addr::replay_kind + 4u;

    s32 more_props;
    s32 more_slots;
    s32 blend_mode;
    s32 scene_word_step;
    s32 scene_word_final;

    const WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 slot_count = nm_slot_count();
    s32 camera_cut_bit = nm::scene_word() & 8;
    if (camera_cut_bit != 0) {
        s32 camera_word = nm::replay_camera_word();
        nm::camera_shot() = (s16)camera_word;
        native::gwm_push_ropes(0xB, 0, 0.0f);
    } else {
        s32 camera_word_masked = nm::replay_camera_word() & 0xFF3F;
        nm::camera_shot() = (s16)camera_word_masked;
    }
    // Wrestlers: 12-byte frame records per slot, positions stored as scaled s16.
    s32 slot = 0;
    f64 position_scale = nm::ref<f64>(kReplayPosScaleF64);
    P<s32> snap_bit_entry = nm::ptr<s32>(nm::addr::rw_replay_slot_snap_bits);
    s32 slot_shifted = 0;
    s32 ring_offset = 0;
    s32 scene_word_cleared = nm::scene_word() & ~8;
    nm::scene_word() = scene_word_cleared;
    native::hiac_replay_begin_step(nm::replay_start_position());
    do {
        s32 wrestler_rings = static_cast<s32>(nm::replay_wrestler_rings());
        s32 frame_index = nm::replay_start_position();
        s32 superstar = wrestlers[slot].superstar_s();
        const ReplayWrestlerFrameView frame_record(wrestler_rings + ring_offset + (frame_index * 0xC));
        if (superstar != -1) {
            s32 anim_file = frame_record.anim_file();
            s32 slot_s16 = slot_shifted >> 0x10;
            if (anim_file == -1) {
                native::gta_show_model(slot_shifted >> 0x10, 0);
            } else {
                native::gta_show_model(slot_s16, 1);
                s32 scene_word = nm::scene_word();
                s32 snap_pending = scene_word & *snap_bit_entry;
                if (snap_pending != 0) {
                    native::chs_start_animation_stream(slot_s16, (s32)frame_record.anim_file(), (s32)(frame_record.frame_word() & 0x3FE));
                }
                f32 wrestler_xyz[3];
                s32 packed_x = frame_record.packed_x();
                wrestler_xyz[0] = (f32)((f64)packed_x * position_scale);
                s32 packed_y = frame_record.packed_y();
                wrestler_xyz[1] = (f32)((f64)packed_y * position_scale);
                s32 packed_z = frame_record.packed_z();
                wrestler_xyz[2] = (f32)((f64)packed_z * position_scale);
                // 10-bit signed facing, sign-extended, times 4.
                s32 facing_bits = (s32)frame_record.facing_word() & 0x3FF;
                if ((facing_bits & 0x200) != 0) {
                    facing_bits |= ~0x3FF;
                }
                s32 fade_flags = nm::match_fade_flags();
                const u32 wrestler_facing = static_cast<u32>(facing_bits * 4);
                if (!(fade_flags & 0x40)) {
                    // The top bits of the facing word pick one recorded sound (skipped while fading).
                    s32 sound_bits = (s16)frame_record.sound_word();
                    s32 sound_id = -((sound_bits & 0x8000) != 0) & 0x36;
                    if ((sound_bits & 0x4000) != 0) {
                        sound_id = 0x2F;
                    }
                    if ((sound_bits & 0x2000) != 0) {
                        sound_id = 0x28;
                    }
                    s32 sound_keep_mask = -(s32)((sound_bits & 0x1000) == 0);
                    s32 sound_choice = sound_id & sound_keep_mask;
                    s32 sound_bit11 = sound_bits & 0x800;
                    if (sound_bit11 != 0) {
                        sound_choice = 0x37;
                    }
                    if (sound_choice != 0) {
                        native::gce_play_wrestler_sound(slot_s16, nm_arg<u32>((s32)(s16)sound_choice));
                    }
                }
                const f32 h_lift = native::hiac_replay_lift(slot);
                if (h_lift > 1.0f) {
                    wrestler_xyz[1] += h_lift;
                } else {
                    rs::replay_lift(wrestler_xyz);   // (ringstage: the recorded place lifted the same way)
                }
                // Animation frame and blend mode for the pose.
                s32 frame_word = frame_record.frame_word();
                s32 anim_frame = frame_word & 0x3FF;
                s32 frame_word_low = frame_word & 0xFFFF;
                if (nm::scene_word() & *snap_bit_entry) {
                    s32 anim_frame_odd = anim_frame & 1;
                    anim_frame -= anim_frame_odd;
                    blend_mode = 0;
                } else if ((frame_word_low & 0x8000) != 0) {
                    blend_mode = 2;
                } else {
                    blend_mode = (-(s32)((frame_word_low & 0x4000) != 0)) & 6;
                }
                s32 anim_file_for_pose = frame_record.anim_file();
                s32 blend_mode_s8 = (s32)(s8)blend_mode;
                native::bones_anim_drive_host(nm_arg<u32>(slot_shifted >> 0x10), anim_file_for_pose, nm_arg<u32>((s32)(s16)anim_frame), wrestler_xyz, wrestler_facing, P<void>(0u), nm_arg<u8>(blend_mode_s8), 0, 0);
                s32 snap_bit = *snap_bit_entry;
                s32 snap_bit_clear_mask = ~snap_bit;
                nm::scene_word() = nm::scene_word() & snap_bit_clear_mask;
            }
        }
        // Slot 0's record also carries three scene effect bits (0x2000, 0x1000, 0x800).
        if (slot == 0) {
            s32 effect_a_bit = (s32)frame_record.frame_word() & 0x2000;
            if (effect_a_bit != 0) {
                s32 scene_word_for_effect_a = nm::scene_word();
                s32 area_for_effect_a = nm::match_area();
                nm::scene_word() = scene_word_for_effect_a | 0x100000;
                s32 effect_a_in_ring = area_for_effect_a < 0xA;
                if (effect_a_in_ring != 0) {
                    native::table_back();
                } else if (area_for_effect_a == 0x18) {
                    native::close_scene_pieces_back();
                } else {
                    native::tfs_reset_backstage_break_pieces();
                }
            } else {
                s32 scene_word_idle = nm::scene_word();
                if ((scene_word_idle & 0x100000) != 0) {
                    s32 fade_flags_for_effect_a = nm::match_fade_flags();
                    s32 scene_word_effect_a_cleared = scene_word_idle & 0xFFEFFFFF;
                    nm::scene_word() = scene_word_effect_a_cleared;
                    s32 silent = 1;
                    if (!(fade_flags_for_effect_a & 0x40)) {
                        silent = 0;
                        native::aud_play_menu_sound(0x33);
                    }
                    s32 effect_a_end_in_ring = nm::match_area() < 0xA;
                    if (effect_a_end_in_ring != 0) {
                        native::table_break_start(silent);
                    } else {
                        native::wh_start_backstage_break(silent);
                    }
                }
            }
            if (nm::match_area() < 0xA) {
                native::table2_replay_step(nm::replay_start_position(), (nm::match_fade_flags() & 0x40) ? 1 : 0);
            }
            s32 effect_b_bit = (s32)frame_record.frame_word() & 0x1000;
            if (effect_b_bit != 0) {
                s32 area_effect_b_on = nm::match_area();
                s32 effect_b_on_in_ring = area_effect_b_on < 0xA;
                if (effect_b_on_in_ring != 0) {
                    if (!arena_without_steps()) native::wh_show_stage_trio(0);
                    else native::wh_hide_stage_trio(0);
                } else if (area_effect_b_on == 0x18) {
                    native::wrs_show_stage_quintet(0);
                }
            } else {
                s32 area_effect_b_off = nm::match_area();
                s32 effect_b_off_in_ring = area_effect_b_off < 0xA;
                if (effect_b_off_in_ring != 0) {
                    native::wh_hide_stage_trio(0);
                } else if (area_effect_b_off == 0x18) {
                    native::wrs_hide_stage_quintet(0);
                }
            }
            s32 effect_c_bit = (s32)frame_record.frame_word() & 0x800;
            if (effect_c_bit != 0) {
                s32 area_effect_c_on = nm::match_area();
                s32 effect_c_on_in_ring = area_effect_c_on < 0xA;
                if (effect_c_on_in_ring != 0) {
                    if (!arena_without_steps()) native::wh_show_stage_trio(1);
                    else native::wh_hide_stage_trio(1);
                } else if (area_effect_c_on == 0x18) {
                    native::wrs_show_stage_quintet(1);
                }
            } else {
                s32 area_effect_c_off = nm::match_area();
                s32 effect_c_off_in_ring = area_effect_c_off < 0xA;
                if (effect_c_off_in_ring != 0) {
                    native::wh_hide_stage_trio(1);
                } else if (area_effect_c_off == 0x18) {
                    native::wrs_hide_stage_quintet(1);
                }
            }
        }
        snap_bit_entry += 4;
        slot_shifted += 0x10000;
        slot += 1;
        more_slots = slot < slot_count;
        ring_offset += 0x1C20;
    } while (more_slots != 0);
    // Props: seven records with a scaled position and four angles each.
    s32 prop_idx = 0;
    f64 prop_position_scale = nm::ref<f64>(kReplayPropPosScaleF64);
    f64 prop_angle_scale = nm::ref<f64>(kReplayPropAngleScaleF64);
    s32 prop_ring_offset = 0;
    do {
        s32 prop_frame_offset = nm::replay_start_position() * 0xC;
        const ReplayPropFrameView prop_frame(static_cast<s32>(nm::replay_prop_rings()) + prop_ring_offset + prop_frame_offset);
        s32 prop_kind_byte = prop_frame.kind_byte();
        s32 prop_kind_low = prop_kind_byte & 7;
        s32 prop_kind = prop_kind_low;
        if ((prop_kind_byte & 4) != 0) {
            prop_kind = prop_kind_low | 0xFC;
        }
        nm::ObjectPlacement prop_place{};
        s32 prop_packed_x = prop_frame.packed_x();
        prop_place.x = (f32)((f64)prop_packed_x * prop_position_scale);
        s32 prop_packed_y = prop_frame.packed_y();
        prop_place.y = (f32)((f64)prop_packed_y * prop_position_scale);
        s32 prop_packed_z = prop_frame.packed_z();
        prop_place.z = (f32)((f64)prop_packed_z * prop_position_scale);
        s32 prop_packed_angle_0 = prop_frame.packed_angle_0();
        prop_place.rot_x = LIFT_TRUNC_W_D(((f64)prop_packed_angle_0 * prop_angle_scale));
        s32 prop_packed_angle_1 = prop_frame.packed_angle_1();
        prop_place.rot_y = LIFT_TRUNC_W_D(((f64)prop_packed_angle_1 * prop_angle_scale));
        s32 prop_packed_angle_2 = prop_frame.packed_angle_2();
        prop_place.rot_z = LIFT_TRUNC_W_D(((f64)prop_packed_angle_2 * prop_angle_scale));
        s32 prop_packed_angle_3 = prop_frame.packed_angle_3();
        prop_place.turn_y = LIFT_TRUNC_W_D(((f64)prop_packed_angle_3 * prop_angle_scale));
        s32 prop_state = prop_frame.state();
        native::gwm_set_match_object_model_native((s32)(s16)prop_idx, (s32)(s8)prop_kind, prop_state, &prop_place);
        if (prop_idx == 6) {
            native::wr_set_ladder_legs_target(((s8)prop_frame.kind_byte_s8() & 0x80) == 0, 1);
        }
        prop_idx += 1;
        more_props = prop_idx < 7;
        prop_ring_offset += 0x1C20;
    } while (more_props != 0);
    // Advance: sub-steps per frame, frames around the 600-long ring, then loop or finish at the end mark.
    if (nm::ref<s32>(kReplayStepCount) == 0) {
        scene_word_step = nm::scene_word() | 0x40000;
    } else {
        scene_word_step = nm::scene_word() & 0xFFFBFFFF;
    }
    nm::scene_word() = scene_word_step;
    s32 step_count = nm::ref<s32>(kReplayStepCount);
    s32 step_limit = nm::replay_kind();
    s32 step_count_next = step_count + 1;
    nm::ref<s32>(kReplayStepCount) = step_count_next;
    s32 step_in_frame = step_count_next < step_limit;
    if (step_in_frame == 0) {
        s32 frame_index_before = nm::replay_start_position();
        nm::ref<s32>(kReplayStepCount) = 0;
        nm::replay_start_position() = frame_index_before + 1;
    }
    s32 frame_in_ring = nm::replay_start_position() < 0x258;
    if (frame_in_ring == 0) {
        nm::replay_start_position() = 0;
    }
    s32 frame_index_now = nm::replay_start_position();
    s32 end_position = nm::replay_end_position();
    if (frame_index_now == end_position) {
        s32 ring_position = nm::replay_ring_position();
        s32 replay_length = nm::replay_length();
        nm::replay_start_position() = ring_position;
        if (replay_length != 0x270F) {
            nm::replay_length() = replay_length - 1;
        }
        if (nm::replay_length() <= 0) {
            s32 scene_word_at_end = nm::scene_word();
            nm::camera_shot() = 0;
            scene_word_final = scene_word_at_end & 0x80000;
            native::hiac_replay_end();
            native::table2_replay_end();
        } else {
            native::table2_replay_loop_reset();
            scene_word_final = game::replay_snap_bits_any_count(nm::scene_word() & 0xFFEFFFFF);
        }
        nm::scene_word() = scene_word_final;
    }
}

// Count-out state machine, by phase (arg0): 0 arms it, 1 resets the count, 2 checks each step whether anyone
// is outside and counts down, 3 advances the count shown on screen.
s32 ringstage_count_out(s32 arg0) {
    using nm::view::WrestlerView;
    constexpr u32 kCountOutClock = nm::addr::match_winner_override + 4u;
    constexpr u32 kCountOutClockSec = nm::addr::match_winner_override + 8u;
    constexpr u32 kCountOutLengths = nm::addr::tag_rule_40_start_spot_z + 0x1Eu;

    s32 area_low_bits;
    s32 more_slots;
    s32 more_checks;
    s32 third_area_low_bits;
    s32 first_area_low_bits;
    s32 result;
    s32 count_at_step;
    u32 area_bits;
    u32 third_area_bits;
    u32 first_area_bits;

    const WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 slot_count = nm_slot_count();
    if (arg0 != 1) {
        s32 phase_below_2 = arg0 < 2;
        if (phase_below_2 == 0) {
            if (arg0 != 2) {
                if (arg0 != 3) {
                    result = 0;
                } else {
                    native::sh_set_clock(P<void>(kCountOutClock), 0, 0);
                    s32 count_shown = nm::ref<s32>(nm::addr::teams_count_shown_flag);
                    s32 taking_part = nm::ref<s32>(nm::addr::taking_part_count);
                    s32 count_shown_next = count_shown + 1;
                    nm::ref<s32>(nm::addr::teams_count_shown_flag) = count_shown_next;
                    nm::ref<s32>(nm::addr::taking_part_count) = taking_part - 1;
                    native::maf_show_count_out_number((s32)(s16)count_shown_next);
                    result = 0;
                    if (nm::ref<s32>(nm::addr::teams_count_shown_flag) > 0) {
                        s32 scene_bits_set = (s32)nm::ref<u8>(nm::addr::match_scene_bits) | 2;
                        nm::ref<u8>(nm::addr::match_scene_bits) = (u8)scene_bits_set;
                        result = 0;
                        return result;
                    }
                }
            } else {
                s32 scene_bit0 = (s32)nm::ref<u8>(nm::addr::match_scene_bits) & 1;
                // Is any flagged man outside the ring (and counted by the ring-and-stage rules)?
                s32 someone_outside = 0;
                if (scene_bit0 != 0) {
                    s32 slot = 0;
                    s32 area = nm::match_area();
                    s32 wrestler_offset = 0;
                    do {
                        const WrestlerView wrestler = wrestlers[slot];
                        s32 superstar = wrestler.superstar_s();
                        if (superstar == -1) {
                            slot += 1;
                        } else {
                            s32 control_flags = wrestler.control_flags();
                            s32 control_bit4 = control_flags & 0x10;
                            slot += 1;
                            if ((control_bit4 != 0) && (area_bits = wrestler.area_bits(), area_low_bits = area_bits & 3, (area_low_bits == 0))) {
                                if (rs::counted(wrestler_offset) && (area < 0xA)) {   // (ringstage: past the old door line, not counted)
                                    someone_outside = 1;
                                    break;
                                }
                            }
                        }
                        more_slots = slot < slot_count;
                        wrestler_offset += 0x358;
                    } while (more_slots != 0);
                    if (someone_outside != 0) {
                        s32 match_over = native::pmc_match_play_on_hold();
                        result = 0;
                        if (match_over == 0) {
                            if (nm::ref<s32>(nm::addr::taking_part_count) == 0) {
                                s32 rule_bit19 = nm::match_rules() & 0x80000;
                                if (rule_bit19 != 0) {
                                    native::aud_play_menu_sound(1);
                                    // Count ran out under rule bit 19: pick who is counted out, pair by pair in two-side matches.
                                    s32 check_slot = 0;
                                    do {
                                        const WrestlerView check_wrestler = wrestlers[check_slot];
                                        s32 check_superstar = check_wrestler.superstar_s();
                                        if (check_superstar != -1) {
                                            s32 check_control_flags = check_wrestler.control_flags();
                                            if ((check_control_flags & 0x10) != 0) {
                                                s32 check_area_bits = check_wrestler.area_bits();
                                                if ((check_area_bits & 3) != 0) {
                                                    s32 tag_mode_bits = nm::match_flags() & 0x22000;
                                                    s32 first_pair = check_slot < 2;
                                                    if (tag_mode_bits != 0) {
                                                        if (first_pair != 0) {
                                                            s32 third_control_bit4 = (s32)wrestlers[2].control_flags() & 0x10;
                                                            if ((third_control_bit4 == 0) || (third_area_bits = wrestlers[2].area_bits(), third_area_low_bits = third_area_bits & 3, (third_area_low_bits != 0))) {
                                                                s32 fourth_control_flags = wrestlers[3].control_flags();
                                                                if ((fourth_control_flags & 0x10) != 0) {
                                                                    s32 fourth_area_bits = wrestlers[3].area_bits();
                                                                    if ((fourth_area_bits & 3) == 0) {
                                                                        s32 fourth_superstar = wrestlers[3].superstar_s();
                                                                        if (fourth_superstar != -1) {
                                                                            native::eng_award_fall(P<void>(0u), check_slot);
                                                                        }
                                                                    }
                                                                }
                                                            } else {
                                                                native::eng_award_fall(P<void>(0u), check_slot);
                                                            }
                                                        } else {
                                                            s32 first_control_bit4 = (s32)wrestlers[0].control_flags() & 0x10;
                                                            if ((first_control_bit4 == 0) || (first_area_bits = wrestlers[0].area_bits(), first_area_low_bits = first_area_bits & 3, (first_area_low_bits != 0))) {
                                                                s32 second_control_flags = wrestlers[1].control_flags();
                                                                if ((second_control_flags & 0x10) != 0) {
                                                                    s32 second_area_bits = wrestlers[1].area_bits();
                                                                    s32 second_area_low_bits = second_area_bits & 3;
                                                                    if (second_area_low_bits == 0) {
                                                                        native::eng_award_fall(P<void>(0u), check_slot);
                                                                    }
                                                                }
                                                            } else {
                                                                native::eng_award_fall(P<void>(0u), check_slot);
                                                            }
                                                        }
                                                    } else {
                                                        native::eng_award_fall(P<void>(0u), check_slot);
                                                    }
                                                }
                                            }
                                        }
                                        check_slot += 1;
                                        more_checks = check_slot < slot_count;
                                    } while (more_checks != 0);
                                    native::ringstage_count_out(1);
                                    result = 0;
                                    return result;
                                }
                                s32 winner_result = native::six_rw_80117438(0x80000, 0);
                                result = winner_result;
                                if (winner_result == 1) {
                                    native::aud_play_menu_sound(1);
                                    result = winner_result;
                                }
                            } else {
                                s32 match_flag_bit19 = nm::match_flags() & 0x80000;
                                result = 0;
                                if (match_flag_bit19 == 0) {
                                    result = 0;
                                    if (nm::ref<s32>(nm::addr::pin_count_man) == -1) {
                                        native::gta_tick_clock(P<void>(kCountOutClock), 0x1E);
                                        // The shown count steps at a pace that depends on how much is left.
                                        s32 remaining = nm::ref<s32>(nm::addr::taking_part_count);
                                        s32 remaining_below_3 = remaining < 3;
                                        s32 remaining_below_6 = remaining < 6;
                                        if (remaining_below_3 != 0) {
                                            count_at_step = 4;
                                        } else {
                                            count_at_step = ((-remaining_below_6) & 3) | 2;
                                        }
                                        result = 0;
                                        if (nm::ref<s32>(kCountOutClockSec) == count_at_step) {
                                            native::ringstage_count_out(3);
                                            result = 0;
                                        }
                                    }
                                }
                            }
                        }
                    } else {
                        native::ringstage_count_out(1);
                        result = 0;
                    }
                } else {
                    result = 0;
                }
            }
        } else {
            result = 0;
            if (arg0 == 0) {
                s32 count_out_kind = nm::count_out_kind();
                nm::ref<u8>(nm::addr::match_scene_bits) = 0U;
                if (count_out_kind != 0) {
                    nm::ref<u8>(nm::addr::match_scene_bits) = 1U;
                }
                native::ringstage_count_out(1);
                result = 0;
            }
        }
    } else {
        native::sh_set_clock(P<void>(kCountOutClock), 0, 0);
        s32 kind_offset = (s32)nm::count_out_kind() * 4;
        s32 count_length = nm::ref<s32>(kCountOutLengths + (u32)kind_offset);
        s32 scene_bits = nm::ref<u8>(nm::addr::match_scene_bits);
        nm::ref<s32>(nm::addr::teams_count_shown_flag) = 0;
        s32 scene_bits_cleared = scene_bits & 0xFD;
        nm::ref<u8>(nm::addr::match_scene_bits) = (u8)scene_bits_cleared;
        nm::ref<s32>(nm::addr::taking_part_count) = count_length;
        native::awa_hide_count_out_number();
        result = 0;
    }
    return result;
}

// Places a wrestler's shadow through the ring-and-stage hook and, in venue mode 3, steps his model's fade.
void ringstage_place_shadow(s32 arg0, s32 arg1, s32 arg2) {
    s32 model_offset;
    s32 slot_x2;
    s32 slot_shifted;

    s32 slot = (s32)(s16)arg0;
    s32 bones = (s32)(nm::addr::model_slot_extra_bones + (u32)(slot * 0x1130));
    rs::shadow_call(bones, slot, arg1, arg2);   // (ringstage: shadow placement with the ground he's lifted by)
    native::gameplay_scene_world_matrices(bones);
    s32 slot_x4 = slot * 4;
    if ((nm::venue_mode() == 3) && (model_offset = slot * 0x270, slot_x2 = slot * 2, ((nm::ref<u8>(nm::addr::model_slot_flags + (u32)model_offset) & 4) != 0))) {
        s32 fade_frames = nm::ref<u16>(nm::addr::model_slot_fade_frames_b + (u32)slot_x2);
        if (fade_frames == 0) {
            // Fade level moves by its rate and clamps at 0 or 1, clearing the fading flag at either end.
            f32 fade_level = nm::ref<f32>(nm::addr::model_slot_fade_level + (u32)slot_x4) + nm::ref<f32>(nm::addr::model_slot_fade_rate + (u32)slot_x4);
            nm::ref<f32>(nm::addr::model_slot_fade_level + (u32)slot_x4) = fade_level;
            if (nm::ref<f32>(nm::addr::model_slot_fade_rate + (u32)slot_x4) > 0.0f) {
                slot_shifted = arg0 << 0x10;
                if (fade_level >= 1.0f) {
                    nm::ref<f32>(nm::addr::model_slot_fade_level + (u32)slot_x4) = 1.0f;
                    nm::ref<s8>(nm::addr::model_slot_flags + (u32)model_offset) = (s8)(nm::ref<u8>(nm::addr::model_slot_flags + (u32)model_offset) & 0xFB);
                    slot_shifted = arg0 << 0x10;
                }
            } else {
                slot_shifted = arg0 << 0x10;
                if (fade_level <= 0.0f) {
                    nm::ref<f32>(nm::addr::model_slot_fade_level + (u32)slot_x4) = 0.0f;
                    nm::ref<s8>(nm::addr::model_slot_flags + (u32)model_offset) = (s8)(nm::ref<u8>(nm::addr::model_slot_flags + (u32)model_offset) & 0xFB);
                    slot_shifted = arg0 << 0x10;
                }
            }
            s32 fade_slot = slot_shifted >> 0x10;
            s32 fade_arg = nm::ref<s32>(nm::addr::model_slot_fade_level + (u32)(fade_slot * 4));
            s32 fade_slot_x2 = fade_slot * 2;
            s32 fade_word = nm::ref<u16>(nm::addr::model_slot_fade_frames_a + (u32)fade_slot_x2);
            nm::ref<u16>(nm::addr::model_slot_fade_frames_b + (u32)fade_slot_x2) = (u16)fade_word;
            native::pmc_morph_part_points(fade_slot, P<void>(nm::addr::model_slot_head_part + (u32)(fade_slot * 0x5B0)), nm_arg<f32>(fade_arg));
            return;
        }
        nm::ref<u16>(nm::addr::model_slot_fade_frames_b + (u32)slot_x2) = (u16)(fade_frames - 1);
    }
}

// One frame of the match scene: camera, then each entrant's model, shadow and lighting vector, then the
// shared end-of-frame work. Shadows sit on the ground the wrestler is lifted by.
void ringstage_match_frame(s32 arg0) {
    constexpr u32 kMatchLightStrength = nm::addr::special_shot_eye_heights + 0x4Au;
    constexpr u32 kMatchLightBase = nm::addr::special_shot_eye_heights + 0x4Bu;
    constexpr u32 kMatchCameraBufferIndex = nm::addr::special_shot_eye_heights + 0x4Cu;
    constexpr u32 kMatchFrameCounter = nm::addr::special_shot_eye_heights + 0x50u;
    constexpr u32 kShotHeightScaleF64 = nm::addr::f64_5_2 + 0x8u;
    constexpr u32 kSlotBoneWorldZ = nm::addr::slot_bone_world_y + 4u;

    u32 slot_count = (u32)nm_slot_count();
    s32 pass = (s32)(s16)arg0;
    nm::ref<s8>(nm::addr::anim_stream_pause_flag) = (s8)native::sh_scene_word_bit_1_set();
    rs::camera_step(pass);   // (ringstage: the ring's camera and the stage area's)
    const auto& final_cam = nm::state::tier1().camera_mode.final_cam;
    s32 eye_x_bits = __builtin_bit_cast(s32, final_cam[0]);
    s32 camera_index = nm::ref<s32>(kMatchCameraBufferIndex);
    f32 shot_height_offset = nm::ref<f32>(nm::addr::camera_shot_height_offset);
    f64 height_scale = nm::ref<f64>(kShotHeightScaleF64);
    s32 eye_y_bits = __builtin_bit_cast(s32, final_cam[1]);
    s32 eye_z_bits = __builtin_bit_cast(s32, final_cam[2]);
    s32 target_x_bits = __builtin_bit_cast(s32, final_cam[3]);
    s32 target_y_bits = __builtin_bit_cast(s32, final_cam[4]);
    native::cam_set_view_rolled_plain(
        (s32)(nm::addr::match_area_camera_0 + (u32)(camera_index * 8)),
        __builtin_bit_cast(s32, lift_plain((f32)((f64)shot_height_offset * height_scale))),
        eye_x_bits,
        eye_y_bits,
        eye_z_bits,
        target_x_bits,
        target_y_bits,
        __builtin_bit_cast(s32, final_cam[5]));
    native::phys_build_ring_side_table();
    s32 drawn_count = 0;
    if (pass == 0) {
        native::core_update_venue();
    }
    s32 slot = 0;
    s32 bones = (s32)nm::addr::model_slot_bones;
    s32 height_offset = 0;
    P<s16> entrant = nm::ptr<s16>(nm::addr::match_slot_entrants);
    do {
        if (*entrant >= 0) {
            s32 slot_s16 = (s32)(s16)slot;
            native::skel_visible(slot_s16);
            // Shadow height: the mapped ground, or the game's own lookup when far from the ring.
            f32 ground_lift = 0.0f;
            if (rs::on_map(slot)) {   // (ringstage: the ground he's lifted by)
                ground_lift = rs::lift_of_slot(slot);
            } else if (nm::ref<f32>(kSlotBoneWorldZ + (u32)height_offset) > 800.0f) {
                ground_lift = native::ringstage_floor_height(slot);
            }
            native::ringstage_place_shadow(slot_s16, 0x42B40000, __builtin_bit_cast(s32, lift_plain(ground_lift)));
            s32 men_in_match = nm::ref<s16>(nm::addr::men_in_match);
            u32 frame_counter = nm::ref<u32>(kMatchFrameCounter);
            // One man per frame, in rotation, gets his lighting vector refreshed.
            LIFT_DIVU_CHECK(men_in_match);
            if (LIFT_REMU(frame_counter, (u32)men_in_match) == (u32)drawn_count) {
                s32 vector_arg_a = nm::ref<u8>(kMatchLightStrength);
                s32 vector_arg_b = nm::ref<u8>(kMatchLightBase);
                native::cam_light_bone_tree(bones, P<void>(nm::addr::match_camera_start_vector), vector_arg_a, vector_arg_b);
            }
            drawn_count += 1;
        }
        bones += 0x1810;
        height_offset += 0xB24;
        slot += 1;
        entrant += 2;
    } while ((u32)slot < slot_count);
    if (((arg0 << 0x10) == 0) && ((nm::ref<s8>(nm::addr::anim_stream_pause_flag) == 0) || (native::wr_match_scene_bit_18() != 0))) {
        native::cfg_update_match_object_models();
    }
    native::glc_update_rumble((s32)(s16)(arg0 | static_cast<u16>(nm::result_up())));
    native::pmc_compute_draw_object_depths();
    native::ssd_sort_draw_items(1);
    native::sls_update_match_hud((s32)(s16)arg0);
    native::pmc_draw_name_boxes();
    native::hands_frame();
    native::caa_update_slot_loading();
    native::misc_hand_frame_to_graphics_thread((s32)(nm::addr::match_area_camera_0 + (u32)(nm::ref<s32>(kMatchCameraBufferIndex) * 8)));
    // Swap camera buffers and count the frame.
    u32 frame_counter_now = nm::ref<u32>(kMatchFrameCounter);
    nm::ref<s32>(kMatchCameraBufferIndex) = nm::ref<s32>(kMatchCameraBufferIndex) ^ 1;
    nm::ref<u32>(kMatchFrameCounter) = frame_counter_now + 1u;
}

// Decides what a running wrestler does on reaching a wall, rope, corner or door this step. Returns 1 when a
// new state was chosen (or the step is otherwise handled) and 0 to keep running. arg0 = step record.
s32 ringstage_running_wall_step(P<void> arg0, s32 arg1) {
    using nm::view::StepContextView;
    using nm::view::WallRecordView;
    using nm::view::WrestlerView;
    constexpr u32 kWallCosThresholdF64 = nm::addr::f64_minus_0p642787609_2 + 0x8u;
    constexpr u32 kCornerReachF64 = nm::addr::f64_minus_0p642787609_2 + 0x10u;
    constexpr u32 kApronCosThresholdF64 = nm::addr::f64_minus_0p642787609_2 + 0x18u;
    constexpr u32 kWallCornerPoints = nm::addr::fixed_spot_alt_z + 0x28u;

    s32 saved_x_bits;
    s32 saved_y_bits;
    s32 saved_z_bits;
    s32 rope_state;
    s32 rebound_state;
    u32 run_flags;

    const StepContextView step(arg0);
    const WrestlerView wrestler(step.his_record());
    const s32 wrestler_addr = (s32)wrestler.addr();
    const s32 wall_probe = (s32)(wrestler.addr() + 0x288u);
    native::qcs_move_wrestler_by(wrestler_addr, wall_probe);
    s32 y_bits = wrestler.y_bits();
    s32 z_bits = wrestler.z_bits();
    saved_x_bits = wrestler.x_bits();
    saved_y_bits = y_bits;
    saved_z_bits = z_bits;
    s32 match_over = native::pmc_match_play_on_hold();
    // Shared ending of several branches: drop to state 3 and report the step as handled.
    const auto settle_to_stand = [&]() -> s32 {
        native::wh_change_state(wrestler_addr, 3);
        wrestler.phase() = 3;
        return 1;
    };
    if (match_over != 0) {
        return settle_to_stand();
    }
    if (native::gwm_resolve_running_contact(wrestler_addr, arg1, (s32)step.controls_held()) != 0) {
        return 1;
    }
    s32 wall_hit_result = native::eng_push_out_of_walls(wrestler_addr, 0x3F800000, 0, 2);
    s32 wall_hit = wall_hit_result & 0xFFFF;
    // Contact straight ahead (only when arg1 is 1).
    bool run_flags_stale = true;
    if ((wall_hit != 0) && (arg1 == 1)) {
        run_flags = wrestler.run_flags();
        if (run_flags & 1) {
            if (run_flags & 0x20) {
                const WallRecordView hit_wall(wrestler.nearest_wall());
                f32 wall_distance = native::math_vec3_cos_between(nm_arg<P<void>>(wall_probe), hit_wall.field_ptr<void>(nm::field::WallRecord::normal_x));
                if ((f64)wall_distance < nm::ref<f64>(kWallCosThresholdF64)) {
                    if ((WallRecordView(wrestler.nearest_wall()).flags() & 0x200) && (wrestler.control_flags() & 0x10)) {
                        if (!rs::door_open(wrestler.addr())) {   // (ringstage: the game's own bounce, as at a wall)
                            native::wh_change_state(wrestler_addr, 0x15);
                            return 1;
                        }
                        s32 door_result = native::ringstage_area_change(wrestler.ptr(), 0);
                        if (door_result != 0) {
                            s32 restore_x_bits = saved_x_bits;
                            s32 restore_y_bits = saved_y_bits;
                            s32 restore_z_bits = saved_z_bits;
                            wrestler.x_bits() = restore_x_bits;
                            wrestler.y_bits() = restore_y_bits;
                            wrestler.z_bits() = restore_z_bits;
                            return 1;
                        }
                    }
                    // The kind of wall decides the reaction.
                    const WallRecordView nearest_wall(wrestler.nearest_wall());
                    s32 wall_kind_bits = nearest_wall.kind();
                    if (wall_kind_bits & 0x30F8) {
                        s32 wall_flags = nearest_wall.flags();
                        if (wall_flags & 1) {
                            // Close to a corner point: state 0x16; otherwise the plain bounce, state 0x15.
                            s32 corner_tries = 0;
                            if (wall_kind_bits & 0x10) {
                                f64 corner_reach = nm::ref<f64>(kCornerReachF64);
                                s32 corner_point = (s32)kWallCornerPoints;
                                for (;;) {
                                    corner_tries += 1;
                                    if ((f64)native::math_distance_xz((s32)(wrestler.addr() + 0x120u), corner_point) < corner_reach) {
                                        break;
                                    }
                                    corner_point += 0xC;
                                    if (corner_tries >= 4) {
                                        native::wh_change_state(wrestler_addr, 0x15);
                                        return 1;
                                    }
                                }
                                native::wh_change_state(wrestler_addr, 0x16);
                                return 1;
                            }
                            native::wh_change_state(wrestler_addr, 0x15);
                            return 1;
                        }
                        if (wall_flags & 2) {
                            native::wrs_set_current_move(wrestler.ptr(), 0x5C);
                            native::wh_copy_move_to_other(wrestler.ptr(), wrestler.ptr());
                            wrestler.reversal_flags() = 0;
                            wrestler.hit_flags() = 0x08000000;
                            s32 cage_state = 0x35;
                            if (native::core_chance_in_1000(0x1F4) != 0) {
                                cage_state = 0x2D;
                            }
                            native::wh_change_state(wrestler_addr, cage_state);
                            return 1;
                        }
                        if (wall_flags & 0x400) {
                            native::wh_change_state(wrestler_addr, 0xC1);
                            wrestler.state_counter() = (u16)(wrestler.state_counter() | 1);
                            return 1;
                        }
                        if (wall_flags & crowd_brawl::kWallCrowdPeople) {
                            // Native In-Crowd Fighting: Irish-whipped into a crowd section -> stop just before impact
                            // and stumble (like front of ring steps).
                            const f32 cnx = nearest_wall.normal_x();
                            const f32 cnz = nearest_wall.normal_z();
                            wrestler.x() = wrestler.x() + cnx * 10.0f;
                            wrestler.z() = wrestler.z() + cnz * 10.0f;
                            wrestler.run_flags() = 0u;
                            native::wh_change_state(wrestler_addr, 0x33);  // state 51: stagger & recover (0x3112 -> 0x3113)
                            return 1;
                        }
                        return settle_to_stand();
                    }
                    if (wall_kind_bits & 2) {
                        if (((s32)wrestler.word_84() & 0x180) == 0x180) {
                            s32 anim_frame = wrestler.anim_frame();
                            wrestler.hit_flags() = 0x02000000;
                            if (anim_frame < 0x14) {
                                s32 can_climb = native::phys_at_ropes_back_square(wrestler.ptr());
                                if (can_climb != 0) {
                                    if (nm::match_flags() & 0x10000) {
                                        native::wrs_set_current_move(wrestler.ptr(), 0x5C);
                                        native::wh_copy_move_to_other(wrestler.ptr(), wrestler.ptr());
                                        wrestler.reversal_flags() = 0;
                                        wrestler.hit_flags() = 0x08000000;
                                        rope_state = 0x35;
                                        if (native::core_chance_in_1000(0x1F4) != 0) {
                                            rope_state = 0x2D;
                                        }
                                    } else {
                                        rope_state = 0x70;
                                    }
                                    native::wh_change_state(wrestler_addr, rope_state);
                                    return 1;
                                }
                            }
                        }
                        native::wh_change_state(wrestler_addr, 4);
                        return 1;
                    }
                }
            } else {
                const WallRecordView apron_wall(wrestler.nearest_wall());
                f32 apron_distance = native::math_vec3_cos_between(nm_arg<P<void>>(wall_probe), apron_wall.field_ptr<void>(nm::field::WallRecord::normal_x));
                if ((f64)apron_distance < nm::ref<f64>(kApronCosThresholdF64)) {
                    s32 apron_kind_bits = WallRecordView(wrestler.nearest_wall()).kind();
                    if (apron_kind_bits & 2) {
                        native::wh_change_state(wrestler_addr, 4);
                        return 1;
                    }
                    if (apron_kind_bits & 4) {
                        s32 grabbed_move = native::gcf_pick_turnbuckle_move(wrestler.ptr(), P<void>(step.target_record()));
                        if ((grabbed_move != 0) && (step.controls_held() & 4)) {
                            s32 corner = wrestler.zone_index();
                            wrestler.flags_8a() = (u16)(wrestler.flags_8a() & 0xFFFB);
                            s32 turn_side = native::ctrl_apron_stick_direction(wrestler.ptr(), wall_hit);
                            if (turn_side == arg1) {
                                corner = (corner - 1) & 3;
                                wrestler.flags_8a() = (u16)(wrestler.flags_8a() | 4);
                            }
                            wrestler.corner() = (s16)corner;
                            s32 can_start = game::group_free_of_blocking_states(wrestler.ptr());
                            if (can_start != 0) {
                                s32 flags_8a = wrestler.flags_8a();
                                wrestler.move_index() = (s16)grabbed_move;
                                wrestler.flags_8a() = (u16)(flags_8a | 0x1000);
                                native::wh_change_state(wrestler_addr, 0xA);
                                return 1;
                            }
                        }
                    }
                    s32 handled = native::gam_try_object_wall_action(arg0);
                    if (handled != 0) {
                        return 1;
                    }
                    return settle_to_stand();
                }
            }
        } else {
            run_flags_stale = false;
        }
    }
    // Side contact next; the run flags are re-read unless they were read just above.
    if (run_flags_stale) {
        run_flags = wrestler.run_flags();
    }
    if (!(run_flags & 8)) {
        return 0;
    }
    s32 body_position = (s32)(wrestler.addr() + 0x120u);
    if (!(run_flags & 0x20)) {
        s32 near_corner = native::agm_ring_corner_near(body_position, 2);
        body_position = (s32)(wrestler.addr() + 0x120u);
        if ((near_corner != -1) && (near_corner == wrestler.corner())) {
            s32 can_start_corner = game::group_free_of_blocking_states(wrestler.ptr());
            if (can_start_corner != 0) {
                if (step.taunt_input() != 0) {
                    if (!(wrestler.held_flags() & 1)) {
                        native::wh_change_state(wrestler_addr, 0x1C);
                        return 1;
                    }
                    return settle_to_stand();
                }
                body_position = (s32)(wrestler.addr() + 0x120u);
                if (step.controls_held() & 4) {
                    P<void> grab_arg = step.target_record();
                    s32 corner_move = native::gcf_pick_turnbuckle_move(wrestler.ptr(), grab_arg);
                    if (corner_move != 0) {
                        wrestler.move_index() = (s16)corner_move;
                        native::wh_change_state(wrestler_addr, 0xA);
                        return 1;
                    }
                    body_position = (s32)(wrestler.addr() + 0x120u);
                }
            } else {
                body_position = (s32)(wrestler.addr() + 0x120u);
            }
        }
    }
    // Rebound states by run flags.
    s32 wall_side = native::agm_ring_corner_near(body_position, 0);
    if (wall_side == -1) {
        return 0;
    }
    if (wrestler.run_flags() & 0xA0) {
        s32 run_flags_now = wrestler.run_flags();
        wrestler.corner() = (s16)wall_side;
        if (run_flags_now & 0x400) {
            rebound_state = 0x19;
            native::wh_change_state(wrestler_addr, rebound_state);
            return 1;
        }
        rebound_state = 0x1A;
        if (!(run_flags_now & 0x800)) {
            s32 can_start_rebound = game::group_free_of_blocking_states(wrestler.ptr());
            rebound_state = 0x18;
            if (can_start_rebound != 0) {
                wrestler.flags_8a() = (u16)(wrestler.flags_8a() & 0xFFFE);
                native::wh_change_state(wrestler_addr, rebound_state);
                return 1;
            }
            return settle_to_stand();
        }
        native::wh_change_state(wrestler_addr, rebound_state);
        return 1;
    }
    if (wall_side != wrestler.corner()) {
        return 0;
    }
    return settle_to_stand();
}

// CPU decision to head back to the ring during a count-out. Returns 1 after choosing plan 0x21 or 0x22.
s32 ringstage_ai_back_to_ring(void) {
    using nm::view::AiRecordView;
    using nm::view::S8TripleView;
    using nm::view::WrestlerView;
    constexpr u32 kBackToRingDistKind1F64 = nm::addr::f64_170_10 + 0x8u;
    constexpr u32 kBackToRingDistKind2F64 = nm::addr::f64_170_10 + 0x10u;
    constexpr u32 kBackToRingTimeLimitsDefault = nm::addr::apron_retreat_chances + 0xCu;
    constexpr u32 kBackToRingTimeLimitsRule4000 = nm::addr::apron_retreat_chances + 0x1Cu;

    s32 plan;
    S8TripleView limit_entry;

    const WrestlerView self(nm::ref<P<void>>(nm::addr::ai_wrestler_now));
    s32 result = 0;
    if (self.control_flags() & 0x10) {
        result = 0;
        if (rs::ai_area() < 0xA) {   // (ringstage: the area as he is to see it)
            result = 0;
            if (self.area_bits() & 4) {
                result = 0;
                if (!(self.match_flags() & 1)) {
                    // The rule differs by count-out kind (0, 1 or 2).
                    s32 count_out_kind = nm::count_out_kind();
                    if (count_out_kind != 1) {
                        if (count_out_kind >= 2) {
                            if (count_out_kind != 2) {
                                return 0;
                            }
                            // Kind 2: compare the remaining count with this personality's margin, then roll.
                            s32 remaining_b = nm::ref<s32>(nm::addr::taking_part_count);
                            s32 margin_b = remaining_b - (nm::ref<s16>(nm::addr::ai_outside_plan_36_men_limits_2 + (u32)((s32)nm::ref<s8>(nm::addr::ai_personality) * 2)) - 1);
                            if (margin_b >= 5) {
                                return 0;
                            }
                            if (margin_b <= 0) {
                                margin_b = 1;
                            }
                            plan = 0x22;
                            if (remaining_b >= 3) {
                                LIFT_DIV_CHECK(0x3E8, margin_b);
                                s32 roll_b = native::core_chance_in_1000(LIFT_DIV(0x3E8, margin_b));
                                if (roll_b == 0) {
                                    return 0;
                                }
                                plan = 0x22;
                                if (!(nm::ref<f64>(kBackToRingDistKind2F64) < (f64)nm::ref<f32>(nm::addr::ai_own_z))) {
                                    plan = 0x21;
                                    if (native::core_chance_in_1000(0x1F4) == 0) {
                                        plan = 0x22;
                                    }
                                }
                            }
                            native::ai_set_plan(plan);
                            result = 1;
                            return result;
                        }
                        if (count_out_kind != 0) {
                            return 0;
                        }
                        if (!(AiRecordView(nm::ref<P<void>>(nm::addr::ai_record_now)).place_bits() & 0x100) || (result = 0, ((self.meter_flags() & 4) == 0))) {
                            // Kind 0: compare this slot's clock with the personality's time limit (minutes, seconds).
                            if (nm::match_rules() & 0x4000) {
                                limit_entry = S8TripleView(kBackToRingTimeLimitsRule4000 + (u32)((s32)nm::ref<s8>(nm::addr::ai_personality) * 3));
                            } else {
                                limit_entry = S8TripleView(kBackToRingTimeLimitsDefault + (u32)((s32)nm::ref<s8>(nm::addr::ai_personality) * 3));
                            }
                            s32 clock_offset = WrestlerView(nm::ref<P<void>>(nm::addr::ai_wrestler_now)).slot() * 3;
                            const nm::view::SlotClockView slot_clock(nm::addr::slot_clocks + (u32)clock_offset);
                            s32 time_margin = (static_cast<s8>(static_cast<u8>(slot_clock.seconds())) - limit_entry.v1()) +
                                              ((static_cast<s8>(static_cast<u8>(slot_clock.minutes())) - limit_entry.v0()) * 0x3C);
                            result = 0;
                            if (time_margin >= -9) {
                                s32 roll_time = native::core_chance_in_1000((time_margin * 0x32) + 0x1F4);
                                result = 0;
                                if (roll_time != 0) {
                                    s32 roll_range = 0x1F4;
                                    if (AiRecordView(nm::ref<P<void>>(nm::addr::ai_record_now)).place_bits() & 0x100) {
                                        roll_range = 0x3E8;
                                    }
                                    plan = 0x22;
                                    if (native::core_chance_in_1000(roll_range) != 0) {
                                        plan = 0x21;
                                    }
                                    native::ai_set_plan(plan);
                                    result = 1;
                                    return result;
                                }
                            }
                        }
                        return result;
                    }
                    // Kind 1: the same as kind 2 with its own margin table and distance constant.
                    s32 remaining_a = nm::ref<s32>(nm::addr::taking_part_count);
                    s32 margin_a = remaining_a - (nm::ref<s16>(nm::addr::ai_outside_plan_36_men_limits + (u32)((s32)nm::ref<s8>(nm::addr::ai_personality) * 2)) - 1);
                    if (margin_a >= 5) {
                        return 0;
                    }
                    if (margin_a <= 0) {
                        margin_a = 1;
                    }
                    plan = 0x22;
                    if (remaining_a >= 3) {
                        LIFT_DIV_CHECK(0x3E8, margin_a);
                        s32 roll_a = native::core_chance_in_1000(LIFT_DIV(0x3E8, margin_a));
                        if (roll_a == 0) {
                            return 0;
                        }
                        plan = 0x22;
                        if (!(nm::ref<f64>(kBackToRingDistKind1F64) < (f64)nm::ref<f32>(nm::addr::ai_own_z))) {
                            plan = 0x21;
                            if (native::core_chance_in_1000(0x1F4) == 0) {
                                plan = 0x22;
                            }
                        }
                    }
                    native::ai_set_plan(plan);
                    result = 1;
                    return result;
                }
            }
        }
    }
    return result;
}

// Picking something up: with empty hands, takes the first free object within reach and at a usable height;
// with an object already in hand, switches to the state that matches it. Returns 1 or 0.
s32 ringstage_weapon_pull(P<void> arg0) {
    using nm::view::MatchObjectView;
    using nm::view::StepContextView;
    using nm::view::WrestlerView;
    constexpr u32 kWeaponReachLimitF64 = nm::addr::f64_0p03333333333333333 + 0x8u;
    constexpr u32 kWeaponTallDropF64 = nm::addr::f64_0p03333333333333333 + 0x10u;
    constexpr u32 kWeaponHeightLowF64 = nm::addr::f64_0p03333333333333333 + 0x18u;
    constexpr u32 kWeaponHeightHighF64 = nm::addr::f64_0p03333333333333333 + 0x20u;

    s32 new_state;
    P<void> wrestler_for_state;

    const StepContextView step(arg0);
    const WrestlerView wrestler(step.his_record());
    s32 area_bit1 = (s32)wrestler.area_bits() & 2;
    if (area_bit1 == 0) {
        s32 holding_bit = (s32)wrestler.held_flags() & 1;
        if (holding_bit == 0) {
            nm::ObjectDistanceEntry nearby_list[8]{};
            native::rom_list_objects_by_distance_native((s32)(wrestler.addr() + 0xFCu), nearby_list);
            if (nearby_list[0].index != -1) {
                // Walk the (object, distance) pairs from the search until the -1 end mark.
                f64 reach_limit = nm::ref<f64>(kWeaponReachLimitF64);
                f64 tall_object_drop = nm::ref<f64>(kWeaponTallDropF64);
                f64 height_low = nm::ref<f64>(kWeaponHeightLowF64);
                f64 height_high = nm::ref<f64>(kWeaponHeightHighF64);
                for (s32 idx = 0; nearby_list[idx].index != -1; ++idx) {
                    f32 entry_distance = nearby_list[idx].distance;
                    if ((f64)entry_distance < reach_limit) {
                        s32 object_index = nearby_list[idx].index;
                        const MatchObjectView object(nm::addr::match_objects + (u32)(object_index * 0xB4));
                        s32 object_flags = object.flags();
                        f32 object_y = object.y();
                        if ((object_flags & 0x100) != 0) {
                            object_y = (f32)((f64)object_y - tall_object_drop);
                        }
                        const WrestlerView wrestler_now(step.his_record());
                        // Object height above the wrestler's real (lifted) height.
                        f64 height_gap = (f64)(object_y - (f32)(wrestler_now.y() + rs::lift_of(wrestler_now.addr())));
                        if ((height_low < height_gap) && (height_gap < height_high) && ((s32)object.climber_side_0() == -1)) {
                            s32 last_holder = object.climber_side_1();
                            if (last_holder == -1) {
                                wrestler_now.ladder() = object_index;
                                wrestler_for_state = step.his_record();
                                new_state = 0x8C;
                                native::ama_set_wrestler_state(wrestler_for_state, new_state);
                                return 1;
                            }
                        }
                    }
                }
            }
            return 0;
        } else {
            s32 held_kind = native::pmc_held_weapon_kind(wrestler.ptr());
            wrestler_for_state = step.his_record();
            s32 state_bits = (-(s32)(held_kind != 3)) & 0x8F;
            new_state = state_bits | 0x8D;
            native::ama_set_wrestler_state(wrestler_for_state, new_state);
            return 1;
        }
    } else {
        return 0;
    }
}

// A thrown object's hit check (arg0 = object index). A wrestler is hit high, middle or low by the height
// difference; anything else makes the object bounce back with damped speed.
s32 ringstage_thrown_object_hits(s32 arg0) {
    using nm::view::MatchObjectView;
    using nm::view::WrestlerView;
    constexpr u32 kThrownHighHitGapF64 = nm::addr::f64_wall_push_damp + 0x8u;
    constexpr u32 kThrownMidHitGapF64 = nm::addr::f64_wall_push_damp + 0x10u;
    constexpr u32 kThrownBounceDampF64 = nm::addr::f64_wall_push_damp + 0x18u;
    constexpr u32 kThrownSpinScaleF64 = nm::addr::f64_wall_push_damp + 0x20u;
    constexpr u32 kThrownBounceBaseF64 = nm::addr::f64_wall_push_damp + 0x28u;

    s32 hit_height;

    const WrestlerView wrestlers(nm::addr::wrestler_records);
    const MatchObjectView object(nm::addr::match_objects + (u32)(arg0 * 0xB4));
    s32 thrower_slot = object.last_holder();
    s32 hit_target = native::gla_find_strike_target(wrestlers[thrower_slot].ptr(), arg0, 0x18);
    if (hit_target != -1) {
        s32 hit_a_wrestler = hit_target < 0x64;
        if (hit_target != (s32)object.link_10()) {
            object.link_10() = hit_target;
            if (hit_a_wrestler != 0) {
                s32 holder_slot = object.last_holder();
                // Hit a wrestler: record the owner, move and hit height on the victim.
                const WrestlerView victim = wrestlers[hit_target];
                victim.taken_move_306() = 0U;
                victim.taken_move_owner() = (u8)holder_slot;
                s32 kind_x5 = (s32)object.kind() * 5;
                victim.taken_move_index() = (u16)(kind_x5 + 0x6F);
                s32 move_index = (s16)(u16)victim.taken_move_index();
                victim.taken_move() = 0U;
                victim.taken_move_variant() = 0U;
                nm::state::copy_taken_move_record(nm::addr::match_move_records + (u32)(move_index * 0x24), victim.addr());
                // Hit height from the object's y against the victim's real height: 0 high, 2 middle, 3 low.
                f32 object_y = object.y();
                f32 victim_y = victim.y() + rs::lift_of(victim.addr());   // (ringstage: his real height)
                f64 high_hit_gap = nm::ref<f64>(kThrownHighHitGapF64);
                f64 height_gap = (f64)(object_y - victim_y);
                if (high_hit_gap < height_gap) {
                    hit_height = 0;
                } else {
                    f64 mid_hit_gap = nm::ref<f64>(kThrownMidHitGapF64);
                    hit_height = 3;
                    if (mid_hit_gap < height_gap) {
                        hit_height = 2;
                    }
                }
                victim.thrown_hit_height() = (s8)hit_height;
                s32 attacker_slot = object.last_holder();
                native::glb_apply_strike_to_target(wrestlers[attacker_slot].ptr(), hit_target, 0x100000);
                if ((s32)victim.state() != 0x90) {
                    native::wr_play_object_sound(nm_arg<u32>(hit_target), arg0, 1);
                    return 0;
                } else {
                    if ((s32)victim.thrown_hit_height() == 3) {
                        s32 flags_cleared = (s32)object.flags() & 0xFF7F;
                        object.flags() = (u16)(flags_cleared | 0x20);
                        return 0;
                    }
                    s32 object_kind = object.kind();
                    object.held_by() = hit_target;
                    object.last_holder() = hit_target;
                    object.flags() = 0U;
                    s32 held_flags = victim.held_flags();
                    s32 kind_hold_bit = nm::ref<u8>(nm::addr::object_kind_wrestler_flags + (u32)object_kind);
                    victim.ladder() = arg0;
                    victim.held_flags() = (u8)(held_flags | kind_hold_bit);
                    return 1;
                }
            } else {
                // Hit something else: bounce off, keep the contact point, damp and reverse the speed.
                native::wr_play_object_sound(0u, arg0, 1);
                s32 bounce_angle = native::math_angle_to((s32)(object.addr() + 0x44u), (s32)(nm::addr::match_object_x_by_target + (u32)(hit_target * 0xB4)));
                const nm::Vec3f bounce_vector = native::math_vector_from_angle_native(bounce_angle, 1.0f);
                native::gwm_knock_match_object_vec(hit_target - 0x64, 9u, bounce_vector, 0);
                s32 flags_cleared_b = (s32)object.flags() & 0xFF7F;
                object.flags() = (u16)(flags_cleared_b | 0x10);
                s32 x_bits = object.x_i();
                f32 y_value = object.y();
                s32 z_bits = object.z_i();
                object.kept_x_i() = x_bits;
                object.kept_y_i() = __builtin_bit_cast(s32, lift_plain(y_value));
                object.kept_z_i() = z_bits;
                f64 bounce_damping = nm::ref<f64>(kThrownBounceDampF64);
                f32 velocity_z = object.velocity_z();
                object.velocity_x() = (f32)((f64)object.velocity_x() * bounce_damping);
                f32 velocity_x_damped = object.velocity_x();
                f64 spin_scale = nm::ref<f64>(kThrownSpinScaleF64);
                object.velocity_z() = (f32)((f64)velocity_z * bounce_damping);
                f32 velocity_z_damped = object.velocity_z();
                object.gravity() = (f32)-((f64)velocity_x_damped * spin_scale);
                object.unknown_84() = (f32)-((f64)velocity_z_damped * spin_scale);
                s32 random_word = native::math_random_0_to_999();
                f64 bounce_base = nm::ref<f64>(kThrownBounceBaseF64);
                s32 random_0_6 = random_word % 7;
                object.unknown_80() = -1.75f;
                object.velocity_y() = (f32)((f64)random_0_6 + bounce_base);
                return 0;
            }
        } else {
            return 0;
        }
    } else {
        return 0;
    }
}

}  // namespace native
