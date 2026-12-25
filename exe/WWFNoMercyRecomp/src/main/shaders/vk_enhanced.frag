#version 450
// Enhanced mode, the scene's pixel shader (Vulkan). arcade_view_d3d12.cpp's ps_enh, statement for statement: the same
// constants, the same order, so the two backends can be read side by side and give the same picture.
//
// One file, three modules (glslangValidator -D...):
//   (nothing)        ps_enh            the lit scene, into the 4x HDR16F target
//   -DENH_SCREEN     ps_screen_enh     the Titantron's live picture, emissive
//   -DSHADOW_ALPHA   ps_shadow_alpha   the shadow pass's cut-out (hair cards): depth only, no colour written
//
// What it is given (arcade_view_vulkan.cpp):
//   set 0, binding 1   every draw's constants, DrawCB, indexed by the push constant `draw`
//   set 0, binding 2   the scene's light block, 52 floats: SceneLight below, the same order as Direct3D 12's SceneLightCB
//   set 1, binding 0   the draw's picture             set 2, binding 0   how it is read (one of 18 samplers)
//   set 3, binding 0   the shadow map (D32)           set 4, binding 0   its comparison sampler (<=, smooth, white border)
//
// mtl (cb.mat): x the kind -- 0 2D/UI, 1 an N64 man, 2 arena/ring/crowd, 3 emissive (screens, glows), 5 the game's flat
// shadow blob, 6 a full-detail man (real normals) -- y roughness, z metal, w rim scale (kind 3: emissive boost).
// The reader never makes kind 4: steel is kind 2 with metal 0.25. A crowd card is kind 2 with roughness over 0.90.
//
// The HDR target's alpha is not coverage here: it is the picture's "2D" mask. This shader returns the draw's own alpha as
// ever; the pipeline's alpha blend turns it into the mask (3D draws: dst * (1 - a); kind 0 draws: a + dst * (1 - a)).
// vk_post.frag's tone map shows a pixel whose mask is 1 exactly as the game coloured it.

struct DrawCB { vec4 uvx; vec4 vpx; vec4 prim; vec4 env; ivec4 cc[4]; vec4 zx; vec4 mtl; };
layout(std430, set = 0, binding = 1) readonly buffer DrawBuf { DrawCB draws[]; };
layout(push_constant) uniform PushC { float blend; float sx; float sy; float unused_; uint draw; uint inst_base; } pc;
layout(set = 1, binding = 0) uniform texture2D tex0;
layout(set = 2, binding = 0) uniform sampler smp;

#if defined(SHADOW_ALPHA)

layout(location = 0) in vec2 i_uv;      // (vk_shadow.vert's: the point's own st)

void main() {
    vec4 uvx = draws[pc.draw].uvx;
    float a_ = texture(sampler2D(tex0, smp), i_uv * uvx.xy + uvx.zw).a;
    if (a_ < max(0.02, draws[pc.draw].zx.x)) discard;
}

#elif defined(ENH_SCREEN)

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 frag;

void main() {
    vec3 c = pow(clamp(texture(sampler2D(tex0, smp), i_uv).rgb, 0.0, 1.0), vec3(2.2));
    frag = vec4(c * 1.32, 1.0);
}

#else

layout(std430, set = 0, binding = 2) readonly buffer SceneLight {
    vec4 eye_match;         // xyz the eye, w 1 in a match
    vec4 ent_light;         // rgb the entrance light, w how dark a cast shadow is
    vec4 enh_params;        // y 1 when the shadow map is drawn, z the PCF disk's radius in uv, w the spot's inner level
    vec4 key_col_spot;      // rgb the key light, w the spot's outer level
    vec4 fill_col_haze;     // rgb the fill light, w the haze's strength
    vec4 haze_col_dirx;     // rgb the haze, w the key's direction x
    vec4 key_dir_yz;        // xy the key's direction y z
    vec4 tron_bounce;       // rgb the stage's bounce, w its strength
    vec4 tron_pos_sweat;    // xyz where the stage's screen is
    mat4 light_vp;          // the shadow map's view x projection
} sl;
layout(set = 3, binding = 0) uniform texture2D shadow_map;
layout(set = 4, binding = 0) uniform samplerShadow smp_cmp;

