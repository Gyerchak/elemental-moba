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
layout(set = 3, binding = 1, std140) uniform Part { vec4 p; } part;  // x = alpha cut-out (0 = none), y = 1: patterned transparency, z = character lighting, w = preview stage
// [U-644][U-667] a see-through unit (in a bush 75 %, invisible, a ghost): its alpha becomes covered samples (alpha to coverage with
// MSAA: depth stays right, no sorting); without MSAA an ordered 4 × 4 pattern of pixels
float bayer4(vec2 p) {
    ivec2 i = ivec2(mod(p, 4.0));
    int k[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(k[i.y * 4 + i.x]) + 0.5) / 16.0;
}
void applyCoverage(float alpha) {
    if (part.p.x > 0.0 && alpha < part.p.x) discard;
    if (part.p.y > 0.5 && v_tint.a < 0.999 && v_tint.a < bayer4(gl_FragCoord.xy)) discard;
}
// [U-777] Treat painted colours as diffuse. A broad key defines the large
// planes, with soft transitions through the cheeks, folds and bevels.
vec3 lightFigure(vec3 albedo, vec3 n, float ao, float alpha) {
    vec3 screenRight = normalize(vec3(f.view_proj[0][0], f.view_proj[1][0], f.view_proj[2][0]));
    vec3 screenUp = normalize(vec3(f.view_proj[0][1], f.view_proj[1][1], f.view_proj[2][1]));
    vec3 eyeRay = normalize(f.eye.xyz - v_world);
    vec3 towardsEye = cross(screenRight, screenUp);
    // Vulkan screen Y and reflected rigs can invert a view axis independently.
    if (dot(towardsEye,eyeRay) < 0.0) {
        towardsEye = -towardsEye;
        screenUp = -screenUp;
    }
    vec3 perspectiveRow = vec3(f.view_proj[0][3], f.view_proj[1][3], f.view_proj[2][3]);
    vec3 view = dot(perspectiveRow, perspectiveRow) < 0.5 ? towardsEye : eyeRay;
    n = faceforward(n, -view, n);
    float stage = part.p.w;
    vec3 portraitKey = normalize(.78 * view - .45 * screenRight + .58 * screenUp);
    vec3 direction = stage > 0.5 ? portraitKey : normalize(f.sun_dir.xyz + .22 * view);
    float nl = dot(n, direction);
    float transition = clamp(0.10 + 0.85 * fwidth(nl), 0.10, 0.30);
    float facing = max(dot(n, view), 0.0);
    float edgeWidth = clamp(0.11 + 0.42 * fwidth(facing), 0.11, 0.25);
    // A broad reflected key on muted, mid-value vertex paint. White
    // tint-only vertices and saturated dyes retain their diffuse response.
    float hi = max(max(v_col.r, v_col.g), v_col.b);
    float lo = min(min(v_col.r, v_col.g), v_col.b);
    float finish = smoothstep(.08, .27, hi) * (1.0 - smoothstep(.77, .98, hi));
    finish *= 1.0 - smoothstep(.26, .83, (hi - lo) / max(hi, .001));
    vec3 halfDir = view + direction;
    float nh = dot(n, halfDir) * inversesqrt(max(dot(halfDir, halfDir), .001));
    float spread = clamp(fwidth(nh), .0, .14);
    float sheen = smoothstep(.90 - spread, .995 + spread, nh);
    applyCoverage(alpha);
    float light = 0.11 + 0.27 * smoothstep(0.08-transition, 0.08+transition, nl)
                       + 0.24 * smoothstep(0.62-transition, 0.62+transition, nl)
                       + 0.32 * max(nl, 0.0);
    float cover = castShade(f, v_world, u_shadow, 2.8 + (1.0-abs(nl))*f.shadow.w*1.7);
    vec3 key = mix(sunWash(f), vec3(1.02, 0.92, 0.80), stage);
    float bounce = (0.25 + 0.75 * facing) * smoothstep(-0.49, 0.52, dot(n, screenRight));
    // Diffuse maps already contain painted occlusion. Keep the colour of the
    // paint readable even under a tower's shadow. World fog is applied below.
    vec3 ambient = skyFill(f, n.y) * .65 + vec3(.32,.33,.36);
    ambient += f.sky_col.rgb * (.18 * facing + .28 * bounce);
    float softbox = max(0.0, dot(n,portraitKey));
    vec3 fill = vec3(1.0,.965,.925) * (.22 + .44 * softbox);
    vec3 lit = albedo * (ambient * (1.0 - .24 * ao) + fill
                         + light * key * (1.0 - .52 * cover));
    float contours = pow(1.0 - facing, 3.0) * max(0.0, dot(n,screenUp+.24*screenRight));
    lit += vec3(.070,.089,.125) * contours;
    lit += vec3(.022,.021,.020) * sheen * softbox;

    // Attenuate small facets with a wide normal footprint to avoid sparkle.
    float visibility = smoothstep(.02, .44, nl) * (1.0 - cover) * (1.0 - .78 * ao);
    lit += key * vec3(.064, .074, .089) * finish * visibility * sheen / (1.0 + 14.0 * spread);

    // Keep the grazing accent inside the surface. Its derivative widens the
    // transition on tiny figures so it does not flicker between their pixels.
    float edge = 1.0 - smoothstep(0.0, edgeWidth, facing);
    float grazing = (1.0 - smoothstep(0.20, 0.61, facing)) * smoothstep(0.04, 0.74, nl);
    // Let sky colour into the unlit planes. Keep the warm accent on the
    // light-facing edge, with the strongest ink on the opposite silhouette.
    float cool = (1.0 - smoothstep(-0.15, 0.43, nl)) * (0.50 + 0.50 * ao);
    lit *= mix(vec3(1.0), vec3(0.83,0.93,1.10),cool);
    float accent = grazing * (1.0 - cover) * (1.0 - ao * 0.62);
    lit += (0.17 * albedo + vec3(0.035,0.025,0.015)) * key * accent;
    return lit * mix(vec3(1.0), vec3(0.74,0.78,0.86), edge * (1.0 - 0.55 * max(nl, 0.0)));
}

