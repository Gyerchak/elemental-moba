#pragma once
// [fin-sections] [U-320] COMBINATION RULES (item sets): carrying enough DIFFERENT items of one group gives a bonus.
// A group is a list of items (by name) or every item that gives one stat (a group of stats). World::recompute_stats adds the
// bonus at the end of step 2 of [X-287] (flat), its "+x %" in step 3 with the others; the shop tooltip lists the sets of an item.
// Claude idea numbers (placeholders). Add a row = a new rule.
#include <algorithm>
#include <array>
#include <string_view>

#include "core/items.hpp"

namespace em {

struct ItemSetRule {
    std::string_view name;                     // shown in the shop
    std::array<std::string_view, 6> items{};   // its items by name …
    StatKey stat = StatKey::Count;             // … or every item that gives this stat (flat or +%)
    std::uint8_t need = 3;                     // how many different items of the group
    std::array<ItemDef::More, 2> bonus{};      // what it gives (ItemDef::More: a stat, flat or +%)
};

inline constexpr std::array kItemSets = {
    ItemSetRule{.name = "Way of the Blade", .stat = StatKey::Attack, .need = 3, .bonus = {{{StatKey::Attack, 500, true}}}},
    ItemSetRule{.name = "Spirit Scholar", .stat = StatKey::ElementalPower, .need = 3, .bonus = {{{StatKey::ElementalPower, 600, true}}}},
    ItemSetRule{.name = "Stone Bulwark", .stat = StatKey::Defence, .need = 3, .bonus = {{{StatKey::Health, 500, true}}}},
    ItemSetRule{.name = "Lotus Guard", .stat = StatKey::ElementalDefence, .need = 2, .bonus = {{{StatKey::Tenacity, 1'000}}}},
    ItemSetRule{.name = "Swift Winds", .stat = StatKey::AttackSpeed, .need = 2, .bonus = {{{StatKey::MoveSpeedPct, 300}}}},
    ItemSetRule{.name = "Four Nations Wards",
                .items = {"Wet Wraps (vs fire)", "Clay Plate (vs water)", "Windbreaker (vs air)", "Rootweave (vs earth)"},
                .need = 2, .bonus = {{{StatKey::Health, 15'000}, {StatKey::ElementalDefence, 1'000}}}},
    ItemSetRule{.name = "Shifting Paths", .stat = StatKey::AdaptiveDamage, .need = 2, .bonus = {{{StatKey::AdaptiveDamage, 1'500}}}},
};

// the item gives the stat (a flat number or a "+x %")
[[nodiscard]] inline bool item_gives(const ItemDef& d, StatKey k) {
    Stats z;
    add_item(z, d);
    if (stat_value(z, k) != stat_value(Stats{}, k)) return true;
    return std::ranges::any_of(d.more, [&](const ItemDef::More& m) { return m.key == k && m.value != 0; });
}
[[nodiscard]] inline bool in_item_set(const ItemSetRule& r, const ItemDef& d) {
    if (r.stat != StatKey::Count) return item_gives(d, r.stat);
    return !d.name.empty() && std::ranges::find(r.items, d.name) != r.items.end();
}
// how many different items of the group the bag holds
[[nodiscard]] inline int item_set_count(const ItemSetRule& r, const Bag& bag) {
    int n = 0;
    for (std::size_t s = 0; s < bag.size(); ++s)
        if (bag[s] >= 0 && std::ranges::find(bag.begin(), bag.begin() + std::ptrdiff_t(s), bag[s]) == bag.begin() + std::ptrdiff_t(s) &&
            in_item_set(r, kItems[std::size_t(bag[s])]))
            ++n;
    return n;
}
// recompute_stats: every rule the bag fulfils (flat into s, "+x %" into pcts)
inline void item_set_bonuses(Stats& s, StatPcts& pcts, const Bag& bag) {
    for (const ItemSetRule& r : kItemSets)
        if (item_set_count(r, bag) >= r.need)
            for (const ItemDef::More& b : r.bonus)
                if (b.key != StatKey::Count) {
                    if (b.pct) pcts[std::size_t(b.key)] += b.value;
                    else add_stat(s, b.key, b.value);
                }
}

}  // namespace em
