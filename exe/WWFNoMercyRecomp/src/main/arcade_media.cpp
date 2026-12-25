// [arcade] The media player (2026-11-10): a folder wrestler's entrance theme and Titantron video, straight from common
// files, with no conversion to the game's own formats (theme.bin / video.bin: an N64 song, 64 x 64 at 7.5 pictures a
// second). The decoders are behind arcade_media.h; this file is everything else.
//
// The rules:
//   1. A theme file: the theme plays and the video is silent. No theme file and a video with sound: the video's sound
//      plays. No theme and a silent video: the game's own song, as before.
//   2. A video loops for as long as the entrance lasts. (So does the theme, as the game's songs do.)
//   3. Old converted files and everything stock play exactly as before: nothing here runs unless the entering
//      wrestler's folder has a common-format file.
//
// How it runs. The mod calls recomp_arcade_entrance_media(id, variant, on) when the entering wrestler's song starts and
// when it stops. One thread decodes: it keeps half a second of sound and a few pictures ahead, and goes back to the
// start of the file at its end. The sound and the picture of a video are read through two separate file handles, each
// keeping only its own packets, so a slow picture never holds the sound up. The sound is mixed in where the game's
// sound leaves for the speakers (main.cpp queue_samples). Pictures are due by the game's own clock, so the tests'
// fast-forward and a paused game keep the video in step; the renderer asks for the picture due now each time it draws.
//
// WCW_MEDIA=0 turns all of this off. For tests: WCW_MEDIA_HW=0 decodes on the CPU only, WCW_MEDIA_VOLUME=0..200 is the
// level of the theme against the game's sound (100 unless set), WCW_MEDIA_MAXW the widest picture kept (1024).
#include "arcade_media.h"
#include "arcade_host.h"   // (arcade::shown: paths for the log, privacy 2026-11-13)

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#ifndef ARCADE_MEDIA_STANDALONE
#include <fstream>
#include "json/json.hpp"
#include "../romimport/ri_roms.h"
#include "../romimport/ri_images.h"
#include "../romimport/ri_vadpcm.h"
#endif

namespace arcade_media {
namespace {

constexpr int QUEUE_PICTURES = 4;           // decoded ahead (a 1024 x 576 picture is 2.4 MB)
// Seconds of sound decoded ahead. 3, not 0.5 (2026-11-11): one thread decodes both the sound and the pictures, and a picture step
// can hold it up -- moving to the CPU decoder mid-video decodes up to the resume point in one go, about half a second -- and with
// half a second of sound in hand the theme fell silent for about 0.36 s (QA, "ran dry 19 times"). Sound costs next to nothing to
// decode (hundreds of times real time) and 3 s of it is under 1 MB, so it's simply kept well ahead of any such step.
constexpr double SOUND_AHEAD = 3.0;
constexpr double SOUND_LOW = 1.0;           // under this much in hand, the sound is filled before any more pictures
constexpr double SYNC_SLACK = 0.15;         // a video's own sound may be this far from its picture before it's pulled back
constexpr double LATE_SLACK = 0.25;         // the decoder is this far behind the clock: it passes pictures over to catch up

// The sound is at the file's rate, the speakers at the game's: a windowed-sinc resampler, 16 taps. (A straight line
// between samples, as the commentary's voice uses, is fine for speech; music taken from 44.1 or 48 kHz down to the
// game's 32 kHz needs the high end filtered off, or it folds back as a hiss.)
struct Resampler {
    static constexpr int TAPS = 16, PHASES = 128;
    float table[PHASES + 1][TAPS];
    double built_for = -1;
    void build(double step) {       // step: file samples per speaker sample
        if (step == built_for) return;
        built_for = step;
        const double cut = step > 1.0 ? 0.95 / step : 0.95;
        for (int p = 0; p <= PHASES; p++) {
            double sum = 0, h[TAPS];
            for (int i = 0; i < TAPS; i++) {
                const double x = double(i - (TAPS / 2 - 1)) - double(p) / PHASES;
                const double a = 3.14159265358979323846 * x * cut;
                const double sinc = std::fabs(a) < 1e-9 ? 1.0 : std::sin(a) / a;
                const double w = x / (TAPS / 2);
                const double window = std::fabs(w) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos(3.14159265358979323846 * w) + 0.08 * std::cos(2 * 3.14159265358979323846 * w);
                h[i] = sinc * window; sum += h[i];
            }
            for (int i = 0; i < TAPS; i++) table[p][i] = float(h[i] / sum);
        }
    }
};

}  // namespace

struct Player::State {
    double (*clock)() = nullptr;
    std::thread thread;
    mutable std::mutex lock;
    std::condition_variable wake;
    bool quit = false;

    // What to play next (start) and which request is the current one. Anything decoded for an older one is thrown away.
    struct Request { std::filesystem::path theme, video; bool video_sound = false; VideoOptions options; };
    Request request; bool request_new = false; uint64_t generation = 0;

    // The sound: decoded frames at the file's rate, waiting for the mixer. pcm_base is the place in the whole
    // (looped) stream of pcm's first frame; play_at is where the mixer is, a fraction of a frame included.
    std::vector<int16_t> pcm; uint64_t pcm_base = 0; double play_at = 0; int pcm_rate = 0;
    bool sound_on = false, sound_follows_video = false, sound_ending = false, sound_loop_enabled = true;
    float gain = 0; double fade_seconds = 0;
    std::chrono::steady_clock::time_point ending_since;
    Resampler resampler;

    // The pictures: decoded ahead, each due at `at` seconds from the clock's start.
    std::deque<std::shared_ptr<Picture>> queue; std::shared_ptr<Picture> current;
    bool video_on = false, clock_running = false, video_eof = false, video_loop_enabled = true;
    double clock_start = 0; uint64_t serial = 0;

    PlayerStats stats;

    // The thread's own (no lock needed).
    std::unique_ptr<MediaVideo> video; std::unique_ptr<MediaAudio> sound;
    double loop_length = 0; bool loop_measured = false;     // the video's length: as the file states it, then as measured at its first end
    uint64_t video_loop = 0, sound_loop = 0, sound_made = 0; double last_at = 0, last_lasts = 0;
    int late_on_hardware = 0;
    std::vector<int16_t> chunk;

