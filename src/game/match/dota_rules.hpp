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
// [U-695] what an item costs in this match: the Dota-like ward items by the patch (dota.observer_cost / dota.sentry_cost) where the
// Dota-like section is on, else `price` (the server's buy and the client's shop both ask here)
struct ItemDef;
// [U-692] The shop, ground pickups and courier use the same inventory constraints.
[[nodiscard]] bool dota_shareable(const ItemDef& d);
[[nodiscard]] bool dota_tp_slot(const ItemDef& d);
[[nodiscard]] int dota_bag_end(const ItemDef& d);
[[nodiscard]] std::int32_t dota_item_price(const ItemDef& d, std::int32_t price);
struct DotaEraInfo {
    std::int16_t era;
    const char* name;
};
inline constexpr DotaEraInfo kDotaEras[] = {{0, "Now"},     {688, "6.88"}, {700, "7.00"}, {707, "7.07"}, {720, "7.20"}, {723, "7.23"},
                                            {728, "7.28"}, {731, "7.31"}, {733, "7.33"}, {735, "7.35"}, {736, "7.36"}, {738, "7.38"},
                                            {740, "7.40"}, {742, "7.42"}};

// Dota armour (points) → our defence (hundredths) with the same damage taken: Dota's formula 0.06 a / (1 + 0.06 a) (7.27+, and before
// 7.20) is the game's own d / (100 + d) with d = 6 a [F Liquipedia Armor changelog]; for the objects that come with Dota numbers
[[nodiscard]] constexpr std::int32_t dota_armour_to_defence(std::int32_t armour) { return std::max(0, armour) * 600; }
static_assert(dota_armour_to_defence(30) / 100 == 180);
// [U-693] the older Dota formulas (rule dota.armour_formula 2: 7.20 … 7.26, 3: before 7.20) on our defence (d = 6 a): what goes through
[[nodiscard]] constexpr std::int64_t dota_armour_mitigate(std::int64_t dmg, std::int64_t def, std::int32_t formula) {
    if (formula < 2 || def <= 0) return -1;  // (-1: the game's formula)
    const std::int64_t a100 = def / 6;  // armour points × 100
    const std::int64_t keep = formula == 2 ? 10'000 - 520'000 * a100 / (90'000 + 48 * a100)  // 1 − 0.052a / (0.9 + 0.048a), in 1 / 10 000
                                           : 10'000 - 50'000 * a100 / (10'000 + 5 * a100);  // 1 − 0.05a / (1 + 0.05a)
    return dmg * std::clamp<std::int64_t>(keep, 0, 10'000) / 10'000;
}
static_assert(dota_armour_mitigate(1'000, 6'000, 3) == 666 && dota_armour_mitigate(1'000, 6'000, 2) == 623);  // 10 armour: 33.3 % / 37.7 % less

}  // namespace em
