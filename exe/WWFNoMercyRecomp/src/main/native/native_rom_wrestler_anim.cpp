// native_rom_wrestler_anim.cpp -- Clean native C++ wrestler animation, combat,
// moveset pack/unpack, model slot, and front-end lifecycle helpers (Batch 70: 65 functions).
//
// Overview: mid-sized helpers around wrestlers in a match and their models.
//   - Animation: starting/advancing/finishing animation files and the per-slot stream reader.
//   - Combat rolls: counters, grapple struggles, ground escapes, tag-partner position rules.
//   - Movesets: bit-packed move/ability access, move choice lists and editor page hooks.
//   - Model slots: requests, fades, shadows, bleeding, extra parts.
//   - Top-level loops for the front end and the match overlay.

#include <cstdio>
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_hiac_anim.h"
#include "native_story_scene_slots.h"

extern "C" {
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
}

namespace {

constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;                  // stride 0x358

constexpr u32 kWrestlerStride = 0x358u;
constexpr u32 kMenuRowStride = 0x88u;

// Reads a signed 32-bit value at a game address.
inline s32 rd_s32(u32 a) { return *P<s32>(a); }
// Reads an unsigned 32-bit value at a game address.
inline u32 rd_u32(u32 a) { return *P<u32>(a); }
// Writes a signed 32-bit value at a game address.
inline void wr_s32(u32 a, s32 v) { *P<s32>(a) = v; }

} // namespace

