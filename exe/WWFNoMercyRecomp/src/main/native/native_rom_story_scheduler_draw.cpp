// Native C++ reimplementation of ROM story, scheduler, audio, and draw helpers (Batch 85).
// Clean-room implementation using game RAM layout and runtime helpers.
//
// Groups found here: wrestler state handlers and CPU plans, story/league/card/title bookkeeping and
// their save packing, front-end and intro scene setup, menu and text drawing helpers, the frame
// scheduler and OS timer/PI helpers, n_audio voice/effect/decode helpers, and Controller Pak /
// Transfer Pak / flash save access.

#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_belts.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "native_roster.h"

#include <cstdint>

extern "C" {
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateThread_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateViManager_recomp(uint8_t* rdram, recomp_context* ctx);
void osGetCount_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSetEventMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osStartThread_recomp(uint8_t* rdram, recomp_context* ctx);
void osViBlack_recomp(uint8_t* rdram, recomp_context* ctx);
void osViSetEvent_recomp(uint8_t* rdram, recomp_context* ctx);
void osViSetMode_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);

void func_800024F8(uint8_t*, recomp_context*);  // draw_node_in_view
void func_80038880(uint8_t*, recomp_context*);  // gu_mtx_float_to_fixed
void func_8003FFC0(uint8_t*, recomp_context*);  // signed_divide_64
void func_80136784(uint8_t*, recomp_context*);  // set_up_match_from_picks
}

namespace native {

u64 mem_read_bits_msb_first_host(const u8* buffer, s32 count, s32 go);

namespace {

constexpr u32 kAddrOsTimerList = nm::addr::os_timer_list_head;
constexpr u32 kAddrTransferPakPfs = nm::addr::gb_pak_pfs;
constexpr u32 kAddrTitles = nm::addr::title_records;
constexpr u32 kAddrIntroMen = nm::addr::intro_men;
constexpr u32 kAddrMenuScreens = nm::addr::menu_records;
constexpr u32 kAddrMatchObjects = nm::addr::match_objects;
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;
// Upper 32 bits of an unsigned 32x32-bit multiply.
inline u32 multu_hi(u32 a, u32 b) {
    return static_cast<u32>((static_cast<u64>(a) * static_cast<u64>(b)) >> 32);
}

// Returns the raw bit pattern of a float.
inline s32 float_bits(f32 v) {
    return __builtin_bit_cast(s32, v);
}

}  // namespace

// func_800EA3CC (wrestler_state_107_l_stance)
// Wrestler state handler (state 107, stance animation): kept out of the walls each frame; phase 0
// starts animation 0x2E65 or 0x2E66 by ability bit 0 and zeroes a step counter; phase 1 counts
// steps and waits for the animation to end.
void ssd_wrestler_state_107_l_stance(P<void> step) {
    u32 st = step.a;
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0x40000000, 0, 2);
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
        s32 next_steps = static_cast<s32>(static_cast<u16>(nm::view::WrestlerView(his).slide_steps())) + 1;
        nm::view::WrestlerView(his).slide_steps() = static_cast<u16>(next_steps);
        native::maf_on_animation_ending(static_cast<s32>(st), 0);
        return;
    }
    u32 info = static_cast<u32>(P<void>(nm::view::WrestlerView(his).match_info()).a);
    s32 bit0 = nm::view::MatchInfoView(info).ability_bits() & 1;
    s32 file = (bit0 != 0) ? 0x2E65 : 0x2E66;
    native::ama_start_animation(static_cast<s32>(his), file, 3);
    u32 his3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    nm::view::WrestlerView(his3).slide_steps() = 0U;
    u32 his4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 next_phase = nm::view::WrestlerView(his4).phase() + 1;
    nm::view::WrestlerView(his4).phase() = next_phase;
}

// func_800EBB68 (set_story_phase)
// Sets the story page phase: relabels (or disables) the two button rows from the phase table, hides
// row 2, sets the screen's movement mode for the phase and resets the cursor.
void ssd_set_story_phase(s32 phase) {
    nm::ref<s16>(nm::addr::story_phase) = static_cast<s16>(phase);
    u32 entry = nm::addr::story_phase_button_labels;
    u32 rows = static_cast<u32>(nm::story_page_rows());
    u16 listed = *P<u16>(entry);
    while (listed != 0xC) {
        if (static_cast<s32>(listed) == phase) {
            nm::view::MenuRowView row_view(rows);
            for (s32 i = 0; i < 2; ++i, entry += 2) {
                u16 label = nm::view::SceneTextRecView(entry).w2();
                const auto fl = row_view[i].flags();
                if (label != 0) {
                    row_view[i].label() = label;
                    fl = static_cast<u16>(static_cast<u16>(fl) & 0xFFF0);
                } else {
                    fl = static_cast<u16>(static_cast<u16>(fl) | 1);
                }
            }
            break;
        }
        entry += 6;
        listed = *P<u16>(entry);
    }
    u32 scr_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::story_page_screen).rows()).a);
    nm::view::MenuRowView(scr_rows)[2].flags() = static_cast<u16>(nm::view::MenuRowView(scr_rows)[2].flags() | 1);
    if (phase == 2) {
        nm::view::MenuScreenView(nm::addr::story_page_screen).moving() = 1;
    } else if (phase != 0) {
        nm::view::MenuScreenView(nm::addr::story_page_screen).moving() = 0;
    } else {
        nm::view::MenuScreenView(nm::addr::story_page_screen).moving() = 2;
    }
    nm::story_page_cursor() = 0;
}

// func_8010A19C (award_title_after_match)
// After a title match: makes the winner (and tag partner, in a tag match) the title holder, clears
// the title on the line and returns to the card screen or the pending main menu page. Returns the next screen.
s32 ssd_award_title_after_match(void) {
    s32 mt = nm::match_type();
    s32 winner = nm::winner_slot();
    s32 title = nm::title_on_the_line();
    const bool suppress_large_tag_belt =
        (title >= 0) && native::belts_index_is_tag(title) && native::menus_is_large_tag_match();
    u32 champion, partner = 0;
    s32 costume, partner_costume = 0;
    if (!suppress_large_tag_belt) {
        if ((mt & 2) != 0) {
            s32 off = winner * 4;
            champion = *P<u16>(nm::addr::match_slot_superstar_ids + off);
            costume = *P<s8>(nm::addr::match_slot_costume_bytes + off);
            partner = *P<u16>(nm::addr::match_slot_superstar_id_1 + off);
            partner_costume = *P<s8>(nm::addr::match_slot_costume_byte_1 + off);
        } else if ((mt & 0x200) != 0) {
            s32 off = winner * 2;
            champion = *P<u16>(nm::addr::match_slot_entrants + static_cast<u32>(off));
            costume = *P<s8>(nm::addr::rumble_winner_costume_bytes + off);
        } else {
            s32 off = winner * 4;
            champion = *P<u16>(nm::addr::match_slot_superstar_ids + off);
            costume = *P<s8>(nm::addr::match_slot_costume_bytes + off);
        }
        if (native::belts_is_imported_index(title)) {
            native::belts_record_match_outcome(title, static_cast<u16>(champion), costume, static_cast<u16>(partner), partner_costume);
        } else {
            native::wr_set_title_holder(title, static_cast<s32>(champion), costume, static_cast<s32>(partner), static_cast<u8>(partner_costume));
        }
    }
    native::belts_clear_active_match_title();
    nm::title_on_the_line() = -1;
    s32 context = native::ovl_menu_context();
    if (context == 2) {
        s32 rating = native::ssd_story_match_rating();
        s32 ret = native::pmc_return_to_card_after_match(rating);
        nm::screen_history_count() = 0;
        return ret;
    }
    native::otf_open_main_menu_page(static_cast<s32>(nm::pending_page_change()));
    s32 next_screen = nm::pending_page_change();
    nm::screen_history_count() = 0;
    nm::page_colour() = static_cast<s8>(-next_screen);
    nm::menu_byte_9461() = static_cast<s8>(next_screen - 2);
    return next_screen;
}

// func_80110398 (set_intro_actor_carried_items)
// Gives an intro scene actor its carried items from its mode value: the belt (mode 0x10) or one of
// several object kinds, or the actor's own weapon when its item flag 4 is set.
void ssd_set_intro_actor_carried_items(s32 actor) {
    u32 sa = nm::ref<u32>(nm::addr::scene_actors) + static_cast<u32>(actor * 0x318);
    s32 item = -1;
    s32 obj_kind = -1;
    u16 mode_hi = static_cast<u16>(nm::view::SceneActorView(sa).mode_value_26e()) & 0xF0;
    switch (mode_hi) {
    case 0x10: item = 0; break;
    case 0x20: obj_kind = 0x1B; break;
    case 0x30: obj_kind = 0x1D; break;
    case 0x40: obj_kind = 0x19; break;
    case 0x50: obj_kind = 0xB; break;
    case 0x60: obj_kind = 3; break;
    case 0x70: obj_kind = 0x16; break;
    case 0x80: obj_kind = 7; break;
    default:
        if ((nm::view::SceneActorView(sa).item_flags() & 4) != 0) {
            obj_kind = *P<s8>(nm::addr::scene_weapon_object_kinds + nm::view::SceneActorView(sa).weapon());
        }
        break;
    }
    s32 a16 = static_cast<s16>(actor);
    native::ssd_set_belt_model(a16, a16, (item << 16) >> 31);
    native::gwm_set_match_object_model(a16, a16, obj_kind, 0);
}

// func_8013364C (pak_page_to_editor)
// Controller Pak page to editor transition: once the old widgets are gone, rebuilds the page frame
// and backdrop widgets, restores the editor's page pointer and resets the pak page step.
void ssd_pak_page_to_editor(P<void> editor) {
    u32 ed = editor.a;
    nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
    s32 gone = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (gone != 0) {
        native::htm_build_page_frame_widgets(0);
        native::cfg_make_backdrop_widget(0, 0, 0x4995, 0x4994);
        native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0x64, 0);
        native::gwm_menu_widget_command(0, 0, 0, 0, 0, 0);
        native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
        native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0x64, 0);
        native::gwm_menu_widget_command(0, 4, 0, 0, -0x64, 0);
        native::gwm_menu_widget_command(0, 5, 0, 0x8000, -0x64, 0);
        native::gwm_menu_widget_command(0, 6, 0, 0x8000, -0x64, 0);
        native::gwm_menu_widget_command(0, 7, 0, 0x8000, -0x64, 0);
        u32 page = ed + 0x70;
        nm::view::EditorStateView(ed).page() = page;
        if (page != 0) {
            s32 pnum = nm::view::EditorStateView(ed).page_number();
            nm::view::EditorStateView(ed).word_74() = pnum;
        }
        nm::pak_page_step() = 0;
    }
}

// func_80146060 (league_leaders_after_result)
// League: works out the tie-break leaders for both possible outcomes of match (a, b) (match index
// in register s1) and returns the four results packed one per byte; 0 if the match is already decided.
s32 ssd_league_leaders_after_result(s32 a, s32 b) {
    s32 match = 0;
    if (*P<s8>(nm::addr::bracket_match_result + static_cast<u32>(match * 8)) != 0) {
        return 0;
    }
    u16 results[0x78]{};
    for (s32 i = 0; i < 0x78; ++i) {
        s8 rb = static_cast<s8>(*P<u8>(nm::addr::bracket_match_result + static_cast<u32>(i * 8)));
        results[i] = static_cast<u16>(static_cast<s16>(rb));
    }
    native::tfs_head_to_head_result_host(results, a, b, 0);
    s32 r0 = native::htm_break_league_ties_host(results, 0);
    s32 r1 = native::htm_break_league_ties_host(results, 1) & 0xFF;
    results[match] = 0;
    native::tfs_head_to_head_result_host(results, a, b, 1);
    s32 r2 = native::htm_break_league_ties_host(results, 0) & 0xFF;
    s32 r3 = native::htm_break_league_ties_host(results, 1);
    return static_cast<s32>(r0 | (r1 << 8) | (r2 << 16) | (r3 << 24));
}

// func_80005390 (write_gb_cart_ram)
// Writes `size` bytes to the Game Boy cartridge's RAM through the Transfer Pak on `channel`.
// Returns 0 on success, 0x80 for bad arguments, and otherwise status bits (8 = I/O error, 0x10 = cart removed).
s32 ssd_write_gb_cart_ram(s32 channel, s32 buffer, s32 address, s32 size) {
    if ((buffer != 0) && (channel >= 0) && (channel < 4) &&
        (native::core_gb_ram_range_ok(address, size) == 1)) {
        s32 status = native::sls_open_transfer_pak(channel);
        if (status == 0) {
            s32 en = native::core_enable_gb_cart_ram();
            nm::transfer_pak_result() = en;
            if (en != 0) {
                status |= 8;
            } else {
                s32 rw = native::gcf_gb_pak_read_write(static_cast<s32>(kAddrTransferPakPfs), 1, address & 0xFFFF, buffer, size & 0xFFFF);
                nm::transfer_pak_result() = rw;
                if (rw != 0) {
                    status |= 8;
                } else {
                    s32 gs = native::gam_gb_pak_get_status(static_cast<s32>(kAddrTransferPakPfs), static_cast<s32>(nm::addr::transfer_pak_status));
                    nm::transfer_pak_result() = gs;
                    if (gs != 0) {
                        status |= 8;
                    } else if ((nm::transfer_pak_status() & 1) == 0) {
                        status = 0x10;
                    }
                }
            }
        }
        native::misc_close_transfer_pak();
        return status;
    }
    return 0x80;
}

// func_800E5C30 (allocate_scene_actors)
// Allocates up to 8 scene actor records (0x318 bytes each) plus extended part-state storage for
// slots 4..7, and resets them: no Superstar, looks bytes cleared to -1, hidden, at origin facing 0x800.
void ssd_allocate_scene_actors(void) {
    constexpr u32 kAllocSize = static_cast<u32>(native::kStorySceneMaxSlots) * 0x318u + 4u * 0x2Au;
    u32 block_base = static_cast<u32>(static_cast<s32>(native::mem_heap_alloc(static_cast<s32>(kAllocSize)).a));
    nm::ref<u32>(nm::addr::scene_actors) = block_base;
    nm::state::on_scene_actors_alloc(block_base);
    native::scene_ext_state().ext_part_states_rdram = block_base + static_cast<u32>(native::kStorySceneMaxSlots) * 0x318u;
    native::scene_reset_ext_slots();
    u32 block = block_base;
    u32 entry = nm::addr::scene_actor_pool_start;
    for (s32 i = 0; i < native::kStorySceneMaxSlots; ++i, block += 0x318, entry += 4) {
        for (s32 k = 0; k < 0x3F; ++k) {
            *P<s8>(block + 0x270 + static_cast<u32>(k)) = -1;
        }
        nm::state::on_rdram_write_range(block + 0x270u, 0x3Fu);
        nm::view::SceneActorView(block).built_photo() = 0;
        native::mem_copy_memory(static_cast<s32>(block + 0x270), static_cast<s32>(block + 0x2AF), 0x3F);
        nm::view::SceneActorView(block).mode_value_268() = -1;
        nm::view::SceneActorView(block).loaded_superstar() = -1;
        nm::view::SceneActorView(block).wanted_superstar() = -1;
        nm::view::SceneActorView(block).mode_value_26e() = -1;
        nm::view::SceneActorView(block).costume() = -1;
        nm::view::SceneActorView(block).item_flags() = -1;
        nm::view::SceneActorView(block).wanted_animation() = -1;
        nm::view::SceneActorView(block).anim_change() = 0;
        nm::view::SceneActorView(block).show_request() = 0;
        nm::view::SceneActorView(block).start_frame() = 0;
        nm::view::SceneActorView(block).frame() = 0;
        nm::view::SceneActorView(block).anim_file() = 0;
        nm::view::SceneActorView(block).animation() = 0;
        nm::view::SceneActorView(block).load_countdown() = 0;
        nm::view::SceneActorView(block).draw_flags() = 0x80;
        nm::view::SceneActorView(block).z() = 0.0f;
        nm::view::SceneActorView(block).y() = 0.0f;
        nm::view::SceneActorView(block).x() = 0.0f;
        nm::view::SceneActorView(block).facing() = 0x800;
        if (i < 4) *P<s32>(entry) = -1;
    }
}

// func_800EA6DC (sequence_song_code)
// Returns the song code for the current front-end sequence: 0 or a fixed code for some sequences,
// -1 for "leave the music alone"; several sequences also fade the music out here.
s32 ssd_sequence_song_code(void) {
    s32 seq = nm::front_end_sequence();
    switch (seq) {
    case 0x38: case 0x39: case 0x3A: case 0x3B: case 0x3C:
    case 0x50: case 0x52: case 0x55: case 0x61: case 0x62: case 0x63:
        return 0;
    case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E:
    case 0x5F: case 0x60: case 0x64: case 0x65: case 0x66: case 0x67:
    case 0x68: case 0x69: case 0x6B:
        return -1;
    case 0x56: case 0x57:
        return nm::save_screen_kind();
    case 0x58:
        native::media_play_song(0, 8, 0);
        return -1;
    case 0x2A:
        return 0xA;
    case 0x6D: case 0x6E:
        native::media_play_song(0, 0x10, 0);
        return -1;
    default:
        native::media_play_song(0, 0, 0);
        return -1;
    }
}

// func_801111C0 (draw_intro_featured_names)
// Draws the featured Superstar name (and the partner name for two of the features) on an intro
// layer, revealing letters according to the layer's frame counter. Advances *list.
void ssd_draw_intro_featured_names(P<P<void>> list, P<void> layer) {
    u32 gfx = *P<u32>(list.a);
    nm::view::GfxView(gfx)[0].w0() = static_cast<s32>(0xFA000000);
    nm::view::GfxView(gfx)[0].w1() = 0xFF;
    nm::view::GfxView(gfx)[1].w0() = static_cast<s32>(0xFB000000);
    nm::view::GfxView(gfx)[1].w1() = 0;
    nm::view::GfxView(gfx)[2].w0() = static_cast<s32>(0xE3000C00);
    nm::view::GfxView(gfx)[2].w1() = 0;
    u32 cursor = gfx + 0x18;
    native::awa_load_shared_palette_dl(cursor);

    u16 lf = static_cast<u16>(nm::view::IntroLayerView(layer).frame());
    s32 letters = (((lf & 0xFF) - 0xA) / 2) + 1;
    s32 feature = ((lf >> 12) & 7) - 1;
    s32 partner = (feature == 1) ? 4 : ((feature == 5) ? 6 : 0);

    s32 pic1 = native::tfs_menu_text_picture(*P<s32>(nm::addr::intro_featured_name_texts + static_cast<u32>(feature * 4)), static_cast<s32>(*P<u16>(nm::addr::intro_featured_name_styles + static_cast<u32>(feature * 2))));
    if (pic1 != 0) {
        u32 p1 = static_cast<u32>(pic1);
        s32 w = native::misc_measure_text(nm::view::TextTextureView(p1).string(), static_cast<s32>(nm::view::TextTextureView(p1).style()), letters) & 0xFFFF;
        s32 h = nm::view::TextTextureView(p1).height();
        native::htm_draw_image_in_tiles_dl(cursor, static_cast<s32>(P<void>(nm::view::TextTextureView(p1).picture()).a), 0, 0x20, 0x82, static_cast<s32>(nm::view::TextTextureView(p1).pitch()), h, w, h);
    }
    if (partner != 0) {
        s32 pic2 = native::tfs_menu_text_picture(*P<s32>(nm::addr::intro_featured_name_texts + static_cast<u32>(partner * 4)), static_cast<s32>(*P<u16>(nm::addr::intro_featured_name_styles + static_cast<u32>(partner * 2))));
        if (pic2 != 0) {
            u32 p2 = static_cast<u32>(pic2);
            s32 w = native::misc_measure_text(nm::view::TextTextureView(p2).string(), static_cast<s32>(nm::view::TextTextureView(p2).style()), letters) & 0xFFFF;
            s32 h = nm::view::TextTextureView(p2).height();
            native::htm_draw_image_in_tiles_dl(cursor, static_cast<s32>(P<void>(nm::view::TextTextureView(p2).picture()).a), 0, 0x1C0 - nm::view::TextTextureView(p2).pitch(), 0x5A, static_cast<s32>(nm::view::TextTextureView(p2).pitch()), h, w, h);
        }
    }
    *list = P<void>(cursor);
}

// func_8012FEFC (copy_body_points_fragment)
// Register-level loop fragment: for each of the four wrestlers copies 19 body points from the
// model bones into the wrestler record and stores the scaled body position. Offsets arrive in t2-t5 and the scale in f4.
void ssd_copy_body_points_fragment(void) {
    const f64 scale = nm::body_points_f64_0p5();
    s32 wrestler_off = 0;
    s32 out_off = 0;
    s32 copy_off = 0;
    s32 point_off = 0;
    do {
        u32 to = static_cast<u32>(copy_off + 0xC);
        s32 from = wrestler_off + 0x7C;
        for (s32 pt = 1; pt < 0x14; ++pt) {
            u32 src = static_cast<u32>(from + point_off);
            nm::view::Vec3iView(to).x() = nm::view::Vec3iView(src).x();
            nm::view::Vec3iView(to).y() = nm::view::Vec3iView(src).y();
            nm::view::Vec3iView(to).z() = nm::view::Vec3iView(src).z();
            to += 0xC;
            from += 0x7C;
        }
        const nm::view::WrestlerView out_wrestler(nm::addr::wrestler_records + static_cast<u32>(out_off));
        out_wrestler.body_x() =
            static_cast<f32>(static_cast<f64>(*P<f32>(nm::addr::wrestler_place_x + static_cast<u32>(wrestler_off)) +
                                              *P<f32>(nm::addr::model_bone_22_world_x + static_cast<u32>(wrestler_off))) * scale);
        out_wrestler.body_y() =
            static_cast<f32>(static_cast<f64>(*P<f32>(nm::addr::wrestler_place_y + static_cast<u32>(wrestler_off)) +
                                              *P<f32>(nm::addr::model_bone_22_world_y + static_cast<u32>(wrestler_off))) * scale);
        out_wrestler.body_z() =
            static_cast<f32>(static_cast<f64>(*P<f32>(nm::addr::wrestler_place_z + static_cast<u32>(wrestler_off)) +
                                              *P<f32>(nm::addr::model_bone_22_world_z + static_cast<u32>(wrestler_off))) * scale);
        copy_off += 0x358;
        wrestler_off += 0xB24;
        out_off += 0x358;
        } while (wrestler_off < 0x2C90);
}

