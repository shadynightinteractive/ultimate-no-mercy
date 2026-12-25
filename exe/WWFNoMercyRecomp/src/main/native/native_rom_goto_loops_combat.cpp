// native_rom_goto_loops_combat.cpp -- Clean native C++ combat states, AI planners,
// menu/widget/HUD helpers, audio filter parameter dispatch, and controller/pak I/O
// (Batch 92: 80 functions, prefix: glc_).
//
// Groups found in this file (functions are in original batch order, not grouped):
//   - wrestler state handlers (glc_wrestler_state_NNN_*): one step of a state per frame,
//     driven by the wrestler's `phase` counter
//   - AI planners and checks (glc_ai_*): choose the CPU's next plan from chance tables
//   - menu, widget, HUD and text helpers (number formatting, tabs, lists, VS card)
//   - model part, picture and morph-shape loading/freeing
//   - audio filter parameter handlers, the scheduler's audio thread, controller pak I/O
// Chances are out of 1000; pad bits follow the console controller layout.

#include <bit>
#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_belts.h"
#include "native_hiac.h"
#include "../crowd_brawl_layout.h"
#include <string>

bool arcade_defaults_title_native(int title_idx, uint16_t* holder_id, uint8_t* holder_cos,
                                  uint16_t* partner_id, uint8_t* partner_cos,
                                  std::string* holder_sid = nullptr, std::string* partner_sid = nullptr);

extern "C" {
void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSpTaskLoad_recomp(uint8_t* rdram, recomp_context* ctx);
void osSpTaskStartGo_recomp(uint8_t* rdram, recomp_context* ctx);
void osSpTaskYield_recomp(uint8_t* rdram, recomp_context* ctx);
void osSpTaskYielded_recomp(uint8_t* rdram, recomp_context* ctx);
// Original (recompiled) routines still called by address.

void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_80009594(uint8_t* rdram, recomp_context* ctx); // number_unit_suffix
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
void func_80143EF0(uint8_t* rdram, recomp_context* ctx); // build_symbol_text
}

namespace native {

namespace {
// Signed division with the original hardware's divide-by-zero result (1 for a
// negative numerator, otherwise -1) instead of a host crash.
inline s32 glc_safe_div(s32 a, s32 b) {
    if (b == 0) {
        return (a < 0) ? 1 : -1;
    }
    return (s32)((s64)a / (s64)b);
}

// Signed remainder; dividing by zero returns the numerator unchanged.
inline s32 glc_safe_rem(s32 a, s32 b) {
    if (b == 0) {
        return a;
    }
    return (s32)((s64)a % (s64)b);
}

// Shared lookup for the music and video lists stored in a page text file. n < 0
// writes just the total entry count to `out`. Otherwise finds the n-th entry whose
// id is NOT in the `unlocked` id list and writes its id byte followed by its name;
// an out-of-range n writes an error label.
inline s32 glc_music_or_video_entry_at(s32 file_id, s32 n, s32 out, s32 count, P<s16> unlocked) {
    u32 base = (u32)native::qcs_load_page_text_file(file_id);
    u8 total = nm::view::DataTableHeaderView(base).count_byte();
    if (n < 0) {
        *P<u8>(out) = total;
        return out;
    }
    if (n >= (s32)total) {
        native::eng_format_string(out, (s32)nm::addr::rom_label_error, 0, 0);
        return out;
    }
    u32 cur = base + 9;
    u32 selected = 0;
    s32 remaining = n + 1;
    while (remaining != 0) {
        selected = cur;
        u32 p = selected + 1;
        while (*P<u8>(p) != 0) {
            p += 1;
        }
        cur = p + 1;
        s32 entry_id = *P<u8>(selected);
        bool in_list = false;
        for (s32 i = 0; i < count; ++i) {
            if (*P<s16>(unlocked + (u32)(i * 2)) == entry_id) {
                in_list = true;
                break;
            }
        }
        if (!in_list) {
            remaining -= 1;
        }
    }
    u32 name_ptr = selected + 1;
    *P<u8>(out) = *P<u8>(selected);
    s32 len = native::str_length((s32)name_ptr);
    native::mem_copy_memory((s32)name_ptr, out + 1, len + 1);
    return out;
}
} // namespace

// func_801310C8 (bracket_row_input)
// Input for the tournament bracket's type row: left/C-left and right/C-right step
// the choice (wrapping within 2..4 when match type bit 1 is set, else 0..1);
// C-up/C-down run tournament page actions 0x648/0x649. Returns the resulting screen
// code, or -1 if nothing was pressed.
s32 glc_bracket_row_input(P<void> row) {
    u16 pad_repeat = nm::pad_repeat();
    s32 result_code = -1;
    if ((pad_repeat & 0x202u) != 0) {
        result_code = 0xA;
        nm::view::MenuRowView(row).choice() = (u8)(static_cast<u8>(nm::view::MenuRowView(row).choice()) - 1u);
    } else if ((pad_repeat & 0x101u) != 0) {
        result_code = 0xA;
        nm::view::MenuRowView(row).choice() = (u8)(static_cast<u8>(nm::view::MenuRowView(row).choice()) + 1u);
    } else if ((pad_repeat & 8u) != 0) {
        native::save_push_screen_history((s32)nm::menu_screen(), 0);
        result_code = native::gce_tournament_page_action(0x648);
    } else if ((pad_repeat & 4u) != 0) {
        native::save_push_screen_history((s32)nm::menu_screen(), 0);
        result_code = native::gce_tournament_page_action(0x649);
    }

    if (result_code >= 0) {
        s32 match_type = nm::match_type();
        nm::menu_sound() = 0x404;
        if ((match_type & 2) != 0) {
            if (nm::view::MenuRowView(row).choice() < 2) {
                nm::view::MenuRowView(row).choice() = 4u;
            }
            if (nm::view::MenuRowView(row).choice() >= 5) {
                nm::view::MenuRowView(row).choice() = 2u;
            }
        } else {
            if (nm::view::MenuRowView(row).choice() < 0) {
                nm::view::MenuRowView(row).choice() = 1u;
            }
            if (nm::view::MenuRowView(row).choice() >= 2) {
                nm::view::MenuRowView(row).choice() = 0u;
            }
        }
    }
    return result_code;
}

// func_800F7BFC (ai_react_to_target_up_top)
// AI: reacts to a target up on the turnbuckle who is targeting this wrestler.
// Starting from plan 0x37, a successful skill roll may pick another plan (0x31,
// 0x38, 0x2D, 0x56, 0x39, 0x3A or 0x2F) from personality and difficulty chance
// tables, the distance estimate, the target's corner and the AI wrestler's area.
void glc_ai_react_to_target_up_top(void) {
    u32 target = (u32)nm::ref<s32>(nm::addr::ai_target_now);
    u32 self = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    if (nm::view::WrestlerView(target).target_slot() != (s32)nm::view::WrestlerView(self).slot()) {
        return;
    }

    s32 plan = 0x37;
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
        if (nm::f64_380() < (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68()) {
            s32 chance = *P<s16>(nm::addr::ai_up_top_taunt_chances + (u32)(nm::ai_personality_2() * 2));
            plan = (native::core_chance_in_1000(chance) != 0) ? 0x31 : 0x37;
        } else {
            u32 tgt = (u32)nm::ref<s32>(nm::addr::ai_target_now);
            s32 up_top = 1;
            if (nm::view::WrestlerView(tgt).state() == 0xA) {
                up_top = ((nm::view::WrestlerView(tgt).turnbuckle_bits() & 0xBu) != 0) ? 1 : 0;
            }
            u32 own = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
            u16 area_bits = nm::view::WrestlerView(own).area_bits();
            plan = 0x38;
            if ((area_bits & 2u) == 0) {
                if ((nm::view::WrestlerView(own).control_flags() & 1u) != 0) {
                    s32 roll = native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance());
                    plan = (roll != 0) ? 0x2D : 0x56;
                } else {
                    u32 tgt2 = (u32)nm::ref<s32>(nm::addr::ai_target_now);
                    bool use_fallback = true;
                    if (nm::view::WrestlerView(tgt2).state() == 0xA && (area_bits & 1u) != 0) {
                        u32 ai_rec = (u32)nm::ref<s32>(nm::addr::ai_record_now);
                        f32 corner_dist = nm::view::AiRecordView(ai_rec).corner_distance_at(nm::view::WrestlerView(tgt2).corner());
                        if ((f64)corner_dist < nm::f64_200_6()) {
                            plan = 0x39;
                            use_fallback = false;
                        } else if (nm::view::WrestlerView(tgt2).phase() == 3) {
                            plan = 0x3A;
                            use_fallback = false;
                        }
                    }
                    if (use_fallback) {
                        plan = 0x56;
                        if (up_top != 0) {
                            s32 chance = *P<s16>(nm::addr::ai_up_top_timed_r_chances + (u32)(nm::ai_difficulty_index() * 2));
                            if (native::core_chance_in_1000(chance) != 0) {
                                plan = 0x2F;
                            }
                        }
                    }
                }
            }
        }
    }
    native::ai_set_plan(plan);
}

// func_8000D3F8 (free_part_meshes)
// Frees everything a model part loaded: the bone's display list, the part's vertex
// and command blocks (one combined block, or separate ones unless they belong to a
// shared pool), and its picture and palette. Does nothing if the part is not loaded.
void glc_free_part_meshes(P<void> bone, P<void> part) {
    if (nm::view::ModelPartView(part).loaded() == 0) {
        return;
    }
    nm::view::ModelPartView(part).loaded() = 0u;
    s32 display_list = nm::view::BoneView(bone).display_list();
    if (display_list != 0) {
        native::mem_heap_free(display_list);
        nm::view::BoneView(bone).display_list() = 0;
    }
    native::eng_give_bone_draw_object((s32)bone, 0);

    s32 part_block = nm::view::ModelPartView(part).block();
    if (part_block != 0) {
        native::mem_heap_free(part_block);
        nm::view::ModelPartView(part).block() = 0;
        nm::view::ModelPartView(part).points() = 0;
        nm::view::ModelPartView(part).commands() = 0;
        nm::view::ModelPartView(part).triangle_commands() = 0;
    } else {
        s32 part_points = nm::view::ModelPartView(part).points();
        if (part_points != 0) {
            if (nm::view::ModelPartView(part).pool() == 0) {
                native::mem_heap_free(part_points);
            }
            nm::view::ModelPartView(part).points() = 0;
        }
        s32 part_commands = nm::view::ModelPartView(part).commands();
        if (part_commands != 0) {
            if (nm::view::ModelPartView(part).pool() == 0) {
                native::mem_heap_free(part_commands);
            }
            nm::view::ModelPartView(part).commands() = 0;
        }
        s32 part_tri_cmds = nm::view::ModelPartView(part).triangle_commands();
        if (part_tri_cmds != 0) {
            if (nm::view::ModelPartView(part).pool() == 0) {
                native::mem_heap_free(part_tri_cmds);
            }
            nm::view::ModelPartView(part).triangle_commands() = 0;
        }
    }

    s32 part_picture = nm::view::ModelPartView(part).picture();
    if (part_picture != 0) {
        native::mem_heap_free(part_picture);
        nm::view::ModelPartView(part).picture() = 0;
    }
    s32 part_palette = nm::view::ModelPartView(part).palette();
    if (part_palette != 0) {
        native::mem_heap_free(part_palette);
        nm::view::ModelPartView(part).palette() = 0;
    }
}

// func_80018338 (update_rumble)
// Per-frame controller rumble service. With `stop` set, all rumble is reset once.
// Otherwise each of the four queue entries pulses its motor on and off using its
// own on/off frame counts until its pulse count runs out.
void glc_update_rumble(s32 stop) {
    s32 stop_s16 = (s32)(s16)stop;
    if (stop_s16 != 0) {
        if (nm::rumble_last_stop() != stop_s16) {
            native::wr_reset_all_rumble(1);
        }
    } else {
        for (s32 ch = 0; ch < 4; ++ch) {
            u32 offset = (u32)(ch * 4);
            u32 entry = nm::addr::rumble_queue + offset;
            u8 val = *P<u8>(entry);
            u8 low7 = val & 0x7Fu;
            if (low7 != 0) {
                s8 countdown = nm::view::RumbleEntryView(entry).b3();
                if (countdown <= 0) {
                    if ((val & 0x80u) != 0) {
                        *P<u8>(entry) = low7;
                        nm::view::RumbleEntryView(entry).b3() = (s8)*P<u8>(nm::addr::rumble_queue_off_frames + offset);
                        native::wr_stop_rumble(ch);
                        *P<s8>(entry) = (s8)(*P<u8>(entry) - 1u);
                    } else {
                        *P<u8>(entry) = (u8)(val | 0x80u);
                        nm::view::RumbleEntryView(entry).b3() = (s8)*P<u8>(nm::addr::rumble_queue_on_frames + offset);
                        native::wr_start_rumble(ch);
                    }
                } else {
                    nm::view::RumbleEntryView(entry).b3() = (s8)(countdown - 1);
                }
            }
        }
        native::sls_keep_ambient_sound_playing();
    }
    nm::rumble_last_stop() = (s16)stop;
}

// func_8010183C (ai_try_grapple_c_up_plan)
// AI: tries to start one of two grapple plans (0x66 or 0x67), depending on where
// the wrestler is standing, match rules, whether either man has control flag 0x10
// and personality chance tables. Returns 1 if a plan was set.
s32 glc_ai_try_grapple_c_up_plan(void) {
    u32 wrestler = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(wrestler).grab_flags() & 0x780) != 0) {
        return 0;
    }
    if ((nm::match_rules() & 0x400) != 0) {
        return 0;
    }

    // First location (place bit 0): plan 0x66.
    if ((nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 1u) != 0) {
        if (nm::f64_510() < (f64)nm::ai_own_z()) {
            return 0;
        }
        s32 chance = 0;
        u32 target = (u32)nm::ref<s32>(nm::addr::ai_target_now);
        if ((nm::view::WrestlerView(wrestler).control_flags() & 0x10u) == 0 && (nm::view::WrestlerView(target).control_flags() & 0x10u) == 0) {
            chance = 0x3E8;
        } else if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) == 0 &&
                   nm::time_limit() != 1) {
            s32 base_chance = *P<s16>(nm::addr::ai_grapple_c_up_ring_chances + (u32)(nm::ai_personality() * 2));
            chance = ((nm::match_rules() & 0x4000) != 0) ? (base_chance + 0x96) : base_chance;
        }
        if (native::core_chance_in_1000(chance) != 0) {
            native::ai_set_plan(0x66);
            return 1;
        }
    }

    // Second location (place bit 0x100, match area below 10): plan 0x67.
    if ((nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 0x100u) == 0) {
        return 0;
    }
    if (nm::match_area() >= 0xA) {
        return 0;
    }
    u32 own = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    u32 tgt = (u32)nm::ref<s32>(nm::addr::ai_target_now);
    if ((nm::view::WrestlerView(own).control_flags() & 0x10u) == 0 && (nm::view::WrestlerView(tgt).control_flags() & 0x10u) == 0) {
        return 0;
    }
    if (nm::ref<f64>(nm::addr::exhibition_match_type_labels) < (f64)nm::ai_own_z()) {
        return 0;
    }

    s32 chance2;
    if ((nm::match_rules() & 0x4000) != 0) {
        u16 raw = *P<u16>(nm::addr::ai_grapple_c_up_elsewhere_chances + (u32)(nm::ai_personality() * 2));
        chance2 = (s32)(s16)raw / 2;
    } else {
        chance2 = *P<s16>(nm::addr::ai_grapple_c_up_elsewhere_chances + (u32)(nm::ai_personality() * 2));
    }
    if (native::core_chance_in_1000(chance2) != 0 ||
        *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) != 0) {
        native::ai_set_plan(0x67);
        return 1;
    }
    return 0;
}

// func_8012FA78 (pose_all_wrestlers)
// Poses every wrestler in the match for this frame (count in the gp register):
// aims the head at its look target, restarts a finished animation when flagged, runs
// the pose and advances the animation frame counters.
void glc_pose_all_wrestlers(void) {
    s32 count = nm_slot_count();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 i = 0;
    u32 look_offset = 0;
    do {
        const nm::view::WrestlerView wrestler = wrestlers[i];
        if (static_cast<s16>(wrestler.superstar()) != -1) {
            u32 head_target = nm::addr::slot_look_angles + look_offset;
            s32 aim = native::caa_aim_head_at_target(i, (s32)head_target);
            s32 head_arg = (aim != 0) ? (s32)head_target : 0;
            u32 start_kind_addr = nm::addr::slot_animation_start_kind + (u32)(i * 4);
            if (wrestler.anim_frames_left() <= 0 && static_cast<u8>(wrestler.anim_rec_byte(5u)) == 0u) {
                native::ringstage_pose((s32)wrestler.addr(), head_arg, *P<s32>(start_kind_addr));
            } else {
                if (wrestler.anim_frames_left() <= 0) {
                    native::wh_restart_animation((s32)wrestler.addr(), (s32)wrestler.anim_file(), 0);
                }
                native::ringstage_pose((s32)wrestler.addr(), head_arg, *P<s32>(start_kind_addr));
                if (wrestler.anim_frames_left() > 0 && !native::hiac_pose_frozen(i)) {
                    wrestler.anim_frame() = (s16)(static_cast<u16>(wrestler.anim_frame()) + 1u);
                    wrestler.anim_frames_left() = (s16)(static_cast<u16>(wrestler.anim_frames_left()) - 1u);
                }
            }
        }
        i += 1;
        look_offset += 0xCu;
    } while (i < count);
}

// func_801407C8 (get_widget_picture)
// Gets a picture/palette pair for a widget from the 80-entry shared cache, releasing
// whatever the handle held before. A cached pair is reused (reference counted) unless
// flag 0x1000 forces a fresh load into a free cache slot.
void glc_get_widget_picture(s32 picture_file, s32 palette_file, P<void> handle, s32 flags) {
    if (static_cast<s32>(P<void>(nm::view::PicturePairView(handle).picture()).a) != 0 || static_cast<s32>(P<void>(nm::view::PicturePairView(handle).palette()).a) != 0) {
        native::sls_release_widget_picture((s32)handle);
    }

    u32 free_slot = 0;
    u32 found = 0;
    s16 pic_id = (s16)picture_file;
    s16 pal_id = (s16)palette_file;
    for (s32 i = 0; i < 0x50; ++i) {
        u32 entry = nm::addr::widget_picture_cache + (u32)(i * 0x10);
        if (free_slot == 0 && nm::view::WidgetPictureSlotView(entry).ref_count() == 0) {
            free_slot = entry;
        }
        if (nm::view::WidgetPictureSlotView(entry).pic_id() == pic_id && nm::view::WidgetPictureSlotView(entry).pal_id() == pal_id && (flags & 0x1000) == 0) {
            found = entry;
            break;
        }
    }

    if (found != 0) {
        nm::view::WidgetPictureSlotView(found).ref_count() = (u8)(nm::view::WidgetPictureSlotView(found).ref_count() + 1u);
        nm::view::PicturePairView(handle).picture() = P<void>(nm::view::WidgetPictureSlotView(found).picture());        nm::view::PicturePairView(handle).palette() = P<void>(nm::view::WidgetPictureSlotView(found).palette());        return;
    }

    if (free_slot != 0) {
        native::mem_zero_bytes((s32)free_slot, 0x10);
        native::sls_load_picture_and_palette((s32)(free_slot + 8), (s32)pic_id, (s32)pal_id);
        nm::view::WidgetPictureSlotView(free_slot).pic_id() = pic_id;
        nm::view::WidgetPictureSlotView(free_slot).pal_id() = pal_id;
        nm::view::WidgetPictureSlotView(free_slot).ref_count() = static_cast<u8>(1);
        nm::view::PicturePairView(handle).picture() = P<void>(nm::view::WidgetPictureSlotView(free_slot).picture());        nm::view::PicturePairView(handle).palette() = P<void>(nm::view::WidgetPictureSlotView(free_slot).palette());        return;
    }

    nm::view::PicturePairView(handle).picture() = P<void>(0);    nm::view::PicturePairView(handle).palette() = P<void>(0);}

// func_800F5614 (ai_marked_man_check)
// AI check used in multi-man matches. Returns 1 when match flag 0x2000 applies to
// this wrestler, or (with match flag 0x1000) when he or another active wrestler has
// run-in bit 2 set under the control-flag conditions tested below; otherwise 0.
s32 glc_ai_marked_man_check(void) {
    s32 count = nm_slot_count();
    s32 match_flags = nm::match_flags();
    if ((match_flags & 0x2000) != 0 &&
        ((nm::match_rules() & 0x40) != 0 ||
         (nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) == 0)) {
        return 1;
    }
    if ((match_flags & 0x1000) == 0) {
        return 0;
    }

    u32 self = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(self).control_flags() & 1u) != 0) {
        u32 base = (u32)nm::first_wrestler();
        s32 self_slot = nm::view::WrestlerView(self).slot();
        s32 i = 0;
        u32 w = base;
        do {
            if (i != self_slot &&
                static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 &&
                (nm::view::WrestlerView(w).control_flags() & 2u) != 0 &&
                (nm::view::WrestlerView(w).run_in_bits() & 2u) != 0) {
                return 1;
            }
            i += 1;
            w += 0x358u;
        } while (i < count);
        self = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    }

    if ((nm::view::WrestlerView(self).control_flags() & 2u) == 0) {
        return 0;
    }
    if ((nm::view::WrestlerView(self).run_in_bits() & 2u) != 0) {
        return 1;
    }

    u32 base = (u32)nm::first_wrestler();
    s32 self_slot = nm::view::WrestlerView(self).slot();
    s32 j = 0;
    u32 w = base;
    do {
        if (j != self_slot &&
            static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 &&
            (nm::view::WrestlerView(w).control_flags() & 2u) != 0 &&
            (nm::view::WrestlerView(w).run_in_bits() & 2u) != 0) {
            return 1;
        }
        j += 1;
        w += 0x358u;
    } while (j < count);
    return 0;
}

