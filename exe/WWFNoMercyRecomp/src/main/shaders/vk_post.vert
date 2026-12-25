#version 450
// Enhanced mode, the post passes' vertex shader (Vulkan): one triangle over the whole target, no vertex buffer.
// arcade_view_d3d12.cpp's HLSL_ENH_POST vs. uv (0,0) is the picture's top left on both backends.
#ifndef VK_FLIP_Y
#define VK_FLIP_Y 1
#endif

layout(location = 0) out vec2 o_uv;

void main() {
    vec2 uv = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    o_uv = uv;
    vec4 q = vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
#if VK_FLIP_Y
    q.y = -q.y;
#endif
    gl_Position = q;
}
