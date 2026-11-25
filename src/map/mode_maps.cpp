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

// ---- [U-699] the Crescent Hollow (Claude idea, our own 3 v 3 map): a moonlit hollow among the ruins of an old air temple. Two lanes run
// along its rims (a stone road, three turrets and an inhibitor a lane, one turret at the Nation Shrine); rock ridges with four gaps a
// side part them from the jungle. In the jungle three camps a side, a Spirit Altar on each side of the middle, the Web Mother's pit in
// the centre (a ring of rock with four ways in), held between two crescent ponds (the hollow's name), and a Wisp Bloom
// above and below it. West Fire, east Earth (the point mirror); the Fire half is also mirrored top / bottom, so the lanes meet.
namespace {
struct Pt {
    double x, y;
};
constexpr Pt kHollowTop[] = {{74, 238}, {96, 196}, {130, 160}, {180, 138}, {262, 130}};  // the top lane, Fire half (the MapDef's waypoints)
constexpr double kHollowLane = 13, kHollowRoad = 3, kHollowRidge = 5;
double hollow_lane(double x, double y) {  // from the nearer lane (the bottom one = the top one mirrored in y)
    double d = 1e9;
    for (std::size_t i = 1; i < std::size(kHollowTop); ++i)
        for (const double yy : {y, 511 - y}) d = std::min(d, seg_dist(x, yy, kHollowTop[i - 1].x, kHollowTop[i - 1].y, kHollowTop[i].x, kHollowTop[i].y));
    return d;
}
double hollow_top_y(double x) {  // the top lane's middle line at x
    if (x <= kHollowTop[0].x) return kHollowTop[0].y;
    for (std::size_t i = 1; i < std::size(kHollowTop); ++i)
        if (x <= kHollowTop[i].x) {
            const Pt a = kHollowTop[i - 1], b = kHollowTop[i];
            return a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x);
        }
    return kHollowTop[std::size(kHollowTop) - 1].y;
}
// the jungle's paths (Fire half, top side; mirrored in y): base to the pit, camps, the altar, the wisp, the ridge gaps
constexpr Pt kHollowPaths[][2] = {{{80, 256}, {232, 256}}, {{136, 256}, {168, 210}}, {{168, 210}, {122, 168}}, {{168, 210}, {206, 256}},
                                  {{206, 256}, {242, 204}}, {{242, 204}, {226, 142}}, {{136, 256}, {104, 200}}};
constexpr double kHollowGaps[] = {104, 122, 176, 226};  // where the ridges open (x of the gap's middle)
}  // namespace

Grid make_crescent_hollow() {
    return mirrored(true, [](int cx, int cy) {
        const double x = cx + 0.5, y = cy + 0.5, ym = std::min(y, 511 - y);  // ym: the top side's mirror
        const double lane_d = hollow_lane(x, y), base_d = std::hypot(x - 50, y - 256), pit_d = std::hypot(x - 256, y - 256);
        const bool base = base_d <= 34;
        const bool lane = lane_d <= kHollowLane;
        const bool inside = x > 84 && ym > hollow_top_y(x) && lane_d > kHollowLane;  // between the two lanes
        if (!(base || lane || inside)) {  // the cliffs round the hollow
            Cell c = chasm();
            if (mapnoise::smooth_noise(x, ym, 22, 41) > 0.62) c.set_surface(Surface::Land);  // (grass on the ledges below)
            return c;
        }
        Cell c;
        c.set_surface(Surface::Land);
        if (lane) {
            c.set_surface(lane_d < kHollowRoad ? Surface::StoneRoad : lane_d < kHollowLane - 3 ? Surface::Dryland : Surface::Land);
            bool gap_near = false;
            for (const double g : kHollowGaps) gap_near |= std::abs(x - g) < 12;
            if (lane_d > kHollowLane - 2.5 && gap_near && hash(cx / 3, cy / 3, 43) % 100 < 45) bush(c);  // brush by the gaps
        }
        if (inside) {
            double path = 1e9;
            for (const auto& p : kHollowPaths) path = std::min(path, seg_dist(x, ym, p[0].x, p[0].y, p[1].x, p[1].y));
            bool gap = false;  // (a gap: only through the ridge)
            for (const double g : kHollowGaps) gap |= std::abs(x - g) < 6.5 && lane_d <= kHollowLane + kHollowRidge + 3;
            const double altar_d = std::hypot(x - 206, y - 256);
            const double camp_d = std::min({std::hypot(x - 136, y - 256), std::hypot(x - 168, ym - 210)});
            const double wisp_d = std::hypot(x - 242, ym - 204);
            if (lane_d <= kHollowLane + kHollowRidge && !gap) {  // the rock ridge along the lane
                c.set_surface(Surface::Stone), c.set_walk(Walk::Blocked), c.set_elevation(2);
                c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full);
                return c;
            }
            if (pit_d >= 20 && pit_d <= 26 && std::abs(x - 256) > 7 && std::abs(y - 256) > 7) {  // the pit's ring of rock (four ways in: from the
                                                                                                  // altars' paths and from north and south)
                c.set_surface(Surface::Stone), c.set_walk(Walk::Blocked), c.set_elevation(2);
                c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full);
                return c;
            }
            const double n = mapnoise::smooth_noise(x, ym, 13, 61);  // (the groves mirrored top / bottom too)
            if (pit_d < 20) {
                c.set_surface(pit_d < 9 || hash(cx / 2, cy / 2, 47) % 100 < 70 ? Surface::Stone : Surface::Mud);  // the Web Mother's floor
            } else if (altar_d < 9) {
                c.set_surface(altar_d < 5 ? Surface::Platinum : Surface::Stone);  // the altar's moonstone plaza
            } else if (pit_d >= 31 && pit_d <= 50 && std::abs(y - 256) < 42 && path > 4) {  // the crescent pond (fords on the paths)
                c.set_surface(pit_d > 48 || pit_d < 33 || std::abs(y - 256) > 39 ? Surface::Mud : Surface::Water);
            } else if (path <= 4 || camp_d < 10 || wisp_d < 8 || gap) {
                c.set_surface(camp_d < 6 || wisp_d < 4 ? Surface::Stone : Surface::ForestPath);
            } else if (hash(cx / 2, cy / 2, 53) % 1000 < 6 && path > 8) {  // a fallen column of the old temple
                c.set_surface(Surface::Stone), c.set_walk(Walk::Blocked), c.set_elevation(1);
                c.set_vision_fog(SenseBlock::Partial);
            } else if (n > 0.56) {
                tree(c);  // groves
            } else if (n > 0.49 && hash(cx / 2, cy / 2, 59) % 100 < 50) {
                bush(c);  // brush round them
            } else if (n < 0.22) {
                c.set_surface(Surface::Dryland);  // (old flagstones and dry grass in the clearings)
            }
        }
        if (base) {
            c = Cell{};
            c.set_surface(base_d < 20 ? Surface::Stone : base_d < 24 ? Surface::Wood : Surface::Dryland);  // a wooden deck round the shrine's stone
        }
        return c;
    });
}

}  // namespace em