// func_8011C3E4 (rope_walk_at_end)
// Rope walking: checks whether the wrestler has reached the end of the rope (beyond
// +-125 on the axis for his side) while the d-pad still pushes that way. Returns 0
// if not at the end, 2 if the d-pad also points at a man along that side, else 1.
s32 glc_rope_walk_at_end(P<void> wrestler, s32 other, s32 dpad) {
    bool at_end = false;
    s16 corner = nm::view::WrestlerView(wrestler).corner();
    if (corner == 0 || corner == 2) {
        if ((dpad & 0x200) != 0 && (f64)nm::view::WrestlerView(wrestler).body_x() < nm::f64_minus_125()) {
            at_end = true;
        } else if ((dpad & 0x100) != 0 && nm::f64_125() < (f64)nm::view::WrestlerView(wrestler).body_x()) {
            at_end = true;
        }
    } else if (corner == 1 || corner == 3) {
        if ((dpad & 0x400) != 0 && (f64)nm::view::WrestlerView(wrestler).body_z() < nm::f64_minus_125_2()) {
            at_end = true;
        } else if ((dpad & 0x800) != 0 && nm::f64_125() < (f64)nm::view::WrestlerView(wrestler).body_z()) {
            at_end = true;
        }
    }
    if (!at_end) {
        return 0;
    }
    s32 dirs = native::rom_directions_to_men_along_side((s32)wrestler, other);
    return ((dpad & dirs & 0xFFFF) != 0) ? 2 : 1;
}

// func_8000C8CC (load_part_picture_files)
// Loads a model part's picture and/or palette files (a zero file id skips that
// one), reallocating the buffers when the existing ones are missing or too small
// (minimum 0x808 bytes for pictures, 0x20 for palettes). In greyscale mode the
// palette is converted to greys after loading.
void glc_load_part_picture_files(P<void> part, s32 picture, s32 palette) {
    if ((picture << 0x10) != 0) {
        nm::FileInfo pic_info = native::files_info_native(static_cast<u32>(picture & 0xFFFF));
        s32 pic_size = pic_info.size;
        s32 existing = nm::view::ModelPartView(part).picture();
        bool need_alloc = (existing == 0);
        if (existing != 0 && nm::view::ModelPartView(part).picture_size() < pic_size) {
            native::mem_heap_free(existing);
            nm::view::ModelPartView(part).picture() = 0;
            need_alloc = true;
        }
        if (need_alloc) {
            if (pic_size < 0x808) {
                pic_size = 0x808;
            }
            s32 block = static_cast<s32>(native::mem_heap_alloc(pic_size).a);
            nm::view::ModelPartView(part).picture() = block;
            nm::view::ModelPartView(part).picture_size() = pic_size;
        }
        native::files_read_native(picture & 0xFFFF, nm::view::ModelPartView(part).picture());
    }

    if ((palette << 0x10) != 0) {
        nm::FileInfo pal_info = native::files_info_native(static_cast<u32>(palette & 0xFFFF));
        s32 pal_size = pal_info.size;
        s32 existing_pal = nm::view::ModelPartView(part).palette();
        bool need_alloc = (existing_pal == 0);
        if (existing_pal != 0 && pal_size >= 0x21) {
            native::mem_heap_free(existing_pal);
            nm::view::ModelPartView(part).palette() = 0;
            need_alloc = true;
        }
        if (need_alloc) {
            if (pal_size < 0x20) {
                pal_size = 0x20;
            }
            nm::view::ModelPartView(part).palette() = nm_arg<s32>(native::mem_heap_alloc(pal_size));
        }
        native::files_read_native(palette & 0xFFFF, nm::view::ModelPartView(part).palette());
        if (nm::greyscale_mode() == 1u) {
            native::agm_palette_to_greyscale(P<u16>(nm::view::ModelPartView(part).palette()), (pal_size / 2) & 0xFFFF);
        }
    }
}

// func_80010A50 (load_morph_shapes)
// Loads up to two morph target shapes for a model slot into 0x400-byte point
// buffers (allocated on first use). A shape is only converted when its point count
// matches the part's; if shape A does not match, shape B is skipped. Also clears
// both buffer tables first when morphing had been switched off.
void glc_load_morph_shapes(s32 slot, P<void> part, s32 shape_a_file, s32 shape_b_file) {
    u32 count = static_cast<u32>(nm_slot_count());
    if (count > 4u) {
        count = 4u;
    }
    if (nm::morph_shapes_off() != 0) {
        for (u32 i = 0; i < 2u; ++i) {
            u32 row = nm::addr::morph_points_a + i * 0x10u;
            u32 j = 0;
            do {
                *P<s32>(row + j * 4u) = 0;
                j += 1;
            } while (j < count);
        }
        nm::morph_shapes_off() = 0;
    }

    s32 slot_s16 = (s32)(s16)slot;
    if (slot_s16 < 0 || slot_s16 >= 4) {
        return;
    }

    u32 slot_offset = (u32)(slot_s16 * 4);
    bool load_b = true;
    if ((shape_a_file << 0x10) != 0) {
        if (*P<s32>(nm::addr::morph_points_a + slot_offset) == 0) {
            *P<s32>(nm::addr::morph_points_a + slot_offset) = nm_arg<s32>(native::mem_heap_alloc(0x400));
        }
        native::files_read_native(shape_a_file & 0xFFFF, (s32)nm::addr::mesh_file_buffer);
        if ((s32)(nm::mesh_header_point_count() & 0x7Fu) == (s32)nm::view::ModelPartView(part).point_count()) {
            native::ssd_convert_mesh_points(P<s16>(*P<s32>(nm::addr::morph_points_a + slot_offset)), (s32)nm::addr::mesh_file_buffer);
        } else {
            load_b = false;
        }
    }

    if (load_b && (shape_b_file << 0x10) != 0) {
        u32 slot_offset_b = (u32)((s32)(slot << 0x10) >> 0xE);
        if (*P<s32>(nm::addr::morph_points_b + slot_offset_b) == 0) {
            *P<s32>(nm::addr::morph_points_b + slot_offset_b) = nm_arg<s32>(native::mem_heap_alloc(0x400));
        }
        native::files_read_native(shape_b_file & 0xFFFF, (s32)nm::addr::mesh_file_buffer);
        if ((s32)(nm::mesh_header_point_count() & 0x7Fu) == (s32)nm::view::ModelPartView(part).point_count()) {
            native::ssd_convert_mesh_points(P<s16>(*P<s32>(nm::addr::morph_points_b + slot_offset_b)), (s32)nm::addr::mesh_file_buffer);
        }
    }
}

// func_8010AED8 (slot_win_or_loss)
// Result of the match for a slot: 1 = won, 2 = lost, 3 = undecided. Team matches
// (match type bit 1) test the two team result bits; otherwise one result bit per
// slot is checked, slots 2 and 3 only for the match types that use them.
s32 glc_slot_win_or_loss(u32 slot) {
    s32 match_type = nm::match_type();
    if ((match_type & 2) != 0) {
        s32 bits = nm::match_result_bits();
        if ((bits & 0x200) != 0) {
            return (slot < 2u) ? 1 : 2;
        }
        if ((bits & 0x100) != 0) {
            return ((u32)(slot - 2u) < 2u) ? 1 : 2;
        }
        return 3;
    }

    s32 bits = nm::match_result_bits();
    if ((bits & 1) != 0) {
        return (slot == 0u) ? 1 : 2;
    }
    if ((bits & 2) != 0) {
        return (slot == 1u) ? 1 : 2;
    }
    if ((match_type & 0x204) != 0 && (bits & 4) != 0) {
        return (slot == 2u) ? 1 : 2;
    }
    if ((nm::match_type() & 0x200) != 0 && (nm::match_result_bits() & 8) != 0) {
        return (slot == 3u) ? 1 : 2;
    }
    return 3;
}

// func_80009E88 (find_text_texture_entry)
// Finds the text-texture cache entry for (text, style) by comparing the pointer,
// style, hash and length; if none matches, claims the first empty entry and stores
// the hash and length in it. Returns null when all 128 entries are in use.
P<s32> glc_find_text_texture_entry(s32 text, s32 style) {
    s32 req_hash = 0;
    u16 req_len = 0;
    native::awa_hash_text_request_native(text, static_cast<u16>(style), req_hash, req_len);

    u32 base = (u32)nm::text_textures();

    for (s32 i = 0; i < 0x80; ++i) {
        u32 entry = base + (u32)(i * 0x1C);
        if (*P<s32>(entry) == text &&
            (s32)nm::view::TextRequestView(entry).flags() == style &&
            nm::view::TextRequestView(entry).hash() == req_hash &&
            nm::view::TextRequestView(entry).length() == req_len) {
            return P<s32>(entry);
        }
    }

    u32 base2 = (u32)nm::text_textures();
    for (s32 j = 0; j < 0x80; ++j) {
        u32 entry = base2 + (u32)(j * 0x1C);
        if (*P<s32>(entry) == 0) {
            nm::view::TextRequestView(entry).length() = req_len;
            nm::view::TextRequestView(entry).hash() = req_hash;
            return P<s32>(entry);
        }
    }
    return P<s32>(0u);
}

// func_800E08C4 (slide_rumble_countdown_panel)
// Slides the Rumble countdown panel off screen when the countdown is hidden (easing
// towards an offset of 0x6E, then hiding both objects) or back in when shown, and
// re-places the panel and number quads whenever the offset changed.
void glc_slide_rumble_countdown_panel(void) {

    if (nm::rumble_countdown_shown() < 0) {
        s32 off = nm::rumble_countdown_offset();
        if (off < 0x6E) {
            s32 diff = 0x6E - off;
            if (diff < 0) {
                diff += 3;
            }
            nm::rumble_countdown_offset() = (s8)(off + 1 + (diff >> 2));
        } else {
            u32 num_obj = (u32)nm::ref<s32>(nm::addr::rumble_countdown_number_object);
            *P<s32>(num_obj) |= 0x80;
            u32 pan_obj = (u32)nm::ref<s32>(nm::addr::rumble_countdown_panel_object);
            nm::rumble_countdown_offset() = 0x6E;
            *P<s32>(pan_obj) |= 0x80;
        }
    } else {
        u8 off_u8 = nm::ref<u8>(nm::addr::rumble_countdown_offset);
        s32 shifted = (s32)((u32)off_u8 << 24);
        if (shifted > 0) {
            nm::rumble_countdown_offset() = (s8)(((s32)off_u8 + 1) - (shifted >> 26));
        }
    }

    s32 cur_off = nm::rumble_countdown_offset();
    if (cur_off != nm::rumble_countdown_offset_placed()) {
        nm::HudSpriteData sprite{};
        sprite.x = (s16)(cur_off + 0x172);
        sprite.y = 0xBE;
        nm::rumble_countdown_offset_placed() = (s8)cur_off;
        sprite.anchor_x = 0.0f;
        sprite.red = 0xFFu;
        sprite.green = 0xFFu;
        sprite.blue = 0xFFu;
        sprite.alpha = 0xFFu;
        sprite.anchor_y = 1.0f;
        sprite.scale_x = 1.0f;
        sprite.scale_y = 1.0f;
        native::maf_place_hud_quad_points_native(P<void>(nm::addr::rumble_countdown_panel_bone), P<void>(nm::addr::rumble_countdown_frame_part), sprite);
        sprite.y = (s16)(sprite.y - 4);
        native::maf_place_hud_quad_points_native(P<void>(nm::addr::rumble_countdown_number_bone), P<void>(nm::addr::rumble_countdown_part), sprite);
    }
}

// func_800E9EC8 (wrestler_state_103_weapon_taken_away)
// Wrestler state 103 (having a weapon taken away): phase 0 snaps to the body
// position and starts the reaction matching the taker's animation; phase 1 waits
// for it to finish and starts the follow-up; phase 2 waits for the end.
void glc_wrestler_state_103_weapon_taken_away(P<void> step) {
    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 target_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    native::ama_push_out_of_walls_with_partners(his_record, target_record, 0, 0);

    s32 wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    if (phase == 0) {
        native::wh_snap_position_to_body(wrestler);
        s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 file = (s32)nm::view::WrestlerView(tgt).anim_file() - 1;
        s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation(self, file, 2);
        s32 self2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 new_phase = nm::view::WrestlerView(self2).phase() + 1;
        nm::view::WrestlerView(self2).phase() = new_phase;
    } else if (phase == 1) {
        s32 frames_left = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (frames_left <= 0) {
            s32 file = (s32)nm::view::WrestlerView(wrestler).anim_file() + 2;
            native::ama_start_animation(wrestler, file, 0);
            s32 self2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 new_phase = nm::view::WrestlerView(self2).phase() + 1;
            nm::view::WrestlerView(self2).phase() = new_phase;
        }
    } else if (phase == 2) {
        native::maf_on_animation_ending((s32)step, 0x248);
    } else {
    }
}

// func_800FB4C0 (ai_should_tag_partner)
// AI: should the legal man tag his partner? Requires a tag match with the wrestler
// in the ring and a partner able to tag. A tag is considered when the stamina gap is
// large or he has been legal for a long time (each a 30% roll), and is ruled out
// when his spirit estimate is high, half the time when the target is in certain
// situations, or when the partner is not on the correct side of the ring.
s32 glc_ai_should_tag_partner(P<void> wrestler) {
    if ((nm::view::WrestlerView(wrestler).area_bits() & 1u) == 0 ||
        (nm::view::WrestlerView(wrestler).control_flags() & 0x10u) == 0 ||
        (nm::match_flags() & 0x2000) == 0 ||
        (nm::match_rules() & 0x40) != 0) {
        return 0;
    }
    if ((nm::view::WrestlerView(nm::ai_partner_now()).tag_flags() & 0x18u) == 0) {
        return 0;
    }

    s32 should_tag = 0;
    u32 self = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 diff = (s32)nm::view::WrestlerView(self).tag_stamina() - (s32)nm::view::WrestlerView(wrestler).stamina();
    if (native::math_iabs(diff) >= 0x33) {
        should_tag = (native::core_chance_in_1000(0x12C) != 0) ? 1 : 0;
    } else if (nm::view::WrestlerView(nm::ai_wrestler_now()).legal_time() >= 0xA8D) {
        u32 partner = (u32)nm::ref<s32>(nm::addr::ai_partner_now);
        if (static_cast<s16>(nm::view::WrestlerView(partner).superstar()) != -1 &&
            (nm::view::WrestlerView(partner).area_bits() & 2u) != 0 &&
            native::core_chance_in_1000(0x12C) != 0) {
            should_tag = 1;
        }
    }

    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(ai).own_spirit_estimate() >= 0x5A) {
        return 0;
    }
    s32 tgt_sit = nm::view::AiRecordView(ai).target_situation();
    if (tgt_sit >= 0xF && (tgt_sit < 0x11 || tgt_sit == 0x13)) {
        if (native::core_chance_in_1000(0x1F4) != 0) {
            return 0;
        }
    }

    u32 partner = (u32)nm::ref<s32>(nm::addr::ai_partner_now);
    s32 quad_bit1 = native::phys_body_point_ring_quadrant((s32)partner) & 2;
    bool slot_bit1 = (static_cast<u16>(nm::view::WrestlerView(nm::ai_partner_now()).slot()) & 2u) != 0;
    if (slot_bit1 ? (quad_bit1 != 0) : (quad_bit1 == 0)) {
        return 0;
    }
    return (should_tag != 0) ? 1 : 0;
}

// func_80110DF4 (pick_title_holders)
// Puts the current holder(s) of the title on the line into the select picks: both
// picks for a tag title in menu context 3, pick 0 for singles in context 3 or
// Rumble-type matches, otherwise the challenger-side picks (2 and 3 for tag, or the
// last pick). `count_them` also sets the number of picks placed.
void glc_pick_title_holders(s32 count_them) {
    const s32 title_idx = nm::title_on_the_line();
    u16 h0_id = 0u, h1_id = 0u;
    u8 h0_cos = 0u, h1_cos = 0u;
    native::belts_get_holder(title_idx, h0_id, h0_cos, h1_id, h1_cos);
    s32 context = native::ovl_menu_context();
    s32 match_type = nm::match_type();

    if (context == 3 && (match_type & 2) != 0) {
        if (h0_id == 0u || h1_id == 0u) return; // Vacant tag title: let players pick contenders cleanly
        native::sh_set_pick(0, static_cast<s32>(h0_id), static_cast<s32>(h0_cos));
        native::sh_set_pick(1, static_cast<s32>(h1_id), static_cast<s32>(h1_cos));
        if (count_them != 0) {
            nm::picks_placed() = 2;
        }
        return;
    }

    if (context == 3 || (match_type & 0x200) != 0) {
        if (h0_id == 0u) return; // Vacant belt: don't pre-pick invalid superstar 0
        native::sh_set_pick(0, static_cast<s32>(h0_id), static_cast<s32>(h0_cos));
        if (count_them != 0) {
            nm::picks_placed() = 1;
        }
        return;
    }

    if ((match_type & 2) != 0) {
        if (h0_id == 0u || h1_id == 0u) return;
        native::sh_set_pick(2, static_cast<s32>(h0_id), static_cast<s32>(h0_cos));
        native::sh_set_pick(3, static_cast<s32>(h1_id), static_cast<s32>(h1_cos));
    } else {
        if (h0_id == 0u) return;
        s32 pick_index = (s32)nm::picks_wanted() - 1;
        native::sh_set_pick(pick_index, static_cast<s32>(h0_id), static_cast<s32>(h0_cos));
    }
}

// func_8011CD60 (add_to_stamina)
// Adds `amount` (may be negative) to a wrestler's stamina, clamped to 0..max
// (mode 2 skips this). When a slot 0/1 wrestler runs out in a match with flag 0x1000,
// his side's run-in may be triggered by chance. Modes 0 and 2 also record the size
// of the change and, for a loss, start the 30-frame meter flash.
void glc_add_to_stamina(P<void> wrestler, s32 amount, s32 mode) {
    if (mode != 2) {
        s32 stamina_max = nm::view::WrestlerView(wrestler).stamina_max();
        u16 new_stamina = (u16)(static_cast<u16>(nm::view::WrestlerView(wrestler).stamina()) + (u32)amount);
        nm::view::WrestlerView(wrestler).stamina() = new_stamina;
        if (stamina_max < (s32)(s16)new_stamina) {
            nm::view::WrestlerView(wrestler).stamina() = (u16)stamina_max;
        }
        if (nm::view::WrestlerView(wrestler).stamina() <= 0) {
            s32 match_flags = nm::match_flags();
            nm::view::WrestlerView(wrestler).stamina() = 0u;
            s32 slot = nm::view::WrestlerView(wrestler).slot();
            if ((match_flags & 0x1000) != 0 && slot < 2) {
                if ((match_flags & 0x400000) != 0) {
                    if ((*P<u16>(nm::addr::stamina_out_lock_bits + (u32)(slot * 2)) & nm::match_lock_bits()) == 0) {
                        if (native::core_chance_in_1000(0xFA) != 0) {
                            u16 side_bit = *P<u16>(nm::addr::run_in_side_bits + (u32)(nm::view::WrestlerView(wrestler).slot() * 2));
                            nm::match_lock_bits() = (u16)(nm::match_lock_bits() | side_bit);
                        }
                        u16 lock_bit = *P<u16>(nm::addr::stamina_out_lock_bits + (u32)(nm::view::WrestlerView(wrestler).slot() * 2));
                        nm::match_lock_bits() = (u16)(nm::match_lock_bits() | lock_bit);
                    }
                } else if (native::core_chance_in_1000(0x1F4) != 0) {
                    u16 side_bit = *P<u16>(nm::addr::run_in_side_bits + (u32)(nm::view::WrestlerView(wrestler).slot() * 2));
                    nm::match_lock_bits() = (u16)(nm::match_lock_bits() | side_bit);
                }
            }
        }
    }

    if (mode == 0 || mode == 2) {
        s32 mag = native::math_iabs(amount);
        nm::view::WrestlerView(wrestler).punishment_count() = (s16)mag;
        if (amount < 0) {
            nm::view::WrestlerView(wrestler).meter_bit5_timer() = 0x1E;
            nm::view::WrestlerView(wrestler).meter_flags() = (u8)(nm::view::WrestlerView(wrestler).meter_flags() | 0x20u);
        }
    }
}

// func_80127120 (card_info_text)
// Returns the text shown for a card (pay-per-view) info field by label: date, name,
// venue, subtitle, match count, price, or (default) the measure in eighths.
s32 glc_card_info_text(s32 label) {
    switch (label) {
    case 0x5111:
        return native::qcs_date_text((s32)nm::card_preset_date(), 0);
    case 0x510D:
    case 0x8800:
        return (s32)nm::addr::card_presets;
    case 0x510E:
    case 0x8801: {
        u8 venue = nm::card_venue();
        return (venue < 0xAu) ? native::mn_entry_in_table_80069798((s32)venue) : 0;
    }
    case 0x510F:
    case 0x8802:
        return (s32)nm::addr::card_preset_subtitle;
    case 0x5110:
    case 0x8803: {
        u8 count = nm::card_match_count();
        return (count != 0) ? native::ui_two_digit_number_string((s32)count) : 0;
    }
    case 0x5113:
        return native::chs_make_price_text_texture((s32)nm::card_price(), 0);
    default:
        return native::chs_make_eighths_text_texture((s32)nm::card_measure(), 0);
    }
}

