// Native C++ Batch 87: graphics/HUD/font/menu rendering, superstar editor/widgets,
// wrestler combat/states, AI decision/plan handlers, audio/reverb/ADPCM, and PFS/flash/DMA I/O.
// 80 clean native C++ overrides (prefix: gea_).

//
// The functions are independent overrides in address-table order rather than grouped by theme.
// Broadly they cover: display-list builders for menus, HUD, fonts and pictures; the superstar
// editor and its widget pools; wrestler state steps and AI plan handlers (which read the
// "current" AI record, wrestler and target globals); save data on flash and Controller Pak;
// and low-level audio, DMA and scheduler routines. Display lists are written as raw 64-bit
// RDP/RSP command words through GfxView, advancing the caller's cursor.
#include <cstdio>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_story_rt.h"
#include "native_belts.h"
#include "native_hiac.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "native_caw.h"
#include "native_logic_settings.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_name_art.h"
#include "../arcade_pack_logos.h"
#include "../crowd_brawl_layout.h"

bool arcade_arena_is_favorite_native(int32_t choice);
int32_t arcade_choice_picked_native();
int32_t arcade_choice_venue_native(int32_t a);
namespace native {
void arena_choose_direct(int32_t a);
s32 arena_row_preview_choice(s32 arena_idx);
bool arena_page_is_arena_level();
}

#include <cstdint>
#include <cstring>

namespace native {
s32 arena_row_label_file(s32 idx);
s32 arena_row_preview_file(s32 arena_idx, s32 tile);
void save_store_apply_to_live_state();
}

extern "C" {
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSetIntMask_recomp(uint8_t* rdram, recomp_context* ctx);
void osSpTaskLoad_recomp(uint8_t* rdram, recomp_context* ctx);
void osSpTaskStartGo_recomp(uint8_t* rdram, recomp_context* ctx);
void osViBlack_recomp(uint8_t* rdram, recomp_context* ctx);
void osViSetYScale_recomp(uint8_t* rdram, recomp_context* ctx);
void osViSwapBuffer_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);

void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_800EC940(uint8_t* rdram, recomp_context* ctx); // clear_hit_stats_of_model
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
}

namespace native {

// Raw bit pattern of a float, for passing floats through integer parameters.
static inline s32 gea_f32_bits(f32 v) {
    s32 bits;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

// func_801089B0 (update_page_row_objects)
// Per-frame upkeep of a menu page's row draw objects. Rows with zero alpha are hidden; while
// any row is visible the page claims draw objects when enough are free and eases its slide
// value in (or out when flags & 0x31); once nothing is visible the objects are released.
// Returns non-zero while visible rows are being drawn.
s32 gea_update_page_row_objects(P<void> record, s32 flags) {
    u32 rec = record.a;
    s32 row_count = (s32)nm::view::PageEntryView(nm::view::MenuScreenView(rec).page_entry()).count();
    u32 rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(rec).rows()).a);
    s32 any_drawn = 0;

    if (row_count > 0) {
        u32 row = rows;
        s32 i = 0;
        do {
            if (nm::view::MenuRowView(row).alpha() != 0) {
                any_drawn = 1;
            } else {
                u32 draw_obj = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
                if (draw_obj != 0) {
                    nm::view::MenuDrawNodeView(draw_obj).draw_flags() = (u8)(nm::view::MenuDrawNodeView(draw_obj).draw_flags() | 0x80U);
                }
            }
            ++i;
            row += 0x88;
        } while (i < (s32)nm::view::PageEntryView(nm::view::MenuScreenView(rec).page_entry()).count());
    }

    if (any_drawn != 0) {
        s32 draw_flags = flags & 0x31;
        if (nm::view::MenuScreenView(rec).draw_state_134() == 0) {
            s32 free_count = native::menu_count_free_row_objects();
            any_drawn = 0;
            if (free_count >= (s32)nm::view::PageEntryView(nm::view::MenuScreenView(rec).page_entry()).count()) {
                native::ama_give_page_row_objects((s32)rec);
                any_drawn = 0;
            }
            draw_flags = flags & 0x31;
        }
        if (draw_flags != 0) {
            nm::view::MenuScreenView(rec).ease_value() = (u16)(nm::view::MenuScreenView(rec).ease_value() - nm::view::MenuScreenView(rec).ease_step());
            s32 ev = (s32)static_cast<s16>(nm::view::MenuScreenView(rec).ease_value());
            nm::view::MenuScreenView(rec).ease_step() = (u16)(nm::view::MenuScreenView(rec).ease_step() - 1U);
            if (ev <= 0) {
                nm::view::MenuScreenView(rec).ease_step() = 0U;
                nm::view::MenuScreenView(rec).ease_value() = 0U;
            }
        } else if ((s32)static_cast<s16>(nm::view::MenuScreenView(rec).ease_value()) < 0x88) {
            u32 next_step = (u32)nm::view::MenuScreenView(rec).ease_step() + 1U;
            u32 cur_val = (u32)nm::view::MenuScreenView(rec).ease_value();
            nm::view::MenuScreenView(rec).ease_step() = (u16)next_step;
            nm::view::MenuScreenView(rec).ease_value() = (u16)(cur_val + next_step);
        } else {
            nm::view::MenuScreenView(rec).ease_value() = 0x88U;
            nm::view::MenuScreenView(rec).ease_step() = 0x10U;
        }
        return any_drawn;
    }

    if (nm::view::MenuScreenView(rec).draw_state_134() != 0) {
        native::menu_release_page_row_objects((s32)rec);
    }
    return any_drawn;
}

// func_80111CCC (draw_intro_picture_loop)
// Draw one frame of an intro picture loop centred on screen, scaled by the layer's scale and
// squashed vertically while the layer's transition frame counts down.
void gea_draw_intro_picture_loop(P<P<void>> list, P<void> layer) {
    // Render state: combine mode and colours.
    u32 gfx = *P<u32>(list.a);
    nm::view::GfxView(gfx)[0].w0() = (s32)0xE3000C00;
    nm::view::GfxView(gfx)[0].w1() = 0x80000;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xFC5196A3;
    nm::view::GfxView(gfx)[1].w1() = 0x112CFE7F;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xFA000000;
    nm::view::GfxView(gfx)[2].w1() = 0xFF;
    nm::view::GfxView(gfx)[3].w0() = (s32)0xFB000000;
    nm::view::GfxView(gfx)[3].w1() = 0;
    u32 dl_cursor = gfx + 0x20u;

    // Width and height from the layer scale and its transition frame.
    s32 lframe = (s32)nm::view::IntroLayerView(layer).frame();
    s32 width;
    s32 height;
    if (lframe != 0) {
        s32 sc = (s32)nm::view::IntroLayerView(layer).scale();
        s32 scaled = sc * (8 - lframe);
        width = ((sc + (sc * lframe)) * 0x1E0) / 320;
        if (scaled < 0) {
            scaled += 7;
        }
        height = scaled >> 3;
    } else {
        s32 sc = (s32)nm::view::IntroLayerView(layer).scale();
        height = sc;
        width = (sc * 0x1E0) / 320;
    }

    // Load the loop frame as a colour-indexed texture and draw it in tiles.
    s32 loop_frame = (s32)nm::view::IntroLayerView(layer).loop_frame();
    native::tfs_menu_text_picture(((loop_frame + 1) % 60) + 0x193, 0);
    const nm::PictureData pd = native::menu_text_picture_data_native((loop_frame % 60) + 0x193);
    u32 pic = (u32)pd.picture;
    if (pic != 0) {
        u32 g = dl_cursor;
        u32 pal = (u32)pd.palette;
        nm::view::GfxView(g)[0].w0() = (s32)0xFD100000;
        nm::view::GfxView(g)[0].w1() = (s32)(pal - 0x80000000U);
        nm::view::GfxView(g)[1].w0() = (s32)0xE8000000;
        nm::view::GfxView(g)[1].w1() = 0;
        nm::view::GfxView(g)[2].w0() = (s32)0xF5000100;
        nm::view::GfxView(g)[2].w1() = 0x07000000;
        nm::view::GfxView(g)[3].w0() = (s32)0xE6000000;
        nm::view::GfxView(g)[3].w1() = 0;
        nm::view::GfxView(g)[4].w0() = (s32)0xF0000000;
        nm::view::GfxView(g)[4].w1() = 0x0703C000;
        nm::view::GfxView(g)[5].w0() = (s32)0xE7000000;
        nm::view::GfxView(g)[5].w1() = 0;
        *P<u32>(list.a) = g + 0x30u;
        s32 pw = (s32)nm::view::PictureFileView(pic).width();
        s32 ph = (s32)nm::view::PictureFileView(pic).height();
        native::cfg_draw_image_in_tiles_rotated(list, pd.pixels, 0, 0xF0, 0x78, pw, ph, width, height, pw, 0);
    } else {
        *P<u32>(list.a) = dl_cursor;
    }
}

// func_8011E83C (draw_menu_frame)
// Build the 16 vertices of a nine-patch menu frame around `rect` (grown by 4 pixels and
// wobbled by `phase`), with 12-pixel corners, and emit the vertex-load command.
void gea_draw_menu_frame(P<P<void>> display_list, P<void> rect, s32 phase) {
    u32 r = rect.a;
    u32 gfx = *P<u32>(display_list.a);

    nm::view::MenuFrameRectView(r).top() = nm::view::MenuFrameRectView(r).top() - 4;
    nm::view::MenuFrameRectView(r).bottom() = nm::view::MenuFrameRectView(r).bottom() + 4;
    nm::view::MenuFrameRectView(r).left() = nm::view::MenuFrameRectView(r).left() - 4;
    nm::view::MenuFrameRectView(r).right() = nm::view::MenuFrameRectView(r).right() + 4;
    native::core_add_table_wobble(phase, (s32)(r + 8), (s32)r);

    s32 xs[4] = {
        nm::view::MenuFrameRectView(r).left(),
        nm::view::MenuFrameRectView(r).left() + 0xC,
        nm::view::MenuFrameRectView(r).right() - 0xC,
        nm::view::MenuFrameRectView(r).right()
    };
    s32 ys[4] = {
        nm::view::MenuFrameRectView(r).top(),
        nm::view::MenuFrameRectView(r).top() + 0xC,
        nm::view::MenuFrameRectView(r).bottom() - 0xC,
        nm::view::MenuFrameRectView(r).bottom()
    };

    s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::GfxView(gfx).w0() = 0x01010020;
    nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx_cur);

    for (s32 i = 0; i < 4; ++i) {
        for (s32 j = 0; j < 4; ++j) {
            s32 vtx = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vtx + 0x10;
            s32 tex_t = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)i);
            s32 tex_s = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)j);
            native::ovl_init_sprite_rect(vtx, xs[j], ys[i], tex_s, tex_t);
        }
    }
    *P<u32>(display_list.a) = gfx + 8;
}

// func_800DA310 (draw_pause_shade)
// Draw the pause screen shade: letterbox bars and side panels whose size follows the current
// step. `opening` == 1 advances the step, otherwise it retreats; returns 1 at either end.
s32 gea_draw_pause_shade_dl(u32& dl, s32 opening) {
    // Fill rectangles sized from the shade table entry for this step.
    u32 g = dl;
    s32 step = (s32)nm::pause_shade_step();
    s32 sz = (s32)*P<s8>(nm::addr::pause_shade_sizes + (u32)step);

    nm::view::GfxView(g)[0].w0() = (s32)0xFA000000;
    nm::view::GfxView(g)[0].w1() = 0x80;
    nm::view::GfxView(g)[1].w0() = (s32)0xE200001C;
    nm::view::GfxView(g)[1].w1() = 0x504240;
    nm::view::GfxView(g)[2].w0() = (s32)0xFCFFFFFF;
    nm::view::GfxView(g)[2].w1() = (s32)0xFFFDF6FB;
    nm::view::GfxView(g)[3].w0() = (s32)0xE3000A01;
    nm::view::GfxView(g)[3].w1() = 0;
    nm::view::GfxView(g)[4].w0() = (s32)0xF63C01E0;
    nm::view::GfxView(g)[4].w1() = (s32)((((0x73 - sz) & 0x3FF) * 4) | 0x26C000);
    nm::view::GfxView(g)[5].w0() = (s32)0xF65141E0;
    nm::view::GfxView(g)[5].w1() = (s32)((((0x73 - sz) & 0x3FF) * 4) | 0x3C0000);
    nm::view::GfxView(g)[6].w0() = (s32)((((sz + 0x7D) & 0x3FF) * 4) | (s32)0xF63C0000);
    nm::view::GfxView(g)[6].w1() = 0x26C1E0;
    nm::view::GfxView(g)[7].w0() = (s32)((((sz + 0x7D) & 0x3FF) * 4) | (s32)0xF6514000);
    nm::view::GfxView(g)[7].w1() = 0x3C01E0;
    nm::view::GfxView(g)[8].w0() = (s32)(((((sz * 3) + 0xF0) & 0x3FF) << 0xE) | (s32)0xF6000320);
    nm::view::GfxView(g)[8].w1() = (s32)((((0xF0 - (sz * 3)) & 0x3FF) << 0xE) | 0x2DC);
    nm::view::GfxView(g)[9].w0() = (s32)(((((sz * 2) + 0xF0) & 0x3FF) << 0xE) | (s32)0xF60000E8);
    nm::view::GfxView(g)[9].w1() = (s32)((((0xF0 - (sz * 2)) & 0x3FF) << 0xE) | 0xA4);
    nm::view::GfxView(g)[10].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[10].w1() = 0;
    nm::view::GfxView(g)[11].w0() = (s32)0xE200001C;
    nm::view::GfxView(g)[11].w1() = 0x0F0A7008;
    dl = g + 0x60u;

    // Advance or retreat the animation step and report when it has finished.
    s32 result = 0;
    if ((s32)(s16)opening == 1) {
        s32 next = (s32)nm::ref<u8>(nm::addr::pause_shade_step) + 1;
        nm::pause_shade_step() = (s8)next;
        if ((s32)(s8)next >= 7) {
            nm::pause_shade_step() = 6;
            result = 1;
        }
    } else {
        s32 next = (s32)nm::ref<u8>(nm::addr::pause_shade_step) - 1;
        nm::pause_shade_step() = (s8)next;
        if (next & 0x80) {
            nm::pause_shade_step() = 0;
            result = 1;
        }
    }
    return result;
}

s32 gea_draw_pause_shade(P<P<s32>> display_list, s32 opening) {
    u32 dl = *P<u32>(display_list.a);
    s32 result = gea_draw_pause_shade_dl(dl, opening);
    *P<u32>(display_list.a) = dl;
    return result;
}

// func_800ED628 (fill_cast_names)
// Prepare the cast for story scene arg0: clear the match slots, entrant records and name
// table, cast each part of the scene, build each entrant's match record, note who carries a
// belt, and reset result/save state with the node's venue.
void gea_fill_cast_names(s32 arg0) {
    // Clear slots, entrant records, ids and cast names.
    s32 entry_off = arg0 * 6;
    nm::match_slot_superstar_3() = -1;
    nm::match_slot_superstar_2() = -1;
    nm::match_slot_superstar_1() = -1;
    nm::match_slot_superstars() = -1;

    u32 scene_entry = native::story_scene_addr(static_cast<u32>(arg0));
    native::mem_zero_bytes((s32)nm::addr::entrant_match_records, 0x6CE4);

    for (s32 k = 0x64; k >= 0; --k) {
        *P<s16>(nm::addr::entrant_ids_100 - (u32)((0x64 - k) * 2)) = (s16)0xFFFF;
    }
    for (s32 k = 7; k >= 0; --k) {
        *P<s16>(nm::addr::text_cast_names_7 - (u32)((7 - k) * 2)) = 0;
    }

    // Cast every part of the scene entry.
    s32 count = (s32)nm::view::SceneCastEntryView(scene_entry).flags();
    if (count > 0) {
        u32 match_rec = nm::addr::entrant_match_records;
        u32 entrant_id_at = nm::addr::entrant_ids;
        u32 cast_name_at = nm::addr::text_cast_names;
        s32 base_part = (s32)*P<u16>(scene_entry);
        s32 i = 0;
        do {
            native::hooks_story_part(base_part + i, i);
            s32 idx3 = i & 7;
            *P<s16>(cast_name_at) = (s16)((*P<u16>(nm::addr::entrant_ids + (u32)(idx3 * 2)) & 0xFFFU)
                                        | ((u32)*P<u8>(nm::addr::entrant_costumes + (u32)idx3) << 12));
            native::gta_fill_match_record_from_superstar((s32)*P<u16>(entrant_id_at), (s32)*P<u8>(nm::addr::entrant_costumes + (u32)i), (s32)match_rec);
            match_rec += 0x114;
            if (i < native::kStorySceneMaxSlots) {
                const u32 part_addr = native::story_part_addr(static_cast<u32>(base_part + i));
                native::scene_cast_belt_set(i, static_cast<u8>(*P<u16>(part_addr + 0xAu)));
            }
            entrant_id_at += 2;
            cast_name_at += 2;
            ++i;
        } while (i < count);
    }

    // Scene bookkeeping: victory scene, venue and front-end sequence.
    u32 story_node = nm::ref<u32>(nm::addr::story_node_now);
    nm::story_scene_victory_scene() = nm::view::SceneCastEntryView(scene_entry).id();
    u8 node_venue = nm::view::StoryNodeFlagsView(story_node).value_code();
    nm::title_on_the_line() = -1;
    nm::match_result_bits() = 0;
    nm::front_end_sequence() = 0x29;
    nm::save_request() = 0;
    nm::save_screen_kind() = 0;
    nm::venue() = static_cast<u8>(node_venue & 0xF);
    // Ensure pre-match and post-match 3D cutscenes always render in the node's custom/imported arena.
    if (!native::story_in_career_cutscene_mode()) {
        const int xa = native::story_xarena_direct();
        if (xa >= 10) {
            if (arcade_choice_picked_native() != xa) {
                native::arena_choose_direct(xa);
                nm::built_stage() = -1;
            }
            const int32_t v = arcade_choice_venue_native(xa);
            if (v >= 0 && v < 10) nm::venue() = static_cast<u8>(v);
        }
    }
}

// func_8011F470 (wrestler_state_164_tag_man_walk_out)
// Wrestler state 164: a tag partner walking back to the apron. Phase 0 picks the corner side
// from his position and team slot; phase 1 turns to face it and walks until the edge is
// reached, then switches to state 0x6E (through the ropes).
void gea_wrestler_state_164_tag_man_walk_out(P<void> step) {
    u32 s = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    // Phase 1: turn, walk toward the side, and leave the ring on contact.
    if (phase != 0) {
        if (phase == 1) {
            s32 corner_off4 = (s32)nm::view::WrestlerView(man).corner() * 4;
            s32 target_angle = *P<s32>(nm::addr::side_angles + (u32)corner_off4);
            native::pmc_turn_toward((s32)man, target_angle, 0x155, 0);
            u32 man2 = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
            s32 corner_off2 = (s32)nm::view::WrestlerView(man2).corner() * 2;
            s32 dpad = (s32)*P<u16>(nm::addr::side_stick_bits + (u32)corner_off2);
            s32 hit = native::gla_walk_by_stick((s32)s, dpad, 2);
            u32 man3 = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
            if (*P<u16>(nm::addr::side_stick_bits + (u32)((s32)nm::view::WrestlerView(man3).corner() * 2)) & (u32)hit) {
                native::wh_change_state((s32)man3, 0x6E);
            }
        }
    } else {
        // Phase 0: choose the corner quadrant for this team.
        s32 q = native::math_quadrant_of_vector((s32)(man + 0x120));
        s32 slot = nm::view::StepContextView(s).slot();
        if (slot == 2) {
            if (q == 0) {
                q = 3;
            } else if (q == 1) {
                q = 2;
            }
        } else {
            if (q == 2) {
                q = 1;
            } else if (q == 3) {
                q = 0;
            }
        }
        u32 man4 = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        nm::view::WrestlerView(man4).corner() = (s16)q;
        u32 man5 = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(man5).phase() + 1;
        nm::view::WrestlerView(man5).phase() = next_phase;
    }
}

// func_8012073C (draw_title_history_entry)
// Draw one line of a title's history: optional backing picture, the reign line, and the
// holder's name (or "name & partner" for tag reigns) in the row's name span.
static void gea_draw_title_reign_line_dl(u32& gfx, P<void> arg1, s32 y0, s32 y1, P<void> entry, s32 reign) {
    s32 pic1 = native::tfs_menu_text_picture(native::chs_reign_number_text(reign), 0x30);
    if (pic1 != 0) {
        s32 x0 = (s32)nm::view::RowStylePointView(arg1).x();
        s32 x1 = (s32)nm::view::RowStylePointView(arg1)[10].x();
        native::rom_draw_menu_picture_in_span_dl(gfx, P<void>(static_cast<u32>(pic1)), x0, x1, y0, y1, 0, 0x20);
    }
    s32 pic2 = native::tfs_menu_text_picture(native::qcs_date_text((s32)*P<u16>(entry), 0), 0x30);
    if (pic2 != 0) {
        s32 x0 = (s32)nm::view::RowStylePointView(arg1)[6].x();
        s32 x1 = (s32)nm::view::RowStylePointView(arg1)[7].x();
        native::rom_draw_menu_picture_in_span_dl(gfx, P<void>(static_cast<u32>(pic2)), x0, x1, y0, y1, 0, 0x40);
    }
    u16 str_id = nm::view::U16Triple2View(entry).w6();
    if (str_id != 0) {
        s32 pic3 = native::ui_menu_string_picture((s32)str_id, 0x8B0);
        if (pic3 != 0) {
            s32 x0 = (s32)nm::view::RowStylePointView(arg1)[8].x();
            s32 x1 = (s32)nm::view::RowStylePointView(arg1)[9].x();
            native::rom_draw_menu_picture_in_span_dl(gfx, P<void>(static_cast<u32>(pic3)), x0, x1, y0, y1, 0, 0x20);
        }
    }
}

void gea_draw_title_history_entry(P<P<void>> display_list, P<void> arg1, P<void> arg2, s32 entry, s32 arg4, s32 reign, s32 arg6) {
    // Combine mode and the row's vertical span.
    u32 g = *P<u32>(display_list.a);
    nm::view::GfxView(g).w0() = (s32)0xFC5196A3;
    nm::view::GfxView(g).w1() = 0x112CFE7F;
    const s32 y0 = (s32)nm::view::RowStylePointView(arg2.a)[0].y() + arg4;
    const s32 y1 = (s32)nm::view::RowStylePointView(arg2.a)[9].y() + arg4;
    u32 dl_cursor = g + 8u;

    // Optional dimmed backing picture (arg6 selects which, negative for none).
    if (arg6 >= 0) {
        dl_cursor = g + 0x10u;
        native::ui_write_grey_prim_colour((s32)(g + 8), 0x80, (s32)nm::view::MenuRowView(arg1).alpha());
        const s32 x0 = (s32)nm::view::RowStylePointView(arg2.a)[0].x();
        const s32 x1 = (s32)nm::view::RowStylePointView(arg2.a)[9].x();
        s32 pic = (arg6 != 0) ? 0x4C : 0x4593;
        native::eng_draw_picture_in_quad_dl(dl_cursor, pic, x0, x1, y0, y1);
        u32 g2 = dl_cursor;
        nm::view::GfxView(g2).w0() = (s32)0xE7000000;
        nm::view::GfxView(g2).w1() = 0;
        dl_cursor = g2 + 0x10u;
        native::ui_write_grey_prim_colour((s32)(g2 + 8), 0, (s32)nm::view::MenuRowView(arg1).alpha());
    }

    native::awa_load_shared_palette_dl(dl_cursor);
    gea_draw_title_reign_line_dl(dl_cursor, arg2, y0, y1, P<void>((u32)entry), reign);

    // Holder text: two short names for a tag reign, otherwise the full name.
    u32 ent = (u32)entry;
    s32 text;
    if (static_cast<u8>(nm::view::TitleHistoryRecordView(ent).draws()) != 0) {
        s32 id1 = native::roster_ord_to_id((s32)static_cast<u8>(nm::view::TitleHistoryRecordView(ent).wins()));
        s32 name1 = native::menu_superstar_short_name(id1, (s32)static_cast<u8>(nm::view::TitleHistoryRecordView(ent).losses()));
        s32 id2 = native::roster_ord_to_id((s32)static_cast<u8>(nm::view::TitleHistoryRecordView(ent).draws()));
        s32 name2 = native::menu_superstar_short_name(id2, (s32)static_cast<u8>(nm::view::TitleHistoryRecordView(ent).defenses()));
        text = nm_arg<s32>(native::menu_name_and_partner_text(name1, name2));
    } else {
        s32 id = native::roster_ord_to_id((s32)static_cast<u8>(nm::view::TitleHistoryRecordView(ent).wins()));
        text = nm_arg<s32>(native::menu_superstar_name(id, (s32)static_cast<u8>(nm::view::TitleHistoryRecordView(ent).losses())));
    }

    // Draw the name picture in its span.
    s32 pic = native::tfs_menu_text_picture(text, 0x30);
    if (pic != 0) {
        const s32 x0 = (s32)nm::view::RowStylePointView(arg2.a)[3].x();
        const s32 x1 = (s32)nm::view::RowStylePointView(arg2.a)[5].x();
        native::rom_draw_menu_picture_in_span_dl(dl_cursor, P<void>((u32)pic), x0, x1, y0, y1, 0, 0x60);
    }
    *P<u32>(display_list.a) = dl_cursor;
}

// func_80123074 (select_box_highlight)
// Highlight or un-highlight a wrestler box on the select screen: scales and tints the box's
// foreground widget, shows the background widget, and positions the cursor widgets over
// the box in its 3-wide grid. `half` picks the widget set, `id` the cursor tint.
void gea_select_box_highlight(s32 box, s32 half, s32 on, s32 id) {
    s32 half_b = half & 0xFF;
    s32 fg_base = (half_b != 0) ? 3 : 0x15;
    s32 bg_base = (half_b == 0) ? 0x1E : 0xC;

    s32 cmd_widget;
    s32 cmd_op;
    s32 cmd_a3;
    s32 cmd_a4;
    // Selected: enlarge, brighten and move the cursor frame to this box.
    if (on & 0xFF) {
        s32 fg = fg_base + box;
        native::gwm_widget_set_scale(1, fg, 1.25f, 1.25f, 0);
        native::gwm_menu_widget_command(1, fg, 8, -1, 0, 0);
        native::gwm_menu_widget_command(1, fg, 0xA, -0x64, 0, 0);
        native::gwm_menu_widget_command(1, bg_base + box, 0, 0x80, 0, 0);
        s32 cx = (((box % 3) - 1) * 0x1D) + 0x58;
        native::gwm_menu_widget_command(1, 0x37, 0x13, 3, 0, 1);
        native::gwm_menu_widget_command(1, 0x37, 0xA, -0x12C, 0, 0);
        native::gwm_menu_widget_command(1, 0x36, 0xA, -0xC8, 0, 0);
        native::gwm_menu_widget_command(1, 0x37, 2, cx, (((box / 3) - 1) * 0x1D) + 0x80, 1);
        native::gwm_widget_set_scale(1, 0x37, 1.0f, 1.0f, 1);
        cmd_widget = 0x36;
        cmd_op = 8;
        cmd_a3 = ((id & 0x7FFF) >= 0xA01) ? -0xDFA0 : -0x6E00E0;
        cmd_a4 = 0;
    } else {
        // Deselected: normal size, dimmed.
        s32 fg = fg_base + box;
        native::gwm_widget_set_scale(1, fg, 1.0f, 1.0f, 0);
        native::gwm_menu_widget_command(1, fg, 8, -0x505051, 0, 0);
        native::gwm_menu_widget_command(1, fg, 0xA, 0xC8, 0, 0);
        cmd_widget = bg_base + box;
        cmd_op = 0;
        cmd_a3 = 0x8005;
        cmd_a4 = 0x64;
    }
    native::gwm_menu_widget_command(1, cmd_widget, cmd_op, cmd_a3, cmd_a4, 0);
}

// func_8003A6B0 (pfs_file_state)
// Controller Pak: fill `state` with the size, company/game codes and names of file `file_no`.
// Returns a PFS error code (5 for a bad or empty entry, 3 for a corrupt page chain).
s32 gea_pfs_file_state(P<void> pfs, u32 file_no, P<void> state) {
    u32 p = pfs.a;
    u32 st = state.a;

    // Validate the file number and that the pak is initialised.
    if ((s32)file_no >= nm::view::OSPfsView(p).dir_size() || (file_no >> 31) != 0) {
        return 5;
    }
    if ((nm::view::OSPfsView(p).status() & 1) == 0) {
        return 5;
    }

    u8 inode[0x100];
    u8 entry[0x20];

    // Check the pak id, select bank 0 and read the directory entry.
    s32 err = native::sls_pfs_check_id((s32)p);
    if (err != 0) {
        return err;
    }
    if (nm::view::OSPfsView(p).activebank() != 0) {
        err = native::qcs_pfs_select_bank((s32)p, 0);
        if (err != 0) {
            return err;
        }
    }
    err = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(p).queue()).a), nm::view::OSPfsView(p).channel(), (nm::view::OSPfsView(p).dir_table() + (s32)file_no) & 0xFFFF, entry);
    if (err != 0) {
        return err;
    }
    u16 company_code = static_cast<u16>((static_cast<u16>(entry[4]) << 8) | entry[5]);
    s32 game_code = static_cast<s32>((static_cast<u32>(entry[0]) << 24) | (static_cast<u32>(entry[1]) << 16) | (static_cast<u32>(entry[2]) << 8) | entry[3]);
    if (company_code == 0 || game_code == 0) {
        return 5;
    }

    // Follow the inode page chain to count the file's pages.
    s32 pages = 0;
    u32 page = static_cast<u32>((static_cast<u16>(entry[6]) << 8) | entry[7]);
    u32 bank = 0xFF;
    for (;;) {
        s32 page_lo = (s32)(page & 0xFFFFU);
        u32 next_bank = (u32)page_lo >> 8;
        if (page_lo >= nm::view::OSPfsView(p).inode_start_page()) {
            s32 b = (s32)(next_bank & 0xFFU);
            if ((u32)b != bank) {
                bank = next_bank;
                err = native::maf_pfs_rw_inode_host(P<void>(p), inode, 0, static_cast<u32>(b));
                if (err != 0) {
                    return err;
                }
            }
            u32 inode_off = (page & 0xFFU) * 2U;
            page = static_cast<u32>((static_cast<u16>(inode[inode_off]) << 8) | inode[inode_off + 1U]);
            ++pages;
            continue;
        }
        if (page_lo != 1) {
            return 3;
        }
        // Chain ended properly: report size, codes and names.
        nm::view::OSPfsStateView(st).file_size() = pages << 8;
        nm::view::OSPfsStateView(st).company_code() = company_code;
        nm::view::OSPfsStateView(st).game_code() = game_code;
        for (u32 i = 0; i < 0x10U; ++i) {
            *P<u8>(st + 0xEU + i) = entry[0x10U + i];
        }
        for (u32 i = 0; i < 4U; ++i) {
            *P<u8>(st + 0xAU + i) = entry[0xCU + i];
        }
        return native::rom_pfs_get_status(static_cast<u32>(static_cast<s32>(P<void>(nm::view::OSPfsView(p).queue()).a)), nm::view::OSPfsView(p).channel());
    }
}

// func_80110A90 (try_running_through_ropes)
// While running toward `heading`, decide whether the wrestler should go through or over the
// ropes (or onto the cage). Checks the wall ahead, the held controls and the match rules, and
// changes to the matching state. Returns 1 when a state change was made.
static s32 gea_wall_hit_at_offset_vec(s32 wrestler, s32 mode, const nm::Vec3f& off) {
    native::qcs_move_wrestler_by_vec(wrestler, off);
    const s32 hit = native::otf_push_out_of_walls_worker(wrestler, 0, 0, 1.0f, 0, 0, 0, 0, mode, 0);
    native::qcs_move_wrestler_by_vec(wrestler, {-off.x, -off.y, -off.z});
    return hit & 0xFFFF;
}

