#pragma once
#include "client/innate_controls.hpp"
#include "game/world.hpp"
#include "game/match/modes.hpp"
#include <string_view>
#include <cstdint>
#include <limits>
#include <span>

namespace em {

// Altars, healing pads and arena props have minion snapshots too.
// They are interacted with deliberately and must never win the nearest-enemy scan.
[[nodiscard]] inline bool map_marker(const net::NetUnit& u) {
    if (u.kind != std::uint8_t(UnitKind::Minion) || !u.name_id || u.name_id >= std::size(net::kMobNames)) return false;
    const std::string_view name = net::kMobNames[u.name_id];
    for (const auto* object : kObjUnitNames)
        if (object && name == object) return true;
    return name == "Eye of Wan Shi Tong" || name == "Watchtower Camp" || name == "Spirit Lotus Pond";
}

// Only use the latest visible snapshot. Check the same body edges as
// World::update_attack, then rank by distance to the player. A miss sends
// no command so movement, attack timers and queued orders remain intact.
[[nodiscard]] inline const net::NetUnit* kite_target(const net::NetUnit& me,
                                                    std::span<const net::NetUnit> units, int range) {
    if (!me.alive || me.hp <= 0 || range < 0) return nullptr;
    const auto shape = [](const net::NetUnit& u) {
        return place_body(body_by_index(u.body), u.x, u.y, {u.fx, u.fy}, u.walk, u.size_pct);
    };
    const auto self = shape(me);
    constexpr auto excluded = (1ULL << int(StatusKind::Stasis)) | (1ULL << int(StatusKind::Invulnerable));
    const net::NetUnit* best = nullptr;
    auto distance = std::numeric_limits<std::int64_t>::max();
    for (const auto& other : units) {
        if (!other.id || other.id == me.id || other.team == me.team || other.hp <= 0 ||
            !innate_controls::pickable(other) || map_marker(other) || (net::status_mask(other) & excluded)) continue;
        const auto d = dist2(me.x, me.y, other.x, other.y);
        if (d > distance || (d == distance && best && best->id < other.id)) continue;
        if (edge_gap(self, shape(other)) > range) continue;
        best = &other;
        distance = d;
    }
    return best;
}

}  // namespace em
