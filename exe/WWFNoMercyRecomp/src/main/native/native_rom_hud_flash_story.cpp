// native_rom_hud_flash_story.cpp -- Clean native C++ HUD/font/menu-row rendering,
// audio channel/DMA/FX helpers, Flash/Controller Pak/GB Pak I/O, story/tournament
// state logic, and wrestler combat helpers (Batch 83: 80 functions).
// Main groups: model slot and HUD sprite setup, menu row and text drawing helpers, sound channel
// level tracks and audio DMA/effect buffers, Controller Pak / GB Pak / flash save access, story
// and tournament progress logic, and a few wrestler state handlers.

#include <cstdint>
#include "lift_call.h"
#include "native_story_rt.h"
#include "lifted_overrides.h"
#include "native_fullent_plan.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_logic_settings.h"

extern "C" {
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashReadArray_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashAllErase_recomp(uint8_t* rdram, recomp_context* ctx);
void func_80038BD0(uint8_t* rdram, recomp_context* ctx); // gb_pak_init
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
}

void save_read(uint8_t* rdram, int32_t rdram_address, uint32_t offset, uint32_t count);

namespace native {

namespace {

constexpr u32 kAddrEffectParticles            = nm::addr::effect_particles; // EffectParticle[]
constexpr u32 kAddrKseg0                      = 0x80000000;
constexpr u32 kAddrTitles                     = nm::addr::title_records; // TitleRecord[]
constexpr u32 kAddrWrestlers                  = nm::addr::wrestler_records; // Wrestler[]

} // namespace

// func_80014678 (free_model_slot)
// Frees everything a wrestler model slot owns: marks the slot empty, then releases the meshes of
// all 28 parts, the extra parts, the mesh pool and the two picture blocks.
void hfs_free_model_slot(s32 slot) {
    s32 s = (s32)(s16)slot;
    *P<s16>(nm::addr::model_slot_superstars + (u32)(s * 2)) = -1;
    *P<s8>(nm::addr::model_slot_costumes + (u32)s) = (s8)0xFF;
    *P<s16>(nm::addr::model_slot_ids + (u32)(s * 2)) = -1;
    s32 part = (s32)(nm::addr::model_slot_parts + (u32)(s * 0x5B0));
    s32 bone = (s32)(nm::addr::model_slot_bones + (u32)(s * 0x1810));
    for (u32 i = 0; i < 0x1Cu; i++) {
        native::glc_free_part_meshes(bone, part);
        part += 0x34;
        bone += 0xDC;
    }
    native::wrs_free_slot_extra_parts((s32)(nm::addr::model_slot_extra_bones + (u32)(s * 0x1130)), (s32)(nm::addr::model_slot_extra_parts + (u32)(s * 0x410)));
    native::eng_free_mesh_pool((s32)(nm::addr::model_slot_mesh_pools + (u32)(s * 0x10)));
    P<s32> pic(nm::addr::model_slot_picture_blocks + (u32)(s * 8));
    for (u32 j = 0; j < 2u; j++) {
        s32 blk = *pic;
        if (blk != 0) {
            native::mem_heap_free(blk);
            *pic = 0;
        }
        pic += 4;
    }
}

// func_80028ED8 (channel_level_track_step)
// Advances a sound channel's level (volume) track until it catches up with the channel clock.
// Each track entry is a level byte, optionally followed by a one- or two-byte hold duration.
void hfs_channel_level_track_step(s32 channel) {
    do {
        u32 cnt = (u32)nm::view::SoundChannelView(channel).level_track_counter() - 1u;
        nm::view::SoundChannelView(channel).level_track_counter() = (u16)cnt;
        nm::view::SoundChannelView(channel).level_track_clock() = nm::view::SoundChannelView(channel).level_track_clock() + 0x100;
        if ((cnt & 0xFFFFu) == 0) {
            P<u8> trk(static_cast<u32>(nm::view::SoundChannelView(channel).level_track()));
            nm::view::SoundChannelView(channel).level_track() = (u32)(trk + 1);
            u32 b0 = *trk;
            if (b0 < 0x80u) {
                nm::view::SoundChannelView(channel).level() = (u8)b0;
                nm::view::SoundChannelView(channel).level_track_counter() = 1u;
            } else {
                nm::view::SoundChannelView(channel).level() = (u8)(b0 & 0x7Fu);
                P<u8> trk2(static_cast<u32>(nm::view::SoundChannelView(channel).level_track()));
                nm::view::SoundChannelView(channel).level_track() = (u32)(trk2 + 1);
                u32 b1 = *trk2;
                if (b1 >= 0x80u) {
                    P<u8> trk3(static_cast<u32>(nm::view::SoundChannelView(channel).level_track()));
                    u32 hi = (b1 & 0x7Fu) << 8;
                    nm::view::SoundChannelView(channel).level_track() = (u32)(trk3 + 1);
                    nm::view::SoundChannelView(channel).level_track_counter() = (u16)(*trk3 + hi + 2u);
                } else {
                    nm::view::SoundChannelView(channel).level_track_counter() = (u16)(b1 + 2u);
                }
            }
        }
    } while ((s32)(nm::view::SoundChannelView(channel).level_track_clock() - nm::view::SoundChannelView(channel).clock()) < 0);
}

// func_8002AFE4 (clear_audio_dma)
// Per-frame audio DMA housekeeping: drains the completed-DMA messages, then ages each buffer on
// the used list and moves those whose frame count reaches zero onto the free list.
void hfs_clear_audio_dma(void) {
    while (nm::audio_dma_done_count() != 0) {
        native::os_recv_mesg_native((s32)nm::addr::audio_dma_message_queue, nullptr, 0);
        nm::audio_dma_done_count() = nm::audio_dma_done_count() - 1;
    }
    P<P<void>> rec = *P<P<P<void>>>(nm::addr::audio_dma_used);
    while (rec != NULL) {
        s32 rem = nm::view::AudioDmaRecordView(rec).frames_left() - 1;
        nm::view::AudioDmaRecordView(rec).frames_left() = rem;
        P<P<void>> prev = *P<P<P<void>>>(rec + 4);
        if (rem == 0) {
            P<void> next = *P<P<void>>(rec + 0);
            if (prev != NULL) {
                *prev = next;
            }
            if (next != NULL) {
                *P<P<P<void>>>(next + 4) = prev;
            } else {
                *P<P<P<void>>>(nm::addr::audio_dma_used) = prev;
            }
            P<P<void>> free_head(static_cast<u32>(nm::audio_dma_free()));
            *P<P<void>>(rec + 0) = NULL;
            nm::audio_dma_free() = static_cast<s32>(rec.a);
            *P<P<P<void>>>(rec + 4) = free_head;
        }
        rec = prev;
    }
}

// func_800DCA68 (init_hud_sprites)
// Resets the four HUD message sprites to screen centre (240,120) at default scale and white,
// and builds each one's quad part and screen bone.
void hfs_init_hud_sprites(void) {
    s32 bone_off = 0;
    s32 part_off = 0;
    s32 rec_off = 0;
    for (u32 i = 0; i < 4u; i++) {
        *P<s8>(nm::addr::hud_message_sprite_frames + rec_off) = 0;
        *P<s16>(nm::addr::hud_message_sprite_files + rec_off) = 0;
        *P<s32>(nm::addr::hud_message_sprite_level + rec_off) = 0;
        *P<f32>(nm::addr::hud_sprite_x + rec_off) = 240.0f;
        *P<f32>(nm::addr::hud_sprite_y + rec_off) = 120.0f;
        *P<s8>(nm::addr::hud_sprite_target_alpha + rec_off) = 0;
        *P<s16>(nm::addr::hud_sprite_target_x + rec_off) = 0xF0;
        *P<s16>(nm::addr::hud_sprite_target_y + rec_off) = 0x78;
        *P<f32>(nm::addr::hud_sprite_scale_x + rec_off) = 2.4f;
        *P<f32>(nm::addr::hud_sprite_scale_y + rec_off) = 1.8f;
        *P<s8>(nm::addr::hud_sprite_red + rec_off) = (s8)0xFF;
        *P<s8>(nm::addr::hud_sprite_green + rec_off) = (s8)0xFF;
        *P<s8>(nm::addr::hud_sprite_blue + rec_off) = (s8)0xFF;
        native::ama_build_hud_quad_part((s32)(nm::addr::hud_sprite_parts + part_off), 2);
        native::chs_set_up_hud_screen_bone((s32)(nm::addr::hud_sprite_bones + bone_off));
        bone_off += 0xDC;
        part_off += 0x34;
        rec_off += 0x24;
    }
}

// func_800F1240 (draw_text_squeezed_to_width)
// Draws menu text between left and right. If the text picture is wider than the span it is drawn
// scaled as tiles (flag 0x400 centres it vertically); otherwise it is drawn normally at left.
void hfs_draw_text_squeezed_to_width(P<P<void>> list, s32 text, s32 left, s32 y, s32 right, s32 style, s32 flags) {
    s32 text_y = y;
    s32 width = right - left;
    u32 dl = *P<u32>(list.a);
    s32 pic = native::tfs_menu_text_picture(text, style);
    if (pic != 0) {
        if (width < nm::view::TextTextureView(pic).width()) {
            nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000u;
            nm::view::GfxView(dl)[0].w1() = 0xF3780;
            nm::view::GfxView(dl)[1].w0() = (s32)0xDE000000u;
            nm::view::GfxView(dl)[1].w1() = 0xF3748;
            dl += 0x10u;
            native::awa_load_shared_palette_dl(dl);
            if (flags & 0x400) {
                text_y -= (s32)(s16)static_cast<u16>(nm::view::TextTextureView(pic).height()) / 2;
            }
            native::rom_draw_image_in_tiles_scaled_dl(dl, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, left, text_y, (s32)nm::view::TextTextureView(pic).width(), (s32)nm::view::TextTextureView(pic).height(), width, (s32)nm::view::TextTextureView(pic).height(), (s32)nm::view::TextTextureView(pic).pitch());
        } else {
            native::ama_draw_text_at_dl(dl, text, (s32)(s16)left, (s32)(s16)text_y, 0xFF, style & 0xFFFF, flags & 0xFFFF);
        }
        *P<u32>(list.a) = dl;
    }
}

// func_8011D4F8 (init_effect_record_objects)
// Initializes the front-end root bone and 32 effect record bones parented to it, each with the
// shared sprite quad and display list, hidden, and an identity placement matrix.
void hfs_init_effect_record_objects(void) {
    f32 mtx[4][4];
    native::eng_init_bone((s32)nm::addr::front_end_root_bone, 6, 0, 0, 0);
    nm::effect_group_bone_child() = (s32)nm::addr::superstar_select_back_page;
    native::math_gu_position_f_native(mtx, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    u32 rec = nm::addr::superstar_select_step;
    u32 mtx_dst = nm::addr::move_subcategory;
    for (s32 i = 0; i < 0x20; i++) {
        s32 obj = (s32)(rec + 8u);
        native::eng_init_bone(obj, 6, 0, 0, 0);
        *P<s32>(mtx_dst - 0x10) = (s32)nm::addr::effect_sprite_quad_vertices;
        *P<s32>(mtx_dst - 0x0C) = (s32)nm::addr::front_end_sprite_display_list;
        native::eng_give_bone_draw_object(obj, 1);
        native::qcs_add_to_draw_list_once(obj);
        *P<s32>(mtx_dst - 0x1C) = (s32)nm::addr::front_end_root_bone;
        *P<s32>(mtx_dst - 0x14) = 0;
        *P<s32>(mtx_dst - 0x18) = 0;
        nm::view::EffectRecordView(rec).bone_hidden_u() = static_cast<u8>(*P<u8>(mtx_dst - 4) | 0x80u);
        native::math_mtx_write_f(mtx_dst, mtx);
        rec += 0xF4;
        mtx_dst += 0xF4;
    }
}

// func_8011EBB0 (draw_framed_box)
// Draws a menu frame around a box using the frame picture. The rectangle comes from the field
// box (ids 0x810E/0x810F) or the menu box table, shifted by arg5 horizontally and arg4 vertically.
void hfs_draw_framed_box(P<P<void>> display_list, s32 box, s32 field_label, s32 phase, s32 arg4, s32 arg5) {
    u16 pic = nm::frame_picture();
    u32 dl = *P<u32>(display_list.a);
    if (native::gta_load_menu_picture_block_dl(dl, (s32)pic) != 0) {
        const u32 src = nm::addr::menu_box_rects + static_cast<u32>((box & 0xFF) * 8);
        s32 top = static_cast<s32>(nm::view::VertexView(src).x());
        s32 bottom = static_cast<s32>(nm::view::VertexView(src).y());
        s32 left = static_cast<s32>(nm::view::VertexView(src).z());
        s32 right = static_cast<s32>(static_cast<s16>(nm::view::VertexView(src).flag()));
        if ((u32)(box + (s32)0xFFFF7EF2u) < 2u) {
            s32 kind = native::sh_field_kind(field_label);
            if (kind < 0x14) {
                f64 bias = nm::f64_6_3();
                right = LIFT_TRUNC_W_D(((((f64)right + bias) * (f64)kind * nm::f64_0p05()) - bias));
            }
        }
        top = top + arg5 - 4;
        bottom = bottom + arg5 + 4;
        left = left + arg4 - 4;
        right = right + arg4 + 4;
        native::core_add_table_wobble_native(phase, left, right, top, bottom);

        s32 xs[4] = { left, left + 0xC, right - 0xC, right };
        s32 ys[4] = { top, top + 0xC, bottom - 0xC, bottom };
        s32 vtx_cur = nm::menu_vertex_cursor();
        nm::view::GfxView(dl).w0() = 0x01010020;
        nm::view::GfxView(dl).w1() = native::os_virtual_to_physical(vtx_cur);
        for (s32 i = 0; i < 4; ++i) {
            for (s32 j = 0; j < 4; ++j) {
                s32 vtx = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = vtx + 0x10;
                s32 tex_t = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)i);
                s32 tex_s = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)j);
                native::ovl_init_sprite_rect(vtx, xs[j], ys[i], tex_s, tex_t);
            }
        }
        dl += 8u;
        nm::view::GfxView(dl).w0() = (s32)0xDE000000u;
        nm::view::GfxView(dl).w1() = 0x14A930;
        *P<u32>(display_list.a) = dl + 8u;
    }
}

// func_8011F22C (close_superstar_select)
// Slides the Superstar Select title, the nine photo tiles and the supporting widgets off screen,
// clears the held selection and sets the select step to 4 (rebuild frame).
void hfs_close_superstar_select(void) {
    native::otf_make_select_box_title(nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 4);
    for (s32 i = 0; i < 9; i++) {
        native::roster_edit_photo_tile(i, 0, nm::select_box(), (s32)nm::addr::select_boxes, (s32)nm::select_box_half(), 4);
    }
    native::gwm_menu_widget_command(0, 0, 0xF, 5, 0, 0);
    native::maf_select_title_widgets(0);
    native::pmc_select_picture_widgets(0);
    native::gwm_menu_widget_command(1, 0x37, 0x12, 5, 0, 1);
    native::htm_show_select_info(0, (s32)static_cast<u8>(nm::superstar_select_info_flag()));
    native::gwm_menu_widget_command(1, 0x28, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x29, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x2B, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x2C, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x34, 0x12, 5, 0, 1);
    nm::select_held_box() = -1;
    nm::select_held_row() = -1;
    nm::superstar_select_step() = 4;
}

