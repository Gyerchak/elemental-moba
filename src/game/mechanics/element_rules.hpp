#pragma once
// ======================================================================================
//  ELEMENT RULES — every number of the element interactions in one place [U-225][U-227][U-241][U-244].
//  Game time: 1 game hour = 5 real seconds, 1 game day = 2 real minutes [U-30].
// ======================================================================================
#include <cstdint>

namespace em::elements {

// ---- wet [U-241]
inline constexpr std::int64_t kRedirectMissCdMs = 1'000;  // [U-751] lightning redirection that caught nothing: back 1 s after its window (a catch: the skill's own cooldown)
inline constexpr std::int64_t kWetMs = 5'000;              // 1 game hour for everyone …
inline constexpr std::int64_t kWetWaterbenderMs = 1'000;   // … waterbenders shake it off in 1 s
inline constexpr std::int32_t kLightningVsWetPct = 25;     // +25 % lightning damage to wet units
inline constexpr std::int32_t kWetVsFirePct = 25;          // [U-286] the FIRST fire hit on a wet unit: −25 %, then it is dry
inline constexpr std::int32_t kLightningVsIronPct = 25;    // +25 % to iron-armoured units (adds to wet)

// ---- fire [U-241][U-244]
inline constexpr std::int64_t kBurningGroundMs = 3'000;    // fire hitting the ground keeps burning
inline constexpr std::int64_t kFireEmberMs = 3'500;        // [U-514] what a fire skill leaves on the ground fades out in this time
inline constexpr std::size_t kMaxGlows = 160;              // [U-514] embers on the map at once (the oldest gives way)
inline constexpr std::int64_t kTreeFireMs = 6'000;         // [U-256] a burning tree lights its area this long ([U-679] and burns this long
                                                           // before it falls: the rule value tree_burn_ms)
inline constexpr std::int32_t kBurningGroundDps = 1'200;   // hundredths of HP per second
inline constexpr std::int32_t kFireCastLight = 160;        // light while casting a fire skill
inline constexpr std::int32_t kFireInHandLight = 300;      // passive "Fire in Hand"
inline constexpr std::int32_t kLanternLight = 190;         // lantern of non-firebenders
inline constexpr std::int32_t kFirebenderGlow = 64;        // every firebender at night [X-65]

