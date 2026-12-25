// [arcade] Match commentary for the No Mercy Arcade mod: Jim Ross & Jerry Lawler (WWE '13's Attitude Era
// lines). The mod reports what happens in a match (recomp_arcade_comm_*); the director (director.cpp)
// picks a line; it's decoded here (stb_vorbis) and mixed into the game's sound as it's queued
// (queue_samples -> arcade_commentary_mix), the game's own sound a little lower while they talk.
// The lines are the commentary packs (the commentary folder, or commentary.pak next to the exe: arcade_commentary_packs.cpp);
// without one, nothing is said.
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>
#include <fstream>
#include <filesystem>

#include "SDL.h"
#include "../arcade_host.h"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "director.h"
#include "ultramodern/lockstep.hpp"   // [replay 2026-11-14]

#include "arcade_commentary_packs.h"
void arcade_commentary_build_start(void (*done)());                                 // arcade_commentary_build.cpp

#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO
#include "stb_vorbis.c"

namespace {

// [replay 2026-11-14] The commentary's clock, in milliseconds: the PC's, or in lockstep the game's (ultramodern/lockstep.hpp),
// so that a replay says the same lines at the same moments and tells the mod the same thing about who is talking.
uint64_t comm_now() {
    if (ultramodern::lockstep::on()) return ultramodern::lockstep::now() / 46'875ull;
    return SDL_GetTicks64();
}

std::mutex mtx;
comm::Director dir;
comm_packs::PackStore pack_store;
std::vector<uint8_t> clip_buf;   // reusable buffer for on-demand clip reads (under mtx)
bool loaded = false;
int volume = 80;              // 0..100
std::vector<float> voice;     // the line playing, mono, at voice_rate
int voice_rate = 0;
double voice_pos = 0;         // in voice samples
float duck = 1.0f;            // the game's sound: 1 alone, lower under the voice

// [commentary2 2026-11-18] the packs: every one in the commentary folder (and the old commentary.pak beside the exe), chosen
// and indexed by arcade_commentary_packs.cpp -- used automatically, whatever is there. Only pack headers and clip tables are
// loaded at startup; audio payloads stay on disk and are read on demand when a line plays. (Caller holds mtx.)
void load_pak() {
    pack_store.clear();
    clip_buf.clear();
    std::vector<std::string> log;
    std::vector<uint8_t> director_pak;
    const bool found = arcade_commentary_find_packs(pack_store, director_pak, log);
    for (const std::string& l : log) fprintf(stderr, "[commentary] %s\n", l.c_str());
    if (!found || director_pak.empty()) {
        pack_store.clear();
        loaded = false;
        fprintf(stderr, "[commentary] no commentary pack (commentary folder, or commentary.pak)\n");
        return;
    }
    loaded = dir.load(director_pak.data(), director_pak.size());
    if (!loaded) pack_store.clear();
    dir.seed(ultramodern::lockstep::on() ? 1u : ((uint32_t)SDL_GetTicks64() | 1));   // ([replay 2026-11-14] in lockstep a fixed seed: the lines picked are the same each run)
    fprintf(stderr, "[commentary] %zu lines (%s)\n", dir.clips(), loaded ? "ok" : "bad pack");
}

// start clip c (under mtx)
void start(int c, uint64_t now) {
    if (c < 0 || static_cast<size_t>(c) >= dir.clips()) return;
    if (!pack_store.read_clip(dir.at(c).data, clip_buf)) return;
    int ch = 0, rate = 0;
    short* out = nullptr;
    int n = stb_vorbis_decode_memory(clip_buf.data(), (int)clip_buf.size(), &ch, &rate, &out);
    if (n <= 0 || !out) return;
    std::vector<float> main_pcm((size_t)n, 0.0f);
    for (int i = 0; i < n; i++) {
        int s = 0;
        for (int j = 0; j < ch; j++) s += out[i * ch + j];
        main_pcm[i] = (float)s / (32768.0f * ch);
    }
    free(out);
    voice_rate = rate;

    // Helper: trim conservative near-silence (< -42 dBFS) at a splice boundary, keeping a 10ms breath pad.
    auto trim_tail = [rate](std::vector<float>& buf) {
        const size_t pad = (size_t)rate * 10 / 1000;
        size_t end = buf.size();
        while (end > pad && std::fabs(buf[end - 1]) < 0.008f) --end;
        buf.resize(std::min(buf.size(), end + pad));
    };
    auto trim_head = [rate](std::vector<float>& buf) {
        const size_t pad = (size_t)rate * 10 / 1000;
        size_t start_i = 0;
        while (start_i + pad < buf.size() && std::fabs(buf[start_i]) < 0.008f) ++start_i;
        const size_t cut = start_i > pad ? start_i - pad : 0;
        if (cut > 0) buf.erase(buf.begin(), buf.begin() + (ptrdiff_t)cut);
    };

    // Dynamic runtime name splice: either suffix ("What a blow from" + "Sting!") or prefix ("Sting" + "makes the tag!").
    // Only splice when this clip actually requires a name (wrestler == -2); if a required name asset is missing or
    // fails to decode, NEVER emit an orphaned half-sentence or bare name — abort cleanly instead!
    const bool wants_splice = (dir.at(c).wrestler == -2);
    const int nm = wants_splice ? dir.chain() : -1;
    const bool prefix = wants_splice && dir.chain_before();
    bool spliced = false;
    if (wants_splice && nm >= 0 && static_cast<size_t>(nm) < dir.clips() && pack_store.read_clip(dir.at(nm).data, clip_buf)) {
        int ch2 = 0, rate2 = 0;
        short* o2 = nullptr;
        int n2 = stb_vorbis_decode_memory(clip_buf.data(), (int)clip_buf.size(), &ch2, &rate2, &o2);
        if (n2 > 0 && o2 && rate2 > 0) {
            const float gain = dir.chain_gain();
            std::vector<float> name_pcm;
            name_pcm.reserve((size_t)((double)n2 * rate / rate2) + 8);
            const double step = (double)rate2 / rate;
            for (double p = 0; p < n2 - 1; p += step) {
                int i = (int)p;
                float a = 0, b = 0;
                for (int j = 0; j < ch2; j++) { a += o2[i * ch2 + j]; b += o2[(i + 1) * ch2 + j]; }
                float f = (float)(p - i);
                name_pcm.push_back((a + (b - a) * f) / (32768.0f * ch2) * gain);
            }
            std::vector<float>& first = prefix ? name_pcm : main_pcm;
            std::vector<float>& second = prefix ? main_pcm : name_pcm;
            trim_tail(first);
            trim_head(second);
            const int fade_ms = prefix ? 12 : comm::CHAIN_FADE_MS;
            const int gap_ms  = prefix ? comm::CHAIN_PREFIX_GAP_MS : comm::CHAIN_GAP_MS;
            const size_t fade = std::min(first.size(), (size_t)rate * fade_ms / 1000);
            for (size_t i = 0; i < fade; i++) {
                first[first.size() - fade + i] *= std::sqrt(1.0f - (float)(i + 1) / (float)std::max<size_t>(1, fade));
            }
            const size_t fin = std::min(second.size(), (size_t)rate * 5 / 1000);
            for (size_t i = 0; i < fin; i++) {
                second[i] *= (float)i / (float)std::max<size_t>(1, fin);
            }
            voice.clear();
            voice.reserve(first.size() + (size_t)rate * gap_ms / 1000 + second.size());
            voice.insert(voice.end(), first.begin(), first.end());
            voice.insert(voice.end(), (size_t)rate * gap_ms / 1000, 0.0f);
            voice.insert(voice.end(), second.begin(), second.end());
            spliced = true;
        }
        free(o2);
    }
    if (wants_splice && !spliced) {
        fprintf(stderr, "[commentary] splice aborted for clip %d (missing/undecodable name clip %d)\n", c, nm);
        return;
    }
    if (!spliced) voice = std::move(main_pcm);
    voice_pos = 0;
    fprintf(stderr, "[commentary] line %d%s\n", c,
            spliced ? (prefix ? " (name + line)" : " + name") : "");   // (QA: what was said)
    dir.started(c, now);
}

// ---- the exports ---------------------------------------------------------------------------------
// recomp_arcade_comm_event(ev, a, b, arg): arg bits 0-7 the event's number, bit 8: a is a woman,
// bits 16-31 the move (the game's move number / 10; 0xFFFF none)
void comm_event(uint8_t* rdram, recomp_context* ctx) {
    int ev = _arg<0, int>(rdram, ctx), a = _arg<1, int>(rdram, ctx), b = _arg<2, int>(rdram, ctx);
    int arg = _arg<3, int>(rdram, ctx);
    std::lock_guard<std::mutex> lk(mtx);
    int r = -1;
    if (loaded) {
        uint64_t now = comm_now();
        int mv = (int)(((uint32_t)arg >> 16) & 0xFFFF);
        int c = dir.event(ev, a, b, arg & 0xFF, (arg & 0x100) != 0, now, mv == 0xFFFF ? -1 : mv);
        if (c >= 0) { start(c, now); r = c; }
    }
    _return(ctx, r);
}

// (wwe13crowd step 10 S5) who is talking as the last tick found it -- what the tick hands the mod -- for JR and King at the table,
// natively (native/native_announce.cpp: the one talking puts a hand up, the other stops)
int speaker_now = 0;
char speaker_char_now = '\0';
// recomp_arcade_comm_tick(in_match): each frame (filler lines, events kept waiting for a line to end)
void comm_tick(uint8_t* rdram, recomp_context* ctx) {
    int in_match = _arg<0, int>(rdram, ctx);
    std::lock_guard<std::mutex> lk(mtx);
    if (loaded) {
        uint64_t now = comm_now();
        int c = dir.tick(now, in_match != 0);
        if (c >= 0) start(c, now);
    }
    // 0: quiet; a line on: 1 (who says it not known), 2 play-by-play seat (JR/Cole/Tony), 3 color seat (King/Bobby)
    int on = dir.playing() >= 0 && comm_now() < dir.until();
    char who = dir.speaker();
    speaker_now = !on ? 0 : (who == 'J' || who == 'C' || who == 'T') ? 2 : (who == 'K' || who == 'B') ? 3 : 1;
    speaker_char_now = !on ? '\0' : who;
    _return(ctx, speaker_now);
}

// recomp_arcade_comm_config(on, volume 0-100, talk 0-3 | 0x10 Legends of WrestleMania's lines | 0x20 not WWE '13's
// | 0x80 no spliced calls). (0x40 / source 2 is unused and skipped.)
void comm_config(uint8_t* rdram, recomp_context* ctx) {
    std::lock_guard<std::mutex> lk(mtx);
    const int talk = _arg<2, int>(rdram, ctx);
    // whose lines: WWE '13's (unless 0x20), Legends' (0x10) -- source 2 is unused
    unsigned src = ((talk & 0x20) ? 0u : 1u) | ((talk & 0x10) ? 2u : 0u);
    dir.config(_arg<0, int>(rdram, ctx) != 0, talk & 3, src, true);
    volume = std::clamp(_arg<1, int>(rdram, ctx), 0, 100);
    if (!_arg<0, int>(rdram, ctx)) { voice.clear(); dir.stopped(); }
}

// recomp_arcade_comm_reset(): a new match (or none): quiet, timers and names forgotten
void comm_reset(uint8_t* rdram, recomp_context* ctx) {
    std::lock_guard<std::mutex> lk(mtx);
    voice.clear();
    dir.reset();
}

// recomp_arcade_comm_stop(): the line on now stops
void comm_stop(uint8_t* rdram, recomp_context* ctx) {
    std::lock_guard<std::mutex> lk(mtx);
    voice.clear();
    dir.stopped();
}

// recomp_arcade_comm_available() -> number of lines (0: no commentary pack)
void comm_available(uint8_t* rdram, recomp_context* ctx) {
    std::lock_guard<std::mutex> lk(mtx);
    _return(ctx, loaded ? (int)dir.clips() : 0);
}

} // namespace