// func_80137C28 (toggle_select_page_list)
// Advances the select page's extra list through its open/close states (select_state values -0x81,
// -0x82, 1, 0x81), showing or hiding rows 9 and 12, then refills the rows and fixes the cursor.
void ssd_toggle_select_page_list(s32 screen) {
    s32 st = nm::select_state();
    u32 scr = kAddrMenuScreens + static_cast<u32>(screen * 0x138);
    u32 rows = static_cast<u32>(static_cast<P<void>>(nm::view::MenuScreenView(scr).rows()).a);
    u32 row9 = rows + 9 * 0x88;
    u32 row12 = rows + 12 * 0x88;
    if (st == -0x81) {
        nm::view::MenuRowView(row12).alpha() = static_cast<s8>(0xFF);
        nm::view::MenuRowView(row12).kind_data() = 0x4000;
        nm::select_state() = 1;
        nm::view::MenuRowView(row12).list_top() = 0;
        nm::view::MenuRowView(row9).flags() = static_cast<u16>(nm::view::MenuRowView(row9).flags() & 0xFFF7);
        nm::view::MenuRowView(row12).flags() = static_cast<u16>(nm::view::MenuRowView(row12).flags() & 0xFFF0);
        nm::view::MenuScreenView(scr).cursor() = 0xC;
    } else if (st == -0x82) {
        nm::select_state() = 0x81;
    } else if (st == 1) {
        nm::view::MenuRowView(row9).flags() = static_cast<u16>(nm::view::MenuRowView(row9).flags() | 8);
        nm::view::MenuRowView(row12).flags() = static_cast<u16>(nm::view::MenuRowView(row12).flags() | 8);
        u32 rows2 = static_cast<u32>(static_cast<P<void>>(nm::view::MenuScreenView(scr).rows()).a);
        u32 row12_2 = rows2 + 12 * 0x88;
        nm::select_state() = 0x81;
        nm::view::MenuRowView(row12_2).flags() = static_cast<s16>(nm::view::MenuRowView(row12_2).flags() | 1);
        nm::view::MenuScreenView(scr).cursor() = 0;
    } else if (st == 0x81) {
        nm::select_state() = 0x82;
    }
    native::caa_fill_select_page_rows(screen);
    s16 cur = nm::view::MenuScreenView(scr).cursor();
    if ((nm::view::MenuRowView(rows + static_cast<u32>(cur * 0x88)).flags() & 0xF) != 0) {
        nm::view::MenuScreenView(scr).cursor() = static_cast<s16>(native::brc_nearest_selectable_row(static_cast<s32>(cur), static_cast<s32>(scr)));
    }
}

// func_80138360 (story_match_rating)
// Converts the match result bits into the story/card rating code: who won (1-3, 0xF for none) and,
// for three-way matches, how (bits 4/8/0xC). Returns 0 when there is no result.
s32 ssd_story_match_rating() {
    s32 bits = nm::match_result_bits();
    if (bits == 0) {
        return 0;
    }
    s32 mt = nm::match_type();
    if ((mt & 4) != 0) {
        s32 rating;
        if ((bits & 1) != 0) {
            rating = 1;
        } else if ((bits & 2) != 0) {
            rating = 2;
        } else {
            rating = ((bits & 4) == 0) ? 0xF : 3;
        }
        s32 bits2 = nm::match_result_bits();
        if ((bits2 & 0x10) != 0) return rating | 4;
        if ((bits2 & 0x20) != 0) return rating | 8;
        if ((bits2 & 0x40) != 0) return rating | 0xC;
        return rating;
    }
    if ((mt & 0xA) != 0) {
        if ((bits & 0x200) != 0) return 1;
        return ((bits & 0x100) == 0) ? 3 : 2;
    }
    if ((bits & 1) != 0) return 1;
    return ((bits & 2) == 0) ? 3 : 2;
}

// func_80142F24 (free_menu_fonts)
// Frees the menu fonts: both palettes, the 7 small and 22 big glyph blocks, and the 12 menu picture handles.
void ssd_free_menu_fonts(void) {
    s32 sp = nm::small_font_palette();
    if (sp != 0) {
        native::mem_heap_free(sp);
        nm::small_font_palette() = 0;
    }
    for (s32 i = 0; i < 7; ++i) {
        u32 slot = nm::addr::small_font_glyph_blocks + static_cast<u32>(i * 4);
        s32 blk = *P<s32>(slot);
        if (blk != 0) {
            native::mem_heap_free(blk);
            *P<s32>(slot) = 0;
        }
    }
    s32 bp = nm::big_font_palette();
    if (bp != 0) {
        native::mem_heap_free(bp);
        nm::big_font_palette() = 0;
    }
    for (s32 j = 0; j < 0x16; ++j) {
        u32 slot = nm::addr::big_font_glyph_blocks + static_cast<u32>(j * 4);
        s32 blk = *P<s32>(slot);
        if (blk != 0) {
            native::mem_heap_free(blk);
            *P<s32>(slot) = 0;
        }
    }
    for (s32 k = 0; k < 12; ++k) {
        native::eng_free_two_blocks(static_cast<s32>(nm::addr::menu_picture_handle_0 + static_cast<u32>(k * 8)));
    }
}

namespace {

// Shared MSB-first ability profile decoder parameterized by the bit-reader source.
template <typename ReadBitsFn>
void read_ability_fields_impl(nm::AbilityProfile& out, ReadBitsFn&& read_bits) {
    static constexpr u8 kByteWidths[] = {
        3, 4, 3, 4, 4, 3, 3, 3, 5, 6, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 5, 3, 3, 4, 3, 3
    };
    for (u32 i = 0; i < 0x1B; ++i) {
        out.bytes[i] = static_cast<s8>(read_bits(kByteWidths[i]));
    }
    out.move_word_0 = static_cast<s16>(read_bits(9));
    out.param_1e = static_cast<s8>(read_bits(4));
    out.param_1f = static_cast<s8>(read_bits(4));
    out.move_word_1 = static_cast<s16>(read_bits(9));
    out.param_22 = static_cast<s8>(read_bits(4));
    out.param_23 = static_cast<s8>(read_bits(3));
    out.param_24 = static_cast<s8>(read_bits(3));
    out.param_25 = static_cast<s8>(read_bits(4));
    out.param_26 = static_cast<s8>(read_bits(4));
    out.param_27 = static_cast<s8>(read_bits(3));
    out.ai_word[0] = static_cast<s16>(read_bits(0xC));
    out.ai_word[1] = static_cast<s16>(read_bits(0xC));
    out.ai_word[2] = static_cast<s16>(read_bits(0xC));
    out.ai_word[3] = static_cast<s16>(read_bits(0xC));
    out.ai_byte[0] = static_cast<s8>(read_bits(3));
    out.ai_byte[1] = static_cast<s8>(read_bits(3));
    out.ai_byte[2] = static_cast<s8>(read_bits(3));
    out.ai_byte[3] = static_cast<s8>(read_bits(3));
    out.flags = static_cast<u32>(read_bits(0x20));
    out.extra_flags = static_cast<u32>(read_bits(1));
    out.weapon_word = static_cast<s16>(read_bits(1));
    out.extra_byte = static_cast<s8>(read_bits(4));
}

// Writes a decoded nm::AbilityProfile into emulated console RAM at `out`.
void write_ability_profile(P<void> out, const nm::AbilityProfile& ab) {
    const auto v = nm::view::AbilityProfileView(out.a);
    for (u32 i = 0; i < 0x1B; ++i) {
        v.byte_at(i) = ab.bytes[i];
    }
    v.move_word_0() = static_cast<u16>(ab.move_word_0);
    v.param_1e() = static_cast<u8>(ab.param_1e);
    v.param_1f() = static_cast<u8>(ab.param_1f);
    v.move_word_1() = static_cast<u16>(ab.move_word_1);
    v.param_22() = static_cast<u8>(ab.param_22);
    v.param_23() = static_cast<u8>(ab.param_23);
    v.param_24() = static_cast<u8>(ab.param_24);
    v.param_25() = static_cast<u8>(ab.param_25);
    v.param_26() = static_cast<u8>(ab.param_26);
    v.param_27() = static_cast<u8>(ab.param_27);
    v.ai_word_0() = static_cast<u16>(ab.ai_word[0]);
    v.ai_word_1() = static_cast<u16>(ab.ai_word[1]);
    v.ai_word_2() = static_cast<u16>(ab.ai_word[2]);
    v.ai_word_3() = static_cast<u16>(ab.ai_word[3]);
    v.ai_byte_0() = static_cast<u8>(ab.ai_byte[0]);
    v.ai_byte_1() = static_cast<u8>(ab.ai_byte[1]);
    v.ai_byte_2() = static_cast<u8>(ab.ai_byte[2]);
    v.ai_byte_3() = static_cast<u8>(ab.ai_byte[3]);
    v.flags() = static_cast<s32>(ab.flags);
    v.extra_flags() = static_cast<s32>(ab.extra_flags);
    v.weapon_word() = static_cast<u16>(ab.weapon_word);
    v.extra_byte() = static_cast<u8>(ab.extra_byte);
}

}  // namespace

// Native-struct overload of ssd_read_ability_fields (no RDRAM scratch profile needed).
void ssd_read_ability_fields_native(nm::AbilityProfile& out, s32 packed) {
    native::maf_read_bits_msb_first(0, 0, 0);
    read_ability_fields_impl(out, [&](s32 n) -> s32 {
        return static_cast<s32>(static_cast<u32>(native::maf_read_bits_msb_first(packed, n, 1)));
    });
}

// Host-source native-struct overload of ssd_read_ability_fields.
void ssd_read_ability_fields_native_host(nm::AbilityProfile& out, const u8* packed) {
    native::mem_read_bits_msb_first_host(nullptr, 0, 0);
    read_ability_fields_impl(out, [&](s32 n) -> s32 {
        return static_cast<s32>(static_cast<u32>(native::mem_read_bits_msb_first_host(packed, n, 1)));
    });
}

// func_800063BC (read_ability_fields)
// Unpacks a Superstar's ability profile from an MSB-first bit stream: 27 small fields with fixed
// widths, then move words, parameters, CPU logic words and flag words.
void ssd_read_ability_fields(P<void> out, s32 packed) {
    nm::AbilityProfile ab{};
    ssd_read_ability_fields_native(ab, packed);
    write_ability_profile(out, ab);
}

// Host-source overload of ssd_read_ability_fields.
void ssd_read_ability_fields_host(P<void> out, const u8* packed) {
    nm::AbilityProfile ab{};
    ssd_read_ability_fields_native_host(ab, packed);
    write_ability_profile(out, ab);
}

// func_80009C94 (outline_text_texture_once)
// Adds a one-pixel outline in `colour` to a 4-bit text texture: every empty pixel with a set
// neighbour is coloured, working into `scratch` and copying the result back.
void ssd_outline_text_texture_once(P<void> picture, s32 scratch, u32 colour) {
    u32 pic = picture.a;
    u8 lo_col = static_cast<u8>(colour);
    u8 hi_col = static_cast<u8>(colour * 0x10);
    s32 pitch_half = (static_cast<s32>(nm::view::TextTextureView(pic).pitch()) + (static_cast<u32>(static_cast<u16>(nm::view::TextTextureView(pic).pitch()) << 16) >> 31)) >> 1;
    s32 idx = 0;
    for (s32 i = 0; i < nm::view::TextTextureView(pic).height(); ++i) {
        for (s32 j = 0; j < pitch_half; ++j, ++idx) {
            u8 val = *P<u8>(static_cast<u32>(static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a) + idx));
            if (((val & 0xF0) == 0) || ((val & 0xF) == 0)) {
                s32 nbr = native::sls_outline_neighbours(static_cast<s32>(pic), j, i, val, pitch_half);
                if ((nbr & 0xF0) != 0) val |= hi_col;
                if ((nbr & 0xF) != 0) val |= lo_col;
            }
            *P<u8>(static_cast<u32>(scratch + idx)) = val;
        }
    }
    native::mem_copy_memory(scratch, static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a), nm::view::TextTextureView(pic).byte_size());
}

// func_80026E8C (script_loop_end)
// Sound script loop end: decrements the innermost loop counter and, unless the loop is finished,
// jumps back to the loop start and restores the saved track positions. Also resets the channel's
// cached volume/pan/pitch so they are re-sent.
s32 ssd_script_loop_end(P<void> channel, s32 script) {
    u32 ch = channel.a;
    auto chv = nm::view::SoundChannelView(ch);
    s32 ret_script = script;
    s32 idx = static_cast<s32>(chv.loop_depth()) - 1;
    u8 cnt = chv.loop_count_at(static_cast<u32>(idx));
    if (cnt != 0xFFU) {
        u8 next_cnt = static_cast<u8>(cnt - 1);
        chv.loop_count_at(static_cast<u32>(idx)) = next_cnt;
        if (next_cnt == 0) {
            chv.loop_depth() = static_cast<u8>(idx);
            idx = -1;
        }
    }
    if (idx >= 0) {
        u32 uidx = static_cast<u32>(idx);
        ret_script = chv.loop_return_at(uidx);
        chv.level_track() = chv.loop_level_track_at(uidx);
        chv.bend_track() = chv.loop_bend_track_at(uidx);
        chv.level() = chv.loop_level_at(uidx);
        f32 bv = chv.loop_bend_value_at(uidx);
        chv.bend_value() = bv;
        chv.level_track_counter() = chv.loop_level_track_counter_at(uidx);
        chv.bend_track_counter() = chv.loop_bend_track_counter_at(uidx);
        chv.bend() = bv * chv.bend_range();
    }
    chv.last_volume() = static_cast<s16>(0xFFFF);
    chv.last_reverb() = static_cast<s8>(0xFF);
    chv.last_pan() = static_cast<s8>(0xFF);
    chv.pan() = 0x40;
    chv.last_pitch() = 99.9f;
    chv.bend_range() = 0.03125f;
    return ret_script;
}

// func_8002D550 (n_al_fx_param_hdl)
// n_audio effect parameter handler: sets one field (input, output, coefficients, gain, chorus
// rate/depth or low-pass) of a delay section; parameter numbers run eight per section starting at 2.
s32 ssd_n_al_fx_param_hdl(P<void> fx, s32 param, P<s32> value) {
    s32 p = param - 2;
    s32 sec = ((p < 0) ? (param + 5) : p) >> 3;
    u32 sub = static_cast<u32>(p - (sec * 8));
    s32 val = *value;
    u32 d = static_cast<u32>(nm::view::ALFxView(fx.a).sections() + sec * 0x28);
    switch (sub) {
    case 0: nm::view::ALDelayView(d).input() = val & ~7; break;
    case 1: nm::view::ALDelayView(d).output() = val & ~7; break;
    case 3: nm::view::ALDelayView(d).fbcoef() = static_cast<s16>(val); break;
    case 2: nm::view::ALDelayView(d).ffcoef() = static_cast<s16>(val); break;
    case 4: nm::view::ALDelayView(d).gain() = static_cast<s16>(val); break;
    case 5: {
        s32 out_rate = nm::view::NSynthView(nm::n_synth()).output_rate();
        nm::view::ALDelayView(d).rsinc() = static_cast<f32>((2.0 * static_cast<f64>(static_cast<f32>(val) / 1000.0f)) / static_cast<f64>(out_rate));
        break;
    }
    case 6: {
        s32 span = nm::view::ALDelayView(d).output() - nm::view::ALDelayView(d).input();
        f64 fspan = static_cast<f64>(span);
        if (span < 0) fspan += nm::f64_2_pow_32_4();
        nm::view::ALDelayView(d).rsgain() = static_cast<f32>((static_cast<f64>(static_cast<f32>(val)) / nm::f64_173123p404906676_3()) * fspan);
        break;
    }
    case 7: {
        u32 lp = static_cast<u32>(P<void>(nm::view::ALDelayView(d).lp()).a);
        if (lp != 0) {
            *P<s16>(lp) = static_cast<s16>(val);
            native::tfs_init_lpfilter(static_cast<s32>(lp));
        }
        break;
    }
    default:
        break;
    }
    return 0;
}

// func_800DEAAC (init_front_end_layers)
// Initializes the front-end root bone and its three layer bones (with draw objects and depth
// biases) and resets the light colour, effect group and related front-end state.
void ssd_init_front_end_layers(void) {
    native::eng_init_bone(static_cast<s32>(nm::addr::front_end_root_bone), 6, 0, 0, 0);
    u32 bone = nm::addr::front_end_layer_bones;
    for (s32 i = 0; i < 3; ++i, bone += 0xDC) {
        native::eng_init_bone(static_cast<s32>(bone), static_cast<s32>((i < 2) ? 0 : 6), 0, 0, 0);
        nm::view::BoneView(bone).vertices() = static_cast<s32>(nm::addr::front_end_layer_vertices);
        nm::view::BoneView(bone).display_list() = static_cast<s32>(nm::addr::front_end_sprite_display_list);
        native::eng_give_bone_draw_object(static_cast<s32>(bone), 1);
        native::qcs_add_to_draw_list_once(static_cast<s32>(bone));
        nm::view::DrawObjectView(nm::view::BoneView(bone).draw_object()).depth_bias() = (i == 1) ? -32767.0f : 32767.0f;
        nm::view::BoneView(bone).parent() = P<void>(static_cast<s32>(nm::addr::front_end_root_bone));        if (i < 2) {
            nm::view::BoneView(bone).next() = P<void>(static_cast<s32>(bone + 0xDC));        }
    }
    nm::effect_group() = -1;
    nm::front_end_level() = 0xFF;
    nm::ref<s16>(nm::addr::light_colour_excess) = 0x80;
    nm::light_colour_blue() = 0x80;
    nm::light_colour_green() = 0x80;
    nm::light_colour_red() = 0x80;
    *P<s32>(nm::addr::frontend_screen_bone_state) = 0;
    *P<s32>(nm::addr::entrance_stream_extra_flag) = 0;
    nm::front_end_effects_ready() = 0;
}

// func_80122BF8 (draw_wavy_button_label)
// Draws one button label with the wave wobble for `index`: picks the combiner for a text or blank
// label, draws the label quad and returns the label's text id.
static void ssd_draw_label_quad_dl(u32& dl, s32 points, P<void> picture, s32 wx0, s32 wx1, s32 wy0, s32 wy1, s32 corner_mode, s32 lit) {
    s32 growth = (lit == 1) ? 2 : 0;
    s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::GfxView(dl).w0() = 0x01004008;
    nm::view::GfxView(dl).w1() = native::os_virtual_to_physical(vtx_cur);

    s32 first_idx = ((s32)(s8)corner_mode != 1) ? 2 : 0;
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
    dl += 8u;
}

u32 ssd_draw_wavy_button_label(P<P<s32>> arg0, s32 row_style_point, s32 arg2, s32 index) {
    u32 dl = *P<u32>(arg0.a);
    s32 p3 = index - 3;
    s32 p4 = p3 - 1;
    s32 wx0 = -*P<s32>(nm::addr::wobble_table + static_cast<u32>((index & 0xF) * 4));
    s32 wx1 = *P<s32>(nm::addr::wobble_table + static_cast<u32>((p3 & 0xF) * 4));
    s32 wy0 = -*P<s32>(nm::addr::wobble_table + static_cast<u32>((p4 & 0xF) * 4));
    s32 wy1 = *P<s32>(nm::addr::wobble_table + static_cast<u32>(((p4 - 3) & 0xF) * 4));
    u32 off = static_cast<u32>((arg2 & 0xFF) * 4);
    u16 text_id = *P<u16>(nm::addr::button_label_texts + off);
    s32 pic;
    if (text_id != 0) {
        u32 g = dl;
        nm::view::GfxView(g)[0].w0() = static_cast<s32>(0xFC5196A3);
        nm::view::GfxView(g)[0].w1() = 0x112CFE7F;
        dl = g + 8u;
        pic = native::gta_load_menu_picture_block_dl(dl, static_cast<s32>(text_id));
    } else {
        u32 g = dl;
        nm::view::GfxView(g)[0].w0() = static_cast<s32>(0xFC51FEA3);
        nm::view::GfxView(g)[0].w1() = 0x44FE773B;
        dl = g + 8u;
        pic = 0;
    }
    ssd_draw_label_quad_dl(dl, row_style_point, P<void>(static_cast<u32>(pic)), wx0, wx1, wy0, wy1, 2, 0);
    u32 g = dl;
    nm::view::GfxView(g)[0].w0() = 0x07000206;
    nm::view::GfxView(g)[0].w1() = 0x604;
    dl = g + 8u;
    u16 text2 = *P<u16>(nm::addr::button_label_texts + off);
    if (text2 == 0) {
        nm::view::GfxView(g)[1].w0() = static_cast<s32>(0xE7000000);
        nm::view::GfxView(g)[1].w1() = 0;
        nm::view::GfxView(g)[2].w0() = static_cast<s32>(0xFC5196A3);
        nm::view::GfxView(g)[2].w1() = 0x112CFE7F;
        dl = g + 0x18u;
    }
    *P<u32>(arg0.a) = dl;
    return static_cast<u32>(*P<u16>(nm::addr::button_label_texts + off));
}

