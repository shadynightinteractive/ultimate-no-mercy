#version 450
// Enhanced mode, the shadow map's vertex shader (Vulkan). arcade_view_d3d12.cpp's vs_shadow, line for line.
// Draws the men (kinds 1 and 6) as the overhead key light sees them: light_vp is build_light_vp's matrix, an orthographic
// box snapped to the shadow map's texels. A part whose matrix has no world part (w[3][3] 0) is put outside the box.
// The depth-only pipeline uses this alone; a cut-out (hair cards) adds vk_enhanced.frag built with -DSHADOW_ALPHA.
// No depth bias is set on these pipelines: all of it is the receiver's (vk_enhanced.frag, shadow_at).
#ifndef VK_FLIP_Y
#define VK_FLIP_Y 1
#endif

layout(location = 0) in vec3 in_p;
layout(location = 1) in vec3 in_pp;
layout(location = 2) in vec2 in_st;
layout(location = 4) in uint in_xf;

struct XfM { mat4 m; mat4 w; };
layout(std430, set = 0, binding = 0) readonly buffer XfBuf { XfM xfm[]; };
layout(std430, set = 0, binding = 2) readonly buffer SceneLight {
    vec4 eye_match;
    vec4 ent_light;
    vec4 enh_params;
    vec4 key_col_spot;
    vec4 fill_col_haze;
    vec4 haze_col_dirx;
    vec4 key_dir_yz;
    vec4 tron_bounce;
    vec4 tron_pos_sweat;
    mat4 light_vp;
} sl;
layout(push_constant) uniform PushC { float blend; float sx; float sy; float unused_; uint draw; } pc;

layout(location = 0) out vec2 o_uv;

void main() {
    mat4 W = xfm[in_xf].w;
    if (W[3][3] < 0.5) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        o_uv = vec2(0.0, 0.0);
        return;
    }
    o_uv = in_st;
    vec3 lp = mix(in_pp, in_p, pc.blend);
    vec4 wp = W * vec4(lp, 1.0);
    vec4 q = sl.light_vp * vec4(wp.xyz, 1.0);
#if VK_FLIP_Y
    q.y = -q.y;
#endif
    gl_Position = q;
}
