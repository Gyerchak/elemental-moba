// [U-680] [fin-aspects] See aspects.hpp.
#include "game/match/dota_rules.hpp"
#include "game/match/pipeline.hpp"
#include "game/loadout/aspects.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <format>
#include <map>
#include <mutex>
#include <tuple>

#include "game/champions/custom.hpp"
#include "game/champions/talents.hpp"  // [U-732]

namespace em {

namespace {
constexpr std::string_view kKeys = "pqwertyfg";  // Slot numbers as the .champ writes them
std::atomic<unsigned> g_gen{1};

std::string trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return std::string(s);
}
std::string_view keep(std::string_view s) { return keep_text(s); }
bool slot_ok(int slot) { return slot == int(Slot::P) || (slot >= int(Slot::W) && slot <= int(Slot::Y)); }
SkillDef* skill_mut(ChampionDef& c, int slot) { return const_cast<SkillDef*>(champion_skill(c, slot)); }

// the lines ready for the parser: "w.if+" / "w.stat+" become the first free row of that skill (rows the earlier lines took too)
std::string resolved(const AspectDef& a, const SkillDef& sk, std::string* err) {
    std::array<bool, 4> cond_used{};
    std::array<bool, 2> stat_used{};
    for (std::size_t i = 0; i < 4; ++i) cond_used[i] = sk.conds[i].what != 0;
    for (std::size_t i = 0; i < 2; ++i) stat_used[i] = sk.stat_changes[i].key != StatKey::Count;
    std::string out;
    for (std::string line : aspect_lines(a)) {
        const auto eq = line.find('=');
        const std::string key = trim(std::string_view(line).substr(0, eq == std::string::npos ? line.size() : eq));
        auto take = [&](auto& used, std::string_view word) {
            for (std::size_t i = 0; i < used.size(); ++i)
                if (!used[i]) {
                    used[i] = true;
                    line = std::format("{}.{}{}{}", key[0], word, i + 1, line.substr(eq));
                    return true;
                }
            if (err) *err = std::format("no free {} row left on that skill", word == "if" ? "condition" : "stat change");
            return false;
        };
        if (eq != std::string::npos && key.size() > 2 && key.ends_with(".if+") && !take(cond_used, "if")) return {};
        if (eq != std::string::npos && key.size() > 2 && key.ends_with(".stat+") && !take(stat_used, "stat")) return {};
        out += line + '\n';
    }
    return out;
}
}  // namespace

// texts set at run time (.champ, versions, [U-732] made talents) need a stable home; one copy per text
std::string_view keep_text(std::string_view s) {
    static std::deque<std::string> texts;
    static std::mutex mu;
    const std::scoped_lock lock(mu);
    for (const std::string& t : texts)
        if (t == s) return t;
    return texts.emplace_back(s);
}

bool aspects_on() { return allows(Mech::Aspects); }

std::vector<std::string> aspect_lines(const AspectDef& a) {
    std::vector<std::string> out;
    std::string_view rest = a.change;
    while (!rest.empty()) {
        const auto semi = rest.find(';');
        if (std::string l = trim(rest.substr(0, semi)); !l.empty()) out.push_back(std::move(l));
        if (semi == std::string_view::npos) break;
        rest.remove_prefix(semi + 1);
    }
    return out;
}

int aspect_slot(const AspectDef& a) {
    int slot = -1;
    for (const std::string& l : aspect_lines(a)) {
        const auto k = kKeys.find(l[0]);
        if (l.size() < 3 || l[1] != '.' || k == std::string_view::npos || (slot >= 0 && slot != int(k))) return -1;
        slot = int(k);
    }
    return slot;
}

std::string_view aspect_id(const AspectDef& a) { return a.id.empty() ? a.name : a.id; }

const SkillDef* champion_skill(const ChampionDef& c, int slot) {
    switch (Slot(slot)) {
        case Slot::P: return &c.p;
        case Slot::W: return &c.w;
        case Slot::E: return &c.e;
        case Slot::R: return &c.r;
        case Slot::T: return &c.t;
        case Slot::Y: return &c.y;
        default: return nullptr;
    }
}

