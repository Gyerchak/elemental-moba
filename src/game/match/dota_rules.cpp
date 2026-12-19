// [sec-dota] [U-692][U-693] the per-patch presets of the Dota-like keys (dota_rules.hpp). A row = "while the era is before `until`,
// the key's default is `value` (as written)"; the first fitting row of a key wins, no row = the kRules default (the current patch).
// [F] = read in the Liquipedia patch archives (research/dota-systems.md), [M] = from memory (check before trusting).
#include "game/match/dota_rules.hpp"

#include <array>

#include "core/items.hpp"

namespace em {

namespace {
struct EraStep {
    RuleKey key;
    std::int16_t until;
    std::int32_t value;
};
using K = RuleKey;
constexpr EraStep kSteps[] = {
    // ---- Roshan (the Ancient Colossus) [L5][L14]: one river pit before 7.33 [F PN 7.33]; 6000 HP, 30 armour (+0.4 / min), slam 70 +10 / min
    // every 10 s, roar 600 / 12 s / 60 s below 85 % (7.39+) [F data files 7.42]; older HP / armour [F 7.00 / 7.07 / 7.33]
    {K::DotaRoshanPits, 733, 1},
    {K::DotaRoshanHp, 700, 7'500}, {K::DotaRoshanHp, 733, 5'500},  // [M before 7.00]
    {K::DotaRoshanHpMin, 700, 125}, {K::DotaRoshanHpMin, 733, 115},  // 7.00 +460 / 4 min ≈ 115 / min [F]; 7.33 +130 [F]
    {K::DotaRoshanArmour, 707, 15}, {K::DotaRoshanArmour, 720, 18}, {K::DotaRoshanArmour, 733, 20},  // [F 7.00 / 7.07 / 7.33]
    {K::DotaRoshanArmourMin10, 733, 3}, {K::DotaRoshanArmourMin10, 739, 0},  // +1.1 per 4 min (7.00) [F]; +0.4 / min from 7.39 [F]
    {K::DotaRoshanSlamMin, 739, 8}, {K::DotaRoshanSlamCdMs, 740, 6'000},
    {K::DotaRoshanDrops, 707, 1}, {K::DotaRoshanDrops, 733, 2}, {K::DotaRoshanDrops, 735, 3}, {K::DotaRoshanDrops, 737, 4},
    {K::DotaRoshanDrops, 738, 5},  // [F PN 7.33 / 7.35 / 7.37 / 7.38]
    {K::DotaRoar, 735, 0}, {K::DotaRoarRadius, 739, 900}, {K::DotaRoarMs, 739, 8'000}, {K::DotaRoarCdMs, 739, 20'000}, {K::DotaRoarHpPct, 739, 80},  // [F 7.35 / 7.39]
    {K::DotaBannerS, 736, 300}, {K::DotaBannerRadius, 736, 750}, {K::DotaBannerHpPct, 736, 75}, {K::DotaBannerDmgPct, 736, 50},
    {K::DotaBannerInvuln, 736, 0},  // 7.35 banner → 7.36 rework [F]
    // ---- the 7.33 map objects [F 7.33]; the Tormentor reflected 90 % (7.33) [F PN 7.33]; watchers 1.5 s → 1 s (7.40), gates 75 → 30 mana and
    // 3 → 4 s (7.40; the channel's patch M) [F]
    {K::DotaTormentors, 733, 0}, {K::DotaLotusPools, 733, 0}, {K::DotaWatchers, 733, 0}, {K::DotaTwinGates, 733, 0},
    {K::DotaTormentorShining, 735, 0}, {K::DotaGateMana, 735, 0}, {K::DotaGateMana, 740, 75}, {K::DotaGateChannelMs, 740, 3'000},
    {K::DotaWatcherChannelMs, 740, 1'500},
    // ---- outposts [L7]: from 7.07 [F], XP and true sight until 7.33 [F 7.23 / 7.33], 4 s teleport from 7.35 [F]
    {K::DotaOutposts, 707, 0}, {K::DotaOutpostXpMin, 733, 25}, {K::DotaOutpostTrueSight, 733, 500}, {K::DotaOutpostTpMs, 735, 6'000},
    {K::DotaOutpostInactiveS, 723, 0},
    // ---- shrines [L6]: none before 7.00; 7.00 … 7.23 the shrines [F 7.00]: 120 HP + 40 mana / s (+2 HP / min), 150 gold each, attackable once
    // the tier 2 turrets fell (the base ones were removed in 7.07, the jungle ones in 7.24 [F PN 7.24]); from 7.24 none (era 0 = the
    // game's own shrines)
    {K::DotaShrineHeal, 700, 0}, {K::DotaShrineHeal, 724, 120}, {K::DotaShrineHeal, 1'000, 0}, {K::DotaShrineHealPct10, 724, 0},
    {K::DotaShrineHealPct10, 1'000, 0}, {K::DotaShrineMana, 724, 40}, {K::DotaShrineGrow, 724, 2}, {K::DotaShrineBounty, 724, 150},
    {K::DotaShrineVulnerable, 724, 1},
    // ---- scan, glyph [L18]: the scan saw into the Roshan pit from 7.20 [F]; one scan charge before 7.34 [F]; glyph 5 s before 7.23 [F], one
    // charge every 5 min, refreshed by the first tier 1 tower before 7.36, by the first melee barracks 7.36 … 7.41, two charges of 6 min
    // and no refresh from 7.42 [F]
    {K::DotaScanPit, 720, 0}, {K::DotaScanCharges, 734, 1}, {K::DotaGlyphMs, 723, 5'000}, {K::DotaGlyphRefresh, 736, 1},
    {K::DotaGlyphRefresh, 742, 2}, {K::DotaGlyphCharges, 742, 1}, {K::DotaGlyphCdS, 742, 300},
    // ---- camps [L13][L16]: first camps at 0:30 before 7.07 [F]; stacker 25 % before 7.20, 35 % until 7.3x, 30 % now [F]; growth every 7.5 min
    // from 7.31 [F]; sleeping neutrals 7.07 … 7.19 [F]; lane creeps killed by neutrals: 35 % XP before 7.00, 50 % in 7.00 [F]
    {K::DotaCampFirstS, 707, 30}, {K::DotaStackGoldPct, 720, 25}, {K::DotaStackGoldPct, 731, 35}, {K::DotaNeutralGrowS, 731, 0},
    {K::DotaNeutralSleep, 707, 0}, {K::DotaNeutralSleep, 720, 1}, {K::DotaPullXpPct, 700, 35}, {K::DotaPullXpPct, 707, 50},
    // ---- denies [L16]: 70 / 30 % XP before 7.07, 25 / 25 % until 7.20, 20 % gold and no XP from 7.20, no gold from 7.26 and the enemies'
    // 50 % XP now [F]
    {K::DotaDenyEnemyXpPct, 707, 70}, {K::DotaDenyEnemyXpPct, 720, 25}, {K::DotaDenyEnemyXpPct, 726, 0},
    {K::DotaDenyOwnXpPct, 707, 30}, {K::DotaDenyOwnXpPct, 720, 25}, {K::DotaDenyGoldPct, 720, 0}, {K::DotaDenyGoldPct, 726, 20},
    // ---- gold [L10][L19]: kill bounty 200 + 9.9 × level before 7.00 [M], 110 + 8 × level [F 7.00], 125 + 8 × level [F 7.31], 100 + 10 ×
    // level [F 7.42]; the streak 5x² + 5x and streak XP from 7.31 [F] (before: 20 × the streak [M]); assist base 10 before 7.40 [F]; buyback
    // 100 + level² × 1.5 + 15 a minute until 7.10 (cooldown 7 min until 7.05), 100 + net worth / 13 until 7.23, 200 + net worth / 12 until
    // 7.28, 200 + net worth / 13 [F]; gold lost on death 30 × level before 7.00, 100 + net worth / 50 in 7.00 [F], net worth / 40 now [F];
    // respawn tables [F 7.07 / 7.20 / now]; illusions pay from 7.00 [F]; passive gold 90 a minute (it grew with time before 7.42) [F]
    {K::DotaKillGoldBase, 700, 200}, {K::DotaKillGoldBase, 731, 110}, {K::DotaKillGoldBase, 742, 125},
    {K::DotaKillGoldLvl10, 700, 99}, {K::DotaKillGoldLvl10, 742, 80},
    {K::DotaStreakGoldA, 731, 0}, {K::DotaStreakGoldB, 731, 20}, {K::DotaStreakXp, 731, 0}, {K::DotaAssistGoldBase, 740, 10},
    {K::DotaBuybackBase, 724, 100}, {K::DotaBuybackNwDiv, 711, 0}, {K::DotaBuybackNwDiv, 724, 13}, {K::DotaBuybackNwDiv, 729, 12},
    {K::DotaBuybackLvlSq10, 711, 15}, {K::DotaBuybackPerMin, 711, 15}, {K::DotaBuybackCdS, 706, 420},
    {K::DotaDeathGoldLvl, 700, 30}, {K::DotaDeathGoldBase, 707, 100}, {K::DotaDeathGoldNwDiv, 700, 0}, {K::DotaDeathGoldNwDiv, 707, 50},
    {K::DotaRespawnSet, 707, 1}, {K::DotaRespawnSet, 720, 2}, {K::DotaRespawnSet, 740, 3}, {K::DotaIllusionBounty, 700, 0},
    {K::DotaFirstBloodGold, 700, 0}, {K::DotaRespawnGuard, 731, 0},  // ([U-695] the fountain's respawn guard from 7.31 [F])
    {K::DotaFountainDamage, 723, 230}, {K::DotaFountainDamage, 725, 275},  // [U-710] the fountain's attack: 230, 275 in 7.23, 300 in 7.25 [F]
    // ---- the courier [L2]: one per team before 7.23 [F]; ground 380 / flying 450 [F 7.07], flying from 3:00 (7.07 [F]; before: never,
    // the flying upgrade was bought), a burst before 7.07, the shield 7.07 … 7.22 [F]; levels from 7.23 [F]; the 1 / 2 / 6 hits from 7.35
    // [F]; 275 speed (7.23) [F], 290 now; respawn 50 + 7 per level until 7.40, 45 + 5 now [F]; the old one's respawn and bounty [M]
    {K::DotaCourierMode, 723, 1}, {K::DotaCourierSpeed, 723, 380}, {K::DotaCourierSpeed, 740, 275}, {K::DotaCourierFlySpeed, 723, 450},
    {K::DotaCourierFlySpeed, 740, 275}, {K::DotaCourierFlyLevel, 723, 0},
    {K::DotaCourierFlyS, 707, 0}, {K::DotaCourierFlyS, 723, 180}, {K::DotaCourierBurstLevel, 707, 1}, {K::DotaCourierBurstLevel, 723, 31},
    {K::DotaCourierShieldLevel, 707, 31}, {K::DotaCourierShieldLevel, 723, 1}, {K::DotaCourierHits, 735, 0},
    {K::DotaCourierRespawnS, 723, 160}, {K::DotaCourierRespawnS, 740, 50}, {K::DotaCourierRespawnLvl, 723, 0}, {K::DotaCourierRespawnLvl, 740, 7},
    {K::DotaCourierBounty, 723, 175}, {K::DotaCourierBountyLvl, 723, 0}, {K::DotaCourierCost, 707, 100}, {K::DotaCourierCost, 723, 200},
    // ---- items [L9]: no backpack before 7.00 [F]; the teleport scroll slot from 7.20 [F]; ward prices and the sentry's numbers [F 7.07 / 7.23]
    {K::DotaBackpackSlots, 700, 0}, {K::DotaTpSlot, 720, 0}, {K::DotaObserverCost, 707, 60}, {K::DotaObserverCost, 723, 80},
    {K::DotaSentryS, 723, 360},
    // ---- attributes [L8]: the Attribute Bonus skill before 7.00 [F]; 7.07 perks until 7.20 [F]; 11 mana / 7 agility per armour before
    // 7.07 [F]; 20 HP per strength before 7.33 [F]; intelligence's magic resistance: none before 7.33, 0.1 % until 7.42, 0.125 % [F]
    {K::DotaAttributeBonus, 700, 1}, {K::DotaAttrPerks, 707, 0}, {K::DotaAttrPerks, 720, 1}, {K::DotaIntMana, 707, 11},
    {K::DotaAgiArmourDiv, 707, 7}, {K::DotaHpPerStr, 733, 20}, {K::DotaIntMres1000, 733, 0}, {K::DotaIntMres1000, 742, 100},
    // ---- armour [L15]: 0.05 a / (1 + 0.05 a) before 7.20 [F], 0.052 a / (0.9 + 0.048 a) 7.20 … 7.26 [F], the classic one (= the game's) after
    {K::DotaArmourFormula, 720, 3}, {K::DotaArmourFormula, 727, 2},
    // ---- night [L13]: the night speed 7.33 … 7.37 [F]
    {K::DotaNightMs, 733, 0}, {K::DotaNightMs, 738, 15}, {K::DotaNightHeroMs, 733, 0}, {K::DotaNightHeroMs, 738, 30},
    // ---- runes [L4]: the bag rule from 7.33 [F]; Double Damage until 7.35 [F]; haste 25 s before 7.00 [F]; cycle growth from 7.35, the
    // invisibility rune's damage reduction 7.35 … 7.39 [F]; regeneration ends on damage before 7.35 [F]; arcane 30 % before 7.35 [F]; the
    // shield rune from 7.33 [F]; bounty runes in the river before 7.00 [F]; bounty 36 + 9 per 5 min before 7.38 [F]; water runes from 7.31
    // [M], wisdom runes from 7.33 [F]
    {K::DotaRuneBag, 733, 0}, {K::DotaRuneDdPct, 735, 100}, {K::DotaRuneDdAmp, 735, 0}, {K::DotaRuneHasteS, 700, 25},
    {K::DotaRuneHasteCycleS, 735, 0}, {K::DotaRuneInvisDr, 735, 0}, {K::DotaRuneInvisDr, 740, 25}, {K::DotaRuneRegenBreak, 735, 1},
    {K::DotaRuneArcanePct, 735, 30}, {K::DotaRuneShieldPct, 733, 0}, {K::DotaBountyRiver, 700, 1}, {K::DotaRuneBountyGold, 738, 36},
    {K::DotaRuneBountyMin, 738, 18}, {K::DotaWaterRunes, 731, 0}, {K::DotaWisdomRunes, 733, 0},
    // ---- neutral items [L3]: from 7.23 [F]; the 7.23 drops until 7.33, tokens until 7.38, then Madstone (Spirit Stones) [F PN 7.33 / 7.38]
    // [U-692][U-693] One 7.23 neutral with the original tradeoff, and 7.32 lane standards.
    {K::DotaStandardEvery, 732, 0}, {K::DotaMintGpm, 723, 0}, {K::DotaMintGpm, 728, 75},
    {K::DotaNeutralItems, 723, 0}, {K::DotaNeutralEra, 733, 1}, {K::DotaNeutralEra, 738, 2},
    // ---- the rest [L1][L11][L12][L17]: side shops until 7.23 [F]; one orb effect per hit, lifesteal not adding up and the purge before
    // 7.07 [F]; turrets' armour per enemy hero before 7.20 [F; the amount M]; the Avatar Shard from 7.28 [M]; aspects (facets) and
    // birthright skills (innates) from 7.36 [F]; the ethereal magic weakness (Ghost Scepter −30 magic resistance) [F data 7.42]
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

// [U-692] Share one charge of a supply, never a permanent item or a personal upgrade.
bool dota_shareable(const ItemDef& d) {
    return d.consumed && d.charges && (d.section & kItemSecDota) && allows(Mech::ItemDropping) && dota_rule(K::DotaItemSharing);
}
bool dota_tp_slot(const ItemDef& d) {
    return d.active == ItemActive::Teleport && d.consumed && allows(Mech::ItemBackpack) && dota_rule(K::DotaTpSlot);
}
int dota_bag_end(const ItemDef& d) {
    return (d.drop == 2 || d.aegis) && allows(Mech::ItemBackpack) ? kBootsSlot - std::clamp(dota_rule(K::DotaBackpackSlots), 0, 3) : kBootsSlot;
}

std::int32_t dota_item_price(const ItemDef& d, std::int32_t price) {
    if (!(d.section & kItemSecDota) || d.ward || !allowed().any_section(kSecDota)) return price;
    if (d.active == ItemActive::Ward) return dota_rule(K::DotaObserverCost);
    if (d.active == ItemActive::SentryWard) return dota_rule(K::DotaSentryCost);
    return price;
}

}  // namespace em
