#pragma once
// [U-698] STAT SYSTEMS — the readable table (docs/stat-systems.md; `./build/dump_content --stat-systems` prints every champion).
//
// Every champion (built-in and every .champ) has its base stats in EACH section's stat system: our own (Elemental-Moba), League-like,
// Dota-like and Smite-like, so it can be ported to another game's rules at once. Where nobody wrote a number by hand, the
// CONVERSION below makes it from the champion's own numbers; hand-written numbers are kept (kHandStats here, `<system>.<key>` lines in
// a .champ: "dota.strength = 24", "smite.hp = 690").
//
// WHICH SYSTEMS ARE ACTIVE: the game key `stats.system` (match/pipeline.hpp: any level — version, mode, rules, a patch). "auto" (the
// default) = the lobby's systems (rule set): League-like → league, Dota-like → dota, Smite-like → smite, anything else → core. A
// system counts only while its section is allowed (the Dota-like attributes do nothing without the Dota section).
//
// MIXING: every stat TYPE stores a priority: 0 = the original stat (ours), then 1, 2, 3 for the other systems, ordered by how alike
// their stat is (the same formula, the same scaling, the same damage types, the same crowd control). With several systems on, each
// type takes the system with the LOWEST number among those on. So with ours among them the original stats are used — systems mixed
// with ours keep the original numbers. A system without that stat ("—", 255) is never picked for it. The attributes go with the
// health: they come from the Dota-like system only when the health does (else the champion's own written attributes, as always).
#include <array>
#include <climits>
#include <cstdint>
#include <string_view>

