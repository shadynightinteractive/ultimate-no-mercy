// [wwe13 2026-11-28] See wwe13_media.h.
#include "wwe13_media.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <fstream>
#include <mutex>
#include <thread>

#include <ogg/ogg.h>
#include <vorbis/vorbisenc.h>

#include "json/json.hpp"
#include "../commentary/packbuild/comm_pack.h"      // (sha1, hex)
#include "../commentary/packbuild/wii_disc.h"
#include "../commentary/packbuild/wwise_decode.h"

namespace fs = std::filesystem;

namespace wwe13_media {

namespace {

// A copy of a string in lower case.
std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

// Reads a 32-bit value in the byte order asked for.
uint32_t rd32(const uint8_t* p, bool be) {
    return be ? (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]
              : (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0];
}

// The SHA-1 of a block of bytes, as hexadecimal text.
std::string sha1_hex(const std::vector<uint8_t>& b) {
    const comm_build::Sha1 s = comm_build::sha1(b.data(), b.size());
    return comm_build::hex(s.data(), s.size());
}

// ---- the disc's files: an image (through the commentary builder's disc reader) or an extracted folder ---------------------
class DiscSource : public Source {
public:
    std::unique_ptr<comm_disc::Disc> disc;
    std::map<std::string, comm_disc::File> files;
    std::string game_id() const override { return disc->game_id(); }
    bool has(const std::string& p) const override { return files.count(lower(p)) != 0; }
    bool size_of(const std::string& p, uint64_t& n) const override {
        auto f = files.find(lower(p));
        if (f == files.end()) return false;
        n = f->second.size;
        return true;
    }
    bool read_at(const std::string& p, uint64_t at, uint8_t* dst, size_t n, std::string& why) override {
        auto f = files.find(lower(p));
        if (f == files.end()) { why = p + " isn't on this disc"; return false; }
        return disc->read(f->second, at, dst, n, why);
    }
};

class FolderSource : public Source {
public:
    fs::path root;
    // a disc path in the folder: Dolphin's "Extract Entire Disc" puts the files under files\; a plain copy of them is at the top
    fs::path where(const std::string& p) const {
        std::error_code ec;
        const fs::path a = root / "files" / fs::path(p).make_preferred();
        if (fs::is_regular_file(a, ec)) return a;
        return root / fs::path(p).make_preferred();
    }
    std::string game_id() const override { return ""; }
    bool has(const std::string& p) const override { std::error_code ec; return fs::is_regular_file(where(p), ec); }
    bool size_of(const std::string& p, uint64_t& n) const override {
        std::error_code ec;
        const uintmax_t s = fs::file_size(where(p), ec);
        if (ec) return false;
        n = s;
        return true;
    }
    bool read_at(const std::string& p, uint64_t at, uint8_t* dst, size_t n, std::string& why) override {
        std::ifstream in(where(p), std::ios::binary);
        if (!in) { why = "can't open " + p; return false; }
        in.seekg((std::streamoff)at);
        in.read((char*)dst, (std::streamsize)n);
        if ((size_t)in.gcount() != n) { why = "short read in " + p; return false; }
        return true;
    }
};

// write `data` as `to`, never over anything: through a .part file, renamed only if `to` is still free
bool write_new(const fs::path& to, const std::vector<uint8_t>& data, std::string& why) {
    std::error_code ec;
    if (fs::exists(to, ec)) { why = to.filename().string() + " is already there"; return false; }
    const fs::path tmp = to.string() + ".part";
    {
        std::ofstream o(tmp, std::ios::binary);
        if (!o) { why = "can't write " + tmp.filename().string(); return false; }
        o.write((const char*)data.data(), (std::streamsize)data.size());
        if (!o) { why = "can't write " + tmp.filename().string(); o.close(); fs::remove(tmp, ec); return false; }
    }
    if (fs::exists(to, ec)) { fs::remove(tmp, ec); why = to.filename().string() + " appeared meanwhile"; return false; }
    fs::rename(tmp, to, ec);
    if (ec) { fs::remove(tmp, ec); why = "can't rename " + tmp.filename().string(); return false; }
    return true;
}

}  // namespace

// Reads a whole file of the disc by its path. Fails, with the reason, if it
// isn't on the disc or is implausibly big (over 512 MB).
bool Source::read(const std::string& p, std::vector<uint8_t>& out, std::string& why) {
    uint64_t n = 0;
    if (!size_of(p, n)) { why = p + " isn't on this disc"; return false; }
    if (n > (512ull << 20)) { why = p + " is too big"; return false; }
    out.resize((size_t)n);
    return n == 0 || read_at(p, 0, out.data(), out.size(), why);
}

// Extracts one piece of streamed audio from any Wwise .pck on the disc (e.g. sound/Music.pck, sound/R2WM.pck)
// by its media ID. Each package's stream table is read once and kept.
bool Source::pck_stream(const std::string& pck_path, uint32_t media, std::vector<uint8_t>& out, std::string& why) {
    auto pit = pck_streams_.find(pck_path);
    if (pit == pck_streams_.end()) {
        std::map<uint32_t, Stream> table;
        // AKPK (Wwise's file packager; tools/commentary/akpk.py): "AKPK", u32 header size, u32 version 1 (its byte order
        // tells the package's), u32 language map size, bank table size, stream table size, [externals table size]; each table
        // u32 count, then (u32 id, u32 block size, u32 size, u32 start block, u32 language)
        uint8_t h[32] = {};
        uint64_t total = 0;
        if (!size_of(pck_path, total) || total < sizeof h || !read_at(pck_path, 0, h, sizeof h, why)) {
            why = "no " + pck_path + " on this disc";
            return false;
        }
        if (std::memcmp(h, "AKPK", 4) != 0) { why = pck_path + " isn't a Wwise package"; return false; }
        const bool be = rd32(h + 8, false) != 1;
        if (rd32(h + 8, be) != 1) { why = pck_path + ": unknown package version"; return false; }
        const uint32_t hsize = rd32(h + 4, be), lmap = rd32(h + 12, be), bnk = rd32(h + 16, be), stm = rd32(h + 20, be);
        uint32_t p = 24;
        if (16ull + lmap + bnk + stm != hsize) p = 28;   // (newer Wwise: an externals table's size too)
        if (hsize > (64u << 20) || 8ull + hsize > total) { why = pck_path + ": bad header"; return false; }
        std::vector<uint8_t> blob(8 + (size_t)hsize);
        if (!read_at(pck_path, 0, blob.data(), blob.size(), why)) return false;
        p += lmap + bnk;
        if (stm >= 4 && (uint64_t)p + stm <= blob.size()) {
            const uint32_t n = rd32(blob.data() + p, be);
            for (uint32_t i = 0; i < n && 4ull + (uint64_t)(i + 1) * 20 <= stm; i++) {
                const uint8_t* e = blob.data() + p + 4 + (size_t)i * 20;
                const uint32_t id = rd32(e, be), block = rd32(e + 4, be), size = rd32(e + 8, be), start = rd32(e + 12, be);
                const uint64_t off = (uint64_t)start * block;
                if (off + size <= total) table.emplace(id, Stream{ off, size });
            }
        }
        pit = pck_streams_.emplace(pck_path, std::move(table)).first;
    }
    auto s = pit->second.find(media);
    if (s == pit->second.end()) { why = "sound " + std::to_string(media) + " isn't in " + pck_path; return false; }
    out.resize((size_t)s->second.size);
    return read_at(pck_path, s->second.offset, out.data(), out.size(), why);
}

bool Source::music(uint32_t media, std::vector<uint8_t>& out, std::string& why) {
    return pck_stream("sound/Music.pck", media, out, why);
}

// Opens a source of WWE '13's files: a folder of the disc's files, or a disc
// image. Returns null with the reason when it isn't WWE '13 or can't be read.
std::unique_ptr<Source> Source::open(const fs::path& where, std::string& why) {
    std::error_code ec;
    if (fs::is_directory(where, ec)) {
        auto s = std::make_unique<FolderSource>();
        s->root = where;
        if (!s->has("sound/Music.pck")) { why = "no sound/Music.pck in it: not WWE '13"; return nullptr; }
        return s;
    }
    auto d = comm_disc::Disc::open(where, why, comm_disc::find_wii_keys(where.parent_path()));
    if (!d) return nullptr;
    auto s = std::make_unique<DiscSource>();
    for (const comm_disc::File& f : d->files()) s->files.emplace(lower(f.path), f);
    // [wwe13crowd 2026-11-30] its program too, by the name a folder of the disc's files has it under (the crowd's numbers)
    comm_disc::File dol;
    std::string ignore;
    if (d->main_dol(dol, ignore)) s->files.emplace(lower(dol.path), dol);
    s->disc = std::move(d);
    return s;
}

// Loads the media recipe: for each built-in wrestler, his Titantron video
// file and his theme. A malformed recipe fails with the reason.
bool load_recipe(const fs::path& file, Recipe& r, std::string& why) {
    std::ifstream in(file, std::ios::binary);
    if (!in) { why = "can't read " + file.filename().string(); return false; }
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("men") || !j["men"].is_array()) { why = file.filename().string() + " isn't a recipe"; return false; }
    r = Recipe{};
    if (j.contains("game_ids") && j["game_ids"].is_array())
        for (const auto& g : j["game_ids"]) if (g.is_string()) r.game_ids.push_back(g.get<std::string>());
    if (j.contains("theme_quality") && j["theme_quality"].is_number()) r.quality = std::clamp(j["theme_quality"].get<float>(), -0.1f, 1.0f);
    for (const auto& m : j["men"]) {
        if (!m.is_object() || !m.contains("builtin") || !m["builtin"].is_string()) { why = "a man without \"builtin\""; return false; }
        Recipe::Man man;
        man.builtin = m["builtin"].get<std::string>();
        man.note = m.value("note", std::string());
        if (m.contains("titantron") && m["titantron"].is_object()) {
            const auto& t = m["titantron"];
            man.video = Recipe::Video{ t.value("file", std::string()), t.value("bytes", uint64_t(0)), lower(t.value("sha1", std::string())) };
            if (man.video->file.empty()) { why = man.builtin + ": a titantron without its file"; return false; }
        }
        if (m.contains("theme") && m["theme"].is_object()) {
            const auto& t = m["theme"];
            man.theme = Recipe::Theme{ t.value("event", std::string()), t.value("media", uint32_t(0)), t.value("bytes", uint64_t(0)), lower(t.value("sha1", std::string())) };
            if (!man.theme->media) { why = man.builtin + ": a theme without its sound"; return false; }
        }
        r.men.push_back(std::move(man));
    }
    return true;
}

