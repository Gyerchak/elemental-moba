#version 450
// [U-667] The shape of an effect billboard, drawn from its quad's place (no texture): a soft glow, a flat cel disc, a ring, a flame
// (a teardrop: round end, pointed tip), a star with a thin edge, a cel puff with its shadow crescent, a spark, a fleck. Crisp edges at
// any size (anti-aliased by the pixel's own size); soft where it meets the ground or a model; the fog of war / night over it.
#include "fx.glsl"
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_col;
layout(location = 2) in vec4 v_col2;
layout(location = 3) flat in uvec4 v_info;
layout(location = 4) in vec3 v_world;
layout(location = 5) in vec2 v_half;
layout(location = 0) out vec4 o_color;
layout(set = 2, binding = 0) uniform sampler2D u_depth;  // the opaque pass's depth values (soft particles)
layout(set = 2, binding = 1) uniform sampler2D u_light;  // the fog of war / night per cell
layout(set = 3, binding = 0, std140) uniform FxU { FxFrame f; };
// coverage of a shape whose signed distance is d (< 0 inside), anti-aliased over one pixel
float cover(float d) { return clamp(0.5 - d / max(fwidth(d), 1e-5), 0.0, 1.0); }
void main() {
    uint shape = v_info.x;
    vec2 p = v_uv;
    float r = length(p);
    vec4 c = v_col;
    float a = 1.0;
    if (shape == 0u) {  // a soft glow
        float k = clamp(1.0 - r * r, 0.0, 1.0);
        a = k * k;
    } else if (shape == 1u) {  // a flat disc
        a = cover(r - 1.0);
    } else if (shape == 2u) {  // a ring (its hole: the parameter)
        float hole = float(v_info.z) / 255.0;
        a = cover(r - 1.0) * cover(hole - r);
    } else if (shape == 3u) {  // a flame / drop: the round end at the bottom, the tip at the top (in units, so it keeps its shape)
        vec2 q = vec2(p.x * v_half.x, p.y * v_half.y);
        float rw = v_half.x, yc = -v_half.y + rw, len = max(v_half.y - yc, 1e-3);
        float d = q.y < yc ? length(q - vec2(0.0, yc)) - rw : abs(q.x) - rw * pow(max(1.0 - (q.y - yc) / len, 0.0), 0.85);
        a = cover(d / rw);
    } else if (shape == 4u) {  // a star of n points, a thin edge in the second colour
        float n = max(float(v_info.z), 3.0);
        float tri = abs(fract(atan(p.y, p.x) * n / 6.2831853) * 2.0 - 1.0);
        float d = r - mix(0.42, 1.0, pow(tri, 1.6));
        a = cover(d);
        if (v_col2.a > 0.0) c = mix(c, v_col2, 1.0 - cover(-d - 0.1));
    } else if (shape == 5u) {  // a cel puff: its shadow crescent at the lower right, a lit one at the upper left
        a = cover(r - 1.0);
        vec2 s = (p - vec2(0.18, -0.22)) / vec2(0.75, 0.5);
        if (length(s) < 1.0) c.rgb = v_col2.rgb;
        if ((v_info.z & 1u) != 0u && length((p - vec2(-0.22, 0.28)) / vec2(0.55, 0.45)) < 1.0) c.rgb = mix(c.rgb, vec3(1.0), 0.28);
    } else if (shape == 6u) {  // a spark: a soft streak
        float k = clamp(1.0 - p.x * p.x, 0.0, 1.0) * clamp(1.0 - p.y * p.y, 0.0, 1.0);
        a = k;
    } else {  // a fleck: a small hard diamond
        a = cover(abs(p.x) + abs(p.y) - 1.0);
    }
    a *= c.a * fx_soft(f, u_depth, gl_FragCoord, float(v_info.y) * 4.0);
    if (a <= 0.002) discard;
    o_color = fx_out(fx_place(f, c.rgb, v_world, u_light, shape == 0u || shape == 6u ? 1.0 : 0.0), a, (v_info.w & 2u) != 0u);  // ([U-760] 2: glowing)
}
