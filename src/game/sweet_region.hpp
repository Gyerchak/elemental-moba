#pragma once

#include "game/fx_script.hpp"

#include <cmath>

namespace em {

// Keep the cast outline (including a fan's curved rim) and intersect it with
// the same forward-distance bounds as script_sweet_at. Coordinates are in
// world units. Rounding happens only where the boundary crosses an edge.
[[nodiscard]] inline Poly sweet_band(Poly outline, SweetZone zone, int size, int from,
                                     int x, int y, Dir dir, int length) {
    if (length <= 0 || !outline.n || zone == SweetZone::Tip) return {};
    const auto width = std::int64_t(length) * sweet_size_for(zone, size);
    const auto low = zone == SweetZone::Centre ? length / 2 - width / 200 :
                     zone == SweetZone::Band ? std::int64_t(length) * from / 100 :
                     (std::int64_t(length) * 100 - width) / 100;
    const auto high = zone == SweetZone::Centre ? length / 2 + width / 200 : low + width / 100;
    const auto cut = [&](std::int64_t boundary, int side) {
        Poly out;
        const auto dist = [&](int i) {
            return side * ((std::int64_t(outline.x[i]) - x) * dir.x +
                           (std::int64_t(outline.y[i]) - y) * dir.y - boundary * kOne);
        };
        for (int i = 0, j = outline.n - 1; i < outline.n; j = i++) {
            const auto a = dist(j), b = dist(i);
            if ((a < 0 && b > 0) || (a > 0 && b < 0)) {
                const double t = double(a) / double(a - b);
                const auto cross = [&](const auto& p) {
                    return std::int32_t(std::lround(double(p[j]) + (double(p[i]) - p[j]) * t));
                };
                out.add(cross(outline.x), cross(outline.y));
            }
            if (b >= 0) out.add(outline.x[i], outline.y[i]);
        }
        outline = out;
    };
    cut(low, 1);
    if (zone == SweetZone::Centre || zone == SweetZone::Band) cut(high, -1);
    return outline.n >= 3 ? outline : Poly{};
}

[[nodiscard]] inline bool uses_sweet_polygon(const FxScript& s) {
    return s.sweet_pct > 0 && from_caster(s.kind, s.geo) && geo_is_poly(s.geo) && s.zone != SweetZone::Tip;
}

[[nodiscard]] inline Poly script_sweet_poly(const FxScript& s) {
    return sweet_band(script_poly(s), sweet_zone_for(s.kind, s.geo, s.zone), s.sweet_size, s.sweet_from,
                      s.x, s.y, s.dir, s.length);
}

}  // namespace em