// How many of the recipe's video files are on a disc, and (in "needed") how
// many the recipe lists. Used to recognise the right disc.
size_t recipe_files_found(const Recipe& r, const Source& s, size_t& needed) {
    needed = 0;
    size_t have = 0;
    for (const Recipe::Man& m : r.men)
        if (m.video) { needed++; have += s.has(m.video->file); }
    return have;
}

// The name of a theme, Titantron or video file the player has put in a
// wrestler's folder himself, or an empty string if there is none.
std::string own_media(const fs::path& folder) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(folder, ec)) {
        if (!e.is_regular_file(ec)) continue;
        const std::string stem = lower(e.path().stem().string()), ext = lower(e.path().extension().string());
        if (ext.empty() || ext == ".part") continue;
        if (stem == "theme" || stem == "titantron" || stem == "video") return e.path().filename().string();
    }
    return "";
}

const char* const OPTIONS_DIR = "wwe13";
// The folder inside a wrestler's folder where the made media go.
fs::path options_dir(const fs::path& wrestler_folder) { return wrestler_folder / OPTIONS_DIR; }

// Encodes floating-point sound as an Ogg Vorbis file at a quality setting.
// Returns nothing if the encoder can't be set up.
std::vector<uint8_t> encode_ogg(const float* x, size_t frames, int channels, int rate, float quality) {
    std::vector<uint8_t> out;
    if (channels < 1 || rate <= 0) return out;
    vorbis_info vi;
    vorbis_info_init(&vi);
    if (vorbis_encode_init_vbr(&vi, channels, rate, quality) != 0) { vorbis_info_clear(&vi); return out; }
    vorbis_comment vc;
    vorbis_comment_init(&vc);
    vorbis_dsp_state vd;
    vorbis_block vb;
    vorbis_analysis_init(&vd, &vi);
    vorbis_block_init(&vd, &vb);
    ogg_stream_state os;
    ogg_stream_init(&os, 0x57573133);   // ("WW13": one stream, any serial will do)
    auto put = [&](const ogg_page& pg) {
        out.insert(out.end(), pg.header, pg.header + pg.header_len);
        out.insert(out.end(), pg.body, pg.body + pg.body_len);
    };
    ogg_packet h0, h1, h2;
    vorbis_analysis_headerout(&vd, &vc, &h0, &h1, &h2);
    ogg_stream_packetin(&os, &h0);
    ogg_stream_packetin(&os, &h1);
    ogg_stream_packetin(&os, &h2);
    ogg_page pg;
    while (ogg_stream_flush(&os, &pg) != 0) put(pg);     // (the headers on pages of their own, as the format wants)
    bool eos = false;
    auto drain = [&]() {
        while (vorbis_analysis_blockout(&vd, &vb) == 1) {
            vorbis_analysis(&vb, nullptr);
            vorbis_bitrate_addblock(&vb);
            ogg_packet op;
            while (vorbis_bitrate_flushpacket(&vd, &op)) {
                ogg_stream_packetin(&os, &op);
                while (ogg_stream_pageout(&os, &pg) != 0) {
                    put(pg);
                    if (ogg_page_eos(&pg)) eos = true;
                }
            }
        }
    };
    for (size_t at = 0; at < frames; at += 1024) {
        const int k = (int)std::min<size_t>(1024, frames - at);
        float** buf = vorbis_analysis_buffer(&vd, k);
        for (int i = 0; i < k; i++)
            for (int c = 0; c < channels; c++) buf[c][i] = x[(at + (size_t)i) * channels + c];
        vorbis_analysis_wrote(&vd, k);
        drain();
    }
    vorbis_analysis_wrote(&vd, 0);
    drain();
    while (!eos && ogg_stream_flush(&os, &pg) != 0) put(pg);
    ogg_stream_clear(&os);
    vorbis_block_clear(&vb);
    vorbis_dsp_clear(&vd);
    vorbis_comment_clear(&vc);
    vorbis_info_clear(&vi);
    return out;
}

