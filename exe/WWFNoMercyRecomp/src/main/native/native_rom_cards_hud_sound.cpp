// native_rom_cards_hud_sound.cpp -- Clean native C++ PPV card/audience, HUD panels/quads,
// sound bank/channel/vibrato, widget matrix/pulse, text/pak, and story/match helpers (Batch 77: 80 functions).

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_caw.h"
#include "native_roster.h"
#include "native_hiac_anim.h"

void arcade_media_set_bgm_volume_scale(float scale);

extern "C" {
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
} // extern "C"

namespace native {
namespace {

constexpr u32 kAddrKseg0 = 0x80000000u;
constexpr u32 kAddrSpriteCache = nm::addr::sprite_cache_entries;                   // stride 0x10
constexpr u32 kAddrIntroLayers = nm::addr::intro_layers;                   // stride 0xF0
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;                     // stride 0x358

} // namespace

// func_80139E1C (card_audience_level)
// Computes the PPV card audience tier (0, 2, 4, 6, or 8) for the active card
// by comparing its attendance against the four thresholds of its venue class.
s32 chs_card_audience_level(void) {
    u32 rec = nm::addr::card_presets + (u32)(nm::card() * 0x36);
    u32 cls = nm::view::CardAudienceRecView(rec).venue_class();
    u16 count = nm::view::CardAudienceRecView(rec).audience();
    u32 thresh = nm::addr::card_venue_classes + cls * 0xCu;
    s32 i = 0;
    while (i < 4 && count >= *P<u16>(thresh + 2u + (u32)(i * 2))) {
        ++i;
    }
    return i * 2;
}

// func_8013B034 (text_reaches_width)
// Sums per-character widths across a null-terminated menu string and returns -1
// if the accumulated width reaches or exceeds the target width, or 0 otherwise.
s32 chs_text_reaches_width(s32 width, P<u8> text) {
    s16 glyph_width = 0;
    s32 total = 0;
    P<u8> p = text;
    if (*p != 0) {
        do {
            // Invokes the glyph-measure hook (empty stub here) and adds the width slot.
            native::util_empty_800E4504();
            p += 1;
            total += glyph_width;
        } while (*p != 0);
    }
    return (total >= width) ? -1 : 0;
}

// func_80144FE8 (count_visible_characters)
// Counts non-whitespace characters in a null-terminated string by subtracting
// spaces (0x20) and horizontal tabs (0x09) from its total length.
s32 chs_count_visible_characters(s32 text) {
    s32 len = native::str_length(text);
    s32 blanks = 0;
    for (u32 p = (u32)text;; ++p) {
        u8 ch = *P<u8>(p);
        if (ch == 0) {
            break;
        }
        if (ch == 0x20u || ch == 9u) {
            ++blanks;
        }
    }
    return len - blanks;
}

// func_800039BC (set_music_volume)
// Clamps the requested music volume to [0, 0x100] (no-op when global sound is off)
// and updates the active background music sound handle if the level changed.
void chs_set_music_volume(s32 volume) {
    if (nm::sound_off() != 0) {
        ::arcade_media_set_bgm_volume_scale(0.0f);
        return;
    }
    s32 clamped = volume;
    s32 v = (s32)(s16)volume;
    if (v <= 0) {
        // Seed music_level to 0x100 so the change check below always pushes 0 to the channel.
        nm::music_level() = 0x100;
        clamped = 0;
    } else if (v >= 0x101) {
        clamped = 0x100;
    }
    s32 level = (s32)(s16)clamped;
    if (level != nm::music_level()) {
        s32 handle = nm::sound_handle();
        nm::music_level() = (s16)clamped;
        native::chs_set_sound_volume(handle, level);
    }
    // N64 music_volume_levels[0..3] = { 96, 128, 144, 0 } out of 255 full-scale; match N64 BGM headroom.
    const float raw_s = (level <= 0) ? 0.0f : (static_cast<float>(level) / 255.0f) * 0.78f;
    const float scale = (raw_s < 0.0f) ? 0.0f : ((raw_s > 1.0f) ? 1.0f : raw_s);
    ::arcade_media_set_bgm_volume_scale(scale);
}

// func_800105B4 (free_model_parts)
// Releases shared textures and per-part geometry buffers across `count` model
// parts (stride 0x34), then frees the shared display list buffer from the heap.
void chs_free_model_parts(s32 parts, s32 display_list, s32 count) {
    u32 n = (u32)(s32)(s16)count;
    s32 part = parts;
    for (u32 i = 0; i < n; ++i, part += 0x34) {
        native::eng_release_part_shared_picture(part);
        native::sls_free_part_buffers(part);
    }
    native::mem_heap_free(display_list);
}

// func_800187B0 (set_descriptor_meshes)
// Writes non-zero mesh IDs from `meshes` into a character/model descriptor
// table indexed by the null-terminated part slot list `parts` (stride 8 bytes).
void chs_set_descriptor_meshes(s32 descriptor, P<s16> meshes, P<s8> parts) {
    if (descriptor == 0 || meshes.a == 0) {
        return;
    }
    P<s16> m = meshes;
    P<s8> p = parts;
    while (*p != 0) {
        s16 val = *m;
        if (val != 0) {
            *P<s16>((u32)(descriptor + (s32)*p * 8)) = val;
        }
        p += 1;
        m += 2;
    }
}

// func_80027494 (start_sound_from_bank)
// Starts a sound effect on a free audio channel using `next_sound_bank` (or
// `default_sound_bank` if unset), binding its wave table for the trigger call.
s32 chs_start_sound_from_bank(s32 sound) {
    P<void> bank = nm::next_sound_bank();
    if (bank.a == 0) {
        bank = nm::default_sound_bank();
        if (bank.a == 0) {
            nm::wave_data_now() = 0;
            return 0;
        }
    } else {
        nm::next_sound_bank() = P<void>(0);
    }
    if (nm::wave_data_now() == 0) {
        nm::wave_data_now() = nm::view::SoundBankView(bank).sound_array();
    }
    s32 res = native::caa_start_sound_on_free_channel(P<void>((s32)bank.a), sound, 0x80, 0x80, -1);
    nm::wave_data_now() = 0;
    return res;
}

// func_80027884 (set_sound_volume)
// Sets the volume field (+0x9E) on every active audio channel whose handle
// (+0x44) matches `handle`, returning the number of matching channels updated.
s32 chs_set_sound_volume(s32 handle, s32 volume) {
    if (handle == 0) {
        return 0;
    }
    s32 total = nm::sound_channel_count();
    s32 count = 0;
    u32 ch = (u32)nm::sound_channels();
    for (s32 i = 0; i < total; ++i, ch += 0x13Cu) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            nm::view::SoundChannelView(ch).volume() = (u16)(s16)volume;
            ++count;
        }
    }
    return count;
}

// func_80027954 (set_sound_pitch_offset)
// Applies a pitch offset in semitones to every active audio channel matching
// `handle`, adding it to each channel's base pitch and returning the update count.
s32 chs_set_sound_pitch_offset(s32 handle, f32 semitones) {
    if (handle == 0) {
        return 0;
    }
    s32 total = nm::sound_channel_count();
    s32 count = 0;
    u32 ch = (u32)nm::sound_channels();
    for (s32 i = 0; i < total; ++i, ch += 0x13Cu) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            nm::view::SoundChannelView(ch).pitch_offset() = semitones + nm::view::SoundChannelView(ch).fine_tune();
            ++count;
        }
    }
    return count;
}

// func_800290B0 (power_of_two)
// Computes 2^x for audio pitch-to-frequency ratio scaling using a 6th-order
// Maclaurin series of exp(x * ln 2) in double precision (1 / 2^(-x) when x < 0).
f32 chs_power_of_two(f32 x) {
    if (x == 0.0f) {
        return 1.0f;
    }
    if (x > 0.0f) {
        f32 x2 = x * x;
        f32 x4 = x2 * x2;
        f64 res = ((f64)x * nm::f64_0p693147180559945_2())
                + nm::f64_1_11()
                + ((f64)x2 * nm::f64_0p240226506959101_2())
                + ((f64)(x2 * x) * nm::f64_0p0555041086648216_2())
                + ((f64)x4 * nm::f64_0p00961812910762848_2())
                + ((f64)(x4 * x) * nm::f64_0p00133335581464284_2())
                + ((f64)(x4 * x2) * nm::f64_0p000154035303933816_2());
        return (f32)res;
    }
    f32 nx = -x;
    f32 x2 = nx * nx;
    f32 x4 = x2 * x2;
    f64 one = nm::f64_1_10();
    f64 denom = ((f64)nx * nm::f64_0p693147180559945())
              + one
              + ((f64)x2 * nm::f64_0p240226506959101())
              + ((f64)(x2 * nx) * nm::f64_0p0555041086648216())
              + ((f64)x4 * nm::f64_0p00961812910762848())
              + ((f64)(x4 * nx) * nm::f64_0p00133335581464284())
              + ((f64)(x4 * x2) * nm::f64_0p000154035303933816());
    return (f32)(one / denom);
}

