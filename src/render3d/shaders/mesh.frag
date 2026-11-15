#version 450
// [U-667] The colour of every model (still or skinned): its texture × vertex colour, the team colour where the model marks it,
// sun + sky light, its own glow, the instance's tint, then the fog of war / night of its place.
#include "common.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_nrm;
layout(location = 2) in vec2 v_uv;
layout(location = 3) in vec4 v_col;
layout(location = 4) in vec4 v_extra;
layout(location = 5) in vec4 v_tint;
layout(location = 6) in vec4 v_team;
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;  // [U-667] the depth value again, for the effects after the opaque pass (soft particles, decals)
layout(set = 2, binding = 0) uniform sampler2D u_tex;    // the model's base colour (sRGB)
layout(set = 2, binding = 1) uniform sampler2D u_light;  // the fog of war / night per cell
layout(set = 3, binding = 0, std140) uniform FrameU { Frame f; };
layout(set = 3, binding = 1, std140) uniform Part { vec4 p; } part;  // x = alpha cut-out (0 = none), y = 1: see-through by a pattern (no MSAA)
// [U-644][U-667] a see-through unit (in a bush 75 %, invisible, a ghost): its alpha becomes covered samples (alpha to coverage with
// MSAA: depth stays right, no sorting); without MSAA an ordered 4 × 4 pattern of pixels
float bayer4(vec2 p) {
    ivec2 i = ivec2(mod(p, 4.0));
    int k[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(k[i.y * 4 + i.x]) + 0.5) / 16.0;
}
void main() {
    vec4 tex = texture(u_tex, v_uv);
    if (part.p.x > 0.0 && tex.a * v_col.a < part.p.x) discard;
    if (part.p.y > 0.5 && v_tint.a < 0.999 && v_tint.a < bayer4(gl_FragCoord.xy)) discard;
    vec3 albedo = tex.rgb * to_linear(v_col.rgb);
    float lum = dot(albedo, vec3(0.3, 0.5, 0.2));
    albedo = mix(albedo, to_linear(v_team.rgb) * (0.35 + 1.3 * lum), v_extra.x * v_team.a);  // the team colour, keeping the shading
    vec3 n = normalize(gl_FrontFacing ? v_nrm : -v_nrm);  // (a two-sided part's back is lit as its own side)
    vec3 col = shade(f, albedo, n) + albedo * v_extra.y * 2.5;
    col *= v_tint.rgb;
    o_color = vec4(to_srgb(place_light(f, col, v_world, u_light)), clamp(v_tint.a, 0.0, 1.0));
    o_depth = vec4(gl_FragCoord.z);
}
