#pragma once
// [U-691][U-693] LEAGUE MODES AS SYSTEMS (spec: work/…/research/lol-modes.md). Every system of League's modes — Dominion, Twisted
// Treeline, ARAM, Arena, and the legacy ones (Nexus Blitz, URF, One for All, Ultimate Spellbook, Ascension, Hexakill, Dark Star,
// Odyssey, Doom Bots, Black Market Brawlers, Showdown, Butcher's Bridge, older ARAM) — is a BLOCK: one Mech switch (game_rules.hpp,
// allow.<name>) + its own numbers (this file: "<block>.<key> <value>" lines in a map file, a mode preset or version.txt
// map.<id>.<key> = value). There are NO hard-coded modes: a mode is only a PRESET (kModePresets, modes.cpp) = rule lines + the objects
// it places, on a map. Every number's default leaves the game as it was (a block whose numbers are not set does nothing), so a
// section switch never turns a mode on by itself. Shown names are our own (elemental); the League names only in comments.
// The simulation: mechanics/lol_modes.cpp (economy, shop, capture points, score, quests, pads, aura, boss buff, snowball, pups,
// events, legacy blocks) and mechanics/lol_arena.cpp (rounds, team health, ring, battle objects, augments, anvils, spellbook).
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/grid.hpp"
#include "game/match/layout.hpp"
#include "map/default_map.hpp"  // (Team, kMaxTeams)

