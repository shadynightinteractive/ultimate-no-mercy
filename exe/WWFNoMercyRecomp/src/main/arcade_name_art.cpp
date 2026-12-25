// arcade_name_art.cpp -- Cached path resolution, PNG IHDR aspect reader, and menu name tag
// tracking for custom entrance captions, VS screen art, and universal menu wrestler names.
#include "arcade_name_art.h"
#include "arcade_host.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <mutex>
#include <unordered_map>

// External helpers defined in arcade_arenas.cpp, arcade_wrestlers.cpp, and arcade_view.cpp.
int32_t arcade_choice_picked_native();
std::string arcade_choice_sid_native(int32_t a);
std::filesystem::path arcade_choice_folder_native(int32_t a);
bool arcade_wrestlers_name_art_info_native(uint16_t id, int32_t costume, std::string* out_name_key,
                                           std::string* out_sid, std::filesystem::path* out_folder);
double arcade_view_cull_scale();

namespace {

struct CachedPath {
    std::filesystem::path path;
    bool is_16x9 = false;
};

std::mutex g_cache_mu;
std::unordered_map<std::string, CachedPath> g_path_cache;
std::unordered_map<std::string, float> g_aspect_cache;

std::mutex g_tag_mu;
std::unordered_map<int32_t, ArcadeMenuNameTag> g_text_tags;
std::unordered_map<int32_t, ArcadeMenuNameTag> g_pic_tags;

bool file_exists_regular(const std::filesystem::path& p) {
    if (p.empty()) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec);
}

// Tries <dir>/<stem>_16x9.png when widescreen is active, then <dir>/<stem>.png.
bool try_pair(const std::filesystem::path& dir, const std::string& stem, bool widescreen,
              std::filesystem::path& out_path, bool& out_16x9) {
    if (dir.empty() || stem.empty()) return false;
    if (widescreen) {
        const std::filesystem::path p16 = dir / (stem + "_16x9.png");
        if (file_exists_regular(p16)) {
            out_path = p16;
            out_16x9 = true;
            return true;
        }
    }
    const std::filesystem::path p4 = dir / (stem + ".png");
    if (file_exists_regular(p4)) {
        out_path = p4;
        out_16x9 = false;
        return true;
    }
    return false;
}

const char* belt_name_for_index(int32_t idx) {
    static const char* const kBelts[7] = {
        "world", "tag", "ic", "european", "hardcore", "lightheavy", "womens"
    };
    return (idx >= 0 && idx < 7) ? kBelts[idx] : nullptr;
}

}  // namespace

int32_t arcade_name_art_active_arena_choice(int32_t venue_byte) {
    const int32_t picked = arcade_choice_picked_native();
    return (picked >= 0) ? picked : venue_byte;
}

bool arcade_name_art_widescreen() {
    return arcade_view_cull_scale() > 1.001;
}

std::filesystem::path arcade_name_art_entrance(uint16_t sup, int32_t costume, int32_t arena_choice,
                                               bool widescreen, bool* out_is_16x9) {
    if (out_is_16x9) *out_is_16x9 = false;
    if (sup == 0) return {};
    const int32_t c = costume & 3;
    const std::string arena_sid = arcade_choice_sid_native(arena_choice);
    const std::string ck = "ent|" + std::to_string(sup) + "|" + std::to_string(c) + "|" +
                           arena_sid + "|" + (widescreen ? "1" : "0");
    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = g_path_cache.find(ck);
        if (it != g_path_cache.end()) {
            if (out_is_16x9) *out_is_16x9 = it->second.is_16x9;
            return it->second.path;
        }
    }

    CachedPath res;
    std::string key, sid;
    std::filesystem::path wfolder;
    if (arcade_wrestlers_name_art_info_native(sup, c, &key, &sid, &wfolder) && !arena_sid.empty()) {
        const std::filesystem::path global_dir = arcade::program_folder() / "names" / arena_sid;
        const std::filesystem::path local_dir = wfolder.empty() ? std::filesystem::path() : (wfolder / "names" / arena_sid);
        bool ok = false;
        if (!local_dir.empty()) ok = try_pair(local_dir, key, widescreen, res.path, res.is_16x9);
        if (!ok) ok = try_pair(global_dir, key, widescreen, res.path, res.is_16x9);
        if (!ok && !sid.empty() && sid != key) {
            if (!local_dir.empty()) ok = try_pair(local_dir, sid, widescreen, res.path, res.is_16x9);
            if (!ok) ok = try_pair(global_dir, sid, widescreen, res.path, res.is_16x9);
        }
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        g_path_cache.emplace(ck, res);
    }
    if (out_is_16x9) *out_is_16x9 = res.is_16x9;
    return res.path;
}

