// [U-588][U-590] CHANCES, EVASIONS, CRITICALS — one system for every section of the unified engine:
//   evasion: Dota-like autoattack evasion + true strike, Margonem-like evasions of every kind of hit, unavoidable hits,
//            untouchable units (they dodge even an unavoidable hit, as if gone from the map)
//   criticals: League-like autoattack crits (ChampionDef::crits), Margonem-like crits of any hit, crits of crits, "very"
//            hits (× very_damage: all damage, the CC's duration and strength), critical crowd control
//   chances: "X % chance for an effect" of any skill (SkillDef::chances), + the caster's effect_chance
// Champions / items / skills only hold the NUMBERS (Stats fields, StatKey names, SkillDef fields); the rules live here.
// A roll is made only when its chance is above 0: matches without these stats use the random numbers as before.
#include <algorithm>

#include "game/content.hpp"
#include "game/world.hpp"

namespace em {

bool World::chance(std::int64_t pct100) {
    if (pct100 <= 0) return false;
    return pct100 >= 10'000 || std::int64_t(random() % 10'000) < pct100;
}

// The evasions that fit this kind of hit add up (kEv… bits). An untouchable roll first: it dodges even what is unavoidable.
std::uint8_t World::evade(const Unit& target, std::uint8_t kind, bool unavoidable) {
    const Stats& t = target.stats;
    if (league_combat() && (kind & kEvAuto) && !unavoidable && t.auto_evasion >= 10'000)
        return kEvaded;  // A temporary complete dodge is not a permanent chance capped at 90%.
    const std::int32_t cap = rule_value(RuleKey::EvasionCap);  // [U-590] the game: 90 %
    if (chance(std::min(t.untouchable, cap))) return kUntouched;
    if (unavoidable) return 0;
    const bool elemental = kind & kEvElemental, ranged = kind & kEvRanged;
    std::int64_t c = t.evasion + (elemental ? t.elemental_evasion : 0);
    if (kind & kEvSkill) c += t.skill_evasion + (elemental ? 0 : t.nonelem_skill_evasion);
    if (kind & kEvAuto)
        c += t.auto_evasion + (elemental ? t.elemental_auto_evasion : 0) +
             (ranged ? t.ranged_evasion + (elemental ? t.ranged_elemental_evasion : 0) : t.melee_evasion);
    return chance(std::min<std::int64_t>(c, cap)) ? kEvaded : 0;
}

// An autoattack misses by evasion, unless the attacker has true strike (Dota: its autoattacks are unavoidable).
// [U-696] Then a ranged one may miss uphill (rolled apart from the evasion: the two stack diminishingly).
bool World::auto_evaded(Unit& attacker, const Unit& target, SubElement sub, bool ranged) {
    const std::uint8_t kind = std::uint8_t(kEvAuto | (sub != SubElement::Physical ? kEvElemental : 0) | (ranged ? kEvRanged : 0));
    if (evade(target, kind, attacker.stats.true_strike > 0) != 0) return true;
    return ranged && uphill_miss(attacker, target, false);
}

// [U-696] Dota-like elevation: a ranged autoattack at a target on a higher level than the attacker (any difference, seen or not)
// misses 25 %; the era (core/elevation_rules.hpp kUphillEras) says when it is rolled, whether pseudo-random, whether flying
// attackers miss too. True strike cancels it. The other elevation systems never roll (no random number is used).
bool World::uphill_miss(Unit& attacker, const Unit& target, bool launch) {
    if (elev_.system != ElevSystem::Dota) return false;
    const UphillEraInfo& era = kUphillEras[std::size_t(elev_.uphill)];
    if (!era.on || era.at_launch != launch || attacker.stats.true_strike > 0 || (attacker.flying() && !era.flying_miss)) return false;
    const int ax = attacker.ux() / kCellUnits, ay = attacker.uy() / kCellUnits, tx = target.ux() / kCellUnits, ty = target.uy() / kCellUnits;
    if (!Grid::in_bounds(ax, ay) || !Grid::in_bounds(tx, ty) || grid.at(ax, ay).effective_elevation() >= grid.at(tx, ty).effective_elevation())
        return false;
    if (!era.prd) return chance(std::int64_t(kUphillMissPct) * 100);
    // pseudo-random: the N-th attack uphill since the last miss misses with N × C (C = 8.47 % for 25 %)
    attacker.uphill_n = std::uint8_t(std::min(attacker.uphill_n + 1, 12));
    if (!chance(std::int64_t(kUphillPrdC) * attacker.uphill_n)) return false;
    attacker.uphill_n = 0;
    return true;
}

// What a skill hit on o does (on = kFx… bits): its chances first, then the unit's evasion. An evasion leaves only the
// unavoidable part (land_pct % of the damage, the CC if unavoidable_cc). false = dodged: nothing happens (a bolt flies on).
bool World::skill_hit_effects(const Effect& e, const Unit* owner, const Unit& o, std::uint8_t& on, std::int32_t& land_pct) {
    on = std::uint8_t(kFxAll & ~(allows(Mech::Marks) ? 0 : kFxMark) & ~(allows(Mech::Dispel) ? 0 : kFxDispel));  // [U-591]
    land_pct = 100;
    if (!e.def || o.team == e.team) return true;
    const bool chances_on = allows(Mech::EffectChances);  // [U-591] not allowed: the skill's chance_off decides
    for (const SkillDef::Chance& c : e.def->chances)
        if (c.pct > 0 && c.on && (chances_on ? !chance(std::int64_t(c.pct) * 100 + (owner ? owner->stats.effect_chance : e.src.effect_chance)) : e.def->chance_off == 0))
            on &= std::uint8_t(~c.on);
    const bool elemental = !e.def->arcane && (!e.physical || base_element(e.sub) != Element::None);
    const std::uint8_t ev = evade(o, std::uint8_t(kEvSkill | (elemental ? kEvElemental : 0)), e.def->unavoidable >= 100);
    if (ev == kUntouched) return false;
    if (ev == kEvaded) {
        land_pct = std::clamp<std::int32_t>(e.def->unavoidable, 0, 100);
        on &= std::uint8_t((land_pct > 0 ? kFxDamage : 0) | (e.def->unavoidable_cc ? kFxCc : 0));
        return on != 0;
    }
    return true;
}

// A hit's critical roll; dmg is multiplied. Autoattacks (skill = nullptr): League-like crits of champions that can crit
// (crit_chance × crit_damage). Skills: Smite-like (skill_crit_chance × skill_crit_damage, or the skill's own crit_pct);
// a skill may never crit or only on its sweet spot [U-590]. Both + any_crit_chance (Margonem). A crit may crit once more.
bool World::roll_crit(const Unit& u, std::int32_t& dmg, const SkillDef* skill, bool sweet) {
    if (u.kind != UnitKind::Champion) return false;
    const Stats& s = u.stats;
    std::int64_t c = s.any_crit_chance, mult = s.crit_damage;
    if (!skill && (champions()[std::size_t(u.champ)].crits || allows(Mech::ItemRules))) c += s.crit_chance;  // [U-657] Dota-like: everyone crits with items
    if (skill) {
        if (skill->crit == 1 || (skill->crit == 2 && !sweet)) return false;
        c += s.skill_crit_chance;
        mult = skill->crit_pct > 0 ? std::int64_t(skill->crit_pct) * 100 : s.skill_crit_damage;
    }
    if (!chance(c)) return false;
    std::int64_t d = std::int64_t(dmg) * mult / 10'000;
    if (chance(s.double_crit_chance)) d = d * mult / 10'000;
    dmg = std::int32_t(std::min<std::int64_t>(d, 100'000'000));
    return true;
}

// "Very": all damage, the CC's duration and its strength × very_damage. Returns the multiplier (10'000 = not very).
std::int32_t World::roll_very(const Unit& u, std::int32_t& dmg) {
    if (!chance(u.stats.very_chance)) return 10'000;
    const std::int32_t mult = std::max(10'000, u.stats.very_damage);
    dmg = std::int32_t(std::min<std::int64_t>(std::int64_t(dmg) * mult / 10'000, 100'000'000));
    return mult;
}

// An enemy's crowd control on dst. false = dst dodged it (CC evasion; an unavoidable CC cannot be dodged). Else critical
// CC (the attacker's stats): duration and strength, only the duration, only the strength; then "very". Strength = the %
// of slows, blinds, fear and drowsiness, the waking bonus of sleep (masks and ids stay as they are).
bool World::enemy_cc(const Stats& src, const Unit& dst, StatusKind k, std::int32_t& ms, std::int32_t& value) {
    if (!unavoid_cc_ && dst.stats.cc_evasion > 0 && chance(std::min(dst.stats.cc_evasion, rule_value(RuleKey::EvasionCap)))) return false;
    std::int64_t m_ms = very_, m_val = very_;
    if (chance(src.cc_crit_chance)) {
        m_ms = m_ms * src.cc_crit_damage / 10'000, m_val = m_val * src.cc_crit_damage / 10'000;
    } else {
        if (chance(src.cc_dur_crit_chance)) m_ms = m_ms * src.cc_crit_damage / 10'000;
        if (chance(src.cc_eff_crit_chance)) m_val = m_val * src.cc_crit_damage / 10'000;
    }
    if (m_ms != 10'000) ms = std::int32_t(std::clamp<std::int64_t>(std::int64_t(ms) * m_ms / 10'000, 0, 60'000));
    const bool pct = k == StatusKind::Slow || k == StatusKind::Blind || k == StatusKind::Fear || k == StatusKind::Drowsy;
    if (m_val != 10'000 && (pct || k == StatusKind::Sleep))
        value = std::int32_t(std::clamp<std::int64_t>(std::int64_t(value) * m_val / 10'000, 0, pct ? 99 : 1'000));
    return true;
}

}  // namespace em