s32 gea_try_running_through_ropes(P<void> step, s32 heading) {
    u32 s = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);

    // Cage match: running at the cage wall with the button held starts the climb.
    if ((nm::match_flags() & 0x10000) &&
        (nm::view::WrestlerView(man).area_bits() & 1U) &&
        !(nm::view::WrestlerView(man).run_flags() & 0x20U) &&
        (nm::view::StepContextView(s).controls_held() & 1U)) {
        const nm::Vec3f ahead = native::math_vector_from_angle_native(heading, 45.0f);
        if (gea_wall_hit_at_offset_vec((s32)man, 2, ahead) & 0xFFFF) {
            native::wh_change_state((s32)man, 0xC8);
            return 1;
        }
    }

    // Otherwise probe 50 units ahead for a rope wall.
    if (!(nm::view::WrestlerView(man).area_bits() & 2U) && !(nm::view::WrestlerView(man).run_flags() & 0x28U)) {
        const nm::Vec3f ahead = native::math_vector_from_angle_native(heading, 50.0f);
        if (gea_wall_hit_at_offset_vec((s32)man, 2, ahead) & 0xFFFF) {
            u32 wall = static_cast<u32>(P<void>(nm::view::WrestlerView(man).nearest_wall()).a);
            // Native In-Crowd Fighting: running at one of the 4 rounded barricade corners while holding C-Up (8U)
            // hurdles over it (mirroring stock ring-rope run-in on line 640; C-Down Run alone never accidentally vaults
            // when charging in for a running clothesline against a slumped opponent!).
            if ((nm::view::WrestlerView(man).area_bits() & 4U) &&
                (nm::view::WallRecordView(wall).flags() & crowd_brawl::kWallBarricadeVault) &&
                (nm::view::StepContextView(s).controls_held() & 8U)) {
                const nm::Vec3f wall_norm = native::math_read_vec3(wall + 0x18u);
                const f32 c_bar = native::math_vec3_cos_between_native(ahead, wall_norm);
                if (c_bar < -0.45f && native::crowd_try_start_barricade_vault(step, wall)) {
                    return 1;
                }
            }
            if (nm::view::WallRecordView(wall).flags() & 0x10U) {
                if ((nm::view::StepContextView(s).controls_held() & 8U) && (nm::view::WrestlerView(man).run_flags() & 2U)) {
                    if (nm::match_flags() & 0x10000) {
                        native::wh_change_state((s32)man, 0x6E);
                        return 1;
                    }
                    u16 wkind = nm::view::WallRecordView(wall).kind();
                    if ((wkind & 2U) ||
                        ((wkind & 0x10U) &&
                         (native::gcf_may_enter_ring((s32)man) != 0 || (nm::match_flags() & 0x2000)))) {
                        const nm::Vec3f wall_norm = native::math_read_vec3(static_cast<u32>(P<void>(nm::view::WrestlerView(man).nearest_wall()).a) + 0x18u);
                        f32 c = native::math_vec3_cos_between_native(ahead, wall_norm);
                        if ((f64)c < nm::f64_minus_0p999390827()) {
                            native::cfg_release_held_object((s32)man, 0);
                            s32 st = (nm::view::WallRecordView(nm::view::WrestlerView(man).nearest_wall()).kind() & 2U) ? 0x9A : 0x9B;
                            native::wh_change_state((s32)man, st);
                            nm::view::WrestlerView(man).state_counter() = (u16)(nm::view::WrestlerView(man).state_counter() | 1U);
                            return 1;
                        }
                    }
                }
                // Not a cage match: the slide-under control at a shallower angle.
                if (!(nm::match_flags() & 0x10000) && (nm::view::StepContextView(s).controls_held() & 4U)) {
                    const nm::Vec3f wall_norm = native::math_read_vec3(static_cast<u32>(P<void>(nm::view::WrestlerView(man).nearest_wall()).a) + 0x18u);
                    f32 c2 = native::math_vec3_cos_between_native(ahead, wall_norm);
                    if ((f64)c2 < nm::f64_minus_0p642787609_2()) {
                        u16 wk = nm::view::WallRecordView(nm::view::WrestlerView(man).nearest_wall()).kind();
                        bool ok = ((wk & 2U) &&
                                   native::wr_exempt_from_rule_400((s32)man) != 0 &&
                                   (nm::view::WrestlerView(nm::view::StepContextView(s).target_record()).area_bits() & 0x66U)) ||
                                  ((wk & 0x10U) && native::gcf_may_enter_ring((s32)man) != 0) ||
                                  (wk & 0x30E8U);
                        if (ok) {
                            s32 st = (nm::view::WallRecordView(nm::view::WrestlerView(man).nearest_wall()).kind() & 0x10E2U) ? 0x9A : 0x9B;
                            native::wh_change_state((s32)man, st);
                            return 1;
                        }
                    }
                }
                return 0;
            }
        }
    }
    return 0;
}

// func_80135534 (init_vs_card)
// Set up the versus card page rows. With the cursor at 0 all option rows are disabled;
// otherwise the player option list is chosen by match type and menu context and rows needing
// more controllers are disabled. A non-zero arg0 also frees the four entrant name textures.
void gea_init_vs_card(s32 arg0) {
    nm::view::MenuRowView(static_cast<u32>(nm::vs_card_rows())).label() = 0x2101;
    // Choose and apply the option list.
    if (nm::vs_card_cursor() == 0) {
        native::ctrl_set_vs_card_rows(0);
        nm::view::MenuRowView row_view(static_cast<u32>(nm::vs_card_rows()));
        for (s32 i = 0; i < 8; ++i) {
            const auto fl = row_view[1 + i].flags();
            fl = (u16)(static_cast<u16>(fl) | 1U);
        }
    } else {
        native::ctrl_set_vs_card_rows(1);
        s32 mt = nm::match_type();
        u32 list;
        if ((mt & 0x80000) && (nm::entrant_count() == 2)) {
            list = (mt & 2) ? nm::addr::vs_card_options_two_entrants_tag : nm::addr::vs_card_options_two_entrants;
        } else {
            s32 mctx = native::ovl_menu_context();
            if (mctx >= 2 && mctx < 4) {
                s32 mt2 = nm::match_type();
                if (mt2 & 0x80) {
                    if (mt2 & 1) {
                        list = nm::addr::player_options_list_ctx4_type_1;
                    } else {
                        list = (mt2 & 4) ? nm::addr::player_options_list_ctx4_type_4 : nm::addr::player_options_list_ctx4_default;
                    }
                } else if (mt2 & 0x200) {
                    list = nm::addr::player_options_list_rumble;
                } else if (mt2 & 4) {
                    list = nm::addr::player_options_list_type_4;
                } else if (mt2 & 2) {
                    list = nm::addr::player_options_list_type_2;
                } else {
                    list = (mt2 & 8) ? 0x80150000U : nm::addr::player_options_list_default;
                }
            } else {
                list = (nm::match_type() & 2) ? nm::addr::vs_card_options_tag : nm::addr::vs_card_options_default;
            }
        }
        native::agm_set_player_rows_from_list((s32)(nm::view::ScreenRecordView(nm::addr::vs_card_screen).rows() + 0x88), (s32)list, 8);
        native::agm_disable_rows_needing_more_controllers(0x19, 0);
    }

    // Optionally drop cached entrant name textures.
    if (arg0 != 0) {
        for (s32 j = 0; j < 4; ++j) {
            s32 ename = native::mn_entrant_name(j);
            native::ui_free_text_texture_for(ename, 0x8030);
        }
    }
}

// func_80138CC0 (free_menu_widgets)
// Free every menu widget pool (pictures, bone meshes, display lists), the widget root bone
// and the menu fonts.
void gea_free_menu_widgets(void) {
    u32 w = nm::ref<u32>(nm::addr::widget_pool_0);
    for (s32 i = 0; i < 0x50; ++i, w += 0x13C) {
        native::sls_release_widget_picture((s32)(w + 0xE4));
        native::menu_free_bone_mesh_and_list((s32)(w + 8));
    }
    w = nm::ref<u32>(nm::addr::widget_double_pool);
    for (s32 j = 0; j < 0x41; ++j, w += 0x13C) {
        native::sls_release_widget_picture((s32)(w + 0xE4));
        native::menu_free_bone_mesh_and_list((s32)(w + 8));
    }
    w = nm::ref<u32>(nm::addr::widget_pool_2);
    for (s32 k = 0; k < 0x41; ++k, w += 0x13C) {
        native::sls_release_widget_picture((s32)(w + 0xE4));
        native::menu_free_bone_mesh_and_list((s32)(w + 8));
    }
    w = nm::ref<u32>(nm::addr::widget_pool_3);
    for (s32 i = 0; i < 0x19; ++i, w += 0x13C) {
        native::sls_release_widget_picture((s32)(w + 0xE4));
        nm::view::WrestlerView(w).phase() = 0;
        native::menu_free_bone_mesh_and_list((s32)(w + 8));
    }
    w = nm::ref<u32>(nm::addr::widget_pool_4);
    u32 pic_at = nm::addr::menu_widget_pool3_pictures;
    for (s32 i = 0; i < 3; ++i, w += 0x13C, pic_at += 4) {
        native::sh_empty_801407C0();
        native::menu_free_bone_mesh_and_list((s32)(w + 8));
        s32 ent = *P<s32>(pic_at);
        if (ent != 0) {
            native::mem_heap_free(ent);
            *P<s32>(pic_at) = 0;
        }
    }
    native::ssd_free_menu_fonts();
    native::sh_empty_80145058();
    native::menu_free_bone_mesh_and_list((s32)nm::addr::menu_widget_root_bone);
}

// func_80144F14 (even_big_font_digits)
// Give all digit glyphs of the big font the same left/right margins (the smallest found) so
// numbers line up.
void gea_even_big_font_digits(void) {
    s32 min_l = 0x10;
    s32 min_r = 0x10;
    u32 rec = nm::addr::big_font_glyph_margins;
    u32 row = nm::addr::big_font_layout;
    for (s32 i = 0; i < 0x16; ++i, row += 6) {
        for (u32 p = row; p < row + 5; ++p, rec += 8) {
            u32 ch = (u32)*P<u8>(p);
            if ((u32)(s32)(ch - 0x30U) < 10U) {
                s32 ml = nm::view::Span2iView(rec).start();
                if (ml < min_l) min_l = ml;
                s32 mr = nm::view::Span2iView(rec).end();
                if (mr < min_r) min_r = mr;
            }
        }
    }

    u32 rec2 = nm::addr::big_font_glyph_margins;
    u32 row2 = nm::addr::big_font_layout;
    s32 j = 0;
    for (; j < 0x16; ++j, row2 += 6) {
        u32 end_p = row2 + 5;
        for (u32 p = row2; p < end_p; ++p, rec2 += 8) {
            u32 ch = (u32)*P<u8>(p);
            if ((u32)(s32)(ch - 0x30U) < 10U) {
                nm::view::Span2iView(rec2).start() = min_l;
                nm::view::Span2iView(rec2).end() = min_r;
            }
        }
    }
}

// func_800049E8 (commit_save_to_flash)
// Write the changed blocks of the save image to flash and, if anything changed, a new header.
// Returns 0 when nothing needed writing, the header write result otherwise, -1 on failure.
s32 gea_commit_save_to_flash(void) {
    s32 save_size = nm::flash_save_size();
    s32 last_page = (s32)nm::flash_header_last_page();
    s32 result = -1;
    s32 changed = 0;

    // Number of 120-byte blocks in the save.
    u32 blk_count = (u32)(save_size + 0x77) / 120U;
    nm::flash_header_block_count() = (s16)blk_count;

    // Write block 0, then the rest, counting blocks that landed on a new page.
    s32 wr = native::gam_write_save_block_if_changed(0, last_page);
    s32 wr16 = (s32)(s16)wr;
    if (wr16 != (s32)nm::flash_block_map()) {
        last_page = wr;
        changed = 1;
    }
    if (wr16 != -1) {
        s32 count16 = (s32)(s16)blk_count;
        if (count16 > 1) {
            s32 idx = 1;
            for (;;) {
                s32 idx16 = (s32)(s16)idx;
                wr = native::gam_write_save_block_if_changed(idx16, (s32)(s16)last_page);
                s32 w16 = (s32)(s16)wr;
                if (w16 != (s32)*P<s16>(nm::addr::flash_block_map + (u32)(idx16 * 2))) {
                    last_page = wr;
                    ++changed;
                }
                ++idx;
                if (w16 != -1 && (s32)(s16)idx < count16) {
                    continue;
                }
                break;
            }
        }
        // Changed: stamp the header with the last page and write it.
        if ((changed << 16) > 0) {
            if ((s32)(s16)wr != -1) {
                s32 first_page = (s32)nm::flash_oldest_page();
                nm::flash_header_last_page() = (s16)last_page;
                nm::flash_header_kind() = 0x4000;
                result = (s32)(s16)native::tfs_write_flash_header(first_page);
            }
        } else {
            result = 0;
        }
    }
    return result;
}

// func_80005F50 (write_bits_msb_first)
// Bit packer: append the low `count` bits of a 64-bit value (hi:lo) to `buffer`, most
// significant bit first. go == 0 resets the writer. Returns the number of bytes used so far.
s32 gea_write_bits_msb_first(s32 buffer, u32 value_hi, u32 value_lo, s32 count, s32 go) {
    u32 high = value_hi;
    u32 low = value_lo;
    s32 left = count;

    // Reset request.
    if (go == 0) {
        nm::bit_writer_byte() = 0;
        nm::bit_writer_bit() = 0U;
        return 0;
    }

    // Emit bits a byte at a time, splitting the value across byte boundaries.
    if (left > 0) {
        do {
            s32 cur_bit = (s32)nm::bit_writer_bit();
            s32 avail = 8 - cur_bit;
            if ((left + (s32)(s16)cur_bit) < 9) {
                s32 sh = (s32)(s16)avail - left;
                u32 dst = (u32)(buffer + (s32)nm::bit_writer_byte());
                u32 shifted = (sh & 0x20) ? 0U : (low << (sh & 31));
                *P<u8>(dst) = (u8)(*P<u8>(dst) | (u8)shifted);
                nm::bit_writer_bit() = (u16)(nm::bit_writer_bit() + left);
                left = 0;
            } else {
                u32 dst = (u32)(buffer + (s32)nm::bit_writer_byte());
                left -= (s32)(s16)avail;
                u32 bits;
                if (left & 0x20) {
                    bits = high >> (left & 31);
                } else {
                    bits = low >> (left & 31);
                    if ((left << 0x1A) != 0) {
                        bits |= high << (-left & 31);
                    }
                }
                *P<u8>(dst) = (u8)(*P<u8>(dst) | (u8)bits);
                nm::bit_writer_bit() = (u16)(nm::bit_writer_bit() + avail);

                u32 mask_hi = 0;
                u32 mask_lo = 0;
                if (left > 0) {
                    s32 k = 0;
                    do {
                        mask_hi = (mask_hi << 1) | (mask_lo >> 31);
                        mask_lo = (mask_lo << 1) | 1U;
                        ++k;
                    } while ((s32)(s16)k < left);
                }
                high &= mask_hi;
                low &= mask_lo;
            }
            // Move on to the next byte when the current one is full.
            s32 bit_s16 = (s32)nm::ref<s16>(nm::addr::bit_writer_bit);
            if (bit_s16 >= 8) {
                u32 cur_byte = (u32)nm::ref<u16>(nm::addr::bit_writer_byte);
                nm::bit_writer_bit() = (u16)(bit_s16 - 8);
                nm::bit_writer_byte() = (s16)(cur_byte + 1U);
            }
        } while (left > 0);
    }

    // A partly filled byte counts toward the length.
    if (nm::ref<s16>(nm::addr::bit_writer_bit) != 0) {
        return (s32)nm::bit_writer_byte() + 1;
    }
    return (s32)nm::bit_writer_byte();
}

// func_800E58E0 (save_created_superstars_to_pak)
// Pack all 18 created superstars (four costumes each plus their move sets) into the pak
// buffer with checksums, then write the note to the Controller Pak on `channel`.
// Returns the PFS result.
s32 gea_save_created_superstars_to_pak(s32 channel) {
    s32 buf_at = nm::pak_buffer();
    s32 ms_at = buf_at + 0x1368;
    s32 ms_off = 0x1368;
    s32 off = 0;

    for (s32 i = 0; i < 0x12; ++i) {
        s32 ord = i + 0x54;
        s32 c_off = 0;
        for (s32 j = 0; j < 4; ++j, c_off += 0x44) {
            s32 rec = native::roster_record(ord, j);
            s32 pak_buf = nm::pak_buffer();
            native::hooks_pack_record(pak_buf + off + c_off, rec);
        }
        s32 ms = native::roster_moves(ord);
        off += 0x114;
        native::hooks_pack_moves(static_cast<s32>(nm::pak_buffer() + ms_off), ms);
        native::mem_store_save_checksum(P<void>(buf_at + 0x110), buf_at, 0x110);
        native::mem_store_save_checksum(P<void>(ms_at + 0xD8), ms_at, 0xD8);
        ms_off += 0xDC;
        buf_at += 0x114;
        ms_at += 0xDC;
    }

    s32 pak_buf = nm::pak_buffer();
    native::mem_store_save_checksum(P<void>(pak_buf + 0x22E0), pak_buf, 0x22E0);
    native::save_take_lock();
    s32 note_res = native::pmc_find_game_note(channel);
    nm::pfs_result() = note_res;
    if (note_res == 0) {
        nm::pfs_result() = native::save_write_to_pak();
    }
    native::save_release_lock();
    if (nm::pfs_result() == 0) {
        native::caw_sidecar_save(1);                    // [CAW-EXT S1]
        native::caw_sync_folders(1, true);
    }
    return static_cast<s32>(nm::pfs_result());
}

// func_8010AEDC (ai_plan_115_strike_man_going_over)
// AI plan 115: strike an opponent who is going over the ropes. Step 0 times the attack
// from the target's remaining animation frames, step 1 closes in and then presses B, step 2
// keeps pressing B while the strike situation lasts.
void gea_ai_plan_115_strike_man_going_over(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();

    // Step 0: only valid in target situation 0x29; set the wait counter.
    if (pstep == 0) {
        if (nm::view::AiRecordView(rec).target_situation() == 0x29) {
            u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
            u32 lv = static_cast<u32>(nm::view::AiRecordView(rec).level_values());
            s32 frames_left = (s32)nm::view::WrestlerView(tgt).anim_frames_left();
            s32 lv4 = (s32)nm::view::LevelMetricRecView(lv).w4();
            s32 next = nm::view::AiRecordView(rec).plan_step() + 1;
            nm::view::AiRecordView(rec).plan_step() = next;
            nm::view::AiRecordView(rec).step_counter() = (frames_left - 6) - lv4;
        } else {
            native::ai_set_plan(0);
        }
        return;
    }
    // Step 1: wait, walking toward the target if still far away, then strike.
    if (pstep == 1) {
        s32 cnt = nm::view::AiRecordView(rec).step_counter() - 1;
        nm::view::AiRecordView(rec).step_counter() = cnt;
        if (cnt < 0) {
            nm::view::AiRecordView(rec).buttons_held() = 0x4000;
            s32 next = nm::view::AiRecordView(rec).plan_step() + 1;
            nm::view::AiRecordView(rec).plan_step() = next;
        } else if (nm::f64_130_27() < (f64)nm::view::AiRecordView(rec).target_distance()) {
            s32 btn = native::ctrl_ai_dpad_toward_target();
            nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (s16)btn;
        }
        return;
    }
    // Step 2: follow up while the situation holds, else drop the plan.
    if (pstep == 2) {
        if (nm::view::AiRecordView(rec).own_situation() == 8) {
            u32 man = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if (nm::view::WrestlerView(man).state() == 0x22) {
                nm::view::AiRecordView(rec).buttons_held() = 0x4000;
            }
        } else {
            native::ai_set_plan(0);
        }
        return;
    }
}

// func_8012A114 (start_double_team_join)
// Start joining a double-team move: choose the joining position relative to the target
// (front, back or side, from the grab flags), then set up a 10-frame slide and turn to it.
void gea_start_double_team_join(P<void> step, s32 turn) {
    u32 s = step.a;
    s32 delta = turn;

    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    nm::view::WrestlerView(man).landing_x() = 0.0f;    nm::view::WrestlerView(man).landing_y() = 0.0f;    nm::view::WrestlerView(man).landing_z() = 0.0f;
    // Offset and heading for each kind of join.
    s32 gflags = nm::view::WrestlerView(man).grab_flags();
    if (gflags & 0x1000) {
        nm::view::WrestlerView(man).landing_z() = (gflags & 8) ? 100.0f : 80.0f;
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        if (nm::view::WrestlerView(cur).grab_flags() & 0x8000) {
            delta = 0x6AB;
            nm::view::WrestlerView(cur).landing_x() = -50.0f;
        } else {
            delta = 0x955;
            nm::view::WrestlerView(cur).landing_x() = 50.0f;
        }
        man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    }
    if (nm::view::WrestlerView(man).grab_flags() & 0x2000) {
        nm::view::WrestlerView(man).landing_z() = -80.0f;
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        if (nm::view::WrestlerView(cur).grab_flags() & 0x8000) {
            delta = -0x155;
            nm::view::WrestlerView(cur).landing_x() = 50.0f;
        } else {
            delta = 0x155;
            nm::view::WrestlerView(cur).landing_x() = -50.0f;
        }
        man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    }
    if (nm::view::WrestlerView(man).grab_flags() & 0x4000) {
        nm::view::WrestlerView(man).landing_x() = 0.0f;        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        if (!(nm::view::WrestlerView(cur).grab_flags() & 0x80)) {
            delta = 0x800;
            nm::view::WrestlerView(cur).landing_z() = 80.0f;
        } else {
            delta = 0;
            nm::view::WrestlerView(cur).landing_z() = -80.0f;
        }
    }

    // Target heading and world position of the join spot.
    s32 join_h = native::math_add_angles(nm::view::WrestlerView(nm::view::StepContextView(s).target_record()).facing(), delta);
    nm::view::WrestlerView(nm::view::StepContextView(s).his_record()).join_heading() = join_h;

    u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(s).target_record()).a);
    const nm::Vec3f tgt_body = native::math_read_vec3(tgt + 0x120u);
    const nm::Vec3f his_landing = native::math_read_vec3(static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a) + 0x2A0u);
    nm::Vec3f target{0.0f, 0.0f, 0.0f};
    native::math_rotate_offset_xz_native(&tgt_body, his_landing, nm::view::WrestlerView(tgt).facing(), target);
    target.y = nm::view::WrestlerView(nm::view::StepContextView(s).his_record()).body_y();

    // Slide vector and per-frame turn toward the join heading.
    u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    native::awa_set_slide_vector_vec(P<void>(cur), native::math_read_vec3(cur + 0x120u), target, 0xA);
    native::wh_snap_position_to_body((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a));

    u32 cur2 = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    s32 diff = native::math_angle_difference(nm::view::WrestlerView(cur2).join_heading(), nm::view::WrestlerView(cur2).facing());
    nm::view::WrestlerView(nm::view::StepContextView(s).his_record()).slide_turn() = diff / 10;
    nm::view::WrestlerView(nm::view::StepContextView(s).his_record()).flight_frames() = 0;
}

// func_800DBE60 (draw_name_box_text)
// Draw a name box's text texture, aligned by the box's align value and using its palette.
// Boxes with palette -1 are skipped.
void gea_draw_name_box_text_dl(u32& dl, P<void> box) {
    u32 b = box.a;
    if (nm::view::NameBoxView(b).palette() == -1) {
        return;
    }

    // Texture and palette setup commands.
    u32 g = dl;
    u32 tex = nm::view::NameBoxView(b).texture();
    s32 align = (s32)nm::view::NameBoxView(b).align();
    f64 half = nm::f64_0p5_19();
    u32 pal = (u32)*P<s32>(nm::addr::name_box_palettes + (u32)((s32)nm::view::NameBoxView(b).palette() * 4));

    nm::view::GfxView(g)[0].w0() = (s32)0xFC5196A3;
    nm::view::GfxView(g)[0].w1() = 0x112CFE7F;
    nm::view::GfxView(g)[1].w0() = (s32)0xE200001C;
    nm::view::GfxView(g)[1].w1() = 0x0F0A7008;
    nm::view::GfxView(g)[2].w0() = (s32)0xE3000A01;
    nm::view::GfxView(g)[2].w1() = 0;
    nm::view::GfxView(g)[3].w0() = (s32)0xFD100000;
    nm::view::GfxView(g)[3].w1() = (s32)(pal - 0x80000000U);
    nm::view::GfxView(g)[4].w0() = (s32)0xE8000000;
    nm::view::GfxView(g)[4].w1() = 0;
    nm::view::GfxView(g)[5].w0() = (s32)0xF5000100;
    nm::view::GfxView(g)[5].w1() = 0x07000000;
    nm::view::GfxView(g)[6].w0() = (s32)0xE6000000;
    nm::view::GfxView(g)[6].w1() = 0;
    nm::view::GfxView(g)[7].w0() = (s32)0xF0000000;
    nm::view::GfxView(g)[7].w1() = 0x0703C000;
    nm::view::GfxView(g)[8].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[8].w1() = 0;
    nm::view::GfxView(g)[9].w0() = (s32)0xFA000000;
    nm::view::GfxView(g)[9].w1() = 0xFF;
    nm::view::GfxView(g)[10].w0() = (s32)0xFB000000;
    nm::view::GfxView(g)[10].w1() = -1;
    nm::view::GfxView(g)[11].w0() = (s32)0xE3001201;
    nm::view::GfxView(g)[11].w1() = 0;
    nm::view::GfxView(g)[12].w0() = (s32)0xE3000C00;
    nm::view::GfxView(g)[12].w1() = 0;
    g += 0x68u;

    // Draw the text picture in tiles at the aligned position.
    u32 pic = (u32)static_cast<s32>(P<void>(nm::view::TextTextureView(tex).picture()).a);
    s32 pitch = (s32)nm::view::TextTextureView(tex).pitch();
    s32 h = (s32)nm::view::TextTextureView(tex).height();
    s32 w = (s32)nm::view::TextTextureView(tex).width();
    f32 draw_x = (f32)nm::view::NameBoxView(b).x() - ((f32)w * (f32)((f64)align * half));
    f32 draw_y = (f32)nm::view::NameBoxView(b).y();

    native::rom_draw_picture_tiled_dl(g, (s32)(pic - 0x80000000U), 2, 0, static_cast<u32>(pitch), 0x40, 0x20, 0, 0, w, h, draw_x, draw_y);

    // Restore render state.
    nm::view::GfxView(g)[0].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = (s32)0xE3000C00;
    nm::view::GfxView(g)[1].w1() = 0x80000;
    nm::view::GfxView(g)[2].w0() = (s32)0xE3001201;
    nm::view::GfxView(g)[2].w1() = 0x2000;
    dl = g + 0x18u;
}

void gea_draw_name_box_text(P<P<void>> display_list, P<void> box) {
    if (nm::view::NameBoxView(box.a).palette() == -1) {
        return;
    }
    u32 dl = *P<u32>(display_list.a);
    gea_draw_name_box_text_dl(dl, box);
    *P<u32>(display_list.a) = dl;
}

// func_800E0454 (set_ci_texture_for_tiles)
// Emit the commands that load a palette and select a colour-indexed texture (4-bit or 8-bit)
// for subsequent tiled drawing.
void gea_set_ci_texture_for_tiles(P<P<s32>> display_list, s32 is_8bit, s32 image_width, s32 tile_width, s32 pixels, s32 palette) {
    u32 g = *P<u32>(display_list.a);

    nm::view::GfxView(g)[0].w0() = (s32)0xFD100000;
    nm::view::GfxView(g)[0].w1() = (s32)((u32)palette - 0x80000000U);
    nm::view::GfxView(g)[1].w0() = (s32)0xE8000000;
    nm::view::GfxView(g)[1].w1() = 0;
    nm::view::GfxView(g)[2].w0() = (s32)0xF5000100;
    nm::view::GfxView(g)[2].w1() = 0x07000000;
    nm::view::GfxView(g)[3].w0() = (s32)0xE6000000;
    nm::view::GfxView(g)[3].w1() = 0;
    nm::view::GfxView(g)[4].w0() = (s32)0xF0000000;
    nm::view::GfxView(g)[4].w1() = (is_8bit != 0) ? 0x073FC000 : 0x0703C000;
    nm::view::GfxView(g)[5].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[5].w1() = 0;

    if (is_8bit != 0) {
        s32 tile_w0 = ((((tile_width + 7) >> 3) & 0x1FF) << 9) | (s32)0xF5480000;
        nm::view::GfxView(g)[6].w0() = (s32)(((image_width - 1) & 0xFFF) | (s32)0xFD480000);
        nm::view::GfxView(g)[6].w1() = (s32)((u32)pixels - 0x80000000U);
        nm::view::GfxView(g)[7].w0() = tile_w0;
        nm::view::GfxView(g)[7].w1() = 0x07000000;
        nm::view::GfxView(g)[8].w0() = tile_w0;
        nm::view::GfxView(g)[8].w1() = 0;
    } else {
        nm::view::GfxView(g)[6].w0() = (s32)(((image_width - 1) & 0xFFF) | (s32)0xFD400000);
        nm::view::GfxView(g)[6].w1() = (s32)((u32)pixels - 0x80000000U);
        nm::view::GfxView(g)[7].w0() = (s32)0xF5400000;
        nm::view::GfxView(g)[7].w1() = 0x07000000;
        nm::view::GfxView(g)[8].w0() = (s32)0xF5400000;
        nm::view::GfxView(g)[8].w1() = 0;
    }
    *P<u32>(display_list.a) = g + 0x48;
}

u16 movex_slot_walk(s32 slot, s32 dir);

// func_80130690 (pick_walk_file)
// Choose the walking animation file for a wrestler heading toward `heading`: a weapon-carry
// set when holding a weapon, a limping set when the hurt body part is low on health, else the
// set for his movement style. The file within the set depends on how far he must turn.
s32 gea_pick_walk_file(s32 wrestler, s32 style_fallback, s32 heading) {
    u32 man = (u32)wrestler;
    s32 style = native::hfs_movement_style(wrestler, style_fallback);
    s32 base_file;
    bool normal_walk = false;

    if (nm::view::WrestlerView(man).held_flags() & 1U) {
        s32 wkind = native::pmc_held_weapon_kind(P<void>((u32)wrestler));
        base_file = (wkind * 7) + 0x306D;
    } else {
        f32 hp = native::wh_body_part_health(wrestler, (s32)nm::view::WrestlerView(man).hurt_part());
        if ((f64)hp < nm::f64_15_6()) {
            base_file = ((s32)nm::view::WrestlerView(man).hurt_part() * 6) + 0x2E15;
        } else {
            base_file = (style * 6) + 0x2DE8;
            normal_walk = true;
        }
    }

    s32 turn = native::math_angle_difference(nm::view::WrestlerView(man).facing(), heading);
    s32 dir = 0;
    if (native::math_iabs(turn) >= 0x155) {
        dir = 3;
        if (native::math_iabs(turn) < 0x6AB) {
            if (turn < 0) {
                dir = (native::math_iabs(turn) < 0x38E) ? 1 : 2;
            } else {
                dir = (native::math_iabs(turn) < 0x38E) ? 5 : 4;
            }
        }
    }
    if (normal_walk) {
        const s32 slot = static_cast<s32>(nm::view::WrestlerView(man).slot());
        if (const u16 custom_wf = native::movex_slot_walk(slot, dir)) {
            return static_cast<s32>(custom_wf);
        }
    }
    return base_file + dir;
}

