#pragma once
// [U-296][U-769] The skills a non-bender awakens to at the planetary alignment (roster.cpp kAwakenSets) that are not Q options: they
// were skills of the built-in champions (taken out in U-769) and stay here, the same numbers, found before any champion's skill.
#include "game/champions/common.hpp"

namespace em::data {

inline constexpr SkillDef kAwakenSkills[] = {
    // [U-754] One row per file. Keep the existing order when adding skills.
    // clang-format off
    // Water
#include "awaken_skills/healing_water.inc"
#include "awaken_skills/ice_slide.inc"
#include "awaken_skills/whirlpool.inc"
    // Earth
#include "awaken_skills/earth_wall.inc"
#include "awaken_skills/pillar_rise.inc"
#include "awaken_skills/earthquake.inc"
    // Fire
#include "awaken_skills/jet_propulsion.inc"
#include "awaken_skills/blaze_ring.inc"
    // Air
#include "awaken_skills/air_scooter.inc"
#include "awaken_skills/air_step.inc"
#include "awaken_skills/tornado.inc"
    // clang-format on
};

}  // namespace em::data
