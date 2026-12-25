# Enhanced mode's Vulkan shaders: GLSL -> SPIR-V -> a C header each, as arcade_view_vulkan.cpp includes them.
#
# Put this file and the five shaders (vk_enhanced.vert, vk_enhanced.frag, vk_shadow.vert, vk_post.vert, vk_post.frag) in
# src/main/shaders, and in the CMakeLists.txt that builds arcade_view_vulkan.cpp (where ARCADE_VIEW_BACKEND is vulkan):
#
#     include(src/main/shaders/vk_enhanced_shaders.cmake)
#     add_dependencies(<the game's target> vk_enhanced_shaders)
#     target_include_directories(<the game's target> PRIVATE ${VK_ENH_SPV_DIR})
#
# Needs glslangValidator (the Vulkan SDK has it; on Linux the package is glslang-tools or glslang).
# Each header is what `glslangValidator --vn <name>` writes:  const uint32_t <name>[] = { ... };
#
# VK_ENH_FLIP_Y: 1 (default) the shaders turn clip-space y over themselves, which is what dxc -fvk-invert-y does to the
# project's own .vk.hlsl vertex shaders. Set 0 only if your render interface flips the viewport instead. Wrong, and Enhanced
# mode's 3D scene is upside down under a HUD that is the right way up: the one thing to look at on the first run.

find_program(GLSLANG_VALIDATOR NAMES glslangValidator glslang HINTS "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/Bin" REQUIRED)
set(VK_ENH_FLIP_Y 1 CACHE STRING "Enhanced mode's Vulkan shaders turn clip-space y over themselves (1) or leave it to the viewport (0)")
set(VK_ENH_SRC_DIR "${CMAKE_CURRENT_LIST_DIR}")
set(VK_ENH_SPV_DIR "${CMAKE_CURRENT_BINARY_DIR}/vk_enhanced_spv")
file(MAKE_DIRECTORY "${VK_ENH_SPV_DIR}")
set(VK_ENH_SPV_HEADERS "")

# vk_enh_shader(<source> <stage> <name> [-D...])  ->  ${VK_ENH_SPV_DIR}/<name>.spv.h holding spv_<name>[]
function(vk_enh_shader SRC STAGE NAME)
    set(out "${VK_ENH_SPV_DIR}/${NAME}.spv.h")
    add_custom_command(
        OUTPUT "${out}"
        COMMAND "${GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -S ${STAGE} -DVK_FLIP_Y=${VK_ENH_FLIP_Y} ${ARGN}
                --vn spv_${NAME} -o "${out}" "${VK_ENH_SRC_DIR}/${SRC}"
        DEPENDS "${VK_ENH_SRC_DIR}/${SRC}"
        COMMENT "Enhanced mode shader ${NAME} (${SRC} ${ARGN})"
        VERBATIM)
    set(VK_ENH_SPV_HEADERS ${VK_ENH_SPV_HEADERS} "${out}" PARENT_SCOPE)
endfunction()

vk_enh_shader(vk_enhanced.vert vert vk_enh_vs)
vk_enh_shader(vk_enhanced.frag frag vk_enh_ps)
vk_enh_shader(vk_enhanced.vert vert vk_enh_vs_inst   -DINSTANCED)
vk_enh_shader(vk_enhanced.frag frag vk_enh_ps_inst   -DINSTANCED)
vk_enh_shader(vk_enhanced.frag frag vk_enh_screen    -DENH_SCREEN)
vk_enh_shader(vk_enhanced.frag frag vk_shadow_alpha  -DSHADOW_ALPHA)
vk_enh_shader(vk_shadow.vert   vert vk_shadow_vs)
vk_enh_shader(vk_post.vert     vert vk_post_vs)
vk_enh_shader(vk_post.frag     frag vk_bloom_extract -DPASS_BLOOM_EXTRACT)
vk_enh_shader(vk_post.frag     frag vk_bloom_blur    -DPASS_BLOOM_BLUR)
vk_enh_shader(vk_post.frag     frag vk_tonemap       -DPASS_TONEMAP)

add_custom_target(vk_enhanced_shaders DEPENDS ${VK_ENH_SPV_HEADERS})
