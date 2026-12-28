// [U-698][U-700][U-701] The entering-game pipeline: game keys, the server's rules, patches, the trace (see pipeline.hpp).
#include "game/match/pipeline.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>
#include <map>

#include "game/content.hpp"
#include "game/loadout/loadout.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/match/game_rules.hpp"
#include "game/match/maps.hpp"
#include "game/match/modes.hpp"
#include "game/match/setup_parts.hpp"  // [U-742]
#include "game/packs.hpp"  // [U-698] the packs' game loadouts
#include "game/versions.hpp"  // version_unit_lines

namespace em {

namespace {
std::string trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return std::string(s);
}
std::vector<std::string> split_list(std::string_view v) {
    std::vector<std::string> out;
    while (!v.empty()) {
        const std::size_t c = v.find(',');
        if (std::string w = trim(v.substr(0, c)); !w.empty()) out.push_back(std::move(w));
        v = c == std::string_view::npos ? std::string_view{} : v.substr(c + 1);
    }
    return out;
}
template <std::size_t N>
bool one_of(const std::string& w, const char* const (&list)[N]) {
    return std::ranges::any_of(list, [&](const char* k) { return w == k; });
}
}  // namespace

// ================================================================ game keys
int game_key_index(std::string_view key) {
    for (std::size_t i = 0; i < std::size(kGameKeys); ++i)
        if (key == kGameKeys[i].key) return int(i);
    return -1;
}

bool set_game_key(GameKeys& g, std::string_view key, std::string_view value) {
    const int i = game_key_index(key);
    if (i < 0) return false;
    const std::string v = trim(value);
    if (v.empty() || v == "-") return g.set[std::size_t(i)] = false, g.v[std::size_t(i)].clear(), true;
    const std::vector<std::string> words = split_list(v);
    static constexpr const char* kParts[] = {"keystone", "tree", "shards", "runes", "quints", "masteries", "aspects", "all", "none"};
    static constexpr const char* kSystems[] = {"auto", "core", "league", "dota", "smite"};
    for (const std::string& w : words) {
        bool ok = true;
        switch (GK(i)) {
            case GK::LoadoutParts: ok = one_of(w, kParts); break;
            case GK::HudStats: ok = one_of(w, kHudStatKeys); break;
            case GK::TooltipStats: ok = one_of(w, kTooltipStatKeys); break;
            case GK::StatSystems: ok = one_of(w, kSystems); break;
            case GK::QChoices: ok = (w == "on" || w == "off") && words.size() == 1; break;
            case GK::RuneEra: ok = (w == "standard" || w == "classic" || w == "reforged" || w == "modern") && words.size() == 1; break;
            case GK::CombatProfile: ok = (w == "standard" || w == "league") && words.size() == 1; break;
            case GK::HitboxSystem: case GK::TurnSystem: ok = one_of(w, kSystems) && words.size() == 1; break;  // [U-712][U-715] one system
            case GK::HitboxCollision: ok = (w == "on" || w == "off") && words.size() == 1; break;               // [U-761]
            case GK::Talents: ok = (one_of(w, kSystems) && w != "auto") || ((w == "all" || w == "none") && words.size() == 1); break;  // [U-732]
            case GK::PartTurret: case GK::PartFountain: case GK::PartNexus: case GK::PartHomeguard: case GK::PartSpawns: case GK::PartMinions:
            case GK::PartAttackDistance:
                ok = words.size() == 1 && (w == "auto" || part_version_index(part_for_key(GK(i)), w) >= 0);  // [U-742] one version
                break;
            case GK::Champions: case GK::Count: break;  // (names: check_champion_list where the roster is known)
        }
        if (!ok) return false;
    }
    std::string norm;  // "a, b, c": one way to write it (the trace and the lobby show it)
    for (const std::string& w : words) norm += (norm.empty() ? "" : ", ") + w;
    g.v[std::size_t(i)] = norm, g.set[std::size_t(i)] = true;
    return true;
}