namespace native {

// func_80109B84 (clear_scene_slots_80106438)
// Marks the four "other actor" entrance slots as empty (-1).
void wrs_clear_scene_slots_80106438(void) {
    for (u32 i = 0; i < 4u; ++i) {
        wr_s32(nm::addr::entrance_other_actor_superstar_0 + i * 4u, -1);
    }
}

// func_800005BC (remove_scheduler_client)
// Removes a client from the main scheduler.
void wrs_remove_scheduler_client(s32 client) {
    native::qcs_scheduler_remove_client((s32)nm::addr::main_scheduler, client);
}

// func_8011ABC8 (start_stage_effect)
// Starts a stage effect set on the current scene stage.
void wrs_start_stage_effect(s32 effect) {
    native::entrance_effect_sets((s32)nm::scene_stage(), 0, effect);
}

// func_80124914 (wobble_plate_corners)
// Wobbles a name plate: offsets its top and bottom corner pairs with wobble-table entries
// taken at different phase offsets.
void wrs_wobble_plate_corners(s32 phase, P<void> top, P<void> bottom) {
    s32 p3 = phase - 3;
    s32 p4 = p3 - 1;
    wr_s32(top.a + 0u, rd_s32(top.a + 0u) - rd_s32(nm::addr::f64_160_28 + (u32)((phase & 0xF) * 4)));
    wr_s32(top.a + 4u, rd_s32(top.a + 4u) + rd_s32(nm::addr::f64_160_28 + (u32)((p3 & 0xF) * 4)));
    s32 b4 = rd_s32(bottom.a + 4u);
    wr_s32(bottom.a + 0u, rd_s32(bottom.a + 0u) - rd_s32(nm::addr::f64_160_28 + (u32)((p4 & 0xF) * 4)));
    wr_s32(bottom.a + 4u, b4 + rd_s32(nm::addr::f64_160_28 + (u32)(((p4 - 3) & 0xF) * 4)));
}

// func_800D9960 (run_match_overlay)
// Runs the match, and runs it again for as long as it ends with the restart flag set.
void wrs_run_match_overlay(void) {
    s32 restart;
    do {
        wr_s32(nm::addr::match_restart, 0);
        native::gce_run_match();
        restart = rd_s32(nm::addr::match_restart);
    } while (restart != 0);
}

// func_8012FFF0 (finish_animation_file)
// Finishes an animation file: latches the end pose, adds the file's turn to the wrestler's
// facing, applies a lying end pose and settles his height.
void wrs_finish_animation_file(P<void> wrestler) {
    auto wv = nm::view::WrestlerView(wrestler);
    s32 facing = wv.facing();
    s32 turn = static_cast<s32>(
        (static_cast<u32>(static_cast<u8>(wv.anim_rec_byte(0u))) << 24) |
        (static_cast<u32>(static_cast<u8>(wv.anim_rec_byte(1u))) << 16) |
        (static_cast<u32>(static_cast<u8>(wv.anim_rec_byte(2u))) << 8) |
        static_cast<u32>(static_cast<u8>(wv.anim_rec_byte(3u))));
    wv.ended_pose() = wv.end_pose();
    wv.facing() = native::math_add_angles(facing, turn);
    native::gta_apply_lying_end_pose((s32)wrestler.a);
    native::hfs_settle_height_after_animation((s32)wrestler.a);
}

// func_80144318 (parameter_points_left)
// Parameter points still unspent in the editor: 15 minus the five kept choices.
s32 wrs_parameter_points_left(void) {
    s32 used = 0;
    for (u32 i = 0; i < 5u; ++i) {
        used += (s32)*P<u16>(nm::addr::choice_list_kept_choice + i * 2u);
    }
    return 0xF - used;
}

// func_80011B68 (load_animation_records)
// Allocates a block for the animation record file (0x2BF) and reads it in.
void wrs_load_animation_records(void) {
    const nm::FileInfo info = native::files_info_native(0x2BFu);
    s32 blk = static_cast<s32>(native::mem_heap_alloc(info.size).a);
    nm::anim_records() = static_cast<s32>(blk);
    native::files_read_native(0x2BF, blk);
}

// func_8001F1F0 (show_stage_quintet)
// Shows the five stage bones of a group by clearing their hidden bit.
void wrs_show_stage_quintet(s32 group) {
    s32 obj = group * 5;
    s32 end = (group + 1) * 5;
    if (obj < end) {
        u32 at = nm::addr::stage_quintet_bones + (u32)(group * 0x44C) + 0x18u;
        do {
            *P<u8>(at) &= 0x7Fu;
            ++obj;
            at += 0xDCu;
        } while (obj < end);
    }
}

// func_8001F264 (hide_stage_quintet)
// Hides the five stage bones of a group by setting their hidden bit.
void wrs_hide_stage_quintet(s32 group) {
    s32 obj = group * 5;
    s32 end = (group + 1) * 5;
    if (obj < end) {
        u32 at = nm::addr::stage_quintet_bones + (u32)(group * 0x44C) + 0x18u;
        do {
            *P<u8>(at) |= 0x80u;
            ++obj;
            at += 0xDCu;
        } while (obj < end);
    }
}

// func_800E7644 (moves_placeholder_text)
// Address of placeholder text `index` (0..4) from the moves text picture, or 0.
s32 wrs_moves_placeholder_text(u32 index) {
    if (index < 5u) {
        s32 texts = native::tfs_menu_text_picture(0x70, 0);
        if (texts != 0) {
            return texts + (s32)*P<u16>((u32)texts + index * 2u);
        }
    }
    return 0;
}

// func_800E859C (slot_choice_move_record)
// Address of the 8-byte move record behind a slot's move choice. Slots 0x27..0x2B use the
// following move; a negative slot indexes the choice list directly.
s32 wrs_slot_choice_move_record(s32 slot, s32 index) {
    s32 move;
    if (slot >= 0) {
        move = static_cast<s32>(native::wh_slot_choice_move(slot, index));
        if (slot < 0x2C && slot >= 0x27) {
            ++move;
        }
    } else {
        move = (s32)*P<u16>(rd_u32(nm::addr::choice_moves) + (u32)(index * 2));
    }
    return rd_s32(nm::addr::move_records_8) + move * 8;
}

// func_80111EC0 (reset_move_tally)
// Points the wrestler at his slot's move tally table and zeroes its 30 entries.
void wrs_reset_move_tally(P<void> wrestler) {
    s32 slot = (s32)nm::view::WrestlerView(wrestler).slot();
    nm::view::WrestlerView(wrestler).move_tally_index() = 0;
    u32 tally = nm::addr::move_tallies + (u32)(slot * 0x3C);
    nm::view::WrestlerView(wrestler).move_tally() = static_cast<s32>(tally);
    for (u32 i = 0; i < 0x1Eu; ++i) {
        u32 p = static_cast<u32>(nm::view::WrestlerView(wrestler).move_tally()) + i * 2u;
        nm::view::S8PairView(p).first() = 0;
        nm::view::S8PairView(p).second() = 0;
    }
}

// func_800E6020 (copy_wrestler_ground_place)
// Copies a slot's ground X/Z into `place`; mode > 0 then snaps the height to the floor,
// mode < 0 sets the height to 90.
void wrs_copy_wrestler_ground_place(s32 slot, P<void> place, s32 mode) {
    u32 rec = nm::addr::slot_model_place_block + (u32)(slot * 0xB24);
    nm::view::PlacementView(place).x() = nm::view::GroundPlaceRecView(rec).x();
    nm::view::PlacementView(place).z() = nm::view::GroundPlaceRecView(rec).z();
    if (mode > 0) {
        native::sls_set_floor_height_at((s32)place.a, 0);
        return;
    }
    if (mode < 0) {
        nm::view::PlacementView(place).y() = 90.0f;
    }
}

// func_800E845C (slot_choice_animation)
// Animation shown for a moveset slot's choice: via the move animation table for a given
// index, or (index < 0) for the choice currently stored in the edited moveset.
s32 wrs_slot_choice_animation(s32 slot, s32 index) {
    if (slot < 0) {
        u32 move = (u32)*P<u16>(rd_u32(nm::addr::choice_moves) + (u32)(index * 2));
        return (s32)*P<u16>(nm::addr::move_animation_table + move * 2u);
    }
    if (index >= 0) {
        s32 move = static_cast<s32>(native::wh_slot_choice_move(slot, index));
        return (s32)*P<u16>(nm::addr::move_animation_table + (u32)(move * 2));
    }
    u16 pick = *P<u16>(rd_u32(nm::addr::edited_moveset) + (u32)(slot * 2));
    return static_cast<s32>(native::tfs_slot_choice(slot, (s32)(pick & 0xFFFu)));
}

// func_800E8608 (slot_choice_move_flags)
// Flags word of the move behind a slot's choice (0 for a direct choice with no animation).
s32 wrs_slot_choice_move_flags(s32 slot, s32 index) {
    if (slot >= 0) {
        s32 rec = native::wrs_slot_choice_move_record(slot, index);
        return rd_s32((u32)rec + 4u);
    }
    if (native::wrs_slot_choice_animation(-1, index) != 0) {
        u32 move = (u32)*P<u16>(rd_u32(nm::addr::choice_moves) + (u32)(index * 2));
        return rd_s32(rd_u32(nm::addr::move_records_8) + move * 8u + 4u);
    }
    return 0;
}

// func_800ED820 (slot_of_first_champion)
// Match slot holding the story champion (slot 0 if none of the first four does).
s32 wrs_slot_of_first_champion(void) {
    s32 champ = (s32)nm::story_champion();
    for (s32 slot = 0; slot < 4; ++slot) {
        if (rd_s32(nm::addr::match_slot_superstars + (u32)(slot * 4)) == champ) {
            return slot;
        }
    }
    return 0;
}

// func_800ED91C (swap_one_two_unless_participant_in_slot_0)
// Swaps the values 1 and 2 unless the story participant is in match slot 0.
s32 wrs_swap_one_two_unless_participant_in_slot_0(s32 value) {
    if (rd_s32(nm::addr::match_slot_superstars) != (s32)nm::story_participant()) {
        if (value == 1) return 2;
        if (value == 2) return 1;
    }
    return value;
}

// func_8011A8A4 (animate_intro_at)
// Poses the intro scene at `frame_no`, clamped to [0, length], and returns the frame used.
s32 wrs_animate_intro_at(s32 frame_no) {
    u32 anim = rd_u32(nm::addr::intro_scene_animations + (u32)(rd_s32(nm::addr::intro_scene) * 4));
    s32 length = (s32)nm::view::RowFlagsTailView(anim).label();
    s32 clamped = (frame_no < 0) ? 0 : frame_no;
    if (length != 0 && clamped >= length) {
        clamped = length;
    }
    native::rom_animate_intro_layers(clamped);
    wr_s32(nm::addr::intro_animated_scene, rd_s32(nm::addr::intro_scene));
    return clamped;
}

// func_80134698 (put_pick_in_slot)
// Fills a match slot from a selection pick (superstar, controller, costume) and optionally
// copies the pick's 8 bytes of extras.
void wrs_put_pick_in_slot(s32 slot, s32 pick, s32 extra) {
    u32 pick_rec = nm::addr::select_picks + (u32)(pick * 0xC);
    u32 slot_off = (u32)(slot * 4);
    wr_s32(nm::addr::match_slot_superstars + slot_off, (s32)*P<s16>(pick_rec));
    wr_s32(nm::addr::match_slot_controllers + slot_off, (s32)nm::view::PartByte23View(pick_rec).b3());
    wr_s32(nm::addr::match_slot_costumes + slot_off, (s32)nm::view::PartByte23View(pick_rec).b2());
    if (extra != 0) {
        native::mem_copy_memory((s32)(pick_rec + 4u), (s32)(nm::addr::slot_extras + (u32)(slot * 8)), 8);
    }
}

// func_800EC7D8 (move_file_for_man)
// Animation file for a move as performed on `man`: the move's base file plus 1..4, chosen
// by a 2-bit code from the man's variant table (so it suits his body type).
s32 wrs_move_file_for_man(P<void> attacker, P<void> man, s32 move) {
    s32 move_now = move;
    s32 variant;
    if (move_now == 0) {
        variant = (s32)static_cast<s16>(nm::view::WrestlerView(attacker).move_variant());
        move_now = (s32)nm::view::WrestlerView(attacker).move_index();
    } else {
        s32 slot = (s32)nm::view::WrestlerView(attacker).slot();
        variant = (s32)*P<s16>(nm::addr::slot_move_variant_table + (u32)(slot * 0x448) + (u32)(move_now * 2));
    }
    s32 vr = (variant < 0) ? (variant + 3) : variant;
    u32 mi = static_cast<u32>(nm::view::WrestlerView(man).match_info());
    s32 tbl = (s32)nm::view::MatchInfoView(mi).move_variant_table_s();
    u8 byte_val = *P<u8>(nm::addr::move_variant_bits + (u32)(tbl * 0x2D0) + (u32)(vr >> 2));
    s32 shift = (6 - ((variant & 3) * 2)) & 31;
    return move_now + ((((s32)byte_val >> shift) & 3) + 1);
}

// func_8011E91C (start_actor_animation)
// Requests a scene actor's cast animation and records how many frames remain: the rest of
// the current animation if it is already playing, otherwise 1.
void wrs_start_actor_animation(s32 actor) {
    u32 rec = rd_u32(nm::addr::scene_actors) + (u32)(actor * 0x318);
    s32 cur_anim = (s32)nm::view::SceneActorView(rec).animation();
    s16 wanted = (s16)native::scene_cast_value_get(actor);
    nm::view::SceneActorView(rec).wanted_animation() = wanted;
    nm::view::SceneActorView(rec).anim_change() = 2;
    s32 frames = (cur_anim == (s32)wanted)
        ? ((s32)static_cast<u16>(nm::view::SceneActorView(rec).length()) - (s32)static_cast<u16>(nm::view::SceneActorView(rec).frame()))
        : 1;
    native::scene_frames_left_set(actor, (s16)frames);
}

// func_8013026C (advance_animation)
// Called when an animation ends: keeps going if a turning file follows; otherwise finishes
// the file and, if the wrestler ends lying down, starts the matching getting-up file.
void wrs_advance_animation(s32 wrestler) {
    u32 w = (u32)wrestler;
    if (native::awa_facing_after_turning_file(wrestler, 0) != 0) {
        nm::view::WrestlerView(w).flags_88() = (u16)(nm::view::WrestlerView(w).flags_88() | 1u);
        return;
    }
    native::wrs_finish_animation_file(wrestler);
    if (native::gta_apply_lying_end_pose(wrestler) != 0) {
        s32 ep = (s32)nm::view::WrestlerView(w).end_pose();
        native::ama_start_animation(wrestler, (s32)*P<s16>(nm::addr::getting_up_files + (u32)(ep * 2)), 1);
    }
}

// func_80136FBC (roll_ground_grapple_reversal)
// On an A, B, L or R press, rolls once per ground grapple for the downed man to reverse it.
// Not allowed for a CPU-flagged man or when only the attacker is in special.
void wrs_roll_ground_grapple_reversal(P<void> man, P<void> attacker, s32 pressed) {
    if (((nm::view::WrestlerView(man).meter_flags() & 4u) || !(nm::view::WrestlerView(attacker).meter_flags() & 4u)) && !(nm::view::WrestlerView(man).control_flags() & 1u)) {
        u8 gflags = nm::view::WrestlerView(attacker).grapple_flags();
        if (!(gflags & 4u) && (pressed & 0xC030)) {
            nm::view::WrestlerView(attacker).grapple_flags() = (u8)(gflags | 4u);
            if (native::gla_roll_chance_by_kind((s32)man.a, 0, 0) != 0) {
                nm::view::WrestlerView(attacker).grapple_flags() = (u8)(nm::view::WrestlerView(attacker).grapple_flags() | 8u);
            }
        }
    }
}

// func_80137F24 (count_tag_man_out_of_place)
// Counts frames a tag partner spends out of position; past the chosen limit he is flagged
// (bit 2) to be sent back. Resets when he is not marked out of place.
void wrs_count_tag_man_out_of_place(P<void> wrestler) {
    u8 tf = nm::view::WrestlerView(wrestler).tag_flags();
    if (tf & 1u) {
        s32 choice = (s32)static_cast<s8>(nm::tag_out_of_place_limit_choice());
        s32 cnt = nm::view::WrestlerView(wrestler).out_of_place_count() + 1;
        nm::view::WrestlerView(wrestler).out_of_place_count() = cnt;
        if ((s32)*P<s16>(nm::addr::tag_out_of_place_limits + (u32)(choice * 2)) < cnt) {
            nm::view::WrestlerView(wrestler).tag_flags() = (u8)(nm::view::WrestlerView(wrestler).tag_flags() | 2u);
        }
    } else {
        nm::view::WrestlerView(wrestler).tag_flags() = (u8)(tf & 0xFDu);
        nm::view::WrestlerView(wrestler).out_of_place_count() = 0;
    }
}

// func_80014DC8 (set_slot_bones_byte_1a)
// Sets byte 0x1A on all 28 bones of a model slot.
void wrs_set_slot_bones_byte_1a(s32 slot, s32 mode) {
    s32 s = (s32)(s16)slot;
    s32 m = mode & 0xFF;
    u32 at = nm::addr::model_slot_bones + (u32)(s * 0x1810);
    for (u32 i = 0; i < 0x1Cu; ++i, at += 0xDCu) {
        native::sh_set_bone_byte_1a((s32)at, m);
    }
}

// func_800ED518 (may_counter_move)
// Clears both wrestlers' tie-up bits, then rolls for the man to counter the attacker's
// move if the move is counterable. Returns 1 on a successful counter.
s32 wrs_may_counter_move(P<void> man, P<void> attacker) {
    nm::view::WrestlerView(attacker).tie_up_bits() = 0;
    nm::view::WrestlerView(man).tie_up_bits() = 0;
    u32 mv = static_cast<u32>(nm::view::WrestlerView(attacker).move_record());
    P<void> mi = nm::view::WrestlerView(man).match_info();
    if ((rd_s32(mv + 0x20u) & 1) && (nm::view::MatchInfoView(mi).ability_bits() & 0x1000) &&
        ((nm::view::WrestlerView(man).meter_flags() & 4u) || !(nm::view::WrestlerView(attacker).meter_flags() & 4u))) {
        if (native::gla_roll_chance_by_kind((s32)man.a, P<void>((s32)attacker.a), 8) != 0) {
            nm::view::WrestlerView(man).tie_up_bits() = 2;
            return 1;
        }
    }
    return 0;
}

// func_8010AD20 (send_corner_intro_code)
// Triggers the ring-intro cue for an entrant's corner unless its intro code is 0xB3.
void wrs_send_corner_intro_code(s32 entrant) {
    s32 index = entrant;
    s32 mt = nm::match_type();
    if (!(mt & 1)) {
        index += (mt & 2) ? 2 : 6;
    }
    if (index >= 0 && *P<u8>(nm::addr::ring_intro_codes + (u32)index) != 0xB3u) {
        native::util_always_minus_one_80018220();
    }
}

// func_80012A8C (start_slot_animation)
// Opens animation file `file` on a slot's stream (skipping its 4-byte header), reads the
// first block and waits for it.
void wrs_start_slot_animation(s32 slot, s32 file) {
    s32 s = (s32)(s16)slot;
    u32 off = (u32)(s * 0xC0);
    const u32 file_u = static_cast<u32>(file & 0xFFFF);
    u32 synth_rom = 0u, synth_size = 0u;
    if (file_u == 0x32DBu && native::table_leap_slot_active(s)) {
        synth_rom = native::table_leap_ensure_anim_rom(&synth_size);
    } else if (file_u == 0x2F70u && native::crowd_anim_slot_kind(s) == native::CrowdAnimKind::kFlip) {
        synth_rom = native::crowd_anim_ensure_rom(native::CrowdAnimKind::kFlip, &synth_size);
    } else if (file_u == 0x2EDCu && native::crowd_anim_slot_kind(s) == native::CrowdAnimKind::kThrowBackVictim) {
        synth_rom = native::crowd_anim_ensure_rom(native::CrowdAnimKind::kThrowBackVictim, &synth_size);
    } else {
        const auto hk = native::hiac_anim_slot_kind(s);
        if (native::hiac_anim_matches_carrier(hk, file_u)) {
            synth_rom = native::hiac_anim_ensure_rom(hk, &synth_size);
        }
    }
    if (synth_rom != 0u && synth_size > 4u) {
        wr_s32(nm::addr::anim_stream_read_pos + off, static_cast<s32>(synth_rom + 4u));
        wr_s32(nm::addr::anim_stream_bytes_left + off, static_cast<s32>(synth_size - 4u));
        native::movex_anim_stream(s, 1);
        *P<s16>(nm::addr::animation_stream_file + off) = (s16)file;
        native::wrs_wait_animation_stream_read(s);
        return;
    }
    u32 safe_file = file_u;
    if (safe_file == 0u) {
        std::fprintf(stderr, "[anim] WARNING: wrs_start_slot_animation(slot=%d, file=0x0000) -- falling back to 0x31C9\n", (int)s);
        safe_file = 0x31C9u;
    }
    nm::FileInfo info = native::files_info_native(safe_file);
    if (info.size <= 4) {
        std::fprintf(stderr, "[anim] WARNING: anim file 0x%04X on slot %d has invalid size=%d -- falling back to 0x31C9\n",
                     (unsigned)safe_file, (int)s, (int)info.size);
        safe_file = 0x31C9u;
        info = native::files_info_native(safe_file);
    }
    wr_s32(nm::addr::anim_stream_read_pos + off, info.rom_start + 4);
    wr_s32(nm::addr::anim_stream_bytes_left + off, info.size - 4);
    native::movex_anim_stream(s, 1);
    *P<s16>(nm::addr::animation_stream_file + off) = (s16)safe_file;
    native::wrs_wait_animation_stream_read(s);
}

// func_800E875C (count_ko_blood_moves)
// Recounts how many moves in the edited moveset are flagged as KO moves and blood moves.
void wrs_count_ko_blood_moves(void) {
    u32 at = rd_u32(nm::addr::edited_moveset) + 2u;
    nm::blood_move_count() = 0u;
    nm::ko_move_count() = 0u;
    for (s32 slot = 1; slot < 0xB0; ++slot, at += 2u) {
        u16 val = *P<u16>(at);
        if (val & 0x2000u) {
            nm::ko_move_count() = (u8)(nm::ko_move_count() + 1u);
        }
        if (val & 0x4000u) {
            nm::blood_move_count() = (u8)(nm::blood_move_count() + 1u);
        }
    }
}

// func_801161E8 (wrestler_is_weak)
// 1 when the wrestler in `slot` is weak: in state 0x49 the body part his target's move
// attacks is under 10 health; otherwise his effective stamina is under 25.
s32 wrs_wrestler_is_weak(s32 slot) {
    auto wv = nm::view::WrestlerView(kAddrWrestlers)[slot];
    if (wv.state() == 0x49) {
        s32 target = wv.target_slot();
        u32 target_mv = static_cast<u32>(nm::view::WrestlerView(kAddrWrestlers)[target].move_record());
        s32 part = (s32)nm::view::MoveRecordView(target_mv).byte_c();
        f32 hp = wv.body_part_health_at(static_cast<u32>(part));
        return ((f64)hp < nm::f64_10_2()) ? 1 : 0;
    }
    return (native::wh_effective_stamina(static_cast<s32>(wv.addr())) < 0x19) ? 1 : 0;
}

// func_80126864 (move_slots_page_leave)
// Page-leave hook for the move slots page: closes the scroll list and its widgets.
s32 wrs_move_slots_page_leave(void) {
    native::pmc_close_scroll_list_widgets();
    native::gwm_menu_widget_command(0, 0x31, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0xB, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0xC, 0, 0x80, 0, 0);
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 0xD, 0xF, 5, 0, 0));
}