// The game's sound on its way out (interleaved stereo, `frames` frames at `rate`): the voice added.
void arcade_commentary_mix(int16_t* buf, size_t frames, uint32_t rate, float main_volume) {
    std::lock_guard<std::mutex> lk(mtx);
    bool talking = !voice.empty() && voice_pos < voice.size();
    const float target = talking ? 0.72f : 1.0f;
    const float g = (volume / 100.0f) * 1.15f * main_volume;
    const double step = rate ? (double)voice_rate / rate : 1.0;
    for (size_t i = 0; i < frames; i++) {
        duck += (target - duck) * 0.0015f;
        float v = 0.0f;
        if (talking) {
            size_t k = (size_t)voice_pos;
            if (k + 1 < voice.size()) {
                float t = (float)(voice_pos - k);
                v = (voice[k] * (1.0f - t) + voice[k + 1] * t) * g;
            } else talking = false;
            voice_pos += step;
        }
        for (int c = 0; c < 2; c++) {
            float s = buf[2 * i + c] * duck + v * 32767.0f;
            buf[2 * i + c] = (int16_t)std::clamp(s, -32768.0f, 32767.0f);
        }
    }
    if (!talking && !voice.empty() && voice_pos >= voice.size()) voice.clear();
}

// Loads the commentary pack at start-up.
void arcade_commentary_init() {
    std::lock_guard<std::mutex> lk(mtx);
    load_pak();
}

