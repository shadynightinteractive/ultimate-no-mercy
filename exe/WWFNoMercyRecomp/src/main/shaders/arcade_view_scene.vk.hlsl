// [xplat 2026-11-12] The picture's shaders for the Vulkan backend (arcade_view_vulkan.cpp). THE SAME HLSL as the Direct3D 12 backend's
// (arcade_view_d3d12.cpp, the HLSL string): every line below the "---- the same as Direct3D 12 ----" mark is copied from it unchanged
// (tools/check_shaders.py compares them). Only how the resources are given differs, because Vulkan has no root constants / root
// descriptors / descriptor tables the way Direct3D 12 has: above the mark, the names the shader code uses (uvx, vpx, prim, env, cc,
// zx, blend, shape_) are macros for the same values, found in a push constant (blend, shape_, which draw) and in a storage buffer
// with every draw's constants (draws), the matrices in a second one (xfm), the picture in set 1 and how to read it in set 2.
// Compiled at build time with dxc (-spirv -fvk-invert-y: Vulkan's clip space has y down; the picture comes out the same way up).
struct DrawCBData { float4 uvx; float4 vpx; float4 prim; float4 env; int4 cc[4]; float4 zx; float4 mat; };     // (arcade_view::DrawCB, 160 bytes)
struct SceneLightData {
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
};
struct PushC { float blend; float2 shape_; float unused_; uint draw; uint inst_base; };
[[vk::push_constant]] PushC pc;
struct XfM { row_major float4x4 m; row_major float4x4 w; };
struct CrowdInstData { float4 pos_yaw; float4 scale_k; uint tint_rgba; uint shirt_rgba; uint hair_rgba; uint pants_rgba; };
[[vk::binding(0, 0)]] StructuredBuffer<XfM> xfm;
[[vk::binding(1, 0)]] StructuredBuffer<DrawCBData> draws;
[[vk::binding(2, 0)]] StructuredBuffer<SceneLightData> scene_light;
[[vk::binding(3, 0)]] StructuredBuffer<CrowdInstData> crowd_insts;
[[vk::binding(0, 1)]] Texture2D tex;
[[vk::binding(0, 2)]] SamplerState smp;
[[vk::binding(0, 3)]] Texture2D shadow_map;
#define uvx draws[pc.draw].uvx
#define vpx draws[pc.draw].vpx
#define prim draws[pc.draw].prim
#define env draws[pc.draw].env
#define cc draws[pc.draw].cc
#define zx draws[pc.draw].zx
#define mat draws[pc.draw].mat
#define eye_match scene_light[0].eye_match
#define ent_light scene_light[0].ent_light
#define enh_params scene_light[0].enh_params
#define key_col_spot scene_light[0].key_col_spot
#define fill_col_haze scene_light[0].fill_col_haze
#define haze_col_dirx scene_light[0].haze_col_dirx
#define key_dir_yz scene_light[0].key_dir_yz
#define tron_bounce scene_light[0].tron_bounce
#define tron_pos_sweat scene_light[0].tron_pos_sweat
#define light_vp scene_light[0].light_vp
#define blend pc.blend
#define shape_ pc.shape_
// ---- the same as Direct3D 12 ----
struct VI { [[vk::location(0)]] float3 p : POSITION; [[vk::location(1)]] float3 pp : TEXCOORD1; [[vk::location(2)]] float2 st : TEXCOORD0; [[vk::location(3)]] float4 c : COLOR0; [[vk::location(4)]] uint xf : BLENDINDICES; [[vk::location(5)]] float3 n : NORMAL; };
struct VO { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR0; };
struct VOE { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR0; float4 wpos : TEXCOORD1; float3 wnrm : TEXCOORD2; };
struct VOS { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VOS vs_shadow(VI v) {
    VOS o;
    row_major float4x4 W = xfm[v.xf].w;
    if (W._44 < 0.5) { o.pos = float4(2, 2, 2, 1); o.uv = float2(0, 0); return o; }
    float3 lp = lerp(v.pp, v.p, blend);
    float4 wp = mul(float4(lp, 1), W);
    o.pos = mul(float4(wp.xyz, 1), light_vp);
    o.uv = v.st;
    return o;
}
void ps_shadow_alpha(VOS i) {
    float a_ = tex.Sample(smp, i.uv * uvx.xy + uvx.zw).a;
    if (a_ < max(0.02, zx.x)) discard;
}
VO vs(VI v) { VO o; float4 q = mul(float4(lerp(v.pp, v.p, blend), 1), xfm[v.xf].m);
    if (zx.y > 0 && q.w > 0) { float s = min(zx.y * zx.w / q.w, 0.5); float n = q.z + q.w; s = n > 0 ? min(s, 0.9 * n / (n - zx.z)) : 0; q = q * (1 - s) + float4(0, 0, zx.z, 0) * s; }     // (a see-through draw pulled zx.y units toward the eye: zx.z, zx.w the projection's z term and w scale. Never past the near plane: n, how far in front of it the point is, keeps a tenth)
    q.x = q.x * vpx.x + q.w * vpx.z; q.y = q.y * vpx.y + q.w * vpx.w; q.z = (q.z + q.w) * 0.5; q.xy *= shape_; o.pos = q; o.uv = v.st * uvx.xy + uvx.zw; o.col = v.c; return o; }
VOE vs_enh(VI v) {
    VOE o;
    float3 lp = lerp(v.pp, v.p, blend);
    float4 q = mul(float4(lp, 1), xfm[v.xf].m);
    if (zx.y > 0 && q.w > 0) { float s = min(zx.y * zx.w / q.w, 0.5); float n = q.z + q.w; s = n > 0 ? min(s, 0.9 * n / (n - zx.z)) : 0; q = q * (1 - s) + float4(0, 0, zx.z, 0) * s; }
    q.x = q.x * vpx.x + q.w * vpx.z; q.y = q.y * vpx.y + q.w * vpx.w; q.z = (q.z + q.w) * 0.5; q.xy *= shape_;
    o.pos = q; o.uv = v.st * uvx.xy + uvx.zw; o.col = v.c;
    row_major float4x4 W = xfm[v.xf].w;
    float has_w = W._44 > 0.5 ? 1.0 : 0.0;
    float4 wp = mul(float4(lp, 1), W);
    o.wpos = float4(wp.xyz, has_w);
    o.wnrm = has_w > 0.5 ? mul(v.n, (float3x3)W) : v.n;
    return o;
}
float4 ps_screen(VO i) : SV_Target { return float4(tex.Sample(smp, i.uv).rgb, 1); }
float4 ps_screen_enh(VOE i) : SV_Target {
    float3 c = pow(saturate(tex.Sample(smp, i.uv).rgb), 2.2);
    return float4(c * 1.32, 1.0);
}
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
float4 ps_enh(VOE i) : SV_Target {
    float4 t = tex.Sample(smp, i.uv), s = i.col;
    float3 c = float3(0,0,0); float a_ = 0;
    for (int n = 0; n < 2; n++) {
        int4 C = cc[n * 2], A = cc[n * 2 + 1];
        float3 c2 = (ca(C.x, c, t, s) - ca(C.y == 6 ? 8 : C.y, c, t, s)) * cc_(C.z, c, a_, t, s) + cd(C.w, c, t, s);
        float a2 = (aa(A.x, a_, t, s) - aa(A.y, a_, t, s)) * ac(A.z, t, s) + aa(A.w, a_, t, s);
        c = c2; a_ = a2;
    }
    if (a_ < 0.001 || a_ < zx.x) discard;
    float3 albedo = pow(saturate(c), 2.2);
    int kind = int(mat.x + 0.5);
    if (kind == 0) {
        return float4(albedo * 1.10, saturate(a_));
    }
    if (kind == 3) {
        float boost = max(mat.w, 1.0);
        return float4(albedo * boost, saturate(a_));
    }
    if (kind == 5) {
        if (enh_params.y > 0.5 && i.wpos.w > 0.5) {
            float4 ls5 = mul(float4(i.wpos.xyz, 1.0), light_vp);
            float2 suv5 = float2(ls5.x * 0.5 + 0.5, 0.5 - ls5.y * 0.5);
            float in_box = step(0.03, suv5.x) * step(suv5.x, 0.97) * step(0.03, suv5.y) * step(suv5.y, 0.97);
            if (in_box > 0.5) discard;
        }
        return float4(albedo * 0.78, saturate(a_ * 0.88));
    }
    float has_w = i.wpos.w;
    float3 wpos = i.wpos.xyz;
    float3 eye = eye_match.xyz;
    float in_match = eye_match.w;
    float3 to_eye = has_w > 0.5 ? (eye - wpos) : float3(0, 120, 400);
    float dist = max(length(to_eye), 1.0);
    float3 V = to_eye / dist;
    float nlen2 = dot(i.wnrm, i.wnrm);
    bool has_nrm = nlen2 > 1e-4;
    float3 N;
    if (has_nrm) {
        N = i.wnrm * rsqrt(nlen2);
        if (kind != 6 && dot(N, V) < 0.0) N = -N;
    } else if (has_w > 0.5) {
        float3 fn = cross(ddx(wpos), ddy(wpos));
        float fnl = dot(fn, fn);
        N = fnl > 1e-8 ? fn * rsqrt(fnl) : float3(0, 1, 0);
        if (dot(N, V) < 0.0) N = -N;
    } else {
        N = float3(0, 1, 0);
    }
    float NdotV = saturate(dot(N, V));
    float3 key_dir_u = normalize(float3(haze_col_dirx.w, key_dir_yz.x, key_dir_yz.y));
    float3 L_key = has_w > 0.5 ? normalize(key_dir_u * 620.0 - wpos * 0.15) : key_dir_u;
    float3 L_fill = normalize(float3(-0.35, 0.42, 0.84));
    float3 L_rim = normalize(float3(-0.22, 0.48, -0.85));
    float rough = clamp(mat.y, 0.15, 0.95);
    float metal = saturate(mat.z);
    float spec_pow = lerp(64.0, 6.0, rough);
    float3 H_key = normalize(L_key + V);
    float spec_k = pow(saturate(dot(N, H_key)), spec_pow) * lerp(0.30, 0.04, rough);
    float3 H_rim = normalize(L_rim + V);
    float spec_r = pow(saturate(dot(N, H_rim)), max(spec_pow * 0.5, 4.0)) * lerp(0.16, 0.02, rough);
    float3 spec_tint = lerp(key_col_spot.rgb * 1.04, albedo, metal);
    float3 light_tint = max(ent_light.rgb, float3(0.22, 0.22, 0.26));
    float3 to_stage = has_w > 0.5 ? (tron_pos_sweat.xyz - wpos) : float3(0.0, 220.0, 680.0);
    float stage_d2 = dot(to_stage, to_stage);
    float3 L_stage = to_stage * rsqrt(max(stage_d2, 1.0));
    float stage_att = (has_w > 0.5 && in_match > 0.5) ? (1.0 / (1.0 + stage_d2 * 1.1e-6)) : 0.0;
    float3 stage_col = tron_bounce.rgb * (tron_bounce.w * stage_att);
    float3 H_stage = normalize(L_stage + V);
    float spec_st = pow(saturate(dot(N, H_stage)), max(spec_pow * 0.65, 6.0)) * lerp(0.24, 0.03, rough);
    float spot_w = 1.0;
    float spot_a = 1.0;
    if (has_w > 0.5 && in_match > 0.5) {
        float r2 = dot(wpos.xz, wpos.xz);
        float ring_f = exp(-r2 / (360.0 * 360.0));
        float sp_in = enh_params.w;
        float sp_out = key_col_spot.w;
        spot_w = lerp(sp_out + 0.02, sp_in + 0.04, ring_f);
        spot_a = lerp(sp_out, sp_in, ring_f);
    }
    float shadow_vis = 1.0;
    if (enh_params.y > 0.5 && has_w > 0.5) {
        float n_off = (kind == 2) ? 1.0 : 2.2;
        float4 ls = mul(float4(wpos + N * n_off, 1.0), light_vp);
        float2 suv = float2(ls.x * 0.5 + 0.5, 0.5 - ls.y * 0.5);
        float sd = ls.z;
        if (suv.x > 0.005 && suv.x < 0.995 && suv.y > 0.005 && suv.y < 0.995 && sd > 0.001 && sd < 0.999) {
            static const float2 disk[12] = {
                float2(-0.326, -0.406), float2(-0.840, -0.074), float2(-0.696,  0.457),
                float2(-0.203,  0.621), float2( 0.962, -0.195), float2( 0.473, -0.480),
                float2( 0.519,  0.767), float2( 0.185, -0.893), float2( 0.507,  0.064),
                float2( 0.896,  0.412), float2(-0.322, -0.933), float2(-0.792, -0.598)
            };
            float rad = enh_params.z;
            float bias = (kind == 2) ? 0.00055 : 0.0012;
            float cmp_z = sd - bias;
            float sum = (cmp_z <= shadow_map.SampleLevel(smp, suv, 0).r) ? 1.0 : 0.0;
            [unroll]
            for (int k = 0; k < 12; k++) {
                sum += (cmp_z <= shadow_map.SampleLevel(smp, suv + disk[k] * rad, 0).r) ? 1.0 : 0.0;
            }
            float raw_s = sum * (1.0 / 13.0);
            float ex = min(min(suv.x, 1.0 - suv.x), min(suv.y, 1.0 - suv.y));
            float edge = saturate(ex * 14.0);
            shadow_vis = lerp(1.0, raw_s, edge);
        }
    }
    float sh_dark = ent_light.w;
    float rim_scale = max(mat.w, 0.0);
    float3 lit;
    if (kind == 6) {
        float sw = lerp(lerp(sh_dark, 1.0, 0.42), 1.0, shadow_vis);
        float ao = lerp(0.86, 1.0, saturate(N.y * 0.55 + 0.68));
        float ndl_key = saturate(dot(N, L_key));
        float ndl_fill = saturate(dot(N, L_fill) * 0.6 + 0.4);
        float ndl_rim = saturate(dot(N, L_rim));
        float ndl_st = saturate(dot(N, L_stage) * 0.65 + 0.35);
        float3 hemi = lerp(float3(0.18, 0.19, 0.23), float3(0.36, 0.35, 0.35), N.y * 0.5 + 0.5) * ao;
        float3 diff = hemi + key_col_spot.rgb * ndl_key * 0.82 * sw + fill_col_haze.rgb * ndl_fill * 0.34 + float3(0.65, 0.72, 0.88) * ndl_rim * 0.22 + stage_col * ndl_st * 0.38;
        float alb_l = saturate(dot(albedo, float3(0.299, 0.587, 0.114)) * 2.2);
        float fres = pow(1.0 - NdotV, 3.8) * lerp(0.015, 0.055, alb_l) * rim_scale;
        float3 rim_col = lerp(float3(0.84, 0.88, 0.96), albedo * 1.1, 0.45);
        lit = albedo * diff * spot_w * light_tint
            + spec_tint * (spec_k * 0.16 * sw + spec_r * 0.08) * light_tint
            + rim_col * fres * light_tint;
    } else if (kind == 1) {
        // Matte diffuse shading for N64 wrestler textures (no glossy/plastic sheen on skin or hair).
        float sw = lerp(lerp(sh_dark, 1.0, 0.48), 1.0, shadow_vis);
        float ao = lerp(0.88, 1.0, saturate(N.y * 0.50 + 0.70));
        float hemi_mod = lerp(0.91, 1.09, N.y * 0.5 + 0.5) * ao;
        float key_mod = lerp(0.94, 1.09, saturate(dot(N, L_key) * 0.5 + 0.5));
        float ndl_st = saturate(dot(N, L_stage) * 0.65 + 0.35);
        lit = albedo * ((hemi_mod * key_mod * spot_w * sw) * lerp(float3(1,1,1), key_col_spot.rgb, 0.35) + stage_col * ndl_st * 0.28);
    } else {
        float sa = lerp(sh_dark, 1.0, shadow_vis);
        float ao = lerp(0.90, 1.0, saturate(N.y * 0.45 + 0.75));
        float hemi_mod = lerp(0.88, 1.05, N.y * 0.5 + 0.5) * ao;
        float key_mod = lerp(0.93, 1.06, saturate(dot(N, L_key) * 0.5 + 0.5));
        float dist_spec = saturate(1.0 - (dist - 650.0) / 900.0);
        float matte_spec = saturate((0.88 - rough) / 0.38);
        float alb_spec = saturate(dot(albedo, float3(0.299, 0.587, 0.114)) * 5.0 + 0.10);
        float mat_mod = 1.0;
        if (has_w > 0.5 && N.y > 0.90 && abs(wpos.x) < 168.0 && abs(wpos.z) < 168.0) {
            float weave_fade = saturate(1.0 - (dist - 220.0) / 520.0);
            float weave = sin(wpos.x * 1.85) * sin(wpos.z * 1.85);
            mat_mod = 1.0 + weave * 0.022 * weave_fade;
        }
        float ndl_st = saturate(dot(N, L_stage) * 0.5 + 0.5);
        float3 st_bounce = stage_col * (ndl_st * 0.22 * dist_spec * alb_spec);
        lit = albedo * ((hemi_mod * key_mod * spot_a * sa * mat_mod) * lerp(float3(1,1,1), key_col_spot.rgb, 0.25) + st_bounce)
            + spec_tint * (spec_k * 0.36 * shadow_vis * dist_spec * matte_spec * alb_spec) * light_tint
            + stage_col * (spec_st * 0.26 * dist_spec * matte_spec * alb_spec);
        if (has_w > 0.5 && in_match > 0.5 && fill_col_haze.w > 0.001) {
            float haze = saturate((dist - 1800.0) / 4200.0) * fill_col_haze.w;
            float lit_mask = saturate(dot(lit, float3(0.299, 0.587, 0.114)) * 8.0);
            float3 haze_col = haze_col_dirx.rgb * light_tint;
            lit = lerp(lit, haze_col, haze * lit_mask);
        }
    }
    return float4(max(lit, 0.0), saturate(a_));
}
float4 ps_shape(VO i) : SV_Target { ps(i); return float4(0, 0, 0, 1); }     // (a sign's shape: written, full, where its picture isn't see-through)
struct VO_INST { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR0; float4 rec : TEXCOORD1; };
float4 unpack_rgba8(uint p) {
    return float4(float(p & 255u), float((p >> 8u) & 255u), float((p >> 16u) & 255u), float((p >> 24u) & 255u)) * (1.0 / 255.0);
}
VO_INST vs_inst(VI v, uint inst_id : SV_InstanceID) {
    VO_INST o;
    CrowdInstData ci = crowd_insts[pc.inst_base + inst_id];
    float3 p = lerp(v.pp, v.p, blend);
    float px = p.x * ci.scale_k.x;
    float py = ci.scale_k.z + (p.y - ci.scale_k.z) * ci.scale_k.y;
    float pz = p.z * ci.scale_k.x;
    float c = cos(ci.pos_yaw.w), sn = sin(ci.pos_yaw.w);
    float X = px * c + pz * sn + ci.pos_yaw.x;
    float Y = py + ci.pos_yaw.y;
    float Z = -px * sn + pz * c + ci.pos_yaw.z;
    float3 lp = float3(-X, -Y, Z) * ci.scale_k.w;
    float4 q = mul(float4(lp, 1), xfm[v.xf].m);
    q.x = q.x * vpx.x + q.w * vpx.z; q.y = q.y * vpx.y + q.w * vpx.w; q.z = (q.z + q.w) * 0.5; q.xy *= shape_;
    o.pos = q; o.uv = v.st * uvx.xy + uvx.zw;
    float4 itint = unpack_rgba8(ci.tint_rgba);
    o.col = float4(v.c.rgb * itint.rgb, 1.0);
    if (v.c.a < 0.17)      o.rec = float4(unpack_rgba8(ci.pants_rgba).rgb, itint.a);
    else if (v.c.a < 0.50) o.rec = float4(unpack_rgba8(ci.hair_rgba).rgb,  itint.a);
    else if (v.c.a < 0.83) o.rec = float4(unpack_rgba8(ci.shirt_rgba).rgb, itint.a);
    else                   o.rec = float4(1, 1, 1, 0);
    return o;
}
float4 ps_inst(VO_INST i) : SV_Target {
    float4 t = tex.Sample(smp, i.uv);
    float m = saturate((1.0 - t.a) * 2.0) * i.rec.a;
    float lum = dot(t.rgb, float3(0.299, 0.587, 0.114));
    float sh = lerp(0.22, 1.12, saturate(pow(max(lum, 0.001), 0.58) * 1.12));
    float3 rc = saturate(i.rec.rgb * sh);
    return float4(saturate(lerp(t.rgb, rc, m) * i.col.rgb), 1.0);
}
