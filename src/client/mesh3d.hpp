#pragma once
// [U-637] Real 3D models of what stands still in the world: buildings, the air temple, trees (model.glb next to their sprite sheet,
// read by a small glTF-binary reader: positions, texture coordinates, material colours, one picture), and the rocks, icebergs and
// wall blocks built here. GameView::draw_mesh draws one with the camera that is on (every corner projected, the triangles far → near,
// lit by the same sun as the sheets), so a turning camera shows the same body the classic view shows as a picture.
#include <SDL3/SDL.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "client/draw.hpp"
#include "client/resources.hpp"

namespace em {

struct Mesh3D {
    struct Vtx { float x, y, h, u, v; };        // world units at size 1: x, y on the ground, h up (the front looks to +y); picture place
    struct Tri {  // corners, colour (× the picture); over: a mark on a face, sorted this much nearer; its outward normal (measure)
        int a, b, c;
        gfx::Rgba col;
        float over = 0, nx = 0, ny = 0, nh = 0;
    };
    std::vector<Vtx> v;
    std::vector<Tri> t;
    SDL_Texture* tex = nullptr;  // one picture for the whole model (nullptr: colours only)
    float reach = 0, top = 0;    // the farthest corner from the foot point, the highest one
    Mesh3D() = default;
    Mesh3D(const Mesh3D&) = delete;
    Mesh3D& operator=(const Mesh3D&) = delete;
    ~Mesh3D();
    void measure();  // reach and top from the corners, each face's normal
    // the shapes made here: corners anticlockwise as seen from outside (x east, y south, h up); kept with a glb's turn
    int add(float x, float y, float h) { v.push_back({x, y, h, 0, 0}); return int(v.size()) - 1; }
    void add_tri(int a, int b, int c, gfx::Rgba col, float over = 0) { t.push_back({a, c, b, col, over}); }
    void add_quad(int a, int b, int c, int d, gfx::Rgba col, float over = 0) { add_tri(a, b, c, col, over), add_tri(a, c, d, col, over); }
    void clear() { v.clear(), t.clear(); }
};

// [U-611][U-637] a map rock / iceberg: an angular lump of facets round its cell, `radius` wide and `height` high (world units),
// `spike` = how much higher its point rises; the shape follows the cell's hash (the same lump in every camera)
void build_lump(Mesh3D& m, std::uint32_t hash, float radius, float height, float spike, gfx::Rgba col, gfx::Rgba top);
// a block (a wall): 2·hl long along x, 2·ht thick along y, h high
void build_block(Mesh3D& m, float hl, float ht, float h, gfx::Rgba side, gfx::Rgba top);
// [U-652] the shop at size 1: walls with a stone foot and the counter opening, a striped awning, a roof with gables, the coin sign
// and a banner in the team colour; its front looks to +y
void build_shop(Mesh3D& m, gfx::Rgba banner);

class Meshes {
public:
    void init(Resources* res) { res_ = res; }
    // the 3D model for a sprite sheet id: model.glb in the SAME folder as the sheet the classic view shows (models_hd/<id>, else
    // models/<id>; never another one — the low models/ glbs of champions are old placeholders); nullptr = none
    const Mesh3D* get(const std::string& id);

private:
    Resources* res_ = nullptr;
    std::map<std::string, std::unique_ptr<Mesh3D>> cache_;
};

}  // namespace em
