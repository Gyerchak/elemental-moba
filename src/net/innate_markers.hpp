#pragma once
#include "net/protocol.hpp"

namespace em::net {
// A caster can have marks on a target that is itself firing. Keep independent
// information in disjoint bits without replacing a ride or a summon indicator.
inline constexpr std::uint16_t kWeaponCast = 0x7100, kMarkRifle = 0x10, kMarkGravity = 0x20;
constexpr bool weapon_marker(std::uint16_t tag) { return (tag & 0xff00u) == kWeaponCast; }
constexpr bool owns_mark(std::uint16_t tag, std::uint16_t bit) { return weapon_marker(tag) && (tag & bit); }
constexpr int weapon_cast(std::uint16_t tag) { return weapon_marker(tag) ? int(tag & 7) - 1 : -1; }
constexpr std::uint16_t weapon_tags(std::uint16_t original, bool rifle, bool gravity) {
    if ((!rifle && !gravity) || (original && !weapon_marker(original))) return original;
    return std::uint16_t(kWeaponCast | original | (rifle ? kMarkRifle : 0) | (gravity ? kMarkGravity : 0));
}
static_assert(weapon_cast(weapon_tags(kWeaponCast | 4, true, true)) == 3);
static_assert(!owns_mark(1, kMarkRifle) && weapon_tags(1, true, false) == 1);
static_assert(weapon_cast(weapon_tags(0, true, true)) == -1);
static_assert(owns_mark(weapon_tags(0, false, true), kMarkGravity));
} // namespace em::net