namespace em {

enum class StatSystem : std::uint8_t { Core, League, Dota, Smite, Count };
inline constexpr const char* kStatSystemKeys[] = {"core", "league", "dota", "smite"};
inline constexpr const char* kStatSystemTitles[] = {"Elemental-Moba (our own)", "League-like", "Dota-like", "Smite-like"};

// ---- the numbers of a profile: the keys of the .champ lines "<system>.<key> = value" and of kHandStats (units as the .champ base keys:
// hp 580, attack_speed 65 = 0.65 a second, attack_speed_per_level 2 = +2 % a level, attributes in points: 2.8 = 2.8)
enum class PK : std::uint8_t {
    Hp, HpLvl, Attack, AttackLvl, EpLvl, Def, DefLvl, Edef, EdefLvl, As, AsLvl, Ms, Range,
    Primary, Str, Agi, Int, StrLvl, AgiLvl, IntLvl,
    TurnRate,  // [U-715] read by the turn system (turn.system), not by the stat mixing: core 4 = turns a second, dota 0.6 = radians a 0.03 s
    Count
};
inline constexpr const char* kProfileKeys[] = {
    "hp", "hp_per_level", "attack", "attack_per_level", "ep_per_level", "defence", "defence_per_level", "elemental_defence",
    "elemental_defence_per_level", "attack_speed", "attack_speed_per_level", "move_speed", "attack_range",
    "primary", "strength", "agility", "intelligence", "strength_per_level", "agility_per_level", "intelligence_per_level", "turn_rate"};
static_assert(std::size(kProfileKeys) == std::size_t(PK::Count));
// how a written number becomes the stored one (stored like ChampionDef: hundredths; attack speed × 100; range and primary plain)
inline constexpr std::int32_t kProfileScale[] = {100, 100, 100, 100, 100, 100, 100, 100, 100, 1, 100, 100, 1, 1, 100, 100, 100, 100, 100, 100, 100};
static_assert(std::size(kProfileScale) == std::size_t(PK::Count));
inline constexpr std::int32_t kProfileUnset = INT32_MIN;
using ProfileValues = std::array<std::int32_t, std::size_t(PK::Count)>;
[[nodiscard]] constexpr ProfileValues unset_profile() {
    ProfileValues v{};
    for (auto& x : v) x = kProfileUnset;
    return v;
}

// ---- the stat TYPES: what each system calls it, its priority (0 = the original … 3 = least alike, 255 = the system has none) and the
// conversion from our own numbers (base × base %, growth per level × level %; the Dota-like column: see kDotaConversion)
enum class StatType : std::uint8_t { Health, Attack, AttackSpeed, Defence, ElementalDefence, MoveSpeed, AttackRange, Power, Attributes,
                                     DamageTypes, CrowdControl, Count };
inline constexpr std::uint8_t kNone = 255;
struct StatTypeRow {
    const char* key;
    const char* title;
    std::array<std::uint8_t, 4> priority;  // Core, League, Dota, Smite
    std::array<const char*, 4> names;       // the stat in each system
    std::array<std::int16_t, 4> base_pct;   // the conversion (League and Smite; Core is 100; Dota: kDotaConversion)
    std::array<std::int16_t, 4> level_pct;
    const char* why;                        // why this order (the docs page shows it)
};
inline constexpr StatTypeRow kStatTypes[] = {
    {"health", "Health", {0, 1, 3, 2}, {"health", "health", "health from strength", "health"}, {100, 100, 100, 115}, {100, 100, 100, 85},
     "League: the same pool and growth; Smite: a bigger pool that grows slower; Dota: a small base, most of it from strength"},
    {"attack", "Attack", {0, 1, 3, 2}, {"attack", "attack damage", "damage + primary attribute", "basic attack damage"}, {100, 100, 100, 65}, {100, 100, 100, 60},
     "League: the same; Smite: smaller hits (power adds to them); Dota: a base + one point per point of the primary attribute"},
    {"attack_speed", "Attack speed", {0, 1, 3, 2}, {"attack speed", "attack speed", "attack speed from agility", "attack speed"}, {100, 100, 100, 135},
     {100, 100, 100, 75}, "League: the same formula; Smite: faster at the start, slower growth; Dota: agility gives it (1 % a point)"},
    {"defence", "Physical defence", {0, 1, 3, 2}, {"defence", "armor", "armour (+ agility)", "physical protection"}, {100, 100, 100, 60}, {100, 100, 100, 70},
     "League and Smite: damage × 100 / (100 + defence) — the same formula; Dota: another armour formula and agility gives part of it"},
    {"elemental_defence", "Elemental / magic defence", {0, 1, 3, 2}, {"elemental defence", "magic resist", "magic resistance %", "magical protection"},
     {100, 100, 100, 100}, {100, 100, 100, 70}, "League and Smite: the same formula against magic; Dota: a % resistance (intelligence adds)"},
    {"move_speed", "Move speed", {0, 1, 2, 3}, {"move speed", "move speed", "move speed", "movement speed"}, {100, 100, 90, 110}, {100, 100, 100, 100},
     "League: the same; Dota: a little slower; Smite: faster, and its speed bonuses shrink more above the cap"},
    {"attack_range", "Attack range", {0, 1, 2, 3}, {"attack range", "attack range", "attack range", "basic attack range"}, {100, 100, 100, 100},
     {100, 100, 100, 100}, "the same reach everywhere (Smite's scale is the least alike: kept)"},
    {"power", "Skill scaling", {0, 1, 3, 2}, {"elemental power (grows by level)", "ability power", "intelligence / spell amplification", "power"},
     {100, 100, 100, 100}, {100, 100, 100, 100},
     "League: a ratio stat for skills (our per-level growth is kept: our skills are tuned with it); Smite: one power for skills and autos; "
     "Dota: no power stat (intelligence gives mana and resistance)"},
    {"attributes", "Attributes", {0, kNone, 1, kNone}, {"(the champion's own, if written)", "—", "strength / agility / intelligence", "—"},
     {100, 100, 100, 100}, {100, 100, 100, 100}, "only Dota-like has them: they come with the Dota-like health"},
    {"damage_types", "Damage types", {0, 1, 3, 2}, {"physical / elemental / true", "physical / magic / true", "physical / magical / pure", "physical / magical / true"},
     {100, 100, 100, 100}, {100, 100, 100, 100}, "League: two types and true; Smite: the same two (no true penetration rules); Dota: pure ignores both"},
    {"crowd_control", "Crowd control", {0, 1, 3, 2}, {"tenacity", "tenacity", "status resistance", "crowd-control reduction + immunity windows"},
     {100, 100, 100, 100}, {100, 100, 100, 100}, "League: the same tenacity; Smite: reduction plus a short immunity after a hard CC; Dota: status resistance"},
};
static_assert(std::size(kStatTypes) == std::size_t(StatType::Count));

// ---- the Dota-like conversion (keeps each champion's level-1 totals, then grows by attributes):
//   primary attribute: Tank / Fighter → strength, Marksman / Assassin → agility, Mage / Support → intelligence, an Avatar → universal
//   attributes: primary 22 + 2.8 a level, the other two 18 + 1.9 a level
//   health = ours − 22 × strength (Dota: 22 health a point), attack = ours − the primary (universal: 70 % of all three),
//   defence = ours − agility / 6, attack speed per level = ours − agility per level (1 % a point), move speed × 90 %
struct DotaConversion {
    std::int32_t primary = 2'200, primary_lvl = 280, other = 1'800, other_lvl = 190;  // hundredths of a point
    std::int32_t hp_per_str = 22, armour_div = 6;
};
inline constexpr DotaConversion kDotaConversion{};

// ---- hand-written numbers (kept over the conversion): champion, system, key, value as written in a .champ
struct HandStat {
    std::string_view champion;
    StatSystem system;
    std::string_view key;
    double value;
};
inline constexpr HandStat kHandStats[] = {
    // Dota-like: the attribute every one of these was made around (the conversion's role guess would pick another one)
    {"Iron Sentinel", StatSystem::Dota, "primary", 1}, {"Iron Sentinel", StatSystem::Dota, "strength", 25}, {"Iron Sentinel", StatSystem::Dota, "strength_per_level", 3.2},
    {"Stone Warden", StatSystem::Dota, "primary", 1}, {"Stone Warden", StatSystem::Dota, "strength", 24}, {"Stone Warden", StatSystem::Dota, "strength_per_level", 3},
    {"Frost Hunter", StatSystem::Dota, "primary", 2}, {"Frost Hunter", StatSystem::Dota, "agility", 24}, {"Frost Hunter", StatSystem::Dota, "agility_per_level", 3.1},
    {"Storm Daughter", StatSystem::Dota, "primary", 3}, {"Storm Daughter", StatSystem::Dota, "intelligence", 25}, {"Storm Daughter", StatSystem::Dota, "intelligence_per_level", 3.4},
    {"Avatar Kyren", StatSystem::Dota, "primary", 4},
    // Smite-like: the fastest and the toughest keep their place in that system
    {"Wind Nomad", StatSystem::Smite, "move_speed", 380}, {"Iron Sentinel", StatSystem::Smite, "defence", 22},
    // [U-715] Dota-like turn rates (radians a 0.03 s; the conversion gives 0.6, the base of most heroes): the nimble faster, like Dota's
    // 0.7 … 0.9 heroes (Windranger 0.8, Shadow Fiend 0.9), the heavy armoured ones at the base
    {"Wind Nomad", StatSystem::Dota, "turn_rate", 0.9}, {"Avatar Kyren", StatSystem::Dota, "turn_rate", 0.8},
    {"Mist Dancer", StatSystem::Dota, "turn_rate", 0.8}, {"Storm Daughter", StatSystem::Dota, "turn_rate", 0.7},
    {"Frost Hunter", StatSystem::Dota, "turn_rate", 0.7}, {"Chi Blocker", StatSystem::Dota, "turn_rate", 0.7},
};

struct ChampionDef;
// a champion's base numbers in one system (stored like ChampionDef). Generated by the conversion, then the hand-written ones over it.
struct StatProfile {
    std::int32_t hp = 0, hp_lvl = 0, attack = 0, attack_lvl = 0, ep_lvl = 0, def = 0, def_lvl = 0, edef = 0, edef_lvl = 0;
    std::int32_t as = 0, as_lvl = 0, ms = 0, attack_range = 0;
    std::uint8_t attr = 0;
    std::int32_t str = 0, agi = 0, intel = 0, str_lvl = 0, agi_lvl = 0, int_lvl = 0;
    std::int32_t turn = 0;  // [U-715] PK::TurnRate in the system's own unit × 100 (0 = turns at once: League-like, Smite-like)
    bool operator==(const StatProfile&) const = default;
};
[[nodiscard]] StatProfile system_profile(const ChampionDef& c, StatSystem s);  // one system alone
[[nodiscard]] std::uint8_t active_stat_systems();                              // bits of StatSystem: the systems on now
[[nodiscard]] StatSystem stat_type_system(StatType t, std::uint8_t systems);   // the system a type takes from these (mixing)
[[nodiscard]] StatProfile stat_profile(const ChampionDef& c);                  // what the match uses now (World::recompute_stats)
[[nodiscard]] int profile_key(std::string_view key);                           // −1: not a profile key
[[nodiscard]] std::int32_t profile_value(const StatProfile& p, PK k);          // [U-730] one number of a profile, stored like kProfileScale
// [U-712][U-715] a one-system game key (hitbox.system, turn.system): its system, "auto" = the lobby's rule set (any section: a unit's
// shape and turning need none of a section's mechanics, so they mix with every game)
[[nodiscard]] StatSystem ruleset_system(std::uint8_t ruleset);  // 1 League-like, 2 Dota-like, 3 Smite-like, else ours
[[nodiscard]] StatSystem active_hitbox_system();
[[nodiscard]] StatSystem active_turn_system();
inline constexpr const char* kTurnSystemTitles[] = {"Elemental-Moba: 4 turns a second", "League-like: instant",
                                                    "Dota-like: per champion, faces within 11.5° to act", "Smite-like: instant (faces the aim)"};
inline constexpr std::int32_t kCoreTurnRate = 400;  // [U-74][X-88] ours: 4 turns a second (the turn_rate stat, 100 = one turn a second)
// [U-715] a Dota-like turn rate (radians a 0.03 s × 100, e.g. 60) in the turn_rate stat's unit: × 30 / 2π
[[nodiscard]] constexpr std::int32_t dota_turn_rate(std::int32_t rad_per_tick100) { return std::int32_t(std::int64_t(rad_per_tick100) * 30'000 / 6'283); }
static_assert(dota_turn_rate(60) == 286 && dota_turn_rate(100) == 477);
// "<system>.<key>" of a .champ → its own value (custom.cpp); false: not such a key (true with *error set: a bad value)
bool set_profile_line(std::array<ProfileValues, 4>& own, std::string_view key, std::string_view value, std::string* error);

}  // namespace em
