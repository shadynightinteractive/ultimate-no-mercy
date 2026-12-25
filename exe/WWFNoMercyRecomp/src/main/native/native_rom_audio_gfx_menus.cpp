// Native C++ reimplementation of ROM audio, graphics, combat, and menu helpers (Batch 84).
// Clean-room implementation using game RAM layout and runtime helpers.
//
// Contents, roughly in file order: editor/preview helpers, effect and display-list
// writers for model meshes, console OS and audio-library support routines (timers,
// threads, synth voices), wrestler/ring geometry helpers, and a long tail of menu page
// handlers (select, tournament, card, data and options screens).
// Every function keeps its ROM address tag for traceability.

#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_hiac.h"
#include "native_story_scene_slots.h"

#include <cstdint>
#include <utility>
#include <vector>

extern "C" {
void __osDisableInt_recomp(uint8_t* rdram, recomp_context* ctx);
void __osRestoreInt_recomp(uint8_t* rdram, recomp_context* ctx);
void osAiSetFrequency_recomp(uint8_t* rdram, recomp_context* ctx);
void osCartRomInit_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateThread_recomp(uint8_t* rdram, recomp_context* ctx);
void osGetCount_recomp(uint8_t* rdram, recomp_context* ctx);
void osStartThread_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);

// Original (recompiled) routines still called by address.
void func_80037C60(uint8_t*, recomp_context*);  // insert_timer
void func_801127B0(uint8_t*, recomp_context*);  // turned_quad_corners
void func_80136784(uint8_t*, recomp_context*);  // set_up_match_from_picks
}

namespace native {

namespace {

// Addresses of a few tables used below.
constexpr u32 kAddrOsTimerList = nm::addr::os_timer_list_head;
constexpr u32 kAddrPlayerOptionsListType8 = 0x80150000;
constexpr u32 kAddrMenuScreens = nm::addr::menu_records;
constexpr u32 kAddrIntroLayers = nm::addr::intro_layers;
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;
// Reinterpret a float's bits as an integer, and back.
inline s32 float_bits(f32 v) {
    return __builtin_bit_cast(s32, v);
}

inline f32 int_to_f32_bits(s32 v) {
    return __builtin_bit_cast(f32, v);
}

}  // namespace

// func_8011AD70 (place_preview_actor_by_camera)
// Places a preview actor in front of the menu camera: builds a 45-degree pitched
// placement matrix from the preview distance/angle settings, transforms the actor's
// offset through it and stores position and facing. Only runs when slot's low nibble is 0.
void agm_place_preview_actor_by_camera(s32 actor, s32 slot) {

    u32 scene_actor = nm::ref<u32>(nm::addr::scene_actors) + static_cast<u32>(actor * 0x318);
    if ((slot & 0xF) == 0) {
        f32 dist = static_cast<f32>(nm::preview_place_distance());
        f32 ang = static_cast<f32>(nm::preview_place_angle());
        f32 dist2 = static_cast<f32>(nm::preview_place_distance_2());
        f32 pos_x = dist;
        f32 pos_y = ang;
        f32 pos_z = dist2;
        f32 mtx[4][4];
        nm::menu_camera_angle() = -0x200;
        native::math_gu_position_f_native(mtx, 0.0f, 45.0f, 0.0f, 1.0f, dist, ang, pos_z);
        s32 actor_offset = actor * 0x10;
        native::math_mtx_transform_point_native(
            mtx,
            static_cast<f32>(*P<s16>(nm::addr::preview_man_turned_x + actor_offset)),
            static_cast<f32>(*P<s16>(nm::addr::preview_man_turned_y + actor_offset)),
            static_cast<f32>(*P<s16>(nm::addr::preview_man_turned_z + actor_offset)),
            pos_x, pos_y, pos_z);
        nm::view::SceneActorView(scene_actor).x() = pos_x;
        nm::view::SceneActorView(scene_actor).y() = pos_y;
        nm::view::SceneActorView(scene_actor).z() = pos_z;
        nm::view::SceneActorView(scene_actor).facing() = nm::menu_camera_angle() + *P<s16>(nm::addr::preview_actor_angles + actor_offset);
    }
}

// func_8011DAFC (run_effect_records)
// Runs all active effect records for the frame: draws each one (or parks it on the
// empty sprite list when its definition is unused or filtered out), advances its
// timer, and plays the effect sound requested during drawing.
void agm_run_effect_records(s32 /*arg0*/) {
    s32 count = nm::effect_record_count();
    u32 record = nm::addr::superstar_select_step;
    nm::effect_sound() = -1;
    s32 index = 0;
    if (count > 0) {
        do {
            const auto er = nm::view::EffectRecordView(record);
            u32 def = static_cast<u32>(P<void>(er.definition()).a);
            if ((nm::view::EffectDefinitionView(def).kind() == 0) ||
                ((nm::effect_group() < 0) && ((nm::view::EffectDefinitionView(def).flags() & 0x20) != 0))) {
                er.timer() = -1;
                er.bone_display_list() = static_cast<s32>(nm::addr::front_end_sprite_display_list);
                er.hidden_flag() = 1u;
            } else {
                s32 cursor = nm::ref<s32>(nm::addr::scene_effects_list_cursor);
                er.hidden_flag() = 0u;
                er.bone_display_list() = cursor;
                native::brc_draw_effect_record(P<P<void>>(static_cast<s32>(nm::addr::scene_effects_list_cursor)), static_cast<s32>(record));
                s16 cur_timer = er.timer();
                if (cur_timer >= 0) {
                    er.timer() = static_cast<s16>(cur_timer + 1);
                }
            }
            index += 1;
            record += 0xF4u;
        } while (index < nm::effect_record_count());
    }
    s16 sound = nm::effect_sound();
    if (sound >= 0) {
        native::aud_play_menu_sound(static_cast<s32>(sound));
    }
}

// func_80121A6C (fill_select_record)
// Fills the editor's "selected wrestler" record: empty text for id -1, a formatted
// "data N" label for ids with bit 15 set, otherwise a copy of the roster record.
void agm_fill_select_record(P<void> editor, s32 id, s32 costume, s32 arg3) {
    u32 ed = editor.a;
    if (id == -1) {
        s32 dst = static_cast<s32>(ed + 0x46C);
        s32 len1 = native::str_length(static_cast<s32>(nm::addr::text_empty)) + 1;
        native::mem_copy_memory(static_cast<s32>(nm::addr::text_empty), static_cast<s32>(dst), len1);
        s32 len2 = native::str_length(P<s8>(dst)) + 1;
        native::mem_copy_memory(static_cast<s32>(dst), static_cast<s32>(ed + 0x481), len2);
        nm::view::EditorStateView(ed).select_flag() = static_cast<s8>(0xFF);
        nm::view::EditorStateView(ed).select_weight() = static_cast<s16>(0xFFFF);
        return;
    }
    s32 bit15 = id & 0x8000;
    u32 dst = ed + 0x46C;
    if (bit15 != 0) {
        s32 num = (id & 0x7FFF) - 0xA00;
        native::eng_format_string(static_cast<s32>(dst), static_cast<s32>(nm::addr::text_data_pct_d), num, arg3);
        s32 len3 = native::str_length(static_cast<s32>(dst)) + 1;
        native::mem_copy_memory(static_cast<s32>(dst), static_cast<s32>(ed + 0x481), len3);
        nm::view::EditorStateView(ed).select_flag() = 0xF;
        nm::view::EditorStateView(ed).select_weight() = 0x8C;
        return;
    }
    s32 roster = native::mn_superstar_roster_record(id, costume);
    native::mem_copy_memory(roster, static_cast<s32>(ed + 0x46C), 0x4E);
}

// func_801262C4 (draw_grey_strip)
// Draws a shaded strip between two points: reserves vertices at the menu vertex
// cursor, fills them (endpoints pulled in by 0x30 so the strip always runs left to
// right) and emits the vertex-load and two triangle-pair commands.
void agm_draw_grey_strip(P<P<s32>> display_list, s32 arg1, s32 arg2, s32 arg3, s32 arg4) {
    u32 gfx = *P<u32>(display_list.a);
    s32 vtx_cur = nm::menu_vertex_cursor();
    u32 gfx2 = gfx + 8;
    nm::view::GfxView(gfx).w0() = 0x0100600C;
    s32 phys = native::os_virtual_to_physical(vtx_cur);
    nm::view::GfxView(gfx).w1() = phys;

    s32 x0, y0, x1, y1, vtx_base;
    if (arg1 < arg3) {
        vtx_base = nm::menu_vertex_cursor();
        x0 = arg1 + 0x30;
        y0 = arg2;
        x1 = arg3 - 0x30;
        y1 = arg4;
    } else {
        vtx_base = nm::menu_vertex_cursor();
        x0 = arg3 + 0x30;
        y0 = arg4;
        x1 = arg1 - 0x30;
        y1 = arg2;
    }
    nm::menu_vertex_cursor() = vtx_base + 0x10;
    native::pmc_fill_grey_strip_vertices(P<void>(vtx_base), x0, static_cast<s32>(y0), static_cast<s32>(x1), static_cast<s32>(y1), 0xC0, 0xFF, 0x40, 0xFF);
    nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x50;
    u32 gfx3 = gfx2 + 8;
    nm::view::GfxView(gfx2)[0].w0() = 0x07000206;
    nm::view::GfxView(gfx2)[0].w1() = 0x604;
    nm::view::GfxView(gfx3)[0].w0() = 0x0704060A;
    nm::view::GfxView(gfx3)[0].w1() = 0x40A08;
    *display_list = P<s32>(gfx3 + 8);
}

// func_8012BE50 (ring_corner_near)
// Returns which ring corner (0..3) the point is within reach of, or -1. `size`
// 0..3 selects the reach; any other value uses the reach already in register f20.
s32 agm_ring_corner_near(s32 point, s32 size) {
    f32 reach = 0.0f;
    if (size == 0) {
        reach = 43.840622f;
    } else if (size == 1) {
        reach = 56.568542f;
    } else if (size == 2) {
        reach = 73.53911f;
    } else if (size == 3) {
        reach = 127.27922f;
    }
    u32 corner_point = nm::addr::corner_points;
    for (s32 corner = 0; corner < 4; ++corner, corner_point += 0xC) {
        f32 dist = native::math_distance_xz(static_cast<s32>(corner_point), point);
        if (dist <= reach) {
            return corner;
        }
    }
    return -1;
}

// func_8012F48C (mall_rebuild_frame)
// Mall page: once the widgets have gone, rebuilds the page frame, slides the widgets
// back in and returns the editor to the page's "back" page.
void agm_mall_rebuild_frame(P<void> editor) {
    u32 ed = editor.a;
    nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
    s32 gone = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (gone != 0) {
        native::htm_build_page_frame_widgets(0);
        native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0x64, 0);
        native::gwm_menu_widget_command(0, 0, 0, 0, 0, 0);
        native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
        native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0x64, 0);
        native::gwm_menu_widget_command(0, 4, 0, 0, -0x64, 0);
        native::gwm_menu_widget_command(0, 5, 0, 0x8000, -0x64, 0);
        native::gwm_menu_widget_command(0, 6, 0, 0x8000, -0x64, 0);
        native::gwm_menu_widget_command(0, 7, 0, 0x8000, -0x64, 0);
        u32 page = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 back_page = nm::view::EditorPageView(page).back_page();
        nm::mall_page_step() = 0;
        nm::view::EditorStateView(ed).page() = back_page;
    }
}

// func_8013DC74 (field_value_pointer)
// Returns the address of the text buffer an edit field writes to, chosen by the
// field's label (profile names, tournament name, team names, card preset names...).
// Unknown labels return 0.
s32 agm_field_value_pointer(s32 label) {
    switch (label) {
    case 0x510A: {
        u32 row3 = static_cast<u32>(nm::screen_19_rows()) + 3 * 0x88;
        s32 list_count = nm::view::MenuRowView(row3).list_count();
        s32 list_top = nm::view::MenuRowView(row3).list_top();
        return *P<s32>(nm::addr::field_choice_texts + list_top * 8 + list_count * 4);
    }
    case 0x510B:
        return *P<s32>(nm::addr::current_roster_page_ptr) + 0x26;
    case 0x510C:
        return native::mn_entry_in_table_80069798(static_cast<s32>(nm::page_cursor()));
    case 0x510F:
        return static_cast<s32>(nm::addr::card_preset_subtitle) + nm::card() * 0x36;
    case 0x5102:
    case 0x5111:
    case 0x5112:
    case 0x5113:
    case 0x5116:
        return static_cast<s32>(nm::addr::profile_name_buffer);
    case 0x5103:
    case 0x5117:
        return static_cast<s32>(nm::addr::profile_short_name_text);
    case 0x5118:
        return static_cast<s32>(nm::addr::tournament_name_text);
    case 0x5119:
        return static_cast<s32>(nm::addr::entrant_team_names) + nm::seeding_choice() * 0x18;
    case 0x510D:
        return static_cast<s32>(nm::addr::card_presets) + nm::card() * 0x36;
    default:
        return 0;
    }
}

// func_8000BEB0 (write_mesh_triangle_list)
// Writes the display list for a model part's triangles from the mesh file's index
// records: geometry-mode set-up, one two-triangle command per pair of triangles, a
// single-triangle command for an odd last one, then pipe-sync and end.
void agm_write_mesh_triangle_list(P<void> part, s32 mesh_file) {
    u32 p = part.a;
    u32 cmds = static_cast<u32>(nm::view::ModelPartView(p).triangle_commands());
    s32 point_count = nm::view::ModelPartView(p).point_count();
    u32 tri = 0;
    nm::view::GfxView(cmds)[0].w0() = static_cast<s32>(0xD9FFF9FF);
    nm::view::GfxView(cmds)[0].w1() = 0;
    nm::view::GfxView(cmds)[1].w0() = static_cast<s32>(0xD9FFFFFF);
    nm::view::GfxView(cmds)[1].w1() = 0x400;

    // Index records start after the 8-byte header and the 8-byte-per-point data.
    u32 rec = static_cast<u32>(mesh_file + point_count * 8 + 8);
    u32 gfx = cmds + 16;
    if ((nm::view::ModelPartView(p).triangle_count() - 1) != 0) {
        do {
            u32 b0 = nm::view::MeshTriPairView(rec).v0();
            u32 b1 = nm::view::MeshTriPairView(rec).v1();
            u32 b2 = nm::view::MeshTriPairView(rec).v2();
            u32 b3 = nm::view::MeshTriPairView(rec).v3();
            u32 b4 = nm::view::MeshTriPairView(rec).v4();
            u32 b5 = nm::view::MeshTriPairView(rec).v5();
            nm::view::GfxView(gfx)[0].w0() = static_cast<s32>((((b0 * 2) & 0xFF) << 16) | ((b1 << 9) & 0xFE00) | ((b2 * 2) & 0xFF) | 0x06000000);
            nm::view::GfxView(gfx)[0].w1() = static_cast<s32>((((b3 * 2) & 0xFF) << 16) | ((b4 << 9) & 0xFE00) | ((b5 * 2) & 0xFF));
            rec += 6;
            gfx += 8;
            tri += 2;
        } while (tri < static_cast<u32>(nm::view::ModelPartView(p).triangle_count() - 1));
    }
    if (tri < static_cast<u32>(nm::view::ModelPartView(p).triangle_count())) {
        u32 b0 = nm::view::MeshTriPairView(rec).v0();
        u32 b1 = nm::view::MeshTriPairView(rec).v1();
        u32 b2 = nm::view::MeshTriPairView(rec).v2();
        nm::view::GfxView(gfx)[0].w0() = static_cast<s32>((((b0 * 2) & 0xFF) << 16) | ((b1 << 9) & 0xFE00) | ((b2 * 2) & 0xFF) | 0x05000000);
        nm::view::GfxView(gfx)[0].w1() = 0;
        gfx += 8;
    }
    nm::view::GfxView(gfx)[0].w0() = static_cast<s32>(0xE7000000);
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::view::GfxView(gfx)[1].w0() = static_cast<s32>(0xDF000000);
    nm::view::GfxView(gfx)[1].w1() = 0;
}

// func_8000C02C (write_pose_mesh_triangle_list)
// Same display-list writer for a pose mesh entry (different record layout for the
// counts and command pointer).
void agm_write_pose_mesh_triangle_list(P<void> entry, s32 mesh_file) {
    u32 e = entry.a;
    u32 cmds = static_cast<u32>(nm::view::PoseMeshView(e).commands());
    s32 point_count = nm::view::PoseMeshView(e).point_count();
    u32 tri = 0;
    nm::view::GfxView(cmds)[0].w0() = static_cast<s32>(0xD9FFF9FF);
    nm::view::GfxView(cmds)[0].w1() = 0;
    nm::view::GfxView(cmds)[1].w0() = static_cast<s32>(0xD9FFFFFF);
    nm::view::GfxView(cmds)[1].w1() = 0x400;

    u32 rec = static_cast<u32>(mesh_file + point_count * 8 + 8);
    u32 cmd = cmds + 16;
    if ((nm::view::PoseMeshView(e).triangle_count() - 1) != 0) {
        do {
            u32 b0 = nm::view::MeshTriPairView(rec).v0();
            u32 b1 = nm::view::MeshTriPairView(rec).v1();
            u32 b2 = nm::view::MeshTriPairView(rec).v2();
            u32 b3 = nm::view::MeshTriPairView(rec).v3();
            u32 b4 = nm::view::MeshTriPairView(rec).v4();
            u32 b5 = nm::view::MeshTriPairView(rec).v5();
            nm::view::GfxView(cmd)[0].w0() = static_cast<s32>((((b0 * 2) & 0xFF) << 16) | ((b1 << 9) & 0xFE00) | ((b2 * 2) & 0xFF) | 0x06000000);
            nm::view::GfxView(cmd)[0].w1() = static_cast<s32>((((b3 * 2) & 0xFF) << 16) | ((b4 << 9) & 0xFE00) | ((b5 * 2) & 0xFF));
            rec += 6;
            cmd += 8;
            tri += 2;
        } while (tri < static_cast<u32>(nm::view::PoseMeshView(e).triangle_count() - 1));
    }
    if (tri < static_cast<u32>(nm::view::PoseMeshView(e).triangle_count())) {
        u32 b0 = nm::view::MeshTriPairView(rec).v0();
        u32 b1 = nm::view::MeshTriPairView(rec).v1();
        u32 b2 = nm::view::MeshTriPairView(rec).v2();
        nm::view::GfxView(cmd)[0].w0() = static_cast<s32>((((b0 * 2) & 0xFF) << 16) | ((b1 << 9) & 0xFE00) | ((b2 * 2) & 0xFF) | 0x05000000);
        nm::view::GfxView(cmd)[0].w1() = 0;
        cmd += 8;
    }
    nm::view::GfxView(cmd)[0].w0() = static_cast<s32>(0xE7000000);
    nm::view::GfxView(cmd)[0].w1() = 0;
    nm::view::GfxView(cmd)[1].w0() = static_cast<s32>(0xDF000000);
    nm::view::GfxView(cmd)[1].w1() = 0;
}

// func_80029E74 (set_song_tempo)
// Sound-script opcode: sets the tempo from one data byte. A channel with its own
// bank is changed alone; otherwise every channel of the same song gets the new base
// tempo and scaled clock step. Returns the advanced script pointer.
s32 agm_set_song_tempo(P<void> channel, P<u8> data) {
    u32 ch = channel.a;
    u32 val = *data;
    s32 rate = nm::sound_frame_rate();
    s32 ticks_per_sec = static_cast<s32>(val * 0x6000) / 120;
    s32 ticks_per_frame = LIFT_DIV(ticks_per_sec, rate);
    s32 tempo_scale = nm::view::SoundChannelView(ch).tempo_scale();
    s32 scaled_ticks = ticks_per_frame * tempo_scale;
    if (nm::view::SoundChannelView(ch).bank() != 0) {
        nm::view::SoundChannelView(ch).clock_step() = static_cast<s16>(ticks_per_frame);
    } else {
        s32 count = nm::sound_channel_count();
        u32 cur = nm::ref<u32>(nm::addr::sound_channels);
        for (s32 i = 0; i < count; ++i, cur += 0x13C) {
            if (nm::view::SoundChannelView(cur).song() == nm::view::SoundChannelView(ch).song()) {
                nm::view::SoundChannelView(cur).base_tempo() = static_cast<s16>(ticks_per_frame);
                nm::view::SoundChannelView(cur).clock_step() = static_cast<s16>(scaled_ticks >> 7);
            }
        }
    }
    return static_cast<s32>(static_cast<s32>(data.a + 1));
}

