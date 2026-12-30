#pragma once

#include <algorithm>
#include <numbers>

namespace em {

// Whole degrees remain the first field of older cam_tune_0 records.
[[nodiscard]] constexpr float classic_tilt(int degrees, int tenths) {
    const int angle = std::clamp(degrees, 20, 89) * 10 + std::clamp(tenths, 0, 9);
    return float(std::min(angle, 890)) * (std::numbers::pi_v<float> / 1800.f);
}

[[nodiscard]] constexpr bool classic_flip(int team, int map_side, bool turn_for_team) {
    return team == 1 && (map_side == 1 || (map_side == 0 && turn_for_team));
}

}  // namespace em