// func_8002A268 (script_set_drum_map)
// Audio sequence script command that decodes a 7-bit or 15-bit drum map index,
// binds the channel's drum_map into the song's 6-byte-stride table, and advances the script.
s32 chs_script_set_drum_map(P<void> channel, P<void> script) {
    u32 idx = *P<u8>(script);
    P<void> next = script + 1;
    // High bit set indicates a 2-byte big-endian 15-bit index.
    if (idx >= 0x80u) {
        idx = ((idx & 0x7Fu) << 8) | (u32)nm::view::AudioScriptByteView(script).arg1();
        next += 1;
    }
    s32 song = nm::view::SoundChannelView(channel).song();
    nm::view::SoundChannelView(channel).drum_map() = *P<s32>((u32)song + 0x1Cu) + (s32)(idx * 6u);
    return static_cast<s32>(next.a);
}

// func_8003F59C (split_double_exponent)
// Splits an IEEE-754 double's exponent in place: returns 1 for Inf, 2 for NaN,
// 0 for zero/subnormal, or -1 for normal values (normalizing exponent bits to 0x3FF).
s32 chs_split_double_exponent_native(s16& exponent, f64& value) {
    u64 bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    const u16 hi = static_cast<u16>(bits >> 48);
    const u32 exp = (static_cast<u32>(hi) & 0x7FF0u) >> 4;
    if (exp == 0x7FFu) {
        exponent = 0;
        if ((bits & 0x000FFFFFFFFFFFFFULL) == 0ULL) {
            return 1;
        }
        return 2;
    }
    if (exp > 0u) {
        bits = (bits & 0x800FFFFFFFFFFFFFULL) | 0x3FF0000000000000ULL;
        std::memcpy(&value, &bits, sizeof(value));
        exponent = static_cast<s16>(exp - 0x3FEu);
        return -1;
    }
    exponent = 0;
    return 0;
}

s32 chs_split_double_exponent(P<s16> exponent, P<void> value) {
    s16 exp_out = 0;
    f64 val = *P<f64>(value);
    const s32 res = chs_split_double_exponent_native(exp_out, val);
    *exponent = exp_out;
    if (res == -1) {
        *P<f64>(value) = val;
    }
    return res;
}

// func_800DC3F8 (set_up_hud_screen_bone)
// Configures a HUD screen-space bone with a 480x240 orthographic projection
// and look-at matrix, creates its draw object, and marks it hidden with high depth bias.
void chs_set_up_hud_screen_bone(s32 bone) {
    native::eng_init_bone(bone, 5, 0, 0, 0);
    native::eng_give_bone_draw_object(bone, 0);
    native::qcs_add_to_draw_list_once(bone);
    u32 dst_mat = static_cast<u32>(bone + 0x9C);
    f32 look[4][4];
    native::rom_gu_look_at_f((s32)dst_mat, 0.0f, 240.0f, -1.0f, 0.0f, 240.0f, 0.0f, 0.0f, -1.0f, 0.0f);
    native::math_mtx_read_f(dst_mat, look);
    native::math_gu_ortho_f((s32)dst_mat, 0.0f, 480.0f, 0.0f, 240.0f, -1.0f, 10.0f, 1.0f);
    native::math_mtx_mul_f_to_rdram(look, dst_mat, dst_mat);
    P<void> draw_obj = nm::view::BoneView((u32)bone).draw_object();
    nm::view::BoneView((u32)bone).own_display_list() = 1;
    nm::view::DrawObjectView(draw_obj).flags() = nm::view::DrawObjectView(draw_obj).flags() | 0x80;    nm::view::DrawObjectView(draw_obj).depth_bias() = -5000.0f;    nm::view::DrawObjectView(draw_obj).float_20() = 100.0f;
}

// func_800DC6A4 (set_hud_part_picture_tinted)
// Binds a picture and palette to a HUD part, converts the chosen palette channel
// (or auto-selected main channel for 0x10) to IA16, and writes translucent GBI state.
void chs_set_hud_part_picture_tinted(s32 part, s32 picture, s32 palette, s32 channel) {
    s32 ch = channel;
    native::misc_set_part_picture(part, (s32)(s16)picture, (s32)(s16)palette);
    if ((ch & 0xFF) == 0x10) {
        ch = nm_arg<s32>(native::awa_palette_main_channel(part));
    }
    native::tfs_palette_channel_to_ia16(P<u16>(*P<s32>((u32)part + 0x24u)), ch & 0xFF);
    // Emit G_SETOTHERMODE_L (G_RM_XLU_SURF), G_SETCOMBINE (MODULATEIA_PRIM), and G_TT_NONE.
    P<void> cmd(*P<u32>((u32)part + 0x18u));
    nm::view::GfxView(cmd)[0].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(cmd)[0].w1() = 0x00504240;
    nm::view::GfxView(cmd)[1].w0() = (s32)0xFC121824u;
    nm::view::GfxView(cmd)[1].w1() = (s32)0xFF33FFFFu;
    nm::view::GfxView(cmd)[2].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(cmd)[2].w1() = 0;
}

// func_800DDE18 (make_price_text_texture)
// Allocates or retrieves a cached menu text texture formatted as a SmackDown Mall
// price string, returning the unset sentinel for 0 or empty text on cache exhaustion.
s32 chs_make_price_text_texture(s32 value, s32 prefix) {
    if (value == 0) {
        return (s32)nm::addr::price_text_unset;
    }
    s32 rec = native::gta_make_text_texture(value | 0x40000, 0xF);
    if (rec == 0) {
        return (s32)nm::addr::front_end_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::rom_format_price(rec, value, prefix);
    }
    return rec;
}

// func_80107160 (store_edited_looks)
// Packs the edited superstar appearance from `scene_actors[slot]` into either
// all four costume slots or the active costume slot, then saves that superstar's roster entry.
void chs_store_edited_looks(s32 slot, s32 all_costumes) {
    P<void> actor((u32)(nm::ref<s32>(nm::addr::scene_actors) + slot * 0x318));
    const s32 sup = static_cast<s32>(nm::view::SceneActorView(actor).wanted_superstar());
    if (sup >= 0xA00 || arcade_builtin_is_native_editable(static_cast<uint16_t>(sup))) {
        if (all_costumes != 0) {
            for (s32 i = 0; i < 4; ++i) {
                s32 dst = native::mn_superstar_roster_record(sup, i) + 0x31;
                native::gea_pack_looks((s32)(actor + 0x2AF).a, dst);
            }
        } else {
            s32 dst = native::mn_superstar_roster_record(sup, (s32)static_cast<s16>(nm::view::SceneActorView(actor).item_flags())) + 0x31;
            native::gea_pack_looks((s32)(actor + 0x2AF).a, dst);
        }
    }
    native::roster_save_one(sup);
}

// func_80109878 (place_bracket_rows_at_scroll)
// Positions the tournament bracket header and 18 entrant rows horizontally using
// the current slide offset, shifting rows 9..16 left by 120 px for 9-entrant brackets.
void chs_place_bracket_rows_at_scroll(void) {
    P<void> widgets = nm::bracket_widgets();
    nm::view::MenuRowView base(widgets);
    base.x() = (f32)nm::select_slide_offset();
    base.y() = 24.0f;
    for (s32 row = 1; row < 0x13; ++row) {
        auto rv = base[row];
        P<s16> def(static_cast<u32>(P<void>(rv.def()).a));
        if (def.a == 0u) continue;
        f32 rx = (f32)(nm::select_slide_offset() + *def);
        if (nm::entrant_count() == 9 && row >= 9 && row < 0x11) {
            rx -= 120.0f;
        }
        rv.x() = rx;
    }
}

// func_8010A7CC (advance_entrance_sequence)
// Advances the front-end entrance/save sequence according to `save_screen_kind`
// flags (0x80 jumps to step 0x1A, 0x40 skips by `skip`, else +1) and clears save state.
void chs_advance_entrance_sequence(s32 skip) {
    s32 kind = nm::save_screen_kind();
    s32 next_step;
    if (kind & 0x80) {
        next_step = 0x1A;
    } else if (kind & 0x40) {
        next_step = nm::front_end_sequence() + skip;
    } else {
        next_step = nm::front_end_sequence() + 1;
    }
    nm::save_request() = next_step;
    nm::front_end_sequence() = native::pick_entrance_step(next_step, 0);
    nm::save_state() = 0;
    nm::save_screen_kind() = 0;
    nm::front_end_timer() = 0;
    nm::save_request() = 0;
}