layout(location = 0) in vec2 i_uv;
layout(location = 1) in vec4 i_col;
layout(location = 2) in vec4 i_wpos;
#ifdef INSTANCED
layout(location = 3) in vec4 i_rec;
#else
layout(location = 3) in vec3 i_wnrm;
#endif
layout(location = 0) out vec4 frag;

float sat(float x) { return clamp(x, 0.0, 1.0); }
vec3 sat(vec3 x) { return clamp(x, 0.0, 1.0); }
float luma_(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// The N64's colour combiner, two cycles of (a - b) * c + d: as ps.
vec3 ca(int k, vec3 c, vec4 t, vec4 s) {
    if (k == 0) return c;
    if (k == 1 || k == 2) return t.rgb;
    if (k == 3) return draws[pc.draw].prim.rgb;
    if (k == 4) return s.rgb;
    if (k == 5) return draws[pc.draw].env.rgb;
    if (k == 6) return vec3(1.0);
    return vec3(0.0);
}
vec3 cc_(int k, vec3 c, float a_, vec4 t, vec4 s) {
    if (k == 0) return c;
    if (k == 1 || k == 2) return t.rgb;
    if (k == 3) return draws[pc.draw].prim.rgb;
    if (k == 4) return s.rgb;
    if (k == 5) return draws[pc.draw].env.rgb;
    if (k == 7) return vec3(a_);
    if (k == 8 || k == 9) return t.aaa;
    if (k == 10) return draws[pc.draw].prim.aaa;
    if (k == 11) return s.aaa;
    if (k == 12) return draws[pc.draw].env.aaa;
    return vec3(0.0);
}
vec3 cd(int k, vec3 c, vec4 t, vec4 s) {
    if (k == 0) return c;
    if (k == 1 || k == 2) return t.rgb;
    if (k == 3) return draws[pc.draw].prim.rgb;
    if (k == 4) return s.rgb;
    if (k == 5) return draws[pc.draw].env.rgb;
    if (k == 6) return vec3(1.0);
    return vec3(0.0);
}
float aa(int k, float a_, vec4 t, vec4 s) {
    if (k == 0) return a_;
    if (k == 1 || k == 2) return t.a;
    if (k == 3) return draws[pc.draw].prim.a;
    if (k == 4) return s.a;
    if (k == 5) return draws[pc.draw].env.a;
    if (k == 6) return 1.0;
    return 0.0;
}
float ac(int k, vec4 t, vec4 s) {
    if (k == 1 || k == 2) return t.a;
    if (k == 3) return draws[pc.draw].prim.a;
    if (k == 4) return s.a;
    if (k == 5) return draws[pc.draw].env.a;
    return 0.0;
}

const vec2 disk[12] = vec2[12](
    vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696,  0.457),
    vec2(-0.203,  0.621), vec2( 0.962, -0.195), vec2( 0.473, -0.480),
    vec2( 0.519,  0.767), vec2( 0.185, -0.893), vec2( 0.507,  0.064),
    vec2( 0.896,  0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));

