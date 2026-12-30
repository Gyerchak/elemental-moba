#pragma once
// [U-420] Maps. Every map is ONE MapDef in the same format: its terrain generator, the bases, the lanes (minion
// paths) and the structures on them, jungle camps, epic monsters, portals, the minion waves and its own resource pack
// (resourcepacks/<pack>/ — tried before the default pack while that map is played). Fire Nation side; the Earth Nation
// side defaults to the point mirror. Add a map = add a MapDef in maps.cpp.
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/elevation_rules.hpp"
#include "core/grid.hpp"
#include "core/world_clock.hpp"
#include "game/match/game_rules.hpp"
#include "game/match/layout.hpp"
#include "game/mobs/objectives.hpp"  // [sec-epic]
#include "game/match/modes.hpp"
#include "game/match/pipeline.hpp"  // [U-698]
#include "map/places.hpp"

namespace em {

struct EpicSpot {
    CellPt cell;
    std::string_view monster;  // a name from kMonsters
};
// [U-420] minion waves of a map (the minion logic itself is the same everywhere)
struct MinionWaves {
    int melee = 3, ranged = 3;
    int siege_every = 3;               // a siege minion every N-th wave
    std::int64_t first_ms = 65'000, period_ms = 30'000;
};
inline constexpr CellPt kNoCell{-1, -1};

// Each populated group replaces its entire Earth-side mirror. Explicit rows
// follow physical lane order, just like the waypoints and unit lane IDs.
struct AwayStructures {
    CellPt nexus = kNoCell;
    std::vector<CellPt> nexus_turrets;
    std::vector<LaneStructs> lane_structs;

