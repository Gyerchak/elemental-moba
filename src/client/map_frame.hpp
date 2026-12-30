#pragma once
#include "core/grid.hpp"
#include <algorithm>
#include <istream>
#include <sstream>
#include <string>
#include <string_view>

namespace em {
// One isotropic transform for the map texture, fog, actors, pings and
// camera. Coordinates in the sidecar are grid edges, in unrotated order.
struct MapFrame {
    int left = 0, top = 0, width = kGridSize, height = kGridSize;
    int paint = 0;
    bool sites = false;
    [[nodiscard]] constexpr bool valid() const {
        return width >= 32 && height >= 32 && width <= kGridSize && height <= kGridSize &&
               left >= 0 && top >= 0 && left <= kGridSize - width && top <= kGridSize - height &&
               std::max(width, height) <= 3 * std::min(width, height) && paint >= 0 && paint <= 100;
    }
    [[nodiscard]] constexpr float projected(float w, bool vertical, bool flip) const {
        const float u = w - float((vertical ? top : left) * kCellUnits);
        return flip ? float((vertical ? height : width) * kCellUnits) - u : u;
    }
    [[nodiscard]] constexpr float world(float projected_units, bool vertical, bool flip) const {
        const float span = float((vertical ? height : width) * kCellUnits);
        const float v = (flip ? span - projected_units : projected_units) + float((vertical ? top : left) * kCellUnits);
        return std::clamp(v, 0.f, float(kMapUnits - 1));
    }
    [[nodiscard]] constexpr bool custom() const { return width != kGridSize || height != kGridSize; }
};

inline MapFrame read_map_frame(std::istream& input, std::string_view id) {
    std::string line, map;
    for (int n = 0; n < 128 && std::getline(input, line); ++n) {
        if (line.empty() || line[0] == '#' || line.size() > 160) continue;
        MapFrame frame;
        std::istringstream row(line);
        int sites;
        if (row >> map >> frame.left >> frame.top >> frame.width >> frame.height >> frame.paint >> sites &&
            map == id && frame.valid() && (sites == 0 || sites == 1)) {
            frame.sites = sites != 0;
            return frame;
        }
    }
    return {};
}

static_assert([] {
    constexpr MapFrame f{4,120,504,272,74,true};
    if (!f.valid() || MapFrame{22, 0, 511, 512}.valid() || MapFrame{0, 0, 490, 60}.valid()) return false;
    for (bool flip : {false,true}) for (bool vertical : {false,true}) {
        for (int i = 0; i < kGridSize; ++i) {
            const float p = float(i * kCellUnits + kCellUnits / 2);
            if (f.world(f.projected(p,vertical,flip),vertical,flip) != p) return false;
        }
    }
    return MapFrame{}.world(0, false, true) == kMapUnits - 1;
}());
}  // namespace em
