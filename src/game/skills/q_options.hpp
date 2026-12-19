#pragma once
// [U-11][U-183] Q options: picked in champion select. They belong to the ELEMENT, not to one champion:
// every bender of that element may pick any of them (non-mages only those that scale with attack [U-110]).
// Claude idea data — add a row here = a new Q option for that element.
#include "game/champions/common.hpp"

namespace em::data {

struct QOptionRow {
    Element element;
    SkillDef def;
};

inline constexpr QOptionRow kQOptions[] = {
    // [U-754] One row per file. Keep the existing order when adding skills.
    // clang-format off
    // ---------------------------------------------------------------- water
#include "q_options/water/ice_shards.inc"
#include "q_options/water/ice_spear.inc"
#include "q_options/water/water_whip.inc"
#include "q_options/water/water_wave.inc"
    // ---------------------------------------------------------------- earth
#include "q_options/earth/metal_cable.inc"
#include "q_options/earth/iron_cleave.inc"
#include "q_options/earth/lava_glob.inc"
#include "q_options/earth/magma_spit.inc"
#include "q_options/earth/rock_throw.inc"
#include "q_options/earth/heavy_stone.inc"
    // ---------------------------------------------------------------- fire
#include "q_options/fire/fire_bolt.inc"
#include "q_options/fire/fire_whip.inc"
#include "q_options/fire/lightning_bolt.inc"
#include "q_options/fire/spark_volley.inc"
    // ---------------------------------------------------------------- air
#include "q_options/air/steam_burst.inc"
#include "q_options/air/mist_bolt.inc"
#include "q_options/air/air_blade.inc"
#include "q_options/air/air_gust.inc"
    // ---------------------------------------------------------------- non-benders
#include "q_options/none/chi_strike.inc"
#include "q_options/none/knife_throw.inc"
    // [U-270] third non-bender option (Claude idea)
#include "q_options/none/bolas_throw.inc"
    // [U-406] the three basic earthbending Qs: lift + throw (alone, weaker), raise a stone (for a later push — yours or
    // an ally's), push a lifted stone (team play, the strongest). A lifted stone is the smallest wall: it blocks walking.
#include "q_options/earth/lift_and_throw.inc"
#include "q_options/earth/raise_stone.inc"
#include "q_options/earth/stone_push.inc"
    // [U-437] structure-making Qs: a short stone wall and an earth pillar (earth), an ice block (water)
#include "q_options/earth/stone_wall.inc"
#include "q_options/earth/earth_pillar.inc"
#include "q_options/water/ice_block.inc"
    // clang-format on
};

}  // namespace em::data