// func_80110F58 (fill_label_pairs_8015B828)
// Populates 9 sequential (label_id, value) entries for the left (side == 0) or
// right superstar-select panel in the 0x38-byte-stride label-pair table.
void chs_fill_label_pairs_8015B828(s32 side) {
    s32 label = (side == 0) ? 0xA01 : 0xA0A;
    s32 value = (side == 0) ? 0x41 : 0x4A;
    u32 off = (u32)(side * 0x38);
    for (s32 i = 0; i < 9; ++i, ++label, ++value, off += 4u) {
        *P<s16>(nm::addr::select_label_pair_ids + off) = (s16)label;
        *P<s16>(nm::addr::select_label_pair_values + off) = (s16)value;
    }
    *P<s16>(nm::addr::select_label_pair_count + (u32)(side * 0x38)) = 9;
}

// func_801171AC (write_team_or_pair_name)
// Formats a tag team or paired entrant display string into `out` from an optional
// team prefix and separator, the two wrestler names (a, b), and an optional suffix.
void chs_write_team_or_pair_name(s32 out, P<void> team, s32 a, s32 b) {
    s32 dest = out;
    u16 prefix = nm::view::U16PairView(team).first();
    if (prefix != 0u) {
        dest = native::ui_copy_text_string(dest, (s32)prefix);
        dest = native::ui_copy_text_string(dest, (s32)nm::addr::team_name_separator_text);
    }
    dest = static_cast<s32>(native::menu_write_name_and_partner_text(dest, a, b).a);
    u16 suffix = nm::view::U16PairView(team).second();
    if (suffix != 0u) {
        dest = native::ui_copy_text_string(dest, (s32)suffix);
    }
    *P<s8>((u32)dest) = 0;
}

// func_8011E93C (select_hide_frame)
// Dismisses the superstar-select frame widgets, advances the select step to 2,
// and sets the hidden draw flag (0x80) on both the editor state and its preview actor.
void chs_select_hide_frame(P<void> editor) {
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
    P<void> actors(nm::view::EditorStateView(editor).actors());
    nm::superstar_select_step() = 2;
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    nm::view::SceneActorView(actors).draw_flags() = 0x80;
}

// func_80124060 (load_superstar_into_editor)
// Copies a superstar's 0x4E-byte roster appearance record and unpacks their
// moveset into the CAW/superstar editor buffer, then rebuilds move slots and abilities.
void chs_load_superstar_into_editor(s32 edit, s32 id, s32 costume) {
    s32 roster = native::mn_superstar_roster_record(id, costume);
    native::mem_copy_memory(roster, edit + 0x268, 0x4E);
    s32 mv = native::wh_superstar_moveset(id);
    native::hooks_roster_unpack(mv, edit + 0x580, mv + 0xB8, edit + 0xC58);
    native::htm_reset_move_slots_from_moveset(edit);
    native::maf_abilities_to_move_slot_fields(edit);
    native::roster_editor_moves_snapshot(id, costume, static_cast<u32>(edit + 0x268), static_cast<u32>(edit + 0x580));
    if (id >= 0xA00 || arcade_builtin_is_native_editable(static_cast<uint16_t>(id))) {
        native::caw_editor_open(id, costume, 0u, false);
    }
}

// func_8012F910 (slide_in_seeding_rows)
// Starts slide-in transitions for all 17 tournament seeding page rows, assigns
// each row's style entry from its definition, and refreshes the seeding labels.
void chs_slide_in_seeding_rows(void) {
    s32 row = static_cast<s32>(nm::seeding_page_rows());
    for (s32 i = 0; i < 0x11; ++i, row += 0x88) {
        native::menu_start_row_slide(row, 4, 0x50, 0xA0);
        P<void> def = nm::view::MenuRowView((u32)row).def();
        nm::view::MenuRowView((u32)row).style() = P<void>(nm::addr::menu_row_styles + (u32)(nm::view::MenuRowDefView(def).style() * 0xC));
    }
    native::awa_set_seeding_page_labels(0x80);
}

// func_80132D88 (store_screen_17_19_options)
// Copies gameplay and sound menu choices from options screens 17 and 19 into
// global option flags, updates stereo/mono audio output, and writes options to save data.
void chs_store_screen_17_19_options(void) {
    P<void> r17 = nm::screen_17_rows();
    nm::option_9468() = nm::view::MenuRowView(r17).stored_choice();
    nm::option_9469() = nm::view::MenuRowView(r17)[1].stored_choice();
    nm::option_946a() = nm::view::MenuRowView(r17)[3].stored_choice();
    P<void> r19 = nm::screen_19_rows();
    u8 mode = nm::view::MenuRowView(r19).stored_choice();
    nm::sound_mode_option() = mode;
    nm::sound_screen_middle_option() = nm::view::MenuRowView(r19)[1].stored_choice();
    nm::music_volume_option() = nm::view::MenuRowView(r19)[2].stored_choice();
    native::sh_set_stereo(static_cast<s32>((mode == 0u) ? 1 : 0));
    native::ama_store_options_in_save();
}

// func_80135E7C (apply_difficulty_to_entrants)
// Propagates the global CPU difficulty option to all 40 entrant slots and the
// first 4 active wrestler slots, unless currently inside menu context 8.
void chs_apply_difficulty_to_entrants(void) {
    if (native::ovl_menu_context() == 8) {
        return;
    }
    u8 opt = nm::option_9468();
    for (s32 i = 0; i < 0x28; ++i) {
        u8 level = *P<u8>(nm::addr::difficulty_option_entrant_levels + (u32)opt);
        *P<u8>(nm::addr::entrant_difficulty + (u32)i) = level;
        if (i < 4) {
            *P<s16>(nm::addr::slot_difficulty + (u32)(i * 2)) = (s16)level;
        }
    }
}

// func_801391B0 (select_card_match)
// Updates the PPV card screen's total match count and selects the active match
// (-1 keeps the current match; -2 selects the first unplayed match).
s32 chs_select_card_match(s32 n) {
    P<void> rows = nm::card_screen_rows();
    s32 count = native::menu_count_card_matches();
    nm::view::MenuRowView(nm::view::MenuRowView(rows)[6].addr()).kind_data() = (s16)count;
    s32 match = n;
    if (match == -1) {
        match = nm::card_current_match();
    } else if (match == -2) {
        match = native::menu_first_unplayed_card_match(count & 0xFFFF);
    }
    nm::card_current_match() = (s8)match;
    native::menu_set_current_card_match(match);
    return match;
}

// func_8013922C (clear_card)
// Zeroes a PPV card preset (0x36 bytes) and all 15 match entries (0x22 bytes each),
// marks venue, measure, and entry slots empty (-1), and persists the cleared card.
void chs_clear_card(s32 card) {
    u32 off = (u32)(card * 0x36);
    native::mem_zero_bytes((s32)(nm::addr::card_presets + off), 0x36);
    *P<s8>(nm::addr::card_venue + off) = -1;
    *P<s8>(nm::addr::card_measure + off) = -1;
    nm::state::zero_presets(15u);
    for (s32 i = 0; i < 15; ++i) {
        nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(i * 0x22)).title_slot() = -1;
    }
    native::pmc_write_presets_to_save((s32)(nm::addr::card_presets + off));
}

// func_801396C8 (update_card_audience)
// Applies the queued percentage attendance delta for the active PPV card relative
// to its venue class capacity, clamping the resulting audience count to [1, capacity].
void chs_update_card_audience(void) {
    s32 idx = nm::card_audience_change_index();
    if (idx < 0) {
        return;
    }
    u32 rec = nm::addr::card_presets + (u32)(nm::card() * 0x36);
    s32 pct = *P<s8>(nm::addr::name_entry_text_buffer + (u32)idx);
    u32 cls = nm::view::CardAudienceRecView(rec).venue_class();
    u16 cap = *P<u16>(nm::addr::card_venue_class_capacity + cls * 0xCu);
    u16 next = (u16)((s32)nm::view::CardAudienceRecView(rec).audience() + (pct * (s32)cap) / 100);
    if (next == 0u) {
        next = 1u;
    } else if (next > cap) {
        next = cap;
    }
    nm::view::CardAudienceRecView(rec).audience() = next;
}

// func_8013DBD0 (days_in_month)
// Returns the Gregorian day count for (year, month), accounting for leap years
// in February and returning 31 if the month is outside 1..12.
u32 chs_days_in_month(s32 year, s32 month) {
    if ((u32)(month - 1) >= 12u) {
        return 31u;
    }
    if (month == 2) {
        if ((year & 3) != 0) {
            return 28u;
        }
        if ((year % 400) == 0) {
            return 29u;
        }
        return ((year % 100) == 0) ? 28u : 29u;
    }
    return *P<u8>(nm::addr::days_in_month_table + (u32)month);
}

