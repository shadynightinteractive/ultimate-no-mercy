// native_rom_wrestler_helpers.cpp -- Clean native C++ wrestler state, slot metadata,
// model scale, moveset packing, animation helpers, stamina/health, and pick assignment (Batch 67: 70 functions).
//
// Overview: small wrestler- and slot-level helpers used by match setup and the match engine.
//   - Model slots: size/scale, body class, loaded flags, superstar and costume per slot.
//   - Movesets: pack/unpack of moves and abilities, per-slot move choices.
//   - Wrestler state changes (with or without releasing a partner), health and stamina reads.
//   - Selection picks: copying a pick or a fixed superstar into a match slot.

#include <cstddef>
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_logic_settings.h"

namespace native {
nm::FileInfo files_read_host(s32 file_arg, u8* dst, size_t cap);
void roster_match_moves_pre_host(int32_t slot, const u8* moves, uint32_t bits);
void roster_match_moves_post();
void orig_unpack_match_moves_host(s32 slot, const u8* moves, P<void> abilities);
}

namespace {

constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;                // stride 0x358

constexpr u32 kWrestlerStride = 0x358u;

// Reads a signed 32-bit value at a game address.
inline s32 rd_s32(u32 addr) { return nm::ref<s32>(addr); }
// Writes a signed 32-bit value at a game address.
inline void wr_s32(u32 addr, s32 v) { nm::ref<s32>(addr) = v; }
// Reads a float at a game address.
inline f32 rd_f32(u32 addr) { return *P<f32>(addr); }
// Writes a float at a game address.
inline void wr_f32(u32 addr, f32 v) { *P<f32>(addr) = v; }
// Reinterprets a float's bits as s32 so it can be passed through an integer argument slot.
inline s32 f32_to_s32(f32 v) { return static_cast<s32>(__builtin_bit_cast(u32, v)); }

} // namespace

namespace native {

// func_80005EC0 (pack_moveset)
// Packs a full moveset: the move slots into `packed` and the ability fields into
// `packed_abilities`.
void wh_pack_moveset(s32 moves, s32 packed, s32 abilities, s32 packed_abilities) {
    nm::state::on_rdram_pre_access_range(static_cast<u32>(abilities), 0x60u);
    native::htm_pack_moveset_slots(moves, packed, abilities);
    native::cfg_pack_ability_fields(P<void>((u32)abilities), packed_abilities);
}

// func_8000B5E8 (superstar_moveset)
// Address of the roster moveset for superstar `id`.
s32 wh_superstar_moveset(s32 id) {
    const s32 ord = native::roster_id_to_ord(id);
    return nm_arg<s32>(native::roster_moves(ord));
}

// func_80011528 (set_slot_body_class)
// Sets a model slot's body class from the size-to-class table.
void wh_set_slot_body_class(s32 slot, s32 size) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    const s32 sz = static_cast<s32>(static_cast<s8>(size));
    *P<u8>(nm::addr::model_slot_body_class + static_cast<u32>(s)) = *P<u8>(nm::addr::body_class_by_size + static_cast<u32>(sz));
}

// func_8001195C (slot_animation_file)
// Animation stream file currently assigned to a model slot.
s32 wh_slot_animation_file(s32 slot) {
    return static_cast<s32>(*P<s16>(nm::addr::animation_stream_file + static_cast<u32>(static_cast<s32>(static_cast<s16>(slot)) * 0xC0)));
}

// func_80011980 (slot_animation_value_6)
// Sixth animation stream value (s16) of a model slot.
s32 wh_slot_animation_value_6(s32 slot) {
    return static_cast<s32>(*P<s16>(nm::addr::anim_stream_value_6 + static_cast<u32>(static_cast<s32>(static_cast<s16>(slot)) * 0xC0)));
}

// func_80011BAC (free_animation_records)
// Frees the animation record block and clears its pointer.
void wh_free_animation_records(void) {
    native::mem_heap_free(P<void>(nm::anim_records()));
    nm::anim_records() = 0;
}

// func_80013F00 (slot_model_scale)
// Model scale factor for a slot: 0.97 plus its size value times a small constant, so the
// 0..255 size range spans roughly 0.97 to 1.09.
f32 wh_slot_model_scale(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    const s16 sz = *P<s16>(nm::addr::model_slot_size + static_cast<u32>(s * 2));
    return static_cast<f32>(static_cast<f64>(static_cast<f32>(static_cast<f64>(sz) * nm::f64_0p0004705882352941176())) + nm::f64_0p97());
}