// func_80037920 (set_timer)
// Arms an OS timer: stores countdown (or the interval when the countdown is zero),
// interval, queue and message, updates the head timer's remaining time, inserts
// the timer in the list and reprograms the timer interrupt. Returns 0.
s32 agm_set_timer(P<void> timer, s32 countdown_high, s32 countdown_low,
                  s32 interval_high, s32 interval_low, s32 queue, s32 message) {
    u32 t = timer.a;
    nm::view::OSTimerView(t).next() = P<void>(0);    nm::view::OSTimerView(t).prev() = P<void>(0);    nm::view::OSTimerView(t).value_high() = countdown_high;    nm::view::OSTimerView(t).value_low() = countdown_low;    nm::view::OSTimerView(t).interval_high() = interval_high;    nm::view::OSTimerView(t).interval_low() = interval_low;    if ((countdown_high == 0) && (countdown_low == 0)) {
        nm::view::OSTimerView(t).value_high() = interval_high;        nm::view::OSTimerView(t).value_low() = interval_low;    }
    nm::view::OSTimerView(t).queue() = queue;    nm::view::OSTimerView(t).message() = message;    native::os_disable_int();
    u32 list = *P<u32>(kAddrOsTimerList);
    u32 first = *P<u32>(list);
    if (first != list) {
        u32 count = static_cast<u32>(native::os_get_count());
        u32 elapsed = count - static_cast<u32>(nm::os_timer_counter());
        u32 first_hi = static_cast<u32>(nm::view::OSTimerView(first).value_high());
        u32 first_lo = static_cast<u32>(nm::view::OSTimerView(first).value_low());
        u32 rem_hi, rem_lo;
        if ((first_hi > 0U) || ((first_hi == 0U) && (elapsed < first_lo))) {
            rem_lo = first_lo - elapsed;
            rem_hi = first_hi - static_cast<u32>(first_lo < elapsed);
        } else {
            rem_hi = 0;
            rem_lo = 1;
        }
        nm::view::OSTimerView(first).value_high() = static_cast<s32>(rem_hi);        nm::view::OSTimerView(first).value_low() = static_cast<s32>(rem_lo);    }
    native::agm_insert_timer(P<s32>(t));
    u32 first_timer = *P<u32>(*P<u32>(kAddrOsTimerList));
    native::misc_set_timer_intr(nm::view::TimerNodeView(first_timer).delay(), static_cast<u32>(nm::view::TimerNodeView(first_timer).period()));
    native::os_restore_int();
    return 0;
}

// func_800DA568 (draw_front_end_frame)
// Draws one front-end frame: camera, world matrices, scene actors, match object
// models and venue, depth sorting, then hands the frame to the graphics thread and
// flips to the other frame buffer.
void agm_draw_front_end_frame(void) {
    if (nm::venue_mode() != 2) {
        native::entrances_apply_camera(static_cast<s32>(nm::addr::front_end_frame_records + nm::front_end_frame_buffer() * 8));
    }
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::menu_root_bone));
    if (nm::venue_mode() != 2) {
        native::lkd_draw_front_end_extras();
    }
    native::phys_build_ring_side_table();
    const s32 fe_actor_count = (nm::front_end_actor_mode() == 5 && native::scene_ext_state().fe_model_slots > 4)
        ? native::scene_ext_state().fe_model_slots : 4;
    for (s32 i = 0; i < fe_actor_count; ++i) {
        native::scene_actor_frame(i, nm::front_end_frame_count());
    }
    native::cfg_update_match_object_models();
    if (nm::venue_mode() != 0) {
        native::core_update_venue();
    }
    // Depth sort and page hook, then wait for the graphics thread and load pictures.
    native::pmc_compute_draw_object_depths();
    native::ssd_sort_draw_items(1);
    if (nm::venue_mode() != 2) {
        s32 depth = native::qcs_average_model_depth();
        native::lkd_call_page_hook_8011E404(depth);
    }
    nm::front_end_frame_ticks() = native::brc_wait_graphics_count_frames();
    native::lkd_update_front_end_actors();
    native::gcf_load_wanted_pictures();
    native::hands_frame();
    native::misc_hand_frame_to_graphics_thread(static_cast<s32>(nm::addr::front_end_frame_records + nm::front_end_frame_buffer() * 8));
    s32 buf = nm::front_end_frame_buffer();
    s32 prev_img = *P<s32>(nm::addr::front_end_frame_records + buf * 8);
    s32 drawn = nm::front_end_frames_drawn();
    nm::front_end_frame_buffer() = buf ^ 1;
    nm::front_end_frames_drawn() = drawn + 1;
    nm::previous_frame_image() = prev_img;
}

// func_800E3AD8 (store_story_picks)
// Packs the story-mode picks into 16 three-byte records: two roster ordinals plus
// one byte combining three 2-bit values from the pick records. When match type bit 1
// is set the picks are read two at a time.
void agm_store_story_picks(P<s8> saved) {
    u32 saved_at = saved.a;
    u32 picks = nm::addr::select_picks;
    u32 ctrl = nm::addr::select_pick_controller;
    s32 tag_off = ((nm::match_type() & 2) != 0) ? 0xC : 0;
    s32 stride = tag_off + 0xC;
    u32 partner = nm::addr::select_picks + static_cast<u32>(tag_off);
    for (s32 i = 0; i < 0x10; ++i) {
        s32 sup1 = *P<s16>(picks);
        picks += static_cast<u32>(stride);
        *P<s8>(saved_at) = static_cast<s8>(native::roster_id_to_ord(sup1));
        s32 sup2 = *P<s16>(partner);
        nm::view::S8Off12View(saved_at).b1() = static_cast<s8>(native::roster_id_to_ord(sup2));
        u8 c1 = *P<u8>(ctrl - 1);
        u8 c2 = *P<u8>(ctrl);
        ctrl += static_cast<u32>(stride);
        u8 pc = nm::view::Bytes4View(partner).b2();
        partner += static_cast<u32>(stride);
        nm::view::S8Off12View(saved_at).b2() = static_cast<s8>((c1 & 3) | ((pc & 3) * 4) | ((c2 & 3) * 0x10));
        saved_at += 3;
    }
}

// func_800E93D8 (wrestler_state_91_catch_running_man)
// Wrestler state 91 (catching a running man): phase 0 switches to the next move
// index and starts its animation; phase 1 handles object breaks and the end of the
// animation. He is kept out of walls together with his partners throughout.
void agm_wrestler_state_91_catch_running_man(P<void> step) {
    u32 st = step.a;
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::maf_break_backstage_object_at_impact(static_cast<s32>(his));
            native::maf_on_animation_ending(static_cast<s32>(st), 0x2480);
        }
    } else {
        s32 move_idx = nm::view::WrestlerView(his).move_index();
        s32 slot = nm::view::StepContextView(st).slot();
        native::gameplay_wrestler_set_move(static_cast<s32>(his), slot, move_idx + 1);
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), file, 3);
        u32 his3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(his3).phase() + 1;
        nm::view::WrestlerView(his3).phase() = next_phase;
    }
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0, 0);
}

// func_800E9724 (wrestler_state_96_move_continues_man)
// Wrestler state 96 (a move that continues): keeps him out of walls; on the last
// animation frame finishes the animation, picks the next state and, unless flag
// 0x400 of flags_8c is set, rolls the move's aftermath. Clears flag 0x400 afterwards.
void agm_wrestler_state_96_move_continues_man(P<void> step) {
    u32 st = step.a;
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0, 0);
    u32 wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    if (nm::view::WrestlerView(wrs).anim_frames_left() == 1) {
        native::wrs_finish_animation_file(static_cast<s32>(wrs));
        native::gcf_state_after_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)));
        s32 his2 = static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 bit10 = nm::view::WrestlerView(his2).flags_8c() & 0x400;
        if (bit10 == 0) {
            s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a);
            native::gam_roll_move_aftermath(tgt, tgt, his2, 2);
        }
        u32 his3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 nf = nm::view::WrestlerView(his3).flags_8c() & 0xFBFF;
        nm::view::WrestlerView(his3).flags_8c() = static_cast<u16>(nf);
        wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    }
    native::maf_break_backstage_object_at_impact(static_cast<s32>(wrs));
}

// func_800F04B8 (step_picture_script_track)
// Advances one track of a picture script: outputs values interpolated between the
// current key and the next one, and steps to the next key when its duration has
// elapsed. A key with zero duration is copied out unchanged.
void agm_step_picture_script_track(s32 out, P<void> entry, P<void> cursor) {
    u32 cur = cursor.a;
    u32 key = nm::view::PairWordView(entry.a).second_u() + static_cast<u32>(nm::view::PictureScriptKeyView(cur).param_23() * 6);
    s32 dur = nm::view::PictureScriptKeyView(key).duration();
    if (dur == 0) {
        native::mem_copy_memory(static_cast<s32>(key), out, 6);
        return;
    }
    s32 v0 = nm::view::PictureScriptKeyView(key).value();
    s32 t = nm::view::PictureScriptKeyView(cur).value();
    nm::view::PictureScriptOutView(out).pic_id() = static_cast<s16>(v0 + LIFT_DIV((nm::view::PictureScriptKeyView(key).next_value() - v0) * t, dur));
    s32 v2 = nm::view::PictureScriptKeyView(key).param_2();
    nm::view::PictureScriptOutView(out).flag_2() = static_cast<s8>(v2 + LIFT_DIV((nm::view::PictureScriptKeyView(key).next_param_2() - v2) * nm::view::PictureScriptKeyView(cur).value(), static_cast<s32>(nm::view::PictureScriptKeyView(key).duration())));
    s32 v3 = nm::view::PictureScriptKeyView(key).param_3();
    nm::view::PictureScriptOutView(out).flag_3() = static_cast<s8>(v3 + LIFT_DIV((nm::view::PictureScriptKeyView(key).next_param_3() - v3) * nm::view::PictureScriptKeyView(cur).value(), static_cast<s32>(nm::view::PictureScriptKeyView(key).duration())));
    s32 v4 = nm::view::PictureScriptKeyView(key).param_4();
    nm::view::PictureScriptOutView(out).flag_4() = static_cast<s8>(v4 + LIFT_DIV((nm::view::PictureScriptKeyView(key).next_param_4() - v4) * nm::view::PictureScriptKeyView(cur).value(), static_cast<s32>(nm::view::PictureScriptKeyView(key).duration())));
    s16 next_t = static_cast<s16>(static_cast<u16>(nm::view::PictureScriptKeyView(cur).value()) + 1);
    nm::view::PictureScriptKeyView(cur).value() = next_t;    if (static_cast<s32>(next_t) >= static_cast<s32>(nm::view::PictureScriptKeyView(key).duration())) {
        u16 step_idx = nm::view::PictureScriptKeyView(cur).param_23_u();
        nm::view::PictureScriptKeyView(cur).value() = 0;        nm::view::PictureScriptKeyView(cur).param_23() = static_cast<s16>(step_idx + 1);
    }
}

// func_8010E5C8 (wrestler_state_58_r_at_man_in_corner)
// Wrestler state 58 (R attack on a man in the corner): phase 0 starts the animation
// (file chosen by bit 0 of the target's flags_8a) and the slide into place; after
// that each frame steps the slide and watches for the animation ending.
void agm_wrestler_state_58_r_at_man_in_corner(P<void> step) {
    u32 st = step.a;
    u32 wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrs).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
    } else {
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
        s32 bit0 = nm::view::WrestlerView(tgt).flags_8a() & 1;
        s32 file = (bit0 != 0) ? 0x2F24 : 0x2F22;
        native::ama_start_animation(static_cast<s32>(wrs), file, 2);
        native::glc2_start_placement_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0);
        u32 his2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(his2).phase() + 1;
        nm::view::WrestlerView(his2).phase() = next_phase;
        wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    }
    native::chs_step_timed_slide(static_cast<s32>(wrs), 0);
    native::maf_on_animation_ending(static_cast<s32>(st), 0);
}

// func_8010E6D0 (wrestler_state_60_l_at_man_in_corner)
// Wrestler state 60 (L attack on a man in the corner): same flow as state 58 with
// its own animation files.
void agm_wrestler_state_60_l_at_man_in_corner(P<void> step) {
    u32 st = step.a;
    u32 wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrs).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
    } else {
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
        s32 bit0 = nm::view::WrestlerView(tgt).flags_8a() & 1;
        s32 file = (bit0 != 0) ? 0x2F28 : 0x2F26;
        native::ama_start_animation(static_cast<s32>(wrs), file, 2);
        native::glc2_start_placement_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0);
        u32 his2 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(his2).phase() + 1;
        nm::view::WrestlerView(his2).phase() = next_phase;
        wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    }
    native::chs_step_timed_slide(static_cast<s32>(wrs), 0);
    native::maf_on_animation_ending(static_cast<s32>(st), 0);
}

// func_8011D5D0 (try_bring_in_run_in)
// Tries to bring a run-in wrestler into the match in an empty slot. The run-in for
// `side` must still be pending and its condition met (none, a match time, or a match
// area). On success the slot takes the run-in's wrestler and starts state 0xA3.
// Returns 1 if the run-in was started.
s32 agm_try_bring_in_run_in(s32 slot, s32 side) {
    s32 changing = native::wrs_any_wrestler_changing_area();
    if ((changing == 0) && ((nm::match_fade_flags() & 0x40) == 0)) {
        u32 slot_wrs = kAddrWrestlers + static_cast<u32>(slot * 0x358);
        if (static_cast<s16>(nm::view::WrestlerView(slot_wrs).superstar()) == -1) {
            if ((nm::view::WrestlerView(slot_wrs).control_flags() & 2) != 0) {
                s32 cond = (nm::match_flags() & 0x20000)
                               ? nm::run_in_condition_side_1()
                               : *P<s32>(nm::addr::run_in_conditions + side * 4);
                s32 ready = 0;
                u16 side_bit = *P<u16>(nm::addr::run_in_side_bits + side * 2);
                if ((side_bit & nm::match_lock_bits()) != 0) {
                    if (cond == 0) {
                        ready = 1;
                    } else if ((cond & 0x100) != 0) {
                        ready = ((nm::match_minutes() * 0x3C + nm::match_seconds()) >= (cond & 0xFF)) ? 1 : 0;
                    } else if ((cond & 0x200) != 0) {
                        ready = (nm::match_area() == (cond & 0xFF)) ? 1 : 0;
                    }
                }
                if (ready != 0) {
                    u32 side_wrs = kAddrWrestlers + static_cast<u32>(side * 0x358);
                    nm::match_lock_bits() = static_cast<u16>(nm::match_lock_bits() & ~side_bit);
                    nm::view::WrestlerView(slot_wrs).superstar() = nm::view::WrestlerView(side_wrs).rumble_entrant();
                    nm::view::WrestlerView(side_wrs).run_in_bits() = static_cast<s8>(nm::view::WrestlerView(side_wrs).run_in_bits() | 8);
                    native::wh_change_state(static_cast<s32>(slot_wrs), 0xA3);
                    nm::view::WrestlerView(slot_wrs).phase() = 0xD;
                    return 1;
                }
            }
            return 0;
        }
    }
    return 0;
}

// func_8012CD2C (draw_place_row)
// Draws one row of the place list: rows with label bit 0x80 show a framed picture
// with styled text, other rows show a card match entry.
void agm_draw_place_row(P<P<void>> display_list, P<void> row) {
    u32 r = row.a;
    u32 gfx = *P<u32>(display_list.a);
    nm::view::GfxView(gfx)[0].w0() = static_cast<s32>(0xE7000000);
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::view::GfxView(gfx)[1].w0() = static_cast<s32>(0xFC5196A3);
    nm::view::GfxView(gfx)[1].w1() = 0x112CFE7F;
    u32 dl = gfx + 0x10u;

    u16 label = nm::view::MenuRowView(r).label();
    if ((label & 0x80) != 0) {
        u32 pts = *P<u32>(static_cast<u32>(nm::view::MenuRowView(r).style_u()) + 4);
        s32 x0 = static_cast<s32>(nm::view::RowStylePointView(pts)[2].x());
        s32 y0 = static_cast<s32>(nm::view::RowStylePointView(pts)[2].y());
        s32 x1 = static_cast<s32>(nm::view::RowStylePointView(pts)[3].x());
        s32 y1 = static_cast<s32>(nm::view::RowStylePointView(pts)[3].y());
        native::eng_draw_picture_in_quad_dl(dl, 0x4C, x0, x1, y0, y1);
        s32 txt = native::eng_place_text((nm::view::MenuRowView(r).label() & 0xF) | 0x8000);
        s32 pic = native::caa_draw_styled_text_dl(dl, txt, 0x30);
        if (pic != 0) {
            u32 pts2 = *P<u32>(static_cast<u32>(nm::view::MenuRowView(r).style_u()) + 4);
            x0 = static_cast<s32>(nm::view::RowStylePointView(pts2)[0].x());
            y0 = static_cast<s32>(nm::view::RowStylePointView(pts2)[0].y());
            x1 = static_cast<s32>(nm::view::RowStylePointView(pts2)[1].x());
            y1 = static_cast<s32>(nm::view::RowStylePointView(pts2)[1].y());
            (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic)), x0, x1, y0, y1, 0, 0x50);
        }
        *P<u32>(display_list.a) = dl;
    } else {
        *P<u32>(display_list.a) = dl;
        s32 cur_match = nm::card_current_match();
        native::htm_draw_card_match_entry(static_cast<s32>(display_list.a), static_cast<s32>(r), cur_match);
    }
}

// func_8012DF98 (init_player_page)
// Sets up the player-options page: picks the row list for the menu context and
// match type, resets the cursor and disables rows that need more controllers.
// Returns the page's screen number (6).
s32 agm_init_player_page(void) {
    s32 rows = nm::player_page_rows();
    s32 context = native::ovl_menu_context();
    u32 list;
    if (context == 4) {
        s32 mt = nm::match_type();
        if ((mt & 1) != 0) {
            list = nm::addr::player_options_list_ctx4_type_1;
        } else if ((mt & 4) != 0) {
            list = nm::addr::player_options_list_ctx4_type_4;
        } else {
            list = nm::addr::player_options_list_ctx4_default;
        }
    } else {
        s32 mt = nm::match_type();
        if ((mt & 0x200) != 0) {
            list = nm::addr::player_options_list_rumble;
        } else if ((mt & 4) != 0) {
            list = nm::addr::player_options_list_type_4;
        } else if ((mt & 2) != 0) {
            list = nm::addr::player_options_list_type_2;
        } else if ((mt & 8) != 0) {
            list = kAddrPlayerOptionsListType8;
        } else {
            list = nm::addr::player_options_list_default;
        }
    }
    native::agm_set_player_rows_from_list(rows, static_cast<s32>(list), 8);
    nm::view::MenuScreenView(nm::addr::player_page_screen_record).cursor() = 0;
    native::agm_disable_rows_needing_more_controllers(6, 1);
    return 6;
}

// func_8013B14C (start_special_superstar_match)
// Starts a special match from the table entry found for `key`: sets the match type,
// puts the entry's wrestlers into slots (the player keeps his own wrestler if it is
// the entry's second one), rebuilds the rules and match set-up, and goes to screen 40.
s32 agm_start_special_superstar_match(s32 key) {
    u32 entry = static_cast<u32>(static_cast<s32>(native::wr_find_special_match_entry(key).a));
    s32 base_mt = nm::match_type() & ~0xFFF;
    nm::match_type() = base_mt;
    s32 kind = ((nm::view::Bytes4View(entry).b3() & 0xF) == 1) ? 0x100002 : 0x100001;
    s32 new_mt = base_mt | kind;
    nm::match_type() = new_mt;
    s32 sup2 = native::roster_ord_to_id(static_cast<s32>(nm::view::Bytes4View(entry).b2()));
    s32 p1_sup = nm::match_slot_superstars();
    if (p1_sup == sup2) {
        native::wh_put_player_1_superstar_in_slot(1, p1_sup, nm::match_slot_costumes());
    } else {
        nm::match_slot_controller_1() = 1;
    }
    s32 sup1 = native::roster_ord_to_id(static_cast<s32>(nm::view::Bytes4View(entry).b1()));
    native::wh_put_cpu_superstar_in_slot(0, sup1, 0);
    s32 bit1 = nm::match_type() & 2;
    if (bit1 != 0) {
        s32 sup2_again = native::roster_ord_to_id(static_cast<s32>(nm::view::Bytes4View(entry).b2()));
        native::wh_put_cpu_superstar_in_slot(1, sup2_again, 0);
    }
    native::wr_reinit_rules_page();
    native::gce_set_up_match_slots(0);
    native::hooks_match_finalize(1);
    return native::mn_go_to_screen_40(0x3E);
}

