// [U-210][U-277] Own champions from `.champ` text. Shared by the client (files on disk) and the server
// (which sends its files to every player who joins). See client/custom_champions.hpp for the file format.
#include "game/champions/custom.hpp"

#include <algorithm>
#include <cctype>
#include <type_traits>
#include <charconv>
#include <optional>
#include <span>
#include "core/numbers.hpp"
#include <cmath>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>

#include "game/champions/champ_names.hpp"  // [U-769]
#include "game/packs.hpp"  // [U-769] pack_base_champion
#include "game/own_games.hpp"
#include "game/content.hpp"
#include "game/skills/templates/registry.hpp"  // [U-754]
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/champions/talents.hpp"  // [U-732]
#include "game/world.hpp"  // [avl-b3] [U-719] (kMobNameList: the summon looks)

namespace em {

using namespace champ_names;

namespace {
std::deque<std::string> g_strings;  // keeps names alive (ChampionDef stores string_view)
std::deque<BodyDef> g_bodies;       // [U-510] own hitboxes (ChampionDef stores a pointer)
std::deque<std::string> g_late_allies;  // [avl-b5] [U-719] the names of `ally <name>` rows that are found in the match (late_ally_name)

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

template <std::size_t N>
int enum_of(const std::string_view (&names)[N], std::string_view v) {
    for (std::size_t i = 0; i < N; ++i)
        if (names[i] == v) return int(i);
    return -1;
}
int status_index(std::string_view v) {  // [U-474] ChiBlock = Mute; [U-606] Panic = Terrify
    return v == "ChiBlock" ? int(StatusKind::Mute) : v == "Panic" ? int(StatusKind::Terrify) : enum_of(kStatuses, v);
}
std::string_view keep(const std::string& s) {  // string_view fields need a stable copy
    auto it = std::ranges::find(g_strings, s);
    if (it == g_strings.end()) g_strings.push_back(s.substr(0, 400)), it = std::prev(g_strings.end());
    return *it;
}
// [U-415] names: letters, digits, space, ' _ - only (used in file names / settings lines), 1 … 24 characters
bool good_name(std::string_view n) {
    return !n.empty() && n.size() <= 24 && std::ranges::all_of(n, [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '\'' || c == '_' || c == '-';
    });
}

// [U-602] one condition row as the .champ writes it: "[not] <condition> [value] : <effect> [amount]"
std::string parse_cond(std::string_view text, SkillDef::Cond& c) {
    const auto colon = text.find(':');
    if (colon == std::string_view::npos) return "write [not] <condition> [value] : <effect> [amount]";
    std::istringstream left{std::string(text.substr(0, colon))}, right{std::string(text.substr(colon + 1))};
    std::string word;
    c = {};
    if (!(left >> word)) return "no condition before ':'";
    if (word == "not") {
        c.negate = true;
        if (!(left >> word)) return "no condition after 'not'";
    }
    const int what = enum_of(kCondNames, word);
    if (what <= 0) return std::format("unknown condition '{}'", word);
    c.what = std::uint8_t(what);
    std::string val;
    std::getline(left, val);
    val = trim(val);
    auto number = [](const std::string& t, std::int32_t& out) {
        if (t.empty()) return true;
        const auto [p, ec] = std::from_chars(t.data(), t.data() + t.size(), out);
        return ec == std::errc{} && p == t.data() + t.size();
    };
    auto named = [&](int e, const char* list) -> std::string {
        if (e < 0) return std::format("'{}' is not one of: {}", val, list);
        c.value = e;
        return {};
    };
    switch (CondIf(what)) {
        case CondIf::Status: {
            const int e = status_index(val);
            if (val == "None") return "status None";
            if (std::string r = named(e, "a status name (Stun, Slow, Mark …)"); !r.empty()) return r;
            break;
        }
        case CondIf::HitBy:
            if (val.empty() || val == "any") c.value = 0;
            else if (val == "auto") c.value = 9;
            else if (const auto k = kKeyLetters.find(char(std::toupper(static_cast<unsigned char>(val[0])))); val.size() == 1 && k != std::string_view::npos && k > 0)
                c.value = std::int32_t(k);
            else return "hit_by needs a key (Q W E R T Y F G), auto or any";
            break;
        case CondIf::Element: case CondIf::AllyElement:
            if (std::string r = named(enum_of(kElements, val), "Water Earth Fire Air None"); !r.empty()) return r;
            break;
        case CondIf::Role: case CondIf::AllyRole:
            if (std::string r = named(enum_of(kRoles, val), "Mage Marksman Fighter Tank Assassin Support"); !r.empty()) return r;
            break;
        case CondIf::Group:
            if (std::string r = named(enum_of(kChampGroupNames, val), "Monk Noble Soldier Spirit Pirate Bandit Sage Hunter Healer Warrior Rebel Scholar Beast Machine Avatar Dark"); !r.empty())
                return r;
            break;
        case CondIf::Sky:
            if (std::string r = named(enum_of(kSkyNames, val), "day night full_moon new_moon eclipse comet alignment"); !r.empty()) return r;
            break;
        case CondIf::UnitIs: case CondIf::AllyUnit: {  // ([U-614] ally_unit: empty = champions)
            std::istringstream ws(val);
            while (ws >> word) {
                const int e = enum_of(kUnitCats, word);
                if (e < 0) return std::format("unknown unit kind '{}' (Champion Minion SiegeMinion SuperMinion Monster EpicMonster Turret Inhibitor Shrine)", word);
                c.value |= 1 << e;
            }
            break;
        }
        case CondIf::Ally: {
            // [avl-b5] [U-719] a champion (a twin in another file of the pack, read later or not at all): kept by its name, found among
            // the match's champions (its index would change with the roster)
            if (!good_name(val)) return std::format("ally: '{}' is not a champion name", val);
            auto at = std::ranges::find(g_late_allies, val);
            if (at == g_late_allies.end()) g_late_allies.push_back(val), at = std::prev(g_late_allies.end());
            c.value = -1 - std::int32_t(at - g_late_allies.begin());
            break;
        }
        case CondIf::Facing: case CondIf::Ranged: case CondIf::InField: case CondIf::Alone: case CondIf::MySummon:  // ([fin-kits] my_summon)
        case CondIf::MyForm:                                                                                         // ([avl-b5] my_form)
            if (!val.empty()) return std::format("{} takes no value", word);
            break;
        case CondIf::Fighting:  // [avl-b6] [U-719] fighting [ms] (none: 5 s)
            if (!val.empty() && !number(val, c.value)) return std::format("'{}' is not a number", val);
            break;
        case CondIf::NotBeen: case CondIf::MeNotBeen: {  // [U-740] not_been <event> [ms] (none: 5 s)
            std::istringstream ws(val);
            std::string ev, ms_text;
            ws >> ev >> ms_text;
            const int e = enum_of(kQuietNames, ev);
            if (e < 0) return std::format("{}: '{}' is not one of: combat damaged attacking autoattacking cc casting moving using_item healed "
                                          "hit_by_water hit_by_earth hit_by_fire hit_by_air", word, ev);
            std::int32_t ms = 0;
            if (!number(ms_text, ms) || ms < 0 || ms > 600'000) return std::format("{}: '{}' is not a time in ms (0 … 600 000)", word, ms_text);
            if (ws >> ms_text) return std::format("{}: write <event> [ms]", word);
            c.value = quiet_value(Quiet(e), ms);
            break;
        }
        default:
            if (!number(val, c.value)) return std::format("'{}' is not a number", val);
            break;
    }
    if (!(right >> word)) return "no effect after ':'";
    const int then = enum_of(kCondDoNames, word);
    if (then <= 0) return std::format("unknown effect '{}'", word);
    c.then = std::uint8_t(then);
    std::string amt;
    std::getline(right, amt);
    amt = trim(amt);
    switch (CondDo(then)) {
        case CondDo::Cc: {
            std::istringstream ws(amt);
            std::string st;
            std::int32_t strength = 0;
            ws >> st >> strength;
            const int e = status_index(st);
            if (e < 0) return std::format("cc: unknown status '{}'", st);
            c.amount = (st == "None" ? int(StatusKind::Count) : e) | std::clamp(strength, 0, 100'000) << 8;
            break;
        }
        case CondDo::Kind: {
            const int e = enum_of(kKinds, amt);
            if (e <= 0) return std::format("kind: unknown skill kind '{}'", amt);
            c.amount = e;
            break;
        }
        case CondDo::Skill: {
            const auto k = amt.size() == 1 ? kKeyLetters.find(char(std::toupper(static_cast<unsigned char>(amt[0])))) : std::string_view::npos;
            if (k == std::string_view::npos || k == 0) return "skill needs a key (Q W E R T Y F G)";
            c.amount = std::int32_t(k);
            break;
        }
        case CondDo::CdReset: case CondDo::DashTo: case CondDo::Recast: case CondDo::Refuse:
            if (!amt.empty()) return std::format("{} takes no amount", word);
            break;
        default:
            if (!number(amt, c.amount) || amt.empty()) return std::format("{} needs a number", word);
            c.amount = std::clamp(c.amount, -1'000, 10'000);
            break;
    }
    return {};
}

// [U-607] the scaling as the .champ writes it: "<by> <% per step> [max %]"
std::string parse_scale(std::string_view text, SkillDef& sk) {
    std::istringstream ws{std::string(text)};
    std::string by, per;
    std::int32_t mx = 100;
    if (!(ws >> by)) return "write <moon|sun|hits|level|marks|missing_hp|my_missing_hp|waited|pickups> <% per step> [max %]";
    const int e = enum_of(kScaleNames, by);
    if (e < 0) return std::format("unknown scaling '{}'", by);
    sk.scale_by = std::uint8_t(e);
    if (e == 0) return {};
    const std::optional<NumExpr> x = ws >> per ? parse_num_expr(per) : std::nullopt;
    if (!x) return "the % per step is missing";
    sk.scale_pm = std::int16_t(std::clamp<long long>(std::llround(x->v * 10), -1'000, 10'000));
    if (ws >> mx) sk.scale_max = std::int16_t(std::clamp(mx, 0, 1'000));
    return {};
}

const SkillDef* find_skill(std::string_view name) {
    if (name.starts_with("@")) {  // [U-462] a standard skill
        if (name == "@ultimate_thief") name = "@steal_ultimate";  // [U-614] the League name of the same skill
        for (const SkillDef& s : skill_templates())
            if (s.name == name) return &s;
        return nullptr;
    }
    for (const ChampionDef& c : champions())
        for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y})
            if (s->name == name) return s;
    for (const SkillDef& s : q_options())
        if (s.name == name) return &s;
    for (const SkillDef& s : specials())
        if (s.name == name) return &s;
    return nullptr;
}

// [U-415][U-579] the skill a "w.dmg = …" / "combo1.dmg = …" line sets (nullptr: not a skill line)
SkillDef* skill_line_of(const std::string& k, ChampionDef& out) {
    if (k.size() > 2 && k[1] == '.' && std::string_view("pwertyqfg").find(k[0]) != std::string_view::npos)
        return k[0] == 'p' ? &out.p : k[0] == 'w' ? &out.w : k[0] == 'e' ? &out.e : k[0] == 'r' ? &out.r : k[0] == 't' ? &out.t : k[0] == 'y' ? &out.y
             : k[0] == 'q' ? &out.q_own : k[0] == 'f' ? &out.f_own : &out.g_own;  // [U-520]
    if (k.size() > 7 && k.starts_with("combo") && k[5] >= '1' && k[5] <= '6' && k[6] == '.') return &out.combos[std::size_t(k[5] - '1')].skill;  // ([U-641] 6)
    if (k.size() > 7 && k.starts_with("form.") && k[6] == '.' && std::string_view("qwer").find(k[5]) != std::string_view::npos)  // [U-614] form.w.dmg = …
        return &out.form[std::string_view("qwer").find(k[5])];
    if (k.size() > 10 && k.starts_with("evolved.") && k[9] == '.' && std::string_view("qwer").find(k[8]) != std::string_view::npos)  // [fin-kits] evolved.q.dmg = …
        return &out.evolved[std::string_view("qwer").find(k[8])];
    if (k.size() > 11 && (k.starts_with("evolved2.") || k.starts_with("evolved3.")) && k[10] == '.' && std::string_view("qwer").find(k[9]) != std::string_view::npos)
        return &out.evolved_more[std::string_view("qwer").find(k[9]) * 2 + std::size_t(k[7] - '2')];  // [U-734] evolved2.q.dmg = …
    if (k.size() > 6 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4' && k[5] == '.') return &out.parts[std::size_t(k[4] - '1')];  // [U-734] part1.dmg = …
    return nullptr;
}

// Parses one file into `out`; returns "" when everything is fine, else the reason.
// [U-680] [fin-aspects] patch: only lines ON `out` as it is (no base, no name): an aspect's skill lines (apply_skill_lines)
std::string parse_text(const std::string& text, ChampionDef& out, bool patch = false, std::span<const ChampionDef> earlier = {}) {
    if (text.size() > 64'000) return "the file is too big (max 64 000 bytes)";
    std::istringstream in(text.starts_with("\xEF\xBB\xBF") ? text.substr(3) : text);  // a UTF-8 BOM from an editor
    std::string line, name = patch ? std::string(out.name) : std::string();
    if (!patch) out = {};  // [U-769] without a 'base = …' line: the neutral champion (ChampionDef's own values, docs/champion-file.md §1)
    bool started = patch, custom_body_active = false;  // (started: a line was read, 'base = …' may come no more)
    std::array<bool, kAspectOptions> aspect_own{};  // [U-680] [fin-aspects] aspect places this file sets (the others came with the base)
    std::array<bool, 2 * kTalentTiers> talent_own{};  // [U-732] talents this file sets (likewise)
    std::string replaced;                           // … and the keys whose skill it replaces (w = …)
    // [U-602] older keys that are condition rows now (mark_dash, cd_reset_mark): turned into rows after the last line
    struct OldRow { SkillDef* sk; bool dash; StatusKind status; };
    std::vector<OldRow> old_rows;
    // [U-614] isolated, isolated_pct, isolated_range, isolated_cc (older keys): the rows {Isolated / Alone → Damage} and
    // {not Isolated / Alone → Cc None}
    struct OldIso { SkillDef* sk; std::int32_t mode = 0, pct = 0, range = 0, cc = 0; };
    std::vector<OldIso> old_iso;
    std::vector<SkillDef*> old_borrow;  // [U-614] borrow = 1 (an enemy's ultimate for one cast) is steal 4 now
    int n = 0;
    while (std::getline(in, line)) {
        ++n;
        if (const auto h = line.find(" #"); h != std::string::npos) line.resize(h);  // " # comment" (a '#' inside a name stays)
        if (!line.empty() && line[0] == '#') continue;
        line = trim(line);
        if (line.empty()) continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) return std::format("line {}: no '='", n);
        const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        // [U-482] every number: 570 / 2.8 / +40 / -20% / +30% / 150% / *1.5 — relative to the value BEFORE this line
        // (the base champion's, the copied skill's)
        auto number = [&](std::int32_t& dst, std::int32_t scale) -> bool {
            const std::optional<NumExpr> e = parse_num_expr(v);
            if (!e) return false;
            dst = std::int32_t(std::clamp<std::int64_t>(apply_num_expr(*e, dst, scale), -1'000'000'000LL, 1'000'000'000LL));
            return true;
        };
        auto decimal = [&](std::int32_t& dst) -> bool { return number(dst, 100); };  // [U-476] 2.8 → 280 (hundredths)
        bool ok = true;
        const bool first = !std::exchange(started, true);
        if (k == "base") {
            if (!first) return std::format("line {}: 'base = …' must come first", n);
            // Validate a server's files as a batch before changing the local roster.
            const auto received = std::ranges::find(earlier, v, &ChampionDef::name);
            const auto available = champions();
            const auto existing = std::ranges::find(available, v, &ChampionDef::name);
            const ChampionDef* base = received != earlier.end() ? &*received : existing != available.end() ? &*existing : nullptr;
            // [U-769] not in the roster (yet): a champion of the packs a new lobby starts with, from its file (own files are read
            // before the packs' champions join; no champion is built in)
            std::optional<ChampionDef> from_pack;
            if (!base) {
                from_pack = pack_base_champion(v);
                if (!from_pack) return std::format("line {}: unknown base champion '{}'", n, v);
                base = &*from_pack;
            }
            out = *base;
            out.unique_group = 0, out.avatar = false, out.dark = false;  // an own champion is never "the same one" as its base
            out.based_on = base->name;  // [U-707] ([U-769] its name is kept: g_strings)
        } else if (k == "name") {
            name = v;
        } else if (k == "replaces") {  // [U-519] an older key: [U-769] no champion is built in, there is nothing to replace
        } else if (k == "hp") ok = number(out.hp, 100);
        else if (k == "attack") ok = number(out.attack, 100);
        else if (k == "ep_per_level") ok = number(out.ep_lvl, 100);
        else if (k == "defence") ok = number(out.def, 100);
        else if (k == "elemental_defence") ok = number(out.edef, 100);
        else if (k == "defence_per_level") ok = number(out.def_lvl, 100);  // [U-769] (every field of a champion has its key)
        else if (k == "elemental_defence_per_level") ok = number(out.edef_lvl, 100);
        else if (k == "attack_speed_per_level") ok = number(out.as_lvl, 100);  // % a level
        else if (k == "stance") out.stance = v == "1" || v == "yes";           // [U-72] Space: fists and knives
        else if (k == "auto_projectile") out.auto_projectile = v == "1" || v == "yes";  // [U-186]
        else if (k == "unique_group") {  // [U-08] champions with the same number (a normal and a dark version): one of them per game
            std::int32_t x = 0;
            ok = number(x, 1);
            out.unique_group = std::uint8_t(std::clamp(x, 0, 255));
        } else if (k == "awaken_element") {  // [U-296] a non-bender's element at the planetary alignment (None = by the damage it took)
            const int e = enum_of(kElements, v);
            if (e < 0) return std::format("line {}: awaken_element must be Water / Earth / Fire / Air / None", n);
            out.awaken_element = Element(e);
        } else if (k.size() == 8 && k.starts_with("awaken.") && std::string_view("qwer").find(k[7]) != std::string_view::npos) {  // … and its own skill there, by name
            out.awaken_skills[std::string_view("qwer").find(k[7])] = v.empty() ? std::string_view{} : keep(v);
        }
        else if (k == "move_speed") ok = number(out.ms, 100);
        else if (k == "attack_range") ok = number(out.attack_range, 1);
        else if (k == "attack_speed") ok = number(out.as, 1);
        else if (k == "colour") {
            unsigned x = 0;
            const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), x, 16);
            ok = ec == std::errc{} && p == v.data() + v.size();
            out.colour = x;
        } else if (k == "element") {  // [U-415] the champion itself
            const int e = enum_of(kElements, v);
            if (e < 0) return std::format("line {}: element must be Water / Earth / Fire / Air / None", n);
            out.element = Element(e);
        } else if (k == "sub") {
            const int e = enum_of(kSubs, v);
            if (e < 0) return std::format("line {}: unknown sub-element '{}'", n, v);
            out.sub = SubElement(e);
        } else if (k == "hitbox_size") {  // [U-536] the hitbox alone: 120 = 120 %, +20 = 20 % more
            const std::string t(v);
            const int x = std::atoi(t.c_str());
            out.hitbox_pct = std::int16_t(std::clamp(t.starts_with('+') || t.starts_with('-') ? out.hitbox_pct + x : x, 20, 500));
        } else if (k == "collision_size") {  // [U-761] the collision box, % of the hitbox (what blocks and is blocked)
            out.collision_pct = std::int16_t(std::clamp(std::atoi(std::string(v).c_str()), 10, 100));
        } else if (k == "model_scale") {  // [U-536] the picture alone
            out.model_scale = std::int16_t(std::clamp(std::atoi(std::string(v).c_str()), 20, 500));
        } else if (k == "auto_heat") {  // [U-534]
            out.auto_heat = std::uint8_t(std::clamp(std::atoi(std::string(v).c_str()), 0, 9));
        } else if (k == "auto_look") {  // [U-684] the look of its autoattack: Fireball WaterOrb RockShard WindBlade Arrow Bullet ChiDart … (Auto = by its theme)
            const int e = enum_of(kAutoLookNames, v);
            if (e < 0) return std::format("line {}: unknown auto_look '{}'", n, v);
            out.auto_look = std::uint8_t(e);
        } else if (k == "groups") {  // [U-607] groups = Monk Noble (kChampGroupNames): conditions can ask for them
            out.groups = 0;
            std::istringstream ws(v);
            std::string word;
            while (ws >> word) {
                const int e = enum_of(kChampGroupNames, word);
                if (e < 0) return std::format("line {}: unknown group '{}'", n, word);
                out.groups = std::uint16_t(out.groups | (1u << e));
            }
        } else if (k == "role") {
            const int e = enum_of(kRoles, v);
            if (e < 0) return std::format("line {}: unknown role '{}'", n, v);
            out.role = Role(e);
        } else if (k == "resource") {
            const int e = enum_of(kResources, v);
            if (e < 0) return std::format("line {}: unknown resource '{}'", n, v);
            out.resource = ResourceKind(e);
        } else if (k == "range") {
            out.range = v == "Ranged" ? Range::Ranged : Range::Melee;
        } else if (k == "kit.rules") {
            if (v != "league" && v != "standard") return std::format("line {}: unknown kit rules '{}'", n, v);
            out.league_kit = v == "league";
        } else if (k == "mage") {
            out.mage = v == "1" || v == "yes";
        } else if (k == "avatar" || k == "dark") {  // [U-640] an Avatar (one per team) — own skills combine; dark = a Dark Avatar (avatar too)
            const bool on = v == "1" || v == "yes";
            (k == "avatar" ? out.avatar : out.dark) = on;
            if (k == "dark" && on) out.avatar = true;
        } else if (k.starts_with("talent") && k.size() > 8) {  // [U-478] talent1.left.attack = 2000 (tiers 1-4 = levels 10/15/20/25)
            // [U-732] … .change = w.dmg = +20%; w.cd_ms = -1000 (skill lines like an aspect's), .name = …; talent1.left = default: the made one
            const int tier = k[6] - '1';
            const std::string rest = k.substr(8);
            const bool left = rest.starts_with("left"), right = rest.starts_with("right");
            const std::size_t at = left ? 4 : 5;
            if (tier < 0 || tier >= kTalentTiers || k[7] != '.' || (!left && !right) || (rest.size() > at && rest[at] != '.'))
                return std::format("line {}: write talent<1-4>.<left|right>.<stat|change|name> = value", n);
            TalentDef& t = out.talents[std::size_t(tier)][left ? 0 : 1];
            talent_own[std::size_t(tier * 2 + (left ? 0 : 1))] = true;
            if (rest.size() == at) {
                if (v != "default") return std::format("line {}: talent{}.{} = default (the made one), or talent{}.{}.<stat|change|name> = …", n, tier + 1, rest, tier + 1, rest);
                t = {};
            } else if (const std::string e = set_talent_key(t, rest.substr(at + 1), v); !e.empty()) {
                return std::format("line {}: {}", n, e);
            }
        } else if (k == "attr") {  // [U-476] Dota 2 primary attribute
            const int e = enum_of(kAttrs, v);
            if (e < 0) return std::format("line {}: attr = None / Strength / Agility / Intelligence / Universal", n);
            out.attr = std::uint8_t(e);
        } else if (k == "innate") {  // [sec-dota] [U-692] the Birthright skill's key: P (the passive) W E R T Y
            constexpr std::string_view kKeys[] = {"P", "Q", "W", "E", "R", "T", "Y"};
            const int e = enum_of(kKeys, v);
            if (e < 0 || e == 1) return std::format("line {}: innate = P / W / E / R / T / Y", n);
            out.innate = std::uint8_t(e);
        } else if (std::string perr; set_profile_line(out.sys_stats, k, v, &perr)) {  // [U-698] league.hp / dota.strength / smite.defence …
            if (!perr.empty()) return std::format("line {}: {}", n, perr);
        } else if (k == "strength") ok = decimal(out.str);  // [U-476] points (2.8 per level → strength_per_level = 2.8)
        else if (k == "agility") ok = decimal(out.agi);
        else if (k == "intelligence") ok = decimal(out.intel);
        else if (k == "strength_per_level") ok = decimal(out.str_lvl);
        else if (k == "agility_per_level") ok = decimal(out.agi_lvl);
        else if (k == "intelligence_per_level") ok = decimal(out.int_lvl);
        else if (k.starts_with("rule.")) {  // [U-590] its own rule values: rule.skill_crit_damage = 200 (%)
            if (!set_rule_value(out.rules, k.substr(5), v)) return std::format("line {}: bad rule '{}' = '{}'", n, k, v);
        }
        else if (k.size() >= 7 && k.starts_with("aspect") && k[6] >= '1' && k[6] <= '0' + kAspectOptions && (k.size() == 7 || k[7] == '.')) {
            // [U-680] [fin-aspects] aspect1.name / .desc / .change / .group / .ultimate / .id = …; aspect1 = none clears the place
            const std::size_t i = std::size_t(k[6] - '1');
            aspect_own[i] = true;
            if (k.size() == 7) {
                if (v != "none") return std::format("line {}: write aspect{}.<name|desc|change|group|ultimate|id> = …, or aspect{} = none", n, i + 1, i + 1);
                out.aspects[i] = {};
            } else if (const std::string e = set_aspect_key(out.aspects[i], k.substr(8), v); !e.empty()) {
                return std::format("line {}: {}", n, e);
            }
        }
        else if (k == "crits") {  // [U-463] its autoattacks can crit (crit stats shown)
            out.crits = v == "1" || v == "yes";
        } else if (k == "spirit_return") {  // [avl-b6] [U-719] never shown killed: it returns to the Spirit World
            out.spirit_return = v == "1" || v == "yes";
        } else if (k == "model_size") {  // [U-510][U-517] +% model and hitbox size
            std::int32_t x = out.model_size / 100;
            ok = number(x, 1);
            out.model_size = std::clamp(x, -50, 300) * 100;
        } else if (k == "body") {  // [U-510] the base hitbox
            const int e = enum_of(kBodies, v);
            if (e < 0) return std::format("line {}: body = Humanoid / Slim / Broad / Beast", n);
            out.body = kBodyDefs[e];
        } else if (k.starts_with("body.part") && k.size() == 10 && k[9] >= '1' && k[9] <= '6') {  // body.part1 = fwd side radius swing
            std::istringstream ws{std::string(v)};
            int fw = 0, sd = 0, rd = 0, sw = 0;
            if (!(ws >> fw >> sd >> rd)) return std::format("line {}: write forward side radius [swing]", n);
            ws >> sw;
            const std::size_t part = std::size_t(k[9] - '1');
            BodyDef b = custom_body_active ? g_bodies.back() : BodyDef{};
            b.parts[part] = {std::int16_t(std::clamp(fw, -300, 300)), std::int16_t(std::clamp(sd, -300, 300)), std::int16_t(std::clamp(rd, 2, 300)), std::int16_t(std::clamp(sw, -40, 40))};
            b.n = std::uint8_t(std::max<int>(b.n, int(part) + 1));
            if (!custom_body_active) g_bodies.push_back(b), custom_body_active = true;
            else g_bodies.back() = b;
            out.body = &g_bodies.back();
        } else if (k.size() == 6 && k.starts_with("form.") && std::string_view("qwer").find(k[5]) != std::string_view::npos) {  // [U-614] form.q = <a skill>
            const SkillDef* s = find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            out.form[std::string_view("qwer").find(k[5])] = *s;
        } else if (k.size() == 9 && k.starts_with("evolved.") && std::string_view("qwer").find(k[8]) != std::string_view::npos) {  // [fin-kits] evolved.q = <a skill>
            const SkillDef* s = find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            out.evolved[std::string_view("qwer").find(k[8])] = *s;
        } else if (k.size() == 10 && (k.starts_with("evolved2.") || k.starts_with("evolved3.")) && std::string_view("qwer").find(k[9]) != std::string_view::npos) {
            // [U-734] evolved2.q = <a skill>, or the evolution before it in this file (evolved.q, evolved2.q): a copy of it as written so far
            const std::size_t key = std::string_view("qwer").find(k[9]), step = std::size_t(k[7] - '0');
            const SkillDef* s = v == std::format("evolved.{}", k[9]) ? &out.evolved[key] : step == 3 && v == std::format("evolved2.{}", k[9]) ? &out.evolved_more[key * 2] : find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            if (s->kind == SkillKind::None) return std::format("line {}: write {} above this line", n, v);
            out.evolved_more[key * 2 + step - 2] = *s;
        } else if (k == "form.size") {  // [U-614] + % model size in the form
            std::int32_t x = out.form_size / 100;
            ok = number(x, 1);
            out.form_size = std::clamp(x, -50, 300) * 100;
        } else if (k == "form.look") {  // [U-614] another champion's model in the form (empty = its own form_ animations)
            out.form_look = v.empty() ? std::string_view{} : keep(v);
        } else if (k == "form.stats") {  // [U-614] form.stats = attack +20% defence 15 (up to 3)
            out.form_stats = {};
            std::istringstream ws{std::string(v)};
            std::string stat, val;
            for (std::size_t i = 0; ws >> stat >> val; ++i) {
                if (i >= out.form_stats.size()) return std::format("line {}: max 3 form stats", n);
                SkillDef::Learned& l = out.form_stats[i];
                for (int s = 0; s < int(StatKey::Count); ++s)
                    if (stat == kStatKeyNames[s]) l.key = StatKey(s);
                if (l.key == StatKey::Count) return std::format("line {}: unknown stat '{}'", n, stat);
                l.pct = !val.empty() && val.back() == '%';
                const std::optional<NumExpr> e = parse_num_expr(l.pct ? val.substr(0, val.size() - 1) : val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                l.base = std::int32_t(std::llround(std::clamp(e->v, -100'000.0, 100'000.0) * 100));  // (100 = 1 point / 1 %)
            }
        } else if (k == "coin_last_hit" || k == "coin_takedown" || k == "xp_pct" || k == "xp_keep_pct") {  // [U-614]
            std::int32_t x = k == "coin_last_hit" ? out.coin_last_hit : k == "coin_takedown" ? out.coin_takedown : k == "xp_pct" ? out.xp_pct : out.xp_keep_pct;
            ok = number(x, 1);
            (k == "coin_last_hit" ? out.coin_last_hit : k == "coin_takedown" ? out.coin_takedown : k == "xp_pct" ? out.xp_pct : out.xp_keep_pct) =
                std::int16_t(std::clamp(x, k == "xp_pct" ? -90 : 0, k == "xp_keep_pct" ? 100 : 1'000));
        } else if (k == "coin_name") {  // [U-614] what its own currency is called
            out.coin_name = keep(v.substr(0, 24));
        } else if (k.starts_with("own.")) {  // [U-614] its own resource rules: own.per_cast = 10, own.at_full = 1 …
            const std::string f = k.substr(4);
            ChampionDef::OwnResource& o = out.own;
            std::int32_t x = 0;
            if (f == "per_cast") ok = decimal(o.per_cast);
            else if (f == "per_auto") ok = decimal(o.per_auto);
            else if (f == "per_skill_hit") ok = decimal(o.per_skill_hit);
            else if (f == "per_takedown") ok = decimal(o.per_takedown);
            else if (f == "decay") ok = decimal(o.decay);
            else if (!number(x, 1)) return std::format("line {}: '{}' is not a valid number", n, v);
            else if (f == "decay_ms") o.decay_ms = std::clamp(x, 0, 60'000);
            else if (f == "at_full") o.at_full = std::uint8_t(std::clamp(x, 0, 3));
            else if (f == "full_pct") o.full_pct = std::int16_t(std::clamp(x, 0, 1'000));
            else if (f == "full_ms") o.full_ms = std::clamp(x, 0, 60'000);
            else if (f == "high_from") o.high_from = std::int16_t(std::clamp(x, 0, 100));
            else if (f == "high_pct") o.high_pct = std::int16_t(std::clamp(x, 0, 1'000));
            else return std::format("line {}: unknown key '{}'", n, k);
        } else if (k == "resource_max") ok = number(out.res_max, 100);
        else if (k == "resource_regen") ok = number(out.res_regen, 100);
        else if (k == "stat_curve") ok = number(out.stat_curve, 1) && (out.stat_curve == 0 || out.stat_curve == 1);
        else if (k == "hp_regen") ok = number(out.base_hp_regen, 100) && out.base_hp_regen >= 0;
        else if (k == "hp_regen_per_level") ok = number(out.hp_regen_lvl, 100) && out.hp_regen_lvl >= 0;
        else if (k == "resource_max_per_level") ok = number(out.res_max_lvl, 100) && out.res_max_lvl >= 0;
        else if (k == "resource_regen_per_level") ok = number(out.res_regen_lvl, 100) && out.res_regen_lvl >= 0;
        else if (k == "hp_per_level") ok = number(out.hp_lvl, 100);
        else if (k == "attack_per_level") ok = number(out.attack_lvl, 100);
        else if (k.size() == 2 && k[0] == 'q' && k[1] >= '1' && k[1] <= '6') {  // the Q options q1 … q6 (names of existing Q skills)
            const bool known = std::ranges::any_of(q_options(), [&](const SkillDef& q) { return q.name == v; });
            if (!known) return std::format("line {}: '{}' is not a Q option", n, v);
            out.q_pool[std::size_t(k[1] - '1')] = keep(v);
        } else if (k.starts_with("model.")) {  // [U-460] read by tools/art/make_models.py: it builds models3d/<id>.glb (the 3D body); the game reads nothing of it
        } else if (k.starts_with("autos.") || (k.size() > 7 && k.starts_with("autos") && k[5] >= '2' && k[5] <= '4' && k[6] == '.')) {
            // [U-217][U-393] autoattack shape; [U-614] autos2. … autos4. = the other autoattack modes (a skill or empty ammo switches)
            const int mode = k[5] == '.' ? 1 : k[5] - '0';
            AutoAttackDef& ad = mode == 1 ? out.autos : out.auto_modes[std::size_t(mode - 2)];
            if (mode > 1 && out.modes < mode) {  // a new mode starts as a copy of the first one
                for (int m = out.modes; m < mode; ++m) out.auto_modes[std::size_t(m - 1)] = out.autos;
                out.modes = std::uint8_t(mode);
            }
            const std::string f = k.substr(mode == 1 ? 6 : 7);
            std::int32_t x = 0;
            if (f == "shape") {
                const int e = enum_of(kShapes, v);
                if (e < 0) return std::format("line {}: shape must be Single / Splash / Line / Chain", n);
                ad.shape = AutoShape(e);
            } else if (f == "sub" || f == "sub2") {  // [U-614] the element of the autoattack (Usual / None = the champion's own)
                const int e = enum_of(kSubs, v);
                if (e < 0 && v != "Usual" && v != "None") return std::format("line {}: unknown sub-element '{}'", n, v);
                (f == "sub" ? ad.sub : ad.sub2) = std::uint8_t(e < 0 ? 255 : e);
            } else if (!number(x, 1)) return std::format("line {}: '{}' is not a valid number", n, v);
            else if (f == "move_while_attacking") ad.move_while_attacking = x != 0;
            else if (f == "hits_walls") ad.hits_walls = x != 0;
            else if (f == "hits_bushes") ad.hits_bushes = x != 0;  // [U-614]
            else if (f == "from_water") ad.from_water = std::uint8_t(std::clamp(x, 0, 2));  // [U-650]
            else if (f == "wall_pct") ad.wall_pct = std::int16_t(std::clamp(x, 0, 1000));
            else if (f == "splash_radius") ad.splash_radius = std::int16_t(std::clamp(x, 0, 1000));
            else if (f == "splash_pct") ad.splash_pct = std::int16_t(std::clamp(x, 0, 100));
            else if (f == "line_length") ad.line_length = std::int16_t(std::clamp(x, 0, 2000));
            else if (f == "line_width") ad.line_width = std::int16_t(std::clamp(x, 1, 1000));  // [U-769]
            else if (f == "chain_count") ad.chain_count = std::int8_t(std::clamp(x, 0, 10));
            else if (f == "chain_range") ad.chain_range = std::int16_t(std::clamp(x, 0, 2000));
            else if (f == "chain_pct") ad.chain_pct = std::int16_t(std::clamp(x, 0, 100));
            else if (f == "hits") ad.hits = std::uint8_t(std::clamp(x, 1, 10));  // [U-614]
            else if (f == "hit_pct") ad.hit_pct = std::int16_t(std::clamp(x, 0, 1000));
            else if (f == "hit_gap_ms") ad.hit_gap_ms = std::int16_t(std::clamp(x, 0, 2000));
            else if (f == "period_pct") ad.period_pct = std::int16_t(std::clamp(x, 10, 1000));
            else if (f == "sub2_pct") ad.sub2_pct = std::int16_t(std::clamp(x, 0, 100));
            else if (f == "pellets") ad.pellets = std::uint8_t(std::clamp(x, 0, 12));
            else if (f == "spread") ad.spread = std::int16_t(std::clamp(x, 0, 180));
            else if (f == "land_ms") ad.land_ms = std::int16_t(std::clamp(x, 0, 5000));
            else if (f == "land_radius") ad.land_radius = std::int16_t(std::clamp(x, 0, 1000));
            else if (f == "range_add") ad.range_add = std::int16_t(std::clamp(x, -1000, 2000));
            else if (f == "range_pct") ad.range_pct = std::int16_t(std::clamp(x, -90, 500));
            else if (f == "ammo") ad.ammo = std::uint8_t(std::clamp(x, 0, 200));
            else if (f.size() == 5 && f.starts_with("prog") && f[4] >= '1' && f[4] <= '4') ad.prog[std::size_t(f[4] - '1')] = std::int16_t(std::clamp(x, 0, 1000));  // [U-614] Smite-like
            else if (f == "prog_reset_ms") ad.prog_reset_ms = std::int16_t(std::clamp(x, 0, 10'000));
            else if (f == "windup_pct") ad.windup_pct = std::uint8_t(std::clamp(x, 0, 90));  // [U-765] (0 = the rule's default)
            else return std::format("line {}: unknown key '{}'", n, k);
        } else if (k.size() >= 6 && k.starts_with("combo") && k[5] >= '1' && k[5] <= '6' &&
                   (k.size() == 6 || k.substr(6) == ".keys" || k.substr(6) == ".window_ms" || k.substr(6) == ".any_order" || k.substr(6) == ".meet" ||
                    k.substr(6) == ".who" || k.substr(6) == ".level" || k.substr(6) == ".outcome" || k.substr(6) == ".label" || k.substr(6) == ".effect")) {
            // [U-579] a skill combination: combo1 = <a skill to start from>, combo1.keys = R W (in order), combo1.window_ms = 1500,
            // combo1.any_order = 1, then any skill field: combo1.kind = Burst, combo1.control = 1 …
            // [U-640][U-641] a combined ability (skills that MEET): combo4.meet = key W + skill Gale Push (2 or 3 parts: element Fire,
            // sub Lightning, kind Tornado, skill <name>, key W), combo4.who = own / ally / both, combo4.level = minimal / weak /
            // medium / strong, combo4.label = <its name>, combo4.effect = firestorm (kMixFxNames; default: the pair's), and with a
            // skill (combo4 = …, combo4.kind = …) its unique outcome: combo4.outcome = appears / replaces
            ChampionDef::Combo& cb = out.combos[std::size_t(k[5] - '1')];
            const std::string f = k.size() == 6 ? std::string() : k.substr(7);
            if (f == "meet") {
                cb.meet.parts = {};
                std::size_t at = 0, from = 0;
                const std::string all(v);
                while (from <= all.size()) {
                    const std::size_t plus = std::min(all.find('+', from), all.size());
                    const std::string piece = trim(all.substr(from, plus - from));
                    from = plus + 1;
                    if (piece.empty()) continue;
                    const std::size_t sp = piece.find(' ');
                    const std::string by = piece.substr(0, sp), val = sp == std::string::npos ? std::string() : trim(piece.substr(sp + 1));
                    const int b = enum_of(kMixByNames, by);
                    if (b <= 0 || at >= cb.meet.parts.size()) return std::format("line {}: meet = 2 or 3 parts: element X / sub X / kind X / skill <name> / key Q … G, joined by +", n);
                    MixPart& p = cb.meet.parts[at++];
                    p.by = MixBy(b);
                    const int e = p.by == MixBy::Element ? enum_of(kElements, val) : p.by == MixBy::Sub ? enum_of(kSubs, val) : p.by == MixBy::Kind ? enum_of(kKinds, val)
                                : p.by == MixBy::Key && val.size() == 1 ? int(std::string_view("pqwertyfg").find(char(std::tolower(static_cast<unsigned char>(val[0])))))
                                                                         : p.by == MixBy::Skill && good_name(val) ? 0 : -1;
                    if (e < 0 || (p.by == MixBy::Element && e == int(Element::None)) || (p.by == MixBy::Key && e == 0) || (p.by == MixBy::Kind && e == 0))
                        return std::format("line {}: unknown part '{}'", n, piece);
                    p.value = std::uint8_t(e);
                    if (p.by == MixBy::Skill) p.skill = keep(val);
                }
                if (at < 2) return std::format("line {}: a combined ability needs 2 or 3 parts", n);
            } else if (f == "who") {
                constexpr std::string_view kWho[] = {"", "ally", "own", "both"};
                const int e = enum_of(kWho, v);
                if (e <= 0) return std::format("line {}: who = ally / own / both", n);
                cb.meet.who = std::uint8_t(e);
            } else if (f == "level") {
                const int e = enum_of(kMixLevelNames, v);
                if (e < 0) return std::format("line {}: level = minimal / weak / medium / strong", n);
                cb.meet.level = MixLevel(e);
            } else if (f == "outcome") {
                if (v != "appears" && v != "replaces") return std::format("line {}: outcome = appears / replaces", n);
                cb.meet.outcome = v == "replaces" ? 1 : 0;
            } else if (f == "label") {
                if (!v.empty() && !good_name(v)) return std::format("line {}: names: letters, digits, space ' _ - (max 24)", n);
                cb.meet.name = v.empty() ? std::string_view{} : keep(v);
            } else if (f == "effect") {
                const int e = enum_of(kMixFxNames, v);
                if (e < 0) return std::format("line {}: unknown effect '{}'", n, v);
                cb.meet.fx = MixFx(e);
            } else if (f.empty()) {
                const SkillDef* s = find_skill(v);
                if (!s) return std::format("line {}: unknown skill '{}'", n, v);
                cb.skill = *s;
            } else if (f == "keys") {
                cb.keys = {};
                std::size_t at = 0;
                for (char ch : v) {
                    if (ch == ' ' || ch == ',' || ch == '+') continue;
                    const auto pos = std::string_view("pqwertyfg").find(char(std::tolower(static_cast<unsigned char>(ch))));
                    if (pos == std::string_view::npos || pos == 0 || at >= cb.keys.size())
                        return std::format("line {}: keys = 2 or 3 of Q W E R T Y F G (the order they are pressed in)", n);
                    cb.keys[at++] = std::uint8_t(pos);  // (the Slot number: Q 1 … G 8)
                }
                if (at < 2) return std::format("line {}: a combination needs 2 or 3 keys", n);
            } else if (f == "window_ms") {
                std::int32_t x = cb.window_ms;
                ok = number(x, 1);
                cb.window_ms = std::clamp(x, 50, 10'000);
            } else {
                std::int32_t x = 0;
                ok = number(x, 1);
                cb.any_order = x != 0;
            }
        } else if (k.size() == 5 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4') {  // [U-734] part1 = <a skill> (its key and time stay)
            const SkillDef* s = find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            SkillDef& pt = out.parts[std::size_t(k[4] - '1')];
            const SkillDef was = pt;
            pt = *s;
            pt.part_key = was.part_key, pt.part_at_ms = was.part_at_ms, pt.part_from = was.part_from;
        } else if (k.size() > 6 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4' && k[5] == '.' &&
                   (k.substr(6) == "key" || k.substr(6) == "at_ms" || k.substr(6) == "from")) {
            // [U-734] a part's phase: part1.key = W (the key whose cast sets it off), part1.at_ms = 400 (after that cast), part1.from = caster / aim
            SkillDef& pt = out.parts[std::size_t(k[4] - '1')];
            const std::string f = k.substr(6);
            std::int32_t x = 0;
            if (f == "key") {
                const std::size_t at = v.size() == 1 ? kKeyLetters.find(char(std::toupper(static_cast<unsigned char>(v[0])))) : std::string_view::npos;
                if (at == std::string_view::npos) return std::format("line {}: {} = one of P Q W E R T Y F G", n, k);
                pt.part_key = std::uint8_t(at + 1);
            } else if (f == "from") {
                if (v != "caster" && v != "aim" && v != "volley" && v != "direction") return std::format("line {}: {} = caster / aim / volley / direction", n, k);
                pt.part_from = v == "direction" ? 3 : v == "volley" ? 2 : v == "aim" ? 1 : 0;
            } else if (!number(x, 1)) {
                return std::format("line {}: '{}' is not a valid number", n, v);
            } else {
                pt.part_at_ms = std::clamp(x, 0, 30'000);
            }
        } else if (SkillDef* skp = skill_line_of(k, out)) {
            // [U-415] ANY field of a skill: w.dmg = 80, w.kind = Cone, w.cc = Stun, w.desc = …, w.casts = 3 …
            SkillDef& sk = *skp;
            const std::string f = k.substr(k.starts_with("form.") ? 7 : k.starts_with("evolved.") ? 10  // ([fin-kits] evolved.q.<field>)
                                           : k.starts_with("evolved2.") || k.starts_with("evolved3.") ? 11 : k.find('.') + 1);  // ([U-734] evolved2.q.<field>)
            std::int32_t x = 0;
            auto num = [&](auto& field, long long lo, long long hi) {  // [U-482] relative to the field's current value
                const std::optional<NumExpr> e = parse_num_expr(v);
                if (!e) return false;
                field = static_cast<std::remove_reference_t<decltype(field)>>(std::clamp<long long>(apply_num_expr(*e, std::int64_t(field), 1), lo, hi));
                return true;
            };
            // [U-459][U-763] one look key (vis.<key>) on a look — the skill's own or a cast stage's: its bit (kLook…), 0 = no look key;
            // a bad number: ok = false, a bad colour: bad_colour
            bool bad_colour = false;
            const auto look_key = [&](SkillDef::Visual& vs, std::string_view g) -> std::uint16_t {
                if (g == "colour") {  // vis.colour = ff3020
                    std::uint32_t c = 0;
                    const auto res = std::from_chars(v.data(), v.data() + v.size(), c, 16);
                    if (res.ec != std::errc{} || c > 0xffffff) bad_colour = true;
                    else vs.colour = c;
                    return kLookColour;
                }
                if (g == "sheet") {  // [U-510] a picture on the hitbox: skills/<file>
                    vs.sheet = keep(v);
                    return kLookSheet;
                }
                const auto n_of = [&](auto& field, long long lo, long long hi, std::uint16_t bit) -> std::uint16_t {
                    ok = num(field, lo, hi);
                    return bit;
                };
                if (g == "fill") return n_of(vs.fill, 0, 255, kLookFill);
                if (g == "glow") return n_of(vs.glow, 0, 255, kLookGlow);
                if (g == "trail") return n_of(vs.trail, 0, 11, kLookTrail);
                if (g == "flash") return n_of(vs.flash, 0, 1, kLookFlash);
                if (g == "particles") return n_of(vs.particles, 0, 40, kLookParticles);
                if (g == "mark_ms") return n_of(vs.mark_ms, 0, 30'000, kLookMarkMs);
                if (g == "size") return n_of(vs.size_pct, 10, 400, kLookSize);  // [U-538] how big it looks, %
                if (g == "frames") return n_of(vs.frames, 1, 64, kLookFrames);
                if (g == "fps") return n_of(vs.fps, 1, 60, kLookFps);
                if (g == "mode") return n_of(vs.mode, 0, 2, kLookMode);
                return 0;
            };
            if (f == "name") {
                if (!good_name(v)) return std::format("line {}: skill names: letters, digits, space ' _ - (max 24)", n);
                sk.name = keep(v);
            } else if (f == "desc") sk.desc = keep(v);
            else if (f == "passive_desc") sk.passive_desc = keep(v);
            else if (f == "innate") {
                if (&sk != &out.p) return std::format("line {}: innate belongs to P", n);
                const auto it = std::ranges::find(kInnateNames, v);
                if (it == kInnateNames.end()) return std::format("line {}: unknown innate '{}'", n, v);
                sk.innate = Innate(it - kInnateNames.begin());
            }
            else if (f == "kind") {
                const int e = enum_of(kKinds, v);
                if (e < 0) return std::format("line {}: unknown skill kind '{}'", n, v);
                sk.kind = SkillKind(e);
            } else if (f == "sub") {
                const int e = enum_of(kSubs, v);
                if (e < 0) return std::format("line {}: unknown sub-element '{}'", n, v);
                sk.sub = SubElement(e);
            } else if (f == "popup") {  // [U-734] the look of its damage numbers
                const int e = enum_of(kPopupNames, v);
                if (e < 0) return std::format("line {}: popup = Usual / Small / Big / Quiet / None", n);
                sk.popup = std::uint8_t(e);
            } else if (f == "cc" || f == "cc2" || f == "self_cc" || f == "proc_cc" || f == "ally_cc" || f == "turn_cc") {  // ([U-456] cc2, [U-614] self_cc, [U-416] proc_cc, [sec-vision] ally_cc, [sec-roles] turn_cc)
                const int e = status_index(v);
                if (e < 0) return std::format("line {}: unknown status '{}'", n, v);
                (f == "cc" ? sk.cc : f == "cc2" ? sk.cc2 : f == "self_cc" ? sk.self_cc : f == "ally_cc" ? sk.ally_cc : f == "turn_cc" ? sk.turn_cc : sk.proc_cc) = v == "None" ? StatusKind::Count : StatusKind(e);
            } else if (f == "move") sk.move = v == "Free" ? CastMove::Free : v == "Slowed" ? CastMove::Slowed : CastMove::Rooted;
            else if (f == "aim") sk.aim = v == "Facing" ? Aim::Facing : Aim::Cursor;
            else if (f == "dmg") ok = num(sk.dmg, 0, 100'000);
            else if (f == "dmg_rank") ok = num(sk.dmg_rank, 0, 100'000);
            else if (f == "ep") ok = num(sk.ep, 0, 1'000);
            else if (f == "ad") ok = num(sk.ad, 0, 1'000);
            else if (f == "bonus_ad") ok = num(sk.bonus_ad, 0, 1'000);
            else if (f == "range") ok = num(sk.range, 0, out.league_kit ? 25'000 : 5'000);
            else if (f == "width") ok = num(sk.width, 0, 3'000);
            else if (f == "speed") ok = num(sk.speed, 0, 20'000);
            else if (f == "radius") ok = num(sk.radius, 0, out.league_kit ? 25'000 : 2'000);
            else if (f == "cast_ms") ok = num(sk.cast_ms, 0, 10'000);
            else if (f == "cd_ms") ok = num(sk.cd_ms, 0, 600'000);
            else if (f == "cd_rank") ok = num(sk.cd_rank, -100'000, 100'000);
            else if (f == "cost") ok = num(sk.cost, 0, 10'000);
            else if (f == "dur_ms") ok = num(sk.dur_ms, 0, 120'000);
            else if (f == "delay_ms") ok = num(sk.delay_ms, 0, 10'000);
            else if (f == "tick_ms") ok = num(sk.tick_ms, 50, 10'000);
            else if (f == "cc_ms") ok = num(sk.cc_ms, 0, 20'000);
            else if (f == "cc_val") ok = num(sk.cc_val, 0, 100'000);
            else if (f == "knock") ok = num(sk.knock, 0, 2'000);
            else if (f == "casts") ok = num(sk.casts, 1, 10);
            else if (f == "recast_ms") ok = num(sk.recast_ms, 0, 60'000);
            else if (f == "light") ok = num(sk.light, 0, 2'000);
            else if (f == "size_bonus") ok = num(sk.size_bonus, 0, 20'000);
            else if (f == "sweet_pct") ok = num(sk.sweet_pct, 0, 300);
            else if (f == "pct_current_hp") ok = num(sk.pct_current_hp, 0, 10'000);
            else if (f == "pct_max_hp") ok = num(sk.pct_max_hp, 0, 10'000);
            else if (f == "pct_max_hp_rank") ok = num(sk.pct_max_hp_rank, 0, 10'000);
            else if (f == "pct_max_hp_mob_cap") ok = num(sk.pct_max_hp_mob_cap, 0, 100'000);
            else if (f == "flip_ms") ok = num(sk.flip_ms, 0, 10'000);
            else if (f == "ground_root_ms") ok = num(sk.ground_root_ms, 0, 20'000);
            else if (f == "ground_root_ms_rank") ok = num(sk.ground_root_ms_rank, 0, 20'000);
            else if (f == "pct_missing_hp") ok = num(sk.pct_missing_hp, 0, 10'000);
            else if (f == "wall_thick") ok = num(sk.wall_thick, 0, 3);
            else if (f == "wall_level") ok = num(sk.wall_level, 0, 2);
            else if (f == "wall_hp") ok = num(sk.wall_hp, 0, 30'000);
            else if (f == "wall_hp_rank") ok = num(sk.wall_hp_rank, 0, 30'000);
            else if (f == "wall_segs") ok = num(sk.wall_segs, 0, 20);
            else if (f == "control") ok = num(sk.control, 0, 2);
            else if (f == "sensed_target") ok = num(sk.sensed_target, -1, 1);  // [U-431]
            // [U-456] cast stages of a multicast: stage1.kind = Cone, stage2.width = 120, stage3.sweet_pct = 70 …
            else if (f.size() > 7 && f.starts_with("stage") && f[5] >= '1' && f[5] <= '3' && f[6] == '.') {
                SkillDef::CastStage& st = sk.stages[std::size_t(f[5] - '1')];
                const std::string g = f.substr(7);
                if (g == "kind") {
                    const int e = enum_of(kKinds, v);
                    if (e < 0) return std::format("line {}: unknown skill kind '{}'", n, v);
                    st.kind = SkillKind(e);
                } else if (g == "range") ok = num(st.range, 0, out.league_kit ? 25'000 : 5'000);
                else if (g == "width") ok = num(st.width, 0, 3'000);
                else if (g == "radius") ok = num(st.radius, 0, out.league_kit ? 25'000 : 2'000);
                else if (g == "cost") ok = num(st.cost, -1, 10'000);
                else if (g == "dmg_pct") ok = num(st.dmg_pct, 0, 1'000);
                else if (g == "sweet_pct") ok = num(st.sweet_pct, -1, 300);
                else if (g == "geo" || g == "sweet_zone") {  // [U-461][U-462]
                    const std::string_view* names = g == "geo" ? kGeos : kZones;
                    const int cnt = g == "geo" ? int(std::size(kGeos)) : int(std::size(kZones));
                    int e = -1;
                    for (int i = 0; i < cnt; ++i)
                        if (names[i] == v) e = i;
                    if (e < 0) return std::format("line {}: unknown {} '{}'", n, g, v);
                    if (g == "geo") st.geo = Geo(e);
                    else st.sweet_zone = SweetZone(e);
                }
                else if (g == "inner") ok = num(st.inner, -1, 2'000);
                else if (g == "sweet_size") ok = num(st.sweet_size, 0, 100);
                else if (g == "cc") {  // [U-719] E4: this cast's own crowd control (stage1.cc = Disarm, stage1.cc_ms = 1000)
                    const int e = status_index(v);
                    if (e < 0 || v == "None") return std::format("line {}: unknown status '{}'", n, v);
                    st.cc = StatusKind(e);
                } else if (g == "cc_ms") ok = num(st.cc_ms, 0, 10'000);
                else if (g == "sheet" || g.starts_with("vis.")) {  // [U-763] this cast's own look: stage2.vis.glow = 200 ([U-639] stageN.sheet = stageN.vis.sheet)
                    const std::size_t si = std::size_t(f[5] - '1');
                    SkillDef::Visual now = look_over(sk.vis, sk.stage_vis[si], sk.stage_vis_set[si]);  // (a relative number: of the look it has now)
                    const std::uint16_t bit = look_key(now, g == "sheet" ? std::string_view(g) : std::string_view(g).substr(4));
                    if (!bit) return std::format("line {}: unknown key '{}'", n, k);
                    if (bad_colour) return std::format("line {}: a colour is 6 hex digits (ff3020)", n);
                    sk.stage_vis[si] = now, sk.stage_vis_set[si] |= bit;
                } else return std::format("line {}: unknown key '{}'", n, k);
            }
            // [U-470] growth per rank of any number
            else if (f == "cc_ms_rank") ok = num(sk.cc_ms_rank, -20'000, 20'000);
            else if (f == "cc_val_rank") ok = num(sk.cc_val_rank, -100'000, 100'000);
            else if (f == "dur_ms_rank") ok = num(sk.dur_ms_rank, -120'000, 120'000);
            else if (f == "range_rank") ok = num(sk.range_rank, -5'000, 5'000);
            else if (f == "width_rank") ok = num(sk.width_rank, -3'000, 3'000);
            else if (f == "radius_rank") ok = num(sk.radius_rank, -2'000, 2'000);
            else if (f == "knock_rank") ok = num(sk.knock_rank, -2'000, 2'000);
            else if (f == "cost_rank") ok = num(sk.cost_rank, -10'000, 10'000);
            else if (f.size()==10 && f.starts_with("cost_rank") && f.back()>='1' && f.back()<='6')
                ok = num(sk.exact_cost[f.back()-'1'], -1, 10'000);
            else if (f.size()==9 && f.starts_with("dmg_rank") && f.back()>='1' && f.back()<='6')
                ok = num(sk.exact_dmg[f.back()-'1'], -1, 100'000);
            else if (f.size()==8 && f.starts_with("cd_rank") && f.back()>='1' && f.back()<='6')
                ok = num(sk.exact_cd[f.back()-'1'], -1, 600'000);
            else if (f.size()==11 && f.starts_with("ad_rank") && f.ends_with("_bp") && f[7]>='1' && f[7]<='6')
                ok = num(sk.exact_ad_bp[f[7]-'1'], -1, 1'000'000);
            else if (f.size()==17 && f.starts_with("bonus_ad_rank") && f.ends_with("_bp") && f[13]>='1' && f[13]<='6')
                ok = num(sk.exact_bonus_ad_bp[f[13]-'1'], -1, 1'000'000);
            else if (f.size()==11 && f.starts_with("ap_rank") && f.ends_with("_bp") && f[7]>='1' && f[7]<='6')
                ok = num(sk.exact_ap_bp[f[7]-'1'], -1, 1'000'000);
            else if (f == "caster_hp_bp") ok = num(sk.caster.hp, 0, 100'000);
            else if (f == "caster_bonus_hp_bp") ok = num(sk.caster.bonus_hp, 0, 100'000);
            else if (f == "caster_armour_bp") ok = num(sk.caster.armour, 0, 100'000);
            else if (f == "caster_bonus_armour_bp") ok = num(sk.caster.bonus_armour, 0, 100'000);
            else if (f == "caster_mr_bp") ok = num(sk.caster.mr, 0, 100'000);
            else if (f == "caster_bonus_mr_bp") ok = num(sk.caster.bonus_mr, 0, 100'000);
            else if (f == "caster_hp_rank_bp") ok = num(sk.caster.hp_rank, -100'000, 100'000);
            else if (f == "caster_bonus_hp_rank_bp") ok = num(sk.caster.bonus_hp_rank, -100'000, 100'000);
            else if (f == "recovery_field") ok = num(sk.recovery_field, 0, 1);
            else if (f == "keep_windup") ok = num(sk.keep_windup, 0, 1);
            else if (f == "field_silence") ok = num(sk.field_silence, 0, 1);
            else if (f == "charge_haste") ok = num(sk.charge_haste, 0, 1);
            else if (f == "empower_refresh_on_use") ok = num(sk.empower_refresh_on_use, 0, 1);
            else if (f == "cooldown_from_first") ok = num(sk.cooldown_from_first, 0, 1);
            else if (f=="charge_ms_rank") ok = num(sk.charge_ms_rank, -600'000, 600'000);
            else if (f=="charges_rank") ok = num(sk.charges_rank, 0, 8);
            else if (f=="hp_cost") ok = num(sk.hp_cost, 0, 10'000);
            else if (f=="hp_cost_rank") ok = num(sk.hp_cost_rank, -10'000, 10'000);
            else if (f=="hp_cost_max_pct") ok = num(sk.hp_cost_max_pct, 0, 100);
            else if (f=="hp_cost_current_pct") ok = num(sk.hp_cost_current_pct, 0, 100);
            else if (f=="hp_cost_ad") ok = num(sk.hp_cost_ad, 0, 1000);
            else if (f=="hp_min_pct") ok = num(sk.hp_min_pct, 0, 100);
            // [U-468] while learned: e.learned.omnivamp = 1600, e.learned_rank.omnivamp = 200 (names: kStatKeyNames)
            else if (f.starts_with("learned.") || f.starts_with("learned_rank.")) {
                const bool per = f.starts_with("learned_rank.");
                const std::string stat = f.substr(per ? 13 : 8);
                int key = -1;
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (stat == kStatKeyNames[i]) key = i;
                if (key < 0) return std::format("line {}: unknown stat '{}'", n, stat);
                SkillDef::Learned* slot = nullptr;
                for (auto& l : sk.learned)
                    if (l.key == StatKey(key) || (!slot && l.key == StatKey::Count)) slot = l.key == StatKey(key) ? &l : slot ? slot : &l;
                for (auto& l : sk.learned)
                    if (l.key == StatKey(key)) slot = &l;
                if (!slot) return std::format("line {}: max 3 learned stats per skill", n);
                slot->key = StatKey(key);
                if (!v.empty() && v.back() == '%') {  // [U-482] "+30%" = 30 % more of that stat (not of this line's old value)
                    const std::optional<NumExpr> e = parse_num_expr(v.substr(0, v.size() - 1));
                    if (!e) return std::format("line {}: '{}' is not a percentage", n, v);
                    slot->pct = true;
                    (per ? slot->per_rank : slot->base) = std::int32_t(std::llround(std::clamp(e->v, -1000.0, 1000.0) * 100));
                } else {
                    ok = per ? num(slot->per_rank, -100'000, 100'000) : num(slot->base, -100'000, 100'000);
                }
            }
            else if (f == "geo" || f == "sweet_zone") {  // [U-461][U-462] shape rule / where the sweet spot is
                const std::string_view* names = f == "geo" ? kGeos : kZones;
                const int cnt = f == "geo" ? int(std::size(kGeos)) : int(std::size(kZones));
                int e = -1;
                for (int i = 0; i < cnt; ++i)
                    if (names[i] == v) e = i;
                if (e < 0) return std::format("line {}: unknown {} '{}'", n, f, v);
                if (f == "geo") sk.geo = Geo(e);
                else sk.sweet_zone = SweetZone(e);
            }
            else if (f == "hits" || f == "dash_units" || f == "dash_terrain") {
                // [U-311][U-472] which units it can hit: hits = Minion SiegeMinion SuperMinion (empty = all)
                // [U-618] which units a dash goes through: dash_units = Minion Champion (empty = none); what it goes over: dash_terrain = Walls Trees Cliffs
                const bool terrain = f == "dash_terrain";
                int bits = f != "hits" && v == "Usual" ? -1 : 0;  // [U-769] Usual: as without the line
                std::string word;
                std::istringstream ws(std::string{v});
                while (bits >= 0 && ws >> word) {
                    if (!word.empty() && word.back() == ',') word.pop_back();
                    const int e = terrain ? enum_of(kCollLayers, word) : enum_of(kUnitCats, word);
                    if (e < 0)
                        return terrain ? std::format("line {}: unknown terrain '{}' (Cliffs Trees Walls)", n, word)
                                       : std::format("line {}: unknown unit kind '{}' (Champion Minion SiegeMinion SuperMinion Monster EpicMonster Turret Inhibitor Shrine)", n, word);
                    bits |= 1 << e;
                }
                if (f == "hits") sk.hits = std::uint16_t(bits);
                else if (terrain) sk.dash_terrain = std::int8_t(bits);
                else sk.dash_units = std::int16_t(bits);
            }
            else if (f == "inner") ok = num(sk.inner, 0, 2'000);
            else if (f == "ap") ok = num(sk.ap, 0, 1'000);        // [U-475] % of ability power
            else if (f == "dmg_type") {  // [U-492] Normal / True / Absolute
                const int e = enum_of(kDmgTypes, v);
                if (e < 0) return std::format("line {}: dmg_type = Normal / True / Absolute", n);
                sk.dmg_type = std::uint8_t(e);
            }
            else if (f == "true_pct") ok = num(sk.true_pct, 0, 100);
            else if (f == "scepter_dmg_pct") ok = num(sk.scepter_dmg_pct, 0, 500);  // [U-478]
            else if (f == "scepter_cd_pct") ok = num(sk.scepter_cd_pct, 0, 90);
            else if (f == "dispel") ok = num(sk.dispel, 0, 2);   // [U-476] 1 basic, 2 strong
            else if (f == "sweet_size") ok = num(sk.sweet_size, 0, 100);
            else if (f == "tether_ms") ok = num(sk.tether_ms, 0, 10'000);  // [U-456] chains
            else if (f == "tether_radius") ok = num(sk.tether_radius, 0, 3'000);
            else if (f == "pull") ok = num(sk.pull, 0, 3'000);
            else if (f == "cc2_ms") ok = num(sk.cc2_ms, 0, 20'000);
            else if (f == "cc2_ms_rank") ok = num(sk.cc2_ms_rank, -20'000, 20'000);
            else if (f == "tether_follow") ok = num(sk.tether_follow, 0, 1);
            else if (f == "tether_pulses") ok = num(sk.tether_pulses, 0, 32);
            else if (f == "buff_attack_pct") ok = num(sk.buff_attack_pct, 0, 500);  // [U-456] Transform
            else if (f == "buff_heal_pct") ok = num(sk.buff_heal_pct, 0, 500);
            // [U-459] the look on the exact hitbox: vis.colour = ff3020, vis.glow / fill / particles 0..255, trail 0..11 … ([U-763] look_key)
            else if (f.starts_with("vis.") && look_key(sk.vis, std::string_view(f).substr(4))) {
                if (bad_colour) return std::format("line {}: a colour is 6 hex digits (ff3020)", n);
            }
            else if (f == "sweet_from") ok = num(sk.sweet_from, 0, 100);       // [U-510]
            else if (f == "key_loop_ms") ok = num(sk.key_loop_ms, 0, 60'000);
            else if (f == "key_count") ok = num(sk.nkeys, 0, 6);  // [U-707] fewer keys than the copied skill had (the maker's "Remove the last key")
            else if (f == "look.key_count") ok = num(sk.look_nkeys, 0, 6);  // [U-726] the look script's
            else if ((f.size() == 4 && f.starts_with("key") && f[3] >= '1' && f[3] <= '6') ||
                     (f.size() == 9 && f.starts_with("look.key") && f[8] >= '1' && f[8] <= '6')) {  // w.key1 = at size length turn forward
                const bool look = f.starts_with("look.");  // [U-726] look.key1: the look script's keys (on top of the hitbox)
                std::istringstream ws{std::string(v)};
                int at = 0, size = 100, len = 100, rot = 0, fwd = 0;
                if (!(ws >> at >> size)) return std::format("line {}: write at% size% [length%] [turn] [forward]", n);
                len = size;
                ws >> len >> rot >> fwd;
                const std::size_t ki = std::size_t(std::clamp(f.back() - '1', 0, 5));  // (1 … 6, checked above)
                (look ? sk.look_keys : sk.keys)[ki] = {std::uint8_t(std::clamp(at, 0, 100)), std::int16_t(std::clamp(size, 0, 1000)), std::int16_t(std::clamp(len, 0, 1000)),
                                                       std::int16_t(std::clamp(rot, -3600, 3600)), std::int16_t(std::clamp(fwd, -3000, 3000))};
                std::uint8_t& nk = look ? sk.look_nkeys : sk.nkeys;
                nk = std::uint8_t(std::max<int>(nk, int(ki) + 1));
            }
            else if (f == "script" || f == "look.script") {  // [U-726] a named script for the hitbox / the look: script = grows
                const NamedScript* ns = named_script(v);
                if (!ns) return std::format("line {}: {} = grows / shrinks / sweeps / pulses / appears", n, f);
                const bool look = f == "look.script";
                std::ranges::copy(ns->keys, (look ? sk.look_keys : sk.keys).begin());
                (look ? sk.look_nkeys : sk.nkeys) = ns->n;
                if (ns->loop_ms > 0) sk.key_loop_ms = ns->loop_ms;  // (one clock for the look and the hitbox)
            }
            else if (f == "poly") {  // w.poly = 100,0 40,60 -80,60 … (forward,side in % of the radius, at most 12 corners)
                std::istringstream ws{std::string(v)};
                std::string pt;
                sk.npoly = 0;
                while (ws >> pt && sk.npoly + 1 < sk.poly.size()) {
                    const auto cm = pt.find(',');
                    if (cm == std::string::npos) return std::format("line {}: corners are forward,side", n);
                    sk.poly[sk.npoly++] = std::int8_t(std::clamp(std::atoi(pt.c_str()), -127, 127));
                    sk.poly[sk.npoly++] = std::int8_t(std::clamp(std::atoi(pt.c_str() + cm + 1), -127, 127));
                }
            }
            else if (f == "needs") {  // [U-510] what it relies on: needs = Mud Earth … (kNeedNames)
                sk.needs = 0;
                std::string word;
                std::istringstream ws{std::string(v)};
                while (ws >> word) {
                    const int e = enum_of(kNeedNames, word);
                    if (e < 0) return std::format("line {}: unknown need '{}' (Earth Water Mud Rock Ice Lava Tree Night Day Metal Fire)", n, word);
                    sk.needs |= std::uint16_t(1u << e);
                }
            }
            else if (f == "needs_range") ok = num(sk.needs_range, 32, 3'000);
            else if (f == "light_ms") ok = num(sk.light_ms, 0, 60'000);
            else if (const int st = read_stack_key(sk.stack, f, v)) {  // [U-739] same_source other_source max_stacks source_is values
                if (st == 2)
                    return std::format("line {}: {} = {}", n, k, f == "max_stacks" ? "0 … 99" : f == "source_is" ? "Usual / Unit / Skill"
                                                                : f == "values" ? "Usual / Add / Multiply / MultiplyPct / Diminishing"
                                                                                : "Usual / Refresh / Extend / Add / Strongest / Newest / First / Never");
            }
            else if (f == "cc_rule") {  // [U-524] (the older key: 1 adds the times = Extend, 2 starts the time again = Refresh)
                std::uint8_t c = 0;
                ok = num(c, 0, 2);
                if (ok && c) sk.stack.same = sk.stack.other = c == 1 ? Stack::Extend : Stack::Refresh;
            }
            else if (f == "sleep_delay_ms") ok = num(sk.sleep_delay_ms, 0, 8'000);
            else if (f == "drowsy_slow") ok = num(sk.drowsy_slow, 0, 95);
            else if (f == "grapple") ok = num(sk.grapple, 0, 3);
            else if (f == "grapple_speed") ok = num(sk.grapple_speed, 100, 6'000);
            else if (f == "pin_range") ok = num(sk.pin_range, 0, 2'000);
            else if (f == "dent") ok = num(sk.dent, 0, 2);  // [U-352]
            else if (f == "surf") ok = num(sk.surf, 0, 1);  // [U-556]
            else if (f == "follow") ok = num(sk.follow, 0, 1);
            else if (f == "twist") ok = num(sk.twist, -360, 360);  // [U-561]
            else if (f == "twist_in") ok = num(sk.twist_in, 0, 400);
            else if (f == "pin_ms") ok = num(sk.wall_cc_ms, 0, 10'000);  // ([U-614] the pin ends in the wall slam)
            else if (f == "cc_sweet_only") ok = num(sk.cc_sweet_only, 0, 1);  // [U-539]
            else if (f == "shield_break") ok = num(sk.shield_break, 0, 100);    // [U-612]
            else if (f == "pull_to") ok = num(sk.pull_to, 0, 3);                // [U-600] ([U-614] 3 = a flip over me)
            else if (f == "drop_ms") ok = num(sk.drop_ms, 0, 120'000);          // [U-599] things left on the ground
            else if (f == "drop_refund_ms") ok = num(sk.drop_refund_ms, -1, 600'000);
            else if (f == "drop_radius") ok = num(sk.drop_radius, 8, 400);
            else if (f == "drop_pick") ok = num(sk.drop_pick, 0, 15);
            else if (f == "mark") ok = num(sk.mark, 0, 255);                    // [U-622]
            else if (f == "mark_use") ok = num(sk.mark_use, 0, 255);
            else if (f == "mark_ms") ok = num(sk.mark_ms, 0, 60'000);
            else if (f == "mark_dmg_pct") ok = num(sk.mark_dmg_pct, 0, 1'000);
            else if (f == "mark_dash") {  // [U-602] older key: the row {mark <its mark> : dash_to} (added after the last line)
                std::int32_t b = 0;
                ok = num(b, 0, 1);
                std::erase_if(old_rows, [&](const OldRow& r) { return r.sk == &sk && r.dash; });
                if (b) old_rows.push_back({&sk, true, StatusKind::Count});
            }
            else if (f.size() == 3 && f.starts_with("if") && f[2] >= '1' && f[2] <= '4') {  // [U-602] w.if1 = [not] <condition> [value] : <effect> [amount]
                if (v.empty() || v == "none") sk.conds[std::size_t(f[2] - '1')] = {};
                else if (const std::string err = parse_cond(v, sk.conds[std::size_t(f[2] - '1')]); !err.empty()) return std::format("line {}: {}", n, err);
            }
            else if (f == "scale") {  // [U-607] w.scale = moon 2.5 50
                if (const std::string err = parse_scale(v, sk); !err.empty()) return std::format("line {}: {}", n, err);
            }
            else if (f == "ground_mark") ok = num(sk.ground_mark, 0, 255);  // [U-603]
            else if (f == "ground_ms") ok = num(sk.ground_ms, 0, 600'000);
            else if (f == "ground_ms_rank") ok = num(sk.ground_ms_rank, -60'000, 60'000);
            else if (f == "ground_radius") ok = num(sk.ground_radius, 0, 2'000);
            else if (f == "stat1" || f == "stat2") {  // [U-614] w.stat1 = defence -20% 4000 [hit|self|steal] [x3]
                SkillDef::StatChange& c = sk.stat_changes[std::size_t(f[4] - '1')];
                std::istringstream ws{std::string(v)};
                std::string stat, val, word;
                std::int32_t ms = 0;
                if (!(ws >> stat >> val >> ms)) return std::format("line {}: write stat value[%] ms [hit|self|steal] [xN]", n);
                c = {};
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (stat == kStatKeyNames[i]) c.key = StatKey(i);
                if (c.key == StatKey::Count) return std::format("line {}: unknown stat '{}'", n, stat);
                c.pct = !val.empty() && val.back() == '%';
                const std::optional<NumExpr> e = parse_num_expr(c.pct ? val.substr(0, val.size() - 1) : val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                c.value = std::int32_t(std::llround(std::clamp(e->v, -100'000.0, 100'000.0) * 100));
                c.ms = std::clamp(ms, 0, 120'000);
                while (ws >> word)
                    if (word == "hit") c.how = 0;
                    else if (word == "self") c.how = 1;
                    else if (word == "steal") c.how = 2;
                    else if (word.size() > 1 && word[0] == 'x') c.stacks = std::uint8_t(std::clamp(std::atoi(word.c_str() + 1), 1, 50));
                    else return std::format("line {}: unknown word '{}' (hit, self, steal, xN)", n, word);
            }
            else if (f == "self_cc_ms") ok = num(sk.self_cc_ms, 0, 60'000);
            else if (f == "refund_ms") {  // [U-614] older key: the same as the cooldown reset of [U-621] (−1 = all of it)
                std::int32_t ms = 0;
                ok = num(ms, -1, 600'000);
                if (ok) sk.cd_reset_pct = std::int16_t(ms < 0 ? 100 : 0), sk.cd_reset_ms = std::max(0, ms), sk.cd_reset_if = sk.cd_reset_if ? sk.cd_reset_if : 1;
            } else if (f == "refund_on") {  // … 0 an enemy hit, 1 a champion hit, 2 a kill
                int on = 0;
                ok = num(on, 0, 2);
                if (ok) sk.cd_reset_if = std::uint8_t(on + 1);
            }
            else if (f == "auto_mode") ok = num(sk.auto_mode, 0, 5);            // [U-614] attacks / states / resources (coreB)
            else if (f == "auto_mode_ms") ok = num(sk.auto_mode_ms, 0, 120'000);
            else if (f == "proc_every") ok = num(sk.proc_every, 0, 20);
            else if (f == "proc_counts") ok = num(sk.proc_counts, 0, 3);
            else if (f == "proc_window_ms") ok = num(sk.proc_window_ms, 0, 60'000);
            else if (f == "proc_same_target") { std::int32_t b = 0; ok = num(b, 0, 1); sk.proc_same_target = b != 0; }
            else if (f == "empower_hits") ok = num(sk.empower_hits, 0, 20);
            else if (f == "empower_pct") ok = num(sk.empower_pct, 0, 1'000);
            else if (f == "empower_dmg") ok = num(sk.empower_dmg, 0, 10'000);
            else if (f == "empower_ms") ok = num(sk.empower_ms, 0, 60'000);
            else if (f == "empower_range") ok = num(sk.empower_range, 0, 1'000);
            else if (f == "empower_cc") { std::int32_t b = 0; ok = num(b, 0, 1); sk.empower_cc = b != 0; }
            else if (f == "empower_max") ok = num(sk.empower_max, 0, 9);
            else if (f == "charge_on") ok = num(sk.charge_on, 0, 31);
            else if (f == "charge_up_ms") ok = num(sk.charge_up_ms, 0, 10'000);
            else if (f == "charge_range_pct") ok = num(sk.charge_range_pct, 10, 1'000);
            else if (f == "charge_dmg_pct") ok = num(sk.charge_dmg_pct, 0, 1'000);
            else if (f == "charge_cc_full") { std::int32_t b = 0; ok = num(b, 0, 1); sk.charge_cc_full = b != 0; }
            else if (f == "empower_skills") ok = num(sk.empower_skills, 0, 10);
            else if (f == "empower_skill_pct") ok = num(sk.empower_skill_pct, 0, 1'000);
            else if (f == "empower_skill_size") ok = num(sk.empower_skill_size, 0, 500);
            else if (f == "empower_skill_ms") ok = num(sk.empower_skill_ms, 0, 60'000);
            else if (f == "empower_slots") ok = num(sk.empower_slots, 0, 511);
            else if (f.starts_with("isolated")) {  // [U-614] older keys: condition rows (after the last line)
                auto it = std::ranges::find(old_iso, &sk, &OldIso::sk);
                if (it == old_iso.end()) it = old_iso.insert(old_iso.end(), OldIso{&sk});
                if (f == "isolated") ok = num(it->mode, 0, 2);
                else if (f == "isolated_pct") ok = num(it->pct, 0, 1'000);
                else if (f == "isolated_range") ok = num(it->range, 0, 3'000);
                else if (f == "isolated_cc") ok = num(it->cc, 0, 1);
                else return std::format("line {}: unknown key '{}'", n, k);
            }
            else if (f == "true_sight") ok = num(sk.true_sight, 0, 3'000);
            else if (f == "true_sight_ms") ok = num(sk.true_sight_ms, 0, 120'000);
            else if (f == "reveal_ms") ok = num(sk.reveal_ms, 0, 60'000);
            // [sec-vision] [U-688] stealth, camouflage, ally camouflage, true sight shows, traps, the side of a point-and-click skill
            else if (f == "stealth") {  // 0 / none, 1 / invisible, 2 / camouflage
                sk.stealth = v == "invisible" ? 1 : v == "camouflage" ? 2 : v == "none" ? 0 : 255;
                if (sk.stealth == 255) ok = num(sk.stealth, 0, 2);
            }
            else if (f == "stealth_ms") ok = num(sk.stealth_ms, 0, 600'000);
            else if (f == "stealth_wait_ms") ok = num(sk.stealth_wait_ms, 0, 60'000);
            else if (f == "stealth_rules") ok = num(sk.stealth_rules, 0, 15);
            else if (f == "camo_r") ok = num(sk.camo_r, 0, 3'000);
            else if (f == "stealth_leap") ok = num(sk.stealth_leap, 0, 1'500);
            else if (f == "veil") ok = num(sk.veil, 0, 1);
            else if (f == "veil_haste") ok = num(sk.veil_haste, 0, 200);
            else if (f == "true_sight_sees") ok = num(sk.true_sight_sees, 0, 15);
            else if (f == "trap_arm_ms") ok = num(sk.trap_arm_ms, 0, 30'000);
            else if (f == "trap_hits") ok = num(sk.trap_hits, 0, 50);
            else if (f == "trap_limit") ok = num(sk.trap_limit, 0, 50);
            else if (f == "target_side") {  // -1 / auto, 0 / enemy, 1 / ally, 2 / both, 3 / self
                sk.target_side = v == "auto" ? -1 : v == "enemy" ? 0 : v == "ally" ? 1 : v == "both" ? 2 : v == "self" ? 3 : -2;
                if (sk.target_side == -2) ok = num(sk.target_side, -1, 3);
            }
            else if (f == "ally_mobility_shield") ok = num(sk.ally_mobility_shield, 0, 3);
            else if (f == "ally_shield_amp_pct") ok = num(sk.ally_shield_amp_pct, 0, 200);
            else if (f == "ally_shield_threshold_pct") ok = num(sk.ally_shield_threshold_pct, 0, 99);
            else if (f == "ally_hit_charges") ok = num(sk.ally_hit_charges, 0, 12);
            else if (f == "ally_hit_slow_ap") ok = num(sk.ally_hit_slow_ap, 0, 100);
            else if (f == "ball_defence") ok = num(sk.ball_defence, 0, 100);
            else if (f == "ally_cc_ms") ok = num(sk.ally_cc_ms, 0, 60'000);
            else if (f == "ally_cc_val") ok = num(sk.ally_cc_val, 0, 100'000);
            else if (f == "coins_on_kill") ok = num(sk.coins_on_kill, 0, 1'000);
            else if (f == "upgrade_cost") ok = num(sk.upgrade_cost, 0, 10'000);
            else if (f == "upgrade_max") ok = num(sk.upgrade_max, 0, 10);
            else if (f == "upgrade_pct") ok = num(sk.upgrade_pct, 0, 500);
            else if (f == "upgrade_cd_pct") ok = num(sk.upgrade_cd_pct, 0, 50);
            else if (f == "gold_give") ok = num(sk.gold_give, 0, 5'000);
            else if (f == "gold_own") { std::int32_t b = 0; ok = num(b, 0, 1); sk.gold_own = b != 0; }
            else if (f == "xp_on_hit") ok = num(sk.xp_on_hit, 0, 5'000);
            else if (f == "echo_pct") ok = num(sk.echo_pct, 0, 1'000);
            else if (f == "echo_ms") ok = num(sk.echo_ms, 0, 30'000);
            else if (f == "echo_pop") { std::int32_t b = 0; ok = num(b, 0, 1); sk.echo_pop = b != 0; }
            else if (f == "cuts_bushes") { std::int32_t b = 0; ok = num(b, 0, 1); sk.cuts_bushes = b != 0; }
            else if (f == "zone") ok = num(sk.zone, 0, 2);
            else if (f == "bush_ms") ok = num(sk.bush_ms, 0, 120'000);
            else if (f == "trap_ms") ok = num(sk.trap_ms, 0, 600'000);
            else if (f == "chance1" || f == "chance2") ok = num(sk.chances[std::size_t(f[6] - '1')].pct, 0, 100);  // [U-588] % chance …
            else if (f == "chance1_on" || f == "chance2_on") ok = num(sk.chances[std::size_t(f[6] - '1')].on, 0, kFxAll);  // … of these effects (kFx… bits)
            else if (f == "chance_off") ok = num(sk.chance_off, 0, 1);  // [U-591] chances not allowed: 0 never, 1 always
            else if (f == "unavoidable") ok = num(sk.unavoidable, 0, 100);  // [U-588] % of the damage that cannot be evaded
            else if (f == "crit") ok = num(sk.crit, 0, 2);            // [U-590] 0 can crit, 1 never, 2 only the sweet spot
            else if (f == "crit_pct") ok = num(sk.crit_pct, 0, 1'000);  // [U-590] its own crit damage % (0 = the caster's)
            // [U-614] coreA: movement / terrain / objects
            else if (f == "path_ms") ok = num(sk.path_ms, 0, 10'000);  // (the walked path is kept 10 s)
            else if (f == "path_use") ok = num(sk.path_use, 0, 2);
            else if (f == "trail_ms") ok = num(sk.trail_ms, 0, 60'000);
            else if (f == "no_dash") ok = num(sk.no_dash, 0, 31);
            else if (f == "drop_fly_ms") ok = num(sk.drop_fly_ms, 0, 10'000);
            else if (f == "drop_ahead") ok = num(sk.drop_ahead, -2'000, 2'000);
            else if (f == "drop_buff") {
                const int e2 = status_index(v);
                if (e2 < 0) return std::format("line {}: unknown status '{}'", n, v);
                sk.drop_buff = v == "None" ? StatusKind::Count : StatusKind(e2);
            }
            else if (f == "drop_buff_ms") ok = num(sk.drop_buff_ms, 0, 60'000);
            else if (f == "drop_buff_val") ok = num(sk.drop_buff_val, 0, 100'000);
            else if (f == "hold_ms" || f == "hold_pct" || f == "hold_max") {  // [U-614] older keys: holding = empowered autoattacks
                ok = f == "hold_ms" ? num(sk.empower_ms, 0, 120'000) : f == "hold_pct" ? num(sk.empower_pct, 0, 1'000) : num(sk.empower_max, 1, 9);
                if (sk.empower_hits == 0) sk.empower_hits = 1;
            }
            else if (f == "knock_from") ok = num(sk.knock_from, 0, 2);
            else if (f == "carry_ms") ok = num(sk.carry_ms, 0, 10'000);
            else if (f == "kick") ok = num(sk.kick, 0, 3'000);
            else if (f == "kick_pct") ok = num(sk.kick_pct, 0, 1'000);
            else if (f == "kick_up_ms") ok = num(sk.kick_up_ms, 0, 5'000);
            else if (f == "kick_bodies") ok = num(sk.kick_bodies, 0, 3);
            else if (f == "wall_cc") {
                const int e2 = status_index(v);
                if (e2 < 0) return std::format("line {}: unknown crowd control '{}'", n, v);
                sk.wall_cc = v == "None" ? StatusKind::Count : StatusKind(e2);
            }
            else if (f == "wall_cc_ms") ok = num(sk.wall_cc_ms, 0, 10'000);
            else if (f == "wall_dmg_pct") ok = num(sk.wall_dmg_pct, 0, 1'000);
            else if (f == "barrier") ok = num(sk.barrier, 0, 2);
            else if (f == "barrier_blocks") ok = num(sk.barrier_blocks, 0, 15);
            else if (f == "barrier_elems") ok = num(sk.barrier_elems, 0, 31);
            else if (f == "pass_walls") ok = num(sk.pass_walls, 0, 31);
            else if (f == "phase_ms") ok = num(sk.phase_ms, 0, 30'000);
            else if (f == "wall_hit_pct") ok = num(sk.wall_hit_pct, 0, 2'000);
            else if (f == "summon") ok = num(sk.summon, 0, 8);
            else if (f == "summon_look") {  // ([fin-kits] 16 … 18: soldier, tentacle, sapling) [avl-b3] [U-719] any index of World kMobNameList (it
                // was held to 18 before: a higher number became a sapling), or its name (summon_look = Fang)
                const auto it = std::ranges::find(kMobNameList, v);
                if (it != std::end(kMobNameList) && it != std::begin(kMobNameList)) sk.summon_look = std::uint8_t(it - std::begin(kMobNameList));
                else ok = num(sk.summon_look, 0, int(std::size(kMobNameList)) - 1);
            }
            else if (f == "summon_ms") ok = num(sk.summon_ms, 0, 120'000);
            else if (f == "summon_hp") ok = num(sk.summon_hp, 0, 100'000);
            else if (f == "summon_atk") ok = num(sk.summon_atk, 0, 10'000);
            else if (f == "summon_pct") ok = num(sk.summon_pct, 1, 200);
            else if (f == "clone") ok = num(sk.clone, 0, 1);
            else if (f == "ball") ok = num(sk.ball, 0, 7);
            else if (f == "ground_elem") ok = num(sk.ground_elem, 0, 1);
            else if (f == "ground_elem_ms") ok = num(sk.ground_elem_ms, 0, 60'000);
            else if (f == "vanish_ms") ok = num(sk.vanish_ms, 0, 10'000);
            else if (f == "vanish_range") ok = num(sk.vanish_range, 0, 3'000);
            else if (f == "enter") ok = num(sk.enter, 0, 3);
            else if (f == "revive") ok = num(sk.revive, 0, 3);  // ([sec-roles] 3: alive, rising)
            else if (f == "revive_ms") ok = num(sk.revive_ms, 0, 30'000);
            else if (f == "revive_hp_pct") ok = num(sk.revive_hp_pct, 1, 100);
            // [U-614] Dota-like / Smite-like sections (worker dota)
            else if (f == "steal") ok = num(sk.steal, 0, 4);
            else if (f == "steal_to") ok = num(sk.steal_to, 0, 9);
            else if (f == "steal_ms") ok = num(sk.steal_ms, 0, 600'000);
            else if (f == "steal_once") ok = num(sk.steal_once, 0, 1);  // [U-614]
            else if (f == "roll_lo") ok = num(sk.roll_lo, 0, 1'000);
            else if (f == "roll_hi") ok = num(sk.roll_hi, 0, 1'000);
            else if (f == "roll_cc") ok = num(sk.roll_cc, 0, 2);
            else if (f == "multicast_pct") ok = num(sk.multicast_pct, 0, 100);
            else if (f == "multicast_max") ok = num(sk.multicast_max, 0, 5);
            else if (f == "immune_ms") ok = num(sk.immune_ms, 0, 30'000);
            else if (f == "immune_less_ms") ok = num(sk.immune_less_ms, 0, 30'000);
            else if (f == "immune_min_ms") ok = num(sk.immune_min_ms, 0, 30'000);
            else if (f == "attach") ok = num(sk.attach, 0, 2);
            else if (f == "attach_range") ok = num(sk.attach_range, 100, 3'000);
            else if (f == "attach_share") ok = num(sk.attach_share, 0, 100);
            else if (f == "aura") ok = num(sk.aura, 0, 3'000);
            else if (f == "mana_burn") ok = num(sk.mana_burn, 0, 5'000);
            else if (f == "mana_burn_pct") ok = num(sk.mana_burn_pct, 0, 1'000);
            else if (f == "ward") { std::int32_t b = 0; ok = num(b, 0, 1); sk.ward = b != 0; }
            // [U-589 … U-614] League section worker
            else if (f == "execute_pct") ok = num(sk.execute_pct, 0, 100);
            else if (f == "execute_sweet") ok = num(sk.execute_sweet, 0, 1);
            else if (f == "devour") ok = num(sk.devour, 0, 3);
            else if (f == "devour_ms") ok = num(sk.devour_ms, 0, 15'000);
            else if (f == "brittle_pct") ok = num(sk.brittle_pct, 0, 100);
            else if (f == "borrow") ok = num(sk.borrow, 0, 4), old_borrow.push_back(&sk);  // ([U-614] 1 = skill stealing: after the last line; [avl-b4] 4 = what I saw)
            else if (f == "borrow_ms") ok = num(sk.borrow_ms, 0, 180'000);
            else if (f == "disguise_ms") ok = num(sk.disguise_ms, 0, 120'000);
            else if (f == "grant_ms") ok = num(sk.grant_ms, 0, 180'000);
            else if (f == "bailout_ms") ok = num(sk.bailout_ms, 0, 15'000);
            else if (f == "team_radius") ok = num(sk.team_radius, 0, 3'000);
            else if (f == "reveal_all_ms") ok = num(sk.reveal_all_ms, 0, 30'000);
            else if (f == "cycle_ms") ok = num(sk.cycle_ms, 0, 5'000);
            else if (f == "style_max") ok = num(sk.style_max, 0, 10);
            else if (f == "style_ms") ok = num(sk.style_ms, 0, 30'000);
            else if (f == "style_pct") ok = num(sk.style_pct, 0, 100);
            else if (f == "style_need") ok = num(sk.style_need, 0, 1);
            else if (f == "forge") ok = num(sk.forge, 0, 1);
            else if (f == "forge_anywhere") ok = num(sk.forge_anywhere, 0, 1);
            else if (f == "portal") ok = num(sk.portal, 0, 1);
            else if (f == "shroud") ok = num(sk.shroud, 0, 1);
            else if (f == "stack") {  // w.stack = health 50 (a permanent + of a stat for each kill)
                std::istringstream ws{std::string(v)};
                std::string stat, val;
                if (!(ws >> stat >> val)) return std::format("line {}: write stat value", n);
                sk.stack_key = StatKey::Count;
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (stat == kStatKeyNames[i]) sk.stack_key = StatKey(i);
                if (sk.stack_key == StatKey::Count && stat != "none") return std::format("line {}: unknown stat '{}'", n, stat);
                const std::optional<NumExpr> e = parse_num_expr(val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                sk.stack_value = std::int32_t(std::llround(std::clamp(e->v, -100'000.0, 100'000.0) * 100));
            }
            else if (f == "stack_size") ok = num(sk.stack_size, 0, 2'000);
            else if (f == "scepter_skill") sk.scepter_skill = v.empty() ? std::string_view{} : keep(v);  // [fin-sections] [U-657] a skill's name
            else if (f == "scepter_add") ok = num(sk.scepter_add, 0, 1);
            else if (f == "shard") ok = num(sk.shard, 0, 1);  // [sec-dota] [U-692] the Avatar Shard upgrades this skill
            else if (f == "shard_dmg_pct") ok = num(sk.shard_dmg_pct, 0, 500);
            else if (f == "shard_cd_pct") ok = num(sk.shard_cd_pct, 0, 90);
            else if (f == "item_stat") {  // [fin-sections] [U-614] e.g. w.item_stat = defence 3 (Smite-like: + per item carried)
                std::istringstream ws{std::string(v)};
                std::string stat, val;
                if (!(ws >> stat >> val)) return std::format("line {}: write stat value", n);
                sk.item_stat = StatKey::Count;
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (stat == kStatKeyNames[i]) sk.item_stat = StatKey(i);
                if (sk.item_stat == StatKey::Count && stat != "none") return std::format("line {}: unknown stat '{}'", n, stat);
                const std::optional<NumExpr> e = parse_num_expr(val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                sk.item_stat_value = std::int32_t(std::llround(std::clamp(e->v, -100'000.0, 100'000.0) * 100));
            }
            else if (f == "drain_pct") ok = num(sk.drain_pct, 0, 500);
            else if (f == "heal_taken_pct") ok = num(sk.heal_taken_pct, 0, 500);
            else if (f == "untargetable_ms") ok = num(sk.untargetable_ms, 0, 10'000);
            else if (f == "seek_pct") ok = num(sk.seek_pct, 0, 100);
            else if (f == "seek_haste") ok = num(sk.seek_haste, 0, 300);
            else if (f == "seek_who") ok = num(sk.seek_who, 0, 2);
            else if (f == "grit_pct") ok = num(sk.grit_pct, 0, 100);
            else if (f == "grit_use") ok = num(sk.grit_use, 0, 500);
            else if (f == "avenge") ok = num(sk.avenge, 0, 1);
            else if (f == "drop_heal_pct") ok = num(sk.drop_heal_pct, 0, 100);
            // [fin-kits] [U-614] marks set off by others or from a side, recasts, split / bouncing / returning projectiles, summons, evolution, map pickups
            else if (f == "mark_trigger") ok = num(sk.mark_trigger, 0, 15);
            else if (f == "mark_pop") ok = num(sk.mark_pop, 0, 30'000);
            else if (f == "mark_pop_lvl") ok = num(sk.mark_pop_lvl, 0, 3'000);
            else if (f == "mark_pop_hp") ok = num(sk.mark_pop_hp, 0, 10'000);
            else if (f == "mark_pop_heal") ok = num(sk.mark_pop_heal, 0, 500);
            else if (f == "mark_sides") {
                ok = num(sk.mark_sides, 0, 4);
                if (ok && sk.mark_sides != 0 && sk.mark_sides != 1 && sk.mark_sides != 4) return std::format("line {}: mark_sides = 0, 1 or 4", n);
            }
            else if (f == "pop_recast") ok = num(sk.pop_recast, 0, 1);
            else if (f == "split") ok = num(sk.split, 0, 1);
            else if (f == "split_deg") ok = num(sk.split_deg, 0, 180);
            else if (f == "split_pct") ok = num(sk.split_pct, 0, 500);
            else if (f == "split_range") ok = num(sk.split_range, 0, 5'000);
            else if (f == "bounce") ok = num(sk.bounce, 0, 10);
            else if (f == "bounce_range") ok = num(sk.bounce_range, 100, 3'000);
            else if (f == "returns") ok = num(sk.returns, 0, 1);
            else if (f == "terrain_blade") ok = num(sk.terrain_blade, 0, 1);
            else if (f == "empower_skill") ok = num(sk.empower_skill, 0, 1);
            else if (f == "return_true") ok = num(sk.return_true, 0, 1);
            else if (f == "recall_drops") ok = num(sk.recall_drops, 0, 1);
            else if (f == "summon_ai") ok = num(sk.summon_ai, 0, 3);
            else if (f == "summon_reach") ok = num(sk.summon_reach, 0, 3'000);
            else if (f == "summon_every_ms") ok = num(sk.summon_every_ms, 0, 60'000);
            else if (f == "summon_move") ok = num(sk.summon_move, 0, 1);
            else if (f == "summon_elem") ok = num(sk.summon_elem, 0, 1);         // [avl-b3] [U-719] E6 the summons attack with its element
            else if (f == "elem_all") ok = num(sk.elem_all, 0, 4);               // [avl-b3] [U-719] E10 one version per element …
            else if (f == "elem_all_pct") ok = num(sk.elem_all_pct, 0, 200);     // … each this % of the damage
            else if (f == "copy_elem_ms") ok = num(sk.copy_elem_ms, 0, 60'000);  // [avl-b3] [U-719] E10 a hit's element for my next skill
            else if (f == "evolve") {  // evolve = <stat> <value> (attack 180, ability_power 100, attack_speed 100%) or level <n>
                std::istringstream ws{std::string(v)};  // ([avl-b4] [U-719] E8 or chakra <n>: a level that counts in every rule set)
                std::string stat, val;
                if (!(ws >> stat >> val)) return std::format("line {}: write evolve = <stat> <value>, level <n> or chakra <n>", n);
                const std::optional<NumExpr> e = parse_num_expr(val.ends_with('%') ? val.substr(0, val.size() - 1) : val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                sk.evolve_stat = StatKey::Count, sk.evolve_at = 0, sk.evolve_level = 0;
                sk.chakra = stat == "chakra";
                if (stat == "level" || sk.chakra) {
                    sk.evolve_level = std::uint8_t(std::clamp(e->v, 1.0, 60.0));
                } else {
                    for (int i = 0; i < int(StatKey::Count); ++i)
                        if (stat == kStatKeyNames[i]) sk.evolve_stat = StatKey(i);
                    if (sk.evolve_stat == StatKey::Count) return std::format("line {}: unknown stat '{}'", n, stat);
                    // (stat_value units: 100 = 1 point / 1 %; attack speed is 100 % + the bonus, so "attack_speed 100%" = +100 %)
                    sk.evolve_at = std::int32_t(std::llround(std::clamp(e->v, -1'000'000.0, 1'000'000.0) * 100)) + (sk.evolve_stat == StatKey::AttackSpeed ? 10'000 : 0);
                }
            }
            else if (f == "pickup_ms") ok = num(sk.pickup_ms, 0, 600'000);
            else if (f == "pickup_at") ok = num(sk.pickup_at, 0, 1);
            else if (f == "pickup_max") ok = num(sk.pickup_max, 0, 20);
            else if (f == "bend_strength") ok = num(sk.bend_strength, 0, 2'000);  // [fin-bending] [U-314]
            else if (f == "snow_bend") ok = num(sk.snow_bend, 0, 1);            // [fin-bending] [U-247]
            else if (f == "fx_stack" || f == "fx_reapply" || f == "fx_source") {  // [fin-bending] [U-242] the older keys, as [U-739]'s rule
                std::uint8_t o = 0;
                ok = num(o, 0, f == "fx_source" ? 1 : f == "fx_stack" ? 6 : 5);
                StackRule& r = sk.stack;
                const auto both = [&](Stack h) { r.same = r.other = h; };
                if (!ok || o == 0) {
                } else if (f == "fx_source") {
                    r.by = kStackByThing;
                } else if (f == "fx_stack") {  // 1 add up, 2 multiply, 3 multiply %, 4 diminishing, 5 the strongest, 6 no stacking
                    if (o <= 4) both(Stack::Add), r.combine = Combine(o);
                    else both(o == 5 ? Stack::Strongest : Stack::First);
                } else if (o == 4) {  // per source: the same source refreshes, every other source its own
                    if (r.same != Stack::Add) r.same = Stack::Refresh;
                    r.other = Stack::Add;
                } else if (o != 1 || r.same != Stack::Add) {  // 1 refresh, 2 the first stays, 3 the newest replaces, 5 always a new stack
                    constexpr Stack kAs[] = {Stack::Usual, Stack::Refresh, Stack::First, Stack::Newest, Stack::Add, Stack::Add};
                    both(kAs[o]);
                }
            }
            else if (f == "base_dirs") {
                ok = num(sk.base_dirs, 0, 8);
                if (ok && sk.base_dirs != 0 && sk.base_dirs != 4 && sk.base_dirs != 8) return std::format("line {}: base_dirs = 0, 4 or 8", n);
            }
            else if (f == "self_cc_val") ok = num(sk.self_cc_val, 0, 100'000);
            else if (f == "cc_groups") {  // [U-614] a number, or names: Hard Movement … / WithCC Damaging … / Champions Skills …
                std::istringstream ws{std::string(v)};
                std::string word;
                sk.cc_groups = 0;
                while (ws >> word) {
                    int bit = -1;
                    for (const auto& list : {std::span<const char* const>(kCcGroupNames), std::span<const char* const>(kSpellGroupNames),
                                             std::span<const char* const>(kDrGroupNames), std::span<const char* const>(kSenseGroupNames)})  // ([U-614] senses)
                        for (std::size_t i = 0; i < list.size(); ++i)
                            if (word == list[i]) bit = int(i);
                    if (bit >= 0) sk.cc_groups |= std::uint16_t(1u << bit);
                    else if (std::all_of(word.begin(), word.end(), [](char c) { return c >= '0' && c <= '9'; }) && word.size() < 6)
                        sk.cc_groups |= std::uint16_t(std::stoi(word));
                    else return std::format("line {}: unknown group '{}'", n, word);
                }
            }
            else if (f == "heat") ok = num(sk.heat, 0, 9);                // [U-523]
            else if (f == "sweet_heat") ok = num(sk.sweet_heat, 0, 9);
            else if (f == "lock_ms") ok = num(sk.lock_ms, 0, 60'000);    // [U-347]
            else if (f == "lock_slots") ok = num(sk.lock_slots, 0, 511);
            else if (f == "cd_reset_if") ok = num(sk.cd_reset_if, 0, kCdResetOnCast);        // [U-621]
            else if (f == "cd_reset_pct") ok = num(sk.cd_reset_pct, 0, 100);
            else if (f == "cd_reset_ms") ok = num(sk.cd_reset_ms, 0, 600'000);
            else if (f == "cd_reset_floor_ms") ok = num(sk.cd_reset_floor_ms, 0, 600'000);
            else if (f == "duelist_era") {
                ok = num(sk.duelist_era, 0, 2601);
                switch (sk.duelist_era) {
                    case 0: case 308: case 511: case 705: case 812: case 813: case 903:
                    case 909: case 914: case 1102: case 1317: case 1412: case 2601: break;
                    default: ok = false;
                }
            }
            else if (f == "cd_reset_slots") ok = num(sk.cd_reset_slots, 0, 511);
            else if (f == "cd_reset_window_ms") ok = num(sk.cd_reset_window_ms, 0, 60'000);
            else if (f == "cd_reset_mark") {  // [U-602] older key: with cd_reset_if = 5, the row {status <it> : cd_reset}
                const int e = status_index(v);
                if (e < 0) return std::format("line {}: unknown status '{}'", n, v);
                std::erase_if(old_rows, [&](const OldRow& r) { return r.sk == &sk && !r.dash; });
                if (v != "None") old_rows.push_back({&sk, false, StatusKind(e)});
            }
            else if (f == "reach_height") ok = num(sk.reach_height, -1, 2'000);
            else if (f == "destroys_trees") ok = num(sk.destroys_trees, -1, 1);
            else if (f == "burns_ground") ok = num(sk.burns_ground, -1, 1);
            else if (f == "air_use") ok = num(sk.air_use, 0, 255);
            else if (f == "interrupt") ok = num(sk.interrupt, 0, 65'535);
            else if (f == "stop_on") ok = num(sk.stop_on, 0, 65'535);
            else if (f == "pass_on_kill") ok = num(sk.pass_on_kill, 0, 65'535);
            else if (f == "passive") {  // [U-510] an always-on passive of this skill
                const int e = enum_of(kPassives, v);
                if (e < 0) return std::format("line {}: unknown passive '{}'", n, v);
                sk.passive = PassiveId(e);
            }
            else if (f == "self_root_ms") ok = num(sk.self_root_ms, -1, 5'000);  // [U-434]
            else if (f == "charges") ok = num(sk.charges, 0, 9);               // [U-433]
            else if (f == "charge_ms") ok = num(sk.charge_ms, 0, 600'000);
            else if (f == "charge_gap_ms") ok = num(sk.charge_gap_ms, 0, 10'000);
            else if (f == "cost_first") ok = num(sk.cost_first, 0, 1);  // [U-746]
            // [U-416] passive procs with their own cooldown
            else if (f == "proc") ok = num(sk.proc, 0, kProcOnMobKill);  // ([U-594] 5 / 6: takedowns, kills; [U-694] 7: on-attack; [avl-b4] [U-719] 8: an ally's cc; [avl-b5] 9: my dash; [avl-b6] 10: momentum)
            else if (f == "attack_bolts") ok = num(sk.attack_bolts, 0, 6);  // [U-694]
            else if (f == "on_attack_pct") ok = num(sk.on_attack_pct, 0, 100);
            else if (f == "proc_cd_ms") ok = num(sk.proc_cd_ms, 0, 600'000);
            else if (f == "proc_dmg") ok = num(sk.proc_dmg, 0, 100'000);
            else if (f == "proc_dmg_growth") ok = num(sk.proc_dmg_growth, 0, 10000);
            else if (f == "proc_ad_pct") ok = num(sk.proc_ad_pct, 0, 500);
            else if (f == "proc_ad_growth") ok = num(sk.proc_ad_growth, 0, 500);
            else if (f == "proc_bonus_ad_pct") ok = num(sk.proc_bonus_ad_pct, 0, 500);
            else if (f == "proc_ap_pct") ok = num(sk.proc_ap_pct, 0, 500);
            else if (f == "proc_hp_growth_bp") ok = num(sk.proc_hp_growth_bp, 0, 10000);
            else if (f == "proc_hp_ap_bp") ok = num(sk.proc_hp_ap_bp, 0, 10000);
            else if (f == "proc_current_hp_bp") ok = num(sk.proc_current_hp_bp, 0, 10000);
            else if (f == "proc_nonchamp_cap") ok = num(sk.proc_nonchamp_cap, 0, 10000);
            else if (f == "proc_minion_pct") ok = num(sk.proc_minion_pct, 0, 500);
            else if (f == "proc_monster_pct") ok = num(sk.proc_monster_pct, 0, 500);
            else if (f == "proc_tower_pct") ok = num(sk.proc_tower_pct, 0, 500);
            else if (f == "proc_new_target") ok = num(sk.proc_new_target, 0, 1);
            else if (f == "proc_behind") ok = num(sk.proc_behind, 0, 1);
            else if (f == "proc_per_target") ok = num(sk.proc_per_target, 0, 1);
            else if (f == "proc_cc_growth_ms") ok = num(sk.proc_cc_growth_ms, 0, 10000);
            else if (f == "proc_heal_below") ok = num(sk.proc_heal_below, 0, 100);
            else if (f == "proc_heal_low_pct") ok = num(sk.proc_heal_low_pct, 0, 500);
            else if (f == "proc_heal_low_below") ok = num(sk.proc_heal_low_below, 0, 100);
            else if (f == "proc_heal_hp_growth_bp") ok = num(sk.proc_heal_hp_growth_bp, 0, 10000);
            else if (f == "proc_shield_growth100") ok = num(sk.proc_shield_growth100, 0, 60000);
            else if (f == "proc_shield_ap_pct") ok = num(sk.proc_shield_ap_pct, 0, 500);
            else if (f == "proc_shield_hp_pct") ok = num(sk.proc_shield_hp_pct, 0, 100);
            else if (f == "proc_shield_bonus_hp_pct") ok = num(sk.proc_shield_bonus_hp_pct, 0, 100);
            else if (f == "proc_shield_mana_pct") ok = num(sk.proc_shield_mana_pct, 0, 100);
            else if (f == "proc_shield_ms") ok = num(sk.proc_shield_ms, 0, 60000);
            else if (f == "proc_pct_max_hp") ok = num(sk.proc_pct_max_hp, 0, 10'000);
            else if (f == "proc_pct_max_hp_rank") ok = num(sk.proc_pct_max_hp_rank, 0, 10'000);
            else if (f == "proc_dot") ok = num(sk.proc_dot, 0, 100'000);
            else if (f == "proc_dot_rank") ok = num(sk.proc_dot_rank, 0, 100'000);
            else if (f == "proc_dot_bonus_ad_bp") ok = num(sk.proc_dot_bonus_ad_bp, 0, 100'000);
            else if (f == "proc_dot_ap_bp") ok = num(sk.proc_dot_ap_bp, 0, 100'000);
            else if (f == "proc_heal_pct") ok = num(sk.proc_heal_pct, 0, 1'000);
            else if (f == "ad_rank") ok = num(sk.ad_rank, 0, 500);
            else if (f == "bonus_ad_rank") ok = num(sk.bonus_ad_rank, 0, 500);
            else if (f == "ap_rank") ok = num(sk.ap_rank, 0, 500);
            else if (f == "self_stat1_rank") ok = num(sk.self_stat1_rank, 0, 100000);
            else if (f == "self_stat2_rank") ok = num(sk.self_stat2_rank, 0, 100000);
            else if (f == "self_stat1_ms_rank") ok = num(sk.self_stat1_ms_rank, 0, 10000);
            else if (f == "attack_range_growth") ok = num(sk.attack_range_growth, 0, 500);
            else if (f == "range_growth") ok = num(sk.range_growth, 0, 500);
            else if (f == "bonus_hp_per_ad") ok = num(sk.bonus_hp_per_ad, 0, 1000);
            else if (f == "defences_to_ad_pct") ok = num(sk.defences_to_ad_pct, 0, 100);
            else if (f == "bonus_hp_per_ap") ok = num(sk.bonus_hp_per_ap, 0, 1000);
            else if (f == "ap_to_hp_pct") ok = num(sk.ap_to_hp_pct, 0, 500);
            else if (f == "crit_multiplier") ok = num(sk.crit_multiplier, 0, 5);
            else if (f == "excess_crit_ad_pct") ok = num(sk.excess_crit_ad_pct, 0, 100);
            else if (f == "proc_mana_base100") ok = num(sk.proc_mana_base100, 0, 100000);
            else if (f == "proc_mana_growth100") ok = num(sk.proc_mana_growth100, 0, 100000);
            else if (f == "proc_mana_champion_pct") ok = num(sk.proc_mana_champion_pct, 0, 500);
            else if (f == "proc_also") ok = num(sk.proc_also, 0, 12);
            else if (f == "proc_target_below") ok = num(sk.proc_target_below, 0, 100);
            else if (f == "proc_skill_damage_only") ok = num(sk.proc_skill_damage_only, 0, 1);
            else if (f == "proc_champion_stack") ok = num(sk.proc_champion_stack, 0, 100);
            else if (f == "speed_amp_pct") ok = num(sk.speed_amp_pct, 0, 100);
            else if (f == "speed_amp_growth") ok = num(sk.speed_amp_growth, 0, 100);
            else if (f == "tower_haste_pct") ok = num(sk.tower_haste_pct, 0, 100);
            else if (f == "speed_ad_pct") ok = num(sk.speed_ad_pct, 0, 100);
            else if (f == "speed_ad_growth") ok = num(sk.speed_ad_growth, 0, 100);
            else if (f == "missing_as_bp") ok = num(sk.missing_as_bp, 0, 20000);
            else if (f == "missing_as_growth_bp") ok = num(sk.missing_as_growth_bp, 0, 20000);
            else if (f == "missing_ls_bp") ok = num(sk.missing_ls_bp, 0, 10000);
            else if (f == "missing_ls_growth_bp") ok = num(sk.missing_ls_growth_bp, 0, 10000);
            else if (f == "near_death_heal_bp") ok = num(sk.near_death_heal_bp, 0, 10000);
            else if (f == "near_death_growth_bp") ok = num(sk.near_death_growth_bp, 0, 10000);
            else if (f == "shared_xp_refund_pct") ok = num(sk.shared_xp_refund_pct, 0, 100);
            else if (f == "kill_gold_die") ok = num(sk.kill_gold_die, 0, 100);
            else if (f == "kill_skill_mana") ok = num(sk.kill_skill_mana, 0, 1000);
            else if (f == "kill_skill_mana_growth") ok = num(sk.kill_skill_mana_growth, 0, 1000);
            else if (f == "kill_mana_once") ok = num(sk.kill_mana_once, 0, 1000);
            else if (f == "kill_mana_once_rank") ok = num(sk.kill_mana_once_rank, 0, 1000);
            else if (f == "hit_stack_epic_pct") ok = num(sk.hit_stack_epic_pct, 0, 500);
            else if (f == "slow_per_100_ap") ok = num(sk.slow_per_100_ap, 0, 100);
            else if (f == "practice_slot") ok = num(sk.practice_slot, 0, 4);
            else if (f == "practice_ratio") ok = num(sk.practice_ratio, 0, 100);
            else if (f == "practice_crit_ratio") ok = num(sk.practice_crit_ratio, 0, 100);
            else if (f == "proc_champion_only") ok = num(sk.proc_champion_only, 0, 1);
            else if (f == "proc_skill_slot") ok = num(sk.proc_skill_slot, 0, 4);
            else if (f == "proc_cd_reduction") ok = num(sk.proc_cd_reduction, 0, 60000);
            else if (f == "proc_heal_growth100") ok = num(sk.proc_heal_growth100, 0, 30000);
            else if (f == "proc_attached_heal") ok = num(sk.proc_attached_heal, 0, 1);
            else if (f == "proc_speed") ok = num(sk.proc_speed, 0, 500);
            else if (f == "proc_speed_growth") ok = num(sk.proc_speed_growth, 0, 500);
            else if (f == "proc_speed_decay_ms") ok = num(sk.proc_speed_decay_ms, 0, 20000);
            else if (f == "proc_dot_total") ok = num(sk.proc_dot_total, 0, 10000);
            else if (f == "proc_dot_growth") ok = num(sk.proc_dot_growth, 0, 10000);
            else if (f == "proc_dot_hp_bp") ok = num(sk.proc_dot_hp_bp, 0, 10000);
            else if (f == "proc_dot_hp_ap_bp") ok = num(sk.proc_dot_hp_ap_bp, 0, 1000);
            else if (f == "proc_dot_camp_cap") ok = num(sk.proc_dot_camp_cap, 0, 10000);
            else if (f == "proc_dot_camp_growth") ok = num(sk.proc_dot_camp_growth, 0, 10000);
            else if (f == "proc_dot_tower_pct") ok = num(sk.proc_dot_tower_pct, 0, 100);
            else if (f == "proc_dot_stack_pct") ok = num(sk.proc_dot_stack_pct, 0, 100);
            else if (f == "proc_dot_stack_max") ok = num(sk.proc_dot_stack_max, 0, 20);
            else if (f == "proc_dot_heal_pct") ok = num(sk.proc_dot_heal_pct, 0, 100);
            else if (f == "proc_dot_death_heal_pct") ok = num(sk.proc_dot_death_heal_pct, 0, 200);
            else if (f == "pass_champion_ms") ok = num(sk.pass_champion_ms, 0, 60000);
            else if (f == "travel_charge_units") ok = num(sk.travel_charge_units, 0, 1000);
            else if (f == "charge_cast_slot") ok = num(sk.charge_cast_slot, 0, 4);
            else if (f == "charge_per_cast") ok = num(sk.charge_per_cast, 0, 100);
            else if (f == "charge_auto_cost") ok = num(sk.charge_auto_cost, 0, 100);
            else if (f == "cooldown_attack_period") ok = num(sk.cooldown_attack_period, 0, 1);
            else if (f == "dash_landing") ok = num(sk.dash_landing, 0, 1);
            else if (f == "snapback_ms") ok = num(sk.snapback_ms, 0, 30'000);
            else if (f == "snapback_delay_ms") ok = num(sk.snapback_delay_ms, 0, 5'000);
            else if (f == "snapback_queue_ms") ok = num(sk.snapback_queue_ms, 0, 1'000);
            else if (f == "minion_bonus") ok = num(sk.minion_bonus, 0, 5'000);
            else if (f == "minion_bonus_growth") ok = num(sk.minion_bonus_growth, 0, 5'000);
            else if (f == "kill_mana_pct") ok = num(sk.kill_mana_pct, 0, 100);
            else if (f == "infection_ms") ok = num(sk.infection_ms, 0, 30'000);
            else if (f == "infection_amp_pct") ok = num(sk.infection_amp_pct, 0, 200);
            else if (f == "infection_heal_pct") ok = num(sk.infection_heal_pct, 0, 500);
            else if (f == "infection_extra_pct") ok = num(sk.infection_extra_pct, 0, 500);
            else if (f == "decoy_arm_ms") ok = num(sk.decoy_arm_ms, 0, 10'000);
            else if (f == "decoy_every") ok = num(sk.decoy_every, 0, 20);
            else if (f == "decoy_monster") ok = num(sk.decoy_monster, 0, 5'000);
            else if (f == "decoy_haste_bp") ok = num(sk.decoy_haste_bp, 0, 20'000);
            else if (f == "decoy_haste_rank_bp") ok = num(sk.decoy_haste_rank_bp, 0, 5'000);
            else if (f == "decoy_haste_ms") ok = num(sk.decoy_haste_ms, 0, 10'000);
            else if (f == "copy_dmg") ok = num(sk.copy_hit.base, 0, 30'000);
            else if (f == "copy_dmg_rank") ok = num(sk.copy_hit.per_rank, 0, 5'000);
            else if (f == "copy_ap") ok = num(sk.copy_hit.ap, 0, 1000);
            else if (f == "follow_dmg") ok = num(sk.follow_hit.base, 0, 30'000);
            else if (f == "follow_dmg_rank") ok = num(sk.follow_hit.per_rank, 0, 5'000);
            else if (f == "follow_ap") ok = num(sk.follow_hit.ap, 0, 1000);
            else if (f == "copy_follow_dmg") ok = num(sk.copy_follow_hit.base, 0, 30'000);
            else if (f == "copy_follow_dmg_rank") ok = num(sk.copy_follow_hit.per_rank, 0, 5'000);
            else if (f == "copy_follow_ap") ok = num(sk.copy_follow_hit.ap, 0, 1000);
            else if (f == "dash_target_only") ok = num(sk.dash_target_only, 0, 1);
            else if (f == "dash_pursuit") ok = num(sk.dash_pursuit, 0, 1);
            else if (f == "mark_recast_protection") ok = num(sk.mark_recast_protection, 0, 1);
            else if (f == "hit_stack_max") ok = num(sk.hit_stack_max, 0, 254);
            else if (f == "hit_stack_ms") ok = num(sk.hit_stack_ms, 0, 60000);
            else if (f == "hit_stack_apply") ok = num(sk.hit_stack_apply, 0, 4);
            else if (f == "hit_stack_spend") ok = num(sk.hit_stack_spend, 0, 5);
            else if (f == "hit_stack_consume") ok = num(sk.hit_stack_consume, 0, 1);
            else if (f == "hit_stack_skip_first") ok = num(sk.hit_stack_skip_first, 0, 1);
            else if (f == "hit_stack_damage") ok = num(sk.hit_stack_damage, 0, 1000);
            else if (f == "hit_stack_rank") ok = num(sk.hit_stack_rank, 0, 1000);
            else if (f == "hit_stack_ad_bp") ok = num(sk.hit_stack_ad_bp, 0, 10000);
            else if (f == "hit_stack_ad_rank_bp") ok = num(sk.hit_stack_ad_rank_bp, 0, 10000);
            else if (f == "hit_stack_bonus_ad_bp") ok = num(sk.hit_stack_bonus_ad_bp, 0, 10000);
            else if (f == "hit_stack_ap_bp") ok = num(sk.hit_stack_ap_bp, 0, 10000);
            else if (f == "hit_stack_magic_ap_bp") ok = num(sk.hit_stack_magic_ap_bp, 0, 10000);
            else if (f == "hit_stack_hp_bp") ok = num(sk.hit_stack_hp_bp, 0, 10000);
            else if (f == "hit_stack_hp_rank_bp") ok = num(sk.hit_stack_hp_rank_bp, 0, 10000);
            else if (f == "hit_stack_hp_ap_bp") ok = num(sk.hit_stack_hp_ap_bp, 0, 10000);
            else if (f == "hit_refund_ms") ok = num(sk.hit_refund_ms, 0, 60000);
            else if (f == "hit_magic_hp_bp") ok = num(sk.hit_magic_hp_bp, 0, 10000);
            else if (f == "hit_magic_hp_bonus_ad_bp") ok = num(sk.hit_magic_hp_bonus_ad_bp, 0, 10000);
            else if (f == "hit_magic_min") ok = num(sk.hit_magic_min, 0, 1000);
            else if (f == "hit_magic_cap") ok = num(sk.hit_magic_cap, 0, 1000);
            else if (f == "kill_attack_power_pct") ok = num(sk.kill_attack_power_pct, 0, 100);
            else if (f == "stealth_delay_ms") ok = num(sk.stealth_delay_ms, 0, 10000);
            else if (f == "stealth_growth_ms") ok = num(sk.stealth_growth_ms, 0, 10000);
            else if (f == "proc_heal_base") ok = num(sk.proc_heal_base, 0, 10000);
            else if (f == "proc_heal_growth") ok = num(sk.proc_heal_growth, 0, 10000);
            else if (f == "proc_heal_ap") ok = num(sk.proc_heal_ap, 0, 1000);
            else if (f == "mana_pct_per_100_ap") ok = num(sk.mana_pct_per_100_ap, 0, 100);
            else if (f == "fixed_recast_gap_ms") ok = num(sk.fixed_recast_gap_ms, 0, 60000);
            else if (f == "parts_on_recast") ok = num(sk.parts_on_recast, 0, 1);
            else if (f == "part_targets") ok = num(sk.part_targets, 0, 8);
            else if (f == "impact_field") ok = num(sk.impact_field, 0, 1);
            else if (f == "volley_per_rank") ok = num(sk.volley_per_rank, 0, 32);
            else if (f == "lob_ms") ok = num(sk.lob_ms, 0, 20000);
            else if (f == "impact_radius") ok = num(sk.impact_radius, 0, 4000);
            else if (f == "impact_cc_delay_ms") ok = num(sk.impact_cc_delay_ms, 0, 20000);
            else if (f == "impact_hit_only") ok = num(sk.impact_hit_only, 0, 1);
            else if (f == "impact_champions") ok = num(sk.impact_champions, 0, 1);
            else if (f == "impact_primary_cc") ok = num(sk.impact_primary_cc, 0, 1);
            else if (f == "impact_sight") ok = num(sk.impact_sight, 0, 5000);
            else if (f == "impact_sight_ms") ok = num(sk.impact_sight_ms, 0, 20000);
            else if (f == "damage_block") ok = num(sk.damage_block, 0, 10000);
            else if (f == "monster_block") ok = num(sk.monster_block, 0, 10000);
            else if (f == "damage_block_ap") ok = num(sk.damage_block_ap, 0, 100);
            else if (f == "fuse_attach") ok = num(sk.fuse_attach, 0, 2);
            else if (f == "path_sight_step") ok = num(sk.path_sight_step, 0, 15000);
            else if (f == "path_sight_ms") ok = num(sk.path_sight_ms, 0, 10000);
            else if (f == "fuse_tier1" || f == "fuse_tier2") {
                std::istringstream input{std::string(v)};
                auto& tier = sk.fuse_tiers[std::size_t(f.back()-'1')];
                std::string extra;
                ok = bool(input >> tier.distance >> tier.radius >> tier.damage_pct >> tier.knock >> tier.slow) &&
                     !(input >> extra) && tier.distance && tier.distance <= 15000 && tier.radius && tier.radius <= 5000 &&
                     tier.damage_pct <= 500 && tier.knock <= 2000 && tier.slow <= 100;
            }
            else if (f == "return_missing_pct") ok = num(sk.return_missing_pct, 0, 100);
            else if (f == "return_minion_pct") ok = num(sk.return_minion_pct, 0, 100);
            else if (f == "repeat_shot_pct") ok = num(sk.repeat_shot_pct, 0, 100);
            else if (f == "repeat_minion_pct") ok = num(sk.repeat_minion_pct, 0, 100);
            else if (f == "recall_marks") ok = num(sk.recall_marks, 0, 1);
            else if (f == "return_speed") ok = num(sk.return_speed, 0, 30000);
            else if (f == "mark_arm_ms") ok = num(sk.mark_arm_ms, 0, 30000);
            else if (f == "mark_slow_ms") ok = num(sk.mark_slow_ms, 0, 30000);
            else if (f == "mark_stat_rank") ok = num(sk.mark_stat_rank, 0, 10000);
            else if (f == "mark_monster_ms") ok = num(sk.mark_monster_ms, 0, 30000);
            else if (f == "slow_step_ms") ok = num(sk.slow_step_ms, 1, 20000);
            else if (f == "slow_step") ok = num(sk.slow_step, -100, 100);
            else if (f == "slow_step_rank") ok = num(sk.slow_step_rank, -100, 100);
            else if (f == "slow_attack_pct") ok = num(sk.slow_attack_pct, 0, 100);
            else if (f == "companion_ally_ms") ok = num(sk.companion_ally_ms, 0, 30000);
            else if (f == "companion_enemy_ms") ok = num(sk.companion_enemy_ms, 0, 30000);
            else if (f == "companion_shot") ok = num(sk.companion_shot, 0, 1);
            else if (f == "ally_cc_ms_rank") ok = num(sk.ally_cc_ms_rank, -5000, 5000);
            else if (f == "ally_attack_bp") ok = num(sk.ally_attack_bp, 0, 10000);
            else if (f == "ally_attack_rank_bp") ok = num(sk.ally_attack_rank_bp, 0, 10000);
            else if (f == "ally_haste_ap") ok = num(sk.ally_haste_ap, 0, 100);
            else if (f == "mark_haste") ok = num(sk.mark_haste, 0, 2000);
            else if (f == "mark_haste_rank") ok = num(sk.mark_haste_rank, 0, 1000);
            else if (f == "mark_haste_ms") ok = num(sk.mark_haste_ms, 0, 20000);
            else if (f == "hit_limit") ok = num(sk.hit_limit, 0, 24);
            else if (f == "shield_pass") ok = num(sk.shield_pass, 0, 1);
            else if (f == "wave_behind") ok = num(sk.wave_behind, 0, 5000);
            else if (f == "wave_catch") ok = num(sk.wave_catch, 0, 2000);
            else if (f == "wave_wall_ms") ok = num(sk.wave_wall_ms, 0, 30000);
            else if (f == "wave_sight") ok = num(sk.wave_sight, 0, 3000);
            else if (f == "wave_heal") ok = num(sk.wave_heal, 0, 10000);
            else if (f == "wave_heal_rank") ok = num(sk.wave_heal_rank, 0, 10000);
            else if (f == "wave_heal_bonus_ad") ok = num(sk.wave_heal_bonus_ad, 0, 1000);
            else if (f == "wave_heal_ap") ok = num(sk.wave_heal_ap, 0, 1000);
            else if (f == "wave_minion_pct") ok = num(sk.wave_minion_pct, 0, 200);
            else if (f == "stack_mark_ms") ok = num(sk.stack_mark_ms, 0, 60000);
            else if (f == "stack_lock_ms") ok = num(sk.stack_lock_ms, 0, 60000);
            else if (f == "shield_per_stack") ok = num(sk.shield_per_stack, 0, 10000);
            else if (f == "area_shield") ok = num(sk.area_shield, 0, 10000);
            else if (f == "area_shield_rank") ok = num(sk.area_shield_rank, 0, 10000);
            else if (f == "area_shield_ap") ok = num(sk.area_shield_ap, 0, 1000);
            else if (f == "area_shield_hp_bp") ok = num(sk.area_shield_hp_bp, 0, 10000);
            else if (f == "area_shield_ms") ok = num(sk.area_shield_ms, 0, 60000);
            else if (f == "area_entry_ms") ok = num(sk.area_entry_ms, 0, 30000);
            else if (f == "area_slow_pct") ok = num(sk.area_slow_pct, 0, 100);
            else if (f == "area_hidden_ms") ok = num(sk.area_hidden_ms, 0, 30000);
            else if (f == "area_sight_delay_ms") ok = num(sk.area_sight_delay_ms, 0, 30000);
            else if (f == "direct_hit") ok = num(sk.direct_hit, 0, 1);
            else if (f == "field_once") ok = num(sk.field_once, 0, 1);
            else if (f == "trap_trigger_radius") ok = num(sk.trap_trigger_radius, 0, 4000);
            else if (f == "lob_speed") ok = num(sk.lob_speed, 0, 40000);
            else if (f == "recoil_distance") ok = num(sk.recoil_distance, 0, 3000);
            else if (f == "recoil_speed") ok = num(sk.recoil_speed, 0, 40000);
            else if (f == "accelerate_at") ok = num(sk.accelerate_at, 0, 20000);
            else if (f == "accelerate_speed") ok = num(sk.accelerate_speed, 0, 40000);
            else if (f == "accelerate_width") ok = num(sk.accelerate_width, 0, 4000);
            else if (f == "part_follow_target") ok = num(sk.part_follow_target, 0, 1);
            else if (f == "beam_length") ok = num(sk.beam_length, 0, 20000);
            else if (f == "volley_rounds") ok = num(sk.volley_rounds, 0, 96);
            else if (f == "volley_crit") ok = num(sk.volley_crit, 0, 1);
            else if (f == "volley_cancel_ms") ok = num(sk.volley_cancel_ms, 0, 10000);
            else if (f == "extra_shot_ms") ok = num(sk.extra_shot_ms, 0, 5000);
            else if (f == "extra_shot_refund_ms") ok = num(sk.extra_shot_refund_ms, 0, 5000);
            else if (f == "extra_shot_champ_ms") ok = num(sk.extra_shot_champ_ms, 0, 5000);
            else if (f == "part_after_dash") ok = num(sk.part_after_dash, 0, 1);
            else if (f == "part_round_robin") ok = num(sk.part_round_robin, 0, 100);
            else if (f == "proc_heal_max_hp") ok = num(sk.proc_heal_max_hp, 0, 10'000);
            else if (f == "proc_heal_ally") ok = num(sk.proc_heal_ally, 0, 10'000);  // [U-719]
            else if (f == "proc_hp_pct") ok = num(sk.proc_hp_pct, 1, 100);
            else if (f == "proc_shield") ok = num(sk.proc_shield, 0, 100'000);
            else if (f == "proc_cc_ms") ok = num(sk.proc_cc_ms, 0, 20'000);
            else if (f == "proc_ready_range") ok = num(sk.proc_ready_range, 0, 1'000);  // [U-763] + autoattack range while the proc is ready
            else if (f == "steer_turn") ok = num(sk.steer_turn, 0, 16'000);
            else if (f == "draw_speed") ok = num(sk.draw_speed, 0, 2);   // [fin-world] [U-686] drawn moving skills
            else if (f == "draw_cap") ok = num(sk.draw_cap, 0, 8'000);
            else if (f == "draw_ms") ok = num(sk.draw_ms, 0, 30'000);
            // [sec-roles] [U-614] Zaahen-like: champion stacks, values by level, the alive revive, a returning bolt's turn, a leap, empowered hits
            else if (f == "champ_stacks") ok = num(sk.champ_stacks, 0, 100);
            else if (f == "champ_stack_ms") ok = num(sk.champ_stack_ms, 0, 60'000);
            else if (f == "champ_stack_lo") ok = num(sk.champ_stack_lo, 0, 10'000);
            else if (f == "champ_stack_hi") ok = num(sk.champ_stack_hi, 0, 10'000);
            else if (f == "champ_stack_double") ok = num(sk.champ_stack_double, 0, 1);
            else if (f == "champ_stack_key") {
                sk.champ_stack_key = StatKey::Count;
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (v == kStatKeyNames[i]) sk.champ_stack_key = StatKey(i);
                if (sk.champ_stack_key == StatKey::Count && v != "none") return std::format("line {}: unknown stat '{}'", n, v);
            } else if (f == "lvl_at" || f == "lvl_cd_ms" || f == "lvl_revive_hp") {  // up to 3 / 4 numbers: lvl_at = 6 11 16
                std::istringstream ws{std::string(v)};
                long long x2 = 0;
                for (std::size_t i = 0; ws >> x2; ++i) {
                    if (f == "lvl_at" && i < 3) sk.lvl_at[i] = std::uint8_t(std::clamp<long long>(x2, 0, 255));
                    else if (f == "lvl_cd_ms" && i < 4) sk.lvl_cd_ms[i] = std::int32_t(std::clamp<long long>(x2, 0, 3'600'000));
                    else if (f == "lvl_revive_hp" && i < 4) sk.lvl_revive_hp[i] = std::int16_t(std::clamp<long long>(x2, 0, 100));
                    else return std::format("line {}: too many numbers for {}", n, f);
                }
            }
            else if (f == "revive_stacks") ok = num(sk.revive_stacks, 0, 1);
            else if (f == "return_pct") ok = num(sk.return_pct, 0, 1'000);
            else if (f == "turn_pull") ok = num(sk.turn_pull, 0, 2'000);
            else if (f == "turn_cc_ms") ok = num(sk.turn_cc_ms, 0, 20'000);
            else if (f == "leap_ms") ok = num(sk.leap_ms, 0, 5'000);
            else if (f == "leap_dr") ok = num(sk.leap_dr, 0, 100);
            else if (f == "heal_champ") ok = num(sk.heal_champ, 0, 100'000);
            else if (f == "heal_champ_ad") ok = num(sk.heal_champ_ad, 0, 1'000);
            else if (f == "empower_heal") ok = num(sk.empower_heal, 0, 10'000);
            else if (f == "empower_crit") ok = num(sk.empower_crit, 0, 100);
            else if (f == "monster_pct") ok = num(sk.monster_pct, 0, 1'000);
            else if (f == "source_first") ok = num(sk.source_first, -1, 1);
            // [U-769] the rank rule as skill fields too (the same as t_ultimate …): the skills of a form, an evolution, a combination, Q / F / G
            else if (f == "ultimate") ok = num(sk.ultimate, 0, 1);
            else if (f == "unlock_level") ok = num(sk.unlock_level, 0, 255);
            else if (f == "rank_step") ok = num(sk.rank_step, 0, 255);
            else if (f == "rank_cap") ok = num(sk.rank_cap, 0, 255);
            else if (f == "rank_limit") ok = num(sk.rank_limit, 0, 255);
            // [avl-b2] [U-719] Avatar Legends: E1 spirit projection, E2 bending loss, E3 puppets, E7 giant forms (legends.cpp)
            else if (f == "project_ms") ok = num(sk.project_ms, 0, 30'000);
            else if (f == "project_sight") ok = num(sk.project_sight, 0, 9'000);
            else if (f == "bend_loss_ms") ok = num(sk.bend_loss_ms, -1, 3'600'000);
            else if (f == "puppet") ok = num(sk.puppet, 0, 8);
            // [avl-b4] [U-719] Avatar Legends batch 4: E9 a personal comet, a mimic's strength, absorb, guard (legends.cpp)
            else if (f == "comet") ok = num(sk.comet, 0, 100);
            else if (f == "borrow_pct") ok = num(sk.borrow_pct, 0, 300);
            else if (f == "absorb_pct") ok = num(sk.absorb_pct, 0, 500);
            else if (f == "guard_pct") ok = num(sk.guard_pct, 0, 100);
            else if (f == "guard_range") ok = num(sk.guard_range, 0, 3'000);
            else if (f == "proc_shield_ally") ok = num(sk.proc_shield_ally, 0, 100'000);  // [avl-b5] [U-719]
            // [avl-b6] [U-719] Avatar Legends batch 6: E5 passengers (legends.cpp)
            else if (f == "passengers") ok = num(sk.passengers, 0, 8);
            else if (f == "passenger_cast") ok = num(sk.passenger_cast, 0, 2);
            else if (f == "passenger_range") ok = num(sk.passenger_range, 0, 2'000);
            else if (f == "momentum_ms") ok = num(sk.momentum_ms, 0, 20'000);
            else if (f == "momentum_pct") ok = num(sk.momentum_pct, 0, 200);
            else if (f == "pierce" || f == "targeted" || f == "ally" || f == "group" || f == "melee" || f == "ground" || f == "through_walls" ||
                     f == "turns_caster" || f == "teleport" || f == "env_bend" || f == "full_moon_only" || f == "lift_beside" ||
                     f == "arcane" || f == "aa_reset" || f == "pass_units" || f == "free_cast" || f == "trap_hidden" || f == "unavoidable_cc" || f == "drop_solid" ||
                     f == "collects" || f == "burrow" || f == "applies_on_attack" || f == "restore_bending" || f == "giant" || f == "quench") {
                if (!number(x, 1)) return std::format("line {}: '{}' must be 0 or 1", n, v);
                bool& b = f == "arcane" ? sk.arcane : f == "aa_reset" ? sk.aa_reset : f == "pass_units" ? sk.pass_units  // [U-464][U-465][U-471]
                        : f == "free_cast" ? sk.free_cast : f == "trap_hidden" ? sk.trap_hidden : f == "unavoidable_cc" ? sk.unavoidable_cc : f == "drop_solid" ? sk.drop_solid  // [U-456][U-614][U-599]
                        : f == "collects" ? sk.collects : f == "burrow" ? sk.burrow  // [U-599][U-50]
                        : f == "applies_on_attack" ? sk.applies_on_attack  // [U-694]
                        : f == "restore_bending" ? sk.restore_bending : f == "giant" ? sk.giant  // [avl-b2] [U-719] E2, E7
                        : f == "quench" ? sk.quench  // [avl-b4] [U-719]
                        : f == "pierce" ? sk.pierce : f == "targeted" ? sk.targeted : f == "ally" ? sk.ally : f == "group" ? sk.group
                        : f == "melee" ? sk.melee : f == "ground" ? sk.ground : f == "through_walls" ? sk.through_walls
                        : f == "turns_caster" ? sk.turns_caster : f == "teleport" ? sk.teleport : f == "env_bend" ? sk.env_bend
                        : f == "full_moon_only" ? sk.full_moon_only : sk.lift_beside;
                b = x != 0;
            } else return std::format("line {}: unknown skill field '{}'", n, f);
        } else if (k.size() > 2 && k[1] == '_' && std::string("pwerty").find(k[0]) != std::string::npos) {
            // [U-291] rank rule of one skill: t_ultimate = 1, y_unlock_level = 6, w_rank_step = 6, w_rank_cap = 2
            SkillDef& sk = k[0] == 'p' ? out.p : k[0] == 'w' ? out.w : k[0] == 'e' ? out.e : k[0] == 'r' ? out.r : k[0] == 't' ? out.t : out.y;
            std::int32_t x = 0;
            if (!number(x, 1)) return std::format("line {}: '{}' is not a valid number", n, v);
            const std::string what = k.substr(2);
            if (what == "ultimate") sk.ultimate = x != 0;
            else if (what == "unlock_level") sk.unlock_level = std::uint8_t(std::clamp(x, 0, 255));
            else if (what == "rank_step") sk.rank_step = std::uint8_t(std::clamp(x, 0, 255));
            else if (what == "rank_cap") sk.rank_cap = std::uint8_t(std::clamp(x, 0, 255));
            else if (what == "rank_limit") sk.rank_limit = std::uint8_t(std::clamp(x, 0, 255));
            else return std::format("line {}: unknown key '{}'", n, k);
        } else if (k == "p" || k == "w" || k == "e" || k == "r" || k == "t" || k == "y" || k == "q" || k == "f" || k == "g") {
            const SkillDef* s = find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            (k == "p" ? out.p : k == "w" ? out.w : k == "e" ? out.e : k == "r" ? out.r : k == "y" ? out.y : k == "q" ? out.q_own : k == "f" ? out.f_own : k == "g" ? out.g_own : out.t) = *s;
            replaced += k[0];  // [U-680] [fin-aspects]
        } else {
            return std::format("line {}: unknown key '{}'", n, k);
        }
        if (!ok) return std::format("line {}: '{}' is not a valid number", n, v);
    }
    for (const OldRow& r : old_rows) {  // [U-602]
        SkillDef& sk = *r.sk;
        if (!r.dash && sk.cd_reset_if != 5) continue;  // (the status only counted with cd_reset_if = 5)
        const SkillDef::Cond row = r.dash ? SkillDef::Cond{std::uint8_t(CondIf::Mark), sk.mark_use ? sk.mark_use : sk.mark, std::uint8_t(CondDo::DashTo), 0, false}
                                          : SkillDef::Cond{std::uint8_t(CondIf::Status), int(r.status), std::uint8_t(CondDo::CdReset), 0, false};
        const auto free = std::ranges::find_if(sk.conds, [](const SkillDef::Cond& c) { return c.what == 0; });
        if (free == sk.conds.end()) return std::format("{}: no free condition row for mark_dash / cd_reset_mark (4 at most)", sk.name);
        *free = row;
    }
    for (SkillDef* sk : old_borrow)  // [U-614] borrow 1 → its ultimate, on this key, one cast, borrow_ms (0: 60 s)
        if (sk->borrow == 1)
            sk->steal = 4, sk->steal_to = 9, sk->steal_once = true, sk->steal_ms = sk->borrow_ms > 0 ? sk->borrow_ms : 60'000, sk->borrow = 0, sk->borrow_ms = 0;
    for (const OldIso& o : old_iso) {  // [U-614] isolated 1: no unit of its team within the range (0 = 450); 2: the skill hits only it
        if (o.mode == 0) continue;
        const std::uint8_t what = std::uint8_t(o.mode == 1 ? CondIf::Isolated : CondIf::Alone);
        const std::int32_t value = o.mode == 1 ? (o.range > 0 ? o.range : 450) : 0;
        for (const SkillDef::Cond& row : {SkillDef::Cond{what, value, std::uint8_t(o.pct ? CondDo::Damage : CondDo::None), o.pct, false},
                                          SkillDef::Cond{what, value, std::uint8_t(o.cc ? CondDo::Cc : CondDo::None), int(StatusKind::Count), true}}) {
            if (!row.then) continue;
            const auto free = std::ranges::find_if(o.sk->conds, [](const SkillDef::Cond& c) { return c.what == 0; });
            if (free == o.sk->conds.end()) return std::format("{}: no free condition row for isolated (4 at most)", o.sk->name);
            *free = row;
        }
    }
    for (SkillDef* sk : {&out.p, &out.w, &out.e, &out.r, &out.t, &out.y, &out.q_own, &out.f_own, &out.g_own,
                         &out.form[0], &out.form[1], &out.form[2], &out.form[3],  // ([U-614] the second form's skills)
                         &out.evolved[0], &out.evolved[1], &out.evolved[2], &out.evolved[3]})  // ([fin-kits] evolved skills)
        if (sk->cd_reset_if == 5) sk->cd_reset_if = 0;  // (now a row)
    for (ChampionDef::Combo& cb : out.combos)  // ([U-641] every combination's skill)
        if (cb.skill.cd_reset_if == 5) cb.skill.cd_reset_if = 0;
    for (auto [letter, sk] : {std::pair{"Q", &out.q_own}, {"F", &out.f_own}, {"G", &out.g_own}})
        if (sk->kind != SkillKind::None && sk->name.empty()) sk->name = keep(std::format("{} {}", name, letter));  // [U-520]
    for (std::size_t i = 0; i < out.form.size(); ++i)  // [U-614]
        if (out.form[i].kind != SkillKind::None && out.form[i].name.empty()) out.form[i].name = keep(std::format("{} form {}", name, "QWER"[i]));
    for (std::size_t i = 0; i < out.evolved.size(); ++i)  // [fin-kits]
        if (out.evolved[i].kind != SkillKind::None && out.evolved[i].name.empty()) out.evolved[i].name = keep(std::format("{} evolved {}", name, "QWER"[i]));
    for (std::size_t i = 0; i < out.evolved_more.size(); ++i) {  // [U-734] a later evolution comes after the one before; a copy gets its own name
        SkillDef& ev = out.evolved_more[i];
        const std::size_t key = i / 2, step = i % 2 + 2;
        const SkillDef& before = step == 2 ? out.evolved[key] : out.evolved_more[i - 1];
        if (ev.kind == SkillKind::None) continue;
        if (before.kind == SkillKind::None)
            return std::format("evolved{}.{}: write {}.{} first (each evolution comes after the one before)", step, "qwer"[key], step == 2 ? "evolved" : "evolved2", "qwer"[key]);
        if (ev.name.empty() || ev.name == out.evolved[key].name || (step == 3 && ev.name == out.evolved_more[i - 1].name))
            ev.name = keep(std::format("{} evolved {} {}", name, "QWER"[key], step));
        if (ev.cd_reset_if == 5) ev.cd_reset_if = 0;  // (now a row)
    }
    for (std::size_t i = 0; i < out.combos.size(); ++i)  // [U-579]
        if (out.combos[i].skill.kind != SkillKind::None && out.combos[i].skill.name.empty()) out.combos[i].skill.name = keep(std::format("{} combination {}", name, i + 1));
    for (std::size_t i = 0; i < out.parts.size(); ++i) {  // [U-734] a part needs its key; a part copied from a skill gets its own name
        SkillDef& pt = out.parts[i];
        if (pt.kind == SkillKind::None) continue;
        if (pt.part_key == 0) return std::format("part{}: write the key whose cast sets it off (part{}.key = W)", i + 1, i + 1);
        if (pt.part_round_robin && !pt.part_targets)
            return std::format("part{}: part_round_robin requires part_targets", i + 1);
        if (pt.part_targets && (pt.kind != SkillKind::Bolt || !pt.targeted || pt.ally || pt.part_from != 0 || pt.range <= 0))
            return std::format("part{}: part_targets requires a targeted enemy Bolt from the caster with positive range", i + 1);
        if (pt.part_from == 2 && ((pt.kind != SkillKind::Bolt && pt.kind != SkillKind::Wave) || pt.tick_ms <= 0))
            return std::format("part{}: a volley needs a Bolt or Wave and a positive tick_ms", i + 1);
        if (const SkillDef* same = find_skill(pt.name); pt.name.empty() || same) pt.name = keep(std::format("{} part {}", name, i + 1));
        if (pt.cd_reset_if == 5) pt.cd_reset_if = 0;  // (now a row)
    }
    if (name.empty() && !patch) return "no 'name = …'";
    if (!patch && !good_name(name)) return "names: letters, digits, space ' _ - only, at most 24 characters";
    // sane numbers (a file can't break the game) [U-415]
    out.hp = std::clamp(out.hp, 10'000, 1'000'000), out.attack = std::clamp(out.attack, 0, 100'000);
    out.ms = std::clamp(out.ms, 10'000, 100'000), out.as = std::clamp(out.as, 1, 500), out.attack_range = std::clamp(out.attack_range, 0, 2'000);
    out.def = std::clamp(out.def, 0, 100'000), out.edef = std::clamp(out.edef, 0, 100'000);
    // [U-480] the same kit rules as register_champion(), with the reason (a refused kit used to vanish silently)
    {
        int targeted = 0;
        for (auto [slot, sk] : {std::pair{"p", &out.p}, {"w", &out.w}, {"e", &out.e}, {"r", &out.r}, {"t", &out.t}, {"y", &out.y}, {"q", &out.q_own}, {"f", &out.f_own}, {"g", &out.g_own},
                                {"form.q", &out.form[0]}, {"form.w", &out.form[1]}, {"form.e", &out.form[2]}, {"form.r", &out.form[3]},
                                {"evolved.q", &out.evolved[0]}, {"evolved.w", &out.evolved[1]}, {"evolved.e", &out.evolved[2]}, {"evolved.r", &out.evolved[3]},
                                {"part1", &out.parts[0]}, {"part2", &out.parts[1]}, {"part3", &out.parts[2]}, {"part4", &out.parts[3]},  // ([U-734])
                                {"evolved2.q", &out.evolved_more[0]}, {"evolved3.q", &out.evolved_more[1]}, {"evolved2.w", &out.evolved_more[2]},
                                {"evolved3.w", &out.evolved_more[3]}, {"evolved2.e", &out.evolved_more[4]}, {"evolved3.e", &out.evolved_more[5]},
                                {"evolved2.r", &out.evolved_more[6]}, {"evolved3.r", &out.evolved_more[7]}}) {
            // ([U-614] a form skill replaces one; [fin-kits] an evolved one too; [U-734] a part goes with its key's skill)
            targeted += std::string_view(slot).starts_with("form") || std::string_view(slot).starts_with("evolved") || std::string_view(slot).starts_with("part") ? 0 : sk->targeted;
            if (sk->mark_recast_protection) {
                const auto mark = [](const SkillDef::Cond& c, CondDo action) {
                    return CondIf(c.what) == CondIf::Mark && !c.negate && CondDo(c.then) == action;
                };
                const auto gate = std::ranges::find_if(sk->conds, [&](const auto& c) { return mark(c, CondDo::Recast); });
                if (sk->casts != 2 || sk->stages[1].kind != SkillKind::Dash || gate == sk->conds.end() ||
                    !std::ranges::any_of(sk->conds, [&](const auto& c) { return mark(c, CondDo::DashTo) && c.value == gate->value; }))
                    return std::format("{}: mark_recast_protection needs two casts with a Dash second and matching positive Mark Recast and DashTo rows", slot);
            }
            if (sk->dash_pursuit && (!pursuit_dash(*sk) || sk->range <= 0 || sk->speed <= 0))
                return std::format("{}: dash_pursuit needs a positive-range, positive-speed enemy-only targeted Dash with dash_target_only and no landing area, steering or return", slot);
            const bool deals = sk->dmg || sk->dmg_rank || sk->ep || sk->ad || sk->bonus_ad || sk->ap;
            if (!out.league_kit && !out.mage && deals && !sk->ad && !sk->bonus_ad && !sk->ap)
                return std::format("{} = {}: a non-mage's damaging skill must scale with attack or ability power (add {}.ad / {}.bonus_ad / {}.ap = …, or mage = 1)",
                                   slot, sk->name, slot, slot, slot);
        }
        if (!out.league_kit && targeted > kMaxTargetedPerKit) return std::format("at most {} click-targeted skills per kit", kMaxTargetedPerKit);
    }
    out.q_own.granted_first_rank = out.w.granted_first_rank = out.p.innate == Innate::Arsenal;
    if (out.p.innate != Innate::None && out.p.kind != SkillKind::Passive)
        return "p.innate requires p.kind = Passive";
    if (patch) return {};  // [U-680] [fin-aspects] (an aspect's lines: the rest is about the file)
    // [U-680] [fin-aspects] aspects: one that came with the base is dropped when this file replaced its skill (w = …) or it no
    // longer fits; one this file wrote must fit (the reason)
    for (std::size_t i = 0; i < out.aspects.size(); ++i) {
        if (out.aspects[i].name.empty()) continue;
        const int sl = aspect_slot(out.aspects[i]);
        if (!aspect_own[i] && sl >= 0 && replaced.find("pqwertyfg"[sl]) != std::string::npos) out.aspects[i] = {};
        else if (const std::string e = aspect_problem(out, int(i)); !e.empty()) {
            if (aspect_own[i]) return std::format("aspect{} ({}): {}", i + 1, out.aspects[i].name, e);
            out.aspects[i] = {};
        }
    }
    if (const std::string e = aspects_problem(out); !e.empty()) return e;
    for (int t = 0; t < kTalentTiers; ++t)  // [U-732] its own talents' skill changes must fit; one that came with the base and no longer
        for (int sd = 0; sd < 2; ++sd)       // fits is dropped (the made one takes its place)
            if (TalentDef& tl = out.talents[std::size_t(t)][std::size_t(sd)]; !talent_problem(out, tl).empty()) {
                if (talent_own[std::size_t(t * 2 + sd)]) return std::format("talent{}.{}: {}", t + 1, sd == 0 ? "left" : "right", talent_problem(out, tl));
                tl = {};
            }
    // (two files with the same name: register_champion() refuses the second) [U-353]
    auto kept = std::ranges::find(g_strings, name);  // one stored copy per name (files are re-read often)
    if (kept == g_strings.end()) g_strings.push_back(name), kept = std::prev(g_strings.end());
    out.name = *kept;
    return {};
}
}  // namespace

std::string parse_champion_text(const std::string& text, ChampionDef& out, std::span<const ChampionDef> earlier) {
    return parse_text(expand_saved_skills(text), out, false, earlier);
}
std::string apply_skill_lines(const std::string& lines, ChampionDef& c) { return parse_text(lines, c, true); }  // [U-680] [fin-aspects]

// ---------------------------------------------------------------- [U-734] own champion files in two folders; saved skills
namespace fs = std::filesystem;

std::string champion_file_path(std::string_view file) {
    std::error_code ec;
    for (const std::string_view dir : kChampionDirs)
        if (const fs::path p = fs::path(dir) / fs::path(file); fs::is_regular_file(p, ec)) return p.generic_string();
    return {};
}

namespace {
struct SavedSkill {
    std::string name, from;                                  // its name; what it starts from (skill = …)
    std::vector<std::pair<std::string, std::string>> lines;  // its own <field> = value lines
};
std::string trimmed(std::string_view s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    return std::string(s);
}
SavedSkill read_skill_file(const fs::path& p) {
    SavedSkill s;
    std::ifstream in(p, std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        if (const auto h = line.find(" #"); h != std::string::npos) line.resize(h);
        const auto eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string k = trimmed(std::string_view(line).substr(0, eq)), v = trimmed(std::string_view(line).substr(eq + 1));
        if (k == "skill") s.from = v;
        else s.lines.push_back({k, v});
        if (k == "name") s.name = v;
    }
    if (s.name.empty()) s.name = p.stem().string(), s.lines.insert(s.lines.begin(), {"name", s.name});
    return s;
}
// custom_makers/skills/*.skill, then every pack's skills_data/*.skill (packs and files by name)
std::vector<SavedSkill> read_saved_skills() {
    std::vector<SavedSkill> out;
    std::error_code ec;
    const auto add_dir = [&](const fs::path& dir) {
        std::vector<fs::path> here;
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file() && e.path().extension() == ".skill") here.push_back(e.path());
        std::ranges::sort(here);
        for (const fs::path& f : here) out.push_back(read_skill_file(f));
    };
    add_dir("custom_makers/skills");
    std::vector<fs::path> packs;
    for (const auto& e : fs::directory_iterator("resourcepacks", ec))
        if (e.is_directory()) packs.push_back(e.path());
    std::ranges::sort(packs);
    for (const fs::path& p : packs) add_dir(p / "skills_data");
    for (const auto& id : games::active().inherited_packs) add_dir(games::pack_dir(id) / "skills_data");
    return out;
}
std::vector<SavedSkill>& saved_skills() {
    static std::vector<SavedSkill> v = read_saved_skills();
    return v;
}
// a key that starts a skill: p w e r t y q f g, form.q, evolved.q, evolved2.q, evolved3.q, part1 … part4, combo1 … combo6
bool starts_skill(std::string_view k) {
    const auto qwer = [&](std::size_t at) { return k.size() == at + 1 && std::string_view("qwer").find(k[at]) != std::string_view::npos; };
    return (k.size() == 1 && std::string_view("pwertyqfg").find(k[0]) != std::string_view::npos) || (k.starts_with("form.") && qwer(5)) ||
           (k.starts_with("evolved.") && qwer(8)) || ((k.starts_with("evolved2.") || k.starts_with("evolved3.")) && qwer(9)) ||
           (k.size() == 5 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4') || (k.size() == 6 && k.starts_with("combo") && k[5] >= '1' && k[5] <= '6');
}
const SavedSkill* saved_skill(std::string_view name) {
    if (name.empty() || find_skill(name)) return nullptr;  // (a skill of the game with that name comes first)
    for (const SavedSkill& s : saved_skills())
        if (s.name == name) return &s;
    return nullptr;
}
void put_saved(const std::string& k, const SavedSkill& s, std::string& out, int depth) {
    if (const SavedSkill* inner = depth < 4 ? saved_skill(s.from) : nullptr) put_saved(k, *inner, out, depth + 1);  // (one saved skill on another)
    else if (!s.from.empty()) out += std::format("{} = {}\n", k, s.from);
    for (const auto& [f, v] : s.lines) out += std::format("{}.{} = {}\n", k, f, v);
}
}  // namespace

std::string expand_saved_skills(const std::string& text) {
    if (saved_skills().empty()) return text;
    std::string out;
    bool any = false;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::string body = line;
        if (const auto h = body.find(" #"); h != std::string::npos) body.resize(h);
        const auto eq = body.find('=');
        const std::string k = eq != std::string::npos && !body.starts_with("#") ? trimmed(std::string_view(body).substr(0, eq)) : std::string();
        if (const SavedSkill* s = starts_skill(k) ? saved_skill(trimmed(std::string_view(body).substr(eq + 1))) : nullptr) {
            put_saved(k, *s, out, 0), any = true;
            continue;
        }
        out += line, out += '\n';
    }
    return any ? out : text;
}

void reload_saved_skills() { saved_skills() = read_saved_skills(); }

std::string cond_row_text(const SkillDef::Cond& c) {  // [U-602] the inverse of parse_cond
    if (!c.what || c.what >= std::size(kCondNames) || c.then >= std::size(kCondDoNames)) return "";
    std::string val;
    switch (CondIf(c.what)) {
        case CondIf::Status: val = c.value >= 0 && c.value < int(StatusKind::Count) ? std::string(kStatuses[std::size_t(c.value)]) : ""; break;
        case CondIf::HitBy: val = c.value == 0 ? "any" : c.value == 9 ? "auto" : std::string(1, kKeyLetters[std::size_t(std::clamp(c.value, 1, 8))]); break;
        case CondIf::Element: case CondIf::AllyElement: val = std::string(kElements[std::size_t(std::clamp(c.value, 0, 4))]); break;
        case CondIf::Role: case CondIf::AllyRole: val = std::string(kRoles[std::size_t(std::clamp(c.value, 0, 5))]); break;
        case CondIf::Group: val = std::string(kChampGroupNames[std::size_t(std::clamp(c.value, 0, 15))]); break;
        case CondIf::Sky: val = std::string(kSkyNames[std::size_t(std::clamp(c.value, 0, int(SkyIs::Count) - 1))]); break;
        case CondIf::UnitIs: case CondIf::AllyUnit:
            for (std::size_t i = 0; i < std::size(kUnitCats); ++i)
                if ((c.value >> i) & 1) val += (val.empty() ? "" : " ") + std::string(kUnitCats[i]);
            break;
        case CondIf::Ally: val = std::string(late_ally_name(c.value)); break;  // ([avl-b5] by its name)
        case CondIf::Facing: case CondIf::Ranged: case CondIf::InField: case CondIf::Alone: break;
        case CondIf::NotBeen: case CondIf::MeNotBeen:  // [U-740] <event> [ms]
            val = std::string(kQuietNames[std::size_t(quiet_event(c.value))]) + (c.value >> 6 ? " " + std::to_string(c.value >> 6) : "");
            break;
        default: val = c.value ? std::to_string(c.value) : ""; break;
    }
    std::string amt;
    switch (CondDo(c.then)) {
        case CondDo::Cc: {
            const int k = c.amount & 255;
            amt = k < int(StatusKind::Count) ? std::string(kStatuses[std::size_t(k)]) : "None";
            if (c.amount >> 8) amt += " " + std::to_string(c.amount >> 8);
            break;
        }
        case CondDo::Kind: amt = std::string(kKinds[std::size_t(std::clamp(c.amount, 0, int(std::size(kKinds)) - 1))]); break;
        case CondDo::Skill: amt = std::string(1, kKeyLetters[std::size_t(std::clamp(c.amount, 1, 8))]); break;
        case CondDo::CdReset: case CondDo::DashTo: case CondDo::Recast: case CondDo::Refuse: case CondDo::None: break;
        default: amt = std::to_string(c.amount); break;
    }
    return std::format("{}{}{}{} : {}{}{}", c.negate ? "not " : "", kCondNames[c.what], val.empty() ? "" : " ", val, kCondDoNames[c.then], amt.empty() ? "" : " ", amt);
}

int status_by_name(std::string_view name) {  // [U-739]
    const int i = status_index(name);
    return i >= 0 && i < int(StatusKind::Count) ? i : -1;
}
int stack_kind_by_name(std::string_view name) {
    for (int i = 0; i < int(std::size(kStackKindExtra)); ++i)
        if (name == kStackKindExtra[i]) return kStackStat + i;
    return status_by_name(name);
}
std::string_view stack_kind_name(int kind) {
    if (kind >= kStackStat && kind < kStackKinds) return kStackKindExtra[kind - kStackStat];
    return kind >= 0 && kind < int(StatusKind::Count) ? kStatuses[std::size_t(kind)] : std::string_view{};
}

std::string_view late_ally_name(std::int32_t value) {  // [avl-b5] [U-719]
    const std::int64_t i = -1 - std::int64_t(value);
    return i >= 0 && i < std::int64_t(g_late_allies.size()) ? std::string_view(g_late_allies[std::size_t(i)]) : std::string_view{};
}

std::string scale_text(const SkillDef& d) {  // [U-607] the inverse of parse_scale
    if (!d.scale_by || d.scale_by >= std::size(kScaleNames)) return "";
    return std::format("{} {:g} {}", kScaleNames[d.scale_by], d.scale_pm / 10.0, d.scale_max);
}

std::vector<std::pair<std::string_view, std::string_view>> skill_template_list() {
    std::vector<std::pair<std::string_view, std::string_view>> out;
    for (const SkillDef& s : skill_templates()) out.push_back({s.name, s.desc});
    return out;
}

}  // namespace em