// func_80140730 (load_widget_file_picture)
// Reads a picture file into widget pool slot `slot`, stores its palette and pixel
// pointers in `handle`, and returns 1 for >16-color (8-bit CI) or 0 for 16-color (4-bit CI).
s32 chs_load_widget_file_picture(P<void> handle, s32 file, s32 slot) {
    s32 file16 = file & 0xFFFF;
    native::files_info_native((u32)file16);
    u32 buf_addr = nm::addr::menu_widget_pool3_pictures + (u32)(slot * 4);
    native::files_read_native(file16, *P<s32>(buf_addr));
    s32 base = *P<s32>(buf_addr);
    s32 pal = base + 0x10;
    u16 pal_count = *P<u16>((u32)base + 0xAu);
    nm::view::PicturePairView(handle).palette() = P<void>(pal);
    nm::view::PicturePairView(handle).picture() = P<void>(pal + (s32)pal_count * 2);
    return (pal_count != 0x10u) ? 1 : 0;
}

// func_80140950 (show_edit_costume)
// Steps the CAW/superstar editor's active costume (wrapping 0..3), updates the
// costume label row, unpacks its looks into the preview actor, and reloads its parts.
void chs_show_edit_costume(s32 step) {
    P<void> rows = nm::frame_overlay_rows();
    u16 cur = nm::view::MenuRowView(rows)[10].label();
    s32 next_costume = ((s32)(cur & 3u) + step) & 3;
    s32 rec = nm::costume_copies() + next_costume * 0x4E;
    nm::edit_costume_record() = rec;
    nm::view::MenuRowView(rows)[10].label() = (u16)(next_costume | 0x8400);
    native::parts_unpack(rec + 0x31, P<void>(nm::ref<s32>(nm::addr::editor_looks)));
    s32 actor_lks = native::util_actor_looks(0);
    native::mem_copy_memory(nm::ref<s32>(nm::addr::editor_looks), actor_lks, 0x3F);
    native::ssd_load_parts_from_looks();
}

// func_80008468 (unpack_text_7bit)
// Decodes `count` 7-bit characters from the bit-packed buffer `packed` into `text`
// using a local bit cursor sized to hold the rounded-up byte length.
void chs_unpack_text_7bit(P<s8> text, s32 packed, s32 count) {
    nm::BitCursor cursor{};
    s32 bits = count * 7 + 7;
    if (bits < 0) {
        bits += 7;
    }
    native::mn_init_bit_cursor_native(cursor, packed, static_cast<s32>((bits >> 3) & 0xFF));
    for (s32 i = 0; i < count; ++i) {
        *P<s8>(text + i) = (s8)nm_arg<s32>(native::awa_read_bits_native(cursor, 7));
    }
}

// func_8000B780 (names_into_record)
// Copies a superstar's three name strings (full 0x15B, short 0x0BB, and alt 0x11B)
// from the ROM names file into a zero-padded roster name record.
void chs_names_into_record(s32 record, s32 name_number) {
    s32 nf = nm::names_file();
    native::mem_zero_bytes(record, 0x15);
    u32 off_at = (u32)(nf + name_number * 2);
    native::str_copy(record, P<u8>(nm::names_file() + (s32)nm::view::PartPicTripleView(off_at).p0()));
    native::mem_zero_bytes(record + 0x15, 0x0B);
    native::str_copy(P<u8>(record + 0x15), P<u8>(nm::names_file() + (s32)nm::view::PartPicTripleView(off_at).p1()));
    native::mem_zero_bytes(record + 0x20, 0x11);
    native::str_copy(P<u8>(record + 0x20), P<u8>(nm::names_file() + (s32)nm::view::PartPicTripleView(off_at).p2()));
}

// func_8000D610 (free_mesh_holder)
// Clears an active 0x10-byte mesh holder (e.g., belt pose or hand mesh), freeing
// its two heap buffers (+0x04, +0x08) when not marked shared/borrowed (+0x0C == 0).
void chs_free_mesh_holder(P<void> holder) {
    if (*P<u8>(holder) == 0u) {
        return;
    }
    s32 w4 = nm::view::WrestlerView(holder).partner_slot();
    *P<u8>(holder) = 0u;
    if (w4 != 0) {
        if (nm::view::WrestlerView(holder).partner_slot_c() == 0) {
            native::mem_heap_free(w4);
        }
        nm::view::WrestlerView(holder).partner_slot() = 0;
    }
    s32 w8 = nm::view::WrestlerView(holder).target_slot();
    if (w8 != 0) {
        if (nm::view::WrestlerView(holder).partner_slot_c() == 0) {
            native::mem_heap_free(w8);
        }
        nm::view::WrestlerView(holder).target_slot() = 0;
    }
    nm::view::WrestlerView(holder).partner_slot_c() = 0;
}

// func_80027CA0 (set_up_sound_effect_bank)
// One-time initializer for a loaded sound effect bank: registers it as the default
// bank if none is set, and relocates its entry table and per-entry pointers to RAM.
void chs_set_up_sound_effect_bank(P<void> bank) {
    if (nm::view::SfxBankView(bank).flags() & 1) {
        return;
    }
    if (P<void>(nm::default_sound_bank()).a == 0u) {
        nm::default_sound_bank() = bank;
    }
    u32 entries_off = nm::view::SfxBankView(bank).entries();
    s32 count = nm::view::SfxBankView(bank).count();
    nm::view::SfxBankView(bank).flags() = 1;
    nm::view::SfxBankView(bank).active() = 0;
    nm::view::SfxBankView(bank).entries() = bank.a + entries_off;
    for (s32 i = 0; i < count; ++i) {
        u32 slot = bank.a + 0x18u + (u32)(i * 8);
        *P<u32>(slot) = bank.a + *P<u32>(slot);
    }
}

// func_8002B340 (wait_for_audio_retrace)
// Blocks on the audio manager's message queue until a video/audio retrace event
// message (kind == 1) arrives, draining any extra queued message on each iteration.
s32 chs_wait_for_audio_retrace(void) {
    s32 msg = 0;
    s16 kind;
    do {
        s32 mgr = nm::audio_manager();
        native::os_recv_mesg_native(mgr + 8, &msg, 1);
        mgr = nm::audio_manager();
        native::os_recv_mesg_native(mgr + 8, nullptr, 0);
        kind = *P<s16>(static_cast<u32>(msg));
    } while (kind != 1);
    return 1;
}

// func_800DC1B4 (write_hud_quad_list_head)
// Sets a flat-shaded HUD quad part's 1x1 texture dimensions and writes its F3DEX2
// display list header (opaque surface, vertex-shade combiner, TLUT off) plus branch/end.
void chs_write_hud_quad_list_head(P<void> part) {
    P<void> cmd = *P<P<void>>(part + nm::field::ModelPart::commands);
    nm::view::ModelPartView(part).texture_width() = 1;
    nm::view::ModelPartView(part).texture_height() = 1;
    // G_SETOTHERMODE_L (G_RM_OPA_SURF), G_SETCOMBINE (G_CC_SHADE), G_TT_NONE.
    nm::view::GfxView(cmd)[0].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(cmd)[0].w1() = 0x0F0A4000;
    nm::view::GfxView(cmd)[1].w0() = (s32)0xFCFFFFFFu;
    nm::view::GfxView(cmd)[1].w1() = (s32)0xFFFE793Cu;
    nm::view::GfxView(cmd)[2].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(cmd)[2].w1() = 0;
    s32 tri = nm::view::ModelPartView(part).triangle_commands();
    if (tri != 0) {
        // G_DL (branch without push) to the physical KSEG0-stripped triangle list address.
        nm::view::GfxView(cmd)[3].w0() = (s32)0xDE010000u;
        nm::view::GfxView(cmd)[3].w1() = (s32)((u32)tri - kAddrKseg0);
    } else {
        // G_ENDDL when no triangle list is attached.
        nm::view::GfxView(cmd)[3].w0() = (s32)0xDF000000u;
        nm::view::GfxView(cmd)[3].w1() = 0;
    }
}

// func_800DC75C (set_hud_part_from_record)
// Binds a HUD part's picture and palette pair from an intro/HUD entry record,
// extracts its brightest palette color, converts the main channel to IA16, and sets XLU GBI state.
void chs_set_hud_part_from_record(s32 part, P<void> record) {
    u16 pic = nm::view::IntroEntryRecView(record).w4();
    native::misc_set_part_picture(part, (s32)(s16)(pic + 1u), (s32)(s16)pic);
    s32 ch = native::awa_palette_main_channel(part);
    native::ssd_brightest_palette_colour(part, (s32)record.a);
    native::tfs_palette_channel_to_ia16(P<u16>(*P<s32>((u32)part + 0x24u)), ch & 0xFF);
    P<void> cmd(*P<u32>((u32)part + 0x18u));
    nm::view::GfxView(cmd)[0].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(cmd)[0].w1() = 0x00504240;
    nm::view::GfxView(cmd)[1].w0() = (s32)0xFC121824u;
    nm::view::GfxView(cmd)[1].w1() = (s32)0xFF33FFFFu;
    nm::view::GfxView(cmd)[2].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(cmd)[2].w1() = 0;
}

