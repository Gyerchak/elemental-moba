#pragma once

#include <algorithm>
#include <cstdint>

namespace em::world_innates {

// Amounts in hundredths. The supplied endpoints do not describe the curve.
constexpr int by_level(int low, int high, int level) {
    return low + (high - low) * (std::clamp(level, 1, 18) - 1) / 17;
}
constexpr int grove_hp(int level) { return by_level(9'450, 14, level); }
constexpr int grove_mana(int level) { return by_level(9'000, 37, level); }
constexpr bool can_plant(int level, int hp, int mana) { return hp > grove_hp(level) && mana >= grove_mana(level); }
constexpr bool disc_tier(bool own, int tier) { return tier > 0 && tier <= (own ? 4 : 2); }
constexpr bool grove_locked(std::int64_t left) { return left > 2'350 || (left >= 0 && left <= 500); }
constexpr int shatter(int level, int ap) { return by_level(120, 520, level) + ap / 200; }
constexpr int spirit_speed(std::int64_t age_ms) {
    return 3'348 + int((32'500 - 3'348) * std::clamp<std::int64_t>(age_ms, 0, 4'000) / 4'000);
}

static_assert(disc_tier(true, 4) && disc_tier(false, 2) && !disc_tier(false, 3) && !disc_tier(false, 4));
static_assert(!can_plant(1, 9'450, 9'000) && !can_plant(1, 9'451, 8'999) && can_plant(1, 9'451, 9'000));
static_assert(grove_hp(1) == 9'450 && grove_hp(18) == 14 && grove_mana(1) == 9'000 && grove_mana(18) == 37);
static_assert(grove_locked(2'351) && !grove_locked(2'350) && !grove_locked(501) && grove_locked(500));
static_assert(shatter(1, 0) == 120 && shatter(18, 20'000) == 620 && shatter(19, 0) == 520);
static_assert(spirit_speed(0) == 3'348 && spirit_speed(2'000) == 17'924 && spirit_speed(4'000) == 32'500);

}  // namespace em::world_innates
