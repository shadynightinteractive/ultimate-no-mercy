// native_hd.cpp -- native full-detail folder wrestler renderer migrated from mod/src/hd.c.
//
// Builds per-slot RT64 extended display-list stubs, blends shared bone vertices, animates hand
// poses, and applies/restores per-bone scale and skeleton joint offsets around func_80002730.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lift_mem.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_hd.h"

namespace arcade_view {
void set_hd_pack(int man, uint32_t addr);
}

uint32_t arcade_packs_address(uint8_t* rdram, int32_t which);
uint32_t arcade_packs_reserve(uint8_t* rdram, uint32_t bytes);
int32_t arcade_wrestlers_hd_count_native();
bool arcade_wrestlers_hd_meta_native(int32_t i, uint32_t* out_words_11, uint32_t* out_bones_28x6,
                                     uint8_t* out_joint_bp_15x2, float* out_joint_xyz_15x3);
int32_t arcade_wrestlers_hd_helpers_native(int32_t i, uint8_t* out_u8_8x4, float* out_f32_8x8);
uint32_t arcade_hd_blend_native(uint8_t* rdram, const uint32_t* bones_28x6, uint32_t table,
                                uint32_t vtx, const float* mats_28x16, uint32_t valid_bones_mask);
void arcade_hd_hand_native(uint8_t* rdram, uint32_t e, uint32_t n, uint32_t vb, uint32_t tb,
                           const int16_t* shape5);

