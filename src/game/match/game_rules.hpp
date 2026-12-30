#pragma once
// [U-590] RULE VALUES: one priority for every global number of the game (e.g. the crit damage), ENGINE-EXTRAS [X-290].
// [U-698] The levels are the entering-game pipeline's (match/pipeline.hpp, docs/game-setup.md); the first that sets a value wins:
//   a patch for this champion / a patch      version files  [patch …] blocks, patches/*.txt (rule.<key> = value, when.* conditions)
//   the rules (the server's)                 server.cfg     rules = rule.<key> <value>; …
//   the game mode                            mode preset    rule.<key> <value>
//   the version for one champion             version.txt    rule.<champion>.<key> = value
//   the version: for this map, every map     version.txt    map.<map id>.rule.<key> = value, rule.<key> = value
//   the champion's own value                 .champ         rule.<key> = value
//   the map                                  map file       rule.<key> value   (the map maker: Settings)
//   the game                                 kRules         (the default)
// Values are written in % (175 = × 1.75); kept in hundredths like every stat (17'500).
//
// [U-591] ALLOW LISTS: which stats and mechanics exist in a match. Every stat (StatKey) and mechanic (Mech) belongs to
// one or more sections. A disallowed one is not shown, not available and does not work at all: a stat gets nothing
// from items, skills, loadouts (World::recompute_stats), items that give only disallowed stats are not sold, the code of
// a mechanic does nothing. Levels, the later one wins ([U-698] the pipeline's order): the game (core allowed, the rest not), the map,
// the game version for every map, the game version for this map, the mode preset, the rules (the lobby's rule set, the switched mode
// blocks, the server's lines), the active patches. In each level a section comes first, then single stats / mechanics.
//   map file: allow.<name> 0|1       version.txt: allow.<name> = 0|1 / map.<map id>.allow.<name> = 0|1
//   <name> = a section (kSectionKeys), a stat (kStatKeyNames) or a mechanic (kMechs)
#include <array>
#include <bitset>
#include <climits>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/stats.hpp"
#include "core/status.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/match/modes.hpp"  // [sec-modes]

