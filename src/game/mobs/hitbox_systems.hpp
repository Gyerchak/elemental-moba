#pragma once
// [U-712] HITBOX SYSTEMS — the shape every unit has, picked by the setup: the game key `hitbox.system` (match/pipeline.hpp; any level:
// version, map, mode, the server's rules, a patch). "auto" (the default) = the lobby's rule set: League-like → league, Dota-like → dota,
// Smite-like → smite, anything else → core. The systems are the ones of the stat systems (StatSystem, champions/stat_systems.hpp).
//   core    Elemental-Moba: the custom bodies (core/hitbox.hpp: shoulders, belly, butt … moving with the walk) × the size rules ([U-629])
//   league  League-like: a perfect circle for hits and ranges (the gameplay radius) and a smaller one for walking and blocking (the
//           pathing radius); unit-targeted skills measure their range centre to centre, autoattacks edge to edge
//   dota    Dota-like: a circle for hits and ranges (the bound radius) and one for walking and blocking (the collision size, "hull");
//           an autoattack that has started is kept up to 250 beyond its range (the attack range buffer)
//   smite   Smite-like: one circle for both (Smite publishes no sizes: our estimates, see the research)
// A circle is a body of one part (BodyDef): the same hit tests, ranges, collision and drawing as every other body. Only the resolver
// (World::apply_hitbox_system, at World::spawn_unit) picks the bodies; nothing else knows the systems.
// SIZES: the circles are in game units (our map is League's scale: 16 384 units, melee range 125, ranged ~550), so the size rules of
// [U-629] (champions × 3 …) and a champion's own hitbox size do NOT apply to them (they would make a champion 195 wide); the pictures keep
// their sizes. League-like circles grow and shrink with a champion's size changes (items, effects: "size modifiers change the gameplay
// radius"); Dota-like and Smite-like ones never do (the hull is fixed; "skins never change the collision area"). The practice tool's
// hitbox key works in every system.
// Sources, numbers and our estimates: research/hitbox-systems.md.
#include <array>
#include <cstdint>
#include <functional>

#include "core/hitbox.hpp"

