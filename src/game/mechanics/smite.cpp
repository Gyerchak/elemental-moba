// [U-614] SMITE-LIKE MECHANICS — the Smite section of the unified engine (each part behind its Mech in game_rules):
//   a short immunity to hard crowd control after one (cc_immunity_window; rule value cc_immunity_ms), autoattack
//   progression chains like 1x / 1x / 2x (AutoAttackDef prog), relics (item actives Cleanse / Sprint in the special slot),
//   wards (shared with Dota: dota.cpp place_ward).
// [U-657] items of the section: penetration also pierces a physical defence (% first, then flat: the same order as elemental);
//   item stacks (stat per hit / kill / time), items that evolve at a level or after enough stacks (starters, relics), potions and
//   elixirs (the Brew active: timed stats), relic actives (blink, short invulnerability, shield), two relics (the second sits in an
//   item slot). The rest of Smite's items is data: src/core/items_smite.hpp (core version + Smite version).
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

// [U-657] % penetration first, then flat, only on a defence above 0 (the stat order of [X-287], now for physical hits too)
std::int64_t World::smite_pierce(const Stats& a, std::int64_t def) const {
    if (def <= 0 || !allows(Mech::PhysicalPenetration)) return def;
    def = def * std::max<std::int64_t>(0, 10'000 - a.elemental_penetration) / 10'000;
    return std::max<std::int64_t>(0, def - a.elemental_lethality);
}

// [U-657] stacks: on 1 = a hit, 2 = a kill, 3 = time (every stack_ms of match time). A slot whose item changed starts again.
void World::smite_item_event(Unit& u, std::uint8_t on) {
    if (u.kind != UnitKind::Champion || !u.alive || !allows(Mech::ItemStacks)) return;
    bool changed = false;
    for (std::size_t sl = 0; sl < u.items.size(); ++sl) {
        if (u.items[sl] < 0) continue;
        const ItemDef& d = kItems[std::size_t(u.items[sl])];
        if (d.stack_on != on || d.stack_max <= 0) continue;
        if (u.item_stack_of[sl] != u.items[sl]) u.item_stack_of[sl] = u.items[sl], u.item_stacks[sl] = 0;
        if (on == 3 && (d.stack_ms <= 0 || now_ms % d.stack_ms >= 1'000 / std::max<std::int64_t>(1, cfg.tick_hz))) continue;
        if (u.item_stacks[sl] >= d.stack_max) continue;
        ++u.item_stacks[sl];
        changed = true;
    }
    if (!changed) return;
    recompute_stats(u);
    smite_evolve(u);
}

void World::smite_stack_stats(Stats& s, const Unit& u) const {
    if (!allows(Mech::ItemStacks)) return;
    for (std::size_t sl = 0; sl < u.items.size(); ++sl)
        if (u.items[sl] >= 0 && u.item_stack_of[sl] == u.items[sl])
            if (const ItemDef& d = kItems[std::size_t(u.items[sl])]; d.stack_key != StatKey::Count)
                add_stat(s, d.stack_key, d.stack_value * u.item_stacks[sl]);
}

// [U-657] a starter / relic that reached its level (and its stacks, a quest) becomes the better item in the same slot
void World::smite_evolve(Unit& u) {
    if (u.kind != UnitKind::Champion || !allows(Mech::ItemEvolution)) return;
    bool changed = false;
    for (std::size_t sl = 0; sl < u.items.size(); ++sl) {
        if (u.items[sl] < 0) continue;
        const ItemDef& d = kItems[std::size_t(u.items[sl])];
        if (d.evolve_to.empty() || u.level < d.evolve_level || (d.evolve_stacks > 0 && (u.item_stack_of[sl] != u.items[sl] || u.item_stacks[sl] < d.evolve_stacks))) continue;
        if (const int to = item_index(d.evolve_to); to >= 0) {
            u.items[sl] = std::int16_t(to);
            u.item_impact[sl] = 0;
            changed = true;
        }
    }
    if (changed) recompute_stats(u);
}

// [U-657] a potion / elixir: its use_stats for use_ms (the same drink again renews it, it does not stack)
void World::smite_brew(Unit& u, const ItemDef& d) {
    for (const ItemDef::More& m : d.use_stats)
        add_timed_stat(u, m.key, m.value, m.pct, d.use_ms, 1, u.id);
}

void World::smite_blink(Unit& u, std::int32_t tx, std::int32_t ty) {
    const std::int64_t dd = isqrt(dist2(tx, ty, u.ux(), u.uy()));
    if (dd <= 0) return;
    for (std::int64_t s = std::min<std::int64_t>(dd, 550); s >= 0; s -= 16) {  // the farthest free spot toward the cursor
        const std::int32_t nx = std::int32_t(u.ux() + (tx - u.ux()) * s / dd) * kSub, ny = std::int32_t(u.uy() + (ty - u.uy()) * s / dd) * kSub;
        if (nx >= 0 && ny >= 0 && nx / kSub < kMapUnits && ny / kSub < kMapUnits && body_violations(u, nx, ny) == 0) {
            u.x = nx, u.y = ny, u.order = {};
            return;
        }
    }
}

}  // namespace em
