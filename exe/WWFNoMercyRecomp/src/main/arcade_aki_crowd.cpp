// arcade_aki_crowd.cpp -- Host bridge for ROM-built 18-archetype AKI Ringside Crowd (akicrowd).
// Loads or generates content/aki_crowd/<key>.akic on a worker thread from the player's own
// WWF No Mercy (USA Rev 1) ROM in roms\, keeping the game thread stall-free.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include "akicrowd/aki_crowd_gen.h"
#include "../romimport/ri_roms.h"
#include "arcade_host.h"

namespace {
std::mutex g_pool_mtx;
uint64_t g_pool_key = 0;
std::shared_ptr<const aki_crowd::Pool> g_pool_cached;
}  // namespace

std::shared_ptr<const aki_crowd::Pool> arcade_aki_crowd_pool(
    const std::array<aki_crowd::Skeleton, aki_crowd::GROUPS>& sk, std::string& why) {
    try {
        ri::Roms R(arcade::program_folder() / "roms");
        const auto rom = R.rom("nomercy");
        const ri::RomFiles* files = R.files("nomercy");
        if (!rom || !files) { why = "the No Mercy ROM isn't there"; return nullptr; }
        const std::unique_ptr<aki_crowd::Source> src = aki_crowd::rom_source(*rom, *files);
        const aki_crowd::GenConfig cfg;
        const uint64_t key = aki_crowd::pool_key(*src, cfg, sk);
        {
            std::lock_guard<std::mutex> lock(g_pool_mtx);
            if (g_pool_cached && g_pool_key == key) return g_pool_cached;
        }
        char name[40];
        std::snprintf(name, sizeof name, "%016llx.akic", static_cast<unsigned long long>(key));
        const std::filesystem::path file = arcade::program_folder() / "content" / "aki_crowd" / name;
        auto pool = std::make_shared<aki_crowd::Pool>();
        std::string w;
        if (aki_crowd::load(file, *pool, w) && aki_crowd::validate(*pool, sk, nullptr, w)) {
            fprintf(stderr, "[akicrowd] loaded cached %d-fan pool (%s)\n", aki_crowd::ARCHETYPES, name); fflush(stderr);
            std::lock_guard<std::mutex> lock(g_pool_mtx);
            g_pool_key = key;
            g_pool_cached = pool;
            return pool;
        }
        std::string report;
        const bool ok = aki_crowd::generate(*src, cfg, sk, *pool, why, &report);
        fprintf(stderr, "[akicrowd] %s", report.c_str()); fflush(stderr);
        if (!ok) return nullptr;
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(), ec);
        if (!aki_crowd::save(*pool, file, w)) {
            fprintf(stderr, "[akicrowd] the pool isn't kept (%s)\n", w.c_str()); fflush(stderr);
        }
        if (const char* d = std::getenv("WCW_AKI_CROWD_DUMP")) (void)aki_crowd::dump(*pool, d, w);
        {
            std::lock_guard<std::mutex> lock(g_pool_mtx);
            g_pool_key = key;
            g_pool_cached = pool;
        }
        return pool;
    } catch (const std::exception& e) { why = e.what(); }
    catch (...) { why = "the ROM's reading stopped"; }
    return nullptr;
}
