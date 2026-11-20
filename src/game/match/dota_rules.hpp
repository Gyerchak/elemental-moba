#pragma once
// [sec-dota] [U-692][U-693] THE DOTA-LIKE SECTION'S NUMBERS AND ERAS.
// Every number of the Dota-like systems is a rule key "dota.<key>" (game_rules.hpp kRules: the game's default = the current patch),
// so a map, a game version (version.txt  rule.dota.<key> = value) or a champion changes it like any rule value.
// One more key picks a whole patch: rule.dota.era = 688 / 700 / 707 / 720 / 723 / 728 / 731 / 733 / 735 / 736 / 738 (0 = now) — every
// dota.* key then defaults to that patch's value (the presets below in dota_rules.cpp), unless some level sets the key itself. The
// removed systems of old patches (side shops, the team courier, the attribute bonus, the old Roshan, the old neutral items …) are
// keys too: an era switches them on, or one key alone does.
// Sources: Liquipedia patch archives (research/dota-systems.md, [F] = read there, [M] = from memory: marked in dota_rules.cpp).
#include <algorithm>
#include <cstdint>

#include "game/match/game_rules.hpp"

namespace em {

// the value as written (not hundredths) of a dota.* key now (the levels of game_rules, then the era's preset)
[[nodiscard]] inline std::int32_t dota_rule(RuleKey k) { return rule_value(k) / 100; }
// the game's default of a key in hundredths for a patch (era 0 = now: the kRules default); dota_rules.cpp
[[nodiscard]] std::int32_t era_default(RuleKey k, std::int32_t era);
struct DotaEraInfo {
    std::int16_t era;
    const char* name;
};
inline constexpr DotaEraInfo kDotaEras[] = {{0, "Now"},     {688, "6.88"}, {700, "7.00"}, {707, "7.07"}, {720, "7.20"}, {723, "7.23"},
                                            {728, "7.28"}, {731, "7.31"}, {733, "7.33"}, {735, "7.35"}, {736, "7.36"}, {738, "7.38"}};

// Dota armour (points) → our defence with the same damage taken under the game's formula (100 / (100 + defence)), for the
// objects that come with Dota numbers (the Colossus, the Idols): Dota 7.20+ reduction 0.052 a / (0.9 + 0.048 |a|)
[[nodiscard]] constexpr std::int32_t dota_armour_to_defence(std::int32_t armour) {
    if (armour <= 0) return 0;
    const std::int64_t num = 52LL * armour, den = 900 + 48LL * armour;  // reduction = num / den
    return std::int32_t(num * 10'000 / std::max<std::int64_t>(1, den - num));  // hundredths: 100 × r / (1 − r)
}
static_assert(dota_armour_to_defence(30) / 100 == 200);

}  // namespace em