namespace {

constexpr u32 GAME_RAM_TOP     = nm::consts::Memory::kReadableEnd;
// True when p lies inside the game's RAM window (at or above rdram_min and below 0xA0000000).
inline bool is_game_ptr(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < GAME_RAM_TOP; }

constexpr u32 BONES_BASE       = nm::addr::model_slot_bones;  // SIXA_80091CC0
constexpr u32 DESC_BASE        = nm::addr::model_slot_records;  // SIXA_800A8980
constexpr u32 HD_STUBS         = nm::addr::hd_stubs;
constexpr u32 HD_STUB_BYTES    = 72u;
constexpr int HD_SLOTS         = 16;   // Fits cleanly inside HD_STUBS 0x806CC000..0x806E8100 (16*4032 = 64,512 B < 114,944 B)
constexpr int HD_BONE_N        = 28;
constexpr int HD_JOINTS        = 15;
constexpr int HD_HELPERS_MAX   = 8;
constexpr int HD_MODELS_MAX    = 16;
constexpr int PACK_COUNT       = 2;
constexpr float HD_SUB         = 16.0f;

constexpr u32 kBoneStride         = nm::consts::RecordSize::kBone;
constexpr u32 kBoneWorldMtxOff    = 0x5Cu;
constexpr u32 kBonePrevWorldMtxOff = kBoneWorldMtxOff + nm::consts::RecordSize::kMtxF;

constexpr u32 SKEL_MAGIC_AT       = 0x268u;
constexpr u32 SKEL_WM_FLAGS       = 0x264u;
constexpr u32 SKEL_MAGIC_WM       = 0x574D324Bu;
constexpr u32 SKEL_WM_HD          = 0x20000000u;
constexpr u32 SKEL_WM_HD_MODEL    = 0x0F000000u;
constexpr u32 SKEL_WM_HD_MODEL_AT = 24u;

// Address of the bone-node block for a model slot (0x1810 bytes per slot).
inline u32 bones_of(int slot) { return BONES_BASE + static_cast<u32>(slot) * 0x1810u; }
// Address of the model descriptor record for a slot (0x270 bytes per slot).
inline u32 desc_of(int slot) { return DESC_BASE + static_cast<u32>(slot) * 0x270u; }
// Typed view of bone node k inside a slot's bone block (0xDC bytes per node).
inline nm::view::BoneView bone_of(u32 bones, int k) {
    return nm::view::BoneView(bones + static_cast<u32>(k) * kBoneStride);
}
// Address of the display-list stub for slot s, bone k. Each bone owns two 72-byte stubs;
// noz selects the second one (the variant written without the depth-toggle commands).
inline u32 hd_stub_addr(int s, int k, bool noz) {
    return HD_STUBS + (static_cast<u32>(s) * 28u + static_cast<u32>(k)) * 2u * HD_STUB_BYTES +
           (noz ? HD_STUB_BYTES : 0u);
}

struct HdJoint {
    u8 bone = 0, parent = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct HdHelper {
    u8 id = 0, base = 0, driver = 0, mode = 0; // mode: 0=swing, 1=twist, 2=full
    float pivot[3] = { 0.0f, 0.0f, 0.0f };
    float axis[3]  = { 1.0f, 0.0f, 0.0f };
    float fraction = 0.35f;
    float max_deg  = 0.0f;
};

struct HdModel {
    int pack = 0;
    u32 vtx_off = 0, vtx_bytes = 0, dl_off = 0, dl_bytes = 0;
    u32 bl_off = 0, ha_off = 0, hand_r = 0, hand_l = 0;
    u32 desc_off = 0, desc_bytes = 0, idx_off = 0;
    u32 bones[HD_BONE_N * 6]{};  // [k*6 + 0..5]: dl, dln, vtx, vtxn, bl, bln
    HdJoint joints[HD_JOINTS]{};
    HdHelper helpers[HD_HELPERS_MAX]{};
    int helper_n = 0;
    u32 valid_bones_mask = 0x000FFFFEu; // bits 1..19 + active helper slots 20..27
};

HdModel g_models[HD_MODELS_MAX];
int g_models_n = 0;
bool g_models_init = false;

u32 g_vtx_at[HD_SLOTS]{};
u32 g_dl_at[HD_SLOTS]{};
u32 g_desc_at[HD_SLOTS]{};
u32 g_slot_desc[HD_SLOTS]{};
const HdModel* g_slot_model[HD_SLOTS]{};
u8 g_hd_on[HD_SLOTS]{};
int g_hd_any = 0;
float g_saved[HD_SLOTS][HD_BONE_N][32]{};
s16 g_shown[HD_SLOTS][2]{};
float g_m[HD_BONE_N][16]{};

constexpr s16 kHdShape[11][5] = {
    { 200,  200,  200,  200,  200 },
    {   0, -256, -256, -256, -256 },
    {   0, -256, -256, -256, -256 },
    { 256,  256, -256,  256,  256 },
    {   0,  200, -256, -256, -256 },
    { 180, -256,  256,  256,  256 },
    { 256,  256,  256,  256,  256 },
    { 200, -256,  256,  256,  256 },
    { 120, -256,  170,  170,  170 },
    { 256, -256, -256,  256,  256 },
    { 180, -256,  200,  200,  200 },
};

constexpr u8 kHdPoseL[20] = { 0, 8, 4, 5, 6, 1, 3, 3, 5, 2, 0, 9, 9, 7, 7, 2, 0, 1, 8, 0 };
constexpr u8 kHdPoseR[20] = { 0, 0, 4, 0, 0, 0, 0, 3, 5, 0, 9, 0, 9, 0, 7, 2, 8, 1, 8, 0 };

// One-time setup: pulls every full-detail model's metadata (pack offsets, per-bone table, joint
// list) from the wrestler pack layer, then reserves per-slot vertex, display-list and descriptor
// buffers sized for the largest model. Does nothing on later calls.
void models_ready() {
    if (g_models_init) return;
    g_models_init = true;
    int n = arcade_wrestlers_hd_count_native();
    if (n > HD_MODELS_MAX) n = HD_MODELS_MAX;
    for (int i = 0; i < n; i++) {
        u32 words[11]{};
        u8 jbp[HD_JOINTS * 2]{};
        float jxyz[HD_JOINTS * 3]{};
        HdModel& M = g_models[i];
        if (!arcade_wrestlers_hd_meta_native(i, words, M.bones, jbp, jxyz)) continue;
        M.pack       = PACK_COUNT + i;
        M.vtx_off    = words[0];
        M.vtx_bytes  = words[1];
        M.dl_off     = words[2];
        M.dl_bytes   = words[3];
        M.bl_off     = words[4];
        M.ha_off     = words[5];
        M.hand_r     = words[6];
        M.hand_l     = words[7];
        M.desc_off   = words[8];
        M.desc_bytes = words[9];
        M.idx_off    = words[10];
        for (int j = 0; j < HD_JOINTS; j++) {
            M.joints[j].bone   = jbp[j * 2 + 0];
            M.joints[j].parent = jbp[j * 2 + 1];
            M.joints[j].x      = jxyz[j * 3 + 0];
            M.joints[j].y      = jxyz[j * 3 + 1];
            M.joints[j].z      = jxyz[j * 3 + 2];
        }
        M.valid_bones_mask = 0x000FFFFEu;
        u8 hu8[HD_HELPERS_MAX * 4]{};
        float hf32[HD_HELPERS_MAX * 8]{};
        M.helper_n = arcade_wrestlers_hd_helpers_native(i, hu8, hf32);
        if (M.helper_n > HD_HELPERS_MAX) M.helper_n = HD_HELPERS_MAX;
        for (int k = 0; k < M.helper_n; k++) {
            HdHelper& h = M.helpers[k];
            h.id       = hu8[k * 4 + 0];
            h.base     = hu8[k * 4 + 1];
            h.driver   = hu8[k * 4 + 2];
            h.mode     = hu8[k * 4 + 3];
            h.pivot[0] = hf32[k * 8 + 0]; h.pivot[1] = hf32[k * 8 + 1]; h.pivot[2] = hf32[k * 8 + 2];
            h.axis[0]  = hf32[k * 8 + 3]; h.axis[1]  = hf32[k * 8 + 4]; h.axis[2]  = hf32[k * 8 + 5];
            h.fraction = hf32[k * 8 + 6];
            h.max_deg  = hf32[k * 8 + 7];
            if (h.id >= 20u && h.id < u8(HD_BONE_N)) M.valid_bones_mask |= (1u << h.id);
        }
    }
    g_models_n = n;
    if (n <= 0) return;
    u32 vtx_max = 0, dl_max = 0, desc_max = 0;
    for (int i = 0; i < g_models_n; i++) {
        if (g_models[i].vtx_bytes > vtx_max) vtx_max = g_models[i].vtx_bytes;
        if (g_models[i].dl_bytes > dl_max) dl_max = g_models[i].dl_bytes;
        if (g_models[i].desc_bytes > desc_max) desc_max = g_models[i].desc_bytes;
    }
    for (int s = 0; s < HD_SLOTS; s++) {
        g_vtx_at[s]  = arcade_packs_reserve(lift_rdram, vtx_max);
        g_dl_at[s]   = arcade_packs_reserve(lift_rdram, dl_max);
        g_desc_at[s] = arcade_packs_reserve(lift_rdram, desc_max);
    }
}

// Writes one extended display-list stub at o that wraps a call to `list`. With z set, the stub
// also emits the D9 geometry-mode pair around the call and uses the alternate E2 render-mode word.
void write_stub(u32 o, u32 list, bool z) {
    auto emit = [&](u32 a, u32 b) {
        const nm::view::GfxView cmd(o);
        cmd.w0_u() = a;
        cmd.w1_u() = b;
        o += nm::view::GfxView::kStride;
    };
    emit(0xE0525464u, 0x10000064u);
    emit(0x6400002Cu, 1u);
    if (z) emit(0xD9FFFFFFu, 1u);
    emit(0xE200001Cu, z ? 0x0F0A7038u : 0x0F0A7008u);
    emit(0xDE000000u, list);
    if (z) emit(0xD9FFFFFEu, 0u);
    emit(0xE200001Cu, 0x0F0A7008u);
    emit(0x6400002Cu, 0u);
    emit(0xDF000000u, 0u);
}

// Prepares slot s to draw model M: copies its vertices into the slot buffer, relocates the
// display list (descriptor and FD-opcode operands) and descriptor table to this slot's buffers
// and the pack base, then writes both stub variants for every bone that has a list.
void build_slot(int s, const HdModel* M) {
    const u32 pack_base = arcade_packs_address(lift_rdram, M->pack);
    arcade_view::set_hd_pack(static_cast<int>(M - g_models), pack_base);

    const P<u32> vtx_src = nm::ptr<u32>(pack_base + M->vtx_off);
    // Copy the model's vertex data word-for-word into this slot's private vertex buffer.
    const P<u32> vtx_dst = nm::ptr<u32>(g_vtx_at[s]);
    for (u32 i = 0; i < M->vtx_bytes / 4u; i++) {
        vtx_dst[static_cast<s32>(i)] = vtx_src[static_cast<s32>(i)];
    }

    // Copy the display list, rebasing 0x64000034 operands onto the slot descriptor table and
    // FD-opcode operands onto the pack base.
    const nm::view::GfxView dl_src(pack_base + M->dl_off);
    const nm::view::GfxView dl_dst(g_dl_at[s]);
    for (u32 i = 0; i < M->dl_bytes / nm::view::GfxView::kStride; i++) {
        const u32 w0 = dl_src[i].w0_u();
        u32 w1 = dl_src[i].w1_u();
        const u32 op = w0 >> 24;
        if (w0 == 0x64000034u) w1 += g_desc_at[s];
        else if (op == 0xFDu) w1 += pack_base;
        dl_dst[i].w0_u() = w0;
        dl_dst[i].w1_u() = w1;
    }

    // Copy the 16-byte descriptor entries, pointing them at the slot vertices and the pack's index data.
    const P<u32> desc_src = nm::ptr<u32>(pack_base + M->desc_off);
    const P<u32> desc_dst = nm::ptr<u32>(g_desc_at[s]);
    for (u32 i = 0; i < M->desc_bytes / 16u; i++) {
        const s32 base = static_cast<s32>(i * 4u);
        desc_dst[base + 0] = static_cast<u32>(desc_src[base + 0]) + g_vtx_at[s];
        desc_dst[base + 1] = desc_src[base + 1];
        desc_dst[base + 2] = static_cast<u32>(desc_src[base + 2]) + pack_base + M->idx_off;
        desc_dst[base + 3] = desc_src[base + 3];
    }

    // Emit the depth and no-depth stubs for each bone that owns a display list.
    for (int k = 0; k < HD_BONE_N; k++) {
        const u32 dln = M->bones[k * 6 + 1];
        const u32 list = dln ? (g_dl_at[s] + M->bones[k * 6 + 0]) : 0u;
        if (!list) continue;
        write_stub(hd_stub_addr(s, k, false), list, true);
        write_stub(hd_stub_addr(s, k, true),  list, false);
    }
}

// Inverts the upper-left 3x3 of a 4x4 matrix (elements 0-2, 4-6, 8-10) into the 9-float array o.
// A zero determinant is treated as 1 so the result stays finite.
void inv3(const float* m, float* o) {
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float A = e * i - f * h, B = f * g - d * i, C = d * h - e * g;
    float det = a * A + b * B + c * C;
    if (det == 0.0f) det = 1.0f;
    const float q = 1.0f / det;
    o[0] = A * q; o[1] = (c * h - b * i) * q; o[2] = (b * f - c * e) * q;
    o[3] = B * q; o[4] = (a * i - c * g) * q; o[5] = (c * d - a * f) * q;
    o[6] = C * q; o[7] = (b * g - a * h) * q; o[8] = (a * e - b * d) * q;
}

// Normalizes the 3 basis rows of a row-vector 4x4 matrix's upper-left 3x3 into a pure orthonormal
// rotation matrix (so non-uniform wrestler body scale never distorts swing-twist decomposition).
void extract_pure_rot_rows(const float* m, float r[9]) {
    for (int row = 0; row < 3; row++) {
        const float x = m[row * 4 + 0], y = m[row * 4 + 1], z = m[row * 4 + 2];
        const float len = std::sqrt(x * x + y * y + z * z);
        if (len > 1e-6f) {
            r[row * 3 + 0] = x / len; r[row * 3 + 1] = y / len; r[row * 3 + 2] = z / len;
        } else {
            r[row * 3 + 0] = (row == 0) ? 1.0f : 0.0f;
            r[row * 3 + 1] = (row == 1) ? 1.0f : 0.0f;
            r[row * 3 + 2] = (row == 2) ? 1.0f : 0.0f;
        }
    }
}

// Converts a column-vector 3x3 rotation matrix `c` (row-major 3x3) to a shortest-arc unit quaternion (w >= 0).
void rot_col_to_quat(const float c[9], float& qw, float& qx, float& qy, float& qz) {
    const float tr = c[0] + c[4] + c[8];
    if (tr > 0.0f) {
        const float s = std::sqrt(tr + 1.0f) * 2.0f;
        qw = 0.25f * s;
        qx = (c[7] - c[5]) / s;
        qy = (c[2] - c[6]) / s;
        qz = (c[3] - c[1]) / s;
    } else if (c[0] > c[4] && c[0] > c[8]) {
        const float s = std::sqrt(1.0f + c[0] - c[4] - c[8]) * 2.0f;
        qw = (c[7] - c[5]) / s;
        qx = 0.25f * s;
        qy = (c[1] + c[3]) / s;
        qz = (c[2] + c[6]) / s;
    } else if (c[4] > c[8]) {
        const float s = std::sqrt(1.0f + c[4] - c[0] - c[8]) * 2.0f;
        qw = (c[2] - c[6]) / s;
        qx = (c[1] + c[3]) / s;
        qy = 0.25f * s;
        qz = (c[5] + c[7]) / s;
    } else {
        const float s = std::sqrt(1.0f + c[8] - c[0] - c[4]) * 2.0f;
        qw = (c[3] - c[1]) / s;
        qx = (c[2] + c[6]) / s;
        qy = (c[5] + c[7]) / s;
        qz = 0.25f * s;
    }
    const float n = std::sqrt(qw * qw + qx * qx + qy * qy + qz * qz);
    if (n > 1e-6f) { qw /= n; qx /= n; qy /= n; qz /= n; } else { qw = 1.0f; qx = qy = qz = 0.0f; }
    if (qw < 0.0f) { qw = -qw; qx = -qx; qy = -qy; qz = -qz; }
}

// Evaluates opt-in procedural helper bone `h` (slot 20..27) into `g_m[h.id]` using exact
// swing-twist quaternion decomposition of `driver` relative to `base` anchored at `h.pivot`.
void eval_hd_helper(const HdHelper& h, float mats[HD_BONE_N][16]) {
    if (h.id < 20u || h.id >= u8(HD_BONE_N) || h.base < 1u || h.base >= u8(HD_BONE_N) ||
        h.driver < 1u || h.driver >= u8(HD_BONE_N)) return;
    const float* mb = mats[h.base];
    const float* md = mats[h.driver];
    float rb[9], rd[9];
    extract_pure_rot_rows(mb, rb);
    extract_pure_rot_rows(md, rd);

    // Relative rotation in base's local frame: R_rel_row = rd * rb^T, so R_rel_col = R_rel_row^T = rb * rd^T.
    float rc[9];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            rc[i * 3 + j] = rb[i * 3 + 0] * rd[j * 3 + 0] +
                            rb[i * 3 + 1] * rd[j * 3 + 1] +
                            rb[i * 3 + 2] * rd[j * 3 + 2];
        }
    }
    float qw, qx, qy, qz;
    rot_col_to_quat(rc, qw, qx, qy, qz);