// [commentary2 2026-11-18] the first time a WWE '13 disc image is in roms\, the pack is made from it in the background
// (arcade_commentary_build.cpp); when it's done the packs are looked at again, so its lines are on at once. Called by
// main.cpp after the first-start builder (firstrun), which reads and writes the same record (content\firstrun.json).
void arcade_commentary_build() {
    arcade_commentary_build_start([]() {
        std::lock_guard<std::mutex> lk(mtx);
        voice.clear();
        dir.stopped();
        load_pak();
    });
}

// (wwe13crowd step 10 S5) for native/native_announce.cpp: 0 quiet, 1 a line on (whose not known), 2 Jim Ross's, 3 Jerry Lawler's
int arcade_commentary_speaker() { return speaker_now; }
char arcade_commentary_speaker_char() { return speaker_char_now; }

// Native entry: passes a match event to the commentary director and, if it
// picks a line, starts that line playing. Returns what the director returned
// (-1 when nothing is said or no pack is loaded).
int arcade_commentary_event_native(int ev, int a, int b, int arg) {
    std::lock_guard<std::mutex> lk(mtx);
    int r = -1;
    if (loaded) {
        const uint64_t now = comm_now();
        const int mv = (int)(((uint32_t)arg >> 16) & 0xFFFF);
        const uint32_t cue = ((uint32_t)arg >> 9) & 0x7Fu;      // bits 9-15: comm::CueBit
        const int c = dir.event(ev, a, b, arg & 0xFF, (arg & 0x100) != 0, now, mv == 0xFFFF ? -1 : mv, cue);
        if (c >= 0) { start(c, now); r = c; }
    }
    return r;
}

