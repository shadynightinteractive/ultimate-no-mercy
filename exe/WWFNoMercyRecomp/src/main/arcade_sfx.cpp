// arcade_sfx.cpp -- Phase 6: Native 48 kHz Polyphonic Host SFX Replacement & Spatial Stereo Mixer.
//
// Breaks the N64 16-voice / 16-22 kHz ADPCM SFX ceiling:
//   - Lazy-scans <program>/sfx/, <program>/content/sfx/, and optional WCW_SFX_DIR for .wav / .ogg files
//     named by N64 sound ID in hex (e.g. "26.wav", "0026.wav", "0x26.ogg") or listed in manifest.json.
//   - Decodes WAV (PCM 16/24-bit and IEEE 32-bit float, mono/stereo) and Ogg Vorbis (via c2_vorbis)
//     once on first trigger into cached stereo/mono float PCM buffers.
//   - Mixes up to 64 simultaneous voices with constant-power stereo panning, linear resampling to the
//     output sample rate, smooth click-free fade-out on stop, and soft clipping protection.
#include "arcade_sfx.h"
#include "arcade_host.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "json/json.hpp"
#include "ogg/ogg.h"
#include "vorbis/codec.h"

namespace {

constexpr int MAX_VOICES = 64;
constexpr float kPiHalf = 1.5707963267948966f;

struct SfxClip {
    uint32_t sample_rate = 48000;
    uint32_t channels = 1;           // 1 (mono) or 2 (interleaved stereo)
    std::vector<float> pcm;          // normalized [-1, +1]
    uint32_t frame_count() const { return channels ? uint32_t(pcm.size() / channels) : 0u; }
};

struct SfxVoice {
    bool active = false;
    uint32_t generation = 0;
    int32_t sound_id = -1;
    std::shared_ptr<SfxClip> clip;
    double pos = 0.0;                // fractional source frame cursor
    float gain_l = 0.0f;
    float gain_r = 0.0f;
    float fade = 1.0f;
    float fade_step = 0.0f;          // per output sample fade-out decrement when stopping
    uint64_t age = 0;
};

struct SfxEngine {
    std::mutex mtx;
    bool scanned = false;
    bool enabled = false;
    std::atomic<bool> stereo_pan{ true };
    std::unordered_map<int32_t, std::filesystem::path> id_to_path;
    std::unordered_map<int32_t, std::shared_ptr<SfxClip>> cache;
    std::unordered_map<int32_t, uint64_t> cache_last_use;
    size_t cache_bytes = 0;
    uint64_t cache_seq = 0;
    SfxVoice voices[MAX_VOICES]{};
    uint32_t next_gen = 1;
    uint64_t tick_seq = 0;
    uint64_t total_triggered = 0;
};

SfxEngine& engine() {
    static SfxEngine e;
    return e;
}

std::string to_lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// Parse hex sound ID from stem like "26", "0026", "0x26", "sfx_0x26" (returns -1 if not an ID).
int32_t parse_sound_id_stem(const std::string& stem_raw) {
    std::string s = to_lower(stem_raw);
    if (s.rfind("sfx_", 0) == 0) s = s.substr(4);
    if (s.rfind("0x", 0) == 0) s = s.substr(2);
    if (s.empty() || s.size() > 6) return -1;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return -1;
    }
    char* endp = nullptr;
    unsigned long val = std::strtoul(s.c_str(), &endp, 16);
    if (!endp || *endp != '\0' || val > 0xFFFFul) return -1;
    return static_cast<int32_t>(val);
}

