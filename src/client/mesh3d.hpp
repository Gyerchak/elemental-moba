#pragma once
// [U-637][U-663] The only polygons left standing in the world: the convex blocks of walls raised by skills, in the turning cameras
// (GameView::draw_mesh: each corner projected, the faces turned away dropped; a convex body has no face in front of another, so it
// needs no sorting and cannot flicker). Everything else that stands on the map is a model sheet drawn by GameView::draw_model.
#include <vector>

#include "client/draw.hpp"

namespace em {

struct Mesh3D {
    struct Vtx { float x, y, h; };  // world units: x, y on the ground, h up
    struct Tri {                    // corners, colour, its outward normal (measure)
        int a, b, c;
        gfx::Rgba col;
        float nx = 0, ny = 0, nh = 0;
    };
    std::vector<Vtx> v;
    std::vector<Tri> t;
    void measure();  // each face's normal
    // corners anticlockwise as seen from outside (x east, y south, h up)
    int add(float x, float y, float h) { v.push_back({x, y, h}); return int(v.size()) - 1; }
    void add_tri(int a, int b, int c, gfx::Rgba col) { t.push_back({a, c, b, col}); }
    void add_quad(int a, int b, int c, int d, gfx::Rgba col) { add_tri(a, b, c, col), add_tri(a, c, d, col); }
    void clear() { v.clear(), t.clear(); }
};

// a block (a wall): 2·hl long along x, 2·ht thick along y, h high
void build_block(Mesh3D& m, float hl, float ht, float h, gfx::Rgba side, gfx::Rgba top);

}  // namespace em
