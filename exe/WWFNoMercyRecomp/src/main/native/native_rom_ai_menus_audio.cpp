// Native C++ Batch 86: AI decision/plan handlers, menu/bracket/keyboard/mall pages,
// HUD/text/backdrop rendering, wrestler states, audio DSP/envelopes, and PFS/GB pak I/O.
// 80 clean native C++ overrides (prefix: ama_).

// Every function keeps its original address tag; the prose under each tag describes what the native
// code does. "Plan" numbers are the CPU opponent's plan ids, "state" numbers are wrestler state ids.
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "native_logic_settings.h"
#include "nm_career_engine.h"
#include "nm_story_state.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

bool arcade_arenas_no_stage();
namespace ent {
bool in_full_arena_frame();
bool story_stage_is_pending();
}
namespace rs {
f32 ground_here(f32 x, f32 z);
}

extern "C" {
void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateThread_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSetIntMask_recomp(uint8_t* rdram, recomp_context* ctx);
void osStartThread_recomp(uint8_t* rdram, recomp_context* ctx);
void osViBlack_recomp(uint8_t* rdram, recomp_context* ctx);
void osViSetMode_recomp(uint8_t* rdram, recomp_context* ctx);
void osViSetSpecialFeatures_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);

void func_800EE1F0(uint8_t* rdram, recomp_context* ctx); // story_branch
void func_8011DAFC(uint8_t* rdram, recomp_context* ctx); // run_effect_records
}

namespace native {

// High 32 bits of a signed 32x32-bit multiply.
static inline s32 ama_mult_hi(s32 a, s32 b) {
    return (s32)(((s64)a * (s64)b) >> 32);
}

// Raw bit pattern of a float, for passing it through an integer argument.
static inline s32 ama_f32_bits(f32 v) {
    s32 bits;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

// func_800EC354 (put_story_cast_in_slot)
// Resolves a story cast code to a wrestler (a plain id, a story role, a rival, a free pick, a chapter
// man or a substitute for a match slot) and puts him in an entrant slot; the first four slots also get
// controller, costume, difficulty and story extras. Returns the packed wrestler id and costume.
s32 ama_put_story_cast_in_slot(s32 _a_slot, s32 _a_code, s32 _a_arg2, s32 _a_arg3, s32 _a_levels) {
    s32 slot = (s32)_a_slot;
    s32 code = (s32)_a_code;
    s32 arg2 = (s32)_a_arg2;
    s32 arg3 = (s32)_a_arg3;
    s32 levels = (s32)_a_levels;

    s32 superstar = 0;
    s32 player = -1;
    if (!(code & 0x8000)) {
        superstar = code;
    } else {
        s32 kind = code & 0x8F00;
        if (kind == 0x8000) {
            const bool has_att_ovr = (code & 0x4000) != 0;
            const uint8_t ovr_cos = static_cast<uint8_t>((code >> 12) & 3);
            if (nm::state::story_rt().active) {
                const uint32_t idx = static_cast<uint32_t>(code & 0xFF);
                const uint16_t rid = native::career_role_get(idx);
                const uint8_t rcos = has_att_ovr ? ovr_cos : native::career_role_costume_get(idx);
                superstar = (static_cast<s32>(rid & 0x0FFFu)) | (static_cast<s32>(rcos & 3u) << 12);
            } else {
                s32 idx = code & 7;
                const uint8_t rcos = has_att_ovr ? ovr_cos : *P<u8>(nm::addr::story_cast_costumes + (u32)idx);
                superstar = (*P<u16>(nm::addr::story_champion + (u32)(idx * 2)) & 0xFFF)
                          | (static_cast<s32>(rcos & 3u) << 12);
            }
            if ((code & 0x8FFFu) <= 0x8001u) {
                player = (code & 0x8FFFu) - 0x8000;
            }
        } else if (kind == 0x8100) {
            superstar = static_cast<s32>(native::hooks_story_rival(code & 0xF)) & 0xFFFF;
        } else if (kind == 0x8200) {
            superstar = static_cast<s32>(native::hooks_story_pick(code)) & 0xFFFF;
        } else if (kind == 0x8300) {
            superstar = static_cast<s32>(native::save_story_chapter_man(code)) & 0xFFFF;
        } else if (kind == 0x8400) {
            u32 off = (u32)((code & 3) * 4);
            s32 packed = (*P<s32>(nm::addr::match_slot_superstars + off) & 0xFFF)
                       | (*P<s32>(nm::addr::match_slot_costumes + off) << 12);
            superstar = static_cast<s32>(native::tfs_story_substitute_superstar(packed, 1)) & 0xFFFF;
        }
    }

    if (slot >= 0) {
        u32 slot_off2 = (u32)(slot * 2);
        *P<u16>(nm::addr::entrant_ids + slot_off2) = (u16)(superstar & 0xFFF);
        *P<s8>(nm::addr::entrant_costumes + (u32)slot) = (s8)((superstar >> 12) & 3);
        *P<s8>(nm::addr::entrant_difficulty + (u32)slot) = (s8)arg3;
        if (slot < 4) {
            u32 slot_off4 = (u32)(slot * 4);
            *P<s32>(nm::addr::match_slot_controllers + slot_off4) = arg2;
            s32 eid = (s32)*P<u16>(nm::addr::entrant_ids + slot_off2);
            s32 diff = (s32)*P<u8>(nm::addr::entrant_difficulty + (u32)slot);
            *P<s32>(nm::addr::match_slot_costumes + slot_off4) = (s32)*P<u8>(nm::addr::entrant_costumes + (u32)slot);
            *P<s16>(nm::addr::slot_difficulty + slot_off2) = (s16)diff;
            *P<s32>(nm::addr::match_slot_superstars + slot_off4) = eid;
            native::lkd_set_story_slot_extras(slot, levels, 0, player);
        }
    }
    return (s32)(superstar);
}

// func_8011F3A4 (wrestler_state_150_walk_to_ropes_to_leave)
// Wrestler state 150: works out which side of the ring he is nearest, turns toward it and walks to the
// ropes; on arrival changes to state 0x6E to leave.
void ama_wrestler_state_150_walk_to_ropes_to_leave(P<void> _a_step) {
    u32 step = (u32)_a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(man).flags_80() = (u16)(nm::view::WrestlerView(man).flags_80() | 1);
    man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase == 0) {
        s32 quad = native::math_quadrant_of_vector((s32)(man + 0x120));
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(cur).corner() = (s16)quad;
        cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(cur).phase() + 1;
        nm::view::WrestlerView(cur).phase() = next_phase;
        return;
    }
    if (phase != 1) {
        return;
    }
    s32 corner = (s32)nm::view::WrestlerView(man).corner();
    s32 target_angle = *P<s32>(nm::addr::side_angles + (u32)(corner * 4));
    native::pmc_turn_toward((s32)man, target_angle, 0x155, 0);
    u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 corner2 = (s32)nm::view::WrestlerView(cur).corner();
    s32 dpad = (s32)*P<u16>(nm::addr::side_stick_bits + (u32)(corner2 * 2));
    s32 res = native::gla_walk_by_stick((s32)step, dpad, 2) & 0xFFFF;
    if (res != 0) {
        native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x6E);
    }
}

// func_801250D0 (draw_league_result_cells)
// Draws the two mirrored result cells for a pair on the league table grid, growing them in with the
// result reveal progress.
void ama_draw_league_result_cells(P<P<void>> _a_display_list, s32 _a_arg1, s32 _a_arg2, s32 _a_arg3, s32 _a_arg4) {
    u32 dl_ptr = (u32)_a_display_list.a;
    s32 arg1 = (s32)_a_arg1;
    s32 arg2 = (s32)_a_arg2;
    s32 arg3 = (s32)_a_arg3;
    s32 arg4 = (s32)_a_arg4;

    u32 dl = *P<u32>(dl_ptr);
    nm::view::GfxView(dl).w0() = (s32)0xFA000000;
    nm::view::GfxView(dl).w1() = (s32)nm::view::Bytes4View(nm::addr::result_reveal_progress).b3();
    dl += 8u;

    s32 progress = nm::result_reveal_progress();
    s32 inset = ((0xFF - progress) * 0xE) / 510;
    for (s32 i = 0; i < 2; ++i) {
        u32 col, row;
        s32 a0, a1;
        if (i != 0) {
            row = (u32)(arg2 - arg4);
            col = (u32)(arg1 - arg3);
            a0 = arg1;
            a1 = arg2;
        } else {
            row = (u32)(arg1 - arg4);
            col = (u32)(arg2 - arg3);
            a0 = arg2;
            a1 = arg1;
        }
        s32 tile = native::misc_check_league_pair(a0, static_cast<u32>(a1)) * 0x10;
        if (row < 9U && (s32)col >= 0 && (s32)col < 9) {
            s32 x0 = ((s32)(col - 4) * 0xE) - inset;
            s32 x1 = ((s32)(col - 3) * 0xE) + inset;
            s32 y0 = ((s32)(row - 4) * 0xE) - inset;
            s32 y1 = ((s32)(row - 3) * 0xE) + inset;
            nm::view::GfxView(dl).w0() = (s32)0xE7000000;
            nm::view::GfxView(dl).w1() = 0;
            dl += 8u;
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, 0, tile, 0xF, tile + 0xF);
        }
    }
    *P<u32>(dl_ptr) = dl;
}

// func_80009B30 (slant_text_texture_lines)
// Slants the lines of a text texture: shifts each pixel row sideways by an amount that depends on its
// position within the text line (for italic-style text).
void ama_slant_text_texture_lines(P<void> _a_record, s32 _a_style) {
    u32 record = (u32)_a_record.a;
    s32 style = (s32)_a_style;

    s32 line_height = (style & 0x8000) ? 0x18 : 0xE;
    u32 pitch = (u32)nm::view::TextTextureView(record).pitch_u();
    s32 row = nm::text_slant_rows();
    s32 line_row = 0;
    s32 half_pitch = ((s32)(s16)pitch + (s32)((pitch << 16) >> 31)) >> 1;
    s32 row_bytes = row * half_pitch;

    while (row < ((s32)nm::view::TextTextureView(record).height() - nm::text_slant_rows()) + 1) {
        s32 rem_from_bot = line_height - LIFT_REM(line_row, line_height);
        s32 adj = rem_from_bot - 1;
        if (adj < 0) {
            adj = rem_from_bot + 2;
        }
        s32 dst_x = half_pitch - 1;
        s32 shift_nibbles = adj >> 2;
        s32 shift_bytes = (shift_nibbles + (s32)((u32)adj >> 31)) >> 1;
        u32 pic_base = nm::view::TextTextureView(record).picture_u();
        u32 src = pic_base + (u32)((half_pitch - (shift_bytes + 1)) + row_bytes);

        while (shift_bytes < dst_x) {
            u32 pair;
            if (src == 0) {
                pair = (u32)*P<u8>(src);
            } else {
                pair = (u32)*P<u8>(src) | ((u32)*P<u8>(src - 1) << 8);
            }
            if (shift_nibbles & 1) {
                pair >>= 4;
            }
            *P<u8>(pic_base + (u32)(dst_x + row_bytes)) = (u8)pair;
            dst_x -= 1;
            src -= 1;
        }
        while (dst_x >= 0) {
            *P<s8>(pic_base + (u32)(dst_x + row_bytes)) = 0;
            dst_x -= 1;
        }
        row += 1;
        line_row += 1;
        row_bytes += half_pitch;
    }
}

// func_8002A444 (script_start_sub_sound)
// Sound script command: starts a sub-sound (one- or two-byte id) one priority level up on a free
// channel and makes it share this channel's handle and wave data. Returns the script position after
// the command.
s32 ama_script_start_sub_sound(P<void> _a_channel, P<void> _a_script) {
    u32 channel = (u32)_a_channel.a;
    u32 script = (u32)_a_script.a;

    u32 sound_id = (u32)*P<u8>(script);
    u32 next_script = script + 1;
    if ((s32)sound_id >= 0x80) {
        next_script += 1;
        sound_id = ((sound_id & 0x7F) << 8) + (u32)nm::view::AudioScriptByteView(script).arg1();
    }

    s32 prio = nm::view::SoundChannelView(channel).priority() + 1;
    s32 vol = (s32)static_cast<s16>(nm::view::SoundChannelView(channel).volume());
    s32 pan = (s32)nm::view::SoundChannelView(channel).pan_scale();
    nm::view::SoundChannelView(channel).priority() = prio;
    s32 sub_handle = native::caa_start_sound_on_free_channel(P<void>(nm::view::SoundChannelView(channel).bank()), (s32)sound_id, vol, pan, prio);
    nm::view::SoundChannelView(channel).priority() = nm::view::SoundChannelView(channel).priority() - 1;

    if (sub_handle != 0) {
        s32 count = nm::sound_channel_count();
        u32 chan_arr = nm::ref<u32>(nm::addr::sound_channels);
        for (s32 i = 0; i < count; ++i) {
            u32 cur = chan_arr + (u32)(i * 0x13C);
            if (nm::view::SoundChannelView(cur).handle() == sub_handle) {
                nm::view::SoundChannelView(cur).handle() = nm::view::SoundChannelView(channel).handle();
                nm::view::SoundChannelView(cur).wave_data() = nm::view::SoundChannelView(channel).wave_data();
            }
        }
    }
    return static_cast<s32>(next_script);
}

// func_800DC6F0 (draw_text_at)
// Draws a text string as a picture at (x, y); flag bits choose the large font and centred,
// right-aligned or bottom-aligned placement.
void ama_draw_text_at_dl(u32& dl, s32 text, s32 x, s32 y, s32 arg4, s32 style, s32 flags) {
    u32 gfx = dl;
    s32 text_id = text;
    s32 style_bits = (flags & 0x10) ? (style | 0x8000) : style;
    if (text_id >= 0) {
        text_id |= (s32)0xC0000000;
    }
    u32 pic = (u32)native::tfs_menu_text_picture(text_id, style_bits & 0xFFFF);
    if (pic != 0) {
        native::awa_load_shared_palette_dl(gfx);
        s32 left = x;
        s32 top = y;
        if (flags & 0x800) {
            left = x - ((s32)(s16)static_cast<u16>(nm::view::TextTextureView(pic).width()) / 2);
        }
        if (flags & 0x400) {
            top = y - ((s32)(s16)static_cast<u16>(nm::view::TextTextureView(pic).height()) / 2);
        }
        if (flags & 0x100) {
            left -= (s32)static_cast<u16>(nm::view::TextTextureView(pic).width());
        }
        if (flags & 0x200) {
            top -= (s32)static_cast<u16>(nm::view::TextTextureView(pic).height());
        }
        u32 g = gfx;
        gfx = g + 8u;
        nm::view::GfxView(g).w0() = (s32)0xE3000C00;
        nm::view::GfxView(g).w1() = 0;
        s32 h = (s32)nm::view::TextTextureView(pic).height();
        s32 pitch = (s32)nm::view::TextTextureView(pic).pitch();
        native::htm_draw_image_in_tiles_dl(gfx, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, (s32)(s16)left, (s32)(s16)top, pitch, h, pitch, (h * (0x200 - arg4)) / 255);
        dl = gfx;
    }
}

void ama_draw_text_at(P<P<void>> _a_display_list, s32 _a_text, s32 _a_x, s32 _a_y, s32 _a_arg4, s32 _a_style, s32 _a_flags) {
    u32 dl_orig = *P<u32>(_a_display_list.a);
    u32 dl = dl_orig;
    ama_draw_text_at_dl(dl, _a_text, _a_x, _a_y, _a_arg4, _a_style, _a_flags);
    if (dl != dl_orig) {
        *P<u32>(_a_display_list.a) = dl;
    }
}

// func_800EAA08 (wrestler_state_137_caught_in_air)
// Wrestler state 137 (caught in mid-air): starts the catch reaction animation supplied by the catcher,
// slides into position unless the grab is flagged as fixed, then runs the end-of-animation handling.
void ama_wrestler_state_137_caught_in_air(P<void> _a_step) {
    u32 step = (u32)_a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase == 0) {
        u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 flag27 = nm::view::WrestlerView(target).grab_flags() & 0x08000000;
        if (flag27 != 0) {
            s32 file = native::movex_anim((s32)target, 1);
            native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), file, 3);
        } else {
            s32 file = native::movex_anim((s32)target, 1);
            native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), file, 2);
            native::glc2_start_placement_slide((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), (s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0);
        }
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(cur).phase() + 1;
        nm::view::WrestlerView(cur).phase() = next_phase;
        return;
    }
    if (phase != 1) {
        return;
    }
    u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    s32 flag27 = nm::view::WrestlerView(target).grab_flags() & 0x08000000;
    if (flag27 == 0) {
        native::chs_step_timed_slide((s32)man, 0);
    }
    native::maf_on_animation_ending((s32)step, 0x1A00);
}

// func_800EECE0 (check_story_retries)
// After a story match: takes the chosen branch, sets its story flag, and either moves on to the next
// node (computing the money won, reduced per retry used), offers a retry if any remain, or ends.
// Returns the next front-end step.
s32 ama_check_story_retries(void) {
    u32 branch = native::story_branch();
    u32 node = nm::ref<u32>(nm::addr::story_node_now);
    if (nm::view::StoryNodeFlagsView(node).flag_c() != 0) {
        native::chs_set_participant_from_chapter_match();
    }
    u32 flag_idx = (u32)nm::view::StoryBranchView(branch).flag_idx();
    if (flag_idx != 0) {
        native::core_set_flag_bit((s32)*P<u8>(nm::addr::story_branch_flag_bits + flag_idx));
        native::misc_store_flag_bits_in_save();
    }
    u16 next_node = nm::view::StoryBranchView(branch).next_node();
    if (next_node != 0) {
        native::lkd_set_story_slot_extras(-1, -1, 1, -1);
        node = nm::ref<u32>(nm::addr::story_node_now);
        nm::story_next_node() = next_node;
        nm::story_scene() = nm::view::StoryBranchView(branch).next_scene();
        s32 money = nm::story_money();
        nm::story_result_money_counted() = 0;
        nm::story_money_before() = money;
        if (!native::logic_story_money_enabled()) {
            nm::story_money_won() = 0;
        } else {
            u32 penalty = (u32)nm::view::StoryNodeFlagsView(node).retry_byte() >> 4;
            s32 retries = (s32)nm::story_retries_used();
            s32 base_reward = (s32)nm::view::StoryBranchView(branch).base_reward();
            s32 scale = 0xA - (s32)((u32)retries * penalty);
            nm::story_money_won() = (base_reward * scale) / 10;
        }
        return 7;
    }
    node = nm::ref<u32>(nm::addr::story_node_now);
    u32 max_retries = (u32)nm::view::StoryNodeFlagsView(node).retry_byte() & 0xF;
    if ((u32)nm::story_retries_used() < max_retries) {
        nm::text_box_state() = 0;
        return 6;
    }
    return 0xA;
}

// func_800F6D30 (ai_answer_target_grapple)
// CPU opponent: chooses how to answer when its target comes in for a grapple, picking a plan table by
// estimated distance, skill, spirit and difficulty, with a chance to counter-grab outright.
void ama_ai_answer_target_grapple(void) {
    s32 mash_chance = (s32)*P<s16>(nm::addr::ai_grapple_answer_chances + (u32)((s32)nm::ai_mash_level() * 2));
    f32 chance_factor = *P<f32>(nm::addr::ai_grapple_answer_factors + (u32)((s32)nm::ai_chance_index() * 4));
    u32 target = nm::ref<u32>(nm::addr::ai_target_now);
    s32 chance = LIFT_TRUNC_W_S((f32)mash_chance * chance_factor);
    if (nm::view::WrestlerView(target).target_slot() != (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) {
        return;
    }
    if (nm::view::WrestlerView(target).grab_flags() & 0x40) {
        s32 roll = native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance());
        if (roll != 0 && (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68() < nm::f64_170_11()) {
            s32 plan = (native::core_chance_in_1000(chance) != 0) ? 0x2A : 0x15;
            native::ai_set_plan(plan);
            return;
        }
    }
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    f64 est = (f64)nm::view::AiRecordView(rec).estimate_of_68();
    u32 table;
    if (nm::f64_200_4() < est) {
        if (native::core_chance_in_1000(0x12C) != 0) {
            native::gcf_ai_choose_running_attack_plan(2);
            return;
        }
        table = nm::addr::ai_grapple_answer_far_plan_table;
    } else if (nm::f64_175() < est) {
        table = (native::core_chance_in_1000(chance) != 0) ? nm::addr::ai_grapple_answer_mid_roll_plan_table : nm::addr::ai_grapple_answer_mid_plan_table;
    } else {
        s32 skill = nm::view::AiRecordView(rec).skill_chance();
        s32 spirit = (s32)nm::view::AiRecordView(rec).own_spirit_estimate();
        f64 mul = nm::f64_1p2_7();
        f32 cf2 = *P<f32>(nm::addr::ai_grapple_answer_factors + (u32)((s32)nm::ai_chance_index() * 4));
        s32 diff = nm::view::AiRecordView(rec).difficulty();
        if (diff < 7 && diff >= 5
            && (nm::view::WrestlerView(nm::ai_target_now()).control_flags() & 8)
            && ((s32)nm::view::AiRecordView(rec).target_stamina_estimate() - (s32)nm::view::AiRecordView(rec).own_stamina_estimate()) >= 0x29) {
            table = nm::addr::ai_grapple_answer_level_5_plan_table;
        } else {
            s32 near_roll = LIFT_TRUNC_W_D((f64)(skill + spirit) * mul * (f64)cf2)
                          * (s32)*P<s16>(nm::addr::ai_grapple_answer_chances + (u32)((s32)nm::ai_mash_level() * 2));
            table = (native::core_chance_in_1000(near_roll) != 0) ? nm::addr::ai_grapple_answer_near_roll_plan_table : nm::addr::ai_grapple_answer_near_plan_table;
        }
    }
    native::ai_pick_plan_from_table((s32)table);
}

// func_8012E0A8 (apply_player_choice)
// Applies the player's controller-assignment choice for the current mode: finds the option list for
// the menu context and match type, skips options needing more controllers than are connected,
// remembers the choice and sets the pick controllers.
void ama_apply_player_choice(s32 _a_choice) {
    s32 choice = (s32)_a_choice;
    s32 mctx = native::ovl_menu_context();
    u32 list_addr;
    if (mctx == 4) {
        s32 mt = nm::match_type();
        if (mt & 1) {
            list_addr = nm::addr::player_options_list_ctx4_type_1;
        } else if (mt & 4) {
            list_addr = nm::addr::player_options_list_ctx4_type_4;
        } else {
            list_addr = nm::addr::player_options_list_ctx4_default;
        }
    } else {
        s32 mt = nm::match_type();
        if (mt & 0x200) {
            list_addr = nm::addr::player_options_list_rumble;
        } else if (mt & 4) {
            list_addr = nm::addr::player_options_list_type_4;
        } else if (mt & 2) {
            list_addr = nm::addr::player_options_list_type_2;
        } else if (mt & 8) {
            list_addr = 0x80150000;
        } else {
            list_addr = nm::addr::player_options_list_default;
        }
    }
    s32 connected = nm::connected_controllers();
    s32 i = 0;
    while (i < 8) {
        s32 opt = (s32)*P<s8>(list_addr + (u32)i);
        if (opt >= 0 && connected < (s32)*P<u8>(nm::addr::player_option_controllers_needed + (u32)(opt * 6))) {
            i += 1;
        } else {
            break;
        }
    }
    if (choice >= 0 && choice >= i) {
        nm::remembered_player() = (s8)choice;
    } else {
        nm::remembered_player() = (s8)i;
    }
    s32 picked = (s32)*P<s8>(list_addr + (u32)(s32)nm::remembered_player());
    native::ctrl_set_pick_controllers(picked);
}

// func_80136D90 (pick_ground_grapple_move)
// Picks the ground grapple move for an attacker and victim from the position table, swapping in a
// special move when the special is charged; when flagged also sets the victim's matching receive move.
// Returns 1 in that case.
s32 ama_pick_ground_grapple_move(P<void> _a_wrestler, P<void> _a_wrestler_2) {
    u32 w1 = (u32)_a_wrestler.a;
    u32 w2 = (u32)_a_wrestler_2.a;

    u8 gflags = nm::view::WrestlerView(w1).grapple_flags();
    s32 f80_bit4 = nm::view::WrestlerView(w2).flags_80() & 0x10;
    s32 idx = (gflags & 1) * 4 + (f80_bit4 ? 2 : 0) + ((gflags & 2) ? 1 : 0);
    s32 listed = (s32)*P<s16>(nm::addr::ground_grapple_moves + (u32)(idx * 2));
    s32 move = listed;

    auto apply_special = [&](u32 holder) -> s32 {
        u16 sbits = nm::view::MatchInfoView(nm::view::WrestlerView(holder).match_info()).special_move_bits();
        if (listed == 0xEC && (sbits & 0x1000)) return 0x9B;
        if (listed == 0xEE && (sbits & 0x2000)) return 0x9C;
        if (listed == 0xF0 && (sbits & 0x4000)) return 0x9D;
        if (listed == 0xF2 && (sbits & 0x8000)) return 0x9E;
        return listed;
    };

    if ((nm::view::WrestlerView(w1).meter_flags() & 4) && f80_bit4 == 0) {
        move = apply_special(w1);
    }
    s32 slot;
    if (nm::view::WrestlerView(w1).grapple_flags() & 0x10) {
        move = apply_special(w2);
        slot = (s32)nm::view::WrestlerView(w2).slot();
    } else {
        slot = (s32)nm::view::WrestlerView(w1).slot();
    }
    native::gameplay_wrestler_set_move((s32)w1, slot, move);
    s32 result = 0;
    if ((nm::view::WrestlerView(w1).grapple_flags() & 8) || (nm::view::WrestlerView(w2).break_flags() & 0x10)) {
        native::gameplay_wrestler_set_move((s32)w2, (s32)nm::view::WrestlerView(w2).slot(), listed + 1);
        result = 1;
    }
    return (s32)(result);
}

// func_8013E51C (layout_keyboard_rows)
// Lays out the number/date entry keyboard for its mode (whole number, tenths or day of month): sets
// the grid label, puts the cursor on the current value and scrolls the grid to keep it visible.
void ama_layout_keyboard_rows(void) {
    u32 rows = static_cast<u32>(nm::keyboard_page_rows());
    s32 mode = nm::keyboard_mode();
    u32 row8 = rows + 0x440;
    s32 col, row;
    if (mode == 0) {
        nm::view::MenuRowView(row8).label() = 0x7C40;
        s32 delta = nm::measure_whole_cursor() - 0x79E;
        nm::view::MenuRowView(row8).kind_data() = 0;
        row = delta / 5;
        col = delta - row * 5;
    } else if (mode == 1) {
        nm::view::MenuRowView(row8).label() = 0x7C44;
        s32 delta = nm::measure_tenths_cursor() - 1;
        nm::view::MenuRowView(row8).kind_data() = 0;
        row = delta / 6;
        col = delta - row * 6;
    } else {
        nm::view::MenuRowView(row8).label() = 0x7C45;
        s32 val = nm::keyboard_value();
        s32 year = nm::measure_whole_cursor();
        s32 month = nm::measure_tenths_cursor();
        col = (val - 1) % 7;
        row = (val - 1) / 7;
        nm::view::MenuRowView(row8).list_top() = (s16)native::chs_days_in_month(year, month);
    }
    native::hfs_keyboard_key_place((s32)row8);
    if (nm::page_word_a() != 0xF) {
        nm::page_word_a() = col;
        nm::page_word_b() = row;
        if (row >= 6) {
            nm::view::MenuRowView(row8).kind_data() = (s16)row;
            s32 max_top = nm::keyboard_grid_row() - 6;
            if (max_top < (row & 0xFFFF)) {
                nm::view::MenuRowView(row8).kind_data() = (s16)max_top;
            }
            nm::page_word_b() = nm::page_word_b() - (s32)nm::view::MenuRowView(row8).kind_data();
        }
    }
}

// func_8013E6C0 (start_apron_attack)
// Starts an attack from the apron: stick direction or the target's position chooses between the inward
// state, the outward state or the turn-first state.
void ama_start_apron_attack(P<void> _a_step) {
    u32 step = (u32)_a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 zone = nm::view::WrestlerView(man).zone_index();
    u16 held = nm::view::StepContextView(step).controls_held();
    u32 zoff = (u32)(zone * 2);

    s32 in_mask = (s32)(*P<u16>(nm::addr::side_stick_bits_2 + zoff) & held);
    if (in_mask != 0) {
        native::wh_change_state((s32)man, 0x1F);
        return;
    }
    s32 out_mask = (s32)(*P<u16>(nm::addr::side_stick_bits + zoff) & held);
    if (out_mask != 0) {
        native::wh_change_state((s32)man, 0x20);
        return;
    }
    u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    u16 tarea = nm::view::WrestlerView(target).area_bits();
    if (tarea & 1) {
        native::wh_change_state((s32)man, 0x1F);
        return;
    }
    if (tarea & 0x3C4) {
        native::wh_change_state((s32)man, 0x20);
        return;
    }
    s32 bit1 = tarea & 2;
    if (bit1 != 0) {
        nm::view::WrestlerView(man).flags_8a() = (u16)(nm::view::WrestlerView(man).flags_8a() & 0xFFFB);
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 diff = native::math_angle_difference(nm::view::WrestlerView(cur).facing(), nm::view::WrestlerView(cur).travel_angle());
        if (diff <= 0) {
            u32 cur2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u16 f = (u16)(nm::view::WrestlerView(cur2).flags_8a() | 4);
            nm::view::WrestlerView(cur2).flags_8a() = f;
        }
        native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x21);
    }
}