// func_80137B6C (move_hold_pair_toward_ropes)
// While a hold is applied in the ring, drag both wrestlers 2.5 units per call toward the
// nearest ropes and let d-pad left/right rotate the pair around the holder.
void gea_move_hold_pair_toward_ropes(P<void> held, P<void> holder, s32 buttons) {
    u32 hd = held.a;
    u32 hr = holder.a;

    if (!(nm::view::WrestlerView(hr).area_bits() & 1U)) {
        return;
    }

    // Nearest ring side from the held wrestler's position, and the drag vector toward it.
    f32 ax = native::misc_abs_float(nm::view::WrestlerView(hd).x());
    f32 az = native::misc_abs_float(nm::view::WrestlerView(hd).z());
    s32 side;
    if (az <= ax) {
        side = (nm::view::WrestlerView(hd).x() < 0.0f) ? 3 : 1;
    } else {
        side = (nm::view::WrestlerView(hd).z() < 0.0f) ? 2 : 0;
    }

    nm::Vec3f delta{0.0f, 0.0f, 0.0f};
    if (side == 0) {
        delta.z = 2.5f;
    } else if (side == 1) {
        delta.x = 2.5f;
    } else if (side == 2) {
        delta.z = -2.5f;
    } else if (side == 3) {
        delta.x = -2.5f;
    }

    native::qcs_move_wrestler_by_vec((s32)hd, delta);
    native::qcs_move_wrestler_by_vec((s32)hr, delta);

    // Optional rotation of the pair; the held wrestler is re-placed around the holder.
    s32 turn = (buttons & 0x100) ? 0xB : 0;
    if (buttons & 0x200) {
        turn = -0xB;
    }
    if (turn != 0) {
        nm::view::WrestlerView(hd).facing() = native::math_add_angles(nm::view::WrestlerView(hd).facing(), turn);
        nm::view::WrestlerView(hr).facing() = native::math_add_angles(nm::view::WrestlerView(hr).facing(), turn);
        const nm::Vec3f hr_pos = native::math_read_vec3(hr + 0xFCu);
        const nm::Vec3f hd_pos = native::math_read_vec3(hd + 0xFCu);
        const nm::Vec3f diff = native::math_vec3_sub_native(hr_pos, hd_pos);
        nm::Vec3f rot{0.0f, nm::view::WrestlerView(hd).y(), 0.0f};
        native::math_rotate_offset_xz_native(&hr_pos, diff, turn, rot);
        delta = native::math_vec3_sub_native(hd_pos, rot);
        native::qcs_move_wrestler_by_vec((s32)hd, delta);
    }
}

// func_8013E9C4 (try_r_button_action)
// Handle the R button for a free wrestler: step off the apron, use a held weapon, pick up or
// interact with a downed opponent in reach, or fall back to state 0x4C. Returns 1 when a
// state change was made, 0 when R is not held or he is on the cage.
s32 gea_try_r_button_action(P<void> step) {
    u32 s = step.a;
    if (!(nm::view::StepContextView(s).controls_held() & 0x10U)) {
        return 0;
    }

    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    u16 area = nm::view::WrestlerView(man).area_bits();
    if (area & 0x400U) {
        return 0;
    }
    if (area & 2U) {
        native::wh_change_state((s32)man, 9);
        return 1;
    }
    if (nm::view::WrestlerView(man).held_flags() & 1U) {
        native::wh_change_state((s32)man, 0x8B);
        return 1;
    }

    // Opponent-dependent actions: paired states when in reach and the target's posture allows.
    u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(s).target_record()).a);
    const bool hiac_blocked = native::hiac_is_active() && !native::hiac_same_plane(
        static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(man).slot())),
        static_cast<s32>(static_cast<s16>(nm::view::WrestlerView(tgt).slot())));
    u16 tflags = nm::view::WrestlerView(tgt).flags_80();
    if (!hiac_blocked && (tflags & 8U) && !(tflags & 1U) && (area & nm::view::WrestlerView(tgt).area_bits() & 0x3C5U)) {
        if (native::agm_within_reach((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), (s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).target_record()).a), 100.0f, 0, 0) != 0) {
            native::awa_set_pair_states((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), 0x38, (s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).target_record()).a), 0x39);
            return 1;
        }
    }

    man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    if (!hiac_blocked && (nm::view::WrestlerView(man).area_bits() & nm::view::WrestlerView(tgt).area_bits() & 1U)) {
        u8 posture = nm::view::WrestlerView(tgt).posture();
        if ((posture & 1U) && !(posture & 2U) && ((f64)nm::view::WrestlerView(man).target_distance() < nm::f64_120_8())) {
            native::awa_set_pair_states((s32)man, 0x3A, (s32)tgt, 0x3B);
            return 1;
        }
        if (nm::view::WrestlerView(tgt).posture() & 8U) {
            man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
            if ((f64)nm::view::WrestlerView(man).target_distance() < nm::f64_120_9()) {
                native::awa_set_pair_states((s32)man, 0x40, (s32)tgt, 0x41);
                return 1;
            }
        } else {
            man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        }
    }
    native::wh_change_state((s32)man, 0x4C);
    return 1;
}

// func_80144CC4 (measure_big_font_glyphs)
// Measure the left and right blank margins of each 24x24 glyph in the big font picture
// (22 rows of 5 glyphs); empty glyphs get default margins.
void gea_measure_big_font_glyphs(P<s32> picture) {
    s32 pix_base = *P<s32>(picture.a) + 8;
    u32 row_off = 0;

    for (s32 i = 0; i < 0x16; ++i, row_off += 0x28) {
        s32 half_i = i / 2;
        s32 even_i = half_i * 2;
        s32 base_y = (even_i + half_i) * 8;
        for (s32 j = 0; j < 5; ++j) {
            u32 dst = nm::addr::big_font_glyph_margins + row_off + (u32)(j * 8);
            s32 min_x = 0x18;
            s32 max_x = -1;
            s32 base_x = (((i - even_i) * 5) + j) * 0x18;
            for (s32 k = 0; k < 0x18; ++k) {
                for (s32 x = 0; x < 0x18; ++x) {
                    s32 px = static_cast<s32>(native::misc_get_4bit_pixel(pix_base, base_x + x, base_y + k));
                    if ((px & 0xFF) != 1) {
                        if (x < min_x) min_x = x;
                        if (max_x < x) max_x = x;
                    }
                }
            }
            if (max_x < min_x) {
                min_x = 7;
                max_x = 0x10;
            }
            nm::view::Span2iView(dst).end() = 0x17 - max_x;
            nm::view::Span2iView(dst).start() = min_x;
        }
    }
}

// func_801466BC (rebuild_scroll_list_cursor_row)
// Rebuild the widget for the scroll list's cursor row: ask the list's row builder to fill
// it, record whether the row is locked, and reposition and show the widget.
void gea_rebuild_scroll_list_cursor_row(void) {
    native::caw_list_fix_items();                                              // [CAW-EXT G2]
    s32 cur = nm::scroll_list_cursor();
    s32 top = nm::scroll_list_top();
    s32 rows = nm::scroll_list_rows();
    s32 ring = nm::scroll_list_ring_offset();
    s32 rel = cur - top;
    s32 rem = rows - ring;
    s32 widget = (rel < (rem + 1)) ? (rel + ring) : ((rel - 1) - rem);

    f32 pos_x = 0.0f;
    f32 pos_y = 0.0f;
    native::gwm_widget_get_pos(2, widget, &pos_x, &pos_y, 0);

    pos_x = (f32)nm::scroll_list_x();
    u32 builder = nm::ref<u32>(nm::addr::scroll_list_row_builder);
    s32 lock = native::dispatch_scroll_list_row_builder(builder, widget, nm::scroll_list_cursor(), nm::scroll_list_row_builder_arg());

    *P<s8>(nm::addr::scroll_list_row_locks + (u32)widget) = (s8)lock;
    s32 ix = LIFT_TRUNC_W_S(pos_x);
    s32 iy = LIFT_TRUNC_W_S(pos_y);
    native::gwm_menu_widget_command(2, widget, 4, ix, iy, 1);

    s32 lock_u8 = (s32)*P<u8>(nm::addr::scroll_list_row_locks + (u32)widget);
    native::gwm_menu_widget_command(2, widget, 0x23, 1, lock_u8, 1);
    native::gwm_menu_widget_command(2, widget, 1, 0x8005, 0, 1);
}

// func_800196F0 (find_key_colours_in_palette)
// Scan the 16 palette entries starting at arg1 + 0x10 for the two key colours (one pass per
// colour mask). For each, records the strongest match in `best` and the paired colour 0x20
// bytes earlier in `pairs`, with a fallback when no close match exists. Returns a bit mask
// of which key colours were found.
s32 gea_find_key_colours_in_palette_native(s32 palette, s32 arg1, u16 pairs[2], u16 best[2]) {
    u16 fallback_val[2];
    u16 fallback_pair[2];
    u32 mask_at = nm::addr::key_colour_masks;
    s32 found_mask = 0;

    for (u32 i = 0; i < 2U; ++i) {
        fallback_val[i] = 0xFFU;
        fallback_pair[i] = 0U;
        s32 idx = arg1 + 0x10;
        s32 end_idx = (idx & 0xFF) + 0x10;
        s32 cur = idx & 0xFF;
        do {
            u32 entry_addr = (u32)palette + (u32)(cur * 2);
            u32 col = (u32)*P<u16>(entry_addr);
            u32 mask = (u32)*P<u16>(mask_at);
            if (!(col & ~mask) && col >= 2U) {
                s32 shifted = (s32)(mask & col) >> (*P<u8>(nm::addr::key_colour_shifts + i) & 31);
                u32 val = (u32)shifted & 0xFFFFU;
                found_mask |= 1 << (i & 31);
                if (val < 0x10U) {
                    if ((u32)best[i] < col) {
                        best[i] = (u16)col;
                        pairs[i] = *P<u16>(entry_addr - 0x20U);
                    }
                } else if (val < (u32)fallback_val[i]) {
                    fallback_val[i] = (u16)shifted;
                    fallback_pair[i] = *P<u16>(entry_addr - 0x20U);
                }
            }
            ++idx;
            cur = idx & 0xFF;
        } while (cur < end_idx);

        if (best[i] == 0U) {
            pairs[i] = fallback_pair[i];
        }
        mask_at += 2;
    }
    return found_mask & 0xFF;
}

s32 gea_find_key_colours_in_palette(s32 palette, s32 arg1, P<u16> pairs, P<u16> best) {
    u16 pairs_host[2] = { *P<u16>(pairs.a), *P<u16>(pairs.a + 2U) };
    u16 best_host[2] = { *P<u16>(best.a), *P<u16>(best.a + 2U) };
    s32 found = gea_find_key_colours_in_palette_native(palette, arg1, pairs_host, best_host);
    *P<u16>(pairs.a) = pairs_host[0];
    *P<u16>(pairs.a + 2U) = pairs_host[1];
    *P<u16>(best.a) = best_host[0];
    *P<u16>(best.a + 2U) = best_host[1];
    return found;
}

// func_8002CD88 (n_al_load_param)
// Audio voice parameter loader (n_alLoadParam). param 4 restarts the voice on its current
// wave table; param 5 installs a new wave table: sets the sample source and, for ADPCM
// (type 0) or raw (type 1) data, the code book size and loop start/end/count.
void gea_n_al_load_param(P<void> filter, s32 param_id, P<s32> param) {
    u32 f = filter.a;
    // Param 4: restart playback from the table's base.
    if (param_id == 4) {
        u32 tbl = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
        nm::view::NPVoiceView(f).last_sample() = 0;
        nm::view::NPVoiceView(f).first() = 1;
        nm::view::NPVoiceView(f).sample() = 0;
        if (tbl != 0) {
            u32 tbl2 = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
            nm::view::NPVoiceView(f).mem_in() = nm::view::ALWaveTableView(tbl).base();
            u8 type = nm::view::ALWaveTableView(tbl2).type();
            if (type == 0 || type == 1) {
                u32 loop = nm::view::ALWaveTableView(tbl2).loop_u32();
                if (loop != 0) {
                    nm::view::NPVoiceView(f).loop_count() = nm::view::ALADPCMloopView(loop).count();
                }
            }
        }
        return;
    }

    // Param 5: new wave table; take over its loop points, or clear them when it has none.
    if (param_id == 5) {
        *P<u32>(f + nm::field::NPVoice::table) = param.a;
        s32 base = *P<s32>(param.a);
        u32 tbl = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
        nm::view::NPVoiceView(f).sample() = 0;
        nm::view::NPVoiceView(f).mem_in() = base;
        u8 type = nm::view::ALWaveTableView(tbl).type();
        if (type == 0) {
            s32 len = nm::view::ALWaveTableView(tbl).len();
            nm::view::ALWaveTableView(tbl).len() = (len / 9) * 9;
            u32 book = *P<u32>(*P<u32>(f + nm::field::NPVoice::table) + 0x10);
            s32 order = nm::view::Span2iView(book).start();
            s32 npred = nm::view::Span2iView(book).end();
            u32 tbl4 = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
            nm::view::NPVoiceView(f).book_size() = order * (npred * 2) * 8;
            u32 loop = nm::view::ALWaveTableView(tbl4).loop_u32();
            if (loop != 0) {
                u32 tbl5 = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
                nm::view::NPVoiceView(f).loop_start() = nm::view::ALADPCMloopView(loop).start();
                u32 tbl6 = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
                nm::view::NPVoiceView(f).loop_end() = nm::view::ALADPCMloopView(nm::view::ALWaveTableView(tbl5).loop_u32()).end();
                u32 tbl7 = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
                nm::view::NPVoiceView(f).loop_count() = nm::view::ALADPCMloopView(nm::view::ALWaveTableView(tbl6).loop_u32()).count();
                native::gta_al_copy((s32)(nm::view::ALWaveTableView(tbl7).loop_u32() + 0xC), P<u8>(static_cast<s32>(P<void>(nm::view::NPVoiceView(f).loop_state()).a)), 0x20);
                return;
            }
        } else if (type == 1) {
            u32 loop = static_cast<u32>(P<void>(nm::view::ALWaveTableView(tbl).loop()).a);
            if (loop != 0) {
                u32 tbl2 = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
                nm::view::NPVoiceView(f).loop_start() = nm::view::ALADPCMloopView(loop).start();
                u32 tbl3 = static_cast<u32>(P<void>(nm::view::NPVoiceView(f).table()).a);
                nm::view::NPVoiceView(f).loop_end() = *P<s32>(nm::view::ALWaveTableView(tbl2).loop_u32() + 0x4);
                nm::view::NPVoiceView(f).loop_count() = nm::view::ALADPCMloopView(nm::view::ALWaveTableView(tbl3).loop_u32()).count();
                return;
            }
        } else {
            return;
        }
        nm::view::NPVoiceView(f).loop_count() = 0;
        nm::view::NPVoiceView(f).loop_end() = 0;
        nm::view::NPVoiceView(f).loop_start() = 0;
    }
}

// func_800FD828 (ai_choose_for_second_man)
// AI choice for a tag team's second man while standing free: retarget onto his partner's
// opponent when the current target is far away, and when outside the ring pick the plan for
// walking back (0x47 or 0x48 depending on his side and position).
void gea_ai_choose_for_second_man(void) {
    u32 man = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if (nm::view::WrestlerView(man).state() != 1) {
        return;
    }
    if (nm::view::WrestlerView(man).control_flags() & 1U) {
        s32 tslot = nm::view::WrestlerView(man).target_slot();
        s32 pslot = nm::view::WrestlerView(man).partner_slot_c();
        if (tslot != pslot) {
            u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
            if (nm::f64_200_13() < (f64)nm::view::AiRecordView(rec).target_distance()) {
                nm::view::WrestlerView(man).target_slot() = pslot;
                return;
            }
        }
    }

    u32 man2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
    s32 area_bit2 = (s32)(nm::view::WrestlerView(man2).area_bits() & 4U);
    if (area_bit2 != 0) {
        if (nm::f64_530_4() <= (f64)nm::ai_own_z()) {
            native::ai_set_plan(0x47);
        } else {
            s32 slot = (s32)nm::view::WrestlerView(man2).slot();
            u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
            s32 below2 = ((s32)nm::view::AiRecordView(rec).own_vector_quadrant() < 2) ? 1 : 0;
            if (slot == 2) {
                if (below2 != 0) {
                    native::ai_set_plan(0x48);
                }
            } else {
                if (below2 == 0) {
                    native::ai_set_plan(0x48);
                }
            }
        }
    }
}

// func_801211D4 (draw_row_kind_34)
// Draw menu row kind 34: up to four card match entries starting at the row's label index,
// plus a scroll bar when the row has five or more entries. Advances the display-list cursor.
void gea_draw_row_kind_34(P<s32> display_list, P<void> row) {
    u32 r = row.a;
    u32 label_idx = (u32)nm::view::MenuRowView(r).label_index();

    for (s32 i = 0; i < 4; ++i) {
        u32 idx = label_idx + (u32)i;
        s32 in_use = (s32)nm::view::PresetRecordView(nm::addr::card_entries + idx * 0x22u).superstar(0);
        if (in_use != 0) {
            native::htm_draw_card_match_entry((s32)display_list.a, (s32)r, (s32)idx);
        }
    }

    u32 kd = (u32)nm::view::MenuRowView(r).kind_data();
    if (kd >= 5U) {
        u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
        s32 x0 = (s32)nm::view::RowStylePointView(pts)[12].x();
        pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
        s32 x1 = (s32)nm::view::RowStylePointView(pts)[13].x();
        pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
        s32 py = (s32)nm::view::RowStylePointView(pts)[12].y();
        s32 y0 = py - 0x26;
        s32 y1 = py + 0x72;
        u32 kd2 = (u32)nm::view::MenuRowView(r).kind_data();
        u32 dl = static_cast<u32>(*P<s32>(display_list.a));
        native::rom_draw_scroll_bar_dl(dl, (s32)label_idx, 4, (s32)kd2, x0, x1, y0, y1);
        *P<s32>(display_list.a) = static_cast<s32>(dl);
    }
}

// func_801392F0 (init_card_page)
// Set up the card page. With a saved card preset, select its first match, disable the
// editing rows and show the play buttons; otherwise lay out the empty card rows for editing.
// Returns the row mask 0xF.
s32 gea_init_card_page(void) {
    // Clear the card state and load the presets from the save.
    nm::card_current_match() = 0;
    nm::card() = 0;
    nm::card_mode() = 0u;
    for (s32 k = 0; k <= 0xE; ++k) {
        *P<s8>(nm::addr::card_match_filled_14 - (u32)k) = 0;
    }

    nm::state::zero_presets(15u);
    native::tfs_load_presets_from_save((s32)nm::addr::card_presets);

    u32 rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::card_screen).rows()).a);
    // Existing preset: view mode with only row 6 active.
    if (*P<u8>(nm::addr::card_presets + (u32)((s32)nm::card() * 0x36)) != 0) {
        nm::view::MenuScreenView(nm::addr::card_screen).moving() = 2;
        native::chs_select_card_match(-2);
        u32 fl = rows + 0x4A;
        for (s32 i = 0; i < 9; ++i, fl += 0x88) {
            if (i != 6) {
                *P<u16>(fl) = (u16)(*P<u16>(fl) | 1U);
            }
        }
        s32 set = (nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(static_cast<s32>(nm::card_current_match()) * 0x22)).kind() != 0) ? 0x102 : 0x101;
        native::tfs_set_button_row_labels(set);
        u32 rows3 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::card_screen).rows()).a);
        u32 row6 = rows3 + 6 * 0x88;
        u16 fl6 = nm::view::MenuRowView(row6).flags();
        nm::view::MenuRowView(row6).choice() = 0;
        nm::card_current_match() = 0;
        nm::view::MenuRowView(row6).alpha() = (s8)0xFF;
        nm::menu_sound() = 0x401;
        nm::view::MenuRowView(row6).flags() = (u16)(fl6 & 0xFFF0U);
        nm::card_page_cursor() = 9;
    } else {
        // No preset: editing layout with the three button rows on the upper layer.
        native::pmc_place_card_rows(0);
        u32 rows2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::card_screen).rows()).a);
        u32 r_at = rows2 + 0x330;
        u32 fl_at = rows2 + 0x37A;
        for (s32 i = 6; i < 9; ++i, r_at += 0x88, fl_at += 0x88) {
            native::mn_set_row_layer((s32)r_at, 1);
            *P<u16>(fl_at) = (u16)(*P<u16>(fl_at) | 2U);
        }
        native::tfs_set_button_row_labels(0x104);
        nm::card_page_cursor() = 0;
    }
    nm::card_page_set_up() = 1;
    return 0xF;
}

// func_801404F4 (init_widget_root)
// Create the root widget sprite: allocate its three vertices, reset its transform (position
// -10,-10, scale 1), build its matrix, zero the vertices and write its display list.
void gea_init_widget_root(void) {

    // Reset the root's display list and transform state.
    auto root = nm::view::WidgetView(nm::addr::widget_root_sprite);
    u32 dl = nm::ref<u32>(nm::addr::widget_root_display_list);
    root.mode() = (s8)0x80;
    nm::view::GfxView(dl).w0() = (s32)0xDF000000;
    nm::view::GfxView(dl).w1() = 0;
    nm::widget_root_vertex_count() = 3;

    s32 blk = static_cast<s32>(native::mem_heap_alloc(0x30).a);
    root.angle() = 0.0f;
    root.x() = -10.0f;
    root.y() = -10.0f;
    root.scale_y() = 1.0f;
    nm::widget_root_vertices() = blk;
    nm::widget_root_made() = 1;
    root.scale_x() = 1.0f;

    // Root matrix = widget matrix x base matrix.
    f32 m[4][4];
    native::chs_make_widget_matrix_native(m, -10.0f, -10.0f, 0.0f, 1.0f, 1.0f);
    native::math_mtx_mul_f_to_rdram(m, nm::addr::widget_base_matrix, nm::addr::widget_root_matrix);

    // Zero the three vertices and write the sprite's draw commands.
    for (s32 i = 0; i < 3; ++i) {
        u32 v = static_cast<u32>(nm::view::WidgetView(nm::addr::widget_root_sprite).vertices()) + (u32)(i * 0x10);
        nm::view::VertexView(v).x() = 0;
        nm::view::VertexView(v).y() = 0;
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).flag() = 0;
        nm::view::VertexView(v).s() = 0;
        nm::view::VertexView(v).t() = 0;
        nm::view::VertexView(v).r() = 0;
        nm::view::VertexView(v).g() = 0;
        nm::view::VertexView(v).b() = 0;
        nm::view::VertexView(v).a_() = 0;
    }

    u32 g = static_cast<u32>(P<void>(nm::view::WidgetView(nm::addr::widget_root_sprite).display_list()).a);
    nm::view::GfxView(g)[0].w0() = (s32)0xE3000A01;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = (s32)0xFCFFFFFF;
    nm::view::GfxView(g)[1].w1() = (s32)0xFFFE793C;
    nm::view::GfxView(g)[2].w0() = (s32)0xE200001C;
    nm::view::GfxView(g)[2].w1() = 0x504240;
    nm::view::GfxView(g)[3].w0() = 0x01003006;
    nm::view::GfxView(g)[3].w1() = native::os_virtual_to_physical(nm::view::WidgetView(nm::addr::widget_root_sprite).vertices());
    nm::view::GfxView(g)[4].w0() = 0x05000204;
    nm::view::GfxView(g)[4].w1() = 0;
    nm::view::GfxView(g)[5].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[5].w1() = 0;
    nm::view::GfxView(g)[6].w0() = (s32)0xDF000000;
    nm::view::GfxView(g)[6].w1() = 0;
    nm::view::WidgetView(nm::addr::widget_root_sprite).mode() = 0;
}

// func_8001EB18 (build_arena_light_flares)
// Build the twelve arena light flare objects: one bone and textured part each, drawn far back
// with their own render mode, their vertices flattened (z moved into y) and hidden until used.
// The original top height of each flare is saved for later animation.
void gea_build_arena_light_flares(void) {
    u32 bone = nm::addr::arena_light_flare_bones;
    u32 part = nm::addr::arena_light_flare_parts;
    u32 h_at = nm::addr::arena_light_flare_heights;
    s32 obj_id = 0x07A7;
    nm::arena_light_flares_built() = 1;

    // Per flare: bone, part, picture, render commands and vertex flattening.
    for (u32 light = 0; light < 0xCU; ++light, bone += 0xDC, part += 0x34, h_at += 4, ++obj_id) {
        native::misc_set_up_bone((s32)bone, (s32)part, 5, 0, 0, 0);
        native::brc_set_up_bone_part((s32)bone, (s32)part, 0, (s32)(s16)obj_id, 0, 0, 0);
        s32 pic = (s32)*P<u16>(nm::addr::arena_flare_pictures + (light * 2U));
        native::misc_set_part_picture((s32)part, (s32)(s16)(pic + 1), (s32)(s16)pic);

        u32 g = static_cast<u32>(nm::view::ModelPartView(part).commands());
        nm::view::GfxView(g)[0].w0() = (s32)0xE200001C;
        nm::view::GfxView(g)[0].w1() = 0x504240;
        nm::view::GfxView(g)[1].w0() = (s32)0xE3000A01;
        nm::view::GfxView(g)[1].w1() = 0;
        nm::view::GfxView(g)[2].w0() = (s32)0xDE000000;
        nm::view::GfxView(g)[2].w1() = 0x50878;

        u32 dobj = static_cast<u32>(P<void>(nm::view::BoneView(bone).draw_object()).a);
        nm::view::BoneView(dobj).parent() = P<void>(0);        nm::view::BoneView(dobj).z() = -3000.0f;

        u32 vtx = static_cast<u32>(nm::view::ModelPartView(part).points());
        *P<f32>(h_at) = (f32)nm::view::VertexView(vtx).y();
        s32 vcnt = (s32)nm::view::ModelPartView(part).point_count();
        if (vcnt != 0) {
            u32 i = 0;
            do {
                u16 z = static_cast<u16>(nm::view::VertexView(vtx).z());
                nm::view::VertexView(vtx).z() = 0U;
                nm::view::VertexView(vtx).y() = z;
                ++i;
                vtx += 0x10;
            } while (i < (u32)(s32)nm::view::ModelPartView(part).point_count());
        }
        nm::view::BoneView(bone).hidden() = (s8)0x80;
    }

    // Detach the draw objects' mesh pointers and build the world matrices.
    u32 b_at = nm::addr::arena_light_flare_bones;
    for (u32 j = 0; j < 0xCU; ++j, b_at += 0xDC) {
        u32 dobj = static_cast<u32>(static_cast<P<void>>(nm::view::BoneView(b_at).draw_object()).a);
        nm::view::BoneView(dobj).vertices() = 0;
        nm::view::BoneView(dobj).display_list() = 0;
        nm::view::BoneView(dobj).draw_object() = P<void>(0);    }
    native::gameplay_scene_world_matrices((s32)nm::addr::arena_light_flare_bones);
}

// func_800E0230 (set_ci_texture_as_16bit)
// Emit the commands that load a palette and bind a colour-indexed picture through a 16-bit
// load format (width halved for 8-bit, quartered for 4-bit pixels) for tiled drawing.
void gea_set_ci_texture_as_16bit_dl(u32& dl, s32 is_8bit, s32 width, s32 pixels, s32 palette) {
    const u32 g = dl;

    nm::view::GfxView(g)[0].w0() = (s32)0xFD100000;
    nm::view::GfxView(g)[0].w1() = (s32)((u32)palette - 0x80000000U);
    nm::view::GfxView(g)[1].w0() = (s32)0xE8000000;
    nm::view::GfxView(g)[1].w1() = 0;
    nm::view::GfxView(g)[2].w0() = (s32)0xF5000100;
    nm::view::GfxView(g)[2].w1() = 0x07000000;
    nm::view::GfxView(g)[3].w0() = (s32)0xE6000000;
    nm::view::GfxView(g)[3].w1() = 0;
    nm::view::GfxView(g)[4].w0() = (s32)0xF0000000;
    nm::view::GfxView(g)[4].w1() = (is_8bit != 0) ? 0x073FC000 : 0x0703C000;
    nm::view::GfxView(g)[5].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[5].w1() = 0;

    if (is_8bit != 0) {
        s32 hw = width >> 1;
        nm::view::GfxView(g)[6].w0() = (s32)(((hw - 1) & 0xFFF) | (s32)0xFD500000);
        nm::view::GfxView(g)[6].w1() = (s32)((u32)pixels - 0x80000000U);
        nm::view::GfxView(g)[7].w0() = (s32)0xF5500000;
        nm::view::GfxView(g)[7].w1() = 0x07000000;
        nm::view::GfxView(g)[8].w0() = (s32)(((((hw + 7) >> 3) & 0x1FF) << 9) | (s32)0xF5480000);
        nm::view::GfxView(g)[8].w1() = 0;
    } else {
        nm::view::GfxView(g)[6].w0() = (s32)((((width >> 2) - 1) & 0xFFF) | (s32)0xFD500000);
        nm::view::GfxView(g)[6].w1() = (s32)((u32)pixels - 0x80000000U);
        nm::view::GfxView(g)[7].w0() = (s32)0xF5500000;
        nm::view::GfxView(g)[7].w1() = 0x07000000;
        nm::view::GfxView(g)[8].w0() = (s32)((((((width >> 1) + 7) >> 3) & 0x1FF) << 9) | (s32)0xF5400000);
        nm::view::GfxView(g)[8].w1() = 0;
    }
    dl = g + 0x48u;
}

void gea_set_ci_texture_as_16bit(P<P<s32>> display_list, s32 is_8bit, s32 width, s32 pixels, s32 palette) {
    u32 g = *P<u32>(display_list.a);
    gea_set_ci_texture_as_16bit_dl(g, is_8bit, width, pixels, palette);
    *P<u32>(display_list.a) = g;
}