    void run();
    void open(const Request& r, uint64_t gen);
    bool more_sound(uint64_t gen);
    bool more_picture(uint64_t gen);
};

Player::Player(double (*clock)()) : s_(std::make_unique<State>()) {
    s_->clock = clock;
    s_->thread = std::thread([this] { s_->run(); });
}

Player::~Player() {
    { std::lock_guard<std::mutex> hold(s_->lock); s_->quit = true; }
    s_->wake.notify_all();
    if (s_->thread.joinable()) s_->thread.join();
}

// Starts an entrance's theme and/or video, replacing whatever was playing. A
// theme file silences the video; without one the video's own sound plays if
// it has any. Returns flags saying which of theme, video and video sound will
// play.
int Player::start(const std::filesystem::path& theme, const std::filesystem::path& video, bool video_has_sound, const VideoOptions& options) {
    std::lock_guard<std::mutex> hold(s_->lock);
    State& s = *s_;
    s.request = { theme, video, false, options };
    // Rule 1: a theme file silences the video; without one the video's own sound plays, if it has any.
    s.request.video_sound = theme.empty() && !video.empty() && video_has_sound;
    s.request_new = true; s.generation++;
    // Whatever was on stops now. The picture counts as playing from this moment (the renderer leaves the screen dark
    // until the first one is decoded, a few hundredths of a second).
    s.pcm.clear(); s.pcm_base = 0; s.play_at = 0; s.sound_on = false; s.sound_ending = false; s.gain = 0;
    s.queue.clear(); s.current.reset(); s.clock_running = false;
    s.video_on = !video.empty(); s.video_eof = false; s.video_loop_enabled = options.loop_video;
    s.stats = PlayerStats{};
    s.wake.notify_all();
    return (theme.empty() ? 0 : PLAYS_THEME) | (video.empty() ? 0 : PLAYS_VIDEO) | (s.request.video_sound ? PLAYS_VIDEO_SOUND : 0);
}

// Stops playback: the picture goes at once, the sound fades out over
// fade_seconds (never less than 0.03 s). A start that hadn't been taken up
// yet is forgotten.
void Player::stop(double fade_seconds) {
    std::lock_guard<std::mutex> hold(s_->lock);
    State& s = *s_;
    s.video_on = false; s.video_eof = false; s.queue.clear(); s.current.reset(); s.clock_running = false;
    s.request_new = false;                      // (a start not yet taken up: forgotten)
    s.generation++;
    if (s.sound_on && !s.sound_ending) { s.sound_ending = true; s.fade_seconds = std::max(0.03, fade_seconds); s.ending_since = std::chrono::steady_clock::now(); }
    s.wake.notify_all();
}

// Whether a video is on.
bool Player::video_playing() const {
    std::lock_guard<std::mutex> hold(s_->lock);
    return s_->video_on;
}

// Whether a one-shot video (loop_video == false) reached EOF and finished showing all queued frames.
bool Player::video_ended() const {
    std::lock_guard<std::mutex> hold(s_->lock);
    if (!s_->video_eof) return false;
    if (!s_->queue.empty()) return false;
    if (s_->current && s_->clock_running) {
        const double now = s_->clock() - s_->clock_start;
        if (now < s_->current->at + std::max(0.02, s_->current->lasts)) return false;
    }
    return true;
}

// A copy of the playback counters.
PlayerStats Player::stats() const {
    std::lock_guard<std::mutex> hold(s_->lock);
    return s_->stats;
}

// The picture that is due now by the game's clock, or null when no video is
// running. Pictures that fell due earlier and were never shown are passed
// over.
std::shared_ptr<const Picture> Player::picture_now() {
    std::lock_guard<std::mutex> hold(s_->lock);
    State& s = *s_;
    if (!s.video_on || !s.clock_running) return nullptr;
    const double now = s.clock() - s.clock_start;
    bool took = false;
    // The newest picture that's due. Any before it that were never shown are passed over.
    while (!s.queue.empty() && s.queue.front()->at <= now) {
        if (took) s.stats.pictures_late++;
        s.current = std::move(s.queue.front()); s.queue.pop_front(); took = true;
    }
    if (took) { s.stats.pictures_shown++; s.wake.notify_all(); }
    return s.current;
}

// Adds the player's sound into an output buffer at the given rate and volume,
// resampling as needed, and keeps a video's own sound in step with its
// picture: if the two drift apart by more than the allowed slack the sound is
// moved or made to wait.
void Player::mix(int16_t* buf, size_t frames, uint32_t rate, float volume) {
    std::lock_guard<std::mutex> hold(s_->lock);
    State& s = *s_;
    if (!s.sound_on || !s.pcm_rate || !rate) return;
    // A video's own sound starts with its first picture, and stays with it: the picture goes by the game's clock, the
    // sound by how much the speakers have taken. If they come apart (a stall, a slow device), the sound is moved.
    if (s.sound_follows_video && !s.sound_ending) {
        if (!s.clock_running) return;
        const double apart = s.play_at / s.pcm_rate - (s.clock() - s.clock_start);
        if (apart > SYNC_SLACK) { s.stats.sound_resyncs++; return; }                          // (ahead: it waits)
        if (apart < -SYNC_SLACK) { s.play_at -= apart * s.pcm_rate; s.stats.sound_resyncs++; }  // (behind: it jumps on)
    }
    const double step = double(s.pcm_rate) / rate;
    s.resampler.build(step);
    const uint64_t have_end = s.pcm_base + s.pcm.size() / 2;
    const float rise = 1.0f / (0.01f * rate), fall = float(1.0 / (std::max(0.03, s.fade_seconds) * rate));
    const int half = Resampler::TAPS / 2;
    size_t i = 0;
    for (; i < frames; i++) {
        const uint64_t k = uint64_t(s.play_at);
        if (k + half >= have_end) { s.stats.sound_starved++; break; }      // (the decoder hasn't got this far: quiet until it has)
        if (s.sound_ending) { s.gain -= fall; if (s.gain <= 0) { s.gain = 0; break; } }
        else if (s.gain < 1.0f) s.gain = std::min(1.0f, s.gain + rise);
        const float frac = float(s.play_at - double(k));
        const int phase = int(frac * Resampler::PHASES);
        const float between = frac * Resampler::PHASES - phase;
        const float* a = s.resampler.table[phase], * b = s.resampler.table[phase + 1];
        float l = 0, r = 0;
        for (int t = 0; t < Resampler::TAPS; t++) {
            const int64_t at = int64_t(k) - (half - 1) + t - int64_t(s.pcm_base);
            if (at < 0) continue;                                           // (before the very start: silence)
            const float w = a[t] + (b[t] - a[t]) * between;
            l += w * s.pcm[size_t(at) * 2]; r += w * s.pcm[size_t(at) * 2 + 1];
        }
        const float g = s.gain * volume;
        buf[i * 2] = int16_t(std::clamp(buf[i * 2] + l * g, -32768.0f, 32767.0f));
        buf[i * 2 + 1] = int16_t(std::clamp(buf[i * 2 + 1] + r * g, -32768.0f, 32767.0f));
        s.play_at += step;
    }
    s.stats.sound_frames_mixed += i;
    if (s.sound_ending && s.gain <= 0) { s.sound_on = false; s.pcm.clear(); }
    // What's been played is let go, but for the few frames the resampler still reaches back to.
    const uint64_t keep_from = uint64_t(s.play_at) > uint64_t(half) ? uint64_t(s.play_at) - half : 0;
    if (s.sound_on && keep_from > s.pcm_base + 4096) {
        const size_t drop = std::min(size_t(keep_from - s.pcm_base), s.pcm.size() / 2);
        s.pcm.erase(s.pcm.begin(), s.pcm.begin() + ptrdiff_t(drop * 2));
        s.pcm_base += drop;
    }
    s.wake.notify_all();
}

// ---- the thread -------------------------------------------------------------------------------------------------------
void Player::State::open(const Request& r, uint64_t gen) {
    video.reset(); sound.reset();
    loop_length = 0; loop_measured = false; video_loop = 0; sound_loop = 0; sound_made = 0; last_at = 0; last_lasts = 0;
    late_on_hardware = 0;
    std::string why;
    bool follows = false;
    if (!r.video.empty()) {
        video = open_video(r.video, r.options, why);
        if (!video) { fprintf(stderr, "[media] %s %s: no native video\n", arcade::shown(r.video).c_str(), why.c_str()); }
        else {
            const VideoInfo& v = video->info();
            loop_length = v.length;
            fprintf(stderr, "[media] video %s: %s %dx%d, %.2f s, decoded by %s\n", arcade::shown(r.video).c_str(), v.codec.c_str(), v.width, v.height, v.length, v.decoder.c_str());
        }
    }
    if (!r.theme.empty()) {
        sound = open_theme(r.theme, why);
        if (!sound) fprintf(stderr, "[media] %s %s: no native theme\n", arcade::shown(r.theme).c_str(), why.c_str());
        else fprintf(stderr, "[media] theme %s: %s, %d Hz\n", arcade::shown(r.theme).c_str(), sound->decoder(), sound->rate());
    } else if (r.video_sound && video) {
        sound = open_video_sound(r.video, why);
        follows = sound != nullptr;
        if (!sound) fprintf(stderr, "[media] %s: its sound %s: the video plays silent\n", arcade::shown(r.video).c_str(), why.c_str());
        else fprintf(stderr, "[media] no theme file: the video's own sound plays (%s, %d Hz)\n", sound->decoder(), sound->rate());
    }
    fflush(stderr);
    std::lock_guard<std::mutex> hold(lock);
    if (gen != generation) { video.reset(); sound.reset(); return; }
    if (!video) video_on = false;
    stats.hardware = video && video->info().hardware;
    pcm.clear(); pcm_base = 0; play_at = 0; gain = 0; sound_ending = false;
    pcm_rate = sound ? sound->rate() : 0;
    sound_follows_video = follows;
    sound_loop_enabled = r.options.loop_sound;
    sound_on = sound != nullptr;
}

// Some more sound decoded and handed to the mixer. A theme starts again the moment it ends. A video's own sound keeps
// to the video's loop: each time round it starts where the picture does (cut there if the sound is longer, quiet up to
// there if it's shorter), so the two can't drift apart over many loops.
bool Player::State::more_sound(uint64_t gen) {
    const size_t want = size_t(sound->rate() / 10);
    chunk.resize(want * 2);
    size_t got = 0;
    bool follows, loop_en; { std::lock_guard<std::mutex> hold(lock); follows = sound_follows_video; loop_en = sound_loop_enabled; }
    if (follows && loop_length > 0) {
        const uint64_t loop_end = uint64_t(double(sound_loop + 1) * loop_length * sound->rate() + 0.5);
        const size_t room = loop_end > sound_made ? size_t(std::min<uint64_t>(want, loop_end - sound_made)) : 0;
        if (room) {
            got = sound->read(chunk.data(), room);
            if (got < room) { std::fill(chunk.begin() + ptrdiff_t(got * 2), chunk.begin() + ptrdiff_t(room * 2), int16_t(0)); got = room; }   // (the sound ended before the picture)
        }
        if (sound_made + got >= loop_end) { sound->rewind(); sound_loop++; }
    } else {
        got = sound->read(chunk.data(), want);
        if (got < want) {
            if (!loop_en) {
                if (got > 0) {
                    sound_made += got;
                    std::lock_guard<std::mutex> hold(lock);
                    if (gen == generation) pcm.insert(pcm.end(), chunk.begin(), chunk.begin() + ptrdiff_t(got * 2));
                }
                return false;
            }
            if (!sound->rewind()) { if (!got) return false; }
            else sound_loop++;
            if (!got && sound_loop > 1 && sound_made == 0) return false;     // (a file with nothing in it)
        }
    }
    sound_made += got;
    std::lock_guard<std::mutex> hold(lock);
    if (gen != generation) return true;
    pcm.insert(pcm.end(), chunk.begin(), chunk.begin() + ptrdiff_t(got * 2));
    stats.sound_loops = sound_loop;
    return true;
}

// One more picture decoded and queued. At the end of the file: back to the start (rule 2), the next round's pictures
// due one length of the video later.
bool Player::State::more_picture(uint64_t gen) {
    // Behind the clock (a file this PC can't decode at its own rate, or the tests' fast-forward): pass over what's
    // already too late. More than a whole round behind: straight to the round the clock is in.
    {
        double now = -1;
        { std::lock_guard<std::mutex> hold(lock); if (clock_running) now = clock() - clock_start; }
        // (the clock is past the end before the decoder got there -- fast-forward: the length the file states will do)
        if (now >= 0 && !loop_measured && loop_length > 0 && now >= loop_length) loop_measured = true;
        if (now >= 0 && loop_measured && loop_length > 0) {
            const uint64_t round = uint64_t(now / loop_length);
            if (round > video_loop) {
                if (!video->rewind()) return false;
                video_loop = round; last_at = 0;
                std::lock_guard<std::mutex> hold(lock);
                if (gen == generation) stats.video_loops = video_loop;
            }
            now -= double(video_loop) * loop_length;
        }
        if (now - last_at > LATE_SLACK) {
            // Late twice while on the hardware decoder: it can't keep time on this PC right now (measured: reading
            // each picture back from a graphics card that's busy with something else fell under real time for 1080p60,
            // where the CPU did 4x to 12x). The CPU takes the video from here.
            if (video->info().hardware && ++late_on_hardware >= 2) {
                video->use_cpu();
                std::lock_guard<std::mutex> hold(lock);
                if (gen == generation) stats.hardware = false;
            }
            video->skip_to(now);
        }
    }
    auto p = std::make_shared<Picture>();
    if (!video->next(*p)) {
        if (!video->why().empty() && last_lasts == 0) {
            fprintf(stderr, "[media] the video %s\n", video->why().c_str()); fflush(stderr);
            std::lock_guard<std::mutex> hold(lock);
            if (gen == generation) video_eof = true;
            return false;
        }
        bool should_loop = true;
        {
            std::lock_guard<std::mutex> hold(lock);
            should_loop = (gen == generation) ? video_loop_enabled : false;
        }
        if (!should_loop) {
            std::lock_guard<std::mutex> hold(lock);
            if (gen == generation) video_eof = true;
            return false;
        }
        // The end. Its length, measured: the last picture's time and how long it lasts.
        if (!loop_measured && last_at + last_lasts > 0) { loop_length = last_at + last_lasts; loop_measured = true; }
        if (!loop_measured || !video->rewind()) { fprintf(stderr, "[media] the video can't go back to its start: %s\n", video->why().c_str()); fflush(stderr); return false; }
        video_loop++; last_at = 0;
        std::lock_guard<std::mutex> hold(lock);
        if (gen == generation) stats.video_loops = video_loop;
        return true;
    }
    last_at = p->at; last_lasts = p->lasts;
    p->at += double(video_loop) * loop_length * (loop_measured ? 1.0 : 0.0);
    std::lock_guard<std::mutex> hold(lock);
    if (gen != generation) return true;
    // (The decoder can also move to the CPU by itself, on a decode error at the hardware's end of a cut file: the log's last
    //  line says which one decoded. 2026-11-11, QA case 10b said "hardware decoder" after such a move.)
    stats.hardware = video->info().hardware;
    p->serial = ++serial;
    stats.pictures_decoded++;
    if (!clock_running) { clock_running = true; clock_start = clock(); }    // (the video's time starts with its first picture)
    queue.push_back(std::move(p));
    return true;
}

// The decoding thread's loop: takes up new requests, keeps sound and pictures
// decoded ahead of need (sound first, since a gap in it is heard at once),
// and closes the decoders once an entrance is over and its sound has faded.
void Player::State::run() {
    std::unique_lock<std::mutex> hold(lock);
    while (!quit) {
        if (request_new) {
            const Request r = request; const uint64_t gen = generation; request_new = false;
            hold.unlock(); open(r, gen); hold.lock();
            continue;
        }
        // The entrance is over: the picture's decoder goes now, the sound's once it has faded (or after three seconds,
        // if nothing's taking the sound: the tests' fast-forward has no speakers).
        if (!video_on && video) { hold.unlock(); video.reset(); hold.lock(); continue; }
        if (sound && sound_ending && (!sound_on || std::chrono::steady_clock::now() - ending_since > std::chrono::seconds(3))) {
            sound_on = false; pcm.clear();
            hold.unlock(); sound.reset(); hold.lock();
            continue;
        }
        const uint64_t gen = generation;
        const double in_hand = double(pcm_base + pcm.size() / 2) - play_at;
        const bool need_sound = sound && sound_on && !sound_ending && in_hand < SOUND_AHEAD * pcm_rate;
        const bool sound_low = need_sound && in_hand < SOUND_LOW * pcm_rate;
        const bool need_picture = video && video_on && int(queue.size()) < QUEUE_PICTURES;
        if (!need_sound && !need_picture) { wake.wait_for(hold, std::chrono::milliseconds(5)); continue; }
        hold.unlock();
        // The sound first: it's cheap, and a gap in it is heard at once. While it's low (the start, or after a long picture
        // step) only the sound is decoded, a tenth of a second a turn, until there's a second of it in hand.
        bool sound_ok = true, picture_ok = true;
        if (need_sound) sound_ok = more_sound(gen);
        if (need_picture && !sound_low) picture_ok = more_picture(gen);
        hold.lock();
        if (gen != generation) continue;
        if (!sound_ok) { sound_on = false; pcm.clear(); hold.unlock(); sound.reset(); hold.lock(); }
        if (!picture_ok) { video_on = false; queue.clear(); current.reset(); }
    }
}

}  // namespace arcade_media