// func_801211F8 (knock_men_off_apron)
// Puts every other active wrestler standing on the apron within range of 'wrestler' into the
// knocked-off state (0x70), tagging them with the hit flags and the attacker's slot.
// In team matches (2v2 tag, 3v3, 4v4+ Survivor Series), never knocks down teammates of the
// whipper (when attacker was Irish Whipped: run_flags & kBit20) or teammates of the runner/diver.
void hfs_knock_men_off_apron(P<void> wrestler, s32 hit_flags) {
    s32 count = nm_slot_count();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    const nm::view::WrestlerView attacker(wrestler);
    const u32 mflags = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    const bool is_team_match = (mflags & (nm::consts::MatchFlags::kTeamLow | nm::consts::MatchFlags::kTeamHigh)) != 0u;
    bool protect_side = false;
    u8 protected_side_bit = 0u;
    if (is_team_match) {
        constexpr u8 kSideBit = nm::consts::WrestlerFlags::ControlFlags::kSideSelect;
        const bool is_whipped = (static_cast<u8>(attacker.run_flags()) & nm::consts::WrestlerFlags::RunFlags::kBit20) != 0u;
        if (is_whipped) {
            const s32 whip_slot = static_cast<s32>(attacker.target_slot());
            if (whip_slot >= 0 && whip_slot < count && wrestlers[whip_slot].superstar_s() != -1) {
                protected_side_bit = static_cast<u8>(wrestlers[whip_slot].control_flags()) & kSideBit;
            } else {
                protected_side_bit = (static_cast<u8>(attacker.control_flags()) & kSideBit) ^ kSideBit;
            }
            protect_side = true;
        } else {
            protected_side_bit = static_cast<u8>(attacker.control_flags()) & kSideBit;
            protect_side = true;
        }
    }
    for (s32 i = 0; i < count; i++) {
        const nm::view::WrestlerView target = wrestlers[i];
        if (i != attacker.slot() && target.superstar_s() != -1) {
            if (protect_side &&
                (static_cast<u8>(target.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kSideSelect) == protected_side_bit) {
                continue;
            }
            u16 area = target.area_bits();
            if ((area & 2u) && !(area & 1u) && !(target.flags_80() & 1u) && !(area & 0x800u)) {
                f32 dist = native::math_distance_xz(static_cast<s32>(attacker.field_ptr<void>(nm::field::Wrestler::body_x).a), static_cast<s32>(target.field_ptr<void>(nm::field::Wrestler::body_x).a));
                f64 d64 = (f64)dist;
                if (d64 <= nm::f64_66()) {
                    native::wh_set_state_letting_go(static_cast<s32>(target.addr()), 0x70);
                    target.hit_flags() = hit_flags | 0x80000;
                    target.link_slot() = (s32)attacker.slot();
                }
            }
        }
    }
}

// func_801311F4 (tournament_half_range)
// Returns the next selectable tournament row after n, wrapping within the group of rows that n
// belongs to for the current tournament phase and skipping rows whose low flag bits are set.
s32 hfs_tournament_half_range(s32 n) {
    s32 cur = n;
    s32 lo;
    s32 hi;
    s32 phase = nm::tournament_phase();
    if (phase == 1) {
        lo = 1;
        hi = nm::entrant_count() + 1;
    } else if (phase == 2) {
        if (cur >= 6) {
            lo = 6;
            hi = nm::mode_number() + 6;
        } else {
            lo = 1;
            hi = nm::entrant_count() + 1;
        }
    } else {
        s32 hb = nm::bracket_half_b();
        if (cur >= hb + 1) {
            lo = hb + 1;
            hi = hb + nm::bracket_half_a() + 1;
        } else {
            lo = 1;
            hi = hb + 1;
        }
    }
    s32 rows = static_cast<s32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a);
    do {
        cur += 1;
        if (cur >= hi) {
            cur = lo;
        }
    } while (nm::view::MenuRowView(rows)[cur].flags() & 0xFu);
    return cur;
}

// func_80008A58 (text_colour_index)
// Maps a text colour escape letter (R, G, B, K, P, O, C, W, Y, H; either case) to a palette
// index. H toggles highlight relative to the current colour; unknown letters keep the current colour.
u32 hfs_text_colour_index(s32 letter) {
    switch (letter & 0xFF) {
    case 0x52: case 0x72: return 0xAu;
    case 0x47: case 0x67: return 0xCu;
    case 0x42: case 0x62: return 0xDu;
    case 0x4B: case 0x6B: return 1u;
    case 0x50: case 0x70: return 6u;
    case 0x4F: case 0x6F: return 9u;
    case 0x43: case 0x63: return 7u;
    case 0x57: case 0x77: return 0xFu;
    case 0x59: case 0x79: return 0xBu;
    case 0x48: case 0x68: {
        u8 cur = nm::text_current_colour();
        return (cur == 0xFu) ? 0xBu : (u32)cur;
    }
    default:
        return (u32)nm::text_current_colour();
    }
}

// func_8000A4DC (load_fonts)
// Loads the proportional font only (load == 0), or all font and escape-icon files and allocates
// and clears the text texture cache (128 entries) and text records (40 entries).
void hfs_load_fonts(s32 load) {
    if (load == 0) {
        native::files_read_native(0x4477, (s32)nm::addr::proportional_font_glyphs);
        return;
    }
    native::files_read_native(0x4993, (s32)nm::addr::text_escape_icons);
    native::files_read_native(0x4478, (s32)nm::addr::fixed_font_glyphs);
    native::files_read_native(0x4479, (s32)nm::addr::fixed_font_glyphs_alt);
    native::files_read_native(0x4477, (s32)nm::addr::proportional_font_glyphs);
    s32 tex = nm_arg<s32>(native::mem_heap_alloc(0xE00));
    nm::text_textures() = tex;
    for (s32 i = 0; i < 0x80; i++) {
        nm::view::TextTextureView(tex + i * 0x1C).string() = 0;
        nm::view::TextTextureView(tex + i * 0x1C).picture_i() = 0;
    }
    s32 recs = nm_arg<s32>(native::mem_heap_alloc(0xDC0));
    nm::text_records() = recs;
    for (s32 j = 0; j < 0x28; j++) {
        nm::view::OSScTaskView(recs + j * 0x58).msg_q() = 0;
        nm::view::OSScTaskView(recs + j * 0x58).msg() = 0;
    }
    *P<s32>(nm::addr::font_load_state_flag) = 0;
}

// func_800346B4 (cont_pack_read_data)
// Fills the PIF command buffer with a "read controller" request (command 4) for every
// controller channel, terminated by 0xFE.
void hfs_cont_pack_read_data(void) {
    P<s32> w(nm::addr::pif_buffer_last_word);
    for (s32 k = 0xE; k >= 0; k--) {
        *w = 0;
        w -= 4;
    }
    nm::pif_buffer_status() = 1;
    P<s8> dst(nm::addr::pif_ram_buffer);
    s32 n = (s32)nm::controller_channels();
    for (s32 i = 0; i < n; i++) {
        nm::view::PifCmdPacketView(dst).tx_len() = static_cast<s8>(0xFF);        nm::view::PifCmdPacketView(dst).rx_len() = static_cast<s8>(0x01);        nm::view::PifCmdPacketView(dst).cmd() = 0x04;        nm::view::PifCmdPacketView(dst).arg0() = static_cast<s8>(0x01);        nm::view::PifCmdPacketView(dst).arg1() = static_cast<s8>(0xFF);        nm::view::PifCmdPacketView(dst).arg2() = static_cast<s8>(0xFF);        nm::view::PifCmdPacketView(dst).byte_6() = 0xFF;
        nm::view::PifCmdPacketView(dst).byte_7() = 0xFF;
        dst += 8;
        n = (s32)nm::controller_channels();
    }
    *dst = (s8)0xFE;
}

// func_80038EF0 (gb_pak_power)
// Switches the GB Pak cartridge power on or off by writing a 32-byte block to address 0x580,
// re-initializing the pak once if the write reports it changed. After power-on, waits on a timer.
s32 hfs_gb_pak_power(P<void> pfs, s32 on) {
    u8 buf[32];
    for (s32 i = 0x1F; i >= 0; i--) {
        buf[i] = static_cast<u8>(on);
    }
    s32 res = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0x580, buf, 0);
    if (res == 2) {
        res = native::caa_gb_pak_init(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), P<void>(pfs), nm::view::OSPfsView(pfs).channel());
        if (res == 0) {
            res = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0x580, buf, 0);
            if (res == 2) {
                res = 4;
            }
        }
    }
    if (on != 0) {
        native::agm_set_timer(P<void>(nm::addr::gb_pak_timer), 0, 0x55D4A8, 0, 0, (s32)nm::addr::gb_pak_timer_queue, (s32)nm::addr::gb_pak_timer_message);
        native::os_recv_mesg((s32)nm::addr::gb_pak_timer_queue, 0, 1);
    }
    return res;
}

// func_800E1830 (draw_name_into_plate)
// Draws the slot's superstar short name, horizontally centred, into that slot's name plate
// picture. Empty slots are skipped.
void hfs_draw_name_into_plate(s32 slot) {
    s32 s = (s32)(s16)slot;
    if ((native::wh_slot_superstar(s) << 16) <= 0) {
        return;
    }
    s32 id = (s32)(s16)native::wh_slot_superstar(s);
    s32 cos = (s32)(s16)native::wh_slot_costume(s);
    s32 name = native::menu_superstar_short_name(id, cos);
    s32 end = static_cast<s32>(native::str_copy((s32)nm::addr::plate_name_text, name).a);
    *P<s8>(end) = 0;
    s32 width = 0;
    P<u8> p(nm::addr::plate_name_text);
    while (*p != 0) {
        u8 ch = *p;
        p += 1;
        width += nm_arg<s32>(native::pmc_glyph_width((s32)ch));
    }
    s32 pic = *P<s32>(nm::addr::rumble_name_plate_pictures + (u32)(((s32)(slot << 16)) >> 13));
    s32 x = 0x34 - (width / 2);
    P<u8> q(nm::addr::plate_name_text);
    while (*q != 0) {
        u8 ch = *q;
        q += 1;
        x = nm_arg<s32>(native::pmc_draw_glyph(pic, x, (s32)ch));
    }
}

// func_800ECEF0 (continue_saved_story)
// Restores story mode state from the saved story record (node, championship and chapter, the
// eight cast members and costumes, money and chapter data) plus the list of nodes seen.
// Returns the saved node (0 when there is no story in progress).
u32 hfs_continue_saved_story(void) {
    P<void> rec(native::save_saved_story_record());
    u16 node = *P<u16>(rec);
    if (node != 0) {
        nm::story_node() = node;
        u32 ch = (u32)native::rom_story_node_chapter((s32)*P<u16>(rec));
        nm::ref<s8>(nm::addr::story_championship) = (s8)((ch >> 4) & 0xFu);
        nm::ref<s8>(nm::addr::story_chapter) = (s8)((ch & 0xFu) + 1u);
        P<s16> cast_out(nm::addr::story_node + 0x18);
        P<void> cast_in = rec;
        for (s32 i = 0; i < 8; i++) {
            u16 packed = nm::view::SceneTextRecView(cast_in).w2();
            *cast_out = (s16)(packed & 0xFFFu);
            *P<s8>(nm::addr::story_cast_costumes + i) = (s8)((packed >> 12) & 3u);
            cast_out += 2;
            cast_in += 2;
        }
        nm::story_money() = (s32)nm::view::StorySaveTextRecView(rec).word_12();
        native::mem_copy_memory((s32)(rec + 0x14), (s32)nm::addr::story_chapter_men, 0x64);
        native::mem_copy_memory((s32)(rec + 0x78), (s32)(nm::addr::story_money + 0x2C), 0x10);
        native::mem_copy_memory((s32)(rec + 0x88), (s32)(nm::addr::story_money + 0xA4), 0xA);
    }
    native::mem_copy_memory((s32)(rec + 0x92), (s32)nm::addr::story_nodes_seen, 0x31);
    return (u32)*P<u16>(rec);
}

// func_801094B8 (step_select_half_slide)
// Eases the select screen's sliding half back to rest with a constant acceleration, updates the
// moving flags of screens 26/27 and repositions the halves.
void hfs_step_select_half_slide(void) {
    s32 off = nm::select_slide_offset();
    if (off != 0) {
        if (off < 0) {
            u16 spd = (u16)(nm::ref<u16>(nm::addr::select_slide_speed) + 6u);
            nm::ref<u16>(nm::addr::select_slide_speed) = spd;
            s32 next = off + (s32)spd;
            nm::select_slide_offset() = (s16)next;
            if (!(next & 0x8000)) {
                nm::select_slide_offset() = 0;
                nm::ref<u16>(nm::addr::select_slide_speed) = 0u;
            }
        } else {
            u16 spd = (u16)(nm::ref<u16>(nm::addr::select_slide_speed) - 6u);
            nm::ref<u16>(nm::addr::select_slide_speed) = spd;
            s32 next = off + (s32)spd;
            nm::select_slide_offset() = (s16)next;
            if ((next << 16) <= 0) {
                nm::select_slide_offset() = 0;
                nm::ref<u16>(nm::addr::select_slide_speed) = 0u;
            }
        }
    }
    s16 moving = (nm::select_slide_speed() != 0) ? 1 : 0;
    nm::select_screen_26_moving() = moving;
    nm::select_screen_27_moving() = moving;
    s32 sliding = nm::select_half_sliding();
    native::awa_position_select_halves(sliding);
}

// func_8010DEB0 (scene_fade_for_next_place)
// Chooses the screen fade for the scene script position: scans its commands for a fade opcode
// (to white, 0xFF, or to black, -0xFF); a skipped scene always fades to 0xFF. Returns the target.
s32 hfs_scene_fade_for_next_place(s32 position) {
    nm::scene_fade_target() = 0;
    nm::scene_fade_step() = 0x20;
    if (nm::scene_skipped() != 0) {
        nm::scene_fade_target() = 0xFF;
    } else {
        u32 pos = static_cast<u32>(position);
        P<u8> cmd(native::story_cmd_addr(pos));
        u8 op = *cmd;
        while (op != 0) {
            if ((op & 0xF0u) == 0x10u) {
                u16 arg = nm::view::SceneFadeCmdView(cmd).w2();
                if (arg == 1u) {
                    nm::scene_fade_target() = 0xFF;
                } else if (arg == 2u) {
                    nm::scene_fade_target() = -0xFF;
                }
            }
            if (nm::view::SceneFadeCmdView(cmd).b1() != 0) {
                break;
            }
            ++pos;
            cmd = P<u8>(native::story_cmd_addr(pos));
            op = *cmd;
        }
    }
    if (nm::scene_running_effect() == 4) {
        nm::screen_fade() = nm::scene_fade_target();
    }
    return nm::scene_fade_target();
}

