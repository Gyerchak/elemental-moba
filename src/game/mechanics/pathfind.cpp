// [X-09] A* on the 512 × 512 grid.
#include "game/mechanics/pathfind.hpp"

#include <algorithm>
#include <cstdlib>
#include <functional>

namespace em {
namespace {

constexpr int N = kGridSize;
constexpr int kStraight = 10, kDiag = 14;
constexpr int kSwimCostPct = 250;  // [U-298] a deep-water cell costs 2.5 × (swimming is half speed + prefer land)
constexpr int kMudCostPct = 125, kLavaCostPct = 800;  // [U-638] mud slows (a little longer way is fine), lava burns (go round it)

// [U-298] like Grid::can_step, but deep water counts as passable (swimming); returns the cost % of that step
int step_cost_pct(const Grid& g, int x0, int y0, int x1, int y1) {
    if (g.can_step(x0, y0, x1, y1)) {
        const Surface s = g.at(x1, y1).surface();
        return s == Surface::DeepWater ? kSwimCostPct : s == Surface::Magma ? kLavaCostPct : s == Surface::Mud ? kMudCostPct : 100;
    }
    if (!Grid::in_bounds(x1, y1)) return 0;
    const Cell to = g.at(x1, y1);
    if (to.surface() == Surface::DeepWater && to.wall() == Wall::None && !to.tree_stands() &&
        std::abs(to.effective_elevation() - g.at(x0, y0).effective_elevation()) <= 1)
        return kSwimCostPct;
    return 0;  // blocked
}

using Node = std::pair<std::int32_t, std::int32_t>;  // f, index
struct Scratch {
    std::vector<Node> heap;
    std::vector<std::int32_t> g;
    std::vector<std::int32_t> parent;
    std::vector<std::uint32_t> stamp;
    std::vector<std::uint32_t> fit_stamp;  // [U-592] body_fits_near of a cell, once per search (2 × cur = no, 2 × cur + 1 = yes)
    std::uint32_t cur = 0;
    Scratch() : g(std::size_t(N) * N), parent(std::size_t(N) * N), stamp(std::size_t(N) * N, 0), fit_stamp(std::size_t(N) * N, 0) {}
};

int octile(int x0, int y0, int x1, int y1) {
    const int dx = std::abs(x1 - x0), dy = std::abs(y1 - y0);
    return kStraight * std::max(dx, dy) + (kDiag - kStraight) * std::min(dx, dy);
}

// [U-394] does a circle of radius r (units) centred at px / py touch any blocked cell (clearance 0)?
bool circle_clear(const std::uint8_t* clr, int px, int py, int r) {
    if (px - r < 0 || py - r < 0) return false;  // [U-383] off the map edge
    for (int y = (py - r) / kCellUnits; y <= (py + r) / kCellUnits; ++y)
        for (int x = (px - r) / kCellUnits; x <= (px + r) / kCellUnits; ++x) {
            if (!Grid::in_bounds(x, y)) return false;
            if (clr[std::size_t(y) * N + std::size_t(x)] != 0) continue;
            const int qx = std::clamp(px, x * kCellUnits, x * kCellUnits + kCellUnits - 1);
            const int qy = std::clamp(py, y * kCellUnits, y * kCellUnits + kCellUnits - 1);
            if ((qx - px) * (qx - px) + (qy - py) * (qy - py) < r * r) return false;
        }
    return true;
}
bool body_fits_near(const std::uint8_t* clr, int cx, int cy, int r) {
    const int mx = cx * kCellUnits + kCellUnits / 2, my = cy * kCellUnits + kCellUnits / 2, h = kCellUnits / 2;
    for (const auto [ox, oy] : {std::pair{0, 0}, {h, 0}, {-h, 0}, {0, h}, {0, -h}})
        if (circle_clear(clr, mx + ox, my + oy, r)) return true;
    return false;
}

}  // namespace

bool line_walkable(const Grid& g, int x0, int y0, int x1, int y1, const std::uint8_t* clr, int k, bool dry) {
    auto fits = [&](int x, int y) { return !clr || clr[std::size_t(y) * N + std::size_t(x)] > k; };
    const bool on_lava = g.at(x0, y0).surface() == Surface::Magma;  // [U-638] no straight line over lava (A* goes round it), only out of it
    int x = x0, y = y0;
    const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (x != x1 || y != y1) {
        const int e2 = 2 * err;
        int nx = x, ny = y;
        if (e2 >= dy) { err += dy; nx += sx; }
        if (e2 <= dx) { err += dx; ny += sy; }
        if (nx != x && ny != y)  // diagonal step: both corners must be open
            if (!g.can_step(x, y, nx, y) || !g.can_step(x, y, x, ny)) return false;
        if (!g.can_step(x, y, nx, ny) || !fits(nx, ny)) return false;
        if (!on_lava && g.at(nx, ny).surface() == Surface::Magma && (nx != x1 || ny != y1)) return false;
        if (dry && is_water(g.at(nx, ny).surface()) && !is_water(g.at(x, y).surface())) return false;  // [U-651]
        x = nx;
        y = ny;
    }
    return true;
}

bool find_path(const Grid& grid, int sx, int sy, int tx, int ty, PathCells& out, int max_nodes, const std::uint8_t* clr,
               int k, int* expanded_out, int body_r, bool dry, bool retry) {
    thread_local Scratch s;
    out.clear();
    if (!Grid::in_bounds(sx, sy) || !Grid::in_bounds(tx, ty)) return false;
    if (++s.cur == 0 || s.cur >= 0x7fff'ffffu) {
        std::ranges::fill(s.stamp, 0u);
        std::ranges::fill(s.fit_stamp, 0u);
        s.cur = 1;
    }
    auto idx = [](int x, int y) { return std::size_t(y) * N + std::size_t(x); };
    // [U-592] the exact circle test of a thin pass is the costly part of a search with the big bodies: each cell is asked
    // from up to 8 neighbours, so its answer is kept for this search
    auto fits_near = [&](int x, int y) {
        std::uint32_t& f = s.fit_stamp[idx(x, y)];
        if (f >> 1 != s.cur) f = s.cur << 1 | std::uint32_t(body_fits_near(clr, x, y, body_r));
        return (f & 1) != 0;
    };
    // [U-592] the open list keeps its memory between searches (a heap in the scratch: no allocation per search)
    std::vector<Node>& heap = s.heap;
    heap.clear();
    struct Open {
        std::vector<Node>& h;
        void push(Node n) { h.push_back(n), std::push_heap(h.begin(), h.end(), std::greater<>{}); }
        void pop() { std::pop_heap(h.begin(), h.end(), std::greater<>{}), h.pop_back(); }
        [[nodiscard]] const Node& top() const { return h.front(); }
        [[nodiscard]] bool empty() const { return h.empty(); }
    } open{heap};
    const std::size_t start = idx(sx, sy);
    s.stamp[start] = s.cur;
    s.g[start] = 0;
    s.parent[start] = -1;
    open.push({octile(sx, sy, tx, ty), std::int32_t(start)});
    std::size_t best = start;
    int best_h = octile(sx, sy, tx, ty);
    int expanded = 0;
    bool found = false;
    static constexpr int kDx[] = {1, -1, 0, 0, 1, 1, -1, -1};
    static constexpr int kDy[] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (!open.empty() && expanded < max_nodes) {
        const auto [f, ci] = open.top();
        open.pop();
        const int cx = ci % N, cy = ci / N;
        if (f - octile(cx, cy, tx, ty) > s.g[std::size_t(ci)]) continue;  // stale
        ++expanded;
        const int h = octile(cx, cy, tx, ty);
        if (h < best_h) {
            best_h = h;
            best = std::size_t(ci);
        }
        if (cx == tx && cy == ty) {
            found = true;
            best = std::size_t(ci);
            break;
        }
        // (the direction index is `d`, NOT `k`: `k` is the body size — a shadowed `k` here once made every
        //  path ignore the body edges [U-252])
        // [U-592] the 4 straight steps once: a diagonal step's corners are two of them (was: asked again, 16 cell tests per cell)
        const bool from_dry = dry && !is_water(grid.at(cx, cy).surface());
        int straight[4];
        for (int d = 0; d < 4; ++d) straight[d] = step_cost_pct(grid, cx, cy, cx + kDx[d], cy + kDy[d]);
        for (int d = 0; d < 8; ++d) {
            const int nx = cx + kDx[d], ny = cy + kDy[d];
            const int cost_pct = d < 4 ? straight[d] : step_cost_pct(grid, cx, cy, nx, ny);
            if (cost_pct == 0) continue;
            if (dry && from_dry && is_water(grid.at(nx, ny).surface())) continue;  // [U-651]
            // body does not fit [X-94] — except the goal and the first 3 cells around the start (way out of a tight spot)
            int narrow_pct = 100;
            if (clr && clr[idx(nx, ny)] <= k && !(nx == tx && ny == ty)) {
                const int room = clr[idx(nx, ny)];
                if (room && std::max(std::abs(nx - sx), std::abs(ny - sy)) <= 3) {
                    // The tight-start exception can keep sending a blocked body along the same wall.
                    // On retry make a detour around these three cells cheaper than another such step.
                    if (retry && room <= clr[std::size_t(ci)]) narrow_pct = 800;
                } else if (body_r > 0 && room == k && fits_near(nx, ny)) narrow_pct = 150;  // [U-394] exact circle test
                else continue;
            }
            if (d >= 4 && (!straight[kDx[d] > 0 ? 0 : 1] || !straight[kDy[d] > 0 ? 2 : 3])) continue;
            const std::size_t ni = idx(nx, ny);
            const std::int32_t ng = s.g[std::size_t(ci)] + (d >= 4 ? kDiag : kStraight) * cost_pct / 100 * narrow_pct / 100;
            if (s.stamp[ni] == s.cur && s.g[ni] <= ng) continue;
            s.stamp[ni] = s.cur;
            s.g[ni] = ng;
            s.parent[ni] = ci;
            open.push({ng + octile(nx, ny, tx, ty), std::int32_t(ni)});
        }
    }
    if (expanded_out) *expanded_out = expanded;
    // walk back
    PathCells rev;
    for (std::int32_t i = std::int32_t(best); i != -1; i = s.parent[std::size_t(i)])
        rev.push_back({std::int16_t(i % N), std::int16_t(i / N)});
    std::ranges::reverse(rev);
    // string pulling: keep only corners
    if (!rev.empty()) {
        std::size_t a = 0;
        out.push_back(rev[0]);
        while (a + 1 < rev.size()) {
            std::size_t b = a + 1;
            while (b + 1 < rev.size() && line_walkable(grid, rev[a].first, rev[a].second, rev[b + 1].first, rev[b + 1].second, clr, k, dry))
                ++b;
            out.push_back(rev[b]);
            a = b;
        }
    }
    return found;
}

}  // namespace em
