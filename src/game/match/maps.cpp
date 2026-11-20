// [U-420][U-421] The maps (one MapDef each, same format). The first one is the original map.
#include "game/match/maps.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>

#include "map/default_map.hpp"
#include "map/mode_maps.hpp"  // [sec-modes]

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
        .swamps = {{312, 440}},     // [U-638] in the forest by the bottom lane's jungle (and its mirror)
        .volcanoes = {{70, 168}},   // [U-638] in the open field between the top lane and the sea (and its mirror)
        .secret_shops = {{175, 330}},  // [U-657] (Claude idea places; a rune moves to the nearest walkable ground)
        .rune_power = {{220, 250}}, .rune_bounty = {{130, 340}, {200, 410}}, .rune_wisdom = {{70, 300}},
        .shrines = {{120, 385}, {205, 395}},  // [fin-sections] in the team's own jungle (moved to the nearest free ground)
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
        .secret_shops = {{160, 190}},  // [U-657]
        .rune_power = {{230, 220}}, .rune_bounty = {{175, 256}}, .rune_wisdom = {{100, 200}},
        .shrines = {{140, 236}},  // [fin-sections]
    });
    // ---- [U-691][U-693] [sec-modes] the maps of the League mode presets (map/mode_maps.cpp); playable as plain maps too
    // the Seal Ring (Spirit Crossing, Ascent, Dying Star): the ring's two halves are its lanes, the bases at its west / east ends
    m.push_back(MapDef{
        .id = "seal_ring", .name = "Seal Ring",
        .desc = "5 v 5 round a ring track; a walled middle with four aisles to the centre (made for Spirit Crossing)",
        .make = make_seal_ring, .team_size = 5, .pack = "map_seal_ring",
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
        .make = make_howling_gorge, .team_size = 5, .pack = "map_howling_gorge",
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
        .make = make_ember_pit, .team_size = 2, .pack = "map_ember_pit",
        .base = {40, 256}, .fountain = {34, 256}, .nexus = {48, 256},
        .lanes = {{{52, 256}, {150, 256}, {256, 256}, {362, 256}, {459, 255}}},
        .lane_structs = {{{120, 256}, {90, 256}, kNoCell, {70, 256}}},
        .nexus_turrets = {{46, 248}, {46, 264}},
        .minions = {.melee = 2, .ranged = 2, .siege_every = 3, .first_ms = 65'000, .period_ms = 30'000},
    });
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
    if (key.starts_with("rule.")) return set_rule_value(r.values, key.substr(5), value);  // [U-590]
    if (key.starts_with("allow.")) return set_allow(r.allow, key.substr(6), value);      // [U-591]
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
    for (const auto& [k, v] : rule_value_lines(r.values)) out.push_back({"rule." + k, v});  // [U-590]
    for (const auto& [k, v] : allow_lines(r.allow)) out.push_back({"allow." + k, v});      // [U-591]
    for (auto& kv : mode_rule_lines(r.mode)) out.push_back(std::move(kv));                  // [U-691] [sec-modes]
    return out;
}
void set_map_overrides(std::vector<MapOverride> o) {
    g_overrides = std::move(o);
    rules_changed();  // [U-590]
}
MapRules version_map_rules() {
    MapRules r;
    for (const MapOverride& o : g_overrides)
        if (o.map_id == cur_map().id) set_map_rule(r, o.key, o.value);
    return r;
}
MapRules cur_rules() {
    MapRules r = cur_map().rules;
    apply_preset_lines(r);  // [U-691] [sec-modes] the lobby's mode preset (the version still wins)
    for (const MapOverride& o : g_overrides)  // a game version's change wins over the map's own setting
        if (o.map_id == cur_map().id) set_map_rule(r, o.key, o.value);
    return r;
}
SkyState map_sky(std::int64_t ms) {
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

const MapDef& cur_map() { return maps()[std::size_t(std::clamp(g_map, 0, int(maps().size()) - 1))]; }
void set_map(int index) {
    g_map = std::clamp(index, 0, int(maps().size()) - 1);
    rules_changed();  // [U-590]
}
int map_index(std::string_view id) {
    for (std::size_t i = 0; i < maps().size(); ++i)
        if (maps()[i].id == id) return int(i);
    return -1;
}

}  // namespace em
