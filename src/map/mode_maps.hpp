#pragma once
// [U-691][U-693] [sec-modes] the maps of the League mode presets (map/mode_maps.cpp; their MapDefs: game/match/maps.cpp)
#include "core/grid.hpp"

namespace em {

[[nodiscard]] Grid make_first_pass();  // [U-753] tutorial

[[nodiscard]] Grid make_seal_ring();      // Dominion-like: a ring of five Spirit Seals
[[nodiscard]] Grid make_howling_gorge();  // ARAM-like: one frozen lane
[[nodiscard]] Grid make_ember_pit();      // Arena-like: four pits, eight team platforms
[[nodiscard]] Grid make_crescent_hollow();  // [U-699] the 3 v 3 two-lane map of the Hollow Altars preset

}  // namespace em