// Places the recipe's media in the wrestlers' folders, several at a time on
// worker threads: each Titantron video as the disc has it, each theme decoded
// and re-encoded as Ogg Vorbis. The report says what happened for each
// wrestler.
void place(const fs::path& disc, const Recipe& r, const std::map<std::string, fs::path>& folders, Report& rep, int threads,
           void (*thread_start)()) {
    rep = Report{};
    rep.men.resize(r.men.size());
    std::atomic<size_t> next{0};
    auto work = [&]() {
        if (thread_start) thread_start();
        std::string why;
        std::unique_ptr<Source> src = Source::open(disc, why);
        for (size_t k; (k = next++) < r.men.size();) {
            const Recipe::Man& m = r.men[k];
            Outcome& o = rep.men[k];
            o.builtin = m.builtin;
            auto f = folders.find(m.builtin);
            if (f == folders.end()) continue;                       // (not in this game: no folder)
            o.folder = options_dir(f->second);              // ([wwe13 2026-11-30] options only: never his folder's top level)
            if (!own_media(o.folder).empty()) { o.kept = true; continue; }
            if (!src) {
                if (m.video) o.video = "the disc can't be read: " + why;
                if (m.theme) o.theme = "the disc can't be read: " + why;
                continue;
            }
            { std::error_code ec; fs::create_directories(o.folder, ec); }
            // his Titantron video: the disc's file as it is
            if (m.video) {
                std::vector<uint8_t> b;
                std::string w;
                if (!src->read(m.video->file, b, w)) o.video = w;
                else if ((m.video->bytes && b.size() != m.video->bytes) || (!m.video->sha1.empty() && sha1_hex(b) != m.video->sha1))
                    o.video = m.video->file + " isn't the expected file (another version of the disc?): left out";
                else if (write_new(o.folder / "titantron.bik", b, w)) o.video = "placed";
                else o.video = w;
            }
            // his theme: the disc's music, decoded and made an Ogg Vorbis file
            if (m.theme) {
                std::vector<uint8_t> wem;
                std::string w;
                if (!src->music(m.theme->media, wem, w)) o.theme = w;
                else if ((m.theme->bytes && wem.size() != m.theme->bytes) || (!m.theme->sha1.empty() && sha1_hex(wem) != m.theme->sha1))
                    o.theme = "sound " + std::to_string(m.theme->media) + " isn't the expected one: left out";
                else {
                    std::vector<float> pcm;
                    int rate = 0, channels = 0;
                    if (!comm_build::wem_decode_float(wem.data(), wem.size(), pcm, rate, channels, w)) o.theme = "can't decode it: " + w;
                    else {
                        const std::vector<uint8_t> ogg = encode_ogg(pcm.data(), pcm.size() / (size_t)channels, channels, rate, r.quality);
                        if (ogg.empty()) o.theme = "can't encode it";
                        else if (write_new(o.folder / "theme.ogg", ogg, w)) o.theme = "placed";
                        else o.theme = w;
                    }
                }
            }
            { std::error_code ec; if (fs::is_empty(o.folder, ec) && !ec) fs::remove(o.folder, ec); }   // (nothing made: no empty wwe13\)
        }
    };
    threads = std::max(1, std::min(threads, (int)r.men.size()));
    std::vector<std::thread> pool;
    for (int i = 1; i < threads; i++) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
    for (const Outcome& o : rep.men) {
        if (o.folder.empty()) { rep.no_folder++; continue; }
        if (o.kept) { rep.kept++; continue; }
        rep.videos += o.video == "placed";
        rep.themes += o.theme == "placed";
        rep.failed += (!o.video.empty() && o.video != "placed") + (!o.theme.empty() && o.theme != "placed");
    }
}

bool decode_pck_wem_to_ogg(Source& s, const std::string& pck_path, uint32_t media_id,
                           std::vector<uint8_t>& out_ogg, float quality, std::string& why) {
    out_ogg.clear();
    std::vector<uint8_t> wem;
    if (!s.pck_stream(pck_path, media_id, wem, why)) return false;
    std::vector<float> pcm;
    int rate = 0, channels = 0;
    if (!comm_build::wem_decode_float(wem.data(), wem.size(), pcm, rate, channels, why)) return false;
    if (pcm.empty() || rate <= 0 || channels <= 0) { why = "empty pcm"; return false; }
    out_ogg = encode_ogg(pcm.data(), pcm.size() / size_t(channels), channels, rate, quality);
    if (out_ogg.empty()) { why = "ogg encode failed"; return false; }
    return true;
}

}  // namespace wwe13_media
