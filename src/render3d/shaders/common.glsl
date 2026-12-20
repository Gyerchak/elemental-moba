// [U-667] What every 3D shader shares: the frame's numbers (the same block in every stage), colour helpers, the light of a place.
// (included by the others; tools/build_shaders.py compiles only *.vert / *.frag)
struct Frame {
    mat4 view_proj;
    vec4 eye;       // xyz = the eye (units), w = time (s)
    vec4 sun_dir;   // xyz = towards the sun (or the moon at night), w = 1 when it is above the horizon
    vec4 sun_col;   // rgb = its light (linear), w = client applies bloom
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
// [U-777] Keep the ratios of the painted colours through a highlight.
// The client adds bloom above 0.72 sRGB in ANY channel. Give diffuse paint
// a soft shoulder there and add authored emission separately afterwards.
vec3 pigment(vec3 c, float bloom) {
    float peak = max(c.r, max(c.g, c.b));
    float knee = mix(0.57, 0.36, bloom);
    float room = mix(0.46, 0.24, bloom);
    float over = max(0.0, peak-knee);
    return c * (1.0 - over*over / ((room+over)*max(peak,0.001)));
}

// Warm key, blue skylight and a little reflected light from the ground.
// The same lit and shaded colour families run through figures and scenery.
vec3 skyFill(Frame f, float up) {
    vec3 ground = f.ground_col.rgb * vec3(0.91,1.04,1.29);
    vec3 sky = f.sky_col.rgb * vec3(0.90,1.00,1.07);
    return mix(ground,sky,0.5+0.5*up);
}
vec3 sunWash(Frame f) {
    return f.sun_col.rgb * vec3(1.0,0.978,0.915) * f.sun_dir.w;
}
float shadowShape(float shade) {
    // Keep fine penumbrae, group the broad patches of shadow into a single tone.
    return mix(shade,smoothstep(0.18,0.82,shade),0.40);
}

// Preserve the local fog and night mask. A thin blue wash separates middle
// distance shapes before they fade into the sky. Orthographic views set haze to zero.
vec3 place_light(Frame f, vec3 col, vec3 world, sampler2D light_map) {
    vec4 l = texture(light_map, world.xz * f.map.x);
    col *= mix(vec3(1.0), to_linear(l.rgb), l.a);
    float d = max(0.0,length(world - f.eye.xyz) - 1000.0);
    float air = 1.0 - exp(-d * f.haze_col.w);
    vec3 mist = f.haze_col.rgb * mix(vec3(0.40,0.60,0.76),vec3(0.86,0.93,0.99),smoothstep(0.0,0.26,air));
    return mix(col, mist, air + 0.88 * air * (1.0-air) * (1.0-l.a));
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
    float penumbra = mix(s, dot(step(vec4(z), outside), vec4(0.25)), 0.32);
    return fade * f.landscape.w * shadowShape(penumbra);
}
