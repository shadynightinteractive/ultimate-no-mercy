#include "arcade_mod_importer.h"
#include "arcade_host.h"
#include "arcade_platform.h"
#include "arcade_rice_hires.h"
#include "arcade_startup_status.h"

#include "../romimport/ri_akimodel.h"
#include "../romimport/ri_capture.h"
#include "../romimport/ri_core.h"
#include "../romimport/ri_images.h"
#include "../romimport/ri_json.h"
#include "../romimport/ri_mips.h"
#include "../romimport/ri_roms.h"
#include "../romimport/ri_wmimport.h"
#include "../romimport/ri_wmmedia.h"
#include "../romimport/ri_wmmoves.h"
#include "../romimport/ri_wmroster.h"

#include "json/json.hpp"
#include "miniz.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#endif

namespace {

using json = nlohmann::json;
namespace fs = std::filesystem;

std::string lower_ascii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return s;
}

std::string to_utf8(const fs::path& p) {
    auto u = p.u8string();
    return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

bool ends_with_ci(const std::string& s, const char* suf) {
    const std::string ls = lower_ascii(s);
    const std::string sf = lower_ascii(suf);
    return ls.size() >= sf.size() && ls.compare(ls.size() - sf.size(), sf.size(), sf) == 0;
}

// Official unmodified No-Intro N64 AKI ROM CRC1/CRC2 pairs (bytes 0x10..0x18 after z64 normalize).
// Matches tools/mod_importer/rom_extractor.py OFFICIAL_N64_HEADER_CRCS.
bool is_official_aki_base_rom_header(const uint8_t hdr[0x40]) {
    uint8_t z[0x40];
    if (hdr[0] == 0x80 && hdr[1] == 0x37 && hdr[2] == 0x12 && hdr[3] == 0x40) {
        std::memcpy(z, hdr, 0x40);
    } else if (hdr[0] == 0x37 && hdr[1] == 0x80 && hdr[2] == 0x40 && hdr[3] == 0x12) {
        for (int i = 0; i < 0x40; i += 2) { z[i] = hdr[i + 1]; z[i + 1] = hdr[i]; }
    } else if (hdr[0] == 0x40 && hdr[1] == 0x12 && hdr[2] == 0x37 && hdr[3] == 0x80) {
        for (int i = 0; i < 0x40; i += 4) {
            z[i] = hdr[i + 3]; z[i + 1] = hdr[i + 2]; z[i + 2] = hdr[i + 1]; z[i + 3] = hdr[i];
        }
    } else {
        return false;
    }
    auto be32 = [&](int o) -> uint32_t {
        return (uint32_t(z[o]) << 24) | (uint32_t(z[o + 1]) << 16) | (uint32_t(z[o + 2]) << 8) | uint32_t(z[o + 3]);
    };
    const uint32_t c1 = be32(0x10), c2 = be32(0x14);
    static constexpr std::pair<uint32_t, uint32_t> kOfficial[] = {
        { 0x6C80F13Bu, 0x427EDEAAu }, // WWF No Mercy (USA) (Rev 1)
        { 0x4E4B0640u, 0x1B49BCFBu }, // WWF No Mercy (USA) v1.0
        { 0x521B97A1u, 0x05638B5Au }, // WWF No Mercy (USA) (Rev 1 alt)
        { 0x633568D9u, 0x8F8A73A9u }, // WWF No Mercy (USA) (alt)
        { 0xF5B58B10u, 0x8F71605Fu }, // WWF No Mercy (Europe)
        { 0xC02A6687u, 0x09C1B09Fu }, // WWF No Mercy (Europe) (Rev 1)
        { 0x90A59003u, 0x31089864u }, // WWF WrestleMania 2000 (USA)
        { 0x6199252Eu, 0x6280B1C9u }, // WWF WrestleMania 2000 (USA alt)
        { 0x3B9F039Bu, 0x2B95F2ACu }, // WWF WrestleMania 2000 (Europe)
        { 0xB808F043u, 0xA8F73B07u }, // WWF WrestleMania 2000 (Japan)
        { 0xDEE596ABu, 0xAF3B7AE7u }, // WCW/nWo Revenge (USA)
        { 0xB97C07D4u, 0xA6F76D7Eu }, // WCW/nWo Revenge (Europe)
        { 0xCD094235u, 0x88074B62u }, // Virtual Pro Wrestling 2 (Japan)
        { 0x952325F7u, 0x019D377Eu }, // Virtual Pro Wrestling 2 (Japan alt)
        { 0x2C3E19BDu, 0x5113EE5Eu }, // WCW vs. nWo - World Tour (USA)
        { 0x7056A13Cu, 0x2F0D35C7u }, // WCW vs. nWo - World Tour (USA) (Rev 1)
        { 0x1115C16Au, 0xC8F7F26Fu }, // WCW vs. nWo - World Tour (USA alt)
        { 0xE0C67306u, 0xC61032E8u }, // WCW vs. nWo - World Tour (Europe)
        { 0x045C08C4u, 0x4AFD798Bu }, // Virtual Pro Wrestling 64 (Japan)
        { 0xF78738E6u, 0x9C2D35B4u }, // Virtual Pro Wrestling 64 (Japan alt)
    };
    for (const auto& p : kOfficial) {
        if (p.first == c1 && p.second == c2) return true;
    }
    return false;
}

bool file_is_official_base_rom(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f.good()) return false;
    uint8_t hdr[0x40] = {};
    f.read(reinterpret_cast<char*>(hdr), 0x40);
    if (f.gcount() < 0x40) return false;
    return is_official_aki_base_rom_header(hdr);
}

