#version 450
// [U-667] A ground decal: the ground point under this pixel (from the opaque pass's depth), its place in the decal's shape (the exact
// hitbox: a union of circles, a polygon or a ring), painted by a pattern: a flat fill with an edge (telegraphs, hitboxes, sweet spots),
// a glow, a scorch, frost, glowing cracks, marked ground, twisting ground, a lava pool, a water pool, shock rings, a picture (a skill's
// own picture laid on its hitbox), a storm's shadow. Only on ground that faces up (not on the side of a unit or a wall).
#include "fx.glsl"
#include "fx_decal.glsl"
layout(location = 0) flat in uint v_idx;
layout(location = 0) out vec4 o_color;
layout(set = 2, binding = 0) uniform sampler2D u_depth;
layout(set = 2, binding = 1) uniform sampler2D u_light;
layout(set = 2, binding = 2) uniform sampler2D u_pic;
#ifdef EM_MSL
layout(std430, set = 2, binding = 1) readonly buffer Decals { Decal d[]; } decals;
#else
layout(std430, set = 2, binding = 3) readonly buffer Decals { Decal d[]; } decals;
#endif
layout(set = 3, binding = 0, std140) uniform FxU { FxFrame f; };
// [U-667] exact integer hashes (the sin() hash lost its precision far from the origin and turned blocky): a lattice point's (the cell
// p lies in), and a key pair's (seed, k) by their bits
uint hash_u(uvec2 q) {
    uint h = q.x * 1597334677u ^ q.y * 3812015801u;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}