bool set_pick_loadout(GameKeys& g, std::string_view bits) {  // [leftovers] (the alias of loadout.parts)
    int x = 0;
    const std::string v = trim(bits);
    const auto [end, ec] = std::from_chars(v.data(), v.data() + v.size(), x);
    if (ec != std::errc() || end != v.data() + v.size()) return false;
    static constexpr std::pair<int, const char*> kBits[] = {{1, "keystone"}, {2, "tree"}, {4, "shards"}, {8, "runes, quints"}, {16, "masteries"}};
    x = std::clamp(x, 0, 31);
    std::string list = "aspects";  // (the old key never touched the aspects)
    for (const auto& [bit, parts] : kBits)
        if (x & bit) list += std::string(", ") + parts;
    return set_game_key(g, "loadout.parts", x == 31 ? "all" : list);
}

std::vector<std::pair<std::string, std::string>> game_key_lines(const GameKeys& g) {
    std::vector<std::pair<std::string, std::string>> out;
    for (std::size_t i = 0; i < std::size(kGameKeys); ++i)
        if (g.set[i]) out.push_back({kGameKeys[i].key, g.v[i]});
    return out;
}

std::string check_champion_list(std::string_view value) {
    // [U-769] a name not in the roster is fine: no champion is built in, the packs' champions join after the version and the rules are
    // read (the name matches nothing until a champion of that name joins). Only an empty name ("-" alone) is wrong.
    for (std::string w : split_list(value)) {
        if (w.starts_with('-')) w = trim(w.substr(1));
        if (w.empty()) return "-";
    }
    return {};
}

// ================================================================ the server's rules (level Rules)
namespace {
std::string g_server_rules;
MapRules g_server_level;
std::vector<std::pair<std::string, std::string>> g_server_pairs;
std::vector<Patch> g_patches;
}  // namespace

std::vector<std::pair<std::string, std::string>> rule_line_pairs(std::string_view text) {
    std::vector<std::pair<std::string, std::string>> out;
    while (!text.empty()) {
        const std::size_t n = text.find_first_of(";\n");
        std::string line(text.substr(0, n));
        text = n == std::string_view::npos ? std::string_view{} : text.substr(n + 1);
        if (const auto h = line.find('#'); h != std::string::npos) line.resize(h);
        line = trim(line);
        if (line.empty()) continue;
        // "key value" or "key = value" (both are fine: the map file's way and version.txt's way)
        std::size_t sp = line.find_first_of(" =");
        std::string key = trim(line.substr(0, sp)), value = sp == std::string::npos ? std::string() : trim(line.substr(sp + 1));
        if (value.starts_with('=')) value = trim(value.substr(1));
        out.push_back({std::move(key), std::move(value)});
    }
    return out;
}

std::string check_rule_lines(std::string_view text) {
    MapRules probe;
    for (const auto& [k, v] : rule_line_pairs(text)) {
        if (!set_map_rule(probe, k, v)) return std::format("'{} {}': not a rule, allow, map, mode or game key line", k, v);
        if (k == "champions")
            if (const std::string bad = check_champion_list(v); !bad.empty()) return std::format("champions: no champion named '{}'", bad);
    }
    return {};
}

void set_server_rules(std::string_view text) {
    if (text == g_server_rules) return;
    g_server_rules = std::string(text);
    g_server_level = MapRules{};
    g_server_pairs.clear();
    for (auto& [k, v] : rule_line_pairs(text))
        if (set_map_rule(g_server_level, k, v)) g_server_pairs.push_back({std::move(k), std::move(v)});
    rules_changed();
}
const MapRules& server_rule_level() { return g_server_level; }
const std::vector<std::pair<std::string, std::string>>& server_rule_pairs() { return g_server_pairs; }

// ================================================================ patches
void set_version_patches(std::vector<Patch> p) {
    g_patches = std::move(p);
    rules_changed();
}
const std::vector<Patch>& version_patches() { return g_patches; }

