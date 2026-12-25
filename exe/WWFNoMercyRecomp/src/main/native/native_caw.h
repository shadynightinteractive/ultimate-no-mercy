// native_caw.h -- Extended CAW parts: what the hooks in the native_rom_*.cpp files call.
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace caw { struct CawResolved; }

// ---- arcade_wrestlers.cpp (section 5) ----
int32_t arcade_caw_overlay_native(uint8_t* rdram, uint32_t desc, const caw::CawResolved& r);
std::filesystem::path arcade_caw_root();                 // content\caw_parts
std::filesystem::path arcade_caw_sidecar_path();         // <save>.caw.json
struct ArcadeCawFolderParts { uint16_t id; uint8_t costume; std::array<uint8_t, 38> looks; std::string json, sid; };
std::vector<ArcadeCawFolderParts> arcade_caw_folder_parts();
bool arcade_caw_looks_in_folders(const uint8_t looks[38], uint16_t but_id, uint8_t but_costume);
void arcade_wrestler_model_loaded_native(uint32_t desc);

// ---- CAW -> folder wrestler sync (wrestlers\caw\<slug>\wrestler.json) ----
struct ArcadeCawSlotData {
    uint16_t slot_id = 0;                       // 0x0A01..0x0A12 or 0x0B01..0x0B12
    bool occupied = false;                      // false if blank / deleted
    struct Costume {
        std::string name, short_name, nick;
        int height = 0, weight = 0, music = 0, video = 0;
        std::array<uint8_t, 38> looks{};
        std::string caw_parts_json;             // JSON object text from CawPartRegistry::ext_to_json, or "" if none
    };
    std::array<Costume, 4> costumes{};
    std::array<uint8_t, 216> moveset{};
};
void arcade_caw_folders_sync(const std::vector<ArcadeCawSlotData>& slots, bool allow_delete);
std::vector<uint16_t> arcade_editable_extra_builtin_ids();
struct ArcadeMoveSlotPatch {
    uint16_t slot = 0;
    uint16_t move = 0;
    uint8_t f2 = 0;
    uint8_t f3 = 0;
    uint8_t f4 = 0;
};

struct ArcadeProfilePatch {
    bool has_name = false;
    bool has_short_name = false;
    bool has_nick = false;
    bool has_height = false;
    bool has_weight = false;
    bool has_music = false;
    bool has_video = false;
    std::string name;
    std::string short_name;
    std::string nick;
    int height = 0;
    int weight = 0;
    int music = 0;
    int video = 0;
};

bool arcade_builtin_is_native_editable(uint16_t id);
void arcade_save_builtin_override(uint16_t id, const ArcadeCawSlotData& data, bool full_record);
void arcade_save_folder_moves_override(uint16_t id, const uint8_t* moves216,
                                       const std::vector<ArcadeMoveSlotPatch>& patches,
                                       const ArcadeProfilePatch* profile_patch = nullptr);
bool arcade_wrestler_slot_is_overridden(uint16_t id, uint16_t slot);

// ---- for arcade_view.cpp (section 6): safe from any thread ----
struct NativeCawHud { bool on = false; std::string title, label, detail, filter; int index = 0, count = 0; };
bool native_caw_hud(NativeCawHud& out);
void native_caw_request(int what);                       // 1 next source game, 2 previous, 3 all games

namespace native {
// build (B1, B2)
const uint8_t* caw_build_begin(int32_t slot, const uint8_t* looks, uint8_t clean[0x40], bool editor_buffer);
void caw_build_overlay(int32_t slot);
// part lists (P1-P3, G2, G3 + native host-buffer menu hooks)
bool caw_list_wants_count();
struct CawCounting { CawCounting(); ~CawCounting(); };
void caw_list_stock_entry(int32_t part, int32_t group, uint8_t id);
bool caw_list_past_end(int32_t part, int32_t group, int32_t stock_count, int32_t past, uint32_t out);
bool caw_list_past_end_host(int32_t part, int32_t group, int32_t stock_count, int32_t past, uint8_t* out, size_t cap);
int32_t caw_list_extra_count(int32_t part, int32_t group);
void caw_list_opened(int32_t part, int32_t group, int32_t stock_count);
bool caw_is_part_token(int32_t part, uint8_t id_byte);
bool caw_find_option_host(int32_t part, uint8_t id_byte, uint8_t* out, size_t cap);
int32_t caw_selected_index_for_token(int32_t part, int32_t group, uint8_t id_byte, int32_t stock_visible);
void caw_list_fix_items();
// two-step CAW game-filter picker (Arena Picker style: pick Game -> pick Part)
bool caw_game_picker_available(int32_t part);
int32_t caw_game_picker_count(int32_t part);
int32_t caw_game_picker_initial_index(int32_t part, uint8_t cur_val);
bool caw_game_picker_label(int32_t part, int32_t index, uint8_t* out, size_t cap);
void caw_game_picker_select(int32_t part, int32_t index);
void caw_game_picker_clear();
bool caw_game_picker_is_active();
bool caw_game_picker_imported_only();
int32_t caw_game_picker_selected_index();
bool caw_game_picker_selected_label(uint8_t* out, size_t cap);
// editor (E1, E2)
void caw_editor_open(int32_t id, int32_t costume, uint32_t looks_buf, bool has_record);
void caw_editor_ensure_open(int32_t id, int32_t costume, uint32_t looks_buf, bool has_record);
bool caw_is_editor_looks_addr(uint32_t addr);
void caw_editor_close();
// pack (K1, K2)
const uint8_t* caw_looks_for_pack(const uint8_t* unpacked, uint8_t clean[0x40], int32_t packed, bool editor_buffer);
struct CawPackGuard { CawPackGuard(); ~CawPackGuard(); };
// save (S1-S4) and the frame (T1)
void caw_sidecar_save(int group);                        // 0: the save image's wrestlers, 1: the created superstars
void caw_sidecar_load();
void caw_sync_folders(int group, bool allow_delete);     // 0: main save 0xA01..0xA12, 1: pak 0xB01..0xB12
void caw_save_builtin_override(uint32_t id, int32_t ord, bool full_record);
void caw_frame();
// Automated 3D CAW visual QA sweeper (--qa-caw=<spec> --qa-out=<dir>); no-op unless enabled via CLI.
void caw_qa_sweep_frame();
}
