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
#include "game/match/modes.hpp"  // [sec-modes]

namespace em {

enum class RuleKey : std::uint8_t {
    CritDamage, SkillCritDamage, VeryDamage, CcCritDamage, EvasionCap, HardCcImmunityMs,
    SizeChampion, SizeMinion, SizeStructure, SizeMonster,  // [U-629] the base size of a kind of unit: its hitbox and its picture together
    LavaFriendly,  // [U-658] lava hurts its caster and allies too: this % of its damage and burn (0 = not at all)
    CombustionBackfire,  // [U-672] a combustion cast broken by a stun / knock-up / silence / displacement blows up on the caster: this % of its damage (0 = it only breaks)
    // [U-679] burning trees in stages (ms): a tree on fire loses its leaves and burns this long (water puts it out), then it is a
    // burnt tree; the leaves of one put out grow back after TreeLeavesMs, a burnt (or broken) tree grows back after TreeRegrowMs
    TreeBurnMs, TreeLeavesMs, TreeRegrowMs,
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
    // [U-691][U-693] [sec-modes] League modes as systems, one per block of match/modes.hpp (MB order; their code: mechanics/lol_modes.cpp,
    // lol_arena.cpp). A block's numbers default to "off", so the League section alone never starts a mode: a preset sets them
    ModeEconomy, ModeMatch, ModePicks, CapturePoints, ObjectiveScore, ModeQuests, MapPads, ModeAura, BossBuff, Snowball, FrostPups,
    RoundPhases, ClosingRing, BattleObjects, Augments, RandomEvents, OnFire, SuddenDeath, Brawlers, Ascension, StarWell, MonsterWaves,
    Spellbook,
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