namespace em {

// ---- the numbers of the blocks (one table: the key in the files, the makers' title, default, lowest, highest)
enum class MK : std::uint16_t {
    // economy and shop (core block mode_economy; the defaults are the normal game)
    StartGold, StartLevel, PassiveGold, PassiveGoldMs, PassiveGoldFromMs, PassiveXp, PassiveXpMs, XpPct, MinionGoldPct, KillGoldPct,
    NearMinionGold, NearMinionRadius, RespawnPct, LevelCap, TeamSharePct, KillBounty,
    Recall, RecallMs, Buy, FountainRegen, BaseGatesMs,
    NoWards,  // [U-699] no ward items sold (the old 3v3 mode: its sweeper the only vision item)
    RespawnBaseMs, RespawnLevelMs,  // [tune-3v3] death timers as a line: at level 1, + per level (the old 3v3 mode's 20 … 37 s)
    // the match: structures, minions, jungle, the win, teams
    Structures, Minions, Jungle, Win, TimeLimitMs, SurviveTeam, Teams, TeamSize, ShowdownKills, ShowdownCs, ShowdownTurret,
    CampsFirstMs, GroupMs, LanePush,  // [tune-3v3] the jungle camps' first spawn; the bots push together from then on (before: own lanes)
    Unstick,                          // [tune-3v3] a bot whose move does not move steps to open ground first
    // champion select
    PickMode, PickOffers, PickThirdPct, PickRerolls,  // ([leftovers] pick.loadout is an alias of the game key loadout.parts: pipeline.hpp set_pick_loadout)
    // capture points (Dominion points, Twisted Treeline altars, Ascension relics)
    CapMs, CapStyle, CapRadius, CapRevertMs, CapInterruptMs, CapTwoStep, CapMinionsCount, CapShoot, CapShootDamage, CapShootRange,
    CapShootMs, CapUnlockMs, CapSealMs, CapRewardGold, CapVision, CapMinions, CapMinionMs, CapMinionMelee, CapMinionSuper,
    CapBuffStyle, CapBuffSpeedPct, CapBuffHealPct, CapBuffGold, CapBuffDamagePct, CapScore,
    CapTeamPlay,  // [tune-3v3] the bots play the points as a team (the old 3v3 mode's altars)
    CapFogSeen,   // [tune-3v3] the points (and their capture) are seen through the fog
    // the score (Dominion's nexus HP drain; a race to a target: Ascension, Dark Star)
    ScoreStart, ScoreDrain, ScoreKill, ScoreKillFloor, ScoreRace, ScoreTarget, ScoreRaceKill, ScoreRaceKillBuffed, ScoreRaceBoss,
    // quests (Dominion's capture quests)
    QuestFirstMs, QuestRepeatMs, QuestDamage, QuestMarkPct, QuestMarkMs,
    // pads (health relics, speed shrines, the ghost relic, the greater relic)
    HealMissingPct, HealMaxPct, HealFlat, HealFlatLevel, HealBeamMs, HealBeamRadius, HealBeamPct, HealRespawnMs, HealFirstMs, HealFirst2Ms,
    SpeedPct, SpeedMs, WispMissingPct, WispSpeedPct, WispSpeedMs, WispRespawnMs, WispFirstMs,
    WispFlat, WispFlatLevel, WispMana, WispManaLevel, WispSpeedFade,  // [tune-3v3] the ghost relic's heal by level, its fading speed
    CoreShield, CoreShieldLevel, CoreMs, CoreProc, CoreProcMs, CoreRespawnMs, CoreChannelMs,
    // the mode aura (a bundle of changes on every champion: ARAM, URF, One for All, Spellbook, Blitz)
    AuraHaste, AuraSummonerHaste, AuraTenacity, AuraMoveSpeed, AuraOocMoveSpeed, AuraManaRegen, AuraCostPct, AuraHealthCostPct,
    AuraHealOthersPct, AuraShieldPct, AuraFarDamagePct, AuraFarRange, AuraStructurePct, AuraAttackSpeed, AuraCdPct, AuraHealEmbargo,
    AuraMinionAoePct, AuraMeleeMr, AuraBalance, AuraBonusHpPct,
    // the boss buff (Twisted Treeline's Vilemaw crest: the team's minions grow, the champions are ghosted)
    BossFirstMs, BossRespawnMs, BossBuffMs, BossGhostMs, BossMinionPct,
    BossMinionRadius, BossFearMs,  // [tune-3v3] the table only near a champion of the team; the fear on the first contact
    // the snowball summoner (ARAM's Mark / Dash)
    SnowForce, SnowRange, SnowCdMs, SnowWidth, SnowDmgBase, SnowDmgLevel, SnowRevealMs, SnowRecastMs, SnowDashSpeed, SnowRefundPct,
    // frost pups (poros) and their treats
    PupSnax, PupSnaxMax, PupTurretSnax, PupSplitAt,
    // rounds (Arena: shop phase, combat phase, team health)
    RoundShopMs, RoundShopShortMs, RoundCombatMs, RoundEndMs, RoundHealth, RoundReset, RoundDummy, RoundWinners,
    // the closing ring (Arena's ring of fire, Blitz's closing flame)
    RingStartMs, RingCloseMs, RingPauseMs, RingRadius, RingMinRadius, RingSteps, RingDmgPct, RingDmgGrow, RingGrievous, RingChar, RingWholeMapMs,
    // battle objects (power flowers, blast cones, pillars, gates, launchers)
    LotusHp, LotusFirstMs, LotusRespawnMs, LotusHealPct, LotusShield, LotusShieldMs, LotusManaPct, LotusRefundPct,
    ConeFirstMs, ConeRespawnMs, ConeKnock, PillarFormMs, PillarDmgPct, PillarKnockMs, GateTravelMs, GateCdMs,
    CannonVanishMs, CannonRange, CannonRangeLate, CannonShield, CannonShieldLevel, CannonDmg, CannonDmgLevel, CannonKnockMs, CannonCdMs,
    // augments and anvils (Arena; Odyssey)
    AugChoices, AugMax, AugRerolls, AugOffersMax, AnvilChoices,
    // random events (Nexus Blitz)
    EventEveryMs, EventJitterMs, EventWarnMs, EventFirstMs, EventLengthMs, EventMask, EventGold,
    // On Fire! (Nexus Blitz)
    FireKills, FireBurn, FireCdPct, FireTakenMelee, FireTakenRanged, FireBounty, FireBountyTeam,
    // sudden death (Nexus Blitz: the shrines become marching golems)
    SuddenAtMs, SuddenEndMs, SuddenGolemHp, SuddenGolemAd, SuddenRespawnMs,
    // brawlers and the second currency (Black Market Brawlers)
    ShellMs, ShellKill, ShellAssist, ShellEpic, BrawlerCost,
    // ascension (the Ascendant's claim buff)
    AscClaimMs, AscHpBase, AscHpLevel, AscPowerBase, AscPowerLevel, AscPenPct, AscHaste, AscHealCut, AscReturnMs, AscKnock,
    // the star well (Dark Star: a black hole; champions only die in it)
    StarPull, StarPullMissing, StarRadius, StarNoDeath, StarPoints,
    // waves of monsters / bots (Odyssey, Doom Bots)
    WaveEveryMs, WaveCount, WaveGrow, WaveBossAt, WaveTeam, DoomDmgPct, DoomXpPct, DoomHaste,
    // the book of ultimates (Ultimate Spellbook)
    BookOffers, BookPickMs, BookCdMs, BookSwapFirstMs, BookSwapEveryMs, BookSwapGold, BookSwapBonus,
    PickSummonersOnly,  // [U-784] keep earlier key indices stable
    CampRadius, MinionFocus, CampRespawnMs,
    CapDamageInterrupt, CapNoStealth, CapFixedRevert, CapVisionRadius, CapTrueSight, CapBuffStats,
    MinionGoldFlat, CampMirrorX, WispEnergy, WispFury,
    Count
};
// which block a key belongs to (its Mech switch)
enum class MB : std::uint8_t {
    Economy, Match, Pick, Capture, Score, Quest, Pads, Aura, Boss, Snowball, Pups, Rounds, Ring, Battle, Augments, Events, OnFire,
    Sudden, Brawlers, Ascension, Star, Waves, Book, Count
};
struct ModeKeyInfo {
    const char* key;
    const char* title;
    std::int32_t def, lo, hi;
    MB block;
};
extern const ModeKeyInfo kModeKeys[std::size_t(MK::Count)];

// ---- lists (comma separated: "economy.respawn_s 11,13,15")
enum class ML : std::uint8_t {
    RespawnS,      // death timers by death count (ARAM), seconds; empty = the normal formula
    CapSpeed,      // capture speed by capturers in % (1, 2, 3 … units): 100,160,220,270,300
    RoundLevel,    // the level of every champion in round i (1-based list)
    RoundGold,     // gold given at the shop phase of round i
    RoundDamage,   // team health lost by a team that loses round i (the last value repeats)
    AugRounds,     // rounds (or minutes when there are no rounds: AugAtMin) with an augment choice …
    AugRarity,     // … and its rarity (0 clay, 1 jade, 2 spirit-glass)
    AnvilRounds,   // rounds with a free forge (anvil) …
    AnvilKind,     // … its kind (0 stats, 1 item)
    AugAtMin,      // augment choices at these match minutes (no rounds: Odyssey)
    BrawlerUp,     // costs of the brawler upgrades (levels 1 … 3)
    BrawlerAd,     // + attack per level
    BrawlerHp,     // + health per level
    PickSummoners, // [U-699] the summoner spells the mode allows (Summoner numbers: 1 Wind Step, 2 Kindle …); empty = all
    StructHpPct,   // [tune-3v3] structure health % by tier: outer, inner, inhibitor turret, Nation Shrine turret, inhibitor, Nation Shrine
    // Optional absolute values by turret tier (1 … 4). Explicit zero HP omits a tier.
    TurretHp, TurretHpPerEnemy, TurretAd, TurretAdPerMin, TurretAdCap, TurretAdFirstS,
    TurretPeriodMs, TurretArmor, TurretMr, TurretBackdoorResist, TurretGold, TurretRegen,
    TurretRange, TurretSight, TurretShotSpeed,
    TurretHeat,   // bonus damage per mille by consecutive shot on champions, starting with the first
    TurretHeatKeep, TurretHelpVictim,   // stacks kept on switch by tier, measure call range from victim
    Count
};
inline constexpr const char* kModeListKeys[] = {"economy.respawn_s", "capture.speed", "round.level", "round.gold", "round.damage",
                                                "augment.rounds", "augment.rarity", "anvil.rounds", "anvil.kind", "augment.at_min",
                                                "brawlers.upgrade", "brawlers.attack", "brawlers.health", "pick.summoners", "match.structure_hp_pct",
                                                "match.turret_hp", "match.turret_hp_per_enemy", "match.turret_ad", "match.turret_ad_per_min",
                                                "match.turret_ad_cap", "match.turret_ad_first_s", "match.turret_period_ms", "match.turret_armor",
                                                "match.turret_mr", "match.turret_backdoor_resist", "match.turret_gold", "match.turret_regen",
                                                "match.turret_range", "match.turret_sight", "match.turret_shot_speed", "match.turret_heat",
                                                "match.turret_heat_keep", "match.turret_help_victim"};
static_assert(std::size(kModeListKeys) == std::size_t(ML::Count));

// ---- what a mode places on the map (map file / preset: "object <kind> <x> <y> [m] [name]"; m = also at the mirror point)
enum class ModeObjKind : std::uint8_t {  // ([merge] not ObjKind: that is sec-epic's objectives, mobs/objectives.hpp)
    Point,      // a capture point (Dominion: Spirit Seal)
    Altar,      // a capture point that seals after a capture (Twisted Treeline: Spirit Altar)
    Heal,       // a health relic pad (Life Bloom)
    Speed,      // a speed shrine (Wind Ring)
    Wisp,       // heal + speed (the ghost relic: Wisp Bloom)
    Core,       // the greater relic (Great Spirit Core: shield + a strike on hits)
    Lotus,      // a power flower (Spirit Lotus)
    Cone,       // a blast cone (Geyser Cone)
    Pillar,     // a pillar that falls when hit (Earth Pillar)
    Gate,       // a hex-gate (Wind Gate): two make a pair (the next one of the list)
    Cannon,     // a launcher by the fountain (Surge Cannon)
    Forge,      // a forge (anvil) in a team's shop area (Elemental Forge)
    Pup,        // a frost pup's home (poro)
    Pit,        // an arena pit (rounds fight in them; the closing ring's centre)
    Spawn,      // a team's spawn (teams > 2; name = the team number 1 … 8)
    Claim,      // where the ascendant stands (Ascension; name = the monster)
    Well,       // the star well (Dark Star's black hole)
    MistGate,   // a base gate (the first seconds: nobody leaves the base)
    Count
};
inline constexpr const char* kObjKindKeys[] = {"point", "altar", "heal", "speed", "wisp", "core", "lotus", "cone", "pillar", "gate",
                                               "cannon", "forge", "pup", "pit", "spawn", "claim", "well", "mist_gate"};
static_assert(std::size(kObjKindKeys) == std::size_t(ModeObjKind::Count));
// the still unit of each kind: its name (net::kMobNames: the model is its slug); nullptr = no unit (only a place)
inline constexpr const char* kObjUnitNames[] = {"Spirit Seal", "Spirit Altar", "Life Bloom", "Wind Ring", "Wisp Bloom", "Great Spirit Core",
                                                "Spirit Lotus", "Geyser Cone", "Earth Pillar", "Wind Gate", "Surge Cannon",
                                                "Elemental Forge", "Frost Pup", nullptr, nullptr, nullptr, "Star Well", "Mist Gate"};
static_assert(std::size(kObjUnitNames) == std::size_t(ModeObjKind::Count));
struct ModeObject {
    ModeObjKind kind = ModeObjKind::Point;
    CellPt cell{0, 0};
    bool mirrored = false;
    std::string name;  // a capture point's name, a spawn's team number, a claim's monster …
    bool operator==(const ModeObject&) const = default;
};

struct ModeRules {
    std::array<std::int32_t, std::size_t(MK::Count)> v{};
    std::array<std::vector<std::int32_t>, std::size_t(ML::Count)> lists;
    std::string shop_deny, shop_allow;  // item names (comma separated): not sold / only these sold (Dominion's item set)
    std::string shop_extra, shop_start; // [U-699] the mode's own items (ItemDef::mode_only: sold only where listed) / what everyone starts with
                                        // instead of the era's trinket (Twisted Treeline: no wards, a sweeper)
    std::string boss;                   // the monster whose kill gives the boss buff (Vilemaw-like)
    std::string wisp_fury_users;        // which Rage meters represent fury
    std::vector<ModeObject> objects;    // what the map / preset places ("object" lines)
    ModeRules();
    [[nodiscard]] std::int32_t operator[](MK k) const { return v[std::size_t(k)]; }
    [[nodiscard]] const std::vector<std::int32_t>& list(ML l) const { return lists[std::size_t(l)]; }
    // the value of round r (1-based) of a list (the last one repeats; empty: def)
    [[nodiscard]] std::int32_t at(ML l, int r, std::int32_t def = 0) const;
    bool operator==(const ModeRules&) const = default;
};
// "economy.start_gold" … / a list key / "shop.deny" "shop.allow" "shop.extra" "shop.start" "boss.monster" / "object <kind> …" ← text.
// false = not a mode key
bool set_mode_rule(ModeRules& m, std::string_view key, std::string_view value);
[[nodiscard]] std::vector<std::pair<std::string, std::string>> mode_rule_lines(const ModeRules& m);  // only what differs from the defaults
[[nodiscard]] bool parse_object(std::string_view text, ModeObject& out);  // "<kind> <x> <y> [m] [name]"
[[nodiscard]] std::string object_line(const ModeObject& o);

// ---- mode presets: a mode = rule lines on a map (or on any map). The lobby picks one (MatchConfig::preset), then switches blocks.
struct ModePreset {
    std::string_view id, name, desc;
    std::string_view map;    // the map it is made for ("" = any map: the lobby's)
    std::string_view lines;  // rule lines, one per line: "<key> <value>" (also allow.<mech>, rule.<key>, object …)
};
[[nodiscard]] std::span<const ModePreset> mode_presets();  // index 0 = "Normal" (nothing changed)
[[nodiscard]] int mode_preset_index(std::string_view id);  // [U-699] −1 = none of that id
// ([U-700] the lobby's game-loadout tab lists the presets itself: match/pipeline.hpp builtin_game_loadouts)
// the lobby's choice (server and every client the same): the preset, the blocks the owner switched (bit per Mech of the mode
// blocks: kModeMechs order; 2 bits each: 0 as the preset, 1 off, 2 on)
void set_mode_preset(int preset, std::uint64_t block_switches = 0);
[[nodiscard]] int mode_preset();
// the preset's lines as a level of the rules (MapRules: only what the preset sets; allow / rule values unset elsewhere), and the lobby's
// block switches as an allow level (game_rules.cpp levels())
struct MapRules;
struct AllowList;
enum class Mech : std::uint8_t;
[[nodiscard]] Mech mode_mech(MB b);  // the Mech switch of a block (game_rules.hpp: ModeEconomy + b)
[[nodiscard]] bool mode_on(MB b);    // allows(mode_mech(b))
[[nodiscard]] const MapRules& preset_rules();
[[nodiscard]] const AllowList& lobby_block_allow();
void apply_preset_lines(MapRules& r);  // the preset's lines over a map's rules (maps.cpp cur_rules)
[[nodiscard]] const std::vector<std::pair<std::string, std::string>>& mode_preset_lines();  // [U-698] the preset's lines ("@" bases expanded)
// the preset's per-champion balance row (aura.balance: "balance.<champion name> dealt,taken,heal,shield,tenacity,haste"; "" = none)
[[nodiscard]] std::string_view mode_balance_line(std::string_view champion);
// the current rules of the mode blocks (the map, the preset, the version): cached per rules change
[[nodiscard]] const ModeRules& mode_rules();
[[nodiscard]] inline CellPt opposite_camp(CellPt cell) {
    return mode_on(MB::Match) && mode_rules()[MK::CampMirrorX] ? CellPt{511 - cell.first, cell.second} : mirror(cell);
}
// [U-695] the teams of a match with these rules (match.teams where the match block is on, else the usual two): the World, the lobby
[[nodiscard]] int mode_team_count();
// [U-699] whether a summoner spell (its Summoner value) may be picked (the list pick.summoners); [leftovers] the loadout parts a mode allows
// are the game key loadout.parts (pick.loadout is its alias)
[[nodiscard]] inline bool mode_summoners_only() { return mode_on(MB::Pick) && mode_rules()[MK::PickSummonersOnly]; }
[[nodiscard]] bool mode_summoner_allowed(std::uint8_t summoner);
[[nodiscard]] bool mode_summoner_listed(std::uint8_t summoner);  // (named in that list: a mode's own spell, Moon Calm)
// a named in-match item list ("a, b, c"): is `name` one of them
[[nodiscard]] bool name_listed(std::string_view list, std::string_view name);
// every object of the current map ("object" lines of the map file: MapRules::mode) or of the preset (its own replace the map's);
// mirror copies NOT added (ModeObject::mirrored)
[[nodiscard]] const std::vector<ModeObject>& mode_objects();

// ---- augments (Arena "augments"; here: Charms of the Four) — data in modes.cpp
enum class AugEffect : std::uint8_t {
    Stat,          // + a stat (key, value; pct: in % of the stat's total)
    ShieldStart,   // a shield at the start of each combat / every 60 s: value % of the ability power (+ value2 flat)
    LowHeal,       // below 60 % health: heal value % of max health over 3 s (once per 60 s)
    TakedownPower, // takedowns give + value attack and ability power (permanent stacks)
    ChainHit,      // value % of my damage to champions also hits the nearest other enemy champion within 800
    UltShield,     // casting the ultimate: untargetable value ms (cooldown value2 ms)
    HealToDamage,  // value % of my heals on me become magic damage around me (1000)
    ImmobileArmor, // immobilising an enemy: + value defence and elemental defence for 10 s (stacks 10)
    CritSpeed,     // a critical hit: + value % attack speed for 4 s (stacks 5)
    Gold,          // value gold at once (economy augments)
    Executioner,   // + value % damage to enemies below 50 % health
    Orbit,         // value stars orbit me, each hit on an enemy champion: value2 magic damage (1 s per star)
    Count
};
struct AugmentDef {
    const char* name;  // our own name
    const char* desc;
    std::uint8_t rarity;  // 0 clay (silver), 1 jade (gold), 2 spirit-glass (prismatic)
    AugEffect fx;
    std::uint8_t stat;  // StatKey for Stat
    bool pct;           // Stat: value (and value2) in hundredths of % of the stat
    std::int32_t value;
    std::uint8_t stat2;  // Stat: a second stat (0 with value2 0: none) …
    std::int32_t value2; // … its value; other effects: their second number
    std::uint8_t tags;   // bit 1 fighter, 2 mage, 4 tank, 8 support (bots pick by these)
};
[[nodiscard]] std::span<const AugmentDef> augments();
// what a forge (anvil) offers: the stat bundles (kind 0) — the item forge offers items
struct ForgeStat {
    const char* name;
    std::uint8_t stat;
    std::int32_t value;  // in the stat's units (hundredths where the stat uses them)
};
[[nodiscard]] std::span<const ForgeStat> forge_stats();

}  // namespace em
