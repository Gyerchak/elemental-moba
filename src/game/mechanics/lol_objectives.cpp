// [U-689][U-693] [sec-epic] LEAGUE-LIKE EPIC OBJECTIVES (Mech::Objectives, League section) — ONE data-driven system for the drakes
// (six kinds, Drake Slayer stacks, the rift, the souls, the Elder with its execute), the Great Gloom (Baron: its pit forms, its buff,
// the minion aura, the empowered recall), the Gloom Grubs (Voidgrubs: Shade Mites, Touch / Hunger of the Gloom), the Spirit Herald
// (her eye, the Spirit Eye, the Spirit Charger and its ride), the Hungering Spirit (Atakhan: the score, the Bloodlotus roses, three
// forms), the River Crab (Scuttler: the Tide Shrine), the Web Mother (Vilemaw), objective bounties, and the eras of League's
// history (U-693). The numbers: mobs/objectives.hpp (epic.<objective>.<key>, rule.epic_era); the monsters: rows of kMonsters
// moved by the usual monster code (step_monster, on_kill) — this file only adds what the objectives do on top.
// Research: work/…/research/lol-epic-monsters.md (Part A: now, Part L: the old eras). Numbers marked "own" are not in the sources.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>

#include "game/match/maps.hpp"
#include "game/mobs/monsters.hpp"
#include "game/world.hpp"

namespace em {

// ================================================================ the numbers: eras and keys
namespace {
using K = EpicKey;
// named values of some keys (the files may write the name instead of the number)
struct Named { K key; const char* name; std::int64_t value; };
constexpr Named kNamed[] = {
    {K::DrakePool, "six", 0}, {K::DrakePool, "classic4", 1}, {K::DrakePool, "single_dragon", 2},
    {K::DrakeSlayer, "per_kind", 0}, {K::DrakeSlayer, "five_stack", 1}, {K::DrakeSlayer, "none", 2},
    {K::ElderMode, "execute", 0}, {K::ElderMode, "old", 1},
    {K::BaronBuffKind, "hand", 0}, {K::BaronBuffKind, "exalted", 1},
    {K::HeraldMode, "eye_buff_2015", 0}, {K::HeraldMode, "corruption_2016", 1}, {K::HeraldMode, "eye_summon_2017", 2}, {K::HeraldMode, "rodeo_2024", 3},
    {K::AtakhanMode, "forms", 1}, {K::AtakhanMode, "thornbound", 2},
    {K::ScuttlerMode, "shrine", 0}, {K::ScuttlerMode, "classic", 1},
    {K::BountyMode, "off", 0}, {K::BountyMode, "v11_23", 1}, {K::BountyMode, "v14_21", 2},
};
bool read_value(K k, std::string_view v, std::int64_t& out) {
    for (const Named& n : kNamed)
        if (n.key == k && v == n.name) return (out = n.value), true;
    std::int64_t x = 0;
    const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), x);
    const EpicKeyInfo& i = kEpicKeys[std::size_t(k)];
    if (ec != std::errc() || p != v.data() + v.size() || x < i.lo || x > i.hi) return false;
    return (out = x), true;
}
// "epic.<objective>.<key>" → the key (−1: unknown)
int line_key(std::string_view key) {
    if (!key.starts_with("epic.")) return -1;
    key.remove_prefix(5);
    const auto dot = key.find('.');
    return dot == std::string_view::npos ? -1 : epic_key_index(key.substr(0, dot), key.substr(dot + 1));
}
}  // namespace

int epic_key_index(std::string_view obj, std::string_view key) {
    for (std::size_t i = 0; i < std::size(kEpicKeys); ++i)
        if (obj == kEpicKeys[i].obj && key == kEpicKeys[i].key) return int(i);
    return -1;
}

