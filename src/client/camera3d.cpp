// [U-552] The camera that can turn: see draw3d in this file.
#include <algorithm>
#include <cmath>

#include "client/game_view.hpp"

namespace em {

GameView::WorldPt GameView::Cam3D::project(float x, float y, float h) const {
    // world: x, y on the ground, h up. Camera looks along (cos yaw, sin yaw), tilted down by pitch.
    const float dx = x - ex, dy = y - ey, dz = h - eh;
    const float cyw = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const float right = -dx * sy + dy * cyw;
    const float fwd0 = dx * cyw + dy * sy;
    const float depth = fwd0 * cp - dz * sp, up = fwd0 * sp + dz * cp;
    if (depth < 8.f) return {};
    const float s = f / depth;
    return {cx + right * s, this->cy - up * s, s, std::max(0.12f, sp + (eh - h) / std::max(depth, 1.f) * cp), true};
}

}  // namespace em
