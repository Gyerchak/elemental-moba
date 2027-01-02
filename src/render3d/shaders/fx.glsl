// [U-667] What the skill-effect shaders share (phase C, docs/RENDER3D.md section 7): the effects' frame numbers, the distance of a depth
// value (soft particles, decals), the fog of war / night over an effect, the cel look of effect meshes (rocks, ice, shields).
// (included by fx_*.vert / fx_*.frag; colours are sRGB like the picture they are blended into)
struct FxFrame {
    mat4 view_proj;
    mat4 inv_view_proj;
    vec4 right;     // xyz = the camera's right (unit), w = time (s, real time)
    vec4 up;        // xyz = the camera's up (unit), w = 1 when soft particles are on
    vec4 fwd;       // xyz = where the camera looks, w = 1 for an orthographic camera
    vec4 eye;       // xyz = the eye (units)
    vec4 proj;      // the projection's m10, m11, m14, m15 (distance from a depth value)
    vec4 screen;    // w, h, 1 / w, 1 / h (pixels)
    vec4 map;       // x = 1 / map units
    vec4 sun_dir;   // xyz = towards the sun / moon, w = 1 above the horizon
    vec4 sun_col;   // rgb = its light (linear)
    vec4 sky_col;   // rgb = the light from above (linear)
};

// the distance in front of the eye of a depth value (reversed depth: perspective with no far plane, or orthographic)
float fx_dist(FxFrame f, float z) {
    float den = z * f.proj.y - f.proj.x;  // (the sky of a perspective camera: 0 = infinitely far)
    return abs(den) < 1e-9 ? 1e9 : -(f.proj.z - z * f.proj.w) / den;
}
// the world point a pixel shows (its depth value from the opaque pass)
vec3 fx_world_at(FxFrame f, vec2 frag, float z) {
    vec2 ndc = vec2(frag.x * f.screen.z * 2.0 - 1.0, 1.0 - frag.y * f.screen.w * 2.0);
    vec4 p = f.inv_view_proj * vec4(ndc, z, 1.0);
    return p.xyz / p.w;
}
// soft particles: fades out where the effect meets what the opaque pass drew (range in units; 0 = a hard edge)
float fx_soft(FxFrame f, sampler2D depth, vec4 frag, float range) {
    if (range <= 0.0 || f.up.w < 0.5) return 1.0;
    // The sign marks figures for ground decals. Particles use the distance.
    float scene = fx_dist(f, abs(texelFetch(depth, ivec2(frag.xy), 0).r));
    return clamp((scene - fx_dist(f, frag.z)) / range, 0.0, 1.0);
}
// the fog of war / night over an effect's place: alpha-blended effects take it whole, glowing (additive) ones only partly
vec3 fx_place(FxFrame f, vec3 col, vec3 world, sampler2D light_map, float glow) {
    vec4 l = texture(light_map, world.xz * f.map.x);
    return col * mix(vec3(1.0), l.rgb, l.a * (1.0 - 0.6 * glow));
}
// [U-760] the colour an effect gives the blend (Effects::pipeline: 1, 1 − alpha): premultiplied; a glowing (additive) one's alpha only
// kGlowRoom × its own, so it adds its light and takes that much of the picture's away (out = picture × (1 − 0.6 a) + light × a): over dark
// ground the same as adding, over bright ground (sunlit snow and ice, snow by moonlight) a capped sum (water skills there were flat white
// blots, even at night)
// A black texel on an additive light sheet contributes no light. Reduce
// its coverage while preserving the original premultiplied light energy.
vec4 fx_art(vec4 tex, bool additive) {
    if (!additive) return tex;
    float peak = max(max(tex.r, tex.g), tex.b);
    return vec4(tex.rgb / max(peak, .0001), tex.a * peak);
}
vec4 fx_out(vec3 col, float a, bool glow) {
    const float kGlowRoom = 0.6;
    return vec4(col * a, glow ? a * kGlowRoom : a);
}
// the cel light of an effect mesh: three flat tones by how the face turns to the light (the drawn look's lit / mid / dark faces)
vec3 fx_cel(FxFrame f, vec3 col, vec3 n, float smooth_k) {
    float d = dot(normalize(n), normalize(f.sun_dir.xyz));
    float up = n.y * 0.5 + 0.5;
    float cel = d > 0.45 ? 1.0 : d > -0.05 ? 0.8 : 0.6;
    float soft = 0.62 + 0.38 * clamp(d, 0.0, 1.0) + 0.12 * up;
    return col * mix(cel, soft, smooth_k) * (0.7 + 0.3 * f.sun_dir.w);
}
