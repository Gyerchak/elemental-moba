#pragma once
// [U-698][U-700][U-701] THE ENTERING-GAME PIPELINE (docs/game-setup.md). Every lobby — the practice tool, bot games, custom games,
// servers — picks in this order (the lobby's "Game loadout" tab shows the five steps):
//   1 VERSION         versions/<name>/version.txt (+ patches/*.txt): the game's numbers, what exists, the version keys below, its patches
//   2 MAP             a built-in map or custom_maps/<id>.emap: terrain, lanes, minion waves, monsters and their behaviour, base settings
//   3 RESOURCE PACKS  resourcepacks/<pack>/ in order (the first wins): only looks and sounds, never a rule
//   4 GAME MODE       a mode preset (match/modes.cpp): rule lines + the objects it places; what loadouts may use
//   5 RULES           the server's rules: the lobby's systems (rule set), the mode blocks the owner switched, the server's own lines
// Every setting of a match is then resolved through ONE priority, LOWEST FIRST (a higher level wins over every lower one):
//   Game     the built-in defaults (and the defaults for the sections that are on)
//   Map      the map's base settings (map file / MapDef::rules); a champion's own rule values (.champ rule.<key>) sit just above it
//   Version  the version's changes: for every map (rule.<key>, allow.<name>, <game key>, map.*.<key>), then for this map
//            (map.<id>.<key>), then for one champion (rule.<champion>.<key>)
//   Mode     the mode preset's lines
//   Rules    the lobby's systems, the switched mode blocks, the server's own rule lines (server.cfg rules = …)
//   Patch    the version's patches whose conditions hold (on this map, in this mode, with these systems, for this champion)
// The same order holds for the rule values (game_rules.hpp), the allow lists, the map settings (MapRules), the mode numbers and the
// game keys of this file. pipeline_trace() lists every value with the level it came from and what it overrode.
#include <array>
#include <bitset>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace em {

struct Loadout;
struct StatMod;
struct KeystoneDef;

enum class Level : std::uint8_t { Game, Map, Version, Mode, Rules, Patch, Count };
inline constexpr const char* kLevelKeys[] = {"game", "map", "version", "mode", "rules", "patch"};
inline constexpr const char* kLevelTitles[] = {"Game defaults", "Map base settings", "Version", "Game mode", "Rules", "Patches"};
static_assert(std::size(kLevelKeys) == std::size_t(Level::Count) && std::size(kLevelTitles) == std::size_t(Level::Count));

// ---- game keys: what a version (and every higher level) says about the match beyond numbers. "" / "-" = unset (the next lower
// level decides; at the bottom: the defaults for the sections that are on). Lists are comma separated.
enum class GK : std::uint8_t {
    LoadoutParts,  // loadout.parts   which loadout parts players may pick: keystone tree shards runes quints masteries aspects (all / none)
    Champions,     // champions       which champions are available: all <name> -<name> (left to right)
    HudStats,      // hud.stats       the stats the HUD shows, in order (the first 6 always, the rest with C)
    TooltipStats,  // tooltip.stats   the stats the tooltips show in a skill's scaling: elemental_power attack bonus_attack ability_power health
    StatSystems,   // stats.system    whose stat system the champions' base stats follow: auto core league dota smite (stat_systems.hpp)
    HitboxSystem,  // hitbox.system   [U-712] the units' hitbox shapes: auto core league dota smite (mobs/hitbox_systems.hpp)
    TurnSystem,    // turn.system     [U-715] how units turn: auto core league dota smite (World::turn_towards)
    HitboxCollision,  // hitbox.collision [U-761] the Elemental-Moba hitboxes' collision box: on (what blocks is a box of collision_size %
                      //                  of the hitbox: 50 by default) / off (the whole hitbox blocks, as before)
    // [U-742] the setup parts (match/setup_parts.hpp): ONE version id of the part, or auto (as before)
    PartTurret, PartFountain, PartNexus, PartHomeguard, PartSpawns, PartMinions,  // turret fountain nexus homeguard spawns minions
    Talents,       // talents         [U-732] the systems whose matches start with the talent tree on: core league dota smite (all / none);
                   //                 the lobby owner still switches it per match (Features → Talents)
    PartAttackDistance,  // attack_distance   range checks during a basic attack's windup
    QChoices, RuneEra,
    CombatProfile,       // combat.profile    league selects physical, magic and true damage without bending
    Count
};
struct GameKeyInfo {
    const char* key;
    const char* title;
};
inline constexpr GameKeyInfo kGameKeys[] = {
    {"loadout.parts", "Loadout parts players may pick"}, {"champions", "Champions available"}, {"hud.stats", "Stats shown in the HUD"},
    {"tooltip.stats", "Stats the tooltips show"},        {"stats.system", "Stat system of the champions"},
    {"hitbox.system", "Hitbox system of the units"},     {"turn.system", "Turn-rate system of the units"},  // [U-712][U-715]
    {"hitbox.collision", "Collision box of the Elemental-Moba hitboxes"},                                  // [U-761]
    {"turret", "Turret behaviour"}, {"fountain", "Fountain"}, {"nexus", "Nexus / ancient / titan"},          // [U-742]
    {"homeguard", "Homeguard"}, {"spawns", "Spawn times of minions and camps"}, {"minions", "Minion behaviour"},
    {"talents", "Systems with the talent tree on"},  // [U-732]
    {"attack_distance", "Autoattacks"},
    {"q.choices", "Choose alternative Q"}, {"runes.era", "Rune page rules"},
    {"combat.profile", "Combat profile"},
};
static_assert(std::size(kGameKeys) == std::size_t(GK::Count));
struct GameKeys {
    std::array<std::string, std::size_t(GK::Count)> v;
    std::array<bool, std::size_t(GK::Count)> set{};
    [[nodiscard]] const std::string* get(GK k) const { return set[std::size_t(k)] ? &v[std::size_t(k)] : nullptr; }
    bool operator==(const GameKeys&) const = default;
};
[[nodiscard]] int game_key_index(std::string_view key);  // −1: not a game key
// false: a bad value (an unknown part / stat / system); champion names are checked where champions are known (check_champion_list)
bool set_game_key(GameKeys& g, std::string_view key, std::string_view value);
// [leftovers] pick.loadout, the mode key of the old 3v3 mode (bits: 1 keystone, 2 tree, 4 shards, 8 classic runes + quints, 16 masteries, 0 … 31),
// is only another way to write the game key loadout.parts: it sets that key (the aspects stay), so a mode preset, a map, a version, a rule
// line and a patch all meet in loadout_part_on and the levels decide which wins. false: not a number 0 … 31
bool set_pick_loadout(GameKeys& g, std::string_view bits);
[[nodiscard]] std::vector<std::pair<std::string, std::string>> game_key_lines(const GameKeys& g);
// [U-742] a game key as the levels set it, without the defaults (the setup parts: "" = auto; safe while the allow lists are built)
[[nodiscard]] std::string picked_game_key(GK k);
[[nodiscard]] bool league_combat();
[[nodiscard]] bool q_choices_enabled();
[[nodiscard]] std::uint8_t rune_era();
[[nodiscard]] bool sky_enabled();
[[nodiscard]] bool match_key_visible(std::string_view key);
// "" = fine, else the bad word ([U-769] names are not checked against the roster: pack champions join after the version and rules)
[[nodiscard]] std::string check_champion_list(std::string_view value);

