#pragma once
// [U-590] RULE VALUES: one priority for every global number of the game (e.g. the crit damage), ENGINE-EXTRAS [X-290].
// The first level that sets a value wins:
//   0 the game version, for one champion    version.txt   rule.<champion>.<key> = value
//   1 the game version: for this map first  version.txt   map.<map id>.rule.<key> = value
//                       then for every map  version.txt   rule.<key> = value
//   2 the champion's own value              .champ        rule.<key> = value
//   3 the map                               map file      rule.<key> value   (the map maker: Settings)
//   4 the game                              kRules        (the default)
// Values are written in % (175 = × 1.75); kept in hundredths like every stat (17'500).
//
// [U-591] ALLOW LISTS: which stats and mechanics exist in a match. Every stat (StatKey) and mechanic (Mech) belongs to
// one or more sections. A disallowed one is not shown, not available and does not work at all: a stat gets nothing
// from items, skills, loadouts (World::recompute_stats), items that give only disallowed stats are not sold, the code of
// a mechanic does nothing. Levels, the later one wins: the game (core allowed, the rest not), the map, the game version
// for every map, the game version for this map. In each level a section comes first, then single stats / mechanics.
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

namespace em {

enum class RuleKey : std::uint8_t {
    CritDamage, SkillCritDamage, VeryDamage, CcCritDamage, EvasionCap, HardCcImmunityMs,
    SizeChampion, SizeMinion, SizeStructure, SizeMonster,  // [U-629] the base size of a kind of unit: its hitbox and its picture together
    LavaFriendly,  // [U-658] lava hurts its caster and allies too: this % of its damage and burn (0 = not at all)
    CombustionBackfire,  // [U-672] a combustion cast broken by a stun / knock-up / silence / displacement blows up on the caster: this % of its damage (0 = it only breaks)
    // [U-679] burning trees in stages (ms): a tree on fire loses its leaves and burns this long (water puts it out), then it is a
    // burnt tree; the leaves of one put out grow back after TreeLeavesMs, a burnt (or broken) tree grows back after TreeRegrowMs
    TreeBurnMs, TreeLeavesMs, TreeRegrowMs,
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
    Count
};
struct RuleInfo {
    const char* key;    // the name in the files
    const char* title;  // what the makers show
    std::int32_t def, lo, hi;  // hundredths
};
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
    // [U-690][U-693] (sec-smite) Smite section: bosses and objectives, camps and their buffs, breakable pots, the solo-lane objectives,
    // phoenixes / titan / backdoor protection, the aimed left-click autoattack, ward limits, mode systems, older eras, moon phases,
    // base teleporters
    SmiteObjectives, SmiteCamps, BreakableProps, SoloObjective, SmiteStructures, MouseAttack, SmiteWards, SmiteModes, SmiteLegacy,
    MoonPhases, SmiteTeleporters,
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
    {"scepter", "Scepter upgrades", kSecDota}, {"talents", "Talents", kSecDota}, {"invisibility", "Invisibility", kSecDota}, {"glyph", "Glyph", kSecDota},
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
};
static_assert(std::size(kMechs) == std::size_t(Mech::Count));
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
void set_match_ruleset(std::uint8_t ruleset);  // [U-591] the lobby's rule set: 1 League-like, 2 Dota-like, 3 Smite-like (0: the map and version decide)  // the active game version's list for every map (versions.cpp)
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
        // ([U-614] the status Invisible from skills is core, like Unsensed / Revealed: Mech::Invisibility is the Dota-like
        //  feature around it — its items and their actives)
        default: return Mech::Count;
    }
}

}  // namespace em
