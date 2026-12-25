#pragma once
// n64seq_play.h -- Native N64 libultra ALBankFile ('B1') + ALSeqFile ('S1') Compact MIDI
// synthesizer for extracting authentic in-match BGM tracks from the player's own N64 ROMs
// (WCW vs. nWo: World Tour, Virtual Pro Wrestling 64) on demand.
//
// Uses the project's existing ri::vadpcm_decode() for ADPCM wave samples, parses standard
// N64 SDK ALBankFile / ALInstrument / ALSound / ALWaveTable / ALCMidiHdr structures, and
// mixes polyphonic voices with ADSR envelopes and linear pitch interpolation into mono
// 22050 Hz 16-bit PCM.

#include "ri_vadpcm.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace n64seq {

inline uint16_t be16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}
inline int16_t be16s(const uint8_t* p) {
    return static_cast<int16_t>(be16(p));
}
inline uint32_t be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8)  |
           static_cast<uint32_t>(p[3]);
}
inline int8_t s8(uint8_t b) { return static_cast<int8_t>(b); }

struct WaveData {
    std::vector<int16_t> pcm;
    bool loops = false;
    uint32_t loop_start = 0;
    uint32_t loop_end = 0;
};

struct SoundPatch {
    uint8_t key_min = 0, key_max = 127, key_base = 60;
    uint8_t vel_min = 0, vel_max = 127;
    int8_t detune = 0;
    uint8_t vol = 127;
    uint8_t pan = 64;
    int32_t attack_us = 1000;
    int32_t decay_us = 250000;
    int32_t release_us = 150000;
    uint8_t attack_vol = 127;
    uint8_t decay_vol = 100;
    int wave_idx = -1;
};

struct Instrument {
    uint8_t vol = 127;
    uint8_t pan = 64;
    uint8_t bend_range = 2;
    std::vector<SoundPatch> sounds;
};

struct Bank {
    uint32_t sample_rate = 22050;
    std::vector<Instrument> insts;
    Instrument perc;
    bool has_perc = false;
    std::vector<WaveData> waves;
};

