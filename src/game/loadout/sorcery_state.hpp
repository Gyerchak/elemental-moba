#pragma once
#include <cstdint>
#include <vector>

namespace em::sorcery {
struct State {
    using Time = std::int64_t;
    struct Fire { std::uint32_t id; Time start, next, end; int damage; };
    struct Strike { std::uint32_t id; Time at, cast; int slot, damage; };
    std::vector<Fire> burns;
    std::vector<Strike> strikes;
    Time key_ready = 0, comet_at = 0, scorch_at = 0, scorch_ready = 0, rush_end = 0;
    Time mana_ready = 0, mana_at = 0, orb_ready = 0, orb_end = 0, cloak_ready = 0, cloak_end = 0;
    std::uint32_t scorch_target = 0;
    int x = 0, y = 0, comet = 0, scorch = 0, mana = 0, orb = 0, storm = 0;
    bool focused = false, river = false;
};
}
