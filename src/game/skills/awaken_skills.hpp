#pragma once
// [U-296][U-769] The skills a non-bender awakens to at the planetary alignment (roster.cpp kAwakenSets) that are not Q options: they
// were skills of the built-in champions (taken out in U-769) and stay here, the same numbers, found before any champion's skill.
#include "game/champions/common.hpp"

namespace em::data {

inline constexpr SkillDef kAwakenSkills[] = {
    // Water
    {.name = "Healing Water", .kind = K::Heal, .sub = S::Water, .dmg = 70, .dmg_rank = 35, .ep = 40, .range = 700,
     .radius = 220, .cast_ms = 300, .cd_ms = 12'000, .cost = 60, .ally = true, .desc = "Heals allies"},
    {.name = "Ice Slide", .kind = K::Dash, .sub = S::Ice, .range = 500, .width = 80, .speed = 1'500, .cast_ms = 0,
     .cd_ms = 11'000, .cost = 30, .desc = "Slide on ice"},
    {.name = "Whirlpool", .kind = K::Field, .sub = S::Water, .dmg = 18, .dmg_rank = 9, .ep = 10, .range = 800,
     .radius = 240, .cast_ms = 400, .cd_ms = 14'000, .cost = 60, .dur_ms = 3'000, .cc = C::Slow, .cc_ms = 600,
     .cc_val = 40, .group = true, .desc = "Whirlpool; other waterbenders can feed it"},
    // Earth
    {.name = "Earth Wall", .kind = K::Wall, .sub = S::Earth, .range = 700, .width = 320, .cast_ms = 450,
     .cd_ms = 16'000, .dur_ms = 4'000, .desc = "Stone wall, collapses after 4 s"},
    {.name = "Pillar Rise", .kind = K::Pillar, .sub = S::Earth, .dmg = 60, .dmg_rank = 30, .ep = 35, .range = 750,
     .radius = 110, .cast_ms = 500, .cd_ms = 14'000, .dur_ms = 3'000, .cc = C::Airborne, .cc_ms = 900,
     .desc = "Raises the ground 2 levels; units on it fly up"},
    {.name = "Earthquake", .kind = K::Field, .sub = S::Earth, .dmg = 20, .dmg_rank = 10, .ep = 12, .range = 650,
     .radius = 300, .cast_ms = 600, .cd_ms = 16'000, .dur_ms = 3'000, .cc = C::Slow, .cc_ms = 600, .cc_val = 40,
     .group = true, .desc = "Quake field; other earthbenders can feed it"},
    // Fire
    {.name = "Jet Propulsion", .kind = K::Dash, .sub = S::Fire, .dmg = 40, .dmg_rank = 20, .ep = 30, .range = 420,
     .width = 90, .speed = 1'600, .cast_ms = 0, .cd_ms = 14'000, .cd_rank = -1'000, .cost = 30,
     .desc = "Fly a short way on fire jets"},
    {.name = "Blaze Ring", .kind = K::Field, .sub = S::Fire, .dmg = 18, .dmg_rank = 8, .ep = 10, .range = 850,
     .radius = 220, .cd_ms = 12'000, .cost = 35, .dur_ms = 3'000, .tick_ms = 500, .cc = C::Burn, .cc_ms = 1'000,
     .cc_val = 1'000, .group = true, .desc = "Fire field; other firebenders can feed it (wildfire)"},
    // Air
    {.name = "Air Scooter", .kind = K::Haste, .sub = S::Air, .cast_ms = 0, .cd_ms = 9'000, .dur_ms = 2'500,
     .cc_val = 45, .desc = "+45 % move speed"},
    {.name = "Air Step", .kind = K::Blink, .sub = S::Air, .range = 320, .cast_ms = 0, .cd_ms = 8'000,
     .desc = "Short blink — 2 charges, one back every 9 s", .charges = 2, .charge_ms = 9'000},
    {.name = "Tornado", .kind = K::Tornado, .sub = S::Air, .dmg = 25, .dmg_rank = 12, .ep = 15, .range = 900,
     .speed = 350, .radius = 150, .cast_ms = 300, .cd_ms = 12'000, .dur_ms = 4'000, .cc = C::Airborne,
     .cc_ms = 700, .group = true, .desc = "Moving tornado; grows when allied airbenders feed it"},
};

}  // namespace em::data