// func_80140ED8 (step_menu_widgets)
// Steps every menu widget in all the widget pools for one frame.
void agm_step_menu_widgets(void) {
    for (s32 i = 0, off = 0; i < 0x50; ++i, off += 0x13C) {
        native::caa_step_menu_widget(P<void>(nm::widget_pool_0() + off));
    }
    for (s32 j = 0, off = 0; j < 0x41; ++j, off += 0x13C) {
        native::caa_step_menu_widget(nm_arg<P<void>>(nm::widget_double_pool() + off));
        native::caa_step_menu_widget(nm_arg<P<void>>(nm::view::PairWordView(nm::addr::widget_double_pool).second() + off));
    }
    for (s32 k = 0, off = 0; k < 0x19; ++k, off += 0x13C) {
        native::caa_step_menu_widget(P<void>(nm::widget_pool_3() + off));
    }
    for (s32 m = 0, off = 0; m < 3; ++m, off += 0x13C) {
        native::caa_step_menu_widget(P<void>(nm::widget_pool_4() + off));
    }
}

// func_8014391C (wrestler_state_143_throw_weapon)
// Wrestler state 143 (throwing a held weapon): phase 0 starts the throw animation
// for the weapon kind; in phase 1 the object is released on frame 14 and the state
// ends with the animation.
void agm_wrestler_state_143_throw_weapon(P<void> step) {
    u32 st = step.a;
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0x40800000, 0, 0xFFFFE);
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            s32 frame = nm::view::WrestlerView(his).anim_frame();
            if (frame == 0xE) {
                native::cfg_release_held_object(static_cast<s32>(his), 3);
            }
            native::maf_on_animation_ending(static_cast<s32>(st), 0);
        }
    } else {
        s32 kind = native::pmc_held_weapon_kind(P<void>(his));
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), kind + 0x30E3, 3);
        u32 his4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(his4).phase() + 1;
        nm::view::WrestlerView(his4).phase() = next_phase;
    }
}

// func_80004DD8 (load_save_from_flash)
// Reads the save image back from flash, block by block from the last mapped block
// down to block 0 (the last block may be a partial page count). Returns 1 at once
// for a blank header (generation 0, write count 1), -1 on failure or if there is no
// save image, else the last block read result.
s32 agm_load_save_from_flash(void) {
    s32 result = -1;
    if (nm::flash_save_image() != 0) {
        if ((nm::flash_header_generation() == 0) && (nm::ref<s32>(nm::addr::flash_header_write_count) == 1)) {
            return 1;
        }
        u32 block = static_cast<u16>(nm::view::FlashHeaderView(nm::addr::flash_header_generation).flags());
        u32 rem = static_cast<u32>(nm::flash_save_size()) % 120U;
        u32 pages = ((rem << 16) == 0) ? 0x78U : rem;
        if (static_cast<s32>(block << 16) > 0) {
            for (;;) {
                block -= 1;
                s32 idx = static_cast<s16>(block);
                result = static_cast<s16>(native::save_read_block_from_flash(static_cast<s32>(*P<s16>(nm::addr::flash_block_map + idx * 2)), idx, static_cast<s16>(pages)));
                if (result != -1) {
                    pages = 0x78;
                    if (idx > 0) {
                        continue;
                    }
                }
                break;
            }
        }
    }
    return result;
}

// func_80010E50 (make_rotation_xyz)
// Builds a rotation matrix from X, Y and Z angles in degrees (using the game's own
// degrees-to-radians constant) into a float matrix; translation is zeroed.
void agm_make_rotation_xyz(P<void> matrix, f32 angle_x, f32 angle_y, f32 angle_z) {
    u32 m = matrix.a;
    f32 d2r = nm::degrees_to_radians();
    f32 sx = native::math_sinf(static_cast<f32>(angle_x * d2r));
    f32 cx = native::math_cosf(static_cast<f32>(angle_x * d2r));
    f32 sy = native::math_sinf(static_cast<f32>(angle_y * d2r));
    f32 cy = native::math_cosf(static_cast<f32>(angle_y * d2r));
    f32 sz = native::math_sinf(static_cast<f32>(angle_z * d2r));
    f32 cz = native::math_cosf(static_cast<f32>(angle_z * d2r));
    f32 cz_sy = cz * sy;
    f32 sz_sy = sz * sy;
    nm::view::MtxFView(m).m03() = 0.0f;    nm::view::MtxFView(m).m13() = 0.0f;    nm::view::MtxFView(m).m20() = sy;
    nm::view::MtxFView(m).m23() = 0.0f;    nm::view::MtxFView(m).m30() = 0.0f;    nm::view::MtxFView(m).m31() = 0.0f;    nm::view::MtxFView(m).m32() = 0.0f;    nm::view::MtxFView(m).m00() = cz * cy;
    nm::view::MtxFView(m).m22() = cy * cx;
    nm::view::MtxFView(m).m10() = -sz * cy;
    nm::view::MtxFView(m).m21() = -cy * sx;
    nm::view::MtxFView(m).m33() = 1.0f;
    nm::view::MtxFView(m).m01() = (sz * cx) + (cz_sy * sx);
    nm::view::MtxFView(m).m02() = (sz * sx) - (cz_sy * cx);
    nm::view::MtxFView(m).m11() = (cz * cx) - (sz_sy * sx);
    nm::view::MtxFView(m).m12() = (cz * sx) + (sz_sy * cx);
}

// func_80037C60 (insert_timer)
// Inserts a timer into the OS delta list: walks the list subtracting each earlier
// timer's remaining time, stores the leftover in the new timer and shortens the
// following timer by the same amount. Returns the high word of the leftover time.
u32 agm_insert_timer(P<s32> timer) {
    u32 t = timer.a;
    native::os_disable_int();
    u32 list = *P<u32>(kAddrOsTimerList);
    u32 next = *P<u32>(list);
    u32 left_hi = static_cast<u32>(nm::view::OSTimerView(t).value_high());
    u32 left_lo = static_cast<u32>(nm::view::OSTimerView(t).value_low());
    if (next != list) {
        for (;;) {
            u32 next_hi = static_cast<u32>(nm::view::OSTimerView(next).value_high());
            u32 next_lo = static_cast<u32>(nm::view::OSTimerView(next).value_low());
            if ((next_hi < left_hi) || ((left_hi == next_hi) && (next_lo < left_lo))) {
                next = static_cast<u32>(P<void>(nm::view::OSTimerView(next).next()).a);
                u32 borrow = (left_lo < next_lo) ? 1U : 0U;
                left_lo -= next_lo;
                left_hi = (left_hi - next_hi) - borrow;
                if (next != *P<u32>(kAddrOsTimerList)) {
                    continue;
                }
            }
            break;
        }
    }
    u32 head = *P<u32>(kAddrOsTimerList);
    nm::view::OSTimerView(t).value_high() = static_cast<s32>(left_hi);    nm::view::OSTimerView(t).value_low() = static_cast<s32>(left_lo);    if (next != head) {
        u32 next_lo = static_cast<u32>(nm::view::OSTimerView(next).value_low());
        nm::view::OSTimerView(next).value_high() = static_cast<s32>((nm::view::OSTimerView(next).value_high() - left_hi) - (next_lo < left_lo));
        nm::view::OSTimerView(next).value_low() = next_lo - left_lo;
    }
    u32 prev = static_cast<u32>(P<void>(nm::view::OSTimerView(next).prev()).a);
    nm::view::OSTimerView(t).next() = P<void>(next);    nm::view::OSTimerView(t).prev() = P<void>(prev);    nm::view::TimerNodeView(prev).next() = t;
    nm::view::OSTimerView(next).prev() = P<void>(t);    native::os_restore_int();
    return left_hi;
}

// func_800E5534 (pack_default_created_superstars)
// Builds the controller-pak image of the 18 default created wrestlers: for each one,
// four packed costume records and a packed moveset, each block followed by its
// checksum, plus a checksum over the whole image.
void agm_pack_default_created_superstars(void) {
    native::mem_zero_bytes(nm::pak_buffer(), 0x2300);
    native::menu_load_roster_files();
    s32 offset = 0;
    s32 moveset_off = 0x1368;
    for (s32 i = 0; i < 0x12; ++i) {
        // Stage each 0x4E-byte costume record in the not-yet-filled 0xDC-byte moveset slot
        // for this entrant; roster_load_moves immediately zeroes all 0xD8 bytes afterwards.
        s32 moveset_dst = nm::pak_buffer() + moveset_off;
        for (s32 j = 0, c_off = 0; j < 4; ++j, c_off += 0x44) {
            native::roster_build_record(i + 0xB01, j, moveset_dst);
            native::hooks_pack_record(static_cast<s32>(nm::pak_buffer() + offset + c_off), moveset_dst);
        }
        native::roster_load_moves(i + 0xB01, moveset_dst);
        native::hooks_pack_moves(moveset_dst, moveset_dst);
        s32 base_c = nm::pak_buffer() + offset;
        native::mem_store_save_checksum(P<void>(base_c + 0x110), base_c, 0x110);
        offset += 0x114;
        s32 base_m = nm::pak_buffer() + moveset_off;
        native::mem_store_save_checksum(P<void>(base_m + 0xD8), base_m, 0xD8);
        moveset_off += 0xDC;
    }
    s32 pak = nm::pak_buffer();
    native::mem_store_save_checksum(P<void>(pak + 0x22E0), pak, 0x22E0);
    native::menu_free_roster_files();
}

// func_8010CD18 (pick_victory_scene)
// When match flags 0x14000 are clear and the finish area is below 10: if the
// winning slot has a controller and its wrestler has an entry in the victory scene
// table, sets up that scene (scene id, song, winner) and returns screen 0x2D.
// Otherwise returns 0.
s32 agm_pick_victory_scene() {
    if (((nm::match_flags() & 0x14000) == 0) && (nm::match_finish_area() < 0xAU)) {
        s32 bits = nm::match_result_bits();
        s32 winner_slot = -1;
        if ((bits & 1) != 0) {
            winner_slot = 0;
        } else if ((bits & 2) != 0) {
            winner_slot = 1;
        } else if ((bits & 4) != 0) {
            winner_slot = 2;
        } else if ((bits & 8) != 0) {
            winner_slot = 4;
        }
        if (winner_slot >= 0) {
            s32 slot_off = winner_slot * 4;
            if (*P<s32>(nm::addr::match_slot_controllers + slot_off) != 0) {
                s32 sup = *P<s32>(nm::addr::match_slot_superstars + slot_off);
                for (s32 i = 0; i < 6; ++i) {
                    u32 rec = nm::addr::victory_scene_table + static_cast<u32>(i * 6);
                    if (*P<s16>(rec) == sup) {
                        u16 scene = nm::view::IntroPicSpecView(rec).pic_id();
                        u16 song = nm::view::IntroPicSpecView(rec).pal_id();
                        nm::save_request() = winner_slot;
                        nm::save_screen_kind() = 0;
                        nm::scene_song() = song;
                        nm::ref<u16>(nm::addr::victory_scene) = scene;
                        nm::ref<s16>(nm::addr::scene_winner_extras_byte_6) = static_cast<s16>(*P<u8>(nm::addr::slot_extras_byte_6 + winner_slot * 8));
                        return 0x2D;
                    }
                }
            }
        }
    }
    return 0;
}

// func_80127214 (start_double_team_move)
// Starts a double-team move: decides which attacker takes which side from their
// facing, puts lead, partner and victim into states 0x83/0x84/0x85 and cross-links
// the three wrestlers' target, partner and link slots.
void agm_start_double_team_move(P<void> lead, P<void> partner, s32 man, s32 flags) {
    u32 l = lead.a;
    u32 p = partner.a;
    u32 m = static_cast<u32>(man);
    s32 diff = native::math_angle_difference(nm::view::WrestlerView(l).facing(), nm::view::WrestlerView(p).facing());
    if (diff < 0) {
        nm::view::WrestlerView(l).grab_flags() = nm::view::WrestlerView(l).grab_flags() | 0x8000;
        nm::view::WrestlerView(p).grab_flags() = nm::view::WrestlerView(p).grab_flags() | 0x10000;
    } else {
        nm::view::WrestlerView(l).grab_flags() = nm::view::WrestlerView(l).grab_flags() | 0x10000;
        nm::view::WrestlerView(p).grab_flags() = nm::view::WrestlerView(p).grab_flags() | 0x8000;
    }
    native::wh_set_state_letting_go(static_cast<s32>(l), 0x83);
    native::wh_set_state_letting_go(static_cast<s32>(p), 0x84);
    native::wh_set_state_letting_go(man, 0x85);
    nm::view::WrestlerView(l).flags_80() = static_cast<u16>(nm::view::WrestlerView(l).flags_80() | 1);
    nm::view::WrestlerView(l).flags_88() = static_cast<u16>(nm::view::WrestlerView(l).flags_88() | 6);
    nm::view::WrestlerView(p).flags_80() = static_cast<u16>(nm::view::WrestlerView(p).flags_80() | 1);
    nm::view::WrestlerView(p).flags_88() = static_cast<u16>(nm::view::WrestlerView(p).flags_88() | 2);
    nm::view::WrestlerView(m).flags_80() = static_cast<u16>(nm::view::WrestlerView(m).flags_80() | 1);
    nm::view::WrestlerView(m).flags_88() = static_cast<u16>(nm::view::WrestlerView(m).flags_88() | 2);
    nm::view::WrestlerView(l).grab_flags() = nm::view::WrestlerView(l).grab_flags() | ((nm::view::WrestlerView(p).grab_flags() & 4) | (flags & 0xFFFF));
    nm::view::WrestlerView(l).team_partner_slot() = static_cast<s32>(nm::view::WrestlerView(p).slot());
    nm::view::WrestlerView(l).team_man_slot() = static_cast<s32>(nm::view::WrestlerView(m).slot());
    nm::view::WrestlerView(l).target_slot() = static_cast<s32>(nm::view::WrestlerView(m).slot());
    nm::view::WrestlerView(l).partner_slot() = static_cast<s32>(nm::view::WrestlerView(p).slot());
    s32 kept = nm::view::WrestlerView(p).grab_flags() & 0x18080;
    nm::view::WrestlerView(p).target_slot() = static_cast<s32>(nm::view::WrestlerView(m).slot());
    nm::view::WrestlerView(p).partner_slot() = static_cast<s32>(nm::view::WrestlerView(l).slot());
    nm::view::WrestlerView(p).grab_flags() = kept | (nm::view::WrestlerView(l).grab_flags() & 0x7000);
    nm::view::WrestlerView(m).target_slot() = static_cast<s32>(nm::view::WrestlerView(l).slot());
    nm::view::WrestlerView(m).link_slot() = static_cast<s32>(nm::view::WrestlerView(l).slot());
    nm::view::WrestlerView(m).partner_slot() = static_cast<s32>(nm::view::WrestlerView(p).slot());
}

// func_8012DE88 (set_player_rows_from_list)
// Fills the player-options rows from a list of label codes terminated by a negative
// value. Code 0x35 hides its row and centres the previous row between the two;
// remaining rows up to `count` are hidden.
void agm_set_player_rows_from_list(s32 rows, P<s8> list, s32 count) {
    u32 list_at = list.a;
    u32 row = static_cast<u32>(rows);
    s32 i = 0;
    s8 listed = *P<s8>(list_at);
    while (listed >= 0) {
        if (listed == 0x35) {
            u32 prev_def = nm::view::MenuRowView(row - 0x88).def_u();
            u32 cur_def = static_cast<u32>(P<void>(nm::view::MenuRowView(row).def()).a);
            nm::view::MenuRowView(row).label() = static_cast<s16>(0xFFFF);
            nm::view::MenuRowView(row).flags() = static_cast<u16>(nm::view::MenuRowView(row).flags() | 1);
            nm::view::MenuRowView(row - 0x88).x() = static_cast<f32>((*P<s16>(prev_def) + *P<s16>(cur_def)) / 2);
        } else {
            nm::view::MenuRowView(row).flags() = static_cast<u16>(nm::view::MenuRowView(row).flags() & 0xFFF0);
            u32 cur_def = static_cast<u32>(P<void>(nm::view::MenuRowView(row).def()).a);
            nm::view::MenuRowView(row).label() = static_cast<s16>(static_cast<s32>(listed) + 0x700);
            nm::view::MenuRowView(row).x() = static_cast<f32>(nm::view::RowStylePointView(cur_def)[0].x());
            nm::view::MenuRowView(row).y() = static_cast<f32>(nm::view::RowStylePointView(cur_def)[0].y());
        }
        list_at += 1;
        i += 1;
        row += 0x88;
        listed = *P<s8>(list_at);
    }
    while (i < count) {
        nm::view::MenuRowView(row).label() = static_cast<s16>(0xFFFF);
        nm::view::MenuRowView(row).flags() = static_cast<u16>(nm::view::MenuRowView(row).flags() | 1);
        i += 1;
        row += 0x88;
    }
}

// func_801305D4 (set_bracket_final_rows)
// Lays out the last rows of the tournament bracket. When the pick-5 controller byte
// is non-zero, rows 15/16 become the labelled pair, row 17 is enabled and rows 20/22
// are disabled; otherwise rows 20 and 22 are restyled and placed as the pair.
void agm_set_bracket_final_rows() {
    u32 base = static_cast<u32>(nm::bracket_widgets());
    if (nm::select_pick_controller_5() != 0) {
        u32 row17 = base + 0x908;
        nm::view::MenuRowView(row17).label() = static_cast<s16>(0xFFFF);
        nm::view::MenuRowView(row17).list_count() = 5;
        nm::view::MenuRowView(row17).list_top() = 5;
        nm::view::MenuRowView(row17).word_7a() = -1;
        nm::view::MenuRowView(row17).word_78() = -1;
        nm::view::MenuRowView(row17).flags() = static_cast<u16>(nm::view::MenuRowView(row17).flags() & 0xFFF0);
        nm::bracket_entrant_a() = 0xA;
        nm::bracket_entrant_b() = 0xB;
        nm::bracket_cursor() = 0x11;
        u32 row15 = base + 15 * 0x88;
        u32 row16 = base + 16 * 0x88;
        nm::view::MenuRowView(row15).label() = 0x137A;
        nm::view::MenuRowView(row15).x() = -78.0f;
        nm::view::MenuRowView(row15).y() = 105.0f;
        nm::view::MenuRowView(row16).label() = 0x137B;
        nm::view::MenuRowView(row16).x() = 78.0f;
        nm::view::MenuRowView(row16).y() = 105.0f;
        nm::view::MenuRowView(row15).flags() = static_cast<u16>(nm::view::MenuRowView(row15).flags() & 0xFFF0);
        nm::view::MenuRowView(row16).flags() = static_cast<u16>(nm::view::MenuRowView(row16).flags() & 0xFFF0);
        u32 row20 = base + 20 * 0x88;
        u32 row22 = base + 22 * 0x88;
        nm::view::MenuRowView(row20).flags() = static_cast<u16>(nm::view::MenuRowView(row20).flags() | 1);
        nm::view::MenuRowView(row22).flags() = static_cast<u16>(nm::view::MenuRowView(row22).flags() | 1);
        return;
    }
    u32 row20 = base + 0xAA0;
    nm::view::MenuRowView(row20).style() = P<void>(static_cast<s32>(nm::addr::menu_row_style_60));    nm::view::MenuRowView(row20).x() = -78.0f;
    nm::view::MenuRowView(row20).y() = 105.0f;
    u32 row22 = base + 22 * 0x88;
    nm::view::MenuRowView(row22).x() = 78.0f;
    nm::view::MenuRowView(row22).y() = 105.0f;
    nm::view::MenuRowView(row22).style() = P<void>(static_cast<s32>(nm::addr::menu_row_style_60));    nm::view::MenuRowView(row22).flags() = static_cast<u16>(nm::view::MenuRowView(row22).flags() | 0xC);
}