float hash(vec2 p) { return float(hash_u(uvec2(ivec2(floor(p)))) >> 8) / 16777216.0; }
float noise(vec2 p) {
    vec2 i = floor(p), q = fract(p);
    q = q * q * (3.0 - 2.0 * q);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), q.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), q.x), q.y);
}
float fbm(vec2 p) { return 0.55 * noise(p) + 0.3 * noise(p * 2.1 + 3.7) + 0.15 * noise(p * 4.3 + 9.1); }
float rnd(float seed, float k) { return float(hash_u(uvec2(floatBitsToUint(seed), floatBitsToUint(k))) >> 8) / 16777216.0; }
// the shape's signed distance (units; < 0 inside)
float shape_sd(Decal d, vec2 p) {
    int n = int(d.span.w), kind = int(d.span.z);
    if (kind == 0) {
        float s = 1e9;
        for (int i = 0; i < n && i < 12; ++i) s = min(s, length(p - d.pts[i].xy) - d.pts[i].z);
        return s;
    }
    if (kind == 2) return max(length(p - d.pts[0].xy) - d.pts[0].z, d.pts[0].w - length(p - d.pts[0].xy));
    if (kind == 3) return max(abs(p.x) - d.box.z, abs(p.y) - d.box.w);
    // a polygon (Inigo Quilez's exact distance): corners in pairs
    vec2 v0 = d.pts[0].xy;
    float s = dot(p - v0, p - v0), sg = 1.0;
    for (int i = 0, j = n - 1; i < n && i < 24; j = i, ++i) {
        vec2 vi = (i & 1) == 0 ? d.pts[i >> 1].xy : d.pts[i >> 1].zw, vj = (j & 1) == 0 ? d.pts[j >> 1].xy : d.pts[j >> 1].zw;
        vec2 e = vj - vi, w = p - vi;
        vec2 b = w - e * clamp(dot(w, e) / max(dot(e, e), 1e-6), 0.0, 1.0);
        s = min(s, dot(b, b));
        bvec3 c = bvec3(p.y >= vi.y, p.y < vj.y, e.x * w.y > e.y * w.x);
        if (all(c) || all(not(c))) sg = -sg;
    }
    return sg * sqrt(s);
}
// an anti-aliased band |x| < w (pixels, by the distance's own size on the screen)
float band_px(float x, float w, float fw) { return clamp(w + 0.5 - abs(x) / max(fw, 1e-5), 0.0, 1.0); }
void main() {
    Decal d = decals.d[v_idx];
    float z = texelFetch(u_depth, ivec2(gl_FragCoord.xy), 0).r;
    // Keep derivatives coherent at a figure's edge. The positive-depth
    // test below rejects figures (mesh.frag) and sky after the derivatives.
    vec3 w = fx_world_at(f, gl_FragCoord.xy, max(abs(z), 1e-8));
    vec3 nrm = normalize(cross(dFdx(w), dFdy(w)));
    vec2 p = w.xz - d.box.xy;
    float sd = shape_sd(d, p);
    float fw = fwidth(sd);
    float keep = z > 0.0 && w.y >= d.span.x && w.y <= d.span.y && abs(p.x) <= d.box.z && abs(p.y) <= d.box.w ? 1.0 : 0.0;
    keep *= smoothstep(0.35, 0.6, abs(nrm.y));  // ground that faces up, not the side of a body
    int pat = int(d.p.x);
    float age = d.p.z, seed = d.p.w, t = f.right.w;
    float inside = clamp(0.5 - sd / max(fw, 1e-5), 0.0, 1.0);
    float rr = length(p);
    float R = max(d.box.z, d.box.w);
    vec4 c = vec4(d.fill.rgb, d.fill.a * inside);
    if (pat == 1) {  // a soft glow from the middle
        float k = clamp(1.0 - (rr / R) * (rr / R), 0.0, 1.0);
        c = vec4(d.fill.rgb, d.fill.a * k * k);
    } else if (pat == 2) {  // a scorch: darker, broken by noise, a soft edge
        c.a *= (0.55 + 0.45 * fbm(p / 26.0 + seed)) * clamp(-sd / (R * 0.35), 0.0, 1.0);
    } else if (pat == 3) {  // frost: a pale disc, white cracks from the middle
        float a = atan(p.y, p.x);
        float crack = 0.0;
        for (int i = 0; i < 9; ++i) {
            float ca = rnd(seed, float(i)) * 6.2831853, cl = R * (0.55 + 0.45 * rnd(seed, float(i) + 20.0));
            float da = abs(mod(a - ca + 3.14159265, 6.2831853) - 3.14159265) * rr;
            crack = max(crack, band_px(da, 0.7, fwidth(da)) * step(rr, cl));
        }
        c.rgb = mix(c.rgb, vec3(1.0), crack * 0.8);
        c.a = max(c.a, crack * 0.45 * inside);
    } else if (pat == 4) {  // glowing cracks growing out from the middle (q.x = how far, 0 … 1)
        float a = atan(p.y, p.x), crack = 0.0;
        for (int i = 0; i < 6; ++i) {
            float ca = (float(i) + rnd(seed, float(i) + 40.0) * 0.6) / 6.0 * 6.2831853 + sin(rr / 22.0 + float(i)) * 0.08;
            float da = abs(mod(a - ca + 3.14159265, 6.2831853) - 3.14159265) * rr;
            crack = max(crack, band_px(da, 1.5, fwidth(da)) * step(rr, R * d.q.x));
        }
        c = vec4(mix(d.fill.rgb, d.edge.rgb, crack * 0.6), crack * d.fill.a);
    } else if (pat == 5) {  // marked ground: a faint tint, its edge, worked scratches scattered the same way every frame
        float marks = step(0.78, noise(p / 9.0 + seed)) * 0.55;
        c.a = d.fill.a * inside * (1.0 + marks * 1.8);
    } else if (pat == 6) {  // twisting ground: three spiral bands of churned earth going round, pale rings running out, a rim of lumps
        float turn = d.q.x, a = atan(p.y, p.x), q = rr / R;
        vec3 col = d.fill.rgb;
        float alpha = d.fill.a * inside;
        for (int k = 0; k < 3; ++k) {  // the band's middle line: a = turn + k τ/3 + q · 2.2
            float off = mod(a - turn - float(k) * 2.0943951 - q * 2.2 + 3.14159265, 6.2831853) - 3.14159265;
            float wid = (0.17 - 0.11 * q) / max(q, 0.12);
            if (q > 0.12 && abs(off) < wid) col = k == 1 ? vec3(0.651, 0.537, 0.439) : vec3(0.459, 0.361, 0.220), alpha = max(alpha, 0.86 * inside);
            else if (q > 0.12 && abs(off) < wid + 1.5 / max(rr, 1.0) * 2.0) col = vec3(0.208, 0.122, 0.043), alpha = max(alpha, 0.9 * inside);
        }
        for (int k = 0; k < 2; ++k) {
            float ph = fract(age / 0.9 + float(k) * 0.5), rad = R * (0.2 + 0.85 * ph);
            float ring = band_px(rr - rad, 1.0, fwidth(rr));
            col = mix(col, vec3(0.839, 0.784, 0.659), ring * (1.0 - ph) * 0.8);
            alpha = max(alpha, ring * (1.0 - ph) * 0.67 * inside);
        }
        float lump = step(0.55, noise(vec2(a * 6.0 - turn * 6.0, 1.0))) * band_px(rr - R * 0.97, 3.0, fwidth(rr));
        col = mix(col, vec3(0.345, 0.239, 0.122), lump), alpha = max(alpha, lump * 0.86);
        float rim = band_px(sd, 1.0, fw);
        c = vec4(mix(col, d.edge.rgb, rim), max(alpha, rim * d.edge.a));
    } else if (pat == 7) {  // a lava pool: red, dark crust plates floating, hot lines round them, bubbles popping (q.x = how melted)
        vec2 cell = p / (R * 0.22);
        vec2 ci = floor(cell), cf = fract(cell);
        float best = 9.0, second = 9.0;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                vec2 o = vec2(i, j), h = vec2(hash(ci + o + seed), hash(ci + o + seed + 7.1));
                h = 0.5 + 0.35 * sin(t * 0.4 + 6.2831853 * h);
                float dd = length(o + h - cf);
                if (dd < best) second = best, best = dd;
                else if (dd < second) second = dd;
            }
        float gap = second - best;
        vec3 red = vec3(0.949, 0.055, 0.0), crust = vec3(0.267, 0.125, 0.055), hot = vec3(0.945, 0.969, 0.388);
        vec3 col = gap > 0.16 ? crust : gap > 0.1 ? mix(hot, red, 0.4) : red;
        float bub = 0.0;
        for (int i = 0; i < 5; ++i) {
            float ph = fract(t / 0.6 + rnd(seed, float(i) + 70.0)), ang = rnd(seed, float(i) + 71.0) * 6.2831853, dist = R * 0.7 * sqrt(rnd(seed, float(i) + 72.0));
            bub = max(bub, step(length(p - vec2(cos(ang), sin(ang)) * dist), R * 0.04 * ph));
        }
        col = mix(col, vec3(0.898, 0.498, 0.251), bub);
        c = vec4(col, 0.92 * inside * d.q.x);
    } else if (pat == 8) {  // a water pool: deep blue, a lighter middle, a rim, white curls drifting round
        float a = atan(p.y, p.x), q = rr / R;
        vec3 col = q < 0.7 ? d.edge.rgb : d.fill.rgb;
        float curl = 0.0;
        for (int i = 0; i < 6; ++i) {
            float a0 = float(i) / 6.0 * 6.2831853 + t * 0.5, cr = R * (0.35 + 0.1 * float(i % 3));
            float off = mod(a - a0, 6.2831853);
            curl = max(curl, band_px(rr - cr, 1.0, fwidth(rr)) * step(off, 0.6));
        }
        col = mix(col, vec3(1.0), curl);
        float rim = band_px(sd, 1.0, fw);
        c = vec4(mix(col, d.fill.rgb * 0.45, rim), (0.67 + 0.3 * curl) * inside + rim * 0.3);
    } else if (pat == 9) {  // shock rings running outward (q.x = seconds per ring, q.y = rings, q.z = from, part of the radius)
        float alpha = 0.0;
        for (int k = 0; k < 4; ++k) {
            if (float(k) >= d.q.y) break;
            float ph = d.q.w > 0.5 ? fract(age / d.q.x + float(k) / d.q.y) : age / d.q.x - float(k) / d.q.y;
            if (ph < 0.0 || ph >= 1.0) continue;
            float ring = band_px(rr - R * (d.q.z + (1.0 - d.q.z) * ph), max(d.p.y, 1.0), fwidth(rr));
            alpha = max(alpha, ring * (1.0 - ph));
        }
        c = vec4(d.fill.rgb, d.fill.a * alpha);
    } else if (pat == 10) {  // a skill's own picture laid on the hitbox, along its direction (frame q.z of q.w side by side)
        vec2 dir = d.q.xy, side = vec2(-dir.y, dir.x);
        float u = (dot(p, dir) - d.r.z) / max(d.r.x, 1.0) * 0.5 + 0.5, v = (dot(p, side) - d.r.w) / max(d.r.y, 1.0) * 0.5 + 0.5;
        vec4 tex = texture(u_pic, vec2((clamp(u, 0.0, 1.0) + d.q.z) / max(d.q.w, 1.0), v));
        tex = fx_art(tex, d.pad.x > .5);
        c = vec4(tex.rgb * d.fill.rgb, tex.a * d.fill.a * inside * step(0.0, u) * step(u, 1.0) * step(0.0, v) * step(v, 1.0));
    } else if (pat == 11) {  // a storm's shadow: dark, soft at its edge
        c.a = d.fill.a * clamp(-sd / (R * 0.4), 0.0, 1.0);
    } else if (pat == 12) { // inlaid altar. The outside arc is the actual lock or claim timer.
        // d.box includes the antialias margin. The server's radius is the
        // circle primitive itself, regardless of camera zoom or pack art.
        float radius = max(d.pts[0].z, 1.0);
        float h = rr / radius;
        float turn = fract(atan(p.x, -p.y + .001) / 6.2831853 + 1.0);
        float facet = abs(fract(8.0 * turn + .5) - .5);
        float lock = step(.0001, d.q.y);
        float arc = step(turn, mix(d.q.x, d.q.y, lock));
        float course = band_px(rr - radius, max(4.0, .016*radius), fw);
        float bevel = band_px(rr - radius*.932, 2.3, fw);
        float tracery = band_px(rr - radius * (.78 - .40 * facet), 2.0, fw);
        float teeth = band_px(rr - radius * .86, 3.0, fw) * smoothstep(.105, .17, facet);
        float jewel = band_px((abs(h - .85) + .75 * facet - .088)*radius, 2.2, fw);
        float petals = band_px(rr - radius * (.23 + .60 * facet), 1.6, fw);
        float seal = band_px(rr - radius * .48, 2.0, fw) * lock;
        float pulse = .04 * sin(t * 2.4) * (1.0 - lock);
        vec3 metal = mix(vec3(.68,.55,.35), d.fill.rgb, .27 + .50 * d.q.z);
        float inlay = max(max(tracery,petals), max(seal,bevel));
        float gold = max(teeth,jewel);
        vec3 ink = mix(d.fill.rgb, metal, max(inlay,gold));
        vec3 trim = mix(d.fill.rgb, mix(d.edge.rgb,vec3(.99,.79,.44),lock), arc);
        ink = mix(ink, trim, course);
        float alpha = max(max(course, inlay*.7), gold*.94);
        c = vec4(ink,inside*max(alpha, .095 + pulse + .12*d.q.z + .08*(1.0-h)));
    } else if (pat == 13) { // a tightening web. The perimeter is the server's pull radius.
        float q = d.q.x;
        float a = atan(p.y, p.x + .001);
        float h = rr / max(d.pts[0].z,1.0);
        float rib = abs(fract(a * 2.546479 + .5) - .5);
        float cords = band_px(rib * rr * .3927, .85, fw);
        float loop = fract(h * 6.0 + .22 * sin(rib * 3.14159) + q * .84);
        float lace = band_px((loop - .5) * R / 6.0, 1.0, fw);
        float drawIn = smoothstep(.1,.65,q) * band_px((h-1.0+q*.85)*R,2.2,fw);
        vec3 silk = mix(d.fill.rgb, d.edge.rgb, smoothstep(.54,1.0,q));
        c = vec4(silk, inside * (.075 + .74 * max(drawIn,max(cords,lace) * smoothstep(.04,.2,h))));
    } else if (pat == 14 || pat == 15) {
        // Use the existing signed distance throughout. The outer edge remains
        // the server boundary, with a dark keyline immediately inside it.
        float inset = -sd / max(fw, 1e-5);
        float key = band_px(inset - 1.65, .76, 1.0);
        float ink = .23 * (1.0 - smoothstep(2.0, 7.0, inset));
        if (pat == 14) {
            // One chevron just behind the tip, in the same frame as the skill sheet.
            vec2 dir = d.q.xy;
            float along = dot(p, dir) - d.r.z;
            float across = abs(dot(p, vec2(-dir.y, dir.x)) - d.r.w);
            float span = min(36.0, min(d.r.x * .25, d.r.y * .55));
            float tip = along - d.r.x + .64 * span + .65 * across;
            float accent = band_px(tip, .98, fwidth(tip)) * (1.0 - smoothstep(.5, 1.0, across / max(span, 1.0)));
            ink = max(ink, .88 * accent * d.q.z * smoothstep(2.0, 6.0, span / max(fwidth(along), .001)));
        } else {
            // Sweet zones also read by texture. Fade fine hatching at distant zooms.
            float hatch = (p.x + p.y) / 22.0;
            float spacing = fwidth(hatch);
            float slash = band_px(fract(hatch + .5) - .5, .82, spacing);
            ink = max(ink, .42 * slash * (1.0 - smoothstep(.14, .28, spacing)));
        }
        vec3 pigment = mix(d.edge.rgb, vec3(.065, .045, .11), key * .92);
        float alpha = max(ink, .76 * key) * d.edge.a * inside;
        c.rgb = mix(c.rgb, pigment, alpha / max(alpha + c.a * (1.0 - alpha), .001));
        c.a += (1.0 - c.a) * alpha;
    }
    if (d.edge.a > 0.0 && d.p.y > 0.0 && pat != 6 && pat != 8 && pat != 9) {  // the edge line (pixels wide)
        float e = band_px(sd, d.p.y * 0.5, fw);
        c = vec4(mix(c.rgb, d.edge.rgb, e), max(c.a, e * d.edge.a));
    }
    c.a *= keep;
    if (c.a <= 0.002) discard;
    o_color = fx_out(fx_place(f, c.rgb, w, u_light, pat == 1 ? 1.0 : 0.0), c.a, d.pad.x > 0.5);  // ([U-760] pad.x 1: glowing)
}