// func_801282BC (step_grapple_tie_up_man)
// Steps the receiving man during a grapple tie-up: slides and turns him toward his wanted
// facing. Returns 1 once the turn is complete.
s32 wrs_step_grapple_tie_up_man(P<void> wrestler, P<void> attacker) {
    if (nm::view::WrestlerView(wrestler).turn_steps() < nm::view::WrestlerView(wrestler).slide_steps()) {
        nm::view::WrestlerView(wrestler).facing() = nm::view::WrestlerView(wrestler).wanted_facing();
        return 1;
    }
    if (nm::view::WrestlerView(attacker).grab_flags() & 0x400) {
        native::qcs_move_wrestler_by((s32)wrestler.a, (s32)(wrestler.a + 0x288u));
    }
    nm::view::WrestlerView(wrestler).facing() = native::math_add_angles(nm::view::WrestlerView(wrestler).facing(), nm::view::WrestlerView(wrestler).slide_turn());
    return 0;
}

// func_8012906C (roll_grapple_struggle)
// Rolls (once) for a wrestler to win a grapple struggle when he presses A, B, L or R;
// match info flag 0x1000 forces the attempt.
void wrs_roll_grapple_struggle(P<void> wrestler, P<void> other, s32 buttons) {
    if (((nm::view::WrestlerView(wrestler).meter_flags() & 4u) || !(nm::view::WrestlerView(other).meter_flags() & 4u)) && !(nm::view::WrestlerView(wrestler).tie_up_bits() & 8u)) {
        P<void> mi = nm::view::WrestlerView(wrestler).match_info();
        if (nm::view::MatchInfoView(mi).ability_bits() & 0x1000) {
            buttons = 0xC030;
        }
        if (buttons & 0xC030) {
            if (native::gla_roll_chance_by_kind((s32)wrestler.a, P<void>((s32)other.a), 1) != 0 &&
                (!(nm::view::WrestlerView(wrestler).control_flags() & 1u) || (nm::view::MatchInfoView(nm::view::WrestlerView(wrestler).match_info()).ability_bits() & 0x1000))) {
                nm::view::WrestlerView(wrestler).tie_up_bits() = (u8)(nm::view::WrestlerView(wrestler).tie_up_bits() | 4u);
            }
            nm::view::WrestlerView(wrestler).tie_up_bits() = (u8)(nm::view::WrestlerView(wrestler).tie_up_bits() | 8u);
        }
    }
}