// func_80144A38 (pick_superstar_from_choice_list)
// Loads a pick from the saved choice list: restores the backed-up picks, places the remaining listed
// wrestlers as further picks and opens the select screen on the chosen wrestler's page. Returns the
// select screen id.
s32 ama_pick_superstar_from_choice_list(s32 _a_n) {
    s32 n = (s32)_a_n;
    u32 n_off = (u32)(n * 2);
    s32 superstar = 0;
    if (native::core_superstar_exists((s32)*P<u16>(nm::addr::choice_list_kept_choice + n_off)) != 0) {
        superstar = native::roster_ord_to_id((s32)*P<u16>(nm::addr::choice_list_kept_choice + n_off));
    }
    native::mem_copy_memory((s32)nm::addr::select_picks, (s32)nm::addr::select_picks_backup, 0x258);
    u32 cur = (u32)native::mn_cursor_pick();
    nm::select_picks() = *P<u16>(cur);
    u32 cur2 = (u32)native::mn_cursor_pick();
    nm::select_pick_costume() = nm::view::Bytes4View(cur2).b2();
    nm::picks_placed() = 1;

    for (s32 i = 0; i < 5; ++i) {
        if (i != n) {
            u16 entry = *P<u16>(nm::addr::choice_list_kept_choice + (u32)(i * 2));
            if (entry != 0) {
                s32 ss = native::roster_ord_to_id((s32)entry);
                s32 placed = nm::picks_placed();
                u32 poff = (u32)(placed * 0xC);
                *P<s8>(nm::addr::select_pick_costume + poff) = 0;
                *P<s16>(nm::addr::select_picks + poff) = (s16)ss;
                nm::picks_placed() = placed + 1;
            }
        }
    }
    s32 pos;
    if (superstar != 0) {
        s32 page = native::mn_superstar_select_page(superstar);
        nm::select_shown_page() = (s16)page;
        pos = native::otf_offered_index_on_page((s32)(s16)page, superstar);
    } else {
        s32 id = (s32)nm::ref<s16>(nm::addr::select_picks);
        nm::select_shown_page() = (s16)native::mn_superstar_select_page(id);
        pos = -1;
    }
    nm::select_cursor() = (s16)pos;
    nm::select_state() = 0x80;
    return (s32)(0x1A);
}

// func_80144BA4 (measure_small_font_glyphs)
// Measures the left and right blank margins of each of the 16 glyphs in a row of the small font
// picture.
void ama_measure_small_font_glyphs(s32 _a_pixels, s32 _a_row) {
    s32 pixels = (s32)_a_pixels;
    s32 row = (s32)_a_row;

    u32 base = nm::addr::small_font_glyph_margins + (u32)(row << 7);
    for (s32 i = 0; i < 16; ++i) {
        s32 min_x = 16;
        s32 max_x = -1;
        for (s32 y = 0; y < 16; ++y) {
            for (s32 x = 0; x < 16; ++x) {
                s32 px = static_cast<s32>(native::misc_get_4bit_pixel(pixels, i * 16 + x, y)) & 0xFF;
                if (px != 1) {
                    if (x < min_x) min_x = x;
                    if (max_x < x) max_x = x;
                }
            }
        }
        if (max_x < min_x) {
            min_x = 5;
            max_x = 10;
        }
        u32 slot = base + (u32)(i * 8);
        nm::view::Span2iView(slot).start() = min_x;
        nm::view::Span2iView(slot).end() = 15 - max_x;
    }
}

// func_80026D40 (script_use_song_envelope)
// Sound script command: loads envelope number n of the channel's song (attack, decay, sustain and
// release times and levels) into the channel. Returns the script position after the command.
s32 ama_script_use_song_envelope(P<void> _a_channel, P<void> _a_script) {
    u32 channel = (u32)_a_channel.a;
    u32 script = (u32)_a_script.a;

    u32 idx = (u32)*P<u8>(script);
    u32 next_script = script + 1;
    if (idx & 0x80) {
        next_script += 1;
        idx = ((idx & 0x7F) << 8) | (u32)nm::view::AudioScriptByteView(script).arg1();
    }
    u32 song = static_cast<u32>(nm::view::SoundChannelView(channel).song());
    u32 env = nm::view::SoundSongRecView(song).w18() + idx * 7;
    u32 tscale = (u32)nm::view::SoundEnvelopeView(env).attack_time();
    if (tscale == 0) {
        tscale = 1;
    }
    nm::view::SoundChannelView(channel).envelope_time_scale() = (u8)tscale;
    nm::view::SoundChannelView(channel).time_scale() = LIFT_DIV(0x400, (s32)tscale);

    u8 env_start = nm::view::SoundEnvelopeView(env).attack_vol();
    nm::view::SoundChannelView(channel).envelope_start() = env_start;
    f64 one = nm::f64_1_8();

    u8 atk_f = nm::view::SoundEnvelopeView(env).decay_time();
    u8 peak = nm::view::SoundEnvelopeView(env).decay_vol();
    nm::view::SoundChannelView(channel).attack_frames() = atk_f;
    nm::view::SoundChannelView(channel).envelope_peak() = peak;
    nm::view::SoundChannelView(channel).attack_rate() = (f32)((one / (f64)(f32)(s32)atk_f) * (f64)(f32)((s32)peak - (s32)env_start));

    u8 dec_f = nm::view::SoundEnvelopeView(env).release_time();
    u8 sust = nm::view::SoundEnvelopeView(env).release_vol();
    nm::view::SoundChannelView(channel).decay_frames() = dec_f;
    nm::view::SoundChannelView(channel).envelope_sustain() = sust;
    nm::view::SoundChannelView(channel).decay_rate() = (f32)((one / (f64)(f32)(s32)dec_f) * (f64)(f32)((s32)sust - (s32)peak));

    u8 rel_f = nm::view::SoundEnvelopeView(env).flags();
    nm::view::SoundChannelView(channel).release_frames() = rel_f;
    nm::view::SoundChannelView(channel).release_rate() = (f32)(one / (f64)(f32)(s32)rel_f);
    return static_cast<s32>(next_script);
}

// func_80031AAC (al_decode_chunk)
// Audio decoder: emits the commands that load `bytes` of compressed data (through the filter's DMA
// callback), optionally set the loop state, and decode `samples` samples. Returns the next command
// pointer.
s32 ama_al_decode_chunk(s32 _a_commands, P<void> _a_filter, s32 _a_samples, s32 _a_bytes, u16 _a_out_addr, s32 _a_in_addr, s32 _a_flags) {
    u32 cmd = (u32)_a_commands;
    u32 filter = (u32)_a_filter.a;
    s32 samples = (s32)_a_samples;
    s32 bytes = (s32)_a_bytes;
    u16 out_addr = (u16)_a_out_addr;
    s32 in_addr = (s32)_a_in_addr;
    s32 flags = (s32)_a_flags;

    s32 align = 0;
    if (bytes > 0) {
        u32 dma_fn = static_cast<u32>(nm::view::ALLoadFilterView(filter).dma());
        s32 dma_addr = native::dispatch_al_dma_callback(dma_fn, nm::view::ALLoadFilterView(filter).mem_in(), bytes, nm::view::ALLoadFilterView(filter).dma_state());
        align = dma_addr & 7;
        s32 total = bytes + align;
        nm::view::GfxView(cmd)[0].w0() = (in_addr & 0xFFFF) | 0x08000000;
        nm::view::GfxView(cmd)[0].w1() = (total - ((total & 7) - 8)) & 0xFFFF;
        nm::view::GfxView(cmd)[1].w0() = 0x04000000;
        nm::view::GfxView(cmd)[1].w1() = dma_addr - align;
        cmd += 16;
    }
    if (flags & 2) {
        nm::view::GfxView(cmd)[0].w0() = 0x0F000000;
        nm::view::GfxView(cmd)[0].w1() = static_cast<s32>(P<void>(nm::view::ALLoadFilterView(filter).loop_state()).a) & 0x1FFFFFFF;
        cmd += 8;
    }
    nm::view::GfxView(cmd)[0].w0() = (((s32)(s16)in_addr + align) & 0xFFFF) | 0x08000000;
    nm::view::GfxView(cmd)[0].w1() = ((s32)out_addr << 16) | ((samples * 2) & 0xFFFF);
    nm::view::GfxView(cmd)[1].w0() = ((flags & 0xFF) << 16) | 0x01000000;
    nm::view::GfxView(cmd)[1].w1() = static_cast<s32>(P<void>(nm::view::ALLoadFilterView(filter).state()).a) & 0x1FFFFFFF;
    nm::view::ALLoadFilterView(filter).first() = 0;

    return static_cast<s32>((cmd + 16));
}

// func_800335C0 (fx_load_buffer)
// Audio effect: emits the commands that load `count` samples from the effect's circular delay buffer
// into a DMEM buffer, splitting the load in two when it wraps. Returns the next command pointer.
P<void> ama_fx_load_buffer(P<void> _a_fx, u32 _a_position, s32 _a_buffer, s32 _a_count, P<void> _a_commands) {
    u32 fx = (u32)_a_fx.a;
    u32 pos = (u32)_a_position;
    s32 buffer = (s32)_a_buffer;
    s32 count = (s32)_a_count;
    u32 cmds = _a_commands.a;

    u32 base = nm::view::ALFxView(fx).base();
    u32 len_bytes = (u32)(nm::view::ALFxView(fx).length() * 2);
    u32 end = base + len_bytes;
    if (pos < base) {
        pos += len_bytes;
    }
    s32 count_bytes = count * 2;
    u32 read_end = pos + (u32)count_bytes;
    s32 buf_lo = buffer & 0xFFFF;
    u32 dma_cmd;
    u32 next_cmd;
    if (end < read_end) {
        s32 first_bytes = ((s32)(end - pos) >> 1) * 2;
        nm::view::GfxView(cmds)[0].w0() = buf_lo | 0x08000000;
        nm::view::GfxView(cmds)[0].w1() = first_bytes & 0xFFFF;
        nm::view::GfxView(cmds)[1].w0() = 0x04000000;
        nm::view::GfxView(cmds)[1].w1() = native::os_virtual_to_physical((s32)pos);
        nm::view::GfxView(cmds)[2].w0() = ((buffer + first_bytes) & 0xFFFF) | 0x08000000;
        nm::view::GfxView(cmds)[2].w1() = (((s32)(read_end - end) >> 1) * 2) & 0xFFFF;
        nm::view::GfxView(cmds)[3].w0() = 0x04000000;
        dma_cmd = cmds + 24;
        next_cmd = cmds + 32;
        pos = nm::view::ALFxView(fx).base();
    } else {
        nm::view::GfxView(cmds)[0].w0() = buf_lo | 0x08000000;
        nm::view::GfxView(cmds)[0].w1() = count_bytes & 0xFFFF;
        nm::view::GfxView(cmds)[1].w0() = 0x04000000;
        dma_cmd = cmds + 8;
        next_cmd = cmds + 16;
    }
    nm::view::AcmdView(dma_cmd).w1() = native::os_virtual_to_physical((s32)pos);
    nm::view::GfxView(next_cmd)[0].w0() = 0x08000000;
    nm::view::GfxView(next_cmd)[0].w1() = (count * 2) & 0xFFFF;
    return P<void>((u32)((s32)(next_cmd + 8)));
}

// func_800EE084 (record_rumble_history)
// Stores the Rumble's final four into a story history record, ordered by elimination time, as packed
// id + costume words.
void ama_record_rumble_history(P<s16> _a_record) {
    u32 record = (u32)_a_record.a;
    s32 order[4];
    for (s32 i = 0; i < 4; ++i) {
        order[i] = *P<s32>(nm::addr::rumble_history_order_start + (u32)(i * 4));
    }
    for (s32 i = 0; i < 3; ++i) {
        for (s32 j = i; j < 4; ++j) {
            s32 a = order[i];
            s32 b = order[j];
            if (*P<u32>(nm::addr::slot_elimination_seconds + (u32)(a * 4)) < *P<u32>(nm::addr::slot_elimination_seconds + (u32)(b * 4))) {
                order[i] = b;
                order[j] = a;
            }
        }
    }
    s32 list_count = nm::entrant_list_count();
    for (s32 i = 0; i < 4; ++i) {
        u32 cos;
        s32 id;
        if (list_count >= 5) {
            s32 ent = *P<s32>(nm::addr::slot_result_entrant + (u32)(order[i] * 0x1C)) & 7;
            cos = (u32)*P<u8>(nm::addr::entrant_costumes + (u32)ent);
            id = (s32)(*P<u16>(nm::addr::entrant_ids + (u32)(ent * 2)) & 0xFFF);
        } else {
            u32 off = (u32)((order[i] & 3) * 4);
            cos = (u32)*P<s32>(nm::addr::match_slot_costumes + off);
            id = *P<s32>(nm::addr::match_slot_superstars + off) & 0xFFF;
        }
        *P<s16>(record + (u32)(i * 2)) = (s16)(id | (s32)(cos << 12));
    }
    nm::view::SuperstarProfileView(record).byte_9() = 1;
}

// func_800F66B8 (ai_try_plan_89)
// CPU opponent: tries plan 0x59 when on the ropes side with a clear run, the wrestler has the needed
// move, and either the target is in situation 0x13 (skill roll) or has been down long enough. Returns
// 1 if the plan was set.
s32 ama_ai_try_plan_89(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    if (!(nm::view::AiRecordView(rec).place_bits() & 1)) {
        return 0;
    }
    s32 lines_up = native::caa_ai_rope_run_lines_up(0);
    if ((lines_up & 0xFF) == 0) {
        return 0;
    }
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tsit = nm::view::AiRecordView(rec).target_situation();
    if (tsit == 0x13) {
        if (native::core_chance_in_1000(nm::view::AiRecordView(rec).skill_chance()) != 0) {
            u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).a);
            if (nm::view::WrestlerView(mi).move_tally_index() & 0x80000) {
                native::ai_set_plan(0x59);
                return 1;
            }
        }
    }
    s32 cidx = (s32)nm::ai_chance_index();
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 down_time = (s32)nm::view::AiRecordView(rec).target_down_time();
    s32 limit = (s32)*P<s16>(nm::addr::ai_plan_89_down_time_limits + (u32)(cidx * 2));
    if (limit < down_time) {
        u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).a);
        if (nm::view::WrestlerView(mi).move_tally_index() & 0x80000) {
            native::ai_set_plan(0x59);
            return 1;
        }
    }
    return 0;
}

// func_80104BB8 (ai_plan_48_walk_up_to_target)
// CPU plan 0x48: holds the D-pad toward the target and walks up to him, dropping the plan once close
// enough (body-size based for a target in situation 0xF), or if either wrestler's state changes.
void ama_ai_plan_48_walk_up_to_target(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    // Plan step 0: choose the stick/buttons.
    if (pstep == 0) {
        s32 dpad = native::ctrl_ai_dpad_toward_target();
        rec = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(rec).built_buttons() = (u16)dpad;
        nm::view::AiRecordView(rec).plan_step() = nm::view::AiRecordView(rec).plan_step() + 1;
        return;
    }
    if (pstep != 1) {
        return;
    }
    f32 stop_dist;
    if (nm::view::AiRecordView(rec).target_situation() == 0xF) {
        nm::BodyExtent ext{};
        native::gwm_wrestler_body_extent_native(P<void>(nm::ref<u32>(nm::addr::ai_target_now)), ext);
        nm::Vec3f own_pos{};
        nm::state::read_vec3f(nm::addr::ai_own_x, own_pos.x, own_pos.y, own_pos.z);
        f32 rad = native::math_ellipse_radius_toward_native(ext, own_pos);
        stop_dist = (f32)((f64)rad + nm::f64_75());
    } else {
        stop_dist = 120.0f;
    }
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(rec).target_distance() < stop_dist) {
        native::ai_set_plan(0);
        rec = nm::ref<u32>(nm::addr::ai_record_now);
    }
    s32 tstate = nm::view::WrestlerView(nm::ai_target_now()).state();
    if ((s32)nm::view::AiRecordView(rec).target_state_at_plan() != tstate) {
        native::ai_set_plan(0);
    }
    if (nm::view::WrestlerView(nm::ai_wrestler_now()).state() != 1) {
        native::ai_set_plan(0);
    }
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    u16 btns = nm::view::AiRecordView(rec).built_buttons();
    nm::view::AiRecordView(rec).buttons_held() = btns;
}

// func_80105AD0 (ai_plan_59_strike_runner)
// CPU plan 0x59: waits facing a running target and presses the strike button when he comes within the
// level-dependent range; abandons the plan if the target stops running or its own situation changes.
void ama_ai_plan_59_strike_runner(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep != 0) {
        if (pstep == 1 && nm::view::AiRecordView(rec).own_situation() != 8) {
            native::ai_set_plan(0);
        }
        return;
    }
    if (nm::view::AiRecordView(rec).own_situation() != 1) {
        native::ai_set_plan(0);
        return;
    }
    s32 f_self = nm::view::WrestlerView(nm::ai_wrestler_now()).facing();
    s32 f_tgt = nm::view::WrestlerView(nm::ai_target_now()).facing();
    s32 diff = native::math_angle_difference(f_self, f_tgt);
    s32 mag = native::math_iabs(diff);
    if (mag >= 0x401) {
        rec = nm::ref<u32>(nm::addr::ai_record_now);
        u32 lv = static_cast<u32>(nm::view::AiRecordView(rec).level_values());
        f32 thresh = (f32)((f64)nm::view::LevelMetricRecView(lv).f50() + (f64)nm::view::LevelMetricRecView(lv).w54() * nm::f64_10());
        if (nm::view::AiRecordView(rec).estimate_of_68() < thresh) {
            nm::view::AiRecordView(rec).buttons_held() = 0x4000;
            nm::view::AiRecordView(rec).plan_step() = nm::view::AiRecordView(rec).plan_step() + 1;
        }
    }
    rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tsit = nm::view::AiRecordView(rec).target_situation();
    s32 running = ((u32)(tsit - 2) < 2U) ? 1 : 0;
    if (!running) {
        native::ai_set_plan(0);
    }
}

// func_8012F848 (start_animation)
// Starts an animation file on a wrestler: loads the file's details, fills in defaulted
// window/landing/join values from the file length, resets the frame counters and records the start
// kind for his slot. Does nothing new if the file is already playing.
void ama_start_animation(P<void> _a_wrestler, u32 _a_file, s32 _a_kind) {
    u32 man = (u32)_a_wrestler.a;
    u32 file = (u32)_a_file;
    s32 kind = (s32)_a_kind;

    s32 slot = (s32)nm::view::WrestlerView(man).slot();
    *P<u16>(nm::addr::slot_last_anim_file + (u32)(slot * 2)) = static_cast<u16>(nm::view::WrestlerView(man).anim_file());
    s32 slot2 = (s32)nm::view::WrestlerView(man).slot();
    nm::view::WrestlerView(man).anim_file() = (u16)file;
    u32 off2 = (u32)(slot2 * 2);
    s16 loaded = *P<s16>(nm::addr::slot_last_anim_file + off2);
    if ((s32)(s16)file != (s32)loaded) {
        *P<s16>(nm::addr::slot_last_anim_file + off2) = (s16)file;
        native::movex_anim_details((s32)(man + 0x2E8), (s32)nm::view::WrestlerView(man).anim_file());
        u8 b2f0 = nm::view::WrestlerView(man).window_start_frame();
        if (b2f0 == 0) {
            nm::view::WrestlerView(man).window_start_frame() = 1;
            b2f0 = nm::view::WrestlerView(man).window_start_frame();
        }
        if (b2f0 == 0xFF) {
            nm::view::WrestlerView(man).window_start_frame() = nm::view::WrestlerView(man).anim_param();
        }
        u8 b2f1 = nm::view::WrestlerView(man).window_end_frame();
        if (b2f1 == 0) {
            nm::view::WrestlerView(man).window_end_frame() = 1;
            b2f1 = nm::view::WrestlerView(man).window_end_frame();
        }
        if (b2f1 == 0xFF) {
            nm::view::WrestlerView(man).window_end_frame() = nm::view::WrestlerView(man).anim_param();
        }
        if (nm::view::WrestlerView(man).landing_frames() == 0xFF) {
            nm::view::WrestlerView(man).landing_frames() = nm::view::WrestlerView(man).anim_param();
        }
        if (nm::view::WrestlerView(man).join_frame() == 0) {
            nm::view::WrestlerView(man).join_frame() = 1;
        }
        if (nm::view::WrestlerView(man).flag_2fc() == 0) {
            nm::view::WrestlerView(man).flag_2fc() = 1;
        }
        if (nm::view::WrestlerView(man).file_frames_hi8() == 0u) {
            nm::view::WrestlerView(man).file_frames_hi8() = static_cast<u8>(nm::view::WrestlerView(man).anim_param());
        }
        s32 frames = (s32)nm::view::WrestlerView(man).anim_param();
        s32 slot_last = (s32)nm::view::WrestlerView(man).slot();
        nm::view::WrestlerView(man).anim_frame() = 0;
        nm::view::WrestlerView(man).anim_frames_left() = (s16)frames;
        u32 off4 = (u32)(slot_last * 4);
        *P<s32>(nm::addr::slot_animation_start_kind + off4) = kind;
    }
}

