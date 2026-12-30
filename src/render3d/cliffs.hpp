#pragma once
#include "core/grid.hpp"
#include "render3d/model.hpp"

namespace em::r3d {
// Terrain walls have elevation and a stone substrate. Temporary spell walls
// retain their own damage states, material and raising/lowering animation.
inline bool cliff_cell(Cell c) {
    return c.walk() == Walk::Blocked && c.surface() == Surface::Stone && c.elevation() > 0 && c.wall() == Wall::Stone;
}
[[nodiscard]] std::unique_ptr<ModelData> cliff_mesh(const Grid& g, int chunk, float wear = 0.f);
}  // namespace em::r3d