// Native entry, called every frame: lets the director start a line if one is
// due. Returns who is speaking now: 0 for nobody, 2 and 3 for the two
// commentators, 1 for any other voice.
int arcade_commentary_tick_native(bool in_match) {
    std::lock_guard<std::mutex> lk(mtx);
    if (loaded) {
        const uint64_t now = comm_now();
        const int c = dir.tick(now, in_match);
        if (c >= 0) start(c, now);
    }
    const int on = dir.playing() >= 0 && comm_now() < dir.until();
    const char who = dir.speaker();
    // 0 for nobody, 2 for play-by-play seat (JR/Cole/Tony), 3 for color seat (King/Bobby), 1 for any other voice.
    speaker_now = !on ? 0 : (who == 'J' || who == 'C' || who == 'T') ? 2 : (who == 'K' || who == 'B') ? 3 : 1;
    speaker_char_now = !on ? '\0' : who;
    return speaker_now;
}

// Native entry: sets the active commentator booth bitmask (comm::BoothBit).
void arcade_commentary_set_booth_native(uint32_t booth_mask) {
    std::lock_guard<std::mutex> lk(mtx);
    dir.set_booth(booth_mask);
}

// Native entry: applies the commentary options: on or off, volume (0..100)
// and the talk setting, whose bits choose how much is said and which sources
// are used. Turning it off stops the voice at once.
void arcade_commentary_config_native(int on, int vol, int talk) {
    std::lock_guard<std::mutex> lk(mtx);
    // Bits 0x20 and 0x10 of the talk setting choose which sources of lines
    // are used.
    const unsigned src = ((talk & 0x20) ? 0u : 1u) | ((talk & 0x10) ? 2u : 0u);
    dir.config(on != 0, talk & 3, src, true);
    volume = std::clamp(vol, 0, 100);
    if (!on) { voice.clear(); dir.stopped(); }
}

// Native entry: sets what is known about the match: its type (comm::ModeBit), the arena/PPV tag and the
// title on the line ("" none) and who holds it (No Mercy ids; -1 nobody), for the lines' qualifiers.
void arcade_commentary_set_context_native(uint32_t mode_mask, const char* arena_tag, const char* belt, int champ1, int champ2) {
    std::lock_guard<std::mutex> lk(mtx);
    dir.set_context(mode_mask, arena_tag ? arena_tag : "", belt ? belt : "", champ1, champ2);
}

// Native entry: sets who is wrestling now (No Mercy ids, and whether each is a woman).
void arcade_commentary_set_field_native(const int* ids, const bool* female, int n) {
    std::lock_guard<std::mutex> lk(mtx);
    dir.set_field(ids, female, n);
}

// Native entry: the match has been left; what was known about it is forgotten, a line being said is finished.
void arcade_commentary_leave_native() {
    std::lock_guard<std::mutex> lk(mtx);
    dir.leave_match();
}

// Native entry: stops the voice and resets the director for a new match.
void arcade_commentary_reset_native() {
    std::lock_guard<std::mutex> lk(mtx);
    voice.clear();
    dir.reset();
}

// Registers the commentary functions under the names the mod imports them by.
void arcade_commentary_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_comm_event", comm_event);
    recomp::overlays::register_base_export("recomp_arcade_comm_tick", comm_tick);
    recomp::overlays::register_base_export("recomp_arcade_comm_config", comm_config);
    recomp::overlays::register_base_export("recomp_arcade_comm_reset", comm_reset);
    recomp::overlays::register_base_export("recomp_arcade_comm_stop", comm_stop);
    recomp::overlays::register_base_export("recomp_arcade_comm_available", comm_available);
}
