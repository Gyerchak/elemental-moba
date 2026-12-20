// [U-773] World-space brushwork. All distances in map cells; painting keeps
// the resource pack's surfaces, masks, and the original walkable boundaries.
float paintNoise(vec2 p) {
    return 0.62*noise(p) + 0.26*noise(mat2(1.7,-1.3,1.3,1.7)*p+9.13) + 0.12*noise(p*5.2);
}

float swatch(vec2 p, float aa) {
    vec2 g = floor(p), q = fract(p) - 0.5;
    float v = hash(g + 121.0);
    q += (vec2(v, hash(g + 5.0)) - 0.5)*0.45;
    q.x += (v - 0.36)*q.y*0.9;
    float blade = length(q*vec2(4.0,1.32));
    return (1.0-smoothstep(0.31-aa,0.34+aa,blade)) * smoothstep(0.39,0.80,v);
}

vec3 meadow(vec2 p, vec3 base, vec3 dyes, float grove, float grain, float footprint) {
    // [U-777] Three connected washes of jade, with a warmer dry edge.
    // Pick a plane at the field scale and break its edge with the brush.
    float field = dyes.x + 0.16*(dyes.y-0.5) + 0.07*(dyes.z-0.5);
    float halfLight = smoothstep(0.33,0.44,field);
    float opening = smoothstep(0.56,0.68,field);
    vec3 ink = mix(vec3(0.038,0.130,0.105),vec3(0.092,0.229,0.146),halfLight);
    ink = mix(ink,vec3(0.209,0.329,0.142),opening);
    ink = mix(ink,vec3(0.030,0.098,0.092),0.51*grove);
    ink *= 0.92 + 0.15*smoothstep(0.40,0.58,dyes.z);
    vec3 cover = mix(ink,base,0.28);
    float close = (1.0-smoothstep(0.085,0.30,footprint))*f.landscape.y;
    if (close > 0.0 && f.mappic.z > 0.5) {
        vec2 tuft = mat2(0.90,0.435,-0.435,0.90)*p;
        tuft += vec2(dyes.y*0.85,dyes.x*1.6);
        float flick = swatch(tuft*vec2(2.2,1.34),min(0.23,footprint*1.6));
        float dry = swatch((tuft+vec2(31.3,-4.7))*vec2(3.4,2.2),min(0.24,footprint*2.7));
        cover *= 1.0 + close * (0.32*flick-0.18*dry) * smoothstep(0.23,0.55,dyes.z);
        vec2 a = tuft*0.98;
        vec2 id = floor(a);
        float seed = hash(id+22.0);
        vec2 bud = fract(a) - vec2(0.25,0.30) - vec2(hash(id),hash(id+48.0))*0.4;
        float dots = min(length(bud-vec2(0.065,0.10)), min(length(bud),length(bud-vec2(-0.109,0.044))));
        float petals = (1.0-smoothstep(0.025,0.047+footprint*0.35,dots))*smoothstep(0.855,0.948,seed);
        float cluster = smoothstep(0.41,0.55,dyes.x)*smoothstep(0.36,0.55,dyes.y);
        cover = mix(cover,vec3(0.92,0.65,0.23),petals*close*cluster*(0.52+0.42*grain));
    }
    return cover;
}

vec3 paving(vec2 pos, vec3 base, float age, float footprint) {
    // Staggered dressed stones, chipped joins, raised light-catching lip.
    vec2 p = (pos + 0.085*vec2(noise(pos*1.7),noise(pos*1.2+4.0)))*vec2(0.44,0.73);
    p.x += 0.5*mod(floor(p.y),2.0);
    vec2 q = fract(p), id = floor(p);
    vec2 g = min(q,1.0-q)*vec2(1.66,1);
    float nick = abs(g.x-g.y) < 0.037 ? 0.013 : 0.0;
    float seam = min(g.x,g.y)-nick;
    float aa = clamp(footprint*0.55,0.009,0.095);
    float light = (1.0-smoothstep(0.032,0.055+aa,min(q.x*1.66,q.y)))*0.20;
    float face = smoothstep(0.012-aa,0.020+aa,seam);
    float seed = hash(id+147.7);
    vec3 stone = mix(base,mix(vec3(0.154,0.188,0.196),vec3(0.385,0.323,0.224),age),0.66);
    stone *= 0.90 + seed*0.21 + light;
    return mix(stone*vec3(0.46,0.48,0.50),stone,mix(1.0,face,1.0-smoothstep(0.16,0.4,footprint)));
}

// [U-776] Weathered rock skirts use the same stone texture as courtyards.
// Broken edges and moss soften the base of a ridge without hiding the stone.
vec3 scree(vec3 base, vec3 dye, float grain, float shade) {
    vec3 shale = mix(vec3(0.112,0.121,0.115),vec3(0.258,0.247,0.207),dye.y);
    float lichen = smoothstep(0.55,0.74,0.61*dye.z+0.29*grain+0.18*shade);
    vec3 rock = mix(shale,base,0.31) * (0.86+0.29*grain);
    return mix(rock,vec3(0.095,0.149,0.067),lichen*0.68);
}