void main() {
    vec4 tex = texture(u_tex, v_uv);
    vec3 albedo = tex.rgb * to_linear(v_col.rgb);
    float lum = dot(albedo, vec3(0.3, 0.5, 0.2));
    albedo = mix(albedo, to_linear(v_team.rgb) * (0.35 + 1.3 * lum), v_extra.x * v_team.a);  // the team colour, keeping the shading
    vec3 n = normalize(gl_FrontFacing ? v_nrm : -v_nrm);  // (a two-sided part's back is lit as its own side)
    float ao = clamp(v_extra.z,0.0,1.0);
    vec3 lit;
    if (part.p.z > 0.5) {
        lit = lightFigure(albedo, n, ao, tex.a * v_col.a);
    } else {
        vec3 view = normalize(f.eye.xyz - v_world);
        float facing = clamp(dot(n,view),0.0,1.0);
        float nl = dot(n,f.sun_dir.xyz);
        float penumbra = clamp(fwidth(nl)*1.12,0.10,0.32);
        float width = clamp(0.14 + 0.60*fwidth(facing),0.14,0.32);
        applyCoverage(tex.a * v_col.a);
        float light = 0.085 + 0.39*smoothstep(0.07-penumbra,0.07+penumbra,nl)
                            + 0.32*smoothstep(0.59-penumbra,0.59+penumbra,nl)
                            + 0.13*max(nl,0.0);
        float cover = castShade(f, v_world, u_shadow, 2.8 + (1.0-abs(nl))*f.shadow.w*1.7);
        vec3 fill = skyFill(f,n.y)*(1.0-0.46*ao);
        vec3 key = sunWash(f);
        lit = albedo * (fill + key * light * (1.0-0.84*cover));
        float rim = (1.0-smoothstep(0.14,0.50,facing))*smoothstep(-0.02,0.64,nl);
        lit += key * (0.023+0.20*albedo)*vec3(1.0,0.85,0.62)*rim*(1.0-cover);
        float edge = 1.0-smoothstep(0.012,width,facing);
        lit *= mix(vec3(1),vec3(0.52,0.60,0.68),edge);
        if (v_extra.w > 0.0) {
            float gild = smoothstep(-0.15,0.82,nl)*(1.0-0.88*cover);
            vec3 leaf = mix(vec3(0.51,0.82,1.06),vec3(1.04,0.96,0.78),gild);
            lit *= mix(vec3(1.0),leaf,v_extra.w*f.landscape.y);
        }
    }
    vec3 col = pigment(lit,f.sun_col.w) + albedo * v_extra.y * 2.5;
    col *= v_tint.rgb;
    o_color = vec4(to_srgb(place_light(f, col, v_world, u_light)), clamp(v_tint.a, 0.0, 1.0));
    // Tag figures in the auxiliary R32F only. A boot or weapon can face up
    // inside a ground decal's height range. Hardware depth stays unchanged.
    o_depth = vec4(part.p.z > 0.5 ? -gl_FragCoord.z : gl_FragCoord.z);
}
