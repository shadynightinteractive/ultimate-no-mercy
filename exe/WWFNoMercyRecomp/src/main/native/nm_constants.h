// nm_constants.h -- Verified bitmasks, enums and magic constants of the game state.
//
// GROUND-TRUTH RULE
//   Every constant below was read out of the reference sources in ref/. The comment on each one
//   names the file and the symbol (function, accessor or comment block) where the value AND the
//   stated meaning can be checked. Nothing is taken from memory of the original game.
//
//   Wording of the tags used in comments:
//     "verified"     the meaning is stated in ref/ by a comment, a named local, or unambiguous code.
//     "[behaviour]"  ref/ shows what the bit does but never names it; the name here describes only
//                    that observed behaviour.
//     "[unverified]" a label supplied by the pack brief, or an inference, that ref/ does not
//                    confirm. Kept only so later work can confirm or delete it. Do not build on it.
//
//   Bits that ref/ never tests are deliberately absent. An absent bit is "unknown", not "unused".
//
// Citation shorthand (all paths are under ref/):
//   hud    = native_rom_hook_orig_hud.cpp        menus  = native_rom_hook_orig_menus.cpp
//   ring   = native_rom_hook_orig_ring.cpp       states = native_rom_hook_orig_states.cpp
//   six_a  = native_rom_sixman_a.cpp             six_b  = native_rom_sixman_b.cpp
//   six_rw = native_six_rw.cpp                   hooks  = native_hooks.cpp
//   view   = arcade_view.cpp                     scene  = arcade_scene.cpp
//   audio  = arcade_audio.cpp                    mem    = lift_mem.h
//   glob   = nm_globals.h                        fld    = nm_fields.h      views = nm_views.h
#pragma once
#include <cstdint>

