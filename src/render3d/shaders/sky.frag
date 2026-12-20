#version 450
// [U-667][U-645] The sky by direction, all from the game's sky clock: the sea below the horizon, the horizon colour fading up into the
// zenith colour, the sun's disc and glow; at night the stars (fixed places, a slow twinkle); the moon on its arc, lit on the sun's side as a real ball (so its phase is
// the clock's); in an eclipse the dark moon slides over the sun and the corona glows round it; the five planets in a row on the same arc
// during the alignment; [U-565] the comet high in the north-east, its tail of flame, and the red glow it lays over the sky.
#include "common.glsl"
layout(location = 0) in vec2 v_ndc;
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;  // [U-667] the depth value again, for the effects after the opaque pass (soft particles, decals)
layout(set = 3, binding = 0, std140) uniform Sky {
    mat4 inv_view_proj;
    vec4 zenith;
    vec4 horizon;  // [U-777] w reserves headroom for bloom
    vec4 arc;    // x = the sun's angle on its arc, y = the moon's, z = 1: the planets in a row, w = 1: an eclipse (the moon over the sun)
    vec4 night;  // x = how dark it is (the stars), y = the moon's light (0 … 1), z = time (s), w = the comet (0 … 1)
} s;
// an exact integer hash (sin() hashes turn blocky far from the origin)
float h01(ivec3 c, uint k) {
    uvec3 q = uvec3(c);
    uint h = q.x * 1597334677u ^ q.y * 3812015801u ^ q.z * 2654435761u ^ k * 2246822519u;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return float((h ^ (h >> 16)) >> 8) / 16777216.0;
}
// a place on the arc of the sun, the moon and the planets (render3d sky_light: east at 0, high in the south at π/2, west at π)
vec3 arc_dir(float a) { return normalize(vec3(cos(a), sin(a), 0.45)); }
// a teardrop (the comet's flame): round at the head (radius r), its point `len` back along +x, the point wobbling by w; 1 inside
float teardrop(vec2 p, float r, float len, float w, float px) {
    float x = clamp(p.x / len, 0.0, 1.0);
    float half_w = r * (1.0 - x), y = p.y - w * x * r;
    float d = p.x <= 0.0 ? length(p) - r : p.x >= len ? 1.0 : abs(y) - half_w;
    return clamp(0.5 - d / px, 0.0, 1.0);
}
// [U-773] Angular noise is sampled on a circle rather than along an unwrapped
// panorama. The three ridges therefore join cleanly when the camera turns.
float cloudNoise(vec2 p) {
    ivec2 i=ivec2(floor(p));
    vec2 k=fract(p);
    k=k*k*(3.0-2.0*k);
    return mix(mix(h01(ivec3(i,0),37u),h01(ivec3(i+ivec2(1,0),0),37u),k.x),
               mix(h01(ivec3(i+ivec2(0,1),0),37u),h01(ivec3(i+ivec2(1,1),0),37u),k.x),k.y);
}
float ridge(vec2 v) {
    return 0.63*cloudNoise(v) + 0.24*cloudNoise(v*2.7+6.1) +
           0.10*cloudNoise(v*6.9) + 0.03*cloudNoise(v*22.2);
}
// [U-777] Broken ridgelines, linear between landmarks. Angle runs along a
// diamond in four continuous quadrants, with the last point joined to the first.
float ridgeLine(float angle, int divisions, int seed) {
    int count = 4*divisions;
    float x = fract(angle*0.25)*float(count);
    int index = int(x);
    float a = h01(ivec3(index,seed,0),71u);
    float b = h01(ivec3(index+1 == count ? 0 : index+1,seed,0),71u);
    return mix(a,b,fract(x));
}
vec3 skyPaint(vec3 dir, vec3 base, float dark, float t, float pixel) {
    float y = dir.y;
    if (y < -0.07 || y > 0.94) return base;
    vec2 az = normalize(dir.xz);
    // [U-777] A blue underside and a narrow, sunlit shelf. Stretch the
    // masses along the horizon, keeping the existing drift and day cycle.
    if (y > 0.0) {
        vec2 p = dir.xz * (2.1/(0.40+y)) + vec2(t*0.004,0.0);
        float mass = ridge(p*1.35)+0.04*cloudNoise(p*27.0);
        vec3 underside = s.horizon.rgb*vec3(0.65,0.79,0.90);
        vec3 cream = mix(vec3(1.0,0.86,0.62),s.horizon.rgb,0.45);
        float shelf = smoothstep(0.54,0.601,mass+0.045*y);
        vec3 clouds = mix(underside,cream,shelf*(1.0-dark));
        base = mix(base, clouds, 0.78*smoothstep(0.492,0.545,mass)*smoothstep(0.01,0.11,y)*(1.0-smoothstep(0.60,0.94,y)));
    }
    if (y < 0.32) {
        float aa = max(pixel*1.2,0.001);
        vec2 tangent = vec2(-az.y,az.x);
        vec2 sun = arc_dir(s.arc.x).xz;
        float side = dot(sun,tangent);
        float east = az.x/(abs(az.x)+abs(az.y));
        float angle = az.y >= 0.0 ? 1.0-east : 3.0+east;
        // Composite from near to far. Only the narrow edges and low mist
        // need the faces of more than one overlapping mountain.
        float remaining = 1.0;
        vec3 rangeColor = vec3(0);
        for (int j=2; j>=0; --j) {
            float nearK = float(j)*0.5;
            float foot = 0.026-0.025*nearK, height = 0.25-0.155*nearK;
            if (y >= foot+height+aa) continue;
            vec2 p = az*(6.3+nearK*4.4) + float(j)*13.2;
            int span = 10+j*3;
            float peak = 0.60*ridgeLine(angle,span,j+1) + 0.26*ridgeLine(angle,span*3+1,j+8)
                       + 0.10*ridgeLine(angle,span*8+3,j+11) + 0.04*ridgeLine(angle,span*19,j+14);
            float top = foot + height*mix(peak,smoothstep(0.13,0.88,peak),0.60);
            float mask = (1.0-smoothstep(top-aa,top+aa,y))*smoothstep(-0.057,-0.022,y);
            if (mask <= 0.0) continue;
            // Slanted folds descend from the crest. A nearby sample toward
            // the light distinguishes a sun-facing ridge from a shaded one.
            float drop = max(0.0,top-y);
            float slope = peak - ridgeLine(angle+4.0+side*0.041,span,j+1);
            float fold = cloudNoise(p*4.35+tangent*drop*16.0+vec2(0,drop*7.0));
            float plane = smoothstep(0.42,0.51,fold + slope*0.95);
            float snow = smoothstep(0.128,0.200,top)*smoothstep(0.26,0.37,fold - drop*8.0 + slope);
            vec3 ink = mix(vec3(0.068,0.158,0.224),vec3(0.014,0.066,0.078),nearK);
            vec3 rock = mix(ink,ink*vec3(1.86,1.54,1.25),plane);
            rock = mix(rock,s.horizon.rgb*vec3(1.11,1.01,0.87),snow*(0.43+0.51*plane)*(1.0-dark));
            rock *= 1.0-0.84*dark;
            vec3 hills = mix(s.horizon.rgb,rock,(0.61+0.33*nearK)*smoothstep(-0.060,0.039,y));
            float mist = (1.0-smoothstep(0.003,0.046,abs(y-0.017-0.017*cloudNoise(p*4.0))))*0.30;
            rangeColor += remaining*mask*mix(hills,s.horizon.rgb,mist);
            remaining *= 1.0-mask;
            if (remaining <= 0.0) break;
        }
        base = rangeColor + remaining*base;
    }
    return base;
}