u16 movex_slot_stance(s32 slot);

// func_801307B8 (pick_stand_file)
// Chooses the standing animation file for a wrestler. Only `which` 1 and 7 are
// handled: 7 gives the plain stance for his movement style; 1 gives a weapon-holding
// stance, or a hurt stance when the hurt body part's health is below a threshold.
// Other values return the caller's s1 register unchanged.
s32 agm_pick_stand_file(s32 wrestler, s32 style_fallback, s32 which) {
    s32 kept_s1 = 0;
    s32 style = native::hfs_movement_style(wrestler, style_fallback);
    u32 wrs = static_cast<u32>(wrestler);
    const s32 slot = static_cast<s32>(nm::view::WrestlerView(wrs).slot());
    if (which != 1) {
        if (which == 7) {
            if (const u16 custom_st = native::movex_slot_stance(slot)) {
                return static_cast<s32>(custom_st);
            }
            return style + 0x2DD9;
        }
        return kept_s1;
    }
    s32 bit0 = nm::view::WrestlerView(wrs).held_flags() & 1;
    s32 file;
    if (bit0 != 0) {
        s32 kind = native::pmc_held_weapon_kind(P<void>((u32)wrestler));
        s32 kind7 = kind * 7;
        file = kind7 + 0x306C;
    } else {
        f32 hp = native::wh_body_part_health(wrestler, static_cast<s32>(nm::view::WrestlerView(wrs).hurt_part()));
        const u16 custom_st = native::movex_slot_stance(slot);
        file = custom_st ? static_cast<s32>(custom_st) : (style + 0x2DD9);
        if (static_cast<f64>(hp) < nm::f64_15_7()) {
            file = static_cast<s32>(nm::view::WrestlerView(wrs).hurt_part()) + 0x2DE2;
        }
    }
    return file;
}

// func_8013CAE4 (copy_or_swap_edit_superstars)
// Data page: copies edit wrestler `a` over `b`, or swaps the two when the action is
// 0x634, using temporary heap copies, and sets bit 0x20 or 0x40 in the data page
// screen's state word for each slot written. Slots 0x12 and up map to the 0xB01..
// ID range, lower ones to 0xA01...
void agm_copy_or_swap_edit_superstars(s32 a, s32 b, s32 action) {
    nm::costume_copies() = static_cast<s32>(native::mem_heap_alloc(0x138).a);
    nm::moveset_copy() = static_cast<s32>(native::mem_heap_alloc(0xD8).a);
    s32 id_a = (a >= 0x12) ? ((a & 0xF) + 0xB01) : (a + 0xA01);
    s32 id_b = (b >= 0x12) ? ((b & 0xF) + 0xB01) : (b + 0xA01);
    if (action == 0x634) {
        native::ssd_copy_superstar_data(id_a, -1);
        native::ssd_copy_superstar_data(id_b, id_a);
        native::ssd_copy_superstar_data(-1, id_b);
        u16 mv = nm::view::MenuScreenView(nm::addr::data_page_screen_record).moving();
        nm::view::MenuScreenView(nm::addr::data_page_screen_record).moving() = static_cast<u16>(mv | ((a >= 0x12) ? 0x20 : 0x40));
    } else {
        native::ssd_copy_superstar_data(id_a, id_b);
    }
    u16 mv2 = nm::view::MenuScreenView(nm::addr::data_page_screen_record).moving();
    nm::view::MenuScreenView(nm::addr::data_page_screen_record).moving() = static_cast<u16>(mv2 | ((b >= 0x12) ? 0x20 : 0x40));
    native::mem_heap_free(P<void>(nm::costume_copies()));
    s32 mcopy = nm::moveset_copy();
    nm::costume_copies() = 0;
    native::mem_heap_free(mcopy);
    nm::moveset_copy() = 0;
}

// func_800289F0 (update_channel_pitch)
// Recomputes a sound channel's pitch: applies glide towards the note pitch, adds the
// bend and `pitch_offset`, and if the total changed sends the new pitch ratio
// (2^(total/12), capped at 2.0) to the channel's synth voice.
void agm_update_channel_pitch(P<void> channel, s32 index, f32 pitch_offset) {
    u32 ch = channel.a;
    u8 glide_frames = nm::view::SoundChannelView(ch).glide_frames();
    f32 pitch = nm::view::SoundChannelView(ch).note_pitch();
    if (glide_frames != 0) {
        u16 frames_played = nm::view::SoundChannelView(ch).frames_played();
        if (static_cast<u32>(glide_frames) >= static_cast<u32>(frames_played)) {
            f32 from = nm::view::SoundChannelView(ch).glide_from();
            pitch = from + (((pitch - from) / static_cast<f32>(glide_frames)) * static_cast<f32>(frames_played));
        }
        nm::view::SoundChannelView(ch).glide_pitch() = pitch;
    }
    f32 total = pitch + (pitch_offset + nm::view::SoundChannelView(ch).bend());
    if (total != nm::view::SoundChannelView(ch).last_pitch()) {
        f64 scaled = static_cast<f64>(total) * nm::f64_0p08333333333333333();
        nm::view::SoundChannelView(ch).last_pitch() = total;
        f32 x = static_cast<f32>(scaled);
        f32 ratio = native::chs_power_of_two(x);
        if (nm::f64_2() < static_cast<f64>(ratio)) {
            ratio = 2.0f;
            nm::view::SoundChannelView(ch).velocity() = 0;
        }
        native::gta_n_al_syn_set_pitch(P<void>(nm::sound_voices() + index * 0x1C), ratio);
    }
}

// func_80029470 (reset_sound_channel)
// Clears a sound channel record and loads the playback defaults (levels, pan,
// envelope rates, tempo from the frame rate, current wave data). The voice-playing
// byte is preserved across the reset.
void agm_reset_sound_channel(P<s8> channel) {
    u32 ch = channel.a;
    u8 saved_c9 = nm::view::SoundChannelView(ch).voice_playing();
    nm::view::SoundChannelView(ch).script() = 0;
    nm::state::zero_sound_channel_at(ch);
    nm::view::SoundChannelView(ch).last_reverb() = static_cast<s8>(0xFF);
    nm::view::SoundChannelView(ch).last_pan() = static_cast<s8>(0xFF);
    s32 tempo = LIFT_DIV(0x6000, nm::sound_frame_rate());
    nm::view::SoundChannelView(ch).fixed_velocity() = 0x7F;
    nm::view::SoundChannelView(ch).level() = 0x7F;
    nm::view::SoundChannelView(ch).envelope_peak() = 0x7F;
    nm::view::SoundChannelView(ch).decay_frames() = static_cast<s8>(0xFF);
    nm::view::SoundChannelView(ch).envelope_sustain() = 0x7F;
    nm::view::SoundChannelView(ch).pan() = 0x40;
    nm::view::SoundChannelView(ch).envelope_time_scale() = 1;
    nm::view::SoundChannelView(ch).attack_frames() = 1;
    nm::view::SoundChannelView(ch).release_frames() = 0xF;
    s32 bank = nm::wave_data_now();
    nm::view::SoundChannelView(ch).last_volume() = static_cast<s16>(0xFFFF);
    nm::view::SoundChannelView(ch).note_length() = 1;
    nm::view::SoundChannelView(ch).level_track_counter() = 1;
    nm::view::SoundChannelView(ch).bend_track_counter() = 1;
    nm::view::SoundChannelView(ch).stop_countdown() = -1;
    nm::view::SoundChannelView(ch).volume() = 0x80;
    nm::view::SoundChannelView(ch).pan_scale() = 0x80;
    nm::view::SoundChannelView(ch).tempo_scale() = 0x80;
    nm::view::SoundChannelView(ch).last_pitch() = 99.9f;
    nm::view::SoundChannelView(ch).bend_range() = 0.03125f;
    nm::view::SoundChannelView(ch).attack_rate() = 1.0f;
    nm::view::SoundChannelView(ch).decay_rate() = 0.003921569f;
    nm::view::SoundChannelView(ch).release_rate() = 0.06666667f;
    nm::view::SoundChannelView(ch).base_tempo() = static_cast<s16>(tempo);
    nm::view::SoundChannelView(ch).clock_step() = static_cast<s16>(tempo);
    if (bank == 0) {
        bank = nm::default_sample_bank();
    }
    nm::view::SoundChannelView(ch).wave_data() = bank;
    nm::view::SoundChannelView(ch).voice_playing() = saved_c9;
}

// func_8002D740 (n_fx_load_output_buffer)
// Reverb: emits the audio commands that load a delay line's output into a work
// buffer. With a resampler attached the read position is modulated and the data is
// resampled; otherwise it is a straight buffer load. Returns the advanced command
// pointer.
P<void> agm_n_fx_load_output_buffer(P<void> fx, P<void> delay, s32 buffer, s32 commands) {
    u32 d = delay.a;
    u32 f = fx.a;
    if (static_cast<u32>(static_cast<P<void>>(nm::view::ALDelayView(d).rs()).a) != 0) {
        s32 span = nm::view::ALDelayView(d).output() - nm::view::ALDelayView(d).input();
        f32 mod = native::eng_fx_mod_func(P<void>(d), 0xB8);
        f32 ratio = static_cast<f32>(nm::f64_1_14() -
            static_cast<f64>(static_cast<f32>(LIFT_TRUNC_W_S((mod / static_cast<f32>(span)) * 32768.0f)) / 32768.0f));
        u32 rs = static_cast<u32>(static_cast<P<void>>(nm::view::ALDelayView(d).rs()).a);
        f32 fdelta = nm::view::ALResamplerView(rs).delta() + (ratio * static_cast<f32>(0xB8));
        s32 idelta = LIFT_TRUNC_W_S(fdelta);
        nm::view::ALResamplerView(rs).delta() = fdelta - static_cast<f32>(idelta);
        s32 addr = nm::view::ALFxView(f).input() + ((nm::view::ALDelayView(d).rsdelta() - nm::view::ALDelayView(d).output()) * 2);
        s32 align_s = (addr & 7) >> 1;
        s32 align_b = align_s * 2;
        u32 acmd = static_cast<u32>(static_cast<s32>(native::hfs_n_fx_load_buffer(P<void>(f), static_cast<u32>(addr - align_b), 0x2E0, idelta + align_s, P<void>((u32)commands)).a));
        u32 rs2 = static_cast<u32>(static_cast<P<void>>(nm::view::ALDelayView(d).rs()).a);
        s32 phys = native::os_virtual_to_physical(nm::view::ALResamplerView(rs2).state_i());
        nm::view::GfxView(acmd).w0() = (phys & 0xFFFFFF) | 0x05000000;
        nm::view::GfxView(acmd).w1() = (nm::view::ALResamplerView(rs2).first() << 30) |
                            ((LIFT_TRUNC_W_S(ratio * 32768.0f) & 0xFFFF) << 14) |
                            ((align_b | 0x2E0) * 4) | ((buffer >> 8) & 3);
        nm::view::ALResamplerView(rs2).first() = 0;
        nm::view::ALDelayView(d).rsdelta() = nm::view::ALDelayView(d).rsdelta() + (idelta - 0xB8);
        return P<void>(acmd + 8);
    }
    return P<void>(static_cast<u32>(static_cast<s32>(native::hfs_n_fx_load_buffer(P<void>(f), static_cast<u32>(nm::view::ALFxView(f).input() - (nm::view::ALDelayView(d).output() * 2)), buffer, 0xB8, P<void>((u32)commands)).a)));
}

// func_800E9680 (wrestler_state_95_move_continues_attacker)
// Wrestler state 95 (attacker side of a move that continues): unless a turnaround
// was started, keeps him out of walls, flags the target (0x400) on the last frame
// when the move record has flag 0x80000, spawns the move's effect object and waits
// for the animation to end.
void agm_wrestler_state_95_move_continues_attacker(s32 step) {
    u32 st = static_cast<u32>(step);
    s32 turned = native::hfs_start_move_turnaround(step);
    if (turned == 0) {
        native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0, 0);
        u32 wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        if (nm::view::WrestlerView(wrs).anim_frames_left() == 1) {
            u32 mv = static_cast<u32>(P<void>(nm::view::WrestlerView(wrs).move_record()).a);
            s32 bit19 = nm::view::MoveRecordView(mv).flags() & 0x80000;
            if (bit19 != 0) {
                u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
                s32 nf = nm::view::WrestlerView(tgt).flags_8c() | 0x400;
                nm::view::WrestlerView(tgt).flags_8c() = static_cast<u16>(nf);
                wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
            }
        }
        native::ama_spawn_move_effect_object(static_cast<s32>(wrs), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0);
        native::wh_mark_man_after_move_effect(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)));
        native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)));
        native::maf_on_animation_ending(step, 0x2480);
    }
}

// func_800EB970 (within_reach)
// Tests whether `man` is within `distance` of the point at from+0x120, measured to
// the edge of his body ellipse (a fixed 33-unit circle round the body position, or
// the full body extent when he is lying, flagged, or `use_body` is 1). Optionally
// writes the direction angle to `out_angle`. Returns 1 when in reach.
s32 agm_within_reach_native(s32 from, P<void> man, f32 distance, s32* out_angle, s32 use_body) {
    nm::BodyExtent ext{};
    u32 m = man.a;
    if (native::hiac_is_active()) {
        const u32 f = static_cast<u32>(from);
        constexpr u32 kWrStart = nm::addr::wrestler_records;
        constexpr u32 kWrEnd   = kWrStart + 32u * 0x358u;
        if (f >= kWrStart && f < kWrEnd && m >= kWrStart && m < kWrEnd) {
            const auto fv = nm::view::WrestlerView(f);
            const auto mv = nm::view::WrestlerView(m);
            const s32 s_from = static_cast<s32>(static_cast<s16>(fv.slot()));
            const s32 s_to   = static_cast<s32>(static_cast<s16>(mv.slot()));
            const f32 yf = static_cast<f32>(fv.y()) + native::hiac_pose_lift(f);
            const f32 ym = static_cast<f32>(mv.y()) + native::hiac_pose_lift(m);
            if (!native::hiac_same_plane(s_from, s_to) || fabsf(yf - ym) > 110.0f) {
                return 0;
            }
        }
    }

    if (((nm::view::WrestlerView(m).flags_80() & 8) == 0) &&
        (((((nm::view::WrestlerView(m).flags_8a() >> 13) & 1) | ((use_body == 1) ? 1 : 0)) == 0))) {
        ext.y = 0.0f;
        ext.x = 33.0f;
        ext.z = 33.0f;
        ext.angle = nm::view::WrestlerView(m).facing();
        ext.center.x = nm::view::WrestlerView(m).body_x();
        ext.center.y = nm::view::WrestlerView(m).body_y();
        ext.center.z = nm::view::WrestlerView(m).body_z();
    } else {
        native::gwm_wrestler_body_extent_native(man, ext);
    }
    nm::Vec3f from_pt = native::math_read_vec3(static_cast<u32>(from + 0x120));
    f32 radius = native::math_ellipse_radius_toward_native(ext, from_pt);
    f32 meas[9];
    native::math_measure_between_points_native(from_pt, ext.center, meas);
    if (out_angle != nullptr) {
        *out_angle = LIFT_TRUNC_W_S(meas[7]);
    }
    return (meas[4] < (radius + distance)) ? 1 : 0;
}

s32 agm_within_reach(s32 from, P<void> man, f32 distance, P<s32> out, s32 use_body) {
    s32 angle = 0;
    s32 result = agm_within_reach_native(from, man, distance, (out.a != 0) ? &angle : nullptr, use_body);
    if (out.a != 0) {
        *out = angle;
    }
    return result;
}

// func_800EE3B0 (apply_vertical_velocity)
// Applies vertical speed and gravity to an airborne wrestler (flag 0x8000). On end
// level 7 the fall is limited by the smallest floor gap among his body points;
// otherwise he lands when y reaches 0.
void agm_apply_vertical_velocity(P<void> wrestler) {
    u32 wrs = wrestler.a;
    u16 flags_8a = nm::view::WrestlerView(wrs).flags_8a();
    if ((flags_8a & 0x8000) != 0) {
        if (nm::view::WrestlerView(wrs).end_level() == 7) {
            f32 floor_gap = 10000.0f;
            auto wv = nm::view::WrestlerView(wrs);
            for (s32 pt = 1; pt < 0x14; ++pt) {
                f32 v = wv.body_pt(static_cast<u32>((pt - 1) * 3 + 1));
                if (v < floor_gap) {
                    floor_gap = v;
                }
            }
            f32 mag = native::misc_abs_float(nm::view::WrestlerView(wrs).vertical_speed());
            f32 new_y = (floor_gap < mag)
                            ? (nm::view::WrestlerView(wrs).y() - floor_gap)
                            : (nm::view::WrestlerView(wrs).y() + nm::view::WrestlerView(wrs).vertical_speed());
            nm::view::WrestlerView(wrs).y() = new_y;
            nm::view::WrestlerView(wrs).vertical_speed() = nm::view::WrestlerView(wrs).vertical_speed() + nm::view::WrestlerView(wrs).gravity();
            return;
        }
        if ((flags_8a & 0x40) == 0) {
            f32 vs = nm::view::WrestlerView(wrs).vertical_speed();
            f32 grav = nm::view::WrestlerView(wrs).gravity();
            f32 new_y = nm::view::WrestlerView(wrs).y() + vs;
            nm::view::WrestlerView(wrs).y() = new_y;
            nm::view::WrestlerView(wrs).vertical_speed() = vs + grav;
            if (static_cast<f64>(new_y) <= 0.0) {
                nm::view::WrestlerView(wrs).y() = 0.0f;                nm::view::WrestlerView(wrs).flags_8a() = static_cast<u16>(nm::view::WrestlerView(wrs).flags_8a() & 0x7FFF);
            }
        }
    }
}

// func_800F0DB8 (big_font_text_picture)
// Returns a cached texture of `text` drawn in the big font, building it on first
// use. Bit 30 of `text` means the low bits are a number to format rather than a
// string pointer. Returns 0 if no entry, picture or memory is available.
s32 agm_big_font_text_picture(s32 text) {
    s32 entry = static_cast<s32>(native::glc_find_text_texture_entry(text, 0).a);
    if (entry == 0) {
        return 0;
    }
    u32 e = static_cast<u32>(entry);
    if (static_cast<u32>(nm::view::TextTextureView(e).string()) == 0) {
        s32 pic = native::tfs_menu_text_picture(0x1DA, 0);
        nm::big_font_picture() = pic;
        if (pic == 0) {
            return 0;
        }
        // Number or string source, then measure, allocate, clear and draw.
        const bool is_num = ((text & 0x40000000) != 0);
        u8 num_buf[64]{};
        nm::view::TextTextureView(e).string() = text;
        nm::view::TextTextureView(e).style() = 0;
        if (is_num) {
            native::glc_format_number_host(num_buf, text & 0x3FFFFF, 0);
            s32 width = 0;
            s32 max_w = 0;
            for (const u8* p = num_buf; *p != 0; ++p) {
                width += static_cast<s32>(native::mn_big_font_glyph_width(static_cast<s32>(*p)));
                if (width > max_w) {
                    max_w = width;
                }
            }
            nm::view::TextTextureView(e).height() = 0x19;
            s32 pitch = (max_w + 0x12) & ~0xF;
            s16 h = nm::view::TextTextureView(e).height();
            nm::view::TextTextureView(e).pitch() = static_cast<s16>(pitch);
            nm::view::TextTextureView(e).width() = static_cast<s16>(max_w + 1);
            nm::view::TextTextureView(e).byte_size() = (static_cast<s32>(static_cast<s16>(pitch)) * static_cast<s32>(h)) >> 1;
        } else {
            native::tfs_measure_big_font_text(entry);
        }
        s32 block = static_cast<s32>(native::mem_heap_alloc(nm::view::TextTextureView(e).byte_size()).a);
        nm::view::TextTextureView(e).picture() = P<void>(block);
        if (block == 0) {
            nm::view::TextTextureView(e).string() = 0;
            return 0;
        }
        native::mem_zero_bytes(block, nm::view::TextTextureView(e).byte_size());
        if (is_num) {
            s32 x = 0;
            for (const u8* p = num_buf; *p != 0; ++p) {
                x += static_cast<s32>(native::hfs_draw_big_font_glyph(
                    static_cast<s32>(*p), nm::view::TextTextureView(e).picture_i(), x, static_cast<s32>(nm::view::TextTextureView(e).pitch())));
            }
        } else {
            native::gta_draw_big_font_text(entry);
        }
        return native::qcs_keep_text_texture_in_cache(entry);
    }
    return native::qcs_keep_text_texture_in_cache(entry);
}

