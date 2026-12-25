// [xplat 2026-11-12] The picture backend for Windows: Direct3D 12 (HLSL compiled at run time, a DXGI swap chain, HDR10, BMP shots).
// This is the half of arcade_view.cpp that used to follow the display-list reader, MOVED, NOT REWRITTEN: every line between
// "namespace arcade_view {" and "backend_run" below is the file's former lines 745-1449, byte for byte. (tools/split_view.py makes it
// from the base copy and checks that.) It talks to the reader through arcade_view_shared.h. Windows only: CMake builds it there.
// (2026-11-13, privacy: two log lines in it changed since -- "[view] Direct3D 12" without the graphics card's name, and a
// picture file named relative to the game folder -- so the byte-for-byte check now holds apart from those two lines.)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "arcade_host.h"   // (arcade::shown: paths for the log, privacy 2026-11-13)
#include <d3d12.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <dxguids.h> // (MinGW: the D3D12 interfaces' IDs for __uuidof, as main.cpp)
#include <psapi.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "ultramodern/ultramodern.hpp"
#include "arcade_view_shared.h"
#include "arcade_view_gpu.h"
#include "arcade_media.h"
#include "arcade_view_aaa_shaders.h"

#include <filesystem>
std::vector<std::filesystem::path> arcade_wrestlers_hd_pictures();     // (arcade_wrestlers.cpp)
std::atomic<uint64_t> g_qa_audio_record_frames{ 0 };                   // (main.cpp: WCW_AUDIO_RECORD sample counter)

namespace arcade_view {

// The scene shaders, as HLSL source compiled at start-up. (The functions
// inside the string are described here, since a comment can't be added inside
// the string without changing it.) vs: blends each vertex between its
// previous and current positions by the frame's blend factor, applies its
// matrix, pulls see-through draws slightly toward the eye without crossing
// the near plane, and maps the result to the viewport. ps: the N64's colour
// combiner in two cycles, each computing (a - b) * c + d for colour and for
// alpha; ca, cc_, cd, aa and ac pick each input (the running result, the
// texture, the primitive, shade and environment colours, or a constant) by
// its selector number; pixels whose alpha is under the threshold are
// discarded. ps_screen: a plain opaque texture copy. ps_shape: runs ps for
// its discard and writes full alpha, for a sign's shape.
static const char* HLSL = R"(
cbuffer DrawCBuf : register(b1) { float4 uvx; float4 vpx; float4 prim; float4 env; int4 cc[4]; float4 zx; float4 mat; };
cbuffer Blend : register(b0) { float blend; float2 shape_; float unused_; };
struct XfM { row_major float4x4 m; row_major float4x4 w; };
StructuredBuffer<XfM> xfm : register(t1);
Texture2D tex : register(t0); SamplerState smp : register(s0);
struct VI { float3 p : POSITION; float3 pp : TEXCOORD1; float2 st : TEXCOORD0; float4 c : COLOR0; uint xf : BLENDINDICES; float3 n : NORMAL; };
struct VI_INST {
    float3 p : POSITION; float3 pp : TEXCOORD1; float2 st : TEXCOORD0; float4 c : COLOR0; uint xf : BLENDINDICES; float3 n : NORMAL;
    float4 pos_yaw : TEXCOORD3; float4 scale_k : TEXCOORD4;
    float4 i_tint : COLOR1; float4 i_shirt : COLOR2; float4 i_hair : COLOR3; float4 i_pants : COLOR4;
};
struct VO { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR0; };
struct VO_INST { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR0; float4 rec : TEXCOORD1; };
VO vs(VI v) { VO o; float4 q = mul(float4(lerp(v.pp, v.p, blend), 1), xfm[v.xf].m);
    if (zx.y > 0 && q.w > 0) { float s = min(zx.y * zx.w / q.w, 0.5); float n = q.z + q.w; s = n > 0 ? min(s, 0.9 * n / (n - zx.z)) : 0; q = q * (1 - s) + float4(0, 0, zx.z, 0) * s; }     // (a see-through draw pulled zx.y units toward the eye: zx.z, zx.w the projection's z term and w scale. Never past the near plane: n, how far in front of it the point is, keeps a tenth)
    q.x = q.x * vpx.x + q.w * vpx.z; q.y = q.y * vpx.y + q.w * vpx.w; q.z = (q.z + q.w) * 0.5; q.xy *= shape_; o.pos = q; o.uv = v.st * uvx.xy + uvx.zw; o.col = v.c; return o; }
float4 ps_screen(VO i) : SV_Target { return float4(tex.Sample(smp, i.uv).rgb, 1); }
float3 ca(int k, float3 c, float4 t, float4 s) { switch (k) { case 0: return c; case 1: case 2: return t.rgb; case 3: return prim.rgb; case 4: return s.rgb; case 5: return env.rgb; case 6: return float3(1,1,1); default: return float3(0,0,0);} }
float3 cc_(int k, float3 c, float a_, float4 t, float4 s) { switch (k) { case 0: return c; case 1: case 2: return t.rgb; case 3: return prim.rgb; case 4: return s.rgb; case 5: return env.rgb; case 7: return a_.xxx; case 8: case 9: return t.aaa; case 10: return prim.aaa; case 11: return s.aaa; case 12: return env.aaa; default: return float3(0,0,0);} }
float3 cd(int k, float3 c, float4 t, float4 s) { switch (k) { case 0: return c; case 1: case 2: return t.rgb; case 3: return prim.rgb; case 4: return s.rgb; case 5: return env.rgb; case 6: return float3(1,1,1); default: return float3(0,0,0);} }
float aa(int k, float a_, float4 t, float4 s) { switch (k) { case 0: return a_; case 1: case 2: return t.a; case 3: return prim.a; case 4: return s.a; case 5: return env.a; case 6: return 1; default: return 0;} }
float ac(int k, float4 t, float4 s) { switch (k) { case 1: case 2: return t.a; case 3: return prim.a; case 4: return s.a; case 5: return env.a; default: return 0;} }
float4 ps(VO i) : SV_Target {
    float4 t = tex.Sample(smp, i.uv), s = i.col;
    float3 c = float3(0,0,0); float a_ = 0;
    for (int n = 0; n < 2; n++) {
        int4 C = cc[n * 2], A = cc[n * 2 + 1];
        float3 c2 = (ca(C.x, c, t, s) - ca(C.y == 6 ? 8 : C.y, c, t, s)) * cc_(C.z, c, a_, t, s) + cd(C.w, c, t, s);
        float a2 = (aa(A.x, a_, t, s) - aa(A.y, a_, t, s)) * ac(A.z, t, s) + aa(A.w, a_, t, s);
        c = c2; a_ = a2;
    }
    if (a_ < 0.001 || a_ < zx.x) discard;
    return float4(saturate(c), saturate(a_));
}
float4 ps_shape(VO i) : SV_Target { ps(i); return float4(0, 0, 0, 1); }     // (a sign's shape: written, full, where its picture isn't see-through)
float3 inst_local_pos(VI_INST v) {
    float3 p = lerp(v.pp, v.p, blend);
    float px = p.x * v.scale_k.x;
    float py = v.scale_k.z + (p.y - v.scale_k.z) * v.scale_k.y;
    float pz = p.z * v.scale_k.x;
    float c = cos(v.pos_yaw.w), sn = sin(v.pos_yaw.w);
    float X = px * c + pz * sn + v.pos_yaw.x;
    float Y = py + v.pos_yaw.y;
    float Z = -px * sn + pz * c + v.pos_yaw.z;
    return float3(-X, -Y, Z) * v.scale_k.w;
}
float4 inst_region_rec(VI_INST v) {
    if (v.c.a < 0.17) return float4(v.i_pants.rgb, v.i_tint.a);
    if (v.c.a < 0.50) return float4(v.i_hair.rgb,  v.i_tint.a);
    if (v.c.a < 0.83) return float4(v.i_shirt.rgb, v.i_tint.a);
    // Keep hair RGB with alpha=0 on unrecolored vertices so triangles bridging hair and neck/skin
    // fade smoothly to base texture instead of interpolating through bright white (1,1,1)!
    return float4(v.i_hair.rgb, 0);
}
VO_INST vs_inst(VI_INST v) {
    VO_INST o;
    float3 lp = inst_local_pos(v);
    float4 q = mul(float4(lp, 1), xfm[v.xf].m);
    q.x = q.x * vpx.x + q.w * vpx.z; q.y = q.y * vpx.y + q.w * vpx.w; q.z = (q.z + q.w) * 0.5; q.xy *= shape_;
    o.pos = q; o.uv = v.st * uvx.xy + uvx.zw;
    o.col = float4(v.c.rgb * v.i_tint.rgb, 1.0);
    o.rec = inst_region_rec(v);
    return o;
}
float3 inst_recolor(float4 t, float4 rec, float3 shade) {
    float m = saturate((1.0 - t.a) * 2.0) * rec.a;
    float lum = dot(t.rgb, float3(0.299, 0.587, 0.114));
    float sh = lerp(0.22, 1.12, saturate(pow(max(lum, 0.001), 0.58) * 1.12));
    float3 rc = saturate(rec.rgb * sh);
    return saturate(lerp(t.rgb, rc, m) * shade);
}
float4 ps_inst(VO_INST i) : SV_Target {
    float4 t = tex.Sample(smp, i.uv);
    return float4(inst_recolor(t, i.rec, i.col.rgb), 1.0);
}
)";
// The final-pass shaders. vs draws one triangle that covers the screen. ps
// places the game's picture in its region and, by mode, applies the CRT look
// (the tube's curve, the beam's 240 scan lines, the stripe mask and darker
// corners) and, for an HDR10 display, converts Rec. 709 to Rec. 2020 at the
// chosen white level and encodes with the ST 2084 curve (pq); otherwise it
// gamma-encodes for an ordinary display.
// the picture's last step, when it has one: our CRT, and HDR10. (Each its own: either can be on without the other)
static const char* HLSL_POST = R"(
cbuffer Post : register(b1) { float4 region; float4 size; float4 mode; };
Texture2D scene : register(t0); SamplerState smp : register(s0);
struct VO { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VO vs(uint id : SV_VertexID) { VO o; o.uv = float2((id << 1) & 2, id & 2); o.pos = float4(o.uv.x * 2 - 1, 1 - o.uv.y * 2, 0, 1); return o; }
float3 pq(float3 l) {    // SMPTE ST 2084: l in 0..1 of 10,000 nits
    const float m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
    float3 p = pow(max(l, 0), m1);
    return pow((c1 + c2 * p) / (1 + c3 * p), m2);
}
float4 ps(VO i) : SV_Target {
    float2 uv = i.uv;
    const int crt = int(mode.x);
    // where in the game's picture this is (0..1 across it)
    float2 r = (uv - region.xy) / region.zw;
    if (crt >= 2) {                  // the tube's curve
        float2 c = r * 2 - 1; c *= 1 + dot(c, c) * float2(0.018, 0.028); r = c * 0.5 + 0.5;
        if (r.x < 0 || r.x > 1 || r.y < 0 || r.y > 1) return mode.y > 0.5 ? float4(pq(float3(0, 0, 0)), 1) : float4(0, 0, 0, 1);
        uv = r * region.zw + region.xy;
    }
    float3 c = pow(scene.Sample(smp, uv).rgb, 2.2);
    if (crt >= 1) {                  // the beam: the game's 240 lines, a bright line wider than a dark one
        const float f = frac(r.y * 240) - 0.5, l = dot(c, float3(0.2126, 0.7152, 0.0722)), w = lerp(0.22, 0.42, sqrt(l));
        c *= exp(-f * f / (2 * w * w)) * 1.55;
    }
    if (crt >= 2) {                  // the mask (a triad of stripes, about a CRT's width at any size) and the tube's darker corners
        const float t = max(1.0, round(size.y / 720.0));
        const int k = int(fmod(floor(i.pos.x / t), 3.0));
        float3 m = float3(0.82, 0.82, 0.82); if (k == 0) m.r = 1.18; else if (k == 1) m.g = 1.18; else m.b = 1.18;
        c *= m;
        const float2 v = r * 2 - 1; c *= 1 - 0.18 * pow(dot(v, v) * 0.5, 2);
    }
    if (mode.y > 0.5) {              // HDR10: Rec. 709 to Rec. 2020, white at the paper's level, ST 2084
        const float3 b = float3(dot(c, float3(0.6274, 0.3293, 0.0433)), dot(c, float3(0.0691, 0.9195, 0.0114)), dot(c, float3(0.0164, 0.0880, 0.8956)));
        return float4(pq(b * mode.z), 1);
    }
    return float4(pow(saturate(c), 1 / 2.2), 1);
}
)";
// ---- Direct3D 12 -----------------------------------------------------------------------------------------------------
static const UINT FRAMES = 3;
static const UINT64 kMinUploadCap = UINT64(8) << 20;
static const UINT kUploadShrinkFrames = 60;
static ID3D12Device* dev; static ID3D12CommandQueue* queue; static IDXGISwapChain3* sc; static ID3D12GraphicsCommandList* cl; static ID3D12Fence* fence;
static HANDLE fence_ev, latency_ev; static uint64_t fence_val; static bool tearing;
static ID3D12DescriptorHeap* heap_srv, * heap_keep, * heap_smp, * heap_rtv, * heap_dsv; static UINT inc_srv, inc_smp, inc_rtv, inc_dsv, srv_cap = 1u << 16;     // (heap_keep: the pictures' table as the CPU keeps it, heap_srv the copy the shaders see: it can grow)
static ID3D12RootSignature* root; static ID3DBlob* b_vs, * b_ps, * b_screen, * b_shape, * b_post_vs, * b_post_ps;
static ID3DBlob* b_vs_inst, * b_ps_inst;
static std::unordered_map<int, ID3D12PipelineState*> pipes;
struct Tex { ID3D12Resource* res = nullptr; u32 srv = 0; };
struct FrameRes { ID3D12CommandAllocator* alloc = nullptr; ID3D12Resource* up = nullptr; u8* up_p = nullptr; UINT64 up_cap = 0, up_off = 0, up_used = 0; D3D12_GPU_VIRTUAL_ADDRESS up_va = 0; uint64_t done = 0; UINT burst_idle_frames = 0; };
static FrameRes frs[FRAMES]; static FrameRes* fr;
static std::vector<Tex> srvs; static Tex white, video_tex, tron_tex, shape_tex, scene_tex;
static const int AAA_SHADOW_SZ = 4096;
static const int AAA_IBL_W = 256, AAA_IBL_H = 128, AAA_IBL_MIPS = 5;
static const DXGI_FORMAT HDR_FMT = DXGI_FORMAT_R16G16B16A16_FLOAT;
// ---- Enhanced Graphics Mode (pic_graphics == 1, promoted AAA PBR/IBL/SSR/PCSS pipeline) GPU state ----
static ID3D12DescriptorHeap* heap_aaa_rtv = nullptr, * heap_aaa_dsv = nullptr;
static ID3D12RootSignature* rs_aaa_ibl = nullptr, * rs_aaa_scene = nullptr, * rs_aaa_post = nullptr;
static ID3DBlob* b_aaa_ibl_vs = nullptr, * b_aaa_ibl_env = nullptr, * b_aaa_ibl_pref = nullptr;
static ID3DBlob* b_aaa_sh_vs = nullptr, * b_aaa_sh_ps_a = nullptr, * b_aaa_vs = nullptr, * b_aaa_ps = nullptr, * b_aaa_scr_ps = nullptr, * b_aaa_inst_vs = nullptr, * b_aaa_inst_ps = nullptr;
static ID3DBlob* b_aaa_post_vs = nullptr, * b_aaa_gtao_ps = nullptr, * b_aaa_aoblur_ps = nullptr, * b_aaa_ssr_ps = nullptr, * b_aaa_ssrblur_ps = nullptr;
static ID3DBlob* b_aaa_comp_ps = nullptr, * b_aaa_dres_ps = nullptr, * b_aaa_mblur_ps = nullptr, * b_aaa_bdown_ps = nullptr, * b_aaa_bup_ps = nullptr, * b_aaa_tone_ps = nullptr;
static bool aaa_shaders_ok = false;
static std::unordered_map<uint64_t, ID3D12PipelineState*> aaa_pipes;
static ID3D12Resource* aaa_hdr_ms = nullptr, * aaa_gbuf_nrm_ms = nullptr, * aaa_gbuf_mat_ms = nullptr, * aaa_vel_ms = nullptr;
static Tex aaa_ibl, aaa_hdr, aaa_gbuf_nrm, aaa_gbuf_mat, aaa_vel, aaa_ds_ms, aaa_ds_1x, aaa_shadow;
static u32 aaa_ibl_mip_srv[AAA_IBL_MIPS] = {};
static Tex aaa_ao_a, aaa_ao_b, aaa_ssr_a, aaa_ssr_b, aaa_comp, aaa_mblur, aaa_bloom[5];
static int aaa_w_ = 0, aaa_h_ = 0, aaa_hw_ = 0, aaa_hh_ = 0, aaa_bw_[5] = {}, aaa_bh_[5] = {};
static uint32_t aaa_frame_idx = 0;
static bool aaa_ibl_valid = false, aaa_prev_valid = false;
static uint64_t aaa_prev_serial = 0;
static float aaa_prev_k = 1.0f;
static float aaa_prev_vp[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
static std::vector<float> aaa_xm;
static Tex native_tex; static u32 native_w, native_h; static uint64_t native_serial; static bool native_has;     // (2026-11-10: texture -4, a native Titantron video's picture: its size, which picture it holds, and whether it holds this video's at all)
static Tex wall_tex; static u32 wall_w, wall_h; static uint64_t wall_serial; static bool wall_has;             // (texture -6: WWE '13 128x64 header/wall/minitron video)
static Tex banner_tex; static u32 banner_w, banner_h; static uint64_t banner_serial; static bool banner_has;   // (texture -7: WWE '13 512x16 LED ribbon/banner video)
static Tex arena_wall_tex; static u32 arena_wall_w, arena_wall_h; static uint64_t arena_wall_serial; static bool arena_wall_has; // (texture -8: WWE '13 128x64 stock arena MOV video)
static DXGI_FORMAT back_format = DXGI_FORMAT_R8G8B8A8_UNORM; static bool hdr_on;
static float cur_xs_ = 1.0f, cur_ys_ = 1.0f;
static ID3D12Resource* backs[FRAMES], * main_rt, * main_ds, * tron_ds, * vb, * ib, * inst_vb; static UINT64 vb_cap, ib_cap, inst_cap;
static D3D12_RESOURCE_STATES shape_state, tron_state;
// [wwe13crowd] the stands' fallback billboard target (target 3, texture -5): 6 x 8 cells of 128 x 256 (48 AKI bowl cells; top 3 rows for WWE '13 fallback); RTV 3 + FRAMES, DSV 2
static Tex crowd_tex; static ID3D12Resource* crowd_ds; static D3D12_RESOURCE_STATES crowd_state; static const int CW = 6 * 128, CH = 8 * 256;
static int W_ = 1280, H_ = 960; static const int TW = 512, TH = 256; static const DXGI_FORMAT PIC = DXGI_FORMAT_R8G8B8A8_UNORM;
// Adaptive MSAA sample count: 4x up to 1440p; 2x above 1440p (e.g. 4K 3840x2160 = 16.6M samples,
// halving 4K HDR16F + D32F VRAM & fill bandwidth while keeping razor-sharp edges on high-DPI displays).
static int msaa_count() { return (int64_t(W_) * int64_t(H_) > 3686400LL) ? 2 : 4; }
static int main_rt_w_ = 0, main_rt_h_ = 0, scene_tex_w_ = 0, scene_tex_h_ = 0;
static u32 next_srv_ = 8; static std::vector<u32> free_srv_;      // (0..7: not used)
struct Later { uint64_t after; IUnknown* res; int slot; };
static std::vector<Later> later_;

// (this compiler's form of these two calls: the handle's handed back through a pointer)
static D3D12_CPU_DESCRIPTOR_HANDLE cpu_of(ID3D12DescriptorHeap* h, UINT inc, UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE c; h->GetCPUDescriptorHandleForHeapStart(&c); c.ptr += SIZE_T(inc) * i; return c; }
// The GPU handle of entry i in a descriptor heap.
static D3D12_GPU_DESCRIPTOR_HANDLE gpu_of(ID3D12DescriptorHeap* h, UINT inc, UINT i) { D3D12_GPU_DESCRIPTOR_HANDLE c; h->GetGPUDescriptorHandleForHeapStart(&c); c.ptr += UINT64(inc) * i; return c; }
// Records a resource's change of state on the command list; nothing is
// recorded when the state doesn't change.
static void barrier(ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    if (a == b) return;
    D3D12_RESOURCE_BARRIER q{}; q.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; q.Transition.pResource = r; q.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; q.Transition.StateBefore = a; q.Transition.StateAfter = b;
    cl->ResourceBarrier(1, &q);
}
static void barrier_sub(ID3D12Resource* r, UINT sub, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    if (a == b) return;
    D3D12_RESOURCE_BARRIER q{}; q.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; q.Transition.pResource = r; q.Transition.Subresource = sub; q.Transition.StateBefore = a; q.Transition.StateAfter = b;
    cl->ResourceBarrier(1, &q);
}
// Exact 4x4 matrix inverse (row-major) for AAA world-position reconstruction from hardware depth.
static bool inv4(const float m[16], float out[16]) {
    double inv[16];
    inv[0]  =  m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4]  = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8]  =  m[4]*m[9]*m[15]  - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]  + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1]  = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5]  =  m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9]  = -m[0]*m[9]*m[15]  + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] =  m[0]*m[9]*m[14]  - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2]  =  m[1]*m[6]*m[15]  - m[1]*m[7]*m[14]  - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7]  - m[13]*m[3]*m[6];
    inv[6]  = -m[0]*m[6]*m[15]  + m[0]*m[7]*m[14]  + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7]  + m[12]*m[3]*m[6];
    inv[10] =  m[0]*m[5]*m[15]  - m[0]*m[7]*m[13]  - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7]  - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]  + m[0]*m[6]*m[13]  + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6]  + m[12]*m[2]*m[5];
    inv[3]  = -m[1]*m[6]*m[11]  + m[1]*m[7]*m[10]  + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7]   + m[9]*m[3]*m[6];
    inv[7]  =  m[0]*m[6]*m[11]  - m[0]*m[7]*m[10]  - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7]   - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]  + m[0]*m[7]*m[9]   + m[4]*m[1]*m[11] - m[4]*m[3]*m[9]  - m[8]*m[1]*m[7]   + m[8]*m[3]*m[5];
    inv[15] =  m[0]*m[5]*m[10]  - m[0]*m[6]*m[9]   - m[4]*m[1]*m[10] + m[4]*m[2]*m[9]  + m[8]*m[1]*m[6]   - m[8]*m[2]*m[5];
    double det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (std::fabs(det) < 1e-12) {
        std::memset(out, 0, 64); out[0] = out[5] = out[10] = out[15] = 1.0f;
        return false;
    }
    const double idet = 1.0 / det;
    for (int i = 0; i < 16; ++i) out[i] = float(inv[i] * idet);
    return true;
}
// Makes a buffer of the given size on the given kind of heap, in the given
// starting state.
static ID3D12Resource* make_buffer(UINT64 size, D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES st) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = type;
    D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = size; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* r = nullptr; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, IID_PPV_ARGS(&r));
    return r;
}
// what the GPU may still be reading: let go once it's finished with the frame being built
static void release_later(IUnknown* r, int slot = -1) { later_.push_back({ fence_val + 1, r, slot }); }
// Releases the resources (and frees the texture slots) that were set aside
// until the GPU had finished the frames using them.
static void collect_later() {
    const uint64_t done = fence->GetCompletedValue();
    size_t n = 0;
    for (size_t i = 0; i < later_.size(); i++) {
        if (later_[i].after <= done) { if (later_[i].res) later_[i].res->Release(); if (later_[i].slot >= 0) free_srv_.push_back(u32(later_[i].slot)); }
        else later_[n++] = later_[i];
    }
    later_.resize(n);
}
// Waits until the GPU has finished everything up to a fence value.
static void wait_for(uint64_t v) { if (v && fence->GetCompletedValue() < v) { fence->SetEventOnCompletion(v, fence_ev); WaitForSingleObject(fence_ev, INFINITE); } }
// Reserves aligned room in this frame's upload buffer and returns where to
// write. The buffer is replaced by a larger one (at least 8 MB, at least
// doubling) when it runs out; the old one is released once the GPU is done
// with it.
static void* upload(UINT64 n, UINT64 align, D3D12_GPU_VIRTUAL_ADDRESS* va, ID3D12Resource** res = nullptr, UINT64* off = nullptr) {
    UINT64 at = (fr->up_off + align - 1) & ~(align - 1);
    if (!fr->up || at + n > fr->up_cap) {
        if (fr->up) { fr->up->Unmap(0, nullptr); release_later(fr->up); }
        fr->up_cap = std::max<UINT64>(fr->up_cap * 2, std::max<UINT64>(n * 2, kMinUploadCap));
        fr->up = make_buffer(fr->up_cap, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
        D3D12_RANGE none{ 0, 0 }; fr->up->Map(0, &none, reinterpret_cast<void**>(&fr->up_p)); fr->up_va = fr->up->GetGPUVirtualAddress();
        fr->burst_idle_frames = 0;
        at = 0;
        fr->up_used += n;
    } else {
        fr->up_used += (at - fr->up_off) + n;
    }
    fr->up_off = at + n;
    if (va) *va = fr->up_va + at;
    if (res) *res = fr->up;
    if (off) *off = at;
    return fr->up_p + at;
}
// A free slot in the texture descriptor heap: a released one if there is any,
// otherwise the next new one.
static u32 new_srv() { if (!free_srv_.empty()) { const u32 v = free_srv_.back(); free_srv_.pop_back(); return v; } return next_srv_++; }
// Makes the shader's view of a texture, in the kept heap and copied to the
// one the shaders read.
static void view_of(Tex& t, DXGI_FORMAT fmt = PIC) {
    D3D12_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = fmt; v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; v.Texture2D.MipLevels = UINT(-1);
    t.srv = new_srv(); dev->CreateShaderResourceView(t.res, &v, cpu_of(heap_keep, inc_srv, t.srv));
    dev->CopyDescriptorsSimple(1, cpu_of(heap_srv, inc_srv, t.srv), cpu_of(heap_keep, inc_srv, t.srv), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
}
// Makes a descriptor heap of a type and size; "vis" says whether shaders can
// see it.
static ID3D12DescriptorHeap* make_heap(D3D12_DESCRIPTOR_HEAP_TYPE t, UINT n, bool vis) { D3D12_DESCRIPTOR_HEAP_DESC d{}; d.Type = t; d.NumDescriptors = n; d.Flags = vis ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE; ID3D12DescriptorHeap* h = nullptr; dev->CreateDescriptorHeap(&d, IID_PPV_ARGS(&h)); return h; }
// room for this many more pictures: the table made bigger when it has to be. (Between frames: nothing's using it)
static void srv_room(size_t more) {
    if (next_srv_ + more <= srv_cap) return;
    wait_for(fence_val);
    UINT cap = srv_cap; while (next_srv_ + more > cap) cap *= 2;
    auto* keep = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, cap, false), * vis = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, cap, true);
    if (!keep || !vis) { fprintf(stderr, "[view] the pictures' table can't grow to %u\n", cap); fflush(stderr); return; }
    dev->CopyDescriptorsSimple(next_srv_, cpu_of(keep, inc_srv, 0), cpu_of(heap_keep, inc_srv, 0), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    dev->CopyDescriptorsSimple(next_srv_, cpu_of(vis, inc_srv, 0), cpu_of(heap_keep, inc_srv, 0), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    heap_keep->Release(); heap_srv->Release(); heap_keep = keep; heap_srv = vis; srv_cap = cap;
    fprintf(stderr, "[view] the pictures' table grown to %u\n", cap); fflush(stderr);
}
// a picture, with its smaller versions made (Direct3D 12 has no call for that: each the last averaged), copied up in the frame's list
// (mipmapped false: the picture alone -- GX's max LOD 0, a WWE '13 arena's pictures, wwe13crowd 2026-12-01)
static Tex make_tex(u32 w, u32 h, const void* rgba, bool mipmapped = true) {
    Tex t;
    UINT mips = 1; if (mipmapped) for (u32 m = std::max(w, h); m > 1; m >>= 1) mips++;
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = UINT16(mips); d.Format = PIC; d.SampleDesc.Count = 1;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&t.res)))) return Tex{};
    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> fp(mips); UINT64 total = 0;
    dev->GetCopyableFootprints(&d, 0, mips, 0, fp.data(), nullptr, nullptr, &total);
    // Use a sized-to-fit transient upload buffer so burst texture loads never permanently bloat fr->up.
    ID3D12Resource* stg = make_buffer(total, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
    if (!stg) { t.res->Release(); return Tex{}; }
    u8* dst = nullptr;
    D3D12_RANGE none{ 0, 0 };
    if (FAILED(stg->Map(0, &none, reinterpret_cast<void**>(&dst))) || !dst) {
        stg->Release(); t.res->Release(); return Tex{};
    }
    const u8* src_p = static_cast<const u8*>(rgba);
    std::vector<u8> a, b;
    u32 mw = w, mh = h;
    for (UINT m = 0; m < mips; m++) {
        u8* to = dst + fp[m].Offset;
        for (u32 y = 0; y < mh; y++) std::memcpy(to + size_t(y) * fp[m].Footprint.RowPitch, src_p + size_t(y) * mw * 4, size_t(mw) * 4);
        D3D12_TEXTURE_COPY_LOCATION tl{}; tl.pResource = t.res; tl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; tl.SubresourceIndex = m;
        D3D12_TEXTURE_COPY_LOCATION fl{}; fl.pResource = stg; fl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; fl.PlacedFootprint = fp[m];
        cl->CopyTextureRegion(&tl, 0, 0, 0, &fl, nullptr);
        if (m + 1 < mips) {
            const u32 nw = std::max<u32>(mw >> 1, 1), nh = std::max<u32>(mh >> 1, 1);
            b.resize(size_t(nw) * nh * 4);
            const size_t src_stride = size_t(mw) * 4u;
            u8* dst_p = b.data();
            if ((mw & 1u) == 0u && (mh & 1u) == 0u) {
                for (u32 y = 0; y < nh; y++) {
                    const u8* r0 = src_p + size_t(y * 2u) * src_stride;
                    const u8* r1 = r0 + src_stride;
                    u8* out_r = dst_p + size_t(y) * nw * 4u;
                    for (u32 x = 0; x < nw; x++) {
                        const u8* p00 = r0 + size_t(x) * 8u;
                        const u8* p01 = p00 + 4u;
                        const u8* p10 = r1 + size_t(x) * 8u;
                        const u8* p11 = p10 + 4u;
                        out_r[0] = u8((unsigned(p00[0]) + p01[0] + p10[0] + p11[0] + 2u) >> 2);
                        out_r[1] = u8((unsigned(p00[1]) + p01[1] + p10[1] + p11[1] + 2u) >> 2);
                        out_r[2] = u8((unsigned(p00[2]) + p01[2] + p10[2] + p11[2] + 2u) >> 2);
                        out_r[3] = u8((unsigned(p00[3]) + p01[3] + p10[3] + p11[3] + 2u) >> 2);
                        out_r += 4;
                    }
                }
            } else {
                for (u32 y = 0; y < nh; y++) {
                    const u8* r0 = src_p + size_t(std::min(y * 2u, mh - 1u)) * src_stride;
                    const u8* r1 = src_p + size_t(std::min(y * 2u + 1u, mh - 1u)) * src_stride;
                    u8* out_r = dst_p + size_t(y) * nw * 4u;
                    for (u32 x = 0; x < nw; x++) {
                        const u32 x0 = std::min(x * 2u, mw - 1u), x1 = std::min(x * 2u + 1u, mw - 1u);
                        const u8* p00 = r0 + size_t(x0) * 4u, *p01 = r0 + size_t(x1) * 4u;
                        const u8* p10 = r1 + size_t(x0) * 4u, *p11 = r1 + size_t(x1) * 4u;
                        out_r[0] = u8((unsigned(p00[0]) + p01[0] + p10[0] + p11[0] + 2u) >> 2);
                        out_r[1] = u8((unsigned(p00[1]) + p01[1] + p10[1] + p11[1] + 2u) >> 2);
                        out_r[2] = u8((unsigned(p00[2]) + p01[2] + p10[2] + p11[2] + 2u) >> 2);
                        out_r[3] = u8((unsigned(p00[3]) + p01[3] + p10[3] + p11[3] + 2u) >> 2);
                        out_r += 4;
                    }
                }
            }
            a.swap(b); src_p = a.data(); mw = nw; mh = nh;
        }
    }
    stg->Unmap(0, nullptr);
    release_later(stg);
    barrier(t.res, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    view_of(t);
    return t;
}
// (no2k15, 2026-11-23) The two built-in full-detail men -- the WWE 2K15 test slots, whose pictures were native_view.pak
// (WCW_NATIVE_PAK) -- are removed: the full-detail men are the wrestler folders' own now, man 0 the first folder's.
// The full-detail men from wrestler folders: their pictures.pak files (six pictures each), man 0 the first.
static void load_hd_folders() {
    srvs.assign(HD_MEN * 6, Tex{});
    int man = 0;
    for (const auto& path : arcade_wrestlers_hd_pictures()) {
        FILE* f = _wfopen(path.c_str(), L"rb");
        if (f) {
            char m[4]; u32 n = 0; fread(m, 1, 4, f); fread(&n, 4, 1, f);
            std::vector<u8> b;
            for (u32 i = 0; i < n && i < 6; i++) {
                u32 w, h, len; fread(&w, 4, 1, f); fread(&h, 4, 1, f); fread(&len, 4, 1, f);
                b.resize(len); fread(b.data(), 1, len, f);
                srvs[size_t(man) * 6 + i] = make_tex(w, h, b.data());
            }
            fclose(f);
        }
        else fprintf(stderr, "[view] %s can't be read: his pictures are missing\n", arcade::shown(path).c_str());
        man++;
    }
}
// target: 0 the frame, 1 the Titantron, 2 a sign's shape, 3 the stands' pictures. shader: 0 the combiner, 1 the screen's picture, 2 the shape. blend: 0 over, 1 written, 2 colour only, 3 additive.
// pmode: 0 classic, 2 post-tonemap 1x SDR 2D HUD overlay.
static ID3D12PipelineState* pipe(int target, int shader, int zmode, int cull, int blend, int pmode = 0, bool instanced = false) {     // (cull: 0 none, 1 back, 2 front)
    const int msaa = (target == 0 && pmode != 2) ? msaa_count() : 1;
    const int key = target | shader << 2 | zmode << 4 | cull << 8 | blend << 10 | pmode << 12 | (instanced ? (1 << 15) : 0) | ((msaa == 2) ? (1 << 16) : 0);
    auto it = pipes.find(key);
    if (it != pipes.end()) return it->second;
    static const D3D12_INPUT_ELEMENT_DESC ied[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 } };
    static const D3D12_INPUT_ELEMENT_DESC ied_inst[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0,  D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "TEXCOORD", 4, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "COLOR",    1, DXGI_FORMAT_R8G8B8A8_UNORM,     1, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "COLOR",    2, DXGI_FORMAT_R8G8B8A8_UNORM,     1, 36, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "COLOR",    3, DXGI_FORMAT_R8G8B8A8_UNORM,     1, 40, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "COLOR",    4, DXGI_FORMAT_R8G8B8A8_UNORM,     1, 44, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 } };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = root;
    ID3DBlob* vb_blob = instanced ? b_vs_inst : b_vs;
    ID3DBlob* pb = instanced ? b_ps_inst : (shader == 0 ? b_ps : shader == 1 ? b_screen : b_shape);
    if (!vb_blob || !pb) return nullptr;
    d.VS = { vb_blob->GetBufferPointer(), vb_blob->GetBufferSize() };
    d.PS = { pb->GetBufferPointer(), pb->GetBufferSize() };
    d.InputLayout = instanced ? D3D12_INPUT_LAYOUT_DESC{ ied_inst, 12 } : D3D12_INPUT_LAYOUT_DESC{ ied, 6 }; d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.SampleMask = UINT_MAX; d.NumRenderTargets = 1;
    d.RTVFormats[0] = PIC;
    d.SampleDesc.Count = UINT(msaa);
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = cull == 1 ? D3D12_CULL_MODE_BACK : cull == 2 ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE; d.RasterizerState.FrontCounterClockwise = TRUE; d.RasterizerState.DepthClipEnable = TRUE; d.RasterizerState.MultisampleEnable = (msaa > 1);
    auto& t = d.BlendState.RenderTarget[0]; t.RenderTargetWriteMask = blend == 2 ? (D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE) : D3D12_COLOR_WRITE_ENABLE_ALL; t.LogicOp = D3D12_LOGIC_OP_NOOP;
    t.BlendEnable = blend == 0 || blend == 3; t.SrcBlend = D3D12_BLEND_SRC_ALPHA; t.DestBlend = blend == 3 ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA;     // ([wwe13 2026-11-28] blend 3: added, a light's glow)
    t.BlendOp = D3D12_BLEND_OP_ADD; t.SrcBlendAlpha = D3D12_BLEND_ONE; t.DestBlendAlpha = D3D12_BLEND_ZERO; t.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    const bool no_depth = (target == 2 || pmode == 2);
    d.DSVFormat = no_depth ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_D32_FLOAT;
    if (!no_depth && (zmode & 3)) {
        d.DepthStencilState.DepthEnable = TRUE; d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        d.DepthStencilState.DepthWriteMask = (zmode & 3) == 3 ? D3D12_DEPTH_WRITE_MASK_ZERO : D3D12_DEPTH_WRITE_MASK_ALL;
        // (a later layer, toward the camera: 16 of the depth value's least steps at its depth per level -- a float depth's step grows
        //  with the value, so this stays a hair at every distance -- and as much again per unit of slope, for a floor seen flat)
        const int lv = zmode >> 2;
        if (lv) { d.RasterizerState.DepthBias = -16 * lv; d.RasterizerState.SlopeScaledDepthBias = -1.0f * float(lv); }
    }
    ID3D12PipelineState* ps = nullptr;
    const HRESULT hr = dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&ps));
    if (FAILED(hr)) { fprintf(stderr, "[view] a pipeline failed: %08lX (target %d shader %d pmode %d)\n", hr, target, shader, pmode); fflush(stderr); }
    pipes[key] = ps;
    return ps;
}
static bool use_video_;
static uint64_t tron_switches_;
// ---- [visual 2026-11-19] the picture trace (arcade_view_shared.h trace_out): a row a picture, written when the graphics card has
// finished it (the shadows' parts' samples that passed the depth test come back then: an occlusion query around each of their draws)
static const UINT TQ_MAX = 512;
static ID3D12QueryHeap* tq_heap; static ID3D12Resource* tq_read; static bool tq_on_; static UINT tq_base_, tq_n_;
// Optional GPU timestamp profiler (WCW_NATIVE_PROFILE=1): 16 timestamps per frame slot, zero cost when unset.
static const UINT PROF_Q = 16;
static ID3D12QueryHeap* prof_heap = nullptr;
static ID3D12Resource* prof_read = nullptr;
static UINT64 prof_freq = 0;
static bool prof_armed[3] = {};
static double prof_gpu_sum[10] = {};
static double prof_cpu_sum[6] = {};
static int prof_frames = 0;
struct TraceRow { bool on = false; uint64_t pic = 0, serial = 0, vi = 0, vi_prev = 0, vi_hand = 0; double t = 0, t_begin = 0, t_begin_prev = 0, t_hand = 0, t_take = 0, t_present = 0, upd_ms = 0; float k = 0;
                  int got = 0, snap = 0, interp = 0, vsync = 0, moving = 0, tron = 0, swaps = 0; uint64_t fresh_n = 0, fresh_px = 0; double t_up = 0, t_rec = 0; uint32_t ld[5] = {}; uint64_t w_direct = 0, w_blended = 0, scr_tris = 0, cam_tris = 0, sh_tris = 0, sh_k[3] = { 0, 0, 0 }; UINT qbase = 0, qn = 0; double lag = 0, shown = 0; uint32_t scene = 0; };