// func_800120DC (apply_slot_model_scale)
// Rebuilds a slot's uniform scale matrix from its model scale.
void wh_apply_slot_model_scale(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    const s32 sc = f32_to_s32(wh_slot_model_scale(s));
    native::math_mtx_scale(static_cast<s32>(nm::addr::model_slot_scale_matrix + static_cast<u32>(s * 0xC0)), sc, sc, sc);
}

// func_80013F48 (set_slot_model_size)
// Stores a slot's model size (values of 0x100 and above fall back to 0x80) and reapplies
// its scale matrix.
void wh_set_slot_model_size(s32 slot, s32 value) {
    const s32 sz = (static_cast<u32>(value & 0xFFFF) >= 0x100u) ? 0x80 : value;
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    *P<s16>(nm::addr::model_slot_size + static_cast<u32>(s * 2)) = static_cast<s16>(sz);
    wh_apply_slot_model_scale(s);
}

// func_80013F8C (slot_superstar)
// Superstar id loaded in a model slot.
s32 wh_slot_superstar(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    return static_cast<s32>(*P<s16>(nm::addr::model_slot_superstars + static_cast<u32>(s * 2)));
}

// func_80013FA4 (slot_costume)
// Costume number loaded in a model slot.
u32 wh_slot_costume(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    return static_cast<u32>(*P<u8>(nm::addr::model_slot_costumes + static_cast<u32>(s)));
}

// func_80013FBC (slot_body_type)
// Body type of the model in a slot.
s32 wh_slot_body_type(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    return static_cast<s32>(*P<s16>(nm::addr::model_slot_body_type + static_cast<u32>(s * 2)));
}

// func_80014D7C (run_slot_load_step)
// Runs one step of a model slot's texture/skeleton loading.
void wh_run_slot_load_step(s32 slot, s32 step) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    native::skel_textures(static_cast<s32>(nm::addr::model_slot_records + static_cast<u32>(s * 0x270)), s, static_cast<s32>(static_cast<s16>(step)));
}

// func_80015364 (mark_slot_loaded)
// Marks a model slot as loaded.
void wh_mark_slot_loaded(s32 slot) {
    *P<s8>(nm::addr::model_slot_loaded + static_cast<u32>(slot)) = 1;
}

// func_80015378 (clear_slot_loaded)
// Marks a model slot as not loaded.
void wh_clear_slot_loaded(s32 slot) {
    *P<s8>(nm::addr::model_slot_loaded + static_cast<u32>(slot)) = 0;
}

// func_80017148 (set_slot_loaded_id)
// Records which superstar id a model slot holds.
void wh_set_slot_loaded_id(s32 slot, s32 id) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    *P<s16>(nm::addr::model_slot_superstars + static_cast<u32>(s * 2)) = static_cast<s16>(id);
}

// func_8001A948 (slot_descriptor_bit_10_clear)
// 1 when bit 0x10 of the slot's descriptor flags is clear.
s32 wh_slot_descriptor_bit_10_clear(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    return ((*P<u8>(nm::addr::model_slot_flags + static_cast<u32>(s * 0x270)) & 0x10u) == 0u) ? 1 : 0;
}

// func_8001A97C (slot_record_flag_40)
// Returns 0x40 when the slot's record has its slot flag byte clear, otherwise 0.
s32 wh_slot_record_flag_40(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s8>(slot));
    const u32 rec = nm::ref<u32>(nm::addr::slot_flag_record_ptrs + static_cast<u32>(s * 4));
    return (nm::view::WrestlerView(rec).slot_flag_8() == 0) ? 0x40 : 0;
}

// func_8001B190 (show_stage_trio)
// Shows the three stage bones of a group by clearing their hidden bit.
void wh_show_stage_trio(s32 group) {
    u32 addr = nm::addr::stage_trio_bone_flags + static_cast<u32>(group * 0x294);
    for (u32 i = 0; i < 3u; ++i) {
        *P<u8>(addr) = static_cast<u8>(*P<u8>(addr) & 0x7Fu);
        addr += 0xDCu;
    }
}

