#pragma once
// [U-590] RULE VALUES: one priority for every global number of the game (e.g. the crit damage), ENGINE-EXTRAS [X-289].
// The first level that sets a value wins:
//   0 the game version, for one champion    version.txt   rule.<champion>.<key> = value
//   1 the game version: for this map first  version.txt   map.<map id>.rule.<key> = value
//                       then for every map  version.txt   rule.<key> = value
//   2 the champion's own value              .champ        rule.<key> = value
//   3 the map                               map file      rule.<key> value   (the map maker: Settings)
//   4 the game                              kRules        (the default)
// Values are written in % (175 = × 1.75); kept in hundredths like every stat (17'500).
#include <array>
#include <climits>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace em {

enum class RuleKey : std::uint8_t { CritDamage, SkillCritDamage, VeryDamage, CcCritDamage, EvasionCap, Count };
struct RuleInfo {
    const char* key;    // the name in the files
    const char* title;  // what the makers show
    std::int32_t def, lo, hi;  // hundredths
};
inline constexpr RuleInfo kRules[] = {
    {"crit_damage", "Critical autoattack damage %", 17'500, 10'000, 50'000},
    {"skill_crit_damage", "Critical skill damage %", 15'000, 10'000, 50'000},
    {"very_damage", "\"Very\" hits: damage and crowd control %", 20'000, 10'000, 50'000},
    {"cc_crit_damage", "Critical crowd control %", 15'000, 10'000, 50'000},
    {"evasion_cap", "Highest evasion %", 9'000, 0, 10'000},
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

}  // namespace em
