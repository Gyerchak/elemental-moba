#pragma once
// [U-790] Exact client-side structure vision. Keep only the geometry. The
// shared solver reapplies current lights and ambient at every fog update.
#include "game/mechanics/vision.hpp"
#include <algorithm>
#include <array>
#include <span>
#include <vector>

namespace em {

class FogVision {
    VisionMap map_;
    std::vector<VisionCache> structures_;
    std::vector<std::uint8_t> last_clouds_;
    ElevSystem elevation_ = ElevSystem::Elemental;

  public:
    const std::vector<std::uint8_t>& compute(const Grid& grid, std::span<const Viewer> viewers, const LightMap& light,
                                             int ambient, const std::vector<std::uint8_t>& clouds, ElevSystem elevation,
                                             bool terrain_changed) {
        // Bound memory even on custom maps. All other viewers take the normal ray path.
        std::array<VisionCache*, 32> cached{};
        std::size_t count = 0;
        std::vector<Viewer> moving;
        structures_.reserve(cached.size());  // pointers below must survive insertion
        map_.set_elevation(elevation);
        const bool reset = terrain_changed || elevation != elevation_ || last_clouds_.size() != clouds.size();
        const bool cloud_change = !reset && clouds != last_clouds_;
        for (const Viewer& v : viewers) {
            const int cx = Grid::to_cell(v.x), cy = Grid::to_cell(v.y);
            if (v.near != 0 || v.open || v.flying || v.fov_cos != -16'384 || v.sight > 2048 ||
                !Grid::in_bounds(cx, cy) || count == cached.size()) {
                moving.push_back(v);
                continue;
            }

            // Only omnidirectional viewers without special senses reach this point.
            // Their orientation and unit ID have no effect on a ray.
            if (count == structures_.size()) structures_.emplace_back();
            VisionCache& entry = structures_[count];
            cached[count++] = &entry;
            const int r = v.sight / kCellUnits + 1;
            const int x0 = std::max(0, cx - r), x1 = std::min(kGridSize - 1, cx + r);
            const int y0 = std::max(0, cy - r), y1 = std::min(kGridSize - 1, cy + r);
            bool recast = reset || !entry.valid || entry.v.x != v.x || entry.v.y != v.y || entry.v.sight != v.sight;
            if (cloud_change && !recast) {
                for (int y = y0; y <= y1 && !recast; ++y) {
                    const auto i = std::size_t(y * kGridSize + x0);
                    recast = !std::equal(clouds.data() + i, clouds.data() + i + (x1 - x0 + 1), last_clouds_.data() + i);
                }
            }
            if (!recast) continue;

            // At full daylight the mask is exactly the union of reachable cells.
            // Collect once in grid order instead of sorting duplicate ray visits.
            map_.compute(grid, std::span(&v, 1), light, 100, &clouds);
            entry.v = v;
            entry.cells.clear();
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const auto i = std::uint32_t(y * kGridSize + x);
                    if (map_.raw()[i]) entry.cells.push_back(i);
                }
            entry.valid = true;
        }
        structures_.resize(count);
        if (reset || cloud_change) last_clouds_ = clouds;
        elevation_ = elevation;
        map_.compute(grid, moving, light, ambient, &clouds, std::span(cached).first(count));
        return map_.raw();
    }
};

} // namespace em
