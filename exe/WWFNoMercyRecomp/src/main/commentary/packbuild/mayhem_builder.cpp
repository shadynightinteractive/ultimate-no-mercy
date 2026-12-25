// Native C++ WCW Mayhem (PS1) commentary pack builder. See mayhem_builder.h.
#include "mayhem_builder.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>

#include "comm_encode.h"
#include "json/json.hpp"

namespace fs = std::filesystem;

namespace comm_build {

namespace {

bool read_text_file(const fs::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

std::vector<std::string> split_tabs(const std::string& line) {
    std::vector<std::string> f;
    size_t q = 0;
    for (;;) {
        const size_t t = line.find('\t', q);
        f.push_back(line.substr(q, t == std::string::npos ? std::string::npos : t - q));
        if (t == std::string::npos) break;
        q = t + 1;
    }
    return f;
}

bool unhex_bytes(const std::string& s, uint8_t* out, size_t n) {
    if (s.size() != 2 * n) return false;
    for (size_t i = 0; i < n; i++) {
        char* end = nullptr;
        const std::string b = s.substr(2 * i, 2);
        const unsigned long v = std::strtoul(b.c_str(), &end, 16);
        if (*end) return false;
        out[i] = (uint8_t)v;
    }
    return true;
}

uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

// Finds a 4-byte ASCII tag in [begin, end). Returns offset or `end` if not found.
size_t find_tag4(const uint8_t* data, size_t begin, size_t end, const char tag[4]) {
    if (begin + 4 > end) return end;
    for (size_t i = begin; i + 4 <= end; i++) {
        if (data[i] == (uint8_t)tag[0] && data[i + 1] == (uint8_t)tag[1] &&
            data[i + 2] == (uint8_t)tag[2] && data[i + 3] == (uint8_t)tag[3]) {
            return i;
        }
    }
    return end;
}

// Parses EA "PT\x01\x00" TLV header in [start, limit) for sample rate tag 0x84 (default 22050 Hz).
int parse_ea_pt_sample_rate(const uint8_t* data, size_t start, size_t limit) {
    int sr = 22050;
    size_t pt = limit;
    for (size_t i = start; i + 2 <= limit; i++) {
        if (data[i] == 'P' && data[i + 1] == 'T') {
            pt = i;
            break;
        }
    }
    if (pt >= limit) return sr;
    size_t q = pt + 4;
    while (q < limit) {
        const uint8_t t = data[q++];
        if (t == 0xFF || t == 0xFE) break;
        if (t == 0xFD || t == 0xFC) continue;
        if (q >= limit) break;
        const uint8_t ln = data[q++];
        if (q + ln > limit) break;
        uint32_t val = 0;
        for (uint8_t k = 0; k < ln; k++) val = (val << 8) | data[q + k];
        q += ln;
        if (t == 0x84 && val >= 4000u && val <= 48000u) sr = (int)val;
    }
    return sr;
}

// Pure PSX SPU ADPCM decoder (16-byte blocks -> 28 mono s16 samples).
// When stop_on_flag7 is true (BNKl), terminates on flags == 7.
void decode_psx_adpcm_blocks(const uint8_t* data, size_t len, int& s1, int& s2,
                             std::vector<int16_t>& out, bool stop_on_flag7,
                             size_t max_new_samples = SIZE_MAX) {
    static constexpr int kF0[5] = {0, 60, 115, 98, 122};
    static constexpr int kF1[5] = {0, 0, -52, -55, -60};
    const size_t n_blk = len / 16u;
    const size_t start_sz = out.size();
    out.reserve(start_sz + std::min(n_blk * 28u, max_new_samples));
    size_t produced = 0;
    for (size_t b = 0; b < n_blk && produced < max_new_samples; b++) {
        const uint8_t* blk = data + b * 16u;
        const int shift = blk[0] & 0x0F;
        int flt = (blk[0] >> 4) & 0x07;
        if (flt > 4) flt = 4;
        const uint8_t flags = blk[1];
        const int c0 = kF0[flt];
        const int c1 = kF1[flt];
        for (int j = 2; j < 16 && produced < max_new_samples; j++) {
            const uint8_t byte = blk[j];
            for (int half = 0; half < 2 && produced < max_new_samples; half++) {
                int nib = half == 0 ? (byte & 0x0F) : ((byte >> 4) & 0x0F);
                if (nib >= 8) nib -= 16;
                int s = ((nib << 12) >> shift) + ((s1 * c0 + s2 * c1 + 32) >> 6);
                if (s > 32767) s = 32767;
                else if (s < -32768) s = -32768;
                out.push_back((int16_t)s);
                produced++;
                s2 = s1;
                s1 = s;
            }
        }
        if (stop_on_flag7 && flags == 7) break;
    }
}

// Extracts sub-clip `sub_idx` from a BNKl BIGF entry and decodes it to mono s16 PCM.
bool decode_bnkl_sub(const std::vector<uint8_t>& raw, uint32_t sub_idx,
                     std::vector<int16_t>& pcm, int& sr, std::string& why) {
    std::vector<size_t> starts;
    size_t p = 0;
    while (p + 4 <= raw.size()) {
        const size_t s = find_tag4(raw.data(), p, raw.size(), "BNKl");
        if (s >= raw.size()) break;
        starts.push_back(s);
        p = s + 4;
    }
    if (sub_idx >= starts.size()) {
        why = "BNKl sub_idx out of range";
        return false;
    }
    const size_t s0 = starts[sub_idx];
    const size_t s1_pos = (sub_idx + 1u < starts.size()) ? starts[sub_idx + 1u] : raw.size();
    const size_t sub_len = s1_pos - s0;
    if (sub_len < 48u) {
        why = "BNKl sub-chunk too small";
        return false;
    }
    const uint8_t* sub = raw.data() + s0;
    const uint32_t data_off = le32(sub + 8);
    if (data_off < 16u || data_off >= sub_len) {
        why = "BNKl invalid data offset";
        return false;
    }
    sr = parse_ea_pt_sample_rate(sub, 12, data_off);
    pcm.clear();
    int h1 = 0, h2 = 0;
    decode_psx_adpcm_blocks(sub + data_off, sub_len - data_off, h1, h2, pcm, true);
    return !pcm.empty();
}

// Extracts sub-clip `sub_idx` from an SCHl BIGF entry (EA ASF PSX ADPCM) and decodes to mono s16 PCM.
bool decode_schl_sub(const std::vector<uint8_t>& raw, uint32_t sub_idx,
                     std::vector<int16_t>& pcm, int& sr, std::string& why) {
    // Split SCHl..SCEl sub-streams exactly as extract_wcw_mayhem.py split_schl().
    size_t p = 0;
    uint32_t cur = 0;
    size_t sub_beg = raw.size(), sub_end = raw.size();
    while (p + 4 <= raw.size()) {
        const size_t s = find_tag4(raw.data(), p, raw.size(), "SCHl");
        if (s >= raw.size()) break;
        const size_t e = find_tag4(raw.data(), s, raw.size(), "SCEl");
        size_t end = raw.size();
        if (e < raw.size()) {
            const uint32_t esz = (e + 8 <= raw.size()) ? le32(raw.data() + e + 4) : 8u;
            end = std::min(raw.size(), e + (size_t)std::max<uint32_t>(8u, esz));
        }
        if (cur == sub_idx) {
            sub_beg = s;
            sub_end = end;
            break;
        }
        cur++;
        p = end;
    }
    if (sub_beg >= sub_end) {
        why = "SCHl sub_idx out of range";
        return false;
    }
    const uint8_t* sub = raw.data() + sub_beg;
    const size_t sub_len = sub_end - sub_beg;

    sr = 22050;
    pcm.clear();
    int h1 = 0, h2 = 0;
    size_t q = 0;
    while (q + 8 <= sub_len) {
        const uint32_t csz = le32(sub + q + 4);
        if (csz < 8u || q + csz > sub_len) break;
        if (std::memcmp(sub + q, "SCHl", 4) == 0) {
            sr = parse_ea_pt_sample_rate(sub, q + 8, q + csz);
        } else if (std::memcmp(sub + q, "SCDl", 4) == 0) {
            if (csz > 16u) {
                const uint32_t nsamp = le32(sub + q + 12);
                decode_psx_adpcm_blocks(sub + q + 16, csz - 16u, h1, h2, pcm, false, (size_t)nsamp);
            }
        } else if (std::memcmp(sub + q, "SCEl", 4) == 0) {
            break;
        }
        q += csz;
    }
    if (pcm.empty()) {
        why = "SCHl stream produced no audio samples";
        return false;
    }
    return true;
}

// Silence trim matching extract_wcw_mayhem.py (thresh=160, pad=400 samples).
void trim_silence_i16(std::vector<int16_t>& pcm, int16_t thresh = 160, size_t pad = 400) {
    const size_t n = pcm.size();
    if (n == 0) return;
    size_t first = n, last = 0;
    for (size_t i = 0; i < n; i++) {
        const int v = pcm[i] < 0 ? -(int)pcm[i] : (int)pcm[i];
        if (v > thresh) {
            if (first == n) first = i;
            last = i;
        }
    }
    if (first == n) {
        pcm.clear();
        return;
    }
    const size_t a = (first > pad) ? (first - pad) : 0;
    const size_t b = std::min(n, last + pad);
    if (a > 0 || b < n) {
        std::vector<int16_t> cut(pcm.begin() + (ptrdiff_t)a, pcm.begin() + (ptrdiff_t)b);
        pcm.swap(cut);
    }
}

// High-quality Hann-windowed sinc resampler (16-tap) from src_rate -> dst_rate, returning float in [-1, 1].
std::vector<float> resample_to_float(const std::vector<int16_t>& in, int src_rate, int dst_rate) {
    if (in.empty() || src_rate <= 0 || dst_rate <= 0) return {};
    if (src_rate == dst_rate) {
        std::vector<float> out(in.size());
        for (size_t i = 0; i < in.size(); i++) out[i] = (float)in[i] * (1.0f / 32768.0f);
        return out;
    }
    const double ratio = (double)src_rate / (double)dst_rate;
    const size_t out_n = (size_t)std::max<int64_t>(1, (int64_t)std::llround((double)in.size() * (double)dst_rate / (double)src_rate));
    std::vector<float> out(out_n, 0.0f);
    constexpr int kRadius = 8;
    constexpr double kPi = 3.14159265358979323846;
    const double cutoff = std::min(1.0, (double)dst_rate / (double)src_rate);
    const int64_t in_n = (int64_t)in.size();

    for (size_t i = 0; i < out_n; i++) {
        const double center = ((double)i + 0.5) * ratio - 0.5;
        const int64_t c_idx = (int64_t)std::floor(center);
        double acc = 0.0;
        double wsum = 0.0;
        for (int tap = -kRadius + 1; tap <= kRadius; tap++) {
            const int64_t j = c_idx + tap;
            if (j < 0 || j >= in_n) continue;
            const double dx = center - (double)j;
            const double x = dx * cutoff;
            const double sinc = (std::fabs(x) < 1e-9) ? 1.0 : std::sin(kPi * x) / (kPi * x);
            const double win = 0.5 * (1.0 + std::cos(kPi * dx / (double)kRadius));
            const double w = sinc * win;
            acc += (double)in[(size_t)j] * w;
            wsum += w;
        }
        const double sample = (wsum > 1e-9) ? (acc / wsum) : 0.0;
        out[i] = (float)std::clamp(sample * (1.0 / 32768.0), -1.0, 1.0);
    }
    return out;
}

double rms_db_f(const float* x, size_t n) {
    double acc = 0.0;
    for (size_t i = 0; i < n; i++) acc += (double)x[i] * (double)x[i];
    return 10.0 * std::log10((n ? acc / (double)n : 0.0) + 1e-12);
}

}  // namespace

bool load_mayhem_recipe(const fs::path& dir, MayhemRecipe& r, std::string& why) {
    r = MayhemRecipe{};
    std::string js, clips_txt, refs_txt;
    if (!read_text_file(dir / "recipe.json", js) ||
        !read_text_file(dir / "clips.tsv", clips_txt) ||
        !read_text_file(dir / "lines.tsv", r.base.lines) ||
        !read_text_file(dir / "moves_refs.tsv", refs_txt)) {
        why = "wcwmayhem recipe files are incomplete (recipe.json, clips.tsv, lines.tsv, moves_refs.tsv)";
        return false;
    }
    read_text_file(dir / "moves.tsv", r.base.moves);
    {
        std::istringstream rs(refs_txt);
        std::string l;
        while (std::getline(rs, l)) {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            if (l.empty() || l[0] == '#') continue;
            const std::vector<std::string> f = split_tabs(l);
            if (f.size() != 3) {
                why = "moves_refs.tsv: malformed row";
                return false;
            }
            r.base.move_refs.push_back({
                (uint32_t)std::strtoul(f[0].c_str(), nullptr, 10),
                (uint32_t)std::strtoul(f[1].c_str(), nullptr, 10),
                (uint32_t)std::strtoul(f[2].c_str(), nullptr, 10)
            });
        }
    }
    try {
        const nlohmann::json j = nlohmann::json::parse(js);
        r.base.name = j.value("name", std::string("WCW Mayhem (PS1)"));
        r.base.source = j.value("source", std::string("wcwmayhem"));
        r.base.pack = j.value("pack", std::string("wcwmayhem.pak"));
        r.base.rate = j.value("rate", 20000);
        r.disc_file = j.value("disc_file", std::string("ZZSPEECH.BIG"));
        const std::string c = j.value("comment_packet", std::string());
        r.base.comment.assign(c.size() / 2, 0);
        if (c.empty() || !unhex_bytes(c, r.base.comment.data(), r.base.comment.size())) {
            why = "recipe.json: bad comment_packet";
            return false;
        }
    } catch (const nlohmann::json::exception&) {
        why = "recipe.json: invalid JSON";
        return false;
    }

    std::istringstream in(clips_txt);
    std::string line;
    std::vector<std::string> head;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> f = split_tabs(line);
        if (head.empty()) {
            head = f;
            continue;
        }
        if (f.size() != head.size()) {
            why = "clips.tsv: wrong column count";
            return false;
        }
        auto col = [&](const char* name) -> const std::string& {
            static const std::string none = "-";
            for (size_t i = 0; i < head.size(); i++) if (head[i] == name) return f[i];
            return none;
        };
        MayhemClip c;
        c.clip = std::atoi(col("clip").c_str());
        const std::string& kind = col("kind");
        if (kind == "bnkl") c.is_schl = false;
        else if (kind == "schl") c.is_schl = true;
        else {
            why = "clips.tsv: unknown kind " + kind;
            return false;
        }
        c.entry_idx = (uint32_t)std::strtoul(col("entry_idx").c_str(), nullptr, 10);
        c.sub_idx = (uint32_t)std::strtoul(col("sub_idx").c_str(), nullptr, 10);
        c.samples = std::atoll(col("samples").c_str());
        c.rms = std::strtod(col("rms").c_str(), nullptr);
        c.serial = (uint32_t)std::strtoul(col("serial").c_str(), nullptr, 10);
        if (c.clip < 0 || (!r.clips.empty() && c.clip <= r.clips.back().clip)) {
            why = "clips.tsv: clips out of order";
            return false;
        }
        r.clips.push_back(c);
    }
    if (r.clips.empty()) {
        why = "clips.tsv has no clips";
        return false;
    }
    return true;
}

bool build_mayhem_pack(const PsxBigfSource& disc,
                       const MayhemRecipe& r,
                       std::vector<uint8_t>& pack,
                       BuildReport& rep,
                       std::string& why,
                       int threads,
                       const std::function<void(size_t, size_t)>& progress,
                       const std::atomic<bool>* stop,
                       void (*thread_start)()) {
    const size_t n = r.clips.size();
    std::vector<std::vector<uint8_t>> have(n);
    std::vector<uint8_t> status(n, 0);  // 1=ok, 2=wrong, 3=missing
    std::vector<std::string> notes(n);

    // Group clips by BIGF entry_idx so each BIGF entry is read from the PS1 disc image only ONCE.
    struct Group {
        uint32_t entry_idx = 0;
        std::vector<size_t> clip_positions;
    };
    std::map<uint32_t, size_t> group_map;
    std::vector<Group> groups;
    for (size_t i = 0; i < n; i++) {
        const uint32_t eidx = r.clips[i].entry_idx;
        auto it = group_map.find(eidx);
        if (it == group_map.end()) {
            group_map.emplace(eidx, groups.size());
            groups.push_back({eidx, {i}});
        } else {
            groups[it->second].clip_positions.push_back(i);
        }
    }

    std::atomic<size_t> next_group{0};
    std::atomic<size_t> done_clips{0};

    auto work = [&]() {
        std::vector<uint8_t> raw_entry;
        std::vector<int16_t> pcm;
        for (;;) {
            if (stop && stop->load()) return;
            const size_t gi = next_group.fetch_add(1);
            if (gi >= groups.size()) return;
            const Group& grp = groups[gi];

            std::string ewhy;
            if (!disc.read_entry(grp.entry_idx, raw_entry, ewhy)) {
                for (size_t ci : grp.clip_positions) {
                    status[ci] = 3;
                    notes[ci] = "clip " + std::to_string(r.clips[ci].clip) + ": entry " +
                                std::to_string(grp.entry_idx) + ": " + ewhy;
                    const size_t d = done_clips.fetch_add(1) + 1;
                    if (progress) progress(d, n);
                }
                continue;
            }

            for (size_t ci : grp.clip_positions) {
                if (stop && stop->load()) return;
                const MayhemClip& c = r.clips[ci];
                int src_sr = 22050;
                std::string cwhy;
                const bool dec_ok = c.is_schl
                    ? decode_schl_sub(raw_entry, c.sub_idx, pcm, src_sr, cwhy)
                    : decode_bnkl_sub(raw_entry, c.sub_idx, pcm, src_sr, cwhy);
                if (!dec_ok) {
                    status[ci] = 2;
                    notes[ci] = "clip " + std::to_string(c.clip) + ": " + cwhy;
                } else {
                    // For SCHl, extract_wcw_mayhem.py resampled to 20kHz BEFORE trim_silence(pad=400);
                    // for BNKl, it trimmed at native sr (22050 Hz) before resampling to 20kHz.
                    std::vector<float> f20;
                    if (c.is_schl) {
                        std::vector<float> tmp = resample_to_float(pcm, src_sr, r.base.rate);
                        std::vector<int16_t> tmp16(tmp.size());
                        for (size_t k = 0; k < tmp.size(); k++) {
                            const int v = (int)std::lrint(tmp[k] * 32768.0f);
                            tmp16[k] = (int16_t)std::clamp(v, -32768, 32767);
                        }
                        trim_silence_i16(tmp16, 160, 400);
                        f20.resize(tmp16.size());
                        for (size_t k = 0; k < tmp16.size(); k++) f20[k] = (float)tmp16[k] * (1.0f / 32768.0f);
                    } else {
                        trim_silence_i16(pcm, 160, 400);
                        f20 = resample_to_float(pcm, src_sr, r.base.rate);
                    }

                    if (f20.size() < 2000u) {
                        status[ci] = 2;
                        notes[ci] = "clip " + std::to_string(c.clip) + ": decoded audio too short";
                    } else {
                        // Sanity check duration and non-silent signal before loudness-matching to recipe RMS.
                        const double raw_db = rms_db_f(f20.data(), f20.size());
                        const int64_t len_diff = std::llabs((int64_t)f20.size() - c.samples);
                        if ((c.samples > 0 && len_diff > 12000) || raw_db < -48.0) {
                            status[ci] = 2;
                            notes[ci] = "clip " + std::to_string(c.clip) + ": length/signal mismatch (" +
                                        std::to_string(f20.size()) + " vs " + std::to_string(c.samples) + " samples, " +
                                        std::to_string(raw_db).substr(0, 6) + " dB)";
                        } else {
                            // Level clip to the recipe's calibrated RMS (so Tony's spliced wrestler names match
                            // phrase loudness and WCW commentary matches wwe13.pak's ~-17 dB level).
                            if (c.rms > -40.0 && c.rms < -3.0) {
                                const double delta_db = std::clamp(c.rms - raw_db, -10.0, 10.0);
                                const float gain = (float)std::pow(10.0, delta_db / 20.0);
                                float peak = 0.0f;
                                for (float s : f20) peak = std::max(peak, std::fabs(s * gain));
                                const float scale = (peak > 0.96f) ? (gain * (0.96f / peak)) : gain;
                                for (float& s : f20) s *= scale;
                            }
                            std::vector<uint8_t> ogg = encode_clip(f20.data(), f20.size(), r.base.rate, r.base.comment, c.serial);
                            if (ogg.empty()) {
                                status[ci] = 2;
                                notes[ci] = "clip " + std::to_string(c.clip) + ": vorbis encoder failed";
                            } else {
                                have[ci] = std::move(ogg);
                                status[ci] = 1;
                            }
                        }
                    }
                }
                const size_t d = done_clips.fetch_add(1) + 1;
                if (progress) progress(d, n);
            }
        }
    };

    std::vector<std::thread> pool;
    const int nthreads = std::max(1, threads);
    for (int t = 1; t < nthreads; t++) {
        pool.emplace_back([&]() {
            if (thread_start) thread_start();
            work();
        });
    }
    work();
    for (std::thread& t : pool) t.join();
    if (stop && stop->load()) {
        why = "stopped";
        return false;
    }

    for (size_t i = 0; i < n; i++) {
        if (status[i] == 1) rep.identical++;
        else if (status[i] == 2) rep.wrong++;
        else rep.missing++;
        if (status[i] != 1 && !notes[i].empty() && rep.notes.size() < 60) {
            rep.notes.push_back(notes[i]);
        }
    }
    if (rep.identical == 0) {
        why = "no WCW Mayhem commentary clips could be extracted from this disc";
        return false;
    }

    // Renumber extracted clips cleanly into 0..N-1 and remap every row in lines.tsv.
    const size_t max_id = (size_t)r.clips.back().clip + 1u;
    std::vector<int> renum(max_id, -1);
    std::vector<std::vector<uint8_t>> packed_clips;
    packed_clips.reserve(rep.identical);
    for (size_t i = 0; i < n; i++) {
        if (!have[i].empty()) {
            renum[(size_t)r.clips[i].clip] = (int)packed_clips.size();
            packed_clips.push_back(std::move(have[i]));
        }
    }

    std::string rows;
    rows.reserve(r.base.lines.size());
    rep.lines = 0;
    size_t p = 0;
    while (p < r.base.lines.size()) {
        size_t e = r.base.lines.find('\n', p);
        if (e == std::string::npos) e = r.base.lines.size();
        std::string line = r.base.lines.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        p = e + 1;
        const size_t t = line.find('\t');
        if (t == std::string::npos) continue;
        const int cid = std::atoi(line.substr(0, t).c_str());
        if (cid < 0 || (size_t)cid >= renum.size() || renum[(size_t)cid] < 0) continue;
        rows += std::to_string(renum[(size_t)cid]) + line.substr(t) + "\n";
        rep.lines++;
    }

    pack = pack_build(rows, r.base.moves, packed_clips);
    rep.clips = packed_clips.size();
    const Sha1 h = sha1(pack.data(), pack.size());
    rep.pack_sha1 = hex(h.data(), h.size());
    rep.same_as_target = (rep.clips == n && rep.wrong == 0 && rep.missing == 0);
    return true;
}

}  // namespace comm_build