void scan_dir(SfxEngine& e, const std::filesystem::path& dir, bool overwrite) {
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;

    // Optional manifest.json mapping hex ID strings -> filenames
    const auto manifest = dir / "manifest.json";
    if (std::filesystem::is_regular_file(manifest, ec)) {
        std::ifstream mf(manifest);
        const auto j = mf.good() ? nlohmann::json::parse(mf, nullptr, false) : nlohmann::json();
        if (j.is_object()) {
            for (auto it = j.begin(); it != j.end(); ++it) {
                if (!it.value().is_string()) continue;
                const int32_t id = parse_sound_id_stem(it.key());
                if (id < 0) continue;
                const auto p = dir / it.value().get<std::string>();
                if (std::filesystem::is_regular_file(p, ec)) {
                    if (overwrite || !e.id_to_path.count(id)) e.id_to_path[id] = p;
                }
            }
        }
    }

    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::string ext = to_lower(entry.path().extension().string());
        if (ext != ".wav" && ext != ".ogg") continue;
        const int32_t id = parse_sound_id_stem(entry.path().stem().string());
        if (id < 0) continue;
        if (overwrite || !e.id_to_path.count(id)) {
            e.id_to_path[id] = entry.path();
        }
    }
}

void ensure_scanned_locked(SfxEngine& e) {
    if (e.scanned) return;
    e.scanned = true;
    if (const char* env_off = std::getenv("WCW_SFX"); env_off && env_off[0] == '0' && env_off[1] == '\0') {
        e.enabled = false;
        return;
    }
    const std::filesystem::path root = arcade::program_folder();
    scan_dir(e, root / "content" / "sfx", false);
    scan_dir(e, root / "sfx", true);
    if (const char* env_dir = std::getenv("WCW_SFX_DIR"); env_dir && env_dir[0]) {
        scan_dir(e, std::filesystem::path(env_dir), true);
    }
    if (!e.id_to_path.empty()) {
        std::fprintf(stderr, "[sfx] indexed %zu native host SFX override(s)\n", e.id_to_path.size());
        std::fflush(stderr);
    }
}