std::filesystem::path arcade_name_art_entrance_partner(uint16_t partner_sup, int32_t partner_costume,
                                                       int32_t arena_choice, bool is_tag,
                                                       bool widescreen, bool* out_is_16x9) {
    if (out_is_16x9) *out_is_16x9 = false;
    if (partner_sup == 0) return {};
    const int32_t c = partner_costume & 3;
    const std::string arena_sid = arcade_choice_sid_native(arena_choice);
    const std::string ck = "prt|" + std::to_string(partner_sup) + "|" + std::to_string(c) + "|" +
                           arena_sid + "|" + (is_tag ? "t" : "w") + "|" + (widescreen ? "1" : "0");
    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = g_path_cache.find(ck);
        if (it != g_path_cache.end()) {
            if (out_is_16x9) *out_is_16x9 = it->second.is_16x9;
            return it->second.path;
        }
    }

    CachedPath res;
    std::string key, sid;
    if (arcade_wrestlers_name_art_info_native(partner_sup, c, &key, &sid, nullptr) && !arena_sid.empty()) {
        const std::filesystem::path afolder = arcade_choice_folder_native(arena_choice);
        const std::filesystem::path global_pres = arcade::program_folder() / "presentation" / arena_sid;
        const char* subdirs[2] = { is_tag ? "tag" : "with", is_tag ? "with" : nullptr };
        bool ok = false;
        for (const char* sub : subdirs) {
            if (!sub || ok) continue;
            if (!afolder.empty()) {
                ok = try_pair(afolder / "presentation" / sub, key, widescreen, res.path, res.is_16x9);
                if (!ok && !sid.empty() && sid != key)
                    ok = try_pair(afolder / "presentation" / sub, sid, widescreen, res.path, res.is_16x9);
            }
            if (!ok) {
                ok = try_pair(global_pres / sub, key, widescreen, res.path, res.is_16x9);
                if (!ok && !sid.empty() && sid != key)
                    ok = try_pair(global_pres / sub, sid, widescreen, res.path, res.is_16x9);
            }
        }
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        g_path_cache.emplace(ck, res);
    }
    if (out_is_16x9) *out_is_16x9 = res.is_16x9;
    return res.path;
}

std::filesystem::path arcade_name_art_entrance_title(int32_t belt_idx, int32_t arena_choice,
                                                     bool widescreen, bool* out_is_16x9) {
    if (out_is_16x9) *out_is_16x9 = false;
    if (belt_idx < 0) return {};
    const std::string arena_sid = arcade_choice_sid_native(arena_choice);
    const std::string ck = "ttl|" + std::to_string(belt_idx) + "|" + arena_sid + "|" + (widescreen ? "1" : "0");
    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = g_path_cache.find(ck);
        if (it != g_path_cache.end()) {
            if (out_is_16x9) *out_is_16x9 = it->second.is_16x9;
            return it->second.path;
        }
    }

    CachedPath res;
    if (!arena_sid.empty()) {
        const std::filesystem::path afolder = arcade_choice_folder_native(arena_choice);
        const std::filesystem::path global_dir = arcade::program_folder() / "presentation" / arena_sid / "title";
        const std::filesystem::path local_dir = afolder.empty() ? std::filesystem::path() : (afolder / "presentation" / "title");
        const char* bname = belt_name_for_index(belt_idx);
        const std::string bnum = std::to_string(belt_idx);
        bool ok = false;
        if (bname) {
            if (!local_dir.empty()) ok = try_pair(local_dir, bname, widescreen, res.path, res.is_16x9);
            if (!ok) ok = try_pair(global_dir, bname, widescreen, res.path, res.is_16x9);
        }
        if (!ok) {
            if (!local_dir.empty()) ok = try_pair(local_dir, bnum, widescreen, res.path, res.is_16x9);
            if (!ok) ok = try_pair(global_dir, bnum, widescreen, res.path, res.is_16x9);
        }
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        g_path_cache.emplace(ck, res);
    }
    if (out_is_16x9) *out_is_16x9 = res.is_16x9;
    return res.path;
}

