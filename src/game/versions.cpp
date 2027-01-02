#include "game/champions/own_slots.hpp"
// [U-95] See versions.hpp.
#include "game/versions.hpp"
#include "game/own_games.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <format>
#include <iterator>
#include <fstream>

#include "core/numbers.hpp"
#include "game/content.hpp"
#include "game/item_keys.hpp"  // [U-718]
#include "game/champions/custom.hpp"  // [U-739] stack_kind_by_name
#include "game/loadout/loadout.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/match/maps.hpp"
#include "game/match/modes.hpp"     // [U-698] mode_preset_index (patches)
#include "game/match/pipeline.hpp"  // [U-698]
#include "game/packs.hpp"           // [U-698] pack data
#include <cstdio>
#include <sstream>
#include <mutex>
#include "game/mobs/monsters.hpp"
#include "game/mobs/unit_tweaks.hpp"
#include <span>
#include <vector>
#include <cstdlib>
#include <limits>
#include <optional>

namespace em {

namespace fs = std::filesystem;

namespace {
std::string g_current = kOfficialVersion;
std::string g_parsed_lines;
std::vector<std::string> g_mods;  // [U-478]
std::string g_linked_pack;

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}
// ---------------------------------------------------------------- [U-483] the setup system (runes, masteries, keystones, trees)
//   setup.<kind>.<name>.<key> = value     kind: keystone tree node shard rune quint mastery
//   keys: name / desc (keystone) / theme (tree) = text; [U-718] effect (keystone) = ElementalSurge / Stoneheart / Tailwind / FuelTheFire / ChiRush / None,
//   impact (keystone) = what the post-game screen counts; stat = a stat name (kStatKeyNames); value = a number or formula
//   (points: 9 = 9, +20%, *1.5 …); pct = 1 → the value is "% of the stat"; max_rank (mastery); removed = 1;
//   place = where a NEW one goes (a free place): keystone / tree / quint: new; node: <tree> <tier 1-3> <1-2>;
//   shard: Offense / Flex / Defense; rune: Marks / Seals / Glyphs; mastery: <tree> <tier 1-5>
std::string apply_setup_line(const std::string& kind, const std::string& name, const std::string& key, const std::string& v) {
    auto words = [](const std::string& s) {
        std::vector<std::string> w;
        std::string cur;
        for (char c : s + " ")
            if (c == ' ') {
                if (!cur.empty()) w.push_back(cur);
                cur.clear();
            } else {
                cur += c;
            }
        return w;
    };
    auto stat_of = [](const std::string& s) {
        for (int i = 0; i < int(StatKey::Count); ++i)
            if (s == kStatKeyNames[i]) return StatKey(i);
        return StatKey::Count;
    };
    // the entry: its name + its stat change (+ extras per kind)
    // EVERY entry with this name (the same shard can be in two rows)
    struct Hit {
        std::string_view* nm = nullptr;
        StatMod* mod = nullptr;
        std::string_view* text2 = nullptr;  // desc / theme
        std::uint8_t* max_rank = nullptr;
        KeystoneId* effect = nullptr;          // [U-718] keystone: which of the game's effects it has
        std::string_view* impact = nullptr;    // [U-718] keystone: what the post-game screen counts
    };
    std::vector<Hit> hits;
    // a NEW entry goes to a spare place first (after the defaults), so saved setups never point at a different thing
    auto free_place = [](auto& span, std::size_t defaults, auto&& empty) -> decltype(&span[0]) {
        for (std::size_t i = defaults; i < span.size(); ++i)
            if (empty(span[i])) return &span[i];
        for (std::size_t i = 0; i < std::min(defaults, span.size()); ++i)
            if (empty(span[i])) return &span[i];
        return nullptr;
    };
    if (kind == "keystone") {
        for (KeystoneDef& k : keystones_mut())
            if (!k.name.empty() && k.name == name) hits.push_back({&k.name, &k.mod, &k.desc, nullptr, &k.id, &k.impact});
        if (hits.empty() && key == "place") {
            if (v != "new") return "keystone place = new";
            if (KeystoneDef* k = free_place(keystones_mut(), kDefaultKeystones.size(), [](const KeystoneDef& x) { return x.name.empty(); })) {
                *k = KeystoneDef{KeystoneId::StatOnly, keep_setup_name(name), "", "times picked", {StatKey::Count, 0, false}};
                return {};
            }
            return "no free keystone place (max 8)";
        }
    } else if (kind == "tree") {
        for (SpecTree& t : spec_trees_mut())
            if (!t.name.empty() && t.name == name) hits.push_back({&t.name, nullptr, &t.theme, nullptr});
        if (hits.empty() && key == "place") {
            if (SpecTree* t = free_place(spec_trees_mut(), kDefaultSpecTrees.size(), [](const SpecTree& x) { return x.name.empty(); })) {
                *t = SpecTree{};
                t->name = keep_setup_name(name);
                return {};
            }
            return "no free tree place (max 6)";
        }
    } else if (kind == "node") {
        for (SpecTree& t : spec_trees_mut())
            for (auto& tier : t.tiers)
                for (SpecNode& n : tier)
                    if (!n.name.empty() && n.name == name) hits.push_back({&n.name, &n.mod, nullptr, nullptr});
        if (hits.empty() && key == "place") {  // <tree> <tier> <col>
            const auto w = words(v);
            if (w.size() < 3) return "node place = <tree> <tier 1-3> <1-2>";
            std::string tree;
            for (std::size_t i = 0; i + 2 < w.size(); ++i) tree += (tree.empty() ? "" : " ") + w[i];
            const int tier = std::atoi(w[w.size() - 2].c_str()) - 1, col = std::atoi(w.back().c_str()) - 1;
            for (SpecTree& t : spec_trees_mut())
                if (!t.name.empty() && t.name == tree && tier >= 0 && tier < 3 && col >= 0 && col < 2) {
                    SpecNode& n = t.tiers[std::size_t(tier)][std::size_t(col)];
                    if (!n.name.empty()) return std::format("that place is taken by '{}' (remove it first)", n.name);
                    n = SpecNode{keep_setup_name(name), {StatKey::Count, 0, false}};
                    return {};
                }
            return std::format("no tree '{}' / bad tier or column", tree);
        }
    } else if (kind == "shard" || kind == "rune" || kind == "quint") {
        auto scan = [&](RuneDef& r) {
            if (!r.name.empty() && r.name == name) hits.push_back({&r.name, &r.mod, nullptr, nullptr});
        };
        if (kind == "shard")
            for (auto& row : shards_mut())
                for (RuneDef& r : row) scan(r);
        if (kind == "rune")
            for (auto& row : classic_runes_mut())
                for (RuneDef& r : row) scan(r);
        if (kind == "quint")
            for (RuneDef& r : quints_mut()) scan(r);
        if (hits.empty() && key == "place") {
            std::span<RuneDef> row;
            std::size_t defaults = 0;
            if (kind == "quint") row = quints_mut(), defaults = kDefaultQuints.size();
            else if (kind == "shard") {
                for (int i = 0; i < 3; ++i)
                    if (v == kRuneSlotNames[i]) row = shards_mut()[std::size_t(i)], defaults = 3;
            } else {
                constexpr const char* kSec[] = {"Marks", "Seals", "Glyphs"};
                for (int i = 0; i < 3; ++i)
                    if (v == kSec[i]) row = classic_runes_mut()[std::size_t(i)], defaults = std::size_t(kClassicKinds);
            }
            if (row.empty()) return std::format("{} place: {}", kind, kind == "shard" ? "Offense / Flex / Defense" : kind == "rune" ? "Marks / Seals / Glyphs" : "new");
            if (RuneDef* r = free_place(row, defaults, [](const RuneDef& x) { return x.name.empty(); })) {
                *r = RuneDef{keep_setup_name(name), {StatKey::Count, 0, false}};
                return {};
            }
            return std::format("no free {} place there", kind);
        }
    } else if (kind == "mastery") {
        for (MasteryTree& t : mastery_trees_mut())
            for (auto& tier : t.tiers)
                for (MasteryDef& m : tier)
                    if (m.max_rank && m.name == name) hits.push_back({&m.name, &m.mod, nullptr, &m.max_rank});
        if (hits.empty() && key == "place") {  // <tree> <tier>
            const auto w = words(v);
            if (w.size() < 2) return "mastery place = <tree> <tier 1-5>";
            const int tier = std::atoi(w.back().c_str()) - 1;
            for (MasteryTree& t : mastery_trees_mut())
                if (t.name == w[0] && tier >= 0 && tier < kMasteryTiers) {
                    for (MasteryDef& m : t.tiers[std::size_t(tier)])
                        if (m.max_rank == 0) {
                            m = MasteryDef{keep_setup_name(name), 1, {StatKey::Count, 0, false}};
                            return {};
                        }
                    return "no free place in that tier (3 per tier; remove one first)";
                }
            return std::format("no mastery tree '{}' or bad tier", w[0]);
        }
    } else {
        return std::format("unknown setup kind '{}' (keystone tree node shard rune quint mastery)", kind);
    }
    if (hits.empty()) return std::format("no {} named '{}' (to add one: setup.{}.{}.place = …)", kind, name, kind, name);
    if (key == "place") return {};  // (already there)
    const std::string_view new_text = keep_setup_name(v);
    for (const Hit& h : hits) {
        if (key == "name") *h.nm = new_text;
        else if ((key == "desc" || key == "theme") && h.text2) *h.text2 = new_text;
        else if (key == "removed") {
            if (v != "0") {
                *h.nm = {};
                if (h.max_rank) *h.max_rank = 0;
            }
        } else if (key == "stat" && h.mod) {
            const StatKey sk = stat_of(v);
            if (sk == StatKey::Count) return std::format("unknown stat '{}'", v);
            h.mod->key = sk;
        } else if (key == "pct" && h.mod) h.mod->pct = v != "0";
        else if (key == "value" && h.mod) {
            const std::optional<NumExpr> e = parse_num_expr(v);
            if (!e) return std::format("'{}' is not a number", v);
            h.mod->value = std::int32_t(std::clamp<std::int64_t>(apply_num_expr(*e, h.mod->value, 100), -10'000'000, 10'000'000));
        } else if (key == "effect" && h.effect) {  // [U-718]
            const auto at = std::ranges::find_if(kKeystoneEffectNames, [&](const char* n) { return v == n; });
            if (at == std::end(kKeystoneEffectNames)) return std::format("effect '{}': ElementalSurge / Stoneheart / Tailwind / FuelTheFire / ChiRush / None", v);
            *h.effect = KeystoneId(at - std::begin(kKeystoneEffectNames));
        } else if (key == "impact" && h.impact) *h.impact = new_text;
        else if (key == "max_rank" && h.max_rank) {
            const std::optional<NumExpr> e = parse_num_expr(v);
            if (!e) return std::format("'{}' is not a number", v);
            *h.max_rank = std::uint8_t(std::clamp<std::int64_t>(apply_num_expr(*e, *h.max_rank, 1), 1, 9));
        } else {
            return std::format("unknown key '{}' for a {}", key, kind);
        }
    }
    return {};
}

// ---------------------------------------------------------------- [U-535] own items
//   item.<name>.<key> = value    a name not there yet makes a new item (at the end of the table).
//   keys: every row of kItemKeys (game/item_keys.hpp: numbers in points as in the shop, 25 = +25; flags 0 / 1; names; bits; texts) and, by hand
//   below: name; group = None / Boots / ElementWard / Special; limit = Many / One / OnePerGroup; from = part, part, part; removed = 0 / 1;
//   active = a kItemActiveNames name; passive = a kItemPassiveNames name; stack_key = a stat name (none = no stacks); use_stat1 … use_stat3 =
//   <stat> <value> (none = empty); [U-614] aura = a range (its other stats go to allies around too), mech / not_with = a kMechs name (sold
//   only / not sold where it is allowed); [U-739] same_source / other_source / max_stacks / source_is / values: the stacking rule of what it
//   puts on units; [U-740] quiet = <event> [ms];
//   any other stat by its name (kStatKeyNames), pct_<stat> for "+x % of it".
namespace {
// [U-718] the name in `names` that v is (its index), or v as a number below names.size(); -1 if it is neither
int name_index(std::string_view v, std::span<const char* const> names) {
    for (std::size_t i = 0; i < names.size(); ++i)
        if (v.size() == std::string_view(names[i]).size() && std::ranges::equal(v, std::string_view(names[i]), [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); })) return int(i);
    int n = -1;
    if (const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), n); ec != std::errc{} || p != v.data() + v.size() || n < 0 || n >= int(names.size())) return -1;
    return n;
}
std::string join_names(std::span<const char* const> names) {
    std::string s;
    for (const char* n : names) s += (s.empty() ? "" : " / ") + std::string(n);
    return s;
}
// a Bits value: names joined by commas (or numbers added); none / 0 = no bit. -1: a word that is not a name
std::int64_t read_bits(std::string_view v, std::span<const char* const> names) {
    std::int64_t mask = 0;
    for (std::size_t start = 0; start <= v.size();) {
        const std::size_t c = std::min(v.find(',', start), v.size());
        const std::string part = trim(std::string(v.substr(start, c - start)));
        start = c + 1;
        if (part.empty() || part == "none") continue;
        std::int64_t n = 0;
        if (const auto [p, ec] = std::from_chars(part.data(), part.data() + part.size(), n); ec == std::errc{} && p == part.data() + part.size()) {
            mask |= n;
            continue;
        }
        const int i = name_index(part, names);
        if (i < 0) return -1;
        mask |= std::int64_t(1) << i;
    }
    return mask;
}
int stat_index(std::string_view name) {
    for (int i = 0; i < int(StatKey::Count); ++i)
        if (name == kStatKeyNames[i]) return i;
    return -1;
}
// [U-718] one row of kItemKeys → "" or why not
std::string item_key_set(ItemDef& d, const ItemKey& k, const std::string& v) {
    switch (k.kind) {
        case IKind::Flag: d.*k.flag = v != "0"; return {};
        case IKind::Text: case IKind::Item: case IKind::Skill:
            d.*k.text = v.empty() || v == "none" ? std::string_view() : keep_setup_name(v);
            return {};
        case IKind::Name: {
            const int i = name_index(v, k.names);
            if (i < 0) return std::format("{} '{}': {}", k.key, v, join_names(k.names));
            d.*k.u8 = std::uint8_t(i);
            return {};
        }
        case IKind::Bits: {
            const std::int64_t m = read_bits(v, k.names);
            if (m < 0) return std::format("{} '{}': names joined by commas: {}", k.key, v, join_names(k.names));
            if (k.u16) d.*k.u16 = std::uint16_t(std::min<std::int64_t>(m, 0xFFFF));
            else d.*k.u8 = std::uint8_t(std::min<std::int64_t>(m, 255));
            return {};
        }
        case IKind::Num: break;
    }
    const std::optional<NumExpr> e = parse_num_expr(v);
    if (!e) return std::format("'{}' is not a number", v);
    if (k.i32) d.*k.i32 = std::int32_t(std::clamp<std::int64_t>(apply_num_expr(*e, d.*k.i32, k.scale), -100'000'000, 100'000'000));
    else if (k.i16) d.*k.i16 = std::int16_t(std::clamp<std::int64_t>(apply_num_expr(*e, d.*k.i16, 1), -32'768, 32'767));
    else d.*k.u8 = std::uint8_t(std::clamp<std::int64_t>(apply_num_expr(*e, d.*k.u8, 1), 0, 255));
    return {};
}
}  // namespace