bool patch_holds(const Patch& p) {
    auto in = [](const std::vector<std::string>& l, std::string_view x) { return l.empty() || std::ranges::find(l, x) != l.end(); };
    const std::string_view mode = mode_presets()[std::size_t(std::clamp(mode_preset(), 0, int(mode_presets().size()) - 1))].id;
    return in(p.maps, cur_map().id) && in(p.modes, mode) && (p.rulesets.empty() || std::ranges::find(p.rulesets, match_ruleset()) != p.rulesets.end());
}

namespace {
struct PatchCache {
    unsigned gen = 0;
    const MapDef* map = nullptr;
    MapRules all;                                    // the active patches for every champion
    std::vector<std::pair<std::string, std::string>> lines;
    std::vector<std::pair<std::string, MapRules>> champ;  // champion name → its own patches' level
};
PatchCache& patch_cache() {
    static PatchCache c;
    if (c.gen == rules_gen() && c.map == &cur_map()) return c;
    c.gen = rules_gen(), c.map = &cur_map();
    c.all = MapRules{}, c.lines.clear(), c.champ.clear();
    for (const Patch& p : g_patches) {
        if (!patch_holds(p)) continue;
        if (p.champions.empty()) {
            for (const auto& [k, v] : p.settings) set_map_rule(c.all, k, v), c.lines.push_back({k, v});
            continue;
        }
        for (const std::string& who : p.champions) {
            auto it = std::ranges::find_if(c.champ, [&](const auto& e) { return e.first == who; });
            if (it == c.champ.end()) it = c.champ.insert(c.champ.end(), {who, MapRules{}});
            for (const auto& [k, v] : p.settings) set_map_rule(it->second, k, v);
        }
    }
    return c;
}
}  // namespace

const MapRules& patch_rules() { return patch_cache().all; }
const std::vector<std::pair<std::string, std::string>>& patch_lines() { return patch_cache().lines; }
const MapRules* patch_rules_for(int champ) {
    if (champ < 0 || champ >= int(champions().size())) return nullptr;
    const PatchCache& c = patch_cache();
    if (c.champ.empty()) return nullptr;
    const std::string_view name = champions()[std::size_t(champ)].name;
    for (const auto& [who, r] : c.champ)
        if (who == name) return &r;
    return nullptr;
}

