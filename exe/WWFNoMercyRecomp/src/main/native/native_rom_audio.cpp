// native_rom_audio.cpp -- Clean native C++ audio, sound effects, music, reverb,
// audio heap, voice management, and sound script helpers (Batch 63: 50 functions).
// Main groups: sound/music start-stop wrappers gated by the global sound-off flag, queued sound
// commands (start, pause, reverb), sound bank and scheduler setters, audio heap setup and
// allocation, voice list management, and small sound-script opcode handlers.

#include <cstdint>
#include "lift_call.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "../arcade_sfx.h"

void arcade_media_stop_song_override(int fade_ticks);
bool arcade_arenas_no_crowd();

namespace {


// Signed 32-bit read / write of emulated memory at addr.
inline s32 rd_s32(u32 addr) { return static_cast<s32>(nm::ref<s32>(addr)); }
inline void wr_s32(u32 addr, s32 v) { nm::ref<s32>(addr) = v; }

} // namespace

namespace native {

// func_80000E30 (scheduler_audio_queue)
// Returns the address of the scheduler's audio task queue.
s32 aud_scheduler_audio_queue(void) {
    return static_cast<s32>(nm::addr::scheduler_audio_task_queue);
}

// func_80003644 (start_sound_unless_off)
// Starts a sound from the current bank unless sound is globally off; returns the handle (0 if off).
s32 aud_start_sound_unless_off(s32 sound) {
    if (nm::sound_off() != 0) return 0;
    return native::chs_start_sound_from_bank(static_cast<s32>(static_cast<s16>(sound)));
}

// func_8000367C (play_sound)
// Starts a sound effect with volume, pan, reuse and priority (each truncated to 16 bits);
// returns the handle, or 0 when sound is off.
s32 aud_play_sound(s32 sound, s32 volume, s32 pan, s32 reuse, s32 priority) {
    if (nm::sound_off() != 0) return 0;
    const s32 sid = static_cast<s32>(static_cast<s16>(sound));
    // Empty arenas with no audience (e.g. Halftime Heat): suppress the entire crowd sound bank (0x44..0x56 cues/cheers & 0x57 ambient loop).
    if (::arcade_arenas_no_crowd() && sid >= 0x44 && sid <= 0x57) return 0;
    const s32 vol = static_cast<s32>(static_cast<s16>(volume));
    const s32 pn  = static_cast<s32>(static_cast<s16>(pan));
    const s32 reu = static_cast<s32>(static_cast<s16>(reuse));
    if (const s32 host_h = arcade_sfx_try_play(sid, vol, pn, reu)) {
        return host_h;
    }
    return native::sls_start_sound_effect(sid, vol, pn, reu, static_cast<s32>(static_cast<s16>(priority)));
}

// func_800036DC (stop_sound_and_mute)
// Stops every sound, busy-waits until none is still playing, then sets the global sound-off flag.
void aud_stop_sound_and_mute(void) {
    arcade_sfx_stop_all(0);
    native::sls_stop_all_sounds_over(3, 0);
    while (native::qcs_count_playing_sounds(3) != 0) {
    }
    nm::sound_off() = 1;
}

// func_80003734 (sound_is_playing)
// Returns 1 if the sound handle still owns at least one channel, else 0.
s32 aud_sound_is_playing(s32 handle) {
    if (arcade_sfx_is_handle(handle)) {
        return arcade_sfx_is_playing(handle) ? 1 : 0;
    }
    return (native::gta_sound_channel_count(handle) > 0) ? 1 : 0;
}

// func_80027BEC (queue_sound_start)
// Queues a "start" command (opcode 1) for the given sound handle.
void aud_queue_sound_start(s32 handle) {
    native::gta_queue_sound_command_native(1, handle);
}

// func_80027214 (play_song)
// Starts a song and queues its start command; returns the song's sound handle.
s32 aud_play_song(s32 song) {
    const s32 handle = native::maf_start_song(song);
    aud_queue_sound_start(handle);
    return handle;
}

// func_80003754 (start_music)
// Stops the current music and starts the given song at level 0x80 (song 0 changes nothing).
// Returns the current music handle, or 0 when sound is off.
s32 aud_start_music(s32 song) {
    if (nm::sound_off() != 0) return 0;
    if (song != 0) {
        native::hooks_music_stop(0);
        wr_s32(nm::addr::sound_handle, aud_play_song(song));
        nm::music_level() = 0x80;
    }
    return rd_s32(nm::addr::sound_handle);
}

// func_8000390C (music_is_playing)
// Returns 1 while the music handle still has channels; once it has none, clears the handle and returns 0.
s32 aud_music_is_playing(void) {
    const s32 count = native::gta_sound_channel_count(rd_s32(nm::addr::sound_handle));
    if (count == 0) {
        wr_s32(nm::addr::sound_handle, 0);
        return 0;
    }
    return 1;
}

// func_800039B0 (music_level)
// Returns the current music level.
s32 aud_music_level(void) {
    return static_cast<s32>(nm::music_level());
}

// func_800173C0 (play_menu_sound)
// Plays a menu sound at centre pan and volume 0x80. Ids 0x401-0x42C are remapped through the
// menu sound table; ids outside 0..0xB4 after mapping are ignored (returns 0).
s32 aud_play_menu_sound(s32 sound) {
    s16 sid;
    if (static_cast<u32>((sound - 0x401) & 0xFFFF) < 0x2Cu) {
        sid = static_cast<s16>(*P<u16>(nm::addr::menu_sound_map_base +
              static_cast<u32>(static_cast<s32>(static_cast<s16>(sound)) * 2)));
    } else {
        sid = static_cast<s16>(sound);
    }
    if (sid >= 0 && sid < 0xB5) {
        return aud_play_sound(static_cast<s32>(sid), 0x80, 0x80, 1, -1);
    }
    return 0;
}

// func_80017444 (stop_sound)
// Stops the given sound over a short fade if it is still playing.
void aud_stop_sound(s32 handle) {
    if (arcade_sfx_is_handle(handle)) {
        arcade_sfx_stop(handle, 2);
        return;
    }
    if ((aud_sound_is_playing(handle) << 16) != 0) {
        native::brc_stop_sound_over(handle, 2);
    }
}

// func_8001747C (fade_out_all_sounds)
// Fades out all sounds.
void aud_fade_out_all_sounds(void) {
    ::arcade_media_stop_song_override(4);
    arcade_sfx_stop_all(4);
    native::sls_stop_all_sounds_over(1, 4);
}

// func_800181F4 (music_volume_for_option)
// Looks up the music volume level for the current music-volume option setting.
s32 aud_music_volume_for_option(void) {
    const u8 opt = nm::music_volume_option();
    return static_cast<s32>(*P<s16>(nm::addr::music_volume_levels + static_cast<u32>(opt) * 2u));
}

// func_800271E8 (set_sound_levels)
// Sets master sound level 1 and/or 2, selected by bits 0 and 1 of which.
void aud_set_sound_levels(s32 which, s32 level) {
    if ((which & 1) != 0) nm::sound_master_level_1() = static_cast<s16>(level);
    if ((which & 2) != 0) nm::sound_master_level_2() = static_cast<s16>(level);
}

// func_80027BC8 (queue_sound_pause)
// Queues a "pause" command (opcode 0) for the given sound handle.
s32 aud_queue_sound_pause(s32 handle) {
    return native::gta_queue_sound_command_native(0, handle);
}

// func_80027C14 (queue_reverb_change)
// Remembers the reverb preset and queues a reverb-change command (opcode 2) for it.
s32 aud_queue_reverb_change(s32 preset) {
    wr_s32(nm::addr::remembered_reverb_preset, preset);
    return native::gta_queue_sound_command_native(2, preset);
}

// func_80027D2C (set_default_sound_bank)
// Sets the default sound bank.
void aud_set_default_sound_bank(s32 bank) {
    wr_s32(nm::addr::default_sound_bank, bank);
}

// func_80027D38 (set_next_sound_bank)
// Sets the sound bank to use next.
void aud_set_next_sound_bank(s32 bank) {
    wr_s32(nm::addr::next_sound_bank, bank);
}

// func_80027D44 (default_sound_bank)
// Returns the default sound bank.
s32 aud_default_sound_bank(void) {
    return rd_s32(nm::addr::default_sound_bank);
}

// func_80027D60 (set_audio_scheduler_hooks)
// Stores the audio scheduler hook table pointer.
void aud_set_scheduler_hooks(s32 hooks) {
    wr_s32(nm::addr::audio_scheduler_hooks, hooks);
}

// func_80027E48 (set_sound_event_callback)
// Stores the sound event callback pointer.
void aud_set_event_callback(s32 callback) {
    wr_s32(nm::addr::sound_event_callback, callback);
}

// func_8002B78C (audio_alloc)
// Allocates size bytes from the audio heap.
s32 aud_alloc(s32 size) {
    return nm_arg<s32>(native::mem_al_heap_alloc(P<void>(nm::addr::audio_heap_record), 1, size));
}

// func_80027E54 (allocate_sound_command_ring)
// Allocates the sound command ring (8 bytes per entry, count clamped to 64..1024) and resets
// its read and write positions.
void aud_allocate_command_ring(s32 count) {
    s32 n = count;
    if (n < 0x40) n = 0x40;
    else if (n > 0x400) n = 0x400;
    wr_s32(nm::addr::sound_command_ring, aud_alloc(n * 8));
    wr_s32(nm::addr::sound_command_ring_size, n);
    wr_s32(nm::addr::sound_command_write, 0);
    wr_s32(nm::addr::sound_command_read, 0);
}

// func_8002880C (start_channel_voice)
// Starts the synth voice for a sound channel on its pending wave table, stopping the voice
// first if it was already playing, then clears the pending wave table.
void aud_start_channel_voice(P<void> channel, s32 index) {
    if (nm::view::SoundChannelView(channel).voice_playing() != 0u) {
        native::gta_n_al_syn_stop_voice(P<void>(rd_s32(nm::addr::sound_voices) + index * 0x1C));
    }
    nm::view::SoundChannelView(channel).voice_playing() = 1u;
    const s32 wt = nm::view::SoundChannelView(channel).wave_table();
    native::tfs_n_al_syn_start_voice(P<void>(rd_s32(nm::addr::sound_voices) + index * 0x1C), wt);
    nm::view::SoundChannelView(channel).wave_table() = 0;
}

// func_800293DC (sound_script_random)
// Advances the sound-script shift-register random state by 8 bits and returns a value scaled by range.
s32 aud_script_random(s32 range) {
    s32 st = rd_s32(nm::addr::sound_random_state);
    for (s32 i = 0; i < 8; ++i) {
        const s32 bits = st & 0x48000000;
        st = st * 2;
        if (bits == 0x48000000 || bits == 0x08000000) {
            st |= 1;
        }
    }
    wr_s32(nm::addr::sound_random_state, st);
    return LIFT_TRUNC_W_S(static_cast<f32>(range) * ((static_cast<f32>(st) / 65536.0f) / 65536.0f));
}

// func_80029C70 (change_sound_flags)
// For every channel owned by handle: flags = (flags & keep) | set_bits.
void aud_change_sound_flags(s32 handle, s32 keep, s32 set_bits) {
    const s32 count = rd_s32(nm::addr::sound_channel_count);
    u32 ch = static_cast<u32>(static_cast<s32>(nm::sound_channels()));
    for (s32 i = 0; i < count; ++i) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            nm::view::SoundChannelView(ch).flags() = (nm::view::SoundChannelView(ch).flags() & keep) | set_bits;
        }
        ch += 0x13Cu;
    }
}

