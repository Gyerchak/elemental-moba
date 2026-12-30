// [U-590] Rule values and their priority, [U-591] allow lists (see game_rules.hpp, ENGINE-EXTRAS [X-290]).
#include "game/match/game_rules.hpp"

#include <algorithm>
#include <format>

#include "core/numbers.hpp"
#include "game/content.hpp"
#include "game/match/dota_rules.hpp"
#include "game/match/maps.hpp"
#include "game/match/pipeline.hpp"  // [U-698]
#include "game/match/setup_parts.hpp"  // [U-742]
#include "game/versions.hpp"        // [U-698] version_context_changed

namespace em {

namespace {
RuleValues g_version;                                         // level 1, every map
std::vector<std::pair<std::string, RuleValues>> g_version_champ;  // level 0
AllowList g_version_allow;                                    // [U-591]
AllowList g_match_allow;                                      // [U-591] the lobby's rule set ([U-698] level Rules)
std::uint8_t g_ruleset = 0;                                   // [U-698] … as a number (patches: when.systems)
unsigned g_gen = 1;
// [U-698] every level of the pipeline (pipeline.hpp), built once per map / version / mode / rules / patches change. Rule values: the
// highest level that sets one wins (rule_value adds the champion's own value and the champion-only levels between them)
struct Levels {
    unsigned gen = 0;
    const MapDef* map = nullptr;
    RuleValues patch, rules, mode, vmap, vall, map_level;
    std::int32_t era = 0;  // [sec-dota] the Dota-like era: its patch's defaults of the dota.* keys
    Allowed allowed;  // [U-591]
};
const Levels& levels() {
    static Levels c;
    const MapDef* m = &cur_map();
    if (c.gen != g_gen || c.map != m) {
        c.gen = g_gen, c.map = m;
        const MapRules vm = version_map_rules();
        const MapRules& pm = preset_rules();  // [U-691] [sec-modes] the lobby's mode preset
        c.patch = patch_rules().values, c.rules = server_rule_level().values, c.mode = pm.values, c.vmap = vm.values, c.vall = g_version;
        c.map_level = m->rules.values;
        // [sec-dota] [U-693] the Dota-like era (the highest level that sets it): the game's defaults of the dota.* keys are that patch's
        const std::size_t ek = std::size_t(RuleKey::DotaEra);
        c.era = 0;
        for (const RuleValues* r : {&c.patch, &c.rules, &c.mode, &c.vmap, &c.vall, &c.map_level})
            if (r->v[ek] != kRuleUnset) {
                c.era = r->v[ek] / 100;
                break;
            }
        // [U-591][U-698] lowest first: the map, the version (every map, this map), the mode preset, the rules (the lobby's rule set,
        // the blocks the owner switched, the server's lines), the active patches ([U-742] under them all: the setup parts' versions)
        // [U-784] Selecting the same system as a preset already selected must
        // preserve its per-mechanic exclusions (e.g. no snowballs in 3v3).
        auto lobby = g_match_allow;
        for (std::size_t i = 0; i < lobby.section.size(); ++i)
            if (lobby.section[i] == 1 && pm.allow.section[i] == 1) lobby.section[i] = -1;
        const AllowList* lv[] = {&part_allow_level(), &m->rules.allow, &g_version_allow, &vm.allow, &pm.allow, &lobby, &lobby_block_allow(),
                                 &server_rule_level().allow, &patch_rules().allow};
        c.allowed = resolve_allowed(lv);
        if (league_combat()) {
            // The combat profile selects statistics and action rules. A
            // broad League toggle must not opt in to every special mode.
            // Retain explicit per-block settings, even when a later lobby
            // level repeats the same section selection. A section disabled
            // higher up clears its lower settings in the usual way.
            for (int b = int(MB::Capture); b < int(MB::Count); ++b) {
                const auto t = std::size_t(StatKey::Count) + std::size_t(mode_mech(MB(b)));
                bool enabled = false;
                for (const auto* l : lv) {
                    if (l->section[std::size_t(Section::League)] == 0) enabled = false;
                    if (l->thing[t] >= 0) enabled = l->thing[t] == 1;
                }
                c.allowed.on.set(t, enabled);
            }
            // Health, attack and armour are shared Core fields. The two
            // resource modifiers were originally assigned to the Dota section.
            for (std::size_t i = 0; i < std::size_t(StatKey::Count); ++i) {
                if (!league_stat(StatKey(i))) c.allowed.on.reset(i);
                else if (StatKey(i) == StatKey::Mana || StatKey(i) == StatKey::ManaRegen || StatKey(i) == StatKey::AutoEvasion) {
                    bool enabled = true;
                    for (const auto* l : lv) if (l->thing[i] >= 0) enabled = l->thing[i] != 0;
                    c.allowed.on.set(i, enabled);
                }
            }
            for (const auto s : {Section::Dota, Section::Smite, Section::Margonem})
                c.allowed.section[std::size_t(s)] = false;
            for (std::size_t i = 0; i < std::size_t(Mech::Count); ++i)
                if (!(kMechs[i].sections & (kSecCore | kSecLeague)) || Mech(i) == Mech::Combos ||
                    Mech(i) == Mech::Talents || Mech(i) == Mech::FountainGuardian || Mech(i) == Mech::MoonPhases)
                    c.allowed.on.reset(std::size_t(StatKey::Count) + i);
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
unsigned rules_gen() { return g_gen; }

std::int32_t rule_value(RuleKey k, int champ) {  // [U-698] the pipeline's order, highest first
    const Levels& l = levels();
    const auto roster = champions();
    const bool one = champ >= 0 && champ < int(roster.size());
    if (one)
        if (const MapRules* pc = patch_rules_for(champ); pc && pc->values[k] != kRuleUnset) return pc->values[k];  // a patch for this champion
    for (const RuleValues* r : {&l.patch, &l.rules, &l.mode})
        if ((*r)[k] != kRuleUnset) return (*r)[k];
    if (one)
        for (const auto& [name, r] : g_version_champ)
            if (name == roster[std::size_t(champ)].name && r[k] != kRuleUnset) return r[k];  // the version for this champion
    for (const RuleValues* r : {&l.vmap, &l.vall})
        if ((*r)[k] != kRuleUnset) return (*r)[k];
    if (one && roster[std::size_t(champ)].rules[k] != kRuleUnset) return roster[std::size_t(champ)].rules[k];  // the champion's own
    if (l.map_level[k] != kRuleUnset) return l.map_level[k];
    if (const std::int32_t p = part_rule_default(k); p != kRuleUnset) return p;  // [U-742] the setup parts' versions (under every level)
    return era_default(k, l.era);
}

// [U-698] the version's own lines of the rule values and allow lists (every map), and for one champion (the trace)
std::vector<std::pair<std::string, std::string>> version_level_lines(int champ) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& [k, v] : rule_value_lines(g_version)) out.push_back({"rule." + k, v});
    for (const auto& [k, v] : allow_lines(g_version_allow)) out.push_back({"allow." + k, v});
    for (auto& kv : version_override_lines()) out.push_back(std::move(kv));
    if (champ >= 0 && champ < int(champions().size()))
        for (const auto& [name, r] : g_version_champ)
            if (name == champions()[std::size_t(champ)].name)
                for (const auto& [k, v] : rule_value_lines(r)) out.push_back({"rule." + k, v + " (" + name + ")"});
    return out;
}
const AllowList& match_allow_level() { return g_match_allow; }
std::uint8_t match_ruleset() { return g_ruleset; }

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
        case StatKey::ResistWater: case StatKey::ResistEarth: case StatKey::ResistFire: case StatKey::ResistAir: return kSecCore;  // [avl-b6] [U-719]
        case StatKey::PostMitigationPct: case StatKey::PostMitigationTakenPct: case StatKey::PostMitigationBlock: return kSecCore;  // [U-764]
        default: return k == StatKey::Evasion || k >= StatKey::SkillEvasion ? kSecMargonem : kSecCore;
    }
}
std::uint8_t rule_sections(RuleKey k) {  // [U-730] by the blocks of RuleKey
    const auto in = [k](RuleKey a, RuleKey b) { return k >= a && k <= b; };
    if (in(RuleKey::DotaEra, RuleKey::DotaCasterVisionRange) || in(RuleKey::DotaFountainDamage, RuleKey::DotaFountainAuraR) || k == RuleKey::DotaSwingHold ||
        in(RuleKey::DotaStandardEvery, RuleKey::DotaMintGpm))  // ([U-765])
        return kSecDota;
    if (k == RuleKey::SkillCritDamage || k == RuleKey::HardCcImmunityMs || in(RuleKey::LegacyEra, RuleKey::AspectPicks) ||
        in(RuleKey::SmiteFountainPct, RuleKey::SmiteFountainManaPct) || k == RuleKey::SmiteSwingHold)
        return kSecSmite;
    if (in(RuleKey::WardEra, RuleKey::LolJungleItemEra) || in(RuleKey::LolFountainDamage, RuleKey::LolFountainManaPct)) return kSecLeague;
    return kSecCore;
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
    if (a == g_match_allow && ruleset == g_ruleset) return;
    g_match_allow = a, g_ruleset = ruleset;  // ([U-698] the number too: the stat systems and patches ask for it)
    rules_changed();
    version_context_changed();  // [U-698] patches may ask for the systems (when.systems)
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

bool league_stat(StatKey k) {
    using enum StatKey;
    switch (k) {
        case Health: case Attack: case Defence: case ElementalDefence: case AttackSpeed: case MoveSpeed: case MoveSpeedPct:
        case Tenacity: case Lifesteal: case Omnivamp: case ChampionVamp: case AutoEvasion: case CritChance: case CritDamage: case Spellvamp:
        case OnHitDamage: case OnHitMaxHp: case AbilityPower: case MagicPen: case MagicPenPct:
        case HpRegen: case ManaRegen: case Mana: case HpRegenBasePct: case Haste: case UltimateHaste: case BasicHaste:
        case HealShieldPower: case SelfHeal: case GrievousOnHit: case SlowResist:
        case PhysicalPen: case PhysicalLethality: case DamageDealt: case PhysicalVamp: case MagicVamp: case TrueVamp:
        case AdaptiveDamage: return true;
        default: return false;
    }
}

std::string_view combat_stat_name(StatKey k, std::string_view fallback) {
    if (!league_combat()) return fallback;
    switch (k) {
        case StatKey::Attack: return "Attack damage";
        case StatKey::Defence: return "Armor";
        case StatKey::ElementalDefence: return "Magic resistance";
        case StatKey::Haste: return "Ability haste";
        case StatKey::AbilityPower: return "Ability power";
        case StatKey::MagicPen: case StatKey::MagicPenPct: return "Magic penetration";
        case StatKey::PhysicalPen: return "Armor penetration";
        case StatKey::PhysicalLethality: return "Lethality";
        default: return fallback;
    }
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
