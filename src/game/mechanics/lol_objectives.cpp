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

#include "game/ai/bot_goal.hpp"
#include "game/match/maps.hpp"
#include "game/match/pipeline.hpp"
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

// Select the highest-priority era, then layer explicit keys over that era's defaults.
const EpicConf& World::epic() const {
    struct Cache { unsigned gen = ~0u; const MapDef* map = nullptr; EpicConf conf; };
    static Cache c;
    if (c.gen == rules_gen() && c.map == &cur_map()) return c.conf;
    c.gen = rules_gen(), c.map = &cur_map();
    EpicConf e;
    for (std::size_t i = 0; i < std::size(kEpicKeys); ++i) e.v[i] = kEpicKeys[i].def;
    const MapRules& own = cur_map().rules;
    const MapRules per_map = version_map_rules();
    const MapRules* const levels[] = {&per_map, &preset_rules(), &server_rule_level(), &patch_rules()};
    if (!own.epic_era.empty()) e.era = own.epic_era;
    for (const auto& [k, v] : version_epic())
        if (k == "epic_era") e.era = v;
    for (const MapRules* level : levels)
        if (!level->epic_era.empty()) e.era = level->epic_era;
    for (const EraDef& era : epic_eras())
        if (era.id == e.era)
            for (const EraSet& s : era.set) e.v[std::size_t(s.key)] = s.value;
    auto lines = [&](const std::vector<std::pair<std::string, std::string>>& ls) {
        for (const auto& [k, v] : ls)
            if (const int i = line_key(k); i >= 0) read_value(K(i), v, e.v[std::size_t(i)]);
    };
    lines(own.epic);
    lines(version_epic());
    for (const MapRules* level : levels) lines(level->epic);
    c.conf = std::move(e);
    return c.conf;
}

}  // namespace em

