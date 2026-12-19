#pragma once
// [U-71][U-76..U-79][U-137] Special skills (F / G), picked in champion select per element.
// Claude idea data (X-62, X-75, X-79..X-81). Add a row = a new special skill.
#include "game/champions/common.hpp"

namespace em::data {

// [U-71][U-76..U-79] Special skills. element = who may pick it (None = non-benders).
struct SpecialRow {
    Element element;
    SkillDef def;
    bool after_metal = false;  // [fin-bending] [U-76] only as the second pick after a metalbending special (or for a metalbender)
};
constexpr SpecialRow kSpecialRows[] = {
    // [U-754] One row per file. Keep the existing order when adding skills.
    // clang-format off
    // earth [U-76]
#include "specials/earth/seismic_sense.inc"
#include "specials/earth/stone_armour.inc"
#include "specials/earth/sandbending.inc"
#include "specials/earth/magma_bending.inc"
    // air [U-77]
#include "specials/air/updraft.inc"
#include "specials/air/wind_sense.inc"
#include "specials/air/sandbending_air.inc"
#include "specials/air/chi_blocking.inc"
    // water [U-78]
#include "specials/water/healing_water_self.inc"
#include "specials/water/bloodbending.inc"
#include "specials/water/self_freeze.inc"
#include "specials/water/water_spout.inc"
#include "specials/water/ice_path.inc"
#include "specials/water/iceberg.inc"
#include "specials/water/snow_squall.inc"
#include "specials/water/lantern.inc"
    // fire [U-79]
#include "specials/fire/fire_in_hand.inc"
#include "specials/fire/heat_draw.inc"
#include "specials/fire/sky_lantern.inc"
#include "specials/fire/heat_sense.inc"
#include "specials/fire/lightning_bending.inc"
#include "specials/fire/lightning_redirection.inc"
#include "specials/earth/earthshape.inc"
#include "specials/earth/lantern.inc"
#include "specials/air/sky_ascension_rare.inc"
#include "specials/air/lantern.inc"
    // non-benders
#include "specials/none/grapple_hook.inc"
#include "specials/none/lantern.inc"
#include "specials/none/smoke_pellet.inc"
    // [U-264] elemental magic stances for non-benders (Claude idea): 10 s of magic → sky events boost them too
#include "specials/none/ember_stance.inc"
#include "specials/none/tide_stance.inc"
#include "specials/none/stone_stance.inc"
#include "specials/none/gale_stance.inc"
    // [U-288] metalbending wall (earth; appended at the end so saved picks keep their numbers)
#include "specials/earth/metal_wall.inc"
    // [U-398] move water on the ground (appended at the end)
#include "specials/water/draw_stream.inc"
    // [U-402] mouse-controlled skills (appended at the end)
#include "specials/earth/drawn_wall.inc"
#include "specials/water/guided_stream.inc"
    // [U-513] mud: the one resource both water and earth benders can use
#include "specials/water/mud_sling.inc"
#include "specials/earth/mud_hurl.inc"
    // [U-50] under the ground, [U-49] an ice pillar
#include "specials/earth/burrow.inc"
#include "specials/earth/sinkhole.inc"
    // [U-566] from the video: both arms sweep, a wide wall of wind and dust pushes a whole line back
#include "specials/air/gale_wall.inc"
    // [U-561] from the video: the ground twists round like a millstone
#include "specials/earth/ground_twist.inc"
    // [U-556] from the video: glide on your own ice, a ring at the feet, crystals, a burst of foam
#include "specials/water/ice_surf.inc"
#include "specials/water/tide_ring.inc"
#include "specials/water/glacier_burst.inc"
#include "specials/water/foam_burst.inc"
#include "specials/water/ice_pillar.inc"
    // [U-524] arms of water, cables, pins
#include "specials/water/ice_grapple.inc"
#include "specials/water/water_arms.inc"
#include "specials/water/ice_pin.inc"
#include "specials/earth/metal_cable.inc"
#include "specials/earth/stone_pin.inc"
    // ---- [fin-bending] [U-76..U-79][U-247] (appended at the end: saved picks keep their numbers)
    // earth [U-76]: iron armour (metalbending first), a water-style and an air-style skill
#include "specials/earth/iron_armour.inc"
#include "specials/earth/earth_tide.inc"
#include "specials/earth/dust_sweep.inc"
    // air [U-77]: a fire-style skill and a sharper hearing
#include "specials/air/air_jab.inc"
#include "specials/air/keen_hearing.inc"
    // water [U-78]: an earth-style skill, nature bending, energy bending
#include "specials/water/ice_stomp.inc"
#include "specials/water/nature_bending.inc"
#include "specials/water/energy_bending.inc"
    // fire [U-79]: a water-style and an air-style skill
#include "specials/fire/flowing_flame.inc"
#include "specials/fire/flame_spin.inc"
    // air [U-247]: snow bending
#include "specials/air/snow_gust.inc"
    // [fin-world] [U-686] water drawn with the mouse at a changeable speed (up to a cap)
#include "specials/water/water_ribbon.inc"
    // clang-format on
};

}  // namespace em::data