// func_8001B1D8 (hide_stage_trio)
// Hides the three stage bones of a group by setting their hidden bit.
void wh_hide_stage_trio(s32 group) {
    u32 addr = nm::addr::stage_trio_bone_flags + static_cast<u32>(group * 0x294);
    for (u32 i = 0; i < 3u; ++i) {
        *P<u8>(addr) = static_cast<u8>(*P<u8>(addr) | 0x80u);
        addr += 0xDCu;
    }
}

// func_8001DA04 (draw_stage_set)
// Builds world matrices for the stage set starting from its root bone.
void wh_draw_stage_set(void) {
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::stage_set_root_bone));
}

// func_8001F1C4 (start_backstage_break)
// Starts the backstage "break" sequence at phase 1, optionally in slow motion.
void wh_start_backstage_break(s32 slow) {
    nm::ref<s16>(nm::addr::break_phase) = 1;
    wr_s32(nm::addr::break_frame_count, 0);
    nm::break_slow() = static_cast<s16>(slow);
    nm::break_slow_countdown() = 2;
}

// func_800DBA28 (copy_slot_short_name)
// Copies the short display name of the wrestler in `slot` to `destination`.
void wh_copy_slot_short_name(s32 destination, s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    const s32 sup = static_cast<s32>(static_cast<s16>(wh_slot_superstar(s)));
    const s32 cost = rd_s32(nm::addr::match_slot_costumes + static_cast<u32>(s * 4));
    const u32 name = static_cast<u32>(native::menu_superstar_short_name(sup, cost));
    native::str_copy(P<u8>(static_cast<u32>(destination)), P<u8>(name));
}

// func_800E2230 (wrestler_place_mirrored)
// Writes a wrestler's stored placement to `out` with the X coordinate mirrored.
void wh_wrestler_place_mirrored(P<void> out, s32 index) {
    const u32 base = nm::addr::wrestler_place_x + static_cast<u32>(index * 0xB24);
    wr_f32(out.a + 0u, -rd_f32(base + 0u));
    wr_f32(out.a + 4u, rd_f32(base + 4u));
    wr_f32(out.a + 8u, rd_f32(base + 8u));
}

// func_800E2A7C (copy_moveset)
// Copies a moveset in two parts: 0xB8 bytes of moves and the 0x20 bytes that follow.
void wh_copy_moveset(s32 source, s32 destination) {
    native::mem_copy_memory(source, destination, 0xB8);
    native::mem_copy_memory(source + 0xB8, destination + 0xB8, 0x20);
}

// func_800E75E0 (slot_choice_move)
// Move id for one of a slot's move choices.
u32 wh_slot_choice_move(s32 slot, s32 index) {
    const s32 choice = static_cast<s32>(native::tfs_slot_choice(slot, index));
    return static_cast<u32>(nm::ref<u16>(static_cast<u32>(static_cast<s32>(nm::choice_moves())) + static_cast<u32>(choice * 2)));
}

// func_800E7610 (choice_move_table_byte)
// Table byte for the move behind a choice index (0 for a negative choice).
u32 wh_choice_move_table_byte(s32 choice) {
    if (choice < 0) return 0u;
    const u16 move = nm::ref<u16>(static_cast<u32>(static_cast<s32>(nm::choice_moves())) + static_cast<u32>(choice * 2));
    return static_cast<u32>(*P<u8>(nm::addr::choice_move_byte_table + static_cast<u32>(move)));
}

// func_800E7698 (slot_allowed_for_kind)
// Slots 0x93..0x96 are only allowed (-1) for kind 2 or option 1; all other slots are
// always allowed.
s32 wh_slot_allowed_for_kind(s32 slot, s32 kind, s32 option) {
    if (slot >= 0x93 && slot < 0x97) {
        return (kind == 2 || option == 1) ? -1 : 0;
    }
    return -1;
}

// func_800E78BC (pack_moveset_moves)
// Packs unpacked moves into a cleared 0xA8-byte packed block.
void wh_pack_moveset_moves(s32 moves, s32 packed) {
    native::mem_zero_bytes(packed, 0xA8);
    native::tfs_pack_or_unpack_moveset_moves(moves, packed, 1);
}

