#include "client/innate_controls.hpp"

namespace {
using namespace em;
using namespace em::innate_controls;

static_assert([] {
    net::NetMe me{};
    me.items[kSpecialSlot] = -1;
    if (virtual_trinket(me, kSpecialSlot)) return false;
    me.innate_kind = std::uint8_t(Innate::Effigy);
    for (int i = 0; i < kItemSlots; ++i) {
        me.items[i] = -1;
        if (virtual_trinket(me, i) != (i == kSpecialSlot)) return false;
    }
    me.items[kSpecialSlot] = 0;
    return !virtual_trinket(me, kSpecialSlot);
}());

static_assert([] {
    net::NetUnit u{};
    if (pickable(u)) return false;
    u.alive = 1;
    u.hp = 100;
    for (const auto marker : {net::InnateMarker::Guard, net::InnateMarker::Mimic, net::InnateMarker::Grove,
                              net::InnateMarker::Ripe, net::InnateMarker::Spirit}) {
        u.pad_model = std::uint16_t(marker);
        if (pickable(u) != (marker != net::InnateMarker::Spirit)) return false;
    }
    u.pad_model = 2;  // A fountain spirit uses a different, ordinary model flag.
    return pickable(u);
}());

static_assert([] {
    net::NetUnit u{};
    u.team = 1;
    u.alive = 1;
    if (enemy_mimic(u, 0, false)) return false;
    u.pad_model = std::uint16_t(net::InnateMarker::Mimic);
    if (!pickable(u) || !enemy_mimic(u, 0, false) || enemy_mimic(u, 1, false) || enemy_mimic(u, 0, true)) return false;
    std::uint32_t selected = 42, pinned = 43;
    net::NetUnit last{};
    last.id = selected;
    last.hp = 123;
    forget_inspection(43, selected, last, pinned);
    if (pinned || selected != 42 || last.id != 42 || last.hp != 123) return false;
    pinned = 44;
    forget_inspection(42, selected, last, pinned);
    return !selected && !last.id && !last.hp && pinned == 44;
}());
} // namespace
