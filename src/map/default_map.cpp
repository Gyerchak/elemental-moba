// [U-83..U-89] Default map. Point-symmetric: (x, y) ↔ (511 - x, 511 - y).
// Every cell is computed from its CANONICAL coordinate (the Fire-side twin),
// so the two halves are always exactly identical [U-83].
#include "map/default_map.hpp"
#include "map/map_noise.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace em {
namespace {

constexpr int N = kGridSize;
constexpr int M = N - 1;  // 511

struct P {
    double x, y;
};

// --- layout constants (cells, Fire-side coordinates) ----------------------
constexpr double kSeaHalfWidth = 40;     // [U-85] sea band along x = y
constexpr double kBeach = 5;             // [X-42] sand beach around the sea
constexpr double kLaneHalfWidth = 13;    // [X-07] ([U-629] was 11: a ×3 champion beside a ×2 turret had no room)
constexpr double kLaneEdge = 28;         // top/bot lane distance from map edge
constexpr P kNorthPole{kLaneEdge, kLaneEdge};  // [U-84] top lane corner
constexpr double kPoleRadius = 66;
constexpr P kFireBase{40, M - 40};       // [U-06] Team A base
constexpr double kBaseStone = 38, kBaseDry = 66, kBaseSand = 92;  // [U-87]
constexpr P kPonds[] = {{100, 262}, {252, 420}, {165, 425}};      // [U-89] water sources
constexpr double kPondRadius = 8;
struct Seg {
    P a, b;
};
// [U-87][U-88] shallow rivers: jungle springs → base, jungle springs → sea [?-14]
constexpr Seg kRivers[] = {
    {{100, 262}, {62, 398}},    // top jungle → base
    {{100, 262}, {172, 192}},   // top jungle → sea
    {{252, 420}, {118, 452}},   // bot jungle → base
    {{252, 420}, {334, 346}},   // bot jungle → sea
};
constexpr double kRiverHalfWidth = 3.5;
// [U-544] the jungle as a plan: every camp stands in its own clearing with two ways out, paths join the camps to each other and to the lanes.
// Numbers of the camps: maps.cpp (camps, aggro_camps, buff_camps).
constexpr P kClearings[] = {{110, 300}, {150, 410}, {230, 430}, {80, 360}, {190, 360}, {130, 250}, {270, 400}, {60, 250}, {150, 300}, {174, 442}};
constexpr double kClearingRadius = 15;
constexpr Seg kForestPaths[] = {
    // top jungle
    {{28, 250}, {60, 250}},   {{60, 250}, {130, 250}},  {{130, 250}, {150, 300}}, {{150, 300}, {110, 300}}, {{110, 300}, {80, 360}},
    {{80, 360}, {28, 360}},   {{150, 300}, {205, 306}}, {{80, 360}, {115, 396}},  {{130, 250}, {100, 262}},
    // bottom jungle
    {{150, 483}, {174, 442}}, {{174, 442}, {150, 410}}, {{150, 410}, {115, 396}}, {{150, 410}, {190, 360}}, {{190, 360}, {205, 306}},
    {{190, 360}, {270, 400}}, {{270, 400}, {230, 430}}, {{230, 430}, {230, 483}}, {{270, 400}, {252, 420}}, {{174, 442}, {230, 430}},
};
constexpr P kTemple{215, 395};  // [U-350] (the Earth side has its mirror); the model: maps.cpp decor
// rock outcrops at the corners of the paths: places to hide behind, not a maze
struct Rock { P at; double core; };
constexpr Rock kRocks[] = {{{95, 225}, 3.0}, {{168, 262}, 2.4}, {{55, 310}, 2.6}, {{130, 345}, 3.2}, {{178, 322}, 2.0}, {{118, 430}, 2.6}, {{262, 450}, 2.4}, {{190, 462}, 2.2}, {{305, 430}, 2.8}};
// [U-611] long stone ridges (several rocks in a row, a wall to hide behind and to break through); never on a path or in a clearing
struct Ridge { Seg s; double half; };
constexpr Ridge kRidges[] = {
    {{{80, 280}, {96, 292}}, 1.7},   {{{58, 330}, {44, 345}}, 1.6},   {{{100, 335}, {118, 340}}, 1.7},  {{{140, 205}, {160, 215}}, 1.8},
    {{{185, 280}, {200, 270}}, 1.7}, {{{120, 380}, {136, 372}}, 1.6}, {{{168, 395}, {176, 410}}, 1.6},  {{{75, 420}, {92, 428}}, 1.7},
    {{{210, 340}, {226, 330}}, 1.7}, {{{250, 365}, {266, 372}}, 1.7}, {{{200, 460}, {214, 470}}, 1.6},  {{{290, 410}, {300, 395}}, 1.7},
    {{{105, 230}, {118, 222}}, 1.6}, {{{150, 340}, {160, 326}}, 1.6}, {{{230, 395}, {240, 405}}, 1.5},
};
// [U-611] iceberg walls in the sea ice around the pole (a natural wall of ice, like the rocks; it breaks and grows back)
struct Berg { P at; double core; };
constexpr Berg kBergs[] = {{{48, 60}, 3.2}, {{60, 74}, 2.8}, {{68, 76}, 2.2}, {{46, 80}, 2.4}, {{58, 62}, 2.2}};  // (the pole is the canonical half y >= x; the other pole is its point mirror)
constexpr double kPathHalfWidth = 5, kRoadHalfWidth = 3;  // [U-629] jungle paths were 2.6: ~7 cells open, narrower than a ×3 champion (7–10 cells)

double dist(P a, P b) { return std::hypot(a.x - b.x, a.y - b.y); }

double dist_to_segment(P p, Seg s) {
    const double dx = s.b.x - s.a.x, dy = s.b.y - s.a.y;
    const double t = std::clamp(((p.x - s.a.x) * dx + (p.y - s.a.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
    return dist(p, {s.a.x + t * dx, s.a.y + t * dy});
}

// Lanes on the Fire side of the canonical half [X-07].
double dist_to_lanes(P p) {
    const Seg top_v{{kLaneEdge, double(M) - 60}, {kLaneEdge, kLaneEdge}};  // up the left edge
    const Seg top_h{{kLaneEdge, kLaneEdge}, {double(M) - 60, kLaneEdge}};  // along the top edge
    const Seg bot_h{{60, double(M) - kLaneEdge}, {double(M) - kLaneEdge, double(M) - kLaneEdge}};
    const Seg bot_v{{double(M) - kLaneEdge, double(M) - kLaneEdge}, {double(M) - kLaneEdge, 60}};
    const Seg mid{{kFireBase.x, kFireBase.y}, {double(M) - kFireBase.x, double(M) - kFireBase.y}};
    return std::min({dist_to_segment(p, top_v), dist_to_segment(p, top_h), dist_to_segment(p, bot_h),
                     dist_to_segment(p, bot_v), dist_to_segment(p, mid)});
}

using mapnoise::hash;  // deterministic → the same map on every machine
using mapnoise::smooth_noise;
double forest_noise(P p) { return 0.6 * smooth_noise(p.x, p.y, 22, 21) + 0.28 * smooth_noise(p.x, p.y, 10, 22) + 0.12 * smooth_noise(p.x, p.y, 5, 23); }
P wobbled(P p, double amount) {  // a point pushed aside a little: straight lines drawn with it curve
    return {p.x + (smooth_noise(p.x, p.y, 30, 31) - 0.5) * amount, p.y + (smooth_noise(p.x, p.y, 30, 32) - 0.5) * amount};
}

// [U-778] Use the same exact distance for cells near a feature. Outside
// its padded bounds even the nearest point cannot affect this cell.
bool near_segment(P p, Seg s, double radius) {
    return p.x >= std::min(s.a.x,s.b.x)-radius && p.x <= std::max(s.a.x,s.b.x)+radius &&
           p.y >= std::min(s.a.y,s.b.y)-radius && p.y <= std::max(s.a.y,s.b.y)+radius;
}

Cell make_cell(int cx, int cy) {
    const P p{cx + 0.5, cy + 0.5};
    Cell c;  // land, elevation 0, walkable [U-83: no elevation anywhere]
    c.set_surface(Surface::Land);

    const double sea_d = std::abs(p.x - p.y) / std::sqrt(2.0) + (smooth_noise(p.x, p.y, 14, 34) - 0.5) * 7;  // [U-544] a coast, not a ruler
    const double lane_d = dist_to_lanes(p);
    const double base_d = dist(p, kFireBase) + (dist(p, kFireBase) > kBaseStone + 4 ? (smooth_noise(p.x, p.y, 12, 35) - 0.5) * 12 : 0);  // [U-544] the core stays round
    const double pole_d = dist(p, kNorthPole) + (smooth_noise(p.x, p.y, 12, 36) - 0.5) * 8;
    const double mid_d = std::abs(p.x + p.y - M) / std::sqrt(2.0);

    // 1. Jungle [U-544]: forests with natural edges, thick along the lanes, a clearing around every camp, paths with bushes beside them, rocks at the corners.
    const P curved = wobbled(p, 9);
    double path_d = 1e9;
    for (Seg sg : kForestPaths)
        if (near_segment(curved,sg,kPathHalfWidth+3.5)) path_d = std::min(path_d, dist_to_segment(curved,sg));
    if (lane_d > kLaneHalfWidth + 3 && base_d > kBaseSand + 4 && pole_d > kPoleRadius + 4) {
        const double f = forest_noise(p), edge = lane_d - kLaneHalfWidth;
        double clear_d = 1e9;
        for (P camp : kClearings)
            if (std::abs(p.x-camp.x) <= kClearingRadius+1.5 && std::abs(p.y-camp.y) <= kClearingRadius+1.5)
                clear_d = std::min(clear_d, dist(p, camp) - kClearingRadius);
        const double want = edge < 9 ? 0.46 : 0.54;  // (the forest closes in along the lanes) [U-611] fewer trees
        const bool open = clear_d <= 0 || path_d <= kPathHalfWidth + 1;
        if (!open && f > want && hash(cx, cy, 2) % 100 < 80) c.set_tree(Tree::Alive);
        else if (!open && f > want - 0.05 && hash(cx / 3, cy / 3, 3) % 100 < 45) c.set_bush(Bush::Alive);
        else if (path_d > kPathHalfWidth + 1 && path_d < kPathHalfWidth + 3.5 && hash(cx / 4, cy / 4, 4) % 100 < 28) c.set_bush(Bush::Alive);
        const auto make_rock = [&] {  // [U-362] a real rock: skills hit it (and can break it [U-360])
            c.set_surface(Surface::Stone), c.set_tree(Tree::None), c.set_bush(Bush::None);
            c.set_walk(Walk::Blocked);
            c.set_wall(Wall::Stone);
            c.set_elevation(2);
            c.set_vision_fog(SenseBlock::Full);
            c.set_skill_fog(SenseBlock::Full);
        };
        if (path_d > kPathHalfWidth + 2 && clear_d > 1.5) {
            const P ridge = wobbled(p,3);
            for (const Ridge& rg : kRidges) {
                if (!near_segment(ridge,rg.s,rg.half+.61)) continue;
                if (dist_to_segment(ridge,rg.s) + (smooth_noise(p.x,p.y,3,39)-.5)*1.2 < rg.half) {
                    make_rock();
                    break;
                }
            }
        }
        for (const Rock& rk : kRocks) {
            if (std::abs(p.x-rk.at.x) > rk.core+3.01 || std::abs(p.y-rk.at.y) > rk.core+3.01) continue;
            const double d = dist(p, rk.at) + (smooth_noise(p.x, p.y, 3, 33) - 0.5) * 1.6;
            if (d < rk.core) {
                make_rock();
            } else if (d < rk.core + 2.2) {
                c.set_surface(Surface::Stone), c.set_tree(Tree::None), c.set_bush(Bush::None);
                c.set_elevation(1);
            }
        }
    }
    // 2. Sea [U-85] deep water [?-08] with beaches [X-42].
    if (sea_d < kSeaHalfWidth + kBeach) {
        c.set_tree(Tree::None);
        c.set_bush(Bush::None);
        c.set_surface(sea_d < kSeaHalfWidth ? Surface::DeepWater : Surface::Sand);
    }
    // 3. Mid land bridge [U-86] (tropical land, a bit wider than the lane).
    if (mid_d < kLaneHalfWidth + 6 && sea_d < kSeaHalfWidth + kBeach) c.set_surface(Surface::Land);
    // 4. Ponds and shallow rivers [U-88][U-89].
    bool river = false, bank = false;
    for (P pond : kPonds) {
        if (std::abs(p.x-pond.x)>kPondRadius+4.5 || std::abs(p.y-pond.y)>kPondRadius+4.5) continue;
        const double d = dist(p,pond);
        river |= d + (smooth_noise(p.x,p.y,5,37)-.5)*4 < kPondRadius;
        bank |= d < kPondRadius+4.5 && smooth_noise(p.x,p.y,4,38)>.42;
    }
    const P bent = wobbled(p,11);
    for (Seg s : kRivers)
        if (near_segment(bent,s,kRiverHalfWidth) && dist_to_segment(bent,s) < kRiverHalfWidth) river = true;
    // [U-527][U-544] mud on the banks of the ponds
    if (bank && !river && c.wall() == Wall::None && c.surface() == Surface::Land) {
        c.set_surface(Surface::Mud);
        c.set_tree(Tree::None);
        c.set_bush(Bush::None);
    }
    if (river && c.surface() != Surface::DeepWater) {
        if (c.wall() == Wall::Stone) c.set_wall(Wall::None), c.set_walk(Walk::Walk), c.set_elevation(0), c.set_vision_fog(SenseBlock::None), c.set_skill_fog(SenseBlock::None);  // [U-611] a ridge never dams a river
        c.set_surface(Surface::Water);
        c.set_tree(Tree::None);
        c.set_bush(Bush::None);
    }
    // 4b. Forest paths through the jungle [U-269] (not over water)
    const bool on_path = path_d < kPathHalfWidth;
    if (on_path && c.wall() == Wall::None && c.surface() != Surface::Water && c.surface() != Surface::DeepWater && sea_d >= kSeaHalfWidth + kBeach) {
        c.set_surface(Surface::ForestPath);
        c.set_tree(Tree::None);
        c.set_bush(Bush::None);
    }
    // 5. Lanes: clear land [X-07]; a stone road in the middle [U-269]; wooden bridges over rivers [?-12]
    if (lane_d < kLaneHalfWidth) {
        c.set_tree(Tree::None);
        c.set_bush(Bush::None);
        if (c.surface() == Surface::DeepWater || c.surface() == Surface::Sand || c.surface() == Surface::ForestPath) c.set_surface(Surface::Land);
        if (c.surface() == Surface::Water) c.set_surface(Surface::Wood);
        else if (lane_d < kRoadHalfWidth && c.surface() == Surface::Land) c.set_surface(Surface::StoneRoad);
    }
    // 6. Base: stone core, dryland ring, desert edge [U-87].
    if (base_d < kBaseSand) {
        c.set_tree(Tree::None);
        c.set_bush(Bush::None);
        if (c.surface() != Surface::Water || base_d < kBaseStone)
            c.set_surface(base_d < kBaseStone ? Surface::Stone
                          : base_d < kBaseDry ? Surface::Dryland
                                              : Surface::Sand);
    }
    // 7. Pole: glacier over sea, lane and jungle [U-84][?-07].
    if (pole_d < kPoleRadius) {
        c.set_tree(Tree::None);
        c.set_bush(Bush::None);
        c.set_surface(Surface::Glacier);
        for (const Berg& b : kBergs)  // [U-611] icebergs
            if (dist(p, b.at) + (smooth_noise(p.x, p.y, 3, 40) - 0.5) * 1.6 < b.core && lane_d > kLaneHalfWidth + 3) {
                c.set_walk(Walk::Blocked), c.set_wall(Wall::Ice), c.set_elevation(2);
                c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full);
            }
    }

    // 8. [U-350] an Air Nomad temple on its plaza: a place in the jungle; it stops walkers and sight, skills fly over it
    if (const double temple_d = dist(p, kTemple); temple_d < 13) {
        c.set_surface(Surface::Stone);
        c.set_tree(Tree::None), c.set_bush(Bush::None), c.set_wall(Wall::None);
        c.set_elevation(0);
    }
    if (dist(p, kTemple) < 5.5) {
        c.set_walk(Walk::Blocked);
        c.set_vision_fog(SenseBlock::Full);
    }
    // Derived fields.
    if (c.surface() == Surface::DeepWater) c.set_walk(Walk::Blocked);  // [?-08]
    if (c.tree() == Tree::Alive) {
        c.set_vision_fog(SenseBlock::Full);   // [X-10]
        c.set_skill_fog(SenseBlock::Full);
    }
    if (c.bush() == Bush::Alive) c.set_vision_fog(SenseBlock::Brush);
    return c;
}

}  // namespace

Grid make_default_map() {
    Grid g;
    // One point-symmetric pair per evaluation. The diagonal is split
    // at its midpoint, just as in the original canonical-coordinate rule.
    for (int y = 0; y < N; ++y) {
        const int stop = y + int(y <= M-y);
        for (int x = 0; x < stop; ++x) {
            const Cell cell = make_cell(x,y);
            g.at(x,y) = g.at(M-x,M-y) = cell;
        }
    }
    return g;
}

}  // namespace em