// func_80101FE8 (ai_partner_free_for_double_team)
// AI: is a partner available for a double-team move? The AI wrestler must be in the
// ring and the match must not have flag 0x1000. In tag matches the partner must
// also be in the ring and standing (state 1); in matches with flags 0xC000 some
// third wrestler must be standing free in the ring. The final answer is a dice roll.
s32 glc_ai_partner_free_for_double_team(void) {
    s32 count = nm_slot_count();
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 1u) == 0) {
        return 0;
    }
    s32 match_flags = nm::match_flags();
    if ((match_flags & 0x1000) != 0) {
        return 0;
    }
    if ((match_flags & 0x2000) != 0) {
        u32 partner = (u32)nm::ref<s32>(nm::addr::ai_partner_now);
        if ((nm::view::WrestlerView(partner).area_bits() & 1u) == 0 || nm::view::WrestlerView(partner).state() != 1) {
            return 0;
        }
    }

    if ((nm::match_flags() & 0xC000) != 0) {
        u32 self = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
        u32 target = (u32)nm::ref<s32>(nm::addr::ai_target_now);
        s16 self_slot = nm::view::WrestlerView(self).slot();
        s16 target_slot = nm::view::WrestlerView(target).slot();
        u32 w = (u32)nm::first_wrestler();
        s32 i = 0;
        bool found = false;
        do {
            s16 slot = nm::view::WrestlerView(w).slot();
            s32 st = nm::view::WrestlerView(w).state();
            if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 &&
                slot != self_slot &&
                slot != target_slot &&
                st != 0xA3 &&
                (nm::view::WrestlerView(w).run_in_bits() & 1u) == 0 &&
                st == 1 &&
                (nm::view::WrestlerView(w).area_bits() & 1u) != 0) {
                found = true;
                break;
            }
            i += 1;
            w += 0x358u;
        } while (i < count);
        if (!found) {
            return 0;
        }
    }

    return (native::ai_double_team_roll() != 0) ? 1 : 0;
}

// func_80118F74 (set_intro_layer_motion)
// Positions an intro picture layer for animation tick `tick`. The layer always
// spins (angle = -10 per tick); position and scale follow the motion kind of the
// current intro entry (fixed, sliding out while shrinking over 30 ticks, or
// appearing after 20 ticks and shrinking).
void glc_set_intro_layer_motion(P<void> layer, s32 tick) {
    u32 intro_entry = (u32)nm::intro_entry_now();
    s16 angle = (s16)(tick * -0xA);
    nm::view::IntroLayerView(layer).angle() = angle;
    u8 kind = *P<u8>(intro_entry);
    switch (kind) {
    case 0x11u:
        nm::view::IntroLayerView(layer).x() = -0xF0;
        nm::view::IntroLayerView(layer).y() = -0x78;
        nm::view::IntroLayerView(layer).scale() = 0x400;
        nm::view::IntroLayerView(layer).angle() = angle;
        break;
    case 0x21u:
        nm::view::IntroLayerView(layer).x() = 0;
        nm::view::IntroLayerView(layer).y() = 0;
        nm::view::IntroLayerView(layer).scale() = 0x200;
        nm::view::IntroLayerView(layer).angle() = angle;
        break;
    case 0x22u:
        if (tick < 0x1E) {
            nm::view::IntroLayerView(layer).x() = (s16)(tick * 8);
            nm::view::IntroLayerView(layer).y() = (s16)(tick * 4);
            s32 scaled = (s32)((u32)tick << 8);
            nm::view::IntroLayerView(layer).scale() = (s16)(0x200 - (scaled / 30));
        } else {
            nm::view::IntroLayerView(layer).x() = 0xF0;
            nm::view::IntroLayerView(layer).y() = 0x78;
            nm::view::IntroLayerView(layer).scale() = 0x100;
        }
        break;
    case 0x24u:
        if (tick < 0x14) {
            nm::view::IntroLayerView(layer).scale() = 0;
        } else {
            s32 rel = tick - 0x14;
            nm::view::IntroLayerView(layer).x() = 0xF0;
            nm::view::IntroLayerView(layer).y() = 0x78;
            s32 scaled = (s32)((u32)rel << 7);
            nm::view::IntroLayerView(layer).scale() = (s16)(0x180 - (scaled / 20));
        }
        break;
    default:
        nm::view::IntroLayerView(layer).scale() = 0x200;
        nm::view::IntroLayerView(layer).x() = 0;
        nm::view::IntroLayerView(layer).y() = 0;
        nm::view::IntroLayerView(layer).angle() = angle;
        break;
    }
}

// func_801337A8 (load_rules_for_context)
// Loads the rules-page choices appropriate to how the match was reached: special
// matches use the preset from their table entry, story mode loads its own rules,
// card mode copies the rules stored with the card entry, context 8 keeps what is
// there, and everything else applies the default preset for the match type.
void glc_load_rules_for_context(s32 mode) {
    if ((nm::match_type() & 0x100000) != 0) {
        u32 entry = (u32)native::wr_special_match_entry_for_slot_0();
        s32 preset = (s32)(nm::view::Bytes4View(entry).b3() & 0xFu) + 0x44;
        native::wr_apply_rules_preset(preset);
        return;
    }

    s32 context = native::ovl_menu_context();
    if (context == 3) {
        native::save_load_story_rules();
        return;
    }
    if (context == 2) {
        if (mode == 0) {
            s32 preset_index = (nm::card_mode() == 2u)
                                   ? (s32)nm::card_preset()
                                   : (s32)nm::card_current_match();
            nm::state::copy_preset_rules_to_rdram(static_cast<u32>(preset_index), nm::addr::rules_page_choices);
        }
        return;
    }
    if (context == 8) {
        return;
    }

    s32 match_type = nm::match_type();
    s32 preset = -1;
    if ((match_type & 0x80) != 0) {
        if ((match_type & 1) != 0) preset = 0x51;
        else if ((match_type & 4) != 0) preset = 0x52;
        else if ((match_type & 8) != 0) preset = 0x53;
    } else if ((match_type & 0x100) != 0) {
        if ((match_type & 1) != 0) preset = 0x54;
        else if ((match_type & 2) != 0) preset = 0x55;
        else if ((match_type & 4) != 0) preset = 0x56;
        else if ((match_type & 8) != 0) preset = 0x57;
    } else {
        if ((match_type & 0x40) != 0) preset = 0x50;
        else if ((match_type & 1) != 0) preset = 0x4B;
        else if ((match_type & 2) != 0) preset = 0x4C;
        else if ((match_type & 4) != 0) preset = 0x4D;
        else if ((match_type & 8) != 0) preset = 0x4E;
        else if ((match_type & 0x10) != 0) preset = 0x4F;
        else if ((match_type & 0x200) != 0) preset = 0x58;
        else if ((match_type & 0x20) != 0) preset = 0xE;
    }
    if (preset >= 0) {
        native::wr_apply_rules_preset(preset);
    }
}

// func_8013E870 (start_ground_grapple)
// Starts a grapple on a man who is down. Checks the button input (unless bit
// 0x8000 forces it), that the man is in the lying state the test expects, that both
// share an area and are within 100 units. On success drops any held object, puts
// the pair into states 0x46/0x47 and sets the grapple flags. Returns 1 if started.
s32 glc_start_ground_grapple(P<void> attacker, P<void> man, s32 input) {
    s32 input_now = input;
    if ((input & 0x8000) == 0) {
        if ((input & 2) == 0 || (input & 0xF00) == 0 || (nm::view::WrestlerView(attacker).area_bits() & 0x85u) == 0) {
            return 0;
        }
    }

    if ((nm::view::WrestlerView(man).flags_80_word() & 0x90000) != 0x80000) {
        return 0;
    }
    if ((nm::view::WrestlerView(attacker).area_bits() & nm::view::WrestlerView(man).area_bits() & 0x3C5u) == 0) {
        return 0;
    }
    // Round 8 Item #5: Completely block cross-level ground holds / submissions (e.g. holding A on
    // the Hell in a Cell roof onto a grounded opponent in the ring or ringside floor below!).
    if (native::hiac_is_active()) {
        const auto av = nm::view::WrestlerView(attacker);
        const auto mv = nm::view::WrestlerView(man);
        const s32 sa = static_cast<s32>(static_cast<s16>(av.slot()));
        const s32 sm = static_cast<s32>(static_cast<s16>(mv.slot()));
        const f32 ya = static_cast<f32>(av.y()) + native::hiac_pose_lift(attacker.a);
        const f32 ym = static_cast<f32>(mv.y()) + native::hiac_pose_lift(man.a);
        if (!native::hiac_same_plane(sa, sm) || std::fabs(ya - ym) > 110.0f) {
            return 0;
        }
    }
    if (native::agm_within_reach((s32)attacker, (s32)man, 100.0f, 0, 0) == 0) {
        return 0;
    }
    if ((nm::view::WrestlerView(attacker).control_flags() & 1u) != 0) {
        input_now = input & 0x7FFF;
        if ((input & 2) == 0) {
            return 0;
        }
    }

    nm::view::WrestlerView(attacker).flags_8a() = (u16)(nm::view::WrestlerView(attacker).flags_8a() & 0xFFF7u);
    native::cfg_release_held_object((s32)attacker, 0);
    native::awa_set_pair_states((s32)attacker, 0x46, (s32)man, 0x47);
    nm::view::WrestlerView(attacker).grapple_flags() = ((input_now & 0x8000) == 0) ? 0x20u : 0u;
    if ((input_now & 0xC000) == 0xC000 && (nm::view::WrestlerView(attacker).meter_flags() & 4u) != 0) {
        nm::view::WrestlerView(attacker).grapple_flags() = (u8)(nm::view::WrestlerView(attacker).grapple_flags() | 0x10u);
    }
    return 1;
}

// func_80144E74 (menu_move_choice_page_run)
// Input for the move-choice page. Option rows step their value; on the other rows
// up/down either switch the page's two-column flag or jump to the row linked above
// or below. A cursor change starts the new row's slide and returns screen 0x24.
s32 glc_menu_move_choice_page_run(void) {
    s32 cursor = nm::move_choice_screen_cursor();
    u32 row = (u32)nm::move_choice_screen_rows() + (u32)(cursor * 0x88);
    s32 result = -1;
    if (nm::view::MenuRowView(row).label() != 0x6231u && nm::view::MenuRowView(row).kind_data() != 0u) {
        s32 stepped = native::brc_step_option_row_choice((s32)row);
        result = -(stepped == 0) | 0x24;
    } else {
        u16 pad_repeat = nm::pad_repeat();
        if ((pad_repeat & 0x800u) != 0) {
            switch (cursor) {
            case 2:
            case 7:
                nm::view::MenuScreenView(nm::addr::move_choice_screen_record).moving() = 1u;
                break;
            case 1:
            case 6:
                nm::view::MenuScreenView(nm::addr::move_choice_screen_record).moving() = 0u;
                break;
            case 0:
            case 5:
                if (nm::view::MenuScreenView(nm::addr::move_choice_screen_record).moving() != 0u) {
                    u32 def = (u32)static_cast<s32>(P<void>(nm::view::MenuRowView(row).def()).a);
                    nm::menu_sound() = 0x401;
                    cursor = (s32)nm::view::MenuRowDefView(def).up() + 1;
                }
                break;
            }
        } else if ((pad_repeat & 0x400u) != 0) {
            switch (cursor) {
            case 0:
            case 5:
                if (nm::view::MenuScreenView(nm::addr::move_choice_screen_record).moving() != 0u) {
                    u32 def = (u32)static_cast<s32>(P<void>(nm::view::MenuRowView(row).def()).a);
                    nm::menu_sound() = 0x401;
                    cursor = (s32)nm::view::MenuRowDefView(def).down() + 1;
                }
                break;
            case 3:
            case 12:
                nm::view::MenuScreenView(nm::addr::move_choice_screen_record).moving() = 0u;
                break;
            case 4:
            case 13:
                nm::view::MenuScreenView(nm::addr::move_choice_screen_record).moving() = 1u;
                break;
            }
        }
    }

    if (cursor != (s32)nm::view::MenuScreenView(nm::addr::move_choice_screen_record).cursor()) {
        result = 0x24;
        s32 rows_base = static_cast<s32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a);
        nm::view::MenuScreenView(nm::addr::move_choice_screen_record).cursor() = (s16)cursor;
        native::menu_start_row_slide(P<void>(rows_base + (cursor * 0x88)), 6, 0x90, 0x60);
    }
    return result;
}

// func_800096D0 (format_number)
// Writes a number as text and returns the number of bytes written (excluding NUL). Bit 21 of
// the value marks it negative. `options` selects the form: plain digits, a decimal point before
// the last digit (0x80), feet and inches (0x800), a "v" prefix (0x880), and any unit suffix.
s32 glc_format_number_host(u8* destination, s32 value, s32 options) {
    u32 cursor = 0;
    s32 magnitude = value;
    if ((magnitude & 0x200000) != 0) {
        magnitude = -magnitude & 0x3FFFFF;
        destination[cursor] = 0x2Du;
        cursor += 1;
    }
    s32 kind = options & 0x8C0;
    if (kind == 0x880) {
        destination[cursor] = 0x76u;
        cursor += 1;
    }
    destination[cursor] = 0x30u;
    s32 place = native::eng_highest_digit_place(magnitude, options & 0xFFFF);

    // Feet'inches form: value is in inches.
    if (kind == 0x800) {
        destination[cursor] = *P<u8>(nm::addr::hex_digits + (u32)((magnitude / 12) % 10));
        destination[cursor + 1] = 0x27u;
        s32 inches = magnitude % 12;
        s32 inch_tens = inches / 10;
        u32 digit_at = cursor + 2;
        if (inch_tens != 0) {
            destination[digit_at] = *P<u8>(nm::addr::hex_digits + (u32)inch_tens);
            digit_at += 1;
        }
        destination[digit_at] = *P<u8>(nm::addr::hex_digits + (u32)(inches % 10));
        destination[digit_at + 1] = 0u;
        cursor = digit_at + 1;
    } else {
        while (place != 0) {
            if (place < 0xA && kind == 0x80) {
                destination[cursor] = nm::number_decimal_point();
                cursor += 1;
            }
            s32 digit = glc_safe_div(magnitude, place) % 10;
            destination[cursor] = *P<u8>(nm::addr::hex_digits + (u32)digit);
            cursor += 1;
            place = place / 10;
            destination[cursor] = 0u;
        }
    }

    if ((options & 0x8C0) != 0) {
        u32 suffix = (u32)native::rom_number_unit_suffix(options & 0xFFFF);
        for (;;) {
            u8 ch = *P<u8>(suffix++);
            destination[cursor] = ch;
            if (ch == 0u) {
                break;
            }
            cursor += 1;
        }
    }
    destination[cursor] = 0u;
    return (s32)cursor;
}

P<u8> glc_format_number(P<u8> destination, s32 value, s32 options) {
    u8 tmp[128];
    s32 len = glc_format_number_host(tmp, value, options);
    for (s32 i = 0; i <= len; ++i) {
        *P<u8>(destination.a + (u32)i) = tmp[i];
    }
    return P<u8>(destination.a + (u32)len);
}

// func_80032240 (al_envmixer_param)
// Audio envelope mixer parameter handler. Queues control updates (3), sets the
// source filter (1), handles start (4) and stop-motion (9) by updating its own state
// before forwarding, and forwards every other parameter to the source. Returns 0.
s32 glc_al_envmixer_param(P<void> filter, s32 param_id, s32 param) {
    if (param_id == 3) {
        s32 ctrl_tail = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).ctrl_tail()).a);
        if (ctrl_tail == 0) {
            nm::view::ALEnvMixerView(filter).ctrl_list() = P<void>(param);        } else {
            *P<s32>(ctrl_tail) = param;
        }
        nm::view::ALEnvMixerView(filter).ctrl_tail() = P<void>(param);    } else if (param_id == 1) {
        nm::view::ALEnvMixerView(filter).source() = P<void>(param);    } else if (param_id == 4) {
        s32 source = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).source()).a);
        nm::view::ALEnvMixerView(filter).first() = 1;
        nm::view::ALEnvMixerView(filter).motion() = 0;
        nm::view::ALEnvMixerView(filter).volume() = 1;
        if (source != 0) {
            u32 fn = (u32)nm::view::ALFilterView(source).set_param();
            native::dispatch_al_filter_param_native(fn, P<void>(source), 4, param);
        }
    } else if (param_id == 9) {
        s32 source = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).source()).a);
        nm::view::ALEnvMixerView(filter).motion() = 1;
        if (source != 0) {
            u32 fn = (u32)nm::view::ALFilterView(source).set_param();
            native::dispatch_al_filter_param_native(fn, P<void>(source), 9, param);
        }
    } else {
        s32 source = static_cast<s32>(P<void>(nm::view::ALEnvMixerView(filter).source()).a);
        if (source != 0) {
            u32 fn = (u32)nm::view::ALFilterView(source).set_param();
            native::dispatch_al_filter_param_native(fn, P<void>(source), param_id, param);
        }
    }
    return 0;
}

// func_800E66E4 (fill_default_title_holders)
// Makes sure every one of the seven titles has a holder. With `only_empty`, only
// vacant titles get their default holder. Otherwise a title is reset to its default
// when its holder (or either tag partner for title 1) has an empty name, meaning
// that wrestler no longer exists.
void glc_fill_default_title_holders(s32 only_empty) {
    native::gea_load_titles_from_save();
    for (s32 title = 0; title < 7; ++title) {
        u32 rec = nm::addr::title_records + (u32)(title * 0x34);
        u16 def_holder = *P<u16>(nm::addr::title_default_holders + (u32)(title * 4));
        u16 def_partner = *P<u16>(nm::addr::title_default_partners + (u32)(title * 4));
        u8 def_hcos = 0u;
        u8 def_pcos = 0u;
        ::arcade_defaults_title_native(title, &def_holder, &def_hcos, &def_partner, &def_pcos);
        if (only_empty != 0) {
            if (nm::view::TitleRecordView(rec).holder() == 0u) {
                native::wr_set_title_holder(title, (s32)def_holder, (s32)def_hcos, (s32)def_partner, (s32)def_pcos);
            }
        } else {
            s32 holder_id = native::roster_ord_to_id((s32)nm::view::TitleRecordView(rec).holder());
            s32 partner_id = native::roster_ord_to_id((s32)nm::view::TitleRecordView(rec).partner());
            u32 holder_cos = nm::view::TitleRecordView(rec).holder_costume();
            u32 partner_cos = nm::view::TitleRecordView(rec).partner_costume();
            bool reset = false;
            if (title == 1) {
                s32 name1 = native::menu_superstar_name(holder_id, (s32)holder_cos);
                if (native::str_length(name1) == 0) {
                    reset = true;
                } else {
                    s32 name2 = native::menu_superstar_name(partner_id, (s32)partner_cos);
                    if (native::str_length(name2) == 0) {
                        reset = true;
                    }
                }
            } else {
                s32 name = native::menu_superstar_name(holder_id, (s32)holder_cos);
                if (native::str_length(name) == 0) {
                    reset = true;
                }
            }
            if (reset) {
                native::wr_set_title_holder(title, (s32)def_holder, (s32)def_hcos, (s32)def_partner, (s32)def_pcos);
            }
        }
    }
}

