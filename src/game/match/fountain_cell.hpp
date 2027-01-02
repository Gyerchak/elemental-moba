#pragma once

#include "game/match/maps.hpp"

namespace em {

// The second fountain can be placed independently, just like its Nexus.
// Read the map itself so shop placement works before World::mode_setup.
[[nodiscard]] inline CellPt away_fountain(const MapDef& map) {
    if (map.id == "local_river")
        for (const ModeObject& object : map.rules.mode.objects)
            if (object.kind == ModeObjKind::Spawn && object.name == "2") return object.cell;
    return mirror(map.fountain);
}

}  // namespace em