// func_800E7904 (unpack_moveset_moves)
// Unpacks a packed move block into a cleared 0x160-byte moves array.
void wh_unpack_moveset_moves(s32 moves, s32 packed) {
    native::mem_zero_bytes(moves, 0x160);
    native::tfs_pack_or_unpack_moveset_moves(moves, packed, 0);
}

// func_800E7A5C (pack_moveset_abilities)
// Packs ability values into a cleared 0x14-byte packed block.
void wh_pack_moveset_abilities(s32 values, s32 packed) {
    nm::state::on_rdram_pre_access_range(static_cast<u32>(values), 0x60u);
    native::mem_zero_bytes(packed, 0x14);
    native::wrs_pack_or_unpack_moveset_abilities(values, packed, 1);
}

// func_800E7AA4 (unpack_moveset_abilities)
// Unpacks packed abilities into a cleared 0x36-byte value array.
void wh_unpack_moveset_abilities(s32 values, s32 packed) {
    native::mem_zero_bytes(values, 0x36);
    native::wrs_pack_or_unpack_moveset_abilities(values, packed, 0);
    nm::state::on_rdram_write_range(static_cast<u32>(values), 0x60u);
}

namespace {
// Round 9 Item 11: Whenever a wrestler exits state 0xA3 (walk-in / run-in) early via
// wh_change_state / wh_set_state_letting_go, release their sequence lock bit from
// nm::match_lock_bits() so they NEVER leave 0x300F / kLockLatePhase stuck and softlock match end!
inline void release_walkin_lock_if_leaving_a3(s32 wrestler_addr, s32 new_state) {
    if (new_state == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn)) return;
    const auto w = nm::view::wrestler(wrestler_addr);
    if (static_cast<s32>(w.state()) != static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn)) return;
    const s32 slot = static_cast<s32>(static_cast<s16>(w.slot()));
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return;
    u16 lock = nm::match_lock_bits();
    if (slot < 4) {
        const u16 slot_bit = nm::ref<u16>(nm::addr::rw_slot_sequence_lock_bits + static_cast<u32>(slot * 2));
        lock = static_cast<u16>(lock & static_cast<u16>(~slot_bit));
    }
    bool any_other_a3_late = false;
    bool any_other_wide_a3 = false;
    const s32 total = nm_slot_count();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    for (s32 s = 0; s < total && s < nm::consts::Slots::kMaxWideSlots; ++s) {
        if (s == slot) continue;
        const auto ow = wrestlers[s];
        if (ow.superstar() == nm::consts::Slots::kEmptySuperstar) continue;
        if (static_cast<s32>(ow.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn)) {
            if (static_cast<s32>(ow.phase()) >= nm::consts::kWalkInLatePhase) any_other_a3_late = true;
            if (s >= 4) any_other_wide_a3 = true;
        }
    }
    if (!any_other_wide_a3) lock = static_cast<u16>(lock & static_cast<u16>(~nm::consts::MatchWords::kLockWideSlot));
    if (!any_other_a3_late) lock = static_cast<u16>(lock & static_cast<u16>(~nm::consts::MatchWords::kLockLatePhase));
    nm::match_lock_bits() = lock;
}
}  // namespace

// func_800EB6D4 (change_state)
// Puts a wrestler in a new state and raises bit 0 of flags_88 to mark the change.
void wh_change_state(s32 wrestler, s32 state) {
    release_walkin_lock_if_leaving_a3(wrestler, state);
    native::ama_set_wrestler_state(wrestler, state);
    const auto w = nm::view::wrestler(wrestler);
    const u32 updated = static_cast<u32>(w.flags_88()) | 1u;
    w.flags_88() = static_cast<u16>(updated);
}

// func_800EB760 (clear_partner_links)
// Breaks a wrestler's link to his partner / held man and clears the linked flag (bit 2).
void wh_clear_partner_links(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    w.team_partner_slot() = -1;
    w.team_man_slot() = -1;
    const u32 updated = static_cast<u32>(w.flags_88()) & 0xFFFBu;
    w.flags_88() = static_cast<u16>(updated);
}

// func_800EB704 (set_state_letting_go)
// Sets a wrestler's state and releases whoever he was linked to.
void wh_set_state_letting_go(s32 wrestler, s32 state) {
    release_walkin_lock_if_leaving_a3(wrestler, state);
    native::ama_set_wrestler_state(wrestler, state);
    wh_clear_partner_links(P<void>(static_cast<u32>(wrestler)));
}