    // Swing-twist decomposition around h.axis (unit vector in base space): q = q_swing * q_twist.
    float uw = qw, ux = qx, uy = qy, uz = qz;
    if (h.mode == 0u || h.mode == 1u) {
        const float dot = qx * h.axis[0] + qy * h.axis[1] + qz * h.axis[2];
        float tw = qw, tx = h.axis[0] * dot, ty = h.axis[1] * dot, tz = h.axis[2] * dot;
        const float tn = std::sqrt(tw * tw + tx * tx + ty * ty + tz * tz);
        if (tn > 1e-6f) {
            tw /= tn; tx /= tn; ty /= tn; tz /= tn;
            if (tw < 0.0f) { tw = -tw; tx = -tx; ty = -ty; tz = -tz; }
        } else {
            tw = 1.0f; tx = ty = tz = 0.0f;
        }
        if (h.mode == 1u) {
            uw = tw; ux = tx; uy = ty; uz = tz;
        } else {
            // q_swing = q * conj(q_twist)
            uw =  qw * tw + qx * tx + qy * ty + qz * tz;
            ux = -qw * tx + qx * tw - qy * tz + qz * ty;
            uy = -qw * ty + qx * tz + qy * tw - qz * tx;
            uz = -qw * tz - qx * ty + qy * tx + qz * tw;
            const float sn = std::sqrt(uw * uw + ux * ux + uy * uy + uz * uz);
            if (sn > 1e-6f) { uw /= sn; ux /= sn; uy /= sn; uz /= sn; } else { uw = 1.0f; ux = uy = uz = 0.0f; }
            if (uw < 0.0f) { uw = -uw; ux = -ux; uy = -uy; uz = -uz; }
        }
    }