// ================================================================ the game keys now
namespace {
// [U-698] the defaults for the sections that are on (level Game). The stat systems: stat_systems.cpp reads "auto" itself.
std::string default_key(GK k) {
    const Allowed& a = allowed();
    const std::uint8_t rs = match_ruleset();  // 1 League-like, 2 Dota-like, 3 Smite-like: that system alone
    switch (k) {
        case GK::LoadoutParts: return "keystone, tree, shards, runes, quints, masteries, aspects";
        case GK::Champions: return "all";
        case GK::QChoices: return league_combat() ? "off" : "on";
        case GK::RuneEra:
        case GK::CombatProfile: return "standard";
        case GK::TooltipStats: {
            if (league_combat()) return "attack, bonus_attack, ability_power, health";
            std::string s = "elemental_power, attack, bonus_attack";
            if (a.section[std::size_t(Section::League)] || a.section[std::size_t(Section::Smite)] || allows(StatKey::AbilityPower)) s += ", ability_power";
            return s + ", health";
        }
        case GK::StatSystems: case GK::HitboxSystem: case GK::TurnSystem: return "auto";  // ([U-712][U-715] stat_systems.cpp reads it)
        case GK::HitboxCollision: return "on";                                             // [U-761]
        case GK::PartTurret: case GK::PartFountain: case GK::PartNexus: case GK::PartHomeguard: case GK::PartSpawns: case GK::PartMinions:
        case GK::PartAttackDistance:
            return "auto";  // [U-742] as before
        case GK::Talents: return league_combat() ? "none" : "dota";  // [U-732] the Dota-like system (as before)
        case GK::HudStats: {
            if (league_combat()) return "attack, ability_power, defence, elemental_defence, attack_speed, move_speed, attack_range, haste, "
                                        "crit_chance, crit_damage, magic_pen, tenacity, omnivamp, hp_regen, heal_shield_power";
            // the first six: the system's own main stats; then everything the sections that are on use
            std::string s = rs == 1   ? "attack, ability_power, defence, elemental_defence, attack_speed, move_speed"
                            : rs == 2 ? "attack, defence, attack_speed, move_speed, strength, agility"
                            : rs == 3 ? "attack, elemental_power, defence, elemental_defence, attack_speed, move_speed"
                                      : "attack, elemental_power, defence, elemental_defence, attack_speed, move_speed";
            s += ", attack_range, haste, tenacity, model_size, cast_speed, crit_chance, crit_damage, arcane_power, martial_power, skill_amp, "
                 "omnivamp, heal_amp, self_heal, heal_shield_power, buff_power";
            if (rs != 1 && (a.section[std::size_t(Section::League)] || allows(StatKey::AbilityPower))) s += ", ability_power";
            if (a.section[std::size_t(Section::League)] || allows(StatKey::MagicPen)) s += ", magic_pen";
            if (rs == 2) s += ", intelligence";
            else if (a.section[std::size_t(Section::Dota)]) s += ", strength, agility, intelligence";
            if (a.section[std::size_t(Section::Dota)]) s += ", magic_resist";
            if (a.section[std::size_t(Section::Dota)] || a.section[std::size_t(Section::Margonem)]) s += ", evasion";
            return s + ", hp_regen, elemental_strength, grievous_on_hit, regen_cut_on_hit, shield_break, shield_break_on_hit, "
                       "post_mitigation_pct, post_mitigation_taken_pct, post_mitigation_block";  // ([U-764] core: every system)
        }
        case GK::Count: break;
    }
    return {};
}
struct KeyCache {
    unsigned gen = 0;
    const MapDef* map = nullptr;
    std::array<std::string, std::size_t(GK::Count)> value;
    std::array<Level, std::size_t(GK::Count)> level{};
    std::array<std::vector<std::string>, std::size_t(GK::Count)> list;
    std::bitset<kMaxChampions> champs;  // champion_available ([roster16] was 128: champions past it were never available)
    std::array<bool, std::size_t(LoadoutPart::Count)> parts{};
    // per champion (patches for one champion): index → its values and levels, built when asked (a map: the references stay valid)
    std::map<int, std::array<std::pair<std::string, Level>, std::size_t(GK::Count)>> per_champ;
};
// the levels that may set a game key, highest first (the champion's patches come before them: key_for)
std::array<std::pair<Level, const GameKeys*>, 6> key_levels(const MapRules& vm) {
    return {{{Level::Patch, &patch_rules().keys},
             {Level::Rules, &server_rule_level().keys},
             {Level::Rules, &lobby_part_keys()},  // [U-742] the lobby owner's picks of the setup parts (under the server's own lines)
             {Level::Mode, &preset_rules().keys},
             {Level::Version, &vm.keys},
             {Level::Map, &cur_map().rules.keys}}};
}
KeyCache& key_cache() {
    static KeyCache c;
    if (c.gen == rules_gen() && c.map == &cur_map()) return c;
    c.gen = rules_gen(), c.map = &cur_map();
    c.per_champ.clear();
    const MapRules vm = version_map_rules();
    const auto lv = key_levels(vm);
    for (std::size_t k = 0; k < std::size_t(GK::Count); ++k) {
        c.level[k] = Level::Game;
        c.value[k] = default_key(GK(k));
        for (const auto& [l, g] : lv)
            if (const std::string* v = g->get(GK(k))) {
                c.value[k] = *v, c.level[k] = l;
                break;
            }
        c.list[k] = split_list(c.value[k]);
    }
    // the champions available: left to right ("all", a name, "-" a name); a list that starts with "-": from all ([U-769] the old words
    // "own" and "builtin" are "all" now: no champion is built in)
    c.champs.reset();
    const auto& cl = c.list[std::size_t(GK::Champions)];
    const int n = std::min<int>(int(champions().size()), int(kMaxChampions));
    if (cl.empty() || cl.front().starts_with('-'))
        for (int i = 0; i < n; ++i) c.champs[std::size_t(i)] = true;
    for (const std::string& w : cl) {
        const bool off = w.starts_with('-');
        const std::string name = off ? trim(std::string_view(w).substr(1)) : w;
        for (int i = 0; i < n; ++i)
            if (name == "all" || name == "own" || name == "builtin" || champions()[std::size_t(i)].name == name)  // ([U-769] old words: all)
                c.champs[std::size_t(i)] = !off;
    }
    // loadout parts
    const auto& pl = c.list[std::size_t(GK::LoadoutParts)];
    c.parts.fill(false);
    for (const std::string& w : pl)
        for (std::size_t p = 0; p < c.parts.size(); ++p)
            if (w == "all" || w == kLoadoutPartKeys[p]) c.parts[p] = true;
    if (c.value[std::size_t(GK::RuneEra)] != "standard") c.parts.fill(false);
    return c;
}
const std::pair<std::string, Level>& key_for(GK k, int champ) {
    KeyCache& c = key_cache();
    auto [it, fresh] = c.per_champ.try_emplace(champ);
    if (fresh) {
        const MapRules* pc = patch_rules_for(champ);
        for (std::size_t i = 0; i < std::size_t(GK::Count); ++i)
            it->second[i] = pc && pc->keys.get(GK(i)) ? std::pair{*pc->keys.get(GK(i)), Level::Patch} : std::pair{c.value[i], c.level[i]};
    }
    return it->second[std::size_t(k)];
}
}  // namespace

