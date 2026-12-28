#pragma once
// [U-95] Own game versions: a copy of the official game with a few changed numbers (balance tests).
//
//   versions/<name>/version.txt
//       description = A small balance test
//       (any number: 570, +40, -20%, +30%, *1.5 — relative to the official value [U-482])
//       champion.Aang.hp = 570                    # champion stat (same keys as own champions: hp, attack, ep_per_level,
//                                                 #   defence, elemental_defence, move_speed, attack_range, attack_speed)
//       skill.Fire Bolt.damage = 90               # skill number: damage, damage_per_rank, ep, ad, range, width, speed,
//                                                 #   radius, cast_ms, cooldown_ms, cost, duration_ms, cc_ms, cc_value,
//                                                 #   ultimate (0/1), unlock_level, rank_step, rank_cap  [U-291]
//
//       mods = lol                                # [U-478] content that exists ONLY in this version (items with .mod = "lol")
//       map.<map id>.<key> = value                # [U-578] a change for ONE map (wins over the map's own setting): classic_recall (0/1),
//                                                 #   sky_events (bits: 1 eclipse, 2 full moon, 4 comet, 8 alignment; 15 = all),
//                                                 #   day_night (0/1), day_seconds (30..600), vision_pct (30..300), vision_shape (0 eyes, 1 circle, 2 cone)
//                                                 #   [U-696] elevation (elemental / league / dota / smite), elevation_era (dota_era, 7.41,
//                                                 #   7.22e, 7.06, 6.87, classic, off: Dota-like uphill misses)
//                                                 #   [U-590] rule.<key> (a rule value only for that map)
//       rule.<key> = value                        # [U-590] a rule value for every map (game/match/game_rules.hpp: crit_damage,
//       rule.<champion>.<key> = value             #   skill_crit_damage, very_damage, cc_crit_damage, evasion_cap; in %) / for one champion
//       allow.<name> = 0 / 1                      # [U-591] allow / disallow a section (core league dota smite margonem), a stat or a
//                                                 #   mechanic for every map (map.<map id>.allow.<name>: for one map); game_rules.hpp
//       resource_pack = my_pack                   # [U-478] a pack from resourcepacks/ that comes with the version
//       hud.stats = attack, defence, …            # [U-698] a game key for every map (match/pipeline.hpp: loadout.parts, champions,
//                                                 #   hud.stats, tooltip.stats, stats.system); map.<map id>.<key> = … for one map,
//                                                 #   map.*.<key> = … any map setting for every map
//       [patch Swamp nerf]                        # [U-698] PATCHES (the highest level): until the next [patch …] / the end; also
//       desc = Aang is too strong there           #   versions/<name>/patches/*.txt (one patch a file). Conditions (empty = any):
//       when.map = foggy_swamp                    #   when.map (map ids), when.mode (mode preset ids), when.systems (core league
//       when.mode = twin_altars                   #   dota smite: the lobby's rule set), when.champion (names: then only rule.<key>
//       champion.Aang.hp = -5%                    #   lines, game keys and that champion's champion. / skill. / aspect. lines)
//       rule.crit_damage = 150                    #   Any other version line; map settings are written alone (no "map.<id>.")
//   versions/<name>/pack/                         # [U-478] the version's OWN assets (a resource pack: icons/items/…)
//
// A skill change applies to every skill with that name (champion skills, Q options, specials).
// The server tells joining players its version; a player who has the same folder switches to it.
// Any mistake (unknown champion / skill / key, bad number) = the version is refused with the reason.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include <string_view>

namespace em {

inline constexpr const char* kOfficialVersion = "official-0.1";

// [U-535] the lines of a version file, one by one (what the item maker and the loadout maker preview)
struct ItemDef;
struct ChampionDef;  // [U-769]
std::string apply_item_line(const std::string& name, const std::string& key, const std::string& value);
std::string apply_unit_line(const std::string& name, const std::string& key, const std::string& value);  // [U-546]
std::string apply_setup_text(const std::string& kind, const std::string& name, const std::string& key, const std::string& value);
struct ItemKey;  // [U-718] game/item_keys.hpp
[[nodiscard]] std::int64_t item_key_number(const ItemDef& d, const ItemKey& k);  // Num: the written unit; Flag 0 / 1; Name, Bits: the number
[[nodiscard]] std::string_view item_key_text(const ItemDef& d, const ItemKey& k);  // Text, Item, Skill
[[nodiscard]] std::vector<std::string> list_versions();  // official first, then versions/<name>/ folders
// Switch the game's numbers to this version. Returns "" when fine, else why it failed (the official numbers stay).
std::string apply_version(const std::string& name, int* changes = nullptr);
// The data actually parsed, including sorted patches and pack overrides, frozen at match start.
[[nodiscard]] const std::string& version_snapshot();
// [U-698] the map / mode preset / lobby systems changed (maps.cpp, modes.cpp, game_rules.cpp): the patches whose case holds now
void version_context_changed();
// [U-769] a champion joined the roster (a pack's, an own one: after the version was read): the version's and the holding patches'
// lines for it and its skills. A champion / skill / aspect line whose champion is not in the roster waits for it (no error).
void version_champion_joined(ChampionDef& c);
[[nodiscard]] std::vector<std::string> active_patch_names();  // the patches that hold now ("name (champion)" for one champion's)
[[nodiscard]] std::vector<std::pair<std::string, std::string>> version_unit_lines();  // its unit.<name>.<key> lines (every map; the trace)
[[nodiscard]] const std::string& current_version();
[[nodiscard]] std::string version_description(const std::string& name);
[[nodiscard]] std::string next_server_version_name(const std::string& server_name, const std::string& date);  // [U-525]
[[nodiscard]] std::string version_id(const std::string& name);  // [U-375] computed from its files
[[nodiscard]] std::vector<std::pair<std::string, std::string>> version_files(const std::string& name);  // [U-374] relative path, text
bool store_version_files(const std::string& name, const std::vector<std::pair<std::string, std::string>>& files);
// [U-478] the active version's mods and assets
[[nodiscard]] bool mod_enabled(std::string_view mod);
[[nodiscard]] std::vector<std::string> version_pack_dirs();  // leaf to base
[[nodiscard]] std::string version_pack_dir();     // "versions/<name>/pack" when it exists, else ""
[[nodiscard]] const std::string& version_linked_pack();  // `resource_pack = …` of the version ("" = none)

}  // namespace em
