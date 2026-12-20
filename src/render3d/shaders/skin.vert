#version 450
// [U-667] Skinned models (GPU skinning): each corner follows up to four joints of its instance's skeleton; the joints' matrices for
// this frame lie in one storage buffer, the instance says where its skeleton starts.
#include "common.glsl"
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec4 a_nrm;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec4 a_col;
layout(location = 4) in vec4 a_extra;
layout(location = 5) in vec4 i_m0;
layout(location = 6) in vec4 i_m1;
layout(location = 7) in vec4 i_m2;
layout(location = 8) in vec4 i_tint;
layout(location = 9) in vec4 i_team;
layout(location = 10) in uvec2 i_misc;  // x = the first joint of this instance
layout(location = 11) in uvec4 a_joints;
layout(location = 12) in vec4 a_weights;
#ifdef EM_MSL  // (Metal, SDL's slot order: the uniform buffers first, then the storage buffers — tools/build_shaders.py --msl)
layout(std430, set = 0, binding = 1) readonly buffer Joints { vec4 rows[]; } joints;
#else
layout(std430, set = 0, binding = 0) readonly buffer Joints { vec4 rows[]; } joints;  // 3 rows per joint
#endif
layout(set = 1, binding = 0, std140) uniform FrameU { Frame f; };
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_nrm;
layout(location = 2) out vec2 v_uv;
layout(location = 3) out vec4 v_col;
layout(location = 4) out vec4 v_extra;
layout(location = 5) out vec4 v_tint;
layout(location = 6) out vec4 v_team;
void main() {
    vec4 sp = vec4(a_pos, 1.0), sn = vec4(a_nrm.xyz, 0.0);
    // [U-777] A mixed GLB can have unweighted static parts alongside its rig.
    if (dot(a_weights, vec4(1.0)) > 0.0) {
        vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0);
        for (int k = 0; k < 4; ++k) {
            uint j = (i_misc.x + a_joints[k]) * 3u;
            r0 += joints.rows[j] * a_weights[k], r1 += joints.rows[j + 1u] * a_weights[k], r2 += joints.rows[j + 2u] * a_weights[k];
        }
        sp = vec4(dot(r0, sp), dot(r1, sp), dot(r2, sp), 1.0);
        // Inverse transpose of blended joint rows, with a fallback for
        // a collapsed joint blend. The fragment shader supplies unit length.
        vec3 c0 = cross(r1.xyz, r2.xyz), c1 = cross(r2.xyz, r0.xyz), c2 = cross(r0.xyz, r1.xyz);
        float det = dot(r0.xyz, c0);
        vec3 normal = abs(det) > 1e-8
            ? vec3(dot(c0, sn.xyz), dot(c1, sn.xyz), dot(c2, sn.xyz)) / det
            : sn.xyz;
        sn = vec4(normal, 0.0);
    }
    v_world = vec3(dot(i_m0, sp), dot(i_m1, sp), dot(i_m2, sp));
    v_nrm = vec3(dot(i_m0, sn), dot(i_m1, sn), dot(i_m2, sn));
    v_uv = a_uv, v_col = a_col, v_extra = a_extra, v_tint = i_tint, v_team = i_team;
    gl_Position = vertexPosition(f, v_world);
}