// The cast shadow at a world point: 1 lit .. 0 shadowed, 13 comparisons each smoothed over 2 x 2 texels by the sampler.
// All the bias is here, on the receiver, measured in the shadow map's own texels, and none in the shadow pass's rasterizer
// (a slope bias there pushed a boot's steep side under the mat, and its shadow began a few units away from the boot).
//   * a part that casts (a man): moved along the normal of the side the camera sees by 1.2 texels + (the disk's radius + 1) x
//     sin(angle to the light) -- on a flat part, (radius + 1) x sin is exactly what keeps every one of the 13 taps off the
//     part itself; the sine is taken 0.35 larger (20 degrees: how far a low-poly man's smoothed normal can be off its
//     face) -- and half a texel toward the light.
//   * a part that never casts (the mat, the floor, the steps: kind 2): it is not in the shadow map, so it cannot shadow
//     itself. No offset, and 0.1 of a world unit of bias: the shadow holds up to the sole.
// The light's axes and scale come back out of light_vp: [0][0] [1][0] [2][0] its right axis / the box's half width,
// [0][2] [1][2] [2][2] its forward axis / the box's depth (HLSL's _11 _21 _31 and _13 _23 _33).
float shadow_at(vec3 wpos, vec3 Nv, bool caster) {
    vec3 ax_r = vec3(sl.light_vp[0][0], sl.light_vp[1][0], sl.light_vp[2][0]);
    vec3 ax_f = vec3(sl.light_vp[0][2], sl.light_vp[1][2], sl.light_vp[2][2]);
    float inv_R = max(length(ax_r), 1e-8), inv_dz = max(length(ax_f), 1e-8);
    float map_w = float(textureSize(sampler2DShadow(shadow_map, smp_cmp), 0).x);
    float texel_w = 2.0 / (inv_R * map_w);
    vec3 Ls = -ax_f / inv_dz;
    float ndl = abs(dot(Nv, Ls));
    float sin_t = min(1.0, sqrt(sat(1.0 - ndl * ndl)) + 0.35);
    float rad = sl.enh_params.z;
    float off_w = caster ? texel_w * (1.2 + (rad * map_w + 1.0) * sin_t) : 0.0;
    float bias_w = caster ? texel_w * 0.5 : 0.10;
    vec4 ls = sl.light_vp * vec4(wpos + Nv * off_w, 1.0);
    vec2 suv = vec2(ls.x * 0.5 + 0.5, 0.5 - ls.y * 0.5);
    if (suv.x <= 0.005 || suv.x >= 0.995 || suv.y <= 0.005 || suv.y >= 0.995 || ls.z <= 0.001 || ls.z >= 0.999) return 1.0;
    float sd = ls.z - bias_w * inv_dz;
    float sum = textureLod(sampler2DShadow(shadow_map, smp_cmp), vec3(suv, sd), 0.0);
    for (int k = 0; k < 12; k++) {
        sum += textureLod(sampler2DShadow(shadow_map, smp_cmp), vec3(suv + disk[k] * rad, sd), 0.0);
    }
    float ex = min(min(suv.x, 1.0 - suv.x), min(suv.y, 1.0 - suv.y));
    return mix(1.0, sum * (1.0 / 13.0), sat(ex * 8.0));
}

