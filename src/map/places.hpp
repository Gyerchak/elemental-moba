#pragma once
// [U-638] Swamps and volcanoes: places of a map (an object placed on the Fire side, the Earth side gets its mirror). Their
// terrain is stamped onto the map at the start of every match (built-in and own maps alike), so a place can be moved,
// resized or turned off by the map's rules without repainting. The same cells on every machine.
#include <cstdint>

#include "core/grid.hpp"
#include "game/match/layout.hpp"

namespace em {

enum class PlaceKind : std::uint8_t { Swamp, Volcano };
// one copy of a place: its centre as placed (Fire side), its radius in cells; mirror = the Earth side's copy
struct MapPlace {
    CellPt at;
    int radius = 16;
    bool mirror = false;
    PlaceKind kind = PlaceKind::Swamp;
};

// how deep a cell lies inside the place: < 1 inside (0 = the middle); the edge wobbles a little
[[nodiscard]] double place_depth(const MapPlace& p, int x, int y);
// the parts of a volcano by depth: the crater of lava, the mountain (not walkable), then the slopes of cooled black rock
// with lava streams and pools (they burn) out to the edge
inline constexpr double kCraterDepth = 0.15, kMountainDepth = 0.42;
inline constexpr int kLavaStreams = 3;
[[nodiscard]] double lava_stream_angle(const MapPlace& p, int k);  // radians, where stream k runs down (as seen on the map)
void stamp_place(Grid& g, const MapPlace& p);

}  // namespace em