// ================================================================ the objectives in a match
namespace em {

namespace {
using K = EpicKey;
std::int32_t cell_mid(int c) { return (c * kCellUnits + kCellUnits / 2) * kSub; }
std::size_t ti(Team t) { return std::size_t(t) & 1; }
Team enemy_of(Team t) { return t == Team::FireNation ? Team::EarthNation : Team::FireNation; }
const char* team_name(Team t) { return t == Team::FireNation ? "Fire Nation" : "Earth Nation"; }
// League's stat growth: base + growth × (L − 1) × (0.7025 + 0.0175 × (L − 1)) [P26.1] (Baron level 11: 17 791.75 HP, as the wiki)
std::int64_t grown(std::int64_t base, std::int64_t growth, int level) {
    const std::int64_t l = std::max(0, level - 1);
    return base + growth * l * (7'025 + 175 * l) / 10'000;
}
// how far from lo to hi a value lies at `at` between a and b (clamped)
std::int64_t lerp(std::int64_t lo, std::int64_t hi, std::int64_t at, std::int64_t a, std::int64_t b) {
    if (b <= a) return hi;
    return lo + (hi - lo) * std::clamp<std::int64_t>(at - a, 0, b - a) / (b - a);
}
// the drakes' attack by kind (V12.14: Infernal 70, Ocean 70, Mountain 105, Cloud 35, Hextech 47; Chemtech as Infernal) in %
constexpr int kDrakeAdPct[] = {100, 100, 150, 50, 67, 100};
// pickup kinds of the objectives (Pickup::kind; 20 + …, apart from the other sections' kinds)
constexpr std::uint8_t kPkEye = 20, kPkRose = 21, kPkCinder = 22, kPkHoney = 23, kPkBloom = 24, kPkCone = 25, kPkGate = 26, kPkGale = 27,
                       kPkShrine = 28;
constexpr std::uint8_t kCampMite = 200, kHungerMite = 201, kCharger = 100;  // Unit::obj_index of the summoned / called units
constexpr std::uint32_t kAuraSrc = 0xE91C0001u, kStoneSoulSrc = 0xE91C0002u, kCorrodeSrc = 0xE91C0003u;  // (sources of the system's statuses)
bool is_obj(const Unit& u, ObjKind k) { return u.obj == 1 + int(k); }
constexpr std::uint8_t kSlamPulse = 5;  // ObjLater::kind
void corrode(World& world, Unit& target, int stacks) {
    for (int i = 0; i < stacks; ++i) {
        world.add_timed_stat(target, StatKey::Defence, -50, false, 8'000, 60, kCorrodeSrc);
        world.add_timed_stat(target, StatKey::ElementalDefence, -50, false, 8'000, 60, kCorrodeSrc);
    }
}
bool pit_unit(const World& world, const Unit& o) {
    return o.team != Team::Neutral && (o.kind == UnitKind::Champion || (o.kind == UnitKind::Minion && !o.still)) &&
           world.targetable(o) && o.vanish_until <= world.now_ms;
}
constexpr const char* kBaronForms[] = {"", "Hunting", "Territorial", "All-Seeing"};
// a walkable cell near (x, y) units (a spiral of up to 8 cells); −1 / −1: none
std::pair<std::int32_t, std::int32_t> free_spot(const Grid& g, std::int32_t x, std::int32_t y) {
    const int cx = x / kCellUnits, cy = y / kCellUnits;
    for (int r = 0; r <= 8; ++r)
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r || !Grid::in_bounds(cx + dx, cy + dy)) continue;
                const Cell c = g.at(cx + dx, cy + dy);
                if (c.walk() == Walk::Walk && c.wall() == Wall::None && !c.tree_stands() && c.surface() != Surface::DeepWater && c.surface() != Surface::Water)
                    return {(cx + dx) * kCellUnits + kCellUnits / 2, (cy + dy) * kCellUnits + kCellUnits / 2};
            }
    return {-1, -1};
}
}  // namespace

std::uint8_t World::obj_rodeo_of(const Unit& u) const {
    const Unit* c = u.carried_by ? find(u.carried_by) : nullptr;
    return c && c->obj == 1 + int(ObjKind::Herald) && c->obj_index == kCharger ? 1 : 0;
}

bool World::obj_takes(CellPt c) const {
    if (!obj_.on) return false;
    for (const ObjSlot s : {ObjSlot::DragonPit, ObjSlot::BaronPit, ObjSlot::VilemawPit}) {
        if (s == ObjSlot::VilemawPit && !epic()[K::VilemawOn]) continue;
        if (const CellPt p = obj_.slot[std::size_t(s)]; p != kNoCell && std::abs(p.first - c.first) <= 12 && std::abs(p.second - c.second) <= 12) return true;
    }
    return false;
}

// spawn_jungle: every objective of the map as a unit that waits (dead) until its first time; the map's own epic monsters on the
// pits used stay away (obj_takes)
void World::obj_setup() {
    obj_ = ObjState{};
    obj_.slot.fill(kNoCell);
    obj_.next.fill(-1);
    const EpicConf& E = epic();
    if (!allows(Mech::Objectives) || !E.on()) return;
    for (const ObjSlotAt& o : cur_map().objective_slots)
        if (o.slot < ObjSlot::Count) obj_.slot[std::size_t(o.slot)] = o.cell;
    const auto at = [&](ObjSlot s) { return obj_.slot[std::size_t(s)]; };
    const auto has = [&](ObjSlot s) { return at(s) != kNoCell; };
    const auto make = [&](ObjKind k, std::string_view monster, CellPt c, int dx, int dy, std::uint8_t idx, std::int64_t first) {
        Unit m = make_monster(monster, cell_mid(c.first) + dx * kSub, cell_mid(c.second) + dy * kSub);
        m.obj = std::uint8_t(1 + int(k)), m.obj_index = idx;
        m.alive = false, m.hp = 0, m.respawn_ms = std::max<std::int64_t>(1, first);  // (the scheduler brings it; match.cpp leaves it alone)
        spawn_unit(std::move(m));
        obj_.on = true;
    };
    if (has(ObjSlot::DragonPit) && E[K::DrakeOn]) {
        obj_drake_next();
        make(ObjKind::Drake, E[K::DrakePool] == 2 ? "Sun Dragons" : kDrakeMonsters[obj_.next_kind == kNoKind ? 0 : obj_.next_kind], at(ObjSlot::DragonPit), 0, 0, 0,
             E[K::ElderAt] > 0 && E[K::DrakeFirst] >= E[K::ElderAt] ? E[K::ElderAt] : E[K::DrakeFirst]);
    }
    if (has(ObjSlot::BaronPit)) {
        const CellPt p = at(ObjSlot::BaronPit);
        if (E[K::BaronOn]) make(ObjKind::Baron, "Great Gloom", p, 0, 0, 0, E[K::BaronFirst]);
        if (E[K::HeraldOn]) make(ObjKind::Herald, "Spirit Herald", p, 0, 0, 0, E[K::HeraldFirst]);
        if (E[K::GrubsOn])  // in a ring around the pit's middle
            for (int i = 0; i < E[K::GrubsCount]; ++i) {
                const Dir d = kDirs[std::size_t(i * 64 / E[K::GrubsCount] + 8) & 63];
                make(ObjKind::Grubs, "Gloom Grub", p, d.x * 150 / kOne, d.y * 150 / kOne, std::uint8_t(i), E[K::GrubsFirst]);
            }
    }
    if (E[K::ScuttlerOn])
        for (const ObjSlot s : {ObjSlot::RiverTop, ObjSlot::RiverBot})
            if (has(s) && (s == ObjSlot::RiverTop || E[K::ScuttlerMode] == 0))
                make(ObjKind::Scuttler, "River Crab", at(s), 0, 0, std::uint8_t(s == ObjSlot::RiverBot), E[K::ScuttlerFirst]);
    if (E[K::AtakhanOn] && has(ObjSlot::AtakhanTop)) make(ObjKind::Atakhan, "Hungering Spirit", at(ObjSlot::AtakhanTop), 0, 0, 0, E[K::AtakhanFirst]);
    if (E[K::VilemawOn] && has(ObjSlot::VilemawPit)) make(ObjKind::Vilemaw, "Web Mother", at(ObjSlot::VilemawPit), 0, 0, 0, E[K::VilemawFirst]);
}

// the drake line: the kind of the next drake (A1.2: the 1st at random, the 2nd another, the 3rd of the rest becomes the rift; then
// the rift's kind; 2016: at random, at most cap_per_kind of one kind)
void World::obj_drake_next() {
    const EpicConf& E = epic();
    if (E[K::DrakePool] == 2) return void(obj_.next_kind = 0);  // the single Dragon (its stacks count as Ember)
    if (obj_.rift != kNoKind) return void(obj_.next_kind = obj_.rift);
    std::vector<std::uint8_t> pool;
    for (std::uint8_t k = 0; k < (E[K::DrakePool] == 1 ? 4 : 6); ++k) {
        if (E[K::DrakeCapPerKind] > 0 && obj_.spawned[k] >= E[K::DrakeCapPerKind]) continue;
        if (E[K::DrakeSecondDiffers] && obj_.spawned[k] > 0) continue;  // (before the rift: a kind not seen yet)
        pool.push_back(k);
    }
    if (pool.empty())
        for (std::uint8_t k = 0; k < (E[K::DrakePool] == 1 ? 4 : 6); ++k) pool.push_back(k);
    obj_.next_kind = pool[random() % pool.size()];
}

// the unit comes alive as this monster, at its home, with the stats of its level now
void World::obj_spawn(Unit& u, std::string_view monster) {
    Unit m = make_monster(monster, u.home_x, u.home_y);
    m.id = u.id, m.obj = u.obj, m.obj_index = u.obj_index, m.obj_form = u.obj_form, m.deaths = u.deaths, m.team = u.team;
    m.camp_group = u.camp_group;
    if (is_obj(m, ObjKind::Vilemaw)) m.obj_form = 0;  // never inherit a pending web from the last fight
    apply_unit_tweak(m);  // [U-546] (as spawn_unit does)
    // Rebuilding an objective replaces both bodies, including on first appearance.
    apply_hitbox_system(m);
    if (is_obj(m, ObjKind::Vilemaw) && ek(K::VilemawPitRange)) {
        m.stats.move_speed = {};
        m.attack_range = std::int32_t(ek(K::VilemawPitRange));
    }
    u = std::move(m);
    u.alive = true, u.respawn_ms = 0;
    obj_level(u);
    u.hp = u.stats.health.total();
}

// its level (the champions' average, within its range: own rule — League does not publish the curve) and its stats from the numbers
void World::obj_level(Unit& u) {
    const EpicConf& E = epic();
    std::int64_t sum = 0, n = 0, minutes = now_ms / 60'000;
    for (const Unit& c : units)
        if (c.kind == UnitKind::Champion) sum += c.level, ++n;
    const int avg = n ? int((sum + n / 2) / n) : 1;
    const auto lv = [&](std::int64_t lo) { return std::clamp(avg, int(lo), std::max(int(lo), int(E[K::DrakeLevelMax]))); };
    std::int64_t hp = 0, ad = 0, ar = 0, mr = 0;
    int level = avg;
    const auto armour = [&](int L) { ar = grown(E[K::DrakeArmor], E[K::DrakeArmorLevel], L), mr = grown(E[K::DrakeMr], E[K::DrakeMrLevel], L); };
    switch (ObjKind(u.obj - 1)) {
        case ObjKind::Drake:
            level = lv(E[K::DrakeLevelMin]);
            hp = grown(E[K::DrakeHp], E[K::DrakeHpLevel], level), ad = grown(E[K::DrakeAd], E[K::DrakeAdLevel], level);
            if (u.name != "Sun Dragons") {
                ad = ad * kDrakeAdPct[std::min<int>(u.obj_form, 5)] / 100;
                if (u.obj_form == std::uint8_t(DrakeKind::Stone)) hp = hp * E[K::DrakeStoneHp] / 100;
            }
            armour(level);
            break;
        case ObjKind::Elder:
            level = lv(E[K::ElderLevelMin]);
            hp = grown(E[K::ElderHp], E[K::ElderHpLevel], level), ad = E[K::ElderAd];
            armour(level);
            break;
        case ObjKind::Baron:
            level = lv(E[K::BaronLevelMin]);
            hp = grown(E[K::BaronHp], E[K::BaronHpLevel], level), ad = E[K::BaronAd] + E[K::BaronAdLevel] * level;  // (O: 175 + 20 × level)
            armour(level);
            break;
        case ObjKind::Grubs:
            level = lv(E[K::GrubsLevelMin]);
            hp = grown(E[K::GrubsHp], E[K::GrubsHpLevel], level), ad = E[K::GrubsAd] + E[K::GrubsAdLevel] * level;
            armour(level);
            break;
        case ObjKind::Herald:
            level = lv(E[K::HeraldLevelMin]);
            if (u.obj_index == kCharger) hp = grown(E[K::HeraldMercHp], E[K::HeraldMercHpLevel], level), ad = E[K::HeraldMercAd] + (level - 1) * 7;
            else hp = grown(E[K::HeraldHp], E[K::HeraldHpLevel], level), ad = grown(E[K::HeraldAd], E[K::HeraldAdLevel], level);
            armour(level);
            break;
        case ObjKind::Atakhan:
            hp = lerp(E[K::AtakhanHpMin], E[K::AtakhanHpMax], avg, 1, 18), ad = lerp(E[K::AtakhanAdMin], E[K::AtakhanAdMax], avg, 1, 18), ar = 90, mr = 75;
            break;
        case ObjKind::Scuttler:
            hp = lerp(E[K::ScuttlerHpMin], E[K::ScuttlerHpMax], avg, 1, 18), ad = 35, ar = 42, mr = 42;
            if (u.deaths == 0 && E[K::ScuttlerMode] == 0) hp = hp * 65 / 100;  // the first crabs: −35 % health
            break;
        case ObjKind::Vilemaw:
            hp = E[K::VilemawHp] + E[K::VilemawHpMin] * minutes, ad = E[K::VilemawAd] + E[K::VilemawAdMin] * minutes, ar = 75, mr = 45;
            break;
        case ObjKind::Count: return;
    }
    if (u.obj_index == kCampMite || u.obj_index == kHungerMite) return;  // (their own numbers: obj_mite / the grubs)
    const std::int32_t was_max = std::max(1, u.stats.health.total());
    u.level = level;
    u.stats.health.base = std::int32_t(std::min<std::int64_t>(hp * 100, 2'000'000'000));
    u.stats.attack.base = std::int32_t(ad * 100);
    u.stats.defence.base = std::int32_t(ar * 100), u.stats.elemental_defence.base = std::int32_t(mr * 100);
    if (u.alive) u.hp = std::int32_t(std::int64_t(u.hp) * u.stats.health.total() / was_max);  // (the same share of its health)
}

void World::obj_team_changed(Team t) {
    for (Unit& c : units)
        if (c.kind == UnitKind::Champion && c.team == t) recompute_stats(c);
}

}  // namespace em

// ================================================================ every tick
namespace em {


void World::obj_step() {
    // Skill sight also runs on maps without objectives.
    std::erase_if(obj_.vision, [&](const ObjVision& v) { return v.until <= now_ms; });
    if (!obj_.on) return;
    const EpicConf& E = epic();
    const std::int64_t dt = 1'000 / std::max<std::uint32_t>(1, cfg.tick_hz);
    const bool quarter = now_ms % 250 < dt, half = now_ms % 500 < dt, second = now_ms % 1'000 < dt, five = now_ms % 5'000 < dt;
    // ---- the objectives' units: telegraph, spawn, despawn, level
    for (std::size_t i = 0; i < units.size(); ++i) {
        Unit& u = units[i];
        if (!u.obj || u.kind == UnitKind::Champion || u.team != Team::Neutral || u.obj_index >= kCampMite) continue;
        const ObjKind k = ObjKind(u.obj - 1);
        if (!u.alive) {
            if (u.respawn_ms <= 0) continue;
            const std::int64_t tele = k == ObjKind::Baron ? E[K::BaronTelegraph] : 20'000;
            if (tele > 0 && u.obj_next_ms != u.respawn_ms && now_ms >= u.respawn_ms - tele && (k != ObjKind::Atakhan || obj_.atakhan_side != 255) &&
                k != ObjKind::Grubs && k != ObjKind::Scuttler) {
                u.obj_next_ms = u.respawn_ms;  // (once for this spawn)
                announce(AnnounceKind::ObjectiveSpawning, u.id, 0, Team::Neutral);  // ([cmp-lol] as `a`: its kind and name go with it, it is not seen yet)
            }
            if (now_ms < u.respawn_ms) continue;
            switch (k) {
                case ObjKind::Drake:
                case ObjKind::Elder:
                    if (obj_.elder_phase || (E[K::ElderAt] > 0 && now_ms >= E[K::ElderAt] && E[K::ElderOn])) {
                        obj_.elder_phase = true;
                        u.obj = std::uint8_t(1 + int(ObjKind::Elder)), u.obj_form = 0;
                        obj_spawn(u, "Elder Sun Dragon");
                        add_feed("The Elder Sun Dragon has come to the dragon pit");
                    } else {
                        const std::uint8_t kind = obj_.next_kind == kNoKind ? 0 : obj_.next_kind;
                        u.obj = std::uint8_t(1 + int(ObjKind::Drake)), u.obj_form = kind;
                        obj_spawn(u, E[K::DrakePool] == 2 ? std::string_view("Sun Dragons") : std::string_view(kDrakeMonsters[kind]));
                        ++obj_.picked, ++obj_.spawned[kind], obj_.last_kind = kind;
                        if (E[K::DrakeRiftAt] > 0 && obj_.picked == E[K::DrakeRiftAt] && obj_.rift == kNoKind && E[K::DrakePool] != 2) obj_rift(kind);
                        obj_drake_next();  // (shown on the map as the next one)
                    }
                    break;
                case ObjKind::Baron:
                    obj_spawn(u, "Great Gloom");
                    if (!obj_.baron_form) obj_baron_form(u);
                    u.obj_form = obj_.baron_form;
                    for (Unit& o : units)  // the pit belongs to it now: the Herald leaves; [W-Baron] its arrival throws everyone back
                        if (o.alive && o.obj == 1 + int(ObjKind::Herald) && o.team == Team::Neutral) o.alive = false, o.hp = 0, o.respawn_ms = 0;
                        else if (o.alive && o.team != Team::Neutral && dist2(o.ux(), o.uy(), u.ux(), u.uy()) < 600LL * 600) knock(o, u.ux(), u.uy(), 300, u.id);
                    break;
                case ObjKind::Grubs: obj_spawn(u, "Gloom Grub"); break;
                case ObjKind::Herald:
                    obj_spawn(u, "Spirit Herald");
                    ++obj_.herald_spawns;
                    break;
                case ObjKind::Atakhan: {
                    if (obj_.atakhan_side == 255) obj_atakhan_decide();
                    const bool ruin = std::max(obj_.score[0], obj_.score[1]) >= E[K::AtakhanRuinous];
                    obj_.atakhan_form = E[K::AtakhanMode] == 2 ? 3 : ruin ? 2 : 1;
                    u.obj_form = obj_.atakhan_form;
                    obj_spawn(u, obj_.atakhan_form == 3 ? "Thorned Spirit" : obj_.atakhan_form == 2 ? "Ravaging Spirit" : "Hungering Spirit");
                    break;
                }
                case ObjKind::Scuttler: obj_spawn(u, "River Crab"); break;
                case ObjKind::Vilemaw: obj_spawn(u, "Web Mother"); break;
                case ObjKind::Count: break;
            }
            continue;
        }
        // despawn: the grubs at 14:45, the Herald at 19:45 (+10 s while fighting: 14:55 / 19:55)
        const std::int64_t gone = k == ObjKind::Grubs ? E[K::GrubsDespawn] : k == ObjKind::Herald ? E[K::HeraldDespawn] : 0;
        if (gone > 0 && now_ms >= gone && (now_ms - u.last_hurt_ms > 3'000 || now_ms >= gone + 10'000)) {
            u.alive = false, u.hp = 0, u.respawn_ms = 0, u.st.clear(), u.aggro = 0;
            continue;
        }
        if (u.aggro == 0 && now_ms - u.last_hurt_ms > 3'000) {  // the fight is over: its count starts again
            u.obj_fight_ms = -1;
            if (u.hp >= u.stats.health.total()) u.obj_dmg = {};
        }
        // [W-Baron] it levels only after 30 s out of a fight (V12.10), never in one (V12.9)
        if (second && now_ms - u.last_hurt_ms > 30'000) {
            const int was = u.level;
            obj_level(u);
            if (u.level == was) continue;
        }
    }
    // ---- the champions: timed buffs ending, regeneration, the souls, the old Herald buff, the Eye
    if (quarter)
        for (Unit& c : units) {
            if (c.kind != UnitKind::Champion || c.team == Team::Neutral) continue;
            ObjTeam& T = obj_.team[ti(c.team)];
            bool changed = false;
            if (c.baron_until && c.baron_until <= now_ms) c.baron_until = 0, changed = true;
            if (c.elder_until && c.elder_until <= now_ms) c.elder_until = 0, changed = true;
            if (changed) recompute_stats(c);
            if (!c.alive) continue;
            const bool calm = now_ms - c.last_hurt_ms > 5'000 && now_ms - c.last_victim_ms > 5'000;
            const int crown = T.crown == 1 ? 100 + int(E[K::AtakhanCrown]) : 100;
            const SlayerRow* rows = kSlayer[std::min<std::int64_t>(2, E[K::DrakeSlayerSet])];
            const int old_elder = E[K::ElderMode] == 1 && c.elder_until > now_ms ? 150 : 100;  // 2016: the Elder boosts the stacks by 50 %
            if (E[K::DrakeSlayer] == 0) {
                // Gale: out of a fight, faster (2016: flat speed, as % of mine)
                if (const int n = T.drakes[std::size_t(DrakeKind::Gale)]; n && calm && E[K::DrakeSlayerSet] != 1) {
                    std::int32_t pct = E[K::DrakeSlayerSet] == 2 ? rows[3].a * n / 100 * 100 / std::max(1, c.stats.move_speed.total() / 100) : rows[3].b * n / 100;
                    pct = pct * crown / 100 * old_elder / 100;
                    if (pct > 0) c.st.add(StatusKind::Haste, now_ms + 300, pct, c.id);
                }
                // Tide: every 5 s missing health (2016: and mana)
                if (const int n = T.drakes[std::size_t(DrakeKind::Tide)]; n && five) {
                    const std::int64_t pct = std::int64_t(rows[1].a) * n * crown / 100 * old_elder / 100;  // (hundredths of %)
                    heal(c, std::int32_t(std::int64_t(c.stats.health.total() - c.hp) * pct / 10'000), &c);
                    if (rows[1].b) c.res = std::min(c.res_max, c.res + std::int32_t(std::int64_t(c.res_max - c.res) * rows[1].b * n / 10'000));
                }
            }
            if (c.baron_until > now_ms && five && E[K::BaronBuffKind] == 1) {  // Exalted: health and mana every 5 s
                heal(c, c.stats.health.total() * std::int32_t(E[K::BaronRegenHp]) / 100, &c);
                c.res = std::min(c.res_max, c.res + std::int32_t(E[K::BaronRegenMana]) * 100);
            }
            // the souls that work by time: Stone (a shield after 5 s without damage), Gale (after the ultimate: 60 % for 6 s, 30 s)
            if (T.soul == std::uint8_t(DrakeKind::Stone) && now_ms - c.last_hurt_ms >= 5'000 && c.soul_calm_ms <= c.last_hurt_ms) {
                const SoulRow& s = kSoul[std::min<std::int64_t>(1, E[K::DrakeSoulSet])][std::size_t(DrakeKind::Stone)];
                const std::int64_t v = s.base * 100 + std::int64_t(c.stats.attack.bonus) * s.bad / 10'000 + std::int64_t(c.stats.ability_power + c.stats.elemental_power.bonus) * s.ap / 10'000 +
                                       std::int64_t(c.stats.health.bonus) * s.bhp / 10'000;
                c.st.add(StatusKind::Shield, now_ms + 600'000, lol_given_shield(&c, std::int32_t(v * crown / 100)), kStoneSoulSrc);
                c.soul_calm_ms = now_ms;
            }
            if (T.soul == std::uint8_t(DrakeKind::Gale) && now_ms >= c.soul_ready_ms && c.ab[std::size_t(Slot::R)].last_cast_ms > now_ms - 300) {
                c.soul_haste_until = now_ms + 6'000, c.soul_ready_ms = now_ms + kSoul[0][3].cd_ms;
            }
            if (c.soul_haste_until > now_ms) c.st.add(StatusKind::Haste, now_ms + 300, 60, c.id);
            // [L6] the 2016 Herald buff: alone (no allied champion within 1 000) and fighting, the corruption grows with the level
            if (c.doom_until > now_ms && E[K::HeraldMode] == 1) {
                bool alone = true;
                for (const Unit& a : units)
                    if (a.alive && a.kind == UnitKind::Champion && a.team == c.team && a.id != c.id && dist2(a.ux(), a.uy(), c.ux(), c.uy()) < 1'000LL * 1'000) alone = false;
                if (alone && now_ms - c.last_victim_ms < 2'000) c.doom_stacks = std::min(100, c.doom_stacks + 1 + c.level / 6);  // (own rate)
            }
            // the Spirit Eye: held too long, it calls the Charger by itself
            if (c.eye_until && now_ms >= c.eye_until && !c.eye_call_ms) obj_summon_charger(c);
        }
    for (Unit& c : units)  // the channel calling the Charger: done (it ran to its end) or broken (it ended early)
        if (c.eye_call_ms && c.channel_end_ms == 0) {
            const bool done = now_ms >= c.eye_call_ms;
            c.eye_call_ms = 0;
            if (done && c.alive) obj_summon_charger(c);
        }
    // ---- the Great Gloom's aura (the Web Mother's too): the minions near a buffed champion are empowered ([W-HoB])
    if (half) {
        const std::int64_t minute = now_ms / 60'000;
        for (Unit& m : units) {
            if (!m.alive || m.kind != UnitKind::Minion || m.master || m.still || m.obj || m.team == Team::Neutral) continue;
            bool aura = false;
            const ObjTeam& T = obj_.team[ti(m.team)];
            const bool wrath = T.wrath_until > now_ms && E[K::VilemawAura];  // ([tune-3v3] off: a mode's own Crest table, lol_modes.cpp)
            for (const Unit& c : units)
                if (c.alive && c.kind == UnitKind::Champion && c.team == m.team && (c.baron_until > now_ms || wrath) &&
                    dist2(c.ux(), c.uy(), m.ux(), m.uy()) < 1'600LL * 1'600) aura = true;
            aura = aura && (E[K::BaronAura] || wrath);
            const std::int32_t range = m.mtype == MinionType::Melee ? 75 : m.mtype == MinionType::Ranged ? 100 : m.mtype == MinionType::Siege ? 750 : 0;
            if (aura) {
                const std::int32_t dr = std::int32_t(lerp(50, 70, minute, 20, 40));  // 50 – 70 % from champions (by the time), 85 % from minions
                m.st.add(StatusKind::DamageReduction, now_ms + 700, (kDrChampion << 8) | dr, kAuraSrc);
                m.st.add(StatusKind::DamageReduction, now_ms + 700, (kDrMinion << 8) | 85, kAuraSrc);
                if (m.mtype != MinionType::Ranged) m.st.add(StatusKind::Haste, now_ms + 700, m.mtype == MinionType::Siege ? 0 : 50, kAuraSrc);
                const std::int32_t ad = m.mtype == MinionType::Ranged ? 2'000 : m.mtype == MinionType::Siege ? 5'000 : 0;
                if (ad) add_timed_stat(m, StatKey::Attack, ad, false, 700, 1, kAuraSrc);
                if (m.obj_count == 0) m.attack_range += range, m.obj_count = std::uint16_t(range + 1);  // (its range back when it ends)
                m.obj_next_ms = now_ms + 700;
            } else if (m.obj_count && now_ms >= m.obj_next_ms) {
                m.attack_range -= m.obj_count - 1, m.obj_count = 0;
            }
        }
    }
    // ---- zones (a Gale zone: faster inside; a Tide Shrine: its team crossing it), the system's vision, what comes later, burns
    if (quarter)
        for (const ObjZone& z : obj_.zones)
            for (Unit& c : units)
                if (c.alive && c.kind == UnitKind::Champion && dist2(c.ux(), c.uy(), z.x, z.y) <= std::int64_t(z.r) * z.r) {
                    if (z.kind == 1) c.st.add(StatusKind::Haste, now_ms + 300, std::int32_t(now_ms - c.last_hurt_ms > 5'000 ? E[K::RiftGaleOoc] : E[K::RiftGale]), c.id);
                    if (z.kind == 2 && c.team == z.team && now_ms - c.last_victim_ms > 5'000) c.st.add(StatusKind::Haste, now_ms + 1'500, std::int32_t(E[K::ScuttlerSpeed]), c.id);
                }
    std::erase_if(obj_.zones, [&](const ObjZone& z) { return z.until <= now_ms; });
    for (std::size_t i = 0; i < obj_.later.size();) {
        if (obj_.later[i].at > now_ms) {
            ++i;
            continue;
        }
        const ObjLater l = obj_.later[i];
        obj_.later.erase(obj_.later.begin() + std::ptrdiff_t(i));
        Unit* src = find(l.src);
        if (l.kind == 1) {  // the Elder's execute: the whole health as true damage, unless it is out of reach now
            Unit* d = find(l.dst);
            if (!d || !d->alive || !targetable(*d) || d->untargetable_until > now_ms || blocks_effect(*d, Block::AnyDamage)) continue;  // ([U-695] D10)
            add_feed(std::format("{} burns in the Elder's judgement", d->name));
            const DmgTag keep = dmg_tag_;
            dmg_tag_ = {DmgFrom::Passive};
            dmg_type_ = 1;
            deal_damage(src, *d, d->stats.health.total() / 100 + 1, SubElement::Combustion, false, false);
            dmg_type_ = 0, dmg_tag_ = keep;
        } else if (l.kind == 2) {  // a blessed ground bursts: % current health (adaptive), a slow
            for (Unit& o : units)
                if (o.alive && o.kind == UnitKind::Champion && o.team != l.team && o.team != Team::Neutral &&
                    dist2(o.ux(), o.uy(), l.x, l.y) <= 500LL * 500) {
                    deal_damage(src, o, std::int32_t(std::int64_t(o.hp) * E[K::AtakhanBlessPct] / 10'000), SubElement::Physical, false, false);
                    if (src) apply_cc(src->stats, src->id, o, StatusKind::Slow, 1'000, 60);
                }
        } else if (l.kind == 4) {  // a plant grows back
            drop_pickup(std::uint8_t(l.dst), std::int16_t(l.y >> 16), 0, l.x, l.y & 0xffff);
        } else if (l.kind == kSlamPulse) {
            if (Unit* victim = find(l.dst); victim && victim->alive) corrode(*this, *victim, 5);
        }
    }
    if (half)  // Touch of the Gloom: the structures it burns
        for (ObjBurn& b : obj_.burns) {
            Unit* d = find(b.dst);
            if (!d || !d->alive || b.until <= now_ms) {
                b.until = 0;
                continue;
            }
            const DmgTag keep = dmg_tag_;
            dmg_tag_ = {DmgFrom::Burn};
            dmg_type_ = 1;
            deal_damage(find(b.src), *d, b.per, SubElement::Physical, false, false);
            dmg_type_ = 0, dmg_tag_ = keep;
        }
    std::erase_if(obj_.burns, [](const ObjBurn& b) { return b.until == 0; });
    for (ObjTeam& T : obj_.team)
        if (T.aspect_until && T.aspect_until <= now_ms) T.aspect_until = 0, obj_team_changed(Team(&T - obj_.team.data()));
    obj_rift_step();
    if (E[K::AtakhanOn] && obj_.atakhan_side == 255 && now_ms >= E[K::AtakhanDecide]) obj_atakhan_decide();
    if (second) obj_bounties();
}

}  // namespace em

// ================================================================ kills, deaths
namespace em {


// on_kill: an objective's monster (or a mite / the Spirit Charger) died. near = the killer and its helpers (the usual jungle sharers)
void World::obj_killed(Unit* killer, const std::vector<Unit*>& near, Unit& dead, Team kt) {
    const EpicConf& E = epic();
    Unit* kc = killer && killer->kind == UnitKind::Champion ? killer : nullptr;
    if (dead.kind == UnitKind::Minion) {  // a called unit: a mite gives 1 gold, the Spirit Charger 25 (and her rider falls off)
        if (kc && kc->team != dead.team) reward(*kc, dead, dead.obj_index == kCharger ? 25 : 1, 0), ++kc->cs;
        for (Unit& r : units)
            if (r.carried_by == dead.id) r.carried_by = 0, r.st.remove(StatusKind::Stun), place_on_walkable(r);
        dead.respawn_ms = now_ms + 600;
        return;
    }
    const ObjKind k = ObjKind(dead.obj - 1);
    dead.respawn_ms = 0;
    if (kt == Team::Neutral) {  // nobody's (a minion took it): it simply comes back as it would
        const std::int64_t back = k == ObjKind::Vilemaw ? E[K::VilemawRespawn] : k == ObjKind::Baron ? E[K::BaronRespawn]
                                  : k == ObjKind::Elder ? E[K::ElderRespawn] : k == ObjKind::Drake ? E[K::DrakeRespawn] : 0;
        dead.respawn_ms = now_ms + back;
        return;
    }
    const Team t = kt;
    ObjTeam& T = obj_.team[ti(t)];
    const bool stolen = kc && dead.obj_dmg[ti(enemy_of(t))] > dead.obj_dmg[ti(t)];  // (the other team had done more of the work)
    const auto avg = [&](Team side) {
        std::int64_t s = 0, n = 0;
        for (const Unit& c : units)
            if (c.kind == UnitKind::Champion && c.team == side) s += c.level * 100 + std::int64_t(c.xp % 100), ++n;
        return n ? s / n : 100;
    };
    // [W-Elemental] [O] comeback: the team behind gets more XP, linear up to max_pct at four levels down
    const std::int64_t behind = std::clamp<std::int64_t>(avg(enemy_of(t)) - avg(t), 0, 400);
    const auto comeback = [&](std::int64_t xp, std::int64_t max_pct) { return xp * (100 + (max_pct - 100) * behind / 400) / 100; };
    const auto team_champs = [&](bool alive_only) {
        std::vector<Unit*> v;
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion && c.team == t && !c.master && (c.alive || !alive_only)) v.push_back(&c);
        return v;
    };
    // the killer's gold, the local XP shared by the killer and its helpers
    const auto local = [&](std::int64_t gold, std::int64_t xp, std::int64_t comeback_pct) {
        if (kc) reward(*kc, dead, std::int32_t(gold), 0);
        std::vector<Unit*> sh;
        for (Unit* c : near)
            if (c && c->kind == UnitKind::Champion) sh.push_back(c);
        if (sh.empty() && kc) sh.push_back(kc);
        for (Unit* c : sh) reward(*c, dead, 0, comeback(xp, comeback_pct) / std::int64_t(sh.size()));
    };
    const auto global = [&](std::int64_t gold, std::int64_t xp, std::int64_t comeback_pct) {
        for (Unit* c : team_champs(false)) reward(*c, dead, std::int32_t(gold), comeback(xp, comeback_pct));
    };
    if (kc) {
        kc->cs += k == ObjKind::Vilemaw && E[K::VilemawPitRange] ? 4 : 1;
        gain_charge(*kc, 16);
        kc->coins += champions()[std::size_t(kc->champ)].coin_last_hit;
    }
    if (const std::int32_t b = obj_bounty(t, k); b > 0) {  // [Bounty] the bounty gold is split by the team
        const auto all = team_champs(false);
        for (Unit* c : all) reward(*c, dead, b / std::int32_t(std::max<std::size_t>(1, all.size())), 0);
        add_feed(std::format("The {} claim the Spoils: {} gold", team_name(t), b));
    }
    const std::string monster = dead.name;
    switch (k) {
        case ObjKind::Drake: {
            const std::uint8_t kind = E[K::DrakePool] == 2 ? 0 : std::min<std::uint8_t>(dead.obj_form, 5);
            local(E[K::DrakeGold], E[K::DrakeXp] + E[K::DrakeXpLevel] * std::max<std::int64_t>(0, dead.level - E[K::DrakeLevelMin]), E[K::DrakeComeback]);
            if (E[K::DrakeTeamGold] > 0) global(E[K::DrakeTeamGold] + E[K::DrakeTeamGoldLevel] * dead.level, 0, 100);  // [L1] the old Dragon's gold
            ++T.drake_total;
            if (E[K::DrakeSlayer] == 0) ++T.drakes[kind];
            if (E[K::DrakeSlayer] == 1 && T.drake_total >= 5) {  // [L2] the fifth: Aspect of the Dragon for 180 s
                T.aspect_until = now_ms + 180'000;
                add_feed(std::format("The {} have the Aspect of the Dragon", team_name(t)));
            }
            if (E[K::DrakeSlayer] != 2)
                add_feed(std::format("The {} slay the {} (Drake Slayer {})", team_name(t), monster, E[K::DrakeSlayer] == 1 ? std::min<int>(T.drake_total, 5) : T.drake_total));
            const bool soul_now = E[K::DrakeSoulAt] > 0 && T.drake_total == E[K::DrakeSoulAt] && obj_.team[0].soul == kNoKind && obj_.team[1].soul == kNoKind;
            if (soul_now) {  // [W-Soul] the soul of the rift's element (or of this drake when no rift formed)
                T.soul = obj_.rift != kNoKind ? obj_.rift : kind;
                announce(AnnounceKind::SoulGained, kc ? kc->id : 0, T.soul, t);
                add_feed(std::format("The {} gain the Soul of the {}", team_name(t), kDrakeElements[T.soul]));
                obj_.elder_phase = E[K::ElderOn] != 0;
            }
            if (soul_now) dead.respawn_ms = E[K::ElderOn] ? now_ms + E[K::ElderAfter] : 0;  // after a soul only the Elder comes
            else dead.respawn_ms = now_ms + E[K::DrakeRespawn];
            const bool elder_next = obj_.elder_phase || (E[K::ElderOn] && E[K::ElderAt] > 0 && dead.respawn_ms >= E[K::ElderAt]);
            const std::string_view next = elder_next ? std::string_view("Elder Sun Dragon") : E[K::DrakePool] == 2 ? std::string_view("Sun Dragons")
                                                                                                                  : std::string_view(kDrakeMonsters[obj_.next_kind % 6]);
            dead.name = std::string(next), dead.mob = std::int8_t(monster_index(next)), dead.obj_form = elder_next ? 0 : obj_.next_kind;  // (the pit shows what comes next)
            obj_team_changed(t);
            break;
        }
        case ObjKind::Elder: {
            ++T.elders;
            local(E[K::ElderGold], 0, 100);
            global(E[K::ElderTeamGold], E[K::ElderTeamXp], E[K::DrakeComeback]);
            for (Unit* c : team_champs(true)) c->elder_until = now_ms + E[K::ElderBuff];
            add_feed(std::format("The {} take the Dragonfire Aspect", team_name(t)));
            dead.respawn_ms = now_ms + E[K::ElderRespawn];
            obj_team_changed(t);
            break;
        }
        case ObjKind::Baron: {
            ++T.barons;
            local(E[K::BaronGold], 0, 100);
            global(E[K::BaronTeamGold], E[K::BaronTeamXp], 200);  // [W-Baron] the team behind: +25 % per level, at most 2×
            const std::int64_t minute = now_ms / 60'000, crown = T.crown == 1 ? 100 + E[K::AtakhanCrown] : 100;
            for (Unit* c : team_champs(true)) {  // [W-HoB] its numbers are fixed when it is taken (by the minute: 20 → 40)
                c->baron_until = now_ms + E[K::BaronBuff];
                c->baron_ad = std::int32_t(lerp(E[K::BaronAdMin], E[K::BaronAdMax], minute, 20, 40) * crown / 100);
                c->baron_ap = std::int32_t(lerp(E[K::BaronApMin], E[K::BaronApMax], minute, 20, 40) * crown / 100);
            }
            add_feed(std::format("The {} take the Hand of the Great Gloom", team_name(t)));
            dead.respawn_ms = now_ms + E[K::BaronRespawn];
            obj_team_changed(t);
            break;
        }
        case ObjKind::Grubs: {
            local(E[K::GrubsGold], E[K::GrubsXp], 100);
            T.grubs = std::uint8_t(std::min<std::int64_t>(E[K::GrubsStacksMax], T.grubs + 1));
            if (!T.hunger && T.grubs >= E[K::GrubsHunger]) {
                T.hunger = true;
                add_feed(std::format("The {} are filled with the Hunger of the Gloom", team_name(t)));
            }
            for (Unit& m : units)  // its mites go with it
                if (m.alive && m.obj_index == kCampMite && m.obj_owner == dead.id) m.alive = false, m.hp = 0, m.respawn_ms = now_ms;
            if (E[K::GrubsRespawn] > 0 && std::ranges::none_of(units, [&](const Unit& g) { return g.obj == dead.obj && g.team == Team::Neutral && g.obj_index < kCharger && g.alive && g.id != dead.id; })) {
                const std::int64_t back = now_ms + E[K::GrubsRespawn];  // the next group, if it comes before they leave
                if (back < E[K::GrubsDespawn])
                    for (Unit& g : units)
                        if (g.obj == dead.obj && g.team == Team::Neutral && g.obj_index < kCharger) g.respawn_ms = back;
            }
            break;
        }
        case ObjKind::Herald: {
            ++T.heralds;
            local(E[K::HeraldGold], E[K::HeraldXp], 100);
            drop_pickup(kPkEye, std::int16_t(ti(t)), 0, dead.ux(), dead.uy());  // [W-Eye] only the killers take it, within pickup_ms
            if (E[K::HeraldMode] == 3)  // V14.1: the helpers get an empowered recall too
                for (Unit* c : near)
                    if (c && c->kind == UnitKind::Champion) c->recalls = 1;
            add_feed(std::format("The Spirit Herald falls: the {} may take her Spirit Eye", team_name(t)));
            if (E[K::HeraldRespawn] > 0 && obj_.herald_spawns < E[K::HeraldMax] && now_ms + E[K::HeraldRespawn] < E[K::HeraldDespawn])
                dead.respawn_ms = now_ms + E[K::HeraldRespawn];
            break;
        }
        case ObjKind::Atakhan: {
            local(E[K::AtakhanGold], E[K::AtakhanXp], 100);
            T.crown = obj_.atakhan_form == 2 ? 1 : obj_.atakhan_form == 1 ? 2 : 3;
            if (T.crown == 1) {  // Ruinous: six petals, roses around its pit, the Crown of Ravaging
                T.petals += 6;
                for (int i = 0; i < 12; ++i) {
                    const Dir d = kDirs[std::size_t(random() & 63)];
                    const std::int32_t r = 180 + std::int32_t(random() % 300);
                    drop_pickup(kPkRose, i < 6 ? 1 : 3, 1, dead.ux() + d.x * r / kOne, dead.uy() + d.y * r / kOne);
                }
                add_feed(std::format("The {} wear the Crown of Ravaging", team_name(t)));
            } else if (T.crown == 2) {  // Voracious: Borrowed Life for the living, gold for takedowns
                for (Unit* c : team_champs(true)) c->life_until = now_ms + E[K::AtakhanLife];
                add_feed(std::format("The {} carry Borrowed Life", team_name(t)));
            } else {  // Thornbound: every rose on the map is theirs, the petals are purified
                for (const Pickup& p : pickups)
                    if (p.kind == kPkRose) T.petals += p.what;
                std::erase_if(pickups, [](const Pickup& p) { return p.kind == kPkRose; });
                T.petals += std::int32_t(E[K::AtakhanSpiritMin] + random() % std::uint32_t(std::max<std::int64_t>(1, E[K::AtakhanSpiritMax] - E[K::AtakhanSpiritMin] + 1)));
                add_feed(std::format("The {} purify their petals: Spirit Petals", team_name(t)));
            }
            obj_team_changed(t);
            break;
        }
        case ObjKind::Scuttler: {
            local(lerp(E[K::ScuttlerGoldMin], E[K::ScuttlerGoldMax], dead.level, 1, 18), lerp(E[K::ScuttlerXpMin], E[K::ScuttlerXpMax], dead.level, 1, 18) *
                  (dead.deaths == 0 && E[K::ScuttlerMode] == 0 ? 20 : 100) / 100, 100);
            if (E[K::ScuttlerMode] == 0 && E[K::ScuttlerShrine] > 0) {  // [W-Scuttler] the Tide Shrine at the front of its pit, on the killers' side
                const CellPt pit = obj_.slot[std::size_t(dead.obj_index ? ObjSlot::DragonPit : ObjSlot::BaronPit)];
                const auto [bx, by] = fountain(t);
                std::int32_t x = pit != kNoCell ? pit.first * kCellUnits + 16 : dead.ux(), y = pit != kNoCell ? pit.second * kCellUnits + 16 : dead.uy();
                const Dir d = dir_of(std::int64_t(bx) - x, std::int64_t(by) - y);
                x += d.x * 520 / kOne, y += d.y * 520 / kOne;
                obj_.zones.push_back({2, t, x, y, 500, now_ms + E[K::ScuttlerShrine]});
                obj_.vision.push_back({t, x, y, std::int32_t(E[K::ScuttlerVision]), now_ms + E[K::ScuttlerShrine]});
                drop_pickup(kPkShrine, 50, std::uint8_t(ti(t)), x, y);
                pickups.back().owner = std::uint32_t(now_ms + E[K::ScuttlerShrine]);  // (it is gone then)
            }
            if (E[K::ScuttlerVoidborn] > 0 && now_ms >= E[K::ScuttlerVoidborn]) {  // Gloom-touched: its death shows the area around
                obj_.vision.push_back({t, dead.ux(), dead.uy(), 1'000, now_ms + 12'000});
                for (Unit& o : units)
                    if (o.alive && o.kind == UnitKind::Champion && o.team != t && dist2(o.ux(), o.uy(), dead.ux(), dead.uy()) < 1'000LL * 1'000)
                        o.shown_until[ti(t)] = now_ms + 3'000;
            }
            // both crabs dead: one comes back after the respawn time, at either river
            bool other_alive = false;
            Unit* other = nullptr;
            for (Unit& o : units)
                if (o.obj == dead.obj && o.id != dead.id && o.team == Team::Neutral) other = &o, other_alive = o.alive || o.respawn_ms > 0;
            if (!other_alive) {
                Unit* back = other && (random() & 1) ? other : &dead;
                back->respawn_ms = now_ms + E[K::ScuttlerRespawn];
            }
            break;
        }
        case ObjKind::Vilemaw: {
            global(E[K::VilemawGold], E[K::VilemawXp], 100);
            T.wrath_until = now_ms + E[K::VilemawBuff];
            add_feed(std::format("The {} carry the Mother's Wrath", team_name(t)));
            dead.respawn_ms = now_ms + E[K::VilemawRespawn];
            break;
        }
        case ObjKind::Count: break;
    }
    if (stolen) {
        announce(AnnounceKind::ObjectiveStolen, kc->id, dead.id, t);
        add_feed(std::format("{} steals the {}!", kc->name, monster));
    }
    if (dead.kind == UnitKind::Boss) announce(AnnounceKind::BossSlain, kc ? kc->id : 0, dead.id, t);
}

// on_kill: a champion died (after its respawn time is set): the timed buffs end, Atakhan's score, roses, the Thornbound blessing,
// Borrowed Life, the Voracious takedown gold
void World::obj_champion_died(Unit& dead, Unit* killer, const std::vector<Unit*>& helpers) {
    if (!obj_.on) return;
    const EpicConf& E = epic();
    dead.baron_until = 0, dead.elder_until = 0, dead.soul_haste_until = 0, dead.gate_ms = 0, dead.eye_call_ms = 0;
    const Team kt = killer && killer->team != Team::Neutral ? killer->team : enemy_of(dead.team);
    if (E[K::AtakhanOn] && obj_.atakhan_side == 255 && now_ms < E[K::AtakhanDecide]) {  // [W-Atakhan] kills score: the first most, then less;
        std::int64_t pts = 200 + 600 / (1 + team_kills[0] + team_kills[1]);  // own numbers: the sources give only the shape
        for (const Unit& s : units)  // a kill under the killer's own turrets scores much more (V25.04 "tower dive")
            if (s.alive && s.kind == UnitKind::Turret && s.team == kt && dist2(s.ux(), s.uy(), dead.ux(), dead.uy()) < 900LL * 900) pts *= 2;
        obj_.score[dead.ux() + dead.uy() < kMapUnits ? 0 : 1] += pts;
    }
    // Bloodlotus roses grow where champions die (gloom), from the side's choice until the Hungering Spirit falls
    if (E[K::AtakhanOn] && obj_.atakhan_side != 255 && obj_.atakhan_form != 3 && chance(E[K::AtakhanGloomRose] * 100))
        if (std::ranges::any_of(units, [](const Unit& a) { return a.obj == 1 + int(ObjKind::Atakhan) && (a.alive || a.respawn_ms > 0); }))
            drop_pickup(kPkRose, 1, 1, dead.ux(), dead.uy());
    ObjTeam& KT = obj_.team[ti(kt)];
    if (KT.crown == 2) {  // Voracious: gold for every champion takedown
        if (killer && killer->kind == UnitKind::Champion) reward(*killer, dead, std::int32_t(E[K::AtakhanTakedownGold]), 0);
        for (Unit* h : helpers) reward(*h, dead, std::int32_t(E[K::AtakhanTakedownGold]), 0);
    }
    if (KT.crown == 3) {  // Spiritual Purification: a Spirit Petal; the ground blessed where it fell bursts after 1.5 s
        ++KT.petals;
        obj_.later.push_back({2, killer ? killer->id : 0, 0, dead.ux(), dead.uy(), now_ms + 1'500, kt});
        obj_team_changed(kt);
    }
    if (dead.life_until > now_ms) {  // Borrowed Life: back where it fell, once
        dead.life_until = 0;
        dead.revive_mode = 2, dead.revive_x = dead.ux(), dead.revive_y = dead.uy(), dead.revive_hp = 50;
        dead.respawn_ms = now_ms + 4'000;
        add_feed(std::format("{} lives again on borrowed life", dead.name));
    }
}

void World::obj_structure_died(Unit& dead, Team kt) {
    if (!obj_.on || dead.kind != UnitKind::Turret || kt == Team::Neutral || !obj_.team[ti(kt)].bounty) return;
    const EpicConf& E = epic();
    const std::int64_t base = dead.tier <= 1 ? E[K::BountyOuter] : E[K::BountyInner];
    const std::int64_t b = base * (100 + obj_.team[ti(kt)].bounty_pct) / 100;
    std::vector<Unit*> all;
    for (Unit& c : units)
        if (c.kind == UnitKind::Champion && c.team == kt && !c.master) all.push_back(&c);
    for (Unit* c : all) reward(*c, dead, std::int32_t(b / std::int64_t(std::max<std::size_t>(1, all.size()))), 0);
    if (b > 0) add_feed(std::format("The {} claim the Spoils of a turret: {} gold", team_name(kt), b));
}

}  // namespace em

// ================================================================ hits, stats, the monsters' own abilities
namespace em {


// apply_hit, before the shields: hund = the hit's HP (hundredths) after the defences → what it becomes
std::int32_t World::obj_hit_scale(Unit* src, Unit& dst, std::int32_t hund, bool is_auto) {
    if (!obj_.on || hund <= 0 || !src) return hund;
    const EpicConf& E = epic();
    std::int64_t h = hund;
    const bool champ = src->kind == UnitKind::Champion && src->team != Team::Neutral;
    const ObjTeam* ST = src->team != Team::Neutral ? &obj_.team[ti(src->team)] : nullptr;
    // [W-Elemental] Drake's Grudge (Ancient Grudge, 26.1): a drake takes less from the champions of a team with Drake Slayer stacks
    if (champ && is_obj(dst, ObjKind::Drake) && E[K::DrakeGrudge] > 0) h = h * (100 - std::min<std::int64_t>(60, E[K::DrakeGrudge] * ST->drake_total)) / 100;
    // the Soul of the Mire: below half health, +13 % damage and −13 % damage taken
    if (champ && ST->soul == std::uint8_t(DrakeKind::Mire) && src->hp * 2 < src->stats.health.total()) h = h * (100 + kSoul[0][5].base) / 100;
    if (dst.kind == UnitKind::Champion && dst.team != Team::Neutral && obj_.team[ti(dst.team)].soul == std::uint8_t(DrakeKind::Mire) &&
        dst.hp * 2 < dst.stats.health.total())
        h = h * (100 - kSoul[0][5].base) / 100;
    // [L2] the five stacks (V4.21 order): 2 = +15 % to turrets, 4 = +15 % to minions and monsters; the Aspect doubles them
    if (champ && E[K::DrakeSlayer] == 1) {
        const int n = std::min<int>(5, ST->drake_total), twice = ST->aspect_until > now_ms ? 2 : 1;
        if (n >= 2 && dst.is_structure()) h += h * kFiveStack[1] * twice / 10'000;
        if (n >= 4 && (dst.kind == UnitKind::Minion || dst.kind == UnitKind::Monster || dst.kind == UnitKind::Boss)) h += h * kFiveStack[3] * twice / 10'000;
    }
    // [L3] the 2016 Mountain drake: + true damage to epic monsters and turrets per stack
    if (champ && E[K::DrakeSlayer] == 0 && E[K::DrakeSlayerSet] == 2 && (dst.kind == UnitKind::Boss || dst.kind == UnitKind::Turret))
        h += h * kSlayer[2][2].a * ST->drakes[std::size_t(DrakeKind::Stone)] / 10'000;
    // [W-Herald] her eye: a champion's autoattack on the open eye takes a share of her max health (the Charger's: 40 %, every 3 s)
    if (champ && is_auto && is_obj(dst, ObjKind::Herald) && E[K::HeraldEye] > 0 && now_ms >= dst.obj_next_ms &&
        std::int64_t(dst.hp) * 100 > std::int64_t(dst.stats.health.total()) * E[K::HeraldEyeMinHp]) {
        const bool merc = dst.obj_index == kCharger;
        h += std::int64_t(dst.stats.health.total()) * (merc ? 40 : E[K::HeraldEye]) / 100;
        dst.obj_next_ms = now_ms + (merc ? 3'000 : std::max(E[K::HeraldEyeClosed], E[K::HeraldEyeGap]));
    }
    // [W-Grubs] a grub hits other things than champions 50 % harder; Hunger's mite hits turrets harder (75 % of it with its minions near)
    if (is_obj(*src, ObjKind::Grubs) && src->obj_index < kCharger && dst.kind != UnitKind::Champion) h = h * 150 / 100;
    if (src->obj_index == kHungerMite && dst.kind == UnitKind::Turret) {
        std::int64_t pct = E[K::GrubsMiteTurret];
        for (const Unit& m : units)
            if (m.alive && m.kind == UnitKind::Minion && m.team == src->team && !m.obj && dist2(m.ux(), m.uy(), src->ux(), src->uy()) < 1'000LL * 1'000) {
                pct = pct * 75 / 100;
                break;
            }
        h += h * pct / 100;
    }
    // [L6] the old Herald buffs: alone (no allied champion within 1 000), 5 % less damage from champions
    if (champ && dst.doom_until > now_ms) {
        bool alone = true;
        for (const Unit& a : units)
            if (a.alive && a.kind == UnitKind::Champion && a.team == dst.team && a.id != dst.id && dist2(a.ux(), a.uy(), dst.ux(), dst.uy()) < 1'000LL * 1'000) alone = false;
        if (alone) h = h * 95 / 100;
    }
    return std::int32_t(std::clamp<std::int64_t>(h, 0, INT32_MAX));
}

// apply_hit, after the HP was taken: the fight on an objective, its autoattacks' extras, what the team's objective buffs do on a hit
void World::obj_after_hit(Unit* src, Unit& dst, std::int32_t hund, bool is_auto, const Stats* src_stats) {
    if (!obj_.on || !src || hund <= 0 || src == &dst) return;
    const EpicConf& E = epic();
    if (dst.obj && dst.team == Team::Neutral && src->team != Team::Neutral) {
        if (src->kind == UnitKind::Champion || src->master) dst.obj_dmg[ti(src->team)] += hund;
        if (dst.obj_fight_ms < 0) {  // the fight starts: [W-Infernal] Taking Flight — a drake throws back the enemies around it
            dst.obj_fight_ms = now_ms;
            if ((is_obj(dst, ObjKind::Drake) || is_obj(dst, ObjKind::Elder)) && E[K::DrakeKnock] > 0)
                for (Unit& o : units)
                    if (o.alive && o.team != Team::Neutral && o.kind == UnitKind::Champion && dist2(o.ux(), o.uy(), dst.ux(), dst.uy()) <= E[K::DrakeKnock] * E[K::DrakeKnock])
                        knock(o, dst.ux(), dst.uy(), 250, dst.id);
        }
    }
    const DmgTag keep = dmg_tag_;
    const auto extra = [&](Unit& to, std::int64_t points, bool physical, bool true_dmg) {  // a hit of its own (never on a falling unit)
        if (points <= 0 || !to.alive || to.hp <= 0) return;
        dmg_tag_ = {DmgFrom::Passive};
        dmg_type_ = true_dmg ? 1 : 0;
        deal_damage(src, to, std::int32_t(std::min<std::int64_t>(points, 1'000'000)), SubElement::Physical, physical, false);
        dmg_type_ = 0, dmg_tag_ = keep;
    };
    // ---- an objective's autoattack: what its kind adds
    if (is_auto && src->obj && dst.alive && dst.hp > 0 && dst.team != src->team) {
        const ObjKind k = ObjKind(src->obj - 1);
        if (k == ObjKind::Drake || k == ObjKind::Elder) {  // Dragon Breath: % of the target's current health (Mire: 4 of 5)
            const std::int64_t pct = E[K::DrakeBreath] * (src->obj_form == std::uint8_t(DrakeKind::Mire) && k == ObjKind::Drake ? 80 : 100);
            extra(dst, std::int64_t(dst.hp) / 100 * pct / 10'000, true, false);
        } else if (k == ObjKind::Herald) {
            extra(dst, std::int64_t(dst.hp) / 100 * (src->obj_index == kCharger ? 175 : E[K::HeraldHit] * 100) / 10'000, true, false);
        } else if (k == ObjKind::Atakhan) {
            extra(dst, std::int64_t(dst.hp) / 100 * 3 / 100, true, false);
            add_timed_stat(dst, StatKey::Defence, -100, false, 8'000, 50, kCorrodeSrc);  // Frail and Unworthy: −1 armour and MR, 50 stacks
            add_timed_stat(dst, StatKey::ElementalDefence, -100, false, 8'000, 50, kCorrodeSrc);
        } else if (k == ObjKind::Vilemaw) {  // −0.5 armour / MR a stack (60 at most)
            const auto radius = E[K::VilemawPitRange], melee = E[K::VilemawMelee], every = E[K::VilemawSlamEvery];
            // A projectile keeps its four stacks even if the victim closes in and another unit takes aggro.
            const bool ranged = radius && (src_stats ? src_stats->range == Range::Ranged :
                src->stats.range == Range::Ranged || dist2(src->ux(), src->uy(), dst.ux(), dst.uy()) > melee * melee);
            if (radius && !ranged && every && ++src->obj_count % every == 0) {
                // The primary already took the attack. Other units inside the forward strip take it once.
                const Dir dir = dir_of(dst.ux() - src->ux(), dst.uy() - src->uy());
                for (Unit& o : units) {
                    if (&o != &dst) {
                        if (!pit_unit(*this, o)) continue;
                        const std::int64_t dx = o.ux() - src->ux(), dy = o.uy() - src->uy();
                        const auto along = dx * dir.x + dy * dir.y;
                        if (along <= 0 || along > radius * kOne || 2 * std::abs(dx * dir.y - dy * dir.x) > E[K::VilemawSlamWidth] * kOne) continue;
                        extra(o, src->stats.attack.total() / 100, true, false);
                        if (!o.alive) continue;
                    }
                    corrode(*this, o, 5);
                    for (int delay : {250, 500}) obj_.later.push_back({kSlamPulse, src->id, o.id, 0, 0, now_ms + delay});
                }
            } else corrode(*this, dst, ranged ? 4 : 1);
        } else if (k == ObjKind::Baron) {
            // Void Corruption (Gloom Rot): −0.5 armour and MR a stack for 8 s, at most corrosion_cap; every n-th attack an ability
            const auto stacks = std::uint8_t(std::min<std::int64_t>(255, std::min(E[K::BaronCorrosion], E[K::BaronCorrosionCap] * 2)));
            add_timed_stat(dst, StatKey::Defence, -50, false, 8'000, stacks, kCorrodeSrc);
            add_timed_stat(dst, StatKey::ElementalDefence, -50, false, 8'000, stacks, kCorrodeSrc);
            ++src->obj_count;
            if (E[K::BaronEvery] > 0 && src->obj_count % E[K::BaronEvery] == 0) {
                const std::int64_t ad = src->stats.attack.total() / 100;
                const int step = int(src->obj_count / E[K::BaronEvery] - 1) % 4;
                const auto around = [&](std::int32_t x, std::int32_t y, std::int64_t r, auto&& f) {
                    for (Unit& o : units)
                        if (o.alive && o.team != Team::Neutral && dist2(o.ux(), o.uy(), x, y) <= r * r) f(o);
                };
                if (step == 0)  // Acid Pool: 100 % AD magic, 60 % slow for 2.5 s
                    around(dst.ux(), dst.uy(), 260, [&](Unit& o) { extra(o, ad, false, false), apply_cc(src->stats, src->id, o, StatusKind::Slow, 2'500, 60); });
                else if (step == 1 && src->obj_form == 1)  // the Hunting form: lightning, 20 % current health
                    around(src->ux(), src->uy(), 900, [&](Unit& o) { if (o.kind == UnitKind::Champion) extra(o, std::int64_t(o.hp) / 100 / 5, false, false); });
                else if (step == 1 && src->obj_form == 2)  // the Territorial form: pulled 300 toward it, 140 % AD
                    around(src->ux(), src->uy(), 800, [&](Unit& o) { extra(o, ad * 140 / 100, false, false), pull_toward(o, src->ux(), src->uy(), 300, 120, 900, src->id); });
                else if (step == 1 && src->obj_form == 3)  // the All-Seeing form: a void rift under the target, 140 % AD
                    around(dst.ux(), dst.uy(), 350, [&](Unit& o) { extra(o, ad * 140 / 100, false, false); });
                else if (step == 2 || step == 1) {  // Acid Shot: a line to the target, 100 % AD
                    const Dir d = dir_of(std::int64_t(dst.ux()) - src->ux(), std::int64_t(dst.uy()) - src->uy());
                    for (Unit& o : units) {
                        if (!o.alive || o.team == Team::Neutral) continue;
                        const std::int64_t rx = o.ux() - src->ux(), ry = o.uy() - src->uy();
                        const std::int64_t along = (rx * d.x + ry * d.y) / kOne, side = std::abs(rx * d.y - ry * d.x) / kOne;
                        if (along > 0 && along < 1'000 && side < 120) extra(o, ad, false, false);
                    }
                } else  // Tentacle Knock-up: 100 % AD, 1.25 s in the air
                    around(dst.ux(), dst.uy(), 300, [&](Unit& o) { extra(o, ad, false, false), apply_cc(src->stats, src->id, o, StatusKind::Airborne, 1'250, 0); });
            }
        } else if (src->obj_index == kCharger) {  // she throws back the enemy minions in front of her
            if (dst.kind == UnitKind::Minion) knock(dst, src->ux(), src->uy(), 120, src->id);
        }
    }
    // ---- a champion's hit: the team's objective buffs
    if (src->kind != UnitKind::Champion || src->team == Team::Neutral || dst.team == src->team) return;
    ObjTeam& T = obj_.team[ti(src->team)];
    const bool enemy_champ = dst.kind == UnitKind::Champion && dst.team != Team::Neutral;
    const std::int64_t minute = now_ms / 60'000;
    // [cmp-lol] a burn's own tick is no new hit: it re-added the same burn (same source: its end moved on), so one hit burned until death
    const bool burn_tick = dmg_tag_.from == DmgFrom::Burn;
    if (src->elder_until > now_ms && enemy_champ && dst.alive) {
        if (E[K::ElderMode] == 0) {  // [RPN-Elder] V9.24b: a burn of 75 – 225 true damage over 3 s (by the time), the execute below 20 %
            const std::int64_t total = lerp(E[K::ElderBurnMin], E[K::ElderBurnMax], minute, 25, 45) * (T.crown == 1 ? 100 + E[K::AtakhanCrown] : 100) / 100;
            if (!burn_tick) dst.st.add(StatusKind::Burn, now_ms + E[K::ElderBurnMs], std::int32_t(total * 100'000 / E[K::ElderBurnMs]), src->id);
            if (E[K::ElderExecute] > 0 && dst.hp > 0 && std::int64_t(dst.hp) * 100 < std::int64_t(dst.stats.health.total()) * E[K::ElderExecute] &&
                std::ranges::none_of(obj_.later, [&](const ObjLater& l) { return l.kind == 1 && l.dst == dst.id; }))
                obj_.later.push_back({1, src->id, dst.id, 0, 0, now_ms + E[K::ElderExecuteMs], src->team});
        } else {  // [L3] the old Elder: 45 per Elder taken + 45 per drake over 3 s
            const std::int64_t total = 45 * T.elders + 45 * T.drake_total;
            if (!burn_tick) dst.st.add(StatusKind::Burn, now_ms + 3'000, std::int32_t(total * 100'000 / 3'000), src->id);
        }
    }
    if (burn_tick) return;  // (the souls below: hits only)
    if (T.aspect_until > now_ms && enemy_champ && dst.alive)  // [L2] the Aspect of the Dragon: 150 true damage over 5 s
        dst.st.add(StatusKind::Burn, now_ms + 5'000, 150 * 100'000 / 5'000, src->id);
    // the souls that work on a hit
    if (T.soul != kNoKind && now_ms >= src->soul_ready_ms && dst.alive && dst.hp > 0) {
        const SoulRow& s = kSoul[std::min<std::int64_t>(1, E[K::DrakeSoulSet])][T.soul];
        const std::int64_t crown = T.crown == 1 ? 100 + E[K::AtakhanCrown] : 100;
        const std::int64_t power = std::int64_t(src->stats.ability_power) + src->stats.elemental_power.bonus;
        const std::int64_t value = (s.base * 100 + std::int64_t(src->stats.attack.bonus) * s.bad / 10'000 + power * s.ap / 10'000 + std::int64_t(src->stats.health.bonus) * s.bhp / 10'000) * crown / 100;
        const bool physical = src->stats.attack.bonus >= power;  // adaptive
        if (T.soul == std::uint8_t(DrakeKind::Ember) && (enemy_champ || dst.kind == UnitKind::Boss)) {  // an explosion: adaptive damage around it
            src->soul_ready_ms = now_ms + s.cd_ms;
            for (Unit& o : units)
                if (o.alive && o.team != src->team && o.team != Team::Neutral && dist2(o.ux(), o.uy(), dst.ux(), dst.uy()) <= 250LL * 250) extra(o, value / 100, physical, false);
            if (dst.team == Team::Neutral) extra(dst, value / 100, physical, false);
        } else if (T.soul == std::uint8_t(DrakeKind::Tide)) {  // a heal over 4 s (30 % from minions and monsters), mana too
            const std::int64_t part = enemy_champ || dst.is_structure() ? 100 : 30;
            src->pot_left = std::max<std::int32_t>(src->pot_left, std::int32_t(lol_given_heal(src, *src, value * part / 100)));
            src->pot_until = now_ms + 4'000;
            src->pot_res_left = std::max<std::int32_t>(src->pot_res_left, std::int32_t((10'000 + std::int64_t(src->res_max) * 350 / 10'000) * part / 100));
            src->pot_res_until = now_ms + 4'000;
            src->soul_ready_ms = now_ms + 4'000;  // (refreshed, not stacked)
        } else if (T.soul == std::uint8_t(DrakeKind::Storm) && enemy_champ) {  // chain lightning: true damage, a slow, up to 3 enemies
            src->soul_ready_ms = now_ms + s.cd_ms;
            const std::int64_t dmg = (lerp(2'500, 5'294, src->level, 1, 18) + std::int64_t(src->stats.attack.bonus) * 10 / 100 + power * 10 / 100) * crown / 100 / 100;
            Unit* at = &dst;
            std::vector<std::uint32_t> hit;
            for (int n = 0; n < 3 && at; ++n) {
                hit.push_back(at->id);
                extra(*at, dmg, false, true);
                apply_cc(src->stats, src->id, *at, StatusKind::Slow, 1'500, src->stats.range == Range::Melee ? 45 : 35);
                Unit* next = nullptr;
                for (Unit& o : units)
                    if (o.alive && o.team != src->team && o.team != Team::Neutral && std::ranges::find(hit, o.id) == hit.end() &&
                        dist2(o.ux(), o.uy(), at->ux(), at->uy()) <= 500LL * 500 && (!next || o.kind == UnitKind::Champion)) next = &o;
                at = next;
            }
        }
    }
    // [W-Hunger] Touch of the Gloom: hits on enemy structures burn them (true damage every 0.5 s, by the level; ranged 75 %)
    if (T.grubs > 0 && is_auto && (dst.is_structure() || dst.kind == UnitKind::Inhibitor) && dst.alive) {
        const std::int32_t per = std::int32_t(lerp(E[K::GrubsTouchMin], E[K::GrubsTouchMax], src->level, 1, 18) * (src->stats.range == Range::Melee ? 100 : 75) / 100);
        auto it = std::ranges::find_if(obj_.burns, [&](const ObjBurn& b) { return b.dst == dst.id && b.src == src->id; });
        if (it == obj_.burns.end()) obj_.burns.push_back({dst.id, src->id, now_ms + E[K::GrubsTouchMs], now_ms, per});
        else it->until = now_ms + E[K::GrubsTouchMs], it->per = per;
    }
    // Hunger of the Gloom: fighting an enemy turret calls an allied Shade Mite (every hunger_cd_ms)
    if (T.hunger && dst.kind == UnitKind::Turret && dst.alive && now_ms >= src->hunger_next_ms) {
        src->hunger_next_ms = now_ms + E[K::GrubsHungerCd];
        obj_mite(*src, dst);
    }
    // [W-Atakhan] the score until the side is chosen: damage to champions, worth less as the time goes (100 % → 0 %)
    if (E[K::AtakhanOn] && obj_.atakhan_side == 255 && enemy_champ && now_ms < E[K::AtakhanDecide])
        obj_.score[dst.ux() + dst.uy() < kMapUnits ? 0 : 1] += std::int64_t(hund) / 100 * (E[K::AtakhanDecide] - now_ms) / std::max<std::int64_t>(1, E[K::AtakhanDecide]);
    // [L6] the 2016 Herald buff: 100 corruption stacks — the next autoattack spends them as magic damage (by the level: own numbers)
    if (is_auto && src->doom_until > now_ms && src->doom_stacks >= 100 && dst.alive) {
        src->doom_stacks = 0;
        extra(dst, 60 + 15 * src->level, false, false);
    }
}

// recompute_stats: what the team's objectives give (Drake Slayer stacks, the Gale soul, the Great Gloom's buff, petals, cinders)
void World::obj_stats(const Unit& u, Stats& s, StatPcts& pcts) const {
    if (!obj_.on || u.team == Team::Neutral) return;
    const EpicConf& E = epic();
    const ObjTeam& T = obj_.team[ti(u.team)];
    const int crown = T.crown == 1 ? 100 + int(E[K::AtakhanCrown]) : 100;
    const int boost = crown * (E[K::ElderMode] == 1 && u.elder_until > now_ms ? 150 : 100) / 100;  // (2016: the old Elder boosts them by 50 %)
    if (E[K::DrakeSlayer] == 0) {
        const int set = int(std::min<std::int64_t>(2, E[K::DrakeSlayerSet]));
        const SlayerRow* r = kSlayer[set];
        const auto n = [&](DrakeKind k) { return int(T.drakes[std::size_t(k)]) * boost / 100; };
        if (const int e = n(DrakeKind::Ember)) {
            pcts[std::size_t(StatKey::Attack)] += r[0].a * e, pcts[std::size_t(StatKey::ElementalPower)] += r[0].b * e;
            pcts[std::size_t(StatKey::AbilityPower)] += r[0].b * e;
        }
        if (const int e = n(DrakeKind::Stone); e && set != 2) pcts[std::size_t(StatKey::Defence)] += r[2].a * e, pcts[std::size_t(StatKey::ElementalDefence)] += r[2].b * e;
        if (const int e = n(DrakeKind::Gale)) {
            if (set == 0) s.slow_resist += r[3].a * e;
            if (set == 1) add_stat(s, StatKey::UltimateHaste, r[3].a * e);
        }
        if (const int e = n(DrakeKind::Storm)) add_stat(s, StatKey::Haste, r[4].a * e), pcts[std::size_t(StatKey::AttackSpeed)] += r[4].b * e;
        if (const int e = n(DrakeKind::Mire)) s.tenacity += r[5].a * e, s.heal_shield_power += r[5].b * e;
    } else if (E[K::DrakeSlayer] == 1) {  // [L2] stack 1: + AD / AP, stack 3: + move speed; the Aspect doubles them
        const int k = std::min<int>(5, T.drake_total), twice = T.aspect_until > now_ms ? 2 : 1;
        if (k >= 1)
            for (StatKey key : {StatKey::Attack, StatKey::ElementalPower, StatKey::AbilityPower}) pcts[std::size_t(key)] += kFiveStack[0] * twice;
        if (k >= 3) s.move_speed_pct += kFiveStack[2] * twice;
    }
    if (T.soul == std::uint8_t(DrakeKind::Gale)) s.move_speed_pct += kSoul[std::min<std::int64_t>(1, E[K::DrakeSoulSet])][3].base * 100;
    if (u.baron_until > now_ms) {  // the Great Gloom's buff (its numbers were fixed when it was taken)
        s.attack.bonus += u.baron_ad * 100;
        s.ability_power += u.baron_ap * 100, s.elemental_power.bonus += u.baron_ap * 100;
    }
    if (T.petals > 0) {  // Crimson Petals: adaptive force per stack, 1 at level 1 → 1/3 at 18 (Thornbound: + purify_pct)
        const std::int64_t per = lerp(100, 33, u.level, 1, 18) * (T.crown == 3 ? 100 + E[K::AtakhanPurify] : 100) / 100;
        s.adaptive_damage += std::int32_t(per * T.petals);
    }
    if (u.cinders > 0) add_stat(s, StatKey::Haste, 100 * u.cinders);  // Ember rift cinders
}

// step_monster, fighting: the objectives' own abilities on a timer (the n-th autoattack ones: obj_after_hit)
void World::obj_monster_step(Unit& u, Unit& target) {
    if (!obj_.on || u.team != Team::Neutral) return;
    const EpicConf& E = epic();
    const ObjKind k = ObjKind(u.obj - 1);
    if (k == ObjKind::Grubs && u.obj_index < kCharger && E[K::GrubsMites] > 0 && now_ms >= u.obj_next_ms) {  // every 12 s a fight: its mites
        if (u.obj_next_ms == 0) u.obj_next_ms = now_ms;  // (the first wave at once)
        else {
            for (int i = 0; i < E[K::GrubsMites]; ++i) {
                Unit m = make_monster("Shade Mite", u.x, u.y);
                m.kind = UnitKind::Minion, m.team = Team::Neutral, m.obj = u.obj, m.obj_index = kCampMite, m.obj_owner = u.id, m.obj_target = target.id;
                m.stats.health.base = std::int32_t((E[K::GrubsMiteHp] + E[K::GrubsMiteHpLevel] * (u.level - 1)) * 100);
                m.stats.attack.base = 180 + 30 * u.level;  // (1.8 + 0.3 × level)
                m.hp = m.stats.health.total(), m.bounty = 1, m.obj_next_ms = now_ms + 20'000, m.home_x = u.home_x, m.home_y = u.home_y;
                const Dir d = kDirs[std::size_t(i * 16 + (u.obj_index * 5)) & 63];
                m.x += d.x * 60 / kOne * kSub, m.y += d.y * 60 / kOne * kSub;
                units_pending_.push_back(std::move(m));
            }
        }
        u.obj_next_ms = now_ms + E[K::GrubsMiteMs];
    }
    if (k == ObjKind::Vilemaw && now_ms >= u.obj_next_ms) {  // Web: every 8 s a pull and a short stun around it
        u.obj_next_ms = now_ms + 8'000;
        for (Unit& o : units)
            if (o.alive && o.team != Team::Neutral && o.kind == UnitKind::Champion && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= 500LL * 500) {
                pull_toward(o, u.ux(), u.uy(), 150, 100, 800, u.id);
                apply_cc(u.stats, u.id, o, StatusKind::Stun, 1'000, 0);
            }
    }
    if (k == ObjKind::Atakhan && now_ms >= u.obj_next_ms) {  // its form's ability every 7.5 s
        if (u.obj_next_ms == 0) u.obj_next_ms = now_ms + 3'000;
        else {
            u.obj_next_ms = now_ms + 7'500;
            const std::int32_t r = u.obj_form == 3 ? 900 : 600;
            for (Unit& o : units)
                if (o.alive && o.team != Team::Neutral && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(r) * r) {
                    if (u.obj_form == 1) apply_cc(u.stats, u.id, o, StatusKind::Burn, 3'000, o.stats.health.total() / 100 * 2);  // Voracious: a burning area
                    else deal_damage(&u, o, std::int32_t(lerp(60, 160, u.level, 1, 18) + std::int64_t(o.hp) / 100 * 8 / 100), SubElement::Physical, false, false);
                    if (u.obj_form == 2) apply_cc(u.stats, u.id, o, StatusKind::Slow, 2'500, 40);  // Ruinous: the rings close in
                }
        }
    }
    (void)target;
}

// the units the objectives move themselves: the crab (it never fights, it runs round its island), the mites, the Spirit Charger
bool World::obj_unit_step(Unit& u) {
    if (!u.obj) return false;
    const EpicConf& E = epic();
    if (is_obj(u, ObjKind::Vilemaw) && E[K::VilemawPitRange]) {
        // All distances originate at the authored slot, including on reset and target changes.
        u.x = u.home_x, u.y = u.home_y, u.moving = false;
        // A hit starts the encounter. The nearest visible opponent tanks, even if a different player pulled.
        const auto radius = E[K::VilemawPitRange];
        Unit* target = nullptr;
        auto best = radius * radius + 1;
        if (u.aggro || u.obj_fight_ms >= 0) {
            for (Unit& o : units) {
                if (!pit_unit(*this, o) || (o.st.has(StatusKind::Invisible) && !o.st.has(StatusKind::Revealed))) continue;
                const auto dd = dist2(u.ux(), u.uy(), o.ux(), o.uy());
                if (dd < best || (dd == best && target && o.id < target->id)) best = dd, target = &o;
            }
        }
        if (!target) {
            u.aggro = 0, u.order = {}, u.windup_end_ms = 0, u.windup_target = 0;
            u.obj_fight_ms = -1;
            u.obj_next_ms = 0, u.obj_form = 0, u.obj_count = 0;
            // Poking from outside cannot indefinitely suppress the reset as it can with a roaming boss.
            const auto max_hp = u.stats.health.total();
            const auto heal = std::int64_t(max_hp) * kMonsters[std::size_t(u.mob)].reset_heal_pct / 100 / cfg.tick_hz;
            u.hp = std::int32_t(std::min<std::int64_t>(max_hp, u.hp + heal));
            return true;
        }
        u.aggro = target->id;
        u.order = {OrderKind::Attack, target->id};
        const auto cooldown = E[K::VilemawWebMs];
        if (!cooldown) u.obj_form = 0, u.obj_next_ms = 0;  // disabling the web cancels an outstanding warning
        else if (!u.obj_next_ms) u.obj_next_ms = now_ms + cooldown;
        if (cooldown && now_ms >= u.obj_next_ms) {
            if (!u.obj_form) {
                u.obj_form = 1;  // NetCamp::form while winding up
                u.obj_next_ms = now_ms + E[K::VilemawWebWindup];
                u.windup_end_ms = 0, u.windup_target = 0;
            } else {
                const auto ms = std::int32_t(E[K::VilemawPullMs]);
                u.obj_form = 0;
                u.obj_next_ms = now_ms + cooldown;
                for (Unit& o : units) {
                    if (!pit_unit(*this, o)) continue;
                    const auto dd = dist2(u.ux(), u.uy(), o.ux(), o.uy());
                    if (dd > radius * radius) continue;
                    const auto distance = std::int32_t(isqrt(dd)) - 100;
                    if (distance > 0 && !o.st.immune_to(kCcDisplace)) {
                        // The web stuns for the pull itself. Cross other victims, but stop at terrain.
                        const Dir dir = dir_of(u.ux() - o.ux(), u.uy() - o.uy());
                        start_pull(o, o.x + dir.x * distance / kOne * kSub, o.y + dir.y * distance / kOne * kSub,
                                   std::max(1, distance * 1'000 / ms));
                        o.pull_over |= kCollUnit;
                        note_displaced(o, u.id, ms);
                    }
                    apply_cc(u.stats, u.id, o, StatusKind::Stun, ms, 0);
                }
            }
        }
        if (!u.obj_form) {
            u.attack_range = std::int32_t(radius);
            u.stats.range = best > E[K::VilemawMelee] * E[K::VilemawMelee] ? Range::Ranged : Range::Melee;
            update_attack(u);
            u.x = u.home_x, u.y = u.home_y, u.moving = false;
        }
        return true;
    }
    if (u.obj == 1 + int(ObjKind::Scuttler)) {  // round its pit, 9 cells out; faster for a while when hit
        const bool scared = now_ms - u.last_hurt_ms < 4'000;
        const std::int32_t sp = move_speed_sub(u) * (scared ? 100 : 61) / 100;  // (255 hit, 155 calm)
        const Dir d = kDirs[u.obj_count & 63];
        const std::int32_t tx = u.home_x + d.x * 288 / kOne * kSub, ty = u.home_y + d.y * 288 / kOne * kSub;
        if (dist2(u.ux(), u.uy(), tx / kSub, ty / kSub) < 40LL * 40) u.obj_count = std::uint16_t((u.obj_count + 2) & 63);
        else move_towards(u, tx, ty, sp);
        u.aggro = 0, u.order = {};
        return true;
    }
    if (u.obj_index == kCampMite || u.obj_index == kHungerMite) {
        Unit* t = find(u.obj_target);
        const bool gone = now_ms >= u.obj_next_ms || !t || !t->alive || (u.obj_index == kCampMite && dist2(u.ux(), u.uy(), u.home_x / kSub, u.home_y / kSub) > 1'300LL * 1'300);
        if (gone) {
            u.alive = false, u.hp = 0, u.respawn_ms = now_ms;  // (it fades: no reward)
            return true;
        }
        if (u.obj_index == kHungerMite && now_ms % 1'000 < 1'000 / std::int64_t(cfg.tick_hz) && edge_gap(u, *t) <= t->attack_range + 50)
            t->aggro = u.id;  // it taunts its turret (refreshed every second)
        u.order = {OrderKind::Attack, t->id};
        update_attack(u);
        return true;
    }
    if (u.obj_index != kCharger) return false;
    if (u.obj_fight_ms == -2) {  // [cmp-lol] [W-Herald] the Rodeo: her summoner mounts her at her first step (the mark was never read: nobody rode)
        u.obj_fight_ms = -1;
        if (Unit* o = find(u.obj_owner); o && o->alive && !o->carried_by && dist2(o->ux(), o->uy(), u.ux(), u.uy()) <= 600LL * 600)
            carry(*o, u, 240'000);  // (until a charge ends, Stop, or she falls: step_carried lets go)
    }
    // ---- the Spirit Charger: a charge landed (or ended on a wall)
    if (u.obj_target && !u.pulled) {
        Unit* t = find(u.obj_target);
        u.obj_target = 0, u.obj_next_ms = now_ms + 3'000;
        for (Unit& r : units)  // the rider jumps off at the end of a charge
            if (r.carried_by == u.id) r.carried_by = 0, r.st.remove(StatusKind::Stun), place_on_walkable(r);
        if (t && t->alive && edge_gap(u, *t) <= 160) {  // [W-Herald] true damage, each next charge × charge_decay_pct; she loses 66 % of her health
            std::int64_t dmg = E[K::HeraldCharge] + std::int64_t(u.hp) / 100 * E[K::HeraldChargeCur] / 100;
            for (int i = 0; i < u.obj_count; ++i) dmg = dmg * E[K::HeraldChargeDecay] / 100;
            ++u.obj_count;
            Unit* owner = find(u.obj_owner);
            const DmgTag keep = dmg_tag_;
            dmg_type_ = 1, dmg_tag_ = {DmgFrom::Minion};
            deal_damage(&u, *t, std::int32_t(dmg), SubElement::Physical, false, false);
            dmg_type_ = 0, dmg_tag_ = keep;
            if (owner && !t->alive) add_feed(std::format("{}'s Spirit Charger breaks a turret", owner->name));
            for (Unit& o : units)  // the champions near the impact: 200 % AD, thrown back
                if (o.alive && o.kind == UnitKind::Champion && o.team != u.team && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= 300LL * 300) {
                    deal_damage(&u, o, u.stats.attack.total() / 50, SubElement::Physical, true, false);
                    knock(o, u.ux(), u.uy(), 250, u.id);
                }
            u.hp -= std::int32_t(std::int64_t(u.hp) * E[K::HeraldChargeSelf] / 100);
        } else {
            u.hp -= std::int32_t(std::int64_t(u.hp) * 132 / 1'000);  // a charge into a wall: 13.2 %
        }
        if (u.hp <= 0) on_kill(nullptr, u);
        return true;
    }
    const bool can_charge = now_ms >= u.obj_next_ms && (E[K::HeraldMode] == 3 || u.obj_count == 0);
    const auto turret_near = [&](std::int64_t reach) -> Unit* {
        Unit* best = nullptr;
        for (Unit& o : units)
            if (o.alive && o.team != u.team && o.team != Team::Neutral && (o.kind == UnitKind::Turret || o.kind == UnitKind::Inhibitor || o.kind == UnitKind::Nexus) &&
                vulnerable(o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= reach * reach && (!best || dist2(o.ux(), o.uy(), u.ux(), u.uy()) < dist2(best->ux(), best->uy(), u.ux(), u.uy())))
                best = &o;
        return best;
    };
    if (can_charge)
        if (Unit* t = turret_near(800)) {  // the leap: straight at the structure
            const Dir d = dir_of(std::int64_t(t->ux()) - u.ux(), std::int64_t(t->uy()) - u.uy());
            const std::int64_t len = std::max<std::int64_t>(0, isqrt(dist2(t->ux(), t->uy(), u.ux(), u.uy())) - 60);
            start_pull(u, u.x + std::int32_t(d.x * len / kOne) * kSub, u.y + std::int32_t(d.y * len / kOne) * kSub, 1'400);
            u.obj_target = t->id;
            return true;
        }
    if (u.obj_gx >= 0 && std::ranges::any_of(units, [&](const Unit& r) { return r.carried_by == u.id; })) {  // her rider steers
        if (dist2(u.ux(), u.uy(), u.obj_gx, u.obj_gy) > 30LL * 30) move_towards(u, u.obj_gx * kSub, u.obj_gy * kSub, move_speed_sub(u));
        return true;
    }
    return false;  // else: the lane, like a minion (her lane was set when she came)
}

// a Shade Mite of the team at this enemy turret (Hunger of the Gloom; [W-Hunger] a melee minion's health and damage)
void World::obj_mite(Unit& owner, Unit& turret) {
    Unit m = make_monster("Shade Mite", owner.x, owner.y);
    m.kind = UnitKind::Minion, m.team = owner.team, m.obj = 1 + int(ObjKind::Grubs), m.obj_index = kHungerMite;
    m.obj_owner = owner.id, m.obj_target = turret.id, m.obj_next_ms = now_ms + 30'000;
    m.body = &kMinionBody;
    const std::int32_t grow = std::int32_t(std::min<std::int64_t>(now_ms / 60'000, 60));
    m.stats.health.base = 47'700 * (100 + 2 * grow) / 100, m.stats.attack.base = 1'200 * (100 + grow) / 100;
    m.stats.defence.base = 0, m.stats.elemental_defence.base = 0, m.stats.move_speed.base = 32'500 * 150 / 100;
    m.as100 = 125 * 40 / 100, m.attack_range = 40, m.bounty = 1, m.aggressive = false;
    m.hp = m.stats.health.total();
    m.home_x = m.x, m.home_y = m.y;
    units_pending_.push_back(std::move(m));
}

// the recall's time %: the Great Gloom's Hand (recall_pct) or an Eye's empowered recall (half)
std::int32_t World::obj_recall_pct(const Unit& u) const {
    if (!obj_.on) return 100;
    const EpicConf& E = epic();
    std::int32_t pct = 100;
    if (u.baron_until > now_ms && E[K::BaronBuffKind] == 0) pct = std::int32_t(E[K::BaronRecall]);
    if (u.recalls > 0 || (u.eye_until > now_ms && E[K::HeraldMode] == 2)) pct = std::min(pct, 50);  // ([L6] 2017: the Eye's Glimpse of the Void)
    return pct;
}
void World::obj_recall_used(Unit& u) {
    if (u.recalls > 0 && !(u.baron_until > now_ms)) --u.recalls;
}

}  // namespace em

// ================================================================ the Spirit Eye, the rift, the pit forms, Atakhan's side, bounties
namespace em {


// [W-Eye] the Spirit Eye's active: a channel (channel_ms), then the Spirit Charger comes where it stands; never in the base
void World::obj_use_eye(Unit& u, int slot) {
    (void)slot;
    if (!u.eye_until || u.eye_call_ms) return;
    if (in_base(u)) return refuse(u, "the Spirit Charger cannot be called in your base");
    const std::int64_t ms = ek(EpicKey::HeraldChannel);
    if (ms <= 0) return obj_summon_charger(u);
    u.order = {}, u.path.clear();
    u.eye_call_ms = now_ms + ms;
    u.channel_end_ms = u.eye_call_ms;
    u.channel_interrupt = kIntHardCC | kIntMove;  // (V8.24: crowd control and moving break it)
    u.st.add(StatusKind::Channel, u.channel_end_ms, 0, u.id);
}

// the Eye leaves the hand (its slot gets back what it held) and the Spirit Charger comes: at the holder (dead: at the team's fountain)
void World::obj_summon_charger(Unit& u) {
    const EpicConf& E = epic();
    const int eye = item_index("Spirit Eye");
    for (std::size_t sl = 0; sl < u.items.size(); ++sl)
        if (eye >= 0 && u.items[sl] == eye) put_in_bag(u, int(sl), u.eye_keep, 0);
    u.eye_keep = -1, u.eye_until = 0, u.eye_call_ms = 0;
    recompute_stats(u);
    if (E[K::HeraldMode] < 2) return;
    const auto [fx_, fy_] = fountain(u.team);
    const std::int32_t x = u.alive ? u.ux() : fx_, y = u.alive ? u.uy() : fy_;
    Unit m = make_monster("Spirit Charger", x * kSub, y * kSub);
    m.kind = UnitKind::Minion, m.team = u.team, m.obj = 1 + int(ObjKind::Herald), m.obj_index = kCharger, m.obj_owner = u.id, m.name = "Spirit Charger";
    m.bounty = 25;
    // the nearest lane point: she walks that lane toward the enemy like a minion
    std::int64_t best = INT64_MAX;
    for (int l = 0; l < lane_count(); ++l)
        for (std::size_t i = 0; i < lane_path(l).size(); ++i) {
            const CellPt p = lane_path(l)[i];
            if (const std::int64_t d = dist2(p.first * kCellUnits, p.second * kCellUnits, x, y); d < best)
                best = d, m.lane = std::uint8_t(l), m.lane_wp = int(i);
        }
    obj_level(m);
    m.hp = m.stats.health.total();
    m.obj_next_ms = now_ms + 1'000;
    m.obj_fight_ms = E[K::HeraldRodeo] && E[K::HeraldMode] == 3 && u.alive && !u.bot ? -2 : -1;  // (-2: the summoner mounts her at her first step)
    place_on_walkable(m);
    m.home_x = m.x, m.home_y = m.y;
    units_pending_.push_back(std::move(m));
    add_feed(std::format("{} calls the Spirit Charger", u.name));
}

// a move order of a champion riding the Spirit Charger steers her; Stop gets off
bool World::obj_steer(Unit& u, const Cmd& c) {
    if (!u.carried_by || !obj_rodeo_of(u)) return false;
    Unit* h = find(u.carried_by);
    if (c.kind == CmdKind::Move || c.kind == CmdKind::AttackMove) {
        h->obj_gx = std::clamp(c.x, 0, kMapUnits - 1), h->obj_gy = std::clamp(c.y, 0, kMapUnits - 1);
        return true;
    }
    if (c.kind == CmdKind::Stop) {
        u.carried_by = 0, u.st.remove(StatusKind::Stun), place_on_walkable(u);
        h->obj_gx = h->obj_gy = -1;
        return true;
    }
    return true;  // (riding: nothing else)
}

void World::obj_picked(Pickup& p, Unit& by) {
    const EpicConf& E = epic();
    ObjTeam& T = obj_.team[ti(by.team)];
    const auto regrow = [&] { obj_.later.push_back({4, 0, p.kind, p.x, (std::int32_t(p.what) << 16) | p.y, now_ms + E[K::RiftRegrow], Team::Neutral}); };
    switch (p.kind) {
        case kPkEye:
            if (E[K::HeraldMode] >= 2) {  // the Eye in the special slot (what it held waits); an empowered recall (V14.1)
                const int eye = item_index("Spirit Eye");
                if (eye < 0) return;
                by.eye_keep = by.items[kSpecialSlot];
                put_in_bag(by, kSpecialSlot, std::int16_t(eye), 0);
                by.eye_until = now_ms + E[K::HeraldHold];
                if (E[K::HeraldMode] == 3) by.recalls = 1;
                recompute_stats(by);
            } else {  // [L6] 2015 / 2016: the Eye is a buff for 20 min, kept through death
                by.doom_until = now_ms + E[K::HeraldHold], by.doom_stacks = 0;
            }
            add_feed(std::format("{} takes the Spirit Eye", by.name));
            break;
        case kPkRose: {  // [W-Rose] Crimson Petals for the whole team (and XP per petal)
            T.petals += p.what;
            for (Unit& c : units)
                if (c.kind == UnitKind::Champion && c.team == by.team) give_xp(c, E[K::AtakhanPetalXp] * p.what * (T.crown == 3 ? 100 + E[K::AtakhanPurify] : 100) / 100);
            obj_team_changed(by.team);
            break;
        }
        case kPkCinder:
            ++by.cinders;
            recompute_stats(by);
            break;
        case kPkHoney:
            heal(by, by.stats.health.total() / 100 * std::int32_t(E[K::RiftHoney]), &by);
            by.res = std::min(by.res_max, by.res + by.res_max * std::int32_t(E[K::RiftHoney]) / 100);
            regrow();
            break;
        case kPkBloom:
            obj_.vision.push_back({by.team, p.x, p.y, std::int32_t(E[K::RiftBloomRadius]), now_ms + E[K::RiftBloomMs]});
            for (Unit& o : units)
                if (o.alive && o.kind == UnitKind::Champion && o.team != by.team && dist2(o.ux(), o.uy(), p.x, p.y) <= E[K::RiftBloomRadius] * E[K::RiftBloomRadius])
                    o.shown_until[ti(by.team)] = now_ms + 2'000;
            regrow();
            break;
        case kPkCone: {  // thrown away from the cone, over walls (Mire: twice as far)
            const std::int64_t d = E[K::RiftCone] * (obj_.rift == std::uint8_t(DrakeKind::Mire) ? 2 : 1);
            Dir dir = dir_of(std::int64_t(by.ux()) - p.x, std::int64_t(by.uy()) - p.y);
            if (dir.x == 0 && dir.y == 0) dir = by.face;
            start_pull(by, std::clamp<std::int32_t>(by.ux() + std::int32_t(dir.x * d / kOne), 0, kMapUnits - 1) * kSub,
                       std::clamp<std::int32_t>(by.uy() + std::int32_t(dir.y * d / kOne), 0, kMapUnits - 1) * kSub, 1'100);
            by.pull_over = kCollTerrain | kCollTree | kCollWall;
            regrow();
            break;
        }
        default: return;
    }
    p.kind = 0, p.what = -1, p.x = -1;  // (taken: removed after the loop)
}


// [W-Elemental] the rift: the map takes the element of the third drake (Elemental Convergence) — A1.6 with this map's camps and pits
void World::obj_rift(std::uint8_t kind) {
    const EpicConf& E = epic();
    obj_.rift = kind, obj_.rift_ms = now_ms;
    announce(AnnounceKind::RiftFormed, 0, kind, Team::Neutral);
    add_feed(std::format("Elemental Convergence: the land takes the {} element", kDrakeElements[kind]));
    if (!E[K::RiftOn]) return;
    std::vector<CellPt> spots;  // the camps of both sides, then the pits
    for (const auto* list : {&cur_map().camps, &cur_map().aggro_camps, &cur_map().buff_camps})
        for (const CellPt& c : *list) spots.push_back(c), spots.push_back(opposite_camp(c));
    std::vector<CellPt> pits;
    for (const ObjSlot s : {ObjSlot::DragonPit, ObjSlot::BaronPit})
        if (obj_.slot[std::size_t(s)] != kNoCell) pits.push_back(obj_.slot[std::size_t(s)]);
    const auto put = [&](std::uint8_t pk, std::int16_t what, std::uint8_t charges, CellPt c, int ox, int oy) {
        const auto [x, y] = free_spot(grid, (c.first + ox) * kCellUnits + 16, (c.second + oy) * kCellUnits + 16);
        if (x >= 0) drop_pickup(pk, what, charges, x, y);
        return x >= 0;
    };
    const auto n_of = [&](std::size_t n) { return std::min(n, spots.size()); };
    switch (DrakeKind(kind)) {
        case DrakeKind::Ember:  // the trees at the pits burn; 10 blast cones (cinders: obj_rift_step)
            for (const CellPt& p : pits)
                for (int dy = -12; dy <= 12; ++dy)
                    for (int dx = -12; dx <= 12; ++dx)
                        if (Grid::in_bounds(p.first + dx, p.second + dy) && grid.at(p.first + dx, p.second + dy).tree() == Tree::Alive) burn_cell(p.first + dx, p.second + dy, true);
            for (std::size_t i = 0; i < n_of(10); ++i) put(kPkCone, 0, 0, spots[i], 4, -3);
            obj_.next_cinder = now_ms + E[K::RiftCinderMs];
            break;
        case DrakeKind::Tide:  // six brush patches grow, twelve puddles, four honeyfruit
            for (std::size_t i = 0; i < n_of(6); ++i) grow_bushes((spots[i].first + 5) * kCellUnits, (spots[i].second + 2) * kCellUnits, 150, 7'000'000);
            for (std::size_t i = 0; i < n_of(12); ++i) {
                const auto [x, y] = free_spot(grid, (spots[i].first - 4) * kCellUnits, (spots[i].second + 4) * kCellUnits);
                if (x < 0) continue;
                cell_public_ = true;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (Cell c = grid.at(x / kCellUnits + dx, y / kCellUnits + dy); c.walk() == Walk::Walk && c.wall() == Wall::None && !c.tree_stands() &&
                                                                                       c.surface() != Surface::DeepWater && !protected_cell(x / kCellUnits + dx, y / kCellUnits + dy))
                            c.set_surface(Surface::Water), set_cell(x / kCellUnits + dx, y / kCellUnits + dy, c);
                cell_public_ = false;
            }
            for (std::size_t i = 0; i < n_of(4); ++i) put(kPkHoney, 0, 0, spots[i], -3, 3);
            break;
        case DrakeKind::Stone:  // rock bluffs by the camps, a rock in front of each pit (for the rest of the match)
            for (std::size_t i = 0; i < n_of(8); ++i) {
                const auto [x, y] = free_spot(grid, (spots[i].first + 6) * kCellUnits, (spots[i].second - 5) * kCellUnits);
                if (x >= 0) raise_wall(x, y, kDirs[std::size_t(i * 11) & 63], 200, Wall::Stone, 7'000'000, Team::Neutral, false);
            }
            for (const CellPt& p : pits)
                for (const int s : {-1, 1}) {
                    const auto [x, y] = free_spot(grid, (p.first + 9 * s) * kCellUnits, (p.second - 9 * s) * kCellUnits);
                    if (x >= 0) raise_wall(x, y, dir_of(1, 1), 200, Wall::Stone, 7'000'000, Team::Neutral, false);
                }
            break;
        case DrakeKind::Gale:  // wind zones by camps and in the pits, six Scryer's Blooms
            for (std::size_t i = 0; i < n_of(4); ++i) {
                const auto [x, y] = free_spot(grid, (spots[i].first + 3) * kCellUnits, (spots[i].second + 6) * kCellUnits);
                if (x >= 0) obj_.zones.push_back({1, Team::Neutral, x, y, 300, now_ms + 7'000'000}), drop_pickup(kPkGale, 30, 0, x, y);
            }
            for (const CellPt& p : pits) obj_.zones.push_back({1, Team::Neutral, p.first * kCellUnits + 16, p.second * kCellUnits + 16, 360, now_ms + 7'000'000}),
                                         drop_pickup(kPkGale, 36, 0, p.first * kCellUnits + 16, p.second * kCellUnits + 16);
            for (std::size_t i = 0; i < n_of(6); ++i) put(kPkBloom, 0, 0, spots[i], -5, -2);
            break;
        case DrakeKind::Storm: {  // four pairs of Spirit Gates: a camp and an aggressive camp of the same side (and the mirror pair)
            const std::size_t far = 2 * cur_map().camps.size();  // (spots: the camps and their mirrors first, then the aggressive camps')
            for (std::size_t i = 0; i < 4 && far + i < spots.size(); ++i) {
                put(kPkGate, std::int16_t(i), 0, spots[i], 2, 2);
                put(kPkGate, std::int16_t(i), 1, spots[far + i], 2, 2);
            }
            break;
        }
        case DrakeKind::Mire:  // mutated plants: 8 honeyfruit, 14 blooms; the cones throw twice as far
            for (std::size_t i = 0; i < n_of(8); ++i) put(kPkHoney, 0, 0, spots[i], -3, 3);
            for (std::size_t i = 0; i < n_of(14); ++i) put(kPkBloom, 0, 0, spots[i % spots.size()], i < spots.size() ? -5 : 5, i < spots.size() ? -2 : 4);
            for (std::size_t i = 0; i < n_of(6); ++i) put(kPkCone, 0, 0, spots[i], 4, -3);
            break;
        case DrakeKind::Count: break;
    }
}

// every tick: the objectives' pickups (walked over), cinders, the gates; the Eye's window
void World::obj_rift_step() {
    const EpicConf& E = epic();
    if (obj_.rift == std::uint8_t(DrakeKind::Ember) && E[K::RiftOn] && now_ms >= obj_.next_cinder && obj_.next_cinder > 0) {  // a cluster of 2 – 3
        obj_.next_cinder = now_ms + E[K::RiftCinderMs];
        std::vector<CellPt> spots;
        for (const auto* list : {&cur_map().camps, &cur_map().aggro_camps})
            for (const CellPt& c : *list) spots.push_back(c), spots.push_back(opposite_camp(c));
        if (!spots.empty()) {
            const CellPt c = spots[random() % spots.size()];
            for (int i = 0, n = 2 + int(random() % 2); i < n; ++i) {
                const auto [x, y] = free_spot(grid, (c.first + 3) * kCellUnits + i * 60, (c.second + 3) * kCellUnits);
                if (x < 0) continue;
                drop_pickup(kPkCinder, 0, 0, x, y);
                pickups.back().owner = std::uint32_t(now_ms + E[K::RiftCinderLife]);  // (gone then)
            }
        }
    }
    if (tick % std::max<std::uint32_t>(1, cfg.tick_hz / 16) != 0) return;
    for (Pickup& p : pickups) {
        if (p.kind < kPkEye || p.kind > kPkShrine) continue;
        // ends: the Eye's window, a cinder's life, a shrine's time
        if ((p.kind == kPkEye && now_ms >= p.ms + E[K::HeraldPickup]) || ((p.kind == kPkCinder || p.kind == kPkShrine) && p.owner && now_ms >= std::int64_t(p.owner))) {
            p.kind = 0, p.x = -1;
            continue;
        }
        if (p.kind == kPkGale || p.kind == kPkShrine) continue;  // (zones: obj_step)
        if (p.kind == kPkRose && now_ms < p.ms + E[K::AtakhanRoseGrow]) continue;  // still a bud
        if (p.kind == kPkRose) p.charges = 2;  // (grown: the clients draw the flower)
        for (Unit& c : units) {
            if (!c.alive || c.kind != UnitKind::Champion || c.master || c.team == Team::Neutral || c.pulled) continue;
            if (dist2(c.ux(), c.uy(), p.x, p.y) > std::int64_t(kPickupReach) * kPickupReach) {
                if (p.kind == kPkGate && c.gate_ms && c.obj_gx == p.x && c.obj_gy == p.y) c.gate_ms = 0;  // walked out of the gate
                continue;
            }
            if (p.kind == kPkEye && (std::size_t(p.what) != ti(c.team) || c.eye_until || c.doom_until > now_ms)) continue;
            if (p.kind == kPkGate) {  // [W-Elemental] Hextech gate: stand 0.75 s, then a 2.25 s dash to its other end (untargetable)
                if (now_ms < std::int64_t(p.owner)) continue;
                if (!c.gate_ms || c.obj_gx != p.x || c.obj_gy != p.y) {
                    c.gate_ms = now_ms, c.obj_gx = p.x, c.obj_gy = p.y;
                    continue;
                }
                if (now_ms - c.gate_ms < E[K::RiftGateChannel]) continue;
                for (Pickup& o : pickups)
                    if (o.kind == kPkGate && o.what == p.what && &o != &p) {
                        const std::int64_t len = isqrt(dist2(o.x, o.y, c.ux(), c.uy()));
                        start_pull(c, o.x * kSub, o.y * kSub, std::int32_t(std::max<std::int64_t>(600, len * 1'000 / 2'250)));
                        c.pull_over = kCollTerrain | kCollTree | kCollWall;
                        c.untargetable_until = now_ms + 2'250;
                        o.owner = p.owner = std::uint32_t(now_ms + E[K::RiftGateCd]);
                    }
                c.gate_ms = 0, c.obj_gx = c.obj_gy = -1;
                break;
            }
            obj_picked(p, c);
            break;
        }
    }
    std::erase_if(pickups, [](const Pickup& p) { return p.kind == 0 && p.x < 0; });
}

// [W-Baron] V14.1: the Great Gloom's form, chosen at its first coming, changes its pit for the rest of the match
void World::obj_baron_form(Unit& b) {
    obj_.baron_form = ek(EpicKey::BaronForms) ? std::uint8_t(1 + random() % 3) : 0;
    if (!obj_.baron_form) return;
    add_feed(std::format("The Great Gloom rises in its {} form", kBaronForms[obj_.baron_form]));
    const Dir to_mid = dir_of(kMapUnits / 2 - b.ux(), kMapUnits / 2 - b.uy());
    const Dir side{std::int16_t(-to_mid.y), std::int16_t(to_mid.x)};
    if (obj_.baron_form == 2) {  // Territorial: a small wall in front of the pit
        const auto [x, y] = free_spot(grid, b.ux() + to_mid.x * 420 / kOne, b.uy() + to_mid.y * 420 / kOne);
        if (x >= 0) raise_wall(x, y, side, 300, Wall::Stone, 7'000'000, Team::Neutral, false);
    } else if (obj_.baron_form == 3) {  // All-Seeing: a long tunnel across the pit (two walls)
        for (const int s : {-1, 1}) {
            const auto [x, y] = free_spot(grid, b.ux() + side.x * 300 * s / kOne, b.uy() + side.y * 300 * s / kOne);
            if (x >= 0) raise_wall(x, y, to_mid, 400, Wall::Stone, 7'000'000, Team::Neutral, false);
        }
    }
}

// [W-Atakhan] at decide_ms: the half with the higher score gets the Hungering Spirit; two thorn walls, the brush gone, the roses
void World::obj_atakhan_decide() {
    const EpicConf& E = epic();
    std::uint8_t side = obj_.score[0] == obj_.score[1] ? std::uint8_t(random() & 1) : obj_.score[0] > obj_.score[1] ? 0 : 1;
    if (obj_.slot[std::size_t(side ? ObjSlot::AtakhanBot : ObjSlot::AtakhanTop)] == kNoCell) side ^= 1;
    obj_.atakhan_side = side;
    const CellPt c = obj_.slot[std::size_t(side ? ObjSlot::AtakhanBot : ObjSlot::AtakhanTop)];
    if (c == kNoCell) return;
    const std::int32_t x = c.first * kCellUnits + 16, y = c.second * kCellUnits + 16;
    for (Unit& u : units)
        if (u.obj == 1 + int(ObjKind::Atakhan) && u.team == Team::Neutral) u.home_x = u.x = x * kSub, u.home_y = u.y = y * kSub;
    cut_bushes(x, y, 300);
    for (const int s : {-1, 1}) {  // the rose-thorn walls on its two sides
        const auto [wx, wy] = free_spot(grid, x + s * 380, y - s * 380);
        if (wx >= 0) raise_wall(wx, wy, dir_of(1, 1), 300, Wall::Stone, 7'000'000, Team::Neutral, false);
    }
    const std::int64_t n = E[K::AtakhanRoses] + E[K::AtakhanLargeRoses];
    for (std::int64_t i = 0; i < n; ++i) {  // they grow over the next six minutes
        const Dir d = kDirs[std::size_t(random() & 63)];
        const std::int32_t r = 350 + std::int32_t(random() % 700);
        const auto [rx, ry] = free_spot(grid, x + d.x * r / kOne, y + d.y * r / kOne);
        if (rx < 0) continue;
        drop_pickup(kPkRose, i < E[K::AtakhanRoses] ? 1 : 3, 1, rx, ry);
        pickups.back().ms = now_ms + i * 360'000 / std::max<std::int64_t>(1, n) - E[K::AtakhanRoseGrow] / 2;
    }
    add_feed(std::format("The Hungering Spirit will come by the {} lane: Bloodlotus roses grow there", side ? "bottom" : "top"));
}

// [Bounty] every second: a team far enough behind (gold, XP, drakes, turrets) gets bounties on the objectives after delay_ms
void World::obj_bounties() {
    const EpicConf& E = epic();
    if (E[K::BountyMode] == 0) return;
    std::array<std::int64_t, 2> gold{}, xp{}, turrets{};
    for (const Unit& u : units) {
        if (u.team == Team::Neutral) continue;
        if (u.kind == UnitKind::Champion) gold[ti(u.team)] += u.stat_gold, xp[ti(u.team)] += u.xp;
        if (u.kind == UnitKind::Turret && !u.alive) ++turrets[1 - ti(u.team)];  // (a lost turret is the other team's)
    }
    const std::int64_t wg = E[K::BountyMode] == 2 ? 125 : 100, wx = E[K::BountyMode] == 2 ? 60 : 100;  // V14.21: XP −40 %, gold +25 %
    for (std::size_t t = 0; t < 2; ++t) {
        const std::size_t o = 1 - t;
        const std::int64_t gap = (gold[o] - gold[t]) * wg / 100 + (xp[o] - xp[t]) * wx / 100 / 2 + (obj_.team[o].drake_total - obj_.team[t].drake_total) * 500 +
                                 (turrets[o] - turrets[t]) * 600;
        ObjTeam& T = obj_.team[t];
        const bool behind = gap >= E[K::BountyGap];
        if (behind != T.bounty) {
            if (T.gap_since < 0) T.gap_since = now_ms;
            if (now_ms - T.gap_since >= E[K::BountyDelay]) {
                T.bounty = behind, T.gap_since = -1;
                announce(AnnounceKind::ObjectiveBounty, 0, behind ? 1 : 0, Team(t));
            }
        } else {
            T.gap_since = -1;
        }
        T.bounty_pct = T.bounty ? std::int32_t(std::clamp<std::int64_t>((gap - E[K::BountyGap]) * E[K::BountyMax] / std::max<std::int64_t>(1, E[K::BountyGap]), 0, E[K::BountyMax])) : 0;
    }
}

std::int32_t World::obj_bounty(Team t, ObjKind k) const {
    if (!obj_.on || t == Team::Neutral || !obj_.team[ti(t)].bounty) return 0;
    const EpicConf& E = epic();
    const std::int64_t base = k == ObjKind::Drake ? E[K::DrakeBounty] : k == ObjKind::Elder ? E[K::ElderBounty] : k == ObjKind::Baron ? E[K::BaronBounty]
                            : k == ObjKind::Herald ? E[K::HeraldBounty] : k == ObjKind::Grubs ? E[K::GrubsBounty] : 0;
    return std::int32_t(base * (100 + obj_.team[ti(t)].bounty_pct) / 100);
}

// [U-689] [sec-epic] research C8: bots play around the objectives' timers (bots.cpp asks this before its own epic goal). A team with
// numbers (3+ alive, or 2+ enemies dead) goes to an objective that is up or comes within 30 s; the priority: a drake that gives the
// soul > the Great Gloom after a won fight > the Elder > the Herald > the Hungering Spirit > a drake > the Web Mother > grubs >
// a crab. The nearest bots go (all of them for the Gloom, the Elder and a soul drake; two for grubs, one for a crab). The kill itself
// is the usual bot attack; a bot with the Smite-like summoner finishes it (bot_summoners). A bot holding the Spirit Eye calls the
// Charger in a lane with its minions near an enemy turret; Eyes, roses and cinders near it are picked up.
bool World::obj_bot(Unit& u) {
    if (!obj_.on || !u.alive || u.team == Team::Neutral) return false;
    const EpicConf& E = epic();
    int allies = 0, enemies_dead = 0;
    for (const Unit& o : units)
        if (o.kind == UnitKind::Champion && !o.master) (o.team == u.team ? allies += o.alive : enemies_dead += !o.alive);
    // the Spirit Eye: call the Charger at a lane with own minions, near an enemy turret
    if (u.eye_until > now_ms && !u.eye_call_ms && !in_base(u)) {
        int minions = 0;
        bool turret = false;
        for (const Unit& o : units) {
            if (!o.alive) continue;
            const std::int64_t d = dist2(o.ux(), o.uy(), u.ux(), u.uy());
            minions += o.kind == UnitKind::Minion && o.team == u.team && !o.obj && d < 1'000LL * 1'000;
            turret |= o.kind == UnitKind::Turret && o.team != u.team && d < 2'500LL * 2'500;
        }
        if ((minions >= 2 && turret) || now_ms > u.eye_until - 20'000)
            for (int sl = 0; sl < kItemSlots; ++sl)
                if (u.items[std::size_t(sl)] >= 0 && kItems[std::size_t(u.items[std::size_t(sl)])].active == ItemActive::SpiritEye) {
                    command(u.id, {.kind = CmdKind::UseItem, .slot = std::uint8_t(sl), .x = u.ux(), .y = u.uy()});
                    break;
                }
    }
    // things to pick up near me: my team's Eye, grown roses, cinders
    for (const Pickup& p : pickups) {
        const bool want = (p.kind == kPkEye && std::size_t(p.what) == (std::size_t(u.team) & 1) && !u.eye_until) ||
                          (p.kind == kPkRose && p.charges >= 2) || p.kind == kPkCinder;
        if (want && dist2(p.x, p.y, u.ux(), u.uy()) < 1'200LL * 1'200) {
            u.botm.goal = kGoalPickup, u.botm.goal_unit = 0, u.botm.goal_x = p.x, u.botm.goal_y = p.y;
            return true;
        }
    }
    // [tune-3v3] the Web Mother as the old 3v3 mode's players took her (study T03; [DIG-VIL][DIG-511]): not at 10:00 by reflex, only
    // (a) with numbers (two of them dead, or more of us alive), (b) with a lead (our level 1+ above theirs, all of us alive), each only
    // strong enough (our average level ≥ kWebLevel), or (c) a steal: they are on her, she is low and we are behind. Once started the team
    // stays on her (obj_bot_commit).
    constexpr int kWebLevel10 = 90;  // (the team's average level × 10: the study's 9; at 8 the team often left her at a quarter of her health)
    int team = 0, foes = 0, my_lvl = 0, their_lvl = 0;
    for (const Unit& o : units)
        if (o.kind == UnitKind::Champion && !o.master && !o.clone && o.team != Team::Neutral)
            (o.team == u.team ? team : foes) += 1, (o.team == u.team ? my_lvl : their_lvl) += o.level;
    const int my10 = my_lvl * 10 / std::max(1, team), their10 = their_lvl * 10 / std::max(1, foes), foes_alive = foes - enemies_dead;
    const auto web_ok = [&](const Unit& m) {
        if (!m.alive || allies < 2 || now_ms < u.botm.web_retry_ms) return false;
        bool they_on = false;
        for (const Unit& e : units)
            they_on |= e.alive && e.kind == UnitKind::Champion && e.team != u.team && e.team != Team::Neutral && visible_to(u.team, e) &&
                       dist2(e.ux(), e.uy(), m.ux(), m.uy()) < 1'300LL * 1'300;
        const bool steal = they_on && visible_to(u.team, m) && m.hp < m.stats.health.total() * 2 / 5 && allies >= 2 && my10 <= their10;
        const bool numbers = enemies_dead >= 2 || (allies > foes_alive && allies >= 2);
        const bool lead = allies == team && my10 >= their10 + 10;
        return steal || ((numbers || lead) && my10 >= kWebLevel10);
    };
    const ObjTeam& T = obj_.team[std::size_t(u.team) & 1];
    const Unit* best = nullptr;
    int best_pri = -1;
    for (const Unit& m : units) {
        if (!m.obj || m.team != Team::Neutral || m.obj_index >= kCharger) continue;
        const bool soon = !m.alive && m.respawn_ms > 0 && m.respawn_ms - now_ms <= 30'000;
        if (!m.alive && !soon) continue;
        const ObjKind k = ObjKind(m.obj - 1);
        if (k != ObjKind::Vilemaw && allies < 3 && enemies_dead < 2) continue;
        int pri = 0, go = 3;  // (how important; how many of the nearest bots go)
        switch (k) {
            case ObjKind::Drake: pri = E[K::DrakeSoulAt] > 0 && T.drake_total + 1 >= E[K::DrakeSoulAt] ? 90 : 50, go = pri == 90 ? 5 : 3; break;
            case ObjKind::Baron: pri = allies > 5 - enemies_dead || now_ms >= 30 * 60'000 ? 80 : 0, go = 5; break;
            case ObjKind::Elder: pri = 75, go = 5; break;
            case ObjKind::Herald: pri = 60, go = 3; break;
            case ObjKind::Atakhan: pri = 55, go = 4; break;
            case ObjKind::Vilemaw: pri = web_ok(m) ? 45 : 0, go = 3; break;  // [tune-3v3]
            case ObjKind::Grubs: pri = 40, go = 2; break;
            case ObjKind::Scuttler: pri = now_ms < 12 * 60'000 ? 30 : 10, go = 1; break;
            case ObjKind::Count: break;
        }
        if (pri <= 0 || dist2(m.ux(), m.uy(), u.ux(), u.uy()) > 7'000LL * 7'000) continue;
        int nearer = 0;  // allied bots nearer to it than me: only the nearest `go` go
        for (const Unit& a : units)
            if (a.alive && a.kind == UnitKind::Champion && a.team == u.team && a.id != u.id &&
                dist2(a.ux(), a.uy(), m.home_x / kSub, m.home_y / kSub) < dist2(u.ux(), u.uy(), m.home_x / kSub, m.home_y / kSub))
                ++nearer;
        if (nearer >= go) continue;
        if (pri > best_pri) best_pri = pri, best = &m;
    }
    if (!best) return false;
    u.botm.goal = kGoalEpic;
    u.botm.goal_unit = best->alive ? best->id : 0;
    u.botm.goal_x = best->home_x / kSub, u.botm.goal_y = best->home_y / kSub;
    return true;
}

// [tune-3v3] the team is on the Web Mother (she is hurt and one of us is at her): stay until she dies or two of us fell (study T03:
// "commit"). bots.cpp asks this before defending and joining fights.
bool World::obj_bot_commit(Unit& u) {
    if (!obj_.on || !u.alive || u.team == Team::Neutral) return false;
    for (const Unit& m : units) {
        if (!m.alive || !is_obj(m, ObjKind::Vilemaw) || dist2(u.ux(), u.uy(), m.ux(), m.uy()) > 5'000LL * 5'000 ||
            !visible_to(u.team, m) || m.hp >= m.stats.health.total() * 97 / 100)
            continue;
        int on = 0, fallen = 0, living = 0;
        for (const Unit& a : units)
            if (a.kind == UnitKind::Champion && !a.master && !a.clone && a.team == u.team) {
                fallen += !a.alive;
                living += a.alive;
                on += a.alive && (m.aggro == a.id || (a.order.kind == OrderKind::Attack && a.order.target == m.id)) &&
                      dist2(a.ux(), a.uy(), m.ux(), m.uy()) < 1'200LL * 1'200;
            }
        if (on == 0 || fallen >= 2 || living < 2) continue;
        u.botm.goal = kGoalEpic, u.botm.goal_unit = m.id, u.botm.goal_x = m.ux(), u.botm.goal_y = m.uy();
        return true;
    }
    return false;
}

}  // namespace em