vec3 river(vec2 p, vec3 base, float deep, float shore, float swamp, float t, vec3 dye, float footprint) {
    float shoal = 1.0-smoothstep(0.12,0.93,shore);
    float speed = f.landscape.z;
    vec2 q = mat2(0.82,0.572,-0.572,0.82)*p;
    q += vec2(speed*t*0.34,0.0);
    float flow = noise(q*vec2(0.20,0.56)+dye.z*0.68);
    float ripple = noise(q*vec2(0.36,1.35) + vec2(-speed*t*0.23,speed*t*0.17) + flow);
    float wave = 0.55*flow + 0.45*ripple;
    vec3 wash = mix(vec3(0.020,0.164,0.183),vec3(0.007,0.056,0.104),clamp(0.12+0.77*deep+0.26*dye.x,0.0,1.0));
    wash = mix(wash,vec3(0.048,0.295,0.251),0.64*shoal);
    wash = mix(wash,vec3(0.039,0.098,0.066),swamp*0.93);
    wash = mix(wash,base,0.15);
    wash *= 0.78 + 0.17*smoothstep(0.33,0.39,wave) + 0.24*smoothstep(0.60,0.66,wave);
    vec3 view = normalize(f.eye.xyz-v_world);
    float fresnel = pow(1.0-abs(view.y),3.0);
    wash = mix(wash,f.haze_col.rgb,(0.028+0.36*fresnel)*(1.0-0.76*swamp));
    // [U-776] Flecks break along the moving crest. Both lines of the shore
    // follow the filtered bank, independent of the deep/shallow boundary.
    float close = 1.0-smoothstep(0.19,0.53,footprint);
    float strand = noise(q*vec2(0.39,3.8) + ripple*0.6);
    float crest = smoothstep(0.64,0.79,wave)*smoothstep(0.57,0.82,strand)*speed;
    float aa = min(0.095,footprint*0.27);
    float run = 0.09 + 0.12*(flow-0.5) + 0.041*sin(speed*t*1.17+dye.z*5.0);
    float rim = 1.0-smoothstep(0.012,0.054+aa,abs(shore-run));
    float spray = 1.0-smoothstep(0.030,0.086+aa,abs(shore-0.39-run-0.14*(wave-0.5)));
    float foam = rim*(0.07+0.40*smoothstep(0.34,0.67,ripple)) + 0.19*spray*smoothstep(0.45,0.73,flow);
    foam = (foam*(0.43+0.57*close) + 0.22*crest*close) * (1.0-0.84*swamp);
    // Warm flecks only on crests facing the sun. Fade below a pixel.
    vec2 sun = f.sun_dir.xz;
    float reflected = max(0.0,-dot(view.xz,sun));
    float gilt = 0.18 + 0.77*smoothstep(0.10,0.60,reflected);
    vec3 glint = mix(vec3(0.49,0.84,0.81),vec3(0.96,0.66,0.31),gilt*crest);
    return mix(wash,glint,clamp(foam,0.0,1.0));
}

// [U-776] Stone courts. A few dark bands with brass inlays join larger
// groups of slabs. Raised lips catch the sun at close range. At distance the
// small cuts fade before the pattern can break up into isolated bright pixels.
vec3 court(vec2 p, vec3 base, vec3 dye, float footprint) {
    vec2 grid = p/2.6;
    vec2 q = fract(grid), edge = min(q,1.0-q);
    float aa = clamp(footprint/2.6,0.003,0.085);
    float close = 1.0-smoothstep(0.025,0.094,aa);
    float mortar = 1.0-smoothstep(0.006-aa,0.014+aa,min(edge.x,edge.y));
    float warm = hash(floor(grid));
    // Slightly cooler slabs keep the bronze work distinct from sunlight.
    vec3 slabs = mix(vec3(0.170,0.202,0.218),vec3(0.370,0.325,0.245),0.23+0.47*warm);
    slabs = mix(slabs,base,0.39)*(0.79+0.19*dye.x+0.09*dye.y+0.045*dye.z);
    vec2 sun = mix(q,1.0-q,step(vec2(0),f.sun_dir.xz));
    float lip = 1.0-smoothstep(0.012,0.032+aa,min(sun.x,sun.y));
    slabs *= 1.0 + (0.13*lip-0.31*mortar)*close;

    vec2 gap = abs(fract(grid/6.0+0.5)-0.5)*6.0;
    float seam = min(gap.x,gap.y);
    float corner = gap.x+gap.y;
    float band = 1.0-smoothstep(0.106-aa,0.114+aa,seam);
    float medallion = 1.0-smoothstep(0.50-aa,0.51+aa,corner);
    float brass = mix(abs(seam-0.059),abs(corner-0.39),medallion);
    float trim = 1.0-smoothstep(0.008,0.018+aa,brass);
    float pin = 1.0-smoothstep(0.060,0.078+aa,length(gap));
    float outline = 1.0-smoothstep(0.010,0.023+aa,abs(length(gap)-0.18));
    vec3 tile = mix(slabs,slabs*vec3(0.39,0.52,0.61),max(band,medallion));
    float accent = max(max(trim,outline)*close,pin);
    return mix(tile,vec3(0.475,0.278,0.096)*(0.73+dye.y*0.45),accent*0.76);
}

vec3 timber(vec2 cell, vec3 base, float footprint) {
    vec2 p = vec2(cell.x*1.6,cell.y*0.18);
    p.y += hash(vec2(floor(p.x),0.0));
    vec2 edge = 0.5 - abs(fract(p)-0.5);
    float seed = hash(floor(p));
    float groove = min(edge.x*0.625,edge.y*5.55);
    float seam = 1.0-smoothstep(0.008,0.021+footprint*0.42,groove);
    float peg = length(vec2((edge.x-0.18)*0.625, (edge.y-0.037)*5.55));
    float grain = noise(vec2(p.x*7.0+0.20*sin(p.y*6.28),p.y*2.0));
    vec3 tint = mix(vec3(0.184,0.087,0.054),vec3(0.415,0.235,0.116),seed);
    vec3 deck = mix(base,tint,0.58)*(0.83+0.30*grain);
    return deck*(1.0-0.46*seam)*(0.46+0.54*smoothstep(0.021,0.035+footprint*0.18,peg));
}
