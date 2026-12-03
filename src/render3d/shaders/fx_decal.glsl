// [U-667] One ground decal (std430, 320 bytes; effects.hpp FxDecal → effects.cpp GpuDecal): a box over the ground that paints a shape
// on whatever ground the opaque pass drew inside it.
struct Decal {
    vec4 box;     // centre x, z, half size x, z (units)
    vec4 span;    // y lo, y hi, shape (0 circles, 1 polygon, 2 ring, 3 the whole box), n (circles / corners)
    vec4 fill;    // rgba 0…1 (sRGB)
    vec4 edge;    // rgba
    vec4 p;       // x = pattern, y = edge width (pixels), z = age (s), w = seed
    vec4 q;       // the pattern's numbers
    vec4 r;       // picture: half length along its direction, half width, its middle along it and across it
    vec4 pad;     // x = 1: a glowing (additive) decal [U-760]
    vec4 pts[12]; // circles (x, z, r, 0) from the centre; polygon corners as pairs (x0, z0, x1, z1)
};