// =========================================================================================================================
// The game's side: which file is whose, and the import the mod calls. Left out of the stand-alone test.
#ifndef ARCADE_MEDIA_STANDALONE
#include <cstdarg>
#include <future>
#include <map>
#include <set>
#include "ultramodern/ultramodern.hpp"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"

std::vector<std::pair<int, std::filesystem::path>> arcade_wrestlers_folders();      // (arcade_wrestlers.cpp: each folder wrestler's ID and folder, the built-ins' own folders too)
extern std::atomic_int wcw_viswaps_total;      // (ultramodern events.cpp: the game's pictures since it started)

namespace {
using namespace arcade_media;

// A whole number from an environment variable, or the fallback when it isn't
// set.
int env_number(const char* name, int fallback) { const char* e = getenv(name); return e && e[0] ? atoi(e) : fallback; }
// (vidfreeze 2026-11-28) The log lines of a thread running beside the others, made whole first and written in one go: stderr has no
// buffer, and a line printed in pieces was split by another thread's -- in QA the looker's lines cut the mod loader's "Loading mod"
// lines in two, and the report took the mods for not loaded.
void add(std::string& out, const char* format, ...) {
    char line[1024];
    va_list a; va_start(a, format); vsnprintf(line, sizeof line, format, a); va_end(a);
    out += line;
}
// Writes text to the error log and flushes it; empty text is skipped.
void say_all(const std::string& text) { if (!text.empty()) { fputs(text.c_str(), stderr); fflush(stderr); } }
// Whether entrance media is switched on (WCW_MEDIA, on by default). Read
// once.
bool media_on() { static const bool on = env_number("WCW_MEDIA", 1) != 0; return on; }

// The game's clock in seconds: 46,875,000 ticks a second (as main.cpp uses it). It runs faster in the tests'
// fast-forward and stops with the game, and the video with it.
double game_seconds() { return double(ultramodern::game_ticks_now()) / 46'875'000.0; }

// The one media player, made on first use and timed by the game's clock.
Player& player() { static Player p(game_seconds); return p; }
// Dedicated audio-only player for game song overrides (<game>/music/<N>.*) so replacing a song
// never cancels an active Titantron video playing on player().
Player& bgm_player() { static Player p(game_seconds); return p; }

struct SongOverride {
    std::filesystem::path file;
    float volume = 1.0f;
    bool loop = true;
};

std::mutex g_song_ovr_mtx;
bool g_song_ovr_scanned = false;
std::unordered_map<int, SongOverride> g_song_overrides;
std::atomic<bool> g_bgm_ever_started{ false };
std::atomic<bool> g_bgm_playing{ false };
std::atomic<int> g_bgm_song_id{ -1 };
std::atomic<float> g_bgm_vol_scale{ 1.0f };
std::atomic<float> g_bgm_track_gain{ 1.0f };

bool parse_song_id_str(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 0);
    if (!end || *end != '\0' || v <= 0 || v > 65535) return false;
    out = static_cast<int>(v);
    return true;
}

bool is_supported_audio_ext(const std::string& ext_lower) {
    return ext_lower == ".ogg" || ext_lower == ".mp3" || ext_lower == ".flac" || ext_lower == ".wav";
}