// func_80132E7C (count_down_ground_grapple_escape)
// Ticks a ground grapple's escape timer with mashing and a 75% random give-back.
// Returns 1 when the man escapes; with `hold` set the timer is pinned at zero instead.
s32 wrs_count_down_ground_grapple_escape(s32 man, s32 buttons, s32 hold, s32 arg3) {
    u32 m = (u32)man;
    native::core_count_down_timer_mashing(man, buttons & 0xFFFF, arg3);
    if (native::core_chance_in_1000(0x2EE) != 0) {
        nm::view::WrestlerView(m).down_timer() = (u16)(static_cast<u16>(nm::view::WrestlerView(m).down_timer()) + 1u);
    }
    if (nm::view::WrestlerView(m).down_timer() <= 0) {
        if (hold != 0) {
            nm::view::WrestlerView(m).down_timer() = 0u;
            return 0;
        }
        return 1;
    }
    return 0;
}

// func_800154E0 (free_slot_extra_parts)
// Releases the shared pictures and meshes of a slot's 20 extra parts.
void wrs_free_slot_extra_parts(s32 bones, s32 parts) {
    s32 bone_at = bones;
    s32 part_at = parts;
    for (u32 i = 0; i < 0x14u; ++i, bone_at += 0xDC, part_at += 0x34) {
        native::eng_release_part_shared_picture(part_at);
        native::glc_free_part_meshes(bone_at, part_at);
    }
}

