#include "game/world.hpp"
#include "game/match/pipeline.hpp"
#include "game/loadout/sorcery.hpp"
#include <algorithm>
#include <limits>
#include <tuple>

namespace em {
namespace {
// Earliest point of contact along one simulation step. Search the approach
// half of the segment with integer math, including a tangent at either end.
constexpr int fraction = 65536;
int entry(int x, int y, int dx, int dy, int width, const Shape& body) {
    const auto len2 = std::int64_t(dx)*dx + std::int64_t(dy)*dy;
    int first = fraction + 1;
    for (int j=0; j<body.n; ++j) {
        const auto& c = body.c[j];
        const auto radius = std::int64_t(width) + c.r;
        const auto inside = [&](int t) {
            const auto px = x + std::int64_t(dx)*t/fraction;
            const auto py = y + std::int64_t(dy)*t/fraction;
            return dist2(px,py,c.x,c.y) <= radius*radius;
        };
        if (inside(0)) return 0;
        if (!len2) continue;
        const auto dot = (std::int64_t(c.x)-x)*dx + (std::int64_t(c.y)-y)*dy;
        int a=0, b=int(std::clamp<std::int64_t>(dot*fraction/len2,0,fraction));
        if (!inside(b)) {
            if (!inside(fraction)) continue;
            b=fraction;
        }
        while (a+1<b) {
            const int mid=(a+b)/2;
            if (inside(mid)) b=mid;
            else a=mid;
        }
        first=std::min(first,b);
    }
    return first;
}
} // namespace

const World::Volley* World::active_volley(const Unit& caster, const SkillDef& d) const {
    if (!d.volley_rounds) return nullptr;
    for (const auto& v : volleys)
        if (v.projectile.owner==caster.id && v.projectile.def==&d && v.end>now_ms) return &v;
    return nullptr;
}

void World::step_volleys() {
    std::erase_if(volleys,[&](Volley& v) {
        auto* u=find(v.projectile.owner);
        if (!u || !u->alive || !v.projectile.def || u->skill[std::size_t(v.slot)]!=v.projectile.def) return true;
        if (!u->st.can_cast() || now_ms>=v.end) {
            prepare_extra_shot(*u);
            return true;
        }
        const auto duration=v.end-v.start;
        if (duration<=0) return true;
        while (v.emitted<v.rounds && (now_ms-v.start)*v.rounds>=duration*v.emitted) {
            Effect pellet=v.projectile;
            pellet.x=u->x;
            pellet.y=u->y;
            pellet.arm_ms=now_ms;
            pellet.end_ms=now_ms+10000;
            if (pellet.target) {
                const Unit* locked=find(pellet.target);
                if (!locked || !locked->alive || !targetable(*locked)) return true;
            }
            spawn_fx(pellet);
            ++v.emitted;
        }
        return false;
    });
}

void World::grant_travel_shield(Effect& e, Unit& target) {
    if (!e.def || target.kind!=UnitKind::Champion || target.team!=e.team ||
        !target.alive || already_hit(e,target.id)) return;
    Unit* caster=find(e.owner);
    if (!caster || !caster->alive) return;
    mark_hit(e,target.id);
    const auto& d=*e.def;
    int amount=e.damage*100;
    if (d.shield_per_stack) {
        const auto* p=caster->skill[std::size_t(Slot::P)];
        if (p && p->stack_value>0)
            for (const auto& [key,points]:caster->stacks)
                if (key==p->stack_key)
                    amount+=int(std::clamp<std::int64_t>(std::int64_t(points/p->stack_value)*d.shield_per_stack,0,100'000'000));
    }
    const auto value=lol_given_shield(caster,sorcery::support(*this,*caster,target,d,amount),&target);
    int prior=0;
    if (e.back)
        for (int i=0;i<target.st.size();++i) {
            const auto& old=target.st[i];
            if (old.kind==StatusKind::Shield && old.source==caster->id && old.until_ms>now_ms)
                prior=std::max(prior,old.value);
        }
    if (value>0) {
        target.st.add(StatusKind::Shield,now_ms+std::max(1,d.dur_ms+d.dur_ms_rank*e.rank_steps),
                      prior+value,caster->id,status_rule(d));
        caster->stat_shielding+=value/100;
    }
}

void World::impact(Effect& e,std::uint32_t primary) {
    const SkillDef& d=*e.def;
    if (!primary && d.impact_hit_only) {e.dead=true;return;}
    const Unit* locked=primary?find(primary):nullptr;
    if (locked && d.impact_cc_delay_ms) {
        // Only the tagged unit takes the initial damage. The second phase
        // tracks that unit and applies control without dealing damage again.
        Effect direct=e;
        direct.target=primary;
        direct.impact_target=primary;
        direct.cc=StatusKind::Count;
        direct.knock=0;
        direct.x=locked->x;
        direct.y=locked->y;
        effect_hits(direct);
        e.damage=0;
        e.delayed_control=true;
        locked=find(primary);
    }
    if (locked && (d.impact_cc_delay_ms || d.impact_field || d.impact_champions)) e.x=locked->x,e.y=locked->y;
    e.id=next_id++;
    e.seed=e.id*2654435761u;
    e.contact_area=true;
    e.impact_target=primary;
    e.kind=d.impact_field?FxKind::Field:FxKind::Burst;
    e.geo=std::uint8_t(d.npoly>=6?Geo::Custom:Geo::Circle);
    e.radius=e.base_radius=d.impact_radius;
    e.vx=e.vy=e.width=e.base_width=e.length=e.base_length=0;
    e.travel_left=e.travel_total=e.inner=0;
    e.born_ms=now_ms;
    e.arm_ms=now_ms+d.impact_cc_delay_ms;
    e.end_ms=e.arm_ms+(d.impact_field?std::max(1,d.dur_ms+d.dur_ms_rank*e.rank_steps):500);
    e.nhit=0;
    e.target=0;
    e.pierce=false;
    e.dead=false;
    e.next_tick_ms=e.arm_ms;
    if (d.impact_sight && d.impact_sight_ms)
        obj_.vision.push_back({e.team,e.ux(),e.uy(),d.impact_sight,now_ms+d.impact_sight_ms});
    if (d.impact_field && primary) {
        const auto* caster=find(e.owner);
        if (caster && caster->champ>=0 && std::size_t(caster->champ)<champions().size()) {
            const auto& parts=champions()[std::size_t(caster->champ)].parts;
            for (std::size_t i=0;i<parts.size();++i) {
                const auto& pt=parts[i];
                if (!pt.part_follow_target || !pt.part_key || pt.part_key>caster->skill.size() ||
                    caster->skill[pt.part_key-1]!=e.def) continue;
                part_casts_.push_back({.owner=e.owner,.target=primary,.part=std::uint8_t(i),.slot=std::uint8_t(pt.part_key-1),
                    .at_ms=now_ms+pt.part_at_ms,.x=e.ux(),.y=e.uy(),.from_x=caster->ux(),.from_y=caster->uy()});
            }
        }
    }
    if (e.delayed_control) return;
    effect_hits(e);
    if (d.impact_field) e.next_tick_ms=now_ms+std::max(1,e.tick_ms);
    else e.visual_only=true;
}

bool World::projectile_contact(Effect& e,int from_x,int from_y) {
    const auto& d=*e.def;
    const int dx=e.ux()-from_x,dy=e.uy()-from_y;
    if (e.pierce && !d.impact_radius && !d.shield_pass) {
        // A narrow piercing shot may cross an entire body between snapshots.
        // Reuse the contact search without turning a pass into an explosion.
        const int end_x = e.x, end_y = e.y;
        for (std::size_t i = 0; i < units.size() && !e.dead; ++i) {
            const auto& u = units[i];
            if (!u.alive || u.team == e.team || already_hit(e,u.id) || !targetable(u) || !reaches(e,u)) continue;
            const int t = entry(from_x,from_y,dx,dy,e.radius,hitbox(u));
            if (t > fraction) continue;
            e.x = int(from_x + std::int64_t(dx)*t/fraction)*kSub;
            e.y = int(from_y + std::int64_t(dy)*t/fraction)*kSub;
            effect_hits(e);
        }
        e.x = end_x;
        e.y = end_y;
        return true;
    }
    int nearest=fraction+1;
    std::uint32_t first=0;
    for (Unit& u:units) {
        if (!u.alive || u.ward || u.is_structure() || u.kind==UnitKind::Inhibitor || already_hit(e,u.id)) continue;
        if (d.shield_pass) {
            if (u.team!=e.team || u.kind!=UnitKind::Champion) continue;
        } else {
            if (u.team==e.team || !targetable(u) || !reaches(e,u)) continue;
            if (e.target && d.targeted && u.id!=e.target) continue;
            if (d.impact_champions && u.kind!=UnitKind::Champion) continue;
            if (d.hits && !(d.hits & cat_bit(u.category()))) continue;
        }
        const int time=entry(from_x,from_y,dx,dy,e.radius,hitbox(u));
        if (time>fraction) continue;
        if (d.shield_pass) grant_travel_shield(e,u);
        else if (time<nearest || (time==nearest && u.id<first)) nearest=time,first=u.id;
    }
    if (d.shield_pass) return true;
    if (first) {
        e.x=int(std::int64_t(from_x)*kSub + std::int64_t(dx)*nearest*kSub/fraction);
        e.y=int(std::int64_t(from_y)*kSub + std::int64_t(dy)*nearest*kSub/fraction);
        impact(e,first);
    } else if (e.travel_left<=0) impact(e,0);
    return true;
}
// Sample at exact multiples of travel distance, independently of server tick rate.
// For a timed lob vx/vy are the complete displacement in subunits.
void World::lob_path_vision(const Effect& e, std::int32_t from_x, std::int32_t from_y) {
    const auto& d = *e.def;
    if (!d.path_sight_step || !d.path_sight_ms || !d.impact_sight) return;
    const int x = e.landing_x - e.vx, y = e.landing_y - e.vy;
    const auto len = isqrt(dist2(x, y, e.landing_x, e.landing_y));
    if (!len) return;
    const auto prev = isqrt(dist2(x, y, from_x, from_y));
    const auto now = isqrt(dist2(x, y, e.x, e.y));
    const std::int64_t gap = d.path_sight_step * kSub;
    for (auto at = (prev / gap + 1) * gap; at <= now && at < len; at += gap)
        obj_.vision.push_back({e.team, int((x + at*e.vx/len)/kSub), int((y + at*e.vy/len)/kSub),
                               d.impact_sight, now_ms + d.path_sight_ms});
}

// One effect carries the shot, pending fuse and eventual burst. A second fuse
// can detonate the first one without consuming its own payload or timer.
void World::step_fuse(Effect& e) {
    const auto& d = *e.def;
    const bool intercept = d.fuse_attach == 2;
    const bool flight = e.kind == FxKind::Bolt;
    if (flight) {
        const int from_x = e.x, from_y = e.y;
        const auto duration = std::max<std::int64_t>(1, e.end_ms - e.born_ms);
        const auto left = std::max<std::int64_t>(0, e.end_ms - now_ms);
        e.x = e.landing_x - int(left * e.vx / duration);
        e.y = e.landing_y - int(left * e.vy / duration);
        if (intercept) {
            const int dx = e.ux() - from_x/kSub, dy = e.uy() - from_y/kSub;
            int first = fraction + 1;
            for (const auto& unit : units) {
                if (unit.team == e.team || unit.kind != UnitKind::Champion || !unit.alive || unit.ward ||
                    !targetable(unit) || !reaches(e,unit)) continue;
                const int t = entry(from_x/kSub,from_y/kSub,dx,dy,e.radius,hitbox(unit));
                if (t <= fraction && (t < first || (t == first && unit.id < e.target)))
                    first = t, e.target = unit.id;
            }
            if (e.target) {
                e.x = from_x + int(std::int64_t(e.x - from_x) * first / fraction);
                e.y = from_y + int(std::int64_t(e.y - from_y) * first / fraction);
            }
        }
        lob_path_vision(e,from_x,from_y);
        if (!e.target && left > 0) return;
        const auto distance = isqrt(dist2(e.x,e.y,e.landing_x-e.vx,e.landing_y-e.vy))/kSub;
        e.kind = FxKind::Burst;
        e.radius = e.landing_radius;
        e.vx = e.vy = 0;
        for (int i = int(d.fuse_tiers.size()) - 1; i >= 0; --i) {
            const auto& tier = d.fuse_tiers[std::size_t(i)];
            if (!tier.distance || distance < tier.distance) continue;
            e.radius = tier.radius;
            e.damage = int(std::int64_t(e.damage) * tier.damage_pct / 100);
            e.knock = tier.knock;
            e.cc_val = tier.slow;
            break;
        }
        e.base_radius = e.radius;
        e.arm_ms = (e.target ? now_ms : e.end_ms) + d.delay_ms;
        e.end_ms = e.arm_ms + 300;
        if (intercept && e.target && d.cc2 == StatusKind::Slow)
            if (auto* victim = find(e.target)) apply_cc(e.src,e.owner,*victim,d.cc2,d.delay_ms,e.cc_val,e.sub,status_rule(d));
    }
    if (!intercept && !e.target && now_ms < e.arm_ms) {
        // Prefer a chain, then champions, then small units. Ties resolve by
        // allegiance, distance and unit id, independent of container order.
        std::tuple<int, int, std::int64_t, std::uint32_t> best{9,9,0,0};
        std::uint32_t previous = 0;
        const int radius = std::max(1,e.width/2);
        for (const auto& unit : units) {
            if (!unit.alive || unit.ward || unit.is_structure() || unit.kind==UnitKind::Inhibitor || !targetable(unit)) continue;
            const auto distance = dist2(e.ux(),e.uy(),unit.ux(),unit.uy());
            if (flight ? !touches(hitbox(unit),Circle{e.ux(),e.uy(),radius}) : distance > std::int64_t(radius)*radius) continue;
            const auto prior = std::ranges::find_if(fx,[&](const Effect& f) {
                return !f.dead && f.id != e.id && f.owner == e.owner && f.def == &d &&
                       f.kind == FxKind::Burst && f.target == unit.id && f.arm_ms > now_ms;
            });
            const auto score = std::tuple{prior != fx.end() ? 0 : unit.kind==UnitKind::Champion ? 1 : 2,
                                          int(unit.team==e.team),distance,unit.id};
            if (score < best) {
                best = score;
                e.target = unit.id;
                previous = prior == fx.end() ? 0 : prior->id;
            }
        }
        if (e.target) {
            if (!flight) e.arm_ms = now_ms + d.delay_ms, e.end_ms = e.arm_ms + 300;
            if (auto* victim = find(e.target); victim && victim->team!=e.team) {
                auto& visible = victim->shown_until[team_slot(e.team)];
                visible = std::max(visible,e.arm_ms);
            }
            if (previous) {
                auto& prior = *std::ranges::find(fx,previous,&Effect::id);
                prior.x = find(e.target)->x;
                prior.y = find(e.target)->y;
                prior.arm_ms = prior.next_tick_ms = now_ms;
                prior.end_ms = now_ms + 300;
                prior.stage = 2;
                effect_hits(prior);
            }
        }
    }
    if (e.target) {
        const auto* carrier = find(e.target);
        if (carrier && carrier->alive) e.x = carrier->x, e.y = carrier->y;
        else {
            e.target = 0;
            if (!intercept) e.arm_ms = now_ms, e.end_ms = now_ms + 300;
        }
    }
    if (now_ms >= e.arm_ms) {
        if (!intercept) e.cc = StatusKind::Count;  // A single bomb only damages.
        e.next_tick_ms = now_ms;
        effect_hits(e);
        return;
    }
    // Short, overlapping samples keep sight attached to the fuse as it moves.
    if (d.impact_sight && now_ms >= e.light_until) {
        obj_.vision.push_back({e.team,e.ux(),e.uy(),d.impact_sight,std::min(e.arm_ms,now_ms+125)});
        e.light_until = now_ms + 100;
    }
}
} // namespace em
