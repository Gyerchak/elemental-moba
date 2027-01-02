// [U-602][U-607] Conditions ("if … then …") on any skill, scaling beyond ranks and stats, and [U-603] marked ground.
// One place for every check: hits (effects.cpp), casts (casting.cpp), moving skills (step_effects) all ask here.
#include <algorithm>
#include "game/champions/custom.hpp"  // [avl-b5] [U-719] late_ally_name
#include "game/world.hpp"

namespace em {

namespace {
// The protection rule applies to the destination only. Other conditions
// (including a mark used to modify damage) retain their original semantics.
constexpr bool mark_destination(bool enabled, bool enemy, bool targetable, auto protected_by_zone) {
    return !enabled || (enemy && targetable && !protected_by_zone());
}
static_assert(!mark_destination(true, true, true, [] { return true; }) &&
              mark_destination(true, true, true, [] { return false; }) &&
              !mark_destination(true, true, false, [] { return false; }) &&
              !mark_destination(true, false, true, [] { return false; }) &&
              mark_destination(false, true, false, [] { return true; }));

// the element a unit bends now (an awakened non-bender: its new element)
Element element_of(const Unit& u) {
    if (u.kind != UnitKind::Champion || u.champ < 0) return Element::None;
    return u.awakened != 255 ? Element(u.awakened) : champions()[std::size_t(u.champ)].element;
}
// squared distance of (px, py) from the segment a → b (units)
std::int64_t seg_dist2(std::int64_t ax, std::int64_t ay, std::int64_t bx, std::int64_t by, std::int64_t px, std::int64_t py) {
    const std::int64_t vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy;
    const std::int64_t t = l2 > 0 ? std::clamp<std::int64_t>(((px - ax) * vx + (py - ay) * vy) * 1'000 / l2, 0, 1'000) : 0;
    const std::int64_t cx = ax + vx * t / 1'000, cy = ay + vy * t / 1'000;
    return (px - cx) * (px - cx) + (py - cy) * (py - cy);
}
std::int32_t hp_pct(const Unit& u) { return std::int32_t(std::int64_t(std::max(0, u.hp)) * 100 / std::max<std::int64_t>(1, u.stats.health.total())); }
// conditions about the caster and the world only (no target needed)
bool about_me(CondIf c) {
    return c == CondIf::Ally || c == CondIf::AllyElement || c == CondIf::AllyRole || c == CondIf::Sky || c == CondIf::Level || c == CondIf::MyHpBelow ||
           c == CondIf::MeOnGround || c == CondIf::Random || c == CondIf::Takedown || c == CondIf::Kill || c == CondIf::MyForm ||
           c == CondIf::Fighting || c == CondIf::MeNotBeen;  // ([avl-b6] fighting; [U-740])
}
}  // namespace

bool quiet_for(const Unit& u, Quiet e, std::int64_t ms, std::int64_t now_ms) {  // [U-740]
    const std::int64_t at = last_event_ms(u, e);
    return at <= -100'000 || now_ms - at > ms;
}

std::int64_t last_event_ms(const Unit& u, Quiet e) {  // [U-740] (−100 000 or less: never)
    switch (e) {
        case Quiet::Combat: return std::max(u.last_hurt_ms, u.last_victim_ms);
        case Quiet::Damaged: return u.last_hurt_ms;
        case Quiet::Attacking: return u.last_victim_ms;
        case Quiet::Autoattacking: return u.last_auto_ms;
        case Quiet::Cc: return u.last_cc_ms;
        case Quiet::Casting: {
            std::int64_t at = -100'000;
            for (const AbilityRt& a : u.ab)
                if (a.last_cast_ms >= 0) at = std::max(at, a.last_cast_ms);  // (−1: never cast)
            return at;
        }
        case Quiet::Moving: return u.last_move_ms;
        case Quiet::UsingItem: return u.last_item_ms;
        case Quiet::Healed: return u.last_heal_ms;
        case Quiet::HitByWater: return u.elem_hit_ms[std::size_t(Element::Water)];
        case Quiet::HitByEarth: return u.elem_hit_ms[std::size_t(Element::Earth)];
        case Quiet::HitByFire: return u.elem_hit_ms[std::size_t(Element::Fire)];
        case Quiet::HitByAir: return u.elem_hit_ms[std::size_t(Element::Air)];
        case Quiet::Count: break;
    }
    return -100'000;
}

bool World::sky_is(int what) const {
    switch (SkyIs(what)) {
        case SkyIs::Day: return sky.is_day;
        case SkyIs::Night: return !sky.is_day;
        case SkyIs::FullMoon: return bloodbending_allowed(sky);
        case SkyIs::NewMoon: return sky.new_moon;
        case SkyIs::Eclipse: return sky.solar_eclipse;
        case SkyIs::Comet: return unlimited_fuel(sky);  // the comet's window (its buffs)
        case SkyIs::Alignment: return sky.planetary_alignment;
        case SkyIs::Count: break;
    }
    return false;
}

void World::note_hit(Unit& t, std::uint32_t from, std::uint8_t key) {
    t.recent_hits[t.recent_next] = {from, key, now_ms};
    t.recent_next = std::uint8_t((t.recent_next + 1) % t.recent_hits.size());
}

int World::recent_hits_from(const Unit& t, std::uint32_t from, int key) const {
    return int(std::ranges::count_if(t.recent_hits, [&](const Unit::RecentHit& h) {
        return h.from == from && now_ms - h.ms <= kRecentHitMs && (key < 0 || h.key == key);
    }));
}

const GroundMark* World::my_ground(const Unit& me, int id, std::int32_t x, std::int32_t y, std::int32_t reach) const {
    const GroundMark* best = nullptr;
    std::int64_t bd = 0;
    for (const GroundMark& g : ground_marks) {
        if (g.owner != me.id || (id && g.id != id) || g.on) continue;  // ([fin-kits] side marks on units are not marked ground)
        const std::int64_t d2 = dist2(g.x, g.y, x, y), r = reach < 0 ? g.radius : std::int64_t(reach);
        if (d2 <= r * r && (!best || d2 < bd)) best = &g, bd = d2;
    }
    return best;
}

bool World::cond_passes(const SkillDef::Cond& c, const Unit& me, const Unit* t, const Effect* e, std::int32_t px, std::int32_t py) const {
    const CondIf what = CondIf(c.what);
    const bool champ = t && t->kind == UnitKind::Champion && t->champ >= 0;
    const ChampionDef* tc = champ ? &champions()[std::size_t(t->champ)] : nullptr;
    auto ally_near = [&](auto&& pred) {
        return std::ranges::any_of(units, [&](const Unit& a) {
            return a.alive && a.id != me.id && a.team == me.team && a.kind == UnitKind::Champion && a.champ >= 0 &&
                   dist2(a.ux(), a.uy(), me.ux(), me.uy()) <= std::int64_t(kAllyNear) * kAllyNear && pred(a);
        });
    };
    auto team_near = [&](std::int32_t r) {  // other units of the target's team around it
        return int(std::ranges::count_if(units, [&](const Unit& o) {
            return o.alive && o.id != t->id && o.team == t->team && !o.is_structure() && dist2(o.ux(), o.uy(), t->ux(), t->uy()) <= std::int64_t(r) * r;
        }));
    };
    switch (what) {
        case CondIf::None: return true;
        case CondIf::Status: return t && c.value >= 0 && c.value < int(StatusKind::Count) && t->st.has(StatusKind(c.value));
        case CondIf::Mark:
            if (!t || !allows(Mech::Marks)) return false;  // [U-591] marks not allowed here: nothing reacts to them
            if (c.value) return t->st.has_from(StatusKind::Mark, me.id, c.value);
            for (int i = 0; i < t->st.size(); ++i)  // any of my marks
                if (t->st[i].kind == StatusKind::Mark && t->st[i].source == me.id) return true;
            return false;
        case CondIf::HitBy: return t && recent_hits_from(*t, me.id, c.value == 0 ? -1 : c.value) > (c.value == 0 ? recent_hits_from(*t, me.id, 9) : 0);
        case CondIf::Hits:
            if (t && e && e->def && e->def->recall_drops && e->kind == FxKind::Bolt) {
                // A recall counts only preceding returns from this release.
                // Outbound shots and basic attacks cannot supply the threshold.
                const auto key = slot_of(me, e->def);
                const auto hits = std::ranges::count_if(t->recent_hits, [&](const Unit::RecentHit& h) {
                    return h.from == me.id && h.key == key && h.ms >= e->born_ms;
                });
                return hits == std::max(1, c.value);
            }
            return t && recent_hits_from(*t, me.id) >= std::max(1, c.value);
        case CondIf::Facing: {
            if (!t) return false;
            const Dir to_me = dir_of(std::int64_t(me.ux()) - t->ux(), std::int64_t(me.uy()) - t->uy());
            return (std::int64_t(t->face.x) * to_me.x + std::int64_t(t->face.y) * to_me.y) / kOne >= kOne / 2;  // within 60°
        }
        case CondIf::Element: return champ && int(element_of(*t)) == c.value;
        case CondIf::Role: return tc && int(tc->role) == c.value;
        case CondIf::Group: return tc && c.value >= 0 && c.value < 16 && ((tc->groups >> c.value) & 1);
        case CondIf::UnitIs: return t && (c.value & cat_bit(t->category()));
        case CondIf::Ranged: return t && t->stats.range == Range::Ranged;
        case CondIf::Ally:  // ([avl-b5] [U-719] by its name; [U-769] always)
            return ally_near([&, n = late_ally_name(c.value)](const Unit& a) { return !n.empty() && champions()[std::size_t(a.champ)].name == n; });
        case CondIf::AllyElement: return ally_near([&](const Unit& a) { return int(element_of(a)) == c.value; });
        case CondIf::AllyRole: return ally_near([&](const Unit& a) { return int(champions()[std::size_t(a.champ)].role) == c.value; });
        case CondIf::Sky: return sky_is(c.value) || (SkyIs(c.value) == SkyIs::Comet && me.own_comet_until > now_ms);  // ([avl-b4] [U-719] E9 my own comet)
        case CondIf::Level: return me.level >= c.value;
        case CondIf::TargetLevel: return t && t->level >= c.value;
        case CondIf::HpBelow: return t && hp_pct(*t) < c.value;
        case CondIf::HpAbove: return t && hp_pct(*t) > c.value;
        case CondIf::MyHpBelow: return hp_pct(me) < c.value;
        case CondIf::Isolated: return t && team_near(c.value > 0 ? c.value : 400) == 0;
        case CondIf::Grouped: return t && team_near(400) >= (c.value > 0 ? c.value : 2);
        case CondIf::Farther: return t && dist2(t->ux(), t->uy(), me.ux(), me.uy()) > std::int64_t(c.value) * c.value;
        case CondIf::OnGround: return my_ground(me, c.value, t ? t->ux() : px, t ? t->uy() : py) != nullptr;
        case CondIf::MeOnGround: return my_ground(me, c.value, me.ux(), me.uy()) != nullptr;
        case CondIf::OverGround: return my_ground(me, c.value, e ? e->ux() : px, e ? e->uy() : py) != nullptr;
        case CondIf::InField:
            return t && std::ranges::any_of(fx, [&](const Effect& f) {
                       return !f.dead && f.kind == FxKind::Field && f.owner == me.id && dist2(f.ux(), f.uy(), t->ux(), t->uy()) <= std::int64_t(f.radius) * f.radius;
                   });
        case CondIf::Alone: return t && e && effect_targets(*e) <= 1;  // [U-614]
        case CondIf::Random: return &c == (e ? e->roll_pick : roll_pick_) && allows(Mech::RandomRolls);  // [U-614] the row this cast rolled (dota.cpp)
        // [U-594][U-614] League section: takedowns, an ally as the target
        case CondIf::Takedown: return allows(Mech::Takedowns) && now_ms - me.last_takedown_ms <= (c.value > 0 ? c.value : 10'000);
        case CondIf::Kill: return allows(Mech::Takedowns) && now_ms - me.last_kill_ms <= (c.value > 0 ? c.value : 10'000);
        case CondIf::AllyUnit:
            return t && t->id != me.id && t->team == me.team && allows(Mech::AllyTargets) &&
                   (c.value ? (c.value & cat_bit(t->category())) != 0 : t->kind == UnitKind::Champion);
        case CondIf::Vital:  // [fin-kits] my side mark on it, and I stand on that side
            return t && allows(Mech::Marks) && std::ranges::any_of(ground_marks, [&](const GroundMark& g) {
                       return g.on == t->id && g.owner == me.id && (c.value == 0 || g.id == c.value) && g.side == side_of(*t, me);
                   });
        case CondIf::MySummon: return t && t->alive && t->master == me.id;  // [fin-kits]
        case CondIf::MyForm: return me.transform_until > now_ms || me.magic_until > now_ms || me.avatar_until > now_ms;  // [avl-b5] [U-719]
        case CondIf::Fighting:  // [avl-b6] [U-719] hurt, or hurting something, lately
            return now_ms - std::max(me.last_hurt_ms, me.last_victim_ms) <= (c.value > 0 ? c.value : 5'000);
        case CondIf::NotBeen: return t && quiet_for(*t, quiet_event(c.value), quiet_ms(c.value), now_ms);  // [U-740]
        case CondIf::MeNotBeen: return quiet_for(me, quiet_event(c.value), quiet_ms(c.value), now_ms);
        case CondIf::Count: break;
    }
    return false;
}

int World::effect_targets(const Effect& e) const {
    const Shape sh = shape_of(e);
    const bool is_poly = geo_is_poly(Geo(e.geo));
    const Poly pl = is_poly ? script_poly(script_of(e)) : Poly{};
    return e.nhit + int(std::ranges::count_if(units, [&](const Unit& o) {
               return o.alive && targetable(o) && o.team != e.team && !already_hit(e, o.id) && !o.is_structure() &&
                      (is_poly ? touches(pl, hitbox(o)) : touches(sh, hitbox(o)));
           }));
}

bool World::cast_cond(const SkillDef::Cond& c, const Unit& u, std::int32_t tx, std::int32_t ty, std::int64_t range, std::uint32_t target,
                      std::int32_t* to_x, std::int32_t* to_y, std::uint32_t* who, bool protect_mark) const {
    const CondIf what = CondIf(c.what);
    auto at = [&](std::int32_t x, std::int32_t y) {
        if (to_x) *to_x = x, *to_y = y;
    };
    if (!protect_mark) range = std::max<std::int64_t>(range, 300);
    if (cond_uses_ground(what) && !(what == CondIf::OnGround && target)) {
        // marked ground: under me / at the aimed point / crossed by the aimed line (the nearest such mark)
        const GroundMark* hit = nullptr;
        std::int64_t bd = 0;
        const std::int64_t len = std::max<std::int64_t>(1, isqrt(dist2(tx, ty, u.ux(), u.uy())));
        const std::int64_t ex = u.ux() + (tx - u.ux()) * range / len, ey = u.uy() + (ty - u.uy()) * range / len;  // the aimed line, range long
        for (const GroundMark& g : ground_marks) {
            if (g.owner != u.id || (c.value && g.id != c.value) || g.on) continue;  // ([fin-kits] not the side marks on units)
            const std::int64_t r2 = std::int64_t(g.radius) * g.radius;
            const bool on = what == CondIf::MeOnGround ? dist2(g.x, g.y, u.ux(), u.uy()) <= r2
                          : what == CondIf::OnGround  ? dist2(g.x, g.y, tx, ty) <= r2
                                                      : seg_dist2(u.ux(), u.uy(), ex, ey, g.x, g.y) <= r2;
            const std::int64_t d2 = dist2(g.x, g.y, u.ux(), u.uy());
            if (on && (!hit || d2 < bd)) hit = &g, bd = d2;
        }
        if (hit) at(hit->x, hit->y);
        return (hit != nullptr) != c.negate;
    }
    if (about_me(what)) {
        at(u.ux(), u.uy());
        return cond_passes(c, u, nullptr, nullptr, tx, ty) != c.negate;
    }
    // A marked recast and its DashTo destination use the same test. Exclude
    // protected candidates before nearest selection, even with multiple marks.
    const auto eligible = [&](const Unit& t) {
        return mark_destination(protect_mark, t.team != u.team, !protect_mark || targetable(t), [&] { return zone_protects(&u, t); });
    };
    // about a unit: the clicked one, else the nearest enemy to me within range for which it passes ([U-614] an ally: the ally nearest
    // the aimed point, within range of me)
    if (const Unit* t = target ? find(target) : nullptr; t && (what != CondIf::AllyUnit || cond_passes(c, u, t, nullptr, tx, ty) != c.negate)) {
        if (!eligible(*t)) return false;
        at(t->ux(), t->uy());
        if (who) *who = t->id;  // [fin-kits]
        return cond_passes(c, u, t, nullptr, tx, ty) != c.negate;
    }
    const bool ally = what == CondIf::AllyUnit || what == CondIf::MySummon;  // ([fin-kits] my summons: the one nearest the point too)
    const Unit* best = nullptr;
    std::int64_t bd = ally ? -1 : range * range + 1;
    for (const Unit& o : units)
        if (o.alive && (ally ? o.team == u.team : o.team != u.team) && cond_passes(c, u, &o, nullptr, tx, ty) != c.negate && eligible(o)) {
            if (!ally) {
                if (const std::int64_t d2 = dist2(o.ux(), o.uy(), u.ux(), u.uy()); d2 < bd) best = &o, bd = d2;
            } else if (dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= range * range) {
                if (const std::int64_t d2 = dist2(o.ux(), o.uy(), tx, ty); bd < 0 || d2 < bd) best = &o, bd = d2;
            }
        }
    if (best) at(best->ux(), best->uy());
    if (best && who) *who = best->id;  // [fin-kits]
    return best != nullptr;
}

std::string_view World::cond_refuses(const Unit& u, const SkillDef& d, bool recast, Slot slot) const {
    for (const SkillDef::Cond& c : d.conds) {
        if (!c.what) continue;
        const std::int64_t range = d.range > 0 ? d.range : d.radius;
        if (CondDo(c.then) == CondDo::Refuse && cast_cond(c, u, u.ux(), u.uy(), range, 0)) return "not now: its condition stops it";
        if (CondDo(c.then) == CondDo::Recast && recast) {
            const bool protect = d.mark_recast_protection && CondIf(c.what) == CondIf::Mark && !c.negate;
            auto reach = std::max(range, std::int64_t(d.stages[1].range));
            if (protect && slot != Slot::Count) {
                // A stage override scales with rank and cast modifiers. Use the
                // same range here as at release, before consuming the recast.
                auto resolved_stage = resolved(u, slot);
                cast_sized(u, d, u.ab[std::size_t(slot)].mc.casts_used, resolved_stage);
                reach = resolved_stage.range;
            }
            // A recalled mark is the origin of its own projectile. Its owner
            // need not remain within the original outbound targeting range.
            if (d.recall_marks && CondIf(c.what) == CondIf::Mark && !c.negate) {
                if (std::ranges::none_of(units, [&](const Unit& t) {
                        return t.alive && t.team != u.team && targetable(t) && cond_passes(c,u,&t,nullptr,u.ux(),u.uy());
                    })) return "the recast needs its condition";
                continue;
            }
            if (!cast_cond(c, u, u.ux(), u.uy(), reach, 0, nullptr, nullptr, nullptr, protect))
                return "the recast needs its condition";
        }
    }
    return {};
}

World::CondHit World::cond_hit(const Effect& e, const Unit& me, const Unit& t) const {
    CondHit h;
    h.dmg_pct = scale_pct(*e.def, me, t, now_ms - (e.wait_from_ms ? e.wait_from_ms : e.born_ms));  // ([fin-kits] how long it waited)
    for (std::size_t i = 0; i < e.def->conds.size(); ++i) {
        const SkillDef::Cond& c = e.def->conds[i];
        const CondDo then = CondDo(c.then);
        if (!c.what || cond_on_cast(then) || cond_in_flight(then)) continue;
        // OverGround of a skill: decided at the cast or as it flew (cond_on), or where it is now
        const bool pass = (CondIf(c.what) == CondIf::OverGround && ((e.cond_on >> i) & 1)) ? !c.negate
                        : cond_passes(c, me, &t, &e, e.ux(), e.uy()) != c.negate;
        if (!pass) continue;
        switch (then) {
            case CondDo::Damage: h.dmg_pct += c.amount; break;
            case CondDo::Cc: {
                const int k = c.amount & 255;
                h.cc_set = true, h.cc = k < int(StatusKind::Count) ? StatusKind(k) : StatusKind::Count;
                if (c.amount >> 8) h.cc_val = c.amount >> 8;
                break;
            }
            case CondDo::CcTime: h.cc_time_pct += c.amount; break;
            case CondDo::Knock: h.knock += c.amount; break;
            case CondDo::CdReset: h.reset = h.reset || t.team != me.team; break;
            default: break;
        }
    }
    // [avl-b4] [U-719] my passive's damage rows count for every skill hit of mine (e.g. an edge on a target with no ally near it);
    // [avl-b5] so does its scaling (Yakone's moon)
    if (const SkillDef* p = me.kind == UnitKind::Champion ? me.skill[std::size_t(Slot::P)] : nullptr;
        p && p != e.def && p->kind == SkillKind::Passive && !me.st.has(StatusKind::Break)) {
        for (const SkillDef::Cond& c : p->conds)
            if (c.what && CondDo(c.then) == CondDo::Damage && cond_passes(c, me, &t, &e, e.ux(), e.uy()) != c.negate) h.dmg_pct += c.amount;
        h.dmg_pct += scale_pct(*p, me, t, 0);
    }
    h.dmg_pct = std::max(-100, h.dmg_pct);
    return h;
}

// [U-603] ---------------------------------------------------------------- marked ground
void World::leave_ground_mark(const Unit& u, const SkillDef& d, std::int32_t x, std::int32_t y, std::int32_t radius, int rank, int dur_pct) {
    const std::int64_t ms = std::int64_t(d.ground_ms + d.ground_ms_rank * std::max(0, rank - 1)) * dur_pct / 100;
    if (ms <= 0) return;
    if (ground_marks.size() >= 96) ground_marks.erase(ground_marks.begin());  // the oldest goes
    GroundMark g{x, y, std::max(16, radius), now_ms + ms, u.id, u.team, d.ground_mark, skill_sub(u, d), 0};
    if (u.team != Team::Neutral) g.seen = std::uint8_t(1u << team_slot(u.team));  // my team always knows it
    ground_marks.push_back(g);
}

void World::step_ground_marks() {
    std::erase_if(ground_marks, [&](const GroundMark& g) { return now_ms >= g.until_ms; });
    std::erase_if(ground_marks, [&](GroundMark& g) {  // [fin-kits] a side mark (vital) goes with its unit, beside it
        if (!g.on) return false;
        const Unit* o = find(g.on);
        if (!o || !o->alive) return true;
        const Unit* owner = find(g.owner);
        if (!owner || !owner->alive) return true;
        static constexpr int kSide[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        const std::int32_t reach = body_reach(*o->body, size_pct(*o)) + g.radius;
        g.x = o->ux() + kSide[g.side & 3][0] * reach, g.y = o->uy() + kSide[g.side & 3][1] * reach;
        return false;
    });
    for (GroundMark& g : ground_marks)  // a team that sees the place once keeps seeing the mark
        for (int t = 0; t < modes.teams; ++t)  // ([U-695] every team of the match: bit = its index)
            if (vision[std::size_t(t)].at_units(g.x, g.y)) g.seen |= std::uint8_t(1u << t);
}

// [U-602] a moving skill over my marked ground: its OverGround rows pass from now on; Speed / Size once
void World::cond_flight(Effect& e) {
    const Unit* me = find(e.owner);
    if (!me) return;
    for (std::size_t i = 0; i < e.def->conds.size(); ++i) {
        const SkillDef::Cond& c = e.def->conds[i];
        if (CondIf(c.what) != CondIf::OverGround || c.negate || ((e.cond_on >> i) & 1) || !my_ground(*me, c.value, e.ux(), e.uy())) continue;
        e.cond_on = std::uint8_t(e.cond_on | (1u << i));
        const std::int64_t pct = std::max(-90, c.amount) + 100;
        if (CondDo(c.then) == CondDo::Speed) {
            e.vx = std::int32_t(e.vx * pct / 100), e.vy = std::int32_t(e.vy * pct / 100);
            e.travel_left = std::int32_t(e.travel_left * pct / 100);
        } else if (CondDo(c.then) == CondDo::Size) {
            e.radius = std::int32_t(e.radius * pct / 100), e.width = std::int32_t(e.width * pct / 100);
            e.base_radius = std::int32_t(e.base_radius * pct / 100), e.base_width = std::int32_t(e.base_width * pct / 100);
        }
    }
}

// [U-607] ---------------------------------------------------------------- scaling
std::int32_t World::scale_pct(const SkillDef& d, const Unit& me, const Unit& t, std::int64_t waited_ms) const {
    std::int64_t steps = 0;
    switch (ScaleBy(d.scale_by)) {
        case ScaleBy::None: case ScaleBy::Count: return 0;
        case ScaleBy::Moon: steps = sky.moon_light_pct / 10; break;
        case ScaleBy::Sun: steps = sun_height_pct(sky) / 10; break;
        case ScaleBy::Hits: steps = recent_hits_from(t, me.id); break;
        case ScaleBy::Level: steps = me.level - 1; break;
        case ScaleBy::Marks:
            for (int i = 0; i < t.st.size(); ++i) steps += t.st[i].kind == StatusKind::Mark && t.st[i].source == me.id;
            break;
        case ScaleBy::MissingHp: steps = 100 - hp_pct(t); break;
        case ScaleBy::MyMissingHp: steps = 100 - hp_pct(me); break;
        case ScaleBy::Waited: steps = std::max<std::int64_t>(0, waited_ms) / 100; break;  // [fin-kits] per 0.1 s
        case ScaleBy::Pickups: steps = me.pickups; break;                                  // [fin-kits]
    }
    return std::int32_t(std::min<std::int64_t>(steps * d.scale_pm / 10, d.scale_max));
}

}  // namespace em
