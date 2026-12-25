#pragma once
#include <cstddef>
#include <cstdint>

// Phase 6: Native 48 kHz Polyphonic Host SFX Replacement & Spatial Stereo Mixer.
// Supports drop-in .wav (PCM 16/24/32f) and .ogg (Ogg Vorbis via c2_vorbis) overrides
// in <program>/sfx/ or <program>/content/sfx/ (or WCW_SFX_DIR for QA) named by hex ID
// (e.g. 0x26.wav, 0026.wav, 26.ogg) or mapped via sfx/manifest.json.
// Virtual handles use high tag 0x5F000000u so they never collide with N64 audio handles.

constexpr int32_t ARCADE_SFX_HANDLE_TAG = 0x5F000000;
constexpr int32_t ARCADE_SFX_HANDLE_MASK = 0x7F000000;

inline bool arcade_sfx_is_handle(int32_t handle) {
    return (handle & ARCADE_SFX_HANDLE_MASK) == ARCADE_SFX_HANDLE_TAG;
}

// Attempts to trigger a host WAV/OGG SFX override for N64 sound ID `sound_id`.
// volume: 0..128 (N64 0x80 = full), pan: 0..255 (N64 0x80 = center, 0 = hard left, 255 = hard right).
// Returns a virtual host handle (arcade_sfx_is_handle() == true) if an override exists and started,
// or 0 if no host override exists (caller should fall back to stock N64 ADPCM playback).
int32_t arcade_sfx_try_play(int32_t sound_id, int32_t volume, int32_t pan, int32_t reuse);

// Lifecycle helpers matching N64 aud_sound_is_playing / aud_stop_sound / aud_fade_out_all_sounds.
bool arcade_sfx_is_playing(int32_t handle);
void arcade_sfx_stop(int32_t handle, int32_t fade_frames);
void arcade_sfx_stop_all(int32_t fade_frames);

// Runtime option toggles (wired to F2 Options -> SOUND & FEEL).
void arcade_sfx_set_enabled(int on);
bool arcade_sfx_enabled();
void arcade_sfx_set_stereo_pan(int on);
bool arcade_sfx_stereo_pan_enabled();

// Mixes all active host SFX voices (up to 64 simultaneous voices, resampled cleanly to `rate`)
// directly into the interleaved stereo int16 output buffer in main.cpp queue_samples().
void arcade_sfx_mix(int16_t* buf, size_t frames, uint32_t rate, float main_volume);
