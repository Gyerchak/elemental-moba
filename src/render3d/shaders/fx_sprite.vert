#version 450
// [U-667] Effect billboards and particles, many at once (instancing): each instance is a quad that faces the eye — turned on the
// screen, stretched along a world direction (a flame pointing up, a spark flying), or lying flat on the ground.
#include "fx.glsl"
layout(location = 0) in vec4 i_pos;    // xyz = the middle, w = half width (units)
layout(location = 1) in vec4 i_axis;   // xyz = half its length along a world direction (0 = faces the eye), w = turn on the screen / yaw
layout(location = 2) in vec4 i_col;
layout(location = 3) in vec4 i_col2;
layout(location = 4) in uvec4 i_info;  // x = shape, y = soft range / 4 units, z = shape parameter, w = flags (1 = flat on the ground, [U-760] 2 = glowing: added light)
layout(location = 5) in vec4 i_extra;  // x = height / width (no axis)
layout(set = 1, binding = 0, std140) uniform FxU { FxFrame f; };
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_col;
layout(location = 2) out vec4 v_col2;
layout(location = 3) flat out uvec4 v_info;
layout(location = 4) out vec3 v_world;
layout(location = 5) out vec2 v_half;  // the quad's half width and half length (units)
const vec2 kCorner[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
void main() {
    vec2 c = kCorner[gl_VertexIndex % 6];
    float hw = i_pos.w, hl = hw * i_extra.x;
    vec3 right = f.right.xyz, up = f.up.xyz;
    float axis_len = length(i_axis.xyz);
    if ((i_info.w & 1u) != 0u) {  // lying on the ground, turned by its yaw
        right = vec3(cos(i_axis.w), 0.0, sin(i_axis.w)), up = vec3(-sin(i_axis.w), 0.0, cos(i_axis.w));
    } else if (axis_len > 1e-4) {  // long along a world direction, its face turned to the eye round that direction
        up = i_axis.xyz / axis_len, hl = axis_len;
        vec3 to_eye = f.fwd.w > 0.5 ? -f.fwd.xyz : normalize(f.eye.xyz - i_pos.xyz);
        vec3 s = cross(up, to_eye);
        right = length(s) > 1e-4 ? normalize(s) : f.right.xyz;
    } else if (i_axis.w != 0.0) {  // turned on the screen
        float cs = cos(i_axis.w), sn = sin(i_axis.w);
        vec3 r = right * cs + up * sn;
        up = up * cs - right * sn, right = r;
    }
    v_world = i_pos.xyz + right * c.x * hw + up * c.y * hl;
    v_uv = c, v_col = i_col, v_col2 = i_col2, v_info = i_info, v_half = vec2(hw, hl);
    gl_Position = f.view_proj * vec4(v_world, 1.0);
}