// func_8010EC90 (wrestler_state_25_corner_bump)
// Wrestler state 25: snaps the wrestler to his corner, plays the corner bump animation while
// turning to the corner's angle, then waits for the animation to end and moves to state 0x46.
void hfs_wrestler_state_25_corner_bump(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::maf_on_animation_ending((s32)step, 0x46);
        }
        return;
    }
    native::brc_place_at_fixed_spot((s32)his, (s32)nm::view::WrestlerView(his).corner(), 0);
    native::ama_start_animation((s32)his, 0x2F17, 0);
    s32 ang = *P<s32>(nm::addr::corner_angles + (u32)((s32)nm::view::WrestlerView(his).corner() * 4));
    if (native::pmc_turn_toward((s32)his, ang, 0x155, 0) != 0) {
        s32 next = nm::view::WrestlerView(his).phase() + 1;
        nm::view::WrestlerView(his).phase() = next;
    }
}

// func_8011E624 (draw_scroll_bar_row)
// Draws a menu row as a scroll bar spanning the row style's first point pair, using the row's
// label index and packed kind data for position and size.
void hfs_draw_scroll_bar_row(P<P<void>> display_list, P<void> row) {
    u32 g = *P<u32>(display_list.a);
    P<void> pts = nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points();
    s32 x0 = (s32)nm::view::VertexView(pts).x();
    s32 y0 = (s32)nm::view::VertexView(pts).y();
    s32 x1 = (s32)nm::view::VertexView(pts).s();
    s32 y1 = (s32)nm::view::VertexView(pts).t();
    nm::view::GfxView(g)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g)[0].w1() = 0;
    nm::view::GfxView(g)[1].w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(g)[1].w1() = 0x112CFE7F;
    nm::view::GfxView(g)[2].w0() = (s32)0xE3001001u;
    nm::view::GfxView(g)[2].w1() = 0x8000;
    u32 gfx_cur = g + 0x20u;
    u8 label_idx = nm::view::MenuRowView(row).label_index();
    u16 kdata = nm::view::MenuRowView(row).kind_data();
    native::ui_write_grey_prim_colour(P<void>(g + 0x18u), 0, (s32)nm::view::MenuRowView(row).alpha());
    native::rom_draw_scroll_bar_dl(gfx_cur, (s32)label_idx, kdata & 0xFF, kdata >> 8, x0, x1, y0, y1);
    *display_list = P<void>(gfx_cur);
}

// func_8011F304 (draw_number_caption_row)
// Draws a row made of a caption picture and a number-label picture (plus a framed box when the
// row is open), each fitted into its span of the row style.
void hfs_draw_number_caption_row(P<s32> display_list, P<void> row) {
    if (nm::view::MenuRowView(row).list_top() == 1) {
        native::hfs_draw_framed_box(P<P<void>>(display_list.a), 0x810A, 0, (s32)nm::wobble_counter(), 0, 0);
    }
    u32 dl = static_cast<u32>(*display_list);
    native::awa_load_shared_palette_dl(dl);
    s32 tid1 = (nm::view::MenuRowView(row).label() & 0x80u) ? 0xF109 : 0xF108;
    s32 pic1 = native::ui_text_id_picture(tid1, 0x30);
    if (pic1 != 0) {
        P<void> pts = nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points();
        s32 x0 = (s32)nm::view::RowStylePointView(pts)[2].x();
        s32 y0 = (s32)nm::view::RowStylePointView(pts)[2].y();
        s32 x1 = (s32)nm::view::RowStylePointView(pts)[3].x();
        s32 y1 = (s32)nm::view::RowStylePointView(pts)[3].y();
        s32 w = native::qcs_narrow_span_to_width_native(P<void>(static_cast<u32>(pic1)), x0, x1, 0x40);
        (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic1)), x0, x1, y0, y1, 0, w);
    }
    s32 pic2 = native::ui_text_id_picture((nm::view::MenuRowView(row).label() & 0xFu) + 0xF105, 0x20);
    if (pic2 != 0) {
        P<void> pts = nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points();
        s32 x0 = (s32)nm::view::RowStylePointView(pts)[0].x();
        s32 y0 = (s32)nm::view::RowStylePointView(pts)[0].y();
        s32 x1 = (s32)nm::view::RowStylePointView(pts)[1].x();
        s32 y1 = (s32)nm::view::RowStylePointView(pts)[1].y();
        s32 w = native::qcs_narrow_span_to_width_native(P<void>(static_cast<u32>(pic2)), x0, x1, 0x40);
        (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic2)), x0, x1, y0, y1, 0, w);
    }
    *display_list = static_cast<s32>(dl);
}

// func_8012060C (draw_title_reign_line)
// Draws one line of a title history: reign number, date and (if present) the holder name, each
// in its own column span at height ys.
void hfs_draw_title_reign_line(P<s32> arg0, P<void> arg1, s32 ys, P<void> entry, s32 reign) {
    u32 gfx = static_cast<u32>(*arg0);
    s32 y0 = nm::view::QuadSpanView(static_cast<u32>(ys)).start();
    s32 y1 = nm::view::QuadSpanView(static_cast<u32>(ys)).end();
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
    *arg0 = static_cast<s32>(gfx);
}

// func_801288F8 (draw_list_highlight_bar)
// Draws the wobbling highlight bar behind a list row as two end-cap quads from picture block 0x53.
void hfs_draw_list_highlight_bar(P<s32> display_list, P<void> menu_row) {
    u32 dl = static_cast<u32>(*display_list);
    if (native::gta_load_menu_picture_block_dl(dl, 0x53) != 0) {
        P<void> pts = nm::view::RowStyleView(nm::view::MenuRowView(menu_row).style()).points();
        s32 x0 = (s32)nm::view::RowStylePointView(pts)[2].x();
        s32 y0 = (s32)nm::view::RowStylePointView(pts)[2].y();
        s32 x1 = (s32)nm::view::RowStylePointView(pts)[3].x();
        s32 y1 = (s32)nm::view::RowStylePointView(pts)[3].y();
        native::core_add_table_wobble_native((s32)nm::wobble_counter(), x0, x1, y0, y1);
        s32 left_end = (s32)*P<s16>(nm::view::RowStyleView(nm::view::MenuRowView(menu_row).style()).points() + 0x50);
        native::tfs_draw_quad_from_spans_dl(dl, x0, left_end, y0, y1, 0, 0, 0x10, 0x10);
        s32 right_start = (s32)*P<s16>(nm::view::RowStyleView(nm::view::MenuRowView(menu_row).style()).points() + 0x58);
        native::tfs_draw_quad_from_spans_dl(dl, right_start, x1, y0, y1, 0x70, 0, 0x80, 0x10);
    }
    *display_list = static_cast<s32>(dl);
}

// func_80130038 (settle_height_after_animation)
// After an animation ends, sets the wrestler's height from its end level: 0 for the floor, 90
// for ring height; level 0 falls back to the wrestler's area bits.
void hfs_settle_height_after_animation(P<void> wrestler) {
    u8 lvl = nm::view::WrestlerView(wrestler).end_level();
    if (lvl == 2u) {
        nm::view::WrestlerView(wrestler).y() = 0.0f;    } else if (lvl == 1u || lvl == 3u || lvl == 7u) {
        nm::view::WrestlerView(wrestler).y() = 90.0f;
    }
    native::qcs_set_place_from_end_level((s32)wrestler);
    u8 lvl2 = nm::view::WrestlerView(wrestler).end_level();
    if (lvl2 == 0u) {
        s32 bit2 = nm::view::WrestlerView(wrestler).area_bits() & 4;
        if (bit2 != 0) {
            nm::view::WrestlerView(wrestler).y() = 0.0f;        } else {
            nm::view::WrestlerView(wrestler).y() = 90.0f;
        }
    }
}

// func_801324E8 (mark_bracket_row)
// Changes how a bracket row is shown: mode < 0 unmarks it, 0 marks it, > 0 marks it as a swap
// source and records its and the target row's positions for the swap animation.
// Returns the low 4 bits of the row label.
s32 hfs_mark_bracket_row(s32 mode, s32 row) {
    P<void> w(static_cast<s32>(nm::bracket_widgets()) + row * 0x88 + 0x88);
    if (mode < 0) {
        nm::view::MenuRowView(w).word_5c() = 0x400;
        native::mn_set_row_layer((s32)w, 0);
        nm::view::MenuRowView(w).flags() &= 0xFFF7u;
        nm::view::MenuRowView(w).label() &= 0xFFEFu;
        return nm::view::MenuRowView(w).label() & 0xFu;
    }
    if (mode == 0) {
        nm::view::MenuRowView(w).word_5c() = 0x500;
        native::mn_set_row_layer((s32)w, 1);
        nm::view::MenuRowView(w).flags() |= 8u;
        nm::view::MenuRowView(w).label() |= 0x10u;
    } else {
        nm::view::MenuRowView(w).word_5c() = 0x500;
        native::mn_set_row_layer((s32)w, -1);
        nm::view::MenuRowView(w).label() |= 0x10u;
        nm::keyboard_value() = LIFT_TRUNC_W_S((f32)nm::view::MenuRowView(w).x());
        nm::measure_value() = LIFT_TRUNC_W_S((f32)nm::view::MenuRowView(w).y());
        w = P<void>(static_cast<s32>(nm::bracket_widgets()) + nm::keyboard_grid_column() * 0x88 + 0x88);
        nm::entrant_swap_row_x() = LIFT_TRUNC_W_S((f32)nm::view::MenuRowView(w).x());
        nm::entrant_swap_target_y() = LIFT_TRUNC_W_S((f32)nm::view::MenuRowView(w).y());
        native::mn_set_row_layer((s32)w, -1);
        nm::page_word_a() = 0xC;
        nm::page_word_b() = 0;
    }
    return nm::view::MenuRowView(w).label() & 0xFu;
}

// func_80133CD8 (init_championship_list)
// Refreshes the championship list rows from the saved titles (flagging held titles and the
// eighth row's availability) and moves the cursor off a disabled row.
void hfs_init_championship_list(void) {
    s32 rows = nm::championship_list_rows();
    native::gea_load_titles_from_save();
    nm::view::MenuRowView row_view(rows);
    u32 offset = 0;
    for (s32 i = 0; i < 8; i++) {
        const auto fl = row_view[i].flags();
        if (i == 7) {
            s32 len = native::str_length(P<s8>(native::menu_superstar_name(0xC00, 0)));
            fl = (len == 0) ? (u16)(static_cast<u16>(fl) | 1u) : (u16)(static_cast<u16>(fl) & 0xFFF0u);
        } else {
            s16 st = nm::view::TitleRecordView(kAddrTitles + offset).state_s();
            fl = (st != 0 && !(st & 2)) ? (u16)(static_cast<u16>(fl) | 8u) : (u16)(static_cast<u16>(fl) & 0xFFF7u);
        }
        offset += 0x34;
    }
    nm::championship_list_cursor() = 0;
    s16 cur = nm::view::MenuScreenView(nm::addr::championship_list_screen).cursor();
    s32 scr_rows = static_cast<s32>(P<void>(nm::view::MenuScreenView(nm::addr::championship_list_screen).rows()).a);
    if (nm::view::MenuRowView(scr_rows)[cur].flags() & 0xFu) {
        nm::view::MenuScreenView(nm::addr::championship_list_screen).cursor() = (s16)nm_arg<s32>(native::menus_move_cursor(P<void>(nm::addr::championship_list_screen), 0x100));
    }
}

// func_8013B478 (title_state)
// Returns a title's state word when it is locked or in use; in card mode (context 2) returns a
// card marker if a card match already has an entry; otherwise 0.
s32 hfs_title_state(s32 title, s32 strict) {
    P<void> rec(kAddrTitles + (u32)(title * 0x34));
    s32 context = native::ovl_menu_context();
    u16 state = nm::view::TitleRecordView(rec).state();
    if ((state & 0x10u) || ((state & 1u) && strict != 0) || ((s16)state == 1 && context != 3)) {
        return (s16)state;
    }
    if (context == 2) {
        u32 off = 0;
        for (s32 i = 0; i < 0xF; i++) {
            nm::view::PresetRecordView preset(nm::addr::card_entries + off);
            if (preset.superstar(0u) == 0) {
                return 0;
            }
            if (preset.title_slot() >= 0) {
                return (nm::card() * 0x10) | 0x10;
            }
            off += 0x22;
        }
    }
    return 0;
}

// func_8013DDF0 (keyboard_key_place)
// Sets the on-screen keyboard grid size (columns and rows) for the layout named by the row label.
void hfs_keyboard_key_place(P<void> row) {
    u16 label = nm::view::MenuRowView(row).label();
    if (label & 0x80u) {
        nm::keyboard_grid_column() = 0xF;
        nm::keyboard_grid_row() = 0x10D;
        return;
    }
    switch (label & 0xFFu) {
    case 0x40:
        nm::keyboard_grid_column() = 5;
        nm::keyboard_grid_row() = 0x14;
        return;
    case 0x44:
        nm::keyboard_grid_column() = 6;
        nm::keyboard_grid_row() = 2;
        return;
    case 0x45:
        nm::keyboard_grid_column() = 7;
        nm::keyboard_grid_row() = (nm::view::MenuRowView(row).list_top() + 6) / 7;
        return;
    case 0x48:
        nm::keyboard_grid_column() = 6;
        nm::keyboard_grid_row() = 6;
        return;
    case 0x49:
        nm::keyboard_grid_column() = 3;
        nm::keyboard_grid_row() = 5;
        return;
    default:
        nm::keyboard_grid_column() = 0xF;
        nm::keyboard_grid_row() = 6;
        return;
    }
}

// func_80003AB0 (load_file_table)
// Reads the ROM file table into the heap and builds a table of file sizes: from the next
// entry's offset, or from the file's own header when the entry's low bit is set.
void hfs_load_file_table(void) {
    s32 tbl = static_cast<s32>(native::mem_heap_alloc(0x1300C).a);
    nm::rom_file_table() = tbl;
    native::sls_read_from_rom(0x016C31D8, tbl, 0x1300C);
    nm::rom_file_sizes() = static_cast<s32>(native::mem_heap_alloc(0x13008).a);
    s32 tmp = static_cast<s32>(native::mem_heap_alloc(4).a);
    s32 entry = nm::rom_file_table();
    s32 offset = 0;
    for (u32 file = 0; file < 0x4C02u; file++) {
        s32 w0 = *P<s32>(entry);
        entry += 4;
        s32 rom_addr = (w0 & ~1) + 0x1BD150;
        s32 sz;
        if (w0 & 1) {
            native::sls_read_from_rom(rom_addr, tmp, 4);
            sz = *P<s32>(tmp);
        } else {
            sz = ((*P<s32>(entry) & ~1) + 0x1BD150) - rom_addr;
        }
        *P<s32>(nm::rom_file_sizes() + offset) = sz;
        offset += 4;
    }
    native::mem_heap_free(tmp);
}

