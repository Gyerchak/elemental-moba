#pragma once
// [sec-vision] [U-688][U-693] Wards and what sight shows: ONE ward definition for every section (League-like trinkets and control wards,
// the old wards of the League eras, the Dota-like watchers, a skill's wards, sight spots). The engine (World::place_ward,
// mechanics/stealth.cpp) only reads these numbers; an item or a skill names the ward it places (ItemDef ward, SkillDef ward).
// Sources and the reasoning: work/…/research/lol-vision-stealth.md (wiki.leagueoflegends.com: Ward, Control Ward, Stealth Ward,
// Farsight Alteration, Sight Ward, Vision Ward, Warding Totem, Sightstone, Explorer's Ward, Wriggle's Lantern, Clairvoyance).
// The original names are in the comments only; the shown names are our own.
#include <array>
#include <cstdint>
#include <string_view>

namespace em {

// what a true-sight source shows (bits; 0 in data = everything): hidden units (invisibility), camouflaged units, wards, traps
inline constexpr std::uint8_t kSeeHidden = 1, kSeeCamo = 2, kSeeWards = 4, kSeeTraps = 8, kSeeAll = 15;
inline constexpr const char* kSeeNames[] = {"Hidden", "Camouflaged", "Wards", "Traps"};
[[nodiscard]] constexpr std::uint8_t see_mask(std::uint8_t m) { return m ? m : kSeeAll; }

// [U-693] the ward eras of the League section (the rule value ward_era picks one): which ward items the shop has and their numbers
enum class WardEra : std::uint8_t {
    Current,  // V14+: Stealth Ward / Farsight / Oracle Lens trinkets, Control Ward (1 on the map, 2 carried), no XP for wards
    S6,       // V6.22 … V8.x: Control Ward (3 carried, 40 XP + 30 g), Warding Totem 2 charges, Sweeping Lens, Sightstone
    S5,       // V5.22 … V6.21: Vision Ward 75 g (seen, 1 on the map), Warding Totem 2 charges, Oracle Alteration, Sightstone Warding
    S4,       // V3.14 … V5.21: Warding Totem 1 charge, Greater Totems, Sweeping Lens, Scrying / Farsight Orb, Sight Ward item
    S1,       // before V3.14: Sight Ward, hidden Vision Ward, Oracle's Elixir, Explorer's Ward, Clairvoyance, no trinkets
    Count
};
inline constexpr const char* kWardEraNames[] = {"Current", "Season 6-8 (V6.22)", "Season 5-6 (V5.22)", "Season 3-5 (V3.14)", "Seasons 1-3"};
static_assert(std::size(kWardEraNames) == std::size_t(WardEra::Count));
[[nodiscard]] constexpr std::uint8_t era_bit(WardEra e) { return std::uint8_t(1u << int(e)); }

struct WardDef {
    std::string_view name;            // shown (our own name)
    std::uint8_t look = 0;            // the model: 0 a watcher (ward), 1 a sentry (sentry_ward)
    std::uint32_t colour = 0;         // its glow (0xRRGGBB)
    std::int32_t sight = 0;           // its sight radius (units)
    std::int32_t true_sight = 0;      // its true sight radius (0: none) …
    std::uint8_t sees = 0;            // … what that shows (kSee… bits; 0 = all)
    std::int32_t life_ms = 0;         // 0 = it stays until killed; life_lv18_ms > 0: life_ms at the average champion level 1, … this at 18
    std::int32_t life_lv18_ms = 0;
    std::int32_t arm_ms = 0;          // everybody sees it this long after it is placed, then it hides (stealth)
    bool stealth = true;              // hidden after arm_ms (true sight shows it); false: always seen
    std::uint8_t hits = 0;            // hits to kill it: every autoattack takes 1, skills nothing (0: an HP ward with hp)
    std::int32_t hp = 200;            // its HP when hits = 0
    std::int32_t regen_wait_ms = 0;   // it gets 1 hit back every regen_ms after regen_wait_ms without a hit (0: never)
    std::int32_t regen_ms = 0;
    std::uint8_t group = 0;           // limit group: a player's wards of one group share `limit` (0: no limit) …
    std::uint8_t limit = 0;           // … on the map; one more replaces that player's oldest
    std::int16_t bounty = 0, xp = 0;  // for its killer (a revealer of it gets the bounty too)
    std::int16_t early_gold = 0;      // the first enemy hit within 10 s of its placing gives this (taken from the bounty)
    bool disables = false;            // enemy hidden wards in its true sight lose their sight (disabled) and are shown, 2 s after leaving it
    bool disables_traps = false;      // … hidden traps too
    bool ally_safe = false;           // its own team cannot attack it (Farsight-like)
    std::int32_t burst_r = 0, burst_ms = 0;    // just placed: it sees burst_r this long
    std::int32_t spot_r = 0, spot_die_ms = 0;  // when it first sees an enemy champion: it sees spot_r, and dies spot_die_ms later
    bool spot_only = false;           // a sight spot (Far Glimpse, a sweep at a point): nobody can target it, enemies never see it
    bool brush = false;               // it sees into every bush of its circle (Clairvoyance-like)
};

// the list (index = WardId); LoL numbers 1:1 (our map is 16 384 units, Summoner's Rift ~14 870; champions see 1 200 here, 1 350 there)
enum class WardId : std::uint8_t {
    Watcher, Sentry,                                   // Dota-like: observer / sentry (and a skill's ward: its own sight and true sight)
    EmberTotem, SpiritBeacon, SkyglassEye,             // League now: Stealth Ward trinket, Control Ward, Farsight Alteration
    OldWatchStone, OldBeacon, Beacon, BeaconV622,      // eras: Sight Ward, Vision Ward (hidden), Vision Ward (seen), Control Ward V6.22
    WatchTotem, WatchTotem2, GreaterWatchTotem,        // Warding Totem (V3.14: 1 charge; V5.22: 2 charges), Greater Stealth Totem
    GhostStone, StoneWarding, FarOrb, Pathfinder,      // Sightstone Ghost Ward, Sightstone Warding (V5.22), Farsight Orb, Explorer's Ward
    HollowLantern, FarGlimpse, SweepSpot,              // Wriggle's Lantern ward, Clairvoyance, a sweep at a point (Sweeping Lens, Hextech Sweeper)
    ScryingSpot,                                       // Scrying Orb: a short look far away
    SkyIdol, TruthIdol,                                // [U-695] Smite-like: the ward and the sentry-like ward (Mech::SmiteWards)
    Zombie, Poro,
    Count
};
inline constexpr std::array<WardDef, std::size_t(WardId::Count)> kWards = {{
    // ---- Dota-like (dota.cpp: Observer Ward 1400 sight, 6 min; Sentry Ward 600 sight, 900 true sight, 7 min)
    {.name = "Watcher", .colour = 0xffd27a, .sight = 1'400, .life_ms = 360'000, .hp = 200, .bounty = 50},
    {.name = "Truth Watcher", .look = 1, .colour = 0x8fd8ff, .sight = 600, .true_sight = 900, .life_ms = 420'000, .hp = 200, .bounty = 50},
    // ---- League now [W][SW][CW][FA]
    // Stealth Ward (trinket): 900 sight, 90-120 s by the average level, hides after 1 s, 3 hits, 3 on the map, 10 g (5 g early hit), no XP (V14.19)
    {.name = "Ember Watch Totem", .colour = 0xffb347, .sight = 900, .life_ms = 90'000, .life_lv18_ms = 120'000, .arm_ms = 1'000, .hits = 3, .group = 1,
     .limit = 3, .bounty = 10, .early_gold = 5},
    // Control Ward: 900 sight and true sight (camouflage, wards, traps), seen, stays, 4 hits + 1 every 3 s after 6 s, 1 on the map, disables wards
    {.name = "Spirit Beacon", .look = 1, .colour = 0xff6fb5, .sight = 900, .true_sight = 900, .sees = kSeeCamo | kSeeWards | kSeeTraps, .stealth = false,
     .hits = 4, .regen_wait_ms = 6'000, .regen_ms = 3'000, .group = 2, .limit = 1, .bounty = 30, .disables = true},
    // Farsight Alteration: 500 sight (800 for 2 s when placed), seen, stays, 1 hit, 15 g, allies cannot hit it; it sees an enemy champion: 800, gone 3 s later
    {.name = "Skyglass Eye", .colour = 0x9fd4ff, .sight = 500, .stealth = false, .hits = 1, .bounty = 15, .ally_safe = true, .burst_r = 800, .burst_ms = 2'000,
     .spot_r = 800, .spot_die_ms = 3'000},
    // ---- [U-693] the old ones (the eras) [SWD][VW][WT][GT][SS][FO][EW][WL][CV][SL][HS]
    // Sight Ward (item, V1.0 … V5.21): 1100 sight, 3 min, 3 hits (1 a hit since V1.0.0.108), 3 on the map (V3.14), 40 XP
    {.name = "Old Watch Stone", .colour = 0xe8c66a, .sight = 1'100, .life_ms = 180'000, .arm_ms = 1'000, .hits = 3, .group = 1, .limit = 3, .bounty = 30, .xp = 40},
    // Vision Ward before V3.14: hidden 2 s after placing, 1100 sight, true sight 1000 (all), 3 min, 3 hits
    {.name = "Old Beacon", .look = 1, .colour = 0xd36fff, .sight = 1'100, .true_sight = 1'000, .life_ms = 180'000, .arm_ms = 2'000, .hits = 3, .bounty = 30, .xp = 40},
    // Vision Ward V3.14 … V6.21: seen (pink top), stays, 1 on the map, 5 hits (4 + regen since V6.9)
    {.name = "Beacon", .look = 1, .colour = 0xff6fd8, .sight = 1'100, .true_sight = 1'000, .stealth = false, .hits = 5, .group = 2, .limit = 1, .bounty = 30,
     .xp = 40},
    // Control Ward V6.22: 900, stays, 4 hits + regen, 1 on the map, 30 g + 40 XP, disables wards AND traps (until V7.4)
    {.name = "Spirit Beacon (V6.22)", .look = 1, .colour = 0xff6fb5, .sight = 900, .true_sight = 900, .sees = kSeeCamo | kSeeWards | kSeeTraps, .stealth = false,
     .hits = 4, .regen_wait_ms = 6'000, .regen_ms = 3'000, .group = 2, .limit = 1, .bounty = 30, .xp = 40, .disables = true, .disables_traps = true},
    // Warding Totem V3.14: 60 s ward (60-120 s from V4.x by level), 1100 sight, 3 hits, shares the 3 with Sight Wards
    {.name = "Watch Totem", .colour = 0xffc864, .sight = 1'100, .life_ms = 60'000, .life_lv18_ms = 120'000, .arm_ms = 1'000, .hits = 3, .group = 1, .limit = 3,
     .bounty = 30, .xp = 40},
    // Warding Totem V5.22 … V9.x: the same ward, 2 charges (the item differs)
    {.name = "Watch Totem (V5.22)", .colour = 0xffc864, .sight = 1'100, .life_ms = 60'000, .life_lv18_ms = 120'000, .arm_ms = 1'000, .hits = 3, .group = 1,
     .limit = 3, .bounty = 30, .xp = 40},
    // Greater Stealth Totem: 180 s ward
    {.name = "Greater Watch Totem", .colour = 0xffd27a, .sight = 1'100, .life_ms = 180'000, .arm_ms = 1'000, .hits = 3, .group = 1, .limit = 3, .bounty = 30, .xp = 40},
    // Sightstone Ghost Ward (V1.0.0.152 … V5.21): a hidden 3 min ward
    {.name = "Ghost Watch Stone", .colour = 0xe2b25a, .sight = 1'100, .life_ms = 180'000, .arm_ms = 1'000, .hits = 3, .group = 1, .limit = 3, .bounty = 30, .xp = 40},
    // Sightstone Warding (V5.22 … V8.1): a 150 s Stealth Ward
    {.name = "Watcher's Ward", .colour = 0xe2b25a, .sight = 1'100, .life_ms = 150'000, .arm_ms = 1'000, .hits = 3, .group = 1, .limit = 3, .bounty = 30, .xp = 40},
    // Farsight Orb (V3.14 … V5.21): a seen 1-hit ward, 60 s, its spot shown 2 s; allies cannot hit it (V5.3)
    {.name = "Far-Eye Orb", .colour = 0xa8dcff, .sight = 500, .life_ms = 60'000, .stealth = false, .hits = 1, .bounty = 15, .xp = 20, .ally_safe = true,
     .burst_r = 1'100, .burst_ms = 2'000},
    // Explorer's Ward (the Explorer mastery, at the start): a 60 s ward
    {.name = "Pathfinder Totem", .colour = 0xc8e6a0, .sight = 1'100, .life_ms = 60'000, .arm_ms = 1'000, .hits = 3, .bounty = 30, .xp = 40},
    // Wriggle's Lantern ward: a hidden 3 min ward (V1.0.0.96)
    {.name = "Hollow Lantern Ward", .colour = 0xb0ff9a, .sight = 1'100, .life_ms = 180'000, .arm_ms = 1'000, .hits = 3, .bounty = 30, .xp = 40},
    // Clairvoyance: 1200 sight for 5 s at a point, its bushes too, no true sight
    {.name = "Far Glimpse", .colour = 0xcfe8ff, .sight = 1'200, .life_ms = 5'000, .stealth = false, .spot_only = true, .brush = true},
    // a sweep at a point (Sweeping Lens before V8.8, Hextech Sweeper): its radius comes from the item; sight there, true sight of wards and traps
    {.name = "Mist Sweep", .colour = 0xff7060, .sight = 450, .true_sight = 450, .sees = kSeeHidden | kSeeCamo | kSeeWards | kSeeTraps, .life_ms = 6'000,
     .stealth = false, .disables = true, .spot_only = true, .brush = true},
    // Scrying Orb (V3.14 … V5.21): a 2 s look at a spot up to 2 500 away
    {.name = "Scrying Glimpse", .colour = 0xa8dcff, .sight = 400, .life_ms = 2'000, .stealth = false, .spot_only = true},
    // ---- [U-695] Smite-like (smite-systems.md A9 [S][CA2]): a ward lasts 3 min, 2 placed per champion (both kinds share them), its killer
    // gets 50 g; the sentry-like one shows hidden enemies and wards near it. The rules ward_max / ward_ms (a map, a version) change them
    {.name = "Sky Idol", .colour = 0xffe08a, .sight = 1'100, .life_ms = 180'000, .hp = 200, .group = 3, .limit = 2, .bounty = 50},
    {.name = "Truth Idol", .look = 1, .colour = 0x9fe0ff, .sight = 600, .true_sight = 900, .sees = kSeeHidden | kSeeWards, .life_ms = 180'000, .hp = 200,
     .group = 3, .limit = 2, .bounty = 50},
    {.name = "Zombie Ward", .colour = 0x94d596, .sight = 900, .life_ms = 120'000, .stealth = false, .hits = 1, .bounty = 1},
    {.name = "Ghost Poro", .colour = 0xe7d9ff, .sight = 450, .life_ms = 60'000, .stealth = false, .spot_only = true},
}};
[[nodiscard]] constexpr const WardDef& ward_def(WardId w) { return kWards[std::size_t(w)]; }
[[nodiscard]] constexpr const WardDef* ward_def_of(std::uint8_t ward1) { return ward1 > 0 && ward1 <= kWards.size() ? &kWards[ward1 - 1u] : nullptr; }  // 1 + WardId, 0 none

// [U-688] the reveal when a champion attacks a champion from fog or from a bush (League section, Mech::AttackReveal): [SI][BR]
inline constexpr std::int32_t kAttackRevealRadius = 300, kAttackRevealMs = 2'000;
inline constexpr std::int32_t kWardDisableLingerMs = 2'000;  // a disabled ward stays disabled and shown this long after it left the true sight [W]
inline constexpr std::int32_t kCamoNearCue = 300;            // camouflage: an enemy champion this far outside the radius = the "nearby" cue [S]
inline constexpr std::int64_t kWardEarlyMs = 10'000;         // a hit this soon after its placing gives early_gold [W]

}  // namespace em
