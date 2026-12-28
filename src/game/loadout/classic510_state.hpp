#pragma once
#include <array>
#include <cstdint>

namespace em::classic510 {
struct Stacks {
    int count = 0;
    std::int64_t until = 0;
    constexpr int active(std::int64_t now) const { return now < until ? count : 0; }
    constexpr void add(std::int64_t now, int duration) {
        const int n = active(now);
        count = n < 3 ? n + 1 : 3;
        until = now + duration;
    }
};
struct Mark {
    std::uint32_t source = 0;
    std::int64_t exposed_until = 0, bandit_until = 0;
};
struct Extras {
    int energy=0, energy_regen=0, gold10=0, xp_pct=0, respawn_pct=0;
    int start_gold=0, summon_cdr=0, item_cdr=0, recall_ms=0, shield=0;
    int trinket_pct=0, potion_pct=0, buff_pct=0, cdr=0;
};
struct State {
    Extras extras{};
    int nearby = 0, speed_stacks = 0;
    bool wandering = false, second_wind = false;
    std::int64_t gold_credit = 0, xp_credit = 0;
    Stacks spell{}, blade{}, frenzy{};
    std::int64_t blade_ready = 0, bleed_at = 0, bleed_until = 0;
    std::uint32_t bleed_owner = 0;
    // On the target, one entry per attacker. Team games with up to 10 champions.
    std::array<Mark, 10> marks{};
};
}