// func_80029CC4 (set_mono_sound)
// Sets the mono-output flag.
void aud_set_mono_sound(s32 mono) {
    wr_s32(nm::addr::sound_mono, mono);
}

// func_8002A13C (script_envelope_hold_on)
// Script opcode: turn the channel's envelope hold on; returns the unchanged script pointer.
s32 aud_script_envelope_hold_on(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).envelope_hold() = 1;
    return script;
}

// func_8002A14C (script_envelope_hold_off)
// Script opcode: turn the channel's envelope hold off; returns the unchanged script pointer.
s32 aud_script_envelope_hold_off(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).envelope_hold() = 0;
    return script;
}

// func_8002A334 (script_set_reverb_amount)
// Script opcode: read one byte as the channel's reverb amount; returns the script pointer past it.
P<void> aud_script_set_reverb_amount(P<void> channel, P<u8> script) {
    nm::view::SoundChannelView(channel.a).script_reverb() = *script;
    return P<void>(script.a + 1u);
}

// func_8002AE10 (select_reverb_preset)
// Loads the given reverb preset's parameters and applies them to the main bus effect.
// Returns 1 if the preset index is out of range, 0 on success.
s32 aud_select_reverb_preset(s32 preset) {
    if (preset >= rd_s32(nm::addr::reverb_preset_count)) return 1;
    native::gea_load_reverb_params(P<void>(rd_s32(nm::addr::value_pointer_list + static_cast<u32>(preset * 4))));
    const u32 main_bus = static_cast<u32>(static_cast<s32>(nm::view::NSynthView(nm::audio_globals()).main_bus()));
    const s32 fx = static_cast<s32>(nm::view::NAuxBusView(main_bus).fx());
    native::sh_al_fx_param(fx, 1, static_cast<s32>(main_bus));
    return 0;
}

