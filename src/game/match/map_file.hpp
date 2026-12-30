#pragma once
// [U-518] Own maps: custom_maps/<id>.emap = one file with everything a map is: the settings as text lines, then every cell of
// the terrain (run-length coded). The map maker (em_map_maker) writes them, the game and servers read them; a server sends its
// maps to everyone who joins. A file with the id of a built-in map replaces that map; removing the file brings the original back.
#include <bitset>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/match/maps.hpp"

namespace em {

// [U-718] Only documents need to distinguish a written default from an inherited number.
// The running game keeps its regular MapRules and the same order of overrides.
struct MapRuleDoc : MapRules {
    std::bitset<std::size_t(MK::Count)> explicit_defaults{};
    bool read_rule(std::string_view key, std::string_view value);
    [[nodiscard]] bool has_number(std::size_t k) const { return explicit_defaults[k] || mode.v[k] != kModeKeys[k].def; }
    void set_number(std::size_t k, std::optional<int> value) {
        mode.v[k] = value.value_or(kModeKeys[k].def);
        explicit_defaults[k] = value && *value == kModeKeys[k].def;
    }
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> lines() const;
};

struct MapDoc {
    std::string id = "new_map", name = "New map", desc, pack;
    int team_size = 5;
    CellPt base{40, 471}, fountain{18, 493}, nexus{46, 465}, pole = kNoCell, portal = kNoCell, spirit_island = kNoCell;
    std::vector<std::vector<CellPt>> lanes;
    std::vector<LaneStructs> lane_structs;
    std::vector<CellPt> nexus_turrets, camps, aggro_camps, buff_camps, dark_spirits;
    std::vector<std::pair<CellPt, std::string>> epics;
    struct Spot {
        CellPt cell;
        std::string monster;
        bool mirrored = true;
    };
    std::vector<Spot> spots;
    // [U-718][U-775] Keep all placements when making a copy of a built-in map.
    static constexpr std::size_t kPlacementLimit = 64;
    static constexpr std::string_view kTempleModel = "air_temple";
    std::vector<std::pair<CellPt, std::string>> decor;
    std::vector<Spot> smite_spots;
    std::vector<std::pair<CellPt, std::uint8_t>> props;
    std::vector<CellPt> smite_sites, teleporters;
    bool epic_islands = false, exact_terrain = true, turn_for_team = true;
    std::vector<CellPt> storms;  // [U-562]
    std::vector<CellPt> secret_shops, rune_power, rune_bounty, rune_wisdom;  // [U-657]
    std::vector<CellPt> shrines;  // [fin-sections] Dota-like shrines
    std::vector<ObjSlotAt> objective_slots;  // [U-689] [sec-epic] the League-like objectives' places
    DotaSpots dota;               // [sec-dota] [U-692]
    int storm_radius = 12, storm_every_ms = 7'000;
    std::vector<CellPt> swamps, volcanoes;  // [U-638]
    MapRuleDoc rules;  // [U-574][U-578]
    MinionWaves minions;
    std::uint16_t features = 0;
    int ground_picture = 0;  // [U-326] how much of the map's one picture (textures/map_picture.png in its pack) covers the ground: 0 = none … 100 = instead of the surfaces' textures
    std::vector<std::string> extra;    // [U-718] lines of the file that no key above reads (a newer game's, a typo): kept as they were
    std::vector<std::uint32_t> cells;  // kGridSize², row by row
    AwayStructures away;  // Optional absolute away_nexus, away_nexus_turret and away_structs placements.
};

[[nodiscard]] MapDoc doc_of(const MapDef& m);                                // a map of the game as an editable document
[[nodiscard]] std::string doc_to_blob(const MapDoc& d);                      // the file's bytes
[[nodiscard]] std::string doc_from_blob(std::string_view blob, MapDoc& out);  // "" = fine, else why not
[[nodiscard]] std::string map_id_of(std::string_view name);                  // "My Map!" → "my_map"

void load_custom_maps();                                                     // custom_maps/*.emap (sorted)
void set_custom_maps(const std::vector<std::string>& blobs);                 // a server's maps, in the server's order
[[nodiscard]] const std::vector<std::string>& custom_map_blobs();            // what is loaded (sent to players who join)
[[nodiscard]] bool is_builtin_map_id(std::string_view id);

}  // namespace em