// func_800EFDB4 (wrestler_state_205_pull_man_off_cage)
// Wrestler state 205 (pulling a man off the cage): phases 0/1 start the animation
// and slide into position; phase 2 keeps the pair out of walls and waits for the
// animation to end.
void glc_wrestler_state_205_pull_man_off_cage(P<void> step) {
    u32 wrestler = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::glc2_start_placement_slide((s32)wrestler, target, 0);
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x3232, 2);
            u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
            wrestler = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        } else {
        }
        if (native::chs_step_timed_slide((s32)wrestler, 0) != 0) {
            u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
        }
    } else if (phase == 2) {
        s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::misc_push_out_of_walls_carrying_until_frame(self, target, 0, 0x40800000, 0, 0xFFFFE);
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_800DF040 (integer_atan2)
// Integer arctangent returning a 12-bit game angle (0..0xFFF), or -1 when both
// inputs are zero. Uses a 20-term continued fraction for atan of along/across.
s32 glc_integer_atan2(s32 across, s32 along) {
    if (across == 0 && along == 0) {
        return -1;
    }
    if (across == 0) {
        return (along < 1) << 0xB;
    }
    if (along == 0) {
        return ((across >> 0x1F) & 0xC00) | 0x400;
    }

    f32 ratio = (f32)((f64)along / (f64)across);
    s32 quadrant_sign = 0;
    if (ratio > 1.0f) {
        quadrant_sign = 1;
        ratio = 1.0f / ratio;
    } else if (ratio < -1.0f) {
        quadrant_sign = -1;
        ratio = 1.0f / ratio;
    }

    f32 cf = 0.0f;
    s32 k = 0x14;
    s32 odd = 0x29;
    do {
        f32 num = (f32)(k * k) * ratio * ratio;
        f32 den = (f32)odd + cf;
        odd -= 2;
        k -= 1;
        cf = num / den;
    } while (k > 0);

    f32 atan_val;
    if (quadrant_sign > 0) {
        f32 base = ratio / (cf + 1.0f);
        atan_val = (f32)(nm::f64_1p570795() - (f64)base);
    } else if (quadrant_sign < 0) {
        f32 base = ratio / (cf + 1.0f);
        atan_val = (f32)(nm::f64_minus_1p570795() - (f64)base);
    } else {
        atan_val = ratio / (cf + 1.0f);
    }

    s32 scaled = LIFT_TRUNC_W_D((f64)(atan_val * -4096.0f) * nm::f64_0p15915507752443828());
    s32 angle = (across >= 0) ? (scaled + 0x400) : (scaled - 0x400);
    return angle & 0xFFF;
}

// func_800E84CC (move_preview_staging)
// Returns the staging word used to preview a move in the editor. The choice is
// rounded down to a multiple of 10 and searched for in the slot choice lists; the
// list it is found in gives the move class (otherwise the class already in register
// t2 is used), which indexes the staging table. Returns 0 for choice 0.
s32 glc_move_preview_staging(s32 choice) {
    s32 move_class = 0;
    if (choice == 0) {
        return 0;
    }

    s32 first_choice = choice;
    s32 mod10 = choice % 10;
    if (mod10 != 0) {
        first_choice -= mod10;
    }

    u32 lists = (u32)nm::slot_choice_lists();
    u16 lists_count = *P<u16>(lists);
    for (s32 list = 0; list < 0x8A; ++list) {
        u32 header = lists + (u32)(list * 4);
        u16 offset_idx = nm::view::IntroPicSpecView(header).pic_id();
        u16 entry_count = nm::view::IntroPicSpecView(header).pal_id();
        u32 entries = lists + (u32)(((s32)lists_count * 2 + (s32)offset_idx + 1) * 2);
        for (s32 i = 0; i < (s32)entry_count; ++i) {
            if ((s32)*P<u16>(entries + (u32)(i * 2)) == first_choice) {
                move_class = *P<u8>(nm::addr::move_preview_list_classes + (u32)list);
                break;
            }
        }
    }

    u16 staging = *P<u16>(nm::addr::move_preview_staging_words + (u32)(move_class * 2));
    return static_cast<s32>((s32)staging);
}

// func_80118E4C (draw_page_tabs)
// Draws the tab pictures along the top of a menu page when the current menu
// context calls for them (always in contexts 0, 1, 4, 5, 6 and 7; only on certain
// tabs in story and card contexts).
void glc_draw_page_tabs(P<s32> display_list, s32 tab) {
    s32 context = native::ovl_menu_context();
    s32 tab_flag = -1;
    switch (context) {
    case 0:
    case 4:
    case 5:
    case 6:
        tab_flag = 0;
        break;
    case 1:
        tab_flag = 1;
        break;
    case 7:
        tab_flag = 3;
        break;
    case 3:
        if (tab == 5 || tab == 7 || tab == 9 || tab == 12 ||
            (tab == 21 && nm::page_editable() != 0)) {
            tab_flag = 2;
        }
        break;
    case 2:
        if (nm::card_mode() == 1u && (tab == 7 || tab == 0xC || tab == 0x15)) {
            tab_flag = 4;
        }
        break;
    }

    if (tab_flag >= 0) {
        native::cfg_draw_tab_pictures(P<P<void>>(display_list.a), tab, tab_flag);
    }
}

// func_800E4F80 (read_pak_notes)
// Reads the list of notes on a controller pak (under the save lock): finds the
// game's own note, gets free space and file counts, allocates the note table on
// first use and converts each note's name (and extension character) to game text.
// Returns the pak result code.
s32 glc_read_pak_notes(s32 channel) {
    native::save_take_lock();
    s32 game_note = native::pmc_find_game_note(channel);
    nm::pfs_result() = game_note;
    if (game_note != 0 && game_note != 5) {
        nm::pak_notes_used() = 0;
    } else {
        nm::pfs_result() = native::ssd_pfs_free_blocks((s32)nm::addr::save_pak_pfs, (s32)nm::addr::pak_free_space_last);
        nm::pfs_result() = native::sls_pfs_num_files((s32)nm::addr::save_pak_pfs, (s32)nm::addr::pak_note_table_size, (s32)nm::addr::pak_notes_used);
        if (nm::pak_notes() == 0) {
            s32 used = nm::pak_notes_used();
            nm::pak_notes() = static_cast<s32>(native::mem_heap_alloc(used * 0x50).a);
        }
        u32 note = (u32)nm::pak_notes();
        s32 count = 0;
        for (s32 file_no = 0; file_no < nm::pak_note_table_size(); ++file_no) {
            if (native::gea_pfs_file_state((s32)nm::addr::save_pak_pfs, file_no, (s32)note) == 0) {
                u32 name_out = note + 0x20u;
                native::mem_zero_bytes((s32)name_out, 0x30);
                s32 after_name = static_cast<s32>(native::chs_pak_text_to_text((s32)(note + 0xEu), (s32)name_out, 0x10).a);
                if (nm::view::OSPfsStateView(note).byte_a() != 0u) {
                    native::chs_pak_text_to_text((s32)(note + 0xAu), after_name, 1);
                }
                count += 1;
                note += 0x50u;
                if (count >= nm::pak_notes_used()) {
                    break;
                }
            }
        }
    }
    native::save_release_lock();
    return nm::pfs_result();
}

// func_80106AEC (unlock_parts_of_looks)
// Sets the unlock flag bits for certain upper-body, ring-attire and boots parts
// found in a set of looks, then stores the flag bits in the save.
void glc_unlock_parts_of_looks(P<void> looks) {
    s8 upper_body = nm::view::LooksView(looks).upper_body();
    s32 upper_bit = -1;
    if (upper_body == 0x57) upper_bit = 0x32;
    else if (upper_body == 0x5C) upper_bit = 0x33;
    else if (upper_body == 0x5D) upper_bit = 0x34;
    else if (upper_body == 0x5E) upper_bit = 0x35;
    if (upper_bit >= 0) {
        native::core_set_flag_bit(upper_bit);
    }

    s8 ring_attire = nm::view::LooksView(looks).ring_attire();
    s32 attire_bit = -1;
    if (ring_attire == 0xF) attire_bit = 0x12;
    else if (ring_attire == 0x21) attire_bit = 0x26;
    else if (ring_attire == 0x2C) attire_bit = 0x13;
    else if (ring_attire == 0x4F) attire_bit = 0x16;
    else if (ring_attire == 0x73) attire_bit = 0x20;
    if (attire_bit >= 0) {
        native::core_set_flag_bit(attire_bit);
    }

    s8 boots = nm::view::LooksView(looks).boots();
    s32 boots_bit = -1;
    if (boots == 0x2D) boots_bit = 0x65;
    else if (boots == 0x3E) boots_bit = 0x6E;
    else if (boots == 0x3F) boots_bit = 0x6F;
    if (boots_bit >= 0) {
        native::core_set_flag_bit(boots_bit);
    }

    native::misc_store_flag_bits_in_save();
}

// func_8010A2E8 (screen_after_match)
// Chooses the screen to show after a match, by how it was started: title award,
// tournament (scrolling the bracket to the current column), card, story, the mode
// that awards money (context 7), or back to the pending main menu page. Clears
// the screen history.
s32 glc_screen_after_match(void) {
    s32 next_screen;
    if (nm::return_screen() == 0xB) {
        next_screen = native::ssd_award_title_after_match();
    } else {
        s32 context = native::ovl_menu_context();
        if (context == 3) {
            nm::match_result() = native::ssd_story_match_rating();
            next_screen = native::hfs_refresh_tournament_page();
            do {
                u32 row = (u32)static_cast<s32>(nm::bracket_widgets());
                if (native::menu_scroll_bracket_to_column((s32)nm::view::MenuRowView(row).choice()) == 0) {
                    break;
                }
            } while (true);
        } else if (context == 2) {
            s32 rating = native::ssd_story_match_rating();
            next_screen = native::pmc_return_to_card_after_match(rating);
        } else if (context == 8) {
            next_screen = native::lkd_advance_story();
            if (next_screen == 0x1A) {
                native::roster_select_init_page(0x1A, 0);
            }
        } else if (context == 7 && nm::menu_screen() != 0x18) {
            s32 award = (nm::match_result_bits() != 0) ? 1 : 0;
            next_screen = native::lkd_award_match_money(award);
        } else {
            native::otf_open_main_menu_page((s32)nm::pending_page_change());
            next_screen = (s32)nm::pending_page_change();
            nm::page_colour() = (s8)(-next_screen);
            nm::menu_byte_9461() = (s8)(next_screen - 2);
        }
    }
    nm::screen_history_count() = 0;
    return next_screen;
}

// func_80110308 (reached_rope_side_facing)
// Returns 1 when a wrestler in the ring has moved past the +-150 line on the side
// given by his `corner` value and is facing within about 85 degrees of that side.
s32 glc_reached_rope_side_facing(P<void> wrestler) {
    if ((nm::view::WrestlerView(wrestler).area_bits() & 1u) == 0) {
        return 0;
    }

    s32 corner = nm::view::WrestlerView(wrestler).corner();
    bool reached = false;
    if (corner == 0) {
        reached = (nm::f64_150_7() < (f64)nm::view::WrestlerView(wrestler).z());
    } else if (corner == 1) {
        reached = (nm::f64_150_8() < (f64)nm::view::WrestlerView(wrestler).x());
    } else if (corner == 2) {
        reached = ((f64)nm::view::WrestlerView(wrestler).z() < nm::f64_minus_150());
    } else if (corner == 3) {
        reached = ((f64)nm::view::WrestlerView(wrestler).x() < nm::f64_minus_150());
    }

    if (!reached) {
        return 0;
    }

    s32 corner2 = nm::view::WrestlerView(wrestler).corner();
    s32 facing = nm::view::WrestlerView(wrestler).facing();
    s32 side_angle = *P<s32>(nm::addr::side_angles_2 + (u32)(corner2 * 4));
    s32 diff = native::math_angle_difference(side_angle, facing);
    s32 mag = native::math_iabs(diff);
    return static_cast<s32>((mag < 0x3C7) ? 1u : 0u);
}

// func_8013B884 (pick_a_at_ropes_move)
// Chooses the move for pressing A at the ropes against `target`, from his state:
// returns move code 0x111, 0x112, 0x119 or the special 0x113, but only if the
// attacker's moveset has the matching move bit; otherwise 0.
s32 glc_pick_a_at_ropes_move(s32 wrestler, P<void> target) {
    s32 moveset_bit = 0;
    s32 code = 0x111;
    if ((nm::view::WrestlerView(target).flags_80() & 0xC0u) != 0) {
        switch (nm::view::WrestlerView(target).state()) {
        case 0x44:
        case 0x45:
            code = 0x112;
            break;
        case 0x48:
        case 0x49:
        case 0x4A:
        case 0x4B: {
            u32 move_rec;
            if ((nm::view::WrestlerView(target).flags_80() & 0x40u) != 0) {
                move_rec = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(target).move_record()).a);
            } else {
                s32 tgt_slot = nm::view::WrestlerView(target).target_slot();
                move_rec = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(tgt_slot * 0x358)).move_record()).a);
            }
            moveset_bit = nm::view::MoveRecordView(move_rec).flags();
            code = ((moveset_bit & 0x800000) != 0) ? 0x111 : 0x112;
            break;
        }
        case 0x7F:
        case 0x80:
            code = 0x111;
            break;
        case 0x82:
            if (nm::view::WrestlerView(target).phase() < 3 && (nm::view::WrestlerView(target).area_bits() & 1u) != 0) {
                code = 0x119;
            }
            break;
        default:
            break;
        }
    } else {
        if (native::gam_special_move_available(wrestler, (s32)target, 0x113) != 0) {
            return 0x113;
        }
        if ((nm::view::WrestlerView(target).flags_80() & 8u) != 0) {
            code = 0x112;
        }
    }

    if (code == 0x111) moveset_bit = 0x20000;
    if (code == 0x112) moveset_bit = 0x40000;
    if (code == 0x119) moveset_bit = 0x400000;
    u32 match_info = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
    return ((nm::view::MatchInfoView(match_info).move_bits() & moveset_bit) != 0) ? code : 0;
}

// func_800E866C (wrestler_state_51_stagger_recover)
// Wrestler state 51 (stagger, then recover): plays animation 0x3112 followed by
// 0x3113 and returns to the standing state. Collision with other wrestlers, walls
// and reversal button tracking run every frame.
void glc_wrestler_state_51_stagger_recover(P<void> step) {
    native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000, 0, 0xFFFFE);
    native::gwm_track_reversal_buttons(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (s32)nm::view::StepContextView(step).controls_held(), (s32)nm::view::StepContextView(step).controls_pressed(), 1);

    s32 his_record = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    if (phase == 0 || phase == 1) {
        bool start_anim = (phase == 0);
        s32 file = 0x3112;
        if (phase == 1) {
            s32 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
            file = 0x3113;
            start_anim = (frames_left <= 0);
        } else {
        }
        if (start_anim) {
            native::ama_start_animation(his_record, file, 1);
            s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
        }
    } else if (phase == 2) {
        s32 frames_left = nm::view::WrestlerView(his_record).anim_frames_left();
        if (frames_left <= 0) {
            native::wh_change_state(his_record, 1);
        }
    } else {
    }
}

// func_801332F0 (wrestler_state_134_grapple_from_outside)
// Wrestler state 134 (grapple started from outside the ring): phase 0 places the
// pair at ringside, phases 0/1 run a short slide, phase 2 keeps the pair out of
// walls (carrying the man in some target states) until the animation ends.
void glc_wrestler_state_134_grapple_from_outside(P<void> step) {
    u32 his_record = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his_record).phase();
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            native::gwm_place_ringside_grapple_pair((s32)step);
            u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
        } else {
        }
        if (native::gta_step_short_slide((s32)step) != 0) {
            u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
        }
    } else if (phase == 2) {
        u32 target = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        if ((nm::view::WrestlerView(target).state_counter() & 6u) != 0 || (nm::view::WrestlerView(target).area_bits() & 0x3C0u) != 0) {
            native::misc_push_out_of_walls_carrying_until_frame(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x40800000, 0, 2);
        } else {
            native::ama_push_out_of_walls_with_partners((s32)his_record, (s32)target, 0, 0);
        }
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_8013A63C (check_dive_reach_contact)
// During a dive: looks for a wrestler touched within a reach that shrinks as the
// animation runs out. While `airborne` the check runs every frame; otherwise only
// after the move's window end frame. A dive that ends lying down gets flags 0x6000.
void glc_check_dive_reach_contact(P<void> wrestler, s32 airborne) {
    bool check = (airborne != 0);
    f32 reach_f = 0.0f;
    if (check) {
        f32 ratio = (f32)nm::view::WrestlerView(wrestler).anim_frames_left() / (f32)(s32)nm::view::WrestlerView(wrestler).anim_param();
        f64 reach = (f64)ratio * nm::f64_8_3() + nm::f64_6();
        reach_f = (f32)reach;
    } else {
        s32 win_end = nm::view::WrestlerView(wrestler).window_end_frame();
        if (win_end < (s32)nm::view::WrestlerView(wrestler).anim_frame()) {
            f32 ratio = (f32)nm::view::WrestlerView(wrestler).anim_frames_left() / (f32)((s32)nm::view::WrestlerView(wrestler).anim_param() - win_end);
            f64 reach = (f64)ratio * nm::f64_8_4() + nm::f64_6_2();
            reach_f = (f32)reach;
            check = true;
        }
    }

    if (check) {
        native::wh_find_touching_wrestler((s32)wrestler, nm_arg<s32>(reach_f));
        if (native::sh_end_pose_is_lying(wrestler) != 0) {
            nm::view::WrestlerView(wrestler).flags_8a() = (u16)(nm::view::WrestlerView(wrestler).flags_8a() | 0x6000u);
        }
    }
}

// func_801240F4 (wrestler_state_8_running_weapon_strike)
// Wrestler state 8 (running strike with a weapon): phase 0 starts the swing for the
// weapon kind and sets move 0x6D; until a target is found each frame looks for one
// and applies the strike; then waits for the animation to end.
void glc_wrestler_state_8_running_weapon_strike(P<void> step) {
    u32 wrestler = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 weapon_kind = native::pmc_held_weapon_kind(P<void>(wrestler));
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (weapon_kind * 5) + 0x30CC, 1);
            native::wrs_set_current_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x6D);
            u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
            wrestler = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        s32 strike_target = native::gla_find_strike_target((s32)wrestler, 0, 3);
        if (strike_target != -1) {
            u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
            native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), strike_target, 0x400);
        }
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
    } else if (phase == 2) {
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_8013AF04 (byte_list_matches_pair)
// Tests whether a compact condition list matches a pair of values. The list starts
// with a kind byte (changeable mid-list with a 0xFF escape); depending on the kind
// each item compares one byte with the pair's first value, two bytes with both
// values in either order, or tests the first value for zero. Returns 1 on a match.
s32 glc_byte_list_matches_pair(P<void> list, P<void> pair) {
    u8 kind = *P<u8>(list);
    u32 at = list.a + 1u;
    u8 cur = *P<u8>(at);
    s32 found = 0;
    while (cur != 0u && found == 0) {
        if (cur == 0xFFu) {
            kind = nm::view::CharPairView(at).c1();
            at += 2u;
        }
        u32 kind_idx = (u32)kind - 9u;
        switch (kind_idx) {
        case 1u:
        case 13u:
            if (nm::view::Span2iView(pair).start() == (s32)*P<u8>(at)) {
                found = 1;
            }
            break;
        case 0u:
        case 2u:
        case 14u:
        case 16u: {
            s32 b0 = *P<u8>(at);
            s32 b1 = nm::view::CharPairView(at).c1();
            s32 p0 = nm::view::Span2iView(pair).start();
            s32 p1 = nm::view::Span2iView(pair).end();
            if ((p0 == b0 && p1 == b1) || (p1 == b0 && p0 == b1)) {
                found = 1;
            }
            at += 1u;
            break;
        }
        case 3u:
        case 15u: {
            if (nm::view::Span2iView(pair).start() == 0) {
                found = 1;
            }
            s32 v = native::util_always_zero_8000A7D0();
            if (v == (s32)((u32)*P<u8>(at) - 1u)) {
                found = 1;
            }
            break;
        }
        default:
            break;
        }
        at += 1u;
        cur = *P<u8>(at);
    }
    return found;
}

// func_80143840 (wrestler_state_142_put_held_object_down)
// Wrestler state 142 (putting a held object down): starts the animation for the
// object kind and a slide; in phase 2 the object is released on frame 10 and the
// state ends with the animation.
void glc_wrestler_state_142_put_held_object_down(P<void> step) {
    u32 wrestler = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 weapon_kind = native::pmc_held_weapon_kind(P<void>(wrestler));
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), weapon_kind + 0x30AD, 2);
            native::glc2_start_placement_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, 0);
            u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
            wrestler = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        } else {
        }
        if (native::chs_step_timed_slide((s32)wrestler, 0) != 0) {
            u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
        }
    } else if (phase == 2) {
        s32 anim_frame = nm::view::WrestlerView(wrestler).anim_frame();
        if (anim_frame == 0xA) {
            native::cfg_release_held_object((s32)wrestler, 2);
        }
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_8011B518 (music_entry_at)
// Music list entry `n` (page text file 0x4A53); see glc_music_or_video_entry_at.
s32 glc_music_entry_at(s32 n, s32 out, s32 count, P<s16> unlocked) {
    return glc_music_or_video_entry_at(0x4A53, n, out, count, unlocked);
}

// func_8011B63C (video_entry_at)
// Video list entry `n` (page text file 0x4A54); see glc_music_or_video_entry_at.
s32 glc_video_entry_at(s32 n, s32 out, s32 count, P<s16> unlocked) {
    return glc_music_or_video_entry_at(0x4A54, n, out, count, unlocked);
}

// func_8012A034 (wrestler_state_161_running_grappled_man)
// Wrestler state 161 (the man being grappled on the run): slides into position
// relative to the attacker and plays the animation paired with the attacker's
// (his file + 1); then handles object breaks and waits for the animation to end.
void glc_wrestler_state_161_running_grappled_man(P<void> step) {
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0, 0);
    s32 wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            native::glc2_start_placement_slide(wrestler, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0);
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 file = (s32)nm::view::WrestlerView(tgt).anim_file() + 1;
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 2);
            s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
            wrestler = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        } else {
        }
        if (native::chs_step_timed_slide(wrestler, 0) != 0) {
            s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
        }
    } else if (phase == 2) {
        native::maf_break_backstage_object_at_impact(wrestler);
        native::maf_on_animation_ending((s32)step, 0x7A00);
    } else {
    }
}

// func_80132AE8 (read_attack_input)
// Summarises a slot's recent A/B button history into a flag byte. While a button
// is held: bit 0 once it has been held for 8 frames, 0x10 if both are held, 4 for
// A, 8 for B, 0x20 with a d-pad direction. After release: bit 1 plus the same
// A/B/d-pad bits from the most recent press within the last 9 frames.
void glc_read_attack_input(s32 slot, P<u8> out) {
    u32 hist = nm::addr::control_histories + (u32)(slot * 0x38);
    const nm::view::ControlHistoryView ch(hist);
    u8 res = 0u;
    u16 held = ch.held();
    if ((held & 0xC000u) != 0) {
        s32 i = 0;
        while (i < 8 && (ch.held_ring_at(static_cast<u32>(i)) & 0xC000u) != 0) {
            i += 1;
        }
        if (i >= 8) {
            res = 1u;
            if ((ch.held() & 0xC000u) == 0xC000u) {
                res |= 0x11u;
            }
            if ((ch.held() & 0x8000u) != 0) {
                res |= 4u;
            }
            if ((ch.held() & 0x4000u) != 0) {
                res |= 8u;
            }
            if ((ch.held() & 0xF00u) != 0) {
                res |= 0x20u;
            }
        }
    } else {
        res = 2u;
        for (s32 same = 1; same < 0xA; ++same) {
            u16 entry = ch.held_ring_at(static_cast<u32>(same));
            if ((entry & 0xC000u) != 0) {
                if ((entry & 0x8000u) != 0) {
                    res |= 4u;
                }
                if ((entry & 0x4000u) != 0) {
                    res |= 8u;
                }
                if ((entry & 0xF00u) != 0) {
                    res |= 0x20u;
                }
                break;
            }
        }
    }
    nm::state::write_u8_or_wrestler_attack_input(out.a, res);
}