std::filesystem::path arcade_name_art_entrance_special_ref(int32_t arena_choice,
                                                           bool widescreen, bool* out_is_16x9) {
    if (out_is_16x9) *out_is_16x9 = false;
    const std::string arena_sid = arcade_choice_sid_native(arena_choice);
    const std::string ck = "ref|" + arena_sid + "|" + (widescreen ? "1" : "0");
    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = g_path_cache.find(ck);
        if (it != g_path_cache.end()) {
            if (out_is_16x9) *out_is_16x9 = it->second.is_16x9;
            return it->second.path;
        }
    }

    CachedPath res;
    if (!arena_sid.empty()) {
        const std::filesystem::path afolder = arcade_choice_folder_native(arena_choice);
        const std::filesystem::path global_pres = arcade::program_folder() / "presentation" / arena_sid;
        bool ok = false;
        if (!afolder.empty()) {
            ok = try_pair(afolder / "presentation", "special_referee", widescreen, res.path, res.is_16x9);
            if (!ok) ok = try_pair(afolder / "presentation" / "extra", "special_referee", widescreen, res.path, res.is_16x9);
        }
        if (!ok) ok = try_pair(global_pres, "special_referee", widescreen, res.path, res.is_16x9);
        if (!ok) ok = try_pair(global_pres / "extra", "special_referee", widescreen, res.path, res.is_16x9);
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        g_path_cache.emplace(ck, res);
    }
    if (out_is_16x9) *out_is_16x9 = res.is_16x9;
    return res.path;
}

std::filesystem::path arcade_name_art_menu(uint16_t sup, int32_t costume, bool is_short) {
    if (sup == 0) return {};
    const int32_t c = costume & 3;
    const std::string ck = "mnu|" + std::to_string(sup) + "|" + std::to_string(c) + "|" + (is_short ? "s" : "l");
    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = g_path_cache.find(ck);
        if (it != g_path_cache.end()) return it->second.path;
    }

    CachedPath res;
    std::string key, sid;
    std::filesystem::path wfolder;
    if (arcade_wrestlers_name_art_info_native(sup, c, &key, &sid, &wfolder)) {
        const char* sub = is_short ? "short" : "long";
        const std::filesystem::path global_dir = arcade::program_folder() / "names" / "menu" / sub;
        const std::filesystem::path local_dir = wfolder.empty() ? std::filesystem::path() : (wfolder / "names" / "menu" / sub);
        bool ok = false;
        if (!local_dir.empty()) ok = try_pair(local_dir, key, false, res.path, res.is_16x9);
        if (!ok) ok = try_pair(global_dir, key, false, res.path, res.is_16x9);
        if (!ok && !sid.empty() && sid != key) {
            if (!local_dir.empty()) ok = try_pair(local_dir, sid, false, res.path, res.is_16x9);
            if (!ok) ok = try_pair(global_dir, sid, false, res.path, res.is_16x9);
        }
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        g_path_cache.emplace(ck, res);
    }
    return res.path;
}

std::filesystem::path arcade_name_art_vs(uint16_t sup, int32_t costume, int32_t arena_choice) {
    if (sup == 0) return {};
    const int32_t c = costume & 3;
    const std::string arena_sid = arcade_choice_sid_native(arena_choice);
    const std::string ck = "vs|" + std::to_string(sup) + "|" + std::to_string(c) + "|" + arena_sid;
    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = g_path_cache.find(ck);
        if (it != g_path_cache.end()) return it->second.path;
    }

    CachedPath res;
    std::string key, sid;
    std::filesystem::path wfolder;
    if (arcade_wrestlers_name_art_info_native(sup, c, &key, &sid, &wfolder) && !arena_sid.empty()) {
        const std::filesystem::path global_dir = arcade::program_folder() / "names" / arena_sid / "vs";
        const std::filesystem::path local_dir = wfolder.empty() ? std::filesystem::path() : (wfolder / "names" / arena_sid / "vs");
        bool ok = false;
        if (!local_dir.empty()) ok = try_pair(local_dir, key, false, res.path, res.is_16x9);
        if (!ok) ok = try_pair(global_dir, key, false, res.path, res.is_16x9);
        if (!ok && !sid.empty() && sid != key) {
            if (!local_dir.empty()) ok = try_pair(local_dir, sid, false, res.path, res.is_16x9);
            if (!ok) ok = try_pair(global_dir, sid, false, res.path, res.is_16x9);
        }
    }
    if (res.path.empty()) {
        res.path = arcade_name_art_menu(sup, c, false);
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        g_path_cache.emplace(ck, res);
    }
    return res.path;
}

std::filesystem::path arcade_name_art_vs_special_ref(int32_t arena_choice) {
    const std::string arena_sid = arcade_choice_sid_native(arena_choice);
    const std::string ck = "vsref|" + arena_sid;
    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = g_path_cache.find(ck);
        if (it != g_path_cache.end()) return it->second.path;
    }

    CachedPath res;
    if (!arena_sid.empty()) {
        const std::filesystem::path afolder = arcade_choice_folder_native(arena_choice);
        const std::filesystem::path global_dir = arcade::program_folder() / "presentation" / arena_sid / "vs";
        bool ok = false;
        if (!afolder.empty()) ok = try_pair(afolder / "presentation" / "vs", "special_referee", false, res.path, res.is_16x9);
        if (!ok) ok = try_pair(global_dir, "special_referee", false, res.path, res.is_16x9);
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        g_path_cache.emplace(ck, res);
    }
    return res.path;
}