uint16_t rd_u16le(const uint8_t* p) { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); }
uint32_t rd_u32le(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

std::shared_ptr<SfxClip> decode_wav(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return nullptr;
    const std::streamoff sz = f.tellg();
    if (sz < 44 || sz > 32 * 1024 * 1024) return nullptr;
    std::vector<uint8_t> raw(static_cast<size_t>(sz));
    f.seekg(0);
    if (!f.read(reinterpret_cast<char*>(raw.data()), sz)) return nullptr;
    if (std::memcmp(raw.data(), "RIFF", 4) != 0 || std::memcmp(raw.data() + 8, "WAVE", 4) != 0) return nullptr;

    uint16_t fmt_tag = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    const uint8_t* data_ptr = nullptr;
    uint32_t data_sz = 0;

    size_t off = 12;
    while (off + 8 <= raw.size()) {
        const uint32_t csz = rd_u32le(raw.data() + off + 4);
        const size_t body = off + 8;
        if (body + csz > raw.size()) break;
        if (std::memcmp(raw.data() + off, "fmt ", 4) == 0 && csz >= 16) {
            fmt_tag = rd_u16le(raw.data() + body + 0);
            channels = rd_u16le(raw.data() + body + 2);
            rate = rd_u32le(raw.data() + body + 4);
            bits = rd_u16le(raw.data() + body + 14);
            if (fmt_tag == 0xFFFE && csz >= 40) {
                fmt_tag = rd_u16le(raw.data() + body + 24);
            }
        } else if (std::memcmp(raw.data() + off, "data", 4) == 0) {
            data_ptr = raw.data() + body;
            data_sz = csz;
        }
        off = body + csz + (csz & 1u);
    }
    if (!data_ptr || data_sz == 0 || rate < 4000 || rate > 192000 || (channels != 1 && channels != 2)) return nullptr;

    auto clip = std::make_shared<SfxClip>();
    clip->sample_rate = rate;
    clip->channels = channels;

    if (fmt_tag == 1 && bits == 16) {
        const size_t n = data_sz / 2;
        clip->pcm.resize(n);
        for (size_t i = 0; i < n; ++i) {
            const int16_t s = static_cast<int16_t>(rd_u16le(data_ptr + i * 2));
            clip->pcm[i] = float(s) / 32768.0f;
        }
        return clip;
    }
    if (fmt_tag == 1 && bits == 24) {
        const size_t n = data_sz / 3;
        clip->pcm.resize(n);
        for (size_t i = 0; i < n; ++i) {
            int32_t v = int32_t(data_ptr[i * 3]) | (int32_t(data_ptr[i * 3 + 1]) << 8) | (int32_t(data_ptr[i * 3 + 2]) << 16);
            if (v & 0x800000) v |= ~0xFFFFFF;
            clip->pcm[i] = float(v) / 8388608.0f;
        }
        return clip;
    }
    if (fmt_tag == 3 && bits == 32) {
        const size_t n = data_sz / 4;
        clip->pcm.resize(n);
        std::memcpy(clip->pcm.data(), data_ptr, n * sizeof(float));
        return clip;
    }
    return nullptr;
}

std::shared_ptr<SfxClip> decode_ogg(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return nullptr;
    const std::streamoff sz = f.tellg();
    if (sz < 32 || sz > 32 * 1024 * 1024) return nullptr;
    std::vector<uint8_t> raw(static_cast<size_t>(sz));
    f.seekg(0);
    if (!f.read(reinterpret_cast<char*>(raw.data()), sz)) return nullptr;

    ogg_sync_state oy;
    ogg_sync_init(&oy);
    char* obuf = ogg_sync_buffer(&oy, static_cast<long>(raw.size()));
    std::memcpy(obuf, raw.data(), raw.size());
    ogg_sync_wrote(&oy, static_cast<long>(raw.size()));

    ogg_page og;
    if (ogg_sync_pageout(&oy, &og) != 1) { ogg_sync_clear(&oy); return nullptr; }

    ogg_stream_state os;
    ogg_stream_init(&os, ogg_page_serialno(&og));
    vorbis_info vi;
    vorbis_comment vc;
    vorbis_info_init(&vi);
    vorbis_comment_init(&vc);

    ogg_packet op;
    if (ogg_stream_pagein(&os, &og) < 0 || ogg_stream_packetout(&os, &op) != 1 ||
        vorbis_synthesis_headerin(&vi, &vc, &op) < 0) {
        ogg_stream_clear(&os); vorbis_comment_clear(&vc); vorbis_info_clear(&vi); ogg_sync_clear(&oy);
        return nullptr;
    }

    // Read remaining 2 Vorbis header packets (comment + codebook).
    int headers = 1;
    while (headers < 3) {
        int res = ogg_stream_packetout(&os, &op);
        if (res == 1) {
            if (vorbis_synthesis_headerin(&vi, &vc, &op) < 0) { headers = -1; break; }
            ++headers;
            continue;
        }
        if (ogg_sync_pageout(&oy, &og) != 1) break;
        ogg_stream_pagein(&os, &og);
    }
    if (headers != 3 || vi.rate < 4000 || vi.rate > 192000 || (vi.channels != 1 && vi.channels != 2)) {
        ogg_stream_clear(&os); vorbis_comment_clear(&vc); vorbis_info_clear(&vi); ogg_sync_clear(&oy);
        return nullptr;
    }

    auto clip = std::make_shared<SfxClip>();
    clip->sample_rate = static_cast<uint32_t>(vi.rate);
    clip->channels = static_cast<uint32_t>(vi.channels);

    vorbis_dsp_state vd;
    vorbis_block vb;
    if (vorbis_synthesis_init(&vd, &vi) == 0) {
        vorbis_block_init(&vd, &vb);
        auto drain_packets = [&]() {
            while (ogg_stream_packetout(&os, &op) == 1) {
                if (vorbis_synthesis(&vb, &op) == 0) {
                    vorbis_synthesis_blockin(&vd, &vb);
                }
                float** pcm_ch = nullptr;
                int samples = 0;
                while ((samples = vorbis_synthesis_pcmout(&vd, &pcm_ch)) > 0) {
                    const size_t base = clip->pcm.size();
                    clip->pcm.resize(base + size_t(samples) * clip->channels);
                    if (clip->channels == 1) {
                        std::memcpy(clip->pcm.data() + base, pcm_ch[0], size_t(samples) * sizeof(float));
                    } else {
                        for (int i = 0; i < samples; ++i) {
                            clip->pcm[base + size_t(i) * 2 + 0] = pcm_ch[0][i];
                            clip->pcm[base + size_t(i) * 2 + 1] = pcm_ch[1][i];
                        }
                    }
                    vorbis_synthesis_read(&vd, samples);
                    if (clip->pcm.size() > 16u * 1024u * 1024u) return;
                }
            }
        };
        drain_packets();
        while (ogg_sync_pageout(&oy, &og) == 1 && clip->pcm.size() <= 16u * 1024u * 1024u) {
            ogg_stream_pagein(&os, &og);
            drain_packets();
        }
        vorbis_block_clear(&vb);
        vorbis_dsp_clear(&vd);
    }

    ogg_stream_clear(&os);
    vorbis_comment_clear(&vc);
    vorbis_info_clear(&vi);
    ogg_sync_clear(&oy);
    return clip->pcm.empty() ? nullptr : clip;
}

std::shared_ptr<SfxClip> load_clip_locked(SfxEngine& e, int32_t sound_id) {
    constexpr size_t kMaxSfxCacheBytes = 64u << 20;
    auto cit = e.cache.find(sound_id);
    if (cit != e.cache.end()) {
        e.cache_last_use[sound_id] = ++e.cache_seq;
        return cit->second;
    }
    auto pit = e.id_to_path.find(sound_id);
    if (pit == e.id_to_path.end()) return nullptr;
    const std::string ext = to_lower(pit->second.extension().string());
    std::shared_ptr<SfxClip> clip = (ext == ".ogg") ? decode_ogg(pit->second) : decode_wav(pit->second);
    const size_t clip_bytes = clip ? (clip->pcm.size() * sizeof(float)) : 0u;
    while (clip_bytes > 0u && e.cache_bytes + clip_bytes > kMaxSfxCacheBytes && !e.cache.empty()) {
        int32_t victim_id = -1;
        uint64_t oldest = UINT64_MAX;
        for (const auto& kv : e.cache) {
            if (!kv.second) continue;
            const uint64_t lu = e.cache_last_use[kv.first];
            if (lu < oldest) { oldest = lu; victim_id = kv.first; }
        }
        if (victim_id < 0) break;
        const size_t vb = e.cache[victim_id] ? (e.cache[victim_id]->pcm.size() * sizeof(float)) : 0u;
        e.cache_bytes = (e.cache_bytes >= vb) ? (e.cache_bytes - vb) : 0u;
        e.cache.erase(victim_id);
        e.cache_last_use.erase(victim_id);
    }
    e.cache[sound_id] = clip;  // cache nullptr too so broken files aren't retried every hit
    e.cache_last_use[sound_id] = ++e.cache_seq;
    e.cache_bytes += clip_bytes;
    if (clip) {
        std::fprintf(stderr, "[sfx] loaded override 0x%X (%s, %u Hz, %uch, %u frames)\n",
                     unsigned(sound_id), pit->second.filename().string().c_str(),
                     clip->sample_rate, clip->channels, clip->frame_count());
        std::fflush(stderr);
    }
    return clip;
}

int32_t make_handle(int slot, uint32_t gen) {
    return ARCADE_SFX_HANDLE_TAG | ((int32_t(gen & 0x3FFFFu) << 6) | (slot & 0x3F));
}

}  // namespace