SkillDef aspect_applied(const ChampionDef& c, int slot, std::uint8_t picks, std::string* err, const SkillDef* base, std::span<const std::string_view> more) {
    if (!slot_ok(slot)) return {};
    ChampionDef tmp = c;
    SkillDef& sk = *skill_mut(tmp, slot);
    if (base) sk = *base;  // [final-sim] another skill of the key (its evolved one) takes the same changes
    const auto apply = [&](const AspectDef& a) {  // false: a line failed
        std::string why;
        const std::string text = resolved(a, sk, &why);
        if (why.empty()) why = apply_skill_lines(text, tmp);
        if (!why.empty() && err) *err = why;
        return why.empty();
    };
    for (int i = 0; i < kAspectOptions; ++i) {
        const AspectDef& a = c.aspects[std::size_t(i)];
        if (!((picks >> i) & 1) || a.name.empty() || aspect_slot(a) != slot) continue;
        if (!apply(a)) return base ? *base : *champion_skill(c, slot);
    }
    for (const std::string_view ch : more) {  // [U-732] the picked talents' changes of this skill, after the aspects
        AspectDef a{};
        a.change = ch;
        if (!ch.empty() && aspect_slot(a) == slot && !apply(a)) return base ? *base : *champion_skill(c, slot);
    }
    return sk;
}

std::string aspect_problem(const ChampionDef& c, int i) {
    const AspectDef& a = c.aspects[std::size_t(i)];
    if (a.name.empty()) return {};
    if (a.desc.empty()) return "no description (desc)";
    if (aspect_lines(a).empty()) return "no change (change = w.radius = +20%; …)";
    const int slot = aspect_slot(a);
    if (slot < 0) return "every line changes the same skill: p. w. e. r. t. or y. (e.g. w.radius = +20%; w.cd_ms = -1000)";
    if (slot == int(Slot::Q) || slot >= int(Slot::F)) return "Q, F and G never change: they come from the loadout";
    for (const std::string& l : aspect_lines(a)) {
        const std::string field = trim(std::string_view(l).substr(2, l.find('=') == std::string::npos ? std::string::npos : l.find('=') - 2));
        if (l.find('=') == std::string::npos) return std::format("'{}' has no '='", l);
        if (field == "name") return "an aspect keeps the skill's name";
    }
    const SkillDef& base = *champion_skill(c, slot);
    if (base.kind == SkillKind::None) return "that key has no skill";
    if (base.ultimate && !a.ultimate) return "it changes an ultimate: mark it ultimate = 1 (ultimates rarely have aspects)";
    if (!base.ultimate && a.ultimate) return "ultimate = 1 only for an aspect that changes an ultimate";
    std::string err;
    const SkillDef changed = aspect_applied(c, slot, std::uint8_t(1u << i), &err);
    if (!err.empty()) return err;
    if (std::memcmp(&changed, &base, sizeof(SkillDef)) == 0) return "it changes nothing";
    return {};
}

std::string aspects_problem(const ChampionDef& c) {
    std::array<int, kSkillSlots> per{};
    int ults = 0;
    for (int i = 0; i < kAspectOptions; ++i) {
        const AspectDef& a = c.aspects[std::size_t(i)];
        if (a.name.empty()) continue;
        if (const int s = aspect_slot(a); s >= 0) ++per[std::size_t(s)];
        ults += a.ultimate;
        for (int j = 0; j < i; ++j)
            if (c.aspects[std::size_t(j)].name == a.name) return std::format("two aspects named '{}'", a.name);
    }
    for (int s = 0; s < kSkillSlots; ++s)
        if (per[std::size_t(s)] > kAspectVariants) return std::format("at most {} aspects change one skill ({} has {})", kAspectVariants, "PQWERTYFG"[s], per[std::size_t(s)]);
    if (ults > 1) return "at most one aspect changes an ultimate";
    return {};
}

bool aspects_exclude(const ChampionDef& c, int a, int b) {
    const AspectDef &x = c.aspects[std::size_t(a)], &y = c.aspects[std::size_t(b)];
    return a != b && x.group > 0 && x.group == y.group;
}

// [U-695] how many aspects a champion picks: the game's 2; where a section is on, its rule (D3: Dota's facets = dota.facet_picks; Smite 2's
// aspects = aspect_picks)
int aspect_picks() {
    const auto& on = allowed().section;
    if (on[std::size_t(Section::Dota)]) return std::clamp(dota_rule(RuleKey::DotaFacetPicks), 0, kAspectOptions);
    if (on[std::size_t(Section::Smite)]) return std::clamp(rule_value(RuleKey::AspectPicks) / 100, 0, kAspectOptions);
    return kAspectPicks;
}