// func_8000F278 (write_part_palette_commands)
// Writes the head of a model part's display list: an optional vertex-range command, render
// mode and combiner setup (tinted or untinted), then a jump to the triangle list or an end marker.
void hfs_write_part_palette_commands(P<void> part) {
    P<s32> g(static_cast<u32>(nm::view::ModelPartView(part).commands()));
    if (nm::view::ModelPartView(part).points() != 0 && nm::view::ModelPartView(part).point_count() < 9) {
        s32 fp = nm::view::ModelPartView(part).first_point();
        s32 pc = nm::view::ModelPartView(part).point_count();
        nm::view::GfxView(g)[0].w0() = ((fp * 2) & 0xFFFF) | 0x03000000;
        nm::view::GfxView(g)[0].w1() = ((fp + pc) * 2) & 0xFFFF;
        g += 8;
    }
    nm::view::GfxView(g)[0].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(g)[0].w1() = 0x0F0A4000;
    if (nm::tint_flag() == 0) {
        nm::view::GfxView(g)[1].w0() = (s32)0xFC45FE8Bu;
        nm::view::GfxView(g)[1].w1() = -0x604;
        nm::view::GfxView(g)[2].w0() = (s32)0xE3000A01u;
        nm::view::GfxView(g)[2].w1() = 0;
    } else {
        nm::view::GfxView(g)[1].w0() = (s32)0xFC45FEA3u;
        nm::view::GfxView(g)[1].w1() = (s32)0xF00FF83Fu;
        nm::view::GfxView(g)[2].w0() = (s32)0xE3000A01u;
        nm::view::GfxView(g)[2].w1() = 0x100000;
    }
    s32 tri = nm::view::ModelPartView(part).triangle_commands();
    if (tri != 0) {
        nm::view::GfxView(g)[3].w0() = (s32)0xDE010000u;
        nm::view::GfxView(g)[3].w1() = tri - (s32)kAddrKseg0;
    } else {
        nm::view::GfxView(g)[3].w0() = (s32)0xDF000000u;
        nm::view::GfxView(g)[3].w1() = 0;
    }
}

// Direct-DL helper for draw_screen_rectangle advancing dl in place.
void hfs_draw_screen_rectangle_dl(u32& dl, s32 left, s32 top, s32 right, s32 bottom) {
    u32 g = dl;
    s32 r = (right >= 0x1E0) ? 0x1DF : right;
    s32 y = (top < 0) ? 0 : top;
    s32 b = (bottom >= 0xF0) ? 0xEF : bottom;
    s32 l = (left < 0) ? 0 : left;
    nm::view::GfxView(g)[0].w0() = (s32)0xE7000000u;    nm::view::GfxView(g)[0].w1() = 0;    g += 8u;
    while (y < b) {
        s32 y2 = y + 4;
        if (y2 > b) y2 = b;
        nm::view::GfxView(g)[0].w0() = (((r * 4) & 0xFFF) << 12) | ((y2 * 4) & 0xFFF) | (s32)0xE4000000u;        nm::view::GfxView(g)[0].w1() = (((l * 4) & 0xFFF) << 12) | ((y * 4) & 0xFFF);        nm::view::GfxView(g)[1].w0() = (s32)0xE1000000u;        nm::view::GfxView(g)[1].w1() = 0;        nm::view::GfxView(g)[2].w0() = (s32)0xF1000000u;        nm::view::GfxView(g)[2].w1() = 0x04000400;        g += 0x18u;
        y += 4;
    }
    nm::view::GfxView(g)[0].w0() = (s32)0xE7000000u;    nm::view::GfxView(g)[0].w1() = 0;    dl = g + 8u;
}

// func_800DDEA4 (draw_screen_rectangle)
// Emits fill commands for a screen rectangle clipped to 480x240, in strips 4 pixels tall.
void hfs_draw_screen_rectangle(P<P<s32>> display_list, s32 left, s32 top, s32 right, s32 bottom) {
    u32 dl = *P<u32>(display_list.a);
    hfs_draw_screen_rectangle_dl(dl, left, top, right, bottom);
    *display_list = P<s32>(dl);
}

// func_800EEBAC (finish_story)
// Ends a story run: records the champion (or routes to context 0xC), banks the story money
// capped at the money limit, marks the chart nodes reached as seen and saves. Returns the next screen.
s32 hfs_finish_story(void) {
    s32 screen = 0x17;
    if (nm::story_championship() < 7u) {
        if (!native::story_active_direct()) {
            native::save_record_story_champion();
        }
    } else {
        nm::menu_context() = 0xC;
        screen = 0x1A;
    }
    if (native::logic_story_money_enabled()) {
        native::misc_load_money_from_save();
        s32 sm = nm::story_money();
        s32 cur_m = nm::money();
        nm::story_money_won() = sm;
        nm::story_money_before() = cur_m;
        nm::story_money() = cur_m;
        if ((u32)(cur_m + sm) > 0x05F5E0F5u) {
            nm::story_money_won() = 0x05F5E0F6 - cur_m;
        }
        nm::story_result_money_counted() = 0;
        nm::money() = cur_m + nm::story_money_won();
        native::gta_store_money_in_save();
    } else {
        nm::story_money_won() = 0;
        nm::story_result_money_counted() = 0;
    }
    for (s32 row = 0; row < 0xA; row++) {
        u8 link = *P<u8>(nm::addr::story_chart_links + row);
        if (link != 0xFFu) {
            s32 node = native::save_story_chart_node(row, (s32)(link >> 4));
            native::save_set_story_node_seen(node);
        }
    }
    nm::ref<s16>(nm::addr::story_node) = 0;
    native::tfs_save_story_progress();
    nm::ref<s16>(nm::addr::story_phase) = 0xB;
    return screen;
}

// func_80106944 (run_current_sequence)
// Front-end tick. On first run picks the opening sequence from TV type, controllers and held
// Start; then advances the timer and runs the current sequence with the matching runner.
void hfs_run_current_sequence(void) {
    u8 started = nm::front_end_started();
    nm::front_end_controller() = 0;
    nm::actor_mode() = -1;
    nm::ref<u16>(nm::addr::wobble_counter) = (u16)(nm::ref<u16>(nm::addr::wobble_counter) + 1u);
    if (started == 0) {
        if (nm::tv_type() == 0) {
            nm::front_end_sequence() = 0x61;
            nm::front_end_timer() = 0;
            nm::save_screen_kind() = 1;
        } else if (nm::connected_controllers() == 0) {
            nm::front_end_sequence() = 0x61;
            nm::front_end_timer() = 0;
        } else if (nm::pad_held() & 0x1000u) {
            nm::front_end_sequence() = 0x50;
            nm::front_end_timer() = 0;
            nm::save_state() = 0;
        } else if (*P<s32>(nm::addr::os_reset_type) == 0) {
            native::ama_store_options_in_save();
        }
    }
    s32 seq = nm::front_end_sequence();
    nm::front_end_started() = 1u;
    if (seq >= 0x2F) {
        nm::front_end_timer() = nm::front_end_timer() + 1;
        native::lkd_run_front_end_sequence_step(seq);
    } else if (seq >= 0x29) {
        nm::front_end_timer() = nm::front_end_timer() + 1;
        native::gla_play_scene_script(seq);
    } else if (seq != 0) {
        nm::front_end_timer() = nm::front_end_timer() + 1;
        native::run_entrance_step(seq);
    }
}

// func_8010F2E4 (winner_entrance_song)
// Returns the entrance song of the match winner, resolving the winning superstar according to
// the match type; 0 if there is no winner or no song.
s32 hfs_winner_entrance_song(void) {
    s32 mt = nm::match_type();
    s32 winner_id = -1;
    if (mt & 0x200) {
        u32 idx = (u32)(nm::match_winner() - 1);
        if (idx < 4u) {
            s32 ent = *P<s32>(nm::addr::slot_result_entrant + idx * 0x1C);
            winner_id = (s32)*P<u16>(nm::addr::entrant_ids + (u32)(ent * 2));
        }
    } else if (mt & 4) {
        s32 low = nm::match_winner() & 3;
        if (low != 0) {
            winner_id = *P<s32>(nm::addr::winner_song_id_table + (u32)(low * 4));
        }
    } else if (mt & 1) {
        s32 w = nm::match_winner();
        if (w == 1) winner_id = nm::match_slot_superstars();
        else if (w == 2) winner_id = nm::match_slot_superstar_1();
    } else {
        s32 w = nm::match_winner();
        if (w == 1) winner_id = nm::match_slot_superstars();
        else if (w == 2) winner_id = nm::match_slot_superstar_2();
    }
    if (winner_id >= 0) {
        s32 song = native::media_entrance_song(winner_id, 0);
        return (song < 0) ? 0 : song;
    }
    return 0;
}

// func_801422D8 (step_widget_fade)
// Advances a widget's alpha by its fade step, finishes fade-in (clamp at 255) or fade-out (hide
// at 0) and writes the alpha into all of the widget's vertices.
void hfs_step_widget_fade(P<void> widget) {
    f32 alpha = nm::view::WidgetView(widget).alpha() + nm::view::WidgetView(widget).fade_step();
    nm::view::WidgetView(widget).alpha() = alpha;
    if (alpha >= 255.0f && (nm::view::WidgetView(widget).effects() & 8)) {
        nm::view::WidgetView(widget).alpha() = 255.0f;
        nm::view::WidgetView(widget).effects() &= ~8;
    }
    if (nm::view::WidgetView(widget).alpha() <= 0.0f && (nm::view::WidgetView(widget).effects() & 4)) {
        nm::view::WidgetView(widget).mode() = (s8)0x80;
        nm::view::WidgetView(widget).alpha() = 0.0f;
        nm::view::WidgetView(widget).effects() &= ~4;
    }
    f32 a = nm::view::WidgetView(widget).alpha();
    if (a >= 0.0f && a <= 255.0f) {
        s32 count = nm::view::WidgetView(widget).vertex_count();
        P<void> vtx(static_cast<u32>(nm::view::WidgetView(widget).vertices()));
        for (s32 i = 0; i < count; i++) {
            f32 cur_a = nm::view::WidgetView(widget).alpha();
            s8 ab = (cur_a >= 2.1474836e9f)
                ? (s8)(LIFT_TRUNC_W_S(cur_a - 2.1474836e9f) | (s32)0x80000000u)
                : (s8)LIFT_TRUNC_W_S(cur_a);
            nm::view::VtxView(vtx).a_() = ab;
            vtx += 0x10;
            count = nm::view::WidgetView(widget).vertex_count();
        }
    }
}

// func_801446C4 (add_small_glyph_quad)
// Writes the four vertices of a small-font glyph quad (16-wide cells) at x,y with the given
// size and RGB colour.
void hfs_add_small_glyph_quad(s32 row, s32 column, P<s16> out, s32 x, s32 y, s32 width, s32 height, s32 colour) {
    (void)row;
    P<void> v(out);
    for (s32 i = 0; i < 4; i++) {
        s16 u0 = *P<s16>(nm::addr::glyph_unit_square + (u32)(i * 4 + 0));
        s16 v0 = *P<s16>(nm::addr::glyph_unit_square + (u32)(i * 4 + 2));
        nm::view::VertexView(v).x() = (s16)(x + width * u0);
        nm::view::VertexView(v).y() = (s16)(y + height * v0);
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).flag() = 0;
        nm::view::VertexView(v).s() = (s16)((column * 0x10 + u0 * 0xF) << 5);
        nm::view::VertexView(v).t() = (s16)(v0 * 0x1E0);
        nm::view::VertexView(v).r() = (u8)(colour >> 16);
        nm::view::VertexView(v).g() = (u8)(colour >> 8);
        nm::view::VertexView(v).b() = (s8)colour;
        nm::view::VertexView(v).a_() = 0;
        v += 0x10;
    }
}

// func_801447D8 (add_big_glyph_quad)
// Writes the four vertices of a big-font glyph quad (24-wide cells) at x,y with the given size
// and RGB colour.
void hfs_add_big_glyph_quad(s32 row, s32 column, P<s16> out, s32 x, s32 y, s32 width, s32 height, s32 colour) {
    (void)row;
    P<void> v(out);
    for (s32 i = 0; i < 4; i++) {
        s16 u0 = *P<s16>(nm::addr::glyph_unit_square + (u32)(i * 4 + 0));
        s16 v0 = *P<s16>(nm::addr::glyph_unit_square + (u32)(i * 4 + 2));
        nm::view::VertexView(v).x() = (s16)(x + width * u0);
        nm::view::VertexView(v).y() = (s16)(y + height * v0);
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).flag() = 0;
        nm::view::VertexView(v).s() = (s16)((column * 0x18 + u0 * 0x17) << 5);
        nm::view::VertexView(v).t() = (s16)(v0 * 0x2E0);
        nm::view::VertexView(v).r() = (u8)(colour >> 16);
        nm::view::VertexView(v).g() = (u8)(colour >> 8);
        nm::view::VertexView(v).b() = (s8)colour;
        nm::view::VertexView(v).a_() = 0;
        v += 0x10;
    }
}

// func_8001E3A8 (free_announce_table_parts)
// Frees the announce table's four part meshes and the two stage trios (three parts each), if loaded.
void hfs_free_announce_table_parts(void) {
    native::table2_free_parts();
    if (nm::announce_table_loaded() == 0) {
        return;
    }
    u32 bone = nm::addr::announce_table_bones;
    u32 part = nm::addr::announce_table_parts;
    for (u32 i = 0; i < 4u; i++) {
        native::glc_free_part_meshes((s32)bone, (s32)part);
        bone += 0xDC;
        part += 0x34;
    }
    u32 trio_b = nm::addr::stage_trio_bones;
    u32 trio_p = nm::addr::stage_trio_parts;
    for (u32 j = 0; j < 2u; j++) {
        u32 b = trio_b;
        u32 p = trio_p;
        for (u32 k = 0; k < 3u; k++) {
            native::glc_free_part_meshes((s32)b, (s32)p);
            b += 0xDC;
            p += 0x34;
        }
        trio_b += 0x294;
        trio_p += 0x9C;
    }
    nm::announce_table_loaded() = 0u;
}