// func_80130E98 (step_tournament_match)
// Moves the tournament bracket cursor to the next or previous playable match (step 2 jumps to the
// first unplayed one and loads its entrants). Returns -1 when both entrants are in the first half, 1
// when both are in the second, else 0.
s32 ama_step_tournament_match(s32 _a_step) {
    s32 step = (s32)_a_step;
    if (step == 0) {
        return (s32)(0);
    }
    if (step == 2) {
        nm::bracket_match() = -1;
    }
    s32 cur = nm::bracket_match();
    for (;;) {
        if (step >= 0) {
            s32 next = cur + 1;
            cur = (next <= ((s32)nm::entrant_count() - 2)) ? next : 0;
        } else {
            cur -= 1;
            if (cur < 0) {
                cur = (s32)nm::entrant_count() - 2;
            }
        }
        s32 orig = nm::bracket_match();
        u32 off = (u32)(cur * 8);
        if (cur != orig && (*P<s8>(nm::addr::bracket_match_entrant_a + off) < 0 || *P<s8>(nm::addr::bracket_match_entrant_b + off) < 0)) {
            continue;
        }
        if (step == 2 && cur != orig && *P<s8>(nm::addr::bracket_match_result + off) != 0) {
            continue;
        }
        break;
    }
    nm::bracket_match() = cur;
    u32 off = (u32)(cur * 8);
    if (step == 2) {
        nm::bracket_entrant_a() = (s16)*P<s8>(nm::addr::bracket_match_entrant_a + off);
        nm::bracket_entrant_b() = (s16)*P<s8>(nm::addr::bracket_match_entrant_b + off);
        s32 b3 = static_cast<s32>(native::mn_bracket_entry_byte_3(cur));
        nm::view::MenuRowView(static_cast<u32>(nm::bracket_widgets())).choice() = (s8)b3;
    }
    s32 half_b = nm::bracket_half_b();
    if ((s32)*P<s8>(nm::addr::bracket_match_entrant_a + off) < half_b && (s32)*P<s8>(nm::addr::bracket_match_entrant_b + off) < half_b) {
        return (s32)(-1);
    }
    half_b = nm::bracket_half_b();
    s32 res = 0;
    if ((s32)*P<s8>(nm::addr::bracket_match_entrant_a + off) >= half_b) {
        res = ((s32)*P<s8>(nm::addr::bracket_match_entrant_b + off) >= half_b) ? 1 : 0;
    }
    return (s32)(res);
}

// func_8000D284 (join_part_to_bones)
// Splits a model part's points into the groups that follow the first and second joining bones,
// creating the vertex group records as needed, and chains the draw objects together.
void ama_join_part_to_bones(P<void> _a_bone, P<void> _a_part, s32 _a_first_bone, s32 _a_second_bone) {
    u32 bone = (u32)_a_bone.a;
    u32 part = (u32)_a_part.a;
    s32 first_bone = (s32)_a_first_bone;
    s32 second_bone = (s32)_a_second_bone;

    u32 group_rec = static_cast<u32>(P<void>(nm::view::BoneView(bone).draw_object()).a);
    if (nm::view::ModelPartView(part).group_b() == 0) {
        nm::view::ModelPartView(part).group_b() = nm_arg<s32>(native::eng_new_vertex_group_record((s32)bone));
    }
    if (nm::view::ModelPartView(part).group_a() == 0) {
        nm::view::ModelPartView(part).group_a() = nm_arg<s32>(native::eng_new_vertex_group_record((s32)bone));
    }
    nm::view::PartGroupRecView(group_rec).word_8() = 0;
    s32 sz_b = (s32)nm::view::ModelPartView(part).second_group_size();
    s32 sz_a = (s32)nm::view::ModelPartView(part).first_group_size();
    s32 total_pts = (s32)nm::view::ModelPartView(part).point_count();
    native::misc_set_draw_object_mesh((s32)group_rec, nm::view::ModelPartView(part).points(), (s32)(s16)(total_pts - (sz_b + sz_a)), (s32)(s16)(sz_b + sz_a));

    s32 count_b = 0;
    s32 first_pt = 0;
    u32 obj_b = static_cast<u32>(nm::view::ModelPartView(part).group_b());
    if (nm::view::ModelPartView(part).second_group_size() > 0) {
        nm::view::PartGroupRecView(group_rec).word_8_u() = obj_b;
        nm::view::DrawObjectView(obj_b).word_4() = first_bone;
        count_b = (s32)nm::view::ModelPartView(part).second_group_size();
        first_pt = (s32)nm::view::ModelPartView(part).first_group_size();
        group_rec = obj_b;
    }
    native::misc_set_draw_object_mesh((s32)obj_b, nm::view::ModelPartView(part).points(), count_b, first_pt);
    nm::view::PartGroupRecView(group_rec).word_8() = 0;

    s32 count_a = 0;
    u32 obj_a = static_cast<u32>(nm::view::ModelPartView(part).group_a());
    if (nm::view::ModelPartView(part).first_group_size() > 0) {
        nm::view::PartGroupRecView(group_rec).word_8_u() = obj_a;
        nm::view::DrawObjectView(obj_a).word_4() = second_bone;
        count_a = (s32)nm::view::ModelPartView(part).first_group_size();
        group_rec = obj_a;
    }
    native::misc_set_draw_object_mesh((s32)obj_a, nm::view::ModelPartView(part).points(), count_a, 0);
    nm::view::PartGroupRecView(group_rec).word_8() = 0;
}

// func_8001C484 (free_arena_models)
// Frees the arena's models: ring meshes, the part groups, any extra piece, and (outside area 0x1E) the
// stage set, crowd, announce table and arena lights.
void ama_free_arena_models(void) {
    for (u32 i = 0; i < nm::ring_bone_count(); ++i) {
        native::glc_free_part_meshes((s32)(nm::addr::arena_ring_mesh_slots + i * 0xDC), (s32)(nm::addr::arena_ring_parts + i * 0x34));
    }
    native::chs_free_model_parts((s32)nm::addr::arena_one_part_group, nm::arena_one_part_group_list(), 1);
    nm::arena_one_part_group_list() = 0;
    s32 dl8 = nm::arena_eight_part_group_list();
    native::chs_free_model_parts((s32)nm::addr::arena_eight_part_group, dl8, 8);
    nm::arena_eight_part_group_list() = 0;
    s32 extra = nm::arena_extra_piece_pool();
    if (extra != 0) {
        native::chs_free_model_parts((s32)nm::addr::arena_extra_piece_group, extra, 1);
        nm::arena_extra_piece_pool() = 0;
    }
    if (nm::arena_area() != 0x1E) {
        native::chs_free_model_parts((s32)nm::addr::arena_two_part_group, nm::arena_two_part_group_list(), 2);
        nm::arena_two_part_group_list() = 0;
        if (nm::arena_stage_objects_pool() != 0) {
            for (u32 j = 0; j < 7U; ++j) {
                native::glc_free_part_meshes((s32)(nm::addr::stage_set_bones + j * 0xDC), (s32)(nm::addr::stage_set_parts + j * 0x34));
            }
            native::chs_free_model_parts((s32)nm::addr::arena_stage_set_parts_group, nm::arena_stage_objects_pool(), 1);
            nm::arena_stage_objects_pool() = 0;
        }
        native::crowd_free();
        native::stage_set_free();
        native::hfs_free_announce_table_parts();
        if (nm::venue_mode() != 3) {
            native::cam_free_arena_light_parts();
        }
    }
}

// func_80029244 (relocate_sample_bank)
// Relocates a sample bank once after loading: turns its offsets into pointers, converts each
// instrument's tuning bytes into a float pitch offset, and rebases wave data, loop and codebook
// pointers.
void ama_relocate_sample_bank(P<void> _a_bank, s32 _a_wave_data) {
    u32 bank = (u32)_a_bank.a;
    s32 wave_data = (s32)_a_wave_data;

    s32 flags = nm::view::SampleBankView(bank).flags();
    if (flags < 0) {
        return;
    }
    nm::view::SampleBankView(bank).flags() = flags | (s32)0x80000000;
    native::mem_add_to_nonzero_words((s32)(bank + 0x24), (s32)bank, 3);
    native::mem_add_to_nonzero_words(P<s32>(nm::view::SampleBankView(bank).table_2c()), (s32)bank, nm::view::SampleBankView(bank).instrument_count());

    f64 hundred = nm::f64_100();
    for (s32 i = 0; i < nm::view::SampleBankView(bank).instrument_count(); ++i) {
        u32 off = (u32)(i * 4);
        u32 fine_addr = static_cast<u32>(nm::view::SampleBankView(bank).word_28()) + off;
        s32 fine = (s32)(s8)*P<u8>(fine_addr);
        *P<f32>(fine_addr) = (f32)((f64)(f32)fine / hundred);
        s32 key_off = (s32)(s8)(u8)((s32)*P<u8>(static_cast<u32>(nm::view::SampleBankView(bank).table_24()) + (u32)i) - 0x30);
        *P<f32>(fine_addr) = *P<f32>(fine_addr) + (f32)key_off;

        u32 inst = *P<u32>(static_cast<u32>(nm::view::SampleBankView(bank).table_2c()) + off);
        if (nm::view::ALWaveTableView(inst).flags() == 0) {
            s32 base = nm::view::ALWaveTableView(inst).base();
            if ((u32)(base & (s32)0xFF000000) != 0xFF000000U) {
                nm::view::ALWaveTableView(inst).base() = base + wave_data;
            }
            nm::view::ALWaveTableView(inst).flags() = 1;
            u32 loop_ptr = static_cast<u32>(P<void>(nm::view::ALWaveTableView(inst).loop()).a);
            if (loop_ptr != 0) {
                nm::view::ALWaveTableView(inst).loop() = P<void>(loop_ptr + bank);            }
            if (nm::view::ALWaveTableView(inst).type() == 0) {
                nm::view::ALWaveTableView(inst).book() = P<void>(static_cast<u32>(P<void>(nm::view::ALWaveTableView(inst).book()).a) + bank);            }
        }
    }
    native::rom_os_writeback_dcache_all();
}

// func_800F7DB0 (ai_choose_from_distance)
// CPU opponent: decides what to do when the target is beyond a set distance - taunt, run at him,
// climb, a running attack, pick up after a downed target, or a fallback table - using weight class,
// spirit meter and position checks. Returns 1 if it set a plan.
s32 ama_ai_choose_from_distance(void) {
    f64 est = (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68();
    if (!(nm::f64_200_7() < est)) {
        return (s32)(0);
    }
    auto weight_chance = [&]() -> s32 {
        s8 wc = (s8)nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).weight_class();
        s32 idx = (s32)((s8)(wc / 3));
        return (s32)*P<s16>(nm::addr::weight_class_chances + (u32)(idx * 2));
    };

    if (nm::f64_250_3() < est) {
        s32 taunt_ch = (s32)*P<s16>(nm::addr::ai_from_distance_taunt_chances + (u32)((s32)nm::ai_personality_2() * 2));
        if (native::core_chance_in_1000(taunt_ch) != 0) {
            native::ai_set_plan(0x31);
            return (s32)(1);
        }
    }

    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tsit = nm::view::AiRecordView(rec).target_situation();
    if ((u32)(tsit - 0xF) < 2U || tsit == 0x13) {
        s32 plan = (native::core_chance_in_1000(weight_chance()) != 0) ? 0x28 : 0x30;
        native::ai_set_plan(plan);
        return (s32)(1);
    }
    u32 man = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if (nm::view::WrestlerView(man).meter_flags() & 6) {
        s32 plan = (native::core_chance_in_1000(weight_chance()) != 0) ? 0x28 : 0x30;
        native::ai_set_plan(plan);
        return (s32)(1);
    }
    if (nm::match_minutes() > 0
        && (nm::match_flags() & 0x2000)
        && !(nm::match_rules() & 0x40)
        && (nm::view::AiRecordView(rec).place_bits() & 1)
        && (nm::view::WrestlerView(nm::ai_other_man()).area_bits() & 2)
        && (nm::view::WrestlerView(man).control_flags() & 0x10)) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(tgt).control_flags() & 0x10)
            && (s32)nm::view::AiRecordView(rec).target_corner() == (((static_cast<u16>(nm::view::WrestlerView(tgt).slot()) & 2) == 0) ? 2 : 0)) {
            if (native::core_chance_in_1000(nm::view::AiRecordView(rec).skill_chance()) != 0
                && native::core_chance_in_1000(static_cast<s32>(weight_chance() + 0x1C2)) != 0) {
                if (native::core_chance_in_1000(0x2EE) != 0) {
                    native::gcf_ai_choose_running_attack_plan(1);
                } else {
                    native::ai_set_plan(0x28);
                }
                return (s32)(1);
            }
        }
    }
    if (native::gam_ai_choose_at_down_target_far() != 0) {
        return (s32)(1);
    }
    if (nm::view::WrestlerView(nm::ai_target_now()).meter_flags() & 4) {
        native::ai_set_plan(0x29);
        return (s32)(1);
    }
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::f64_250_4() < (f64)nm::view::AiRecordView(rec2).estimate_of_68() && (nm::view::AiRecordView(rec2).place_bits() & 1)) {
        s32 fifth = (s32)(s16)(weight_chance() / 5);
        if (native::core_chance_in_1000(fifth) != 0) {
            native::ai_set_plan(0x28);
            return (s32)(1);
        }
    }
    native::ai_pick_plan_from_table((s32)nm::addr::ai_from_distance_fallback_plan_table);
    return (s32)(1);
}

// func_801087B8 (give_page_row_objects)
// Gives every row of a menu page a draw object: links row and object, sets bounds, layer depth and
// flags, and chains the row objects in order.
void ama_give_page_row_objects(P<void> _a_record) {
    u32 rec = (u32)_a_record.a;
    s32 row_count = (s32)nm::view::PageEntryView(nm::view::MenuScreenView(rec).page_entry()).count();
    u32 row = static_cast<u32>(P<void>(nm::view::MenuScreenView(rec).rows()).a);
    for (s32 i = 0; i < row_count; ++i) {
        u32 obj = (u32)static_cast<s32>(native::menu_find_free_row_object().a);
        nm::view::DrawObjectView(obj).word_120_u() = row;
        nm::view::MenuRowView(row).draw_object() = obj;
        native::ama_set_row_object_bounds((s32)row, (s32)obj);
        u32 dobj = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
        nm::view::MenuDrawNodeView(dobj).mesh_ptr() = obj + 0xE0;
        nm::view::MenuDrawNodeView(dobj).word_10() = nm::addr::menu_row_bone_display_list;
        native::eng_give_bone_draw_object((s32)dobj, 4);
        dobj = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
        nm::view::MenuDrawNodeView(dobj).draw_flags() = (u8)(nm::view::MenuDrawNodeView(dobj).draw_flags() | 0x80);
        u32 sub = nm::view::MenuDrawNodeView(dobj).sub_object();
        f32 layer_z = (f32)((s32)nm::view::RowStyleView(nm::view::MenuRowView(row).style()).layer() << 10);
        nm::view::DrawObjectView(sub).depth_bias() = layer_z;
        if (nm::view::MenuRowDefView(nm::view::MenuRowView(row).def()).flags() & 0x400) {
            u32 sub2 = *P<u32>(static_cast<u32>(nm::view::MenuRowView(row).draw_object()) + 0x14);
            nm::view::DrawObjectView(sub2).depth_bias() = nm::view::DrawObjectView(sub2).depth_bias() - 3192.0f;
        }
        dobj = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
        nm::view::DrawObjectView(dobj).flags() = static_cast<s32>(rec + 0x58);
        nm::view::MenuDrawNodeView(dobj).word_8() = 0;
        row += 0x88;
        row_count = (s32)nm::view::PageEntryView(nm::view::MenuScreenView(rec).page_entry()).count();
    }
    u32 rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(rec).rows()).a);
    s32 first_obj = nm::view::MenuRowView(rows).draw_object();
    nm::view::MenuScreenView(rec).draw_state() = first_obj;
    nm::view::MenuScreenView(rec).draw_state_134() = first_obj;
    s32 count = (s32)nm::view::PageEntryView(nm::view::MenuScreenView(rec).page_entry()).count();
    for (s32 j = 0; j < count - 1; ++j) {
        u32 prev_obj = static_cast<u32>(nm::view::MenuRowView(nm::view::MenuRowView(rows)[j].addr()).draw_object());
        s32 next_obj = nm::view::MenuRowView(rows + (u32)((j + 1) * 0x88)).draw_object();
        nm::view::DrawObjectView(prev_obj).next_i() = next_obj;
        count = (s32)nm::view::PageEntryView(nm::view::MenuScreenView(rec).page_entry()).count();
    }
}

// func_80109BAC (reset_entrant_belt_flags)
// Resets the entrants' belt flags, then sets them for the match about to start: the title on the line,
// the tag belts, or the belt passed in for one-on-one and multi-man types.
void ama_reset_entrant_belt_flags(void) {
    nm::entrant_belt_flags_3() = 0;
    nm::entrant_belt_flags_2() = 0;
    *P<s32>(nm::addr::sound_bank_ready) = 0;
    nm::entrant_belt_flags() = 0;

    s32 mt = nm::match_type();
    if (mt & 0x100000) {
        return;
    }
    s32 title = nm::title_on_the_line();
    if ((u32)(title - 7) < 3U) {
        s32 flag = ((title + 0x11) & 0x1F) << 8;
        nm::entrant_belt_flags() = flag;
        if (title >= 8) {
            *P<s32>(nm::addr::sound_bank_ready) = flag;
        }
    }
}

// func_8010FBE4 (bracket_advance_line_points)
// Works out the bracket line points for a winner advancing from the current match (with special
// handling for the final of a large bracket). Returns which side advanced.
s32 ama_bracket_advance_line_points(P<void> _a_points, s32 _a_arg3) {
    u32 points = (u32)_a_points.a;
    s32 arg3 = (s32)_a_arg3;

    s16 match_pts[6]{};
    s32 ecount = (s32)nm::entrant_count();
    s32 result;
    if (nm::bracket_match() == ecount - 2 && ecount >= 9) {
        s32 mres = nm::match_result();
        nm::view::BracketLinePointsView(points).y1() = 0x18;
        nm::view::BracketLinePointsView(points).x1() = 0;
        s32 base_byte = (s32)nm::view::CharPairView(nm::addr::entrant_count).c1();
        if (mres == 1) {
            native::gce_bracket_match_points_native(P<void>(nm::addr::tournament_phase), (s32)(s8)(base_byte - 4), match_pts, arg3);
            result = 1;
        } else {
            native::gce_bracket_match_points_native(P<void>(nm::addr::tournament_phase), (s32)(s8)(base_byte - 3), match_pts, arg3);
            result = 0;
        }
        nm::view::BracketLinePointsView(points).x0() = static_cast<u16>(match_pts[4]);
        nm::view::BracketLinePointsView(points).y0() = static_cast<u16>(match_pts[5]);
    } else {
        native::gce_bracket_match_points_native(P<void>(nm::addr::tournament_phase), (s32)nm::bracket_match_low_byte(), match_pts, arg3);
        nm::view::BracketLinePointsView(points).x1() = static_cast<u16>(match_pts[4]);
        nm::view::BracketLinePointsView(points).y1() = static_cast<u16>(match_pts[5]);
        s16 x0 = match_pts[0];
        s16 x1 = match_pts[2];
        if (x0 != x1) {
            if ((x0 < 0 && x0 < x1) || (x0 > 0 && x1 < x0)) {
                match_pts[0] = x1;
            } else {
                match_pts[2] = x0;
            }
        }
        if (nm::match_result() == 1) {
            nm::view::BracketLinePointsView(points).x0() = static_cast<u16>(match_pts[0]);
            nm::view::BracketLinePointsView(points).y0() = static_cast<u16>(match_pts[1]);
            result = 1;
        } else {
            nm::view::BracketLinePointsView(points).x0() = static_cast<u16>(match_pts[2]);
            nm::view::BracketLinePointsView(points).y0() = static_cast<u16>(match_pts[3]);
            result = 0;
        }
    }
    return (s32)(result);
}

// func_801106C4 (step_profile_number_field)
// Steps a profile number field up or down by the pad repeat input within the field's own range, either
// clamping or wrapping; plays the tick sound when it changes.
s32 ama_step_profile_number_field(s32 _a_value, s32 _a_field, s32 _a_clamp) {
    s32 value = (s32)_a_value;
    s32 fld = (s32)_a_field;
    s32 clamp = (s32)_a_clamp;

    s32 lo = 0;
    s32 hi = 0;
    switch (fld) {
    case 0x5104: lo = 0x3C; hi = 0x63; break;
    case 0x5105: lo = 0xC8; hi = 0x19B; break;
    case 0x5106:
    case 0x5107: hi = 0x3F; break;
    case 0x5108: hi = 0x39; break;
    default: break;
    }
    u16 rep = nm::pad_repeat();
    s32 next = (rep & 0x28) ? (value - 1) : (value + ((rep & 0x14) ? 1 : 0));
    if (next > hi) {
        next = clamp ? hi : lo;
    }
    if (next < lo) {
        next = clamp ? lo : hi;
    }
    if (value != next) {
        nm::menu_sound() = 0x404;
    }
    return static_cast<s32>(next);
}