float arcade_name_art_png_aspect(const std::filesystem::path& path) {
    if (path.empty()) return 0.0f;
    const auto u8 = path.u8string();
    const std::string key(reinterpret_cast<const char*>(u8.data()), u8.size());
    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = g_aspect_cache.find(key);
        if (it != g_aspect_cache.end()) return it->second;
    }

    float aspect = 0.0f;
    std::ifstream f(path, std::ios::binary);
    uint8_t hdr[24] = {};
    if (f.read(reinterpret_cast<char*>(hdr), 24) &&
        hdr[0] == 0x89u && hdr[1] == 'P' && hdr[2] == 'N' && hdr[3] == 'G' &&
        hdr[12] == 'I' && hdr[13] == 'H' && hdr[14] == 'D' && hdr[15] == 'R') {
        const uint32_t w = (uint32_t(hdr[16]) << 24) | (uint32_t(hdr[17]) << 16) |
                           (uint32_t(hdr[18]) << 8) | uint32_t(hdr[19]);
        const uint32_t h = (uint32_t(hdr[20]) << 24) | (uint32_t(hdr[21]) << 16) |
                           (uint32_t(hdr[22]) << 8) | uint32_t(hdr[23]);
        if (w > 0u && h > 0u) aspect = float(w) / float(h);
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        g_aspect_cache.emplace(key, aspect);
    }
    return aspect;
}

void arcade_name_art_fit_rect(float box_x0, float box_x1, float box_y0, float box_y1,
                              float png_aspect, int align_mode,
                              float* out_x0, float* out_x1, float* out_y0, float* out_y1) {
    float rx0 = box_x0, rx1 = box_x1, ry0 = box_y0, ry1 = box_y1;
    const float bw = std::fabs(box_x1 - box_x0);
    const float bh = std::fabs(box_y1 - box_y0);
    if (png_aspect > 0.01f && bw > 0.5f && bh > 0.5f) {
        const float box_ar = bw / bh;
        float draw_w = bw;
        float draw_h = bh;
        if (png_aspect > box_ar) {
            draw_h = bw / png_aspect;
        } else {
            draw_w = bh * png_aspect;
        }
        const float sx = (box_x1 >= box_x0) ? 1.0f : -1.0f;
        const float sy = (box_y1 >= box_y0) ? 1.0f : -1.0f;
        if (align_mode < 0) {
            rx0 = box_x0;
            rx1 = box_x0 + sx * draw_w;
        } else if (align_mode > 0) {
            rx1 = box_x1;
            rx0 = box_x1 - sx * draw_w;
        } else {
            const float cx = 0.5f * (box_x0 + box_x1);
            rx0 = cx - sx * 0.5f * draw_w;
            rx1 = cx + sx * 0.5f * draw_w;
        }
        const float cy = 0.5f * (box_y0 + box_y1);
        ry0 = cy - sy * 0.5f * draw_h;
        ry1 = cy + sy * 0.5f * draw_h;
    }
    if (out_x0) *out_x0 = rx0;
    if (out_x1) *out_x1 = rx1;
    if (out_y0) *out_y0 = ry0;
    if (out_y1) *out_y1 = ry1;
}

void arcade_name_art_note_text(int32_t text_ptr, uint16_t sup, int32_t costume, bool is_short) {
    if (text_ptr == 0 || sup == 0) return;
    std::lock_guard<std::mutex> lk(g_tag_mu);
    g_text_tags[text_ptr] = ArcadeMenuNameTag{ sup, costume & 3, is_short };
}

bool arcade_name_art_lookup_text(int32_t text_ptr, ArcadeMenuNameTag* out) {
    if (text_ptr == 0) return false;
    std::lock_guard<std::mutex> lk(g_tag_mu);
    const auto it = g_text_tags.find(text_ptr);
    if (it == g_text_tags.end()) return false;
    if (out) *out = it->second;
    return true;
}

void arcade_name_art_propagate_pic(int32_t text_ptr, int32_t pic_ptr) {
    if (pic_ptr == 0) return;
    std::lock_guard<std::mutex> lk(g_tag_mu);
    const auto it = g_text_tags.find(text_ptr);
    if (it != g_text_tags.end()) {
        g_pic_tags[pic_ptr] = it->second;
    } else {
        g_pic_tags.erase(pic_ptr);
    }
}

bool arcade_name_art_lookup_pic(int32_t pic_ptr, ArcadeMenuNameTag* out) {
    if (pic_ptr == 0) return false;
    std::lock_guard<std::mutex> lk(g_tag_mu);
    const auto it = g_pic_tags.find(pic_ptr);
    if (it == g_pic_tags.end()) return false;
    if (out) *out = it->second;
    return true;
}