void ensure_song_overrides_scanned_locked() {
    if (g_song_ovr_scanned) return;
    g_song_ovr_scanned = true;
    const std::filesystem::path dir = arcade::program_folder() / "music";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return;

    // 1. Bare numbered audio files: music/<N>.(ogg|mp3|flac|wav), decimal or 0x-hex.
    //    Sort paths so priority order is deterministic across filesystems.
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string ext = entry.path().extension().string();
        for (char& c : ext) if (c >= 'A' && c <= 'Z') c = char(c + 32);
        if (!is_supported_audio_ext(ext)) continue;
        files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    for (const auto& fp : files) {
        int id = 0;
        if (!parse_song_id_str(fp.stem().string(), id)) continue;
        if (g_song_overrides.find(id) == g_song_overrides.end()) {
            g_song_overrides[id] = SongOverride{ fp, 1.0f, true };
        }
    }

    // 2. Optional music/songs.json manifest (overrides bare numbered files if both specify the same ID):
    //    { "1": "main_menu.mp3", "0x29": { "file": "raw.ogg", "volume": 0.9, "loop": true } }
    const std::filesystem::path manifest = dir / "songs.json";
    if (std::filesystem::is_regular_file(manifest, ec)) {
        std::ifstream f(manifest);
        const nlohmann::json j = f.good() ? nlohmann::json::parse(f, nullptr, false) : nlohmann::json();
        if (j.is_object()) {
            for (auto it = j.begin(); it != j.end(); ++it) {
                int id = 0;
                if (!parse_song_id_str(it.key(), id)) continue;
                SongOverride ovr{};
                std::string rel;
                if (it.value().is_string()) {
                    rel = it.value().get<std::string>();
                } else if (it.value().is_object()) {
                    if (it.value().contains("file") && it.value()["file"].is_string()) {
                        rel = it.value()["file"].get<std::string>();
                    }
                    if (it.value().contains("volume") && it.value()["volume"].is_number()) {
                        ovr.volume = std::clamp(it.value()["volume"].get<float>(), 0.0f, 2.0f);
                    }
                    if (it.value().contains("loop") && it.value()["loop"].is_boolean()) {
                        ovr.loop = it.value()["loop"].get<bool>();
                    }
                }
                if (rel.empty()) continue;
                std::filesystem::path fp(rel);
                if (fp.is_relative()) fp = dir / fp;
                if (std::filesystem::is_regular_file(fp, ec)) {
                    ovr.file = fp;
                    g_song_overrides[id] = std::move(ovr);
                } else {
                    std::fprintf(stderr, "[media] music/songs.json song %d: file not found: %s\n",
                                 id, arcade::shown(fp).c_str());
                }
            }
        }
    }
    if (!g_song_overrides.empty()) {
        std::fprintf(stderr, "[media] indexed %zu game song overrides from %s\n",
                     g_song_overrides.size(), arcade::shown(dir).c_str());
        std::fflush(stderr);
    }
}

// What one folder holds, found and tried once: 2026-11-12, the first time it's wanted (his entrance or song), not for
// every folder at the start. With 300 folders the start-up look took minutes, and the first entrance waited for all of
// it (the game stood still on the entrance screen: nolimits QA). Now a roster of any size costs nothing until a man
// enters, and then only his own folder is looked in.
// Changed for new features (Ultimate No Mercy): [vidfreeze 2026-11-28] The look is never made on the game's thread now. It was
// made in the very call that asks for his files (entrance_media, at his song's start): it opens each file and decodes a little
// of it, and the first time FFmpeg is needed it loads FFmpeg's DLLs too. The game's logic stood still while it did: 15 and 12 s
// in QA (freeze reports 2026-11-27 16:31 and 2026-11-28 01:31: the game's thread in avformat_open_input's file read, then in
// avformat_find_stream_info, under open_video <- files_of <- entrance_media <- the mod's tron_music <- play_entrance_music),
// with the disk busy with other reads; on a quiet disk the same file opens in milliseconds. Now a thread of its own (looker,
// below) makes every look, from the start, for every folder again -- but off the game's thread, at low priority, a folder the
// game has asked for going first: it lists each folder's media files (names only: quick), then tries them a folder at a time.
// The game's call only reads what it has found, and never waits for it.
struct Files {
    std::filesystem::path theme, video, pre_entrance;
    bool video_sound = false;
    bool pre_entrance_sound = false;
};
std::map<int, std::filesystem::path> folder_of;     // (by the wrestler's ID: every folder wrestler's and built-in's own folder, read at the start)
// The sound driver's ticks in a second: the unit of the fade the game gives func_800037BC. 60 is assumed, not measured:
// each stop logs the ticks it was given, so a test can time a real fade against it.
constexpr double SOUND_TICKS_PER_SECOND = 60.0;

std::atomic<bool> ever_started{ false };            // (the player, and its thread, are only made at the first entrance that needs them)

// A copy of a string with ASCII letters in lower case.
std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

