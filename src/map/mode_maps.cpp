// [U-691][U-693] [sec-modes] the maps of the League mode presets (Claude idea places, elemental; the original layouts only as a
// guide): the Seal Ring (Dominion's ring of five points), the Howling Gorge (ARAM's one frozen lane) and the Ember Pit (Arena's
// pits with team platforms). Same grid and cells as the other maps; Earth = the point mirror of Fire.
#include "map/mode_maps.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "map/default_map.hpp"
#include "map/map_noise.hpp"

namespace em {

namespace {
constexpr int N = kGridSize, M = N - 1;
using mapnoise::hash;
Cell chasm() {
    Cell c;
    c.set_surface(Surface::Stone);
    c.set_walk(Walk::Blocked);
    c.set_elevation(-2);
    return c;
}
void tree(Cell& c) {
    c.set_tree(Tree::Alive);
    c.set_vision_fog(SenseBlock::Full);
    c.set_skill_fog(SenseBlock::Full);
}
void bush(Cell& c) {
    c.set_bush(Bush::Alive);
    c.set_vision_fog(SenseBlock::Brush);
}
double seg_dist(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    const double t = l2 > 0 ? std::clamp(((px - ax) * dx + (py - ay) * dy) / l2, 0.0, 1.0) : 0.0;
    return std::hypot(px - (ax + t * dx), py - (ay + t * dy));
}
// the Fire half made (west of the middle: by_x, else below the diagonal: the side of the bottom-left base), the Earth half its point mirror
template <class F> Grid mirrored(bool by_x, F&& cell) {
    Grid g;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const bool fire = by_x ? x < N / 2 : (x < y || (x == y && x < N / 2));
            g.at(x, y) = fire ? cell(x, y) : cell(M - x, M - y);
        }
    return g;
}
}  // namespace

// ---- the Seal Ring: a ring track round a walled middle with four aisles to the centre plaza; the bases at its west / east ends
Grid make_seal_ring() {
    return mirrored(true, [](int cx, int cy) {
        const double x = cx + 0.5, y = cy + 0.5, r = std::hypot(x - 256, y - 256);
        const bool track = std::abs(r - 176) <= 17;
        const bool base = std::hypot(x - 44, y - 256) <= 30;
        const bool gate = x >= 44 && x <= 96 && std::abs(y - 256) <= 11;
        const bool inner = r < 159;
        if (!(track || base || gate || inner)) return chasm();
        Cell c;
        c.set_surface(track ? Surface::StoneRoad : base ? Surface::Stone : Surface::Land);
        if (inner && !track) {
            // the aisles (the diagonals) and the plaza stay open; groves and brush between them hide who walks there
            const double ax = std::abs(x - 256), ay = std::abs(y - 256);
            const bool aisle = std::abs(ax - ay) < 9 || r < 36 || r > 150;
            const int h = int(hash(cx / 4, cy / 4, 31) % 100);
            if (r < 30) c.set_surface(Surface::Stone);
            else if (!aisle && h < 30) tree(c);
            else if (!aisle && h < 55) bush(c);
            else if (aisle) c.set_surface(Surface::ForestPath);
        }
        if (track && std::abs(r - 176) > 14 && hash(cx / 3, cy / 3, 7) % 100 < 18) bush(c);
        return c;
    });
}

// ---- the Howling Gorge: one wide frozen lane along the diagonal between the two bases, icy cliffs on both sides
Grid make_howling_gorge() {
    return mirrored(false, [](int cx, int cy) {
        const double x = cx + 0.5, y = cy + 0.5;
        const double off = std::abs(x + y - 512) / std::sqrt(2.0);  // from the lane's middle line
        const double along = (x - y) / std::sqrt(2.0);              // along it (the Fire base is at about −304)
        const double half = 21 + 6 * std::exp(-along * along / (2 * 90.0 * 90.0));  // wider in the middle
        const bool base = std::hypot(x - 40, y - 471) <= 38;
        const bool lane = off <= half && std::abs(along) <= 300;
        if (!(lane || base)) {
            Cell c = chasm();
            c.set_surface(Surface::Glacier);
            return c;
        }
        Cell c;
        c.set_surface(base ? Surface::Stone : off < 4 ? Surface::StoneRoad : Surface::Glacier);
        if (!base && off > half - 4 && hash(cx / 3, cy / 3, 11) % 100 < 35) bush(c);  // brush along the cliffs
        if (!base && std::abs(along) < 30 && off > 8 && off < 16 && hash(cx / 2, cy / 2, 13) % 100 < 60) bush(c);  // the middle brushes (the pups)
        return c;
    });
}

// ---- the Ember Pit: four round pits (the fights), eight team platforms at the edges, stone bridges between them all
Grid make_ember_pit() {
    Grid g;
    static constexpr double kPits[][2] = {{150, 150}, {362, 150}, {150, 362}, {362, 362}};
    static constexpr double kPlat[][2] = {{40, 256}, {471, 255}, {256, 40}, {255, 471}, {40, 40}, {471, 471}, {40, 471}, {471, 40}};
    for (int cy = 0; cy < N; ++cy)
        for (int cx = 0; cx < N; ++cx) {
            const double x = cx + 0.5, y = cy + 0.5;
            double pit = 1e9, plat = 1e9;
            for (const auto& p : kPits) pit = std::min(pit, std::hypot(x - p[0], y - p[1]));
            for (const auto& p : kPlat) plat = std::min(plat, std::hypot(x - p[0], y - p[1]));
            // the bridges: the cross through the middle, the lines through the pits, the corners to their pits
            double br = std::min({std::abs(y - 256), std::abs(x - 256), std::abs(y - 150), std::abs(y - 362), std::abs(x - 150), std::abs(x - 362)});
            br = std::min({br, seg_dist(x, y, 40, 40, 150, 150), seg_dist(x, y, 471, 471, 362, 362), seg_dist(x, y, 40, 471, 150, 362), seg_dist(x, y, 471, 40, 362, 150)});
            const bool inside = x > 22 && x < 490 && y > 22 && y < 490;
            Cell c;
            if (pit <= 52) {
                c.set_surface(pit > 48 ? Surface::Stone : Surface::Sand);
                if (pit > 30 && pit < 40 && hash(cx / 3, cy / 3, 17) % 100 < 12) bush(c);
            } else if (plat <= 20) {
                c.set_surface(Surface::Stone);
            } else if (br <= 4 && inside) {
                c.set_surface(Surface::StoneRoad);
            } else {
                c = chasm();
                c.set_surface(Surface::Magma);
                c.set_walk(Walk::Blocked);
            }
            g.at(cx, cy) = c;
        }
    return g;
}

}  // namespace em