// func_80124148 (list_stable_boxes)
// Fills `out` with one byte per select box of the stable list page (built in select mode 0).
// It builds the unlocked item list and the roster boxes, copies each box's first byte and pads the list to 12 with 0xFF.
void ssd_list_stable_boxes(P<void> editor, P<u8> out) {
    u32 out_p = out.a;
    s32 saved_mode = nm::select_mode();
    nm::select_mode() = 5; // List real physical stables (not Edit Superstar's negative-sentinel layout)
    s32 list_dst = static_cast<s32>(editor.a + 0x4E0);
    nm::view::EditorStateView(editor).unlocked_count() = native::maf_list_unlocked_items(0, 0, list_dst);
    s32 cnt = native::roster_page_editor_build(static_cast<s32>(nm::addr::select_boxes), 0, 0);
    nm::select_box_count() = cnt;
    s32 n = 0;
    for (s32 i = 0; i < cnt && n < 0xC; ++i) {
        const s32 pid = native::editor_box_page_id(i);
        if (pid >= 0 && pid < 0x7F) {
            *P<u8>(out_p) = static_cast<u8>(pid);
            ++out_p;
            ++n;
        }
    }
    while (n < 0xC) {
        *P<u8>(out_p) = 0xFFU;
        ++out_p;
        ++n;
    }
    nm::select_mode() = saved_mode;
}

// func_801271D4 (move_slot_files_at)
// Copies the five animation files of move slot `index` into out[0..4]. Unused (zero) files become -1,
// except that slot 0 may legitimately be 0; a single zero is then rotated to the front of the list.
void ssd_move_slot_files_at(P<s16> out, s32 index) {
    u32 entry = nm::addr::move_slot_table + static_cast<u32>(index * 0x68);
    u32 keep_zero = nm::view::MoveSlotRecordView(entry).slot_0();
    nm::view::VertexView(out.a).x() = static_cast<s16>(nm::view::MoveSlotRecordView(entry).slot_1());
    nm::view::VertexView(out.a).y() = static_cast<s16>(nm::view::MoveSlotRecordView(entry).slot_2());
    nm::view::VertexView(out.a).z() = static_cast<s16>(nm::view::MoveSlotRecordView(entry).slot_3());
    nm::view::VertexView(out).flag() = static_cast<s16>(nm::view::MoveSlotRecordView(entry).slot_4());
    nm::view::VertexView(out.a).s() = 0;
    for (s32 i = 0; i < 5; ++i) {
        u32 cell = out.a + static_cast<u32>(i * 2);
        if (*P<s16>(cell) == 0) {
            if (keep_zero == 0) {
                *P<s16>(cell) = -1;
            } else {
                keep_zero = 0;
            }
        }
    }
    for (s32 i = 1; i < 5; ++i) {
        if (*P<s16>(out.a + static_cast<u32>(i * 2)) == 0) {
            for (s32 j = i; j > 0; --j) {
                *P<u16>(out.a + static_cast<u32>(j * 2)) = *P<u16>(out.a + static_cast<u32>((j - 1) * 2));
            }
            nm::view::VertexView(out.a).x() = 0;
            return;
        }
    }
}

// func_80127274 (draw_field_box_text)
// Draws a field box and its text for a menu row: the framed box (mode 0), the highlight picture
// behind the text (unless mode bit 2; wobbling unless mode bit 1) and the text picture clipped to the box span.
void ssd_draw_field_box_text(P<s32> arg0, P<void> arg1, P<void> arg2, s32 arg3, s32 arg4,
                             s32 picture, s32 arg6, s32 min_width, s32 mode) {
    u32 a1 = arg1.a;
    u32 a2 = arg2.a;
    if (mode == 0) {
        native::hfs_draw_framed_box(P<P<void>>(arg0.a), 0x810F, static_cast<s32>(nm::view::MenuRowView(a1).label()), static_cast<s32>(nm::view::MenuRowView(a1).wobble_phase()), arg3, arg4);
    }
    u32 dl = static_cast<u32>(*arg0);
    if ((mode & 2) == 0) {
        s32 sy0 = nm::view::ALEnvMixerView(a2).wet_amount() + arg4;
        s32 sy1 = static_cast<s16>(nm::view::ALEnvMixerView(a2).rratl()) + arg4;
        s32 sx1 = arg6 + arg3;
        s32 sx0 = nm::view::ALEnvMixerView(a2).dry_amount() + (arg3 - 4);
        if ((mode & 1) == 0) {
            u32 g = dl;
            dl = g + 8u;
            native::ui_write_grey_prim_colour(P<void>(g), static_cast<s32>(nm::view::MenuRowView(a1).unlit()), static_cast<s32>(nm::view::MenuRowView(a1).alpha()));
            native::core_add_table_wobble_native(static_cast<s32>(nm::view::MenuRowView(a1).wobble_phase()), sx0, sx1, sy0, sy1);
        } else {
            u32 g = dl;
            dl = g + 8u;
            native::ui_write_grey_prim_colour(P<void>(g), 0x80, static_cast<s32>(nm::view::MenuRowView(a1).alpha()));
        }
        native::eng_draw_picture_in_quad_dl(dl, 0x51, sx0, sx1, sy0, sy1);
    }
    u32 g = dl;
    dl = g + 8u;
    native::ui_write_grey_prim_colour(P<void>(g), 0, static_cast<s32>(nm::view::MenuRowView(a1).alpha()));
    s32 sy0 = nm::view::ALEnvMixerView(a2).wet_amount() + arg4;
    s32 sy1 = static_cast<s16>(nm::view::ALEnvMixerView(a2).rratl()) + arg4;
    s32 sx1 = arg6 + (arg3 - 4);
    s32 sx0 = nm::view::ALEnvMixerView(a2).dry_amount() + arg3;
    native::awa_load_shared_palette_dl(dl);
    (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>((u32)picture), sx0, sx1, sy0, sy1, 0, min_width);
    *arg0 = static_cast<s32>(dl);
}

// func_80129C90 (set_move_row_colour)
// Sets up the colour state for a move list row: text rows (mode bit 0) get a black primitive and
// the shared palette; other rows get a tinted or grey primitive at a third of the row's alpha. Returns mode.
s32 ssd_set_move_row_colour(P<P<void>> display_list, P<void> menu_row, s32 mode) {
    u32 gfx = *P<u32>(display_list.a);
    nm::view::GfxView(gfx).w0() = static_cast<s32>(0xE7000000);
    nm::view::GfxView(gfx).w1() = 0;
    s32 cur = static_cast<s32>(gfx + 8);
    u32 dl = gfx + 8u;
    u8 alpha = nm::view::MenuRowView(menu_row).alpha();
    if ((mode & 1) != 0) {
        dl = gfx + 0x10u;
        native::ui_write_grey_prim_colour(cur, 0, static_cast<s32>(alpha));
        nm::view::GfxView(dl).w0() = static_cast<s32>(0xFC5196A3);
        nm::view::GfxView(dl).w1() = 0x112CFE7F;
        dl += 8u;
        native::awa_load_shared_palette_dl(dl);
    } else {
        s32 cm = mode >> 1;
        if (cm == 1) {
            dl = gfx + 0x10u;
            u32 hi = multu_hi(alpha, 0xAAAAAAABU);
            native::ui_write_prim_colour(cur, 0x80, 0, 0x80, static_cast<s32>((hi >> 1) & 0xFF));
        } else if (cm == 2) {
            dl = gfx + 0x10u;
            u32 hi = multu_hi(alpha, 0xAAAAAAABU);
            native::ui_write_prim_colour(cur, 0, 0x80, 0x80, static_cast<s32>((hi >> 1) & 0xFF));
        } else {
            u32 g = dl;
            dl = g + 8u;
            native::ui_write_grey_prim_colour(P<void>(g), 0, static_cast<s32>((alpha / 3U) & 0xFF));
        }
        nm::view::GfxView(dl).w0() = static_cast<s32>(0xFC51FEA3);
        nm::view::GfxView(dl).w1() = 0x44FE773B;
        dl += 8u;
    }
    *display_list = P<void>(dl);
    return mode;
}

// func_8013E108 (try_c_down_run)
// Handles C-down (run): sets the run direction from the D-pad, and if a hoppable wrestler lies
// directly in the way starts the hop-over state (0x9E); otherwise starts running (state 3).
// Returns 1 if a state was started. Man count comes in register gp.
s32 ssd_try_c_down_run(P<void> step) {
    s32 count_in_gp = nm_slot_count();
    u32 st = step.a;
    u16 held = nm::view::StepContextView(st).controls_held();
    if ((held & 4) == 0) {
        return 0;
    }
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    if ((nm::view::WrestlerView(his).area_bits() & 0x400) != 0) {
        return 0;
    }
    s32 dir = native::ctrl_dpad_direction_8(static_cast<s32>(held));
    his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    if (dir == 0) {
        nm::view::WrestlerView(his).slide_turn() = nm::view::WrestlerView(his).facing();
    } else {
        nm::view::WrestlerView(his).slide_turn() = *P<s32>(nm::addr::stick_angles + static_cast<u32>(dir * 4));
    }
    u32 wrs = kAddrWrestlers;
    // Look for a lying man in the path, roughly ahead (within 0x38E of the run angle), to hop over.
    for (s32 i = 0; i < count_in_gp; ++i, wrs += 0x358) {
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        if ((i == nm::view::WrestlerView(cur).slot()) ||
            (i == nm::view::WrestlerView(cur).last_hopped()) ||
            ((nm::view::WrestlerView(cur).area_bits() & nm::view::WrestlerView(wrs).area_bits() & 0x3C5) == 0) ||
            ((nm::view::WrestlerView(wrs).flags_80() & 8) == 0)) {
            continue;
        }
        s32 probe = native::pmc_probe_contact_moved_by(static_cast<s32>(cur), static_cast<s32>(cur + 0x288), -1);
        if (probe != nm::view::WrestlerView(wrs).slot()) {
            continue;
        }
        s32 ang = native::math_angle_to(static_cast<s32>(static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a) + 0x120), static_cast<s32>(wrs + 0x120));
        s32 diff = native::math_angle_difference(ang, nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).slide_turn());
        if (native::math_iabs(diff) < 0x38E) {
            nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).last_hopped() = static_cast<s32>(nm::view::WrestlerView(wrs).slot());
            native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0x9E);
            native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0);
            return 1;
        }
    }
    native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 3);
    return 1;
}

// func_8013F60C (try_mount_ladder)
// Handles the climb button next to a ladder: if the wrestler touches a standing ladder (object kind
// 0x19) and faces one of its two sides that is free, he drops what he holds and starts climbing (state 0xAA).
s32 ssd_try_mount_ladder(P<void> step) {
    u32 st = step.a;
    if ((nm::view::StepContextView(st).controls_pressed() & 8) == 0) {
        return 0;
    }
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    if ((nm::view::WrestlerView(his).area_bits() & 5) == 0) {
        return 0;
    }
    s32 obj_idx = nm::view::WrestlerView(his).contact_44() - 0x64;
    u32 obj = kAddrMatchObjects + static_cast<u32>(obj_idx * 0xB4);
    if ((nm::view::MatchObjectView(obj).kind() != 0x19) || ((nm::view::MatchObjectView(obj).flags() & 0x4000) != 0)) {
        return 0;
    }
    nm::WallQuad quads[2]{};
    native::cfg_build_object_wall_quads_native(obj_idx, quads);
    nm::Vec3f dir = native::math_vec3_sub_native(
        native::math_read_vec3(static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a) + 0x120u),
        native::math_read_vec3(nm::addr::match_object_positions + static_cast<u32>(obj_idx * 0xB4)));
    dir.y = 0.0f;
    f32 cos0 = native::math_vec3_cos_between_native(quads[0].normal, dir);
    f32 thr0 = native::math_cosf(2.443461f);
    if ((cos0 < thr0) && (nm::view::MatchObjectView(obj).climber_side_0() == -1)) {
        native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0);
        nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).ladder() = obj_idx;
        nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).side() = 0;
        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0xAA);
        return 1;
    }
    f32 cos1 = native::math_vec3_cos_between_native(quads[1].normal, dir);
    f32 thr1 = native::math_cosf(2.443461f);
    if ((cos1 < thr1) && (nm::view::MatchObjectView(obj).climber_side_1() == -1)) {
        native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0);
        nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).ladder() = obj_idx;
        nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).side() = 1;
        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0xAA);
        return 1;
    }
    return 0;
}

// func_801420F0 (load_parts_from_looks)
// Loads the parts page's working choices and colours from the edited costume's looks: unpacks the
// looks, then reads each part's choice and colours; a set second colour on part 13 forces fixed choices.
void ssd_load_parts_from_looks(void) {
    u32 rows = static_cast<u32>(nm::part_page_rows());
    native::mem_zero_bytes(static_cast<s32>(nm::addr::part_choices), 0x15);
    native::mem_zero_bytes(static_cast<s32>(nm::addr::part_colours), 0x30);
    native::parts_unpack(static_cast<s32>(nm::edit_costume_record() + 0x31), P<void>(nm::ref<s32>(nm::addr::editor_looks)));
    for (s32 i = 0, off = 0; i < 0xD; ++i, off += 0xA) {
        *P<s8>(nm::addr::part_choices + static_cast<u32>(i)) = static_cast<s8>(native::mn_edited_part_choice(i));
        if (*P<s8>(nm::addr::parts_page_part_colour_count + static_cast<u32>(off)) != 0) {
            s32 col_idx = *P<s8>(nm::addr::parts_page_part_colour_index + static_cast<u32>(off));
            native::sls_edited_part_colours(i, P<void>(static_cast<s32>(nm::addr::part_colours) + col_idx));
        }
    }
    native::sls_edited_part_colours(0xD, static_cast<s32>(nm::addr::part_colours_part_13));
    if (nm::part_second_colour_part_13() != 0) {
        nm::part_choice_13() = 1;
        nm::part_choice_14() = 0x5B;
        nm::part_choice_15() = 2;
        nm::part_choice_16() = 0xD;
        return;
    }
    for (s32 j = 0, part = 0xD, off = 0x82; j < 7; ++j, ++part, off += 0xA) {
        *P<s8>(nm::addr::part_choices + static_cast<u32>(part)) = static_cast<s8>(native::mn_edited_part_choice(static_cast<s32>(part)));
        if (*P<s8>(nm::addr::parts_page_part_colour_count + static_cast<u32>(off)) != 0) {
            s32 col_idx = *P<s8>(nm::addr::parts_page_part_colour_index + static_cast<u32>(off));
            native::sls_edited_part_colours(static_cast<s32>(part), P<void>(static_cast<s32>(nm::addr::part_colours) + col_idx));
        }
    }
    nm::view::MenuRowView(rows)[11].choice() = 0;
}

// func_80143750 (wrestler_state_141_set_up_ladder)
// Wrestler state handler (state 141, set up the ladder): phase 0 plays animation 0x32A5 and, when
// it ends, stands the ladder up and releases it; phase 1 plays 0x32A6 and waits for it to end.
void ssd_wrestler_state_141_set_up_ladder(P<void> step) {
    u32 st = step.a;
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0x40800000, 0, 0xFFFFE);
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
        native::ama_start_animation(static_cast<s32>(his), 0x32A6, 0);
        native::maf_on_animation_ending(static_cast<s32>(st), 0);
        return;
    }
    native::ama_start_animation(static_cast<s32>(his), 0x32A5, 3);
    u32 his3 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 left = nm::view::WrestlerView(his3).anim_frames_left();
    if (left <= 0) {
        s32 ladder = nm::view::WrestlerView(his3).ladder();
        u32 obj = kAddrMatchObjects + static_cast<u32>(ladder * 0xB4);
        s32 nf = nm::view::MatchObjectView(obj).flags() | 0x100;
        nm::view::MatchObjectView(obj).flags() = static_cast<s16>(nf);
        native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 2);
        u32 his4 = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        native::gwm_knock_match_object(nm::view::WrestlerView(his4).ladder(), 0u, P<void>(0u), 0);
        native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 1);
    }
}

// func_80000A90 (create_scheduler)
// Creates the frame scheduler: resets its state, computes the frame budget from the TV type and
// retrace count, creates the message queues, starts the VI manager and video mode, routes the
// retrace/SP/DP/pre-NMI events and starts the scheduler, audio and graphics threads.
void ssd_create_scheduler(P<void> sc, s32 stack, s32 vi_mode, u8 retraces) {
    u32 s = sc.a;
    s32 tv = nm::tv_type();
    nm::view::OSSchedView(s).retrace_msg() = 1;
    nm::ref<u32>(nm::addr::frame_scheduler_ptr) = s;
    nm::view::OSSchedView(s).current_audio_task() = 0;
    nm::view::OSSchedView(s).current_gfx_task() = 0;
    nm::view::OSSchedView(s).msg_count() = 4;
    nm::sched_running_graphics_task() = 0;
    nm::scheduler_running_audio_task() = 0;
    nm::ref<s32>(nm::addr::scheduler_running_gfx_task) = 0;
    nm::scheduler_reset_state() = 0;
    u16 rate = (tv == 0) ? 0x19U : 0x1EU;
    nm::frame_budget() = rate;
    s32 ret_b = retraces & 0xFF;
    nm::frame_budget() = static_cast<u16>(LIFT_DIV(static_cast<s32>(rate), ret_b) - 3);

    // Message queues, video setup and event routing.
    u32 intr_q = s + 0x40;
    native::os_create_mesg_queue(static_cast<s32>(intr_q), static_cast<s32>(s + 0x58), 8);
    native::os_create_mesg_queue(static_cast<s32>(nm::addr::scheduler_gfx_task_queue), static_cast<s32>(nm::addr::scheduler_gfx_task_messages), 8);
    native::os_create_mesg_queue(static_cast<s32>(nm::addr::scheduler_audio_task_queue), static_cast<s32>(nm::addr::scheduler_audio_task_messages), 8);
    native::os_create_mesg_queue(static_cast<s32>(nm::addr::scheduler_rsp_event_queue), static_cast<s32>(nm::addr::scheduler_rsp_event_messages), 8);
    native::os_create_mesg_queue(static_cast<s32>(nm::addr::scheduler_dp_event_queue), static_cast<s32>(nm::addr::scheduler_dp_event_messages), 8);
    native::os_create_mesg_queue(static_cast<s32>(nm::addr::graphics_retrace_queue), static_cast<s32>(nm::addr::graphics_retrace_messages), 8);
    native::os_create_mesg_queue(static_cast<s32>(nm::addr::scheduler_gfx_wait_queue), static_cast<s32>(nm::addr::scheduler_gfx_wait_messages), 8);
    native::os_create_vi_manager();
    native::os_vi_set_mode(static_cast<s32>(nm::addr::vi_mode_table + static_cast<u32>((vi_mode & 0xFF) * 0x50)));
    native::os_vi_black(1);
    native::os_vi_set_event(static_cast<s32>(intr_q), 0x29A, ret_b);
    native::os_set_event_mesg(0xE, static_cast<s32>(intr_q), 0x29D);
    native::os_set_event_mesg(4, static_cast<s32>(nm::addr::scheduler_rsp_event_queue), 0x29B);
    native::os_set_event_mesg(9, static_cast<s32>(nm::addr::scheduler_dp_event_queue), 0x29C);
    // Scheduler, audio and graphics threads.
    u32 thread = s + 0xB0;
    native::os_create_thread(static_cast<s32>(thread), 4, static_cast<s32>(nm::addr::fn_sched_event_thread), static_cast<s32>(s), stack, 0x78);
    native::os_start_thread(static_cast<s32>(thread));
    native::os_create_thread(static_cast<s32>(nm::addr::scheduler_audio_thread_obj), 0x12, static_cast<s32>(nm::addr::fn_sched_audio_thread),
                                                  static_cast<s32>(nm::addr::scheduler_audio_task_queue), static_cast<s32>(nm::addr::scheduler_audio_thread_stack_top), 0x6E);
    native::os_start_thread(static_cast<s32>(nm::addr::scheduler_audio_thread_obj));
    native::os_create_thread(static_cast<s32>(nm::addr::scheduler_gfx_thread_obj), 0x11, static_cast<s32>(nm::addr::fn_sched_gfx_thread),
                                                  static_cast<s32>(nm::addr::scheduler_audio_task_queue), static_cast<s32>(nm::addr::scheduler_audio_task_queue), 0x64);
    native::os_start_thread(static_cast<s32>(nm::addr::scheduler_gfx_thread_obj));
}

// func_80002400 (sort_draw_items)
// Sorts the frame draw list by depth, farthest first: a full insertion sort when arg0 is non-zero,
// otherwise a single bubble pass.
void ssd_sort_draw_items(s32 arg0) {
    u32 count = static_cast<u32>(static_cast<s32>(nm::draw_list_count()));
    if (count <= 1U) {
        return;
    }
    if ((arg0 << 16) != 0) {
        for (u32 i = 1; i < count; ++i) {
            u32 entry = *P<u32>(nm::addr::frame_draw_list + i * 4);
            f32 key = nm::view::DrawObjectView(entry).depth_f();
            u32 j = i;
            while (j != 0) {
                u32 prev = *P<u32>(nm::addr::frame_draw_list + (j - 1) * 4);
                if (nm::view::DrawObjectView(prev).depth_f() < key) {
                    *P<u32>(nm::addr::frame_draw_list + j * 4) = prev;
                    --j;
                } else {
                    break;
                }
            }
            *P<u32>(nm::addr::frame_draw_list + j * 4) = entry;
        }
    } else {
        for (u32 i = 1; i < count; ++i) {
            u32 a = *P<u32>(nm::addr::frame_draw_list + (i - 1) * 4);
            u32 b = *P<u32>(nm::addr::frame_draw_list + i * 4);
            if (nm::view::DrawObjectView(a).depth_f() < nm::view::DrawObjectView(b).depth_f()) {
                *P<u32>(nm::addr::frame_draw_list + i * 4) = a;
                *P<u32>(nm::addr::frame_draw_list + (i - 1) * 4) = b;
            }
        }
    }
}