    // Scale rotation angle by h.fraction (and optional h.max_deg clamp).
    const float vn = std::sqrt(ux * ux + uy * uy + uz * uz);
    float pw = 1.0f, px = 0.0f, py = 0.0f, pz = 0.0f;
    if (vn > 1e-6f && std::fabs(h.fraction) > 1e-6f) {
        float ang = 2.0f * std::atan2(vn, uw) * h.fraction;
        if (h.max_deg > 0.0f) {
            const float lim = h.max_deg * (3.1415926535f / 180.0f);
            ang = std::clamp(ang, -lim, lim);
        }
        const float ha = 0.5f * ang;
        const float s = std::sin(ha) / vn;
        pw = std::cos(ha);
        px = ux * s; py = uy * s; pz = uz * s;
    }

    // Build row-vector 3x3 rotation R_part_row = transpose(R_part_col(pw,px,py,pz)).
    const float xx = px * px, yy = py * py, zz = pz * pz;
    const float xy = px * py, xz = px * pz, yz = py * pz;
    const float wx = pw * px, wy = pw * py, wz = pw * pz;
    const float rp[9] = {
        1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz),        2.0f * (xz - wy),
        2.0f * (xy - wz),        1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx),
        2.0f * (xz + wy),        2.0f * (yz - wx),        1.0f - 2.0f * (xx + yy)
    };

    // Compose R_helper = R_part_row * M_base_3x3 (preserves base's scale cleanly) and anchor around h.pivot.
    float* mh = mats[h.id];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            mh[r * 4 + c] = rp[r * 3 + 0] * mb[0 * 4 + c] +
                            rp[r * 3 + 1] * mb[1 * 4 + c] +
                            rp[r * 3 + 2] * mb[2 * 4 + c];
        }
        mh[r * 4 + 3] = 0.0f;
    }
    const float pvx = h.pivot[0], pvy = h.pivot[1], pvz = h.pivot[2];
    const float bwx = pvx * mb[0] + pvy * mb[4] + pvz * mb[8]  + mb[12];
    const float bwy = pvx * mb[1] + pvy * mb[5] + pvz * mb[9]  + mb[13];
    const float bwz = pvx * mb[2] + pvy * mb[6] + pvz * mb[10] + mb[14];
    mh[12] = bwx - (pvx * mh[0] + pvy * mh[4] + pvz * mh[8]);
    mh[13] = bwy - (pvx * mh[1] + pvy * mh[5] + pvz * mh[9]);
    mh[14] = bwz - (pvx * mh[2] + pvy * mh[6] + pvz * mh[10]);
    mh[15] = 1.0f;
}

