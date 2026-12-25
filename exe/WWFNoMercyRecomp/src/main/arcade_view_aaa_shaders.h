#pragma once
// arcade_view_aaa_shaders.h -- Native HLSL 5.1 shaders for Enhanced Graphics Mode (pic_graphics == 1, promoted AAA PBR/IBL/SSR/PCSS pipeline).
// Rebuilt directly on Enhanced mode's proven lighting/exposure/wrestler-material baseline:
//   - Preserves original wrestler textures & materials (ZERO artificial glossy coating!)
//   - Preserves dark ringside mats, canvas contrast, and arena lighting calibration (camera-facing Nv,
//     Enhanced-anchored diffuse response, toe-preserving filmic highlight shoulder)
//   - Upgrades the arena & environment to AAA broadcast presentation:
//       * 4x MSAA scene pass (razor-sharp textures & edges, zero TAA blur or depth-jitter mismatch)
//       * Dynamic 256x128 5-mip GGX-prefiltered arena HDRI environment map
//       * 4096x4096 PCSS contact-hardening soft shadows (6-tap blocker search + 16-tap Poisson)
//       * Half-res Multi-Bounce GTAO with depth-aware bilateral blur (subtle grounded contact AO)
//       * Half-res Screen-Space Reflections (SSR) + HDRI IBL STRICTLY on genuine metals & glossy ramps
//       * Atmospheric depth: upper-air volumetric overhead ring spotlight shafts + subtle far-bowl haze
//       * High-velocity depth-aware impact motion blur (strictly dead-zoned at normal speeds)
//       * 5-mip Dual-Filter Karis firefly-free HDR bloom
//       * Toe-preserving cinematic filmic tone mapper (2D/HUD alpha-protected).