// func_8002DA78 (n_fx_save_buffer)
// Emits audio commands that save 0x170 bytes of the DMEM buffer into the effect's circular delay
// line at 'position', split into two commands when the range wraps past the end. Returns the
// next free command slot.
P<void> hfs_n_fx_save_buffer(P<void> fx, u32 position, s32 buffer, P<void> commands) {
    u32 pos = position;
    u32 base = nm::view::ALFxView(fx).base();
    u32 len2 = (u32)(nm::view::ALFxView(fx).length() * 2);
    u32 end = base + len2;
    if (pos < base) {
        pos += len2;
    }
    u32 next_pos = pos + 0x170u;
    P<void> acmd = commands;
    P<void> result;
    if (end < next_pos) {
        s32 part1 = ((s32)(end - pos) >> 1) * 2;
        nm::view::GfxView(acmd).w0() = ((part1 & 0xFFF) << 12) | (buffer & 0xFFF) | 0x06000000;
        nm::view::GfxView(acmd).w1() = native::os_virtual_to_physical((s32)pos);
        acmd = commands + 8;
        s32 part2 = ((s32)(next_pos - end) >> 1) * 2;
        nm::view::GfxView(acmd).w0() = ((part2 & 0xFFF) << 12) | ((buffer + part1) & 0xFFF) | 0x06000000;
        pos = nm::view::ALFxView(fx).base();
        result = acmd + 8;
    } else {
        nm::view::GfxView(acmd).w0() = (buffer & 0xFFF) | 0x06170000;
        result = commands + 8;
    }
    nm::view::GfxView(acmd).w1() = native::os_virtual_to_physical((s32)pos);
    return result;
}

// func_800349C0 (cont_pack_request_data)
// Fills the PIF command buffer with a per-channel request (command 3) for every controller
// channel, terminated by 0xFE.
void hfs_cont_pack_request_data(s32 command) {
    P<s32> w(nm::addr::pif_buffer_last_word);
    for (s32 k = 0xE; k >= 0; k--) {
        *w = 0;
        w -= 4;
    }
    nm::pif_buffer_status() = 1;
    P<s8> dst(nm::addr::pif_ram_buffer);
    s32 n = (s32)nm::controller_channels();
    for (s32 i = 0; i < n; i++) {
        nm::view::PifCmdPacketView(dst).tx_len() = static_cast<s8>(0xFF);        nm::view::PifCmdPacketView(dst).rx_len() = static_cast<s8>(0x01);        nm::view::PifCmdPacketView(dst).cmd() = 0x03;        nm::view::PifCmdPacketView(dst).arg0() = static_cast<s8>((u8)command);        nm::view::PifCmdPacketView(dst).arg1() = static_cast<s8>(0xFF);        nm::view::PifCmdPacketView(dst).arg2() = static_cast<s8>(0xFF);        nm::view::PifCmdPacketView(dst).byte_6() = 0xFF;
        nm::view::PifCmdPacketView(dst).byte_7() = 0xFF;
        dst += 8;
        n = (s32)nm::controller_channels();
    }
    *dst = (s8)0xFE;
}

// func_8003B0F8 (pfs_check_ram_area)
// Tests that the Controller Pak's first page is writable: saves it, writes a 0..31 byte pattern,
// reads it back, and restores the original. Returns 0xB if the pattern did not stick, or the
// first I/O error.
s32 hfs_pfs_check_ram_area(s32 pfs) {
    u8 pat[0x20];
    u8 chk[0x20];
    u8 saved[0x20];
    s32 res = native::qcs_pfs_select_bank(pfs, 0);
    if (res != 0) {
        return static_cast<s32>(res);
    }
    s32 status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, saved);
    if (status != 0) {
        return static_cast<s32>(status);
    }
    for (s32 i = 0x1F; i >= 0; i--) {
        pat[i] = static_cast<u8>(i);
    }
    s32 w1 = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, pat, 0);
    if (w1 != 0) {
        return static_cast<s32>(w1);
    }
    s32 r2 = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, chk);
    if (r2 != 0) {
        return static_cast<s32>(r2);
    }
    bool match = true;
    for (s32 i = 0; i < 0x20; i++) {
        if (pat[i] != chk[i]) {
            match = false;
            break;
        }
    }
    if (match) {
        s32 w2 = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, saved, 0);
        return static_cast<s32>(w2);
    } else {
        return static_cast<s32>(0xB);
    }
}

// func_800E88AC (run_yes_no_choice)
// Runs a Yes/No prompt for one frame: Up/Down toggles, A confirms the highlighted answer, B
// moves to No (or cancels if already there). Draws the question and cursor sprites.
// Returns 1 for Yes, -1 for No, 0 while undecided.
s32 hfs_run_yes_no_choice(s32 question, s32 row) {
    u16 pad = nm::pad_pressed();
    s32 res = 0;
    if (pad & 0xC00u) {
        nm::yes_no_sound() = 0x406;
        nm::yes_no_choice() ^= 1;
    } else if (pad & 0x8000u) {
        if (nm::yes_no_choice() == 0) {
            nm::yes_no_sound() = 0x405;
            res = 1;
        } else {
            nm::yes_no_sound() = 0x403;
            res = -1;
        }
    } else if (pad & 0x4000u) {
        if (nm::yes_no_choice() != 0) {
            res = -1;
            nm::yes_no_sound() = 0x403;
        } else {
            nm::yes_no_choice() = 1;
            nm::yes_no_sound() = 0x406;
        }
    }
    s32 y = row * 0x14;
    s32 x = (question == 0xF5F3) ? 0x9B : 0xE0;
    native::hooks_sprite_request(question, x, y, 0x30, 0);
    native::hooks_sprite_request(0xF15B, x, static_cast<s32>(y + (nm::yes_no_choice() * 0xE)), 0x30, 0x101);
    return res;
}

// func_8010FD48 (move_bracket_marker_along_line)
// Places the bracket marker along an L-shaped line (horizontal run first, then vertical)
// according to the result reveal progress (0..255).
void hfs_move_bracket_marker_along_line(P<void> line) {
    s32 x0 = nm::view::VertexView(line).x();
    s32 y0 = nm::view::VertexView(line).y();
    s32 x1 = nm::view::VertexView(line).z();
    s32 y1 = static_cast<s16>(nm::view::VertexView(line).flag());
    s32 dx = (x0 - x1 < 0) ? (x1 - x0) : (x0 - x1);
    s32 dy = (y0 - y1 < 0) ? (y1 - y0) : (y0 - y1);
    s32 scaled = (dx + dy) * nm::result_reveal_progress();
    if (scaled < 0) scaled += 0xFF;
    s32 dist = scaled >> 8;
    s32 px;
    s32 py;
    if (dist < dx) {
        px = x0 - LIFT_DIV((x0 - x1) * dist, dx);
        py = y0;
    } else {
        px = x1;
        py = y0 - LIFT_DIV((y0 - y1) * (dist - dx), dy);
    }
    P<void> marker(static_cast<s32>(nm::bracket_widgets()) + 0x88);
    nm::view::MenuRowView(marker).x() = (f32)(nm::select_slide_offset() + px);
    nm::view::MenuRowView(marker).y() = (f32)((f64)py + nm::f64_24());
}

// func_80110200 (place_other_entrance_actors)
// For the remaining entrance scene actors (from 'first' to 3): assigns the superstar and cast
// value, places the actor on its mark and finishes loading its model. Actors with no superstar
// or no model stay hidden.
void hfs_place_other_entrance_actors(s32 first) {
    if (fullent::place_other_entrance_actors(first)) {
        return;
    }
    s32 actors = nm::ref<s32>(nm::addr::scene_actors);
    for (s32 a = first; a < 4; a++) {
        const nm::view::SceneActorView actor_v(static_cast<u32>(actors) + static_cast<u32>(a) * 0x318u);
        s32 ss = *P<s32>(nm::addr::entrance_other_actor_superstar_0 + (u32)(a * 4));
        bool placed = false;
        if (ss >= 0) {
            actor_v.mode_value_268() = (s16)ss;
            actor_v.animation() = -5;
            actor_v.mode_value_26e() = (s16)*P<s32>(nm::addr::scene_cast_values + (u32)(a * 4));
            native::gta_place_actor_on_mark(a, -0xA);
            native::core_finish_actor_model_load(a);
            if (static_cast<s16>(actor_v.loaded_superstar()) >= 0) {
                placed = true;
                if (static_cast<s16>(actor_v.load_countdown()) == 0) {
                    if (static_cast<s32>(actor_v.draw_flags()) == 0x80) {
                        s32 a16 = (s32)(s16)a;
                        actor_v.frame() = 0;
                        native::gwm_set_match_object_model(a16, a16, -1, 0);
                        actor_v.light_request() = 1;
                    }
                    actor_v.draw_flags() = 4;
                }
            }
        }
        if (!placed) {
            actor_v.draw_flags() = 0x80;
        }
    }
}

// func_80116950 (result_words_for_code)
// Fills four result-word slots from a result code: with show set, decodes two 2-bit fields
// (code 0xF leaves both unset); otherwise maps codes 1/2/other to win, loss or draw ordering.
void hfs_result_words_for_code(P<void> words, s32 code, s32 show) {
    nm::view::ResultWordsView(words).word_0() = -1;    nm::view::ResultWordsView(words).word_1() = -1;    if (show != 0) {
        if (code != 0xF) {
            nm::view::ResultWordsView(words).word_0() = 0;            nm::view::ResultWordsView(words).word_1() = 1;            s32 lo = code & 3;
            nm::view::ResultWordsView(words).word_2() = (lo == 1) ? 2 : (lo == 2 ? 3 : 1);            s32 hi = code & 0xC;
            nm::view::ResultWordsView(words).word_3() = (hi == 4) ? 2 : (hi == 8 ? 3 : 1);        }
    } else {
        nm::view::ResultWordsView(words).word_2() = 0;        nm::view::ResultWordsView(words).word_3() = 1;        if (code == 1) {
            nm::view::ResultWordsView(words).word_0() = 0;            nm::view::ResultWordsView(words).word_1() = 1;        } else if (code == 2) {
            nm::view::ResultWordsView(words).word_0() = 1;            nm::view::ResultWordsView(words).word_1() = 0;        } else {
            nm::view::ResultWordsView(words).word_0() = 2;            nm::view::ResultWordsView(words).word_1() = 2;        }
    }
}

// func_80120C00 (draw_row_kind_7b)
// Draws a kind-0x7B row: a wobbling backing picture (0x4F or 0x50 depending on the row's table
// flag) with the row's pictures laid across the same span.
static void hfs_draw_pictures_across_span_dl(u32& dl, s32 kind, s32 sx0, s32 sx1, s32 y0, s32 y1) {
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
            s32 x0 = sx0 + (s32)(((s64)(sx1 - sx0) * (s64)pic) / (s64)count);
            s32 x1 = sx0 + (s32)(((s64)(sx1 - sx0) * (s64)(pic + 1)) / (s64)count);
            s32 s0 = 0x40 - half_w;
            native::tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, s0, 0, half_w + 0x3F, 0x1F);
        }
    }
}

void hfs_draw_row_kind_7b(P<P<void>> display_list, P<void> row) {
    u32 g = *P<u32>(display_list.a);
    P<void> pts = nm::view::RowStyleView(nm::view::MenuRowView(row).style()).points();
    nm::view::GfxView(g).w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(g).w1() = 0x112CFE7F;
    u32 dl = g + 8u;
    s32 x0 = (s32)nm::view::RowStylePointView(pts)[2].x();
    s32 y0 = (s32)nm::view::RowStylePointView(pts)[2].y();
    s32 x1 = (s32)nm::view::RowStylePointView(pts)[3].x();
    s32 y1 = (s32)nm::view::RowStylePointView(pts)[3].y();
    native::core_add_table_wobble_native((s32)nm::view::MenuRowView(row).wobble_phase(), x0, x1, y0, y1);
    u8 idx = nm::view::MenuRowView(row).label_index();
    s32 pic = (*P<s8>(nm::addr::row_kind_7b_flag_table + (u32)(idx * 4)) < 0) ? 0x4F : 0x50;
    native::eng_draw_picture_in_quad_dl(dl, pic, x0, x1, y0, y1);
    x0 = (s32)nm::view::RowStylePointView(pts)[2].x();
    y0 = (s32)nm::view::RowStylePointView(pts)[2].y();
    x1 = (s32)nm::view::RowStylePointView(pts)[3].x();
    y1 = (s32)nm::view::RowStylePointView(pts)[3].y();
    hfs_draw_pictures_across_span_dl(dl, (s32)idx, x0, x1, y0, y1);
    *P<u32>(display_list.a) = dl;
}

// func_80122978 (draw_label_text_picture)
// Draws a text label into the span given by a row style point pair. Style bits narrow the span
// to the text from the left (1) or right (2) and shrink the width for small text; the span wobbles.
void hfs_draw_label_text_picture_dl(u32& dl, P<void> arg2, s32 text, s32 style, s32 wobble) {
    s32 pic = native::tfs_menu_text_picture(text, style & 0xFFF0);
    if (pic != 0) {
        native::awa_load_shared_palette_dl(dl);
        s32 x0 = (s32)nm::view::RowStylePointView(arg2)[0].x();
        s32 y0 = (s32)nm::view::RowStylePointView(arg2)[0].y();
        s32 x1 = (s32)nm::view::RowStylePointView(arg2)[1].x();
        s32 y1 = (s32)nm::view::RowStylePointView(arg2)[1].y();
        s32 w = nm::view::RowStylePointView(arg2)[1].x2();
        if (w == 0) {
            w = nm::view::RowStylePointView(arg2).x2();
        }
        if ((style & 0x8004) == 4) {
            w = (w * 0xE) / 24;
        }
        if (style & 1) {
            w = native::qcs_narrow_span_to_width_native(P<void>(static_cast<u32>(pic)), x0, x1, w);
        } else if (style & 2) {
            w = native::gta_narrow_span_to_width_right_native(P<void>(static_cast<u32>(pic)), x0, x1, w);
        }
        native::core_add_table_wobble_native(wobble, x0, x1, y0, y1);
        (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic)), x0, x1, y0, y1, 0, w);
    }
}

void hfs_draw_label_text_picture(P<s32> arg0, P<void> arg2, s32 text, s32 style, s32 wobble) {
    u32 dl = static_cast<u32>(*arg0);
    hfs_draw_label_text_picture_dl(dl, arg2, text, style, wobble);
    *arg0 = static_cast<s32>(dl);
}

// func_80129750 (draw_move_choice_details)
// Draws one line of the move choice list: number, name, icon, damage grade and two flag marks,
// each in its own cell of the row style.
void hfs_draw_move_choice_details(P<s32> arg0, P<void> menu_row, s32 arg2, s32 arg3, s32 arg4) {
    u32 gfx = static_cast<u32>(*arg0);
    s32 pts = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(menu_row).style()).points()).a);
    s32 off = arg2 * 2;
    u16 move_id = *P<u16>(nm::move_choice_list() + off);
    s32 rec = native::wrs_slot_choice_move_record(-1, (s32)move_id);
    native::caa_draw_move_row_cell_text_dl(gfx, P<s16>(pts + 0x28), 1, (s32)(*P<u16>(nm::sorted_choice_list() + off) | 0x40000000u), 0x18, arg3, arg4);
    s32 name = native::qcs_move_choice_name(-1, (s32)*P<u16>(nm::move_choice_list() + off));
    native::caa_draw_move_row_cell_text_dl(gfx, P<s16>(pts + 0x30), 1, name, 0x100, arg3, arg4);
    s32 icon = native::ui_move_icon_string(rec);
    native::caa_draw_move_row_cell_text_dl(gfx, P<s16>(pts + 0x50), 1, icon, 8, arg3, arg4);
    s32 dmg = native::sls_move_damage_grade((s32)nm::view::S8TripleView(rec).v0());
    native::caa_draw_move_row_cell_text_dl(gfx, P<s16>(pts + 0x38), 1, dmg, 8, arg3, arg4);
    s32 mark2 = (nm::view::S8TripleView(rec).v2() != 0) ? (s32)nm::addr::move_choice_flag_mark_text : 0;
    native::caa_draw_move_row_cell_text_dl(gfx, P<s16>(pts + 0x40), 1, mark2, 8, arg3, arg4 | 0x402);
    s32 mark1 = (nm::view::S8TripleView(rec).v1() != 0) ? (s32)nm::addr::move_choice_flag_mark_text : 0;
    native::caa_draw_move_row_cell_text_dl(gfx, P<s16>(pts + 0x48), 1, mark1, 8, arg3, arg4 | 0x102);
    *arg0 = static_cast<s32>(gfx);
}