// func_800EB730 (change_state_letting_go)
// Same as above but also raises the state-changed flag.
void wh_change_state_letting_go(s32 wrestler, s32 state) {
    wh_set_state_letting_go(wrestler, state);
    const auto w = nm::view::wrestler(wrestler);
    w.flags_88() = static_cast<u16>(w.flags_88() | 1u);
}

// func_800EB7DC (change_pair_states)
// Puts an attacker and his target into a linked pair of states and flags both as changed.
void wh_change_pair_states(s32 attacker, s32 attacker_state, s32 man, s32 man_state) {
    native::wrs_put_pair_in_states_linked(attacker, attacker_state, man, man_state);
    const auto a = nm::view::wrestler(attacker);
    const auto m = nm::view::wrestler(man);
    a.flags_88() = static_cast<u16>(a.flags_88() | 1u);
    m.flags_88() = static_cast<u16>(m.flags_88() | 1u);
}

// func_800EBBB4 (snap_position_to_body)
// Moves a wrestler horizontally so his position matches his body position (height kept).
void wh_snap_position_to_body(s32 wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    nm::Vec3f off = native::math_vec3_sub_native(
        native::math_read_vec3(w.field_ptr<void>(nm::field::Wrestler::x).a),
        native::math_read_vec3(w.field_ptr<void>(nm::field::Wrestler::body_x).a));
    off.y = 0.0f;
    native::qcs_move_wrestler_by_vec(wrestler, off);
}

// func_800EC8EC (copy_move_to_other)
// Copies the attacker's current move details (owner, index, id, variant and the 0x24-byte
// move record) into the receiving wrestler's "taken move" fields.
void wh_copy_move_to_other(P<void> from_ptr, P<void> to_ptr) {
    const auto from = nm::view::wrestler(from_ptr);
    const auto to = nm::view::wrestler(to_ptr);
    to.taken_move_owner() = static_cast<u8>(from.move_owner());
    to.taken_move_306() = from.move_306();
    to.taken_move_index() = static_cast<u16>(from.move_index());
    to.taken_move() = static_cast<u16>(from.move());
    to.taken_move_variant() = from.move_variant();
    to.taken_move_30e() = from.move_30e();
    nm::state::copy_taken_move_record(static_cast<P<void>>(from.move_record()).a, to.addr());
}

// func_800ED8F8 (target_slot_of)
// Slot currently targeted by the wrestler in `slot`.
s32 wh_target_slot_of(s32 slot) {
    return nm::view::wrestler(kAddrWrestlers + static_cast<u32>(slot) * kWrestlerStride).target_slot();
}

// func_80108970 (copy_slot_to_scene_cast)
// Copies a match slot's superstar and costume (plus `flags`) into a scene cast entry.
void wh_copy_slot_to_scene_cast(s32 entry, s32 slot, s32 flags) {
    const u32 s_off = static_cast<u32>(slot * 4);
    const u32 e_off = static_cast<u32>(entry * 4);
    wr_s32(nm::addr::actor_modes + e_off, rd_s32(nm::addr::match_slot_superstars + s_off));
    wr_s32(nm::addr::scene_cast_costumes + e_off, (rd_s32(nm::addr::match_slot_costumes + s_off) & 3) | flags);
}

// func_801089B4 (slot_superstar_name)
// Full name of the superstar and costume in a match slot.
s32 wh_slot_superstar_name(s32 slot) {
    const u32 off = static_cast<u32>(slot * 4);
    return nm_arg<s32>(native::menu_superstar_name(rd_s32(nm::addr::match_slot_superstars + off), rd_s32(nm::addr::match_slot_costumes + off)));
}

// func_80108E0C (cast_entry_from_slot)
// Thin wrapper over wh_copy_slot_to_scene_cast.
void wh_cast_entry_from_slot(s32 entry, s32 slot, s32 flags) {
    wh_copy_slot_to_scene_cast(entry, slot, flags);
}

