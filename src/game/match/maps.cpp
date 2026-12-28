// [U-420][U-421] The maps (one MapDef each, same format). The first one is the original map.
#include "game/match/maps.hpp"
#include "game/match/pipeline.hpp"
#include "game/match/setup_parts.hpp"  // [U-742]

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>

#include "map/default_map.hpp"
#include "map/mode_maps.hpp"  // [sec-modes]
#include "game/versions.hpp"   // [U-698] version_context_changed
#include "game/mobs/unit_tweaks.hpp"  // [U-698] unit lines of a map

namespace em {

namespace {
// ---- [U-690][U-693] (sec-smite) the Smite section's places on the Elemental World (Fire side; mirrored = Earth's copy). The solo lane is
// the top one (the fire giant's side, the island at 170, 170), the duo lane the bottom one (the gold boss's island at 341, 341).
std::vector<MonsterSpot> smite_conquest_spots() {
    return {
        {{150, 300}, "Fire-Ferret Manticore"}, {{110, 300}, "Saber-Moose Centaur"}, {{190, 360}, "Chimera of Three Nations"},  // the middle
        {{174, 442}, "Pond Satyr-Spirit"}, {{230, 430}, "Sand Scorpion"}, {{150, 410}, "Back Harpies"},  // the duo side
        {{130, 250}, "Dune Scorpion"}, {{80, 360}, "Tree Dryad"}, {{60, 250}, "Bandit Camp"},             // the solo side
        {{270, 400}, "Void Lurker"},                                                                       // (Y9-Y11 only)
        {{238, 238}, "Mid Harpies (giant side)", false}, {{273, 273}, "Mid Harpies (fury side)", false},
        {{238, 238}, "Flame Seer", false},                                     // the solo objective (from 10:00, in the giant-side mid camp)
        {{170, 170}, "Magma Colossus", false}, {{170, 170}, "Ox-Spirit King", false}, {{176, 162}, "Imps", false},  // the giant pit
        {{341, 341}, "Ember Sovereign", false},                                // the gold boss's pit
        {{64, 64}, "Totem of the Four Winds", false},                          // the solo lane's outer edge
    };
}
std::vector<std::pair<CellPt, std::uint8_t>> smite_conquest_props() {  // pots, vases, crates; the bandit stashes by the bandit camp
    // ([U-695] 70,300 / 120,420 / 300,455 stood in thick forest — nobody could walk into them: moved to the nearest open ground)
    return {{{86, 317}, 0}, {{200, 470}, 1}, {{160, 350}, 2}, {{230, 300}, 0}, {{116, 423}, 1}, {{297, 451}, 0}, {{66, 258}, 3}, {{54, 242}, 3}};
}
// the modes (Smite's Joust, Assault, Arena, Slash; [U-693] the removed Siege, Clash, Domination; Conquest of older eras) as presets: the
// Elemental World's ground with other lanes, places and rule values (a version / map file may still change every one)
void add_smite_modes(std::vector<MapDef>& m) {
    const MapDef w = m.front();  // (a copy: m grows below)
    const auto preset = [&](std::string_view id, std::string_view name, std::string_view desc, int team, std::vector<int> lanes) {
        MapDef d = w;
        d.id = id, d.name = name, d.desc = desc, d.team_size = team;
        d.lanes.clear(), d.lane_structs.clear();
        for (const int l : lanes) {
            d.lanes.push_back(w.lanes[std::size_t(l)]);
            LaneStructs s = w.lane_structs[std::size_t(l)];
            s.t3 = kNoCell;  // two towers and the phoenix (the inhibitor) a lane
            d.lane_structs.push_back(s);
        }
        d.nexus_turrets.clear();  // (the titan has no towers of its own)
        d.camps.clear(), d.aggro_camps.clear(), d.buff_camps.clear(), d.epics.clear();  // (the Smite jungle instead)
        d.rules.allow.section[std::size_t(Section::Smite)] = 1;
        return d;
    };
    const auto rule = [](MapDef& d, std::string_view key, std::string_view v) { set_map_rule(d.rules, key, v); };
    {  // Conquest (Smite 2-like) and older eras of it
        static constexpr const char* kEra[][3] = {{"smite_conquest", "Conquest (Smite-like)", "0"}, {"smite_conquest_y12", "Conquest, years 9-12", "6"},
                                                  {"smite_conquest_s6", "Conquest, seasons 5-6", "4"}, {"smite_conquest_s4", "Conquest, season 4", "3"},
                                                  {"smite_conquest_s1", "Conquest, seasons 1-2", "1"}};
        for (const auto& e : kEra) {
            MapDef d = preset(e[0], e[1], "5 v 5, three lanes: two towers and a phoenix each, the titan; the gold boss, the fire giant, buff camps, pots", 5, {0, 1, 2});
            rule(d, "rule.legacy_era", e[2]);
            m.push_back(std::move(d));
        }
    }
    {  // Joust: 3 v 3, one lane, its jungle on each side; towers and phoenixes take only autoattacks (S4); the ox-spirit king silences them
        MapDef d = preset("smite_joust", "Joust (Smite-like)", "3 v 3, one lane: a tower, a phoenix and the titan; damage / mana / purple buffs, the ox-spirit king", 3, {1});
        d.smite_spots = {{{150, 300}, "Fire-Ferret Manticore"}, {{190, 360}, "Pond Satyr-Spirit"}, {{270, 400}, "Chimera of Three Nations"},
                         {{238, 238}, "Ox-Spirit King", false}, {{273, 273}, "Mid Harpies (fury side)", false}};
        d.props = {{{230, 300}, 0}, {{160, 350}, 1}};
        rule(d, "skills_hit_structures", "0"), rule(d, "rule.start_level", "3"), rule(d, "rule.phoenix_respawn_s", "180");
        m.push_back(std::move(d));
        MapDef duel = m.back();  // Smite 2's 1 v 1 Duel on the joust lane
        duel.id = "smite_duel", duel.name = "Duel (Smite-like)", duel.desc = "1 v 1 on the joust lane", duel.team_size = 1;
        m.push_back(std::move(duel));
    }
    {  // Assault: 5 v 5, one winding lane, no camps, random champions with a reroll, 3,000 gold, shop only at the start / after a death
        MapDef d = preset("smite_assault", "Assault (Smite-like)", "5 v 5, one lane, no jungle; random champions (one reroll), shop only after a death, no going home", 5, {1});
        d.smite_spots.clear(), d.smite_sites.clear();
        d.props = {{{120, 400}, 1}, {{170, 340}, 0}, {{215, 290}, 2}};
        rule(d, "rule.random_god", "1"), rule(d, "rule.fountain_shop", "1"), rule(d, "rule.start_gold", "3000"), rule(d, "rule.start_level", "3");
        m.push_back(std::move(d));
    }
    {  // Arena: 5 v 5, no towers; 500 tickets, a minion 1, a champion 5, a minion through the portal 1, a siege beast every 10 kills (10)
        MapDef d = preset("smite_arena", "Arena (Smite-like)", "5 v 5, no towers: 500 tickets each; kills and minions at the portal take them", 5, {1});
        d.lane_structs.clear();
        d.smite_spots.clear(), d.smite_sites.clear(), d.teleporters.clear();
        rule(d, "rule.tickets", "500"), rule(d, "rule.start_level", "3"), rule(d, "rule.start_gold", "2500");
        m.push_back(std::move(d));
    }
    {  // Slash: 5 v 5, two lanes, three jungles between them, the giant in the middle (Smite's Apophis)
        MapDef d = preset("smite_slash", "Slash (Smite-like)", "5 v 5, two lanes, three jungles; a boss in the middle", 5, {0, 2});
        d.smite_spots = {{{150, 300}, "Fire-Ferret Manticore"}, {{174, 442}, "Pond Satyr-Spirit"}, {{110, 300}, "Saber-Moose Centaur"},
                         {{150, 410}, "Back Harpies"}, {{238, 238}, "Magma Colossus", false}, {{273, 273}, "Mid Harpies (fury side)", false}};
        rule(d, "rule.start_level", "3"), rule(d, "rule.giant_first_s", "600");
        m.push_back(std::move(d));
    }
    {  // [U-693] Siege (removed 2022): 4 v 4, two lanes, a jungle between; the siege golem at the centre, points from kills give one
        MapDef d = preset("smite_siege", "Siege (old Smite-like)", "4 v 4, two lanes; kill the golem at the centre or gather points: it marches with your wave", 4, {0, 2});
        d.smite_spots = {{{150, 300}, "Fire-Ferret Manticore"}, {{174, 442}, "Pond Satyr-Spirit"}, {{150, 410}, "Back Harpies"},
                         {{256, 256}, "Siege Golem", false}};
        rule(d, "rule.siege_points", "100"), rule(d, "rule.ward_max", "1"), rule(d, "allow.smite_legacy", "1"), rule(d, "rule.legacy_era", "5");
        m.push_back(std::move(d));
    }
    {  // [U-693] Clash (removed 2022): 5 v 5, two lanes, a smaller jungle, the titan
        MapDef d = preset("smite_clash", "Clash (old Smite-like)", "5 v 5, two lanes, a small jungle", 5, {0, 2});
        d.smite_spots = {{{150, 300}, "Fire-Ferret Manticore"}, {{150, 410}, "Back Harpies"}, {{238, 238}, "Magma Colossus", false}};
        rule(d, "allow.smite_legacy", "1"), rule(d, "rule.legacy_era", "5");
        m.push_back(std::move(d));
    }
    {  // [U-693] Domination (removed 2014): hold capture sites; each one held costs the other side a point a second, a kill 10
        MapDef d = preset("smite_domination", "Domination (old Smite-like)", "5 v 5, three capture sites: hold them to bring the enemy's points to zero", 5, {1});
        d.lane_structs.clear();
        d.minions.melee = d.minions.ranged = 0, d.minions.siege_every = 0;
        d.smite_spots.clear(), d.teleporters.clear();
        d.smite_sites = {{256, 256}, {150, 300}, {361, 211}};
        rule(d, "rule.capture_sites", "500"), rule(d, "allow.smite_legacy", "1"), rule(d, "rule.legacy_era", "1");
        m.push_back(std::move(d));
    }
}

// [U-778] Only fixed, rule-independent terrain is reusable. All built-in
// variants of the same generator share one lazy, immutable source (1 MiB).
// Each match receives its own deep copy before placing structures or units.
// File-backed maps continue to use the current cells from their MapDef.
template <Grid (*Generate)()>
Grid built_in_terrain() {
    static const Grid source = Generate();
    return source;
}

std::vector<MapDef> make_maps() {
    std::vector<MapDef> m;
    // ---- the original map: 3 lanes, sea along the diagonal, poles with portals, epic sea islands [X-07]
    m.push_back(MapDef{
        .id = "elemental_world", .name = "Elemental World",
        .desc = "5 v 5, three lanes, the sea between the nations, poles with spirit portals, epic monsters on sea islands",
        .make = built_in_terrain<make_default_map>, .team_size = 5, .pack = "map_elemental_world",
        .base = {40, 471}, .fountain = {18, 493}, .nexus = {46, 465},
        .pole = {28, 28}, .portal = {10, 10}, .spirit_island = {256, 256},
        .lanes = {{{40, 450}, {28, 400}, {28, 250}, {28, 100}, {50, 50}, {100, 28}, {250, 28}, {400, 28}, {450, 40}},
                  {{62, 449}, {110, 401}, {160, 351}, {210, 301}, {256, 256}, {301, 210}, {351, 160}, {401, 110}, {449, 62}},
                  {{61, 471}, {111, 483}, {261, 483}, {411, 483}, {461, 461}, {483, 411}, {483, 261}, {483, 111}, {471, 61}}},
        .lane_structs = {{{28, 175}, {28, 290}, {30, 385}, {32, 420}},
                         {{196, 315}, {150, 361}, {104, 407}, {80, 431}},
                         {{336, 483}, {221, 483}, {126, 483}, {91, 480}}},
        .nexus_turrets = {{60, 458}, {53, 451}},
        .camps = {{110, 300}, {150, 410}, {230, 430}, {80, 360}, {190, 360}},
        .aggro_camps = {{130, 250}, {270, 400}, {60, 250}},
        .buff_camps = {{150, 300}, {174, 442}},
        .dark_spirits = {{26, 14}, {14, 26}},
        .epics = {{{170, 170}, "Lion Turtle"}, {{341, 341}, "Sun Dragons"}, {{299, 299}, "Face Stealer"}},
        .epic_islands = true,
        .minions = {.melee = 3, .ranged = 3, .siege_every = 3, .first_ms = 65'000, .period_ms = 30'000},
        .decor = {{{215, 395}, "air_temple"}},
        .storms = {{100, 200}},  // [U-562] a stormy wood between the top and middle lanes (and its mirror)
        .swamps = {{312, 440}},     // [U-638] in the forest by the bottom lane's jungle (and its mirror)
        .volcanoes = {{70, 168}},   // [U-638] in the open field between the top lane and the sea (and its mirror)
        .secret_shops = {{175, 330}},  // [U-657] (Claude idea places; a rune moves to the nearest walkable ground)
        .rune_power = {{220, 250}}, .rune_bounty = {{130, 340}, {200, 410}}, .rune_wisdom = {{70, 300}},
        .shrines = {{120, 385}, {205, 395}},  // [fin-sections] in the team's own jungle (moved to the nearest free ground)
        // [U-689] [sec-epic] the League-like objectives (where the objective system runs): the drakes on the Sun Dragons' island, the
        // Great Gloom (with the grubs and the Herald before it) on the Lion Turtle's, a crab circling each island, the Hungering
        // Spirit by the top / bottom lane where it meets the sea
        .objective_slots = {{ObjSlot::DragonPit, {341, 341}}, {ObjSlot::BaronPit, {170, 170}}, {ObjSlot::RiverTop, {170, 170}},
                            {ObjSlot::RiverBot, {341, 341}}, {ObjSlot::AtakhanTop, {78, 34}}, {ObjSlot::AtakhanBot, {433, 477}}},
        // [sec-dota] [U-692] the Colossus's day pit on the Fire bank, its night pit on the Earth bank; the rest also at the mirror point
        // ([U-695] the pits were in thick forest (moved to the nearest open ground: 163,297 and its mirror); the Eye at 55,330 stood on a raised
        // spot no body reaches: 68,336)
        .dota = {.roshan_pits = {{163, 297}, {348, 214}}, .tormentors = {{90, 250}}, .watchers = {{110, 235}, {245, 345}, {165, 440}, {68, 336}},
                 .outposts = {{100, 215}, {280, 445}}, .lotus_pools = {{225, 315}}, .side_shops = {{45, 230}, {290, 470}}},
        // [U-690] (sec-smite) the Smite section's jungle on this map (rule set Smite-like): Conquest-like, on the old clearings
        .smite_spots = smite_conquest_spots(), .props = smite_conquest_props(), .smite_sites = {{120, 200}, {391, 311}}, .teleporters = {{30, 478}},
    });
    // ---- [U-421][U-455] the Foggy Swamp: 3 v 3, two lanes (top / bottom) around the swamp — shallow water, vines,
    // groves and the great banyan tree whose roots ring the centre pit, where the Swamp Monster waits. A place of
    // its own in the Avatar world (only the two-lane layout is kept from LoL's old map). West Fire, east Earth.
    m.push_back(MapDef{
        .id = "foggy_swamp", .name = "Foggy Swamp",
        .desc = "3 v 3, two lanes around the swamp; the great banyan's roots ring the pit of the Swamp Monster",
        .make = built_in_terrain<make_twisted_grove>, .team_size = 3, .pack = "map_foggy_swamp",
        .base = {52, 256}, .fountain = {28, 256}, .nexus = {64, 256},
        .lanes = {{{72, 236}, {100, 168}, {170, 150}, {256, 146}, {342, 150}, {412, 168}, {440, 236}},
                  {{72, 275}, {99, 343}, {169, 361}, {255, 365}, {341, 361}, {411, 343}, {439, 275}}},
        .lane_structs = {{{176, 150}, {118, 160}, kNoCell, {86, 205}},
                         {{175, 361}, {117, 351}, kNoCell, {85, 306}}},
        .nexus_turrets = {{78, 246}, {78, 266}},
        .camps = {{150, 215}, {150, 296}, {210, 256}},
        .aggro_camps = {{205, 200}, {205, 312}},
        .buff_camps = {{120, 256}},
        .epics = {{{256, 256}, "Swamp Monster"}},
        .minions = {.melee = 3, .ranged = 3, .siege_every = 3, .first_ms = 45'000, .period_ms = 30'000},
        .secret_shops = {{160, 190}},  // [U-657]
        .rune_power = {{230, 220}}, .rune_bounty = {{175, 256}}, .rune_wisdom = {{100, 200}},
        .shrines = {{140, 236}},  // [fin-sections]
        .objective_slots = {{ObjSlot::VilemawPit, {256, 256}}},  // [U-689] [sec-epic] the Web Mother in the banyan's pit
        .dota = {.roshan_pits = {{256, 200}, {256, 311}}, .tormentors = {{200, 300}}, .watchers = {{120, 200}, {200, 360}},  // [sec-dota]
                 .outposts = {{140, 290}}, .lotus_pools = {{230, 256}}, .side_shops = {{120, 150}}},
    });
    // ---- [U-691][U-693] [sec-modes] the maps of the League mode presets (map/mode_maps.cpp); playable as plain maps too
    // the Seal Ring (Spirit Crossing, Ascent, Dying Star): the ring's two halves are its lanes, the bases at its west / east ends
    m.push_back(MapDef{
        .id = "seal_ring", .name = "Seal Ring",
        .desc = "5 v 5 round a ring track; a walled middle with four aisles to the centre (made for Spirit Crossing)",
        .make = built_in_terrain<make_seal_ring>, .team_size = 5, .pack = "map_seal_ring",
        .base = {44, 256}, .fountain = {26, 256}, .nexus = {58, 256},
        .lanes = {{{60, 256}, {82, 222}, {104, 168}, {168, 104}, {256, 80}, {344, 104}, {408, 168}, {430, 222}, {451, 255}},
                  {{60, 256}, {82, 290}, {104, 344}, {168, 408}, {256, 432}, {344, 408}, {408, 344}, {430, 290}, {451, 255}}},
        .lane_structs = {{{131, 131}, {90, 200}, kNoCell, {68, 244}}, {{131, 381}, {90, 312}, kNoCell, {68, 268}}},
        .nexus_turrets = {{52, 246}, {52, 266}},
        .minions = {.melee = 3, .ranged = 3, .siege_every = 3, .first_ms = 60'000, .period_ms = 30'000},
    });
    // the Howling Gorge (Frostbridge Brawl, Tidewreck Bridge, Mirror Pond, Duel Pit): one frozen lane along the diagonal
    m.push_back(MapDef{
        .id = "howling_gorge", .name = "Howling Gorge",
        .desc = "5 v 5 on one wide frozen lane between icy cliffs (made for Frostbridge Brawl)",
        .make = built_in_terrain<make_howling_gorge>, .team_size = 5, .pack = "map_howling_gorge",
        .base = {40, 471}, .fountain = {20, 491}, .nexus = {52, 459},
        .lanes = {{{64, 447}, {100, 411}, {150, 361}, {256, 255}, {361, 150}, {411, 100}, {447, 64}}},
        .lane_structs = {{{164, 348}, {112, 400}, kNoCell, {90, 422}}},
        .nexus_turrets = {{62, 444}, {68, 452}},
        .minions = {.melee = 3, .ranged = 3, .siege_every = 2, .first_ms = 50'000, .period_ms = 25'000},
    });
    // the Ember Pit (bouts): four pits over lava, eight team platforms, stone bridges (a cross through the middle is its lane)
    m.push_back(MapDef{
        .id = "ember_pit", .name = "Ember Pit",
        .desc = "Four round pits over lava, eight team platforms, stone bridges between them (made for the Ember Pit bouts)",
        .make = built_in_terrain<make_ember_pit>, .team_size = 2, .pack = "map_ember_pit",
        .base = {40, 256}, .fountain = {34, 256}, .nexus = {48, 256},
        .lanes = {{{52, 256}, {150, 256}, {256, 256}, {362, 256}, {459, 255}}},
        .lane_structs = {{{120, 256}, {90, 256}, kNoCell, {70, 256}}},
        .nexus_turrets = {{46, 248}, {46, 264}},
        .minions = {.melee = 2, .ranged = 2, .siege_every = 3, .first_ms = 65'000, .period_ms = 30'000},
    });
    // [U-785] Keep slot 5 for old saves and as a fallback. load_custom_maps() replaces it
    // in place with custom_maps/crescent_hollow.emap, including the player's edits.
    // ---- [U-699] the Crescent Hollow (map/mode_maps.cpp: our own 3 v 3 two-lane map, made for the Hollow Altars preset): three turrets and
    // an inhibitor a lane, one turret at the Nation Shrine (the old 3v3 mode's 7 a team), three camps a side, the Web Mother's pit at the top centre
    m.push_back(MapDef{
        .id = "crescent_hollow", .name = "Crescent Hollow",
        .desc = "3 v 3, two lanes round a moonlit hollow: Spirit Altars on both sides of a glade held by two crescent ponds, the Web Mother's pit above it",
        .make = built_in_terrain<make_crescent_hollow>, .team_size = 3, .pack = "map_crescent_hollow",
        .base = {50, 256}, .fountain = {26, 256}, .nexus = {62, 256},
        .lanes = {{{74, 238}, {96, 196}, {130, 160}, {180, 138}, {256, 130}, {331, 138}, {381, 160}, {415, 196}, {437, 238}},
                  {{74, 273}, {96, 315}, {130, 351}, {180, 373}, {256, 381}, {331, 373}, {381, 351}, {415, 315}, {437, 273}}},
        .lane_structs = {{{205, 135}, {148, 151}, {104, 187}, {84, 219}}, {{205, 376}, {148, 360}, {104, 324}, {84, 292}}},
        .nexus_turrets = {{76, 256}},
        .camps = {{168, 210}, {168, 301}, {136, 256}},  // [tune-3v3] three plain camps a side: the old 3v3 map had no buff camp (study T05)
        .minions = {.melee = 3, .ranged = 3, .siege_every = 3, .first_ms = 45'000, .period_ms = 30'000},
        // [tune-3v3] three monsters a camp (the old 3v3 map's camps had 2 … 4: nine a side, every one a last hit)
        .spots = {{{164, 207}, "Wandering Spirit"}, {{172, 207}, "Wandering Spirit"}, {{164, 304}, "Spirit Wolf"}, {{172, 304}, "Spirit Wolf"},
                  {{133, 251}, "Wandering Spirit"}, {{133, 261}, "Wandering Spirit"}},
        .objective_slots = {{ObjSlot::VilemawPit, {256, 180}}},  // [sec-epic] the Web Mother in the pit at the top centre
    });
    // [U-690][U-693] (sec-smite) the Smite-like modes as presets of the Elemental World ([U-695] last: the maps before keep their old
    // index, e.g. a saved map=1 is the Foggy Swamp again)
    add_smite_modes(m);
    return m;
}
int g_map = 0;
std::vector<MapOverride> g_overrides;  // [U-578] the active game version's per-map changes

bool read_int(std::string_view v, int& out, int lo, int hi) {
    int x = 0;
    const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), x);
    if (ec != std::errc() || p != v.data() + v.size() || x < lo || x > hi) return false;
    out = x;
    return true;
}
constexpr std::size_t kMaxMaps = 60;
std::vector<MapDef>& store() {
    static std::vector<MapDef> all = [] {
        std::vector<MapDef> v = make_maps();
        v.reserve(kMaxMaps);  // never moves: cur_map() references stay good
        return v;
    }();
    return all;
}
}  // namespace

