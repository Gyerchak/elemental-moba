#version 450
// [U-667] The ground: one mesh from the map's cells (heights from the elevation levels), drawn in chunks.
#include "common.glsl"
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec4 a_nrm;
layout(set = 1, binding = 0, std140) uniform FrameU { Frame f; };
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_nrm;
void main() {
    v_world = a_pos;
    v_nrm = a_nrm.xyz;
    gl_Position = f.view_proj * vec4(a_pos, 1.0);
}