// func_8013E4C4 (try_b_strike)
// Handles pressing B (strike). In the ring/arena areas it picks a state from the
// target's situation: 0x28/0x61 against a lying target in front within 60 units
// (weapon/no weapon), 0x29 against certain targets within 120 units, else the plain
// strike state 0x22. On the apron it starts an apron attack, and on the cage wall
// (area 0x400) state 0xCC when the target is in the ring. Returns 1 if handled.
s32 glc_try_b_strike(P<void> step) {
    s32 reach_angle = 0;

    u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(self).flags_8a() = (u16)(nm::view::WrestlerView(self).flags_8a() & 0xFF7Fu);
    if ((nm::view::StepContextView(step).controls_held() & 0x4000u) == 0) {
        return 0;
    }

    u32 self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u16 area_bits = nm::view::WrestlerView(self2).area_bits();
    if ((area_bits & 0x3C5u) != 0) {
        u32 target = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 state = -1;
        if ((area_bits & nm::view::WrestlerView(target).area_bits() & 0x3C5u) != 0) {
            bool matched_first = false;
            if ((nm::view::WrestlerView(target).flags_80() & 8u) != 0 &&
                native::agm_within_reach_native(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 120.0f, &reach_angle, 0) != 0) {
                native::awa_facing_after_turning_file(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0);
                s32 ang = reach_angle;
                s32 facing = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing();
                s32 diff = native::math_angle_difference(facing, ang);
                s32 mag = native::math_iabs(diff);
                reach_angle = mag;
                if (mag < 0x155) {
                    self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    state = ((nm::view::WrestlerView(self2).held_flags() & 1u) != 0) ? 0x28 : 0x61;
                    matched_first = true;
                }
            }
            if (!matched_first) {
                u32 s_cur = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u32 t_cur = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                if ((nm::view::WrestlerView(s_cur).area_bits() & nm::view::WrestlerView(t_cur).area_bits() & 0x3C5u) != 0 &&
                    native::agm_within_reach_native((s32)s_cur, P<void>(t_cur), 120.0f, &reach_angle, 1) != 0) {
                    s32 ang = reach_angle;
                    s32 facing = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing();
                    s32 diff = native::math_angle_difference(ang, facing);
                    s32 mag = native::math_iabs(diff);
                    reach_angle = mag;
                    if (mag < 0x200) {
                        u32 tgt2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                        if ((nm::view::WrestlerView(tgt2).state_bits_f6() & 5u) != 0 ||
                            ((s32)nm::view::WrestlerView(tgt2).flags_80_word() & 0x02400000) == 0x400000) {
                            self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                            state = 0x29;
                        }
                    }
                }
            }
        }
        if (state < 0) {
            self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            state = 0x22;
            if (nm::view::WrestlerView(self2).state() == 0x1B) {
                nm::view::WrestlerView(self2).flags_8a() = (u16)(nm::view::WrestlerView(self2).flags_8a() | 0x80u);
                self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            }
        }
        native::wh_change_state((s32)self2, state);
        return 1;
    }

    if ((area_bits & 2u) != 0) {
        native::ama_start_apron_attack((s32)step);
        return 1;
    }
    if ((area_bits & 0x400u) != 0) {
        if ((nm::view::WrestlerView(nm::view::StepContextView(step).target_record()).area_bits() & 1u) != 0) {
            native::wh_change_state((s32)self2, 0xCC);
            return 1;
        }
        return 0;
    }
    return 0;
}

// func_8003ED98 (pfs_corrupted)
// Controller pak consistency check: counts how many inode entries across the
// relevant banks point at the same page. Returns 2 as soon as two are found (the
// file system is corrupted), an I/O error code if a bank cannot be read, otherwise
// the count (0 or 1).
s32 glc_pfs_corrupted(P<void> pfs, s32 page, P<void> cache) {
    s32 page_hi = page >> 0x10;
    u32 page_u16 = (u32)page_hi & 0xFFFFu;
    u32 target_bank = page_u16 >> 8;
    s32 match_count = 0;

    if (nm::view::OSPfsView(pfs).banks() == 0u) {
        return 0;
    }

    for (u32 bank_idx = 0;; ++bank_idx) {
        u32 bank = bank_idx & 0xFFu;
        if (bank >= (u32)nm::view::OSPfsView(pfs).banks()) {
            return match_count;
        }
        s32 start_page = (bank == 0u) ? nm::view::OSPfsView(pfs).inode_start_page() : 1;
        u32 map_offset = ((u32)(page_hi & 0xFF) >> 2) + ((target_bank & 7u) << 5);
        u8 map_byte = *P<u8>(cache + (s32)map_offset + 0x101);
        if (bank == target_bank || (((s32)map_byte >> (bank & 7u)) & 1) != 0) {
            if (bank != (u32)nm::view::PfsCacheHeaderView(cache).b100()) {
                s32 rw_err = native::maf_pfs_rw_inode((s32)pfs, (s32)cache, 0, (s32)bank);
                if (rw_err != 0 && rw_err != 3) {
                    return rw_err;
                }
                nm::view::PfsCacheHeaderView(cache).b100() = (u8)bank_idx;
            }
            for (s32 idx = start_page; match_count < 2 && idx < 0x80; ++idx) {
                if (*P<u16>(cache + (idx * 2)) == page_u16) {
                    match_count += 1;
                }
            }
            if (match_count >= 2) {
                return 2;
            }
        }
    }
}

// func_8003FDF8 (udiv64_shift_subtract)
// Retired unreachable split fragment (all 64-bit div callers are native overrides in native_rom_os.cpp).
void glc_udiv64_shift_subtract(u32 arg0, u32 arg1, u32 arg2, u32 arg3) {
    (void)arg0; (void)arg1; (void)arg2; (void)arg3;
}

// func_800FBBC0 (ai_choose_both_on_cage_wall)
// AI: chooses a plan when both the AI wrestler and his target are on the cage
// wall. With a successful skill roll it may defend (plan 7) against a nearby
// attacking target, or attack/climb using chances scaled by difficulty, the target's
// state, own spirit and the height difference. If nothing is chosen it falls back to
// plan 0x7C or 0x81 depending on the nearest wall.
void glc_ai_choose_both_on_cage_wall(void) {
    s32 plan = -1;
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
        bool defend_picked = false;
        if ((f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68() < nm::f64_130_18() &&
            nm::view::WrestlerView(nm::ai_target_now()).state() == 0xCC) {
            s32 def_chance = *P<s16>(nm::addr::ai_both_on_wall_defend_chances + (u32)(nm::ai_difficulty_index() * 2));
            if (native::core_chance_in_1000(def_chance) != 0) {
                plan = 7;
                defend_picked = true;
            }
        }
        if (!defend_picked) {
            s32 base_atk = *P<s16>(nm::addr::ai_both_on_wall_attack_chances + (u32)(nm::ai_chance_index() * 2));
            f32 factor = *P<f32>(nm::addr::ai_both_on_wall_attack_factors + (u32)(nm::ai_difficulty() * 4));
            s32 chance = LIFT_TRUNC_W_S((f32)base_atk * factor);
            s32 tgt_state = nm::view::WrestlerView(nm::ai_target_now()).state();
            if (tgt_state == 0xC4) {
                chance += 0x12C;
            } else if (tgt_state == 0xC6) {
                s32 spirit = nm::view::AiRecordView(nm::ai_record_now()).own_spirit_estimate();
                if (spirit >= 0x33) {
                    chance += 0x12C;
                }
                if (spirit < 0x14) {
                    chance -= 0x96;
                }
            }
            u32 self = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
            u32 target = (u32)nm::ref<s32>(nm::addr::ai_target_now);
            if (nm::view::WrestlerView(self).zone_index() == nm::view::WrestlerView(target).zone_index()) {
                if (native::core_chance_in_1000((s32)(s16)chance) != 0) {
                    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
                    f64 est = (f64)nm::view::AiRecordView(ai).estimate_of_68();
                    if (est < nm::f64_250_7()) {
                        if (est < nm::f64_140() &&
                            (f64)nm::view::AiRecordView(ai).reading_90() < nm::f64_180_5()) {
                            plan = 0x84;
                        } else {
                            u32 ai2 = (u32)nm::ref<s32>(nm::addr::ai_record_now);
                            if ((u32)((u16)static_cast<u16>(nm::view::AiRecordView(ai2).own_spirit_estimate()) - 0x14u) >= 0x3Du) {
                                plan = 0x7E;
                                if (nm::f64_180_6() < (f64)nm::view::AiRecordView(ai2).reading_90()) {
                                    f32 self_y = nm::view::WrestlerView(nm::ai_wrestler_now()).body_y();
                                    f32 tgt_y = nm::view::WrestlerView(nm::ai_target_now()).body_y();
                                    plan = (self_y < tgt_y) ? 0x7C : 0x7D;
                                }
                            }
                        }
                    }
                }
            } else if (nm::view::WrestlerView(target).state() != 0xC4 &&
                       nm::view::WrestlerView(self).body_y() < nm::view::WrestlerView(target).body_y()) {
                plan = (native::phys_nearest_wall_kind_400_flag_4((s32)self) != 0) ? 0x82 : 0x7D;
            }
        }
    }

    if (plan < 0) {
        s32 self = nm::ref<s32>(nm::addr::ai_wrestler_now);
        plan = (native::phys_nearest_wall_kind_800_flag_8(P<void>(self)) == 0) ? 0x7C : 0x81;
    }
    native::ai_set_plan(plan);
}

// Host-string mirror of rom_build_symbol_text for glc_make_symbol_text_widget_host.
static void glc_add_symbol_quad_cur(u32& cursor, s32 kind, s32 index, f32 shift, u8 variant) {
    s32 half_w = (variant == 1) ? 7 : ((variant == 2) ? 0xC : 5);
    s32 x0 = LIFT_TRUNC_W_S((f32)(index * 0xA - half_w) + shift);
    s32 x1 = LIFT_TRUNC_W_S((f32)(index * 0xA + half_w) + shift);
    u32 tc = nm::addr::symbol_quad_tex_coords + (u32)(((kind & 0xFF) * 0x10) + ((u32)variant << 6));

    const s16 xs[4] = { (s16)x0, (s16)x1, (s16)x0, (s16)x1 };
    const s16 ys[4] = { -5, -5, 5, 5 };
    u32 v = cursor;
    for (s32 i = 0; i < 4; ++i) {
        nm::view::VertexView(v).x() = xs[i];
        nm::view::VertexView(v).y() = ys[i];
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).flag() = 0;
        nm::view::VertexView(v).s() = (s16)(*P<u16>(tc + (u32)(i * 4 + 0)) << 5);
        nm::view::VertexView(v).t() = (s16)(*P<u16>(tc + (u32)(i * 4 + 2)) << 5);
        nm::view::VertexView(v).r() = (s8)0xFF;
        nm::view::VertexView(v).g() = (s8)0xFF;
        nm::view::VertexView(v).b() = (s8)0xFF;
        nm::view::VertexView(v).a_() = 0;
        v += 0x10;
        cursor = v;
    }
}

static void glc_build_symbol_text_host(P<void> arg0, const u8* text) {
    const s32 str_len = static_cast<s32>(std::strlen(reinterpret_cast<const char*>(text)));
    s32 blanks = 0;
    for (s32 i = 0; i < str_len; ++i) {
        if (text[i] == 0x20u || text[i] == 9u) {
            ++blanks;
        }
    }
    s32 vis_count = str_len - blanks;
    if (vis_count == 0) {
        return;
    }
    if (vis_count >= 0x20) {
        vis_count = 0x1F;
    }
    const s32 needed_vtx = vis_count * 4;
    if ((s32)(*P<s8>(arg0 + 0x1B)) < needed_vtx) {
        const s32 old_vtx_buf = *P<s32>(arg0 + 0xC);
        if (old_vtx_buf != 0) {
            native::mem_heap_free(old_vtx_buf);
            *P<s32>(arg0 + 0xC) = 0;
        }
        *P<s8>(arg0 + 0x1B) = static_cast<s8>(needed_vtx);
        *P<s32>(arg0 + 0xC) = nm_arg<s32>(native::mem_heap_alloc((s32)(vis_count << 0x1A) >> 0x14));
    }

    auto emit = [](u32& dl, u32 w0, u32 w1) {
        nm::view::GfxView(dl).w0() = static_cast<s32>(w0);
        nm::view::GfxView(dl).w1() = static_cast<s32>(w1);
        dl += 8u;
    };

    u32 dl = *P<u32>(arg0 + 0x10);
    u32 vtx_cursor = static_cast<u32>(*P<s32>(arg0 + 0xC));
    emit(dl, 0xE3000A01u, 0u);
    emit(dl, 0xFC40C281u, 0xFF87FFFFu);
    emit(dl, 0xE200001Cu, 0x00504240u);
    emit(dl, 0xE3001001u, 0x00008000u);
    emit(dl, 0xE3000800u, 0x00800000u);

    const f32 origin_x = -(f32)(str_len - 1) * 5.0f;
    P<void> pic_handle(0u);
    s32 quad_idx = 0;
    for (s32 char_idx = 0; char_idx < str_len; ++char_idx) {
        const s32 ch = static_cast<s32>(text[char_idx]);
        s32 tex_w = 0x10;
        s32 tex_h = 0x10;
        bool emit_dl = true;
        if (static_cast<u32>(ch - 0x20) < 0x36u) {
            s32 sym_rot = 0;
            u8 wide_kind = 0;
            int add_quad_mode = 0;
            switch (ch) {
            case 0x28: sym_rot = 0; pic_handle = P<void>(nm::addr::menu_picture_handle_6); add_quad_mode = 1; break;
            case 0x29: sym_rot = 2; pic_handle = P<void>(nm::addr::menu_picture_handle_6); add_quad_mode = 1; break;
            case 0x41: sym_rot = 0; pic_handle = P<void>(nm::addr::menu_picture_handle_0); add_quad_mode = 1; break;
            case 0x42: sym_rot = 0; pic_handle = P<void>(nm::addr::menu_picture_handle_1); add_quad_mode = 1; break;
            case 0x43: sym_rot = 2; pic_handle = P<void>(nm::addr::menu_picture_handle_2); add_quad_mode = 1; break;
            case 0x33: sym_rot = 0; pic_handle = P<void>(nm::addr::menu_picture_handle_3); add_quad_mode = 1; break;
            case 0x50: sym_rot = 0; pic_handle = P<void>(nm::addr::menu_picture_handle_4); add_quad_mode = 1; break;
            case 0x55: sym_rot = 0; pic_handle = P<void>(nm::addr::menu_picture_handle_5); add_quad_mode = 1; break;
            case 0x44: sym_rot = 2; pic_handle = P<void>(nm::addr::menu_picture_handle_5); add_quad_mode = 1; break;
            case 0x4C: sym_rot = 3; pic_handle = P<void>(nm::addr::menu_picture_handle_5); add_quad_mode = 1; break;
            case 0x52: sym_rot = 1; pic_handle = P<void>(nm::addr::menu_picture_handle_5); add_quad_mode = 1; break;
            case 0x38: sym_rot = 0; pic_handle = P<void>(nm::addr::menu_picture_handle_8); add_quad_mode = 1; break;
            case 0x32: sym_rot = 2; pic_handle = P<void>(nm::addr::menu_picture_handle_8); add_quad_mode = 1; break;
            case 0x34: sym_rot = 3; pic_handle = P<void>(nm::addr::menu_picture_handle_8); add_quad_mode = 1; break;
            case 0x36: sym_rot = 1; pic_handle = P<void>(nm::addr::menu_picture_handle_8); add_quad_mode = 1; break;
            case 0x2B: sym_rot = 0; pic_handle = P<void>(nm::addr::menu_picture_handle_7); add_quad_mode = 1; break;
            case 0x46:
                pic_handle = P<void>(nm::addr::menu_picture_handle_9);
                tex_w = 0x30;
                tex_h = 0x20;
                wide_kind = 1;
                add_quad_mode = 2;
                break;
            case 0x54:
                pic_handle = P<void>(nm::addr::menu_picture_handle_10);
                tex_w = 0x20;
                tex_h = 0x10;
                wide_kind = 2;
                add_quad_mode = 2;
                break;
            case 0x48:
                pic_handle = P<void>(nm::addr::menu_picture_handle_11);
                tex_w = 0x20;
                tex_h = 0x10;
                wide_kind = 2;
                add_quad_mode = 2;
                break;
            case 0x20:
                emit_dl = false;
                break;
            default:
                break;
            }
            if (add_quad_mode == 1) {
                glc_add_symbol_quad_cur(vtx_cursor, sym_rot, char_idx, origin_x, 0);
            } else if (add_quad_mode == 2) {
                glc_add_symbol_quad_cur(vtx_cursor, 0, char_idx, origin_x, wide_kind);
            }
        }
        if (emit_dl) {
            const u32 pal_phys = static_cast<u32>(*P<s32>(pic_handle + 4)) - 0x80000000u;
            const u32 tex_phys = static_cast<u32>(*P<s32>(pic_handle)) - 0x80000000u + 8u;
            const s32 row_w_adj = (tex_w < 0) ? (tex_w + 0xF) : tex_w;
            const s32 row_qwords = row_w_adj >> 4;
            const s32 dxt_num = (row_qwords > 0) ? (row_qwords + 0x7FF) : 0x800;
            s32 texels_m1 = (static_cast<s32>(static_cast<u32>(tex_w * tex_h) >> 2)) - 1;
            if (texels_m1 >= 0x800) {
                texels_m1 = 0x7FF;
            }
            const u32 texels_bits = static_cast<u32>((texels_m1 & 0xFFF) << 0xC);
            const u32 dxt = static_cast<u32>(((row_qwords > 0) ? LIFT_DIV(dxt_num, row_qwords) : dxt_num) & 0xFFF);

            emit(dl, 0xFD100000u, pal_phys);
            emit(dl, 0xE8000000u, 0u);
            emit(dl, 0xF5000100u, 0x07000000u);
            emit(dl, 0xE6000000u, 0u);
            emit(dl, 0xF0000000u, 0x0703C000u);
            emit(dl, 0xE7000000u, 0u);
            emit(dl, 0xFD500000u, tex_phys);
            emit(dl, 0xF5500000u, 0x07080200u);
            emit(dl, 0xE6000000u, 0u);
            emit(dl, 0xF3000000u, texels_bits | 0x07000000u | dxt);
            emit(dl, 0xE7000000u, 0u);
            emit(dl, static_cast<u32>(tex_w << 5) | 0xF5400000u, 0x00080200u);
            emit(dl, 0xF2000000u, static_cast<u32>(((((tex_w - 1) * 4) & 0xFFF) << 0xC) | (((tex_h - 1) * 4) & 0xFFF)));
            const s32 vtx_base = *P<s32>(arg0 + 0xC);
            const s32 vtx_off = quad_idx << 6;
            quad_idx += 1;
            emit(dl, 0x01004008u, static_cast<u32>(native::os_virtual_to_physical(vtx_base + vtx_off)));
            emit(dl, 0x06000402u, 0x00020406u);
        }
    }

    emit(dl, 0xE7000000u, 0u);
    emit(dl, 0xE3000800u, 0u);
    emit(dl, 0xDF000000u, 0u);
}

// Host-string variant of glc_make_symbol_text_widget.
void glc_make_symbol_text_widget_host(s32 pool, s32 index, s32 x, s32 y, s32 arg4, s32 arg5, const u8* text, s32 parent, s32 after) {
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    if (parent != -1) {
        s32 parent_w = native::pmc_menu_widget_pointer(pool, parent);
        if (parent_w == 0) {
            return;
        }
        native::menu_add_widget_child(parent_w, widget);
    } else if (after != parent) {
        s32 after_w = native::pmc_menu_widget_pointer(pool, after);
        if (after_w == 0) {
            return;
        }
        native::menu_append_widget_sibling(after_w, widget);
    }

    u32 draw_obj = (u32)static_cast<s32>(P<void>(nm::view::WidgetView(widget).draw_object()).a);
    nm::view::WidgetView(widget).mode() = (s8)0x80;
    nm::view::WidgetView(widget).effects() = 0;
    if (draw_obj != 0u) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;
    }
    u32 dl = (u32)static_cast<s32>(P<void>(nm::view::WidgetView(widget).display_list()).a);
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    nm::view::WidgetView(widget).scale_x() = 1.0f;
    s32 scale_x_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_x()));
    nm::view::WidgetView(widget).x() = (f32)x;
    nm::view::WidgetView(widget).unknown_21() = 1;
    nm::view::WidgetView(widget).y() = (f32)y;
    nm::view::WidgetView(widget).angle() = 0.0f;
    nm::view::WidgetView(widget).scale_y() = 1.0f;
    s32 scale_y_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_y()));
    s32 x_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).x()));
    s32 y_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).y()));
    s32 angle_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).angle()));

    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm_arg<f32>(x_bits), nm_arg<f32>(y_bits), nm_arg<f32>(angle_bits), nm_arg<f32>(scale_x_bits), nm_arg<f32>(scale_y_bits));
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));
    glc_build_symbol_text_host(P<void>((u32)(widget + 8)), text);
}

// func_8013AF70 (make_symbol_text_widget)
// Creates a text widget built from symbol text: links it under `parent` (or after
// sibling `after`), resets its mode, effects and transform to position (x, y) with
// unit scale, builds its matrix, releases any old picture and builds the text.
void glc_make_symbol_text_widget(s32 pool, s32 index, s32 x, s32 y, s32 arg4, s32 arg5, s32 text, s32 parent, s32 after) {
    s32 widget = native::pmc_menu_widget_pointer(pool, index);
    if (widget == 0) {
        return;
    }

    if (parent != -1) {
        s32 parent_w = native::pmc_menu_widget_pointer(pool, parent);
        if (parent_w == 0) {
            return;
        }
        native::menu_add_widget_child(parent_w, widget);
    } else if (after != parent) {
        s32 after_w = native::pmc_menu_widget_pointer(pool, after);
        if (after_w == 0) {
            return;
        }
        native::menu_append_widget_sibling(after_w, widget);
    }

    u32 draw_obj = (u32)static_cast<s32>(P<void>(nm::view::WidgetView(widget).draw_object()).a);
    nm::view::WidgetView(widget).mode() = (s8)0x80;
    nm::view::WidgetView(widget).effects() = 0;
    if (draw_obj != 0u) {
        nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;    }
    u32 dl = (u32)static_cast<s32>(P<void>(nm::view::WidgetView(widget).display_list()).a);
    nm::view::GfxView(dl).w0() = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;

    nm::view::WidgetView(widget).scale_x() = 1.0f;
    s32 scale_x_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_x()));
    nm::view::WidgetView(widget).x() = (f32)x;
    nm::view::WidgetView(widget).unknown_21() = 1;
    nm::view::WidgetView(widget).y() = (f32)y;
    nm::view::WidgetView(widget).angle() = 0.0f;    nm::view::WidgetView(widget).scale_y() = 1.0f;
    s32 scale_y_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).scale_y()));
    s32 x_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).x()));
    s32 y_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).y()));
    s32 angle_bits = std::bit_cast<s32>(static_cast<f32>(nm::view::WidgetView(widget).angle()));

    f32 widget_mtx[4][4];
    native::chs_make_widget_matrix_native(widget_mtx, nm_arg<f32>(x_bits), nm_arg<f32>(y_bits), nm_arg<f32>(angle_bits), nm_arg<f32>(scale_x_bits), nm_arg<f32>(scale_y_bits));
    native::math_mtx_mul_f_to_rdram(widget_mtx, nm::addr::widget_base_matrix, static_cast<u32>(widget + 0xA4));
    native::sls_release_widget_picture(P<void>(widget + 0xE4));
    native::rom_build_symbol_text(P<void>((u32)(widget + 8)), text);
}

