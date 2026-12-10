// [U-732] See talents.hpp.
#include "game/champions/talents.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <format>
#include <map>
#include <mutex>
#include <optional>
#include <utility>

#include "core/numbers.hpp"
#include "game/loadout/aspects.hpp"
#include "game/match/game_rules.hpp"

namespace em {

int talent_level(int tier, int champ) { return rule_value(RuleKey::TalentLevel, champ) / 100 + tier * (rule_value(RuleKey::TalentStep, champ) / 100); }
int talent_late_level(int champ) { return rule_value(RuleKey::TalentLateLevel, champ) / 100; }
int talent_cost(int champ) { return rule_value(RuleKey::TalentPoints, champ) / 100; }

std::string talent_refusal(const std::array<std::uint8_t, kTalentTiers>& picked, int level, int points, int tier, int side, int champ) {
    if (tier < 0 || tier >= kTalentTiers || side < 0 || side > 1) return "no such talent";
    const std::uint8_t have = picked[std::size_t(tier)];
    if (have & (1u << side)) return "you have that talent already";
    if (const int lv = talent_level(tier, champ); level < lv) return std::format("talent at level {}", lv);
    if (have) {  // the other side of a picked tier: only late, one more each level from the late level (Dota's 27-30)
        const int late = talent_late_level(champ);
        if (late <= 0) return "one talent per tier";
        const int both = int(std::ranges::count(picked, std::uint8_t(3)));
        if (level < late + both) return std::format("the other talent of a tier: one more each level from level {}", late);
    }
    if (points < talent_cost(champ)) return "no skill point to spend";
    return {};
}

int talent_slot(const TalentDef& t) {
    if (t.change.empty()) return -1;
    AspectDef a{};
    a.change = t.change;
    return aspect_slot(a);
}

std::string talent_problem(const ChampionDef& c, const TalentDef& t) {
    if (t.change.empty()) return {};
    AspectDef a{};
    a.change = t.change;
    for (const std::string& l : aspect_lines(a)) {
        const auto eq = l.find('=');
        if (eq == std::string::npos) return std::format("'{}' has no '='", l);
        std::string_view field = std::string_view(l).substr(std::min<std::size_t>(2, eq), eq - std::min<std::size_t>(2, eq));
        while (!field.empty() && field.back() == ' ') field.remove_suffix(1);
        if (field == "name") return "a talent keeps the skill's name";
    }
    const int slot = aspect_slot(a);
    if (slot < 0) return "every line changes the same skill: p. w. e. r. t. or y. (e.g. w.dmg = +20%; w.cd_ms = -1000)";
    if (slot == int(Slot::Q) || slot >= int(Slot::F)) return "Q, F and G never change: they come from the loadout";
    const SkillDef& base = *champion_skill(c, slot);
    if (base.kind == SkillKind::None) return "that key has no skill";
    std::string err;
    const std::string_view one[] = {t.change};
    const SkillDef changed = aspect_applied(c, slot, 0, &err, nullptr, one);
    if (!err.empty()) return err;
    if (std::memcmp(&changed, &base, sizeof(SkillDef)) == 0) return "it changes nothing";
    return {};
}

// ---------------------------------------------------------------- the default generator (Claude ideas, after Dota's pattern: the
// first tiers mostly stats, the last ones change skills: damage, cooldown, area / crowd control, the ultimate, a switch on a skill)
namespace {
constexpr std::string_view kSlotKeys = "pqwertyfg";

TalentDef stat_talent(StatKey k, std::int32_t v, bool pct = false) {
    TalentDef t;
    t.stat = {k, v, 0, pct};
    return t;
}
std::int64_t power(const SkillDef& s) { return std::int64_t(s.dmg) + 2 * std::int64_t(s.dmg_rank); }
bool usable(const SkillDef& s) { return s.kind != SkillKind::None && s.kind != SkillKind::Passive; }

struct Gen {
    const ChampionDef& c;
    std::array<int, 4> basic{};  // the slots of its basic skills W E R T (not ultimates), −1 = none
    int ult = -1;                // its first ultimate (R T Y)
    std::vector<int> used;       // slots a talent of this tree already changes (each change on another skill where it can)