// func_8010DB64 (show_scene_cast)
// Sets up the cast of a story scene: every actor mode is reset, then each of the
// four scene men gets his wrestler ID and costume (plus animation-dependent costume
// bits if he is on screen, or the 0x8000 "off screen" bit if not).
void agm_show_scene_cast() {
    u16 on_screen = nm::scene_onscreen_mask();
    nm::actor_mode_3() = -0xC;
    nm::actor_mode_2() = -0xC;
    nm::actor_mode_1() = -0xC;
    nm::actor_modes() = -0xC;
    nm::actor_mode() = -0xC;
    for (s32 man = 0; man < native::kStorySceneMaxSlots; ++man) {
        s16 id = native::scene_men_superstar_get(man);
        if (id == 0) {
            native::scene_actor_mode_set(man, -1);
        } else {
            s32 actor_id = static_cast<s32>(id);
            s32 costume = native::scene_men_costume_get(man);
            native::scene_cast_costume_set(man, costume);
            if (((static_cast<s32>(on_screen) >> (man & 31)) & 1) != 0) {
                s32 anim_off = native::scene_actor_anim_get(man) * 4;
                u16 anim_flags = nm::view::SceneTextRecView(nm::addr::scene_animation_values + anim_off).w2();
                if ((anim_flags & 0x3F) != 0) {
                    native::scene_cast_costume_set(man, costume | ((anim_flags & 0x1F) * 8));
                }
                native::scene_cast_value_set(man, static_cast<s32>(*P<u16>(nm::addr::scene_animation_values + anim_off)));
            } else {
                actor_id |= 0x8000;
            }
            native::scene_actor_mode_set(man, actor_id);
        }
    }
}

// func_8011A714 (init_intro_layers)
// Initialises the four intro picture layers as bones with identity matrices, chains
// them together under the given parent and resets the intro scene and picture cache.
// Returns the address of the first layer.
s32 agm_init_intro_layers(s32 layer_word_0) {
    u32 layer = kAddrIntroLayers;
    u32 next_layer = nm::addr::intro_layer_1;
    for (s32 i = 0; i < 4; ++i, layer += 0xF0, next_layer += 0xF0) {
        nm::view::IntroLayerView(layer).shown() = 0;
        nm::view::IntroLayerView(layer).frame() = 0;
        nm::view::IntroLayerView(layer).loop_frame() = 0;
        nm::view::IntroLayerView(layer).scale() = 0x100;
        native::eng_init_bone(static_cast<s32>(layer), 0, 0, 0, 0);
        nm::view::IntroLayerView(layer).bone_vertices() = static_cast<s32>(nm::addr::intro_layer_vertices);
        nm::view::IntroLayerView(layer).bone_display_list() = P<void>(static_cast<s32>(nm::addr::intro_layer_display_list));        native::eng_give_bone_draw_object(static_cast<s32>(layer), 1);
        native::qcs_add_to_draw_list_once(static_cast<s32>(layer));
        nm::view::IntroLayerView(layer).bone_parent() = P<void>(layer_word_0);        nm::view::IntroLayerView(layer).bone_next() = (i < 3) ? static_cast<s32>(next_layer) : 0;
        native::math_gu_position_f(static_cast<s32>(layer + 0x1C), 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
        u32 draw_obj = static_cast<u32>(P<void>(nm::view::IntroLayerView(layer).bone_draw_object()).a);
        nm::view::DrawObjectView(draw_obj).depth_bias() = 8192.0f;
    }
    nm::intro_animated_scene() = 0;
    nm::intro_scene() = 0;
    native::qcs_reset_picture_cache();
    return static_cast<s32>(kAddrIntroLayers);
}

// func_8011C3D8 (fill_white_black_quad_from_spans)
// Fills four vertices for a textured quad from an x span and a y span, with texture
// coordinates from the four corner arguments; corners 0 and 3 are white, 1 and 2 black.
void agm_fill_white_black_quad_from_spans(P<void> vtx, P<void> xs, P<void> ys, s32 arg3, s32 arg4, s32 arg5, s32 arg6) {
    u32 v = vtx.a;
    u16 x0 = nm::view::SpanEndPairView(xs.a).lo();
    u16 x1 = nm::view::SpanEndPairView(xs.a).hi();
    u16 y0 = nm::view::SpanEndPairView(ys.a).lo();
    u16 y1 = nm::view::SpanEndPairView(ys.a).hi();
    s16 s0 = static_cast<s16>(arg3 << 5);
    s16 s1 = static_cast<s16>(arg5 << 5);
    s16 t0 = static_cast<s16>(arg4 << 5);
    s16 t1 = static_cast<s16>(arg6 << 5);

    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).x() = x0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).x() = x0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).x() = x1;
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).x() = x1;
    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).y() = y0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).y() = y0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).y() = y1;
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).y() = y1;
    nm::view::VertexView(v)[0].z() = 0;
    nm::view::VertexView(v)[1].z() = 0;
    nm::view::VertexView(v)[2].z() = 0;
    nm::view::VertexView(v)[3].z() = 0;
    nm::view::VertexView(v)[0].s() = s0;
    nm::view::VertexView(v)[2].s() = s0;
    nm::view::VertexView(v)[1].s() = s1;
    nm::view::VertexView(v)[3].s() = s1;
    nm::view::VertexView(v)[0].t() = t0;
    nm::view::VertexView(v)[1].t() = t0;
    nm::view::VertexView(v)[2].t() = t1;
    nm::view::VertexView(v)[3].t() = t1;

    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).r() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).g() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).b() = static_cast<s8>(0xFF);
    nm::view::VertexView(v)[0].a_() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).r() = 0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).g() = 0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).b() = 0;
    nm::view::VertexView(v)[1].a_() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).r() = 0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).g() = 0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).b() = 0;
    nm::view::VertexView(v)[2].a_() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).r() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).g() = static_cast<s8>(0xFF);
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).b() = static_cast<s8>(0xFF);
    nm::view::VertexView(v)[3].a_() = static_cast<s8>(0xFF);
}

// func_8012A4E4 (draw_label_and_value_texts)
// Draws a menu row's label picture and its value picture in their two spans, offset
// vertically by `arg2`. The value can wobble (style bit 0) and is narrowed to its
// text width; flag 0x100 selects the alternate style for the value.
void agm_draw_label_and_value_texts(P<s32> arg0, P<void> menu_row, s32 arg2,
                                    s32 label, s32 value, s32 flags, s32 arg6) {
    s32 style_flags = arg6;
    u32 r = menu_row.a;
    u32 pts = *P<u32>(static_cast<u32>(nm::view::MenuRowView(r).style_u()) + 4);
    u32 dl = static_cast<u32>(*arg0);

    s32 pic1 = native::tfs_menu_text_picture(label, style_flags & 0xFFFE);
    if (pic1 != 0) {
        s32 sx0 = static_cast<s32>(nm::view::RowStylePointView(pts)[0].x());
        s32 sy0 = static_cast<s32>(nm::view::RowStylePointView(pts)[0].y()) + arg2;
        s32 sx1 = static_cast<s32>(nm::view::RowStylePointView(pts).x2());
        s32 sy1 = static_cast<s32>(nm::view::RowStylePointView(pts).y2()) + arg2;
        (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic1)), sx0, sx1, sy0, sy1, 0, 0x50);
    }
    if ((flags & 0x100) != 0) {
        style_flags |= 0x8000;
    }
    s32 pic2 = native::tfs_menu_text_picture(value, style_flags & 0xFFFE);
    if (pic2 != 0) {
        s32 sx0 = static_cast<s32>(nm::view::RowStylePointView(pts)[2].x());
        s32 sy0 = static_cast<s32>(nm::view::RowStylePointView(pts)[2].y()) + arg2;
        s32 sx1 = static_cast<s32>(nm::view::RowStylePointView(pts)[2].x2());
        s32 sy1 = static_cast<s32>(nm::view::RowStylePointView(pts)[2].y2()) + arg2;
        if ((style_flags & 1) != 0) {
            native::core_add_table_wobble_native(static_cast<s32>(nm::view::MenuRowView(r).wobble_phase()), sx0, sx1, sy0, sy1);
        }
        s32 alpha = native::qcs_narrow_span_to_width_native(P<void>(static_cast<u32>(pic2)), sx0, sx1, flags & 0xFF);
        (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic2)), sx0, sx1, sy0, sy1, 0, alpha);
    }
    *arg0 = static_cast<s32>(dl);
}

// func_8012DD2C (disable_rows_needing_more_controllers)
// Sets flag 8 on each option row that needs more controllers than are connected
// (and clears it on the others), moves the cursor off a disabled row and, when
// `remember` is set, restores the remembered or default cursor position.
void agm_disable_rows_needing_more_controllers(s32 screen, s32 remember) {
    u32 scr = kAddrMenuScreens + static_cast<u32>(screen * 0x138);
    u32 row = static_cast<u32>(static_cast<P<void>>(nm::view::MenuScreenView(scr).rows()).a);
    s32 dir;
    if (screen == 6) {
        dir = 0x400;
    } else {
        dir = 0x100;
        row += 0x88;
    }
    s32 connected = nm::connected_controllers();
    for (s32 i = 0; i < 8; ++i, row += 0x88) {
        u16 label = nm::view::MenuRowView(row).label();
        if (label != 0xFFFF) {
            u16 fl = nm::view::MenuRowView(row).flags();
            u8 needed = *P<u8>(nm::addr::player_option_controllers_needed + static_cast<u32>((label & 0xFF) * 6));
            nm::view::MenuRowView(row).flags() = static_cast<u16>((connected < static_cast<s32>(needed)) ? (fl | 8) : (fl & 0xFFF7));
        }
    }
    s16 cur = nm::view::MenuScreenView(scr).cursor();
    u32 rows_base = static_cast<u32>(static_cast<P<void>>(nm::view::MenuScreenView(scr).rows()).a);
    if ((nm::view::MenuRowView(rows_base + static_cast<u32>(cur * 0x88)).flags() & 0xF) != 0) {
        nm::view::MenuScreenView(scr).cursor() = static_cast<s16>(static_cast<s32>(native::menus_move_cursor(static_cast<s32>(scr), dir)));
    }
    if (remember != 0) {
        s8 rem = nm::remembered_player();
        if ((rem >= 0) && !(rem < nm::view::MenuScreenView(scr).cursor())) {
            nm::view::MenuScreenView(scr).cursor() = static_cast<s16>(rem);
        } else {
            s8 def_p = *P<s8>(nm::ref<u32>(nm::addr::match_type_settings));
            if ((def_p >= 0) && !(def_p < nm::view::MenuScreenView(scr).cursor())) {
                nm::view::MenuScreenView(scr).cursor() = static_cast<s16>(def_p);
            }
        }
    }
}

// func_80008D6C (draw_icon_into_texture)
// Stamps a 20x14 4-bit icon (chosen by the digit value of `code`) into a 4-bit
// texture at (x, y), OR-ing its pixels in; style bit 1 draws it mirrored. Returns
// the icon width (20).
s32 agm_draw_icon_into_texture(s32 code, s32 image, s32 x, s32 y, s32 pitch, s32 style) {
    s32 digit = native::core_digit_value(code & 0xFF);
    u32 icon_row = static_cast<u32>(native::mn_entry_in_table_80063560(digit));
    for (s32 row = 0; row < 0xE; ++row, icon_row += 0xC) {
        s32 col = 0;
        s32 dst_x = x;
        do {
            u32 nibble;
            s32 byte_off = (col + (static_cast<u32>(col) >> 31)) >> 1;
            u8 src = *P<u8>(icon_row + static_cast<u32>(byte_off));
            if ((col & 1) != 0) {
                nibble = src & 0xF;
                if ((dst_x & 1) == 0) {
                    nibble *= 0x10;
                }
            } else {
                nibble = src & 0xF0;
                if ((dst_x & 1) != 0) {
                    nibble >>= 4;
                }
            }
            u32 dst = static_cast<u32>(image + ((pitch * (y + row)) / 2) + (dst_x >> 1));
            *P<u8>(dst) = static_cast<u8>(*P<u8>(dst) | nibble);
            if ((style & 2) != 0) {
                dst_x -= 1;
                col -= 1;
            } else {
                dst_x += 1;
                col += 1;
            }
        } while (col < 0x14);
    }
    return 0x14;
}

// func_8002F470 (voice_init)
// Initialises the voice-recognition unit on a controller port: checks its status,
// resets the channel, sends the five A/D converter set-up commands and a final
// write, returning an error code at the first step that fails.
// Host-status mirror of chs_voice_check_result.
static s32 agm_voice_check_result_native(P<void> handle, u8& status_out) {
    s32 status = static_cast<s32>(native::caa_voice_get_status_native(
        nm::view::OSPfsView(handle).status(),
        static_cast<s32>(P<void>(nm::view::OSPfsView(handle).queue()).a),
        status_out));
    if (status != 0) {
        return status;
    }
    if ((status_out & 1u) != 0u) {
        return 0xF;
    }
    u8 bytes[2]{};
    status = static_cast<s32>(native::gam_voice_cont_read2_host(
        nm::view::OSPfsView(handle).status(),
        static_cast<s32>(P<void>(nm::view::OSPfsView(handle).queue()).a),
        0,
        bytes));
    if (status != 0) {
        return status;
    }
    nm::view::OSPfsView(handle).id() = (s8)(bytes[0] & 7u);
    if ((bytes[0] & 0x40u) != 0u) {
        return 0xF;
    }
    return (s32)bytes[1] << 8;
}

s32 agm_voice_init(s32 queue, P<void> handle, s32 channel) {
    u8 status_byte = 0;
    nm::view::Vec3iView(handle).y() = channel;
    nm::view::Vec3iView(handle).x() = queue;
    nm::view::Vec3iView(handle).z() = 0;

    s32 ret = static_cast<s32>(native::caa_voice_get_status_native(queue, channel, status_byte));
    if (ret != 0) {
        return ret;
    }
    if (native::awa_cont_channel_reset(queue, channel) != 0) {
        return 4;
    }
    for (s32 i = 0; i < 5; ++i) {
        ret = static_cast<s32>(native::glc_voice_set_ad_converter(queue, channel, static_cast<s32>(*P<u8>(nm::addr::voice_ad_converter_commands + i))));
        if (ret != 0) {
            return ret;
        }
    }
    ret = static_cast<s32>(native::caa_voice_get_status_native(queue, channel, status_byte));
    if (ret != 0) {
        return ret;
    }
    if ((status_byte & 2u) != 0u) {
        return 0xF;
    }
    static constexpr u8 cmd_bytes[4] = {0x00u, 0x00u, 0x01u, 0x00u};
    ret = static_cast<s32>(native::gam_voice_cont_write4_host(queue, channel, 0, cmd_bytes));
    if (ret != 0) {
        return ret;
    }
    s32 res = agm_voice_check_result_native(handle, status_byte);
    return ((res & 0xFF00) != 0) ? 5 : res;
}

// func_800E129C (load_text_texture_rows)
// Emits the display-list commands that load `count` rows starting at row `first`
// of a text picture as the current texture (set image, set tile, load tile, set tile
// size). Only negative text codes are handled. Returns the picture, or 0.
s32 agm_load_text_texture_rows(P<P<void>> display_list, s32 text, s32 first, s32 count) {
    u32 gfx = *P<u32>(display_list.a);
    if (text < 0) {
        s32 pic = native::tfs_menu_text_picture(text, 0);
        if (pic != 0) {
            u32 p = static_cast<u32>(pic);
            s32 w_half = static_cast<s16>(static_cast<u16>(nm::view::TextTextureRecordView(p).width())) >> 1;
            s32 last_row_bits = (((first + count) - 1) * 4) & 0xFFF;
            s32 first_row_bits = (first * 4) & 0xFFF;
            s32 line_words = ((w_half + 7) >> 3) & 0x1FF;
            nm::view::GfxView(gfx)[0].w0() = static_cast<s32>(((w_half - 1) & 0xFFF) | 0xFD480000);
            nm::view::GfxView(gfx)[0].w1() = static_cast<s32>(P<void>(nm::view::TextTextureRecordView(p).texture()).a);
            nm::view::GfxView(gfx)[1].w0() = static_cast<s32>((line_words << 9) | 0xF5480000);
            nm::view::GfxView(gfx)[1].w1() = 0x07000000;
            nm::view::GfxView(gfx)[2].w0() = static_cast<s32>(0xE6000000);
            nm::view::GfxView(gfx)[2].w1() = 0;
            nm::view::GfxView(gfx)[3].w0() = static_cast<s32>(first_row_bits | 0xF4000000);
            nm::view::GfxView(gfx)[3].w1() = static_cast<s32>(((((nm::view::TextTextureRecordView(p).width() - 1) * 2) & 0xFFF) << 12) | last_row_bits | 0x07000000);
            nm::view::GfxView(gfx)[4].w0() = static_cast<s32>(0xE7000000);
            nm::view::GfxView(gfx)[4].w1() = 0;
            s32 w_half2 = static_cast<s16>(static_cast<u16>(nm::view::TextTextureRecordView(p).width())) >> 1;
            s32 line_words2 = ((w_half2 + 7) >> 3) & 0x1FF;
            nm::view::GfxView(gfx)[5].w0() = static_cast<s32>((line_words2 << 9) | 0xF5400000);
            nm::view::GfxView(gfx)[5].w1() = 0;
            nm::view::GfxView(gfx)[6].w0() = static_cast<s32>(first_row_bits | 0xF2000000);
            nm::view::GfxView(gfx)[6].w1() = static_cast<s32>(((((nm::view::TextTextureRecordView(p).width() - 1) * 4) & 0xFFF) << 12) | last_row_bits);
            *display_list = P<void>(gfx + 0x38);
            return pic;
        }
    }
    return 0;
}

// func_800E2188 (keep_turn_toward_point)
// Aims a two-angle turn (pitch in x, yaw in y, degrees) at a point: each angle is
// allowed to lag at most 3 degrees behind the exact direction from `from` to
// `point`. The third angle is zeroed.
void agm_keep_turn_toward_point(P<void> turn, P<void> point, P<void> from) {
    u32 t = turn.a;
    u32 pt = point.a;
    u32 fr = from.a;
    f32 dx = nm::view::Vec3fView(pt).x() - nm::view::Vec3fView(fr).x();
    f32 dz = nm::view::Vec3fView(pt).z() - nm::view::Vec3fView(fr).z();
    f32 dy = nm::view::Vec3fView(pt).y() - nm::view::Vec3fView(fr).y();
    f32 horiz = native::math_sqrtf(static_cast<f32>(dx * dx + dz * dz));
    s32 pitch_ang = native::glc_integer_atan2(LIFT_TRUNC_W_S(dy), LIFT_TRUNC_W_S(horiz));
    f32 target_x = static_cast<f32>(static_cast<f64>(pitch_ang) * nm::f64_minus_0p087890625());
    s32 yaw_ang = native::glc_integer_atan2(LIFT_TRUNC_W_S(dx), LIFT_TRUNC_W_S(dz));
    f32 target_y = static_cast<f32>(static_cast<f64>(yaw_ang) * nm::f64_0p087890625_2());
    f32 diff_x = nm::view::Vec3fView(t).x() - target_x;
    f32 diff_y = nm::view::Vec3fView(t).y() - target_y;
    if (diff_x < -180.0f) diff_x += 360.0f;
    if (diff_x > 180.0f) diff_x -= 360.0f;
    if (diff_y < -180.0f) diff_y += 360.0f;
    if (diff_y > 180.0f) diff_y -= 360.0f;
    if (diff_x < -3.0f) nm::view::Vec3fView(t).x() = target_x - 3.0f;
    if (diff_x > 3.0f) nm::view::Vec3fView(t).x() = target_x + 3.0f;
    if (diff_y < -3.0f) nm::view::Vec3fView(t).y() = target_y - 3.0f;
    if (diff_y > 3.0f) nm::view::Vec3fView(t).y() = target_y + 3.0f;
    nm::view::Vec3fView(t).z() = 0.0f;}

