// [sec-dota] [U-692][U-693] the per-patch presets of the Dota-like keys (dota_rules.hpp). A row = "while the era is before `until`,
// the key's default is `value` (as written)"; the first fitting row of a key wins, no row = the kRules default (the current patch).
// [F] = read in the Liquipedia patch archives (research/dota-systems.md), [M] = from memory (check before trusting).
#include "game/match/dota_rules.hpp"

#include <array>

namespace em {

namespace {
struct EraStep {
    RuleKey key;
    std::int16_t until;
    std::int32_t value;
};
using K = RuleKey;
constexpr EraStep kSteps[] = {
    // ---- Roshan (the Ancient Colossus) [L5][L14]: one river pit before 7.33 [F 7.33]; HP / armour by patch [F 7.00 / 7.07 / 7.33]
    {K::DotaRoshanPits, 733, 1},
    {K::DotaRoshanHp, 700, 7'500},                                // [M]
    {K::DotaRoshanHpMin, 700, 125}, {K::DotaRoshanHpMin, 733, 115},  // 7.00 +460 / 4 min ≈ 115 / min [F]; 7.33 +130 [F]
    {K::DotaRoshanArmour, 707, 15}, {K::DotaRoshanArmour, 720, 18}, {K::DotaRoshanArmour, 733, 20},  // [F 7.00 / 7.07 / 7.33]
    {K::DotaRoshanArmourMin10, 733, 3},                           // +1.1 per 4 min (7.00) [F]
    {K::DotaRoshanDrops, 707, 1}, {K::DotaRoshanDrops, 733, 2}, {K::DotaRoshanDrops, 735, 3},  // [F 7.07 / 7.33 / 7.35]
    {K::DotaRoar, 735, 0},                                        // [F 7.35]
    {K::DotaBannerS, 736, 300}, {K::DotaBannerRadius, 736, 750}, {K::DotaBannerHpPct, 736, 75}, {K::DotaBannerDmgPct, 736, 50},
    {K::DotaBannerInvuln, 736, 0},                                // 7.35 banner → 7.36 rework [F]
    // ---- the 7.33 map objects [F 7.33]
    {K::DotaTormentors, 733, 0}, {K::DotaLotusPools, 733, 0}, {K::DotaWatchers, 733, 0}, {K::DotaTwinGates, 733, 0},
    {K::DotaTormentorShining, 735, 0}, {K::DotaGateMana, 735, 0},  // [F 7.35]
    // ---- outposts [L7]: from 7.07 [F], XP and true sight until 7.33 [F 7.23 / 7.33], 4 s teleport from 7.35 [F]
    {K::DotaOutposts, 707, 0}, {K::DotaOutpostXpMin, 733, 25}, {K::DotaOutpostTrueSight, 733, 500}, {K::DotaOutpostTpMs, 735, 6'000},
    {K::DotaOutpostInactiveS, 723, 0},
    // ---- shrines [L6]: none before 7.00; 7.00 … 7.32 the base shrines [F 7.00]: 120 HP + 40 mana / s (+2 HP / min), 150 gold each,
    // attackable once the tier 2 turrets fell
    {K::DotaShrineHeal, 700, 0}, {K::DotaShrineHeal, 733, 120}, {K::DotaShrineHealPct10, 733, 0}, {K::DotaShrineMana, 733, 40},
    {K::DotaShrineGrow, 733, 2}, {K::DotaShrineBounty, 733, 150}, {K::DotaShrineVulnerable, 733, 1},
    // ---- scan, glyph [L18]: the scan saw into the Roshan pit from 7.20 [F]; glyph 5 s before 7.23 [F], refreshed by the first tier 1
    // tower before 7.36 [F 7.00 / 7.36]
    {K::DotaScanPit, 720, 0}, {K::DotaGlyphMs, 723, 5'000}, {K::DotaGlyphRefresh, 736, 1},
    // ---- camps [L13][L16]: first camps at 0:30 before 7.07 [F]; stacker 25 % before 7.20 [F]; growth every 7.5 min from 7.31 [F];
    // sleeping neutrals 7.07 … 7.19 [F]; lane creeps killed by neutrals: 35 % XP before 7.00, 50 % in 7.00 [F]
    {K::DotaCampFirstS, 707, 30}, {K::DotaStackGoldPct, 720, 25}, {K::DotaNeutralGrowS, 731, 0},
    {K::DotaNeutralSleep, 707, 0}, {K::DotaNeutralSleep, 720, 1}, {K::DotaPullXpPct, 700, 35}, {K::DotaPullXpPct, 707, 50},
    // ---- denies [L16]: 70 / 30 % XP before 7.07, 25 / 25 % until 7.20, then 20 % gold and no XP [F]
    {K::DotaDenyEnemyXpPct, 707, 70}, {K::DotaDenyEnemyXpPct, 720, 25}, {K::DotaDenyOwnXpPct, 707, 30}, {K::DotaDenyOwnXpPct, 720, 25},
    {K::DotaDenyGoldPct, 720, 0},
    // ---- gold [L10][L19]: kill bounty 200 + 9.9 × level [M] before 7.00, 110 + 8 × level [F 7.00], 125 + 8 × level [F 7.31]; the
    // streak table 5x² + 5x and streak XP from 7.31 [F] (before: a flat 60 per kill in the streak [M]); buyback 100 + level² × 1.5 +
    // 0.25 gold per second before 7.00 [M], cooldown 7 min [M]; gold lost on death 30 × level before 7.00, 100 + net worth / 50 in 7.00 [F],
    // 50 + net worth / 40 [M]; respawn tables [F 7.07 / 7.20]; illusions pay from 7.00 [F]; passive gold [M]
    {K::DotaKillGoldBase, 700, 200}, {K::DotaKillGoldBase, 731, 110}, {K::DotaKillGoldLvl10, 700, 99},
    {K::DotaStreakGoldA, 731, 0}, {K::DotaStreakGoldB, 731, 20}, {K::DotaStreakXp, 731, 0},
    {K::DotaBuybackBase, 700, 100}, {K::DotaBuybackNwDiv, 700, 0}, {K::DotaBuybackLvlSq10, 700, 15}, {K::DotaBuybackPerMin, 700, 15},
    {K::DotaBuybackCdS, 700, 420},
    {K::DotaDeathGoldBase, 700, 0}, {K::DotaDeathGoldBase, 707, 100}, {K::DotaDeathGoldLvl, 700, 30}, {K::DotaDeathGoldNwDiv, 700, 0},
    {K::DotaDeathGoldNwDiv, 707, 50},
    {K::DotaRespawnSet, 707, 1}, {K::DotaRespawnSet, 720, 2}, {K::DotaIllusionBounty, 700, 0}, {K::DotaGpm, 723, 91},
    // ---- the courier [L2]: one per team before 7.23 [F]; ground 380 / flying 450 [F 7.07], flying from 3:00 (7.07 [F]; before: never,
    // the flying upgrade was bought), a burst before 7.07, the shield 7.07 … 7.22 [F]; levels from 7.23 [F]; the 1 / 2 / 6 hits from 7.35
    // [F]; price 100, 200 from 7.07 [F]; respawn and bounty of the old courier [M]
    {K::DotaCourierMode, 723, 1}, {K::DotaCourierSpeed, 723, 380}, {K::DotaCourierFlySpeed, 723, 450}, {K::DotaCourierFlyLevel, 723, 0},
    {K::DotaCourierFlyS, 707, 0}, {K::DotaCourierFlyS, 723, 180}, {K::DotaCourierBurstLevel, 707, 1}, {K::DotaCourierBurstLevel, 723, 31},
    {K::DotaCourierShieldLevel, 707, 31}, {K::DotaCourierShieldLevel, 723, 1}, {K::DotaCourierHits, 735, 0},
    {K::DotaCourierRespawnS, 723, 160}, {K::DotaCourierRespawnLvl, 723, 0}, {K::DotaCourierBounty, 723, 175}, {K::DotaCourierBountyLvl, 723, 0},
    {K::DotaCourierCost, 707, 100}, {K::DotaCourierCost, 723, 200},
    // ---- items [L9]: no backpack before 7.00 [F]; the teleport scroll slot from 7.23 [M]; ward prices [F 7.07 / 7.23]
    {K::DotaBackpackSlots, 700, 0}, {K::DotaTpSlot, 723, 0}, {K::DotaObserverCost, 707, 60}, {K::DotaObserverCost, 723, 80},
    // ---- attributes [L8]: the Attribute Bonus skill before 7.00 [F]; 7.07 perks until 7.20 [F]; 11 mana / 7 agility per armour before
    // 7.07 [F]; 20 HP per strength and no magic resistance from intelligence before 7.33 [F]
    {K::DotaAttributeBonus, 700, 1}, {K::DotaAttrPerks, 707, 0}, {K::DotaAttrPerks, 720, 1}, {K::DotaIntMana, 707, 11},
    {K::DotaAgiArmourDiv, 707, 7}, {K::DotaHpPerStr, 733, 20}, {K::DotaIntMres100, 733, 0},
    // ---- night [L13]: the night speed from 7.33 [F]
    {K::DotaNightMs, 733, 0}, {K::DotaNightHeroMs, 733, 0},
    // ---- runes [L4]: the bag rule from 7.33 [F]; Double Damage until 7.35 [F]; haste 25 s before 7.00 [F]; cycle growth, invisibility
    // damage reduction, regeneration kept on damage from 7.35 [F]; arcane 30 % before 7.35 [F]; the shield rune from 7.33 [F];
    // bounty runes in the river before 7.00 [F]; water runes from 7.31 [M], wisdom runes from 7.33 [F]
    {K::DotaRuneBag, 733, 0}, {K::DotaRuneDdPct, 735, 100}, {K::DotaRuneDdAmp, 735, 0}, {K::DotaRuneHasteS, 700, 25},
    {K::DotaRuneHasteCycleS, 735, 0}, {K::DotaRuneInvisDr, 735, 0}, {K::DotaRuneRegenBreak, 735, 1}, {K::DotaRuneArcanePct, 735, 30},
    {K::DotaRuneShieldPct, 733, 0}, {K::DotaBountyRiver, 700, 1}, {K::DotaWaterRunes, 731, 0}, {K::DotaWisdomRunes, 733, 0},
    // ---- neutral items [L3]: from 7.23 [F]; the 7.23 drop chances until 7.33, tokens until 7.38, then Spirit Stones (Madstone) [M]
    {K::DotaNeutralItems, 723, 0}, {K::DotaNeutralEra, 733, 1}, {K::DotaNeutralEra, 738, 2},
    // ---- the rest [L1][L11][L12][L17]: side shops until 7.23 [F]; one orb effect per hit, lifesteal not adding up and the purge before
    // 7.07 [F]; turrets' armour per enemy hero before 7.20 [F; the amount M]; the Avatar Shard from 7.28 [M]; aspects (facets) and
    // birthright skills (innates) from 7.36 [F]
    {K::DotaSideShops, 723, 1}, {K::DotaUam, 707, 1}, {K::DotaLifestealAdd, 707, 0}, {K::DotaPurge, 707, 1}, {K::DotaTowerHeroArmour, 720, 3},
    {K::DotaShard, 728, 0}, {K::DotaFacetPicks, 736, 0}, {K::DotaInnates, 736, 0},
};
}  // namespace

std::int32_t era_default(RuleKey k, std::int32_t era) {
    const std::int32_t def = kRules[std::size_t(k)].def;
    if (era <= 0) return def;
    for (const EraStep& s : kSteps)
        if (s.key == k && era < s.until) return s.value * 100;
    return def;
}

}  // namespace em