// func_8012B3D8 (wrestler_state_183_strike_from_ladder_top)
// Wrestler state 183 (strike from the top of a ladder): stays attached to the ladder, starts the
// strike animation, applies the strike to a target in reach, then ends with the animation.
void ama_wrestler_state_183_strike_from_ladder_top(P<void> _a_step) {
    u32 step = (u32)_a_step.a;
    if (native::maf_attach_to_ladder((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)) != 0) {
        return;
    }
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase == 0) {
        native::wrs_set_current_move((s32)man, 0x57);
        native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x32C0, 6);
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(cur).phase() + 1;
        nm::view::WrestlerView(cur).phase() = next_phase;
    } else if (phase == 1) {
        s32 target = native::gla_find_strike_target((s32)man, 0, 0x1A);
        if (target != -1) {
            u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(cur).phase() + 1;
            nm::view::WrestlerView(cur).phase() = next_phase;
            native::glb_apply_strike_to_target((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), target, 1);
        }
        native::maf_on_animation_ending((s32)step, 0);
    } else if (phase == 2) {
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_8014291C (spawn_move_effect_object)
// On the attacker's effect frame, spawns the move's effect object (one of two kinds) in front of him,
// aimed at the victim, with speed set from the distance. Returns 1 if spawned.
s32 ama_spawn_move_effect_object(P<void> _a_attacker, P<void> _a_man, s32 _a_skip) {
    u32 attacker = (u32)_a_attacker.a;
    u32 man = (u32)_a_man.a;
    s32 skip = (s32)_a_skip;

    if (skip != 0 || nm::view::WrestlerView(attacker).effect_kind() == 0
        || (s32)nm::view::WrestlerView(attacker).anim_frame() != (s32)nm::view::WrestlerView(attacker).effect_frame()) {
        return (s32)(0);
    }
    s32 obj_idx = native::tfs_find_free_match_object();
    if (obj_idx == -1) {
        return (s32)(0);
    }

    u32 mobj = nm::addr::match_objects + (u32)(obj_idx * 0xB4);
    nm::view::WrestlerView(attacker).ladder() = obj_idx;
    if (nm::view::WrestlerView(attacker).effect_kind() == 1) {
        nm::view::MatchObjectView(mobj).holder() = 0x20;
        nm::view::MatchObjectView(mobj).flags() = 1;
    } else {
        nm::view::MatchObjectView(mobj).holder() = 0x1F;
        nm::view::MatchObjectView(mobj).flags() = 2;
    }
    nm::view::MatchObjectView(mobj).held_by() = -1;
    nm::view::MatchObjectView(mobj).kind() = nm::view::MatchObjectView(mobj).holder();
    const nm::Vec3f origin = native::math_read_vec3(attacker + 0x144u);
    const nm::Vec3f offset{0.0f, 0.0f, 20.0f};
    nm::Vec3f spawn_pos{};
    native::math_rotate_offset_xz_native(&origin, offset, nm::view::WrestlerView(attacker).facing(), spawn_pos);
    nm::view::MatchObjectView(mobj).x() = spawn_pos.x;
    nm::view::MatchObjectView(mobj).z() = spawn_pos.z;
    nm::view::MatchObjectView(mobj).y() = (f32)((f64)(nm::view::WrestlerView(attacker).speed_154() + nm::view::WrestlerView(man).speed_154()) * nm::f64_0p5_36());
    f32 measure_out[9]{};
    native::math_measure_between_points_native(
        native::math_read_vec3(attacker + 0x150u),
        native::math_read_vec3(man + 0x150u),
        measure_out);
    nm::view::MatchObjectView(mobj).angle_5c() = LIFT_TRUNC_W_S(measure_out[7]);
    nm::view::MatchObjectView(mobj).effect_speed_98() = (f32)((f64)measure_out[4] * nm::f64_0p12121212121212122());
    nm::view::MatchObjectView(mobj).effect_speed_9c() = (f32)(-((f64)measure_out[4] * nm::f64_0p01_5()));
    nm::view::MatchObjectView(mobj).effect_speed_a0_step() = 0.0f;    nm::view::MatchObjectView(mobj).effect_speed_a0() = (f32)((f64)(nm::view::WrestlerView(man).speed_154() - nm::view::WrestlerView(attacker).speed_154()) * nm::f64_0p03333333333333333());
    *P<s8>(nm::addr::object_shapes + (u32)(obj_idx * 0x8C)) = 0;
    return (s32)(1);
}

// func_80001340 (start_graphics)
// Starts the graphics system: on the first call reads the init data from ROM, creates the graphics
// thread and queues, sets the video mode for the TV type and allocates the task and scene records;
// always resets the draw list counters.
void ama_start_graphics(void) {
    if (nm::graphics_first_start() == 1) {
        s32 rom_size = 0x57310 - 0x57270;
        nm::graphics_first_start() = 0;
        s32 block = static_cast<s32>(native::mem_heap_alloc(rom_size).a);
        nm::graphics_rom_block() = block;
        native::sls_read_from_rom(0x57270, block, rom_size);
        native::os_create_mesg_queue((s32)nm::addr::graphics_client_queue, (s32)nm::addr::graphics_client_messages, 0x10);
        native::sh_add_scheduler_client((s32)nm::addr::graphics_scheduler_client, (s32)nm::addr::graphics_client_queue);
        native::os_create_thread((s32)nm::addr::graphics_main_thread_obj, 3, (s32)nm::addr::fn_graphics_main_thread, 0, (s32)nm::addr::graphics_scheduler_client, 0x46);
        native::os_create_mesg_queue((s32)nm::addr::graphics_request_queue, (s32)nm::addr::graphics_request_message, 1);
        native::os_create_mesg_queue((s32)nm::addr::graphics_reply_queue, (s32)nm::addr::graphics_reply_message, 1);
        native::os_start_thread((s32)nm::addr::graphics_main_thread_obj);
        s32 tv = nm::tv_type();
        u32 vi_src = (tv == 1) ? nm::addr::graphics_vi_mode_ntsc : ((tv == 2) ? nm::addr::graphics_vi_mode_mpal : nm::addr::graphics_vi_mode_pal);
        native::mem_copy_memory((s32)vi_src, (s32)nm::addr::vi_mode_copy, 0x50);
        native::os_set_int_mask();
        nm::vi_mode_copy_width() = 0x1E0;
        nm::vi_mode_copy_x_scale() = 0x300;
        nm::vi_mode_copy_field1_origin() = 0x3C0;
        nm::vi_mode_copy_field2_origin() = 0x3C0;
        native::os_set_int_mask();
        native::os_vi_set_mode((s32)nm::addr::vi_mode_copy);
        native::os_vi_set_special_features(0x6A);
        native::os_vi_black(1);
        for (u32 i = 0; i < 2U; ++i) {
            u32 rec = (u32)static_cast<s32>(native::mem_heap_alloc(0x2F58).a);
            *P<u32>(nm::addr::graphics_task_record_ptrs + i * 4) = rec;
            nm::view::GfxInitRecView(rec).w2f38() = 2;
            nm::view::GfxInitRecView(rec).w2f30() = (s32)nm::addr::graphics_client_queue;
            nm::view::GfxInitRecView(rec).w2f34() = (s32)(rec + 0x2F38);
        }
        s32 scene_blk = static_cast<s32>(native::mem_heap_alloc(0x977A0).a);
        nm::scene_record_block() = scene_blk;
        native::mem_zero_bytes(scene_blk, 0x977A0);
        native::awa_reset_colour_tints();
    }
    nm::draw_list_counts() = 0;
    nm::draw_list_count() = 0;
    nm::draw_group_count() = 0;
}

// func_800E0C84 (load_menu_text_palette)
// Appends the commands that load a menu text picture's palette (16 or 256 colours) and returns the
// picture's texture pointer, or 0 if there is no picture.
s32 ama_load_menu_text_palette(P<P<void>> _a_display_list, s32 _a_text) {
    u32 dl_ptr = (u32)_a_display_list.a;
    s32 text = (s32)_a_text;

    u32 gfx = *P<u32>(dl_ptr);
    const nm::PictureData d = native::menu_text_picture_data_native(text);
    if (d.picture == 0) {
        return (s32)(0);
    }
    u32 pic = (u32)d.picture;
    u32 tlut_cnt = (nm::view::PictureFileView(pic).bits() == 8) ? 0x073FC000U : 0x0703C000U;
    nm::view::GfxView(gfx)[0].w0() = (s32)0xFD100000;
    nm::view::GfxView(gfx)[0].w1() = (s32)((u32)d.palette - 0x80000000U);
    nm::view::GfxView(gfx)[1].w0() = (s32)0xE8000000;
    nm::view::GfxView(gfx)[1].w1() = 0;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xF5000100;
    nm::view::GfxView(gfx)[2].w1() = 0x07000000;
    nm::view::GfxView(gfx)[3].w0() = (s32)0xE6000000;
    nm::view::GfxView(gfx)[3].w1() = 0;
    nm::view::GfxView(gfx)[4].w0() = (s32)0xF0000000;
    nm::view::GfxView(gfx)[4].w1() = (s32)tlut_cnt;
    nm::view::GfxView(gfx)[5].w0() = (s32)0xE7000000;
    nm::view::GfxView(gfx)[5].w1() = 0;
    *P<u32>(dl_ptr) = gfx + 0x30;
    return d.pixels;
}

// func_800E2CAC (store_options_in_save)
// Packs the game options and the four controllers' button layouts into the save image and writes the
// save.
void ama_store_options_in_save(void) {
    u32 save = nm::ref<u32>(nm::addr::save_image);
    u32 packed = ((u32)nm::option_9468() & 7U)
               | (((u32)nm::option_9469() & 1U) << 3)
               | (((u32)nm::option_946a() & 1U) << 4)
               | (((u32)nm::camera_mode_option() & 1U) << 5)
               | (((u32)nm::sound_mode_option() & 1U) << 6)
               | (((u32)nm::sound_screen_middle_option() & 7U) << 7)
               | (((u32)nm::music_volume_option() & 3U) << 10)
               | (((u32)nm::select_arena() & 0xFU) << 12)
               | (((u32)nm::ref<u8>(nm::addr::option_byte_8) & 3U) << 16);
    nm::view::SaveImageView(save).options_packed_0() = (s8)packed;
    nm::view::SaveImageView(save).options_packed_1() = (s8)(packed >> 8);
    nm::view::SaveImageView(save).options_packed_2() = (s8)(packed >> 16);

    for (s32 i = 0; i < 4; ++i) {
        u32 cur_save = nm::ref<u32>(nm::addr::save_image);
        u32 off = (u32)(i * 9);
        u32 bits = ((u32)*P<u8>(nm::addr::button_layouts + off) & 7U)
                 | (((u32)*P<u8>(nm::addr::button_layout_value_1 + off) & 7U) << 3)
                 | (((u32)*P<u8>(nm::addr::button_layout_value_2 + off) & 7U) << 6)
                 | (((u32)*P<u8>(nm::addr::button_layout_value_3 + off) & 7U) << 9)
                 | (((u32)*P<u8>(nm::addr::button_layout_value_4 + off) & 7U) << 12)
                 | (((u32)*P<u8>(nm::addr::button_layout_value_5 + off) & 7U) << 15)
                 | (((u32)*P<u8>(nm::addr::button_layout_value_6 + off) & 7U) << 18)
                 | (((u32)*P<u8>(nm::addr::button_layout_value_7 + off) & 7U) << 21);
        u32 dst = cur_save + 0x6B5B + (u32)(i * 3);
        nm::view::SaveOptions3View(dst).b0() = (u8)bits;
        nm::view::SaveOptions3View(dst).b1() = (s8)(bits >> 8);
        nm::view::SaveOptions3View(dst).b2() = (s8)(bits >> 16);
    }
    native::gameplay_save_write();
}

// func_800F01E0 (ai_set_up_slot)
// Sets up the CPU record for a slot: difficulty and skill chance (with a small random spread), a
// random punishment countdown, its move lists and the slot's signature move kind.
void ama_ai_set_up_slot(s32 _a_slot) {
    s32 slot = (s32)_a_slot;
    u32 rec = nm::addr::ai_records + (u32)(slot * 0xB0);
    nm::state::zero_ai_record_at(rec);

    s32 diff = (s32)*P<s16>(nm::addr::slot_difficulty + (u32)(slot * 2));
    if (diff == 5) diff = 3;
    else if (diff == 6 || diff >= 5) diff = 4;
    nm::view::AiRecordView(rec).difficulty() = diff;
    nm::view::AiRecordView(rec).skill_chance() = *P<s32>(nm::addr::ai_skill_chances + (u32)(diff * 4));

    s32 rnd = native::math_random_0_to_999();
    s32 hi = ama_mult_hi(rnd, 0x66666667);
    nm::view::AiRecordView(rec).ai_flags() = 0;
    nm::view::AiRecordView(rec).plan() = 0;
    nm::view::AiRecordView(rec).follow_up_plan() = 0;
    s32 skill = nm::view::AiRecordView(rec).skill_chance() + ((rnd - (((hi >> 4) - (rnd >> 31)) * 0x28)) - 0x14);
    if (skill < 0xA) skill = 0xA;
    if (skill >= 0x3DF) skill = 0x3DE;
    nm::view::AiRecordView(rec).skill_chance() = skill;

    s32 rnd2 = native::math_random_0_to_999();
    s32 adj = (rnd2 < 0) ? (rnd2 + 7) : rnd2;
    nm::view::AiRecordView(rec).punishment_countdown() = (s16)(rnd2 - ((adj >> 3) * 8));

    native::ai_build_move_lists(slot);
    u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(slot * 0x358)).match_info()).a);
    u32 off4 = (u32)(slot * 4);
    *P<s32>(nm::addr::ai_slot_move_kind + off4) = 0;
    s32 mk = (s32)*P<s16>(mi + nm::field::Wrestler::prev_state);
    if (mk == 0) {
        mk = (s32)*P<s16>(mi + nm::field::Wrestler::prev_phase);
    }
    if (mk != 0) {
        *P<s32>(nm::addr::ai_slot_move_kind + off4) = mk;
    }
    s32 m236 = (s32)*P<s16>(nm::addr::slot_move_table_entry_236 + (u32)(slot * 0x448));
    if ((s32)*P<s16>(nm::addr::match_move_id_table + (u32)(m236 * 2)) + 0x3322 == 0x3E3D) {
        *P<s32>(nm::addr::ai_slot_move_kind + off4) = 0xEC;
    }
    native::ai_check_move_kind_in_moveset(slot);
    native::maf_ai_choice_bits_from_move_kind(slot);
}

// func_8010B298 (run_after_match_screen)
// Runs the after-match screen for the current save state: the winner names, the save-result messages
// with their timing, or the plain timed message. Returns non-zero when the screen is done.
s32 ama_run_after_match_screen(void) {
    s32 kind = nm::save_state();
    if (kind == 0) {
        if (nm::front_end_timer() == 0x78) {
            native::aud_play_menu_sound(0x7D);
        }
        native::tfs_show_winner_names(nm::after_match_flags(), 0);
        return (s32)(native::hooks_page_wait(0));
    }
    if (kind == 3) {
        s32 t = nm::front_end_timer();
        if (t < 0x21C) {
            if (t >= 0x6A) {
                s32 tid = native::mn_entry_in_table_80069798((s32)nm::after_match_table_entry_index());
                native::hooks_sprite_request(tid, 0xF0, 0x96, 0x8030, 0x800);
            }
            if (nm::front_end_timer() >= 0x7A) {
                native::hooks_sprite_request((s32)nm::addr::after_match_saved_names, 0xF0, 0x46, 0x8030, 0x1C02);
            }
            if (nm::front_end_timer() >= 0x8A) {
                native::hooks_sprite_request((s32)nm::addr::after_match_saved_name_2, 0xF0, 0x6E, 0x8030, 0x1C02);
            }
        }
        native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x10);
        return (s32)((nm::front_end_timer() >= 0x226) ? 1 : 0);
    }
    if (kind == 4) {
        s32 t = nm::front_end_timer();
        if (t < 0x200) {
            if (t < 0xF1 && t >= 0x10) {
                native::hooks_sprite_request(0xF5E3, 0xF0, 0x50, 0x8030, 0x800);
            }
            return (s32)(0);
        }
        return (s32)(1);
    }
    return (s32)(1);
}

// func_80110698 (cached_picture_file)
// Returns the cache slot holding a picture file (small or large cache), loading it over the least
// recently used slot if needed.
s32 ama_cached_picture_file(s32 _a_file, s32 _a_large) {
    s32 file = (s32)_a_file;
    s32 large = (s32)_a_large;

    static s32 s_wide_small[6] = { -1, -1, -1, -1, -1, -1 };
    static s32 s_wide_large[3] = { -1, -1, -1 };
    s32* wide_ids = large ? s_wide_large : s_wide_small;

    u32 files = large ? nm::addr::picture_cache_large_files : nm::addr::picture_cache_small_files;
    u32 order = large ? nm::addr::picture_cache_large_use_order : nm::addr::picture_cache_small_use_order;
    s32 count = large ? 3 : 6;
    u32 slots_base = large ? nm::addr::picture_cache_large_slots : nm::addr::picture_cache_small_slots;
    u32 stride = large ? 0x1830U : 0x830U;

    const bool is_wide = (file >= 0x10000 && file < 0x40000000);
    for (s32 slot = 0; slot < count; ++slot) {
        const s16 stored = *P<s16>(files + (u32)(slot * 2));
        if (is_wide) {
            if (stored == static_cast<s16>(-2) && wide_ids[slot] == file) {
                native::brc_touch_picture_cache_slot(slot, large);
                return (s32)((s32)(slots_base + (u32)slot * stride));
            }
        } else if ((s32)stored == file) {
            native::brc_touch_picture_cache_slot(slot, large);
            return (s32)((s32)(slots_base + (u32)slot * stride));
        }
    }
    s32 evict = (s32)*P<s16>(order + (u32)(count * 2) - 2);
    u32 dst = slots_base + (u32)evict * stride;
    native::files_read_native(is_wide ? file : (file & 0xFFFF), (s32)dst);
    evict = (s32)*P<s16>(order + (u32)(count * 2) - 2);
    if (is_wide) {
        *P<s16>(files + (u32)(evict * 2)) = static_cast<s16>(-2);
        wide_ids[evict] = file;
    } else {
        *P<s16>(files + (u32)(evict * 2)) = (s16)file;
        wide_ids[evict] = -1;
    }
    native::brc_touch_picture_cache_slot(evict, large);
    return (s32)((s32)dst);
}

// func_80133B34 (rules_page_kind)
// Rules page layout for the current match type, as (first << 8) | second layout codes.
s32 ama_rules_page_kind(void) {
    s32 mt = nm::match_type();
    s32 first_v, second_v;
    if (mt & 0x80) {
        second_v = 8;
        first_v = (mt & 1) ? 6 : ((mt & 8) ? 8 : 7);
    } else if (mt & 0x100) {
        if (mt & 1) {
            first_v = 0xA; second_v = 9;
        } else if (mt & 2) {
            first_v = 0xB; second_v = 9;
        } else {
            second_v = 8;
            first_v = (mt & 8) ? 0xD : 0xC;
        }
    } else if (mt & 0x220) {
        first_v = 5; second_v = 8;
    } else if (mt & 0x40) {
        first_v = 9; second_v = 2;
    } else if (mt & 1) {
        first_v = 0; second_v = 9;
    } else if (mt & 2) {
        first_v = 1; second_v = 9;
    } else if (mt & 8) {
        first_v = 3; second_v = 8;
    } else if (mt & 4) {
        first_v = 2; second_v = 8;
    } else {
        first_v = 4; second_v = 2;
    }
    return (s32)(((first_v << 8) | second_v));
}

// func_80143060 (try_c_left_at_object_wall)
// C-left pressed against an interactive wall while pushing into it: changes to the wall-use state (a
// different one when carrying a weapon). Returns 1 if handled.
s32 ama_try_c_left_at_object_wall(P<void> _a_step) {
    u32 step = (u32)_a_step.a;
    if (!(nm::view::StepContextView(step).controls_pressed() & 2)) {
        return 0;
    }
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 wall = static_cast<u32>(P<void>(nm::view::WrestlerView(man).nearest_wall()).a);
    if (!(nm::view::WallRecordView(wall).flags() & 0x40)) {
        return 0;
    }
    u16 dpad_into = (u16)(nm::view::WallRecordView(wall).kind() & (nm::view::StepContextView(step).controls_held() & 0xF00));
    if (dpad_into == 0) {
        return 0;
    }
    s32 state = 0x91;
    if (nm::view::WrestlerView(man).held_flags() & 1) {
        s32 wkind = native::pmc_held_weapon_kind(P<void>(man));
        state = 0x8E;
        if (wkind == 3) {
            u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u32 wall2 = static_cast<u32>(P<void>(nm::view::WrestlerView(cur).nearest_wall()).a);
            if (!(nm::view::WallRecordView(wall2).kind() & 0x10)) {
                state = 0x8D;
            }
        }
        man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    }
    native::wh_change_state((s32)man, state);
    return 1;
}

// func_80019890 (find_key_colours_in_parts)
// Reads the palette file of each listed part that is flagged as carrying key colours and collects the
// key colours found; copies `count` of them to `out` and returns whether any were found.
s32 ama_find_key_colours_in_parts(P<s16> _a_files, P<s8> _a_parts, P<u16> _a_out, u32 _a_count) {
    u32 files = (u32)_a_files.a;
    u32 parts = (u32)_a_parts.a;
    u32 out = (u32)_a_out.a;
    u32 count = _a_count;

    u16 best[2]{0, 0};
    u16 pairs[2]{0, 0};
    s32 found = 0;
    u32 files_at = files;
    u32 parts_at = parts;
    while (*P<s8>(parts_at) != 0) {
        s16 fid = *P<s16>(files_at);
        s8 pid = *P<s8>(parts_at);
        if (fid != 0 && *P<s8>(nm::addr::key_colour_part_flags + (u32)(s32)pid) != 0) {
            const nm::FileInfo info = native::files_info_native(static_cast<u32>((s32)(u16)fid));
            s32 blk = static_cast<s32>(native::mem_heap_alloc(info.size).a);
            native::files_read_native((s32)*P<u16>(files_at), blk);
            found |= native::gea_find_key_colours_in_palette_native(blk, 0, pairs, best);
            native::mem_heap_free(blk);
        }
        parts_at += 1;
        files_at += 4;
    }
    for (u32 j = 0; j < count; ++j) {
        *P<u16>(out + j * 2) = pairs[j];
    }
    return (s32)((found & 0xFF));
}

// func_800DC8B8 (draw_text_zoomed)
// Draws a text picture centred at (x, y) scaled by zoom/255 (flag 0x20 draws at full size, 0x10
// doubles it), capped to the screen width.
void ama_draw_text_zoomed_dl(u32& dl, s32 text, s32 x, s32 y, s32 zoom, s32 style, s32 flags) {
    u32 gfx = dl;
    u32 pic = (u32)native::tfs_menu_text_picture(text, style);
    if (pic == 0) {
        return;
    }
    u32 g = gfx;
    nm::view::GfxView(g)[0].w0() = (s32)0xDE000000;
    nm::view::GfxView(g)[0].w1() = 0xF3780;
    nm::view::GfxView(g)[1].w0() = (s32)0xDE000000;
    nm::view::GfxView(g)[1].w1() = 0xF3748;
    gfx = g + 16u;

    native::awa_load_shared_palette_dl(gfx);
    s32 w = (style & 0x8000) ? (((s32)nm::view::TextTextureView(pic).width() * 0x1E0) / 320) : (s32)nm::view::TextTextureView(pic).width();
    s32 h = (s32)nm::view::TextTextureView(pic).height();
    if (flags & 0x10) {
        w *= 2;
        h *= 2;
    }
    if (w >= 0x196) {
        h = LIFT_DIV(h * 0x195, w);
        w = 0x195;
    }
    s32 drawn_w = (flags & 0x20) ? w : ((w * zoom) / 255);
    s32 drawn_h = (flags & 0x20) ? h : ((h * zoom) / 255);
    native::rom_draw_image_in_tiles_scaled_dl(gfx, static_cast<s32>(P<void>(nm::view::TextTextureView(pic).picture()).a), 0, static_cast<s32>(x - ((drawn_w + (s32)((u32)drawn_w >> 31)) >> 1)), y - (drawn_h / 2), (s32)nm::view::TextTextureView(pic).width(), (s32)nm::view::TextTextureView(pic).height(), drawn_w, drawn_h, (s32)nm::view::TextTextureView(pic).pitch());
    u32 g2 = gfx;
    nm::view::GfxView(g2).w0() = (s32)0xDE000000;
    nm::view::GfxView(g2).w1() = 0xF37B0;
    dl = g2 + 8u;
}

void ama_draw_text_zoomed(P<P<void>> _a_display_list, s32 _a_text, s32 _a_x, s32 _a_y, s32 _a_zoom, s32 _a_style, s32 _a_flags) {
    u32 dl_orig = *P<u32>(_a_display_list.a);
    u32 dl = dl_orig;
    ama_draw_text_zoomed_dl(dl, _a_text, _a_x, _a_y, _a_zoom, _a_style, _a_flags);
    if (dl != dl_orig) {
        *P<u32>(_a_display_list.a) = dl;
    }
}

// func_800E3F64 (unpack_preset)
// Unpacks a saved match preset from its bit-packed form: mode, four wrestler/costume pairs (ordinals
// converted to ids), arena, rules, kind and a final field that is a wrestler in some modes.
void ama_unpack_preset(s32 _a_packed, P<void> _a_preset) {
    s32 packed = (s32)_a_packed;
    u32 preset = (u32)_a_preset.a;

    s32 bit_pos = 0;

    nm::view::PresetRecordView(preset).mode() = (u8)native::gta_unpack_bits_native((s32)nm::preset_field_widths(), packed, bit_pos);
    for (s32 i = 0; i < 4; ++i) {
        u32 w1 = (u32)*P<u8>(nm::addr::preset_unpack_width_a + (u32)(i * 2));
        s32 ord = native::gta_unpack_bits_native((s32)w1, packed, bit_pos);
        s32 ss = native::roster_ord_to_id(ord);
        nm::view::PresetRecordView(preset).superstar(static_cast<u32>(i)) = (s16)ss;
        u32 w2 = (u32)*P<u8>(nm::addr::preset_unpack_width_b + (u32)(i * 2));
        nm::view::PresetRecordView(preset).costume_s(static_cast<u32>(i)) = (s8)nm_arg<s32>(native::gta_unpack_bits_native((s32)w2, packed, bit_pos));
    }
    nm::view::PresetRecordView(preset).arena() = (s8)native::gta_unpack_bits_native((s32)nm::preset_bit_width_9(), packed, bit_pos);
    nm::view::PresetRecordView(preset).rules() = (s8)native::gta_unpack_bits_native((s32)nm::preset_bit_width_10(), packed, bit_pos);
    nm::view::PresetRecordView(preset).kind() = (u8)native::gta_unpack_bits_native((s32)nm::preset_bit_width_11(), packed, bit_pos);
    s32 last = native::gta_unpack_bits_native((s32)nm::preset_bit_width_12(), packed, bit_pos);
    if (nm::view::PresetRecordView(preset).mode() != 2 || nm::view::PresetRecordView(preset).kind() == 5) {
        nm::view::PresetRecordView(preset).flags() = (s16)last;
        return;
    }
    nm::view::PresetRecordView(preset).flags() = (s16)nm_arg<s32>(native::roster_ord_to_id(last));
}