enum class LoadoutPart : std::uint8_t { Keystone, Tree, Shards, Runes, Quints, Masteries, Aspects, Count };
inline constexpr const char* kLoadoutPartKeys[] = {"keystone", "tree", "shards", "runes", "quints", "masteries", "aspects"};
static_assert(std::size(kLoadoutPartKeys) == std::size_t(LoadoutPart::Count));
// the stats the HUD can show (hud.stats); attack_range is no StatKey
inline constexpr const char* kHudStatKeys[] = {
    "attack", "elemental_power", "defence", "elemental_defence", "attack_speed", "move_speed", "attack_range", "haste", "tenacity",
    "model_size", "cast_speed", "crit_chance", "crit_damage", "arcane_power", "martial_power", "skill_amp", "omnivamp", "heal_amp",
    "self_heal", "heal_shield_power", "buff_power", "ability_power", "magic_pen", "strength", "agility", "intelligence", "magic_resist",
    "evasion", "hp_regen", "elemental_strength", "grievous_on_hit", "regen_cut_on_hit", "shield_break", "shield_break_on_hit",
    "post_mitigation_pct", "post_mitigation_taken_pct", "post_mitigation_block"};  // ([U-764])
inline constexpr const char* kTooltipStatKeys[] = {"elemental_power", "attack", "bonus_attack", "ability_power", "health"};

// ---- what is active now (the current map, version, mode preset, rules and patches; cached per rules change)
[[nodiscard]] const std::string& game_key(GK k, int champ = -1);              // its value, or the defaults for the sections on
[[nodiscard]] Level game_key_level(GK k, int champ = -1);                     // where that value came from (Game = a default)
[[nodiscard]] std::vector<std::string> game_key_list(GK k, int champ = -1);   // a list key split at the commas
[[nodiscard]] bool list_has(GK k, std::string_view item, int champ = -1);     // e.g. list_has(GK::HudStats, "strength")
[[nodiscard]] bool loadout_part_on(LoadoutPart p);
[[nodiscard]] inline bool classic_loadout_only() {
    using P = LoadoutPart;
    return loadout_part_on(P::Runes) && loadout_part_on(P::Quints) && loadout_part_on(P::Masteries) &&
           !loadout_part_on(P::Keystone) && !loadout_part_on(P::Tree) && !loadout_part_on(P::Shards) && !loadout_part_on(P::Aspects);
}
// Shared by received loadouts, bots and the client view of a saved page.
[[nodiscard]] bool allowed_bonus(const StatMod& mod);
[[nodiscard]] bool allowed_keystone(const KeystoneDef& key);
[[nodiscard]] Loadout allowed_loadout(Loadout page);
[[nodiscard]] Loadout match_loadout(Loadout l);  // the parts this match does not use are cleared (the server and the world use it)
[[nodiscard]] bool champion_available(int champ);
[[nodiscard]] std::uint8_t match_ruleset();      // the lobby's rule set (RuleSet), as set_match_ruleset got it
// [U-732] the game key talents lists this rule set's system (0 core = as the map and version say, 1 league, 2 dota, 3 smite): its matches
// start with the talent tree on (default_features)
[[nodiscard]] bool talents_in_system(std::uint8_t ruleset);

