// [U-590] Rule values and their priority, [U-591] allow lists (see game_rules.hpp, ENGINE-EXTRAS [X-290]).
#include "game/match/game_rules.hpp"

#include <algorithm>
#include <format>

#include "core/numbers.hpp"
#include "game/content.hpp"
#include "game/match/dota_rules.hpp"
#include "game/match/maps.hpp"

namespace em {

namespace {
RuleValues g_version;                                         // level 1, every map
std::vector<std::pair<std::string, RuleValues>> g_version_champ;  // level 0
AllowList g_version_allow;                                    // [U-591]
AllowList g_match_allow;                                      // [U-591] the lobby's rule set (lowest: the map and version may still say no)
unsigned g_gen = 1;
// levels 1 (the version for this map, then for every map) and 3 + 4 (the map, the game), built once per map / version
struct Levels {
    unsigned gen = 0;
    const MapDef* map = nullptr;
    RuleValues upper, lower;
    Allowed allowed;  // [U-591]
};
const Levels& levels() {
    static Levels c;
    const MapDef* m = &cur_map();
    if (c.gen != g_gen || c.map != m) {
        c.gen = g_gen, c.map = m;
        const MapRules vm = version_map_rules();
        const MapRules& pm = preset_rules();  // [U-691] [sec-modes] the lobby's mode preset: over the map, under the version
        for (std::size_t k = 0; k < std::size_t(RuleKey::Count); ++k)
            c.upper.v[k] = vm.values.v[k] != kRuleUnset ? vm.values.v[k] : g_version.v[k];
        // [sec-dota] [U-693] the Dota-like era (the version, else the preset, else the map): the game's defaults of the dota.* keys are that patch's
        const std::size_t ek = std::size_t(RuleKey::DotaEra);
        const std::int32_t era = (c.upper.v[ek] != kRuleUnset ? c.upper.v[ek] : pm.values.v[ek] != kRuleUnset ? pm.values.v[ek]
                                  : m->rules.values.v[ek] != kRuleUnset ? m->rules.values.v[ek] : 0) / 100;
        for (std::size_t k = 0; k < std::size_t(RuleKey::Count); ++k)
            c.lower.v[k] = pm.values.v[k] != kRuleUnset ? pm.values.v[k] : m->rules.values.v[k] != kRuleUnset ? m->rules.values.v[k] : era_default(RuleKey(k), era);
        // [U-591] the lobby's rule set, the map, [sec-modes] the mode preset and the blocks the lobby switched, the version, the version for the map
        const AllowList* lv[] = {&g_match_allow, &m->rules.allow, &pm.allow, &lobby_block_allow(), &g_version_allow, &vm.allow};
        c.allowed = resolve_allowed(lv);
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
unsigned rules_gen() { return g_gen; }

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

// ---- [U-591] allow lists

std::uint8_t stat_sections(StatKey k) {
    switch (k) {
        case StatKey::Omnivamp: case StatKey::ChampionVamp:
        case StatKey::OnHitMaxHp: case StatKey::AbilityPower: case StatKey::MagicPen:
        case StatKey::MagicPenPct: case StatKey::SkillPower: case StatKey::MagicPower: case StatKey::SelfHeal: case StatKey::HealShieldPower:
        case StatKey::BuffPower: case StatKey::RegenCutOnHit: case StatKey::ShieldBreak: case StatKey::ShieldBreakOnHit:
        case StatKey::DamageDealt: case StatKey::PhysicalVamp: case StatKey::MagicVamp: case StatKey::TrueVamp: case StatKey::OnHitSkills:  // [U-614]
            return kSecLeague;
        // [U-656] Dota 2 has them too (lifesteal, crits, spell lifesteal, on-hit damage, healing cut, chain lightning, echo strikes)
        case StatKey::Lifesteal: case StatKey::CritChance: case StatKey::CritDamage: case StatKey::Spellvamp: case StatKey::OnHitDamage:
        case StatKey::GrievousOnHit: case StatKey::ChainDamage: case StatKey::DoubleHit:
            return kSecLeague | kSecDota;
        case StatKey::Strength: case StatKey::Agility: case StatKey::Intelligence: case StatKey::ManaRegen: case StatKey::MagicResist:
        case StatKey::BashChance: case StatKey::BashMs: case StatKey::BashDamage: case StatKey::DamageBlock: case StatKey::BlockChance:
        case StatKey::TrueStrike: case StatKey::ManaBreak: case StatKey::HealAmp: case StatKey::Mana:  // ([U-656] Mana)
            return kSecDota;
        case StatKey::AutoEvasion: return kSecDota | kSecMargonem;  // Dota's evasion is the autoattack evasion
        case StatKey::SkillCritChance: case StatKey::SkillCritDamage: return kSecSmite;
        case StatKey::AdaptiveResource: case StatKey::AdaptiveDamage: case StatKey::AdaptiveSpeed: case StatKey::AdaptivePen:  // [fin-sections] [U-317]
        case StatKey::AdaptiveLethality: case StatKey::UltimateHaste: case StatKey::BasicHaste: case StatKey::PhysicalPen:
        case StatKey::PhysicalLethality: return kSecCore;
        case StatKey::ElementalStrength: return kSecCore;  // [fin-bending] [U-314] (after SkillEvasion in the list, but core)
        default: return k == StatKey::Evasion || k >= StatKey::SkillEvasion ? kSecMargonem : kSecCore;
    }
}
std::uint8_t thing_sections(int t) { return t < int(StatKey::Count) ? stat_sections(StatKey(t)) : kMechs[std::size_t(t - int(StatKey::Count))].sections; }
std::string thing_key(int t) { return t < int(StatKey::Count) ? kStatKeyNames[t] : kMechs[std::size_t(t - int(StatKey::Count))].key; }

bool set_allow(AllowList& a, std::string_view name, std::string_view value) {
    std::int8_t v = -1;
    if (value == "1") v = 1;
    else if (value == "0") v = 0;
    else if (!value.empty() && value != "-") return false;
    for (std::size_t i = 0; i < std::size(kSectionKeys); ++i)
        if (name == kSectionKeys[i]) return a.section[i] = v, true;
    for (int t = 0; t < kAllowThings; ++t)
        if (name == thing_key(t)) return a.thing[std::size_t(t)] = v, true;
    return false;
}

std::vector<std::pair<std::string, std::string>> allow_lines(const AllowList& a) {
    std::vector<std::pair<std::string, std::string>> out;
    for (std::size_t i = 0; i < a.section.size(); ++i)
        if (a.section[i] >= 0) out.push_back({kSectionKeys[i], std::to_string(a.section[i])});
    for (int t = 0; t < kAllowThings; ++t)
        if (a.thing[std::size_t(t)] >= 0) out.push_back({thing_key(t), std::to_string(a.thing[std::size_t(t)])});
    return out;
}

void set_match_ruleset(std::uint8_t ruleset) {  // [U-591] LoL-like switches the League section on, Dota-like the Dota one ([U-614] Smite-like the Smite one)
    AllowList a;
    if (ruleset == 1) a.section[std::size_t(Section::League)] = 1;
    if (ruleset == 2) a.section[std::size_t(Section::Dota)] = 1;
    if (ruleset == 3) a.section[std::size_t(Section::Smite)] = 1;  // [U-614]
    if (a == g_match_allow) return;
    g_match_allow = a;
    rules_changed();
}

void set_version_allow(AllowList a) {
    g_version_allow = a;
    rules_changed();
}

Allowed resolve_allowed(std::span<const AllowList* const> levels) {
    std::array<bool, std::size_t(Section::Count)> sec{true, false, false, false, false};  // the game: only the base game
    std::array<std::int8_t, std::size_t(kAllowThings)> thing{};
    thing.fill(-1);
    for (const AllowList* l : levels) {
        for (std::size_t i = 0; i < sec.size(); ++i)
            if (l->section[i] >= 0) {  // a section set here: what lower levels set inside it is gone
                sec[i] = l->section[i] == 1;
                for (int t = 0; t < kAllowThings; ++t)
                    if (thing_sections(t) & (1 << i)) thing[std::size_t(t)] = -1;
            }
        for (int t = 0; t < kAllowThings; ++t)
            if (l->thing[std::size_t(t)] >= 0) thing[std::size_t(t)] = l->thing[std::size_t(t)];
    }
    Allowed a;
    a.section = sec;
    for (int t = 0; t < kAllowThings; ++t) {
        bool on = false;
        for (std::size_t i = 0; i < sec.size(); ++i) on |= sec[i] && (thing_sections(t) & (1 << i));
        a.on[std::size_t(t)] = thing[std::size_t(t)] >= 0 ? thing[std::size_t(t)] == 1 : on;
    }
    return a;
}

const Allowed& allowed() { return levels().allowed; }
Mech mode_mech(MB b) { return Mech(int(Mech::ModeEconomy) + int(b)); }  // [sec-modes]
bool mode_on(MB b) { return allows(mode_mech(b)); }

std::uint16_t allowed_features() {
    std::uint16_t f = 0;
    for (int i = 0; i <= int(Mech::Glyph) - int(Mech::Buyback); ++i)
        if (allows(Mech(int(Mech::Buyback) + i))) f |= std::uint16_t(1u << i);
    return f;
}

}  // namespace em