// func_800DDC50 (make_eighths_text_texture)
// Allocates or retrieves a cached menu text texture formatted in eighths units
// (e.g., PPV rating/measure values), returning unset text for 0xFF or empty text on failure.
s32 chs_make_eighths_text_texture(s32 value, s32 pad) {
    if (value == 0xFF) {
        return (s32)nm::addr::eighths_text_unset;
    }
    s32 rec = native::gta_make_text_texture(value | 0x10000, 3);
    if (rec == 0) {
        return (s32)nm::addr::front_end_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::awa_format_eighths_number(rec, value, pad);
    }
    return rec;
}

// func_800E0A4C (set_menu_picture_for_tiles)
// Resolves a menu text picture's palette and pixel buffers and appends tiled
// color-index (4-bit or 8-bit) texture load commands to `*display_list`.
s32 chs_set_menu_picture_for_tiles(P<s32> display_list, s32 tile_width, s32 text, s32 byte_offset) {
    const nm::PictureData d = native::menu_text_picture_data_native(text);
    if (d.picture == 0) {
        return 0;
    }
    native::gea_set_ci_texture_for_tiles(P<P<s32>>(display_list.a), ((nm::view::PictureFileView(d.picture).bits() == 8u) ? 1 : 0), (s32)nm::view::PictureFileView(d.picture).width(), tile_width, d.pixels + byte_offset, d.palette);
    return d.picture;
}

// func_800E1230 (menu_text_picture_with_palette)
// Fetches a negative-ID menu text picture with the requested style and appends
// shared-palette load commands to `*display_list`, returning the picture pointer or 0.
s32 chs_menu_text_picture_with_palette(P<s32> display_list, s32 text, s32 style) {
    u32 gfx = (u32)*display_list;
    if (text >= 0) {
        return 0;
    }
    s32 pic = native::tfs_menu_text_picture(text, style);
    if (pic == 0) {
        return 0;
    }
    native::awa_load_shared_palette_dl(gfx);
    *display_list = (s32)gfx;
    return pic;
}

// func_800E4BF4 (pak_text_to_text)
// Translates N64 Controller Pak note-name character codes into internal menu text,
// escaping special control characters (0x23..0x25, 0x40) by doubling them.
P<void> chs_pak_text_to_text(P<u8> pak_text, P<void> out, s32 length) {
    P<u8> src = pak_text;
    P<void> dst = out;
    for (s32 i = 0; i < length; ++i, src += 1) {
        u8 ch = *P<u8>(nm::addr::pak_char_to_text_table + (u32)*src);
        *P<u8>(dst) = ch;
        if (ch >= 0x23u && (ch < 0x26u || ch == 0x40u)) {
            nm::view::CharPairView(dst).c1() = ch;
            dst += 1;
        }
        dst += 1;
    }
    return dst;
}

// func_800E4C68 (read_pak_id_area)
// Allocates a temporary 256-byte buffer, invalidates dcache, reads all 8 blocks
// of the N64 Controller Pak ID area on port 0, and frees the buffer.
void chs_read_pak_id_area(void) {
    s32 buf = static_cast<s32>(native::mem_heap_alloc(0x100).a);
    native::rom_os_inval_dcache();
    for (s32 block = 0; block < 8; ++block) {
        native::gcf_cont_ram_read(nm::save_lock_queue(), 0, block, buf + block * 0x20);
    }
    native::mem_heap_free(buf);
}

// func_8010A89C (costume_taken)
// Returns -1 if superstar `id` is already taken in `costume` among the 50 select
// slots (or in any costume when `select_state & 0x80` forbids duplicates), else 0.
s32 chs_costume_taken(s32 id, u32 costume) {
    if (costume >= 4u) {
        return 0;
    }
    s32 state = nm::select_state();
    for (s32 i = 0; i < 0x32; ++i) {
        u32 off = (u32)(i * 0xC);
        if (*P<s16>(nm::addr::select_picks + off) == id) {
            if (*P<u8>(nm::addr::select_pick_costume + off) == costume || (state & 0x80)) {
                return -1;
            }
        }
    }
    return 0;
}

// func_80112FA0 (write_letter_number_text)
// Formats a packed 16-bit letter+number code into `dest` (high byte 1..26 as 'A'..'Z'
// followed by the decimal low byte when non-zero) and returns the end pointer.
s32 chs_write_letter_number_text(P<s8> dest, s32 value) {
    P<s8> out = dest;
    s32 hi = (value < 0 ? (value + 0xFF) : value) >> 8;
    if (hi != 0) {
        *out = (s8)(hi + 0x40);
        out += 1;
    }
    s32 lo = value & 0xFF;
    if (lo != 0) {
        out = P<s8>((u32)static_cast<s32>(native::glc_format_number((s32)out.a, lo, 0).a));
    }
    return (s32)out.a;
}

// func_80117830 (draw_intro_layers)
// Appends display list commands for all four intro graphic layers (stride 0xF0)
// and advances `*dl` to the updated command cursor.
void chs_draw_intro_layers(P<s32> dl) {
    u32 layer = kAddrIntroLayers;
    for (s32 i = 0; i < 4; ++i, layer += 0xF0u) {
        native::gce_draw_intro_layer(P<P<void>>(dl.a), (s32)layer);
    }
}

// func_8011A878 (item_gallery_rebuild_frame)
// Once outgoing menu widgets finish clearing, rebuilds and positions the item
// gallery / SmackDown Mall page frame widgets and advances `gallery_page_step` to 5.
void chs_item_gallery_rebuild_frame(void) {
    s32 gone = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (gone == 0) {
        return;
    }
    native::htm_build_page_frame_widgets(0);
    native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0, 0);
    native::gwm_menu_widget_command(0, 0, 0, 0, 0x64, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0, -0x64, 0);
    nm::gallery_page_step() = 5;
}

// func_80120918 (draw_row_kind_79)
// Draw callback for menu row kind 79: reads the title reign count for the row's
// label index (stride 0x34) and leaves `*display_list` unchanged (no-op placeholder).
void chs_draw_row_kind_79(P<s32> display_list, P<void> row) {
    u32 idx = (u32)(nm::view::MenuRowView(row).label() & 0x7Fu);
    u16 reigns = nm::view::TitleRecordView(nm::addr::title_records + idx * 0x34u).holder_u();
    s32 gfx = *display_list;
    if (reigns != 0u) {
        *display_list = gfx;
    }
}

// func_80137D84 (clamp_record_counts)
// Clamps a win-loss-draw record's three counts (wins, losses, draws) to 99 each,
// stores their total in `+0x06`, and computes the integer win percentage in `+0x08`.
void chs_clamp_record_counts(P<void> record) {
    if (nm::view::VertexView(record).x() >= 0x64) {
        nm::view::VertexView(record).x() = 0x63;
    }
    if (nm::view::VertexView(record).y() >= 0x64) {
        nm::view::VertexView(record).y() = 0x63;
    }
    if (nm::view::VertexView(record).z() >= 0x64) {
        nm::view::VertexView(record).z() = 0x63;
    }
    s16 total = (s16)((u16)static_cast<u16>(nm::view::VertexView(record).x()) + (u16)static_cast<u16>(nm::view::VertexView(record).y()) + (u16)static_cast<u16>(nm::view::VertexView(record).z()));
    nm::view::VertexView(record).flag() = total;
    s32 pct = 0;
    if (total != 0) {
        s32 num = (s32)nm::view::VertexView(record).x() * 100;
        pct = LIFT_DIV(num, (s32)total);
    }
    nm::view::VertexView(record).s() = (s16)pct;
}

// func_8013EC58 (keyboard_delete_char)
// Releases cached field text, shifts name-entry keyboard buffer characters right
// from the cursor (`keyboard_mode`) to max length, and fills the cursor slot with blank.
void chs_keyboard_delete_char(void) {
    s32 max_len = native::sh_field_max_length(nm::field_label());
    native::sh_release_field_text((s32)nm::addr::keyboard_buffer);
    s32 pos = max_len - 1;
    while (nm::keyboard_mode() < pos) {
        *P<u8>(nm::addr::keyboard_buffer + (u32)pos) = *P<u8>(nm::addr::keyboard_buffer + (u32)(pos - 1));
        --pos;
    }
    *P<u8>(nm::addr::keyboard_buffer + (u32)pos) = nm::keyboard_blank_char();
}

// func_80141E98 (make_widget_matrix)
// Constructs a 4x4 floating-point 2D affine matrix combining rotation (`angle`),
// scale (`scale_x`, `scale_y`), and translation (`x`, `y`) for menu widgets.
void chs_make_widget_matrix_native(f32 out[4][4], f32 x, f32 y, f32 angle, f32 scale_x, f32 scale_y) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            out[r][c] = 0.0f;
        }
    }
    const f32 s = native::math_sinf(angle);
    const f32 c = native::math_cosf(angle);
    out[3][0] = x;
    out[3][1] = y;
    out[2][2] = 1.0f;
    out[3][3] = 1.0f;
    out[0][0] = c * scale_x;
    out[0][1] = s * scale_y;
    out[1][1] = c * scale_y;
    out[1][0] = -s * scale_x;
}

