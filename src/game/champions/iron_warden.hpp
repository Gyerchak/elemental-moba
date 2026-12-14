#pragma once
// [U-563] Champion: Iron Warden (non-bender) — an engineer in a walking machine of riveted plates, driven by steam.
// Claude's own design, inspired by the idea of a robot tank. All numbers are placeholders. Edit freely.
#include "game/champions/common.hpp"

namespace em::data {

inline constexpr ChampionDef kIronWarden{.name = "Iron Warden", .element = Element::None, .sub = S::Physical, .body = &kBroadBody,
 .resource = ResourceKind::Energy, .mage = false, .hp = 66'000, .hp_lvl = 11'000, .attack = 6'000, .attack_lvl = 380, .def = 3'800, .edef = 3'300,
 .as = 62, .ms = 32'500, .attack_range = 200, .res_max = 20'000, .res_regen = 900,
 .w = {.name = "Piston Punch", .kind = K::Dash, .dmg = 70, .dmg_rank = 35, .ad = 80, .range = 320, .width = 110, .speed = 1'500,
       .cast_ms = 100, .cd_ms = 10'000, .cost = 40, .knock = 220, .desc = "The arm's piston drives you forward into a punch that throws back", .melee = true},
 .e = {.name = "Shock Grip", .kind = K::Bolt, .dmg = 50, .dmg_rank = 25, .ad = 60, .range = 560, .width = 70, .speed = 1'600,
       .cast_ms = 200, .cd_ms = 13'000, .cost = 50, .cc = C::Stun, .cc_ms = 900, .desc = "An electric claw on a cable: stuns the first it catches"},
 .r = {.name = "Steam Vents", .kind = K::Field, .dmg = 15, .dmg_rank = 7, .ad = 20, .radius = 260, .cast_ms = 0, .cd_ms = 14'000, .cost = 40,
       .dur_ms = 3'000, .tick_ms = 500, .cc = C::Slow, .cc_ms = 600, .cc_val = 40, .desc = "Hot steam blows out of the machine and goes with it: slows", .follow = true},
 .t = {.name = "Plate Armour", .kind = K::Shield, .dmg = 140, .dmg_rank = 60, .ad = 60, .cast_ms = 0, .cd_ms = 16'000, .cost = 40, .dur_ms = 3'500,
       .desc = "Extra plates slide over the hull: a big shield"},
 .y = {.name = "Jet Leap", .kind = K::Dash, .dmg = 200, .dmg_rank = 100, .ad = 120, .range = 750, .width = 200, .speed = 1'400,
       .cast_ms = 300, .cd_ms = 95'000, .cost = 80, .cc = C::Airborne, .cc_ms = 900,
       .desc = "Jets fire, the machine leaps and lands: throws up who is in the way", .ultimate = true},
 .p = {.name = "Riveted Hull", .kind = K::Passive, .passive = PassiveId::Rooted, .desc = "+tenacity"},
 .colour = 0x6e7880, .role = Role::Tank,
 .q_pool = {"Chi Strike", "Knife Throw", "Bolas Throw"}};

}  // namespace em::data
