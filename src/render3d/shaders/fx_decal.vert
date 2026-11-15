#version 450
// [U-667] Ground decals: each instance is a box round a decal; its back faces are drawn (never cut by the camera, even inside it) and
// the fragment shader paints the ground the box holds.
#include "fx.glsl"
#include "fx_decal.glsl"
#ifdef EM_MSL  // (Metal, SDL's slot order: the uniform buffers first, then the storage buffers — tools/build_shaders.py --msl)
layout(std430, set = 0, binding = 2) readonly buffer Decals { Decal d[]; } decals;
#else
layout(std430, set = 0, binding = 0) readonly buffer Decals { Decal d[]; } decals;
#endif
layout(set = 1, binding = 0, std140) uniform FxU { FxFrame f; };
layout(set = 1, binding = 1, std140) uniform First { uvec4 first; } first;  // x = the first decal of this draw
layout(location = 0) flat out uint v_idx;
const vec3 kBox[36] = vec3[](
    vec3(1, -1, -1), vec3(1, 1, -1), vec3(1, 1, 1), vec3(1, -1, -1), vec3(1, 1, 1), vec3(1, -1, 1),
    vec3(-1, -1, -1), vec3(-1, 1, 1), vec3(-1, 1, -1), vec3(-1, -1, -1), vec3(-1, -1, 1), vec3(-1, 1, 1),
    vec3(-1, 1, -1), vec3(-1, 1, 1), vec3(1, 1, -1), vec3(1, 1, -1), vec3(-1, 1, 1), vec3(1, 1, 1),
    vec3(-1, -1, -1), vec3(1, -1, -1), vec3(-1, -1, 1), vec3(1, -1, -1), vec3(1, -1, 1), vec3(-1, -1, 1),
    vec3(-1, -1, 1), vec3(1, -1, 1), vec3(1, 1, 1), vec3(-1, -1, 1), vec3(1, 1, 1), vec3(-1, 1, 1),
    vec3(-1, -1, -1), vec3(1, 1, -1), vec3(1, -1, -1), vec3(-1, -1, -1), vec3(-1, 1, -1), vec3(1, 1, -1));
void main() {
    v_idx = first.first.x + uint(gl_InstanceIndex);
    Decal d = decals.d[v_idx];
    vec3 c = vec3(d.box.x, (d.span.x + d.span.y) * 0.5, d.box.y), h = vec3(d.box.z, (d.span.y - d.span.x) * 0.5, d.box.w);
    gl_Position = f.view_proj * vec4(c + kBox[gl_VertexIndex % 36] * h, 1.0);
}