std::uint8_t validated_aspects(int champ, std::uint8_t picks) {
    if (champ < 0 || champ >= int(champions().size()) || !aspects_on()) return 0;
    const ChampionDef& c = champions()[std::size_t(champ)];
    std::uint8_t out = 0;
    int n = 0;
    // [sec-dota] [U-692] D3: Dota's facets ARE aspects — where the Dota-like section is on, a champion picks dota.facet_picks of them
    // (1 since 7.36, none before; the picks in the loadout order) instead of the game's 2 ([U-695] Smite 2-like: aspect_picks)
    const int most = aspect_picks();
    for (int b = 0; b < kAspectOptions && n < most; ++b) {
        if (!((picks >> b) & 1) || c.aspects[std::size_t(b)].name.empty()) continue;
        bool clash = false;
        for (int k = 0; k < b; ++k) clash |= ((out >> k) & 1) && aspects_exclude(c, b, k);
        if (!clash) out = std::uint8_t(out | (1u << b)), ++n;
    }
    return out;
}

std::uint8_t aspects_on_slot(const ChampionDef& c, int slot, std::uint8_t picks) {
    std::uint8_t out = 0;
    for (int b = 0; b < kAspectOptions; ++b)
        if ((picks >> b) & 1 && !c.aspects[std::size_t(b)].name.empty() && aspect_slot(c.aspects[std::size_t(b)]) == slot) out = std::uint8_t(out | (1u << b));
    return out;
}

const SkillDef* aspect_skill(int champ, int slot, std::uint8_t picks, bool evolved, std::uint8_t talents) {
    if (champ < 0 || champ >= int(champions().size()) || !slot_ok(slot)) return nullptr;
    const ChampionDef& c = champions()[std::size_t(champ)];
    const std::uint8_t mine = aspects_on_slot(c, slot, picks);
    std::array<std::string_view, 2 * kTalentTiers> more{};  // [U-732] the picked talents that change this skill
    std::uint8_t tmine = 0;
    if (talents) {
        const TalentTree& tree = talent_tree(champ);
        for (int b = 0; b < 2 * kTalentTiers; ++b)
            if (const TalentDef& t = tree[std::size_t(b / 2)][std::size_t(b % 2)]; (talents >> b) & 1 && talent_slot(t) == slot)
                more[std::size_t(b)] = t.change, tmine = std::uint8_t(tmine | 1u << b);
    }
    if (!mine && !tmine) return nullptr;
    // [final-sim] the evolved skill of W E R (ChampionDef evolved) with the same aspects
    const SkillDef* base = nullptr;
    if (evolved) {
        if (slot < int(Slot::Q) || slot > int(Slot::R) || c.evolved[std::size_t(slot - int(Slot::Q))].kind == SkillKind::None) return nullptr;
        base = &c.evolved[std::size_t(slot - int(Slot::Q))];
    }
    // (a deque never moves what it holds: the pointers stay valid for good; a version change makes new ones)
    static std::deque<SkillDef> store;
    static std::map<std::tuple<unsigned, int, int, std::uint8_t, std::uint8_t>, const SkillDef*> made;
    static std::mutex mu;
    const std::scoped_lock lock(mu);
    const auto key = std::tuple{g_gen.load(), champ, slot + (evolved ? 16 : 0), mine, tmine};
    if (const auto it = made.find(key); it != made.end()) return it->second;
    return made[key] = &store.emplace_back(aspect_applied(c, slot, mine, nullptr, base, more));
}

