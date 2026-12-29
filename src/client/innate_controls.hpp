#pragma once
#include "net/protocol.hpp"

namespace em::innate_controls {

constexpr bool virtual_trinket(const net::NetMe& me, int slot) {
    return slot == kSpecialSlot && me.items[kSpecialSlot] < 0 && me.innate_kind == std::uint8_t(Innate::Effigy);
}

// Spirits stay in the draw list for their effects. Both forms of a mimic can still be attacked.
constexpr bool pickable(const net::NetUnit& u) {
    return u.alive && u.pad_model != std::uint16_t(net::InnateMarker::Spirit);
}

constexpr bool enemy_mimic(const net::NetUnit& u, std::uint8_t team, bool spectator) {
    return !spectator && u.team != team && u.pad_model == std::uint16_t(net::InnateMarker::Mimic);
}

// A pinned loadout can outlive a change of selection. Forget only information about this unit.
constexpr void forget_inspection(std::uint32_t id, std::uint32_t& selected, net::NetUnit& last, std::uint32_t& loadout) {
    if (selected == id) selected = 0;
    if (last.id == id) last = {};
    if (loadout == id) loadout = 0;
}

} // namespace em::innate_controls