#ifdef INSTANCED
void main() {
    vec4 t = texture(sampler2D(tex0, smp), i_uv);
    float m = sat((1.0 - t.a) * 2.0) * i_rec.a;
    float lum = dot(t.rgb, vec3(0.299, 0.587, 0.114));
    float sh = mix(0.22, 1.12, sat(pow(max(lum, 0.001), 0.58) * 1.12));
    vec3 rc = sat(i_rec.rgb * sh);
    vec3 c = sat(mix(t.rgb, rc, m) * i_col.rgb);
    vec3 albedo = pow(c, vec3(2.2));
    vec3 light_tint = max(sl.ent_light.rgb, vec3(0.22, 0.22, 0.26));
    float spot_a = 1.0;
    float r2 = dot(i_wpos.xz, i_wpos.xz);
    if (i_wpos.w > 0.5 && sl.eye_match.w > 0.5) {
        float dist_xz = sqrt(r2);
        float ring_edge = max(dist_xz - 310.0, 0.0);
        float ring_f = exp(-(ring_edge * ring_edge) / (460.0 * 460.0));
        spot_a = mix(sl.key_col_spot.w, sl.enh_params.w, ring_f);
    }
    float shadow_vis = 1.0;
    if (sl.enh_params.y > 0.5 && i_wpos.w > 0.5 && r2 < 600.0 * 600.0) {
        shadow_vis = shadow_at(i_wpos.xyz, vec3(0.0, 1.0, 0.0), false);
    }
    float sa = mix(sl.ent_light.w, 1.0, shadow_vis);
    vec3 lift = pow(light_tint / max(sl.ent_light.rgb, vec3(0.08, 0.08, 0.08)), vec3(2.2));
    vec3 lit = albedo * lift * (0.97 * spot_a * sa) * mix(vec3(1.0), sl.key_col_spot.rgb, 0.25);
    // AAA broadcast figure-ground separation (matches D3D12 ps_inst_enh): spotlight isolation,
    // soft highlight clamping, progressive desaturation & cooler ambient grading, and upper-tier haze.
    if (i_wpos.w > 0.5 && sl.eye_match.w > 0.5) {
        float dist_ring = sqrt(r2);
        float depth_t = sat((dist_ring - 850.0) / 2200.0);
        float luma_c = dot(lit, vec3(0.299, 0.587, 0.114));
        float desat = mix(0.10, 0.34, depth_t);
        lit = mix(lit, vec3(luma_c) * vec3(0.95, 0.97, 1.04), desat);
        lit *= mix(0.84, 0.54, depth_t);
        float l_post = dot(lit, vec3(0.299, 0.587, 0.114));
        float l_cap = mix(0.46, 0.24, depth_t);
        if (l_post > l_cap) {
            float l_soft = l_cap + (l_post - l_cap) / (1.0 + (l_post - l_cap) * 3.0);
            lit *= (l_soft / max(l_post, 1e-4));
        }
        float haze_k = sat(depth_t * depth_t) * max(sl.fill_col_haze.w * 1.15, 0.16);
        vec3 haze_c = sl.haze_col_dirx.rgb * light_tint * 0.45;
        lit = mix(lit, haze_c, haze_k);
    }
    frag = vec4(max(lit, 0.0), 1.0);
}
#else
void main() {
    // (the derivatives first, before anything is discarded: the face normal's, and the canvas weave's own filter)
    vec3 dpx = dFdx(i_wpos.xyz), dpy = dFdy(i_wpos.xyz);
    vec2 wv = i_wpos.xz * 1.85;
    vec2 wv_fw = fwidth(wv);
    vec4 zx = draws[pc.draw].zx;
    vec4 mtl = draws[pc.draw].mtl;
    vec4 t = texture(sampler2D(tex0, smp), i_uv), s = i_col;
    vec3 c = vec3(0.0); float a_ = 0.0;
    for (int n = 0; n < 2; n++) {
        ivec4 C = draws[pc.draw].cc[n * 2], A = draws[pc.draw].cc[n * 2 + 1];
        vec3 c2 = (ca(C.x, c, t, s) - ca(C.y == 6 ? 8 : C.y, c, t, s)) * cc_(C.z, c, a_, t, s) + cd(C.w, c, t, s);
        float a2 = (aa(A.x, a_, t, s) - aa(A.y, a_, t, s)) * ac(A.z, t, s) + aa(A.w, a_, t, s);
        c = c2; a_ = a2;
    }
    if (a_ <= 1e-6 || a_ < zx.x) discard;
    int kind = int(mtl.x + 0.5);
    if (kind != 3 && a_ < 0.001) discard;
    // 0: 2D / UI inside the scene's range. The game's own colour, as Classic writes it: not made linear, not lit, no fog.
    if (kind == 0) {
        frag = vec4(sat(c), sat(a_));
        return;
    }
    vec3 albedo = pow(sat(c), vec3(2.2));
    // 3: emissive (screens, stage lights, glows): its own colour, boosted
    if (kind == 3) {
        float boost = max(mtl.w, 1.0);
        frag = vec4(albedo * boost, sat(a_));
        return;
    }
    // 5: the game's flat shadow blob: gone where the cast shadow map covers, kept (a little lighter) elsewhere
    if (kind == 5) {
        if (sl.enh_params.y > 0.5 && i_wpos.w > 0.5) {
            vec4 ls5 = sl.light_vp * vec4(i_wpos.xyz, 1.0);
            vec2 suv5 = vec2(ls5.x * 0.5 + 0.5, 0.5 - ls5.y * 0.5);
            float in_box = step(0.03, suv5.x) * step(suv5.x, 0.97) * step(0.03, suv5.y) * step(suv5.y, 0.97);
            if (in_box > 0.5) discard;
        }
        frag = vec4(albedo * 0.78, sat(a_ * 0.88));
        return;
    }
    float has_w = i_wpos.w;
    vec3 wpos = i_wpos.xyz;
    vec3 eye = sl.eye_match.xyz;
    float in_match = sl.eye_match.w;
    vec3 to_eye = has_w > 0.5 ? (eye - wpos) : vec3(0.0, 120.0, 400.0);
    float dist = max(length(to_eye), 1.0);
    vec3 V = to_eye / dist;
    float nlen2 = dot(i_wnrm, i_wnrm);
    bool has_nrm = nlen2 > 1e-4;
    vec3 N;
    if (has_nrm) {
        // Never flip smooth interpolated vertex normals by dot(N, V) < 0: grazing curves
        // (ropes, arms, shoulders, posts) legitimately pass dot(N, V) == 0 and flipping N
        // produces a razor-sharp 1-pixel lighting cutoff right across the surface.
        N = i_wnrm * inversesqrt(nlen2);
    } else if (has_w > 0.5) {
        vec3 fn = cross(dpx, dpy);
        float fnl = dot(fn, fn);
        N = fnl > 1e-8 ? fn * inversesqrt(fnl) : vec3(0.0, 1.0, 0.0);
        if (dot(N, V) < 0.0) N = -N;
    } else {
        N = vec3(0.0, 1.0, 0.0);
    }
    vec3 Nv = dot(N, V) < 0.0 ? -N : N;         // (the side the camera sees: a two-sided hair card from behind)
    float NdotV = sat(dot(Nv, V));
    float rim_ok = (has_nrm || has_w > 0.5) ? 1.0 : 0.0;
    vec3 key_dir_u = normalize(vec3(sl.haze_col_dirx.w, sl.key_dir_yz.x, sl.key_dir_yz.y));
    vec3 L_key = has_w > 0.5 ? normalize(key_dir_u * 620.0 - wpos * 0.15) : key_dir_u;
    vec3 L_fill = normalize(vec3(-0.35, 0.42, 0.84));
    vec3 L_rim = normalize(vec3(-0.22, 0.48, -0.85));
    float rough = clamp(mtl.y, 0.15, 0.95);
    float metal = sat(mtl.z);
    float alb_l = luma_(albedo);
    float spec_alb = sat(alb_l * 5.0 + 0.10);
    float spec_pow = mix(64.0, 6.0, rough);
    vec3 H_key = normalize(L_key + V);
    float spec_k = pow(sat(dot(N, H_key)), spec_pow) * mix(0.30, 0.04, rough);
    vec3 H_rim = normalize(L_rim + V);
    float spec_r = pow(sat(dot(N, H_rim)), max(spec_pow * 0.5, 4.0)) * mix(0.16, 0.02, rough);
    vec3 spec_tint = mix(sl.key_col_spot.rgb * 1.04, albedo, metal);
    vec3 light_tint = max(sl.ent_light.rgb, vec3(0.22, 0.22, 0.26));
    // (the live Titantron's and the stage's bounce light)
    vec3 to_stage = has_w > 0.5 ? (sl.tron_pos_sweat.xyz - wpos) : vec3(0.0, 220.0, 680.0);
    float stage_d2 = dot(to_stage, to_stage);
    vec3 L_stage = to_stage * inversesqrt(max(stage_d2, 1.0));
    float stage_att = (has_w > 0.5 && in_match > 0.5 && sl.enh_params.x < 0.5) ? (1.0 / (1.0 + stage_d2 * 1.1e-6)) : 0.0;
    vec3 stage_col = sl.tron_bounce.rgb * (sl.tron_bounce.w * stage_att);
    vec3 H_stage = normalize(L_stage + V);
    float spec_st = pow(sat(dot(N, H_stage)), max(spec_pow * 0.65, 6.0)) * mix(0.24, 0.03, rough);
    float spot_w = 1.0;
    float spot_a = 1.0;
    if (has_w > 0.5 && in_match > 0.5 && sl.enh_params.x < 0.5) {
        float dist_xz = sqrt(dot(wpos.xz, wpos.xz));
        float ring_edge = max(dist_xz - 310.0, 0.0);
        float ring_f = exp(-(ring_edge * ring_edge) / (460.0 * 460.0));
        float sp_in = sl.enh_params.w;
        float sp_out = sl.key_col_spot.w;
        spot_w = mix(sp_out + 0.02, sp_in + 0.04, ring_f);
        spot_a = mix(sp_out, sp_in, ring_f);
    }
    float shadow_vis = 1.0;
    if (sl.enh_params.y > 0.5 && has_w > 0.5) {
        shadow_vis = shadow_at(wpos, Nv, kind == 1 || kind == 4 || kind == 6);
    }
    float sh_dark = sl.ent_light.w;
    float rim_scale = max(mtl.w, 0.0) * rim_ok;
    float rim_f = pow(1.0 - NdotV, 3.2) * rim_scale;
    vec3 lit;
    if (kind == 6) {
        // a full-detail man: three lights by his real normals. Gloss only if materials.json asks (roughness under 0.42:
        // the default 0.44 and hair's 0.68 get none). The rim is his own colour lifted along the silhouette, not white on top.
        float sw = mix(mix(sh_dark, 1.0, 0.42), 1.0, shadow_vis);
        float ao = mix(0.86, 1.0, sat(N.y * 0.55 + 0.68));
        float ndl_key = sat(dot(N, L_key));
        float ndl_fill = sat(dot(N, L_fill) * 0.6 + 0.4);
        float ndl_rim = sat(dot(N, L_rim));
        float ndl_st = sat(dot(N, L_stage) * 0.65 + 0.35);
        vec3 hemi = mix(vec3(0.18, 0.19, 0.23), vec3(0.36, 0.35, 0.35), N.y * 0.5 + 0.5) * ao;
        vec3 diff = hemi + sl.key_col_spot.rgb * ndl_key * 0.82 * sw + sl.fill_col_haze.rgb * ndl_fill * 0.34 + vec3(0.65, 0.72, 0.88) * ndl_rim * 0.22 + stage_col * ndl_st * 0.38;
        float gloss = sat((0.42 - rough) / 0.27);
        float rim = rim_f * (0.30 + 0.70 * ndl_rim) * 0.42;
        lit = albedo * (diff * spot_w + vec3(0.86, 0.92, 1.00) * rim) * light_tint
            + spec_tint * ((spec_k * 0.16 * sw + spec_r * 0.08) * gloss * spec_alb) * light_tint;
    } else if (kind == 1) {
        // an N64 wrestler: segment-aware matte lighting (strictly ZERO specular — no plastic hair/cloth sheen).
        // Skin/face (rough ~0.72) gets a gentle soft wrap across rounded muscles; hair (rough ~0.92, rim ~0.05) stays flat matte.
        float sw = mix(mix(sh_dark, 1.0, 0.48), 1.0, shadow_vis);
        float ao = mix(0.88, 1.0, sat(N.y * 0.50 + 0.70));
        float skin_soft = sat((0.88 - rough) / 0.24);
        float hemi_mod = mix(mix(0.92, 0.90, skin_soft), mix(1.07, 1.11, skin_soft), N.y * 0.5 + 0.5) * ao;
        float key_wrap = sat((dot(N, L_key) + mix(0.35, 0.55, skin_soft)) / mix(1.35, 1.55, skin_soft));
        float key_mod = mix(mix(0.95, 0.93, skin_soft), mix(1.07, 1.11, skin_soft), key_wrap);
        float ndl_st = sat(dot(N, L_stage) * 0.65 + 0.35);
        float rim = rim_f * 0.24;
        lit = albedo * ((hemi_mod * key_mod * spot_w * sw + rim) * mix(vec3(1.0), sl.key_col_spot.rgb, 0.35) + stage_col * ndl_st * 0.28);
    } else if (kind == 4) {
        // championship belt / metallic gear: authentic metallic gold/silver specular gleam + Fresnel glint.
        float sw = mix(mix(sh_dark, 1.0, 0.45), 1.0, shadow_vis);
        float ao = mix(0.86, 1.0, sat(N.y * 0.50 + 0.68));
        float hemi_mod = mix(0.86, 1.08, N.y * 0.5 + 0.5) * ao;
        float key_mod = mix(0.88, 1.12, sat(dot(N, L_key) * 0.5 + 0.5));
        float ndl_st = sat(dot(N, L_stage) * 0.65 + 0.35);
        float fresnel = pow(1.0 - NdotV, 3.0);
        vec3 metal_spec = mix(vec3(1.0, 0.96, 0.86), albedo * 1.45 + 0.15, metal);
        float rim = rim_f * 0.32;
        lit = albedo * ((hemi_mod * key_mod * spot_w * sw + rim) * mix(vec3(1.0), sl.key_col_spot.rgb, 0.35) + stage_col * ndl_st * 0.30)
            + metal_spec * ((spec_k * 0.72 * sw + spec_r * 0.38 + fresnel * 0.16) * spec_alb) * light_tint
            + stage_col * (spec_st * 0.45 * spec_alb);
    } else if (mtl.y > 0.90) {
        // a crowd card or classic 2D arena crowd: nothing is lit by its normal, and no haze.
        // Only CPU-ent_light-multiplied crowd draws (mtl.w > 0.5) apply blackout lift.
        float sa = mix(sh_dark, 1.0, shadow_vis);
        vec3 lift = (mtl.w > 0.5) ? pow(light_tint / max(sl.ent_light.rgb, vec3(0.08, 0.08, 0.08)), vec3(2.2)) : vec3(1.0);
        lit = albedo * lift * (0.97 * spot_a * sa) * mix(vec3(1.0), sl.key_col_spot.rgb, 0.25);
    } else {
        // the arena, the ring, props. Gloss only under roughness 0.70 or on metal: the canvas (0.74) and aprons get none.
        bool is_bs = (sl.enh_params.x > 0.5 && has_w > 0.5);
        float eff_r = is_bs ? 0.80 : rough;
        float eff_m = is_bs ? 0.0 : metal;
        float max_c = max(albedo.r, max(albedo.g, albedo.b));
        float min_c = min(albedo.r, min(albedo.g, albedo.b));
        float sat_c = (max_c > 1e-4) ? ((max_c - min_c) / max_c) : 0.0;
        float bs_emissive = 0.0;
        if (is_bs) {
            if (a_ >= 0.96) {
                bool bs_floor = (Nv.y > 0.84 && wpos.y < 16.0);
                if (sat_c < 0.18 && alb_l > 0.20 && (!bs_floor || wpos.y > 12.0)) {
                    eff_r = 0.30; eff_m = 0.62;
                } else if (!bs_floor && sat_c >= 0.24 && alb_l > 0.075) {
                    eff_r = 0.36; eff_m = 0.08;
                }
            } else if (alb_l < 0.12) {
                a_ = sat(pow(max(a_, 1e-4), 0.78));
            }
            if (wpos.y > 22.0) {
                bs_emissive = sat((alb_l - 0.72) * 3.2) * 0.48
                            + sat((max_c - 0.52) * 2.4) * sat((sat_c - 0.45) * 2.5) * 0.55;
            }
        }
        float sa = mix(sh_dark, 1.0, shadow_vis);
        float ao = mix(0.90, 1.0, sat(N.y * 0.45 + 0.75));
        float hemi_mod = mix(0.88, 1.05, N.y * 0.5 + 0.5) * ao;
        float key_mod = mix(0.93, 1.06, sat(dot(N, L_key) * 0.5 + 0.5));
        float dist_spec = sat(1.0 - (dist - 650.0) / 900.0);
        float gloss = max(sat((0.70 - eff_r) / 0.25), sat(eff_m * 2.0) * step(eff_r, 0.70));
        // (the canvas's weave, gone before its period nears two pixels: it shimmered at a low camera)
        float mat_mod = 1.0;
        if (sl.enh_params.x < 0.5 && has_w > 0.5 && N.y > 0.90 && abs(wpos.x) < 168.0 && abs(wpos.z) < 168.0) {
            float weave_fade = sat(1.0 - (dist - 220.0) / 520.0) * sat(1.0 - max(wv_fw.x, wv_fw.y) * 0.9);
            mat_mod = 1.0 + sin(wv.x) * sin(wv.y) * 0.022 * weave_fade;
        }
        float ndl_st = sat(dot(N, L_stage) * 0.5 + 0.5);
        vec3 st_bounce = stage_col * (ndl_st * 0.22 * dist_spec * spec_alb);
        lit = albedo * ((hemi_mod * key_mod * spot_a * sa * mat_mod) * mix(vec3(1.0), sl.key_col_spot.rgb, is_bs ? 0.34 : 0.25) + st_bounce + bs_emissive)
            + spec_tint * (spec_k * 0.36 * shadow_vis * dist_spec * gloss * spec_alb) * light_tint
            + stage_col * (spec_st * 0.26 * dist_spec * gloss * spec_alb);
        // (the far bowl's haze: a tint that keeps the picture's contrast. It adds at most 15% of itself, so no
        //  lighting.json can lay a flat veil over the stands)
        if (sl.enh_params.x < 0.5 && has_w > 0.5 && in_match > 0.5 && sl.fill_col_haze.w > 0.001) {
            float haze = sat((dist - 1800.0) / 4200.0) * sl.fill_col_haze.w;
            vec3 hz = sl.haze_col_dirx.rgb * light_tint;
            vec3 hz_hue = clamp(hz / max(luma_(hz), 1e-4), 0.60, 1.60);
            float lit_mask = sat(luma_(lit) * 8.0);
            lit = lit * mix(vec3(1.0), hz_hue, haze) + hz * (haze * 0.15 * lit_mask);
        }
    }
    frag = vec4(max(lit, 0.0), sat(a_));
}
#endif

#endif