// ---- level Rules: the server's own lines ("<key> <value>" per line or separated by ';': rule.<key>, allow.<name>, a game key, a map
// setting, a mode number). The server sends them in the lobby: every client resolves the same values.
[[nodiscard]] std::string check_rule_lines(std::string_view text);  // "" = fine, else the first bad line and why
void set_server_rules(std::string_view text);                       // (bad lines are left out)
// [U-698] the rule lines as single "key value" pairs (';' or new lines between them, '#' comments)
[[nodiscard]] std::vector<std::pair<std::string, std::string>> rule_line_pairs(std::string_view text);

// ---- patches: part of a version's files (version.txt "[patch <name>]" blocks, versions/<name>/patches/*.txt). Each one says what
// it changes (any version line) and in which case: when.map, when.mode, when.systems (core / league / dota / smite: the lobby's rule
// set), when.champion. An empty condition = any. Its settings are level Patch (the highest); its number lines (champion., skill.,
// item., setup., unit., aspect.) change the game's tables while it holds (versions.cpp applies them again when the case changes).
struct Patch {
    std::string name, desc, file;
    std::vector<std::string> maps, modes, champions;
    std::vector<std::uint8_t> rulesets;
    std::vector<std::pair<std::string, std::string>> settings;  // level Patch: rule. allow. map settings, mode numbers, game keys
    std::vector<std::pair<std::string, std::string>> tables;    // the number lines (versions.cpp)
    std::vector<int> line_nos;                                   // (of the table lines, for the errors)
};
void set_version_patches(std::vector<Patch> p);  // versions.cpp
[[nodiscard]] const std::vector<Patch>& version_patches();
[[nodiscard]] bool patch_holds(const Patch& p);  // its map / mode / systems conditions hold now (a champion condition: per champion)
// the rules levels of the active patches: every champion, and the champion-only ones (for rule_value / game_key)
struct MapRules;
[[nodiscard]] const MapRules& patch_rules();
[[nodiscard]] const MapRules* patch_rules_for(int champ);  // nullptr: no patch for this champion
[[nodiscard]] const MapRules& server_rule_level();         // the server's lines as one level
// the lines of a level as they were written (maps.cpp cur_rules applies them in the pipeline's order; the trace shows them)
[[nodiscard]] const std::vector<std::pair<std::string, std::string>>& server_rule_pairs();
[[nodiscard]] const std::vector<std::pair<std::string, std::string>>& patch_lines();  // the active patches for every champion

// ---- [U-700] GAME LOADOUTS: a ready combination of the five steps, one click in the lobby's "Game loadout" tab. The built-in ones come
// first (Elemental-Moba, the 3v3 two-lane preset, the League-like, Dota-like and Smite-like combinations, every mode preset), then the
// player's own (settings.cfg: game_loadout = <line>). A line:
//   name | version | map | packs | mode | systems | features | description
// version / map / mode: "a|b" is not possible inside a line, write "a/b" = the first that exists ("" = keep the lobby's; an empty map with
// a mode made for one map = that map); packs: resource packs in order, comma separated ("" = keep); systems: the rule set 0 … 3;
// features: the Feature bits (Buyback 1 … Glyph 64).
struct GameLoadout {
    std::string name, desc, version, map, packs, mode;
    std::uint8_t systems = 0;
    std::uint16_t features = 0;
    std::string parts{};  // [U-742] the setup parts ("turret league_s9; …": setup_parts.hpp; "" = every part as the game has it)
    bool own = false;  // the player's (it can be deleted)
    int pick = -1;  // older loadouts keep the lobby pick style
    std::uint64_t blocks = 0;
    bool operator==(const GameLoadout&) const = default;
};
[[nodiscard]] std::vector<GameLoadout> builtin_game_loadouts();
[[nodiscard]] std::string game_loadout_line(const GameLoadout& g);
[[nodiscard]] bool parse_game_loadout(std::string_view line, GameLoadout& out);
[[nodiscard]] std::string first_existing(std::string_view ids, bool maps_not_modes);  // "a/b" → the first map / mode preset id there is ("" none)
inline constexpr std::string_view kThreeVThreeMode = "hollow_altars/twin_altars";  // [U-700][U-699] the 3v3 two-lane preset (cmp-modes)

// ---- the trace: every value set now, where it came from (the highest level that sets it) and what it overrode
struct TraceRow {
    std::string key, value;
    Level level = Level::Game;
    std::vector<std::pair<Level, std::string>> under;  // the lower levels that set it too (highest first)
};
[[nodiscard]] std::vector<TraceRow> pipeline_trace(int champ = -1);

}  // namespace em