namespace arcade_view {

// =============================================================================
// 0. Dynamic Arena HDRI Environment Map & GGX Specular Prefilter
// =============================================================================
static const char* HLSL_AAA_IBL = R"(
cbuffer IblCB : register(b0) {
    float4 key_col_ent;    // rgb = key_color * ent_light, w = in_match
    float4 fill_col_rgh;   // rgb = fill_color, w = target roughness (0..1)
    float4 stage_col_str;  // rgb = stage_accent / tron_bounce, w = bounce strength
    float4 key_dir_mip;    // xyz = key_dir_u, w = src_mip_level
    float4 haze_col_pad;   // rgb = haze_color, w = sample_count
};
Texture2D src_env : register(t0);
SamplerState smp_lin : register(s0);

struct VF { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VF vs_full(uint id : SV_VertexID) {
    VF o;
    float2 p = float2((id == 2) ? 3.0 : -1.0, (id == 1) ? -3.0 : 1.0);
    o.pos = float4(p, 0, 1);
    o.uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    return o;
}

static const float PI_ = 3.14159265359;

float3 uv_to_dir(float2 uv) {
    float phi = (uv.x - 0.5) * (2.0 * PI_);
    float theta = uv.y * PI_;
    float st = sin(theta);
    return float3(st * sin(phi), cos(theta), st * cos(phi));
}
float2 dir_to_uv(float3 d) {
    float phi = atan2(d.x, d.z);
    float theta = acos(clamp(d.y, -1.0, 1.0));
    return float2(phi / (2.0 * PI_) + 0.5, theta / PI_);
}

float4 ps_ibl_env(VF i) : SV_Target {
    float3 d = normalize(uv_to_dir(i.uv));
    float3 key_col = max(key_col_ent.rgb, float3(0.10, 0.10, 0.12));
    float3 fill_col = max(fill_col_rgh.rgb, float3(0.06, 0.07, 0.10));
    float3 stage_col = stage_col_str.rgb * max(stage_col_str.w, 0.15);
    float3 key_dir = normalize(key_dir_mip.xyz);

    float up = saturate(d.y);
    float dn = saturate(-d.y);
    float horiz = exp(-abs(d.y) * 4.5);
    bool is_bs_ibl = (key_col_ent.w > 1.5);
    if (is_bs_ibl) {
        // Backstage / Parking Lot HDRI: clean practical overhead lamps + room/night-sky dome (no stadium truss or Titantron!)
        float3 bs_sky = lerp(fill_col * 0.22, fill_col * 0.14 + haze_col_pad.rgb * 0.85, up);
        float3 bs_gnd = lerp(float3(0.05, 0.055, 0.06), float3(0.11, 0.11, 0.12) * key_col, dn * 0.55);
        float3 env = (d.y >= 0.0) ? bs_sky : bs_gnd;
        env += (fill_col * 0.16 + key_col * 0.06) * horiz;
        // Soft overhead practical ceiling/streetlamp pools
        float kdot = saturate(dot(d, key_dir));
        env += key_col * (pow(kdot, 40.0) * 1.85 + pow(kdot, 6.0) * 0.24);
        float3 opp_l = normalize(float3(-key_dir.x * 0.85, max(key_dir.y, 0.65), -key_dir.z * 0.85));
        float odot = saturate(dot(d, opp_l));
        env += lerp(key_col, fill_col, 0.45) * (pow(odot, 24.0) * 0.85 + pow(odot, 5.0) * 0.14);
        return float4(max(env, 0.0), 1.0);
    }

    float3 sky = lerp(fill_col * 0.14, fill_col * 0.07 + haze_col_pad.rgb * 0.45, up);
    float3 ground = lerp(float3(0.05, 0.055, 0.065), float3(0.14, 0.14, 0.15) * key_col, dn * 0.65);
    float3 env = (d.y >= 0.0) ? sky : ground;
    env += (fill_col * 0.12 + key_col * 0.05) * horiz;

    // Overhead 4x2 stadium truss floodlights (crisp reflections on steel, gold belts & glossy ramps)
    if (d.y > 0.22) {
        float2 p = d.xz / max(d.y, 0.25);
        float2 grid_c = float2(0.55, 0.55);
        float2 cell = abs(frac((p + grid_c * 0.5) / grid_c) - 0.5) * grid_c;
        float in_rig = step(abs(p.x), 1.35) * step(abs(p.y), 1.05);
        float lamp = smoothstep(0.12, 0.035, cell.x) * smoothstep(0.095, 0.025, cell.y) * in_rig;
        env += key_col * (lamp * 2.6);
        float truss_halo = exp(-dot(p, p) * 1.1) * smoothstep(0.22, 0.60, d.y);
        env += key_col * (truss_halo * 0.36);
    }

    float kdot = saturate(dot(d, key_dir));
    env += key_col * (pow(kdot, 64.0) * 2.2 + pow(kdot, 8.0) * 0.20);

    // Balanced Titantron/stage glow along +Z (never dyes steel cages garish pink!)
    float3 stage_bal = lerp(stage_col, dot(stage_col, float3(0.3, 0.59, 0.11)).xxx, 0.30);
    float tron_ang = saturate(dot(d, normalize(float3(0.0, 0.22, 0.975))));
    float tron_rect = smoothstep(0.80, 0.95, tron_ang);
    env += stage_bal * (tron_rect * 1.35 + pow(tron_ang, 6.0) * 0.16);

    float rim1 = saturate(dot(d, normalize(float3(-0.65, 0.42, -0.63))));
    float rim2 = saturate(dot(d, normalize(float3( 0.65, 0.42, -0.63))));
    env += fill_col * ((pow(rim1, 32.0) + pow(rim2, 32.0)) * 0.90);

    return float4(max(env, 0.0), 1.0);
}

float radical_inverse_vdc(uint bits) {
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}
float2 hammersley(uint i, uint N) { return float2(float(i) / float(N), radical_inverse_vdc(i)); }

float3 importance_sample_ggx(float2 xi, float3 N, float rough) {
    float a = rough * rough;
    float phi = 2.0 * PI_ * xi.x;
    float cos_t = sqrt((1.0 - xi.y) / max(1.0 + (a * a - 1.0) * xi.y, 1e-6));
    float sin_t = sqrt(saturate(1.0 - cos_t * cos_t));
    float3 H = float3(cos(phi) * sin_t, sin(phi) * sin_t, cos_t);
    float3 up = abs(N.y) < 0.999 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 T = normalize(cross(up, N));
    float3 B = cross(N, T);
    return normalize(T * H.x + B * H.y + N * H.z);
}

float4 ps_ibl_prefilter(VF i) : SV_Target {
    float3 N = normalize(uv_to_dir(i.uv));
    float3 V = N;
    float rough = clamp(fill_col_rgh.w, 0.06, 0.98);
    float src_mip = key_dir_mip.w;
    uint NS = 24u;
    float3 acc = float3(0, 0, 0);
    float wsum = 0.0;
    for (uint s = 0u; s < NS; ++s) {
        float2 xi = hammersley(s, NS);
        float3 H = importance_sample_ggx(xi, N, rough);
        float3 L = normalize(2.0 * dot(V, H) * H - V);
        float ndl = saturate(dot(N, L));
        if (ndl > 0.0) {
            float2 luv = dir_to_uv(L);
            float3 col = src_env.SampleLevel(smp_lin, luv, src_mip).rgb;
            acc += col * ndl;
            wsum += ndl;
        }
    }
    return float4(acc / max(wsum, 1e-4), 1.0);
}
)";

// =============================================================================
// 1. AAA Main Scene Pass (4x MSAA MRT built on Enhanced baseline + 4096 PCSS + Arena PBR)
// =============================================================================
static const char* HLSL_AAA_SCENE = R"(
cbuffer AaaBlend : register(b0) {
    float blend;
    float2 shape_;
    float prev_blend;
    float2 jitter_ndc;
    float2 inv_res;
};
cbuffer DrawCBuf : register(b1) {
    float4 uvx; float4 vpx; float4 prim; float4 env; int4 cc[4]; float4 zx; float4 mat;
};
cbuffer AaaSceneCB : register(b2) {
    float4 eye_match;          // xyz = eye, w = in_match
    float4 ent_light;          // rgb = ent_light, w = shadow_dark
    float4 enh_params;         // x = is_backstage, y = shadows_on, z = shadow_soft / SHADOW_SZ, w = spot_inner
    float4 key_col_spot;       // rgb = key_color, w = spot_outer
    float4 fill_col_haze;      // rgb = fill_color, w = haze_strength
    float4 haze_col_dirx;      // rgb = haze_color, w = key_dir.x
    float4 key_dir_yz;         // x = key_dir.y, y = key_dir.z, z = frame_idx, w = snap_flag
    float4 tron_bounce;        // rgb = tron_bounce, w = tron_strength
    float4 tron_pos_sweat;     // xyz = tron_pos, w = sweat_level
    row_major float4x4 light_vp;
    row_major float4x4 curr_vp;
    row_major float4x4 prev_vp;
    row_major float4x4 inv_vp;
    float4 vp_rect;            // x = vx/W, y = vy/H, z = vw/W, w = vh/H
    float4 stage_acc_bnc;      // rgb = stage_accent, w = bounce_strength
};

struct AaaXfM { row_major float4x4 m; row_major float4x4 w; row_major float4x4 pm; };
StructuredBuffer<AaaXfM> xfm : register(t1);
Texture2D tex : register(t0);          SamplerState smp : register(s0);
Texture2D shadow_map : register(t2);   SamplerComparisonState smp_cmp : register(s1);
Texture2D hdri_ibl : register(t3);     SamplerState smp_lin : register(s2);

struct VI {
    float3 p : POSITION; float3 pp : TEXCOORD1; float2 st : TEXCOORD0;
    float4 c : COLOR0; uint xf : BLENDINDICES; float3 n : NORMAL;
};
struct VI_INST {
    float3 p : POSITION; float3 pp : TEXCOORD1; float2 st : TEXCOORD0;
    float4 c : COLOR0; uint xf : BLENDINDICES; float3 n : NORMAL;
    float4 pos_yaw : TEXCOORD3; float4 scale_k : TEXCOORD4;
    float4 i_tint : COLOR1; float4 i_shirt : COLOR2; float4 i_hair : COLOR3; float4 i_pants : COLOR4;
};

struct VOS { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
struct VOA {
    float4 pos      : SV_Position;
    float2 uv       : TEXCOORD0;
    float4 col      : COLOR0;
    float4 wpos     : TEXCOORD1;
    float3 wnrm     : TEXCOORD2;
    float4 cur_clip : TEXCOORD3;
    float4 prv_clip : TEXCOORD4;
};
struct VOA_INST {
    float4 pos      : SV_Position;
    float2 uv       : TEXCOORD0;
    float4 col      : COLOR0;
    float4 wpos     : TEXCOORD1;
    float4 rec      : TEXCOORD2;
    float4 cur_clip : TEXCOORD3;
    float4 prv_clip : TEXCOORD4;
};
struct MRT_OUT {
    float4 hdr  : SV_Target0;   // Linear HDR lit radiance (a = 0 for 3D, a = 1 for 2D/UI mask)
    float4 gnrm : SV_Target1;   // xyz = world normal (camera-facing), w = roughness
    float4 gmat : SV_Target2;   // r = metallic, g = refl_weight, b = refl_atten, a = kind / 8.0
    float2 vel  : SV_Target3;   // exact 2D UV motion vector (prev_uv - curr_uv)
};

static const float PI_ = 3.14159265359;

// ---- Shadow Pass (4096x4096) ----
VOS vs_aaa_shadow(VI v) {
    VOS o;
    row_major float4x4 W = xfm[v.xf].w;
    if (W._44 < 0.5) { o.pos = float4(2, 2, 2, 1); o.uv = float2(0, 0); return o; }
    float3 lp = lerp(v.pp, v.p, blend);
    float4 wp = mul(float4(lp, 1), W);
    o.pos = mul(float4(wp.xyz, 1), light_vp);
    o.uv = v.st;
    return o;
}
void ps_aaa_shadow_alpha(VOS i) {
    float a_ = tex.Sample(smp, i.uv * uvx.xy + uvx.zw).a;
    if (a_ < max(0.02, zx.x)) discard;
}

float4 finish_clip(float4 q) {
    if (zx.y > 0 && q.w > 0) {
        float s = min(zx.y * zx.w / q.w, 0.5);
        float n = q.z + q.w;
        s = n > 0 ? min(s, 0.9 * n / (n - zx.z)) : 0;
        q = q * (1 - s) + float4(0, 0, zx.z, 0) * s;
    }
    q.x = q.x * vpx.x + q.w * vpx.z;
    q.y = q.y * vpx.y + q.w * vpx.w;
    q.z = (q.z + q.w) * 0.5;
    q.xy *= shape_;
    return q;
}

// ---- Main Scene Vertex Shader (4x MSAA unjittered -> razor-sharp textures & exact depth!) ----
VOA vs_aaa(VI v) {
    VOA o;
    float3 lp  = lerp(v.pp, v.p, blend);
    float3 plp = lerp(v.pp, v.p, prev_blend);
    float4 q   = finish_clip(mul(float4(lp,  1), xfm[v.xf].m));
    float4 p   = finish_clip(mul(float4(plp, 1), xfm[v.xf].pm));
    o.pos      = q;
    o.cur_clip = q;
    o.prv_clip = p;
    o.uv       = v.st * uvx.xy + uvx.zw;
    o.col      = v.c;
    row_major float4x4 W = xfm[v.xf].w;
    float has_w = W._44 > 0.5 ? 1.0 : 0.0;
    float4 wp = mul(float4(lp, 1), W);
    o.wpos = float4(wp.xyz, has_w);
    o.wnrm = has_w > 0.5 ? mul(v.n, (float3x3)W) : v.n;
    return o;
}

// ---- N64 Two-Cycle Color Combiner ----
float3 ca(int k, float3 c, float4 t, float4 s) { switch (k) { case 0: return c; case 1: case 2: return t.rgb; case 3: return prim.rgb; case 4: return s.rgb; case 5: return env.rgb; case 6: return float3(1,1,1); default: return float3(0,0,0);} }
float3 cc_(int k, float3 c, float a_, float4 t, float4 s) { switch (k) { case 0: return c; case 1: case 2: return t.rgb; case 3: return prim.rgb; case 4: return s.rgb; case 5: return env.rgb; case 7: return a_.xxx; case 8: case 9: return t.aaa; case 10: return prim.aaa; case 11: return s.aaa; case 12: return env.aaa; default: return float3(0,0,0);} }
float3 cd(int k, float3 c, float4 t, float4 s) { switch (k) { case 0: return c; case 1: case 2: return t.rgb; case 3: return prim.rgb; case 4: return s.rgb; case 5: return env.rgb; case 6: return float3(1,1,1); default: return float3(0,0,0);} }
float aa(int k, float a_, float4 t, float4 s) { switch (k) { case 0: return a_; case 1: case 2: return t.a; case 3: return prim.a; case 4: return s.a; case 5: return env.a; case 6: return 1; default: return 0;} }
float ac(int k, float4 t, float4 s) { switch (k) { case 1: case 2: return t.a; case 3: return prim.a; case 4: return s.a; case 5: return env.a; default: return 0;} }
float luma_(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

float2 compute_vel(float4 cur_clip, float4 prv_clip) {
    if (key_dir_yz.w > 0.5 || cur_clip.w <= 1e-4 || prv_clip.w <= 1e-4) return float2(0, 0);
    float2 cur_ndc = cur_clip.xy / cur_clip.w;
    float2 prv_ndc = prv_clip.xy / prv_clip.w;
    float2 cur_uv = vp_rect.xy + float2(cur_ndc.x * 0.5 + 0.5, 0.5 - cur_ndc.y * 0.5) * vp_rect.zw;
    float2 prv_uv = vp_rect.xy + float2(prv_ndc.x * 0.5 + 0.5, 0.5 - prv_ndc.y * 0.5) * vp_rect.zw;
    float2 v = prv_uv - cur_uv;
    if (dot(v, v) > 0.25) return float2(0, 0);
    return v;
}

float ign_noise(float2 p) {
    return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));
}

float2 dir_to_uv(float3 d) {
    float phi = atan2(d.x, d.z);
    float theta = acos(clamp(d.y, -1.0, 1.0));
    return float2(phi / (2.0 * PI_) + 0.5, theta / PI_);
}

float2 env_brdf_approx(float rough, float NdotV) {
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4( 1.0,  0.0425,  1.04,  -0.04);
    float4 r = rough * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

// 4096x4096 PCSS Soft Shadows (blocker-distance contact hardening + rotated 16-tap Poisson disk; static spatial IGN -> zero flicker without TAA!)
float shadow_pcss(float3 wpos, float3 Nv, bool caster, float2 sv_pos) {
    float3 ax_r = float3(light_vp._11, light_vp._21, light_vp._31);
    float3 ax_f = float3(light_vp._13, light_vp._23, light_vp._33);
    float inv_R = max(length(ax_r), 1e-8), inv_dz = max(length(ax_f), 1e-8);
    float map_w, map_h; shadow_map.GetDimensions(map_w, map_h);
    float texel_w = 2.0 / (inv_R * map_w);
    float3 Ls = -ax_f / inv_dz;
    float ndl = abs(dot(Nv, Ls));
    float sin_t = min(1.0, sqrt(saturate(1.0 - ndl * ndl)) + 0.30);
    float base_rad = enh_params.z;
    float off_w  = caster ? texel_w * (1.2 + (base_rad * map_w + 1.0) * sin_t) : 0.0;
    float bias_w = caster ? texel_w * 0.50 : 0.10;
    float4 ls = mul(float4(wpos + Nv * off_w, 1.0), light_vp);
    float2 suv = float2(ls.x * 0.5 + 0.5, 0.5 - ls.y * 0.5);
    if (suv.x <= 0.005 || suv.x >= 0.995 || suv.y <= 0.005 || suv.y >= 0.995 || ls.z <= 0.001 || ls.z >= 0.999) return 1.0;
    float sd = ls.z - bias_w * inv_dz;

    float ang = ign_noise(sv_pos) * (2.0 * PI_);
    float ca_ = cos(ang), sa_ = sin(ang);
    float2x2 rot = float2x2(ca_, -sa_, sa_, ca_);

    static const float2 disk16[16] = {
        float2(-0.613, 0.617), float2( 0.170,-0.048), float2(-0.299,-0.968), float2(-0.645,-0.449),
        float2(-0.388,-0.276), float2(-0.921, 0.277), float2( 0.120, 0.873), float2( 0.785,-0.596),
        float2(-0.088, 0.449), float2( 0.579, 0.448), float2( 0.916, 0.083), float2( 0.417,-0.461),
        float2(-0.181,-0.594), float2(-0.779,-0.068), float2( 0.425, 0.861), float2( 0.097,-0.873)
    };

    float blocker_sum = 0.0;
    float blocker_cnt = 0.0;
    float search_r = base_rad * 2.0;
    [unroll]
    for (int b = 0; b < 6; ++b) {
        float2 off = mul(disk16[b * 2], rot) * search_r;
        float z_s = shadow_map.SampleLevel(smp_lin, suv + off, 0).r;
        if (z_s < sd) { blocker_sum += z_s; blocker_cnt += 1.0; }
    }
    if (blocker_cnt < 0.5) return 1.0;
    float avg_blocker = blocker_sum / blocker_cnt;
    // Contact hardening: sharp shadows right at boots/hands/mat contact, soft broadcast penumbra higher up!
    float penumbra = clamp((sd - avg_blocker) * 38.0, 0.28, 1.55) * base_rad;

    float sum = 0.0;
    [unroll]
    for (int k = 0; k < 16; ++k) {
        float2 off = mul(disk16[k], rot) * penumbra;
        sum += shadow_map.SampleCmpLevelZero(smp_cmp, suv + off, sd);
    }
    float ex = min(min(suv.x, 1.0 - suv.x), min(suv.y, 1.0 - suv.y));
    return lerp(1.0, sum * (1.0 / 16.0), saturate(ex * 8.0));
}

// Tangent-space normal synthesis STRICTLY for genuine arena metals & championship belts (NEVER wrestlers or dark rubber mats!)
float3x3 cotangent_frame(float3 N, float3 p, float2 uv) {
    float3 dp1 = ddx(p), dp2 = ddy(p);
    float2 duv1 = ddx(uv), duv2 = ddy(uv);
    float3 dp2perp = cross(dp2, N);
    float3 dp1perp = cross(N, dp1);
    float3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    float3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = rsqrt(max(max(dot(T, T), dot(B, B)), 1e-8));
    return float3x3(T * invmax, B * invmax, N);
}

float3 synth_metal_normal(float3 N_geo, float3 wpos, float2 uv, float bump_k, float dist) {
    float tw, th; tex.GetDimensions(tw, th);
    if (tw < 8.0 || th < 8.0) return N_geo;
    float fade = saturate(1.0 - (dist - 320.0) / 1000.0);
    float2 duv_fw = fwidth(uv) * float2(tw, th);
    float mip_fade = saturate(1.0 - max(duv_fw.x, duv_fw.y) * 0.30);
    float str = fade * mip_fade;
    if (str <= 0.02) return N_geo;
    float2 step_uv = float2(1.0 / tw, 1.0 / th);
    float hL = luma_(tex.Sample(smp, uv - float2(step_uv.x, 0)).rgb);
    float hR = luma_(tex.Sample(smp, uv + float2(step_uv.x, 0)).rgb);
    float hD = luma_(tex.Sample(smp, uv - float2(0, step_uv.y)).rgb);
    float hU = luma_(tex.Sample(smp, uv + float2(0, step_uv.y)).rgb);
    float3 ts_n = normalize(float3(-(hR - hL) * bump_k * str, -(hU - hD) * bump_k * str, 1.0));
    float3x3 TBN = cotangent_frame(N_geo, wpos, uv);
    float3 perturbed = normalize(mul(ts_n, TBN));
    return (dot(perturbed, N_geo) > 0.35) ? perturbed : N_geo;
}

// ---- Main Scene AAA Pixel Shader (Enhanced-baseline fidelity + AAA Environment Lighting & 4096 PCSS) ----
MRT_OUT ps_aaa(VOA i) {
    MRT_OUT o;
    o.hdr  = float4(0, 0, 0, 0);
    o.gnrm = float4(0, 1, 0, 0.92);
    o.gmat = float4(0, 0, 1, 0);
    o.vel  = compute_vel(i.cur_clip, i.prv_clip);

    float3 dpx = ddx(i.wpos.xyz), dpy = ddy(i.wpos.xyz);
    float2 wv = i.wpos.xz * 1.95;
    float2 wv_fw = fwidth(wv);

    float4 t = tex.Sample(smp, i.uv), s = i.col;
    float3 c = float3(0,0,0); float a_ = 0;
    for (int n = 0; n < 2; n++) {
        int4 C = cc[n * 2], A = cc[n * 2 + 1];
        float3 c2 = (ca(C.x, c, t, s) - ca(C.y == 6 ? 8 : C.y, c, t, s)) * cc_(C.z, c, a_, t, s) + cd(C.w, c, t, s);
        float a2 = (aa(A.x, a_, t, s) - aa(A.y, a_, t, s)) * ac(A.z, t, s) + aa(A.w, a_, t, s);
        c = c2; a_ = a2;
    }
    if (a_ <= 1e-6 || a_ < zx.x) discard;
    int kind = int(mat.x + 0.5);
    if (kind != 3 && a_ < 0.001) discard;

    // Kind 0: 2D / UI drawn inside scene range -> verbatim sRGB, alpha=1 masks out of all AAA post!
    if (kind == 0) {
        o.hdr  = float4(saturate(c), saturate(a_));
        o.gmat = float4(0, 0, 1, 0);
        o.vel  = float2(0, 0);
        return o;
    }

    float3 albedo = pow(saturate(c), 2.2);

    // Kind 3: Emissive (Titantron, LED ribbons, pyro, spotlight beams, sky) -> lush HDR bloom pickup!
    if (kind == 3) {
        float boost = max(mat.w, 0.35) * 1.48;
        o.hdr  = float4(albedo * boost, saturate(a_));
        o.gnrm = float4(0, 1, 0, 1.0);
        o.gmat = float4(0, 0, 1, 3.0 / 8.0);
        return o;
    }

    // Kind 5: N64 projected blob shadows (discarded inside 4096 PCSS shadow frustum)
    if (kind == 5) {
        if (enh_params.y > 0.5 && i.wpos.w > 0.5) {
            float4 ls5 = mul(float4(i.wpos.xyz, 1.0), light_vp);
            float2 suv5 = float2(ls5.x * 0.5 + 0.5, 0.5 - ls5.y * 0.5);
            if (suv5.x > 0.03 && suv5.x < 0.97 && suv5.y > 0.03 && suv5.y < 0.97) discard;
        }
        o.hdr  = float4(albedo * 0.78, saturate(a_ * 0.88));
        o.gmat = float4(0, 0, 1, 5.0 / 8.0);
        return o;
    }

    float has_w = i.wpos.w;
    float3 wpos = i.wpos.xyz;
    float3 eye  = eye_match.xyz;
    float in_match = eye_match.w;
    float3 to_eye = has_w > 0.5 ? (eye - wpos) : float3(0, 120, 400);
    float dist = max(length(to_eye), 1.0);
    float3 V = to_eye / dist;

    float nlen2 = dot(i.wnrm, i.wnrm);
    bool has_nrm = nlen2 > 1e-4;
    float3 N;
    if (has_nrm) {
        N = i.wnrm * rsqrt(nlen2);
    } else if (has_w > 0.5) {
        float3 fn = cross(dpx, dpy);
        float fnl = dot(fn, fn);
        N = fnl > 1e-8 ? fn * rsqrt(fnl) : float3(0, 1, 0);
        if (dot(N, V) < 0.0) N = -N;
    } else {
        N = float3(0, 1, 0);
    }
    float3 Nv = dot(N, V) < 0.0 ? -N : N;
    float NdotV = max(dot(Nv, V), 1e-4);
    float rim_ok = (has_nrm || has_w > 0.5) ? 1.0 : 0.0;

    float3 key_dir_u = normalize(float3(haze_col_dirx.w, key_dir_yz.x, key_dir_yz.y));
    float3 L_key  = has_w > 0.5 ? normalize(key_dir_u * 640.0 - wpos * 0.14) : key_dir_u;
    float3 L_fill = normalize(float3(-0.35, 0.42, 0.84));
    float3 L_rim  = normalize(float3(-0.22, 0.48, -0.85));

    float rough = clamp(mat.y, 0.15, 0.95);
    float metal = saturate(mat.z);
    float alb_l = luma_(albedo);
    float spec_alb = saturate(alb_l * 5.0 + 0.10);
    float spec_pow = lerp(64.0, 6.0, rough);
    float3 light_tint = max(ent_light.rgb, float3(0.22, 0.22, 0.26));

    bool is_backstage = (enh_params.x > 0.5);

    // Live directional Titantron & stage bounce light (stronger colored LED bounce on ramps/steel; off in backstage rooms!)
    float3 to_stage = has_w > 0.5 ? (tron_pos_sweat.xyz - wpos) : float3(0.0, 220.0, 680.0);
    float stage_d2 = dot(to_stage, to_stage);
    float3 L_stage = to_stage * rsqrt(max(stage_d2, 1.0));
    float stage_att = (!is_backstage && has_w > 0.5 && in_match > 0.5) ? (1.0 / (1.0 + stage_d2 * 8.5e-7)) : 0.0;
    float3 stage_col = tron_bounce.rgb * (max(tron_bounce.w, 0.35) * stage_att * 1.45);

    // True TV-Broadcast Overhead Ring Spotlight Hierarchy (ring/stage arenas only; backstage rooms stay evenly lit):
    //   - Bright luminous overhead rig pool over the ring (r < 280)
    //   - Rich, fully legible ring-spill over dark ringside mats (r = 280..480)
    //   - Dramatic moodier stadium falloff into the crowd bowl & rafters (r > 500)
    float spot_w = 1.0;
    float spot_a = 1.0;
    if (!is_backstage && has_w > 0.5 && in_match > 0.5) {
        float dist_xz = sqrt(dot(wpos.xz, wpos.xz));
        float ring_edge = max(dist_xz - 270.0, 0.0);
        float ring_f = exp(-(ring_edge * ring_edge) / (380.0 * 380.0));
        float mat_edge = max(dist_xz - 420.0, 0.0);
        float crowd_f = exp(-(mat_edge * mat_edge) / (340.0 * 340.0));
        spot_w = lerp(key_col_spot.w * 0.92, enh_params.w * 1.12, ring_f);
        spot_a = lerp(key_col_spot.w * 0.58, enh_params.w * 1.13, ring_f * 0.72 + crowd_f * 0.28);
    }

    // 4096x4096 PCSS Contact-Hardening Soft Cast Shadow (4x higher resolution than Enhanced!)
    float shadow_vis = 1.0;
    if (enh_params.y > 0.5 && has_w > 0.5) {
        shadow_vis = shadow_pcss(wpos, Nv, (kind == 1 || kind == 4 || kind == 6), i.pos.xy);
    }
    float sh_dark = ent_light.w;
    float rim_scale = max(mat.w, 0.0) * rim_ok;
    float rim_f = pow(1.0 - NdotV, 3.2) * rim_scale;

    // Sample dynamic arena HDRI diffuse irradiance (subtle environmental color bounce!)
    float3 hdri_irr = hdri_ibl.SampleLevel(smp_lin, dir_to_uv(Nv), 4.0).rgb;

    float3 lit;
    float refl_w = 0.0;
    float out_rough = rough;
    float out_metal = metal;
    float3 out_N = Nv;
    float refl_atten = 1.0;

    if (kind == 6) {
        // WWE '13 Wrestler: PRESERVE ORIGINAL TEXTURES & MATERIALS — ZERO artificial shiny coat!
        // Broadcast directional sculpting + matte-safe grazing overhead/arena rim light + 4096 PCSS soft shadow.
        float sw = lerp(lerp(sh_dark, 1.0, 0.40), 1.0, shadow_vis);
        float ao = lerp(0.82, 1.0, saturate(N.y * 0.55 + 0.66));
        float ndl_key_raw = dot(N, L_key);
        float ndl_key  = saturate(ndl_key_raw);
        float ndl_fill = saturate(dot(N, L_fill) * 0.6 + 0.4);
        float ndl_rim  = saturate(dot(N, L_rim));
        float ndl_st   = saturate(dot(N, L_stage) * 0.65 + 0.35);
        // Subtle natural diffuse-only subsurface warmth on skin shadow terminator (zero specular/gloss!)
        float is_hair = step(0.82, rough);
        float skin_m = saturate((albedo.r - albedo.b) * 3.5) * saturate((albedo.r - albedo.g * 0.68) * 3.5) * (1.0 - is_hair);
        float wrap_band = saturate((ndl_key_raw + 0.34) / 1.34) - ndl_key;
        float3 sss_warm = float3(1.0, 0.42, 0.25) * (saturate(wrap_band) * skin_m * 0.20 * sw);
        float3 hemi = lerp(float3(0.14, 0.16, 0.21), float3(0.36, 0.35, 0.36), N.y * 0.5 + 0.5) * ao;
        hemi = lerp(hemi, hemi * (0.76 + hdri_irr * 0.90), 0.42);
        float3 diff = hemi + key_col_spot.rgb * (ndl_key * 0.94 * sw + sss_warm) + fill_col_haze.rgb * ndl_fill * 0.30
                    + float3(0.68, 0.76, 0.92) * ndl_rim * 0.26 + stage_col * ndl_st * 0.42;
        // Respect materials.json ONLY (default 0.44 and hair 0.88 get ZERO gloss, exact Enhanced rule!)
        float gloss = saturate((0.42 - rough) / 0.27);
        float3 H_key = normalize(L_key + V);
        float3 H_rim = normalize(L_rim + V);
        float spec_k = pow(saturate(dot(N, H_key)), spec_pow) * lerp(0.28, 0.04, rough);
        float spec_r = pow(saturate(dot(N, H_rim)), max(spec_pow * 0.5, 4.0)) * lerp(0.14, 0.02, rough);
        float3 spec_tint = lerp(key_col_spot.rgb * 1.04, albedo, metal);
        // Matte-safe overhead/backstage broadcast rim silhouette (pops shoulders/head off dark arenas without ANY gloss!)
        float bcast_rim = pow(1.0 - NdotV, 2.7) * saturate(N.y * 0.62 + 0.52) * rim_ok * (1.0 - is_hair * 0.65);
        float3 rim_col = lerp(float3(0.92, 0.95, 1.00), key_col_spot.rgb, 0.45) + stage_col * 0.35;
        float rim = rim_f * (0.30 + 0.70 * ndl_rim) * 0.36 + bcast_rim * 0.42;
        lit = albedo * (diff * spot_w + rim_col * rim) * light_tint
            + spec_tint * ((spec_k * 0.14 * sw + spec_r * 0.07) * gloss * spec_alb) * light_tint;
        refl_w = 0.0; // NEVER coat wrestlers in HDRI/SSR shine!
    } else if (kind == 1) {
        // Classic N64 Wrestler: preserve original textures & strictly ZERO plastic gloss!
        // Broadcast key-vs-fill directional sculpting + matte-safe grazing overhead rim light + 4096 PCSS.
        float sw = lerp(lerp(sh_dark, 1.0, 0.44), 1.0, shadow_vis);
        float ao = lerp(0.84, 1.0, saturate(N.y * 0.55 + 0.66));
        float skin_soft = saturate((0.88 - rough) / 0.24);
        float hemi_mod = lerp(lerp(0.86, 0.84, skin_soft), lerp(1.10, 1.15, skin_soft), N.y * 0.5 + 0.5) * ao;
        float key_wrap = saturate((dot(N, L_key) + lerp(0.32, 0.50, skin_soft)) / lerp(1.32, 1.50, skin_soft));
        float key_mod = lerp(lerp(0.90, 0.88, skin_soft), lerp(1.12, 1.16, skin_soft), key_wrap);
        float ndl_st = saturate(dot(N, L_stage) * 0.65 + 0.35);
        float is_hair1 = step(0.88, rough);
        float bcast_rim = pow(1.0 - NdotV, 2.6) * saturate(N.y * 0.60 + 0.50) * rim_ok * (1.0 - is_hair1 * 0.70);
        float3 rim_col = lerp(float3(0.95, 0.96, 1.00), key_col_spot.rgb, 0.45) + stage_col * 0.35;
        float3 arena_tint = lerp(float3(1, 1, 1), key_col_spot.rgb, 0.38);
        lit = albedo * ((hemi_mod * key_mod * spot_w * sw) * arena_tint + rim_col * (rim_f * 0.24 + bcast_rim * 0.44) + stage_col * ndl_st * 0.34 + hdri_irr * (0.045 * spot_w * sw));
        refl_w = 0.0;
    } else if (kind == 4) {
        // Championship Belt / Real Polished Metal: micro-relief normal + crisp GGX glint + real HDRI/SSR metal reflection!
        out_N = synth_metal_normal(Nv, wpos, i.uv, 0.85, dist);
        out_rough = clamp(rough, 0.14, 0.28);
        out_metal = max(metal, 0.88);
        float sw = lerp(lerp(sh_dark, 1.0, 0.45), 1.0, shadow_vis);
        float ao = lerp(0.86, 1.0, saturate(out_N.y * 0.50 + 0.68));
        float hemi_mod = lerp(0.86, 1.08, out_N.y * 0.5 + 0.5) * ao;
        float key_mod = lerp(0.88, 1.12, saturate(dot(out_N, L_key) * 0.5 + 0.5));
        float ndl_st = saturate(dot(out_N, L_stage) * 0.65 + 0.35);
        float3 H_key = normalize(L_key + V);
        float3 H_rim = normalize(L_rim + V);
        float3 H_st  = normalize(L_stage + V);
        float sp_p = lerp(72.0, 12.0, out_rough);
        float spec_k = pow(saturate(dot(out_N, H_key)), sp_p) * 0.42;
        float spec_r = pow(saturate(dot(out_N, H_rim)), sp_p * 0.5) * 0.22;
        float spec_st = pow(saturate(dot(out_N, H_st)), sp_p * 0.65) * 0.28;
        float3 metal_spec = lerp(float3(1.0, 0.96, 0.86), albedo * 1.45 + 0.15, out_metal);
        lit = albedo * ((hemi_mod * key_mod * spot_w * sw + rim_f * 0.30) * lerp(float3(1,1,1), key_col_spot.rgb, 0.35) + stage_col * ndl_st * 0.30)
            + metal_spec * ((spec_k * sw + spec_r) * spec_alb) * light_tint
            + stage_col * (spec_st * spec_alb);
        refl_w = 0.72;
        refl_atten = saturate(spot_w * sw);
        if (a_ < 0.98) {
            float3 ibl_sp = hdri_ibl.SampleLevel(smp_lin, dir_to_uv(reflect(-V, out_N)), out_rough * 4.0).rgb;
            lit += ibl_sp * metal_spec * (0.28 * refl_atten);
            refl_w = 0.0;
        }
    } else if (mat.y > 0.90) {
        // Crowd billboard cards & classic 2D arena crowds (exact Enhanced brightness + 4096 PCSS, zero haze/GTAO/specular wash).
        // Only CPU-ent_light-multiplied crowd draws (mat.w > 0.5) apply blackout lift.
        float sa = lerp(sh_dark, 1.0, shadow_vis);
        float3 lift = (mat.w > 0.5) ? pow(light_tint / max(ent_light.rgb, float3(0.08, 0.08, 0.08)), 2.2) : float3(1.0, 1.0, 1.0);
        lit = albedo * lift * (0.98 * spot_a * sa) * lerp(float3(1,1,1), key_col_spot.rgb, 0.25);
        out_rough = 0.95;
        out_metal = 0.0;
        refl_w = 0.0;
        kind = 7;
    } else {
        // Arena, Ring Canvas, Ringside Mats, Ropes, Posts, Steel Steps, Ramp, Announce Table, HIAC!
        // Uses camera-facing Nv so CW double-sided stock NM / arena floors NEVER turn black!
        float max_c = max(albedo.r, max(albedo.g, albedo.b));
        float min_c = min(albedo.r, min(albedo.g, albedo.b));
        float sat_c = (max_c > 1e-4) ? ((max_c - min_c) / max_c) : 0.0;

        // Ring-arena spatial heuristics run ONLY in ring/stage arenas (never in backstage rooms like Parking Lot or Bar!).
        bool in_ring     = (!is_backstage && has_w > 0.5);
        bool on_canvas   = (in_ring && Nv.y > 0.86 && abs(wpos.x) < 242.0 && abs(wpos.z) < 242.0 && wpos.y > 76.0 && wpos.y < 98.0);
        bool on_ring_mat = (in_ring && Nv.y > 0.84 && (abs(wpos.x) >= 205.0 || abs(wpos.z) >= 205.0) && wpos.y < 32.0);
        // Entrance ramp: elevated/brighter stage ramp ONLY (never grabs dark charcoal ringside mats!)
        bool on_ramp     = (in_ring && Nv.y > 0.78 && wpos.z > 280.0 && abs(wpos.x) < 340.0 && (alb_l > 0.075 || wpos.y > 32.0) && !on_canvas && !on_ring_mat);
        bool on_ann_desk = (in_ring && Nv.y > 0.84 && wpos.z < -250.0 && abs(wpos.x) < 360.0 && wpos.y > 35.0 && wpos.y < 108.0);
        // Tight corner post cylinder ONLY (+-15u around corner posts, vertical normals ONLY -> NEVER hits ring ropes!)
        bool on_post     = (in_ring && abs(abs(wpos.x) - 216.0) < 16.0 && abs(abs(wpos.z) - 216.0) < 16.0 && wpos.y > 40.0 && wpos.y < 236.0 && abs(Nv.y) < 0.35);
        // Ring ropes: horizontal wrapped-fabric cords spanning ring perimeter (NEVER metallic / NEVER white specular stripes!)
        bool on_rope     = (in_ring && !on_post && abs(wpos.x) < 228.0 && abs(wpos.z) < 228.0 && (abs(wpos.x) > 192.0 || abs(wpos.z) > 192.0) && wpos.y > 100.0 && wpos.y < 218.0);
        bool on_steps    = (in_ring && !on_canvas && !on_rope && (abs(wpos.x) > 220.0 || abs(wpos.z) > 220.0) && abs(wpos.x) < 360.0 && abs(wpos.z) < 360.0 && wpos.y > 1.5 && wpos.y < 76.0 && sat_c < 0.25 && alb_l > 0.045);
        bool on_truss    = (in_ring && wpos.y > 260.0 && abs(wpos.x) < 420.0 && abs(wpos.z) < 420.0 && sat_c < 0.32 && alb_l > 0.05 && metal < 0.40);
        bool on_hiac     = (in_ring && metal >= 0.40);
        bool post_painted = on_post && (sat_c >= 0.26);

        // Physically differentiate architectural arena metals & ramps from matte canvas/rubber mats/ropes!
        float eff_rough = rough;
        float eff_metal = metal;
        bool bs_floor = false;
        bool bs_metal = false;
        bool bs_gloss_prop = false;
        bool bs_translucent = (is_backstage && a_ < 0.96);
        if (is_backstage && has_w > 0.5) {
            // Backstage & Parking Lot PBR: clean matte-first baseline (removes bogus 0.12 waxy default metalness
            // on asphalt, brick, drywall & floor decals), with tactile normal relief and physically grounded
            // specular/IBL on cars, chrome bumpers, steel lockers, boiler pipes, and varnished bar surfaces.
            eff_rough = 0.82;
            eff_metal = 0.0;
            bs_floor = (Nv.y > 0.84 && wpos.y < 16.0);
            if (!bs_translucent) {
                bs_metal = (sat_c < 0.18 && alb_l > 0.20 && (!bs_floor || wpos.y > 12.0));
                bs_gloss_prop = (!bs_metal && !bs_floor && sat_c >= 0.24 && alb_l > 0.075);
                if (bs_metal) {
                    eff_rough = 0.30;
                    eff_metal = 0.62;
                    out_N = synth_metal_normal(Nv, wpos, i.uv, 0.58, dist);
                } else if (bs_gloss_prop) {
                    eff_rough = 0.36;
                    eff_metal = 0.08;
                    out_N = synth_metal_normal(Nv, wpos, i.uv, 0.32, dist);
                } else if (bs_floor) {
                    eff_rough = 0.68;
                    out_N = synth_metal_normal(Nv, wpos, i.uv, 0.34, dist);
                } else {
                    eff_rough = 0.80;
                    out_N = synth_metal_normal(Nv, wpos, i.uv, 0.42, dist);
                }
            } else {
                // Translucent decals, grime/oil stains, car glass & shadows: smooth unperturbed normals,
                // and subtle linear-alpha compensation on dark shadow/oil decals so they match N64 richness.
                out_N = Nv;
                if (alb_l < 0.12) {
                    a_ = saturate(pow(max(a_, 1e-4), 0.78));
                } else if (alb_l > 0.24 && abs(Nv.y) < 0.78) {
                    // Car windshields / bar glass / windows: crisp glass highlight
                    eff_rough = 0.18;
                    eff_metal = 0.05;
                }
            }
        } else if (on_rope) {
            eff_rough = 0.80; eff_metal = 0.0;
        } else if (on_hiac) {
            eff_rough = 0.21; eff_metal = max(metal, 0.86);
            out_N = synth_metal_normal(Nv, wpos, i.uv, 0.85, dist);
        } else if (on_steps) {
            eff_rough = 0.24; eff_metal = 0.84;
            out_N = synth_metal_normal(Nv, wpos, i.uv, 0.95, dist);
        } else if (on_post) {
            if (post_painted) {
                // Painted steel corner posts (e.g. red HIAC / green MITB): vivid painted coat + glossy vertical clearcoat!
                eff_rough = 0.16; eff_metal = 0.18;
            } else {
                // Brushed silver steel corner posts (Stock RAW / Extreme Rules)
                eff_rough = 0.20; eff_metal = 0.82;
                out_N = synth_metal_normal(Nv, wpos, i.uv, 0.48, dist);
            }
        } else if (on_truss) {
            eff_rough = 0.26; eff_metal = 0.74;
            out_N = synth_metal_normal(Nv, wpos, i.uv, 0.55, dist);
        } else if (on_ramp) {
            eff_rough = 0.24; eff_metal = 0.26;
        } else if (on_ann_desk) {
            // Sleek black broadcast announce desk: dark charcoal base + tight satin sheen (ZERO chalky grey lift!)
            eff_rough = 0.26; eff_metal = 0.0;
        } else if (on_ring_mat) {
            // Dark charcoal rubber ringside mats: strictly matte, zero grey lift!
            eff_rough = 0.90; eff_metal = 0.0;
        } else if (metal >= 0.20) {
            eff_rough = clamp(rough, 0.22, 0.44);
            out_N = synth_metal_normal(Nv, wpos, i.uv, 0.55, dist);
        }

        // Grounded 4096 PCSS cast shadow contrast (deeper crisp contact umbra on ring canvas, ramp & backstage floors!)
        float sh_floor_min = (on_canvas || on_ramp) ? (sh_dark * 0.52)
                           : (bs_floor ? (sh_dark * 0.58) : (sh_dark * 0.72));
        float sa = lerp(sh_floor_min, 1.0, shadow_vis);
        float ao = lerp(0.86, 1.0, saturate(out_N.y * 0.45 + 0.75));
        float hemi_mod = lerp(0.84, 1.08, out_N.y * 0.5 + 0.5) * ao;
        float key_mod = lerp(0.90, 1.11, saturate(dot(out_N, L_key) * 0.5 + 0.5));
        float dist_spec = saturate(1.0 - (dist - 850.0) / 1150.0);
        float eff_spec_pow = lerp(78.0, 6.0, eff_rough);
        float gloss = max(saturate((0.66 - eff_rough) / 0.30), saturate(eff_metal * 1.8));
        if (on_canvas || on_rope || on_ring_mat) gloss = 0.0;
        if (bs_translucent && eff_rough > 0.50) gloss = 0.0;

        // Tactile canvas weave relief on ring mat (no clipped flat white!)
        float mat_mod = 1.0;
        if (on_canvas) {
            float weave_fade = saturate(1.0 - (dist - 220.0) / 560.0) * saturate(1.0 - max(wv_fw.x, wv_fw.y) * 0.85);
            mat_mod = 1.0 + sin(wv.x) * sin(wv.y) * 0.052 * weave_fade;
        } else if (on_hiac) {
            // Deepen base gunmetal diffuse slightly so bright steel highlights & rim glints pop with real metallic contrast!
            mat_mod = 0.80;
        } else if (on_ring_mat && !on_steps) {
            // Preserve rich dark charcoal rubber mats matching Enhanced (NEVER washed-out concrete grey!)
            mat_mod = 0.88;
        }

        // Detect vivid glowing stage LED panels, RAW IS WAR signage, overhead lights, & backstage practicals (lamps/neon/headlights)
        float stage_zone = (in_ring && (wpos.z > 220.0 || wpos.y > 165.0) && !on_rope) ? 1.0 : 0.0;
        float led_glow = stage_zone * saturate((max_c - 0.34) * 2.5) * saturate((sat_c - 0.30) * 2.8);
        // Also pick up bright overhead stadium floodlights (high luma high up in rafters)
        float lamp_glow = (in_ring && wpos.y > 260.0) ? saturate((alb_l - 0.62) * 3.0) : 0.0;
        if (is_backstage && has_w > 0.5 && wpos.y > 22.0) {
            lamp_glow = saturate((alb_l - 0.72) * 3.2) * 0.90;
            led_glow  = saturate((max_c - 0.52) * 2.4) * saturate((sat_c - 0.45) * 2.5) * 0.88;
        }

        float3 H_key = normalize(L_key + V);
        float3 H_rim = normalize(L_rim + V);
        float3 H_st  = normalize(L_stage + V);
        float spec_k  = pow(saturate(dot(out_N, H_key)), eff_spec_pow) * lerp(0.68, 0.05, eff_rough);
        float spec_r  = pow(saturate(dot(out_N, H_rim)), max(eff_spec_pow * 0.55, 6.0)) * lerp(0.36, 0.03, eff_rough);
        float spec_st = pow(saturate(dot(out_N, H_st)),  max(eff_spec_pow * 0.60, 6.0)) * lerp(0.50, 0.04, eff_rough);
        float3 spec_tint = (post_painted || bs_gloss_prop) ? float3(1.0, 0.99, 0.97)
                         : lerp(key_col_spot.rgb * 1.12, max(albedo * 1.35, float3(0.45, 0.47, 0.52)), eff_metal);
        float ndl_st = saturate(dot(out_N, L_stage) * 0.55 + 0.45);
        float3 st_bounce = (on_ring_mat || on_ann_desk || on_rope) ? float3(0, 0, 0)
                         : stage_col * (ndl_st * (on_ramp ? 0.52 : (on_hiac || on_steps || on_post ? 0.48 : 0.20)) * dist_spec * max(spec_alb, 0.25));

        // Crisp metallic Fresnel edge glint on steel HIAC bars/mesh, diamond-plate steps, ring posts, trusses & backstage chrome/cars!
        float metal_fres = pow(1.0 - NdotV, 2.8) * (post_painted ? 0.45 : (bs_gloss_prop ? 0.28 : eff_metal)) * dist_spec;
        float3 metal_rim = (key_col_spot.rgb * 0.52 + fill_col_haze.rgb * (is_backstage ? 0.35 : 0.0) + stage_col * 0.55)
                         * (metal_fres * (on_hiac ? 0.85 : (post_painted ? 0.55 : (bs_metal ? 0.38 : (bs_gloss_prop ? 0.26 : 0.42)))));
        // Uniform subtle grazing Fresnel sheen on backstage floors (damp parking asphalt / waxed bar & locker tile; NO spatial boxes!)
        if (bs_floor && !bs_translucent) {
            float fl_fres = pow(1.0 - NdotV, 4.0) * saturate(alb_l * 3.2 + 0.12) * dist_spec;
            metal_rim += (key_col_spot.rgb * 0.45 + fill_col_haze.rgb * 0.55) * (fl_fres * 0.14 * lerp(0.45, 1.0, shadow_vis));
        }

        // Subtle overhead directional accent + live HDRI color enrichment (suppressed on dark mats & desks!)
        float irr_k = (on_ring_mat || on_ann_desk) ? 0.0 : (on_canvas ? 0.032 : (is_backstage ? 0.075 : 0.055));
        float3 env_fill = lerp(float3(1, 1, 1), key_col_spot.rgb, is_backstage ? 0.36 : 0.30) + hdri_irr * (irr_k * spot_a);

        // Ring canvas spotlight: luminous broadcast focal pool WITHOUT clipping center canvas to flat white!
        // Dark ringside mats & black announce desk follow natural broadcast falloff (ZERO forced grey lift!)
        float eff_spot_a = on_canvas ? min(spot_a * 0.91, 1.03)
                         : (on_ring_mat ? (spot_a * 0.86) : spot_a);
        float spec_scale = on_ann_desk ? 0.24 : (on_hiac ? 1.18 : (post_painted ? 0.85 : (bs_gloss_prop ? 0.52 : (bs_metal ? 0.68 : 0.72))));
        float spec_floor = on_ann_desk ? 0.06 : (is_backstage ? 0.10 : 0.22);
        lit = albedo * ((hemi_mod * key_mod * eff_spot_a * sa * mat_mod) * env_fill + st_bounce)
            + albedo * (led_glow * 0.68 + lamp_glow * 0.55)
            + metal_rim
            + spec_tint * ((spec_k * spec_scale * shadow_vis + spec_r * (spec_scale * 0.50)) * dist_spec * gloss * max(spec_alb, spec_floor)) * light_tint
            + stage_col * (spec_st * (on_hiac ? 0.78 : (on_ann_desk ? 0.14 : 0.48)) * dist_spec * gloss * max(spec_alb, spec_floor));

        // Physically grounded SSR + HDRI reflections STRICTLY on genuine metals, posts, steps, glossy ramps & backstage cars/chrome!
        // Dark ringside safety mats, ring canvas, ring ropes & black announce desks stay ZERO-IBL-wash (refl_w = 0)!
        out_rough = eff_rough;
        out_metal = eff_metal;
        if (on_canvas || on_ring_mat || on_rope || on_ann_desk) {
            out_rough = on_canvas ? 0.88 : (on_ann_desk ? 0.26 : 0.86);
            out_metal = 0.0;
            refl_w = 0.0;
        } else if (is_backstage) {
            if (bs_metal) {
                refl_w = 0.44 * dist_spec;
            } else if (bs_gloss_prop) {
                refl_w = 0.22 * dist_spec;
            } else if (bs_translucent && eff_rough < 0.25) {
                refl_w = 0.32 * dist_spec;
            } else {
                refl_w = 0.0;
            }
        } else if (on_ramp) {
            refl_w = 0.72 * dist_spec;
        } else if (on_hiac) {
            refl_w = 0.92 * dist_spec;
        } else if (post_painted) {
            refl_w = 0.34 * dist_spec;
        } else if (on_steps || on_post || on_truss) {
            refl_w = 0.66 * dist_spec;
        } else if (eff_metal >= 0.20) {
            refl_w = saturate(eff_metal * 0.80) * dist_spec;
        } else {
            refl_w = 0.0;
        }
        refl_atten = saturate(eff_spot_a * lerp(0.55, 1.0, shadow_vis));

        // Translucent metallic/glass draws (e.g. faded HIAC front wall or car windows, a_ < 0.98) evaluate crisp IBL inline!
        if (a_ < 0.98 && refl_w > 0.01) {
            float3 ibl_sp = hdri_ibl.SampleLevel(smp_lin, dir_to_uv(reflect(-V, out_N)), out_rough * 4.0).rgb;
            float2 brdf = env_brdf_approx(out_rough, NdotV);
            float3 F0 = lerp(float3(0.05, 0.05, 0.05), max(albedo, float3(0.32, 0.34, 0.38)), out_metal);
            lit += ibl_sp * (F0 * brdf.x + brdf.y) * (refl_w * refl_atten * 0.92);
            refl_w = 0.0;
        }
    }

    o.hdr  = float4(max(lit, 0.0), saturate(a_));
    o.gnrm = float4(out_N, out_rough);
    o.gmat = float4(out_metal, saturate(refl_w), saturate(refl_atten), float(kind) / 8.0);
    return o;
}

// Emissive Titantron screen quad in AAA mode (clean HDR luminance + broadcast bloom pickup!)
MRT_OUT ps_screen_aaa(VOA i) {
    MRT_OUT o;
    float3 c = pow(saturate(tex.Sample(smp, i.uv).rgb), 2.2);
    o.hdr  = float4(c * 1.34, 1.0);
    o.gnrm = float4(0, 1, 0, 1.0);
    o.gmat = float4(0, 0, 1, 3.0 / 8.0);
    o.vel  = compute_vel(i.cur_clip, i.prv_clip);
    return o;
}

// ---- AAA Instanced 3D Crowd (exact Enhanced broadcast depth + 4096 PCSS + motion vectors) ----
float3 inst_local_pos_aaa(VI_INST v, float b) {
    float3 p = lerp(v.pp, v.p, b);
    float px = p.x * v.scale_k.x;
    float py = v.scale_k.z + (p.y - v.scale_k.z) * v.scale_k.y;
    float pz = p.z * v.scale_k.x;
    float c = cos(v.pos_yaw.w), sn = sin(v.pos_yaw.w);
    float X = px * c + pz * sn + v.pos_yaw.x;
    float Y = py + v.pos_yaw.y;
    float Z = -px * sn + pz * c + v.pos_yaw.z;
    return float3(-X, -Y, Z) * v.scale_k.w;
}
float4 inst_region_rec_aaa(VI_INST v) {
    if (v.c.a < 0.17) return float4(v.i_pants.rgb, v.i_tint.a);
    if (v.c.a < 0.50) return float4(v.i_hair.rgb,  v.i_tint.a);
    if (v.c.a < 0.83) return float4(v.i_shirt.rgb, v.i_tint.a);
    return float4(v.i_hair.rgb, 0);
}
VOA_INST vs_inst_aaa(VI_INST v) {
    VOA_INST o;
    float3 lp  = inst_local_pos_aaa(v, blend);
    float3 plp = inst_local_pos_aaa(v, prev_blend);
    float4 q   = finish_clip(mul(float4(lp,  1), xfm[v.xf].m));
    float4 p   = finish_clip(mul(float4(plp, 1), xfm[v.xf].pm));
    o.pos      = q;
    o.cur_clip = q;
    o.prv_clip = p;
    o.uv       = v.st * uvx.xy + uvx.zw;
    o.col      = float4(v.c.rgb * v.i_tint.rgb, 1.0);
    o.rec      = inst_region_rec_aaa(v);
    row_major float4x4 W = xfm[v.xf].w;
    float has_w = W._44 > 0.5 ? 1.0 : 0.0;
    float4 wp = mul(float4(lp, 1), W);
    o.wpos = float4(wp.xyz, has_w);
    return o;
}
float3 inst_recolor_aaa(float4 t, float4 rec, float3 shade) {
    float m = saturate((1.0 - t.a) * 2.0) * rec.a;
    float lum = dot(t.rgb, float3(0.299, 0.587, 0.114));
    float sh = lerp(0.22, 1.12, saturate(pow(max(lum, 0.001), 0.58) * 1.12));
    return saturate(lerp(t.rgb, saturate(rec.rgb * sh), m) * shade);
}
MRT_OUT ps_inst_aaa(VOA_INST i) {
    MRT_OUT o;
    float4 t = tex.Sample(smp, i.uv);
    float3 c = inst_recolor_aaa(t, i.rec, i.col.rgb);
    float3 albedo = pow(c, 2.2);
    float3 wpos = i.wpos.xyz;
    float has_w = i.wpos.w;
    float3 light_tint = max(ent_light.rgb, float3(0.22, 0.22, 0.26));

    float r2 = dot(wpos.xz, wpos.xz);
    float dist_ring = (has_w > 0.5 && eye_match.w > 0.5) ? sqrt(r2) : 0.0;
    float spot_a = 1.0;
    if (has_w > 0.5 && eye_match.w > 0.5) {
        float re = max(dist_ring - 310.0, 0.0);
        spot_a = lerp(key_col_spot.w, enh_params.w, exp(-(re * re) / (460.0 * 460.0)));
    }
    float shadow_vis = (enh_params.y > 0.5 && has_w > 0.5 && r2 < 650.0 * 650.0)
        ? shadow_pcss(wpos, float3(0, 1, 0), false, i.pos.xy) : 1.0;
    float sa = lerp(ent_light.w, 1.0, shadow_vis);
    float3 lift = (ent_light.r >= 0.22 && ent_light.g >= 0.22 && ent_light.b >= 0.26)
        ? float3(1.0, 1.0, 1.0)
        : pow(light_tint / max(ent_light.rgb, float3(0.08, 0.08, 0.08)), 2.2);
    // Exact Enhanced broadcast crowd lighting (lively & colorful, never crushed!)
    float3 lit = albedo * lift * (0.98 * spot_a * sa) * lerp(float3(1, 1, 1), key_col_spot.rgb, 0.25);

    if (has_w > 0.5 && eye_match.w > 0.5) {
        float depth_t = saturate((dist_ring - 850.0) / 2200.0);
        float luma_c = dot(lit, float3(0.299, 0.587, 0.114));
        lit = lerp(lit, luma_c.xxx * float3(0.95, 0.97, 1.04), lerp(0.10, 0.34, depth_t));
        lit *= lerp(0.86, 0.56, depth_t);
        float l_post = dot(lit, float3(0.299, 0.587, 0.114));
        float l_cap = lerp(0.48, 0.26, depth_t);
        if (l_post > l_cap) {
            float l_soft = l_cap + (l_post - l_cap) / (1.0 + (l_post - l_cap) * 3.0);
            lit *= (l_soft / max(l_post, 1e-4));
        }
        float haze_k = saturate(depth_t * depth_t) * max(fill_col_haze.w * 0.90, 0.12);
        float3 haze_c = haze_col_dirx.rgb * light_tint * 0.18;
        lit = lerp(lit, haze_c, haze_k);
    }

    o.hdr  = float4(max(lit, 0.0), 0.0);
    o.gnrm = float4(0, 1, 0, 0.92);
    o.gmat = float4(0, 0, 1, 7.0 / 8.0);
    o.vel  = compute_vel(i.cur_clip, i.prv_clip);
    return o;
}
)";

// =============================================================================
// 2. AAA Post & Deferred Environment Effects Shaders (runs on 4x-MSAA-resolved 1x buffers!)
//    - ps_aaa_depth_resolve : Resolve MSAA depth (min depth across samples -> crisp silhouettes!)
//    - ps_aaa_gtao          : Half-res GTAO (subtle contact grounding, zero floor self-shadow!)
//    - ps_aaa_ao_blur       : Bilateral depth-aware cross blur (H & V)
//    - ps_aaa_ssr           : Half-res SSR strictly on refl_w > 0.03 surfaces (metals & ramps)
//    - ps_aaa_ssr_blur      : Roughness-aware bilateral reflection filter
//    - ps_aaa_composite     : Multi-bounce GTAO + SSR/IBL + Upper-Air Volumetric Spotlight Shafts + Haze
//    - ps_aaa_mblur         : High-velocity depth-aware impact motion blur (zero normal-speed blur)
//    - ps_aaa_bloom_down    : 13-tap Karis-averaged firefly-free HDR bloom downsample
//    - ps_aaa_bloom_up      : 9-tap tent additive HDR bloom upsample
//    - ps_aaa_tonemap       : Toe-preserving cinematic filmic tone mapper (preserves dark mats & white canvas!)
// =============================================================================
static const char* HLSL_AAA_POST = R"(
cbuffer AaaPostCB : register(b0) {
    float4 p0;   // pass-specific parameters
    float4 p1;   // pass-specific parameters
    float4 p2;   // x = 1/W, y = 1/H, z = W, w = H
    float4 p3;   // x = frame_idx, y = snap_reset, z = msaa_samples, w = unused
};
cbuffer AaaSceneCB : register(b1) {
    float4 eye_match;
    float4 ent_light;
    float4 enh_params;
    float4 key_col_spot;
    float4 fill_col_haze;
    float4 haze_col_dirx;
    float4 key_dir_yz;
    float4 tron_bounce;
    float4 tron_pos_sweat;
    row_major float4x4 light_vp;
    row_major float4x4 curr_vp;
    row_major float4x4 prev_vp;
    row_major float4x4 inv_vp;
    float4 vp_rect;            // x = vx/W, y = vy/H, z = vw/W, w = vh/H
    float4 stage_acc_bnc;
};

Texture2D t_in0 : register(t0);
Texture2D t_in1 : register(t1);
Texture2D t_in2 : register(t2);
Texture2D t_in3 : register(t3);
Texture2D t_in4 : register(t4);
Texture2D t_in5 : register(t5);
Texture2D t_in6 : register(t6);
Texture2DMS<float> t_depth_ms : register(t7);
SamplerState smp_lin : register(s0);
SamplerState smp_pt  : register(s1);
SamplerState smp_ibl : register(s2);

struct VF { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VF vs_full(uint id : SV_VertexID) {
    VF o;
    float2 p = float2((id == 2) ? 3.0 : -1.0, (id == 1) ? -3.0 : 1.0);
    o.pos = float4(p, 0, 1);
    o.uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    return o;
}

static const float PI_ = 3.14159265359;
float luma_(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

float ign_noise(float2 p) {
    return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));
}

float3 reconstruct_wpos(float2 uv, float depth) {
    float2 vuv = (uv - vp_rect.xy) / max(vp_rect.zw, float2(1e-4, 1e-4));
    float2 ndc_xy = float2(vuv.x * 2.0 - 1.0, 1.0 - vuv.y * 2.0);
    float4 wp = mul(float4(ndc_xy, depth, 1.0), inv_vp);
    return wp.xyz / max(abs(wp.w), 1e-5) * (wp.w < 0.0 ? -1.0 : 1.0);
}

float3 project_wpos(float3 wp) {
    float4 q = mul(float4(wp, 1.0), curr_vp);
    if (q.w <= 1e-4) return float3(-1, -1, 1);
    float3 ndc = q.xyz / q.w;
    float2 uv = vp_rect.xy + float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * vp_rect.zw;
    return float3(uv, ndc.z);
}

float2 dir_to_uv(float3 d) {
    float phi = atan2(d.x, d.z);
    float theta = acos(clamp(d.y, -1.0, 1.0));
    return float2(phi / (2.0 * PI_) + 0.5, theta / PI_);
}

float2 env_brdf_approx(float rough, float NdotV) {
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4( 1.0,  0.0425,  1.04,  -0.04);
    float4 r = rough * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

// =========================================================================
// PASS 2B: Resolve MSAA Hardware Depth -> 1x R32_FLOAT (min depth for clean contact)
// =========================================================================
float ps_aaa_depth_resolve(VF i) : SV_Target {
    int2 px = int2(i.pos.xy);
    int n_smp = max(int(p3.z + 0.5), 1);
    float dmin = t_depth_ms.Load(px, 0);
    [loop]
    for (int s = 1; s < n_smp; ++s) {
        dmin = min(dmin, t_depth_ms.Load(px, s));
    }
    return dmin;
}

// =========================================================================
// PASS 3A: Half-Res GTAO (Subtle Contact Grounding — NO noisy floor SSCS!)
// t0 = depth_1x, t1 = gbuf_nrm, t2 = hdr
// =========================================================================
float4 ps_aaa_gtao_contact(VF i) : SV_Target {
    float d0 = t_in0.SampleLevel(smp_pt, i.uv, 0).r;
    float mask2d = t_in2.SampleLevel(smp_pt, i.uv, 0).a;
    if (d0 >= 0.9995 || mask2d > 0.5 || eye_match.w < 0.5) return float4(1, 1, 0, 1);

    float3 wp = reconstruct_wpos(i.uv, d0);
    float3 N  = normalize(t_in1.SampleLevel(smp_pt, i.uv, 0).xyz);
    float3 to_eye = eye_match.xyz - wp;
    float dist = max(length(to_eye), 1.0);

    float radius_w = clamp(dist * 0.045, 16.0, 56.0);
    float n_rnd = ign_noise(i.pos.xy);
    float n_jit = ign_noise(i.pos.xy + 19.3);
    float occ = 0.0;
    float total_w = 0.0;
    float3 up = abs(N.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 T = normalize(cross(up, N));
    float3 B = cross(N, T);

    [unroll]
    for (int dir_i = 0; dir_i < 2; ++dir_i) {
        float ang = (n_rnd + float(dir_i) * 0.5) * PI_;
        float3 slice_dir = T * cos(ang) + B * sin(ang);
        [unroll]
        for (int side = -1; side <= 1; side += 2) {
            float max_h = -0.10;
            [unroll]
            for (int st = 1; st <= 4; ++st) {
                float frac_r = (float(st) - 0.5 + (n_jit - 0.5) * 0.5) * 0.25;
                float3 sample_wp = wp + slice_dir * (float(side) * radius_w * frac_r);
                float3 sp = project_wpos(sample_wp);
                if (sp.x <= vp_rect.x || sp.x >= vp_rect.x + vp_rect.z || sp.y <= vp_rect.y || sp.y >= vp_rect.y + vp_rect.w) continue;
                float sd = t_in0.SampleLevel(smp_pt, sp.xy, 0).r;
                if (sd >= 0.9995) continue;
                float3 swp = reconstruct_wpos(sp.xy, sd);
                float3 diff = swp - wp;
                float d2 = dot(diff, diff);
                if (d2 < 2.0 || d2 > radius_w * radius_w * 3.0) continue;
                float inv_d = rsqrt(d2);
                float h = dot(diff * inv_d, N);
                float falloff = saturate(1.0 - d2 / (radius_w * radius_w * 2.5));
                max_h = max(max_h, h * falloff);
            }
            occ += saturate(max_h - 0.14);
            total_w += 1.0;
        }
    }
    float ao = saturate(1.0 - (occ / max(total_w, 1.0)) * 0.92);
    return float4(ao, 1.0, 0, 1);
}

// =========================================================================
// PASS 3B: Bilateral Depth-Aware Cross Blur for GTAO
// t0 = ao, t1 = depth_1x; p0.xy = step_uv
// =========================================================================
float4 ps_aaa_ao_blur(VF i) : SV_Target {
    float2 c0 = t_in0.SampleLevel(smp_lin, i.uv, 0).rg;
    float d0  = t_in1.SampleLevel(smp_pt, i.uv, 0).r;
    if (d0 >= 0.9995) return float4(1, 1, 0, 1);
    float2 acc = c0 * 0.28;
    float wsum = 0.28;
    static const float offs[4] = { -2.0, -1.0, 1.0, 2.0 };
    static const float wts[4]  = { 0.14, 0.22, 0.22, 0.14 };
    [unroll]
    for (int k = 0; k < 4; ++k) {
        float2 suv = i.uv + p0.xy * offs[k];
        float2 cs = t_in0.SampleLevel(smp_lin, suv, 0).rg;
        float ds  = t_in1.SampleLevel(smp_pt, suv, 0).r;
        float dw  = exp(-abs(ds - d0) * 1400.0);
        float w   = wts[k] * dw;
        acc += cs * w;
        wsum += w;
    }
    return float4(acc / max(wsum, 1e-4), 0, 1);
}

// =========================================================================
// PASS 4A: Half-Res Screen-Space Reflections (SSR) — ONLY on refl_w > 0.03 (metals & glossy ramps!)
// t0 = hdr, t1 = depth_1x, t2 = gbuf_nrm, t3 = gbuf_mat
// =========================================================================
float4 ps_aaa_ssr(VF i) : SV_Target {
    float d0 = t_in1.SampleLevel(smp_pt, i.uv, 0).r;
    float4 gm = t_in3.SampleLevel(smp_pt, i.uv, 0);
    float4 gn = t_in2.SampleLevel(smp_pt, i.uv, 0);
    float rough = gn.w;
    float refl_w = gm.g;
    if (d0 >= 0.9995 || refl_w < 0.03 || rough > 0.65 || eye_match.w < 0.5) return float4(0, 0, 0, 0);

    float3 wp = reconstruct_wpos(i.uv, d0);
    float3 N  = normalize(gn.xyz);
    float3 to_eye = eye_match.xyz - wp;
    float dist = max(length(to_eye), 1.0);
    float3 V = to_eye / dist;
    float3 R = reflect(-V, N);
    if (dot(R, -V) > 0.88) return float4(0, 0, 0, 0);

    float jitter = ign_noise(i.pos.xy);
    float max_dist = clamp(dist * 0.95, 220.0, 950.0);
    float step_len = max_dist / 24.0;
    float thick = clamp(dist * 0.04, 18.0, 60.0);

    float3 prev_p = wp + N * 3.0;
    float3 hit_uvz = float3(0, 0, 0);
    bool hit = false;

    [loop]
    for (int s = 1; s <= 24; ++s) {
        float t_d = (float(s) - 0.5 + jitter) * step_len;
        float3 cur_p = wp + N * 3.0 + R * t_d;
        float3 sp = project_wpos(cur_p);
        if (sp.x <= vp_rect.x + 0.004 || sp.x >= vp_rect.x + vp_rect.z - 0.004 ||
            sp.y <= vp_rect.y + 0.004 || sp.y >= vp_rect.y + vp_rect.w - 0.004 || sp.z <= 0.0 || sp.z >= 0.999) {
            break;
        }
        float sd = t_in1.SampleLevel(smp_pt, sp.xy, 0).r;
        if (sd < sp.z && sd > 0.001) {
            float3 swp = reconstruct_wpos(sp.xy, sd);
            float gap = length(swp - cur_p);
            if (gap < thick + t_d * 0.12) {
                float3 lo = prev_p, hi = cur_p;
                [unroll]
                for (int b = 0; b < 5; ++b) {
                    float3 mid = 0.5 * (lo + hi);
                    float3 msp = project_wpos(mid);
                    float msd = t_in1.SampleLevel(smp_pt, msp.xy, 0).r;
                    if (msd < msp.z) { hi = mid; hit_uvz = msp; }
                    else             { lo = mid; }
                }
                hit = true;
                break;
            }
        }
        prev_p = cur_p;
    }

    if (!hit) return float4(0, 0, 0, 0);
    float4 hcol = t_in0.SampleLevel(smp_lin, hit_uvz.xy, 0);
    if (hcol.a > 0.5) return float4(0, 0, 0, 0);

    float2 vuv = (hit_uvz.xy - vp_rect.xy) / max(vp_rect.zw, float2(1e-4, 1e-4));
    float edge_f = saturate(min(min(vuv.x, 1.0 - vuv.x), min(vuv.y, 1.0 - vuv.y)) * 8.0);
    float rgh_f  = saturate((0.65 - rough) / 0.30);
    float conf   = edge_f * rgh_f * refl_w;
    float3 rrgb  = min(hcol.rgb, float3(5.0, 5.0, 5.0));
    return float4(rrgb, conf);
}

// =========================================================================
// PASS 4B: Roughness-Aware Bilateral SSR Blur
// t0 = ssr, t1 = depth_1x, t2 = gbuf_nrm; p0.xy = step_uv
// =========================================================================
float4 ps_aaa_ssr_blur(VF i) : SV_Target {
    float4 c0 = t_in0.SampleLevel(smp_lin, i.uv, 0);
    float d0  = t_in1.SampleLevel(smp_pt, i.uv, 0).r;
    float rgh = t_in2.SampleLevel(smp_pt, i.uv, 0).w;
    if (d0 >= 0.9995 || c0.a < 0.005) return c0;
    float spread = lerp(0.5, 2.0, saturate(rgh * 1.4));
    float4 acc = c0 * 0.34;
    float wsum = 0.34;
    static const float offs[4] = { -2.0, -1.0, 1.0, 2.0 };
    static const float wts[4]  = { 0.12, 0.21, 0.21, 0.12 };
    [unroll]
    for (int k = 0; k < 4; ++k) {
        float2 suv = i.uv + p0.xy * (offs[k] * spread);
        float4 cs = t_in0.SampleLevel(smp_lin, suv, 0);
        float ds  = t_in1.SampleLevel(smp_pt, suv, 0).r;
        float w   = wts[k] * exp(-abs(ds - d0) * 1000.0);
        acc += cs * w;
        wsum += w;
    }
    return acc / max(wsum, 1e-4);
}

// =========================================================================
// PASS 5: AAA Composite — Subtle Multi-Bounce GTAO + Arena SSR/IBL + Volumetric Spotlight Shafts + Aerial Depth
// t0 = hdr, t1 = depth_1x, t2 = gbuf_nrm, t3 = gbuf_mat, t4 = ao_blur, t5 = ssr, t6 = hdri_ibl
// =========================================================================
float3 gtao_multibounce(float ao, float3 col) {
    float3 a =  2.0404 * col - 0.3324;
    float3 b = -4.7951 * col + 0.6417;
    float3 c =  2.7552 * col + 0.6903;
    return max(ao, ((ao * a + b) * ao + c) * ao);
}

float4 ps_aaa_composite(VF i) : SV_Target {
    float4 hdr = t_in0.SampleLevel(smp_pt, i.uv, 0);
    if (hdr.a > 0.5) return hdr;

    float d0 = t_in1.SampleLevel(smp_pt, i.uv, 0).r;
    if (d0 >= 0.9995) return hdr;

    float4 gn = t_in2.SampleLevel(smp_pt, i.uv, 0);
    float4 gm = t_in3.SampleLevel(smp_pt, i.uv, 0);
    float  ao_raw = t_in4.SampleLevel(smp_lin, i.uv, 0).r;
    float4 ssr = t_in5.SampleLevel(smp_lin, i.uv, 0);

    float3 wp = reconstruct_wpos(i.uv, d0);
    float3 N  = normalize(gn.xyz);
    float rough = clamp(gn.w, 0.10, 0.96);
    float metal = gm.r;
    float refl_w = gm.g;
    float refl_atten = gm.b;
    int kind = int(gm.a * 8.0 + 0.5);

    float3 col = hdr.rgb;
    float3 to_eye = eye_match.xyz - wp;
    float dist = max(length(to_eye), 1.0);
    float3 V = to_eye / dist;

    // 1. Grounded Multi-Bounce Contact GTAO (grounds aprons, feet, turnbuckles, steps, cars, bar counters — NEVER crushes dark mats!)
    if (kind != 3 && kind != 5 && kind != 7) {
        bool bs_comp = (enh_params.x > 0.5);
        float ao_str = (kind == 1 || kind == 6) ? (bs_comp ? 0.32 : 0.34) : (bs_comp ? 0.58 : 0.68);
        float ao = max(lerp(1.0, ao_raw, ao_str), bs_comp ? 0.48 : 0.44);
        float3 mb_ao = gtao_multibounce(ao, saturate(col * 0.65));
        col *= mb_ao;

        // 2. Physically Accurate Reflections STRICTLY on refl_w > 0.02 (belts, metal posts/steps/HIAC, glossy ramps, backstage cars/chrome)
        if (refl_w > 0.02) {
            float NdotV = max(dot(N, V), 1e-4);
            float3 R = reflect(-V, N);
            float3 ibl_spec = t_in6.SampleLevel(smp_ibl, dir_to_uv(R), rough * 4.0).rgb;
            float2 brdf = env_brdf_approx(rough, NdotV);
            float3 approx_F0 = lerp(float3(0.05, 0.05, 0.05), clamp(col * 1.35 + 0.14, 0.08, 1.0), metal);
            float3 FssEss = approx_F0 * brdf.x + brdf.y;
            float spec_occ = saturate(pow(NdotV + ao, exp2(-16.0 * rough - 1.0)) - 1.0 + ao);
            float3 refl_col = lerp(ibl_spec * 0.85, ssr.rgb * 1.25, saturate(ssr.a * 0.95));
            col += refl_col * FssEss * (refl_w * spec_occ * refl_atten * 1.15);
        }
    }

    // 3B. Backstage Dark-Preserving Atmospheric Depth (Parking Lot night air, Boiler Room steam, Bar depth — never veils dark corners or lights!)
    if (eye_match.w > 0.5 && enh_params.x > 0.5 && kind != 0 && kind != 3 && dist > 480.0) {
        float3 light_tint = max(ent_light.rgb, float3(0.22, 0.22, 0.26));
        float bs_hz = saturate((dist - 480.0) / 1600.0) * clamp(fill_col_haze.w * 1.8, 0.04, 0.20);
        float col_l = luma_(col);
        float dark_guard = smoothstep(0.04, 0.18, col_l);
        float3 room_atmo = haze_col_dirx.rgb * light_tint * 1.6;
        col = lerp(col, col * lerp(float3(1, 1, 1), fill_col_haze.rgb * 1.8 + 0.30, 0.35), bs_hz * 0.45)
            + room_atmo * (bs_hz * dark_guard);
    }

    // 3. Atmospheric Depth: Dark-Preserving Broadcast Atmosphere + Tight Overhead Spotlight Shafts!
    //    NEVER lifts dark upper-deck balconies/rafters to milky gray, washes out Titantrons, or runs in backstage rooms!
    if (eye_match.w > 0.5 && enh_params.x < 0.5 && kind != 0) {
        float3 light_tint = max(ent_light.rgb, float3(0.22, 0.22, 0.26));
        float3 key_dir = normalize(float3(haze_col_dirx.w, key_dir_yz.x, key_dir_yz.y));

        // Dark-preserving aerial depth: deepens outer arena cool contrast without adding milky gray fog to dark rafters/trons!
        if (dist > 820.0 && kind != 7 && kind != 3) {
            float base_hz = max(fill_col_haze.w, 0.16);
            float haze = saturate((dist - 820.0) / 2600.0) * base_hz;
            float col_l = luma_(col);
            float col_mx = max(col.r, max(col.g, col.b));
            float col_mn = min(col.r, min(col.g, col.b));
            float col_sat = (col_mx > 1e-4) ? ((col_mx - col_mn) / col_mx) : 0.0;
            // Protect pitch-dark upper balconies (col_l < 0.06 -> zero fog lift!) AND vivid red/green stage signage!
            float dark_guard = smoothstep(0.05, 0.22, col_l);
            float sign_guard = 1.0 - smoothstep(0.35, 0.65, col_sat) * smoothstep(0.06, 0.18, col_l);
            float3 deep_atmo = lerp(float3(0.014, 0.018, 0.030), haze_col_dirx.rgb * 0.16, 0.45) * light_tint;
            // Subtle cool shadow-tint + minimal dark-preserving atmospheric scatter (ZERO milky grey wall!)
            col = lerp(col, col * float3(0.92, 0.96, 1.05), haze * 0.50 * sign_guard)
                + deep_atmo * (haze * 0.32 * dark_guard * sign_guard);
        }

        // Focused Volumetric Overhead Ring & Stage Spotlight Shafts (confined strictly inside overhead light cones;
        // skipped on crowd kind == 7 so stage_cone at z=660 never lays a milky fog veil over classic north crowds).
        float march_max = min(dist, 2400.0);
        if (march_max > 240.0 && kind != 7) {
            float n_j = ign_noise(i.pos.xy + 7.1);
            float3 rd = -V;
            float cos_th = dot(rd, key_dir);
            float g = 0.68;
            float hg = (1.0 - g * g) / max(4.0 * PI_ * pow(1.0 + g * g - 2.0 * g * cos_th, 1.5), 1e-4);
            float scatter = 0.0;
            [unroll]
            for (int m = 0; m < 8; ++m) {
                float t_m = (float(m) + n_j) * (march_max / 8.0);
                float3 mp = eye_match.xyz + rd * t_m;
                float h_from_rig = max(760.0 - mp.y, 0.0);
                float cone_r = 125.0 + h_from_rig * 0.24;
                float r_xz = length(mp.xz);
                float y_mask = smoothstep(220.0, 420.0, mp.y) * smoothstep(980.0, 560.0, mp.y);
                float main_cone = exp(-(r_xz * r_xz) / max(cone_r * cone_r, 1.0));
                float r_st = length(mp.xz - float2(0.0, 660.0));
                float stage_cone = exp(-(r_st * r_st) / max((cone_r * 1.15) * (cone_r * 1.15), 1.0)) * 0.55;
                scatter += max(main_cone, stage_cone) * y_mask;
            }
            // Confine shafts so dark outer corners/upper-left rafters stay rich black!
            float shaft_str = (scatter / 8.0) * (march_max / 2000.0) * (0.022 + hg * 0.068);
            float3 beam_col = lerp(float3(0.95, 0.97, 1.0), key_col_spot.rgb, 0.42);
            float3 st_tint = lerp(beam_col, max(stage_acc_bnc.rgb, float3(0.45, 0.45, 0.55)), 0.26);
            col += st_tint * light_tint * shaft_str;
        }
    }

    return float4(max(col, 0.0), 0.0);
}

// =========================================================================
// PASS 6: High-Velocity Depth-Aware Impact Motion Blur
// Dead-zoned below 4.0 px/frame so normal gameplay & screenshots stay 100% tack-sharp!
// t0 = comp_hdr, t1 = vel, t2 = depth_1x
// =========================================================================
float4 ps_aaa_mblur(VF i) : SV_Target {
    float4 c0 = t_in0.SampleLevel(smp_pt, i.uv, 0);
    if (c0.a > 0.5 || p3.y > 0.5) return c0;

    float2 vel = t_in1.SampleLevel(smp_pt, i.uv, 0).rg;
    float speed_px = length(vel * p2.zw);
    if (speed_px < 4.0) return c0;
    float ramp = saturate((speed_px - 4.0) / 8.0);

    float scale = (min(speed_px * 0.22, 9.0) * ramp) / max(speed_px, 1e-4);
    float2 v_blur = vel * scale;
    float d0 = t_in2.SampleLevel(smp_pt, i.uv, 0).r;
    float jit = (ign_noise(i.pos.xy + 31.7) - 0.5) * 0.20;

    float3 acc = c0.rgb;
    float wsum = 1.0;
    [unroll]
    for (int s = -3; s <= 3; ++s) {
        if (s == 0) continue;
        float t_s = (float(s) + jit) * (1.0 / 3.5);
        float2 suv = clamp(i.uv + v_blur * t_s, vp_rect.xy + p2.xy, vp_rect.xy + vp_rect.zw - p2.xy);
        float4 cs = t_in0.SampleLevel(smp_lin, suv, 0);
        if (cs.a > 0.5) continue;
        float ds = t_in2.SampleLevel(smp_pt, suv, 0).r;
        float2 vs = t_in1.SampleLevel(smp_pt, suv, 0).rg;
        float sp_s = length(vs * p2.zw);
        float fg_w = (ds <= d0 + 0.0025) ? 1.0 : saturate(sp_s / max(speed_px, 1.0));
        float w = (1.0 - abs(t_s) * 0.55) * fg_w;
        acc += cs.rgb * w;
        wsum += w;
    }
    return float4(acc / max(wsum, 1e-4), 0.0);
}

// =========================================================================
// PASS 7: Physically-Based 5-Mip Dual-Filter HDR Bloom (Firefly-Free Karis)
// =========================================================================
float3 soft_thresh(float3 c, float th, float knee) {
    float br = max(c.r, max(c.g, c.b));
    float rq = clamp(br - th + knee, 0.0, 2.0 * knee);
    rq = (rq * rq) / max(4.0 * knee, 1e-4);
    return c * (max(rq, br - th) / max(br, 1e-4));
}

float4 ps_aaa_bloom_down(VF i) : SV_Target {
    float2 ts = p0.xy;
    float2 uv = i.uv;
    float4 a = t_in0.SampleLevel(smp_lin, uv + float2(-2,-2) * ts, 0);
    float4 b = t_in0.SampleLevel(smp_lin, uv + float2( 0,-2) * ts, 0);
    float4 c = t_in0.SampleLevel(smp_lin, uv + float2( 2,-2) * ts, 0);
    float4 d = t_in0.SampleLevel(smp_lin, uv + float2(-1,-1) * ts, 0);
    float4 e = t_in0.SampleLevel(smp_lin, uv + float2( 1,-1) * ts, 0);
    float4 f = t_in0.SampleLevel(smp_lin, uv + float2(-2, 0) * ts, 0);
    float4 g = t_in0.SampleLevel(smp_lin, uv,                      0);
    float4 h = t_in0.SampleLevel(smp_lin, uv + float2( 2, 0) * ts, 0);
    float4 j = t_in0.SampleLevel(smp_lin, uv + float2(-1, 1) * ts, 0);
    float4 k = t_in0.SampleLevel(smp_lin, uv + float2( 1, 1) * ts, 0);
    float4 l = t_in0.SampleLevel(smp_lin, uv + float2(-2, 2) * ts, 0);
    float4 m = t_in0.SampleLevel(smp_lin, uv + float2( 0, 2) * ts, 0);
    float4 n = t_in0.SampleLevel(smp_lin, uv + float2( 2, 2) * ts, 0);

    if (p0.z > 0.0) {
        a.rgb *= (1.0 - step(0.5, a.a)); b.rgb *= (1.0 - step(0.5, b.a)); c.rgb *= (1.0 - step(0.5, c.a));
        d.rgb *= (1.0 - step(0.5, d.a)); e.rgb *= (1.0 - step(0.5, e.a)); f.rgb *= (1.0 - step(0.5, f.a));
        g.rgb *= (1.0 - step(0.5, g.a)); h.rgb *= (1.0 - step(0.5, h.a)); j.rgb *= (1.0 - step(0.5, j.a));
        k.rgb *= (1.0 - step(0.5, k.a)); l.rgb *= (1.0 - step(0.5, l.a)); m.rgb *= (1.0 - step(0.5, m.a));
        n.rgb *= (1.0 - step(0.5, n.a));
        float3 g0 = 0.25 * (d.rgb + e.rgb + j.rgb + k.rgb);
        float3 g1 = 0.25 * (a.rgb + b.rgb + f.rgb + g.rgb);
        float3 g2 = 0.25 * (b.rgb + c.rgb + g.rgb + h.rgb);
        float3 g3 = 0.25 * (f.rgb + g.rgb + l.rgb + m.rgb);
        float3 g4 = 0.25 * (g.rgb + h.rgb + m.rgb + n.rgb);
        float w0 = 0.5   / (1.0 + luma_(g0));
        float w1 = 0.125 / (1.0 + luma_(g1));
        float w2 = 0.125 / (1.0 + luma_(g2));
        float w3 = 0.125 / (1.0 + luma_(g3));
        float w4 = 0.125 / (1.0 + luma_(g4));
        float3 avg = (g0*w0 + g1*w1 + g2*w2 + g3*w3 + g4*w4) / max(w0+w1+w2+w3+w4, 1e-4);
        return float4(min(soft_thresh(avg, p0.z, p0.w), float3(6.0, 6.0, 6.0)), 0.0);
    }
    float3 col = (d.rgb + e.rgb + j.rgb + k.rgb) * 0.125
               + (a.rgb + c.rgb + l.rgb + n.rgb) * 0.03125
               + (b.rgb + f.rgb + h.rgb + m.rgb) * 0.0625
               + g.rgb * 0.125;
    return float4(col, 0.0);
}

float4 ps_aaa_bloom_up(VF i) : SV_Target {
    float2 ts = p0.xy;
    float2 uv = i.uv;
    float3 c = float3(0, 0, 0);
    c += t_in0.SampleLevel(smp_lin, uv + float2(-ts.x, -ts.y), 0).rgb * (1.0 / 16.0);
    c += t_in0.SampleLevel(smp_lin, uv + float2( 0.0,  -ts.y), 0).rgb * (2.0 / 16.0);
    c += t_in0.SampleLevel(smp_lin, uv + float2( ts.x, -ts.y), 0).rgb * (1.0 / 16.0);
    c += t_in0.SampleLevel(smp_lin, uv + float2(-ts.x,  0.0 ), 0).rgb * (2.0 / 16.0);
    c += t_in0.SampleLevel(smp_lin, uv,                        0).rgb * (4.0 / 16.0);
    c += t_in0.SampleLevel(smp_lin, uv + float2( ts.x,  0.0 ), 0).rgb * (2.0 / 16.0);
    c += t_in0.SampleLevel(smp_lin, uv + float2(-ts.x,  ts.y), 0).rgb * (1.0 / 16.0);
    c += t_in0.SampleLevel(smp_lin, uv + float2( 0.0,   ts.y), 0).rgb * (2.0 / 16.0);
    c += t_in0.SampleLevel(smp_lin, uv + float2( ts.x,  ts.y), 0).rgb * (1.0 / 16.0);
    return float4(c * p0.z, 1.0);
}

// =========================================================================
// PASS 8: Toe-Preserving Cinematic Filmic Tone Mapping (Enhanced-calibrated!)
// Preserves dark ringside mats & white ring canvas 1:1 while rolling off HDR
// Titantrons, LEDs, pyro, and metallic reflections smoothly without hue-clipping!
// t0 = mblur_hdr, t1 = bloom_mip0; p0 = { exposure, bloom_str, saturation, vignette_str }
// =========================================================================
float3 filmic_shoulder(float3 x) {
    const float knee = 0.78;
    const float span = 1.0 - knee;
    // Per-channel smooth shoulder + gentle highlight desaturation above knee
    float3 over = max(x - knee, 0.0);
    float3 rolled = knee + span * (1.0 - exp(-over / span));
    float3 base = (x <= knee) ? x : rolled;
    float mx = max(x.r, max(x.g, x.b));
    float hi = saturate((mx - 1.15) * 0.45);
    float l  = luma_(base);
    return lerp(base, l.xxx, hi * 0.35);
}

float4 ps_aaa_tonemap(VF i) : SV_Target {
    float4 h = t_in0.SampleLevel(smp_pt, i.uv, 0);
    // Alpha > 0.5 marks 2D / UI drawn inside the scene range: pass through verbatim!
    if (h.a > 0.5) return float4(saturate(h.rgb), 1.0);

    float3 bloom = t_in1.SampleLevel(smp_lin, i.uv, 0).rgb;
    float3 hdr = max(h.rgb, 0.0) + max(bloom, 0.0) * p0.y;
    hdr *= p0.x;

    // Very subtle optical edge vignette (<= 0.04, never darkens ringside mats!)
    if (p0.w > 0.001) {
        float2 vuv = (i.uv - vp_rect.xy) / max(vp_rect.zw, float2(1e-4, 1e-4));
        float2 vc = vuv - 0.5;
        hdr *= saturate(1.0 - dot(vc, vc) * p0.w);
    }

    float3 mapped = saturate(filmic_shoulder(hdr));
    // Toe-preserving subtle midtone broadcast punch (x < 0.09 untouched so dark mats NEVER crush!)
    float l0 = luma_(mapped);
    float mid_mask = smoothstep(0.09, 0.22, l0) * smoothstep(0.92, 0.72, l0);
    float mid_s = l0 + sin((l0 - 0.5) * PI_) * 0.022 * mid_mask;
    mapped = saturate(mapped * (mid_s / max(l0, 1e-4)));
    float l = luma_(mapped);
    mapped = saturate(lerp(l.xxx, mapped, p0.z));
    return float4(pow(mapped, 1.0 / 2.2), 1.0);
}
)";

} // namespace arcade_view