// func_800E9480 (wrestler_state_92_caught_while_running)
// Wrestler state 92 (caught while running): phase 0 starts the reaction animation
// from the catcher's move and a slide into position; every frame then steps the
// slide, checks for object breaks and waits for the animation to end. Kept out of
// walls with partners throughout.
void agm_wrestler_state_92_caught_while_running(P<void> step) {
    u32 st = step.a;
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::chs_step_timed_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0);
            native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)));
            native::maf_on_animation_ending(static_cast<s32>(st), 0x1A00);
        }
    } else {
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 1);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), file, 2);
        native::glc2_start_placement_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0);
        u32 his4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(his4).phase() + 1;
        nm::view::WrestlerView(his4).phase() = next_phase;
        native::chs_step_timed_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0);
        native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)));
        native::maf_on_animation_ending(static_cast<s32>(st), 0x1A00);
    }
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0, 0);
}

// func_8010C71C (scroll_menu_window)
// On main menu pages 2..4, when the cursor has just moved: claims a free slot among
// the seven screen-39 rows and turns it into a decoration row at the moved-from
// row's position, tagged with the screen, the move direction and four random values.
void agm_scroll_menu_window(P<void> menu, s32 row) {
    s16 scr = nm::menu_screen();
    if ((scr < 5) && (scr >= 2)) {
        u32 s39_rows = static_cast<u32>(nm::screen_39_rows());
        u32 row_rec = nm::view::ScreenRecordView(menu.a).rows() + static_cast<u32>(row * 0x88);
        if (nm::ref<u16>(nm::addr::menu_cursor_direction) != 0) {
            for (s32 i = 0; i < 7; ++i) {
                u32 slot = nm::addr::screen_39_slots + static_cast<u32>(i * 8);
                if (*P<s8>(slot) == 0) {
                    u32 dst_row = s39_rows + static_cast<u32>(i * 0x88);
                    nm::view::MenuRowView(dst_row).label() = static_cast<s16>(i - 0x7900);
                    nm::view::MenuRowView(dst_row).x() = nm::view::MenuRowView(row_rec).x();
                    nm::view::MenuRowView(dst_row).style() = P<void>(static_cast<s32>(nm::addr::menu_row_style_5));                    nm::view::MenuRowView(dst_row).y() = nm::view::MenuRowView(row_rec).y();
                    *P<s8>(slot) = 1;
                    u32 dir_rec = nm::addr::screen_39_slot_direction + static_cast<u32>(i * 8);
                    *P<s8>(dir_rec - 5) = static_cast<s8>(static_cast<u16>(nm::menu_screen()));
                    *P<u16>(dir_rec) = nm::ref<u16>(nm::addr::menu_cursor_direction);
                    for (s32 j = 0; j < 4; ++j) {
                        *P<s8>(slot + static_cast<u32>(j) + 2) =
                            static_cast<s8>((native::math_next_random() % 15) + 0xA);
                    }
                    break;
                }
            }
        }
    }
}

// func_801104E8 (update_intro_actors)
// Per-frame update of the four intro/scene actors: steps each model load (looping
// until done when everything must load at once), updates the intro men, and
// restarts an actor's animation stream when its animation file or start frame changed.
void agm_update_intro_actors(void) {
    u32 rec = nm::ref<u32>(nm::addr::scene_actors);
    for (s32 actor = 0; actor < 4; ++actor, rec += 0x318) {
        if (nm::actors_load_at_once() != 0) {
            do {
                nm::actor_load_lock() = 0;
                native::lkd_step_actor_model_load(actor);
            } while (nm::view::SceneActorView(rec).load_countdown() != 0);
        } else {
            native::lkd_step_actor_model_load(actor);
        }
    }
    native::maf_update_intro_men();
    u32 rec_b = nm::ref<u32>(nm::addr::scene_actors);
    for (s32 actor_b = 0; actor_b < 4; ++actor_b, rec_b += 0x318) {
        if ((nm::view::SceneActorView(rec_b).loaded_superstar() >= 0) && (nm::view::SceneActorView(rec_b).load_countdown() == 0)) {
            s32 file = static_cast<s32>(native::ssd_actor_animation_file(static_cast<s32>(rec_b), static_cast<s32>(nm::view::SceneActorView(rec_b).animation())));
            s16 cur_frame = nm::view::SceneActorView(rec_b).frame();
            if (((file != nm::view::SceneActorView(rec_b).anim_file()) && (cur_frame != 0)) ||
                (nm::view::SceneActorView(rec_b).start_frame() != cur_frame)) {
                nm::view::SceneActorView(rec_b).anim_file() = static_cast<s16>(file);
                s32 new_len = native::movex_anim_frames(static_cast<s16>(file));
                s16 anim_file = nm::view::SceneActorView(rec_b).anim_file();
                s16 start_f = nm::view::SceneActorView(rec_b).frame();
                nm::view::SceneActorView(rec_b).length() = static_cast<s16>(new_len);
                nm::view::SceneActorView(rec_b).start_frame() = start_f;
                native::chs_start_animation_stream(static_cast<s16>(actor_b), static_cast<s32>(anim_file), static_cast<s32>(start_f));
            }
        }
    }
}

// func_80112454 (draw_title_reveal)
// Draws the title reveal text for an intro layer: builds the text for the layer's
// loop frame, sets up the draw state and shared palette, and draws the text picture
// scaled by the layer's scale, right-aligned to the 480-wide screen.
void agm_draw_title_reveal(P<P<void>> dl, P<void> layer) {
    s16 loop_frame = nm::view::IntroLayerView(layer).loop_frame();
    u32 gfx = *P<u32>(dl.a);
    s32 text = native::ssd_build_title_reveal_text(static_cast<s32>(loop_frame));
    s32 pic = native::tfs_menu_text_picture(text, 0x8104);
    if (pic != 0) {
        u32 g = gfx;
        nm::view::GfxView(g)[0].w0() = static_cast<s32>(0xDE000000);
        nm::view::GfxView(g)[0].w1() = 0xF3780;
        nm::view::GfxView(g)[1].w0() = static_cast<s32>(0xDE000000);
        nm::view::GfxView(g)[1].w1() = 0xF3748;
        nm::view::GfxView(g)[2].w0() = static_cast<s32>(0xFA000000);
        nm::view::GfxView(g)[2].w1() = 0xFF;
        nm::view::GfxView(g)[3].w0() = static_cast<s32>(0xFB000000);
        nm::view::GfxView(g)[3].w1() = 0;
        gfx = g + 0x20u;
        native::awa_load_shared_palette_dl(gfx);
        u32 p = static_cast<u32>(pic);
        s32 scale = nm::view::IntroLayerView(layer).scale();
        s32 sw = ((nm::view::TextTextureView(p).width() * 0x1E0) / 320) * scale;
        if (sw < 0) sw += 0xFF;
        s32 sh = nm::view::TextTextureView(p).height() * scale;
        if (sh < 0) sh += 0xFF;
        s32 dst_w = sw >> 8;
        s32 dst_h = sh >> 8;
        u32 dx = static_cast<u32>(0x1E0 - dst_w);
        native::rom_draw_image_in_tiles_scaled_dl(gfx, static_cast<s32>(P<void>(nm::view::TextTextureView(p).picture()).a), 0, static_cast<s32>(dx + (dx >> 31)) >> 1, (0xF0 - dst_h) / 2, static_cast<s32>(nm::view::TextTextureView(p).width()), static_cast<s32>(nm::view::TextTextureView(p).height()), dst_w, dst_h, static_cast<s32>(nm::view::TextTextureView(p).pitch()));
    }
    *dl = P<void>(gfx);
}

// func_80112960 (draw_turned_screen_quad)
// Emits a textured quad rotated by `angle` about (x, y): the four corner positions
// and texture coordinates are written with modify-vertex commands, followed by the
// two-triangle command.
void agm_draw_turned_screen_quad_dl(u32& dl, s32 x, s32 y, s32 angle,
                                    s32 width, s32 height, s32 tex_w, s32 tex_h) {
    s32 xs[4], ys[4];
    u32 gfx = dl;
    native::agm_turned_quad_corners_native(x, y, angle, xs, ys, width / 2, height / 2);
    s32 tex_w_sh = tex_w << 21;
    u32 tex_h_sh = static_cast<u32>(tex_h << 21) >> 16;

    nm::view::GfxView(gfx)[0].w0() = 0x02180000;
    nm::view::GfxView(gfx)[0].w1() = static_cast<s32>(((static_cast<u32>(ys[0]) << 18) >> 16) | (static_cast<u32>(xs[0]) << 18));
    nm::view::GfxView(gfx)[1].w0() = 0x02180002;
    nm::view::GfxView(gfx)[1].w1() = static_cast<s32>(((static_cast<u32>(ys[1]) << 18) >> 16) | (static_cast<u32>(xs[1]) << 18));
    nm::view::GfxView(gfx)[2].w0() = 0x02180004;
    nm::view::GfxView(gfx)[2].w1() = static_cast<s32>(((static_cast<u32>(ys[2]) << 18) >> 16) | (static_cast<u32>(xs[2]) << 18));
    nm::view::GfxView(gfx)[3].w0() = 0x02180006;
    nm::view::GfxView(gfx)[3].w1() = static_cast<s32>(((static_cast<u32>(ys[3]) << 18) >> 16) | (static_cast<u32>(xs[3]) << 18));
    nm::view::GfxView(gfx)[4].w0() = 0x02140000;
    nm::view::GfxView(gfx)[4].w1() = 0;
    nm::view::GfxView(gfx)[5].w0() = 0x02140002;
    nm::view::GfxView(gfx)[5].w1() = tex_w_sh;
    nm::view::GfxView(gfx)[6].w0() = 0x02140004;
    nm::view::GfxView(gfx)[6].w1() = static_cast<s32>(tex_h_sh);
    nm::view::GfxView(gfx)[7].w0() = 0x02140006;
    nm::view::GfxView(gfx)[7].w1() = static_cast<s32>(tex_h_sh | static_cast<u32>(tex_w_sh));
    nm::view::GfxView(gfx)[8].w0() = 0x07000206;
    nm::view::GfxView(gfx)[8].w1() = 0x604;
    dl = gfx + 0x48u;
}

void agm_draw_turned_screen_quad(P<P<void>> list, s32 x, s32 y, s32 angle,
                                 s32 width, s32 height, s32 tex_w, s32 tex_h) {
    u32 gfx = *P<u32>(list.a);
    agm_draw_turned_screen_quad_dl(gfx, x, y, angle, width, height, tex_w, tex_h);
    *list = P<void>(gfx);
}

// func_801166B0 (part_edit_page_leave)
// Leaving the part edit page: sends the "close" command to the current part's
// widget and to the page's other widgets, and clears the page kind.
void agm_part_edit_page_leave(void) {
    s32 part = nm::part_edit_part();
    nm::page_kind() = -1;
    native::gwm_menu_widget_command(1, part, 0, 0x80, 0, 1);
    for (s32 i = 0; i < 5; ++i) {
        native::gwm_menu_widget_command(1, i + 0x12, 0, 0x80, 0, 1);
    }
    native::gwm_menu_widget_command(1, 0x17, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x18, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x1E, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x1F, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x20, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x21, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x22, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x23, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 0x24, 0, 0x80, 0, 0);
}

