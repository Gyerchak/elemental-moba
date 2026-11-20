// [sec-vision] [U-688][U-693] LEAGUE SECTION — vision (beside lol.cpp: the same section, its own file so the section workers do not
// collide): the reveal of an attacker in fog or a bush, trinkets that recharge, sweepers (a drone around me, a sweep at a point, an elixir of
// sight), point-and-click skills on allies, the ward eras (their items: core/items_vision.hpp, picked by the rule value ward_era).
// The core of hiding (true sight, camouflage, the shimmer, wards, traps, the vision score): mechanics/stealth.cpp.
#include <algorithm>

#include "game/world.hpp"

namespace em {

// A champion that attacks an enemy champion (an autoattack or a targeted skill) while that team does not see it (fog, a bush) is seen
// 300 around for 2 s by that team [SI][BR]
void World::attack_reveal(Unit& u, const Unit& target) {
    if (!allows(Mech::AttackReveal) || u.kind != UnitKind::Champion || target.kind != UnitKind::Champion || target.team == u.team ||
        target.team == Team::Neutral || visible_to(target.team, u))
        return;
    u.bared_until[std::size_t(target.team) & 1] = now_ms + kAttackRevealMs;
}

// A sweeper: true sight (what the item shows) around me for sweep_ms — the Seeker Wisp follows me (Oracle Lens; an elixir of sight) —
// or a sweep at the aimed point (the old Sweeping Lens, the Mist Sweeper). Its circle grows with my level.
bool World::sweep(Unit& u, const ItemDef& d, std::int32_t x, std::int32_t y) {
    if (!allows(Mech::Wards) || d.sweep_ms <= 0) return false;
    const std::int32_t lv = std::clamp(u.level, 1, 18);
    const std::int32_t r = d.sweep_r18 > 0 ? d.sweep_r + (d.sweep_r18 - d.sweep_r) * (lv - 1) / 17 : d.sweep_r;
    if (d.sweep_point) {
        const std::int64_t reach = d.prange > 0 ? d.prange : kWardRange, dd = isqrt(dist2(x, y, u.ux(), u.uy()));
        const std::int32_t px = dd > reach ? u.ux() + std::int32_t((x - u.ux()) * reach / dd) : x;
        const std::int32_t py = dd > reach ? u.uy() + std::int32_t((y - u.uy()) * reach / dd) : y;
        place_ward(u, px, py, WardId::SweepSpot, r, r, d.sweep_ms);
        Unit& w = units_pending_.back();
        w.tsight_sees = d.sweep_sees, w.tsight_disables = d.sweep_disables;
        return true;
    }
    u.tsight = r, u.tsight_until = u.sweep_until = now_ms + d.sweep_ms;
    u.tsight_sees = d.sweep_sees, u.tsight_disables = d.sweep_disables;
    return true;
}

// trinket charges come back one by one (faster at a higher average level); refilling items fill up in the shop (Sightstone)
void World::trinket_step(Unit& u) {
    for (std::size_t sl = 0; sl < u.items.size(); ++sl) {
        if (u.items[sl] < 0) {
            u.item_recharge[sl] = 0;
            continue;
        }
        const ItemDef& d = kItems[std::size_t(u.items[sl])];
        if (d.refill && d.charges && u.alive && in_shop(u)) u.item_charges[sl] = d.charges;
        if (d.recharge_ms <= 0 || !d.charges) continue;
        if (u.item_charges[sl] >= d.charges) {
            u.item_recharge[sl] = 0;
            continue;
        }
        if (!u.item_recharge[sl]) {
            const std::int64_t lv = std::clamp(average_level(), 1, 18);
            u.item_recharge[sl] = now_ms + (d.recharge_lv18_ms > 0 ? d.recharge_ms + (d.recharge_lv18_ms - d.recharge_ms) * (lv - 1) / 17 : d.recharge_ms);
        } else if (now_ms >= u.item_recharge[sl]) {
            ++u.item_charges[sl];
            u.item_recharge[sl] = 0;
        }
    }
}

// a point-and-click skill cast on an ally ("where it makes sense", SkillDef target_side; the command checked the side): no damage, no enemy
// crowd control; the ally gets the skill's ally effect (ally_cc), a dash / blink goes to them. An ally skill (heal, shield) acts as usual.
bool World::ally_cast(Unit& u, const SkillDef& d, std::uint32_t target) {
    Unit* t = find(target);
    if (!t || !t->alive || t->team != u.team || d.ally) return false;
    if (d.ally_cc != StatusKind::Count && d.ally_cc_ms > 0) {
        const std::int32_t val = d.ally_cc == StatusKind::Shield ? lol_given_shield(&u, d.ally_cc_val * 100) : lol_buff(&u, d.ally_cc_val);
        t->st.add(d.ally_cc, now_ms + d.ally_cc_ms, val, u.id);
    }
    return d.kind != SkillKind::Dash && d.kind != SkillKind::Blink;
}

}  // namespace em