// func_8001A6AC (start_slot_bleeding)
// Makes a slot's wrestler bleed (if blood is enabled by the rules): stamps blood pictures
// on two parts, sets the slot's blood flag and raises its blood level to 7.
void wrs_start_slot_bleeding(s32 slot) {
    if (rd_s32(nm::addr::match_area_changed) == 0 && (nm::match_rules() & 0x800)) {
        s32 s = (s32)(s16)slot;
        u32 part_off = (u32)(s * 0x5B0);
        native::htm_stamp_picture_on_part((s32)(nm::addr::model_slot_head_part + part_off), 0x1A, 0xA, 0xC0, 0x20, 0, 0);
        native::htm_stamp_picture_on_part((s32)(nm::addr::model_slot_part_3 + part_off), 0x1B, 0xB, 0xC0, 0x20, 0, 0);
        u32 foff = (u32)(s * 0x270);
        *P<u8>(nm::addr::model_slot_flags + foff) = (u8)(*P<u8>(nm::addr::model_slot_flags + foff) | 0x20u);
        *P<s8>(nm::addr::model_slot_blood_level + (u32)s) = 7;
    }
}

// func_800D997C (run_front_end)
// Runs the whole front end: loads its assets and models, loops frames until it exits,
// then frees everything, waiting for the graphics thread between stages.
void wrs_run_front_end(void) {
    native::qcs_load_animation_file_headers();
    native::media_play_song(-1, 0, 0);
    native::misc_wait_for_graphics_thread();
    native::lkd_start_front_end();
    const s32 saved_slots = nm::state::tier1().six_man.active_slot_count;
    const s32 fe_slots = (saved_slots > native::kStorySceneMaxSlots) ? saved_slots : native::kStorySceneMaxSlots;
    nm::state::tier1().six_man.active_slot_count = fe_slots;
    native::scene_ext_state().fe_model_slots = fe_slots;
    native::maf_load_hand_meshes(1);
    native::tfs_set_up_front_end_models();
    nm::state::tier1().six_man.active_slot_count = saved_slots;
    native::misc_wait_for_graphics_thread();
    while (native::lkd_run_front_end_frame() == 0) {
    }
    native::sh_call_wait_for_graphics_thread();
    native::misc_wait_for_graphics_thread();
    const s32 saved_exit_slots = nm::state::tier1().six_man.active_slot_count;
    const s32 free_slots = (native::scene_ext_state().fe_model_slots > saved_exit_slots)
        ? native::scene_ext_state().fe_model_slots : saved_exit_slots;
    nm::state::tier1().six_man.active_slot_count = free_slots;
    native::gta_free_models_after_front_end();
    native::misc_wait_for_graphics_thread();
    native::maf_free_hand_meshes();
    nm::state::tier1().six_man.active_slot_count = saved_exit_slots;
}

// func_800DF42C (vs_backdrop_tile_slot)
// Returns the picture buffer for a VS backdrop tile slot once `file` is the one loaded
// there; otherwise requests the file for that slot and returns 0.
s32 wrs_vs_backdrop_tile_slot(s32 file, s32 slot) {
    u32 off = (u32)(slot * 0x10);
    if (file == -1) return 0;
    if (rd_s32(nm::addr::vs_backdrop_tile_files + off) != file) {
        s32 fl = rd_s32(nm::addr::vs_backdrop_tile_flags + off);
        wr_s32(nm::addr::vs_backdrop_tile_files + off, file);
        wr_s32(nm::addr::vs_backdrop_tile_flags + off, fl | 1);
        return 0;
    }
    s32 buf = rd_s32(nm::addr::vs_tile_buffer);
    s32 pic = (slot != 0) ? (buf + ((slot - 1) * 0x3C0 + 0x3E0)) : buf;
    wr_s32(nm::addr::vs_backdrop_tile_pictures + off, pic);
    return pic;
}

// func_800E0760 (streamed_picture_slot)
// Same request-or-return scheme for a streamed picture slot.
s32 wrs_streamed_picture_slot(s32 file, s32 slot) {
    u32 off = (u32)(slot * 0x10);
    if (file == -1) return 0;
    if (rd_s32(nm::addr::streamed_picture_slot_files + off) != file) {
        s32 fl = rd_s32(nm::addr::streamed_picture_slot_flags + off);
        wr_s32(nm::addr::streamed_picture_slot_files + off, file);
        wr_s32(nm::addr::streamed_picture_slot_flags + off, fl | 1);
        return 0;
    }
    s32 buf = rd_s32(nm::addr::streamed_picture_buffer);
    s32 pic = (slot != 0) ? (buf + slot * 0x830) : buf;
    wr_s32(nm::addr::streamed_picture_slot_pictures + off, pic);
    return pic;
}

// func_800EE5D8 (slots_marked_8c_800_mask)
// Bit mask of occupied wrestler slots (out of the count in r28) with flags_8c bit 0x800.
s32 wrs_slots_marked_8c_800_mask(void) {
    s32 count = nm_slot_count();
    s32 mask = 0;
    s32 bit = 1;
    s32 i = 0;
    u32 w = kAddrWrestlers;
    do {
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 && (nm::view::WrestlerView(w).flags_8c() & 0x800u)) {
            mask |= bit;
        }
        bit <<= 1;
        ++i;
        w += kWrestlerStride;
    } while (i < count);
    return mask;
}

