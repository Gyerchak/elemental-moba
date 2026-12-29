#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include "game/world.hpp"
#include "game/loadout/domination.hpp"
#include "game/mobs/monsters.hpp"

namespace em::growth {

inline MonsterSize monster_size(const Unit& u) {
    if (u.kind == UnitKind::Boss) return MonsterSize::Epic;
    if (u.kind == UnitKind::Monster && u.mob >= 0 && std::size_t(u.mob) < kMonsters.size())
        return kMonsters[std::size_t(u.mob)].size;
    return MonsterSize::Small;
}
constexpr bool active_beam(const Effect& e, std::uint32_t owner, std::int64_t now) {
    return e.dust.slot == Slot::Q && e.owner == owner && !e.dead && e.end_ms > now;
}
constexpr bool can_channel(const StatusSet& st) {
    return st.can_cast() && !st.has(StatusKind::Silence);
}
constexpr bool beam_owner(const Effect& e, const Unit* u) {
    return u && u->alive && u->skill[std::size_t(Slot::Q)] == e.def && can_channel(u->st);
}
inline bool channeling(const World& world, std::uint32_t owner) {
    return std::ranges::any_of(world.fx, [&](const Effect& e) { return active_beam(e, owner, world.now_ms); });
}
inline int flight_rank(const World& world, std::uint32_t owner) {
    for (const Effect& e : world.fx)
        if (e.dust.slot == Slot::W && e.owner == owner && !e.dead && e.end_ms > world.now_ms)
            return 1 + e.rank_steps;
    return 0;
}
// A borrowed beam still channels. Stack rewards stay with the native passive.
inline bool has_star_basics(const Unit& u) {
    return u.innate() == Innate::Stardust ||
           (u.possession_until && u.look_champ >= 0 && std::size_t(u.look_champ) < champions().size() &&
            champions()[std::size_t(u.look_champ)].p.innate == Innate::Stardust);
}

constexpr bool dust_skill(Slot s, SkillKind kind) {
    return ((s == Slot::Q || s == Slot::E) && kind == SkillKind::Field) ||
           (s == Slot::W && kind == SkillKind::Dash) || (s == Slot::R && kind == SkillKind::Burst);
}

// Scale the area, not the radius. The two coefficients differ slightly
// between the center and the rim. Keep hundredths until the square root.
constexpr int radius(int stacks, bool center = false) {
    const std::int64_t base = center ? 13'750 : 27'500;
    const std::int64_t step = center ? 846 : 1'693;
    return int(isqrt(base * base + step * step * stacks) / 100);
}
constexpr int flight_bonus(int stacks) { return stacks * 15 / 2; }

// HP and AP are stored in hundredths. 100 stacks add 3.1% maximum HP.
constexpr int burst(int rank_steps, int ap, int max_hp, int stacks) {
    return 60 + 10 * rank_steps + int(std::int64_t(ap) * 30 / 10'000)
           + int(std::int64_t(max_hp) * 31 * stacks / 10'000'000);
}
constexpr bool execute(int hp, int max_hp, int stacks, MonsterSize size = MonsterSize::Small) {
    // Estimated base and growth, measured in thousandths of one percent.
    return size != MonsterSize::Epic && hp > 0 &&
           std::int64_t(hp) * 100'000 < std::int64_t(max_hp) * (5'000 + 26 * stacks);
}
constexpr bool contact(Effect::DustField& field, std::uint32_t id, int tick_ms) {
    if (field.focus != id) {
        field.focus = id;
        field.contact_ms = 0;
    }
    if (!id) return false;
    field.contact_ms += tick_ms;
    if (field.contact_ms < 1'000) return false;
    field.contact_ms -= 1'000;
    return true;
}
constexpr int dust_gain(Slot slot, bool champion, bool dead, bool pulsed) {
    if (slot == Slot::R) return champion ? 5 : 0;
    if (slot == Slot::Q) return pulsed ? 1 : 0;
    if (slot == Slot::E) return int(champion && pulsed) + int(dead);
    return 0;
}

constexpr int scales(UnitKind kind, MinionType type, bool large, bool epic) {
    if (kind == UnitKind::Champion || kind == UnitKind::Boss) return 3;
    if (kind == UnitKind::Monster) return epic ? 3 : int(large);
    return int(kind == UnitKind::Minion && (type == MinionType::Siege || type == MinionType::Super));
}
constexpr int resistance(int stacks) { return 25 * stacks; }  // hundredths, estimated

constexpr int surf_pct(int level) { return level >= 16 ? 40 : level >= 11 ? 25 : level >= 6 ? 15 : 10; }
constexpr void sample(Unit::Surf& surf, std::int64_t now, bool near) {
    if (near != surf.near) {
        surf.near = near;
        surf.since = now;
    }
    const auto start = surf.since + (near ? 400 : 3'000);
    const int elapsed = int(std::clamp<std::int64_t>(now - std::max(surf.sampled, start), 0, 1'000));
    surf.charge_ms = std::clamp(surf.charge_ms + (near ? elapsed : -elapsed), 0, 1'000);
    surf.sampled = now;
}
constexpr bool near_terrain(const auto& grid, int x, int y) {
    // Measure to the nearest point of a blocking cell, including temporary walls.
    constexpr int reach = 150;
    const int cx = x / kCellUnits, cy = y / kCellUnits;
    if (!Grid::in_bounds(cx, cy)) return false;
    const int height = grid.at(cx, cy).effective_elevation();
    // A closed interval touching a grid line also touches the cell ending there.
    for (int j = (y - reach - 1) / kCellUnits; j <= (y + reach) / kCellUnits; ++j)
        for (int i = (x - reach - 1) / kCellUnits; i <= (x + reach) / kCellUnits; ++i) {
            if (!Grid::in_bounds(i, j)) continue;
            const auto c = grid.at(i, j);
            const int rise = c.effective_elevation() - height;
            if (c.temp_walkable() || (c.wall() == Wall::None && !c.tree_stands() && c.walk() != Walk::Blocked &&
                rise >= -1 && rise <= 1)) continue;
            const int px = std::clamp(x, i * kCellUnits, (i + 1) * kCellUnits);
            const int py = std::clamp(y, j * kCellUnits, (j + 1) * kCellUnits);
            if (dist2(x, y, px, py) <= reach * reach) return true;
        }
    return false;
}

struct Hop { int range, speed; };
constexpr Hop hop(int tier) {
    constexpr Hop tiers[] = {{240, 1'025}, {263, 1'100}, {280, 1'160}, {300, 1'160}};
    return tiers[std::clamp(tier, 0, 3)];
}
constexpr bool mobile(const StatusSet& st) {
    return st.can_move() && !st.driven() && !st.has(StatusKind::Polymorph) && !st.has(StatusKind::Hex) &&
           !st.has(StatusKind::Leash) && !st.has(StatusKind::Break);
}
// Only after a status lands and survives instant cleanse. A short disable
// may have expired by the next movement step or damage pulse.
constexpr void interrupt_effects(std::span<Effect> effects, Unit& u, std::int64_t now) {
    const bool beam = !can_channel(u.st);
    const bool hop = !mobile(u.st);
    if (!beam && !hop) return;
    // Pulls can clear the windup before applying their displacement status.
    if (hop && u.innate() == Innate::MartialPoise) {
        u.poise_until = 0;
        if (u.has_queued && u.queued.kind == CmdKind::Move) u.has_queued = false;
    }
    for (auto& e : effects) {
        if (e.owner != u.id || e.dead || e.end_ms <= now) continue;
        if ((beam && e.dust.slot == Slot::Q) ||
            (hop && e.dash && e.def && e.def->innate == Innate::MartialPoise))
            e.dead = true;
    }
}
inline bool can_hop(const World& world, const Unit& u) {
    return mobile(u.st) && !u.pulled && !u.carried_by && !world.grounded(u, kMoveDash);
}
constexpr bool poise_windup(const Unit& u) {
    return u.casting ? !u.cast.combo && u.cast.slot == std::uint8_t(Slot::Q)
                     : u.windup_end_ms && u.order.kind == OrderKind::Attack;
}
constexpr bool queued_move(const Unit& u) {
    return u.has_queued && u.queued.kind == CmdKind::Move;
}
constexpr bool release_direction(Unit& u, const Cmd& c, std::int64_t now) {
    if (c.kind != CmdKind::Stop || c.item != kMoveRelease || !queued_move(u) ||
        (!poise_windup(u) && u.poise_until <= now)) return false;
    // Keep the aim for this hop only. If the hit is cancelled or the jump
    // blocked, a released stick or key must never turn into a long walk.
    u.queued.item = kMoveRelease;
    return true;
}
constexpr void begin_poise_cast(Unit& u) {
    // A free cast nested inside Q resumes that same Q and its queued direction.
    if (!u.casting && queued_move(u)) u.has_queued = false;
}
inline bool poise_move(World& world, Unit& u, const Cmd& c) {
    if (!can_hop(world, u)) return false;
    // Keep the original attack/cast target. The order queue releases the move
    // only after the projectile leaves. A cancelled windup grants no dash.
    if (poise_windup(u)) {
        u.queued = c;
        u.has_queued = true;
        return true;
    }
    if (u.casting || u.poise_until <= world.now_ms || (u.ux() == c.x && u.uy() == c.y)) return false;
    u.poise_until = 0;
    u.has_queued = false;
    u.order = {};
    u.path.clear();
    u.waypoints.clear();
    const auto boots = u.items[kBootsSlot];
    const ItemDef* item = boots >= 0 ? &kItems[std::size_t(boots)] : nullptr;
    const auto leap = hop(!item ? 0 : item->evolution ? 3 : item->from[0].empty() ? 1 : 2);
    Effect e;
    e.owner = u.id;
    e.team = u.team;
    e.def = u.skill[std::size_t(Slot::P)];
    e.x = u.x;
    e.y = u.y;
    e.dash = e.pierce = true;
    const int dx = std::clamp(c.x, 0, kMapUnits - 1) * kSub - u.x;
    const int dy = std::clamp(c.y, 0, kMapUnits - 1) * kSub - u.y;
    e.dir = dir_of(dx, dy);
    const int speed = leap.speed * kSub / int(world.cfg.tick_hz);
    e.vx = e.dir.x * speed / kOne;
    e.vy = e.dir.y * speed / kOne;
    e.travel_left = leap.range * kSub;
    e.end_ms = world.now_ms + 1'000;
    domination::mobility(world, u);
    world.spawn_fx(e);
    return true;
}
}  // namespace em::growth
