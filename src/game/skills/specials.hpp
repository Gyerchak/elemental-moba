#pragma once
// [U-71][U-76..U-79][U-137] Special skills (F / G), picked in champion select per element.
// Claude idea data (X-62, X-75, X-79..X-81). Add a row = a new special skill.
#include "game/champions/common.hpp"

namespace em::data {

// [U-71][U-76..U-79] Special skills. element = who may pick it (None = non-benders).
struct SpecialRow {
    Element element;
    SkillDef def;
    bool after_metal = false;  // [fin-bending] [U-76] only as the second pick after a metalbending special (or for a metalbender)
};
constexpr SpecialRow kSpecialRows[] = {
    // earth [U-76]
    {Element::Earth, {.name = "Seismic Sense", .kind = K::Passive, .sub = S::Earth, .passive = PassiveId::SeismicSense,
                      .desc = "Team sees ground movement as waves"}},
    {Element::Earth, {.name = "Stone Armour", .kind = K::Shield, .sub = S::EarthArmor, .dmg = 150, .dmg_rank = 50,
                      .ep = 40, .cast_ms = 300, .cd_ms = 40'000, .dur_ms = 5'000, .size_bonus = 2'000,
                      .desc = "Big shield, +20 % model size"}},
    {Element::Earth, {.name = "Sandbending", .kind = K::Cone, .sub = S::Earth, .dmg = 90, .dmg_rank = 30, .ep = 40,
                      .range = 500, .width = 320, .cast_ms = 300, .cd_ms = 12'000, .cc = C::Blind, .cc_ms = 1'500,
                      .cc_val = 70, .desc = "Sand blast, blinds (earth version)"}},
    {Element::Earth, {.name = "Magma Bending", .kind = K::Field, .sub = S::Lava, .dmg = 25, .ep = 15, .range = 700,
                      .radius = 180, .cast_ms = 400, .cd_ms = 30'000, .dur_ms = 8'000, .cc = C::Burn, .cc_ms = 1'000,
                      .cc_val = 1'000, .desc = "Lava pool → stone wall"}},
    // air [U-77]
    {Element::Air, {.name = "Updraft", .kind = K::Flight, .sub = S::Air, .cast_ms = 0, .cd_ms = 45'000, .dur_ms = 4'000,
                    .cc_val = 25, .desc = "A short lift on the wind: over terrain for 4 s"}},
    {Element::Air, {.name = "Wind Sense", .kind = K::Passive, .sub = S::Air, .passive = PassiveId::WindSense,
                    .desc = "Always on: skills outside vision show as waves"}},
    {Element::Air, {.name = "Sandbending (air)", .kind = K::Cone, .sub = S::Air, .dmg = 54, .dmg_rank = 18, .ep = 24,
                    .range = 450, .width = 280, .cast_ms = 200, .cd_ms = 7'000, .cc = C::Blind, .cc_ms = 1'000,
                    .cc_val = 50, .desc = "Weaker sand blast, lower cooldown"}},
    {Element::Air, {.name = "Chi Blocking", .kind = K::Dash, .sub = S::Air, .dmg = 30, .ad = 40, .range = 250,
                    .width = 80, .speed = 1'500, .cast_ms = 0, .cd_ms = 14'000, .cc = C::Mute, .cc_ms = 1'000,
                    .desc = "Short chi block"}},
    // water [U-78]
    {Element::Water, {.name = "Healing Water (self)", .kind = K::Heal, .sub = S::Water, .dmg = 120, .dmg_rank = 40,
                      .ep = 40, .radius = 120, .cast_ms = 500, .cd_ms = 45'000, .ally = true,
                      .desc = "Heal yourself / allies close"}},
    {Element::Water, {.name = "Bloodbending", .kind = K::Bloodbend, .sub = S::Blood, .range = 650, .cast_ms = 300,
                      .cd_ms = 90'000, .cc = C::Bloodbound, .cc_ms = 2'500, .targeted = true, .full_moon_only = true,
                      .desc = "Full moon only: control one enemy (targeted)"}},
    {Element::Water, {.name = "Self-Freeze", .kind = K::SelfFreeze, .sub = S::Ice, .cast_ms = 0, .cd_ms = 90'000,
                      .dur_ms = 2'500, .desc = "Freeze yourself: untouchable, no heat"}},
    {Element::Water, {.name = "Water Spout", .kind = K::WaterSpout, .sub = S::Water, .cast_ms = 0, .cd_ms = 30'000,
                      .dur_ms = 6'000, .cc_val = 20,
                      .desc = "Ride a water column over water: faster, cast freely, melee / ground can't reach you"}},
    {Element::Water, {.name = "Ice Path", .kind = K::IcePath, .sub = S::Ice, .radius = 160, .cast_ms = 0, .cd_ms = 20'000,
                      .dur_ms = 6'000, .desc = "Freeze the water around you into walkable ice for 6 s"}},
    {Element::Water, {.name = "Iceberg", .kind = K::Wall, .sub = S::Ice, .range = 700, .radius = 150, .cast_ms = 400,
                      .cd_ms = 35'000, .cost = 320, .dur_ms = 15'000, .desc = "Raise an iceberg ring from the water for 15 s — bends the map; costs 320 water: needs a source",
                      .env_bend = true}},
    {Element::Water, {.name = "Snow Squall", .kind = K::Cone, .sub = S::Ice, .dmg = 40, .dmg_rank = 15, .ep = 25, .range = 500,
                      .width = 340, .cast_ms = 250, .cd_ms = 14'000, .cost = 40, .cc = C::Blind, .cc_ms = 1'000, .cc_val = 30,
                      .desc = "Snow in the face: weak blind + damage"}},
    {Element::Water, {.name = "Lantern", .kind = K::Passive, .sub = S::Physical, .passive = PassiveId::Lantern,
                      .desc = "Carry a lantern: light around you at night — enemies see it too"}},
    // fire [U-79]
    {Element::Fire, {.name = "Fire in Hand", .kind = K::Passive, .sub = S::Fire, .passive = PassiveId::FireInHand,
                     .desc = "Carry fire in your hands: strong light at night, but you are easy to see"}},
    {Element::Fire, {.name = "Heat Draw", .kind = K::IcePath, .sub = S::Fire, .radius = 220, .cast_ms = 300, .cd_ms = 25'000,
                     .dur_ms = 0, .desc = "Draw the heat out of lava (→ stone ground) and steam (→ water on the ground; those inside get wet) around you; +20 fuel",
                     .env_bend = true}},
    {Element::Fire, {.name = "Sky Lantern", .kind = K::Lantern, .sub = S::Fire, .range = 900, .speed = 700,
                     .radius = 64, .cast_ms = 200, .cd_ms = 60'000, .cost = 30, .light = 640, .light_ms = 20'000,
                     .desc = "Hanging flame, lights 20 cells for 20 s"}},
    {Element::Fire, {.name = "Heat Sense", .kind = K::Passive, .sub = S::Fire, .passive = PassiveId::HeatSense,
                     .desc = "Team sees heat sources as waves"}},
    {Element::Fire, {.name = "Lightning Bending", .kind = K::Bolt, .sub = S::Lightning, .dmg = 120, .dmg_rank = 40,
                     .ep = 50, .range = 1'300, .width = 50, .speed = 3'200, .cast_ms = 600, .cd_ms = 35'000,
                     .cost = 30, .pierce = true, .desc = "Long lightning bolt"}},
    {Element::Fire, {.name = "Lightning Redirection", .kind = K::Redirect, .sub = S::Lightning, .cast_ms = 0,
                     .cd_ms = 30'000, .dur_ms = 700,
                     .desc = "0.7 s window: enemy lightning that hits you flies on to where your cursor was (caught: 30 s cooldown; missed: 1 s)",
                     .turns_caster = false}},
    {Element::Earth, {.name = "Earthshape", .kind = K::Wall, .sub = S::Earth, .range = 700, .radius = 120, .cast_ms = 500,
                      .cd_ms = 30'000, .dur_ms = 20'000, .desc = "Raise a rock outcrop for 20 s — bends the map", .env_bend = true}},
    {Element::Earth, {.name = "Lantern", .kind = K::Passive, .sub = S::Physical, .passive = PassiveId::Lantern,
                      .desc = "Carry a lantern: light around you at night — enemies see it too"}},
    {Element::Air, {.name = "Sky Ascension (rare)", .kind = K::Flight, .sub = S::Air, .range = 900, .cast_ms = 300, .cd_ms = 90'000,
                    .dur_ms = 8'000, .cc_val = 10,
                    .desc = "True flight over everything; the farther you aim, the higher you fly (40-200)",
                    .reach_height = 200}},
    {Element::Air, {.name = "Lantern", .kind = K::Passive, .sub = S::Physical, .passive = PassiveId::Lantern,
                    .desc = "Carry a lantern: light around you at night — enemies see it too"}},
    // non-benders
    {Element::None, {.name = "Grapple Hook", .kind = K::Dash, .range = 600, .width = 60, .speed = 1'800, .cast_ms = 100,
                     .cd_ms = 30'000, .desc = "Pull yourself forward"}},
    {Element::None, {.name = "Lantern", .kind = K::Passive, .sub = S::Physical, .passive = PassiveId::Lantern,
                     .desc = "Carry a lantern: light around you at night — enemies see it too"}},
    {Element::None, {.name = "Smoke Pellet", .kind = K::Field, .range = 500, .radius = 200, .cast_ms = 0,
                     .cd_ms = 35'000, .dur_ms = 3'000, .cc = C::Blind, .cc_ms = 600, .cc_val = 60,
                     .desc = "Small smoke cloud"}},
    // [U-264] elemental magic stances for non-benders (Claude idea): 10 s of magic → sky events boost them too
    {Element::None, {.name = "Ember Stance", .kind = K::MagicStance, .sub = S::Fire, .cast_ms = 0, .cd_ms = 60'000, .dur_ms = 10'000,
                     .desc = "10 s: your skills and autoattacks become fire magic"}},
    {Element::None, {.name = "Tide Stance", .kind = K::MagicStance, .sub = S::Water, .cast_ms = 0, .cd_ms = 60'000, .dur_ms = 10'000,
                     .desc = "10 s: your skills and autoattacks become water magic"}},
    {Element::None, {.name = "Stone Stance", .kind = K::MagicStance, .sub = S::Earth, .cast_ms = 0, .cd_ms = 60'000, .dur_ms = 10'000,
                     .desc = "10 s: your skills and autoattacks become earth magic"}},
    {Element::None, {.name = "Gale Stance", .kind = K::MagicStance, .sub = S::Air, .cast_ms = 0, .cd_ms = 60'000, .dur_ms = 10'000,
                     .desc = "10 s: your skills and autoattacks become air magic"}},
    // [U-288] metalbending wall (earth; appended at the end so saved picks keep their numbers)
    {Element::Earth, {.name = "Metal Wall", .kind = K::Wall, .sub = S::Metal, .range = 700, .width = 320, .cast_ms = 300,
                      .cd_ms = 30'000, .dur_ms = 4'000,
                      .desc = "Metalbending: one small, very strong piece (600 HP); lightning bends towards it"}},
    // [U-398] move water on the ground (appended at the end)
    {Element::Water, {.name = "Draw Stream", .kind = K::MoveWater, .sub = S::Water, .range = 800, .radius = 96, .cast_ms = 350,
                      .cd_ms = 12'000, .cost = 40, .dur_ms = 15'000,
                      .desc = "Pick water (river, sea, puddle, ice), then a place: the water flows there as a puddle source for 15 s. "
                              "Without a source it uses 40 carried water"}},
    // [U-402] mouse-controlled skills (appended at the end)
    {Element::Earth, {.name = "Drawn Wall", .kind = K::Wall, .sub = S::Earth, .range = 700, .width = 500, .cast_ms = 0, .cd_ms = 24'000,
                      .dur_ms = 4'000, .desc = "Hold the key and draw with the mouse: up to 5 wall pieces follow your line, raised when you let go",
                      .wall_level = 1, .control = 2}},
    {Element::Water, {.name = "Guided Stream", .kind = K::Bolt, .sub = S::Water, .dmg = 80, .dmg_rank = 40, .ep = 55, .range = 1'300,
                      .width = 80, .speed = 900, .cast_ms = 200, .cd_ms = 11'000, .cost = 50, .cc = C::Slow, .cc_ms = 1'000, .cc_val = 30,
                      .move = CastMove::Free, .desc = "A stream that follows your cursor while you hold the key (you can walk meanwhile)",
                      .control = 1}},
    // [U-513] mud: the one resource both water and earth benders can use
    {Element::Water, {.name = "Mud Sling", .kind = K::Bolt, .sub = S::Mud, .dmg = 90, .dmg_rank = 35, .ep = 45, .range = 850, .width = 100, .speed = 1'200, .cast_ms = 250,
                      .cd_ms = 16'000, .cost = 40, .cc = C::Slow, .cc_ms = 1'500, .cc_val = 35, .desc = "Needs mud or shallow water close by: throws mud, slows", .needs = kNeedMud}},
    {Element::Earth, {.name = "Mud Hurl", .kind = K::Bolt, .sub = S::Mud, .dmg = 90, .dmg_rank = 35, .ep = 45, .range = 850, .width = 100, .speed = 1'200, .cast_ms = 250,
                      .cd_ms = 16'000, .cost = 40, .cc = C::Slow, .cc_ms = 1'500, .cc_val = 35, .desc = "Needs mud or shallow water close by: throws mud, slows", .needs = kNeedMud}},
    // [U-50] under the ground, [U-49] an ice pillar
    {Element::Earth, {.name = "Burrow", .kind = K::Dash, .sub = S::Earth, .range = 550, .width = 80, .speed = 900, .cast_ms = 150, .cd_ms = 22'000, .cost = 40,
                      .desc = "Travel under the ground: cannot be seen or hit on the way, passes walls", .needs = kNeedEarth, .burrow = true}},
    {Element::Earth, {.name = "Sinkhole", .kind = K::Pillar, .sub = S::Earth, .range = 650, .radius = 130, .cast_ms = 300, .cd_ms = 24'000, .cost = 45, .dur_ms = 3'000,
                      .desc = "The ground sinks: the middle is too deep to walk out of without a mobility skill", .dent = 2}},
    // [U-566] from the video: both arms sweep, a wide wall of wind and dust pushes a whole line back
    {Element::Air, {.name = "Gale Wall", .kind = K::Wave, .sub = S::Air, .dmg = 60, .dmg_rank = 30, .ep = 30, .range = 700, .width = 720, .speed = 950, .cast_ms = 350,
                    .cd_ms = 18'000, .cost = 60, .knock = 380, .pierce = true, .desc = "Sweep both arms: a wide wall of wind and dust pushes everyone in a line back", .env_bend = true}},
    // [U-561] from the video: the ground twists round like a millstone
    {Element::Earth, {.name = "Ground Twist", .kind = K::Field, .sub = S::Earth, .dmg = 18, .dmg_rank = 7, .ep = 10, .range = 650, .radius = 230, .cast_ms = 350, .cd_ms = 20'000, .cost = 50,
                      .dur_ms = 3'000, .tick_ms = 500, .cc = C::Slow, .cc_ms = 600, .cc_val = 20,
                      .desc = "The ground turns like a millstone: enemies on it are carried round and drawn to the middle", .twist = 75, .twist_in = 45}},
    // [U-556] from the video: glide on your own ice, a ring at the feet, crystals, a burst of foam
    {Element::Water, {.name = "Ice Surf", .kind = K::IcePath, .sub = S::Ice, .radius = 90, .cast_ms = 0, .cd_ms = 18'000, .cost = 30, .dur_ms = 5'000,
                      .desc = "Glide on a road of ice you make as you go: faster, you slide when you stop; others slide on it too; it crosses water", .surf = true}},
    {Element::Water, {.name = "Tide Ring", .kind = K::Field, .sub = S::Water, .dmg = 22, .dmg_rank = 8, .ep = 12, .radius = 150, .cast_ms = 150, .cd_ms = 16'000, .cost = 40, .dur_ms = 4'000, .tick_ms = 500,
                      .cc = C::Slow, .cc_ms = 700, .cc_val = 25, .desc = "A ring of water spins around you and goes with you", .geo = Geo::Ring, .inner = 90, .follow = true}},
    {Element::Water, {.name = "Glacier Burst", .kind = K::Burst, .sub = S::Ice, .dmg = 150, .dmg_rank = 45, .ep = 70, .range = 700, .radius = 130, .cast_ms = 300, .cd_ms = 14'000, .cost = 50, .delay_ms = 300,
                      .cc = C::Airborne, .cc_ms = 500, .desc = "Crystals of ice burst out of the ground and throw up who stands there"}},
    {Element::Water, {.name = "Foam Burst", .kind = K::Burst, .sub = S::Water, .dmg = 120, .dmg_rank = 35, .ep = 55, .range = 650, .radius = 190, .cast_ms = 250, .cd_ms = 11'000, .cost = 40, .delay_ms = 250,
                      .knock = 260, .desc = "Water bursts into white foam and throws everyone outward"}},
    {Element::Water, {.name = "Ice Pillar", .kind = K::Pillar, .sub = S::Ice, .range = 600, .radius = 110, .cast_ms = 250, .cd_ms = 20'000, .cost = 40, .dur_ms = 4'000,
                      .desc = "Only on glacier or ice: raises the ground under the target", .needs = kNeedIce}},
    // [U-524] arms of water, cables, pins
    {Element::Water, {.name = "Ice Grapple", .kind = K::Bolt, .sub = S::Ice, .range = 800, .width = 50, .speed = 2'200, .cast_ms = 100, .cd_ms = 16'000, .cost = 30,
                      .desc = "A line of ice: it catches a wall or a unit and pulls you there", .grapple = 1}},
    {Element::Water, {.name = "Water Arms", .kind = K::Bolt, .sub = S::Water, .dmg = 60, .dmg_rank = 30, .ep = 35, .range = 750, .width = 90, .speed = 1'800, .cd_ms = 18'000, .cost = 40,
                      .desc = "Arms of water catch a unit and pull it to you", .grapple = 2}},
    {Element::Water, {.name = "Ice Pin", .kind = K::Bolt, .sub = S::Ice, .dmg = 70, .dmg_rank = 30, .ep = 40, .range = 750, .width = 100, .speed = 1'500, .cd_ms = 20'000, .cost = 40, .cc = C::Frozen,
                      .desc = "Throws the target into a wall close by and freezes it there (no wall, no pin)", .pin_range = 300, .wall_cc_ms = 1'300}},
    {Element::Earth, {.name = "Metal Cable", .kind = K::Bolt, .sub = S::Metal, .range = 900, .width = 40, .speed = 2'400, .cast_ms = 100, .cd_ms = 16'000, .cost = 30,
                      .desc = "A metal cable: it catches a wall or a unit and pulls you there", .grapple = 1}},
    {Element::Earth, {.name = "Stone Pin", .kind = K::Bolt, .sub = S::Earth, .dmg = 80, .dmg_rank = 30, .ep = 40, .range = 800, .width = 110, .speed = 1'500, .cd_ms = 20'000, .cost = 40, .cc = C::Stun,
                      .desc = "Throws the target into a wall close by and holds it there (no wall, no pin)", .pin_range = 300, .wall_cc_ms = 1'400}},
    // ---- [fin-bending] [U-76..U-79][U-247] (appended at the end: saved picks keep their numbers)
    // earth [U-76]: iron armour (metalbending first), a water-style and an air-style skill
    {Element::Earth, {.name = "Iron Armour", .kind = K::Shield, .sub = S::MetalArmor, .dmg = 220, .dmg_rank = 60, .ep = 45, .cast_ms = 300,
                      .cd_ms = 45'000, .dur_ms = 5'000, .size_bonus = 1'000,
                      .desc = "Needs a metalbending special first (or a metalbender): a very strong iron shield, +10 % model size; lightning hits you +25 % while it holds. "
                              "While picked: +0.10 elemental strength",
                      .learned = {{{StatKey::ElementalStrength, 10}}}},
     true},
    {Element::Earth, {.name = "Earth Tide", .kind = K::Wave, .sub = S::Earth, .dmg = 70, .dmg_rank = 30, .ep = 40, .range = 700, .width = 240,
                      .speed = 800, .cast_ms = 300, .cd_ms = 14'000, .cc = C::Slow, .cc_ms = 1'200, .cc_val = 30, .knock = 140, .pierce = true,
                      .desc = "Water-style earthbending: the ground rolls forward like a wave, carries enemies along and slows them", .source_first = 0}},
    {Element::Earth, {.name = "Dust Sweep", .kind = K::Cone, .sub = S::Earth, .dmg = 50, .dmg_rank = 20, .ep = 30, .range = 420, .width = 300,
                      .cast_ms = 100, .cd_ms = 6'000, .knock = 220,
                      .desc = "Air-style earthbending: a light, quick sweep of dust and pebbles pushes enemies away; short cooldown"}},
    // air [U-77]: a fire-style skill and a sharper hearing
    {Element::Air, {.name = "Air Jab", .kind = K::Bolt, .sub = S::Air, .dmg = 70, .dmg_rank = 30, .ep = 40, .range = 750, .width = 70, .speed = 2'400,
                    .cast_ms = 100, .cd_ms = 9'000, .casts = 2, .recast_ms = 1'500,
                    .desc = "Fire-style airbending: two sharp, straight punches of hard air (recast once within 1.5 s)"}},
    {Element::Air, {.name = "Keen Hearing", .kind = K::Passive, .sub = S::Air, .passive = PassiveId::KeenHearing,
                    .desc = "Always on: you hear footsteps and fights outside vision twice as far (sound waves for your team)"}},
    // water [U-78]: an earth-style skill, nature bending, energy bending
    {Element::Water, {.name = "Ice Stomp", .kind = K::Burst, .sub = S::Ice, .dmg = 70, .dmg_rank = 30, .ep = 40, .radius = 220, .cast_ms = 300,
                      .cd_ms = 16'000, .cost = 40, .delay_ms = 150, .cc = C::IceRoot, .cc_ms = 1'000,
                      .desc = "Earth-style waterbending: stamp the ground and the water at the feet of the enemies around you freezes (ice root)"}},
    {Element::Water, {.name = "Nature Bending", .kind = K::Burst, .sub = S::Wood, .dmg = 60, .dmg_rank = 30, .ep = 40, .range = 750, .radius = 170,
                      .cast_ms = 300, .cd_ms = 18'000, .cost = 40, .delay_ms = 500, .cc = C::PlantRoot, .cc_ms = 1'400,
                      .desc = "Bend the water in the plants: roots and vines burst up at a point and hold enemies (plant root); needs a tree close by",
                      .needs = kNeedTree, .needs_range = 500}},
    {Element::Water, {.name = "Energy Bending", .kind = K::Burst, .range = 300, .radius = 70, .cast_ms = 800, .cd_ms = 60'000,
                      .cc = C::Mute, .cc_ms = 3'000, .targeted = true,
                      .desc = "Energy bending, not magic: touch an enemy close by and block all of its bending for 3 s (chi block); long cooldown. "
                              "It takes no water from around you: it changes the state of the energy in the body. Cast by an Avatar it also gives the allies "
                              "near it back the bending they lost",
                      .restore_bending = true}},  // [avl-b2] [U-719] E2
    // fire [U-79]: a water-style and an air-style skill
    {Element::Fire, {.name = "Flowing Flame", .kind = K::Bolt, .sub = S::Fire, .dmg = 80, .dmg_rank = 35, .ep = 50, .range = 1'100, .width = 80,
                     .speed = 900, .cast_ms = 200, .cd_ms = 12'000, .cost = 30, .move = CastMove::Free,
                     .desc = "Water-style firebending: a stream of fire that flows after your cursor while you hold the key (you can walk meanwhile)",
                     .control = 1}},
    {Element::Fire, {.name = "Flame Spin", .kind = K::Cone, .sub = S::Fire, .dmg = 75, .dmg_rank = 30, .ep = 40, .range = 260, .width = 360,
                     .cast_ms = 150, .cd_ms = 9'000, .cost = 20, .knock = 180,
                     .desc = "Air-style firebending: a spinning kick throws a ring of fire round you and pushes enemies away", .melee = true}},
    // air [U-247]: snow bending
    {Element::Air, {.name = "Snow Gust", .kind = K::Burst, .sub = S::Air, .dmg = 40, .dmg_rank = 15, .ep = 25, .range = 800, .radius = 200,
                    .cast_ms = 250, .cd_ms = 16'000, .dur_ms = 4'000, .delay_ms = 300, .cc = C::Blind, .cc_ms = 1'200, .cc_val = 30,
                    .desc = "Snow bending: takes a snow cloud, or the snow of glacier and ice, near you and throws it at a point: a snow cloud for 4 s "
                            "(it blocks sight) and a weak blind (30 %); needs snow close by",
                    .env_bend = true, .needs_range = 400, .snow_bend = true}},
    // [fin-world] [U-686] water drawn with the mouse at a changeable speed (up to a cap)
    {Element::Water, {.name = "Water Ribbon", .kind = K::Bolt, .sub = S::Water, .dmg = 85, .dmg_rank = 40, .ep = 55, .range = 1'800, .width = 90,
                      .speed = 1'000, .cast_ms = 150, .cd_ms = 12'000, .cost = 50, .cc = C::Slow, .cc_ms = 1'000, .cc_val = 30,
                      .pierce = true, .move = CastMove::Free,
                      .desc = "Hold the key: a ribbon of water follows your mouse as fast as you move it (at most 1 200 a second) and waits where the "
                              "mouse rests, for up to 3 s; then it flies on by itself",
                      .control = 1, .draw_speed = 2, .draw_cap = 1'200, .draw_ms = 3'000}},
};

}  // namespace em::data
