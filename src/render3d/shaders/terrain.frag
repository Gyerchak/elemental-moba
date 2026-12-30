#version 450
// [U-667] The ground uses four nearby cells, with
// wavy borders (no square cells); open water and lava move; the light map lays the fog of war and the night over it.
#include "common.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_nrm;
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;  // [U-667] the depth value again, for the effects after the opaque pass (soft particles, decals)
layout(set = 2, binding = 0) uniform sampler2DArray u_ground;  // the surfaces' textures (sRGB)
layout(set = 2, binding = 1) uniform sampler2D u_cells;        // per cell: r = layer, g = flags (1 water, 2 lava, 4 shade, 8 dent, 16 murky, 32 snow, 64 outcrop, 128 bank)
layout(set = 2, binding = 2) uniform sampler2D u_light;        // the fog of war / night per cell
layout(set = 2, binding = 3) uniform sampler2D u_overlay;      // [U-667] the ground layer (skill shapes, rings, the aim …), premultiplied
layout(set = 2, binding = 4) uniform sampler2D u_mappic;      // [U-326] one picture for the whole map (sRGB)
layout(set = 2, binding = 5) uniform sampler2D u_shadow;
layout(set = 3, binding = 0, std140) uniform FrameU { Frame f; };
// [U-667] an exact integer hash of a lattice point (the sin() hash lost its precision far from the origin: its value jumped at every
// lattice border, and the water showed square blocks)
float hash(vec2 p) {
    uvec2 q = uvec2(ivec2(p));
    uint h = q.x * 1597334677u ^ q.y * 3812015801u;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return float((h ^ (h >> 16)) >> 8) / 16777216.0;
}
float noise(vec2 p) {
    vec2 i = floor(p), q = fract(p);
    q = q * q * (3.0 - 2.0 * q);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), q.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), q.x), q.y);
}
float fbm(vec2 p) { return 0.55 * noise(p) + 0.3 * noise(p * 2.1 + 3.7) + 0.15 * noise(p * 4.3 + 9.1); }
#include "landscape.glsl"
void main() {
    vec2 cell = v_world.xz / f.map.y;
    float footprint = max(length(dFdx(cell)),length(dFdy(cell)));
    float t = f.eye.w;
    float paint = f.landscape.x * (1.0-f.mappic.x);
    // [U-776] Keep the brush grain and the material tiles on different axes.
    mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
    vec2 field = turn * cell;
    vec2 wob = vec2(paintNoise(mix(cell*0.62,field*0.43,paint)),
                    paintNoise(mix(cell*0.59,field*0.41,paint)+17.0))-0.5;
    // Keep cell centres fixed. Disturb the outline, never the only sample
    // of a one-cell stepping stone, bridge or puddle.
    vec2 local = abs(fract(cell)-0.5);
    float edgeMotion = smoothstep(0.06,0.42,max(local.x,local.y));
    vec2 c = cell-0.5 + wob*mix(0.92,0.54*edgeMotion,paint);
    vec2 i0 = floor(c), q = c-i0;
    vec2 uv = v_world.xz / f.map.w;
    // Texture gradients must not include a change of scale at the next cell's
    // material. An implicit derivative there chose the coarsest mip at the join.
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    vec2 grainUV = mix(uv*8.0, turn*uv*4.85, paint);
    vec2 gx = dFdx(grainUV), gy = dFdy(grainUV);
    vec3 col = vec3(0.0);
    float wsum=0.0, water=0.0, lava=0.0, shade_k=0.0, dent=0.0, murky=0.0, snow=0.0;
    float stone=0.0, wood=0.0, grass=0.0, road=0.0, sand=0.0, earth=0.0, deep=0.0, shore=0.0, occlusion=0.0, outcrop=0.0;
    // Reuse the anchor sample across a field of one material. Only boundaries
    // need additional texture lookups. The layer order is in terrain.cpp.
    int firstLayer = -1;
    vec3 firstTex = vec3(0);
    for (int k = 0; k < 4; ++k) {
        ivec2 o = ivec2(k & 1, k >> 1);
        ivec2 ic = clamp(ivec2(i0) + o, ivec2(0), ivec2(int(f.map.z) - 1));
        vec4 cl = texelFetch(u_cells, ic, 0);
        float w = (o.x == 1 ? q.x : 1.0 - q.x) * (o.y == 1 ? q.y : 1.0 - q.y);
        float edge = w;
        w = mix(w*w, w*cl.b, paint);
        int flags = int(cl.g*255.0+0.5);
        int layer = int(cl.r*255.0+0.5);
        vec3 tex = firstTex;
        if (layer != firstLayer) {
            float tileScale = mix(1.0, layer == 0 ? 2.45 : layer == 5 ? 4.0/2.6 : 1.45, paint);
            tex = textureGrad(u_ground, vec3(uv*tileScale,layer), dx*tileScale, dy*tileScale).rgb;
            // Keep the pack's joints aligned on dressed stone and planks.
            float fine = 0.30 * (1.0 - paint*float(layer == 5 || layer == 6 || layer == 9));
            if (fine > 0.0) tex = mix(tex, textureGrad(u_ground,vec3(grainUV,layer),gx,gy).rgb, fine);
            if (k == 0) { firstTex = tex; firstLayer = layer; }
        }
        col += w*tex;
        water += w*float(flags&1), lava += w*float((flags>>1)&1);
        shade_k += w*float((flags>>2)&1), dent += w*float((flags>>3)&1);
        murky += w*float((flags>>4)&1), snow += w*float((flags>>5)&1);
        grass += w*float(layer==0 || layer==13);
        road += w*float(layer==9);
        float ridge = float((flags>>6)&1);
        stone += w*(float(layer==5)-ridge);
        outcrop += w*ridge;
        wood += w*float(layer==6);
        sand += w*float(layer==4);
        earth += w*float(layer==1 || layer==10 || layer==11 || layer==14);
        deep += w*float(layer==7);
        occlusion += cl.a*edge;
        shore += edge * ((flags&1)!=0 ? cl.b : (flags&128)!=0 ? -cl.b : -1.0);
        wsum += w;
    }
    col /= wsum; water/=wsum; lava/=wsum; shade_k/=wsum; dent/=wsum; murky/=wsum;
    snow/=wsum; deep/=wsum; grass/=wsum; road/=wsum; sand/=wsum; earth/=wsum;
    stone/=wsum; wood/=wsum; outcrop/=wsum;
    // [U-777] Broad washes follow a ridge at a different scale and angle
    // from the fine strokes. Keep small variations out of the flat shade.
    vec2 washUV = field*vec2(0.036,0.060) + wob*0.11;
    vec3 dye = vec3(paintNoise(washUV), noise(cell*0.158+wob*0.41), noise(field*0.64+wob));
    float grain = noise(field*2.15);
    float aa = min(0.23, footprint*0.32);
    float bank = smoothstep(-0.16-aa,0.16+aa,shore);
    bank = mix(bank*smoothstep(0.0,0.10,water),1.0,smoothstep(0.90,1.0,water));
    water = mix(water,bank,paint);
    vec3 art = col;
    if (grass>0.001) art = mix(art,meadow(cell,col,dye,occlusion,grain,footprint),grass);
    if (outcrop>0.001) art = mix(art,scree(col,dye,grain,occlusion),outcrop);
    if (stone>0.001) art = mix(art,court(cell,col,dye,footprint),smoothstep(0.06,0.94,stone));
    if (wood>0.001) art = mix(art,timber(cell,col,footprint),smoothstep(0.12,0.88,wood));
    if (road>0.001) {
        float cover = smoothstep(0.09,0.91,road+(grain-0.5)*0.15);
        art = mix(art,paving(cell,col,dye.x,footprint),cover);
        art *= 1.0 - 0.39*cover*(1.0-cover);
    }
    vec3 clay = mix(vec3(0.194,0.114,0.080),vec3(0.42,0.265,0.131),smoothstep(0.30,0.66,dye.x));
    art = mix(art,clay*(0.84+0.31*dye.y),0.48*earth);
    art *= 1.0 + 0.055*sand*sin(cell.y*3.2 + dye.y*5.0 + cell.x*0.83);
    // Damp sand follows the same waterline as the foam on the opposite side.
    float damp = smoothstep(-0.60,-0.04,shore) * (1.0-water) * (sand + 0.55*earth);
    art *= mix(vec3(1),vec3(0.54,0.66,0.73),damp);
    art = mix(art,vec3(0.46,0.69,0.84)*(0.72+0.34*dye.z),0.43*snow);
    // Warm grassy openings, cool shadow pools beneath the canopy.
    art *= 0.89+0.15*dye.x+0.06*dye.z;
    art *= mix(vec3(1),vec3(0.33,0.54,0.68),occlusion*0.83);
    col = mix(col,art,paint);
    // Quiet the high frequencies of distant painted ground behind units.
    // Use existing screen-space texture footprint and broad canopy samples.
    float distant = smoothstep(0.07,0.34,footprint);
    float value = dot(col,vec3(0.2126,0.7152,0.0722));
    col = mix(col,vec3(value)*vec3(0.91,1.00,1.09),paint*distant*0.17);
    col *= mix(vec3(1.0),vec3(0.85,0.91,1.05),paint*occlusion*0.6);
    // Resolve shallow relief from the local stone joints. The texture's
    // own mip levels attenuate distant detail. Never offset projected decals.
    vec2 normalSlope = vec2(0.0);
    if (f.mappic.x>0.0) {
        vec2 st = v_world.xz*f.map.x;
        vec2 du = dFdx(st), dv = dFdy(st);
        vec3 painted = textureGrad(u_mappic,st,du,dv).rgb;
        float relief = f.mappic.w*f.mappic.x*(1.0-smoothstep(0.18,0.65,footprint));
        if (relief>0.0001 && f.mappic.z>0.5) {
            vec2 texel = 1.0/vec2(textureSize(u_mappic,0));
            const vec3 lum = vec3(0.2126,0.7152,0.0722);
            float west = dot(textureGrad(u_mappic,st-vec2(texel.x,0),du,dv).rgb,lum);
            float east = dot(textureGrad(u_mappic,st+vec2(texel.x,0),du,dv).rgb,lum);
            float north = dot(textureGrad(u_mappic,st-vec2(0,texel.y),du,dv).rgb,lum);
            float south = dot(textureGrad(u_mappic,st+vec2(0,texel.y),du,dv).rgb,lum);
            float center = dot(painted,lum);
            float contrast = 1.0 / (0.18+center*1.6);
            normalSlope = clamp(vec2(west-east,north-south)*contrast,vec2(-0.45),vec2(0.45))*relief;
            float seam = clamp((0.25*(west+east+north+south)-center)*contrast,-0.05,0.16);
            painted *= 1.0-relief*seam;
        }
        col = mix(col,painted,f.mappic.x);
    }
    col *= 1.0-0.35*shade_k-0.4*dent-0.18*snow;
    // [U-777] Cast shadows cut the warm key, leaving the blue skylight.
    // Water reflects the sky uniformly, even on a sloping bank.
    vec3 n = normalize(v_nrm+vec3(normalSlope.x,0.0,normalSlope.y));
    float cover = castShade(f,v_world,u_shadow,0.8);
    float exposure = 1.0-0.85*cover;
    vec3 direct = sunWash(f)*exposure;
    float slope = max(0.0,dot(n,f.sun_dir.xyz));
    vec3 lit = col * (skyFill(f,n.y) + direct*slope);
    if (water*paint>0.001) {
        vec3 wet = river(cell,col,deep,shore,murky,t,dye,footprint);
        lit = mix(lit,wet*(skyFill(f,1.0)+direct*max(0.0,f.sun_dir.y)),water*paint);
    }
    lit = pigment(lit,f.sun_col.w);
    if (lava > 0.01) {  // lava: a slow crust, glowing cracks that pulse; it shines by itself
        vec2 p = cell;
        float g = fbm(p * 0.3 + vec2(t * 0.05, -t * 0.03)) + 0.06 * sin(t * 1.6 + p.x * 0.4 + p.y * 0.3);
        float hot = smoothstep(0.42, 0.68, g);
        lit = mix(lit, to_linear(mix(vec3(0.55, 0.07, 0.01), vec3(1.0, 0.82, 0.25), hot)) * 1.4, lava);
    }
    vec3 srgb = to_srgb(place_light(f, lit, v_world, u_light));
    // [U-667] what the 2D code lays on the ground (drawn over a clear picture: premultiplied), over the lit ground, as bright as drawn
    vec2 ouv = v_world.xz * f.overlay.xy + f.overlay.zw;
    if (ouv.x >= 0.0 && ouv.y >= 0.0 && ouv.x <= 1.0 && ouv.y <= 1.0) {
        vec4 ov = texture(u_overlay, ouv);
        srgb = ov.rgb + srgb * (1.0 - ov.a);
    }
    o_color = vec4(srgb, 1.0);
    o_depth = vec4(gl_FragCoord.z);
}