std::string item_line(const std::string& name, const std::string& key, const std::string& v) {
    if (name.empty()) return "an item needs a name";
    ++item_revision;  // [U-778] also covers edits from the embedded item maker
    std::vector<ItemDef>& all = item_store();
    auto it = std::ranges::find_if(all, [&](const ItemDef& d) { return d.name == name; });
    if (it == all.end()) {
        if (all.size() >= 2'000) return "too many items";
        all.push_back(ItemDef{.name = keep_setup_name(name), .cost = 100});
        it = all.end() - 1;
    }
    ItemDef& d = *it;
    // A catalogue row starts a fresh definition in the alias's existing slot. Do not mix in stats,
    // actives, upgrade paths or gates from another edition. All subsequent lines use the ordinary parser.
    if (key == "league_id") {
        std::uint32_t id = 0;
        const auto [end, ec] = std::from_chars(v.data(), v.data() + v.size(), id);
        if (ec != std::errc{} || end != v.data() + v.size() || !id) return "league_id must be a positive catalogue number";
        d = ItemDef{.name = d.name, .section = kItemSecLeague, .league_id = id};
        return {};
    }
    if (const ItemKey* k = find_item_key(key)) return item_key_set(d, *k, v);  // [U-718]
    if (key == "removed") return d.mod = v != "0" ? std::string_view("removed") : std::string_view(), std::string();
    if (key == "name") return d.name = keep_setup_name(v), std::string();
    if (key == "for_range") {  // [U-614] Both / Melee / Ranged
        constexpr const char* n[] = {"Both", "Melee", "Ranged"};
        for (int i = 0; i < 3; ++i)
            if (v == n[i]) return d.for_range = std::uint8_t(i), std::string();
        return std::format("for_range '{}': Both / Melee / Ranged", v);
    }
    if (key == "group") {
        constexpr const char* n[] = {"None", "Boots", "ElementWard", "Special"};
        for (int i = 0; i < 4; ++i)
            if (v == n[i]) return d.group = ItemGroup(i), std::string();
        return std::format("group '{}': None / Boots / ElementWard / Special", v);
    }
    if (key == "limit") {
        constexpr const char* n[] = {"Many", "One", "OnePerGroup"};
        for (int i = 0; i < 3; ++i)
            if (v == n[i]) return d.limit = BuyLimit(i), std::string();
        return std::format("limit '{}': Many / One / OnePerGroup", v);
    }
    if (key == "active") {  // ([U-614][U-656][U-657] the names: core/items.hpp)
        for (int i = 0; i < int(std::size(kItemActiveNames)); ++i)
            if (v == kItemActiveNames[i]) return d.active = ItemActive(i), std::string();
        return std::format("active '{}': {}", v, join_names(kItemActiveNames));
    }
    if (key == "passive") {  // [U-718]
        for (int i = 0; i < int(std::size(kItemPassiveNames)); ++i)
            if (v == kItemPassiveNames[i]) return d.passive = ItemPassive(i), std::string();
        return std::format("passive '{}': {}", v, join_names(kItemPassiveNames));
    }
    if (key == "stack_key") {  // [U-718] a stat name (none = no stacks)
        if (v.empty() || v == "none") return d.stack_key = StatKey::Count, std::string();
        const int i = stat_index(v);
        return i < 0 ? std::format("stack_key '{}' is not a stat name", v) : (d.stack_key = StatKey(i), std::string());
    }
    if (key.size() == 9 && key.starts_with("use_stat") && key[8] >= '1' && key[8] <= '3') {  // [U-718] use_stat1 … 3 = <stat> <value>
        ItemDef::More& m = d.use_stats[std::size_t(key[8] - '1')];
        std::istringstream in(v);
        std::string stat, num, more;
        in >> stat >> num >> more;
        if (stat.empty() || stat == "none") return m = {}, std::string();
        const bool pct = stat.starts_with("pct_");
        const int i = stat_index(pct ? stat.substr(4) : stat);
        const std::optional<NumExpr> e = parse_num_expr(num);
        if (i < 0 || !e || !more.empty()) return std::format("{} '{}': <stat> <value> (pct_<stat> for %; none = empty)", key, v);
        m = {StatKey(i), std::int32_t(apply_num_expr(*e, m.key == StatKey(i) && m.pct == pct ? m.value : 0, 100)), pct};
        return {};
    }
    if (const int st = read_stack_key(d.stack, key, v)) return st == 1 ? std::string() : std::format("{}: '{}' is not one of its names", key, v);  // [U-739]
    if (key == "quiet") {  // [U-740] quiet = <event> [ms]: its stats only while its carrier has not been that for a time (none = always)
        std::istringstream in(v);
        std::string ev, ms_text, more;
        in >> ev >> ms_text >> more;
        if (ev.empty() || ev == "none") return d.quiet_ms = 0, std::string();
        const auto at = std::ranges::find(kQuietNames, ev);
        std::int32_t ms = kQuietMs;
        if (!ms_text.empty())
            if (const auto [p, ec] = std::from_chars(ms_text.data(), ms_text.data() + ms_text.size(), ms); ec != std::errc{} || p != ms_text.data() + ms_text.size()) ms = -1;
        if (at == std::end(kQuietNames) || !more.empty() || ms < 1 || ms > 600'000)
            return std::format("quiet '{}': <event> [ms 1 … 600 000], the events: combat damaged attacking autoattacking cc casting moving "
                               "using_item healed hit_by_water hit_by_earth hit_by_fire hit_by_air (none = always)", v);
        return d.quiet_event = std::uint8_t(at - std::begin(kQuietNames)), d.quiet_ms = ms, std::string();
    }
    if (key == "aura") return d.aura = std::int16_t(std::clamp(std::atoi(v.c_str()), 0, 3'000)), std::string();  // [U-614] its other stats for allies around
    if (key == "mech" || key == "not_with") {  // [U-614] sold only where this mechanic is allowed / [U-656] not sold where it is (a kMechs name; none = always)
        std::uint8_t& field = key == "mech" ? d.mech : d.not_with;
        if (v.empty() || v == "none") return field = 255, std::string();
        for (std::size_t i = 0; i < std::size(kMechs); ++i)
            if (v == kMechs[i].key) return field = std::uint8_t(i), std::string();
        return std::format("{} '{}': a mechanic name (e.g. wards, relics, auras)", key, v);
    }
    if (key == "from") {
        d.from = {};
        std::size_t n = 0, start = 0;
        while (start <= v.size() && n < d.from.size()) {
            const std::size_t c = v.find(',', start);
            const std::string part = trim(v.substr(start, c == std::string::npos ? std::string::npos : c - start));
            if (!part.empty()) d.from[n++] = keep_setup_name(part);
            if (c == std::string::npos) break;
            start = c + 1;
        }
        return {};
    }
    const std::optional<NumExpr> e = parse_num_expr(v);
    if (!e) return std::format("'{}' is not a number", v);
    const bool pct = key.starts_with("pct_");
    const std::string stat = pct ? key.substr(4) : key;
    if (const int i = stat_index(stat); i >= 0) {
        ItemDef::More* free = nullptr;
        for (ItemDef::More& m : d.more) {
            if (m.key == StatKey(i) && m.pct == pct) free = &m;
            else if (!free && m.key == StatKey::Count) free = &m;
        }
        if (!free) return "at most 8 other stats on an item";
        *free = {StatKey(i), std::int32_t(apply_num_expr(*e, free->key == StatKey(i) ? free->value : 0, 100)), pct};
        if (free->value == 0) *free = {};
        return {};
    }
    return std::format("unknown key '{}' for an item", key);
}

// [U-482] any number may be relative to the official one: +30%, -20%, *1.5, +40 (core/numbers.hpp)
bool set_champion(ChampionDef& c, const std::string& key, const NumExpr& e) {
    auto put = [&](std::int32_t& f, double scale) { f = std::int32_t(std::clamp<std::int64_t>(apply_num_expr(e, f, scale), -1'000'000'000, 1'000'000'000)); };
    if (key == "hp") put(c.hp, 100);
    else if (key == "hp_per_level") put(c.hp_lvl, 100);
    else if (key == "attack") put(c.attack, 100);
    else if (key == "attack_per_level") put(c.attack_lvl, 100);
    else if (key == "ep_per_level") put(c.ep_lvl, 100);
    else if (key == "defence") put(c.def, 100);
    else if (key == "elemental_defence") put(c.edef, 100);
    else if (key == "move_speed") put(c.ms, 100);
    else if (key == "attack_range") put(c.attack_range, 1);
    else if (key == "attack_speed") put(c.as, 1);
    else if (key == "resource_max") put(c.res_max, 100);
    else if (key == "resource_regen") put(c.res_regen, 100);
    else if (key == "stat_curve") put(c.stat_curve, 1);
    else if (key == "hp_regen") put(c.base_hp_regen, 100);
    else if (key == "hp_regen_per_level") put(c.hp_regen_lvl, 100);
    else if (key == "resource_max_per_level") put(c.res_max_lvl, 100);
    else if (key == "resource_regen_per_level") put(c.res_regen_lvl, 100);
    else if (key == "defence_per_level") put(c.def_lvl, 100);
    else if (key == "elemental_defence_per_level") put(c.edef_lvl, 100);
    else if (key == "attack_speed_per_level") put(c.as_lvl, 100);
    else return false;
    return true;
}
bool set_skill(SkillDef& s, const std::string& key, const NumExpr& e) {
    auto put = [&](auto& f) {
        using T = std::remove_reference_t<decltype(f)>;
        f = T(std::clamp<std::int64_t>(apply_num_expr(e, std::int64_t(f), 1), std::numeric_limits<T>::min(), std::numeric_limits<T>::max()));
    };
    auto bounded = [&](auto& f, int low, int high) {
        const auto n = apply_num_expr(e, f, 1);
        if (n < low || n > high) return false;
        f = static_cast<std::remove_reference_t<decltype(f)>>(n);
        return true;
    };
    if (key == "cost_per_rank") return bounded(s.cost_rank, -10'000, 10'000);
    if (key == "cast_stack_on_damage") return bounded(s.cast_stack.on_damage, 0, 1);
    if (key == "cast_stack_cooldown_reduction_ms") return bounded(s.cast_stack.cooldown_reduction_ms, 0, 60'000);
    if (key == "cast_stack_power_pct") return bounded(s.cast_stack.power_pct, 0, 100);
    if (key == "cast_stack_power_pct_per_100_bonus_ad") return bounded(s.cast_stack.power_pct_per_100_bonus_ad, 0, 100);
    if (key == "cast_stack_minion_pct") return bounded(s.cast_stack.minion_pct, 0, 100);
    if (key == "cast_stack_limit") return bounded(s.cast_stack.limit, 0, 16);
    if (key == "cast_stack_window_ms") return bounded(s.cast_stack.window_ms, 0, 60'000);
    if (key == "cast_stack_double_cost") return bounded(s.cast_stack.double_cost, 0, 1);
    if (key == "cast_stack_damage") return bounded(s.cast_stack.damage, 0, 10'000);
    if (key == "cast_stack_damage_per_rank") return bounded(s.cast_stack.damage_rank, 0, 10'000);
    if (key == "cast_stack_ap_pct") return bounded(s.cast_stack.ap_pct, 0, 100);
    if (key == "cast_mana_pct") return bounded(s.cast_stack.mana_pct, 0, 100);
    if (key == "cast_stack_mana_pct") return bounded(s.cast_stack.mana_per_stack_pct, 0, 100);
    if (key == "damage") put(s.dmg);
    else if (key == "damage_per_rank") put(s.dmg_rank);
    else if (key == "ep") put(s.ep);
    else if (key == "ad") put(s.ad);
    else if (key == "ap") put(s.ap);
    else if (key == "range") put(s.range);
    else if (key == "width") put(s.width);
    else if (key == "speed") put(s.speed);
    else if (key == "radius") put(s.radius);
    else if (key == "cast_ms") put(s.cast_ms);
    else if (key == "cooldown_ms") put(s.cd_ms);
    else if (key == "cooldown_per_rank") put(s.cd_rank);
    else if (key == "cost") put(s.cost);
    else if (key == "duration_ms") put(s.dur_ms);
    else if (key == "cc_ms") put(s.cc_ms);
    else if (key == "cc_value") put(s.cc_val);
    else if (key == "knock") put(s.knock);
    else if (key == "sweet_pct") put(s.sweet_pct);
    else if (key == "ultimate") s.ultimate = apply_num_expr(e, s.ultimate, 1) != 0;  // [U-291] rank rules
    else if (key == "unlock_level") put(s.unlock_level);
    else if (key == "rank_step") put(s.rank_step);
    else if (key == "rank_cap") put(s.rank_cap);
    else if (key == "rank_limit") put(s.rank_limit);
    else return false;
    return true;
}
}  // namespace

const std::string& current_version() { return g_current; }
bool mod_enabled(std::string_view mod) { return std::ranges::find(g_mods, mod) != g_mods.end(); }
std::vector<std::string> version_pack_dirs() {
    games::Version version;
    std::vector<std::string> dirs;
    if (!games::resolve("versions",g_current,version).empty()) return dirs;
    std::error_code ec;
    for (auto it=version.layers.rbegin(); it!=version.layers.rend(); ++it)
        if (fs::is_directory(*it / "pack",ec)) dirs.push_back((*it / "pack").string());
    return dirs;
}
std::string version_pack_dir() {
    const auto dirs=version_pack_dirs();
    return dirs.empty() ? "" : dirs.front();
}
const std::string& version_linked_pack() { return g_linked_pack; }

std::vector<std::string> list_versions() {
    std::vector<std::string> out;
    for (const auto& v : games::catalog("versions",true)) out.push_back(v.id);
    // Existing maker menus rely on the official entry being first.
    std::ranges::rotate(out,std::ranges::find(out,kOfficialVersion));
    return out;
}

namespace {
// Use the same logical paths for a local chain and a self-contained download.
// Never recurse through an embedded parent twice or follow file links.
using Paths = std::vector<std::pair<fs::path,fs::path>>;
Paths content_paths(const std::string& name) {
    games::Version version;
    if (!games::resolve("versions",name,version).empty()) return {};
    Paths files;
    fs::path prefix;
    for (auto layer=version.layers.rbegin(); layer!=version.layers.rend(); ++layer) {
        std::error_code ec;
        for (fs::recursive_directory_iterator it(*layer,ec),end; !ec && it!=end; it.increment(ec)) {
            const auto& file=it->path();
            const auto rel=file.lexically_relative(*layer);
            if (rel=="inherited") { it.disable_recursion_pending(); continue; }
            if (!it->is_symlink(ec) && it->is_regular_file(ec) && file.extension()!=".info")
                files.emplace_back(prefix / rel,file);
        }
        if (ec) return {};
        prefix /= "inherited";
    }
    std::ranges::sort(files);
    return files;
}
}  // namespace

// [U-375] the same files = the same id, whatever the version is called
std::string version_id(const std::string& name) {
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&](std::string_view b) {
        for (const char c : b) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    };
    if (const auto& p = games::active(); p.enabled()) {
        mix("OwnGames/");
        mix(p.game.id);
        mix("/");
        mix(name);
        mix(p.fingerprint);
    }
    if (name == kOfficialVersion) {
        mix(kOfficialVersion);
    } else {
        const auto files=content_paths(name);
        if (files.empty()) return {};
        for (const auto& [rel,file] : files) {
            std::ifstream in(file, std::ios::binary);
            if (!in) return {};
            mix(rel.generic_string());
            mix(std::string(std::istreambuf_iterator<char>(in), {}));
        }
    }
    return std::format("{:08x}", std::uint32_t(h ^ (h >> 32)));
}

// [U-525] the next free name for what came from this server: "Name v1 2026-11-06", "Name v2 2026-11-09" …
std::string next_server_version_name(const std::string& server_name, const std::string& date) {
    std::string clean;
    for (const char c : server_name) clean += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' ? c : ' ';
    while (!clean.empty() && clean.back() == ' ') clean.pop_back();
    if (clean.empty()) clean = "server";
    int top = 0;
    const std::string pre = clean + " v";
    for (const std::string& v : list_versions())
        if (v.starts_with(pre)) top = std::max(top, std::atoi(v.c_str() + pre.size()));
    return std::format("{}{} {}", pre, top + 1, date);
}

// [U-374] a version's text files, to give to a player who does not have them
std::vector<std::pair<std::string, std::string>> version_files(const std::string& name) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!games::valid_id(name) || name == "own_games" || games::active().enabled()) return out;
    std::error_code ec;
    for (const auto& [rel,file] : content_paths(name)) {
        if (out.size()>=2'000 || fs::file_size(file,ec)>=8'000'000) return {};
        std::ifstream in(file,std::ios::binary);
        if (!in) return {};
        out.emplace_back(rel.generic_string(),std::string(std::istreambuf_iterator<char>(in),{}));
    }
    return out;
}

bool store_version_files(const std::string& name, const std::vector<std::pair<std::string, std::string>>& files) {
    if (games::active().enabled() || !games::valid_id(name) || name=="own_games" || name==kOfficialVersion || files.empty()) return false;
    for (const auto& [rel,data] : files) {
        if (rel.empty() || rel.front()=='/' || rel.contains("..") || rel.find_first_of("\\:")!=rel.npos || rel.contains(char(0))) return false;
        if (!(rel.ends_with(".txt") || rel.ends_with(".png") || rel.ends_with(".bmp") || rel.ends_with(".wav"))) return false;
    }
    std::error_code ec;
    const auto root=fs::path("versions"), stage=root / (".download-" + name);
    if (fs::is_symlink(root,ec)) return false;
    fs::create_directories(root,ec);
    if (ec || fs::exists(fs::symlink_status(root / name,ec)) || !fs::create_directory(stage,ec)) return false;
    for (const auto& [rel,text] : files) {
        const auto to=stage / name / rel;
        fs::create_directories(to.parent_path(),ec);
        if (ec) return false;
        std::ofstream out(to,std::ios::binary);
        out << text;
        out.close();
        if (!out) return false;
    }
    // A server version must work in isolation, even when a sibling happens to
    // have the same ID as a missing parent.
    games::Version downloaded;
    if (!games::resolve(stage,name,downloaded).empty()) return false;
    fs::rename(stage / name,root / name,ec);
    if (ec) return false;
    fs::remove(stage,ec);  // empty staging directory
    return true;
}

std::string version_description(const std::string& name) {
    games::Version version;
    if (const auto error=games::resolve("versions",name,version); !error.empty()) return error;
    return version.description;
}

// ---------------------------------------------------------------- [U-546] units set like champions
namespace {
unsigned g_unit_gen = 1;  // [U-698] the version's unit lines changed (tweak_of builds its list again)
}
std::vector<UnitTweak>& unit_tweaks() {
    static std::vector<UnitTweak> v;
    return v;
}
void clear_unit_tweaks() { unit_tweaks().clear(), ++g_unit_gen; }
std::vector<std::string> tweakable_units() {
    std::vector<std::string> out{"Melee Minion", "Ranged Minion", "Siege Minion", "Super Minion", "Turret", "Inhibitor", "Nation Shrine"};
    for (const MonsterDef& m : kMonsters) out.emplace_back(m.name);
    return out;
}
std::string apply_unit_line_to(std::vector<UnitTweak>& list, const std::string& name, const std::string& key, const std::string& v) {
    const auto names = tweakable_units();
    if (std::ranges::find(names, name) == names.end()) return std::format("no unit named '{}'", name);
    const auto bit = std::ranges::find_if(kUnitKeys, [&](const char* k) { return key == k; });
    if (bit == std::end(kUnitKeys)) return std::format("unknown key '{}' for a unit", key);
    auto it = std::ranges::find_if(list, [&](const UnitTweak& t) { return t.name == name; });
    if (it == list.end()) list.push_back({.name = name}), it = list.end() - 1;
    UnitTweak& t = *it;
    t.set |= 1u << (bit - std::begin(kUnitKeys));  // [U-698]
    if (key == "body") {
        const BodyDef* b = v == "Humanoid" ? &kHumanoidBody : v == "Slim" ? &kSlimBody : v == "Broad" ? &kBroadBody : v == "Beast" ? &kBeastBody : nullptr;
        if (!b && v != "Usual") return "body: Usual / Humanoid / Slim / Broad / Beast";
        t.body = b;
        return {};
    }
    if (key.starts_with("skill") && key.size() == 6 && key[5] >= '1' && key[5] <= '3') {
        const SkillDef* found = nullptr;
        for (const ChampionDef& c : champions())
            for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y, &c.q_own, &c.f_own, &c.g_own})
                if (!found && s->name == v) found = s;
        for (const SkillDef& s : q_options())
            if (!found && s.name == v) found = &s;
        for (const SkillDef& s : specials())
            if (!found && s.name == v) found = &s;
        if (!found && !v.empty()) return std::format("no skill named '{}'", v);
        t.skills[std::size_t(key[5] - '1')] = found;
        return {};
    }
    if (key == "aggressive") {  // [U-698]
        if (v != "0" && v != "1") return "aggressive: 0 or 1";
        t.aggressive = v == "1";
        return {};
    }
    if (const int st = read_stack_key(t.stack, key, v)) return st == 1 ? std::string() : std::format("{}: '{}' is not one of its names", key, v);  // [U-739]
    if (key.starts_with("post_mitigation_")) {  // [U-764] plain numbers: % dealt / taken (minus = less), the block in points
        const int y = std::atoi(v.c_str());
        if (key == "post_mitigation_pct") t.post_mit_dealt = std::clamp(y, -100, 1000);
        else if (key == "post_mitigation_taken_pct") t.post_mit_taken = std::clamp(y, -90, 1000);
        else t.post_mit_block = std::clamp(y, 0, 10'000);
        return {};
    }
    const int x = std::clamp(std::atoi(v.c_str()), 1, 2000);
    if (key == "hp") t.hp = x;
    else if (key == "attack") t.attack = x;
    else if (key == "defence") t.defence = x;
    else if (key == "elemental_defence") t.elemental_defence = x;
    else if (key == "move_speed") t.move_speed = x;
    else if (key == "attack_speed") t.attack_speed = x;
    else if (key == "attack_range") t.attack_range = x;
    else if (key == "size") t.size = x;
    else if (key == "respawn") t.respawn = x;  // [U-698] behaviour
    else if (key == "gold") t.gold = std::clamp(std::atoi(v.c_str()), 0, 2000);
    else if (key == "xp") t.xp = std::clamp(std::atoi(v.c_str()), 0, 2000);
    else if (key == "sight") t.sight = x;
    else if (key == "leash") t.leash = x;
    else if (key == "give_up") t.give_up = x;
    else if (key == "collision") t.collision = std::clamp(x, 10, 100);  // [U-761]
    return {};
}
std::string apply_unit_line(const std::string& name, const std::string& key, const std::string& v) {
    ++g_unit_gen;
    return apply_unit_line_to(unit_tweaks(), name, key, v);
}
// [U-698] the current map's units: the map's own lines, the version's over them (key by key), then the higher levels' lines
const UnitTweak* tweak_of(const std::string& name) {
    struct Cache {
        unsigned gen = 0, unit_gen = 0;
        const MapDef* map = nullptr;
        std::vector<UnitTweak> list;
    };
    static Cache c;
    if (c.gen != rules_gen() || c.unit_gen != g_unit_gen || c.map != &cur_map()) {
        c.gen = rules_gen(), c.unit_gen = g_unit_gen, c.map = &cur_map();
        c.list.clear();
        const auto& own = cur_map().rules.units;
        for (const UnitLine& l : own) (void)apply_unit_line_to(c.list, l.name, l.key, l.value);
        for (const UnitTweak& t : unit_tweaks()) {  // the version: only the keys it set
            auto it = std::ranges::find_if(c.list, [&](const UnitTweak& o) { return o.name == t.name; });
            if (it == c.list.end()) {
                c.list.push_back(t);
                continue;
            }
            UnitTweak& o = *it;
            auto take = [&](int bit, auto UnitTweak::*f) {
                if (t.set & (1u << bit)) o.*f = t.*f;
            };
            take(0, &UnitTweak::hp), take(1, &UnitTweak::attack), take(2, &UnitTweak::defence), take(3, &UnitTweak::elemental_defence);
            take(4, &UnitTweak::move_speed), take(5, &UnitTweak::attack_speed), take(6, &UnitTweak::attack_range), take(7, &UnitTweak::size);
            take(8, &UnitTweak::body);
            for (int s = 0; s < 3; ++s)
                if (t.set & (1u << (9 + s))) o.skills[std::size_t(s)] = t.skills[std::size_t(s)];
            take(12, &UnitTweak::respawn), take(13, &UnitTweak::gold), take(14, &UnitTweak::xp), take(15, &UnitTweak::sight);
            take(16, &UnitTweak::leash), take(17, &UnitTweak::give_up), take(18, &UnitTweak::aggressive);
            take(19, &UnitTweak::collision);  // ([U-764] the [U-761] key was not laid over a map's own line)
            take(20, &UnitTweak::post_mit_dealt), take(21, &UnitTweak::post_mit_taken), take(22, &UnitTweak::post_mit_block);  // [U-764]
            if (t.set & (1u << 23)) o.stack.same = t.stack.same;  // [U-739] the stacking rule, part by part
            if (t.set & (1u << 24)) o.stack.other = t.stack.other;
            if (t.set & (1u << 25)) o.stack.max = t.stack.max;
            if (t.set & (1u << 26)) o.stack.by = t.stack.by;
            if (t.set & (1u << 27)) o.stack.combine = t.stack.combine;
            o.set |= t.set;
        }
        const MapRules r = cur_rules();  // the levels over the version (its lines for this map, the mode, the rules, the patches)
        for (std::size_t i = own.size(); i < r.units.size(); ++i) (void)apply_unit_line_to(c.list, r.units[i].name, r.units[i].key, r.units[i].value);
    }
    for (const UnitTweak& t : c.list)
        if (t.name == name) return &t;
    return nullptr;
}

std::string apply_item_line(const std::string& name, const std::string& key, const std::string& v) { return item_line(name, key, v); }
std::int64_t item_key_number(const ItemDef& d, const ItemKey& k) {  // [U-718]
    if (k.flag) return d.*k.flag;
    if (k.i32) return d.*k.i32 / k.scale;
    if (k.i16) return d.*k.i16;
    if (k.u16) return d.*k.u16;
    return k.u8 ? d.*k.u8 : 0;
}
std::string_view item_key_text(const ItemDef& d, const ItemKey& k) { return k.text ? d.*k.text : std::string_view(); }
std::string apply_setup_text(const std::string& kind, const std::string& name, const std::string& key, const std::string& v) { return apply_setup_line(kind, name, key, v); }

// ---------------------------------------------------------------- [U-698] the number lines (tables) and the patches
namespace {
std::recursive_mutex g_apply_mu;  // the server thread and the game's thread (practice) apply the same version: one at a time
std::string g_pack_data, g_pack_error;  // [U-698] the lobby's packs' data (game/packs.hpp)
struct TableLine {
    std::string k, v, where;  // where: "line 12" / "patches/x.txt line 3" (the errors)
};
std::vector<TableLine> g_tables;          // the version's own number lines (every case)
std::vector<std::vector<TableLine>> g_patch_tables;  // each patch's number lines (same order as version_patches())
std::vector<std::size_t> g_applied;      // the patches whose number lines are in the tables now
bool is_table_kind(std::string_view k) {
    for (std::string_view kind : {"champion.", "skill.", "setup.", "aspect.", "unit.", "item."})
        if (k.starts_with(kind)) return true;
    return false;
}
// one number line of a version ("champion.<name>.<key>", "skill.…", "setup.…", "aspect.…", "unit.…", "item.…") → "" or why not.
// only: a patch for these champions alone (champion / skill / aspect lines of theirs; the shared tables cannot be for one champion)
// [U-769] one: only this champion, which joins the roster now (its lines; nothing else changes)
std::string apply_table_line(const std::string& k, const std::string& v, const std::vector<std::string>& only, ChampionDef* one = nullptr) {
    const auto d1 = k.find('.'), d2 = k.rfind('.');
    if (d1 == std::string::npos || d1 == d2) return "write champion.<name>.<key>, skill.<name>.<key> or item.<name>.<key>";
    const std::string kind = k.substr(0, d1), what = k.substr(d1 + 1, d2 - d1 - 1), key = k.substr(d2 + 1);
    auto mine = [&](std::string_view champ) { return only.empty() || std::ranges::find(only, champ) != only.end(); };
    if (!only.empty() && (kind == "setup" || kind == "unit" || kind == "item"))
        return std::format("a {} line cannot be for one champion (when.champion): it changes the whole table", kind);
    if (one && kind != "champion" && kind != "skill" && kind != "aspect") return {};  // [U-769]
    // [U-769] a champion line for a champion that is not in the roster (yet): it waits for it (version_champion_joined)
    const auto here = [&](std::string_view champ) { return one ? one->name == champ : std::ranges::any_of(champions(), [&](const ChampionDef& c) { return c.name == champ; }); };
    if (kind == "setup") {  // [U-483] setup.<kind>.<name>.<key>
        const auto d3 = what.find('.');
        if (d3 == std::string::npos) return "write setup.<kind>.<name>.<key>";
        return apply_setup_line(what.substr(0, d3), what.substr(d3 + 1), key, v);
    }
    if (kind == "aspect") {  // [U-680] [fin-aspects] aspect.<champion>.<aspect id>.<key> (champion names have no dots)
        const auto d3 = what.find('.');
        if (d3 == std::string::npos) return "write aspect.<champion>.<aspect id>.<key>";
        if (!mine(what.substr(0, d3))) return std::format("'{}' is not a champion of this patch (when.champion)", what.substr(0, d3));
        if (!here(what.substr(0, d3))) return {};  // [U-769]
        return apply_aspect_line(what.substr(0, d3), what.substr(d3 + 1), key, v);
    }
    if (kind == "unit") return apply_unit_line(what, key, v);  // [U-546] unit.<name>.<key>
    if (kind == "item") return item_line(what, key, v);         // [U-535] item.<name>.<key>
    const std::optional<NumExpr> value = parse_num_expr(v);   // [U-482]
    if (!value) return std::format("'{}' is not a number (570, +40, -20%, *1.5 …)", v);
    bool found = false, key_ok = true;
    const std::span<ChampionDef> roster = one ? std::span<ChampionDef>(one, 1) : champions_mut();  // [U-769]
    if (kind == "champion") {
        if (!mine(what)) return std::format("'{}' is not a champion of this patch (when.champion)", what);
        for (ChampionDef& c : roster)
            if (c.name == what) found = true, key_ok = set_champion(c, key, *value);
        if (!found && !one) {  // [U-769] not in the roster (yet): only its key is checked
            ChampionDef probe;
            found = true, key_ok = set_champion(probe, key, *value);
        }
    } else if (kind == "skill") {
        for (ChampionDef& c : roster) {
            if (!mine(c.name)) continue;
            for (SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y, &c.q_own, &c.f_own, &c.g_own})
                if (s->name == what && !s->name.empty()) found = true, key_ok = key_ok && set_skill(*s, key, *value);
        }
        if (one) return key_ok ? std::string() : std::format("unknown key '{}'", key);  // ([U-769] the shared tables had theirs)
        if (only.empty()) {  // (the Q options and specials are shared: never for one champion)
            for (SkillDef& s : q_options_mut())
                if (s.name == what) found = true, key_ok = key_ok && set_skill(s, key, *value);
            for (SkillDef& s : specials_mut())
                if (s.name == what) found = true, key_ok = key_ok && set_skill(s, key, *value);
        }
    } else {
        return std::format("unknown '{}' (champion / skill / item / setup / unit / map / aspect / rule / allow / a game key)", kind);
    }
    if (!found && kind == "skill") {  // [U-769] a skill of a champion that is not in the roster (yet): only its key is checked
        SkillDef probe;
        found = true, key_ok = set_skill(probe, key, *value);
    }
    if (!found) return std::format("no {} named '{}'{}", kind, what, only.empty() ? "" : " of this patch's champions");
    if (!key_ok) return std::format("unknown key '{}'", key);
    return {};
}
// the tables: official numbers, then the version's own lines, then these patches' lines ("" or the first error)
std::string apply_tables(const std::vector<std::size_t>& patches) {
    restore_official_numbers();
    std::string error;
    for (const TableLine& t : g_tables)
        if (error.empty())
            if (std::string e = apply_table_line(t.k, t.v, {}); !e.empty()) error = std::format("{}: {}", t.where, e);
    for (const std::size_t p : patches)
        for (const TableLine& t : g_patch_tables[p])
            if (error.empty())
                if (std::string e = apply_table_line(t.k, t.v, version_patches()[p].champions); !e.empty())
                    error = std::format("patch '{}', {}: {}", version_patches()[p].name, t.where, e);
    if (error.empty()) sync_own_slots();
    if (error.empty()) error = check_all_aspects();  // [U-680] [fin-aspects] (the lines of one aspect may come in any order: checked at the end)
    aspects_changed();
    return error;
}
std::vector<std::size_t> holding_table_patches() {
    std::vector<std::size_t> out;
    for (std::size_t p = 0; p < version_patches().size() && p < g_patch_tables.size(); ++p)
        if (!g_patch_tables[p].empty() && patch_holds(version_patches()[p])) out.push_back(p);
    return out;
}
// [U-739] the game's stacking table (core/status.hpp usual_stack)
std::array<StackRule, kStackKinds> game_stack_table() {
    std::array<StackRule, kStackKinds> t{};
    for (int k = 0; k < kStackKinds; ++k) t[std::size_t(k)] = usual_stack(k);
    return t;
}
// [U-739] one version line stack.<effect> = <same> <other> [max stacks] [Unit / Skill / Item] [Add / Multiply / MultiplyPct / Diminishing]:
// <effect> a status name (Stun, Slow, Burn …) or stat / area / aura; "Usual" for a part keeps the game's. "" or why not
std::string set_stack_line(std::array<StackRule, kStackKinds>& t, std::string_view effect, std::string_view v) {
    const int kind = stack_kind_by_name(effect);
    if (kind < 0) return std::format("stack.{}: not a status name (Stun, Slow, Burn …) nor stat / area / aura", effect);
    std::istringstream in{std::string(v)};
    std::string w;
    StackRule r{};
    int at = 0;
    while (in >> w) {
        const int ok = at == 0 ? read_stack_key(r, "same_source", w) : at == 1 ? read_stack_key(r, "other_source", w)
                     : !w.empty() && w[0] >= '0' && w[0] <= '9' ? read_stack_key(r, "max_stacks", w)
                     : read_stack_key(r, "source_is", w) == 1 ? 1 : read_stack_key(r, "values", w);
        if (ok != 1) return std::format("stack.{}: '{}' (write <same source> <other sources> [max stacks] [Unit / Skill] [values]: Refresh Extend Add Strongest Newest First Never)", effect, w);
        ++at;
    }
    if (at < 2) return std::format("stack.{}: write two rules at least, the same source's and the other sources' (e.g. Refresh Strongest)", effect);
    t[std::size_t(kind)] = stack_over(r, usual_stack(kind));
    return {};
}
std::vector<std::string> list_words(std::string_view v) {
    std::vector<std::string> out;
    while (!v.empty()) {
        const std::size_t c = v.find(',');
        if (std::string w = trim(std::string(v.substr(0, c))); !w.empty()) out.push_back(std::move(w));
        v = c == std::string_view::npos ? std::string_view{} : v.substr(c + 1);
    }
    return out;
}
}  // namespace

const std::string& version_snapshot() { return g_parsed_lines; }
std::string apply_version(const std::string& name, int* changes) {
    std::scoped_lock lock(g_apply_mu);  // [U-698]
    restore_official_numbers();
    g_current = kOfficialVersion;
    g_mods.clear(), g_linked_pack.clear();  // [U-478]
    g_tables.clear(), g_patch_tables.clear(), g_applied.clear();  // [U-698]
    set_map_overrides({});                  // [U-578]
    set_version_rule_values({}, {});        // [U-590]
    set_version_allow({});                  // [U-591]
    stack_table() = game_stack_table();     // [U-739]
    set_version_epic({});                   // [U-689] [sec-epic]
    set_version_patches({});                // [U-698]
    if (changes) *changes = 0;
    g_parsed_lines.clear();
    if (name == kOfficialVersion && g_pack_data.empty()) return {};
    games::Version version;
    if (const auto error=games::resolve("versions",name,version); !error.empty()) return error;
    int n = 0;
    std::string error;
    std::vector<MapOverride> map_changes;  // [U-578] ([U-698] map id "*": every map — the game keys too)
    std::vector<std::pair<std::string, std::string>> epic_lines;  // [U-689] [sec-epic]
    RuleValues rules;                                          // [U-590] rule.<key> …
    std::vector<std::pair<std::string, RuleValues>> champ_rules;  // … rule.<champion>.<key>
    AllowList allow;                                           // [U-591] allow.<name>
    std::array<StackRule, kStackKinds> stacks = game_stack_table();  // [U-739] stack.<effect>
    std::vector<Patch> patches;                                // [U-698] the version's patches
    // [U-698] one file's lines: the version itself (version.txt, until its first "[patch <name>]") or one patch (a block / a patches/*.txt)
    auto read_lines = [&](std::istream& file, const std::string& where, Patch* patch) {
        g_parsed_lines += patch ? "[patch " + patch->name + "]\n" : "[version]\n";
        int line_no = 0;
        for (std::string line; std::getline(file, line) && error.empty();) {
            ++line_no;
            if (const auto h = line.find('#'); h != std::string::npos) line.resize(h);
            line = trim(line);
            if (line.empty()) continue;
            const std::string at = std::format("{}line {}", where, line_no);
            g_parsed_lines += line + "\n";
            if (line == "[version]") {  // [U-698] back to the version's own lines (pack data: one file after another)
                patch = nullptr;
                continue;
            }
            if (line.starts_with("[patch") && line.ends_with(']')) {  // [U-698] a patch block in version.txt
                patches.push_back({.name = trim(line.substr(6, line.size() - 7)), .file = where.empty() ? "version.txt" : where});
                if (patches.back().name.empty()) patches.back().name = std::format("patch {}", patches.size());
                patch = &patches.back();
                continue;
            }
            const auto eq = line.find('=');
            if (eq == std::string::npos) {
                error = std::format("{}: no '='", at);
                break;
            }
            const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
            if (patch) {  // ---- [U-698] inside a patch: its name, what it is, its conditions, then any version line
                if (k == "name") { patch->name = v; continue; }
                if (k == "desc" || k == "description") { patch->desc = v; continue; }
                if (k == "when.map") {
                    patch->maps = list_words(v);
                    for (const std::string& id : patch->maps)
                        if (map_index(id) < 0) error = std::format("{}: no map with the id '{}'", at, id);
                    continue;
                }
                if (k == "when.mode") {
                    patch->modes = list_words(v);
                    for (const std::string& id : patch->modes)
                        if (mode_preset_index(id) < 0) error = std::format("{}: no mode preset with the id '{}'", at, id);
                    continue;
                }
                if (k == "when.champion") {
                    patch->champions = list_words(v);  // ([U-769] a name not in the roster yet is fine: pack champions join later)
                    continue;
                }
                if (k == "when.systems") {  // the lobby's rule set: core (= as the map and version say), league, dota, smite
                    for (const std::string& w : list_words(v)) {
                        static constexpr std::string_view kSys[] = {"core", "league", "dota", "smite"};
                        const auto it = std::ranges::find(kSys, w);
                        if (it == std::end(kSys)) error = std::format("{}: when.systems is core, league, dota or smite (not '{}')", at, w);
                        else patch->rulesets.push_back(std::uint8_t(it - std::begin(kSys)));
                    }
                    continue;
                }
                if (is_table_kind(k) && !k.starts_with("unit.")) {  // (unit lines are settings of the level Patch: over the mode and the rules)
                    patch->tables.push_back({k, v});
                    patch->line_nos.push_back(line_no);
                    ++n;
                    continue;
                }
                if (k.starts_with("map.")) {
                    error = std::format("{}: inside a patch write the map setting alone and the map in when.map", at);
                    break;
                }
                if (k.starts_with("stack.")) {  // [U-739]
                    error = std::format("{}: stack.<effect> lines belong to the version itself, not to a patch", at);
                    break;
                }
                if (!patch->champions.empty() && !k.starts_with("rule.") && game_key_index(k) < 0) {
                    error = std::format("{}: a patch for one champion changes only rule.<key> lines and game keys", at);
                    break;
                }
                MapRules probe;
                if (!set_map_rule(probe, k, v) || (k == "champions" && !check_champion_list(v).empty())) {
                    error = std::format("{}: bad patch line '{}' = '{}'", at, k, v);
                    break;
                }
                patch->settings.push_back({k, v});
                ++n;
                continue;
            }
            if (k == "description" || k == "base" || k == "season" || k == "patch" || k == "title") continue;
            if (k == "mods") {  // [U-478] mods = lol, other
                std::string w;
                for (char ch : v + " ") {
                    if (ch == ' ' || ch == ',') {
                        if (!w.empty()) g_mods.push_back(w), ++n;
                        w.clear();
                    } else {
                        w += ch;
                    }
                }
                continue;
            }
            if (k == "resource_pack") {
                g_linked_pack = v;
                continue;
            }
            if (k.starts_with("stack.")) {  // [U-739] stack.<effect> = <same> <other> [max stacks] [Unit / Skill] [values] (every map)
                if (const std::string bad = set_stack_line(stacks, k.substr(6), v); !bad.empty()) {
                    error = std::format("{}: {}", at, bad);
                    break;
                }
                ++n;
                continue;
            }
            if (k.starts_with("allow.")) {  // [U-591] allow.<section / stat / mechanic> = 0 / 1 (every map)
                if (!set_allow(allow, k.substr(6), v)) {
                    error = std::format("{}: bad allow line '{}' = '{}' (a section, stat or mechanic; 0 or 1)", at, k, v);
                    break;
                }
                ++n;
                continue;
            }
            if (game_key_index(k) >= 0) {  // [U-698] a game key for every map (map.<id>.<key>: for one map)
                GameKeys probe;
                if (!set_game_key(probe, k, v)) {
                    error = std::format("{}: bad value '{}' for {}", at, v, k);
                    break;
                }
                if (k == "champions")
                    if (const std::string bad = check_champion_list(v); !bad.empty()) {
                        error = std::format("{}: no champion named '{}'", at, bad);
                        break;
                    }
                map_changes.push_back({"*", k, v});
                ++n;
                continue;
            }
            if (k.starts_with("variant.")) {  // [U-698] variant.<asset id> = 02, 01, base: the order of a model's variants (game/packs.hpp)
                MapRules probe;
                if (!set_map_rule(probe, k, v)) {
                    error = std::format("{}: bad variant line '{}' = '{}' (numbers like 01 and base, comma separated)", at, k, v);
                    break;
                }
                map_changes.push_back({"*", k, v});
                ++n;
                continue;
            }
            if (k == "rule.epic_era" || k.starts_with("epic.")) {  // [U-689] [sec-epic] the League-like objectives, every map
                if (!check_epic_line(k == "rule.epic_era" ? std::string_view("epic_era") : std::string_view(k), v)) {
                    error = std::format("{}: bad objective line '{}' = '{}'", at, k, v);
                    break;
                }
                epic_lines.push_back({k == "rule.epic_era" ? std::string("epic_era") : k, v});
                ++n;
                continue;
            }
            if (k.starts_with("rule.")) {  // [U-590] rule.<key> = value (every map) / rule.<champion>.<key> = value (one champion)
                const std::string rest = k.substr(5);
                auto dot = rest.rfind('.');
                if (rest.starts_with("dota.")) dot = std::string::npos;  // ([sec-dota] a dota.<key> has a dot of its own: rule.dota.<key> …
                else if (const auto dk = rest.find(".dota."); dk != std::string::npos) dot = dk;  // … rule.<champion>.dota.<key>)
                // [U-732] the other keys with a dot of their own (turret.target, talent.level …): rule.<key>, rule.<champion>.<key>
                if (std::ranges::any_of(kRules, [&](const RuleInfo& r) { return rest == r.key; })) dot = std::string::npos;
                else
                    for (const RuleInfo& r : kRules)
                        if (const std::string_view rk = r.key; rk.contains('.') && rest.size() > rk.size() + 1 && rest.ends_with(rk) && rest[rest.size() - rk.size() - 1] == '.')
                            dot = std::min(dot, rest.size() - rk.size() - 1);
                RuleValues* into = &rules;
                if (dot != std::string::npos) {
                    const std::string who = rest.substr(0, dot);  // ([U-769] a name not in the roster yet is fine: pack champions join later)
                    auto it = std::ranges::find_if(champ_rules, [&](const auto& p) { return p.first == who; });
                    if (it == champ_rules.end()) it = champ_rules.insert(champ_rules.end(), {who, RuleValues{}});
                    into = &it->second;
                }
                if (!set_rule_value(*into, dot == std::string::npos ? rest : rest.substr(dot + 1), v)) {
                    error = std::format("{}: bad rule '{}' = '{}'", at, k, v);
                    break;
                }
                ++n;
                continue;
            }
            if (k.starts_with("map.")) {  // [U-578] map.<map id>.<key> = value (classic_recall, sky_events, day_night, day_seconds, vision_pct,
                                          // vision_shape, [U-590] rule.<key>, [U-698] a game key …: the key may have dots, the map id has
                                          // none; "*" = every map)
                const auto d3 = k.find('.', 4);
                if (d3 == std::string::npos) {
                    error = std::format("{}: write map.<map id>.<key>", at);
                    break;
                }
                const std::string id = k.substr(4, d3 - 4), mkey = k.substr(d3 + 1);
                MapRules probe;
                if (!set_map_rule(probe, mkey, v)) {
                    error = std::format("{}: bad map setting '{}' = '{}'", at, mkey, v);
                    break;
                }
                map_changes.push_back({id, mkey, v});
                ++n;
                continue;
            }
            if (is_table_kind(k)) {  // [U-698] the number lines: kept, applied below (and again when a patch's case changes)
                g_tables.push_back({k, v, at});
                ++n;
                continue;
            }
            error = std::format("{}: unknown '{}' (champion / skill / item / setup / unit / map / aspect / rule / allow / a game key)", at,
                                k.substr(0, k.find('.')));
        }
    };
    // Every layer starts outside a conditional block. The ordinary rules remain
    // at version priority, then holding conditions apply in parent-to-child order.
    for (const auto& layer : version.layers) {
        std::ifstream in(layer / "version.txt");
        const auto prefix=layer.generic_string()+"/";
        if (!in) { error=prefix+"version.txt not found"; break; }
        read_lines(in, prefix+"version.txt ", nullptr);
        if (!error.empty()) break;
        std::vector<fs::path> files;
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(layer / "patches", ec))
            if (!e.is_symlink(ec) && e.is_regular_file(ec) && e.path().extension() == ".txt") files.push_back(e.path());
        std::ranges::sort(files);
        for (const fs::path& f : files) {
            if (!error.empty()) break;
            std::ifstream pf(f);
            if (!pf) { error=f.string()+" cannot be read"; break; }
            patches.push_back({.name = f.stem().string(), .file = "patches/" + f.filename().string()});
            read_lines(pf, prefix+"patches/" + f.filename().string() + " ", &patches.back());
        }
    }
    if (error.empty() && !g_pack_data.empty()) {  // [U-698] the lobby's packs' data: after the version's own lines (game/packs.hpp)
        std::istringstream pd(g_pack_data);
        read_lines(pd, "pack data ", nullptr);
    }
    for (const Patch& p : patches) {  // the patches' number lines, kept apart
        g_patch_tables.emplace_back();
        for (std::size_t i = 0; i < p.tables.size(); ++i)
            g_patch_tables.back().push_back({p.tables[i].first, p.tables[i].second, std::format("line {}", p.line_nos[i])});
    }
    if (error.empty()) {  // every number line is checked once (each patch too, whatever its case), then the ones that hold now stay
        set_version_patches(patches);
        std::vector<std::size_t> every(patches.size());
        for (std::size_t p = 0; p < every.size(); ++p) every[p] = p;
        error = apply_tables(every);
    }
    if (!error.empty()) {
        restore_official_numbers();
        aspects_changed();
        g_mods.clear(), g_linked_pack.clear(), g_tables.clear(), g_patch_tables.clear();
        set_version_patches({});
        g_parsed_lines.clear();
        return error;
    }
    set_map_overrides(std::move(map_changes));  // [U-578] they win over the maps' own settings
    set_version_rule_values(rules, std::move(champ_rules));  // [U-590]
    set_version_allow(allow);                                // [U-591]
    stack_table() = stacks;                                  // [U-739]
    set_version_epic(std::move(epic_lines));                 // [U-689] [sec-epic]
    g_applied = holding_table_patches();                     // [U-698]
    (void)apply_tables(g_applied);
    g_current = name;
    if (changes) *changes = n;
    return {};
}

// [U-698] the lobby's packs' data: the version again with it (the same text twice — the server and the game's thread — does nothing)
void set_pack_data(const std::string& text) {
    std::scoped_lock lock(g_apply_mu);
    if (text == g_pack_data && g_pack_error.empty()) return;
    g_pack_data = text, g_pack_error.clear();
    const std::string name = g_current;
    if (std::string e = apply_version(name); !e.empty()) {  // a bad line: none of the packs' data (the reason is kept for the lobby)
        g_pack_error = e, g_pack_data.clear();
        (void)apply_version(name);
        std::fprintf(stderr, "pack data refused: %s\n", e.c_str());
    }
}
const std::string& pack_data() { return g_pack_data; }
const std::string& pack_data_error() { return g_pack_error; }

// [U-698] the map, the mode preset or the lobby's systems changed: the patches whose case holds now change the tables (only when the
// set of holding patches with number lines changed; the same case twice — the server and the game's thread — does nothing)
void version_context_changed() {
    std::scoped_lock lock(g_apply_mu);
    if (g_patch_tables.empty()) return;  // ([U-698] the official version with pack data may have patches too)
    std::vector<std::size_t> now = holding_table_patches();
    if (now == g_applied) return;
    g_applied = std::move(now);
    (void)apply_tables(g_applied);  // (every line was checked when the version was read)
}
void version_champion_joined(ChampionDef& c) {  // [U-769]
    std::scoped_lock lock(g_apply_mu);
    for (const TableLine& t : g_tables) (void)apply_table_line(t.k, t.v, {}, &c);
    for (const std::size_t p : g_applied)
        if (p < g_patch_tables.size())
            for (const TableLine& t : g_patch_tables[p]) (void)apply_table_line(t.k, t.v, version_patches()[p].champions, &c);
}
std::vector<std::pair<std::string, std::string>> version_unit_lines() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const TableLine& t : g_tables)
        if (t.k.starts_with("unit.")) out.push_back({t.k, t.v});
    return out;
}
std::vector<std::string> active_patch_names() {
    std::vector<std::string> out;
    for (const Patch& p : version_patches())
        if (patch_holds(p)) out.push_back(p.champions.empty() ? p.name : std::format("{} ({})", p.name, p.champions.front()));
    return out;
}

}  // namespace em
