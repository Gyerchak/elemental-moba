// [U-614] SMITE-LIKE MECHANICS — the Smite section of the unified engine (each part behind its Mech in game_rules):
//   a short immunity to hard crowd control after one (cc_immunity_window; rule value cc_immunity_ms), autoattack
//   progression chains like 1x / 1x / 2x (AutoAttackDef prog), relics (item actives Cleanse / Sprint in the special slot),
//   wards (shared with Dota: dota.cpp place_ward).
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

}  // namespace em