// func_8012E2F4 (init_team_size_rows)
// Sets up the four team-size rows either laid out for editing (labels, stacked positions, cursor on
// the confirm row) or collapsed back to their default places. Returns the page id 8.
s32 ama_init_team_size_rows(s32 _a_lay_out) {
    s32 lay_out = (s32)_a_lay_out;
    u32 row = static_cast<u32>(nm::team_size_rows());
    s32 y_acc = 0;
    s32 team_acc = 0;
    for (s32 i = 0; i < 4; ++i) {
        u8 val = *P<u8>(nm::addr::pak_note_state_table + (u32)i);
        nm::view::MenuRowView(row).choice() = val;
        if (lay_out != 0) {
            nm::view::MenuRowView(row).label() = (s16)(i + 0x6A01);
            nm::view::MenuRowView(row).y() = (f32)(y_acc - 0x2A);
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 8);
            y_acc += 6 + (((s32)*P<u8>(nm::addr::pak_note_state_table + (u32)i) + 4) / 5) * 0xC;
        } else {
            u32 def = static_cast<u32>(P<void>(nm::view::MenuRowView(row).def()).a);
            nm::view::MenuRowView(row).label() = (s16)(0x6A81 + i);
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF7);
            nm::view::MenuRowView(row).y() = (f32)nm::view::MenuRowDefView(def).y();
        }
        s32 kd = team_acc + (((s32)static_cast<u16>(nm::mode_number()) - 3) << 8);
        team_acc += (s32)nm::view::MenuRowView(row).choice();
        nm::view::MenuRowView(row).kind_data() = (s16)kd;
        row += 0x88;
    }
    u32 screen_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::team_size_screen).rows()).a);
    u32 row5 = screen_rows + 5 * 0x88;
    nm::view::MenuRowView(row5).flags() = (u16)(nm::view::MenuRowView(row5).flags() & 0xFFFB);
    if (lay_out != 0) {
        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 1);
        u32 next_row = row + 0x88;
        nm::view::MenuRowView(next_row).x() = (f32)(-(s32)*P<s16>(nm::view::MenuRowView(next_row).def_u() + 0));
        nm::view::MenuScreenView(nm::addr::team_size_screen).moving() = 1;
        nm::team_size_screen_cursor() = 5;
        u32 ov = static_cast<u32>(nm::frame_overlay_rows());
        nm::view::MenuRowView(nm::view::MenuRowView(ov)[9].addr()).kind_data() = 1;
        nm::view::MenuRowView(nm::view::MenuRowView(static_cast<u32>(nm::frame_overlay_rows()))[9].addr()).label() = (s16)0x82FF;
    } else {
        nm::view::MenuRowView(row).label() = 0x6A80;
        nm::view::MenuRowView(row).choice() = 0;
        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0);
        nm::view::MenuRowView(row).kind_data() = (s16)(((s32)static_cast<u16>(nm::mode_number()) - 4) << 8);
        u32 next_row = row + 0x88;
        nm::view::MenuRowView(next_row).x() = (f32)*P<s16>(nm::view::MenuRowView(next_row).def_u() + 0);
        nm::view::MenuScreenView(nm::addr::team_size_screen).moving() = 0;
        nm::team_size_screen_cursor() = 0;
    }
    return (s32)(8);
}

// func_8012E4D0 (team_size_page_run)
// Runs the team-size page for one frame: each player's left/right input moves a wrestler between their
// team and the spare pool, and the confirm row is enabled only when none are left over. Returns 8 when
// something changed, else -1.
s32 ama_team_size_page_run(void) {
    u32 rows = static_cast<u32>(nm::team_size_rows());
    s32 result = -1;
    s32 rem = (s32)nm::view::MenuRowView(rows)[4].choice();
    for (s32 i = 0; i < 4; ++i) {
        s32 ctrl = native::ctrl_pick_controller(i);
        u32 pad = 0;
        if (ctrl != 0 && !(ctrl == 1 && nm::view::MenuScreenView(nm::addr::team_size_screen).cursor() != 0)) {
            pad = (u32)*P<u16>(nm::addr::button_row_label_set + (u32)(ctrl * 2));
        }
        if (i == (s32)nm::view::MenuScreenView(nm::addr::team_size_screen).cursor()) {
            pad |= (u32)nm::pad_repeat();
        }
        u32 ch_addr = rows + (u32)(i * 0x88) + 0x4C;
        s32 cur = (s32)*P<s8>(ch_addr);
        s32 val = cur;
        if (((pad >> 9) & 1) && val >= 2) {
            val -= 1;
            rem += 1;
        } else if (((pad >> 8) & 1) && rem != 0) {
            val += 1;
            rem -= 1;
        } else if (((nm::pad_repeat() >> 12) & 1) && rem == 0) {
            nm::team_size_screen_cursor() = 5;
            nm::menu_sound() = 0x402;
        }
        if (val != cur) {
            result = 8;
            *P<s8>(ch_addr) = (s8)val;
            nm::menu_sound() = 0x404;
        }
    }
    u32 srows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::team_size_screen).rows()).a);
    if ((s32)nm::view::MenuRowView(srows)[4].choice() != rem) {
        nm::view::MenuRowView(srows)[4].choice() = (s8)rem;
        u32 r5 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::team_size_screen).rows()).a) + 5 * 0x88;
        u16 f = nm::view::MenuRowView(r5).flags();
        nm::view::MenuRowView(r5).flags() = (rem == 0) ? (u16)(f & 0xFFFB) : (u16)(f | 4);
    }
    return (s32)(result);
}

// func_8013655C (clear_removed_ally_refs)
// For every edit wrestler's moveset, clears any of the four ally entries that name one of the removed
// wrestler ids, then repacks the moveset.
void ama_clear_removed_ally_refs(P<s32> _a_ids, s32 _a_count) {
    u32 ids = (u32)_a_ids.a;
    s32 count = (s32)_a_count;

    s32 blk1 = static_cast<s32>(native::mem_heap_alloc(0x6D8).a);
    s32 blk2 = static_cast<s32>(native::mem_heap_alloc(0x6E).a);
    for (s32 i = 0; i < 0x24; ++i) {
        s32 id = (i >= 0x12) ? (i + 0xAEF) : (i + 0xA01);
        s32 mset = native::wh_superstar_moveset(id);
        if (mset != 0) {
            native::hooks_roster_unpack(mset, blk1, mset + 0xB8, blk2);
            for (s32 j = 0; j < count; ++j) {
                s32 rem_id = *P<s32>(ids + (u32)(j * 4));
                if (rem_id < 0xB01) {
                    if ((s32)nm::view::AbilitiesRecordView(blk2).ally_id_0() == rem_id) {
                        nm::view::AbilitiesRecordView(blk2).ally_id_0() = 0;
                        nm::view::AbilitiesRecordView(blk2).ally_role_0() = 0;
                    }
                    if ((s32)nm::view::AbilitiesRecordView(blk2).ally_id_1() == *P<s32>(ids + (u32)(j * 4))) {
                        nm::view::AbilitiesRecordView(blk2).ally_id_1() = 0;
                        nm::view::AbilitiesRecordView(blk2).ally_role_1() = 0;
                    }
                    if ((s32)nm::view::AbilitiesRecordView(blk2).ally_id_2() == *P<s32>(ids + (u32)(j * 4))) {
                        nm::view::AbilitiesRecordView(blk2).ally_id_2() = 0;
                        nm::view::AbilitiesRecordView(blk2).ally_role_2() = 0;
                    }
                    if ((s32)nm::view::AbilitiesRecordView(blk2).ally_id_3() == *P<s32>(ids + (u32)(j * 4))) {
                        nm::view::AbilitiesRecordView(blk2).ally_id_3() = 0;
                        nm::view::AbilitiesRecordView(blk2).ally_role_3() = 0;
                    }
                }
            }
            native::wh_pack_moveset(blk1, mset, blk2, mset + 0xB8);
        }
    }
    if (blk1 != 0) native::mem_heap_free(blk1);
    if (blk2 != 0) native::mem_heap_free(blk2);
}

// func_8002BE3C (n_al_pvoice_new)
// Initialises a physical audio voice: allocates its decoder, loop, resampler and envelope-mixer state
// blocks, sets up its DMA callback and resets pitch and volume fields.
void ama_n_al_pvoice_new(P<void> _a_voice, s32 _a_dma_new, s32 _a_heap) {
    u32 voice = (u32)_a_voice.a;
    u32 dma_new = (u32)_a_dma_new;
    s32 heap = (s32)_a_heap;

    nm::view::NPVoiceView(voice).state() = P<void>(native::mem_al_heap_alloc(P<void>((u32)heap), 1, 0x20));
    nm::view::NPVoiceView(voice).loop_state() = P<void>(native::mem_al_heap_alloc(P<void>((u32)heap), 1, 0x20));
    nm::view::NPVoiceView(voice).dma() = native::dispatch_al_dma_new_native(dma_new, static_cast<s32>(voice + 0x2C));
    nm::view::NPVoiceView(voice).last_sample() = 0;
    nm::view::NPVoiceView(voice).first() = 1;
    nm::view::NPVoiceView(voice).mem_in() = 0;
    nm::view::NPVoiceView(voice).rs_state() = P<void>(native::mem_al_heap_alloc(P<void>((u32)heap), 1, 0x20));    nm::view::NPVoiceView(voice).rs_delta() = 0.0f;    nm::view::NPVoiceView(voice).rs_first() = 1;
    nm::view::NPVoiceView(voice).unity_pitch() = 0;
    nm::view::NPVoiceView(voice).ratio() = 1.0f;
    nm::view::NPVoiceView(voice).em_state() = P<void>(native::mem_al_heap_alloc(P<void>((u32)heap), 1, 0x50));    nm::view::NPVoiceView(voice).em_first() = 1;
    nm::view::NPVoiceView(voice).motion() = 0;
    nm::view::NPVoiceView(voice).volume() = 1;
    nm::view::NPVoiceView(voice).ltgt() = 1;
    nm::view::NPVoiceView(voice).rtgt() = 1;
    nm::view::NPVoiceView(voice).cvol_l() = 1;
    nm::view::NPVoiceView(voice).cvol_r() = 1;
    nm::view::NPVoiceView(voice).dry_amount() = 0;
    nm::view::NPVoiceView(voice).wet_amount() = 0;
    nm::view::NPVoiceView(voice).lratm() = 1;
    nm::view::NPVoiceView(voice).lratl() = 0;
    nm::view::NPVoiceView(voice).em_delta() = 0;
    nm::view::NPVoiceView(voice).segment_end() = 0;
    nm::view::NPVoiceView(voice).pan() = 0;
    nm::view::NPVoiceView(voice).ctrl_list() = P<void>(0);    nm::view::NPVoiceView(voice).ctrl_tail() = P<void>(0);}

static s32 ama_pfs_find_file_host(u32 pfs, s32 company_code, s32 game_code, u32 game_name, u32 ext_name, s32& out_file_no) {
    if (!(nm::view::OSPfsView(pfs).status() & 1)) {
        return 5;
    }
    u8 dir[0x20];
    s32 err = native::sls_pfs_check_id((s32)pfs);
    if (err != 0) {
        return err;
    }

    s32 dir_size = nm::view::OSPfsView(pfs).dir_size();
    for (s32 i = 0; i < dir_size; ++i) {
        s32 st = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (nm::view::OSPfsView(pfs).dir_table() + i) & 0xFFFF, dir);
        if (st != 0) {
            return st;
        }
        s32 pfs_st = native::rom_pfs_get_status(static_cast<u32>(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a)), nm::view::OSPfsView(pfs).channel());
        if (pfs_st != 0) {
            return pfs_st;
        }
        const u16 company = static_cast<u16>((static_cast<u16>(dir[4]) << 8) | dir[5]);
        const s32 gcode = static_cast<s32>((static_cast<u32>(dir[0]) << 24) | (static_cast<u32>(dir[1]) << 16) | (static_cast<u32>(dir[2]) << 8) | static_cast<u32>(dir[3]));
        if (company == (u16)(company_code & 0xFFFF) && gcode == game_code) {
            s32 mismatch = 0;
            if (game_name != 0u) {
                for (s32 j = 0; j < 0x10; ++j) {
                    if (dir[0x10u + (u32)j] != *P<u8>(game_name + (u32)j)) {
                        mismatch = 1;
                        break;
                    }
                }
            }
            if (ext_name != 0u && mismatch == 0) {
                for (s32 k = 0; k < 4; ++k) {
                    if (dir[0xCu + (u32)k] != *P<u8>(ext_name + (u32)k)) {
                        mismatch = 1;
                        break;
                    }
                }
            }
            if (mismatch == 0) {
                out_file_no = i;
                return 0;
            }
        }
        dir_size = nm::view::OSPfsView(pfs).dir_size();
    }
    out_file_no = -1;
    return 5;
}

static s32 ama_pfs_release_pages_host(u32 pfs, u8 inode[0x100], s32 start_page, s32 bank, u16& out_last_page) {
    u32 page_word = ((u32)bank << 8) | ((u32)start_page & 0xFFu);
    u16 next_word = 0u;
    for (;;) {
        const u32 off = (page_word & 0xFFu) * 2u;
        next_word = static_cast<u16>((static_cast<u32>(inode[off]) << 8) | static_cast<u32>(inode[off + 1u]));
        inode[off] = 0u;
        inode[off + 1u] = 3u;
        if ((s32)next_word >= nm::view::OSPfsView(pfs).inode_start_page() && ((u32)next_word >> 8) == ((u32)bank & 0xFFu)) {
            page_word = next_word;
            continue;
        }
        break;
    }
    out_last_page = next_word;
    return 0;
}

// func_8003A050 (pfs_delete_file)
// Controller pak: deletes a file - finds its directory entry, releases its chain of pages bank by
// bank, then clears the directory entry. Returns a pak error code (0 on success).
s32 ama_pfs_delete_file(s32 _a_pfs, s32 _a_company, s32 _a_game_code, s32 _a_note_name, s32 _a_extension) {
    u32 pfs = (u32)_a_pfs;
    s32 company = (s32)_a_company & 0xFFFF;
    s32 game_code = (s32)_a_game_code;
    s32 note_name = (s32)_a_note_name;
    s32 extension = (s32)_a_extension;

    if (company == 0 || game_code == 0) {
        return (s32)(5);
    }
    u8 inode[0x100]{};
    u8 dir[0x20]{};
    s32 file_no = 0;
    u16 next_page = 0u;

    s32 err = ama_pfs_find_file_host(pfs, company, game_code, (u32)note_name, (u32)extension, file_no);
    if (err == 0 && (nm::view::OSPfsView(pfs).activebank() == 0 || (err = native::qcs_pfs_select_bank((s32)pfs, 0)) == 0)) {
        err = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (nm::view::OSPfsView(pfs).dir_table() + file_no) & 0xFFFF, dir);
        if (err == 0) {
            u32 bank = (u32)dir[6];
            u32 page = (u32)dir[7];
            if (bank >= (u32)nm::view::OSPfsView(pfs).banks()) {
                return (s32)(3);
            }
            for (;;) {
                err = native::maf_pfs_rw_inode_host(P<void>(pfs), inode, 0, bank);
                if (err != 0) break;
                err = ama_pfs_release_pages_host(pfs, inode, (s32)page, (s32)bank, next_page);
                if (err != 0) break;
                err = native::maf_pfs_rw_inode_host(P<void>(pfs), inode, 1, bank);
                if (err != 0) break;
                u16 nxt = next_page;
                if (nxt == 1u) {
                    if (bank < (u32)nm::view::OSPfsView(pfs).banks()) {
                        for (u32 i = 0; i < 0x20u; ++i) dir[i] = 0u;
                        err = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (nm::view::OSPfsView(pfs).dir_table() + file_no) & 0xFFFF, dir, 0);
                        return (s32)(err);
                    }
                    return (s32)(3);
                }
                bank = (u32)(u8)(nxt >> 8);
                page = (u32)(u8)(nxt & 0xFFu);
                if (bank >= (u32)nm::view::OSPfsView(pfs).banks()) {
                    return (s32)(3);
                }
            }
        }
    }
    return (s32)(err);
}

// func_8003AA10 (pfs_is_plug)
// Controller pak: queries which controller channels have a pak plugged in (up to three attempts) and
// writes the channel bit mask to `pattern`.
s32 ama_pfs_is_plug(s32 _a_queue, P<s8> _a_pattern) {
    s32 queue = (s32)_a_queue;
    u32 pattern = (u32)_a_pattern.a;

    u8 data_b2[8]{};
    u8 data_b3[8]{};
    s32 mask = 0;
    s32 tries = 3;
    s32 result = 0;
    s32 ch_count = 0;
    native::core_si_get_access();
    do {
        native::pmc_pfs_request_data(0);
        native::os_si_raw_start_dma(1, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);
        result = native::os_si_raw_start_dma(0, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);

        ch_count = (s32)nm::controller_channels();
        u32 src = nm::addr::pak_pif_buffer;
        for (s32 k = 0; k < ch_count; ++k, src += 8u) {
            const u32 b2 = nm::view::PifContReplyView(src).b2();
            const u32 err = (b2 & 0xC0u) >> 4;
            data_b3[k] = (u8)err;
            if (err == 0u) {
                data_b2[k] = (u8)nm::view::PifContReplyView(src).b6();
            }
        }

        s32 i = 0;
        while (i < ch_count) {
            if (data_b2[i] & 4u) {
                i += 1;
            } else {
                tries -= 1;
                break;
            }
        }
        ch_count = (s32)nm::controller_channels();
        if (i == ch_count) {
            tries = 0;
        }
    } while (tries > 0);

    for (s32 j = 0; j < ch_count; ++j) {
        if (data_b3[j] == 0u && (data_b2[j] & 1u)) {
            mask |= (1 << (j & 31));
        }
    }
    native::sh_si_release_access();
    *P<s8>(pattern) = (s8)mask;
    return (s32)(result);
}

// func_800EB5E0 (set_wrestler_state)
// Changes a wrestler's state: remembers the previous state and phase (unless leaving state 0x30),
// zeroes the per-state counters and clears the flags that must not carry over.
void ama_set_wrestler_state(P<void> _a_wrestler, s32 _a_state) {
    u32 man = (u32)_a_wrestler.a;
    s32 state = (s32)_a_state;

    s32 old_state = nm::view::WrestlerView(man).state();
    if (old_state != 0x30) {
        nm::view::WrestlerView(man).prev_state() = old_state;
        nm::view::WrestlerView(man).prev_phase() = nm::view::WrestlerView(man).phase();
    }
    nm::view::WrestlerView(man).state() = state;
    nm::view::WrestlerView(man).phase() = 0;
    nm::view::WrestlerView(man).state_counter() = 0;
    nm::view::WrestlerView(man).break_flags() = 0;
    nm::view::WrestlerView(man).state_steps() = 0;
    nm::view::WrestlerView(man).state_byte_f5() = 0;
    nm::view::WrestlerView(man).state_bits_f6() = 0;
    nm::view::WrestlerView(man).zone_override() = 0;
    nm::view::WrestlerView(man).flags_88() = (u16)((nm::view::WrestlerView(man).flags_88() & 0xFFFE) | 0x10);
    nm::view::WrestlerView(man).flags_8c() = (u16)(nm::view::WrestlerView(man).flags_8c() & 0xFFEF);
    nm::view::WrestlerView(man).flags_8e() = (u16)(nm::view::WrestlerView(man).flags_8e() & 0xFFBE);
    nm::view::WrestlerView(man).cage_bits() = (u8)(nm::view::WrestlerView(man).cage_bits() & 0xFE);
    nm::view::WrestlerView(man).flags_80() = (u16)(nm::view::WrestlerView(man).flags_80() | 1);
    nm::view::WrestlerView(man).flags_8a() = (u16)(nm::view::WrestlerView(man).flags_8a() & 0xFFDF);

    if (state == 1 || state == 0x31 || state == 0x18 || state == 0x32) {
        nm::view::WrestlerView(man).flags_8c() = (u16)(nm::view::WrestlerView(man).flags_8c() & 0xCFFF);
    }
    if (state != 0x31) {
        u16 f = (u16)(nm::view::WrestlerView(man).flags_8c() & 0xF7FF);
        nm::view::WrestlerView(man).flags_8c() = f;
    }
}

// func_8010F3FC (play_menu_screen_music)
// Chooses and plays the music for the current front-end sequence, menu context and screen, with a
// short or long fade.
void ama_play_menu_screen_music(void) {
    s32 seq = nm::front_end_sequence();
    s32 song = 0xE;
    if (seq == 0x2A) {
        song = 0xA;
    } else if (seq == 0x70) {
        nm::menu_music_after_match_frames() = nm::menu_music_after_match_frames() + 1;
        song = 0x12;
    } else {
        nm::menu_music_after_match_frames() = 0;
        u32 mctx = (u32)native::ovl_menu_context();
        if (mctx <= 5U) song = 0x10;
        else if (mctx == 7U || mctx == 8U) song = 0xF;
        else if (mctx == 10U) song = 0x11;

        s32 screen = (s32)nm::menu_screen();
        if (screen >= 1 && screen <= 4) song = 0xE;
        else if (screen == 0) song = -1;
        else if (screen == 23) song = native::util_get_word_80102B38();
        else if (screen == 24) song = 8;
    }
    if (nm::menu_music_song() != song) {
        nm::menu_music_song() = song;
    }
    s32 fade = (song == 0xE || song == 0x12) ? 4 : 0x20;
    if (nm::menu_music_after_match_frames() == 1) {
        native::misc_wait_for_graphics_thread();
    }
    if (song >= 0) {
        native::media_play_song((s32)(s16)song, fade, 0x50);
    }
}

// func_8011E028 (build_scene_effects_frame)
// Builds one frame of scene effects: runs the effect records and particles, assembles the effect
// display lists (with the screen flash colour) and decays the light-colour overshoot; alternates
// between two buffers.
void ama_build_scene_effects_frame(s32 _a_frame_number) {
    s32 frame_no = (s32)_a_frame_number;
    s32 state = nm::scene_effects_state();
    nm::ref<u32>(nm::addr::scene_effects_list_cursor) = ((u32)nm::scene_effects_bank() << 12) + nm::addr::scene_effects_list_banks;
    if (state >= 0) {
        native::agm_run_effect_records(0);
    }
    native::math_gu_position_f((s32)nm::addr::effect_group_bone_matrix, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    if (nm::effects_flag() != 0) {
        native::caa_emit_effect_particles(frame_no);
    }
    native::maf_step_effect_particles(nm::scene_effects_bank(), 0);

    u32 list = (nm::scene_effects_state() < -1) ? nm::addr::scene_shared_display_list : nm::addr::front_end_sprite_display_list;
    for (s32 slot = 0; slot < 3; ++slot) {
        u32 slot_addr = nm::addr::scene_effects_slot_bone_list + (u32)(slot * 0xDC);
        if (slot == 0) {
            *P<u32>(slot_addr) = nm::ref<u32>(nm::addr::scene_effects_list_cursor);
            native::brc_flash_screen_colour(P<s32>(nm::addr::scene_effects_list_cursor), P<s16>(nm::addr::light_colour_red));
            u32 cur = nm::ref<u32>(nm::addr::scene_effects_list_cursor);
            nm::view::GfxView(cur)[0].w0() = (s32)0xDE000000;
            nm::view::GfxView(cur).w1() = list;
            nm::view::GfxView(cur)[1].w0() = (s32)0xDF000000;
            nm::view::GfxView(cur)[1].w1() = 0;
            nm::ref<u32>(nm::addr::scene_effects_list_cursor) = cur + 16;
        } else {
            *P<u32>(slot_addr) = list;
        }
    }
    u16 excess = 0;
    s16 r = nm::light_colour_red();
    if (r >= 0x81) excess = (u16)(r - 0x80);
    s16 g = nm::light_colour_green();
    if (g >= 0x81) excess = (u16)(g + (s16)excess - 0x80);
    s16 b = nm::light_colour_blue();
    if (b >= 0x81) excess = (u16)(b + (s16)excess - 0x80);
    nm::light_colour_excess() = excess;
    s16 ex_s = (s16)excess;
    if (ex_s != 0) {
        nm::light_colour_excess() = (u16)((s32)(s16)(ex_s * 2) / 3);
    }
    nm::scene_effects_bank() = nm::scene_effects_bank() ^ 1;
}

// func_8012FF2C (set_mall_category)
// Switches the mall to a category: loads its item list into the scroll list, highlights the category's
// tab and shows the first item's text.
void ama_set_mall_category(s32 _a_category, s32 _a_arg1) {
    s32 category = (s32)_a_category;
    s32 arg1 = (s32)_a_arg1;

    s16 file = (category == 1) ? 0x4AAB : ((category == 2) ? 0x4AAA : 0x4AA9);
    nm::mall_category() = file;
    const u32 spec[13] = {
        static_cast<u32>(static_cast<s32>(native::gea_mall_item_entry((s32)file, -1, 0, 0, 0, 0, 0, 0, 0)) & 0xFF),
        5u,
        0x69u,
        0x62u,
        0x8Cu,
        0xFu,
        0u,
        0xBDu,
        0u,
        8u,
        0u,
        static_cast<u32>(arg1),
        nm::addr::fn_row_builder_mall_cat,
    };
    native::gla_set_up_scroll_list_host(spec);

    for (s32 i = 0; i < 3; ++i) {
        if (i == category) {
            native::gwm_menu_widget_command(0, category + 0x17, 8, -0xBFBFC0, 0, 0);
            native::gwm_menu_widget_command(0, category + 0x1D, 8, -0x5F5F60, 0, 0);
        } else {
            native::gwm_menu_widget_command(0, i + 0x17, 8, -0x5F5F60, 0, 0);
            native::gwm_menu_widget_command(0, i + 0x1D, 8, -0xBFBFC0, 0, 0);
        }
    }
    native::gwm_menu_widget_command(0, 0x23, 0x19, 0, 0, 3);
    native::gwm_menu_widget_command(0, category + 0x23, 0x19, 1, 0, 0);
    native::awa_show_mall_item_text(0);
    nm::mall_preview_delay() = 6;
    nm::page_input_delay() = 0xA;
}

// func_800DB6C0 (draw_lower_name_box)
// Draws the lower name box: widens its band toward full width while a name is pending (drawing the
// name once ready), and shrinks it away when nothing is pending.
void ama_draw_lower_name_box_dl(u32& dl) {
    s16 pending = nm::name_box_pending();
    if (pending >= 0) {
        s16 band_y;
        if (pending != 0x2000) {
            if (nm::name_box_ready() == 0) {
                nm::name_band_width() = 0;
            }
            s16 w = nm::name_band_width();
            if (w < 0xEF) {
                s16 wider = (s16)(w + 0x18);
                nm::name_band_width() = wider;
                if (wider >= 0xF0) {
                    nm::name_band_width() = 0xEF;
                    nm::lower_name_box_state() = 0;
                    native::aud_play_menu_sound(0x89);
                }
            }
            band_y = 0xB4;
        } else {
            band_y = 0x10;
            if (nm::name_box_ready() > 0) {
                nm::lower_name_box_state() = 0;
            }
        }
        nm::lower_name_box_y() = band_y;
        if (nm::name_box_pending() != 0x2000) {
            u16 w = nm::ref<u16>(nm::addr::name_band_width);
            native::chs_draw_translucent_box_dl(dl, (s32)(s16)(0xEF - w), 0xB2, (s32)(s16)(w + 0xF0), 0xC6);
        }
        if (nm::lower_name_box_state() != -1) {
            native::gea_draw_name_box_text_dl(dl, P<void>(nm::addr::lower_name_box_state));
        }
        s16 ready = nm::name_box_ready();
        if (ready < 3) {
            nm::name_box_ready() = (s16)(ready + 1);
            return;
        }
        nm::name_box_pending() = -1;
        return;
    }
    s16 w2 = nm::name_band_width();
    if (w2 > 0) {
        native::chs_draw_translucent_box_dl(dl, (s32)(s16)(0xEF - w2), 0xB2, (s32)(s16)(w2 + 0xF0), 0xCE);
        s16 narrower = (s16)(nm::ref<u16>(nm::addr::name_band_width) - 0x18);
        nm::name_band_width() = (narrower < 0) ? 0 : narrower;
    }
}

void ama_draw_lower_name_box(P<s32> _a_display_list) {
    if (nm::name_box_pending() >= 0 || nm::name_band_width() > 0) {
        u32 dl = static_cast<u32>(*_a_display_list);
        ama_draw_lower_name_box_dl(dl);
        *_a_display_list = static_cast<s32>(dl);
    }
}

// func_800EA814 (wrestler_state_133_double_teamed_man)
// Wrestler state 133 (victim of a double-team move): starts the reaction animation from the second
// attacker's move, anchors his position, then each frame keeps the three clear of walls and handles
// the impact and animation end.
void ama_wrestler_state_133_double_teamed_man(P<void> _a_step) {
    u32 step = (u32)_a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(man).flags_8a() = (u16)(nm::view::WrestlerView(man).flags_8a() | 0x2000);
    man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase == 0) {
        s32 file = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).other_record_2()).a), 2);
        native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), file, 0);
        native::wh_snap_position_to_body((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(cur).landing_x() = nm::view::WrestlerView(cur).x();        nm::view::WrestlerView(cur).landing_y() = nm::view::WrestlerView(cur).y();        nm::view::WrestlerView(cur).landing_z() = nm::view::WrestlerView(cur).z();        s32 a108 = nm::view::WrestlerView(cur).angle_108();
        nm::view::WrestlerView(cur).word_2ac() = a108;
        nm::view::WrestlerView(cur).join_heading() = nm::view::WrestlerView(cur).facing();
        nm::view::WrestlerView(cur).word_2b4() = nm::view::WrestlerView(cur).angle_110();
        u32 cur2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(cur2).phase() + 1;
        nm::view::WrestlerView(cur2).phase() = next_phase;
        return;
    }
    if (phase != 1) {
        return;
    }
    s32 other = static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_2()).a);
    s32 third = static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_3()).a);
    native::ama_push_out_of_walls_with_partners((s32)man, other, third, 0);
    native::maf_break_backstage_object_at_impact((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a));
    native::maf_on_animation_ending((s32)step, 0x7A00);
}