// func_800EFB70 (wrestler_state_202_jolted_on_cage_wall)
// Wrestler state 202 (jolted while on the cage wall): plays the jolt animation and
// its follow-up; when that ends, works out how long he stays down, starts the hang
// animation and moves to state 0xC6.
void glc_wrestler_state_202_jolted_on_cage_wall(P<void> step, s32 arg3) {
    u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    if (phase == 0 || phase == 2) {
        s32 file = (phase == 0) ? 0x323B : 0x323C;
        s32 kind = (phase == 0) ? 0xE : 9;
        native::ama_start_animation((s32)self, file, kind);
        u32 self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(self2).phase() + 1;
        nm::view::WrestlerView(self2).phase() = next_phase;
    } else if (phase == 1) {
        native::maf_on_animation_ending((s32)step, 0);
    } else if (phase == 3) {
        s32 frames_left = nm::view::WrestlerView(self).anim_frames_left();
        if (frames_left <= 0) {
            native::gcf_track_mash_presses((s32)self, 0, 0, arg3);
            s32 down_time = native::gce_compute_down_time(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(0u), 0xAu, 0);
            nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).down_timer() = (s16)down_time;
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x323E, 9);
            native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xC6);
            u32 self4 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(self4).phase() = 1;
        }
    } else {
    }
}

// func_800F9894 (ai_pick_ground_move_on_lying_target)
// AI: picks what to do to a target lying on the mat for the given move-list slot.
// Out of reach it plans to approach (0x30). In reach it defaults to plan 0x17 but,
// on a 40% roll, picks a random usable ground move and, if that move has a follow-up
// entry, sets plan 0x6E with it. Returns 0 only if another wrestler is already
// attacking the target.
s32 glc_ai_pick_ground_move_on_lying_target(s32 slot) {
    s32 usable_moves[16]{};
    s32 rest_moves[16]{};

    if (native::sls_ai_target_under_attack_by_other() != 0) {
        return 0;
    }

    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    s32 plan = 0x30;
    if (!(nm::view::AiRecordView(ai).reach_distance() < nm::view::AiRecordView(ai).target_distance())) {
        s32 strong_count;
        if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0) {
            strong_count = *P<s16>(nm::addr::ai_move_list_counts + (u32)(slot * 0xC));
        } else {
            strong_count = 0;
            for (s32 i = 0; i < (s32)*P<s16>(nm::addr::ai_move_list_counts + (u32)(slot * 0xC)); ++i) {
                if (*P<s16>(nm::addr::ai_move_list_a + (u32)(i * 4 + slot * 0x30)) >= 0xEC) {
                    strong_count += 1;
                }
            }
        }
        s32 split_count = native::ai_split_move_list_native(strong_count, usable_moves, rest_moves, P<void>(nm::addr::ai_move_list_a + (u32)(slot * 0x30)));
        plan = 0x17;
        if (native::core_chance_in_1000(0x190) != 0 && split_count != 0) {
            s32 rnd = native::math_random_0_to_999();
            if (strong_count > 0) {
                s32 idx = glc_safe_rem(rnd, split_count);
                s32 picked_move = usable_moves[idx];
                for (s32 off = 0; off < strong_count * 4; off += 4) {
                    if (picked_move == (s32)*P<s16>(nm::addr::ai_lying_move_follow_up_rows + (u32)off)) {
                        s32 follow_up = *P<s16>(nm::addr::ai_lying_move_follow_up_rows_0_plan + (u32)off);
                        native::ai_set_plan_with_follow_up(0x6E, follow_up);
                        return 1;
                    }
                }
            }
        }
    }
    native::ai_set_plan(plan);
    return 1;
}

// func_80032D6C (al_resample_param)
// Audio resampler parameter handler: sets the source filter (1), resets its state
// on start (4), stores the pitch ratio (7), switches to unity pitch (8), marks
// motion on stop (9); start, stop and all other parameters are forwarded to the
// source filter. Returns 0.
s32 glc_al_resample_param(P<void> filter, s32 param_id, s32 param) {
    switch (param_id) {
    case 1:
        nm::view::ALResamplerView(filter).source() = P<void>(param);        break;
    case 4: {
        nm::view::ALResamplerView(filter).delta() = 0.0f;        nm::view::ALResamplerView(filter).first() = 1;
        nm::view::ALResamplerView(filter).motion() = 0;
        nm::view::ALResamplerView(filter).unity_pitch() = 0;
        s32 source = static_cast<s32>(P<void>(nm::view::ALResamplerView(filter).source()).a);
        if (source != 0) {
            u32 fn = (u32)nm::view::ALFilterView(source).set_param();
            native::dispatch_al_filter_param_native(fn, P<void>(source), 4, 0);
        }
        break;
    }
    case 7:
        *P<s32>(filter + nm::field::ALResampler::ratio) = param;
        break;
    case 8:
        nm::view::ALResamplerView(filter).unity_pitch() = 1;
        break;
    case 9: {
        nm::view::ALResamplerView(filter).motion() = 1;
        s32 source = static_cast<s32>(P<void>(nm::view::ALResamplerView(filter).source()).a);
        if (source != 0) {
            u32 fn = (u32)nm::view::ALFilterView(source).set_param();
            native::dispatch_al_filter_param_native(fn, P<void>(source), 9, 0);
        }
        break;
    }
    default: {
        s32 source = static_cast<s32>(P<void>(nm::view::ALResamplerView(filter).source()).a);
        if (source != 0) {
            u32 fn = (u32)nm::view::ALFilterView(source).set_param();
            native::dispatch_al_filter_param_native(fn, P<void>(source), param_id, param);
        }
        break;
    }
    }
    return 0;
}

// func_80101BDC (ai_pick_whip_side)
// AI: chooses which rope side (0..3) to whip the opponent towards. Three candidate
// sides come from a table indexed by the AI wrestler's facing; a candidate is
// preferred when the other distances to the ropes are shorter than its own and no
// third wrestler stands in that direction. With no third candidate a random side is
// returned.
s32 glc_ai_pick_whip_side(void) {
    s32 blocked[2] = {-1, -1};
    native::ai_directions_of_third_men_native(blocked);
    s32 octant = native::math_angle_octant(nm::view::WrestlerView(nm::ai_wrestler_now()).facing());
    u32 cand_base = nm::addr::ai_whip_side_candidates + (u32)(octant * 3);
    s32 c0 = nm::view::S8TripleView(cand_base).v0();
    s32 c1 = nm::view::S8TripleView(cand_base).v1();
    s32 c2 = nm::view::S8TripleView(cand_base).v2();

    f32 d0 = native::math_distance_to_rope_side(c0, (s32)nm::addr::ai_own_x);
    f32 d1 = native::math_distance_to_rope_side(c1, (s32)nm::addr::ai_own_x);
    f32 d2 = (c2 == -1) ? native::math_distance_to_rope_side(-1, (s32)nm::addr::ai_own_x) : 0.0f;

    if (d1 < d0 && d2 < d0 && blocked[0] != c0 * 2 && blocked[1] != c0 * 2) {
        return c0;
    }
    if (d2 < d1 && blocked[0] != c1 * 2 && blocked[1] != c1 * 2) {
        return c1;
    }
    if (c2 == -1) {
        s32 rnd = native::math_random_0_to_999();
        s32 adj = (rnd < 0) ? (rnd + 3) : rnd;
        return rnd - ((adj >> 2) * 4);
    }
    return c2;
}

// func_80124720 (wrestler_state_191_strike_down_at_man_outside)
// Wrestler state 191 (striking down at a man outside the ring): phase 0 starts
// animation 0x330B and sets move 0x49; phase 1 searches for a strike target each
// frame and applies the hit; collision and the end-of-animation check run until
// the state finishes.
void glc_wrestler_state_191_strike_down_at_man_outside(P<void> step) {
    u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    if (phase == 0) {
        native::ama_start_animation((s32)self, 0x330B, 3);
        native::wrs_set_current_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x49);
        u32 self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(self2).phase() + 1;
        nm::view::WrestlerView(self2).phase() = next_phase;
    } else if (phase == 1 || phase == 2) {
        if (phase == 1) {
            s32 slot = nm::view::StepContextView(step).slot();
            u32 self3 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 mask = ~(*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4)));
            nm::scene_word() = nm::scene_word() & mask;
            s32 strike_target = native::gla_find_strike_target((s32)self3, 0, 0x1B);
            if (strike_target != -1) {
                u32 self4 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 next_phase = nm::view::WrestlerView(self4).phase() + 1;
                nm::view::WrestlerView(self4).phase() = next_phase;
                native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), strike_target, 0x200000);
            }
        }
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
        native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000, 0, 2);
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_8012E784 (init_number_row)
// Sets up the "number" row of a match set-up page. Rumble-type matches show the
// count in fours (label 0x840); card mode shows `count` directly; other matches use
// the remembered or default entrant count (16 if neither is set). The value is then
// copied into the row's choice, stored choice and bar position.
void glc_init_number_row(P<void> row, s32 count) {
    if ((nm::match_type() & 0x200) != 0) {
        s32 pn_shifted = (s32)((u32)nm::ref<u8>(nm::addr::pages_number) << 24);
        if (pn_shifted > 0) {
            nm::view::MenuRowView(row).value() = (s8)(pn_shifted >> 26);
        } else {
            s32 set_shifted = (s32)((u32)*P<u8>((u32)nm::ref<s32>(nm::addr::match_type_settings) + 2u) << 24);
            if (set_shifted > 0) {
                nm::view::MenuRowView(row).value() = (s8)(set_shifted >> 26);
            } else {
                s32 adj = (count < 0) ? (count + 3) : count;
                nm::view::MenuRowView(row).value() = (s8)(adj >> 2);
            }
        }
        u8 b4b = nm::view::MenuRowView(row).flags_hi();
        nm::view::MenuRowView(row).label() = 0x840;
        nm::view::MenuRowView(row).flags() = (s16)((s32)b4b | 0x1A00);
    } else if (native::ovl_menu_context() == 2) {
        u8 b4b = nm::view::MenuRowView(row).flags_hi();
        nm::view::MenuRowView(row).value() = (s8)count;
        nm::view::MenuRowView(row).label() = 0x801;
        nm::view::MenuRowView(row).flags() = (s16)((s32)b4b | 0xE00);
    } else {
        s8 pn = nm::pages_number();
        if (pn > 0) {
            nm::view::MenuRowView(row).value() = (s8)(pn - 1);
            nm::entrant_count() = (s16)nm::pages_number();
        } else {
            s8 def_n = *P<s8>((u32)nm::ref<s32>(nm::addr::match_type_settings) + 2u);
            if (def_n > 0) {
                nm::view::MenuRowView(row).value() = (s8)(def_n - 1);
                nm::entrant_count() = (s16)*P<s8>((u32)nm::ref<s32>(nm::addr::match_type_settings) + 2u);
            } else {
                nm::entrant_count() = 0x10;
                nm::view::MenuRowView(row).value() = 0xF;
            }
        }
        u8 b4b = nm::view::MenuRowView(row).flags_hi();
        nm::view::MenuRowView(row).label() = 0x801;
        nm::view::MenuRowView(row).flags() = (s16)((s32)b4b | 0x2F00);
    }

    u8 val = static_cast<u8>(nm::view::MenuRowView(row).value());
    nm::view::MenuRowView(row).stored_choice() = val;
    s8 stored = static_cast<s8>(nm::view::MenuRowView(row).stored_choice());
    nm::view::MenuRowView(row).choice() = val;
    nm::view::MenuRowView(row).kind_data() = (s16)(s8)val;
    nm::view::MenuRowView(row).bar_position() = (s16)(stored << 7);
}

// func_8013A1A4 (man_meets_dive)
// Decides what happens when a dive reaches a man. A man flagged as ready (flags_8a
// bit 1) can counter into state 0x68 with a timed reversal; otherwise a man already
// set to catch (state 0x4C early in its slide) or reversing in time catches the
// diver, linking the two and entering state 0x4C phase 3. CPU-flagged men
// (control flag 1) never catch. Returns 1 if the dive was countered or caught.
s32 glc_man_meets_dive(s32 man, s32 diver) {
    native::gam_mark_dive_from_behind(diver, man, 0);
    if (nm::view::WrestlerView(diver).partner_slot_c() == (s32)nm::view::WrestlerView(man).slot()) {
        return 0;
    }

    if ((nm::view::WrestlerView(man).flags_8a() & 2u) != 0) {
        if (nm::view::WrestlerView(man).state() != 0x82 &&
            native::gwm_track_reversal_buttons(man, 0, 0, 2) != 0) {
            native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(man).slot(), 0x15);
            game::count_hit_stat_native(nm_arg<P<void>>(man), nm_arg<P<void>>(diver), nm_arg<u32>(1));
            native::wh_change_state(man, 0x68);
            return 1;
        }
        return 0;
    }

    bool catch_ok = (nm::view::WrestlerView(man).state() == 0x4C && nm::view::WrestlerView(man).slide_steps() < 3);
    if (!catch_ok) {
        catch_ok = (native::gwm_track_reversal_buttons(man, 0, 0, 2) != 0);
    }
    if (!catch_ok || (nm::view::WrestlerView(man).control_flags() & 1u) != 0) {
        return 0;
    }

    native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(man).slot(), 0x15);
    game::count_hit_stat_native(nm_arg<P<void>>(man), nm_arg<P<void>>(diver), nm_arg<u32>(1));
    nm::view::WrestlerView(man).target_slot() = (s32)nm::view::WrestlerView(diver).slot();
    nm::view::WrestlerView(diver).link_slot() = (s32)nm::view::WrestlerView(man).slot();
    nm::view::WrestlerView(diver).target_slot() = (s32)nm::view::WrestlerView(man).slot();
    native::wh_change_state(man, 0x4C);
    nm::view::WrestlerView(man).phase() = 3;
    return 1;
}

// func_8014000C (init_results_page)
// Sets up the post-match results page: in menu contexts 0, 2, 4, 5 and 6 row 0 gets
// label 0x61C and row 1 is enabled; otherwise row 0 gets label 0x61B and row 1 is
// disabled. Remembers the four slots' wrestlers and costumes for a rematch and
// returns screen 0x1D.
s32 glc_init_results_page(void) {
    u32 row0 = (u32)static_cast<s32>(nm::results_page_rows());
    s32 context = nm_arg<s32>(native::ovl_menu_context());
    bool use_rematch_label = (context == 0 || context == 2 || (context >= 4 && context < 7));
    if (use_rematch_label) {
        nm::view::MenuRowView(row0).label_s() = 0x61C;
        nm::view::MenuRowView(row0)[1].flags() = (u16)(nm::view::MenuRowView(row0)[1].flags() & 0xFFF0u);
    } else {
        nm::view::MenuRowView(row0).label_s() = 0x61B;
        nm::view::MenuRowView(row0)[1].flags() = (u16)(nm::view::MenuRowView(row0)[1].flags() | 1u);
    }

    nm::results_page_cursor() = 0;
    nm::view::ScreenRecordView(nm::addr::results_page_screen).cursor_s() = 0;
    for (s32 i = 0; i < 4; ++i) {
        *P<s16>(nm::addr::rematch_superstars + (u32)(i * 2)) = (s16)*P<s32>(nm::addr::match_slot_superstars + (u32)(i * 4));
        *P<s8>(nm::addr::rematch_costumes + (u32)i) = (s8)*P<s32>(nm::addr::match_slot_costumes + (u32)(i * 4));
    }
    return 0x1D;
}

// func_80000F98 (scheduler_audio_thread)
// The scheduler's audio thread loop: waits for an audio task, yields any graphics
// task running on the signal processor, runs the audio task to completion, resumes
// or re-signals the graphics task, then notifies the task's owner. Never returns.
void glc_scheduler_audio_thread(void) {
    s32 audio_msg = 0;
    s32 rsp_msg = 0;

    for (;;) {
        native::os_recv_mesg_native((s32)nm::addr::scheduler_audio_task_queue, &audio_msg, 1);
        // Skip the hardware work once a reset is pending (state bit 1).
        if ((nm::scheduler_reset_state() & 2u) == 0) {
            s32 gfx_state = 0;
            native::rom_os_writeback_dcache_all();
            s32 running_gfx = nm::sched_running_graphics_task();
            if (running_gfx != 0) {
                gfx_state = 2;
                native::os_sp_task_yield();
                native::os_recv_mesg_native((s32)nm::addr::scheduler_rsp_event_queue, &rsp_msg, 1);
                if (native::os_sp_task_yielded() != 0) {
                    gfx_state = 1;
                }
            }
            s32 audio_task = audio_msg;
            nm::scheduler_running_audio_task() = audio_task;
            native::os_sp_task_load();
            native::os_sp_task_start_go(audio_msg + 0x10);
            native::os_recv_mesg_native((s32)nm::addr::scheduler_rsp_event_queue, &rsp_msg, 1);

            s32 pending = nm::ref<s32>(nm::addr::scheduler_running_gfx_task);
            nm::scheduler_running_audio_task() = 0;
            if (pending != 0) {
                native::os_send_mesg((s32)(nm::addr::scheduler_running_audio_task - 0x3D4u), rsp_msg, 1);
            }
            if (gfx_state == 1) {
                native::os_sp_task_load();
                native::os_sp_task_start_go(running_gfx + 0x10);
            } else if (gfx_state == 2) {
                native::os_send_mesg((s32)nm::addr::scheduler_rsp_event_queue, rsp_msg, 1);
            }
        }
        u32 done_task = (u32)audio_msg;
        native::os_send_mesg(nm::view::OSScTaskView(done_task).msg_q(), nm::view::OSScTaskView(done_task).msg(), 1);
    }
}

// func_80108238 (ai_plan_86_sidestep)
// AI plan 86 (sidestep): step 0 picks a direction 90 degrees to either side of the
// target's facing; step 1 holds that direction while standing, may switch to plan
// 0x2F when close, and drops the plan if either wrestler's state changes.
void glc_ai_plan_86_sidestep(void) {
    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();
    if (plan_step == 0) {
        u32 target = (u32)nm::ref<s32>(nm::addr::ai_target_now);
        s32 facing = nm::view::WrestlerView(target).facing();
        s32 octant = native::math_angle_octant(facing);
        s32 step_octant = (native::core_chance_in_1000(0x1F4) == 0) ? (octant - 2) : (octant + 2);
        u32 ai3 = (u32)nm::ref<s32>(nm::addr::ai_record_now);
        u16 stick_bits = *P<u16>(nm::addr::direction_stick_bits + (u32)((step_octant & 7) * 2));
        nm::view::AiRecordView(ai3).built_buttons() = stick_bits;
        s32 next_step = nm::view::AiRecordView(ai3).plan_step() + 1;
        nm::view::AiRecordView(ai3).plan_step() = next_step;
        return;
    }
    if (plan_step != 1) {
        return;
    }

    u32 self = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    s32 state = nm::view::WrestlerView(self).state();
    if (state == 1) {
        u16 area_bits = nm::view::WrestlerView(self).area_bits();
        if ((area_bits & 2u) == 0 && (f64)nm::view::AiRecordView(ai).estimate_of_68() < nm::f64_120_5()) {
            s32 inner = native::core_chance_in_1000(LIFT_TRUNC_W_D((f64)nm::view::AiRecordView(ai).skill_chance() * nm::f64_0p2_3()));
            if (native::core_chance_in_1000(inner) != 0) {
                native::ai_set_plan(0x2F);
                return;
            }
        }
        u32 ai_now = (u32)nm::ref<s32>(nm::addr::ai_record_now);
        u16 built = nm::view::AiRecordView(ai_now).built_buttons();
        nm::view::AiRecordView(ai_now).buttons_held() = built;
    } else {
        native::ai_set_plan(0);
    }

    u32 ai2 = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    s32 saved_state = nm::view::AiRecordView(ai2).target_state_at_plan();
    s32 cur_target_state = nm::view::WrestlerView(nm::ai_target_now()).state();
    if (saved_state != cur_target_state) {
        native::ai_set_plan(0);
    }
}

