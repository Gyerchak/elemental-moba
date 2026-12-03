#version 450
// [U-667] Blended effect geometry (ribbons, beams, see-through meshes): its pattern, soft where it meets the opaque world, the fog of
// war / night over it.
#include "fx.glsl"
#include "fx_geom.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec2 v_uv;
layout(location = 2) in vec4 v_col;
layout(location = 3) in vec3 v_nrm;
layout(location = 4) flat in uvec4 v_info;
layout(location = 0) out vec4 o_color;
layout(set = 2, binding = 0) uniform sampler2D u_depth;
layout(set = 2, binding = 1) uniform sampler2D u_light;
layout(set = 2, binding = 2) uniform sampler2D u_pic;  // a skill's own picture (pattern 6), else white
layout(set = 3, binding = 0, std140) uniform FxU { FxFrame f; };
void main() {
    vec4 c = fx_geom(f, v_uv, v_col, v_nrm, v_info, v_world, u_pic);
    c.a *= fx_soft(f, u_depth, gl_FragCoord, float(v_info.y) * 4.0);
    if (c.a <= 0.002) discard;
    o_color = fx_out(fx_place(f, c.rgb, v_world, u_light, float(v_info.w & 1u)), c.a, (v_info.w & 1u) != 0u);  // ([U-760])
}
