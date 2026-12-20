#pragma once
// [U-778] The collision scans and size_pct must agree on when a unit's measurements are current.
#include "game/world.hpp"

namespace em::detail {

[[nodiscard]] inline bool size_current(const Unit& u, std::uint64_t tick) {
    return u.size_tick == tick && u.size_model == u.stats.model_size && u.size_practice == u.practice_hitbox && u.size_body == u.body;
}

}  // namespace em::detail