void chs_make_widget_matrix(s32 out, f32 x, f32 y, f32 angle, f32 scale_x, f32 scale_y) {
    native::mem_zero_bytes(out, 0x40);
    f32 s = native::math_sinf(angle);
    f32 c = native::math_cosf(angle);
    u32 m = (u32)out;
    nm::view::MtxFView(m).m30() = x;
    nm::view::MtxFView(m).m31() = y;
    nm::view::MtxFView(m).m22() = 1.0f;
    nm::view::MtxFView(m).m33() = 1.0f;
    nm::view::MtxFView(m).m00() = c * scale_x;
    nm::view::MtxFView(m).m01() = s * scale_y;
    nm::view::MtxFView(m).m11() = c * scale_y;
    nm::view::MtxFView(m).m10() = -s * scale_x;
}

// func_8014241C (step_widget_pulse)
// Advances a menu widget's pulse phase by ~pi/10 radians per frame (wrapping at 2*pi)
// and updates both `scale_x` and `scale_y` to oscillate around 1.0 +/- 0.1.
void chs_step_widget_pulse(P<void> widget) {
    f32 phase = (f32)((f64)nm::view::WidgetView(widget).scale_step_x() + nm::f64_0p3141592741012573());
    if (phase >= 6.2831855f) {
        phase -= 6.2831855f;
    }
    nm::view::WidgetView(widget).scale_step_x() = phase;
    f32 s1 = native::math_sinf(nm::view::WidgetView(widget).scale_step_x());
    nm::view::WidgetView(widget).scale_x() = s1 * 0.1f + 1.0f;
    f32 s2 = native::math_sinf(nm::view::WidgetView(widget).scale_step_x());
    nm::view::WidgetView(widget).scale_y() = s2 * 0.1f + 1.0f;
}

// func_8000805C (count_text_lines)
// Counts the number of lines in a null-terminated menu text string (starting at 1),
// advancing by character byte length and incrementing on each newline (0x0A).
s32 chs_count_text_lines(P<u8> text) {
    s32 lines = 1;
    P<u8> p = text;
    while (*p != 0) {
        if (*p == 0x0Au) {
            ++lines;
        }
        p += native::gta_character_size((s32)p.a);
    }
    return lines;
}

// func_8000A280 (free_released_text_textures)
// Sweeps all 128 cached menu text texture slots (stride 0x1C), freeing the heap
// picture buffer for each entry marked released (-1) and resetting it to empty.
void chs_free_released_text_textures(void) {
    P<s32> rec((u32)nm::text_textures());
    for (s32 i = 0; i < 0x80; ++i, rec += 0x1C) {
        if (*rec == -1) {
            native::mem_heap_free(P<void>(nm::view::TextTextureView(rec).picture_i()));
            nm::view::TextTextureView(rec).picture_i() = 0;
            *rec = 0;
        }
    }
}

// func_8000A638 (count_text_texture_entries)
// Scans all 128 menu text texture cache entries and returns the count of free
// string slots (`which == 0`) or free picture slots (`which != 0`).
s32 chs_count_text_texture_entries(s32 which) {
    s32 free_strings = 0;
    s32 free_pictures = 0;
    P<void> rec((u32)nm::text_textures());
    for (s32 i = 0; i < 0x80; ++i, rec += 0x1C) {
        if (nm::view::Span2iView(rec).end() == 0) {
            ++free_pictures;
        }
        if (nm::view::Span2iView(rec).start() == 0) {
            ++free_strings;
        }
    }
    return (which == 0) ? free_strings : free_pictures;
}

// func_8000AF08 (paired_ordinal_value)
// Maps superstar `id` to its roster ordinal and looks it up in the null-terminated
// `paired_ordinal_list` table, returning the paired value + 1 or 0 if unlisted.
s32 chs_paired_ordinal_value(s32 id) {
    s32 ord = native::roster_id_to_ord(id);
    for (u32 off = 0;; off += 2u) {
        u8 listed = *P<u8>(nm::addr::paired_ordinal_list + off);
        if (listed == 0u) {
            return 0;
        }
        if ((s32)listed == ord) {
            return (s32)*P<u8>(nm::addr::paired_ordinal_list_values + off) + 1;
        }
    }
}

// func_8000DD30 (free_three_buffers)
// Releases an active picture/special-entry holder (`+0x04 != 0`) by clearing its
// active word and freeing up to three heap buffers stored at +0x08, +0x0C, and +0x10.
void chs_free_three_buffers(P<void> holder) {
    if (nm::view::WrestlerView(holder).partner_slot() == 0) {
        return;
    }
    nm::view::WrestlerView(holder).partner_slot() = 0;
    s32 w8 = nm::view::WrestlerView(holder).target_slot();
    if (w8 != 0) {
        native::mem_heap_free(w8);
        nm::view::WrestlerView(holder).target_slot() = 0;
    }
    s32 wc = nm::view::WrestlerView(holder).partner_slot_c();
    if (wc != 0) {
        native::mem_heap_free(wc);
        nm::view::WrestlerView(holder).partner_slot_c() = 0;
    }
    s32 w10 = nm::view::WrestlerView(holder).last_hopped();
    if (w10 != 0) {
        native::mem_heap_free(w10);
        nm::view::WrestlerView(holder).last_hopped() = 0;
    }
}

// func_80027B6C (sound_wave_data)
// Searches active sound channels (stride 0x13C) for `handle` and returns its
// `wave_data` pointer, or 0 if `handle` is 0 or no active channel matches.
s32 chs_sound_wave_data(s32 handle) {
    if (handle == 0) {
        return 0;
    }
    s32 total = nm::sound_channel_count();
    P<void> ch((u32)nm::sound_channels());
    for (s32 i = 0; i < total; ++i, ch += 0x13C) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            return nm::view::SoundChannelView(ch).wave_data();
        }
    }
    return 0;
}

// func_80028E74 (channel_vibrato)
// Computes sinusoidal pitch vibrato for a sound channel once `frames_played`
// exceeds `vibrato_delay`, caching and returning `sin(past * rate) * depth`.
f32 chs_channel_vibrato(P<void> channel) {
    s32 past = (s32)nm::view::SoundChannelView(channel).frames_played() - (s32)nm::view::SoundChannelView(channel).vibrato_delay();
    if (past <= 0) {
        return 0.0f;
    }
    f32 angle = (f32)past * nm::view::SoundChannelView(channel).vibrato_rate();
    f32 s = native::math_sinf(angle);
    f32 vib = s * nm::view::SoundChannelView(channel).vibrato_depth();
    nm::view::SoundChannelView(channel).vibrato_value() = vib;
    return vib;
}

// func_80037800 (dequeue_thread)
// Unlinks `thread` from a singly linked libultra OSThread queue (next pointer at
// offset 0) if present.
void chs_dequeue_thread(P<s32> queue, s32 thread) {
    P<s32> link = queue;
    s32 cur = *link;
    while (cur != 0) {
        if (cur == thread) {
            *link = *P<s32>((u32)cur);
            return;
        }
        link = P<s32>((u32)cur);
        cur = *link;
    }
}

// func_800DA710 (set_menu_ambience_volume)
// Starts or adjusts the looping menu ambience track (sound 0x400) when `volume != 0`
// (returning 1), or stops it when `volume == 0` (returning -1 if stopped, 0 if idle).
s32 chs_set_menu_ambience_volume(s32 volume) {
    if (volume != 0) {
        if (nm::menu_ambience_handle() < 0) {
            nm::menu_ambience_handle() = native::aud_play_menu_sound(0x400);
        }
        if (volume > 0) {
            nm::menu_ambience_volume() = volume;
        }
        native::aud_set_volume_clamped(nm::menu_ambience_handle(), nm::menu_ambience_volume());
        return 1;
    }
    s32 handle = nm::menu_ambience_handle();
    if (handle >= 0) {
        native::aud_stop_sound(handle);
        nm::menu_ambience_handle() = -1;
        return -1;
    }
    return 0;
}

// func_800DD2C8 (text_fade_step)
// Computes the per-frame alpha fade increment for menu text from the low 3 speed
// bits of `flags` (1: instant 0xFF, 2: base/2, 3: base, 4: base*4, else base*2).
s32 chs_text_fade_step(s32 flags, u32 base) {
    switch (flags & 7) {
        case 1: return 0xFF;
        case 2: return (s32)base / 2;
        case 3: return (s32)base;
        case 4: return (s32)(base * 4u);
        default: return (s32)(base * 2u);
    }
}