namespace nm::consts {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;

// =================================================================================================
// Memory model (the constants every migration phase depends on)
// =================================================================================================
namespace Memory {
// Address of RDRAM byte 0. verified: mem, comment on `lift_rdram` ("address 0x80000000 is byte 0").
inline constexpr u32 kRdramBase = 0x80000000u;
// Lowest game address the boot load writes / the renderer accepts as readable.
// verified: glob nm::addr::rdram_min; view readable() (`a >= 0x80000400u`).
inline constexpr u32 kRdramMin = 0x80000400u;
// Upper bound the host's memory-watch code accepts for a watched game address.
// verified: main.cpp, watch-slot validation (`v >= 0x80000400u && v < 0x80800000u`).
// This is NOT the end of game memory: the heap's second region starts at 0x90000000
// (physical 0x10000000). verified: view, comment above seg_addr().
inline constexpr u32 kRdramWatchEnd = 0x80800000u;
// A byte at address a is stored at index (a ^ 3); a halfword at (a ^ 2); a word at a.
// verified: mem lift_read8 / lift_read16 / lift_read32 (normal build branch).
inline constexpr u32 kByteIndexXor = 3u;
inline constexpr u32 kHalfIndexXor = 2u;
// Size of a game pointer stored inside a record. verified: mem LiftSize<P<U>>::value.
inline constexpr u32 kGuestPointerBytes = 4u;
// Physical-address mask and KSEG0 base used when the renderer resolves display-list addresses.
// verified: view kseg() (`(a & 0x1FFFFFFFu) | 0x80000000u`); scene physical().
inline constexpr u32 kPhysicalMask = 0x1FFFFFFFu;
// Start of the game heap's second region. verified: view, comment above seg_addr().
inline constexpr u32 kHeapSecondRegionBase = 0x90000000u;
inline constexpr u32 kHeapSecondRegionPhysical = 0x10000000u;
// Addresses at or above this are never treated as game memory by the renderer.
// verified: view readable() (`a < 0xA0000000u`).
inline constexpr u32 kReadableEnd = 0xA0000000u;
// Number of display-list segments. verified: view seg_addr() ("one of 16 segments").
inline constexpr u32 kSegmentCount = 16u;
// Sound commands carry 24-bit addresses, so sound data must stay in the first 16 MB.
// verified: audio, comment above the command loop; from_game() masks with 0xFFFFFF.
inline constexpr u32 kAudioAddressMask = 0x00FFFFFFu;
// One sound frame: 0x170 bytes = 184 samples. verified: audio, file header comment.
inline constexpr u32 kAudioFrameBytes = 0x170u;
inline constexpr u32 kAudioFrameSamples = 184u;
// Size of the sound working memory (plain big-endian bytes). verified: audio header ("4 KB").
inline constexpr u32 kAudioWorkBytes = 0x1000u;
}  // namespace Memory

// =================================================================================================
// Record sizes and table strides
// =================================================================================================
namespace RecordSize {
// Wrestler record. verified: views WrestlerView::kStride; ring orig_set_up_match_memory
// (`mem_zero_bytes(wrestlers[i].addr(), 0x358)`); six_b below_wrestler_records_end.
inline constexpr u32 kWrestler = 0x358u;
// MatchInfo (unpacked moveset) record. verified: ring orig_set_up_match_memory
// (`nm::addr::unpacked_movesets + (j << 6)`).
inline constexpr u32 kMatchInfo = 0x40u;
// Scene-graph bone. verified: ring kBoneStride; states orig_show_arena (`i * 0xDCu`); scene.
inline constexpr u32 kBone = 0xDCu;
// Offset of the bone's own matrix inside a bone. verified: ring kBoneMtxOffset.
inline constexpr u32 kBoneMatrixOffset = 0x1Cu;
// Model part. verified: ring kPartStride.
inline constexpr u32 kModelPart = 0x34u;
// Menu row, HUD sprite, scene actor, vertex, display-list command, Vec3f.
// verified: views MenuRowView / HudSpriteView / SceneActorView / VertexView / GfxView /
// Vec3fView ::kStride.
inline constexpr u32 kMenuRow = 0x88u;
inline constexpr u32 kHudSprite = 0x18u;
inline constexpr u32 kSceneActor = 0x318u;
inline constexpr u32 kVertex = 0x10u;
inline constexpr u32 kGfx = 0x8u;
inline constexpr u32 kVec3f = 0xCu;
// 4x4 float matrix; one per frame slot in a scene draw item. verified: fld nm::field::MtxF
// (m00 at 0x0 .. m33 at 0x3C); scene header comment (`item + 0x38 + slot * 64`).
inline constexpr u32 kMtxF = 0x40u;
// Collision record. verified: ring orig_set_up_match_memory (`rec_count * 0x24`).
inline constexpr u32 kCollisionRecord = 0x24u;
// Results-table column record. verified: six_a results_columns_fill comment ("0x1C bytes each");
// ring orig_set_up_match_memory (`slot_result_entrant + k * 0x1C`).
inline constexpr u32 kResultsColumn = 0x1Cu;
// Bytes cleared for the 40-slot match record table. verified: menus orig_build_match_records
// (`mem_zero_bytes(entrant_match_records, 0x2B20)`) and its comment ("40-slot").
inline constexpr u32 kMatchRecordTableBytes = 0x2B20u;
inline constexpr u32 kMatchRecordTableSlots = 40u;
// Main match heap block. verified: ring orig_set_up_match_memory comment and
// `mem_heap_alloc(ctx, 0x448E0)`.
inline constexpr u32 kMatchBigBlockBytes = 0x448E0u;
// Hit-stat matrices: three matrices 0x800 bytes apart, 32 halfwords per row.
// verified: six_b clear_hit_stat_row comment; count_hit_stat (`matrix << 10` halfword units).
inline constexpr u32 kHitStatMatrixCount = 3u;
inline constexpr u32 kHitStatMatrixBytes = 0x800u;
inline constexpr u32 kHitStatRowHalfwords = 32u;
}  // namespace RecordSize

// =================================================================================================
// Match slots / six-man engine ABI
// =================================================================================================
namespace Slots {
// The active slot count travels in the $gp register (ctx->r28) and is 4, 5 or 6.
// verified: native_direct_call.h nm_slot_count() and its comment.
inline constexpr s32 kStockSlotCount = 4;
inline constexpr s32 kMaxEngineSlotCount = 6;
// $gp is put back to 4 after the match overlay returns. verified: six_rw six_rw_run_overlay comment.
inline constexpr s32 kSlotCountAfterOverlay = 4;
// Result logic and wide bitmasks are written for up to 32 slots.
// verified: six_rw file header ("up to 32 slots"); six_a retarget_nearest_wrestler kMaxSlots.
inline constexpr s32 kMaxWideSlots = 32;
// Slots 0..3 use the stock result bits; slots 4+ use the "wide" words.
// verified: ring orig_eliminate_wrestlers (`winner_slot < 4` / `winner_slot - 4`).
inline constexpr s32 kFirstWideSlot = 4;
// An empty slot's Wrestler::superstar. verified: six_b slots_in_states_c4_bd_mask comment
// ("Empty slots (superstar == 0xFFFF) are skipped").
inline constexpr u16 kEmptySuperstar = 0xFFFFu;
// "No slot" terminator of winner / loser lists. verified: ring orig_eliminate_wrestlers comment
// ("-1-terminated `winners` and `losers` slot lists").
inline constexpr s32 kNoSlot = -1;
}  // namespace Slots

// =================================================================================================
// MatchFlags -- bits of nm::match_flags()  (s32 at nm::addr::match_flags, glob)
// =================================================================================================
namespace MatchFlags {
// Slot n is filled by a CPU ally/manager in a 1-on-1 match (controller <= 0, superstar != -1).
// verified: menus orig_build_match_records (`match_flags | 1 / 2 / 4 / 8`) and its comment
// ("marking CPU-controlled slots in `match_flags`").
inline constexpr u32 kCpuFilledSlot0 = 0x00000001u;
inline constexpr u32 kCpuFilledSlot1 = 0x00000002u;
inline constexpr u32 kCpuFilledSlot2 = 0x00000004u;
inline constexpr u32 kCpuFilledSlot3 = 0x00000008u;

// One-on-one match. verified: six_rw rw_80117438_body (`is_singles = match_flags & 0x1000`);
// ring orig_set_up_match_memory (with kSteelCage and bit 0x80000 clear, slots 2+ become a
// manager or a run-in). The pack brief calls this bit "tag/manager": the "manager" half is
// verified, the "tag" half is [unverified] and contradicted by the `is_singles` name.
inline constexpr u32 kSingles = 0x00001000u;

// The two bits of the team-match mask. verified as a pair: six_rw rw_80117438_body
// (`is_team_match = match_flags & 0x22000`); ring orig_eliminate_wrestlers; six_rw
// six_rw_80119C28 ("flags tag partners in team matches").
// [behaviour] kTeamHigh alone: slot 3 becomes a run-in when bit 0x80000 is clear
// (ring orig_set_up_match_memory, `j == 3 && (cur_flags & 0x20000)`).
// What separates the two bits from each other is [unverified].
inline constexpr u32 kTeamLow = 0x00002000u;
inline constexpr u32 kTeamHigh = 0x00020000u;
inline constexpr u32 kTeamMask = 0x00022000u;

// [behaviour] Elimination-with-replacement match: with rule kRule100000 and a marked winner in
// slot 0, each loser's Rumble index is recorded in rumble_out_bits (ring orig_eliminate_wrestlers);
// with team_sizes[0] != 0 it raises kTeamSizesActive (ring orig_set_up_match_memory); at the end
// of a walk-in it sets Wrestler run_in_bits 0x10 (hud orig_wrestler_state_163_rumble_entrant_walk_in).
// The pack brief calls this bit "team/tag": [unverified].
inline constexpr u32 kEntrantRotation = 0x00004000u;

// Every-man-for-himself match. verified: six_rw rw_80117438_body (`ffa_flag = match_flags & 0x8000`).
inline constexpr u32 kFreeForAll = 0x00008000u;

// kEntrantRotation | kFreeForAll: matches where sides are classified per wrestler and the HUD
// panel layout comes from the controller value. verified: six_rw rw_80117438_body
// (`match_flags & 0xC000`); hud orig_update_hud_panels; six_a record_replay_frame_any_count.
inline constexpr u32 kMultiSideMask = 0x0000C000u;

// Steel cage: the cage wall mesh is loaded and the cage/stage-set bones are shown.
// verified: ring orig_func_8001B548 (`kCageWallMesh` branch); states orig_show_arena.
inline constexpr u32 kSteelCage = 0x00010000u;

// [behaviour] Changes the HUD panel layout pick for controller-owned slots and suppresses the
// manager / run-in assignment. hud orig_update_hud_panels (`match_flags & 0x80000`);
// ring orig_set_up_match_memory (`(cur_flags & 0x80000) == 0`). Meaning [unverified].
inline constexpr u32 kBit80000 = 0x00080000u;

// The optional extra ring piece is built. verified: ring orig_func_8001B548 (comment
// "Optional extra ring piece (enabled when match_flags bit 0x100000 is set)").
// Also blocks area changes (states orig_start_area_change_any_count) and, together with
// kSteelCage, switches the HUD marker to the cage-climb / ladder-prize slot masks
// (hud orig_update_hud_panels, mask 0x110000). "Ladder match" is [unverified].
inline constexpr u32 kExtraRingPiece = 0x00100000u;

// [behaviour] Time-limit expiry is decided on health instead of being declared a draw.
// six_rw rw_80117438_body (`!(tl_match_flags & 0x200000)` -> draw). With kEntrantRotation
// (mask 0x204000) a loser gets Wrestler control_flags 0x08 (ring orig_eliminate_wrestlers).
inline constexpr u32 kBit200000 = 0x00200000u;

// [behaviour] Slots 2+ of a singles match are always run-ins, and a walking-in ally does not get
// Wrestler control_flags 0x08. ring orig_set_up_match_memory (`is_run_in`);
// hud orig_wrestler_state_163_rumble_entrant_walk_in. Meaning [unverified].
inline constexpr u32 kBit400000 = 0x00400000u;

// [behaviour] Forces time_limit = 7 and slot_difficulty = 3 for every slot at match set-up, and
// shortens the post-match delay. ring orig_set_up_match_memory (`initial_flags & 0x02000000`);
// hooks hooks_match_step_body. The pack brief calls this "gauntlet / 100-man": [unverified].
inline constexpr u32 kBit2000000 = 0x02000000u;

// Team sizes are active: cleared at match set-up, then set again when kEntrantRotation is set
// and team_sizes[0] != 0. verified: ring orig_set_up_match_memory (`cleared_flags | 0x04000000`).
inline constexpr u32 kTeamSizesActive = 0x04000000u;
inline constexpr u32 kTeamSizesActiveClearMask = 0xFBFFFFFFu;

// Composite masks exactly as tested in ref/ (kept so migrated code can be diffed 1:1).
inline constexpr u32 kSinglesOrTeamHigh = 0x00021000u;    // hud walk-in: ally path vs Rumble entrant path
inline constexpr u32 kFreeForAllOrTeamHigh = 0x00028000u; // six_rw rw_80117438_body, KO scan
inline constexpr u32 kCageOrExtraPiece = 0x00110000u;     // hud orig_update_hud_panels, marker choice
inline constexpr u32 kSinglesCageTest = 0x00011000u;      // ring orig_set_up_match_memory (== kSingles)
inline constexpr u32 kRotationWithBit200000 = 0x00204000u; // ring orig_eliminate_wrestlers
}  // namespace MatchFlags

// =================================================================================================
// MatchType -- bits of nm::match_type()  (s32 at nm::addr::match_type, glob)
// =================================================================================================
namespace MatchType {
// The low ten bits are the match-type selection and are cleared when the Match Type page opens.
// verified: menus orig_init_exhibition_page (`match_type & ~0x3FF`) and its comment.
inline constexpr u32 kSelectionMask = 0x000003FFu;

// Participant layout bits, written by the highlighted row together with picks_wanted.
// verified (values and pick counts): states orig_set_match_type_from_row, default branch:
//   label 0x851C -> 1 (2 picks), 0x851D -> 2 (4 picks), 0x851E -> 4 (3 picks), 0x851F -> 8 (3 picks),
//   0x8520 -> 0x10 (2 picks). The row captions themselves are not in ref/: names are [behaviour].
inline constexpr u32 kLayout2Picks = 0x00000001u;
inline constexpr u32 kLayout4Picks = 0x00000002u;
inline constexpr u32 kLayout3PicksA = 0x00000004u;
inline constexpr u32 kLayout3PicksB = 0x00000008u;
inline constexpr u32 kLayout2PicksAlt = 0x00000010u;

// Category bits. verified: states orig_set_match_type_from_row
//   context 5 -> base 0x40, context 6 -> base 0x100 (comment "Cage / Ladder / Hardcore category
//   contexts"); context 4 -> base 0x80 (comment "Handicap / Triple Threat category").
// Which of 0x40 / 0x100 is cage, ladder or hardcore is [unverified].
inline constexpr u32 kCategoryContext5 = 0x00000040u;
inline constexpr u32 kCategoryHandicapOrTripleThreat = 0x00000080u;
inline constexpr u32 kCategoryContext6 = 0x00000100u;

// Royal Rumble. verified: menus orig_build_match_records comment ("Royal Rumble flag 0x200");
// six_a results_columns_fill comment ("Royal Rumble (match_type & 0x200)").
inline constexpr u32 kRoyalRumble = 0x00000200u;

// Multi Play mode bits, always OR-ed with kRoyalRumble. verified: states
// orig_set_match_type_from_row and orig_confirm_match_setup_item (context 1, "Multi Play"):
//   label 0x8524 -> 0x10000, label 0x8522 -> 0x20000, label 0x8523 -> 0x40000.
inline constexpr u32 kMultiPlayLabel8524 = 0x00010000u;
inline constexpr u32 kMultiPlayLabel8522 = 0x00020000u;
inline constexpr u32 kMultiPlayLabel8523 = 0x00040000u;
// The wide (slots 4+) Rumble fill is skipped when either of these is set.
// verified: six_b fill_rumble_slots_past_four (`(match_flags & 0x00050000) == 0`).
inline constexpr u32 kNoWideRumbleFillMask = 0x00050000u;
}  // namespace MatchType

// Menu row label IDs that select a match type. verified: states orig_set_match_type_from_row
// (the right-hand value is the match_type written in the default menu contexts).
enum class MatchTypeLabel : u16 {
    kRow851C = 0x851C,  // match_type 0x001, 2 picks
    kRow851D = 0x851D,  // match_type 0x002, 4 picks
    kRow851E = 0x851E,  // match_type 0x004, 3 picks
    kRow851F = 0x851F,  // match_type 0x008, 3 picks
    kRow8520 = 0x8520,  // match_type 0x010, 2 picks
    kRoyalRumble = 0x8521,  // match_type 0x200, 4 picks, mode_number 4
    kMultiPlayA = 0x8522,  // match_type 0x20000 | 0x200 (context 1)
    kMultiPlayB = 0x8523,  // match_type 0x40000 | 0x200 (context 1)
    kMultiPlayC = 0x8524,  // match_type 0x10000 | 0x200 (context 1)
    kRow8525 = 0x8525,  // match_type 0x041, 2 picks
    kRow8526 = 0x8526,  // match_type 0x042, 4 picks
    kRow8527 = 0x8527,  // match_type 0x044, 3 picks
    kRow8528 = 0x8528,  // match_type 0x048, 3 picks
    kRow8529 = 0x8529,  // match_type 0x081, 3 picks
    kRow852A = 0x852A,  // match_type 0x084, 4 picks
    kRow852B = 0x852B,  // match_type 0x088, 4 picks
    kRow852C = 0x852C,  // match_type 0x101, 2 picks
    kRow852D = 0x852D,  // match_type 0x102, 4 picks
    kRow852E = 0x852E,  // match_type 0x104, 3 picks
    kRow852F = 0x852F,  // match_type 0x108, 3 picks
};

// =================================================================================================
// MatchRules -- bits of nm::match_rules()  (s32 at nm::addr::match_rules, glob)
// =================================================================================================
namespace MatchRules {
// [behaviour] When clear, a walking-in entrant who touches another wrestler stops his walk.
// hud orig_wrestler_state_163_rumble_entrant_walk_in (`match_rules & 0x400`).
inline constexpr u32 kBit400 = 0x00000400u;

// Falls rule: time-limit and decision logic compare falls.
// verified: six_rw rw_80117438_body (`falls_rule_flag = nm::match_rules() & 0x80000`).
inline constexpr u32 kFallsRule = 0x00080000u;

// [behaviour] "Rule 0x100000": result music 0xA when slot 0 did not win (six_a
// result_music_any_count comment); Rumble eliminations are recorded (ring
// orig_eliminate_wrestlers); the announce table stays hidden (states orig_show_arena).
inline constexpr u32 kRule100000 = 0x00100000u;

// [behaviour] Blocks ring/backstage area changes. states orig_start_area_change_any_count.
inline constexpr u32 kNoAreaChange = 0x00200000u;

// Byte offsets of the per-rule option bytes in the MatchRules record.
// verified: fld nm::field::MatchRules (pinfall, submission, tko, rope_break, dq, count_out, blood).
inline constexpr u32 kPinfallOffset = 0x1u;
inline constexpr u32 kSubmissionOffset = 0x2u;
inline constexpr u32 kTkoOffset = 0x3u;
inline constexpr u32 kRopeBreakOffset = 0x4u;
inline constexpr u32 kDqOffset = 0x5u;
inline constexpr u32 kCountOutOffset = 0x7u;
inline constexpr u32 kBloodOffset = 0x8u;
}  // namespace MatchRules

// =================================================================================================
// Match result word -- nm::match_result_bits() and the `how` argument of the end-of-match routine
// =================================================================================================
namespace MatchResultBits {
// Winner bit for slot n (0..3) is 1 << n; loser bit is 0x10 << n.
// verified: ring orig_eliminate_wrestlers; six_rw six_rw_80119C28; six_a challenge_hits_condition
// comment ("match_result_bits 0x10..0x80 for slots 0..3").
inline constexpr u32 kWinnerSlot0 = 0x00000001u;
inline constexpr u32 kWinnerSlotMask = 0x0000000Fu;
inline constexpr u32 kLoserSlot0 = 0x00000010u;
inline constexpr u32 kLoserSlotMask = 0x000000F0u;
// Winning side in a team match: 0x100 if the first winner has control_flags 0x20, else 0x200.
// verified: ring orig_eliminate_wrestlers (`side_bit`).
inline constexpr u32 kWinningSideA = 0x00000100u;
inline constexpr u32 kWinningSideB = 0x00000200u;
// End-of-match records are archived. verified: ring orig_eliminate_wrestlers comment
// ("archives end-of-match records when `how & 0x400` is set").
inline constexpr u32 kArchiveRecords = 0x00000400u;
// A finish move is recorded for the first loser. verified: ring orig_eliminate_wrestlers
// (`(how & 0x6000) != 0` -> result_finish_move).
inline constexpr u32 kFinishMoveMask = 0x00006000u;
// Decision request code handled first by the result routine. verified: six_rw rw_80117438_body
// (`arg0 == 0x800000`).
inline constexpr u32 kDecisionRequest800000 = 0x00800000u;
}  // namespace MatchResultBits

// Match state-machine phases (nm::addr::match_phase_counter). verified: hooks, comment on
// hooks_match_step_body.
enum class MatchPhase : u32 {
    kPreMatchInit = 0,
    kCountdownAndReveal = 1,
    kLive = 2,
    kWinnerResolution = 3,
    kPostMatch = 4,
};

// =================================================================================================
// WrestlerFlags -- bit fields inside the Wrestler record (fld nm::field::Wrestler)
// =================================================================================================
namespace WrestlerFlags {

// ---- flags_80 (u16 at +0x80) ----
namespace Flags80 {
// [behaviour] Set every step of state 163 (walk-in). hud orig_wrestler_state_163_rumble_entrant_walk_in.
inline constexpr u16 kWalkInStepping = 0x0001u;
// [behaviour] Set every step of state 4 (rope rebound). hud orig_wrestler_state_4_rope_rebound.
inline constexpr u16 kRopeReboundStepping = 0x0020u;
// Either bit raises camera slot-mask bit 0x1000. verified: six_a camera_slot_mask_any_count.
inline constexpr u16 kCameraInViewMask = 0x00C0u;
}  // namespace Flags80

// ---- area_bits (u16 at +0x82) ----
namespace AreaBits {
// [behaviour] Set / cleared as a pair during state 113 (dive over the ropes): bit 0 is cleared
// and bit 2 set when the contact window opens; later bit 2 is cleared and bit 0 set.
// states orig_wrestler_state_113_dive_over_ropes.
inline constexpr u16 kBit0 = 0x0001u;
inline constexpr u16 kBit2 = 0x0004u;
// Either low bit puts the wrestler on side A in the multi-side decision.
// verified: six_rw rw_80117438_body (`(*area_bits_ptr) & 3`).
inline constexpr u16 kSideAMask = 0x0003u;
// Bit 2 is copied to camera slot-mask bit 0x2000 (`(area_bits << 11) & 0x2000`).
// verified: six_a camera_slot_mask_any_count.
inline constexpr u16 kCameraFlagBit = 0x0004u;
}  // namespace AreaBits

// ---- run_flags (u16 at +0x86; the LOW halfword of the big-endian word at +0x84) ----
namespace RunFlags {
// [behaviour] Set together when a rebound sends the wrestler running again (`| 3`).
// hud orig_wrestler_state_4_rope_rebound.
inline constexpr u16 kRunningMask = 0x0003u;
// [behaviour] Required for the springboard / rebound-special check; with kBit200 clear it selects
// the plain running exit. hud orig_wrestler_state_4_rope_rebound (`run_flags & 0x20`, `& 0x220`).
inline constexpr u16 kBit20 = 0x0020u;
// [behaviour] Cleared when the rebound launches (`& 0xFF7F`). hud orig_wrestler_state_4_rope_rebound.
inline constexpr u16 kBit80 = 0x0080u;
// [behaviour] Set when the rebound special is requested with button 0x8000 held.
// hud orig_wrestler_state_4_rope_rebound (`run_flags | 0x200`).
inline constexpr u16 kBit200 = 0x0200u;
// Masks exactly as written in ref/.
inline constexpr u16 kSpringboardBlockMask = 0x0280u;  // must be clear to allow the special
inline constexpr u16 kReboundExitMask = 0x0220u;       // `== 0x20` picks the running exit
inline constexpr u16 kReboundKeepMask = 0xFF5Bu;       // bits kept before `| 3`
// The word-sized load at +0x84 that the original code used reaches these bits in its low
// halfword. verified: hud, comment above the `& 0x220u` test.
inline constexpr u32 kWordOffset = 0x84u;
inline constexpr u32 kHalfOffset = 0x86u;
}  // namespace RunFlags

// ---- flags_8c (u16 at +0x8C) ----
namespace Flags8C {
// [behaviour] Set on the wrestler who starts an area change. states orig_start_area_change_any_count.
inline constexpr u16 kAreaChangeStarter = 0x8000u;
}  // namespace Flags8C

// ---- Wrestler::match_flags (u16 at +0x94; NOT the global nm::match_flags()) ----
namespace SlotMatchFlags {
// Out of the match (loser / eliminated): the camera treats the slot as out of play.
// verified: ring orig_eliminate_wrestlers ("Mark losers", `| 1`); six_a camera_slot_mask_any_count.
inline constexpr u16 kEliminated = 0x0001u;
// Marked as a winner; cleared for every slot before winners are marked.
// verified: ring orig_eliminate_wrestlers ("Mark winners", `| 4`, `& 0xFFFB`); six_rw six_rw_80119C28.
inline constexpr u16 kWinner = 0x0004u;
// [behaviour] Decides which side is reported as the winner of a decision in a singles match and
// marks the slot found by the KO scan. six_rw rw_80117438_body (record `+0x94 & 0x200`).
inline constexpr u16 kBit200 = 0x0200u;
}  // namespace SlotMatchFlags

// ---- control_flags (u8 at +0xE9) ----
namespace ControlFlags {
// Manager of a singles-match wrestler (slot 2+, same superstar and costume as the paired entry).
// verified: ring orig_set_up_match_memory (`control_flags = 1u`) with its comment
// ("run-in/manager control flags"). Must be clear for the springboard rebound
// (hud orig_wrestler_state_4_rope_rebound).
inline constexpr u8 kManager = 0x01u;
// Run-in. verified: ring orig_set_up_match_memory (`control_flags = 2u; run_in_bits = 2u`).
inline constexpr u8 kRunIn = 0x02u;
// [behaviour] Marks the single side-A wrestler in the 0x800000 decision and excludes a winner's
// partner from being marked. six_rw rw_80117438_body (`& 4`); six_rw six_rw_80119C28.
inline constexpr u8 kBit04 = 0x04u;
// [behaviour] Set on a walked-in ally (unless MatchFlags::kBit400000) and on losers under mask
// 0x204000; excludes the slot from "in camera view". hud orig_wrestler_state_163_rumble_entrant_walk_in;
// ring orig_eliminate_wrestlers; six_b slots_in_view_mask comment ("bit 0x08 clear").
inline constexpr u8 kBit08 = 0x08u;
// In play / in camera view. verified: six_b slots_in_view_mask comment ("control_flags bit 0x10
// set"); six_a camera_slot_mask_any_count; cleared on a loser with no replacement entrant
// (ring orig_eliminate_wrestlers, `& 0xEF`).
inline constexpr u8 kInPlay = 0x10u;
// [behaviour] Side selector for MatchResultBits::kWinningSideA / kWinningSideB.
// ring orig_eliminate_wrestlers (`control_flags & 0x20`).
inline constexpr u8 kSideSelect = 0x20u;
}  // namespace ControlFlags

// ---- run_in_bits (u8 at +0xF1) ----
namespace RunInBits {
// A replacement Rumble entrant is queued for this slot.
// verified: ring orig_eliminate_wrestlers (`rumble_next_entrant(loser_slot) != 0` -> `| 1`).
inline constexpr u8 kReplacementQueued = 0x01u;
// Run-in. verified: ring orig_set_up_match_memory; hud orig_wrestler_state_163_rumble_entrant_walk_in.
inline constexpr u8 kRunIn = 0x02u;
// [behaviour] In a singles match, slot 0 / slot 1 having this bit raises match_event_bits 1 / 2.
// ring orig_eliminate_wrestlers.
inline constexpr u8 kBit08 = 0x08u;
// [behaviour] Set when the walk-in animation ends in a MatchFlags::kEntrantRotation match.
// hud orig_wrestler_state_163_rumble_entrant_walk_in (phase 16).
inline constexpr u8 kWalkInDone = 0x10u;
}  // namespace RunInBits

// ---- look_bits (u8 at +0xF3) ----
namespace LookBits {
// [behaviour] At match end, a present wrestler with this bit ORs his rw_slot_end_event_bits
// word into match_event_bits. ring orig_eliminate_wrestlers.
inline constexpr u8 kEndEvent = 0x02u;
}  // namespace LookBits

// ---- aftermath_bits (u16 at +0x92) ----
// The field is named in fld / views, but no file in ref/ reads or writes an individual bit of it,
// so no bit constants are defined. [unverified]

// ---- other single-bit fields with one verified use each ----
namespace Misc {
// meter_flags (u8 at +0xEE). [behaviour] Compared between the wrestler and his target in the
// rebound-special check. hud orig_wrestler_state_4_rope_rebound.
inline constexpr u8 kMeterFlagsBit04 = 0x04u;
// held_flags (u8 at +0xEF). [behaviour] Must be clear for the springboard rebound. Same routine.
inline constexpr u8 kHeldFlagsBit01 = 0x01u;
// posture (u8 at +0xEC). Blocking posture for the corner-group check.
// verified: six_b group_free_of_blocking_states comment ("posture bit 0x08").
inline constexpr u8 kPostureBlocking = 0x08u;
// tie_up_bits (u8 at +0xF0). [behaviour] Cleared when a slide rebound launches (`& 0xFD`).
// hud orig_wrestler_state_4_rope_rebound.
inline constexpr u8 kTieUpBit02 = 0x02u;
// dive_flags (u8 at +0xEA). [behaviour] A dive contact with this bit counts a hit stat.
// states orig_wrestler_state_113_dive_over_ropes.
inline constexpr u8 kDiveFlagsCountHit = 0x08u;
// MatchInfo::ability_bits (s32 at +0x34). [behaviour] Required for the springboard rebound.
// hud orig_wrestler_state_4_rope_rebound (`ability_bits() & 0x2000`).
inline constexpr u32 kAbilitySpringboard = 0x00002000u;
// Bone::hidden (u8 at +0x18). Bit 0x80 hides a bone; `& 0x7F` shows it.
// verified: states orig_show_arena; ring orig_func_8001B548 (`hidden() | 0x80u`, `& 0x7Fu`).
inline constexpr u8 kBoneHidden = 0x80u;
// DrawObject::flags (s32 at +0x0). Bit 0x80 hides the draw object of a bone.
// verified: six_a set_bone_draw_hidden_flag / clear_bone_draw_hidden_flag; hud orig_update_hud_panels
// (`& ~0x80` on the HUD name and spirit-bar draw objects).
inline constexpr u32 kDrawObjectHidden = 0x00000080u;
}  // namespace Misc

}  // namespace WrestlerFlags

// =================================================================================================
// Shared match bit words outside the Wrestler record
// =================================================================================================
namespace MatchWords {
// match_lock_bits: bit 0x800 is set while a walk-in is at phase 8 or later and cleared on release.
// verified: hud orig_wrestler_state_163_rumble_entrant_walk_in (`| 0x800u`, `& 0xF7FFu`); hooks.
inline constexpr u16 kLockLatePhase = 0x0800u;
// Sequence-lock word: bit 0x1000 marks a wide-slot (4+) holder tracked in rw_seq_lock.
// verified: hud take_sequence_lock comment (`his_bit & 0x1000`); six_b release_sequence_lock_any_count.
inline constexpr u16 kLockWideSlot = 0x1000u;
// match_fade_flags: [behaviour] bit 0x40 resets the lock word for an early-phase walk-in and
// suppresses the walk-in camera. hud orig_wrestler_state_163_rumble_entrant_walk_in.
inline constexpr u8 kFadeBit40 = 0x40u;
// match_start_flags: bit 0x02 selects the "again" set-up path (area re-entry).
// verified: ring orig_set_up_match_memory (`again != 0` -> `| 2u`); hooks hooks_match_step_body.
inline constexpr u8 kStartAgain = 0x02u;
// backstage_intact_bits reset value. verified: ring orig_set_up_match_memory (`= 0x7Fu`).
inline constexpr u8 kBackstageAllIntact = 0x7Fu;
// Camera slot mask: bits 0..5 in play and in view, bits 6..11 (0x40 << i) out of play or unused,
// 0x1000 / 0x2000 in-view camera flags. verified: six_a camera_slot_mask_any_count comment.
inline constexpr u16 kCameraInViewBase = 0x0001u;
inline constexpr u16 kCameraOutOfPlayBase = 0x0040u;
inline constexpr u16 kCameraFlagA = 0x1000u;
inline constexpr u16 kCameraFlagB = 0x2000u;
// Replay snapshot enable bits: 0xF8 always, 0x00800000 with 5+ wrestlers, 0x01000000 with 6+.
// verified: six_b replay_snap_bits_any_count comment.
inline constexpr u32 kReplaySnapBase = 0x000000F8u;
inline constexpr u32 kReplaySnapFiveUp = 0x00800000u;
inline constexpr u32 kReplaySnapSixUp = 0x01000000u;
}  // namespace MatchWords

// Instant replay rings. verified: six_a record_replay_frame_any_count comment ("12-byte samples",
// "600-frame ring buffers"); six_b start_replay_rings comment ("0x1C20-byte sample ring").
namespace Replay {
inline constexpr u32 kSampleBytes = 12u;
inline constexpr u32 kRingFrames = 600u;
inline constexpr u32 kRingBytesPerWrestler = 0x1C20u;
static_assert(kSampleBytes * kRingFrames == kRingBytesPerWrestler, "replay ring size");
// Contact / prop list cap. verified: six_b contact_list_cap comment ("10-entry contact list").
inline constexpr u32 kContactListEntries = 10u;
}  // namespace Replay

// =================================================================================================
// MenuScreenId -- values of nm::menu_screen()  (s16 at nm::addr::menu_screen, glob)
// =================================================================================================
// verified: states orig_confirm_match_setup_item comment ("ARENA=5, PLAYER=6, MATCH=7, NUMBER=9,
// TITLE=12, RULES=21") and its case labels; menus orig_init_exhibition_page comment ("screen 7");
// states choose_title_or_screen comment ("screen 12").
enum class MenuScreenId : std::int16_t {
    kArena = 5,
    kPlayer = 6,
    kMatchType = 7,
    kNumber = 9,
    kTitle = 12,
    kRules = 21,
    // Entrance scene while front_end_mode == 0. verified: view (`is_ent = ... == 0u && ... == 42`,
    // and the "live entrance lighting ... during entrances" block using the same test).
    kEntrance = 42,
};
// Number of menu screen records and shared row bones built at start-up.
// verified: menus orig_build_menu_rows comment ("96 shared menu row draw-object bones",
// "all 43 menu screen records").
inline constexpr u32 kMenuScreenCount = 43u;
inline constexpr u32 kMenuRowBoneCount = 96u;
// Rows on the Match Type page are hidden "up to slot 17". verified: menus
// orig_init_exhibition_page comment.
inline constexpr u32 kMatchTypePageLastRow = 17u;
// "No next screen" result of a menu confirmation. verified: menus orig_confirm_menu_item comment.
inline constexpr s32 kNoNextScreen = -1;
// Scene IDs at or above this are dropped as invalid. verified: hooks hooks_scene_request comment.
inline constexpr s32 kFirstInvalidSceneId = 25;

// Menu contexts (native::ovl_menu_context()). Only the contexts ref/ labels are named.
enum class MenuContext : std::int8_t {
    // verified: states orig_set_match_type_from_row (`case 1:  // Multi Play`).
    kMultiPlay = 1,
    // verified: same routine (`case 4:  // Handicap / Triple Threat category`).
    kHandicapOrTripleThreat = 4,
    // verified: same routine (`case 5: case 6:  // Cage / Ladder / Hardcore category contexts`).
    kCageLadderHardcoreA = 5,
    kCageLadderHardcoreB = 6,
    // Treated like Multi Play for the wide Rumble fill. verified: six_b fill_rumble_slots_past_four
    // (`context == 1u || context == 7u`); its comment says "Multi Play or arcade Rumble", so the
    // pairing of 7 with "arcade Rumble" is by elimination: [unverified].
    kContext7 = 7,
    // Match records come from the multi-entrant list. verified: menus orig_build_match_records
    // comment ("context 8").
    kMultiEntrantList = 8,
};

// =================================================================================================
// WrestlerStateId -- values of Wrestler::state (s32 at +0x14)
// =================================================================================================
enum class WrestlerStateId : s32 {
    // verified: hud orig_wrestler_state_4_rope_rebound comment ("idle state 1").
    kIdle = 1,
    // verified: same comment ("launches the wrestler back across the ring into state 3").
    kRunning = 3,
    // verified: hud orig_wrestler_state_4_rope_rebound comment ("state 4 (running rope rebound)").
    kRopeRebound = 4,
    // verified: menus orig_wrestler_state_147_tagged_in_at_corner comment ("turnbuckle state 10");
    // also a blocking state in six_b group_free_of_blocking_states (0x0A).
    kTurnbuckle = 10,
    // Blocking states for the corner-group check; ref/ gives numbers only.
    // verified: six_b group_free_of_blocking_states comment (0x18 only while phase < 5).
    kBlocking18 = 0x18,
    kBlocking1C = 0x1C,
    kBlocking74 = 0x74,
    // verified: states orig_wrestler_state_113_dive_over_ropes comment ("finishes into state 48").
    kAfterDive = 48,
    // verified: states orig_wrestler_state_113_dive_over_ropes comment.
    kDiveOverRopes = 113,
    // verified: states orig_wrestler_state_114_outside_dive comment.
    kOutsideDive = 114,
    // verified: menus orig_wrestler_state_147_tagged_in_at_corner comment.
    kTaggedInAtCorner = 147,
    // verified: hud orig_wrestler_state_163_rumble_entrant_walk_in comment; tested as 0xA3 in
    // six_rw rw_80117438_body and hooks hooks_match_step_body.
    kWalkIn = 163,
    // Slot-mask routine reports wrestlers in 0xBD (at phase 3) and 0xC4; ref/ gives numbers only.
    // verified: six_b slots_in_states_c4_bd_mask comment.
    kState_BD = 0xBD,
    // verified: states orig_start_area_change_any_count comment ("state 190") and
    // `ama_set_wrestler_state(ctx, wrestler, 0xBE)`.
    kAreaChange = 190,
    kState_C4 = 0xC4,
};
static_assert(static_cast<s32>(WrestlerStateId::kWalkIn) == 0xA3);
static_assert(static_cast<s32>(WrestlerStateId::kAreaChange) == 0xBE);
// Phase of state 163 from which the sequence lock counts as "late". verified: hud
// orig_wrestler_state_163_rumble_entrant_walk_in (`phase_after_lock < 8`).
inline constexpr s32 kWalkInLatePhase = 8;

// =================================================================================================
// VenueId / ArenaAreaId -- nm::venue(), nm::match_venue(), nm::match_area(), nm::arena_area()
// =================================================================================================
namespace Area {
// Areas below this are ring areas; areas at or above it are backstage areas.
// verified: hud orig_wrestler_state_163_rumble_entrant_walk_in (`area < 0xA` -> ring placement,
// else backstage entry point; comment "ramp or backstage entry point"); hud orig_update_hud_panels
// (`camera_area() < 0xA`); six_a record_replay_frame_any_count.
inline constexpr s32 kFirstBackstageArea = 10;
// A door moves between a ring area and its backstage area by +/- 0xA.
// verified: states orig_start_area_change_any_count (`match_area() + 0xA`, `- 0xA`,
// `match_start_venue + 0xA`).
inline constexpr s32 kRingToBackstageDelta = 0xA;
// Door codes. verified: same routine: negative -> current area + 0xA; >= 0x4000 -> current
// area - 0xA; >= 0x2000 -> start venue + 0xA; otherwise the low byte is the area itself.
inline constexpr u32 kDoorToRing = 0x4000u;
inline constexpr u32 kDoorToStartVenueBackstage = 0x2000u;
inline constexpr u32 kDoorAreaMask = 0x00FFu;
// Practice / stripped venue: floor, barricades, cage/stage set, crowd, table and flares are
// not built, and its ring uses area 1's asset words.
// verified: ring orig_func_8001B548 comment ("practice/stripped venue (`0x1E`)") and `area = 1`.
inline constexpr s32 kPracticeVenue = 0x1E;
inline constexpr s32 kPracticeVenueAssetArea = 1;
// Ring bone counts with and without the full arena. verified: ring orig_func_8001B548
// (`bone_count = 0xE` / `0x19`).
inline constexpr u32 kRingBonesPractice = 0xEu;
inline constexpr u32 kRingBonesFull = 0x19u;
// venue_mode value that skips the arena light flares. verified: ring orig_func_8001B548
// (`venue_mode() != 3u`). Meaning of the mode is [unverified].
inline constexpr u8 kVenueModeNoFlares = 3u;
// Backstage areas index walk-in start points as: area < 0x14 -> area + 1; area == 0x14 -> 0x19;
// otherwise the area itself. verified: hud orig_wrestler_state_163_rumble_entrant_walk_in.
inline constexpr s32 kWalkInTableSplitArea = 0x14;
inline constexpr s32 kWalkInTableArea14Index = 0x19;
}  // namespace Area

// =================================================================================================
// Display-list and audio command words seen at the renderer / audio boundary
// =================================================================================================
namespace Gbi {
// verified: six_b add_env_color_command comment ("G_SETENVCOLOR (0xFB000000)").
inline constexpr u32 kSetEnvColor = 0xFB000000u;
// verified: view, `case 0xDA:` annotated "(G_MTX)".
inline constexpr u32 kOpMtx = 0xDAu;
// Display-list call/branch opcode handled as `case 0xDE:` in view. The mnemonic is not written
// in ref/: [unverified] (G_DL).
inline constexpr u32 kOpDE = 0xDEu;
// Segment-table write: command with (w0 >> 16) & 0xFF == 0x06 sets segment (w0 & 0xFFFF) / 4.
// verified: view, segment handling line ("a segment's base is a whole physical address").
inline constexpr u32 kMoveWordSegmentIndex = 0x06u;
}  // namespace Gbi

namespace AudioCmd {
// verified: audio, case labels with their names in comments.
inline constexpr u32 kClearBuff = 2u;
inline constexpr u32 kSetVol = 9u;
inline constexpr u32 kDmemMove = 10u;
inline constexpr u32 kLoadAdpcm = 11u;
inline constexpr u32 kInterleave = 13u;
inline constexpr u32 kSetLoop = 15u;
// Fixed offsets inside the 4 KB sound working memory. verified: audio file header comment.
inline constexpr u32 kCodeBooksOffset = 0x3F0u;
inline constexpr u32 kBuffersOffset = 0x4F0u;
inline constexpr u32 kDryLeftOffset = 0x9D0u;
inline constexpr u32 kDryRightOffset = 0xB40u;
inline constexpr u32 kWetLeftOffset = 0xCB0u;
inline constexpr u32 kWetRightOffset = 0xE20u;
// Audio DAC frequency set at start-up. verified: six_b game_main comment ("28800 Hz").
inline constexpr u32 kDacFrequencyHz = 28800u;
}  // namespace AudioCmd

// =================================================================================================
// Result music. verified: six_a result_music_any_count comment and body.
// =================================================================================================
namespace ResultMusic {
inline constexpr s32 kRule100000Slot0Lost = 0xA;
inline constexpr s32 kDefaultTrack = 0x16;
inline constexpr s32 kFirstEntranceTheme = 0x17;
inline constexpr s32 kLastEntranceTheme = 0x4F;
}  // namespace ResultMusic

// =================================================================================================
// Controller words. verified: arcade_cont.cpp (comments on the status block).
// =================================================================================================
namespace Controller {
inline constexpr u16 kStandardPadType = 0x0005u;
inline constexpr u8 kPakAttached = 1u;
// Error left in a pad that did not answer (CHNL_ERR_NORESP >> 4). verified: arcade_cont.cpp NO_RESPONSE.
inline constexpr u8 kNoResponse = 8u;
// Buttons tested by the rebound special. [behaviour] hud orig_wrestler_state_4_rope_rebound
// (`controls_pressed() & 0xC030`, `& 0x8000`). Button names are [unverified].
inline constexpr u16 kReboundSpecialButtons = 0xC030u;
inline constexpr u16 kReboundSpecialHoldButton = 0x8000u;
}  // namespace Controller

// =================================================================================================
// Dual Announce Tables (TV-authentic side-by-side layout with a walkable center gap).
// Hard camera looks from -Z toward +Z: in render/bone space +X is screen-left and -X is screen-right;
// in physics/collision space (w.x(), XWallRec) X is negated (render_x = -col_x).
// =================================================================================================
namespace AnnounceTables {
inline constexpr int kCenterOffset = 165;          // center distance of each table from X=0
inline constexpr int kColHalfWidth = 113;          // stock table collision half-width (total 226u)
inline constexpr float kTable1RenderX = +165.0f;   // main table (JR & King): screen-left
inline constexpr float kTable2RenderX = -165.0f;   // blank secondary table: screen-right
inline constexpr int kTable1ColX = -165;           // main table collision X center (-278 .. -52)
inline constexpr int kTable2ColX = +165;           // secondary table collision X center (+52 .. +278)
}  // namespace AnnounceTables

}  // namespace nm::consts
