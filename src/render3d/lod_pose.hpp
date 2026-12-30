#pragma once

#include <span>
#include "render3d/anim.hpp"

namespace em::r3d {

// A simplified rig can share clip names and durations but omit a projectile's
// release window. Keep the detailed pose until that action and its fade end.
[[nodiscard]] inline bool remap_lod_pose(const ModelData& detailed, const ModelData& reduced, std::span<const int> indices,
                                         AnimState& state, double now) {
    const auto map = [&](int id) {
        if (id < 0 || std::size_t(id) >= indices.size() || std::size_t(id) >= detailed.clips.size()) return -1;
        const int next = indices[std::size_t(id)];
        if (next < 0 || std::size_t(next) >= reduced.clips.size()) return -1;
        const auto& a = detailed.clips[std::size_t(id)];
        const auto& b = reduced.clips[std::size_t(next)];
        return a.prop_joint == b.prop_joint && a.hide_at == b.hide_at && a.return_at == b.return_at ? next : -1;
    };
    const int clip = map(state.clip);
    const bool blending = state.from >= 0 && state.fade > 0 && now < state.fade_start + state.fade;
    const int from = blending ? map(state.from) : -1;
    if ((state.clip >= 0 && clip < 0) || (blending && from < 0)) return false;
    state.clip = clip;
    state.from = from;
    return true;
}

}  // namespace em::r3d