// func_80114DBC (set_up_wrestler_slot)
// Initialise a wrestler slot for a match. Clears the per-match counters and flags and sets
// spirit to 50; with keep == 0 the state, stamina, body-part health and hurt part come from
// the slot's prepared extras, otherwise full default values are used. Then resets the AI,
// hit statistics, move tally and meters for the slot.
void gea_set_up_wrestler_slot(s32 slot, s32 superstar, s32 keep) {
    u32 ex_off = (u32)(slot * 8);
    u32 man = nm::addr::wrestler_records + (u32)(slot * 0x358);

    // Common reset of counters, links and flag words.
    nm::view::WrestlerView(man).spirit() = 0x32;
    nm::view::WrestlerView(man).slot() = (s16)slot;
    nm::view::WrestlerView(man).superstar() = (s16)superstar;
    nm::view::WrestlerView(man).timed_flag() = 0;
    nm::view::WrestlerView(man).roll_factor() = 0;
    nm::view::WrestlerView(man).lying_hit_count() = 0;
    nm::view::WrestlerView(man).lying_hit_total() = 0;
    nm::view::WrestlerView(man).down_timer() = 0;
    nm::view::WrestlerView(man).spirit_floor() = 0;
    nm::view::WrestlerView(man).unknown_bc() = -1;
    nm::view::WrestlerView(man).link_slot() = 0;
    nm::view::WrestlerView(man).partner_slot() = 0;
    nm::view::WrestlerView(man).team_partner_slot() = -1;
    nm::view::WrestlerView(man).team_man_slot() = -1;
    nm::view::WrestlerView(man).last_hopped() = -1;
    nm::view::WrestlerView(man).fouled_slot() = 0;
    nm::view::WrestlerView(man).legal_time() = 0;
    nm::view::WrestlerView(man).times_pinned() = 0;
    nm::view::WrestlerView(man).unknown_58() = 0;
    nm::view::WrestlerView(man).punishment_count() = 0;
    nm::view::WrestlerView(man).move_value() = -1;
    nm::view::WrestlerView(man).posture() = 0;
    nm::view::WrestlerView(man).meter_flags() = 0;
    nm::view::WrestlerView(man).held_flags() = 0;
    nm::view::WrestlerView(man).tie_up_bits() = 0;
    nm::view::WrestlerView(man).match_flags() = 0;
    nm::view::WrestlerView(man).flags_80() = 0;
    nm::view::WrestlerView(man).flags_88() = 0;
    nm::view::WrestlerView(man).tag_flags() = 0;
    nm::view::WrestlerView(man).look_bits() = 0;
    nm::view::WrestlerView(man).flags_8a() = 0;
    nm::view::WrestlerView(man).flags_8c() = 0;
    nm::view::WrestlerView(man).flags_8e() = 0;
    nm::view::WrestlerView(man).y() = 90.0f;

    // Fresh entry: take condition from the slot extras. Otherwise: full health defaults.
    if (keep == 0) {
        nm::view::WrestlerView(man).state() = 0;
        nm::view::WrestlerView(man).phase() = 0;
        u16 stam = (u16)*P<u8>(nm::addr::slot_extras + ex_off);
        nm::view::WrestlerView(man).stamina_max() = (s16)stam;
        nm::view::WrestlerView(man).stamina() = stam;
        nm::view::WrestlerView(man).body_part_health() = (f32)*P<u8>(nm::addr::slot_extras_part_health_a + ex_off);
        nm::view::WrestlerView(man).body_part_health_1() = (f32)*P<u8>(nm::addr::slot_extras_part_health_d + ex_off);
        nm::view::WrestlerView(man).body_part_health_2() = (f32)*P<u8>(nm::addr::slot_extras_part_health_b + ex_off);
        nm::view::WrestlerView(man).body_part_health_3() = (f32)*P<u8>(nm::addr::slot_extras_part_health_c + ex_off);
        nm::view::WrestlerView(man).body_part_health_4() = (f32)*P<u8>(nm::addr::slot_extras_part_health_e + ex_off);
        u8 hp = *P<u8>(nm::addr::slot_extras_hurt_part + ex_off);
        nm::view::WrestlerView(man).hurt_part() = (hp >= 4U) ? 0U : hp;
    } else {
        u8 cf = nm::view::WrestlerView(man).control_flags();
        nm::view::WrestlerView(man).stamina_max() = 0xFF;
        nm::view::WrestlerView(man).stamina() = 0xFFU;
        nm::view::WrestlerView(man).hurt_part() = 0U;
        nm::view::WrestlerView(man).body_part_health() = 50.0f;
        nm::view::WrestlerView(man).body_part_health_1() = 50.0f;
        nm::view::WrestlerView(man).body_part_health_2() = 50.0f;
        nm::view::WrestlerView(man).body_part_health_3() = 50.0f;
        nm::view::WrestlerView(man).body_part_health_4() = 50.0f;
        nm::view::WrestlerView(man).control_flags() = (u8)(cf & 0x38U);
    }

    // Dependent systems for this slot.
    nm::view::WrestlerView(man).tag_stamina() = static_cast<u16>(nm::view::WrestlerView(man).stamina());
    native::ama_ai_set_up_slot(slot);
    game::clear_hit_stat_row(nm_arg<s32>(slot));
    native::wrs_reset_move_tally((s32)man);
    native::qcs_tick_rest_recovery((s32)man, 0);
    native::gea_update_spirit_meter((s32)man, 0);
    native::wrs_tick_meter_bit_5_timer((s32)man, 0);
}

// func_8011B224 (init_effect_particle_objects)
// Initialise the 32 effect particle objects: each gets a bone with the shared sprite quad,
// a draw object, two small display lists (colour, spin matrix, quad call) and is linked in a
// chain under `parent`, hidden and inactive. Also seeds the four spin matrices.
void gea_init_effect_particle_objects(s32 parent) {
    u32 p = nm::addr::effect_particles;

    // Per particle: bone, draw object, chain link and the two command lists.
    for (s32 i = 0; i < 0x20; ++i, p += 0x178) {
        native::eng_init_bone((s32)p, 6, 0, 0, 0);
        nm::view::EffectParticleView(p).bone_vertices() = (s32)nm::addr::effect_sprite_quad_vertices;
        nm::view::EffectParticleView(p).bone_display_list() = (s32)nm::addr::front_end_sprite_display_list;
        native::eng_give_bone_draw_object((s32)p, 1);
        native::qcs_add_to_draw_list_once((s32)p);
        nm::view::EffectParticleView(p).bone_hidden() = (u8)(nm::view::EffectParticleView(p).bone_hidden() | 0x80U);
        nm::view::EffectParticleView(p).bone_parent() = parent;
        nm::view::EffectParticleView(p).bone_next() = (i < 0x1F) ? (s32)(p + 0x178) : (s32)nm::addr::front_end_layer_bones;

        u32 spin_off = (u32)((i & 2) << 6);
        *P<f32>(static_cast<u32>(P<void>(nm::view::EffectParticleView(p).bone_draw_object()).a) + 0x24) = -256.0f;
        nm::view::EffectParticleView(p).list_a_sync() = (s32)0xE7000000;
        nm::view::EffectParticleView(p).list_a_sync_w1() = 0;
        nm::view::EffectParticleView(p).list_a_colour_command() = (s32)0xFA000000;
        nm::view::EffectParticleView(p).list_a_colour() = 0;
        nm::view::EffectParticleView(p).list_a_matrix_command() = 0x01004008;
        nm::view::EffectParticleView(p).list_a_matrix() = (s32)(nm::addr::effect_particle_spin_matrices + spin_off);
        nm::view::EffectParticleView(p).list_a_call() = (s32)0xDE000000;
        nm::view::EffectParticleView(p).list_a_call_list() = 0x1312F0;
        nm::view::EffectParticleView(p).list_a_end() = (s32)0xDF000000;
        nm::view::EffectParticleView(p).list_a_end_w1() = 0;
        nm::view::EffectParticleView(p).list_b_sync() = (s32)0xE7000000;
        nm::view::EffectParticleView(p).list_b_sync_w1() = 0;
        nm::view::EffectParticleView(p).list_b_colour_command() = (s32)0xFA000000;
        nm::view::EffectParticleView(p).list_b_colour() = 0;
        nm::view::EffectParticleView(p).list_b_matrix_command() = 0x01004008;
        nm::view::EffectParticleView(p).list_b_matrix() = (s32)(nm::addr::effect_particle_spin_matrix_1 + spin_off);
        nm::view::EffectParticleView(p).list_b_call() = (s32)0xDE000000;
        nm::view::EffectParticleView(p).list_b_call_list() = 0x1312F0;
        nm::view::EffectParticleView(p).list_b_end() = (s32)0xDF000000;
        nm::view::EffectParticleView(p).list_b_end_w1() = 0;
        nm::view::EffectParticleView(p).age() = -1;
        nm::view::EffectParticleView(p).y_x6() = 0;
        nm::view::EffectParticleView(p).speed() = 0;
        nm::view::EffectParticleView(p).rate() = 0;
    }

    // Start every spin matrix as a copy of the quad's base data.
    u32 dst = nm::addr::effect_particle_spin_matrices;
    for (s32 i = 0; i < 4; ++i, dst += 0x40) {
        native::mem_copy_memory((s32)nm::addr::effect_sprite_quad_vertices, (s32)dst, 0x40);
    }
}

// func_80128014 (start_grapple_tie_up_man)
// Put the grabbed wrestler into the matching tie-up animation. The attacker's grab flags
// select front/back and which variant, set the wrestler's wanted facing (same as or opposite
// the attacker), optionally snap him to the rope line or slide him into position, and the
// turn toward the wanted facing is spread over six steps.
void gea_start_grapple_tie_up_man(P<void> wrestler, P<void> attacker) {
    s32 file = 0;
    u32 w = wrestler.a;
    u32 a = attacker.a;

    nm::view::WrestlerView(w).turn_steps() = 6;
    // Pick animation and facing from the kind of grab.
    s32 gflags = nm::view::WrestlerView(a).grab_flags();
    if (gflags & 0x800) {
        if (gflags & 0x80) {
            file = 0x2E86;
            nm::view::WrestlerView(w).wanted_facing() = nm::view::WrestlerView(a).wanted_facing();
        } else {
            file = 0x2E82;
            nm::view::WrestlerView(w).wanted_facing() = native::math_add_angles(nm::view::WrestlerView(a).wanted_facing(), 0x800);
        }
        gflags = nm::view::WrestlerView(a).grab_flags();
    }
    if (gflags & 0x100) {
        if (gflags & 0x80) {
            file = 0x2E8E;
            nm::view::WrestlerView(w).wanted_facing() = nm::view::WrestlerView(a).wanted_facing();
        } else {
            file = 0x2E8A;
            nm::view::WrestlerView(w).wanted_facing() = native::math_add_angles(nm::view::WrestlerView(a).wanted_facing(), 0x800);
        }
    }
    if (nm::view::WrestlerView(a).grab_flags() & 0x200) {
        file = 0x2E92;
        nm::view::WrestlerView(w).wanted_facing() = native::math_add_angles(nm::view::WrestlerView(a).wanted_facing(), 0x800);
        native::phys_snap_to_rope_line((s32)w, (s32)(w + 0xFC));
    }
    if (nm::view::WrestlerView(a).grab_flags() & 0x400) {
        nm::view::WrestlerView(w).wanted_facing() = native::math_add_angles(nm::view::WrestlerView(a).wanted_facing(), 0x800);
        const nm::Vec3f att_pos = native::math_read_vec3(a + 0xFCu);
        const nm::Vec3f offset{0.0f, 0.0f, 82.5f};
        s32 rev = native::math_add_angles(nm::view::WrestlerView(w).wanted_facing(), 0x800);
        nm::Vec3f dst{0.0f, 0.0f, 0.0f};
        native::math_rotate_offset_xz_native(&att_pos, offset, rev, dst);
        file = 0x2E96;
        dst.y = nm::view::WrestlerView(w).body_y();
        native::awa_set_slide_vector_vec(wrestler, native::math_read_vec3(w + 0x120u), dst, (s32)nm::view::WrestlerView(w).turn_steps());
    }
    if (nm::view::WrestlerView(a).grab_flags() & 0xC80) {
        f32 bz = nm::view::WrestlerView(w).body_z();
        nm::view::WrestlerView(w).x() = nm::view::WrestlerView(w).body_x();
        nm::view::WrestlerView(w).z() = bz;
    }
    if (nm::view::WrestlerView(a).grab_flags() & 0x200000) {
        file = (s32)nm::view::WrestlerView(a).anim_file() + 1;
    }

    // Guard against multi-man / Rumble tie-up race where attacker's grab_flags were cleared
    // (e.g. attacker still in state 0x50 front_grapple_attempt or interrupted) so file stayed 0.
    // Passing file == 0 into ama_start_animation -> files_info_native(0) previously hung the game.
    if (file <= 0) {
        const s32 att_st = nm::view::WrestlerView(a).state();
        if (att_st < 0x51 || att_st > 0x64) {
            std::fprintf(stderr, "[grapple] tie-up race: slot %d entered state 0x%X while attacker slot %d is in state 0x%X (grab_flags=0x%X); recovering to idle\n",
                         (int)nm::view::WrestlerView(w).slot(), (unsigned)nm::view::WrestlerView(w).state(),
                         (int)nm::view::WrestlerView(a).slot(), (unsigned)att_st,
                         (unsigned)nm::view::WrestlerView(a).grab_flags());
            native::wh_change_state((s32)w, static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
            native::ama_start_animation((s32)w, 0x31C9, 0);
            return;
        }
        file = (nm::view::WrestlerView(a).grab_flags() & 0x80) ? 0x2E86 : 0x2E82;
    }

    // Per-step turn and start of the chosen animation.
    s32 diff = native::math_angle_difference(nm::view::WrestlerView(w).wanted_facing(), nm::view::WrestlerView(w).facing());
    s32 steps = (s32)nm::view::WrestlerView(w).turn_steps();
    nm::view::WrestlerView(w).slide_turn() = (steps != 0) ? (s32)((s64)diff / (s64)steps) : ((diff < 0) ? 1 : -1);
    native::ama_start_animation((s32)w, file, 2);
}

// func_8002EBB0 (epi_raw_start_dma)
// Start a raw cartridge-bus DMA (osEPiRawStartDma). Waits for the bus to be idle, reprograms
// the bus timing registers if this handle's device type differs from the last one used, then
// writes the RAM/cart addresses and length. arg1: 0 = read, 1 = write; returns -1 otherwise.
s32 gea_epi_raw_start_dma(P<void> handle, s32 arg1, s32 arg2, s32 arg3, s32 arg4) {
    u32 h = handle.a;
    while (*P<s32>(0xA4600010) & 3) {
    }

    s32 domain = (s32)nm::view::OSPiHandleView(h).domain();
    u32 cur = *P<u32>(nm::addr::pi_current_handles + (u32)(domain * 4));
    // Different device: update only the timing registers whose values changed.
    if (nm::view::OSPiHandleView(cur).type() != nm::view::OSPiHandleView(h).type()) {
        if (domain == 0) {
            u8 lat = nm::view::OSPiHandleView(h).latency();
            if (nm::view::OSPiHandleView(cur).latency() != lat) *P<s32>(0xA4600014) = (s32)lat;
            u8 pgs = nm::view::OSPiHandleView(h).page_size();
            if (nm::view::OSPiHandleView(cur).page_size() != pgs) *P<s32>(0xA460001C) = (s32)pgs;
            u8 rel = nm::view::OSPiHandleView(h).release_duration();
            if (nm::view::OSPiHandleView(cur).release_duration() != rel) *P<s32>(0xA4600020) = (s32)rel;
            u8 pwd = nm::view::OSPiHandleView(h).pulse_width();
            if (nm::view::OSPiHandleView(cur).pulse_width() != pwd) *P<s32>(0xA4600018) = (s32)pwd;
        } else {
            u8 lat = nm::view::OSPiHandleView(h).latency();
            if (nm::view::OSPiHandleView(cur).latency() != lat) *P<s32>(0xA4600024) = (s32)lat;
            u8 pgs = nm::view::OSPiHandleView(h).page_size();
            if (nm::view::OSPiHandleView(cur).page_size() != pgs) *P<s32>(0xA460002C) = (s32)pgs;
            u8 rel = nm::view::OSPiHandleView(h).release_duration();
            if (nm::view::OSPiHandleView(cur).release_duration() != rel) *P<s32>(0xA4600030) = (s32)rel;
            u8 pwd = nm::view::OSPiHandleView(h).pulse_width();
            if (nm::view::OSPiHandleView(cur).pulse_width() != pwd) *P<s32>(0xA4600028) = (s32)pwd;
        }
        nm::view::OSPiHandleView(cur).type() = nm::view::OSPiHandleView(h).type();
        nm::view::OSPiHandleView(cur).latency() = nm::view::OSPiHandleView(h).latency();
        nm::view::OSPiHandleView(cur).page_size() = nm::view::OSPiHandleView(h).page_size();
        nm::view::OSPiHandleView(cur).release_duration() = nm::view::OSPiHandleView(h).release_duration();
        nm::view::OSPiHandleView(cur).pulse_width() = nm::view::OSPiHandleView(h).pulse_width();
    }

    // Program the transfer and start it by writing the length register for the direction.
    *P<s32>(0xA4600000) = native::os_virtual_to_physical(arg3);
    *P<s32>(0xA4600004) = (nm::view::OSPiHandleView(h).base_address() | arg2) & 0x1FFFFFFF;
    if (arg1 == 0) {
        *P<s32>(0xA460000C) = arg4 - 1;
    } else if (arg1 == 1) {
        *P<s32>(0xA4600008) = arg4 - 1;
    } else {
        return -1;
    }
    return 0;
}

// func_800E3664 (load_titles_from_save)
// Unpack the seven championship records from the save image: current holder and use state,
// plus six history entries each with holder and bit-packed wins/losses/draws/defences/days.
void gea_load_titles_from_save(void) {
    u32 title = nm::addr::title_records;
    u32 saved = nm::ref<u32>(nm::addr::save_image) + 0x7018U;
    nm::state::zero_all_titles();

    for (s32 t = 0; t < 7; ++t, title += 0x34, saved += 0x26) {
        nm::view::TitleRecordView(title).holder_u() = (u16)(nm::view::TitleRecordView(saved).save_byte_24() & 0x7FU);
        nm::view::TitleRecordView(title).state_s() = (s16)native::qcs_title_use_in_save(t);

        u32 entry = title;
        u32 sbytes = saved;
        for (s32 e = 0; e < 6; ++e, entry += 8, sbytes += 6) {
            nm::view::TitleHistoryRecordView(entry).holder() = (s16)((u32)nm::view::TitleSaveBytesView(sbytes).b4() | ((u32)nm::view::TitleSaveBytesView(sbytes).b5() << 8));
            s32 bitpos = 0;
            nm::view::TitleHistoryRecordView(entry).wins() = (s8)native::gta_unpack_bits_native((s32)nm::title_save_bit_widths(), (s32)sbytes, bitpos);
            nm::view::TitleHistoryRecordView(entry).losses() = (s8)native::gta_unpack_bits_native((s32)*P<u8>(nm::addr::title_save_bit_width_1), (s32)sbytes, bitpos);
            nm::view::TitleHistoryRecordView(entry).draws() = (s8)native::gta_unpack_bits_native((s32)*P<u8>(nm::addr::title_save_bit_width_2), (s32)sbytes, bitpos);
            nm::view::TitleHistoryRecordView(entry).defenses() = (s8)native::gta_unpack_bits_native((s32)*P<u8>(nm::addr::title_save_bit_width_3), (s32)sbytes, bitpos);
            nm::view::TitleHistoryRecordView(entry).days() = (s16)nm_arg<s32>(native::gta_unpack_bits_native((s32)*P<u8>(nm::addr::title_save_bit_width_4), (s32)sbytes, bitpos));
        }
    }
    // Restore imported/folder-wrestler champions (stripped from 7-bit FlashRAM) from <save>.career.json.
    native::save_store_apply_to_live_state();
}

// func_80124698 (draw_arena_row)
// Draw a row of the arena select page. The description row (label 0x650A) draws the six text
// pictures for the highlighted arena; other rows draw the arena's label picture, with a
// pulsing frame when lit. Advances the display-list cursor.
static void gea_wave_table_offsets_native(s32 phase, s32& ox0, s32& ox1, s32& oy0, s32& oy1) {
    const s32 p3 = phase - 3;
    const s32 p4 = p3 - 1;
    ox0 = -*P<s32>(nm::addr::wobble_table + (u32)((phase & 0xF) * 4));
    ox1 = *P<s32>(nm::addr::wobble_table + (u32)((p3 & 0xF) * 4));
    oy0 = -*P<s32>(nm::addr::wobble_table + (u32)((p4 & 0xF) * 4));
    oy1 = *P<s32>(nm::addr::wobble_table + (u32)(((p4 - 3) & 0xF) * 4));
}

static s32 gea_draw_label_quad_dl(u32& dl, s32 points, P<void> picture, s32 wx0, s32 wx1, s32 wy0, s32 wy1, s32 corner_mode, s32 lit) {
    s32 growth = 0;
    u32 gfx = dl;
    s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::GfxView(gfx).w0() = 0x01004008;
    nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx_cur);

    s32 first_idx = ((s32)(s8)corner_mode != 1) ? 2 : 0;
    if (lit == 0) {
        growth = 0;
    } else if (lit == 1) {
        growth = 2;
    }

    f64 d3 = nm::f64_3_3();
    s16 px[2], py[2];
    u16 ps[2], pt[2];
    for (s32 k = 0; k < 2; ++k) {
        u32 paddr = (u32)(points + (first_idx + k) * 8);
        s32 sx = (s32)nm::view::VertexView(paddr).x();
        s32 sy = (s32)nm::view::VertexView(paddr).y();
        f64 gd = (f64)growth;
        if (k == 0) {
            px[0] = (s16)LIFT_TRUNC_W_D((f64)sx - gd * d3);
            py[0] = (s16)LIFT_TRUNC_W_D((f64)sy - gd);
        } else {
            px[1] = (s16)LIFT_TRUNC_W_D((f64)sx + gd * d3);
            py[1] = (s16)LIFT_TRUNC_W_D((f64)sy + gd);
        }
        ps[k] = static_cast<u16>(nm::view::VertexView(paddr).z());
        pt[k] = nm::view::VertexView(paddr).flag();
    }

    s32 vtx_cur2 = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = vtx_cur2 + 0x10;
    s32 x0 = (s32)px[0] + wx0;
    s32 y0 = (s32)py[0] + wy0;
    s32 x1 = (s32)px[1] + wx1;
    s32 y1 = (s32)py[1] + wy1;
    s32 s0, t0, s1, t1;
    if (picture.a != 0) {
        s0 = 0;
        t0 = 0;
        s1 = (s32)nm::view::PictureFileView(picture).width();
        t1 = (s32)nm::view::PictureFileView(picture).height();
    } else {
        s0 = (s32)(s16)ps[0] >> 5;
        t0 = (s32)(s16)pt[0] >> 5;
        s1 = (s32)(s16)ps[1] >> 5;
        t1 = (s32)(s16)pt[1] >> 5;
    }

    native::awa_fill_quad_vertices(vtx_cur2, x0, y0, x1, y1, s0, t0, s1, t1);
    nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
    dl = gfx + 8u;
    return picture.a != 0;
}

void gea_draw_arena_row(P<P<void>> display_list, P<void> row, s32 index) {
    u32 r = row.a;
    u32 g = *P<u32>(display_list.a);
    u32 pt = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);

    nm::view::GfxView(g)[0].w0() = (s32)0xFC5196A3;
    nm::view::GfxView(g)[0].w1() = 0x112CFE7F;
    u32 dl_cursor = g + 8u;

    // Description row: arena preview picture (Phase 1 HD RGBA8 overlay when available, else stock 6-tile CI8).
    if (nm::view::MenuRowView(r).label() == 0x650AU) {
        dl_cursor = g + 0x10u;
        nm::view::GfxView(g)[1].w0() = (s32)0xFA000000;
        nm::view::GfxView(g)[1].w1() = (s32)nm::view::MenuRowView(r).alpha();
        u32 cur_row = static_cast<u32>(nm::page_rows()) + (u32)((s32)nm::page_cursor() * 0x88);
        s32 arena_idx = (s32)(nm::view::MenuRowView(cur_row).label() & 0xFU);
        const s32 choice = native::arena_row_preview_choice(arena_idx);
        const std::filesystem::path hd_prev = arcade_choice_hd_preview_path(choice);
        s32 prev_min_x = 32767, prev_min_y = 32767, prev_max_x = -32768, prev_max_y = -32768;
        bool prev_y_up = false;
        {
            s32 ox0 = 0, ox1 = 0, oy0 = 0, oy1 = 0;
            gea_wave_table_offsets_native((s32)nm::view::MenuRowView(r).wobble_phase(), ox0, ox1, oy0, oy1);
            for (s32 i = 0; i < 6; ++i) {
                const u32 p0 = pt + (u32)(i * 0x10);
                const u32 p1 = p0 + 8u;
                const s32 x0 = (s32)nm::view::VertexView(p0).x() + ox0;
                const s32 y0 = (s32)nm::view::VertexView(p0).y() + oy0;
                const s32 x1 = (s32)nm::view::VertexView(p1).x() + ox1;
                const s32 y1 = (s32)nm::view::VertexView(p1).y() + oy1;
                if (i == 0) prev_y_up = (y0 > y1);
                if (x0 < prev_min_x) prev_min_x = x0;
                if (x1 < prev_min_x) prev_min_x = x1;
                if (x0 > prev_max_x) prev_max_x = x0;
                if (x1 > prev_max_x) prev_max_x = x1;
                if (y0 < prev_min_y) prev_min_y = y0;
                if (y1 < prev_min_y) prev_min_y = y1;
                if (y0 > prev_max_y) prev_max_y = y0;
                if (y1 > prev_max_y) prev_max_y = y1;
            }
        }
        const float prev_alpha = float(static_cast<u32>(nm::view::MenuRowView(r).alpha()) & 0xFFu) / 255.0f;
        if (!hd_prev.empty()) {
            if (prev_max_x > prev_min_x && prev_max_y > prev_min_y && prev_alpha > 0.005f) {
                arcade_hd::OverlayCmd c;
                c.path = hd_prev;
                c.x0 = float(prev_min_x);
                c.x1 = float(prev_max_x);
                c.y0 = float(prev_y_up ? prev_max_y : prev_min_y);
                c.y1 = float(prev_y_up ? prev_min_y : prev_max_y);
                c.alpha = prev_alpha;
                c.flags = arcade_hd::USE_RSP_MTX;
                nm::view::GfxView(dl_cursor).w0() = (s32)arcade_hd::G_EX_HD_OVERLAY;
                nm::view::GfxView(dl_cursor).w1() = (s32)arcade_view_queue_hd_overlay(c);
                dl_cursor += 8u;
            }
        } else {
            for (s32 i = 0; i < 6; ++i, pt += 0x10) {
                s32 ox0, ox1, oy0, oy1;
                gea_wave_table_offsets_native((s32)nm::view::MenuRowView(r).wobble_phase(), ox0, ox1, oy0, oy1);
                s32 txt = native::arena_row_preview_file(arena_idx, i);
                s32 blk = native::gta_load_menu_picture_block_dl(dl_cursor, txt);
                gea_draw_label_quad_dl(dl_cursor, (s32)pt, P<void>((u32)blk), ox0, ox1, oy0, oy1, 1, 0);
                u32 g2 = dl_cursor;
                nm::view::GfxView(g2).w0() = 0x07000206;
                nm::view::GfxView(g2).w1() = 0x604;
                dl_cursor = g2 + 8u;
            }
        }
        // Stamp gold Favorite star cleanly in top-right corner of the arena preview card when favorited.
        if (native::arena_page_is_arena_level() && arcade_arena_is_favorite_native(choice) &&
            prev_max_x > prev_min_x && prev_max_y > prev_min_y && prev_alpha > 0.005f) {
            const auto star_p = arcade_favorite_star_icon_path();
            if (!star_p.empty()) {
                const float star_sz = 18.0f;
                const float pad = 5.0f;
                arcade_hd::OverlayCmd sc;
                sc.path = star_p;
                sc.x0 = float(prev_max_x) - pad - star_sz;
                sc.x1 = float(prev_max_x) - pad;
                if (prev_y_up) {
                    sc.y0 = float(prev_max_y) - pad;
                    sc.y1 = float(prev_max_y) - pad - star_sz;
                } else {
                    sc.y0 = float(prev_min_y) + pad;
                    sc.y1 = float(prev_min_y) + pad + star_sz;
                }
                sc.alpha = prev_alpha;
                sc.flags = arcade_hd::USE_RSP_MTX;
                nm::view::GfxView(dl_cursor).w0() = (s32)arcade_hd::G_EX_HD_OVERLAY;
                nm::view::GfxView(dl_cursor).w1() = (s32)arcade_view_queue_hd_overlay(sc);
                dl_cursor += 8u;
            }
        }
    } else {
        // Normal row: dimmed colour or pulsing frame, then the arena picture.
        if (nm::view::MenuRowView(r).unlit() != 0) {
            dl_cursor = g + 0x10u;
            nm::view::GfxView(g)[1].w0() = (s32)0xFA000000;
            nm::view::GfxView(g)[1].w1() = (s32)nm::view::MenuRowView(r).alpha();
        } else {
            *P<u32>(display_list.a) = dl_cursor;
            native::maf_draw_pulsing_row_frame(display_list, (s32)r, (s32)pt);
            u32 g2 = *P<u32>(display_list.a);
            nm::view::GfxView(g2).w0() = (s32)0xFA000000;
            nm::view::GfxView(g2).w1() = (s32)((u32)nm::view::MenuRowView(r).alpha() | 0x6FFF00U);
            dl_cursor = g2 + 8u;
        }
        u8 unlit = nm::view::MenuRowView(r).unlit();
        s32 ox0, ox1, oy0, oy1;
        gea_wave_table_offsets_native((s32)nm::view::MenuRowView(r).wobble_phase(), ox0, ox1, oy0, oy1);
        s32 pic = native::arena_row_label_file(index);
        s32 blk = native::gta_load_menu_picture_block_dl(dl_cursor, pic);
        gea_draw_label_quad_dl(dl_cursor, (s32)pt, P<void>((u32)blk), ox0, ox1, oy0, oy1, 1, (s32)(unlit == 0));
        u32 g3 = dl_cursor;
        nm::view::GfxView(g3).w0() = 0x07000206;
        nm::view::GfxView(g3).w1() = 0x604;
        dl_cursor = g3 + 8u;
        // Stamp gold Favorite star beside favorited arena rows on the arena list level.
        if (native::arena_page_is_arena_level()) {
            const s32 row_choice = native::arena_row_preview_choice(index);
            const float row_alpha = float(static_cast<u32>(nm::view::MenuRowView(r).alpha()) & 0xFFu) / 255.0f;
            if (arcade_arena_is_favorite_native(row_choice) && row_alpha > 0.005f) {
                const auto star_p = arcade_favorite_star_icon_path();
                if (!star_p.empty()) {
                    const s32 rx0 = (s32)nm::view::VertexView(pt).x() + ox0;
                    const s32 ry0 = (s32)nm::view::VertexView(pt).y() + oy0;
                    const s32 rx1 = (s32)nm::view::VertexView(pt + 8u).x() + ox1;
                    const s32 ry1 = (s32)nm::view::VertexView(pt + 8u).y() + oy1;
                    const s32 r_lo_x = (rx0 < rx1) ? rx0 : rx1;
                    const s32 r_hi_x = (rx0 > rx1) ? rx0 : rx1;
                    const s32 r_lo_y = (ry0 < ry1) ? ry0 : ry1;
                    const s32 r_hi_y = (ry0 > ry1) ? ry0 : ry1;
                    const bool r_y_up = (ry0 > ry1);
                    const float star_sz = 12.0f;
                    const float cy = 0.5f * float(r_lo_y + r_hi_y);
                    arcade_hd::OverlayCmd sc;
                    sc.path = star_p;
                    sc.x0 = float(r_lo_x) - star_sz - 2.0f;
                    sc.x1 = float(r_lo_x) - 2.0f;
                    sc.y0 = r_y_up ? (cy + 0.5f * star_sz) : (cy - 0.5f * star_sz);
                    sc.y1 = r_y_up ? (cy - 0.5f * star_sz) : (cy + 0.5f * star_sz);
                    sc.alpha = row_alpha;
                    sc.flags = arcade_hd::USE_RSP_MTX;
                    nm::view::GfxView(dl_cursor).w0() = (s32)arcade_hd::G_EX_HD_OVERLAY;
                    nm::view::GfxView(dl_cursor).w1() = (s32)arcade_view_queue_hd_overlay(sc);
                    dl_cursor += 8u;
                }
            }
        }
    }

    // Restore render state.
    u32 g4 = dl_cursor;
    nm::view::GfxView(g4).w0() = (s32)0xE7000000;
    nm::view::GfxView(g4).w1() = 0;
    *P<u32>(display_list.a) = g4 + 8u;
}

