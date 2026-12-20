#version 450
// [U-773] Share the normal vertex shaders, including animation and foliage movement.
layout(location = 2) in vec2 v_uv;
layout(location = 3) in vec4 v_col;
layout(location = 5) in vec4 v_tint;
layout(location = 0) out float height;
layout(set = 2, binding = 0) uniform sampler2D u_tex;
layout(set = 3, binding = 0, std140) uniform Part { vec4 p; } part;
void main() {
    if (v_tint.a < 0.5 || (part.p.x > 0.0 && texture(u_tex, v_uv).a * v_col.a < part.p.x)) discard;
    height = gl_FragCoord.z;
}