namespace em {

enum class RuleKey : std::uint16_t {  // ([sec-dota] 16 bits: more than 255 keys)
    CritDamage, SkillCritDamage, VeryDamage, CcCritDamage, EvasionCap, HardCcImmunityMs,
    SizeChampion, SizeMinion, SizeStructure, SizeMonster,  // [U-629] the base size of a kind of unit: its hitbox and its picture together
    LavaFriendly,  // [U-658] lava hurts its caster and allies too: this % of its damage and burn (0 = not at all)
    CombustionBackfire,  // [U-672] a combustion cast broken by a stun / knock-up / silence / displacement blows up on the caster: this % of its damage (0 = it only breaks)
    // [U-679] burning trees in stages (ms): a tree on fire loses its leaves and burns this long (water puts it out), then it is a
    // burnt tree; the leaves of one put out grow back after TreeLeavesMs, a burnt (or broken) tree grows back after TreeRegrowMs
    TreeBurnMs, TreeLeavesMs, TreeRegrowMs,
    // [sec-vision] [U-688] a hidden unit hit shimmers this long (ms; 0 = never), turrets' true sight (units); [U-693] the League ward era (WardEra)
    ShimmerMs, TurretTrueSight, WardEra,
    // [sec-roles] [U-687][U-693] League section: the highest champion level (0 = none, the core game has no cap; a Ridge Guard's
    // trial raises its own by 2) and the eras of the removed League systems (0 = now; each value one older system, lol_roles.hpp)
    LevelCap, LolPositionEra, LolSmiteEra, LolSupportEra, LolJungleItemEra,
    // ---- [sec-dota] [U-692][U-693] the Dota-like section's numbers ("dota.<key>"; their per-patch presets: match/dota_rules.cpp)
    DotaEra,
    DotaRoshanPits, DotaRoshanHp, DotaRoshanHpMin, DotaRoshanArmour, DotaRoshanArmourMin10, DotaRoshanSlam, DotaRoshanSlamMin, DotaRoshanSlamCdMs,
    DotaRoshanRespawnMinS, DotaRoshanRespawnMaxS, DotaAegisS, DotaAegisReviveMs, DotaRoshanDrops,
    DotaRoar, DotaRoarDmg, DotaRoarDmgMin, DotaRoarRadius, DotaRoarAmpPct, DotaRoarMs, DotaRoarCdMs, DotaRoarHpPct,
    DotaBannerS, DotaBannerRadius, DotaBannerHpPct, DotaBannerDmgPct, DotaBannerInvuln, DotaBannerHits, DotaBannerBounty,
    DotaTormentorFirstS, DotaTormentorRespawnS, DotaTormentorBarrier, DotaTormentorRegen, DotaTormentorRegenGrow, DotaTormentorReflectPct,
    DotaTormentorReflectGrow, DotaTormentorRange, DotaTormentorArmour, DotaTormentorMres, DotaTormentorShining, DotaTormentorGold, DotaTormentorXp,
    DotaLotusEveryS, DotaLotusMax, DotaLotusChannelMs,
    DotaWatcherChannelMs, DotaWatcherSight, DotaWatcherS, DotaWatcherRespawnS,
    DotaGateChannelMs, DotaGateMana, DotaGateCdS,
    DotaOutposts, DotaOutpostChannelMs, DotaOutpostInactiveS, DotaOutpostXpMin, DotaOutpostXpEveryS, DotaOutpostTrueSight, DotaOutpostTpMs,
    DotaShrineHeal, DotaShrineHealPct10, DotaShrineMana, DotaShrineGrow, DotaShrineCdS, DotaShrineMs, DotaShrineFirstS, DotaShrineBounty, DotaShrineVulnerable,
    DotaScanRadius, DotaScanMs, DotaScanCdS, DotaScanPit,
    DotaGlyphMs, DotaGlyphCdS, DotaGlyphRefresh, DotaGlyphShots,
    DotaBackdoorPct, DotaBackdoorRegen, DotaBackdoorRange,
    DotaCampEveryS, DotaCampFirstS, DotaCampBox, DotaStackGoldPct, DotaNeutralGrowS, DotaNeutralGrowMax, DotaNeutralGrowPct, DotaNeutralSleep, DotaPullXpPct,
    DotaDenyEnemyXpPct, DotaDenyOwnXpPct, DotaDenyGoldPct, DotaHeroDenyHpPct, DotaTowerDenyHpPct,
    DotaKillGoldBase, DotaKillGoldLvl10, DotaStreakGoldA, DotaStreakGoldB, DotaStreakXp, DotaKillXpBase, DotaKillXpPct, DotaAssistGoldBase,
    DotaAssistNwBase, DotaAssistNwPermille, DotaAssistRange, DotaGpm, DotaBuybackBase, DotaBuybackNwDiv, DotaBuybackLvlSq10, DotaBuybackPerMin,
    DotaBuybackCdS, DotaDeathGoldBase, DotaDeathGoldLvl, DotaDeathGoldNwDiv, DotaRespawnSet, DotaCreepGold, DotaIllusionBounty,
    DotaCourierMode, DotaCourierSpeed, DotaCourierFlySpeed, DotaCourierFlyLevel, DotaCourierFlyS, DotaCourierBurstLevel, DotaCourierBurstMs,
    DotaCourierBurstCdS, DotaCourierShieldLevel, DotaCourierShieldMs, DotaCourierShieldCdS, DotaCourierHits, DotaCourierRespawnS,
    DotaCourierRespawnLvl, DotaCourierBounty, DotaCourierBountyLvl, DotaCourierCost,
    DotaBackpackSlots, DotaBackpackSwapMs, DotaBackpackCdPct, DotaTpSlot,
    DotaObserverStock, DotaObserverStart, DotaObserverRestockS, DotaSentryStock, DotaSentryStart, DotaSentryRestockS, DotaObserverCost,
    DotaSentryCost, DotaObserverS, DotaSentryS, DotaObserverSight, DotaSentryTrueSight, DotaWardLimit,
    DotaEtherealMagicPct, DotaArmourFormula, DotaUam, DotaLifestealAdd, DotaPurge, DotaTowerHeroArmour,
    DotaHpPerStr, DotaIntMana, DotaAgiArmourDiv, DotaIntMres1000, DotaAttrPerks, DotaAttributeBonus,
    DotaNightMs, DotaNightHeroMs, DotaNightBreakMs,
    DotaRuneBag, DotaRuneDdPct, DotaRuneDdAmp, DotaRuneHasteS, DotaRuneHasteCycleS, DotaRuneInvisDr, DotaRuneRegenPct, DotaRuneRegenBreak,
    DotaRuneArcanePct, DotaRuneShieldPct, DotaRuneBountyGold, DotaRuneBountyMin, DotaRuneWisdomXp, DotaRunePowerSpots, DotaBountyRiver,
    DotaWaterRunes, DotaWisdomRunes,
    DotaNeutralItems, DotaNeutralMode, DotaNeutralEra, DotaMadstoneCost,
    DotaSideShops, DotaFacetPicks, DotaShard, DotaRuneWaterHp, DotaRuneWaterMana, DotaTormentors, DotaLotusPools, DotaWatchers, DotaTwinGates, DotaInnates, DotaScanCharges, DotaGlyphCharges, DotaFirstBloodGold,
    DotaRespawnGuard, DotaCasterVisionR, DotaCasterVisionMs, DotaCasterVisionRange,  // [U-695]
    // ---- [U-690][U-693] (sec-smite) the Smite section's numbers (mechanics/smite*.cpp, game/mobs/smite_data.hpp). Seconds / gold / counts
    // are written plain (kept × 100 like every rule value). A timer of 0 = the data table's own value for the era (legacy_era).
    LegacyEra,                                   // [U-693] which era's rows are used: 0 now (Smite 2-like), 1 … 6 older eras
    FuryFirstS, FuryRespawnS, FuryVariant,       // the gold boss; variant 0 by era, 1 gold, 2 the war one, 3 the dread one, 4 random
    GiantFirstS, GiantRespawnS, GiantEnhancedS,  // the fire giant and when its awakened version takes over
    SoloObjFirstS, SoloObjRespawnS,              // the flame seer (the solo-lane objective, its bomb)
    TotemFirstS, TotemRespawnS, TotemUntilS,     // the wind totem (solo lane)
    BuffCampRespawnS, BuffMs, BuffDropMs,        // buff camps: respawn after all died, how long a buff lasts, a dropped buff stays
    PotFirstS, PotRespawnS, PotGold,             // breakable pots / vases
    MoonEveryS,                                  // Smite 2-like moon phases: every this many seconds (0 = none)
    WardMax, WardMs,                             // ward limits (Mech::SmiteWards)
    PhoenixRespawnS, BackdoorPct, TitanHpPerTower, TitanHpPerPhoenix, TitanMitigationPct,  // structures (Mech::SmiteStructures)
    TeleporterFirstS,                            // base teleporters open then (0 = by era)
    Tickets, TicketPerMinion, TicketPerGod, SiegeMinionEvery,  // modes (Mech::SmiteModes): Arena-like tickets (0 = no tickets)
    SiegePoints,                                 // Siege-like: points for a juggernaut (0 = none)
    CaptureSites,                                // Domination-like: points to win by holding capture sites (0 = none)
    StartGold, StartLevel,                       // 0 = the game's own start
    FountainShop, RandomGod, GodRerolls,         // Assault-like: shop only at the start / after a death; random champions with rerolls
    AimConeDeg, AimReachPct,                     // the aimed autoattack's assist (Mech::MouseAttack)
    AspectPicks,                                 // [U-695] Smite 2-like: the aspects a champion picks (where the Smite section is on)
    // ---- [U-710] fountains: the core fountain spirit (mechanics/fountains.cpp; written plain: units, ms, counts, %) …
    GuardianArea, GuardianWakeMs, GuardianSleepMs, GuardianSpeed, GuardianSpeedRamp, GuardianAttacks, GuardianRange, GuardianTruePct,
    GuardianElemPct, GuardianSplashPct, GuardianHitWidth,
    // … and the sections' own fountains: the League-like laser and platform (lol.cpp), the Dota-like fountain's attack and aura
    // (dota.cpp), the Smite-like fountain (smite_rules.cpp)
    LolFountainDamage, LolFountainEveryMs, LolFountainRange, LolFountainHpPct, LolFountainManaPct,
    DotaFountainDamage, DotaFountainBatMs, DotaFountainRange, DotaFountainSplashPct, DotaFountainSplashR, DotaFountainStack, DotaFountainHpPct,
    DotaFountainManaPct, DotaFountainAuraR,
    SmiteFountainPct, SmiteFountainEveryMs, SmiteFountainHpPct, SmiteFountainManaPct,
    // [U-745] the shop: what selling gives back (World::sell_value) — League-like / core (starters and consumables less), the Dota-like
    // section's (full price for a while after buying), the Smite-like section's
    SellPct, SellStarterPct, DotaSellPct, DotaSellFullS, SmiteSellPct,
    // ---- [U-742] the setup parts' numbers (match/setup_parts.hpp: a part's version sets their defaults; core, written plain)
    TurretTarget, TurretHelp, TurretHelpRange, TurretHelpMs, TurretHelpBusy, TurretRampPct, TurretRampMaxPct, TurretRampKeep, TurretRampMs,
    TurretMinionMeleePct, TurretMinionRangedPct, TurretMinionSiegePct, TurretMinionSuperPct,
    TurretPlates, TurretPlateGold, TurretPlatesUntilS, TurretPlateTiers, TurretPlateRange,
    TurretFortifyPct, TurretFortifyS, TurretFortifyTiers, TurretBackdoorPct, TurretBackdoorRange, TurretBackdoorRegen, TurretBackdoorTier,
    TurretBackdoorBuildings,
    FountainKind,
    NexusShoots, NexusHp, NexusRegen, NexusRegenMs, NexusGuard, NexusTitan, NexusRange, NexusRampPct, NexusRampMaxPct, NexusCleavePct, NexusCleaveR,
    HomeguardPct, HomeguardLatePct, HomeguardMaxPct, HomeguardLateS, HomeguardMaxS, HomeguardEndPct, HomeguardLateEndPct, HomeguardFromS, HomeguardMs,
    HomeguardLockMs, HomeguardRestorePct, HomeguardRespawnPct, HomeguardRespawnMs,
    SpawnFirstWaveS, SpawnWaveEveryS, SpawnWave2S, SpawnWave2EveryS, SpawnWave3S, SpawnWave3EveryS,
    SpawnBuffFirstS, SpawnBuffRespawnS, SpawnSmallFirstS, SpawnSmallRespawnS, SpawnBigFirstS, SpawnBigRespawnS, SpawnMinuteCamps,
    MinionPriority, MinionAcquire, MinionHelpRange, MinionHelpMs, MinionChampPct,
    MinionMelee, MinionRanged, MinionSiegeEvery, MinionFirstSiege, MinionSiege2S, MinionSiege2Every, MinionSiegeAllS, MinionSuper,
    MinionSuperAll, MinionSuperReplaces,
    // ---- [U-732] the talent tree (core: every system that has talents on, game/champions/talents.hpp; written plain)
    TalentPoints, TalentLevel, TalentStep, TalentLateLevel,
    // ---- [U-765] autoattacks (core; written plain): the windup of a champion's autoattack whose AutoAttackDef sets none (% of the attack
    // time: melee, ranged); how far beyond its range a started swing still lands (units; 10 000 = it always completes) in the core and
    // League-like hitbox systems, the Dota-like one, the Smite-like one
    AttackWindupMelee, AttackWindupRanged, AttackSwingHold, DotaSwingHold, SmiteSwingHold,
    DotaStandardEvery, DotaStandardFirst, DotaItemSharing, DotaMintGpm,  // [U-692][U-693]
    // Optional wave defaults, appended to preserve existing rule indices.
    MinionMoveSpeed,
    MinionMeleeRate, MinionMeleeContact, MinionMeleeAcquire,
    MinionRangedRate, MinionRangedContact, MinionRangedAcquire,
    MinionSiegeRate, MinionSiegeContact, MinionSiegeAcquire,
    MinionSuperRate, MinionSuperContact, MinionSuperAcquire,
    Count
};
struct RuleInfo {
    const char* key;    // the name in the files
    const char* title;  // what the makers show
    std::int32_t def, lo, hi;  // hundredths
};
inline constexpr std::int32_t kUnlimitedSwingHold = 10'000;
inline constexpr RuleInfo kRules[] = {
    {"crit_damage", "Critical autoattack damage %", 17'500, 10'000, 50'000},
    {"skill_crit_damage", "Critical skill damage %", 15'000, 10'000, 50'000},
    {"very_damage", "\"Very\" hits %", 20'000, 10'000, 50'000},
    {"cc_crit_damage", "Critical crowd control %", 15'000, 10'000, 50'000},
    {"evasion_cap", "Highest evasion %", 9'000, 0, 10'000},
    {"cc_immunity_ms", "Smite-like: no hard CC this long after one (ms)", 300'000, 0, 1'000'000},  // [U-614] (written in ms)
    {"size_champion", "Champion size %", 30'000, 1'000, 60'000},    // [U-629] champions ×3
    {"size_minion", "Minion size %", 20'000, 1'000, 60'000},        // minions (and summoned units) ×2
    {"size_structure", "Building size %", 20'000, 1'000, 60'000},   // turrets, inhibitors, the Nation Shrine ×2
    {"size_monster", "Jungle monster size %", 30'000, 1'000, 60'000},  // jungle monsters and bosses ×3
    {"lava_friendly_pct", "Own / allied lava damage %", 10'000, 0, 10'000},  // [U-658] (the caster's champion may set its own)
    {"combustion_backfire_pct", "Combustion backfire damage %", 10'000, 0, 10'000},  // [U-672] (the caster's champion may set its own)
    {"tree_burn_ms", "A tree burns before it falls (ms)", std::int32_t(elements::kTreeFireMs * 100), 50'000, 6'000'000},  // [U-679] (written in ms)
    {"tree_leaves_ms", "Burnt leaves grow back after (ms)", std::int32_t(elements::kTreeLeavesMs * 100), 100'000, 60'000'000},
    {"tree_regrow_ms", "A burnt or broken tree grows back after (ms)", std::int32_t(elements::kTreeRegrowMs * 100), 100'000, 60'000'000},
    {"shimmer_ms", "A hidden unit hit shimmers (ms)", 60'000, 0, 500'000},                     // [sec-vision] [U-688] 0.6 s [S]
    {"turret_true_sight", "Turrets see hidden units within", 70'000, 0, 300'000},             // (written in units)
    {"ward_era", "League wards of the era (0 now, 1 S6-8, 2 S5-6, 3 S3-5, 4 S1-3)", 0, 0, 400},  // [U-693] (written as the number)
    // [sec-roles] [U-687][U-693] (written as plain numbers: level_cap = 18, lol_smite_era = 2)
    {"level_cap", "Highest champion level (0 = none)", 0, 0, 10'000},
    {"lol_position_era", "League: positions era (0 trials, 1 lane-swap checks, 2 free lanes)", 0, 0, 200},
    {"lol_smite_era", "League: Spirit Strike era (0 now … 3 by level)", 0, 0, 300},
    {"lol_support_era", "League: support item era (0 atlas, 1 bulwark token, 2 seer's pebble)", 0, 0, 200},
    {"lol_jungle_item_era", "League: jungle item era (0 hatchlings … 4 swamp spirit stone)", 0, 0, 400},
    // ---- [sec-dota] [U-692][U-693] the Dota-like section (written plain: counts, gold, ms, s; "x10" = tenths). The default = the
    // current patch; dota.era picks a patch's preset for every one of them (dota_rules.cpp) unless a level sets it itself.
#define EM_D(key, title, def, lo, hi) {"dota." key, title, std::int32_t(def) * 100, std::int32_t(lo) * 100, std::int32_t(hi) * 100}
    EM_D("era", "Dota-like era (0 now, 688 = 6.88, 700, 707, 720, 723, 728, 731, 733, 735, 736, 738, 740, 742)", 0, 0, 999),
    EM_D("roshan_pits", "Ancient Colossus: pits (1 one, 2 day + night)", 2, 1, 2),
    EM_D("roshan_hp", "Ancient Colossus: base health", 6'000, 100, 50'000),
    EM_D("roshan_hp_min", "Ancient Colossus: health per minute", 130, 0, 2'000),
    EM_D("roshan_armour", "Ancient Colossus: armour (Dota points)", 30, 0, 200),
    EM_D("roshan_armour_min10", "Ancient Colossus: armour per minute (tenths)", 4, 0, 100),
    EM_D("roshan_slam", "Ancient Colossus: slam damage", 70, 0, 2'000),
    EM_D("roshan_slam_min", "Ancient Colossus: slam damage per minute", 10, 0, 200),
    EM_D("roshan_slam_cd_ms", "Ancient Colossus: slam every (ms)", 10'000, 500, 60'000),
    EM_D("roshan_respawn_min_s", "Ancient Colossus: back after at least (s)", 480, 10, 3'600),
    EM_D("roshan_respawn_max_s", "Ancient Colossus: back after at most (s)", 660, 10, 3'600),
    EM_D("aegis_s", "Spirit Cloak of Rebirth lasts (s; 0 = until used)", 300, 0, 3'600),
    EM_D("aegis_revive_ms", "Spirit Cloak: revive after (ms)", 5'000, 0, 60'000),
    EM_D("roshan_drops", "Ancient Colossus drops (1 = 6.88, 2 = 7.07, 3 = 7.33, 4 = 7.35, 5 = 7.37, 6 = 7.38+)", 6, 1, 6),
    EM_D("roar", "Ancient Colossus: Roar of Retribution (0 / 1)", 1, 0, 1),
    EM_D("roar_dmg", "Roar of Retribution: damage", 50, 0, 2'000),
    EM_D("roar_dmg_min", "Roar of Retribution: damage per minute", 10, 0, 200),
    EM_D("roar_radius", "Roar of Retribution: radius", 600, 0, 3'000),
    EM_D("roar_amp_pct", "Roar of Retribution: more damage taken %", 25, 0, 200),
    EM_D("roar_ms", "Roar of Retribution: lasts (ms)", 12'000, 0, 60'000),
    EM_D("roar_cd_ms", "Roar of Retribution: every (ms)", 60'000, 1'000, 120'000),
    EM_D("roar_hp_pct", "Roar of Retribution: below health %", 85, 0, 100),
    EM_D("banner_s", "Nation Banner lasts (s)", 120, 1, 1'800),
    EM_D("banner_radius", "Nation Banner: radius", 600, 50, 3'000),
    EM_D("banner_hp_pct", "Nation Banner: minion health %", 0, 0, 500),
    EM_D("banner_dmg_pct", "Nation Banner: minion damage %", 0, 0, 500),
    EM_D("banner_invuln", "Nation Banner: minions cannot be hurt (0 / 1)", 1, 0, 1),
    EM_D("banner_hits", "Nation Banner: champion hits that break it", 6, 1, 100),
    EM_D("banner_bounty", "Nation Banner: gold for breaking it", 200, 0, 5'000),
    EM_D("tormentor_first_s", "Spirit Idol: first at (s)", 1'200, 0, 7'200),
    EM_D("tormentor_respawn_s", "Spirit Idol: back after (s)", 600, 10, 3'600),
    EM_D("tormentor_barrier", "Spirit Idol: barrier", 2'500, 1, 100'000),
    EM_D("tormentor_regen", "Spirit Idol: barrier regeneration / s", 100, 0, 10'000),
    EM_D("tormentor_regen_grow", "Spirit Idol: + regeneration per return", 100, 0, 10'000),
    EM_D("tormentor_reflect_pct", "Spirit Idol: damage reflected %", 90, 0, 500),
    EM_D("tormentor_reflect_grow", "Spirit Idol: + reflected % per return", 20, 0, 500),
    EM_D("tormentor_range", "Spirit Idol: reflection range", 1'200, 0, 5'000),
    EM_D("tormentor_armour", "Spirit Idol: armour (Dota points)", 20, 0, 200),
    EM_D("tormentor_mres", "Spirit Idol: magic resistance %", 55, 0, 100),
    EM_D("tormentor_shining", "Spirit Idol: The Shining damage / s", 30, 0, 5'000),
    EM_D("tormentor_gold", "Spirit Idol: gold each (all have the shard)", 280, 0, 5'000),
    EM_D("tormentor_xp", "Spirit Idol: XP each (all have the shard)", 280, 0, 5'000),
    EM_D("lotus_every_s", "Spirit Lotus Pond: a lotus every (s)", 180, 1, 3'600),
    EM_D("lotus_max", "Spirit Lotus Pond: lotuses kept", 6, 1, 50),
    EM_D("lotus_channel_ms", "Spirit Lotus Pond: picking one takes (ms)", 1'000, 100, 30'000),
    EM_D("watcher_channel_ms", "Eye of Wan Shi Tong: channel (ms)", 1'000, 100, 30'000),
    EM_D("watcher_sight", "Eye of Wan Shi Tong: sight", 800, 0, 5'000),
    EM_D("watcher_s", "Eye of Wan Shi Tong: watches for (s)", 420, 1, 3'600),
    EM_D("watcher_respawn_s", "Eye of Wan Shi Tong: back after (s)", 120, 1, 3'600),
    EM_D("gate_channel_ms", "Spirit Gates: channel (ms)", 4'000, 100, 30'000),
    EM_D("gate_mana", "Spirit Gates: mana cost", 30, 0, 2'000),
    EM_D("gate_cd_s", "Spirit Gates: wait between uses (s)", 0, 0, 600),
    EM_D("outposts", "Watchtower Camps (0 / 1)", 1, 0, 1),
    EM_D("outpost_channel_ms", "Watchtower Camp: capture channel (ms)", 6'000, 100, 60'000),
    EM_D("outpost_inactive_s", "Watchtower Camp: cannot be taken before (s)", 600, 0, 7'200),
    EM_D("outpost_xp_min", "Watchtower Camp: XP per minute of the match", 0, 0, 1'000),
    EM_D("outpost_xp_every_s", "Watchtower Camp: XP every (s)", 300, 10, 3'600),
    EM_D("outpost_truesight", "Watchtower Camp: true sight radius", 0, 0, 3'000),
    EM_D("outpost_tp_ms", "Watchtower Camp: teleport to it (ms)", 4'000, 0, 60'000),
    EM_D("shrine_heal", "Shrine: health / s", 60, 0, 5'000),
    EM_D("shrine_heal_pct10", "Shrine: max health tenths of % / s", 25, 0, 1'000),
    EM_D("shrine_mana", "Shrine: resource / s", 30, 0, 5'000),
    EM_D("shrine_grow", "Shrine: + health / s per minute", 0, 0, 100),
    EM_D("shrine_cd_s", "Shrine: rests (s)", 300, 1, 3'600),
    EM_D("shrine_ms", "Shrine: heals for (ms)", 5'000, 100, 60'000),
    EM_D("shrine_first_s", "Shrine: ready at (s)", 300, 0, 3'600),
    EM_D("shrine_bounty", "Shrine: gold to each enemy when broken", 0, 0, 5'000),
    EM_D("shrine_vulnerable", "Shrine: attackable when the tier 2 turrets fell (0 / 1)", 0, 0, 1),
    EM_D("scan_radius", "Spirit Sight: radius", 900, 100, 5'000),
    EM_D("scan_ms", "Spirit Sight: lasts (ms)", 8'000, 100, 60'000),
    EM_D("scan_cd_s", "Spirit Sight: a charge comes back after (s)", 210, 1, 3'600),
    EM_D("scan_pit", "Spirit Sight sees into the Colossus pit (0 / 1)", 1, 0, 1),
    EM_D("glyph_ms", "Glyph: structures safe for (ms)", 7'000, 100, 60'000),
    EM_D("glyph_cd_s", "Glyph: a charge comes back after (s)", 360, 1, 3'600),
    EM_D("glyph_refresh", "Glyph refreshed by (0 nothing, 1 first tier 1 turret, 2 first inhibitor)", 0, 0, 2),
    EM_D("glyph_shots", "Glyph: targets a turret hits at once", 4, 1, 10),
    EM_D("backdoor_pct", "Nation Shield: less damage %", 50, 0, 100),
    EM_D("backdoor_regen", "Nation Shield: health back / s", 90, 0, 5'000),
    EM_D("backdoor_range", "Nation Shield: off with enemy minions within", 900, 0, 5'000),
    EM_D("camp_every_s", "Camps: spawn every (s)", 60, 5, 3'600),
    EM_D("camp_first_s", "Camps: first at (s)", 60, 0, 3'600),
    EM_D("camp_box", "Camps: spawn box radius", 350, 50, 2'000),
    EM_D("stack_gold_pct", "Camps: the stacker's share %", 30, 0, 100),
    EM_D("neutral_grow_s", "Neutral creeps grow every (s; 0 = never)", 450, 0, 3'600),
    EM_D("neutral_grow_max", "Neutral creeps grow at most (times)", 30, 0, 200),
    EM_D("neutral_grow_pct", "Neutral creeps: + health / damage % per growth", 3, 0, 100),
    EM_D("neutral_sleep", "Neutral creeps sleep at night (0 / 1)", 0, 0, 1),
    EM_D("pull_xp_pct", "Lane minions killed by monsters: XP %", 100, 0, 100),
    EM_D("deny_enemy_xp_pct", "Denied minion: enemy XP %", 50, 0, 100),
    EM_D("deny_own_xp_pct", "Denied minion: denier XP %", 0, 0, 100),
    EM_D("deny_gold_pct", "Denied minion: denier gold %", 0, 0, 100),
    EM_D("hero_deny_hp_pct", "Champions deniable below health % (0 = never)", 25, 0, 100),
    EM_D("tower_deny_hp_pct", "Turrets deniable below health %", 10, 0, 100),
    EM_D("kill_gold_base", "Champion kill: base gold", 100, 0, 5'000),
    EM_D("kill_gold_lvl10", "Champion kill: gold per level (tenths)", 100, 0, 1'000),
    EM_D("streak_gold_a", "Kill streak gold: a × streak²", 5, 0, 100),
    EM_D("streak_gold_b", "Kill streak gold: b × streak", 5, 0, 500),
    EM_D("streak_xp", "Kill streak XP (0 / 1)", 1, 0, 1),
    EM_D("kill_xp_base", "Champion kill: base XP", 40, 0, 5'000),
    EM_D("kill_xp_pct", "Champion kill: % of the victim's XP", 14, 0, 100),
    EM_D("assist_gold_base", "Assist gold: base", 15, 0, 5'000),
    EM_D("assist_nw_base", "Assist gold: shared base", 50, 0, 5'000),
    EM_D("assist_nw_permille", "Assist gold: per mille of the victim's net worth", 37, 0, 1'000),
    EM_D("assist_range", "Assist gold: range", 1'500, 0, 10'000),
    EM_D("gpm", "Gold per minute for everybody", 90, 0, 1'000),
    EM_D("buyback_base", "Buyback: base gold", 200, 0, 10'000),
    EM_D("buyback_nw_div", "Buyback: + net worth / this (0 none)", 13, 0, 1'000),
    EM_D("buyback_lvl_sq10", "Buyback: + level² × this (tenths)", 0, 0, 1'000),
    EM_D("buyback_per_min", "Buyback: + gold per minute of the match", 0, 0, 1'000),
    EM_D("buyback_cd_s", "Buyback: cooldown (s)", 480, 0, 3'600),
    EM_D("death_gold_base", "Gold lost on death: base", 0, 0, 5'000),
    EM_D("death_gold_lvl", "Gold lost on death: per level", 0, 0, 500),
    EM_D("death_gold_nw_div", "Gold lost on death: + net worth / this (0 none)", 40, 0, 1'000),
    EM_D("respawn_set", "Respawn times (0 the game's, 1 = 6.88, 2 = 7.07, 3 = 7.20, 4 = now)", 4, 0, 4),
    EM_D("creep_gold", "Dota-like lane minion gold and XP (0 / 1)", 1, 0, 1),
    EM_D("illusion_bounty", "Illusions: gold and XP (+ level)", 5, 0, 500),
    EM_D("courier_mode", "Courier: 0 one each, 1 one per team", 0, 0, 1),
    EM_D("courier_speed", "Courier: speed", 290, 50, 2'000),
    EM_D("courier_fly_speed", "Courier: flying speed", 290, 50, 2'000),
    EM_D("courier_fly_level", "Courier flies from the owner's level", 5, 0, 30),
    EM_D("courier_fly_s", "Courier flies from (s; 0 = by level)", 0, 0, 3'600),
    EM_D("courier_burst_level", "Courier speed burst from level", 10, 0, 30),
    EM_D("courier_burst_ms", "Courier speed burst lasts (ms)", 6'000, 0, 60'000),
    EM_D("courier_burst_cd_s", "Courier speed burst cooldown (s)", 120, 1, 3'600),
    EM_D("courier_shield_level", "Courier shield from level", 20, 0, 30),
    EM_D("courier_shield_ms", "Courier shield lasts (ms)", 2'000, 0, 60'000),
    EM_D("courier_shield_cd_s", "Courier shield cooldown (s)", 200, 1, 3'600),
    EM_D("courier_hits", "Courier dies to (0 its health, 1 = 1 melee / 2 ranged champion / 6 other hits)", 1, 0, 1),
    EM_D("courier_respawn_s", "Courier back after (s)", 45, 1, 3'600),
    EM_D("courier_respawn_lvl", "Courier back after: + s per owner level", 5, 0, 100),
    EM_D("courier_bounty", "Courier: gold for killing it", 25, 0, 5'000),
    EM_D("courier_bounty_lvl", "Courier: + gold per owner level", 5, 0, 500),
    EM_D("courier_cost", "Courier: price (0 free)", 0, 0, 5'000),
    EM_D("backpack_slots", "Backpack slots (0 none, up to 3)", 3, 0, 3),
    EM_D("backpack_swap_ms", "Backpack: item waits after coming out (ms)", 6'000, 0, 60'000),
    EM_D("backpack_cd_pct", "Backpack: cooldowns run at %", 50, 0, 100),
    EM_D("tp_slot", "Teleport scroll slot (0 / 1)", 1, 0, 1),
    EM_D("observer_stock", "Owl Totem: shop stock", 4, 0, 50),
    EM_D("observer_start", "Owl Totem: stock at the start", 2, 0, 50),
    EM_D("observer_restock_s", "Owl Totem: one more every (s)", 135, 1, 3'600),
    EM_D("sentry_stock", "Truth Totem: shop stock", 8, 0, 50),
    EM_D("sentry_start", "Truth Totem: stock at the start", 3, 0, 50),
    EM_D("sentry_restock_s", "Truth Totem: one more every (s)", 70, 1, 3'600),
    EM_D("observer_cost", "Owl Totem: price", 0, 0, 1'000),
    EM_D("sentry_cost", "Truth Totem: price", 50, 0, 1'000),
    EM_D("observer_s", "Owl Totem lasts (s)", 360, 1, 3'600),
    EM_D("sentry_s", "Truth Totem lasts (s)", 420, 1, 3'600),
    EM_D("observer_sight", "Owl Totem: sight", 1'600, 0, 5'000),
    EM_D("sentry_truesight", "Truth Totem: true sight", 1'050, 0, 5'000),
    EM_D("ward_limit", "Wards a team may have placed (0 any)", 0, 0, 100),
    EM_D("ethereal_magic_pct", "Ethereal: more magic damage taken %", 30, 0, 300),
    EM_D("armour_formula", "Armour formula (0 the game's = Dota's 0.06 one, 2 Dota 7.20 … 7.26, 3 Dota 7.07)", 0, 0, 3),
    EM_D("uam", "Only one orb effect per autoattack (0 / 1)", 0, 0, 1),
    EM_D("lifesteal_add", "Lifesteal of several items adds up (0 / 1)", 1, 0, 1),
    EM_D("purge", "Draining Blade's active: 0 now, 1 the old purge", 0, 0, 1),
    EM_D("tower_hero_armour", "Turrets: + armour per enemy champion near", 0, 0, 100),
    EM_D("hp_per_str", "Strength: health per point", 22, 0, 100),
    EM_D("int_mana", "Intelligence: mana per point", 12, 0, 100),
    EM_D("agi_armour_div", "Agility: points per armour", 6, 1, 100),
    EM_D("int_mres1000", "Intelligence: magic resistance per point (thousandths of %)", 125, 0, 1000),
    EM_D("attr_perks", "Attribute perks of 7.07 (0 / 1)", 0, 0, 1),
    EM_D("attribute_bonus", "Attribute Bonus skill point (0 / 1)", 0, 0, 1),
    EM_D("night_ms", "Night: + move speed of every unit", 0, 0, 500),
    EM_D("night_hero_ms", "Night: + move speed of champions", 0, 0, 500),
    EM_D("night_break_ms", "Night speed stops after a fight for (ms)", 5'000, 0, 60'000),
    EM_D("rune_bag", "Power runes: none again until all came (0 / 1)", 1, 0, 1),
    EM_D("rune_dd_pct", "Amplify rune: + attack %", 80, 0, 500),
    EM_D("rune_dd_amp", "Amplify rune: + skill power %", 15, 0, 500),
    EM_D("rune_haste_s", "Haste rune lasts (s)", 22, 1, 600),
    EM_D("rune_haste_cycle_s", "Haste rune: + s per rune cycle", 3, 0, 60),
    EM_D("rune_invis_dr", "Invisibility rune: less damage taken %", 0, 0, 100),
    EM_D("rune_regen_pct", "Regeneration rune: % health and mana / s", 6, 0, 100),
    EM_D("rune_regen_break", "Regeneration rune ends on damage (0 = it drops to 1 % / s, 1 = it ends)", 0, 0, 1),
    EM_D("rune_arcane_pct", "Arcane rune: shorter cooldowns %", 25, 0, 90),
    EM_D("rune_shield_pct", "Shield rune: % of max health", 50, 0, 500),
    EM_D("rune_bounty_gold", "Bounty rune: gold", 40, 0, 5'000),
    EM_D("rune_bounty_min", "Bounty rune: + gold per minute (tenths)", 15, 0, 100),
    EM_D("rune_wisdom_xp", "Wisdom rune: XP per period", 280, 0, 10'000),
    EM_D("rune_power_spots", "Power runes at once (1 one spot, 2 every spot)", 1, 1, 2),
    EM_D("bounty_river", "Bounty runes at the power spots too (0 / 1)", 0, 0, 1),
    EM_D("water_runes", "Water runes (0 / 1)", 1, 0, 1),
    EM_D("wisdom_runes", "Wisdom runes (0 / 1)", 1, 0, 1),
    EM_D("neutral_items", "Neutral items (0 / 1)", 1, 0, 1),
    EM_D("neutral_mode", "Neutral items go (0 by the section, 1 into the slot, 2 onto the ground)", 0, 0, 2),
    EM_D("neutral_era", "Neutral items: 0 flat chance, 1 = 7.23 drops, 2 tokens, 3 Spirit Stones", 3, 0, 3),
    EM_D("madstone_cost", "Spirit Stones for a tier 1 neutral item (twice that for higher tiers)", 5, 1, 100),
    EM_D("side_shops", "Side shops (0 / 1)", 0, 0, 1),
    EM_D("facet_picks", "Aspects picked in a Dota-like match (0 none)", 1, 0, 6),
    EM_D("shard", "Avatar Shard (0 / 1)", 1, 0, 1),
    EM_D("rune_water_hp", "Water rune: health", 40, 0, 5'000),
    EM_D("rune_water_mana", "Water rune: mana", 80, 0, 5'000),
    EM_D("tormentors", "Spirit Idols (0 / 1)", 1, 0, 1),
    EM_D("lotus_pools", "Spirit Lotus Ponds (0 / 1)", 1, 0, 1),
    EM_D("watchers", "Eyes of Wan Shi Tong (0 / 1)", 1, 0, 1),
    EM_D("twin_gates", "Spirit Gates (0 / 1)", 1, 0, 1),
    EM_D("innates", "Birthright skills (0 / 1)", 1, 0, 1),
    EM_D("scan_charges", "Spirit Sight: charges", 2, 1, 5),
    EM_D("glyph_charges", "Glyph: charges", 2, 1, 5),
    EM_D("first_blood_gold", "First blood: more gold", 135, 0, 5'000),
    EM_D("respawn_guard", "Born in the fountain with an enemy in the base: unhurt until it acts (0 / 1)", 1, 0, 1),  // [U-695] 7.31 [F]
    // [U-695] caster vision [S5 Liquipedia Vision, read by core-elev: docs/elevation-systems.md]
    EM_D("caster_vision_r", "Caster vision: the attacked side sees around the attacker (radius; 0 none)", 150, 0, 2'000),
    EM_D("caster_vision_ms", "Caster vision: lasts (ms)", 2'000, 0, 30'000),
    EM_D("caster_vision_range", "Caster vision: only within this of the target", 1'800, 0, 20'000),
#undef EM_D
    // [U-690][U-693] (sec-smite) Smite section
    {"legacy_era", "Smite-like era (0 now, 1 S1-2, 2 S3, 3 S4, 4 S5-6, 5 S7-8, 6 Y9-12)", 0, 0, 600},
    {"fury_first_s", "Gold boss first appears (s, 0 = by era)", 0, 0, 360'000},
    {"fury_respawn_s", "Gold boss comes back after (s, 0 = by era)", 0, 0, 360'000},
    {"fury_variant", "Gold boss kind (0 by era, 1 gold, 2 war, 3 dread, 4 random)", 0, 0, 400},
    {"giant_first_s", "Fire giant first appears (s, 0 = by era)", 0, 0, 360'000},
    {"giant_respawn_s", "Fire giant comes back after (s, 0 = by era)", 0, 0, 360'000},
    {"giant_enhanced_s", "Awakened fire giant from (s, 0 = by era)", 0, 0, 720'000},
    {"solo_obj_first_s", "Flame seer first appears (s, 0 = by era)", 0, 0, 360'000},
    {"solo_obj_respawn_s", "Flame seer comes back after (s, 0 = by era)", 0, 0, 360'000},
    {"totem_first_s", "Wind totem first appears (s, 0 = by era)", 0, 0, 360'000},
    {"totem_respawn_s", "Wind totem comes back after (s, 0 = by era)", 0, 0, 360'000},
    {"totem_until_s", "Wind totem stays until (s, 0 = by era)", 0, 0, 720'000},
    {"buff_camp_respawn_s", "Buff camps come back after (s, 0 = by era)", 0, 0, 360'000},
    {"buff_ms", "A camp buff lasts (ms, 0 = by era)", 0, 0, 120'000'000},
    {"buff_drop_ms", "A dropped buff stays on the ground (ms)", 3'000'000, 0, 30'000'000},
    {"pot_first_s", "Pots and vases appear at (s)", 1'500, 0, 360'000},
    {"pot_respawn_s", "A broken pot comes back after (s, 0 = never)", 12'000, 0, 360'000},
    {"pot_gold", "Gold from a pot", 1'000, 0, 100'000},
    {"moon_every_s", "Moon phases every (s, 0 = none)", 36'000, 0, 360'000},
    {"ward_max", "Wards placed at once per champion (0 = no limit)", 200, 0, 2'000},
    {"ward_ms", "A ward lasts (ms)", 18'000'000, 100'000, 120'000'000},
    {"phoenix_respawn_s", "A phoenix comes back after (s, 0 = never)", 24'000, 0, 360'000},
    {"backdoor_pct", "Backdoor protection: less damage with no attacking minions near %", 5'000, 0, 10'000},
    {"titan_hp_per_tower", "Titan loses this much max HP per fallen tower", 14'000, 0, 1'000'000},
    {"titan_hp_per_phoenix", "Titan loses this much max HP per fallen phoenix", 43'000, 0, 1'000'000},
    {"titan_mitigation_pct", "Titan: less damage per own structure standing % (0 = by era)", 0, 0, 2'000},
    {"teleporter_first_s", "Base teleporters open at (s, 0 = by era)", 0, 0, 360'000},
    {"tickets", "Tickets per team (0 = no tickets)", 0, 0, 1'000'000},
    {"ticket_per_minion", "Tickets a minion kill takes", 100, 0, 10'000},
    {"ticket_per_god", "Tickets a champion kill takes", 500, 0, 10'000},
    {"siege_minion_every", "A siege beast every this many champion kills (0 = none)", 1'000, 0, 10'000},
    {"siege_points", "Points for a siege golem (0 = none)", 0, 0, 1'000'000},
    {"capture_sites", "Points to win by holding capture sites (0 = none)", 0, 0, 1'000'000},
    {"start_gold", "Starting gold (0 = the game's)", 0, 0, 10'000'000},
    {"start_level", "Starting level (0 = the game's)", 0, 0, 2'000},
    {"fountain_shop", "Shop only at the start and after a death (no going home)", 0, 0, 100},
    {"random_god", "Random champions", 0, 0, 100},
    {"god_rerolls", "Rerolls of a random champion", 100, 0, 1'000},
    {"aim_cone_deg", "Aim assist cone (degrees)", 600, 0, 4'500},
    {"aim_reach_pct", "Aim assist reach (% of the attack range)", 12'500, 10'000, 30'000},
    {"aspect_picks", "Smite-like: aspects a champion picks", 100, 0, 600},  // [U-695] [S dotesports: one aspect per god]
    // [U-710] the core fountain spirit (the user's numbers, SPEC U-710)
    {"guardian_area", "Fountain spirit: wakes when an enemy comes this near its fountain (units)", 70'000, 0, 500'000},
    {"guardian_wake_ms", "Fountain spirit: grows awake in (ms)", 100'000, 0, 6'000'000},
    {"guardian_sleep_ms", "Fountain spirit: shrinks asleep at home in (ms)", 300'000, 0, 6'000'000},
    {"guardian_speed", "Fountain spirit: move speed (0 = the slowest champion's)", 0, 0, 300'000},
    {"guardian_speed_ramp", "Fountain spirit: more move speed each second of a chase", 3'000, 0, 100'000},
    {"guardian_attacks", "Fountain spirit: autoattacks per second", 133, 10, 1'000},
    {"guardian_range", "Fountain spirit: autoattack reach from its middle (units)", 25'000, 0, 300'000},
    {"guardian_true_pct", "Fountain spirit: true damage, % of the max health", 1'000, 0, 10'000},
    {"guardian_elem_pct", "Fountain spirit: elemental damage, % of the max health", 5'000, 0, 10'000},
    {"guardian_splash_pct", "Fountain spirit: damage to the others in the hit area %", 6'667, 0, 10'000},
    {"guardian_hit_width", "Fountain spirit: hit area as wide as this many champions in a line", 300, 0, 2'000},
    // [U-710] the League-like fountain [S wiki.leagueoflegends.com Nexus_Obelisk, Fountain (V25.07): 1000 true damage twice a second,
    // 1250 range; the platform 8 % health and 10 % mana a second]
    {"lol_fountain_damage", "League-like fountain laser: damage a shot", 100'000, 0, 10'000'000},
    {"lol_fountain_every_ms", "League-like fountain laser: a shot every (ms)", 50'000, 5'000, 1'000'000},
    {"lol_fountain_range", "League-like fountain laser: range (units)", 125'000, 0, 500'000},
    {"lol_fountain_hp_pct", "League-like fountain: health a second, % of the max", 800, 0, 10'000},
    {"lol_fountain_mana_pct", "League-like fountain: mana a second, % of the max", 1'000, 0, 10'000},
    // [U-710] the Dota-like fountain (the audit's open item 59) [S liquipedia.net/dota2/Fountain (7.42): 300 damage (290-310), base attack
    // time 0.15, range 1200, 25 % splash in 250, +3 damage a hit on the same target (12 s); Rejuvenation Aura 1200: 5 % health, 6 % mana a second]
    {"dota.fountain_damage", "Dota-like fountain: attack damage", 30'000, 0, 1'000'000},
    {"dota.fountain_bat_ms", "Dota-like fountain: an attack every (ms)", 15'000, 1'000, 1'000'000},
    {"dota.fountain_range", "Dota-like fountain: attack range (units)", 120'000, 0, 500'000},
    {"dota.fountain_splash_pct", "Dota-like fountain: splash damage %", 2'500, 0, 10'000},
    {"dota.fountain_splash_r", "Dota-like fountain: splash radius (units)", 25'000, 0, 200'000},
    {"dota.fountain_stack", "Dota-like fountain: more damage each hit on the same target (12 s)", 300, 0, 100'000},
    {"dota.fountain_hp_pct", "Dota-like fountain aura: health a second, % of the max", 500, 0, 10'000},
    {"dota.fountain_mana_pct", "Dota-like fountain aura: mana a second, % of the max", 600, 0, 10'000},
    {"dota.fountain_aura_r", "Dota-like fountain aura: radius (units)", 120'000, 0, 500'000},
    // [U-710] the Smite-like fountain [S smite.fandom.com/wiki/Structures (search text): it hurts enemy gods, true damage, 35 % of their
    // health a second as we read it; wiki.smite2.com Open Beta 5: ticks every 0.2 s; the heal and mana numbers are ours (not found)]
    {"smite_fountain_pct", "Smite-like fountain: true damage to enemies a second, % of their max health", 3'500, 0, 10'000},
    {"smite_fountain_every_ms", "Smite-like fountain: a tick every (ms)", 20'000, 5'000, 1'000'000},
    {"smite_fountain_hp_pct", "Smite-like fountain: health a second, % of the max", 1'000, 0, 10'000},
    {"smite_fountain_mana_pct", "Smite-like fountain: mana a second, % of the max", 1'000, 0, 10'000},
    // [U-745] selling [S wiki.leagueoflegends.com Gold: 70 %, 40 % for starters, potions, elixirs; liquipedia.net/dota2/Item_Selling: 50 %,
    // the full price for 10 s after buying; smite.fandom.com/wiki/Items: 66 %] (research/shop-league.md 6, 13)
    {"sell_pct", "Selling an item gives back %", 7'000, 0, 10'000},
    {"sell_starter_pct", "Selling a starter item or a consumable gives back %", 4'000, 0, 10'000},
    {"dota.sell_pct", "Dota-like: selling an item gives back %", 5'000, 0, 10'000},
    {"dota.sell_full_s", "Dota-like: the full price back this long after buying (s)", 1'000, 0, 60'000},
    {"smite_sell_pct", "Smite-like: selling an item gives back %", 6'600, 0, 10'000},
    // [U-742] the setup parts (written plain; the defaults are the game's own rules as before: a part's version changes them,
    // research/setup-history.md has every version's numbers and sources)
#define EM_P(key, title, def, lo, hi) {key, title, std::int32_t(def) * 100, std::int32_t(lo) * 100, std::int32_t(hi) * 100}
    EM_P("turret.target", "Turret targets (0 minions first, 1 League: siege > melee > ranged > champions, 2 the closest of any kind)", 0, 0, 2),
    EM_P("turret.help", "Turret: a champion hurting an allied champion becomes its target (0 / 1)", 1, 0, 1),
    EM_P("turret.help_range", "Turret: answers a call for help from this near (units)", 900, 0, 5'000),
    EM_P("turret.help_ms", "Turret: a call for help holds (ms; 0 = until the target dies or leaves)", 0, 0, 60'000),
    EM_P("turret.help_busy", "Turret: shooting a champion, it ignores calls for help (0 / 1)", 0, 0, 1),
    EM_P("turret.ramp_pct", "Turret: more damage each shot in a row on a champion %", 40, 0, 500),
    EM_P("turret.ramp_max_pct", "Turret: more damage on a champion at most %", 120, 0, 1'000),
    EM_P("turret.ramp_keep", "Turret: the heat stays when it switches champion (0 / 1)", 0, 0, 1),
    EM_P("turret.ramp_ms", "Turret: the heat ends this long after its last shot on a champion (ms; 0 = never)", 0, 0, 60'000),
    EM_P("turret.minion_melee_pct", "Turret shot on a melee minion, % of its max health (0 = its attack)", 45, 0, 100),
    EM_P("turret.minion_ranged_pct", "Turret shot on a ranged minion, % of its max health (0 = its attack)", 70, 0, 100),
    EM_P("turret.minion_siege_pct", "Turret shot on a siege minion, % of its max health (0 = its attack)", 14, 0, 100),
    EM_P("turret.minion_super_pct", "Turret shot on a super minion, % of its max health (0 = its attack)", 7, 0, 100),
    EM_P("turret.plates", "Turret plates (0 none): each lost plate pays gold", 0, 0, 10),
    EM_P("turret.plate_gold", "Gold a plate pays, shared by the enemy champions near", 0, 0, 5'000),
    EM_P("turret.plates_until_s", "Turret plates fall at (s; 0 = never)", 0, 0, 7'200),
    EM_P("turret.plate_tiers", "Turret plates on tiers 1 … this (1 outer only, 3 up to the inhibitor turrets)", 1, 1, 3),
    EM_P("turret.plate_range", "Turret plate gold: champions this near share it (units)", 1'200, 0, 5'000),
    EM_P("turret.fortify_pct", "Turret fortification: less damage %", 0, 0, 100),
    EM_P("turret.fortify_s", "Turret fortification lasts until (s; 0 = none)", 0, 0, 7'200),
    EM_P("turret.fortify_tiers", "Turret fortification on tiers 1 … this", 1, 1, 4),
    EM_P("turret.backdoor_pct", "Backdoor protection: structures take less damage % with no enemy minion near (0 = the sections' own)", 0, 0, 100),
    EM_P("turret.backdoor_range", "Backdoor protection: off with enemy minions within (units)", 1'000, 0, 5'000),
    EM_P("turret.backdoor_regen", "Backdoor protection: health lost under it back a second", 0, 0, 5'000),
    EM_P("turret.backdoor_tier", "Backdoor protection: turrets from this tier up", 1, 1, 4),
    EM_P("turret.backdoor_buildings", "Backdoor protection: the inhibitors and the nexus too (0 / 1)", 0, 0, 1),
    EM_P("fountain.kind", "Fountain (0 by the sections on, 1 the fountain spirit, 2 League-like, 3 Dota-like, 4 Smite-like, 5 only a heal)", 0, 0, 5),
    EM_P("nexus.shoots", "The nexus shoots like a turret (0 / 1)", 1, 0, 1),
    EM_P("nexus.hp", "The nexus's health (0 = the game's)", 0, 0, 100'000),
    EM_P("nexus.regen", "The nexus's health back a second", 0, 0, 5'000),
    EM_P("nexus.regen_ms", "The nexus heals only when not hurt for (ms; 0 = always)", 0, 0, 60'000),
    EM_P("nexus.guard", "The nexus can be hurt (0 by the sections, 1 nexus turrets down, 2 an inhibitor down, 3 both, 4 always)", 0, 0, 4),
    EM_P("nexus.titan", "Titan rules (0 by the section, 1 Smite's: less max health per fallen building, heals out of a fight, 2 Smite 2's: also less damage per own building, 3 none)", 0, 0, 3),
    EM_P("nexus.range", "The nexus's attack reach (units; 0 = the game's)", 0, 0, 3'000),
    EM_P("nexus.ramp_pct", "The nexus: more damage each shot in a row on a champion % (0 none)", 0, 0, 500),
    EM_P("nexus.ramp_max_pct", "The nexus: more damage on a champion at most %", 0, 0, 1'000),
    EM_P("nexus.cleave_pct", "The nexus's shot also hits the enemy minions round its target: % of its attack (0 none)", 0, 0, 500),
    EM_P("nexus.cleave_r", "The nexus's cleave reaches (units round the target)", 200, 0, 2'000),
    EM_P("homeguard.pct", "Homeguard: more move speed % on leaving the fountain (0 none)", 0, 0, 500),
    EM_P("homeguard.late_pct", "Homeguard: more move speed % from homeguard.late_s", 0, 0, 500),
    EM_P("homeguard.max_pct", "Homeguard: grows to this % at homeguard.max_s", 0, 0, 500),
    EM_P("homeguard.late_s", "Homeguard: the late speed from (s; 0 = none)", 0, 0, 7'200),
    EM_P("homeguard.max_s", "Homeguard: the speed stops growing at (s)", 0, 0, 7'200),
    EM_P("homeguard.end_pct", "Homeguard: the speed falls to this % before homeguard.late_s, then ends", 0, 0, 500),
    EM_P("homeguard.late_end_pct", "Homeguard: the speed falls to this % from homeguard.late_s, then ends", 0, 0, 500),
    EM_P("homeguard.from_s", "Homeguard: there from (s)", 0, 0, 7'200),
    EM_P("homeguard.ms", "Homeguard: the speed lasts (ms)", 0, 0, 60'000),
    EM_P("homeguard.lock_ms", "Homeguard: dealing or taking damage ends it, none again for (ms)", 0, 0, 60'000),
    EM_P("homeguard.restore_pct", "Homeguard: missing health and mana back a second on the fountain %", 0, 0, 100),
    EM_P("homeguard.respawn_pct", "Deathguard: more move speed % after a respawn before homeguard.late_s (0 none)", 0, 0, 500),
    EM_P("homeguard.respawn_ms", "Deathguard: lasts (ms)", 0, 0, 60'000),
    EM_P("spawns.first_wave_s", "First minion wave at (s; 0 = the map's)", 0, 0, 600),
    EM_P("spawns.wave_every_s", "A minion wave every (s; 0 = the map's)", 0, 0, 600),
    EM_P("spawns.wave2_s", "Minion waves faster from (s; 0 = never)", 0, 0, 7'200),
    EM_P("spawns.wave2_every_s", "… then a wave every (s)", 0, 0, 600),
    EM_P("spawns.wave3_s", "Minion waves faster again from (s; 0 = never)", 0, 0, 7'200),
    EM_P("spawns.wave3_every_s", "… then a wave every (s)", 0, 0, 600),
    EM_P("spawns.buff_first_s", "Buff camps first at (s; 0 = their own)", 0, 0, 3'600),
    EM_P("spawns.buff_respawn_s", "Buff camps back after (s; 0 = their own)", 0, 0, 3'600),
    EM_P("spawns.small_first_s", "Small camps (passive spirits, wolves) first at (s; 0 = their own)", 0, 0, 3'600),
    EM_P("spawns.small_respawn_s", "Small camps back after (s; 0 = their own)", 0, 0, 3'600),
    EM_P("spawns.big_first_s", "Aggressive camps (and the portal spirits) first at (s; 0 = their own)", 0, 0, 3'600),
    EM_P("spawns.big_respawn_s", "Aggressive camps back after (s; 0 = their own)", 0, 0, 3'600),
    EM_P("spawns.minute_camps", "Camps come on the minute while their spot is empty: stacking (0 / 1; dota.camp_first_s, dota.camp_every_s)", 0, 0, 1),
    EM_P("minion.priority", "Minion targets (0 the 7-step list, 1 League V26.10: 6 steps, 2 Dota-like: the closest, a champion hurting a champion first, 3 Smite-like: buildings, minions, champions)", 0, 0, 3),
    EM_P("minion.acquire", "Minions look for targets this far (units)", 650, 0, 3'000),
    EM_P("minion.help_range", "Minions hear a call for help this far (units)", 900, 0, 3'000),
    EM_P("minion.help_ms", "A minion's call for help holds (ms)", 2'000, 0, 30'000),
    EM_P("minion.champ_pct", "Minion damage to champions %", 60, 0, 200),
    EM_P("minion.melee", "Melee minions a wave (0 = the map's)", 0, 0, 10),
    EM_P("minion.ranged", "Ranged minions a wave (0 = the map's)", 0, 0, 10),
    EM_P("minion.siege_every", "A siege minion every this many waves (0 = the map's)", 0, 0, 20),
    EM_P("minion.first_siege", "The first siege minion with wave (0 = by siege_every)", 0, 0, 20),
    EM_P("minion.siege2_s", "Siege minions more often from (s; 0 = never)", 0, 0, 7'200),
    EM_P("minion.siege2_every", "… then every this many waves", 0, 0, 20),
    EM_P("minion.siege_all_s", "A siege minion in every wave from (s; 0 = never)", 0, 0, 7'200),
    EM_P("minion.super", "Super minions a wave in a lane whose enemy inhibitor is down", 1, 0, 5),
    EM_P("minion.super_all", "Super minions a wave in every lane when all enemy inhibitors are down", 1, 0, 5),
    EM_P("minion.super_replaces", "A super minion takes the siege minion's place (0 / 1)", 0, 0, 1),
    // [U-732] talents: what one costs, the level of the first tier and the levels between the tiers, and from which level the other side
    // of a tier can be learned too (one more each level: Dota's 27-30; 0 = never)
    EM_P("talent.points", "A talent costs this many skill points (0 = free)", 1, 0, 3),
    EM_P("talent.level", "The first talent tier opens at this level", 10, 1, 100),
    EM_P("talent.step", "Levels between two talent tiers", 5, 1, 30),
    EM_P("talent.late_level", "From this level the other side of a tier can be learned too, one more each level (0 = never)", 27, 0, 200),
    // [U-765] autoattacks. The windup: the user's numbers (League's own differ by champion: wiki.leagueoflegends.com/en-us/Attack_speed
    // "windup percent"). The swing: League "The attack's windup is interrupted, if the … Target moves too far away"
    // (wiki.leagueoflegends.com/en-us/Basic_attack; no distance given: ours 16, the bodies' sway); Dota "AttackRangeBuffer 250 — extra
    // range … without canceling" (liquipedia.net/dota2/Attack_Range); Smite: aimed basic attacks have no target to leave (the core's 16)
    EM_P("attack.windup_melee_pct", "A melee champion's autoattack windup, % of the attack time (when its autoattack sets none)", 20, 1, 90),
    EM_P("attack.windup_ranged_pct", "A ranged champion's autoattack windup, % of the attack time (when its autoattack sets none)", 15, 1, 90),
    EM_P("attack.swing_hold", "A started autoattack still lands when the target is this far out of range (units; 10000 = always)", 16, 0, kUnlimitedSwingHold),
    EM_P("dota.swing_hold", "Dota-like: a started autoattack still lands this far out of range (units; 10000 = always)", 250, 0, kUnlimitedSwingHold),
    EM_P("smite_swing_hold", "Smite-like: a started autoattack still lands this far out of range (units; 10000 = always)", 16, 0, kUnlimitedSwingHold),
    // [U-692][U-693] Standard bearers from 7.32 and the old 7.23 economy.
    EM_P("dota.standard_every", "Replace a melee minion with a standard bearer every N waves (0 = off)", 2, 0, 100),
    EM_P("dota.standard_first", "First standard bearer wave", 5, 1, 1000),
    EM_P("dota.item_sharing", "Give consumables directly to nearby allies with Alt and the item key", 1, 0, 1),
    EM_P("dota.mint_gpm", "Old Mint Seal gold per minute (0 = remove from neutral items)", 0, 0, 1000),
    EM_P("minion.move_speed", "Wave movement speed in units/s (0 = default)", 0, 0, 2'000),
#define EM_WAVE_ROLE(role, title) \
    EM_P("minion." role "_rate_milli", title " attacks/s × 1000 (0 = default)", 0, 0, 5'000), \
    EM_P("minion." role "_contact_bp", title " contact in basis points of an attack cycle (0 = default)", 0, 0, 9'999), \
    EM_P("minion." role "_acquire", title " acquisition range (0 = minion.acquire)", 0, 0, 3'000)
    EM_WAVE_ROLE("melee", "Melee minion"),
    EM_WAVE_ROLE("ranged", "Ranged minion"),
    EM_WAVE_ROLE("siege", "Siege minion"),
    EM_WAVE_ROLE("super", "Super minion"),
#undef EM_WAVE_ROLE
#undef EM_P
};
static_assert(std::size(kRules) == std::size_t(RuleKey::Count));
inline constexpr std::int32_t kRuleUnset = INT32_MIN;
struct RuleValues {  // what ONE level sets (kRuleUnset: nothing, the next level decides)
    std::array<std::int32_t, std::size_t(RuleKey::Count)> v{};
    constexpr RuleValues() { v.fill(kRuleUnset); }
    [[nodiscard]] constexpr std::int32_t operator[](RuleKey k) const { return v[std::size_t(k)]; }
    bool operator==(const RuleValues&) const = default;
};
// key = a kRules name, value in % ("" or "-" = unset). false = unknown key / bad number
bool set_rule_value(RuleValues& r, std::string_view key, std::string_view value);
[[nodiscard]] std::vector<std::pair<std::string, std::string>> rule_value_lines(const RuleValues& r);  // the set ones: key, value in %
// the active game version's values (levels 0 and 1, every map); versions.cpp sets them, the official version clears them
void set_version_rule_values(RuleValues all, std::vector<std::pair<std::string, RuleValues>> per_champion);
// the value for a champion (index in champions(); −1 = no champion: levels 1, 3, 4)
[[nodiscard]] std::int32_t rule_value(RuleKey k, int champ = -1);
void rules_changed();  // the map, its rules or the version changed (maps.cpp, versions.cpp): the cached levels are built again
[[nodiscard]] unsigned rules_gen();  // [U-638] changes with every rules_changed() (for other caches of the map's rules)

// ---- [U-591] allow lists
enum class Section : std::uint8_t { Core, League, Dota, Smite, Margonem, Count };
inline constexpr const char* kSectionKeys[] = {"core", "league", "dota", "smite", "margonem"};
inline constexpr const char* kSectionTitles[] = {"Core (the base game)", "League-like", "Dota-like", "Smite-like", "Margonem-like"};
inline constexpr std::uint8_t kSecCore = 1, kSecLeague = 2, kSecDota = 4, kSecSmite = 8, kSecMargonem = 16;
// [U-730] the section a rule value belongs to (kSec* bits: the Dota-like, Smite-like, League-like numbers; the rest core)
[[nodiscard]] std::uint8_t rule_sections(RuleKey k);
// the mechanics that are not a stat (Buyback … Glyph: the Feature bits in their order)
enum class Mech : std::uint8_t {
    SweetSpots, Combos, Marks, Traps, Zones, GroundDrops, Bushes,
    Charm, ShieldBreaking, Sleep, Polymorph,
    Denies, Buyback, Courier, NeutralItems, Scepter, Talents, Invisibility, Glyph, Hex, Break, DebuffImmunity, Dispel,
    EffectChances,
    // [U-614] Dota-like / Smite-like sections (worker dota: mechanics/dota.cpp, mechanics/smite.cpp)
    SkillStealing, RandomRolls, Multicast, SpellImmunity, Attaching, Auras, ManaBurn, Aegis, Wards,
    CcImmunityWindow, AttackProgression, Relics,
    // [U-589 … U-614] League section worker (mechanics/lol.cpp)
    Execution, Devour, Takedowns, Stasis, BorrowedSkills, Disguise, Brittle, Bailout, Berserk, Teleports, Cards, Style, Forging,
    Portals, Shroud, Stacks, Drain, Seeking, Grit, Avenge, AllyTargets,
    // [U-657] Smite section items (worker items-smite: mechanics/smite.cpp; item stacks: economy.cpp)
    PhysicalPenetration, ItemStacks, ItemEvolution, Consumables, SmiteItems,
    ItemEffects,  // [U-656] League section: the data effects of items (ItemDef use_*, blade_*, on_hit_slow, stacks …)
    // [U-657] Dota-like section (worker items-dota: mechanics/dota.cpp)
    SecretShop, Runes, ItemDropping, ItemRules,
    // [fin-sections] League summoner spells; Dota-like shrines; Smite-like deployables and objective buffs
    SummonerSpells, Shrines, Deployables, ObjectiveBuffs, ItemCountStats,
    // [fin-kits] [U-614] League section: a champion's own map pickups (Bard-like chimes, a package), skills that evolve (Kai'Sa-like)
    MapPickups, Evolution,
    Aspects,  // [U-680] [fin-aspects] champion aspects in the loadout (core; allow.aspects = 0 switches them off)
    AttackReveal, VisionScore,  // [sec-vision] [U-688] League section: the reveal of an attacker in fog / a bush; the vision score
    Objectives,  // [U-689] [sec-epic] League section: the data-driven epic objectives (drakes, the Baron-like … mechanics/lol_objectives.cpp)
    // [sec-roles] [U-687] League section (mechanics/lol_roles.cpp, lol_jungle.cpp): positions in champion select (+ the jungler-only Spirit
    // Strike), the path trials (role quests), the jungle hatchlings, Spirit Strike's stages, the jungle rules (great monsters ([merge] the crab: Objectives),
    // penalties), the support quest (Shared Bounty), item effects on minions / monsters
    Positions, RoleQuests, JunglePets, SmiteStages, JungleRules, SupportQuest, MinionItemEffects,
    // [sec-dota] [U-692] Dota-like section: the map's objects (dota_world.cpp), its economy (dota_economy.cpp), backpack, statuses
    RoshanPits, Tormentors, LotusPools, Watchers, TwinGates, Outposts, BackdoorProtection, NeutralCamps, Scan, ItemBackpack, Innates, Shard,
    DotaEconomy, HeroDeny, CourierLevels, Ethereal, Leash, NightHaste,
    // [U-690][U-693] (sec-smite) Smite section: bosses and objectives, camps and their buffs, breakable pots, the solo-lane objectives,
    // phoenixes / titan / backdoor protection, the aimed left-click autoattack, ward limits, mode systems, older eras, moon phases,
    // base teleporters
    SmiteObjectives, SmiteCamps, BreakableProps, SoloObjective, SmiteStructures, MouseAttack, SmiteWards, SmiteModes, SmiteLegacy,
    MoonPhases, SmiteTeleporters,
    // [U-691][U-693] [sec-modes] League modes as systems, one per block of match/modes.hpp (MB order; their code: mechanics/lol_modes.cpp,
    // lol_arena.cpp). A block's numbers default to "off", so the League section alone never starts a mode: a preset sets them
    ModeEconomy, ModeMatch, ModePicks, CapturePoints, ObjectiveScore, ModeQuests, MapPads, ModeAura, BossBuff, Snowball, FrostPups,
    RoundPhases, ClosingRing, BattleObjects, Augments, RandomEvents, OnFire, SuddenDeath, Brawlers, Ascension, StarWell, MonsterWaves,
    Spellbook,
    // [U-694] League section: on-attack effects (fire when an autoattack leaves, a miss too: mechanics/lol.cpp lol_on_attack); a blinded
    // champion's autoattacks still go, but miss (the core rule: blind stops them)
    OnAttack, BlindMiss,
    // [U-710] fountains: the core fountain spirit; each section's own fountain switches it off where that section is on (fountains.cpp)
    FountainGuardian, LolFountain, DotaFountain, SmiteFountain,
    // [U-764] League section: League's rules for damage modifiers (mechanics/lol.cpp lol_damage_dealt / lol_post_block)
    LolDamageModifiers,
    UnitControl,
    Count
};
struct MechInfo {
    const char* key;
    const char* title;
    std::uint8_t sections;
};
inline constexpr MechInfo kMechs[] = {
    {"sweet_spots", "Sweet spots", kSecCore}, {"skill_combinations", "Skill combinations", kSecCore}, {"marks", "Marks on units", kSecCore},
    {"traps", "Traps", kSecCore}, {"zones", "Protecting zones", kSecCore}, {"ground_drops", "Things left on the ground", kSecCore},
    {"temporary_bushes", "Temporary bushes", kSecCore},
    {"charm", "Charm", kSecLeague}, {"shield_breaking", "Shield breaking", kSecLeague}, {"sleep", "Sleep", kSecLeague},
    {"polymorph", "Polymorph", kSecLeague},
    {"denies", "Denies", kSecDota}, {"buyback", "Buyback", kSecDota}, {"courier", "Courier", kSecDota}, {"neutral_items", "Neutral items", kSecDota},
    {"scepter", "Scepter upgrades", kSecDota},
    {"talents", "Talents", kSecCore | kSecLeague | kSecDota | kSecSmite | kSecMargonem},  // [U-732] every system may use them (game key talents)
    {"invisibility", "Invisibility", kSecDota}, {"glyph", "Glyph", kSecDota},
    {"hex", "Hex", kSecDota}, {"break", "Break", kSecDota}, {"debuff_immunity", "Debuff immunity", kSecDota}, {"dispel", "Dispel", kSecDota},
    {"effect_chances", "Chances of skill effects", kSecMargonem},
    {"skill_stealing", "Skill stealing", kSecLeague | kSecDota}, {"random_rolls", "Random damage and effects", kSecDota}, {"multicast", "Multicast", kSecDota},
    {"spell_immunity", "Spell immunity", kSecDota}, {"attaching", "Attaching to an ally", kSecLeague | kSecDota}, {"auras", "Auras", kSecDota},
    {"mana_burn", "Mana burn", kSecDota}, {"aegis", "Extra life from a boss", kSecDota}, {"wards", "Wards", kSecLeague | kSecDota | kSecSmite},
    {"cc_immunity_window", "Crowd-control immunity after a hard CC", kSecSmite}, {"attack_progression", "Autoattack progression", kSecSmite},
    {"relics", "Relics (active items)", kSecSmite},
    {"execution", "Execution", kSecLeague}, {"devour", "Devouring a unit", kSecLeague}, {"takedown_effects", "Takedown effects", kSecLeague},
    {"stasis", "Stasis", kSecLeague}, {"borrowed_skills", "Borrowed skills (forms of the fallen, mimicry, picked-up skills)", kSecLeague},
    {"disguise", "Disguise", kSecLeague}, {"brittle", "Brittle", kSecLeague}, {"bailout", "Saved from death (bailout)", kSecLeague},
    {"berserk", "Berserk (attacking own allies)", kSecLeague}, {"team_teleports", "Team teleports and map reveal", kSecLeague},
    {"cards", "Cycling cards", kSecLeague}, {"style", "Style grades", kSecLeague}, {"forging", "Item forging", kSecLeague},
    {"portals", "Portals", kSecLeague}, {"shroud", "Shrouds", kSecLeague}, {"permanent_stacks", "Permanent stacks", kSecLeague},
    {"drain", "Skill drain", kSecLeague}, {"seeking", "Seeking the wounded", kSecLeague}, {"grit", "Grit", kSecLeague},
    {"avenge", "Avenging allies", kSecLeague}, {"ally_targets", "Skills aimed at allies", kSecLeague},
    {"physical_penetration", "Penetration works on physical hits too", kSecSmite}, {"item_stacks", "Items that stack on hits, kills or time", kSecSmite},
    {"item_evolution", "Items that upgrade at a level or by stacks", kSecSmite}, {"consumables", "Potions and elixirs", kSecSmite},
    {"smite_items", "The Smite-like item roster", kSecSmite},
    {"item_effects", "Item passives and actives", kSecLeague},  // [U-656]
    {"secret_shop", "Secret shops", kSecDota}, {"runes", "Runes on the map", kSecDota}, {"item_dropping", "Dropping and picking up items", kSecDota},
    {"item_rules", "Dota-like item passives and stacking rules", kSecDota},
    {"summoner_spells", "Summoner spells on G / H", kSecLeague}, {"shrines", "Healing shrines", kSecDota},  // [fin-sections]
    {"deployables", "Deployable objects", kSecSmite}, {"objective_buffs", "Buffs of the jungle objectives", kSecSmite},
    {"item_count_stats", "Passives that grow with the items carried", kSecSmite},
    {"map_pickups", "Champions' own pickups on the map", kSecLeague}, {"skill_evolution", "Skills that evolve", kSecLeague},  // [fin-kits]
    {"aspects", "Champion aspects (loadout: 2 of 6 skill changes)", kSecCore},  // [U-680] [fin-aspects]
    {"attack_reveal", "Attacking from fog or a bush shows the attacker", kSecLeague}, {"vision_score", "Vision score", kSecLeague},  // [sec-vision]
    {"objectives", "Epic objectives: drakes, souls, the Great Gloom, grubs, the Herald (rule.epic_era, epic.<objective>.<key>)", kSecLeague},  // [U-689] [sec-epic]
    // [sec-roles] [U-687]
    {"positions", "Positions in champion select (jungler-only Spirit Strike)", kSecLeague}, {"role_quests", "Path trials (role quests)", kSecLeague},
    {"jungle_pets", "Jungle hatchlings and their offerings", kSecLeague}, {"smite_stages", "Spirit Strike stages", kSecLeague},
    {"jungle_rules", "Great monsters and jungle penalties", kSecLeague}, {"support_quest", "Support quest (Shared Bounty)", kSecLeague},
    {"minion_item_effects", "Item effects on minions and monsters", kSecLeague},
    // [sec-dota] [U-692]
    {"roshan", "Ancient Colossus: day / night pits, growth, drops, roar", kSecDota}, {"tormentors", "Spirit Idols", kSecDota},
    {"lotus_pools", "Spirit Lotus Ponds", kSecDota}, {"watchers", "Eyes of Wan Shi Tong", kSecDota}, {"twin_gates", "Spirit Gates", kSecDota},
    {"outposts", "Watchtower Camps", kSecDota}, {"backdoor_protection", "Nation Shield (backdoor protection)", kSecDota},
    {"neutral_camps", "Camps on the minute: stacking, pulling, growth", kSecDota}, {"scan", "Spirit Sight (scan)", kSecDota},
    {"backpack", "Backpack and teleport scroll slot", kSecDota}, {"innates", "Birthright skills (innates)", kSecDota},
    {"shard", "Avatar Shard", kSecDota}, {"dota_economy", "Dota-like gold and XP: kills, streaks, comeback, buyback, respawn", kSecDota},
    {"hero_deny", "Denying allied champions", kSecDota}, {"courier_levels", "Courier levels: flying, burst, shield", kSecDota},
    {"ethereal", "Ethereal", kSecDota}, {"leash", "Leash", kSecDota}, {"night_haste", "Faster at night", kSecDota},
    // [U-690][U-693] (sec-smite)
    {"smite_objectives", "Smite-like bosses (gold boss, fire giant) and their rewards", kSecSmite},
    {"smite_camps", "Smite-like jungle camps and their buffs", kSecSmite},
    {"breakable_props", "Pots and vases that break and give gold", kSecSmite},
    {"solo_objective", "Solo-lane objectives (flame seer and its bomb, wind totem)", kSecSmite},
    {"smite_structures", "Phoenixes, titan rules, backdoor protection", kSecSmite},
    {"mouse_attack", "Left click autoattacks where you aim (aim assist)", kSecSmite},
    {"smite_ward_limits", "Ward limits per champion", kSecSmite},
    {"smite_modes", "Mode systems: tickets, siege golems, capture sites", kSecSmite},
    {"smite_legacy", "Older eras of the Smite-like systems (legacy_era)", kSecSmite},
    {"moon_phases", "Moon phases (ritual sites, moon queen)", kSecSmite},
    {"smite_teleporters", "Base teleporters to the lanes", kSecSmite},
    // [U-691][U-693] [sec-modes] (the economy and match rules are core: their defaults are the normal game)
    {"mode_economy", "Mode economy and shop rules (start gold, passive gold, recall, buying)", kSecCore},
    {"mode_match", "Mode match rules (buildings, teams, how a match is won)", kSecCore},
    {"mode_picks", "Mode champion select (random with a bench, one soul, mirror pond)", kSecLeague},
    {"capture_points", "Spirit Seals and Spirit Altars (capture points)", kSecLeague},
    {"objective_score", "A score instead of the Nation Shrine (drain, race)", kSecLeague},
    {"mode_quests", "Spirit pledges (capture quests)", kSecLeague},
    {"map_pads", "Blooms, Wind Rings and the Great Spirit Core", kSecLeague},
    {"mode_aura", "A mode's aura on every champion", kSecLeague},
    {"boss_buff", "Crest of Wrath: a boss that strengthens the minions", kSecLeague},
    {"snowball", "Ice Seeker (snowball summoner spell)", kSecLeague},
    {"frost_pups", "Frost pups and Pup Treats", kSecLeague},
    {"round_phases", "Bouts: shop and fight phases, Spirit Pool", kSecLeague},
    {"closing_ring", "Circle of Flame (a closing ring)", kSecLeague},
    {"battle_objects", "Spirit Lotuses, Geyser Cones, Earth Pillars, Wind Gates, Surge Cannons", kSecLeague},
    {"augments", "Charms of the Four (augments) and Elemental Forges", kSecLeague},
    {"random_events", "Omens (random events)", kSecLeague},
    {"on_fire", "Ablaze (kill streaks)", kSecLeague},
    {"sudden_death", "Sudden death: marching shrine golems", kSecLeague},
    {"brawlers", "Tide Shells and brawlers", kSecLeague},
    {"ascension", "Ascent: the Mantle of the Avatar", kSecLeague},
    {"star_well", "Star Well (only the well kills)", kSecLeague},
    {"monster_waves", "Waves of monsters, boosted bots", kSecLeague},
    {"spellbook", "Avatar Scroll (an ultimate on H)", kSecLeague},
    {"on_attack", "On-attack effects (when an autoattack leaves, even if it misses)", kSecLeague},  // [U-694]
    {"blind_misses", "Blinded autoattacks go but miss (instead of stopping)", kSecLeague},  // [U-694]
    {"fountain_spirit", "Fountain spirit (wakes and hunts enemies at the fountain)", kSecCore},  // [U-710]
    {"lol_fountain", "League-like fountain: the laser and the platform's heal", kSecLeague},
    {"dota_fountain", "Dota-like fountain: its attack and its aura", kSecDota},
    {"smite_fountain", "Smite-like fountain: it hurts enemies and heals allies", kSecSmite},
    {"lol_damage_modifiers", "League rules for damage modifiers: damage dealt % adds up on the raw damage, a flat block takes at most 20 % of a hit", kSecLeague},  // [U-764]
    {"unit_control", "Control summons, doubles and disconnected allies", kSecDota},
};
static_assert(std::size(kMechs) == std::size_t(Mech::Count));
static_assert(int(Mech::Spellbook) - int(Mech::ModeEconomy) + 1 == int(MB::Count));  // [sec-modes] one Mech per block, in MB order
inline constexpr int kAllowThings = int(StatKey::Count) + int(Mech::Count);  // stats first, then mechanics
[[nodiscard]] std::uint8_t stat_sections(StatKey k);
[[nodiscard]] std::uint8_t thing_sections(int thing);
[[nodiscard]] std::string thing_key(int thing);  // the name in the files
struct AllowList {  // what ONE level sets (−1: nothing)
    std::array<std::int8_t, std::size_t(Section::Count)> section{};
    std::array<std::int8_t, std::size_t(kAllowThings)> thing{};
    constexpr AllowList() { section.fill(-1), thing.fill(-1); }
    bool operator==(const AllowList&) const = default;
};
bool set_allow(AllowList& a, std::string_view name, std::string_view value);  // value 0 / 1 / "" or "-" (unset). false = unknown
[[nodiscard]] std::vector<std::pair<std::string, std::string>> allow_lines(const AllowList& a);  // the set ones: name, 0/1
void set_version_allow(AllowList a);
void set_match_ruleset(std::uint8_t ruleset);  // [U-591] the lobby's rule set: 1 League-like, 2 Dota-like, 3 Smite-like (0: the map and version decide)
[[nodiscard]] const AllowList& match_allow_level();  // [U-698] … as the allow level it makes (level Rules)
// [U-698] the version's lines of rule values and allow lists for every map, its map settings, and for one champion (the trace)
[[nodiscard]] std::vector<std::pair<std::string, std::string>> version_level_lines(int champ = -1);
struct Allowed {
    std::bitset<std::size_t(kAllowThings)> on;
    std::array<bool, std::size_t(Section::Count)> section{};
    [[nodiscard]] bool stat(StatKey k) const { return k < StatKey::Count && on[std::size_t(k)]; }
    [[nodiscard]] bool mech(Mech m) const { return on[std::size_t(StatKey::Count) + std::size_t(m)]; }
    [[nodiscard]] bool any_section(std::uint8_t bits) const {  // [U-656] one of these kSec* bits is on
        for (std::size_t i = 0; i < section.size(); ++i)
            if (((bits >> i) & 1) && section[i]) return true;
        return false;
    }
};
[[nodiscard]] Allowed resolve_allowed(std::span<const AllowList* const> levels);  // after the game's default, lowest first
[[nodiscard]] std::string_view combat_stat_name(StatKey key, std::string_view fallback);
[[nodiscard]] bool league_stat(StatKey key);
[[nodiscard]] const Allowed& allowed();  // now: the current map and game version
[[nodiscard]] inline bool allows(StatKey k) { return allowed().stat(k); }
[[nodiscard]] inline bool allows(Mech m) { return allowed().mech(m); }
[[nodiscard]] std::uint16_t allowed_features();  // the Feature bits whose mechanic is allowed
// the mechanic a status belongs to (Count: none of its own — it is always there)
[[nodiscard]] constexpr Mech status_mech(StatusKind k) {
    switch (k) {
        case StatusKind::Charm: return Mech::Charm;
        case StatusKind::ShieldBreak: return Mech::ShieldBreaking;
        case StatusKind::Sleep: case StatusKind::Drowsy: return Mech::Sleep;
        case StatusKind::Polymorph: return Mech::Polymorph;
        case StatusKind::Hex: return Mech::Hex;
        case StatusKind::Break: return Mech::Break;
        case StatusKind::DebuffImmune: return Mech::DebuffImmunity;
        case StatusKind::Stasis: return Mech::Stasis;  // [U-589]
        case StatusKind::Ethereal: return Mech::Ethereal;  // [sec-dota] [U-692]
        case StatusKind::Leash: return Mech::Leash;
        // ([U-614] the status Invisible from skills is core, like Unsensed / Revealed: Mech::Invisibility is the Dota-like
        //  feature around it — its items and their actives)
        default: return Mech::Count;
    }
}

}  // namespace em