namespace em {

// the kind of body a unit has in the circle systems (World::body_class)
enum class BodyClass : std::uint8_t {
    Champion, BigChampion,                                   // big = a broad or a beast body (League's 80 tier)
    MeleeMinion, RangedMinion, SiegeMinion, SuperMinion,
    SmallMonster, MediumMonster, GreatMonster, EpicMonster,  // by MonsterSize (mobs/monsters.hpp)
    Boss,                                                    // the epic boss (UnitKind::Boss: Baron-like, Roshan-like)
    Turret, Inhibitor, Nexus,
    Count
};
inline constexpr const char* kBodyClassTitles[] = {"Champion", "Big champion", "Melee Minion", "Ranged Minion", "Siege Minion", "Super Minion",
                                                   "Small monster", "Medium monster", "Great monster", "Epic monster", "Boss",
                                                   "Turret", "Inhibitor", "Nation Shrine"};
static_assert(std::size(kBodyClassTitles) == std::size_t(BodyClass::Count));

// what each system calls its two circles
inline constexpr const char* kHitboxSystemTitles[] = {"Elemental-Moba: own body shapes", "League-like: circles (gameplay radius)",
                                                      "Dota-like: circles (bound radius, collision size)", "Smite-like: circles (estimated)"};

struct CircleSize {
    std::int16_t hit = 0;   // hits, ranges, vision in bushes, drawing
    std::int16_t move = 0;  // walking: terrain, other units, structures
};
// game units at 100 %; rows: league, dota, smite (StatSystem 1 … 3). L = League wiki / Riot's data (CommunityDragon), D = Liquipedia /
// npc_units.txt, ~ = our estimate (research/hitbox-systems.md)
inline constexpr std::size_t kCircleSystems = 3;
inline constexpr std::array<std::array<CircleSize, std::size_t(BodyClass::Count)>, kCircleSystems> kCircleSizes{{
    // League-like: gameplay radius / pathing radius
    {{{65, 35},     // champion: 65 (most), pathing 35 [L]
      {80, 50},     // big champion: 80 (Alistar, Braum, Sejuani), pathing 50 [L]
      {48, 36},     // melee minion 48 / 35.7 [L]
      {48, 36},     // caster minion 48 / 35.7 [L]
      {65, 56},     // siege minion 65 / 55.7 [L]
      {65, 56},     // super minion 65 / 55.5 [L]
      {50, 30},     // small camp monster (small wolf, raptor, krug) 50 [L], pathing ~30
      {80, 40},     // medium (Greater Murk Wolf 80, Crimson Raptor 75) [L], pathing ~40 (Gromp's 40 [L])
      {125, 45},    // great (Blue Sentinel 131 / 30, Red Brambleback 120 / 60) [L]: their mean
      {125, 60},    // epic (Drakes, Elder 125 [L]); pathing ~60 (the data's 1 lets units walk inside it)
      {105, 60},    // boss (Baron Nashor 105 [L]); pathing ~60 (the data's 0: the pit holds it)
      {88, 125},    // turret 88.4 / 125 [L]
      {214, 214},   // inhibitor: pathing 213.75 [L]; no gameplay radius is published: the same
      {304, 304}}}, // nexus: pathing 304 [L]; the same
    // Dota-like: bound radius / collision size
    {{{24, 27},     // hero 24 / 27 [D]
      {24, 27},     // (every hero has the hero hull; only six small ones are 8 / 18)
      {16, 36},     // melee creep 16 / 36 [D]
      {8, 18},      // ranged creep 8 / 18 [D]
      {16, 40},     // siege creep 16 / 40 [D]
      {16, 36},     // super / mega melee creep 16 / 36 [D]
      {24, 27},     // every neutral creep has the hero hull [D]
      {24, 27},
      {24, 27},
      {24, 27},     // (ancients too)
      {24, 27},     // Roshan 24 / 27 [D]
      {144, 144},   // tower 144 / 144 [D]
      {144, 160},   // barracks 144 / 160 [D]
      {299, 315}}}, // the Ancient 298.73 / 314.73 (Radiant; Dire 373.96 / 389.96) [D]
    // Smite-like: one circle (~ all estimates: Smite 2's ranged basic is 8.8 m long ≈ our 550 → 62.5 units a metre)
    {{{45, 45},     // god ~0.7 m; one size for every god ("ranged gods have the same width basics", skins keep the hitbox)
      {45, 45},     // (no bigger tier for broad gods: none is documented)
      {28, 28},     // melee minion ~0.45 m
      {28, 28},     // archer minion
      {56, 56},     // brute ~0.9 m
      {56, 56},     // champion minion
      {40, 40},     // small camp monster
      {50, 50},     // medium (harpies, buff camps' guards)
      {75, 75},     // great (the buff camps)
      {150, 150},   // epic (Gold Fury)
      {175, 175},   // boss (Fire Giant)
      {110, 110},   // tower
      {150, 150},   // phoenix
      {160, 160}}}, // titan
}};

// [U-724] the lane minions' attack ranges with these circles (edge to edge; melee, ranged, siege, super): ours (40, 470, 300, 50) were
// made for our bodies — with League's 48-wide circles a melee minion at 40 rarely reached past the first row, and stood out of reach.
// League: the minion pages of wiki.leagueoflegends.com; Dota: npc_units.txt AttackRange; Smite: none published (~ our estimate: a melee
// minion shorter than a melee god's 1.92 m ≈ 120, archers shorter than a ranged god, champion minions a little longer; our siege minion
// is a cannon, which Smite has not: it keeps ours)
inline constexpr std::array<std::array<std::int32_t, 4>, kCircleSystems> kMinionRanges{{
    {110, 550, 300, 170},  // League-like [L]
    {100, 500, 690, 100},  // Dota-like [D]
    {100, 450, 300, 150},  // Smite-like ~
}};

// one body of one circle for each system, class and use (hit, move): their addresses are the bodies (World::body_by_index sends them
// as 7 + index, after the standard bodies)
inline constexpr std::size_t kCircleBodyCount = kCircleSystems * std::size_t(BodyClass::Count) * 2;
inline constexpr std::array<BodyDef, kCircleBodyCount> kCircleBodies = [] {
    std::array<BodyDef, kCircleBodyCount> a{};
    for (std::size_t s = 0; s < kCircleSystems; ++s)
        for (std::size_t c = 0; c < std::size_t(BodyClass::Count); ++c)
            for (std::size_t m = 0; m < 2; ++m) {
                BodyDef& b = a[(s * std::size_t(BodyClass::Count) + c) * 2 + m];
                b.parts[0] = BodyPart{0, 0, m ? kCircleSizes[s][c].move : kCircleSizes[s][c].hit, 0};
                b.n = 1;
            }
    return a;
}();
// system 1 … 3 (StatSystem League, Dota, Smite)
[[nodiscard]] constexpr const BodyDef* circle_body(int system, BodyClass c, bool move) {
    return &kCircleBodies[(std::size_t(system - 1) * std::size_t(BodyClass::Count) + std::size_t(c)) * 2 + (move ? 1 : 0)];
}
// the system of a body: 0 = not a circle body (Elemental-Moba's own shapes), else 1 … 3
[[nodiscard]] inline int circle_system_of(const BodyDef* b) {
    if (std::less<const BodyDef*>{}(b, kCircleBodies.data()) || !std::less<const BodyDef*>{}(b, kCircleBodies.data() + kCircleBodyCount)) return 0;
    return int(std::size_t(b - kCircleBodies.data()) / (std::size_t(BodyClass::Count) * 2)) + 1;
}

// a champion's class: League's 80 tier for a broad or a beast body, or an own drawn one at least as wide as the broad body
[[nodiscard]] inline BodyClass champion_body_class(const BodyDef* b) {
    const bool own = b != &kHumanoidBody && b != &kSlimBody && b != &kBroadBody && b != &kBeastBody && b != &kMinionBody;
    const bool big = b == &kBroadBody || b == &kBeastBody || (own && body_reach(*b, 100) >= body_reach(kBroadBody, 100));
    return big ? BodyClass::BigChampion : BodyClass::Champion;
}

static_assert(circle_body(1, BodyClass::Champion, false)->parts[0].r == 65 && circle_body(1, BodyClass::Champion, true)->parts[0].r == 35);
static_assert(circle_body(2, BodyClass::MeleeMinion, true)->parts[0].r == 36 && circle_body(3, BodyClass::Nexus, false)->parts[0].r == 160);
static_assert(circle_body(1, BodyClass::Turret, false)->n == 1 && circle_body(1, BodyClass::Turret, false)->parts[0].fwd == 0);  // one centred circle

}  // namespace em