// func_800E1768 (count_sprite_cache_entries)
// Scans all 128 sprite cache entries (stride 0x10) and returns the count of
// unassigned file slots (`start == -1` when `which == 0`) or free picture slots (`which != 0`).
s32 chs_count_sprite_cache_entries(s32 which) {
    s32 free_files = 0;
    s32 free_pictures = 0;
    P<void> entry(kAddrSpriteCache);
    for (s32 i = 0; i < 0x80; ++i, entry += 0x10) {
        const nm::view::SpriteCacheEntryView sc(entry);
        if (sc.file() == -1) {
            ++free_files;
        }
        if (static_cast<u32>(P<void>(sc.picture()).a) == 0u) {
            ++free_pictures;
        }
    }
    return (which == 0) ? free_files : free_pictures;
}

// func_800E87E0 (step_fade_toward)
// Moves `screen_fade` toward `target` by up to `step` units, clamping at `target`;
// returns 0 if already at `target` or -1 if the fade value changed this frame.
s32 chs_step_fade_toward(s32 target, s32 step) {
    s32 cur = nm::screen_fade();
    if (cur == target) {
        return 0;
    }
    if (target < cur) {
        s32 next = cur - step;
        nm::screen_fade() = (next < target) ? target : next;
    } else {
        s32 next = cur + step;
        nm::screen_fade() = (next > target) ? target : next;
    }
    return -1;
}

// func_800EDFBC (set_participant_from_chapter_match)
// Saves the active Championship/Story chapter's wrestler (and tag partner when
// in the Tag Team path, `story_championship == 1`) unless suppressed by node or result flags.
void chs_set_participant_from_chapter_match(void) {
    s32 partner = 0;
    P<void> node = nm::ref<P<void>>(nm::addr::story_node_now);
    if ((nm::view::StoryNodeFlagsView(node).flag_c() & 0x10u) || (nm::match_result_bits() & 0xA0000)) {
        return;
    }
    u32 records = nm::addr::story_chapter + 0x3Eu;
    s32 id = static_cast<s32>(native::caa_story_match_role_man(4, (s32)(records + (u32)(nm::story_chapter() * 0xA))));
    if (nm::story_championship() == 1u) {
        partner = nm_arg<s32>(native::caa_story_match_role_man(5, (s32)(records + (u32)(nm::story_chapter() * 0xA))));
    }
    native::save_set_story_participant(id, partner);
}

// func_800EF190 (story_result_screen)
// Ticks Championship mode prize money into `story_money` by $10/frame (playing sound
// 0x41F every other step) or finishes immediately when the player presses A (0x8000).
s32 chs_story_result_screen(void) {
    s32 counted = nm::story_result_money_counted();
    s32 won = nm::story_money_won();
    if (counted == won) {
        return -1;
    }
    if (nm::pad_pressed() & 0x8000u) {
        nm::story_result_money_counted() = won;
        nm::story_money() = nm::story_money() + (won - counted);
        return -1;
    }
    s32 next = counted + 10;
    nm::story_result_money_counted() = next;
    nm::story_money() = nm::story_money() + 10;
    if ((next / 10) & 1) {
        native::aud_play_menu_sound(0x41F);
    }
    return 0;
}

// func_800F0E0C (was_recent_plan)
// Searches up to `count` (clamped to 10) recent AI plan IDs in the active AI
// wrestler's plan history buffer (stride 0x14), returning 1 if `plan` matches else 0.
s32 chs_was_recent_plan(s32 plan, s32 count) {
    s32 entries = (count >= 11) ? 10 : count;
    if (entries <= 0) {
        return 0;
    }
    s32 slot = nm::view::WrestlerView(nm::ai_wrestler_now()).slot();
    u32 base = nm::addr::ai_plan_history + (u32)(slot * 0x14);
    for (s32 i = 0; i < entries; ++i) {
        if (*P<s16>(base + (u32)(i * 2)) == plan) {
            return 1;
        }
    }
    return 0;
}

// func_8010B1C8 (first_pick_of_team)
// Returns the first entrant pick index of `pick`'s team on superstar select
// (0/5 in 5-on-5 context 0xE, even pairs in tag matches, or team-split in special modes).
s32 chs_first_pick_of_team(s32 pick) {
    if (native::ovl_menu_context() == 0xE) {
        return (pick >= 5) ? 5 : 0;
    }
    s32 mt = nm::match_type();
    if (mt & 2) {
        return pick & ~1;
    }
    if ((mt & 0x10000) && nm::mode_number() >= 5) {
        return native::gta_split_entrant_by_team(pick) & 0xFF;
    }
    return pick;
}