int64_t file_mtime_epoch(const fs::path& p) {
    std::error_code ec;
    auto ft = fs::last_write_time(p, ec);
    if (ec) return 0;
#ifdef _WIN32
    // Match Python os.stat().st_mtime (Unix epoch seconds)
    auto sctp = std::chrono::time_point_cast<std::chrono::seconds>(
        ft - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    return static_cast<int64_t>(sctp.time_since_epoch().count());
#else
    auto sctp = std::chrono::time_point_cast<std::chrono::seconds>(
        ft - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    return static_cast<int64_t>(sctp.time_since_epoch().count());
#endif
}

bool zip_is_official_base_rom_only(const fs::path& p) {
    mz_zip_archive za{};
    if (!mz_zip_reader_init_file(&za, to_utf8(p).c_str(), 0)) return false;
    const mz_uint n = mz_zip_reader_get_num_files(&za);
    int rom_idx = -1, file_count = 0;
    for (mz_uint i = 0; i < n; ++i) {
        mz_zip_archive_file_stat st{};
        if (!mz_zip_reader_file_stat(&za, i, &st) || st.m_is_directory) continue;
        ++file_count;
        const std::string fn(st.m_filename);
        if (ends_with_ci(fn, ".z64") || ends_with_ci(fn, ".n64") || ends_with_ci(fn, ".v64")) {
            rom_idx = int(i);
        }
    }
    bool official = false;
    if (file_count == 1 && rom_idx >= 0) {
        size_t sz = 0;
        if (void* buf = mz_zip_reader_extract_to_heap(&za, mz_uint(rom_idx), &sz, 0)) {
            if (sz >= 0x40) official = is_official_aki_base_rom_header(static_cast<const uint8_t*>(buf));
            mz_free(buf);
        }
    }
    mz_zip_reader_end(&za);
    return official;
}

struct ModCandidate {
    fs::path path;
    std::string display_name;
    std::string source_key; // canonical lowercase path for quick ledger matching
};

// Discover user mod archives, mod folders, and ROM hacks in mods\ and roms\.
// Ignores internal recomp mod files (.nrm, .json, .txt) and official unmodified base AKI ROMs.
std::vector<ModCandidate> discover_candidates(const fs::path& game_dir) {
    std::vector<ModCandidate> out;
    std::set<std::string> seen;

    const char* dirs[2] = { "mods", "roms" };
    for (int di = 0; di < 2; ++di) {
        const fs::path dir = game_dir / dirs[di];
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (ec) break;
            const fs::path p = entry.path();
            const std::string fn = to_utf8(p.filename());
            if (fn.empty() || fn[0] == '.' || fn[0] == '_') continue;

            std::error_code ec2;
            const fs::path canon = fs::weakly_canonical(p, ec2);
            const std::string key = lower_ascii(to_utf8(ec2 ? p : canon));
            if (!seen.insert(key).second) continue;

            if (entry.is_regular_file(ec2)) {
                if (ends_with_ci(fn, ".zip")) {
                    if (di == 1 && zip_is_official_base_rom_only(p)) continue;
                    out.push_back({ p, fn, key });
                } else if (ends_with_ci(fn, ".z64") || ends_with_ci(fn, ".n64") || ends_with_ci(fn, ".v64")) {
                    if (!file_is_official_base_rom(p)) {
                        out.push_back({ p, fn, key });
                    }
                }
            } else if (entry.is_directory(ec2)) {
                // Only treat subdirectories in mods\ as mod folders (skip internal recomp folders if any)
                if (di == 0) {
                    out.push_back({ p, fn, key });
                }
            }
        }
    }
    return out;
}

// Find Python mod_importer package next to the EXE (tools\mod_importer\importer.py).
fs::path find_tools_dir(const fs::path& game_dir) {
    std::error_code ec;
    const fs::path cands[] = {
        game_dir / "tools",
        game_dir.parent_path() / "tools",
    };
    for (const auto& c : cands) {
        if (fs::is_regular_file(c / "mod_importer" / "importer.py", ec)) {
            return c;
        }
    }
    return {};
}

#ifdef _WIN32
std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

int run_python_importer(const fs::path& tools_dir, const fs::path& game_dir,
                        const std::vector<std::string>& extra_args, bool hide_console) {
    // Build command line: python -m mod_importer.importer --game-dir "<game_dir>" <extra_args...>
    std::string cmd = "python -m mod_importer.importer --game-dir \"" + to_utf8(game_dir) + "\"";
    for (const auto& a : extra_args) {
        cmd += " ";
        if (a.find(' ') != std::string::npos || a.find('\"') != std::string::npos) {
            cmd += "\"" + a + "\"";
        } else {
            cmd += a;
        }
    }

    // Set PYTHONPATH=<tools_dir> cleanly for the child process
    std::wstring prev_pp;
    DWORD need = GetEnvironmentVariableW(L"PYTHONPATH", nullptr, 0);
    if (need > 0) {
        prev_pp.resize(need);
        GetEnvironmentVariableW(L"PYTHONPATH", prev_pp.data(), need);
        if (!prev_pp.empty() && prev_pp.back() == L'\0') prev_pp.pop_back();
    }
    std::wstring new_pp = utf8_to_wide(to_utf8(tools_dir));
    if (!prev_pp.empty()) new_pp += L";" + prev_pp;
    SetEnvironmentVariableW(L"PYTHONPATH", new_pp.c_str());

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    if (hide_console) {
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
    }
    PROCESS_INFORMATION pi{};
    std::wstring wcmd = utf8_to_wide(cmd);
    std::wstring wdir = utf8_to_wide(to_utf8(game_dir));
    const DWORD flags = hide_console ? CREATE_NO_WINDOW : 0;
    BOOL ok = CreateProcessW(nullptr, wcmd.data(), nullptr, nullptr, FALSE, flags, nullptr, wdir.c_str(), &si, &pi);

    // Restore PYTHONPATH
    SetEnvironmentVariableW(L"PYTHONPATH", prev_pp.empty() ? nullptr : prev_pp.c_str());

    if (!ok) {
        fprintf(stderr, "[mod_importer] failed to launch python (err=%lu)\n", static_cast<unsigned long>(GetLastError()));
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 0;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return int(exit_code);
}

// Show clean native Windows modal prompt: Auto Import All / Select Wrestlers & Arenas / Skip
// Returns: 1 = Auto Import All, 2 = Select Wrestlers & Arenas, 3 = Skip
int prompt_user_for_new_mods(const std::vector<ModCandidate>& unseen) {
    std::string body = "New mod(s) were found in your mods\\ or roms\\ folder:\n\n";
    const size_t show_max = std::min<size_t>(unseen.size(), 8);
    for (size_t i = 0; i < show_max; ++i) {
        body += "  • " + unseen[i].display_name + "\n";
    }
    if (unseen.size() > show_max) {
        body += "  • ... and " + std::to_string(unseen.size() - show_max) + " more\n";
    }
    body += "\nAll imports are 100% additive & isolated — stock wrestlers, moves, textures, and arenas are never overwritten.\n"
            "You can also run the standalone Mod Importer app anytime outside the game.";

    const std::wstring wtitle = L"Ultimate No Mercy — New Mods Detected";
    const std::wstring wmain  = L"New Mods Ready to Import";
    const std::wstring wbody  = utf8_to_wide(body);

    const TASKDIALOG_BUTTON buttons[] = {
        { 101, L"Auto Import All\nImport every new wrestler, arena, custom move, and HD texture automatically" },
        { 102, L"Select Wrestlers && Arenas...\nOpen the interactive checklist to pick specific wrestlers and arenas" },
        { 103, L"Skip for Now\nLaunch the game without importing these mods" },
    };

    TASKDIALOGCONFIG cfg{};
    cfg.cbSize = sizeof(cfg);
    cfg.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    cfg.pszWindowTitle = wtitle.c_str();
    cfg.pszMainInstruction = wmain.c_str();
    cfg.pszContent = wbody.c_str();
    cfg.cButtons = 3;
    cfg.pButtons = buttons;
    cfg.nDefaultButton = 102;

    int chosen = 103;
    using TaskDialogIndirectFn = HRESULT(WINAPI*)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE hComCtl = LoadLibraryW(L"comctl32.dll");
    auto pTaskDialogIndirect = hComCtl
        ? reinterpret_cast<TaskDialogIndirectFn>(GetProcAddress(hComCtl, "TaskDialogIndirect"))
        : nullptr;
    if (pTaskDialogIndirect && SUCCEEDED(pTaskDialogIndirect(&cfg, &chosen, nullptr, nullptr))) {
        if (hComCtl) FreeLibrary(hComCtl);
        if (chosen == 101) return 1;
        if (chosen == 102) return 2;
        return 3;
    }
    if (hComCtl) FreeLibrary(hComCtl);

    // Fallback to standard MessageBoxW if TaskDialogIndirect unavailable
    std::wstring fb = wbody + L"\n\nYes = Auto Import All\nNo = Open Selector Window\nCancel = Skip";
    int mb = MessageBoxW(nullptr, fb.c_str(), wtitle.c_str(), MB_YESNOCANCEL | MB_ICONINFORMATION);
    if (mb == IDYES) return 1;
    if (mb == IDNO) return 2;
    return 3;
}
#endif

} // namespace

void arcade_mod_importer_startup_check() {
#ifndef _WIN32
    return;
#else
    // Never block headless QA runs or when explicitly disabled
    if (const char* out = std::getenv("WCW_OUTPUT"); out && std::strcmp(out, "none") == 0) return;
    if (const char* sk = std::getenv("NM_SKIP_MOD_PROMPT"); sk && std::strcmp(sk, "1") == 0) return;

    const fs::path game_dir = arcade::program_folder();
    const fs::path tools_dir = find_tools_dir(game_dir);
    if (tools_dir.empty()) return;

    const std::vector<ModCandidate> cands = discover_candidates(game_dir);
    if (cands.empty()) return;

    // Load content\mod_imports.json to filter out already-imported or skipped mods (<1 ms)
    std::set<std::string> handled_paths;
    std::set<std::string> handled_names;
    {
        std::ifstream f(game_dir / "content" / "mod_imports.json");
        if (f.good()) {
            const json j = json::parse(f, nullptr, false);
            if (!j.is_discarded() && j.is_object() && j.contains("mods") && j["mods"].is_object()) {
                for (auto it = j["mods"].begin(); it != j["mods"].end(); ++it) {
                    const auto& e = it.value();
                    if (!e.is_object()) continue;
                    const std::string st = e.value("status", "");
                    if (st != "imported" && st != "partial" && st != "skipped") continue;
                    const std::string sp = e.value("source_path", "");
                    if (!sp.empty()) {
                        std::error_code ec;
                        const fs::path psp(utf8_to_wide(sp));
                        const fs::path cp = fs::weakly_canonical(psp, ec);
                        handled_paths.insert(lower_ascii(to_utf8(ec ? psp : cp)));
                        handled_names.insert(lower_ascii(to_utf8(psp.filename())));
                    }
                }
            }
        }
    }

    std::vector<ModCandidate> unseen;
    for (const auto& c : cands) {
        if (handled_paths.count(c.source_key) || handled_names.count(lower_ascii(c.display_name))) {
            continue;
        }
        unseen.push_back(c);
    }
    if (unseen.empty()) return;

    fprintf(stderr, "[mod_importer] detected %zu unseen mod(s) in mods\\ / roms\\\n", unseen.size());
    fflush(stderr);

    const int choice = prompt_user_for_new_mods(unseen);
    std::vector<std::string> mod_args;
    if (choice == 1) {
        startup_status::status("Importing new mods (wrestlers, arenas, custom moves & HD textures)...");
        mod_args.push_back("--auto");
        mod_args.push_back("--mods");
        for (const auto& u : unseen) mod_args.push_back(to_utf8(u.path));
        run_python_importer(tools_dir, game_dir, mod_args, true);
        arcade_rice::reload();
    } else if (choice == 2) {
        startup_status::status("Waiting for Mod Importer selection...");
        mod_args.push_back("--select");
        mod_args.push_back("--new-only");
        mod_args.push_back("--mods");
        for (const auto& u : unseen) mod_args.push_back(to_utf8(u.path));
        run_python_importer(tools_dir, game_dir, mod_args, false);
        arcade_rice::reload();
    } else {
        mod_args.push_back("--skip");
        mod_args.push_back("--mods");
        for (const auto& u : unseen) mod_args.push_back(to_utf8(u.path));
        run_python_importer(tools_dir, game_dir, mod_args, true);
    }
#endif
}

// ================================================================================================
// Native CLI: --mod-rom-extract <jobs.json>
// Extracts 100% authentic 3D models (model/model.json + c0..3.bin + files/*.bin + photo.bin)
// from WM2000 and NMPlus V3 ROM hacks using the ROM's own MIPS model builder via ri::Emu.
// ================================================================================================
namespace {

static const int kNmFileFields[] = {
    8, 10, 12, 16, 18, 20, 24, 26, 28, 32, 34, 36, 40, 42, 44, 48, 50, 52, 56, 58, 60,
    64, 66, 68, 72, 74, 76, 80, 82, 84, 88, 90, 92, 96, 98, 100, 104, 106, 108, 112, 114, 116,
    120, 122, 124, 128, 130, 132, 136, 138, 140, 144, 146, 148, 152, 154, 156, 160, 162, 164, 168,
    176, 178, 180, 184, 186, 188, 192, 194, 196, 200, 202, 204, 208, 210, 212, 216, 218, 220,
    224, 228, 232, 236, 240, 244, 248, 252, 256, 260, 268, 272, 276, 280, 288, 292, 296, 300,
    304, 308, 312, 316, 320, 324, 328, 332, 336, 340, 344, 348, 352, 356, 360, 364, 368, 372,
    376, 380, 384, 388, 392, 396, 400, 404, 408, 412, 416, 420, 424, 428, 432, 436, 440, 444,
    448, 452, 456, 460, 464, 468, 472, 476, 488, 496, 500, 504, 512, 516, 520, 528, 532, 536,
    540, 544, 552, 556, 560, 564, 568, 576, 580, 584, 588, 590, 592, 594, 604, 606
};

static const int kNmSrc2Un[38][2] = {
    { 0, 0 }, { 1, 1 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 8 }, { 8, 9 }, { 9, 0xA }, { 0xA, 0xB },
    { 0x1C, 0xC }, { 0x1D, 0xF }, { 0x1E, 0x12 }, { 0x1F, 0x13 }, { 0x20, 0x15 }, { 0x21, 0x18 }, { 0x22, 0x1B },
    { 0xC, 0x1E }, { 0xD, 0x1F }, { 0x11, 0x21 }, { 0x12, 0x22 }, { 0x13, 0x24 }, { 0x14, 0x25 }, { 0xF, 0x27 },
    { 0x10, 0x28 }, { 0x15, 0x2A }, { 0x16, 0x2B }, { 0x17, 0x2D }, { 0x18, 0x2E }, { 0x19, 0x30 }, { 0x1A, 0x31 },
    { 0x1B, 0x32 }, { 0xE, 0x33 }, { 0x23, 0x36 }, { 0x24, 0x37 }, { 0xB, 0x39 }, { 0x25, 0x3C }
};

struct ModWmEmu : ri::Emu {
    uint32_t heap;
    ModWmEmu(const ri::Bytes& img, const ri::RomFiles& F, uint32_t heap0) : ri::Emu(img), heap(heap0) {
        hooks[0x80000898] = [this](ri::Emu& e) {
            uint32_t n = (e.r[4] + 15u) & ~15u;
            e.r[2] = heap;
            heap += n;
            return true;
        };
        hooks[0x800009A0] = [](ri::Emu&) { return true; };
        hooks[0x80003DD4] = [&F](ri::Emu& e) {
            const ri::Bytes* d = F.get(e.r[5] & 0xFFFFu);
            e.w32(e.r[4] + 8u, d ? static_cast<uint32_t>(d->size()) : 0u);
            e.r[2] = e.r[4];
            return true;
        };
        hooks[0x80003E98] = [&F](ri::Emu& e) {
            const ri::Bytes* d = F.get(e.r[5] & 0xFFFFu);
            if (d) {
                e.w32(e.r[4] + 8u, static_cast<uint32_t>(d->size()));
                e.wbytes(e.r[6], *d);
            } else {
                e.w32(e.r[4] + 8u, 0u);
            }
            e.r[2] = e.r[4];
            return true;
        };
        auto ret0 = [](ri::Emu& e) { e.r[2] = 0; return true; };
        hooks[0x8002A250] = ret0;
        hooks[0x8002A2C0] = ret0;
    }
    ri::Bytes image() const { return ri::Bytes(mem(), mem() + SIZE); }
};

void patch_wrestler_json_model(
    const fs::path& w_dir,
    int body_type,
    const std::vector<std::vector<int>>& safe_looks,
    const std::string& moveset_hex = "") {
    const fs::path jp = w_dir / "wrestler.json";
    std::error_code ec;
    if (!fs::is_regular_file(jp, ec)) return;
    std::ifstream ifs(jp);
    json j = json::parse(ifs, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return;
    j["model"] = "model/model.json";
    if (!safe_looks.empty()) {
        j["looks"] = safe_looks;
    }
    if (!moveset_hex.empty()) {
        j["moveset"] = moveset_hex;
    }
    // Extracted WM2000 ROM hacks play their own theme.bin+theme.meta (or neutral fallback when absent);
    // never leave a raw WM2000 slot ID that would leak mismatched stock No Mercy pyro/lighting FX.
    j["music"] = nullptr;
    if (body_type >= 0) {
        (void)body_type;
    }
    std::ofstream ofs(jp, std::ios::binary | std::ios::trunc);
    ofs << j.dump(2) << "\n";
}

int extract_wm2000_models(const json& spec, ri::Roms& R, const ri::RomFiles& nm, const fs::path& game_dir) {
    const fs::path rom_path = fs::u8path(spec.at("rom_path").get<std::string>());
    const uint32_t table_off = spec.at("table_off").get<uint32_t>();
    const uint32_t count = spec.at("count").get<uint32_t>();
    const uint32_t base = spec.at("base").get<uint32_t>();

    auto rom_bytes = std::make_shared<ri::Bytes>(ri::read_rom_file(rom_path));
    if (rom_bytes->size() < 0x150000) {
        fprintf(stderr, "[mod-rom-extract] WM2000 ROM too small: %s\n", to_utf8(rom_path).c_str());
        return 2;
    }
    const ri::GameInfo gi{ "wm2000_mod", "", table_off, count, base };
    const ri::RomFiles wmf(rom_bytes, gi);

    const ri::Bytes main_ram = ri::wm_main_ram(*rom_bytes);
    const std::vector<ri::WmRecord> roster = ri::wm_roster(main_ram);

    constexpr uint32_t COSTUMES = 0x80090320u;
    constexpr uint32_t RECORDS = 0x80294A10u;
    constexpr uint32_t PART_LIST = 0x800B0FC0u;
    constexpr uint32_t PART_STRUCT = 0x8008DC30u;
    constexpr uint32_t PART_COSTUME = 0x8009E8F0u;
    constexpr uint32_t POOL = 0x80700000u;
    constexpr uint32_t HAND_KINDS = 0x80041CC4u;

    // 1. Build Select RAM image straight from this ROM (no hardcoded SHA-1!)
    ri::Bytes sel_img(0x800000u, 0u);
    auto copy_seg = [&](ri::Bytes& dst, uint32_t va, uint32_t roff, uint32_t len) {
        const uint32_t off = va & 0x7FFFFFu;
        if (roff + len <= rom_bytes->size() && off + len <= dst.size()) {
            std::memcpy(dst.data() + off, rom_bytes->data() + roff, len);
        }
    };
    copy_seg(sel_img, 0x80000400u, 0x001000u, 0x4B0C0u);
    copy_seg(sel_img, 0x800E1BB0u, 0x04C180u, 0x27210u);
    copy_seg(sel_img, 0x8011C920u, 0x0809F0u, 0x51D30u);

    ModWmEmu S(sel_img, wmf, 0x80600000u);
    S.call(0x800F6180u, {}, {}, 0x807FF000u, 50'000'000);
    S.w32(0x8004138Cu, RECORDS);
    S.wbytes(RECORDS, ri::Bytes(76 * 188, 0));
    S.call(0x8000ADA4u, {}, {}, 0x807FF000u, 300'000'000);

    // 2. Build Match base RAM image straight from this ROM
    ri::Bytes match_base(0x800000u, 0u);
    copy_seg(match_base, 0x80000400u, 0x001000u, 0x4B0C0u);
    copy_seg(match_base, 0x800E1BA0u, 0x0D2730u, 0x72372u);
    for (int i = 0; i < 76 * 4; i++) {
        const uint32_t a = (COSTUMES & 0x7FFFFFu) + 66u * i + 45u;
        std::memcpy(match_base.data() + a, S.mem() + a, 21);
    }
    ri::put_be32(match_base.data() + 0x55C10u, POOL);
    ri::put_be16(match_base.data() + 0x56580u, 0u);
    ri::put_be16(match_base.data() + 0x56582u, 0u);

    const uint8_t* hk_ptr = main_ram.data() + (HAND_KINDS & 0x7FFFFFu);
    const std::vector<const uint8_t*> kinds = { hk_ptr, hk_ptr, hk_ptr, hk_ptr };

    // Capture Select RAM image once (kept clean for WmModMover & wm_video).
    // Build a separate theme_ram copy and auto-detect the WM2000 ROM's N64 music bank
    // (ctl="N64 ", smp="N64 " +0x2660, hdr=ctl-0xA50 with n_fx in 0x20..0x200) so shifted
    // ROM-hack music banks (WCW SK, Badd Blood, etc.) extract authentic theme.bin universally!
    const ri::Bytes sel_ram = S.image();
    ri::Bytes theme_ram;
    bool has_theme_bank = false;
    try {
        const auto& rb = *rom_bytes;
        uint32_t found_hdr = 0, found_ctl = 0, found_smp = 0;
        for (size_t off = 0x1000000u; off + 0x2664u <= rb.size() && off < 0x1A00000u; off++) {
            if (rb[off] == 'N' && rb[off + 1] == '6' && rb[off + 2] == '4' && rb[off + 3] == ' ' &&
                rb[off + 0x2660u] == 'N' && rb[off + 0x2661u] == '6' && rb[off + 0x2662u] == '4' && rb[off + 0x2663u] == ' ' &&
                off >= 0xA50u) {
                const uint32_t n_fx = ri::be32(rb, off - 0xA50u);
                if (n_fx >= 0x20u && n_fx <= 0x200u) {
                    found_hdr = static_cast<uint32_t>(off - 0xA50u);
                    found_ctl = static_cast<uint32_t>(off);
                    found_smp = static_cast<uint32_t>(off + 0x2660u);
                    break;
                }
            }
        }
        if (found_ctl != 0) {
            theme_ram = sel_ram;
            ri::BankAt ba = ri::bank_place_at(theme_ram, rb, found_hdr, found_ctl, found_smp, 0x80362B50u, 0x803635B0u);
            ri::put_be32(&theme_ram[0x800571ECu & 0x7FFFFFu], ba.B);
            has_theme_bank = true;
        }
    } catch (const std::exception& ex) {
        fprintf(stderr, "[mod-rom-extract] WM2000 music bank warn: %s\n", ex.what());
    }
    std::unique_ptr<ri::WmModMover> mover;
    {
        std::error_code ec;
        fs::path ri_data = game_dir / "firstrun" / "romimport";
        if (!fs::is_directory(ri_data / "loadmaps", ec)) {
            ri_data = game_dir / "tools" / "romimport";
        }
        if (fs::is_directory(ri_data / "loadmaps", ec)) {
            try {
                const fs::path movelib_bin = game_dir / "content" / "movelib_wm2000.bin";
                mover = std::make_unique<ri::WmModMover>(R, wmf, sel_ram, ri_data, movelib_bin);
            } catch (const std::exception& ex) {
                fprintf(stderr, "[mod-rom-extract] WM2000 moveset porter init warn: %s\n", ex.what());
            }
        }
    }

    const bool moves_only = spec.value("moves_only", false);
    int ok_cnt = 0;
    for (const auto& job : spec.at("jobs")) {
        const int k = job.at("roster_index").get<int>();
        const fs::path out_dir = fs::u8path(job.at("out_dir").get<std::string>());
        const std::string sid = job.value("sid", std::string("wm_mod_") + std::to_string(k));
        if (k < 0 || k >= static_cast<int>(roster.size())) continue;
        const ri::WmRecord& rec = roster[size_t(k)];
        try {
            if (moves_only) {
                if (!mover) continue;
                ri::WmPortedMoveset mv = mover->port(
                    rec, -1, sid,
                    "Ported from WM2000 ROM hack by Ultimate No Mercy Mod Importer (isolated to this wrestler).");
                if (!mv.moves_json.empty()) {
                    ri::write_file(out_dir / "moves.json", mv.moves_json);
                    patch_wrestler_json_model(out_dir, -1, {}, mv.packed_hex);
                    ok_cnt++;
                    fprintf(stderr, "[mod-rom-extract] WM2000 moves ok: %s (k=%d, fell=%d)\n", sid.c_str(), k, mv.fell);
                }
                continue;
            }
            std::vector<ri::WmCapture> cap_objs(4);
            for (int c = 0; c < 4; c++) {
                // Step 2: participant struct
                ri::Bytes snap(S.mem() + 0x600000u, S.mem() + 0x800000u);
                S.wbytes(0x807A0000u, ri::Bytes(244, 0));
                S.call(0x8000B048u, { static_cast<uint32_t>(rec.id), static_cast<uint32_t>(c), 0x807A0000u }, {}, 0x807FF000u, 20'000'000);
                ri::Bytes part = S.rbytes(0x807A0000u, 244);
                std::memcpy(S.mem() + 0x600000u, snap.data(), snap.size());

                // Step 3: load slot 0
                ri::Bytes m = match_base;
                for (int i = 0; i < 40; i++) ri::put_be16(m.data() + (PART_LIST & 0x7FFFFFu) + 2 * i, i == 0 ? static_cast<uint16_t>(rec.id) : 0xFFu);
                std::memcpy(m.data() + (PART_STRUCT & 0x7FFFFFu), part.data(), 244);
                m[(PART_COSTUME & 0x7FFFFFu)] = static_cast<uint8_t>(c);
                ModWmEmu E(m, wmf, 0x80600000u);
                E.call(0x800144C0u, { 0u, static_cast<uint32_t>(rec.id), static_cast<uint32_t>(c) }, {}, 0x807FF000u, 200'000'000);
                cap_objs[size_t(c)] = ri::wm_capture(E.image(), 0);
            }
            std::vector<const ri::WmCapture*> caps = { &cap_objs[0], &cap_objs[1], &cap_objs[2], &cap_objs[3] };
            ri::WmModel M = ri::wm_like_model(wmf, nm, caps, kinds, rec, sid, true);
            fs::create_directories(out_dir);
            ri::model_write(out_dir, M.descs, M.pool);
            std::error_code ec;
            if (!fs::is_regular_file(out_dir / "photo.bin", ec)) {
                ri::Bytes photo = ri::photo_from_pool(M.descs[0], M.pool, nm);
                ri::write_file(out_dir / "photo.bin", photo);
            }
            // Extract authentic WM2000 ROM entrance theme (theme.bin + theme.meta) when present
            bool got_theme = false;
            if (has_theme_bank) {
                try {
                    if (ri::wm_theme_sound(theme_ram, rec.music) >= 0) {
                        ri::FolderTheme ft = ri::wm_theme_folder(*rom_bytes, theme_ram, rec.music);
                        ri::write_file(out_dir / "theme.bin", ft.bin);
                        ri::write_file(out_dir / "theme.meta", ft.meta);
                        got_theme = true;
                    }
                } catch (const std::exception& ex) {
                    fprintf(stderr, "[mod-rom-extract] WM2000 theme warn %s (mus=%d): %s\n", sid.c_str(), rec.music, ex.what());
                }
            }
            // Extract authentic WM2000 ROM Titantron (video.bin) when present
            bool got_video = false;
            try {
                if (rec.video > 0) {
                    ri::FolderVideo fv = ri::wm_video(wmf, sel_ram, rec.video);
                    if (!fv.bin.empty()) {
                        ri::write_file(out_dir / "video.bin", fv.bin);
                        got_video = true;
                    }
                }
            } catch (const std::exception& ex) {
                fprintf(stderr, "[mod-rom-extract] WM2000 video warn %s (vid=%d): %s\n", sid.c_str(), rec.video, ex.what());
            }
            // Port authentic WM2000 ROM moveset (moves.json + packed moveset hex)
            std::string moveset_hex;
            if (mover) {
                try {
                    ri::WmPortedMoveset mv = mover->port(
                        rec, -1, sid,
                        "Ported from WM2000 ROM hack by Ultimate No Mercy Mod Importer (isolated to this wrestler).");
                    if (!mv.moves_json.empty()) {
                        ri::write_file(out_dir / "moves.json", mv.moves_json);
                        moveset_hex = mv.packed_hex;
                    }
                } catch (const std::exception& ex) {
                    fprintf(stderr, "[mod-rom-extract] WM2000 moves warn %s: %s\n", sid.c_str(), ex.what());
                }
            }
            const int body_type = (rec.id >> 8) == 0x0A ? 15 : 2;
            std::vector<std::vector<int>> safe_looks;
            for (int c = 0; c < 4; c++) safe_looks.push_back(ri::nm_plain_looks(body_type, 0, c));
            patch_wrestler_json_model(out_dir, body_type, safe_looks, moveset_hex);
            ok_cnt++;
            fprintf(stderr, "[mod-rom-extract] WM2000 ok: %s (k=%d, %zu files, theme=%d, video=%d, moves=%d)\n",
                    sid.c_str(), k, M.pool.data.size(), int(got_theme), int(got_video), int(!moveset_hex.empty()));
        } catch (const std::exception& ex) {
            fprintf(stderr, "[mod-rom-extract] WM2000 warn %s (k=%d): %s\n", sid.c_str(), k, ex.what());
        }
    }
    return ok_cnt > 0 ? 0 : 1;
}

int extract_nmplus_models(const json& spec, const ri::RomFiles& nm) {
    const fs::path rom_path = fs::u8path(spec.at("rom_path").get<std::string>());
    const uint32_t table_off = spec.at("table_off").get<uint32_t>();
    const uint32_t count = spec.at("count").get<uint32_t>();
    const uint32_t base = spec.at("base").get<uint32_t>();

    auto rom_bytes = std::make_shared<ri::Bytes>(ri::read_rom_file(rom_path));
    if (rom_bytes->size() < 0x260000) {
        fprintf(stderr, "[mod-rom-extract] NMPlus ROM too small: %s\n", to_utf8(rom_path).c_str());
        return 2;
    }
    const ri::GameInfo gi{ "nmplus_mod", "", table_off, count, base };
    const ri::RomFiles nmp(rom_bytes, gi);

    // Load ROM code (+ NMPlus V3 extended part tables when present)
    ri::Bytes ram(0x800000u, 0u);
    auto copy_seg = [&](uint32_t va, uint32_t roff, uint32_t len) {
        const uint32_t off = va & 0x7FFFFFu;
        if (roff + len <= rom_bytes->size() && off + len <= ram.size()) {
            std::memcpy(ram.data() + off, rom_bytes->data() + roff, len);
        }
    };
    const bool is_nmplus = (spec.at("engine").get<std::string>() == "nmplus_v3");
    copy_seg(0x80000400u, 0x001000u, 0x56310u);
    if (is_nmplus) {
        copy_seg(0x800DAEB0u, 0x0573D0u, 0x29EB0u);
        copy_seg(0x80107C80u, 0x0AE420u, 0x4EEA0u);
        copy_seg(0x80400FF0u, 0x1BD1D0u, 0x9F010u);
    }

    // Auto-detect model builder address: NMPlus V3 = 0x80018ACC, Rev 1 = 0x80018A3C, v1.0 = 0x80018ADC
    uint32_t build_va = is_nmplus ? 0x80018ACCu : 0x80018A3Cu;
    if (!is_nmplus) {
        for (uint32_t cand : { 0x80018A3Cu, 0x80018ADCu, 0x80018ACCu }) {
            const uint32_t off = cand & 0x7FFFFFu;
            if (off + 8u <= ram.size() && ram[off] == 0x3Cu && ram[off + 1u] == 0x02u) {
                build_va = cand;
                break;
            }
        }
    }
    const uint32_t NM_STRUCTS = 0x80401010u;
    const uint32_t BUILD = build_va;
    constexpr uint32_t GLOB_N[3] = { 0x800A9EA0u, 0x800931E4u, 0x80099508u };
    constexpr int STATES[4][4] = { { 0, 0, 0, 0 }, { 1, 1, 3, 0x20 }, { 1, 0, 3, 0 }, { 0, 1, 2, 0x20 } };

    std::set<int> ff(std::begin(kNmFileFields), std::end(kNmFileFields));
    const ri::Bytes* f1 = nmp.get(1);
    if (!f1) {
        fprintf(stderr, "[mod-rom-extract] NMPlus file 1 missing\n");
        return 2;
    }

    auto ours = [&](uint32_t v) -> bool {
        if (v < 0x800u || v >= count) return false;
        const ri::Bytes* b = nmp.get(v);
        if (!b || b->empty()) return false;
        const ri::Bytes* g = v <= nm.count() ? nm.get(v) : nullptr;
        return !g || *g != *b;
    };

    auto run_nm_model = [&](const ri::Bytes& un, const int st[4]) -> ri::Bytes {
        ri::Emu E(ram);
        for (int i = 0; i < 3; i++) E.w8(GLOB_N[i], static_cast<uint8_t>(st[i]));
        ri::Bytes u = un;
        u.push_back(0);
        E.wbytes(0x80781000u, u);
        E.wbytes(0x80782000u, ri::Bytes(0x270, 0));
        E.w8(0x80782000u + 0x254u, static_cast<uint8_t>(st[3]));
        E.call(BUILD, { 0x80781000u, 0x80782000u }, {}, 0x807FF000u, 3'000'000);
        return E.rbytes(0x80782000u, 0x270);
    };

    int ok_cnt = 0;
    for (const auto& job : spec.at("jobs")) {
        const int ord = job.at("ordinal").get<int>();
        const fs::path out_dir = fs::u8path(job.at("out_dir").get<std::string>());
        const std::string sid = job.value("sid", std::string("nmplus_") + std::to_string(ord));
        if (ord <= 0 || ord >= 200) continue;
        try {
            std::vector<ri::Bytes> descs;
            std::vector<std::vector<int>> keeps;
            std::set<uint32_t> named;
            int body_type = 2;
            int c_body[4] = { 2, 2, 2, 2 };
            int c_skin[4] = { 0, 0, 0, 0 };
            int c_hair_c[4] = { 0, 0, 0, 0 };
            ri::Bytes first_raw;
            for (int c = 0; c < 4; c++) {
                uint16_t app_idx = static_cast<uint16_t>((ord - 1) * 4 + c);
                if (is_nmplus) {
                    const uint32_t ca = (NM_STRUCTS + static_cast<uint32_t>(ord) * 0x50u + static_cast<uint32_t>(c) * 0x14u) & 0x7FFFFFu;
                    app_idx = ri::be16(ram, ca + 0x0Eu);
                }
                if (static_cast<size_t>(app_idx) * 0x26u + 0x26u > f1->size()) {
                    throw std::runtime_error("appearance index out of range");
                }
                ri::Bytes un(0x3F, 0);
                const uint8_t* app = f1->data() + static_cast<size_t>(app_idx) * 0x26u;
                for (const auto& p : kNmSrc2Un) un[size_t(p[1])] = app[p[0]];
                c_body[c] = app[0] < 16 ? int(app[0]) : 2;
                c_skin[c] = int(app[1] & 7u);
                c_hair_c[c] = int(app[0x1F] & 7u);
                if (c == 0) body_type = c_body[0];

                std::vector<ri::Bytes> ms;
                for (const auto& st : STATES) ms.push_back(run_nm_model(un, st));
                std::set<int> keep;
                for (int k = 0; k < 0x254; k++) for (const auto& m : ms) if (m[size_t(k)] != ms[0][size_t(k)]) keep.insert(k);
                for (int k = 0x258; k < 0x270; k++) for (const auto& m : ms) if (m[size_t(k)] != ms[0][size_t(k)]) keep.insert(k);
                // Keep ONLY runtime flags byte 0x254 (area_change/hats_off/etc., matching ri_akimodel.cpp).
                // Bytes 0x255 (skin), 0x256 (hair_colour), and 0x257 (layer_order) are costume-specific
                // and must come from the ROM's extracted descriptor c0..3.bin.
                keep.insert(0x254);

                const ri::Bytes& d = ms[0];
                if (c == 0) first_raw = d;
                for (int k = 0; k < 0x270; k += 2) {
                    const uint32_t v = ri::be16(d, size_t(k));
                    if (keep.count(k) || !ff.count(k) || !ours(v)) continue;
                    named.insert(v);
                }
                descs.push_back(d);
                keeps.emplace_back(keep.begin(), keep.end());
            }

            std::set<uint32_t> want;
            for (uint32_t v : named) {
                want.insert(v);
                if (ours(v + 1u)) want.insert(v + 1u);
            }
            std::vector<uint32_t> order(want.begin(), want.end());
            std::map<uint32_t, int> index;
            for (size_t i = 0; i < order.size(); i++) index[order[i]] = static_cast<int>(i);

            fs::create_directories(out_dir / "model" / "files");
            ri::ojson names_ = ri::ojson::array();
            for (uint32_t v : order) {
                const ri::Bytes& b = nmp(v);
                const std::string fn = ri::strf("files/%04x_%s.bin", v, ri::sha1_hex(b).substr(0, 12).c_str());
                ri::write_file(out_dir / "model" / fn, b);
                names_.push_back(fn);
            }
            ri::ojson cos = ri::ojson::array();
            for (int c = 0; c < 4; c++) {
                ri::Bytes& d = descs[size_t(c)];
                std::set<int> keep(keeps[size_t(c)].begin(), keeps[size_t(c)].end());
                ri::ojson fl = ri::ojson::array();
                for (int k = 0; k < 0x270; k += 2) {
                    const uint32_t v = ri::be16(d, size_t(k));
                    if (keep.count(k) || !index.count(v) || !ff.count(k)) continue;
                    fl.push_back(ri::ojson::array({ k, index[v] }));
                    ri::put_be16(d.data() + k, 0u);
                }
                ri::write_file(out_dir / "model" / ri::strf("c%d.bin", c), d);
                ri::ojson e = ri::ojson::object();
                e["descriptor"] = ri::strf("c%d.bin", c);
                e["keep"] = keeps[size_t(c)];
                e["fields"] = fl;
                cos.push_back(e);
            }
            ri::ojson mj = ri::ojson::object();
            mj["format"] = 1;
            mj["about"] = "Extracted by Ultimate No Mercy Mod Importer via ROM MIPS model builder.";
            mj["files"] = names_;
            mj["costumes"] = cos;
            ri::write_file(out_dir / "model" / "model.json", mj.dump(2) + "\n");

            // Write safe stock plain looks (preserving each costume's real body_type, skin, and
            // hair_colour) so stock parts_build_model_host never sees out-of-range NMPlus indices.
            std::vector<std::vector<int>> safe_looks;
            for (int c = 0; c < 4; c++) {
                auto lk = ri::nm_plain_looks(c_body[c], 0, c);
                if (lk.size() > 14) {
                    lk[1] = c_skin[c];
                    lk[14] = c_hair_c[c];
                }
                safe_looks.push_back(std::move(lk));
            }
            // Extract any ROM-hack-modified shared head/hair palettes (0x1EB1..0x1EB8) once at the
            // mod pack root (_rom_files/<XXXX>.bin) so the scoped native file loader serves them for
            // this pack's wrestlers during skel_textures() without affecting stock wrestlers.
            {
                const fs::path pack_rf = out_dir.parent_path() / "_rom_files";
                for (uint32_t hpal = 0x1EB1u; hpal <= 0x1EB8u; ++hpal) {
                    if (!ours(hpal)) continue;
                    const fs::path dst = pack_rf / ri::strf("%04X.bin", hpal);
                    if (fs::exists(dst)) continue;
                    const ri::Bytes* pb = nmp.get(hpal);
                    if (pb && !pb->empty()) ri::write_file(dst, *pb);
                }
            }
            patch_wrestler_json_model(out_dir, body_type, safe_looks);
            ok_cnt++;
            fprintf(stderr, "[mod-rom-extract] NMPlus ok: %s (ord=%d, %zu custom files)\n", sid.c_str(), ord, order.size());
        } catch (const std::exception& ex) {
            fprintf(stderr, "[mod-rom-extract] NMPlus warn %s (ord=%d): %s\n", sid.c_str(), ord, ex.what());
        }
    }
    return ok_cnt > 0 ? 0 : 1;
}

}  // namespace

int arcade_mod_importer_rom_extract_cli(int argc, char** argv) {
    std::string jobs_path;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--mod-rom-extract") == 0 && i + 1 < argc) {
            jobs_path = argv[i + 1];
            break;
        }
    }
    if (jobs_path.empty()) {
        fprintf(stderr, "[mod-rom-extract] usage: --mod-rom-extract <jobs.json>\n");
        return 2;
    }
    try {
        std::ifstream ifs(fs::u8path(jobs_path));
        json spec = json::parse(ifs);
        const std::string engine = spec.at("engine").get<std::string>();
        const fs::path game_dir = fs::u8path(spec.at("game_dir").get<std::string>());
        ri::Roms R(game_dir / "roms");
        const ri::RomFiles* nm = R.files("nomercy");
        if (!nm) {
            fprintf(stderr, "[mod-rom-extract] stock WWF No Mercy ROM not found in %s\n", to_utf8(game_dir / "roms").c_str());
            return 3;
        }
        if (engine == "wm2000") return extract_wm2000_models(spec, R, *nm, game_dir);
        if (engine == "nmplus_v3" || engine == "nomercy") return extract_nmplus_models(spec, *nm);
        fprintf(stderr, "[mod-rom-extract] unsupported engine: %s\n", engine.c_str());
        return 4;
    } catch (const std::exception& ex) {
        fprintf(stderr, "[mod-rom-extract] error: %s\n", ex.what());
        return 5;
    }
}
