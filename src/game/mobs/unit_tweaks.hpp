#pragma once
// [U-546] Minions, monsters and structures are bots that use the game's mechanics: a game version can set them like champions.
//   unit.<name>.<key> = value   (versions/<name>/version.txt, the unit maker writes it)
//   hp, attack, defence, elemental_defence, move_speed, attack_speed, attack_range, size: % of the usual; body = Humanoid / Slim / Broad / Beast;
//   skill1, skill2, skill3 = the name of any skill: the unit casts it by itself at the enemies near it.
//   [U-698] behaviour (monsters): respawn, gold, xp, sight, leash (how far it chases), give_up (how long it chases a target out of its
//   reach): % of its own; aggressive = 0 / 1 (attacks on sight).
//   [U-739] how effects stack ON it (every effect that lands on it, under the effect's own skill / item rule): same_source, other_source,
//   max_stacks, source_is, values (core/stat_rules.hpp; e.g. other_source = Never: a second source's stun does not land while one is on).
// [U-698] They are MAP data first: a map file's "unit.<name>.<key> <value>" lines (the map maker), then the version's unit lines
// (version.txt, its patches), then map.<map id>.unit.… of the version, the mode preset, the server's rules — the pipeline's order
// (match/pipeline.hpp). tweak_of() gives the result for the current map.
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "core/stat_rules.hpp"  // [U-739]

namespace em {

struct SkillDef;
struct BodyDef;
struct UnitTweak {
    std::string name;
    int hp = 100, attack = 100, defence = 100, elemental_defence = 100, move_speed = 100, attack_speed = 100, attack_range = 100, size = 100;
    const BodyDef* body = nullptr;
    std::array<const SkillDef*, 3> skills{};
    int respawn = 100, gold = 100, xp = 100, sight = 100, leash = 100, give_up = 100;  // [U-698] behaviour, % of its own
    int aggressive = -1;                                                            // [U-698] −1 its own, 0 / 1
    int collision = -1;                                                             // [U-761] its collision box, % of its hitbox (−1: 50)
    // [U-764] its post-mitigation damage (Stats post_mit_*): + % dealt, + % taken (minus = less), a flat block (points) off every hit it takes
    int post_mit_dealt = 0, post_mit_taken = 0, post_mit_block = 0;
    StackRule stack{};  // [U-739] how effects stack on it (same_source, other_source, max_stacks, source_is, values: core/stat_rules.hpp)
    std::uint32_t set = 0;  // [U-698] bit per key of kUnitKeys that a line set (the levels lay over each other key by key)
};
// [U-698] the keys of a unit line, in the bit order of UnitTweak::set
inline constexpr const char* kUnitKeys[] = {"hp", "attack", "defence", "elemental_defence", "move_speed", "attack_speed", "attack_range", "size",
                                            "body", "skill1", "skill2", "skill3", "respawn", "gold", "xp", "sight", "leash", "give_up", "aggressive",
                                            "collision",  // ([U-761])
                                            "post_mitigation_pct", "post_mitigation_taken_pct", "post_mitigation_block",  // ([U-764])
                                            "same_source", "other_source", "max_stacks", "source_is", "values"};  // ([U-739])
static_assert(std::size(kUnitKeys) <= 32);
[[nodiscard]] std::vector<UnitTweak>& unit_tweaks();  // the version's (the unit maker edits them)
[[nodiscard]] const UnitTweak* tweak_of(const std::string& name);  // [U-698] the current map's, every level laid over it
// [U-698] one line into a list ("" or why not) — the map's lines and the levels over the version use it
std::string apply_unit_line_to(std::vector<UnitTweak>& list, const std::string& name, const std::string& key, const std::string& value);
void clear_unit_tweaks();  // the version's are gone (restore_official_numbers)
[[nodiscard]] std::vector<std::string> tweakable_units();  // every name there is: minions, structures, monsters

}  // namespace em
