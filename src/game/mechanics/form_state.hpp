#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include "core/abilities.hpp"

namespace em {

struct Arsenal {
    static constexpr int paid_ranks(Slot slot, int rank) {
        return slot == Slot::Q || slot == Slot::W ? std::max(0, rank - 1) : rank;
    }
    enum Weapon : std::uint8_t { Rifle, Siphon, Gravity, Flame, Disc };
    Weapon main = Rifle, off = Siphon;
    std::array<Weapon, 3> reserve{Gravity, Flame, Disc};
    std::array<int, 5> ammo{50, 50, 50, 50, 50};
    std::array<std::int64_t, 5> cooldown{};
    // Each hand retains its rounds and Q timer across swaps. A partial magazine
    // can still fund one last ability, then joins the back of the queue full.
    constexpr bool spend(int rounds) {
        if ((ammo[main] -= rounds) > 0) return false;
        ammo[main] = 50;
        const auto empty = main;
        main = reserve[0];
        reserve = {reserve[1], reserve[2], empty};
        return true;
    }
    constexpr void swap_hands() { std::swap(main, off); }
    constexpr int q_ms(int level) const {
        constexpr int base[]{10, 10, 12, 8, 9}, reduction[]{2, 2, 2, 3, 3};
        return 1000 * base[main] - 1000 * reduction[main] * std::clamp(level - 1, 0, 17) / 17;
    }
    std::int64_t volley_at = 0, sentry_at = 0, sentry_until = 0;
    int volley_left = 0, sentry_x = 0, sentry_y = 0;
    Weapon volley_off = Rifle, sentry_weapon = Rifle;
};

struct DualPaths {
    static constexpr int goal = 100;
    int melee = 0, ranged = 0, chosen = 0, first = 0;
    std::int64_t other_at = 0, burst_until = 0, burst_ready = 0;
    constexpr void gain(bool close, int amount, std::int64_t now) {
        if (chosen) return;
        const int path = close ? 1 : 2;
        if (first) {
            if (path != first && now < other_at) other_at = std::max(now, other_at - amount * 1000);
            return;
        }
        (close ? melee : ranged) += amount;
        if (melee + ranged >= goal) {
            first = melee == ranged ? path : melee > ranged ? 1 : 2;
            other_at = now + 240'000;
        }
    }
    constexpr bool available(int path, std::int64_t now) const {
        return !chosen && first && (path == first || now >= other_at);
    }
};

struct TimeReserve {
    std::int64_t half_xp = 0, ready_at = 120'000, next = 5'000;
    constexpr bool transfer(std::int64_t need, std::int64_t now) {
        if (now < ready_at || need <= 0 || need > half_xp / 2) return false;
        half_xp -= 2 * need;
        ready_at = now + 120'000;
        return true;
    }
    constexpr void step(int level, std::int64_t now, bool enabled) {
        if (now < next) return;
        const auto ticks = 1 + (now - next) / 5000;
        next += ticks * 5000;
        if (enabled)
            half_xp += ticks * (level < 6 ? 4 : level < 11 ? 7 : level < 16 ? 10 : level < 18 ? 12 : 24);
    }
};

}  // namespace em
