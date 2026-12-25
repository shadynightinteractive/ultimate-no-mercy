// native_entrance_copies.inc -- Native implementations of entrance step selection,
// full-arena entrance effect setup, entrance step execution, scene actor updates,
// and scene camera look points (included by native_entrance.cpp).

namespace native {

namespace {
constexpr u32 kStageShotVariantTable = nm::addr::arena_close_scene_table + 0x20u;
constexpr u32 kEffectRecordsBase = nm::addr::superstar_select_step;
}  // namespace

// Picks the entrance step to play, starting from the asked one (arg0): step = 2 + entrant * 6 + sub-step, and 26 means
// the entrances are over. Skips the steps that are not shown, sets the scene for the chosen sub-step, and leaves the
// chosen step in ctx->r2.
s32 pick_entrance_step(s32 arg0, s32 arg1) {
    ent::frame_off();   // the close shot's frame ends with its step
    // The asked step's entrant and sub-step.
    s32 step = arg0;
    const s32 asked_entrant = (s32) (step - 2) / 6;
    s32 substep = (s32) (step - 2) % 6;
    s32 entrant = asked_entrant;
    s32 before_end = step < 0x1A;
    if (before_end != 0 && fullent::skip_to_in_ring_intro()) {
        step = 0x1A;
        before_end = 0;
    }
    nm::entering_entrant() = entrant;
    // Does the step at hand play? Each check runs only if every one before it passed, in order.
    const auto step_is_shown = [&]() -> bool {
        if (substep == 0) {
            // Sub-step 0 (pre-entrance video) plays for Jericho's built-in countdown (clip_id == 0x16)
            // OR any wrestler folder providing an optional pre_entrance.mp4 (or wrestler.json["pre_entrance"]).
            const u32 entrant_x4 = (u32) ((s32) nm::entering_entrant() * 4);
            const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entrant_x4);
            const s32 costume = nm::ref<s32>(nm::addr::match_slot_costumes + entrant_x4);
            const s32 clip_id = (s32) native::misc_entrance_video(superstar, costume);
            if (clip_id != 0x16 && !arcade_media_has_pre_entrance(superstar & 0xFFFF)) {
                return false;
            }
        }
        s32 step_xor_6 = step ^ 6;
        if (substep == 2) {
            // Sub-step 2 only plays when the video step's answer for that same lookup is not 0.
            const s32 entrant_now = nm::entering_entrant();
            const u32 entrant_x4 = (u32) (entrant_now * 4);
            const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entrant_x4);
            const s32 costume = nm::ref<s32>(nm::addr::match_slot_costumes + entrant_x4);
            const s32 clip_id = (s32) native::misc_entrance_video(superstar, costume);
            const s32 video_answer = ent::video_step_answer(native::media_video_select(clip_id));
            step_xor_6 = step ^ 6;
            if (video_answer == 0) {
                return false;
            }
        }
        // Steps 6 and 12 (entrants 0 and 1, sub-step 4: the ring walk) can be switched off.
        const s32 is_step_6 = step_xor_6 == 0;
        const s32 is_step_12 = step == 0xC;
        const s32 is_walk_0_or_1 = is_step_6 | is_step_12;
        if ((is_walk_0_or_1 != 0) && fullent::skip_ring_walk_steps()) {
            return false;
        }
        // The same for steps 18 and 24 (entrants 2 and 3).
        const s32 is_step_18 = step == 0x12;
        const s32 is_step_24 = step == 0x18;
        const s32 is_walk_2_or_3 = is_step_18 | is_step_24;
        if ((is_walk_2_or_3 != 0) && fullent::skip_ring_walk_steps()) {
            return false;
        }
        // Match type bit 4: no step from 14 on (entrants 2 and 3 do not come out).
        const u32 match_type = static_cast<u32>(nm::match_type());
        const s32 from_step_14 = step >= 0xE;
        const u32 type_shifted = match_type >> 4;
        const s32 type_bit_4 = (s32) (type_shifted & 1U);
        const s32 cut_by_bit_4 = type_bit_4 & from_step_14;
        if (cut_by_bit_4 != 0) {
            return false;
        }
        // Match type bits 0 and 7 both set: no step from 20 on (entrant 3 does not come out).
        const s32 type_bits_0_7 = (s32) (match_type & 0x81U);
        const s32 both_bits = type_bits_0_7 == 0x81;
        const s32 from_step_20 = step >= 0x14;
        const s32 cut_by_both = both_bits & from_step_20;
        if (cut_by_both != 0) {
            return false;
        }
        // Bit 0 without bit 7: no step from 14 on.
        const s32 only_bit_0 = type_bits_0_7 == 1;
        const s32 cut_by_bit_0 = only_bit_0 & from_step_14;
        if (cut_by_bit_0 != 0) {
            return false;
        }
        const s32 type_bits_2_3 = (s32) (match_type & 0xCU);
        if ((s32) (match_type & 0x80U) == 0) {
            // Without bit 7, either of bits 2 and 3 also rules out the steps from 20 on.
            const s32 cut_by_bits_2_3 = (s32) (type_bits_2_3 != 0) & from_step_20;
            if (cut_by_bits_2_3 != 0) {
                return false;
            }
            return true;
        }
        return true;
    };
    if (before_end != 0) {
        // Walk forward from the asked step to the first one that is shown (sub-step 5 never is); each step passed over
        // re-derives the entrant and the sub-step from the step number.
        for (;;) {
            if ((substep != 5) && !fullent::career_skip_step(entrant, substep) &&
                !fullent::skip_tag_odd_entrant(entrant) && !fullent::skip_no_stage_substep(substep) && step_is_shown()) {
                break;
            }
            step += 1;
            const s32 next_entrant = (s32) (step - 2) / 6;
            substep = (s32) (step - 2) % 6;
            entrant = next_entrant;
            nm::entering_entrant() = entrant;
            const s32 still_before_end = step < 0x1A;
            if (still_before_end == 0) {
                break;
            }
        }
    }
    // Clear what the last step left behind (the other actors, the fade and effect state, the first two actor phases).
    nm::entrance_other_actor_superstar_0() = -1;
    nm::entrance_other_actor_superstar_1() = -1;
    nm::entrance_other_actor_superstar_2() = -1;
    nm::entrance_other_actor_superstar_3() = -1;
    const s32 step_before_end = step < 0x1A;
    nm::ref<s32>(nm::addr::frontend_screen_bone_state) = 0;
    nm::effects_flag() = 0;
    nm::scene_fade_value() = 0;
    nm::fade_step() = 0;
    nm::intro_set() = 0;
    nm::scene_men_count() = 0;
    for (s32 a = 0; a < 4; ++a) {
        nm::ptr<s32>(nm::addr::preview_man_animation)[a] = 0;
        nm::ptr<s32>(nm::addr::entrance_actor_phases)[a] = 0;
    }
    // The step stands only if it is before step 26 and its entrant's entry in match_slot_controllers is not negative.
    bool entrant_ready = (step_before_end != 0);
    s32 entering = 0;
    if (entrant_ready) {
        entering = nm::entering_entrant();
        const s32 entrant_slot = nm::ref<s32>(nm::addr::match_slot_controllers + (u32) (entering * 4));
        entrant_ready = !(entrant_slot < 0);
    }
    if (!entrant_ready) {
        step = 0x1A;
    } else {
        // entrance_partner_count: 1, -1 or 0, from the match type's tag bits, the asking side and the entrant.
        const s32 tag_bit = (s32) (static_cast<u32>(nm::match_type()) & 2U);
        bool with_partner = false;
        if (tag_bit != 0) {
            const s32 other_side = arg1 != 0;
            const s32 together = (((entering ^ 1) & 1) & other_side) | (s32) fullent::tag_partner_together(entering);
            if (together != 0) {
                nm::entrance_partner_count() = 1;
                with_partner = true;
            }
        }
        if (!with_partner) {
            const s32 type_bit_0 = (s32) (static_cast<u32>(nm::match_type()) & 1U);
            bool minus_one = false;
            if (type_bit_0 != 0) {
                const s32 entering_now = nm::entering_entrant();
                if (native::wrs_slot_teammate_is_set_partner(entering_now) != 0) {
                    minus_one = (arg1 == 0);
                }
            }
            if (minus_one) {
                nm::entrance_partner_count() = -1;
            } else {
                nm::entrance_partner_count() = 0;
            }
        }
        native::core_set_entrance_style();
        native::tfs_trigger_effect_group(-1);
        native::cam_reset_shot_memory();
        // Set the scene for the sub-step.
        const s32 substep_in_range = (u32) substep < 6U;
        if (substep_in_range != 0) {
            switch (substep) {
            case 0: {   // pre-entrance video (custom pre_entrance.mp4 OR stock Jericho 0x25 countdown)
                nm::scene_arena() = 0;
                native::scene_show_arena(0);
                native::close_scene_show(0);
                native::cam_set_scene_light(0, 0);
                nm::video_time() = 0;
                nm::video_entry() = 0;
                nm::ref<s32>(nm::addr::vid_num) = 0;
                const u32 entrant_x4 = (u32) (entrant * 4);
                const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entrant_x4);
                if (arcade_media_start_pre_entrance(superstar & 0xFFFF)) {
                    // Custom pre_entrance.mp4 replaces stock 0x25 countdown (prevents duplicate playback on Jericho!).
                    native::media_video_select(0);
                } else {
                    native::media_video_select(0x25);
                }
                break;
            }
            case 1: {   // on the stage
                const u32 entrant_x4 = (u32) (entrant * 4);
                const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entrant_x4);
                const s32 costume = nm::ref<s32>(nm::addr::match_slot_costumes + entrant_x4);
                const s32 stage_style = native::media_entrance_fx(superstar, costume);
                const u32 entering_x4 = (u32) ((s32) nm::entering_entrant() * 4);
                const s32 entering_superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entering_x4);
                const s32 entering_costume = nm::ref<s32>(nm::addr::match_slot_costumes + entering_x4);
                nm::entrance_stage_style_bits() = stage_style;
                const s32 clip_id = (s32) native::misc_entrance_video(entering_superstar, entering_costume);
                if (clip_id == 0x16) {
                    nm::entrance_stage_style_bits() = 0x40;
                }
                // The stage style (bits 4 to 6) gives how long the stage step lasts, in frames, and which effect set it plays.
                const s32 style = (s32) nm::entrance_stage_style_bits() & 0x70;
                s32 effect_set;
                s32 stage_frames;
                switch (style) {
                case 0x10:
                    stage_frames = 0x7D;
                    effect_set = 0;
                    break;
                case 0x20:
                    stage_frames = 0x159;
                    effect_set = 1;
                    break;
                case 0x30:
                    stage_frames = 0xB4;
                    effect_set = 3;
                    break;
                case 0x40:
                    stage_frames = 0xBE;
                    effect_set = 4;
                    break;
                case 0x50:
                    stage_frames = 0xF0;
                    effect_set = 2;
                    break;
                case 0x60:
                    stage_frames = 0x168;
                    effect_set = 2;
                    break;
                default:
                    stage_frames = 0x5A;
                    effect_set = -1;
                    break;
                }
                nm::entrance_stage_step_frames() = stage_frames;
                // The venue's effect set, the arena shown, and the stage's light (style 0x40 has its own).
                const s32 venue = nm::venue();
                ent::stage_shot_effects(venue, -1, effect_set);
                nm::scene_arena() = 0;
                native::scene_show_arena(1);
                native::close_scene_show(0);
                const s32 style_now = (s32) nm::entrance_stage_style_bits() & 0x70;
                if (style_now == 0x40) {
                    native::cam_ease_light_colour(0xA0, 0xA0, 0xA0, 0x10);
                } else {
                    native::cam_set_scene_light(-1, 0);
                }
                native::media_play_song(0, 0, 0);
                // The camera shot: styles 0x10 to 0x60 take (4, 0x30); any other takes (1, one of two table bytes at random).
                const s32 shot_style = (s32) nm::entrance_stage_style_bits() & 0x70;
                const s32 style_below_0x31 = (u32) shot_style < 0x31U;
                bool fixed_shot;
                if (shot_style == 0x30) {
                    fixed_shot = true;
                } else if (style_below_0x31 != 0) {
                    fixed_shot = (shot_style == 0x10) || (shot_style == 0x20);
                } else {
                    const s32 style_below_0x51 = (u32) shot_style < 0x51U;
                    if (shot_style == 0x50) {
                        fixed_shot = true;
                    } else if (style_below_0x51 != 0) {
                        fixed_shot = (shot_style == 0x40);
                    } else {
                        fixed_shot = (shot_style == 0x60);
                    }
                }
                u32 shot_variant;
                s32 shot;
                if (fixed_shot) {
                    shot = 4;
                    shot_variant = 0x30;
                } else {
                    const s32 roll = native::math_next_random();
                    const u32 roll_bits = (u32) roll;
                    const s32 roll_parity = (s32) (roll_bits - (u32) (((s32) (roll_bits + (roll_bits >> 0x1F)) >> 1) * 2));
                    shot_variant = nm::ref<u8>(kStageShotVariantTable + (u32) roll_parity);
                    shot = 1;
                }
                native::cam_move_menu(shot, (s32) shot_variant);
                // Let go of a sound still held from the step before.
                nm::camera_focus_blend() = 0;
                native::wrs_clear_scene_slots_80106438();
                const s32 held_sound = nm::entrance_held_sound();
                if (held_sound >= 0) {
                    native::aud_stop_sound(held_sound);
                    nm::entrance_held_sound() = -1;
                }
                nm::entrance_step_time() = 0;
                break;
            }
            case 2: {   // the video again, or straight on when there is none
                nm::scene_arena() = 0;
                native::scene_show_arena(0);
                native::close_scene_show(0);
                native::cam_set_scene_light(0, 0);
                const u32 entering_x4 = (u32) ((s32) nm::entering_entrant() * 4);
                const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entering_x4);
                const s32 costume = nm::ref<s32>(nm::addr::match_slot_costumes + entering_x4);
                const s32 clip_id = (s32) native::misc_entrance_video(superstar, costume);
                nm::video_time() = 0;
                nm::video_entry() = 0;
                nm::ref<s32>(nm::addr::vid_num) = 0;
                const s32 no_video = native::media_video_select(clip_id) == 0;
                step += no_video;
                break;
            }
            case 3: {   // the close shot
                const u32 entrant_x4 = (u32) (entrant * 4);
                const s32 roster_rec = native::mn_superstar_roster_record(
                    nm::ref<s32>(nm::addr::match_slot_superstars + entrant_x4),
                    nm::ref<s32>(nm::addr::match_slot_costumes + entrant_x4));
                u8 info_buffer[0x40]{};
                native::parts_unpack_host(roster_rec + 0x31, info_buffer);
                // The stage phase mode is 0xB when the byte read back is 0x1C, else -1.
                const s32 info_byte = static_cast<s8>(info_buffer[0x39]);
                s32 stage_phase_mode = -1;
                if ((info_byte - 1) == 0x1B) {
                    stage_phase_mode = 0xB;
                }
                nm::ref<s32>(nm::addr::entrance_stage_phase_mode) = stage_phase_mode;
                const u32 entrant_x4_again = (u32) (entrant * 4);
                const s32 stage_style = native::media_entrance_fx(
                    nm::ref<s32>(nm::addr::match_slot_superstars + entrant_x4_again),
                    nm::ref<s32>(nm::addr::match_slot_costumes + entrant_x4_again));
                const s32 venue = nm::venue();
                const s32 phase_mode = nm::ref<s32>(nm::addr::entrance_stage_phase_mode);
                ent::close_shot_effects(venue, stage_style & 0xF, phase_mode);
                const s32 venue_now = nm::venue();
                const s32 close_scene = ent::close_byte(venue_now);   // arena_close_scene_table for stock arenas
                nm::scene_arena() = close_scene;
                ent::close_shot_shown();   // the arena in a full-arena entrance; else show_arena(0), close_scene_show(1)
                native::ui_start_fade_from_full();
                nm::effects_flag() = 0;
                native::cam_set_scene_light(0, 0);
                native::gta_pick_entrance_walk_path();
                native::cam_pick_unused_random_shot();
                nm::camera_focus_blend() = 0;
                break;
            }
            case 4:     // the walk to the ring
                native::scene_show_arena(1);
                native::close_scene_show(0);
                nm::scene_arena() = 0;
                native::ui_start_fade_from_full();
                native::cam_move_menu(4, 0xE);
                nm::camera_focus_blend() = 0x100;
                native::tfs_pick_entrance_path_by_superstar();
                nm::entrance_shot_phase() = 0;
                native::wrs_clear_scene_slots_80106438();
                break;
            case 5:     // sub-step 5 is never picked here; retained for completeness
                nm::scene_arena() = 0;
                native::scene_show_arena(1);
                native::close_scene_show(0);
                native::wrs_clear_scene_slots_80106438();
                break;
            }
        }
        fullent::on_step_picked(step, substep, entrant);
        native::misc_restart_effect_particles();
        // Skip aiming camera_focus onto stale Sub-step 1 camera on Sub-step 3 entry (eliminates frame-0 jump!)
        if (!(substep == 3 && fullent::enabled())) {
            native::maf_aim_entrance_camera_focus(0xFFu);
        }
    }
    // Step 26: nothing left to play. It is passed on as step 29, or as 26 itself when the in-ring intro is skipped to.
    if (step == 0x1A) {
        if (!fullent::skip_to_in_ring_intro() || fullent::career_skip_ring_intros_active() || fullent::career_pre_cutscene_handoff_active()) {
            step = 0x1D;
        }
        fullent::on_step_picked(step, -1, -1);
    }
    return step;
}