// func_8002A560 (script_select_reverb)
// Script opcode: select the reverb preset named by the next byte (only when scripts are
// allowed to change reverb); returns the script pointer past it.
P<void> aud_script_select_reverb(P<u8> script) {
    if (rd_s32(nm::addr::sound_script_reverb_allowed) == 1) {
        aud_select_reverb_preset(static_cast<s32>(*script));
    }
    return P<void>(script.a + 1u);
}

// func_8002AD70 (use_custom_reverb)
// Points a sound driver config at the custom reverb parameter block (effect type 6).
void aud_use_custom_reverb(P<void> config) {
    nm::view::SoundDriverConfigView(config.a).b1c() = 6;
    wr_s32(config.a + 0x20u, static_cast<s32>(nm::addr::custom_reverb_params));
}

// func_8002B0B4 (audio_dma_new)
// Returns the address of the audio DMA callback handed to the synthesizer.
s32 aud_dma_new(void) {
    return static_cast<s32>(nm::addr::fn_aud_dma_callback_b);
}

// func_8002B2D0 (set_audio_scheduler)
// Stores the audio scheduler pointer.
void aud_set_scheduler(s32 scheduler) {
    wr_s32(nm::addr::audio_scheduler, scheduler);
}

// func_80033B50 (start_sound_heap)
// Initializes a heap record: base and current pointers at start rounded up to 16 bytes, then the length, with the last word cleared.
void aud_start_sound_heap(P<void> heap, s32 start, s32 length) {
    const s32 pad = 0x10 - (start & 0xF);
    const s32 base = (pad != 0x10) ? (start + pad) : start;
    wr_s32(heap.a + 0x0u, base);
    wr_s32(heap.a + 0x4u, base);
    wr_s32(heap.a + 0x8u, length);
    wr_s32(heap.a + 0xCu, 0);
}