    [[nodiscard]] CellPt core(CellPt home) const { return nexus == kNoCell ? mirror(home) : nexus; }
    [[nodiscard]] LaneStructs lane(std::span<const LaneStructs> home, std::size_t i) const {
        if (i < lane_structs.size()) return lane_structs[i];
        const auto& s = home[home.size() - 1 - i];
        const auto flip = [](CellPt p) { return p == kNoCell ? kNoCell : mirror(p); };
        return {flip(s.t1), flip(s.t2), flip(s.t3), flip(s.inhib)};
    }
    void each_turret(std::span<const CellPt> home, auto visit) const {
        if (nexus_turrets.empty()) {
            for (CellPt p : home) visit(mirror(p));
        } else {
            for (CellPt p : nexus_turrets) visit(p);
        }
    }
};
// [sec-dota] [U-692][U-693] the Dota-like map objects' places (cells): the Ancient Colossus's day and night pits (as written, not mirrored);
// Spirit Idols, Eyes of Wan Shi Tong, Watchtower Camps, Spirit Lotus Ponds and the old side shops also at the mirror point. (Spirit Gates:
// the map's spirit portals, MapDef::portal.) The map file: "<key> x y" lines (kDotaSpotKeys).
struct DotaSpots {
    std::vector<CellPt> roshan_pits, tormentors, watchers, outposts, lotus_pools, side_shops;
    bool operator==(const DotaSpots&) const = default;
};
inline constexpr const char* kDotaSpotKeys[] = {"roshan_pit", "tormentor", "watcher", "outpost", "lotus_pool", "side_shop"};
template <class D> [[nodiscard]] auto& dota_spot_list(D& d, int i) {  // (DotaSpots or const DotaSpots)
    decltype(&d.roshan_pits) l[] = {&d.roshan_pits, &d.tormentors, &d.watchers, &d.outposts, &d.lotus_pools, &d.side_shops};
    return *l[i];
}

// [U-518] any monster anywhere on a map (mirrored = also at the Earth side's mirror point)
struct MonsterSpot {
    CellPt cell;
    std::string_view monster;
    bool mirrored = true;
};

// [U-698] a unit line of a map / mode / the rules: unit.<name>.<key> <value> (mobs/unit_tweaks.hpp; in files with "key value" lines the
// name's spaces may be written as '_': unit.Melee_Minion.hp 120)
struct UnitLine {
    std::string name, key, value;
    bool operator==(const UnitLine&) const = default;
};
// [U-574][U-578] the rules a map sets for the match (the map maker edits them, a game version can change them per map)
enum class VisionShape : std::uint8_t { Eyes, Circle, Cone, Count };  // 210-degree eyes (the default), all around, a narrow 120-degree cone
inline constexpr std::uint8_t kSkyEclipse = 1, kSkyFullMoon = 2, kSkyComet = 4, kSkyAlignment = 8, kSkyAll = 15;  // sky events (bits)
inline constexpr int kMaxPlaces = 16;  // [U-638] swamps / volcanoes (and storms) a map may have
struct MapRules {
    bool classic_recall = false;     // [U-574] recall = an 8 s channel home (broken by damage or moving) instead of the travel companion
    std::uint8_t sky_events = kSkyAll;  // [U-578] which sky events happen
    bool day_night = true;           // [U-578] off = always day
    int day_seconds = 120;           // [U-578] real seconds of one day + night (all the sky runs at this speed; 120 = the normal game)
    int vision_pct = 100;            // [U-578] every sight range in %
    VisionShape vision_shape = VisionShape::Eyes;  // [U-578]
    ElevRules elevation;             // [U-696] the elevation system (core/elevation_rules.hpp): "elevation", "elevation_era"
    RuleValues values;               // [U-590] level 3 of the rule values (game_rules.hpp): "rule.<key>"
    AllowList allow;                 // [U-591] what the map allows / disallows (game_rules.hpp): "allow.<name>"
    bool skills_hit_structures = true;  // [U-614] off: skills do not hurt turrets, inhibitors, shrines (autoattacks still do)
    // [U-638] the map's swamps and volcanoes: how many of its places are used (0 = none), how big (radius in cells);
    // eruptions of the volcanoes and how often (on average, each); rain in the stormy places as a water source
    int swamps = kMaxPlaces, swamp_size = 20, volcanoes = kMaxPlaces, volcano_size = 24;  // (sizes for ×3 champions)
    bool eruptions = true;
    int eruption_every_s = 45;
    bool rain_water = true;
    int rune_power_s = 120, rune_bounty_s = 180, rune_wisdom_s = 420;  // [U-657] Dota-like runes: every this many seconds (0 = none)
    // [U-689][U-693] [sec-epic] the League-like objectives: "rule.epic_era" (an era of mobs/objectives.hpp; "" = the default) and the
    // "epic.<objective>.<key>" lines in their order (checked when read: lol_objectives.cpp check_epic_line)
    std::string epic_era;
    std::vector<std::pair<std::string, std::string>> epic;
    ModeRules mode;                  // [U-691][U-693] [sec-modes] the numbers and objects of the League mode blocks (match/modes.hpp)
    GameKeys keys;                   // [U-698] loadout.parts, champions, hud.stats, tooltip.stats, stats.system (match/pipeline.hpp)
    std::vector<UnitLine> units;     // [U-698] its minions' and monsters' numbers and behaviour (the version's unit lines go over them)
    std::vector<std::pair<std::string, std::string>> variants;  // [U-698] variant.<asset id> = 02, 01, base: the order of model variants (packs.hpp)
    bool operator==(const MapRules&) const = default;
};
// "classic_recall", "sky_events", "day_night", "day_seconds", "vision_pct", "vision_shape", "skills_hit_structures" [U-614],
// "swamps", "swamp_size", "volcanoes", "volcano_size", "eruptions", "eruption_every_s", "rain_water" [U-638],
// "rune_power_s", "rune_bounty_s", "rune_wisdom_s" [U-657],
// "elevation" (elemental / league / dota / smite), "elevation_era" (kUphillEras keys) [U-696],
// "rule.<key>" [U-590], "allow.<name>" [U-591], [sec-modes] the mode keys and "object …" lines (modes.hpp), [U-698] the game keys and
// unit lines (pipeline.hpp) ← text (the map file, version.txt, a mode preset, the server's rules, a patch). false = bad key / value
bool set_map_rule(MapRules& r, std::string_view key, std::string_view value);
[[nodiscard]] std::vector<std::pair<std::string, std::string>> map_rule_lines(const MapRules& r);  // the same, to write
struct MapOverride {  // [U-578] a game version's change for one map: map.<id>.<key> = value ([U-698] map id "*": every map)
    std::string map_id, key, value;
};
void set_map_overrides(std::vector<MapOverride> o);  // the active version's changes (they win over the map's own rules)
// [U-689] [sec-epic] the active version's "rule.epic_era" / "epic.<objective>.<key>" lines for every map (between the map's own and the
// version's per-map ones: lol_objectives.cpp epic())
void set_version_epic(std::vector<std::pair<std::string, std::string>> lines);
[[nodiscard]] const std::vector<std::pair<std::string, std::string>>& version_epic();
// [U-698] the current map's rules with every level applied in the pipeline's order (pipeline.hpp): the map, the version (every map,
// then this map), the mode preset, the server's rules, the active patches
[[nodiscard]] MapRules cur_rules();
[[nodiscard]] MapRules version_map_rules();          // [U-590] only the version's changes for the current map (on the defaults)
[[nodiscard]] std::vector<std::pair<std::string, std::string>> version_override_lines();  // [U-698] … as written (every map first)
// [U-696] the current map's elevation system (cached; the uphill era resolved: never UphillEra::DotaEra)
[[nodiscard]] ElevRules cur_elevation();
// [U-578] the sky of the current map at a match time (day / night, the day's length and the events as the map sets them)
[[nodiscard]] SkyState map_sky(std::int64_t ms);

struct MapDef {
    std::string_view id, name, desc;
    Grid (*make)() = nullptr;          // the terrain: built-in maps make it …
    std::shared_ptr<const std::vector<std::uint32_t>> cells;  // … [U-518] own maps carry it (kGridSize², row by row)
    int team_size = 5;                 // players per team (bots fill up to this)
    std::string_view pack;             // its resource pack folder
    CellPt base, fountain, nexus;
    CellPt pole = kNoCell, portal = kNoCell, spirit_island = kNoCell;
    std::vector<std::vector<CellPt>> lanes;  // waypoints Fire base → Earth base; minions walk them
    std::vector<LaneStructs> lane_structs;   // per lane (Fire side); t3 = kNoCell → no third turret
    std::vector<CellPt> nexus_turrets, camps, aggro_camps, buff_camps, dark_spirits;
    std::vector<EpicSpot> epics;             // one each (not mirrored)
    bool epic_islands = false;               // epics stand on sea islands with a ford (the elemental world)
    MinionWaves minions;
    std::uint16_t features = 0;  // [U-478] Feature bits this map switches on by default (all off unless set)
    std::vector<MonsterSpot> spots;  // [U-518]
    std::vector<std::pair<CellPt, std::string_view>> decor;  // [U-350] models that only stand there (also at the mirror point); the terrain under them is the map's
    bool turn_for_team = true;       // [U-532] the Earth side sees the map turned 180 degrees: each team has its base at the bottom
    bool exact_terrain = false;      // [U-518] the terrain is exactly as painted: no automatic clearings, ponds, fords
    // [U-562] stormy places (also at the mirror point): lightning strikes at a random place inside, at random times, from a random side
    std::vector<CellPt> storms;
    int storm_radius = 12;           // cells
    int storm_every_ms = 7'000;      // on average, per place
    std::vector<CellPt> swamps, volcanoes;  // [U-638] (also at the mirror point); how many are used, their size: rules
    // [U-657] Dota-like places (also at the mirror point): secret shops (their own items), rune spots (power: one of them gets each
    // power rune; bounty / wisdom: every spot)
    std::vector<CellPt> secret_shops, rune_power, rune_bounty, rune_wisdom;
    std::vector<CellPt> shrines;     // [fin-sections] Dota-like shrines (also at the mirror point: the other team's)
    std::vector<ObjSlotAt> objective_slots;  // [U-689] [sec-epic] the League-like objectives' places (not mirrored; objective <slot> <x> <y>)
    DotaSpots dota;                  // [sec-dota] [U-692] the Dota-like map objects
    MapRules rules;                  // [U-574][U-578]
    // [U-690][U-693] (sec-smite) the Smite section's places (used only while its Mech is allowed; mirrored = also at the mirror point):
    // camps / bosses / objectives by a camp id (smite::kCamps) or a monster name — while Mech::SmiteCamps / SmiteObjectives is on they
    // replace the map's own jungle (camps, buff camps, epics); pots and vases (Mech::BreakableProps; kind by smite::PropKind); ritual /
    // capture sites (moon phases, Domination-like); the base teleporters (Fire side, the mirror is Earth's)
    std::vector<MonsterSpot> smite_spots;
    std::vector<std::pair<CellPt, std::uint8_t>> props;
    std::vector<CellPt> smite_sites, teleporters;
    int ground_picture = 0;          // [U-326] the one picture for the whole map (pack file textures/map_picture.png): 0 = none, 1 … 99 = laid over the surfaces' textures, 100 = instead of them
    AwayStructures away;
};
// [U-638] the current map's swamps / volcanoes as its rules (with the version's changes) use them, mirror copies included
[[nodiscard]] const std::vector<MapPlace>& map_places(PlaceKind k);
[[nodiscard]] const MapPlace* place_at(PlaceKind k, int cx, int cy);  // the place this cell lies in (nullptr: none)
// [U-638] (x, y in game units) inside a stormy place whose rain is a water source (the map's rule)
[[nodiscard]] bool in_rain(std::int32_t x, std::int32_t y);

// [U-753] Reserved for local practice. Outside the public registry, including custom maps.
inline constexpr int kTutorialMap = 254;
[[nodiscard]] const MapDef& map_at(int index);
[[nodiscard]] std::span<const MapDef> maps();
[[nodiscard]] const MapDef& cur_map();
[[nodiscard]] Grid map_grid(const MapDef& m);   // [U-518] its terrain
void reset_maps();                              // [U-518] only the built-in maps
bool add_map(MapDef m);                         // an own map (the same id as a built-in one replaces that one)
void set_map(int index);                     // clamped; the server and every client set the same one
[[nodiscard]] int map_index(std::string_view id);  // −1 = unknown
[[nodiscard]] inline const std::vector<CellPt>& lane_path(int lane) { return cur_map().lanes[std::size_t(lane) % cur_map().lanes.size()]; }
[[nodiscard]] inline int lane_count() { return int(cur_map().lanes.size()); }

}  // namespace em