// func_80138994 (hand_over_legal_man)
// Tag match hand-over: make `wrestler` the legal man and his partner the one on the apron,
// swap the control side flag if needed, and retarget him and both opponents at each other
// (preferring the opponents' legal man).
void gea_hand_over_legal_man(P<void> wrestler) {
    u32 w = wrestler.a;
    s32 partner_slot = nm::view::WrestlerView(w).partner_slot_c();
    // Swap the legal/apron flags between the partners.
    nm::view::WrestlerView(w).control_flags() = (u8)(nm::view::WrestlerView(w).control_flags() | 0x10U);

    u32 partner = nm::addr::wrestler_records + (u32)(partner_slot * 0x358);
    nm::view::WrestlerView(partner).control_flags() = (u8)(nm::view::WrestlerView(partner).control_flags() & 0xEFU);
    nm::view::WrestlerView(partner).tag_flags() = (u8)(nm::view::WrestlerView(partner).tag_flags() | 4U);

    u16 stam = static_cast<u16>(nm::view::WrestlerView(w).stamina());
    u8 cf_w = nm::view::WrestlerView(w).control_flags();
    nm::view::WrestlerView(w).legal_time() = 0;
    nm::view::WrestlerView(w).tag_stamina() = stam;
    if ((cf_w & 8U) != (nm::view::WrestlerView(partner).control_flags() & 8U)) {
        nm::view::WrestlerView(w).control_flags() = (u8)(cf_w & 0xF7U);
        nm::view::WrestlerView(partner).control_flags() = (u8)(nm::view::WrestlerView(partner).control_flags() | 8U);
    }

    // Choose his target on the other team and point the opponents back at him.
    s32 opp = (s32)(s16)(static_cast<u16>(nm::view::WrestlerView(w).slot()) ^ 2U);
    u32 opp_off = (u32)(opp * 0x358);
    nm::view::WrestlerView(w).target_slot() = opp;
    s32 alt_opp = opp ^ 1;
    if (static_cast<s16>(nm::view::WrestlerView(nm::addr::wrestler_records + opp_off).superstar()) != -1) {
        if (!(nm::view::WrestlerView(nm::addr::wrestler_records + opp_off).control_flags() & 0x10U)) {
            nm::view::WrestlerView(w).target_slot() = alt_opp;
        }
    } else {
        nm::view::WrestlerView(w).target_slot() = alt_opp;
    }

    s32 tslot = nm::view::WrestlerView(w).target_slot();
    u32 toff = (u32)(tslot * 0x358);
    if (static_cast<s16>(nm::view::WrestlerView(nm::addr::wrestler_records + toff).superstar()) != -1) {
        nm::view::WrestlerView(nm::addr::wrestler_records + toff).target_slot() = (s32)nm::view::WrestlerView(w).slot();
    }

    s32 tslot2 = nm::view::WrestlerView(w).target_slot();
    const nm::view::WrestlerView target2 = nm::view::WrestlerView(nm::addr::wrestler_records)[tslot2 ^ 1];
    s32 sup2 = (s32)static_cast<s16>(target2.superstar());
    if (sup2 != -1) {
        s32 my_slot = (s32)nm::view::WrestlerView(w).slot();
        target2.target_slot() = my_slot;
    }
}

// func_80138E10 (any_menu_widget_shown)
// 1 when any widget in the five menu widget pools is currently shown.
s32 gea_any_menu_widget_shown(void) {
    static const struct { u32 addr; s32 count; } kPools[5] = {
        { nm::addr::widget_pool_0, 0x50 },
        { nm::addr::widget_double_pool, 0x41 },
        { nm::addr::widget_pool_2, 0x41 },
        { nm::addr::widget_pool_3, 0x19 },
        { nm::addr::widget_pool_4, 0x03 },
    };
    for (s32 p = 0; p < 5; ++p) {
        u32 w = *P<u32>(kPools[p].addr);
        for (s32 i = 0; i < kPools[p].count; ++i, w += 0x13C) {
            if (static_cast<u8>(nm::view::WidgetView(w).mode()) != 0x80U) {
                return 1;
            }
        }
    }
    return 0;
}

// func_80003420 (start_sound_system)
// Start the sound system: load the five sound data blocks (sequence/bank tables, wave tables
// and the music bank) from ROM into the heap, fill the driver configuration, initialise the
// sound driver at full volume, and hook up the sample banks to their wave data.
void gea_start_sound_system(void) {
    // Load each ROM block into freshly allocated heap memory.
    s32 sz1 = 0x016F6F10 - 0x016F32A0;
    s32 b1 = static_cast<s32>(native::mem_heap_alloc(sz1).a);
    nm::sound_rom_block_1() = b1;
    native::sls_read_from_rom(0x016F32A0, b1, sz1);

    s32 sz3 = 0x0185EDB0 - 0x01858030;
    s32 b3 = static_cast<s32>(native::mem_heap_alloc(sz3).a);
    nm::sound_rom_block_3() = b3;
    native::sls_read_from_rom(0x01858030, b3, sz3);

    s32 sz2 = 0x01858030 - 0x01855F90;
    s32 b2 = static_cast<s32>(native::mem_heap_alloc(sz2).a);
    nm::sound_rom_block_2() = b2;
    native::sls_read_from_rom(0x01855F90, b2, sz2);

    s32 sz5 = 0x01969880 - 0x01967410;
    s32 b5 = static_cast<s32>(native::mem_heap_alloc(sz5).a);
    nm::sound_rom_block_5() = b5;
    native::sls_read_from_rom(0x01967410, b5, sz5);

    s32 szm = 0x01967410 - 0x01965C50;
    s32 bm = static_cast<s32>(native::mem_heap_alloc(szm).a);
    nm::music_bank() = bm;
    native::sls_read_from_rom(0x01965C50, bm, szm);

    // Driver configuration (scheduler, audio heap, loaded blocks) and driver start.
    nm::SoundDriverConfigHost sp_cfg{};
    sp_cfg.rom_off_flags = 0;
    sp_cfg.voice_count = 0x18;
    sp_cfg.scheduler = native::util_game_scheduler();
    sp_cfg.voice_priority = 0x50;
    sp_cfg.heap_base = static_cast<s32>(nm::addr::audio_heap_memory);
    sp_cfg.heap_size = 0x1C000;
    sp_cfg.sample_bank_tbl = nm::sound_rom_block_1();
    sp_cfg.sample_bank_wave = 0x016F6F10;
    sp_cfg.sfx_bank = nm::sound_rom_block_2();
    sp_cfg.max_updates = 0x100;
    sp_cfg.output_rate = 0x7080;
    sp_cfg.cmd_list_size = 0x800;
    sp_cfg.extra_samples = 1;
    sp_cfg.dma_buf_count = 0x3C;
    sp_cfg.dma_buf_size = 0x200;

    native::rom_init_sound_driver_host(sp_cfg);
    native::eng_apply_volume_setting(0x7F);
    native::eng_apply_second_volume_setting(0x7F);
    // Bind sample banks and wave data for sound effects and music.
    native::misc_set_up_sample_bank(nm::sound_rom_block_3(), 0x0185EDB0);
    native::util_set_bank_wave_data(P<void>(nm::sound_rom_block_2()), nm::sound_rom_block_3());
    native::chs_set_up_sound_effect_bank(P<void>(nm::music_bank()));
    native::misc_set_up_sample_bank(nm::sound_rom_block_5(), 0x01969880);
    native::util_set_bank_wave_data(P<void>(nm::music_bank()), nm::sound_rom_block_5());
}

static constexpr struct { u8 off; u8 bits; } kPackLooksFields[38] = {
    { 0x00, 5 }, { 0x01, 3 }, { 0x03, 7 }, { 0x04, 5 }, { 0x05, 5 },
    { 0x06, 7 }, { 0x07, 5 }, { 0x08, 5 }, { 0x09, 5 }, { 0x0A, 5 },
    { 0x0B, 5 }, { 0x0C, 4 }, { 0x0F, 7 }, { 0x12, 5 }, { 0x13, 3 },
    { 0x15, 6 }, { 0x18, 5 }, { 0x1B, 5 }, { 0x1E, 3 }, { 0x1F, 5 },
    { 0x21, 3 }, { 0x22, 5 }, { 0x24, 3 }, { 0x25, 5 }, { 0x27, 3 },
    { 0x28, 5 }, { 0x2A, 4 }, { 0x2B, 5 }, { 0x2D, 4 }, { 0x2E, 5 },
    { 0x30, 6 }, { 0x31, 5 }, { 0x32, 5 }, { 0x33, 5 }, { 0x36, 3 },
    { 0x37, 5 }, { 0x39, 5 }, { 0x3C, 7 },
};

// Host-buffer helper for func_8001A9A0 (pack_looks): bit-packs an unpacked host
// looks structure into 0x17 guest bytes.
void gea_pack_looks_host(const u8* unpacked, s32 packed) {
    // [CAW-EXT K1] the edited costume's looks are packed clean, and its extended parts bound to what is packed
    u8 caw_clean[0x40];
    unpacked = native::caw_looks_for_pack(unpacked, caw_clean, packed, false);
    nm::BitCursor cursor{};
    native::mn_init_bit_cursor_native(cursor, packed, 0x17);
    native::mem_zero_bytes(packed, 0x17);
    for (s32 i = 0; i < 38; ++i) {
        native::brc_write_bits_native(cursor, (s32)(s8)unpacked[kPackLooksFields[i].off], (s32)kPackLooksFields[i].bits);
    }
}

// Host-buffer helper for func_8000B60C (pack_looks_into_record): maps a host appearance
// buffer into the unpacked looks layout and bit-packs it into the roster record at offset 0x31.
void gea_pack_looks_into_record_host(s32 record, const u8* app_buf) {
    u8 unpacked[0x40]{};
    unpacked[nm::field::Looks::body_type] = app_buf[nm::field::Appearance::body_type];
    unpacked[nm::field::Looks::skin] = app_buf[nm::field::Appearance::skin];
    unpacked[nm::field::Looks::ring_attire] = app_buf[nm::field::Appearance::ring_attire];
    unpacked[nm::field::Looks::ring_attire_colour_1] = app_buf[nm::field::Appearance::ring_attire_colour_1];
    unpacked[nm::field::Looks::ring_attire_colour_2] = app_buf[nm::field::Appearance::ring_attire_colour_2];
    unpacked[nm::field::Looks::upper_body] = app_buf[nm::field::Appearance::upper_body];
    unpacked[nm::field::Looks::upper_body_colour_1] = app_buf[nm::field::Appearance::upper_body_colour_1];
    unpacked[nm::field::Looks::upper_body_colour_2] = app_buf[nm::field::Appearance::upper_body_colour_2];
    unpacked[nm::field::Looks::entrance_attire] = app_buf[nm::field::Appearance::entrance_attire];
    unpacked[nm::field::Looks::entrance_attire_colour_1] = app_buf[nm::field::Appearance::entrance_attire_colour_1];
    unpacked[nm::field::Looks::entrance_attire_colour_2] = app_buf[nm::field::Appearance::entrance_attire_colour_2];
    unpacked[nm::field::Looks::head] = app_buf[nm::field::Appearance::head];
    unpacked[nm::field::Looks::face] = app_buf[nm::field::Appearance::face];
    unpacked[nm::field::Looks::hair] = app_buf[nm::field::Appearance::hair];
    unpacked[nm::field::Looks::hair_colour] = app_buf[nm::field::Appearance::hair_colour];
    unpacked[nm::field::Looks::front_hair] = app_buf[nm::field::Appearance::front_hair];
    unpacked[nm::field::Looks::facial_hair] = app_buf[nm::field::Appearance::facial_hair];
    unpacked[nm::field::Looks::mask] = app_buf[nm::field::Appearance::mask];
    unpacked[nm::field::Looks::gloves] = app_buf[nm::field::Appearance::gloves];
    unpacked[nm::field::Looks::gloves_colour] = app_buf[nm::field::Appearance::gloves_colour];
    unpacked[nm::field::Looks::left_elbow] = app_buf[nm::field::Appearance::left_elbow];
    unpacked[nm::field::Looks::left_elbow_colour] = app_buf[nm::field::Appearance::left_elbow_colour];
    unpacked[nm::field::Looks::right_elbow] = app_buf[nm::field::Appearance::right_elbow];
    unpacked[nm::field::Looks::right_elbow_colour] = app_buf[nm::field::Appearance::right_elbow_colour];
    unpacked[nm::field::Looks::wrist] = app_buf[nm::field::Appearance::wrist];
    unpacked[nm::field::Looks::wrist_colour] = app_buf[nm::field::Appearance::wrist_colour];
    unpacked[nm::field::Looks::left_knee] = app_buf[nm::field::Appearance::left_knee];
    unpacked[nm::field::Looks::left_knee_colour] = app_buf[nm::field::Appearance::left_knee_colour];
    unpacked[nm::field::Looks::right_knee] = app_buf[nm::field::Appearance::right_knee];
    unpacked[nm::field::Looks::right_knee_colour] = app_buf[nm::field::Appearance::right_knee_colour];
    unpacked[nm::field::Looks::boots] = app_buf[nm::field::Appearance::boots];
    unpacked[nm::field::Looks::boots_colour_1] = app_buf[nm::field::Appearance::boots_colour_1];
    unpacked[nm::field::Looks::boots_colour_2] = app_buf[nm::field::Appearance::boots_colour_2];
    unpacked[nm::field::Looks::tattoo] = app_buf[nm::field::Appearance::tattoo];
    unpacked[nm::field::Looks::hat] = app_buf[nm::field::Appearance::hat];
    unpacked[nm::field::Looks::hat_colour] = app_buf[nm::field::Appearance::hat_colour];
    unpacked[nm::field::Looks::weapon] = app_buf[nm::field::Appearance::weapon];
    unpacked[nm::field::Looks::photo] = app_buf[nm::field::Appearance::photo];
    native::gea_pack_looks_host(unpacked, record + 0x31);
}

// func_8000B60C (pack_looks_into_record)
// Copy a wrestler's appearance (body, attire, head, accessories, colours, weapon, photo) into
// the looks layout and bit-pack it into the roster record at offset 0x31.
void gea_pack_looks_into_record(s32 record, P<void> looks) {
    u8 app_buf[0x26]{};
    u32 src = looks.a;
    for (u32 i = 0; i < 0x26u; ++i) {
        app_buf[i] = *P<u8>(src + i);
    }
    native::gea_pack_looks_into_record_host(record, app_buf);
}

// func_8001A9A0 (pack_looks)
// Bit-pack an unpacked looks structure into 0x17 bytes: 38 fields, each written with the
// fixed bit width listed in kPackLooksFields.
void gea_pack_looks(P<void> unpacked, s32 packed) {
    // [CAW-EXT K2]
    {
        u8 caw_in[0x40]{}, caw_clean[0x40];
        for (u32 i = 0; i < 0x3Fu; ++i) caw_in[i] = *P<u8>(unpacked.a + i);
        const bool caw_editor_buffer = native::caw_is_editor_looks_addr(unpacked.a);
        if (native::caw_looks_for_pack(caw_in, caw_clean, packed, caw_editor_buffer) == caw_clean) {
            native::CawPackGuard guard;                                        // (K1 must not decode these again)
            native::gea_pack_looks_host(caw_clean, packed);
            return;
        }
    }
    nm::BitCursor cursor{};
    u32 u = unpacked.a;

    native::mn_init_bit_cursor_native(cursor, packed, 0x17);
    native::mem_zero_bytes(packed, 0x17);
    for (s32 i = 0; i < 38; ++i) {
        native::brc_write_bits_native(cursor, (s32)*P<s8>(u + kPackLooksFields[i].off), (s32)kPackLooksFields[i].bits);
    }
}

// func_80021D64 (write_rope_render_modes)
// Write the display-list commands that draw the three rope strands of one ring side: render
// mode (depending on whether a screen tint is active), then two triangle commands per strand
// with vertex indices stepping by 8, and the closing commands.
void gea_write_rope_render_modes(P<void> commands) {
    u32 g = commands.a;

    nm::view::GfxView(g)[0].w0() = (s32)0xD9FFF9FF;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = (s32)0xE200001C;
    nm::view::GfxView(g)[1].w1() = 0x0F0A4000;
    // Always use the 2-cycle screen-tint combiner so ring ropes respond live to
    // entrance lighting, blackouts, show openings, and pyro flashes even when the
    // ring was built before tint_flag became non-zero (neutral light_colour 0x80
    // sets PRIM=0 -> exact untinted SHADE, and a1=COMBINED keeps alpha solid).
    nm::view::GfxView(g)[2].w0() = (s32)0xFC45FEA3;
    nm::view::GfxView(g)[2].w1() = (s32)0xF0FFF838;
    nm::view::GfxView(g)[3].w0() = (s32)0xE3000A01;
    nm::view::GfxView(g)[3].w1() = 0x100000;

    // Two triangles per rope strand.
    u32 cur = g + 0x20;
    s32 t2 = 4;
    s32 t3 = 6;
    s32 t4 = 0x1C;
    s32 t5 = 0x1E;
    s32 t6 = 2;
    s32 t7 = 0x18;
    s32 t8 = 0x1A;
    for (s32 i = 0; i < 3; ++i, cur += 0x10) {
        s32 a0 = t3 & 0xFF;
        s32 v1 = t4 & 0xFF;
        nm::view::GfxView(cur)[0].w0() = ((t2 & 0xFF) << 16) | (a0 << 8) | v1 | 0x06000000;
        nm::view::GfxView(cur)[0].w1() = (a0 << 16) | (v1 << 8) | (t5 & 0xFF);
        s32 a0_2 = t6 & 0xFF;
        s32 a1_2 = t7 & 0xFF;
        s32 a2 = t8 & 0xFF;
        nm::view::GfxView(cur)[1].w0() = (((i * 8) & 0xFF) << 16) | (a0_2 << 8) | a1_2 | 0x06000000;
        nm::view::GfxView(cur)[1].w1() = (a0_2 << 16) | (a1_2 << 8) | a2;
        t2 += 8; t3 += 8; t4 += 8; t5 += 8;
        t6 += 8; t7 += 8; t8 += 8;
    }

    nm::view::GfxView(cur)[0].w0() = (s32)0xE7000000;
    nm::view::GfxView(cur)[0].w1() = 0;
    nm::view::GfxView(cur)[1].w0() = (s32)0xD9FFFFFF;
    nm::view::GfxView(cur)[1].w1() = 0x400;
    nm::view::GfxView(cur)[2].w0() = (s32)0xDF000000;
    nm::view::GfxView(cur)[2].w1() = 0;
}

// func_800F9288 (ai_try_pin)
// AI: decide whether to go for a pin now. Requires a pin-capable situation and rules, both
// men legal and the target's spirit low enough. Pins at once when flagged or the target is
// nearly out of stamina; otherwise rolls chances that grow with match time and the punishment
// the target has taken. Returns 1 when a pin plan was set.
s32 gea_ai_try_pin(void) {
    // Preconditions: position bits, pinfall rules, legal men, target spirit.
    u16 pbits = nm::view::AiRecordView(nm::ai_record_now()).place_bits();
    if (!(pbits & 0x101U)) {
        return 0;
    }
    if (!((pbits & 1U) || (nm::match_rules() & 0x4000)) || !(nm::match_rules() & 0x20)) {
        return 0;
    }
    u32 man = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if (!(nm::view::WrestlerView(man).control_flags() & 0x10U) || !(nm::view::WrestlerView(nm::ai_target_now()).control_flags() & 0x10U)) {
        return 0;
    }
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(rec).target_spirit_estimate() >= 0x51) {
        return 0;
    }

    // Certain pin: special flag or plan, or a very tired target.
    s32 force_pin = 0;
    if ((nm::view::WrestlerView(man).flags_8c() & 4U) || (nm::view::AiRecordView(rec).plan() == 0x74)) {
        force_pin = 1;
    }
    if ((nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() < 0x1E) && (nm::view::WrestlerView(nm::ai_wrestler_now()).flags_8c() & 2U)) {
        force_pin = 1;
    }
    if (force_pin != 0) {
        if (native::ai_ground_move_pins() == 0) {
            native::ai_set_plan_with_follow_up(0x6E, 8);
        } else {
            native::ai_set_plan(0x18);
        }
        return 1;
    }

    // Otherwise a time-scaled chance, then a second chance scaled by punishment taken.
    if (nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() < 0x28) {
        s32 mins = nm::match_minutes();
        s32 ch1 = (nm::time_limit() == 1) ? (mins * 0xC8) : (mins * 0x64);
        if (native::core_chance_in_1000(ch1) != 0) {
            u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
            bool ready = (nm::f64_90_6() < (f64)(f32)nm::view::AiRecordView(nm::ai_record_now()).target_down_time()) ||
                         (nm::view::WrestlerView(tgt).punishment_count() >= 0x1E) ||
                         (nm::view::WrestlerView(tgt).state() == 0x2E);
            if (ready) {
                s32 pcnt = (s32)nm::view::WrestlerView(nm::ai_target_now()).punishment_count() * 0x14;
                s32 mterm = (nm::time_limit() == 1) ? (nm::match_minutes() * 0x19) : (nm::match_minutes() * 0xF);
                s32 ch2 = pcnt + (mterm * 2);
                u32 man2 = nm::ref<u32>(nm::addr::ai_wrestler_now);
                u16 fl8c = nm::view::WrestlerView(man2).flags_8c();
                if (fl8c & 1U) {
                    ch2 = LIFT_TRUNC_W_D((f64)ch2 * nm::f64_1p5_7());
                }
                if ((*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)(s32)nm::view::WrestlerView(man2).slot()) != 0) && (fl8c & 2U)) {
                    ch2 = LIFT_TRUNC_W_D((f64)ch2 * nm::f64_1p5_8());
                }
                if (native::core_chance_in_1000(ch2) != 0) {
                    if (native::ai_ground_move_pins() != 0) {
                        native::ai_set_plan(0x18);
                    } else {
                        native::ai_set_plan_with_follow_up(0x6E, 8);
                    }
                    return 1;
                }
            }
        }
    }
    return 0;
}

// func_8011B760 (music_entry_by_id)
// Look up entrance music entry `id` in the music list file. Copies its id byte and name to
// `out` when found and returns its index among the entries not listed in `unlocked`
// (i.e. its position in the visible list).
s32 gea_music_entry_by_id(s32 id, P<u8> out, s32 count, P<s16> unlocked) {
    u32 file = (u32)native::qcs_load_page_text_file(0x4A53);
    u32 p = file + 9;
    s32 lim = (unlocked.a != 0) ? count : 0;
    s32 total = (s32)nm::view::DataTableHeaderView(file).count_byte();

    s32 i = 0;
    s32 visible_idx = 0;
    // Walk the entries (id byte + zero-terminated name) until the id matches.
    while (i < total) {
        s32 entry_id = (s32)*P<u8>(p);
        if (id == entry_id) {
            break;
        }
        s32 j = 0;
        u32 u_at = unlocked.a;
        while (j < lim) {
            if ((s32)*P<s16>(u_at) == entry_id) {
                break;
            }
            ++j;
            u_at += 2;
        }
        if (j == lim) {
            ++visible_idx;
        }
        ++p;
        if (*P<u8>(p) != 0) {
            do {
                ++p;
            } while (*P<u8>(p) != 0);
        }
        ++p;
        ++i;
    }

    if (i != total) {
        *P<u8>(out.a) = *P<u8>(p);
        u32 str = p + 1;
        s32 len = native::str_length((s32)str);
        native::mem_copy_memory((s32)str, (s32)(out.a + 1), len + 1);
    }
    return visible_idx;
}

// func_8011B87C (video_entry_by_id)
// Same lookup as gea_music_entry_by_id, for the entrance video list file.
s32 gea_video_entry_by_id(s32 id, P<u8> out, s32 count, P<s16> unlocked) {
    u32 file = (u32)native::qcs_load_page_text_file(0x4A54);
    u32 p = file + 9;
    s32 lim = (unlocked.a != 0) ? count : 0;
    s32 total = (s32)nm::view::DataTableHeaderView(file).count_byte();

    s32 i = 0;
    s32 visible_idx = 0;
    // Walk the entries (id byte + zero-terminated name) until the id matches.
    while (i < total) {
        s32 entry_id = (s32)*P<u8>(p);
        if (id == entry_id) {
            break;
        }
        s32 j = 0;
        u32 u_at = unlocked.a;
        while (j < lim) {
            if ((s32)*P<s16>(u_at) == entry_id) {
                break;
            }
            ++j;
            u_at += 2;
        }
        if (j == lim) {
            ++visible_idx;
        }
        ++p;
        if (*P<u8>(p) != 0) {
            do {
                ++p;
            } while (*P<u8>(p) != 0);
        }
        ++p;
        ++i;
    }

    if (i != total) {
        *P<u8>(out.a) = *P<u8>(p);
        u32 str = p + 1;
        s32 len = native::str_length((s32)str);
        native::mem_copy_memory((s32)str, (s32)(out.a + 1), len + 1);
    }
    return visible_idx;
}

// func_8011E9C0 (draw_framed_row)
// Draw a row's box frame. For label 0x8126 the frame rectangle is interpolated from the
// menu box toward its off-screen position by the row's slide offset before being drawn;
// other rows only emit a sync command. Label 0x8109 never loads the frame picture.
static void gea_draw_menu_frame_dl(u32& dl, s32 top, s32 bottom, s32 left, s32 right, s32 phase) {
    top -= 4;
    bottom += 4;
    left -= 4;
    right += 4;
    native::core_add_table_wobble_native(phase, left, right, top, bottom);

    const s32 xs[4] = { left, left + 0xC, right - 0xC, right };
    const s32 ys[4] = { top, top + 0xC, bottom - 0xC, bottom };

    u32 gfx = dl;
    s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::GfxView(gfx).w0() = 0x01010020;
    nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx_cur);

    for (s32 i = 0; i < 4; ++i) {
        for (s32 j = 0; j < 4; ++j) {
            s32 vtx = nm::menu_vertex_cursor();
            nm::menu_vertex_cursor() = vtx + 0x10;
            s32 tex_t = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)i);
            s32 tex_s = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)j);
            native::ovl_init_sprite_rect(vtx, xs[j], ys[i], tex_s, tex_t);
        }
    }
    dl = gfx + 8u;
}

[[gnu::noinline]] static s32 gea_slide_frame_edge(s32 rest, s32 target, f64 t, f64 inv) {
    const f64 r = static_cast<f64>(rest);
    return LIFT_TRUNC_W_D(r + ((static_cast<f64>(target) - r) * t * inv));
}

void gea_draw_framed_row(P<P<void>> display_list, P<void> row) {
    u32 r = row.a;
    u32 dl_cursor = *P<u32>(display_list.a);

    if (nm::view::MenuRowView(r).label() != 0x8109U) {
        s32 loaded = native::gta_load_menu_picture_block_dl(dl_cursor, (s32)nm::frame_picture());
        if (loaded != 0 && nm::view::MenuRowView(r).label() == 0x8126U) {
            u32 g = dl_cursor;
            nm::view::GfxView(g)[0].w0() = (s32)0xFC5196A3;
            nm::view::GfxView(g)[0].w1() = 0x112CFE7F;
            nm::view::GfxView(g)[1].w0() = (s32)0xFA000000;
            nm::view::GfxView(g)[1].w1() = 0xFF;
            nm::view::GfxView(g)[2].w0() = (s32)0xE200001C;
            nm::view::GfxView(g)[2].w1() = 0x504240;
            nm::view::GfxView(g)[3].w0() = (s32)0xE3001001;
            nm::view::GfxView(g)[3].w1() = 0x8000;
            dl_cursor = g + 0x20u;

            // Slide the rectangle between its resting and off-screen positions, then draw the frame.
            const u32 box_src = nm::addr::menu_box_rects + static_cast<u32>((nm::view::MenuRowView(r).kind_data() & 0xFF) * 8);
            const s32 r0 = static_cast<s32>(nm::view::VertexView(box_src).x());
            const s32 r1 = static_cast<s32>(nm::view::VertexView(box_src).y());
            const s32 r2 = static_cast<s32>(nm::view::VertexView(box_src).z());
            const s32 r3 = static_cast<s32>(static_cast<s16>(nm::view::VertexView(box_src).flag()));
            s32 off = (s32)nm::view::MenuRowView(r).slide_offset();
            if (off <= 0) {
                off += 0x7F;
            }
            const f64 t = (f64)off;
            const f64 inv = nm::f64_0p007874015748031496();
            const s32 top = gea_slide_frame_edge(r0, -12, t, inv);
            const s32 bottom = gea_slide_frame_edge(r1, 180, t, inv);
            const s32 left = gea_slide_frame_edge(r2, -132, t, inv);
            const s32 right = gea_slide_frame_edge(r3, 132, t, inv);
            gea_draw_menu_frame_dl(dl_cursor, top, bottom, left, right, (s32)nm::view::MenuRowView(r).wobble_phase());
            *P<u32>(display_list.a) = dl_cursor;
            return;
        }
    }

    u32 g = dl_cursor;
    nm::view::GfxView(g)[0].w0() = (s32)0xDF000000;
    nm::view::GfxView(g)[0].w1() = 0;
    *P<u32>(display_list.a) = g + 8u;
}

// func_80120024 (select_pick_and_edit)
// Select-screen handler for picking a superstar to edit. After a confirmed pick, loads that
// superstar into the editor and moves on; A confirms the highlighted box, B backs out.
// Returns 1 when no input was handled.
s32 gea_select_pick_and_edit(P<void> editor) {
    u32 ed = editor.a;
    s32 confirmed = nm::select_confirmed();
    // Pick already confirmed: load the superstar and go to the edit pages.
    if (confirmed == 1) {
        s32 sup = nm::view::EditorStateView(ed).superstar();
        s32 cos = nm::view::EditorStateView(ed).costume();
        const bool native_editable = (sup >= 0xA00 || arcade_builtin_is_native_editable(static_cast<uint16_t>(sup)));
        native::chs_load_superstar_into_editor((s32)ed, sup, cos);
        if (native_editable) {
            native::caw_editor_open(sup, cos, 0u, false);                      // [CAW-EXT E1] (its looks buffer is not known here)
        }
        // Mode 2: full edit (Stock NM, NM+, CAW). Mode 3: moveset/style/params/allies editable, Appearance/Profile VIEW ONLY.
        s32 kind = native_editable ? 2 : 3;
        nm::view::EditorStateView(ed).edit_mode() = (s8)kind;
        native::mn_remember_select_superstar(nm::view::EditorStateView(ed).superstar(), nm::view::EditorStateView(ed).costume());
        nm::ref<u32>(nm::addr::superstar_select_next_page) = ed + 0x70;
        nm::superstar_select_back_page() = 0;
        nm::superstar_select_step() = 3;
        return 0;
    }

    // A: confirm with cursor glide and sound. B: return to the previous page.
    u16 pressed = nm::view::EditorStateView(ed).pressed();
    if (pressed & 0x8000U) {
        native::sls_select_cursor_glide(confirmed & 0xFF);
        u32 page = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 box = nm::view::EditorPageView(page).cursor();
        s32 half = (s32)nm::select_box_half();
        native::gea_select_box_highlight(box, half, 0, -1);
        nm::page_input_delay() = 0xF;
        nm::select_pick_made() = 1;
        native::menu_play_sound_panned(0x402, 0x80);
        nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
        nm::select_confirmed() = 1;
        return 0;
    } else if (pressed & 0x4000U) {
        native::caw_editor_close();                                            // [CAW-EXT E2]
        native::menu_play_sound_panned(0x403, 0x80);
        u32 page = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 back = nm::view::EditorPageView(page).back_page();
        nm::ref<u32>(nm::addr::superstar_select_next_page) = 0;
        nm::superstar_select_step() = 3;
        nm::superstar_select_back_page() = back;
        return 0;
    } else {
        return 1;
    }
}

