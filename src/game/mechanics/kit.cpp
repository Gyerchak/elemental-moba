// [U-614] Core (everywhere) champion-kit mechanics a champion maker sets as data: autoattack modes (split / merged hits,
// elements, heavy shots, ammo, range). Hooks live where the old code is (combat.cpp fire_auto, effects.cpp, casting.cpp).
#include <algorithm>
#include <format>
#include "game/world.hpp"
#include "game/mechanics/held_attack.hpp"
#include "game/loadout/aspects.hpp"  // [final-sim] (own_skill)

namespace em {

// ---------------------------------------------------------------- autoattack modes
const AutoAttackDef& World::auto_def(const Unit& u) const {
    static const AutoAttackDef kPlain{};
    if (u.kind != UnitKind::Champion || u.champ < 0) return kPlain;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    return u.auto_mode == 0 || u.auto_mode > c.auto_modes.size() || u.auto_mode >= c.modes ? c.autos : c.auto_modes[u.auto_mode - 1];
}

void World::set_auto_mode(Unit& u, int mode) {
    if (u.kind != UnitKind::Champion) return;
    const int n = std::clamp<int>(champions()[std::size_t(u.champ)].modes, 1, 4);
    u.auto_mode = std::uint8_t(std::clamp(mode, 0, n - 1));
    u.auto_ammo = -1;    // the new mode comes full
    recompute_stats(u);  // its range
}

namespace {
// Does its autoattack count as ranged (for the projectile and for ranged / melee evasion)?
bool auto_ranged(const Unit& u) {
    return u.stats.range == Range::Ranged || u.kind == UnitKind::Turret || u.kind == UnitKind::Nexus ||
           (u.kind == UnitKind::Minion && u.mtype != MinionType::Melee && u.mtype != MinionType::Super);
}
}  // namespace

// One hit of an autoattack leaves: a melee hit lands now; a ranged one flies (a homing projectile, a fan of pellets, or a
// shot that lands as an area later).
void World::release_auto(Unit& u, Unit& t, std::int32_t dmg, SubElement sub, bool crit, AttackBonus bonus) {
    const AutoAttackDef& a = auto_def(u);
    const bool projectile = bonus.weapon != Arsenal::Siphon && auto_ranged(u) && (u.kind != UnitKind::Champion || champions()[std::size_t(u.champ)].auto_projectile);
    const AutoCc cc = next_auto_cc_;  // an empowered hit's crowd control (fire_auto) goes with it
    next_auto_cc_ = {};
    const std::uint8_t arm = next_auto_arm_;  // [U-694] what its on-attack counting armed (fire_auto) goes with it too
    next_auto_arm_ = 0;
    Effect e;
    e.team = u.team;
    e.owner = u.id;
    e.cc = cc.kind, e.cc_ms = cc.ms, e.cc_val = cc.val;
    e.sub = sub;
    e.flow = sub != SubElement::Physical ? flow_of(sub) : Flow::Plain;
    e.x = u.x, e.y = u.y;
    e.damage = dmg;
    e.crit = crit;
    e.physical = sub == SubElement::Physical;
    e.src = u.stats;
    e.armed = arm;
    e.attack_bonus = bonus;
    e.missed = auto_ranged(u) && uphill_miss(u, t, true);  // [U-696] the classic Dota-like era rolls the uphill miss when it leaves
    if (fire_family(sub)) e.light = 96;
    if (a.land_ms > 0) {  // [U-614] a heavy shot: it lands where the target stands now, as an area
        e.kind = FxKind::Burst;
        e.auto_shot = true;
        e.x = t.x, e.y = t.y;
        e.radius = std::max<std::int32_t>(30, a.land_radius);
        e.arm_ms = now_ms + a.land_ms;
        e.end_ms = e.arm_ms + 300;
        spawn_fx(e);
        return;
    }
    // [U-690] (sec-smite) an aimed autoattack (Mech::MouseAttack, smite_rules.cpp): one straight shot along the aim, it can miss
    const bool aimed = projectile && u.aim_until > now_ms && allows(Mech::MouseAttack);
    if (a.pellets > 0 || aimed) {  // [U-614] a shotgun: pellets in a fan, straight, each stops on the first enemy (walls stop them)
        const Dir to = aimed ? dir_of(std::int64_t(u.aim_x) - u.ux(), std::int64_t(u.aim_y) - u.uy()) : dir_of(std::int64_t(t.x) - u.x, std::int64_t(t.y) - u.y);
        const std::int64_t reach = aimed ? std::int64_t(u.attack_range) + body_reach(*u.body, size_pct(u)) + 160
                                         : isqrt(dist2(u.ux(), u.uy(), t.ux(), t.uy())) + body_reach(*t.body, size_pct(t)) + 120;
        const std::int32_t speed_sub = 2'400 * kSub / std::int32_t(cfg.tick_hz);
        const int n = std::max<int>(1, a.pellets);
        for (int k = 0; k < n; ++k) {
            // the fan: kDirs has 64 steps of 5.625°; pellet k turns from −spread / 2 to +spread / 2
            const int deg = n > 1 ? a.spread * k / (n - 1) - a.spread / 2 : 0;
            const Dir r = kDirs[std::size_t((deg * 64 / 360 + 64) & 63)];
            const Dir d{std::int32_t((std::int64_t(to.x) * r.x - std::int64_t(to.y) * r.y) / kOne),
                        std::int32_t((std::int64_t(to.x) * r.y + std::int64_t(to.y) * r.x) / kOne)};
            Effect p = e;
            p.armed = k == 0 ? arm : 0;  // ([U-694] the first pellet carries the marks)
            if (k) p.attack_bonus = {};
            p.kind = FxKind::Bolt;
            p.auto_shot = true;
            p.dir = d;
            p.radius = 12, p.width = 24;
            p.vx = d.x * speed_sub / kOne, p.vy = d.y * speed_sub / kOne;
            p.travel_left = std::int32_t(reach * kSub);
            p.travel_total = p.travel_left;
            p.end_ms = now_ms + 2'000;
            spawn_fx(p);
        }
        return;
    }
    if (!projectile) {  // melee, or a ranged champion whose autos hit at once [U-186]
        auto_armed_ = arm;
        const bool hit = !e.missed && land_auto(&u, t, dmg, sub, sub == SubElement::Physical, crit, &u.stats, bonus);
        auto_armed_ = 0;
        if (hit && cc.kind != StatusKind::Count) apply_cc(u.stats, u.id, t, cc.kind, cc.ms, cc.val, sub);
        return;
    }
    e.kind = u.kind == UnitKind::Turret || u.kind == UnitKind::Nexus ? FxKind::TowerShot : FxKind::Auto;
    e.target = t.id;
    if (u.kind == UnitKind::Champion && champions()[std::size_t(u.champ)].element != Element::None)
        e.heat = champions()[std::size_t(u.champ)].auto_heat;  // [U-534] its colour
    e.radius = e.kind == FxKind::TowerShot ? 26 : 14;
    e.end_ms = now_ms + 3'000;
    e.length = e.kind == FxKind::TowerShot ? 1'400 : 1'800;  // speed units/s
    if (u.kind == UnitKind::Turret && mode_on(MB::Match)) e.length = mode_rules().at(ML::TurretShotSpeed, u.tier, e.length);
    if (bonus.weapon >= 0) {
        constexpr int speeds[]{3000, 0, 1500, 1700, 5000};
        e.length = speeds[bonus.weapon];
    }
    // A long blink can take a homing shot beyond its normal three seconds. Allow two map
    // diagonals of flight while still bounding the lifetime of a reflected or stalled shot.
    if (swing_hold(u) == kUnlimitedSwingHold && e.length > 0) {
        const auto diagonal = isqrt(2LL * kMapUnits * kMapUnits);
        e.end_ms = now_ms + std::max<std::int64_t>(3'000, 2'000 * diagonal / e.length);
    }
    spawn_fx(e);
}

// An autoattack hit arrives (melee at once, a projectile when it lands): evasion, the damage (a divided auto: part of it
// as its second element), the on-hit extras.
bool World::land_auto(Unit* u, Unit& t, std::int32_t dmg, SubElement sub, bool physical, bool crit, const Stats* src, AttackBonus bonus) {
    if (t.take_at && (!u || u->kind != UnitKind::Turret)) return false;
    if (u && u->st.has(StatusKind::Blind) && allows(Mech::BlindMiss)) return false;  // [U-694] League: a blinded attacker's autoattacks miss
    if (u && auto_evaded(*u, t, sub, auto_ranged(*u))) return false;  // [U-476][U-588] evasion (chances.cpp)
    const auto pre_hit_hp = t.hp;
    hit_flags_ = crit ? kHitCrit : 0;     // [U-463]
    std::int32_t part = 0;
    if (u) {
        const AutoAttackDef& a = auto_def(*u);
        if (a.sub2 != 255 && a.sub2_pct > 0) {  // [U-614] the second element's share
            part = dmg * std::clamp<int>(a.sub2_pct, 0, 100) / 100;
            deal_damage(u, t, part, SubElement(a.sub2), SubElement(a.sub2) == SubElement::Physical, true, src);
        }
    }
    deal_damage(u, t, dmg - part, sub, physical, true, src);
    hit_flags_ = 0;
    if (!u) return true;
    if (bonus.weapon >= 0 && u->innate() == Innate::Arsenal)
        arsenal_hit(*u, t, bonus.weapon, pre_hit_hp - std::max(0, t.hp), dmg, false);
    if (bonus.slot && bonus.slot < u->skill.size() && u->team != t.team && league_combat()) {
        const auto* d = u->skill[bonus.slot];
        if (d && held_attack::matches(*d) && d == u->emp_def && u->emp_hits && now_ms < u->emp_until) {
            // Centre each pulse on the struck target, even on a killing blow.
            Effect pulse;
            pulse.team = u->team;
            pulse.owner = u->id;
            pulse.def = d;
            pulse.x = t.x;
            pulse.y = t.y;
            pulse.dir = u->face;
            pulse.sub = d->sub;
            pulse.physical = !d->arcane;
            pulse.src = src ? *src : u->stats;
            pulse.rank_steps = std::uint8_t(std::max(0,int(u->ab[bonus.slot].rank)-1));
            const bool last = --u->emp_hits == 0;
            pulse.stage = last ? 2 : 1;
            pulse.damage = bonus.damage - (last ? held_attack::health_damage(*d,t,pulse.rank_steps) : 0);
            if (last) {
                pulse.cc = d->stages[1].cc;
                pulse.cc_val = d->cc_val;
                pulse.cc_ms = d->stages[1].cc_ms;
            } else u->emp_until = empower_after_use(*d,now_ms,u->emp_until,u->emp_hits);
            held_attack::synchronize(*this,*u,*d,bonus.slot);
            impact(pulse,t.id);
            spawn_fx(pulse);
            bonus = {};
        }
    }
    if (u->kind == UnitKind::Champion && u->team != t.team && t.alive && league_combat())
        league_attack_bonus(*u, t, bonus, src);
    if (u->kind == UnitKind::Champion && t.team != u->team) gain_charge(*u, 1), own_gain(*u, champions()[std::size_t(u->champ)].own.per_auto);
    item_stack_event(*u, 1);  // [U-657] item stacks per hit ([U-694] only one that lands: on-hit)
    auto_extras(*u, t, dmg, sub, physical, pre_hit_hp);  // [U-217]
    if (u->kind == UnitKind::Champion && has_passive(*u, PassiveId::Frostbite)) apply_cc(src ? *src : u->stats, u->id, t, StatusKind::Cooling, 1'000, 15, SubElement::Ice);  // ([fin-bending] [U-59] a cold slow)
    return true;
}

// Every tick: the later hits of split autoattacks, the end of a skill's autoattack mode.
void World::prepare_extra_shot(Unit& u) {
    const auto* passive = u.skill[0];
    if (passive && passive->extra_shot_ms && u.alive && !u.st.has(StatusKind::Break))
        empower_autos(u,*passive);
}

void World::step_kit() {
    std::erase_if(auto_hits_, [&](const PendingHit& h) {
        if (h.at_ms > now_ms) return false;
        Unit* u = find(h.owner);
        Unit* t = find(h.target);
        if (!u || !u->alive) return true;
        if (h.followup_pct && (!t || !t->alive || !targetable(*t) || t->team==u->team)) {
            t = nullptr;
            int closest = u->attack_range + 50;
            for (Unit& candidate : units) {
                if (!candidate.alive || candidate.team==u->team || candidate.ward || candidate.is_structure() ||
                    !targetable(candidate) || !visible_to(u->team,candidate)) continue;
                const auto gap = edge_gap(*u,candidate);
                if (gap>closest || (gap==closest && t && candidate.id>t->id)) continue;
                closest=int(gap);
                t=&candidate;
            }
        }
        if (!t || !t->alive || !targetable(*t)) return true;
        const bool melee = u->stats.range != Range::Ranged;
        if (melee && edge_gap(*u, *t) > u->attack_range + 60) return true;  // it stepped away from the swing
        const int pct=h.followup_pct && t->kind!=UnitKind::Minion ? h.followup_pct : 100;
        release_auto(*u,*t,int(std::int64_t(h.dmg)*pct/100),h.sub,h.crit);
        if (h.followup_pct) {
            for (int i=1;i<=4;++i)
                if (const auto* d=u->skill[i]; d && d->extra_shot_refund_ms) {
                    const int refund=t->kind==UnitKind::Champion?d->extra_shot_champ_ms:d->extra_shot_refund_ms;
                    u->ab[i].cd_end_ms=std::max(now_ms,u->ab[i].cd_end_ms-refund);
                }
        }
        return true;
    });
    std::erase_if(echoes_, [&](const Echo& ec) {  // [U-614] repeated damage: the marks go off
        if (ec.until > now_ms) return false;
        Unit* d = find(ec.dst);
        Unit* s = find(ec.src);
        if (d && d->alive) {
            d->st.consume(StatusKind::Mark, ec.src, 0);
            if (const std::int64_t pts = ec.sum * ec.pct / 100 / 100; pts > 0) {
                echo_pop_ = true, dmg_type_ = 1, dmg_tag_ = {DmgFrom::Skill};
                if (s) for (std::size_t sl = 0; sl < s->skill.size(); ++sl) if (s->skill[sl] == ec.def) dmg_tag_.slot = std::uint8_t(sl);
                deal_damage(s, *d, std::int32_t(std::min<std::int64_t>(pts, 1'000'000)), ec.sub, ec.sub == SubElement::Physical, false);
                echo_pop_ = false, dmg_type_ = 0, dmg_tag_ = {};
            }
        }
        return true;
    });
    legends_step();  // [avl-b2] [U-719] projections, giant forms, lost bending (legends.cpp)
    for (Unit& u : units) {
        if (u.kind == UnitKind::Champion) form_step(u);
        step_evolution(u);  // [fin-kits]
        step_pets(u);       // [avl-b3] [U-719] E6 (companions.cpp)
        kit_rise_step(u);   // [sec-roles] [U-614] falling champion stacks, the alive revive
        if (u.auto_mode_until && u.auto_mode_until <= now_ms) {
            u.auto_mode_until = 0;
            set_auto_mode(u, u.auto_mode_back);
        }
        if (u.form_on && u.form_until && u.form_until <= now_ms) set_form(u, false);  // the form is over
        if (u.overheat_until && u.overheat_until <= now_ms) u.overheat_until = 0, u.res = 0;  // cooled down: empty
        if (u.emp_hits && u.emp_until <= now_ms) {  // the empowered autoattacks were not used in time
            if (u.emp_def && held_attack::matches(*u.emp_def)) {
                const auto slot = slot_of(u,u.emp_def);
                if (slot < u.ab.size()) u.ab[slot].mc = {};
                u.emp_until = 0;
            }
            u.emp_hits = 0, u.emp_def = nullptr;
            recompute_stats(u);
        }
    }
}

// ---------------------------------------------------------------- hit counters, empowered autoattacks
// Count completed casts (kind 0) or qualifying hits (kind 1 autoattack, 2 skill) for the passive. Return true
// on the proc_every-th event. The count resets after the window or when proc_same_target changes target.
bool World::count_hit(Unit& u, const Unit* target, std::uint8_t kind) {
    const SkillDef* p = u.skill[std::size_t(Slot::P)];
    if (!p || (kind != 0 && !((p->proc_counts ? p->proc_counts : p->proc) & kind))) return false;
    const std::uint32_t on = target ? target->id : 0;
    if ((p->proc_window_ms > 0 && now_ms - u.hit_count_ms > p->proc_window_ms) || (p->proc_same_target && on != u.hit_count_on)) u.hit_count = 0;
    u.hit_count_on = on, u.hit_count_ms = now_ms;
    if (++u.hit_count < p->proc_every) return false;
    u.hit_count = 0;
    return true;
}

// ---------------------------------------------------------------- charges that come back by what happens
void World::gain_charge(Unit& u, std::uint8_t why, const SkillDef* by) {
    if (u.kind != UnitKind::Champion) return;
    for (std::size_t sl = 0; sl < u.skill.size(); ++sl) {
        const SkillDef* d = u.skill[sl];
        AbilityRt& a = u.ab[sl];
        if (!d || d->charges == 0 || a.charges_used == 0) continue;
        const std::uint8_t on = d->charge_on & why;
        if (!on || (on == 2 && d != by)) continue;  // bit 2: only this skill's own hits
        --a.charges_used;
        if (a.charges_used == 0) a.charge_next_ms = 0;
        a.cd_end_ms = std::min(a.cd_end_ms, now_ms + d->charge_gap_ms);  // a charge is ready (after the gap)
    }
}

// ---------------------------------------------------------------- empowered skills, the own resource bar
// Before a cast: an empowerment of my next skills (SkillDef empower_skills) is used up on it, a full own bar that empowers
// (ChampionDef own.at_full 1) is spent on it, and the danger zone of the bar (own.high_from) adds its %.
void World::skill_boost(Unit& u, std::size_t slot) {
    u.boost_pct = u.boost_size = 0;
    if (u.kind != UnitKind::Champion) return;
    if (u.esk_n && now_ms < u.esk_until && u.esk_def && u.skill[slot] != u.esk_def &&
        (u.esk_def->empower_slots == 0 || ((u.esk_def->empower_slots >> slot) & 1))) {
        u.boost_pct = std::int16_t(u.boost_pct + u.esk_def->empower_skill_pct), u.boost_size = std::int16_t(u.boost_size + u.esk_def->empower_skill_size);
        if (--u.esk_n == 0) u.esk_def = nullptr;
    }
    const ChampionDef::OwnResource& o = champions()[std::size_t(u.champ)].own;
    if (o.at_full == 1 && u.res_max > 0 && u.res >= u.res_max) {  // Rengar-like: the full bar empowers this cast and is spent
        u.boost_pct = std::int16_t(u.boost_pct + o.full_pct);
        u.res = 0;
    } else if (o.high_pct && u.res_max > 0 && std::int64_t(u.res) * 100 >= std::int64_t(u.res_max) * o.high_from) {
        u.boost_pct = std::int16_t(u.boost_pct + o.high_pct);
    }
}

void World::own_gain(Unit& u, std::int32_t amount) {
    if (amount <= 0 || u.res_max <= 0 || u.overheat_until > now_ms) return;
    u.res = std::min(u.res_max, u.res + amount);
    u.own_gain_ms = now_ms;
    const ChampionDef::OwnResource& o = champions()[std::size_t(u.champ)].own;
    if (o.at_full == 3 && u.res >= u.res_max && !u.form_on) {  // a full bar: the second form (like a small-big creature)
        u.res = 0;
        u.form_until = now_ms + std::max(1'000, o.full_ms);
        set_form(u, true);
    }
    if (o.at_full == 2 && u.res >= u.res_max) {  // overheat (like Rumble): silenced, the autoattacks burn hotter; then the bar is empty
        u.overheat_until = now_ms + std::max(500, o.full_ms);
        u.st.add(StatusKind::Silence, u.overheat_until, 0, u.id);
        interrupt(u, kIntSilence);
    }
}

// ---------------------------------------------------------------- blocks
// A guard (StatusKind::Guard) blocks every hit whose source stands within its arc round guard_dir (value 0 / ≥ 360 = all round).
bool World::guarded(const Unit* src, const Unit& dst) const {
    if (!src || src == &dst || !dst.st.has(StatusKind::Guard)) return false;
    const std::int32_t arc = dst.st.value(StatusKind::Guard);
    if (arc <= 0 || arc >= 360) return true;
    const Dir to = dir_of(std::int64_t(src->x) - dst.x, std::int64_t(src->y) - dst.y);
    const std::int64_t dot = (std::int64_t(to.x) * dst.guard_dir.x + std::int64_t(to.y) * dst.guard_dir.y) / kOne;
    return dot >= kDirs[std::size_t((arc / 2) * 64 / 360) & 63].x;  // within half the arc (kDirs: 64 steps, x = cos)
}

// ---------------------------------------------------------------- gold as a skill effect
// An ally it reaches gets the gold; an enemy it reaches gives it to me. gold_own: it comes out of my purse (a gift / a transfer).
void World::give_gold(Unit& from, Unit& to, const SkillDef& d) {
    Unit& gets = to.team == from.team ? to : from;
    std::int32_t g = d.gold_give;
    if (d.gold_own) {
        if (&gets == &from) return;  // (my own gold to myself: nothing)
        g = std::min(g, from.gold);
        from.gold -= g;
    }
    if (g <= 0) return;
    earn_gold(gets, g);
    rewards.push_back({gets.id, to.ux(), to.uy(), g, 0, now_ms});  // the "+g" text where it happened
}

// ---------------------------------------------------------------- the second form
void World::set_form(Unit& u, bool on) {
    if (u.kind != UnitKind::Champion || u.form_on == on) return;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    for (std::size_t k = 0; k < c.form.size(); ++k) {
        if (c.form[k].kind == SkillKind::None) continue;
        const std::size_t sl = std::size_t(Slot::Q) + k;
        if (on) u.form_keep[k] = u.skill[sl], u.skill[sl] = &c.form[k];
        else u.skill[sl] = u.form_keep[k];
        std::swap(u.ab[sl].cd_end_ms, u.form_cd[k]);  // each form keeps its own cooldowns
        u.ab[sl].mc = {};
    }
    u.form_on = on;
    recompute_stats(u);
}

void World::empower_autos(Unit& u, const SkillDef& d) {
    const bool more = d.empower_max > 0 && u.emp_def == &d && u.emp_hits && u.emp_until > now_ms;  // [U-614] holding things: one more
    u.emp_hits = std::uint8_t(more ? std::min<int>(u.emp_hits + std::max<int>(1, d.empower_hits), d.empower_max) : std::max<int>(1, d.empower_hits));
    u.emp_def = &d;
    u.emp_until = empower_deadline(d, now_ms);
    recompute_stats(u);  // its range
}

// ======================================================================== [fin-kits] [U-614] the last kit mechanics of the League and core lists
// ---------------------------------------------------------------- marks others set off (Leona-like), marks on a side (Fiora-like vitals)
namespace {
// who sets a mark off (SkillDef mark_trigger bits): 1 an ally champion's autoattack, 2 an ally champion's skill, 4 my autoattack, 8 my skill
std::uint8_t trigger_bit(const Unit& src, const Unit& owner, bool is_auto) {
    if (src.id == owner.id) return is_auto ? 4 : 8;
    if (src.team != owner.team || src.kind != UnitKind::Champion) return 0;
    return is_auto ? 1 : 2;
}
constexpr int kSideReach = 1'000;  // a passive's side mark goes on an enemy champion this close
}  // namespace

int World::side_of(const Unit& t, const Unit& from) const {
    const std::int64_t dx = std::int64_t(from.ux()) - t.ux(), dy = std::int64_t(from.uy()) - t.uy();
    return std::abs(dx) >= std::abs(dy) ? (dx >= 0 ? 1 : 3) : (dy >= 0 ? 2 : 0);
}

// A hit on dst (not a burn, a passive's or a mark's own damage): my marks with mark_trigger that this hitter may set off go off, and one
// side mark whose side the hitter stands on
void World::mark_set_off(Unit* src, Unit& dst, bool is_auto, DmgFrom from) {
    if (!src || src == &dst || !allows(Mech::Marks) || from == DmgFrom::Burn || from == DmgFrom::Passive || from == DmgFrom::Keystone) return;
    struct Hit { Unit* owner; const SkillDef* d; std::int32_t id; std::int64_t until; int damage; };
    std::array<Hit, 4> found{};
    std::size_t n = 0;
    for (int i = 0; i < dst.st.size() && n < found.size(); ++i) {
        const Status& m = dst.st[i];
        if (m.kind != StatusKind::Mark || m.value <= 0 || m.value > 255) continue;
        Unit* o = find(m.source);
        if (!o || !o->alive || o->team == dst.team) continue;
        for (const SkillDef* s : o->skill)
            if (s && s->mark == m.value && s->mark_trigger && !s->mark_sides && (s->mark_trigger & trigger_bit(*src, *o, is_auto))) {
                if (m.mark_damage && from != DmgFrom::Skill) break;
                found[n++] = {o, s, m.value, m.until_ms, m.mark_damage};
                break;
            }
    }
    for (std::size_t i = 0; i < n && dst.alive; ++i) {
        const auto& hit = found[i];
        Unit& owner = *hit.owner;
        const auto& d = *hit.d;
        if (hit.until <= now_ms || !dst.st.consume(StatusKind::Mark, owner.id, hit.id)) continue;
        if (!d.mark_arm_ms) {
            pay_mark(owner, dst, d, hit.damage);
            continue;
        }
        if (now_ms < hit.until - d.mark_ms + d.mark_arm_ms) {
            if (d.mark_slow_ms) apply_cc(owner.stats, owner.id, dst, StatusKind::Slow, d.mark_slow_ms, d.cc_val, d.sub, status_rule(d));
            continue;
        }
        const auto sl = slot_of(owner, &d);
        if (sl >= owner.skill.size()) continue;
        const int rk = std::max(0, int(owner.ab[sl].rank) - 1);
        const bool monster = dst.kind == UnitKind::Monster || dst.kind == UnitKind::Boss;
        const int ms = (monster && d.mark_monster_ms ? d.mark_monster_ms : d.cc_ms) + rk * d.cc_ms_rank;
        apply_cc(owner.stats, owner.id, dst, d.cc, ms, 0, d.sub, status_rule(d));
        if (monster) {
            const auto payload = resolved(owner, Slot(sl)).damage;
            if (payload > 0) {
                const auto keep = dmg_tag_;
                const auto prior = dmg_type_;
                dmg_tag_ = {DmgFrom::Passive, std::uint8_t(sl)};
                dmg_type_ = d.dmg_type;
                deal_damage(&owner, dst, std::int32_t(std::min<std::int64_t>(payload, 1'000'000)), skill_sub(owner, d), !d.arcane, false);
                dmg_type_ = prior;
                dmg_tag_ = keep;
            }
        } else if (!dst.st.immune_to(kCcDebuff)) {
            const auto& c = d.stat_changes[0];
            if (c.key != StatKey::Count && c.how == 0)
                add_timed_stat(dst, c.key, c.value - rk*d.mark_stat_rank, c.pct, c.ms, c.stacks, owner.id, status_rule(d));
        }
    }
    if (!dst.alive) return;
    for (std::size_t i = 0; i < ground_marks.size(); ++i) {
        const GroundMark g = ground_marks[i];
        if (g.on != dst.id || !g.def || g.until_ms <= now_ms) continue;
        Unit* o = find(g.owner);
        const std::uint8_t trig = g.def->mark_trigger ? g.def->mark_trigger : 4 | 8;
        if (!o || !o->alive || (g.def->kind == SkillKind::Passive && o->st.has(StatusKind::Break)) ||
            !(trig & trigger_bit(*src, *o, is_auto)) || side_of(dst, *src) != g.side) continue;
        ground_marks.erase(ground_marks.begin() + std::ptrdiff_t(i));
        pay_mark(*o, dst, *g.def);
        return;  // (one side mark a hit)
    }
}

void World::pay_mark(Unit& owner, Unit& dst, const SkillDef& d, int damage) {
    const std::int64_t pts = damage ? damage : d.mark_pop + std::int64_t(d.mark_pop_lvl) * std::max(0, owner.level - 1) +
                             std::int64_t(dst.stats.health.total()) / 100 * d.mark_pop_hp / 10'000;
    const SubElement sub = skill_sub(owner, d);
    wall_flash(dst, sub);  // (seen where it goes off)
    if (pts <= 0) return;
    const std::int32_t before = dst.hp;
    const DmgTag keep = dmg_tag_;
    const std::uint8_t keep_type = dmg_type_;
    dmg_tag_ = {DmgFrom::Passive}, dmg_type_ = d.dmg_type;
    deal_damage(&owner, dst, std::int32_t(std::min<std::int64_t>(pts, 1'000'000)), sub, sub == SubElement::Physical && !(league_combat() && d.arcane), false);
    dmg_tag_ = keep, dmg_type_ = keep_type;
    if (const std::int64_t h = std::int64_t(std::max(0, before - dst.hp)) * d.mark_pop_heal / 100; h > 0 && owner.alive) heal(owner, std::int32_t(h), &owner);
}

// side marks on o: one on a random side (it replaces my older ones of this skill there) or all four; shown as marked ground beside it
void World::put_side_marks(const Unit& owner, const Unit& o, const SkillDef& d) {
    if (!d.mark_sides || !o.alive || !allows(Mech::Marks)) return;
    std::erase_if(ground_marks, [&](const GroundMark& g) { return g.on == o.id && g.owner == owner.id && g.def == &d; });
    const int first = d.mark_sides >= 4 ? 0 : int(random() % 4), count = d.mark_sides >= 4 ? 4 : 1;
    for (int k = 0; k < count; ++k) {
        if (ground_marks.size() >= 96) ground_marks.erase(ground_marks.begin());  // the oldest goes (as leave_ground_mark)
        GroundMark g{o.ux(), o.uy(), 45, now_ms + std::max(1'000, d.mark_ms), owner.id, owner.team, d.mark, skill_sub(owner, d), 0};
        if (owner.team != Team::Neutral) g.seen = std::uint8_t(1u << team_slot(owner.team));
        g.on = o.id, g.side = std::uint8_t((first + k) & 3), g.def = &d;
        ground_marks.push_back(g);
    }
}

bool World::vital_near(Unit& u, const SkillDef& p) {
    if (!allows(Mech::Marks)) return false;
    const Unit* best = nullptr;
    std::int64_t bd = std::int64_t(kSideReach) * kSideReach;
    for (const Unit& o : units)
        if (o.alive && o.kind == UnitKind::Champion && o.team != u.team && targetable(o) && visible_to(u.team, o))
            if (const std::int64_t d2 = dist2(o.ux(), o.uy(), u.ux(), u.uy()); d2 <= bd) best = &o, bd = d2;
    if (best) put_side_marks(u, *best, p);
    return best != nullptr;
}

// ---------------------------------------------------------------- skills that evolve (Kai'Sa-like)
// [final-sim] what a key of mine holds by itself: its own skill (evolved: the evolved one) with my picked aspects (nullptr: Q F G)
// ([U-732] and my picked talents' changes)
const SkillDef* World::own_skill(const Unit& u, std::size_t sl) const {
    if (u.kind != UnitKind::Champion || u.champ < 0) return nullptr;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    const int step = evolve_step(u, sl);
    if (step >= 2) return &c.evolved_more[(sl - std::size_t(Slot::Q)) * 2 + std::size_t(step - 2)];  // [U-734] (aspects change the 1st evolution only)
    if (const SkillDef* a = aspect_skill(u.champ, int(sl), u.loadout.aspects, step == 1, talent_picks(u))) return a;
    return step == 1 ? &c.evolved[sl - std::size_t(Slot::Q)] : champion_skill(c, int(sl));
}

int World::evolve_step(const Unit& u, std::size_t sl) const {
    if (u.kind != UnitKind::Champion || u.champ < 0 || sl < std::size_t(Slot::Q) || sl > std::size_t(Slot::R) || !((u.evolved >> sl) & 1)) return 0;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    const std::size_t k = sl - std::size_t(Slot::Q);
    if (c.evolved[k].kind == SkillKind::None) return 0;
    if (((u.evolved3 >> sl) & 1) && c.evolved_more[k * 2 + 1].kind != SkillKind::None) return 3;
    return ((u.evolved2 >> sl) & 1) && c.evolved_more[k * 2].kind != SkillKind::None ? 2 : 1;
}

void World::step_evolution(Unit& u) {
    if (u.kind != UnitKind::Champion || u.champ < 0 || !u.alive) return;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    if (std::ranges::all_of(c.evolved, [](const SkillDef& d) { return d.kind == SkillKind::None; })) return;
    for (std::size_t k = 0; k < c.evolved.size(); ++k) {
        const std::size_t sl = std::size_t(Slot::Q) + k;
        const int step = evolve_step(u, sl);  // [U-734] the key's next evolution: evolved, then evolved2, evolved3
        if (step >= 3) continue;
        const SkillDef& ev = step == 0 ? c.evolved[k] : c.evolved_more[k * 2 + std::size_t(step - 1)];
        std::uint8_t& done = step == 0 ? u.evolved : step == 1 ? u.evolved2 : u.evolved3;
        if (ev.kind == SkillKind::None || (!ev.chakra && !allows(Mech::Evolution))) continue;  // ([avl-b4] [U-719] E8 a chakra: everywhere)
        const bool by_stat = ev.evolve_stat != StatKey::Count && stat_value(u.stats, ev.evolve_stat) >= ev.evolve_at;
        const bool by_level = ev.evolve_level > 0 && u.level >= ev.evolve_level;
        if ((!by_stat && !by_level) || u.lent[sl].on || u.steal_slot == sl) continue;  // (a borrowed or stolen skill on the key: later)
        done = std::uint8_t(done | 1u << sl);
        // [final-sim] with my aspects on it too (they were lost); a scepter holding the key gives it back after it (it was overwritten)
        const SkillDef* to = own_skill(u, sl);
        if (u.form_on && c.form[k].kind != SkillKind::None) u.form_keep[k] = to;  // (in the second form: after it)
        else if (u.scepter_slot == sl) u.scepter_keep = to;
        else u.skill[sl] = to;
        u.ab[sl].mc = {};
        add_feed(ev.chakra ? std::format("{} opens a chakra: {}", u.name, ev.name) : std::format("{}'s {} evolves", u.name, "QWER"[k]));
    }
}

// ---------------------------------------------------------------- projectiles that split, bounce, come back; recasts that set things off
void World::effect_ended(const Effect& e) {
    if (!e.def || e.kind != FxKind::Bolt || e.dash || e.auto_shot) return;
    const SkillDef& d = *e.def;
    if (d.split && !e.piece && !e.lost_bounce_target) split_bolt(e);
    if (e.can_bounce()) {  // A fresh hit or a lost secondary lock. Prefer champions.
        const Unit* best = nullptr;
        std::int64_t bd = 0;
        const std::int64_t reach = std::max<std::int32_t>(100, d.bounce_range);
        for (const Unit& o : units) {
            if (!o.alive || o.team == e.team || o.team == Team::Neutral || o.is_structure() || !targetable(o) || already_hit(e, o.id)) continue;
            const std::int64_t d2 = dist2(o.ux(), o.uy(), e.ux(), e.uy());
            if (d2 > reach * reach) continue;
            const std::int64_t key = d2 + (o.kind == UnitKind::Champion ? 0 : 4 * reach * reach);  // (any champion in reach before the rest)
            if (!best || key < bd) best = &o, bd = key;
        }
        if (!best) return;
        Effect b = e;
        const std::int32_t step = std::max<std::int32_t>(1, std::int32_t(isqrt(std::int64_t(e.vx) * e.vx + std::int64_t(e.vy) * e.vy)));
        b.begin_bounce(best->id, std::int32_t(isqrt(dist2(best->ux(), best->uy(), e.ux(), e.uy()))), now_ms);
        b.dir = dir_of(std::int64_t(best->x) - e.x, std::int64_t(best->y) - e.y);
        b.vx = b.dir.x * step / kOne, b.vy = b.dir.y * step / kOne;
        fx_pending_.push_back(b);
    }
}

void World::split_bolt(const Effect& e) {
    const SkillDef& d = *e.def;
    const std::int32_t step = std::max<std::int32_t>(1, std::int32_t(isqrt(std::int64_t(e.vx) * e.vx + std::int64_t(e.vy) * e.vy)));
    const int deg = d.split_deg > 0 ? d.split_deg : 90;
    for (const int sign : {-1, 1}) {
        const Dir r = kDirs[std::size_t((sign * deg * 64 / 360 + 64) & 63)];  // kDirs: 64 steps a circle
        Effect p = e;
        p.dead = false, p.piece = true;
        p.dir = Dir{std::int32_t((std::int64_t(e.dir.x) * r.x - std::int64_t(e.dir.y) * r.y) / kOne),
                    std::int32_t((std::int64_t(e.dir.x) * r.y + std::int64_t(e.dir.y) * r.x) / kOne)};
        p.vx = p.dir.x * step / kOne, p.vy = p.dir.y * step / kOne;
        p.travel_left = (d.split_range > 0 ? d.split_range : std::max(200, d.range)) * kSub;
        p.damage = e.damage * d.split_pct / 100;
        p.end_ms = now_ms + 10'000;
        fx_pending_.push_back(p);
    }
}

bool World::pop_my_skill(Unit& u, const SkillDef& d) {
    bool any = false;
    for (Effect& f : fx) {
        if (f.dead || f.owner != u.id || f.def != &d || f.visual_only) continue;
        if (f.kind == FxKind::Burst && now_ms < f.arm_ms) {  // a waiting blast (or trap) goes off now
            const auto arrival = (d.lob_ms || d.lob_speed) && !f.trap ? f.arm_ms-d.delay_ms : now_ms;
            f.trap=false;
            f.arm_ms=std::max(now_ms,arrival);
            f.end_ms=f.arm_ms+300;
            any = true;
        } else if (f.kind == FxKind::Bolt && !f.dash && !f.piece) {  // a flying projectile ends here (a splitting one splits: effect_ended)
            // split_bolt copies this value. Automatic splits retain their original phase.
            if (d.split && d.casts > 1 && u.cast_stage > 0 && u.cast_stage < 7)
                f.stage = std::uint8_t(u.cast_stage + 1);
            f.dead = true;
            any = true;
        }
    }
    return any;
}

// CondDo::Throw: the unit takes the cast's damage and flies toward the point (at most dist), knocking up the enemies it passes
void World::throw_unit(Unit& u, Unit& o, const Effect& e, std::int32_t x, std::int32_t y, std::int32_t dist) {
    Effect k = e;
    k.kind = FxKind::Bolt;  // (kick_unit: along k.dir, not away from me)
    k.dir = x == o.ux() && y == o.uy() ? u.face : dir_of(std::int64_t(x) - o.ux(), std::int64_t(y) - o.uy());
    const std::int32_t far = std::int32_t(std::min<std::int64_t>(dist, std::max<std::int64_t>(100, isqrt(dist2(x, y, o.ux(), o.uy())))));
    if (e.def && e.def->mark) o.st.consume(StatusKind::Mark, u.id, e.def->mark);  // (the throw uses the bind up)
    if (e.damage > 0) {
        dmg_tag_ = {DmgFrom::Skill};
        if (const std::size_t sl = slot_of(u, e.def); sl < u.skill.size()) dmg_tag_.slot = std::uint8_t(sl);
        deal_damage(&u, o, e.damage, e.sub, e.physical, false, &e.src);
        dmg_tag_ = {};
    }
    if (o.alive) kick_unit(o, k, far);
}

void World::recall_drops(Unit& u, const Effect& proto, std::int64_t speed) {
    const std::int32_t sp = std::int32_t(std::max<std::int64_t>(600, speed) * kSub / cfg.tick_hz);
    for (Effect& f : fx) {
        if (f.dead || f.kind != FxKind::Dropped || f.owner != u.id) continue;
        const std::int64_t d = isqrt(dist2(u.ux(), u.uy(), f.ux(), f.uy()));
        f.dead = true, f.picked = true;
        if (d < 40) continue;
        Effect b = proto;
        b.kind = FxKind::Bolt, b.pierce = true, b.x = f.x, b.y = f.y;
        b.dir = dir_of(std::int64_t(u.x) - f.x, std::int64_t(u.y) - f.y);
        b.vx = b.dir.x * sp / kOne, b.vy = b.dir.y * sp / kOne;
        b.radius = std::max(16, proto.width / 2);
        b.travel_left = std::int32_t(d * kSub), b.end_ms = now_ms + 6'000;
        fx_pending_.push_back(b);
    }
}

// ================================================================ [sec-roles] [U-614] the Zaahen-like kit mechanics (core, everywhere)
namespace {
// the level bracket of a skill's lvl_at (0 … 3)
[[nodiscard]] int lvl_bracket(const Unit& u, const SkillDef& d) {
    int b = 0;
    for (const std::uint8_t at : d.lvl_at)
        if (at > 0 && u.level >= at) ++b;
    return b;
}
}  // namespace

std::int32_t World::lvl_cd(const Unit& u, const SkillDef& d) const {
    const std::int32_t v = d.lvl_cd_ms[std::size_t(lvl_bracket(u, d))];
    return v > 0 ? v : d.cd_ms;
}

// my autoattack or skill damaged an enemy champion: + a champion stack (my passive's champ_stacks), its full time starts again
void World::champ_stack_hit(Unit& u, const Unit& target) {
    if (u.kind != UnitKind::Champion || target.kind != UnitKind::Champion || target.team == u.team || u.st.has(StatusKind::Break)) return;
    const SkillDef* p = u.skill[std::size_t(Slot::P)];
    if (p && p->stack_mark_ms && allows(Mech::Stacks) && target.alive) {
        // Passive marks are per caster and target. A zero count is the
        // immunity window after collection, independent of other victims.
        Unit* victim = find(target.id);
        if (!victim) return;
        auto& marks = victim->hit_stacks;
        std::erase_if(marks, [&](const auto& m) { return m.until <= now_ms; });
        const auto slot = std::uint8_t(Slot::P);
        const auto it = std::ranges::find_if(marks, [&](const auto& m) { return m.source == u.id && m.slot == slot; });
        if (it == marks.end()) {
            marks.push_back({u.id,slot,1,now_ms+p->stack_mark_ms});
            if (p->mark) victim->st.add(StatusKind::Mark,now_ms+p->stack_mark_ms,p->mark,u.id);
        } else if (it->count) {
            it->count = 0;
            it->until = now_ms+p->stack_lock_ms;
            if (p->mark) victim->st.consume(StatusKind::Mark,u.id,p->mark);
            lol_add_stack(u,*p);
        }
    }
    if (!p || p->champ_stacks == 0) return;
    u.cstack_until = now_ms + std::max(500, p->champ_stack_ms), u.cstack_step = 0;
    if (u.cstacks < p->champ_stacks) ++u.cstacks, recompute_stats(u);
}

void World::champ_stack_pcts(StatPcts& pcts, const Unit& u) const {
    const SkillDef* p = u.kind == UnitKind::Champion ? u.skill[std::size_t(Slot::P)] : nullptr;
    if (!p || !u.cstacks || p->champ_stack_key == StatKey::Count || u.st.has(StatusKind::Break)) return;
    const std::int32_t each = lol::by_level(p->champ_stack_lo, p->champ_stack_hi, u.level);
    pcts[std::size_t(p->champ_stack_key)] += each * u.cstacks * (p->champ_stack_double && u.cstacks >= p->champ_stacks ? 2 : 1);
}

// every tick: the stacks fall 1, 2, 3 … (at most 5) every 0.5 s once their time is over; the rising heals and ends
void World::kit_rise_step(Unit& u) {
    if (u.duelist_era() && u.alive) duel_step(u);
    if (u.rise_until) {
        if (now_ms < u.rise_until && u.alive) {
            u.hp = std::min(u.stats.health.total(), u.hp + u.rise_heal / std::int32_t(cfg.tick_hz));
        } else {
            // A timed ally revive restores one snapshot at the end, without a death or respawn reset.
            if (u.alive && !u.rise_heal)
                for (auto& rune : fx)
                    if (!rune.dead && rune.visual_only && rune.target == u.id && rune.stage == 2 &&
                        rune.def && rune.def->bailout_ms && rune.def->revive == 3 && rune.end_ms == u.rise_until) {
                        u.hp = std::min(u.stats.health.total(), rune.recoverable);
                        rune.dead = true;
                        break;
                    }
            u.rise_until = 0;
            if (const SkillDef* p = u.skill[std::size_t(Slot::P)]; p && p->champ_stacks) u.cstack_until = now_ms + std::max(500, p->champ_stack_ms);  // refreshed
        }
    }
    if (!u.cstacks || now_ms < u.cstack_until || now_ms < u.cstack_fall_ms) return;
    u.cstack_step = std::uint8_t(std::min(5, 1 + int((now_ms - u.cstack_until) / 1'000)));
    u.cstacks = std::uint8_t(std::max(0, u.cstacks - u.cstack_step));
    u.cstack_fall_ms = now_ms + 500;
    recompute_stats(u);
}

// damage that would kill me: an alive revive (revive 3) — invulnerable, untargetable, unable to act for revive_ms while it heals
bool World::kit_rise(Unit& u) {
    if (u.duelist_era()) return duel_rise(u);
    const SkillDef* p = u.kind == UnitKind::Champion ? u.skill[std::size_t(Slot::P)] : nullptr;
    if (!p || p->revive != 3 || u.broken || u.rise_until > now_ms || u.ab[std::size_t(Slot::P)].cd_end_ms > now_ms) return false;
    if (p->revive_stacks && (p->champ_stacks == 0 || u.cstacks < p->champ_stacks)) return false;
    const int b = lvl_bracket(u, *p);
    const std::int32_t ms = std::max(500, p->revive_ms), pct = p->lvl_revive_hp[std::size_t(b)] > 0 ? p->lvl_revive_hp[std::size_t(b)] : p->revive_hp_pct;
    u.ab[std::size_t(Slot::P)].cd_end_ms = now_ms + lvl_cd(u, *p);
    u.extra_cue_ms[0] = now_ms;
    begin_rise(u, ms, std::int32_t(std::int64_t(u.stats.health.total()) * pct / 100));
    return true;
}

void World::begin_rise(Unit& u, int ms, int hp) {
    u.hp = 100;  // (1 HP)
    u.rise_until = now_ms + ms;
    u.rise_heal = std::int32_t(std::int64_t(hp) * 1'000 / ms);
    u.untargetable_until = std::max(u.untargetable_until, u.rise_until);
    u.st.add(StatusKind::Invulnerable, u.rise_until, 0, u.id);
    u.st.add(StatusKind::Stun, u.rise_until, 0, u.id);
    u.casting = false, u.channel_end_ms = 0, u.order = {}, u.path.clear(), u.windup_end_ms = 0;
    for (const Slot s : {Slot::F, Slot::G})  // summoner spells that are ready wait 5 s
        if (const SkillDef* k = u.skill[std::size_t(s)]; k && k->summoner && u.ab[std::size_t(s)].cd_end_ms <= now_ms) u.ab[std::size_t(s)].cd_end_ms = now_ms + 5'000;
    add_feed(std::format("{} rises again", u.name));
}

// a returning bolt turns at the end of its way: its crowd control and pull on the enemies there, the way back's damage
void World::kit_turn(Effect& e) {
    if (!e.def) return;
    if (e.def->return_pct > 0) e.damage = e.damage * e.def->return_pct / 100;
    if (e.def->turn_cc == StatusKind::Count && e.def->turn_pull <= 0) return;
    Unit* owner = find(e.owner);
    if (!owner) return;
    const std::int64_t reach = std::max<std::int64_t>(60, e.width / 2 + 40);
    for (Unit& o : units)
        if (o.alive && o.team != e.team && targetable(o) && !o.still && dist2(o.ux(), o.uy(), e.ux(), e.uy()) <= (reach + body_reach(*o.body, size_pct(o))) * (reach + body_reach(*o.body, size_pct(o)))) {
            if (e.def->turn_cc != StatusKind::Count) apply_cc(e.src, e.owner, o, e.def->turn_cc, e.def->turn_cc_ms, e.cc_val, e.sub);
            if (e.def->turn_pull > 0 && o.alive) pull_toward(o, owner->ux(), owner->uy(), e.def->turn_pull, 80, 1'500, e.owner);
        }
}

// a leap: over walls to the point in leap_ms; no displacement (pulled), no crowd control, less damage, no other skill meanwhile
void World::kit_leap(Unit& u, const SkillDef& d, std::int32_t x, std::int32_t y) {
    const std::int64_t dist = isqrt(dist2(u.ux(), u.uy(), x, y));
    u.order = {}, u.path.clear();
    if (dist > 8) {
        u.pulled = true, u.pull_over = kCollTerrain | kCollTree | kCollWall | kCollUnit, u.pend_cc = StatusKind::Count, u.pend_wall = false;
        u.pull_x = std::clamp(x, 0, kMapUnits - 1) * kSub, u.pull_y = std::clamp(y, 0, kMapUnits - 1) * kSub;
        u.pull_step = std::max<std::int32_t>(1, std::int32_t(dist * 1'000 / std::max(1, d.leap_ms) * kSub / std::int32_t(cfg.tick_hz)));
    }
    u.st.add(StatusKind::DebuffImmune, now_ms + d.leap_ms, 0, u.id);
    if (d.leap_dr > 0) u.st.add(StatusKind::DamageReduction, now_ms + d.leap_ms + 250, d.leap_dr, u.id);
    for (std::size_t sl = 0; sl < u.ab.size(); ++sl) u.ab[sl].cd_end_ms = std::max(u.ab[sl].cd_end_ms, now_ms + d.leap_ms);
}

// a skill hit o: a champion stack for an enemy champion; the heal per champion hit
void World::kit_skill_hit(const Effect& e, Unit& owner, Unit& o) {
    if (!e.auto_shot && e.attack_bonus.weapon == Arsenal::Rifle && owner.innate() == Innate::Arsenal)
        arsenal_hit(owner, o, Arsenal::Rifle, 0, 0, true);
    if (o.team == owner.team || o.kind != UnitKind::Champion || e.auto_shot) return;
    // [avl-b3] [U-719] E10 element copy: the element of the enemy skill that hit me goes into my next damaging skill (casting.cpp)
    if (const SkillDef* p = o.skill[std::size_t(Slot::P)]; p && p->copy_elem_ms > 0 && o.alive && e.sub != SubElement::Physical && !o.st.has(StatusKind::Break))
        o.taken_sub = std::uint8_t(e.sub), o.taken_until = now_ms + p->copy_elem_ms, o.taken_next = true;
    champ_stack_hit(owner, o);
    if (e.def && e.def->bend_loss_ms) take_bending(o, owner, *e.def);  // [avl-b2] [U-719] E2 (legends.cpp)
    if (e.def && (e.def->heal_champ > 0 || e.def->heal_champ_ad > 0) && owner.alive)
        heal(owner, e.def->heal_champ * 100 + std::int32_t(std::int64_t(owner.stats.attack.bonus) * e.def->heal_champ_ad / 100), &owner);
}

}  // namespace em
#include "game/mechanics/forms_impl.hpp"