// func_8011CCF0 (tick_meter_bit_5_timer)
// Mode 0 clears the timer behind meter flag bit 5. Mode 1 ticks it down, keeping the bit
// set while time remains and clearing both when it runs out.
void wrs_tick_meter_bit_5_timer(P<void> wrestler, s32 mode) {
    if (mode == 0) {
        nm::view::WrestlerView(wrestler).meter_bit5_timer() = 0u;
        return;
    }
    if (mode == 1) {
        u8 mf = nm::view::WrestlerView(wrestler).meter_flags();
        u32 next = (u32)static_cast<u16>(nm::view::WrestlerView(wrestler).meter_bit5_timer()) - 1u;
        nm::view::WrestlerView(wrestler).meter_bit5_timer() = (u16)next;
        nm::view::WrestlerView(wrestler).meter_flags() = (u8)(mf & 0xDFu);
        if (next & 0x8000u) {
            nm::view::WrestlerView(wrestler).meter_bit5_timer() = 0u;
            return;
        }
        nm::view::WrestlerView(wrestler).meter_flags() = (u8)(nm::view::WrestlerView(wrestler).meter_flags() | 0x20u);
    }
}

// func_801286A4 (move_choice_row)
// Row of `move` in the move choice list (0 if not found).
s32 wrs_move_choice_row(s32 move) {
    u32 at = rd_u32(nm::addr::move_choice_entries);
    for (s32 i = 0; i < 0x12C; ++i, at += 2u) {
        if ((s32)*P<s16>(at) == move) {
            return i;
        }
    }
    return 0;
}

// func_80129320 (draw_move_category_cell)
// Draws one cell of the moves page: the text for `index` within a move category.
void wrs_draw_move_category_cell(P<s32> arg0, P<void> menu_row, s32 index, s32 category, s32 arg4, s32 arg5) {
    s32 base_txt = (s32)*P<u16>(nm::addr::moves_page_category_texts + (u32)((category & 0xFF) * 4));
    u32 style = nm::view::MenuRowView(menu_row).style_u();
    s32 points = rd_s32(style + 4u);
    u32 dl = *P<u32>(arg0.a);
    s32 str = native::story_card_text(base_txt + index);
    native::caa_draw_move_row_cell_text_dl(dl, P<s16>(points + 0x70), 1, str, 0x90, arg4, arg5 | 0x8030);
    *P<u32>(arg0.a) = dl;
}

// func_80012B24 (wait_animation_stream_read)
// Continues a slot's animation stream read, or waits for the pending block and swaps to
// the other read buffer.
void wrs_wait_animation_stream_read(s32 slot) {
    s32 s = (s32)(s16)slot;
    u32 off = (u32)(s * 0xC0);
    if (rd_s32(nm::addr::anim_stream_bytes_left + off) != 0) {
        native::movex_anim_stream(s, 0);
        return;
    }
    if (*P<u8>(nm::addr::anim_stream_read_pending + off) != 0u) {
        s32 other = (s32)(*P<u8>(nm::addr::anim_stream_buffer_index + off) ^ 1u);
        native::os_recv_mesg((s32)(nm::addr::anim_stream_queues + off + (u32)(other * 0x18)), 0, 1);
        *P<s8>(nm::addr::anim_stream_buffer_index + off) = (s8)other;
        *P<s8>(nm::addr::anim_stream_read_pending + off) = 0;
    }
}

// func_800E7948 (unpacked_moveset_move)
// Reads one move field from a bit-packed moveset by summing the widths of the fields
// before it.
s32 wrs_unpacked_moveset_move(s32 packed, s32 slot) {
    s32 bit = 0;
    u32 target = nm::addr::moveset_move_slot_widths + (u32)(slot * 5);
    u32 p = nm::addr::moveset_move_slot_widths;
    for (;;) {
        if (p == target) {
            return native::gta_unpack_bits_native((s32)*P<u8>(p), packed, bit);
        }
        u8 w = *P<u8>(p);
        p += 5u;
        bit += (s32)w + 3;
        if ((s32)p >= (s32)nm::addr::moveset_move_slot_widths_end) {
            return 0;
        }
    }
}

// func_800E7AE8 (unpacked_moveset_ability)
// Reads one ability field from a bit-packed moveset the same way.
s32 wrs_unpacked_moveset_ability(s32 packed, s32 index) {
    s32 bit = 0;
    u32 target = nm::addr::moveset_ability_widths + (u32)index;
    u32 p = nm::addr::moveset_ability_widths;
    for (;;) {
        if (p == target) {
            return native::gta_unpack_bits_native((s32)*P<u8>(p), packed, bit);
        }
        u8 w = *P<u8>(p);
        ++p;
        bit += (s32)w;
        if ((s32)p >= (s32)nm::addr::moveset_ability_widths_end) {
            return 0;
        }
    }
}

// func_800EC880 (set_current_move)
// Sets a wrestler's current move and points him at its move record. Ladder moves
// (0x6B..0x6F) are offset by the kind of object he holds.
void wrs_set_current_move(P<void> wrestler, s32 move) {
    s32 entry = move;
    u16 slot = static_cast<u16>(nm::view::WrestlerView(wrestler).slot());
    nm::view::WrestlerView(wrestler).move_index() = (s16)entry;
    nm::view::WrestlerView(wrestler).move_owner() = (s8)slot;
    if ((u32)(entry - 0x6B) < 5u) {
        s32 held = nm::view::WrestlerView(wrestler).ladder();
        s32 obj_set = nm::view::MatchObjectView(nm::addr::match_objects + (u32)(held * 0xB4)).kind();
        entry += obj_set * 5;
    }
    nm::view::WrestlerView(wrestler).move_record() = P<void>(nm::addr::match_move_records + (u32)(entry * 0x24));
}

// func_800EE064 (any_wrestler_changing_area)
// 1 if any occupied wrestler slot is in the middle of changing area.
s32 wrs_any_wrestler_changing_area(void) {
    s32 count = nm_slot_count();
    s32 i = 0;
    u32 w = kAddrWrestlers;
    do {
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 && (nm::view::WrestlerView(w).flags_8c() & 0x8000u)) {
            return 1;
        }
        ++i;
        w += kWrestlerStride;
    } while (i < count);
    return 0;
}

// func_80109A34 (slot_teammate_is_set_partner)
// 1 if the second wrestler in a slot is the first one's set tag partner and costume.
s32 wrs_slot_teammate_is_set_partner(s32 slot) {
    u32 off = (u32)(slot * 4);
    s32 ss = rd_s32(nm::addr::match_slot_superstars + off);
    if (rd_s32(nm::addr::match_slot_superstar_2 + off) == native::misc_superstar_ability(ss, 0x22) &&
        rd_s32(nm::addr::match_slot_costume_2 + off) == native::misc_superstar_ability(ss, 0x26)) {
        return 1;
    }
    return 0;
}

