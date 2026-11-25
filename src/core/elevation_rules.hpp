#pragma once
// [U-696] ELEVATION SYSTEMS, one picked per map: what the height of the ground (Cell::effective_elevation, levels −2 … 6, raised
// rocks and dents included) does in a match. Picked by the map (MapRules::elevation; map file keys "elevation" and
// "elevation_era"; the map maker: Rules on this map), a game version can change it (map.<id>.elevation = dota).
// Research with the sources: docs/elevation-systems.md.
// The same in EVERY system: walking (a step of 1 level is walked, 2 or more is a cliff: Grid::passable, collision.cpp), the 3D
// terrain, flying over cliffs, walls / trees / bushes / clouds, what air / water lifts do ([U-191] melee never reaches them).
//  - Elemental (the default = the game before U-696): a ray of sight stops at the first cell higher than the viewer's cell (that
//    cell itself is seen); trees and walls stop every ray; melee autoattacks and ground skills reach only 1 level above the ground
//    they start from (World::ground_height, [U-216]); no misses from heights.
//  - League-like: the heights are only a look: sight, hits and skills ignore them.
//  - Dota-like: ground vision never sees higher ground (not even its edge); trees stop only viewers on their level or one level
//    above; flying units have flying vision (heights, trees and painted vision blockers do not stop it); heights never limit the
//    reach; ranged autoattacks at a target on higher ground miss 25 % (UphillEra: how, by patch).
//  - Smite-like: no height rule of its own (a 3D game): plain line of sight over the heights (eyes kEyeHeight above the ground, a
//    cell is seen when kSeenHeight above it is in sight), so a cliff hides what is behind it both ways; a skill projectile that
//    meets a cliff (the ground 2+ levels above the cell it comes from) stops as at a wall; heights never limit the reach.
#include <cstdint>
#include <iterator>
#include <string_view>

namespace em {

enum class ElevSystem : std::uint8_t { Elemental, League, Dota, Smite, Count };
inline constexpr const char* kElevKeys[] = {"elemental", "league", "dota", "smite"};
inline constexpr const char* kElevTitles[] = {"Elemental-Moba", "League-like", "Dota-like", "Smite-like"};
static_assert(std::size(kElevKeys) == std::size_t(ElevSystem::Count) && std::size(kElevTitles) == std::size_t(ElevSystem::Count));

// Dota-like: the uphill miss chance by patch [Liquipedia Evasion + its changelog; dota2.com patch notes 7.22e, 7.41]. Always ranged
// autoattacks only (never melee), the attacker on a lower level than the target (any difference, seen or not), True Strike
// cancels it, it is rolled apart from the evasion (they stack diminishingly).
enum class UphillEra : std::uint8_t { DotaEra, Now, E722e, E706, E687, Classic, Off, Count };
struct UphillEraInfo {
    const char* key;
    const char* title;
    bool on, prd, at_launch, flying_miss;  // pseudo-random; rolled when the attack leaves (else when the projectile arrives); flying attackers miss too
};
inline constexpr UphillEraInfo kUphillEras[] = {
    {"dota_era", "Uphill misses: as the Dota-like era (rule dota.era)", true, false, false, false},  // (resolved: uphill_era_of)
    {"7.41", "Uphill misses: 7.41 on (pseudo-random, flying attackers too)", true, true, false, true},
    {"7.22e", "Uphill misses: 7.22e - 7.40 (pseudo-random, not flying attackers)", true, true, false, false},
    {"7.06", "Uphill misses: 7.06 - 7.22d (random, not flying attackers)", true, false, false, false},
    {"6.87", "Uphill misses: 6.87 - 7.05 (random, when the shot arrives)", true, false, false, true},
    {"classic", "Uphill misses: before 6.87 (random, when the shot leaves)", true, false, true, true},
    {"off", "Uphill misses: off", false, false, false, false},
};
static_assert(std::size(kUphillEras) == std::size_t(UphillEra::Count));
inline constexpr std::int32_t kUphillMissPct = 25;  // [Liquipedia Evasion: "uphill miss chance"]
inline constexpr std::int32_t kUphillPrdC = 847;    // the pseudo-random constant of 25 % in 1 / 10 000 (C = 0.0847) [Liquipedia PRD]
// the uphill era of a Dota-like era (rule dota.era: 0 = now, else the patch × 100: 688, 707 …)
[[nodiscard]] constexpr UphillEra uphill_era_of(std::int32_t dota_era) {
    if (dota_era == 0 || dota_era >= 741) return UphillEra::Now;
    if (dota_era >= 723) return UphillEra::E722e;
    if (dota_era >= 706) return UphillEra::E706;
    return dota_era >= 687 ? UphillEra::E687 : UphillEra::Classic;
}

struct ElevRules {
    ElevSystem system = ElevSystem::Elemental;
    UphillEra uphill = UphillEra::DotaEra;  // only for Dota-like
    bool operator==(const ElevRules&) const = default;
};

// [U-216] heights in game units: one ground level, and what lifts a unit above its ground
inline constexpr std::int32_t kLevelHeight = 40, kAirborneHeight = 60, kWaterRideHeight = 80, kFlyingHeight = 120;
// Smite-like line of sight: the eyes above the ground, the part of a cell that has to be in sight
inline constexpr std::int32_t kEyeHeight = 60, kSeenHeight = 40;

// a map file / version value: the key or its number. false = unknown
[[nodiscard]] constexpr bool parse_elevation(std::string_view v, ElevSystem& out) {
    for (std::size_t i = 0; i < std::size(kElevKeys); ++i)
        if (v == kElevKeys[i] || (v.size() == 1 && v[0] == char('0' + i))) return (out = ElevSystem(i)), true;
    return false;
}
[[nodiscard]] constexpr bool parse_uphill_era(std::string_view v, UphillEra& out) {
    for (std::size_t i = 0; i < std::size(kUphillEras); ++i)
        if (v == kUphillEras[i].key || (v.size() == 1 && v[0] == char('0' + i))) return (out = UphillEra(i)), true;
    return false;
}
static_assert([] { ElevSystem s{}; UphillEra e{}; return parse_elevation("dota", s) && s == ElevSystem::Dota && parse_uphill_era("7.06", e) && e == UphillEra::E706 && !parse_elevation("x", s); }());

}  // namespace em