// Evaluates and, when needed, optimizes a Story Mode cutscene camera eye so the focused speaker(s)'
// faces are always cleanly framed from the front, unobstructed by other wrestlers, at proper portrait/group
// distance, inside room bounds, and cleanly underneath No Mercy's top-of-screen speech bubble.
static void ama_optimize_story_scene_camera(u16 focus_mask) {
    if (nm::front_end_actor_mode() != 5 || focus_mask == 0u) return;
    // NEVER hijack post-match victory celebration cameras (Austin 0x2036 4-turnbuckle, Rock 0x2032,
    // Kane 0x2044 ringpost fire, Too Cool 0x204A dance, etc.) — AKI's authored celebration cameras
    // frame elevated turnbuckle climbs & sweeping pans properly!
    if (nm::victory_scene_looks() != 0 || nm::front_end_sequence() == 0x2D) return;
    // Also preserve any animated Story Mode camera pan/crane path instead of freezing it static.
    const P<s32> cam_dirs = nm::ptr<s32>(nm::addr::menu_camera_path_directions);
    for (s32 k = 0; k < 6; ++k) {
        if (cam_dirs[k] != 0) return;
    }

    const u16 onscreen = nm::scene_onscreen_mask();
    struct ActorCamInfo {
        bool active = false;
        bool focused = false;
        f32 mx = 0.0f, my = 0.0f, mz = 0.0f; // menu-camera coordinates (mx = -actor_x)
        f32 fx = 0.0f, fz = -1.0f;           // actor facing forward unit vector in menu-camera space
        f32 hoff = 0.0f;
    };
    ActorCamInfo actors[native::kStorySceneMaxSlots]{};

    const bool stage_frame = ent::in_full_arena_frame();
    const bool ring_only = arcade_arenas_no_stage();
    const s16 st = nm::scene_stage();

    int n_focus = 0;
    f32 sum_mx = 0.0f, sum_my = 0.0f, sum_mz = 0.0f, sum_hoff = 0.0f;
    f32 min_mx = 1e9f, max_mx = -1e9f, min_mz = 1e9f, max_mz = -1e9f;
    f32 max_focus_y = -1e9f;
    int f_idx[native::kStorySceneMaxSlots]{};

    for (s32 i = 0; i < native::kStorySceneMaxSlots; ++i) {
        const bool is_foc = ((focus_mask >> i) & 1u) != 0u;
        const bool is_on = ((onscreen >> i) & 1u) != 0u;
        if (!is_foc && !is_on) continue;

        const s16 anim = native::scene_actor_anim_get(i);
        const u16 aflags = *P<u16>(nm::addr::scene_animation_flags + static_cast<u32>(static_cast<s32>(anim) * 4));
        // Leave walk-ins, stage entrances, and live bone-tracked climbs/celebrations (0x8000) on their authored cameras.
        if (is_foc && ((aflags & 0x0F00u) != 0u || (aflags & 0x8000u) != 0u)) return;

        const auto pl = native::scene_place_get(i);
        const f32 lift = (stage_frame && std::fabs(pl.y) < 1.0f) ? rs::ground_here(pl.x, pl.z) : 0.0f;
        const f32 rad = static_cast<f32>(pl.facing & 0xFFF) * (6.2831853f / 4096.0f);
        auto& a = actors[i];
        a.active = true;
        a.focused = is_foc;
        a.mx = -pl.x;
        a.my = pl.y + lift;
        a.mz = pl.z;
        a.fx = -std::sin(rad);
        a.fz = std::cos(rad);
        a.hoff = static_cast<f32>(native::cam_anim_height_offset(static_cast<s32>(anim)));

        if (is_foc) {
            f_idx[n_focus++] = i;
            sum_mx += a.mx; sum_my += a.my; sum_mz += a.mz; sum_hoff += a.hoff;
            if (a.mx < min_mx) min_mx = a.mx;
            if (a.mx > max_mx) max_mx = a.mx;
            if (a.mz < min_mz) min_mz = a.mz;
            if (a.mz > max_mz) max_mz = a.mz;
            if (a.my > max_focus_y) max_focus_y = a.my;
        }
    }
    if (n_focus <= 0) return;

    const f32 cx = (n_focus >= 3) ? (0.5f * (min_mx + max_mx)) : (sum_mx / static_cast<f32>(n_focus));
    const f32 cz = (n_focus >= 3) ? (0.5f * (min_mz + max_mz)) : (sum_mz / static_cast<f32>(n_focus));
    const f32 avg_y = sum_my / static_cast<f32>(n_focus);
    const f32 avg_hoff = sum_hoff / static_cast<f32>(n_focus);
    const f32 head_lift = (avg_hoff >= -20.0f) ? 152.0f : 140.0f;
    const f32 look_y = std::max(0.0f, avg_y + head_lift + avg_hoff);

    f32 group_r = 0.0f;
    for (int k = 0; k < n_focus; ++k) {
        const auto& a = actors[f_idx[k]];
        const f32 d = std::sqrt((a.mx - cx) * (a.mx - cx) + (a.mz - cz) * (a.mz - cz));
        if (d > group_r) group_r = d;
    }
    f32 sep2 = 0.0f;
    if (n_focus == 2) {
        const auto& a0 = actors[f_idx[0]];
        const auto& a1 = actors[f_idx[1]];
        sep2 = std::sqrt((a1.mx - a0.mx) * (a1.mx - a0.mx) + (a1.mz - a0.mz) * (a1.mz - a0.mz));
    }

    // Check whether another onscreen actor blocks the sightline from (ex, ez) to any focused actor.
    auto occlusion_penalty = [&](f32 ex, f32 ez, bool* any_blocked) -> f32 {
        f32 pen = 0.0f;
        if (any_blocked) *any_blocked = false;
        for (s32 o = 0; o < native::kStorySceneMaxSlots; ++o) {
            if (!actors[o].active || actors[o].focused) continue;
            const f32 ox = actors[o].mx, oz = actors[o].mz;
            const f32 d_eye = std::sqrt((ox - ex) * (ox - ex) + (oz - ez) * (oz - ez));
            if (d_eye < 72.0f) {
                if (any_blocked) *any_blocked = true;
                pen += (72.0f - d_eye) * 14.0f + 400.0f;
            }
            for (int k = 0; k < n_focus; ++k) {
                const auto& fa = actors[f_idx[k]];
                const f32 vx = fa.mx - ex, vz = fa.mz - ez;
                const f32 len2 = vx * vx + vz * vz;
                if (len2 < 1.0f) continue;
                const f32 t = ((ox - ex) * vx + (oz - ez) * vz) / len2;
                if (t > 0.03f && t < 0.94f) {
                    const f32 px = ex + vx * t, pz = ez + vz * t;
                    const f32 perp = std::sqrt((ox - px) * (ox - px) + (oz - pz) * (oz - pz));
                    if (perp < 62.0f) {
                        if (any_blocked) *any_blocked = true;
                        pen += (62.0f - perp) * 20.0f + 380.0f;
                    }
                }
            }
        }
        return pen;
    };

    // Inspect the stock ROM camera pose chosen by cam_move_menu(0x37, cam_arg).
    const auto vals = nm::ptr<f32>(nm::addr::menu_camera_values);
    const f32 sx = vals[0], sy = vals[1], sz = vals[2];
    const f32 sdx = sx - cx, sdz = sz - cz;
    const f32 sdist = std::sqrt(sdx * sdx + sdz * sdz);
    const f32 snx = (sdist > 1.0f) ? (sdx / sdist) : 0.0f;
    const f32 snz = (sdist > 1.0f) ? (sdz / sdist) : -1.0f;

    bool stock_ok = true;
    bool stock_blocked = false;
    (void)occlusion_penalty(sx, sz, &stock_blocked);
    if (stock_blocked) stock_ok = false;
    if (sy < max_focus_y + 105.0f || sy > max_focus_y + 225.0f) stock_ok = false;
    if (stage_frame && ring_only && std::fabs(sz) < 278.0f) stock_ok = false;

    if (n_focus == 1) {
        const auto& a = actors[f_idx[0]];
        const f32 fdot = snx * a.fx + snz * a.fz;
        if (fdot < 0.50f) stock_ok = false;
        if (sdist < 145.0f || sdist > 270.0f) stock_ok = false;
    } else if (n_focus == 2) {
        const auto& a0 = actors[f_idx[0]];
        const auto& a1 = actors[f_idx[1]];
        const f32 d0 = snx * a0.fx + snz * a0.fz;
        const f32 d1 = snx * a1.fx + snz * a1.fz;
        const f32 min_d = std::max(185.0f, sep2 * 1.15f + 105.0f);
        const f32 max_d = std::max(340.0f, sep2 * 2.20f + 185.0f);
        if (d0 < 0.10f || d1 < 0.10f || sdist < min_d || sdist > max_d) stock_ok = false;
    } else {
        const f32 min_d = std::max(230.0f, group_r * 1.75f + 120.0f);
        const f32 max_d = std::max(460.0f, group_r * 3.00f + 220.0f);
        if (sdist < min_d || sdist > max_d) stock_ok = false;
    }

    if (stock_ok) {
        // Keep the stock eye position, but snap camera angles and kept-turn directly onto the
        // focused actor's face so cam_step_menu never clobbers kept_turn with raw XYZ coords.
        const f32 dx = cx - sx, dy = look_y - sy, dz = cz - sz;
        const f32 h = std::max(1.0f, std::sqrt(dx * dx + dz * dz));
        const f32 pitch_deg = std::atan2(-dy, h) * (180.0f / 3.14159265f);
        const f32 yaw_deg = std::atan2(dx, dz) * (180.0f / 3.14159265f);
        const f32 pose[6] = { sx, sy, sz, pitch_deg, yaw_deg, 0.0f };
        for (s32 k = 0; k < 6; ++k) {
            nm::ptr<f32>(nm::addr::menu_camera)[k] = pose[k];
            nm::ptr<f32>(nm::addr::menu_camera_values)[k] = pose[k];
            nm::ptr<u32>(nm::addr::menu_camera_path_directions)[k] = 0u;
        }
        nm::ptr<f32>(nm::addr::menu_camera_kept_turn)[0] = pitch_deg;
        nm::ptr<f32>(nm::addr::menu_camera_kept_turn)[1] = yaw_deg;
        nm::ptr<f32>(nm::addr::menu_camera_kept_turn)[2] = 0.0f;
        nm::menu_camera_focus_state() = -1;
        nm::camera_focus_blend() = 0x100;
        return;
    }

    // Room-safe camera bounding box in menu-camera space (derived from stock scene camera extents).
    f32 b_min_x = -480.0f, b_max_x = 480.0f, b_min_z = -480.0f, b_max_z = 480.0f;
    if (stage_frame) {
        if (!ring_only) {
            b_min_x = cx - 260.0f; b_max_x = cx + 260.0f;
            b_min_z = min_mz - 460.0f; b_max_z = min_mz - 140.0f;
        } else {
            b_min_x = cx - 360.0f; b_max_x = cx + 360.0f;
            if (cz >= 0.0f) { b_min_z = 278.0f; b_max_z = cz + 120.0f; }
            else { b_min_z = cz - 120.0f; b_max_z = -278.0f; }
        }
    } else if (st == 20) {        // Hallway
        b_min_x = -185.0f; b_max_x = 125.0f; b_min_z = -135.0f; b_max_z = 535.0f;
    } else if (st == 21) {        // Locker Room
        b_min_x = -395.0f; b_max_x = 35.0f; b_min_z = -365.0f; b_max_z = 420.0f;
    } else if (st == 22) {        // Boiler Room
        b_min_x = -240.0f; b_max_x = 310.0f; b_min_z = -380.0f; b_max_z = 95.0f;
    } else if (st == 23) {        // Pool Hall
        b_min_x = -190.0f; b_max_x = 270.0f; b_min_z = -30.0f; b_max_z = 340.0f;
    } else if (st == 24) {        // Parking Lot
        b_min_x = -420.0f; b_max_x = 130.0f; b_min_z = -320.0f; b_max_z = 70.0f;
    }

    // Preferred front view direction & ideal framing distance.
    f32 base_dx = 0.0f, base_dz = -1.0f;
    f32 ideal_d = 210.0f;
    f32 ideal_ey = max_focus_y + 154.0f;

    if (n_focus == 1) {
        base_dx = actors[f_idx[0]].fx;
        base_dz = actors[f_idx[0]].fz;
        ideal_d = (st < 10) ? 208.0f : 185.0f;
        ideal_ey = max_focus_y + 152.0f;
    } else if (n_focus == 2) {
        const auto& a0 = actors[f_idx[0]];
        const auto& a1 = actors[f_idx[1]];
        f32 ax = a0.fx + a1.fx, az = a0.fz + a1.fz;
        const f32 al = std::sqrt(ax * ax + az * az);
        if (al >= 0.30f) {
            base_dx = ax / al; base_dz = az / al;
        } else {
            // Face-to-face staredown: view perpendicular to the line joining them.
            const f32 lx = a1.mx - a0.mx, lz = a1.mz - a0.mz;
            const f32 ll = std::max(1.0f, std::sqrt(lx * lx + lz * lz));
            base_dx = -lz / ll; base_dz = lx / ll;
        }
        ideal_d = std::max(220.0f, sep2 * 1.38f + 130.0f);
        ideal_ey = max_focus_y + 158.0f;
    } else {
        if (stage_frame) {
            base_dx = 0.0f; base_dz = -1.0f;
        } else {
            f32 ax = 0.0f, az = 0.0f;
            for (int k = 0; k < n_focus; ++k) { ax += actors[f_idx[k]].fx; az += actors[f_idx[k]].fz; }
            const f32 al = std::sqrt(ax * ax + az * az);
            if (al >= 0.35f) { base_dx = ax / al; base_dz = az / al; }
            else { base_dx = 0.0f; base_dz = -1.0f; }
        }
        ideal_d = std::max(275.0f, group_r * 2.05f + 165.0f);
        ideal_ey = max_focus_y + 166.0f;
    }

    const f32 base_ang = std::atan2(base_dx, base_dz);
    static constexpr f32 kCloseAngs[11] = { 0.0f, 16.0f, -16.0f, 30.0f, -30.0f, 44.0f, -44.0f, 58.0f, -58.0f, 72.0f, -72.0f };
    static constexpr f32 kWideAngs[12] = { 0.0f, 20.0f, -20.0f, 40.0f, -40.0f, 65.0f, -65.0f, 180.0f, 160.0f, -160.0f, 135.0f, -135.0f };
    static constexpr f32 kDistMul[3] = { 1.0f, 0.86f, 1.16f };
    const f32* ang_list = (n_focus == 1) ? kCloseAngs : kWideAngs;
    const int n_angs = (n_focus == 1) ? 11 : 12;

    f32 best_ex = sx, best_ey = ideal_ey, best_ez = sz;
    f32 best_score = -1e18f;

    for (int di = 0; di < 3; ++di) {
        const f32 d_try = ideal_d * kDistMul[di];
        for (int ai = 0; ai < n_angs; ++ai) {
            const f32 rad = base_ang + ang_list[ai] * (3.14159265f / 180.0f);
            const f32 ux = std::sin(rad), uz = std::cos(rad);
            f32 ex = cx + ux * d_try;
            f32 ez = cz + uz * d_try;

            // Measure room-bounds violation before clamping so strictly in-bounds shots always win.
            f32 oob = 0.0f;
            if (ex < b_min_x) { oob += b_min_x - ex; ex = b_min_x; }
            if (ex > b_max_x) { oob += ex - b_max_x; ex = b_max_x; }
            if (ez < b_min_z) { oob += b_min_z - ez; ez = b_min_z; }
            if (ez > b_max_z) { oob += ez - b_max_z; ez = b_max_z; }

            const f32 act_dx = ex - cx, act_dz = ez - cz;
            const f32 act_d = std::sqrt(act_dx * act_dx + act_dz * act_dz);
            if (act_d < 115.0f) continue;
            const f32 anx = act_dx / act_d, anz = act_dz / act_d;

            f32 score = 0.0f;
            score -= oob * 8.0f;
            score -= std::fabs(act_d - ideal_d) * 0.45f;
            score -= occlusion_penalty(ex, ez, nullptr);

            if (n_focus == 1) {
                const auto& a = actors[f_idx[0]];
                const f32 fdot = anx * a.fx + anz * a.fz;
                score += fdot * 310.0f;
                if (fdot < 0.45f) score -= (0.45f - fdot) * 650.0f;
            } else {
                f32 min_fd = 1.0f, sum_fd = 0.0f;
                for (int k = 0; k < n_focus; ++k) {
                    const auto& a = actors[f_idx[k]];
                    const f32 fd = anx * a.fx + anz * a.fz;
                    if (fd < min_fd) min_fd = fd;
                    sum_fd += fd;
                }
                score += (sum_fd / static_cast<f32>(n_focus)) * 180.0f + min_fd * 90.0f;
            }

            // In the ring, avoid putting a corner turnbuckle post right on the sightline to a focused actor.
            if (!stage_frame && st < 10) {
                static constexpr f32 kPost[4][2] = { { -225.0f, -225.0f }, { 225.0f, -225.0f }, { -225.0f, 225.0f }, { 225.0f, 225.0f } };
                for (int p = 0; p < 4; ++p) {
                    const f32 px = kPost[p][0], pz = kPost[p][1];
                    const f32 vx = cx - ex, vz = cz - ez;
                    const f32 len2 = vx * vx + vz * vz;
                    const f32 t = ((px - ex) * vx + (pz - ez) * vz) / len2;
                    if (t > 0.05f && t < 0.95f) {
                        const f32 qx = ex + vx * t, qz = ez + vz * t;
                        const f32 pd = std::sqrt((px - qx) * (px - qx) + (pz - qz) * (pz - qz));
                        if (pd < 42.0f) score -= (42.0f - pd) * 6.0f;
                    }
                }
            }

            if (score > best_score) {
                best_score = score;
                best_ex = ex;
                best_ey = ideal_ey;
                best_ez = ez;
            }
        }
    }

    if (best_score <= -1e17f) return;

    // Apply the unobstructed camera pose directly and snap kept-turn to exact pitch/yaw so frame 0 is sharp.
    const f32 dx = cx - best_ex, dy = look_y - best_ey, dz = cz - best_ez;
    const f32 h = std::max(1.0f, std::sqrt(dx * dx + dz * dz));
    const f32 pitch_deg = std::atan2(-dy, h) * (180.0f / 3.14159265f);
    const f32 yaw_deg = std::atan2(dx, dz) * (180.0f / 3.14159265f);
    const f32 pose[6] = { best_ex, best_ey, best_ez, pitch_deg, yaw_deg, 0.0f };
    for (s32 k = 0; k < 6; ++k) {
        nm::ptr<f32>(nm::addr::menu_camera)[k] = pose[k];
        nm::ptr<f32>(nm::addr::menu_camera_values)[k] = pose[k];
        nm::ptr<u32>(nm::addr::menu_camera_path_directions)[k] = 0u;
    }
    nm::ptr<f32>(nm::addr::menu_camera_kept_turn)[0] = pitch_deg;
    nm::ptr<f32>(nm::addr::menu_camera_kept_turn)[1] = yaw_deg;
    nm::ptr<f32>(nm::addr::menu_camera_kept_turn)[2] = 0.0f;
    nm::menu_camera_focus_state() = -1;
    nm::camera_focus_blend() = 0x100;
}

// func_8010D9A4 (frame_scene_shot)
// Frames a scene camera shot: averages the look points of the actors selected by the shot's low four
// bits (with a per-animation height offset) and eases the menu camera's focus onto that point.
void ama_frame_scene_shot(void) {
    if (ent::story_stage_is_pending()) {
        return;
    }
    const u16 focus_mask = static_cast<u16>((nm::scene_shot() & 0xFu) | (native::scene_ext_state().cam_focus_mask & 0xF0u));
    if (!(nm::scene_shot() & 0x100)) {
        native::cam_move_menu(0x37, nm::scene_shot_camera_arg());
        native::cam_step_menu(1);
        nm::scene_shot() = nm::scene_shot() | 0x100;
        ama_optimize_story_scene_camera(focus_mask);
    }
    if (!focus_mask) {
        nm::camera_focus_blend() = 0;
        return;
    }
    const u32 pt_addr = nm::addr::scene_shot_focus_x;
    const bool story_headroom = (nm::front_end_actor_mode() == 5 &&
                                 nm::victory_scene_looks() == 0 &&
                                 nm::front_end_sequence() != 0x2D);
    const bool is_victory_cel = (nm::victory_scene_looks() != 0 || nm::front_end_sequence() == 0x2D);
    s32 count = 0;
    f32 sx = 0.0f, sy = 0.0f, sz = 0.0f;
    for (s32 i = 0; i < native::kStorySceneMaxSlots; ++i) {
        if ((focus_mask >> i) & 1u) {
            s16 anim = native::scene_actor_anim_get(i);
            const u16 aflags = *P<u16>(nm::addr::scene_animation_flags + (u32)((s32)anim * 4));
            const bool use_live = (aflags & 0x8000u) != 0u;
            const s32 who = use_live ? i : ((i < 4) ? (i | 4) : (i | 0x10));
            native::scene_look_point(who, (s32)pt_addr);
            sx -= nm::view::Vec3fView(pt_addr).x();
            sz += nm::view::Vec3fView(pt_addr).z();
            s32 hoff = native::cam_anim_height_offset((s32)anim);
            // Keep standing cutscene speakers' heads cleanly below the top-of-screen speech bubble.
            const f32 bubble_pad = (story_headroom && (aflags & 0x0F00u) == 0u && hoff >= -20) ? 12.0f : 0.0f;
            f32 look_y = nm::view::Vec3fView(pt_addr).y() + (f32)hoff + bubble_pad;
            // Round 8 Item #15: Post-match turnbuckle celebrations (Austin 4-corner 0x2036, Rock, etc.)
            // climb the 2nd rope via skeleton motion while actor.y stays at 90. Track live pelvis/head
            // elevation so face, upper body, and raised-arm gesture stay cleanly centered!
            if (is_victory_cel && i < 4) {
                const f32 live_py = nm::ptr<f32>(nm::addr::wrestler_place_y)[i];
                const f32 head_y  = nm::ptr<f32>(nm::addr::model_bone_22_world_y)[i];
                if (live_py > 135.0f || head_y > 245.0f) {
                    const f32 elev_y = std::max(live_py + 92.0f, head_y - 16.0f);
                    if (elev_y > look_y) look_y = elev_y;
                }
            }
            sy += look_y;
            count += 1;
        }
    }
    f32 inv = (f32)count;
    f32 fx = sx / inv;
    f32 fy = sy / inv;
    f32 fz = sz / inv;
    if (fy < 0.0f) fy = 0.0f;
    nm::scene_shot_focus_x() = fx;
    nm::scene_shot_focus_y() = fy;
    nm::scene_shot_focus_z() = fz;
    const s32 reset_focus = (nm::camera_focus_blend() >= 0x100) ? 0 : 1;
    native::cam_set_menu_focus(fx, fy, ama_f32_bits(fz), reset_focus);
    s32 blend = nm::camera_focus_blend();
    if (blend < 0x100) {
        nm::camera_focus_blend() = blend + 1;
    }
}