// func_8000C1A8 (convert_mesh_points)
// Converts a packed mesh file's points into display vertices: positions are offset and scaled by
// the header, and each vertex gets either its own texture coordinates and colour or, for
// untinted meshes (header bit 0x80), wide coordinates and a fixed light grey.
void ssd_convert_mesh_points(P<s16> vertices, P<void> mesh) {
    u32 m = mesh.a;
    u8 b0 = nm::view::PackedMoveBytesView(m).b0();
    u8 b1 = nm::view::PackedMoveBytesView(m).b1();
    u8 b4 = nm::view::PackedMoveBytesView(m).b4();
    u8 b5 = nm::view::PackedMoveBytesView(m).b5();
    u8 b6 = nm::view::PackedMoveBytesView(m).b6();
    u8 b7 = nm::view::PackedMoveBytesView(m).b7();
    u32 count = b1 & 0x7FU;
    s32 scale = (b0 & 0x7F) + 1;
    s32 ox = (static_cast<s32>(static_cast<s8>(b4)) << 4);
    s32 oy = (static_cast<s32>(static_cast<s8>(b5)) << 4);
    s32 oz = (static_cast<s32>(static_cast<s8>(b6)) << 4);
    u32 v = vertices.a;
    u32 rec = m + 8;
    for (u32 i = 0; i < count; ++i, v += 0x10, rec += 8) {
        nm::view::VertexView(v).x() = static_cast<s16>((static_cast<s32>(nm::view::MeshPointRecView(rec).x()) + ox) * scale);
        nm::view::VertexView(v).y() = static_cast<s16>((static_cast<s32>(nm::view::MeshPointRecView(rec).y()) + oy) * scale);
        nm::view::VertexView(v).z() = static_cast<s16>((static_cast<s32>(nm::view::MeshPointRecView(rec).z()) + oz) * scale);
        nm::view::VertexView(v).flag() = 0;
        if ((b0 & 0x80) == 0) {
            nm::view::VertexView(v).s() = static_cast<s16>(((nm::view::MeshPointRecView(rec).s() + (b7 & 0xF0)) << 5) + 8);
            nm::view::VertexView(v).t() = static_cast<s16>(((nm::view::MeshPointRecView(rec).t() + ((b7 * 0x10) & 0xF0)) << 5) + 8);
            nm::view::VertexView(v).r() = nm::view::MeshPointRecView(rec).r();
            nm::view::VertexView(v).g() = nm::view::MeshPointRecView(rec).g();
            nm::view::VertexView(v).b() = nm::view::MeshPointRecView(rec).b();
        } else {
            nm::view::VertexView(v).s() = static_cast<s16>((nm::view::U16Triple2View(rec).w4() << 5) + 8);
            nm::view::VertexView(v).t() = static_cast<s16>((nm::view::U16Triple2View(rec).w6() << 5) + 8);
            nm::view::VertexView(v).r() = 0xC8U;
            nm::view::VertexView(v).g() = 0xC8U;
            nm::view::VertexView(v).b() = 0xC8U;
        }
        nm::view::VertexView(v).a_() = static_cast<s8>(0xFF);
    }
}

// func_8003FC84 (long_long_divide)
// 64-bit signed divide returning quotient and remainder (as lldiv does): the remainder is
// rebuilt from the quotient and adjusted so a negative quotient rounds as the original routine does.
s32 ssd_long_long_divide(P<void> result, s32 arg2, s32 arg3, s32 arg4, s32 arg5) {
    const s64 num = (static_cast<s64>(arg2) << 32) | static_cast<u32>(arg3);
    const s64 den = (static_cast<s64>(arg4) << 32) | static_cast<u32>(arg5);
    if (den == 0) do_break(0);
    const u64 q = (num == INT64_MIN && den == -1) ? static_cast<u64>(INT64_MIN) : static_cast<u64>(num / den);
    s32 q_hi = static_cast<s32>(q >> 32);
    u32 q_lo = static_cast<u32>(q);
    u32 prod_lo = static_cast<u32>(arg5) * q_lo;
    u32 prod_hi = multu_hi(static_cast<u32>(arg5), q_lo) +
                  static_cast<u32>(arg5) * static_cast<u32>(q_hi) +
                  q_lo * static_cast<u32>(arg4);
    u32 r_lo = static_cast<u32>(arg3) - prod_lo;
    s32 r_hi = static_cast<s32>(static_cast<u32>(arg2) - prod_hi - static_cast<u32>(static_cast<u32>(arg3) < prod_lo));
    if ((q_hi < 0) && ((r_hi > 0) || ((r_hi == 0) && (r_lo != 0)))) {
        u32 next_q_lo = q_lo + 1;
        q_hi += (next_q_lo == 0) ? 1 : 0;
        q_lo = next_q_lo;
        r_hi = static_cast<s32>(static_cast<u32>(r_hi) - static_cast<u32>(arg4) - static_cast<u32>(r_lo < static_cast<u32>(arg5)));
        r_lo -= static_cast<u32>(arg5);
    }
    nm::view::DivMod64View(result.a).q_hi() = q_hi;
    nm::view::DivMod64View(result.a).q_lo() = q_lo;
    nm::view::DivMod64View(result.a).r_hi() = r_hi;
    nm::view::DivMod64View(result.a).r_lo() = r_lo;
    return static_cast<s32>(result.a);
}

// func_800E40B8 (pack_preset)
// Packs a card preset into 9 bytes: mode, four Superstars (as roster ordinals) with costumes,
// arena, rules, kind and an extra word that is also a roster ordinal for mode 2.
void ssd_pack_preset(s32 packed, P<void> preset) {
    s32 bit_pos = 0;
    u32 pr = preset.a;
    native::mem_zero_bytes(packed, 9);
    native::qcs_pack_bits_native(static_cast<s32>(nm::view::PresetRecordView(pr).mode()), static_cast<s32>(nm::preset_field_widths()), packed, bit_pos);
    for (s32 i = 0; i < 4; ++i) {
        s32 ord = native::roster_id_to_ord(static_cast<s32>(nm::view::PresetRecordView(pr).superstar(static_cast<u32>(i))));
        native::qcs_pack_bits_native(ord, static_cast<s32>(*P<u8>(nm::addr::preset_field_widths + 1 + static_cast<u32>(i * 2))), packed, bit_pos);
        native::qcs_pack_bits_native(static_cast<s32>(nm::view::PresetRecordView(pr).costume(static_cast<u32>(i))), static_cast<s32>(*P<u8>(nm::addr::preset_field_widths + 2 + static_cast<u32>(i * 2))), packed, bit_pos);
    }
    native::qcs_pack_bits_native(static_cast<s32>(static_cast<u8>(nm::view::PresetRecordView(pr).arena())), static_cast<s32>(nm::preset_bit_width_9()), packed, bit_pos);
    native::qcs_pack_bits_native(static_cast<s32>(static_cast<u8>(nm::view::PresetRecordView(pr).rules())), static_cast<s32>(nm::preset_bit_width_10()), packed, bit_pos);
    native::qcs_pack_bits_native(static_cast<s32>(nm::view::PresetRecordView(pr).kind()), static_cast<s32>(nm::preset_bit_width_11()), packed, bit_pos);
    s32 extra = ((nm::view::PresetRecordView(pr).mode() == 2) && (nm::view::PresetRecordView(pr).kind() != 5))
                    ? native::roster_id_to_ord(static_cast<s32>(static_cast<u16>(nm::view::PresetRecordView(pr).flags())))
                    : static_cast<s32>(static_cast<u16>(nm::view::PresetRecordView(pr).flags()));
    native::qcs_pack_bits_native(extra, static_cast<s32>(nm::preset_bit_width_12()), packed, bit_pos);
}

// func_800E9534 (wrestler_state_93_counterable_move_attacker)
// Wrestler state handler (state 93, attacker in a counterable move): handles the turnaround, keeps
// the pair out of the walls, switches to the follow-up animation at the join frame once the
// target is caught, and watches for the animation's end.
void ssd_wrestler_state_93_counterable_move_attacker(s32 step) {
    u32 st = static_cast<u32>(step);
    s32 turned = native::hfs_start_move_turnaround(step);
    if (turned != 0) {
        return;
    }
    native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 0, 0);
    u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(st).target_record()).a);
    u8 tgt_tb = nm::view::WrestlerView(tgt).tie_up_bits();
    s32 bit0 = tgt_tb & 1;
    u32 wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    if (bit0 == 0) {
        s32 bit1 = tgt_tb & 2;
        if ((nm::view::WrestlerView(wrs).anim_frame() == static_cast<s16>(nm::view::WrestlerView(wrs).join_frame())) && (bit1 != 0)) {
            u8 ntb = static_cast<u8>(nm::view::WrestlerView(wrs).tie_up_bits() | 1);
            nm::view::WrestlerView(wrs).tie_up_bits() = ntb;
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a)), 1);
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), file, 1);
            wrs = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        }
    }
    native::maf_break_backstage_object_at_impact(static_cast<s32>(wrs));
    native::maf_on_animation_ending(step, 0x2480);
}

// func_801076A0 (update_preview_superstar)
// Editor preview: when the chosen Superstar or costume changes, waits a few frames with the
// actor hidden, then hands the new id and costume to the preview actor and shows it.
void ssd_update_preview_superstar(P<void> editor) {
    u32 ed = editor.a;
    s32 sup = nm::view::EditorStateView(ed).superstar();
    s32 id, kind;
    if (sup == -1) {
        id = 0;
        kind = 2;
    } else if ((sup & 0x8000) != 0) {
        id = sup & 0x7FFF;
        kind = 1;
    } else {
        id = sup;
        kind = 0;
    }
    if ((id != nm::preview_shown_superstar()) ||
        (nm::view::EditorStateView(ed).costume() != nm::preview_shown_costume()) ||
        (nm::view::EditorStateView(ed).state_264() != 0)) {
        s32 pw = nm::view::EditorStateView(ed).state_260();
        nm::preview_wait_frames() = (pw <= 0) ? 2 : (pw + 1);
        nm::preview_shown_superstar() = id;
        nm::view::EditorStateView(ed).state_264() = 0;
        nm::preview_shown_costume() = nm::view::EditorStateView(ed).costume();
    }
    s32 wait = nm::preview_wait_frames();
    if (wait > 0) {
        s32 next_wait = wait - 1;
        nm::preview_wait_frames() = next_wait;
        if ((next_wait == 1) && (kind != 2)) {
            u32 actor = nm::view::EditorStateView(ed).actors();
            nm::view::SceneActorView(actor).mode_value_268() = static_cast<s16>(id);
            nm::view::SceneActorView(actor).mode_value_26e() = static_cast<s16>(nm::view::EditorStateView(ed).costume());
            u32 next_words = nm::view::EditorStateView(ed).next_screen_words();
            nm::view::EditorStateView(ed).actor_draw_flags() = (*P<s32>(next_words) == -0x12) ? 0x80 : 4;
            if ((kind == 0) || (kind == 1)) {
                *P<s32>(next_words) = -2;
            }
            nm::preview_wait_frames() = 0;
            return;
        }
        nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
    }
}

// func_8010B454 (finish_after_match_screen)
// Finishes the after-match screen once the fade completes and picks the next sequence: queued
// after-match screens (0x23), the credits-style sequence 0x6D, or 0x28 by default.
s32 ssd_finish_after_match_screen(void) {
    if (native::chs_step_fade_toward(0xFF, 8) != 0) {
        return 0;
    }
    s32 next_seq = 0x28;
    if (nm::save_screen_kind() == 2) {
        nm::return_screen() = 2;
    }
    s32 kind = nm::save_state();
    if (kind == 7) {
        next_seq = 0x6D;
    } else if (kind == 9) {
        u32 q = nm::addr::after_match_kind_queue;
        s32 idx = 0;
        do {
            *P<u8>(q) = *P<u8>(nm::addr::after_match_kind_queue_1 + static_cast<u32>(idx));
            ++q;
            ++idx;
        } while (*P<u8>(q) != 0xFFU);
    } else if (kind == 0) {
        s8 mc = nm::menu_context();
        if (mc == 3) {
            native::save_clear_saved_progress();
        }
        s32 ssk = nm::save_screen_kind();
        nm::match_type() = nm::match_type() & static_cast<s32>(0xFFF7FFFF);
        if (ssk == 0xB) {
            nm::return_screen() = 0xB;
        }
    }
    if (nm::ref<u8>(nm::addr::after_match_kind_queue) != 0xFFU) {
        nm::save_state() = 9;
        return 0x23;
    }
    if (nm::save_screen_kind() == 0x2A) {
        nm::return_screen() = 0;
        return 0x6D;
    }
    return next_seq;
}

// func_8011294C (name_entry_page_leave)
// Leaves the name entry page: fades or hides its widgets and restores the frame widgets.
void ssd_name_entry_page_leave(void) {
    native::gwm_menu_widget_command(1, 0, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(1, 7, 0xF, 5, 0, 3);
    native::gwm_menu_widget_command(1, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(1, 6, 0, 0x80, 0, 0);
    s32 cnt = nm::name_entry_count();
    for (s32 i = 0; i < cnt; ++i) {
        native::gwm_menu_widget_command(1, i + 0xD, 0xF, 5, 0, 0);
        cnt = nm::name_entry_count();
    }
    native::gwm_menu_widget_command(1, 1, 0xF, 5, 0, 1);
    native::gwm_menu_widget_command(1, 2, 0xF, 5, 0, 1);
    native::gwm_menu_widget_command(0, 4, 0, 0, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0, -0x64, 0);
    nm::name_entry_next_page() = -1;
}

// func_8014419C (open_move_list)
// Opens or closes the move list rows (7 and 8) with a slide: open values 1 and 3 show, 0 and 2
// hide; hiding also sets the overlay row's label to 0x8109.
void ssd_open_move_list(s32 open) {
    u32 rows = static_cast<u32>(nm::move_page_rows());
    u32 row7 = rows + 7 * 0x88;
    u32 row8 = rows + 8 * 0x88;
    if (open == 1) {
        nm::view::MenuRowView(row7).flags() = static_cast<u16>(nm::view::MenuRowView(row7).flags() & 0xFFFD);
        native::menu_start_row_slide(static_cast<s32>(row8), 3, 0x50, 0xA0);
        f32 y7 = nm::view::MenuRowView(row7).y();
        nm::view::MenuRowView(row8).x() = nm::view::MenuRowView(row7).x();
        nm::view::MenuRowView(row8).kind_data() = static_cast<u16>(nm::view::MenuRowView(row8).kind_data() & 0x7FFF);
        nm::view::MenuRowView(row8).y() = y7 - 6.0f;
        return;
    }
    if (open == 3) {
        native::menu_start_row_slide(static_cast<s32>(row7), 3, 0x50, 0xA0);
        f32 y7 = nm::view::MenuRowView(row7).y();
        nm::view::MenuRowView(row7).kind_data() = static_cast<u16>(nm::view::MenuRowView(row7).kind_data() & 0x7FFF);
        nm::view::MenuRowView(row7).y() = y7 - 6.0f;
        return;
    }
    if (open == 2) {
        native::menu_start_row_slide(static_cast<s32>(row7), 0, 0x10, 0xE0);
        f32 y7 = nm::view::MenuRowView(row7).y();
        nm::view::MenuRowView(row7).kind_data() = static_cast<u16>(nm::view::MenuRowView(row7).kind_data() | 0x8000);
        nm::view::MenuRowView(row7).y() = y7 - 6.0f;
    } else if (open == 0) {
        nm::view::MenuRowView(row7).flags() = static_cast<u16>(nm::view::MenuRowView(row7).flags() | 2);
        native::menu_start_row_slide(static_cast<s32>(row8), 0, 0x10, 0xE0);
        f32 y7 = nm::view::MenuRowView(row7).y();
        nm::view::MenuRowView(row8).x() = nm::view::MenuRowView(row7).x();
        nm::view::MenuRowView(row8).kind_data() = static_cast<u16>(nm::view::MenuRowView(row8).kind_data() | 0x8000);
        nm::view::MenuRowView(row8).y() = y7 - 6.0f;
    } else {
        return;
    }
    nm::view::MenuRowView(nm::view::MenuRowView(static_cast<u32>(nm::frame_overlay_rows()))[16].addr()).label() = static_cast<s16>(0x8109);
}

// func_80029D4C (script_set_envelope)
// Sound script command: sets the channel's envelope from seven bytes (time scale, start level,
// attack frames, peak, decay frames, sustain, release frames) and precomputes the per-frame rates.
s32 ssd_script_set_envelope(P<void> channel, P<void> script) {
    u32 ch = channel.a;
    u32 sc = script.a;
    u32 b0 = nm::view::SoundEnvelopeView(sc).attack_time();
    if (b0 == 0) b0 = 1;
    nm::view::SoundChannelView(ch).envelope_time_scale() = static_cast<u8>(b0);
    nm::view::SoundChannelView(ch).time_scale() = LIFT_DIV(0x400, static_cast<s32>(b0));

    f64 k1 = nm::f64_1_12();
    u8 env_start = nm::view::SoundEnvelopeView(sc).attack_vol();
    u8 atk_f = nm::view::SoundEnvelopeView(sc).decay_time();
    u8 env_peak = nm::view::SoundEnvelopeView(sc).decay_vol();
    u8 dec_f = nm::view::SoundEnvelopeView(sc).release_time();
    u8 env_sus = nm::view::SoundEnvelopeView(sc).release_vol();
    u8 rel_f = nm::view::SoundEnvelopeView(sc).flags();

    nm::view::SoundChannelView(ch).envelope_start() = env_start;
    nm::view::SoundChannelView(ch).attack_frames() = atk_f;
    nm::view::SoundChannelView(ch).envelope_peak() = env_peak;
    nm::view::SoundChannelView(ch).attack_rate() = static_cast<f32>((k1 / static_cast<f64>(static_cast<f32>(atk_f))) *
                                          static_cast<f64>(static_cast<f32>(static_cast<s32>(env_peak) - static_cast<s32>(env_start))));
    nm::view::SoundChannelView(ch).decay_frames() = dec_f;
    nm::view::SoundChannelView(ch).envelope_sustain() = env_sus;
    nm::view::SoundChannelView(ch).decay_rate() = static_cast<f32>((k1 / static_cast<f64>(static_cast<f32>(dec_f))) *
                                          static_cast<f64>(static_cast<f32>(static_cast<s32>(env_sus) - static_cast<s32>(env_peak))));
    nm::view::SoundChannelView(ch).release_frames() = rel_f;
    nm::view::SoundChannelView(ch).release_rate() = static_cast<f32>(k1 / static_cast<f64>(static_cast<f32>(rel_f)));
    return static_cast<s32>(static_cast<s32>(sc + 7));
}

// func_8002CF14 (n_decode_chunk)
// n_audio: emits the commands to decode one chunk of ADPCM: load the compressed bytes obtained
// through the DMA callback, optionally set the loop state, then the decode command. Returns the advanced command pointer.
s32 ssd_n_decode_chunk(s32 commands, P<void> filter, s32 samples, s32 bytes,
                        u16 out_addr, s32 in_addr, s32 flags) {
    u32 f = filter.a;
    u32 cmd = static_cast<u32>(commands);
    s32 align = 0;
    if (bytes > 0) {
        u32 dma_fn = static_cast<u32>(nm::view::NPVoiceView(f).dma());
        s32 dram = native::dispatch_al_dma_callback(dma_fn, nm::view::NPVoiceView(f).mem_in(), bytes, nm::view::NPVoiceView(f).dma_state());
        align = dram & 7;
        s32 total = bytes + align;
        nm::view::GfxView(cmd).w0() = (((total - ((total & 7) - 8)) & 0xFFF) << 12) | (in_addr & 0xFFF) | 0x04000000;
        nm::view::GfxView(cmd).w1() = dram - align;
        cmd += 8;
    }
    if ((flags & 2) != 0) {
        nm::view::GfxView(cmd).w0() = 0x0F000000;
        nm::view::GfxView(cmd).w1() = static_cast<s32>(P<void>(nm::view::NPVoiceView(f).loop_state()).a) & 0x1FFFFFFF;
        cmd += 8;
    }
    s32 w1 = (flags << 28) | (((samples * 2) & 0xFFF) << 16) | (align << 12) | (out_addr & 0xFFF);
    s32 w0 = (static_cast<s32>(P<void>(nm::view::NPVoiceView(f).state()).a) & 0xFFFFFF) | 0x01000000;
    nm::view::GfxView(cmd).w0() = w0;
    nm::view::GfxView(cmd).w1() = w1;
    nm::view::NPVoiceView(f).first() = 0;
    return static_cast<s32>(cmd + 8);
}

// func_800E37D4 (write_titles_to_save)
// Writes the seven title records to the save image: for each title its flag byte and six history
// slots, each bit-packed with the title save width table.
void ssd_write_titles_to_save(void) {
    u32 dst = nm::ref<u32>(nm::addr::save_image) + 0x7018;
    native::mem_zero_bytes(static_cast<s32>(dst), 0x10A);
    u32 title = kAddrTitles;
    for (s32 i = 0; i < 7; ++i, title += 0x34, dst += 0x26) {
        nm::view::TitleRecordView(dst).save_byte_24_s() = static_cast<s8>(nm::view::TitleRecordView(title).flag_31() & 0x7F);
        u32 slot_dst = dst;
        u32 rec = title;
        for (s32 j = 0; j < 6; ++j, slot_dst += 6, rec += 8) {
            u16 w0 = nm::view::TitleHistoryRecordView(rec).holder_u16();
            nm::view::StorySaveTextRecView(slot_dst).b4() = static_cast<s8>(w0);
            nm::view::StorySaveTextRecView(slot_dst).b5() = static_cast<s8>(w0 >> 8);
            s32 bit_pos = 0;
            native::qcs_pack_bits_native(static_cast<s32>(static_cast<u8>(nm::view::TitleHistoryRecordView(rec).wins())), static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::title_save_bit_widths).w0()), static_cast<s32>(slot_dst), bit_pos);
            native::qcs_pack_bits_native(static_cast<s32>(static_cast<u8>(nm::view::TitleHistoryRecordView(rec).losses())), static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::title_save_bit_widths).w1()), static_cast<s32>(slot_dst), bit_pos);
            native::qcs_pack_bits_native(static_cast<s32>(static_cast<u8>(nm::view::TitleHistoryRecordView(rec).draws())), static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::title_save_bit_widths).w2()), static_cast<s32>(slot_dst), bit_pos);
            native::qcs_pack_bits_native(static_cast<s32>(static_cast<u8>(nm::view::TitleHistoryRecordView(rec).defenses())), static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::title_save_bit_widths).w3()), static_cast<s32>(slot_dst), bit_pos);
            native::qcs_pack_bits_native(static_cast<s32>(static_cast<u16>(nm::view::TitleHistoryRecordView(rec).days())), static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::title_save_bit_widths).w4()), static_cast<s32>(slot_dst), bit_pos);
        }
    }
    native::gameplay_save_write();
}