int32_t arcade_sfx_try_play(int32_t sound_id, int32_t volume, int32_t pan, int32_t reuse) {
    SfxEngine& e = engine();
    std::lock_guard<std::mutex> lk(e.mtx);
    ensure_scanned_locked(e);
    if (!e.enabled || e.id_to_path.empty()) return 0;
    if (e.id_to_path.find(sound_id) == e.id_to_path.end()) return 0;

    std::shared_ptr<SfxClip> clip = load_clip_locked(e, sound_id);
    if (!clip || clip->frame_count() == 0) return 0;

    int chosen = -1;
    if (reuse) {
        for (int i = 0; i < MAX_VOICES; ++i) {
            if (e.voices[i].active && e.voices[i].sound_id == sound_id) { chosen = i; break; }
        }
    }
    if (chosen < 0) {
        for (int i = 0; i < MAX_VOICES; ++i) {
            if (!e.voices[i].active) { chosen = i; break; }
        }
    }
    if (chosen < 0) {
        // Steal oldest voice when all 64 voices are saturated.
        chosen = 0;
        for (int i = 1; i < MAX_VOICES; ++i) {
            if (e.voices[i].age < e.voices[chosen].age) chosen = i;
        }
    }

    const float vol_f = std::clamp(float(volume) / 128.0f, 0.0f, 1.5f);
    const float pan_t = std::clamp(float(pan) / 255.0f, 0.0f, 1.0f);
    // Constant-power stereo pan law (center 0.5 -> cos(pi/4) = sin(pi/4) = 0.707 * sqrt(2) = 1.0 unity center gain).
    constexpr float kSqrt2 = 1.41421356f;
    const float g_l = vol_f * std::cos(pan_t * kPiHalf) * kSqrt2;
    const float g_r = vol_f * std::sin(pan_t * kPiHalf) * kSqrt2;

    SfxVoice& v = e.voices[chosen];
    v.active = true;
    v.generation = ++e.next_gen;
    v.sound_id = sound_id;
    v.clip = std::move(clip);
    v.pos = 0.0;
    v.gain_l = g_l;
    v.gain_r = g_r;
    v.fade = 1.0f;
    v.fade_step = 0.0f;
    v.age = ++e.tick_seq;
    e.total_triggered++;
    return make_handle(chosen, v.generation);
}