// Parses an N64 libultra ALBankFile ('B1') at rom[ctl_off..] with wave samples at rom[tbl_off..].
inline bool parse_bank(const std::vector<uint8_t>& rom, uint32_t ctl_off, uint32_t tbl_off, Bank& out) {
    out = Bank{};
    if (ctl_off + 16 > rom.size() || tbl_off >= rom.size()) return false;
    if (rom[ctl_off] != 'B' || rom[ctl_off + 1] != '1') return false;
    const uint16_t bank_cnt = be16(&rom[ctl_off + 2]);
    if (bank_cnt == 0) return false;
    const uint32_t boff = be32(&rom[ctl_off + 4]);
    const uint32_t bpos = ctl_off + boff;
    if (bpos + 16 > rom.size()) return false;

    const uint16_t icnt = be16(&rom[bpos + 0]);
    const uint16_t sr = be16(&rom[bpos + 6]);
    const uint32_t perc_off = be32(&rom[bpos + 8]);
    out.sample_rate = (sr >= 8000 && sr <= 48000) ? sr : 22050u;

    std::vector<std::pair<uint32_t, int>> wave_cache;
    auto load_wave = [&](uint32_t woff) -> int {
        if (woff == 0) return -1;
        for (const auto& kv : wave_cache) {
            if (kv.first == woff) return kv.second;
        }
        const uint32_t wp = ctl_off + woff;
        if (wp + 20 > rom.size()) return -1;
        const uint32_t base = be32(&rom[wp + 0]);
        const uint32_t len  = be32(&rom[wp + 4]);
        const uint8_t  type = rom[wp + 8]; // 0 = AL_ADPCM_WAVE, 1 = AL_RAW16_WAVE
        const uint32_t lp_off = be32(&rom[wp + 12]);
        const uint32_t bk_off = be32(&rom[wp + 16]);
        if (len == 0 || static_cast<uint64_t>(tbl_off) + base + len > rom.size()) return -1;

        WaveData wd{};
        if (type == 0) {
            if (bk_off == 0) return -1;
            const uint32_t bp = ctl_off + bk_off;
            if (bp + 8 > rom.size()) return -1;
            const uint32_t order = be32(&rom[bp + 0]);
            const uint32_t npred = be32(&rom[bp + 4]);
            const uint32_t bk_bytes = 8u + order * npred * 16u;
            if (order == 0 || order > 4 || npred == 0 || npred > 16 || bp + bk_bytes > rom.size()) return -1;
            std::vector<uint8_t> data(rom.begin() + tbl_off + base, rom.begin() + tbl_off + base + len);
            std::vector<uint8_t> book(rom.begin() + bp, rom.begin() + bp + bk_bytes);
            const size_t n_samples = (len / 9u) * 16u;
            if (n_samples == 0) return -1;
            wd.pcm = ri::vadpcm_decode(data, book, n_samples);
        } else if (type == 1) {
            const size_t n_samples = len / 2u;
            wd.pcm.resize(n_samples);
            for (size_t i = 0; i < n_samples; ++i) {
                wd.pcm[i] = be16s(&rom[tbl_off + base + i * 2u]);
            }
        } else {
            return -1;
        }
        if (lp_off != 0 && ctl_off + lp_off + 12 <= rom.size()) {
            const uint32_t lp = ctl_off + lp_off;
            const uint32_t ls = be32(&rom[lp + 0]);
            const uint32_t le = be32(&rom[lp + 4]);
            const uint32_t lc = be32(&rom[lp + 8]);
            if (lc != 0 && le > ls && le <= wd.pcm.size()) {
                wd.loops = true;
                wd.loop_start = ls;
                wd.loop_end = le;
            }
        }
        const int idx = static_cast<int>(out.waves.size());
        out.waves.push_back(std::move(wd));
        wave_cache.emplace_back(woff, idx);
        return idx;
    };

    auto parse_inst = [&](uint32_t ioff, Instrument& dst) {
        dst = Instrument{};
        if (ioff == 0) return;
        const uint32_t ip = ctl_off + ioff;
        if (ip + 16 > rom.size()) return;
        dst.vol = rom[ip + 0];
        dst.pan = rom[ip + 1];
        // ALInstrument: +0 vol, +1 pan, +2 prio, +3 flags, +4..+11 trem/vib, +12 s16 bendRange, +14 s16 soundCount, +16 soundArray[]
        const uint16_t bend = be16(&rom[ip + 12]);
        const uint16_t scnt = be16(&rom[ip + 14]);
        dst.bend_range = (bend >= 100 && bend <= 2400) ? static_cast<uint8_t>(bend / 100) : 2u;
        for (uint16_t s = 0; s < scnt; ++s) {
            if (ip + 16u + 4u * s + 4u > rom.size()) break;
            const uint32_t soff = be32(&rom[ip + 16u + 4u * s]);
            if (soff == 0 || ctl_off + soff + 16 > rom.size()) continue;
            const uint32_t sp = ctl_off + soff;
            const uint32_t eoff = be32(&rom[sp + 0]);
            const uint32_t koff = be32(&rom[sp + 4]);
            const uint32_t woff = be32(&rom[sp + 8]);
            SoundPatch patch{};
            patch.pan = rom[sp + 12];
            patch.vol = rom[sp + 13];
            if (eoff != 0 && ctl_off + eoff + 16 <= rom.size()) {
                const uint32_t ep = ctl_off + eoff;
                patch.attack_us  = static_cast<int32_t>(be32(&rom[ep + 0]));
                patch.decay_us   = static_cast<int32_t>(be32(&rom[ep + 4]));
                patch.release_us = static_cast<int32_t>(be32(&rom[ep + 8]));
                patch.attack_vol = rom[ep + 12];
                patch.decay_vol  = rom[ep + 13];
            }
            if (koff != 0 && ctl_off + koff + 6 <= rom.size()) {
                const uint32_t kp = ctl_off + koff;
                patch.vel_min  = rom[kp + 0];
                patch.vel_max  = rom[kp + 1];
                patch.key_min  = rom[kp + 2];
                patch.key_max  = rom[kp + 3];
                patch.key_base = rom[kp + 4];
                patch.detune   = s8(rom[kp + 5]);
            }
            patch.wave_idx = load_wave(woff);
            if (patch.wave_idx >= 0) dst.sounds.push_back(patch);
        }
    };

    out.insts.resize(icnt);
    for (uint16_t i = 0; i < icnt; ++i) {
        if (bpos + 12u + 4u * i + 4u > rom.size()) break;
        const uint32_t ioff = be32(&rom[bpos + 12u + 4u * i]);
        parse_inst(ioff, out.insts[i]);
    }
    if (perc_off != 0) {
        parse_inst(perc_off, out.perc);
        out.has_perc = !out.perc.sounds.empty();
    }
    return !out.waves.empty();
}