// func_8002B740 (set_up_audio_heap)
// Zero-fills the audio heap memory and initializes the audio heap record over it.
void aud_set_up_heap(s32 base, s32 size) {
    native::mem_fill_bytes(P<s8>(static_cast<u32>(base)), 0, size);
    aud_start_sound_heap(P<void>(nm::addr::audio_heap_record), base, size);
}

// func_8002B7BC (audio_heap_used)
// Returns the number of bytes allocated from the audio heap so far.
s32 aud_heap_used(void) {
    return rd_s32(nm::addr::audio_heap_current) - rd_s32(nm::addr::audio_heap_record);
}

// func_8002B7D4 (audio_heap)
// Returns the address of the audio heap record.
s32 aud_heap(void) {
    return static_cast<s32>(nm::addr::audio_heap_record);
}

// func_8002B880 (set_audio_frame_sizes)
// Computes the audio frame size in samples (rounded up to a multiple of 184) from the output
// rate and refresh rate, stores the normal/small/large sizes and the extra-sample margin, and
// returns the largest buffer size needed.
s32 aud_set_frame_sizes(s32 fields, s32 rate, u32 refresh, s32 extra_percent) {
    const u32 num = static_cast<u32>(fields * rate) + refresh - 1u;
    const u32 q = (refresh != 0u) ? (num / refresh) : 0u;
    const s32 frame_samples = static_cast<s32>((q / 184u + 1u) * 0xB8u);
    wr_s32(nm::addr::audio_frame_samples, frame_samples);
    wr_s32(nm::addr::audio_frame_samples_small, frame_samples - 0xB8);
    wr_s32(nm::addr::audio_frame_samples_large, frame_samples + 0xB8);
    const u32 extra = static_cast<u32>(frame_samples * extra_percent) / 100u;
    nm::audio_frame_extra_samples() = extra;
    return frame_samples + static_cast<s32>(extra + 0xB8u);
}