// func_800EA5F0 (entrance_match_codes)
// Returns two codes for the entrance sequence: the low byte is the match's standing on the show
// (special match, exhibition, or its place on the card) and the next byte the match kind (1 single, 2 tag, 3 Rumble, 4 other).
s32 ssd_entrance_match_codes() {
    s32 standing = 0;
    if ((nm::match_type() & 0x100000) != 0) {
        standing = 4;
    } else {
        s8 mc = nm::menu_context();
        if (mc == 0) {
            standing = 1;
        } else if (mc == 2) {
            s32 matches = 0;
            for (s32 off = 0; matches < 0xF; ++matches, off += 0x22) {
                if (nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(off)).superstar(0) == 0) {
                    break;
                }
            }
            s32 cur = nm::card_current_match();
            if (cur == (matches - 1)) {
                standing = 3;
            } else if (cur == (matches - 2)) {
                standing = 2;
            } else {
                standing = cur + 5;
            }
        }
    }
    u32 low = static_cast<u32>(nm::match_type()) & 0xFFFU;
    s32 kind = (low == 1) ? 1 : (low == 2) ? 2 : (low == 0x200) ? 3 : 4;
    return standing | (kind << 8);
}

// func_800EB51C (wrestler_state_210_ring_center_pose_test)
// Wrestler state handler (state 210, pose test at ring centre): phase 0 puts him at the centre of
// the ring and starts one of four animations chosen by the held D-pad direction; phase 1 returns to state 1 when it ends.
void ssd_wrestler_state_210_ring_center_pose_test(P<void> step) {
    u32 st = step.a;
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase != 1) {
            return;
        }
        s32 left = nm::view::WrestlerView(his).anim_frames_left();
        if (left <= 0) {
            native::wh_change_state(static_cast<s32>(his), 1);
        }
        return;
    }
    nm::view::WrestlerView(his).facing() = 0;
    nm::view::WrestlerView(his).x() = 0.0f;    nm::view::WrestlerView(his).z() = 0.0f;    nm::view::WrestlerView(his).y() = 90.0f;
    u16 held = nm::view::StepContextView(st).controls_held();
    s32 file = 0x30CB;
    if ((held & 0x800) != 0) file = 0x30D0;
    if ((held & 0x100) != 0) file = 0x30D5;
    if ((held & 0x400) != 0) file = 0x30DA;
    if ((held & 0x200) != 0) file = 0x30DA;
    native::ama_start_animation(static_cast<s32>(his), file, 0);
    s32 next_phase = nm::view::WrestlerView(his).phase() + 1;
    nm::view::WrestlerView(his).phase() = next_phase;
}

// func_800FD98C (ai_plan_1_grapple)
// CPU plan 1 (grapple): presses A, then once the grab is under way either keeps going or, when
// close and a skill roll succeeds, switches to a follow-up plan based on the target's situation.
void ssd_ai_plan_1_grapple(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 step = nm::view::AiRecordView(ai).plan_step();
    if (step == 0) {
        nm::view::AiRecordView(ai).buttons_held() = static_cast<s16>(0x8000);
        s32 next_step = nm::view::AiRecordView(ai).plan_step() + 1;
        nm::view::AiRecordView(ai).plan_step() = next_step;
        return;
    }
    if (step != 1) {
        return;
    }
    s32 own_sit = nm::view::AiRecordView(ai).own_situation();
    if (own_sit != 1) {
        if (own_sit != 0xB) {
            native::ai_set_plan(0);
        }
        return;
    }
    s32 plan = 0;
    if (static_cast<f64>(nm::view::AiRecordView(ai).estimate_of_68()) < nm::f64_160_28()) {
        if (native::core_chance_in_1000(nm::view::AiRecordView(ai).skill_chance()) != 0) {
            u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 tgt_sit = nm::view::AiRecordView(ai2).target_situation();
            if (tgt_sit == 8) {
                plan = 0x2E;
            } else if (tgt_sit == 0xB) {
                plan = (native::core_chance_in_1000(0x2EE) != 0) ? 0x15 : 0x2B;
            }
        }
    }
    native::ai_set_plan(plan);
}

// func_8010719C (draw_split_picture_box)
// Draws a picture box made of one, two (kind 0x16) or three (kind 0x15) pictures side by side,
// each showing the centre strip of its picture. Advances *list.
void ssd_draw_split_picture_box(P<P<void>> list, s32 kind) {
    u32 dl = *P<u32>(list.a);
    nm::view::GfxView(dl).w0() = static_cast<s32>(0xDE000000);
    nm::view::GfxView(dl).w1() = 0xF3780;
    dl += 8u;

    s32 base_kind = kind;
    s32 count = 1;
    s32 half_u = 0x40;
    if (kind == 0x15) {
        base_kind = 0;
        count = 3;
        half_u = 0x18;
    } else if (kind == 0x16) {
        base_kind = 0;
        count = 2;
        half_u = 0x20;
    }
    for (s32 part = 0, next_x = 0x80; part < count; ++part, next_x += 0x80) {
        u16 pic_id = *P<u16>(nm::addr::superstar_extra_data_block + static_cast<u32>((base_kind + part) * 4));
        if (native::chs_load_menu_picture_texture_dl(dl, static_cast<s32>(pic_id), 1, 0, 6, 0) != 0) {
            u32 g = dl;
            dl = g + 8u;
            native::ama_set_quad_screen_and_texture(P<P<s32>>(g), 0, static_cast<s32>(LIFT_DIV(part << 7, count) + 0xB0), 0x40, static_cast<s32>(LIFT_DIV(next_x, count) + 0xB0), 0x60, 0x40 - half_u, 0, half_u + 0x3F, 0x1F);
        }
    }
    *list = P<void>(dl);
}

// func_80117344 (draw_results_backdrop)
// Draws the results backdrop strip at (x, y) with picture block 0x65, patching the four vertices'
// positions and texture coordinates in place. Advances *display_list.
void ssd_draw_results_backdrop(P<P<void>> display_list, s32 x, s32 y) {
    u32 g = *P<u32>(display_list.a);
    nm::view::GfxView(g)[0].w0() = static_cast<s32>(0xDE000000);
    nm::view::GfxView(g)[0].w1() = 0xF3780;
    nm::view::GfxView(g)[1].w0() = static_cast<s32>(0xDE000000);
    nm::view::GfxView(g)[1].w1() = 0xF3748;
    u32 dl = g + 0x10u;
    native::gta_load_menu_picture_block_dl(dl, 0x65);

    u32 g3 = dl;
    u32 bot_y = static_cast<u32>((y + 0x10) << 18) >> 16;
    u32 top_y = static_cast<u32>(y << 18) >> 16;
    u32 left_s = static_cast<u32>(x << 25) >> 16;
    u32 right_s = static_cast<u32>(((x * 0x10) + 0xF) << 21) >> 16;
    nm::view::GfxView(g3)[0].w0() = 0x02180000;
    nm::view::GfxView(g3)[0].w1() = static_cast<s32>(bot_y | 0x01E40000);
    nm::view::GfxView(g3)[1].w0() = 0x02180002;
    nm::view::GfxView(g3)[1].w1() = static_cast<s32>(top_y | 0x01E40000);
    nm::view::GfxView(g3)[2].w0() = 0x02180004;
    nm::view::GfxView(g3)[2].w1() = static_cast<s32>(bot_y | 0x02440000);
    nm::view::GfxView(g3)[3].w0() = 0x02180006;
    nm::view::GfxView(g3)[3].w1() = static_cast<s32>(top_y | 0x02440000);
    nm::view::GfxView(g3)[4].w0() = 0x02140000;
    nm::view::GfxView(g3)[4].w1() = static_cast<s32>(left_s);    nm::view::GfxView(g3)[5].w0() = 0x02140002;
    nm::view::GfxView(g3)[5].w1() = static_cast<s32>(left_s | 0x01E00000);
    nm::view::GfxView(g3)[6].w0() = 0x02140004;
    nm::view::GfxView(g3)[6].w1() = static_cast<s32>(right_s);    nm::view::GfxView(g3)[7].w0() = 0x02140006;
    nm::view::GfxView(g3)[7].w1() = static_cast<s32>(right_s | 0x01E00000);
    nm::view::GfxView(g3)[8].w0() = 0x07000206;
    nm::view::GfxView(g3)[8].w1() = 0x604;
    nm::view::GfxView(g3)[9].w0() = static_cast<s32>(0xDE000000);
    nm::view::GfxView(g3)[9].w1() = 0xF37B0;
    *display_list = P<void>(g3 + 0x50);
}

// func_8011A980 (set_up_intro_men)
// Sets up the four scene actors for the current intro entry: empty slots are hidden, plain
// Superstar records are loaded hidden, and scripted men are placed at their first step, shown and given their carried items.
void ssd_set_up_intro_men(void) {
    u32 actor = nm::ref<u32>(nm::addr::scene_actors);
    u32 im = kAddrIntroMen;
    for (s32 man = 0; man < 4; ++man, actor += 0x318, im += 0x1C) {
        s32 rec = *P<s32>(static_cast<u32>(nm::intro_entry_now() + man * 4 + 0xC));
        *P<s32>(im) = rec;
        if (rec == 0) {
            nm::view::SceneActorView(actor).draw_flags() = 0x80;
        } else if (rec > 0) {
            nm::view::SceneActorView(actor).mode_value_268() = static_cast<s16>(rec & 0xFFF);
            nm::view::SceneActorView(actor).mode_value_26e() = static_cast<s16>(((static_cast<u32>(rec) >> 12) & 3) | 0x8000);
            nm::view::SceneActorView(actor).wanted_animation() = -5;
            nm::view::SceneActorView(actor).animation() = -5;
            nm::view::SceneActorView(actor).frame() = 0;
            nm::view::SceneActorView(actor).draw_flags() = 0x80;
        } else {
            u32 mr = static_cast<u32>(rec);
            nm::view::SceneActorView(actor).mode_value_26e() = static_cast<s16>((nm::view::IntroMenRecView(mr).w10() & 0xF0) | (nm::view::IntroMenRecView(mr).w12() | 0x8000));
            u32 cur_mr = *P<u32>(im);
            nm::view::IntroManView(im).x() = static_cast<f32>(nm::view::IntroManStepView(cur_mr).x());
            nm::view::IntroManView(im).y() = static_cast<f32>(nm::view::IntroManStepView(cur_mr).y());
            nm::view::IntroManView(im).z() = static_cast<f32>(nm::view::IntroManStepView(cur_mr).z());
            nm::view::IntroManView(im).facing() = static_cast<s32>(nm::view::IntroManStepView(cur_mr).facing());
            nm::view::SceneActorView(actor).draw_flags() = 4;
            native::gta_update_intro_man_actor(man, static_cast<s32>(actor), static_cast<s32>(im), 1);
            u32 cur_mr2 = *P<u32>(im);
            u16 sup = *P<u16>(cur_mr2);
            if (nm::view::SceneActorView(actor).mode_value_268() != static_cast<s16>(sup)) {
                nm::view::SceneActorView(actor).mode_value_268() = static_cast<s16>(sup);
                nm::view::SceneActorView(actor).draw_flags() = nm::view::SceneActorView(actor).draw_flags() | 0x80;
                nm::view::SceneActorView(actor).mode_value_26e() = static_cast<s16>(nm::view::IntroMenRecView(cur_mr2).w12() & 0xF);
            } else {
                native::ssd_set_intro_actor_carried_items(man);
                nm::view::SceneActorView(actor).light_request() = 1;
            }
        }
    }
}

// Direct-DL helper for draw_coloured_quad advancing dl in place.
void ssd_draw_coloured_quad_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 arg4,
                               s32 r, s32 g, s32 b, s32 arg8, s32 arg9) {
    u32 gfx = dl;
    s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::GfxView(gfx)[0].w0() = static_cast<s32>(0xFC51FEA3);
    nm::view::GfxView(gfx)[0].w1() = 0x44FE773B;
    nm::view::GfxView(gfx)[1].w0() = static_cast<s32>(0xE200001C);
    nm::view::GfxView(gfx)[1].w1() = 0x504240;
    nm::view::GfxView(gfx)[2].w0() = static_cast<s32>(0xFA000000);
    nm::view::GfxView(gfx)[2].w1() = arg8 & 0xFF;
    nm::view::GfxView(gfx)[3].w0() = 0x01004008;
    nm::view::GfxView(gfx)[3].w1() = native::os_virtual_to_physical(vtx_cur);

    s32 vtx_base = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = vtx_base + 0x10;
    if (arg9 != 0) {
        native::qcs_fill_top_tinted_quad_vertices(P<void>((u32)vtx_base), arg1, arg2, arg3, static_cast<u16>(arg4), static_cast<u8>(r), static_cast<u8>(g), static_cast<u8>(b), static_cast<u8>(arg8));
    } else {
        native::qcs_fill_coloured_quad_vertices(P<void>((u32)vtx_base), arg1, arg2, arg3, static_cast<u16>(arg4), static_cast<u8>(r), static_cast<u8>(g), static_cast<u8>(b), static_cast<u8>(arg8));
    }
    nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
    nm::view::GfxView(gfx)[4].w0() = 0x07000206;
    nm::view::GfxView(gfx)[4].w1() = 0x604;
    nm::view::GfxView(gfx)[5].w0() = static_cast<s32>(0xE7000000);
    nm::view::GfxView(gfx)[5].w1() = 0;
    nm::view::GfxView(gfx)[6].w0() = static_cast<s32>(0xFC5196A3);
    nm::view::GfxView(gfx)[6].w1() = 0x112CFE7F;
    dl = gfx + 0x38u;
}

// func_8011CB64 (draw_coloured_quad)
// Draws a flat-coloured quad (optionally tinted only along the top edge when arg9 is set) with
// alpha arg8, then restores the textured combiner. Advances *display_list.
void ssd_draw_coloured_quad(P<P<s32>> display_list, s32 arg1, s32 arg2, s32 arg3, s32 arg4,
                            s32 r, s32 g, s32 b, s32 arg8, s32 arg9) {
    u32 dl = *P<u32>(display_list.a);
    ssd_draw_coloured_quad_dl(dl, arg1, arg2, arg3, arg4, r, g, b, arg8, arg9);
    *display_list = P<s32>(dl);
}

// func_8013AA48 (start_card_match)
// Starts match n of the card. In play mode (card mode 2) it loads the title, match type, picks
// (filling the Rumble field when needed) and venue and returns the entrance screen (0x15);
// otherwise it opens the match editing flow (screen 7).
s32 ssd_start_card_match(s32 n) {
    u16 mode = nm::card_mode();
    u32 off = static_cast<u32>(n * 0x22);
    u32 rec = nm::addr::card_entries + off;
    if (mode == 2) {
        nm::menu_context() = 2;
        nm::title_on_the_line() = static_cast<s32>(nm::view::PresetRecordView(rec).title_slot());
        u8 kind = nm::view::PresetRecordView(rec).mode();
        nm::match_type() = *P<s32>(nm::addr::card_match_kind_types + static_cast<u32>(kind * 4));
        if (kind == 2) {
            nm::mode_number() = 0x28;
            nm::entrant_count() = 0x28;
            nm::entrant_list_count() = 0x28;
            nm::team_sizes_3() = 0;
            nm::team_sizes_2() = 0;
            nm::team_sizes_1() = 0;
            nm::team_sizes() = 0;
            for (s32 i = 0; i < 4; ++i) {
                native::sh_set_pick(i, static_cast<s32>(nm::view::PresetRecordView(rec).superstar(static_cast<u32>(i))), static_cast<s32>(nm::view::PresetRecordView(rec).costume(static_cast<u32>(i))));
            }
            native::roster_rumble_fill_field();
        }
        native::gce_set_up_match_slots(1);
        native::hooks_match_finalize(1);
        u8 v = *P<u8>(nm::addr::card_venue + static_cast<u32>(nm::card() * 0x36));
        nm::venue() = v;
        nm::match_venue() = v;
        return 0x15;
    }
    u16 hist = nm::ref<u16>(nm::addr::screen_history_count);
    nm::menu_context() = 2;
    nm::card_match_history_count() = hist;
    native::eng_clear_picks();
    nm::title_on_the_line() = -1;
    return 7;
}

// func_80145620 (tally_league_points)
// Recomputes every entrant's league points from the pair results: 2 for a win, 1 for a draw.
void ssd_tally_league_points(void) {
    s32 count = nm::entrant_count();
    if (count > 0) {
        u32 standings = nm::addr::entrant_count + 0x26E;
        s32 i = 0;
        do {
            *P<u8>(standings) = 0;
            s32 n2 = nm::entrant_count();
                    if (n2 > 0) {
                s32 j = 0;
                do {
                    s32 res = native::misc_check_league_pair(j, (u32)i);
                    if (res == 1) {
                        *P<u8>(standings) = static_cast<u8>(*P<u8>(standings) + 2);
                    } else if (res == 3) {
                        *P<u8>(standings) = static_cast<u8>(*P<u8>(standings) + 1);
                    }
                    ++j;
                } while (j < nm::entrant_count());
            }
            ++i;
            ++standings;
        } while (i < nm::entrant_count());
    }
}

// func_8002DD00 (n_al_syn_alloc_voice)
// n_audio: allocates a physical voice for `voice` using the config's priority, pitch and effect
// bus. A stolen voice is first faded out and restarted via two timed parameter updates. Returns 1 on success.
s32 ssd_n_al_syn_alloc_voice_host(P<void> voice, u16 priority, u16 fx_bus, u8 unity_pitch) {
    u32 v = voice.a;
    u32 pv_out = 0;
    nm::view::NALVoiceView(v).priority() = priority;
    nm::view::NALVoiceView(v).table() = 0;
    nm::view::NALVoiceView(v).unity_pitch() = static_cast<s16>(unity_pitch);
    nm::view::NALVoiceView(v).state() = 0;
    nm::view::NALVoiceView(v).pvoice() = P<void>(0);
    nm::view::NALVoiceView(v).fx_bus() = fx_bus;
    s32 stolen = native::brc_n_allocate_pvoice_host(&pv_out, static_cast<s32>(static_cast<s16>(priority)));
    u32 pv = pv_out;
    if (pv != 0) {
        if (stolen != 0) {
            u32 old_v = static_cast<u32>(P<void>(nm::view::NPVoiceView(pv).voice()).a);
            nm::view::NPVoiceView(pv).offset() = 0x228;
            nm::view::ALVoiceView(old_v).pvoice() = 0;
            nm::view::NPVoiceView(pv).voice() = P<void>(v);
            nm::view::NALVoiceView(v).pvoice() = P<void>(pv);
            u32 upd1 = static_cast<u32>(static_cast<s32>(native::core_n_alloc_param().a));
            nm::view::ALParamView(upd1).type() = 0xB;
            nm::view::ALParamView(upd1).data() = 0;
            nm::view::ALPlayerView(upd1).sample_time() = 0x170;
            nm::view::ALParamView(upd1).delta() = nm::view::NSynthView(nm::n_synth()).current_time();
            native::brc_n_al_envmixer_param(P<void>(static_cast<s32>(P<void>(nm::view::NALVoiceView(v).pvoice()).a)), 3, static_cast<s32>(upd1));
            u32 upd2 = static_cast<u32>(static_cast<s32>(native::core_n_alloc_param().a));
            if (upd2 != 0) {
                s32 cur_t = nm::view::NSynthView(nm::n_synth()).current_time();
                nm::view::ALParamView(upd2).type() = 0xF;
                nm::view::ALParamView(upd2).next() = P<void>(0);
                nm::view::ALParamView(upd2).delta() = cur_t + *P<s32>(pv_out + 0x88);
                native::brc_n_al_envmixer_param(P<void>(static_cast<s32>(P<void>(nm::view::NALVoiceView(v).pvoice()).a)), 3, static_cast<s32>(upd2));
            }
        } else {
            nm::view::NPVoiceView(pv).offset() = 0;
            nm::view::NPVoiceView(pv).voice() = P<void>(v);
            nm::view::NALVoiceView(v).pvoice() = P<void>(pv);
        }
    }
    return (pv_out != 0) ? 1 : 0;
}

s32 ssd_n_al_syn_alloc_voice(P<void> voice, P<void> config) {
    u32 cfg = config.a;
    return ssd_n_al_syn_alloc_voice_host(
        voice,
        static_cast<u16>(nm::view::ALVoiceConfigView(cfg).priority()),
        static_cast<u16>(nm::view::ALVoiceConfigView(cfg).fx_bus()),
        static_cast<u8>(nm::view::ALVoiceConfigView(cfg).unity_pitch()));
}

// func_80037AA4 (timer_interrupt)
// OS timer interrupt: expires every due timer at the head of the timer list (sending its message
// and re-inserting it if it repeats), then reprograms the compare interrupt for the next one.
void ssd_timer_interrupt(void) {
    u32 list = *P<u32>(kAddrOsTimerList);
    if (*P<u32>(list) == list) {
        return;
    }
    for (;;) {
        u32 head = *P<u32>(kAddrOsTimerList);
        u32 t = *P<u32>(head);
        if (t == head) {
            native::rom_os_set_compare();
            nm::os_timer_counter() = 0;
            return;
        }
        u32 now = static_cast<u32>(native::os_get_count());
        u32 prev_cnt = static_cast<u32>(nm::os_timer_counter());
        nm::ref<u32>(nm::addr::os_timer_counter) = now;
        u32 elapsed = now - prev_cnt;
        u32 hi = static_cast<u32>(nm::view::OSTimerView(t).value_high());
        u32 lo = static_cast<u32>(nm::view::OSTimerView(t).value_low());
        if ((hi > 0U) || ((hi == 0U) && (elapsed < lo))) {
            u32 rem_lo = lo - elapsed;
            u32 rem_hi = hi - static_cast<u32>(lo < elapsed);
            nm::view::OSTimerView(t).value_high() = rem_hi;
            nm::view::OSTimerView(t).value_low() = rem_lo;
            native::misc_set_timer_intr(static_cast<s32>(rem_hi), static_cast<s32>(rem_lo));
            return;
        }
        u32 next = static_cast<u32>(P<void>(nm::view::OSTimerView(t).next()).a);
        u32 prev = static_cast<u32>(P<void>(nm::view::OSTimerView(t).prev()).a);
        *P<u32>(prev) = next;
        nm::view::OSScClientView(next).msg_q_u() = prev;
        s32 q = nm::view::OSTimerView(t).queue();
        nm::view::OSTimerView(t).next() = P<void>(0);        nm::view::OSTimerView(t).prev() = P<void>(0);        if (q != 0) {
            native::os_send_mesg(q, nm::view::OSTimerView(t).message(), 0);
        }
        u32 iv_hi = static_cast<u32>(nm::view::OSTimerView(t).interval_high());
        u32 iv_lo = static_cast<u32>(nm::view::OSTimerView(t).interval_low());
        if ((iv_hi != 0U) || (iv_lo != 0U)) {
            nm::view::OSTimerView(t).value_high() = iv_hi;
            nm::view::OSTimerView(t).value_low() = iv_lo;
            native::agm_insert_timer(static_cast<s32>(t));
        }
    }
}

