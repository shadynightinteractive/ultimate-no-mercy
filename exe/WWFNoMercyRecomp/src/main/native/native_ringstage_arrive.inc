// native_ringstage_arrive.inc -- native copy of area arrival with arena arrival spots table.
// Included by native_ringstage.cpp.

namespace {

// Typed view over a 0x1C-byte per-slot match result record in slot_result_records.
struct SlotResultRecordView : nm::view::ResultRecordView {
    using ResultRecordView::ResultRecordView;
    static constexpr u32 kStride = 0x1Cu;
    Ref<s8> flag_byte(int offset) const { return at<s8>(offset); }
    Ref<s32> rumble_index() const { return at<s32>(0x18); }
};

}  // namespace

// Places every wrestler when the match arrives in an area. On an area change (start flag 2) each man is put on
// his arrival spot from the ring-and-stage table; otherwise this is the opening setup: start positions, targets
// and facings by match flags, controller order, and the result records. The slot count arrives in gp.
static void ringstage_match_arrive_body(void) {
    using nm::view::Bytes4View;
    using nm::view::WrestlerView;
    constexpr u32 kOrderEntryBytesBase = nm::addr::area_change_slot_order - 4u;
    constexpr u32 kFixedStartSpotX = nm::addr::backstage_start_spot_x - 0x14u;
    constexpr u32 kFixedStartSpotZ = nm::addr::backstage_start_spot_z - 0x14u;
    constexpr u32 kSlotMatchFlagBit3Masks = nm::addr::player_hud_count_y_by_player + 0xCu;
    constexpr u32 kSlotMatchFlagBit5Masks = nm::addr::player_hud_count_y_by_player + 0x8Cu;
    constexpr u32 kSlotMatchFlagBit2Masks = nm::addr::player_hud_count_y_by_player + 0x10Cu;
    constexpr u32 kSlotMatchFlagTargetTable = nm::addr::player_hud_count_y_by_player + 0x18Cu;
    constexpr u32 kWrestler2Record = nm::addr::wrestler_records + 2u * 0x358u;
    constexpr u32 kWrestler3Record = nm::addr::wrestler_records + 3u * 0x358u;

    const u32 arrive_base = rs::arrive_addr();
    s32 more_records;
    s32 setup_done;
    s32 countdown;
    u32 new_control_flags;

    s32 slot_count = nm_slot_count();
    if ((s32)nm::match_start_flags() & 2) {
        // Arrival-spot row: 0 inside ring areas, otherwise chosen from the area entered and the one left.
        s32 spot_set = nm::match_area();
        if (spot_set < 0xA) {
            spot_set = 0;
        } else if (spot_set < 0x15) {
            if (spot_set < 0x14) {
                if (!(static_cast<s32>(nm::match_previous_area()) >= 0x14)) {
                    spot_set -= 9;
                } else {
                    spot_set += 1;
                }
            } else {
                s32 previous_area = static_cast<s32>(nm::match_previous_area());
                spot_set = previous_area + 5;
                if (previous_area < 0x14) {
                    spot_set = 0x19;
                }
            }
        }
        // Walk the area-change order list; each entry names a wrestler and how he arrives.
        s32 order_idx = 0;
        s32 spot_row_offset = spot_set * 6;
        P<void> order_entry_bytes = P<void>(kOrderEntryBytesBase);
        P<s32> order_entry = nm::ptr<s32>(nm::addr::area_change_slot_order);
        do {
            s32 order_word = *order_entry;
            if (order_word != -1) {
                s32 mover_offset = (order_word & 0xFF) * 0x358;
                P<void> mover(nm::addr::wrestler_records + (u32)mover_offset);
                WrestlerView mover_view(mover);
                if (mover_view.superstar_s() != -1) {
                    s32 mover_slot = mover_view.slot();
                    s32 mover_flags_8c = mover_view.flags_8c();
                    mover_view.area_bits() = 4;
                    mover_view.held_flags() = 0;
                    mover_view.flags_8c() = (u16)(mover_flags_8c & 0x7FFF);
                    native::wr_stop_pin_count(mover_slot);
                    if (mover_view.look_bits() & 2) {
                        s32 mover_slot_for_look = mover_view.slot();
                        native::wrs_start_slot_bleeding(mover_slot_for_look);
                    }
                    // Arrival spot from the ring-and-stage table: x, z, then facing.
                    mover_view.x() = (f32)(s16)lift_read16(arrive_base + (u32)spot_row_offset + 0u);
                    s32 spot_z = (s16)lift_read16(arrive_base + (u32)spot_row_offset + 2u);
                    mover_view.y_bits() = 0;
                    mover_view.z() = (f32)spot_z;
                    mover_view.facing() = (s32)(s16)lift_read16(arrive_base + (u32)spot_row_offset + 4u);
                    s32 order_flags = *order_entry;
                    // Order flags 0x100, 0x200 and 0x400 are the special arrivals (state 0xBE, offset from the spot); 0x400 places him by the leader.
                    if (order_flags & 0x100) {
                        native::wh_set_state_letting_go((s32)mover, 0xBE);
                        f32 set_off_distance = native::caa_walk_step_length(mover, 8);
                        s32 facing_for_set_off = mover_view.facing();
                        native::math_vector_from_angle(facing_for_set_off, set_off_distance, mover + 0x288);
                        mover_view.phase() = 1;
                        mover_view.flight_frames() = 0x14;
                    } else if (order_flags & 0x200) {
                        native::wh_set_state_letting_go((s32)mover, 0xBE);
                        s32 facing_for_back_off = mover_view.facing();
                        native::math_vector_from_angle(facing_for_back_off, nm_arg<f32>(0x41100000), mover + 0x288);
                        s32 facing_before_turn = mover_view.facing();
                        mover_view.facing() = native::math_add_angles(facing_before_turn, 0x800);
                        mover_view.phase() = 3;
                        mover_view.flight_frames() = 4;
                    } else {
                        P<void> mover_for_call = mover;
                        if (order_flags & 0x400) {
                            native::wh_set_state_letting_go((s32)mover_for_call, 0xBE);
                            const nm::Vec3f leader_offset{-45.0f, 0.0f, 50.0f};
                            s32 leader_slot = Bytes4View(order_entry_bytes).b3();
                            const WrestlerView leader = WrestlerView(nm::addr::wrestler_records)[leader_slot];
                            s32 leader_facing = leader.facing();
                            const nm::Vec3f leader_position = native::math_read_vec3(leader.field_ptr<void>(nm::field::Wrestler::x).a);
                            nm::Vec3f rotated_pos{};
                            native::math_rotate_offset_xz_native(&leader_position, leader_offset, leader_facing, rotated_pos);
                            mover_view.x() = rotated_pos.x;
                            mover_view.z() = rotated_pos.z;
                            WrestlerView lead_wrestler(nm::addr::wrestler_records);
                            s32 lead_vector_x_bits = lead_wrestler.slide_x_i();
                            s32 lead_vector_y_bits = lead_wrestler.dive_height_step_i();
                            s32 lead_vector_z_bits = lead_wrestler.slide_z_i();
                            mover_view.slide_x_i() = lead_vector_x_bits;
                            mover_view.dive_height_step_i() = lead_vector_y_bits;
                            mover_view.slide_z_i() = lead_vector_z_bits;
                            mover_view.phase() = 5;
                            mover_view.flight_frames() = 4;
                        } else {
                            s32 mover_state = mover_view.state();
                            // Everyone else arrives standing, except a man still early in state 0xA3, who is stepped along instead.
                            bool needs_plain_arrival = true;
                            if (mover_state == 0xA3) {
                                if (mover_view.phase() < 0xF) {
                                    native::wh_change_state((s32)mover_for_call, 0xA3);
                                    if (nm::match_flags() & 0x21000) {
                                        mover_view.phase() = 0xD;
                                    } else {
                                        if (!(nm::match_rules() & 0x40000)) {
                                            mover_view.phase() = 4;
                                        }
                                    }
                                    s32 facing_for_step = mover_view.facing();
                                    s32 turned_facing = native::math_add_angles(facing_for_step, 0x800);
                                    const nm::Vec3f step_vec = native::math_vector_from_angle_native(turned_facing, nm_arg<f32>(0x43480000));
                                    const u32 mover_pos_addr = (mover + 0xFC).a;
                                    native::math_write_vec3(mover_pos_addr, native::math_vec3_add_native(native::math_read_vec3(mover_pos_addr), step_vec));
                                    needs_plain_arrival = false;
                                } else {
                                    s32 match_flag_bit14 = nm::match_flags() & 0x4000;
                                    nm::match_lock_bits() = (u16)((s32)nm::match_lock_bits() & 0xCFF0);
                                    mover_for_call = mover;
                                    if (match_flag_bit14 != 0) {
                                        mover_view.run_in_bits() = (u8)(mover_view.run_in_bits() | 0x10);
                                    }
                                }
                            }
                            if (needs_plain_arrival) {
                                native::wh_set_state_letting_go((s32)mover_for_call, 1);
                            }
                        }
                    }
                }
            }
            order_entry_bytes += 4;
            order_idx += 1;
            order_entry += 4;
        } while (order_idx < slot_count);
        // Any man whose target is in state 0xA3 gets re-aimed.
        s32 retarget_idx = 0;
        u32 retarget_wrestler = nm::addr::wrestler_records;
        s32 retarget_offset = 0;
        do {
            WrestlerView retarget_view(nm::addr::wrestler_records + (u32)retarget_offset);
            if (retarget_view.superstar_s() != -1) {
                s32 retarget_target_slot = retarget_view.target_slot();
                s32 retarget_target_offset = retarget_target_slot * 0x358;
                if (WrestlerView(nm::addr::wrestler_records + (u32)retarget_target_offset).state() == 0xA3) {
                    native::teams_retarget(retarget_wrestler, 1u);
                }
            }
            retarget_wrestler += 0x358u;
            retarget_idx += 1;
            retarget_offset += 0x358;
        } while (retarget_idx < slot_count);
        // Turn each man (unless in state 0xBE) to face his target.
        const WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 facing_idx = 0;
        do {
            const WrestlerView facing_view = wrestlers[facing_idx];
            if (facing_view.superstar_s() != -1) {
                s32 facing_state = facing_view.state();
                if (facing_state != 0xBE) {
                    s32 facing_target_slot = facing_view.target_slot();
                    s32 facing_position = static_cast<s32>(facing_view.field_ptr<void>(nm::field::Wrestler::x).a);
                    s32 facing_target_position = static_cast<s32>(wrestlers[facing_target_slot].field_ptr<void>(nm::field::Wrestler::x).a);
                    facing_view.facing() = native::math_angle_to(facing_position, facing_target_position);
                }
            }
            facing_idx += 1;
        } while (facing_idx < slot_count);
        return;
    }
    // Opening setup, one slot at a time.
    s32 slot = 0;
    P<s32> controller_entry = nm::ptr<s32>(nm::addr::slot_controllers_in_match);
    s32 slot_word_offset = 0;
    s32 wrestler_offset = 0;
    do {
        P<void> wrestler(nm::addr::wrestler_records + (u32)wrestler_offset);
        WrestlerView wrestler_view(wrestler);
        s32 entrance_kind = nm::ref<s16>(nm::addr::match_memory_slot_superstars + (u32)(slot * 2));
        native::gea_set_up_wrestler_slot(slot, entrance_kind, 0);
        do {
            setup_done = native::rom_measure_move_reach_step(slot);
        } while (setup_done == 0);
        // Per-slot match flag masks set control bits 8, 0x20 and 4.
        s32 match_flags_for_bit3 = nm::match_flags();
        s32 slot_mask_bit3 = nm::ref<s32>(kSlotMatchFlagBit3Masks + (u32)slot_word_offset);
        if (match_flags_for_bit3 & slot_mask_bit3) {
            wrestler_view.control_flags() = (u8)(wrestler_view.control_flags() | 8);
        }
        s32 match_flags_for_bit5 = nm::match_flags();
        s32 slot_mask_bit5 = nm::ref<s32>(kSlotMatchFlagBit5Masks + (u32)slot_word_offset);
        if (match_flags_for_bit5 & slot_mask_bit5) {
            wrestler_view.control_flags() = (u8)(wrestler_view.control_flags() | 0x20);
        }
        s32 match_flags_for_bit2 = nm::match_flags();
        s32 slot_mask_bit2 = nm::ref<s32>(kSlotMatchFlagBit2Masks + (u32)slot_word_offset);
        if (match_flags_for_bit2 & slot_mask_bit2) {
            wrestler_view.control_flags() = (u8)(wrestler_view.control_flags() | 4);
        }
        // Match flag 0x1000: fixed spot, waiting place, or table start position, by control bits.
        if (nm::match_flags() & 0x1000) {
            s32 control_flags_a = wrestler_view.control_flags();
            if (control_flags_a & 4) {
                s32 area_bits_a = wrestler_view.area_bits();
                wrestler_view.facing() = 0x71C;
                wrestler_view.target_slot() = 0;
                wrestler_view.partner_slot_c() = slot;
                s32 area_bits_a_set = area_bits_a | 1;
                wrestler_view.area_bits() = (u16)area_bits_a_set;
                wrestler_view.x() = -80.0f;
                wrestler_view.z() = 80.0f;
            } else if (control_flags_a & 2) {
                s32 area_bits_a_waiting = wrestler_view.area_bits();
                s32 slot_parity = slot & 1;
                wrestler_view.x_bits() = 0;
                wrestler_view.y_bits() = 0;
                wrestler_view.target_slot() = (s32)(slot_parity ^ 1);
                wrestler_view.partner_slot_c() = slot_parity;
                wrestler_view.area_bits() = (u16)(area_bits_a_waiting | 4);
                wrestler_view.z() = 1500.0f;
            } else {
                if (control_flags_a & 1) {
                    wrestler_view.area_bits() = (u16)(wrestler_view.area_bits() | 4);
                    f32 start_x = (f32)nm::ref<s16>(kFixedStartSpotX + (u32)slot_word_offset);
                    f32 start_z = (f32)nm::ref<s16>(kFixedStartSpotZ + (u32)slot_word_offset);
                    if (native::hiac_in_stock_arena()) {
                        // Round 9 Item 4: accompanying valets/managers spawn OUTSIDE the Hell in a Cell walls.
                        native::HiacDims hd{};
                        native::hiac_get_dims(&hd);
                        const f32 side_sign = ((slot & 1) != 0) ? 1.0f : -1.0f;
                        start_x = side_sign * std::min(hd.out_w + 46.0f, hd.outer_max_x - 16.0f);
                        start_z = ((slot & 1) != 0) ? -40.0f : 60.0f;
                    }
                    s32 slot_side = slot & 1;
                    wrestler_view.x() = start_x;
                    wrestler_view.y_bits() = 0;
                    wrestler_view.target_slot() = slot_side;
                    wrestler_view.partner_slot_c() = slot_side;
                    wrestler_view.z() = start_z;
                } else {
                    wrestler_view.control_flags() = (u8)(control_flags_a | 0x10);
                    native::gam_place_wrestler_at_match_start(wrestler);
                    s32 match_flags_after_place = nm::match_flags();
                    s32 tgt_a = (s32)(slot ^ 1);
                    if (tgt_a < 0 || tgt_a >= slot_count) tgt_a = (slot > 0) ? 0 : (slot_count > 1 ? 1 : 0);
                    wrestler_view.target_slot() = tgt_a;
                    s32 pairing_bits = match_flags_after_place & 0x90000;
                    if (pairing_bits != 0) {
                        wrestler_view.partner_slot_c() = slot;
                    } else {
                        s32 p_a = (s32)(slot | 2);
                        wrestler_view.partner_slot_c() = (p_a < slot_count) ? p_a : slot;
                    }
                }
            }
        }
        // Match flags 0xC000: fixed spot for control bit 4, otherwise a table target.
        if (nm::match_flags() & 0xC000) {
            s32 control_flags_b = wrestler_view.control_flags();
            if (control_flags_b & 4) {
                s32 area_bits_b = wrestler_view.area_bits();
                wrestler_view.facing() = -0x200;
                wrestler_view.target_slot() = 0;
                wrestler_view.partner_slot_c() = slot;
                s32 area_bits_b_set = area_bits_b | 1;
                wrestler_view.area_bits() = (u16)area_bits_b_set;
                wrestler_view.x() = 100.0f;
                wrestler_view.z() = -100.0f;
            } else {
                wrestler_view.control_flags() = (u8)(control_flags_b | 0x10);
                native::gam_place_wrestler_at_match_start(wrestler);
                s32 tgt_b = (s32)nm::ref<s8>(kSlotMatchFlagTargetTable + ((u32)(nm::match_flags() & 0x4000) >> 9) + (u32)slot);
                // Odd ring sizes (e.g. 15 slots: 0..14): the pairwise table maps even last slot 2k -> 2k+1 (out of range!).
                if (tgt_b < 0 || tgt_b >= slot_count || (slot_count > 1 && tgt_b == slot)) {
                    tgt_b = (slot > 0) ? 0 : (slot_count > 1 ? 1 : 0);
                }
                wrestler_view.target_slot() = tgt_b;
                wrestler_view.partner_slot_c() = slot;
            }
        }
        // Match flags 0x22000: two sides; targets and legal men depend on rule bit 0x40.
        s32 match_flags_c = nm::match_flags();
        if (match_flags_c & 0x22000) {
            s32 control_flags_c = wrestler_view.control_flags();
            if (control_flags_c & 4) {
                s32 area_bits_c = wrestler_view.area_bits();
                wrestler_view.facing() = -0x200;
                wrestler_view.target_slot() = 0;
                wrestler_view.partner_slot_c() = slot;
                s32 area_bits_c_set = area_bits_c | 1;
                wrestler_view.area_bits() = (u16)area_bits_c_set;
                wrestler_view.x() = 100.0f;
                wrestler_view.z() = -100.0f;
            } else {
                s32 other_side_slot = slot ^ 1;
                if (control_flags_c & 2) {
                    s32 area_bits_c_waiting = wrestler_view.area_bits();
                    wrestler_view.x_bits() = 0;
                    wrestler_view.y_bits() = 0;
                    wrestler_view.target_slot() = 0;
                    wrestler_view.partner_slot_c() = other_side_slot;
                    wrestler_view.area_bits() = (u16)(area_bits_c_waiting | 4);
                    wrestler_view.z() = 1500.0f;
                } else {
                    wrestler_view.partner_slot_c() = (s32)(slot ^ 1);
                    if ((slot == 2) && (match_flags_c & 0x20000)) {
                        wrestler_view.partner_slot_c() = slot;
                    }
                    native::gam_place_wrestler_at_match_start(wrestler);
                    s32 across_slot = slot ^ 2;
                    if (across_slot >= slot_count) across_slot = (slot > 0) ? 0 : (slot_count > 1 ? 1 : 0);
                    if (nm::match_rules() & 0x40) {
                        s32 control_flags_before_legal = wrestler_view.control_flags();
                        wrestler_view.target_slot() = across_slot;
                        wrestler_view.control_flags() = (u8)(control_flags_before_legal | 0x10);
                        if ((slot == 1) && (nm::match_flags() & 0x20000) && slot_count > 2) {
                            wrestler_view.target_slot() = 2;
                        }
                    } else {
                        s32 pair_bit = slot & 2;
                        if (!(slot & 1)) {
                            wrestler_view.control_flags() = (u8)(wrestler_view.control_flags() | 0x10);
                            pair_bit = slot & 2;
                        }
                        s32 tgt_c = (s32)(pair_bit ^ 2);
                        if (tgt_c >= slot_count) tgt_c = (slot > 0) ? 0 : (slot_count > 1 ? 1 : 0);
                        wrestler_view.target_slot() = tgt_c;
                    }
                }
            }
            // A man whose controller also drives his pair slot gets control bit 8.
            if (nm::match_rules() & 0x40) {
                if (slot & 1) {
                    s32 controller_a = *controller_entry;
                    if (controller_a == nm::ref<s32>(nm::addr::slot_controllers_in_match + (u32)((slot ^ 1) * 4))) {
                        new_control_flags = wrestler_view.control_flags() | 8;
                        wrestler_view.control_flags() = (u8)new_control_flags;
                    }
                }
            } else {
                s32 control_flags_now = wrestler_view.control_flags();
                if (!(control_flags_now & 0x10)) {
                    s32 controller_b = *controller_entry;
                    new_control_flags = (u32)control_flags_now | 8u;
                    if (controller_b == nm::ref<s32>(nm::addr::slot_controllers_in_match + (u32)((slot ^ 1) * 4))) {
                        wrestler_view.control_flags() = (u8)new_control_flags;
                    }
                }
            }
        }
        native::wr_stop_pin_count(slot);
        controller_entry += 4;
        slot_word_offset += 4;
        slot += 1;
        wrestler_offset += 0x358;
    } while (slot < slot_count);
    // Initial facing: a side angle for area bit 2, otherwise toward the target.
    s32 face_idx = 0;
    P<void> face_wrestler(nm::addr::wrestler_records);
    do {
        WrestlerView face_wrestler_view(face_wrestler);
        if (face_wrestler_view.area_bits() & 2) {
            P<void> face_position = face_wrestler + 0xFC;
            s32 side_index = native::math_quadrant_of_vector(face_position);
            face_wrestler_view.facing() = nm::ref<s32>(nm::addr::side_angles_2 + (u32)(side_index * 4));
        } else if (!(face_wrestler_view.control_flags() & 4)) {
            P<void> face_position_b = face_wrestler + 0xFC;
            s32 face_target_slot = face_wrestler_view.target_slot();
            if (face_target_slot < 0 || face_target_slot >= slot_count) {
                face_target_slot = (face_idx > 0) ? 0 : (slot_count > 1 ? 1 : 0);
                face_wrestler_view.target_slot() = face_target_slot;
            }
            s32 face_target_position = static_cast<s32>(WrestlerView(nm::addr::wrestler_records)[face_target_slot].field_ptr<void>(nm::field::Wrestler::x).a);
            face_wrestler_view.facing() = native::math_angle_to((s32)face_position_b, face_target_position);
        }
        face_idx += 1;
        face_wrestler += 0x358;
    } while (face_idx < slot_count);
    if (nm::match_flags() & 0x1000) {
        // Match flag 0x1000: slots 2 and up flagged 2 are emptied, their superstar parked with the man on the matching side.
        s32 extra_slot = 2;
        P<s32> costume_entry = nm::ptr<s32>(nm::addr::match_slot_costume_2);
        s32 extra_offset = 0x6B0;
        do {
            WrestlerView extra_wrestler(nm::addr::wrestler_records + (u32)extra_offset);
            s32 extra_control_flags = extra_wrestler.control_flags();
            s32 partner_side = extra_slot & 1;
            if (extra_control_flags & 2) {
                u32 moved_superstar = extra_wrestler.superstar();
                s32 partner_offset = partner_side * 0x358;
                WrestlerView partner_wrestler(nm::addr::wrestler_records + (u32)partner_offset);
                partner_wrestler.partner_slot_c() = partner_side;
                partner_wrestler.rumble_entrant() = (u16)moved_superstar;
                extra_wrestler.superstar() = 0xFFFFU;
                extra_wrestler.unknown_e8() = (s8)*costume_entry;
                if (nm::ref<s32>(nm::addr::run_in_conditions + (u32)(partner_side * 4)) != 0) {
                    s32 lock_bits = nm::match_lock_bits();
                    s32 lock_bits_set = lock_bits | nm::ref<u16>(nm::addr::run_in_side_bits + (u32)(partner_side * 2));
                    nm::match_lock_bits() = (u16)lock_bits_set;
                }
                s32 extra_slot_s16 = (s32)(s16)extra_slot;
                native::gta_show_model(extra_slot_s16, 0);
            }
            costume_entry += 4;
            extra_slot += 1;
            extra_offset += 0x358;
        } while (extra_slot < slot_count);
    }
    WrestlerView wrestler_3(kWrestler3Record);
    if ((nm::match_flags() & 0x20000) && (wrestler_3.control_flags() & 2)) {
        WrestlerView wrestler_2(kWrestler2Record);
        s32 fourth_superstar = wrestler_3.superstar();
        s32 costume_3 = nm::ref<s32>(nm::addr::match_slot_costume_3);
        s32 run_in_side_1 = nm::ref<s32>(nm::addr::run_in_condition_side_1);
        wrestler_3.superstar() = 0xFFFFU;
        wrestler_2.rumble_entrant() = (u16)fourth_superstar;
        wrestler_3.unknown_e8() = (s8)costume_3;
        if (run_in_side_1 != 0) {
            nm::match_lock_bits() = (u16)(nm::match_lock_bits() | 0x40);
        }
        native::gta_show_model(3, 0);
    }
    s32 match_flags_for_marks = nm::match_flags();
    if (match_flags_for_marks & 0x4000) {
        s32 mark_idx = 0;
        if (match_flags_for_marks & 0x04000000) {
            const WrestlerView wrestlers(nm::addr::wrestler_records);
            do {
                u32 mark_entry = nm::addr::team_sizes + (u32)mark_idx;
                if (nm::ref<u8>(mark_entry) == 1) {
                    wrestlers[mark_idx].run_in_bits() = static_cast<u8>(wrestlers[mark_idx].run_in_bits() | 4u);
                }
                mark_idx += 1;
            } while (mark_idx < slot_count);
        } else {
            s32 entrant_count = nm::entrant_list_count();
            nm::ref<s32>(nm::addr::rumble_next_entrant) = slot_count;
            nm::ref<s32>(nm::addr::rumble_entrant_count) = entrant_count;
        }
    }
    if (nm::match_flags() & 0x02000000) {
        // Match flag 0x02000000: give flagged men three random starting values.
        s32 random_idx = 0;
        s32 random_offset = 0;
        do {
            random_idx += 1;
            WrestlerView random_wrestler(nm::addr::wrestler_records + (u32)random_offset);
            if (random_wrestler.control_flags() & 0x10) {
                s32 random_byte = native::math_random_0_to_999() & 0xFF;
                random_wrestler.stamina() = (s16)random_byte;
                random_wrestler.stamina_max() = (s16)random_byte;
                s32 random_word = native::math_random_0_to_999();
                random_wrestler.spirit() = (s16)((random_word % 90) + 5);
            }
            random_offset += 0x358;
        } while (random_idx < slot_count);
    }
    // Controller order: under flags 0xC000 renumber so idle slots queue after the highest in use; otherwise step each down.
    s32 highest_controller = 0;
    bool skip_first_tick = false;
    if (nm::match_flags() & 0xC000) {
        s32 scan_idx = 0;
        P<s32> scan_entry = nm::ptr<s32>(nm::addr::slot_controllers_in_match);
        do {
            s32 scan_value = *scan_entry;
            if ((scan_value != 0) && (highest_controller < scan_value)) {
                highest_controller = scan_value;
            }
            scan_idx += 1;
            scan_entry += 4;
        } while (scan_idx < slot_count);
        s32 next_free_controller = highest_controller + 1;
        s32 renumber_idx = 0;
        P<s32> renumber_entry = nm::ptr<s32>(nm::addr::slot_controllers_in_match);
        do {
            s32 renumber_value = *renumber_entry;
            s32 renumber_value_less_1 = renumber_value - 1;
            *renumber_entry = renumber_value_less_1;
            if (renumber_value_less_1 < 0) {
                *renumber_entry = next_free_controller - 1;
                next_free_controller += 1;
            }
            renumber_idx += 1;
            renumber_entry += 4;
        } while (renumber_idx < slot_count);
        countdown = 3;
    } else {
        s32 shift_idx = 0;
        P<s32> shift_entry = nm::ptr<s32>(nm::addr::slot_controllers_in_match);
        do {
            s32 shift_value = *shift_entry;
            s32 shift_value_less_1 = shift_value - 1;
            *shift_entry = shift_value_less_1;
            if (shift_value_less_1 < 0) {
                *shift_entry = 0;
            }
            shift_idx += 1;
            shift_entry += 4;
        } while (shift_idx < slot_count);
        s32 match_flags_final = nm::match_flags();
        countdown = 3;
        if (match_flags_final & 0x1000) {
            if (!(match_flags_final & 0x80000)) {
                if (match_flags_final & 0x400000) {
                    countdown = 2;
                    skip_first_tick = true;
                } else {
                    nm::ref<s32>(nm::addr::slot_controllers_in_match + 8u) = 2;
                    nm::ref<s32>(nm::addr::slot_controllers_in_match + 12u) = 3;
                }
            }
        }
    }
    // The original spins a register down to -1 here; it has no other effect.
    if (!skip_first_tick) {
        countdown -= 1;
    }
    while (countdown >= 0) {
        countdown -= 1;
    }
    if (!(nm::match_flags() & 0x4000)) {
        return;
    }
    // Clear the result records (0x1C bytes each), noting each man's side and rumble index.
    constexpr s8 kMarkValue = 1;
    s32 wrestler_offset_reg = 0;
    P<void> result_record(nm::addr::slot_result_records);
    do {
        WrestlerView record_wrestler(nm::addr::wrestler_records + (u32)wrestler_offset_reg);
        SlotResultRecordView result(result_record);
        if (!(record_wrestler.control_flags() & 8)) {
            result.b0() = kMarkValue;
            result.b1() = 0;
        } else {
            result.b0() = 0;
            result.b1() = kMarkValue;
        }
        result.b2() = 0;
        for (int off = 3; off <= 0x17; ++off) {
            result.flag_byte(off) = 0;
        }
        s32 rumble_index = record_wrestler.rumble_index();
        wrestler_offset_reg += 0x358;
        result.rumble_index() = rumble_index;
        more_records = game::below_wrestler_records_end(wrestler_offset_reg);
        result_record += SlotResultRecordView::kStride;
    } while (more_records != 0);
    return;
}
