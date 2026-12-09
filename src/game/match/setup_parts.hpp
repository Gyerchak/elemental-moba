#pragma once
// [U-742] SETUP PARTS: six parts of a match, each picked in the lobby (the Game loadout tab) from named HISTORICAL VERSIONS — the turret
// behaviour, the fountain, the nexus (ancient, titan), the homeguard, the spawn times (minion waves, every kind of camp), the minion
// behaviour. A part is a game key (pipeline.hpp: "turret league_s9", any level: a version, a map file, a mode preset, the lobby owner's
// pick, the server's rules, a patch); "auto" (the default) = the game as before: its own rules plus what each section on already adds.
// A version, like an epic era (rule.epic_era), only sets DEFAULTS: its rule values (rule.turret.*, rule.minion.* …, game_rules.hpp) and
// its allow lines sit under every level, so a single `rule.<key>` line anywhere still wins (key by key). The numbers and their sources:
// research/setup-history.md (work folder) and docs/game-setup.md.
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/match/game_rules.hpp"
#include "game/match/pipeline.hpp"

namespace em {

enum class Part : std::uint8_t { Turret, Fountain, Nexus, Homeguard, Spawns, Minions, Count };
inline constexpr const char* kPartKeys[] = {"turret", "fountain", "nexus", "homeguard", "spawns", "minions"};
inline constexpr const char* kPartTitles[] = {"Turrets", "Fountain", "Nexus", "Homeguard", "Spawn times", "Minions"};
static_assert(std::size(kPartKeys) == std::size_t(Part::Count) && std::size(kPartTitles) == std::size_t(Part::Count));

struct PartSet {
    RuleKey key;
    std::int32_t value;  // as written (plain: 40 = 40 %, 1200 = units, 5000 = ms)
};
struct PartVersion {
    std::string id, title, desc;  // the title and the description are shown (through tr())
    std::vector<PartSet> set;
    std::vector<std::pair<std::string, int>> allow;  // allow lines (a mechanic or a section, 0 / 1)
};
// a part's versions: [0] is "auto"
[[nodiscard]] const std::vector<PartVersion>& part_versions(Part p);
[[nodiscard]] int part_version_index(Part p, std::string_view id);  // −1: not a version of this part
// the version in use now (by the pipeline's levels; nullptr = auto)
[[nodiscard]] const PartVersion* part_version(Part p);
// [U-742] the defaults the active versions give: a rule value (kRuleUnset: none) and their allow lines as one level (the lowest)
[[nodiscard]] std::int32_t part_rule_default(RuleKey k);
[[nodiscard]] const AllowList& part_allow_level();

// ---- the lobby owner's picks (level Rules, under the server's own lines): "turret league_s9; fountain dota_7.42" (bad lines are left out)
void set_lobby_parts(std::string_view text);
[[nodiscard]] const std::string& lobby_parts();
[[nodiscard]] std::string lobby_parts_with(std::string_view text, Part p, std::string_view id);  // one part changed ("auto": taken out)
[[nodiscard]] std::string lobby_part_pick(std::string_view text, Part p);                         // its id in a picks line ("" none)
[[nodiscard]] const GameKeys& lobby_part_keys();                                                  // … as a level (pipeline.cpp)
[[nodiscard]] const std::vector<std::pair<std::string, std::string>>& lobby_part_pairs();         // … as lines (the trace)
// the active versions' rule values as lines, "rule.<key>" → "<value> (<part> <version>)" (the trace, level Game)
[[nodiscard]] std::vector<std::pair<std::string, std::string>> part_default_lines();

}  // namespace em