// func_8003ACF0 (pfs_free_blocks)
// Controller Pak: counts the free pages (inode value 3) across all banks and returns the free
// space in bytes through *bytes_free. Returns a pfs error code, 0 on success.
s32 ssd_pfs_free_blocks(P<void> pfs, P<s32> bytes_free) {
    u8 inode[0x100];
    u32 p = pfs.a;
    if ((nm::view::OSPfsView(p).status() & 1) == 0) {
        return 5;
    }
    s32 status = native::sls_pfs_check_id(static_cast<s32>(p));
    if (status != 0) {
        return status;
    }
    s32 free_pages = 0;
    u8 banks = nm::view::OSPfsView(p).banks();
    for (u32 bank = 0; bank < banks; ++bank) {
        status = native::maf_pfs_rw_inode_host(pfs, inode, 0, bank);
        if (status != 0) {
            return status;
        }
        s32 page = (bank == 0) ? nm::view::OSPfsView(p).inode_start_page() : 1;
        for (; page < 0x80; ++page) {
            u16 entry = static_cast<u16>((static_cast<u16>(inode[page * 2]) << 8) | static_cast<u16>(inode[page * 2 + 1]));
            if (entry == 3u) {
                ++free_pages;
            }
        }
    }
    *bytes_free = free_pages << 8;
    return 0;
}

// func_800E3BC4 (unpack_story_records)
// Unpacks the 16 tournament/story match records from the save format (the inverse of
// pmc_pack_story_records); entrant value 0x1F means "none" and becomes -1.
void ssd_unpack_story_records(s32 packed) {
    u32 rec = nm::addr::tournament_match_records;
    s32 p = packed;
    for (s32 i = 0; i < 0x10; ++i, rec += 8, p += 5) {
        s32 bit_pos = 0;
        nm::view::TournamentMatchRecView(rec).entrant_a() = static_cast<s8>(native::gta_unpack_bits_native(static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w0()), p, bit_pos));
        nm::view::TournamentMatchRecView(rec).entrant_b() = static_cast<s8>(native::gta_unpack_bits_native(static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w1()), p, bit_pos));
        nm::view::TournamentMatchRecView(rec).state() = static_cast<s8>(native::gta_unpack_bits_native(static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w2()), p, bit_pos));
        nm::view::TournamentMatchRecView(rec).round() = static_cast<s8>(native::gta_unpack_bits_native(static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w3()), p, bit_pos));
        nm::view::TournamentMatchRecView(rec).slot() = static_cast<s8>(native::gta_unpack_bits_native(static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w4()), p, bit_pos));
        nm::view::TournamentMatchRecView(rec).points() = static_cast<s16>(native::gta_unpack_bits_native(static_cast<s32>(nm::view::BitWidthTable6View(nm::addr::story_record_bit_widths).w5()), p, bit_pos));
        if (nm::view::TournamentMatchRecView(rec).entrant_a() == 0x1F) nm::view::TournamentMatchRecView(rec).entrant_a() = -1;
        if (nm::view::TournamentMatchRecView(rec).entrant_b() == 0x1F) nm::view::TournamentMatchRecView(rec).entrant_b() = -1;
    }
}

// func_800E7238 (load_move_tables)
// Loads the move data for the move editor: reads the choice list files, allocates the working
// buffers, and builds a compact 8-byte record per move from the big move file, which is then freed.
void ssd_load_move_tables(void) {
    nm::FileInfo info = native::files_info_native(0x68u);
    s32 lists = static_cast<s32>(native::mem_heap_alloc(info.size).a);
    nm::slot_choice_lists() = lists;
    (void)native::files_read_native(0x68, lists);

    info = native::files_info_native(0x69u);
    s32 cmoves = static_cast<s32>(native::mem_heap_alloc(info.size).a);
    nm::choice_moves() = cmoves;
    (void)native::files_read_native(0x69, cmoves);

    nm::move_records_8() = static_cast<s32>(native::mem_heap_alloc(0x42C0).a);
    nm::edited_moveset() = static_cast<s32>(native::mem_heap_alloc(0x160).a);
    nm::slot_lists() = static_cast<s32>(native::mem_heap_alloc(0x2C0).a);
    nm::group_slots() = static_cast<s32>(native::mem_heap_alloc(0x100).a);
    nm::sorted_choice_list() = static_cast<s32>(native::mem_heap_alloc(0x42C0).a);
    nm::move_choice_list() = static_cast<s32>(native::mem_heap_alloc(0x42C0).a);

    info = native::files_info_native(0x1EFu);
    s32 mv_file = static_cast<s32>(native::mem_heap_alloc(info.size).a);
    (void)native::files_read_native(0x1EF, mv_file);
    u32 rec = static_cast<u32>(mv_file);
    u32 dst_base = nm::ref<u32>(nm::addr::move_records_8);
    for (s32 move = 0; move < 0x858; ++move, rec += 0x24) {
        u32 d = dst_base + static_cast<u32>(move * 8);
        nm::view::MoveTableRecordView(d).b0() = nm::view::MoveRecordView(rec).b6();
        nm::view::MoveTableRecordView(d).b1() = nm::view::MoveRecordView(rec).b9();
        nm::view::MoveTableRecordView(d).b2() = nm::view::MoveRecordView(rec).b10();
        nm::view::MoveTableRecordView(d).flags() = nm::view::MoveRecordView(rec).flags();
    }
    native::mem_heap_free(mv_file);
    nm::unpacked_slots() = static_cast<s32>(native::mem_heap_alloc(0x6D8).a);
    nm::unpacked_abilities() = static_cast<s32>(native::mem_heap_alloc(0x6E).a);
    nm::slot_move_list() = static_cast<s32>(native::mem_heap_alloc(0x160).a);
    nm::moveset_query_move_list_ptr() = static_cast<s32>(native::mem_heap_alloc(0x248).a);
    nm::slot_lists_saved_copy() = nm_arg<s32>(native::mem_heap_alloc(0x2C0));
}

// func_80100398 (ai_plan_19_pull_up_lying_target)
// CPU plan 19 (pull up a lying target): walks to within reach of the downed target, presses the
// pick-up button, and keeps holding it while his own pick-up state (0x38) is in its early phases.
void ssd_ai_plan_19_pull_up_lying_target(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 step = nm::view::AiRecordView(ai).plan_step();
    if (step == 1) {
        nm::view::AiRecordView(ai).buttons_held() = 0x10;
        s32 next_step = nm::view::AiRecordView(ai).plan_step() + 1;
        nm::view::AiRecordView(ai).plan_step() = next_step;
        return;
    }
    if (step == 0) {
        if (nm::view::AiRecordView(ai).target_situation() == 0xF) {
            if (nm::view::AiRecordView(ai).reach_distance() < nm::view::AiRecordView(ai).target_distance()) {
                s32 btns = native::ctrl_ai_dpad_toward_target();
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = static_cast<s16>(btns);
            } else {
                nm::view::AiRecordView(ai).plan_step() = 1;
            }
        } else {
            native::ai_set_plan(0);
        }
        return;
    }
    if (step == 2) {
        u32 wrs = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if (nm::view::WrestlerView(wrs).state() == 0x38) {
            if (nm::view::WrestlerView(wrs).phase() < 4) {
                nm::view::AiRecordView(ai).buttons_held() = 0x10;
            }
        } else {
            native::ai_set_plan(0);
        }
    }
}

// func_80107964 (update_scene_layer_lists)
// Builds this frame's display lists for the middle and front scene layers (each positioned at the
// menu camera target and calling the shared scene list), then draws the intro layers. Advances *list.
void ssd_update_scene_layer_lists(P<s32> list) {
    s32 gfx = *list;
    nm::scene_middle_layer_bone_list() = gfx;
    native::cam_position_at_menu_target(static_cast<s32>(nm::addr::scene_middle_layer_bone_matrix));
    u32 g = static_cast<u32>(gfx);
    nm::view::GfxView(g)[0].w0() = static_cast<s32>(0xDE000000);
    nm::view::GfxView(g)[0].w1() = 0xF37D0;
    nm::view::GfxView(g)[1].w0() = static_cast<s32>(0xE3001201);
    nm::view::GfxView(g)[1].w1() = 0x2000;
    nm::view::GfxView(g)[2].w0() = static_cast<s32>(0xDE000000);
    nm::view::GfxView(g)[2].w1() = static_cast<s32>(nm::addr::scene_shared_display_list);
    nm::view::GfxView(g)[3].w0() = static_cast<s32>(0xDF000000);
    nm::view::GfxView(g)[3].w1() = 0;
    u32 g2 = g + 0x20u;
    nm::scene_front_layer_bone_list() = static_cast<s32>(g2);
    native::cam_position_at_menu_target(static_cast<s32>(nm::addr::scene_front_layer_bone_matrix));
    nm::view::GfxView(g2)[0].w0() = static_cast<s32>(0xDE000000);
    nm::view::GfxView(g2)[0].w1() = 0xF36C8;
    nm::view::GfxView(g2)[1].w0() = static_cast<s32>(0xFA000000);
    nm::view::GfxView(g2)[1].w1() = 0xFF;
    nm::view::GfxView(g2)[2].w0() = static_cast<s32>(0xFB000000);
    nm::view::GfxView(g2)[2].w1() = -0x100;
    nm::view::GfxView(g2)[3].w0() = static_cast<s32>(0xE3001201);
    nm::view::GfxView(g2)[3].w1() = 0x2000;
    nm::view::GfxView(g2)[4].w0() = static_cast<s32>(0xDE000000);
    nm::view::GfxView(g2)[4].w1() = static_cast<s32>(nm::addr::scene_shared_display_list);
    nm::view::GfxView(g2)[5].w0() = static_cast<s32>(0xDF000000);
    nm::view::GfxView(g2)[5].w1() = 0;
    *list = static_cast<s32>(g2 + 0x30u);
    native::chs_draw_intro_layers(list);
}

// func_80117A3C (step_intro_man_motion)
// Moves an intro man for the current script step: walk (speed 4) or run (speed 12) forward along
// his facing, or interpolate position and facing between the step's start and end over its duration.
void ssd_step_intro_man_motion(P<void> record, P<void> man) {
    u32 m = man.a;
    u32 step = static_cast<u32>(P<void>(nm::view::NALVoiceView(m).next()).a) + static_cast<u32>(nm::view::NALVoiceView(m).state() * 0x14);
    u16 mode = nm::view::IntroManStepView(step).flags() & 7;
    s32 speed = 0;
    if (mode == 1) {
        speed = 4;
    } else if (mode == 2) {
        speed = 0xC;
    } else if (mode == 4) {
        s32 dur = nm::view::IntroManStepView(step).duration();
        if (dur < 0) {
            dur = static_cast<s32>(nm::view::SceneActorView(record).length()) - static_cast<s32>(nm::view::IntroManStepView(step).word_2());
        }
        if (dur > 0) {
            s32 fr = static_cast<s16>(nm::view::NALVoiceView(m).priority());
            s32 x0 = nm::view::IntroManStepView(step).x();
            s32 y0 = nm::view::IntroManStepView(step).y();
            s32 z0 = nm::view::IntroManStepView(step).z();
            s32 f0 = nm::view::IntroManStepView(step).facing();
            *P<f32>(m + nm::field::NALVoice::prev) = static_cast<f32>(x0 + LIFT_DIV((nm::view::IntroManStepView(step).end_x() - x0) * fr, dur));
            *P<f32>(m + nm::field::NALVoice::pvoice) = static_cast<f32>(y0 + LIFT_DIV((nm::view::IntroManStepView(step).end_y() - y0) * fr, dur));
            *P<f32>(m + nm::field::NALVoice::table) = static_cast<f32>(z0 + LIFT_DIV((nm::view::IntroManStepView(step).end_z() - z0) * fr, dur));
            nm::view::NALVoiceView(m).client_private() = f0 + LIFT_DIV((nm::view::IntroManStepView(step).end_facing() - f0) * fr, dur);
        }
    }
    if (speed != 0) {
        f32 mtx[4][4];
        f32 yaw = static_cast<f32>(static_cast<f64>(nm::view::NALVoiceView(m).client_private()) * nm::f64_0p087890625_4());
        native::math_gu_position_f_native(mtx, 0.0f, yaw, 0.0f, 1.0f, *P<f32>(m + nm::field::NALVoice::prev), *P<f32>(m + nm::field::NALVoice::pvoice), *P<f32>(m + nm::field::NALVoice::table));
        f32 out_x = 0.0f;
        f32 out_y = 0.0f;
        f32 out_z = 0.0f;
        native::math_mtx_transform_point_native(mtx, 0.0f, 0.0f, static_cast<f32>(speed), out_x, out_y, out_z);
        *P<f32>(m + 4u) = out_x;
        *P<f32>(m + 8u) = out_y;
        *P<f32>(m + 0xCu) = out_z;
    }
}

// func_8012DAF0 (link_collision_walls)
// Links each collision wall list into a chain and computes every wall's normal, then resets the
// arena's wall and zone pointers to their defaults; the wall flag word depends on match flag 0x100000.
void ssd_link_collision_walls(void) {
    if (nm::collision_wall_lists() != 0) {
        for (u32 off = 0; *P<s32>(nm::addr::collision_wall_lists + off) != 0; off += 4) {
            u32 entry_at = *P<u32>(nm::addr::collision_wall_lists + off);
            u32 prev = 0;
            u32 cur = *P<u32>(entry_at);
            do {
                if (prev != 0) {
                    nm::view::WallLinkRecView(prev).next_u() = cur;
                }
                const nm::Vec3f a = native::math_short_vec_to_float_native(P<void>(cur));
                const nm::Vec3f b = native::math_short_vec_to_float_native(P<void>(cur + 6u));
                const nm::Vec3f c = native::math_short_vec_to_float_native(P<void>(cur + 0xCu));
                const nm::Vec3f ab = native::math_vec3_sub_native(a, b);
                const nm::Vec3f bc = native::math_vec3_sub_native(b, c);
                const f32 nx = (ab.y * bc.z) - (ab.z * bc.y);
                const f32 ny = (ab.z * bc.x) - (ab.x * bc.z);
                const f32 nz = (ab.x * bc.y) - (ab.y * bc.x);
                const f32 len = native::math_sqrtf(nx * nx + ny * ny + nz * nz);
                native::math_write_vec3(cur + 0x18u, {nx / len, ny / len, nz / len});
                prev = cur;
                entry_at += 4;
                cur = *P<u32>(entry_at);
            } while (cur != 0);
        }
    }
    s32 mf = nm::match_flags();
    *P<s32>(nm::addr::arena_wall_zone_ptr_0) = static_cast<s32>(nm::addr::gb_ability_stat_2);
    *P<s32>(nm::addr::arena_brk_zone_default) = static_cast<s32>(nm::addr::arena_brk_zone_target);
    *P<s32>(nm::addr::arena_wall_zone_ptr_3) = static_cast<s32>(nm::addr::arena_wall_zone_target_3);
    *P<s32>(nm::addr::arena_broken_wall_slot_b) = static_cast<s32>(nm::addr::arena_broken_wall_target_b);
    *P<s32>(nm::addr::arena_wall_zone_ptr_1) = static_cast<s32>(nm::addr::arena_wall_zone_target_1);
    *P<s32>(nm::addr::arena_wall_list_slot_0) = static_cast<s32>(nm::addr::arena_wall_list_target_0);
    *P<s32>(nm::addr::arena_wall_list_slot_1) = static_cast<s32>(nm::addr::arena_wall_list_target_1);
    *P<s32>(nm::addr::arena_wall_list_slot_2) = static_cast<s32>(nm::addr::arena_wall_list_target_2);
    *P<s32>(nm::addr::arena_wall_list_slot_3) = static_cast<s32>(nm::addr::arena_wall_list_target_3);
    *P<s32>(nm::addr::arena_wall_list_slot_4) = static_cast<s32>(nm::addr::arena_wall_list_target_4);
    *P<s32>(nm::addr::arena_wall_list_slot_5) = static_cast<s32>(nm::addr::arena_wall_list_target_5);
    *P<s32>(nm::addr::arena_wall_zone_ptr_4) = static_cast<s32>(nm::addr::arena_wall_zone_target_4);
    *P<s32>(nm::addr::arena_wall_zone_ptr_2) = static_cast<s32>(nm::addr::arena_broken_wall_slot_b);
    *P<s16>(nm::addr::arena_wall_flag_word) = ((mf & 0x100000) != 0) ? 0x1121 : 0x200;
}

// func_80131ED8 (finish_entrant_swap)
// Completes a swap of two entrants on the bracket page: swaps their picks (and seeding order in
// context 0xF), updates the cursor, and exchanges the two rows' positions, layers and choices.
void ssd_finish_entrant_swap(s32 a, s32 b) {
    u32 base = static_cast<u32>(nm::bracket_widgets());
    u32 ra = base + static_cast<u32>(a * 0x88 + 0x88);
    u32 rb = base + static_cast<u32>(b * 0x88 + 0x88);
    s32 ia = nm::view::MenuRowView(ra).label() & 0xF;
    s32 ib = nm::view::MenuRowView(rb).label() & 0xF;
    native::pmc_swap_picks(ia, ib);
    if (native::ovl_menu_context() == 0xF) {
        u8 tmp = *P<u8>(nm::addr::entrant_order + static_cast<u32>(ia));
        *P<u8>(nm::addr::entrant_order + static_cast<u32>(ia)) = *P<u8>(nm::addr::entrant_order + static_cast<u32>(ib));
        *P<u8>(nm::addr::entrant_order + static_cast<u32>(ib)) = tmp;
    }
    s32 tp = nm::tournament_phase();
    nm::bracket_entrant_a() = static_cast<s16>(ia);
    if ((tp == 2) && (nm::bracket_cursor() == 0x11)) {
        if (ia < 5) {
            nm::view::MenuRowView(static_cast<u32>(nm::bracket_widgets()))[17].list_top() = static_cast<s16>(ia);
        } else {
            nm::view::MenuRowView(static_cast<u32>(nm::bracket_widgets()))[17].list_count() = static_cast<s16>(ia - 5);
        }
    } else {
        nm::bracket_cursor() = static_cast<s16>(ia + 1);
    }
    nm::view::MenuRowView(rb).word_5c() = 0x400;
    nm::view::MenuRowView(ra).word_5c() = 0x400;
    nm::view::MenuRowView(ra).x() = static_cast<f32>(nm::entrant_swap_row_x());
    nm::view::MenuRowView(ra).y() = static_cast<f32>(nm::entrant_swap_target_y());
    nm::view::MenuRowView(rb).x() = static_cast<f32>(nm::keyboard_value());
    nm::view::MenuRowView(rb).y() = static_cast<f32>(nm::measure_value());
    native::mn_set_row_layer(static_cast<s32>(ra), 0);
    native::mn_set_row_layer(static_cast<s32>(rb), 0);
    nm::view::MenuRowView(ra).flags() = static_cast<u16>(nm::view::MenuRowView(ra).flags() & 0xFFF7);
    nm::view::MenuRowView(rb).flags() = static_cast<u16>(nm::view::MenuRowView(rb).flags() & 0xFFF7);
    nm::view::MenuRowView(ra).label() = static_cast<u16>(nm::view::MenuRowView(ra).label() & 0xFFEF);
    nm::view::MenuRowView(rb).label() = static_cast<u16>(nm::view::MenuRowView(rb).label() & 0xFFEF);
    s8 c = nm::view::MenuRowView(ra).choice();
    nm::view::MenuRowView(ra).choice() = nm::view::MenuRowView(rb).choice();
    nm::view::MenuRowView(rb).choice() = c;
}

// func_80136094 (wrestler_state_168_reach_for_tag)
// Wrestler state handler (state 168, reach for a tag): phase 0 starts animation 0x329B; phase 1
// turns him to his stored angle and, when the animation ends during the match fade, moves on to
// state 0xA8; phase 2 plays 0x329D.
void ssd_wrestler_state_168_reach_for_tag(P<void> step) {
    u32 st = step.a;
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    native::wh_find_touching_wrestler(static_cast<s32>(his), 0x40800000);
    native::eng_push_out_of_walls(static_cast<s32>(his), 0x40800000, 0, 0xFFFFE);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase == 0) {
        native::ama_start_animation(static_cast<s32>(his), 0x329B, 3);
        native::ringstage_count_out(3);
        s32 next_phase = nm::view::WrestlerView(his).phase() + 1;
        nm::view::WrestlerView(his).phase() = next_phase;
    } else if (phase == 1) {
        native::pmc_turn_toward(static_cast<s32>(his), nm::view::WrestlerView(his).travel_angle(), 0x155, 0);
        if (native::maf_on_animation_ending(static_cast<s32>(st), 0) != 0) {
            s32 bit6 = nm::match_fade_flags() & 0x40;
            if (bit6 != 0) {
                native::wh_change_state(static_cast<s32>(his), 0xA8);
                nm::view::WrestlerView(his).phase() = 2;
            }
        }
    } else if (phase == 2) {
        native::ama_start_animation(static_cast<s32>(his), 0x329D, 3);
        native::maf_on_animation_ending(static_cast<s32>(st), 0);
    } else {
    }
}