std::string picked_game_key(GK k) {  // [U-742] (no default_key: it asks the allow lists)
    const MapRules vm = version_map_rules();
    for (const auto& [l, g] : key_levels(vm))
        if (const std::string* v = g->get(k)) return *v;
    return {};
}

bool league_combat() {
    // Avoid game_key's defaults here. Those query the resolved allow list
    // which itself needs the combat profile during initialisation.
    static unsigned gen = 0;
    static const MapDef* map = nullptr;
    static bool league = false;
    if (gen != rules_gen() || map != &cur_map()) {
        gen = rules_gen();
        map = &cur_map();
        league = picked_game_key(GK::CombatProfile) == "league";
    }
    return league;
}

bool q_choices_enabled() { return game_key(GK::QChoices) == "on"; }

std::uint8_t rune_era() {
    const auto& era = game_key(GK::RuneEra);
    return era == "classic" ? 1 : era == "reforged" ? 2 : era == "modern" ? 3 : 0;
}

bool sky_enabled() {
    if (league_combat()) return false;
    static unsigned gen = 0;
    static const MapDef* map = nullptr;
    static bool enabled = false;
    if (gen != rules_gen() || map != &cur_map()) {
        gen = rules_gen();
        map = &cur_map();
        const auto rules = cur_rules();
        enabled = rules.day_night || rules.sky_events;
    }
    return enabled;
}

bool match_key_visible(std::string_view key) {
    if (!sky_enabled() && (key == "day_night" || key == "day_seconds" || key == "sky_events" ||
        key.find("moon") != key.npos || key.find("comet") != key.npos || key.find("eclipse") != key.npos)) return false;
    for (const auto prefix : {"allow.", "stat."}) if (key.starts_with(prefix)) key.remove_prefix(std::string_view(prefix).size());
    const auto field = key.substr(key.rfind('.') + 1);
    for (std::size_t i = 0; i < std::size_t(StatKey::Count); ++i)
        if (field == kStatKeyNames[i] || (field == "bonus_attack" && StatKey(i) == StatKey::Attack)) return allows(StatKey(i));
    if (!league_combat()) return true;
    for (const auto other : {"dota", "smite_", "margonem", "bending", "elemental_", "night_haste", "tree_burn", "fuel", "avatar"})
        if (key.find(other) != key.npos) return false;
    return key != "core" && key != "smite" && key != "hitbox.collision";
}

