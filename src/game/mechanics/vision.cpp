// [U-75][X-10] Ray-cast fog of war. See vision.hpp.
#include "game/mechanics/vision.hpp"

#include <algorithm>
#include <cstdlib>
#include <type_traits>

#include "game/mobs/rules.hpp"

namespace em {

void cloud_mask(std::span<const Cloud> clouds, std::vector<std::uint8_t>& out) {
    out.assign(std::size_t(kGridSize) * kGridSize, 0);
    for (const Cloud& c : clouds) {
        if (c.kind == CloudKind::Puddle || c.kind == CloudKind::IcePatch || c.kind == CloudKind::Arrival || c.kind == CloudKind::Mud || c.kind == CloudKind::Marked ||
            c.kind == CloudKind::Embers)
            continue;  // [U-292][U-293][U-603] on the ground: you see over it ([U-741] embers: only a look)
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
        // [U-744] A freshly valid cache already excludes cells outside sight.
        // A stale viewer might have lost range since the previous rebuild.
        if (ambient_pct >= 100 && c->valid) {
            for (const std::uint32_t i : c->cells) vis_[i] = 1;
            continue;
        }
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
    switch (elev_) {
        case ElevSystem::League: return cast_as<ElevSystem::League>(g, v, light, ambient_pct, clouds, record);
        case ElevSystem::Dota: return cast_as<ElevSystem::Dota>(g, v, light, ambient_pct, clouds, record);
        case ElevSystem::Smite: return cast_as<ElevSystem::Smite>(g, v, light, ambient_pct, clouds, record);
        default: return cast_as<ElevSystem::Elemental>(g, v, light, ambient_pct, clouds, record);
    }
}

namespace {
// [U-778] A square of a given radius always has the same rays from its centre.
// Cache the integer offsets, never a result that depends on the viewer or the map.
template <class Emit> void perimeter(int r, Emit emit) {
    for (int i = -r; i <= r; ++i) {
        emit(i, -r);
        emit(i, r);
        if (i != -r && i != r) {
            emit(-r, i);
            emit(r, i);
        }
    }
}

template <class Visit> void bresenham(int tx, int ty, Visit visit) {
    const int dx = std::abs(tx), sx = tx > 0 ? 1 : -1;
    const int dy = -std::abs(ty), sy = ty > 0 ? 1 : -1;
    int x = 0, y = 0, err = dx + dy;
    while (x != tx || y != ty) {
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x += sx; }
        if (e2 <= dx) { err += dx; y += sy; }
        if (!visit(x, y)) break;
    }
}

struct Rays {
    struct Offset { std::int8_t x, y; };
    struct End { int x, y, len; };
    std::vector<Offset> cells;
    std::vector<End> ends;
    explicit Rays(int r) {
        cells.reserve(8 * r * r);
        ends.reserve(8 * r);
        perimeter(r, [&](int x, int y) {
            ends.push_back({x, y, int(isqrt(x * x + y * y))});
            bresenham(x, y, [&](int dx, int dy) {
                cells.push_back({std::int8_t(dx), std::int8_t(dy)});
                return true;
            });
        });
    }
};

const Rays* rays_for(int radius) {
    constexpr int minion = rules::kSightMinion / kCellUnits + 1, champ = rules::kSightChampion / kCellUnits + 1;
    static_assert(minion <= 127 && champ <= 127);
    if (radius == minion) {
        static const Rays rays(minion);
        return &rays;
    }
    if (radius == champ) {
        static const Rays rays(champ);
        return &rays;
    }
    return nullptr;
}
}  // namespace

template <ElevSystem E>
void VisionMap::cast_as(const Grid& g, const Viewer& v, const LightMap& light, int ambient_pct, const std::vector<std::uint8_t>* clouds,
                        std::vector<std::uint32_t>* record) {
    const int cx = v.x / kCellUnits, cy = v.y / kCellUnits;
    if (!Grid::in_bounds(cx, cy)) return;
    const int R = v.sight / kCellUnits + 1;
    const int my_elev = g.at(cx, cy).effective_elevation();
    const bool in_brush = g.at(cx, cy).vision_fog() == SenseBlock::Brush;
    if (record) record->push_back(std::uint32_t(cy) * kGridSize + std::uint32_t(cx));
    else vis_[std::size_t(cy) * kGridSize + std::size_t(cx)] = 1;
    const std::int64_t sight2 = std::int64_t(v.sight) * v.sight;
    // [U-696] what the heights do: the map's elevation system (core/elevation_rules.hpp). Dota-like ground vision: higher cells are
    // not seen; Smite-like: line of sight over the heights from the eyes (the steepest ground so far hides what is under it)
    const bool dota_ground = E == ElevSystem::Dota && !v.open && !v.flying;
    const bool smite = E == ElevSystem::Smite && !v.open;
    const std::int64_t eye = std::int64_t(my_elev) * kLevelHeight + kEyeHeight + (v.flying ? kFlyingHeight : 0);

    const std::int64_t near2 = std::int64_t(v.near) * v.near;
    // [U-150] Outside the field of view only the body-sense radius applies.
    const auto range2 = [&](int x, int y, std::int64_t len) {
        if (v.fov_cos <= -16'384 || len == 0) return sight2;
        const auto dot = std::int64_t(x) * v.fx + std::int64_t(y) * v.fy;
        // The old dot / len truncates towards zero. For non-positive thresholds the lower bound is exclusive.
        const std::int64_t threshold = v.fov_cos > 0 ? v.fov_cos * len : (v.fov_cos - 1) * len + 1;
        return dot < threshold ? near2 : sight2;
    };
    // The viewer's cell and each visited cell are in bounds, so both squares and their sum fit in int.
    // Positions in (-kCellUnits, 0) also round into cell zero.
    static_assert(2LL * (kMapUnits + kCellUnits) * (kMapUnits + kCellUnits) <= INT32_MAX);
    // [U-778] Ordinary viewers starting outside brush cannot see into it.
    // The general case also handles leaving brush, open viewers and structure records.
    enum class Cast { General, Clear, Dim };
    const auto ray = [&](std::int64_t ray2, auto walk, auto mode) {
        bool inside = in_brush || v.open;  // ([sec-vision] an open viewer sees into bushes)
        std::int64_t k = 0, top_h = 0, top_k = 1;  // [U-696] steepest ground so far (height / step)
        walk([&](int dx, int dy) {
            const int x = cx + dx, y = cy + dy;
            if (!Grid::in_bounds(x, y)) return false;
            const int ddx = x * kCellUnits + kCellUnits / 2 - v.x;
            const int ddy = y * kCellUnits + kCellUnits / 2 - v.y;
            const std::int64_t d2 = ddx * ddx + ddy * ddy;
            if (d2 > ray2) return false;
            const Cell c = g.at(x, y);
            const int ce = c.effective_elevation();
            if constexpr (E == ElevSystem::Dota)
                if (dota_ground && ce > my_elev) return false;  // [U-696] ground vision never sees higher ground (not even its edge)
            bool hidden = false;
            if constexpr (E == ElevSystem::Smite)
                if (smite) {  // [U-696] (the steps along one ray stand for the distance: its scale cancels out)
                    const std::int64_t h = std::int64_t(ce) * kLevelHeight - eye;
                    hidden = ++k > 1 && (h + kSeenHeight) * top_k < top_h * k;
                    if (k == 1 || h * top_k > top_h * k) top_h = h, top_k = k;
                }
            const SenseBlock f = c.vision_fog();
            const bool brush = f == SenseBlock::Brush;
            const auto idx = std::size_t(y) * kGridSize + std::size_t(x);
            const auto lit = [&] {
                const std::int64_t pct = std::max(ambient_pct, light.at(x, y));
                return d2 * 10'000 <= sight2 * pct * pct;
            };
            if constexpr (mode == Cast::General) {
                if (!brush && !v.open) inside = false;
                if ((!brush || inside) && !hidden) {
                    if (record) record->push_back(std::uint32_t(idx));  // [U-592] lit when used
                    else if (ambient_pct >= 100 || d2 <= near2 || (!vis_[idx] && lit())) vis_[idx] = 1;
                }
            } else if (!brush && !hidden) {
                if constexpr (mode == Cast::Clear) vis_[idx] = 1;
                else if (!vis_[idx] && (d2 <= near2 || lit())) vis_[idx] = 1;
            }
            bool blocks = f == SenseBlock::Full || c.wall() == Wall::Stone || c.wall() == Wall::Metal;
            if constexpr (E == ElevSystem::Elemental) blocks = blocks || ce > my_elev;  // higher ground: seen, and it stops the ray
            // [U-696] Dota-like: flying vision passes trees and painted vision blockers; a tree 2+ levels below does not block
            if constexpr (E == ElevSystem::Dota)
                if (blocks && c.wall() == Wall::None && (v.flying || (c.tree() != Tree::None && my_elev - ce >= 2))) blocks = false;
            if ((mode != Cast::General || !v.open) && blocks) return false;
            if (clouds && (*clouds)[idx]) return false;  // [U-241] clouds block like walls
            return true;
        });
    };
    if (const auto* paths = rays_for(R)) {
        const auto cast_cached = [&](auto mode) {
            const auto* cells = paths->cells.data();
            for (const auto& end : paths->ends) {
                ray(range2(end.x, end.y, end.len), [&](auto visit) {
                    for (int i = 0; i < R; ++i)
                        if (!visit(cells[i].x, cells[i].y)) break;
                }, mode);
                cells += R;  // Bresenham advances along the major axis at every step
            }
        };
        if (!record && !v.open && !in_brush) {
            if (ambient_pct >= 100) return cast_cached(std::integral_constant<Cast, Cast::Clear>{});
            return cast_cached(std::integral_constant<Cast, Cast::Dim>{});
        }
        cast_cached(std::integral_constant<Cast, Cast::General>{});
    } else {
        perimeter(R, [&](int x, int y) {
            const auto len = v.fov_cos <= -16'384 ? 0 : isqrt(std::int64_t(x) * x + std::int64_t(y) * y);
            ray(range2(x, y, len), [&](auto visit) { bresenham(x, y, visit); }, std::integral_constant<Cast, Cast::General>{});
        });
    }
}

}  // namespace em