// The full-arena entrance's entrance_effect_sets: the same choice and build, except that the stage's own set keeps
// offset 0 (the close sets are placed at the stage) and the sets come from the entrance's own effect table.
void entrance_effect_sets_full(s32 arg0, s32 arg1, s32 arg2) {
    if (arg0 >= 0) {
        // -1 = no set. Track up to two chosen sets with their variants and offsets.
        s32 sets[2] = { -1, -1 };
        s32 variants[2] = { 0, 0 };
        s32 offsets[2] = { 0, 0 };
        if (arg0 < 0xA) {
            if (arg2 < 5) {
                if (arg2 >= 0) {
                    sets[1] = arg0 + 0x14;
                    variants[1] = arg2;
                }
            } else {
                sets[1] = arg2 - 5;
            }
        } else if (arg0 < 0x14) {
            if ((arg1 >= 0) && !arcade_arenas_own_pieces()) {   // no stock stage spotlight flares on custom stages
                sets[0] = arg0;
                if (((arg1 == 2) | (arg1 == 9)) != 0) {
                    variants[0] = 1;
                }
            }
            if (arg2 >= 5) {
                sets[1] = arg2 - 5;
            } else if (arg2 >= 0) {
                sets[1] = arg0 + 0xA;
                variants[1] = arg2;
                offsets[1] = 0;   // the stage's own set where it stands: the close sets are placed at the stage
            }
        }
        native::eng_reset_effect_particles();
        if ((sets[0] < 0) && (sets[1] < 0)) {
            nm::effect_colour_mode() = -1;
            nm::scene_effects_state() = -1;
            return;
        }
        // Build each chosen set's records, one run after the other (a record is 0xF4 bytes).
        s32 record = static_cast<s32>(kEffectRecordsBase);
        nm::scene_effects_state() = 0;
        nm::effect_highest_flag7_group() = 0;
        nm::effect_group_set() = 1;
        nm::effect_colour_mode() = arg1;
        nm::effect_record_count() = 0;
        for (s32 set_idx = 0; set_idx < 2; ++set_idx) {
            const s32 set = sets[set_idx];
            if (set >= 0) {
                record += native::ovl_add_effect_records_from_set(
                    P<void>(ent::fx_table() + static_cast<u32>(set * 8)),
                    P<P<u8>>(static_cast<u32>(record)),
                    variants[set_idx],
                    offsets[set_idx]) * 0xF4;
            }
        }
        // Hide the records left over, up to 32.
        s32 record_count = nm::effect_record_count();
        if (record_count < 0x20) {
            u32 unused_addr = static_cast<u32>(record);
            do {
                const nm::view::EffectRecordView unused_rec(unused_addr);
                const u8 flags = unused_rec.bone_hidden_u();
                record_count += 1;
                unused_rec.bone_next() = P<void>(0u);
                unused_rec.bone_hidden_u() = static_cast<u8>(flags | 0x80u);
                unused_addr += 0xF4u;
            } while (record_count < 0x20);
        }
        if (nm::effects_flag() != 0) {
            native::core_prewarm_effect_particles();
        }
        return;
    }
    nm::scene_effects_state() = -1;
}