// The files in `folder` called `name`.<anything>, but for the game's own formats and notes beside them. In name order,
// so the choice between theme.mp3 and theme.ogg is the same every time.
std::vector<std::filesystem::path> named(const std::filesystem::path& folder, const char* name) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::string ext = lower(entry.path().extension().string());
        if (lower(entry.path().stem().string()) != name || ext.empty() || ext == ".bin" || ext == ".meta" || ext == ".json" || ext == ".txt") continue;
        out.push_back(entry.path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

// One folder's media files, in the order they're tried: its themes, videos, and optional pre-entrance videos.
struct Candidates { std::vector<std::filesystem::path> themes, videos, pre_entrances; };
// Lists a wrestler folder's candidate theme, Titantron video, and optional pre_entrance video files.
Candidates names_in(const std::filesystem::path& folder) {
    Candidates c;
    // (2026-11-12: after the common formats, the game's own: theme.bin with its theme.meta, and video.bin. They used to go
    //  through the mod's 64-slot banks only; played here they're found by his ID like the rest, with no count to run out of.)
    c.themes = named(folder, "theme");
    std::error_code ec;
    if (std::filesystem::exists(folder / "theme.bin", ec) && std::filesystem::exists(folder / "theme.meta", ec)) c.themes.push_back(folder / "theme.bin");
    c.videos = named(folder, "titantron");
    for (const auto& v : named(folder, "video")) c.videos.push_back(v);
    if (std::filesystem::exists(folder / "video.bin", ec)) c.videos.push_back(folder / "video.bin");

    // Optional per-wrestler pre_entrance video: check wrestler.json["pre_entrance"] first, then pre_entrance.* in folder.
    const auto wj_path = folder / "wrestler.json";
    if (std::filesystem::is_regular_file(wj_path, ec)) {
        std::ifstream f(wj_path);
        const nlohmann::json j = f.good() ? nlohmann::json::parse(f, nullptr, false) : nlohmann::json();
        if (j.is_object() && j.contains("pre_entrance") && j["pre_entrance"].is_string()) {
            const std::string rel = j["pre_entrance"].get<std::string>();
            if (!rel.empty()) {
                std::filesystem::path p(rel);
                if (p.is_relative()) p = folder / p;
                if (std::filesystem::is_regular_file(p, ec)) c.pre_entrances.push_back(p);
            }
        }
    }
    for (const auto& pv : named(folder, "pre_entrance")) {
        if (std::find(c.pre_entrances.begin(), c.pre_entrances.end(), pv) == c.pre_entrances.end()) {
            c.pre_entrances.push_back(pv);
        }
    }
    return c;
}

// One folder's theme and video: the first of each that really decodes. One that doesn't is named in the log, and the
// old / stock path is used for it (rule 3: nothing changes for that wrestler). (vidfreeze: the looker thread's alone; its log lines
// go into `log`, for the looker to write in one go.)
Files look_in(const std::filesystem::path& folder, const Candidates& found, std::string& log) {
    Files f;
    const std::string where = folder.filename().string();
    for (const auto& file : found.themes) {
        std::string why;
        std::unique_ptr<MediaAudio> a = open_theme(file, why);
        int16_t some[2 * 1024];
        if (a && a->read(some, 1024) > 0) {
            f.theme = file;
            std::error_code ec;
            const bool old_too = file.extension() != ".bin" && std::filesystem::exists(folder / "theme.meta", ec);
            add(log, "[media] %s: %s is his theme (%s, %d Hz)%s\n", where.c_str(), file.filename().string().c_str(), a->decoder(), a->rate(), old_too ? "; theme.bin is there too: the new file is used" : "");
            break;
        }
        add(log, "[media] %s: %s %s: not used\n", where.c_str(), file.filename().string().c_str(), a ? "has no sound in it" : why.c_str());
    }
    for (const auto& file : found.videos) {
        std::string why;
        VideoOptions quick; quick.hardware = false; quick.cpu_threads = 1;      // (only to see that it decodes)
        std::unique_ptr<MediaVideo> v = open_video(file, quick, why);
        Picture first;
        if (v && v->next(first)) {
            f.video = file;
            std::string sound_why;
            std::unique_ptr<MediaAudio> a = v->info().has_sound ? open_video_sound(file, sound_why) : nullptr;
            int16_t some[2 * 1024];
            f.video_sound = a && a->read(some, 1024) > 0;
            std::error_code ec;
            const bool old_too = file.extension() != ".bin" && std::filesystem::exists(folder / "video.bin", ec);
            add(log, "[media] %s: %s is his Titantron video (%s %dx%d, %s)%s\n", where.c_str(), file.filename().string().c_str(), v->info().codec.c_str(), v->info().width, v->info().height,
                    f.video_sound ? "with sound" : "silent", old_too ? "; video.bin is there too: the new file is used" : "");
            break;
        }
        add(log, "[media] %s: %s %s: not used\n", where.c_str(), file.filename().string().c_str(), v ? v->why().c_str() : why.c_str());
    }
    for (const auto& file : found.pre_entrances) {
        std::string why;
        VideoOptions quick; quick.hardware = false; quick.cpu_threads = 1;
        std::unique_ptr<MediaVideo> v = open_video(file, quick, why);
        Picture first;
        if (v && v->next(first)) {
            f.pre_entrance = file;
            std::string sound_why;
            std::unique_ptr<MediaAudio> a = v->info().has_sound ? open_video_sound(file, sound_why) : nullptr;
            int16_t some[2 * 1024];
            f.pre_entrance_sound = a && a->read(some, 1024) > 0;
            add(log, "[media] %s: %s is his pre-entrance video (%s %dx%d, %s)\n",
                where.c_str(), file.filename().string().c_str(), v->info().codec.c_str(),
                v->info().width, v->info().height, f.pre_entrance_sound ? "with sound" : "silent");
            break;
        }
        add(log, "[media] %s: pre-entrance %s %s: not used\n",
            where.c_str(), file.filename().string().c_str(), v ? v->why().c_str() : why.c_str());
    }
    return f;
}



// Logs the playback counters with a label saying when; nothing is logged if
// nothing has played.
void say_stats(const char* when) {
    const PlayerStats st = player().stats();
    if (!st.pictures_decoded && !st.sound_frames_mixed) return;
    fprintf(stderr, "[media] %s: pictures decoded %llu, shown %llu, passed over %llu; video loops %llu; sound loops %llu, pulled back to the picture %llu times, ran dry %llu times; %s\n", when,
            (unsigned long long)st.pictures_decoded, (unsigned long long)st.pictures_shown, (unsigned long long)st.pictures_late, (unsigned long long)st.video_loops,
            (unsigned long long)st.sound_loops, (unsigned long long)st.sound_resyncs, (unsigned long long)st.sound_starved, st.hardware ? "hardware decoder" : "CPU decoder");
    fflush(stderr);
}

std::atomic<bool> playing{ false };
std::atomic<int> g_entrant_id{ -1 };

Player& wall_player() { static Player* p = new Player(game_seconds); return *p; }
Player& arena_wall_player() { static Player* p = new Player(game_seconds); return *p; }
Player& banner_player() { static Player* p = new Player(game_seconds); return *p; }
std::atomic<bool> wall_playing{ false }, wall_is_wrestler{ false }, arena_wall_playing{ false }, banner_playing{ false };

// Looks up optional per-wrestler walltron.* or banner.* video (top-level first, then wwe13\ subfolder), cached per wrestler ID.
std::filesystem::path wrestler_stage_movie(int id, const char* stem) {
    if (id < 0) return {};
    static std::mutex mtx;
    static std::map<std::pair<int, std::string>, std::filesystem::path> cache;
    const std::pair<int, std::string> key{ id, stem };
    {
        std::lock_guard<std::mutex> hold(mtx);
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
    }
    std::filesystem::path found;
    auto fit = folder_of.find(id);
    if (fit != folder_of.end()) {
        auto try_dir = [&](const std::filesystem::path& dir) -> std::filesystem::path {
            const auto list = named(dir, stem);
            return list.empty() ? std::filesystem::path{} : list.front();
        };
        found = try_dir(fit->second);
        if (found.empty()) {
            std::error_code ec;
            const std::filesystem::path sub = fit->second / "wwe13";
            if (std::filesystem::is_directory(sub, ec)) found = try_dir(sub);
        }
    }
    std::lock_guard<std::mutex> hold(mtx);
    cache[key] = found;
    return found;
}

// ---- the looker: every look at a folder's files, off the game's thread (vidfreeze 2026-11-28) ------------------------------
// What it has found, shared with the game's thread. The lock is held only to read or change these: never while a file is
// listed, opened or decoded, so the game's thread can't be held up behind one.
struct Looks {
    std::mutex lock;
    std::map<int, Files> tried;          // (by ID: his theme and video, tried -- the first of each that decodes; none: empty)
    std::map<int, Candidates> listed;    // (by ID: his media files' names, not tried yet. A folder with none is never here)
    bool all_listed = false;             // (every folder's names are in: an ID in neither map has no media files)
    std::deque<int> wanted;              // (asked for by the game before they were tried: they're tried next)
};
// The shared state of the file-looking thread. It is deliberately never
// freed, as that thread may still be at a file when the game closes.
Looks& looks() { static Looks* l = new Looks; return *l; }     // (never freed: the looker may still be at a file as the game closes)

// Seconds elapsed since a point in time.
double seconds_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// The looker's thread, made at the start (arcade_media_register_exports). First every folder's media files are listed --
// names only, quick -- so a man asked for at once still gets them. Then each folder that has any is tried (look_in: the
// same choice as before), one at a time, in ID order, a man the game has asked for (wanted) going first. When all are
// tried the thread ends. Low priority: the game's own threads come first. It begins with the game's first picture, not before:
// the start (the mods loaded, the game's own files read) goes as it did, with no reads of the looker's beside it, and its log
// lines can't fall among the start's (QA 2026-11-28: they cut the "Loading mod" lines). An entrance is always far later.
void looker(std::vector<std::pair<int, std::filesystem::path>> folders) {
    ultramodern::set_native_thread_name("Media looker");
    ultramodern::set_native_thread_priority(ultramodern::ThreadPriority::Low);
    while (wcw_viswaps_total.load() <= 0) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    Looks& looks_ = looks();
    const auto t0 = std::chrono::steady_clock::now();
    size_t with_files = 0;
    for (const auto& [id, folder] : folders) {
        Candidates c = names_in(folder);
        if (c.themes.empty() && c.videos.empty()) continue;
        std::lock_guard<std::mutex> hold(looks_.lock);
        looks_.listed[id] = std::move(c);
        with_files++;
    }
    { std::lock_guard<std::mutex> hold(looks_.lock); looks_.all_listed = true; }
    std::string log;
    add(log, "[media] %zu of %zu wrestler folders have a theme or video file (listed in %.2f s, from the game's first picture); each is tried in turn on the looker's thread, a man the game asks for first\n",
        with_files, folders.size(), seconds_since(t0));
    size_t next = 0, tried = 0, first_asked = 0;
    // (QA only: WCW_MEDIA_TEST_LOOK_DELAY=N makes the looker try each folder holding a file in a common format (not the game's own
    //  .bin) N ms late -- a disk far slower than any real one -- so a test can prove the game never waits for it, and play the
    //  files a man is asked for before they're tried. 0: off.)
    const int test_delay = env_number("WCW_MEDIA_TEST_LOOK_DELAY", 0);
    if (test_delay > 0) add(log, "[media] (QA) WCW_MEDIA_TEST_LOOK_DELAY: each folder with a common-format file is tried %d ms late\n", test_delay);
    say_all(log);
    std::unordered_map<int, const std::filesystem::path*> folder_by_id;
    folder_by_id.reserve(folders.size());
    for (const auto& [k, f] : folders) folder_by_id.emplace(k, &f);
    for (;;) {
        int id = -1; std::filesystem::path folder; Candidates c;
        {
            std::lock_guard<std::mutex> hold(looks_.lock);
            while (id < 0 && !looks_.wanted.empty()) {
                const int w = looks_.wanted.front(); looks_.wanted.pop_front();
                if (looks_.listed.count(w)) { id = w; first_asked++; }
            }
            while (id < 0 && next < folders.size()) { const int k = folders[next++].first; if (looks_.listed.count(k)) id = k; }
            if (id < 0) break;
            c = looks_.listed[id];
        }
        if (const auto it = folder_by_id.find(id); it != folder_by_id.end()) folder = *it->second;
        if (test_delay > 0) {
            bool common = false;
            for (const auto* list : { &c.themes, &c.videos }) for (const auto& p : *list) if (lower(p.extension().string()) != ".bin") common = true;
            if (common) std::this_thread::sleep_for(std::chrono::milliseconds(test_delay));
        }
        std::string found;
        Files f = look_in(folder, c, found);
        say_all(found);
        std::lock_guard<std::mutex> hold(looks_.lock);
        looks_.tried[id] = std::move(f);
        looks_.listed.erase(id);
        tried++;
    }
    std::string done;
    add(done, "[media] the looker is done: %zu folders' files tried (%zu of them asked for by the game first), %.2f s from the game's first picture\n", tried, first_asked, seconds_since(t0));
    say_all(done);
}

// The files for a wrestler's entrance (none: both empty). variant_name is for the named variants planned (wrestler:variant,
// any name, any number, each able to have its own theme or video): not used yet. Today a variant is a wrestler of his own,
// with his own ID and his own folder (mod variants.c), so his ID alone finds his files.
// (vidfreeze 2026-11-28) Only what the looker has found: nothing is opened here, and this never waits for the looker. A man
// whose files the looker hasn't tried yet (asked for in the first seconds after the start, or with a big roster still being
// tried) is moved to the front of its queue, and this once the first of his files is taken untried -- what the look picks,
// unless that file doesn't decode (the player then says so in the log and plays the rest), and a video's sound is taken to
// be there unless it's the game's own video.bin (which has none). The log says when that happens.
Files files_of(int id, const std::string& variant_name) {
    (void)variant_name;
    if (!folder_of.count(id)) return Files{};          // (not a folder wrestler)
    Looks& looks_ = looks();
    Files untried; bool early = false, unlisted = false, say = false;
    static std::set<int> said;                           // (each said once; under the lock, as the game has more than one thread)
    {
        std::lock_guard<std::mutex> hold(looks_.lock);
        const auto t = looks_.tried.find(id);
        if (t != looks_.tried.end()) return t->second;
        const auto c = looks_.listed.find(id);
        if (c == looks_.listed.end()) {
            if (looks_.all_listed) return Files{};       // (no media files in his folder)
            unlisted = true;                             // (the looker hasn't listed his folder yet: none this time)
        } else {
            if (std::find(looks_.wanted.begin(), looks_.wanted.end(), id) == looks_.wanted.end()) looks_.wanted.push_back(id);
            if (!c->second.themes.empty()) untried.theme = c->second.themes.front();
            if (!c->second.videos.empty()) { untried.video = c->second.videos.front(); untried.video_sound = lower(untried.video.extension().string()) != ".bin"; }
            if (!c->second.pre_entrances.empty()) { untried.pre_entrance = c->second.pre_entrances.front(); untried.pre_entrance_sound = true; }
            early = true;
        }
        say = said.insert(id * 2 + (unlisted ? 1 : 0)).second;
    }
    if (say) {
        const std::string where = folder_of.at(id).filename().string();
        std::string line;
        if (unlisted) add(line, "[media] %s: asked for before his folder was listed: nothing of his this time\n", where.c_str());
        else if (early) add(line, "[media] %s: asked for before his files were tried: %s%s%s taken untried, his folder tried next\n", where.c_str(),
                            untried.theme.filename().string().c_str(), (!untried.theme.empty() && !untried.video.empty()) ? " and " : "", untried.video.filename().string().c_str());
        say_all(line);
    }
    return untried;
}

// recomp_arcade_entrance_media(id, variant, on) -> bits: 1 a native theme plays, 2 a native video, 4 the video's own sound.
// on = 1: the entering wrestler's song starts (mod tron.c tron_music(1)); id is his ID; variant: bit 0 his song alone
// (2026-11-12: a run-in's or the winner's, mod media.c), the other bits kept for the named variants to come (0). on = 0: his song stops or fades (tron_music(0)); then id is the fade's length in
// the sound driver's ticks, as the game gave it to func_800037BC (0: at once), and variant isn't used.
// Changed for new features (Ultimate No Mercy): [bigshow 2026-11-26] on = 2: only asked -- the bits his folder's files would
// play (the same bits), nothing started or stopped. The mod's song lookup asks it for a man whose own song never reaches
// func_800037EC (none, or one of the game's streamed music files: mod media.c media_song_for_folder).
std::atomic<bool> g_show_theme_playing{ false };

int32_t entrance_media_impl(int32_t id, int32_t variant, int32_t on) {
    if (!media_on()) return 0;
    if (on == 2) {
        const Files his = files_of(id & 0xFFFF, std::string());
        return (his.theme.empty() ? 0 : PLAYS_THEME) | (his.video.empty() ? 0 : PLAYS_VIDEO) |
               (his.theme.empty() && !his.video.empty() && his.video_sound ? PLAYS_VIDEO_SOUND : 0);
    }
    if (!on) {
        // QA-20: Do NOT let N64 BGM-silence calls (media_play_song(0) -> tron_music_stop -> music_off)
        // kill an actively playing host show-opening theme (e.g. WCW Monday Nitro)!
        if (g_show_theme_playing.load(std::memory_order_acquire)) return 0;
        g_entrant_id = -1;
        if (playing.exchange(false)) {
            say_stats("entrance media stopped");
            fprintf(stderr, "[media] the game's song stops over %d ticks: taken as %.2f s\n", id, double(id) / SOUND_TICKS_PER_SECOND);
            player().stop(std::clamp(double(id) / SOUND_TICKS_PER_SECOND, 0.0, 10.0));
        }
        return 0;
    }
    g_show_theme_playing.store(false, std::memory_order_release);

    Files use = files_of(id & 0xFFFF, std::string());
    // 2026-11-12: variant bit 0 = his song only, no video (the mod: a Rumble run-in's song, the winner's song after the bell,
    // which the game plays in the ring, not on the entrance screen). His theme file, or nothing: a video's own sound
    // isn't taken without its picture.
    const bool sound_only = (variant & 1) != 0;
    if (!sound_only) g_entrant_id = (id & 0xFFFF);
    if (sound_only) { use.video.clear(); use.video_sound = false; }
    if (use.theme.empty() && use.video.empty()) {
        if (playing.exchange(false)) player().stop(0);       // (the man before him had files: they don't play on)
        return 0;
    }
    VideoOptions options;
    options.hardware = env_number("WCW_MEDIA_HW", 1) != 0;
    options.max_width = env_number("WCW_MEDIA_MAXW", 1024);
    // (QA only, 2026-11-11: WCW_MEDIA_TEST_FAIL_HW=N makes the hardware decoder "fail" after N pictures, so the move to the CPU
    //  part-way through -- the step that silenced the theme before SOUND_AHEAD was raised -- can be tested on purpose. 0: off.)
    options.test_fail_hardware_after = env_number("WCW_MEDIA_TEST_FAIL_HW", 0);
    const int bits = player().start(use.theme, use.video, use.video_sound, options);
    playing = true; ever_started = true;
    if ((bits & (PLAYS_THEME | PLAYS_VIDEO_SOUND)) != 0) {
        arcade_media_stop_song_override(0);
    }
    (void)variant;
    // (Neither a theme nor the video's sound: the game's own song plays. Either of them: the game's song is the silent one.)
    fprintf(stderr, "[media] %s of 0x%04X: %s%s%s\n", sound_only ? "song" : "entrance", id & 0xFFFF,
            (bits & PLAYS_THEME) ? "native theme" : (bits & PLAYS_VIDEO_SOUND) ? "the game's song silent" : "the game's own song",
            (bits & PLAYS_VIDEO) ? ", native video" : "", (bits & PLAYS_VIDEO_SOUND) ? " with its own sound" : (bits & PLAYS_VIDEO) ? " (silent)" : "");
    fflush(stderr);
    return bits;
}

// Mod export wrapping entrance_media_impl: wrestler ID, variant and on/off
// in, flags out.
void entrance_media(uint8_t* rdram, recomp_context* ctx) {
    const int32_t id = _arg<0, int32_t>(rdram, ctx), variant = _arg<1, int32_t>(rdram, ctx), on = _arg<2, int32_t>(rdram, ctx);
    _return<int32_t>(ctx, entrance_media_impl(id, variant, on));
}
}  // namespace