std::uint8_t bot_aspects(int champ) {
    if (champ < 0 || champ >= int(champions().size())) return 0;
    const ChampionDef& c = champions()[std::size_t(champ)];
    // what each aspect does better, weighed by the class: damage, cooldown, crowd control, size / reach
    const bool hold = c.role == Role::Tank || c.role == Role::Support, fight = c.role == Role::Fighter;
    std::array<int, kAspectOptions> score{};
    for (int i = 0; i < kAspectOptions; ++i) {
        const AspectDef& a = c.aspects[std::size_t(i)];
        const int slot = aspect_slot(a);
        if (a.name.empty() || slot < 0 || !slot_ok(slot)) {
            score[std::size_t(i)] = -100;
            continue;
        }
        const SkillDef& b = *champion_skill(c, slot);
        const SkillDef x = aspect_applied(c, slot, std::uint8_t(1u << i));
        auto power = [](const SkillDef& s) { return s.dmg + s.dmg_rank * 2 + s.ep + s.ad + s.bonus_ad + s.pct_max_hp / 10 + s.pct_missing_hp / 10; };
        int conds = 0;
        for (std::size_t r = 0; r < 4; ++r) conds += (x.conds[r].what != 0) - (b.conds[r].what != 0);
        const int dmg = power(x) > power(b) || conds > 0 || x.scale_by != b.scale_by, cd = x.cd_ms < b.cd_ms || x.cost < b.cost;
        const int cc = x.cc_ms > b.cc_ms || x.cc != b.cc || x.cc_val > b.cc_val || x.knock > b.knock;
        const int size = x.radius > b.radius || x.width > b.width || x.range > b.range || x.dur_ms > b.dur_ms;
        const bool keeps = b.kind == SkillKind::Shield || b.kind == SkillKind::Heal;  // (a stronger shield / heal: what holders want)
        int s = hold ? (dmg * (keeps ? 3 : 1) + cd * 2 + cc * 3 + size * 2) : fight ? (dmg + cd + cc + size) * 2 : dmg * 3 + cd * 2 + cc + size * 2;
        if (slot == int(Slot::P)) s += 2;  // (always working)
        if (a.ultimate) s -= 1;
        score[std::size_t(i)] = s;
    }
    std::uint8_t best = 0;
    int top = -1'000;
    for (int i = 0; i < kAspectOptions; ++i)
        for (int j = i + 1; j < kAspectOptions; ++j) {
            const std::uint8_t pair = std::uint8_t((1u << i) | (1u << j));
            if (score[std::size_t(i)] < -50 || score[std::size_t(j)] < -50 || aspects_exclude(c, i, j)) continue;
            if (score[std::size_t(i)] + score[std::size_t(j)] > top) top = score[std::size_t(i)] + score[std::size_t(j)], best = pair;
        }
    return validated_aspects(champ, best);
}

// Bots get a sensible loadout for their class [U-177] ([U-680] [fin-aspects] and 2 aspects that fit it). ([final-sim] moved here
// from the server: sim_run's bots play with the same loadout as the server's)
Loadout bot_loadout(int champ) {
    Loadout lo{};
    if (champ < 0 || champ >= int(champions().size())) return lo;
    switch (champions()[std::size_t(champ)].role) {
        case Role::Tank: lo = {.keystone = 1, .tree = 1, .nodes = {0, 0, 0}, .runes = {1, 2, 0}}; break;
        case Role::Fighter: lo = {.keystone = 4, .tree = 0, .nodes = {1, 0, 0}, .runes = {1, 1, 0}}; break;
        case Role::Support: lo = {.keystone = 2, .tree = 3, .nodes = {0, 1, 1}, .runes = {0, 0, 1}}; break;
        case Role::Assassin: lo = {.keystone = 0, .tree = 0, .nodes = {1, 0, 0}, .runes = {1, 1, 0}}; break;
        case Role::Marksman: lo = {.keystone = 3, .tree = 0, .nodes = {1, 0, 0}, .runes = {2, 1, 0}}; break;
        case Role::Mage: lo = {.keystone = 0, .tree = 2, .nodes = {0, 1, 0}, .runes = {0, 0, 1}}; break;
    }
    lo.aspects = bot_aspects(champ);
    return lo;
}

