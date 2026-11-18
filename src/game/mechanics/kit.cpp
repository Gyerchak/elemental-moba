// [U-614] Core (everywhere) champion-kit mechanics a champion maker sets as data: autoattack modes (split / merged hits,
// elements, heavy shots, ammo, range). Hooks live where the old code is (combat.cpp fire_auto, effects.cpp, casting.cpp).
#include <algorithm>
#include "game/world.hpp"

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
void World::release_auto(Unit& u, Unit& t, std::int32_t dmg, SubElement sub, bool crit) {
    const AutoAttackDef& a = auto_def(u);
    const bool projectile = auto_ranged(u) && (u.kind != UnitKind::Champion || champions()[std::size_t(u.champ)].auto_projectile);
    const AutoCc cc = next_auto_cc_;  // an empowered hit's crowd control (fire_auto) goes with it
    next_auto_cc_ = {};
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
    if (a.pellets > 0) {  // [U-614] a shotgun: pellets in a fan, straight, each stops on the first enemy (walls stop them)
        const Dir to = dir_of(std::int64_t(t.x) - u.x, std::int64_t(t.y) - u.y);
        const std::int64_t reach = isqrt(dist2(u.ux(), u.uy(), t.ux(), t.uy())) + body_reach(*t.body, size_pct(t)) + 120;
        const std::int32_t speed_sub = 2'400 * kSub / std::int32_t(cfg.tick_hz);
        const int n = a.pellets;
        for (int k = 0; k < n; ++k) {
            // the fan: kDirs has 64 steps of 5.625°; pellet k turns from −spread / 2 to +spread / 2
            const int deg = n > 1 ? a.spread * k / (n - 1) - a.spread / 2 : 0;
            const Dir r = kDirs[std::size_t((deg * 64 / 360 + 64) & 63)];
            const Dir d{std::int32_t((std::int64_t(to.x) * r.x - std::int64_t(to.y) * r.y) / kOne),
                        std::int32_t((std::int64_t(to.x) * r.y + std::int64_t(to.y) * r.x) / kOne)};
            Effect p = e;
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
        if (land_auto(&u, t, dmg, sub, sub == SubElement::Physical, crit, &u.stats) && cc.kind != StatusKind::Count)
            apply_cc(u.stats, u.id, t, cc.kind, cc.ms, cc.val, sub);
        return;
    }
    e.kind = u.kind == UnitKind::Turret || u.kind == UnitKind::Nexus ? FxKind::TowerShot : FxKind::Auto;
    e.target = t.id;
    if (u.kind == UnitKind::Champion && champions()[std::size_t(u.champ)].element != Element::None)
        e.heat = champions()[std::size_t(u.champ)].auto_heat;  // [U-534] its colour
    e.radius = e.kind == FxKind::TowerShot ? 26 : 14;
    e.end_ms = now_ms + 3'000;
    e.length = e.kind == FxKind::TowerShot ? 1'400 : 1'800;  // speed units/s
    spawn_fx(e);
}

// An autoattack hit arrives (melee at once, a projectile when it lands): evasion, the damage (a divided auto: part of it
// as its second element), the on-hit extras.
bool World::land_auto(Unit* u, Unit& t, std::int32_t dmg, SubElement sub, bool physical, bool crit, const Stats* src) {
    if (u && auto_evaded(*u, t, sub, auto_ranged(*u))) return false;  // [U-476][U-588] evasion (chances.cpp)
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
    if (u->kind == UnitKind::Champion && t.team != u->team) gain_charge(*u, 1), own_gain(*u, champions()[std::size_t(u->champ)].own.per_auto);
    auto_extras(*u, t, dmg, sub, physical);  // [U-217]
    if (u->kind == UnitKind::Champion && has_passive(*u, PassiveId::Frostbite)) apply_cc(src ? *src : u->stats, u->id, t, StatusKind::Cooling, 1'000, 15, SubElement::Ice);  // ([fin-bending] [U-59] a cold slow)
    return true;
}

// Every tick: the later hits of split autoattacks, the end of a skill's autoattack mode.
void World::step_kit() {
    std::erase_if(auto_hits_, [&](const PendingHit& h) {
        if (h.at_ms > now_ms) return false;
        Unit* u = find(h.owner);
        Unit* t = find(h.target);
        if (!u || !t || !u->alive || !t->alive || !targetable(*t)) return true;
        const bool melee = u->stats.range != Range::Ranged;
        if (melee && edge_gap(*u, *t) > u->attack_range + 60) return true;  // it stepped away from the swing
        release_auto(*u, *t, h.dmg, h.sub, h.crit);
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
    for (Unit& u : units) {
        if (u.auto_mode_until && u.auto_mode_until <= now_ms) {
            u.auto_mode_until = 0;
            set_auto_mode(u, u.auto_mode_back);
        }
        if (u.form_on && u.form_until && u.form_until <= now_ms) set_form(u, false);  // the form is over
        if (u.overheat_until && u.overheat_until <= now_ms) u.overheat_until = 0, u.res = 0;  // cooled down: empty
        if (u.emp_hits && u.emp_until <= now_ms) {  // the empowered autoattacks were not used in time
            u.emp_hits = 0, u.emp_def = nullptr;
            recompute_stats(u);
        }
    }
}

// ---------------------------------------------------------------- hit counters, empowered autoattacks
// A hit (kind 1 autoattack, 2 skill) the passive counts (SkillDef proc_counts; 0 = its trigger's own kind): true on the
// proc_every-th one. A window without hits, or another target (proc_same_target), starts the count again.
bool World::count_hit(Unit& u, const Unit* target, std::uint8_t kind) {
    const SkillDef* p = u.skill[std::size_t(Slot::P)];
    if (!p || !((p->proc_counts ? p->proc_counts : p->proc) & kind)) return false;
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
    gets.gold += g;
    gets.stat_gold += g;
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
    u.emp_until = now_ms + (d.empower_ms > 0 ? d.empower_ms : 6'000);
    recompute_stats(u);  // its range
}

}  // namespace em
