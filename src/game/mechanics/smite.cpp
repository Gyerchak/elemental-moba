// [U-614] SMITE-LIKE MECHANICS — the Smite section of the unified engine (each part behind its Mech in game_rules):
//   a short immunity to hard crowd control after one (cc_immunity_window; rule value cc_immunity_ms), autoattack
//   progression chains like 1x / 1x / 2x (AutoAttackDef prog), relics (item actives Cleanse / Sprint in the special slot),
//   wards (shared with Dota: dota.cpp place_ward).
// [U-657] items of the section: penetration also pierces a physical defence (% first, then flat: the same order as elemental);
//   items that evolve at a level or after enough stacks (starters, relics), relic actives (economy.cpp use_item: blink, short
//   invulnerability, shield), two relics (the second sits in an item slot). Item stacks (stat per hit / kill / time: Mech::ItemStacks)
//   and potions / elixirs (the data active ItemActive::Use with use_stats: Mech::Consumables) are the item effects every item set
//   shares (economy.cpp). The rest of Smite's items is data: src/core/items_smite.hpp (core version + Smite version).
// What Smite has that the core already does: protections = defence / elemental defence, power + flat / % penetration
// (lethality, elemental and magic penetration), critical skill damage (chances.cpp), aimed autoattacks (AutoAttackDef
// pellets 1: a straight shot that can miss), leaps (Dash with dash_terrain / pass_units: @leap), global skills (range).
#include <algorithm>

#include "game/world.hpp"

namespace em {

// a hard crowd control (stun, knock-up, freeze, sleep, bloodbending) landed: no other one until it ends + the window
void World::smite_hard_cc(Unit& dst, StatusKind k) {
    if (cc_group(k) != kCcHard || !allows(Mech::CcImmunityWindow)) return;
    std::int64_t end = now_ms;
    for (int i = 0; i < dst.st.size(); ++i)
        if (dst.st[i].kind == k) end = std::max(end, dst.st[i].until_ms);
    dst.cc_immune_until = std::max(dst.cc_immune_until, end + rule_value(RuleKey::HardCcImmunityMs, dst.champ) / 100);
}

bool World::smite_cc_immune(const Unit& dst, StatusKind k) const {
    return dst.cc_immune_until > now_ms && cc_group(k) == kCcHard && allows(Mech::CcImmunityWindow);
}

// the autoattack progression: each autoattack in a row deals prog[step] % (a 0 ends the chain); a pause starts it again
std::int32_t World::smite_progression(Unit& u) {
    const AutoAttackDef& a = auto_def(u);
    if (a.prog[0] <= 0 || !allows(Mech::AttackProgression)) return 100;
    if (now_ms - u.prog_ms > a.prog_reset_ms || u.prog_step >= a.prog.size() || a.prog[u.prog_step] <= 0) u.prog_step = 0;
    u.prog_ms = now_ms;
    return a.prog[u.prog_step++];
}

// [U-657] % penetration first, then flat, only on a defence above 0 (the stat order of [X-287], now for physical hits too).
// [U-317] (fin-sections) the core's own physical penetration / lethality always; the Smite section adds the elemental ones
std::int64_t World::smite_pierce(const Stats& a, std::int64_t def) const {
    if (def <= 0) return def;
    const bool smite = allows(Mech::PhysicalPenetration);
    def = def * std::max<std::int64_t>(0, 10'000 - a.physical_pen - (smite ? a.elemental_penetration : 0)) / 10'000;
    return std::max<std::int64_t>(0, def - a.physical_lethality - (smite ? a.elemental_lethality : 0));
}

// [U-657] a starter / relic that reached its level (and its stacks, a quest) becomes the better item in the same slot
void World::smite_evolve(Unit& u) {
    if (u.kind != UnitKind::Champion || !allows(Mech::ItemEvolution)) return;
    bool changed = false;
    for (std::size_t sl = 0; sl < u.items.size(); ++sl) {
        if (u.items[sl] < 0) continue;
        const ItemDef& d = kItems[std::size_t(u.items[sl])];
        if (d.evolve_to.empty() || u.level < d.evolve_level || (d.evolve_stacks > 0 && (u.item_stack[sl].item != u.items[sl] || u.item_stack[sl].n < d.evolve_stacks))) continue;
        if (const int to = item_index(d.evolve_to); to >= 0) {
            put_in_bag(u, int(sl), std::int16_t(to), kItems[std::size_t(to)].charges);  // ([U-657] its charges / state too)
            changed = true;
        }
    }
    if (changed) recompute_stats(u);
}

}  // namespace em
