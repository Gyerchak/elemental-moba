// [U-667] What every 3D shader shares: the frame's numbers (the same block in every stage), colour helpers, the light of a place.
// (included by the others; tools/build_shaders.py compiles only *.vert / *.frag)
struct Frame {
    mat4 view_proj;
    vec4 eye;       // xyz = the eye (units), w = time (s)
    vec4 sun_dir;   // xyz = towards the sun (or the moon at night), w = 1 when it is above the horizon
    vec4 sun_col;   // rgb = its light (linear)
    vec4 sky_col;   // rgb = the light from above (ambient)
    vec4 ground_col;// rgb = the light bounced from below
    vec4 haze_col;  // rgb = the far haze, w = its density per unit
    vec4 map;       // x = 1 / map units, y = cell units, z = cells per side, w = units per ground-texture repeat
    vec4 overlay;   // [U-667] the ground layer's place: uv = world.xz * xy + zw (terrain.frag)
    vec4 shadow;    // [U-773] projected XZ centre, inverse span, world units per texel
    vec4 landscape; // paint mix, foliage, waves, shadow strength
    vec4 mappic;    // [U-326] x = how much of the map's one picture covers the ground (0 … 1; terrain.frag)
};
vec3 to_linear(vec3 c) { return pow(c, vec3(2.2)); }
vec3 to_srgb(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }
// [U-760] a soft highlight shoulder: what is lit below 0.75 (linear) stays as it is; above it the light rolls off smoothly towards 1
// instead of clipping (the sun + sky of the day are ~1.45 × the albedo: near-white snow and ice went flat white, their texture gone)
vec3 shoulder(vec3 c) {
    const float k = 0.75, room = 1.0 - k;
    vec3 over = max(c - k, vec3(0.0));
    return min(c, vec3(k)) + room * over / (over + room);
}
// sun + sky + ground light on a surface with normal n and colour albedo (linear)
vec3 shade(Frame f, vec3 albedo, vec3 n) {
    float sun = max(dot(n, f.sun_dir.xyz), 0.0) * f.sun_dir.w;
    vec3 amb = mix(f.ground_col.rgb, f.sky_col.rgb, n.y * 0.5 + 0.5);
    return shoulder(albedo * (amb + f.sun_col.rgb * sun));
}
// the fog of war and the night over a place (the light map: rgb = the tint of that layer, a = how much of it), then the far haze
vec3 place_light(Frame f, vec3 col, vec3 world, sampler2D light_map) {
    vec4 l = texture(light_map, world.xz * f.map.x);
    col *= mix(vec3(1.0), to_linear(l.rgb), l.a);
    float d = max(0.0,length(world - f.eye.xyz) - 1000.0);
    return mix(col, f.haze_col.rgb, 1.0 - exp(-d * f.haze_col.w));
}

// [U-773] Shear in the direction of sunlight. Height is reversed depth, so the top
// of the canopy wins and receivers on a higher terrace remain lit.
vec3 lightSpace(Frame f, vec3 world) {
    vec2 foot = world.xz - world.y * f.sun_dir.xz / max(f.sun_dir.y, 0.53);
    return vec3((foot - f.shadow.xy) * f.shadow.z + 0.5, (world.y + 1024.0) / 4096.0);
}
vec4 vertexPosition(Frame f, vec3 world) {
    if (f.mappic.y >= 0.0) return f.view_proj * vec4(world, 1.0);
    vec3 q = lightSpace(f, world);
    return vec4((q.xy - 0.5) * vec2(2.0, -2.0), q.z, 1.0);
}
float castShade(Frame f, vec3 world, sampler2D casters, float bias) {
    if (f.mappic.y <= 0.0) return 0.0;
    vec3 q = lightSpace(f, world);
    vec2 edge = abs(q.xy - 0.5);
    float fade = 1.0 - smoothstep(0.405, 0.497, max(edge.x, edge.y));
    if (fade <= 0.0) return 0.0;
    // Bilinear comparison, with a second wider set of taps to soften hard stair steps.
    float unit = f.mappic.y;
    float z = q.z + (bias + 0.65 * f.shadow.w) / 4096.0;
    vec2 pixel = q.xy / unit - 0.5;
    vec2 a = (floor(pixel) + 0.5) * unit, u = fract(pixel);
    vec4 nearZ = vec4(textureLod(casters,a,0.0).r, textureLod(casters,a+vec2(unit,0),0.0).r,
                      textureLod(casters,a+vec2(0,unit),0.0).r,textureLod(casters,a+unit,0.0).r);
    vec4 mask = step(vec4(z), nearZ);
    float s = mix(mix(mask.x,mask.y,u.x),mix(mask.z,mask.w,u.x),u.y);
    vec2 e = vec2(1.35,0.5)*unit;
    vec4 outside = vec4(textureLod(casters,q.xy+e,0.0).r,textureLod(casters,q.xy-e,0.0).r,
        textureLod(casters,q.xy+vec2(-e.y,e.x),0.0).r,textureLod(casters,q.xy+vec2(e.y,-e.x),0.0).r);
    return fade * f.landscape.w * mix(s, dot(step(vec4(z), outside), vec4(0.25)), 0.32);
}
