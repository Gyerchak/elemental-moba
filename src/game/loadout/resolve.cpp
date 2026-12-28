#include "game/loadout/resolve.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/world.hpp"
#include <algorithm>
#include <utility>

namespace em::resolve_path {
namespace {
bool has(const Unit& u, int id) {
    const auto& page = u.loadout.league;
    return u.kind == UnitKind::Champion && (page.primary == 3 || page.secondary == 3) && rune_page::has(page, id);
}
bool legacy(const Unit& u) { return u.loadout.league.era == 2; }
bool nearby(const Unit& a, const Unit& b, int radius) {
    return dist2(a.ux(), a.uy(), b.ux(), b.uy()) <= radius * radius;
}
constexpr int scale(int level, int low, int high) {
    return low + (high - low) * (std::clamp(level, 1, 18) - 1) / 17;
}
constexpr int ratio(int amount, int bp) { return int(std::int64_t(amount) * bp / 10000); }
bool linked(const std::vector<State::Link>& links, std::uint32_t id, std::int64_t now) {
    return std::ranges::any_of(links, [&](auto l) { return l.id == id && l.until > now; });
}
void link(std::vector<State::Link>& links, std::uint32_t id, std::int64_t now, int duration) {
    std::erase_if(links, [&](auto l) { return l.id == id || l.until <= now; });
    links.push_back({id, now + duration});
}
void observe_shield(World& w, Unit& u) {
    if (!has(u, 8401)) return;
    auto& r = u.resolve_state;
    const int amount = u.st.value(StatusKind::Shield);
    if (amount > r.shield) r.bash_shield = amount - r.shield;
    if (!amount && r.shield) r.bash_until = w.now_ms + 2000;
    const bool changed = bool(amount) != bool(r.shield);
    r.shield = amount;
    if (changed && legacy(u) && u.hp > 0) w.recompute_stats(u);
}
void steady(World& w, Unit& u) {
    auto& r = u.resolve_state;
    int bonus = 0;
    if (legacy(u)) {
        for (auto slot : {Slot::F, Slot::G})
            if (u.ab[std::size_t(slot)].cd_end_ms > w.now_ms) bonus += 1000;
        if (r.steady_until > w.now_ms) bonus += 1500;
    } else {
        for (int i = 0; i < u.st.size(); ++i)
            if (is_cc(u.st[i].kind) && u.st[i].source != u.id) r.steady_until = w.now_ms + 2000;
        if (r.steady_until > w.now_ms) bonus = 1000;
    }
    if (std::exchange(r.steady_bonus, bonus) != bonus) w.recompute_stats(u);
}
void guardian(World& w, Unit& owner, Unit& victim, int amount) {
    auto& r = owner.resolve_state;
    const auto now = w.now_ms;
    if (now < r.guardian_ready || !has(owner, 8465)) return;
    const bool old = legacy(owner);
    auto valid = [&](const Unit& ally) {
        return ally.kind == UnitKind::Champion && ally.alive && ally.team == owner.team && &ally != &owner &&
               (nearby(owner, ally, old ? 175 : 350) || linked(r.guarded, ally.id, now));
    };
    Unit* ally = &victim;
    if (&owner == &victim) {
        ally = nullptr;
        for (auto& other : w.units)
            if (valid(other) && (!ally || w.edge_gap(owner, other) < w.edge_gap(owner, *ally))) ally = &other;
        if (!ally) return;
    } else if (!valid(victim)) return;
    if (!old) {
        if (r.guard_target != victim.id || now >= r.guard_window) {
            r.guard_target = victim.id;
            r.guard_window = now + 2500;
            r.guard_damage = 0;
        }
        r.guard_damage += amount;
        if (r.guard_damage < scale(owner.level, 5000, 16500) && amount < victim.hp) return;
    }
    r.guardian_ready = now + scale(owner.level, old ? 70000 : 75000, 40000);
    const int shield = scale(owner.level, old ? 7000 : 4000, 15000) +
        ratio(owner.stats.ability_power, old ? 2500 : 2000) + ratio(owner.stats.health.bonus, old ? 1200 : 600);
    for (auto* recipient : {&owner, ally}) {
        const int value = w.lol_given_shield(&owner, shield, recipient);
        recipient->st.add(StatusKind::Shield, now + 1500, value, owner.id);
        owner.stat_shielding += value / 100;
        if (old) recipient->st.add(StatusKind::Haste, now + 1500, 20, owner.id);
        observe_shield(w, *recipient);
    }
}
void combat(Unit& u, std::int64_t now) {
    if (!has(u, 8437)) return;
    auto& r = u.resolve_state;
    if (now > r.combat_until || r.grasp_from < 0) r.grasp_from = now;
    r.combat_until = now + 5000;
}
// On-hit damage is combined after its own mitigation, without a second auto or recursive proc.
int bonus(World& w, const Unit& src, const Unit& dst, int raw, bool physical) {
    const auto& s = src.stats;
    std::int64_t def = dst.stats.elemental_defence.total();
    if (physical) def = w.smite_pierce(s, dst.stats.defence.total());
    else if (def > 0) def = std::max<std::int64_t>(0, ratio(int(def), std::clamp(10000 - s.magic_pen_pct, 0, 10000)) - s.magic_pen);
    return int(mitigate(raw, def));
}
int strike(World& w, Unit& u, Unit& dst) {
    const auto now = w.now_ms;
    auto& r = u.resolve_state;
    const bool old = legacy(u), ranged = u.stats.range == Range::Ranged;
    const int hp = u.stats.health.total();
    if (dst.kind == UnitKind::Turret && has(u, 8446) && now >= r.siege_ready) {
        if (old) {
            if (r.tower != dst.id || r.siege_from < 0 || now - r.siege_from < 3000 || !nearby(u, dst, 600)) return 0;
            r.siege_from = -1;
        } else {
            if (r.tower != dst.id) r.tower_hits = 0;
            r.tower = dst.id;
            if (++r.tower_hits < 3) return 0;
            r.tower_hits = 0;
        }
        r.siege_ready = now + (old ? 45000 : 30000);
        const int raw = old ? 10000 + ratio(hp, 3500) : ranged ? 5000 + ratio(hp, 2000) : 8500 + ratio(hp, 2800);
        return bonus(w, u, dst, raw, true);
    }
    if (dst.kind != UnitKind::Champion) return 0;
    int extra = 0;
    observe_shield(w, u);
    if (r.bash_shield && (r.shield || r.bash_until > now) && has(u, 8401)) {
        const int raw = scale(u.level, 500, 3000) + ratio(u.stats.health.bonus, old ? 150 : 250) +
                        ratio(std::exchange(r.bash_shield, 0), old ? 850 : 1500);
        extra += bonus(w, u, dst, raw, u.stats.attack.bonus >= u.stats.ability_power);
    }
    if (has(u, 8437) && r.grasp_from >= 0 && now - r.grasp_from >= 4000) {
        const int factor = !ranged ? 10000 : old ? 6000 : 4000;
        r.grasp_from = now;
        extra += bonus(w, u, dst, ratio(ratio(hp, old ? 400 : 350), factor), false);
        w.heal(u, ratio(ratio(hp, old ? 200 : 130), factor), &u);
        r.grasp_health += ratio(500, factor);
        w.recompute_stats(u);
    }
    if (old)
        for (auto& a : w.units)
            if (&a != &u && a.team == u.team && linked(a.resolve_state.marks, dst.id, now) && has(a, 8463)) {
                r.font = {now, 2000, 500 + ratio(a.stats.health.total(), 100)};
                r.font_source = a.id;
                break;
            }
    return extra;
}
}

int revitalize(const Unit* from, const Unit& to) {
    // The giver's 5% is already in heal_shield_power. Self-heals count once.
    const bool received = has(to, 8453);
    const bool given = from && has(*from, 8453);
    const bool low = std::int64_t(to.hp) * 5 < std::int64_t(to.stats.health.total()) * 2;
    return (received && legacy(to) && from != &to ? 500 : 0) + (low ? 1000 * (given + (received && from != &to)) : 0);
}

void refresh(const World& w, const Unit& u, Stats& s, StatPcts& pct) {
    const auto& r = u.resolve_state;
    const bool old = legacy(u);
    if (has(u, 8453)) s.heal_shield_power += 500;
    if (has(u, 8437)) s.health.bonus += r.grasp_health;
    if (has(u, 8451)) {
        s.health.bonus += (r.absorbed / 8) * 300;
        if (r.absorbed >= 120) pct[std::size_t(StatKey::Health)] += 350;
    }
    if (has(u, 8439) && r.shock_until > w.now_ms) {
        s.defence.bonus += r.shock_armor;
        s.elemental_defence.bonus += r.shock_mr;
    }
    int both = 0;
    if (has(u, 8429) && w.now_ms >= (old ? 600000 : 720000)) {
        both += old ? 900 : 800;
        for (auto k : {StatKey::Defence, StatKey::ElementalDefence}) pct[std::size_t(k)] += old ? 500 : 300;
    }
    if (old && has(u, 8401) && u.st.has(StatusKind::Shield)) both += scale(u.level, 100, 1000);
    if (has(u, 8242)) {
        if (old) {
            s.tenacity += r.steady_bonus;
            s.slow_resist += r.steady_bonus;
            s.slow_resist_ice += r.steady_bonus;
        } else both += r.steady_bonus;
    }
    s.defence.bonus += both;
    s.elemental_defence.bonus += both;
}

void cast(World& w, Unit& u, const SkillDef& d, std::uint32_t target) {
    if (d.summoner && legacy(u) && has(u, 8242)) {
        u.resolve_state.steady_until = w.now_ms + 10000;
        steady(w, u);
    }
    if (target && target != u.id && has(u, 8465))
        if (const auto* ally = w.find(target); ally && ally->team == u.team && ally->kind == UnitKind::Champion)
            link(u.resolve_state.guarded, target, w.now_ms, 2500);
}

void landed(World& w, Unit* from, Unit& dst, StatusKind kind) {
    if (from && from->team == dst.team) return;
    if (!legacy(dst) && has(dst, 8242)) steady(w, dst);
    if (!from || !from->alive || dst.kind != UnitKind::Champion) return;
    const bool immobilized = is_root(kind) || (cc_group(kind) & (kCcDriven | kCcHard));
    if (!immobilized && !(cc_group(kind) & kCcMove)) return;
    auto& r = from->resolve_state;
    const bool old = legacy(*from);
    const auto now = w.now_ms;
    if (immobilized && has(*from, 8439) && now >= r.shock_ready) {
        r.shock_ready = now + (old ? 35000 : 20000);
        r.shock_until = now + 2500;
        auto armor = [&](int extra) {
            return std::min(scale(from->level, 8000, 15000), (old ? 7000 : 4500) + ratio(std::max(extra, 0), old ? 5000 : 7500));
        };
        r.shock_armor = armor(from->stats.defence.bonus);
        r.shock_mr = armor(from->stats.elemental_defence.bonus);
        w.recompute_stats(*from);
    }
    if (!has(*from, 8463) || now < r.font_ready) return;
    if (old) {
        link(r.marks, dst.id, now, 4000);
        return;
    }
    r.font_ready = now + 20000;
    Unit* ally = nullptr;
    for (auto& a : w.units)
        if (&a != from && a.alive && a.team == from->team && a.kind == UnitKind::Champion && nearby(*from, a, 1000) &&
            (!ally || std::int64_t(a.hp) * ally->stats.health.total() < std::int64_t(ally->hp) * a.stats.health.total())) ally = &a;
    // The export leaves BaseHeal unexpanded. The 14.10 patch notes give 10–50 HP.
    const int amount = ratio(scale(from->level, 1000, 5000), from->stats.range == Range::Ranged ? 7000 : 10000);
    w.heal(*from, amount, from);
    if (ally) w.heal(*ally, amount, from);
}

int hit(World& w, Unit* from, Unit& dst, int amount, bool attack) {
    if (amount <= 0 || (from && from->team == dst.team)) return amount;
    const auto now = w.now_ms;
    if (from) {
        combat(dst, now);
        if (from->alive && from->kind == UnitKind::Champion) {
            combat(*from, now);
            if (attack && (w.dmg_tag_.from == DmgFrom::Auto || w.dmg_tag_.from == DmgFrom::Other))
                amount += strike(w, *from, dst);
        }
    }
    if (dst.kind != UnitKind::Champion) return amount;
    auto& r = dst.resolve_state;
    if (from && from->kind == UnitKind::Champion && has(dst, 8473)) {
        if (r.plates && now < r.plating_until && from->id == r.assailant && !w.dmg_type_ &&
            (attack || w.dmg_tag_.from == DmgFrom::Skill || w.dmg_tag_.from == DmgFrom::Other)) {
            --r.plates;
            amount = std::max(0, amount - scale(dst.level, 3000, 6000));
        } else if (now >= r.plating_ready) {
            r.plates = 3;
            r.assailant = from->id;
            r.plating_until = now + 1500;
            r.plating_ready = now + (legacy(dst) ? 45000 : 55000);
        }
    }
    if (amount > 0) {
        for (auto& owner : w.units)
            if (owner.alive && owner.kind == UnitKind::Champion && owner.team == dst.team)
                guardian(w, owner, dst, amount);
        observe_shield(w, dst);
    }
    return amount;
}

void soaked(World& w, Unit& dst, int damage) {
    observe_shield(w, dst);
    if (damage > 0 && has(dst, 8444)) {
        auto& r = dst.resolve_state;
        r.wind = {w.now_ms, 10000, ratio(std::max(0, dst.stats.health.total() - dst.hp + damage), 400) + (legacy(dst) ? 600 : 0)};
    }
}

void death(World& w, Unit& dead) {
    if (dead.kind == UnitKind::Champion) {
        auto& r = dead.resolve_state;
        r.shock_until = r.steady_until = r.bash_until = 0;
        r.grasp_from = r.siege_from = -1;
        r.plates = r.tower_hits = r.shield = r.bash_shield = r.steady_bonus = 0;
        r.font = r.wind = {};
        r.guarded.clear();
        r.marks.clear();
    }
    if (dead.kind != UnitKind::Minion && dead.kind != UnitKind::Monster && dead.kind != UnitKind::Boss) return;
    for (auto& u : w.units)
        if (u.alive && u.team != dead.team && has(u, 8451) && nearby(u, dead, 1400) && ++u.resolve_state.absorbed % 8 == 0)
            w.recompute_stats(u);
}

void tick(World& w, Unit& u) {
    if (!u.alive || u.kind != UnitKind::Champion) return;
    auto& r = u.resolve_state;
    const auto now = w.now_ms;
    const bool old = legacy(u);
    observe_shield(w, u);
    if (has(u, 8242)) steady(w, u);
    if (!r.conditioned && now >= (old ? 600000 : 720000) && has(u, 8429)) {
        r.conditioned = true;
        w.recompute_stats(u);
    }
    if (old && has(u, 8446) && now >= r.siege_ready) {
        auto tower = [&](const Unit& t) {
            return t.kind == UnitKind::Turret && t.alive && t.team != u.team && nearby(u, t, 600);
        };
        const Unit* current = w.find(r.tower);
        if (r.siege_from < 0 || !current || !tower(*current)) {
            r.siege_from = -1;
            for (auto& t : w.units)
                if (tower(t)) {
                    r.tower = t.id;
                    r.siege_from = now;
                    break;
                }
        }
    }
    if (const int amount = r.font.advance(now)) w.heal(u, amount, w.find(r.font_source));
    if (const int amount = r.wind.advance(now)) w.heal(u, amount, &u);
    if (!r.shock_until || now < r.shock_until) return;
    r.shock_until = 0;
    w.recompute_stats(u);
    if (!has(u, 8439)) return;
    const int raw = scale(u.level, old ? 1000 : 2500, 12000) +
                    (old ? ratio(u.stats.health.total(), 400) : ratio(u.stats.health.bonus, 800));
    const auto source = u.id;
    std::vector<std::uint32_t> targets;
    for (const auto& t : w.units)
        if (t.alive && t.team != u.team && !t.is_structure() && t.kind != UnitKind::Inhibitor &&
            nearby(u, t, 350) && w.targetable(t)) targets.push_back(t.id);
    const auto previous = std::exchange(w.dmg_tag_, DmgTag{DmgFrom::Keystone});
    for (auto id : targets)
        if (auto* dst = w.find(id); dst && dst->alive)
            w.deal_damage(w.find(source), *dst, (raw + 50) / 100, SubElement::Physical, false, false);
    w.dmg_tag_ = previous;
}
}  // namespace em::resolve_path
