// [U-420][U-421] The maps (one MapDef each, same format). The first one is the original map.
#include "game/match/maps.hpp"

#include <algorithm>

#include "map/default_map.hpp"

namespace em {

namespace {
std::vector<MapDef> make_maps() {
    std::vector<MapDef> m;
    // ---- the original map: 3 lanes, sea along the diagonal, poles with portals, epic sea islands [X-07]
    m.push_back(MapDef{
        .id = "elemental_world", .name = "Elemental World",
        .desc = "5 v 5, three lanes, the sea between the nations, poles with spirit portals, epic monsters on sea islands",
        .make = make_default_map, .team_size = 5, .pack = "map_elemental_world",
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
    });
    // ---- [U-421][U-455] the Foggy Swamp: 3 v 3, two lanes (top / bottom) around the swamp — shallow water, vines,
    // groves and the great banyan tree whose roots ring the centre pit, where the Swamp Monster waits. A place of
    // its own in the Avatar world (only the two-lane layout is kept from LoL's old map). West Fire, east Earth.
    m.push_back(MapDef{
        .id = "foggy_swamp", .name = "Foggy Swamp",
        .desc = "3 v 3, two lanes around the swamp; the great banyan's roots ring the pit of the Swamp Monster",
        .make = make_twisted_grove, .team_size = 3, .pack = "map_foggy_swamp",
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
    });
    return m;
}
int g_map = 0;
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
}
bool add_map(MapDef m) {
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
const MapDef& cur_map() { return maps()[std::size_t(std::clamp(g_map, 0, int(maps().size()) - 1))]; }
void set_map(int index) { g_map = std::clamp(index, 0, int(maps().size()) - 1); }
int map_index(std::string_view id) {
    for (std::size_t i = 0; i < maps().size(); ++i)
        if (maps()[i].id == id) return int(i);
    return -1;
}

}  // namespace em