// func_80025EA4 (set_model_shadow_state)
// Shows or hides (-1) a model's shadow and records the new shadow state.
void wrs_set_model_shadow_state(s32 slot, s32 state) {
    s32 s = (s32)(s16)slot;
    s32 st = (s32)(s16)state;
    if (st != (s32)*P<s8>(nm::addr::model_shadow_states + (u32)(s * 2))) {
        u32 obj = nm::addr::model_shadow_objects + (u32)(s * 0xDC);
        u32 draw_obj = rd_u32(obj + 0x14u);
        s32 write_state = st;
        if (st != -1) {
            wr_s32(draw_obj, rd_s32(draw_obj) & ~0x80);
        } else {
            write_state = -1;
            wr_s32(draw_obj, rd_s32(draw_obj) | 0x80);
        }
        *P<s8>(nm::addr::model_shadow_states + (u32)(s * 2)) = (s8)write_state;
    }
}

// func_80137E74 (tag_man_must_return)
// Updates a tag partner's "out of place" flag and returns 1 when he must be sent back to
// his corner. Being allowed to roam or standing on his own apron clears the flag.
s32 wrs_tag_man_must_return(s32 wrestler) {
    u32 w = (u32)wrestler;
    s32 may_roam = native::glc_tag_man_may_roam(wrestler);
    u8 tf = nm::view::WrestlerView(w).tag_flags();
    s32 result = 0;
    if (may_roam != 0) {
        tf &= 0xFAu;
    } else if (!(nm::view::WrestlerView(w).turnbuckle_bits() & 0xEu) && (nm::view::WrestlerView(w).area_bits() & 2u)) {
        s32 zone = nm::view::WrestlerView(w).zone_index();
        u32 sb = (u32)(static_cast<u16>(nm::view::WrestlerView(w).slot()) & 2u);
        if (zone == (s32)*P<s8>(nm::addr::tag_apron_zones + sb) ||
            zone == (s32)*P<s8>(nm::addr::tag_apron_zones_second + sb)) {
            tf &= 0xFAu;
        } else {
            tf |= 1u;
            result = (tf & 2u) != 0u;
        }
    } else {
        tf |= 1u;
        result = (tf & 2u) != 0u;
    }
    nm::view::WrestlerView(w).tag_flags() = tf;
    return result;
}

// func_80015AAC (request_slot_superstar)
// Asks a free model slot to load a superstar/costume if it differs from the last request.
// Returns 1 while the slot is busy loading, 0 when it is idle.
u32 wrs_request_slot_superstar(s32 slot, s32 id, s32 costume) {
    s32 s = (s32)(s16)slot;
    s32 id16 = (s32)(s16)id;
    s32 c = costume & 3;
    if (*P<s8>(nm::addr::model_slot_load_states + (u32)s) < 0) {
        u32 off = (u32)(s * 2);
        if (c != (s32)*P<s16>(nm::addr::model_slot_requested_costumes + off) ||
            id16 != (s32)*P<s16>(nm::addr::model_slot_ids + off)) {
            *P<s16>(nm::addr::model_slot_requested_costumes + off) = (s16)c;
            *P<s16>(nm::addr::model_slot_ids + off) = (s16)id16;
            *P<s8>(nm::addr::model_slot_load_states + (u32)s) = 0;
            native::gta_show_model(s, 0);
        }
    }
    s32 st = (s32)*P<s8>(nm::addr::model_slot_load_states + (u32)s);
    return (u32)(~st) >> 31;
}

// func_800EB824 (put_pair_in_states_linked)
// Puts two wrestlers into new states, clears their old links, and links them to each
// other as attacker and target.
void wrs_put_pair_in_states_linked(s32 first, s32 first_state, s32 second, s32 second_state) {
    u32 f = (u32)first;
    u32 s = (u32)second;
    native::wh_set_state_letting_go(first, first_state);
    native::wh_set_state_letting_go(second, second_state);
    native::tfs_clear_links_to_man(first);
    native::tfs_clear_links_to_man(second);
    s32 slot1 = (s32)nm::view::WrestlerView(f).slot();
    s32 slot2 = (s32)nm::view::WrestlerView(s).slot();
    nm::view::WrestlerView(f).flags_88() = (u16)(nm::view::WrestlerView(f).flags_88() | 4u);
    nm::view::WrestlerView(f).team_partner_slot() = slot2;
    nm::view::WrestlerView(f).link_slot() = slot2;
    nm::view::WrestlerView(f).target_slot() = slot2;
    nm::view::WrestlerView(s).target_slot() = slot1;
    nm::view::WrestlerView(s).link_slot() = (s32)nm::view::WrestlerView(f).slot();
}

// func_8011B524 (line_up_whipped_man)
// Positions a whipped man in line with the wrestler whipping him, using two fixed offsets
// rotated by the thrower's facing.
void wrs_line_up_whipped_man(P<void> step) {
    nm::Vec3f vec{__builtin_bit_cast(f32, 0x3FB70A3Du), 0.0f, 27.77f};
    u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    nm::Vec3f origin1 = native::math_read_vec3(target + 0x120u);
    nm::Vec3f out1 = native::math_read_vec3(target + 0xFCu);
    native::math_rotate_offset_xz_native(&origin1, vec, nm::view::WrestlerView(target).facing(), out1);
    native::math_write_vec3(target + 0xFCu, out1);
    vec = {0.0f, 0.0f, 73.5f};
    u32 target2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    nm::Vec3f origin2 = native::math_read_vec3(target2 + 0xFCu);
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::Vec3f out2 = native::math_read_vec3(his + 0xFCu);
    native::math_rotate_offset_xz_native(&origin2, vec, nm::view::WrestlerView(target2).facing(), out2);
    native::math_write_vec3(his + 0xFCu, out2);
}

// func_801404D8 (results_table_page_run)
// Runs the results table page: steps the reveal (A skips ahead), then enables the two
// bottom rows and moves the cursor there. Always returns -1.
s32 wrs_results_table_page_run(void) {
    u32 rows = static_cast<u32>(nm::results_table_rows());
    u32 kd = (u32)nm::view::MenuRowView(rows)[1].kind_data();
    if ((kd >> 8) < 0xAu) {
        if (nm::pad_pressed() & 0x8000u) {
            kd = 0x900u;
        }
        nm::view::MenuRowView(rows)[1].kind_data() = (u16)native::rom_step_results_table_reveal((s32)kd);
    } else {
        u32 r2 = static_cast<u32>(nm::results_table_rows());
        nm::view::MenuRowView(r2)[7].flags() &= 0xFFF0u;
        u32 r3 = static_cast<u32>(nm::results_table_rows());
        nm::view::MenuRowView(r3)[6].flags() &= 0xFFF0u;
        nm::results_table_screen_cursor() = 7;
    }
    return -1;
}

