// [avl-b2] [U-719] The Avatar Legends engine work: core mechanics (everywhere) a champion maker sets as SkillDef data.
//   E1 spirit projection (project_ms): the body stays where I stood and can be hit, the spirit walks free and sees far
//   E2 bending loss (bend_loss_ms, restore_bending): one key loses its bending for long; an ally Avatar gives it back
//   E3 puppet control (puppet): a bloodbender walks its puppets, makes them strike, and (recast) makes them cast at their own team
//   E7 giant forms (giant + size_bonus): the big body in every hitbox system, over units and through trees (the camera: client)
// Hooks live where the old code is: casting.cpp (cast, recast), world.cpp (orders, can_cast_now), combat.cpp (damage, crowd
// control on a left body), movement.cpp (a puppet's step), collision.cpp (a giant's layers), companions.cpp (the body stands).
#include <algorithm>
#include <format>
#include <limits>
#include <utility>
#include <vector>
#include "game/world.hpp"

#include "game/mechanics/item_actives.hpp"

namespace em {

namespace {
constexpr std::int64_t kForever = std::numeric_limits<std::int64_t>::max() / 4;
constexpr std::int32_t kSpiritSight = 2'400;  // E1 how far a projected spirit sees (project_sight 0)
constexpr std::int32_t kPuppetWalkPct = 75;   // E3 a puppet walks at this % of its own speed
constexpr std::int32_t kRestoreReach = 400;   // E2 an Avatar gives bending back to the allies this near (or its radius)
}  // namespace

// every tick (step_kit): a projection that ran out, a giant form that ended, a lost key whose time is over
void World::legends_step() {
    for (Unit& u : units) {
        if (u.project_until && (now_ms >= u.project_until || !u.alive)) end_projection(u, false);
        if (u.giant && u.tmp_size_until <= now_ms) u.giant = false;
        if (u.own_comet_until && u.own_comet_until <= now_ms) u.own_comet_until = 0, u.own_comet_pct = 0, recompute_stats(u);  // [avl-b4] E9
        if (u.bending_lost && u.stolen_until <= now_ms) u.bending_lost = false;
        if (u.ride_on) passenger_step(u);  // [avl-b6] [U-719] E5 on its carrier (after the moves of this tick)
        if (const SkillDef* p = u.kind == UnitKind::Champion ? u.skill[std::size_t(Slot::P)] : nullptr; p && p->momentum_ms > 0)  // [avl-b6]
            momentum_step(u, *p);
        if ((u.pup_on || u.pup_x >= 0) && !puppet_of(u)) {  // E3 the hold is over: its own will again (no more strikes at its allies)
            if (const Unit* t = u.order.kind == OrderKind::Attack ? find(u.order.target) : nullptr; t && t->team == u.team) u.order = {};
            u.pup_on = 0, u.pup_x = u.pup_y = -1;
        }
    }
}

// what a cast starts (cast_skill, before its kind acts)
void World::legends_cast(Unit& u, const SkillDef& d, std::int32_t px, std::int32_t py, std::int32_t dur_ms) {
    if (d.project_ms > 0 && !u.project_until) start_projection(u, d, std::int32_t(std::int64_t(d.project_ms) * resolved(u, Slot(slot_of(u, &d))).dur_pct / 100));
    if (d.restore_bending) restore_bending_near(u, px, py, std::max(kRestoreReach, d.radius));
    if (d.giant && d.size_bonus > 0) {  // E7 the size of the form: for its time (a Transform's own time; else the skill's)
        u.tmp_size = d.size_bonus, u.tmp_size_until = now_ms + std::max(dur_ms, 500);
        u.giant = true;
        recompute_stats(u);
    }
    // [avl-b4] [U-719] batch 4: my own comet, storing the damage I take, quenching enemy skills
    if (d.comet > 0) u.own_comet_until = now_ms + std::max(dur_ms, 500), u.own_comet_pct = d.comet, recompute_stats(u);
    if (d.absorb_pct > 0) u.absorb_until = now_ms + std::max(dur_ms, 500), u.absorbed = 0;
    if (d.quench) quench_at(u, px, py, std::int32_t(resolved(u, Slot(slot_of(u, &d))).radius));
    // [avl-b6] [U-719] E5: a passenger's own dash, blink or flight takes it off first; a carrier takes its passengers along
    if (u.ride_on && (d.kind == SkillKind::Dash || d.kind == SkillKind::Blink || d.kind == SkillKind::Flight)) get_off(u);
    if (d.passengers > 0) {
        std::int32_t ms = dur_ms;
        if (d.kind == SkillKind::Dash) {  // (its way: range / speed)
            const ResolvedAbility r = resolved(u, Slot(slot_of(u, &d)));
            ms = std::int32_t(r.range * 1'000 / std::max<std::int64_t>(1, r.speed)) + 100;
        }
        board_passengers(u, d, std::max(ms, 500));
    }
}

// an order of mine that these mechanics take (World::command): true = it is done
bool World::legends_command(Unit& u, const Cmd& c) {
    const bool walk = c.kind == CmdKind::Move || c.kind == CmdKind::AttackMove;
    if (u.project_until > now_ms && (c.kind == CmdKind::Attack || c.kind == CmdKind::AttackWall)) {  // E1 a spirit does not fight
        refuse(u, "your spirit cannot fight: recast to wake up");
        return true;
    }
    if (u.ride_on) {  // [avl-b6] [U-719] E5 a passenger: on the ground a move steps off; in the air it waits; it attacks only if allowed
        const Unit* by = find(u.ride_on);
        if (walk && by && !elevated(*by)) get_off(u);
        else if (walk || c.kind == CmdKind::Recall) return refuse(u, "you ride in the air: wait to land"), true;
        else if ((c.kind == CmdKind::Attack || c.kind == CmdKind::AttackWall) && u.ride_cast < 2) return refuse(u, "a passenger cannot attack"), true;
    }
    if (!walk && c.kind != CmdKind::Attack && c.kind != CmdKind::Stop) return false;
    // E3 my puppets: my move clicks walk them (spread round the point), my attack clicks set their target; I stand and bend
    int i = 0;
    for (Unit& p : units) {
        if (!p.alive || puppet_of(p) != u.id) continue;
        if (c.kind == CmdKind::Stop) p.pup_x = p.pup_y = -1, p.pup_on = 0;
        else if (c.kind == CmdKind::Attack && c.target != p.id && find(c.target)) p.pup_on = c.target, p.pup_x = p.pup_y = -1;
        else if (walk) {
            const Dir off = kDirs[std::size_t((i * 21) & 63)];
            p.pup_x = std::clamp(c.x + (i ? off.x * 90 / kOne : 0), 0, kMapUnits - 1), p.pup_y = std::clamp(c.y + (i ? off.y * 90 / kOne : 0), 0, kMapUnits - 1);
            p.pup_on = 0;
        }
        ++i;
    }
    if (i > 0) u.order = {}, u.path.clear(), u.waypoints.clear();
    return i > 0;
}

// ---------------------------------------------------------------- E1 spirit projection
void World::start_projection(Unit& u, const SkillDef& d, std::int32_t ms) {
    ms = std::max(ms, 500);
    Unit m;  // the body left behind: a still copy of me (enemies see a champion sitting there)
    m.kind = UnitKind::Minion, m.team = u.team, m.mtype = MinionType::Melee;
    m.master = u.id, m.clone = true, m.spirit_body = true, m.expire_ms = now_ms + ms + 1'000;
    m.champ = u.champ, m.body = u.body, m.name = u.name, m.level = u.level, m.collision_pct = u.collision_pct;  // ([U-761])
    m.attack_range = u.attack_range, m.as100 = u.as100, m.stats.range = u.stats.range;
    m.stats.health.base = u.stats.health.total(), m.stats.defence.base = u.stats.defence.total();
    m.hp = u.hp, m.sight = 600, m.bounty = 0, m.auto_attack = false;
    m.x = u.x, m.y = u.y, m.home_x = u.x, m.home_y = u.y, m.face = u.face;
    m.st.add(StatusKind::Channel, m.expire_ms, 0, u.id);  // (it sits in its channelling pose)
    units_pending_.push_back(std::move(m));
    u.project_until = now_ms + ms, u.project_def = &d;
    u.project_sight = u.sight, u.sight = std::max<std::int32_t>(u.sight, d.project_sight > 0 ? d.project_sight : kSpiritSight);
    u.untargetable_until = std::max(u.untargetable_until, u.project_until);
    u.phase_until = u.project_until, u.phase_layers = kCollTerrain | kCollTree | kCollWall | kCollUnit;
    u.st.add(StatusKind::Unsensed, u.project_until, 0, u.id);  // (no sense finds a spirit)
    u.windup_end_ms = 0, u.casting = false;
}

// the spirit wakes in its body (time up, the recast, the body hit: then it is stunned a moment)
void World::end_projection(Unit& u, bool hit) {
    if (!u.project_until) return;
    const bool ran = u.project_until > now_ms;
    Unit* body = nullptr;
    for (Unit& b : units)
        if (b.spirit_body && b.master == u.id && b.alive) body = &b;
    if (body) {
        if (u.alive) u.x = body->x, u.y = body->y, u.face = body->face;
        body->alive = false, body->hp = 0, body->respawn_ms = now_ms;  // (gone at once, no reward)
    }
    u.project_until = 0, u.project_def = nullptr;
    if (u.project_sight > 0) u.sight = u.project_sight;
    u.project_sight = 0;
    if (ran) u.untargetable_until = std::min(u.untargetable_until, now_ms), u.phase_until = 0;
    u.st.remove(StatusKind::Unsensed);
    if (!u.alive) return;
    u.order = {}, u.path.clear(), u.waypoints.clear();
    place_on_walkable(u);
    if (hit) apply_cc(u.stats, u.id, u, StatusKind::Stun, 500, 0);  // snapped back into the body
}

// a hit on a left body: it reaches the spirit's owner and wakes it (deal_damage / apply_cc); true = handled
bool World::spirit_body_hit(const Unit* src, Unit& body) {
    Unit* m = find(body.master);
    if (!m || !m->alive || (src && src->team == body.team)) return true;  // (my team's things do nothing to it)
    end_projection(*m, true);
    return false;
}

// ---------------------------------------------------------------- E2 bending loss
void World::take_bending(Unit& o, const Unit& by, const SkillDef& d) {
    if (o.kind != UnitKind::Champion || !o.alive || o.team == by.team) return;
    std::size_t best = 0;  // its last cast bending skill of W E R T (never cast: the first one it has)
    std::int64_t best_ms = -2;
    for (std::size_t s = std::size_t(Slot::W); s <= std::size_t(Slot::T); ++s) {
        const SkillDef* sd = o.skill[s];
        if (!sd || o.ab[s].rank == 0 || sd->kind == SkillKind::Passive || sd->kind == SkillKind::None || sd->ultimate || base_element(sd->sub) == Element::None) continue;
        if (o.ab[s].last_cast_ms > best_ms) best = s, best_ms = o.ab[s].last_cast_ms;
    }
    if (!best) return;  // a non-bender: no bending to take
    o.stolen_slot = std::uint8_t(best);
    o.stolen_until = d.bend_loss_ms < 0 ? kForever : now_ms + d.bend_loss_ms;
    o.bending_lost = true;
    if (o.casting && o.cast.slot == best) o.casting = false;
    add_feed(std::format("{} takes {}'s bending of {}!", by.name, o.name, o.skill[best]->name));
}

void World::restore_bending_near(Unit& u, std::int32_t x, std::int32_t y, std::int32_t r) {
    if (u.kind != UnitKind::Champion || !champions()[std::size_t(u.champ)].avatar) return;  // only an Avatar's energybending
    for (Unit& a : units) {
        if (!a.alive || a.team != u.team || (dist2(a.ux(), a.uy(), x, y) > std::int64_t(r) * r && dist2(a.ux(), a.uy(), u.ux(), u.uy()) > std::int64_t(r) * r)) continue;
        if (a.bending_lost && a.stolen_until > now_ms) {
            const SkillDef* sd = a.stolen_slot < a.skill.size() ? a.skill[a.stolen_slot] : nullptr;
            add_feed(std::format("{} gives {} back the bending of {}", u.name, a.name, sd ? sd->name : "a skill"));
            a.stolen_until = 0, a.bending_lost = false;
        }
        if (a.st.has(StatusKind::Bloodbound)) a.st.remove(StatusKind::Bloodbound);  // [avl-b5] E3 it breaks a bloodbender's hold too (Yakone's)
    }
}

// ---------------------------------------------------------------- E3 puppet control
std::uint32_t World::puppet_of(const Unit& p) const {
    for (int k = 0; k < p.st.size(); ++k)
        if (p.st[k].kind == StatusKind::Bloodbound && p.st[k].value > 0) return p.st[k].source;
    return 0;
}

// apply_cc: the most puppets a skill holds (its value); over that the hold is a plain one (value 0)
std::int32_t World::puppet_value(std::uint32_t by, const Unit& dst, std::int32_t most) const {
    if (most <= 0) return 0;
    int n = 0;
    for (const Unit& p : units) n += p.alive && p.id != dst.id && puppet_of(p) == by;
    return n < most ? 1 : 0;
}

// a puppet's step (step_units, before driven crowd control): true = only that happens
bool World::puppet_step(Unit& p) {
    const std::uint32_t by = puppet_of(p);
    if (!by) return false;
    const Unit* b = find(by);
    if (!b || !b->alive || b->st.locked()) {  // the bloodbender let go (dead, or held itself)
        for (int k = p.st.size() - 1; k >= 0; --k)
            if (p.st[k].kind == StatusKind::Bloodbound && p.st[k].source == by) p.st.consume(StatusKind::Bloodbound, by, p.st[k].value);
        p.pup_x = p.pup_y = -1, p.pup_on = 0, p.order = {};
        return true;
    }
    p.casting = false;
    if (!p.st.puppet_free()) return true;  // stunned, asleep …: it stands
    if (p.pup_on) {
        if (Unit* t = find(p.pup_on); t && t->alive && t != &p && targetable(*t) && !t->is_structure()) {
            p.order = {OrderKind::Attack, t->id};
            if (p.st.rooted()) {  // (rooted: it strikes only what it reaches)
                if (edge_gap(p, *t) <= p.attack_range) update_attack(p);
            } else {
                update_attack(p);
            }
            return true;
        }
        p.pup_on = 0, p.order = {};
    }
    p.windup_end_ms = 0;
    if (p.pup_x >= 0 && !p.st.rooted()) {
        if (dist2(p.ux(), p.uy(), p.pup_x, p.pup_y) > 24LL * 24) move_towards(p, p.pup_x * kSub, p.pup_y * kSub, move_speed_sub(p) * kPuppetWalkPct / 100);
        else p.pup_x = p.pup_y = -1;
    }
    return true;
}

// the recast of a puppet skill (casts 2): each puppet of mine casts its first ready skill of W E R T at the point, as if of my team
void World::puppets_cast(Unit& u, std::int32_t x, std::int32_t y) {
    for (std::size_t i = 0; i < units.size(); ++i) {
        Unit& p = units[i];
        if (!p.alive || puppet_of(p) != u.id || p.kind != UnitKind::Champion) continue;
        for (std::size_t s = std::size_t(Slot::W); s <= std::size_t(Slot::T); ++s) {
            const SkillDef* sd = p.skill[s];
            if (!sd || p.ab[s].rank == 0 || sd->kind == SkillKind::Passive || sd->kind == SkillKind::None || sd->ultimate || sd->targeted ||
                (p.ab[s].cd_end_ms > now_ms && !p.no_cooldowns) || (sd->dmg <= 0 && sd->cc == StatusKind::Count))
                continue;
            const Team keep = p.team;
            p.team = u.team;  // (its skill flies for my team: it hits its own allies)
            cast_skill(p, Slot(s), x, y, 0);
            units[i].team = keep;  // ([i]: a cast may add units)
            units[i].ab[s].cd_end_ms = now_ms + resolved(units[i], Slot(s)).cooldown_ms;
            break;
        }
    }
}

}  // namespace em

// ======================================================================== [avl-b4] [U-719] Avatar Legends batch 4 (core, everywhere)
//   E9 a personal comet (SkillDef comet): the sky as it works for one unit
//   a mimic of what I saw (borrow 4), absorbing damage to release it (absorb_pct), quenching enemy skills (quench), a guardian that
//   takes a part of its allies' damage (guard_pct), a passive that cleanses an ally's crowd control (proc 8)
namespace em {

namespace {
constexpr std::int32_t kSeenReach = 1'000;  // borrow 4: how near a cast must be (radius 0)
constexpr std::int64_t kSeenMs = 6'000;     // … and how recent
constexpr std::int32_t kGuardReach = 600;   // guard_range 0, proc 8 range 0
}  // namespace

SkyState World::sky_for(const Unit& u) const {
    SkyState s = sky;
    if (u.own_comet_until > now_ms) s.own_comet_pct = u.own_comet_pct;
    return s;
}

// borrow 4: the most recent skill another champion cast within reach of me (any team; never an ultimate, a passive or a mimic)
const SkillDef* World::seen_skill(const Unit& u, const SkillDef& d) const {
    const std::int64_t reach = d.radius > 0 ? d.radius : kSeenReach;
    const SkillDef* best = nullptr;
    std::int64_t best_ms = now_ms - kSeenMs;
    for (const Unit& o : units) {
        if (&o == &u || !o.alive || o.kind != UnitKind::Champion || o.master || !o.last_cast) continue;
        const SkillDef* s = o.last_cast;
        if (s->ultimate || s->kind == SkillKind::None || s->kind == SkillKind::Passive || s->borrow >= 3 || s == &d) continue;
        if (dist2(o.ux(), o.uy(), u.ux(), u.uy()) > reach * reach) continue;
        std::int64_t at = -1;  // (when it was cast: its key's last cast)
        for (const AbilityRt& a : o.ab) at = std::max(at, a.last_cast_ms);
        if (at >= best_ms) best = s, best_ms = at;
    }
    return best;
}

// apply_hit: while I absorb, a hit is stored instead (true: nothing more happens)
bool World::absorb_hit(Unit& dst, std::int32_t hund) {
    if (dst.absorb_until <= now_ms) return false;
    dst.absorbed += hund;
    return true;
}

// a hit of an absorbing skill: + absorb_pct % of what its owner stored, at most kAbsorbCapPct % of the unit's max health (hundredths)
std::int32_t World::absorbed_part(const Effect& e, const Unit& o) const {
    if (!e.def || e.def->absorb_pct <= 0 || o.team == e.team) return 0;
    const Unit* by = find(e.owner);
    if (!by || by->absorbed <= 0) return 0;
    return std::int32_t(std::min<std::int64_t>(by->absorbed * e.def->absorb_pct / 100, std::int64_t(o.stats.health.total()) * kAbsorbCapPct / 100));
}

// quench: the enemy projectiles (not dashes), blasts still to land, zones and barriers within r of the point are gone
void World::quench_at(const Unit& u, std::int32_t x, std::int32_t y, std::int32_t r) {
    int n = 0;
    for (Effect& e : fx) {
        if (e.dead || e.team == u.team || e.dash) continue;
        const bool goes = e.kind == FxKind::Bolt || e.kind == FxKind::Wave || e.kind == FxKind::Field || e.kind == FxKind::Tornado ||
                          e.kind == FxKind::Auto || e.kind == FxKind::Barrier || (e.kind == FxKind::Burst && now_ms < e.arm_ms);
        if (goes && dist2(e.ux(), e.uy(), x, y) <= std::int64_t(r + e.radius) * (r + e.radius)) e.dead = true, ++n;
    }
    if (n > 0) add_feed(std::format("{} quenches {} enemy skill{}", u.name, n, n == 1 ? "" : "s"));
}

// apply_hit: an ally guardian near dst (a passive with guard_pct) takes its part of an enemy's hit; returns what is left for dst
std::int32_t World::guard_share(Unit* src, Unit& dst, std::int32_t hund) {
    if (guarding_ || !src || src->team == dst.team || dst.kind != UnitKind::Champion || dst.master) return hund;
    for (Unit& g : units) {
        if (&g != &dst && g.kind == UnitKind::Champion && g.alive && g.team == dst.team &&
            !g.st.has(StatusKind::Break) && allows(Mech::ItemEffects)) {
            for (std::size_t k=0;k<g.items.size();++k) {
                const auto& link = g.item_stack[k];
                if (link.item != g.items[k] || link.n != int(dst.id) || !item_equipped(g,k)) continue;
                const auto& d = kItems[std::size_t(link.item)];
                if (!gear::links_ally(d) || d.skill != "Pledge" ||
                    dist2(g.ux(),g.uy(),dst.ux(),dst.uy()) > std::int64_t(d.prange)*d.prange) continue;
                const auto part = int(std::int64_t(hund)*std::clamp(d.pv,0,100)/100);
                guarding_ = true;
                apply_hit(src,g,part,SubElement::Physical,true,false);
                guarding_ = false;
                return hund-part;
            }
        }
        const SkillDef* p = g.kind == UnitKind::Champion ? g.skill[std::size_t(Slot::P)] : nullptr;
        if (&g == &dst || !p || p->guard_pct <= 0 || !g.alive || g.team != dst.team || g.st.has(StatusKind::Break)) continue;
        const std::int64_t reach = p->guard_range > 0 ? p->guard_range : kGuardReach;
        if (dist2(g.ux(), g.uy(), dst.ux(), dst.uy()) > reach * reach) continue;
        const std::int32_t part = hund * p->guard_pct / 100;
        if (part <= 0) return hund;
        guarding_ = true;
        apply_hit(src, g, part, SubElement::Physical, true, false);  // (its part, as it came: no defence a second time)
        guarding_ = false;
        return hund - part;  // (one guardian per hit)
    }
    return hund;
}

// [avl-b5] [U-719] apply_hit: a passive with reveal_ms (June's scent trail): the enemy champion src hurt is shown to src's team wherever it
// is, and revealed when hidden, that long
void World::scent_hit(const Unit& src, Unit& dst) {
    const SkillDef* p = src.skill[std::size_t(Slot::P)];
    if (!p || p->reveal_ms <= 0 || src.team == Team::Neutral || src.st.has(StatusKind::Break)) return;
    std::int64_t& shown = dst.shown_until[team_slot(src.team)];
    shown = std::max(shown, now_ms + p->reveal_ms);
    apply_cc(src.stats, src.id, dst, StatusKind::Revealed, p->reveal_ms, 0);
}

// apply_cc: an enemy's crowd control k just landed on dst: an ally champion's passive with proc 8 (ready, in range) cleanses it at once
bool World::squad_cleanse(Unit& dst, std::uint32_t src_id, StatusKind k) {
    const Unit* src = find(src_id);
    if (dst.kind != UnitKind::Champion || dst.master || !src || src->team == dst.team) return false;
    for (Unit& a : units) {
        const SkillDef* p = a.kind == UnitKind::Champion && &a != &dst ? a.skill[std::size_t(Slot::P)] : nullptr;
        if (!p || p->proc != 8 || !a.alive || a.team != dst.team || now_ms < a.proc_ready_ms || a.st.has(StatusKind::Break)) continue;
        const std::int64_t reach = p->range > 0 ? p->range : kGuardReach;
        if (dist2(a.ux(), a.uy(), dst.ux(), dst.uy()) > reach * reach) continue;
        dst.st.remove(k);
        passive_proc(a, &dst, 8);  // (its cooldown, heal, own effects)
        return true;
    }
    return false;
}

}  // namespace em

// ======================================================================== [avl-b6] [U-719] Avatar Legends batch 6 (core, everywhere)
//   E5 passengers (SkillDef passengers, passenger_cast, passenger_range): a flyer or a runner takes the allies near it along — they
//   move with it, fly while it flies or rides water (ground skills miss them), cast and attack as the skill allows, and get off when
//   its time is over, when the carrier falls, or (on the ground) with a move click
namespace em {

namespace {
constexpr std::int32_t kRideAbove = 40;     // a passenger flies this much above its carrier
constexpr std::int64_t kRideJump = 600;     // the carrier moved farther than this in one tick (a teleport): its passengers stay
}  // namespace

void World::board_passengers(Unit& u, const SkillDef& d, std::int32_t ms) {
    const std::int64_t reach = std::int64_t(d.passenger_range > 0 ? d.passenger_range : kPassengerReach) + reach_of(u);
    std::vector<std::pair<std::int64_t, Unit*>> near;
    for (Unit& a : units) {
        if (&a == &u || !a.alive || a.team != u.team || a.kind != UnitKind::Champion || a.master || a.ride_on || a.riding || a.carried_by ||
            a.attached_to || a.project_until > now_ms)
            continue;
        if (std::ranges::any_of(units, [&](const Unit& o) { return o.ride_on == a.id; })) continue;  // (it carries others itself)
        if (const std::int64_t d2 = dist2(a.ux(), a.uy(), u.ux(), u.uy()); d2 <= reach * reach) near.push_back({d2, &a});
    }
    std::ranges::sort(near, {}, &std::pair<std::int64_t, Unit*>::first);
    for (std::size_t i = 0; i < near.size() && i < d.passengers; ++i) {
        Unit& p = *near[i].second;
        p.ride_on = u.id, p.ride_until = now_ms + ms, p.ride_cast = d.passenger_cast;
        p.order = {}, p.path.clear(), p.waypoints.clear(), p.windup_end_ms = 0;
        if (d.passenger_cast == 0) p.casting = false;
    }
}

void World::passenger_step(Unit& p) {
    const Unit* c = find(p.ride_on);
    if (!p.alive || !c || !c->alive || c->riding || now_ms >= p.ride_until || dist2(p.ux(), p.uy(), c->ux(), c->uy()) > kRideJump * kRideJump) {
        get_off(p);
        return;
    }
    p.x = c->x, p.y = c->y;  // on its back
    p.ghost_until = std::max(p.ghost_until, now_ms + 200);
    p.path.clear(), p.waypoints.clear();
    if (p.ride_cast < 2 || p.order.kind != OrderKind::Attack) p.order = {};
    if (elevated(*c) && (!p.flying() || p.lifted_by == kAirAlly)) {  // (its own flight stays its own)
        p.st.add(StatusKind::Flying, now_ms + 200, 0, c->id);
        p.lifted_by = kAirAlly, p.fly_height = (c->flying() ? c->fly_height : 60) + kRideAbove;
    }
}

// momentum: on in one direction (within 45° of the last tick's way) the haste builds; a sharper turn halves it, standing loses it
void World::momentum_step(Unit& u, const SkillDef& p) {
    const std::int64_t dx = u.x - u.run_x, dy = u.y - u.run_y;  // (sub-units: the way of one tick is a few units)
    u.run_x = u.x, u.run_y = u.y;
    if (!u.alive || u.st.has(StatusKind::Break) || dx * dx + dy * dy < std::int64_t(kSub) * kSub) return void(u.run_from = 0);
    const std::int64_t was2 = std::int64_t(u.run_dx) * u.run_dx + std::int64_t(u.run_dy) * u.run_dy, dot = dx * u.run_dx + dy * u.run_dy;
    if (!u.run_from) u.run_from = now_ms;
    else if (was2 > 0 && (dot <= 0 || 2 * dot * dot < (dx * dx + dy * dy) * was2)) u.run_from = now_ms - (now_ms - u.run_from) / 2;
    u.run_dx = std::int32_t(dx), u.run_dy = std::int32_t(dy);
    const std::int64_t ran = std::min<std::int64_t>(now_ms - u.run_from, p.momentum_ms);
    u.st.add(StatusKind::Haste, now_ms + 150, lol_buff(&u, std::int32_t(p.momentum_pct * ran / p.momentum_ms)), u.id);
    if (ran >= p.momentum_ms && !u.run_full) passive_proc(u, nullptr, 10);
    u.run_full = ran >= p.momentum_ms;
}

void World::get_off(Unit& p) {
    p.ride_on = 0, p.ride_until = 0, p.ride_cast = 0;
    if (p.lifted_by == kAirAlly) p.st.remove(StatusKind::Flying), p.lifted_by = 0;
    if (p.alive) place_on_walkable(p);
}

}  // namespace em