// func_80140104 (init_results_table_page)
// Clears and refills the four slots' result statistics, sets the rematch/exit row label for the
// menu context and returns the results table page (0x1C).
s32 hfs_init_results_table_page(s32 rematch) {
    P<void> rows = nm::results_table_rows();
    u32 rec = nm::addr::results_table_slot_stats;
    for (s32 i = 0; i < 4; i++) {
        for (s32 k = 0xA; k >= 0; k--) {
            *P<s32>(rec + (u32)(k * 4)) = 0;
        }
        rec += 0x2C;
    }
    native::maf_fill_results_table_stats();
    nm::view::MenuRowView(rows)[1].kind_data_s() = 0;
    if (native::ovl_menu_context() == 0) {
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).label() = (rematch == 0) ? 0x61C : 0x61B;
        nm::view::MenuRowView(rows)[6].flags() &= 0xFFF0u;
    } else {
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).label() = 0x61B;
        nm::view::MenuRowView(rows)[6].flags() |= 1u;
    }
    nm::results_table_screen_cursor() = 5;
    return 0x1C;
}

// func_80142404 (set_part_on_shown_rows)
// Copies one body part's choice and colours onto another (value -> part) when both parts have
// visible rows on the part page, and updates the preview model.
void hfs_set_part_on_shown_rows(s32 part, s32 value) {
    P<void> row = nm::part_page_rows();
    P<void> row_part = NULL;
    P<void> row_val = NULL;
    for (s32 i = 0; i < 9; i++) {
        if (nm::view::MenuRowView(row).flags() & 0xFu) {
            break;
        }
        u8 idx = nm::view::MenuRowView(row).label_index();
        if ((s32)idx == part) row_part = row;
        if ((s32)idx == value) row_val = row;
        row += 0x88;
    }
    if (row_part != NULL && row_val != NULL) {
        nm::view::MenuRowView(row_part).kind_data() = nm::view::MenuRowView(row_val).kind_data();
        *P<u8>(nm::addr::part_choices + part) = *P<u8>(nm::addr::part_choices + value);
        s32 p_off = part * 2;
        s32 v_off = value * 2;
        *P<u8>(nm::addr::part_colours + p_off) = *P<u8>(nm::addr::part_colours + v_off);
        *P<u8>(nm::addr::part_second_colours + p_off) = *P<u8>(nm::addr::part_second_colours + v_off);
        native::misc_set_model_part_choice(part, (s32)*P<s8>(nm::addr::part_choices + part));
        native::sls_set_model_part_colours(part, 3, (s32)(nm::addr::part_colours + p_off));
    }
}

// func_800186D4 (set_descriptor_head_parts)
// Applies head-part overrides to a model descriptor: non-zero mesh ids, and non-zero palettes
// (with the following picture id and two colour bytes), via the head part map.
void hfs_set_descriptor_head_parts(s32 colours, s32 descriptor, P<s16> meshes, P<s16> palettes) {
    if (descriptor == 0) {
        return;
    }
    if (meshes != NULL) {
        P<s16> m = meshes;
        for (u32 i = 0; i < 0x14u; i++) {
            s16 mv = *m;
            if (mv != 0) {
                s32 idx = *P<s8>(nm::addr::descriptor_head_part_map + i);
                *P<s16>(descriptor + idx * 8) = mv;
            }
            m += 2;
        }
    }
    if (palettes != NULL) {
        P<s8> map(nm::addr::descriptor_head_part_map);
        P<s16> p = palettes;
        while ((u32)map < nm::addr::descriptor_head_part_map_end) {
            s16 pv = *p;
            if (pv != 0) {
                s32 idx = *map;
                nm::view::PartPicTripleView(descriptor + idx * 8).p2_s() = pv;
                nm::view::PartPicTripleView(descriptor + idx * 8).p1_s() = (s16)((u16)pv + 1u);
                for (u32 j = 0; j < 2u; j++) {
                    *P<u8>(descriptor + idx * 8 + (s32)j + 6) = *P<u8>(colours + (s32)j + 1);
                }
            }
            map += 1;
            p += 2;
        }
    }
}

// func_800E01A4 (show_pin_count)
// Shows the referee's count (1-3) on the HUD: plays the count sound and places the number
// sprite and its shadow. Ignored once the result is up or when the count is unchanged.
void hfs_show_pin_count(s32 count) {
    if (nm::result_up() != 0 || ((u32)((count - 1) & 0xFFFF) >= 3u)) {
        return;
    }
    if (*P<s32>(nm::hud_pin_count_object()) & 0x80) {
        nm::referee_count() = 0;
    }
    s32 c = (s32)(s16)count;
    if (nm::referee_count() == c) {
        return;
    }
    native::aud_play_menu_sound((s32)*P<s16>(nm::addr::pin_count_sounds + (u32)(c * 2)));
    nm::referee_count() = (s16)count;
    nm::referee_count_frames() = 0;
    nm::HudSpriteData sp{};
    sp.x = 0xF0;
    sp.y = 0xA;
    sp.anchor_x = 0.5f;
    sp.anchor_y = 0.0f;
    sp.scale_x = 1.0f;
    sp.scale_y = 1.0f;
    sp.red = 0xFFu;
    sp.green = 0xFFu;
    sp.blue = 0xFFu;
    sp.alpha = 0xFu;
    native::maf_place_hud_quad_points_native(P<void>(nm::addr::hud_popup_1_bone), P<void>(nm::addr::pin_count_sprites + (u32)(c * 0x34)), sp);
    sp.green = 0u;
    sp.blue = 0u;
    sp.alpha = 0u;
    s32 rc = nm::referee_count();
    native::maf_place_hud_quad_points_native(P<void>(nm::addr::hud_popup_2_bone), P<void>(nm::addr::pin_count_sprites_b + (u32)(rc * 0x34)), sp);
}

// func_800E4CE8 (spoil_pak_id_area)
// Reads the first eight pages of the Controller Pak, increments every byte and writes them back,
// deliberately invalidating that area.
void hfs_spoil_pak_id_area(void) {
    s32 buf = static_cast<s32>(native::mem_heap_alloc(0x100).a);
    native::rom_os_inval_dcache();
    for (s32 i = 0; i < 8; i++) {
        native::gcf_cont_ram_read(nm::save_lock_queue(), 0, i & 0xFFFF, buf + i * 0x20);
    }
    for (s32 k = 0; k < 0x100; k++) {
        *P<u8>(buf + k) = (u8)(*P<u8>(buf + k) + 1u);
    }
    native::rom_os_writeback_dcache();
    for (s32 j = 0; j < 8; j++) {
        native::gcf_cont_ram_write(nm::save_lock_queue(), 0, j & 0xFFFF, buf + j * 0x20, 1);
    }
    native::mem_heap_free(buf);
}

// func_800E5B04 (read_gb_save)
// Reads the GB cartridge save RAM into the buffer and checks its 32-byte signature; returns 0 on
// success, 4 on a signature mismatch, or the read error.
s32 hfs_read_gb_save(void) {
    s32 res = native::ama_read_gb_cart_ram(0, nm::gb_save_buffer(), 0xA000, 0x440);
    if (res == 0) {
        s32 buf = nm::gb_save_buffer();
        for (s32 i = 0; i < 0x20; i++) {
            if (*P<u8>(nm::addr::text_wwf_wm_the_rock + i) != *P<u8>(buf + i)) {
                res = 4;
            }
        }
    }
    return res;
}

// func_800E95E0 (wrestler_state_94_counterable_move_man)
// Wrestler state 94: keeps the pair out of walls; when the target is tied up, starts the move
// animation, counts the hit and puts both men in the move states (0x5D / 0x5E).
void hfs_wrestler_state_94_counterable_move_man(P<void> step) {
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0, 0);
    s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    if (nm::view::WrestlerView(tgt).tie_up_bits() & 1u) {
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 1);
        game::count_hit_stat_native(nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), nm_arg<u32>(1));
        native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x5D, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x5E);
    }
    native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
    native::maf_on_animation_ending((s32)step, 0x1A00);
}

// func_800EDD84 (story_rank_condition)
// Evaluates a story branch condition on the last match: 0x10 tests the result bit, 0x20/0x30/0x40
// test the match score against rising thresholds. Returns 1 if met, -1 if not.
s32 hfs_story_rank_condition(u32 bits) {
    s32 score = nm::entrant_list_count();
    u32 off = 0;
    for (s32 i = 0; i < 4; i++) {
        score = (score - (s32)*P<u8>(nm::addr::match_rating + off)) - (s32)*P<u8>(nm::addr::slot_tally_cpu_count + off);
        off += 0x1C;
    }
    s32 bit0 = nm::match_result_bits() & 1;
    s32 total = score + (bit0 == 0 ? 1 : 0);
    if (bits == 0x10u) return (bit0 != 0) ? -1 : 1;
    if (bits == 0x20u) return (total < 0xD) ? -1 : 1;
    if (bits == 0x30u) return (total < 0x10) ? -1 : 1;
    if (bits == 0x40u) return (total < 0x19) ? -1 : 1;
    return 1;
}

// func_80109EF8 (match_finish_code)
// Converts match result flag bits into a finish code, testing the bits in priority order;
// defaults to 1 (or 0xB for a flagged result when match flag 0x1000 is set).
s32 hfs_match_finish_code(s32 result) {
    if (result & 0x01000000) return 0xE;
    if (result & 0x02000000) return 0xF;
    if (result & 0x00040000) return 0xC;
    if (result & 0x00000800) return 0;
    if (result & 0x00002000) return 2;
    if (result & 0x00004000) return 3;
    if (result & 0x00010000) return 5;
    if (result & 0x00020000) return 0xD;
    if (result & 0x00080000) return 6;
    if (result & 0x00008000) return 4;
    if (result & 0x00100000) return 7;
    if (result & 0x00200000) return 8;
    if (result & 0x00400000) return 9;
    if (nm::match_flags() & 0x1000) {
        return ((result & (s32)0xE0000000u) != 0) ? 0xB : 1;
    }
    return 1;
}

// func_80113814 (build_text_grid_for_label)
// Builds the on-screen keyboard's grid lines for the layout named by the label's low byte.
s32 hfs_build_text_grid_for_label(s32 label, s32 which) {
    s32 lo = label & 0xFF;
    switch (lo) {
    case 0x40:
        return native::awa_build_number_grid_lines(which);
    case 0x44:
        return native::sls_build_text_grid_lines(3, which);
    case 0x45:
        return native::sls_build_text_grid_lines(4, which);
    case 0x48:
        return native::sls_build_text_grid_lines(6, which);
    case 0x49:
        return native::sls_build_text_grid_lines(5, which);
    default:
        return native::sls_build_text_grid_lines(2, which);
    }
}

// func_8011AF4C (place_preview_actor_on_turn)
// Computes where a preview actor stands for the current menu camera angle: slot 0 copies the
// base placement, otherwise the actor's ground offset is rotated by the camera angle.
void hfs_place_preview_actor_on_turn(s32 actor, s32 slot) {
    s32 a_off = actor * 0x10;
    if (slot == 0) {
        *P<u16>(nm::addr::preview_man_turned_x + a_off) = *P<u16>(nm::addr::preview_man_places + a_off);
        *P<u16>(nm::addr::preview_man_turned_y + a_off) = *P<u16>(nm::addr::preview_man_0_y + (u32)a_off);
        *P<u16>(nm::addr::preview_man_turned_z + a_off) = *P<u16>(nm::addr::preview_man_0_z + (u32)a_off);
        *P<u16>(nm::addr::preview_actor_angles + a_off) = *P<u16>(nm::addr::preview_man_angles + (u32)a_off);
        return;
    }
    f32 out_x = 0.0f;
    f32 out_y = 0.0f;
    f32 out_z = 0.0f;
    f32 mtx[4][4];
    P<void> place_blk(nm::addr::slot_model_place_block + (u32)(actor * 0xB24));
    s32 actors = nm::ref<s32>(nm::addr::scene_actors);
    f32 ry = (f32)((f64)((nm::menu_camera_angle() + 0x400) * -0x168) * nm::f64_0p000244140625());
    native::math_gu_position_f_native(mtx, 0.0f, ry, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    f32 dx = nm::view::GroundPlaceRecView(place_blk).x() - (f32)nm::preview_place_distance();
    f32 dz = nm::view::GroundPlaceRecView(place_blk).z() - (f32)nm::preview_place_distance_2();
    native::math_mtx_transform_point_native(mtx, dx, 0.0f, dz, out_x, out_y, out_z);
    (void)out_y;
    *P<s16>(nm::addr::preview_man_turned_x + a_off) = (s16)LIFT_TRUNC_W_S(out_x);
    *P<s16>(nm::addr::preview_man_turned_z + a_off) = (s16)LIFT_TRUNC_W_S(out_z);
    f32 spd = native::movex_anim_speed((s32)nm::view::SceneActorView(actors)[actor].anim_file());
    s16 base_ang = *P<s16>(nm::addr::preview_man_angles + (u32)a_off);
    *P<s16>(nm::addr::preview_actor_angles + a_off) = (s16)LIFT_TRUNC_W_S((f32)base_ang + spd * 11.377778f);
}

// func_8012ABD4 (wrestler_state_171_step_off_ladder)
// Wrestler state 171: releases his side of the ladder, plays the step-off animation and, when it
// ends, sets his height for inside (90) or outside (0) the ring.
void hfs_wrestler_state_171_step_off_ladder(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    nm::view::WrestlerView(his).area_bits() &= 0xFFF7u;
    P<void> his2 = nm::view::StepContextView(step).his_record();
    s32 lad = nm::view::WrestlerView(his2).ladder();
    s32 side = nm::view::WrestlerView(his2).side();
    nm::view::MatchObjectView(nm::addr::match_objects + (u32)(lad * 0xB4)).climber_side(side) = -1;
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000, 0, 2);
    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x32A8, 6);
    if (native::maf_on_animation_ending((s32)step, 0) != 0) {
        P<void> his5 = nm::view::StepContextView(step).his_record();
        s32 bit0 = nm::view::WrestlerView(his5).area_bits() & 1;
        if (bit0 == 0) {
            nm::view::WrestlerView(his5).y() = 0.0f;        } else {
            nm::view::WrestlerView(his5).y() = 90.0f;
        }
    }
}