    explicit Gen(const ChampionDef& ch) : c(ch) {
        basic.fill(-1);
        int n = 0;
        for (const Slot s : {Slot::W, Slot::E, Slot::R, Slot::T}) {
            const SkillDef& d = *champion_skill(c, int(s));
            if (usable(d) && !d.ultimate) basic[std::size_t(n++)] = int(s);
        }
        for (const Slot s : {Slot::Y, Slot::R, Slot::T})
            if (const SkillDef& d = *champion_skill(c, int(s)); ult < 0 && usable(d) && d.ultimate) ult = int(s);
    }
    const SkillDef& sk(int slot) const { return *champion_skill(c, slot); }
    // the basic skill that scores best (fresh ones first: a skill no talent of this tree changes yet), −1 = none
    template <class F>
    int best_basic(F score) const {
        int best = -1;
        std::int64_t top = 0;
        for (const bool fresh : {true, false}) {
            for (const int s : basic)
                if (s >= 0 && (!fresh || std::ranges::find(used, s) == used.end()))
                    if (const std::int64_t v = score(sk(s)); v > top) top = v, best = s;
            if (best >= 0) return best;
        }
        return best;
    }
    // a skill change, when it is valid and changes something (else an empty talent: the caller falls back to a stat)
    TalentDef change(int slot, std::string lines) {
        if (slot < 0) return {};
        std::string text;
        for (std::string_view rest = lines; !rest.empty();) {  // every line on this skill: "dmg = +20%; cd_ms = -10%" → "w.dmg = …; w.cd_ms = …"
            const auto semi = rest.find(';');
            std::string_view l = rest.substr(0, semi);
            while (!l.empty() && l.front() == ' ') l.remove_prefix(1);
            if (!l.empty()) text += std::format("{}{}.{}", text.empty() ? "" : "; ", kSlotKeys[std::size_t(slot)], l);
            rest = semi == std::string_view::npos ? std::string_view{} : rest.substr(semi + 1);
        }
        TalentDef t;
        t.change = keep_text(text);
        if (!talent_problem(c, t).empty()) return {};
        used.push_back(slot);
        return t;
    }
};
}  // namespace

TalentDef default_talent(const ChampionDef& c, int tier, int side) {
    // (the whole tree is made in its order: the later tiers look for skills the earlier ones did not change)
    return talent_tree_of(c)[std::size_t(std::clamp(tier, 0, kTalentTiers - 1))][std::size_t(side & 1)];
}

TalentTree talent_tree_of(const ChampionDef& c) {
    TalentTree out = c.talents;
    if (std::ranges::all_of(out, [](const auto& tier) { return !tier[0].empty() && !tier[1].empty(); })) return out;
    Gen g(c);
    for (const auto& tier : c.talents)  // its own skill changes count as used
        for (const TalentDef& t : tier)
            if (const int s = talent_slot(t); s >= 0) g.used.push_back(s);
    const Role role = c.role;
    const bool hold = role == Role::Tank || role == Role::Support, carry = role == Role::Marksman || role == Role::Assassin || role == Role::Mage;
    const StatKey pw = c.mage ? StatKey::ElementalPower : StatKey::Attack;  // its damage stat ([U-110] non-mages scale with attack)
    const std::int32_t pw1 = c.mage ? 3'000 : 2'000, pw_small = c.mage ? 2'500 : 1'500;
    TalentTree made{};
    // ---- tier 1 (level 10): two stats of its class
    switch (role) {
        case Role::Mage: made[0] = {stat_talent(pw, pw1), stat_talent(StatKey::Haste, 1'500)}; break;
        case Role::Marksman: made[0] = {stat_talent(pw, pw1), stat_talent(StatKey::AttackSpeed, 2'500)}; break;
        case Role::Assassin: made[0] = {stat_talent(pw, pw1), stat_talent(StatKey::MoveSpeed, 2'500)}; break;
        case Role::Fighter: made[0] = {stat_talent(pw, pw_small), stat_talent(StatKey::Health, 22'500)}; break;
        case Role::Tank: made[0] = {stat_talent(StatKey::Health, 27'500), stat_talent(StatKey::Defence, 1'500)}; break;
        case Role::Support: made[0] = {stat_talent(StatKey::Haste, 1'500), stat_talent(StatKey::Health, 20'000)}; break;
    }
    // ---- tier 2 (level 15): a stat, or more damage (heal, shield) of its strongest basic skill
    made[1][0] = role == Role::Mage || role == Role::Assassin ? stat_talent(StatKey::SkillAmp, 800)
                 : role == Role::Tank                         ? stat_talent(StatKey::ElementalDefence, 1'500)
                 : role == Role::Fighter                      ? stat_talent(StatKey::Tenacity, 1'500)
                                                              : stat_talent(StatKey::MoveSpeed, 2'000);
    made[1][1] = g.change(g.best_basic(power), "dmg = +20%");
    if (made[1][1].empty()) made[1][1] = stat_talent(StatKey::Haste, 1'000);
    // ---- tier 3 (level 20): a shorter cooldown of one skill, a bigger area / longer crowd control of another
    made[2][0] = g.change(g.best_basic([](const SkillDef& s) { return s.cd_ms >= 2'000 ? std::int64_t(s.cd_ms) : 0; }), "cd_ms = -20%");
    const auto cc_talent = [&] { return g.change(g.best_basic([](const SkillDef& s) { return s.cc != StatusKind::Count && s.cc_ms > 0 ? std::int64_t(s.cc_ms) : 0; }), "cc_ms = +40%"); };
    const auto area_talent = [&] {
        const int s = g.best_basic([](const SkillDef& d) { return std::int64_t(d.radius > 0 || d.width > 0 || d.range > 0); });
        if (s < 0) return TalentDef{};
        const SkillDef& d = g.sk(s);
        return g.change(s, d.radius > 0 ? "radius = +20%" : d.width > 0 ? "width = +25%" : "range = +15%");
    };
    made[2][1] = hold || role == Role::Fighter ? cc_talent() : area_talent();
    if (made[2][1].empty()) made[2][1] = hold || role == Role::Fighter ? area_talent() : cc_talent();
    if (made[2][0].empty()) made[2][0] = stat_talent(StatKey::Haste, 2'000);
    if (made[2][1].empty()) made[2][1] = hold ? stat_talent(StatKey::Health, 1'000, true) : stat_talent(StatKey::SkillAmp, 1'000);
    // ---- tier 4 (level 25): the ultimate (more damage, else a shorter cooldown) and a switch on a skill: it pierces, a second charge,
    // or it stuns
    if (g.ult >= 0) made[3][0] = g.change(g.ult, power(g.sk(g.ult)) > 0 ? "dmg = +25%" : "cd_ms = -25%");
    if (made[3][0].empty()) made[3][0] = g.change(g.best_basic(power), "dmg = +30%");
    const auto pierce = [&] { return g.change(g.best_basic([](const SkillDef& s) { return std::int64_t(s.kind == SkillKind::Bolt && !s.pierce) * (1 + power(s)); }), "pierce = 1"); };
    const auto charge = [&] {
        const int s = g.best_basic([](const SkillDef& d) { return d.charges == 0 && d.cd_ms >= 4'000 ? std::int64_t(d.cd_ms) : 0; });
        return s < 0 ? TalentDef{} : g.change(s, std::format("charges = 2; charge_ms = {}", g.sk(s).cd_ms));
    };
    const auto stun = [&] { return g.change(g.best_basic([](const SkillDef& s) { return s.cc == StatusKind::Count && s.cc2 == StatusKind::Count ? power(s) : 0; }), "cc = Stun; cc_ms = 500"); };
    for (const auto& f : carry ? std::array{+0, 1, 2} : hold ? std::array{2, 1, 0} : std::array{1, 2, 0}) {  // (0 pierce, 1 a charge, 2 a stun)
        if (!made[3][1].empty()) break;
        made[3][1] = f == 0 ? pierce() : f == 1 ? charge() : stun();
    }
    if (made[3][0].empty()) made[3][0] = stat_talent(StatKey::SkillAmp, 1'200);
    if (made[3][1].empty()) made[3][1] = stat_talent(StatKey::Health, 1'000, true);
    for (std::size_t t = 0; t < out.size(); ++t)
        for (std::size_t s = 0; s < 2; ++s)
            if (out[t][s].empty()) out[t][s] = made[t][s];
    return out;
}

const TalentTree& talent_tree(int champ) {
    static const TalentTree none{};
    if (champ < 0 || champ >= int(champions().size())) return none;
    // (a deque never moves what it holds: the references stay valid for good; changed champions make new ones)
    static std::deque<TalentTree> store;
    static std::map<std::pair<unsigned, int>, const TalentTree*> made;
    static std::mutex mu;
    const std::scoped_lock lock(mu);
    const auto key = std::pair{aspects_gen(), champ};
    if (const auto it = made.find(key); it != made.end()) return *it->second;
    return *(made[key] = &store.emplace_back(talent_tree_of(champions()[std::size_t(champ)])));
}

// ---------------------------------------------------------------- bots: what fits the class (damage, cooldowns, crowd control, size,
// staying alive), as bot_aspects weighs aspects
int bot_talent_side(int champ, int tier) {
    if (champ < 0 || champ >= int(champions().size()) || tier < 0 || tier >= kTalentTiers) return 0;
    const ChampionDef& c = champions()[std::size_t(champ)];
    struct W { int dmg, cd, cc, size, tough, speed; };
    W w{2, 2, 2, 1, 1, 1};
    switch (c.role) {
        case Role::Mage: w = {3, 2, 1, 2, 1, 1}; break;
        case Role::Marksman: w = {3, 1, 1, 1, 1, 2}; break;
        case Role::Assassin: w = {3, 2, 1, 1, 1, 2}; break;
        case Role::Fighter: w = {2, 2, 2, 1, 2, 1}; break;
        case Role::Tank: w = {1, 2, 3, 2, 3, 1}; break;
        case Role::Support: w = {1, 3, 3, 2, 2, 2}; break;
    }
    const auto score = [&](const TalentDef& t) {
        int s = 0;
        switch (t.stat.key) {
            case StatKey::Count: break;
            case StatKey::Attack: s += c.mage ? 1 : w.dmg * 2; break;
            case StatKey::ElementalPower: s += c.mage ? w.dmg * 2 : 1; break;
            case StatKey::SkillAmp: s += w.dmg * 2; break;
            case StatKey::AttackSpeed: s += c.role == Role::Marksman ? 6 : 1; break;
            case StatKey::Health: case StatKey::Defence: case StatKey::ElementalDefence: case StatKey::Tenacity: s += w.tough * 2; break;
            case StatKey::Haste: s += w.cd * 2; break;
            case StatKey::MoveSpeed: s += w.speed * 2; break;
            default: s += 2; break;
        }
        AspectDef a{};
        a.change = t.change;
        for (const std::string& l : aspect_lines(a)) {
            const std::string_view f = std::string_view(l).substr(std::min<std::size_t>(2, l.size()), l.find_first_of(" =", 2) - std::min<std::size_t>(2, l.size()));
            if (f == "dmg" || f == "pierce" || f == "dmg_rank") s += w.dmg * 2;
            else if (f == "cd_ms" || f == "charges") s += w.cd * 2;
            else if (f == "cc" || f == "cc_ms") s += w.cc * 2;
            else if (f == "radius" || f == "width" || f == "range") s += w.size * 2;
            else if (f != "charge_ms") s += 1;
        }
        return s;
    };
    const TalentTree& tree = talent_tree(champ);
    const int l = score(tree[std::size_t(tier)][0]), r = score(tree[std::size_t(tier)][1]);
    return l == r ? (champ + tier) % 2 : r > l;
}

std::string set_talent_key(TalentDef& t, std::string_view key, std::string_view value) {
    std::string_view v = value;
    while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.remove_prefix(1);
    while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.remove_suffix(1);
    if (key == "change") {
        if (v.size() > 600) return "a talent's change is at most 600 characters";
        t.change = v.empty() ? std::string_view{} : keep_text(v);
        return {};
    }
    if (key == "name") {
        if (v.size() > 40) return "a talent's name is at most 40 characters";
        t.name = v.empty() ? std::string_view{} : keep_text(v);
        return {};
    }
    int k = -1;
    for (int i = 0; i < int(StatKey::Count); ++i)
        if (key == kStatKeyNames[i]) k = i;
    if (k < 0) return std::format("unknown talent key '{}' (a stat name, change, name)", key);
    // flat: as written, in the stat's hundredths like learned.* (attack = 2000: +20); [U-482] "+10%" = 10 % more of that stat
    const bool pct = !v.empty() && v.back() == '%';
    const std::optional<NumExpr> e = parse_num_expr(pct ? v.substr(0, v.size() - 1) : v);
    if (!e) return std::format("'{}' is not a number", v);
    if (t.stat.key != StatKey(k) || t.stat.pct != pct) t.stat = {StatKey(k), 0, 0, pct};
    t.stat.base = pct ? std::int32_t(std::llround(std::clamp(e->v, -1'000.0, 1'000.0) * 100))
                      : std::int32_t(std::clamp<std::int64_t>(apply_num_expr(*e, t.stat.base, 1), -10'000'000, 10'000'000));
    return {};
}

}  // namespace em
