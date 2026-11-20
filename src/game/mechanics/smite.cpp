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

// ================================================================ [fin-sections] sections worker: deployables, objective buffs
#include <array>
#include <format>
#include <string_view>

#include "game/mobs/monsters.hpp"

namespace em {

// [U-614] Smite-like deployables (Mech::Deployables; ItemActive::Deploy items, core/items_fin.hpp): a still object of my team placed
// within kWardRange (net::kMobNames "Smite Deployable": its model, smite_deployable). Enemies can attack it (it gives nothing). Twice a
// second: 1 heals the allied champions inside its radius (pv HP a second), 2 slows the enemies inside (pv %), 3 sees around, invisible
// enemies too (its radius); it is gone after pms.
void World::place_deployable(Unit& u, const ItemDef& d, std::int32_t x, std::int32_t y) {
    if (!allows(Mech::Deployables) && d.pv2 != 4) return;  // ([U-690] (sec-smite) the bomb belongs to Mech::SoloObjective: its item says)
    if (const std::int64_t dd = isqrt(dist2(x, y, u.ux(), u.uy())); dd > kWardRange)
        x = u.ux() + std::int32_t((x - u.ux()) * kWardRange / dd), y = u.uy() + std::int32_t((y - u.uy()) * kWardRange / dd);
    Unit m;
    m.kind = UnitKind::Minion, m.team = u.team, m.still = 3, m.name = "Smite Deployable";
    if (d.pv2 == 4) m.name = "Rune-Fire Charge", m.master = u.id;  // [U-690] (sec-smite) the flame seer's bomb (its thrower's: smite_bomb)
    m.x = std::clamp(x, 0, kMapUnits - 1) * kSub, m.y = std::clamp(y, 0, kMapUnits - 1) * kSub;
    m.body = &kMinionBody, m.stats.health.base = 30'000, m.stats.model_size = -4'000;
    m.hp = m.stats.health.total();
    m.attack_range = 0, m.as100 = 0, m.bounty = 0, m.auto_attack = false;
    m.still_kind = std::uint8_t(d.pv2), m.still_value = d.pv, m.still_radius = std::max(100, d.prange);
    m.still_until = now_ms + std::max(1'000, d.pms);
    m.sight = m.still_kind == 3 ? m.still_radius : 500;
    if (m.still_kind == 3) m.stats.true_sight = m.still_radius;
    place_toward(m, u.ux(), u.uy());  // [final-sim]
    m.home_x = m.x, m.home_y = m.y;
    units_pending_.push_back(std::move(m));
}

void World::step_deployables() {
    const bool beat = now_ms % 500 < std::int64_t(1'000 / cfg.tick_hz);
    for (Unit& s : units) {
        if (s.still != 3 || !s.alive) continue;
        if (now_ms >= s.still_until) {
            if (s.still_kind == 4) smite_bomb(s);  // [U-690] (sec-smite) the Rune-Fire Charge bursts
            s.alive = false, s.hp = 0, s.respawn_ms = now_ms;  // (gone, no reward)
            continue;
        }
        if (!beat || s.still_kind == 3) continue;
        for (Unit& o : units)
            if (o.alive && o.kind == UnitKind::Champion && !o.master && dist2(o.ux(), o.uy(), s.ux(), s.uy()) <= std::int64_t(s.still_radius) * s.still_radius) {
                if (s.still_kind == 1 && o.team == s.team) heal(o, s.still_value * 50, &s);  // (half of the HP a second)
                if (s.still_kind == 2 && o.team != s.team) apply_cc(s.stats, s.id, o, StatusKind::Slow, 600, s.still_value);
            }
    }
}

// [U-614] Smite-like objective buffs (Mech::ObjectiveBuffs): killing a boss gives every champion of the team a buff (like Smite's Fire
// Giant): timed stat changes, Claude idea numbers. A boss not in the table gives none.
void World::smite_objective_buff(Team t, const Unit& boss) {
    if (t == Team::Neutral || boss.mob < 0 || !allows(Mech::ObjectiveBuffs)) return;
    struct Buff { std::string_view monster, feed; std::int32_t ms; std::array<SkillDef::StatChange, 3> stats; };
    static constexpr Buff kBuffs[] = {  // (feed: the team, the minutes)
        {"Lion Turtle", "The {} receive the Lion Turtle's might for {} min", 240'000,
         {{{StatKey::Attack, 1'500, true}, {StatKey::ElementalPower, 1'500, true}, {StatKey::HpRegen, 1'500}}}},  // (Smite: the Fire Giant)
        {"Face Stealer", "The {} receive the Face Stealer's hunger for {} min", 180'000,
         {{{StatKey::Omnivamp, 800}, {StatKey::MoveSpeedPct, 500}, {StatKey::Haste, 1'000}}}},  // (Smite: the Pyromancer / Bull Demon kind)
        {"Sun Dragons", "The {} receive the fire of the Sun Dragons for {} min", 180'000,
         {{{StatKey::ElementalPower, 1'000, true}, {StatKey::Attack, 1'000, true}, {StatKey::ManaRegen, 300}}}},
        {"Swamp Monster", "The {} receive the patience of the swamp for {} min", 180'000,
         {{{StatKey::Haste, 1'500}, {StatKey::HpRegen, 1'000}, {StatKey::Tenacity, 1'500}}}},
    };
    for (const Buff& b : kBuffs) {
        if (b.monster != kMonsters[std::size_t(boss.mob)].name) continue;
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion && c.team == t && !c.master)
                for (const SkillDef::StatChange& sc : b.stats)
                    if (sc.key != StatKey::Count) add_timed_stat(c, sc.key, sc.value, sc.pct, b.ms, 1, boss.id);
        const std::string_view team = t == Team::FireNation ? "Fire Nation" : "Earth Nation";
        const std::int32_t mins = b.ms / 60'000;
        add_feed(std::vformat(b.feed, std::make_format_args(team, mins)));
        return;
    }
}

}  // namespace em
