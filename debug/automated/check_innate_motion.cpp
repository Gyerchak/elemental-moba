#include "game/mechanics/growth.hpp"

namespace {
using namespace em;
namespace g = em::growth;

static_assert([] {
    SkillDef bolt;
    bolt.targeted = true;
    Effect shot;
    shot.def = &bolt;
    shot.target = shot.hit[0] = 51;
    shot.nhit = 1;
    shot.dead = true;
    bolt.bounce = 2;
    shot.travel_left = 100;
    if (!shot.can_bounce()) return false;
    shot.begin_bounce(77, 600, 100);
    if (shot.dead || shot.target != 77 || shot.jumps != 1 || shot.hit[0] != 51 || shot.nhit != 1 ||
        shot.travel_left <= 720 * kSub || shot.can_bounce()) return false;
    shot.dead = true;  // A barrier stopped this leg without a new hit.
    if (shot.can_bounce()) return false;
    shot.lost_bounce_target = true;  // Compare death of the next target mid-flight.
    if (!shot.can_bounce()) return false;
    shot.begin_bounce(85, 300, 240);
    if (shot.target != 85 || shot.jumps != 1 || shot.end_ms != 5'100 || shot.can_bounce()) return false;
    shot.hit[shot.nhit++] = 85;
    if (!shot.can_bounce()) return false;
    shot.begin_bounce(91, 200, 320);
    shot.hit[shot.nhit++] = 91;
    if (shot.target != 91 || shot.jumps != 2 || shot.can_bounce()) return false;
    Effect free;
    free.def = &bolt;
    free.begin_bounce(123, 350, 100);
    return !free.target && free.travel_left == 470 * kSub;
}());

static_assert([] {
    Unit owner;
    SkillDef passive;
    passive.innate = Innate::MartialPoise;
    owner.skill[std::size_t(Slot::P)] = &passive;
    owner.order.kind = OrderKind::Attack;
    owner.windup_end_ms = 250;
    owner.has_queued = true;
    owner.queued = {.kind = CmdKind::Move, .x = 300};
    if (!g::release_direction(owner, walk_release(true), 10)) return false;
    owner.st.add(StatusKind::Charm, 55, 0, 7);
    g::interrupt_effects({}, owner, 15);
    owner.st.expire(55);
    if (!g::mobile(owner.st) || owner.has_queued || owner.poise_until) return false;
    owner.has_queued = true;
    owner.windup_end_ms = 0;
    owner.order = {};
    owner.st.add(StatusKind::Airborne, 150, 0, 7);
    g::interrupt_effects({}, owner, 75);
    return !owner.has_queued;
}());

// The owner has a borrowed Q. No native passive is needed to interrupt it.
static_assert([] {
    Unit owner;
    owner.id = 65'537;
    owner.possession_until = 5'000;
    owner.stats.tenacity = 8'000;
    SkillDef q;
    owner.skill[std::size_t(Slot::Q)] = &q;
    Effect beam;
    beam.def = &q;
    beam.owner = owner.id;
    beam.kind = FxKind::Field;
    beam.dust.slot = Slot::Q;
    beam.next_tick_ms = 125;
    beam.end_ms = 3'250;
    if (!g::beam_owner(beam, &owner) || g::beam_owner(beam, nullptr)) return false;
    owner.alive = false;
    if (g::beam_owner(beam, &owner)) return false;
    owner.alive = true;
    owner.skill[std::size_t(Slot::Q)] = nullptr;
    if (g::beam_owner(beam, &owner)) return false;
    owner.skill[std::size_t(Slot::Q)] = &q;
    Effect fx[]{beam, beam, beam, beam};
    fx[1].owner = 1;
    fx[2].dust.slot = Slot::E;
    fx[3].dust.slot = Slot::W;
    if (!owner.st.apply(StatusKind::Stun, 20, 250, 0, 1, Stats{}, owner.stats)) return false;
    g::interrupt_effects(fx, owner, 20);
    owner.st.expire(70);
    return g::can_channel(owner.st) && fx[0].dead && !fx[1].dead && !fx[2].dead && !fx[3].dead &&
           !g::active_beam(fx[0], owner.id, 125);
}());

static_assert([] {
    Unit u;
    SkillDef passive;
    passive.innate = Innate::MartialPoise;
    for (auto k : {StatusKind::Root, StatusKind::Polymorph, StatusKind::Silence, StatusKind::Slow, StatusKind::Charm}) {
        Effect fx[3];
        for (auto& e : fx) e.end_ms = 100;
        fx[0].dust.slot = Slot::Q;
        fx[1].dash = fx[2].dash = true;
        fx[1].def = &passive;
        u.st.add(k, 2, 0, 1);
        g::interrupt_effects(fx, u, 1);
        u.st.expire(2);
        const bool both = k == StatusKind::Polymorph || k == StatusKind::Charm;
        if (fx[0].dead != (both || k == StatusKind::Silence) ||
            fx[1].dead != (both || k == StatusKind::Root) || fx[2].dead) return false;
    }
    // Status state after instant cleanse and after immunity rejects a stun.
    u.st.add(StatusKind::Stun, 200, 0, 1);
    u.st.remove(StatusKind::Stun);
    if (!g::can_channel(u.st) || !g::mobile(u.st)) return false;
    u.st.add(StatusKind::DebuffImmune, 200, kCcHard, 1);
    return u.st.immune_to(cc_group(StatusKind::Stun)) && g::can_channel(u.st) && g::mobile(u.st);
}());

static_assert([] {
    Unit u;
    u.order.kind = OrderKind::Attack;
    u.windup_end_ms = 200;
    u.queued = {.kind = CmdKind::Move, .item = kMoveStraight | kMoveAfterSwing, .x = 420, .y = 120};
    u.has_queued = true;
    if (!g::poise_windup(u) || g::release_direction(u, Cmd{}, 20) ||
        g::release_direction(u, walk_release(false), 20)) return false;
    if (!g::release_direction(u, walk_release(true), 20) || u.queued.item != kMoveRelease ||
        u.queued.x != 420 || u.queued.y != 120) return false;
    g::begin_poise_cast(u);
    u.windup_end_ms = 0;
    u.casting = true;
    u.cast.slot = std::uint8_t(Slot::Q);
    if (g::queued_move(u) || !g::poise_windup(u)) return false;
    u.queued = {.kind = CmdKind::Move, .x = 50, .y = 320};
    u.has_queued = true;
    if (!g::release_direction(u, walk_release(true), 30) || u.queued.x != 50 || u.queued.y != 320) return false;
    u.casting = false;
    if (g::release_direction(u, walk_release(true), 31)) return false;
    u.poise_until = 100;
    if (!g::release_direction(u, walk_release(true), 99)) return false;
    u.queued.kind = CmdKind::Cast;
    g::begin_poise_cast(u);
    return u.has_queued && !g::queued_move(u);
}());

struct OneWall {
    int col, row;
    int rise = 0;
    constexpr Cell at(int i, int j) const {
        Cell c;
        if (i == col && j == row) {
            if (rise) c.set_elevation(rise);
            else c.set_wall(Wall::Stone);
        }
        return c;
    }
};
static_assert([] {
    for (int d : {149, 150, 151}) {
        const bool near = d <= 150;
        if (g::near_terrain(OneWall{9, 10}, 320 + d, 336) != near ||
            g::near_terrain(OneWall{10, 10}, 320 - d, 336) != near ||
            g::near_terrain(OneWall{10, 9}, 336, 320 + d) != near ||
            g::near_terrain(OneWall{10, 10}, 336, 320 - d) != near) return false;
    }
    for (int rise : {-2, -1, 1, 2})
        if (g::near_terrain(OneWall{9, 10, rise}, 470, 336) != (rise == -2 || rise == 2)) return false;
    return g::near_terrain(OneWall{9, 9}, 410, 440) && !g::near_terrain(OneWall{9, 9}, 411, 440);
}());
}  // namespace
