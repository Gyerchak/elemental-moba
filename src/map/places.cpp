// [U-638] See places.hpp.
#include "map/places.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "map/map_noise.hpp"

namespace em {

namespace {
using mapnoise::hash;
using mapnoise::smooth_noise;
constexpr int M = kGridSize - 1;
constexpr double kPi = std::numbers::pi;

std::uint32_t salt_of(CellPt c) { return hash(c.first, c.second, 71); }  // each place its own look

double depth_at(const MapPlace& p, int x, int y) {  // x, y: the cell on the Fire side (the mirror copy is the same)
    const double dx = x - p.at.first, dy = y - p.at.second;
    const double wobble = p.kind == PlaceKind::Swamp ? 0.35 : 0.12;
    return std::hypot(dx, dy) / std::max(1, p.radius) + (smooth_noise(x + 0.5, y + 0.5, 5, salt_of(p.at)) - 0.5) * wobble;
}
double angle_canon(const MapPlace& p, int k) {
    const std::uint32_t h = hash(p.at.first, p.at.second, 72 + std::uint32_t(k));
    return double(salt_of(p.at) % 628) / 100.0 + k * 2 * kPi / kLavaStreams + (double(h % 100) / 100.0 - 0.5) * 0.8;
}
// the lava on a volcano's slopes: streams from the crater down, and a pool where each ends
bool slope_lava(const MapPlace& p, int x, int y, double d) {
    const double dx = x - p.at.first, dy = y - p.at.second, r = std::hypot(dx, dy), R = std::max(1, p.radius);
    for (int k = 0; k < kLavaStreams; ++k) {
        const double th = angle_canon(p, k) + std::sin(r * 0.35 + k) * 0.12;  // it meanders a little
        const double end = 0.70 * R, px = p.at.first + std::cos(angle_canon(p, k)) * end, py = p.at.second + std::sin(angle_canon(p, k)) * end;
        if (std::hypot(x - px, y - py) < 0.14 * R * (1 + (smooth_noise(x, y, 3, 73) - 0.5) * 0.5)) return true;  // the pool
        const double da = std::remainder(std::atan2(dy, dx) - th, 2 * kPi);
        if (d >= kCraterDepth && r <= end && std::abs(da) * r < 1.1 + 0.6 * smooth_noise(x, y, 4, 74)) return true;
    }
    return false;
}

Cell swamp_cell(Cell c, const MapPlace& p, int x, int y, double d) {
    const Surface s = c.surface();
    // roads, paths, bridges, the sea, rocks and anything built stay; the swamp takes the land, the water and the forest
    if (c.wall() != Wall::None || (c.walk() == Walk::Blocked && c.tree() != Tree::Alive) ||
        !(s == Surface::Land || s == Surface::Dryland || s == Surface::Sand || s == Surface::Water || s == Surface::Mud))
        return c;
    const double w = 0.75 * smooth_noise(x + 0.5, y + 0.5, 7, salt_of(p.at) + 1) + 0.25 * smooth_noise(x + 0.5, y + 0.5, 3, 62);
    const double wet = 0.36 + 0.26 * (1 - d);  // more water towards the middle
    c.set_surface(w < wet ? Surface::Water : Surface::Mud);  // murky shallow water (wade through), mud (slows)
    c.set_tree(Tree::None), c.set_bush(Bush::None), c.set_elevation(0), c.set_walk(Walk::Walk);
    c.set_vision_fog(SenseBlock::None), c.set_skill_fog(SenseBlock::None);
    // reeds (brush: they hide who stands inside) along the edges of the water, a few on the rim
    if ((std::abs(w - wet) < 0.05 && hash(x, y, 63) % 100 < 55) || (d > 0.8 && hash(x, y, 65) % 100 < 20)) c.set_bush(Bush::Alive), c.set_vision_fog(SenseBlock::Brush);
    // a few gnarled trees: at most one 2 × 2 tree in every 9 × 9 block, on mud
    const std::uint32_t b = hash(x / 9, y / 9, salt_of(p.at) + 2);
    const int ox = 1 + int(b / 7 % 6), oy = 1 + int(b / 61 % 6);
    if (b % 100 < 30 && d < 0.85 && c.surface() == Surface::Mud && (x % 9 == ox || x % 9 == ox + 1) && (y % 9 == oy || y % 9 == oy + 1)) {
        c.set_bush(Bush::None), c.set_tree(Tree::Alive);
        c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full);
    }
    return c;
}

Cell volcano_cell(Cell c, const MapPlace& p, int x, int y, double d) {
    const Surface s = c.surface();
    if (s == Surface::StoneRoad || s == Surface::Wood || s == Surface::DeepWater) return c;  // lanes, bridges and the sea stay
    c.set_tree(Tree::None), c.set_bush(Bush::None), c.set_wall(Wall::None), c.set_walk(Walk::Walk), c.set_elevation(0);
    c.set_vision_fog(SenseBlock::None), c.set_skill_fog(SenseBlock::None);
    const bool lava = d < kCraterDepth || slope_lava(p, x, y, d);
    c.set_surface(lava ? Surface::Magma : Surface::Stone);
    if (d < kMountainDepth) {  // the mountain: raised rock nobody walks on; its height stops sight, skills fly over it (like the temple)
        c.set_walk(Walk::Blocked);
        c.set_elevation(d < kCraterDepth ? 5 : std::clamp(2 + int((kMountainDepth - d) / (kMountainDepth - kCraterDepth) * 5), 2, 6));
        return c;
    }
    if (lava) return c;  // the slopes: lava that burns, cooled black rock
    for (int k = 0; k < kLavaStreams; ++k) {  // a boulder of cooled lava between each two streams (a real rock: cover; it breaks and grows back)
        const double th = angle_canon(p, k) + kPi / kLavaStreams, at = (0.58 + 0.12 * double(hash(p.at.first, p.at.second, 75 + std::uint32_t(k)) % 100) / 100.0) * p.radius;
        if (std::hypot(x - (p.at.first + std::cos(th) * at), y - (p.at.second + std::sin(th) * at)) + (smooth_noise(x, y, 2, 76) - 0.5) < 1.7) {
            c.set_wall(Wall::Stone), c.set_walk(Walk::Blocked), c.set_elevation(2);
            c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full);
            return c;
        }
    }
    if (d > 0.82) {  // the edge: ash and charred stumps
        if (smooth_noise(x + 0.5, y + 0.5, 3, 77) > 0.5) c.set_surface(Surface::Dryland);
        if (hash(x, y, 78) % 100 < 6) c.set_tree(Tree::Burned);
    }
    return c;
}
}  // namespace

double place_depth(const MapPlace& p, int x, int y) { return p.mirror ? depth_at(p, M - x, M - y) : depth_at(p, x, y); }

double lava_stream_angle(const MapPlace& p, int k) { return angle_canon(p, k) + (p.mirror ? kPi : 0.0); }

void stamp_place(Grid& g, const MapPlace& p) {
    const int r = p.radius + 3;
    for (int y = p.at.second - r; y <= p.at.second + r; ++y)
        for (int x = p.at.first - r; x <= p.at.first + r; ++x) {
            const int gx = p.mirror ? M - x : x, gy = p.mirror ? M - y : y;
            if (gx < 3 || gy < 3 || gx >= kGridSize - 3 || gy >= kGridSize - 3) continue;  // (the map border stays)
            const double d = depth_at(p, x, y);
            if (d >= 1) continue;
            Cell& c = g.at(gx, gy);
            c = p.kind == PlaceKind::Swamp ? swamp_cell(c, p, x, y, d) : volcano_cell(c, p, x, y, d);
        }
}

}  // namespace em