// func_80112F1C (reign_number_text)
// Allocates or retrieves a cached menu text texture for championship reign number `n`,
// returning empty text for 0 (or cache failure) and dashes text for 100 or higher.
s32 chs_reign_number_text(s32 n) {
    if (n == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (n >= 0x64) {
        return (s32)nm::addr::reign_number_dashes_text;
    }
    s32 rec = native::gta_make_text_texture(n | 0x10000, 0x10);
    if (rec == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::core_write_reign_number_text(rec, n);
    }
    return rec;
}

// func_8011449C (height_weight_page_leave)
// Dispatches exit animations/commands for all CAW height/weight editor page
// widgets and returns the final widget command result.
s32 chs_height_weight_page_leave(void) {
    native::gwm_menu_widget_command(1, 6, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(1, 7, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(1, 0x1C, 0xF, 5, 0, 3);
    native::gwm_menu_widget_command(1, 0x22, 0, 0x80, 0, 3);
    native::gwm_menu_widget_command(1, 0x28, 0x12, 5, 0, 0);
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 0x29, 0x12, 5, 0, 0));
}

// func_80135168 (swap_superstar_records)
// Swaps all four 0x4E-byte costume appearance records and the 0xD8-byte moveset
// record between roster entries `first` and `second` using temporary stack buffers.
void chs_swap_superstar_records(s32 first, s32 second) {
    u8 rec_tmp[0x4E];
    u8 mv_tmp[0xD8];
    for (s32 i = 0; i < 4; ++i) {
        u32 r1 = static_cast<u32>(native::mn_superstar_roster_record(first, i));
        for (u32 b = 0; b < 0x4Eu; ++b) rec_tmp[b] = *P<u8>(r1 + b);
        s32 r2 = native::mn_superstar_roster_record(second, i);
        s32 r1_dst = native::mn_superstar_roster_record(first, i);
        native::mem_copy_memory(r2, r1_dst, 0x4E);
        u32 r2_dst = static_cast<u32>(native::mn_superstar_roster_record(second, i));
        for (u32 b = 0; b < 0x4Eu; ++b) *P<u8>(r2_dst + b) = rec_tmp[b];
    }
    u32 m1 = static_cast<u32>(native::wh_superstar_moveset(first));
    for (u32 b = 0; b < 0xD8u; ++b) mv_tmp[b] = *P<u8>(m1 + b);
    s32 m2 = native::wh_superstar_moveset(second);
    s32 m1_dst = native::wh_superstar_moveset(first);
    native::mem_copy_memory(m2, m1_dst, 0xD8);
    u32 m2_dst = static_cast<u32>(native::wh_superstar_moveset(second));
    for (u32 b = 0; b < 0xD8u; ++b) *P<u8>(m2_dst + b) = mv_tmp[b];
}

// func_801356A4 (step_timed_slide)
// Advances a wrestler's timed slide by one frame—translating `wrestler` (and optional
// paired `other`) by the delta at +0x288 and applying `slide_turn`—returning 1 when done.
s32 chs_step_timed_slide(P<void> wrestler, s32 other) {
    if (nm::view::WrestlerView(wrestler).slide_steps() > 0) {
        s32 vec = (s32)(wrestler + 0x288).a;
        native::qcs_move_wrestler_by((s32)wrestler.a, vec);
        if (other != 0) {
            native::qcs_move_wrestler_by(other, vec);
        }
        nm::view::WrestlerView(wrestler).facing() = native::math_add_angles(nm::view::WrestlerView(wrestler).facing(), nm::view::WrestlerView(wrestler).slide_turn());
    }
    s16 left = (s16)((u16)static_cast<u16>(nm::view::WrestlerView(wrestler).slide_steps()) - 1u);
    nm::view::WrestlerView(wrestler).slide_steps() = left;
    return (left <= 0) ? 1 : 0;
}

// func_80138D40 (retarget_from_paired_man)
// Updates `wrestler`'s target slot from their paired wrestler (`partner_slot_c`)
// during double-team/grapple states (indirect via target's partner or direct copy).
void chs_retarget_from_paired_man(P<void> wrestler) {
    s32 other_slot = nm::view::WrestlerView(wrestler).partner_slot_c();
    if (nm::view::WrestlerView(wrestler).slot() == other_slot) {
        return;
    }
    u32 other_base = kAddrWrestlers + (u32)(other_slot * 0x358);
    s32 other_state = nm::view::WrestlerView(other_base).state();
    switch (other_state) {
        case 0x44:
        case 0x48:
        case 0x4A:
        case 0x7F:
        case 0x81: {
            s32 target = nm::view::WrestlerView(other_base).target_slot();
            nm::view::WrestlerView(wrestler).target_slot() = nm::view::WrestlerView(kAddrWrestlers + (u32)(target * 0x358)).partner_slot_c();
            break;
        }
        case 0x45:
        case 0x49:
        case 0x4B:
        case 0x80:
        case 0x82:
            nm::view::WrestlerView(wrestler).target_slot() = nm::view::WrestlerView(other_base).target_slot();
            break;
        default:
            break;
    }
}

// func_80007FF8 (skip_text_line)
// Advances past the current line in a null-terminated menu text string, returning
// the pointer right after the next newline (0x0A) or at the null terminator.
P<u8> chs_skip_text_line(P<u8> text) {
    P<u8> p = text;
    while (*p != 0) {
        if (*p == 0x0Au) {
            return p + 1;
        }
        p += native::gta_character_size(P<u8>((s32)p.a));
    }
    return p;
}

// func_800088D4 (escape_name_width)
// Computes the rendered pixel width in `style` of the superstar short name
// referenced by an inline menu text escape code.
s32 chs_escape_name_width(s32 escape, s32 style) {
    s32 id = native::sls_escape_name_superstar(escape);
    s32 costume = native::sls_escape_name_costume(escape);
    s32 name = native::menu_superstar_short_name(id, costume);
    s32 width = 0;
    while (*P<u8>((u32)name) != 0) {
        width += native::agm_character_pixel_width(name, style);
        name += native::gta_character_size(name);
    }
    return width;
}

// func_80012994 (start_animation_stream)
// Initializes streaming animation `file` for actor `slot` at `start_frame` (0x62 bytes
// per frame pair after a 4-byte header), releasing rope holds on file change and syncing the read.
void chs_start_animation_stream(s32 slot, s32 file, s32 start_frame) {
    s32 s = (s32)(s16)slot;
    u32 off = (u32)(s * 0xC0);
    if ((s16)file != *P<s16>(nm::addr::animation_stream_file + off)) {
        native::phys_release_slot_rope_holds(s);
    }
    const u32 file_u = static_cast<u32>(file & 0xFFFF);
    u32 rom_start = 0u, file_size = 0u;
    const auto hk = native::hiac_anim_slot_kind(s);
    if (native::hiac_anim_matches_carrier(hk, file_u)) {
        rom_start = native::hiac_anim_ensure_rom(hk, &file_size);
    }
    if (rom_start == 0u || file_size <= 4u) {
        const nm::FileInfo fi = native::files_info_native(file_u);
        rom_start = static_cast<u32>(fi.rom_start);
        file_size = static_cast<u32>(fi.size);
    }
    s32 start_off = ((s32)(s16)start_frame >> 1) * 0x62;
    *P<s32>(nm::addr::anim_stream_read_pos + off) = static_cast<s32>(rom_start) + 4 + start_off;
    *P<s32>(nm::addr::anim_stream_bytes_left + off) = static_cast<s32>(file_size) - (start_off + 4);
    native::movex_anim_stream(s, 1);
    *P<s16>(nm::addr::anim_stream_value_6 + off) = -1;
    *P<s16>(nm::addr::animation_stream_file + off) = (s16)file;
    native::wrs_wait_animation_stream_read(s);
}

// func_8002F590 (voice_check_result)
// Polls the N64 Voice Recognition Unit (VRU) for a completed command: returns 0xF
// if busy or error bit 0x40 is set, updates handle ID bits 0..2, or returns status byte << 8.
s32 chs_voice_check_result(P<void> handle, s32 status_out) {
    s32 status = static_cast<s32>(native::caa_voice_get_status(nm::view::OSPfsView(handle).status(), static_cast<s32>(P<void>(nm::view::OSPfsView(handle).queue()).a), status_out));
    if (status != 0) {
        return status;
    }
    if (*P<u8>((u32)status_out) & 1u) {
        return 0xF;
    }
    u8 bytes[2]{};
    status = static_cast<s32>(native::gam_voice_cont_read2_host(nm::view::OSPfsView(handle).status(), static_cast<s32>(P<void>(nm::view::OSPfsView(handle).queue()).a), 0, bytes));
    if (status != 0) {
        return status;
    }
    u8 b0 = bytes[0];
    nm::view::OSPfsView(handle).id() = (s8)(b0 & 7u);
    if (b0 & 0x40u) {
        return 0xF;
    }
    return (s32)bytes[1] << 8;
}

// func_800DB560 (draw_translucent_box)
// Appends 6 F3DEX2 GBI commands (0x30 bytes) to `*display_list` to draw a 50%
// translucent black rectangle over [left, top, right, bottom] with pipe sync.
void chs_draw_translucent_box_dl(u32& dl, s32 left, s32 top, s32 right, s32 bottom) {
    P<void> g(dl);
    // G_SETPRIMCOLOR (RGBA 0,0,0,0x80), G_RM_XLU_SURF, G_CC_PRIMITIVE, G_TT_NONE.
    nm::view::GfxView(g)[0].w0() = (s32)0xFA000000u;
    nm::view::GfxView(g)[0].w1() = 0x80;
    nm::view::GfxView(g)[1].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(g)[1].w1() = 0x00504240;
    nm::view::GfxView(g)[2].w0() = (s32)0xFCFFFFFFu;
    nm::view::GfxView(g)[2].w1() = (s32)0xFFFDF6FBu;
    nm::view::GfxView(g)[3].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(g)[3].w1() = 0;
    // G_FILLRECT (10.2 fixed-point coords) followed by G_RDPPIPESYNC.
    nm::view::GfxView(g)[4].w0() = (s32)((((u32)right & 0x3FFu) << 14) | (((u32)bottom & 0x3FFu) << 2) | 0xF6000000u);
    nm::view::GfxView(g)[4].w1() = (s32)((((u32)left & 0x3FFu) << 14) | (((u32)top & 0x3FFu) << 2));
    nm::view::GfxView(g)[5].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g)[5].w1() = 0;
    dl = g.a + 0x30u;
}

void chs_draw_translucent_box(P<P<s32>> display_list, s32 left, s32 top, s32 right, s32 bottom) {
    u32 dl = *P<u32>(display_list.a);
    chs_draw_translucent_box_dl(dl, left, top, right, bottom);
    *P<u32>(display_list.a) = dl;
}

// func_800DFE38 (hide_player_huds)
// Hides all five HUD draw objects (special quad, panel, name plate, spirit bar,
// and marker) for each active player slot (0..ctx->r28-1, stride 0xDC) via flag 0x80.
void chs_hide_player_huds(void) {
    u32 count = (u32)nm_slot_count();
    u32 i = 0;
    u32 offset = 0;
    do {
        P<s32> special = *P<P<s32>>(nm::addr::hud_special_quad_object + offset);
        *special = *special | 0x80;
        P<s32> panel = *P<P<s32>>(nm::addr::player_hud_panel_draw_objects + offset);
        *panel = *panel | 0x80;
        P<s32> plate = *P<P<s32>>(nm::addr::player_hud_name_plate_draw_objects + offset);
        *plate = *plate | 0x80;
        P<s32> spirit = *P<P<s32>>(nm::addr::player_hud_spirit_bar_draw_objects + offset);
        *spirit = *spirit | 0x80;
        P<s32> marker = *P<P<s32>>(nm::addr::player_hud_marker_objects + offset);
        *marker = *marker | 0x80;
        ++i;
        offset += 0xDCu;
    } while (i < count);
}

// func_800E0890 (load_menu_picture_texture)
// Resolves a menu text picture's pixel and palette buffers and appends wrapped
// color-index (4-bit or 8-bit) texture block load commands to `*display_list`.
s32 chs_load_menu_picture_texture_dl(u32& dl, s32 text, s32 wrap_s, s32 wrap_t, s32 mask_s, s32 mask_t) {
    const nm::PictureData pd = native::menu_text_picture_data_native(text);
    if (pd.picture == 0) {
        return 0;
    }
    native::htm_load_ci_texture_block_wrapped_dl(
        dl,
        (nm::view::PictureFileView(pd.picture).bits() == 8u) ? 1 : 0,
        (s32)nm::view::PictureFileView(pd.picture).width(),
        (s32)nm::view::PictureFileView(pd.picture).height(),
        pd.pixels,
        pd.palette,
        wrap_s,
        wrap_t,
        mask_s,
        mask_t);
    return pd.picture;
}

s32 chs_load_menu_picture_texture(P<s32> display_list, s32 text, s32 wrap_s, s32 wrap_t, s32 mask_s, s32 mask_t) {
    u32 dl = static_cast<u32>(*display_list);
    s32 pic = chs_load_menu_picture_texture_dl(dl, text, wrap_s, wrap_t, mask_s, mask_t);
    if (pic != 0) {
        *display_list = static_cast<s32>(dl);
    }
    return pic;
}

} // namespace native
