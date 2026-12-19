// [U-754] The champion parser and the maker use this one ordered list.
#include "registry.hpp"

#include <algorithm>
#include <cstdint>
#include <string_view>

#include "core/ward_rules.hpp"
#include "game/content.hpp"

namespace em {

// [U-462] STANDARD SKILLS for building champions: `w = @circle_blast`, then change only the numbers (w.dmg = …).
// Every one is just values of the core mechanics (SkillKind = what it does, Geo = its shape, SweetZone …).
const std::vector<SkillDef>& skill_templates() {
    static const std::vector<SkillDef> t = [] {
        std::vector<SkillDef> v;
        auto add = [&](std::string_view name, std::string_view desc, auto&& set) {
            SkillDef s;
            s.name = name, s.desc = desc, s.sub = SubElement::Physical, s.dmg = 80, s.dmg_rank = 40, s.ad = 60, s.cast_ms = 250,
            s.cd_ms = 8'000, s.cost = 30;
            set(s);
            // [U-592] a template that scales only with elemental power also scales with ability power: else a non-mage
            // champion could not use it at all (the kit rule: a non-mage's damaging skill scales with attack or ability power)
            if ((s.dmg || s.dmg_rank || s.ep) && !s.ad && !s.bonus_ad && !s.ap) s.ap = std::int16_t(std::max<int>(s.ep, 30));
            v.push_back(s);
        };
#include "projectiles_and_areas.inc"
#include "movement_and_buffs.inc"
#include "shapes_and_sweeps.inc"
#include "grapples_and_control.inc"
#include "drops_and_recasts.inc"
#include "debuffs_and_traps.inc"

        // [U-602][U-603][U-607] conditions, marked ground, chains and interactions
        using If = CondIf;
        using Do = CondDo;
        auto row = [](If w, std::int32_t value, Do then, std::int32_t amount = 0, bool negate = false) {
            return SkillDef::Cond{std::uint8_t(w), value, std::uint8_t(then), amount, negate};
        };
#include "ground_marks_and_gates.inc"
#include "conditional_damage.inc"
#include "survival_and_visibility.inc"
#include "marks_and_defences.inc"
#include "paths_and_trails.inc"
#include "carrying_and_knockback.inc"
#include "barriers_and_walls.inc"
#include "summons_and_ball.inc"
#include "vanishing_and_rebirth.inc"

        // ---- [U-589 … U-614] League section: one standard skill per mechanic; each works only where the League section allows it.
        // (Ideas from League champions are named in these comments only; the game shows generic names.)
        auto none = [](SkillDef& s) { s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cc_val = 0; };  // a buff-like cast: no damage, no haste
#include "executions_and_stasis.inc"
#include "copying_and_disguises.inc"
#include "allies_and_combos.inc"
#include "teleports_cards_and_forging.inc"
#include "health_and_forms.inc"
#include "takedowns_and_grit.inc"
#include "revival_and_passives.inc"
#include "leaps_and_cages.inc"
#include "stealth_and_detection.inc"
#include "spell_theft.inc"
#include "random_casts_and_immunity.inc"
#include "tethers_and_auras.inc"
#include "illusions_and_mobility.inc"
#include "timing_and_weak_points.inc"
#include "summon_commands.inc"
#include "stances_and_upgrades.inc"
#include "returning_projectiles.inc"
#include "charged_and_repeated_attacks.inc"
#include "bounces_and_spell_hits.inc"
#include "marks_and_spreading.inc"
#include "wards_auras_and_pickups.inc"
#include "split_shots_and_steering.inc"
#include "bleeding_roots_and_frost.inc"
#include "drawn_skills.inc"
#include "revival_and_empowered_hits.inc"
        return v;
    }();
    return t;
}

}  // namespace em
