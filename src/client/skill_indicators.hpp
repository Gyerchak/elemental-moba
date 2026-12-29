#pragma once

#include "game/fx_script.hpp"

namespace em::indicators {

constexpr bool animated_surface(int option, bool pack) {
    return option == 3 || (!option && pack);
}

// World effects already own the spell picture and its collision outline.
// Stances and self effects still use a short cast cue at the champion.
constexpr bool world_picture(SkillKind kind) {
    switch (kind) {
        case SkillKind::Bolt: case SkillKind::Wave: case SkillKind::Burst:
        case SkillKind::Field: case SkillKind::Cone: case SkillKind::Dash:
        case SkillKind::Heal: case SkillKind::Boulder: case SkillKind::Lantern:
        case SkillKind::Tornado: return true;
        default: return false;
    }
}

inline bool landing_travel(const SkillDef* d, FxKind kind, int stage) {
    if (!d || kind != FxKind::Bolt || !d->dash_landing) return false;
    const auto* part = stage > 0 ? cast_stage_of(*d, std::size_t(stage - 1)) : nullptr;
    return (part ? part->kind : d->kind) == SkillKind::Dash;
}

static_assert(animated_surface(0, true) && !animated_surface(0, false) && animated_surface(3, false));
static_assert(!animated_surface(1, true) && !animated_surface(2, true));
static_assert(world_picture(SkillKind::Wave) && world_picture(SkillKind::Dash) &&
              !world_picture(SkillKind::Haste) && !world_picture(SkillKind::Shield));

} // namespace em::indicators
