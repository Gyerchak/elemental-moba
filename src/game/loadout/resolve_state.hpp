#pragma once
#include <cstdint>
#include <vector>

namespace em::resolve_path {
struct State {
    std::int64_t grasp_from = -1, combat_until = 0;
    int grasp_health = 0;
    std::int64_t shock_until = 0, shock_ready = 0;
    int shock_armor = 0, shock_mr = 0;
    std::int64_t guardian_ready = 0, guard_window = 0;
    std::uint32_t guard_target = 0;
    int guard_damage = 0;
    std::int64_t siege_ready = 0, siege_from = -1;
    std::uint32_t tower = 0;
    int tower_hits = 0;
    struct Link { std::uint32_t id; std::int64_t until; };
    std::vector<Link> marks, guarded;
    struct Recovery {
        std::int64_t start = 0;
        int duration = 0, amount = 0, applied = 0;
        constexpr int advance(std::int64_t now) {
            if (applied >= amount || now <= start) return 0;
            const int due = now >= start + duration ? amount : int((now - start) * amount / duration);
            const int delta = due - applied;
            applied = due;
            return delta;
        }
    };
    Recovery wind, font;
    std::int64_t font_ready = 0;
    std::uint32_t font_source = 0;
    std::int64_t bash_until = 0;
    int bash_shield = 0, shield = 0;
    bool conditioned = false;
    std::int64_t plating_until = 0, plating_ready = 0;
    std::uint32_t assailant = 0;
    int plates = 0, absorbed = 0;
    std::int64_t steady_until = 0;
    int steady_bonus = 0;
};
}  // namespace em::resolve_path