// func_8011AFE8 (run_intro_frame)
// Runs one frame of the intro: starts a new timeline entry when the index changes (switching sets if
// needed), prepares the next entry's wrestlers and logo card, and when not paused steps the timeline,
// music and animation.
void ama_run_intro_frame(s32 _a_paused) {
    s32 paused = (s32)_a_paused;
    s32 idx = nm::intro_entry_index();
    if (nm::intro_entry_started() != idx) {
        nm::intro_next_entry() = idx;
        nm::intro_entry_started() = idx;
        native::caa_start_intro_entry(idx);
    } else {
        s32 set_now = nm::intro_set_now();
        s32 entry_set = (s32)nm::view::IntroEntryView(nm::intro_entry_now()).set();
        if (set_now != entry_set) {
            native::awa_set_intro_set(entry_set);
        } else {
            native::hooks_scene_request(set_now & 0x8000);
        }
    }
    s32 nxt = nm::intro_next_entry();
    if (nxt != nm::intro_entry_index()) {
        native::gta_note_next_intro_men(nxt);
        native::sls_update_intro_logo_card(0, (s32)(nm::addr::intro_first_flag + (u32)(nm::intro_next_entry() * 0x1C)));
    }
    nm::actor_mode() = -6;
    if (paused == 0) {
        native::caa_step_intro_timeline();
        s16 choice = nm::intro_song_choice();
        s32 song = 0xB;
        s32 ticks = 1;
        if (choice != -1) {
            if (choice < 0) {
                song = 0;
                if (choice == -2) ticks = 0x3C;
            } else {
                song = (choice == 1) ? 0xC : ((choice == 2) ? 0xD : 0);
            }
        }
        native::media_play_song(song, ticks, 0x50);
        if (nm::game_loop_route_flags() & 4) {
            nm::intro_set() = 0x1FF;
        } else if (nm::view::IntroEntryView(nm::intro_entry_now()).set() & 0x8000) {
            nm::intro_set() = 0x3FF;
        } else {
            nm::intro_set() = 0;
        }
        nm::intro_frame() = nm_arg<s32>(native::wrs_animate_intro_at(nm::intro_frame()));
    }
}

// func_8011D694 (draw_row_gradient_quad)
// Draws a diagonal grey gradient quad between two corner points of a menu row at 96/255 of the row's
// alpha, optionally restoring the row's colour afterwards.
void ama_draw_row_gradient_quad(P<P<s32>> _a_list, P<void> _a_row, P<void> _a_top_left, P<void> _a_bottom_right, s32 _a_first, s32 _a_restore) {
    u32 list_ptr = (u32)_a_list.a;
    u32 row = (u32)_a_row.a;
    u32 tl = (u32)_a_top_left.a;
    u32 br = (u32)_a_bottom_right.a;
    s32 first = (s32)_a_first;
    s32 restore = (s32)_a_restore;

    u32 gfx = *P<u32>(list_ptr);
    nm::view::GfxView(gfx)[0].w0() = (s32)0xE7000000;
    nm::view::GfxView(gfx)[0].w1() = 0;
    s32 a96 = (s32)nm::view::MenuRowView(row).alpha() * 0x60;
    if (a96 < 0) a96 += 0xFF;
    native::ui_write_grey_prim_colour((s32)(gfx + 0x08), 0, (s32)((u32)a96 >> 8));

    u32 vtx_cur = nm::ref<u32>(nm::addr::menu_vertex_cursor);
    nm::view::GfxView(gfx)[2].w0() = (s32)0xFC51FEA3;
    nm::view::GfxView(gfx)[2].w1() = 0x44FE773B;
    nm::view::GfxView(gfx)[3].w0() = (((first + 4) & 0x7F) * 2) | 0x01004000;
    nm::view::GfxView(gfx)[3].w1() = native::os_virtual_to_physical((s32)vtx_cur);

    u32 vtx2 = nm::ref<u32>(nm::addr::menu_vertex_cursor);
    nm::ref<u32>(nm::addr::menu_vertex_cursor) = vtx2 + 0x10;
    native::qcs_fill_diagonal_grey_quad_vertices((s32)vtx2, nm::view::Span2iView(tl).start(), nm::view::Span2iView(br).start(), nm::view::Span2iView(tl).end(), nm::view::Span2iView(br).end(), 0, 0xFF);

    s32 qa = ((first * 2) & 0xFF) << 16;
    s32 qc = ((first + 3) * 2) & 0xFF;
    nm::view::GfxView(gfx)[4].w0() = qa | (((first + 1) << 9) & 0xFE00) | qc | 0x07000000;
    nm::view::GfxView(gfx)[4].w1() = qa | (qc << 8) | (((first + 2) * 2) & 0xFF);
    nm::view::GfxView(gfx)[5].w0() = (s32)0xE7000000;
    nm::view::GfxView(gfx)[5].w1() = 0;
    nm::view::GfxView(gfx)[6].w0() = (s32)0xFC5196A3;
    nm::view::GfxView(gfx)[6].w1() = 0x112CFE7F;
    nm::ref<u32>(nm::addr::menu_vertex_cursor) = nm::ref<u32>(nm::addr::menu_vertex_cursor) + 0x30;

    u32 out = gfx + 0x38;
    if (restore != 0) {
        native::ui_write_grey_prim_colour((s32)out, 0, (s32)nm::view::MenuRowView(row).alpha());
        out += 8;
    }
    *P<u32>(list_ptr) = out;
}

// func_801270BC (move_slot_files)
// Looks up the move-slot record for a category, sub-category and slot and returns its (up to five)
// move file numbers; empty entries become -1, except that the list may start with one "none" entry
// when the record allows it.
void ama_move_slot_files(P<s16> _a_out, s32 _a_category, s32 _a_sub, s32 _a_slot) {
    u32 out = (u32)_a_out.a;
    s32 cat = (s32)_a_category;
    s32 sub = (s32)_a_sub;
    s32 slot = (s32)_a_slot;

    u32 rec = nm::addr::move_slot_table;
    if ((s32)nm::view::MoveSlotRecordView(rec).byte_0() != cat || (s32)nm::view::MoveSlotRecordView(rec).byte_1() != sub || (s32)nm::view::MoveSlotRecordView(rec).byte_2() != slot) {
        for (;;) {
            rec += 0x68;
            u8 b0 = nm::view::MoveSlotRecordView(rec).byte_0();
            if (b0 == 0xFF || ((s32)b0 == cat && (s32)nm::view::MoveSlotRecordView(rec).byte_1() == sub && (s32)nm::view::MoveSlotRecordView(rec).byte_2() == slot)) {
                break;
            }
        }
    }
    u32 allow_zero = (u32)nm::view::MoveSlotRecordView(rec).slot_0();
    nm::view::VertexView(out).x() = (s16)nm::view::MoveSlotRecordView(rec).slot_1();
    nm::view::VertexView(out).y() = (s16)nm::view::MoveSlotRecordView(rec).slot_2();
    nm::view::VertexView(out).z() = (s16)nm::view::MoveSlotRecordView(rec).slot_3();
    nm::view::VertexView(out).flag() = (s16)nm::view::MoveSlotRecordView(rec).slot_4();
    nm::view::VertexView(out).s() = 0;

    for (s32 i = 0; i < 5; ++i) {
        u32 p = out + (u32)(i * 2);
        if (*P<s16>(p) == 0) {
            if (allow_zero == 0) {
                *P<s16>(p) = -1;
            } else {
                allow_zero = 0;
            }
        }
    }
    for (s32 pos = 1; pos < 5; ++pos) {
        if (*P<s16>(out + (u32)(pos * 2)) == 0) {
            for (s32 k = pos; k > 0; --k) {
                *P<u16>(out + (u32)(k * 2)) = *P<u16>(out + (u32)((k - 1) * 2));
            }
            nm::view::VertexView(out).x() = 0;
            return;
        }
    }
}

// func_8012CA7C (push_out_of_walls_with_partners)
// If the wrestler's state is in the partner wall-push table, pushes him out of walls together with any
// partner(s) who are in the matching carried states, using the table's softness and mode; otherwise
// does nothing. Returns the push result.
s32 ama_push_out_of_walls_with_partners(P<void> _a_wrestler, P<void> _a_other, P<void> _a_third_man, s32 _a_wall_mask) {
    u32 man = (u32)_a_wrestler.a;
    u32 other = (u32)_a_other.a;
    u32 third = (u32)_a_third_man.a;
    s32 wall_mask = (s32)_a_wall_mask;

    if (nm::wall_push_partner_states() == -1) {
        return 0;
    }
    u32 row = nm::addr::wall_push_partner_states;
    for (;;) {
        s32 listed = (s32)*P<s16>(row);
        if (listed == nm::view::WrestlerView(man).state()) {
            break;
        }
        row += 0x14;
        if (*P<s16>(row) == -1) {
            return 0;
        }
    }
    u32 carried_b = third;
    if (carried_b != 0) {
        if ((s32)nm::view::Vec3sView(row).z() != nm::view::WrestlerView(carried_b).state()) {
            carried_b = 0;
        }
    }
    u32 carried_a = ((s32)nm::view::Vec3sView(row).y() == nm::view::WrestlerView(other).state()) ? other : 0;
    s32 softness = nm::view::Vec3sView(row).w10();
    // In lifted: row_offset + 0x80150000:
    // -0x28F2 = 0x8014D70E (row + 2)
    // -0x28F0 = 0x8014D710 (row + 4)
    // -0x28EC = 0x8014D714 (row + 8) -> carry_softness
    // -0x28E8 = 0x8014D718 (row + 0xC) -> carry_mode / mode
    // wall_push_partner_states_0_soft = 0x8014D71C (row + 0x10) -> solo softness
    s32 carry_soft = nm::view::Vec3sView(row).w8();
    s32 carry_mode = nm::view::Vec3sView(row).wc();
    if (carried_a != 0 || carried_b != 0) {
        return native::misc_push_out_of_walls_carrying_until_frame((s32)man, (s32)carried_a, (s32)carried_b, carry_soft, wall_mask & 0xFFFF, carry_mode) & 0xFFFF;
    }
    return native::eng_push_out_of_walls((s32)man, softness, wall_mask & 0xFFFF, carry_mode) & 0xFFFF;
}

// func_8013A8B0 (card_page_run)
// Runs the match card page for one frame: left/right changes the selected match (wrapping), up/down
// moves between the match row and the button row. Returns 0xF when the page must be redrawn, else -1.
s32 ama_card_page_run(void) {
    if (*P<s16>(static_cast<u32>(nm::card_screen_rows()) + 0x48) != 0) {
        return (s32)(0xF);
    }
    u16 mode = nm::card_mode();
    if (mode == 0) {
        return (s32)(-1);
    }
    s32 result = -1;
    s8 orig_match = nm::card_current_match();
    s16 cursor = nm::card_page_cursor();
    if (cursor == 6 || mode == 2) {
        u16 rep = nm::pad_repeat();
        u16 comb = nm::pad_pressed() | rep;
        if (comb & 0x10) {
            s8 next = (s8)(orig_match + 1);
            nm::card_current_match() = ((s32)next >= (s32)nm::card_match_count()) ? 0 : next;
            result = 0xF;
        } else if (comb & 0x20) {
            s8 prev = (s8)(orig_match - 1);
            nm::card_current_match() = (prev < 0) ? (s8)(nm::card_match_count() - 1) : prev;
            result = 0xF;
        } else if (cursor == 6 && (rep & 0x400)) {
            nm::card_page_cursor() = 9;
            result = 0xF;
        }
    }
    if ((u32)(static_cast<u16>(nm::view::MenuScreenView(nm::addr::card_screen).cursor()) - 9) < 3U && nm::view::MenuScreenView(nm::addr::card_screen).moving() == 1) {
        u16 rep2 = nm::pad_repeat();
        if (rep2 & 0xC00) {
            result = 0xF;
            if (rep2 & 0x800) {
                nm::card_page_cursor() = 6;
            }
        }
    }
    s8 cur_match = nm::card_current_match();
    if (orig_match != cur_match) {
        nm::menu_sound() = (cur_match < 0) ? 0x401 : 0x406;
    }
    return (s32)(result);
}

// func_8013D8F0 (fill_screen_14_rows)
// Fills the six rows of screen 14 with the allowed entries starting after `count` of them, hides
// unused rows and returns the total number of allowed entries.
s32 ama_fill_screen_14_rows(s32 _a_count) {
    s32 skip_count = (s32)_a_count;
    u32 row = static_cast<u32>(nm::screen_14_rows());
    s32 i = 0;
    s32 allowed = 0;
    if (skip_count > 0) {
        while (i < 0x17 && allowed < skip_count) {
            if (native::ovl_mask_bit_allowed(0, i) != 0) {
                allowed += 1;
            }
            i += 1;
        }
        allowed = 0;
    }
    while (i < 0x17 && allowed < 6) {
        if (native::ovl_mask_bit_allowed(0, i) != 0) {
            nm::view::MenuRowView(row).label() = (s16)(i + 0x7B00);
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0);
            row += 0x88;
            allowed += 1;
        }
        i += 1;
    }
    while (allowed < 6) {
        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 1);
        row += 0x88;
        allowed += 1;
    }
    s32 total = 0;
    for (s32 j = 0; j < 0x17; ++j) {
        if (native::ovl_mask_bit_allowed(0, j) != 0) {
            total += 1;
        }
    }
    return (s32)(total);
}

// func_80005248 (read_gb_cart_ram)
// Reads Game Boy cartridge RAM through the Transfer Pak into `buffer`: opens the pak, enables cart
// RAM, reads and checks the status. Returns 0 on success or an error code.
s32 ama_read_gb_cart_ram(s32 _a_channel, s32 _a_buffer, s32 _a_address, s32 _a_size) {
    s32 channel = (s32)_a_channel;
    s32 buffer = (s32)_a_buffer;
    s32 address = (s32)_a_address;
    s32 size = (s32)_a_size;

    if (buffer == 0 || channel < 0 || channel >= 4) {
        return 0x80;
    }
    s32 result = 0x80;
    if (native::core_gb_ram_range_ok(address, size) == 1) {
        result = native::sls_open_transfer_pak(channel);
        if (result == 0) {
            s32 r = native::core_enable_gb_cart_ram();
            nm::transfer_pak_result() = r;
            if (r != 0) {
                result |= 8;
            } else {
                r = native::gcf_gb_pak_read_write(P<void>(nm::addr::gb_pak_pfs), 0, address & 0xFFFF, buffer, size & 0xFFFF);
                nm::transfer_pak_result() = r;
                if (r != 0) {
                    result |= 8;
                } else {
                    r = native::gam_gb_pak_get_status(P<void>(nm::addr::gb_pak_pfs), P<u8>(nm::addr::transfer_pak_status));
                    nm::transfer_pak_result() = r;
                    if (r != 0) {
                        result |= 8;
                    } else if (!(nm::transfer_pak_status() & 1)) {
                        result = 0x10;
                    }
                }
            }
        }
        native::misc_close_transfer_pak();
    }
    return static_cast<s32>(result);
}

// func_801125E8 (draw_intro_static_tiles)
// Draws the intro's TV-static effect: tiles the screen with the noise picture, giving every tile a
// random texture offset.
void ama_draw_intro_static_tiles(P<P<void>> _a_list) {
    u32 list_ptr = (u32)_a_list.a;
    u32 cur = *P<u32>(list_ptr);
    if (native::htm_load_picture_file_texture_wrapped_dl(cur, 0xF3, 0, 0, 6, 6) != 0) {
        u32 g = cur;
        nm::view::GfxView(g)[0].w0() = (s32)0xE3000C00;
        nm::view::GfxView(g)[0].w1() = 0;
        nm::view::GfxView(g)[1].w0() = (s32)0xFCFFFFFF;
        nm::view::GfxView(g)[1].w1() = (s32)0xFFFCF279;
        cur = g + 16;

        s32 y_hi = 0xF0;
        for (s32 top = 0; top < 0xF0; top += 0x3C, y_hi += 0xF0) {
            for (s32 left = 0; left < 0x1E0; left += 0x50) {
                s32 right = left + 0x50;
                u32 q = cur;
                nm::view::GfxView(q)[0].w0() = (((right * 4) & 0xFFF) << 12) | (y_hi & 0xFFF) | (s32)0xE4000000;
                nm::view::GfxView(q)[0].w1() = (((left * 4) & 0xFFF) << 12) | ((top * 4) & 0xFFF);
                nm::view::GfxView(q)[1].w0() = (s32)0xE1000000;

                s32 r1 = native::math_next_random();
                s32 r2 = native::math_next_random();
                s32 m1 = r1 - (((r1 < 0 ? r1 + 0x3F : r1) >> 6) << 6);
                s32 m2 = r2 - (((r2 < 0 ? r2 + 0x3F : r2) >> 6) << 6);
                nm::view::GfxView(q)[1].w1() = (m1 << 21) | ((m2 << 5) & 0xFFFF);
                nm::view::GfxView(q)[2].w0() = (s32)0xF1000000;
                nm::view::GfxView(q)[2].w1() = 0x04000400;
                cur = q + 24;
            }
        }
    }
    *P<u32>(list_ptr) = cur;
}

// func_8011F2D0 (wrestler_state_126_walk_to_ring_to_climb)
// Wrestler state 126: outside the ring, drops any held object, picks the side opposite his position
// and walks to the ring to climb in (changing to state 0x6F on arrival).
void ama_wrestler_state_126_walk_to_ring_to_climb(P<void> _a_step) {
    u32 step = (u32)_a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(man).flags_80() = (u16)(nm::view::WrestlerView(man).flags_80() | 1);
    man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase == 0) {
        native::cfg_release_held_object((s32)man, 0);
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        f32 x = nm::view::WrestlerView(cur).x();
        f32 z = nm::view::WrestlerView(cur).z();
        s32 ang = native::math_angle_of_vector(x, z);
        s32 opp = native::sh_opposite_direction_index(ang);
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).corner() = (s16)opp;
        u32 cur2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(cur2).phase() + 1;
        nm::view::WrestlerView(cur2).phase() = next_phase;
        return;
    }
    if (phase != 1) {
        return;
    }
    native::pmc_turn_toward((s32)man, nm::view::WrestlerView(man).travel_angle(), 0x155, 0x200);
    u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 corner = (s32)nm::view::WrestlerView(cur).corner();
    s32 dpad = (s32)*P<u16>(nm::addr::direction_stick_bits + (u32)(corner * 2));
    s32 res = native::gla_walk_by_stick((s32)step, dpad, 2) & 0xFFFF;
    if (res != 0) {
        native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x6F);
    }
}

// func_8013D8BC (try_turn_apron_corner)
// On the apron: after the stick has been held along the apron for nine frames with the way clear and
// nobody already rounding that corner, starts walking around the corner post. Returns 1 if started.
s32 ama_try_turn_apron_corner(P<void> _a_step) {
    s32 count_in_gp = nm_slot_count();
    u32 step = (u32)_a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);

    if (!(nm::view::WrestlerView(man).area_bits() & 2)) {
        nm::view::WrestlerView(man).apron_turn_steps() = 0;
        return (s32)(0);
    }
    s32 dir = native::ctrl_apron_stick_direction((s32)man, (s32)nm::view::WrestlerView(man).apron_stick_bits());
    if (dir == 0 || !(nm::view::WrestlerView(man).apron_stick_bits() & nm::view::StepContextView(step).controls_held())
        || native::phys_apron_walk_not_blocked((s32)man) == 0) {
        nm::view::WrestlerView(man).apron_turn_steps() = 0;
        return (s32)(0);
    }
    s32 steps = nm::view::WrestlerView(man).apron_turn_steps() + 1;
    nm::view::WrestlerView(man).apron_turn_steps() = steps;
    if (steps < 9) {
        return (s32)(0);
    }
    s32 zone = nm::view::WrestlerView(man).zone_index();
    if (dir == 1) {
        zone = (zone - 1) & 3;
    }
    for (s32 i = 0; i < count_in_gp; ++i) {
        u32 w = nm::addr::wrestler_records + (u32)(i * 0x358);
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 && nm::view::WrestlerView(w).state() == 2 && (s32)nm::view::WrestlerView(w).corner() == zone) {
            return (s32)(0);
        }
    }
    u16 f = (u16)(nm::view::WrestlerView(man).flags_8a() & 0xFFFB);
    if (dir == 1) f = (u16)(f | 4);
    nm::view::WrestlerView(man).flags_8a() = f;
    nm::view::WrestlerView(man).corner() = (s16)zone;
    nm::view::WrestlerView(man).apron_turn_steps() = 0;
    native::wh_change_state((s32)man, 2);
    return (s32)(1);
}

// func_801425D4 (step_widget_dissolve)
// Menu widget "dissolve" effect: stretches and drops the widget while randomly knocking out pixels of
// its picture, and ends the effect once the fall speed passes its limit.
void ama_step_widget_dissolve(P<void> _a_widget) {
    u32 w = (u32)_a_widget.a;
    nm::view::WidgetView(w).scale_x() = nm::view::WidgetView(w).scale_x() + nm::view::WidgetView(w).scale_step_x();
    nm::view::WidgetView(w).y() = nm::view::WidgetView(w).y() + nm::view::WidgetView(w).step_y();
    nm::view::WidgetView(w).scale_y() = nm::view::WidgetView(w).scale_y() + nm::view::WidgetView(w).scale_step_y();
    f32 next_sy = nm::view::WidgetView(w).step_y() + 0.1f;
    nm::view::WidgetView(w).step_y() = next_sy;
    if (next_sy > 2.0f) {
        nm::view::WidgetView(w).mode() = (s8)0x80;
        nm::view::WidgetView(w).effects() = nm::view::WidgetView(w).effects() & ~0x40;
        return;
    }
    u32 pic = static_cast<u32>(P<void>(nm::view::WidgetView(w).picture()).a);
    if (pic != 0) {
        s32 bw = (s32)nm::view::SmallPictureHeaderView(pic).width_minus1();
        s32 bh = (s32)nm::view::SmallPictureHeaderView(pic).height_minus1();
        u32 px = pic + 8;
        for (s32 i = 0; i <= bh; ++i) {
            for (s32 j = 0; j <= (bw >> 1); ++j) {
                s32 r1 = native::math_next_random();
                if (r1 == (r1 / 5) * 5) {
                    *P<u8>(px) = (u8)(*P<u8>(px) & 0xF);
                }
                s32 r2 = native::math_next_random();
                if (r2 == (r2 / 5) * 5) {
                    *P<u8>(px) = (u8)(*P<u8>(px) & 0xF0);
                }
                px += 1;
            }
        }
    }
}

// func_8002B3A0 (run_audio_task)
// Builds an audio task message from the task's data pointers, sends it to the scheduler's audio queue
// and waits for the reply.
void ama_run_audio_task(recomp_context* ctx, P<void> _a_task) {
    u32 task = (u32)_a_task.a;
    LiftFrame frame(ctx, 0xA0);
    u32 sp = frame.at(0x10);
    u32 mgr = nm::ref<u32>(nm::addr::audio_manager);

    nm::view::WrestlerView(sp).link_slot() = 0;
    nm::view::WrestlerView(sp).target_slot() = 2;
    nm::view::WrestlerView(sp).last_hopped() = 2;
    nm::view::WrestlerView(sp).state() = 0;
    nm::view::WrestlerView(sp).phase() = (s32)nm::addr::rsp_boot_code;
    nm::view::WrestlerView(sp).prev_state() = 0xD0;
    nm::view::WrestlerView(sp).prev_phase() = nm::view::Quad4iView(task).w2();
    nm::view::WrestlerView(sp).travel_angle() = 0x1000;
    nm::view::WrestlerView(sp).run_heading() = nm::view::Quad4iView(task).w3();
    nm::view::WrestlerView(sp).wanted_facing() = 0x800;
    nm::view::WrestlerView(sp).team_partner_slot() = 0;
    nm::view::WrestlerView(sp).team_man_slot() = 0;
    nm::view::WrestlerView(sp).move_tally_index() = 0;
    nm::view::WrestlerView(sp).ladder() = 0;
    nm::view::WrestlerView(sp).side() = nm::view::Quad4iView(task).w0();
    nm::view::WrestlerView(sp).contact_44() = nm::view::Quad4iView(task).w1();
    nm::view::WrestlerView(sp).rung() = 0;
    nm::view::WrestlerView(sp).apron_turn_steps() = 0;
    nm::view::WrestlerView(sp).dive_target() = (s32)(mgr + 0x30);
    nm::view::WrestlerView(sp).out_of_place_count() = frame.at(0x78);

    s32 aq = native::aud_scheduler_audio_queue();
    native::os_send_mesg(aq, (s32)sp, 1);
    u32 mgr2 = nm::ref<u32>(nm::addr::audio_manager);
    native::os_recv_mesg((s32)(mgr2 + 0x30), 0, 1);
}

