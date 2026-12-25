#version 450
// Enhanced mode, the scene's vertex shader (Vulkan). arcade_view_d3d12.cpp's vs_enh, line for line.
//
// What it is given (arcade_view_vulkan.cpp's pipeline layout, unchanged):
//   set 0, binding 0   the frame's matrices: a clip matrix and a world matrix each (std430, 128 bytes)
//   set 0, binding 1   every draw's constants, DrawCB (160 bytes), indexed by the push constant `draw`
//   push constants     blend (how far between the last two game updates), the picture's shape, the draw's number
// The matrices are the reader's row-major float[16], used by HLSL as mul(v, M). Read here as a column-major mat4 the same
// 16 floats are that matrix transposed, so M * v gives the same four numbers: nothing is transposed by hand.
//
// VK_FLIP_Y 1 (default): the shader turns clip-space y over itself, which is what dxc -fvk-invert-y does to the project's own
// .vk.hlsl vertex shaders. Build with -DVK_FLIP_Y=0 only if your render interface flips the viewport instead.
#ifndef VK_FLIP_Y
#define VK_FLIP_Y 1
#endif

layout(location = 0) in vec3 in_p;      // POSITION      the point this update
layout(location = 1) in vec3 in_pp;     // TEXCOORD1     the point last update
layout(location = 2) in vec2 in_st;     // TEXCOORD0
layout(location = 3) in vec4 in_c;      // COLOR0        the game's shade
layout(location = 4) in uint in_xf;     // BLENDINDICES  which matrix
layout(location = 5) in vec3 in_n;      // NORMAL

struct XfM { mat4 m; mat4 w; };
struct DrawCB { vec4 uvx; vec4 vpx; vec4 prim; vec4 env; ivec4 cc[4]; vec4 zx; vec4 mtl; };
layout(std430, set = 0, binding = 0) readonly buffer XfBuf { XfM xfm[]; };
layout(std430, set = 0, binding = 1) readonly buffer DrawBuf { DrawCB draws[]; };
#ifdef INSTANCED
struct CrowdInstData { vec4 pos_yaw; vec4 scale_k; uint tint_rgba; uint shirt_rgba; uint hair_rgba; uint pants_rgba; };
layout(std430, set = 0, binding = 3) readonly buffer CrowdInstBuf { CrowdInstData crowd_insts[]; };
#endif
layout(push_constant) uniform PushC { float blend; float sx; float sy; float unused_; uint draw; uint inst_base; } pc;

layout(location = 0) out vec2 o_uv;
layout(location = 1) out vec4 o_col;
layout(location = 2) out vec4 o_wpos;   // xyz the world position, w 1 when the matrix has a world part
#ifdef INSTANCED
layout(location = 3) out vec4 o_rec;
#else
layout(location = 3) out vec3 o_wnrm;
#endif

void main() {
    vec4 zx = draws[pc.draw].zx;
    vec4 vpx = draws[pc.draw].vpx;
    vec4 uvx = draws[pc.draw].uvx;
    vec3 lp = mix(in_pp, in_p, pc.blend);
#ifdef INSTANCED
    CrowdInstData ci = crowd_insts[pc.inst_base + uint(gl_InstanceIndex)];
    float px = lp.x * ci.scale_k.x;
    float py = ci.scale_k.z + (lp.y - ci.scale_k.z) * ci.scale_k.y;
    float pz = lp.z * ci.scale_k.x;
    float cs = cos(ci.pos_yaw.w), sn = sin(ci.pos_yaw.w);
    float X = px * cs + pz * sn + ci.pos_yaw.x;
    float Y = py + ci.pos_yaw.y;
    float Z = -px * sn + pz * cs + ci.pos_yaw.z;
    lp = vec3(-X, -Y, Z) * ci.scale_k.w;
#endif
    vec4 q = xfm[in_xf].m * vec4(lp, 1.0);
#ifndef INSTANCED
    // (a see-through draw pulled zx.y units toward the eye, never past the near plane: as vs)
    if (zx.y > 0.0 && q.w > 0.0) {
        float s = min(zx.y * zx.w / q.w, 0.5);
        float n = q.z + q.w;
        s = n > 0.0 ? min(s, 0.9 * n / (n - zx.z)) : 0.0;
        q = q * (1.0 - s) + vec4(0.0, 0.0, zx.z, 0.0) * s;
    }
#endif
    q.x = q.x * vpx.x + q.w * vpx.z;
    q.y = q.y * vpx.y + q.w * vpx.w;
    q.z = (q.z + q.w) * 0.5;
    q.xy *= vec2(pc.sx, pc.sy);
    o_uv = in_st * uvx.xy + uvx.zw;
#ifdef INSTANCED
    vec4 itint = unpackUnorm4x8(ci.tint_rgba);
    o_col = vec4(in_c.rgb * itint.rgb, 1.0);
    if (in_c.a < 0.17)      o_rec = vec4(unpackUnorm4x8(ci.pants_rgba).rgb, itint.a);
    else if (in_c.a < 0.50) o_rec = vec4(unpackUnorm4x8(ci.hair_rgba).rgb,  itint.a);
    else if (in_c.a < 0.83) o_rec = vec4(unpackUnorm4x8(ci.shirt_rgba).rgb, itint.a);
    else                    o_rec = vec4(unpackUnorm4x8(ci.hair_rgba).rgb,  0.0);
#else
    o_col = in_c;
#endif
    mat4 W = xfm[in_xf].w;
    float has_w = W[3][3] > 0.5 ? 1.0 : 0.0;
    vec4 wp = W * vec4(lp, 1.0);
    o_wpos = vec4(wp.xyz, has_w);
#ifndef INSTANCED
    o_wnrm = has_w > 0.5 ? mat3(W) * in_n : in_n;
#endif
#if VK_FLIP_Y
    q.y = -q.y;
#endif
    gl_Position = q;
}