Loadout bot_classic_loadout(int champ) {  // [U-699] (Claude idea pages: kinds of loadout.hpp; masteries: 21 in the main tree, 9 in the second)
    Loadout lo{};
    if (champ < 0 || champ >= int(champions().size())) return lo;
    // marks / seals / glyphs: the kind of each (9 of it), the quintessence (3 of it), the main and second mastery tree
    struct Page { std::uint8_t mark, seal, glyph; std::int8_t quint; int main, second; };
    Page p{1, 0, 4, 1, 0, 1};  // attack: might marks, hide seals, tempo glyphs, might quints; offence + defence
    switch (champions()[std::size_t(champ)].role) {
        case Role::Tank: p = {1, 0, 0, 2, 1, 0}; break;      // vitality quints; defence + offence
        case Role::Support: p = {0, 0, 0, 5, 2, 1}; break;   // power marks, clarity glyphs, swiftness quints; utility + defence
        case Role::Mage: p = {3, 0, 0, 0, 0, 1}; break;      // piercing marks, clarity glyphs, power quints
        case Role::Fighter: case Role::Assassin: case Role::Marksman: break;
    }
    lo.classic[0][p.mark] = lo.classic[1][p.seal] = lo.classic[2][p.glyph] = kClassicSlots;
    lo.quints = {p.quint, p.quint, p.quint};
    const bool strict = league_combat();
    int remaining = kMasteryPoints;
    for (int tree : {p.main, p.second, 3 - p.main - p.second}) {
        int spent = 0;
        const int budget = tree == p.main ? 21 : strict ? remaining : tree == p.second ? 9 : 0;
        for (int tier = 0; tier < kMasteryTiers && spent < budget; ++tier) {
            if (spent < tier * kMasteryTierStep) break;
            for (int c = 0; c < kMasteryPerTier && spent < budget; ++c) {
                const auto& node = mastery_trees()[std::size_t(tree)].tiers[std::size_t(tier)][std::size_t(c)];
                if (strict && !allowed_bonus(node.mod)) continue;
                const int r = std::min<int>(budget - spent, node.max_rank);
                lo.masteries[std::size_t(mastery_index(tree, tier, c))] = std::uint8_t(r);
                spent += r;
            }
        }
        remaining -= spent;
    }
    return strict ? allowed_loadout(lo) : validated(lo);
}

std::string set_aspect_key(AspectDef& a, std::string_view key, std::string_view value) {
    const std::string v = trim(value);
    auto plain = [](std::string_view s, bool spaces) {
        return std::ranges::all_of(s, [&](char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-' || ch == '\'' || (spaces && ch == ' '); });
    };
    if (key == "name") {
        if (v.size() > 32 || !plain(v, true)) return "aspect names: letters, digits, space ' _ - (max 32)";
        a.name = v.empty() ? std::string_view{} : keep(v);
    } else if (key == "id") {
        if (v.size() > 32 || !plain(v, false)) return "aspect ids: letters, digits, _ - (max 32, no spaces)";
        a.id = v.empty() ? std::string_view{} : keep(v);
    } else if (key == "desc") {
        if (v.size() > 240) return "an aspect description is at most 240 characters";
        a.desc = keep(v);
    } else if (key == "change") {
        if (v.size() > 600) return "an aspect's change is at most 600 characters";
        a.change = keep(v);
    } else if (key == "group") {
        const int g = std::atoi(v.c_str());
        if (v.empty() || g < 0 || g > 9 || !plain(v, false)) return "group = 0 (stacks) … 9 (the same number: only one of them)";
        a.group = std::uint8_t(g);
    } else if (key == "ultimate") {
        a.ultimate = v == "1" || v == "yes";
    } else if (key == "removed") {
        if (v != "0") a = {};
    } else {
        return std::format("unknown aspect key '{}' (name desc change group ultimate id removed)", key);
    }
    return {};
}

std::string apply_aspect_line(const std::string& champ, const std::string& id, const std::string& key, const std::string& value) {
    for (ChampionDef& c : champions_mut()) {
        if (c.name != champ) continue;
        for (AspectDef& a : c.aspects)
            if (!a.name.empty() && aspect_id(a) == id) {
                if (key == "place") return {};
                if (key == "name" && a.id.empty()) a.id = a.name;  // (renamed: the later lines still find it by the old name)
                return set_aspect_key(a, key, value);
            }
        if (key != "place") return std::format("{} has no aspect '{}' (a new one: aspect.{}.{}.place = new)", champ, id, champ, id);
        for (AspectDef& a : c.aspects)
            if (a.name.empty()) {
                a = {};
                a.id = keep(id);
                return set_aspect_key(a, "name", id);  // (the name until name = … comes)
            }
        return std::format("{} has no free aspect place (6 at most: remove one first)", champ);
    }
    return std::format("no champion named '{}'", champ);
}

std::string check_all_aspects() {
    for (const ChampionDef& c : champions()) {
        for (int i = 0; i < kAspectOptions; ++i)
            if (const std::string e = aspect_problem(c, i); !e.empty()) return std::format("aspect {} of {}: {}", c.aspects[std::size_t(i)].name, c.name, e);
        if (const std::string e = aspects_problem(c); !e.empty()) return std::format("aspects of {}: {}", c.name, e);
    }
    return {};
}

void aspects_changed() { ++g_gen; }
unsigned aspects_gen() { return g_gen.load(); }

}  // namespace em
