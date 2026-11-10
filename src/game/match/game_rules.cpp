// [U-590] Rule values and their priority (see game_rules.hpp, ENGINE-EXTRAS [X-289]).
#include "game/match/game_rules.hpp"

#include <algorithm>
#include <format>

#include "core/numbers.hpp"
#include "game/content.hpp"
#include "game/match/maps.hpp"

namespace em {

namespace {
RuleValues g_version;                                         // level 1, every map
std::vector<std::pair<std::string, RuleValues>> g_version_champ;  // level 0
unsigned g_gen = 1;
// levels 1 (the version for this map, then for every map) and 3 + 4 (the map, the game), built once per map / version
struct Levels {
    unsigned gen = 0;
    const MapDef* map = nullptr;
    RuleValues upper, lower;
};
const Levels& levels() {
    static Levels c;
    const MapDef* m = &cur_map();
    if (c.gen != g_gen || c.map != m) {
        c.gen = g_gen, c.map = m;
        const MapRules vm = version_map_rules();
        for (std::size_t k = 0; k < std::size_t(RuleKey::Count); ++k) {
            c.upper.v[k] = vm.values.v[k] != kRuleUnset ? vm.values.v[k] : g_version.v[k];
            c.lower.v[k] = m->rules.values.v[k] != kRuleUnset ? m->rules.values.v[k] : kRules[k].def;
        }
    }
    return c;
}
}  // namespace

bool set_rule_value(RuleValues& r, std::string_view key, std::string_view value) {
    for (std::size_t k = 0; k < std::size(kRules); ++k)
        if (key == kRules[k].key) {
            if (value.empty() || value == "-") {
                r.v[k] = kRuleUnset;
                return true;
            }
            const std::optional<NumExpr> e = parse_num_expr(value);  // relative = to the game's value (+25 = 25 % points more)
            if (!e) return false;
            r.v[k] = std::int32_t(std::clamp<std::int64_t>(apply_num_expr(*e, kRules[k].def, 100), kRules[k].lo, kRules[k].hi));
            return true;
        }
    return false;
}

std::vector<std::pair<std::string, std::string>> rule_value_lines(const RuleValues& r) {
    std::vector<std::pair<std::string, std::string>> out;
    for (std::size_t k = 0; k < std::size(kRules); ++k)
        if (r.v[k] != kRuleUnset) out.push_back({kRules[k].key, std::format("{:g}", r.v[k] / 100.0)});
    return out;
}

void set_version_rule_values(RuleValues all, std::vector<std::pair<std::string, RuleValues>> per_champion) {
    g_version = all, g_version_champ = std::move(per_champion);
    rules_changed();
}

void rules_changed() { ++g_gen; }

std::int32_t rule_value(RuleKey k, int champ) {
    const Levels& l = levels();
    const auto roster = champions();
    if (champ < 0 || champ >= int(roster.size())) return l.upper[k] != kRuleUnset ? l.upper[k] : l.lower[k];
    const ChampionDef& c = roster[std::size_t(champ)];
    for (const auto& [name, r] : g_version_champ)
        if (name == c.name && r[k] != kRuleUnset) return r[k];
    if (l.upper[k] != kRuleUnset) return l.upper[k];
    if (c.rules[k] != kRuleUnset) return c.rules[k];
    return l.lower[k];
}

}  // namespace em
