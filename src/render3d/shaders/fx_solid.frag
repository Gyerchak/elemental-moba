#version 450
// [U-667] Solid effect meshes (rocks, ice spikes, metal plates) drawn with the opaque world: cel faces with an ink edge, the fog of war
// / night over them, and their depth value for the soft particles and decals after them.
#include "fx.glsl"
#include "fx_geom.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec2 v_uv;
layout(location = 2) in vec4 v_col;
layout(location = 3) in vec3 v_nrm;
layout(location = 4) flat in uvec4 v_info;
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;
layout(set = 2, binding = 0) uniform sampler2D u_light;
layout(set = 2, binding = 1) uniform sampler2D u_pic;
layout(set = 3, binding = 0, std140) uniform FxU { FxFrame f; };
void main() {
    vec3 n = gl_FrontFacing ? v_nrm : -v_nrm;
    vec4 c = fx_geom(f, v_uv, v_col, n, v_info, v_world, u_pic);
    o_color = vec4(fx_place(f, c.rgb, v_world, u_light, 0.0), 1.0);
    o_depth = vec4(gl_FragCoord.z);
}