const std::string& game_key(GK k, int champ) {
    if (champ >= 0 && patch_rules_for(champ)) return key_for(k, champ).first;
    return key_cache().value[std::size_t(k)];
}
Level game_key_level(GK k, int champ) {
    if (champ >= 0 && patch_rules_for(champ)) return key_for(k, champ).second;
    return key_cache().level[std::size_t(k)];
}
std::vector<std::string> game_key_list(GK k, int champ) {
    if (champ >= 0 && patch_rules_for(champ)) return split_list(key_for(k, champ).first);
    return key_cache().list[std::size_t(k)];
}
bool list_has(GK k, std::string_view item, int champ) {
    if (champ >= 0 && patch_rules_for(champ)) return std::ranges::contains(split_list(key_for(k, champ).first), item);
    return std::ranges::contains(key_cache().list[std::size_t(k)], item);
}
bool loadout_part_on(LoadoutPart p) { return key_cache().parts[std::size_t(p)]; }
bool talents_in_system(std::uint8_t ruleset) {  // [U-732]
    if (league_combat()) return false;
    static constexpr const char* kSys[] = {"core", "league", "dota", "smite"};  // (as when.systems names them)
    return list_has(GK::Talents, "all") || list_has(GK::Talents, kSys[std::min<std::size_t>(ruleset, std::size(kSys) - 1)]);
}
bool champion_available(int champ) { return champ >= 0 && champ < int(kMaxChampions) && key_cache().champs[std::size_t(champ)]; }

bool allowed_bonus(const StatMod& mod) {
    return mod.key == StatKey::Count || (mod.key < StatKey::Count && allows(mod.key));
}

bool allowed_keystone(const KeystoneDef& key) {
    return !key.name.empty() && allowed_bonus(key.mod) &&
           (key.id != KeystoneId::ElementalSurge || allows(StatKey::ElementalPower));
}

Loadout allowed_loadout(Loadout page) {
    page = validated(page);
    if (page.keystone >= 0 && !allowed_keystone(keystones()[std::size_t(page.keystone)])) page.keystone = -1;
    if (page.tree >= 0) {
        const auto& tree = spec_trees()[std::size_t(page.tree)];
        for (std::size_t t = 0; t < page.nodes.size(); ++t) {
            auto& n = page.nodes[t];
            if (n >= 0 && !allowed_bonus(tree.tiers[t][std::size_t(n)].mod)) n = -1;
        }
    }
    for (std::size_t t = 0; t < page.runes.size(); ++t) {
        auto& n = page.runes[t];
        if (n >= 0 && !allowed_bonus(shards()[t][std::size_t(n)].mod)) n = -1;
    }
    for (std::size_t s = 0; s < page.classic.size(); ++s)
        for (std::size_t k = 0; k < page.classic[s].size(); ++k)
            if (page.classic[s][k] && !allowed_bonus(classic_runes()[s][k].mod)) page.classic[s][k] = 0;
    for (auto& q : page.quints)
        if (q >= 0 && !allowed_bonus(quints()[std::size_t(q)].mod)) q = -1;
    for (int tree = 0; tree < kMasteryTrees; ++tree)
        for (int tier = 0; tier < kMasteryTiers; ++tier)
            for (int col = 0; col < kMasteryPerTier; ++col) {
                auto& rank = page.masteries[std::size_t(mastery_index(tree, tier, col))];
                if (rank && !allowed_bonus(mastery_trees()[std::size_t(tree)].tiers[std::size_t(tier)][std::size_t(col)].mod)) rank = 0;
            }
    return validated(page);  // removing an unavailable mastery may lock a higher tier
}

