#pragma once
#include "game/world.hpp"
#include <algorithm>

namespace em::held_attack {
// A charge refreshes on contact. Its recast throws the held projectile
// with the same area as the final attack.
inline bool matches(const SkillDef& d) {
    return d.empower_skill && d.empower_refresh_on_use && d.empower_hits > 1 &&
           d.casts == 2 && d.stages[1].kind == SkillKind::Bolt && d.impact_radius > 0;
}

// A finishing burst has a per-target health component. The follow-up
// curve sets its cap against monsters. Towers receive only the flat hit.
inline int health_damage(const SkillDef& d, const Unit& victim, int steps) {
    if (victim.is_structure() || victim.kind == UnitKind::Inhibitor) return 0;
    int amount = int(pct_hp_part(d,victim,steps)/100);
    if ((victim.kind==UnitKind::Monster || victim.kind==UnitKind::Boss) && d.follow_hit.active())
        amount = std::min(amount,d.follow_hit.base+steps*d.follow_hit.per_rank);
    return amount;
}

inline void synchronize(World& w, Unit& u, const SkillDef& d, std::size_t slot) {
    auto& a = u.ab[slot];
    const auto& stat = d.stat_changes[0];
    const auto active = [&](const Unit::TimedStat& change) {
        return change.key == StatKey::AttackSpeed && change.source == u.id &&
               change.key == stat.key && change.pct == stat.pct &&
               change.value == stat.value + (a.rank-1)*d.self_stat1_rank;
    };
    if (u.emp_hits) {
        if (!d.cooldown_from_first) a.cd_end_ms += u.emp_until-a.mc.window_end_ms;
        a.mc.window_end_ms = u.emp_until;
        for (auto& change:u.tstats) if (active(change)) change.until = u.emp_until;
        return;
    }
    if (a.mc.casts_used && !d.cooldown_from_first)
        a.cd_end_ms -= std::max<std::int64_t>(0,a.mc.window_end_ms-w.now_ms);
    a.mc = {};
    std::erase_if(u.tstats,active);
    u.emp_until = 0;
    u.emp_def = nullptr;
    w.recompute_stats(u);
}
}