// Native-call twin of the entrance_media export.
int32_t arcade_entrance_media_native(int32_t id, int32_t variant, int32_t on) {
    return entrance_media_impl(id, variant, on);
}

// Adds the entrance media's sound to the game's output. Does nothing until
// something has been played; after a stop it still runs so the fade can
// finish. WCW_MEDIA_VOLUME (0..200 percent) scales it.
void arcade_media_mix(int16_t* buf, size_t frames, uint32_t rate, float main_volume) {
    static const float level = float(std::clamp(env_number("WCW_MEDIA_VOLUME", 100), 0, 200)) / 100.0f;
    if (ever_started) {
        player().mix(buf, frames, rate, main_volume * level);
    }
    if (g_bgm_ever_started) {
        const float bgm_vol = main_volume * level * g_bgm_vol_scale.load(std::memory_order_relaxed) * g_bgm_track_gain.load(std::memory_order_relaxed);
        bgm_player().mix(buf, frames, rate, bgm_vol);
    }
}

bool arcade_media_has_song_override(int song_id) {
    if (!media_on() || song_id <= 0) return false;
    std::lock_guard<std::mutex> lk(g_song_ovr_mtx);
    ensure_song_overrides_scanned_locked();
    return g_song_overrides.find(song_id) != g_song_overrides.end();
}

bool arcade_media_play_song_override(int song_id, float vol_scale) {
    if (!media_on() || song_id <= 0) return false;
    SongOverride ovr{};
    {
        std::lock_guard<std::mutex> lk(g_song_ovr_mtx);
        ensure_song_overrides_scanned_locked();
        auto it = g_song_overrides.find(song_id);
        if (it == g_song_overrides.end()) return false;
        ovr = it->second;
    }
    VideoOptions opts;
    opts.hardware = false;
    opts.loop_sound = ovr.loop;
    g_bgm_vol_scale.store(std::clamp(vol_scale, 0.0f, 1.0f), std::memory_order_relaxed);
    g_bgm_track_gain.store(ovr.volume, std::memory_order_relaxed);
    const int bits = bgm_player().start(ovr.file, {}, false, opts);
    if ((bits & PLAYS_THEME) != 0) {
        g_bgm_playing.store(true, std::memory_order_release);
        g_bgm_ever_started.store(true, std::memory_order_release);
        g_bgm_song_id.store(song_id, std::memory_order_relaxed);
        std::fprintf(stderr, "[media] song %d overridden -> %s (loop=%d vol=%.2f)\n",
                     song_id, arcade::shown(ovr.file).c_str(), ovr.loop ? 1 : 0, ovr.volume);
        std::fflush(stderr);
        return true;
    }
    return false;
}