// func_80137714 (enter_select_page)
// Enters a Superstar select page: restores the cursor, fills the rows, sets up the extra list rows
// (9 and 12) for the current select state, moves the cursor to a selectable row and updates the
// page label and selected costume.
void ssd_enter_select_page(s32 screen) {
    s16 sc = nm::select_cursor();
    nm::select_costume() = 0;
    u32 scr = kAddrMenuScreens + static_cast<u32>(screen * 0x138);
    if ((sc < 0) && (nm::select_state() == 0x80)) {
        nm::view::MenuScreenView(scr).cursor() = static_cast<s16>(0xCU);        nm::select_cursor() = 0;
    } else {
        nm::view::MenuScreenView(scr).cursor() = static_cast<s16>(nm::ref<u16>(nm::addr::select_cursor));    }
    native::caa_fill_select_page_rows(screen);
    s32 st = nm::select_state();
    u32 rows = static_cast<u32>(static_cast<P<void>>(nm::view::MenuScreenView(scr).rows()).a);
    u32 row9 = rows + 9 * 0x88;
    u32 row12 = rows + 12 * 0x88;
    if (st == 1) {
        nm::view::MenuRowView(row12).kind_data() = 0x4000;
        nm::view::MenuRowView(row12).list_top() = 0;
        nm::view::MenuRowView(row9).flags() = static_cast<u16>(nm::view::MenuRowView(row9).flags() & 0xFFF7);
        nm::view::MenuRowView(row12).flags() = static_cast<u16>(nm::view::MenuRowView(row12).flags() & 0xFFF0);
    } else if (st == 0x80) {
        nm::view::MenuRowView(row9).flags() = static_cast<u16>(nm::view::MenuRowView(row9).flags() | 8);
        nm::view::MenuRowView(row12).flags() = static_cast<u16>(nm::view::MenuRowView(row12).flags() & 0xFFF7);
        u32 rows2 = static_cast<u32>(static_cast<P<void>>(nm::view::MenuScreenView(scr).rows()).a);
        nm::view::MenuRowView(rows2)[12].flags() = static_cast<u16>(nm::view::MenuRowView(rows2)[12].flags() & 0xFFF0);
        nm::view::MenuRowView(row12).kind_data() = static_cast<s16>(0x8000);
        nm::view::MenuRowView(row12).list_top() = 0;
    } else {
        nm::view::MenuRowView(row9).flags() = static_cast<u16>(nm::view::MenuRowView(row9).flags() | 8);
        nm::view::MenuRowView(row12).flags() = static_cast<u16>(nm::view::MenuRowView(row12).flags() | 9);
    }
    s32 cur = static_cast<s16>(nm::view::MenuScreenView(scr).cursor());
    nm::view::MenuScreenView(scr).cursor() = static_cast<s16>(static_cast<u16>(native::brc_nearest_selectable_row(cur, static_cast<s32>(scr))));    u32 rows3 = static_cast<u32>(static_cast<P<void>>(nm::view::MenuScreenView(scr).rows()).a);
    nm::view::MenuRowView(nm::view::MenuRowView(rows3)[9].addr()).label() = static_cast<s16>(nm::ref<u16>(nm::addr::select_shown_page) + 0x3200);
    u32 cur_row = rows3 + static_cast<u32>(nm::view::MenuScreenView(scr).cursor() * 0x88);
    nm::view::MenuRowView(rows3)[9].kind_data() = nm::view::MenuRowView(cur_row).kind_data();
    u16 cur_lbl = nm::view::MenuRowView(cur_row).label();
    if ((cur_lbl & 0xFF00) == 0x3000) {
        nm::select_costume() = static_cast<s16>(cur_lbl & 3);
    }
}

// func_8013C98C (copy_superstar_data)
// Copies a Superstar's four costume records, moveset and extra data block between two Superstars;
// a negative id on either side means the scratch copy buffers.
void ssd_copy_superstar_data(s32 source, s32 destination) {
    for (s32 i = 0, off = 0; i < 4; ++i, off += 0x4E) {
        s32 src = (source < 0) ? (nm::costume_copies() + off) : native::mn_superstar_roster_record(source, i);
        s32 dst = (destination < 0) ? (nm::costume_copies() + off) : native::mn_superstar_roster_record(destination, i);
        native::mem_copy_memory(src, dst, 0x4E);
    }
    s32 src_m = (source >= 0) ? native::wh_superstar_moveset(source) : nm::moveset_copy();
    s32 dst_m = (destination >= 0) ? native::wh_superstar_moveset(destination) : nm::moveset_copy();
    native::mem_copy_memory(src_m, dst_m, 0xD8);
    s32 src_e = nm::superstar_extra_data_block();
    if (source >= 0) {
        src_e += native::roster_id_to_ord(source) * 0xA;
    }
    s32 dst_e = nm::superstar_extra_data_block();
    if (destination >= 0) {
        dst_e += native::roster_id_to_ord(destination) * 0xA;
    }
    native::mem_copy_memory(src_e, dst_e, 0xA);
}

// func_80146180 (load_menu_backdrop)
// Loads the 3D menu backdrop: the main model, a second object attached to it, and ten part meshes
// on a second bone, each placed and rotated, added to the draw list and given world matrices.
void ssd_load_menu_backdrop(void) {
    auto premul_rot_y = [](const f32 rot[4][4], u32 mtx_addr) {
        f32 cur[4][4];
        for (u32 r = 0; r < 4u; ++r) {
            for (u32 c = 0; c < 4u; ++c) {
                cur[r][c] = nm::ref<f32>(mtx_addr + (r * 4u + c) * 4u);
            }
        }
        native::math_mtx_cat_f_native(rot, cur, cur);
        for (u32 r = 0; r < 4u; ++r) {
            for (u32 c = 0; c < 4u; ++c) {
                nm::ref<f32>(mtx_addr + (r * 4u + c) * 4u) = cur[r][c];
            }
        }
    };
    f32 rot[4][4];
    nm::menu_backdrop_pool() = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::menu_backdrop_model_parts), static_cast<s32>(nm::addr::menu_backdrop_mesh_ids), static_cast<s32>(nm::addr::menu_backdrop_picture_ids), 0x4E).a);
    native::eng_init_bone(static_cast<s32>(nm::addr::menu_backdrop_object_a), 0, 0x43160000, -0x3CB80000, 0x44960000);
    native::awa_make_rotation_y_native(rot, 110.0f);
    premul_rot_y(rot, nm::addr::menu_backdrop_object_a_matrix);
    native::core_attach_part_mesh_to_bone(static_cast<s32>(nm::addr::menu_backdrop_object_a), static_cast<s32>(nm::addr::menu_backdrop_model_parts), nm::menu_backdrop_pool(), 0);
    native::qcs_add_to_draw_list_once(static_cast<s32>(nm::addr::menu_backdrop_object_a));
    *P<f32>(nm::ref<u32>(nm::addr::menu_backdrop_object_a_draw_object) + 0x24) = 1000.0f;

    native::misc_set_up_bone(static_cast<s32>(nm::addr::backdrop_object_c_bone), static_cast<s32>(nm::addr::menu_backdrop_object_c_part), 0, 0x440E8000, 0, -0x3BD10000);
    native::brc_set_up_bone_part(static_cast<s32>(nm::addr::backdrop_object_c_bone), static_cast<s32>(nm::addr::menu_backdrop_object_c_part), 0, 0x2D40, static_cast<s32>(nm::addr::menu_backdrop_object_a), 0, 0);
    native::misc_set_part_picture(static_cast<s32>(nm::addr::menu_backdrop_object_c_part), 0x2D96, 0x2D95);
    nm::tint_flag() = 0;

    u32 part = nm::addr::menu_backdrop_part_meshes;
    u32 pool_out = nm::addr::menu_backdrop_part_pools;
    u32 pics = nm::addr::menu_backdrop_part_picture_lists;
    for (u32 i = 0; i < 0xAU; ++i, part += 0x34, pool_out += 4, pics += 4) {
        native::mem_clear_part(static_cast<s32>(part));
        *P<s32>(pool_out) = nm_arg<s32>(native::gcf_load_model_parts(static_cast<s32>(part), static_cast<s32>(nm::addr::menu_backdrop_part_mesh_list), P<u16>(*P<s32>(pics)), 1));
    }
    native::eng_init_bone(static_cast<s32>(nm::addr::menu_backdrop_object_b), 0, 0x43160000, -0x3CB80000, 0x44960000);
    native::awa_make_rotation_y_native(rot, 110.0f);
    premul_rot_y(rot, nm::addr::menu_backdrop_object_b_matrix);
    native::core_attach_part_mesh_to_bone(static_cast<s32>(nm::addr::menu_backdrop_object_b), static_cast<s32>(nm::addr::menu_backdrop_part_meshes), nm::menu_backdrop_part_pools(), 0);
    native::qcs_add_to_draw_list_once(static_cast<s32>(nm::addr::menu_backdrop_object_b));
    nm::tint_flag() = 1;
    *P<s32>(nm::ref<u32>(nm::addr::menu_backdrop_object_b_draw_object) + 0x24) = 0;
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::menu_backdrop_object_a));
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::menu_backdrop_object_b));
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::backdrop_object_c_bone));
    nm::ref<s16>(nm::addr::backdrop_turn_flags) = 0;
    nm::ref<s32>(nm::addr::backdrop_frame_counter) = 0;
}

// func_80146690 (draw_bracket_row_effect)
// Draws the animated strip effect behind a bracket row: sets the row's alpha, builds one or two
// vertex strips from the effect segment tables and optionally steps the animation (toggled from controller 3).
void ssd_draw_bracket_row_effect(P<P<void>> display_list, P<s32> vertices, s32 row) {
    u32 g = *P<u32>(display_list.a);
    nm::view::GfxView(g).w0() = static_cast<s32>(0xFA000000);
    nm::view::GfxView(g).w1() = static_cast<s32>(*P<u8>(static_cast<u32>(row) + 0xF));
    *P<u32>(display_list.a) = g + 8u;
    if ((nm::controller_3_pressed() & 0x2000) != 0) {
        nm::bracket_effect_toggle() = nm::bracket_effect_toggle() ^ 1;
    }
    s32 w_a = *P<s32>(nm::addr::effect_seg_width_ref);
    native::gcf_build_effect_strip_vertices(P<s32>(display_list.a), P<P<void>>(vertices.a), P<void>(*P<s32>(nm::addr::effect_segments_a + static_cast<u32>(*P<s32>(static_cast<u32>(row) + 4) * 4))), w_a, nm::bracket_effect_offsets_a_23(), nm::bracket_effect_toggle());
    s32 row_w8 = *P<s32>(static_cast<u32>(row) + 8);
    if (row_w8 != 0) {
        s32 w_b = nm::bracket_effect_offsets_b_01();
        native::gcf_build_effect_strip_vertices(P<s32>(display_list.a), P<P<void>>(vertices.a), P<void>(*P<s32>(nm::addr::effect_segments_b + static_cast<u32>(row_w8 * 4))), w_b, nm::bracket_effect_offsets_b_23(), nm::bracket_effect_toggle());
    }
    if ((nm::bracket_effect_toggle() & 1) != 0) {
        native::gwm_step_effect_segments(static_cast<s32>(display_list.a), static_cast<s32>(vertices.a), row);
    }
    u32 gend = *P<u32>(display_list.a);
    nm::view::Span2iView(gend).start() = static_cast<s32>(0xE7000000);
    nm::view::Span2iView(gend).end() = 0;
    *P<u32>(display_list.a) = gend + 8u;
}

// func_80009B80 (slant_text_texture)
// Register-level loop fragment: shears the rows of a 4-bit text texture sideways by an amount that
// grows per row to slant the text, clearing the pixels shifted in. Loop state arrives in t1 and t3-t6.
void ssd_slant_text_texture(P<void> picture) {
    s32 row_off = 0;
    s32 y = 0;
    s32 slant_i = 0;
    s32 stride = 0;
    s32 period = 0;
    u32 pic = picture.a;
    do {
        s32 rem = period - LIFT_REM(slant_i, period);
        s32 v = rem - 1;
        if (v < 0) v = rem + 2;
        s32 shift_px = v >> 2;
        s32 shift_bytes = (shift_px + static_cast<s32>(static_cast<u32>(v) >> 31)) >> 1;
        s32 dst_x = stride - 1;
        u32 img = static_cast<u32>(static_cast<P<void>>(nm::view::TextTextureView(pic).picture()).a);
        u32 src = img + static_cast<u32>((stride - (shift_bytes + 1)) + row_off);
        while (shift_bytes < dst_x) {
            u32 val = (src == 0) ? *P<u8>(src) : (*P<u8>(src) | (static_cast<u32>(*P<u8>(src - 1)) << 8));
            if ((shift_px & 1) != 0) val >>= 4;
            *P<u8>(img + static_cast<u32>(dst_x + row_off)) = static_cast<u8>(val);
            --dst_x;
            --src;
        }
        while (dst_x >= 0) {
            *P<s8>(img + static_cast<u32>(dst_x + row_off)) = 0;
            --dst_x;
        }
        y += 1;
        slant_i += 1;
        row_off += stride;
    } while (y < ((nm::view::TextTextureView(pic).height() - nm::text_slant_rows()) + 1));
}

// func_800E609C (actor_animation_file)
// Resolves the animation file for a scene actor. Negative codes select stance animations by the
// moveset's flags (-9: the pose following the last file, -8: the current file + 1), small indices
// use the actor's own table (falling back to -1 when empty) and file numbers are range-checked.
u32 ssd_actor_animation_file(P<void> record, s32 animation) {
    u32 rec = record.a;
    s32 wanted = animation;
    for (;;) {
        if (wanted == -9) {
            s32 ep = native::movex_anim_endpose(static_cast<s32>(static_cast<s16>(nm::view::SceneActorView(rec).last_file())));
            return static_cast<u32>(*P<u16>(nm::addr::actor_after_end_pose_animations + static_cast<u32>((ep << 16) >> 15)));
        }
        if (wanted == -8) {
            return static_cast<u32>(nm::view::WrestlerView(rec).anim_file_1c8() + 1);
        }
        if (wanted < 0) {
            if (-wanted < 7) {
                s32 flags = nm::view::SceneActorView(rec).moveset_flags();
                u32 off = static_cast<u32>(wanted * -2);
                if ((flags & 0x10) != 0) return static_cast<u32>(static_cast<s32>(*P<s16>(nm::addr::actor_stance_animations_flag_10 + off)));
                if ((flags & 0x20) != 0) return static_cast<u32>(static_cast<s32>(*P<s16>(nm::addr::actor_stance_animations_flag_20 + off)));
                if ((flags & 0x40) != 0) return static_cast<u32>(static_cast<s32>(*P<s16>(nm::addr::actor_stance_animations_flag_40 + off)));
                if ((flags & 0x80) != 0) return static_cast<u32>(static_cast<s32>(*P<s16>(nm::addr::actor_stance_animations_flag_80 + off)));
                if ((flags & 0x100) != 0) return static_cast<u32>(static_cast<s32>(*P<s16>(nm::addr::actor_stance_animations_flag_100 + off)));
                if ((flags & 0x200) != 0) return static_cast<u32>(static_cast<s32>(*P<s16>(nm::addr::actor_stance_animations_flag_200 + off)));
                return static_cast<u32>(static_cast<s32>(*P<s16>(nm::addr::actor_stance_animations + off)));
            }
            return 0x2DDE;
        }
        if (wanted < 0x124) {
            u16 val = *P<u16>(rec + 4 + static_cast<u32>(wanted * 2));
            if (val == 0) {
                wanted = -1;
                continue;
            }
            return static_cast<u32>(val);
        }
        break;
    }
    u32 res = static_cast<u32>(wanted);
    return ((res - 0x2DD9U) >= 0x1E2AU) ? 0x2DDE : res;
}

// func_80103F4C (ai_plan_40_run)
// CPU plan 40 (run): holds the run button, steering round to the target's side when on a
// different side, then when close enough presses the directions and continues with plan 0x77.
void ssd_ai_plan_40_run(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 step = nm::view::AiRecordView(ai).plan_step();
    if (step == 0) {
        nm::view::AiRecordView(ai).buttons_held() = 4;
        if ((nm::view::AiRecordView(ai).place_bits() & 0x100) != 0) {
            s16 own_q = nm::view::AiRecordView(ai).own_vector_quadrant();
            s16 tgt_q = nm::view::AiRecordView(ai).target_vector_quadrant();
            if (own_q != tgt_q) {
                u16 stick = *P<u16>(nm::addr::side_stick_bits + static_cast<u32>(tgt_q * 2));
                nm::view::AiRecordView(ai).buttons_held() = static_cast<s16>(stick | 4);
            }
        }
        u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 next_step = nm::view::AiRecordView(ai2).plan_step() + 1;
        nm::view::AiRecordView(ai2).plan_step() = next_step;
        return;
    }
    if (step != 1) {
        return;
    }
    s32 own_sit = nm::view::AiRecordView(ai).own_situation();
    if (own_sit != 2) {
        native::ai_set_plan(static_cast<s32>((own_sit == 4) ? 0x77 : 0));
        return;
    }
    if (static_cast<f64>(nm::view::AiRecordView(ai).estimate_of_68()) < nm::f64_180_9()) {
        nm::view::AiRecordView(ai).buttons_pressed() = 0xF00;
        native::ai_set_plan(0x77);
    }
}

// func_80108FF4 (place_all_men_for_ring_intros)
// Places every man for the in-ring introductions: sets each actor's mark and cast entry (optionally
// resetting the entrance phases), adds set tag partners in a tag match and sets the actor light.
void ssd_place_all_men_for_ring_intros(s32 reset_phases) {
    s32 count = nm::scene_men_count();
    for (s32 man = 0; man < count; ++man) {
        u32 phase_p = nm::addr::entrance_actor_phases + static_cast<u32>(man * 4);
        if (reset_phases != 0) {
            *P<s32>(phase_p) = -3;
        }
        s32 mark_base = (*P<s32>(phase_p) >= -2) ? (man + 0xC) : man;
        *P<s32>(nm::addr::actor_marks + static_cast<u32>(man * 4)) = native::core_offset_by_entrant_count(mark_base);
        s32 bf = *P<s32>(nm::addr::entrant_belt_flags + static_cast<u32>(man * 4));
        native::mn_set_scene_cast_entry(man, man, 0xE2, bf | 0xF8);
    }
    if ((nm::match_type() & 1) != 0) {
        for (s32 c = 0; c < 2; ++c) {
            if (native::wrs_slot_teammate_is_set_partner(c) != 0) {
                s32 partner = c + 2;
                *P<s32>(nm::addr::actor_mark_2 + static_cast<u32>(c * 4)) = native::core_offset_by_entrant_count(partner);
                *P<s32>(nm::addr::entrance_actor_phase_2 + static_cast<u32>(c * 4)) = -0xA;
                native::mn_set_scene_cast_entry(partner, partner, -5, 0);
            }
        }
    }
    native::cam_set_actor_light(-1, 0, 0x3E8, 0, 0xFF, 0x80);
}

// func_80112308 (build_title_reveal_text)
// Builds the animated title reveal string: the eight letters of the title text appear one every
// 12 ticks, each scrambled by a random shift until it settles, with style codes inserted as lines complete.
s32 ssd_build_title_reveal_text(s32 tick) {
    s32 clamped = tick;
    u32 out = nm::addr::title_reveal_text;
    if (clamped >= 0x3C) {
        nm::title_reveal_text() = 0x40;
        nm::title_reveal_text_style_letter() = 0x57;
        out = nm::addr::title_reveal_text + 2;
        if (clamped >= 0x6C) {
            clamped = 0x9C;
        }
    }
    s32 line_start = 0xC;
    s32 line_tick = clamped;
    for (s32 i = 0; i < 8; ++i, line_tick -= 0xC) {
        s32 shift = (line_tick < 0x3C) ? ((native::math_next_random() % 24) + 1) : 0;
        u8 ch = *P<u8>(nm::addr::text_no_mercy + static_cast<u32>(i));
        u32 cur_out = out;
        out += 1;
        native::gta_shift_letter(static_cast<s32>(ch), static_cast<s32>(cur_out), shift);
        if (line_tick < 0x3C) {
            line_start += 0xC;
        } else {
            s32 into = clamped - line_start;
            line_start += 0xC;
            if (into < 0x3C) {
                nm::view::S8PairView(out).first() = 0x40;
                nm::view::S8PairView(out).second() = 0x44;
                out += 2;
            }
        }
    }
    *P<s8>(out) = 0;
    return static_cast<s32>(nm::addr::title_reveal_text);
}

// func_8011CDE4 (pick_effect_colour)
// Picks an effect record's colour from the global colour mode (fixed, random, cycling or blinking
// by its timer, or the record's own index) and copies the RGB from the effect colour table.
void ssd_pick_effect_colour(P<void> record) {
    u32 r = record.a;
    s32 mode = static_cast<s16>(nm::ref<u16>(nm::addr::effect_colour_mode) - 1);
    u32 colour;
    switch (mode) {
    case 0: colour = 3; break;
    case 1: {
        s32 rnd = native::math_next_random();
        s32 adj = (rnd < 0) ? (rnd + 7) : rnd;
        colour = static_cast<u32>(rnd - ((adj >> 3) * 8));
        break;
    }
    case 2: {
        s32 t = nm::view::EffectRecordView(r).timer();
        if (t < 0) t += 3;
        s32 rem = static_cast<s16>(t >> 2) % 3;
        colour = (rem == 0) ? 1U : (rem == 1) ? 6U : 2U;
        break;
    }
    case 3: colour = 1; break;
    case 4: colour = 4; break;
    case 5: colour = 2; break;
    case 6: colour = 5; break;
    case 7: colour = ((static_cast<u16>(nm::view::EffectRecordView(r).timer()) & 4) != 0) ? 6U : 0U; break;
    case 8: colour = ((static_cast<u16>(nm::view::EffectRecordView(r).timer()) & 1) == 0) ? 7U : 6U; break;
    default: colour = nm::view::EffectRecordView(r).colour_index(); break;
    }
    u32 off = colour * 3;
    nm::view::EffectRecordView(r).colour_r() = *P<u8>(nm::addr::effect_colour_table + off);
    nm::view::EffectRecordView(r).colour_g() = *P<u8>(nm::addr::effect_colour_table_g + off);
    nm::view::EffectRecordView(r).colour_b() = *P<u8>(nm::addr::effect_colour_table_b + off);
}

