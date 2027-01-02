#pragma once
#include "core/items.hpp"

namespace em::gear {
// The item table already has an action name (skill). Data actives use it
// for extra behavior, while retaining the usual inventory and cooldown path.
inline bool links_ally(const ItemDef& d) {
    return d.active == ItemActive::Use && (d.skill == "Pledge" || d.skill == "Promise");
}
inline bool nemesis(const ItemDef& d) {
    return d.active == ItemActive::Use && d.skill == "Vendetta";
}
inline bool stores_state(const ItemDef& d) {
    return links_ally(d) || nemesis(d) || (d.active == ItemActive::Use &&
        (d.skill == "Soul Anchor" || d.skill == "Mana Made Real" ||
         d.skill == "Ultra Hydra" || d.skill == "Sandswipe"));
}
}  // namespace em::gear