// Re-poses one hand of slot s (side 0 uses bone 9, side 1 bone 17) to the given finger-shape row,
// skipping the work when that shape is already showing.
void update_hand(int s, int side, int shape) {
    if (g_shown[s][side] == shape) return;
    g_shown[s][side] = static_cast<s16>(shape);
    const int k = side ? 17 : 9;
    const HdModel* M = g_slot_model[s];
    const u32 pack_base = arcade_packs_address(lift_rdram, M->pack);
    const u32 e  = pack_base + M->ha_off + (side ? M->hand_r * 20u : 0u);
    const u32 n  = side ? M->hand_l : M->hand_r;
    const u32 vb = g_vtx_at[s] + M->bones[k * 6 + 2];
    const u32 tb = pack_base + M->vtx_off + M->bones[k * 6 + 2];
    arcade_hd_hand_native(lift_rdram, e, n, vb, tb, kHdShape[shape]);
}

// Mod export: returns whether any slot drew a full-detail model this frame.
void exp_hd_zbuf_wanted(uint8_t*, recomp_context* ctx) {
    _return<s32>(ctx, native::hd_zbuf_wanted());
}

// Mod export: maps a stub address back through native::hd_zdl_orig.
void exp_hd_zdl_orig(uint8_t* rdram, recomp_context* ctx) {
    _return<u32>(ctx, native::hd_zdl_orig(_arg<0, u32>(rdram, ctx)));
}

