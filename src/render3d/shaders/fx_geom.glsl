// [U-667] The patterns of effect geometry (fragment shaders only: fx_geom.frag, fx_solid.frag; needs fx.glsl first).
// the colour of effect geometry (ribbons, beams, meshes) by its pattern (info.x):
//   0 flat · 1 water: the streaks inside the band (its colour, only there), dashes running along it · 2 a soft glow across the band · 3 a cel mesh with ink
//   on its faces' edges (uv = the face's corners 0…1) · 4 the same, ink on triangle edges (uv = two barycentric weights) · 5 a smooth
//   lit mesh with a light rim (the soft look) · 6 a picture (uv) · 7 dashes along the band (2 of 3 on)
// info.z = the ink's width (pixels, meshes); uv.x of bands = units along them
vec4 fx_geom(FxFrame f, vec2 uv, vec4 col, vec3 nrm, uvec4 info, vec3 world, sampler2D pic) {
    uint pat = info.x;
    float t = f.right.w;
    if (pat == 1u) {
        float s = min(abs(uv.y + 0.30), abs(uv.y - 0.35));
        float dash = step(fract(uv.x / 46.0 - t * 2.4), 0.6);
        col.a *= (1.0 - smoothstep(0.06, 0.11, s)) * dash;  // (a layer over the band: only its streaks)
    } else if (pat == 2u) {
        float k = clamp(1.0 - uv.y * uv.y, 0.0, 1.0);
        col.a *= k * sqrt(k);
    } else if (pat == 3u || pat == 4u) {
        col.rgb = fx_cel(f, col.rgb, nrm, 0.0);
        vec3 e = pat == 3u ? vec3(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y), 1.0) : vec3(uv.x, uv.y, 1.0 - uv.x - uv.y);
        vec3 w = max(fwidth(e), vec3(1e-5));
        vec3 px = e / w;
        float edge = min(min(px.x, px.y), px.z);
        float ink = float(info.z);
        if (ink > 0.0) col.rgb = mix(col.rgb * 0.22, col.rgb, clamp(edge - ink + 0.5, 0.0, 1.0));
    } else if (pat == 5u) {
        col.rgb = fx_cel(f, col.rgb, nrm, 1.0);
        vec3 to_eye = f.fwd.w > 0.5 ? -f.fwd.xyz : normalize(f.eye.xyz - world);
        float rim = pow(1.0 - abs(dot(normalize(nrm), to_eye)), 3.0);
        col.rgb = mix(col.rgb, vec3(1.0), rim * 0.6 * float(info.z));
    } else if (pat == 6u) {
        col *= fx_art(texture(pic, vec2(fract(uv.x), uv.y)), (info.w & 1u) != 0u);  // (scrolling along the strip)
    } else if (pat == 7u) {
        col.a *= step(fract(uv.x / 30.0 - t * 1.6), 0.66);
    }
    return col;
}
