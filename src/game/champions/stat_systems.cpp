// [U-698] Stat systems: every champion's base stats in each system, the conversion, the mixing (see stat_systems.hpp).
#include "game/champions/stat_systems.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

#include "core/numbers.hpp"
#include "game/content.hpp"
#include "game/match/game_rules.hpp"
#include "game/match/pipeline.hpp"

namespace em {

namespace {
StatProfile own_profile(const ChampionDef& c) {  // our own numbers (the original)
    return {.hp = c.hp, .hp_lvl = c.hp_lvl, .attack = c.attack, .attack_lvl = c.attack_lvl, .ep_lvl = c.ep_lvl, .def = c.def, .def_lvl = c.def_lvl,
            .edef = c.edef, .edef_lvl = c.edef_lvl, .as = c.as, .as_lvl = c.as_lvl, .ms = c.ms, .attack_range = c.attack_range, .attr = c.attr,
            .str = c.str, .agi = c.agi, .intel = c.intel, .str_lvl = c.str_lvl, .agi_lvl = c.agi_lvl, .int_lvl = c.int_lvl, .turn = kCoreTurnRate};
}
std::int32_t* field(StatProfile& p, PK k) {
    switch (k) {
        case PK::Hp: return &p.hp;
        case PK::HpLvl: return &p.hp_lvl;
        case PK::Attack: return &p.attack;
        case PK::AttackLvl: return &p.attack_lvl;
        case PK::EpLvl: return &p.ep_lvl;
        case PK::Def: return &p.def;
        case PK::DefLvl: return &p.def_lvl;
        case PK::Edef: return &p.edef;
        case PK::EdefLvl: return &p.edef_lvl;
        case PK::As: return &p.as;
        case PK::AsLvl: return &p.as_lvl;
        case PK::Ms: return &p.ms;
        case PK::Range: return &p.attack_range;
        case PK::Str: return &p.str;
        case PK::Agi: return &p.agi;
        case PK::Int: return &p.intel;
        case PK::StrLvl: return &p.str_lvl;
        case PK::AgiLvl: return &p.agi_lvl;
        case PK::IntLvl: return &p.int_lvl;
        case PK::TurnRate: return &p.turn;  // [U-715]
        case PK::Primary: case PK::Count: break;
    }
    return nullptr;
}
void put(StatProfile& p, PK k, std::int32_t v) {
    if (k == PK::Primary) p.attr = std::uint8_t(std::clamp(v, 0, 4));
    else if (std::int32_t* f = field(p, k)) *f = v;
}
std::int32_t scaled(std::int32_t v, std::int16_t pct) { return std::int32_t(std::int64_t(v) * pct / 100); }
// the conversion of one system (stat_systems.hpp): League-like and Smite-like by the rows' %; Dota-like by kDotaConversion
StatProfile converted(const ChampionDef& c, StatSystem s) {
    StatProfile p = own_profile(c);
    if (s == StatSystem::Core) return p;
    const std::size_t si = std::size_t(s);
    auto row = [&](StatType t, std::int32_t& base, std::int32_t* lvl) {
        base = scaled(base, kStatTypes[std::size_t(t)].base_pct[si]);
        if (lvl) *lvl = scaled(*lvl, kStatTypes[std::size_t(t)].level_pct[si]);
    };
    if (s != StatSystem::Dota) {
        row(StatType::Health, p.hp, &p.hp_lvl), row(StatType::Attack, p.attack, &p.attack_lvl), row(StatType::AttackSpeed, p.as, &p.as_lvl);
        row(StatType::Defence, p.def, &p.def_lvl), row(StatType::ElementalDefence, p.edef, &p.edef_lvl), row(StatType::MoveSpeed, p.ms, nullptr);
        row(StatType::AttackRange, p.attack_range, nullptr), row(StatType::Power, p.ep_lvl, nullptr);
        p.attr = 0, p.str = p.agi = p.intel = p.str_lvl = p.agi_lvl = p.int_lvl = 0;  // (no attributes outside the Dota-like system)
        p.turn = 0;  // [U-715] League-like and Smite-like: no turn rate (they face at once)
        return p;
    }
    p.turn = 60;  // [U-715] Dota-like: 0.6, the base of ~87 of the heroes (Liquipedia Turn Rate; research/hitbox-systems.md)
    // Dota-like: the primary attribute by the role (a champion's own written attributes stay), the level-1 totals kept
    const DotaConversion& d = kDotaConversion;
    if (c.attr == 0) {
        p.attr = c.avatar ? 4 : (c.role == Role::Tank || c.role == Role::Fighter) ? 1 : (c.role == Role::Marksman || c.role == Role::Assassin) ? 2 : 3;
        for (int a = 1; a <= 3; ++a) {
            const bool prim = a == p.attr;
            (a == 1 ? p.str : a == 2 ? p.agi : p.intel) = prim ? d.primary : d.other;
            (a == 1 ? p.str_lvl : a == 2 ? p.agi_lvl : p.int_lvl) = prim ? d.primary_lvl : d.other_lvl;
        }
    }
    return p;
}
// the totals of the attributes kept: the base numbers lose what the attributes give (dota_attributes adds it back)
void dota_split(StatProfile& p) {
    const DotaConversion& d = kDotaConversion;
    const std::int32_t prim = p.attr == 1 ? p.str : p.attr == 2 ? p.agi : p.attr == 3 ? p.intel : p.attr == 4 ? (p.str + p.agi + p.intel) * 70 / 100 : 0;
    const std::int32_t prim_lvl = p.attr == 1 ? p.str_lvl : p.attr == 2 ? p.agi_lvl : p.attr == 3 ? p.int_lvl
                                : p.attr == 4 ? (p.str_lvl + p.agi_lvl + p.int_lvl) * 70 / 100 : 0;
    p.hp = std::max(12'000, p.hp - p.str * d.hp_per_str), p.hp_lvl = std::max(0, p.hp_lvl - p.str_lvl * d.hp_per_str);  // (120: Dota's base)
    p.attack = std::max(1'000, p.attack - prim), p.attack_lvl = std::max(0, p.attack_lvl - prim_lvl);
    p.def = p.def - p.agi / d.armour_div, p.def_lvl = std::max(0, p.def_lvl - p.agi_lvl / d.armour_div);
    p.as_lvl = std::max(0, p.as_lvl - p.agi_lvl);
    p.ms = scaled(p.ms, kStatTypes[std::size_t(StatType::MoveSpeed)].base_pct[std::size_t(StatSystem::Dota)]);
}
void hand_written(const ChampionDef& c, StatSystem s, StatProfile& p) {  // kHandStats, then the .champ's own "<system>.<key>" lines
    for (const HandStat& h : kHandStats)
        if (h.champion == c.name && h.system == s)
            if (const int k = profile_key(h.key); k >= 0) put(p, PK(k), std::int32_t(std::llround(h.value * kProfileScale[std::size_t(k)])));
    const ProfileValues& own = c.sys_stats[std::size_t(s)];
    for (std::size_t k = 0; k < own.size(); ++k)
        if (own[k] != kProfileUnset) put(p, PK(k), own[k]);
}
}  // namespace

int profile_key(std::string_view key) {
    for (std::size_t i = 0; i < std::size(kProfileKeys); ++i)
        if (key == kProfileKeys[i]) return int(i);
    return -1;
}

std::int32_t profile_value(const StatProfile& p, PK k) {  // [U-730] (the champion maker shows a system's numbers)
    if (k == PK::Primary) return p.attr;
    StatProfile copy = p;
    const std::int32_t* f = field(copy, k);
    return f ? *f : 0;
}

StatProfile system_profile(const ChampionDef& c, StatSystem s) {
    StatProfile p = converted(c, s);
    if (s == StatSystem::Dota) {  // hand-written attributes first (they decide the split), then the split, then the other hand numbers
        StatProfile attrs = p;
        hand_written(c, s, attrs);
        p.attr = attrs.attr, p.str = attrs.str, p.agi = attrs.agi, p.intel = attrs.intel, p.str_lvl = attrs.str_lvl, p.agi_lvl = attrs.agi_lvl,
        p.int_lvl = attrs.int_lvl;
        // (a .champ that wrote its own attributes keeps its base numbers: they already add on top of them, as in every game)
        if (c.attr == 0) dota_split(p);
        else p.ms = scaled(p.ms, kStatTypes[std::size_t(StatType::MoveSpeed)].base_pct[std::size_t(StatSystem::Dota)]);
    }
    hand_written(c, s, p);  // the hand-written base numbers win over the conversion
    return p;
}

std::uint8_t active_stat_systems() {
    const Allowed& a = allowed();
    auto on = [&](StatSystem s) {
        switch (s) {
            case StatSystem::Core: return a.section[std::size_t(Section::Core)];
            case StatSystem::League: return a.section[std::size_t(Section::League)];
            case StatSystem::Dota: return a.section[std::size_t(Section::Dota)] && allows(StatKey::Strength);
            case StatSystem::Smite: return a.section[std::size_t(Section::Smite)];
            case StatSystem::Count: break;
        }
        return false;
    };
    std::uint8_t bits = 0;
    for (const std::string& w : game_key_list(GK::StatSystems)) {
        if (w == "auto") {
            const std::uint8_t rs = match_ruleset();
            const StatSystem s = ruleset_system(rs);
            if (on(s)) bits |= std::uint8_t(1u << int(s));
            continue;
        }
        for (int s = 0; s < int(StatSystem::Count); ++s)
            if (w == kStatSystemKeys[s] && on(StatSystem(s))) bits |= std::uint8_t(1u << s);
    }
    return bits ? bits : std::uint8_t(1);  // (nothing on: our own)
}

StatSystem ruleset_system(std::uint8_t rs) {
    return rs == 1 ? StatSystem::League : rs == 2 ? StatSystem::Dota : rs == 3 ? StatSystem::Smite : StatSystem::Core;
}
namespace {
StatSystem one_system(GK k) {  // [U-712][U-715]
    const std::string& w = game_key(k);
    for (int s = 0; s < int(StatSystem::Count); ++s)
        if (w == kStatSystemKeys[s]) return StatSystem(s);
    return ruleset_system(match_ruleset());  // "auto"
}
}  // namespace
StatSystem active_hitbox_system() { return one_system(GK::HitboxSystem); }
StatSystem active_turn_system() { return one_system(GK::TurnSystem); }

StatSystem stat_type_system(StatType t, std::uint8_t systems) {
    StatSystem best = StatSystem::Core;
    int lo = 256;
    for (int s = 0; s < int(StatSystem::Count); ++s)
        if (((systems >> s) & 1) && kStatTypes[std::size_t(t)].priority[std::size_t(s)] < lo)
            lo = kStatTypes[std::size_t(t)].priority[std::size_t(s)], best = StatSystem(s);
    return best;
}

StatProfile stat_profile(const ChampionDef& c) {
    const std::uint8_t sys = active_stat_systems();
    if (sys == 1) return own_profile(c);  // ours alone: the original numbers (the usual game)
    std::array<StatProfile, std::size_t(StatSystem::Count)> per{};
    for (int s = 0; s < int(StatSystem::Count); ++s)
        if ((sys >> s) & 1) per[std::size_t(s)] = system_profile(c, StatSystem(s));
    auto of = [&](StatType t) -> const StatProfile& { return per[std::size_t(stat_type_system(t, sys))]; };
    StatProfile out;
    out.hp = of(StatType::Health).hp, out.hp_lvl = of(StatType::Health).hp_lvl;
    out.attack = of(StatType::Attack).attack, out.attack_lvl = of(StatType::Attack).attack_lvl;
    out.as = of(StatType::AttackSpeed).as, out.as_lvl = of(StatType::AttackSpeed).as_lvl;
    out.def = of(StatType::Defence).def, out.def_lvl = of(StatType::Defence).def_lvl;
    out.edef = of(StatType::ElementalDefence).edef, out.edef_lvl = of(StatType::ElementalDefence).edef_lvl;
    out.ms = of(StatType::MoveSpeed).ms, out.attack_range = of(StatType::AttackRange).attack_range, out.ep_lvl = of(StatType::Power).ep_lvl;
    // the attributes go with the health (Dota-like health without its attributes would be far too low, both far too high)
    const StatProfile& at = stat_type_system(StatType::Health, sys) == StatSystem::Dota ? per[std::size_t(StatSystem::Dota)] : own_profile(c);
    out.attr = at.attr, out.str = at.str, out.agi = at.agi, out.intel = at.intel, out.str_lvl = at.str_lvl, out.agi_lvl = at.agi_lvl, out.int_lvl = at.int_lvl;
    return out;
}

bool set_profile_line(std::array<ProfileValues, 4>& own, std::string_view key, std::string_view value, std::string* error) {
    const std::size_t dot = key.find('.');
    if (dot == std::string_view::npos) return false;
    int sys = -1;
    for (int s = 0; s < int(StatSystem::Count); ++s)
        if (key.substr(0, dot) == kStatSystemKeys[s]) sys = s;
    const int k = profile_key(key.substr(dot + 1));
    if (sys < 0 || k < 0) return false;
    if (k == int(PK::Primary)) {  // a name or its number
        static constexpr std::string_view kAttrs[] = {"None", "Strength", "Agility", "Intelligence", "Universal"};
        for (std::size_t a = 0; a < std::size(kAttrs); ++a)
            if (value == kAttrs[a] || value == std::to_string(a)) return own[std::size_t(sys)][std::size_t(k)] = std::int32_t(a), true;
        if (error) *error = std::format("{} = None / Strength / Agility / Intelligence / Universal", key);
        return true;
    }
    const std::optional<NumExpr> e = parse_num_expr(value);
    if (!e || e->relative()) {
        if (error) *error = std::format("{}: write a plain number ('{}')", key, value);
        return true;
    }
    own[std::size_t(sys)][std::size_t(k)] = std::int32_t(std::llround(std::clamp(e->v, -1e6, 1e6) * kProfileScale[std::size_t(k)]));
    return true;
}

}  // namespace em
