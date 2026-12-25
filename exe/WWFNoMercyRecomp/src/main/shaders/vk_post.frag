#version 450
// Enhanced mode, the post passes' pixel shaders (Vulkan). arcade_view_d3d12.cpp's HLSL_ENH_POST, statement for statement.
//
// One file, three modules (glslangValidator -D...):
//   -DPASS_BLOOM_EXTRACT   ps_bloom_extract   the resolved HDR scene -> bloom_a, a quarter the size, soft-knee threshold
//   -DPASS_BLOOM_BLUR      ps_bloom_blur      9 taps along p0.xy; run across (bloom_a -> bloom_b) then down (bloom_b -> bloom_a)
//   -DPASS_TONEMAP         ps_tonemap         scene + bloom -> the 8-bit picture
//
// What it is given: set 1 binding 0 the pass's picture, set 2 binding 0 a smooth clamped sampler, set 3 binding 0 the bloom
// (tone map only), and 32 bytes of push constants (Direct3D 12's EnhPostCB):
//   extract   p0 = 1 / the scene's width, 1 / its height, the threshold, the knee
//   blur      p0.xy = the step in uv
//   tone map  p0 = exposure, bloom strength, saturation, how much of the old ACES curve (0: none)
//
// The scene's alpha is its "2D" mask (vk_enhanced.frag): 1 where the game drew 2D inside the scene's range or drew nothing,
// 0 where it drew the lit 3D world. A masked pixel gives no bloom and takes none, and no exposure, curve or saturation: it
// comes out the colour the game gave it, as Classic shows it.
#if !defined(PASS_BLOOM_EXTRACT) && !defined(PASS_BLOOM_BLUR) && !defined(PASS_TONEMAP)
#error "build with one of -DPASS_BLOOM_EXTRACT, -DPASS_BLOOM_BLUR, -DPASS_TONEMAP"
#endif

layout(push_constant) uniform PushP { vec4 p0; vec4 p1; } pc;
layout(set = 1, binding = 0) uniform texture2D tex0;
layout(set = 2, binding = 0) uniform sampler smp;
#if defined(PASS_TONEMAP)
layout(set = 3, binding = 0) uniform texture2D tex2;
#endif

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 frag;

#if defined(PASS_BLOOM_EXTRACT)

// (the lit part of a scene pixel: a 2D pixel gives no bloom)
vec3 lit_rgb(vec2 uv) {
    vec4 v = texture(sampler2D(tex0, smp), uv);
    return v.rgb * (1.0 - clamp(v.a, 0.0, 1.0));
}

void main() {
    vec2 d = pc.p0.xy;
    vec3 c = 0.25 * (
        lit_rgb(i_uv + vec2(-d.x, -d.y)) +
        lit_rgb(i_uv + vec2( d.x, -d.y)) +
        lit_rgb(i_uv + vec2(-d.x,  d.y)) +
        lit_rgb(i_uv + vec2( d.x,  d.y)));
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float thresh = pc.p0.z;
    float knee = pc.p0.w;
    float soft = clamp(lum - thresh + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / max(4.0 * knee, 1e-4);
    float contrib = max(soft, lum - thresh) / max(lum, 1e-4);
    frag = vec4(min(c * clamp(contrib, 0.0, 1.0), 6.0), 1.0);
}

#elif defined(PASS_BLOOM_BLUR)

const float w[5] = float[5](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);

void main() {
    vec2 step_uv = pc.p0.xy;
    vec3 sum = texture(sampler2D(tex0, smp), i_uv).rgb * w[0];
    for (int k = 1; k < 5; k++) {
        vec2 off = step_uv * float(k);
        sum += (textureLod(sampler2D(tex0, smp), i_uv + off, 0.0).rgb + textureLod(sampler2D(tex0, smp), i_uv - off, 0.0).rgb) * w[k];
    }
    frag = vec4(sum, 1.0);
}

#else

// (the old curve, kept to compare: Narkowicz's ACES fit. It lifts the middle, crushes the dark and greys the white of a
//  picture made for the screen already -- the stands' "milky" look. p0.w blends it back in)
vec3 aces(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}
// The picture's body left exactly as it is; only what is brighter than 0.80 -- the spot-lit canvas, the screens, the
// glows -- rolled off to white. The two halves meet at 0.80 with the same value and the same slope.
vec3 shoulder(vec3 x) {
    const float knee = 0.80;
    vec3 over = max(x - knee, 0.0) / (1.0 - knee);
    return min(x, knee) + (1.0 - knee) * (1.0 - exp(-over));
}

void main() {
    vec4 hdr = texture(sampler2D(tex0, smp), i_uv);
    vec3 bloom = texture(sampler2D(tex2, smp), i_uv).rgb;
    vec3 col = max((hdr.rgb + bloom * pc.p0.y) * pc.p0.x, 0.0);
    col = mix(shoulder(col), aces(col), clamp(pc.p0.w, 0.0, 1.0));
    float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = clamp(mix(vec3(lum), col, pc.p0.z), 0.0, 1.0);
    vec3 scene = pow(col, vec3(1.0 / 2.2));
    vec3 plain = clamp(hdr.rgb, 0.0, 1.0);          // (a 2D pixel: the game's own colour, untouched)
    frag = vec4(mix(scene, plain, clamp(hdr.a, 0.0, 1.0)), 1.0);
}

#endif