// One frame of the entrance sequence at step arg0: the opening (1), the four entrants' six sub-steps (2 to 25), the
// in-ring introductions (26 to 30) and a few short sequences. A step fades, waits on its clock (front_end_timer) or the
// pad, keeps its phase in save_screen_kind (a front-end word this sequence borrows), and names the next step.
void run_entrance_step(s32 arg0) {
    // The clock stops at 0x7FFF. Then the calls every step shares, and the full-entrance code's chance to take the frame.
    if (nm::front_end_timer() >= 0x7FFF) {
        nm::front_end_timer() = 0x7FFF;
    }
    native::util_always_zero_800DD668();
    nm::entrance_frame_sound() = -1;
    native::brc_set_entrance_flag_80104CFC();
    native::crowd_entrance_music();
    native::awa_step_keyframe_track();
    if (fullent::run_step_pre(arg0)) {
        return;
    }
    // ---- Endings several steps share ----
    // Leave this step for `next_step`, with the step's clock and phase cleared.
    auto start_next_step = [&](s32 next_step) {
        native::chs_advance_entrance_sequence(next_step);
        nm::save_state() = 0;
        nm::save_screen_kind() = 0;
        nm::front_end_timer() = 0;
        nm::save_request() = 0;
    };
    // Fade the screen out at `fade_speed`; when the fade is over, set the clock to `clock_after` and mark the phase done (bit 0).
    auto fade_out_and_finish = [&](s32 fade_speed, s32 clock_after) {
        if (native::chs_step_fade_toward(0xFF, fade_speed) == 0) {
            const s32 phase_bits = nm::save_screen_kind();
            nm::front_end_timer() = clock_after;
            nm::save_screen_kind() = (s32) (phase_bits | 1);
        }
    };
    // The tail of sub-steps 1, 3 and 4.
    auto tick_step_clock = [&]() {
        native::util_always_zero_800DD668();
        native::util_always_zero_800DD668();
    };
    switch (arg0) {
    case 0x22:
        native::show_opening_tick();
        break;
    case 0x1: {     // the entrances begin
        const s32 venue = nm::venue();
        nm::screen_fade() = -0xFF;
        nm::greyscale_mode() = 0;
        ent::entrances_begin(venue);   // the close scene (venue + 10) only without a stage
        if (native::show_opening_try_begin(venue)) {
            nm::front_end_sequence() = 0x22;
            nm::front_end_timer() = 0;
            break;
        }
        native::brc_reset_entrance_sequence();
        break;
    }
    // Steps 2 to 25 are the four entrants' six sub-steps each (step = 2 + entrant * 6 + sub-step).
    case 0x2:       // sub-step 0, pre-entrance video (custom pre_entrance.mp4 OR stock Jericho countdown)
    case 0x8:
    case 0xE:
    case 0x14:
        nm::screen_fade() = 0;
        nm::actor_mode_3() = -4;
        nm::actor_mode_2() = -4;
        nm::actor_mode_1() = -4;
        nm::actor_modes() = -4;
        nm::actor_mode() = -4;
        native::cam_ease_light_colour(0, 0, 0, 0xFF);
        native::ovl_set_entrance_cast(0xF8);
        if (arcade_media_pre_entrance_active()) {
            const bool skip_pressed = (nm::front_end_timer() >= 8) && (native::hooks_page_wait(0) != 0);
            if (arcade_media_pre_entrance_finished() || skip_pressed) {
                arcade_media_stop_pre_entrance();
                start_next_step(1);
            }
        } else {
            native::media_video_select(-1);
            const bool skip_pressed = (nm::front_end_timer() >= 8) && (native::hooks_page_wait(0) != 0);
            if (nm::front_end_timer() >= 0xA6 || skip_pressed) {
                start_next_step(1);
            }
        }
        break;
    case 0x3:       // sub-step 1, on the stage
    case 0x9:
    case 0xF:
    case 0x15: {
        const s32 step_phase = nm::save_screen_kind();
        nm::entrant_word() = 0;
        if (!(step_phase & 1)) {
            // The stage's lights and its effect cues, by stage style; each cue fires on one exact frame of the clock.
            const u32 style = nm::entrance_stage_style_bits() & 0x70;
            switch (style) {
            case 0x10: {
                native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x40);
                const s32 clock = nm::front_end_timer();
                if (clock == 0x5A) {
                    native::tfs_trigger_effect_group(0);
                } else if (clock == 0x6E) {
                    native::cam_set_scene_light(-1, 0);
                }
                break;
            }
            case 0x20: {
                native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x40);
                const s32 clock = nm::front_end_timer();
                if (clock == 0x13B) {
                    native::tfs_trigger_effect_group(1);
                } else if (clock == 0x14A) {
                    native::cam_set_scene_light(-1, 0);
                } else {
                    // Before frame 300: cue 0 whenever (clock - 15) is the clock rounded down to a multiple of 28.
                    const s32 clock_now = nm::front_end_timer();
                    if (clock_now < 0x12C) {
                        const s32 cue_frame = ((s32) nm::front_end_timer() / 28) * 0x1C;
                        const s32 clock_less_15 = clock_now - 0xF;
                        if (clock_less_15 == cue_frame) {
                            native::tfs_trigger_effect_group(0);
                        }
                    }
                }
                break;
            }
            case 0x30: {
                native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x40);
                const s32 clock = nm::front_end_timer();
                if (clock == 0x6E) {
                    native::tfs_trigger_effect_group(1);
                } else if (clock == 0x5A) {
                    native::tfs_trigger_effect_group(0);
                } else if (clock == 0x82) {
                    native::tfs_trigger_effect_group(2);
                }
                break;
            }
            case 0x40:
                native::cam_ease_light_colour(0x20, 0x20, 0x20, 0x40);
                if (nm::front_end_timer() == 0x96) {
                    native::tfs_trigger_effect_group(0);
                }
                break;
            case 0x50:
                native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x40);
                if (nm::front_end_timer() == 0xB4) {
                    native::tfs_trigger_effect_group(0);
                }
                break;
            case 0x60:
                native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x40);
                if (nm::front_end_timer() == 0x12C) {
                    native::tfs_trigger_effect_group(0);
                }
                break;
            }
            nm::actor_mode_3() = -0xA;
            nm::actor_mode_2() = -0xA;
            nm::actor_mode_1() = -0xA;
            nm::actor_modes() = -0xA;
            nm::actor_mode() = -0xA;
            native::cam_set_actor_light(-1, 0, 0x3E8, 0, 0xFF, 0x80);
            native::ui_step_fade_down();
            if (nm::save_screen_kind() != 0) {
                fade_out_and_finish(0x10, 0x100);
            } else {
                // Fade in, then wait out the stage step (or a skip); the pad decides what follows.
                const s32 fading = native::chs_step_fade_toward(0, 8);
                if ((fading == 0) && ((nm::front_end_timer() >= nm::entrance_stage_step_frames()) || (native::hooks_page_wait(0) != 0))) {
                    const s32 pad = nm::pad_pressed();
                    if (pad & 0x1000) {
                        nm::save_screen_kind() = 0x80;
                    } else if (!(pad & 0xC000)) {
                        nm::save_screen_kind() = 1;
                        nm::front_end_timer() = 0x100;
                    } else {
                        nm::save_screen_kind() = 0x40;
                    }
                }
            }
        } else {
            native::chs_advance_entrance_sequence(5);
        }
        tick_step_clock();
        break;
    }
    case 0x4:       // sub-step 2, the video again: on to sub-step 4 once the clock reaches 210
    case 0xA:
    case 0x10:
    case 0x16:
        native::media_video_select(-1);
        nm::screen_fade() = 0;
        nm::actor_mode_3() = -4;
        nm::actor_mode_2() = -4;
        nm::actor_mode_1() = -4;
        nm::actor_modes() = -4;
        nm::actor_mode() = -4;
        native::cam_ease_light_colour(0, 0, 0, 0xFF);
        native::ovl_set_entrance_cast(0xF8);
        if (nm::front_end_timer() >= 0xD2) {
            start_next_step(4);
        }
        break;
    case 0x5:       // sub-step 3, the close shot
    case 0xB:
    case 0x11:
    case 0x17: {
        native::entrances_lighting();
        const s32 step_phase = nm::save_screen_kind();
        nm::entrant_word() = (s32) (nm::entering_entrant() << 8);
        if (!(step_phase & 1)) {
            nm::actor_mode_3() = -4;
            nm::actor_mode_2() = -4;
            nm::actor_mode_1() = -4;
            nm::actor_modes() = -4;
            nm::actor_mode() = -4;
            native::ui_step_fade_down();
            native::ovl_set_entrance_cast(0xF8);
            native::caa_step_entrance_stage_phases();
            if (nm::save_screen_kind() == 0) {
                // The shot lasts 336 frames, or 432 when bit 12 of the entrance style is set.
                s32 shot_frames = 0x150;
                if (nm::entrance_style() & 0x1000) {
                    shot_frames = 0x1B0;
                }
                const s32 fading = native::chs_step_fade_toward(0, 8);
                if ((fading == 0) && ((nm::front_end_timer() >= shot_frames) || (native::hooks_page_wait(0) != 0))) {
                    const s32 pad = nm::pad_pressed();
                    if (pad & 0x1000) {
                        nm::save_screen_kind() = 0x80;
                    } else if (!(pad & 0xC000)) {
                        nm::save_screen_kind() = 2;
                    } else {
                        nm::save_screen_kind() = 0x40;
                    }
                }
            } else {
                fade_out_and_finish(0x10, 0);
            }
        } else {
            native::chs_advance_entrance_sequence(3);
        }
        tick_step_clock();
        break;
    }
    case 0x6:       // sub-step 4, the walk to the ring
    case 0xC:
    case 0x12:
    case 0x18: {
        // QA-14: Keep the lower-third entrance nameplate visible across the first camera cut (stage -> ramp)
        // for its full TV-style hold & smooth fade-out (timer 1..0x90), rather than cancelling on cut.
        // On ring-only arenas (sub-step 3 skipped), drive directly from front_end_timer 1..0x90.
        if (arcade_arenas_no_stage()) {
            const s32 np_t = nm::front_end_timer();
            nm::entrant_word() = (np_t >= 1 && np_t <= 0x90)
                ? ((s32) (nm::entering_entrant() << 8) | (np_t & 0xFF))
                : 0;
        } else {
            nm::entrant_word() = fullent::step_ramp_nameplate(nm::entering_entrant());
        }
        native::entrances_lighting();
        if (!(nm::save_screen_kind() & 1)) {
            nm::actor_mode_3() = -0xA;
            nm::actor_mode_2() = -0xA;
            nm::actor_mode_1() = -0xA;
            nm::actor_modes() = -0xA;
            nm::actor_mode() = -0xA;
            native::ui_step_fade_down();
            native::ovl_set_entrance_cast(0xF8);
            native::entrances_camera_shots();
            if (nm::save_screen_kind() != 0) {
                fade_out_and_finish(0x10, 0);
            } else {
                const s32 fading = native::chs_step_fade_toward(0, 8);
                if ((fading == 0) && ((nm::entrance_actor_phases() >= 0xF) || (native::hooks_page_wait(0) != 0))) {
                    const s32 pad = nm::pad_pressed();
                    if (pad & 0x1000) {
                        nm::save_screen_kind() = 0x80;
                    } else if (pad & 0xC000) {
                        nm::save_screen_kind() = 0x40;
                    } else {
                        nm::save_screen_kind() = 0x10;
                    }
                }
            }
        } else {
            native::chs_advance_entrance_sequence(2);
        }
        tick_step_clock();
        break;
    }
    case 0x7:       // sub-step 5
    case 0xD:
    case 0x13:
    case 0x19:
        if (!(nm::save_screen_kind() & 1)) {
            native::ui_step_fade_down();
            native::cam_set_actor_light(-1, 0, 0x3E8, 0, 0xFF, 0x80);
            nm::actor_mode_3() = -5;
            nm::actor_mode_2() = -5;
            nm::actor_mode_1() = -5;
            nm::actor_modes() = -5;
            nm::actor_mode() = -5;
            native::awa_show_entrance_caption();
            if (nm::save_screen_kind() == 0) {
                const s32 fading = native::chs_step_fade_toward(0, 8);
                if ((fading == 0) && ((nm::front_end_timer() >= 0x100) || (native::hooks_page_wait(0) != 0))) {
                    if (nm::pad_pressed() & 0x1000) {
                        nm::save_screen_kind() = 0x80;
                    } else {
                        nm::save_screen_kind() = 0x40;
                    }
                }
            } else {
                fade_out_and_finish(0xA, 0);
            }
        } else {
            native::chs_advance_entrance_sequence(1);
        }
        break;
    case 0x1A: {    // the entrance steps are over: set up the in-ring introductions
        nm::front_end_actor_mode() = 2;
        nm::actor_mode_3() = -0xB;
        nm::actor_mode_2() = -0xB;
        nm::actor_mode_1() = -0xB;
        nm::actor_modes() = -0xB;
        nm::actor_mode() = -0xB;
        const s32 match_type = nm::match_type();
        s32 men_count;
        if ((match_type & 0x10) || ((match_type & 0x81) == 1)) {
            men_count = 2;
        } else {
            men_count = 3;
            if (((match_type & 0x81) != 0x81) && ((match_type & 0x80) || !(match_type & 0xC))) {
                men_count = 4;
            }
        }
        nm::scene_men_count() = men_count;
        native::ssd_place_all_men_for_ring_intros(-1);
        nm::scene_arena() = 0;
        native::misc_restart_effect_particles();
        native::scene_show_arena(1);
        native::util_always_zero_80018210();
        native::util_always_zero_80018240();
        native::cam_start_menu_move(0, 0x17);
        const s32 sequence = nm::front_end_sequence();
        nm::camera_focus_blend() = 0;
        nm::front_end_timer() = 0;
        nm::save_screen_kind() = 0;
        nm::front_end_sequence() = (s32) (sequence + 1);
        break;
    }
    case 0x1B: {    // wait until brc_send_match_rule_codes answers 0, then start with the first man
        nm::actor_mode_3() = -0xB;
        nm::actor_mode_2() = -0xB;
        nm::actor_mode_1() = -0xB;
        nm::actor_modes() = -0xB;
        nm::actor_mode() = -0xB;
        native::ssd_place_all_men_for_ring_intros(0);
        native::chs_step_fade_toward(0, 8);
        const s32 waiting = native::brc_send_match_rule_codes();
        if (waiting == 0) {
            const s32 sequence = nm::front_end_sequence();
            nm::front_end_timer() = 0;
            nm::save_screen_kind() = 0;
            nm::entering_entrant() = 0;
            nm::front_end_sequence() = (s32) (sequence + 1);
            native::cam_start_entrance_end(0);
        } else if (native::hooks_page_wait(0) != 0) {
            nm::front_end_sequence() = 0x1D;
        }
        break;
    }
    case 0x1C: {    // the introductions, one man at a time
        nm::actor_mode_3() = -0xB;
        nm::actor_mode_2() = -0xB;
        nm::actor_mode_1() = -0xB;
        nm::actor_modes() = -0xB;
        nm::actor_mode() = -0xB;
        native::ui_step_fade_down();
        native::ssd_place_all_men_for_ring_intros(0);
        if (nm::save_screen_kind() & 0xF0) {
            if (native::util_always_minus_one_80018220() & 0x8000) {
                nm::front_end_sequence() = 0x1D;
            }
        } else {
            native::maf_aim_entrance_camera_focus((u32) (s32) nm::entering_entrant());
            // This man's phase (entrance_actor_phases): -2 and -1 lead in, 1 to 8 step through to 9, where the next man starts.
            const s32 man_phase = nm::ref<s32>(nm::addr::entrance_actor_phases + (u32) ((s32) nm::entering_entrant() * 4));
            switch (man_phase) {
            case -2: {
                const s32 man = nm::entering_entrant();
                const u32 man_x4 = (u32) (man * 4);
                nm::ref<s32>(nm::addr::entrance_actor_phases + man_x4) = (s32) (nm::ref<s32>(nm::addr::entrance_actor_phases + man_x4) + 1);
                native::wrs_send_corner_intro_code(man);
                break;
            }
            case -1: {
                const s32 sound_state = native::util_always_minus_one_80018220();
                if (sound_state & 0x8000) {
                    const s32 man = nm::entering_entrant();
                    const u32 man_x4 = (u32) (man * 4);
                    nm::ref<s32>(nm::addr::entrance_actor_phases + man_x4) = (s32) (nm::ref<s32>(nm::addr::entrance_actor_phases + man_x4) + 1);
                    native::wr_send_match_kind_intro_code(man);
                }
                break;
            }
            case 1:
                if (nm::front_end_timer() == 0x3C) {
                    nm::ref<s32>(nm::addr::entrance_actor_phases + (u32) ((s32) nm::entering_entrant() * 4)) = 3;
                }
                break;
            case 3:
                if (nm::front_end_timer() == 0x64) {
                    nm::ref<s32>(nm::addr::entrance_actor_phases + (u32) ((s32) nm::entering_entrant() * 4)) = 4;
                }
                [[fallthrough]];    // phase 3 makes the same call as phases 4 to 6
            case 4:
            case 5:
            case 6:
                native::hooks_sprite_request(native::wh_slot_superstar_name(nm::entering_entrant()), 0xF0, 0xB4, 0x8030, 0x800);
                break;
            case 7: {
                native::hooks_sprite_request(native::wh_slot_superstar_name(nm::entering_entrant()), 0xF0, 0xB4, 0x8030, 0x800);
                const s32 sound_state = native::util_always_minus_one_80018220();
                if (sound_state & 0x8000) {
                    const s32 man = nm::entering_entrant();
                    nm::front_end_timer() = 0;
                    nm::ref<s32>(nm::addr::entrance_actor_phases + (u32) (man * 4)) = 8;
                }
                break;
            }
            case 8:
                if (nm::front_end_timer() == 0x1E) {
                    nm::ref<s32>(nm::addr::entrance_actor_phases + (u32) ((s32) nm::entering_entrant() * 4)) = 9;
                }
                break;
            }
            const s32 skip = native::hooks_page_wait(0);
            if (skip != 0) {
                nm::front_end_sequence() = 0x1D;
                break;
            }
            const u32 man_x4 = (u32) ((s32) nm::entering_entrant() * 4);
            if (nm::ref<s32>(nm::addr::entrance_actor_phases + man_x4) >= 9) {
                const s32 men_done = nm::save_screen_kind();
                const s32 men_count = nm::scene_men_count();
                nm::front_end_timer() = 0;
                nm::ref<s32>(nm::addr::entrance_actor_phases + man_x4) = -2;
                const s32 next_man = men_done + 1;
                nm::save_screen_kind() = next_man;
                if (next_man >= men_count) {
                    nm::save_screen_kind() = 0x10;
                    native::ui_start_fade_from_full();
                    nm::camera_focus_blend() = 0;
                    native::cam_start_menu_move(0, 0x22);
                } else {
                    nm::entering_entrant() = next_man;
                    native::cam_start_entrance_end(next_man);
                }
            }
        }
        break;
    }
    case 0x1D:      // fade out of the introductions
        nm::actor_mode_3() = -0xB;
        nm::actor_mode_2() = -0xB;
        nm::actor_mode_1() = -0xB;
        nm::actor_modes() = -0xB;
        nm::actor_mode() = -0xB;
        native::ssd_place_all_men_for_ring_intros(0);
        native::ui_step_fade_down();
        if (native::chs_step_fade_toward(0xFF, 4) == 0) {
            nm::front_end_sequence() = 0x1E;
        }
        break;
    case 0x1E: {    // leave for the match
        native::util_empty_80018218();
        native::util_empty_80018248();
        ent::entrances_end();   // leaving the entrances for the match
        nm::screen_fade() = 0xFF;
        native::tfs_stop_tracked_sounds();
        const s32 held_sound = nm::entrance_held_sound();
        if (held_sound >= 0) {
            native::aud_stop_sound(held_sound);
            nm::entrance_held_sound() = -1;
        }
        nm::front_end_sequence() = 0;
        nm::front_end_mode() = -2;
        break;
    }
    case 0x1F: {    // set-up for one more entrant (sls_match_winner_slot names him; none left ends the sequence)
        const s32 venue = nm::venue();
        nm::greyscale_mode() = 0;
        nm::scene_arena() = 0;
        ent::entrances_end();
        native::arena_scene_entry(venue);
        native::scene_show_arena(1);
        nm::front_end_actor_mode() = 2;
        nm::entering_entrant() = native::sls_match_winner_slot();
        native::qcs_set_entrant_belt_flags();
        if (nm::entering_entrant() >= 0) {
            nm::front_end_sequence() = 0x20;
            nm::save_screen_kind() = 0;
            nm::save_request() = 0;
            nm::front_end_timer() = 0;
        } else {
            nm::front_end_sequence() = 0;
        }
        break;
    }
    case 0x20:
        nm::front_end_sequence() = 0;
        break;
    case 0x21: {    // that entrant's scene
        if (!(nm::save_screen_kind() & 1)) {
            native::ui_step_fade_down();
            nm::actor_mode_3() = -8;
            nm::actor_mode_2() = -8;
            nm::actor_mode_1() = -8;
            nm::actor_modes() = -8;
            nm::actor_mode() = -8;
            native::awa_show_entrance_caption();
            if (nm::save_screen_kind() != 0) {
                fade_out_and_finish(0xA, 0);
            } else {
                const s32 fading = native::chs_step_fade_toward(0, 8);
                if ((fading == 0) && ((nm::front_end_timer() >= 0x100) || (native::hooks_page_wait(0) != 0))) {
                    if (nm::pad_pressed() & 0x1000) {
                        nm::save_screen_kind() = 0x80;
                    } else {
                        nm::save_screen_kind() = 0x40;
                    }
                }
            }
        } else if ((nm::match_type() & 2) && (nm::save_request() == 0)) {
            const s32 entrant = nm::entering_entrant();
            nm::save_request() = 1;
            nm::front_end_sequence() = 0x20;
            nm::entering_entrant() = (s32) (entrant + 1);
        } else {
            nm::front_end_sequence() = 0;
        }
        break;
    }
    case 0x23:      // set-up of the scene whose actors all run in mode -1 (played by step 0x24)
        nm::effect_group() = 0xFF;
        nm::front_end_actor_mode() = 2;
        nm::greyscale_mode() = 0;
        nm::actor_mode_3() = -1;
        nm::actor_mode_2() = -1;
        nm::actor_mode_1() = -1;
        nm::actor_modes() = -1;
        nm::actor_mode() = -1;
        nm::camera_focus_blend() = 0;
        nm::move_preview_flags() = -1;
        nm::entrance_caption_sound_played() = 0;
        nm::front_end_sequence() = 0x24;
        nm::front_end_timer() = 0;
        native::gam_set_up_after_match_screen();
        nm::camera_focus_blend() = 0;
        nm::entrant_word() = 0;
        nm::ref<s32>(nm::addr::entrance_stream_extra_flag) = -1;
        nm::ref<s32>(nm::addr::used_camera_shots_extra) = 0;
        nm::used_camera_shots() = 0;
        native::util_always_zero_80018210();
        nm::animation_sound_events() = 1;
        nm::screen_fade() = -0xFF;
        nm::entrance_fade_target() = 0;
        break;
    case 0x24: {    // that scene, until its clock reaches 0x4000 and ssd_finish_after_match_screen names the next sequence step
        nm::actor_mode_3() = -1;
        nm::actor_mode_2() = -1;
        nm::actor_mode_1() = -1;
        nm::actor_modes() = -1;
        nm::actor_mode() = -1;
        native::ama_run_after_match_screen();
        if ((u32) (nm::front_end_timer() - 0x3800) < 0x800U) {
            nm::front_end_timer() = 0x3000;
        }
        if (nm::front_end_timer() >= 0x4000) {
            nm::front_end_timer() = 0x4000;
            const s32 next_sequence = native::ssd_finish_after_match_screen();
            if (next_sequence != 0) {
                nm::move_preview_flags() = -1;
                nm::actor_mode_3() = -1;
                nm::actor_mode_2() = -1;
                nm::actor_mode_1() = -1;
                nm::actor_modes() = -1;
                nm::actor_mode() = -1;
                native::cam_start_menu_move(1, 1);
                native::scene_show_arena(0);
                nm::scene_arena() = -1;
                native::tfs_stop_tracked_sounds();
                native::util_empty_80018218();
                nm::front_end_sequence() = next_sequence;
                nm::front_end_timer() = 0;
            }
        } else {
            const s32 fading = native::chs_step_fade_toward(nm::entrance_fade_target(), 0x10);
            if ((fading == 0) && (nm::league_end_question_done() == 0) && (native::hooks_page_wait(0) != 0)) {
                nm::front_end_timer() = 0x4000;
            }
        }
        break;
    }
    case 0x28:
        nm::front_end_sequence() = 0;
        nm::front_end_mode() = -1;
        break;
    case 0x6F:
        if (native::chs_step_fade_toward(0, 8) == 0) {
            nm::front_end_sequence() = 0;
        }
        break;
    case 0x75: {    // fade to +/-0xFF (the sign of the screen fade), then the next sequence step
        s32 fade_target = 0xFF;
        if (nm::screen_fade() < 0) {
            fade_target = -0xFF;
        }
        nm::entrance_fade_target() = fade_target;
        const s32 fading = native::chs_step_fade_toward(nm::entrance_fade_target(), 8);
        if (fading == 0) {
            const s32 sequence = nm::front_end_sequence();
            nm::front_end_timer() = 0;
            nm::front_end_sequence() = (s32) (sequence + 1);
        }
        break;
    }
    default:
        nm::front_end_mode() = -1;
        nm::return_screen() = 2;
        nm::front_end_sequence() = 0;
        nm::screen_fade() = 0xFF;
        break;
    }
    // After the step: the full-entrance code again, then the sound a step asked for this frame.
    fullent::run_step_post(arg0);
    const s32 frame_sound = nm::entrance_frame_sound();
    if (frame_sound >= 0) {
        native::aud_play_menu_sound((s32) (s16) frame_sound);
    }
}