static TraceRow trace_rows_[3];
// (WCW_VIEW_TRACE_SHADOWSHOTS=n: every picture copied back, and kept as a BMP when its shadows' samples fell under a fifth of the
//  recent pictures' -- n of them -- and the first picture after each that had them back: the dropout and the shadow's return)
static ID3D12Resource* sh_rb_[3]; static D3D12_PLACED_SUBRESOURCE_FOOTPRINT sh_fp_[3]; static bool sh_copied_[3];
// Writes a read-back picture to a 24-bit .bmp file, for traces and tests.
static void write_bmp(const char* pth, const void* mp, const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& rfp) {
    FILE* o = fopen(pth, "wb");
    if (!o) return;
    const int w = int(rfp.Footprint.Width), h = int(rfp.Footprint.Height), sz = 54 + w * h * 3;
    u8 hdr[54] = { 'B', 'M' }; std::memcpy(hdr + 2, &sz, 4); hdr[10] = 54; hdr[14] = 40; std::memcpy(hdr + 18, &w, 4); std::memcpy(hdr + 22, &h, 4); hdr[26] = 1; hdr[28] = 24;
    fwrite(hdr, 1, 54, o);
    std::vector<u8> row((size_t(w) * 3 + 3) & ~size_t(3));
    for (int y = h - 1; y >= 0; y--) { const u8* q = static_cast<const u8*>(mp) + size_t(y) * rfp.Footprint.RowPitch; for (int x = 0; x < w; x++) { row[size_t(x) * 3] = q[x * 4 + 2]; row[size_t(x) * 3 + 1] = q[x * 4 + 1]; row[size_t(x) * 3 + 2] = q[x * 4]; } fwrite(row.data(), 1, row.size(), o); }
    fclose(o);
}
// Trace (WCW_VIEW_TRACE_SHADOWSHOTS): saves a picture of a shadow's draw when
// its sample count is far from the recent median, a limited number of times.
static void shadow_shot(int slot, uint64_t pic, long long samples) {
    static int left = env_int("WCW_VIEW_TRACE_SHADOWSHOTS", 0); static std::vector<long long> recent; static bool after = false;
    if (left <= 0 || samples < 0 || !sh_copied_[slot]) return;
    std::vector<long long> v = recent; std::sort(v.begin(), v.end());
    const long long med = v.size() >= 8 ? v[v.size() / 2] : 0;
    const char* kind = nullptr;
    if (med > 20000 && samples * 5 < med) { kind = "shadow_gone"; after = true; left--; }
    else if (after && med > 20000 && samples * 5 >= med * 4) { kind = "shadow_back"; after = false; }
    if (samples * 5 >= med) { recent.push_back(samples); if (recent.size() > 15) recent.erase(recent.begin()); }
    if (!kind) return;
    char pth[MAX_PATH]; snprintf(pth, MAX_PATH, "%s.%s_%06llu.bmp", getenv("WCW_VIEW_TRACE"), kind, (unsigned long long)pic);
    void* mp = nullptr; if (SUCCEEDED(sh_rb_[slot]->Map(0, nullptr, &mp))) { write_bmp(pth, mp, sh_fp_[slot]); sh_rb_[slot]->Unmap(0, nullptr); }
}
static bool frame_cam_, tron_has_;      // [visual 2026-11-19] (the frame in hand brought the Titantron's camera pass; tron_tex holds a camera picture)
// Finishes a trace row: reads back its occlusion query, if it has one, and
// writes the row out.
static void trace_flush(TraceRow& r) {
    if (!r.on) return;
    r.on = false;
    long long samples = -1;
    if (r.qn && tq_read) {
        void* mp = nullptr; D3D12_RANGE rr{ SIZE_T(r.qbase) * 8u, SIZE_T(r.qbase + r.qn) * 8u };
        if (SUCCEEDED(tq_read->Map(0, &rr, &mp))) { samples = 0; const uint64_t* q = static_cast<const uint64_t*>(mp); for (UINT i = 0; i < r.qn; i++) samples += (long long)q[r.qbase + i]; D3D12_RANGE none{ 0, 0 }; tq_read->Unmap(0, &none); }
    }
    shadow_shot(int(&r - trace_rows_), r.pic, samples);
    {   // (WCW_VIEW_TRACE_WINDOW=<from ms>,<to ms>: every 4th picture between, kept: one moment of two runs compared)
        static double w0 = -1, w1 = -1; static bool read_ = false;
        if (!read_) { read_ = true; if (const char* e = getenv("WCW_VIEW_TRACE_WINDOW")) sscanf(e, "%lf,%lf", &w0, &w1); }
        const int sl = int(&r - trace_rows_);
        if (w0 >= 0 && r.t >= w0 && r.t <= w1 && r.pic % 4u == 0u && sh_copied_[sl]) {
            char pth[MAX_PATH]; snprintf(pth, MAX_PATH, "%s.at_%06llu.bmp", getenv("WCW_VIEW_TRACE"), (unsigned long long)r.pic);
            void* mp = nullptr; if (SUCCEEDED(sh_rb_[sl]->Map(0, nullptr, &mp))) { write_bmp(pth, mp, sh_fp_[sl]); sh_rb_[sl]->Unmap(0, nullptr); }
        }
    }
    fprintf(trace_out(), "P,%llu,%.3f,%d,%llu,%llu,%llu,%llu,%.3f,%.3f,%.3f,%.3f,%.4f,%d,%d,%d,%.3f,%d,%llu,%llu,%d,%llu,%llu,%llu,%llu,%lld,%.3f,%llu,%llu,%d,%llu,%llu,%.3f,%.3f,%u,%u,%u,%u,%u,%.3f,%08X,%.3f\n",
        (unsigned long long)r.pic, r.t, r.got, (unsigned long long)r.serial, (unsigned long long)r.vi, (unsigned long long)r.vi_prev, (unsigned long long)r.vi_hand, r.t_begin, r.t_begin_prev, r.t_hand, r.t_take, r.k,
        r.snap, r.interp, r.vsync, r.upd_ms, r.moving, (unsigned long long)r.scr_tris, (unsigned long long)r.cam_tris, r.tron, (unsigned long long)r.sh_tris, (unsigned long long)r.sh_k[0], (unsigned long long)r.sh_k[1], (unsigned long long)r.sh_k[2], samples, r.t_present, (unsigned long long)r.w_direct, (unsigned long long)r.w_blended, r.swaps, (unsigned long long)r.fresh_n, (unsigned long long)(r.fresh_px / 1000u), r.t_up, r.t_rec, r.ld[0], r.ld[1], r.ld[2], r.ld[3], r.ld[4], r.lag, r.scene, r.shown);
}
static double jitter_sum_; static uint64_t jitter_n_, late_updates_, held_pictures_, pictures_seen_;   // (Smooth Motion's timing: the [view] line)     // (the Titantron between its live picture and the video in memory: how often, the [view] line)
// Issues draws in [start_i, end_i) of a frame that go to one target, changing
// pipeline and texture only when they differ from the last draw's.
static void draw_range(const Frame& f, int target, int start_i, int end_i, float ox, float oy, float tw, float th, int pmode = 0) {
    ID3D12PipelineState* last = nullptr;
    const int n = std::min<int>(end_i, int(f.draws.size()));
    for (int di = std::max(0, start_i); di < n; ++di) {
        const Draw& d = f.draws[size_t(di)];
        if (!d.count || d.target != target) continue;
        u32 sv = white.srv;
        if (d.tex == -1) { if (target == 1) continue; sv = use_video_ ? video_tex.srv : tron_tex.srv; }
        else if (d.tex == -3) { if (target == 1) continue; sv = shape_tex.srv; }
        else if (d.tex == -4) { if (!native_has) continue; sv = native_tex.srv; }      // (a native video; no picture of it decoded yet: the screen's part stays black)
        else if (d.tex == -5) { if (target == 3) continue; sv = crowd_tex.srv; }        // ([wwe13crowd step 4] the stands' pictures)
        else if (d.tex == -6) { if (!wall_has) continue; sv = wall_tex.srv; }          // (WWE '13 wrestler/active walltron video)
        else if (d.tex == -7) { if (!banner_has) continue; sv = banner_tex.srv; }      // (WWE '13 LED ribbon/banner video)
        else if (d.tex == -8) { if (!arena_wall_has) continue; sv = arena_wall_tex.srv; } // (WWE '13 stock arena MOV wall/minitron video)
        else if (d.tex >= 0 && d.tex < int(srvs.size()) && srvs[d.tex].res) sv = srvs[d.tex].srv;
        const bool scr = d.tex == -1;
        const bool inst = d.inst_count > 0 && target != 2 && target != 3;
        if (inst && !inst_vb) continue;
        const int draw_blend = d.add ? 3 : (inst ? 1 : 0);
        ID3D12PipelineState* ps = target == 2 ? pipe(2, scr ? 1 : 2, 0, 0, scr ? 2 : 1, 0) : target == 3 ? pipe(3, 0, d.zmode, d.cull, 1, 0)      // (the stands' pictures: written, their alpha kept)
                                                  : pipe(target, scr ? 1 : 0, d.zmode, d.cull, draw_blend, pmode, inst); depth_draws_[d.zmode & 3]++;
        if (!ps) continue;
        if (ps != last) { cl->SetPipelineState(ps); last = ps; }
        D3D12_GPU_VIRTUAL_ADDRESS va; std::memcpy(upload(sizeof(DrawCB), 256, &va), &d.cb, sizeof d.cb);
        cl->SetGraphicsRootConstantBufferView(1, va);
        cl->SetGraphicsRootDescriptorTable(3, gpu_of(heap_srv, inc_srv, sv));
        cl->SetGraphicsRootDescriptorTable(4, gpu_of(heap_smp, inc_smp, (d.point ? 9u : 0u) + (d.cms == 1 ? 1u : d.cms >= 2 ? 2u : 0u) * 3u + (d.cmt == 1 ? 1u : d.cmt >= 2 ? 2u : 0u)));
        const bool tq = tq_on_ && target == 0 && tq_n_ < TQ_MAX && trace_shadow(d);     // [visual 2026-11-19] (the trace)
        // (all of the game's picture: all of this one's, whatever its shape. Part of it: the same part, in the middle)
        const float xs = target == 0 ? cur_xs_ : 1.0f, ys = target == 0 ? cur_ys_ : 1.0f, cx = ox + tw * 0.5f, cy = oy + th * 0.5f;
        const bool wx = d.sc[0] <= 0.0f && d.sc[2] >= 1.0f, wy = d.sc[1] <= 0.0f && d.sc[3] >= 1.0f;
        D3D12_RECT r{ LONG(wx ? ox : cx + (d.sc[0] * 2 - 1) * tw * 0.5f * xs), LONG(wy ? oy : cy + (d.sc[1] * 2 - 1) * th * 0.5f * ys), LONG((wx ? ox + tw : cx + (d.sc[2] * 2 - 1) * tw * 0.5f * xs) + 0.99f), LONG((wy ? oy + th : cy + (d.sc[3] * 2 - 1) * th * 0.5f * ys) + 0.99f) };
        cl->RSSetScissorRects(1, &r);
        if (tq) cl->BeginQuery(tq_heap, D3D12_QUERY_TYPE_OCCLUSION, tq_base_ + tq_n_);
        cl->DrawIndexedInstanced(d.count, inst ? d.inst_count : 1u, d.start, 0, inst ? d.inst_start : 0u);
        if (tq) cl->EndQuery(tq_heap, D3D12_QUERY_TYPE_OCCLUSION, tq_base_ + tq_n_++);
    }
}
static void draw_all(const Frame& f, int target, float ox, float oy, float tw, float th) {
    draw_range(f, target, 0, int(f.draws.size()), ox, oy, tw, th, 0);
}
// The window procedure of the renderer's own window: closing it only hides
// it.
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_CLOSE) { ShowWindow(h, SW_HIDE); return 0; } return DefWindowProcA(h, m, w, l); }
// (the game's window: this program's SDL window, shown -- or, in a test run whose window is made hidden on purpose,
//  [qaquiet 2026-12-01] arcade::output_hidden, the hidden one: the picture is drawn into it all the same)
static BOOL CALLBACK find_main(HWND h, LPARAM out) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    char cls[64] = {}; GetClassNameA(h, cls, 63);
    if (pid == GetCurrentProcessId() && (IsWindowVisible(h) || arcade::output_hidden()) && std::strcmp(cls, "NoMercyNativeView") && !std::strcmp(cls, "SDL_app")) { *reinterpret_cast<HWND*>(out) = h; return FALSE; }
    return TRUE;
}
// [qaquiet 2026-12-01] A shot the test asks for (WCW_QA_SHOT_ASK=<file>): qa.ps1 writes the shot's path into a file of its own
// name and renames it to <file>; this takes it (read, then deleted) -> the path, or "" when none is asked for.
static std::string take_shot_ask(const char* ask) {
    FILE* f = fopen(ask, "rb");
    if (!f) return {};
    char b[MAX_PATH] = {}; const size_t n = fread(b, 1, MAX_PATH - 1, f); fclose(f);
    if (!DeleteFileA(ask)) return {};
    std::string s(b, n);
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ')) s.pop_back();
    return s;
}
// Makes a render target or depth buffer of a size, sample count and format,
// with its clear value.
static ID3D12Resource* make_target(int w, int h, int samples, DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st, const float* cc) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = UINT64(w); d.Height = UINT(h); d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = fmt; d.SampleDesc.Count = UINT(samples); d.Flags = fl;
    D3D12_CLEAR_VALUE c{}; c.Format = fmt;
    if (fl & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) c.DepthStencil.Depth = 1.0f; else std::memcpy(c.Color, cc, 16);
    ID3D12Resource* r = nullptr; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, &c, IID_PPV_ARGS(&r));
    return r;
}
static const float BLACK[4] = { 0, 0, 0, 1 }, NOTHING[4] = { 0, 0, 0, 0 };
static int dbg_k1_ = 0, dbg_k2_ = 0, dbg_k5_ = 0, dbg_k6_ = 0, dbg_casters_ = 0;
static float dbg_cx_ = 0, dbg_cy_ = 0, dbg_cz_ = 0, dbg_R_ = 0;
// Builds a texel-snapped row-major orthographic light view-projection matrix
// centered around the live wrestlers so soft shadows never shimmer.
static bool build_light_vp(const Frame& f, const std::vector<float>& xm, float out_vp[16]) {
    float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f, min_z = 1e9f, max_z = -1e9f;
    int casters = 0;
    dbg_k1_ = dbg_k2_ = dbg_k5_ = dbg_k6_ = 0;
    const int lim = std::min<int>(f.last_3d_draw + 1, int(f.draws.size()));
    for (int di = 0; di < lim; ++di) {
        const Draw& d = f.draws[size_t(di)];
        if (!d.count || d.target != 0) continue;
        const int kind = int(d.cb.mat[0] + 0.5f);
        if (kind == 1) dbg_k1_++; else if (kind == 2) dbg_k2_++; else if (kind == 5) dbg_k5_++; else if (kind == 6) dbg_k6_++;
        if (kind != 1 && kind != 4 && kind != 6) continue;
        const u32 xf_i = f.v[f.idx[d.start]].xf;
        if (size_t(xf_i) * 32u + 31u >= xm.size() || xm[size_t(xf_i) * 32u + 31u] < 0.5f) continue;
        const float tx = xm[size_t(xf_i) * 32u + 28u];
        const float ty = xm[size_t(xf_i) * 32u + 29u];
        const float tz = xm[size_t(xf_i) * 32u + 30u];
        if (std::fabs(tx) > 4000.0f || std::fabs(ty) > 4000.0f || std::fabs(tz) > 4000.0f) continue;
        if (tx < min_x) min_x = tx; if (tx > max_x) max_x = tx;
        if (ty < min_y) min_y = ty; if (ty > max_y) max_y = ty;
        if (tz < min_z) min_z = tz; if (tz > max_z) max_z = tz;
        casters++;
    }
    dbg_casters_ = casters;
    if (casters == 0) return false;
    float cx = 0.5f * (min_x + max_x);
    float cy = 0.5f * (min_y + max_y);
    float cz = 0.5f * (min_z + max_z);
    const float span = std::max(max_x - min_x, max_z - min_z);
    const float R = std::clamp(span * 0.5f + 220.0f, 340.0f, 640.0f);
    dbg_cx_ = cx; dbg_cy_ = cy; dbg_cz_ = cz; dbg_R_ = R;
    // Overhead stadium key light direction from active arena lighting preset (scene -> light)
    float lx = f.lighting.key_dir[0], ly = std::max(0.35f, f.lighting.key_dir[1]), lz = f.lighting.key_dir[2];
    const float ll = std::sqrt(lx * lx + ly * ly + lz * lz);
    lx /= ll; ly /= ll; lz /= ll;
    const float fx = -lx, fy = -ly, fz = -lz; // light forward
    // right = normalize(cross(up_ref=(0,0,1), fwd))
    float rx = -fy, ry = fx, rz = 0.0f;
    const float rl = std::sqrt(rx * rx + ry * ry + rz * rz);
    rx /= rl; ry /= rl; rz /= rl;
    // up = cross(fwd, right)
    const float ux = fy * rz - fz * ry;
    const float uy = fz * rx - fx * rz;
    const float uz = fx * ry - fy * rx;
    // Snap center in light-space to 4096x4096 shadow-map texel grid to prevent edge crawl
    const float texel = (2.0f * R) / float(AAA_SHADOW_SZ);
    const float c_r = std::floor((cx * rx + cy * ry + cz * rz) / texel) * texel;
    const float c_u = std::floor((cx * ux + cy * uy + cz * uz) / texel) * texel;
    const float c_f = cx * fx + cy * fy + cz * fz;
    cx = rx * c_r + ux * c_u + fx * c_f;
    cy = ry * c_r + uy * c_u + fy * c_f;
    cz = rz * c_r + uz * c_u + fz * c_f;
    const float px = cx + lx * 700.0f, py = cy + ly * 700.0f, pz = cz + lz * 700.0f;
    const float z_near = 40.0f, z_far = 1440.0f;
    const float inv_r = 1.0f / R, inv_dz = 1.0f / (z_far - z_near);
    const float d_r = -(px * rx + py * ry + pz * rz) * inv_r;
    const float d_u = -(px * ux + py * uy + pz * uz) * inv_r;
    const float d_f = -((px * fx + py * fy + pz * fz) + z_near) * inv_dz;
    out_vp[0]  = rx * inv_r;  out_vp[1]  = ux * inv_r;  out_vp[2]  = fx * inv_dz; out_vp[3]  = 0.0f;
    out_vp[4]  = ry * inv_r;  out_vp[5]  = uy * inv_r;  out_vp[6]  = fy * inv_dz; out_vp[7]  = 0.0f;
    out_vp[8]  = rz * inv_r;  out_vp[9]  = uz * inv_r;  out_vp[10] = fz * inv_dz; out_vp[11] = 0.0f;
    out_vp[12] = d_r;         out_vp[13] = d_u;         out_vp[14] = d_f;         out_vp[15] = 1.0f;
    return true;
}
// Lazily allocates Classic-mode MSAA main_rt only when Classic renders (saves 133 MB at 4K in Enhanced mode).
static bool ensure_classic_target() {
    if (main_rt && main_rt_w_ == W_ && main_rt_h_ == H_) return true;
    if (main_rt) { main_rt->Release(); main_rt = nullptr; }
    main_rt = make_target(W_, H_, msaa_count(), PIC, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET, BLACK);
    if (!main_rt) return false;
    dev->CreateRenderTargetView(main_rt, nullptr, cpu_of(heap_rtv, inc_rtv, 0));
    main_rt_w_ = W_; main_rt_h_ = H_;
    return true;
}
// Lazily allocates SDR post-pass intermediate scene_tex only when CRT or HDR10 post is active (saves 33 MB at 4K).
static bool ensure_scene_tex() {
    if (scene_tex.res && scene_tex_w_ == W_ && scene_tex_h_ == H_) return true;
    if (scene_tex.res) { scene_tex.res->Release(); free_srv_.push_back(scene_tex.srv); scene_tex = Tex{}; }
    scene_tex.res = make_target(W_, H_, 1, PIC, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, BLACK);
    if (!scene_tex.res) return false;
    view_of(scene_tex);
    dev->CreateRenderTargetView(scene_tex.res, nullptr, cpu_of(heap_rtv, inc_rtv, 7 + FRAMES));
    scene_tex_w_ = W_; scene_tex_h_ = H_;
    return true;
}
// the things the window's size decides. (RTV: 0 the frame, 1 the Titantron, 2 the shape, 3..3+FRAMES-1 backs, 3+FRAMES crowd, 4+FRAMES hdr_rt, 5+FRAMES bloom_a, 6+FRAMES bloom_b, 7+FRAMES scene_tex. DSV: 0 the frame, 1 the Titantron)
static void make_targets() {
    for (UINT i = 0; i < FRAMES; i++) { sc->GetBuffer(i, IID_PPV_ARGS(&backs[i])); dev->CreateRenderTargetView(backs[i], nullptr, cpu_of(heap_rtv, inc_rtv, 3 + i)); }
    main_ds = make_target(W_, H_, msaa_count(), DXGI_FORMAT_D32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE, nullptr);
    dev->CreateDepthStencilView(main_ds, nullptr, cpu_of(heap_dsv, inc_dsv, 0));
}
// Releases the back buffers and the main targets, before they are made again
// at a new size.
static void drop_aaa_targets() {
    auto drop_t = [](Tex& t) { if (t.res) { t.res->Release(); free_srv_.push_back(t.srv); t = Tex{}; } };
    auto drop_r = [](ID3D12Resource*& r) { if (r) { r->Release(); r = nullptr; } };
    drop_r(aaa_hdr_ms); drop_r(aaa_gbuf_nrm_ms); drop_r(aaa_gbuf_mat_ms); drop_r(aaa_vel_ms);
    drop_t(aaa_ibl);
    for (int m = 0; m < AAA_IBL_MIPS; ++m) { if (aaa_ibl_mip_srv[m]) { free_srv_.push_back(aaa_ibl_mip_srv[m]); aaa_ibl_mip_srv[m] = 0; } }
    drop_t(aaa_hdr); drop_t(aaa_gbuf_nrm); drop_t(aaa_gbuf_mat); drop_t(aaa_vel); drop_t(aaa_ds_ms); drop_t(aaa_ds_1x); drop_t(aaa_shadow);
    drop_t(aaa_ao_a); drop_t(aaa_ao_b); drop_t(aaa_ssr_a); drop_t(aaa_ssr_b); drop_t(aaa_comp); drop_t(aaa_mblur);
    for (int i = 0; i < 5; ++i) drop_t(aaa_bloom[i]);
    aaa_w_ = aaa_h_ = aaa_hw_ = aaa_hh_ = 0;
    aaa_ibl_valid = false; aaa_prev_valid = false;
}
static void drop_targets() {
    drop_aaa_targets();
    for (auto*& b : backs) { if (b) { b->Release(); b = nullptr; } }
    if (main_rt) { main_rt->Release(); main_rt = nullptr; }
    if (main_ds) { main_ds->Release(); main_ds = nullptr; }
    if (scene_tex.res) { scene_tex.res->Release(); free_srv_.push_back(scene_tex.srv); scene_tex = Tex{}; }
    main_rt_w_ = main_rt_h_ = scene_tex_w_ = scene_tex_h_ = 0;
}
// ---- Enhanced Graphics Mode (pic_graphics == 1, promoted AAA PBR/IBL/SSR/PCSS) resource management & PSO builders ----
static bool ensure_aaa_targets() {
    if (aaa_hdr_ms && aaa_hdr.res && aaa_shadow.res && aaa_w_ == W_ && aaa_h_ == H_) return true;
    if (!heap_aaa_rtv || !heap_aaa_dsv) return false;
    drop_aaa_targets();
    srv_room(32);
    const int msaa = msaa_count();
    aaa_hw_ = std::max(1, W_ / 2);
    aaa_hh_ = std::max(1, H_ / 2);
    static const float ZERO4[4] = { 0, 0, 0, 0 };
    static const float ONE4[4]  = { 1, 1, 0, 1 };
    static const float NRM0[4]  = { 0, 1, 0, 0.9f };
    // 1. 256x128 5-mip HDRI IBL texture
    {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = AAA_IBL_W; d.Height = AAA_IBL_H;
        d.DepthOrArraySize = 1; d.MipLevels = AAA_IBL_MIPS; d.Format = HDR_FMT; d.SampleDesc.Count = 1;
        d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_CLEAR_VALUE cv{}; cv.Format = HDR_FMT;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &cv, IID_PPV_ARGS(&aaa_ibl.res)))) {
            drop_aaa_targets(); return false;
        }
        view_of(aaa_ibl, HDR_FMT);
        for (UINT m = 0; m < AAA_IBL_MIPS; ++m) {
            D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = HDR_FMT; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; rv.Texture2D.MipSlice = m;
            dev->CreateRenderTargetView(aaa_ibl.res, &rv, cpu_of(heap_aaa_rtv, inc_rtv, m));
            D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = HDR_FMT; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MostDetailedMip = m; sv.Texture2D.MipLevels = 1;
            aaa_ibl_mip_srv[m] = new_srv();
            dev->CreateShaderResourceView(aaa_ibl.res, &sv, cpu_of(heap_keep, inc_srv, aaa_ibl_mip_srv[m]));
            dev->CopyDescriptorsSimple(1, cpu_of(heap_srv, inc_srv, aaa_ibl_mip_srv[m]), cpu_of(heap_keep, inc_srv, aaa_ibl_mip_srv[m]), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        }
    }
    auto mk_ms_rt = [&](ID3D12Resource*& r, DXGI_FORMAT fmt, UINT rtv_slot, const float* cc) -> bool {
        r = make_target(W_, H_, msaa, fmt, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET, cc);
        if (!r) return false;
        dev->CreateRenderTargetView(r, nullptr, cpu_of(heap_aaa_rtv, inc_rtv, rtv_slot));
        return true;
    };
    auto mk_srv_only = [&](Tex& t, int w, int h, DXGI_FORMAT fmt, const float* cc) -> bool {
        t.res = make_target(w, h, 1, fmt, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, cc);
        if (!t.res) return false;
        view_of(t, fmt);
        return true;
    };
    auto mk_rt = [&](Tex& t, int w, int h, DXGI_FORMAT fmt, UINT rtv_slot, const float* cc) -> bool {
        t.res = make_target(w, h, 1, fmt, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, cc);
        if (!t.res) return false;
        view_of(t, fmt);
        dev->CreateRenderTargetView(t.res, nullptr, cpu_of(heap_aaa_rtv, inc_rtv, rtv_slot));
        return true;
    };
    auto mk_ds = [&](Tex& t, int w, int h, int samples, UINT dsv_slot) -> bool {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = UINT64(w); d.Height = UINT(h);
        d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R32_TYPELESS; d.SampleDesc.Count = UINT(samples);
        d.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE cv{}; cv.Format = DXGI_FORMAT_D32_FLOAT; cv.DepthStencil.Depth = 1.0f;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &cv, IID_PPV_ARGS(&t.res)))) return false;
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = DXGI_FORMAT_R32_FLOAT;
        sv.ViewDimension = (samples > 1) ? D3D12_SRV_DIMENSION_TEXTURE2DMS : D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        if (samples == 1) sv.Texture2D.MipLevels = 1;
        t.srv = new_srv();
        dev->CreateShaderResourceView(t.res, &sv, cpu_of(heap_keep, inc_srv, t.srv));
        dev->CopyDescriptorsSimple(1, cpu_of(heap_srv, inc_srv, t.srv), cpu_of(heap_keep, inc_srv, t.srv), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        D3D12_DEPTH_STENCIL_VIEW_DESC dv{}; dv.Format = DXGI_FORMAT_D32_FLOAT;
        dv.ViewDimension = (samples > 1) ? D3D12_DSV_DIMENSION_TEXTURE2DMS : D3D12_DSV_DIMENSION_TEXTURE2D;
        dev->CreateDepthStencilView(t.res, &dv, cpu_of(heap_aaa_dsv, inc_dsv, dsv_slot));
        return true;
    };
    bool ok = true;
    // 4x MSAA Scene MRT targets (RTVs 5..8) + 1x resolved SRV targets
    ok = ok && mk_ms_rt(aaa_hdr_ms,      HDR_FMT,                    5, BLACK);
    ok = ok && mk_ms_rt(aaa_gbuf_nrm_ms, HDR_FMT,                    6, NRM0);
    ok = ok && mk_ms_rt(aaa_gbuf_mat_ms, DXGI_FORMAT_R8G8B8A8_UNORM, 7, ZERO4);
    ok = ok && mk_ms_rt(aaa_vel_ms,      DXGI_FORMAT_R16G16_FLOAT,   8, ZERO4);
    ok = ok && mk_srv_only(aaa_hdr,      W_, H_, HDR_FMT,                    BLACK);
    ok = ok && mk_srv_only(aaa_gbuf_nrm, W_, H_, HDR_FMT,                    NRM0);
    ok = ok && mk_srv_only(aaa_gbuf_mat, W_, H_, DXGI_FORMAT_R8G8B8A8_UNORM, ZERO4);
    ok = ok && mk_srv_only(aaa_vel,      W_, H_, DXGI_FORMAT_R16G16_FLOAT,   ZERO4);
    // Half-res GTAO, SSR, Full-res Composite, Resolved Depth, Motion Blur, 5-Mip Bloom
    ok = ok && mk_rt(aaa_ao_a,     aaa_hw_, aaa_hh_, DXGI_FORMAT_R8G8_UNORM, 9,  ONE4);
    ok = ok && mk_rt(aaa_ao_b,     aaa_hw_, aaa_hh_, DXGI_FORMAT_R8G8_UNORM, 10, ONE4);
    ok = ok && mk_rt(aaa_ssr_a,    aaa_hw_, aaa_hh_, HDR_FMT,                11, ZERO4);
    ok = ok && mk_rt(aaa_ssr_b,    aaa_hw_, aaa_hh_, HDR_FMT,                12, ZERO4);
    ok = ok && mk_rt(aaa_comp,     W_,      H_,      HDR_FMT,                13, BLACK);
    ok = ok && mk_rt(aaa_ds_1x,    W_,      H_,      DXGI_FORMAT_R32_FLOAT,  14, ONE4);
    ok = ok && mk_rt(aaa_mblur,    W_,      H_,      HDR_FMT,                16, BLACK);
    for (int m = 0; m < 5; ++m) {
        aaa_bw_[m] = std::max(1, W_ >> (m + 1));
        aaa_bh_[m] = std::max(1, H_ >> (m + 1));
        ok = ok && mk_rt(aaa_bloom[m], aaa_bw_[m], aaa_bh_[m], HDR_FMT, UINT(17 + m), ZERO4);
    }
    ok = ok && mk_ds(aaa_ds_ms,  W_,            H_,            msaa, 0);
    ok = ok && mk_ds(aaa_shadow, AAA_SHADOW_SZ, AAA_SHADOW_SZ, 1,    1);
    if (!ok) { drop_aaa_targets(); return false; }
    aaa_w_ = W_; aaa_h_ = H_;
    aaa_ibl_valid = false; aaa_prev_valid = false;
    return true;
}
static ID3D12PipelineState* aaa_ibl_pipe(bool prefilter) {
    const uint64_t key = 0x100000ULL | (prefilter ? 1ULL : 0ULL);
    auto it = aaa_pipes.find(key);
    if (it != aaa_pipes.end()) return it->second;
    ID3DBlob* pb = prefilter ? b_aaa_ibl_pref : b_aaa_ibl_env;
    if (!rs_aaa_ibl || !b_aaa_ibl_vs || !pb) return nullptr;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = rs_aaa_ibl;
    d.VS = { b_aaa_ibl_vs->GetBufferPointer(), b_aaa_ibl_vs->GetBufferSize() };
    d.PS = { pb->GetBufferPointer(), pb->GetBufferSize() };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.SampleMask = UINT_MAX;
    d.NumRenderTargets = 1; d.RTVFormats[0] = HDR_FMT; d.SampleDesc.Count = 1;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; d.BlendState.RenderTarget[0].LogicOp = D3D12_LOGIC_OP_NOOP;
    ID3D12PipelineState* ps = nullptr;
    if (FAILED(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&ps)))) { fprintf(stderr, "[aaa] ibl pipe failed\n"); fflush(stderr); }
    aaa_pipes[key] = ps;
    return ps;
}
static ID3D12PipelineState* aaa_shadow_pipe(int cull, bool alpha_cut) {
    const uint64_t key = 0x200000ULL | uint64_t(cull & 3) | (alpha_cut ? 4ULL : 0ULL);
    auto it = aaa_pipes.find(key);
    if (it != aaa_pipes.end()) return it->second;
    if (!rs_aaa_scene || !b_aaa_sh_vs || (alpha_cut && !b_aaa_sh_ps_a)) return nullptr;
    static const D3D12_INPUT_ELEMENT_DESC ied[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 } };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = rs_aaa_scene;
    d.VS = { b_aaa_sh_vs->GetBufferPointer(), b_aaa_sh_vs->GetBufferSize() };
    if (alpha_cut) d.PS = { b_aaa_sh_ps_a->GetBufferPointer(), b_aaa_sh_ps_a->GetBufferSize() };
    d.InputLayout = { ied, 6 }; d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.SampleMask = UINT_MAX;
    d.NumRenderTargets = 0; d.DSVFormat = DXGI_FORMAT_D32_FLOAT; d.SampleDesc.Count = 1;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = cull == 1 ? D3D12_CULL_MODE_BACK : cull == 2 ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE;
    d.RasterizerState.FrontCounterClockwise = TRUE; d.RasterizerState.DepthClipEnable = FALSE;
    d.DepthStencilState.DepthEnable = TRUE; d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    ID3D12PipelineState* ps = nullptr;
    if (FAILED(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&ps)))) { fprintf(stderr, "[aaa] shadow pipe failed\n"); fflush(stderr); }
    aaa_pipes[key] = ps;
    return ps;
}
static ID3D12PipelineState* aaa_scene_pipe(int shader, int zmode, int cull, int blend, int pm, bool instanced) {
    const int msaa = msaa_count();
    const uint64_t key = 0x300000ULL | uint64_t(shader & 3) | (uint64_t(zmode & 0xF) << 2) | (uint64_t(cull & 3) << 6) | (uint64_t(blend & 3) << 8) | (uint64_t(pm & 3) << 10) | (instanced ? (1ULL << 12) : 0ULL) | ((msaa == 2) ? (1ULL << 13) : 0ULL);
    auto it = aaa_pipes.find(key);
    if (it != aaa_pipes.end()) return it->second;
    ID3DBlob* vb_b = instanced ? b_aaa_inst_vs : b_aaa_vs;
    ID3DBlob* pb_b = instanced ? b_aaa_inst_ps : (shader == 1 ? b_aaa_scr_ps : b_aaa_ps);
    if (!rs_aaa_scene || !vb_b || !pb_b) return nullptr;
    static const D3D12_INPUT_ELEMENT_DESC ied[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 } };
    static const D3D12_INPUT_ELEMENT_DESC ied_inst[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0,  D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "TEXCOORD", 4, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "COLOR",    1, DXGI_FORMAT_R8G8B8A8_UNORM,     1, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "COLOR",    2, DXGI_FORMAT_R8G8B8A8_UNORM,     1, 36, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "COLOR",    3, DXGI_FORMAT_R8G8B8A8_UNORM,     1, 40, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
        { "COLOR",    4, DXGI_FORMAT_R8G8B8A8_UNORM,     1, 44, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 } };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = rs_aaa_scene;
    d.VS = { vb_b->GetBufferPointer(), vb_b->GetBufferSize() };
    d.PS = { pb_b->GetBufferPointer(), pb_b->GetBufferSize() };
    d.InputLayout = instanced ? D3D12_INPUT_LAYOUT_DESC{ ied_inst, 12 } : D3D12_INPUT_LAYOUT_DESC{ ied, 6 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.SampleMask = UINT_MAX;
    d.NumRenderTargets = 4;
    d.RTVFormats[0] = HDR_FMT;
    d.RTVFormats[1] = HDR_FMT;
    d.RTVFormats[2] = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.RTVFormats[3] = DXGI_FORMAT_R16G16_FLOAT;
    d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
    d.SampleDesc.Count = UINT(msaa);
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = cull == 1 ? D3D12_CULL_MODE_BACK : cull == 2 ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE;
    d.RasterizerState.FrontCounterClockwise = TRUE; d.RasterizerState.DepthClipEnable = TRUE;
    d.RasterizerState.MultisampleEnable = (msaa > 1);
    d.BlendState.IndependentBlendEnable = TRUE;
    // RT0: Linear HDR + 2D alpha mask (exact Enhanced alpha mask convention!)
    auto& t0 = d.BlendState.RenderTarget[0];
    t0.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; t0.LogicOp = D3D12_LOGIC_OP_NOOP;
    t0.BlendEnable = (blend == 0 || blend == 3);
    t0.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    t0.DestBlend = blend == 3 ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA;
    t0.BlendOp = D3D12_BLEND_OP_ADD;
    t0.SrcBlendAlpha = (pm == 3 && blend != 3) ? D3D12_BLEND_ONE : D3D12_BLEND_ZERO;
    t0.DestBlendAlpha = blend == 3 ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA;
    t0.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    // RT1..3: GBuffer Normal/Rough, Mat, Velocity (only written by opaque/depth-writing 3D draws!)
    const bool write_gbuf = ((zmode & 3) != 3) && (blend != 3) && (pm != 3);
    for (int r = 1; r < 4; ++r) {
        auto& tr = d.BlendState.RenderTarget[r];
        tr.BlendEnable = FALSE;
        tr.LogicOp = D3D12_LOGIC_OP_NOOP;
        tr.RenderTargetWriteMask = write_gbuf ? D3D12_COLOR_WRITE_ENABLE_ALL : 0;
    }
    if (zmode & 3) {
        d.DepthStencilState.DepthEnable = TRUE;
        d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        d.DepthStencilState.DepthWriteMask = (zmode & 3) == 3 ? D3D12_DEPTH_WRITE_MASK_ZERO : D3D12_DEPTH_WRITE_MASK_ALL;
        const int lv = zmode >> 2;
        if (lv) { d.RasterizerState.DepthBias = -16 * lv; d.RasterizerState.SlopeScaledDepthBias = -1.0f * float(lv); }
    }
    ID3D12PipelineState* ps = nullptr;
    const HRESULT hr = dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&ps));
    if (FAILED(hr)) { fprintf(stderr, "[aaa] scene pipe failed: %08lX\n", hr); fflush(stderr); }
    aaa_pipes[key] = ps;
    return ps;
}
// kind: 0=gtao 1=ao_blur 2=ssr 3=ssr_blur 4=composite 5=depth_resolve 6=mblur 7=bloom_down 8=bloom_up 9=tonemap
static ID3D12PipelineState* aaa_post_pipe(int kind, DXGI_FORMAT fmt, bool additive = false) {
    const uint64_t key = 0x400000ULL | (uint64_t(kind) << 12) | uint64_t(fmt) | (additive ? (1ULL << 20) : 0ULL);
    auto it = aaa_pipes.find(key);
    if (it != aaa_pipes.end()) return it->second;
    ID3DBlob* pbs[10] = { b_aaa_gtao_ps, b_aaa_aoblur_ps, b_aaa_ssr_ps, b_aaa_ssrblur_ps, b_aaa_comp_ps, b_aaa_dres_ps, b_aaa_mblur_ps, b_aaa_bdown_ps, b_aaa_bup_ps, b_aaa_tone_ps };
    if (kind < 0 || kind >= 10 || !rs_aaa_post || !b_aaa_post_vs || !pbs[kind]) return nullptr;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = rs_aaa_post;
    d.VS = { b_aaa_post_vs->GetBufferPointer(), b_aaa_post_vs->GetBufferSize() };
    d.PS = { pbs[kind]->GetBufferPointer(), pbs[kind]->GetBufferSize() };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.SampleMask = UINT_MAX;
    d.NumRenderTargets = 1; d.RTVFormats[0] = fmt; d.SampleDesc.Count = 1;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.RasterizerState.DepthClipEnable = TRUE;
    auto& t0 = d.BlendState.RenderTarget[0];
    t0.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; t0.LogicOp = D3D12_LOGIC_OP_NOOP;
    if (additive) {
        t0.BlendEnable = TRUE; t0.SrcBlend = D3D12_BLEND_ONE; t0.DestBlend = D3D12_BLEND_ONE; t0.BlendOp = D3D12_BLEND_OP_ADD;
        t0.SrcBlendAlpha = D3D12_BLEND_ONE; t0.DestBlendAlpha = D3D12_BLEND_ONE; t0.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    }
    ID3D12PipelineState* ps = nullptr;
    const HRESULT hr = dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&ps));
    if (FAILED(hr)) { fprintf(stderr, "[aaa] post pipe %d failed: %08lX\n", kind, hr); fflush(stderr); }
    aaa_pipes[key] = ps;
    return ps;
}
static void draw_range_aaa(const Frame& f, int start_i, int end_i, float ox, float oy, float tw, float th) {
    ID3D12PipelineState* last = nullptr;
    const int n = std::min<int>(end_i, int(f.draws.size()));
    for (int di = std::max(0, start_i); di < n; ++di) {
        const Draw& d = f.draws[size_t(di)];
        if (!d.count || d.target != 0) continue;
        u32 sv = white.srv;
        if (d.tex == -1) sv = use_video_ ? video_tex.srv : tron_tex.srv;
        else if (d.tex == -3) sv = shape_tex.srv;
        else if (d.tex == -4) { if (!native_has) continue; sv = native_tex.srv; }
        else if (d.tex == -5) sv = crowd_tex.srv;
        else if (d.tex == -6) { if (!wall_has) continue; sv = wall_tex.srv; }
        else if (d.tex == -7) { if (!banner_has) continue; sv = banner_tex.srv; }
        else if (d.tex == -8) { if (!arena_wall_has) continue; sv = arena_wall_tex.srv; }
        else if (d.tex >= 0 && d.tex < int(srvs.size()) && srvs[d.tex].res) sv = srvs[d.tex].srv;
        const bool scr = d.tex == -1;
        const bool inst = d.inst_count > 0;
        if (inst && !inst_vb) continue;
        const int pm = (!scr && d.cb.mat[0] < 0.5f) ? 3 : 1;
        const int draw_blend = d.add ? 3 : (inst ? 1 : 0);
        ID3D12PipelineState* ps = aaa_scene_pipe(scr ? 1 : 0, d.zmode, d.cull, draw_blend, pm, inst);
        depth_draws_[d.zmode & 3]++;
        if (!ps) continue;
        if (ps != last) { cl->SetPipelineState(ps); last = ps; }
        D3D12_GPU_VIRTUAL_ADDRESS va; std::memcpy(upload(sizeof(DrawCB), 256, &va), &d.cb, sizeof d.cb);
        cl->SetGraphicsRootConstantBufferView(1, va);
        cl->SetGraphicsRootDescriptorTable(3, gpu_of(heap_srv, inc_srv, sv));
        cl->SetGraphicsRootDescriptorTable(4, gpu_of(heap_smp, inc_smp, (d.point ? 9u : 0u) + (d.cms == 1 ? 1u : d.cms >= 2 ? 2u : 0u) * 3u + (d.cmt == 1 ? 1u : d.cmt >= 2 ? 2u : 0u)));
        const bool tq = tq_on_ && tq_n_ < TQ_MAX && trace_shadow(d);
        const float xs = cur_xs_, ys = cur_ys_, cx = ox + tw * 0.5f, cy = oy + th * 0.5f;
        const bool wx = d.sc[0] <= 0.0f && d.sc[2] >= 1.0f, wy = d.sc[1] <= 0.0f && d.sc[3] >= 1.0f;
        D3D12_RECT r{ LONG(wx ? ox : cx + (d.sc[0] * 2 - 1) * tw * 0.5f * xs), LONG(wy ? oy : cy + (d.sc[1] * 2 - 1) * th * 0.5f * ys), LONG((wx ? ox + tw : cx + (d.sc[2] * 2 - 1) * tw * 0.5f * xs) + 0.99f), LONG((wy ? oy + th : cy + (d.sc[3] * 2 - 1) * th * 0.5f * ys) + 0.99f) };
        cl->RSSetScissorRects(1, &r);
        if (tq) cl->BeginQuery(tq_heap, D3D12_QUERY_TYPE_OCCLUSION, tq_base_ + tq_n_);
        cl->DrawIndexedInstanced(d.count, inst ? d.inst_count : 1u, d.start, 0, inst ? d.inst_start : 0u);
        if (tq) cl->EndQuery(tq_heap, D3D12_QUERY_TYPE_OCCLUSION, tq_base_ + tq_n_++);
    }
}
// The pipeline for the final pass to the screen in the back buffer's current
// format, made on first use and kept.
static ID3D12PipelineState* post_pipe() {
    const int key = 0x10000 | int(back_format);
    auto it = pipes.find(key);
    if (it != pipes.end()) return it->second;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = root; d.VS = { b_post_vs->GetBufferPointer(), b_post_vs->GetBufferSize() }; d.PS = { b_post_ps->GetBufferPointer(), b_post_ps->GetBufferSize() };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.SampleMask = UINT_MAX; d.NumRenderTargets = 1; d.RTVFormats[0] = back_format; d.SampleDesc.Count = 1;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; d.BlendState.RenderTarget[0].LogicOp = D3D12_LOGIC_OP_NOOP;
    ID3D12PipelineState* ps = nullptr; const HRESULT hr = dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&ps));
    if (FAILED(hr)) { fprintf(stderr, "[view] the last step's pipeline failed: %08lX\n", hr); fflush(stderr); }
    pipes[key] = ps;
    return ps;
}
// the graphics card's gone (a driver reset, a hang): say so and quit properly, so the saves flush; nobody may be there to close the message
[[noreturn]] static void device_lost(HRESULT why) {
    fprintf(stderr, "[view] the graphics card was lost: %08lX, %08lX\n", why, dev ? dev->GetDeviceRemovedReason() : 0); fflush(stderr);
    std::thread([] { MessageBoxA(nullptr, "The graphics card stopped responding (a driver reset or crash).\n\nThe game will now close. Your saves are kept.", "No Mercy", MB_OK | MB_ICONERROR); }).detach();
    Sleep(15000);
    ultramodern::quit();
    for (;;) Sleep(1000);
}
// With WCW_NATIVE_D3DDEBUG set, prints up to 16 of the Direct3D debug layer's
// stored messages and clears them.
static void log_debug() {
    static ID3D12InfoQueue* iq; static bool tried;
    if (!tried) { tried = true; if (getenv("WCW_NATIVE_D3DDEBUG")) { dev->QueryInterface(IID_PPV_ARGS(&iq)); fprintf(stderr, "[d3d12] the debug layer is %s\n", iq ? "on" : "NOT on: nothing's being checked"); fflush(stderr); } }
    if (!iq) return;
    const UINT64 n = iq->GetNumStoredMessages();
    for (UINT64 i = 0; i < n && i < 16; i++) { SIZE_T len = 0; iq->GetMessage(i, nullptr, &len); std::vector<char> b(len); auto* m = reinterpret_cast<D3D12_MESSAGE*>(b.data()); iq->GetMessage(i, m, &len); static std::unordered_map<int, int> seen; if (m->Severity <= D3D12_MESSAGE_SEVERITY_WARNING && seen[int(m->ID)]++ == 0) { fprintf(stderr, "[d3d12] %s\n", m->pDescription); fflush(stderr); } }
    iq->ClearStoredMessages();
}
// The Direct3D 12 renderer thread: makes the window (or takes the game's),
// the device, swap chain, shaders and pipelines, then loops for the life of
// the game: takes the newest frame the game finished, uploads its textures
// and vertices, draws its targets and the final pass, and presents. Each
// failure to set something up is logged and ends the thread.
static void run() {
    WNDCLASSA wc{}; wc.lpfnWndProc = wp; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "NoMercyNativeView"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassA(&wc);
    RECT rc{ 0, 0, W_, H_ }; AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = nullptr, parent = nullptr;
    if (mode_ >= 2) {
        parent = static_cast<HWND>(target_hwnd.load(std::memory_order_acquire));
        for (int i = 0; i < 200 && !parent; i++) {
            parent = static_cast<HWND>(target_hwnd.load(std::memory_order_acquire));
            if (!parent) EnumWindows(find_main, reinterpret_cast<LPARAM>(&parent));
            if (!parent) Sleep(50);
        }
        if (parent) { RECT c; GetClientRect(parent, &c); W_ = std::max<int>(c.right, 64); H_ = std::max<int>(c.bottom, 64); }
        if (const char* sz = getenv("WCW_NATIVE_SIZE")) { int sw = 0, sh = 0; if (sscanf(sz, "%dx%d", &sw, &sh) == 2 && sw >= 64 && sh >= 64) { W_ = sw; H_ = sh; } }
        if (parent && mode_ == 3) { hwnd = parent; fprintf(stderr, "[view] the game's renderer: in its window, %d x %d; the N64 renderer not started\n", W_, H_); fflush(stderr); }
        else if (parent) {
            hwnd = CreateWindowExA(WS_EX_NOACTIVATE, "NoMercyNativeView", "", WS_CHILD | WS_DISABLED, 0, 0, W_, H_, parent, nullptr, wc.hInstance, nullptr);    // (no input of its own: the game's window keeps the pads and keys)
            fprintf(stderr, "[view] native only: inside the game's window, %d x %d\n", W_, H_); fflush(stderr);
        }
    }
    // (a window of its own: shown, except in a test run -- [qaquiet 2026-12-01] arcade::output_hidden -- where it is drawn hidden too)
    if (!hwnd) hwnd = CreateWindowA("NoMercyNativeView", "No Mercy: the real game, drawn natively", WS_OVERLAPPEDWINDOW | (arcade::output_hidden() ? 0u : WS_VISIBLE), 40, 40, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, wc.hInstance, nullptr);

    IDXGIFactory6* fac = nullptr;
    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&fac)))) { fprintf(stderr, "[view] no DXGI factory\n"); return; }
    { IDXGIAdapter1* ad = nullptr;      // (the strongest graphics card there is)
      if (SUCCEEDED(fac->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&ad)))) { fprintf(stderr, "[view] Direct3D 12\n"); fflush(stderr); }   // (privacy 2026-11-13: not the graphics card's name)
      if (FAILED(D3D12CreateDevice(ad, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)))) { fprintf(stderr, "[view] no Direct3D 12 device\n"); fflush(stderr); return; }
      if (ad) ad->Release(); }
    D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT; dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue));
    dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)); fence_ev = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    BOOL allow = FALSE; fac->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof allow); tearing = allow != FALSE;
    DXGI_SWAP_CHAIN_DESC1 scd{}; scd.Width = W_; scd.Height = H_; scd.Format = PIC; scd.SampleDesc.Count = 1; scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; scd.BufferCount = FRAMES; scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    const UINT sc_flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u); scd.Flags = sc_flags;
    IDXGISwapChain1* sc1 = nullptr;
    const HRESULT shr = fac->CreateSwapChainForHwnd(queue, hwnd, &scd, nullptr, nullptr, &sc1);
    if (FAILED(shr)) { fprintf(stderr, "[view] no swap chain: %08lX\n", shr); fflush(stderr); return; }
    sc1->QueryInterface(IID_PPV_ARGS(&sc)); sc1->Release();
    fac->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    sc->SetMaximumFrameLatency(2); latency_ev = sc->GetFrameLatencyWaitableObject();     // (triple-buffered pipelining: allows CPU recording of frame N+1 to overlap GPU completion of frame N at 4K 60 Hz)
    heap_srv = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, srv_cap, true); heap_keep = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, srv_cap, false); heap_smp = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, 19, true); heap_rtv = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 8 + FRAMES, false); heap_dsv = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 4, false);
    heap_aaa_rtv = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 24, false); heap_aaa_dsv = make_heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 2, false);
    inc_srv = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); inc_smp = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER); inc_rtv = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); inc_dsv = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    for (auto& r : frs) dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&r.alloc));
    dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frs[0].alloc, nullptr, IID_PPV_ARGS(&cl));
    fr = &frs[0];
    // what the shaders are given: blend, draw CB, matrices SRV, tex0 SRV, sampler, scene-light CB (b2), bloom/shadow SRV (t2), shadow cmp sampler (s1)
    { D3D12_DESCRIPTOR_RANGE rs{ D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0 }, rm{ D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 1, 0, 0, 0 }, rb2{ D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 2, 0, 0 }, rsc{ D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 1, 1, 0, 0 };
      D3D12_ROOT_PARAMETER p[8] = {};
      p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[0].Constants.ShaderRegister = 0; p[0].Constants.Num32BitValues = 4; p[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
      p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[1].Descriptor.ShaderRegister = 1; p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
      p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; p[2].Descriptor.ShaderRegister = 1; p[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
      p[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[3].DescriptorTable = { 1, &rs }; p[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
      p[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[4].DescriptorTable = { 1, &rm }; p[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
      p[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[5].Descriptor.ShaderRegister = 2; p[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
      p[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[6].DescriptorTable = { 1, &rb2 }; p[6].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
      p[7].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[7].DescriptorTable = { 1, &rsc }; p[7].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
      D3D12_ROOT_SIGNATURE_DESC rd{}; rd.NumParameters = 8; rd.pParameters = p; rd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
      ID3DBlob* sb = nullptr, * se = nullptr;
      if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sb, &se))) { fprintf(stderr, "[view] root signature: %s\n", se ? (const char*)se->GetBufferPointer() : "?"); fflush(stderr); return; }
      dev->CreateRootSignature(0, sb->GetBufferPointer(), sb->GetBufferSize(), IID_PPV_ARGS(&root)); }
    auto comp = [&](const char* en, const char* tg, ID3DBlob** out) { ID3DBlob* e = nullptr; if (FAILED(D3DCompile(HLSL, strlen(HLSL), "view", nullptr, nullptr, en, tg, 0, 0, out, &e))) { fprintf(stderr, "[view] shader %s: %s\n", en, e ? (const char*)e->GetBufferPointer() : "?"); fflush(stderr); return false; } return true; };
    { ID3DBlob* e = nullptr; if (FAILED(D3DCompile(HLSL_POST, strlen(HLSL_POST), "post", nullptr, nullptr, "vs", "vs_5_1", 0, 0, &b_post_vs, &e)) || FAILED(D3DCompile(HLSL_POST, strlen(HLSL_POST), "post", nullptr, nullptr, "ps", "ps_5_1", 0, 0, &b_post_ps, &e))) { fprintf(stderr, "[view] shader: %s\n", e ? (const char*)e->GetBufferPointer() : "?"); fflush(stderr); return; } }
    if (!comp("vs", "vs_5_1", &b_vs) || !comp("ps", "ps_5_1", &b_ps) || !comp("ps_screen", "ps_5_1", &b_screen) || !comp("ps_shape", "ps_5_1", &b_shape) ||
        !comp("vs_inst", "vs_5_1", &b_vs_inst) || !comp("ps_inst", "ps_5_1", &b_ps_inst)) return;
    // ---- Enhanced Graphics Mode (PBR/IBL/SSR/PCSS) Root Signatures & HLSL 5.1 Compilation ----
    {
        auto make_rs = [&](const D3D12_ROOT_SIGNATURE_DESC& rd, ID3D12RootSignature** out, const char* tag) -> bool {
            ID3DBlob* sb = nullptr, * se = nullptr;
            if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sb, &se))) {
                fprintf(stderr, "[aaa] root sig %s: %s\n", tag, se ? (const char*)se->GetBufferPointer() : "?"); fflush(stderr);
                if (se) se->Release();
                return false;
            }
            const HRESULT hr = dev->CreateRootSignature(0, sb->GetBufferPointer(), sb->GetBufferSize(), IID_PPV_ARGS(out));
            sb->Release();
            return SUCCEEDED(hr);
        };
        auto mk_ss = [](UINT reg, D3D12_FILTER flt, D3D12_TEXTURE_ADDRESS_MODE au, D3D12_TEXTURE_ADDRESS_MODE av, D3D12_COMPARISON_FUNC cmp = D3D12_COMPARISON_FUNC_NEVER) {
            D3D12_STATIC_SAMPLER_DESC s{};
            s.Filter = flt; s.AddressU = au; s.AddressV = av; s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            s.ComparisonFunc = cmp; s.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;
            s.MaxLOD = D3D12_FLOAT32_MAX; s.ShaderRegister = reg; s.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            return s;
        };
        // 1. rs_aaa_ibl: b0 CBV, t0 SRV table, s0 static linear wrap-U clamp-V
        {
            D3D12_DESCRIPTOR_RANGE r0{ D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0 };
            D3D12_ROOT_PARAMETER p[2] = {};
            p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[0].Descriptor.ShaderRegister = 0; p[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable = { 1, &r0 }; p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            D3D12_STATIC_SAMPLER_DESC ss = mk_ss(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
            D3D12_ROOT_SIGNATURE_DESC rd{ 2, p, 1, &ss, D3D12_ROOT_SIGNATURE_FLAG_NONE };
            make_rs(rd, &rs_aaa_ibl, "ibl");
        }
        // 2. rs_aaa_scene: b0(8 consts), b1(CBV), t1(SRV), t0(table), s0(table), b2(CBV), t2(table), t3(table) + s1(cmp), s2(lin wrap-U clamp-V)
        {
            D3D12_DESCRIPTOR_RANGE rt0{ D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0 };
            D3D12_DESCRIPTOR_RANGE rs0{ D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 1, 0, 0, 0 };
            D3D12_DESCRIPTOR_RANGE rt2{ D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 2, 0, 0 };
            D3D12_DESCRIPTOR_RANGE rt3{ D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 3, 0, 0 };
            D3D12_ROOT_PARAMETER p[8] = {};
            p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[0].Constants = { 0, 0, 8 }; p[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
            p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[1].Descriptor.ShaderRegister = 1; p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; p[2].Descriptor.ShaderRegister = 1; p[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
            p[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[3].DescriptorTable = { 1, &rt0 }; p[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            p[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[4].DescriptorTable = { 1, &rs0 }; p[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            p[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[5].Descriptor.ShaderRegister = 2; p[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
            p[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[6].DescriptorTable = { 1, &rt2 }; p[6].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            p[7].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[7].DescriptorTable = { 1, &rt3 }; p[7].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            D3D12_STATIC_SAMPLER_DESC ss[2] = {
                mk_ss(1, D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_BORDER, D3D12_TEXTURE_ADDRESS_MODE_BORDER, D3D12_COMPARISON_FUNC_LESS_EQUAL),
                mk_ss(2, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP)
            };
            D3D12_ROOT_SIGNATURE_DESC rd{ 8, p, 2, ss, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT };
            make_rs(rd, &rs_aaa_scene, "scene");
        }
        // 3. rs_aaa_post: b0(CBV), b1(CBV), t0..t7(8 SRV tables; t7=Texture2DMS depth) + s0(lin clamp), s1(pt clamp), s2(lin wrap-U clamp-V)
        {
            D3D12_DESCRIPTOR_RANGE r[8] = {};
            D3D12_ROOT_PARAMETER p[10] = {};
            p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[0].Descriptor.ShaderRegister = 0; p[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[1].Descriptor.ShaderRegister = 1; p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            for (UINT i = 0; i < 8; ++i) {
                r[i] = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, i, 0, 0 };
                p[2 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
                p[2 + i].DescriptorTable = { 1, &r[i] };
                p[2 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            }
            D3D12_STATIC_SAMPLER_DESC ss[3] = {
                mk_ss(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP),
                mk_ss(1, D3D12_FILTER_MIN_MAG_MIP_POINT,  D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP),
                mk_ss(2, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP,  D3D12_TEXTURE_ADDRESS_MODE_CLAMP)
            };
            D3D12_ROOT_SIGNATURE_DESC rd{ 10, p, 3, ss, D3D12_ROOT_SIGNATURE_FLAG_NONE };
            make_rs(rd, &rs_aaa_post, "post");
        }
        auto comp_src = [&](const char* src, const char* name, const char* en, const char* tg, ID3DBlob** out) -> bool {
            ID3DBlob* e = nullptr;
            if (FAILED(D3DCompile(src, strlen(src), name, nullptr, nullptr, en, tg, 0, 0, out, &e))) {
                fprintf(stderr, "[aaa] shader %s/%s failed: %s\n", name, en, e ? (const char*)e->GetBufferPointer() : "?"); fflush(stderr);
                if (e) e->Release();
                return false;
            }
            return true;
        };
        aaa_shaders_ok = rs_aaa_ibl && rs_aaa_scene && rs_aaa_post
            && comp_src(HLSL_AAA_IBL,   "aaa_ibl",   "vs_full",              "vs_5_1", &b_aaa_ibl_vs)
            && comp_src(HLSL_AAA_IBL,   "aaa_ibl",   "ps_ibl_env",           "ps_5_1", &b_aaa_ibl_env)
            && comp_src(HLSL_AAA_IBL,   "aaa_ibl",   "ps_ibl_prefilter",     "ps_5_1", &b_aaa_ibl_pref)
            && comp_src(HLSL_AAA_SCENE, "aaa_scene", "vs_aaa_shadow",        "vs_5_1", &b_aaa_sh_vs)
            && comp_src(HLSL_AAA_SCENE, "aaa_scene", "ps_aaa_shadow_alpha",  "ps_5_1", &b_aaa_sh_ps_a)
            && comp_src(HLSL_AAA_SCENE, "aaa_scene", "vs_aaa",               "vs_5_1", &b_aaa_vs)
            && comp_src(HLSL_AAA_SCENE, "aaa_scene", "ps_aaa",               "ps_5_1", &b_aaa_ps)
            && comp_src(HLSL_AAA_SCENE, "aaa_scene", "ps_screen_aaa",        "ps_5_1", &b_aaa_scr_ps)
            && comp_src(HLSL_AAA_SCENE, "aaa_scene", "vs_inst_aaa",          "vs_5_1", &b_aaa_inst_vs)
            && comp_src(HLSL_AAA_SCENE, "aaa_scene", "ps_inst_aaa",          "ps_5_1", &b_aaa_inst_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "vs_full",              "vs_5_1", &b_aaa_post_vs)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_depth_resolve", "ps_5_1", &b_aaa_dres_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_gtao_contact",  "ps_5_1", &b_aaa_gtao_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_ao_blur",       "ps_5_1", &b_aaa_aoblur_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_ssr",           "ps_5_1", &b_aaa_ssr_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_ssr_blur",      "ps_5_1", &b_aaa_ssrblur_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_composite",     "ps_5_1", &b_aaa_comp_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_mblur",         "ps_5_1", &b_aaa_mblur_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_bloom_down",    "ps_5_1", &b_aaa_bdown_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_bloom_up",      "ps_5_1", &b_aaa_bup_ps)
            && comp_src(HLSL_AAA_POST,  "aaa_post",  "ps_aaa_tonemap",       "ps_5_1", &b_aaa_tone_ps);
        fprintf(stderr, "[view] Enhanced rendering pipeline shaders: %s\n", aaa_shaders_ok ? "READY" : "UNAVAILABLE (fallback to Classic)"); fflush(stderr);
    }
    static const D3D12_TEXTURE_ADDRESS_MODE AM[3] = { D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_MIRROR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP };
    for (int pt = 0; pt < 2; pt++) for (int a = 0; a < 3; a++) for (int c = 0; c < 3; c++) {
        D3D12_SAMPLER_DESC d{};
        d.Filter = pt ? D3D12_FILTER_MIN_MAG_MIP_POINT : D3D12_FILTER_ANISOTROPIC;
        d.MaxAnisotropy = pt ? 1u : 8u;
        d.AddressU = AM[a]; d.AddressV = AM[c]; d.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP; d.MaxLOD = D3D12_FLOAT32_MAX;
        dev->CreateSampler(&d, cpu_of(heap_smp, inc_smp, UINT(pt * 9 + a * 3 + c)));
    }
    {
        D3D12_SAMPLER_DESC sd{};
        sd.Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
        sd.BorderColor[0] = sd.BorderColor[1] = sd.BorderColor[2] = sd.BorderColor[3] = 1.0f;
        sd.ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        sd.MaxLOD = D3D12_FLOAT32_MAX;
        dev->CreateSampler(&sd, cpu_of(heap_smp, inc_smp, 18u));
    }
    make_targets();
    tron_tex.res = make_target(TW, TH, 1, PIC, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET, BLACK); view_of(tron_tex); tron_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
    shape_tex.res = make_target(TW, TH, 1, PIC, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET, NOTHING); view_of(shape_tex); shape_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
    tron_ds = make_target(TW, TH, 1, DXGI_FORMAT_D32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE, nullptr);
    dev->CreateRenderTargetView(tron_tex.res, nullptr, cpu_of(heap_rtv, inc_rtv, 1)); dev->CreateRenderTargetView(shape_tex.res, nullptr, cpu_of(heap_rtv, inc_rtv, 2));
    dev->CreateDepthStencilView(tron_ds, nullptr, cpu_of(heap_dsv, inc_dsv, 1));
    crowd_tex.res = make_target(CW, CH, 1, PIC, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NOTHING); view_of(crowd_tex); crowd_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    crowd_ds = make_target(CW, CH, 1, DXGI_FORMAT_D32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE, nullptr);
    dev->CreateRenderTargetView(crowd_tex.res, nullptr, cpu_of(heap_rtv, inc_rtv, 3 + FRAMES)); dev->CreateDepthStencilView(crowd_ds, nullptr, cpu_of(heap_dsv, inc_dsv, 2));
    if (trace_out()) {     // [visual 2026-11-19] (the trace's occlusion queries: TQ_MAX a frame in flight)
        D3D12_QUERY_HEAP_DESC qh{}; qh.Type = D3D12_QUERY_HEAP_TYPE_OCCLUSION; qh.Count = TQ_MAX * FRAMES; dev->CreateQueryHeap(&qh, IID_PPV_ARGS(&tq_heap));
        tq_read = make_buffer(UINT64(TQ_MAX) * FRAMES * 8u, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    }
    const bool prof_on = env_int("WCW_NATIVE_PROFILE", 0) != 0;
    if (prof_on) {
        D3D12_QUERY_HEAP_DESC pqh{}; pqh.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; pqh.Count = PROF_Q * FRAMES;
        if (SUCCEEDED(dev->CreateQueryHeap(&pqh, IID_PPV_ARGS(&prof_heap))) && SUCCEEDED(queue->GetTimestampFrequency(&prof_freq)) && prof_freq > 0) {
            prof_read = make_buffer(UINT64(PROF_Q) * FRAMES * 8u, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
        }
    }
    { const u32 wh = 0xFFFFFFFFu; white = make_tex(1, 1, &wh); }
    { const u32 bk = 0xFF000000u; native_tex = make_tex(1, 1, &bk); native_w = native_h = 1;
      wall_tex = make_tex(1, 1, &bk); wall_w = wall_h = 1;
      banner_tex = make_tex(1, 1, &bk); banner_w = banner_h = 1;
      arena_wall_tex = make_tex(1, 1, &bk); arena_wall_w = arena_wall_h = 1; }      // (its place in the pictures' table, kept for good; the texture itself is remade at each video's size)
    { D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = 64; d.Height = 32; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = PIC; d.SampleDesc.Count = 1;
      dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&video_tex.res)); view_of(video_tex); }
    load_hd_folders();     // (the full-detail men's pictures: the wrestler folders' -- no2k15)
    // Present an initial solid-black frame right after swapchain creation so DWM immediately
    // composites a clean flip-model surface (never flashing stale GDI/VRAM contents on launch).
    {
        const UINT init_bb = sc->GetCurrentBackBufferIndex();
        ID3D12Resource* init_back = backs[init_bb];
        barrier(init_back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        auto r = cpu_of(heap_rtv, inc_rtv, 3 + init_bb);
        cl->ClearRenderTargetView(r, BLACK, 0, nullptr);
        barrier(init_back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    }
    cl->Close(); { ID3D12CommandList* l = cl; queue->ExecuteCommandLists(1, &l); }
    if (latency_ev) WaitForSingleObjectEx(latency_ev, 200, TRUE);
    sc->Present(0, 0);
    queue->Signal(fence, ++fence_val); frs[0].done = fence_val;

    const char* shots = getenv("WCW_NATIVE_SHOTS"); double next_shot = 1.0; int shot_n = 0;
    // [qaquiet 2026-12-01] The tests' shots of a window nobody sees (WCW_QA_SHOT_ASK=<file>: qa.ps1 sets it with WCW_OUTPUT=none):
    // PrintWindow, how qa.ps1 took its shots from outside, reads nothing from a window that isn't shown, so it asks the game
    // instead -- the shot's path in that file (take_shot_ask), looked for every 50 ms of drawing; the next picture drawn is kept
    // there, copied out of the screen's picture as every other shot. Unset: nothing looked for.
    const char* shot_ask = getenv("WCW_QA_SHOT_ASK"); double next_ask = 0.0; std::string asked;
    Frame f; LARGE_INTEGER fq, t0, tp; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0); tp = t0;
    Frame next; bool next_ok = false; Pace pace;      // [visual 2026-11-19] (Smooth Motion's clock: the update taken, not yet due)
    int env_interp = env_int("WCW_NATIVE_INTERP", -1), env_vsync = env_int("WCW_NATIVE_VSYNC", -1);    // (a test can hold these)
    // [qa12x 2026-11-17] The tests' "draw only what's captured" (WCW_QA_DRAW_EVERY, arcade_view.cpp qa_frame_wanted): only the
    // frames the reader hands over are drawn, each once, as it is (no blending between updates, nothing drawn while none comes),
    // with no wait for the screen; with WCW_NATIVE_SHOTS each is also kept, named by the game's seconds (its pictures / 30), as
    // qa.ps1 names its own shots. Off (unset): all as before.
    const bool qa_draw = qa_draw_every() > 0.0;
    const bool qa_frame_names = env_int("WCW_QA_SHOT_FRAMES", 0) > 0;     // [ljmenu10 2026-11-24] (a test's shots frame by frame: named to the thousandth of a second)
    if (qa_draw) { env_interp = 0; env_vsync = 0; }
    const int burst_n = getenv("WCW_NATIVE_SHOT_BURST") ? atoi(getenv("WCW_NATIVE_SHOT_BURST")) : 0; int burst_left = 0;
    double sum_ms = 0, log_at = 5.0, update_time = 1.0 / 30.0; int pictures = 0, updates = 0; bool have = false;
    std::vector<float> xm;
    MSG msg;
    const bool child = parent && mode_ == 2;     // (a window inside the game's, shown when there's a list to draw)
    bool shown = !child;
    // QA 60fps lossless video capture (WCW_VIDEO_RECORD=<raw_rgba_file>, WCW_VIDEO_RECORD_AFTER=<sec>):
    // Uses per-slot async D3D12 readback (reaping 2 frames later after wait_for(fr->done), zero GPU stall)
    // and a background writer thread so Smooth Motion stays at full 60 fps even when headless (WCW_OUTPUT=none).
    struct QaVideoRec {
        std::string out_path;
        bool use_ffmpeg = false;
        FILE* raw = nullptr;
        FILE* meta = nullptr;
        double after_sec = 0.0;
        double stop_sec = 1e9;
        ID3D12Resource* rb[FRAMES] = {};
        UINT64 rb_cap[FRAMES] = {};
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[FRAMES] = {};
        bool armed[FRAMES] = {};
        double el[FRAMES] = {};
        uint64_t aud[FRAMES] = {};
        struct Item { std::vector<u8> px; double el; uint64_t aud; u32 w, h; };
        std::mutex mu;
        std::condition_variable cv;
        std::deque<Item> q;
        std::thread thr;
        bool stop = false;
        bool finished = false;
        uint64_t written = 0;
        uint64_t dropped = 0;

        bool init(const char* path) {
            if (!path || !*path) return false;
            out_path = path;
            auto ends_with = [](const std::string& s, const char* suf) {
                const size_t n = std::strlen(suf);
                return s.size() >= n && _stricmp(s.c_str() + s.size() - n, suf) == 0;
            };
            use_ffmpeg = ends_with(out_path, ".mkv") || ends_with(out_path, ".mp4");
            if (!use_ffmpeg) {
                raw = fopen(path, "wb");
                if (!raw) return false;
                setvbuf(raw, nullptr, _IOFBF, 4 << 20);
            }
            meta = fopen((out_path + ".meta").c_str(), "w");
            if (const char* a = getenv("WCW_VIDEO_RECORD_AFTER")) after_sec = atof(a);
            if (const char* s = getenv("WCW_VIDEO_RECORD_STOP")) stop_sec = atof(s);
            thr = std::thread([this]() {
                u32 pipe_w = 0, pipe_h = 0;
                for (;;) {
                    Item it;
                    {
                        std::unique_lock<std::mutex> lk(mu);
                        cv.wait(lk, [&]() { return stop || !q.empty(); });
                        if (q.empty()) break;
                        it = std::move(q.front());
                        q.pop_front();
                    }
                    if (!it.px.empty()) {
                        if (use_ffmpeg && !raw) {
                            pipe_w = it.w; pipe_h = it.h;
                            char cmd[1024];
                            snprintf(cmd, sizeof cmd,
                                "ffmpeg -y -hide_banner -loglevel error -f rawvideo -pix_fmt rgba -s %ux%u -r 60 -i pipe:0 "
                                "-c:v libx264 -preset ultrafast -crf 10 -pix_fmt yuv420p \"%s\"",
                                pipe_w, pipe_h, out_path.c_str());
                            raw = _popen(cmd, "wb");
                        }
                        if (raw && (!use_ffmpeg || (it.w == pipe_w && it.h == pipe_h))) {
                            u32 max_rgb = 0;
                            const u8* p = it.px.data();
                            const size_t n = it.px.size();
                            for (size_t i = 0; i + 2 < n; i += 64) {
                                const u32 m = std::max<u32>(p[i], std::max<u32>(p[i + 1], p[i + 2]));
                                if (m > max_rgb) max_rgb = m;
                            }
                            fwrite(it.px.data(), 1, it.px.size(), raw);
                            if (meta) {
                                fprintf(meta, "%llu %.6f %llu %u %u %u\n",
                                        (unsigned long long)written, it.el, (unsigned long long)it.aud, it.w, it.h, max_rgb);
                                fflush(meta);
                            }
                            written++;
                        }
                    }
                }
                if (raw) {
                    fflush(raw);
                    if (use_ffmpeg) _pclose(raw);
                    else fclose(raw);
                    raw = nullptr;
                }
                if (meta) { fflush(meta); fclose(meta); meta = nullptr; }
                fprintf(stderr, "[vrec] finalized '%s': written=%llu dropped=%llu\n",
                        out_path.c_str(), (unsigned long long)written, (unsigned long long)dropped);
                fflush(stderr);
            });
            return true;
        }
        void push(std::vector<u8>&& px, double t_el, uint64_t t_aud, u32 w, u32 h) {
            std::lock_guard<std::mutex> lk(mu);
            if (stop || q.size() >= 120) { dropped++; return; }
            q.push_back({ std::move(px), t_el, t_aud, w, h });
            cv.notify_one();
        }
        void finish() {
            if (finished) return;
            finished = true;
            if (thr.joinable()) {
                { std::lock_guard<std::mutex> lk(mu); stop = true; }
                cv.notify_all();
                thr.join();
            }
        }
        ~QaVideoRec() {
            finish();
            for (int i = 0; i < FRAMES; i++) if (rb[i]) { rb[i]->Release(); rb[i] = nullptr; }
        }
    };
    static QaVideoRec qa_vrec;
    static bool qa_vrec_on = qa_vrec.init(getenv("WCW_VIDEO_RECORD"));

    uint64_t frame_n = 1;
    for (;;) {
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        const bool interp = env_interp >= 0 ? env_interp != 0 : pic_smooth != 0, vsync = env_vsync >= 0 ? env_vsync != 0 : pic_limit == 0;
        bool got = false, waited = false;
        // [visual 2026-11-19] (paced, arcade_view_shared.h Pace: the update is taken when the moment the picture shows has reached it,
        //  decided after the wait for the screen, when the picture is made. WCW_NATIVE_PACE=0: as found, as before. Smooth Motion only:
        //  without it each update is shown whole from a refresh, and taken as found it already keeps the game's beat (measured: every
        //  update 2 refreshes on a 60 Hz screen) -- paced, a moment near a refresh's edge put some on 1 or 3. Not for the tests' "draw
        //  only what's captured" either: each update drawn once as it comes.)
        const bool paced = pace_on() && !qa_draw && interp;
        if (!paced && next_ok) { std::swap(f, next); next_ok = false; got = true; }     // (Smooth Motion just turned off: the update held first)
        else if (!paced) { std::lock_guard<std::mutex> l(mtx_); if (have_ready_) { std::swap(f, ready_); have_ready_ = false; got = true; } }
        else {
            { std::lock_guard<std::mutex> l(mtx_); if (have_ready_ && !next_ok) { std::swap(next, ready_); have_ready_ = false; next_ok = true; } }
            if (next_ok) {
                if (have && shown && vb && ib && latency_ev && vsync) { WaitForSingleObjectEx(latency_ev, 200, TRUE); waited = true; }     // (a picture follows: blended on if the update isn't due)
                LARGE_INTEGER n; QueryPerformanceCounter(&n);
                const double now = clock_ms(uint64_t(n.QuadPart));
                if (!shown || pace.due(f, have, next, now)) { std::swap(f, next); next_ok = false; got = true; pace.took(f, 1000.0 / std::max(1u, screen_hz.load()), now); }
            }
        }
        LARGE_INTEGER a; QueryPerformanceCounter(&a);
        // Always sync swapchain size with the parent window (including fullscreen transitions during startup).
        if (parent && !IsIconic(parent) && !getenv("WCW_NATIVE_SIZE")) {
            RECT c; GetClientRect(parent, &c);
            if (c.right > 16 && c.bottom > 16 && (c.right != W_ || c.bottom != H_)) {
                W_ = c.right; H_ = c.bottom; if (child) SetWindowPos(hwnd, nullptr, 0, 0, W_, H_, SWP_NOZORDER | SWP_NOACTIVATE);
                wait_for(fence_val);
                drop_targets();
                if (FAILED(sc->ResizeBuffers(FRAMES, W_, H_, DXGI_FORMAT_UNKNOWN, sc_flags))) device_lost(dev->GetDeviceRemovedReason());
                make_targets();
            }
        }
        if (!got) {
            // (nothing from the game for a moment: its own picture shows, whatever that is)
            if (child && shown && double(a.QuadPart - tp.QuadPart) / fq.QuadPart > 0.4) { shown = false; ShowWindow(hwnd, SW_HIDE); }
            if (!have || !shown || (!interp && !waited)) { Sleep(1); continue; }
        } else {
            // (how long an update takes, as it's going: for how far along the blend is)
            const double since = double(a.QuadPart - tp.QuadPart) / fq.QuadPart;
            if (have && since > 0.008 && since < 0.2) update_time += (since - update_time) * 0.1;
            // (2026-11-09, a play test: wrestlers' walks in the entrances were a bit jittery. Measured here: how far each update's arrival
            //  is from the average, and how many pictures had to stand still waiting for one -- k held at 1 -- see the [view] line)
            if (have && since > 0.008 && since < 0.2) { const double off = since - update_time; jitter_sum_ += off * off; jitter_n_++; if (since > update_time * 1.25) late_updates_++; }
            tp = a; have = true; updates++;
            if (parent) {
                // (inside the game's window, the size of it)
                if (child && f.in_match != shown) { shown = f.in_match; ShowWindow(hwnd, shown ? SW_SHOWNOACTIVATE : SW_HIDE); }
            }
        }
        const bool draw = shown && (!parent || !IsIconic(parent));
        { static double next_hz = 0; const double now_s = double(a.QuadPart - t0.QuadPart) / fq.QuadPart;
          if (now_s >= next_hz) { next_hz = now_s + 5.0; DEVMODEA dm{}; dm.dmSize = sizeof dm; MONITORINFOEXA mi{}; mi.cbSize = sizeof mi; if (GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi) && EnumDisplaySettingsA(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1u) screen_hz = dm.dmDisplayFrequency; } }
        // HDR on or off: the swap chain's format and colour space. (HDR10, where the screen can show it)
        { bool want = pic_hdr != 0;
          if (want && !hdr_on) {     // (only if Windows has the screen in HDR: the swap chain takes it either way, and on an SDR desktop the picture comes out blown)
              bool screen_hdr = false; IDXGIOutput* o = nullptr; DXGI_COLOR_SPACE_TYPE was = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
              if (SUCCEEDED(sc->GetContainingOutput(&o)) && o) { IDXGIOutput6* o6 = nullptr; if (SUCCEEDED(o->QueryInterface(IID_PPV_ARGS(&o6))) && o6) { DXGI_OUTPUT_DESC1 od{}; if (SUCCEEDED(o6->GetDesc1(&od))) { was = od.ColorSpace; screen_hdr = od.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020; } o6->Release(); } o->Release(); }
              if (!screen_hdr) { static bool said; if (!said) { said = true; fprintf(stderr, "[view] HDR asked for: Windows doesn't have this screen in HDR (colour space %d): left off. (Settings > System > Display > Use HDR)\n", int(was)); fflush(stderr); } pic_hdr = 0; want = false; }
          }
          if (want != hdr_on) {
              static bool told; const DXGI_COLOR_SPACE_TYPE cs = want ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709; UINT sup = 0;
              const DXGI_FORMAT nf = want ? DXGI_FORMAT_R10G10B10A2_UNORM : PIC;
              wait_for(fence_val); drop_targets();
              bool ok = SUCCEEDED(sc->ResizeBuffers(FRAMES, W_, H_, nf, sc_flags));
              if (ok) { sc->CheckColorSpaceSupport(cs, &sup); ok = (sup & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT) != 0 && SUCCEEDED(sc->SetColorSpace1(cs)); }
              if (ok) { hdr_on = want; back_format = nf; fprintf(stderr, "[view] HDR %s\n", want ? "on: HDR10" : "off"); fflush(stderr); }
              else {
                  if (!told) { told = true; fprintf(stderr, "[view] HDR asked for: this screen can't show it, as it's set up\n"); fflush(stderr); }
                  pic_hdr = 0; sc->ResizeBuffers(FRAMES, W_, H_, PIC, sc_flags); sc->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709); back_format = PIC; hdr_on = false;
              }
              make_targets();
          } }
        const bool will_have_geom = (vb && ib) || (got && !f.v.empty() && !f.idx.empty());
        if (draw && will_have_geom && latency_ev && vsync && !waited) WaitForSingleObjectEx(latency_ev, 200, TRUE);      // (the screen's rate: start each picture as late as possible, for the least delay. Not waiting for the screen: nothing to wait for)
        QueryPerformanceCounter(&a);
        srv_room((got ? f.fresh.size() : 0) + 5);
        fr = &frs[frame_n++ % FRAMES];
        LARGE_INTEGER tp0; QueryPerformanceCounter(&tp0);
        wait_for(fr->done);
        LARGE_INTEGER tp1; QueryPerformanceCounter(&tp1);
        const int pslot = int(fr - frs);
        if (prof_on && prof_read && prof_armed[pslot]) {
            void* mp = nullptr; D3D12_RANGE rr{ SIZE_T(pslot) * PROF_Q * 8u, SIZE_T(pslot + 1) * PROF_Q * 8u };
            if (SUCCEEDED(prof_read->Map(0, &rr, &mp))) {
                const uint64_t* q = static_cast<const uint64_t*>(mp) + size_t(pslot) * PROF_Q;
                auto dms = [&](int a_, int b_) { return q[b_] >= q[a_] ? double(q[b_] - q[a_]) * 1000.0 / double(prof_freq) : 0.0; };
                // 0:start 1:up_end 2:crowd_tron 3:shadow 4:scene3d 5:resolve 6:bloom 7:tonemap 8:2d 9:end
                for (int k_ = 0; k_ < 9; ++k_) prof_gpu_sum[k_] += dms(k_, k_ + 1);
                prof_gpu_sum[9] += dms(0, 9);
                prof_frames++;
                D3D12_RANGE none{ 0, 0 }; prof_read->Unmap(0, &none);
            }
            prof_armed[pslot] = false;
        }
        if (prof_on) prof_cpu_sum[0] += double(tp1.QuadPart - tp0.QuadPart) * 1000.0 / fq.QuadPart;
        if (qa_vrec_on) {
            const int vsl = int(fr - frs);
            if (qa_vrec.armed[vsl] && qa_vrec.rb[vsl]) {
                void* mp = nullptr;
                if (SUCCEEDED(qa_vrec.rb[vsl]->Map(0, nullptr, &mp))) {
                    const u32 vw = qa_vrec.fp[vsl].Footprint.Width, vh = qa_vrec.fp[vsl].Footprint.Height;
                    const size_t row_bytes = size_t(vw) * 4u;
                    std::vector<u8> px(row_bytes * size_t(vh));
                    for (u32 y = 0; y < vh; y++) {
                        std::memcpy(px.data() + size_t(y) * row_bytes,
                                    static_cast<const u8*>(mp) + size_t(y) * qa_vrec.fp[vsl].Footprint.RowPitch,
                                    row_bytes);
                    }
                    qa_vrec.rb[vsl]->Unmap(0, nullptr);
                    qa_vrec.push(std::move(px), qa_vrec.el[vsl], qa_vrec.aud[vsl], vw, vh);
                }
                qa_vrec.armed[vsl] = false;
            }
        }
        if (trace_out()) trace_flush(trace_rows_[fr - frs]);     // [visual 2026-11-19] (that picture's row: its samples are back)
        collect_later();
        // Reclaim oversized upload ring buffers after sustained calm usage once
        // this slot's GPU work has completed (wait_for(fr->done) above).
        if (fr->up && fr->up_cap > kMinUploadCap) {
            if (fr->up_used <= fr->up_cap / 4) {
                if (++fr->burst_idle_frames >= kUploadShrinkFrames) {
                    fr->up->Unmap(0, nullptr);
                    fr->up->Release();
                    fr->up = nullptr;
                    fr->up_p = nullptr;
                    fr->up_cap = 0;
                    fr->up_va = 0;
                    fr->burst_idle_frames = 0;
                }
            } else {
                fr->burst_idle_frames = 0;
            }
        } else {
            fr->burst_idle_frames = 0;
        }
        fr->up_off = 0;
        fr->up_used = 0;
        fr->alloc->Reset(); cl->Reset(fr->alloc, nullptr);
        const UINT pbase = UINT(pslot) * PROF_Q;
        auto pmark = [&](UINT idx) { if (prof_on && prof_heap) cl->EndQuery(prof_heap, D3D12_QUERY_TYPE_TIMESTAMP, pbase + idx); };
        pmark(0);
        { ID3D12DescriptorHeap* hs[2] = { heap_srv, heap_smp }; cl->SetDescriptorHeaps(2, hs); }
        uint64_t fresh_n = 0, fresh_px = 0;     // [visual 2026-11-19] (the trace)
        if (got) {
            for (const NewTex& n : f.fresh) { fresh_n++; fresh_px += uint64_t(n.w) * n.h; }
            for (int id : f.dead) if (id >= 0 && id < int(srvs.size()) && srvs[id].res) { release_later(srvs[id].res, int(srvs[id].srv)); srvs[id] = Tex{}; }
            f.dead.clear();
            for (NewTex& n : f.fresh) {
                if (int(srvs.size()) <= n.id) srvs.resize(n.id + 1);
                if (srvs[n.id].res) { release_later(srvs[n.id].res, int(srvs[n.id].srv)); srvs[n.id] = Tex{}; }
                srvs[n.id] = make_tex(n.w, n.h, n.rgba.data(), n.mips);
                std::vector<u8>().swap(n.rgba);
            }
            f.fresh.clear();
            // the update's points and triangles, up to the graphics card's own memory
            const UINT64 vn = f.v.size() * sizeof(V), in = f.idx.size() * 4u, cn = f.crowd_insts.size() * sizeof(CrowdInst);
            if (vn > vb_cap) { if (vb) release_later(vb); vb_cap = vn * 2 + (1 << 20); vb = make_buffer(vb_cap, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON); }
            else if (vb) barrier(vb, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER, D3D12_RESOURCE_STATE_COPY_DEST);
            if (in > ib_cap) { if (ib) release_later(ib); ib_cap = in * 2 + (1 << 20); ib = make_buffer(ib_cap, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON); }
            else if (ib) barrier(ib, D3D12_RESOURCE_STATE_INDEX_BUFFER, D3D12_RESOURCE_STATE_COPY_DEST);
            if (cn > inst_cap) { if (inst_vb) release_later(inst_vb); inst_cap = cn * 2 + (256u << 10); inst_vb = make_buffer(inst_cap, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON); }
            else if (cn && inst_vb) barrier(inst_vb, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER, D3D12_RESOURCE_STATE_COPY_DEST);
            if (vn) { ID3D12Resource* up; UINT64 off; std::memcpy(upload(vn, 16, nullptr, &up, &off), f.v.data(), vn); cl->CopyBufferRegion(vb, 0, up, off, vn); }
            if (in) { ID3D12Resource* up; UINT64 off; std::memcpy(upload(in, 16, nullptr, &up, &off), f.idx.data(), in); cl->CopyBufferRegion(ib, 0, up, off, in); }
            if (cn) { ID3D12Resource* up; UINT64 off; std::memcpy(upload(cn, 16, nullptr, &up, &off), f.crowd_insts.data(), cn); cl->CopyBufferRegion(inst_vb, 0, up, off, cn); }
            if (vb) barrier(vb, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
            if (ib) barrier(ib, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_INDEX_BUFFER);
            if (cn && inst_vb) barrier(inst_vb, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
            bool cam = false; for (const Draw& d : f.draws) if (d.target == 1 && d.count) { cam = true; break; }
            // (2026-11-09, a play test: the Titantron screen's picture flickered sometimes, mostly during matches as it showed the
            //  match on its screen. tron.c draws the live camera's pass only in the frame's last run of the scene (layer_first ==
            //  last_first_was), so an update can come with no camera pass while the screen is still live: that update showed the
            //  64 x 32 video memory in place of the camera's picture. The camera's last picture is kept unless no pass has come for
            //  several updates: then the screen really is on its video.)
            static int updates_without_cam = 1000;
            frame_cam_ = cam;
            if (cam) updates_without_cam = 0; else if (updates_without_cam < 1000) updates_without_cam++;
            const bool now_video = updates_without_cam > 6;
            if (now_video != use_video_) tron_switches_++;
            use_video_ = now_video;
            if (use_video_ && f.video.size() == 64u * 32u) {
                ID3D12Resource* up; UINT64 off; u8* to = static_cast<u8*>(upload(256u * 32u, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT, nullptr, &up, &off));
                std::memcpy(to, f.video.data(), 256u * 32u);
                barrier(video_tex.res, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
                D3D12_TEXTURE_COPY_LOCATION tl{}; tl.pResource = video_tex.res; tl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                D3D12_TEXTURE_COPY_LOCATION fl{}; fl.pResource = up; fl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; fl.PlacedFootprint.Offset = off; fl.PlacedFootprint.Footprint = { PIC, 64, 32, 1, 256 };
                cl->CopyTextureRegion(&tl, 0, 0, 0, &fl, nullptr);
                barrier(video_tex.res, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
        }
        LARGE_INTEGER t_up_q; QueryPerformanceCounter(&t_up_q);     // [visual 2026-11-19] (the trace: the update's uploads done)
        // 2026-11-10: a native Titantron video's picture, the one due now by the game's clock (arcade_media.cpp), copied up when
        // it's a new one. Asked every picture drawn, not every game update: a 60-a-second file shows at 60. The decoded
        // picture comes from ordinary memory (the hardware decoder's too: it's read back); see NOTES.md for a copy-free path.
        auto upload_media_pic = [&](const std::shared_ptr<const arcade_media::Picture>& pic, Tex& dst_tex, u32& dw, u32& dh, uint64_t& dser, bool& dhas) {
            if (!pic) { dhas = false; return; }
            if (pic->serial == dser && dhas) return;
            const u32 pw = u32(pic->width), ph = u32(pic->height);
            if (!pw || !ph) { dhas = false; return; }
            if (pw != dw || ph != dh) {
                D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
                D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = pw; d.Height = ph; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = PIC; d.SampleDesc.Count = 1;
                ID3D12Resource* made = nullptr;
                if (SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&made)))) {
                    wait_for(fence_val);
                    if (dst_tex.res) dst_tex.res->Release();
                    dst_tex.res = made; dw = pw; dh = ph;
                    D3D12_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = PIC; v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; v.Texture2D.MipLevels = 1;
                    dev->CreateShaderResourceView(dst_tex.res, &v, cpu_of(heap_keep, inc_srv, dst_tex.srv));
                    dev->CopyDescriptorsSimple(1, cpu_of(heap_srv, inc_srv, dst_tex.srv), cpu_of(heap_keep, inc_srv, dst_tex.srv), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
                }
            }
            if (pw == dw && ph == dh && pic->rgba.size() >= size_t(pw) * ph * 4) {
                const u32 pitch = (pw * 4u + 255u) & ~255u;
                ID3D12Resource* up; UINT64 off; u8* to = static_cast<u8*>(upload(UINT64(pitch) * ph, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT, nullptr, &up, &off));
                for (u32 y = 0; y < ph; y++) std::memcpy(to + size_t(y) * pitch, pic->rgba.data() + size_t(y) * pw * 4, size_t(pw) * 4);
                barrier(dst_tex.res, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
                D3D12_TEXTURE_COPY_LOCATION tl{}; tl.pResource = dst_tex.res; tl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                D3D12_TEXTURE_COPY_LOCATION fl{}; fl.pResource = up; fl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; fl.PlacedFootprint.Offset = off; fl.PlacedFootprint.Footprint = { PIC, pw, ph, 1, pitch };
                cl->CopyTextureRegion(&tl, 0, 0, 0, &fl, nullptr);
                barrier(dst_tex.res, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                dser = pic->serial; dhas = true;
            }
        };
        upload_media_pic(arcade_media_video_picture(), native_tex, native_w, native_h, native_serial, native_has);
        upload_media_pic(arcade_media_wall_picture(), wall_tex, wall_w, wall_h, wall_serial, wall_has);
        upload_media_pic(arcade_media_banner_picture(), banner_tex, banner_w, banner_h, banner_serial, banner_has);
        upload_media_pic(arcade_media_arena_wall_picture(), arena_wall_tex, arena_wall_w, arena_wall_h, arena_wall_serial, arena_wall_has);
        pmark(1);
        if (!draw || !vb || !ib) {      // (hidden: the pictures made all the same; nothing to show)
            cl->Close(); { ID3D12CommandList* l = cl; queue->ExecuteCommandLists(1, &l); }
            queue->Signal(fence, ++fence_val); fr->done = fence_val;
            continue;
        }
        // how far along between the last two updates
        float k = 1.0f;
        if (interp && !f.snap && paced) { k = pace.k(f, clock_ms(uint64_t(a.QuadPart))); if (k >= 1.0f) held_pictures_++; }     // [visual 2026-11-19]
        else if (interp && !f.snap) { k = float(double(a.QuadPart - tp.QuadPart) / fq.QuadPart / update_time); if (k >= 1.0f) held_pictures_++; k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k; }
        pictures_seen_++;
        // this picture's matrices
        float vp_now[2][16];
        float eye_now[3] = { 0.0f, 180.0f, 460.0f };
        for (int t = 0; t < 2; t++) {
            const Cam& c = f.cam[t];
            if (c.moving && k < 1.0f) {
                float v[16], pr[16]; put_together(c.va, c.vb, k, v); for (int i = 0; i < 16; i++) pr[i] = c.pa[i] + (c.pb[i] - c.pa[i]) * k; mul4(v, pr, vp_now[t]);
                if (t == 0 && !f.has_eye) {
                    eye_now[0] = -(v[12] * v[0] + v[13] * v[1] + v[14] * v[2]);
                    eye_now[1] = -(v[12] * v[4] + v[13] * v[5] + v[14] * v[6]);
                    eye_now[2] = -(v[12] * v[8] + v[13] * v[9] + v[14] * v[10]);
                }
            } else {
                std::memcpy(vp_now[t], c.vp, 64);
                if (t == 0 && !f.has_eye) {
                    float v[16]; put_together(c.va, c.vb, 1.0f, v);
                    eye_now[0] = -(v[12] * v[0] + v[13] * v[1] + v[14] * v[2]);
                    eye_now[1] = -(v[12] * v[4] + v[13] * v[5] + v[14] * v[6]);
                    eye_now[2] = -(v[12] * v[8] + v[13] * v[9] + v[14] * v[10]);
                }
            }
        }
        if (f.has_eye) { eye_now[0] = f.eye[0]; eye_now[1] = f.eye[1]; eye_now[2] = f.eye[2]; }
        const size_t nx = f.xf.size();
        xm.resize(std::max<size_t>(nx, 1) * 32);
        if (!nx) {
            std::memset(xm.data(), 0, 32 * sizeof(float));
            for (int i = 0; i < 4; i++) xm[i * 5] = 1.0f;
            for (int i = 0; i < 3; i++) xm[16 + i * 5] = 1.0f;
        }
        for (size_t i = 0; i < nx; i++) {
            const Xf& x = f.xf[i];
            float* dst_m = &xm[i * 32];
            float* dst_w = &xm[i * 32 + 16];
            if (x.kind == 1) {
                float w[16];
                // (2026-11-09, a play test: thin separator lines between the parts of the Austin WWE 13 model. Each part's matrix
                //  is blended on its own: turn, stretch and place apart. Two parts that meet at a joint meet there in both updates, but
                //  blended apart they needn't in between, so a hairline can open on the pictures between updates. Blended as a whole
                //  matrix, straight, a point both parts share stays shared on every picture (what a turn gives up: the part shrinks a
                //  little mid-turn, 1% at 15 degrees an update). WCW_NATIVE_LINEAR=1 to compare; not the default until a test says so.)
                static const bool linear_parts = env_int("WCW_NATIVE_LINEAR", 0) != 0;
                if (linear_parts && k < 1.0f) { float A[16], B[16]; put_together(x.a, x.b, 0.0f, A); put_together(x.a, x.b, 1.0f, B); for (int j = 0; j < 16; j++) w[j] = A[j] + (B[j] - A[j]) * k; }
                else put_together(x.a, x.b, k, w);
                mul4(w, vp_now[x.target], dst_m);
                std::memcpy(dst_w, w, 64);
                dst_w[15] = 1.0f;
            } else if (x.kind == 2) {
                std::memcpy(dst_m, x.direct, 64);
                put_together(x.b, x.b, 1.0f, dst_w);
                dst_w[15] = 1.0f;
            } else if (x.kind == 3) {
                std::memcpy(dst_m, x.direct, 64);
                std::memcpy(dst_w, x.direct_w, 64);
                dst_w[15] = 1.0f;
            } else {
                std::memcpy(dst_m, x.direct, 64);
                std::memset(dst_w, 0, 64);
                dst_w[0] = dst_w[5] = dst_w[10] = 1.0f;
                dst_w[15] = 0.0f;
            }
        }
        D3D12_GPU_VIRTUAL_ADDRESS xva; std::memcpy(upload(xm.size() * 4u, 64, &xva), xm.data(), xm.size() * 4u);
        cl->SetGraphicsRootSignature(root);
        const float bl[4] = { k, 1.0f, 1.0f, 0 }; cl->SetGraphicsRoot32BitConstants(0, 4, bl, 0);      // (the Titantron's picture is the shape it is)
        cl->SetGraphicsRootShaderResourceView(2, xva);
        D3D12_VERTEX_BUFFER_VIEW vbv{ vb->GetGPUVirtualAddress(), UINT(f.v.size() * sizeof(V)), UINT(sizeof(V)) };
        D3D12_INDEX_BUFFER_VIEW ibv{ ib->GetGPUVirtualAddress(), UINT(f.idx.size() * 4u), DXGI_FORMAT_R32_UINT };
        cl->IASetVertexBuffers(0, 1, &vbv);
        if (inst_vb && !f.crowd_insts.empty()) {
            D3D12_VERTEX_BUFFER_VIEW ivbv{ inst_vb->GetGPUVirtualAddress(), UINT(f.crowd_insts.size() * sizeof(CrowdInst)), UINT(sizeof(CrowdInst)) };
            cl->IASetVertexBuffers(1, 1, &ivbv);
        }
        cl->IASetIndexBuffer(&ibv); cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        // [wwe13crowd step 4] the stands' 18 pictures first (the cards in the Titantron's camera and the frame sample them): each
        // body drawn into its cell, the target cleared to nothing first
        { bool crowd = false; for (const Draw& d : f.draws) if (d.target == 3 && d.count) { crowd = true; break; }
          if (crowd) {
              barrier(crowd_tex.res, crowd_state, D3D12_RESOURCE_STATE_RENDER_TARGET); crowd_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
              auto r = cpu_of(heap_rtv, inc_rtv, 3 + FRAMES); auto ds = cpu_of(heap_dsv, inc_dsv, 2);
              cl->OMSetRenderTargets(1, &r, FALSE, &ds); cl->ClearRenderTargetView(r, NOTHING, 0, nullptr); cl->ClearDepthStencilView(ds, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
              D3D12_VIEWPORT vc{ 0, 0, (float)CW, (float)CH, 0, 1 }; cl->RSSetViewports(1, &vc);
              draw_all(f, 3, 0, 0, float(CW), float(CH));
              barrier(crowd_tex.res, crowd_state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); crowd_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
          } }
        // the Titantron's picture first: the list's own camera pass, into a target of its own at full detail
        // [visual 2026-11-19] (the frame brought no camera pass -- tron.c draws it only in what it takes for the scene's last run, and
        //  that guess misses now and then -- while the screen is still live: the picture it has is kept, not cleared to black)
        const bool tron_kept = tron_keep_on() && !frame_cam_ && !use_video_ && tron_has_;
        const int tron_code = use_video_ ? 1 : frame_cam_ ? 0 : tron_kept ? 3 : 2;      // (the trace: 0 the camera's, 1 the video in memory, 2 black, 3 kept)
        if (!tron_kept) {
        barrier(tron_tex.res, tron_state, D3D12_RESOURCE_STATE_RENDER_TARGET); tron_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
        { auto r = cpu_of(heap_rtv, inc_rtv, 1); auto ds = cpu_of(heap_dsv, inc_dsv, 1); cl->OMSetRenderTargets(1, &r, FALSE, &ds); cl->ClearRenderTargetView(r, BLACK, 0, nullptr); cl->ClearDepthStencilView(ds, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr); }
        D3D12_VIEWPORT vt{ 0, 0, (float)TW, (float)TH, 0, 1 }; cl->RSSetViewports(1, &vt);
        draw_all(f, 1, 0, 0, float(TW), float(TH));
        barrier(tron_tex.res, tron_state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); tron_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        tron_has_ = frame_cam_;
        }
        // a sign's own shape, if there's one: that picture cut to it (tron.c mask_compose: cleared to nothing, the shape, the picture over it)
        { bool shaped = false; for (const Draw& d : f.draws) if (d.target == 2 && d.count) { shaped = true; break; }
          if (shaped) {
              barrier(shape_tex.res, shape_state, D3D12_RESOURCE_STATE_RENDER_TARGET);
              auto r = cpu_of(heap_rtv, inc_rtv, 2); cl->OMSetRenderTargets(1, &r, FALSE, nullptr); cl->ClearRenderTargetView(r, NOTHING, 0, nullptr);
              draw_all(f, 2, 0, 0, float(TW), float(TH));
              shape_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
          }
          barrier(shape_tex.res, shape_state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); shape_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; }
        pmark(2);
        // [visual 2026-11-19] the trace's row for this picture
        TraceRow* trow = nullptr;
        if (trace_out()) {
            trow = &trace_rows_[fr - frs]; *trow = TraceRow{}; trow->on = true; sh_copied_[fr - frs] = false;
            trow->pic = pictures_seen_; trow->t = trace_ms(uint64_t(a.QuadPart)); trow->got = got; trow->serial = f.serial; trow->vi = f.vi; trow->vi_prev = f.vi_prev; trow->vi_hand = f.vi_hand;
            trow->t_begin = trace_ms(f.t_begin); trow->t_begin_prev = trace_ms(f.t_begin_prev); trow->t_hand = trace_ms(f.t_hand); trow->t_take = trace_ms(uint64_t(tp.QuadPart));
            trow->ld[0] = f.loads_keyed; trow->ld[1] = f.loads_matched; trow->ld[2] = f.verts_unmatched; trow->ld[3] = f.loads_plain; trow->ld[4] = f.verts_plain;
            trow->swaps = f.swaps; trow->fresh_n = fresh_n; trow->fresh_px = fresh_px; trow->t_up = trace_ms(uint64_t(t_up_q.QuadPart));
            trow->k = k; trow->snap = f.snap; trow->interp = interp; trow->vsync = vsync; trow->upd_ms = update_time * 1000.0; trow->moving = f.cam[0].moving; trow->tron = tron_code; trow->lag = pace.lag; trow->scene = f.scene; trow->shown = pace.shown;
            for (const Draw& d : f.draws) {
                if (!d.count) continue;
                if (d.target == 1) { trow->cam_tris += d.count / 3; continue; }
                if (d.target != 0) continue;
                if (d.tex == -1 || d.tex == -3 || d.tex == -4) trow->scr_tris += d.count / 3;
                for (u32 j = 0; j + 2 < d.count; j += 3) {     // (the world's triangles: through a matrix as the update had it, or blended)
                    const Xf& x = f.xf[f.v[f.idx[d.start + j]].xf];
                    if (x.kind == 1) trow->w_blended++; else if (std::fabs(x.direct[3]) + std::fabs(x.direct[7]) + std::fabs(x.direct[11]) > 1e-6f) trow->w_direct++;
                }
                if (trace_shadow(d)) for (u32 j = 0; j + 2 < d.count; j += 3) { const Xf& x = f.xf[f.v[f.idx[d.start + j]].xf]; trow->sh_tris++; trow->sh_k[std::min<int>(x.kind, 2)]++; }
            }
            tq_on_ = tq_heap != nullptr; tq_base_ = UINT(fr - frs) * TQ_MAX; tq_n_ = 0;
            if (env_int("WCW_VIEW_TRACE_XF", 0) == 2 && pictures_seen_ % 60u == 0u)     // (the see-through draws' owners, one picture in 60)
                for (size_t di = 0; di < f.draws.size(); di++) {
                    const Draw& d = f.draws[di];
                    if (!d.count || d.target != 0 || (d.zmode & 3u) != 3u) continue;
                    const Xf& x = f.xf[f.v[f.idx[d.start]].xf];
                    fprintf(trace_out(), "D,%llu,%zu,%08X,%d,%d,%u,%d,%.3f,%.3f,%.3f,%.3f,%08X,%08X,%08X,%d\n", (unsigned long long)trow->pic, di, unsigned(u32(x.key)), int(x.kind), int(x.why), d.count / 3, d.tex, d.cb.prim[0], d.cb.prim[1], d.cb.prim[2], d.cb.prim[3], d.rm_l, d.rm_h, d.geom, int(d.zmode));
                }
            if (trace_xf())
                for (size_t i = 0; i < nx; i++) {
                    const Xf& x = f.xf[i]; const int cls = x.target == 0 ? trace_class(x.key) : 0;
                    static const int all = env_int("WCW_VIEW_TRACE_XF", 0);     // (2: every owned matrix of one picture in 60, to find what's what)
                    if (!cls && !(all == 2 && x.key && pictures_seen_ % 60u == 0u)) continue;
                    const float* o = &xm[i * 32 + 12];
                    fprintf(trace_out(), "X,%llu,%08X,%d,%d,%d,%.6f,%.6f,%.3f,%.2f,%.2f,%.2f\n", (unsigned long long)trow->pic, unsigned(u32(x.key)), cls, int(x.kind), int(x.why), o[3] != 0.0f ? o[0] / o[3] : 0.0f, o[3] != 0.0f ? o[1] / o[3] : 0.0f, o[3], x.kind == 1 ? x.b.t[0] : 0.0f, x.kind == 1 ? x.b.t[1] : 0.0f, x.kind == 1 ? x.b.t[2] : 0.0f);
                }
        }
        // then the frame
        // (the picture's shape, as large as it fits. Wider than the game's 4 : 3: more of the view at the sides; narrower: more above and below. Nothing's stretched: what's on the screen, the HUD, stays its shape, in the middle)
        const float shape = SHAPES[pic_shape.load()];
        float vw = float(W_), vh = float(H_);
        if (vw > vh * shape) vw = vh * shape; else vh = vw / shape;
        const float vx = (W_ - vw) * 0.5f, vy = (H_ - vh) * 0.5f;
        D3D12_VIEWPORT vp{ vx, vy, vw, vh, 0, 1 };
        cur_xs_ = std::min(1.0f, (4.0f / 3.0f) / shape); cur_ys_ = std::min(1.0f, shape / (4.0f / 3.0f));
        const float b2[4] = { k, cur_xs_, cur_ys_, 0 };
        const UINT bb_idx = sc->GetCurrentBackBufferIndex();
        ID3D12Resource* back = backs[bb_idx];
        const int crt_now = pic_crt.load();
        const int gfx_now = pic_graphics.load();
        const bool post = (crt_now != 0 || hdr_on) && ensure_scene_tex();
        const bool enh_active = (gfx_now != 0) && (f.last_3d_draw >= 0) && aaa_shaders_ok && ensure_aaa_targets();
        if (!enh_active) aaa_prev_valid = false;
        D3D12_RESOURCE_STATES back_state;
        if (enh_active) {
            // =====================================================================
            // ENHANCED GRAPHICS PIPELINE (pic_graphics == 1, promoted AAA PBR/IBL/SSR/PCSS)
            //   0. Dynamic 256x128 HDRI IBL + 5-mip GGX Prefilter
            //   1. 4096x4096 PCSS Soft Shadow Map
            //   2. 1x MRT PBR Pass (HDR + WorldNormal/Rough + Mat + Velocity) + Halton Jitter
            //   3. Half-Res GTAO + Screen-Space Contact Shadows + Bilateral Blur
            //   4. Half-Res Screen-Space Reflections (SSR) + Roughness Bilateral Blur
            //   5. Composite (Multi-Bounce AO + Contact Shadows + SSR/IBL + Atmospheric Shafts)
            //   6. Temporal Anti-Aliasing (TAA) + Contrast Adaptive Sharpening
            //   7. Velocity-Based Depth-Aware Motion Blur
            //   8. 5-Mip Physically-Based Dual-Filter Karis HDR Bloom
            //   9. Cinematic AgX Punchy Tone Mapping + Vignette -> Crisp 2D HUD -> Optional CRT/HDR10
            // =====================================================================
            static const bool env_shadows = env_int("WCW_NATIVE_SHADOWS", 1) != 0;
            static const float kHalton8[8][2] = {
                {  0.000000f, -0.166667f }, { -0.250000f,  0.166667f },
                {  0.250000f, -0.388889f }, { -0.375000f, -0.055556f },
                {  0.125000f,  0.277778f }, { -0.125000f, -0.277778f },
                {  0.375000f,  0.055556f }, { -0.437500f,  0.388889f },
            };
            const uint32_t fidx = aaa_frame_idx++;
            const bool snap_reset = (!aaa_prev_valid) || (f.snap != 0);
            const float prev_b_val = (!snap_reset && f.serial == aaa_prev_serial) ? aaa_prev_k : 0.0f;
            const float jit_ndc_x = (kHalton8[fidx & 7u][0] * 2.0f) / std::max(vw, 1.0f);
            const float jit_ndc_y = -(kHalton8[fidx & 7u][1] * 2.0f) / std::max(vh, 1.0f);

            // Build AaaXfM structured buffer (m, w, pm) with exact previous-frame clip matrices
            const size_t n_ax = std::max<size_t>(nx, 1);
            aaa_xm.resize(n_ax * 48);
            if (!nx) {
                std::memset(aaa_xm.data(), 0, 48 * sizeof(float));
                for (int i = 0; i < 4; ++i) { aaa_xm[i * 5] = 1.0f; aaa_xm[32 + i * 5] = 1.0f; }
                for (int i = 0; i < 3; ++i) aaa_xm[16 + i * 5] = 1.0f;
            } else {
                const float* pvp = snap_reset ? vp_now[0] : aaa_prev_vp;
                for (size_t i = 0; i < nx; ++i) {
                    const Xf& x = f.xf[i];
                    float* dst_m  = &aaa_xm[i * 48];
                    float* dst_w  = &aaa_xm[i * 48 + 16];
                    float* dst_pm = &aaa_xm[i * 48 + 32];
                    std::memcpy(dst_m, &xm[i * 32], 64);
                    std::memcpy(dst_w, &xm[i * 32 + 16], 64);
                    if (x.kind == 1) {
                        float wp_prev[16];
                        put_together(x.a, x.b, prev_b_val, wp_prev);
                        mul4(wp_prev, (x.target == 0) ? pvp : vp_now[x.target], dst_pm);
                    } else if (x.kind == 2 || x.kind == 3) {
                        mul4(dst_w, (x.target == 0) ? pvp : vp_now[x.target], dst_pm);
                    } else {
                        std::memcpy(dst_pm, dst_m, 64);
                    }
                }
            }
            D3D12_GPU_VIRTUAL_ADDRESS aaa_xva;
            std::memcpy(upload(aaa_xm.size() * 4u, 64, &aaa_xva), aaa_xm.data(), aaa_xm.size() * 4u);

            // Compute exact viewport-folded curr_vp & inv_vp for 100% bit-exact depth->world reconstruction (handles N64 negative vp_y!)
            float svp[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
            {
                const int lim = std::min<int>(f.last_3d_draw + 1, int(f.draws.size()));
                for (int di = 0; di < lim; ++di) {
                    const Draw& d = f.draws[size_t(di)];
                    if (d.count && d.target == 0 && d.cb.mat[0] >= 0.5f && std::fabs(d.cb.vp[0]) > 0.1f && std::fabs(d.cb.vp[1]) > 0.1f) {
                        std::memcpy(svp, d.cb.vp, 16);
                        break;
                    }
                }
            }
            const float p_clip[16] = {
                svp[0] * cur_xs_, 0.0f,             0.0f, 0.0f,
                0.0f,             svp[1] * cur_ys_, 0.0f, 0.0f,
                0.0f,             0.0f,             0.5f, 0.0f,
                svp[2] * cur_xs_, svp[3] * cur_ys_, 0.5f, 1.0f
            };
            float eff_curr_vp[16], eff_prev_vp[16], inv_vp_mat[16];
            mul4(vp_now[0], p_clip, eff_curr_vp);
            mul4(snap_reset ? vp_now[0] : aaa_prev_vp, p_clip, eff_prev_vp);
            inv4(eff_curr_vp, inv_vp_mat);

            // Build 4096x4096 shadow light matrix
            float light_vp[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
            const bool shadows_on = env_shadows && b_aaa_sh_vs && aaa_shadow.res && build_light_vp(f, xm, light_vp);

            // Pack AaaSceneCB (108 floats = 432 bytes)
            float asc[108] = {};
            asc[0]  = eye_now[0]; asc[1]  = eye_now[1]; asc[2]  = eye_now[2]; asc[3]  = f.in_match ? 1.0f : 0.0f;
            asc[4]  = f.ent_light[0]; asc[5] = f.ent_light[1]; asc[6] = f.ent_light[2]; asc[7] = f.lighting.shadow_dark;
            asc[8]  = f.is_backstage ? 1.0f : 0.0f; asc[9] = shadows_on ? 1.0f : 0.0f; asc[10] = (f.lighting.shadow_soft * 1.45f) / float(AAA_SHADOW_SZ); asc[11] = f.lighting.spot_inner;
            asc[12] = f.lighting.key_color[0]; asc[13] = f.lighting.key_color[1]; asc[14] = f.lighting.key_color[2]; asc[15] = f.lighting.spot_outer;
            asc[16] = f.lighting.fill_color[0]; asc[17] = f.lighting.fill_color[1]; asc[18] = f.lighting.fill_color[2]; asc[19] = f.lighting.haze_strength;
            asc[20] = f.lighting.haze_color[0]; asc[21] = f.lighting.haze_color[1]; asc[22] = f.lighting.haze_color[2]; asc[23] = f.lighting.key_dir[0];
            asc[24] = f.lighting.key_dir[1]; asc[25] = f.lighting.key_dir[2]; asc[26] = float(fidx & 255u); asc[27] = snap_reset ? 1.0f : 0.0f;
            asc[28] = f.tron_bounce[0]; asc[29] = f.tron_bounce[1]; asc[30] = f.tron_bounce[2]; asc[31] = f.tron_bounce[3];
            asc[32] = f.tron_pos[0]; asc[33] = f.tron_pos[1]; asc[34] = f.tron_pos[2]; asc[35] = f.sweat_level;
            std::memcpy(asc + 36, light_vp, 64);
            std::memcpy(asc + 52, eff_curr_vp, 64);
            std::memcpy(asc + 68, eff_prev_vp, 64);
            std::memcpy(asc + 84, inv_vp_mat, 64);
            asc[100] = vx / float(W_); asc[101] = vy / float(H_); asc[102] = vw / float(W_); asc[103] = vh / float(H_);
            asc[104] = f.lighting.stage_accent[0]; asc[105] = f.lighting.stage_accent[1]; asc[106] = f.lighting.stage_accent[2]; asc[107] = f.lighting.bounce_strength;
            D3D12_GPU_VIRTUAL_ADDRESS asc_va;
            std::memcpy(upload(sizeof asc, 256, &asc_va), asc, sizeof asc);

            // PASS 0: Dynamic Arena HDRI Environment Map + 5-mip GGX Prefilter (refresh every 4 frames or on init)
            if (!aaa_ibl_valid || (fidx & 3u) == 0u) {
                cl->SetGraphicsRootSignature(rs_aaa_ibl);
                cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                float icb[20] = {
                    f.lighting.key_color[0] * std::max(f.ent_light[0], 0.25f), f.lighting.key_color[1] * std::max(f.ent_light[1], 0.25f), f.lighting.key_color[2] * std::max(f.ent_light[2], 0.25f), f.is_backstage ? 2.0f : (f.in_match ? 1.0f : 0.0f),
                    f.lighting.fill_color[0], f.lighting.fill_color[1], f.lighting.fill_color[2], 0.0f,
                    f.is_backstage ? f.lighting.fill_color[0] : (f.tron_bounce[0] * f.tron_bounce[3] + f.lighting.stage_accent[0] * 0.45f),
                    f.is_backstage ? f.lighting.fill_color[1] : (f.tron_bounce[1] * f.tron_bounce[3] + f.lighting.stage_accent[1] * 0.45f),
                    f.is_backstage ? f.lighting.fill_color[2] : (f.tron_bounce[2] * f.tron_bounce[3] + f.lighting.stage_accent[2] * 0.45f),
                    f.is_backstage ? 0.0f : std::max(f.tron_bounce[3], f.lighting.bounce_strength),
                    f.lighting.key_dir[0], f.lighting.key_dir[1], f.lighting.key_dir[2], 0.0f,
                    f.lighting.haze_color[0], f.lighting.haze_color[1], f.lighting.haze_color[2], 24.0f
                };
                if (ID3D12PipelineState* p_env = aaa_ibl_pipe(false)) {
                    barrier_sub(aaa_ibl.res, 0, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
                    auto r = cpu_of(heap_aaa_rtv, inc_rtv, 0);
                    cl->OMSetRenderTargets(1, &r, FALSE, nullptr);
                    D3D12_VIEWPORT ivp{ 0, 0, float(AAA_IBL_W), float(AAA_IBL_H), 0, 1 };
                    D3D12_RECT irc{ 0, 0, AAA_IBL_W, AAA_IBL_H };
                    cl->RSSetViewports(1, &ivp); cl->RSSetScissorRects(1, &irc);
                    cl->SetPipelineState(p_env);
                    D3D12_GPU_VIRTUAL_ADDRESS iva; std::memcpy(upload(sizeof icb, 256, &iva), icb, sizeof icb);
                    cl->SetGraphicsRootConstantBufferView(0, iva);
                    cl->SetGraphicsRootDescriptorTable(1, gpu_of(heap_srv, inc_srv, white.srv));
                    cl->DrawInstanced(3, 1, 0, 0);
                    barrier_sub(aaa_ibl.res, 0, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                }
                if (ID3D12PipelineState* p_pref = aaa_ibl_pipe(true)) {
                    cl->SetPipelineState(p_pref);
                    static const float kMipRgh[4] = { 0.22f, 0.48f, 0.76f, 0.96f };
                    for (UINT m = 1; m < AAA_IBL_MIPS; ++m) {
                        const int mw = std::max(1, AAA_IBL_W >> m), mh = std::max(1, AAA_IBL_H >> m);
                        barrier_sub(aaa_ibl.res, m, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
                        auto r = cpu_of(heap_aaa_rtv, inc_rtv, m);
                        cl->OMSetRenderTargets(1, &r, FALSE, nullptr);
                        D3D12_VIEWPORT ivp{ 0, 0, float(mw), float(mh), 0, 1 };
                        D3D12_RECT irc{ 0, 0, mw, mh };
                        cl->RSSetViewports(1, &ivp); cl->RSSetScissorRects(1, &irc);
                        icb[7] = kMipRgh[m - 1]; icb[15] = 0.0f;
                        D3D12_GPU_VIRTUAL_ADDRESS iva; std::memcpy(upload(sizeof icb, 256, &iva), icb, sizeof icb);
                        cl->SetGraphicsRootConstantBufferView(0, iva);
                        cl->SetGraphicsRootDescriptorTable(1, gpu_of(heap_srv, inc_srv, aaa_ibl_mip_srv[m - 1]));
                        cl->DrawInstanced(3, 1, 0, 0);
                        barrier_sub(aaa_ibl.res, m, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                    }
                }
                aaa_ibl_valid = true;
            }

            // Bind AAA Scene root signature & geometry buffers
            cl->SetGraphicsRootSignature(rs_aaa_scene);
            const float aaa_bl[8] = { k, cur_xs_, cur_ys_, prev_b_val, jit_ndc_x, jit_ndc_y, 1.0f / float(W_), 1.0f / float(H_) };
            cl->SetGraphicsRoot32BitConstants(0, 8, aaa_bl, 0);
            cl->SetGraphicsRootShaderResourceView(2, aaa_xva);
            cl->SetGraphicsRootConstantBufferView(5, asc_va);
            cl->IASetVertexBuffers(0, 1, &vbv);
            if (inst_vb && !f.crowd_insts.empty()) {
                D3D12_VERTEX_BUFFER_VIEW ivbv{ inst_vb->GetGPUVirtualAddress(), UINT(f.crowd_insts.size() * sizeof(CrowdInst)), UINT(sizeof(CrowdInst)) };
                cl->IASetVertexBuffers(1, 1, &ivbv);
            }
            cl->IASetIndexBuffer(&ibv);
            cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            // PASS 1: 4096x4096 Shadow Map Pass
            if (shadows_on) {
                barrier(aaa_shadow.res, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
                auto sds = cpu_of(heap_aaa_dsv, inc_dsv, 1);
                cl->OMSetRenderTargets(0, nullptr, FALSE, &sds);
                cl->ClearDepthStencilView(sds, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
                D3D12_VIEWPORT svp{ 0, 0, float(AAA_SHADOW_SZ), float(AAA_SHADOW_SZ), 0, 1 };
                D3D12_RECT src{ 0, 0, AAA_SHADOW_SZ, AAA_SHADOW_SZ };
                cl->RSSetViewports(1, &svp); cl->RSSetScissorRects(1, &src);
                ID3D12PipelineState* last_sp = nullptr;
                const int lim = std::min<int>(f.last_3d_draw + 1, int(f.draws.size()));
                for (int di = 0; di < lim; ++di) {
                    const Draw& d = f.draws[size_t(di)];
                    if (!d.count || d.target != 0) continue;
                    const int kind = int(d.cb.mat[0] + 0.5f);
                    if (kind != 1 && kind != 4 && kind != 6) continue;
                    const bool alpha_cut = d.cb.zx[0] > 0.05f;
                    ID3D12PipelineState* sp = aaa_shadow_pipe(d.cull, alpha_cut);
                    if (!sp) continue;
                    if (sp != last_sp) { cl->SetPipelineState(sp); last_sp = sp; }
                    if (alpha_cut) {
                        D3D12_GPU_VIRTUAL_ADDRESS va; std::memcpy(upload(sizeof(DrawCB), 256, &va), &d.cb, sizeof d.cb);
                        cl->SetGraphicsRootConstantBufferView(1, va);
                        u32 sv = white.srv;
                        if (d.tex >= 0 && d.tex < int(srvs.size()) && srvs[d.tex].res) sv = srvs[d.tex].srv;
                        cl->SetGraphicsRootDescriptorTable(3, gpu_of(heap_srv, inc_srv, sv));
                        cl->SetGraphicsRootDescriptorTable(4, gpu_of(heap_smp, inc_smp, (d.point ? 9u : 0u) + (d.cms == 1 ? 1u : d.cms >= 2 ? 2u : 0u) * 3u + (d.cmt == 1 ? 1u : d.cmt >= 2 ? 2u : 0u)));
                    }
                    cl->DrawIndexedInstanced(d.count, 1, d.start, 0, 0);
                }
                barrier(aaa_shadow.res, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
            pmark(3);

            // PASS 2: Main 3D 4x MSAA MRT Pass (HDR + Normal/Rough + Mat + Velocity + MSAA Depth)
            cl->SetGraphicsRootDescriptorTable(6, gpu_of(heap_srv, inc_srv, aaa_shadow.srv));
            cl->SetGraphicsRootDescriptorTable(7, gpu_of(heap_srv, inc_srv, aaa_ibl.srv));
            barrier(aaa_ds_ms.res, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
            {
                D3D12_CPU_DESCRIPTOR_HANDLE rts[4] = {
                    cpu_of(heap_aaa_rtv, inc_rtv, 5), cpu_of(heap_aaa_rtv, inc_rtv, 6),
                    cpu_of(heap_aaa_rtv, inc_rtv, 7), cpu_of(heap_aaa_rtv, inc_rtv, 8)
                };
                auto ds = cpu_of(heap_aaa_dsv, inc_dsv, 0);
                static const float NRM0[4] = { 0, 1, 0, 0.9f };
                cl->OMSetRenderTargets(4, rts, FALSE, &ds);
                cl->ClearRenderTargetView(rts[0], NOTHING, 0, nullptr);
                cl->ClearRenderTargetView(rts[1], NRM0, 0, nullptr);
                cl->ClearRenderTargetView(rts[2], NOTHING, 0, nullptr);
                cl->ClearRenderTargetView(rts[3], NOTHING, 0, nullptr);
                cl->ClearDepthStencilView(ds, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
            }
            cl->RSSetViewports(1, &vp);
            draw_range_aaa(f, 0, f.last_3d_draw + 1, vx, vy, vw, vh);
            if (trow && tq_n_) { cl->ResolveQueryData(tq_heap, D3D12_QUERY_TYPE_OCCLUSION, tq_base_, tq_n_, tq_read, UINT64(tq_base_) * 8u); trow->qbase = tq_base_; trow->qn = tq_n_; }
            tq_on_ = false;
            // Hardware MSAA resolve for all 4 color MRTs -> 1x SRVs
            auto resolve_rt = [&](ID3D12Resource* src_ms, ID3D12Resource* dst_1x, DXGI_FORMAT fmt) {
                barrier(src_ms, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
                barrier(dst_1x, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RESOLVE_DEST);
                cl->ResolveSubresource(dst_1x, 0, src_ms, 0, fmt);
                barrier(dst_1x, D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                barrier(src_ms, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            };
            resolve_rt(aaa_hdr_ms,      aaa_hdr.res,      HDR_FMT);
            resolve_rt(aaa_gbuf_nrm_ms, aaa_gbuf_nrm.res, HDR_FMT);
            resolve_rt(aaa_gbuf_mat_ms, aaa_gbuf_mat.res, DXGI_FORMAT_R8G8B8A8_UNORM);
            resolve_rt(aaa_vel_ms,      aaa_vel.res,      DXGI_FORMAT_R16G16_FLOAT);
            barrier(aaa_ds_ms.res, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            pmark(4);

            // Switch to AAA Post Root Signature for Passes 2B..8
            cl->SetGraphicsRootSignature(rs_aaa_post);
            cl->SetGraphicsRootConstantBufferView(1, asc_va);
            cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            const float msaa_f = float(msaa_count());
            auto run_post = [&](int kind, DXGI_FORMAT fmt, bool additive, ID3D12Resource* dst_res, UINT dst_rtv, int dw, int dh,
                                const float p0[4], const float p1[4], u32 s0, u32 s1 = 0, u32 s2 = 0, u32 s3 = 0, u32 s4 = 0, u32 s5 = 0, u32 s6 = 0) {
                ID3D12PipelineState* ps = aaa_post_pipe(kind, fmt, additive);
                if (!ps) return;
                if (dst_res) barrier(dst_res, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
                auto r = cpu_of(heap_aaa_rtv, inc_rtv, dst_rtv);
                cl->OMSetRenderTargets(1, &r, FALSE, nullptr);
                D3D12_VIEWPORT pv{ 0, 0, float(dw), float(dh), 0, 1 };
                D3D12_RECT pr{ 0, 0, dw, dh };
                cl->RSSetViewports(1, &pv); cl->RSSetScissorRects(1, &pr);
                cl->SetPipelineState(ps);
                float pcb[16] = {
                    p0[0], p0[1], p0[2], p0[3],
                    p1[0], p1[1], p1[2], p1[3],
                    1.0f / float(W_), 1.0f / float(H_), float(W_), float(H_),
                    float(fidx & 255u), snap_reset ? 1.0f : 0.0f, msaa_f, 0.0f
                };
                D3D12_GPU_VIRTUAL_ADDRESS pva; std::memcpy(upload(sizeof pcb, 256, &pva), pcb, sizeof pcb);
                cl->SetGraphicsRootConstantBufferView(0, pva);
                u32 srvs7[7] = { s0 ? s0 : white.srv, s1 ? s1 : white.srv, s2 ? s2 : white.srv, s3 ? s3 : white.srv, s4 ? s4 : white.srv, s5 ? s5 : white.srv, s6 ? s6 : white.srv };
                for (UINT ti = 0; ti < 7; ++ti) cl->SetGraphicsRootDescriptorTable(2 + ti, gpu_of(heap_srv, inc_srv, srvs7[ti]));
                cl->SetGraphicsRootDescriptorTable(9, gpu_of(heap_srv, inc_srv, aaa_ds_ms.srv));
                cl->DrawInstanced(3, 1, 0, 0);
                if (dst_res) barrier(dst_res, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            };
            const float z4[4] = { 0, 0, 0, 0 };

            // PASS 2B: Resolve MSAA Hardware Depth -> 1x aaa_ds_1x (R32_FLOAT)
            run_post(5, DXGI_FORMAT_R32_FLOAT, false, aaa_ds_1x.res, 14, W_, H_, z4, z4, 0);

            // PASS 3: Half-Res GTAO -> Bilateral Depth-Aware Blur H & V
            run_post(0, DXGI_FORMAT_R8G8_UNORM, false, aaa_ao_a.res, 9, aaa_hw_, aaa_hh_, z4, z4, aaa_ds_1x.srv, aaa_gbuf_nrm.srv, aaa_hdr.srv);
            { const float sh[4] = { 1.0f / float(aaa_hw_), 0.0f, 0, 0 };
              run_post(1, DXGI_FORMAT_R8G8_UNORM, false, aaa_ao_b.res, 10, aaa_hw_, aaa_hh_, sh, z4, aaa_ao_a.srv, aaa_ds_1x.srv);
              const float sv_[4] = { 0.0f, 1.0f / float(aaa_hh_), 0, 0 };
              run_post(1, DXGI_FORMAT_R8G8_UNORM, false, aaa_ao_a.res, 9,  aaa_hw_, aaa_hh_, sv_, z4, aaa_ao_b.srv, aaa_ds_1x.srv); }

            // PASS 4: Half-Res Screen-Space Reflections (SSR) -> Roughness-Aware Bilateral Blur H & V
            run_post(2, HDR_FMT, false, aaa_ssr_a.res, 11, aaa_hw_, aaa_hh_, z4, z4, aaa_hdr.srv, aaa_ds_1x.srv, aaa_gbuf_nrm.srv, aaa_gbuf_mat.srv);
            { const float sh[4] = { 1.0f / float(aaa_hw_), 0.0f, 0, 0 };
              run_post(3, HDR_FMT, false, aaa_ssr_b.res, 12, aaa_hw_, aaa_hh_, sh, z4, aaa_ssr_a.srv, aaa_ds_1x.srv, aaa_gbuf_nrm.srv);
              const float sv_[4] = { 0.0f, 1.0f / float(aaa_hh_), 0, 0 };
              run_post(3, HDR_FMT, false, aaa_ssr_a.res, 11, aaa_hw_, aaa_hh_, sv_, z4, aaa_ssr_b.srv, aaa_ds_1x.srv, aaa_gbuf_nrm.srv); }

            // PASS 5: Composite (Multi-Bounce GTAO + Arena SSR/IBL + Upper-Air Volumetric Shafts + Aerial Haze)
            run_post(4, HDR_FMT, false, aaa_comp.res, 13, W_, H_, z4, z4,
                     aaa_hdr.srv, aaa_ds_1x.srv, aaa_gbuf_nrm.srv, aaa_gbuf_mat.srv, aaa_ao_a.srv, aaa_ssr_a.srv, aaa_ibl.srv);
            pmark(5);

            // PASS 6: High-Velocity Depth-Aware Impact Motion Blur (zero blur below 4 px/frame!)
            run_post(6, HDR_FMT, false, aaa_mblur.res, 16, W_, H_, z4, z4,
                     aaa_comp.srv, aaa_vel.srv, aaa_ds_1x.srv);

            // PASS 7: 5-Mip Dual-Filter Karis HDR Bloom Downsample -> Additive Tent Upsample
            {
                const float bd0[4] = { 1.0f / float(W_), 1.0f / float(H_), std::min(f.lighting.bloom_thresh, 0.92f), 0.42f };
                run_post(7, HDR_FMT, false, aaa_bloom[0].res, 17, aaa_bw_[0], aaa_bh_[0], bd0, z4, aaa_mblur.srv);
                for (int m = 1; m < 5; ++m) {
                    const float bdm[4] = { 1.0f / float(aaa_bw_[m - 1]), 1.0f / float(aaa_bh_[m - 1]), 0.0f, 0.0f };
                    run_post(7, HDR_FMT, false, aaa_bloom[m].res, UINT(17 + m), aaa_bw_[m], aaa_bh_[m], bdm, z4, aaa_bloom[m - 1].srv);
                }
                for (int m = 4; m >= 1; --m) {
                    const float bum[4] = { 1.15f / float(aaa_bw_[m]), 1.15f / float(aaa_bh_[m]), 0.72f, 0.0f };
                    run_post(8, HDR_FMT, true, aaa_bloom[m - 1].res, UINT(17 + m - 1), aaa_bw_[m - 1], aaa_bh_[m - 1], bum, z4, aaa_bloom[m].srv);
                }
            }
            pmark(6);

            // PASS 8: Toe-Preserving Cinematic Filmic Tone Mapping -> back (!post) or scene_tex (post)
            D3D12_VIEWPORT fv{ 0, 0, float(W_), float(H_), 0, 1 };
            D3D12_RECT fr_{ 0, 0, W_, H_ };
            cl->RSSetViewports(1, &fv); cl->RSSetScissorRects(1, &fr_);
            if (!post) {
                barrier(back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
                back_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
                auto r = cpu_of(heap_rtv, inc_rtv, 3 + bb_idx); cl->OMSetRenderTargets(1, &r, FALSE, nullptr);
            } else {
                barrier(scene_tex.res, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
                auto r = cpu_of(heap_rtv, inc_rtv, 7 + FRAMES); cl->OMSetRenderTargets(1, &r, FALSE, nullptr);
            }
            if (ID3D12PipelineState* tp_ = aaa_post_pipe(9, PIC, false)) {
                cl->SetPipelineState(tp_);
                // Enhanced-calibrated exposure (1.0x), lush 5-mip broadcast bloom, refined saturation, subtle 0.06 lens vignette
                const float tpcb[16] = {
                    f.lighting.exposure, std::clamp(f.lighting.bloom_strength * 0.72f, 0.14f, 0.24f), f.lighting.saturation * 1.05f, 0.06f,
                    0, 0, 0, 0,
                    1.0f / float(W_), 1.0f / float(H_), float(W_), float(H_),
                    float(fidx & 255u), snap_reset ? 1.0f : 0.0f, msaa_f, 0.0f
                };
                D3D12_GPU_VIRTUAL_ADDRESS tva; std::memcpy(upload(sizeof tpcb, 256, &tva), tpcb, sizeof tpcb);
                cl->SetGraphicsRootConstantBufferView(0, tva);
                cl->SetGraphicsRootDescriptorTable(2, gpu_of(heap_srv, inc_srv, aaa_mblur.srv));
                cl->SetGraphicsRootDescriptorTable(3, gpu_of(heap_srv, inc_srv, aaa_bloom[0].srv));
                for (UINT ti = 2; ti < 7; ++ti) cl->SetGraphicsRootDescriptorTable(2 + ti, gpu_of(heap_srv, inc_srv, white.srv));
                cl->SetGraphicsRootDescriptorTable(9, gpu_of(heap_srv, inc_srv, aaa_ds_ms.srv));
                cl->DrawInstanced(3, 1, 0, 0);
            }
            pmark(7);

            // Restore Classic/Enhanced root signature for crisp post-tonemap 2D HUD / pause / F2 Options & optional CRT/HDR10 post!
            cl->SetGraphicsRootSignature(root);
            if (f.last_3d_draw + 1 < int(f.draws.size())) {
                cl->RSSetViewports(1, &vp);
                cl->SetGraphicsRoot32BitConstants(0, 4, b2, 0);
                cl->SetGraphicsRootShaderResourceView(2, xva);
                cl->IASetVertexBuffers(0, 1, &vbv); cl->IASetIndexBuffer(&ibv); cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                draw_range(f, 0, f.last_3d_draw + 1, int(f.draws.size()), vx, vy, vw, vh, 2);
            }
            pmark(8);
            if (post) {
                barrier(scene_tex.res, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                barrier(back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
                back_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
                if (ID3D12PipelineState* pp = post_pipe()) {
                    auto r = cpu_of(heap_rtv, inc_rtv, 3 + bb_idx); cl->OMSetRenderTargets(1, &r, FALSE, nullptr);
                    cl->RSSetViewports(1, &fv); cl->RSSetScissorRects(1, &fr_);
                    cl->SetPipelineState(pp);
                    const float pc[12] = { vx / W_, vy / H_, vw / W_, vh / H_, float(W_), float(H_), 0, 0, float(crt_now), hdr_on ? 1.0f : 0.0f, 200.0f / 10000.0f, 0 };
                    D3D12_GPU_VIRTUAL_ADDRESS pva; std::memcpy(upload(sizeof pc, 256, &pva), pc, sizeof pc);
                    cl->SetGraphicsRootConstantBufferView(1, pva);
                    cl->SetGraphicsRootDescriptorTable(3, gpu_of(heap_srv, inc_srv, scene_tex.srv));
                    cl->SetGraphicsRootDescriptorTable(4, gpu_of(heap_smp, inc_smp, 8u));
                    cl->DrawInstanced(3, 1, 0, 0);
                }
            }
            // Save previous-frame VP & interpolation state for next frame's exact motion vectors
            std::memcpy(aaa_prev_vp, vp_now[0], 64);
            aaa_prev_serial = f.serial;
            aaa_prev_k = k;
            aaa_prev_valid = true;
        } else if (ensure_classic_target()) {
            pmark(3);
            { auto r = cpu_of(heap_rtv, inc_rtv, 0); auto ds = cpu_of(heap_dsv, inc_dsv, 0); cl->OMSetRenderTargets(1, &r, FALSE, &ds); cl->ClearRenderTargetView(r, BLACK, 0, nullptr); cl->ClearDepthStencilView(ds, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr); }
            cl->RSSetViewports(1, &vp);
            cl->SetGraphicsRoot32BitConstants(0, 4, b2, 0);
            draw_all(f, 0, vx, vy, vw, vh);
            pmark(4);
            if (trow && tq_n_) { cl->ResolveQueryData(tq_heap, D3D12_QUERY_TYPE_OCCLUSION, tq_base_, tq_n_, tq_read, UINT64(tq_base_) * 8u); trow->qbase = tq_base_; trow->qn = tq_n_; }
            tq_on_ = false;
            // its four samples a pixel made one, onto the screen's picture
            barrier(main_rt, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
            if (!post) {
                barrier(back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RESOLVE_DEST); back_state = D3D12_RESOURCE_STATE_RESOLVE_DEST;
                cl->ResolveSubresource(back, 0, main_rt, 0, PIC);
            } else if (ID3D12PipelineState* pp = post_pipe()) {
                // to a picture of its own, and from there through the last step
                barrier(scene_tex.res, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RESOLVE_DEST);
                cl->ResolveSubresource(scene_tex.res, 0, main_rt, 0, PIC);
                barrier(scene_tex.res, D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                barrier(back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET); back_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
                auto r = cpu_of(heap_rtv, inc_rtv, 3 + bb_idx); cl->OMSetRenderTargets(1, &r, FALSE, nullptr);
                D3D12_VIEWPORT fv{ 0, 0, float(W_), float(H_), 0, 1 }; cl->RSSetViewports(1, &fv);
                D3D12_RECT fr_{ 0, 0, W_, H_ }; cl->RSSetScissorRects(1, &fr_);
                cl->SetPipelineState(pp);
                const float pc[12] = { vx / W_, vy / H_, vw / W_, vh / H_, float(W_), float(H_), 0, 0, float(crt_now), hdr_on ? 1.0f : 0.0f, 200.0f / 10000.0f, 0 };   // (white at 200 nits)
                D3D12_GPU_VIRTUAL_ADDRESS pva; std::memcpy(upload(sizeof pc, 256, &pva), pc, sizeof pc);
                cl->SetGraphicsRootConstantBufferView(1, pva);
                cl->SetGraphicsRootDescriptorTable(3, gpu_of(heap_srv, inc_srv, scene_tex.srv));
                cl->SetGraphicsRootDescriptorTable(4, gpu_of(heap_smp, inc_smp, 8u));      // (smooth, clamped)
                cl->DrawInstanced(3, 1, 0, 0);
            } else { barrier(back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET); back_state = D3D12_RESOURCE_STATE_RENDER_TARGET; }
            barrier(main_rt, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            pmark(5); pmark(6); pmark(7); pmark(8);
        } else {
            barrier(back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
            back_state = D3D12_RESOURCE_STATE_RENDER_TARGET;
        }
        LARGE_INTEGER c; QueryPerformanceCounter(&c);
        const double el = double(c.QuadPart - t0.QuadPart) / fq.QuadPart;
        // a picture to keep (QA): copied out of the screen's picture
        const bool tshot = trow && (tron_code == 2 || tron_code == 3) && trow->scr_tris && !hdr_on && trace_shot_wanted();     // [visual 2026-11-19] (the trace: a black Titantron kept)
        if (asked.empty()) asked = take_requested_shot();
        if (shot_ask && asked.empty() && el >= next_ask) { next_ask = el + 0.05; asked = take_shot_ask(shot_ask); }     // [qaquiet 2026-12-01]
        const bool ask_shot = !tshot && !asked.empty() && !hdr_on && !f.draws.empty();      // (the test's: this picture, at its path)
        const bool want_shot = tshot || ask_shot || (shots && !hdr_on && !f.draws.empty() && (qa_draw ? got && qa_shot_screen_wanted() : (el > next_shot || burst_left > 0)));
        if (qa_vrec_on && !qa_vrec.finished && el > qa_vrec.stop_sec + 0.25) {
            qa_vrec.finish();
            qa_vrec_on = false;
        }
        const bool want_vrec = qa_vrec_on && !hdr_on && !f.draws.empty() && el >= qa_vrec.after_sec && el <= qa_vrec.stop_sec;
        ID3D12Resource* rb = nullptr; D3D12_PLACED_SUBRESOURCE_FOOTPRINT rfp{};
        if (want_shot || want_vrec) {
            D3D12_RESOURCE_DESC bd; back->GetDesc(&bd);
            barrier(back, back_state, D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION sl{}; sl.pResource = back; sl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            if (want_shot) {
                UINT64 total = 0; dev->GetCopyableFootprints(&bd, 0, 1, 0, &rfp, nullptr, nullptr, &total);
                rb = make_buffer(total, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
                D3D12_TEXTURE_COPY_LOCATION dl{}; dl.pResource = rb; dl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dl.PlacedFootprint = rfp;
                cl->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);
            }
            if (want_vrec) {
                const int vsl = int(fr - frs);
                UINT64 total = 0; dev->GetCopyableFootprints(&bd, 0, 1, 0, &qa_vrec.fp[vsl], nullptr, nullptr, &total);
                if (!qa_vrec.rb[vsl] || qa_vrec.rb_cap[vsl] < total) {
                    if (qa_vrec.rb[vsl]) release_later(qa_vrec.rb[vsl]);
                    qa_vrec.rb[vsl] = make_buffer(total, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
                    qa_vrec.rb_cap[vsl] = total;
                }
                D3D12_TEXTURE_COPY_LOCATION dl{}; dl.pResource = qa_vrec.rb[vsl]; dl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dl.PlacedFootprint = qa_vrec.fp[vsl];
                cl->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);
                qa_vrec.armed[vsl] = true;
                qa_vrec.el[vsl] = el;
                qa_vrec.aud[vsl] = g_qa_audio_record_frames.load(std::memory_order_relaxed);
            }
            barrier(back, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT);
        } else if (trow && (env_int("WCW_VIEW_TRACE_SHADOWSHOTS", 0) > 0 || getenv("WCW_VIEW_TRACE_WINDOW"))) {     // [visual 2026-11-19] (the trace's shadow shots: this picture kept until its samples are known)
            const int sl = int(fr - frs);
            D3D12_RESOURCE_DESC bd; back->GetDesc(&bd); UINT64 total = 0; dev->GetCopyableFootprints(&bd, 0, 1, 0, &sh_fp_[sl], nullptr, nullptr, &total);
            UINT64 have_w = 0; if (sh_rb_[sl]) { D3D12_RESOURCE_DESC rd; sh_rb_[sl]->GetDesc(&rd); have_w = rd.Width; }
            if (!sh_rb_[sl] || have_w < total) { if (sh_rb_[sl]) release_later(sh_rb_[sl]); sh_rb_[sl] = make_buffer(total, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST); }
            barrier(back, back_state, D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION sl_{}; sl_.pResource = back; sl_.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            D3D12_TEXTURE_COPY_LOCATION dl{}; dl.pResource = sh_rb_[sl]; dl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dl.PlacedFootprint = sh_fp_[sl];
            cl->CopyTextureRegion(&dl, 0, 0, 0, &sl_, nullptr);
            barrier(back, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT);
            sh_copied_[sl] = true;
        } else barrier(back, back_state, D3D12_RESOURCE_STATE_PRESENT);
        if (trow) { LARGE_INTEGER rq; QueryPerformanceCounter(&rq); trow->t_rec = trace_ms(uint64_t(rq.QuadPart)); }     // [visual 2026-11-19]
        if (prof_on && prof_heap && prof_read) {
            pmark(9);
            cl->ResolveQueryData(prof_heap, D3D12_QUERY_TYPE_TIMESTAMP, pbase, 10, prof_read, UINT64(pbase) * 8u);
            prof_armed[pslot] = true;
        }
        cl->Close(); { ID3D12CommandList* l = cl; queue->ExecuteCommandLists(1, &l); }
        QueryPerformanceCounter(&c);
        sum_ms += double(c.QuadPart - a.QuadPart) * 1000.0 / fq.QuadPart; pictures++;
        const HRESULT phr = sc->Present(vsync ? 1 : 0, (!vsync && tearing) ? DXGI_PRESENT_ALLOW_TEARING : 0);
        if (qa_vrec_on && (phr == DXGI_STATUS_OCCLUDED || !vsync)) {
            static HANDLE vrec_timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
            static int64_t vrec_next = 0;
            const int64_t step = fq.QuadPart / 60;
            LARGE_INTEGER now_q; QueryPerformanceCounter(&now_q);
            if (vrec_next == 0 || now_q.QuadPart - vrec_next > step * 4) vrec_next = now_q.QuadPart + step;
            else vrec_next += step;
            while (now_q.QuadPart < vrec_next) {
                const int64_t rem_ticks = vrec_next - now_q.QuadPart;
                const int64_t rem_100ns = (rem_ticks * 10000000LL) / fq.QuadPart;
                if (vrec_timer && rem_100ns > 15000LL) {
                    LARGE_INTEGER due; due.QuadPart = -(rem_100ns - 10000LL);
                    SetWaitableTimer(vrec_timer, &due, 0, nullptr, nullptr, FALSE);
                    WaitForSingleObject(vrec_timer, 30);
                } else {
                    SwitchToThread();
                }
                QueryPerformanceCounter(&now_q);
            }
        } else if (phr == DXGI_STATUS_OCCLUDED) Sleep(16);
        else if (FAILED(phr)) { log_debug(); device_lost(phr); }
        if (trow) { LARGE_INTEGER pq; QueryPerformanceCounter(&pq); trow->t_present = trace_ms(uint64_t(pq.QuadPart)); }
        queue->Signal(fence, ++fence_val); fr->done = fence_val;
        log_debug();
        if (el > log_at && pictures) {
            size_t live = 0; for (const Tex& t : srvs) if (t.res) live++;
            PROCESS_MEMORY_COUNTERS pm{}; pm.cb = sizeof pm; K32GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm);
            fprintf(stderr, "[view] %.1f pictures a second from %.1f game updates a second, %.2f ms of work a picture, %zu triangles, %zu points, %zu matrices (%llu matched, %llu world, %llu direct so far), %zu textures live of %zu made, %.0f MB; %llu cuts, %llu cameras lost, the camera's biggest smooth move %.1f, turn %.1f; worst matrix put back %.6f\n",
                pictures / 5.0, updates / 5.0, sum_ms / pictures, f.idx.size() / 3, f.v.size(), f.xf.size(), (unsigned long long)xf_matched_.load(), (unsigned long long)xf_world_.load(), (unsigned long long)xf_direct_.load(), live, srvs.size(), pm.WorkingSetSize / 1048576.0, (unsigned long long)cuts_.load(), (unsigned long long)cam_lost_.load(), worst_move_.load(), worst_turn_.load(), worst_key_.load());
            fprintf(stderr, "[view] the Titantron: %llu changes between its live picture and the video in memory\n", (unsigned long long)tron_switches_);
            fprintf(stderr, "[view] depth (WCW_NATIVE_DEPTH %d): draws without %llu, solid %llu, see-through %llu (made: pulled %llu, not pulled -- another projection %llu)\n", world_depth_on(),
                    (unsigned long long)depth_draws_[0].exchange(0), (unsigned long long)depth_draws_[1].exchange(0), (unsigned long long)depth_draws_[3].exchange(0), (unsigned long long)see_pulled_.exchange(0), (unsigned long long)see_kept_.exchange(0));
            fprintf(stderr, "[view] Smooth Motion: updates %.1f ms apart on average, %.2f ms off it (rms), %llu late (25%% or more); %llu of %llu pictures held waiting for an update\n",
                    update_time * 1000.0, jitter_n_ ? std::sqrt(jitter_sum_ / double(jitter_n_)) * 1000.0 : 0.0, (unsigned long long)late_updates_, (unsigned long long)held_pictures_, (unsigned long long)pictures_seen_);
            { const uint64_t n = read_n_.exchange(0), ns = read_ns_.exchange(0);
              if (updates) fprintf(stderr, "[read] %.3f ms an update reading the lists (%llu lists)\n", double(ns) / 1e6 / updates, (unsigned long long)n); }
            if (pic_graphics.load() != 0 && getenv("WCW_NATIVE_D3DDEBUG")) {
                fprintf(stderr, "[view] enhanced: casters=%d k1=%d k2=%d k5=%d k6=%d center=(%.1f,%.1f,%.1f) R=%.1f\n",
                        dbg_casters_, dbg_k1_, dbg_k2_, dbg_k5_, dbg_k6_, dbg_cx_, dbg_cy_, dbg_cz_, dbg_R_);
            }
            if (prof_on && prof_frames > 0) {
                const double n = double(prof_frames);
                fprintf(stderr, "[profile %dx%d gfx=%d] GPU total=%.2fms (up=%.2f crowd_tron=%.2f shadow=%.2f scene3d=%.2f resolve/comp=%.2f bloom=%.2f tonemap=%.2f 2d=%.2f post=%.2f) | CPU wait_fence=%.2fms | draws=%zu insts=%zu\n",
                        W_, H_, enh_active ? 1 : 0,
                        prof_gpu_sum[9]/n, prof_gpu_sum[0]/n, prof_gpu_sum[1]/n, prof_gpu_sum[2]/n, prof_gpu_sum[3]/n,
                        prof_gpu_sum[4]/n, prof_gpu_sum[5]/n, prof_gpu_sum[6]/n, prof_gpu_sum[7]/n, prof_gpu_sum[8]/n,
                        prof_cpu_sum[0]/double(pictures), f.draws.size(), f.crowd_insts.size());
                std::memset(prof_gpu_sum, 0, sizeof prof_gpu_sum);
                std::memset(prof_cpu_sum, 0, sizeof prof_cpu_sum);
                prof_frames = 0;
            }
            fflush(stderr); log_at = el + 5.0; sum_ms = 0; pictures = 0; updates = 0;
        }
        if (want_shot) {
            if (!tshot && !ask_shot) { if (burst_left > 0) burst_left--; else { burst_left = burst_n; next_shot = el + (getenv("WCW_NATIVE_SHOT_EVERY") ? atof(getenv("WCW_NATIVE_SHOT_EVERY")) : 4.0); } }
            wait_for(fence_val);
            char pth[MAX_PATH];
            if (ask_shot) { snprintf(pth, MAX_PATH, "%s", asked.c_str()); asked.clear(); }     // [qaquiet 2026-12-01] (the test's own name; its timed shot, if due too, comes with the next picture)
            else if (tshot) snprintf(pth, MAX_PATH, "%s.%s_%06llu.bmp", getenv("WCW_VIEW_TRACE"), tron_code == 2 ? "black" : "kept", (unsigned long long)trow->pic);
            else if (qa_draw) { snprintf(pth, MAX_PATH, qa_frame_names ? "%s\\%07.3fs.bmp" : "%s\\%05.1fs.bmp", shots, f.swaps / 30.0); shot_n++; }     // [qa12x 2026-11-17] (named by the game's seconds; [ljmenu10] WCW_QA_SHOT_FRAMES=1: to the thousandth, one name a frame -- with WCW_QA_DRAW_EVERY under 0.1 two frames had the same tenth and the second took the first's name)
            else snprintf(pth, MAX_PATH, "%s\\%04d.bmp", shots, shot_n++);
            void* mp = nullptr;
            if (SUCCEEDED(rb->Map(0, nullptr, &mp))) {
                // ([qaquiet 2026-12-01] a shot the test asked for is written whole under another name, then given its own: the test
                //  reads every .bmp in its folder as the game closes, and one cut off by the game's end stopped its report)
                char part[MAX_PATH + 8]; snprintf(part, sizeof part, "%s.part", pth);
                if (FILE* o = fopen(ask_shot ? part : pth, "wb")) {
                    const int w = int(rfp.Footprint.Width), h = int(rfp.Footprint.Height), sz = 54 + w * h * 3;
                    u8 hdr[54] = { 'B', 'M' }; std::memcpy(hdr + 2, &sz, 4); hdr[10] = 54; hdr[14] = 40; std::memcpy(hdr + 18, &w, 4); std::memcpy(hdr + 22, &h, 4); hdr[26] = 1; hdr[28] = 24;
                    fwrite(hdr, 1, 54, o);
                    std::vector<u8> row((size_t(w) * 3 + 3) & ~size_t(3));
                    for (int y = h - 1; y >= 0; y--) { const u8* q = static_cast<const u8*>(mp) + size_t(y) * rfp.Footprint.RowPitch; for (int x = 0; x < w; x++) { row[size_t(x) * 3] = q[x * 4 + 2]; row[size_t(x) * 3 + 1] = q[x * 4 + 1]; row[size_t(x) * 3 + 2] = q[x * 4]; } fwrite(row.data(), 1, row.size(), o); }
                    fclose(o);
                    if (ask_shot) MoveFileExA(part, pth, MOVEFILE_REPLACE_EXISTING);
                }
                rb->Unmap(0, nullptr);
            }
            if (ask_shot) finish_requested_shot();
            rb->Release();
            if (burst_n) { fprintf(stderr, "[view] shot %d: %.3f of the way, the game's update %s\n", shot_n - 1, k, got ? "new" : "held"); fflush(stderr); }
        }
    }
}

// ---- the backend's doorway (new): what arcade_view.cpp calls ----
void backend_run() { run(); }
// The backend's one-line status: the device's state and how many textures it
// holds.
void backend_status(char* out, size_t size) {
    if (!dev) { snprintf(out, size, "no device"); return; }
    snprintf(out, size, "Direct3D 12, device state %08lX, %zu textures", (unsigned long)dev->GetDeviceRemovedReason(), srvs.size());
}

} // namespace arcade_view
