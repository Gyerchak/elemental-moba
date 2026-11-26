#pragma once
// [U-690][U-693] (sec-smite) THE SMITE SECTION'S DATA in one place: eras, buffs, camps, props, structures. Research and sources:
// work/20261109-2130-worktrees/research/smite-systems.md (numbers tagged there [V] verified / [S] secondary / [?] a guess used as a
// default). Names shown in the game are ours (elemental); the Smite names stay in these comments. Every number is a default: the rule
// values (game_rules.hpp, rule.<key> in a map file or version.txt) change the timers, unit tweaks (unit_tweaks.hpp) the monsters.
// The monsters themselves are rows of kMonsters (monsters.hpp, its Smite block); the code: mechanics/smite*.cpp.
#include <array>
#include <cstdint>
#include <string_view>

#include "core/stats.hpp"

namespace em::smite {

// ---- [U-693] eras. The rule legacy_era picks one (0 = now); a row carries era_from / era_to (inclusive; 0 / 0 = every era).
enum Era : std::uint8_t {
    kAllEras = 0,
    kS1 = 1,   // Seasons 1-2 (2012-14): actives bought in tiers, attack-speed buff, camps every 3-4 min
    kS3 = 2,   // Season 3 (2015): relics, no attack-speed buff
    kS4 = 3,   // Season 4 (2016-17): 11 starters, Fire Giant 10:00
    kS5 = 4,   // Seasons 5-6 (2017-19): tier 2 giant, oni / primal furies, the totem
    kS7 = 5,   // Seasons 7-8 (2019-21): aggressive bosses (11.48)
    kY9 = 6,   // Years 9-12 (2022-25): Y12 numbers, pyromancer, bull demon king, burden of riches
    kNow = 7,  // Smite 2 (now): moon phases, aspects
};
inline constexpr const char* kEraNames[] = {"Now", "Seasons 1-2", "Season 3", "Season 4", "Seasons 5-6", "Seasons 7-8", "Years 9-12", "Now"};
[[nodiscard]] constexpr bool era_in(std::uint8_t era, std::uint8_t from, std::uint8_t to) { return (from == 0 && to == 0) || (era >= from && era <= to); }

// ---- what a Smite monster is (its timers come from these rule values)
enum class Role : std::uint8_t {
    None, Fury, Giant, GiantAwake, SoloObj, Totem, OxKing, BuffCamp, Harpy, MidHarpy, Rogue, MoonQueen, AncientFury, Imp, Effigy, Juggernaut,
};
// the gold boss's stacking curse on the champion it fights
enum class Burden : std::uint8_t {
    None,
    Riches,  // Burden of Riches: −5 % move speed a stack; its killer gets 20 gold a stack [V FIRE12]
    War,     // Burden of War (Oni Fury): +5 % damage taken a stack [V DIG6]
    Dread,   // Burden of Dread (Primal Fury): −5 % damage dealt a stack [V DIG6]
};
inline constexpr int kBurdenPct = 5, kBurdenGold = 20, kBurdenMax = 10;
inline constexpr std::int64_t kBurdenMs = 60'000, kBurdenEveryMs = 6'000;  // a stack every 6 s of its fight (the 6 s channel), each lasts 60 s [?]

// ---- buffs: camp buffs a champion carries (drops on death), team buffs of the bosses
struct BuffStat {
    StatKey key = StatKey::Count;
    std::int32_t value = 0;  // hundredths (pct: 100 = 1 %)
    bool pct = false;
};
struct BuffDef {
    std::string_view name, desc;     // shown (ours)
    std::int32_t ms = 120'000;       // how long (the rule buff_ms changes the camp buffs)
    std::array<BuffStat, 4> stats{};
    std::int32_t higher_of = 0;      // + % of the higher of attack / elemental power (Smite 2's strength / intelligence), 100 = 1 %
    std::int32_t regen_pct = 0;      // + % resource regeneration
    std::int32_t heal_pm = 0;        // heals ‰ of max HP a second
    std::int32_t structure_pct = 0;  // + % damage to structures
    std::int32_t backdoor_ignore = 0;  // % of the backdoor protection ignored
    std::int32_t shield = 0, shield_lvl = 0;  // a shield (hundredths) when it starts, + per level
    std::int32_t speed_kill = 0, speed_stacks = 0;  // + % move speed (100 = 1 %) per jungle kill / assist, up to stacks
    bool team = false;               // every champion of the team (a boss buff), else the killer
    bool drops = false;              // falls on the ground when its carrier dies: an enemy may take it (rule buff_drop_ms)
    bool sight = false;              // true sight (shows wards)
    bool star_strike = false;        // the team's skill hits strike a second time (Smite 2 Ritual of Star Strike)
    bool near_towers = false;        // works only near an own tower (the totem)
    std::uint32_t colour = 0xffffff;
};
enum BuffId : std::uint8_t {
    kBuffNone, kDamage, kMana, kPurple, kPurple2, kSpeed, kSupport, kShieldScorp, kCdScorp, kVoid, kGiantOld, kGiantMight, kGiantMight2,
    kGiantAwake, kGiantRage, kOxSight, kTotemGust, kStarStrike, kRogueAspect, kFuryStructures, kBuffCount
};
inline constexpr std::array<BuffDef, kBuffCount> kBuffs = {{
    {},
    // [V FIRE12] Y12 damage buff (red): +10 % power and +10 elemental / +5 physical; [STEAM] the older one lasted 2 min, respawn 4 min
    {"Dragon's Ember", "+10 % attack and elemental power, +5 attack, +10 elemental power", 120'000,
     {{{StatKey::Attack, 1'000, true}, {StatKey::ElementalPower, 1'000, true}, {StatKey::Attack, 500}, {StatKey::ElementalPower, 1'000}}},
     0, 0, 0, 0, 0, 0, 0, 0, 0, false, true, false, false, false, 0xe8402a},
    // [V FIRE12][S] mana buff (blue): mana back every second and shorter cooldowns (older: +10 % cooldown reduction)
    {"Spirit Water Tide", "+50 % resource regeneration, cooldowns 10 % shorter", 120'000,
     {{{StatKey::Haste, 1'100}}}, 0, 50, 0, 0, 0, 0, 0, 0, 0, false, true, false, false, false, 0x3a7ae8},
    // [V FIRE12] purple (attack speed; Seasons 1-2 and again Y12): +15 % attack speed, +12 physical / +15 elemental autoattack damage
    {"Wan Shi Tong's Insight", "+15 % attack speed, +12 attack, +15 elemental power", 120'000,
     {{{StatKey::AttackSpeed, 1'500}, {StatKey::Attack, 1'200}, {StatKey::ElementalPower, 1'500}}},
     0, 0, 0, 0, 0, 0, 0, 0, 0, false, true, false, false, false, 0xa040e0},
    // [V S2MAP] Smite 2 purple ("Inspiration"): the higher of strength / intelligence
    {"Wan Shi Tong's Insight", "+10 % attack speed, +8 % of the higher of attack / elemental power", 120'000,
     {{{StatKey::AttackSpeed, 1'000}}}, 800, 0, 0, 0, 0, 0, 0, 0, 0, false, true, false, false, false, 0xa040e0},
    // [V FIRE12] speed buff: +10 % move speed, +2 % per jungle kill / assist up to 3 (16 %)
    {"Wind Glider's Gust", "+10 % move speed, +2 % more per jungle kill (3 times)", 120'000,
     {{{StatKey::MoveSpeedPct, 1'000}}}, 0, 0, 0, 0, 0, 0, 0, 200, 3, false, true, false, false, false, 0xf0c040},
    // [V FIRE12] support buff (Y12): +100 health and resource, +10 HP5 / MP5
    {"Earthen Bond", "+100 health, +2 health a second, +25 % resource regeneration", 120'000,
     {{{StatKey::Health, 10'000}, {StatKey::HpRegen, 200}}}, 0, 25, 0, 0, 0, 0, 0, 0, 0, false, true, false, false, false, 0x60c060},
    // [V FIRE12] duo-side scorpion: a 50 shield (+20 a level) for 60 s, +5 protections
    {"Sand Shell", "a shield of 50 (+20 a level), +5 defence and elemental defence", 60'000,
     {{{StatKey::Defence, 500}, {StatKey::ElementalDefence, 500}}}, 0, 0, 0, 0, 0, 5'000, 2'000, 0, 0, false, false, false, false, false, 0xd8b070},
    // [V FIRE12] solo-side scorpion: 5 % cooldown reduction (+0.75 % a level) for 1 min
    {"Dune Haste", "cooldowns 9 % shorter", 60'000, {{{StatKey::Haste, 1'000}}}, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, false, false, false, false, 0xc89050},
    // [S] void buff (Y9-Y11, the camp across from the demon king's): our reading: hits pierce 10 % of defences [?]
    {"Void Hush", "10 % physical and elemental penetration", 120'000,
     {{{StatKey::PhysicalPen, 1'000}, {StatKey::ElementalPenetration, 1'000}}}, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, true, false, false, false, 0x5040a0},
    // [V STEAM][V DIGMODE] the old fire giant (S1-S8): 4 min, regeneration and more damage to towers and phoenixes
    {"Magma Colossus's Might", "+35 attack, +50 elemental power, health / resource regeneration, +30 % damage to structures", 240'000,
     {{{StatKey::Attack, 3'500}, {StatKey::ElementalPower, 5'000}}}, 0, 50, 6, 30, 50, 0, 0, 0, 0, true, false, false, false, false, 0xff7020},
    // [V FIRE12] Y12: +55 attack, +75 elemental power, 3 % HP5, 2 % MP5, +25 % structure damage, ignores 75 % of the backdoor protection
    {"Magma Colossus's Might", "+55 attack, +75 elemental power, regeneration, +25 % structure damage, ignores 75 % backdoor protection", 240'000,
     {{{StatKey::Attack, 5'500}, {StatKey::ElementalPower, 7'500}}}, 0, 40, 6, 25, 75, 0, 0, 0, 0, true, false, false, false, false, 0xff7020},
    // [V CA2][V S2MAP] Smite 2: the higher of strength / intelligence, heals 0.8 % max health a second
    {"Magma Colossus's Might", "+15 % of the higher of attack / elemental power, heals 0.8 % a second, +25 % structure damage", 240'000,
     {}, 1'500, 0, 8, 25, 75, 0, 0, 0, 0, true, false, false, false, false, 0xff7020},
    // [V FIRE12] the enhanced giant (Y12): +65 attack, +100 elemental power, +40 % structure damage ([V DIG6] S6: ignores 50 %)
    {"Awakened Colossus's Might", "+65 attack, +100 elemental power, regeneration, +40 % structure damage", 240'000,
     {{{StatKey::Attack, 6'500}, {StatKey::ElementalPower, 10'000}}}, 0, 40, 6, 40, 75, 0, 0, 0, 0, true, false, false, false, false, 0xff4010},
    // [V S2MAP] Smite 2 Fire Giant's Rage: much more of the higher stat, double regeneration, ignores the backdoor protection
    {"Awakened Colossus's Rage", "+30 % of the higher of attack / elemental power, heals 1.6 % a second, ignores backdoor protection", 240'000,
     {}, 3'000, 0, 16, 40, 100, 0, 0, 0, 0, true, false, false, false, false, 0xff4010},
    // [V FIRE12] Bull Demon's Sight: 60 s, reveals enemy wards (and lets you kill them)
    {"Ox-Spirit's Sight", "sees hidden wards and invisible enemies around you", 60'000, {}, 0, 0, 0, 0, 0, 0, 0, 0, 0, true, false, true, false, false, 0xd0d0ff},
    // [V FIRE12] totem of Ku: +5 % move speed and resource regeneration near your towers for 1 min (10 s after leaving)
    {"Gust of the Four Winds", "near your towers: +5 % move speed, +25 % resource regeneration", 60'000,
     {{{StatKey::MoveSpeedPct, 500}}}, 0, 25, 0, 0, 0, 0, 0, 0, 0, true, false, false, false, true, 0xa0e0ff},
    // [V S2MAP] Moonlight Queen: +5 % strength and intelligence for good, and the Ritual of Star Strike
    {"Moon-Spirit's Blessing", "+5 % attack and elemental power; your skill hits strike again a moment later", 3'600'000,
     {}, 0, 0, 0, 0, 0, 0, 0, 0, 0, true, false, false, true, false, 0xc0d8ff},  // ([U-695] its +5 % is the team's for good: smite_stats, not twice)
    // [V FIRE12] cyclops rogue's Aspect of the Rogue: +20 % move speed for 60 s
    {"Bandit's Haste", "+20 % move speed", 60'000, {{{StatKey::MoveSpeedPct, 2'000}}}, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, false, false, false, false, 0xc0a060},
    // [V FIRE12] the Y12 gold fury: the team's structures hit harder and take less damage [? how long: 3 min]
    {"Ember Sovereign's Ward", "your structures deal 15 % more damage and take 15 % less", 180'000, {}, 0, 0, 0, 0, 0, 0, 0, 0, 0, true, false, false, false, false, 0xffd040},
}};

// ---- camps: a spot of a map's smite_spots names a camp (or one monster); its monsters stand round the spot
struct CampDef {
    std::string_view id;                     // the name in MapDef::smite_spots
    std::array<std::string_view, 3> mobs{};  // its monsters (the first gives the buff)
};
inline constexpr CampDef kCamps[] = {
    {"Back Harpies", {"Wind Harpy", "Wind Harpy", "Elder Wind Harpy"}},          // [V FIRE12] two harpies + an elder
    {"Mid Harpies (giant side)", {"Elder Wind Harpy", "Elder Wind Harpy"}},       // [V FIRE12] two elders; gone at 10:00 for the flame seer
    {"Mid Harpies (fury side)", {"Elder Wind Harpy", "Elder Wind Harpy"}},
    {"Bandit Camp", {"Bandit Brute"}},                                            // [V FIRE12] the cyclops rogue (its stashes: props)
    {"Imps", {"Cinder Imp", "Cinder Imp", "Cinder Imp"}},                          // [V S2MAP] Smite 2 fire imps in the giant pit
};

// ---- breakable props (pots, vases): what each kind is and gives (the rule pot_gold, × gold_pct)
enum PropKind : std::uint8_t { kPot, kVase, kCrate, kStash, kPropKinds };
struct PropDef {
    std::string_view name, model;
    std::int32_t radius;   // units: walking into it / a skill touching it breaks it
    std::int32_t gold_pct; // % of the rule pot_gold
    std::uint8_t era_from = 0, era_to = 0;  // [U-695] the eras that have it (Era; 0, 0 = every era)
};
inline constexpr std::array<PropDef, kPropKinds> kProps = {{
    // [S S2MAP] the pots came with Smite 2 (OB46); [V FIRE12] the rogues' stashes (25 gold each) with the Year 12 map
    {"Clay pot", "smite_pot", 46, 100, kNow, kNow}, {"Earthen vase", "smite_vase", 46, 150, kNow, kNow}, {"Supply crate", "smite_crate", 56, 120, kNow, kNow},
    {"Bandit stash", "bandit_stash", 56, 250, kY9, kY9},
}};

// ---- [V FIRE12][CA2] structures in the Smite section (our HP scale): phoenix (= the inhibitor) and titan (= the nexus)
inline constexpr std::int32_t kPhoenixBackHpPct = 25, kPhoenixRegenToPct = 70;  // a phoenix comes back at 25 %, regenerates to 70 %
inline constexpr std::int32_t kPhoenixRange = 680;                               // it shoots like a tower
inline constexpr std::int32_t kSiteRadius = 300;  // [U-695] (was local) units: standing this near a ritual / capture site counts
inline constexpr std::int32_t kBackdoorRange = 1'000;                            // attacking minions this near: no protection
inline constexpr std::int32_t kTitanRegenPerPhoenix = 1'200;                     // hundredths a second, while nobody hurt it for 8 s

}  // namespace em::smite
