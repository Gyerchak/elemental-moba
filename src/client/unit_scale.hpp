#pragma once

#include <algorithm>
#include <array>
#include <sstream>
#include <string_view>
#include "map/default_map.hpp"
#include "core/grid.hpp"
#include "core/status.hpp"
#include "net/protocol.hpp"

namespace em {

// Corpses retain the last visible snapshot, including temporary size changes.
[[nodiscard]] constexpr float visible_size(const net::NetUnit& u) {
    constexpr auto small = (1ull << int(StatusKind::Hex)) | (1ull << int(StatusKind::Polymorph));
    return float(u.model_pct) / 100.f * ((net::status_mask(u) & small) ? .6f : 1.f);
}

// The authored footprint is measured at the default minion size of 200%.
[[nodiscard]] constexpr float minion_fit(float target, float extent_m) {
    if (!(target > 0) || !(extent_m > 0)) return 1.f;
    return std::clamp(target / (2.f * kUnitsPerMetre * extent_m), .5f, 2.f);
}

static_assert(minion_fit(0, 1) == 1 && minion_fit(80, 0) == 1 && minion_fit(108, 1.477f) < 1 &&
              minion_fit(2 * kUnitsPerMetre, 1) == 1 && minion_fit(108, .001f) == 2);

// Authored visual dimensions at the same default size. A pack can fit the
// two factions independently without counting the width of a raised weapon.
struct MinionScale {
    using Measures = std::array<float, 4>;
    Measures footprint{}, fire_height{}, earth_height{};

    bool read(std::string_view key, std::istream& in) {
        Measures* out = key == "minion_footprints" ? &footprint :
                        key == "minion_heights_fire" ? &fire_height :
                        key == "minion_heights_earth" ? &earth_height : nullptr;
        if (!out) return false;
        std::string line;
        std::getline(in, line);
        std::istringstream row(line);
        Measures candidate{};
        for (auto& value : candidate)
            if (!(row >> value) || !(value >= 0 && value <= 512)) return true;
        row >> std::ws;
        if (row.eof() || row.peek() == '#') *out = candidate;
        return true;
    }

    [[nodiscard]] float scale(int team, std::size_t role, float horizontal, float vertical) const {
        if (role >= footprint.size()) return 1.f;
        const float h = team == int(Team::FireNation) ? fire_height[role] :
                        team == int(Team::EarthNation) ? earth_height[role] : 0.f;
        return h > 0 && vertical > 0 ? minion_fit(h, vertical) : minion_fit(footprint[role], horizontal);
    }
};

}  // namespace em
