// [U-75][X-10] Ray-cast fog of war. See vision.hpp.
#include "game/mechanics/vision.hpp"

#include <algorithm>
#include <cstdlib>

namespace em {

void cloud_mask(std::span<const Cloud> clouds, std::vector<std::uint8_t>& out) {
    out.assign(std::size_t(kGridSize) * kGridSize, 0);
    for (const Cloud& c : clouds) {
        if (c.kind == CloudKind::Puddle || c.kind == CloudKind::IcePatch || c.kind == CloudKind::Arrival || c.kind == CloudKind::Mud || c.kind == CloudKind::Marked) continue;  // [U-292][U-293][U-603] on the ground: you see over it
        const int r = c.radius / kCellUnits, cx = c.x / kCellUnits, cy = c.y / kCellUnits;
        for (int y = cy - r; y <= cy + r; ++y)
            for (int x = cx - r; x <= cx + r; ++x)
                if (Grid::in_bounds(x, y) && (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) out[std::size_t(y) * kGridSize + std::size_t(x)] = 1;
    }
}

void VisionMap::compute(const Grid& g, std::span<const Viewer> viewers, const LightMap& light, int ambient_pct,
                        const std::vector<std::uint8_t>* clouds, std::span<VisionCache* const> cached, int rebuilds, std::uint64_t stamp) {
    std::ranges::fill(vis_, std::uint8_t{0});
    for (const Viewer& v : viewers) cast(g, v, light, ambient_pct, clouds);
    // [final-sim] a cloud in a base made every structure near it cast all its rays again at each vision step (5-6 ms steps in base
    // fights): only `rebuilds` of the stale ones now, the longest-stale first (one never built: always)
    std::vector<const VisionCache*> stale;
    if (rebuilds >= 0) {
        for (const VisionCache* c : cached)
            if (!c->valid && !c->cells.empty()) stale.push_back(c);
        std::ranges::stable_sort(stale, {}, &VisionCache::built);
        if (stale.size() > std::size_t(rebuilds)) stale.resize(std::size_t(rebuilds));
    }
    for (VisionCache* c : cached) {  // [U-592]
        if (!c->valid && (rebuilds < 0 || c->cells.empty() || std::ranges::find(stale, c) != stale.end())) {
            c->built = stamp;
            c->cells.clear();
            cast(g, c->v, light, ambient_pct, clouds, &c->cells);
            std::ranges::sort(c->cells);
            c->cells.erase(std::ranges::unique(c->cells).begin(), c->cells.end());
            c->valid = true;
        }
        // the same light test as a ray's (see cast); the viewer's own cell is always seen
        const Viewer& v = c->v;
        if (!Grid::in_bounds(v.x / kCellUnits, v.y / kCellUnits)) continue;
        vis_[std::size_t(v.y / kCellUnits) * kGridSize + std::size_t(v.x / kCellUnits)] = 1;
        const std::int64_t sight2 = std::int64_t(v.sight) * v.sight, near2 = std::int64_t(v.near) * v.near;
        for (const std::uint32_t i : c->cells) {
            const int x = int(i % kGridSize), y = int(i / kGridSize);
            const std::int64_t ddx = std::int64_t(x) * kCellUnits + kCellUnits / 2 - v.x;
            const std::int64_t ddy = std::int64_t(y) * kCellUnits + kCellUnits / 2 - v.y;
            const std::int64_t d2 = ddx * ddx + ddy * ddy;
            const std::int64_t pct = std::max(ambient_pct, light.at(x, y));
            if (d2 * 10'000 <= sight2 * pct * pct || d2 <= near2) vis_[i] = 1;
        }
    }
}

void VisionMap::cast(const Grid& g, const Viewer& v, const LightMap& light, int ambient_pct, const std::vector<std::uint8_t>* clouds,
                     std::vector<std::uint32_t>* record) {
    const int cx = v.x / kCellUnits, cy = v.y / kCellUnits;
    if (!Grid::in_bounds(cx, cy)) return;
    const int R = v.sight / kCellUnits + 1;
    const int my_elev = g.at(cx, cy).effective_elevation();
    const bool in_brush = g.at(cx, cy).vision_fog() == SenseBlock::Brush;
    if (record) record->push_back(std::uint32_t(cy) * kGridSize + std::uint32_t(cx));
    else vis_[std::size_t(cy) * kGridSize + std::size_t(cx)] = 1;
    const std::int64_t sight2 = std::int64_t(v.sight) * v.sight;

    auto ray = [&](int tx, int ty) {
        // [U-150] rays outside the eyes' cone only reach the body-sense radius
        std::int64_t ray2 = sight2;
        if (v.fov_cos > -16'384) {
            const std::int64_t dx = tx - cx, dy = ty - cy;
            const std::int64_t len = isqrt(dx * dx + dy * dy);
            if (len > 0 && (dx * v.fx + dy * v.fy) / len < v.fov_cos) ray2 = std::int64_t(v.near) * v.near;
        }
        // Bresenham from (cx,cy) to (tx,ty)
        int x = cx, y = cy;
        const int dx = std::abs(tx - cx), sx = cx < tx ? 1 : -1;
        const int dy = -std::abs(ty - cy), sy = cy < ty ? 1 : -1;
        int err = dx + dy;
        bool inside = in_brush || v.open;  // ([sec-vision] an open viewer sees into bushes)
        while (x != tx || y != ty) {
            const int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x += sx; }
            if (e2 <= dx) { err += dx; y += sy; }
            if (!Grid::in_bounds(x, y)) return;
            const std::int64_t ddx = std::int64_t(x) * kCellUnits + kCellUnits / 2 - v.x;
            const std::int64_t ddy = std::int64_t(y) * kCellUnits + kCellUnits / 2 - v.y;
            const std::int64_t d2 = ddx * ddx + ddy * ddy;
            if (d2 > ray2) return;
            const Cell c = g.at(x, y);
            // [U-117] dist ≤ sight × max(ambient, light) — squared to stay in integers
            const std::int64_t pct = std::max(ambient_pct, light.at(x, y));
            const bool lit = d2 * 10'000 <= sight2 * pct * pct || d2 <= std::int64_t(v.near) * v.near;
            const SenseBlock f = c.vision_fog();
            const bool brush = f == SenseBlock::Brush;
            if (!brush && !v.open) inside = false;
            if (record) {
                if (!brush || inside) record->push_back(std::uint32_t(y) * kGridSize + std::uint32_t(x));  // [U-592] (lit: when used)
            } else if (lit && (!brush || inside)) {
                vis_[std::size_t(y) * kGridSize + std::size_t(x)] = 1;
            }
            if (!v.open && (f == SenseBlock::Full || c.wall() == Wall::Stone || c.wall() == Wall::Metal || c.effective_elevation() > my_elev)) return;
            if (clouds && (*clouds)[std::size_t(y) * kGridSize + std::size_t(x)]) return;  // [U-241] clouds block like walls
        }
    };
    for (int i = -R; i <= R; ++i) {
        ray(cx + i, cy - R);
        ray(cx + i, cy + R);
        ray(cx - R, cy + i);
        ray(cx + R, cy + i);
    }
}

}  // namespace em
