#pragma once
#include <algorithm>
#include <cstdint>
#include "core/abilities.hpp"

namespace em {

// Consecutive releases of the same skill. These are caster stacks, independent
// of the target marks, charges and free recasts managed elsewhere.
struct CastStackRule {
    std::uint16_t window_ms = 0, damage = 0, damage_rank = 0;
    std::uint8_t limit = 0, double_cost = 0, ap_pct = 0, mana_pct = 0, mana_per_stack_pct = 0;
    std::uint16_t cooldown_reduction_ms = 0;
    std::uint8_t on_damage = 0, power_pct = 0, power_pct_per_100_bonus_ad = 0, minion_pct = 100;
};

struct CastStacks {
    const CastStackRule* source = nullptr;
    std::int64_t until = 0;
    std::uint8_t count = 0;

    constexpr int active(const CastStackRule& rule, std::int64_t now) const {
        return source == &rule && now < until ? std::min(count, rule.limit) : 0;
    }
    constexpr void gain(const CastStackRule& rule, std::int64_t now) {
        if (!rule.window_ms || !rule.limit) return;
        count = std::uint8_t(std::min<int>(rule.limit, active(rule, now) + 1));
        source = &rule;
        until = now + rule.window_ms;
    }
    constexpr void released(const CastStackRule& rule, std::int64_t now) {
        if (!rule.on_damage) gain(rule, now);
    }
    constexpr void hit(const CastStackRule& rule, std::int64_t now, bool& credited) {
        if (!rule.on_damage || credited) return;
        gain(rule, now);
        credited = true;
    }
    constexpr std::int64_t amplify(const CastStackRule& rule, std::int64_t now, std::int64_t damage,
                                    std::int32_t bonus_ad) const {
        const auto n = active(rule, now);
        if (!n || (!rule.power_pct && !rule.power_pct_per_100_bonus_ad)) return damage;
        // Inputs are in hundredths. A coefficient of 3 adds 3% per 100 bonus AD.
        const auto per_stack = rule.power_pct * 10'000LL + std::int64_t(std::max(0, bonus_ad)) * rule.power_pct_per_100_bonus_ad;
        const auto ratio = 1'000'000LL + per_stack * n;
        return std::min<std::int64_t>(INT32_MAX, std::clamp<std::int64_t>(damage, 0, INT64_MAX / ratio) * ratio / 1'000'000);
    }
    // Apply before haste, power and other multipliers. Mana is in hundredths.
    constexpr void apply(AbilityDef& a, const CastStackRule& rule, std::int64_t now,
                         int rank, std::int32_t max_mana) const {
        if (!rule.window_ms || !rule.limit) return;
        const int n = active(rule, now);
        if (n && rule.cooldown_reduction_ms)
            a.cooldown_ms.base = int(std::max<std::int64_t>(0, std::int64_t(a.cooldown_ms.base) - n * rule.cooldown_reduction_ms));
        const auto mana = std::int64_t(std::max(0, max_mana)) * (rule.mana_pct + n * rule.mana_per_stack_pct) / 10'000;
        const auto bonus = rule.damage + std::int64_t(rule.damage_rank) * (std::max(1, rank) - 1);
        a.damage.base = std::int32_t(std::clamp<std::int64_t>(a.damage.base + mana + n * bonus, INT32_MIN, INT32_MAX));
        a.damage.ap_pct = std::int16_t(std::min<int>(INT16_MAX, a.damage.ap_pct + n * rule.ap_pct));
        if (rule.double_cost && n) {
            const auto prior = a.cost.base + std::int64_t(a.cost.per_rank) * (std::max(1, rank) - 1);
            // Bound before doubling to keep the eventual payment in signed hundredths.
            a.cost.base = int(std::clamp<std::int64_t>(prior, 0, INT32_MAX / 100));
            for (int i = 0; i < n; ++i) a.cost.base = std::min(INT32_MAX / 100, a.cost.base * 2);
            a.cost.per_rank = 0;
        }
    }
};

}  // namespace em
