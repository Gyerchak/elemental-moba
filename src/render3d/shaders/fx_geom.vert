#version 450
// [U-667] Effect geometry made on the CPU every frame: ribbons and trails (strips along a path, facing the eye), lightning beams, and
// effect meshes (rock shards, ice spikes, shields). Already in world units.
#include "fx.glsl"
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_col;
layout(location = 3) in vec4 a_nrm;
layout(location = 4) in uvec4 a_info;
layout(set = 1, binding = 0, std140) uniform FxU { FxFrame f; };
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec2 v_uv;
layout(location = 2) out vec4 v_col;
layout(location = 3) out vec3 v_nrm;
layout(location = 4) flat out uvec4 v_info;
void main() {
    v_world = a_pos, v_uv = a_uv, v_col = a_col, v_nrm = a_nrm.xyz, v_info = a_info;
    gl_Position = f.view_proj * vec4(a_pos, 1.0);
}