// Mod export: returns the packed hand-pose debug word from native::hd_dbg_pose.
void exp_hd_dbg_pose(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<u32>(ctx, native::hd_dbg_pose());
}

}  // namespace

namespace native {

// Nonzero when at least one slot used the full-detail renderer during the latest hd_frame().
int hd_zbuf_wanted() { return g_hd_any; }

// If dl points inside the stub table, returns the address one stub (72 bytes) further on;
// any other address is returned unchanged.
u32 hd_zdl_orig(u32 dl) {
    if (dl < HD_STUBS || dl >= HD_STUBS + static_cast<u32>(HD_SLOTS) * 28u * 2u * HD_STUB_BYTES) return dl;
    return dl + HD_STUB_BYTES;
}

// Debug word: slot 0's hand-pose byte in bits 0-7 and the currently shown shape index of each
// hand of slot 0 in bits 8-15 and 16-23.
u32 hd_dbg_pose() {
    return static_cast<u32>(static_cast<u8>(static_cast<s8>(nm::model_slot_hand_pose()))) |
           (static_cast<u32>(static_cast<u8>(g_shown[0][0])) << 8) |
           (static_cast<u32>(static_cast<u8>(g_shown[0][1])) << 16);
}

// Per-frame pass over the six model slots. For each slot whose skeleton carries the full-detail
// flag it (re)builds the slot buffers, corrects joint positions, blends shared vertices, updates
// both hands, and patches the bone nodes to draw through the stubs with matrices scaled by 1/16.
// The original matrices are kept in g_saved for hd_frame_done().
void hd_frame(s32) {
    g_hd_any = 0;
    for (int s = 0; s < HD_SLOTS; s++) {
        g_hd_on[s] = 0;
        const u32 desc = desc_of(s);
        // Skip slots whose skeleton lacks the magic tag or the full-detail flag.
        if (static_cast<u32>(nm::ref<u32>(desc + SKEL_MAGIC_AT)) != SKEL_MAGIC_WM ||
            (static_cast<u32>(nm::ref<u32>(desc + SKEL_WM_FLAGS)) & SKEL_WM_HD) == 0u) {
            g_slot_desc[s] = 0u;
            continue;
        }
        const u32 bones = bones_of(s);
        const u32 it1 = P<void>(bone_of(bones, 1).draw_object()).a;
        if (!is_game_ptr(it1)) continue;
        // Pick the model index from the flag word and rebuild the slot if its descriptor or model changed.
        {
            const u32 mi = (static_cast<u32>(nm::ref<u32>(desc + SKEL_WM_FLAGS)) & SKEL_WM_HD_MODEL) >> SKEL_WM_HD_MODEL_AT;
            models_ready();
            if (mi >= static_cast<u32>(g_models_n)) {
                g_slot_desc[s] = 0u;
                continue;
            }
            const HdModel* M_ = &g_models[mi];
            if (g_slot_desc[s] != desc || g_slot_model[s] != M_) {
                build_slot(s, M_);
                g_slot_desc[s] = desc;
                g_slot_model[s] = M_;
                g_shown[s][0] = g_shown[s][1] = -1;
            }
        }
        const HdModel* M = g_slot_model[s];
        g_hd_on[s] = 1;
        g_hd_any = 1;

        // Snapshot the world matrices of bones 1..19.
        for (int k = 1; k < 20; k++) {
            const P<f32> m = nm::ptr<f32>(bone_of(bones, k).addr() + kBoneWorldMtxOff);
            for (int i = 0; i < 16; i++) g_m[k][i] = m[i];
        }

        // For each joint, move the bone so the joint lands where its parent's matrix puts it, and
        // record the shift in the bone's local space (hd_d).
        float hd_d[HD_BONE_N][3]{};
        for (int n = 0; n < HD_JOINTS; n++) {
            const HdJoint& J = M->joints[n];
            float* m = g_m[J.bone];
            const float* p = g_m[J.parent];
            const float wx = J.x * p[0] + J.y * p[4] + J.z * p[8] + p[12];
            const float wy = J.x * p[1] + J.y * p[5] + J.z * p[9] + p[13];
            const float wz = J.x * p[2] + J.y * p[6] + J.z * p[10] + p[14];
            const float tx = wx - (J.x * m[0] + J.y * m[4] + J.z * m[8]);
            const float ty = wy - (J.x * m[1] + J.y * m[5] + J.z * m[9]);
            const float tz = wz - (J.x * m[2] + J.y * m[6] + J.z * m[10]);
            const float dx = tx - m[12], dy = ty - m[13], dz = tz - m[14];
            float in[9];
            inv3(m, in);
            hd_d[J.bone][0] = dx * in[0] + dy * in[3] + dz * in[6];
            hd_d[J.bone][1] = dx * in[1] + dy * in[4] + dz * in[7];
            hd_d[J.bone][2] = dx * in[2] + dy * in[5] + dz * in[8];
            m[12] = tx; m[13] = ty; m[14] = tz;
        }

        // Compute opt-in procedural helper bone matrices (slots 20..27) in array order.
        for (int h = 0; h < M->helper_n; h++) {
            eval_hd_helper(M->helpers[h], g_m);
        }

        // Blend the shared (multi-bone) vertices into the slot's vertex buffer.
        const u32 pack_base = arcade_packs_address(lift_rdram, M->pack);
        arcade_hd_blend_native(lift_rdram, M->bones, pack_base + M->bl_off, g_vtx_at[s], &g_m[0][0], M->valid_bones_mask);

        // Choose the finger shapes for both hands from the slot's hand-pose byte.
        {
            int pose = static_cast<int>(static_cast<s8>(nm::ptr<s8>(nm::addr::model_slot_hand_pose)[s]));
            if (pose < 0 || pose >= 20) pose = 0;
            update_hand(s, 0, kHdPoseR[pose]);
            update_hand(s, 1, kHdPoseL[pose]);
        }

        // Patch each bone node: clear its original draw fields, point it at the stub (or nothing),
        // save both matrices, then write translation-adjusted, 1/16-scaled matrices for bones 1..19.
        for (int k = 1; k < HD_BONE_N; k++) {
            const nm::view::BoneView node = bone_of(bones, k);
            const u32 it_addr = P<void>(node.draw_object()).a;
            if (!is_game_ptr(it_addr)) continue;
            const nm::view::DrawObjectView it(it_addr);
            it.next_u() = 0u;
            it.point_count() = 0;
            it.mesh() = 0;
            it.pool() = static_cast<s32>((k < 20 && M->bones[k * 6 + 1] != 0u) ? hd_stub_addr(s, k, false) : 0u);
            node.display_list() = 0;
            if (k < 20) {
                float* sv = g_saved[s][k];
                const P<f32> mtx_a = nm::ptr<f32>(node.addr() + kBoneWorldMtxOff);
                const P<f32> mtx_b = nm::ptr<f32>(node.addr() + kBonePrevWorldMtxOff);
                for (int r = 0; r < 16; r++) {
                    sv[r] = mtx_a[r];
                    sv[16 + r] = mtx_b[r];
                }
                const float* d = hd_d[k];
                for (int c = 0; c < 4; c++) {
                    mtx_a[12 + c] = c < 3 ? g_m[k][12 + c] : sv[15];
                    mtx_b[12 + c] = sv[16 + 12 + c] + d[0] * sv[16 + c] + d[1] * sv[16 + 4 + c] + d[2] * sv[16 + 8 + c];
                }
                for (int r = 0; r < 12; r++) {
                    mtx_a[r] = sv[r] / HD_SUB;
                    mtx_b[r] = sv[16 + r] / HD_SUB;
                }
            }
        }
    }
}

// Restores the bone matrices saved by hd_frame() for every slot that was drawn in full detail.
void hd_frame_done() {
    for (int s = 0; s < HD_SLOTS; s++) {
        if (g_hd_on[s] == 0u) continue;
        const u32 bones = bones_of(s);
        for (int k = 1; k < 20; k++) {
            const nm::view::BoneView node = bone_of(bones, k);
            const P<f32> mtx_a = nm::ptr<f32>(node.addr() + kBoneWorldMtxOff);
            const P<f32> mtx_b = nm::ptr<f32>(node.addr() + kBonePrevWorldMtxOff);
            const float* sv = g_saved[s][k];
            for (int r = 0; r < 16; r++) {
                mtx_a[r] = sv[r];
                mtx_b[r] = sv[16 + r];
            }
        }
    }
}

}  // namespace native

// Registers the three hd_* helper exports with the overlay export table.
void arcade_hd_native_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_hd_zbuf_wanted", exp_hd_zbuf_wanted);
    recomp::overlays::register_base_export("recomp_arcade_hd_zdl_orig", exp_hd_zdl_orig);
    recomp::overlays::register_base_export("recomp_arcade_hd_dbg_pose", exp_hd_dbg_pose);
}