// func_8010E9AC (wrestler_state_22_crash_by_ring_post)
// State 22 handler: plays the crash-by-the-ring-post animation and registers what
// happens when it ends.
void wh_state_22_crash_by_ring_post(P<void> step_ptr) {
    const auto step = nm::view::step_ctx(step_ptr);
    native::ama_start_animation(step.his_record(), 0x3151, 3);
    native::maf_on_animation_ending(static_cast<s32>(step.addr()), 0xA4D);
}

// func_8010F570 (place_actor_at_wrestler)
// Places a scene actor at its wrestler's ground position; `mode` only applies when the
// actor's draw flags equal 4.
void wh_place_actor_at_wrestler(s32 actor, s32 mode) {
    const nm::view::SceneActorView rec = nm::view::SceneActorView(nm::scene_actors())[actor];
    const s32 effective_mode = (rec.draw_flags() == 4) ? mode : 0;
    native::wrs_copy_wrestler_ground_place(actor, static_cast<s32>(rec.addr() + 0x254u), effective_mode);
}

// func_8010F688 (copy_pick_extras_to_slot)
// Copies 8 bytes of extras between a match slot and a pick. As coded the slot's extras are
// the source and the pick's record is the destination.
void wh_copy_pick_extras_to_slot(s32 pick, s32 slot) {
    native::mem_copy_memory(
        static_cast<s32>(nm::addr::slot_extras + static_cast<u32>(slot * 8)),
        static_cast<s32>(nm::addr::select_pick_extras + static_cast<u32>(pick * 0xC)),
        8);
}

// func_80111F90 (tally_move_hit)
// Records a landed move in the wrestler's tally: one more use, plus `amount` damage.
// Skipped when `skip` is set or `amount` is zero.
void wh_tally_move_hit(P<void> wrestler, s32 amount, s32 skip) {
    if (skip != 0 || amount == 0) return;
    const auto w = nm::view::wrestler(wrestler);
    const u32 at = static_cast<u32>(w.move_tally_index() * 2) + static_cast<u32>(w.move_tally());
    nm::view::BytePairView(at).b0() = static_cast<u8>(nm::view::BytePairView(at).b0() + 1u);
    nm::view::BytePairView(at).b1() = static_cast<u8>(nm::view::BytePairView(at).b1() + static_cast<u8>(amount));
}

// func_80117F14 (slot_fall_count)
// Number of falls scored by a slot.
s32 wh_slot_fall_count(s32 slot) {
    return rd_s32(nm::addr::slot_falls + static_cast<u32>(slot * 4));
}

// func_80119240 (slot0_result_tally_sum)
// Sum of slot 0's CPU tally count and the match rating.
s32 wh_slot0_result_tally_sum(void) {
    return static_cast<s32>(nm::slot_tally_cpu_count()) + static_cast<s32>(nm::match_rating());
}

// func_8011CC80 (body_part_health)
// Health of one body part; reads as 50 while meter flag 4 (special active) is set.
f32 wh_body_part_health(P<void> wrestler, s32 part) {
    if ((nm::view::WrestlerView(wrestler).meter_flags() & 4u) != 0u) return 50.0f;
    return nm::view::WrestlerView(wrestler).body_part_health_at(static_cast<u32>(part));
}

// func_8011CCAC (add_to_body_part_health)
// Adds to a body part's health, never letting it drop below zero.
void wh_add_to_body_part_health(s32 wrestler, s32 part, f32 amount) {
    auto cell = nm::view::WrestlerView(wrestler).body_part_health_at(static_cast<u32>(part));
    const f32 h = static_cast<f32>(cell) + amount;
    cell = (static_cast<f64>(h) < 0.0) ? 0.0f : h;
}

// func_8011CD3C (effective_stamina)
// Stamina used for checks: the maximum while meter flag 4 is set, else the current value.
s32 wh_effective_stamina(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    if ((w.meter_flags() & 4u) != 0u) {
        return static_cast<s32>(w.stamina_max());
    }
    return static_cast<s32>(w.stamina());
}

// func_8011D3C0 (slot_special_lit)
// 1 when the wrestler in `slot` has his special lit (meter flag 2).
s32 wh_slot_special_lit(s32 slot) {
    return ((nm::view::wrestler(kAddrWrestlers + static_cast<u32>(slot) * kWrestlerStride).meter_flags() & 2u) != 0u) ? 1 : 0;
}