// func_80032A10 (al_main_bus_pull)
// Audio main bus: clears the output buffers, pulls samples from every source and mixes each into the
// bus. Returns the next command pointer.
s32 ama_al_main_bus_pull_host(P<void> _a_bus, s16& outp, s32 _a_count, s32 _a_offset, s32 _a_commands) {
    u32 bus = (u32)_a_bus.a;
    s32 count = (s32)_a_count;
    s32 offset = (s32)_a_offset;
    u32 cmds = _a_commands;

    s32 count_bytes = count * 2;
    nm::view::GfxView(cmds)[0].w0() = 0x02000440;
    nm::view::GfxView(cmds)[0].w1() = count_bytes;
    nm::view::GfxView(cmds)[1].w0() = 0x02000580;
    nm::view::GfxView(cmds)[1].w1() = count_bytes;
    u32 cmd = cmds + 16;

    s32 nsrc = nm::view::NAuxBusView(bus).source_count();
    u32 src_arr = nm::view::NAuxBusView(bus).sources_u();
    for (s32 i = 0; i < nsrc; ++i) {
        u32 src = *P<u32>(src_arr + (u32)(i * 4));
        u32 pull_fn = static_cast<u32>(nm::view::ALFilterView(src).handler());
        u32 cur = static_cast<u32>(native::dispatch_al_filter_pull_host(pull_fn, P<void>(src), outp, count, offset, static_cast<s32>(cmd)));
        nm::view::GfxView(cur)[0].w0() = 0x08000000;
        nm::view::GfxView(cur)[0].w1() = count_bytes & 0xFFFF;
        nm::view::GfxView(cur)[1].w0() = 0x0C007FFF;
        nm::view::GfxView(cur)[1].w1() = 0x06C00440;
        nm::view::GfxView(cur)[2].w0() = 0x0C007FFF;
        nm::view::GfxView(cur)[2].w1() = 0x08000580;
        cmd = cur + 24;
        nsrc = nm::view::NAuxBusView(bus).source_count();
    }
    return static_cast<s32>(cmd);
}

s32 ama_al_main_bus_pull(P<void> _a_bus, s32 _a_out, s32 _a_count, s32 _a_offset, s32 _a_commands) {
    s16 outp = (_a_out != 0) ? *P<s16>(static_cast<u32>(_a_out)) : 0;
    s32 res = ama_al_main_bus_pull_host(_a_bus, outp, _a_count, _a_offset, _a_commands);
    if (_a_out != 0) {
        *P<s16>(static_cast<u32>(_a_out)) = outp;
    }
    return res;
}

// func_800DB0D0 (set_quad_screen_and_texture)
// Appends the commands that set the screen positions and texture coordinates of four existing vertices
// (starting at `first`) and draw them as a quad.
void ama_set_quad_screen_and_texture(P<P<s32>> _a_display_list, s32 _a_first, s32 _a_left, s32 _a_top, s32 _a_right, s32 _a_bottom, s32 _a_s0, s32 _a_t0, s32 _a_s1, s32 _a_t1) {
    u32 dl_ptr = (u32)_a_display_list.a;
    s32 first = (s32)_a_first;
    s32 left = (s32)_a_left;
    s32 top = (s32)_a_top;
    s32 right = (s32)_a_right;
    s32 bottom = (s32)_a_bottom;
    s32 s0 = (s32)_a_s0;
    s32 t0 = (s32)_a_t0;
    s32 s1 = (s32)_a_s1;
    s32 t1 = (s32)_a_t1;

    u32 g = *P<u32>(dl_ptr);
    u32 v0 = (u32)(first * 2) & 0xFFFF;
    u32 v1 = (u32)((first + 1) * 2) & 0xFFFF;
    u32 v2 = (u32)((first + 2) * 2) & 0xFFFF;
    u32 v3 = (u32)((first + 3) * 2) & 0xFFFF;

    u32 y_top = ((u32)(top << 18)) >> 16;
    u32 y_bot = ((u32)(bottom << 18)) >> 16;
    u32 x_l = (u32)(left << 18);
    u32 x_r = (u32)(right << 18);
    u32 st_t0 = ((u32)(t0 << 21)) >> 16;
    u32 st_t1 = ((u32)(t1 << 21)) >> 16;
    u32 st_s0 = (u32)(s0 << 21);
    u32 st_s1 = (u32)(s1 << 21);

    nm::view::GfxView(g)[0].w0() = (s32)(v0 | 0x02180000U);
    nm::view::GfxView(g)[0].w1() = (s32)(y_top | x_l);
    nm::view::GfxView(g)[1].w0() = (s32)(v1 | 0x02180000U);
    nm::view::GfxView(g)[1].w1() = (s32)(y_top | x_r);
    nm::view::GfxView(g)[2].w0() = (s32)(v2 | 0x02180000U);
    nm::view::GfxView(g)[2].w1() = (s32)(y_bot | x_l);
    nm::view::GfxView(g)[3].w0() = (s32)(v3 | 0x02180000U);
    nm::view::GfxView(g)[3].w1() = (s32)(y_bot | x_r);

    nm::view::GfxView(g)[4].w0() = (s32)(v0 | 0x02140000U);
    nm::view::GfxView(g)[4].w1() = (s32)(st_t0 | st_s0);
    nm::view::GfxView(g)[5].w0() = (s32)(v1 | 0x02140000U);
    nm::view::GfxView(g)[5].w1() = (s32)(st_t0 | st_s1);
    nm::view::GfxView(g)[6].w0() = (s32)(v2 | 0x02140000U);
    nm::view::GfxView(g)[6].w1() = (s32)(st_t1 | st_s0);
    nm::view::GfxView(g)[7].w0() = (s32)(v3 | 0x02140000U);
    nm::view::GfxView(g)[7].w1() = (s32)(st_t1 | st_s1);

    u32 b0 = (v0 & 0xFF) << 16;
    u32 b3 = v3 & 0xFF;
    nm::view::GfxView(g)[8].w0() = (s32)(b0 | ((v1 & 0xFF) << 8) | b3 | 0x07000000U);
    nm::view::GfxView(g)[8].w1() = (s32)(b0 | (b3 << 8) | (v2 & 0xFF));
    *P<u32>(dl_ptr) = g + 0x48;
}

// func_800F6B20 (ai_try_dive_over_ropes)
// CPU opponent: tries a dive over the ropes at a target outside the ring - plan 0x40, 0x3F or 0x3E
// depending on the kind - when the wrestler has that dive and the target is down or otherwise
// suitable. Returns 1 if a plan was set.
s32 ama_ai_try_dive_over_ropes(s32 _a_kind) {
    s32 kind = (s32)_a_kind;
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10)
        && (nm::match_scene_bits() & 1)
        && nm::taking_part_count() < 4) {
        return (s32)(0);
    }
    f64 lim230 = nm::f64_230();
    f32 ax = native::misc_abs_float(nm::ai_target_x());
    if (!((f64)ax < lim230)) {
        f32 az = native::misc_abs_float(nm::ai_target_z());
        if (!((f64)az < lim230)) {
            return (s32)(0);
        }
    }
    if (!((f64)nm::ai_target_z() < nm::f64_530_3())) {
        return (s32)(0);
    }
    if (kind == 2) {
        if (nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x800) {
            native::ai_set_plan(0x40);
            return (s32)(1);
        }
        return (s32)(0);
    }
    if (kind == 0) {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        if ((nm::view::AiRecordView(rec).target_down_time() >= 0x1F || nm::view::AiRecordView(rec).target_situation() == 1)
            && (nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x400)) {
            if (nm::view::AiRecordView(rec).target_situation() != 0xF || !(*P<s32>(static_cast<u32>(nm::view::AiRecordView(rec).move_list()) + 0x2588) & 0x02000000)) {
                native::ai_set_plan(0x3F);
                return (s32)(1);
            }
        }
        return (s32)(0);
    }
    if (kind == 1) {
        u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
        if ((nm::view::AiRecordView(rec).target_down_time() >= 0x1F || nm::view::AiRecordView(rec).target_situation() == 1)
            && (nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x200)) {
            if (nm::view::AiRecordView(rec).target_situation() != 0xF || !(*P<s32>(static_cast<u32>(nm::view::AiRecordView(rec).move_list()) + 0x2564) & 0x02000000)) {
                native::ai_set_plan(0x3E);
                return (s32)(1);
            }
        }
    }
    return (s32)(0);
}

// func_80028B6C (channel_envelope_step)
// Steps a sound channel's volume envelope through attack, decay, sustain and release, computing the
// current level from the elapsed time.
void ama_channel_envelope_step(P<void> _a_channel) {
    u32 ch = (u32)_a_channel.a;
    if ((nm::view::SoundChannelView(ch).release_time() - nm::view::SoundChannelView(ch).clock()) < 0 && nm::view::SoundChannelView(ch).envelope_stage() < 4U) {
        u8 lvl = nm::view::SoundChannelView(ch).envelope_level();
        nm::view::SoundChannelView(ch).envelope_stage() = 4;
        nm::view::SoundChannelView(ch).envelope_counter() = 1;
        nm::view::SoundChannelView(ch).release_level() = lvl;
    }
    u8 stage = nm::view::SoundChannelView(ch).envelope_stage();
    nm::view::SoundChannelView(ch).envelope_counter() = nm::view::SoundChannelView(ch).envelope_time_scale();
    if (stage == 1) {
        u32 dt = (((u32)(nm::view::SoundChannelView(ch).clock() - nm::view::SoundChannelView(ch).note_start()) >> 8) * (u32)nm::view::SoundChannelView(ch).time_scale()) >> 10;
        if ((s32)dt < (s32)nm::view::SoundChannelView(ch).attack_frames()) {
            f32 d = nm::view::SoundChannelView(ch).attack_rate() * (f32)(s32)dt;
            nm::view::SoundChannelView(ch).envelope_level() = (u8)((s32)nm::view::SoundChannelView(ch).envelope_start() + LIFT_TRUNC_W_S(d));
            return;
        }
        nm::view::SoundChannelView(ch).envelope_stage() = (u8)(stage + 1);
        nm::view::SoundChannelView(ch).envelope_level() = nm::view::SoundChannelView(ch).envelope_peak();
    } else if (stage == 2) {
        s32 dt = (s32)((((u32)(nm::view::SoundChannelView(ch).clock() - nm::view::SoundChannelView(ch).note_start()) >> 8) * (u32)nm::view::SoundChannelView(ch).time_scale()) >> 10)
               - (s32)nm::view::SoundChannelView(ch).attack_frames();
        if (dt >= (s32)nm::view::SoundChannelView(ch).decay_frames()) {
            nm::view::SoundChannelView(ch).envelope_stage() = (u8)(stage + 1);
            nm::view::SoundChannelView(ch).envelope_level() = nm::view::SoundChannelView(ch).envelope_sustain();
            return;
        }
        f32 d = nm::view::SoundChannelView(ch).decay_rate() * (f32)dt;
        nm::view::SoundChannelView(ch).envelope_level() = (u8)((s32)nm::view::SoundChannelView(ch).envelope_peak() + LIFT_TRUNC_W_S(d));
    } else if (stage == 4) {
        u32 dt = (((u32)(nm::view::SoundChannelView(ch).clock() - nm::view::SoundChannelView(ch).release_time()) >> 8) * (u32)nm::view::SoundChannelView(ch).time_scale()) >> 10;
        if ((s32)dt >= (s32)nm::view::SoundChannelView(ch).release_frames()) {
            nm::view::SoundChannelView(ch).envelope_stage() = (u8)(stage + 1);
            nm::view::SoundChannelView(ch).envelope_level() = 0;
        } else {
            f32 rrate = nm::view::SoundChannelView(ch).release_rate();
            s32 rlvl = (s32)nm::view::SoundChannelView(ch).release_level();
            nm::view::SoundChannelView(ch).envelope_level() = (u8)(rlvl - LIFT_TRUNC_W_S(rrate * (f32)(s32)dt * (f32)rlvl));
        }
    }
}

// func_800DE1E0 (draw_previous_frame_backdrop)
// Draws the previous frame's picture as a backdrop (optionally blended with the fade level, and shrunk
// by a border), then links the shared scene display list.
void ama_draw_previous_frame_backdrop(P<P<void>> _a_display_list, s32 _a_blend) {
    u32 dl_ptr = (u32)_a_display_list.a;
    s32 blend = (s32)_a_blend;

    u32 g = *P<u32>(dl_ptr);
    nm::view::GfxView(g)[0].w0() = (s32)0xDE000000;
    nm::view::GfxView(g)[0].w1() = 0xF36C8;
    nm::view::GfxView(g)[1].w0() = (s32)0xE3001201;
    nm::view::GfxView(g)[1].w1() = 0;
    nm::view::GfxView(g)[2].w0() = (s32)0xE3001001;
    nm::view::GfxView(g)[2].w1() = 0;
    nm::view::GfxView(g)[3].w0() = (s32)0xFC119623;
    nm::view::GfxView(g)[3].w1() = (s32)0xFF2FFFFF;
    u32 fade = (u32)nm::scene_fade_level_byte();
    if (blend != 0) {
        nm::view::GfxView(g)[4].w0() = (s32)0xE200001C;
        nm::view::GfxView(g)[4].w1() = 0x442048;
        nm::view::GfxView(g)[5].w0() = (s32)0xFA000000;
        nm::view::GfxView(g)[5].w1() = (s32)((fade << 24) | (fade << 16) | (fade << 8) | 0xFFU);
    } else {
        nm::view::GfxView(g)[4].w0() = (s32)0xE200001C;
        nm::view::GfxView(g)[4].w1() = 0x4041C8;
        nm::view::GfxView(g)[5].w0() = (s32)0xFA000000;
        nm::view::GfxView(g)[5].w1() = (s32)(fade | ~0xFFU);
    }
    u32 gfx = g + 0x30u;

    s32 border = nm::backdrop_border();
    u32 g2 = gfx;
    s32 img = nm::previous_frame_image();
    gfx = g2 + 8u;
    nm::view::GfxView(g2).w0() = (s32)0xE3000C00;
    if (border == 0) {
        nm::view::GfxView(g2).w1() = 0;
        native::htm_draw_image_in_tiles_dl(gfx, img, 2, 0, 0, 0x1E0, 0xF0, 0x1E0, 0xF0);
    } else {
        nm::view::GfxView(g2).w1() = 0x80000;
        native::rom_draw_image_in_tiles_scaled_dl(gfx, img, 2, border, border, 0x1E0, 0xF0, 0x1E0 - border * 2, 0xF0 - border * 2, 0x1E0);
    }
    u32 g3 = gfx;
    nm::view::GfxView(g3)[0].w0() = (s32)0xE3001201;
    nm::view::GfxView(g3)[0].w1() = 0x2000;
    nm::view::GfxView(g3)[1].w0() = (s32)0xDE000000;
    nm::view::GfxView(g3)[1].w1() = (s32)nm::addr::scene_shared_display_list;
    nm::view::GfxView(g3)[2].w0() = (s32)0xDF000000;
    nm::view::GfxView(g3)[2].w1() = 0;
    *P<u32>(dl_ptr) = g3 + 0x18u;
}

// func_8010869C (set_row_object_bounds)
// Computes the bounding box of a menu row's style points and stores its corners in the row's draw
// object.
void ama_set_row_object_bounds(P<void> _a_row, P<void> _a_object) {
    u32 row = (u32)_a_row.a;
    u32 obj = (u32)_a_object.a;

    u32 style = static_cast<u32>(P<void>(nm::view::MenuRowView(row).style()).a);
    u32 pts = nm::view::WidgetStyleView(style).points();
    s32 min_x = (s32)nm::view::RowStylePointView(pts)[0].x();
    s32 max_x = min_x;
    s32 min_y = (s32)nm::view::RowStylePointView(pts)[0].y();
    s32 max_y = min_y;

    s32 count = (s32)nm::view::WidgetStyleView(style).count();
    for (s32 i = 1; i < count; ++i) {
        u32 p = pts + (u32)(i * 8);
        s32 x = (s32)nm::view::RowStylePointView(p)[0].x();
        s32 y = (s32)nm::view::RowStylePointView(p)[0].y();
        if (x < min_x) min_x = x;
        if (max_x < x) max_x = x;
        if (y < min_y) min_y = y;
        if (max_y < y) max_y = y;
        count = (s32)nm::view::RowStyleView(nm::view::MenuRowView(row).style()).count();
    }
    native::mem_zero_bytes((s32)(obj + 0xE0), 0x40);
    nm::view::RowStylePointView(obj)[28].x() = (s16)min_x;    nm::view::RowStylePointView(obj)[32].x() = (s16)min_x;    nm::view::RowStylePointView(obj)[30].x() = (s16)max_x;    nm::view::RowStylePointView(obj)[34].x() = (s16)max_x;    nm::view::RowStylePointView(obj)[28].y() = (s16)min_y;    nm::view::RowStylePointView(obj)[30].y() = (s16)min_y;    nm::view::RowStylePointView(obj)[32].y() = (s16)max_y;    nm::view::RowStylePointView(obj)[34].y() = (s16)max_y;}

// func_8003EC40 (pfs_corrupted_init)
// Controller pak: builds the cross-bank reference bitmap used by the file-system check by scanning
// every bank's inode table for entries that point into another bank.
s32 ama_pfs_corrupted_init(P<void> _a_pfs, P<void> _a_cache) {
    u32 pfs = (u32)_a_pfs.a;
    u32 cache = (u32)_a_cache.a;

    for (s32 i = 0xFF; i >= 0; --i) {
        *P<s8>(cache + 0x101 + (u32)i) = 0;
    }
    nm::view::PfsCacheHeaderView(cache).b100_s() = (s8)0xFF;

    u8 banks = nm::view::OSPfsView(pfs).banks();
    if (banks == 0) {
        return (s32)(0);
    }
    u8 inode[0x100]{};
    for (u32 b = 0; b < (u32)banks; ++b) {
        s32 start_pg = (b == 0) ? nm::view::OSPfsView(pfs).inode_start_page() : 1;
        s32 err = native::maf_pfs_rw_inode_host(P<void>(pfs), inode, 0, b);
        if (err != 0 && err != 3) {
            return (s32)(err);
        }
        s32 inode_start = nm::view::OSPfsView(pfs).inode_start_page();
        for (s32 pg = start_pg; pg < 0x80; ++pg) {
            u32 entry = ((u32)inode[pg * 2] << 8) | (u32)inode[pg * 2 + 1];
            if ((s32)entry >= inode_start) {
                u32 target_bank = entry >> 8;
                if (target_bank != b) {
                    u32 off = ((entry & 0x7F) >> 2) + ((target_bank & 7) << 5);
                    *P<u8>(cache + 0x101 + off) = (u8)(*P<u8>(cache + 0x101 + off) | (1U << (b & 7)));
                }
            }
        }
        banks = nm::view::OSPfsView(pfs).banks();
    }
    return (s32)(0);
}

// func_800DC260 (build_hud_quad_part)
// Builds a four-point, two-triangle model part for a HUD quad, with render-mode commands that depend
// on `mode`.
void ama_build_hud_quad_part(s32 _a_part, s32 _a_mode) {
    u32 part = (u32)_a_part;
    u32 mode = (u32)_a_mode & 0xFFFF;

    native::mem_clear_part((s32)part);
    nm::view::ModelPartView(part).loaded() = 1;
    nm::view::ModelPartView(part).point_count() = 4;
    nm::view::ModelPartView(part).triangle_count() = 2;
    native::gta_allocate_part_buffers((s32)part, (s32)nm::view::ModelPartView(part).point_count(), 0x18, 0x18);

    u32 g = static_cast<u32>(nm::view::ModelPartView(part).triangle_commands());
    if (mode != 0) {
        if (mode == 2) {
            nm::view::GfxView(g)[0].w0() = (s32)0xE3001001;
            nm::view::GfxView(g)[0].w1() = 0xC000;
        } else {
            nm::view::GfxView(g)[0].w0() = (s32)0xE3001201;
            nm::view::GfxView(g)[0].w1() = 0;
        }
        g += 8;
    }
    nm::view::GfxView(g)[0].w0() = (s32)0xD9DFFFFF;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = 0x01004008;
    nm::view::GfxView(g)[1].w1() = native::os_virtual_to_physical(nm::view::ModelPartView(part).points());
    nm::view::GfxView(g)[2].w0() = 0x06000204;
    nm::view::GfxView(g)[2].w1() = 0x00040206;
    nm::view::GfxView(g)[3].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[3].w1() = 0;
    nm::view::GfxView(g)[4].w0() = (s32)0xD9FFFFFF;
    nm::view::GfxView(g)[4].w1() = 0x200000;
    g += 0x28;
    if (mode != 0) {
        if (mode == 2) {
            nm::view::GfxView(g)[0].w0() = (s32)0xE3001001;
            nm::view::GfxView(g)[0].w1() = 0x8000;
        } else {
            nm::view::GfxView(g)[0].w0() = (s32)0xE3001201;
            nm::view::GfxView(g)[0].w1() = 0x2000;
        }
        g += 8;
    }
    nm::view::GfxView(g)[0].w0() = (s32)0xDF000000;
    nm::view::GfxView(g)[0].w1() = 0;
    native::chs_write_hud_quad_list_head((s32)part);
}

// func_800EFE90 (wrestler_state_206_pulled_off_cage)
// Wrestler state 206 (pulled off the cage): plays the fall animation, eases his height down over
// twelve frames, puts him back in the ring area once the animation passes its mark and handles the
// animation end.
void ama_wrestler_state_206_pulled_off_cage(P<void> _a_step) {
    u32 step = (u32)_a_step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    if (phase == 0) {
        native::ama_start_animation((s32)man, 0x3233, 0xE);
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(cur).flight_frames() = 0xC;
        cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(cur).zone_override() = (nm::view::WrestlerView(cur).zone_index() & 1) ? (s32)nm::addr::dive_zone_override_sides_b : (s32)nm::addr::dive_zone_override_sides_a;
        cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(cur).phase() + 1;
        nm::view::WrestlerView(cur).phase() = next_phase;
        return;
    }
    if (phase != 1) {
        return;
    }
    s16 ff = nm::view::WrestlerView(man).flight_frames();
    if (ff > 0) {
        f64 y = (f64)nm::view::WrestlerView(man).y();
        nm::view::WrestlerView(man).y() = (f32)(y + ((nm::f64_308() - y) / (f64)ff));
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(cur).flight_frames() = (u16)(static_cast<u16>(nm::view::WrestlerView(cur).flight_frames()) - 1);
    }
    u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if ((s32)nm::view::WrestlerView(cur).anim_byte_2f9() < (s32)nm::view::WrestlerView(cur).anim_frame()) {
        nm::view::WrestlerView(cur).area_bits() = 1;
        native::eng_push_out_of_walls((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000, 0, 0xFFFFE);
    }
    native::maf_on_animation_ending((s32)step, 0x266);
}

// func_8010051C (ai_plan_21_l_stance_against_grapple)
// CPU plan 0x15: holds the block button against an incoming grapple and, once back in a neutral
// situation at close range, may follow with a counter plan chosen by skill and position.
void ama_ai_plan_21_l_stance_against_grapple(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();
    if (pstep == 0) {
        nm::view::AiRecordView(rec).buttons_held() = 0x20;
        s32 next = nm::view::AiRecordView(rec).plan_step() + 1;
        nm::view::AiRecordView(rec).plan_step() = next;
        return;
    }
    if (pstep != 1) {
        return;
    }
    s32 sit = nm::view::AiRecordView(rec).own_situation();
    if (sit != 1) {
        if (sit != 0xE) {
            native::ai_set_plan(0);
        }
        return;
    }
    s32 plan = 0;
    if ((f64)nm::view::AiRecordView(rec).estimate_of_68() < nm::f64_130_25()) {
        if (native::core_chance_in_1000(nm::view::AiRecordView(rec).skill_chance()) != 0) {
            u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
            if (nm::view::AiRecordView(rec2).target_situation() == 0xB) {
                s32 ch = (nm::view::AiRecordView(rec2).place_bits() & 0x101) ? 0x1F4 : 0x3E8;
                if (native::core_chance_in_1000(ch) != 0) {
                    plan = 0x15;
                } else {
                    plan = (ch < 0x2EE) ? 0x2A : 0x2B;
                }
            }
        }
    }
    native::ai_set_plan(plan);
}

} // namespace native
