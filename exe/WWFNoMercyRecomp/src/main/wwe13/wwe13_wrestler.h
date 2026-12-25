// wwe13_wrestler -- WWE '13 (Wii) skinned 3D wrestlers built from the player's own disc (.w13w) and skinned live onto
// No Mercy's 19-bone AKI skeleton for native D3D12/Vulkan rendering via G_EX_WWE13_WRESTLER (0x64000102).
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace wwe13_wrestler {

// The .w13w file's magic and version, the maker's version, and the G_EX_WWE13_WRESTLER command word.
constexpr uint32_t W13W_MAGIC = 0x57313357u;          // "W13W" (also stamped into DESC(slot) + 0x268)
constexpr uint32_t W13W_VERSION = 1u;
constexpr int WRESTLER_MAKER_VERSION = 7;
constexpr uint32_t G_EX_WWE13_WRESTLER = 0x64000102u;

// One bone, and how it maps onto No Mercy's skeleton.
struct Bone {
    std::string name;
    int32_t parent = -1;
    float t[3] = {};            // local translation in WWE '13 bind space
    float r[3] = {};            // local Euler XYZ (radians) in WWE '13 bind space
    // Precomputed at load time in No Mercy model space (+X Left, +Y Up, +Z Forward, Rx(180) * scale):
    float bind_pos[3] = {};     // bind world position (NM units)
    float rest_pos[3] = {};     // rest-pose position (NM units, arms & legs straight down)
    float rest_off[3] = {};     // rest_pos - parent.rest_pos
    float q_bind_to_rest[4] = { 0, 0, 0, 1 };  // quaternion rotating bind -> rest (x,y,z,w)
    int nm_bone = 1;            // primary mapped NM bone (1..19)
    int helper_kind = 0;        // 0=direct, 1=clavicle, 2=thigh_x, 3=neck_x, 4=upperarm_x, 5=wrist_x, 6=wrist_x2, 7=finger
    int helper_side = 0;        // 0=none, 1=left(+X), -1=right(-X)
    int finger_idx = 0;         // 0..4 (thumb..pinky), seg 0..2 packed as finger*4 + seg
};

// One skinned vertex.
struct Vert {
    float p[3];                 // bind position in NM space (+X, -Y, -Z) * scale
    float n[3];                 // bind normal in NM space (+nx, -ny, -nz)
    float u, v;
    uint16_t b[3];              // up to 3 bone indices
    float w[3];                 // bone weights (sum to 1.0)
};

// A run of indices drawn with one texture and one cull mode.
struct DrawGroup {
    uint8_t tex_slot = 0;       // 0 = opaque body (color), 1 = alpha hair (trans)
    uint8_t cull = 2;           // 2 = single-sided (GX_CULL_BACK -> D3D12 CULL_FRONT), 0 = two-sided
    uint32_t idx_start = 0;
    uint32_t idx_count = 0;
};

// A wrestler's model in memory: its two pictures, bones, vertices, indices and draw groups.
struct Model {
    bool ok = false;
    float scale = 0.95f;
    float pelvis_rest_y = 91.7f;
    uint32_t body_w = 0, body_h = 0;
    std::vector<uint8_t> body_rgba;
    uint32_t hair_w = 0, hair_h = 0;
    std::vector<uint8_t> hair_rgba;
    std::vector<Bone> bones;
    std::vector<Vert> verts;
    std::vector<uint32_t> indices;
    std::vector<DrawGroup> draws;
    // Renderer-owned texture IDs (-1 until uploaded by arcade_view)
    int body_tex_id = -1;
    int hair_tex_id = -1;
    uint64_t last_use = 0;
};

// ---- Disc Extractor / Builder (called by arcade_wwe13_media.cpp) ----
bool build_from_pac(const std::vector<uint8_t>& ch_pac, const std::string& attire_entry,
                    float scale, std::vector<uint8_t>& out_w13w, std::string& why);

// A photo file made from entry `entry` of group `group` in the disc's menu pack.
bool make_photo_bin(const std::vector<uint8_t>& menu_hd_pac, const std::string& group,
                    const std::string& entry, std::vector<uint8_t>& out_photo, std::string& why);

// ---- Runtime Registry & Skinning (called by arcade_wrestlers.cpp, arcade_scene.cpp, arcade_view.cpp) ----
// The registry: emptied; a wrestler's files (four costumes and an entrance model) registered, giving his
// number; a registered model looked up.
void clear_registry();
int register_wrestler(const std::filesystem::path& folder, const std::array<std::string, 4>& costume_files,
                      const std::string& entrance_file);
Model* get_model(int w13_id, int costume, bool entrance);
void prefetch_model(int w13_id, int costume, bool entrance);
void collect_lru(size_t max_models, std::vector<int>& out_dead_tex_ids);

// Skins all vertices of `m` into No Mercy world space from the slot's 20 live bone world matrices
// (row-vector 4x4, translation in [12..14], read from SIXA_80091CC0 + slot*0x1810 + k*0xDC + 0x5C)
// and live hand pose byte (SIXA_80076588 + slot).
void skin_slot(const Model& m, const float nm_bones[20][16], int8_t hand_pose,
               std::vector<float>& out_pos, std::vector<float>& out_nrm);

}  // namespace wwe13_wrestler
