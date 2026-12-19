#pragma once
// [X-09] Grid A* (8 directions, no corner cutting) with string pulling. Walls appear at runtime
// → callers re-path when blocked [U-24][U-45].
#include <cstdint>
#include <utility>
#include <vector>

#include "core/grid.hpp"

namespace em {

using PathCells = std::vector<std::pair<std::int16_t, std::int16_t>>;

// Returns false when no path (then `out` holds the best partial path towards the goal).
// [X-94] `clearance` (optional): a cell is usable only if clearance > k → the whole body fits.
// [U-394] body_r (units, > 0): a cell one short of the clearance (= k) is still usable when the body circle fits there
// exactly — at the cell centre or half a cell aside (a pass 2 cells wide is crossable by a body < 64 wide); +50 % cost.
// [U-651] dry = true: no step from dry ground into water (shallow or deep: minions keep out of it); from water out of it is fine
// [U-758] On a blocked retry, prefer a step away from the obstruction while leaving narrow exits available.
bool find_path(const Grid& g, int sx, int sy, int tx, int ty, PathCells& out, int max_nodes = 60'000,
               const std::uint8_t* clearance = nullptr, int k = 0, int* expanded_out = nullptr, int body_r = 0, bool dry = false, bool retry = false);

// Straight walk possible between two cells? (every step passes Grid::can_step and the clearance)
[[nodiscard]] bool line_walkable(const Grid& g, int x0, int y0, int x1, int y1, const std::uint8_t* clearance = nullptr,
                                 int k = 0, bool dry = false);
[[nodiscard]] constexpr bool is_water(Surface s) { return s == Surface::Water || s == Surface::DeepWater; }  // [U-651]

}  // namespace em
