#pragma once
#include "game/world.hpp"

namespace em::possession {

// R uses its normal definition but has a temporary rank and cooldown too.
constexpr bool temporary_key(std::uint8_t slot) {
    return slot >= std::uint8_t(Slot::Q) && slot <= std::uint8_t(Slot::R);
}

// Called after returning borrowed definitions, on every way out of a body.
// Neither a pending cast nor a delayed command may bind to the restored keys.
constexpr void restore_keys(Unit& u) {
    if (u.casting && temporary_key(u.cast.slot)) {
        u.casting = false;
        u.cast_end_ms = 0;
        u.cast = {};
    }
    if (!u.casting) u.charge_from_ms = 0;
    if (u.order.kind == OrderKind::Cast && temporary_key(u.order.slot)) u.order = {};
    if (u.has_queued && u.queued.kind == CmdKind::Cast && temporary_key(u.queued.slot)) u.has_queued = false;
    for (std::size_t i = 0; i < u.saved_keys.size(); ++i)
        u.ab[std::size_t(Slot::Q) + i] = u.saved_keys[i];
    u.saved_keys = {};
}

}  // namespace em::possession
