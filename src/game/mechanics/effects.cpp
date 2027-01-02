// Skill effects moving, hitting [U-132], meeting terrain [U-14..U-16][U-20][U-22][U-48].
#include <algorithm>
#include <format>
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/world.hpp"
#include "game/mechanics/held_attack.hpp"
#include "game/mechanics/growth.hpp"
#include "game/loadout/sorcery.hpp"
#include "game/skills/summoners.hpp"  // [sec-modes] the Ice Seeker

namespace em {



// [U-599] a thing a skill left on the ground: the one who may takes it by walking over it (touching it)
void World::step_dropped(Effect& e) {
    if (!e.def || now_ms < e.arm_ms) return;  // [U-614] still in the air
    Shape c;
    c.add(Circle{e.ux(), e.uy(), e.radius});
    for (Unit& u : units) {
        if (!u.alive || u.is_structure() || u.flying() || em::edge_gap(hitbox(u), c) > 4) continue;
        const std::uint8_t who = u.id == e.owner ? 1 : u.team == e.team ? 2 : 4;
        if (e.def->drop_pick & who) {
            pick_up(e, u);
            return;
        }
    }
}

void World::pick_up(Effect& e, Unit& by) {
    e.dead = true, e.picked = true;
    if (Unit* o = find(e.owner); o && by.id == o->id && e.def->drop_refund_ms)
        for (std::size_t sl = 0; sl < o->skill.size(); ++sl)  // (−1: all of it)
            if (o->skill[sl] == e.def) refund_cooldown(*o, sl, e.def->drop_refund_ms < 0 ? 100 : 0, std::max(0, e.def->drop_refund_ms));
    if (by.team == e.team) lol_picked(e, by);  // [U-614] League: healing, a picked-up skill ([avl-b4] [U-719] an ally it lets take it, too)
    if (by.id != e.owner) return;  // [U-614] caught by me: its buff, and I hold it again (empowered autoattacks)
    if (e.def->drop_buff != StatusKind::Count && e.def->drop_buff_ms > 0)
        apply_cc(by.stats, by.id, by, e.def->drop_buff, e.def->drop_buff_ms, e.def->drop_buff_val, e.def->sub, status_rule(*e.def));  // ([U-242][U-739])
    if (e.def->empower_hits > 0) empower_autos(by, *e.def);
}

// [U-599][U-614] a skill's thing onto the ground (after its flight)
void World::drop_thing(const SkillDef& d, Team team, std::uint32_t owner, std::int32_t x, std::int32_t y, Dir dir, SubElement sub, const Stats& src) {
    Effect t;
    t.kind = FxKind::Dropped, t.team = team, t.owner = owner, t.def = &d, t.sub = sub, t.flow = flow_of(sub), t.dir = dir, t.src = src;
    t.x = std::clamp(x + std::int32_t(std::int64_t(dir.x) * d.drop_ahead / kOne) * kSub, 0, (kMapUnits - 1) * kSub);
    t.y = std::clamp(y + std::int32_t(std::int64_t(dir.y) * d.drop_ahead / kOne) * kSub, 0, (kMapUnits - 1) * kSub);
    t.radius = std::max<std::int32_t>(8, d.drop_radius), t.arm_ms = now_ms + d.drop_fly_ms, t.end_ms = t.arm_ms + d.drop_ms;
    fx_pending_.push_back(t);
}

// [U-614] a barrier: held in front of its owner (barrier 1) or standing; what it blocks is destroyed on touching it
void World::step_barrier(Effect& b) {
    if (b.def && b.def->barrier == 1) {
        const Unit* o = find(b.owner);
        if (!o || !o->alive) {
            b.dead = true;
            return;
        }
        const bool centred = b.def->follow && Geo(b.geo) == Geo::Circle && b.def->radius > 0;
        const std::int64_t reach = centred ? 0 : body_reach(*o->body, size_pct(*o)) + 30;
        b.dir = o->face;
        b.x = o->x + std::int32_t(std::int64_t(o->face.x) * reach / kOne) * kSub, b.y = o->y + std::int32_t(std::int64_t(o->face.y) * reach / kOne) * kSub;
    }
    const Shape sh = shape_of(b);
    for (Effect& f : fx)
        if (barrier_blocks(b, f) && touches(sh, Circle{f.ux(), f.uy(), std::max<std::int32_t>(8, f.radius)})) f.dead = true;
}

bool World::barrier_blocks(const Effect& b, const Effect& f) const {
    if (f.dead || f.id == b.id || !b.def || (f.team == b.team && !(b.def->barrier_blocks & 8))) return false;
    if (f.kind == FxKind::TowerShot && b.def->barrier == 1 && b.def->follow && Geo(b.geo) == Geo::Circle && b.def->radius > 0)
        return false;
    if (f.def && (f.def->pass_walls & 16)) return false;  // it passes barriers
    const bool shot = (f.kind == FxKind::Bolt || f.kind == FxKind::Wave || f.kind == FxKind::Tornado || (f.kind == FxKind::Boulder && (f.vx || f.vy))) && !f.dash;
    const std::uint8_t what = f.dash ? 4 : (f.kind == FxKind::Auto || f.kind == FxKind::TowerShot) ? 2 : shot ? 1 : 0;
    if (!(b.def->barrier_blocks & what)) return false;
    const Element el = base_element(f.sub);
    const std::uint8_t eb = el == Element::Water ? 1 : el == Element::Earth ? 2 : el == Element::Fire ? 4 : el == Element::Air ? 8 : 16;
    return b.def->barrier_elems == 0 || (b.def->barrier_elems & eb);
}

// [U-614] my ball (SkillDef ball): it flies to its goal, or follows the unit it is attached to; too far from me it comes back
Effect* World::ball_of(std::uint32_t owner) {
    for (Effect& f : fx)
        if (!f.dead && f.kind == FxKind::Orb && f.owner == owner) return &f;
    return nullptr;
}

// Keep exactly one resistance grant per orb. Moving, dropping or recalling the orb
// revokes the old grant before installing the new one.
void World::sync_orb_guard(Effect& b, const Unit* owner) {
    Unit* carrier = owner && owner->alive && b.target ? find(b.target) : nullptr;
    int amount = 0;
    if (carrier && carrier->alive && carrier->team == owner->team) {
        for (std::size_t slot = std::size_t(Slot::Q); slot <= std::size_t(Slot::R); ++slot) {
            const SkillDef* s = owner->skill[slot];
            if (s && s->ball_defence && (s->ball & 4)) {
                amount = s->ball_defence * owner->ab[slot].rank * 100;
                break;
            }
        }
    }
    const auto target = amount ? b.target : 0u;
    if (target == b.guard_target && amount == b.guard_defence100) return;
    if (b.guard_target) {
        if (Unit* old = find(b.guard_target)) {
            old->orb_defence100 = std::max(0, old->orb_defence100 - b.guard_defence100);
            recompute_stats(*old);
        }
    }
    b.guard_target = target;
    b.guard_defence100 = amount;
    if (target && carrier) {
        carrier->orb_defence100 += amount;
        recompute_stats(*carrier);
    }
}

void World::step_orb(Effect& b) {
    const Unit* o = find(b.owner);
    if (!o) {
        sync_orb_guard(b, nullptr);
        b.dead = true;
        return;
    }
    if (o->alive && b.target != o->id && dist2(b.ux(), b.uy(), o->ux(), o->uy()) > std::int64_t(kBallLeash) * kBallLeash) b.target = o->id;
    if (b.target) {
        const Unit* t = find(b.target);
        if (!t || !t->alive) b.target = 0;
        else b.gx = t->x, b.gy = t->y - 30 * kSub;  // (a little over the carrier)
    }
    sync_orb_guard(b, o);
    const std::int64_t dx = b.gx - b.x, dy = b.gy - b.y, dd = isqrt(dx * dx + dy * dy);
    if (dd <= b.gspeed || b.gspeed <= 0) b.x = b.gx, b.y = b.gy;
    else b.x += std::int32_t(dx * b.gspeed / dd), b.y += std::int32_t(dy * b.gspeed / dd);
    if (dd > 0) b.dir = dir_of(dx, dy);
}

// [U-614] an area skill with wall_hit_pct hits every wall cell it covers (once per hit of the skill)
void World::hit_walls_in(Effect& e, const Shape& sh) {
    if (!e.def || e.def->wall_hit_pct <= 0) return;
    const Unit* owner = find(e.owner);
    std::vector<std::pair<int, int>> cells;
    for (int i = 0; i < sh.n; ++i) {
        const Circle& c = sh.c[i];
        for (int y = (c.y - c.r) / kCellUnits; y <= (c.y + c.r) / kCellUnits; ++y)
            for (int x = (c.x - c.r) / kCellUnits; x <= (c.x + c.r) / kCellUnits; ++x)
                if (Grid::in_bounds(x, y) && grid.at(x, y).wall() != Wall::None && !grid.at(x, y).temp_walkable() &&
                    dist2(x * kCellUnits + kCellUnits / 2, y * kCellUnits + kCellUnits / 2, c.x, c.y) <= std::int64_t(c.r) * c.r &&
                    std::ranges::find(cells, std::pair{x, y}) == cells.end())
                    cells.push_back({x, y});
    }
    for (const auto& [x, y] : cells) {
        e.last_wall_cell = ~0u;
        hit_wall(e, owner, x, y);
    }
}

bool World::give_ally_cc(const Effect& e, Unit& a) {
    const SkillDef* d = e.def;
    if (!d || d->ally || d->targeted || d->ally_cc == StatusKind::Count || d->ally_cc_ms <= 0) return false;
    if (const Mech m = status_mech(d->ally_cc); m != Mech::Count && !allows(m)) return false;  // (as apply_cc: [U-591])
    Unit* by = find(e.owner);
    const int shield = by ? sorcery::support(*this, *by, a, *d, d->ally_cc_val * 100) : d->ally_cc_val * 100;
    const std::int32_t val = d->ally_cc == StatusKind::Shield ? lol_given_shield(by, shield, &a) : lol_buff(by, d->ally_cc_val);
    a.st.add(d->ally_cc, now_ms + d->ally_cc_ms, status_value(d->ally_cc, val, d->cc_groups), e.owner, status_rule(*d));  // ([U-739])
    return true;
}

// [U-739] two areas (Fields) of the same skill on one unit: "add" (the usual, table kStackArea) — each hits at its own ticks; any other
// rule — only one of them hits it: "newest wins" the newest, "strongest wins" the one dealing the most (equal: the oldest), the others the
// oldest (the first). The same source = the same owner (or, by the skill, any owner); other sources = another owner's area of the skill
bool World::area_hits(const Effect& e, const Unit& o) const {
    const StackRule r = stack_over(status_rule(*e.def), stack_over(o.st.own(), stack_of(kStackArea)));
    if (r.same == Stack::Add && r.other == Stack::Add) return true;
    for (const Effect& f : fx) {
        if (&f == &e || f.dead || f.kind != FxKind::Field || !f.def || f.team != e.team || now_ms < f.arm_ms) continue;
        if (f.def != e.def && skill_tag(*f.def) != r.tag) continue;  // (another skill)
        const Stack how = r.by == kStackByThing || f.owner == e.owner ? r.same : r.other;
        if (how == Stack::Add) continue;
        const bool f_first = how == Stack::Newest ? f.id > e.id : how == Stack::Strongest && f.damage != e.damage ? f.damage > e.damage : f.id < e.id;
        if (!f_first) continue;
        const bool poly = geo_is_poly(Geo(f.geo));
        if (poly ? touches(script_poly(script_of(f)), hitbox(o))
                 : touches(shape_of(f), hitbox(o)))
            return false;
    }
    return true;
}

void World::effect_hits(Effect& e) {
    if (e.dash && e.def && e.def->ally_mobility_shield) return;
    if (e.dash && e.def && e.def->innate == Innate::MartialPoise) return;
    if (e.dash && e.landing_radius) return;  // Crossing or colliding with a body is not a landing.
    if (e.dash && e.def && e.def->dash_target_only && !e.target) return;
    int refunded_ms = 0;  // one cooldown refund per strike, even across a group
    struct HitState {  // [U-588] a "very" hit / an unavoidable CC never outlives the skill's hits (every return)
        World& w;
        ~HitState() { w.very_ = 10'000, w.unavoid_cc_ = false; }
    } hit_state{*this};
    Unit* owner = find(e.owner);
    const Shape sh = shape_of(e);
    const FxScript sc = script_of(e);  // [U-726] its shape script now: the polygon
    const bool is_poly = geo_is_poly(Geo(e.geo));  // [U-510] exact polygon hit test
    const Poly pl = script_poly(sc);
    const bool locked_flip = e.def && targeted_flip(*e.def);
    if (locked_flip && !e.target) return;
    const auto hits = [&](const auto& target) { return !locked_flip && (is_poly ? touches(pl, target) : touches(sh, target)); };
    const bool dust = e.dust.slot != Slot::Count && owner && owner->innate() == Innate::Stardust &&
                      !e.auto_shot && !e.mix_out && !owner->st.has(StatusKind::Break);
    const bool beam = owner && e.dust.slot == Slot::Q;
    const int flight = beam ? growth::flight_rank(*this, e.owner) : 0;
    std::uint32_t primary = 0;
    int impact_x = 0, impact_y = 0;
    if (beam) {
        std::int64_t nearest = INT64_MAX;
        for (const Unit& target : units) {
            if (!target.alive || target.team == e.team || target.is_structure() || target.ward ||
                !targetable(target) || !reaches(e, target) || !hits(hitbox(target))) continue;
            const auto distance = dist2(e.ux(), e.uy(), target.ux(), target.uy());
            if (distance >= nearest) continue;
            nearest = distance;
            primary = target.id;
            impact_x = target.ux();
            impact_y = target.uy();
        }
        if (primary != e.dust.focus) growth::contact(e.dust, 0, 0);
    }
    if (e.def && e.def->collects && owner)  // [U-599] a collecting skill takes my things off the ground
        for (Effect& d : fx)
            if (!d.dead && d.kind == FxKind::Dropped && d.owner == e.owner && d.def && (d.def->drop_pick & 8) &&
                hits(Circle{d.ux(), d.uy(), d.radius}))
                pick_up(d, *owner);
    if (e.def && e.def->kick > 0 && (e.def->kick_bodies & 2))  // [U-614] dead bodies it touches are kicked too
        for (Unit& b : units)
            if (!b.alive && b.id != e.owner && !b.is_structure() && b.kind != UnitKind::Inhibitor && !already_hit(e, b.id) && !kicked(b.id) &&
                hits(hitbox(b))) {
                mark_hit(e, b.id);
                kick_unit(b, e);
            }
    if (!locked_flip && (e.kind == FxKind::Burst || e.kind == FxKind::Field || e.kind == FxKind::Cone)) hit_walls_in(e, sh);  // [U-614]
    // [U-513] fire on mud: at once it is normal ground
    if ((fire_family(e.sub) && e.sub != SubElement::Lightning) || e.sub == SubElement::Lava)
        std::erase_if(clouds, [&](const Cloud& c) { return c.kind == CloudKind::Mud && hits(Circle{c.x, c.y, c.radius}); });
    if (e.heat >= 5)  // [U-523] white fire and hotter: water on the ground turns to steam, ice patches melt
        for (Cloud& c : clouds)
            if ((c.kind == CloudKind::Puddle || c.kind == CloudKind::IcePatch) && hits(Circle{c.x, c.y, c.radius})) {
                if (c.kind == CloudKind::IcePatch) c.kind = CloudKind::Puddle;
                else c.kind = CloudKind::Steam, c.until_ms = now_ms + elements::kSteamMs;
            }
    if (!locked_flip && e.def && e.def->cuts_bushes) cut_bushes(e.ux(), e.uy(), std::max(e.radius, e.width / 2));  // [U-614]
    for (std::size_t i = 0; i < units.size(); ++i) {
        Unit& o = units[i];
        if (!o.alive || !targetable(o) || already_hit(e, o.id)) continue;
        if (!e.contact_area && e.kind==FxKind::Bolt && e.impact_target && o.id != e.impact_target) continue;
        if (e.def && e.def->hit_limit && !e.contact_area && e.nhit >= e.def->hit_limit) {
            if (e.kind==FxKind::Bolt || e.kind==FxKind::Wave) e.dead=true;
            break;
        }
        if (locked_flip && (o.id != e.target || o.team == e.team || o.is_structure() || o.ward)) continue;
        if (e.kind == FxKind::Bolt && e.target && e.def && e.def->targeted && !e.back && o.id != e.target) continue;
        // [U-241][U-286] fire or waterbending touching an ally dries them (no damage to allies, as always)
        if (!e.ally && o.team == e.team && o.st.has(StatusKind::Wet) &&
            ((fire_family(e.sub) && e.sub != SubElement::Lightning) || base_element(e.sub) == Element::Water) && hits(hitbox(o)))
            dry(o);
        // [U-381] an ally may throw lightning INTO an ally who is redirecting: the ally sends it on (ally → ally → enemy)
        const bool ally_redirect = !e.ally && o.team == e.team && o.id != e.owner && e.sub == SubElement::Lightning &&
                                   (e.kind == FxKind::Bolt || e.kind == FxKind::Wave) && o.st.has(StatusKind::Redirect);
        const bool own_lava = lava_hurts_own(e, o);  // [U-658] lava hits its caster and allies too
        // [avl-b5] [U-719] an area skill's ally effect (ally_cc; a Field gives it at every tick, step_effects): the allied champion it
        // touches gets it once (while it still has it from me, a passing wave does not give it again)
        if (!e.ally && o.team == e.team && o.kind == UnitKind::Champion && e.kind != FxKind::Field && e.def && !e.def->targeted &&
            e.def->ally_cc != StatusKind::Count && e.def->ally_cc_ms > 0 && hits(hitbox(o))) {
            bool has = false;
            for (int k = 0; k < o.st.size(); ++k) has |= o.st[k].kind == e.def->ally_cc && o.st[k].source == e.owner;
            if (!has) give_ally_cc(e, o);
        }
        if (!ally_redirect && !own_lava && (e.ally ? o.team != e.team : o.team == e.team)) continue;
        if (o.is_structure() && (e.kind == FxKind::Field || e.kind == FxKind::Tornado)) continue;
        if (!reaches(e, o)) continue;  // [U-191][U-216] too high for this hitbox (flying, airborne, raised ground)
        if (beam) {
            if (!primary || o.ward || (o.id != primary && dist2(impact_x, impact_y, o.ux(), o.uy()) > 150 * 150)) continue;
        } else if (!locked_flip && !(e.contact_area && e.kind==FxKind::Burst && e.impact_target==o.id) && !hits(hitbox(o))) continue;
        if (Geo(e.geo) == Geo::Ring && e.inner > 0) {  // [U-462] Ring: a body completely inside the hole is not hit
            const std::int64_t in = std::int64_t(e.inner) - body_reach(*o.body, size_pct(o));
            if (in > 0 && dist2(o.ux(), o.uy(), e.ux(), e.uy()) < in * in) continue;
        }
        if (e.def && e.def->hits && !(e.def->hits & cat_bit(o.category()))) continue;  // [U-311] not a unit this skill hits
        if (e.kind == FxKind::Field && e.def && !area_hits(e, o)) continue;  // [U-739] areas of one skill that overlap: their stacking rule
        if (own_lava) {  // [U-658] its damage and burn only; a thrown lump of lava ends on the ally like on an enemy
            mark_hit(e, o.id);
            lava_on_own(e, owner, o);
            if (stops_at(e, o)) {
                e.dead = true;
                return;
            }
            continue;
        }
        // [U-185] lightning redirection: the bolt changes owner and flies on towards the redirector's cursor
        if (e.sub == SubElement::Lightning && (e.kind == FxKind::Bolt || e.kind == FxKind::Wave) && o.st.has(StatusKind::Redirect)) {
            o.st.remove(StatusKind::Redirect);
            {  // [U-751] a catch: the redirect skill cast last now takes its full cooldown (a miss took only 1 s)
                int best = -1;
                for (std::size_t sl = 0; sl < o.skill.size(); ++sl)
                    if (const SkillDef* sd = o.skill[sl]; sd && sd->kind == SkillKind::Redirect && sd->sub == SubElement::Lightning &&
                                                          sd->charges == 0 && sd->casts <= 1 && o.ab[sl].last_cast_ms >= 0 &&
                                                          (best < 0 || o.ab[sl].last_cast_ms > o.ab[std::size_t(best)].last_cast_ms))
                        best = int(sl);
                if (best >= 0)
                    o.ab[std::size_t(best)].cd_end_ms = std::max(o.ab[std::size_t(best)].cd_end_ms, now_ms + resolved(o, Slot(best)).cooldown_ms);
            }
            e.team = o.team;
            e.owner = o.id;
            e.src = o.stats;
            Dir d = dir_of(std::int64_t(o.redirect_x) - e.ux(), std::int64_t(o.redirect_y) - e.uy());
            if (d.x == 0 && d.y == 0) d = e.dir;  // [U-383] cursor right on the bolt: keep flying
            const std::int32_t sp = std::int32_t(isqrt(std::int64_t(e.vx) * e.vx + std::int64_t(e.vy) * e.vy));
            e.dir = d;
            e.vx = std::int32_t(std::int64_t(d.x) * sp / kOne);
            e.vy = std::int32_t(std::int64_t(d.y) * sp / kOne);
            e.travel_left = 1'300 * kSub;
            e.nhit = 0;
            mark_hit(e, o.id);
            add_feed(std::format("{} redirected the lightning!", o.name));
            return;
        }
        if (o.team != e.team && o.st.has(StatusKind::Reflect) && (e.kind == FxKind::Bolt || e.kind == FxKind::Wave) && !e.dash) {
            // [U-614] reflected (Mel-like): the projectile turns round and flies back as the reflector's, as far as it came
            e.team = o.team, e.owner = o.id, e.src = o.stats;
            e.dir = Dir{-e.dir.x, -e.dir.y}, e.vx = -e.vx, e.vy = -e.vy;
            e.travel_left = std::max(e.travel_total - e.travel_left, 400 * kSub);
            e.nhit = 0;
            mark_hit(e, o.id);
            return;
        }
        if (o.is_structure() && e.def && !e.auto_shot && !cur_rules().skills_hit_structures &&
            !held_attack::matches(*e.def)) continue;  // [U-614] a map rule
        // An unmarked unit must not consume a spell shield or a target-specific hit.
        const auto slot = owner && e.def && !e.auto_shot && !e.mix_out ? slot_of(*owner, e.def) : std::size_t(Slot::Count);
        const bool active = owner && owner->kind == UnitKind::Champion && slot >= std::size_t(Slot::Q) &&
                            slot <= std::size_t(Slot::R) && o.team != owner->team && league_combat();
        const SkillDef* effect = nullptr;
        std::size_t stack_slot = 0;
        int count = 0;
        if (active && allows(Mech::Stacks)) {
            for (std::size_t sl = 0; sl <= std::size_t(Slot::R); ++sl) {
                const auto* rule = owner->skill[sl];
                if (!rule || !rule->hit_stack_max || (sl && !owner->ab[sl].rank)) continue;
                if (rule->hit_stack_spend != slot && rule->hit_stack_spend != 5) continue;
                effect = rule;
                stack_slot = sl;
                for (const auto& m : o.hit_stacks)
                    if (m.source == owner->id && m.slot == sl && m.until > now_ms) count = m.count;
                break;
            }
            if (effect && !count && effect->hit_stack_spend == slot) continue;
        }
        mark_hit(e, o.id);
        int repeat_pct = 100;
        if (e.def && e.kind == FxKind::Bolt && !e.dash && (!e.def->recall_marks || e.back)) {
            const int pct = o.kind == UnitKind::Minion ? e.def->repeat_minion_pct : e.def->repeat_shot_pct;
            if (pct != 100) {
                const bool prior = std::ranges::any_of(shot_contacts, [&](const ShotContact& hit) {
                    return hit.owner == e.owner && hit.target == o.id && hit.def == e.def && hit.born_ms == e.born_ms;
                });
                if (!prior) shot_contacts.push_back({e.def, e.owner, o.id, e.born_ms, e.end_ms});
                else if (pct == 0) continue;  // A fan shares one hit, even against a spell shield.
                else repeat_pct = pct;
            }
        }
        if (e.def && o.team != e.team && o.st.has(StatusKind::SpellShield)) {  // [U-614] a spell shield eats the whole skill
            const std::uint16_t kinds = std::uint16_t((e.cc != StatusKind::Count || e.knock || e.def->pull_to ? kSpellCc : 0) | (e.damage > 0 ? kSpellDamage : 0) |
                                                      (e.def->ultimate ? kSpellUltimate : 0) | (e.def->targeted ? kSpellTargeted : 0));
            if (o.st.block_spell(kinds)) {
                if (!e.pierce && (e.kind == FxKind::Bolt || e.kind == FxKind::Boulder)) {
                    e.dead = true;
                    return;
                }
                continue;
            }
        }
        // [U-588] the skill's chances and the unit's evasion (chances.cpp): which effects of this hit happen
        std::uint8_t on = kFxAll;
        std::int32_t land_pct = 100;
        very_ = 10'000, unavoid_cc_ = false;
        if (!skill_hit_effects(e, owner, o, on, land_pct)) continue;  // dodged: nothing happens (a bolt flies on)
        if (e.def && e.def->infection_ms && e.kind == FxKind::Burst) {
            if (owner && (on & kFxDamage) && o.team != e.team && !o.ward && !o.is_structure() &&
                !blocks_effect(o, Block::MagicDamage, true)) {
                const auto until = now_ms + e.def->infection_ms;
                const auto amount = int(std::int64_t(e.damage) * land_pct / 100);
                infections.push_back({e.owner, o.id, e.id, until, e.def, amount});
                Effect sign{};
                sign.kind = FxKind::Burst;
                sign.owner = e.owner;
                sign.team = e.team;
                sign.def = e.def;
                sign.x = o.x;
                sign.y = o.y;
                sign.target = o.id;
                sign.visual_only = true;
                sign.radius = 72;
                sign.stage = 2;
                sign.arm_ms = now_ms;
                sign.end_ms = until;
                fx_pending_.push_back(sign);
            }
            continue;
        }
        if (e.def && e.def->mark_arm_ms > 0 && e.def->mark && owner) {
            if ((on & kFxMark) && allows(Mech::Marks) && e.def->mark_ms > 0 && o.team != e.team &&
                !(o.kind == UnitKind::Monster && o.mob >= 0 && growth::monster_size(o) == MonsterSize::Small)) {
                o.st.add(StatusKind::Mark, now_ms + e.def->mark_ms, e.def->mark, e.owner);
                Effect sign{};
                sign.kind = FxKind::Burst;
                sign.owner = e.owner;
                sign.team = e.team;
                sign.def = e.def;
                sign.x = o.x;
                sign.y = o.y;
                sign.target = o.id;
                sign.visual_only = true;
                sign.radius = 72;
                sign.arm_ms = now_ms;
                sign.end_ms = now_ms + e.def->mark_ms;
                spawn_fx(sign);
            }
            continue;
        }
        if (e.def && e.def->echo_pct > 0 && e.def->echo_ms > 0 && o.team != e.team &&  // [U-614] the mark that repeats the damage (this hit counts too)
            std::ranges::none_of(echoes_, [&](const Echo& ec) { return ec.src == e.owner && ec.dst == o.id && ec.def == e.def; })) {
            echoes_.push_back({e.owner, o.id, now_ms + e.def->echo_ms, e.def->echo_pct, 0, e.def, e.sub});
            o.st.add(StatusKind::Mark, now_ms + e.def->echo_ms, 0, e.owner);  // (its sign over the head)
        }
        mix_same_target(e, o);  // [U-640] skills of my team that hit it a moment ago meet this one (combined abilities)
        if (e.dead) return;      // (a unique outcome replaced it)
        std::int32_t dmg = e.damage;
        if (e.back && e.def) {
            const int hp = std::max(1, o.stats.health.total());
            const int lost = hp - std::clamp(o.hp, 0, hp);
            dmg += std::int32_t(std::int64_t(dmg) * e.def->return_missing_pct * lost / (100LL * hp));
            if (o.kind == UnitKind::Minion)
                dmg = std::int32_t(std::int64_t(dmg) * e.def->return_minion_pct / 100);
        }
        if (repeat_pct != 100) dmg = std::int32_t(std::int64_t(dmg) * repeat_pct / 100);
        if (owner && e.def && e.def->minion_bonus && !e.copied && o.kind == UnitKind::Minion && !o.ward)
            dmg += e.def->minion_bonus + SkillDef::level_gain(e.def->minion_bonus_growth, owner->level);
        if (e.volley_shot && e.def && e.def->volley_crit && o.kind == UnitKind::Minion) dmg *= 2;
        if (e.def && e.def->wave_minion_pct && e.kind == FxKind::Wave && o.kind == UnitKind::Minion)
            dmg = std::int32_t(std::int64_t(dmg) * e.def->wave_minion_pct / 100);
        if (e.def && e.def->cast_stack.minion_pct != 100 && o.kind == UnitKind::Minion)
            dmg = std::int32_t(std::int64_t(dmg) * e.def->cast_stack.minion_pct / 100);
        bool burst = false;
        if (beam) {
            if (flight) dmg = (dmg * (107 + flight) + 50) / 100;
            if (o.id != primary) dmg /= 2;
            else if ((on & kFxDamage) && growth::contact(e.dust, o.id, e.tick_ms)) {
                burst = true;
                dmg += growth::burst(e.rank_steps, e.src.ability_power, o.stats.health.total(), dust ? owner->stardust : 0);
            }
        }
        if (e.def && held_attack::matches(*e.def)) {
            if (e.stage == 2) dmg += held_attack::health_damage(*e.def,o,e.rank_steps);
        } else if (e.def) dmg += std::int32_t(pct_hp_part(*e.def, o, e.rank_steps) / 100);  // [U-313] % health parts
        dmg += absorbed_part(e, o) / 100;  // [avl-b4] [U-719] an absorbing skill lets the stored damage go (legends.cpp)
        if (e.ally && e.kind == FxKind::Field) {  // [U-719] an ally zone heals the ally champions in it at every tick (Iroh's tea), hurts nobody
            if (o.kind == UnitKind::Champion && dmg > 0) {
                Unit* by = find(e.owner);
                const int amount = by && e.def ? sorcery::support(*this, *by, o, *e.def, dmg * 100) : dmg * 100;
                if (by) by->stat_healing += std::max(0, std::min(amount, o.stats.health.total() - o.hp)) / 100;
                heal(o, amount, by);
            }
            continue;
        }
        // [U-222] sweet spot: a better hit in the best part of the hitbox (not a crit [U-221])
        bool sweet = false;
        const std::int32_t sweet_pct = e.sweet >= 0 ? e.sweet : e.def ? e.def->sweet_pct : 0;  // [U-456] per cast stage
        if (e.def && (sweet_pct > 0 || e.def->cc_sweet_only) && allows(Mech::SweetSpots)) {
            sweet = script_sweet_at(script_of(e), o.ux(), o.uy());  // [U-726] the shape script's rule now (the client draws the same zone)
            if (sweet) dmg = dmg * (100 + sweet_pct) / 100;
            // [U-523] the sweet part may burn at another heat than the rest of the skill
            if (sweet && e.sweet_heat)
                if (const HeatLevel* hs = heat_of(e.sweet_heat)) {
                    const HeatLevel* hb = heat_of(e.heat);
                    dmg = dmg * hs->dmg_pct / (hb ? hb->dmg_pct : 100);
                }
        }
        // [U-602][U-607] the skill's conditions and scaling for this target (checked before the hit, before a mark is used up)
        const CondHit ch = owner && e.def ? cond_hit(e, *owner, o) : CondHit{};
        dmg = dmg * (100 + ch.dmg_pct) / 100;
        const bool secondary = e.contact_area && e.def && e.def->impact_primary_cc && o.id != e.impact_target;
        const StatusKind cc = secondary ? StatusKind::Count : ch.cc_set ? ch.cc : e.cc;
        const std::int32_t cc_ms = e.cc_ms * std::max(0, 100 + ch.cc_time_pct) / 100;
        auto cc_val = ch.cc_val >= 0 ? ch.cc_val : e.cc_val;
        if (cc == StatusKind::Slow && e.def && e.def->slow_per_100_ap && ch.cc_val < 0)
            cc_val = std::min(100, cc_val + int(std::int64_t(std::max(0, e.src.ability_power)) * e.def->slow_per_100_ap / 10'000));
        // [U-622] my mark on it: this skill uses it up (+ damage)
        const bool used_mark = e.def && e.def->mark_use && (on & kFxMark) && o.team != e.team && o.st.consume(StatusKind::Mark, e.owner, e.def->mark_use);
        if (used_mark) dmg = dmg * (100 + e.def->mark_dmg_pct) / 100;
        if (e.sub == SubElement::Lightning) {  // [U-241] +25 % wet, +25 % iron armour — they add up
            const bool iron = (o.st.has(StatusKind::Shield) && o.shield_sub == std::uint8_t(SubElement::MetalArmor)) || o.st.has(StatusKind::MetalRoot) ||  // ([U-59] shackles)
                              (o.kind == UnitKind::Champion && champions()[std::size_t(o.champ)].sub == SubElement::Metal);
            dmg = dmg * (100 + (o.st.has(StatusKind::Wet) ? elements::kLightningVsWetPct : 0) + (iron ? elements::kLightningVsIronPct : 0)) / 100;
        }
        dmg = dmg * (100 + mix_pct(e.mix_lv, e.mix_n)) / 100;  // [U-640] its combination's level: + % per ability in it
        std::int64_t mark_magic = 0;
        if (active && (on & kFxDamage)) {
            if (effect && count) {
                const int rk = stack_slot ? std::max<int>(1, owner->ab[stack_slot].rank) - 1 : e.rank_steps;
                const auto n = std::int64_t(std::max(0, count - int(effect->hit_stack_skip_first)));
                const auto ad = effect->hit_stack_ad_bp + rk * effect->hit_stack_ad_rank_bp;
                const auto phys = std::int64_t(e.src.attack.total()) * ad +
                                  std::int64_t(e.src.attack.bonus) * effect->hit_stack_bonus_ad_bp +
                                  std::int64_t(e.src.ability_power) * effect->hit_stack_ap_bp;
                const auto bonus = n * (effect->hit_stack_damage + rk * effect->hit_stack_rank) + n * phys / 1'000'000;
                dmg += std::int32_t(std::clamp<std::int64_t>(bonus, 0, 1'000'000));
                const auto hp_bp = effect->hit_stack_hp_bp + rk * effect->hit_stack_hp_rank_bp +
                                   std::int64_t(e.src.ability_power) * effect->hit_stack_hp_ap_bp / 10'000;
                mark_magic = n * (std::int64_t(e.src.ability_power) * effect->hit_stack_magic_ap_bp +
                                  std::int64_t(o.stats.health.total()) * hp_bp) / 1'000'000;
                if (effect->hit_stack_epic_pct && growth::monster_size(o) == MonsterSize::Epic) {
                    dmg = int(std::int64_t(dmg) * effect->hit_stack_epic_pct / 100);
                    mark_magic = mark_magic * effect->hit_stack_epic_pct / 100;
                }
                if (effect->hit_stack_consume)
                    std::erase_if(o.hit_stacks, [&](const auto& m) { return m.source == owner->id && m.slot == stack_slot; });
            }
            for (std::size_t sl = 0; sl <= std::size_t(Slot::R); ++sl) {
                const auto* rule = owner->skill[sl];
                if (rule && rule->hit_stack_apply == slot && (!sl || owner->ab[sl].rank)) add_hit_stack(*owner, o, sl, *rule);
            }
        }
        dmg = (on & kFxDamage) ? dmg * land_pct / 100 : 0;  // [U-588] a chance / an evasion took it (or a part of it)
        if (e.def && !e.auto_shot && (!e.physical || e.def->arcane) && e.def->dmg_type == 0 && blocks_effect(o, Block::MagicDamage, o.team != e.team)) dmg = 0;  // [U-614] spell immunity: no magic (elemental, arcane) ([U-695] D10)
        bool crit = false;  // [U-588] criticals and "very" (chances.cpp): last, on the whole damage
        if (owner && e.def && o.team != e.team) {
            crit = dmg > 0 && roll_crit(*owner, dmg, e.def, sweet);
            very_ = roll_very(*owner, dmg);
        }
        hit_flags_ = std::uint8_t((sweet ? kHitSweet : 0) | (crit || very_ > 10'000 ? kHitCrit : 0) | (e.mix || e.mix_out ? kHitMix : 0));  // ([U-716])
        hit_popup_ = e.def ? e.def->popup : 0;  // [U-734]
        // [U-254][U-262] tag the hit with the skill that made it (its slot on the owner) or the combined ability's outcome
        dmg_tag_ = {e.mix_out ? DmgFrom::Combo : DmgFrom::Skill};
        if (owner && e.def) {
            if (const std::size_t sl = slot_of(*owner, e.def); sl < owner->skill.size()) dmg_tag_.slot = std::uint8_t(sl);  // [U-579]
            else if (!e.mix_out && e.def->part_key && e.def->part_key <= owner->skill.size()) dmg_tag_.slot = std::uint8_t(e.def->part_key - 1);
        }
        const std::uint8_t key = dmg_tag_.slot;  // [U-602] for the target's recent hits (after the hit)
        skill_break_ = e.def ? e.def->shield_break : 0;  // [U-612]
        const std::int32_t hp_before = o.hp;              // [U-614] (drain)
        const bool chain = e.def && e.def->tether_ms > 0 && (on & kFxMove) && owner && o.team != owner->team;
        const bool split = chain && e.def->tether_follow && e.def->tether_pulses;
        const auto tether_damage = chain && !split && e.follow_damage > 0 && dmg > 0 ? e.follow_damage : dmg;
        const bool linked_sight = e.def && e.def->tether_follow && e.def->follow_hit.active() && e.def->reveal_ms;
        if (split) dmg /= e.def->tether_pulses;
        if (e.def && e.back && e.def->return_true) {
            const auto prior = dmg_type_;
            dmg_type_ = 1;
            deal_damage(owner, o, dmg, SubElement::Physical, false, false, &e.src);
            dmg_type_ = prior;
        } else if (e.def && e.def->dmg_type) {  // [U-492] this % as true / absolute damage, the rest normal
            const std::int32_t part = dmg * std::clamp<int>(e.def->true_pct, 0, 100) / 100;
            if (dmg - part > 0) deal_damage(owner, o, dmg - part, e.sub, e.physical, false, &e.src);
            dmg_type_ = e.def->dmg_type;
            deal_damage(owner, o, part, e.sub, e.physical, false, &e.src);
            dmg_type_ = 0;
        } else if (e.auto_shot) {  // [U-614] a pellet / landing shot of an autoattack: it hits as an autoattack (kit.cpp)
            dmg_tag_ = {DmgFrom::Auto};
            auto_armed_ = e.armed, e.armed = 0;  // [U-694] (its marks: once)
            if (!e.missed && land_auto(owner, o, dmg, e.sub, e.physical, e.crit, &e.src, e.attack_bonus))
                e.attack_bonus = {};  // An area landing spends the empowered hit only once.
            auto_armed_ = 0;
        } else {
            deal_damage(owner, o, dmg, e.sub, e.physical, false, &e.src);
        }
        skill_break_ = 0;
        if (e.def && e.def->cast_stack.on_damage && active && owner->alive && !o.is_structure() &&
            !o.ward && o.hp < hp_before && owner->skill[slot] == e.def)
            owner->ab[slot].cast_stacks.hit(e.def->cast_stack, now_ms, e.cast_stack_credited);
        if (dust && o.team != e.team && !o.is_structure() && o.world_object != Innate::SunDisc && !o.ward && hp_before > o.hp) {
            const bool champion = o.kind == UnitKind::Champion && !o.master;
            const bool field = e.dust.slot == Slot::E;
            if (field && o.alive && allows(Mech::Execution) &&
                growth::execute(o.hp, o.stats.health.total(), e.dust.stacks, growth::monster_size(o))) {
                const auto center = std::int64_t(e.radius) * growth::radius(e.dust.stacks, true) / growth::radius(e.dust.stacks);
                if (dist2(o.ux(), o.uy(), e.ux(), e.uy()) <= center * center) lol_execute(owner, o);
            }
            const bool pulse = field ? e.dust.pulse % 4 == 0 : burst;
            owner->stardust += growth::dust_gain(e.dust.slot, champion, !o.alive, pulse);
        }
        if (mark_magic > 0 && o.alive && owner) {
            dmg_tag_ = {DmgFrom::Skill, key};
            deal_damage(owner, o, std::int32_t(std::min<std::int64_t>(1'000'000, mark_magic) * land_pct / 100),
                        SubElement::Physical, false, false, &e.src);
        }
        if (owner && owner->duelist_era() >= 813 && e.def && !e.auto_shot && o.team != e.team && hp_before > o.hp &&
            (o.kind == UnitKind::Champion || o.kind == UnitKind::Boss || (o.kind == UnitKind::Monster && o.camp_group >= 0))) {
            const bool edge_hit = key == std::uint8_t(Slot::Q) && sweet;
            const int reduction = owner->duelist_era() < 909 ? (edge_hit ? 2000 : 0) : (edge_hit ? 4000 : 2000);
            if (reduction > refunded_ms) {
                owner->proc_ready_ms = std::max(now_ms, owner->proc_ready_ms - (reduction - refunded_ms));
                refunded_ms = reduction;
            }
        }
        if (owner && o.team != e.team && !e.auto_shot) note_hit(o, owner->id, key);  // [U-602] (an autoattack shot: apply_hit)
        if (owner && e.def && !e.copied) {
            skill_hit_resets(*owner, *e.def, o);
            if (active && !o.alive && e.def->kill_mana_pct && owner->stats.resource == ResourceKind::Mana) {
                const auto refund = resolved(*owner, Slot(slot)).cost * e.def->kill_mana_pct;
                owner->res = int(std::min<std::int64_t>(owner->res_max, owner->res + refund));
            }
        }
        if (owner && e.def && ch.reset)  // [U-602] a condition row resets the cooldown
            if (const std::size_t sl = slot_of(*owner, e.def); sl < owner->skill.size()) cd_reset(*owner, *e.def, sl);
        if (e.def && e.def->dispel && (on & kFxDispel) && o.alive && o.team != e.team) dota_dispel(o, e.def->dispel >= 2, false);  // [U-476] strip buffs
        if (owner && e.def && !e.auto_shot && o.team != owner->team && owner->kind == UnitKind::Champion) {  // [U-614] charges, the own bar by skill hits
            gain_charge(*owner, 2 | 4, e.def);
            own_gain(*owner, champions()[std::size_t(owner->champ)].own.per_skill_hit);
        }
        if (chain && o.alive && (!e.def->tether_follow || owner->alive)) {
            const Unit& anchor = e.def->tether_follow ? *owner : o;
            const auto link = linked_sight && !o.st.immune_to(kCcDebuff) ? std::int32_t(e.id) : 0;
            if (link) o.st.tether_sight(now_ms + std::min(e.def->tether_ms, e.def->reveal_ms), e.owner, link);
            tethers.push_back({owner->id, o.id, anchor.ux(), anchor.uy(), e.def->tether_radius, e.def->pull,
                               now_ms + e.def->tether_ms, e.def, tether_damage, e.sub, e.physical, false, e.rank_steps,
                               std::uint8_t(split ? 1 : 0), link, e.copied});
        }
        if (owner && o.team != owner->team && !e.auto_shot) {  // [U-416] passives that trigger on a skill hit
            const DmgTag keep = dmg_tag_;
            const auto* p = owner->skill[std::size_t(Slot::P)];
            const bool spell = e.def && !e.def->summoner && !e.mix_out;
            if (p && p->proc_champion_stack && spell && owner->alive && o.kind == UnitKind::Champion &&
                !o.master && !owner->st.has(StatusKind::Break) && allows(Mech::Stacks)) {
                SkillDef stack{};
                stack.stack_key = p->stack_key;
                stack.stack_value = p->proc_champion_stack * 100;
                lol_add_stack(*owner, stack);
            }
            if (p && p->practice_slot && spell && !o.is_structure() && !owner->st.has(StatusKind::Break) &&
                allows(Mech::Stacks) && key >= std::uint8_t(Slot::Q) && key <= std::uint8_t(Slot::R)) {
                if (key == p->practice_slot && o.alive && owner->practice_count) {
                    const int crit = std::clamp(owner->stats.crit_chance, 0, 10'000);
                    const int ratio = p->practice_ratio * 10'000 + p->practice_crit_ratio * crit;
                    const int extra = int(std::int64_t(owner->practice_count) * ratio / 1'000'000);
                    if (extra > 0) {
                        dmg_tag_ = {DmgFrom::Skill, key};
                        deal_damage(owner, o, extra, SubElement::Physical, false, false, &e.src);
                    }
                }
                const bool mob = o.kind == UnitKind::Minion || o.kind == UnitKind::Monster || o.kind == UnitKind::Boss;
                if ((o.kind == UnitKind::Champion && !o.master) || (mob && key == p->practice_slot && hp_before > 0 && !o.alive))
                    owner->practice_count = std::min(1'000'000, owner->practice_count + 1);
            }
            if (spell && hp_before > 0 && !o.alive && !e.kill_mana_paid && e.def->kill_mana_once &&
                owner->stats.resource == ResourceKind::Mana) {
                const int refund = e.def->kill_mana_once + e.rank_steps * e.def->kill_mana_once_rank;
                owner->res = std::int32_t(std::min<std::int64_t>(owner->res_max, std::int64_t(owner->res) + 100LL * refund));
                e.kill_mana_paid = true;
            }
            const bool passive_hit = !p || ((!p->proc_skill_damage_only || (spell && hp_before > o.hp)) &&
                ((p->proc_also != 2 && !p->proc_dot_hp_bp) || spell) && (!p->proc_skill_slot || (spell && key == p->proc_skill_slot)));
            if (passive_hit) {
                if (p && p->proc_skill_slot) dmg_tag_.slot = key;
                passive_proc(*owner, &o, 2, hp_before);
            }
            dmg_tag_ = keep;
        }
        hit_flags_ = hit_popup_ = 0;
        dmg_tag_ = {};
        // keystone Fuel the Fire: skill hits on champions return 10 % of the cost / 0.5 s cooldown [U-177]
        if (owner && e.def && o.kind == UnitKind::Champion && keystone_on(*owner, KeystoneId::FuelTheFire))
            for (std::size_t sl = 0; sl < owner->skill.size(); ++sl)
                if (owner->skill[sl] == e.def) {
                    if (owner->res_max > 0 && e.def->cost > 0) {
                        const std::int32_t back = e.def->cost * 10;  // 10 % of cost, in hundredths
                        owner->res = std::min(owner->res_max, owner->res + back);
                        keystone_used(*owner, back / 100, &o);
                    } else {
                        refund_cooldown(*owner, sl, 0, 500);  // [U-621]
                        keystone_used(*owner, 1, &o);
                    }
                }
        if (e.def && e.def->kick > 0 && (on & kFxMove) && o.team != e.team && (o.alive || (e.def->kick_bodies & 1))) {  // [U-614] (a body too)
            kick_unit(o, e);
            if (o.alive && o.pulled) wall_stop(o, e, false);
        }
        if (owner) kit_skill_hit(e, *owner, o);  // [sec-roles] [U-614] champion stacks, a heal per champion hit (kit.cpp)
        lol_skill_hit(e, owner, o, sweet, hp_before);  // [U-594][U-614] League: drain, execution, brittle (lol.cpp)
        if (owner) smite_skill_hit(*owner, o, (hp_before - o.hp) / 100);  // [U-690] (sec-smite) Star Strike
        // [fin-bending] [U-312] a hit that killed it: a single-target bolt ends there unless pass_on_kill lets it fly on. (Before, the
        // killed unit was skipped here before stops_at, so every bolt flew on after a kill and pass_on_kill was never asked.)
        const auto killed = [&] {
            if (stops_at(e, o)) e.dead = true;
            return e.dead;
        };
        if (!o.alive && killed()) return;
        if (!o.alive) continue;
        if (e.def && e.def->companion_enemy_ms && owner && e.team != o.team && !o.is_structure() && (on & kFxDamage)) {
            owner->companion_host = o.id;
            owner->companion_until = now_ms + e.def->companion_enemy_ms;
        }
        if (e.def && (on & kFxStats))  // [U-614] stat changes on the unit hit (stolen: I gain them too)
            for (const SkillDef::StatChange& c : e.def->stat_changes)
                if (c.key != StatKey::Count && c.how != 1 && !(o.team != e.team && o.st.immune_to(kCcDebuff) && c.value < 0)) {
                    // ([fin-bending] [U-242][U-739] the skill's stacking rule; one source = the unit, or the skill)
                    add_timed_stat(o, c.key, c.how == 2 ? -std::abs(c.value) : c.value, c.pct, c.ms, c.stacks, e.owner, status_rule(*e.def));
                    if (c.how == 2 && owner && owner->alive) add_timed_stat(*owner, c.key, std::abs(c.value), c.pct, c.ms, c.stacks, o.id, status_rule(*e.def));
                }
        if (owner && e.def && o.team != e.team && !e.auto_shot) dota_skill_hit(*owner, o, *e.def);  // [U-614] skill stealing, mana burn (dota.cpp)
        if (owner && e.def && e.def->summoner == std::uint8_t(Summoner::IceSeeker) && o.team != e.team && !o.still) snowball_hit(*owner, o);  // [sec-modes]
        if (!o.alive && killed()) return;  // ([fin-bending] [U-312])
        if (!o.alive) continue;
        if (owner && e.def && o.kind == UnitKind::Champion && &o != owner) {  // [U-614] gold and XP as skill effects
            if (e.def->gold_give) give_gold(*owner, o, *e.def);
            if (e.def->xp_on_hit && o.team != e.team) give_xp(*owner, e.def->xp_on_hit);
        }
        if (!linked_sight && e.def && e.def->reveal_ms > 0 && o.team != e.team) apply_cc(e.src, e.owner, o, StatusKind::Revealed, e.def->reveal_ms, 0, e.sub);  // [U-614]
        if (e.def && e.def->mark_sides && (on & kFxMark) && o.team != e.team && owner)  // [fin-kits] marks on its sides (vitals)
            put_side_marks(*owner, o, *e.def);
        else if (e.def && e.def->mark && !(e.back && e.def->recall_marks) && !used_mark && (on & kFxMark) && o.team != e.team && e.def->mark_ms > 0)  // [U-622] my mark
        {
            if (e.follow_damage > 0) o.st.damage_mark(now_ms + e.def->mark_ms, e.def->mark, e.owner, e.follow_damage);
            else if (!e.def->recall_marks) o.st.add(StatusKind::Mark, now_ms + e.def->mark_ms, e.def->mark, e.owner);
            else if (owner && slot < owner->ab.size() && owner->ab[slot].mc.casts_used && allows(Mech::Marks)) {
                // A long flight must not consume the mark lifetime. Once the
                // player has recalled, late outbound contacts cannot reopen it.
                const auto until = now_ms + e.def->mark_ms;
                o.st.add(StatusKind::Mark, until, e.def->mark, e.owner);
                owner->ab[slot].mc.window_end_ms = until;
            }
        }
        if (o.alive && e.contact_area && e.def && e.def->mark_haste && e.def->mark_ms && (on & kFxMark)) {
            std::erase_if(o.speed_marks,[&](const Unit::SpeedMark& mark) {
                return mark.until<=now_ms || mark.owner==e.owner;
            });
            o.speed_marks.push_back({e.owner,now_ms+e.def->mark_ms,
                e.def->mark_haste+e.rank_steps*e.def->mark_haste_rank,e.def->mark_haste_ms});
        }
        // [U-524] a grapple caught a unit; a pin needs a wall nearby; sleep may come after a drowsy moment
        // A movement stage may share its definition with a hook recast. Only the hook latches.
        const bool latch = !e.dash && e.def && e.def->grapple && (on & kFxMove);
        if (latch) grapple_hit(e, &o, o.ux(), o.uy());
        const bool wants_pin = e.def && e.def->pin_range > 0;
        if (wants_pin && (on & kFxMove) && o.team != e.team) pin_to_wall(e, o);
        unavoid_cc_ = e.def && e.def->unavoidable_cc;  // [U-588]
        if (!(on & kFxCc)) {  // [U-588] a chance / an evasion took its crowd control
        } else if (cc == StatusKind::Sleep && e.def && e.def->sleep_delay_ms > 0 && o.team != e.team && !o.st.immune_to(kCcHard) && o.kind != UnitKind::Boss && !o.is_structure()) {
            apply_cc(e.src, e.owner, o, StatusKind::Drowsy, e.def->sleep_delay_ms, e.def->drowsy_slow, e.sub);
            o.sleep_at = now_ms + e.def->sleep_delay_ms, o.sleep_ms = cc_ms, o.sleep_val = cc_val, o.sleep_src = e.owner;
        } else if (!wants_pin && !(e.def && e.def->cc_sweet_only && !sweet)) {  // [U-539]
            apply_cc(e.src, e.owner, o, cc, cc_ms, cc_val, e.sub, e.def ? status_rule(*e.def) : StackRule{});  // ([U-739] its stacking rule)
            if (e.def && cc == StatusKind::Slow && e.def->slow_step_ms && o.team != e.team) {
                const int delta = e.def->slow_step + e.rank_steps * e.def->slow_step_rank;
                const int ms = o.st.progress_slow(e.owner, now_ms, e.def->slow_step_ms, delta, cc_val);
                if (ms && e.def->slow_attack_pct && (on & kFxStats) && o.kind == UnitKind::Champion) {
                    const auto ratio = e.def->slow_attack_pct;
                    add_timed_stat(o, StatKey::AttackSpeed, -cc_val*ratio, true, ms, 1, e.owner, status_rule(*e.def));
                    for (auto& stat : o.tstats)
                        if (stat.key == StatKey::AttackSpeed && stat.value < 0 && stat.pct &&
                            stat.source == e.owner && stat.until == now_ms + ms) stat.slow_ratio = std::uint8_t(ratio);
                }
            }
            // [avl-b2] [U-719] a second crowd control on every hit (cc2 / cc2_ms; a chain keeps its cc2 for the pull, cards for the picked card)
            if (e.def && e.def->cc2 != StatusKind::Count && e.def->cc2_ms > 0 && !e.def->tether_ms && !e.def->cycle_ms && o.alive && o.team != e.team)
                apply_cc(e.src, e.owner, o, e.def->cc2, e.def->cc2_ms, e.def->fuse_attach == 2 ? e.cc_val : 0, e.sub, status_rule(*e.def));
        }
        unavoid_cc_ = false;
        if (latch && !e.pierce) {  // Stop after delivering the hook's own crowd control.
            e.dead = true;
            return;
        }
        // [U-241] water soaks, fire dries
        if (fire_family(e.sub)) {
            if (e.sub != SubElement::Lightning) dry(o);  // ([U-286][U-508] water conducts lightning: it stays wet)
        } else if (e.sub == SubElement::Water || e.sub == SubElement::Mud || e.sub == SubElement::Blood)
            o.st.add(StatusKind::Wet, now_ms + (o.kind == UnitKind::Champion && champions()[std::size_t(o.champ)].element == Element::Water
                                                  ? elements::kWetWaterbenderMs : elements::kWetMs), 0, e.owner);
        if (e.sub == SubElement::Ice && o.st.has(StatusKind::Swimming))  // [U-190] ice on a swimmer = icing stun
            apply_cc(e.src, e.owner, o, StatusKind::Frozen, 600, 0);
        if (const MixFxDef& mf = kMixFx[std::size_t(e.mix_fx)]; mf.cc != StatusKind::Count && o.team != e.team && (on & kFxCc))
            apply_cc(e.src, e.owner, o, mf.cc, mf.cc_ms, mf.cc_val);  // [U-640] what the meeting spread (burn, slow, blind, stun)
        if (owner && has_passive(*owner, PassiveId::InnerFlame) && e.damage > 0 && !e.auto_shot)  // ([U-614] skill hits only)
            apply_cc(e.src, e.owner, o, StatusKind::Burn, 2'000, 1'500);
        if (!(e.def && e.def->fuse_attach == 2 && e.target == o.id) &&
            e.knock + ch.knock != 0 && (on & kFxMove) && !(e.def && e.def->cc_sweet_only && !sweet)) {
            std::int32_t kx = e.ux() - e.dir.x * 60 / kOne, ky = e.uy() - e.dir.y * 60 / kOne;
            if (e.def && e.def->knock_from == 1 && (o.ux() != e.ux() || o.uy() != e.uy())) kx = e.ux(), ky = e.uy();  // [U-614] out from the middle
            if (e.def && e.def->knock_from == 2 && owner && (o.ux() != owner->ux() || o.uy() != owner->uy())) kx = owner->ux(), ky = owner->uy();  // away from me
            if (e.def && e.def->base_dirs && e.def->knock_from == 0) kx = o.ux() - e.dir.x * 60 / kOne, ky = o.uy() - e.dir.y * 60 / kOne;  // straight the base way
            if (e.kind == FxKind::Wave && e.def && e.def->wave_wall_ms && !o.st.immune_to(kCcDisplace)) {
                // Carry a caught body forward past the final wall, even when
                // the trailing edge catches it behind the caster.
                const auto ahead = (std::int64_t(o.ux()-e.ux())*e.dir.x + std::int64_t(o.uy()-e.uy())*e.dir.y) / kOne;
                const int distance = std::max(e.knock + ch.knock, int(e.travel_left/kSub + e.radius + move_reach(o) + 32 - ahead));
                const int speed = std::max(1200, int(e.def->speed) * 2);
                pull_toward(o, o.ux()+int(std::int64_t(e.dir.x)*distance/kOne),
                               o.uy()+int(std::int64_t(e.dir.y)*distance/kOne), distance, 0, speed, e.owner);
                if (o.pulled) o.pull_over |= kCollUnit | kCollWall;
            } else if (knock(o, kx, ky, e.knock + ch.knock, e.owner) && e.def) wall_stop(o, e, true);  // [U-614]
        }
        if (e.def && e.def->carry_ms > 0 && (on & kFxMove) && owner && o.team != owner->team) carry(o, *owner, e.def->carry_ms);  // [U-614]
        if (e.def && e.def->pull_to && e.def->pull > 0 && e.def->tether_ms == 0 && (on & kFxMove) && o.team != e.team && !(e.def->cc_sweet_only && !sweet)) {  // [U-600]
            if (e.def->pull_to == 1 && owner)
                pull_toward(o, owner->ux(), owner->uy(), e.def->pull, move_reach(*owner) + move_reach(o), e.def->grapple_speed, e.owner);  // ([U-761])
            else if (e.def->pull_to == 2)
                pull_toward(o, e.ux(), e.uy(), e.def->pull, 0, e.def->grapple_speed, e.owner);
            else if (e.def->pull_to == 3 && owner)  // [U-614]
                flip_over(o, *owner, e.def->pull, e.def->grapple_speed, e.owner, e.def->flip_ms,
                          e.def->ground_root_ms + e.rank_steps * e.def->ground_root_ms_rank);
            if (e.def->pull_to != 3 && o.pulled) wall_stop(o, e, false);  // [U-614]
        }
        // [X-58] lightning chains through the connected shallow water the target stands in
        if (e.sub == SubElement::Lightning)
            for (Unit* w : in_linked_water(o, e.team))
                if (!already_hit(e, w->id)) {
                    mark_hit(e, w->id);
                    dmg_tag_ = {DmgFrom::Chain};
                    deal_damage(owner, *w, dmg / 2, e.sub, false, false, &e.src);
                    dmg_tag_ = {};
                }
        if (stops_at(e, o)) {
            e.dead = true;
            return;
        }
    }
}

// [U-312] does this unit stop it? a kill may let it fly on (per skill and category)
bool World::stops_at(const Effect& e, const Unit& o) const {
    if (e.def && e.def->hit_limit && !e.contact_area && e.nhit >= e.def->hit_limit) return true;
    if (e.pierce || (e.kind != FxKind::Bolt && e.kind != FxKind::Boulder)) return false;
    const std::uint16_t cat = cat_bit(o.category());
    const std::uint16_t stops = e.def && e.def->stop_on ? e.def->stop_on : kAllCategories;
    return (stops & cat) && !(!o.alive && e.def && (e.def->pass_on_kill & cat));
}

// [U-658] lava burns everyone it touches: its caster and allies too, by the rule lava_friendly_pct (the caster's champion's value).
// Not buildings, not autoattack shots (they hit enemies only). Not the caster by lava that leaves the hand or goes with them (a
// bolt, a wave, a cone, a dash, a ring around them, a trail behind them): lava lying on the ground (a field, a blast, a pool)
// burns them too.
std::int32_t World::own_lava_pct(std::uint32_t maker) const {
    const Unit* m = find(maker);
    return rule_value(RuleKey::LavaFriendly, m && m->kind == UnitKind::Champion ? m->champ : -1);
}

bool World::lava_hurts_own(const Effect& e, const Unit& o) const {
    if (e.sub != SubElement::Lava || e.ally || e.auto_shot || e.team == Team::Neutral || o.team != e.team || o.is_structure()) return false;
    const bool from_hand = (e.kind != FxKind::Field && e.kind != FxKind::Burst) || e.dash || (e.def && (e.def->follow || e.def->trail_ms > 0));
    return !(o.id == e.owner && from_hand) && own_lava_pct(e.owner) > 0;
}

// [U-658] own / allied lava on o: its damage (+ its % health part) and its burn, × lava_friendly_pct; no other crowd control,
// no knock-back, marks or on-hit effects. The death recap names its maker, but they are no attacker: no kill, assist, gold or
// statistics for anyone (World::apply_hit, on_kill)
void World::lava_on_own(const Effect& e, Unit* owner, Unit& o) {
    const std::int64_t pct = own_lava_pct(e.owner);
    const std::int64_t dmg = (e.damage + (e.def ? pct_hp_part(*e.def, o) / 100 : 0)) * pct / 10'000;
    dmg_tag_ = {e.mix_out ? DmgFrom::Combo : DmgFrom::Skill};
    if (owner && e.def)
        if (const std::size_t sl = slot_of(*owner, e.def); sl < owner->skill.size()) dmg_tag_.slot = std::uint8_t(sl);
    own_lava_ = true;
    deal_damage(owner, o, std::int32_t(dmg), e.sub, e.physical, false, &e.src);
    own_lava_ = false;
    dmg_tag_ = {};
    if (e.cc == StatusKind::Burn && o.alive) apply_cc(e.src, e.owner, o, StatusKind::Burn, e.cc_ms, std::int32_t(std::int64_t(e.cc_val) * pct / 10'000), e.sub);
}

// [U-510] the hitbox changes with time: straight lines between the skill's keys, over its life or in a loop
// ([U-726] the same script code as the client's look: script_q, hit_pose and posed in game/fx_script.cpp)
void World::animate_hitbox(Effect& e) {
    const SkillDef& d = *e.def;
    const HitPose pose = hit_pose(d, script_q(d, now_ms, e.born_ms, e.end_ms, e.travel_total, e.travel_left));
    FxScript base;  // the cast's resolved numbers, before the keys
    base.radius = e.base_radius, base.width = e.base_width, base.length = e.base_length, base.dir = e.base_dir;
    const FxScript now = posed(base, pose);
    e.radius = now.radius, e.width = now.width, e.length = now.length, e.dir = now.dir;
    const std::int64_t fwd = pose.fwd;
    if (fwd != e.key_fwd) {
        const std::int64_t step = fwd - e.key_fwd;
        e.x += std::int32_t(e.base_dir.x * step / kOne * kSub);
        e.y += std::int32_t(e.base_dir.y * step / kOne * kSub);
        e.key_fwd = std::int32_t(fwd);
    }
}

// [U-562] natural lightning: in each stormy place (and at its mirror point) a strike now and then — a random place inside,
// a random side it comes from; first a warning on the ground (0.8 s), then it hits everyone there (not the jungle's monsters)
void World::step_storms() {
    const MapDef& m = cur_map();
    const std::size_t n = m.storms.size() * 2;
    if (n == 0) return;
    const std::int64_t every = std::max(1'000, m.storm_every_ms);
    if (storm_next_.size() != n) {
        storm_next_.assign(n, 0);
        for (auto& t : storm_next_) t = now_ms + every / 2 + std::int64_t(random() % std::uint32_t(every));
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (now_ms < storm_next_[i]) continue;
        storm_next_[i] = now_ms + every / 2 + std::int64_t(random() % std::uint32_t(every));  // half to one and a half times the average
        const CellPt c = i % 2 == 0 ? m.storms[i / 2] : mirror(m.storms[i / 2]);
        const std::int64_t R = std::int64_t(m.storm_radius) * kCellUnits;
        std::int64_t ox = 0, oy = 0;  // a random point in the disc (integers only: a replay strikes the same on every machine)
        for (int tries = 0; tries < 8; ++tries) {
            ox = std::int64_t(random() % std::uint32_t(2 * R + 1)) - R, oy = std::int64_t(random() % std::uint32_t(2 * R + 1)) - R;
            if (ox * ox + oy * oy <= R * R) break;
        }
        const std::int32_t px = std::int32_t(c.first * kCellUnits + kCellUnits / 2 + ox), py = std::int32_t(c.second * kCellUnits + kCellUnits / 2 + oy);
        if (px < 0 || py < 0 || px >= kMapUnits || py >= kMapUnits) continue;
        Effect e{};
        e.team = Team::Neutral;
        e.owner = 0;
        e.kind = FxKind::Burst;
        e.sub = SubElement::Lightning;
        e.flow = flow_of(e.sub);
        e.x = px * kSub, e.y = py * kSub;
        e.dir = dir_of(std::int64_t(random() % 2001) - 1000, std::int64_t(random() % 2001) - 1000);  // the side it comes from
        if (e.dir.x == 0 && e.dir.y == 0) e.dir = Dir{kOne, 0};
        e.radius = 120;
        e.damage = std::int32_t(110 + now_ms / 60'000 * 8);  // a little stronger as the match goes on
        e.cc = StatusKind::Stun, e.cc_ms = 400;
        e.arm_ms = now_ms + 800;
        e.end_ms = e.arm_ms + 450;  // (seen a moment longer; it hits once, when it lands)
        spawn_fx(e);
    }
}

// [U-638] eruptions: each volcano (and its mirror) erupts now and then (the map's rules: on / off, how often on average). Burning
// rocks fall on its slopes, one after another at random places between the mountain's foot and a little past its edge; each
// is marked on the ground first, then it hits and burns everyone there (not the jungle's monsters). The server's numbers only.
void World::step_eruptions() {
    const std::vector<MapPlace>& vs = map_places(PlaceKind::Volcano);
    if (erupt_next_.size() != vs.size()) {  // (the first tick: the rules do not change during a match)
        const MapRules r = cur_rules();
        erupt_every_ms_ = r.eruptions ? std::int64_t(r.eruption_every_s) * 1'000 : 0;
        erupt_next_.assign(vs.size(), 0);
        for (auto& t : erupt_next_) t = now_ms + erupt_every_ms_ / 2 + (erupt_every_ms_ > 0 ? std::int64_t(random() % std::uint32_t(erupt_every_ms_)) : 0);
    }
    if (erupt_every_ms_ <= 0) return;
    for (std::size_t i = 0; i < vs.size(); ++i) {
        if (now_ms < erupt_next_[i]) continue;
        erupt_next_[i] = now_ms + erupt_every_ms_ / 2 + std::int64_t(random() % std::uint32_t(erupt_every_ms_));
        const CellPt c = vs[i].mirror ? mirror(vs[i].at) : vs[i].at;
        const std::int64_t cx = c.first * kCellUnits + kCellUnits / 2, cy = c.second * kCellUnits + kCellUnits / 2;
        const std::int64_t lo = std::int64_t(vs[i].radius) * kCellUnits * 45 / 100, hi = std::int64_t(vs[i].radius) * kCellUnits * 105 / 100;
        for (int k = 0; k < elements::kEruptionRocks; ++k) {
            std::int64_t ox = 0, oy = hi;  // a random point of the ring (integers only: a replay erupts the same on every machine)
            for (int tries = 0; tries < 12; ++tries) {
                ox = std::int64_t(random() % std::uint32_t(2 * hi + 1)) - hi, oy = std::int64_t(random() % std::uint32_t(2 * hi + 1)) - hi;
                if (ox * ox + oy * oy >= lo * lo && ox * ox + oy * oy <= hi * hi) break;
            }
            const std::int64_t px = cx + ox, py = cy + oy;
            if (px < 0 || py < 0 || px >= kMapUnits || py >= kMapUnits) continue;
            Effect e{};
            e.team = Team::Neutral;
            e.owner = 0;
            e.kind = FxKind::Burst;
            e.sub = SubElement::Lava;
            e.flow = flow_of(e.sub);
            e.x = std::int32_t(px) * kSub, e.y = std::int32_t(py) * kSub;
            e.dir = dir_of(ox, oy);  // flung out of the crater
            if (e.dir.x == 0 && e.dir.y == 0) e.dir = Dir{kOne, 0};
            e.radius = elements::kEruptionRockRadius;
            e.damage = std::int32_t(120 + now_ms / 60'000 * 8);  // a little stronger as the match goes on
            e.cc = StatusKind::Burn, e.cc_ms = elements::kEruptionBurnMs, e.cc_val = elements::kEruptionBurn;
            e.arm_ms = now_ms + elements::kEruptionWarnMs + k * elements::kEruptionGapMs;
            e.end_ms = e.arm_ms + 450;
            spawn_fx(e);
        }
    }
}

// [U-686] a drawn skill's head this tick: along the mouse's way (its points, oldest first). draw_speed 1: at the skill's own speed, it never
// stops (past the last point it goes on straight until the mouse draws more); 2: as far as the mouse went, at most draw_cap a second (0:
// the skill's speed), and to the cursor itself: it waits where the mouse rests. It turns with the way; the distance comes off its travel.
// When the drawing ends it flies on the way it faces at its own speed.
void World::follow_drawn(Effect& e, Unit& by) {
    const SkillDef& d = *e.def;
    const bool fixed = d.draw_speed == 1;
    const std::int32_t step = e.draw_step;
    std::int64_t budget = std::min<std::int64_t>(e.travel_left, fixed ? step : std::int64_t(d.draw_cap > 0 ? d.draw_cap : std::max<std::int32_t>(d.speed, 1)) * kSub / cfg.tick_hz);
    std::int64_t moved = 0;
    auto& way = by.steer_path;
    while (budget > 0 && (!way.empty() || !fixed)) {
        const auto [px, py] = way.empty() ? std::pair{by.steer_x, by.steer_y} : way.front();
        const std::int64_t dx = std::int64_t(px) * kSub - e.x, dy = std::int64_t(py) * kSub - e.y, dist = isqrt(dx * dx + dy * dy);
        if (dist > budget) {
            e.dir = dir_of(dx, dy);
            e.x += std::int32_t(dx * budget / dist), e.y += std::int32_t(dy * budget / dist), moved += budget, budget = 0;
            break;
        }
        if (dist > 0) e.dir = dir_of(dx, dy);
        e.x += std::int32_t(dx), e.y += std::int32_t(dy), moved += dist, budget -= dist;
        if (way.empty()) break;  // (at the cursor: it waits)
        way.erase(way.begin());
    }
    if (fixed && budget > 0) {  // a fixed speed: the rest straight on
        e.x += std::int32_t(std::int64_t(e.dir.x) * budget / kOne), e.y += std::int32_t(std::int64_t(e.dir.y) * budget / kOne), moved += budget;
    }
    e.vx = std::int32_t(std::int64_t(e.dir.x) * step / kOne), e.vy = std::int32_t(std::int64_t(e.dir.y) * step / kOne);
    e.travel_left -= std::int32_t(moved);
}

namespace {
struct PursuitStep {
    Dir dir;
    std::int32_t dx, dy, remaining;
};

// All distances are sub-units. Turning never renews the travel allowance.
// Snap only if the target is reachable in this tick and within the budget.
constexpr PursuitStep pursuit_step(std::int64_t dx, std::int64_t dy, int step, int budget) {
    const auto dir = dir_of(dx, dy);
    const int move = std::min(step, budget);
    if (dx * dx + dy * dy <= std::int64_t(move) * move)
        return {dir, int(dx), int(dy), 0};
    return {dir, int(std::int64_t(dir.x) * move / kOne), int(std::int64_t(dir.y) * move / kOne), budget - move};
}

static_assert([] {
    SkillDef skill{};
    skill.kind = SkillKind::Dash;
    skill.targeted = true;
    skill.dash_target_only = 1;
    skill.target_side = 0;
    skill.pass_units = true;
    if (pursuit_dash(skill) || dash_passes_terrain(skill) || dash_passes_units(skill) != kAllCategories) return false;
    skill.dash_pursuit = 1;
    if (!pursuit_dash(skill)) return false;
    skill.targeted = false;
    if (pursuit_dash(skill)) return false;
    skill.targeted = true;
    skill.dash_landing = 1;
    if (pursuit_dash(skill)) return false;
    // A turn and a reversal cost the same as continuing straight.
    constexpr auto straight = pursuit_step(1200, 0, 100, 1200);
    constexpr auto sideways = pursuit_step(0, 300, 100, straight.remaining);
    constexpr auto reverse = pursuit_step(-500, 0, 100, sideways.remaining);
    constexpr auto close = pursuit_step(3, -4, 100, 5);
    constexpr auto limit = pursuit_step(5000, 0, 100, 7);
    return straight.dx == 100 && sideways.dy == 100 && reverse.dx == -100 && reverse.remaining == 900 &&
           close.dx == 3 && close.dy == -4 && close.remaining == 0 && limit.dx == 7 && limit.remaining == 0;
}());
}  // namespace

void World::discharge_field(Effect& e) {
    Unit* owner = find(e.owner);
    if (!owner || !owner->alive || e.dead) return;
    e.discharge = true;
    e.x = owner->x;
    e.y = owner->y;
    e.nhit = 0;
    e.kind = FxKind::Burst;
    e.damage = 20 + 15 * std::min(int(e.rank_steps), 4) +
               int(std::max(0,owner->stats.health.bonus) * 7LL / 10000);
    effect_hits(e);
    owner = find(e.owner);
    if (!owner || !owner->alive || !e.recoverable) return;
    bool full = false, small = false;
    for (int i=0; i<e.nhit; ++i) {
        const Unit* target = find(e.hit[std::size_t(i)]);
        if (!target || target->team == e.team || target->ward || target->is_structure()) continue;
        if (target->kind == UnitKind::Champion || target->kind == UnitKind::Boss ||
            (target->kind == UnitKind::Monster && growth::monster_size(*target) != MonsterSize::Small))
            full = true;
        else small = true;
    }
    if (full || small) heal(*owner,full ? e.recoverable : e.recoverable/2,owner);
}

void World::step_effects() {
    std::erase_if(shot_contacts, [&](const ShotContact& hit) { return hit.until_ms <= now_ms; });
    step_volleys();
    step_trails();  // [U-614]
    for (Effect& e : fx)  // [U-556] a ring that goes with its caster
        if (e.def && e.def->follow && !e.dead)
            if (const Unit* o = find(e.owner); o && o->alive) e.x = o->x, e.y = o->y;
    for (const Effect& e : fx) {  // [U-561] twisting ground: enemies standing on it are carried round its middle and drawn in
        if (e.dead || !e.def || (e.def->twist == 0 && e.dust.slot != Slot::E) || now_ms < e.arm_ms) continue;
        if (e.dust.slot == Slot::E && now_ms >= e.end_ms) continue;
        const std::int64_t turn = std::int64_t(e.def->twist) * 1144 / cfg.tick_hz;  // radians a tick, Q16 (π / 180 · 65 536 ≈ 1144)
        const std::int64_t in = std::int64_t(e.def->twist_in) * kSub / cfg.tick_hz;
        const std::int64_t R = std::int64_t(e.radius) * kSub;
        for (Unit& u : units) {
            if (!u.alive || u.team == e.team || u.is_structure() || u.kind == UnitKind::Boss || u.st.immune_to(kCcDisplace)) continue;
            if (e.dust.slot == Slot::E && (u.ward || u.world_object == Innate::SunDisc || growth::monster_size(u) == MonsterSize::Epic || !targetable(u))) continue;
            const std::int64_t dx = std::int64_t(u.x) - e.x, dy = std::int64_t(u.y) - e.y;
            const std::int64_t d = isqrt(dx * dx + dy * dy);
            if (d == 0 || d > R) continue;
            std::int64_t nx = dx - dy * turn / 65'536, ny = dy + dx * turn / 65'536;
            const std::int64_t l = std::max<std::int64_t>(1, isqrt(nx * nx + ny * ny)), nd = std::max<std::int64_t>(0, d - in);
            nx = nx * nd / l, ny = ny * nd / l;
            const std::int32_t tx = std::int32_t(e.x + nx), ty = std::int32_t(e.y + ny);
            if (walkable_at(u, tx, ty)) u.x = tx, u.y = ty;
        }
    }
    fx.reserve(fx.size() + 256);  // scorch() / glow may add effects while we hold references
    const std::size_t n = fx.size();  // effects spawned this tick start next tick
    for (std::size_t i = 0; i < n; ++i) {
        Effect& e = fx[i];
        if (e.dead) continue;
        if (e.def && e.def->fuse_attach && !e.visual_only && !e.next_tick_ms &&
            (e.kind == FxKind::Bolt || e.kind == FxKind::Burst)) {
            step_fuse(e);
            continue;
        }
        if (e.visual_only) {
            if (e.kind == FxKind::Burst && e.target && e.def) {
                const Unit* focus = find(e.target);
                if (!focus || !focus->alive ||
                    (e.def->mark_arm_ms && !focus->st.has_from(StatusKind::Mark, e.owner, e.def->mark)) ||
                    (e.def->ally_cc == StatusKind::Shield && !focus->st.has(StatusKind::Shield))) {
                    e.dead = true;
                    continue;
                }
                e.x = focus->x;
                e.y = focus->y;
            }
            if (e.kind==FxKind::Bolt && e.def && (e.def->lob_speed || e.def->lob_ms) && e.end_ms>e.born_ms) {
                const auto left = std::max<std::int64_t>(0,e.end_ms-now_ms);
                const int from_x = e.x, from_y = e.y;
                e.x=e.landing_x-int(left*e.vx/(e.end_ms-e.born_ms));
                e.y=e.landing_y-int(left*e.vy/(e.end_ms-e.born_ms));
                if (e.def->path_sight_step) lob_path_vision(e,from_x,from_y);
            }
            e.dead = now_ms >= e.end_ms;
            continue;
        }
        if (e.contact_area && e.impact_target && (e.delayed_control || e.kind==FxKind::Field)) {
            const auto* focus=find(e.impact_target);
            const bool alive=focus && focus->alive;
            if (alive) e.x=focus->x,e.y=focus->y;
            if (e.delayed_control) {
                if (now_ms<e.arm_ms && alive) continue;
                e.arm_ms=now_ms; e.end_ms=now_ms+360;
                const auto shape=shape_of(e);
                for (auto& target:units)
                    if (target.team!=e.team && target.alive && !target.ward && !target.is_structure() &&
                        targetable(target) && reaches(e,target) && touches(shape,hitbox(target)) &&
                        (!e.def->hits || (e.def->hits & cat_bit(target.category()))))
                        apply_cc(e.src,e.owner,target,e.cc,e.cc_ms,e.cc_val,e.sub,status_rule(*e.def));
                e.visual_only=true;
                continue;
            }
        }
        if (!e.contact_area && e.def && e.def->impact_sight && e.def->impact_sight_ms &&
            (e.kind==FxKind::Burst || e.kind==FxKind::Field) &&
            now_ms >= (e.def->area_sight_delay_ms ? e.born_ms + e.def->area_sight_delay_ms : e.arm_ms) &&
            !e.trap && !e.impact_target) {
            obj_.vision.push_back({e.team,e.ux(),e.uy(),e.def->impact_sight,now_ms+e.def->impact_sight_ms});
            e.impact_target=e.owner;
            if (!e.damage && e.cc==StatusKind::Count && !e.knock && !e.def->ally_cc_ms) {
                e.visual_only=true;
                continue;
            }
        }
        if (e.def && e.def->nkeys) animate_hitbox(e);  // [U-510]
        if (e.kind == FxKind::Field && e.def && e.def->recovery_field) {
            const Unit* owner = find(e.owner);
            if (!owner || !owner->alive) { e.dead = true; continue; }
            if (e.discharge || now_ms >= e.end_ms) {
                discharge_field(e);
                e.dead = true;
                continue;
            }
        }
        if (now_ms >= e.end_ms) {
            // ([U-508] only one that never went off: a burst that hit nobody could hit a second time when it ended)
            if (e.kind == FxKind::Burst && e.nhit == 0 && e.next_tick_ms == 0 && now_ms >= e.arm_ms &&
                !(e.def && e.def->area_entry_ms)) effect_hits(e);
            e.dead = true;  // ([U-514] its embers: World::step, when dead effects are dropped)
            continue;
        }
        // homing autoattacks / tower shots
        if (e.kind == FxKind::Auto || e.kind == FxKind::TowerShot) {
            Unit* t = find(e.target);
            if (!t || !t->alive) {
                e.dead = true;
                continue;
            }
            const std::int64_t dx = t->x - e.x, dy = t->y - e.y;
            const std::int64_t d = isqrt(dx * dx + dy * dy);
            const std::int64_t sp = std::int64_t(e.length) * kSub / cfg.tick_hz;
            if (d <= sp || touches(shape_of(e), hitbox(*t))) {
                Unit* owner = find(e.owner);
                if (t->st.has(StatusKind::Reflect) && owner && owner->alive && owner->team != t->team) {  // [U-614] it flies back at the attacker
                    e.target = owner->id, e.owner = t->id, e.team = t->team, e.src = t->stats;
                    e.missed = false;  // ([U-696] a new shot: an uphill miss rolled when it left was the attacker's)
                    continue;
                }
                if (e.only_damage) {  // [U-694] a companion's on-attack bolt: its damage only (no autoattack hit, no on-hit effects)
                    const DmgTag keep = dmg_tag_;
                    dmg_tag_ = {DmgFrom::Passive};
                    deal_damage(owner, *t, e.damage, e.sub, e.physical, false, &e.src);
                    dmg_tag_ = keep;
                    e.dead = true;
                    continue;
                }
                auto_armed_ = e.armed;  // [U-694] what its on-attack counting armed
                const bool landed = !e.missed && land_auto(owner, *t, e.damage, e.sub, e.physical, e.crit, &e.src, e.attack_bonus);
                auto_armed_ = 0;
                if (!landed) {  // [U-476] evaded ([U-614] kit.cpp: damage, on-hit, Frostbite)
                    e.dead = true;
                    continue;
                }
                if (e.cc != StatusKind::Count && t->alive) apply_cc(e.src, e.owner, *t, e.cc, e.cc_ms, e.cc_val, e.sub);  // [U-614] an empowered one's cc
                if (owner && owner->kind == UnitKind::Champion) {
                    if (has_passive(*owner, PassiveId::Static)) {  // [X-58] autos chain on water
                        e.sub = SubElement::Lightning;
                        e.damage = e.damage / 2;
                        e.cc = StatusKind::Count;
                        mark_hit(e, t->id);
                        for (Unit* w : in_linked_water(*t, e.team)) deal_damage(owner, *w, e.damage, SubElement::Lightning, false, false, &e.src);
                    }
                }
                e.dead = true;
                continue;
            }
            e.x += std::int32_t(dx * sp / d);
            e.y += std::int32_t(dy * sp / d);
            continue;
        }
        if (e.kind == FxKind::Cone && e.def && e.def->nkeys) {  // [U-510] a cone that changes with time goes on hitting what it reaches (once each)
            effect_hits(e);
            continue;
        }
        if (e.kind == FxKind::Dropped) {  // [U-599]
            step_dropped(e);
            continue;
        }
        if (e.kind == FxKind::Barrier) {  // [U-614]
            step_barrier(e);
            continue;
        }
        if (e.kind == FxKind::Orb) {  // [U-614]
            step_orb(e);
            continue;
        }
        if (e.kind == FxKind::Steam || e.kind == FxKind::Cone) continue;  // visual / already resolved
        if (e.kind == FxKind::Heal) continue;
        if (e.kind == FxKind::Burst && e.trap) {
            if (e.def && now_ms < e.born_ms+e.def->lob_ms) continue;  // [U-614] a trap: the first enemy that touches it sets it off
            if (e.def && now_ms < e.born_ms + e.def->trap_arm_ms) continue;  // [sec-vision] still arming
            const Shape sh = shape_of(e);
            const Poly pl = script_poly(script_of(e));
            for (const Unit& o : units)
                if (o.alive && o.team != e.team && o.team != Team::Neutral && !o.is_structure() && !o.flying() && targetable(o) &&
                    (e.def && e.def->trap_trigger_radius ? touches(hitbox(o), Circle{e.ux(),e.uy(),e.def->trap_trigger_radius}) :
                     geo_is_poly(Geo(e.geo)) ? touches(pl, hitbox(o)) : touches(sh, hitbox(o)))) {
                    e.trap = false;
                    e.arm_ms = now_ms + (e.def ? e.def->delay_ms : 0);
                    e.end_ms = e.arm_ms + 300;
                    break;
                }
            continue;
        }
        if (e.kind == FxKind::Burst) {
            // [U-579] a steered blast (control 1): its mark follows the cursor while the key is held, until it hits the ground
            // (speed = the skill's speed, 600 if none; never farther than its range from the caster)
            if (now_ms < e.arm_ms && e.def && e.def->control == 1)
                if (const Unit* so = find(e.owner); so && steering(*so, e.def)) {
                    const std::int64_t dx = so->steer_x - e.ux(), dy = so->steer_y - e.uy(), d = isqrt(dx * dx + dy * dy);
                    const std::int64_t move = std::min<std::int64_t>(std::int64_t(e.def->speed > 0 ? e.def->speed : 600) * kSub / cfg.tick_hz, d * kSub);
                    const std::int32_t nx = e.x + std::int32_t(d > 0 ? dx * move / d : 0), ny = e.y + std::int32_t(d > 0 ? dy * move / d : 0);
                    const std::int64_t reach = std::max(e.def->range, 1);
                    if (dist2(nx / kSub, ny / kSub, so->ux(), so->uy()) <= reach * reach) e.x = nx, e.y = ny;
                }
            if (now_ms >= e.arm_ms && e.nhit == 0 && e.next_tick_ms == 0) {
                if (e.def && (e.def->area_entry_ms || e.def->area_shield_ms)) {
                    const auto& d = *e.def;
                    const auto area = shape_of(e);
                    const auto polygon = script_poly(script_of(e));
                    auto inside = [&](const Unit& unit) {
                        return geo_is_poly(Geo(e.geo)) ? touches(polygon,hitbox(unit)) : touches(area,hitbox(unit));
                    };
                    auto* caster = find(e.owner);
                    const bool entered = caster && caster->alive && inside(*caster);
                    if (d.area_entry_ms && !entered) {
                        // Until entry, maintain only a short slow on current
                        // occupants. Expiry without entry never fires the stun.
                        if (d.area_slow_pct)
                            for (auto& target : units)
                                if (target.team != e.team && target.alive && !target.ward && !target.is_structure() &&
                                    targetable(target) && reaches(e,target) && inside(target) &&
                                    !target.st.has_from(StatusKind::Slow,e.owner,d.area_slow_pct))
                                    apply_cc(e.src,e.owner,target,StatusKind::Slow,100,d.area_slow_pct,e.sub,status_rule(d));
                        continue;
                    }
                    if (entered && d.area_shield_ms) {
                        const auto raw = (d.area_shield + d.area_shield_rank*e.rank_steps)*100LL +
                            std::int64_t(std::max(0,e.src.ability_power))*d.area_shield_ap/100 +
                            std::int64_t(caster->stats.health.total())*d.area_shield_hp_bp/10'000;
                        const int shield = lol_given_shield(caster,sorcery::support(*this,*caster,*caster,d,
                            int(std::clamp<std::int64_t>(raw,0,100'000'000))),caster);
                        if (shield > 0) {
                            caster->st.add(StatusKind::Shield,now_ms+d.area_shield_ms,shield,e.owner,status_rule(d));
                            caster->shield_sub = std::uint8_t(e.sub);
                            caster->stat_shielding += shield/100;
                        }
                    }
                    if (d.area_entry_ms) e.end_ms = now_ms + 300;
                }
                e.next_tick_ms = now_ms;
                effect_hits(e);
                if (e.def && targeted_flip(*e.def)) continue;
                if (e.sub == SubElement::Steam) steam_cloud(e.ux(), e.uy(), e.radius, 3'000);  // [X-57]
                if (e.sub == SubElement::Ice) freeze_water(e.ux(), e.uy(), e.radius, 6'000);     // [U-188]
                scorch(e);                                                                       // [U-227][U-244]
                if (e.sub == SubElement::Lava) lava_pool(e.ux(), e.uy(), e.radius * 2 / 3, 6'000, e.owner);  // ([U-658] it burns as its maker's)
            }
            continue;
        }
        if (e.kind == FxKind::Field) {
            if (e.dust.slot == Slot::Q && !growth::beam_owner(e, find(e.owner))) {
                e.dead = true;
                continue;
            }
            // [fin-kits] a steered beam (a Field shaped as a line, control 1): it turns toward its caster's cursor while the key is held
            if (e.def && e.def->control == 1 && e.length > 0)
                if (const Unit* so = find(e.owner); so && steering(*so, e.def)) {
                    const Dir want = dir_of(std::int64_t(so->steer_x) - e.ux(), std::int64_t(so->steer_y) - e.uy());
                    const std::int64_t dot = (std::int64_t(e.dir.x) * want.x + std::int64_t(e.dir.y) * want.y) / kOne;
                    if (want.x || want.y) {
                        if (dot < kOne - e.def->steer_turn / 8) {
                            const std::int64_t cross = std::int64_t(e.dir.x) * want.y - std::int64_t(e.dir.y) * want.x;
                            const std::int64_t sn = cross >= 0 ? e.def->steer_turn : -e.def->steer_turn, cs = kOne - sn * sn / (2 * kOne);
                            e.dir = dir_of((e.dir.x * cs - e.dir.y * sn) / kOne, (e.dir.x * sn + e.dir.y * cs) / kOne);
                        } else {
                            e.dir = want;
                        }
                        e.base_dir = e.dir;
                    }
                }
            if (now_ms >= e.next_tick_ms) {
                if (e.dust.slot == Slot::Q || e.dust.slot == Slot::E) {
                    // Keep the 125/250 ms cadence when a tick straddles the deadline.
                    e.next_tick_ms += e.tick_ms;
                    ++e.dust.pulse;
                } else if (e.def && e.tick_ms > 0 && league_combat()) {
                    // Align repeated pulses with the cast's time line. At a
                    // frame boundary the overshoot is not an extra delay.
                    if (e.def->recovery_field) {
                        const int pulse = int(std::max<std::int64_t>(0,e.next_tick_ms-e.arm_ms) / e.tick_ms);
                        // The native per-tick ladder is 5, 8.75, 12.5, 16.25,
                        // 20. Distribute quarters over successive whole hits.
                        const int quarters = 20 + 15*std::min(int(e.rank_steps),4);
                        e.damage = (quarters * (pulse%4 + 1)+2)/4 - (quarters * (pulse%4)+2)/4;
                    }
                    e.next_tick_ms += e.tick_ms;
                } else e.next_tick_ms = now_ms + e.tick_ms;
                if (!e.def || !e.def->field_once) e.nhit = 0;
                // [avl-b5] [U-719] an enemy zone's ally effect: at every tick the allied champions in it get its ally_cc for ally_cc_ms
                // (strength ally_cc_val), e.g. less damage taken inside a defiant stand; it ends ally_cc_ms after they leave
                if (e.def && !e.ally && e.def->ally_cc != StatusKind::Count) {
                    const Shape sh = shape_of(e);
                    const Poly pl = script_poly(script_of(e));
                    for (Unit& a : units)
                        if (a.alive && a.team == e.team && a.kind == UnitKind::Champion &&
                            (geo_is_poly(Geo(e.geo)) ? touches(pl, hitbox(a)) : touches(sh, hitbox(a))) && !give_ally_cc(e, a)) break;
                }
                effect_hits(e);
            }
            continue;
        }
        // moving things: Bolt (incl. dash), Wave, Tornado, Lantern, launched Boulder
        const bool resting_boulder = e.kind == FxKind::Boulder && e.vx == 0 && e.vy == 0;
        if (e.kind == FxKind::Lantern && e.travel_left <= 0) continue;  // hangs in the air
        if (resting_boulder) continue;
        if (e.kind == FxKind::Tornado && now_ms >= e.next_tick_ms) {
            e.next_tick_ms = now_ms + 500;
            e.nhit = 0;
        }
        if (e.kind == FxKind::Wave && now_ms < e.arm_ms) continue;
        int from_x=e.ux(), from_y=e.uy();
        if (e.kind == FxKind::Wave && e.def && e.def->wave_catch && e.travel_left == e.travel_total) {
            // The first sweep can pick up enemies behind the visible front.
            from_x -= int(std::int64_t(e.dir.x)*e.def->wave_catch/kOne);
            from_y -= int(std::int64_t(e.dir.y)*e.def->wave_catch/kOne);
        }
        if (!e.dash && !e.accelerated && e.def && e.def->accelerate_at && e.travel_total>0 &&
            e.travel_total-e.travel_left >= e.def->accelerate_at*kSub) {
            e.accelerated=true;
            if (e.def->accelerate_speed) {
                const auto speed=std::int64_t(e.def->accelerate_speed)*kSub/cfg.tick_hz;
                e.vx=int(speed*e.dir.x/kOne); e.vy=int(speed*e.dir.y/kOne);
            }
            if (e.def->accelerate_width) {
                e.width=e.def->accelerate_width;
                e.radius=std::max(12,e.width/2);
            }
        }
        const std::int32_t step = std::int32_t(isqrt(std::int64_t(e.vx) * e.vx + std::int64_t(e.vy) * e.vy));
        if (e.kind == FxKind::Bolt && !e.dash && e.target && e.def && e.def->targeted && !e.back) {
            const Unit* locked = find(e.target);
            if (!locked || !locked->alive || !targetable(*locked) || locked->team == e.team) {
                // A death in transit can redirect the current leg. A shield or barrier ends it.
                e.lost_bounce_target = e.jumps > 0 && (!locked || !locked->alive) && now_ms < e.end_ms;
                e.dead = true;
                continue;
            }
            e.dir = dir_of(std::int64_t(locked->x) - e.x, std::int64_t(locked->y) - e.y);
            e.vx = std::int32_t(std::int64_t(e.dir.x) * step / kOne);
            e.vy = std::int32_t(std::int64_t(e.dir.y) * step / kOne);
        }
        const bool swept_bolt = e.def && !e.dash && e.kind == FxKind::Bolt && e.pierce &&
            Geo(e.geo) == Geo::Auto && (e.def->recall_marks || e.def->repeat_shot_pct != 100 || e.def->repeat_minion_pct != 100);
        if (e.back) {  // [fin-kits] a returning projectile flies to its owner (wherever it walks); there it ends
            const Unit* o = find(e.owner);
            const std::int64_t dx = o ? std::int64_t(o->x) - e.x : 0, dy = o ? std::int64_t(o->y) - e.y : 0, dd = isqrt(dx * dx + dy * dy);
            if (!o || !o->alive || (!swept_bolt && dd <= std::max<std::int64_t>(step, 30 * kSub))) {
                if (o && o->alive && e.def && e.def->shield_pass) grant_travel_shield(e,*find(e.owner));
                e.dead = true;
                continue;
            }
            e.dir = dir_of(dx, dy), e.vx = std::int32_t(std::int64_t(e.dir.x) * step / kOne), e.vy = std::int32_t(std::int64_t(e.dir.y) * step / kOne), e.travel_left = std::int32_t(dd);
        }
        // [U-686] a drawn skill: while its key is held (drawn_ms at most) its head follows the mouse's way (World::follow_drawn)
        bool drawn = false;
        if (e.def && e.def->control == 1 && e.def->draw_speed && !e.dash && !e.back && step > 0 && e.travel_left > 0 && now_ms < e.born_ms + drawn_ms(*e.def))
            if (Unit* so = find(e.owner); so && e.draw_step > 0 && steering(*so, e.def)) follow_drawn(e, *so), drawn = true;
        // [U-402] steered skills turn towards their caster's cursor while the cast key is held
        if (e.def && e.def->control == 1 && !e.def->draw_speed && step > 0 && e.travel_left > 0)
            if (const Unit* so = find(e.owner); so && steering(*so, e.def)) {
                const Dir want = dir_of(std::int64_t(so->steer_x) - e.ux(), std::int64_t(so->steer_y) - e.uy());
                const std::int64_t dot = (std::int64_t(e.dir.x) * want.x + std::int64_t(e.dir.y) * want.y) / kOne;
                if (dot < kOne - e.def->steer_turn / 8) {
                    const std::int64_t cross = std::int64_t(e.dir.x) * want.y - std::int64_t(e.dir.y) * want.x;
                    const std::int64_t s = cross >= 0 ? e.def->steer_turn : -e.def->steer_turn, c = kOne - s * s / (2 * kOne);
                    e.dir = dir_of((e.dir.x * c - e.dir.y * s) / kOne, (e.dir.x * s + e.dir.y * c) / kOne);
                } else {
                    e.dir = want;
                }
                e.vx = std::int32_t(std::int64_t(e.dir.x) * step / kOne);
                e.vy = std::int32_t(std::int64_t(e.dir.y) * step / kOne);
            }
        // [U-388] metal attracts lightning: the bolt bends towards the nearest metal wall cell within kMetalPull
        if (e.sub == SubElement::Lightning && (e.kind == FxKind::Bolt || e.kind == FxKind::Wave) && step > 0 && e.travel_left > 0) {
            const int r = kMetalPull / kCellUnits, ccx = e.ux() / kCellUnits, ccy = e.uy() / kCellUnits;
            std::int64_t best = -1;
            int bx = 0, by = 0;
            for (int y = ccy - r; y <= ccy + r; ++y)
                for (int x = ccx - r; x <= ccx + r; ++x) {
                    if (!Grid::in_bounds(x, y) || grid.at(x, y).wall() != Wall::Metal) continue;
                    const std::int64_t d2 = dist2(x * kCellUnits + 16, y * kCellUnits + 16, e.ux(), e.uy());
                    if (d2 <= std::int64_t(kMetalPull) * kMetalPull && (best < 0 || d2 < best)) best = d2, bx = x, by = y;
                }
            if (best >= 0) {
                const Dir want = dir_of(std::int64_t(bx * kCellUnits + 16) - e.ux(), std::int64_t(by * kCellUnits + 16) - e.uy());
                const std::int64_t cross = std::int64_t(e.dir.x) * want.y - std::int64_t(e.dir.y) * want.x;
                const std::int64_t dot = (std::int64_t(e.dir.x) * want.x + std::int64_t(e.dir.y) * want.y) / kOne;
                Dir nd = want;
                if (dot < kOne - kMetalTurnPerTick / 8) {  // turn a little each tick (a curve, not a snap)
                    const std::int64_t s = cross >= 0 ? kMetalTurnPerTick : -kMetalTurnPerTick, c = kOne - s * s / (2 * kOne);
                    nd = dir_of((e.dir.x * c - e.dir.y * s) / kOne, (e.dir.x * s + e.dir.y * c) / kOne);
                }
                e.dir = nd;
                e.vx = std::int32_t(std::int64_t(nd.x) * step / kOne);
                e.vy = std::int32_t(std::int64_t(nd.y) * step / kOne);
            }
        }
        const bool glide = e.dust.slot == Slot::W && growth::channeling(*this, e.owner);
        const bool pursuing = e.dash && e.def && pursuit_dash(*e.def);
        if (pursuing) {
            const Unit* locked = find(e.target);
            const Unit* caster = find(e.owner);
            if (!locked || !caster || !caster->alive || !targetable(*locked) || locked->team == e.team ||
                zone_protects(caster, *locked) || e.draw_step <= 0 || e.travel_left <= 0) {
                e.dead = true;
                continue;
            }
            const auto leg = pursuit_step(std::int64_t(locked->x) - e.x, std::int64_t(locked->y) - e.y, e.draw_step, e.travel_left);
            e.dir = leg.dir;
            e.x += leg.dx;
            e.y += leg.dy;
            e.vx = leg.dx;
            e.vy = leg.dy;
            e.travel_left = leg.remaining;
        } else if (drawn) {
            // (moved by follow_drawn)
        } else if (swept_bolt && e.travel_left <= (glide ? step/2 : step)) {
            // Resolve the final segment right up to the moving owner or range
            // limit. A returning projectile stops here even if its owner moves.
            const auto* home = e.back ? find(e.owner) : nullptr;
            e.x = home ? home->x : e.x + int(std::int64_t(e.dir.x) * e.travel_left / kOne);
            e.y = home ? home->y : e.y + int(std::int64_t(e.dir.y) * e.travel_left / kOne);
            e.travel_left = 0;
        } else if (e.dash && e.landing_radius && e.travel_left <= step) {
            e.x = e.landing_x;
            e.y = e.landing_y;
            e.travel_left = 0;
        } else if (e.def && e.travel_left>0 && e.travel_left <= (glide ? step/2 : step) &&
                   ((e.dash && !pursuing) || (!e.dash && (e.def->impact_radius || e.def->shield_pass || e.def->hit_limit || e.volley_shot ||
                     (e.kind == FxKind::Wave && Geo(e.geo) == Geo::Rect))))) {
            e.x += int(std::int64_t(e.dir.x) * e.travel_left / kOne);
            e.y += int(std::int64_t(e.dir.y) * e.travel_left / kOne);
            e.travel_left = 0;
        } else if (glide && e.travel_left > 0) {
            e.x += e.vx / 2;
            e.y += e.vy / 2;
            e.travel_left -= step / 2;
        } else if (e.travel_left > 0) {
            e.x += e.vx;
            e.y += e.vy;
            e.travel_left -= step;
        } else if (e.kind == FxKind::Bolt && !e.dash && !e.back && e.def && e.def->returns) {  // [fin-kits] it turns back (and may hit again)
            e.back = true, e.nhit = 0, e.travel_left = 1;
            kit_turn(e);  // [sec-roles] [U-614] the turn's crowd control and pull, the way back's damage (kit.cpp)
        } else if (e.kind != FxKind::Tornado) {
            e.dead = true;
            // [U-359] a thrown rock (earth / lava bolt) stays where it lands
            if (e.kind == FxKind::Bolt && !e.dash && e.def && e.def->kind == SkillKind::Bolt && (e.sub == SubElement::Earth || e.sub == SubElement::Lava))  // ([U-602] not a bolt cast as a dash)
                drop_rock(e.ux(), e.uy(), e.sub == SubElement::Lava);
        }
        // dash: drag the owner
        Unit* owner = find(e.owner);
        if (e.def && e.dash) {  // ([U-622] also a multicast's Dash cast)
            if (owner && e.def->pass_units) owner->ghost_until = now_ms + 100;  // [U-471]
            if (!owner || !owner->alive) {
                e.dead = true;
                continue;
            }
            if ((e.def->innate == Innate::MartialPoise && !growth::can_hop(*this, *owner)) ||
                grounded(*owner, kMoveDash | kMoveBlink)) {  // [U-614] it ran into a no-dash area: the dash ends there
                e.dead = true;
                continue;
            }
            // [U-471][U-618] the unit kinds it goes through (all of them: no unit collision at all)
            if (const std::uint16_t pass = dash_passes_units(*e.def); pass == kAllCategories) owner->ghost_until = now_ms + 100;
            else owner->pass_cats = pass, owner->pass_cats_until = now_ms + 100;
            if (!walkable_at(*owner, e.x, e.y)) {
                // [U-471][U-618] over what it may pass (walls, trees, cliffs by skill) the dash goes on, the dasher lands on the
                // first free spot behind it; anything else (a unit it does not pass, a structure) stops it
                const std::uint8_t over = dash_passes_terrain(*e.def);
                if (!over || e.travel_left <= 0 || !walkable_at(*owner, e.x, e.y, over)) {
                    // A unit-phasing pursuit stopped by terrain has no victim at the blocked step.
                    if (pursuing && dash_passes_units(*e.def) == kAllCategories) {
                        e.dead = true;
                        continue;
                    }
                    // [U-707] what stopped it is hit first, as wide as the dasher's body: a dash at an enemy stopped at its body (the
                    // bodies touch long before the dash's own circle does) and never hit it ("rush, hitting on the way" did nothing)
                    e.radius = std::max(e.radius, reach_of(*owner) + 8);
                    effect_hits(e);
                    e.dead = true;
                }
                if (e.dead) continue;
            } else {
                owner->x = e.x;
                owner->y = e.y;
            }
            if (pursuing) owner->face = e.dir;
            owner->moving = true;
            owner->walk_phase += 24;
            if (e.travel_left <= 0) e.dead = true;
        }
        // terrain [U-14][U-15][U-16][U-20][U-22][U-48]
        const int cx = e.ux() / kCellUnits, cy = e.uy() / kCellUnits;
        if (!Grid::in_bounds(cx, cy)) {
            e.dead = true;
            continue;
        }
        // [U-184] skills marked through_walls ignore walls, objects and trees
        // [U-346] dashes stop at walls too — only air dashes (over the air) and skills marked through_walls pass
        const bool air_dash = e.def && e.dash && (base_element(e.sub) == Element::Air || e.def->burrow);  // ([U-50] under the walls)
        const std::uint8_t dash_over = e.def && e.dash ? dash_passes_terrain(*e.def) : 0;  // [U-618] walls / trees it goes over
        if (e.kind != FxKind::Lantern && !(e.def && (air_dash || e.def->through_walls))) {
            const Cell c = grid.at(cx, cy);
            if (!e.dash && e.def && e.def->grapple && c.wall() != Wall::None && !c.temp_walkable()) {  // [U-524] it catches the wall
                grapple_hit(e, nullptr, e.ux(), e.uy());
                e.dead = true;
                continue;
            }
            const AttackInfo ai{.sub = e.sub, .elevated = owner && owner->flying()};
            // [U-227] trees: burn (fire / lava) or break (skills marked destroys_trees)
            const bool destroys = e.def && e.def->destroys_trees >= 0 ? e.def->destroys_trees > 0 : fire_family(e.sub) || e.sub == SubElement::Lava;
            if (destroys && (c.tree_stands() || c.bush() == Bush::Alive)) {  // ([U-679] a burning trunk breaks too)
                if (fire_family(e.sub) || e.sub == SubElement::Lava) burn_cell(cx, cy);
                else scorch(e);
            }
            douse_trees(e);  // [U-679] water on a burning tree puts it out
            // [U-241] water on lava: it cools at once and turns into a steam cloud
            if (base_element(e.sub) == Element::Water && e.sub != SubElement::Ice && c.surface() == Surface::Magma) {
                cool_lava(e.ux(), e.uy(), std::max(64, e.radius));
                add_cloud(CloudKind::Steam, e.ux(), e.uy(), std::max(64, e.radius), elements::kSteamMs);
            }
            // [U-225] air that bends the environment blows steam / smoke / sand / snow clouds away
            if (e.def && e.def->env_bend && base_element(e.sub) == Element::Air)
                std::erase_if(clouds, [&](const Cloud& cl) {  // ([U-516] clouds only: it also blew away puddles, ice, mud and portal arrivals)
                    return (cl.kind == CloudKind::Steam || cl.kind == CloudKind::Smoke || cl.kind == CloudKind::Sand ||
                            (cl.kind == CloudKind::Snow && !e.def->snow_bend)) &&  // ([fin-bending] [U-247] snow bending brings snow, it does not blow it away)
                           touches(shape_of(e), Circle{cl.x, cl.y, cl.radius});
                });
            // [U-293] ice (freezing) passing through steam: the steam around it freezes into an ice patch ([U-674] the skill's own element)
            if (e.sub == SubElement::Ice && e.kind != FxKind::Steam)
                condense_steam(e.ux(), e.uy(), std::max(48, e.radius), owner, true);
            const std::uint8_t pw = e.def ? e.def->pass_walls : 0;  // [U-614] the wall kinds / trees this skill passes
            const bool passes_wall = (c.wall() == Wall::Stone && (pw & 1)) || (c.wall() == Wall::Ice && (pw & 2)) || (c.wall() == Wall::Metal && (pw & 4));
            if (c.wall() != Wall::None && !c.temp_walkable() && !(dash_over & kCollWall) && !passes_wall) {
                const WallHit h = wall_hit(c.wall() == Wall::Ice ? WallKind::Ice : WallKind::Stone, ai);
                // [U-288] a skill that does not pass over / through damages the wall cell (HP; fire melts ice fast)
                if (h == WallHit::Melts || h == WallHit::Stopped) hit_wall(e, owner, cx, cy);
                if (c.wall() == Wall::Metal && e.sub == SubElement::Lightning) {  // [U-388] the strike hits around the metal
                    e.x = (cx * kCellUnits + 16) * kSub;
                    e.y = (cy * kCellUnits + 16) * kSub;
                    e.radius = kCellUnits / 2 + kMetalSplash;
                    effect_hits(e);
                    e.dead = true;
                    continue;
                }
                if (h == WallHit::Melts) {  // [U-15][U-16] fire / water on ice: the skill is spent on the ice
                    e.dead = true;
                    continue;
                }
                if (h == WallHit::Stopped) {
                    // [U-20][X-35] earth stops water only partly: 50 % goes through
                    // ([U-640] the water comes out muddy: MixFx::Mud — its hits slow — and that marks it as through once)
                    if (base_element(e.sub) == Element::Water && c.wall() == Wall::Stone && e.mix_fx != MixFx::Mud) {
                        e.mix_fx = MixFx::Mud;
                        e.damage = e.damage * kPartialBlockPassPct / 100;
                    } else if (base_element(e.sub) != Element::Water || c.wall() != Wall::Stone) {
                        e.dead = true;
                        continue;
                    }
                }
            }
            if (c.tree_stands() && !fire_family(e.sub) && e.kind != FxKind::Tornado && !destroys && !(dash_over & kCollTree) && !(pw & 8)) {  // trees stop skills
                e.dead = true;
                continue;
            }
            // [U-696] Smite-like elevation: a cliff (the ground 2+ levels above the cell the skill comes from) stops it like a wall
            // (skills that pass stone walls pass it; a dash meets it as the dasher's body does)
            if (elev_.system == ElevSystem::Smite && (e.vx || e.vy) && !e.dash && !(pw & 1)) {
                const int px = (e.x - e.vx) / kSub / kCellUnits, py = (e.y - e.vy) / kSub / kCellUnits;
                if (Grid::in_bounds(px, py) && c.effective_elevation() - grid.at(px, py).effective_elevation() >= 2) {
                    e.dead = true;
                    continue;
                }
            }
            if (!(dash_over & kCollWall) && fixed_at(e.ux(), e.uy())) {  // [U-678] a shop stops a skill like a wall (through_walls passes)
                e.dead = true;
                continue;
            }
        }
        if (e.dash && e.landing_radius && e.def) {
            if (e.travel_left > 0) continue;
            if (e.def->snapback_ms)
                for (auto& pad : return_pads)
                    if (pad.dash == e.id) pad.ready_ms = now_ms + e.def->snapback_delay_ms;
            // Keep the effect ID through the impact so snapshots show the same circle as collision.
            e.dash = e.dead = false;
            e.kind = FxKind::Burst;
            e.geo = std::uint8_t(Geo::Circle);
            e.radius = e.landing_radius;
            e.vx = e.vy = 0;
            e.born_ms = now_ms;
            e.arm_ms = now_ms + e.def->delay_ms;
            e.end_ms = e.arm_ms + 250;
            e.next_tick_ms = 0;
            if (e.arm_ms <= now_ms) {
                e.next_tick_ms = std::max<std::int64_t>(1, now_ms);
                effect_hits(e);
            }
            continue;
        }
        if (e.dash && e.def && e.def->dash_target_only && e.travel_left <= 0) {
            // Terminal dashes normally expire before hit resolution. Keep this final contact eligible.
            e.dead = false;
            effect_hits(e);
            e.dead = true;
            continue;
        }
        if (e.kind == FxKind::Lantern) continue;
        if (e.def && e.kind == FxKind::Wave && Geo(e.geo) == Geo::Rect && !e.dash && !e.def->impact_radius) {
            // Damage and shields share a swept strip. Expand in the travel
            // direction only, then restore the instantaneous shape for snapshots.
            const auto x = e.x, y = e.y, radius = e.radius;
            const auto distance = isqrt(dist2(from_x, from_y, e.ux(), e.uy()));
            e.x = std::int32_t((std::int64_t(x) + std::int64_t(from_x)*kSub) / 2);
            e.y = std::int32_t((std::int64_t(y) + std::int64_t(from_y)*kSub) / 2);
            e.radius += int((distance + 1) / 2);
            if (e.def->shield_pass) {
                const auto swept = script_poly(script_of(e));
                for (auto& target : units)
                    if (target.team == e.team && target.alive && target.kind == UnitKind::Champion &&
                        touches(swept, hitbox(target))) grant_travel_shield(e, target);
            } else {
                if (owner && owner->alive && e.def->wave_heal && !already_hit(e,owner->id) &&
                    touches(script_poly(script_of(e)), hitbox(*owner))) {
                    mark_hit(e,owner->id);
                    const auto amount = (e.def->wave_heal + e.def->wave_heal_rank*e.rank_steps)*100LL +
                        (std::int64_t(e.src.attack.bonus)*e.def->wave_heal_bonus_ad +
                         std::int64_t(e.src.ability_power)*e.def->wave_heal_ap)/100;
                    heal(*owner, int(std::clamp<std::int64_t>(amount,0,100'000'000)), owner);
                }
                cond_flight(e);
                effect_hits(e);
            }
            e.x = x;
            e.y = y;
            e.radius = radius;
            if (!e.dead) effect_interactions(e, i);
            if (!e.dead && !e.travel_left && e.def->wave_wall_ms) {
                // Preserve the same rectangular effect and its facing for snapshots.
                // Movement collision handles it from here. No repeat hit on expiry.
                e.visual_only = true;
                e.vx = e.vy = 0;
                e.end_ms = now_ms + e.def->wave_wall_ms;
            }
            continue;
        }
        if (e.def && !e.dash && (e.kind==FxKind::Bolt || e.kind==FxKind::Wave) &&
            (e.def->impact_radius || e.def->shield_pass)) {
            if (!e.dead) projectile_contact(e,from_x,from_y);
            if (!e.dead && !e.contact_area) effect_interactions(e,i);
            continue;
        }
        if (swept_bolt) {
            cond_flight(e);
            if (!e.dead) projectile_contact(e, from_x, from_y);
            if (e.travel_left <= 0) e.dead = true;
            if (!e.dead) effect_interactions(e,i);
            continue;
        }
        if (e.def && !e.dash) cond_flight(e);  // [U-602] passing over my marked ground (a gate …)
        effect_hits(e);
        if (pursuing && already_hit(e, e.target)) e.dead = true;
        if (e.dead) continue;

        effect_interactions(e, i);  // skill vs skill: see mechanics/interactions.cpp
    }
    cast_mix_outcomes();  // [U-640] the unique outcomes of combined abilities found in the loop
    cast_parts();         // [U-734] the parts of skills whose time came
}

}  // namespace em