// ---- trees, smoke, steam [U-227][U-241]
inline constexpr std::int64_t kTreeRegrowMs = 120'000;     // 1 game day ([U-679] the rule value tree_regrow_ms)
inline constexpr std::int64_t kTreeLeavesMs = 15'000;      // [U-679] a tree put out grows its leaves back much faster (rule tree_leaves_ms)
inline constexpr std::int64_t kBushRegrowMs = 20'000;      // bushes regrow fast [U-14]
inline constexpr std::int64_t kSmokeMs = 6'000;            // smoke over a tree lava burnt down at once ([U-741] a burning one smokes while it burns)
inline constexpr std::int64_t kTreeCatchMs = 1'000;        // [U-741] a tree touched by fire catches (embers, its leaves still on) this long, then it burns
inline constexpr std::int32_t kTreeYoungPct = 25;          // [U-741] the last 25 % of tree_regrow_ms a young tree grows there (walked and seen through)
inline constexpr std::int64_t kSteamMs = 3'000;            // steam from water on fire / lava
inline constexpr std::int32_t kHeatDrawFuel = 2'000;       // Heat Draw gives this much fuel (hundredths)
inline constexpr std::int64_t kPuddleMs = 8'000;           // [U-292] steam cooled by Heat Draw lies as water this long
// [U-513] mud: a puddle that dries by itself on earth leaves mud this long. As a water source it gives half of what water on
// the ground gives (bonus, range bonus, half the water cost is still paid); earth and mud come from it in full.
inline constexpr std::int64_t kMudMs = 15'000;
inline constexpr std::int32_t kMudWaterPct = 50;
inline constexpr std::int32_t kMudGroundSlowPct = 20;  // [U-527] walking on the mud of a swamp
inline constexpr std::int64_t kWetWhileOnWaterMs = 150;    // [U-292] on shallow water / a puddle: wet only while standing there
inline constexpr std::int32_t kIceSlideKeep = 62;          // [U-52] on ice a unit slides on when it stops: 62 / 64 of its speed stays per tick (at 128 Hz ≈ 0.3 s to half)
inline constexpr std::int32_t kIcePatchSlowPct = 20;       // [U-293] an ice patch is slippery: −20 % move speed while on it
inline constexpr std::int32_t kWaterSourceBonusPct = 15;   // [U-293] a waterbender bending from a puddle / ice patch
inline constexpr std::int32_t kWaterSourceCells = 4;
inline constexpr int kIceWallSourceCells = 6;              // [U-294] ice walls need a big water source this close
// [U-339] water as numbers: the Avatar (resource is not water) carries a small water pool; each water skill takes this much
inline constexpr std::int32_t kAvatarWaterMax = 15'000, kAvatarWaterCost = 6'000, kAvatarWaterRegen = 250;  // hundredths
inline constexpr std::int32_t kSourceRangePct = 125;     // [U-339] bending from a chosen source: +25 % range
inline constexpr std::int32_t kSourceReachCells = 4;     // the source may be this far beyond the skill's range
inline constexpr std::int32_t kIceWallMeltPerUse = 30;   // [U-339] an ice wall used as a source loses this much HP (of 90)
// [U-356] lava on the ground: only some cells cool into a small rock; the rest become plain ground again.
// While it lies there it melts the walls next to it (HP per kLavaMeltMs); ice cools it: the lava's rest time is halved once.
inline constexpr int kLavaRockPct = 12;
inline constexpr std::int64_t kLavaMeltMs = 250;
inline constexpr std::int32_t kLavaMeltStone = 4, kLavaMeltIce = 20, kLavaMeltMetal = 3;
// [U-360] natural rocks (and icebergs [U-611]): 2 × a bent wall's HP; broken ones grow back after this long
inline constexpr int kNaturalWallHpPct = 200;
inline constexpr std::int64_t kThrownRockMs = 20'000;
inline constexpr std::int32_t kRockSourceBonusPct = 20;  // [U-378] a real rock thrown: +20 % damage (and +25 % range)  // [U-359] the small rock a thrown rock leaves
inline constexpr std::int64_t kNaturalRockRegrowMs = 180'000;
// [U-611] regrowing: trees (kTreeRegrowMs 120 s) fastest, then icebergs, then stones
inline constexpr std::int64_t kNaturalIcebergRegrowMs = 150'000;
static_assert(kTreeRegrowMs < kNaturalIcebergRegrowMs && kNaturalIcebergRegrowMs < kNaturalRockRegrowMs);
static_assert(kTreeLeavesMs * 4 <= kTreeRegrowMs);  // [U-679] "much faster"
// [U-638] the places of a map. The lava of the map (a volcano's) burns who walks in it: % of max HP a second.
inline constexpr std::int32_t kLavaGroundBurnPct = 4;
// a volcano erupts (the map's rules: on / off, how often): burning rocks fall on its slopes, each marked on the ground first
inline constexpr int kEruptionRocks = 6;
inline constexpr std::int64_t kEruptionWarnMs = 1'600, kEruptionGapMs = 220;  // the mark before the first rock lands; then one every …
inline constexpr std::int32_t kEruptionRockRadius = 120, kEruptionBurnMs = 2'000, kEruptionBurn = 2'000;  // burn: hundredths of HP a second
// the ground as a source: a mud skill by the mud of a swamp, a lava skill by lava (+15 % like a puddle for water; never used up)
inline constexpr std::int32_t kGroundSourceBonusPct = 15;
inline constexpr int kGroundSourceCells = 4;
// rain in a stormy place is a weak water source: this % of what water on the ground gives (bonus, range bonus; the rest of the
// water cost is still paid), anywhere inside, never used up
inline constexpr std::int32_t kRainWaterPct = 40;
// [U-759] rain also refills a waterbender's water a little faster: +this % of its regeneration while in the rain
inline constexpr std::int32_t kRainRegenPct = 25;

}  // namespace em::elements