// Synthesizes sequence `seq_idx` from an N64 ALSeqFile ('S1') at rom[seqfile_off..] using `bank`
// into mono 16-bit PCM at `out_rate` Hz (max_seconds caps runaway loops cleanly).
inline bool synth_seq(const std::vector<uint8_t>& rom, uint32_t seqfile_off, int seq_idx,
                      const Bank& bank, std::vector<int16_t>& out_pcm, int out_rate = 22050,
                      double max_seconds = 95.0) {
    out_pcm.clear();
    if (seqfile_off + 12 > rom.size()) return false;
    if (rom[seqfile_off] != 'S' || rom[seqfile_off + 1] != '1') return false;
    const uint16_t cnt = be16(&rom[seqfile_off + 2]);
    if (seq_idx < 0 || seq_idx >= cnt) return false;
    const uint32_t so = be32(&rom[seqfile_off + 4u + 8u * static_cast<uint32_t>(seq_idx)]);
    const uint32_t sl = be32(&rom[seqfile_off + 8u + 8u * static_cast<uint32_t>(seq_idx)]);
    const uint32_t base = seqfile_off + so;
    if (sl < 68 || base + sl > rom.size()) return false;

    const uint32_t division = std::max<uint32_t>(1u, be32(&rom[base + 64]));

    struct Track {
        uint32_t pos = 0;
        uint32_t start = 0;
        uint32_t end = 0;
        uint64_t next_tick = 0;
        uint8_t running_status = 0;
        bool active = false;
        // N64 Compact MIDI 0xFE back-reference state (alCSeq.c __getTrackByte)
        bool in_ref = false;
        uint32_t ref_return = 0;
        uint32_t ref_rem = 0;
    };

    auto read_raw_byte = [&](Track& t) -> uint8_t {
        if (t.pos >= t.end) { t.active = false; return 0; }
        return rom[t.pos++];
    };
    auto read_byte = [&](Track& t) -> uint8_t {
        for (int hop = 0; hop < 8 && t.active; ++hop) {
            if (t.in_ref) {
                if (t.pos >= t.end) { t.active = false; return 0; }
                const uint8_t b = rom[t.pos++];
                if (t.ref_rem > 0) t.ref_rem--;
                if (t.ref_rem == 0) {
                    t.pos = t.ref_return;
                    t.in_ref = false;
                }
                return b;
            }
            if (t.pos >= t.end) { t.active = false; return 0; }
            const uint32_t fe_pos = t.pos;
            const uint8_t b = rom[t.pos++];
            if (b != 0xFEu) return b;
            // N64 Compact MIDI 0xFE <off_hi> <off_lo> <len>: copy `len` bytes from `fe_pos - back`.
            const uint8_t b0 = read_raw_byte(t);
            const uint8_t b1 = read_raw_byte(t);
            const uint8_t cnt_b = read_raw_byte(t);
            if (!t.active) return 0;
            const uint32_t back = (static_cast<uint32_t>(b0) << 8) | b1;
            if (cnt_b > 0 && back > 0 && fe_pos >= t.start + back) {
                t.ref_return = t.pos;
                t.ref_rem = cnt_b;
                t.in_ref = true;
                t.pos = fe_pos - back;
            }
        }
        t.active = false;
        return 0;
    };
    auto read_vlq = [&](Track& t) -> uint32_t {
        uint32_t v = 0;
        for (int i = 0; i < 4 && t.active; ++i) {
            const uint8_t b = read_byte(t);
            v = (v << 7) | (b & 0x7Fu);
            if ((b & 0x80u) == 0u) break;
        }
        return v;
    };

    Track trks[16]{};
    int active_tracks = 0;
    for (int ch = 0; ch < 16; ++ch) {
        const uint32_t toff = be32(&rom[base + 4u * static_cast<uint32_t>(ch)]);
        if (toff != 0 && toff < sl) {
            trks[ch].start = base + toff;
            trks[ch].pos = base + toff;
            trks[ch].end = base + sl;
            trks[ch].active = true;
            trks[ch].next_tick = read_vlq(trks[ch]);
            active_tracks++;
        }
    }
    if (active_tracks == 0) return false;

    struct Chan {
        int prog = 0;
        float vol = 1.0f;
        float expr = 1.0f;
        float bend_semi = 0.0f;
    } chans[16];

    struct Voice {
        bool active = false;
        int ch = 0;
        int key = 0;
        uint64_t off_tick = UINT64_MAX;
        const WaveData* wave = nullptr;
        double pos = 0.0;
        double base_step = 1.0;
        float gain = 0.0f;
        // N64 libultra ALEnvelope ADSR in samples
        int env_stage = 0; // 0=atk, 1=dec, 2=sus, 3=rel
        float env = 0.0f;
        float atk_lvl = 1.0f;
        float atk_inc = 0.01f;
        float dec_dec = 0.001f;
        float sus_lvl = 0.7f;
        float rel_dec = 0.001f;
        bool inf_sustain = false;
    };
    constexpr int kMaxVoices = 32;
    Voice voices[kMaxVoices]{};

    auto note_on = [&](int ch, int key, int vel, uint64_t off_tick) {
        if (vel == 0) {
            for (auto& v : voices) {
                if (v.active && v.ch == ch && v.key == key && v.env_stage < 3) v.env_stage = 3;
            }
            return;
        }
        const Instrument* inst = (ch == 9 && bank.has_perc)
            ? &bank.perc
            : ((chans[ch].prog >= 0 && static_cast<size_t>(chans[ch].prog) < bank.insts.size())
                   ? &bank.insts[static_cast<size_t>(chans[ch].prog)]
                   : nullptr);
        if (!inst || inst->sounds.empty()) return;
        const SoundPatch* sp = nullptr;
        for (const auto& s : inst->sounds) {
            if (key >= s.key_min && key <= s.key_max && vel >= s.vel_min && vel <= s.vel_max) {
                sp = &s; break;
            }
        }
        if (!sp) {
            for (const auto& s : inst->sounds) {
                if (key >= s.key_min && key <= s.key_max) { sp = &s; break; }
            }
        }
        if (!sp || sp->wave_idx < 0 || static_cast<size_t>(sp->wave_idx) >= bank.waves.size()) return;

        // Allocate voice (prefer free, else quietest releasing, else quietest active).
        int slot = -1;
        for (int i = 0; i < kMaxVoices; ++i) { if (!voices[i].active) { slot = i; break; } }
        if (slot < 0) {
            float best = 1e9f;
            for (int i = 0; i < kMaxVoices; ++i) {
                const float sc = voices[i].env + (voices[i].env_stage == 3 ? 0.0f : 10.0f);
                if (sc < best) { best = sc; slot = i; }
            }
        }
        Voice& v = voices[slot];
        v = Voice{};
        v.active = true;
        v.ch = ch;
        v.key = key;
        v.off_tick = off_tick;
        v.wave = &bank.waves[static_cast<size_t>(sp->wave_idx)];
        const double semi = static_cast<double>(key - static_cast<int>(sp->key_base)) + static_cast<double>(sp->detune) / 100.0;
        v.base_step = (static_cast<double>(bank.sample_rate) / static_cast<double>(out_rate)) * std::pow(2.0, semi / 12.0);
        const float v_norm = (static_cast<float>(vel) / 127.0f) *
                             (static_cast<float>(sp->vol) / 127.0f) *
                             (static_cast<float>(inst->vol) / 127.0f);
        v.gain = v_norm * 0.28f;
        const float atk_samps = std::max(8.0f, static_cast<float>(std::max<int32_t>(0, sp->attack_us)) * 1e-6f * static_cast<float>(out_rate));
        const float rel_samps = std::max(32.0f, static_cast<float>(std::max<int32_t>(0, sp->release_us)) * 1e-6f * static_cast<float>(out_rate));
        v.atk_lvl = std::clamp(static_cast<float>(sp->attack_vol) / 127.0f, 0.05f, 1.0f);
        v.inf_sustain = (sp->decay_us < 0);
        if (v.inf_sustain) {
            v.sus_lvl = v.atk_lvl;
            v.dec_dec = 0.0f;
        } else {
            const float dec_samps = std::max(32.0f, static_cast<float>(sp->decay_us) * 1e-6f * static_cast<float>(out_rate));
            v.sus_lvl = std::clamp(static_cast<float>(sp->decay_vol) / 127.0f, 0.0f, v.atk_lvl);
            v.dec_dec = (sp->decay_us == 0) ? 2.0f : std::max(1e-6f, (v.atk_lvl - v.sus_lvl) / dec_samps);
        }
        v.atk_inc = v.atk_lvl / atk_samps;
        v.rel_dec = std::max(1e-5f, std::max(0.20f, v.atk_lvl) / rel_samps);
        v.env_stage = 0;
        v.env = 0.0f;
    };

    double us_per_quarter = 500000.0; // 120 BPM default
    uint64_t cur_tick = 0;
    double sample_accum = 0.0;
    const size_t max_samples = static_cast<size_t>(max_seconds * out_rate);
    std::vector<float> mix;
    mix.reserve(std::min<size_t>(max_samples, static_cast<size_t>(out_rate) * 60u));

    auto render_samples = [&](size_t n_samps) {
        if (n_samps == 0) return;
        const size_t avail = (mix.size() < max_samples) ? (max_samples - mix.size()) : 0u;
        const size_t todo = std::min(n_samps, avail);
        if (todo == 0) return;
        const size_t start = mix.size();
        mix.resize(start + todo, 0.0f);
        for (int vi = 0; vi < kMaxVoices; ++vi) {
            Voice& v = voices[vi];
            if (!v.active || !v.wave || v.wave->pcm.empty()) continue;
            const auto& pcm = v.wave->pcm;
            const size_t plen = pcm.size();
            const double bend_mul = (chans[v.ch].bend_semi != 0.0f) ? std::pow(2.0, chans[v.ch].bend_semi / 12.0) : 1.0;
            const double step = v.base_step * bend_mul;
            const float ch_gain = v.gain * chans[v.ch].vol * chans[v.ch].expr;
            for (size_t i = 0; i < todo; ++i) {
                if (v.env_stage == 0) {
                    v.env += v.atk_inc;
                    if (v.env >= v.atk_lvl) {
                        v.env = v.atk_lvl;
                        v.env_stage = v.inf_sustain ? 2 : 1;
                    }
                } else if (v.env_stage == 1) {
                    v.env -= v.dec_dec;
                    if (v.env <= v.sus_lvl) {
                        v.env = v.sus_lvl;
                        v.env_stage = (v.sus_lvl <= 0.001f) ? 3 : 2;
                    }
                } else if (v.env_stage == 3) {
                    v.env -= v.rel_dec;
                    if (v.env <= 0.0005f) { v.active = false; break; }
                }
                const size_t idx0 = static_cast<size_t>(v.pos);
                if (idx0 >= plen) { v.active = false; break; }
                const size_t idx1 = (idx0 + 1u < plen) ? (idx0 + 1u) : idx0;
                const float frac = static_cast<float>(v.pos - static_cast<double>(idx0));
                const float s = static_cast<float>(pcm[idx0]) * (1.0f - frac) + static_cast<float>(pcm[idx1]) * frac;
                mix[start + i] += s * ch_gain * v.env;
                v.pos += step;
                if (v.wave->loops && v.pos >= static_cast<double>(v.wave->loop_end)) {
                    const double loop_len = static_cast<double>(v.wave->loop_end - v.wave->loop_start);
                    if (loop_len > 1.0) v.pos -= loop_len;
                    else { v.active = false; break; }
                } else if (v.pos >= static_cast<double>(plen)) {
                    v.active = false; break;
                }
            }
        }
    };

    for (int safety = 0; safety < 600000 && mix.size() < max_samples; ++safety) {
        int next_ch = -1;
        uint64_t next_t = UINT64_MAX;
        for (int ch = 0; ch < 16; ++ch) {
            if (trks[ch].active && trks[ch].next_tick < next_t) {
                next_t = trks[ch].next_tick;
                next_ch = ch;
            }
        }
        // Check earliest pending note-off tick so Compact MIDI note durations release accurately!
        uint64_t next_off_t = UINT64_MAX;
        for (int vi = 0; vi < kMaxVoices; ++vi) {
            if (voices[vi].active && voices[vi].env_stage < 3 && voices[vi].off_tick < next_off_t) {
                next_off_t = voices[vi].off_tick;
            }
        }
        if (next_ch < 0 && next_off_t == UINT64_MAX) break;

        const uint64_t target_t = std::min(next_t, next_off_t);
        if (target_t > cur_tick) {
            const double dt_sec = (static_cast<double>(target_t - cur_tick) * us_per_quarter) / (static_cast<double>(division) * 1e6);
            sample_accum += dt_sec * static_cast<double>(out_rate);
            const size_t ns = static_cast<size_t>(sample_accum);
            sample_accum -= static_cast<double>(ns);
            render_samples(ns);
            cur_tick = target_t;
        }
        // Release any voices whose Compact MIDI duration has expired at `cur_tick`.
        for (int vi = 0; vi < kMaxVoices; ++vi) {
            if (voices[vi].active && voices[vi].env_stage < 3 && cur_tick >= voices[vi].off_tick) {
                voices[vi].env_stage = 3;
            }
        }
        if (next_ch < 0 || next_t > cur_tick) continue;

        Track& t = trks[next_ch];
        uint8_t status = read_byte(t);
        if (!t.active) continue;

        uint8_t d0 = 0;
        bool have_d0 = false;
        if (status < 0x80u) {
            d0 = status;
            have_d0 = true;
            status = t.running_status;
        } else if (status != 0xFFu) {
            t.running_status = status;
        }

        if (status == 0xFFu) {
            const uint8_t meta = read_byte(t);
            if (meta == 0x2Fu) {
                t.active = false;
                continue;
            } else if (meta == 0x51u) {
                const uint8_t t0 = read_byte(t), t1 = read_byte(t), t2 = read_byte(t);
                const uint32_t us = (static_cast<uint32_t>(t0) << 16) | (static_cast<uint32_t>(t1) << 8) | t2;
                if (us >= 100000u && us <= 2000000u) us_per_quarter = static_cast<double>(us);
            } else if (meta == 0x2Eu) {
                // Compact MIDI AL_CMIDI_LOOPSTART_CODE: 2 bytes (loop_id, unused), no VLQ length!
                (void)read_byte(t);
                (void)read_byte(t);
            } else if (meta == 0x2Du) {
                // Compact MIDI AL_CMIDI_LOOPEND_CODE: 6 bytes (cur, cnt, u32 offset_back), no VLQ length!
                for (int k = 0; k < 6 && t.active; ++k) (void)read_byte(t);
            } else {
                const uint32_t mlen = read_vlq(t);
                for (uint32_t k = 0; k < mlen && t.active; ++k) (void)read_byte(t);
            }
        } else {
            const uint8_t hi = status & 0xF0u;
            const int ch = status & 0x0Fu;
            if (hi == 0x90u) {
                const uint8_t key = have_d0 ? d0 : read_byte(t);
                const uint8_t vel = read_byte(t);
                uint64_t off_t = UINT64_MAX;
                if (vel > 0) {
                    const uint32_t dur = read_vlq(t);
                    off_t = cur_tick + static_cast<uint64_t>(std::max<uint32_t>(1u, dur));
                }
                note_on(ch, key, vel, off_t);
            } else if (hi == 0x80u) {
                const uint8_t key = have_d0 ? d0 : read_byte(t);
                (void)read_byte(t);
                note_on(ch, key, 0, cur_tick);
            } else if (hi == 0xB0u) {
                const uint8_t cc  = have_d0 ? d0 : read_byte(t);
                const uint8_t val = read_byte(t);
                if (cc == 7u)  chans[ch].vol  = static_cast<float>(val) / 127.0f;
                if (cc == 11u) chans[ch].expr = static_cast<float>(val) / 127.0f;
                // CC 102..105 are ALCSPlayer loop markers (ignored on single-pass render -> clean looping WAV!).
            } else if (hi == 0xC0u) {
                const uint8_t prog = have_d0 ? d0 : read_byte(t);
                chans[ch].prog = static_cast<int>(prog);
            } else if (hi == 0xE0u) {
                const uint8_t lo = have_d0 ? d0 : read_byte(t);
                const uint8_t hi_b = read_byte(t);
                const int raw = (static_cast<int>(hi_b) << 7) | static_cast<int>(lo);
                const float norm = static_cast<float>(raw - 8192) / 8192.0f;
                const int br = (chans[ch].prog >= 0 && static_cast<size_t>(chans[ch].prog) < bank.insts.size())
                    ? static_cast<int>(bank.insts[static_cast<size_t>(chans[ch].prog)].bend_range) : 2;
                chans[ch].bend_semi = norm * static_cast<float>(br);
            } else if (hi == 0xA0u) {
                if (!have_d0) (void)read_byte(t);
                (void)read_byte(t);
            } else if (hi == 0xD0u) {
                if (!have_d0) (void)read_byte(t);
            } else {
                t.active = false;
                continue;
            }
        }
        if (t.active) {
            t.next_tick += read_vlq(t);
        }
    }

    // Brief 0.25s tail decay then normalize cleanly to ~-3 dB peak so loudness matches Revenge/No Mercy!
    render_samples(static_cast<size_t>(out_rate / 4));
    if (mix.size() < static_cast<size_t>(out_rate)) return false;

    float peak = 0.0f;
    for (float s : mix) peak = std::max(peak, std::fabs(s));
    if (peak < 10.0f) return false;
    const float norm = 24000.0f / peak;
    out_pcm.resize(mix.size());
    for (size_t i = 0; i < mix.size(); ++i) {
        const float v = mix[i] * norm;
        out_pcm[i] = static_cast<int16_t>(std::clamp(std::lround(v), -32767l, 32767l));
    }
    return true;
}

}  // namespace n64seq