void main() {
    vec4 a = s.inv_view_proj * vec4(v_ndc, 1.0, 1.0), b = s.inv_view_proj * vec4(v_ndc, 0.5, 1.0);
    vec3 dir = normalize(b.xyz / b.w - a.xyz / a.w);
    float px = max(length(fwidth(dir)), 1e-5);  // radians per pixel here
    float up = clamp(dir.y, 0.0, 1.0);
    vec3 col = mix(s.horizon.rgb, s.zenith.rgb, pow(up, 0.55));
    float above = smoothstep(-0.02, 0.03, dir.y);  // (nothing of the sky below the horizon)
    float dark = s.night.x, moon_k = s.night.y, t = s.night.z, comet = s.night.w;
    // below the horizon: the sea around the map, in the same light (the classic camera looks down onto it beyond the map's edge)
    col = mix(col, to_linear(mix(vec3(0.18, 0.408, 0.627), vec3(0.055, 0.157, 0.329), dark)), 1.0 - smoothstep(-0.04, 0.0, dir.y));
    col = pigment(skyPaint(dir,col,dark,t,px),0.8*s.horizon.w);
    // ---- the stars: one may sit in each small cell of directions, away from its borders; a slow twinkle; fainter in moonlight
    if (dark > 0.02) {
        ivec3 c = ivec3(floor(dir * 80.0));
        if (h01(c, 0u) < 0.035) {
            vec3 centre = normalize((vec3(c) + 0.25 + 0.5 * vec3(h01(c, 1u), h01(c, 2u), h01(c, 3u))) / 80.0);
            float size = (0.8 + 1.1 * h01(c, 4u)) * px;
            float tw = 0.6 + 0.4 * sin(t * (1.5 + 2.0 * h01(c, 5u)) + 37.0 * h01(c, 6u));
            col += vec3(0.85, 0.88, 1.0) * clamp(1.0 - length(dir - centre) / size, 0.0, 1.0) * tw * dark * (1.0 - 0.6 * moon_k) * above * 1.6;
        }
    }
    // ---- the five planets in a row along the arc (the alignment)
    if (s.arc.z > 0.5) {
        const vec3 kPlanet[5] = vec3[5](vec3(1.0, 0.75, 0.47), vec3(0.98, 0.94, 0.78), vec3(0.78, 0.47, 0.35), vec3(0.9, 0.82, 0.63), vec3(0.67, 0.82, 1.0));
        for (int k = 0; k < 5; ++k) {
            float d = length(dir - arc_dir(s.arc.x + 2.2 + float(k) * 0.16));
            col += to_linear(kPlanet[k]) * (clamp(1.5 - d / max(0.0045, px * 1.5), 0.0, 1.0) * 1.4 + exp(-d / 0.012) * 0.25) * (0.35 + 0.65 * dark) * above;
        }
    }
    // ---- the sun: white high up, orange low; its glow
    vec3 sun = arc_dir(s.arc.x);
    float sun_vis = smoothstep(-0.06, 0.02, sun.y) * (1.0 - 0.85 * dark);
    vec3 sun_c = mix(vec3(1.0, 0.97, 0.86), vec3(1.0, 0.55, 0.22), clamp(1.0 - sun.y * 3.0, 0.0, 1.0));
    float sd = max(dot(dir, sun), 0.0);
    const float kSunR = 0.028;  // (a little smaller than the moon: an eclipse covers it whole)
    col += sun_c * (clamp((kSunR - length(dir - sun)) / px + 0.5, 0.0, 1.0) * 5.0 + pow(sd, 400.0) * 0.6 + pow(sd, 12.0) * 0.25) * sun_vis * above;
    // ---- the moon: a ball lit from the sun's side (its phase), the unlit part the sky behind it — in an eclipse a dark disc over the sun,
    // the corona round it
    const float kMoonR = 0.03;
    vec3 moon = arc_dir(s.arc.y);
    float md = length(dir - moon);
    bool eclipse = s.arc.w > 0.5;
    if (eclipse) col += vec3(1.0, 0.95, 0.82) * exp(-max(md - kMoonR, 0.0) / 0.012) * 0.9 * clamp(1.0 - length(moon - sun) / (2.0 * kMoonR), 0.0, 1.0);
    if (md < kMoonR + 2.0 * px && moon.y > -0.05) {
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), moon)), mup = cross(moon, right);
        vec2 p = vec2(dot(dir - moon, right), dot(dir - moon, mup)) / kMoonR;
        float rr = min(dot(p, p), 1.0);
        vec3 n = p.x * right + p.y * mup - sqrt(1.0 - rr) * moon;  // the face towards the eye
        float lit = eclipse ? 0.0 : smoothstep(-0.05, 0.05, dot(n, sun));
        vec3 behind = eclipse ? s.horizon.rgb * 0.12 : col;
        col = mix(col, mix(behind, vec3(0.78, 0.78, 0.7) * (1.0 - 0.4 * (1.0 - dark)), lit), clamp((kMoonR - md) / px + 0.5, 0.0, 1.0) * above);
    }
    if (!eclipse) col += vec3(0.6, 0.62, 0.66) * exp(-max(md - kMoonR, 0.0) / 0.05) * 0.18 * moon_k * dark * above;
    // ---- [U-565] the comet: a white-hot head, a long tail of red, orange and yellow flame up and to the right, a glow; the sky reddens
    if (comet > 0.0) {
        col = mix(col, to_linear(vec3(0.565, 0.145, 0.02)), 0.35 * comet * pow(up, 0.5));
        vec3 head = normalize(vec3(0.55, 0.62, -0.55));
        vec3 right = normalize(cross(head, vec3(0.0, 1.0, 0.0))), hup = cross(right, head);
        vec3 tail = normalize(right * 0.86 + hup * 0.5), side = cross(head, tail);
        vec2 p = vec2(dot(dir - head, tail), dot(dir - head, side));
        if (dot(dir, head) > 0.0) {
            float R = (12.0 + 22.0 * comet) * 0.00088, L = (160.0 + 420.0 * comet) * 0.00088;
            col += vec3(1.0, 0.47, 0.24) * exp(-length(p) / (R * 2.5)) * 0.35 * comet;
            col = mix(col, to_linear(vec3(0.835, 0.376, 0.106)), teardrop(p, R * 1.7, L, 0.4 * sin(t * 3.0), px) * 0.92 * comet);
            col = mix(col, to_linear(vec3(0.98, 0.796, 0.294)), teardrop(p, R * 1.3, L * 0.72, 0.4 * sin(t * 3.0 + 1.3), px) * 0.94 * comet);
            col = mix(col, to_linear(vec3(0.988, 0.925, 0.584)), teardrop(p, R * 0.95, L * 0.45, 0.4 * sin(t * 3.0 + 2.1), px) * 0.98 * comet);
            col = mix(col, to_linear(vec3(1.0, 0.984, 0.918)) * 1.4, clamp(0.5 - (length(p) - R * 0.7) / px, 0.0, 1.0) * comet);
        }
    }
    o_color = vec4(to_srgb(col), 1.0);
    o_depth = vec4(0.0);
}