// func_8012B894 (draw_card_match_winner)
// Draws a card match's result text: either a single line for result 5, or the winner's name
// followed by the "winner" caption.
void hfs_draw_card_match_winner(P<s32> arg0, P<void> arg1, P<void> match) {
    u32 gfx = static_cast<u32>(*arg0);
    s32 y0 = (s32)nm::view::RowStylePointView(arg1)[4].y();
    s32 y1 = (s32)nm::view::RowStylePointView(arg1)[5].y();
    u8 b1e = nm::view::CardAudienceRecView(match).costume_1e_u();
    s32 x0;
    s32 x1;
    s32 text;
    s32 width;
    if (b1e == 5u) {
        x0 = (s32)nm::view::RowStylePointView(arg1)[2].x();
        x1 = (s32)nm::view::RowStylePointView(arg1)[9].x();
        text = native::story_card_text(0xF1B0);
        width = 0x90;
    } else {
        x0 = (s32)nm::view::RowStylePointView(arg1)[3].x();
        x1 = (s32)nm::view::RowStylePointView(arg1)[9].x();
        s32 name = native::menu_superstar_name((s32)nm::view::CardAudienceRecView(match).entrant_20(), (s32)(b1e & 7u) - 1);
        s32 style = (b1e & 8u) ? 0x430 : 0x30;
        native::qcs_draw_styled_text_in_span_dl(gfx, name, style, x0, x1, y0, y1, 0x8000, 0x90);
        x0 = (s32)nm::view::RowStylePointView(arg1)[14].x();
        x1 = (s32)nm::view::RowStylePointView(arg1)[2].x();
        text = native::story_card_text(0xF65A);
        width = 0x60;
    }
    native::qcs_draw_styled_text_in_span_dl(gfx, text, 0x30, x0, x1, y0, y1, 0x8000, width);
    *arg0 = static_cast<s32>(gfx);
}

// func_801425B8 (update_part_row)
// Refreshes a part row from the part's saved choice: updates the row's choice bits and, for
// coloured parts, copies each enabled colour into the row and the colour preview tables.
void hfs_update_part_row(P<void> row) {
    s32 saved = native::awa_part_saved_choice((s32)nm::view::MenuRowView(row).label_index());
    s32 pal = native::sh_always_zero_801425B0();
    u8 idx = nm::view::MenuRowView(row).label_index();
    nm::view::MenuRowView(row).kind_data() = (u16)((nm::view::MenuRowView(row).kind_data() & 0x300u) | (u16)saved);
    P<void> tbl(nm::addr::parts_page_part_table + (u32)(idx * 0xA));
    if (nm::view::StorySaveTextRecView(tbl).b7() != 0) {
        P<u8> dst(row + 0x74);
        P<s16> bgr(nm::addr::part_row_colour_bgr555);
        s32 entry = pal;
        s32 out_i = 0;
        for (s32 i = 0; i < 6; i++) {
            if (((saved & 0x3F) >> i) & 1) {
                u8 col = *P<u8>(nm::addr::part_colours + (i + nm::view::StorySaveTextRecView(tbl).b6()));
                *dst = col;
                *P<u8>(nm::addr::part_row_colour_choices + out_i) = col;
                if (pal == 0) {
                    *bgr = 0;
                } else {
                    u16 c = *P<u16>(entry);
                    *bgr = (s16)((c >> 11) | ((c >> 1) & 0x3E0u) | ((c << 9) & 0x7C00u));
                }
                bgr += 2;
                dst += 1;
                out_i += 1;
            }
            entry += 2;
        }
        nm::state::on_rdram_write_range(row.a + 0x74u, 6u);
    }
}

// func_80004148 (read_flash_page)
// Reads one flash save page (0..0x3FD) into the read buffer, retrying up to 8 times until its
// checksum matches. Returns 0 on success, -1 on failure or a bad page number.
s32 hfs_read_flash_page(s32 page) {
    s32 result = -1;
    if ((u32)(page & 0xFFFF) < 0x3FEu) {
        for (s32 tries = 0; tries < 8; tries++) {
            native::rom_os_inval_dcache();
            ::save_read(lift_rdram, static_cast<int32_t>(nm::addr::flash_read_buffer),
                        static_cast<uint32_t>(static_cast<int32_t>(static_cast<s16>(page))) * 128u, 128u);
            s32 csum = native::mem_block_checksum(P<s32>(nm::addr::flash_read_buffer));
            s32 expected = nm::flash_read_page_checksum();
            if (csum == expected) {
                result = 0;
                break;
            }
        }
    }
    return result;
}

// func_80004CE4 (format_flash_save)
// Erases the whole flash chip, builds a fresh save header and writes it to all 0x3FE pages,
// stamping each with its page number. Returns the erase error if erasing failed, 1 as soon as a
// page write returns 0, otherwise the last write status.
s32 hfs_format_flash_save(void) {
    s32 res = native::os_flash_all_erase();
    if (res != 0) {
        return res;
    }
    nm::flash_header_generation() = 0;
    nm::view::FlashHeaderView(nm::addr::flash_header_generation).magic() = 1;
    nm::flash_header_format_id() = 0x80721;
    for (u32 i = 0; i < 8u; i++) {
        nm::view::FlashHeaderView(nm::addr::flash_header_generation + i).byte_8() = *P<u8>(nm::addr::flash_header_string_a + i);
        nm::view::FlashHeaderView(nm::addr::flash_header_generation + i).byte_18() = *P<u8>(nm::addr::flash_header_string_b + i);
    }
    nm::view::FlashHeaderView(nm::addr::flash_header_generation).flags() = 0;
    nm::flash_header_kind() = 0x4000;
    s32 status = 0;
    for (u32 j = 0; j < 0x3FEu; j++) {
        nm::view::FlashHeaderView(nm::addr::flash_header_generation).crc_a() = (u16)j;
        nm::view::FlashHeaderView(nm::addr::flash_header_generation).crc_b() = (u16)j;
        native::mem_copy_memory((s32)nm::addr::flash_header_last_page, (s32)nm::addr::flash_write_buffer, 0x80);
        status = native::brc_write_flash_page((s32)(s16)j);
        if (status == 0) {
            return 1;
        }
    }
    return status;
}

// func_8001A4A4 (fill_preset_looks)
// Zeroes a looks record and fills in one of three built-in appearance presets (1-3); any other
// preset leaves it blank.
void hfs_fill_preset_looks(s32 looks, s32 preset) {
    native::mem_zero_bytes(looks, 0x3F);
    if (preset == 1) {
        nm::view::LooksView(looks).body_type() = 0;
        nm::view::LooksView(looks).ring_attire() = 0x12;
        nm::view::LooksView(looks).face() = 0x56;
        nm::view::LooksView(looks).hair() = 1;
        nm::view::LooksView(looks).hair_colour() = 4;
        nm::view::LooksView(looks).front_hair() = 1;
        nm::view::LooksView(looks).wrist() = 1;
        nm::view::LooksView(looks).boots() = 1;
        nm::view::LooksView(looks).photo() = 0x54;
    } else if (preset == 2) {
        nm::view::LooksView(looks).body_type() = 6;
        nm::view::LooksView(looks).ring_attire() = 0x12;
        nm::view::LooksView(looks).upper_body() = 0x4E;
        nm::view::LooksView(looks).head() = 8;
        nm::view::LooksView(looks).face() = 0x49;
        nm::view::LooksView(looks).hair() = 0x17;
        nm::view::LooksView(looks).hair_colour() = 1;
        nm::view::LooksView(looks).front_hair() = 0x3C;
        nm::view::LooksView(looks).boots() = 1;
        nm::view::LooksView(looks).photo() = 0x55;
    } else if (preset == 3) {
        nm::view::LooksView(looks).body_type() = 2;
        nm::view::LooksView(looks).skin() = 3;
        nm::view::LooksView(looks).ring_attire() = 0x7F;
        nm::view::LooksView(looks).mask() = 0xD;
        nm::view::LooksView(looks).gloves() = 6;
        nm::view::LooksView(looks).gloves_colour() = 3;
        nm::view::LooksView(looks).boots() = 0x15;
        nm::view::LooksView(looks).photo() = 0x52;
    }
    nm::state::on_rdram_write_range(static_cast<u32>(looks), 0x3Fu);
}

// func_8001A5C4 (copy_slot_part_state)
// Copies a model slot's 0x2A-byte part state record to out.
void hfs_copy_slot_part_state(s32 slot, s32 out) {
    u32 src = nm::addr::model_slot_part_states + (u32)((s32)(s16)slot * 0x2A);
    u32 dst = (u32)out;
    for (u32 i = 0; i < 0x2Au; i++) {
        *P<u8>(dst + i) = *P<u8>(src + i);
    }
}

void hfs_copy_slot_part_state_native(s32 slot, nm::SlotPartState& out) {
    u32 src = nm::addr::model_slot_part_states + (u32)((s32)(s16)slot * 0x2A);
    for (u32 i = 0; i < 12u; ++i) {
        out.flags[i] = *P<u8>(src + i);
    }
    for (u32 i = 0; i < 15u; ++i) {
        out.palettes[i] = *P<u16>(src + 0x0Cu + i * 2u);
    }
}

// func_8002D950 (n_fx_load_buffer)
// Emits audio commands that load 'count' samples from the effect's circular delay line at
// 'position' into the DMEM buffer, split into two commands when the range wraps. Returns the next
// free command slot.
P<void> hfs_n_fx_load_buffer(P<void> fx, u32 position, s32 buffer, s32 count, P<void> commands) {
    u32 pos = position;
    u32 base = nm::view::ALFxView(fx).base();
    u32 len2 = (u32)(nm::view::ALFxView(fx).length() * 2);
    u32 end = base + len2;
    if (pos < base) {
        pos += len2;
    }
    s32 bytes = count * 2;
    u32 next_pos = pos + (u32)bytes;
    P<void> acmd = commands;
    P<void> result;
    if (end < next_pos) {
        s32 part1 = ((s32)(end - pos) >> 1) * 2;
        nm::view::GfxView(acmd).w0() = ((part1 & 0xFFF) << 12) | (buffer & 0xFFF) | 0x04000000;
        nm::view::GfxView(acmd).w1() = native::os_virtual_to_physical((s32)pos);
        acmd = commands + 8;
        s32 part2 = ((s32)(next_pos - end) >> 1) * 2;
        nm::view::GfxView(acmd).w0() = ((part2 & 0xFFF) << 12) | ((buffer + part1) & 0xFFF) | 0x04000000;
        pos = nm::view::ALFxView(fx).base();
        result = acmd + 8;
    } else {
        nm::view::GfxView(acmd).w0() = ((bytes & 0xFFF) << 12) | (buffer & 0xFFF) | 0x04000000;
        result = commands + 8;
    }
    nm::view::GfxView(acmd).w1() = native::os_virtual_to_physical((s32)pos);
    return result;
}

// func_800E39EC (load_story_picks)
// Unpacks 16 saved 3-byte story picks into the select pick table: two roster ordinals converted
// to superstar ids plus 2-bit costume/controller fields. With match type bit 1 set the picks are laid out two per entry.
void hfs_load_story_picks(P<u8> saved) {
    s32 tag_off = (s32)(((static_cast<u32>(nm::match_type()) >> 1) & 1u) * 0xCu);
    s32 stride = tag_off + 0xC;
    P<void> p0(nm::addr::select_picks);
    P<void> p1(nm::addr::select_picks + (u32)tag_off);
    P<void> ctrl(nm::addr::select_pick_controller);
    P<u8> s = saved;
    for (s32 i = 0; i < 0x10; i++) {
        u8 b0 = nm::view::ColourRgb8View(s).r();
        u8 b1 = nm::view::ColourRgb8View(s).g();
        u8 b2 = nm::view::ColourRgb8View(s).b();
        *P<s16>(p0) = (s16)native::roster_ord_to_id((s32)b0);
        *P<s8>(ctrl - 1) = (s8)(b2 & 3u);
        *P<s16>(p1) = (s16)native::roster_ord_to_id((s32)b1);
        nm::view::Bytes4View(p1).b2_s() = (s8)((b2 >> 2) & 3u);
        *P<s8>(ctrl) = (s8)((b2 >> 4) & 3u);
        s += 3;
        p0 += stride;
        p1 += stride;
        ctrl += stride;
    }
}

// func_800ED5AC (start_move_turnaround)
// For moves flagged 0x1800: if the attacker's area allows it, both men start the turnaround move
// directly (returns 0); otherwise the pair is sent to states 0x59/0x5A to turn first (returns 1).
// Returns 0 without doing anything for other moves.
s32 hfs_start_move_turnaround(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    P<void> mrec = nm::view::WrestlerView(his).move_record();
    if (!(nm::view::MoveRecordView(mrec).flags() & 0x1800)) {
        return 0;
    }
    if (nm::view::WrestlerView(his).area_bits() & 0x3C4u) {
        native::gameplay_wrestler_set_move((s32)his, nm::view::StepContextView(step).slot(), 0x11F);
        s32 mf = native::wrs_move_file_for_man(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0);
        P<void> h = nm::view::StepContextView(step).his_record();
        native::gameplay_wrestler_set_move(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)nm::view::WrestlerView(h).slot(), mf);
        s32 blend = (nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).grab_flags() & 0x180) ? 1 : 3;
        s32 f0 = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), f0, blend);
        s32 f1 = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 1);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), f1, blend);
        return 0;
    }
    s32 mf = native::wrs_move_file_for_man((s32)his, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0);
    P<void> h = nm::view::StepContextView(step).his_record();
    native::gameplay_wrestler_set_move(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)nm::view::WrestlerView(h).slot(), mf);
    native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x59, static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x5A);
    return 1;
}

// func_800EFFD4 (draw_text_box_lines)
// Draws 'count' text line pictures centred horizontally, 16 pixels apart, stacked so the block
// ends at y = 0x68.
void hfs_draw_text_box_lines(P<s32> display_list, P<P<void>> lines, s32 count) {
    u32 gfx = static_cast<u32>(*display_list);
    s32 y = 0x68 - count * 0x10;
    P<P<void>> line = lines;
    for (s32 i = 0; i < count; i++) {
        P<void> pic = *line;
        s32 w = nm::view::TextTextureView(pic).pitch();
        s32 h = nm::view::TextTextureView(pic).height();
        s32 x = (0x1E0 - w) / 2;
        native::htm_draw_image_in_tiles_dl(gfx, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), 0, x, y, w, h, w, h);
        y += 0x10;
        line += 4;
    }
    *display_list = static_cast<s32>(gfx);
}