// func_8011D7EC (clear_run_in_bit_f1_2)
// Clears run-in bit 2 for a controlled wrestler when his stamina cap is below 0xF9 and the
// match flags (or his own control flag 8) permit it.
void wh_clear_run_in_bit_f1_2(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    const u8 ctrl = w.control_flags();
    if ((ctrl & 2u) == 0u) return;
    const u8 bits = w.run_in_bits();
    if ((bits & 2u) != 0u &&
        w.stamina_max() < 0xF9 &&
        ((nm::match_flags() & 0x400000) == 0 || (ctrl & 8u) != 0u)) {
        w.run_in_bits() = static_cast<u8>(bits & 0xFDu);
    }
}

// func_80128328 (grapple_tie_up_steps)
// Length of a grapple tie-up in frames: 0x5A against a man in special, otherwise 0xD2 for
// a strong grab and 0x96 for a weak one.
s32 wh_grapple_tie_up_steps(P<void> attacker, P<void> man) {
    if ((nm::view::wrestler(man).meter_flags() & 4u) != 0u) return 0x5A;
    return ((nm::view::wrestler(attacker).grab_flags() & 4) != 0) ? 0xD2 : 0x96;
}

// func_8012865C (move_choice_at)
// Move choice shown at a list row (0 when there is no list or the row is empty).
s32 wh_move_choice_at(s32 row) {
    const u32 entries = static_cast<u32>(static_cast<s32>(nm::move_choice_entries()));
    if (entries == 0u) return 0;
    const s16 v = *P<s16>(entries + static_cast<u32>(row * 2));
    return (v == -1) ? 0 : static_cast<s32>(v);
}

// func_80128750 (move_file_count)
// Number of entries in a move text file (0 for files with bit 0x8000 set).
u32 wh_move_file_count(s32 file) {
    if ((file & 0x8000) != 0) return 0u;
    const u32 ptr = static_cast<u32>(native::qcs_load_page_text_file(static_cast<s32>(static_cast<s16>(file + 0x4B79))));
    return static_cast<u32>(nm::view::DataTableHeaderView(ptr).count_byte());
}

// func_8012C00C (find_touching_wrestler)
// Finds a wrestler touching `wrestler` within `radius`, checking every slot.
s32 wh_find_touching_wrestler(s32 wrestler, s32 radius) {
    return native::gce_touch_and_push_worker(wrestler, 0, nm_arg<f32>(radius), 0, -1, 1);
}

// func_8012C044 (find_touching_wrestler_except)
// Same search but ignoring `except_slot`.
s32 wh_find_touching_wrestler_except(s32 wrestler, s32 except_slot, s32 radius) {
    return native::gce_touch_and_push_worker(wrestler, 0, nm_arg<f32>(radius), 0, except_slot, 1);
}

// func_8012F83C (clear_animation_file)
// Forgets the wrestler's current animation file so the next start is not skipped.
void wh_clear_animation_file(P<void> wrestler) {
    nm::view::WrestlerView(wrestler).anim_file() = -1;
}

// func_8012F980 (restart_animation)
// Restarts an animation from scratch even if the same file is already playing.
void wh_restart_animation(s32 wrestler, s32 file, s32 mode) {
    wh_clear_animation_file(P<void>(static_cast<u32>(wrestler)));
    native::ama_start_animation(wrestler, file, mode);
}

// func_8013471C (copy_pick_extra_to_slot)
// Copies a pick's 8 bytes of extras into a match slot's extras.
void wh_copy_pick_extra_to_slot(s32 pick, s32 slot) {
    native::mem_copy_memory(
        static_cast<s32>(nm::addr::select_pick_extras + static_cast<u32>(pick * 0xC)),
        static_cast<s32>(nm::addr::slot_extras + static_cast<u32>(slot * 8)),
        8);
}

// func_80134760 (put_pick_in_slot_as)
// Fills a match slot from a selection pick: superstar, costume (low 2 bits) and the given
// controller.
void wh_put_pick_in_slot_as(s32 slot, s32 pick, s32 controller) {
    const u32 p_off = static_cast<u32>(pick * 0xC);
    const u32 s_off = static_cast<u32>(slot * 4);
    wr_s32(nm::addr::match_slot_superstars + s_off, static_cast<s32>(*P<s16>(nm::addr::select_picks + p_off)));
    wr_s32(nm::addr::match_slot_controllers + s_off, controller);
    wr_s32(nm::addr::match_slot_costumes + s_off, static_cast<s32>(nm::view::Bytes4View(nm::addr::select_picks + p_off).b2() & 3u));
}

