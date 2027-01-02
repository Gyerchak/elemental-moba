#pragma once
#include "game/world.hpp"

namespace em::canister {
// A passive one-use immobilization guard with a recoverable ground drop.
// Timed debuff immunity and ordinary on-cast pickups stay independent.
inline bool equipped(const SkillDef* p) {
    return p && p->kind == SkillKind::Passive && p->self_cc == StatusKind::DebuffImmune &&
           !p->self_cc_ms && p->drop_ms > 0;
}

// Additional maximum-health regeneration per five seconds in basis points.
// The supplied spell changes its increment at levels 7, 13 and 16.
constexpr int regen_bp(int level) {
    return 40 + 5 * std::clamp(level - 1, 0, 5) + 10 * std::clamp(level - 6, 0, 6) +
           15 * std::clamp(level - 12, 0, 3) + 20 * std::clamp(level - 15, 0, 3);
}
static_assert(regen_bp(1) == 40 && regen_bp(7) == 75 && regen_bp(13) == 140 && regen_bp(18) == 230);

inline bool immobilizes(StatusKind k) {
    if (cc_group(k) & (kCcDriven | kCcHard)) return true;
    return k == StatusKind::Root || k == StatusKind::PlantRoot || k == StatusKind::IceRoot ||
           k == StatusKind::EarthRoot || k == StatusKind::MetalRoot;
}

inline bool intercept(World& world, Unit& dst, std::uint32_t source, std::uint16_t group) {
    const auto* p = dst.kind == UnitKind::Champion ? dst.skill[0] : nullptr;
    if (!equipped(p) || !(p->cc_groups & group) || dst.st.has(StatusKind::Break) ||
        dst.ab[0].cd_end_ms > world.now_ms || !source || source == dst.id) return false;
    const auto* enemy = world.find(source);
    if (!enemy || enemy->team == dst.team) return false;

    dst.hp -= health_payment(*p, 1, dst.hp, dst.stats.health.total(), dst.stats.attack.total());
    // Five reductions at levels 3, 6, 9, 12 and 15. Use the passive's own
    // ability clock so returning the dropped object can refund it normally.
    const int steps = std::min(5, dst.level / std::max<int>(1, p->rank_step));
    dst.ab[0].cd_end_ms = world.now_ms + std::max(0, p->cd_ms + steps * p->cd_rank);
    dst.extra_cue_ms[0] = world.now_ms;
    // A hit can apply its airborne status before its displacement.
    dst.st.add(StatusKind::DebuffImmune, world.now_ms + 1, kCcDisplace, dst.id);
    if (allows(Mech::GroundDrops)) {
        const auto away = dir_of(std::int64_t(dst.x) - enemy->x, std::int64_t(dst.y) - enemy->y);
        world.drop_thing(*p, dst.team, dst.id, dst.x, dst.y, away, p->sub, dst.stats);
    }
    return true;
}
}  // namespace em::canister
