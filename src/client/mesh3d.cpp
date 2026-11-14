// [U-637][U-663] See mesh3d.hpp.
#include "client/mesh3d.hpp"

#include <cmath>

namespace em {

void build_block(Mesh3D& m, float hl, float ht, float h, gfx::Rgba side, gfx::Rgba top) {
    m.clear();
    const float xs[4] = {-hl, hl, hl, -hl}, ys[4] = {-ht, -ht, ht, ht};
    for (float z : {0.f, h})
        for (int k = 0; k < 4; ++k) m.add(xs[k], ys[k], z);
    for (int k = 0; k < 4; ++k) m.add_quad(k, (k + 1) % 4, 4 + (k + 1) % 4, 4 + k, side);
    m.add_quad(4, 5, 6, 7, top);
    m.measure();
}

void Mesh3D::measure() {
    for (Tri& f : t) {  // outward: (C − A) × (B − A)
        const Vtx &A = v[std::size_t(f.a)], &B = v[std::size_t(f.b)], &C = v[std::size_t(f.c)];
        const float ux = C.x - A.x, uy = C.y - A.y, uh = C.h - A.h, vx = B.x - A.x, vy = B.y - A.y, vh = B.h - A.h;
        const float nx = uy * vh - uh * vy, ny = uh * vx - ux * vh, nh = ux * vy - uy * vx, l = std::sqrt(nx * nx + ny * ny + nh * nh);
        if (l > 0) f.nx = nx / l, f.ny = ny / l, f.nh = nh / l;
    }
}

}  // namespace em