Loadout match_loadout(Loadout l) {
    if (const auto era = rune_era()) {
        Loadout live{};
        live.league = rune_page::canonical(l.league, era);
        return live;
    }
    l.league = {};
    const KeyCache& c = key_cache();
    auto on = [&](LoadoutPart p) { return c.parts[std::size_t(p)]; };
    if (!on(LoadoutPart::Keystone)) l.keystone = -1;
    if (!on(LoadoutPart::Tree)) l.tree = -1, l.nodes = {-1, -1, -1};
    if (!on(LoadoutPart::Shards)) l.runes = {-1, -1, -1};
    if (!on(LoadoutPart::Runes)) l.classic = {};
    if (!on(LoadoutPart::Quints)) l.quints = {-1, -1, -1};
    if (!on(LoadoutPart::Masteries)) l.masteries = {};
    if (!on(LoadoutPart::Aspects)) l.aspects = 0;
    return league_combat() ? allowed_loadout(l) : l;
}

// ================================================================ [U-700] game loadouts
std::string first_existing(std::string_view ids, bool maps_not_modes) {
    while (!ids.empty()) {
        const std::size_t c = ids.find('/');
        const std::string id = trim(ids.substr(0, c));
        if (!id.empty() && (maps_not_modes ? map_index(id) >= 0 : mode_preset_index(id) >= 0)) return id;
        ids = c == std::string_view::npos ? std::string_view{} : ids.substr(c + 1);
    }
    return {};
}

std::vector<GameLoadout> builtin_game_loadouts() {
    std::vector<GameLoadout> out = {
        {.name = "Elemental-Moba", .desc = "the game as it is meant: the official version on the Elemental World, every system of our own",
         .version = "official-0.1", .map = "elemental_world", .mode = "normal"},
        {.name = "3v3: two lanes", .desc = "One altar grants speed. Hold both to heal on kills. Defeat the Web Mother to push with your minions.",
         .version = "official-0.1", .map = "", .mode = std::string(kThreeVThreeMode), .systems = 1},
        {.name = "3v3: early altars", .desc = "The 2015 rules. One altar grants extra gold on kills. Hold both for bonus damage.",
         .version = "official-0.1", .map = "crescent_hollow", .mode = "hollow_altars_2015", .systems = 1},
        {.name = "League-like", .desc = "the League-like section: its systems, items and the League-like stats of every champion",
         .version = "lol-mod/official-0.1", .map = "elemental_world", .mode = "normal", .systems = 1},
        {.name = "Dota-like", .desc = "the Dota-like section: attributes, denies, buyback, courier, neutral items, scepter, talents, glyph",
         .version = "official-0.1", .map = "elemental_world", .mode = "normal", .systems = 2, .features = 127},
        {.name = "Smite-like", .desc = "the Smite-like section: its objectives, camps, items and the Smite-like stats of every champion",
         .version = "official-0.1", .map = "elemental_world", .mode = "normal", .systems = 3},
    };
    // [U-698] the packs' own entries (their manifests), next to Elemental-Moba and the 3v3 preset
    const auto from_packs = pack_game_loadouts();
    out.insert(out.begin() + 3, from_packs.begin(), from_packs.end());
    const std::string three = first_existing(kThreeVThreeMode, false);  // (already the second one)
    for (const ModePreset& p : mode_presets()) {  // then every mode preset (on its own map)
        if (p.id == "normal" || p.id == three || p.id == "hollow_altars_2015") continue;
        GameLoadout g{.name = std::string(p.name), .desc = std::string(p.desc), .map = std::string(p.map), .mode = std::string(p.id)};
        if (p.id == "hollow_altars_classic") g.systems = 1, g.version = "official-0.1";
        out.push_back(std::move(g));
    }
    return out;
}

std::string game_loadout_line(const GameLoadout& g) {
    auto clean = [](std::string s) {
        std::ranges::replace(s, '|', '/'), std::ranges::replace(s, '\n', ' ');
        return s;
    };
    auto line = std::format("{} | {} | {} | {} | {} | {} | {} | {} | {}", clean(g.name), clean(g.version), clean(g.map), clean(g.packs), clean(g.mode), int(g.systems),
                       g.features, clean(g.desc), clean(g.parts));
    if (g.pick >= 0) line += std::format(" | {} | {}", g.pick, g.blocks);
    return line;
}