bool arcade_media_play_bgm_file(const std::filesystem::path& file, float vol_scale, float gain, bool loop) {
    if (!media_on() || file.empty()) return false;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) return false;
    VideoOptions opts;
    opts.hardware = false;
    opts.loop_sound = loop;
    g_bgm_vol_scale.store(std::clamp(vol_scale, 0.0f, 1.0f), std::memory_order_relaxed);
    g_bgm_track_gain.store(std::clamp(gain, 0.0f, 2.0f), std::memory_order_relaxed);
    const int bits = bgm_player().start(file, {}, false, opts);
    if ((bits & PLAYS_THEME) != 0) {
        g_bgm_playing.store(true, std::memory_order_release);
        g_bgm_ever_started.store(true, std::memory_order_release);
        g_bgm_song_id.store(-2, std::memory_order_relaxed);
        std::fprintf(stderr, "[media] arena BGM playing -> %s (loop=%d gain=%.2f)\n",
                     arcade::shown(file).c_str(), loop ? 1 : 0, gain);
        std::fflush(stderr);
        return true;
    }
    return false;
}

void arcade_media_stop_song_override(int fade_ticks) {
    if (g_bgm_playing.exchange(false, std::memory_order_acq_rel)) {
        const double fade_s = std::clamp(double(std::max(0, fade_ticks)) / SOUND_TICKS_PER_SECOND, 0.0, 10.0);
        bgm_player().stop(fade_s);
        g_bgm_song_id.store(-1, std::memory_order_relaxed);
    }
}

bool arcade_media_song_override_playing() {
    return g_bgm_playing.load(std::memory_order_acquire);
}

void arcade_media_set_bgm_volume_scale(float scale) {
    g_bgm_vol_scale.store(std::clamp(scale, 0.0f, 1.0f), std::memory_order_relaxed);
}

// Whether an entrance video is being shown now.
bool arcade_media_video_on() { return playing && player().video_playing(); }
// The video picture to draw this frame, or null.
std::shared_ptr<const arcade_media::Picture> arcade_media_video_picture() { return playing ? player().picture_now() : nullptr; }

void arcade_media_sync_stage_screens(const std::filesystem::path& arena_wall, const std::filesystem::path& arena_banner, bool active, bool entrant_active) {
    if (!media_on()) return;
    static std::mutex sync_mtx;
    static std::filesystem::path cur_wall, cur_arena_wall, cur_banner;
    std::filesystem::path want_wall, want_arena_wall, want_banner;
    bool wrestler_wall = false;
    if (active) {
        const int eid = entrant_active ? g_entrant_id.load() : -1;
        if (eid >= 0) {
            want_wall = wrestler_stage_movie(eid, "walltron");
            want_banner = wrestler_stage_movie(eid, "banner");
        }
        wrestler_wall = !want_wall.empty();
        if (want_wall.empty()) want_wall = arena_wall;
        // Keep the arena's stock MOV stream active separately only when a wrestler MVSW overrides wall_player,
        // so pid 807 (arena stock minitron) never slices a wrestler's MVSW video.
        want_arena_wall = wrestler_wall ? arena_wall : std::filesystem::path{};
        if (want_banner.empty()) want_banner = arena_banner;
    }
    wall_is_wrestler.store(wrestler_wall);
    std::lock_guard<std::mutex> hold(sync_mtx);
    if (want_wall != cur_wall) {
        cur_wall = want_wall;
        if (cur_wall.empty()) {
            if (wall_playing.exchange(false)) wall_player().stop(0);
        } else {
            VideoOptions opts; opts.hardware = false; opts.cpu_threads = 1; opts.max_width = 512;
            wall_player().start({}, cur_wall, false, opts);
            wall_playing = true;
        }
    }
    if (want_arena_wall != cur_arena_wall) {
        cur_arena_wall = want_arena_wall;
        if (cur_arena_wall.empty()) {
            if (arena_wall_playing.exchange(false)) arena_wall_player().stop(0);
        } else {
            VideoOptions opts; opts.hardware = false; opts.cpu_threads = 1; opts.max_width = 512;
            arena_wall_player().start({}, cur_arena_wall, false, opts);
            arena_wall_playing = true;
        }
    }
    if (want_banner != cur_banner) {
        cur_banner = want_banner;
        if (cur_banner.empty()) {
            if (banner_playing.exchange(false)) banner_player().stop(0);
        } else {
            VideoOptions opts; opts.hardware = false; opts.cpu_threads = 1; opts.max_width = 512;
            banner_player().start({}, cur_banner, false, opts);
            banner_playing = true;
        }
    }
}

std::shared_ptr<const arcade_media::Picture> arcade_media_wall_picture() {
    return wall_playing ? wall_player().picture_now() : nullptr;
}

bool arcade_media_wall_is_wrestler() {
    return wall_playing.load() && wall_is_wrestler.load();
}

std::shared_ptr<const arcade_media::Picture> arcade_media_arena_wall_picture() {
    if (wall_is_wrestler.load()) return arena_wall_playing ? arena_wall_player().picture_now() : nullptr;
    return wall_playing ? wall_player().picture_now() : nullptr;
}

std::shared_ptr<const arcade_media::Picture> arcade_media_banner_picture() {
    return banner_playing ? banner_player().picture_now() : nullptr;
}

// Extracts one WM2000 music-bank sound (32=RAW/PPV, 41=Sunday Night HeAT, 16=Royal Rumble)
// directly from the player's WM2000 ROM into a cached 16-bit PCM WAV in content/show_themes/.
static bool extract_wm2000_show_theme_wav(int sound_id, const std::filesystem::path& out_wav) {
    try {
        ri::Roms roms(arcade::program_folder() / "roms");
        auto rom = roms.rom("wm2000");
        if (!rom || rom->size() < 0x1500000u) return false;

        ri::Bytes img(ri::IMAGE_SIZE, 0);
        const ri::BankAt ba = ri::bank_place(img, *rom, "wm2000");
        auto r32 = [&](uint32_t a) -> uint32_t {
            a &= 0x7FFFFFu;
            return (a + 4u <= img.size()) ? ri::be32(&img[a]) : 0u;
        };
        auto r16 = [&](uint32_t a) -> uint16_t {
            a &= 0x7FFFFFu;
            return (a + 2u <= img.size()) ? ri::be16(&img[a]) : 0u;
        };

        const uint32_t WB = ba.B, WC = ba.C;
        const uint32_t wp = r32(WB + 0x18u + 8u * static_cast<uint32_t>(sound_id));
        if (!wp) return false;
        int at = -1;
        for (uint32_t i = 0; i < 24u; i++) {
            if (img[(wp + i) & 0x7FFFFFu] == 0x81u) { at = static_cast<int>(i); break; }
        }
        if (at < 0 || at + 1 >= 24) return false;
        const uint32_t inst_idx = img[(wp + static_cast<uint32_t>(at) + 1u) & 0x7FFFFFu];
        const uint32_t ni = r16(r32(WB + 0x14u) + 2u * inst_idx);
        const uint32_t e = r32(r32(WC + 0x2Cu) + 4u * ni);
        if (!e) return false;

        const uint32_t base = r32(e);
        const uint32_t len = r32(e + 4u);
        const uint32_t book_addr = r32(e + 0x10u);
        const uint32_t loop_addr = r32(e + 0x0Cu);
        const uint32_t tune_bits = r32(r32(WC + 0x28u) + 4u * ni);
        float tf = 0.0f;
        std::memcpy(&tf, &tune_bits, 4);
        const double src_rate = 28818.9 * std::pow(2.0, (double(tf) + 48.0) / 12.0);
        const uint32_t wav_rate = static_cast<uint32_t>(std::clamp(std::lround(src_rate), 6000L, 48000L));

        const uint32_t b0 = std::min<uint32_t>(base, static_cast<uint32_t>(rom->size()));
        const uint32_t b1 = std::min<uint32_t>(base + len, static_cast<uint32_t>(rom->size()));
        if (b1 <= b0) return false;
        ri::Bytes adpcm(rom->begin() + b0, rom->begin() + b1);
        const int32_t order = ri::s32(r32(book_addr));
        const int32_t npred = ri::s32(r32(book_addr + 4u));
        if (order <= 0 || order > 4 || npred <= 0 || npred > 8) return false;
        const size_t book_sz = static_cast<size_t>(8 + order * npred * 16);
        ri::Bytes book(book_sz, 0);
        std::memcpy(book.data(), &img[book_addr & 0x7FFFFFu], book_sz);

        const size_t n_whole = (adpcm.size() / 9u) * 16u;
        if (n_whole == 0u) return false;
        std::vector<int16_t> pcm = ri::vadpcm_decode(adpcm, book, n_whole);
        if (loop_addr) {
            const uint32_t loop1 = r32(loop_addr + 4u);
            if (loop1 > 0u && loop1 < pcm.size()) pcm.resize(loop1);
        }

        // Write clean 16-bit mono PCM WAV atomically.
        std::error_code ec;
        std::filesystem::create_directories(out_wav.parent_path(), ec);
        const std::filesystem::path tmp = out_wav.string() + ".tmp";
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const uint32_t data_bytes = static_cast<uint32_t>(pcm.size() * 2u);
        const uint32_t riff_size = 36u + data_bytes;
        const uint32_t fmt_size = 16u;
        const uint16_t audio_fmt = 1u, channels = 1u, block_align = 2u, bits_per_sample = 16u;
        const uint32_t byte_rate = wav_rate * 2u;
        out.write("RIFF", 4); out.write(reinterpret_cast<const char*>(&riff_size), 4);
        out.write("WAVE", 4);
        out.write("fmt ", 4); out.write(reinterpret_cast<const char*>(&fmt_size), 4);
        out.write(reinterpret_cast<const char*>(&audio_fmt), 2);
        out.write(reinterpret_cast<const char*>(&channels), 2);
        out.write(reinterpret_cast<const char*>(&wav_rate), 4);
        out.write(reinterpret_cast<const char*>(&byte_rate), 4);
        out.write(reinterpret_cast<const char*>(&block_align), 2);
        out.write(reinterpret_cast<const char*>(&bits_per_sample), 2);
        out.write("data", 4); out.write(reinterpret_cast<const char*>(&data_bytes), 4);
        out.write(reinterpret_cast<const char*>(pcm.data()), static_cast<std::streamsize>(data_bytes));
        out.close();
        if (!out) { std::filesystem::remove(tmp, ec); return false; }
        std::filesystem::rename(tmp, out_wav, ec);
        if (ec) { std::filesystem::remove(tmp, ec); return false; }
        std::fprintf(stderr, "[media] extracted WM2000 show theme sound %d (%zu samples @ %u Hz) -> %s\n",
                     sound_id, pcm.size(), wav_rate, arcade::shown(out_wav).c_str());
        return true;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "[media] WM2000 show theme extract %d failed: %s\n", sound_id, ex.what());
        return false;
    }
}

