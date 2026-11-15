#version 450
// [U-667] The sky's colour by direction: the horizon colour fading up into the zenith colour, the sun's disc and glow.
#include "common.glsl"
layout(location = 0) in vec2 v_ndc;
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;  // [U-667] the depth value again, for the effects after the opaque pass (soft particles, decals)
layout(set = 3, binding = 0, std140) uniform Sky { mat4 inv_view_proj; vec4 zenith; vec4 horizon; vec4 sun_dir; vec4 sun_col; } s;
void main() {
    vec4 a = s.inv_view_proj * vec4(v_ndc, 1.0, 1.0), b = s.inv_view_proj * vec4(v_ndc, 0.5, 1.0);
    vec3 dir = normalize(b.xyz / b.w - a.xyz / a.w);
    float up = clamp(dir.y, 0.0, 1.0);
    vec3 col = mix(s.horizon.rgb, s.zenith.rgb, pow(up, 0.55));
    float d = max(dot(dir, s.sun_dir.xyz), 0.0);
    col += s.sun_col.rgb * (pow(d, 900.0) * 6.0 + pow(d, 12.0) * 0.25) * s.sun_dir.w;
    o_color = vec4(to_srgb(col), 1.0);
    o_depth = vec4(0.0);
}
