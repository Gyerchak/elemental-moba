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
layout(set = 2, binding = 2) uniform sampler2D u_shadow;
layout(set = 3, binding = 0, std140) uniform FrameU { Frame f; };
layout(set = 3, binding = 1, std140) uniform Part { vec4 p; } part;  // x = alpha cut-out (0 = none), y = 1: patterned transparency, z = skinned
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
    // [U-777] Broad light and half-light planes. A controlled front fill
    // keeps the eyes and face readable even under a brow or overhanging hat.
    float figure = part.p.z;
    vec3 view = normalize(f.eye.xyz - v_world);
    float facing = clamp(dot(n,view),0.0,1.0);
    float nl = dot(n,f.sun_dir.xyz);
    float penumbra = clamp(fwidth(nl)*1.12,0.10,0.32);
    float light = 0.085 + 0.39*smoothstep(0.07-penumbra,0.07+penumbra,nl)
                        + 0.32*smoothstep(0.59-penumbra,0.59+penumbra,nl)
                        + 0.13*max(nl,0.0);
    float ao = clamp(v_extra.z,0.0,1.0);
    float cover = castShade(f, v_world, u_shadow, 2.8 + (1.0-abs(nl))*f.shadow.w*1.7);
    vec3 fill = skyFill(f,n.y)*(1.0-0.46*ao);
    fill += f.sky_col.rgb * figure * (0.12+0.23*facing) * (1.0-0.35*ao);
    vec3 key = sunWash(f);
    vec3 diffuse = fill + key * light * (1.0-(0.84-0.22*figure)*cover);

    // A small neutral bounce on very saturated clothing survives the colour
    // grade. A dyed team mask and the emissive part keep their own hues.
    float chroma = max(albedo.r,max(albedo.g,albedo.b)) - min(albedo.r,min(albedo.g,albedo.b));
    float reflected = 0.085*figure*smoothstep(0.33,0.78,chroma)*(1.0-v_extra.x*v_team.a);
    vec3 lit = mix(albedo,vec3(lum),reflected) * diffuse;
    float rim = (1.0-smoothstep(0.14,0.50,facing))*smoothstep(-0.02,0.64,nl);
    lit += key * (0.023+0.20*albedo)*vec3(1.0,0.85,0.62)*rim*(1.0-cover);

    // A tapered ink edge inside the silhouette, narrower in close views.
    float width = clamp(0.14 + 0.60*fwidth(facing),0.14,0.32);
    float edge = 1.0-smoothstep(0.012,width,facing);
    vec3 ink = mix(vec3(0.52,0.60,0.68),vec3(0.23,0.33,0.46),figure);
    lit *= mix(vec3(1),ink,edge);
    if (v_extra.w > 0.0) {
        float gild = smoothstep(-0.15,0.82,nl)*(1.0-0.88*cover);
        vec3 leaf = mix(vec3(0.51,0.82,1.06),vec3(1.04,0.96,0.78),gild);
        lit *= mix(vec3(1.0),leaf,v_extra.w*f.landscape.y);
    }
    vec3 col = pigment(lit,f.sun_col.w) + albedo * v_extra.y * 2.5;
    col *= v_tint.rgb;
    o_color = vec4(to_srgb(place_light(f, col, v_world, u_light)), clamp(v_tint.a, 0.0, 1.0));
    o_depth = vec4(gl_FragCoord.z);
}