bool arcade_media_play_show_theme_native(const char* theme_key) {
    if (!media_on() || !theme_key || !*theme_key) return false;
    const std::string key(theme_key);
    const std::filesystem::path dir = arcade::program_folder() / "content" / "show_themes";
    std::error_code ec;

    // 1. User custom override (<key>.ogg/.mp3/.flac/.wav) always wins.
    std::filesystem::path track;
    for (const char* ext : { ".ogg", ".mp3", ".flac", ".wav" }) {
        const auto custom = dir / (key + ext);
        if (std::filesystem::is_regular_file(custom, ec)) { track = custom; break; }
    }

    // 2. Era-authentic 28 kHz stereo WWE '13 show themes (only where WWE '13 has the genuine Attitude Era track:
    //    Royal Rumble '99 "No Chance in Hell" and WCW Nitro; RAW IS WAR uses No Mercy's own built-in song 0x29!).
    if (track.empty() && (key == "rumble" || key == "nitro")) {
        const auto w13 = dir / ("wwe13_" + key + ".ogg");
        if (std::filesystem::is_regular_file(w13, ec)) {
            track = w13;
        }
    }

    // 3. Authentic WCW/nWo Revenge N64 ROM Nitro theme fallback if WWE '13 disc isn't present.
    if (track.empty() && key == "nitro") {
        const auto rev_dir = arcade::program_folder() / "content" / "game_bgm" / "revenge";
        for (const char* cand : { "bgm_0218_hq2.wav", "bgm_0218.wav" }) {
            const auto p = rev_dir / cand;
            if (std::filesystem::is_regular_file(p, ec)) { track = p; break; }
        }
    }

    // 4. Authentic WM2000 N64 ROM fallback for Sunday Night HeAT (sound 41) & Royal Rumble (sound 16).
    //    For "raw" / "ppv" / "mania", return false so nm_show_opening.cpp plays WWF No Mercy's own built-in
    //    native Attitude Era RAW IS WAR ("Thorn in Your Eye") track (song 0x29) directly from the base ROM!
    if (track.empty() && (key == "heat" || key == "rumble")) {
        const int sound_id = (key == "heat") ? 41 : 16;
        track = dir / ("wm2000_" + key + ".wav");
        if (!std::filesystem::is_regular_file(track, ec)) {
            if (!extract_wm2000_show_theme_wav(sound_id, track)) return false;
        }
    }
    if (track.empty()) return false;

    VideoOptions opts;
    opts.hardware = false;
    const int bits = player().start(track, {}, false, opts);
    if ((bits & PLAYS_THEME) != 0) {
        arcade_media_stop_song_override(0);
        g_entrant_id = -1;
        g_show_theme_playing.store(true, std::memory_order_release);
        playing = true;
        ever_started = true;
        std::fprintf(stderr, "[media] show opening theme '%s' playing (%s)\n",
                     key.c_str(), arcade::shown(track).c_str());
        return true;
    }
    return false;
}

void arcade_media_stop_show_theme_native(double fade_seconds) {
    g_show_theme_playing.store(false, std::memory_order_release);
    if (playing.exchange(false)) {
        g_entrant_id = -1;
        player().stop(std::clamp(fade_seconds, 0.0, 5.0));
    }
}

namespace {
std::atomic<bool> g_pre_entrance_active{ false };
std::chrono::steady_clock::time_point g_pre_entrance_started;
}  // namespace

// Checks whether wrestler folder `id` has a valid decodable pre_entrance.* video (or falls back to quick disk probe if looker hasn't reached it yet).
bool arcade_media_has_pre_entrance(int wrestler_id) {
    if (!media_on() || wrestler_id <= 0) return false;
    const Files f = files_of(wrestler_id, "");
    if (!f.pre_entrance.empty()) return true;
    // If looker hasn't scanned this folder yet, check candidates quickly by filename so first-entrance works reliably.
    const auto it = folder_of.find(wrestler_id);
    if (it == folder_of.end()) return false;
    const Candidates c = names_in(it->second);
    return !c.pre_entrances.empty();
}

// Starts one-shot full-screen playback of wrestler `id`'s pre_entrance.* video (and embedded audio if present).
bool arcade_media_start_pre_entrance(int wrestler_id) {
    if (!media_on() || wrestler_id <= 0) return false;
    Files f = files_of(wrestler_id, "");
    if (f.pre_entrance.empty()) {
        const auto it = folder_of.find(wrestler_id);
        if (it == folder_of.end()) return false;
        const Candidates c = names_in(it->second);
        if (c.pre_entrances.empty()) return false;
        std::string log;
        f = look_in(it->second, c, log);
        if (!log.empty()) { fputs(log.c_str(), stderr); fflush(stderr); }
        if (f.pre_entrance.empty()) return false;
    }
    arcade_media_stop_song_override(0);
    VideoOptions opts;
    opts.loop_video = false;
    opts.loop_sound = false;
    const int bits = player().start({}, f.pre_entrance, f.pre_entrance_sound, opts);
    if ((bits & PLAYS_VIDEO) == 0) return false;
    g_entrant_id = wrestler_id;
    playing = true;
    ever_started = true;
    g_pre_entrance_started = std::chrono::steady_clock::now();
    g_pre_entrance_active.store(true, std::memory_order_release);
    std::fprintf(stderr, "[media] pre-entrance started for wrestler 0x%04X (%s, sound=%d)\n",
                 wrestler_id, arcade::shown(f.pre_entrance).c_str(), int(f.pre_entrance_sound));
    return true;
}

// Stops any active pre-entrance video/audio immediately and restores clean state.
void arcade_media_stop_pre_entrance() {
    if (!g_pre_entrance_active.exchange(false, std::memory_order_acq_rel)) return;
    g_entrant_id = -1;
    playing = false;
    player().stop(0.05);
}

bool arcade_media_pre_entrance_active() {
    return g_pre_entrance_active.load(std::memory_order_acquire);
}

bool arcade_media_pre_entrance_finished() {
    if (!g_pre_entrance_active.load(std::memory_order_acquire)) return true;
    if (player().video_ended()) return true;
    // Safety cap (60 s) so a corrupt stream with broken timestamps can never softlock an entrance.
    if (std::chrono::steady_clock::now() - g_pre_entrance_started > std::chrono::seconds(60)) return true;
    return false;
}

// Registers the mod export and, when media is on, takes the list of wrestler
// folders and starts the thread that looks for their themes and videos.
void arcade_media_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_entrance_media", entrance_media);
    // (the folders' list is read here, on the main thread: arcade_wrestlers.cpp reads the folders once, with no lock)
    if (media_on()) {
        for (const auto& [id, folder] : arcade_wrestlers_folders()) folder_of[id] = folder;
        fprintf(stderr, "[media] %zu wrestler folders: their themes and videos are looked for on a thread of their own, from the game's first picture\n", folder_of.size());
        fflush(stderr);
        // (vidfreeze 2026-11-28: the looker, above. folder_of isn't changed after this, so both threads read it with no lock)
        std::thread(looker, std::vector<std::pair<int, std::filesystem::path>>(folder_of.begin(), folder_of.end())).detach();
    }
    else { fprintf(stderr, "[media] WCW_MEDIA=0: themes and videos in common formats aren't used\n"); fflush(stderr); }
}
#endif