// func_8002E6EC (n_free_pvoice)
// Returns a physical voice to the global synth's free list.
void aud_n_free_pvoice(s32 pvoice) {
    native::menu_unlink_from_list(pvoice);
    native::core_al_link(pvoice, P<P<void>>(rd_s32(nm::addr::n_synth) + 0x14));
}

// func_80034134 (free_physical_voice)
// Returns a physical voice to the given synth's free list.
void aud_free_physical_voice(s32 synth, s32 voice) {
    native::menu_unlink_from_list(voice);
    native::core_al_link(voice, P<P<void>>(synth + 0x14));
}

// func_8003D760 (sound_chip_queue_full)
// Returns 1 when the audio interface status register reports its DMA queue is full.
s32 aud_sound_chip_queue_full(void) {
    return (*P<s32>(0xA450000Cu) < 0) ? 1 : 0;
}

// func_800DA6D8 (set_sound_volume_clamped)
// Sets a sound's volume clamped to 0..0x7F; negative handles are ignored.
void aud_set_volume_clamped(s32 handle, s32 volume) {
    if (handle < 0) return;
    s32 clamped = (volume < 0) ? 0 : volume;
    if (clamped > 0x7F) clamped = 0x7F;
    native::chs_set_sound_volume(handle, clamped);
}

// func_800E2338 (rumble_entrant_song)
// Returns the entrance song id for the current Royal Rumble entrant.
s32 aud_rumble_entrant_song(void) {
    return static_cast<s32>(nm::rumble_entrant_song_id());
}

// func_800EE554 (hit_sound_for_record_tail)
// Retired unreachable split fragment (sole caller is native).
s32 aud_hit_sound_for_record_tail(P<void> record) {
    (void)record;
    return 0;
}

// func_80115764 (music_video_page_leave)
// Leaving the music/video page: dismisses widgets 8 and 9 and closes the scroll-list widgets.
void aud_music_video_page_leave(void) {
    native::gwm_menu_widget_command(1, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(1, 9, 0, 0x80, 0, 1);
    native::pmc_close_scroll_list_widgets();
}

// func_801182BC (play_intro_sound)
// Plays an intro menu sound; sounds 0x415 and 0x41F are played at reduced volume (0x50).
void aud_play_intro_sound(s32 sound) {
    const s32 handle = aud_play_menu_sound(static_cast<s32>(static_cast<s16>(sound)));
    if (sound == 0x415 || sound == 0x41F) {
        native::chs_set_sound_volume(handle, 0x50);
    }
}

// func_80118324 (tick_intro_sound)
// Plays the intro tick sound (0x41F) and bumps the tick counter while this entry still has
// ticks left and the elapsed time has passed the next tick.
void aud_tick_intro_sound(s32 entry, s32 now, s32 start) {
    if (now < 0) return;
    const s32 cnt = rd_s32(nm::addr::intro_tick_count);
    const s32 limit = rd_s32(nm::addr::intro_entry_tick_counts + static_cast<u32>(entry * 4)) + start;
    if (cnt < limit && (cnt - start) * 2 < now) {
        aud_play_intro_sound(0x41F);
        wr_s32(nm::addr::intro_tick_count, rd_s32(nm::addr::intro_tick_count) + 1);
    }
}

} // namespace native
