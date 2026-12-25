// native_ringstage_cpu.inc -- native copy of CPU step with ringstage AI hooks.
// Derived from the proved converted original, inserting rs::ai_think_step()
// and rs::ai_after_step() around the stock AI plan dispatch.

namespace native {

// One CPU-opponent step for wrestler slot arg0: refreshes the opponent's situation record (target, distances,
// headings, stamina estimates, corner distances), lets the ring-and-stage hooks adjust it, applies the stall and
// idle timers, and finally runs the handler of the current plan.
static void ringstage_cpu_step_body(s32 arg0) {
    using nm::view::AiRecordView;
    using nm::view::MatchInfoView;
    using nm::view::Vec3iView;
    using nm::view::WrestlerView;
    constexpr u32 kAiTauntListPersonal = nm::addr::ai_skill_chances + 0x14u;
    constexpr u32 kAiTauntListDefault = nm::addr::ai_skill_chances + 0x28u;
    constexpr u32 kAiPlanHandlerTable = nm::addr::ai_ladder_match_action_chances + 0x10u;
    constexpr u32 kAiReachBiasF64 = nm::addr::f64_308 + 0x8u;
    constexpr u32 kCpuRememberedPlans = nm::addr::cpu_same_plan_timers - 0x40u;

    s32 more_corners;
    s32 match_flag_bit20;
    s32 record_for_plan_check;
    s32 record_for_plan_range;
    s32 plan_from_41;
    s32 plan_is_41_or_42;
    s32 record_for_plan_d;
    s32 plan_below_71;
    s32 plan_below_6f;
    s32 area_bit1;
    s32 current_plan;
    s32 plan_request;
    u32 area_bits;

    // Publish this wrestler, his target and partner, and his CPU record as the 'current' globals.
    s32 slot = (s32)(s8)arg0;
    s32 slot_cap = nm_slot_count();
    if (slot_cap < 1 || slot_cap > nm::consts::Slots::kMaxWideSlots) slot_cap = nm::consts::Slots::kStockSlotCount;
    s32 wrestler = (s32)(nm::addr::wrestler_records + (u32)(slot * 0x358));
    WrestlerView wrestler_view(wrestler);
    s32 target_slot = wrestler_view.target_slot();
    // Guard against out-of-range or uninitialized target slots (e.g. odd ring-size Royal Rumble):
    // re-aim to a valid active opponent slot with an initialized match_info record.
    auto valid_slot = [&](s32 s) -> bool {
        if (s < 0 || s >= slot_cap) return false;
        const WrestlerView wv(nm::addr::wrestler_records + (u32)(s * 0x358));
        return static_cast<P<void>>(wv.match_info()).a != 0u;
    };
    if (!valid_slot(target_slot)) {
        s32 fallback = -1;
        for (s32 s = 0; s < slot_cap; s++) {
            if (s == slot || !valid_slot(s)) continue;
            const WrestlerView wv(nm::addr::wrestler_records + (u32)(s * 0x358));
            if (static_cast<s16>(wv.superstar_s()) != -1 &&
                !(static_cast<u16>(wv.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) {
                fallback = s;
                break;
            }
        }
        if (fallback < 0) {
            for (s32 s = 0; s < slot_cap; s++) {
                if (s != slot && valid_slot(s)) { fallback = s; break; }
            }
        }
        target_slot = (fallback >= 0) ? fallback : slot;
        wrestler_view.target_slot() = target_slot;
    }
    s32 partner_slot = wrestler_view.partner_slot_c();
    if (!valid_slot(partner_slot)) {
        partner_slot = slot;
        wrestler_view.partner_slot_c() = partner_slot;
    }
    s32 ai_record = (s32)(nm::addr::ai_records + (u32)(slot * 0xB0));
    AiRecordView ai_record_view(ai_record);
    nm::ref<s32>(nm::addr::ai_wrestler_now) = wrestler;
    s32 target_at_setup = (s32)(nm::addr::wrestler_records + (u32)(target_slot * 0x358));
    s32 partner_slot_again = wrestler_view.partner_slot_c();
    nm::ref<s32>(nm::addr::ai_partner_now) = (s32)(nm::addr::wrestler_records + (u32)(partner_slot * 0x358));
    s32 target_partner_slot = WrestlerView(target_at_setup).partner_slot_c();
    if (!valid_slot(target_partner_slot)) target_partner_slot = target_slot;
    s32 partner_target_slot = WrestlerView(nm::addr::wrestler_records + (u32)(partner_slot_again * 0x358)).target_slot();
    if (!valid_slot(partner_target_slot)) partner_target_slot = target_slot;
    nm::first_wrestler() = (s32)nm::addr::wrestler_records;
    nm::ref<s32>(nm::addr::ai_record_now) = ai_record;
    nm::ref<s32>(nm::addr::ai_target_now) = target_at_setup;
    nm::ai_partner() = (s32)(nm::addr::wrestler_records + (u32)(partner_target_slot * 0x358));
    nm::ref<s32>(nm::addr::ai_other_man) = (s32)(nm::addr::wrestler_records + (u32)(target_partner_slot * 0x358));
    ai_record_view.stick_x() = 0;
    s32 record_at_setup = nm::ref<s32>(nm::addr::ai_record_now);
    ai_record_view.buttons_held() = 0;
    ai_record_view.buttons_pressed() = 0;
    AiRecordView(record_at_setup).special_byte_13() = 0;
    // Per-slot move table and reach entry.
    s32 self_at_setup = nm::ref<s32>(nm::addr::ai_wrestler_now);
    WrestlerView self_setup_view(self_at_setup);
    s32 self_slot = self_setup_view.slot();
    s32 record_for_tables = nm::ref<s32>(nm::addr::ai_record_now);
    AiRecordView tables_record(record_for_tables);
    s32 target_for_distance = nm::ref<s32>(nm::addr::ai_target_now);
    tables_record.move_list() = (s32)(nm::addr::slot_move_record_table + (u32)(self_slot * 0x4D10));
    s32 target_body_for_distance = target_for_distance + 0x120;
    s32 self_body_for_distance = self_at_setup + 0x120;
    s32 reach_offset = (s32)self_setup_view.slot() * 0x88;
    s32 reach_entry = (s32)(nm::addr::reach_state_entries + (u32)reach_offset);
    tables_record.level_values() = reach_entry;
    // Distance and heading to the target.
    f32 target_distance = native::math_distance_xz(self_body_for_distance, target_body_for_distance);
    s32 self_for_heading = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 target_for_heading = nm::ref<s32>(nm::addr::ai_target_now);
    s32 record_for_distance = nm::ref<s32>(nm::addr::ai_record_now);
    s32 self_body_for_heading = self_for_heading + 0x120;
    s32 target_body_for_heading = target_for_heading + 0x120;
    AiRecordView(record_for_distance).target_distance() = target_distance;
    s32 heading = native::math_angle_to(self_body_for_heading, target_body_for_heading);
    s32 record_for_heading = nm::ref<s32>(nm::addr::ai_record_now);
    s32 self_for_height = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 target_for_height = nm::ref<s32>(nm::addr::ai_target_now);
    AiRecordView(record_for_heading).heading() = heading;
    // Height difference between the two bodies.
    f32 self_body_y = WrestlerView(self_for_height).body_y();
    f32 height_gap = self_body_y - (f32)WrestlerView(target_for_height).body_y();
    f32 height_reading = native::misc_abs_float(height_gap);
    s32 record_for_reading = nm::ref<s32>(nm::addr::ai_record_now);
    AiRecordView(record_for_reading).reading_90() = height_reading;
    native::htm_ai_update_estimates();
    // Situation codes for both men (each call gets the previous code).
    s32 record_for_own_situation = nm::ref<s32>(nm::addr::ai_record_now);
    s32 self_for_situation = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 own_situation_before = AiRecordView(record_for_own_situation).own_situation();
    s32 own_situation = native::gce_ai_situation_code(nm_arg<P<void>>(self_for_situation), nm_arg<P<void>>(self_for_situation), own_situation_before);
    s32 record_for_target_situation = nm::ref<s32>(nm::addr::ai_record_now);
    AiRecordView target_situation_record(record_for_target_situation);
    s32 target_for_situation = nm::ref<s32>(nm::addr::ai_target_now);
    s32 self_as_observer = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 target_situation_before = target_situation_record.target_situation();
    target_situation_record.own_situation() = own_situation;
    s32 target_situation = native::gce_ai_situation_code(nm_arg<P<void>>(target_for_situation), nm_arg<P<void>>(self_as_observer), target_situation_before);
    s32 record_after_situations = nm::ref<s32>(nm::addr::ai_record_now);
    // Distance to each of the four corner points.
    s32 corner_idx = 0;
    s32 corner_point = (s32)nm::addr::corner_points;
    AiRecordView(record_after_situations).target_situation() = target_situation;
    do {
        s32 corner_point_now = corner_point;
        corner_point += 0xC;
        s32 self_body_for_corner = nm::ref<s32>(nm::addr::ai_wrestler_now) + 0x120;
        f32 corner_distance = native::math_distance_xz(self_body_for_corner, corner_point_now);
        const s32 cur_corner_idx = corner_idx;
        corner_idx += 1;
        AiRecordView(nm::ref<s32>(nm::addr::ai_record_now)).corner_distance_at(cur_corner_idx) = corner_distance;
        more_corners = corner_idx < 4;
    } while (more_corners != 0);
    // Reach distance, with the game's bias constant added in double precision.
    s32 target_for_reach = nm::ref<s32>(nm::addr::ai_target_now);
    nm::BodyExtent reach_extent{};
    native::gwm_wrestler_body_extent_native(nm_arg<P<void>>(target_for_reach), reach_extent);
    s32 self_for_reach = nm::ref<s32>(nm::addr::ai_wrestler_now);
    WrestlerView self_reach_view(self_for_reach);
    nm::Vec3f self_body_pos{ self_reach_view.body_x(), self_reach_view.body_y(), self_reach_view.body_z() };
    f32 reach_raw = native::math_ellipse_radius_toward_native(reach_extent, self_body_pos);
    f64 reach_bias = nm::ref<f64>(kAiReachBiasF64);
    s32 self_for_stamina = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 record_for_reach = nm::ref<s32>(nm::addr::ai_record_now);
    AiRecordView(record_for_reach).reach_distance() = (f32)((f64)reach_raw + reach_bias);
    // Stamina estimates and ring quadrants for both.
    s32 own_stamina_estimate = native::phys_body_point_ring_quadrant(nm_arg<P<void>>(self_for_stamina));
    s32 record_for_own_stamina = nm::ref<s32>(nm::addr::ai_record_now);
    s32 target_for_stamina = nm::ref<s32>(nm::addr::ai_target_now);
    AiRecordView(record_for_own_stamina).own_quadrant() = (s16)own_stamina_estimate;
    s32 target_stamina_estimate = native::phys_body_point_ring_quadrant(nm_arg<P<void>>(target_for_stamina));
    s32 self_for_quadrant = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 record_for_target_stamina = nm::ref<s32>(nm::addr::ai_record_now);
    s32 self_body_for_quadrant = self_for_quadrant + 0x120;
    AiRecordView(record_for_target_stamina).target_corner() = (s16)target_stamina_estimate;
    s32 own_quadrant = native::math_quadrant_of_vector(nm_arg<P<void>>(self_body_for_quadrant));
    s32 target_for_quadrant = nm::ref<s32>(nm::addr::ai_target_now);
    s32 record_for_own_quadrant = nm::ref<s32>(nm::addr::ai_record_now);
    s32 target_body_for_quadrant = target_for_quadrant + 0x120;
    AiRecordView(record_for_own_quadrant).own_vector_quadrant() = (s16)own_quadrant;
    s32 target_quadrant = native::math_quadrant_of_vector(nm_arg<P<void>>(target_body_for_quadrant));
    AiRecordView(nm::ref<s32>(nm::addr::ai_record_now)).target_vector_quadrant() = (s16)target_quadrant;
    // Snapshot both body positions (own y travels as raw float bits).
    s32 self_for_position = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 target_for_position = nm::ref<s32>(nm::addr::ai_target_now);
    s32 self = nm::ref<s32>(nm::addr::ai_wrestler_now);
    WrestlerView self_pos_view(self_for_position);
    s32 own_body_x_bits = self_pos_view.body_x_bits();
    f32 own_body_y = self_pos_view.body_y();
    s32 own_body_z_bits = self_pos_view.body_z_bits();
    Vec3iView ai_own_pos(nm::addr::ai_own_x);
    ai_own_pos.x() = own_body_x_bits;
    ai_own_pos.y() = __builtin_bit_cast(s32, lift_plain(own_body_y));
    ai_own_pos.z() = own_body_z_bits;
    WrestlerView target_pos_view(target_for_position);
    s32 target_body_x_bits = target_pos_view.body_x_bits();
    s32 target_body_y_bits = target_pos_view.body_y_bits();
    s32 target_body_z_bits = target_pos_view.body_z_bits();
    Vec3iView ai_target_pos(nm::addr::ai_target_x);
    ai_target_pos.x() = target_body_x_bits;
    ai_target_pos.y() = target_body_y_bits;
    ai_target_pos.z() = target_body_z_bits;
    // Ring-and-stage hook before stock AI plan evaluation.
    rs::ai_think_step(static_cast<u32>(self), static_cast<u32>(nm::ref<s32>(nm::addr::ai_target_now)));
    // Copy this wrestler's tuning bytes (chances, difficulty, personality) to the globals the plans read.
    WrestlerView self_view(self);
    nm::view::AbilityProfileView match_info(self_view.match_info());
    s32 target = nm::ref<s32>(nm::addr::ai_target_now);
    WrestlerView target_view(target);
    nm::ref<u8>(nm::addr::ai_kind_chance_standing_strong) = match_info.trait_3();
    nm::ref<u8>(nm::addr::ai_kind_chance_standing) = match_info.trait_4();
    nm::ai_remembered_attack_kind() = match_info.param_1e();
    nm::ref<u8>(nm::addr::ai_kind_chance_lying) = match_info.param_1f();
    nm::ref<u8>(nm::addr::ai_difficulty) = match_info.param_22();
    nm::ai_difficulty_index() = match_info.param_23();
    nm::ref<u8>(nm::addr::ai_mash_level) = match_info.param_24();
    nm::ref<u8>(nm::addr::ai_chance_index) = match_info.param_25();
    nm::ref<u8>(nm::addr::ai_personality) = match_info.param_26();
    s32 self_flags_88 = self_view.flags_88();
    s32 personality_2 = match_info.param_27();
    self_view.flags_88() = (u16)(self_flags_88 & 0xFFFE);
    s32 target_state = target_view.state();
    nm::ref<u8>(nm::addr::ai_personality_2) = (u8)personality_2;
    // Target in state 0x1B/0x1C: maybe taunt. Target in state 0x2E: override the target situation.
    s32 target_state_below_1b = target_state < 0x1B;
    s32 target_state_below_1d = target_state < 0x1D;
    if (target_state_below_1b == 0) {
        if (target_state_below_1d == 0) {
            if (target_state == 0x2E) {
                s32 self_control_bit0 = (s32)self_view.control_flags() & 1;
                if (self_control_bit0 == 0) {
                    s32 target_flag_bit3 = (s32)target_view.flags_80() & 8;
                    if (target_flag_bit3 != 0) {
                        AiRecordView(nm::ref<s32>(nm::addr::ai_record_now)).target_situation() = 0xF;
                    }
                }
            }
        } else {
            s32 record_for_taunt = nm::ref<s32>(nm::addr::ai_record_now);
            AiRecordView taunt_record(record_for_taunt);
            if (taunt_record.difficulty() != 6) {
                s32 self_target_slot = self_view.target_slot();
                if (self_target_slot != (s32)self_view.partner_slot_c()) {
                    s32 place_bits_hit = (s32)taunt_record.place_bits() & 0x10B;
                    if (place_bits_hit != 0) {
                        s32 own_stamina_reading = taunt_record.own_stamina_estimate();
                        s32 target_stamina_reading = taunt_record.target_stamina_estimate();
                        s32 own_stamina_low = own_stamina_reading < 0x33;
                        if ((s32)((own_stamina_reading - target_stamina_reading) < -0x63) == 0) {
                            s32 target_stamina_low = target_stamina_reading < 0x1F;
                            if ((own_stamina_low == 0) && (target_stamina_low == 0)) {
                                s32 target_spirit_low = (s32)taunt_record.target_spirit_estimate() < 0x5A;
                                if (target_spirit_low != 0) {
                                    s32 target_slot_for_tally = target_view.slot();
                                    s32 first_tally = (s32)native::qcs_count_recent_states(target_slot_for_tally, 0x1B, 0x10, 0);
                                    s32 first_tally_low = first_tally < 3;
                                    if (first_tally_low != 0) {
                                        s32 target_for_second_tally = nm::ref<s32>(nm::addr::ai_target_now);
                                        s32 target_slot_for_second_tally = WrestlerView(target_for_second_tally).slot();
                                        s32 second_tally = (s32)native::qcs_count_recent_states(target_slot_for_second_tally, 0x1C, 0x10, 0);
                                        s32 second_tally_low = second_tally < 3;
                                        if (second_tally_low != 0) {
                                            s32 personality_kind = (s8)nm::ref<s8>(nm::addr::ai_personality_2);
                                            u32 taunt_list = kAiTauntListDefault;
                                            if (personality_kind == 2) {
                                                taunt_list = kAiTauntListPersonal;
                                            }
                                            native::ai_pick_plan_if_idle(P<u16>(taunt_list));
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    s32 self_for_stall = nm::ref<s32>(nm::addr::ai_wrestler_now);
    WrestlerView self_stall_view(self_for_stall);
    s32 self_state = self_stall_view.state();
    // Stall counter: runs in state 4, or in state 3 without run flags 0x28; at 151 steps the plan is reset.
    bool stall_counts;
    if (self_state != 3) {
        stall_counts = (self_state == 4);
    } else {
        s32 run_flag_bits = (s32)self_stall_view.run_flags() & 0x28;
        stall_counts = (run_flag_bits == 0);
    }
    if (stall_counts) {
        s32 record_for_stall = nm::ref<s32>(nm::addr::ai_record_now);
        AiRecordView stall_record(record_for_stall);
        s32 stall_count = (s32)(u16)stall_record.word_5c() + 1;
        stall_record.word_5c() = (s16)stall_count;
        s32 stall_within_limit = ((s32)(s16)stall_count) < 0x97;
        if (stall_within_limit == 0) {
            native::ai_set_plan(0);
        }
    } else {
        s32 record_for_stall_reset = nm::ref<s32>(nm::addr::ai_record_now);
        AiRecordView(record_for_stall_reset).word_5c() = 0;
    }
    // Situations 3..0x3D can force a particular plan.
    s32 record_for_plan_pick = nm::ref<s32>(nm::addr::ai_record_now);
    s32 situation = AiRecordView(record_for_plan_pick).own_situation();
    u32 situation_from_3 = (u32)(situation - 3);
    s32 situation_in_table = situation_from_3 < 0x3BU;
    if (situation_in_table != 0) {
        switch (situation) {
        case 0x6:
            native::ai_set_plan(0x1D);
            break;
        case 0x3:
            native::ai_set_plan(0x1E);
            break;
        case 0x7:
        case 0xF:
        case 0x14:
        case 0x26:
        case 0x28:
        case 0x3B:
        case 0x3C:
        case 0x3D:
            plan_request = 0x1F;
            native::ai_set_plan_if_new(plan_request);
            break;
        case 0x10:
        case 0x11:
        case 0x12:
            plan_request = 0x35;
            native::ai_set_plan_if_new(plan_request);
            break;
        case 0x22:
            plan_request = 0x45;
            native::ai_set_plan_if_new(plan_request);
            break;
        case 0x23:
            plan_request = 0x46;
            native::ai_set_plan_if_new(plan_request);
            break;
        case 0x18:
            match_flag_bit20 = nm::match_flags() & 0x100000;
            plan_request = 0x36;
            if (match_flag_bit20 == 0) {
                native::ai_set_plan_if_new(plan_request);
                break;
            }
            break;
        case 0x1C:
            record_for_plan_check = nm::ref<s32>(nm::addr::ai_record_now);
            plan_request = 0xF;
            if ((s32)AiRecordView(record_for_plan_check).plan() != 0x75) {
                native::ai_set_plan_if_new(plan_request);
                break;
            }
            break;
        case 0x19:
            record_for_plan_range = nm::ref<s32>(nm::addr::ai_record_now);
            plan_from_41 = (s32)AiRecordView(record_for_plan_range).plan() - 0x41;
            plan_is_41_or_42 = (u32)plan_from_41 < 2U;
            if (plan_is_41_or_42 == 0) {
                native::ai_set_plan(0x41);
                s32 record_for_plan_step = nm::ref<s32>(nm::addr::ai_record_now);
                AiRecordView(record_for_plan_step).plan_step() = 4;
            }
            break;
        case 0xD:
            record_for_plan_d = nm::ref<s32>(nm::addr::ai_record_now);
            current_plan = AiRecordView(record_for_plan_d).plan();
            plan_below_71 = current_plan < 0x71;
            plan_below_6f = current_plan < 0x6F;
            if (plan_below_71 != 0) {
                if (plan_below_6f != 0) {
                    s32 plan_below_1a = current_plan < 0x1A;
                    if (current_plan != 0x1A) {
                        plan_request = 0x19;
                        if (plan_below_1a == 0) {
                            s32 plan_below_68 = current_plan < 0x68;
                            s32 plan_below_66 = current_plan < 0x66;
                            if (plan_below_68 != 0) {
                                if (plan_below_66 != 0) {
                                    native::ai_set_plan_if_new(plan_request);
                                    break;
                                }
                            } else {
                                native::ai_set_plan_if_new(plan_request);
                                break;
                            }
                        } else {
                            native::ai_set_plan_if_new(plan_request);
                            break;
                        }
                    }
                }
            } else if (current_plan != 0x75) {
                plan_request = 0x19;
                if (current_plan != 0x78) {
                    native::ai_set_plan_if_new(plan_request);
                    break;
                }
            }
            break;
        }
    }
    s32 record_for_target_check = nm::ref<s32>(nm::addr::ai_record_now);
    if ((s32)AiRecordView(record_for_target_check).target_situation() == 0x29) {
        native::ai_set_plan_if_new(0x73);
    }
    s32 self_for_a5 = nm::ref<s32>(nm::addr::ai_wrestler_now);
    if ((s32)WrestlerView(self_for_a5).state() == 0xA5) {
        s32 record_for_a5 = nm::ref<s32>(nm::addr::ai_record_now);
        s32 place_bit0 = (s32)AiRecordView(record_for_a5).place_bits() & 1;
        if (place_bit0 != 0) {
            s32 target_for_a5 = nm::ref<s32>(nm::addr::ai_target_now);
            WrestlerView target_a5_view(target_for_a5);
            if (target_a5_view.state() == 0x31) {
                s32 target_counter_bit1 = (s32)target_a5_view.state_counter() & 2;
                if (target_counter_bit1 != 0) {
                    native::ai_set_plan_if_new(0x74);
                }
            }
        }
    }
    // Idle counter while control bit 0x10 and area bit 2 are both set: reset the plan every 151 steps.
    s32 self_for_idle = nm::ref<s32>(nm::addr::ai_wrestler_now);
    WrestlerView self_idle_view(self_for_idle);
    s32 control_bit4 = (s32)self_idle_view.control_flags() & 0x10;
    if ((control_bit4 != 0) && (area_bits = self_idle_view.area_bits(), area_bit1 = area_bits & 2, (area_bit1 != 0))) {
        s32 record_for_idle = nm::ref<s32>(nm::addr::ai_record_now);
        AiRecordView idle_record(record_for_idle);
        s32 idle_count = (s32)idle_record.idle_timer_58() + 1;
        idle_record.idle_timer_58() = idle_count;
        s32 idle_within_limit = idle_count < 0x97;
        if (idle_within_limit == 0) {
            idle_record.idle_timer_58() = 0;
            native::ai_set_plan(0);
        }
    } else {
        s32 record_for_idle_reset = nm::ref<s32>(nm::addr::ai_record_now);
        AiRecordView(record_for_idle_reset).idle_timer_58() = 0;
    }
    s32 self_for_pre_step = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 slot_for_pre_step = WrestlerView(self_for_pre_step).slot();
    native::qcs_tick_slot_clock(slot_for_pre_step);
    // Same-plan timer per slot: 300 steps on one plan forces a fresh one.
    s32 self_for_timer = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 record_for_timer = nm::ref<s32>(nm::addr::ai_record_now);
    s32 slot_for_timer = WrestlerView(self_for_timer).slot();
    s32 plan_now = AiRecordView(record_for_timer).plan();
    s32 timer_offset = slot_for_timer * 2;
    s32 remembered_plan = nm::ref<s16>(kCpuRememberedPlans + (u32)timer_offset);
    if (remembered_plan == plan_now) {
        s32 same_plan_time = nm::ref<u16>(nm::addr::cpu_same_plan_timers + (u32)timer_offset);
        s32 same_plan_time_next = same_plan_time + 1;
        nm::ref<u16>(nm::addr::cpu_same_plan_timers + (u32)timer_offset) = (u16)same_plan_time_next;
        s32 same_plan_within_limit = ((s32)(s16)same_plan_time_next) < 0x12C;
        if (same_plan_within_limit == 0) {
            native::ai_set_plan_if_new(0);
            s32 record_after_reset = nm::ref<s32>(nm::addr::ai_record_now);
            s32 plan_after_reset = AiRecordView(record_after_reset).plan();
            nm::ref<s16>(kCpuRememberedPlans + (u32)timer_offset) = (s16)plan_after_reset;
            nm::ref<u16>(nm::addr::cpu_same_plan_timers + (u32)timer_offset) = 0U;
        }
    } else {
        nm::ref<s16>(kCpuRememberedPlans + (u32)timer_offset) = (s16)plan_now;
        nm::ref<u16>(nm::addr::cpu_same_plan_timers + (u32)timer_offset) = 0U;
    }
    s32 self_for_post_step = nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 slot_for_post_step = WrestlerView(self_for_post_step).slot();
    native::gta_remember_last_plan(slot_for_post_step);
    // Dispatch to the handler of the current plan through the game's table.
    s32 record_for_handler = nm::ref<s32>(nm::addr::ai_record_now);
    s32 handler_offset = (s32)AiRecordView(record_for_handler).plan() * 4;
    u32 handler_addr = nm::ref<u32>(kAiPlanHandlerTable + (u32)handler_offset);
    native::dispatch_ai_plan(handler_addr);
    // Ring-and-stage hook after stock AI plan execution.
    rs::ai_after_step();
    native::hiac_ai_after_step();
}

}  // namespace native