std::span<const MapDef> maps() { return store(); }
Grid map_grid(const MapDef& m) {
    if (m.make) return m.make();
    Grid g;
    if (m.cells && m.cells->size() == std::size_t(kGridSize) * kGridSize)
        for (int y = 0; y < kGridSize; ++y)
            for (int x = 0; x < kGridSize; ++x) g.at(x, y) = Cell((*m.cells)[std::size_t(y) * kGridSize + std::size_t(x)]);
    return g;
}
void reset_maps() {
    auto& v = store();
    const std::string_view cur = v[std::size_t(std::clamp(g_map, 0, int(v.size()) - 1))].id;
    v = make_maps();
    v.reserve(kMaxMaps);
    g_map = std::clamp(map_index(cur), 0, int(v.size()) - 1);
    rules_changed();  // [U-590]
}
bool add_map(MapDef m) {
    rules_changed();  // [U-590] (a map can be replaced where it is)
    auto& v = store();
    for (MapDef& o : v)
        if (o.id == m.id) {
            o = std::move(m);
            return true;
        }
    if (v.size() >= kMaxMaps) return false;
    v.push_back(std::move(m));
    return true;
}
bool set_map_rule(MapRules& r, std::string_view key, std::string_view value) {  // [U-574][U-578]
    int x = 0;
    if (key == "classic_recall") return read_int(value, x, 0, 1) && ((r.classic_recall = x != 0), true);
    if (key == "skills_hit_structures") return read_int(value, x, 0, 1) && ((r.skills_hit_structures = x != 0), true);  // [U-614]
    if (key == "day_night") return read_int(value, x, 0, 1) && ((r.day_night = x != 0), true);
    if (key == "sky_events") return read_int(value, x, 0, kSkyAll) && ((r.sky_events = std::uint8_t(x)), true);
    if (key == "day_seconds") return read_int(value, x, 30, 600) && ((r.day_seconds = x), true);
    if (key == "vision_pct") return read_int(value, x, 30, 300) && ((r.vision_pct = x), true);
    if (key == "vision_shape") return read_int(value, x, 0, int(VisionShape::Count) - 1) && ((r.vision_shape = VisionShape(x)), true);
    if (key == "elevation") return parse_elevation(value, r.elevation.system);            // [U-696]
    if (key == "elevation_era") return parse_uphill_era(value, r.elevation.uphill);
    if (key == "swamps") return read_int(value, r.swamps, 0, kMaxPlaces);  // [U-638]
    if (key == "swamp_size") return read_int(value, r.swamp_size, 6, 40);
    if (key == "volcanoes") return read_int(value, r.volcanoes, 0, kMaxPlaces);
    if (key == "volcano_size") return read_int(value, r.volcano_size, 10, 40);
    if (key == "eruptions") return read_int(value, x, 0, 1) && ((r.eruptions = x != 0), true);
    if (key == "eruption_every_s") return read_int(value, r.eruption_every_s, 10, 600);
    if (key == "rain_water") return read_int(value, x, 0, 1) && ((r.rain_water = x != 0), true);
    if (key == "rune_power_s") return read_int(value, x, 0, 3'600) && ((r.rune_power_s = x), true);  // [U-657]
    if (key == "rune_bounty_s") return read_int(value, x, 0, 3'600) && ((r.rune_bounty_s = x), true);
    if (key == "rune_wisdom_s") return read_int(value, x, 0, 3'600) && ((r.rune_wisdom_s = x), true);
    if (key == "rule.epic_era" || key == "epic_era") return check_epic_line("epic_era", value) && ((r.epic_era = std::string(value)), true);  // [U-689] [sec-epic]
    if (key.starts_with("epic.")) {  // [U-689] [sec-epic] epic.<objective>.<key> (a later line of the same key replaces it)
        if (!check_epic_line(key, value)) return false;
        std::erase_if(r.epic, [&](const auto& kv) { return kv.first == key; });
        r.epic.push_back({std::string(key), std::string(value)});
        return true;
    }
    if (key.starts_with("rule.")) return set_rule_value(r.values, key.substr(5), value);  // [U-590]
    if (key.starts_with("allow.")) return set_allow(r.allow, key.substr(6), value);      // [U-591]
    if (game_key_index(key) >= 0) return set_game_key(r.keys, key, value);               // [U-698]
    if (key.starts_with("variant.") && key.size() > 8) {  // [U-698] variant.<asset id> = 02, 01, base (game/packs.hpp)
        bool ok = !value.empty();
        for (std::string_view v = value; !v.empty() && ok;) {
            const std::size_t c = v.find(',');
            std::string_view w = v.substr(0, c);
            while (!w.empty() && w.front() == ' ') w.remove_prefix(1);
            while (!w.empty() && w.back() == ' ') w.remove_suffix(1);
            ok = w == "base" || (!w.empty() && w.size() <= 3 && std::ranges::all_of(w, [](char ch) { return ch >= '0' && ch <= '9'; }));
            v = c == std::string_view::npos ? std::string_view{} : v.substr(c + 1);
        }
        if (!ok) return false;
        const std::string id(key.substr(8));
        std::erase_if(r.variants, [&](const auto& kv) { return kv.first == id; });
        r.variants.push_back({id, std::string(value)});
        return true;
    }
    if (key.starts_with("unit.")) {  // [U-698] unit.<name>.<key> (the name's spaces may be '_')
        const std::size_t d = key.rfind('.');
        if (d <= 5) return false;
        std::string name(key.substr(5, d - 5));
        if (!std::ranges::contains(tweakable_units(), name)) std::ranges::replace(name, '_', ' ');
        std::vector<UnitTweak> probe;
        UnitLine l{name, std::string(key.substr(d + 1)), std::string(value)};
        if (!apply_unit_line_to(probe, l.name, l.key, l.value).empty()) return false;
        std::erase_if(r.units, [&](const UnitLine& o) { return o.name == l.name && o.key == l.key; });  // (the later line of a key wins)
        r.units.push_back(std::move(l));
        return true;
    }
    if (key == "pick.loadout") return set_pick_loadout(r.keys, value);                    // [leftovers] (an alias of the game key loadout.parts)
    return set_mode_rule(r.mode, key, value);                                             // [U-691] [sec-modes]
}
std::vector<std::pair<std::string, std::string>> map_rule_lines(const MapRules& r) {
    std::vector<std::pair<std::string, std::string>> out = {
        {"classic_recall", std::to_string(r.classic_recall)}, {"sky_events", std::to_string(r.sky_events)},
        {"day_night", std::to_string(r.day_night)},           {"day_seconds", std::to_string(r.day_seconds)},
        {"vision_pct", std::to_string(r.vision_pct)},         {"vision_shape", std::to_string(int(r.vision_shape))},
        {"skills_hit_structures", std::to_string(r.skills_hit_structures)},  // [U-614]
        {"swamps", std::to_string(r.swamps)}, {"swamp_size", std::to_string(r.swamp_size)}, {"volcanoes", std::to_string(r.volcanoes)},  // [U-638]
        {"volcano_size", std::to_string(r.volcano_size)}, {"eruptions", std::to_string(r.eruptions)}, {"eruption_every_s", std::to_string(r.eruption_every_s)},
        {"rain_water", std::to_string(r.rain_water)},
        {"rune_power_s", std::to_string(r.rune_power_s)}, {"rune_bounty_s", std::to_string(r.rune_bounty_s)},  // [U-657]
        {"rune_wisdom_s", std::to_string(r.rune_wisdom_s)}};
    // [U-696] only when not the default (the maps written before it stay the same)
    if (r.elevation.system != ElevSystem::Elemental) out.push_back({"elevation", kElevKeys[std::size_t(r.elevation.system)]});
    if (r.elevation.uphill != UphillEra::DotaEra) out.push_back({"elevation_era", kUphillEras[std::size_t(r.elevation.uphill)].key});
    for (const auto& [k, v] : rule_value_lines(r.values)) out.push_back({"rule." + k, v});  // [U-590]
    for (const auto& [k, v] : allow_lines(r.allow)) out.push_back({"allow." + k, v});      // [U-591]
    if (!r.epic_era.empty()) out.push_back({"rule.epic_era", r.epic_era});                  // [U-689] [sec-epic]
    for (const auto& kv : r.epic) out.push_back(kv);
    for (auto& kv : mode_rule_lines(r.mode)) out.push_back(std::move(kv));                  // [U-691] [sec-modes]
    for (auto& kv : game_key_lines(r.keys)) out.push_back(std::move(kv));                   // [U-698]
    for (const auto& [id, v] : r.variants) out.push_back({"variant." + id, v});               // [U-698]
    for (const UnitLine& u : r.units) {                                                       // [U-698] (spaces as '_': "key value" files)
        std::string n = u.name;
        std::ranges::replace(n, ' ', '_');
        out.push_back({"unit." + n + "." + u.key, u.value});
    }
    return out;
}
namespace {
std::vector<std::pair<std::string, std::string>> g_version_epic;  // [U-689] [sec-epic] the version's epic lines for every map
}  // namespace
void set_version_epic(std::vector<std::pair<std::string, std::string>> lines) {
    g_version_epic = std::move(lines);
    rules_changed();
}
const std::vector<std::pair<std::string, std::string>>& version_epic() { return g_version_epic; }
void set_map_overrides(std::vector<MapOverride> o) {
    g_overrides = std::move(o);
    rules_changed();  // [U-590]
}
std::vector<std::pair<std::string, std::string>> version_override_lines() {  // [U-698] every map ("*") first, then this map
    std::vector<std::pair<std::string, std::string>> out;
    for (const bool all : {true, false})
        for (const MapOverride& o : g_overrides)
            if (all ? o.map_id == "*" : o.map_id == cur_map().id) out.push_back({o.key, o.value});
    return out;
}
MapRules version_map_rules() {
    MapRules r;
    for (const auto& [k, v] : version_override_lines()) set_map_rule(r, k, v);
    return r;
}
MapRules cur_rules() {  // [U-698] the pipeline's order, lowest first (pipeline.hpp)
    MapRules r = cur_map().rules;                                                    // the map
    for (const auto& [k, v] : version_override_lines()) set_map_rule(r, k, v);       // the version: every map, then this map
    apply_preset_lines(r);                                                           // the mode preset ([U-698] over the version now)
    for (const auto& [k, v] : lobby_part_pairs()) set_map_rule(r, k, v);             // [U-742] the lobby's setup parts
    for (const auto& [k, v] : server_rule_pairs()) set_map_rule(r, k, v);            // the server's rules
    // A mapped objective moves with a version patch. Keep other kinds from
    // the preset, and all placements of the same kind within the patch.
    for (const auto& obj : patch_rules().mode.objects)
        std::erase_if(r.mode.objects, [&](const ModeObject& prev) { return prev.kind == obj.kind; });
    for (const auto& [k, v] : patch_lines()) set_map_rule(r, k, v);
    return r;
}
ElevRules cur_elevation() {  // [U-696]
    static ElevRules c;
    static unsigned gen = 0;
    static const MapDef* map = nullptr;
    if (gen != rules_gen() || map != &cur_map()) {
        gen = rules_gen(), map = &cur_map();
        c = cur_rules().elevation;
        if (c.uphill == UphillEra::DotaEra) c.uphill = uphill_era_of(rule_value(RuleKey::DotaEra) / 100);
    }
    return c;
}
SkyState map_sky(std::int64_t ms) {
    if (league_combat()) {
        SkyState s{};
        s.real_ms = ms;
        s.is_day = true;
        s.minute_of_day = 12 * 60;
        s.second_of_day = 12 * 3600;
        return s;
    }
    const MapRules r = cur_rules();
    SkyState s = WorldClock::at_ms(ms * 120 / std::clamp(r.day_seconds, 30, 600));  // the whole sky runs at the map's speed
    if (!(r.sky_events & kSkyEclipse)) s.solar_eclipse = false;
    if (!(r.sky_events & kSkyFullMoon)) s.full_moon = false;
    if (!(r.sky_events & kSkyComet)) s.comet_landed = false;
    if (!(r.sky_events & kSkyAlignment)) s.planetary_alignment = false;
    if (!r.day_night) s.is_day = true, s.minute_of_day = 12 * 60, s.second_of_day = 12 * 3600, s.solar_eclipse = false;  // always noon
    return s;
}
namespace {
struct PlaceCache {  // [U-638] built again when the map, its rules or the version change
    unsigned gen = 0;
    const MapDef* map = nullptr;
    std::vector<MapPlace> swamps, volcanoes;
    bool rain = true;
};
const PlaceCache& places() {
    static PlaceCache c;
    const MapDef* m = &cur_map();
    if (c.gen == rules_gen() && c.map == m) return c;
    c.gen = rules_gen(), c.map = m;
    const MapRules r = cur_rules();
    auto fill = [](std::vector<MapPlace>& out, const std::vector<CellPt>& at, int count, int size, PlaceKind k) {
        out.clear();
        for (std::size_t i = 0; i < at.size() && i < std::size_t(count); ++i)
            for (const bool mir : {false, true}) out.push_back({at[i], size, mir, k});
    };
    fill(c.swamps, m->swamps, r.swamps, r.swamp_size, PlaceKind::Swamp);
    fill(c.volcanoes, m->volcanoes, r.volcanoes, r.volcano_size, PlaceKind::Volcano);
    c.rain = r.rain_water;
    return c;
}
}  // namespace

const std::vector<MapPlace>& map_places(PlaceKind k) { return k == PlaceKind::Swamp ? places().swamps : places().volcanoes; }

const MapPlace* place_at(PlaceKind k, int cx, int cy) {
    for (const MapPlace& p : map_places(k)) {
        const CellPt c = p.mirror ? mirror(p.at) : p.at;
        const int r = p.radius + 3;
        if (std::abs(cx - c.first) <= r && std::abs(cy - c.second) <= r && place_depth(p, cx, cy) < 1) return &p;
    }
    return nullptr;
}

bool in_rain(std::int32_t x, std::int32_t y) {  // (integers only: the same answer on the server and every client)
    const MapDef& m = cur_map();
    if (m.storms.empty() || !places().rain) return false;
    const std::int64_t R = std::int64_t(m.storm_radius) * kCellUnits;
    for (const CellPt& s : m.storms)
        for (const CellPt c : {s, mirror(s)}) {
            const std::int64_t dx = x - (c.first * kCellUnits + kCellUnits / 2), dy = y - (c.second * kCellUnits + kCellUnits / 2);
            if (dx * dx + dy * dy <= R * R) return true;
        }
    return false;
}

// [U-753] One short lane. The lesson never enters maps(), map_index() or a queue.
const MapDef& map_at(int index) {
    if (index != kTutorialMap) return maps()[std::size_t(std::clamp(index, 0, int(maps().size()) - 1))];
    static const MapDef lesson = [] {
        MapDef m;
        m.id = "first_pass", m.name = "First Pass", m.desc = "A guided lesson on a single lane";
        m.make = make_first_pass, m.team_size = 1;
        m.base = {255, 370}, m.fountain = {255, 397}, m.nexus = {255, 365};
        m.lanes = {{{255, 351}, {255, 308}, {255, 256}, {256, 203}, {256, 160}}};
        m.lane_structs = {{{255, 300}, {255, 327}, kNoCell, {255, 346}}};
        m.minions = {.melee = 2, .ranged = 1, .siege_every = 3, .first_ms = 8'000, .period_ms = 23'000};
        m.rules.classic_recall = true, m.rules.sky_events = 0, m.rules.day_night = false;
        set_map_rule(m.rules, "rule.nexus.guard", "2");  // an inhibitor must fall first
        return m;
    }();
    return lesson;
}
const MapDef& cur_map() { return map_at(g_map); }
void set_map(int index) {
    g_map = index == kTutorialMap ? index : std::clamp(index, 0, int(maps().size()) - 1);
    rules_changed();  // [U-590]
    version_context_changed();  // [U-698] a version's patches may be for this map
}
int map_index(std::string_view id) {
    for (std::size_t i = 0; i < maps().size(); ++i)
        if (maps()[i].id == id) return int(i);
    return -1;
}

}  // namespace em