// func_80123FDC (wrestler_state_38_39_weapon_strike)
// Wrestler states 38/39: swinging a held weapon. Phase 0 starts the swing animation and
// move for the weapon kind (state 39 uses the alternative swing), phase 1 looks for a
// target in reach and applies the strike, phase 2 lets the animation finish.
void gea_wrestler_state_38_39_weapon_strike(P<void> step) {
    u32 s = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();

    if (phase == 0) {
        s32 wkind = native::pmc_held_weapon_kind(P<void>(man));
        u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        s32 st = nm::view::WrestlerView(w).state();
        s32 file = (wkind * 5) + 0x30CA;
        s32 move = 0x6B;
        if (st == 0x27) {
            file = (wkind * 5) + 0x30CB;
            move = 0x6C;
        }
        native::ama_start_animation((s32)w, file, 3);
        native::wrs_set_current_move((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), move);
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        s32 next = nm::view::WrestlerView(cur).phase() + 1;
        nm::view::WrestlerView(cur).phase() = next;
    } else if (phase == 1) {
        s32 target = native::gla_find_strike_target((s32)man, 0, 3);
        if (target != -1) {
            u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
            s32 next = nm::view::WrestlerView(cur).phase() + 1;
            nm::view::WrestlerView(cur).phase() = next;
            native::glb_apply_strike_to_target((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), target, 0x200);
        }
        native::core_push_out_of_walls_striking((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a));
        native::maf_on_animation_ending((s32)s, 0);
    } else if (phase == 2) {
        native::core_push_out_of_walls_striking((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a));
        native::maf_on_animation_ending((s32)s, 0);
    } else {
    }
}

// func_80140A90 (open_superstar_editor)
// Open the superstar editor for select pick `pick`: allocate the working copies (costumes,
// move set, abilities, moves, looks), restore the superstar's parts, reset the nine editor
// rows and hide the spare ones, and arrange the last rows for the current select state.
// Returns the row mask 0x1F.
s32 gea_open_superstar_editor(s32 pick) {
    // Working buffers and the picked superstar's data.
    u32 rows = static_cast<u32>(nm::superstar_editor_screen_rows());
    nm::costume_copies() = static_cast<s32>(native::mem_heap_alloc(0x138).a);
    nm::moveset_copy() = static_cast<s32>(native::mem_heap_alloc(0xD8).a);
    nm::editor_abilities() = static_cast<s32>(native::mem_heap_alloc(0x6C).a);
    nm::editor_moves() = static_cast<s32>(native::mem_heap_alloc(0x160).a);
    nm::ref<s32>(nm::addr::editor_looks) = static_cast<s32>(native::mem_heap_alloc(0x3F).a);

    u32 pick_off = (u32)(pick * 0xC);
    s32 id = (s32)*P<s16>(nm::addr::select_picks + pick_off);
    nm::edit_costume_record() = nm::costume_copies() + ((s32)*P<u8>(nm::addr::select_pick_costume + pick_off) * 0x4E);

    native::rom_restore_editor_parts(id, -1, -1, 0x84);
    native::rom_restore_editor_parts((s32)*P<s16>(nm::addr::select_picks + pick_off), -1, -1, 0x1F);
    // [CAW-EXT E1] the costume's extended parts so far, as tokens in the editor's looks
    native::caw_editor_open(id, (s32)*P<u8>(nm::addr::select_pick_costume + pick_off),
                            static_cast<u32>(nm::ref<s32>(nm::addr::editor_looks)), true);
    native::ssd_load_parts_from_looks();
    nm::select_cursor_pick() = static_cast<u16>(pick);

    // Row visibility and layout; select state 4 hides rows and centres row 7.
    u32 r = rows;
    for (s32 i = 0; i < 9; ++i, r += 0x88) {
        nm::view::MenuRowView(r).flags() = (u16)(nm::view::MenuRowView(r).flags() & 0xFFF0U);
        native::mn_set_row_layer((s32)r, 0);
        nm::view::MenuRowView(r).y() = (f32)nm::view::MenuRowDefView(nm::view::MenuRowView(r).def()).y();
    }
    for (s32 i = 9; i < 0xE; ++i, r += 0x88) {
        nm::view::MenuRowView(r).flags() = (u16)(nm::view::MenuRowView(r).flags() | 1U);
    }

    nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).kind_data() = 0;
    if (nm::select_state() == 4) {
        u32 scr_rows = nm::view::ScreenRecordView(nm::addr::superstar_editor_screen_record).rows();
        nm::view::MenuRowView(scr_rows)[5].flags() = (u16)(nm::view::MenuRowView(scr_rows)[5].flags() | 1U);
        scr_rows = nm::view::ScreenRecordView(nm::addr::superstar_editor_screen_record).rows();
        nm::view::MenuRowView(scr_rows)[6].flags() = (u16)(nm::view::MenuRowView(scr_rows)[6].flags() | 1U);
        u32 def7 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).def()).a);
        u32 def8 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows)[8].addr()).def()).a);
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).label() = 0x63F;
        nm::view::MenuRowView(rows)[8].flags() = (u16)(nm::view::MenuRowView(rows)[8].flags() | 1U);
        nm::view::MenuRowView(rows)[7].x() = (f32)(((s32)*P<s16>(def7) + (s32)*P<s16>(def8)) / 2);
        nm::superstar_editor_screen_cursor() = 7;
    } else {
        u32 def7 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).def()).a);
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).label() = 0x642;
        nm::view::MenuRowView(rows)[8].flags() = (u16)(nm::view::MenuRowView(rows)[8].flags() & 0xFFF0U);
        nm::view::MenuRowView(rows)[7].x() = (f32)*P<s16>(def7);
        nm::superstar_editor_screen_cursor() = 0;
    }
    nm::entrant_swap_target_y() = 0;
    *P<s32>(nm::addr::editor_cursor_reset_word) = 0;
    return 0x1F;
}

// func_80146844 (update_scroll_list_arrows)
// Update the scroll list's up/down arrows and move the scroll bar handle to match the top
// row. Does nothing unless the list has more items than visible rows.
void gea_update_scroll_list_arrows(void) {
    native::caw_list_fix_items();                                              // [CAW-EXT G3]
    u8 ovf = static_cast<u8>(nm::scroll_list_overflows());
    if (ovf == 0) {
        return;
    }

    s32 track_len = nm::scroll_list_bar_track_length();
    s32 rows = nm::scroll_list_rows();
    s32 items = nm::scroll_list_items();
    s32 prod = track_len * rows;
    s32 bar_len = (items != 0) ? (s32)((s64)prod / (s64)items) : ((prod < 0) ? 1 : -1);
    s32 half_track = track_len >> 1;
    s32 max_scroll = items - rows;
    s32 half_bar = bar_len >> 1;
    s32 min_off = (half_bar - half_track) + 2;
    s32 range = (~min_off) + (half_track - half_bar);

    if (max_scroll != 0) {
        s32 top = nm::scroll_list_top();
        s32 num = top * range;
        s32 q = (s32)((s64)num / (s64)max_scroll);
        s32 bar_y = nm::scroll_list_bar_y();
        s32 dy = q + min_off;

        s32 up_cmd = (top == 0) ? 0x80 : 0x8005;
        native::gwm_menu_widget_command(2, 0x14, 0, up_cmd, 0, 0);

        s32 down_cmd = (nm::scroll_list_bottom() == (nm::scroll_list_items() - 1)) ? 0x80 : 0x8005;
        native::gwm_menu_widget_command(2, 0x15, 0, down_cmd, 0, 0);

        s32 bar_x = nm::scroll_list_bar_x();
        native::gwm_menu_widget_command(2, 0x12, 2, bar_x, dy + bar_y, 0);
    }
}

// func_800F0EA0 (draw_big_font_text_at)
// Draw a big-font text picture at (x, y). scale is 8.8 fixed point; flags choose horizontal
// (0x800 centre, 0x100 right) and vertical (0x400 centre, 0x200 bottom) alignment. Text wider
// than 384 pixels is clamped to the screen's safe width.
void gea_draw_big_font_text_at(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 scale, s32 flags) {
    if (text == 0) {
        return;
    }
    u32 dl = *P<u32>(display_list.a);

    u32 tex = (u32)native::agm_big_font_text_picture(text);
    if (tex == 0) {
        return;
    }

    // Scaled size and aligned position.
    s32 sw = (s32)nm::view::TextTextureView(tex).width() * scale;
    s32 w_adj = (sw < 0) ? (sw + 0xFF) : sw;
    s32 draw_w = w_adj >> 8;

    s32 sh = (s32)nm::view::TextTextureView(tex).height() * scale;
    s32 h_adj = (sh < 0) ? (sh + 0xFF) : sh;
    s32 draw_h = h_adj >> 8;

    s32 dx = x;
    s32 dy = y;
    if (draw_w >= 0x180) {
        dx = 0x30;
        draw_w = 0x180;
    } else if (flags & 0x800) {
        dx -= (draw_w + (s32)((u32)w_adj >> 31)) >> 1;
    } else if (flags & 0x100) {
        dx -= draw_w;
    }
    if (flags & 0x400) {
        dy -= (draw_h + (s32)((u32)draw_h >> 31)) >> 1;
    } else if (flags & 0x200) {
        dy -= draw_h;
    }

    // Render state, then scaled or 1:1 tile drawing.
    u32 g = dl;
    nm::view::GfxView(g)[0].w0() = (s32)0xFC5196A3;
    nm::view::GfxView(g)[0].w1() = 0x112CFE7F;
    nm::view::GfxView(g)[1].w0() = (s32)0xFD100000;
    nm::view::GfxView(g)[1].w1() = 0x1031B4;
    nm::view::GfxView(g)[2].w0() = (s32)0xE8000000;
    nm::view::GfxView(g)[2].w1() = 0;
    nm::view::GfxView(g)[3].w0() = (s32)0xF5000100;
    nm::view::GfxView(g)[3].w1() = 0x07000000;
    nm::view::GfxView(g)[4].w0() = (s32)0xE6000000;
    nm::view::GfxView(g)[4].w1() = 0;
    nm::view::GfxView(g)[5].w0() = (s32)0xF0000000;
    nm::view::GfxView(g)[5].w1() = 0x0703C000;
    nm::view::GfxView(g)[6].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[6].w1() = 0;
    nm::view::GfxView(g)[7].w0() = (s32)0xE3000C00;
    dl = g + 0x40u;

    if (draw_w >= 0x180 || scale != 0x100) {
        nm::view::GfxView(g)[7].w1() = 0x80000;
        native::rom_draw_image_in_tiles_scaled_dl(dl, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(tex).picture()).a), 0, dx, dy, (s32)nm::view::TextTextureView(tex).width(), (s32)nm::view::TextTextureView(tex).height(), draw_w, draw_h, (s32)nm::view::TextTextureView(tex).pitch());
    } else {
        nm::view::GfxView(g)[7].w1() = 0;
        native::htm_draw_image_in_tiles_dl(dl, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(tex).picture()).a), 0, dx, dy, (s32)nm::view::TextTextureView(tex).pitch(), (s32)nm::view::TextTextureView(tex).height(), (s32)nm::view::TextTextureView(tex).width(), (s32)nm::view::TextTextureView(tex).height());
    }
    *P<u32>(display_list.a) = dl;
}

// func_80106E20 (draw_credits_roll)
// Draw the visible rows of the scrolling credits as left/right (or centred) text sprites.
// Returns 1 when the roll is about to end, -1 once it has scrolled past the end (and the
// intro entry's end time is extended), 0 otherwise.
s32 gea_draw_credits_roll(void) {
    s32 mark_y = 0;
    s32 scroll = (nm::intro_time() - nm::credits_start_time()) / 6;
    s32 row_y = 0x78;
    u32 row = nm::addr::credits_roll_rows;
    s32 result = 0;

    // Walk the row table; 0xFFFF marks the loop point, other rows are drawn when on screen.
    while (*P<u16>(row) != 0U || nm::view::CreditsRowView(row).right_id() != 0U) {
        u16 left_id = *P<u16>(row);
        s32 y = row_y - scroll;
        if (left_id == 0xFFFFU) {
            mark_y = row_y;
        } else if ((u32)(y + 0x18) < 0x108U) {
            if (left_id != 0U) {
                s32 centered = (s32)(nm::view::CreditsRowView(row).flags() & 0x1000U);
                s32 lx = centered ? 0xF0 : 0xEC;
                s32 lflags = centered ? 0x801 : 0x101;
                native::hooks_sprite_request((s32)left_id, lx, y, 0x30, lflags);
            }
            u16 right_id = nm::view::CreditsRowView(row).right_id();
            if (right_id != 0U) {
                s32 centered = (s32)(nm::view::CreditsRowView(row).flags() & 0x1000U);
                s32 rx = centered ? 0xF0 : 0xF4;
                s32 rflags = centered ? 0x801 : 1;
                native::hooks_sprite_request((s32)right_id, rx, y, 0x30, rflags);
            }
        }
        row_y += (s32)(nm::view::CreditsRowView(row).flags() & 0xFFFU);
        row += 6;
    }

    // End-of-roll detection relative to the mark or the last row.
    s32 step = (s32)nm::view::IntroEntryView(nm::intro_entry_now()).step();
    if (step == 0) {
        row_y = mark_y;
    }
    if (row_y < (scroll + 0xA)) {
        if (row_y >= scroll) {
            result = 1;
        } else {
            if (step != 0) {
                scroll -= mark_y;
            }
            nm::intro_entry_end() = nm::intro_entry_end() + (scroll * 6);
            result = -1;
        }
    }
    return result;
}

// func_80107D84 (draw_entrance_caption_texts)
// Draw the entrance caption: frame, the wrestler's name, and above/below it either the
// partner's name, a header line, the belt he carries (title matches) or his nickname.
// `level` is the fade alpha; the display-list cursor at *list is advanced.
void gea_draw_entrance_caption_texts(P<P<void>> list, s32 x, s32 y, s32 level, s32 name_text, s32 partner_text, s32 style, s32 flags) {
    s32 text_y = y;
    const bool skip_name_and_nick = (flags & 0x1000) != 0;
    const s32 slot = nm::entrant_word() >> 8;
    const s32 sup = native::wr_match_slot_superstar(slot);
    const s32 cos = native::wr_match_slot_costume(slot);
    const s32 arena_choice = arcade_name_art_active_arena_choice((s32)nm::venue());
    const bool ws = arcade_name_art_widescreen();
    const float alpha = float(level) / 255.0f;

    auto emit_fullscreen_art = [&](const std::filesystem::path& p, bool is_16x9) {
        u32 gcur = *P<u32>(list.a);
        arcade_hd::OverlayCmd c;
        c.path = p;
        c.alpha = alpha;
        if (is_16x9) {
            c.flags = arcade_hd::FULL_VIEWPORT;
        } else {
            c.x0 = 0.0f; c.y0 = 0.0f; c.x1 = 480.0f; c.y1 = 240.0f;
            c.flags = arcade_hd::NONE;
        }
        nm::view::GfxView(gcur).w0_u() = arcade_hd::G_EX_HD_OVERLAY;
        nm::view::GfxView(gcur).w1_u() = arcade_view_queue_hd_overlay(c);
        *P<u32>(list.a) = gcur + 8u;
    };

    bool text_state_ready = false;
    auto ensure_text_state = [&]() {
        if (text_state_ready) return;
        text_state_ready = true;
        u32 g = *P<u32>(list.a);
        nm::view::GfxView(g)[0].w0() = (s32)0xFA000000;
        nm::view::GfxView(g)[0].w1() = level & 0xFF;
        nm::view::GfxView(g)[1].w0() = (s32)0xDE000000;
        nm::view::GfxView(g)[1].w1() = (s32)nm::addr::entrance_caption_frame_list;
        *P<u32>(list.a) = g + 0x10;
        native::awa_load_shared_palette(P<P<s32>>(list.a));
    };

    // Name line and its companion (partner or header) with layout-specific offsets.
    s32 name_pic = 0;
    s32 name_y = text_y + 5;
    if (partner_text != 0) {
        const bool is_mgr = (flags & 0x100) != 0;
        const s32 pslot = is_mgr ? (slot + 2) : (slot ^ 1);
        const s32 psup = native::wr_match_slot_superstar(pslot);
        const s32 pcos = native::wr_match_slot_costume(pslot);
        bool p16 = false;
        const std::filesystem::path part_art = arcade_name_art_entrance_partner((u16)psup, pcos, arena_choice, !is_mgr, ws, &p16);
        if (!part_art.empty()) {
            emit_fullscreen_art(part_art, p16);
            if (!is_mgr) text_y += 2;
        } else {
            ensure_text_state();
            if (is_mgr) {
                s32 ppic = native::tfs_menu_text_picture(partner_text, style | 0x8000);
                native::rom_draw_text_picture_fitted((s32)list.a, ppic, x, text_y + 0xC, 0xA0, 0xB);
            } else {
                s32 ppic = native::tfs_menu_text_picture(partner_text, style | 0x8000);
                native::rom_draw_text_picture_fitted((s32)list.a, ppic, x, text_y + 8, 0xA0, 0x10);
                text_y += 2;
            }
        }
        if (!skip_name_and_nick) {
            ensure_text_state();
            name_pic = native::tfs_menu_text_picture(name_text, style | 0x8000);
            name_y = text_y - 3;
        }
    } else if (!(flags & 0x200)) {
        if (!skip_name_and_nick) {
            ensure_text_state();
            name_pic = native::tfs_menu_text_picture(name_text, style | 0x8000);
            name_y = text_y + 5;
        }
    } else {
        bool r16 = false;
        const std::filesystem::path ref_art = arcade_name_art_entrance_special_ref(arena_choice, ws, &r16);
        if (!ref_art.empty()) {
            emit_fullscreen_art(ref_art, r16);
        } else {
            ensure_text_state();
            s32 st2 = style | 0x8000;
            s32 hdr_str = native::story_card_text(0xF0EF);
            s32 hdr_pic = native::tfs_menu_text_picture(hdr_str, st2);
            native::rom_draw_text_picture_fitted((s32)list.a, hdr_pic, x, text_y - 0xA, 0x8C, 0xA);
        }
        if (!skip_name_and_nick) {
            ensure_text_state();
            name_pic = native::tfs_menu_text_picture(name_text, style | 0x8000);
            name_y = text_y + 0xA;
        }
    }
    if (!skip_name_and_nick) {
        ensure_text_state();
        native::rom_draw_text_picture_fitted((s32)list.a, name_pic, x, name_y, 0xA0, 0x10);
    }

    // Extra line: carried belt in a title match, otherwise the nickname.
    if (!(flags & 0x200)) {
        if (nm::title_on_the_line() >= 0) {
            s32 belt = native::sls_carried_belt(sup, cos);
            if (belt >= 0) {
                bool b16 = false;
                const std::filesystem::path belt_art = arcade_name_art_entrance_title(belt, arena_choice, ws, &b16);
                if (!belt_art.empty()) {
                    emit_fullscreen_art(belt_art, b16);
                } else {
                    ensure_text_state();
                    s32 bstr = native::belts_active_is_non_wwf()
                        ? native::belts_active_title_rdram(true)
                        : native::story_card_text((s32)*P<u16>(nm::addr::entrance_caption_belt_texts + (u32)(belt * 2)));
                    s32 bpic = native::tfs_menu_text_picture(bstr, style | 0x8000);
                    native::rom_draw_text_picture_fitted((s32)list.a, bpic, x, text_y - 0x10, 0xA0, 0xB);
                }
            }
        } else if (!skip_name_and_nick) {
            s32 nick = native::mn_superstar_nickname(sup, cos);
            if (native::str_length(nick) != 0) {
                ensure_text_state();
                s32 npic = native::tfs_menu_text_picture(nick, style | 0x8000);
                native::rom_draw_text_picture_fitted((s32)list.a, npic, x, text_y - 0xE, 0xA0, 0xB);
            }
        }
    }

    if (text_state_ready) {
        u32 g2 = *P<u32>(list.a);
        nm::view::GfxView(g2).w0() = (s32)0xE7000000;
        nm::view::GfxView(g2).w1() = 0;
        *P<u32>(list.a) = g2 + 8;
    }
}

// func_801210C4 (draw_row_kind_33)
// Draw menu row kind 33: eight superstar cards in the wide layout, 16 pixels apart, starting
// at the row's label index, plus the scroll bar for the list.
void gea_draw_row_kind_33(P<s32> display_list, P<void> row) {
    u32 r = row.a;
    u32 dl = static_cast<u32>(*P<s32>(display_list.a));
    s32 label_idx = (s32)nm::view::MenuRowView(r).label_index();

    s32 y_off = -0x10;
    for (s32 i = 0; i < 8; ++i, y_off += 0x10) {
        u32 tbl = nm::ref<u32>(nm::addr::superstar_side_table_b);
        s32 ord = (s32)*P<u8>(tbl + (u32)(label_idx + i));
        native::otf_draw_select_superstar_card_ovl_c_dl(dl, row, ord, y_off, 1);
    }

    u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
    s32 x0 = (s32)nm::view::RowStylePointView(pts)[9].x();
    pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
    s32 x1 = (s32)nm::view::RowStylePointView(pts)[10].x();
    pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
    s32 y0 = (s32)nm::view::RowStylePointView(pts)[9].y() - 0x10;
    pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
    s32 y1 = (s32)nm::view::RowStylePointView(pts)[10].y() + 0x60;

    s32 kd = (s32)nm::view::MenuRowView(r).kind_data();
    native::rom_draw_scroll_bar_dl(dl, label_idx, 8, kd, x0, x1, y0, y1);

    *P<s32>(display_list.a) = static_cast<s32>(dl);
}

// func_80128770 (count_down_grapple_tie_up)
// Count down a grapple tie-up for the attacker. When the timer expires (immediately if play
// is on hold or only R is held) the release animation for the grab type starts and 2 is
// returned; a taunt input on a front grapple returns 1 and flags it; otherwise returns 1
// when an attack button was pressed, else 0.
s32 gea_count_down_grapple_tie_up(P<void> step) {
    s32 file = 0;
    u32 s = step.a;

    if (native::pmc_match_play_on_hold() != 0) {
        nm::view::WrestlerView(nm::view::StepContextView(s).his_record()).slide_steps() = 0U;
    }
    if ((nm::view::StepContextView(s).buttons() & 0xC030U) == 0x10U) {
        nm::view::WrestlerView(nm::view::StepContextView(s).his_record()).slide_steps() = 0U;
    }

    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    s32 next_steps = (s32)static_cast<u16>(nm::view::WrestlerView(man).slide_steps()) - 1;
    nm::view::WrestlerView(man).slide_steps() = (u16)next_steps;

    // Timer ran out: play the break animation for this kind of grab.
    if (next_steps & 0x8000) {
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        s32 gflags = nm::view::WrestlerView(cur).grab_flags();
        if (gflags & 0x800) {
            file = (gflags & 0x80) ? 0x2E87 : 0x2E83;
        }
        if (gflags & 0x100) {
            file = (gflags & 0x80) ? 0x2E8F : 0x2E8B;
        }
        if (gflags & 0x200) {
            file = 0x2E93;
        }
        if (gflags & 0x400) {
            file = 0x2E97;
        }
        native::ama_start_animation((s32)cur, file, 1);
        return 2;
    }

    if (nm::view::StepContextView(s).taunt_input() != 0) {
        if (native::hiac_try_omg4_wall_break_from_step(static_cast<u32>(s))) {
            return 1;
        }
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        s32 gflags = nm::view::WrestlerView(cur).grab_flags();
        if (gflags & 1) {
            nm::view::WrestlerView(cur).grab_flags() = gflags | 0x400000;
            return 1;
        }
    }
    return static_cast<s32>(((nm::view::StepContextView(s).controls_pressed() & 0xC02DU) != 0U) ? 1 : 0);
}

// func_80128A3C (draw_text_list_row)
// Draw a row of the appearance parts list: backing picture (dimmed when unlit), optional
// highlight bar, the part's title, and its current value as text, a letter/number label or
// a list string depending on the row's kind data.
void gea_draw_text_list_row(P<P<void>> display_list, P<void> row, s32 index) {
    // Row data and the text list entry for the current value.
    u32 r = row.a;
    u32 g = *P<u32>(display_list.a);
    u32 part_off = (u32)(index * 0xA);
    u32 part_entry = nm::addr::parts_page_part_table + part_off;
    s32 list_base = (s32)nm::view::PartChoiceEntryView(part_entry).label();
    s32 list_off = (s32)nm::view::MenuRowView(r).word_78();
    u32 list_entry = nm::addr::parts_page_text_list_entries + (u32)((list_base + list_off) * 8);

    nm::view::GfxView(g).w0() = (s32)0xFC5196A3;
    nm::view::GfxView(g).w1() = 0x112CFE7F;
    u32 dl = g + 8u;

    if (nm::view::MenuRowView(r).unlit() != 0) {
        dl = g + 0x10u;
        native::ui_write_grey_prim_colour((s32)(g + 8), (s32)nm::view::MenuRowView(r).unlit(), (s32)nm::view::MenuRowView(r).alpha());
    }

    // Backing quad and highlight.
    u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
    s32 x0 = (s32)nm::view::RowStylePointView(pts).x();
    s32 y0 = (s32)nm::view::RowStylePointView(pts).y();
    s32 x1 = (s32)nm::view::RowStylePointView(pts)[3].x();
    s32 y1 = (s32)nm::view::RowStylePointView(pts)[3].y();
    native::core_add_table_wobble_native((s32)nm::view::MenuRowView(r).wobble_phase(), x0, x1, y0, y1);
    native::eng_draw_picture_in_quad_dl(dl, 0x4F, x0, x1, y0, y1);

    if (nm::view::MenuRowView(r).unlit() != 0) {
        u32 g2 = dl;
        dl = g2 + 8u;
        native::ui_write_grey_prim_colour((s32)g2, 0, (s32)nm::view::MenuRowView(r).alpha());
    }
    if ((nm::view::MenuRowView(r).kind_data() & 0x8000U) && (nm::view::PartChoiceEntryView(part_entry).kind() >= 2) &&
        (native::util_always_zero_800E7180() >= 2)) {
        *P<u32>(display_list.a) = dl;
        native::hfs_draw_list_highlight_bar((s32)display_list.a, (s32)r);
        dl = *P<u32>(display_list.a);
    }

    // Title text in the left span.
    native::awa_load_shared_palette_dl(dl);
    s32 title_pic = native::ui_text_id_picture((s32)*P<u16>(nm::addr::parts_page_part_table + part_off), 0x8030);
    if (title_pic != 0) {
        u32 p2 = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
        x0 = (s32)nm::view::RowStylePointView(p2).x();
        y0 = (s32)nm::view::RowStylePointView(p2).y();
        x1 = (s32)nm::view::RowStylePointView(p2)[1].x();
        y1 = (s32)nm::view::RowStylePointView(p2)[1].y();
        s32 narrow = native::qcs_narrow_span_to_width_native(P<void>(title_pic), x0, x1, 0x50);
        native::rom_draw_menu_picture_in_span_dl(dl, P<void>(title_pic), x0, x1, y0, y1, 0, narrow);
    }

    // Value in the right span.
    u16 kd = nm::view::MenuRowView(r).kind_data();
    if (kd & 0x8000U) {
        s32 val_pic = native::ui_text_id_picture((s32)nm::view::MenuCamStepView(list_entry).x(), 0x8030);
        if (val_pic != 0) {
            u32 p3 = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(r).style()).points()).a);
            x0 = (s32)nm::view::RowStylePointView(p3)[10].x();
            x1 = (s32)nm::view::RowStylePointView(p3)[11].x();
            s32 narrow = native::qcs_narrow_span_to_width_native(P<void>(val_pic), x0, x1, 0x90);
            native::rom_draw_menu_picture_in_span_dl(dl, P<void>(val_pic), x0, x1, y0, y1, 0, narrow);
        }
    } else if (nm::view::MenuCamStepView(list_entry).y() != 0U) {
        s32 idx = native::tfs_find_list_entry((s32)list_entry, (s32)kd);
        *P<u32>(display_list.a) = dl;
        native::awa_draw_letter_number_label((s32)display_list.a, (s32)r, idx, 0);
        dl = *P<u32>(display_list.a);
    } else {
        *P<u32>(display_list.a) = dl;
        native::awa_draw_list_string_picture((s32)display_list.a, (s32)r, (s32)kd, 0);
        dl = *P<u32>(display_list.a);
    }

    *P<u32>(display_list.a) = dl;
}

// func_80133988 (layout_rules_rows)
// Fill the rules page rows for the current match type: each row gets its option label and
// the stored rule choice (shown immediately when mode != 0); unused rows up to twelve are
// blanked. Returns the number of rows filled.
s32 gea_layout_rules_rows(s32 mode) {
    u32 rset = (u32)native::gam_rules_set_for_match_type();
    u32 set_off = (rset >> 6) & 0x3FCU;
    u32 label_at = *P<u32>(nm::addr::f64_230_3 + set_off);
    s32 count = (s32)(rset & 0xFFU);
    u32 row = static_cast<u32>(nm::rules_page_rows());

    s32 j = 0;
    for (s32 i = 0; i < count; ++i, ++j, row += 0x88, label_at += 2) {
        s32 rule_idx = static_cast<s32>(native::menu_set_option_row_label((s32)row, (s32)*P<u16>(label_at)));
        u8 choice = *P<u8>(nm::addr::rule_choices + (u32)rule_idx);
        nm::view::MenuRowView(row).stored_choice() = choice;
        s32 val = (s32)static_cast<s8>(nm::view::MenuRowView(row).stored_choice());
        nm::view::MenuRowView(row).value() = choice;
        nm::view::MenuRowView(row).choice() = choice;
        nm::view::MenuRowView(row).bar_position() = (s16)native::menu_scale_by_row_animation((s32)row, val);
        if (mode != 0) {
            nm::view::MenuRowView(row).alpha() = (s8)0xFF;
        }
        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);
    }

    s32 filled = j;
    for (; j < 0xC; ++j, row += 0x88) {
        nm::view::MenuRowView(row).label() = (s16)0xFFFF;
        nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 1U);
    }
    return static_cast<s32>(filled);
}

