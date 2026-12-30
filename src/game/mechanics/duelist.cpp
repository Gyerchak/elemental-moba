// Optional duel rules. Values use hundredths for health and percentage
// points. The active passive selects the rules, never the champion's ID.
#include "game/world.hpp"
#include <algorithm>
#include <cstdint>

namespace em {
namespace {
int duel_rank(const Unit& u, Slot s) {
    return std::clamp<int>(u.ab[std::size_t(s)].rank, 0, s == Slot::R ? 3 : 5);
}
int bracket(const Unit& u) {
    return int(u.level >= 6) + int(u.level >= 11) + int(u.level >= 16);
}
}

int World::duel_recharge(const Unit& u, std::size_t slot, const SkillDef& d) const {
    if (u.duelist_era() == 813 && slot == std::size_t(Slot::E))
        return std::max(1000, d.charge_ms - 2000 * std::max(0, duel_rank(u, Slot::E) - 1));
    if (slot >= u.ab.size()) return skill_recharge(d, 1);
    return timed_recharge(d, u.ab[slot].rank, Slot(slot), u.stats);
}

void World::duel_stats(Unit& u, Stats& s) const {
    const int era = u.duelist_era(), r = std::max(0, duel_rank(u, Slot::R) - 1);
    const bool active = u.transform_until > now_ms;
    if (era < 813) {
        if (era < 705) {
            const int level = std::clamp<int>(u.level, 1, 18) - 1;
            const int capacity = ((era == 308 ? 75 : 105) + 45 * level) * 100;
            const int full = era == 308 ? 5000 : 3000 + 2500 * level / 17;
            s.attack_speed.bonus += full * std::clamp(u.res, 0, capacity) / capacity;
        } else if (u.duel.charged_until > now_ms) {
            s.attack.bonus += s.attack.base / 4;
            s.attack_speed.bonus += (era == 705 ? 2000 : 3000) + 1000 * bracket(u);
        }
        if (active) {
            s.attack_speed.bonus += 4000 + r * 1000;
            u.attack_range += era == 812 ? 225 : 175;
        }
        return;
    }
    const int e = duel_rank(u, Slot::E);
    if (e && era >= 1412)
        s.champion_vamp += int(std::int64_t(std::max(0, s.health.bonus)) * (era == 1412 ? 90 : 130) / 10000);
    if (!active) return;
    const int rank_attack = era == 813 ? 0 : era <= 914 ? 500 : era == 1317 || era == 1412 ? 1250 : 1000;
    const int rank_heal = era < 909 ? 0 : era == 909 || era == 1102 ? 1500 : era >= 1412 ? 2500 : 1000;
    // The base Transform supplied the rank-one bonus on base attack.
    // These versions scale total attack, excluding the bonus itself.
    const int applied = s.attack.base * u.transform_attack_pct / 100;
    s.attack.bonus += int(std::int64_t(s.attack.total() - applied) * (100 * u.transform_attack_pct + r * rank_attack) / 10000) - applied;
    s.heal_amp += r * rank_heal;
    if (e && era == 1102) s.champion_vamp += 600 + (e - 1) * 350;
    if (e && era == 1317) s.champion_vamp += 200 + (e - 1) * 250;
}

void World::duel_fill(Unit& u, int amount) {
    if (amount <= 0 || !u.res_max || u.rise_until > now_ms) return;
    u.res = std::min(u.res_max, u.res + amount);
    u.duel.last_fill = now_ms;
    if (u.duelist_era() >= 705 && u.res == u.res_max) u.duel.charged_until = now_ms + 4000;
    recompute_stats(u);
}

void World::duel_refresh(Unit& u, const Unit& other) {
    const int era = u.duelist_era();
    if (era >= 813 || !u.alive || u.rise_until > now_ms) return;
    if (era < 705) u.duel.last_fill = now_ms;
    else if (u.duel.charged_until > now_ms && (other.kind == UnitKind::Champion ||
             (era == 812 && (other.kind == UnitKind::Monster || other.kind == UnitKind::Boss)))) {
        u.res = u.res_max;
        u.duel.charged_until = now_ms + 4000;
    }
}

void World::duel_cast(Unit& u, Slot slot) {
    const int era = u.duelist_era();
    if (era >= 813) {
        if (slot == Slot::R) u.duel.form_start = now_ms, u.duel.takedown = false;
        if (slot == Slot::E && era < 909)
            add_timed_stat(u, StatKey::Attack, (5 + 10 * duel_rank(u, slot)) * 100, false, 1500, 1, u.id);
        if (era <= 903) u.proc_ready_ms = std::max(now_ms, u.proc_ready_ms - 2000);
        return;
    }
    if (slot == Slot::W) {
        u.duel.price = !u.duel.price;  // A swap preserves the two previous hits.
        return;
    }
    if (slot == Slot::Q || slot == Slot::E) {
        const int cost = era < 705 ? u.hp / (slot == Slot::Q ? 10 : 20) : slot == Slot::E ? 3000 : 0;
        const int paid = std::clamp(cost, 0, std::max(0, u.hp - 100));
        u.hp -= paid;
        duel_fill(u, era < 705 ? paid : u.res_max / 5);
    }
    if (slot == Slot::R && era >= 511) {
        const auto radius = resolved(u, slot).radius;
        int targets = 0;
        for (const auto& enemy : units)
            if (enemy.kind == UnitKind::Champion && enemy.team != u.team && targetable(enemy) && enemy.alive &&
                dist2(enemy.ux(), enemy.uy(), u.ux(), u.uy()) <= radius * radius) ++targets;
        duel_fill(u, targets * u.res_max / 5);
    }
}

void World::duel_step(Unit& u) {
    const int era = u.duelist_era();
    if (u.duel.restore_hp && now_ms >= u.rise_until) {
        u.hp = std::clamp(u.duel.restore_hp, 100, std::max(100, u.stats.health.total()));
        u.duel.restore_hp = 0;
        if (u.duel.refill) u.duel.refill = false, duel_fill(u, u.res_max);
    }
    if (era >= 813 || u.rise_until > now_ms) return;
    if (u.duel.charged_until) {
        if (now_ms >= u.duel.charged_until) {
            u.duel.charged_until = 0;
            u.res = 0;
            recompute_stats(u);
        } else u.res = int(std::int64_t(u.res_max) * (u.duel.charged_until - now_ms) / 4000);
    } else if (u.res > 0 && now_ms - u.duel.last_fill > 5000) {
        const int rate = era < 705 ? u.res_max / 50 : u.res_max / 5;
        u.res = int(std::max<std::int64_t>(0, u.res - per_tick(rate, tick, cfg.tick_hz)));
        if (era < 705 && (u.res == 0 || tick % 8 == 0)) recompute_stats(u);
    }
}

void World::duel_hit(Unit& u, Unit& target) {
    if (!u.alive || target.is_structure() || target.still || target.ward || target.team == u.team || u.st.has(StatusKind::Break)) return;
    const int era = u.duelist_era();
    int amount = 0, heal_pct = 0;
    SubElement element = SubElement::Physical;
    if (era < 813) {
        const int w = duel_rank(u, Slot::W);
        const auto* skill = u.skill[std::size_t(Slot::W)];
        if (!w || !skill || ++u.duel.hits < 3) return;
        u.duel.hits = 0;
        u.duel.sweep_until = now_ms + 350;
        if (!u.duel.price) {
            const int missing = std::max(0, u.stats.health.total() - u.hp);
            int hp = (20 + 5 * (w - 1)) * 100 + u.stats.attack.bonus / 4;
            if (era >= 705) hp = (30 + 15 * (w - 1)) * 100 + int(std::int64_t(missing) * (era == 812 ? 65 : 50) / 1000);
            else if (u.hp < missing) hp *= 3;
            heal(u, hp, &u);
            return;
        }
        amount = skill->dmg + (w - 1) * skill->dmg_rank + int(std::int64_t(u.stats.attack.bonus) * skill->bonus_ad / 10000);
        const int paid = era < 705 ? std::clamp(amount * 25, 0, std::max(0, u.hp - 100)) : 0;
        u.hp -= paid;
        duel_fill(u, era < 705 ? paid : u.res_max / 5);
    } else {
        const auto& p = *u.skill[0];
        if (now_ms < u.proc_ready_ms) {
            if (era >= 909 && (target.kind == UnitKind::Champion || target.kind == UnitKind::Monster || target.kind == UnitKind::Boss))
                u.proc_ready_ms = std::max(now_ms, u.proc_ready_ms - 2000);
            return;
        }
        const int lv = std::clamp<int>(u.level, 1, 18) - 1;
        const int max_pct = era <= 903 ? 1600 : era == 909 || era >= 2601 ? 1000 : 1200;
        const int pct = p.proc_pct_max_hp + (max_pct - p.proc_pct_max_hp) * lv / 17;
        amount = int(std::int64_t(target.stats.health.total()) * pct / 1'000'000);
        if (target.kind == UnitKind::Monster || target.kind == UnitKind::Boss) amount = std::min(amount, era < 909 ? 400 : 100);
        const int late_cd = era <= 903 ? p.proc_cd_ms : era == 909 ? 15'000 : era >= 1412 ? 10'000 : 12'000;
        u.proc_ready_ms = now_ms + p.proc_cd_ms + (late_cd - p.proc_cd_ms) * lv / 17;
        u.duel.sweep_until = now_ms + 350;
        heal_pct = target.kind == UnitKind::Minion ? p.proc_heal_pct / 4 : p.proc_heal_pct;
        element = p.sub;
        if (era <= 903 && target.alive && target.kind == UnitKind::Champion) {
            target.st.add(StatusKind::Grievous, now_ms + 3000, 40, u.id);
            target.st.add(StatusKind::ShieldBreak, now_ms + 3000, 40, u.id);
        }
    }
    if (!target.alive || amount <= 0) return;
    const int before = target.hp;
    const auto saved = dmg_tag_;
    dmg_tag_ = {DmgFrom::Passive};
    deal_damage(&u, target, amount, element, element == SubElement::Physical, false);
    dmg_tag_ = saved;
    if (heal_pct > 0 && u.alive && before > 0) heal(u, int(std::int64_t(std::clamp(before - target.hp, 0, before)) * heal_pct / 100), &u);
}

void World::duel_takedown(Unit& u) {
    if (!u.alive || u.duelist_era() < 909 || now_ms >= u.transform_until) return;
    u.duel.takedown = true;
    u.transform_until = std::min(now_ms + 10'000, u.transform_until + 5000);
    u.ghost_until = std::max(u.ghost_until, u.transform_until);
    if (u.form_until > now_ms) u.form_until = u.transform_until;
}

bool World::duel_rise(Unit& u) {
    const int era = u.duelist_era();
    if (u.broken || u.rise_until > now_ms || u.ab[0].cd_end_ms > now_ms || era >= 914) return false;
    const auto max_hp = u.stats.health.total();
    int duration = 3000;
    if (era < 813) {
        if (era >= 705 && now_ms >= u.duel.charged_until) return false;
        u.duel.restore_hp = era < 705 ? u.res_max * 35 / 100 + u.res : max_hp * 30 / 100;
        const int cd = era < 705 ? 225 - (era == 511 ? 25 * bracket(u) : 0) : 180 - 20 * bracket(u);
        u.ab[0].cd_end_ms = now_ms + cd * 1000;
        u.duel.refill = era == 812;
        u.duel.charged_until = 0;
        u.res = 0;
    } else {
        if (u.transform_until <= now_ms || (era == 909 && !u.duel.takedown)) return false;
        const auto t = std::clamp<std::int64_t>(now_ms - u.duel.form_start, 0, 10000);
        const int pct = era == 909 ? 3000 : int(1500 + 3500 * t / 10000);
        u.duel.restore_hp = int(std::int64_t(max_hp) * pct / 10000);
        duration = 3250;
        u.ghost_until = now_ms;
        u.transform_until = now_ms;
        if (u.form_until) u.form_until = now_ms;
        u.duel.takedown = false;
    }
    recompute_stats(u);
    begin_rise(u, duration, u.duel.restore_hp);
    return true;
}
}  // namespace em