// func_80108494 (draw_full_screen_picture_blend)
// Draws a full-screen picture, optionally cross-faded over an under-picture by 'level'; if
// neither picture is available, draws a full screen fade instead.
void hfs_draw_full_screen_picture_blend(P<P<void>> list, s32 picture, s32 under_picture, s32 level) {
    s32 drawn = 0;
    u32 g0 = *P<u32>(list.a);
    nm::view::GfxView(g0)[0].w0() = (s32)0xDE000000u;
    nm::view::GfxView(g0)[0].w1() = 0xF3748;
    nm::view::GfxView(g0)[1].w0() = (s32)0xFA000000u;
    nm::view::GfxView(g0)[1].w1() = 0xFF;
    *P<u32>(list.a) = g0 + 0x10u;
    const nm::PictureData under = native::menu_text_picture_data_native(under_picture);
    if (under.picture != 0 && level < 0xFF) {
        native::caa_draw_picture_over_screen(list, under.picture, under.pixels, under.palette);
        u32 g = *P<u32>(list.a);
        nm::view::GfxView(g).w0() = (s32)0xFA000000u;
        nm::view::GfxView(g).w1() = level & 0xFF;
        *P<u32>(list.a) = g + 8u;
        drawn = 1;
    }
    const nm::PictureData top = native::menu_text_picture_data_native(picture);
    if (top.picture != 0) {
        drawn = 1;
        native::caa_draw_picture_over_screen(list, top.picture, top.pixels, top.palette);
    }
    if (drawn == 0) {
        native::awa_draw_screen_fade(P<s32>(list.a), -0x100);
    }
}

// func_8011D1A4 (glide_page_box_to)
// Glides the four edge widgets of the page box (widgets 4-7) to frame the rectangle
// (x, y, width, height), moving and resizing each over 10 frames.
void hfs_glide_page_box_to(s32 x, s32 y, s32 width, s32 height) {
    native::gwm_widget_glide_to(0, 4, 0xA, (f32)x, (f32)y, 0);
    native::gwm_widget_glide_to(0, 5, 0xA, (f32)x, (f32)y, 0);
    native::gwm_widget_glide_to(0, 6, 0xA, (f32)x, (f32)(y + height), 0);
    native::gwm_widget_glide_to(0, 7, 0xA, (f32)(x + width), (f32)y, 0);
    native::gwm_widget_scale_to(0, 4, 0xA, (f32)width, (f32)height, 0);
    native::gwm_widget_scale_to(0, 5, 0xA, (f32)width, 1.0f, 0);
    native::gwm_widget_scale_to(0, 6, 0xA, (f32)width, 1.0f, 0);
    native::gwm_widget_scale_to(0, 7, 0xA, 1.0f, (f32)height, 0);
}

// func_8011E404 (set_effect_draw_flags)
// Updates effect visibility: hides all 32 effect records when scene effects are off, otherwise
// shows those with an active definition; then shows or hides each live particle by comparing its
// depth with 'depth'.
void hfs_set_effect_draw_flags(s32 depth) {
    if (nm::scene_effects_state() < 0) {
        P<void> rec(nm::addr::superstar_select_step);
        for (s32 i = 0; i < 0x20; i++) {
            nm::view::EffectRecordView(rec).bone_display_list() = (s32)nm::addr::front_end_sprite_display_list;
            nm::view::EffectRecordView(rec).bone_hidden_u() |= 0x80u;
            rec += 0xF4;
        }
    } else {
        s32 count = nm::effect_record_count();
        P<void> rec(nm::addr::superstar_select_step);
        for (s32 j = 0; j < count; j++) {
            P<u8> def(P<void>(nm::view::EffectRecordView(rec).definition()));
            nm::view::EffectRecordView(rec).bone_hidden() = (*def != 0) ? 6 : (s8)0x80;
            rec += 0xF4;
            count = nm::effect_record_count();
        }
    }
    P<void> part(kAddrEffectParticles);
    for (s32 k = 0; k < 0x20; k++) {
        if (!(nm::view::ModelPartView(part).commands_b() & 0x80u)) {
            P<void> dobj = *P<P<void>>(part + 0x14);
            nm::view::ModelPartView(part).commands_b() = (LIFT_TRUNC_W_S((f32)nm::view::DrawObjectView(dobj).depth_f()) >= depth) ? 0u : 5u;
        }
        part += 0x178;
    }
}

// func_8013061C (movement_style)
// Returns the wrestler's movement style (0-6) from his ability bits; the highest set bit wins,
// 'fallback' applies when only unlisted bits are set, and 0 when none are.
s32 hfs_movement_style(P<void> wrestler, s32 fallback) {
    s32 mi = static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).match_info()).a);
    s32 flags = nm::view::MatchInfoView(mi).ability_bits();
    s32 style;
    if ((flags & 0x3F8) == 0) {
        style = 0;
    } else {
        style = (flags & 8) ? 0 : fallback;
        if (flags & 0x10) style = 1;
        if (flags & 0x20) style = 2;
        if (flags & 0x40) style = 3;
        if (flags & 0x80) style = 4;
        if (flags & 0x100) style = 5;
        if (flags & 0x200) style = 6;
    }
    return static_cast<s32>(style);
}

// func_80130D54 (refresh_tournament_page)
// Lays out the tournament page for the current phase (league table, two sides, or bracket),
// updates row flags, loads the current match's two entrants and returns page 0xA.
s32 hfs_refresh_tournament_page(void) {
    s32 phase = nm::tournament_phase();
    if (phase == 1) {
        native::caa_layout_league_table_page();
        native::ssd_tally_league_points();
    } else if (phase == 2) {
        native::caa_layout_two_sides_page();
    } else {
        native::caa_layout_bracket_page(0);
        s32 b3 = static_cast<s32>(native::mn_bracket_entry_byte_3(nm::bracket_match()));
        P<void> bw = nm::bracket_widgets();
        nm::view::MenuRowView(bw).choice() = (s8)b3;
        nm::view::MenuRowView(bw).kind_data_s() = 0;
    }
    P<void> row(static_cast<s32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a) + 0x88);
    for (s32 i = 0; i < 0x10; i++) {
        if (nm::tournament_phase() == 0) {
            nm::view::MenuRowView(row).flags() |= 1u;
        } else {
            nm::view::MenuRowView(row).label() &= 0xFF9Fu;
            nm::view::MenuRowView(row).flags() |= 8u;
        }
        row += 0x88;
    }
    s32 bm_off = nm::bracket_match() * 8;
    nm::bracket_entrant_a() = (s16)(s8)*P<u8>(nm::addr::bracket_match_entrant_a + bm_off);
    nm::bracket_entrant_b() = (s16)(s8)*P<u8>(nm::addr::bracket_match_entrant_b + bm_off);
    nm::bracket_cursor() = 0x14;
    native::menu_set_bracket_button_labels();
    return 0xA;
}

// func_80141F34 (clamp_part_choices)
// Resets any of the 21 part choices that exceed the available count and clears the matching
// part row; returns 1 if anything changed.
s32 hfs_clamp_part_choices(void) {
    s32 changed = 0;
    P<s8> ch(nm::addr::part_choices);
    for (s32 i = 0; i < 0x15; i++) {
        s32 cnt = native::util_always_zero_800E7180();
        if (*ch >= cnt) {
            *ch = 0;
            P<void> row(static_cast<s32>(P<void>(nm::view::MenuScreenView(nm::addr::parts_page_screen_record).rows()).a));
            for (s32 j = 0; j < 8; j++) {
                u16 lbl = nm::view::MenuRowView(row).label();
                if (lbl == 0xFFFFu) {
                    break;
                }
                if ((s32)(lbl & 0xFFu) == i) {
                    nm::view::MenuRowView(row).word_78() = 0;
                    nm::view::MenuRowView(row).list_count() = 0;
                    nm::view::MenuRowView(row).kind_data() = 0;
                    break;
                }
                row += 0x88;
            }
            changed = 1;
        }
        ch += 1;
    }
    return changed;
}

// func_80028888 (apply_channel_volume_and_pan)
// Computes a sound channel's final volume (level, envelope, velocity, master level and any
// fade-out) and pan, and sends them to its synth voice only when they changed. Mono forces centre pan.
void hfs_apply_channel_volume_and_pan(P<void> channel, s32 index) {
    u32 vol = (u32)((s32)nm::view::SoundChannelView(channel).level() * (s32)nm::view::SoundChannelView(channel).envelope_level() * (s32)nm::view::SoundChannelView(channel).velocity() * (s32)static_cast<s16>(nm::view::SoundChannelView(channel).volume())) >> 13;
    if (vol > 0x7FFFu) {
        vol = 0x7FFFu;
    }
    u32 master = (nm::view::SoundChannelView(channel).bank() == 0) ? (u32)nm::ref<u16>(nm::addr::sound_master_level_2) : (u32)nm::ref<u16>(nm::addr::sound_master_level_1);
    vol = (vol * master) >> 15;
    s32 stop = nm::view::SoundChannelView(channel).stop_countdown();
    if (stop != -1) {
        u32 fade = static_cast<u32>(nm::view::SoundChannelView(channel).fade_frames());
        vol = LIFT_DIVU(vol * (u32)stop, fade);
    }
    if (vol != (u32)nm::view::SoundChannelView(channel).last_volume()) {
        nm::view::SoundChannelView(channel).last_volume() = (u16)vol;
        s32 dur = nm::sound_frame_microseconds();
        native::qcs_n_al_syn_set_vol(P<void>(nm::sound_voices() + index * 0x1C), (s32)(s16)vol, dur);
    }
    s32 pan = (s32)static_cast<u8>(nm::view::SoundChannelView(channel).pan());
    s32 pscale = (s32)nm::view::SoundChannelView(channel).pan_scale();
    u32 out_pan = (u32)((pan * pscale) >> 7) & 0x7Fu;
    if (out_pan != (u32)static_cast<u8>(nm::view::SoundChannelView(channel).last_pan())) {
        nm::view::SoundChannelView(channel).last_pan() = (u8)out_pan;
        if (nm::sound_mono() != 0) {
            out_pan = 0x40u;
        }
        native::gta_n_al_syn_set_pan(P<void>(nm::sound_voices() + index * 0x1C), (s32)(out_pan & 0xFFu));
    }
}

// func_800F0C50 (draw_big_font_glyph)
// Blits a 12x24-byte big-font glyph into a 4-bit pixel buffer at column x, merging nibbles when
// x is odd. Returns the glyph record's first byte.
u32 hfs_draw_big_font_glyph(s32 character, s32 pixels, s32 x, s32 line_width) {
    s32 glyph = native::mn_big_font_glyph(character & 0xFF);
    u8 res = *P<u8>(glyph);
    s32 src = glyph;
    s32 row_off = 0;
    for (s32 i = 0; i < 0x18; i++) {
        s32 row_base = pixels + (row_off / 2);
        s32 col = x;
        for (s32 j = 0; j < 0xC; j++) {
            if (!(i == 0 && j == 0)) {
                u8 b = *P<u8>(src);
                if (b != 0) {
                    if (col & 1) {
                        *P<u8>(row_base + (col >> 1)) |= (u8)(b >> 4);
                        const u32 half_col = static_cast<u32>((col + 1) >> 1);
                        *P<u8>(row_base + half_col) |= (u8)((b & 0xFu) << 4);
                    } else {
                        *P<u8>(row_base + (col >> 1)) = b;
                    }
                }
            }
            col += 2;
            src += 1;
        }
        row_off += line_width;
    }
    return (u32)res;
}

// func_80111F74 (build_name_ticker_text)
// Builds the 19-character scrolling name ticker text starting at 'start' in the circular name
// list; letters of names that only just scrolled in are scrambled by a random shift.
void hfs_build_name_ticker_text(s32 out, s32 tick, s32 start) {
    s32 dist = 0;
    if (*P<u8>(nm::addr::name_ticker_letters_base + start) != 0) {
        do {
            dist += 1;
        } while (*P<u8>(nm::addr::text_chris_jericho + (start - dist) - 1) != 0);
    }
    u32 letter = nm::addr::text_chris_jericho + (u32)start;
    for (s32 i = 0; i < 0x13; i++) {
        if (letter >= nm::addr::name_ticker_text_end) {
            letter -= 0x14Du;
        }
        s32 shift = 0;
        if (tick - dist < 0x20) {
            shift = (native::math_next_random() % 24) + 1;
        }
        u8 ch = *P<u8>(letter);
        letter += 1;
        s32 done = native::gta_shift_letter((s32)ch, P<s8>(out + i), shift);
        dist = (done == 0) ? (dist + 1) : 0;
    }
    nm::view::CharPairView(out).b13_s() = 0;
}

// func_80116830 (show_gender_change_question)
// Shows (builds and fades in) or hides (slides out) the "change superstar gender?" confirmation
// panel and its text widgets.
void hfs_show_gender_change_question(s32 show) {
    if (show & 0xFF) {
        native::gla_make_panel_widget(0, 0x3F, 0xA0, 0x78, 0xC8, 0x64, -1, -1, 1);
        native::gwm_menu_widget_command(0, 0x3F, 0xA, -0x1388, 0, 0);
        native::gwm_make_text_widget(0, 0x40, 0xA0, 0x5A, 0xA, 0xA, (s32)nm::addr::text_would_you_like_to, 5, -1, -1);
        native::gwm_make_text_widget(0, 0x41, 0xA0, 0x64, 0xA, 0xA, (s32)nm::addr::text_change_superstar_gender, 5, 0x40, -1);
        native::gwm_make_text_widget(0, 0x42, 0xA0, 0x6E, 0xA, 0xA, (s32)nm::addr::text_you_will_have_to_reselect, 5, -1, -1);
        native::gwm_make_text_widget(0, 0x43, 0xA0, 0x78, 0xA, 0xA, (s32)nm::addr::text_options_previously_made, 5, -1, -1);
        native::gwm_make_text_widget(0, 0x44, 0xA0, 0x82, 0xA, 0xA, (s32)nm::addr::text_decide_change_gender, 5, -1, -1);
        native::gwm_menu_widget_command(0, 0x46, 2, 0x78, 0x98, 0);
        native::gwm_menu_widget_command(0, 0x48, 2, 0x78, 0x98, 0);
        for (s32 w = 0x40; w <= 0x44; w++) {
            native::gwm_menu_widget_command(0, w, 0xA, -0x2710, 0, 0);
        }
        native::gwm_menu_widget_command(0, 0x3F, 0x10, 3, 0, 1);
        native::gwm_menu_widget_command(0, 0x40, 0x10, 3, 0, 1);
        native::gwm_menu_widget_command(0, 0x41, 0x10, 3, 0, 1);
        native::gwm_menu_widget_command(0, 0x42, 0x10, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x43, 0x10, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x44, 0x10, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x46, 0x10, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x48, 0x10, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x47, 0x10, 3, 0, 0);
        native::gwm_menu_widget_command(0, 0x49, 0x10, 3, 0, 0);
    } else {
        native::gwm_menu_widget_command(0, 0x3F, 0xF, 5, 0, 1);
        native::gwm_menu_widget_command(0, 0x40, 0xF, 5, 0, 1);
        native::gwm_menu_widget_command(0, 0x41, 0xF, 5, 0, 1);
        native::gwm_menu_widget_command(0, 0x42, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x43, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x44, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x46, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x48, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x47, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x49, 0xF, 5, 0, 0);
    }
}

} // namespace native