// func_80132F9C (close_pak_page)
// Closes the controller pak page: slides the page frame away, then either closes the
// edit-kind-7 widget set or restores the preview wrestler and looks; hides the
// preview actors and moves on to pak step 4.
void agm_close_pak_page(P<void> editor) {
    u32 ed = editor.a;
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
    if (nm::view::EditorStateView(ed).edit_kind() == 7) {
        native::gwm_menu_widget_command(1, 0, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(1, 1, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(1, 2, 0xF, 5, 0, 0);
        for (s32 i = 0; i < 0x24; ++i) {
            native::gwm_menu_widget_command(1, i + 3, 0xF, 5, 0, 0);
        }
        native::gwm_menu_widget_command(1, 0x27, 0xF, 5, 0, 3);
        native::gwm_menu_widget_command(1, 0x2C, 0xF, 5, 0, 3);
        native::gwm_menu_widget_command(1, 0x2F, 0x12, 5, 0, 0);
        native::gwm_menu_widget_command(1, 0x31, 0x12, 5, 0, 0);
        native::gwm_menu_widget_command(1, 0x30, 0x12, 5, 0, 0);
        native::gwm_menu_widget_command(1, 0x32, 0x12, 5, 0, 0);
        native::gwm_menu_widget_command(1, 0x36, 0x12, 5, 0, 0);
    } else {
        native::gea_show_gb_superstar(static_cast<s32>(ed), 0, 0xFF, 0);
        s32 actors = static_cast<s32>(nm::view::EditorStateView(ed).actors());
        native::hfs_fill_preset_looks(actors + 0x5C7, 3);
        nm::gb_page_save_pointer() = 0;
        native::mn_set_widget_close_frames(1);
    }
    nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
    nm::view::EditorStateView(ed).actor_flags_4c8() = 0x80;
    nm::pak_page_step() = 4;
}

// func_8013DAB4 (screen_14_run)
// List input for menu screen 14: up/down move by one, C-up/C-down by six. The
// cursor stays within the six visible rows and the list top scrolls instead,
// refilling the rows and playing the tick sound on any change. Always returns -1.
s32 agm_screen_14_run(void) {
    u32 top = nm::screen_14_top();
    s32 cur = nm::screen_14_cursor();
    u16 pad = nm::pad_repeat();
    u32 rows = static_cast<u32>(nm::screen_14_rows());

    if ((pad & 0x800) != 0) {
        cur -= 1;
    } else if ((pad & 8) != 0) {
        cur -= 6;
    } else if ((pad & 0x400) != 0) {
        cur += 1;
    } else if ((pad & 4) != 0) {
        cur += 6;
    }
    if (cur < 0) {
        s32 next_top = static_cast<s32>(top) + cur;
        cur = 0;
        top = static_cast<u32>(next_top & (~next_top >> 31));
    } else if (cur >= 6) {
        top = static_cast<u32>(static_cast<s32>(top) - 5 + cur);
        s32 max_top = nm::screen_14_list_count() - 6;
        cur = 5;
        if (max_top < static_cast<s32>(top)) {
            top = static_cast<u32>(max_top);
        }
    }
    if (cur != nm::view::MenuScreenView(nm::addr::screen_14_record).cursor()) {
        nm::view::MenuScreenView(nm::addr::screen_14_record).cursor() = static_cast<s16>(cur);
        nm::menu_sound() = 0x404;
    }
    if (top != nm::view::MenuScreenView(nm::addr::screen_14_record).moving()) {
        nm::view::MenuScreenView(nm::addr::screen_14_record).moving() = static_cast<u16>(top);
        native::ama_fill_screen_14_rows(static_cast<s32>(top & 0xFFFF));
        u16 mv = nm::view::MenuScreenView(nm::addr::screen_14_record).moving();
        nm::menu_sound() = 0x404;
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).label() = static_cast<s16>(mv + 0xC00);
    }
    return -1;
}

// func_8000FE4C (set_bone_screen_fill)
// Makes a bone draw a full-screen colour fill: allocates its own display list on
// first use (drawn far behind everything), then writes the fill colour and 60
// fill-rectangle strips of 16 units each.
void agm_set_bone_screen_fill(P<void> bone, s32 red, s32 green, s32 blue, u8 alpha) {
    u32 b = bone.a;
    if (nm::view::BoneView(b).display_list() == 0) {
        nm::view::BoneView(b).display_list() = static_cast<s32>(native::mem_heap_alloc(0x300).a);
        native::eng_give_bone_draw_object(static_cast<s32>(b), 0);
        native::qcs_add_to_draw_list_once(static_cast<s32>(b));
        nm::view::DrawObjectView(nm::view::BoneView(b).draw_object()).depth_bias() = -60000.0f;
        nm::view::BoneView(b).own_display_list() = 1;
    }
    u32 dl = static_cast<u32>(nm::view::BoneView(b).display_list());
    nm::view::GfxView(dl)[0].w0() = static_cast<s32>(0xE7000000);
    nm::view::GfxView(dl)[0].w1() = 0;
    nm::view::GfxView(dl)[1].w0() = static_cast<s32>(0xFA000000);
    nm::view::GfxView(dl)[1].w1() = static_cast<s32>(((red & 0xFF) << 24) | ((green & 0xFF) << 16) | ((blue & 0xFF) << 8) | alpha);
    nm::view::GfxView(dl)[2].w0() = static_cast<s32>(0xE200001C);
    nm::view::GfxView(dl)[2].w1() = 0x504240;
    nm::view::GfxView(dl)[3].w0() = static_cast<s32>(0xFCFFFFFF);
    nm::view::GfxView(dl)[3].w1() = static_cast<s32>(0xFFFDF6FB);
    nm::view::GfxView(dl)[4].w0() = static_cast<s32>(0xE3000A01);
    nm::view::GfxView(dl)[4].w1() = 0;
    u32 gfx = dl + 0x28;
    for (u32 i = 0; i < 0x3CU; ++i, gfx += 8) {
        u32 y0 = i * 0x10;
        u32 y1 = (i + 1) * 0x10;
        nm::view::GfxView(gfx)[0].w0() = static_cast<s32>((y1 & 0xFF0) | 0xF677C000);
        nm::view::GfxView(gfx)[0].w1() = static_cast<s32>(y0 & 0xFF0);
    }
    nm::view::GfxView(gfx)[0].w0() = static_cast<s32>(0xE7000000);
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::view::GfxView(gfx)[1].w0() = static_cast<s32>(0xDF000000);
    nm::view::GfxView(gfx)[1].w1() = 0;
}

// func_80031C30 (al_aux_bus_pull)
// Audio aux bus: emits two clear-buffer commands for `count` samples, then asks each
// attached source in turn to add its commands. Returns the advanced command pointer.
s32 agm_al_aux_bus_pull_host(P<void> bus, s16& outp, s32 count, s32 offset, s32 commands) {
    u32 b = bus.a;
    u32 sources = nm::view::NAuxBusView(b).sources_u();
    u32 cmd_p = static_cast<u32>(commands);
    s32 bytes = count * 2;
    nm::view::GfxView(cmd_p)[0].w0() = 0x020006C0;
    nm::view::GfxView(cmd_p)[0].w1() = bytes;
    nm::view::GfxView(cmd_p)[1].w0() = 0x02000800;
    nm::view::GfxView(cmd_p)[1].w1() = bytes;
    s32 command = commands + 0x10;
    s32 n_sources = nm::view::NAuxBusView(b).source_count();
    if (n_sources > 0) {
        u32 src_at = sources;
        s32 i = 0;
        do {
            u32 src = *P<u32>(src_at);
            src_at += 4;
            u32 fn_addr = static_cast<u32>(nm::view::ALFilterView(src).handler());
            command = native::dispatch_al_filter_pull_host(fn_addr, P<void>(src), outp, count, offset, command);
            i += 1;
            n_sources = nm::view::NAuxBusView(b).source_count();
        } while (i < n_sources);
    }
    return command;
}

s32 agm_al_aux_bus_pull(P<void> bus, s32 out, s32 count, s32 offset, s32 commands) {
    s16 outp = (out != 0) ? *P<s16>(static_cast<u32>(out)) : 0;
    s32 res = agm_al_aux_bus_pull_host(bus, outp, count, offset, commands);
    if (out != 0) {
        *P<s16>(static_cast<u32>(out)) = outp;
    }
    return res;
}

// func_800EFB5C (draw_text_lines_typed)
// Draws several lines of text with a typewriter effect: only the first `shown`
// characters across all lines are drawn (the line being typed is measured and
// drawn partially). Lines are 16 apart and optionally centred on the 480-wide
// screen. Returns the total character count of all lines.
s32 agm_draw_text_lines_typed(P<s32> list, P<P<void>> lines, s32 x, s32 y,
                              s32 count, s32 shown, s32 centre) {
    u32 gfx = static_cast<u32>(*list);
    s32 cur_x = x;
    s32 cur_y = y;
    s32 chars = 0;
    if (count > 0) {
        u32 line_ptr = lines.a;
        u32 end_ptr = lines.a + static_cast<u32>(count * 4);
        do {
            u32 ln = *P<u32>(line_ptr);
            if (shown >= chars) {
                if (centre != 0) {
                    cur_x = (0x1E0 - nm::view::TextRequestView(ln).width()) / 2;
                }
                s32 w;
                if ((chars + static_cast<s32>(nm::view::TextRequestView(ln).length())) < shown) {
                    w = nm::view::TextRequestView(ln).width();
                } else {
                    w = native::misc_measure_text(nm::view::TextRequestView(ln).text(), static_cast<s32>(nm::view::TextRequestView(ln).flags()), static_cast<s32>((shown - chars) + 1)) & 0xFFFF;
                    ln = *P<u32>(line_ptr);
                }
                s32 h = nm::view::TextRequestView(ln).height();
                native::htm_draw_image_in_tiles_dl(gfx, nm::view::TextRequestView(ln).style(), 0, cur_x, cur_y, static_cast<s32>(nm::view::TextRequestView(ln).width()), h, w, h);
            }
            chars += static_cast<s32>(*P<u16>(*P<u32>(line_ptr) + 0x14));
            line_ptr += 4;
            cur_y += 0x10;
        } while (static_cast<s32>(line_ptr) < static_cast<s32>(end_ptr));
    }
    *list = static_cast<s32>(gfx);
    return chars;
}

// func_80105854 (ai_plan_56_back_off_from_man_up_top)
// AI plan 56 (back off from a man on the top rope): step 0 points the stick away
// from the target; step 1 keeps holding it while the target is still up top
// (situation 0x19) and close to his corner, then drops the plan.
void agm_ai_plan_56_back_off_from_man_up_top(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 step = nm::view::AiRecordView(ai).plan_step();
    if (step != 0) {
        if (step != 1) {
            return;
        }
        s32 own_sit = nm::view::AiRecordView(ai).own_situation();
        if (own_sit == step) {
            u32 target = nm::ref<u32>(nm::addr::ai_target_now);
            s16 corner = nm::view::WrestlerView(target).corner();
            f32 dist = nm::view::AiRecordView(ai).corner_distance_at(corner);
            if (!(nm::f64_380_2() < static_cast<f64>(dist)) && (nm::view::AiRecordView(ai).target_situation() == 0x19)) {
                u16 btns = nm::view::AiRecordView(ai).built_buttons();
                nm::view::AiRecordView(ai).buttons_held() = btns;
                return;
            }
        }
        native::ai_set_plan(0);
        return;
    }
    s32 dir = native::sh_direction_to(static_cast<s32>(nm::addr::ai_target_x), static_cast<s32>(nm::addr::ai_own_x));
    u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
    u16 stick = *P<u16>(nm::addr::direction_stick_bits + static_cast<u32>(dir * 2));
    nm::view::AiRecordView(ai2).built_buttons() = stick;
    nm::view::AiRecordView(ai2).buttons_held() = stick;
    s32 next_step = nm::view::AiRecordView(ai2).plan_step() + 1;
    nm::view::AiRecordView(ai2).plan_step() = next_step;
}

// func_801127B0 (turned_quad_corners)
// Computes the four corner positions of a rectangle of the given half-size rotated
// by `angle` about (x, y). X offsets are stretched by 1.5 for the screen's aspect.
void agm_turned_quad_corners_native(s32 x, s32 y, s32 angle, s32 xs[4], s32 ys[4],
                                    s32 half_w, s32 half_h) {
    f32 rad = static_cast<f32>(static_cast<f64>(angle) * nm::f64_0p0017453277777777778_2());
    f32 s = native::math_sinf(rad);
    f32 c = native::math_cosf(rad);
    f32 nw = static_cast<f32>(-half_w);
    f32 nh = static_cast<f32>(-half_h);
    f32 pw = static_cast<f32>(half_w);
    f32 ph = static_cast<f32>(half_h);
    f32 fx = static_cast<f32>(x);
    f32 fy = static_cast<f32>(y);

    f32 nwc = nw * c;
    f32 pwc = pw * c;
    f32 nhs = nh * s;
    f32 phs = ph * s;
    f32 nhc = nh * c;
    f32 phc = ph * c;
    f32 nws = nw * s;
    f32 pws = pw * s;

    xs[0] = LIFT_TRUNC_W_S(fx + ((nwc + nhs) * 1.5f));
    xs[1] = LIFT_TRUNC_W_S(fx + ((pwc + nhs) * 1.5f));
    xs[2] = LIFT_TRUNC_W_S(fx + ((nwc + phs) * 1.5f));
    xs[3] = LIFT_TRUNC_W_S(fx + ((pwc + phs) * 1.5f));
    ys[0] = LIFT_TRUNC_W_S(fy + (nhc - nws));
    ys[1] = LIFT_TRUNC_W_S(fy + (nhc - pws));
    ys[2] = LIFT_TRUNC_W_S(fy + (phc - nws));
    ys[3] = LIFT_TRUNC_W_S(fy + (phc - pws));
}

void agm_turned_quad_corners(s32 x, s32 y, s32 angle, P<void> xs, P<void> ys,
                             s32 half_w, s32 half_h) {
    s32 cx[4], cy[4];
    agm_turned_quad_corners_native(x, y, angle, cx, cy, half_w, half_h);
    nm::view::Quad4iView(xs).w0() = cx[0];
    nm::view::Quad4iView(xs).w1() = cx[1];
    nm::view::Quad4iView(xs).w2() = cx[2];
    nm::view::Quad4iView(xs).w3() = cx[3];
    nm::view::Quad4iView(ys).w0() = cy[0];
    nm::view::Quad4iView(ys).w1() = cy[1];
    nm::view::Quad4iView(ys).w2() = cy[2];
    nm::view::Quad4iView(ys).w3() = cy[3];
}

// func_80142BA0 (scroll_list_row_input)
// Up/down (by one) and C-up/C-down (by a page of `count`) input for a scrolling
// list row: keeps the highlighted choice inside the visible window and scrolls the
// list top within its limits. Returns -1 if the selected item changed, else 0.
s32 agm_scroll_list_row_input(P<void> row, s32 count) {
    u32 r = row.a;
    s32 orig_choice = nm::view::MenuRowView(r).choice();
    s32 orig_top = nm::view::MenuRowView(r).list_top();
    s32 list_count = nm::view::MenuRowView(r).list_count();
    s32 max_vis = (count >= list_count) ? (list_count - 1) : (count - 1);
    u16 pad = nm::pad_repeat();
    s32 top = orig_top;
    s32 choice = orig_choice;

    if ((pad & 0x800) != 0) {
        choice -= 1;
    } else if ((pad & 0x400) != 0) {
        choice += 1;
        s32 last = nm::view::MenuRowView(r).list_count() - 1;
        if (choice >= last) {
            choice = last;
        }
    } else if ((pad & 8) != 0) {
        choice -= count;
    } else if ((pad & 4) != 0) {
        choice += count;
    }
    if (choice < 0) {
        top += choice;
        choice = 0;
    } else if (max_vis < choice) {
        top += choice - max_vis;
        choice = max_vis;
    }
    if (top < 0) {
        top = 0;
    } else {
        s32 max_top = nm::view::MenuRowView(r).list_count() - count;
        if (top >= max_top) {
            top = max_top & (~max_top >> 31);
        }
    }
    if (nm::view::MenuRowView(r).list_top() != top) {
        nm::view::MenuRowView(r).list_top() = static_cast<s16>(top);
    }
    if (nm::view::MenuRowView(r).choice() != choice) {
        nm::view::MenuRowView(r).choice() = static_cast<s8>(choice);
    }
    return -((orig_choice + orig_top) != (static_cast<s32>(nm::view::MenuRowView(r).choice()) + static_cast<s32>(nm::view::MenuRowView(r).list_top())));
}

// func_80144E40 (even_small_font_digits)
// Gives every digit glyph of the small font the same left and right margins (the
// smallest found among the digits), so numbers line up in columns.
void agm_even_small_font_digits() {
    s32 min_l = 0x10;
    s32 min_r = 0x10;
    u32 margin = nm::addr::small_font_glyph_margins;
    u32 row = nm::addr::small_font_layout;
    for (s32 i = 0; i < 7; ++i, row += 0x11) {
        for (s32 c = 0; c < 0x10; ++c, margin += 8) {
            if (static_cast<u32>(*P<u8>(row + static_cast<u32>(c)) - 0x30U) < 0xAU) {
                s32 l = nm::view::Span2iView(margin).start();
                if (l < min_l) min_l = l;
                s32 r = nm::view::Span2iView(margin).end();
                if (r < min_r) min_r = r;
            }
        }
    }
    margin = nm::addr::small_font_glyph_margins;
    row = nm::addr::small_font_layout;
    for (s32 j = 0; j < 7; ++j, row += 0x11) {
        for (s32 c = 0; c < 0x10; ++c, margin += 8) {
            if (static_cast<u32>(*P<u8>(row + static_cast<u32>(c)) - 0x30U) < 0xAU) {
                nm::view::Span2iView(margin).start() = min_l;
                nm::view::Span2iView(margin).end() = min_r;
            }
        }
    }
}

// func_80145504 (sort_entrants_by_points)
// Builds a ranking of `n` entrants: fills `points` from the standings table and
// `order` with 0..n-1, then sorts both together so the highest points come first.
void agm_sort_entrants_by_points_native(s32* order, s32* points, s32 n) {
    for (s32 i = 0; i < n; ++i) {
        points[i] = static_cast<s32>(*P<u8>(nm::addr::entrant_standings + static_cast<u32>(i)));
        order[i] = i;
    }
    for (s32 j = 0; j < n - 1; ++j) {
        for (s32 k = j; k < n; ++k) {
            if (points[j] < points[k]) {
                std::swap(points[j], points[k]);
                std::swap(order[j], order[k]);
            }
        }
    }
}

void agm_sort_entrants_by_points(P<s32> order, P<s32> points, s32 n) {
    if (n <= 0) {
        return;
    }
    std::vector<s32> ord(static_cast<size_t>(n));
    std::vector<s32> pts(static_cast<size_t>(n));
    agm_sort_entrants_by_points_native(ord.data(), pts.data(), n);
    for (s32 i = 0; i < n; ++i) {
        *P<s32>(points.a + static_cast<u32>(i * 4)) = pts[static_cast<size_t>(i)];
        *P<s32>(order.a + static_cast<u32>(i * 4)) = ord[static_cast<size_t>(i)];
    }
}

// Helper for func_80008594 (character_pixel_width) taking the character byte directly.
s32 agm_character_pixel_width_char(u8 ch, s32 style) {
    if ((style & 0x8000) != 0) {
        if ((style & 4) != 0) {
            return 0x18;
        }
        s32 glyph = native::awa_font_glyph_char(ch, style);
        if (glyph == 0) {
            return 6;
        }
        s32 left = *P<u8>(static_cast<u32>(glyph) + 0);
        s32 right = *P<u8>(static_cast<u32>(glyph) + 1);
        return (right < left) ? 6 : ((right - left) + 1);
    }
    if ((style & 0x4000) != 0) {
        return 8;
    }
    if ((style & 4) != 0) {
        return 0xE;
    }
    s32 glyph = native::awa_font_glyph_char(ch, style);
    if (glyph == 0) {
        return 4;
    }
    u8 packed = *P<u8>(static_cast<u32>(glyph) + 1);
    s32 left = packed >> 4;
    s32 right = packed & 0xF;
    return (right >= left) ? ((right - left) + 1) : 4;
}

// func_80008594 (character_pixel_width)
// Returns the pixel width of character `c` in the given text style: fixed widths
// for the wide styles, otherwise the glyph's right edge minus left edge plus one
// (with a small default when the glyph is missing or empty).
s32 agm_character_pixel_width(s32 c, s32 style) {
    return agm_character_pixel_width_char(*P<u8>((u32)c), style);
}

// func_8000C674 (palette_to_greyscale)
// Converts `count` RGBA5551 palette entries to greys in place (green weighted 0.7,
// blue 0.4), keeping each entry's alpha bit.
void agm_palette_to_greyscale(P<u16> palette, s32 count) {
    u32 n = static_cast<u32>(count) & 0xFFFFU;
    if (n == 0) {
        return;
    }
    f64 k07 = nm::f64_0p7();
    f64 k2p31 = nm::f64_2_pow_31();
    f64 k04 = nm::f64_0p4();
    f64 k033 = nm::f64_0p3333333333333333();
    auto trunc_u32 = [&](f64 v) -> s32 {
        if (k2p31 <= v) {
            return static_cast<s32>(LIFT_TRUNC_W_D(v - k2p31) | 0x80000000U);
        }
        return LIFT_TRUNC_W_D(v);
    };
    u32 ptr = palette.a;
    for (u32 i = 0; i < n; ++i, ptr += 2) {
        u16 col = *P<u16>(ptr);
        s32 g = trunc_u32(static_cast<f64>((col >> 6) & 0x1F) * k07);
        s32 b = trunc_u32(static_cast<f64>((col >> 1) & 0x1F) * k04);
        s32 lum = trunc_u32(static_cast<f64>((col >> 11) + (g & 0xFFFF) + (b & 0xFFFF)) * k033);
        *P<u16>(ptr) = static_cast<u16>((col & 1) | (lum << 11) | (lum << 6) | (lum * 2));
    }
}

// func_80019550 (set_part_colours)
// Recolours a model part's picture palette: for each of the two key colours that
// has a colour chosen, every one of 16 palette entries (from `start`) that is a
// shade of that key colour is replaced by the matching shade of the chosen colour
// from the shared part palette (loaded on first use), or made transparent.
void agm_set_part_colours_native(s32 slot, s8 col0, s8 col1, s32 part, s32 start) {
    const s8 cols[2] = {col0, col1};
    u32 pic_data = static_cast<u32>(*P<s32>(
        nm::addr::model_part_picture_data + static_cast<u32>(static_cast<s16>(part) * 0x34 + static_cast<s16>(slot) * 0x5B0)));
    if (nm::shared_part_palette_unloaded() != 0) {
        native::files_read_native(0x10F5, static_cast<s32>(nm::addr::shared_part_palette));
        nm::shared_part_palette_unloaded() = 0;
    }
    for (u32 i = 0; i < 2U; ++i) {
        if (cols[i] > 0) {
            u16 mask = *P<u16>(nm::addr::key_colour_masks + i * 2);
            s32 idx = start & 0xFF;
            s32 end = idx + 0x10;
            for (; idx < end; ++idx) {
                u32 cell = pic_data + static_cast<u32>(idx * 2);
                u16 orig = nm::view::WidgetStyleView(cell).word_20();
                if (((orig & ~mask) == 0) && (orig >= 2U)) {
                    s8 col_id = cols[i];
                    if (col_id < 0x20) {
                        u8 shift = *P<u8>(nm::addr::key_colour_shifts + i);
                        u32 shade = 0xFU - (static_cast<u32>(static_cast<s32>(mask & orig) >> (shift & 31)) >> 1);
                        *P<u16>(cell) = *P<u16>(nm::addr::shared_part_palette + static_cast<u32>((col_id * 0x10 + shade) * 2));
                    } else {
                        *P<u16>(cell) = 1U;
                    }
                }
            }
        }
    }
}

void agm_set_part_colours(s32 slot, P<void> colours, s32 part, s32 start) {
    agm_set_part_colours_native(
        slot,
        nm::view::Bytes4View(colours.a).b2_s(),
        nm::view::Bytes4View(colours.a + 1u).b2_s(),
        part,
        start);
}

// func_8001A7B0 (set_slot_blood_level)
// Applies a blood level to a wrestler model: stamps the blood pictures for that
// level onto the head part and a second part, flags the model slot as changed and
// records the level. Skipped while the match area is changing.
void agm_set_slot_blood_level(s32 slot, s32 index) {
    if (nm::match_area_changed() != 0) {
        return;
    }
    u8 blood_kind = *P<u8>(nm::addr::object_texture_animations + static_cast<u32>(static_cast<s16>(index)));
    s32 pal1 = 0xC, pal2 = 0xD;
    switch (blood_kind) {
    case 0: pal1 = 0xE;  pal2 = 0xF;  break;
    case 1: pal1 = 0x10; pal2 = 0x11; break;
    case 2: pal1 = 0x12; pal2 = 0x13; break;
    case 3: pal1 = 0x14; pal2 = 0x15; break;
    case 4: pal1 = 0x16; pal2 = 0x17; break;
    case 5: pal1 = 0x18; pal2 = 0x19; break;
    default: break;
    }
    s32 slot_i = static_cast<s16>(slot);
    s32 slot_off = slot_i * 0x5B0;
    native::htm_stamp_picture_on_part(P<void>(static_cast<s32>(nm::addr::model_slot_head_part) + slot_off), 0x1A, pal1, 0xC0, 0x20, 0, 0);
    native::htm_stamp_picture_on_part(P<void>(static_cast<s32>(nm::addr::model_slot_part_3) + slot_off), 0x1B, static_cast<s32>(pal2), 0xC0, 0x20, 0, 0);
    s32 fl_off = slot_i * 0x270;
    *P<s8>(nm::addr::model_slot_flags + fl_off) = static_cast<s8>(*P<u8>(nm::addr::model_slot_flags + fl_off) | 0x20);
    *P<u8>(nm::addr::model_slot_blood_level + slot_i) = *P<u8>(nm::addr::object_texture_animations + static_cast<u32>(static_cast<s16>(index)));
}

// func_80022448 (pull_rope_to)
// Starts a rope being pushed or pulled: stores where along the rope (clamped to
// +-180, mirrored for two of the sides), the displacement from the rope's rest
// height and from the ring edge, and, when a frame count is given, a rebound target
// and per-frame step.
void agm_pull_rope_to(s32 side, s32 rope, s32 kind, s32 frames, f32 along, f32 z, f32 y) {
    s32 rope_i = static_cast<s16>(rope);
    u8 rope_h = *P<u8>(nm::addr::rope_heights + rope_i);
    u8 mapped_side = *P<u8>(nm::addr::rope_side_flip_map + static_cast<s16>(side));
    f32 dy = y - static_cast<f32>(rope_h);
    f32 dz = z - 230.0f;
    f32 pos_along = (mapped_side < 2) ? -along : along;
    if (pos_along > 180.0f) pos_along = 180.0f;
    if (pos_along < -180.0f) pos_along = -180.0f;

    u32 rec = nm::addr::rope_push_kind + static_cast<u32>(mapped_side * 0x78 + rope_i * 0x28);
    s32 fr = static_cast<s16>(frames);
    nm::view::RopePushView(rec).place_f() = pos_along;
    nm::view::RopePushView(rec).current_y() = dy;
    nm::view::RopePushView(rec).current_z() = dz;
    if (fr != 0) {
        f64 k1 = nm::f64_1_7();
        f64 k06 = nm::f64_0p6();
        f32 bounce_y = static_cast<f32>(static_cast<f64>(-dy) * k06);
        f32 bounce_z = static_cast<f32>(static_cast<f64>(-dz) * k06);
        nm::view::RopePushView(rec).target_y() = bounce_y;
        nm::view::RopePushView(rec).target_z() = bounce_z;
        f32 inv_f = static_cast<f32>(k1 / static_cast<f64>(fr));
        nm::view::RopePushView(rec).step_y() = (bounce_y - dy) * inv_f;
        nm::view::RopePushView(rec).step_z() = (bounce_z - dz) * inv_f;
    } else {
        nm::view::RopePushView(rec).target_y() = 0.0f;        nm::view::RopePushView(rec).target_z() = 0.0f;        nm::view::RopePushView(rec).step_y() = 0.0f;        nm::view::RopePushView(rec).step_z() = 0.0f;    }
    nm::view::RopePushView(rec).kind() = static_cast<s16>(kind);
    nm::view::RopePushView(rec).frames() = static_cast<s16>(frames);
}

// func_80028F9C (channel_bend_track_step)
// Advances a sound channel's pitch-bend track until it has caught up with the
// channel clock: each entry gives a bend value (centred on 64) and either holds for
// one tick or carries a one- or two-byte duration.
void agm_channel_bend_track_step(P<void> channel) {
    u32 ch = channel.a;
    f64 k64 = nm::f64_64();
    do {
        u16 cnt = static_cast<u16>(nm::view::SoundChannelView(ch).bend_track_counter() - 1);
        nm::view::SoundChannelView(ch).bend_track_counter() = cnt;
        nm::view::SoundChannelView(ch).bend_track_clock() = nm::view::SoundChannelView(ch).bend_track_clock() + 0x100;
        if (cnt == 0) {
            u32 trk = static_cast<u32>(nm::view::SoundChannelView(ch).bend_track());
            nm::view::SoundChannelView(ch).bend_track() = trk + 1;
            u8 b = *P<u8>(trk);
            if (b >= 0x80U) {
                f32 val = static_cast<f32>(static_cast<f64>(static_cast<f32>(b & 0x7F)) - k64);
                u32 trk2 = static_cast<u32>(nm::view::SoundChannelView(ch).bend_track());
                nm::view::SoundChannelView(ch).bend_track() = trk2 + 1;
                nm::view::SoundChannelView(ch).bend_value() = val;
                nm::view::SoundChannelView(ch).bend() = val * nm::view::SoundChannelView(ch).bend_range();
                u8 dur = *P<u8>(trk2);
                if (dur >= 0x80U) {
                    u32 trk3 = static_cast<u32>(nm::view::SoundChannelView(ch).bend_track());
                    u32 hi = static_cast<u32>(dur & 0x7F) << 8;
                    nm::view::SoundChannelView(ch).bend_track() = trk3 + 1;
                    nm::view::SoundChannelView(ch).bend_track_counter() = static_cast<u16>(*P<u8>(trk3) + hi + 2);
                } else {
                    nm::view::SoundChannelView(ch).bend_track_counter() = static_cast<u16>(dur + 2);
                }
            } else {
                f32 val = static_cast<f32>(static_cast<f64>(static_cast<f32>(b)) - k64);
                nm::view::SoundChannelView(ch).bend_track_counter() = 1U;
                nm::view::SoundChannelView(ch).bend_value() = val;
                nm::view::SoundChannelView(ch).bend() = val * nm::view::SoundChannelView(ch).bend_range();
            }
        }
    } while ((nm::view::SoundChannelView(ch).bend_track_clock() - nm::view::SoundChannelView(ch).clock()) < 0);
}

// func_8002AE70 (set_up_audio_dma)
// Sets up streamed-sample loading for the audio system: opens the cartridge handle,
// allocates `count` request/message/record slots each with a `size`-byte buffer,
// links the records into a free list and creates the message queue. Returns the
// address of the DMA callback routine.
s32 agm_set_up_audio_dma(s32 count, s32 size) {
    nm::audio_dma_cart_handle() = native::os_cart_rom_init();
    nm::audio_dma_requests() = native::aud_alloc(count * 0x30);
    s32 rec_bytes = count * 0x14;
    nm::audio_dma_messages() = native::aud_alloc(count * 8);
    s32 recs = native::aud_alloc(rec_bytes);
    nm::audio_dma_records() = recs;
    native::mem_fill_bytes(recs, 0, rec_bytes);
    s32 i = 0;
    s32 last = count - 1;
    if (last > 0) {
        s32 off = 0;
        do {
            u32 rec = static_cast<u32>(nm::audio_dma_records() + off);
            nm::view::AudioDmaRecordView(rec).prev_s() = static_cast<s32>(rec + 0x14);
            nm::view::AudioDmaRecordView(rec).size() = rec;
            s32 buf = native::aud_alloc(size);
            u32 rec_cur = static_cast<u32>(nm::audio_dma_records() + off);
            nm::view::AudioDmaRecordView(rec_cur).buffer() = buf;
            nm::view::AudioDmaRecordView(rec_cur).rom_start() = -1;
            off += 0x14;
            i += 1;
        } while (i < last);
    }
    s32 last_buf = native::aud_alloc(size);
    s32 msgs = nm::audio_dma_messages();
    s32 recs_base = nm::audio_dma_records();
    nm::audio_dma_length() = size;
    nm::audio_dma_done_count() = 0;
    nm::audio_dma_used() = 0;
    u32 last_rec = static_cast<u32>(recs_base + i * 0x14);
    nm::view::AudioDmaRecordView(last_rec).buffer() = last_buf;
    nm::view::AudioDmaRecordView(last_rec).rom_start() = -1;
    nm::audio_dma_free() = recs_base;
    native::os_create_mesg_queue(static_cast<s32>(nm::addr::audio_dma_message_queue), msgs, count * 2);
    return static_cast<s32>(nm::addr::fn_aud_dma_callback_a);
}

// func_8002D060 (n_al_resample_pull)
// Synth voice resampler stage: pulls decoded samples from the ADPCM stage and emits
// either a plain buffer move (unity pitch) or a resample command using the voice's
// pitch ratio (capped just under 2.0) and fractional position.
P<void> agm_n_al_resample_pull_host(P<void> voice, u16 in_offset, s32 commands) {
    s16 out_off = 0x170;
    u32 v = voice.a;
    if (nm::view::NPVoiceView(v).unity_pitch() != 0) {
        u32 acmd = static_cast<u32>(native::htm_n_al_adpcm_pull_host(P<void>(v), out_off, 0xB8, P<void>((u32)commands)));
        nm::view::AcmdView(acmd).w0() = (static_cast<s32>(out_off) & 0xFFFFFF) | 0x0A000000;
        nm::view::AcmdView(acmd).w1() = (static_cast<s32>(in_offset) << 16) | 0x170;
        return P<void>(acmd + 8);
    }
    if (nm::f64_1p99996() < static_cast<f64>(nm::view::NPVoiceView(v).ratio())) {
        nm::view::NPVoiceView(v).ratio() = 1.99996f;
    }
    f32 ratio = static_cast<f32>(LIFT_TRUNC_W_S(nm::view::NPVoiceView(v).ratio() * 32768.0f)) / 32768.0f;
    f32 fdelta = nm::view::NPVoiceView(v).rs_delta() + (ratio * 184.0f);
    s32 samples = LIFT_TRUNC_W_S(fdelta);
    nm::view::NPVoiceView(v).ratio() = ratio;
    nm::view::NPVoiceView(v).rs_delta() = fdelta - static_cast<f32>(samples);
    u32 acmd = static_cast<u32>(native::htm_n_al_adpcm_pull_host(P<void>(v), out_off, samples, P<void>((u32)commands)));
    s32 pitch = LIFT_TRUNC_W_S(nm::view::NPVoiceView(v).ratio() * 32768.0f) & 0xFFFF;
    s32 phys = native::os_virtual_to_physical(static_cast<s32>(P<void>(nm::view::NPVoiceView(v).rs_state()).a));
    nm::view::AcmdView(acmd).w0() = (phys & 0xFFFFFF) | 0x05000000;
    nm::view::AcmdView(acmd).w1() = (nm::view::NPVoiceView(v).rs_first() << 30) | (pitch << 14) | ((static_cast<u16>(out_off) & 0xFFF) * 4);
    nm::view::NPVoiceView(v).rs_first() = 0;
    return P<void>(acmd + 8);
}

P<void> agm_n_al_resample_pull(P<void> voice, P<u16> arg1, s32 arg2) {
    u16 in_offset = (arg1.a != 0) ? *arg1 : 0u;
    return agm_n_al_resample_pull_host(voice, in_offset, arg2);
}

// func_800333A8 (fx_load_output_buffer)
// Reverb (older audio path): emits the commands that load a delay line's output for
// `arg3` samples, resampling it when the delay has a resampler attached. Returns the
// advanced command pointer.
P<void> agm_fx_load_output_buffer(P<void> fx, P<void> delay, s32 arg2, s32 arg3, s32 commands) {
    u32 d = delay.a;
    u32 f = fx.a;
    if (static_cast<u32>(static_cast<P<void>>(nm::view::ALDelayView(d).rs()).a) != 0) {
        s32 span = nm::view::ALDelayView(d).output() - nm::view::ALDelayView(d).input();
        f32 mod = native::eng_fx_mod_func(P<void>(d), arg3);
        f32 ratio = static_cast<f32>(nm::f64_1_18() -
            static_cast<f64>(static_cast<f32>(LIFT_TRUNC_W_S((mod / static_cast<f32>(span)) * 32768.0f)) / 32768.0f));
        u32 rs = static_cast<u32>(static_cast<P<void>>(nm::view::ALDelayView(d).rs()).a);
        f32 fdelta = nm::view::ALResamplerView(rs).delta() + (ratio * static_cast<f32>(arg3));
        s32 idelta = LIFT_TRUNC_W_S(fdelta);
        nm::view::ALResamplerView(rs).delta() = fdelta - static_cast<f32>(idelta);
        s32 addr = nm::view::ALFxView(f).input() + ((nm::view::ALDelayView(d).rsdelta() - nm::view::ALDelayView(d).output()) * 2);
        s32 align_s = (addr & 7) >> 1;
        s32 align_b = align_s * 2;
        u32 acmd = static_cast<u32>(static_cast<s32>(native::ama_fx_load_buffer(P<void>(f), static_cast<u32>(addr - align_b), 0x280, idelta + align_s, P<void>((u32)commands)).a));
        nm::view::GfxView(acmd)[0].w0() = align_b | 0x08000280;
        nm::view::GfxView(acmd)[0].w1() = (arg2 << 16) | ((arg3 * 2) & 0xFFFF);
        u32 rs2 = static_cast<u32>(static_cast<P<void>>(nm::view::ALDelayView(d).rs()).a);
        nm::view::GfxView(acmd)[1].w0() = (static_cast<s32>(nm::view::ALResamplerView(rs2).first_byte()) << 16) |
                              (LIFT_TRUNC_W_S(ratio * 32768.0f) & 0xFFFF) | 0x05000000;
        s32 phys = native::os_virtual_to_physical(static_cast<s32>(P<void>(nm::view::ALResamplerView(rs2).state()).a));
        nm::view::GfxView(acmd)[1].w1() = phys;
        nm::view::ALResamplerView(rs2).first() = 0;
        nm::view::ALDelayView(d).rsdelta() = nm::view::ALDelayView(d).rsdelta() + (idelta - arg3);
        return P<void>(acmd + 0x10);
    }
    return P<void>(static_cast<u32>(static_cast<s32>(native::ama_fx_load_buffer(P<void>(f), static_cast<u32>(nm::view::ALFxView(f).input() - (nm::view::ALDelayView(d).output() * 2)), arg2, arg3, P<void>((u32)commands)).a)));
}

// func_80130028 (init_tournament_matches)
// Sets up the tournament bracket: for each of the (entrants - 1) matches takes the
// two starting entrants from the bracket layout for this entrant count, and marks
// the remaining match records (up to 16) as empty.
void agm_init_tournament_matches(void) {
    u32 rec = nm::addr::tournament_match_records;
    s32 n_matches = nm::entrant_count() - 1;
    s32 i = 0;
    if (n_matches > 0) {
        u32 ent_b = nm::addr::bracket_match_entrant_b;
        do {
            *P<s8>(ent_b - 5) = 0;
            u32 lay = static_cast<u32>(native::mn_bracket_layout_entry(static_cast<s32>(nm::entrant_count()), i));
            u8 a = *P<u8>(lay);
            *P<u8>(ent_b - 1) = a;
            u32 lay2 = static_cast<u32>(native::mn_bracket_layout_entry(static_cast<s32>(nm::entrant_count()), i));
            *P<u8>(ent_b) = nm::view::CharPairView(lay2).c1();
            rec += 8;
            ent_b += 8;
            i += 1;
        } while (i < (nm::entrant_count() - 1));
    }
    if (i < 0x10) {
        u32 p = rec + 6;
        do {
            i += 1;
            *P<s8>(p - 4) = 0;
            nm::view::S8PairView(p).second() = -1;
            nm::view::S8PairView(p).first() = -1;
            p += 8;
        } while (i < 0x10);
    }
}

// func_80011D64 (init_animation_streams)
// Initialises one animation stream per model slot (count comes in the gp
// register): loads the animation records, allocates two 0x80-byte buffers and two
// message queues per slot, and resets the stream and rope-hold state.
void agm_init_animation_streams(void) {
    u32 limit = static_cast<u32>(nm_slot_count());
    native::wrs_load_animation_records();
    u32 slot = 0;
    u32 sides = nm::addr::slot_rope_hold_sides;
    u32 ropes = nm::addr::slot_rope_hold_ropes;
    u32 msgs = nm::addr::anim_stream_queue_messages;
    u32 queues = nm::addr::anim_stream_queues;
    u32 off = 0;
    do {
        *P<s32>(nm::addr::anim_stream_buffer_a + off) = static_cast<s32>(native::mem_heap_alloc(0x80).a);
        *P<s32>(nm::addr::anim_stream_buffer_b + off) = static_cast<s32>(native::mem_heap_alloc(0x80).a);
        *P<s8>(0x804B0000 + off) = 1;
        *P<s8>(nm::addr::anim_stream_init_flags + off) = 0;
        *P<s16>(nm::addr::animation_stream_file + off) = -1;
        *P<s16>(nm::addr::anim_stream_value_6 + off) = -1;
        native::os_create_mesg_queue(static_cast<s32>(queues), static_cast<s32>(msgs), 1);
        native::os_create_mesg_queue(static_cast<s32>(queues + 0x18), static_cast<s32>(msgs + 4), 1);
        *P<s8>(nm::addr::anim_stream_buffer_index + off) = 0;
        *P<s8>(nm::addr::anim_stream_read_pending + off) = 0;
        for (u32 k = 1; k < 8; ++k) {
            *P<s8>(ropes + k) = -1;
            *P<s8>(sides + k) = 0;
        }
        *P<s8>(nm::addr::model_slot_body_class + slot) = 1;
        sides += 8;
        ropes += 8;
        msgs += 0xC0;
        queues += 0xC0;
        slot += 1;
        off += 0xC0;
    } while (slot < limit);
    nm::animation_sound_events() = 1;
    *P<s8>(nm::addr::anim_stream_pause_flag) = 0;
}

// func_8002B480 (create_audio_manager)
// Creates the audio manager: sets up sample streaming and the output frequency,
// initialises the synthesizer, allocates the command lists, three output buffers
// and the thread stack, then starts the audio thread.
void agm_create_audio_manager_host(const nm::SoundDriverConfigHost& settings, s32 fields, s32 flag) {
    nm::ALSynConfigHost syn_cfg{};
    s32 w4 = settings.voice_count;
    syn_cfg.max_vvoices = w4;
    syn_cfg.max_pvoices = w4;
    syn_cfg.max_updates = settings.max_updates;
    syn_cfg.dma_proc = native::agm_set_up_audio_dma(settings.dma_buf_count, settings.dma_buf_size);
    syn_cfg.fx_type = static_cast<u8>(static_cast<s8>(flag));
    s32 freq = native::os_ai_set_frequency(settings.output_rate);
    syn_cfg.output_rate = freq;
    syn_cfg.heap = native::aud_heap();
    native::eng_n_al_init_host(static_cast<s32>(nm::addr::n_audio_globals), syn_cfg);
    s32 frame_sz = native::aud_set_frame_sizes(settings.extra_samples, freq, fields, 0xA);
    nm::audio_command_lists() = native::aud_alloc(settings.cmd_list_size * 8);
    nm::audio_info_buffers() = native::aud_alloc(0x18);
    for (u32 i = 0; i < 3U; ++i) {
        s32 blk = native::aud_alloc(frame_sz * 4);
        *P<s32>(static_cast<u32>(nm::audio_info_buffers()) + i * 8) = blk;
    }
    s32 stack = native::aud_alloc(0x2000);
    nm::audio_thread_stack() = stack;
    native::os_create_thread(
        static_cast<s32>(nm::addr::audio_thread), 3, static_cast<s32>(nm::addr::fn_audio_manager_thread), 0, stack + 0x2000, settings.voice_priority);
    native::os_start_thread(static_cast<s32>(nm::addr::audio_thread));
}

void agm_create_audio_manager(P<void> settings, s32 fields, s32 flag) {
    u32 s = settings.a;
    nm::SoundDriverConfigHost cfg{};
    cfg.voice_count = nm::view::NSynthView(s).free_voices();
    cfg.voice_priority = nm::view::NSynthView(s).used_voices();
    cfg.max_updates = nm::view::NSynthView(s).head_28();
    cfg.output_rate = nm::view::NSynthView(s).free_params();
    cfg.cmd_list_size = nm::view::NSynthView(s).record_30();
    cfg.extra_samples = nm::view::NSynthView(s).main_bus();
    cfg.dma_buf_count = nm::view::NSynthView(s).voice_count();
    cfg.dma_buf_size = nm::view::NSynthView(s).tail_3c();
    agm_create_audio_manager_host(cfg, fields, flag);
}

// func_80039F2C (pfs_declare_pages)
// Controller pak: claims up to `page_count` free pages (value 3) in an inode table,
// chaining each to the next. `first_page` is -1 if none are free. If the table ran
// out first, `last_page` holds the last claimed page so the chain can continue in
// the next bank; otherwise the chain is terminated and `last_page` is 0.
s32 agm_pfs_declare_pages(P<void> pfs, s32 inode, s32 page_count, P<s32> first_page, u8 bank,
                          P<s32> declared, P<s32> last_page) {
    s32 start = (bank == 0) ? nm::view::OSPfsView(pfs).inode_start_page() : 1;
    s32 page = start;
    while ((page < 0x80) && (*P<u16>(static_cast<u32>(inode + page * 2)) != 3)) {
        page += 1;
    }
    if (page == 0x80) {
        *first_page = -1;
        return 0;
    }
    *declared = 1;
    s32 prev = page;
    s32 first = page;
    s32 cur = prev + 1;
    if ((page_count > 1) && (cur < 0x80)) {
        do {
            if (*P<u16>(static_cast<u32>(inode + cur * 2)) == 3) {
                u32 cell = static_cast<u32>(inode + prev * 2);
                *P<u8>(cell) = bank;
                nm::view::CharPairView(cell).c1_s() = static_cast<s8>(cur);
                prev = cur;
                *declared = *declared + 1;
            }
            cur += 1;
        } while ((*declared < page_count) && (cur < 0x80));
    }
    *first_page = first;
    if ((cur == 0x80) && (*declared < page_count)) {
        *last_page = prev;
    } else {
        *P<s16>(static_cast<u32>(inode + prev * 2)) = 1;
        *last_page = 0;
    }
    return 0;
}

// func_800DD328 (add_text_draw_request)
// Queues a text/sprite to be drawn this frame with a fade-in: an existing request
// for the same item is refreshed and its fade level advanced (max 0xFF); otherwise a
// free slot among the 96 is claimed. Returns -1 on success, 0 if the table is full.
s32 agm_add_text_draw_request(s32 item, u32 flags) {
    u32 base = nm::ref<u32>(nm::addr::sprite_fades);
    for (s32 i = 0; i < 0x60; ++i) {
        u32 rec = base + static_cast<u32>(i * 0xC);
        if ((nm::view::MeshPoolView(rec).points() == item) && ((nm::view::MeshPoolView(rec).points_used() & ~7U) == (flags & ~7U))) {
            nm::view::MeshPoolView(rec).points_used() = static_cast<u16>(flags);
            s32 step = native::chs_text_fade_step(static_cast<s32>(flags & 0xFFFFU), 0x20);
            u32 nf = static_cast<u32>(nm::view::MeshPoolView(rec).point_room()) + static_cast<u32>(step);
            nm::view::MeshPoolView(rec).point_room() = static_cast<u16>(nf);
            if (static_cast<s16>(nf) >= 0xFF) {
                nm::view::MeshPoolView(rec).point_room() = 0xFFU;
            }
            nm::view::MeshPoolView(rec).commands() = 1;
            return -1;
        }
    }
    base = nm::ref<u32>(nm::addr::sprite_fades);
    for (s32 j = 0; j < 0x60; ++j) {
        u32 rec = base + static_cast<u32>(j * 0xC);
        if (nm::view::MeshPoolView(rec).points() == 0) {
            nm::view::MeshPoolView(rec).points() = item;
            nm::view::MeshPoolView(rec).points_used() = static_cast<u16>(flags);
            u16 f = nm::view::MeshPoolView(rec).points_used();
            nm::view::MeshPoolView(rec).commands() = 1;
            s32 step = native::chs_text_fade_step(static_cast<s32>(f), 0x20);
            nm::view::MeshPoolView(rec).point_room() = static_cast<s16>(step);
            return -1;
        }
    }
    return 0;
}

}  // namespace native