bool parse_game_loadout(std::string_view line, GameLoadout& out) {
    std::vector<std::string> f;
    while (true) {
        const std::size_t c = line.find('|');
        f.push_back(trim(line.substr(0, c)));
        if (c == std::string_view::npos) break;
        line = line.substr(c + 1);
    }
    if (f.size() < 7 || f[0].empty()) return false;
    GameLoadout g{.name = f[0], .version = f[1], .map = f[2], .packs = f[3], .mode = f[4]};
    g.systems = std::uint8_t(std::clamp(std::atoi(f[5].c_str()), 0, 3));
    g.features = std::uint16_t(std::clamp(std::atoi(f[6].c_str()), 0, 127));
    if (f.size() > 7) g.desc = f[7];
    if (f.size() > 8) g.parts = f[8];  // [U-742]
    if (f.size() > 10) {
        const auto read = [](const std::string& field, auto& value) {
            const auto end = field.data() + field.size();
            const auto parsed = std::from_chars(field.data(), end, value);
            return parsed.ec == std::errc{} && parsed.ptr == end;
        };
        if (!read(f[9], g.pick) || !read(f[10], g.blocks)) return false;
    }
    g.own = true;
    out = std::move(g);
    return true;
}

// ================================================================ the trace
std::vector<TraceRow> pipeline_trace(int champ) {
    std::vector<std::pair<Level, std::pair<std::string, std::string>>> all;  // every line of every level, lowest first
    auto norm = [](std::string k) {  // one name for one key: "unit.Swamp_Monster.hp" = "unit.Swamp Monster.hp"
        if (k.starts_with("unit.")) std::ranges::replace(k.begin() + 5, k.begin() + std::ptrdiff_t(k.rfind('.')), '_', ' ');
        return k;
    };
    auto add = [&](Level l, const std::vector<std::pair<std::string, std::string>>& lines) {
        for (const auto& [k, v] : lines) all.push_back({l, {k == "object" ? "object " + v : norm(k), k == "object" ? std::string("placed") : v}});
    };
    for (std::size_t k = 0; k < std::size_t(GK::Count); ++k) all.push_back({Level::Game, {kGameKeys[k].key, default_key(GK(k))}});
    for (auto& kv : part_default_lines()) all.push_back({Level::Game, std::move(kv)});  // [U-742] the setup parts' versions
    add(Level::Map, map_rule_lines(cur_map().rules));
    if (champ >= 0 && champ < int(champions().size()))
        for (const auto& [k, v] : rule_value_lines(champions()[std::size_t(champ)].rules)) all.push_back({Level::Map, {"rule." + k, v + " (champion's own)"}});
    add(Level::Version, version_unit_lines());  // (its unit lines are a table: every map)
    add(Level::Version, version_level_lines(champ));
    add(Level::Mode, mode_preset_lines());
    {
        std::vector<std::pair<std::string, std::string>> r;
        for (const auto& [k, v] : allow_lines(match_allow_level())) r.push_back({"allow." + k, v});
        for (const auto& [k, v] : allow_lines(lobby_block_allow())) r.push_back({"allow." + k, v});
        for (const auto& kv : lobby_part_pairs()) r.push_back(kv);  // [U-742]
        for (const auto& kv : server_rule_pairs()) r.push_back(kv);
        add(Level::Rules, r);
    }
    add(Level::Patch, patch_lines());
    if (champ >= 0 && champ < int(champions().size()))
        for (const Patch& p : g_patches)
            if (patch_holds(p) && std::ranges::contains(p.champions, champions()[std::size_t(champ)].name)) add(Level::Patch, p.settings);
    std::map<std::string, TraceRow> rows;
    for (auto& [l, kv] : all) {
        auto [it, fresh] = rows.try_emplace(kv.first);
        TraceRow& r = it->second;
        if (!fresh) r.under.insert(r.under.begin(), {r.level, r.value});
        r.key = kv.first, r.value = kv.second, r.level = l;
    }
    std::vector<TraceRow> out;
    out.reserve(rows.size());
    for (auto& [k, r] : rows) out.push_back(std::move(r));
    return out;
}

}  // namespace em
