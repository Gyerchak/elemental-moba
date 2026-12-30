#pragma once

#include <algorithm>
#include <cmath>

#include "core/grid.hpp"
#include "render3d/model.hpp"

namespace em {

// The detailed model owns placement even when previewing the simplified mesh.
// Keep a single frame around both meshes so switching detail preserves zoom.
struct ModelPreview {
    float units_per_m, ground, height, center_y, diameter;
};

[[nodiscard]] inline ModelPreview model_preview(const r3d::ModelData& near_model, const r3d::ModelData* far_model,
                                               int size, int model_scale, int kind_pct) {
    // Match World::model_pct's integer rounding and minimum scale.
    const int pct = std::max(10, std::max(50, 100 + size / 100) * model_scale / 100 * kind_pct / 100);
    const float scale = kUnitsPerMetre * (float(pct) / 100.f * near_model.rig_fit.scale);
    const float ground = near_model.floor_offset;
    const auto& far = far_model ? *far_model : near_model;
    const auto radius = [](float lo, float hi) { return std::max(std::abs(lo), std::abs(hi)); };
    const float x = radius(std::min(near_model.lo.x, far.lo.x), std::max(near_model.hi.x, far.hi.x));
    const float z = radius(std::min(near_model.lo.z, far.lo.z), std::max(near_model.hi.z, far.hi.z));
    const float top = std::max(0.f, std::max({near_model.hi.y, far.hi.y, near_model.rig_fit.top}) + ground);
    const float bottom = std::min(0.f, std::min(near_model.lo.y, far.lo.y) + ground);
    return {scale, ground * scale, (top - bottom) * scale, (top + bottom) * .5f * scale, 2.f * std::hypot(x, z) * scale};
}

}  // namespace em
