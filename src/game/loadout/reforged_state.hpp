#pragma once
#include <array>
#include <cstdint>

namespace em::reforged {
struct State {
    using Time = std::int64_t;
    Time combat_end=0, exposure_end=0, stacks_end=0, tempo_start=0, tempo_ready=0;
    Time mana_ready=0, last_ability=-1, next_conqueror=0;
    std::uint32_t attack_target=0;
    int hits=0, stacks=0, exposure=0, legend_points=0, energy=0, remainder=0;
    int last_x=0, last_y=0, hunters=0;
    std::array<std::uint32_t,5> unique{};
    bool pursuit=false, positioned=false;
};
} // namespace em::reforged