// func_8014227C (init_parts_page)
// Set up the appearance parts page: load the parts from the edited looks, show the value and
// button rows, hide the first eight list rows and rows 9-10, sync the choice bar of row 11,
// and arrange the last two rows depending on whether the pick is the edit buffer itself.
void gea_init_parts_page(void) {
    u32 rows = static_cast<u32>(nm::part_page_rows());
    native::ssd_load_parts_from_looks();

    // Row visibility.
    nm::view::MenuRowView(nm::view::MenuRowView(rows)[14].addr()).kind_data() = 0;
    nm::view::MenuRowView(rows)[11].flags() = (u16)(nm::view::MenuRowView(rows)[11].flags() & 0xFFF0U);
    nm::view::MenuRowView(rows)[12].flags() = (u16)(nm::view::MenuRowView(rows)[12].flags() & 0xFFF0U);
    nm::view::MenuRowView(rows)[13].flags() = (u16)(nm::view::MenuRowView(rows)[13].flags() & 0xFFF0U);
    nm::view::MenuRowView(rows)[14].flags() = (u16)(nm::view::MenuRowView(rows)[14].flags() & 0xFFF0U);
    nm::view::MenuRowView(rows)[15].flags() = (u16)(nm::view::MenuRowView(rows)[15].flags() & 0xFFF0U);
    nm::view::MenuRowView(rows)[9].flags() = (u16)(nm::view::MenuRowView(rows)[9].flags() | 1U);
    nm::view::MenuRowView(rows)[10].flags() = (u16)(nm::view::MenuRowView(rows)[10].flags() | 1U);

    u32 fl = static_cast<u32>(nm::part_page_rows()) + 0x4A;
    for (s32 i = 0; i < 8; ++i, fl += 0x88) {
        *P<u16>(fl) = (u16)(*P<u16>(fl) | 1U);
    }

    // Sync row 11's stored choice and bar position.
    u32 scr_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a);
    u32 row11 = scr_rows + 11 * 0x88;
    u8 ch = static_cast<u8>(nm::view::MenuRowView(row11).choice());
    s32 ch_s8 = (s32)nm::view::MenuRowView(row11).choice();
    nm::view::MenuRowView(row11).value() = ch;
    nm::view::MenuRowView(row11).stored_choice() = ch;
    nm::view::MenuRowView(row11).bar_position() = (s16)native::menu_scale_by_row_animation((s32)row11, ch_s8);

    // Bottom buttons: one centred button, or the two-button layout; set the starting cursor row.
    u32 rows4 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a);
    s32 cursor_row;
    if (native::menu_cursor_pick_not_edit_buffer() < 0) {
        u32 def14 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows4)[14].addr()).def()).a);
        u32 def15 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows4)[15].addr()).def()).a);
        nm::view::MenuRowView(nm::view::MenuRowView(rows4)[14].addr()).label() = 0x63F;
        nm::view::MenuRowView(rows4)[15].flags() = (u16)(nm::view::MenuRowView(rows4)[15].flags() | 1U);
        f32 mid_x = (f32)(((s32)*P<s16>(def14) + (s32)*P<s16>(def15)) / 2);
        nm::view::MenuRowView(rows4)[15].x() = mid_x;
        nm::view::MenuRowView(rows4)[14].x() = mid_x;
        cursor_row = 0xE;
    } else {
        u32 def14 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows4)[14].addr()).def()).a);
        u32 def15 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows4)[15].addr()).def()).a);
        nm::view::MenuRowView(nm::view::MenuRowView(rows4)[14].addr()).label() = 0x642;
        nm::view::MenuRowView(rows4)[15].flags() = (u16)(nm::view::MenuRowView(rows4)[15].flags() & 0xFFF0U);
        nm::view::MenuRowView(rows4)[14].x() = (f32)*P<s16>(def14);
        nm::view::MenuRowView(rows4)[15].x() = (f32)*P<s16>(def15);
        cursor_row = 0xB;
    }
    nm::parts_page_cursor_row() = (s16)cursor_row;
}

// func_800F13C4 (draw_thick_line)
// Draw a 4-pixel-thick line from (x0, y0) to (x1, y1) as a quad: the corners are offset
// two pixels to either side, perpendicular to the line's direction.
void gea_draw_thick_line(P<P<void>> list, s32 x0, s32 x1, s32 y0, s32 y1) {
    u32 g = *P<u32>(list.a);
    // Line angle in degrees and the perpendicular offsets on both sides.
    s32 a = native::glc_integer_atan2(x1 - x0, y1 - y0) * 0x168;
    if (a < 0) {
        a += 0xFFF;
    }
    s32 deg = a >> 12;
    f64 d2r = nm::f64_0p01745327777777778_2();

    f32 ang1 = (f32)((f64)(deg - 0x5A) * d2r);
    s32 dx1 = LIFT_TRUNC_W_S(2.0f * native::math_sinf(ang1));
    s32 px0 = x0 + dx1;
    s32 px2 = x1 + dx1;

    f32 ang2 = (f32)((f64)(deg + 0x5A) * d2r);
    s32 dx2 = LIFT_TRUNC_W_S(2.0f * native::math_sinf(ang2));
    s32 px1 = x0 + dx2;
    s32 px3 = x1 + dx2;

    s32 dy1 = LIFT_TRUNC_W_S(2.0f * native::math_cosf(ang1));
    s32 py0 = y0 + dy1;
    s32 py2 = y1 + dy1;

    s32 dy2 = LIFT_TRUNC_W_S(2.0f * native::math_cosf(ang2));
    s32 py1 = y0 + dy2;
    s32 py3 = y1 + dy2;

    nm::view::GfxView(g)[0].w0() = (s32)0xE7000000;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = 0x02180000;
    nm::view::GfxView(g)[1].w1() = (s32)((((u32)py0 << 18) >> 16) | ((u32)px0 << 18));
    nm::view::GfxView(g)[2].w0() = 0x02180002;
    nm::view::GfxView(g)[2].w1() = (s32)((((u32)py1 << 18) >> 16) | ((u32)px1 << 18));
    nm::view::GfxView(g)[3].w0() = 0x02180004;
    nm::view::GfxView(g)[3].w1() = (s32)((((u32)py2 << 18) >> 16) | ((u32)px2 << 18));
    nm::view::GfxView(g)[4].w0() = 0x02180006;
    nm::view::GfxView(g)[4].w1() = (s32)((((u32)py3 << 18) >> 16) | ((u32)px3 << 18));
    nm::view::GfxView(g)[5].w0() = 0x07000206;
    nm::view::GfxView(g)[5].w1() = 0x604;
    *P<u32>(list.a) = g + 0x30;
}

// func_8012B9E8 (draw_card_match_names)
// Draw the short names of the wrestlers in a card match. The match kind selects a layout
// table for two, three or four names; each entry gives the style points bounding one name.
void gea_draw_card_match_names(P<s32> arg0, s32 row_style_point, P<void> match) {
    u32 dl = *P<u32>(arg0.a);
    u32 m = match.a;
    u32 layout;
    s32 count;
    // Layout and name count for this match kind.
    switch (nm::view::CardAudienceRecView(m).flags_e()) {
    case 2:
        layout = nm::addr::card_names_layout_kind_2;
        count = 4;
        break;
    case 1:
    case 7:
    case 14:
        layout = nm::addr::card_names_layout_four;
        count = 4;
        break;
    case 11:
        layout = nm::addr::card_names_layout_kind_11;
        count = 4;
        break;
    case 12:
        layout = nm::addr::card_names_layout_kind_12;
        count = 4;
        break;
    case 10:
        layout = nm::addr::card_names_layout_kind_10;
        count = 3;
        break;
    case 3:
    case 4:
    case 8:
    case 9:
    case 15:
    case 16:
        layout = nm::addr::card_names_layout_three;
        count = 3;
        break;
    default:
        layout = nm::addr::card_names_layout_two;
        count = 2;
        break;
    }

    // One styled name per participant.
    u32 pts = (u32)row_style_point;
    for (s32 i = 0; i < count; ++i, layout += 4) {
        s32 x0 = (s32)*P<s16>(pts + ((u32)nm::view::ColourRgba8View(layout).r() * 8U) + 0);
        s32 x1 = (s32)*P<s16>(pts + ((u32)nm::view::ColourRgba8View(layout).g() * 8U) + 0);
        s32 y0 = (s32)*P<s16>(pts + ((u32)nm::view::ColourRgba8View(layout).b() * 8U) + 2);
        s32 y1 = (s32)*P<s16>(pts + ((u32)nm::view::ColourRgba8View(layout).alpha() * 8U) + 2);
        s32 id = (s32)*P<s16>(m + 2 + (u32)(i * 2));
        s32 cos = (s32)(*P<u8>(m + 0xA + (u32)i) & 3U);
        s32 name = native::menu_superstar_short_name(id, cos);
        native::qcs_draw_styled_text_in_span_dl(dl, name, 0x30, x0, x1, y0, y1, 0x8000, 0x60);
    }
    *P<u32>(arg0.a) = dl;
}

// func_80135E4C (show_gb_superstar)
// Show (or hide, when `save` is 0) the preview of superstar slot `index` imported from the
// handheld-link save: slot label, name or "no data", and the preview actor. With arg3 set
// the current special superstar is shown alongside for comparison. Returns 1 when the slot
// holds data.
s32 gea_show_gb_superstar(P<void> editor, s32 save, s32 index, s32 arg3) {
    u8 label_buf[0x38];
    u8 gb_name[0x10] = {};
    u32 ed = editor.a;

    // No save data: hide all related widgets and both actors.
    if (save == 0) {
        native::gwm_menu_widget_command(1, 0xB, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, 0xC, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, 0x17, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, 0x18, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, 0x1C, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, 0x1D, 0, 0x80, 0, 0);
        nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
        nm::view::EditorStateView(ed).actor_flags_4c8() = 0x80;
        return 0;
    }

    // Import the slot, build its looks and create the label and name widgets.
    s32 slot_num = (index + 1) & 0xFF;
    u32 gb = (u32)native::save_gb_buffer() + (u32)((slot_num << 7) + 0x40);
    bool has_gb_data = (*P<u8>(gb + 2u) != 0u);
    for (u32 i = 0u; i < 0xBu; ++i) {
        gb_name[i] = *P<u8>(gb + 0x12u + i);
    }
    gb_name[0xB] = 0u;

    native::htm_looks_from_gb_superstar((s32)(nm::view::EditorStateView(ed).actors() + 0x2AF), P<void>(save + ((slot_num << 7) + 0x40)));
    native::eng_format_string_host(label_buf, sizeof(label_buf), (s32)nm::addr::fmt_slot_number_label, slot_num, 0);
    native::gwm_make_text_widget_host(1, 0xB, 0x4A, 0xB2, 0xA, 0x10, label_buf, 5, -1, -1);

    if (has_gb_data) {
        native::gwm_make_text_widget_host(1, 0xC, 0x4A, 0xC5, 0x10, 0x10, gb_name, 5, -1, -1);
    } else {
        native::gwm_make_text_widget(1, 0xC, 0x4A, 0xC5, 0x10, 0x10, (s32)nm::addr::rom_label_no_data, 5, -1, -1);
    }
    native::gwm_menu_widget_command(1, 0xB, 0, 0x8005, 0, 0);
    native::gwm_menu_widget_command(1, 0xC, 0, 0x8005, 0, 0);
    native::gwm_menu_widget_command(1, 0x1C, 0, 0x8005, 0, 0);
    native::gwm_menu_widget_command(1, 0x1D, 0, 0x8005, 0, 0);

    s32 result;
    if (has_gb_data) {
        nm::view::EditorStateView(ed).actor_draw_flags() = 4;
        result = 1;
    } else {
        nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
        result = 0;
    }

    // Optional second panel with the existing special superstar.
    if (arg3 != 0) {
        u32 roster = (u32)native::mn_superstar_roster_record(0xC00, 0);
        native::parts_unpack((s32)(roster + 0x31u), (s32)(nm::view::EditorStateView(ed).actors() + 0x5C7));
        u32 actors = nm::view::EditorStateView(ed).actors();
        nm::view::SceneActorView(actors)[1].show_request() = (u16)(nm::view::SceneActorView(actors)[1].show_request() | 1U);
        native::gla_make_picture_widget(1, 0x17, 0xF6, 0xB6, 0x50, 0x18, 0x49A9, 0x49A8, -1, -1, 0);

        bool has_roster_data = (native::str_length((s32)roster) != 0);
        u32 txt2 = has_roster_data ? (roster + 0x15u) : nm::addr::rom_label_no_data;
        native::gwm_make_text_widget(1, 0x18, 0xF6, 0xC5, 0x10, 0x10, (s32)txt2, 5, -1, -1);

        s32 col = (native::save_story_uses_special_superstar() & 0xFF) ? -1 : -0x808081;
        native::gwm_menu_widget_command(1, 0x17, 8, col, 0, 3);
        native::gwm_menu_widget_command(1, 0x17, 0, 0x8005, 0, 0);
        native::gwm_menu_widget_command(1, 0x18, 0, 0x8005, 0, 0);
        nm::view::EditorStateView(ed).actor_flags_4c8() = has_roster_data ? 4 : 0x80;
    }
    return result;
}

static void gea_make_rotation_xyz_native(f32 m[4][4], f32 angle_x, f32 angle_y, f32 angle_z) {
    f32 d2r = nm::degrees_to_radians();
    f32 sx = native::math_sinf(static_cast<f32>(angle_x * d2r));
    f32 cx = native::math_cosf(static_cast<f32>(angle_x * d2r));
    f32 sy = native::math_sinf(static_cast<f32>(angle_y * d2r));
    f32 cy = native::math_cosf(static_cast<f32>(angle_y * d2r));
    f32 sz = native::math_sinf(static_cast<f32>(angle_z * d2r));
    f32 cz = native::math_cosf(static_cast<f32>(angle_z * d2r));
    f32 cz_sy = cz * sy;
    f32 sz_sy = sz * sy;
    m[0][0] = cz * cy;
    m[0][1] = (sz * cx) + (cz_sy * sx);
    m[0][2] = (sz * sx) - (cz_sy * cx);
    m[0][3] = 0.0f;
    m[1][0] = -sz * cy;
    m[1][1] = (cz * cx) - (sz_sy * sx);
    m[1][2] = (cz * sx) + (sz_sy * cx);
    m[1][3] = 0.0f;
    m[2][0] = sy;
    m[2][1] = -cy * sx;
    m[2][2] = cy * cx;
    m[2][3] = 0.0f;
    m[3][0] = 0.0f;
    m[3][1] = 0.0f;
    m[3][2] = 0.0f;
    m[3][3] = 1.0f;
}

static void gea_premul_rdram_mtx(const f32 lhs[4][4], u32 mtx_addr) {
    f32 cur[4][4];
    for (u32 r = 0; r < 4U; ++r) {
        for (u32 c = 0; c < 4U; ++c) {
            cur[r][c] = nm::ref<f32>(mtx_addr + (r * 4U + c) * 4U);
        }
    }
    native::math_mtx_cat_f_native(lhs, cur, cur);
    for (u32 r = 0; r < 4U; ++r) {
        for (u32 c = 0; c < 4U; ++c) {
            nm::ref<f32>(mtx_addr + (r * 4U + c) * 4U) = cur[r][c];
        }
    }
}

// func_8002585C (load_ringside_objects)
// Load the ringside objects: the two halves of the ladder (second half rotated 180 degrees)
// under a common root bone, reset the ladder's object state, then the single extra ringside
// model. All are added to the draw list with a depth bias.
void gea_load_ringside_objects(void) {
    f32 rot[4][4];

    // Shared model parts and root bone.
    nm::ringside_pool_handle() = static_cast<s32>(native::gcf_load_model_parts((s32)nm::addr::ringside_pool_parts, (s32)nm::addr::ringside_pool_meshes, (s32)nm::addr::ringside_pool_pictures, 4).a);
    native::eng_init_bone((s32)nm::addr::ringside_objects_root_bone, 3, 0, 0, 0);
    nm::ringside_objects_root_child() = (s32)nm::addr::ladder_piece_a_bone;

    // Ladder half A.
    gea_make_rotation_xyz_native(rot, 0.0f, 0.0f, 0.0f);
    native::eng_init_bone((s32)nm::addr::ladder_piece_a_bone, 3, 0, 0, 0x42FC0000);
    native::gta_attach_part_mesh_from_pool((s32)nm::addr::ladder_piece_a_bone, (s32)nm::addr::ringside_pool_parts, nm::ringside_pool_handle(), 0);
    native::qcs_add_to_draw_list_once((s32)nm::addr::ladder_piece_a_bone);
    gea_premul_rdram_mtx(rot, nm::addr::ladder_piece_a_matrix);

    u32 la = nm::ref<u32>(nm::addr::ladder_piece_a);
    *P<s32>(la) = *P<s32>(la) | 0x80;
    *P<f32>(nm::ref<u32>(nm::addr::ladder_piece_a) + 0x24) = 20.0f;
    nm::ladder_piece_a_bone_next() = (s32)nm::addr::ringside_bone_b;
    nm::ladder_piece_a_bone() = (s32)nm::addr::ringside_objects_root_bone;

    // Ladder half B, mirrored.
    gea_make_rotation_xyz_native(rot, 0.0f, 0.0f, 180.0f);
    native::eng_init_bone((s32)nm::addr::ringside_bone_b, 3, 0, 0, 0x42FC0000);
    native::gta_attach_part_mesh_from_pool((s32)nm::addr::ringside_bone_b, (s32)nm::addr::ringside_pool_parts, nm::ringside_pool_handle(), 0);
    native::qcs_add_to_draw_list_once((s32)nm::addr::ringside_bone_b);
    gea_premul_rdram_mtx(rot, nm::addr::ladder_piece_a_bone + 0xF8U);

    u32 lb = nm::ref<u32>(nm::addr::ladder_piece_b);
    *P<s32>(lb) = *P<s32>(lb) | 0x80;
    *P<f32>(nm::ref<u32>(nm::addr::ladder_piece_b) + 0x24) = 20.0f;

    // Reset the ladder object's state (object slot 6).
    u8 pt_cnt = nm::ladder_object_point_count();
    nm::ladder_legs_fold() = 0;
    nm::ladder_legs_swinging() = 0;
    nm::ringside_bone_b_next() = 0;
    nm::ringside_bone_b() = (s32)nm::addr::ringside_objects_root_bone;
    nm::object_shape_6_done() = 0;
    nm::object_shape_6_kind() = -1;
    nm::object_shape_6_holder() = -1;
    nm::object_shape_6_turn_y() = 0;
    nm::object_shape_6_angle_1() = 0;
    nm::object_shape_6_angle_2() = 0;
    nm::object_shape_6_angle_3() = 0;
    nm::object_shape_6_x() = 0.0f;
    nm::object_shape_6_y() = 0.0f;
    nm::object_shape_6_z() = 0.0f;
    nm::match_object_texture_variant_6() = 0;
    nm::object_shape_6_kind_entry() = pt_cnt;

    // The single-part ringside model.
    nm::ringside_pool_handle_2() = static_cast<s32>(native::gcf_load_model_parts((s32)nm::addr::ringside_single_parts, (s32)nm::addr::ringside_single_meshes, (s32)nm::addr::ringside_single_pictures, 1).a);
    native::eng_init_bone((s32)nm::addr::ringside_single_bone, 3, 0, 0, 0);
    native::gta_attach_part_mesh_from_pool((s32)nm::addr::ringside_single_bone, (s32)nm::addr::ringside_single_parts, nm::ringside_pool_handle_2(), 0);
    native::qcs_add_to_draw_list_once((s32)nm::addr::ringside_single_bone);

    u32 dobj = nm::ref<u32>(nm::addr::ringside_single_draw_object);
    nm::view::DrawObjectView(dobj).depth_bias() = 70.0f;
    u32 dobj2 = nm::ref<u32>(nm::addr::ringside_single_draw_object);
    s32 fl = nm::view::DrawObjectView(dobj2).flags() | 0x80;
    nm::view::DrawObjectView(dobj2).flags() = fl;
}

// func_800E5DA0 (wrestler_state_0_inactive)
// Wrestler state 0: inactive before the bell. Phase 0 starts the idle animation (apron pose
// when on the apron) and any carried-over bleeding; phase 1 waits for the match start flag,
// then goes to the standing state, or to state 0x1B for a wrestler flagged to start down.
void gea_wrestler_state_0_inactive(P<void> step) {
    u32 s = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();

    if (phase == 0) {
        native::wh_clear_animation_file((s32)man);
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        s32 file = 0x2DE1;
        if (!(nm::view::WrestlerView(cur).area_bits() & 2U)) {
            file = native::cfg_pick_movement_file((s32)s, 7, 0);
        }
        native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), file, 0);
        u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        if (nm::view::WrestlerView(w).look_bits() & 2U) {
            native::wrs_start_slot_bleeding((s32)nm::view::WrestlerView(w).slot());
            w = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        }
        s32 next = nm::view::WrestlerView(w).phase() + 1;
        nm::view::WrestlerView(w).phase() = next;
    } else if (phase == 1) {
        s32 bit0 = (s32)(nm::match_start_flags() & 1U);
        if (bit0 != 0) {
            native::brc_compute_body_part_radii((s32)man);
            u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
            s32 cf2 = (s32)(nm::view::WrestlerView(cur).control_flags() & 4U);
            if (cf2 != 0) {
                native::ama_start_animation((s32)cur, 0x329F, 2);
                native::ama_set_wrestler_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), 0x1B);
                nm::view::WrestlerView(nm::view::StepContextView(s).his_record()).state_counter() = 4;
                u32 cur2 = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
                nm::view::WrestlerView(cur2).phase() = phase;
            } else {
                native::ama_set_wrestler_state((s32)cur, 1);
            }
        }
    }
}

// func_80114294 (draw_screen_picture)
// Draw a full picture file stretched over the screen rectangle (left, top)-(right, bottom)
// with the given alpha. File 0x45A0 gets a tinted primitive colour.
void gea_draw_screen_picture_dl(u32& dl, s32 file, s32 left, s32 top, s32 right, s32 bottom, u8 alpha) {
    // Render state and colour, then load the picture.
    u32 g = dl;
    nm::view::GfxView(g)[0].w0() = (s32)0xDE000000;
    nm::view::GfxView(g)[0].w1() = 0xF3780;
    nm::view::GfxView(g)[1].w0() = (s32)0xDE000000;
    nm::view::GfxView(g)[1].w1() = 0xF3748;
    nm::view::GfxView(g)[2].w0() = (s32)0xFB000000;
    nm::view::GfxView(g)[2].w1() = 0xFF;
    nm::view::GfxView(g)[3].w0() = (s32)0xFA000000;
    nm::view::GfxView(g)[3].w1() = ((file & 0xFFFF) == 0x45A0) ? (s32)((u32)alpha | 0x27005500U) : (s32)alpha;
    nm::view::GfxView(g)[4].w0() = (s32)0xE200001C;
    nm::view::GfxView(g)[4].w1() = 0x504240;
    dl = g + 0x28u;

    u32 pic = (u32)native::gta_load_menu_picture_block_dl(dl, file & 0xFFFF);
    if (pic != 0) {
        // Textured rectangle covering the requested area.
        u32 g2 = dl;
        u32 top_bits = ((u32)top << 18) >> 16;
        u32 bot_bits = ((u32)bottom << 18) >> 16;
        u32 left_bits = (u32)left << 18;
        u32 right_bits = (u32)right << 18;
        u32 pw = (u32)nm::view::PictureFileView(pic).width();
        u32 ph = (u32)nm::view::PictureFileView(pic).height();

        nm::view::GfxView(g2)[0].w0() = 0x02180000;
        nm::view::GfxView(g2)[0].w1() = (s32)(top_bits | left_bits);
        nm::view::GfxView(g2)[1].w0() = 0x02180002;
        nm::view::GfxView(g2)[1].w1() = (s32)(top_bits | right_bits);
        nm::view::GfxView(g2)[2].w0() = 0x02180004;
        nm::view::GfxView(g2)[2].w1() = (s32)(bot_bits | left_bits);
        nm::view::GfxView(g2)[3].w0() = 0x02180006;
        nm::view::GfxView(g2)[3].w1() = (s32)(bot_bits | right_bits);
        nm::view::GfxView(g2)[4].w0() = 0x02140000;
        nm::view::GfxView(g2)[4].w1() = 0;
        nm::view::GfxView(g2)[5].w0() = 0x02140002;
        nm::view::GfxView(g2)[5].w1() = (s32)(pw << 21);
        nm::view::GfxView(g2)[6].w0() = 0x02140004;
        nm::view::GfxView(g2)[6].w1() = static_cast<s32>((ph << 21) >> 16);        nm::view::GfxView(g2)[7].w0() = 0x02140006;
        nm::view::GfxView(g2)[7].w1() = (s32)(((ph << 21) >> 16) | (pw << 21));
        nm::view::GfxView(g2)[8].w0() = 0x07000206;
        nm::view::GfxView(g2)[8].w1() = 0x604;
        dl = g2 + 0x48u;
    }
}

void gea_draw_screen_picture(P<P<s32>> display_list, s32 file, s32 left, s32 top, s32 right, s32 bottom, u8 alpha) {
    u32 dl = *P<u32>(display_list.a);
    gea_draw_screen_picture_dl(dl, file, left, top, right, bottom, alpha);
    *P<u32>(display_list.a) = dl;
}

// func_8012C244 (keep_apart_for_phase)
// Collision helper for move steps: `flags` holds one bit per phase in which the wrestler
// should be kept apart from others. Works out which wall sides matter for rope-side grapples,
// marks him pass-through while paired or lying, and otherwise runs the touch-and-push worker.
void gea_keep_apart_for_phase(P<void> step_context, s32 paired_state, s32 mode, s32 flags) {
    u32 s = step_context.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();
    // Only phases whose bit is set in `flags` are handled.
    s32 phase_bit = 1;
    for (s32 i = 0; i < phase; ++i) {
        phase_bit *= 2;
    }

    if (!(flags & phase_bit)) {
        return;
    }

    // Rope-side holds restrict the push to the sides along that rope.
    s32 side_bits = 0;
    s32 st = nm::view::WrestlerView(man).state();
    if (st == 0x51) {
        s32 gf = nm::view::WrestlerView(man).grab_flags();
        if (!(gf & 0x100) && (gf & 0x600)) {
            s32 qbit = (gf & 0x200)
                ? (nm::view::WrestlerView(nm::view::StepContextView(s).target_record()).body_quadrant() & 1)
                : (nm::view::WrestlerView(man).body_quadrant() & 1);
            side_bits = (qbit != 0) ? 0xC00 : 0x300;
        }
        st = nm::view::WrestlerView(man).state();
    }
    if (st == 0x52) {
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(s).target_record()).a);
        s32 tgf = nm::view::WrestlerView(tgt).grab_flags();
        if (!(tgf & 0x100) && (tgf & 0x600)) {
            s32 qbit = (tgf & 0x200)
                ? (nm::view::WrestlerView(man).body_quadrant() & 1)
                : (nm::view::WrestlerView(tgt).body_quadrant() & 1);
            side_bits = (qbit != 0) ? 0xC00 : 0x300;
        }
    }

    // While the partner is still in the paired state, or the move ends lying down, skip pushing.
    if (nm::view::WrestlerView(nm::view::StepContextView(s).target_record()).state() == paired_state) {
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        if ((s32)nm::view::WrestlerView(cur).anim_byte_2f9() >= (s32)nm::view::WrestlerView(cur).anim_frame()) {
            nm::view::WrestlerView(cur).flags_8a() = (u16)(nm::view::WrestlerView(cur).flags_8a() | 0x2000U);
            return;
        }
    }

    if (!(flags & 0x04000000)) {
        if (native::sh_end_pose_is_lying((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a)) != 0) {
            u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
            nm::view::WrestlerView(cur).flags_8a() = (u16)(nm::view::WrestlerView(cur).flags_8a() | 0x2000U);
        }
        if (flags & 0x08000000) {
            u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
            nm::view::WrestlerView(cur).flags_8a() = (u16)(nm::view::WrestlerView(cur).flags_8a() | 0x2000U);
        }
    }
    if (mode != -1) {
        native::gce_touch_and_push_worker((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), 0, *P<f32>(nm::addr::keep_apart_push_by_mode + (u32)(mode * 4)), side_bits, -1, 1);
    }
}

// func_80021B10 (bend_side_ropes)
// Deform one side's rope vertices: for each of seven sections and three ropes, the push at
// the rope's contact point is tapered linearly toward the posts, and the bounce offset is
// added to the height. Also records each section's bend and updates the six rope objects'
// depth from the larger bend of adjacent sections.
void gea_bend_side_ropes(s32 vertices, s32 side) {
    u32 v_at = (u32)vertices;
    u32 side_off = (u32)(side * 0x28);

    // Per section and rope: tapered bend and bounce applied to the four section vertices.
    for (s32 seg = 0; seg < 7; ++seg) {
        f32 pos = (f32)(((s32)(s16)seg * 0x4A) - 0xE0);
        u32 rec_off = (u32)(side * 0x78);
        f32 bend_z = 0.0f;
        for (s32 r = 0; r < 3; ++r, rec_off += 0x28) {
            const nm::view::RopePushView rope(nm::addr::rope_push_kind + rec_off);
            f32 push_p = rope.place_f();
            f32 num = (pos < push_p) ? (pos - -224.0f) : (224.0f - pos);
            f32 den = (pos < push_p) ? (push_p - -224.0f) : (224.0f - push_p);
            f32 frac = num / den;
            f32 bounce = rope.current_y();
            f32 cur_z = rope.current_z();
            s32 rope_h = (s32)*P<u8>(nm::addr::rope_heights + (u32)r);
            bend_z = cur_z * frac;
            for (s32 j = 0; j < 4; ++j, v_at += 0x10) {
                s32 y_off = (s32)*P<s8>(nm::addr::rope_section_y_offsets + (u32)j);
                s32 z_off = (s32)*P<s8>(nm::addr::rope_section_z_offsets + (u32)j);
                nm::view::Vec3sView(v_at).y() = (s16)LIFT_TRUNC_W_S((bounce * frac) + (f32)rope_h + (f32)y_off);
                nm::view::Vec3sView(v_at).z() = (s16)LIFT_TRUNC_W_S(bend_z + (f32)z_off);
            }
        }
        s32 iz = (bend_z < 2147483648.0f)
            ? LIFT_TRUNC_W_S(bend_z)
            : (LIFT_TRUNC_W_S(bend_z - 2147483648.0f) | (s32)0x80000000);
        *P<s16>(nm::addr::ring_side_rope_bends + side_off + (u32)(seg * 2)) = (s16)iz;
    }

    // Depth value for each rope object from neighbouring bends.
    u32 b0 = nm::addr::ring_side_rope_bends + side_off;
    u32 b1 = nm::addr::ring_side_rope_bends_1 + side_off;
    u32 obj_at = nm::addr::ring_side_rope_objects + side_off;
    for (s32 k = 0; k < 6; ++k, b0 += 2, b1 += 2, obj_at += 4) {
        s16 v0 = *P<s16>(b0);
        s16 v1 = *P<s16>(b1);
        s16 best = (v0 < v1) ? v1 : v0;
        *P<f32>(*P<u32>(obj_at) + 0x14) = (f32)(s32)best;
    }
}

// func_800E5744 (load_created_superstars_from_pak)
// Read the created superstars note from the Controller Pak on `channel`. If the whole buffer
// and each superstar's record and move-set checksums are valid, unpack the four costumes and
// the move set of each of the 18 created superstars into the roster. Returns the PFS result.
s32 gea_load_created_superstars_from_pak(s32 channel) {
    s32 buf_at = nm::pak_buffer();
    s32 ms_at = buf_at + 0x1368;

    native::save_take_lock();
    s32 note = native::pmc_find_game_note(channel);
    nm::pfs_result() = note;

    if (note == 0) {
        s32 rd = native::save_read_from_pak();
        nm::pfs_result() = rd;
        if (rd == 0) {
            s32 csum = native::mem_save_checksum(P<u8>(nm::pak_buffer()), 0x22E0);
            if (native::util_read_be32(P<void>(nm::pak_buffer() + 0x22E0)) == csum) {
                s32 ms_off = 0x1368;
                s32 off = 0;
                for (s32 i = 0; i < 0x12; ++i, ms_off += 0xDC, off += 0x114, buf_at += 0x114, ms_at += 0xDC) {
                    s32 cs1 = native::mem_save_checksum(buf_at, 0x110);
                    if (native::util_read_be32(P<void>(buf_at + 0x110)) == cs1) {
                        s32 cs2 = native::mem_save_checksum(ms_at, 0xD8);
                        if (native::util_read_be32(P<void>(ms_at + 0xD8)) == cs2) {
                            s32 ord = i + 0x54;
                            s32 c_off = 0;
                            for (s32 j = 0; j < 4; ++j, c_off += 0x44) {
                                s32 rec = native::roster_record(ord, j);
                                native::tfs_unpack_saved_superstar(static_cast<s32>(nm::pak_buffer() + off + c_off), rec);
                            }
                            s32 dst = native::roster_moves(ord);
                            native::wh_copy_moveset(static_cast<s32>(nm::pak_buffer() + ms_off), dst);
                        }
                    }
                }
            }
        }
    }
    native::save_release_lock();
    if (nm::pfs_result() == 0) {
        native::caw_sidecar_load();                     // [CAW-EXT S2]
        native::caw_sync_folders(1, false);
    }
    return static_cast<s32>(nm::pfs_result());
}