// func_8011B320 (try_whip_into_wall_or_corner)
// During a whip, checks whether the opponent should be thrown into a corner or a
// wall instead of the ropes. A corner whip needs the ring, grab flag 4, a diagonal
// direction, the right facing and a corner within 100 units. A wall whip needs a
// wall 100 units along the whip direction that the attacker is not facing away from,
// and either the cage-pull case (match flag 0x10000) or a wall with flag 0x100.
// Starts the matching animation and returns 1 when it applies.
static s32 glc_find_wall_at_body_offset_native(P<void> wrestler, const nm::Vec3f& offset) {
    nm::Vec3f seg_start{};
    const auto w = nm::view::WrestlerView(wrestler);
    if (((s32)w.area_bits() & 2) != 0) {
        seg_start.x = w.x();
        seg_start.y = (f32)((f64)w.y() + *P<f64>(nm::addr::f64_seg_start_y_offset_a));
        seg_start.z = w.z();
        if (((s32)w.flags_8a() & 0x800) != 0) {
            s32 dir60 = w.zone_index();
            if (dir60 == 1 || dir60 == 3) {
                seg_start.z = w.body_z();
            } else if (dir60 == 0 || dir60 == 2) {
                seg_start.x = w.body_x();
            }
        }
    } else {
        seg_start.x = w.body_x();
        seg_start.y = (f32)((f64)w.y() + *P<f64>(nm::addr::f64_seg_start_y_offset_b));
        seg_start.z = w.body_z();
    }

    const nm::Vec3f seg_end = native::math_vec3_add_native(seg_start, offset);

    s32 zone_list = nm::view::WrestlerView(wrestler).zone_override();
    if (zone_list == 0) {
        s32 flags82 = (s32)nm::view::WrestlerView(wrestler).area_bits();
        if ((flags82 & 1) != 0) {
            zone_list = nm::addr::arena_ring_wall_list;
        } else if ((flags82 & 2) != 0) {
            s32 off = nm::view::WrestlerView(wrestler).zone_index() * 4;
            zone_list = *P<s32>(nm::addr::wall_list_by_zone_a + static_cast<u32>(off));
        } else if ((flags82 & 4) != 0) {
            s32 area = nm::match_area();
            s32 row = (area < 0xA) ? 0 : (area - 9);
            s32 quad = native::math_quadrant_of_vector((s32)(wrestler.a + 0x120u));
            s32 entry_ptr = (quad * 4) + ((row * 0x10) + (s32)LIFT_BASE(arena_zone_table, nm::addr::ring_zone_table, nm::addr::ring_zone_table));
            zone_list = *P<s32>(P<void>(entry_ptr));
        } else if ((flags82 & 0x40) != 0) {
            const u32 t2_top = native::arena_table2_zone_top();
            zone_list = (t2_top != 0u && nm::view::WrestlerView(wrestler).x() >= 0.0f)
                ? (s32)t2_top
                : (s32)LIFT_BASE(arena_zone_top, nm::addr::arena_zone_top_default, nm::addr::arena_zone_top_default);
        } else if ((flags82 & 0x80) != 0) {
            zone_list = nm::addr::arena_backstage_wall_list_a;
        } else if ((flags82 & 0x100) != 0) {
            zone_list = nm::addr::arena_backstage_wall_list_b;
        } else if ((flags82 & 0x400) != 0) {
            s32 off = nm::view::WrestlerView(wrestler).zone_index() * 4;
            zone_list = *P<s32>(nm::addr::wall_list_by_zone_b + static_cast<u32>(off));
        } else {
            zone_list = nm::addr::arena_backstage_wall_list_c;
        }
    }

    const auto wf_w = nm::view::WrestlerView(wrestler);
    const s32 wf_slot = static_cast<s32>(wf_w.slot());
    const bool wf_hiac_filter = native::hiac_is_active();
    const bool wf_crowd_filter = native::arena_crowd_brawl_active() &&
        ((static_cast<u16>(wf_w.area_bits()) & 4u) != 0u) && ((static_cast<u16>(wf_w.area_bits()) & 1u) == 0u);
    const bool wf_on_crowd = wf_crowd_filter && native::crowd_slot_on_crowd_side(wf_slot);

    P<void> span = *P<P<void>>(P<void>(zone_list));
    s32 hit_wall = 0;
    while (span.a != 0 && hit_wall == 0) {
        s32 wall = *P<s32>(span);
        for (;;) {
            bool skip_wall = false;
            if (wf_hiac_filter &&
                native::hiac_should_skip_wall(wf_slot, nm::view::WallRecordView(static_cast<u32>(wall)).wall_number())) {
                skip_wall = true;
            }
            if (!skip_wall && wf_crowd_filter) {
                const u16 wfl = nm::view::WallRecordView(static_cast<u32>(wall)).flags();
                const bool is_outer = (wfl & crowd_brawl::kWallBarricadeOuter) != 0u;
                const bool is_inner = ((wfl & 0x1020u) == 0x1020u) && !is_outer;
                skip_wall = wf_on_crowd ? is_inner : (is_outer || (wfl & crowd_brawl::kWallCrowdPeople) != 0u);
            }
            if (!skip_wall && native::maf_segment_hits_wall_quad_native(seg_start, seg_end, P<void>(wall), nullptr, nullptr, 0) != 0) {
                hit_wall = wall;
                break;
            }
            s32 last_wall = nm::view::PairWordView(span).second();
            if (wall == last_wall) {
                break;
            }
            wall = nm::view::WallRecordView(wall).next();
        }
        zone_list += 4;
        if (hit_wall == 0) {
            span = *P<P<void>>(P<void>(zone_list));
        }
    }

    if (hit_wall == 0) {
        return 0;
    }
    nm::view::WrestlerView(wrestler).nearest_wall() = P<void>(hit_wall);
    nm::view::WrestlerView(wrestler).second_wall() = P<void>(hit_wall);
    return (s32)nm::view::WallRecordView(hit_wall).kind() & 0xF00;
}

s32 glc_try_whip_into_wall_or_corner(P<void> step, u32 direction) {
    u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if ((nm::view::WrestlerView(self).area_bits() & 1u) != 0 && (nm::view::WrestlerView(self).grab_flags() & 4) != 0 && (direction & 1u) != 0) {
        s32 corner_idx = (s32)(direction + (direction >> 31)) >> 1;
        s32 diff = native::math_angle_difference(*P<s32>(nm::addr::corner_angles_2 + (u32)(corner_idx * 4)), nm::view::WrestlerView(self).facing());
        if (native::math_iabs(diff) < 0x300) {
            f32 dist = native::math_distance_xz(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a) + 0xFC, (s32)(nm::addr::corner_points + (u32)(corner_idx * 0xC)));
            if ((f64)dist < nm::f64_100_17()) {
                u32 target = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                nm::view::WrestlerView(target).break_flags() = (u16)(nm::view::WrestlerView(target).break_flags() | 4u);
                nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).corner() = (s16)corner_idx;
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x2EDF, 2);
                return 1;
            }
        }
    }

    s32 whip_angle = *P<s32>(nm::addr::whip_side_angles + direction * 4u);
    nm::Vec3f probe_vec = native::math_vector_from_angle_native(whip_angle, 100.0f);
    if ((glc_find_wall_at_body_offset_native(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), probe_vec) & 0xFFFF) == 0) {
        return 0;
    }

    probe_vec = native::math_vector_from_angle_native(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing(), 1.0f);
    u32 nearest_wall = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).nearest_wall()).a);
    f32 cos_val = native::math_vec3_cos_between_native(probe_vec, native::math_read_vec3(nearest_wall + 0x18u));
    if (!(nm::f64_minus_0p707106781() < (f64)cos_val)) {
        return 0;
    }

    if ((nm::match_flags() & 0x10000) != 0) {
        u32 self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(self2).grab_flags() & 0x10000000) != 0) {
            u32 target = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(target).pull_wall() = P<void>(static_cast<s32>(P<void>(nm::view::WrestlerView(self2).nearest_wall()).a));            nm::view::WrestlerView(target).break_flags() = (u16)(nm::view::WrestlerView(target).break_flags() | 0x10u);
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x3217, 2);
            return 1;
        }
    }

    u32 wall = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).nearest_wall()).a);
    const u16 wfl = nm::view::WallRecordView(wall).flags();
    const u32 self_rec = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    const bool strong_whip = (nm::view::WrestlerView(self_rec).grab_flags() & 4u) != 0u;
    // Native In-Crowd Fighting: ONLY a Strong Grapple Irish whip toward one of the 4 rounded barricade corners
    // skips the close-range face-plant slam (0x2EDF), releasing the opponent to smash hard into the corner rail
    // and slump over it ready to be toppled over by a running strike.
    if (strong_whip && (wfl & crowd_brawl::kWallBarricadeVault) != 0u && (wfl & crowd_brawl::kWallBarricadeOuter) == 0u) {
        return 0;
    }
    if ((wfl & 0x100u) != 0) {
        u32 target = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        nm::view::WrestlerView(target).pull_wall() = P<void>((s32)wall);        nm::view::WrestlerView(target).break_flags() = (u16)(nm::view::WrestlerView(target).break_flags() | 8u);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x2EDF, 2);
        return 1;
    }
    return 0;
}

// func_80133478 (open_row_choice_list)
// Opens or closes the pop-up choice list for the focused row of an options-style
// screen (17, 19, 21, 32 or 35). Opening remembers the current choice, slides the
// row up into list position and dims the other rows; closing slides it back and
// restores them.
void glc_open_row_choice_list(s32 screen) {
    u32 menu_screen = nm::addr::menu_records + (u32)(screen * 0x138);
    u32 row = (u32)static_cast<s32>(P<void>(nm::view::MenuScreenView(menu_screen).rows()).a) + (u32)(nm::view::MenuScreenView(menu_screen).cursor() * 0x88);
    s32 count;
    switch (screen) {
    case 17: count = 0xA; break;
    case 19: count = 5; break;
    case 21: count = 0xE; break;
    case 32: count = (nm::view::MenuRowView(row).label() != 0x510Au) ? 0xB : 9; break;
    case 35: count = 0x17; break;
    default: return;
    }

    if (nm::view::MenuRowView(row).kind_data() == 0u) {
        nm::ref<s16>(nm::addr::choice_list_kept_choice) = (s16)nm::view::MenuRowView(row).choice();
        nm::view::MenuRowView(row).kind_data() = 1u;
        nm::view::MenuRowView(row).y() = -36.0f;
        if (screen != 0x20 || nm::view::MenuRowView(row).label() != 0x510Au) {
            nm::view::MenuRowView(row).word_5c() = 0x500;
            nm::view::MenuRowView(row).x() = -48.0f;
        }
        native::menu_start_row_slide((s32)row, 1, 0x10, 0xE0);
        native::mn_set_row_layer((s32)row, -2);
        for (s32 i = 0; i < count; ++i) {
            if (i != (s32)nm::view::MenuScreenView(menu_screen).cursor()) {
                u32 other = (u32)static_cast<s32>(P<void>(nm::view::MenuScreenView(menu_screen).rows()).a) + (u32)(i * 0x88);
                nm::view::MenuRowView(other).flags() = (u16)(nm::view::MenuRowView(other).flags() | 2u);
                native::mn_set_row_layer((s32)other, 0);
            }
        }
    } else {
        nm::view::MenuRowView(row).kind_data() = 2u;
        native::menu_start_row_slide((s32)row, 4, 0x50, 0xA0);
        native::mn_set_row_layer((s32)row, 0);
        for (s32 j = 0; j < count; ++j) {
            u32 other = (u32)static_cast<s32>(P<void>(nm::view::MenuScreenView(menu_screen).rows()).a) + (u32)(j * 0x88);
            nm::view::MenuRowView(other).flags() = (u16)(nm::view::MenuRowView(other).flags() & 0xFFFDu);
        }
    }
}

// func_801352AC (vs_card_ready_input)
// VS card "ready" handling for up to four player rows. A row that is not ready
// becomes ready with B; a ready row is un-readied with A or Start, and B on a ready
// row requests going back (0x200). Returns -1 while nobody has changed anything or
// is ready; otherwise screen 0x19 or the back code.
s32 glc_vs_card_ready_input(void) {
    s32 result_code = -1;
    s32 ready_count = 0;
    u32 rows = (u32)static_cast<s32>(nm::vs_card_rows());
    u32 flag_at = rows + 0x512u;
    u32 ready_at = nm::addr::entrance_walk_path;

    for (s32 i = 0; i < 4; ++i, flag_at += 0x88u, ready_at += 4u) {
        s32 ctrl_num = nm::view::RowFlagsTailView(flag_at).label() & 0xF;
        if (ctrl_num == 0) {
            continue;
        }
        u16 pressed = *P<u16>(nm::addr::controller_pressed + (u32)((ctrl_num - 1) * 0xC));
        if (*P<s32>(ready_at) != 0) {
            ready_count += 1;
            if ((pressed & 0x8000u) != 0 || (nm::pad_pressed() & 0x1000u) != 0) {
                *P<s32>(ready_at) = 0;
                nm::menu_sound() = 0x413;
                *P<u16>(flag_at) = (u16)(*P<u16>(flag_at) | 2u);
            } else if ((pressed & 0x4000u) != 0) {
                result_code = 0x200;
            }
        } else if ((pressed & 0x4000u) != 0) {
            *P<s32>(ready_at) = 1;
            ready_count += 0x10;
            nm::menu_sound() = 0x403;
            *P<u16>(flag_at) = (u16)(*P<u16>(flag_at) & 0xFFFDu);
        }
    }

    if (ready_count != 0) {
        nm::view::MenuRowView(static_cast<u32>(nm::vs_card_rows())).label() = 0x2101;
        if (ready_count >= 0x10) {
            native::ctrl_set_vs_card_rows(0);
        }
        return (result_code < 0) ? 0x19 : result_code;
    }

    nm::view::MenuRowView(static_cast<u32>(nm::vs_card_rows())).label() = 0x2100;
    return -1;
}

// func_80138C54 (non_legal_man_already_in_ring)
// Tag matches: returns 1 if this wrestler is free to be in the ring. That is always
// so outside tag rules, for the legal man (control flag 0x10) or when his tag bits
// 0xC0 are set. Otherwise it is 1 only if some other non-legal wrestler is already
// in the ring with tag flag 4 set and 2 clear.
s32 glc_non_legal_man_already_in_ring(P<void> wrestler) {
    s32 count = nm_slot_count();
    if ((nm::match_flags() & 0x2000) == 0 ||
        (nm::match_rules() & 0x40) != 0 ||
        (nm::view::WrestlerView(wrestler).control_flags() & 0x10u) != 0 ||
        (nm::view::WrestlerView(wrestler).tag_bits() & 0xC0u) != 0) {
        return 1;
    }

    s32 i = 0;
    u32 offset = 0;
    do {
        u32 w = nm::addr::wrestler_records + offset;
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 &&
            (nm::view::WrestlerView(w).match_flags() & 1u) == 0 &&
            (nm::view::WrestlerView(w).control_flags() & 0x10u) == 0 &&
            (nm::view::WrestlerView(w).area_bits() & 1u) != 0) {
            u8 tf = nm::view::WrestlerView(w).tag_flags();
            if ((tf & 4u) != 0 && (tf & 2u) == 0) {
                return 1;
            }
        }
        i += 1;
        offset += 0x358u;
    } while (i < count);
    return 0;
}

// func_80102120 (ai_partner_free_for_rear_c_up_team_move)
// AI: is a partner available for the rear C-up team move? Like the double-team
// check, but the helper must also have the needed team move in his moveset (move
// bits 0x500000 when the AI wrestler is in the ring, 0x200000 in area 4). Ends with
// the double-team dice roll.
s32 glc_ai_partner_free_for_rear_c_up_team_move(void) {
    s32 count = nm_slot_count();
    s32 match_flags = nm::match_flags();
    if ((match_flags & 0x1000) != 0) {
        return 0;
    }
    u32 self = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(self).match_flags() & 1u) != 0) {
        return 0;
    }

    if ((match_flags & 0x2000) != 0) {
        u32 partner = (u32)nm::ref<s32>(nm::addr::ai_partner_now);
        if ((nm::view::WrestlerView(partner).area_bits() & 1u) == 0 || nm::view::WrestlerView(partner).state() != 1) {
            return 0;
        }
        if ((nm::view::WrestlerView(self).area_bits() & 1u) != 0 &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(partner).match_info()).move_bits() & 0x500000) == 0) {
            return 0;
        }
        u32 self_cur = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
        u32 partner_cur = (u32)nm::ref<s32>(nm::addr::ai_partner_now);
        if ((nm::view::WrestlerView(self_cur).area_bits() & 4u) != 0 &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(partner_cur).match_info()).move_bits() & 0x200000) == 0) {
            return 0;
        }
    }

    if ((nm::match_flags() & 0xC000) != 0) {
        u32 own = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
        u32 tgt = (u32)nm::ref<s32>(nm::addr::ai_target_now);
        u32 w = (u32)nm::first_wrestler();
        s16 superstar = static_cast<s16>(nm::view::WrestlerView(w).superstar());
        s32 i = 0;
        bool found = false;
        do {
            s16 w_slot = nm::view::WrestlerView(w).slot();
            s32 w_state = nm::view::WrestlerView(w).state();
            if (superstar != -1 &&
                w_slot != nm::view::WrestlerView(own).slot() &&
                w_slot != nm::view::WrestlerView(tgt).slot() &&
                w_state != 0xA3 &&
                (nm::view::WrestlerView(w).run_in_bits() & 1u) == 0 &&
                w_state == 1 &&
                (nm::view::WrestlerView(w).area_bits() & 1u) != 0) {
                u16 own_area = nm::view::WrestlerView(own).area_bits();
                u32 w_info = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
                bool ok1 = ((own_area & 1u) != 0 && (nm::view::MatchInfoView(w_info).move_bits() & 0x500000) != 0);
                bool ok2 = ((own_area & 4u) != 0 && (nm::view::MatchInfoView(w_info).move_bits() & 0x200000) != 0);
                if (ok1 || ok2) {
                    found = true;
                    break;
                }
            }
            i += 1;
        } while (i < count);
        if (!found) {
            return 0;
        }
    }

    return (native::ai_double_team_roll() != 0) ? 1 : 0;
}

// func_801163C4 (run_pin_count)
// Runs the referee's pin count each frame. While the pinned man still has the pin
// flag (0x400) the count clock ticks at 30 steps per second, the number is shown,
// the count is called, and at 3 the man is marked as pinned. When the pin is broken
// the count is hidden (with a near-fall crowd reaction if it was past 2). With no
// count running it looks for a wrestler who has just been pinned.
void glc_run_pin_count(void) {
    s32 count = nm_slot_count();
    s32 pin_man = nm::pin_count_man();
    bool scan_for_man = (pin_man == -1);

    // A count is in progress for `pin_man`.
    if (!scan_for_man) {
        if ((nm::match_flags() & 0x80000) != 0) {
            if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(pin_man * 0x358)).flags_8a() & 0x400u) == 0) {
                native::wr_hide_pin_count();
                native::wr_stop_pin_count(nm::pin_count_man());
            }
            scan_for_man = true;
        } else if ((nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(pin_man * 0x358)).flags_8a() & 0x400u) != 0) {
            native::gta_tick_clock((s32)(nm::addr::pin_count_clocks + (u32)(pin_man * 0xC)), 0x1E);
            s32 secs = *P<s32>(nm::addr::pin_count_clock_seconds + (u32)(nm::pin_count_man() * 0xC));
            if (nm::pin_count() != secs) {
                nm::pin_count() = secs;
                native::hfs_show_pin_count((s32)(s16)secs);
                s32 pm2 = nm::pin_count_man();
                if (nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(pm2 * 0x358)).stamina() < 0x32) {
                    s32 call_snd = *P<s16>(nm::addr::pin_count_calls + (u32)(nm::pin_count() * 4));
                    native::gce_play_wrestler_sound((s32)(s16)pm2, call_snd);
                }
                if (nm::pin_count() == 3) {
                    s32 pm3 = nm::pin_count_man();
                    u32 w_off = (u32)(pm3 * 0x358);
                    nm::view::WrestlerView(nm::addr::wrestler_records + w_off).match_flags() = (s16)(nm::view::WrestlerView(nm::addr::wrestler_records + w_off).match_flags() | 8u);
                    native::wr_stop_pin_count(pm3);
                }
            }
        } else {
            u32 clk_off = (u32)(pin_man * 0xC);
            if (*P<s32>(nm::addr::pin_count_clock_seconds + clk_off) == 2 && *P<s32>(nm::addr::pin_count_clock_sub_steps + clk_off) >= 0x14) {
                native::crowd_near_fall();
                s32 pm4 = nm::pin_count_man();
                if (nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(pm4 * 0x358)).stamina() < 0x32) {
                    native::gce_play_wrestler_sound((s32)(s16)pm4, 0x49);
                    native::gce_play_wrestler_sound((s32)nm::pin_count_man_low_half(), -1);
                }
            }
            native::wr_hide_pin_count();
            native::wr_stop_pin_count(nm::pin_count_man());
        }
    }

    // No count in progress: find a pinned wrestler to start one for.
    if (scan_for_man) {
        s32 match_flags = nm::match_flags();
        u8 scene_bits = nm::match_scene_bits();
        s32 man = 0;
        u32 offset = 0;
        do {
            if ((nm::view::WrestlerView(nm::addr::wrestler_records + offset).flags_8a() & 0x400u) != 0 &&
                ((match_flags & 0x80000) != 0 || (scene_bits & 2u) == 0)) {
                nm::pin_count_man() = man;
                return;
            }
            man += 1;
            offset += 0x358u;
        } while (man < count);
    }
}

// func_8002F820 (voice_set_ad_converter)
// Sends one A/D converter set-up byte to the voice-recognition unit on a controller
// port and checks the reply, retrying up to three more times on a retryable error.
// Returns 0 on success or an error code.
u32 glc_voice_set_ad_converter(s32 queue, s32 channel, s32 value) {
    u8 status_out = 0;
    const u16 addr = static_cast<u16>((value & 0xFF) * 8);

    s32 retries = 2;
    native::core_si_get_access();

    u32 err = 0;
    // Build (or reuse) the command packet in the shared PIF buffer, send it and wait.
    for (;;) {
        u32 buf = nm::addr::pak_pif_buffer;
        if (nm::pif_last_command() == 0xDu && nm::pfs_last_channel() == channel) {
            buf += (u32)channel;
        } else {
            nm::pif_last_command() = 0xDu;
            nm::pfs_last_channel() = channel;
            for (s32 i = 0; i < channel; ++i) {
                *P<s8>(buf) = 0;
                buf += 1u;
            }
            nm::pak_pif_status() = 1;
            nm::view::PifCmdPacketView(buf).tx_len() = 3;            nm::view::PifCmdPacketView(buf).rx_len() = 1;            nm::view::PifCmdPacketView(buf).cmd() = static_cast<u8>(0xD);            nm::view::PifCmdPacketView(buf).arg2() = 0;            nm::view::PifCmdPacketView(buf).byte_6_s() = (s8)0xFE;
        }

        nm::view::PifCmdPacketView(buf).arg0() = (s8)value;        nm::view::PifCmdPacketView(buf).arg1() = (s8)native::tfs_cont_address_crc((s32)addr);        native::os_si_raw_start_dma(1, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);
        native::os_si_raw_start_dma(0, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);

        err = (u32)(static_cast<u8>(nm::view::PifCmdPacketView(buf).rx_len()) & 0xC0u) >> 4;
        if (err != 0u) {
            err = 1u;
        } else if ((static_cast<u8>(nm::view::PifCmdPacketView(buf).arg2()) & 1u) != 0) {
            err = native::caa_voice_get_status_native(queue, channel, status_out);
            if (err != 0u) {
                break;
            }
            err = 4u;
        }

        if (err == 4u) {
            s32 prev_retries = retries;
            retries -= 1;
            if (prev_retries >= 0) {
                continue;
            }
        }
        break;
    }

    native::sh_si_release_access();
    return err;
}