bool arcade_sfx_is_playing(int32_t handle) {
    if (!arcade_sfx_is_handle(handle)) return false;
    const int slot = handle & 0x3F;
    const uint32_t gen = uint32_t((handle >> 6) & 0x3FFFF);
    if (slot < 0 || slot >= MAX_VOICES) return false;
    SfxEngine& e = engine();
    std::lock_guard<std::mutex> lk(e.mtx);
    const SfxVoice& v = e.voices[slot];
    return v.active && (v.generation & 0x3FFFFu) == gen;
}

void arcade_sfx_stop(int32_t handle, int32_t fade_frames) {
    if (!arcade_sfx_is_handle(handle)) return;
    const int slot = handle & 0x3F;
    const uint32_t gen = uint32_t((handle >> 6) & 0x3FFFF);
    if (slot < 0 || slot >= MAX_VOICES) return;
    SfxEngine& e = engine();
    std::lock_guard<std::mutex> lk(e.mtx);
    SfxVoice& v = e.voices[slot];
    if (!v.active || (v.generation & 0x3FFFFu) != gen) return;
    if (fade_frames <= 0) {
        v.active = false;
        v.clip.reset();
    } else {
        v.fade_step = 1.0f / float(std::max(1, fade_frames * 512));
    }
}

void arcade_sfx_stop_all(int32_t fade_frames) {
    SfxEngine& e = engine();
    std::lock_guard<std::mutex> lk(e.mtx);
    for (int i = 0; i < MAX_VOICES; ++i) {
        SfxVoice& v = e.voices[i];
        if (!v.active) continue;
        if (fade_frames <= 0) {
            v.active = false;
            v.clip.reset();
        } else {
            v.fade_step = 1.0f / float(std::max(1, fade_frames * 512));
        }
    }
}