// func_80013FFC (set_slot_fade)
// Starts a fade on a visible model slot: positive rates fade in from 0, others out from 1.
void wrs_set_slot_fade(s32 slot, f32 rate, s32 frames) {
    s32 s = (s32)(s16)slot;
    u32 foff = (u32)(s * 0x270);
    u8 fl = *P<u8>(nm::addr::model_slot_flags + foff);
    if (fl & 2u) {
        *P<u8>(nm::addr::model_slot_flags + foff) = (u8)(fl | 4u);
        u32 off4 = (u32)(s * 4);
        u32 off2 = (u32)(s * 2);
        *P<f32>(nm::addr::model_slot_fade_rate + off4) = rate;
        *P<s16>(nm::addr::model_slot_fade_frames_a + off2) = (s16)frames;
        *P<s16>(nm::addr::model_slot_fade_frames_b + off2) = (s16)frames;
        *P<f32>(nm::addr::model_slot_fade_level + off4) = (*P<f32>(nm::addr::model_slot_fade_rate + off4) > 0.0f) ? 0.0f : 1.0f;
    }
}

// func_8010C85C (release_stale_screen_39_slots)
// Frees screen-39 slots that belong to another screen or hold an out-of-range entry.
void wrs_release_stale_screen_39_slots(void) {
    nm::menu_cursor_direction() = 0;
    u32 at = nm::addr::screen_39_slots;
    for (s32 i = 0; i < 7; ++i, at += 8u) {
        if ((s32)nm::view::S8PairView(at).second() != (s32)nm::menu_screen() || nm::view::S8PairView(at).first() >= 0xB) {
            native::menu_clear_screen_39_slot((s32)at, i);
        }
    }
}

// func_8011BE18 (touch_effect_texture_slot)
// Moves an effect texture slot to the front of the 16-entry most-recently-used order.
void wrs_touch_effect_texture_slot(s32 slot) {
    s16 buf[0x11];
    buf[0] = (s16)slot;
    s32 dst_idx = 1;
    u32 src = nm::addr::effect_texture_use_order;
    for (s32 i = 0; i < 0x10; ++i, src += 2u) {
        s16 v = *P<s16>(src);
        if ((s32)v != slot) {
            buf[dst_idx++] = v;
        }
    }
    for (s32 i = 0; i < 0x10; ++i) {
        *P<s16>(nm::addr::effect_texture_use_order + static_cast<u32>(i * 2)) = buf[i];
    }
}

// func_801286E0 (move_files_total)
// Total number of entries across up to five move text files (negative ids are skipped).
s32 wrs_move_files_total(P<s16> files) {
    u32 at = files.a;
    s32 total = 0;
    for (s32 i = 0; i < 5; ++i, at += 2u) {
        s32 f = (s32)*P<s16>(at);
        if (f >= 0) {
            s32 res = native::qcs_load_page_text_file((s32)(s16)(f + 0x4B79));
            total += (s32)*P<u8>((u32)res + 8u);
        }
    }
    return total;
}

// func_8000AF68 (caw_slot_number)
// 1-based created-wrestler slot number for a superstar id, or 0 if it is not one.
s32 wrs_caw_slot_number(s32 id) {
    s32 ord = native::roster_id_to_ord(id);
    u32 at = nm::addr::caw_slot_ordinals;
    s32 idx = 0;
    for (;;) {
        u8 v = *P<u8>(at);
        if (v == 0u) break;
        if (ord == (s32)v) {
            return idx + 1;
        }
        ++at;
        ++idx;
    }
    return 0;
}

// func_800E79C0 (pack_or_unpack_moveset_abilities)
// Walks every ability field, packing `values` into the bit stream or unpacking from it.
void wrs_pack_or_unpack_moveset_abilities(P<u16> values, s32 packed, s32 packing) {
    u32 val = values.a;
    s32 bit = 0;
    u32 w = nm::addr::moveset_ability_widths;
    do {
        if (packing != 0) {
            native::qcs_pack_bits_native((s32)*P<u16>(val), (s32)*P<u8>(w), packed, bit);
        } else {
            *P<u16>(val) = (u16)nm_arg<s32>(native::gta_unpack_bits_native((s32)*P<u8>(w), packed, bit));
        }
        ++w;
        val += 2u;
    } while ((s32)w < (s32)nm::addr::moveset_ability_widths_end);
}

// func_800E7F70 (list_group_slots)
// Builds the list of moveset slots in a move group that are in use; returns the count.
s32 wrs_list_group_slots(s32 group) {
    u32 off = (u32)(group * 8);
    s32 count = (s32)*P<u16>(nm::addr::move_group_slot_counts + off);
    u32 slot_at = rd_u32(nm::addr::move_group_slot_lists + off);
    wr_s32(nm::addr::group_slot_count, 0);
    if (count > 0) {
        s32 i = 0;
        do {
            u8 slot = *P<u8>(slot_at);
            if (*P<u8>(rd_u32(nm::addr::slot_lists) + (u32)slot * 4u) != 0u) {
                s32 n = rd_s32(nm::addr::group_slot_count);
                *P<u8>(rd_u32(nm::addr::group_slots) + (u32)n) = slot;
                wr_s32(nm::addr::group_slot_count, n + 1);
            }
            ++i;
            ++slot_at;
        } while (i < (s32)*P<u16>(nm::addr::move_group_slot_counts + off));
    }
    return rd_s32(nm::addr::group_slot_count);
}

// func_8011D328 (hud_spirit_values)
// Values for the HUD spirit meter: during a special the meter reads 100 and the timer is
// output; otherwise spirit is clamped to 1..99. Returns 1 if meter flag 0x10 is set.
s32 wrs_hud_spirit_values(s32 slot, P<u16> meter_out, P<u16> timer_out) {
    u32 w = kAddrWrestlers + (u32)(slot * (s32)kWrestlerStride);
    u8 mf = nm::view::WrestlerView(w).meter_flags();
    if (mf & 4u) {
        *meter_out = 0x64u;
        *timer_out = static_cast<u16>(nm::view::WrestlerView(w).special_timer());
    } else {
        u16 sp_u16 = static_cast<u16>(nm::view::WrestlerView(w).spirit());
        *meter_out = sp_u16;
        s32 sp = (s32)(s16)sp_u16;
        if (sp >= 0x64) {
            *meter_out = 0x63u;
        } else if (sp <= 0 && !(mf & 1u)) {
            *meter_out = 1u;
        }
        *timer_out = 0u;
    }
    return ((nm::view::WrestlerView(w).meter_flags() & 0x10u) != 0u) ? 1 : 0;
}

// func_80127FD4 (move_choice_page_leave)
// Page-leave hook for the move choice page: closes its widgets and frees the choice list.
void wrs_move_choice_page_leave(void) {
    native::gwm_menu_widget_command(1, 0, 0, 0x80, 0, 3);
    native::awa_fade_move_info(3, 0);
    native::pmc_close_scroll_list_widgets();
    native::gwm_menu_widget_command(1, 0xD, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x4F, 0xF, 5, 0, 0);
    s32 entries = rd_s32(nm::addr::move_choice_entries);
    if (entries != 0) {
        native::mem_heap_free(entries);
        wr_s32(nm::addr::move_choice_entries, 0);
    }
}

} // namespace native