// func_80144098 (find_object_to_pick_up)
// Finds a loose match object that can be picked up at `point`: one whose collision box is crossed
// by a short vertical segment there, or that lies within `range` at about the same height. Returns its index or -1.
s32 ssd_find_object_to_pick_up(P<void> point, f32 range) {
    u32 pt = point.a;
    const nm::Vec3f base = native::math_read_vec3(pt);
    const nm::Vec3f p_hi{base.x, static_cast<f32>(static_cast<f64>(base.y) + nm::f64_90_11()), base.z};
    const nm::Vec3f p_lo{base.x, static_cast<f32>(static_cast<f64>(base.y) - nm::f64_10_7()), base.z};

    f32 hi_y = p_hi.y;
    f32 lo_y = p_lo.y;
    for (s32 i = 0, off = 0; i < 7; ++i, off += 0xB4) {
        u32 obj = kAddrMatchObjects + static_cast<u32>(off);
        if (nm::view::MatchObjectView(obj).held_by() != -1) continue;
        u16 fl = nm::view::MatchObjectView(obj).flags();
        if (((fl & 4) == 0) || ((fl & 0x4000) != 0)) continue;
        nm::WallQuad quads[2]{};
        native::cfg_build_object_wall_quads_native(i, quads);
        if (native::maf_segment_hits_wall_quad_wall(p_hi, p_lo, quads[0], nullptr, nullptr, 0) != 0) {
            return i;
        }
        if (native::maf_segment_hits_wall_quad_wall(p_lo, p_hi, quads[0], nullptr, nullptr, 0) != 0) {
            return i;
        }
        f32 dist = native::math_distance_xz(static_cast<s32>(pt), static_cast<s32>(nm::addr::match_object_positions + static_cast<u32>(off)));
        f32 oy = nm::view::MatchObjectView(obj).y();
        if ((dist < range) && (lo_y < oy) && (oy < hi_y)) {
            return i;
        }
    }
    return -1;
}

// func_800025B0 (queue_draw_objects_by_tag)
// Moves the draw list entries carrying `tag` and node kind `kind` to the build queue, converting each
// node's matrix to fixed point for frame buffer `buffer`; kind 1 groups are queued only when in view.
void ssd_queue_draw_objects_by_tag(s32 buffer, s32 tag, s32 kind) {
    u32 count = static_cast<u32>(static_cast<s32>(nm::draw_list_count()));
    if (count == 0) {
        return;
    }
    s32 mtx_off = ((buffer << 16) >> 10) + 0x38;
    u8 want_tag = static_cast<u8>(tag & 0xFF);
    s32 want_kind = static_cast<s8>(kind);
    for (u32 i = 0; i < static_cast<u32>(static_cast<s32>(nm::draw_list_count())); ++i) {
        u32 tag_p = nm::addr::frame_draw_object_tags + i;
        if (*P<u8>(tag_p) != want_tag) continue;
        u32 node = *P<u32>(nm::addr::frame_draw_list + i * 4);
        s32 node_val = *P<s32>(node);
        if (node_val != want_kind) continue;
        *P<u8>(tag_p) = 0xFFU;
        s16 gc = nm::draw_group_count();
        *P<u32>(nm::addr::draw_build_queue + static_cast<u32>(gc * 4)) = node;
        if (node_val == 1) {
            if ((native::rom_draw_node_in_view(node) << 16) != 0) {
                while (node != 0) {
                    native::nm_gu_mtx_f2l(static_cast<s32>(nm::view::DrawTagNodeView(node).object()) + 0x9C, static_cast<s32>(node + static_cast<u32>(mtx_off)));
                    node = nm::view::DrawTagNodeView(node).next();
                }
                nm::draw_group_count() = static_cast<s16>(nm::ref<u16>(nm::addr::draw_group_count) + 1);
            }
        } else {
            while (node != 0) {
                u32 obj = nm::view::DrawTagNodeView(node).object();
                s32 w10 = nm::view::MatchObjectView(obj).link_10();
                if (w10 != 0) {
                    nm::view::DrawTagNodeView(node).tag_word() = w10;
                }
                native::nm_gu_mtx_f2l(static_cast<s32>(obj + 0x9C), static_cast<s32>(node + static_cast<u32>(mtx_off)));
                node = nm::view::DrawTagNodeView(node).next();
            }
            nm::draw_group_count() = static_cast<s16>(nm::ref<u16>(nm::addr::draw_group_count) + 1);
        }
    }
}

// func_8000423C (map_flash_save_blocks)
// Maps the flash save: sets the page bookkeeping from the header, clears the block map, then walks the
// chain of pages backwards from the last one, recording the page of each block. Returns the read result, -1 for a blank header.
s32 ssd_map_flash_save_blocks(void) {
    native::save_set_flash_stop_page(static_cast<s32>(nm::flash_header_first_block_page()));
    native::save_set_flash_resume_page(static_cast<s32>(nm::flash_header_resume_page()));
    u16 res_p = nm::ref<u16>(nm::addr::flash_header_resume_page);
    native::save_set_flash_next_page(static_cast<s32>(static_cast<s16>(res_p + 1)));
    for (u32 i = 0; i < 0x140U; ++i) {
        *P<s16>(nm::addr::flash_block_map + i * 2) = -1;
    }
    s32 gen = nm::flash_header_generation();
    if ((gen == 0) && (static_cast<u32>(nm::view::FlashHeaderView(nm::addr::flash_header_generation).magic()) < 2U)) {
        return -1;
    }
    u16 page = nm::ref<u16>(nm::addr::flash_header_last_page);
    for (;;) {
        s32 sp = static_cast<s16>(page);
        s32 res = native::hfs_read_flash_page(sp);
        s16 kind = nm::flash_read_page_kind();
        if ((kind & 0xF000) != 0) {
            return res;
        }
        if (nm::flash_read_buffer() == sp) {
            return res;
        }
        u32 slot = nm::addr::flash_block_map + static_cast<u32>(kind * 2);
        if (*P<s16>(slot) < 0) {
            *P<s16>(slot) = static_cast<s16>(page);
        }
        page = nm::ref<u16>(nm::addr::flash_read_buffer);
        if (res != 0) {
            return res;
        }
    }
}

// func_80033730 (fx_save_buffer)
// Audio effect: emits the commands that save `count` samples from DMEM `buffer` into the effect's
// circular delay line at `position`, split in two when the write wraps. Returns the advanced command pointer.
P<void> ssd_fx_save_buffer(P<void> fx, u32 position, s32 buffer, s32 count, P<void> commands) {
    u32 f = fx.a;
    u32 base = nm::view::ALFxView(f).base();
    u32 len_b = static_cast<u32>(nm::view::ALFxView(f).length() * 2);
    u32 end = base + len_b;
    u32 pos = (position < base) ? (position + len_b) : position;
    s32 cnt_b = count * 2;
    u32 dst_end = pos + static_cast<u32>(cnt_b);
    u32 cmd = commands.a;
    if (end < dst_end) {
        s32 first_b = (static_cast<s32>(end - pos) >> 1) * 2;
        s32 rem_b = (static_cast<s32>(dst_end - end) >> 1) * 2;
        nm::view::GfxView(cmd)[0].w0() = 0x08000000;
        nm::view::GfxView(cmd)[0].w1() = (buffer << 16) | (first_b & 0xFFFF);
        nm::view::GfxView(cmd)[1].w0() = 0x06000000;
        nm::view::GfxView(cmd)[1].w1() = native::os_virtual_to_physical(static_cast<s32>(pos));
        nm::view::GfxView(cmd)[2].w0() = 0x08000000;
        nm::view::GfxView(cmd)[2].w1() = ((buffer + first_b) << 16) | (rem_b & 0xFFFF);
        nm::view::GfxView(cmd)[3].w0() = 0x06000000;
        nm::view::GfxView(cmd)[3].w1() = native::os_virtual_to_physical(static_cast<s32>(nm::view::ALFxView(f).base()));
        nm::view::GfxView(cmd)[4].w0() = 0x08000000;
        nm::view::GfxView(cmd)[4].w1() = cnt_b & 0xFFFF;
        return P<void>(cmd + 0x28);
    }
    nm::view::GfxView(cmd)[0].w0() = 0x08000000;
    nm::view::GfxView(cmd)[0].w1() = (buffer << 16) | (cnt_b & 0xFFFF);
    nm::view::GfxView(cmd)[1].w0() = 0x06000000;
    nm::view::GfxView(cmd)[1].w1() = native::os_virtual_to_physical(static_cast<s32>(pos));
    return P<void>(cmd + 0x10);
}

// func_8003D250 (epi_raw_read_io)
// Raw PI read: waits for the PI to be idle, reprograms the bus timing if the handle's device type
// differs from the current one, then reads one word at `address`. Returns 0.
s32 ssd_epi_raw_read_io(P<void> handle, s32 address, P<s32> data) {
    while ((*P<s32>(0xA4600010) & 3) != 0) {}
    u32 h = handle.a;
    u8 dom = nm::view::OSPiHandleView(h).domain();
    u32 cur = *P<u32>(nm::addr::pi_current_handles + static_cast<u32>(dom * 4));
    u8 typ = nm::view::OSPiHandleView(h).type();
    if (nm::view::OSPiHandleView(cur).type() != typ) {
        u8 lat = nm::view::OSPiHandleView(h).latency();
        u8 pg = nm::view::OSPiHandleView(h).page_size();
        u8 rel = nm::view::OSPiHandleView(h).release_duration();
        u8 pw = nm::view::OSPiHandleView(h).pulse_width();
        if (dom == 0) {
            if (nm::view::OSPiHandleView(cur).latency() != lat) *P<s32>(0xA4600014) = lat;
            if (nm::view::OSPiHandleView(cur).page_size() != pg) *P<s32>(0xA460001C) = pg;
            if (nm::view::OSPiHandleView(cur).release_duration() != rel) *P<s32>(0xA4600020) = rel;
            if (nm::view::OSPiHandleView(cur).pulse_width() != pw) *P<s32>(0xA4600018) = pw;
        } else {
            if (nm::view::OSPiHandleView(cur).latency() != lat) *P<s32>(0xA4600024) = lat;
            if (nm::view::OSPiHandleView(cur).page_size() != pg) *P<s32>(0xA460002C) = pg;
            if (nm::view::OSPiHandleView(cur).release_duration() != rel) *P<s32>(0xA4600030) = rel;
            if (nm::view::OSPiHandleView(cur).pulse_width() != pw) *P<s32>(0xA4600028) = pw;
        }
        nm::view::OSPiHandleView(cur).type() = nm::view::OSPiHandleView(h).type();
        nm::view::OSPiHandleView(cur).latency() = nm::view::OSPiHandleView(h).latency();
        nm::view::OSPiHandleView(cur).page_size() = nm::view::OSPiHandleView(h).page_size();
        nm::view::OSPiHandleView(cur).release_duration() = nm::view::OSPiHandleView(h).release_duration();
        nm::view::OSPiHandleView(cur).pulse_width() = nm::view::OSPiHandleView(h).pulse_width();
    }
    *data = *P<s32>(static_cast<u32>(nm::view::OSPiHandleView(h).base_address() | address | 0xA0000000));
    return 0;
}

// func_8003D3C0 (epi_raw_write_io)
// Raw PI write: same bus handling as ssd_epi_raw_read_io, then writes one word at `address`. Returns 0.
s32 ssd_epi_raw_write_io(P<void> handle, s32 address, s32 data) {
    while ((*P<s32>(0xA4600010) & 3) != 0) {}
    u32 h = handle.a;
    u8 dom = nm::view::OSPiHandleView(h).domain();
    u32 cur = *P<u32>(nm::addr::pi_current_handles + static_cast<u32>(dom * 4));
    u8 typ = nm::view::OSPiHandleView(h).type();
    if (nm::view::OSPiHandleView(cur).type() != typ) {
        u8 lat = nm::view::OSPiHandleView(h).latency();
        u8 pg = nm::view::OSPiHandleView(h).page_size();
        u8 rel = nm::view::OSPiHandleView(h).release_duration();
        u8 pw = nm::view::OSPiHandleView(h).pulse_width();
        if (dom == 0) {
            if (nm::view::OSPiHandleView(cur).latency() != lat) *P<s32>(0xA4600014) = lat;
            if (nm::view::OSPiHandleView(cur).page_size() != pg) *P<s32>(0xA460001C) = pg;
            if (nm::view::OSPiHandleView(cur).release_duration() != rel) *P<s32>(0xA4600020) = rel;
            if (nm::view::OSPiHandleView(cur).pulse_width() != pw) *P<s32>(0xA4600018) = pw;
        } else {
            if (nm::view::OSPiHandleView(cur).latency() != lat) *P<s32>(0xA4600024) = lat;
            if (nm::view::OSPiHandleView(cur).page_size() != pg) *P<s32>(0xA460002C) = pg;
            if (nm::view::OSPiHandleView(cur).release_duration() != rel) *P<s32>(0xA4600030) = rel;
            if (nm::view::OSPiHandleView(cur).pulse_width() != pw) *P<s32>(0xA4600028) = pw;
        }
        nm::view::OSPiHandleView(cur).type() = nm::view::OSPiHandleView(h).type();
        nm::view::OSPiHandleView(cur).latency() = nm::view::OSPiHandleView(h).latency();
        nm::view::OSPiHandleView(cur).page_size() = nm::view::OSPiHandleView(h).page_size();
        nm::view::OSPiHandleView(cur).release_duration() = nm::view::OSPiHandleView(h).release_duration();
        nm::view::OSPiHandleView(cur).pulse_width() = nm::view::OSPiHandleView(h).pulse_width();
    }
    *P<s32>(static_cast<u32>(nm::view::OSPiHandleView(h).base_address() | address | 0xA0000000)) = data;
    return 0;
}

// func_800DC5A8 (brightest_palette_colour)
// Finds the brightest colour in a part's 16-entry palette and stores it as 8-bit RGB in three
// bytes at out+0x20 (0xFF each if the palette is all black).
void ssd_brightest_palette_colour(P<void> part, P<void> out) {
    s32 best_val = 0;
    s32 best_idx = -1;
    u32 pal = nm::view::ModelPartView(part.a).palette_u();
    for (u32 i = 0; i < 0x10U; ++i) {
        u16 col = *P<u16>(pal + i * 2);
        for (u32 j = 0; j < 3U; ++j) {
            s32 ch = (static_cast<s32>(col) >> (*P<s8>(nm::addr::palette_channel_shifts + j) & 31)) & 0x1F;
            if (best_val < ch) {
                best_val = ch;
                best_idx = static_cast<s32>(i);
            }
        }
    }
    if (static_cast<s8>(best_idx) >= 0) {
        u16 col = *P<u16>(nm::view::ModelPartView(part.a).palette_u() + static_cast<u32>(static_cast<s8>(best_idx) * 2));
        nm::view::AppearanceView(out).front_hair() = static_cast<s8>((col >> 8) & 0xF8);
        nm::view::AppearanceView(out).facial_hair() = static_cast<s8>((col >> 3) & 0xF8);
        nm::view::AppearanceView(out).mask() = static_cast<s8>((col * 4) & 0xF8);
        for (u32 k = 0; k < 3U; ++k) {
            u8 c = *P<u8>(out.a + 0x20 + k);
            if (c != 0) {
                *P<u8>(out.a + 0x20 + k) = static_cast<u8>(c + 7);
            }
        }
        return;
    }
    for (u32 k = 0; k < 3U; ++k) {
        *P<s8>(out.a + 0x20 + k) = static_cast<s8>(0xFF);
    }
}

// func_80025C98 (set_belt_model)
// Shows or hides the belt model in a belt slot. With a valid belt (0-8) and wearer it attaches the
// model to the wearer's waist bone and loads the mesh for his body type and the belt's picture;
// otherwise the model is hidden.
void ssd_set_belt_model(s32 belt_slot, s32 wearer, s32 belt) {
    s32 w = wearer;
    s32 bs = static_cast<s16>(belt_slot);
    u32 bs_off = static_cast<u32>(bs * 0xDC);
    u32 model = nm::addr::belt_models + bs_off;
    u16 custom_pal = 0u, custom_tex = 0u;
    const bool has_custom_belt = (w >= 0) && native::belts_waist_files_for_belt(belt, custom_pal, custom_tex);
    if (!has_custom_belt && (static_cast<u32>(belt) & 0xFFFFU) >= 9U) {
        w = -1;
    }
    s32 w16 = static_cast<s16>(w);
    if (w16 == -1) {
        u32 dobj = nm::view::BeltModelRecView(model).tex_ptr();
        *P<s32>(dobj) = *P<s32>(dobj) | 0x80;
        *P<s32>(model) = 0;
        *P<s8>(nm::addr::slot_belt_wearer + static_cast<u32>(bs * 2)) = -1;
        return;
    }
    u32 dobj = nm::view::BeltModelRecView(model).tex_ptr();
    *P<s32>(dobj) = *P<s32>(dobj) & ~0x80;
    *P<s32>(model) = static_cast<s32>(nm::addr::model_slot_bone_3 + static_cast<u32>(w16 * 0x1810));
    *P<f32>(nm::view::BeltModelRecView(model).tex_ptr() + 0x24) = -12.0f;
    s32 body_type = native::wh_slot_body_type(w16);
    u32 off16 = static_cast<u32>(bs * 0x10);
    s32 pm = static_cast<s32>(nm::addr::belt_slot_pose_meshes + off16);
    u16 mesh = *P<u16>(nm::addr::belt_meshes_by_body_type + static_cast<u32>((body_type << 16) >> 15));
    u16 pic = has_custom_belt ? custom_pal : *P<u16>(nm::addr::belt_pictures + static_cast<u32>((belt << 16) >> 15));
    u16 pic_tex = has_custom_belt ? custom_tex : static_cast<u16>(pic + 1u);
    native::chs_free_mesh_holder(pm);
    s32 pentry = static_cast<s32>(nm::addr::belt_slot_picture_entries + static_cast<u32>(bs * 0x14));
    native::chs_free_three_buffers(pentry);
    s32 pool = static_cast<s32>(nm::addr::belt_slot_mesh_pools + off16);
    native::sh_reset_mesh_pool(pool);
    native::brc_load_pose_mesh(pm, pool, static_cast<s32>(static_cast<s16>(mesh)));
    native::cfg_set_entry_picture(pentry, static_cast<s32>(static_cast<s16>(pic_tex)), static_cast<s32>(static_cast<s16>(pic)));
    native::brc_draw_hand_pose(static_cast<s32>(nm::addr::belt_slot_triple_pools + static_cast<u32>(bs * 0x24)), static_cast<s32>(model), pm, pentry);
    *P<s8>(nm::addr::slot_belt_wearer + static_cast<u32>(bs * 2)) = static_cast<s8>(w);
    *P<s8>(nm::addr::slot_belt_wearer_bone + static_cast<u32>(bs * 2)) = 3;
}

// func_800DCB14 (draw_text_centred_scaled)
// Draws a text picture centred on (x, y), scaled by scale/255 and limited to max_w x max_h; very
// wide text is first fitted to 405 pixels. Advances *display_list.
void ssd_draw_text_centred_scaled_dl(u32& dl, s32 text, s32 x, s32 y,
                                     s32 scale, s32 style, s32 max_w, s32 max_h) {
    s32 text_id = (text >= 0) ? (text | static_cast<s32>(0xC0000000)) : text;
    s32 pic = native::tfs_menu_text_picture(text_id, style);
    if (pic != 0) {
        u32 gfx = dl;
        nm::view::GfxView(gfx)[0].w0() = static_cast<s32>(0xDE000000);
        nm::view::GfxView(gfx)[0].w1() = 0xF3780;
        nm::view::GfxView(gfx)[1].w0() = static_cast<s32>(0xDE000000);
        nm::view::GfxView(gfx)[1].w1() = 0xF3748;
        gfx += 0x10u;
        native::awa_load_shared_palette_dl(gfx);
        u32 p = static_cast<u32>(pic);
        s32 w = nm::view::TextTextureView(p).width();
        s32 h = nm::view::TextTextureView(p).height();
        if (w >= 0x196) {
            h = LIFT_DIV(h * 0x195, w);
            w = 0x195;
        }
        s32 dw = (w * scale) / 255;
        s32 dh = (h * scale) / 255;
        if (max_w < dw) dw = max_w;
        if (max_h < dh) dh = max_h;
        native::rom_draw_image_in_tiles_scaled_dl(gfx, static_cast<s32>(P<void>(nm::view::TextTextureView(p).picture()).a), 0, static_cast<s32>(x - ((dw + static_cast<s32>(static_cast<u32>(dw) >> 31)) >> 1)), static_cast<s32>(y - (dh / 2)), static_cast<s32>(nm::view::TextTextureView(p).width()), static_cast<s32>(nm::view::TextTextureView(p).height()), dw, dh, static_cast<s32>(nm::view::TextTextureView(p).pitch()));
        nm::view::GfxView(gfx).w0() = static_cast<s32>(0xDE000000);
        nm::view::GfxView(gfx).w1() = 0xF37B0;
        dl = gfx + 8u;
    }
}

void ssd_draw_text_centred_scaled(P<P<void>> display_list, s32 text, s32 x, s32 y,
                                  s32 scale, s32 style, s32 max_w, s32 max_h) {
    u32 dl = *P<u32>(display_list.a);
    ssd_draw_text_centred_scaled_dl(dl, text, x, y, scale, style, max_w, max_h);
    *display_list = P<void>(dl);
}

}  // namespace native