// func_8012394C (wrestler_state_36_strike_running_man)
// Wrestler state 36 (striking a running man): phase 0 selects move 0xCD and starts
// its animation; until the hit lands each frame looks for the target and applies
// the strike; collision checks run until the animation ends.
void glc_wrestler_state_36_strike_running_man(P<void> step) {
    u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(self).flags_8a() = (u16)(nm::view::WrestlerView(self).flags_8a() | 0x6000u);
    s32 self2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self2).phase();
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 slot = nm::view::WrestlerView(self2).slot();
            native::gameplay_wrestler_set_move(self2, slot, 0xCD);
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 3);
            s32 s = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s).phase() + 1;
            nm::view::WrestlerView(s).phase() = next_phase;
        }
        s32 slot2 = nm::view::StepContextView(step).slot();
        s32 mask = ~(*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot2 * 4)));
        nm::scene_word() = nm::scene_word() & mask;
        s32 strike_target = native::gla_find_strike_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, 1);
        if (strike_target != -1) {
            s32 s = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s).phase() + 1;
            nm::view::WrestlerView(s).phase() = next_phase;
            native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), strike_target, 4);
        }
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
    } else if (phase == 2) {
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_80115C28 (draw_vs_card_match_title)
// Draws the match title line on the VS card: special-match, story Rumble, title
// match or the generic name for the match type, depending on menu context and
// match type bits.
void glc_draw_vs_card_match_title(P<s32> display_list, s32 x, s32 y) {
    u32 dl = *P<u32>(display_list.a);

    s32 match_type = nm::match_type();
    s32 title_text = 0;

    if ((match_type & 0x100000) != 0) {
        s32 text_id = ((match_type & 1) != 0) ? 0xF0F0 : 0xF0F1;
        title_text = nm_arg<s32>(native::story_card_text(text_id));
    } else {
        s32 context = native::ovl_menu_context();
        if (context == 8 && (nm::match_type() & 0x200) != 0 && nm::entrant_list_count() == 4) {
            title_text = nm_arg<s32>(native::story_card_text(0xF122));
        } else {
            s32 context2 = native::ovl_menu_context();
            if (context2 == 3 && nm::entrant_list_count() == (s32)nm::entrant_count() - 2) {
                s32 title_on_line = nm::title_on_the_line();
                if (title_on_line >= 0) {
                    title_text = native::qcs_match_title_text((title_on_line & 0xFF) | 0x200);
                } else {
                    s32 mt2 = nm::match_type();
                    s32 text_id = ((mt2 & 0x40) != 0) ? 0xF11A : (((mt2 & 1) != 0) ? 0xF118 : 0xF119);
                    title_text = nm_arg<s32>(native::story_card_text(text_id));
                }
            } else {
                s32 context3 = native::ovl_menu_context();
                s32 title_on_line = nm::title_on_the_line();
                if (context3 != 3 && title_on_line >= 0) {
                    title_text = native::qcs_match_title_text(title_on_line | 0x400);
                } else {
                    s32 mt3 = nm::match_type();
                    s32 text_id = 0xF0F1;
                    if ((mt3 & 0x40) != 0) text_id = 0xF0F5;
                    else if ((mt3 & 0x10) != 0) text_id = 0xF0F4;
                    else if ((mt3 & 1) != 0) text_id = 0xF0F0;
                    else if ((mt3 & 4) != 0) text_id = 0xF0F2;
                    else if ((mt3 & 0x200) != 0) text_id = 0xF0F6;
                    else if ((mt3 & 8) != 0) text_id = 0xF0F3;
                    title_text = nm_arg<s32>(native::story_card_text(text_id));
                }
            }
        }
    }

    if (title_text != 0) {
        native::caa_draw_menu_text_id_at_dl(dl, title_text, x, y, 0x158, 3);
    }
    *P<u32>(display_list.a) = dl;
}

// func_80124850 (wrestler_state_201_strike_man_on_cage_wall)
// Wrestler state 201 (striking a man who is on the cage wall): starts animation
// 0x3231 with move 0x3E, looks for the target and applies the hit, and clears cage
// bit 2 when the animation ends.
void glc_wrestler_state_201_strike_man_on_cage_wall(P<void> step) {
    u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    if (phase == 0) {
        native::ama_start_animation((s32)self, 0x3231, 3);
        native::wrs_set_current_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x3E);
        u32 self2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(self2).phase() + 1;
        nm::view::WrestlerView(self2).phase() = next_phase;
    } else if (phase == 1 || phase == 2) {
        if (phase == 1) {
            s32 slot = nm::view::StepContextView(step).slot();
            s32 mask = ~(*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4)));
            nm::scene_word() = nm::scene_word() & mask;
            s32 strike_target = native::gla_find_strike_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, 0x1D);
            if (strike_target != -1) {
                u32 self4 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 next_phase = nm::view::WrestlerView(self4).phase() + 1;
                nm::view::WrestlerView(self4).phase() = next_phase;
                native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), strike_target, 0x800000);
            }
        }
        native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000, 0, 2);
        if (native::maf_on_animation_ending((s32)step, 0) != 0) {
            u32 self7 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 new_bits = (s32)(nm::view::WrestlerView(self7).cage_bits() & 0xFDu);
            nm::view::WrestlerView(self7).cage_bits() = (u8)new_bits;
        }
    } else {
    }
}

// func_80137D90 (tag_man_may_roam)
// Tag matches: returns 1 if a non-legal partner may move about freely. Always true
// outside tag rules, outside the ring venues (area 10+), for the legal man, or when
// his tag bits allow it. Otherwise only while some legal wrestler is away from the
// ring and apron (area bits 1 and 2 both clear).
s32 glc_tag_man_may_roam(P<void> wrestler) {
    s32 count = nm_slot_count();
    if ((nm::match_flags() & 0x2000) == 0 ||
        (nm::match_rules() & 0x40) != 0 ||
        nm::match_area() >= 0xA ||
        (nm::view::WrestlerView(wrestler).control_flags() & 0x10u) != 0) {
        return 1;
    }

    u16 tag_bits = nm::view::WrestlerView(wrestler).tag_bits();
    if ((tag_bits & 0xC0u) != 0 && (tag_bits & 0x400u) == 0) {
        return 1;
    }

    s32 i = 0;
    u32 offset = 0;
    do {
        u32 w = nm::addr::wrestler_records + offset;
        i += 1;
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 &&
            (nm::view::WrestlerView(w).match_flags() & 1u) == 0 &&
            (nm::view::WrestlerView(w).control_flags() & 0x10u) != 0 &&
            (nm::view::WrestlerView(w).area_bits() & 3u) == 0) {
            return 1;
        }
        offset += 0x358u;
    } while (i < count);
    return 0;
}

// func_801244C0 (wrestler_state_43_strike_man_in_corner)
// Wrestler state 43 (striking a man in the corner): phase 0 selects move 0xB0, or
// 0xB1 with a d-pad direction, and starts its animation; then looks for the target
// each frame and applies the hit; collision runs until the animation ends.
void glc_wrestler_state_43_strike_man_in_corner(P<void> step) {
    u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 entry_id = ((nm::view::WrestlerView(self).attack_input() & 0x20u) != 0) ? 0xB1 : 0xB0;
            native::gameplay_wrestler_set_move((s32)self, nm::view::StepContextView(step).slot(), entry_id);
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 3);
            u32 self3 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self3).phase() + 1;
            nm::view::WrestlerView(self3).phase() = next_phase;
        }
        s32 slot = nm::view::StepContextView(step).slot();
        s32 mask = ~(*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4)));
        nm::scene_word() = nm::scene_word() & mask;
        s32 strike_target = native::gla_find_strike_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, 0x15);
        if (strike_target != -1) {
            u32 self5 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self5).phase() + 1;
            nm::view::WrestlerView(self5).phase() = next_phase;
            native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), strike_target, 0x1000);
        }
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
    } else if (phase == 2) {
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_801245F0 (wrestler_state_44_strike_man_seated_in_corner)
// Wrestler state 44 (striking a man seated in the corner): same flow as state 43
// with moves 0xB2/0xB3.
void glc_wrestler_state_44_strike_man_seated_in_corner(P<void> step) {
    u32 self = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 entry_id = ((nm::view::WrestlerView(self).attack_input() & 0x20u) != 0) ? 0xB3 : 0xB2;
            native::gameplay_wrestler_set_move((s32)self, nm::view::StepContextView(step).slot(), entry_id);
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 3);
            u32 self3 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self3).phase() + 1;
            nm::view::WrestlerView(self3).phase() = next_phase;
        }
        s32 slot = nm::view::StepContextView(step).slot();
        s32 mask = ~(*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4)));
        nm::scene_word() = nm::scene_word() & mask;
        s32 strike_target = native::gla_find_strike_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, 0x16);
        if (strike_target != -1) {
            u32 self5 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self5).phase() + 1;
            nm::view::WrestlerView(self5).phase() = next_phase;
            native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), strike_target, 0x2000);
        }
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
    } else if (phase == 2) {
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_8012CC20 (preview_move_reaction)
// Move preview in the editor: chooses the animation the partner actor plays in
// reaction to the previewed move, from the move's reaction kind. Some kinds only
// connect when the actor stands at the expected spot (x between 260 and 270);
// otherwise a "miss" animation is used and 0 is returned. Returns 1 when the
// reaction connects.
s32 glc_preview_move_reaction(P<void> editor, s32 actor) {
    nm::AnimDetails anim_info{};

    u32 actors = (u32)static_cast<s32>(nm::view::EditorStateView(editor).actors());
    s16 cur_anim = nm::view::SceneActorView(actors)[actor].wanted_animation();
    native::movex_anim_details_native(anim_info, (s32)cur_anim);

    if (anim_info.byte_at(0x06u) == 2u) {
        *P<s32>(nm::addr::preview_actor_kept_place_y + (u32)(actor * 0x10)) = 0;
        *P<s16>(nm::addr::preview_actor_reaction_states + (u32)(actor * 2)) = 2;
    }

    s32 result = 1;
    s32 anim_out = 0x30E7;
    u8 kind = anim_info.byte_at(0x07u);
    bool use_default_miss = false;

    switch (kind) {
    case 0:
    case 1:
    case 13:
    case 49: {
        f32 pos = nm::view::SceneActorView((u32)static_cast<s32>(nm::view::EditorStateView(editor).actors()) + (u32)(actor * 0x318)).x();
        if (pos >= 260.0f && pos <= 270.0f) {
            anim_out = 0x2DE1;
        } else {
            use_default_miss = true;
        }
        break;
    }
    case 2:
        anim_out = 0x2F8B;
        break;
    case 3:
        anim_out = 0x3112;
        break;
    case 4: {
        f32 pos = nm::view::SceneActorView((u32)static_cast<s32>(nm::view::EditorStateView(editor).actors()) + (u32)(actor * 0x318)).x();
        if (pos >= 260.0f && pos <= 270.0f) {
            anim_out = 0x310E;
        } else {
            use_default_miss = true;
        }
        break;
    }
    case 6:
        anim_out = actor + 0x2E85;
        break;
    case 7:
        anim_out = 0x2F18;
        break;
    case 9:
        anim_out = 0x2F3C;
        break;
    case 12:
        anim_out = native::menu_preview_movement_file((s32)nm::view::EditorStateView(editor).stand_style());
        break;
    default:
        if ((u32)((u32)kind - 0x14u) < 0x1Cu) {
            anim_out = *P<u16>(nm::addr::preview_reaction_animations_base + (u32)kind * 2u);
        } else {
            anim_out = 0x30E7;
        }
        break;
    }

    if (use_default_miss) {
        anim_out = (anim_info.byte_at(0x07u) == 1u) ? 0x30E7 : 0x31C9;
        result = 0;
    }

    u32 scene_actor = (u32)static_cast<s32>(nm::view::EditorStateView(editor).actors());
    nm::view::SceneActorView(scene_actor)[actor].wanted_animation() = (s16)anim_out;
    *P<s16>(nm::addr::preview_animation_kinds + (u32)(actor * 2)) = (s16)anim_info.w0;
    return result;
}

// func_800EAC40 (wrestler_state_152_rising_man_stopped)
// Wrestler state 152 (a rising man who was stopped): turns him to the wanted
// facing over 20 frames, swaps the get-up animation for a movement animation once
// it finishes, and after 21 frames returns to standing (or to state 0x32 if
// animation 0x310C is still playing).
void glc_wrestler_state_152_rising_man_stopped(P<void> step) {
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0, 0);
    s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    if (phase != 0 && phase != 1) {
        return;
    }

    if (phase == 0) {
        nm::view::WrestlerView(self).slide_steps() = 0u;
        s32 self3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 diff = native::math_angle_difference(nm::view::WrestlerView(self3).slide_turn(), nm::view::WrestlerView(self3).facing());
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_turn() = diff / 20;
        s32 self5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(self5).phase() + 1;
        nm::view::WrestlerView(self5).phase() = next_phase;
    }

    s32 self6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 new_facing = native::math_add_angles(nm::view::WrestlerView(self6).facing(), nm::view::WrestlerView(self6).slide_turn());
    nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).facing() = new_facing;

    s32 self7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if (nm::view::WrestlerView(self7).anim_file() == 0x310D && nm::view::WrestlerView(self7).anim_frames_left() <= 0) {
        s32 move_file = native::cfg_pick_movement_file((s32)step, 1, 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), move_file, 2);
    }

    s32 self9 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u16 steps = (u16)(static_cast<u16>(nm::view::WrestlerView(self9).slide_steps()) + 1u);
    nm::view::WrestlerView(self9).slide_steps() = steps;
    if ((s16)steps >= 0x15) {
        s32 self10 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_state = (nm::view::WrestlerView(self10).anim_file() == 0x310C) ? 0x32 : 1;
        native::wh_change_state(self10, next_state);
    }
}

// func_80109F50 (ai_plan_104_walk_along_apron)
// AI plan 104 (walk along the apron): step 0 picks one of the two directions along
// the apron side at random and a random duration (0, 4, 8 or 12 frames); step 1
// holds the direction until the counter runs out or the situation changes.
void glc_ai_plan_104_walk_along_apron(void) {
    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();
    if (plan_step != 0) {
        if (plan_step == 1) {
            s32 own_sit = nm::view::AiRecordView(ai).own_situation();
            if (own_sit == 1) {
                s32 next_cnt = nm::view::AiRecordView(ai).step_counter() - 1;
                nm::view::AiRecordView(ai).step_counter() = next_cnt;
                if (next_cnt > 0) {
                    u16 built = nm::view::AiRecordView(ai).built_buttons();
                    nm::view::AiRecordView(ai).buttons_held() = built;
                    return;
                }
            }
            native::ai_set_plan(0);
        }
        return;
    }

    s16 quad = nm::view::AiRecordView(ai).own_vector_quadrant();
    if (quad == 0 || quad == 2) {
        u16 bits = (native::core_chance_in_1000(0x1F4) != 0) ? 0x100u : 0x200u;
        nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = bits;
    } else if (quad == 1 || quad == 3) {
        u16 bits = (native::core_chance_in_1000(0x1F4) != 0) ? 0x800u : 0x400u;
        nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = bits;
    }

    s32 rnd = native::math_random_0_to_999();
    u32 ai2 = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    s32 new_cnt = rnd & 0xC;
    nm::view::AiRecordView(ai2).step_counter() = new_cnt;
    nm::view::AiRecordView(ai2).buttons_held() = nm::view::AiRecordView(ai2).built_buttons();
    nm::view::AiRecordView(ai2).plan_step() = nm::view::AiRecordView(ai2).plan_step() + 1;
}

// func_8010E26C (ai_unreferenced_go_to_ally_step)
// AI step (not referenced by any plan table): head towards an ally while the target
// is in certain states. If the ally is in state 0x50 and the target is within 160,
// switch to plan 1; otherwise push the stick towards the ally when he is within 180.
void glc_ai_unreferenced_go_to_ally_step(void) {
    u32 target = (u32)nm::ref<s32>(nm::addr::ai_target_now);
    s32 state = nm::view::WrestlerView(target).state();
    if (state < 3 || (state >= 5 && state != 0xC)) {
        native::ai_set_plan(0);
        return;
    }

    s32 match_flags = nm::match_flags();
    s32 ally_slot = 0;
    if ((match_flags & 0x1000) != 0) {
        u16 own_slot = static_cast<u16>(nm::view::WrestlerView(nm::ai_wrestler_now()).slot());
        ally_slot = (s32)(s16)(own_slot ^ 2u);
    }
    if ((match_flags & 0x2000) != 0) {
        ally_slot = nm::view::WrestlerView(nm::ai_partner_now()).slot();
    }

    u32 ally = (u32)nm::first_wrestler() + (u32)(ally_slot * 0x358);
    if (static_cast<s16>(nm::view::WrestlerView(ally).superstar()) == -1) {
        return;
    }
    if ((nm::view::WrestlerView(ally).area_bits() & 1u) == 0) {
        return;
    }

    if (nm::view::WrestlerView(ally).state() == 0x50) {
        f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
        if ((f64)dist < nm::f64_160_41()) {
            native::ai_set_plan(1);
        }
    } else {
        u32 ally_pos = ally + 0x120u;
        f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)ally_pos);
        if ((f64)dist < nm::f64_180_11()) {
            s32 dir = native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)ally_pos);
            u16 bits = *P<u16>(nm::addr::direction_stick_bits + (u32)(dir * 2));
            nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = bits;
        }
    }
}

// func_80118094 (set_intro_light)
// Eases the scene light towards the colour for the current intro entry's lighting
// kind (top nibble of its flags word); kind 0xF000 leaves the light alone. A
// negative `step` eases towards the negated colour.
void glc_set_intro_light(s32 step) {
    u32 entry = (u32)nm::intro_entry_now();
    s32 kind = nm::view::SceneTextRecView(entry).w2() & 0xF000;
    s32 red = 0x80;
    s32 green = 0x80;
    s32 blue = 0x80;

    switch (kind) {
    case 0x1000: red = 0x80; green = 0x40; blue = 0x40; break;
    case 0x2000: red = 0x40; green = 0x80; blue = 0x40; break;
    case 0x3000: red = 0x20; green = 0x40; blue = 0x80; break;
    case 0x4000: red = 0x60; green = 0x20; blue = 0x80; break;
    case 0x5000: red = 0x40; green = 0x80; blue = 0x80; break;
    case 0x6000: red = 0x80; green = 0x60; blue = 0x40; break;
    case 0x7000: red = 0x60; green = 0x20; blue = 0x20; break;
    case 0x8000: red = 0x60; green = 0x60; blue = 0x80; break;
    case 0x9000: red = 0x60; green = 0x60; blue = 0x60; break;
    case 0xF000: return;
    default: break;
    }

    if (step < 0) {
        red = -red;
        green = -green;
        blue = -blue;
    }
    native::cam_ease_light_colour(red, green, blue, step);
}

// func_801272A4 (move_list_entry)
// Fetches entry `n` from the move lists of up to five page text files (ids are
// offsets from file 0x4B79; negative ids are skipped): copies the entry's five
// 16-bit fields and first byte into `out`, followed by its name string.
void glc_move_list_entry(P<void> out, s32 n, P<s16> files) {
    s32 remaining = n;
    for (s32 i = 0; i < 5; ++i) {
        s16 file_idx = *P<s16>(files + (i * 2));
        if (file_idx < 0) {
            continue;
        }
        u32 base = (u32)native::qcs_load_page_text_file((s32)(s16)(file_idx + 0x4B79));
        s32 count = nm::view::DataTableHeaderView(base).count_byte();
        if (remaining >= count) {
            remaining -= count;
            continue;
        }
        u32 p = base + 9u;
        for (s32 skip = 0; skip < remaining; ++skip) {
            u32 s = p + 0xBu;
            while (*P<u8>(s) != 0u) {
                s += 1u;
            }
            p = s + 1u;
        }

        nm::view::MoveListEntryView(out).byte_0() = nm::view::PackedMoveBytesView(p).b0();
        nm::view::MoveListEntryView(out).kind() = (s16)(((u32)nm::view::PackedMoveBytesView(p).b1() << 8) | (u32)nm::view::PackedMoveBytesView(p).b2());
        nm::view::MoveListEntryView(out).word_4() = (s16)(((u32)nm::view::PackedMoveBytesView(p).b3() << 8) | (u32)nm::view::PackedMoveBytesView(p).b4());
        nm::view::MoveListEntryView(out).animation() = (s16)(((u32)nm::view::PackedMoveBytesView(p).b5() << 8) | (u32)nm::view::PackedMoveBytesView(p).b6());
        nm::view::MoveListEntryView(out).word_8() = (s16)(((u32)nm::view::PackedMoveBytesView(p).b7() << 8) | (u32)nm::view::PackedMoveBytesView(p).b8());
        s16 word_a = (s16)(((u32)nm::view::PackedMoveBytesView(p).b9() << 8) | (u32)nm::view::PackedMoveBytesView(p).b10());
        nm::view::MoveListEntryView(out).word_a() = (word_a == -1) ? (s16)0 : word_a;

        u32 name_ptr = p + 0xBu;
        s32 len = native::str_length((s32)name_ptr);
        native::mem_copy_memory((s32)name_ptr, (s32)(out + 0xC), len + 1);
        return;
    }
}

} // namespace native