// func_801347B0 (put_player_1_superstar_in_slot)
// Puts a specific superstar and costume in a match slot under player 1's control, also
// updating the entrant id and costume tables.
void wh_put_player_1_superstar_in_slot(s32 slot, s32 id, s32 costume) {
    const u32 s_off = static_cast<u32>(slot * 4);
    const s32 c = costume & 3;
    *P<s16>(nm::addr::entrant_ids + static_cast<u32>(slot * 2)) = static_cast<s16>(id);
    wr_s32(nm::addr::match_slot_superstars + s_off, id);
    wr_s32(nm::addr::match_slot_costumes + s_off, c);
    *P<s8>(nm::addr::entrant_costumes + static_cast<u32>(slot)) = static_cast<s8>(c);
    wr_s32(nm::addr::match_slot_controllers + s_off, 1);
}

// func_80134800 (put_cpu_superstar_in_slot)
// Puts a specific superstar and costume in a match slot as a CPU wrestler.
void wh_put_cpu_superstar_in_slot(s32 slot, s32 id, s32 costume) {
    const u32 s_off = static_cast<u32>(slot * 4);
    wr_s32(nm::addr::match_slot_superstars + s_off, id);
    wr_s32(nm::addr::match_slot_costumes + s_off, costume & 3);
    wr_s32(nm::addr::match_slot_controllers + s_off, 0);
}

// func_8013CB38 (unpack_moveset_entry)
// Unpacks ability fields from `src` into unpacked moveset slot `index`.
void wh_unpack_moveset_entry(s32 index, s32 src) {
    native::ssd_read_ability_fields(P<void>(static_cast<s32>(nm::addr::unpacked_movesets + static_cast<u32>(index << 6))), src);
}

// func_8013CB60 (load_file_and_unpack_slot_moveset)
// Reads a moveset file into a host buffer and unpacks it as match moves for `which`.
void wh_load_file_and_unpack_slot_moveset(s32 which, s32 file, s32 abilities) {
    u8 file_buf[0x100]{};
    (void)native::files_read_host(file & 0xFFFF, file_buf, sizeof(file_buf));
    native::roster_match_moves_pre_host(which, file_buf, static_cast<u32>(abilities));
    native::orig_unpack_match_moves_host(which, file_buf, P<void>(static_cast<u32>(abilities)));
    native::roster_match_moves_post();
}

// func_8013F5D4 (try_c_up_tag)
// If C-Up was just pressed, attempts a corner tag; returns 1 on success.
s32 wh_try_c_up_tag(P<void> step) {
    if ((nm::view::StepContextView(step).controls_pressed() & 8u) == 0u) return 0;
    return (native::gam_try_corner_tag(static_cast<s32>(step.a)) != 0) ? 1 : 0;
}

// func_8013F7F0 (drop_special_with_z)
// Pressing Z while the special is active cancels it and resets spirit to 0x32.
void wh_drop_special_with_z(P<void> wrestler, s32 pressed) {
    if ((pressed & 0x2000) == 0) return;
    if (native::logic_always_special_applies(wrestler.a)) return;
    const auto w = nm::view::wrestler(wrestler);
    const u8 mf = w.meter_flags();
    if ((mf & 4u) != 0u) {
        w.meter_flags() = static_cast<u8>(mf & 0xFBu);
        w.spirit() = 0x32;
    }
}

// func_80142AE4 (mark_man_after_move_effect)
// Seven frames after the attacker's move effect frame, applies the move's blood level to
// the man receiving it.
void wh_mark_man_after_move_effect(P<void> attacker_ptr, P<void> man_ptr) {
    const auto attacker = nm::view::wrestler(attacker_ptr);
    const auto man = nm::view::wrestler(man_ptr);
    if (attacker.effect_kind() != 0u &&
        static_cast<s32>(attacker.anim_frame()) == static_cast<s32>(attacker.effect_frame()) + 7) {
        native::agm_set_slot_blood_level(static_cast<s32>(man.slot()), static_cast<s32>(static_cast<s16>(attacker.ladder_lo16())));
    }
}

} // namespace native