// One frame of scene actor arg0 (a 0x318-byte record; arg1 = the turn of the default light): advances and poses its
// animation, places its shadow by the actor mode, and applies a change of light the actor has waiting.
void scene_actor_frame(s32 arg0, s32 arg1) {
    const nm::view::SceneActorView actor =
        nm::view::SceneActorView(nm::ref<u32>(nm::addr::scene_actors))[arg0];
    const s32 pose_word = static_cast<s32>(static_cast<u16>(static_cast<u32>(static_cast<s32>(actor.draw_flags())) & 0xFFFFu));
    const s32 actor_idx = static_cast<s32>(static_cast<s16>(arg0));
    actor.facing() = static_cast<s32>(actor.facing() & 0xFFF);
    native::skel_show(actor_idx, pose_word);
    // State 0x80: nothing more to do.
    if (actor.draw_flags() != 0x80) {
        // The animation for the actor's motion; the frame restarts at 0 once it is past the animation's length.
        const s32 motion = actor.animation();
        const s32 animation = static_cast<s32>(native::ssd_actor_animation_file(actor.ptr(), motion));
        actor.anim_file() = static_cast<s16>(animation);
        const s32 length = native::movex_anim_frames(static_cast<s32>(static_cast<s16>(animation)));
        const s32 frame = actor.frame();
        actor.length() = static_cast<s16>(length);
        if (static_cast<s32>(static_cast<s16>(length)) < frame) {
            actor.frame() = 0;
            actor.start_frame() = 0;
        }
        ent::pose(
            actor_idx,
            static_cast<s32>(actor.anim_file()),
            static_cast<s32>(actor.frame()),
            static_cast<s32>(actor.addr() + nm::field::SceneActor::x),
            static_cast<s32>(static_cast<s8>(static_cast<u16>(static_cast<s16>(actor.anim_change())) & 0xFFu)));
        s32 shadow_b;
        s32 shadow_a;
        // The shadow's two values (float bits): in state 4, 90.0 and the actor's y (0 unless its z is past 550); otherwise
        // both alike, by actor mode: 0.0 for modes -4 and -3, the actor's y for mode -6, else -1000.0.
        if (actor.draw_flags() == 4) {
            native::skel_visible(actor_idx);
            if (actor.z() > 550.0f) {
                shadow_a = 0x42B40000;
                shadow_b = actor.y_i();
            } else {
                shadow_a = 0x42B40000;
                shadow_b = 0;
            }
        } else {
            const s32 actor_mode = nm::actor_mode();
            if (static_cast<u32>(actor_mode + 4) < 2u) {
                shadow_a = 0;
            } else if (actor_mode == -6) {
                shadow_a = actor.y_i();
            } else {
                shadow_a = -0x3B860000;
            }
            shadow_b = shadow_a;
        }
        native::ringstage_place_shadow(
            actor_idx,
            ent::shadow_y(static_cast<s32>(actor.addr()), shadow_a),
            ent::shadow_y(static_cast<s32>(actor.addr()), shadow_b));
        // On to the next frame.
        const s32 light_changed = actor.light_request();
        const s32 next_frame = static_cast<u16>(static_cast<s16>(actor.frame())) + 1;
        actor.frame() = static_cast<s16>(next_frame);
        actor.start_frame() = static_cast<s16>(next_frame);
        // A change of light waiting: the default light (250, 1000, -1000) turned by arg1 at strength 0xFF and ambient 0x80,
        // or the actor's own vector and strengths when bit 15 of its word at +0x26A is set.
        if (light_changed != 0) {
            u32 ambient_value;
            if (!(actor.item_flags() & 0x8000u)) {
                const f32 light_angle = static_cast<f32>(static_cast<f64>(arg1 & 0xFF) * nm::f64_0p024543671875());
                (void) native::math_cosf(light_angle);
                (void) native::math_sinf(light_angle);
                native::cam_set_light_vector(static_cast<s32>(nm::addr::scene_actor_light_vector), 0x437A0000, 0x447A0000, -0x3B860000);
                nm::actor_light_strength() = 0xFF;
                ambient_value = 0x80;
            } else {
                native::cam_set_light_vector(
                    static_cast<s32>(nm::addr::scene_actor_light_vector),
                    __builtin_bit_cast(s32, static_cast<f32>(static_cast<s16>(actor.light_dir_x()))),
                    __builtin_bit_cast(s32, static_cast<f32>(static_cast<s16>(actor.light_dir_y()))),
                    __builtin_bit_cast(s32, static_cast<f32>(static_cast<s16>(actor.light_dir_z()))));
                nm::actor_light_strength() = static_cast<u8>(actor.light_310());
                ambient_value = actor.light_311();
            }
            nm::scene_light_ambient() = static_cast<s32>(ambient_value);
            const s32 light_strength = nm::actor_light_strength();
            const s32 ambient = nm::scene_light_ambient();
            native::cam_light_bone_tree(
                static_cast<s32>(nm::addr::model_slot_bones + static_cast<u32>(arg0 * 0x1810)),
                P<void>(nm::addr::scene_actor_light_vector),
                light_strength,
                ambient);
            actor.light_request() = 0;
        }
    }
}