// func_800EA8FC (wrestler_state_136_catch_man_in_air)
// Wrestler state 136: catching an opponent who is in the air at a corner. Phase 0 decides
// from the target's facing whether he is caught from the front (target state 0x8D) or from
// behind (0x8E), sets up the move, its animation and the placement slide; phase 1 keeps
// sliding until the animation ends.
void gea_wrestler_state_136_catch_man_in_air(P<void> step) {
    u32 s = step.a;
    u32 man = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
    s32 phase = nm::view::WrestlerView(man).phase();

    // Phase 0: pick front or back catch and start the move.
    if (phase == 0) {
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(s).target_record()).a);
        nm::view::WrestlerView(man).corner() = static_cast<u16>(nm::view::WrestlerView(tgt).corner());
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        u32 tgt2 = static_cast<u32>(P<void>(nm::view::StepContextView(s).target_record()).a);
        s32 corner_off = (s32)nm::view::WrestlerView(cur).corner() * 4;
        s32 c_ang = *P<s32>(nm::addr::corner_angles_2 + (u32)corner_off);
        s32 diff = native::math_angle_difference(nm::view::WrestlerView(tgt2).facing(), c_ang);
        s32 mag = native::math_iabs(diff);

        s32 next_state;
        if (mag >= 0x400) {
            next_state = 0x8E;
            u32 cur2 = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
            nm::view::WrestlerView(cur2).grab_flags() = nm::view::WrestlerView(cur2).grab_flags() | 0x80;
        } else {
            next_state = 0x8D;
        }

        native::gameplay_wrestler_set_move((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), nm::view::StepContextView(s).slot(), next_state);
        s32 file = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), 0);
        native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), file, 2);
        game::count_hit_stat_native(nm_arg<P<void>>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a)), nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(s).target_record()).a)), nm_arg<u32>(0));
        native::glc2_start_placement_slide((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), 0, 0);

        u32 cur3 = static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a);
        s32 next_p = nm::view::WrestlerView(cur3).phase() + 1;
        nm::view::WrestlerView(cur3).phase() = next_p;
        native::chs_step_timed_slide((s32)static_cast<u32>(P<void>(nm::view::StepContextView(s).his_record()).a), 0);
        native::maf_on_animation_ending((s32)s, 0x2400);
    } else if (phase == 1) {
        native::chs_step_timed_slide((s32)man, 0);
        native::maf_on_animation_ending((s32)s, 0x2400);
    }
}

// func_8011D100 (update_spirit_meter)
// Spirit meter state machine for one wrestler. Modes: 0 reset the timer; 1 periodic drift
// (spirit sinks while he stays outside as the opponent waits in the ring, otherwise it eases
// back toward 50); 2 count down an active special/danger period and settle the spirit when
// it ends; 3 shorten the period by a second; 4 enter the "danger" state with empty spirit;
// 5 convert a full special into its extended timed state (returns 1); 7 reset to neutral.
s32 gea_update_spirit_meter(P<void> wrestler, u32 mode) {
    u32 w = wrestler.a;
    if (native::logic_always_special_applies(w)) {
        if (mode == 2u || mode == 3u || mode == 4u || mode == 7u) {
            nm::view::WrestlerView(w).spirit() = 100U;
            nm::view::WrestlerView(w).meter_flags() = static_cast<u8>((static_cast<u8>(nm::view::WrestlerView(w).meter_flags()) & ~7U) | 4U);
            nm::view::WrestlerView(w).special_timer() = 0x258U;
            return 0;
        }
    }
    switch (mode) {
    case 0:
        nm::view::WrestlerView(w).special_timer() = 0x78U;
        return 0;
    case 1:
        if (!(nm::view::WrestlerView(w).meter_flags() & 7U) && !(nm::view::WrestlerView(w).area_bits() & 0x400U)) {
            u16 next = (u16)(static_cast<u16>(nm::view::WrestlerView(w).special_timer()) - 1U);
            nm::view::WrestlerView(w).special_timer() = next;
            if ((s16)next <= 0) {
                u16 area = nm::view::WrestlerView(w).area_bits();
                nm::view::WrestlerView(w).special_timer() = 0x78U;
                auto target_w = nm::view::WrestlerView(nm::addr::wrestler_records)[static_cast<s32>(nm::view::WrestlerView(w).target_slot())];
                if (!(area & 3U) && (target_w.area_bits() & 3U)) {
                    u16 sp = (u16)(static_cast<u16>(nm::view::WrestlerView(w).spirit()) - 8U);
                    nm::view::WrestlerView(w).spirit() = sp;
                    if ((s16)sp <= 0) {
                        nm::view::WrestlerView(w).spirit() = 1U;
                    }
                } else {
                    s32 sp = (s32)nm::view::WrestlerView(w).spirit();
                    if (sp >= 0x33) {
                        nm::view::WrestlerView(w).spirit() = (u16)(sp - 1);
                    } else if (sp != 0x32) {
                        nm::view::WrestlerView(w).spirit() = (sp >= 0x1F) ? (u16)(sp + 2) : (u16)(sp + 3);
                    }
                }
            }
        }
        return 0;
    case 2:
        if (nm::view::WrestlerView(w).meter_flags() & 7U) {
            u16 next = (u16)(static_cast<u16>(nm::view::WrestlerView(w).special_timer()) - 1U);
            nm::view::WrestlerView(w).special_timer() = next;
            if ((s16)next <= 0) {
                if (nm::view::WrestlerView(w).meter_flags() & 1U) nm::view::WrestlerView(w).spirit() = 0x28U;
                if (nm::view::WrestlerView(w).meter_flags() & 2U) nm::view::WrestlerView(w).spirit() = 0x46U;
                if (nm::view::WrestlerView(w).meter_flags() & 4U) nm::view::WrestlerView(w).spirit() = 0x3CU;
                nm::view::WrestlerView(w).special_timer() = 0x78U;
                nm::view::WrestlerView(w).meter_flags() = 0U;
                return 0;
            }
            if ((nm::view::WrestlerView(w).meter_flags() & 2U) && (nm::view::WrestlerView(w).spirit() < 0x64)) {
                nm::view::WrestlerView(w).special_timer() = 0x78U;
                nm::view::WrestlerView(w).meter_flags() = 0U;
            }
        }
        return 0;
    case 3:
        if (nm::view::WrestlerView(w).meter_flags() & 6U) {
            nm::view::WrestlerView(w).special_timer() = (u16)(static_cast<u16>(nm::view::WrestlerView(w).special_timer()) - 0x3CU);
        }
        return 0;
    case 4:
        nm::view::WrestlerView(w).special_timer() = 0x12CU;
        nm::view::WrestlerView(w).spirit() = 0U;
        nm::view::WrestlerView(w).meter_flags() = 1U;
        return 0;
    case 5:
        if (nm::view::WrestlerView(w).meter_flags() & 2U) {
            nm::view::WrestlerView(w).special_timer() = 0x258U;
            nm::view::WrestlerView(w).meter_flags() = 4U;
            return 1;
        }
        return 0;
    case 7:
        nm::view::WrestlerView(w).spirit() = 0x32U;
        nm::view::WrestlerView(w).special_timer() = 0x78U;
        nm::view::WrestlerView(w).meter_flags() = 0U;
        return 0;
    default:
        return 0;
    }
}

// func_801203C0 (select_pick_new_superstar)
// Select-screen handler for creating a new superstar in an empty slot. Runs the confirm
// dialog, then on confirmation glides the cursor, plays the sound and loads default values
// into the editor; A on an occupied slot asks for confirmation first, B backs out.
// Returns 1 when no input was handled.
s32 gea_select_pick_new_superstar(s32 editor) {
    native::caw_editor_close();                                                // [CAW-EXT E2]
    u32 ed = (u32)editor;
    // Dialog result feeds the confirmation state.
    s32 dlg = native::gam_run_page_dialog(editor) & 0xFF;
    if (dlg == 1) {
        return 0;
    }
    if (dlg == 3) {
        nm::select_confirmed() = 1;
    }
    if (dlg == 4) {
        nm::select_confirmed() = 0;
    }

    // State 2: start editing. State 1: confirmation effects. Otherwise read A / B.
    s32 conf = nm::select_confirmed();
    if (conf == 2) {
        nm::superstar_select_next_page() = editor + 0x70;
        nm::superstar_select_back_page() = 0;
        nm::superstar_select_step() = 3;
        native::qcs_new_superstar_defaults(editor);
        nm::view::EditorStateView(ed).edit_mode() = 2;
        return 0;
    } else if (conf == 1) {
        native::sls_select_cursor_glide(0);
        u32 page = static_cast<u32>(nm::view::EditorStateView(ed).page());
        s32 box = nm::view::EditorPageView(page).cursor();
        s32 half = (s32)nm::select_box_half();
        native::gea_select_box_highlight(box, half, 0, -1);
        nm::page_input_delay() = 0xF;
        nm::select_pick_made() = 1;
        native::menu_play_sound_panned(0x402, 0x80);
        nm::select_confirmed() = 2;
        return 0;
    } else {
        u16 pressed = nm::view::EditorStateView(ed).pressed();
        if (pressed & 0x8000U) {
            if (!(nm::view::EditorStateView(ed).superstar() & 0x8000)) {
                native::glc2_show_page_dialog(8, 2);
            } else {
                nm::select_confirmed() = 1;
            }
            return 0;
        } else if (pressed & 0x4000U) {
            native::menu_play_sound_panned(0x403, 0x80);
            u32 page = static_cast<u32>(nm::view::EditorStateView(ed).page());
            s32 back = nm::view::EditorPageView(page).back_page();
            nm::superstar_select_next_page() = 0;
            nm::superstar_select_step() = 3;
            nm::superstar_select_back_page() = back;
            return 0;
        } else {
            return 1;
        }
    }
}

// func_80130C6C (mall_item_entry)
// Read entry `item` of a shop item list file: price, flag, kind and two values from the
// 10-byte header, then the item name and description strings. Returns the number of entries
// in the file (outputs are untouched when `item` is out of range).
u32 gea_mall_item_entry(s32 file, s32 item, P<s32> price, P<u8> flag, P<u8> item_name, P<u8> text, P<u8> kind, P<s16> value_a, P<s16> value_b) {
    u32 data = (u32)native::qcs_load_page_text_file((s32)(s16)file);
    u32 count = (u32)nm::view::DataTableHeaderView(data).count_byte();
    u32 p = data + 9;

    if (item >= 0 && item < (s32)count) {
        for (s32 skip = 0; skip < item; ++skip) {
            p += 0xA;
            while (*P<u8>(p++) != 0) {}
            while (*P<u8>(p++) != 0) {}
        }
        *P<s32>(price.a) = (s32)(((u32)nm::view::PackedMoveBytesView(p).b0() << 24) |
                                 ((u32)nm::view::PackedMoveBytesView(p).b1() << 16) |
                                 ((u32)nm::view::PackedMoveBytesView(p).b2() << 8) |
                                 (u32)nm::view::PackedMoveBytesView(p).b3());
        *P<u8>(flag.a) = nm::view::PackedMoveBytesView(p).b4();
        *P<u8>(kind.a) = nm::view::PackedMoveBytesView(p).b5();
        *P<s16>(value_a.a) = (s16)(((u32)nm::view::PackedMoveBytesView(p).b6() << 8) | (u32)nm::view::PackedMoveBytesView(p).b7());
        *P<s16>(value_b.a) = (s16)(((u32)nm::view::PackedMoveBytesView(p).b8() << 8) | (u32)nm::view::PackedMoveBytesView(p).b9());
        p += 0xA;

        u32 dst1 = item_name.a;
        u8 ch;
        do {
            ch = *P<u8>(p++);
            *P<u8>(dst1++) = ch;
        } while (ch != 0);

        u32 dst2 = text.a;
        do {
            ch = *P<u8>(p++);
            *P<u8>(dst2++) = ch;
        } while (ch != 0);
    }
    return count;
}

// func_80144BB8 (move_choice_page_action)
// Confirm action on the move choice page. Rows labelled 0x6231 open the move list for that
// slot (returns 0x22). Otherwise the row toggles between its expanded state, where it slides
// to the centre with its paired row and the other rows are dimmed, and back (returns 0x24).
s32 gea_move_choice_page_action(void) {
    s32 cur = (s32)nm::move_choice_screen_cursor();
    u32 row = static_cast<u32>(nm::move_choice_screen_rows()) + (u32)(cur * 0x88);

    if (nm::view::MenuRowView(row).label() == 0x6231U) {
        nm::moves_page_move() = static_cast<u16>(nm::view::MenuRowView(row).kind_data() | 0x800U);
        return 0x22;
    }

    // Rows 1-2 and 3-4 each share a paired row.
    s32 paired = -1;
    if (cur > 0) {
        if (cur < 3) {
            paired = 0xE;
        } else if (cur < 5) {
            paired = 0xF;
        }
    }

    // Expand: centre the row (and its pair), slide it in and dim the rest.
    if (nm::view::MenuRowView(row).kind_data() == 0U) {
        nm::view::MenuRowView(row).kind_data() = 1U;
        u32 scr_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a);
        s32 y0 = (s32)nm::view::MenuRowDefView(nm::view::MenuRowView(scr_rows).def_u()).y();
        nm::view::MenuRowView(row).word_5c() = 0x500;
        nm::view::MenuRowView(row).y() = (f32)((y0 / 2) + 7);

        if (paired >= 0) {
            u32 def2 = static_cast<u32>(P<void>(nm::view::MenuRowView(static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a) + 2 * 0x88).def()).a);
            s32 x3 = (s32)*P<s16>(def2) * 3;
            if (x3 < 0) {
                x3 += 3;
            }
            nm::view::MenuRowView(row).x() = (f32)(x3 >> 2);
            u32 p_off = (u32)(paired * 0x88);
            native::menu_start_row_slide((s32)(static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a) + p_off), 1, 0x10, 0xE0);
            u32 p_row = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a) + p_off;
            nm::view::MenuRowView(p_row).y() = nm::view::MenuRowView(row).y();
            nm::view::MenuRowView(p_row).word_5c_s() = 0x500;
        } else {
            s32 x0 = (s32)nm::view::MenuRowDefView(nm::view::MenuRowView(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).def()).x();
            nm::view::MenuRowView(row).x() = (f32)(x0 / 2);
        }

        native::mn_set_row_layer((s32)row, -2);
        native::menu_start_row_slide((s32)row, 1, 0x10, 0xE0);
        nm::ref<s16>(nm::addr::choice_list_kept_choice) = (s16)(s32)nm::view::MenuRowView(row).choice();

        u32 off = 0;
        for (s32 i = 0; i < 0x10; ++i, off += 0x88) {
            if (i != (s32)nm::view::MenuScreenView(nm::addr::move_choice_screen_record).cursor() && i != paired) {
                u32 r_i = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a) + off;
                nm::view::MenuRowView(r_i).flags() = (u16)(nm::view::MenuRowView(r_i).flags() | 2U);
                native::mn_set_row_layer((s32)(static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a) + off), 0);
            }
        }
    } else {
        // Collapse: slide back and restore the other rows.
        nm::view::MenuRowView(row).kind_data() = 2U;
        native::menu_start_row_slide((s32)row, 4, 0x50, 0xA0);
        if (paired >= 0) {
            native::menu_start_row_slide((s32)(static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a) + (u32)(paired * 0x88)), 4, 0x50, 0xA0);
        }
        u32 off = 0;
        for (s32 j = 0; j < 0x10; ++j, off += 0x88) {
            if (j != (s32)nm::view::MenuScreenView(nm::addr::move_choice_screen_record).cursor() && j != paired) {
                u32 r_j = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::move_choice_screen_record).rows()).a) + off;
                nm::view::MenuRowView(r_j).flags() = (u16)(nm::view::MenuRowView(r_j).flags() & 0xFFFDU);
            }
        }
    }
    nm::menu_sound() = 0x413;
    return 0x24;
}

// func_800010F4 (scheduler_graphics_thread)
// Scheduler graphics thread: an endless loop that takes the next graphics task, hands the
// frame to the host renderer hook, waits for any running audio task to yield the RSP, runs
// the task on the RSP/RDP and waits for both to finish, swaps the frame buffer when the
// task asks for it, and finally posts the task's completion message.
void gea_scheduler_graphics_thread(recomp_context* ctx) {
    LiftFrame frame(ctx, 0x30);
    u32 sp_client = frame.at(0x10);
    u32 sp_task = frame.at(0x18);
    u32 sp_msg = frame.at(0x1C);

    s32 sc = nm::ref<s32>(nm::addr::frame_scheduler_ptr);
    native::eng_scheduler_add_client(sc, (s32)sp_client, (s32)nm::addr::graphics_retrace_queue);

    // One graphics task per iteration; during a reset the task is only acknowledged.
    for (;;) {
        native::os_recv_mesg((s32)nm::addr::scheduler_gfx_task_queue, (s32)sp_task, 1);
        s32 mq;
        u32 msg;
        if (nm::scheduler_reset_state() & 2U) {
            msg = *P<u32>(sp_task);
            mq = nm::view::OSScTaskView(msg).msg_q();
        } else {
            native::hooks_frame_submit(P<void>(*P<s32>(sp_task)));
            s32 mask = native::os_set_int_mask_ret(1);
            if (nm::scheduler_running_audio_task() != 0) {
                nm::ref<u32>(nm::addr::scheduler_running_gfx_task) = *P<u32>(sp_task);
                native::os_set_int_mask(mask);
                native::os_recv_mesg((s32)nm::addr::scheduler_gfx_wait_queue, (s32)sp_msg, 1);
                mask = native::os_set_int_mask_ret(1);
                nm::ref<u32>(nm::addr::scheduler_running_gfx_task) = 0;
            }
            native::os_set_int_mask(mask);
            // Mark the task as running, start it and wait for the RSP then the RDP to finish.
            mask = native::os_set_int_mask_ret(1);
            nm::ref<u32>(nm::addr::sched_running_graphics_task) = *P<u32>(sp_task);
            native::os_set_int_mask(mask);

            native::os_sp_task_load((s32)(*P<u32>(sp_task) + 0x10));
            native::os_sp_task_start_go((s32)(*P<u32>(sp_task) + 0x10));
            native::os_recv_mesg((s32)nm::addr::scheduler_rsp_event_queue, (s32)sp_msg, 1);

            mask = native::os_set_int_mask_ret(1);
            nm::ref<u32>(nm::addr::sched_running_graphics_task) = 0;
            native::os_set_int_mask(mask);
            native::os_recv_mesg((s32)nm::addr::scheduler_dp_event_queue, (s32)sp_msg, 1);

            // Swap buffers if requested; the first swap also un-blanks the display.
            u32 t = *P<u32>(sp_task);
            if (nm::view::ALPlayerView(t).client_data() & 0x40) {
                if (nm::video_first_swap_pending() != 0) {
                    if (nm::tv_type() == 0) {
                        native::os_vi_set_y_scale(0.833f);
                    }
                    native::os_vi_black(0);
                    nm::video_first_swap_pending() = 0;
                }
                native::os_vi_swap_buffer(*P<s32>(*P<u32>(sp_task) + 0xC));
            }
            u32 t2 = *P<u32>(sp_task);
            mq = nm::view::OSScTaskView(t2).msg_q();
            msg = nm::view::OSScTaskView(t2).msg_u();
        }
        native::os_send_mesg(mq, (s32)msg, 1);
    }
}

// func_800F25D4 (ai_choose_at_target_near)
// AI decision when the target is close. Builds an action chance from skill, special-meter
// state, position, personality and whether he is behind the target, plus a separate grapple
// chance from difficulty, then picks a plan: grapple (6/9), strike (1/2), or a waiting or
// special plan when the roll fails.
void gea_ai_choose_at_target_near(void) {
    // Action chance and its multipliers.
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    u8 mflags = nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags();
    f32 factor = *P<f32>(nm::addr::ai_target_near_skill_factors + (u32)((s32)nm::ai_chance_index() * 4));
    s32 ch = (s32)(s16)LIFT_TRUNC_W_D((f64)((f32)nm::view::AiRecordView(rec).skill_chance() * factor) * nm::f64_1p2_6());

    if (mflags & 4U) {
        ch = LIFT_TRUNC_W_D((f64)ch * nm::f64_1p75());
    }
    if (mflags & 2U) {
        ch = LIFT_TRUNC_W_D((f64)ch * nm::f64_1p5_4());
    }
    if ((nm::view::AiRecordView(rec).place_bits() & 2U) && (nm::view::AiRecordView(rec).ai_flags() & 0x40U)) {
        ch = LIFT_TRUNC_W_D((f64)ch * nm::f64_1p25());
    }
    if (nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 4U) {
        s8 pers = nm::ai_personality();
        if (pers == 2) {
            ch = LIFT_TRUNC_W_D((f64)ch * nm::f64_1p15());
        }
        if (pers == 3) {
            ch = LIFT_TRUNC_W_D((f64)ch * nm::f64_1p3_2());
        }
    }
    if (native::misc_not_behind_him((s32)nm::ref<u32>(nm::addr::ai_wrestler_now), P<void>(nm::ref<s32>(nm::addr::ai_target_now))) == 0) {
        ch = LIFT_TRUNC_W_D((f64)ch * nm::f64_1p5_5());
    }

    // Grapple chance; a stunned target makes a grapple almost certain.
    u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 grap_ch = (s32)*P<s16>(nm::addr::ai_target_near_chances + (u32)((s32)nm::ai_difficulty() * 2));
    if (nm::view::AiRecordView(rec2).place_bits() & 2U) {
        grap_ch += 0x32;
    }
    if (nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 0xC0U) {
        ch = 0x64;
        grap_ch = 0x3E8;
    }

    // Roll and choose the plan (a restricted set when the AI flags limit him to basic actions).
    if ((nm::view::AiRecordView(rec2).ai_flags() & 0x4000u) != 0u && (nm::view::AiRecordView(rec2).place_bits() & 2u) != 0u) {
        if (native::core_chance_in_1000(ch) != 0) {
            s32 plan = 1;
            if (native::core_chance_in_1000(grap_ch) != 0) {
                plan = (native::ai_chance_by_target_stamina() != 0) ? 6 : 9;
            }
            native::ai_set_plan(plan);
        }
    } else {
        s32 plan;
        if (native::core_chance_in_1000(ch) != 0) {
            if (native::core_chance_in_1000(grap_ch) != 0) {
                plan = (native::ai_chance_by_target_stamina() != 0) ? 6 : 9;
            } else {
                plan = (native::ai_chance_by_target_stamina() != 0) ? 1 : 2;
            }
        } else if (nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 6U) {
            plan = (native::core_chance_in_1000(ch) != 0) ? 0x30 : 0x27;
        } else {
            plan = (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) ? 0x29 : 0x20;
        }
        native::ai_set_plan(plan);
    }
}

// func_8010BCC4 (ai_plan_121_122_run_at_cage_wall)
// AI plans 121/122: run toward the side of the ring the target is on. Step 0 presses run
// with the stick toward that side; step 1 waits for the run to start, pressing the plan's
// action button (121 and 122 differ) while still in state 3; step 2 holds the stick input
// until the run state ends. Any unexpected state cancels the plan.
void gea_ai_plan_121_122_run_at_cage_wall(void) {
    u32 rec = nm::ref<u32>(nm::addr::ai_record_now);
    s32 pstep = nm::view::AiRecordView(rec).plan_step();

    if (pstep == 0) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        nm::view::AiRecordView(rec).buttons_pressed() = 4;
        s32 bq = nm::view::WrestlerView(tgt).body_quadrant();
        u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)(bq * 2));
        nm::view::AiRecordView(rec).plan_step() = nm::view::AiRecordView(rec).plan_step() + 1;
        s32 held = (s32)stick | 4;
        nm::view::AiRecordView(rec).buttons_held() = (s16)held;
    } else if (pstep == 1) {
        s32 st = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
        if (st == 4) {
            nm::view::AiRecordView(rec).plan_step() = 2;
        } else if (st < 5) {
            if (st != 3) {
                native::ai_set_plan(0);
                return;
            }
            if (nm::view::AiRecordView(rec).plan() == 0x79) {
                nm::view::AiRecordView(rec).buttons_pressed() = 8;
                nm::view::AiRecordView(rec).buttons_held() = 8;
            }
            u32 rec2 = nm::ref<u32>(nm::addr::ai_record_now);
            if (nm::view::AiRecordView(rec2).plan() == 0x7A) {
                nm::view::AiRecordView(rec2).buttons_pressed() = 1;
                nm::view::AiRecordView(rec2).buttons_held() = 1;
            }
        } else {
            if (st != 0x6E) {
                native::ai_set_plan(0);
            }
        }
    } else if (pstep == 2) {
        s32 st = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
        if (st == 3) {
            nm::view::AiRecordView(rec).buttons_pressed() = 0xF00;
        } else {
            if (st != 4) {
                native::ai_set_plan(0);
            }
        }
    } else {
    }
}

// func_8012096C (draw_pictures_across_span)
// Draw one, two or three picture tiles side by side across a horizontal span. Kind 0x15
// splits the span in three, 0x16 in two (both starting at picture index 0); any other kind
// draws that single picture across the whole span.
void gea_draw_pictures_across_span(P<s32> list, s32 kind, P<void> span, s32 ys) {
    u32 dl = static_cast<u32>(*P<s32>(list.a));
    s32 base = kind;
    s32 count;
    s32 half_w;
    if (base == 0x15) {
        base = 0;
        count = 3;
        half_w = 0x18;
    } else if (base == 0x16) {
        base = 0;
        count = 2;
        half_w = 0x20;
    } else {
        count = 1;
        half_w = 0x40;
    }

    for (s32 pic = 0; pic < count; ++pic) {
        s32 tex_id = (s32)*P<u16>(nm::addr::superstar_extra_data_block + (u32)((base + pic) * 4));
        if (native::chs_load_menu_picture_texture_dl(dl, tex_id, 1, 0, 6, 0) != 0) {
            s32 sx0 = nm::view::Span2iView(span).start();
            s32 sx1 = nm::view::Span2iView(span).end();
            s32 x0 = sx0 + (s32)(((s64)(sx1 - sx0) * (s64)pic) / (s64)count);
            s32 sx0_2 = nm::view::Span2iView(span).start();
            s32 sx1_2 = nm::view::Span2iView(span).end();
            s32 x1 = sx0_2 + (s32)(((s64)(sx1_2 - sx0_2) * (s64)(pic + 1)) / (s64)count);
            s32 y0 = nm::view::QuadSpanView(static_cast<u32>(ys)).start();
            s32 y1 = nm::view::QuadSpanView(static_cast<u32>(ys)).end();
            s32 s0 = 0x40 - half_w;
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, s0, 0, half_w + 0x3F, 0x1F);
        }
    }

    *P<s32>(list.a) = static_cast<s32>(dl);
}

// func_8002AA90 (load_reverb_params)
// Load a reverb effect definition into the audio driver's effect unit: section count and
// delay length, cleared delay line, and per section the input/output taps, coefficients and
// gain plus an optional chorus resampler (rate and depth) and low-pass filter.
void gea_load_reverb_params(P<void> params) {
    u32 prm = params.a;
    u32 fx = *P<u32>(*P<u32>(nm::ref<u32>(nm::addr::audio_globals) + 0x34) + 0x24);

    // Header: section count, delay length and buffers; clear the delay line.
    nm::view::ALFxView(fx).section_count() = (u8)*P<s32>(prm);
    nm::view::ALFxView(fx).length() = nm::view::PairWordView(prm).second_u();
    u32 len = static_cast<u32>(nm::view::ALFxView(fx).length());
    nm::view::ALFxView(fx).sections() = nm::reverb_sections_buffer();
    s32 dbase = nm::reverb_delay_line_buffer();
    nm::view::ALFxView(fx).base() = dbase;
    nm::view::ALFxView(fx).input() = dbase;

    if (len != 0U) {
        u32 i = 0;
        do {
            *P<s16>(nm::view::ALFxView(fx).base() + ((i & 0xFFFFU) * 2U)) = 0;
            ++i;
        } while ((i & 0xFFFFU) < static_cast<u32>(nm::view::ALFxView(fx).length()));
    }

    // Per-section parameters, eight words each in the parameter block.
    if (nm::view::ALFxView(fx).section_count() != 0U) {
        s32 p_idx = 2;
        u32 sec = 0;
        do {
            u32 delay = static_cast<u32>(nm::view::ALFxView(fx).sections()) + ((sec & 0xFFFFU) * 0x28U);
            s32 idx1 = p_idx + 1;
            nm::view::ALDelayView(delay).input() = *P<s32>(prm + ((u32)(p_idx & 0xFFFF) * 4U));
            nm::view::ALDelayView(delay).output() = *P<s32>(prm + ((u32)(idx1 & 0xFFFF) * 4U));
            nm::view::ALDelayView(delay).ffcoef() = (s16)*P<s32>(prm + ((u32)((idx1 + 1) & 0xFFFF) * 4U));
            nm::view::ALDelayView(delay).fbcoef() = (s16)*P<s32>(prm + ((u32)((idx1 + 2) & 0xFFFF) * 4U));
            nm::view::ALDelayView(delay).gain() = (s16)*P<s32>(prm + ((u32)((idx1 + 3) & 0xFFFF) * 4U));

            s32 rate_idx = idx1 + 4;
            s32 next_idx = idx1 + 6;
            s32 rate_raw = *P<s32>(prm + ((u32)(rate_idx & 0xFFFF) * 4U));
            if (rate_raw != 0) {
                s32 span = nm::view::ALDelayView(delay).output() - nm::view::ALDelayView(delay).input();
                f64 fspan = (f64)span;
                s32 out_rate = *P<s32>(nm::ref<u32>(nm::addr::audio_globals) + 0x40);
                nm::view::ALDelayView(delay).rsinc() = (f32)((2.0 * (f64)((f32)rate_raw / 1000.0f)) / (f64)out_rate);
                s32 depth_raw = *P<s32>(prm + ((u32)((idx1 + 5) & 0xFFFF) * 4U));
                if (span < 0) {
                    fspan += nm::f64_2_pow_32_2();
                }
                nm::view::ALDelayView(delay).rsdelta() = 0;
                nm::view::ALDelayView(delay).rsval() = 1.0f;
                nm::view::ALDelayView(delay).rsgain() = (f32)(((f64)(f32)depth_raw / nm::f64_173123p404906676()) * fspan);

                u32 rs = nm::ref<u32>(nm::addr::reverb_resampler);
                nm::view::ALDelayView(delay).rs() = P<void>(rs);                nm::view::ALResamplerView(rs).state_i() = nm::reverb_resampler_state();
                *P<s32>(*P<u32>(delay + nm::field::ALDelay::rs) + 0x20) = 0;
                *P<s32>(*P<u32>(delay + nm::field::ALDelay::rs) + 0x24) = 1;
            } else {
                nm::view::ALDelayView(delay).rs() = P<void>(0);            }

            s32 lp_fc = *P<s32>(prm + ((u32)(next_idx & 0xFFFF) * 4U));
            p_idx = next_idx + 1;
            if (lp_fc == 0) {
                nm::view::ALDelayView(delay).lp() = P<void>(0);            } else {
                u32 lp = nm::ref<u32>(nm::addr::reverb_low_pass);
                nm::view::ALDelayView(delay).lp() = P<void>(lp);                nm::view::LpFilterRecView(lp).w28() = nm::reverb_low_pass_state();
                *P<s16>(*P<u32>(delay + nm::field::ALDelay::lp) + 0x0) = (s16)lp_fc;
                native::tfs_init_lpfilter((s32)static_cast<u32>(P<void>(nm::view::ALDelayView(delay).lp()).a));
            }
            ++sec;
        } while ((sec & 0xFFFFU) < (u32)nm::view::ALFxView(fx).section_count());
    }
}

} // namespace native