// [U-693] the eras: what each changes of the 2026 numbers (research Part L; a source's patch in each comment)
const std::vector<EraDef>& epic_eras() {
    static const std::vector<EraDef> eras = [] {
        std::vector<EraDef> e;
        e.push_back({"2026", "2026 (V26.01): six drakes and souls, the Great Gloom at 20:00, grubs at 8:00, the Herald at 15:00", {}});
        // V25.09 … V25.24: Atakhan (Thornbound), the Great Gloom at 25:00 (V25.S1.1), the old kill rewards (before V26.01)
        const std::vector<EraSet> y2025 = {{K::AtakhanOn, 1}, {K::AtakhanMode, 2}, {K::BaronFirst, 1'500'000}, {K::DrakeGold, 25}, {K::DrakeXp, 150},
                                           {K::DrakeXpLevel, 15}, {K::BaronGold, 25}, {K::BaronTeamGold, 300}, {K::BaronTeamXp, 600},
                                           {K::ElderTeamGold, 250}, {K::HeraldCharge, 3'000}};
        e.push_back({"2025", "2025 (V25.09): the Hungering Spirit (Thornbound), the Great Gloom at 25:00", y2025});
        // V25.S1.1 … V25.08: Atakhan with two forms, grubs at 6:00 + respawn 4:00, Hunger at 4, the Herald at 16:00
        std::vector<EraSet> y2025a = y2025;
        y2025a.insert(y2025a.end(), {{K::AtakhanMode, 1}, {K::GrubsFirst, 360'000}, {K::GrubsRespawn, 240'000}, {K::GrubsHunger, 4},
                                     {K::GrubsStacksMax, 6}, {K::HeraldFirst, 960'000}, {K::HeraldHit, 4}, {K::HeraldEyeClosed, 8'000},
                                     {K::HeraldCharge, 2'500}});
        e.push_back({"2025a", "2025 (V25.S1.1): the Hungering Spirit's two forms, grubs at 6:00 twice", y2025a});
        // V14.1 … V14.24: the rideable Herald at 14:00, grubs at 6:00 (V14.8) + respawn, no Atakhan, the Gloom at 20:00
        const std::vector<EraSet> y2024 = {{K::HeraldFirst, 840'000}, {K::GrubsFirst, 360'000}, {K::GrubsRespawn, 240'000}, {K::GrubsHunger, 4},
                                           {K::GrubsStacksMax, 6}, {K::HeraldHit, 4}, {K::HeraldEyeClosed, 8'000}, {K::HeraldCharge, 1'875},
                                           {K::DrakeGold, 25}, {K::DrakeXp, 150}, {K::DrakeXpLevel, 15}, {K::BaronGold, 25}, {K::BaronTeamGold, 300},
                                           {K::BaronTeamXp, 600}, {K::ElderTeamGold, 250}, {K::BaronBounty, 500}};
        e.push_back({"2024", "2024 (V14.1): the rideable Herald at 14:00, grubs at 6:00 twice", y2024});
        // V11.23 … V13.24: six drakes (Hextech, Chemtech), no grubs, the 2017 Herald (8:00, twice), bounties V11.23
        const std::vector<EraSet> y2022 = {{K::GrubsOn, 0}, {K::HeraldMode, 2}, {K::HeraldFirst, 480'000}, {K::HeraldRespawn, 360'000}, {K::HeraldMax, 2},
                                           {K::HeraldCharge, 150}, {K::HeraldChargeCur, 25}, {K::HeraldHit, 4}, {K::HeraldEye, 0}, {K::HeraldRodeo, 0},
                                           {K::BountyMode, 1}, {K::BaronBounty, 500}, {K::DrakeGold, 25}, {K::DrakeXp, 150}, {K::DrakeXpLevel, 15},
                                           {K::BaronGold, 25}, {K::BaronTeamGold, 300}, {K::BaronTeamXp, 600}, {K::ElderTeamGold, 250}, {K::DrakeGrudge, 0},
                                           {K::ScuttlerFirst, 210'000}};
        e.push_back({"2022", "2022 (V12): six drakes, the Herald twice from 8:00, bounties", y2022});
        // V9.23 … V11.22: the rift and the souls with the four classic kinds, no bounties (L4)
        std::vector<EraSet> y2019 = y2022;
        y2019.insert(y2019.end(), {{K::DrakePool, 1}, {K::BountyMode, 0}, {K::DrakeSlayerSet, 1}, {K::DrakeSoulSet, 1}, {K::ScuttlerFirst, 195'000}});
        e.push_back({"2019", "2019 (V9.23): the Elemental Rift, the souls, four drake kinds", y2019});
        // V6.9 … V9.22 (L3): four kinds at random, 3 of a kind at most, no rift / soul, after 35:00 only the Elder (the old Elder buff),
        // the 2016 Herald (corruption), the Hand of Baron +40 for 3:30
        const std::vector<EraSet> y2016 = {{K::DrakePool, 1}, {K::DrakeRiftAt, 0}, {K::DrakeSoulAt, 0}, {K::DrakeCapPerKind, 3}, {K::DrakeSecondDiffers, 0},
                                           {K::DrakeFirst, 150'000}, {K::DrakeRespawn, 360'000}, {K::DrakeSlayerSet, 2}, {K::DrakeGold, 25},
                                           {K::DrakeXp, 75}, {K::DrakeXpLevel, 15}, {K::DrakeGrudge, 0}, {K::ElderAt, 2'100'000}, {K::ElderRespawn, 600'000},
                                           {K::ElderMode, 1}, {K::ElderBuff, 120'000}, {K::ElderExecute, 0}, {K::GrubsOn, 0}, {K::HeraldMode, 1},
                                           {K::HeraldFirst, 360'000}, {K::HeraldHold, 1'200'000}, {K::BountyMode, 0}, {K::BaronAdMin, 40}, {K::BaronAdMax, 40},
                                           {K::BaronApMin, 40}, {K::BaronApMax, 40}, {K::BaronBuff, 210'000}, {K::BaronGold, 25}, {K::BaronTeamGold, 300},
                                           {K::BaronTeamXp, 600}, {K::BaronForms, 0}, {K::ScuttlerFirst, 135'000}, {K::ScuttlerShrine, 75'000}};
        e.push_back({"2016", "2016 (V6.9): four drake kinds, after 35:00 the Elder, the corruption Herald", y2016});
        // V4.20 … V6.8 (L2, L6): the single Dragon with the five stacks, the 2015 Herald (the Eye buff), Hand of Baron
        const std::vector<EraSet> y2015 = {{K::DrakePool, 2}, {K::DrakeSlayer, 1}, {K::DrakeRiftAt, 0}, {K::DrakeSoulAt, 0}, {K::DrakeFirst, 150'000},
                                           {K::DrakeRespawn, 360'000}, {K::DrakeGold, 25}, {K::DrakeXp, 75}, {K::DrakeXpLevel, 15}, {K::DrakeGrudge, 0},
                                           {K::DrakeBreath, 5}, {K::ElderOn, 0}, {K::GrubsOn, 0}, {K::HeraldMode, 0}, {K::HeraldFirst, 600'000},
                                           {K::HeraldHold, 1'200'000}, {K::BountyMode, 0}, {K::BaronAdMin, 40}, {K::BaronAdMax, 40}, {K::BaronApMin, 40},
                                           {K::BaronApMax, 40}, {K::BaronGold, 25}, {K::BaronTeamGold, 300}, {K::BaronTeamXp, 600}, {K::BaronForms, 0},
                                           {K::ScuttlerMode, 1}, {K::ScuttlerFirst, 150'000}};
        e.push_back({"2015", "2015 (V4.20): the single Dragon, five Dragon Slayer stacks, the first Herald", y2015});
        // before V4.20 (L1, L5): the single Dragon gives every champion gold (180 + 10 per level, V4.10), Exalted with Baron, no Herald,
        // no crab, the Baron at 15:00 (own: the earlier spawn time is not in the sources' text)
        const std::vector<EraSet> y2014 = {{K::DrakePool, 2}, {K::DrakeSlayer, 2}, {K::DrakeRiftAt, 0}, {K::DrakeSoulAt, 0}, {K::DrakeFirst, 150'000},
                                           {K::DrakeRespawn, 360'000}, {K::DrakeTeamGold, 180}, {K::DrakeTeamGoldLevel, 10}, {K::DrakeGold, 0},
                                           {K::DrakeXp, 75}, {K::DrakeXpLevel, 15}, {K::DrakeGrudge, 0}, {K::ElderOn, 0}, {K::GrubsOn, 0}, {K::HeraldOn, 0},
                                           {K::ScuttlerOn, 0}, {K::BountyMode, 0}, {K::BaronBuffKind, 1}, {K::BaronFirst, 900'000},
                                           {K::BaronRespawn, 420'000}, {K::BaronBuff, 240'000}, {K::BaronAdMin, 40}, {K::BaronAdMax, 40},
                                           {K::BaronApMin, 40}, {K::BaronApMax, 40}, {K::BaronRegenHp, 3}, {K::BaronRegenMana, 15}, {K::BaronAura, 0},
                                           {K::BaronRecall, 100}, {K::BaronGold, 25}, {K::BaronTeamGold, 300}, {K::BaronTeamXp, 600}, {K::BaronForms, 0}};
        e.push_back({"2014", "2014 (before V4.20): the Dragon's gold for the team, Exalted with the Gloom", y2014});
        // 2009 (V0.8 … V0.9): the Dragon 125 gold for each champion, respawn 5:00; Exalted +60 for 4 min, no regeneration yet, 400 gold
        std::vector<EraSet> y2009 = y2014;
        y2009.insert(y2009.end(), {{K::DrakeTeamGold, 125}, {K::DrakeTeamGoldLevel, 0}, {K::DrakeRespawn, 300'000}, {K::BaronAdMin, 60}, {K::BaronAdMax, 60},
                                   {K::BaronApMin, 60}, {K::BaronApMax, 60}, {K::BaronRegenHp, 0}, {K::BaronRegenMana, 0}, {K::BaronTeamGold, 400}});
        e.push_back({"2009", "2009: the first Dragon and Baron", y2009});
        e.push_back({"elemental", "Off: the map's own epic monsters (Lion Turtle, Sun Dragons …)", {}});
        e.push_back({"custom", "Custom: the 2026 numbers, changed key by key", {}});
        return e;
    }();
    return eras;
}

bool check_epic_line(std::string_view key, std::string_view value) {
    if (key == "epic_era") return std::ranges::any_of(epic_eras(), [&](const EraDef& e) { return value == e.id; });
    const int k = line_key(key);
    std::int64_t v = 0;
    return k >= 0 && read_value(K(k), value, v);
}

// the map's numbers, then the version's for every map, then the version's for this map (each: its era first, then its keys)
const EpicConf& World::epic() const {
    struct Cache { unsigned gen = ~0u; const MapDef* map = nullptr; EpicConf conf; };
    static Cache c;
    if (c.gen == rules_gen() && c.map == &cur_map()) return c.conf;
    c.gen = rules_gen(), c.map = &cur_map();
    EpicConf e;
    for (std::size_t i = 0; i < std::size(kEpicKeys); ++i) e.v[i] = kEpicKeys[i].def;
    const MapRules& own = cur_map().rules;
    const MapRules per_map = version_map_rules();
    if (!own.epic_era.empty()) e.era = own.epic_era;
    for (const auto& [k, v] : version_epic())
        if (k == "epic_era") e.era = v;
    if (!per_map.epic_era.empty()) e.era = per_map.epic_era;
    for (const EraDef& era : epic_eras())
        if (era.id == e.era)
            for (const EraSet& s : era.set) e.v[std::size_t(s.key)] = s.value;
    auto lines = [&](const std::vector<std::pair<std::string, std::string>>& ls) {
        for (const auto& [k, v] : ls)
            if (const int i = line_key(k); i >= 0) read_value(K(i), v, e.v[std::size_t(i)]);
    };
    lines(own.epic), lines(version_epic()), lines(per_map.epic);
    c.conf = std::move(e);
    return c.conf;
}

}  // namespace em