// Writes the point to look at (arg1: x, y, z floats) for subject arg0: with bit 2 set, scene actor arg0 & 3, 140 above
// its place plus the place's lift; otherwise the 0xB24-byte wrestler record arg0 at wrestler_place_x, 50 above its place.
void scene_look_point(s32 arg0, P<void> arg1) {
    const nm::view::Vec3fView out(arg1);
    if (arg0 & 0x10) {
        const nm::view::SceneActorView actor =
            nm::view::SceneActorView(nm::ref<u32>(nm::addr::scene_actors))[arg0 & 0xF];
        out.y() = static_cast<f32>(static_cast<f32>(actor.y()) + 140.0f + ent::lift_of_place(actor.addr() + nm::field::SceneActor::x));
        out.x() = actor.x();
        out.z() = actor.z();
        return;
    }
    if (arg0 & 4) {
        const nm::view::SceneActorView actor =
            nm::view::SceneActorView(nm::ref<u32>(nm::addr::scene_actors))[arg0 & 3];
        out.y() = static_cast<f32>(static_cast<f32>(actor.y()) + 140.0f + ent::lift_of_place(actor.addr() + nm::field::SceneActor::x));
        out.x() = actor.x();
        out.z() = actor.z();
        return;
    }
    const u32 slot_offset = static_cast<u32>(arg0 * 0xB24);
    out.y() = static_cast<f32>(nm::ref<f32>(nm::addr::wrestler_place_y + slot_offset) + 50.0f);
    out.x() = nm::ref<f32>(nm::addr::wrestler_place_x + slot_offset);
    out.z() = nm::ref<f32>(nm::addr::wrestler_place_z + slot_offset);
}

}  // namespace native