void arcade_sfx_set_enabled(int on) {
    SfxEngine& e = engine();
    std::lock_guard<std::mutex> lk(e.mtx);
    e.enabled = (on != 0);
    if (!e.enabled) {
        for (int i = 0; i < MAX_VOICES; ++i) {
            e.voices[i].active = false;
            e.voices[i].clip.reset();
        }
    }
}

bool arcade_sfx_enabled() {
    SfxEngine& e = engine();
    std::lock_guard<std::mutex> lk(e.mtx);
    return e.enabled;
}

void arcade_sfx_set_stereo_pan(int on) {
    engine().stereo_pan.store(on != 0, std::memory_order_relaxed);
}

bool arcade_sfx_stereo_pan_enabled() {
    return engine().stereo_pan.load(std::memory_order_relaxed);
}

void arcade_sfx_mix(int16_t* buf, size_t frames, uint32_t rate, float main_volume) {
    if (!buf || frames == 0 || rate == 0 || main_volume <= 0.0001f) return;
    SfxEngine& e = engine();
    std::lock_guard<std::mutex> lk(e.mtx);
    if (!e.enabled) return;

    bool any_active = false;
    for (int i = 0; i < MAX_VOICES; ++i) {
        if (e.voices[i].active) { any_active = true; break; }
    }
    if (!any_active) return;

    static std::vector<float> accum;
    accum.assign(frames * 2, 0.0f);

    for (int vi = 0; vi < MAX_VOICES; ++vi) {
        SfxVoice& v = e.voices[vi];
        if (!v.active || !v.clip) continue;
        const SfxClip& c = *v.clip;
        const uint32_t nframes = c.frame_count();
        if (nframes == 0) { v.active = false; v.clip.reset(); continue; }

        const double step = double(c.sample_rate) / double(rate);
        const float gl = v.gain_l * main_volume;
        const float gr = v.gain_r * main_volume;

        for (size_t f = 0; f < frames; ++f) {
            const uint32_t idx = static_cast<uint32_t>(v.pos);
            if (idx >= nframes) {
                v.active = false;
                v.clip.reset();
                break;
            }
            const uint32_t idx1 = (idx + 1u < nframes) ? (idx + 1u) : (nframes - 1u);
            const float frac = static_cast<float>(v.pos - double(idx));
            float sl = 0.0f, sr = 0.0f;
            if (c.channels == 1) {
                const float s = c.pcm[idx] + (c.pcm[idx1] - c.pcm[idx]) * frac;
                sl = s; sr = s;
            } else {
                const float l0 = c.pcm[size_t(idx) * 2 + 0], r0 = c.pcm[size_t(idx) * 2 + 1];
                const float l1 = c.pcm[size_t(idx1) * 2 + 0], r1 = c.pcm[size_t(idx1) * 2 + 1];
                sl = l0 + (l1 - l0) * frac;
                sr = r0 + (r1 - r0) * frac;
            }
            const float env = v.fade;
            accum[f * 2 + 0] += sl * gl * env;
            accum[f * 2 + 1] += sr * gr * env;

            v.pos += step;
            if (v.fade_step > 0.0f) {
                v.fade -= v.fade_step;
                if (v.fade <= 0.0f) {
                    v.active = false;
                    v.clip.reset();
                    break;
                }
            }
        }
    }

    for (size_t i = 0; i < frames * 2; ++i) {
        const float mixed = float(buf[i]) / 32768.0f + accum[i];
        // Soft limiter above 0.92 keeps simultaneous heavy impacts punchy without harsh digital clipping.
        const float clamped = (std::fabs(mixed) > 0.92f) ? std::tanh(mixed) : mixed;
        buf[i] = static_cast<int16_t>(std::clamp(std::lround(clamped * 32767.0f), -32768l, 32767l));
    }
}
