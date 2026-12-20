#version 450
// [U-667] Still models, many at once (instancing): trees, rocks, buildings … each instance brings its placement matrix, tint and team colour.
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
layout(set = 1, binding = 0, std140) uniform FrameU { Frame f; };
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_nrm;
layout(location = 2) out vec2 v_uv;
layout(location = 3) out vec4 v_col;
layout(location = 4) out vec4 v_extra;
layout(location = 5) out vec4 v_tint;
layout(location = 6) out vec4 v_team;
void main() {
    vec4 p = vec4(a_pos, 1.0), n = vec4(a_nrm.xyz, 0.0);
    v_world = vec3(dot(i_m0, p), dot(i_m1, p), dot(i_m2, p));
    if (a_extra.w > 0.0 && f.mappic.z > 0.5) {
        vec2 root = vec2(i_m0.w,i_m2.w);
        float phase = dot(root,vec2(0.005,0.008));
        float gust = sin(phase+f.eye.w*1.07) + 0.37*sin(phase*2.8+f.eye.w*1.94);
        v_world.xz += f.landscape.y * a_extra.w * vec2(gust*2.55,0.95*sin(f.eye.w*1.41+phase));
    }
    v_nrm = vec3(dot(i_m0, n), dot(i_m1, n), dot(i_m2, n));
    v_uv = a_uv, v_col = a_col, v_extra = a_extra, v_tint = i_tint, v_team = i_team;
    gl_Position = vertexPosition(f, v_world);
}
