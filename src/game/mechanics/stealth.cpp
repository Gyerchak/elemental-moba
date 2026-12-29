// [sec-vision] [U-688][U-693] HIDING, the core part (every section passes through here): what an enemy sees of a hidden unit.
//   Three kinds of hiding [S]: invisibility (only true sight shows it), camouflage (an enemy champion near it shows it, or true sight),
//   hidden traps and wards (true sight that shows traps / wards). Invisibility wins over camouflage; several camouflages: the smallest radius.
//   Vanished units (SkillDef vanish_ms) are not hidden but gone: nothing shows them, not even true sight (the rare unrevealable case).
//   True sight (one rule for every section; Dota-like and Smite-like sources too): turrets (rule value turret_true_sight), item stats,
//   a skill's or an item's detection (tsight, with what it shows: tsight_sees), a ward's own (WardDef). It shows only where the team
//   sees (the vision map: brush and walls count), nearsight shrinks it, a disabled ward has none.
//   The shimmer: a hidden unit hit by an enemy shows where it is (only that: not targetable, still hidden) for shimmer_ms (0.6 s).
//   Wards: one definition (core/ward_rules.hpp) — arming, hits, limits (the oldest replaced), disabling, regeneration, bounty / XP.
//   A skill's own stealth (SkillDef stealth: Teemo-, Evelynn-, Senna-like), ally camouflage fields (veil), trap rules (trap_*).
// The League-only parts (the attack reveal, trinkets, sweepers, the vision score, eras): mechanics/lol_vision.cpp.
#include <algorithm>
#include <limits>

#include "game/world.hpp"
#include "game/loadout/domination.hpp"
#include "game/loadout/ward_runes.hpp"

namespace em {

namespace {
constexpr std::int64_t kForever = std::numeric_limits<std::int64_t>::max() / 4;
[[nodiscard]] std::int64_t sq(std::int64_t v) { return v * v; }
}  // namespace

WardEra current_ward_era() { return WardEra(std::clamp(rule_value(RuleKey::WardEra) / 100, 0, int(WardEra::Count) - 1)); }
WardEra World::ward_era() const { return current_ward_era(); }

std::int32_t World::average_level() const {
    std::int32_t n = 0, sum = 0;
    for (const Unit& u : units)
        if (u.kind == UnitKind::Champion && !u.clone && !u.master) ++n, sum += u.level;
    return n ? (sum + n / 2) / n : 1;
}

// ---------------------------------------------------------------- true sight ([U-614] moved here from dota.cpp: it is every section's)
std::int32_t World::true_sight_of(const Unit& u) const {
    if (u.disabled_until > now_ms) return 0;  // a disabled ward sees nothing
    std::int32_t r = u.kind == UnitKind::Turret ? rule_value(RuleKey::TurretTrueSight) / 100 : 0;
    r = std::max({r, u.stats.true_sight, u.tsight_until > now_ms ? u.tsight : 0});
    if (const std::int32_t ns = u.st.value(StatusKind::Nearsight); ns > 0) r = r * std::max(0, 100 - ns) / 100;  // true sight cannot pass nearsight [TS]
    return r;
}

std::uint8_t World::sees_of(const Unit& u) const {
    const std::int32_t base = u.kind == UnitKind::Turret ? rule_value(RuleKey::TurretTrueSight) / 100 : u.stats.true_sight;
    if (u.tsight_until > now_ms && u.tsight > base) return see_mask(u.tsight_sees);  // a skill's / an item's / a ward's own (it is the widest)
    return kSeeAll;
}

std::uint8_t World::hidden_as(const Unit& u) const {
    if (u.ward_id || u.ward) return kSeeWards;
    if (u.summon_def && u.summon_def->summon_ai == 2) return kSeeTraps;
    if (u.st.has(StatusKind::Invisible)) return kSeeHidden;
    if (u.camo_until > now_ms) return kSeeCamo;
    return 0;
}

bool World::stealthed(const Unit& u) const {
    return u.vanish_until <= now_ms && (u.st.has(StatusKind::Invisible) || u.camo_until > now_ms);
}

// True sight: a source of team t whose true sight shows this kind of hidden thing, near it ([U-478] turrets, wards, lanterns)
bool World::true_sighted(Team t, const Unit& u) const {
    if (u.ward_id && t!=Team::Neutral && (u.inspiration_state.tracked_by & (1u<<team_slot(t))) &&
        u.shown_until[team_slot(t)]>now_ms) return true;
    const std::uint8_t what = hidden_as(u);
    for (const Unit& o : units) {
        if (!o.alive || o.team != t) continue;
        const std::int64_t r = true_sight_of(o);
        if (r > 0 && (sees_of(o) & (what ? what : kSeeAll)) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= r * r) return true;
    }
    return false;
}

bool World::in_sight(Team t, const Unit& u) const {
    const VisionMap& v = vis(t);  // ([U-695] its team's)
    // [U-140] one sample point of the hitbox on a seen cell = seen
    const Shape s = hitbox(u);
    for (int i = 0; i < s.n; ++i) {
        const Circle& c = s.c[i];
        if (v.at_units(c.x, c.y)) return true;
        for (int k = 0; k < 64; k += 8)
            if (v.at_units(c.x + kDirs[k].x * c.r / kOne, c.y + kDirs[k].y * c.r / kOne)) return true;
    }
    return false;
}

// camouflage: an enemy champion (a clone too) within the detection radius [S]; whether it really sees the spot (bushes, walls) is
// the team's vision, checked after this (visible_to)
bool World::camo_spotted(Team t, const Unit& u) const {
    const std::int64_t r = std::max(1, u.camo_r);
    for (const Unit& o : units)
        if (o.alive && o.team == t && (o.kind == UnitKind::Champion || o.clone) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= r * r) return true;
    return false;
}

std::uint8_t World::ghost_to(Team t, const Unit& u) const {
    if (!u.alive || u.team == t || t == Team::Neutral || u.vanish_until > now_ms || visible_to(t, u)) return 0;
    if (u.ward_id && (u.inspiration_state.tracked_by & (1u<<team_slot(t)))) return 1;
    if (!in_sight(t, u)) return 0;
    if (u.shimmer_until > now_ms && stealthed(u)) return 1;  // the shimmer: where it is, nothing more
    if (u.camo_field && u.camo_until > now_ms) {  // a Cloak of Mist ally outside its mist: a silhouette [S]
        const auto f = std::ranges::find(fx, u.camo_field, &Effect::id);
        if (f == fx.end() || f->dead || dist2(f->ux(), f->uy(), u.ux(), u.uy()) > sq(f->radius)) return 2;
    }
    if (stealthed(u))  // a sweeper of team t near it: hidden units there show as silhouettes [SL]
        for (const Unit& o : units)
            if (o.alive && o.team == t && o.sweep_until > now_ms && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= sq(o.tsight)) return 2;
    return 0;
}

// a hit (of any damage, 0 too) on a hidden unit by an enemy: it shimmers [S]; a stealth that damage ends, ends
void World::ripple(Unit& dst, const Unit* src) {
    if (!src || src->team == dst.team || !stealthed(dst)) return;
    if (const std::int32_t ms = rule_value(RuleKey::ShimmerMs) / 100; ms > 0) dst.shimmer_until = std::max(dst.shimmer_until, now_ms + ms);
    if (dst.stealth_def && (dst.stealth_def->stealth_rules & kStealthHurt) && (src->kind == UnitKind::Champion || src->kind == UnitKind::Turret)) reveal(dst);
}

void World::reveal(Unit& u, std::uint8_t why) {
    u.stealth_pending = nullptr;
    const SkillDef* s = u.stealth_def;
    if (s && why && (s->stealth_rules & why) && (u.st.has(StatusKind::Invisible) || u.camo_until > now_ms)) return;  // this action keeps it
    const bool was = u.st.has(StatusKind::Invisible) || u.camo_until > now_ms;
    u.st.remove(StatusKind::Invisible);
    u.camo_until = 0, u.camo_field = 0;
    if (was) domination::mobility(*this, u);
    if (was || s) u.stealth_ready_ms = now_ms + (s && s->stealth_wait_ms > 0 ? s->stealth_wait_ms : 1'750);  // (again only after a while)
}

// ---------------------------------------------------------------- a skill's own stealth, ally camouflage
void World::stealth_from(Unit& u, const SkillDef& d, std::int32_t ms) {
    if (u.kind == UnitKind::Champion && d.kind == SkillKind::Passive &&
        u.skill[std::size_t(Slot::P)] == &d && !stealthed(u)) u.extra_cue_ms[0] = now_ms;
    u.stealth_def = &d;
    u.stealth_end = ms > 0 ? now_ms + ms : 0;
    u.stealth_ready_ms = now_ms;
    const std::int64_t until = ms > 0 ? now_ms + ms : kForever;
    if (d.stealth == 1) u.st.add(StatusKind::Invisible, until, 0, u.id);
    else {
        const std::int32_t r = d.camo_r > 0 ? d.camo_r : 400;
        u.camo_r = u.camo_until > now_ms ? std::min(u.camo_r, r) : r;  // several: the smallest radius [S]
        u.camo_until = until, u.camo_field = 0;
    }
}

void World::veil_step(const Effect& f) {
    const Unit* owner = find(f.owner);
    const bool on = owner && owner->alive && f.def;
    for (Unit& o : units) {
        if (o.camo_field == f.id && !on) o.camo_until = 0, o.camo_field = 0;  // the caster died: every Cloak of Mist ends [Senna]
        if (!on || !o.alive || o.team != f.team || o.kind != UnitKind::Champion || o.id == f.owner) continue;
        if (dist2(o.ux(), o.uy(), f.ux(), f.uy()) > sq(f.radius) || o.channel_end_ms || now_ms < o.stealth_ready_ms) continue;
        if (o.st.has(StatusKind::Invisible) || (o.camo_until > now_ms && o.camo_field != f.id)) continue;  // its own stealth stays its own
        const std::int32_t r = f.def->camo_r > 0 ? f.def->camo_r : 400;
        o.camo_r = o.camo_until > now_ms ? std::min(o.camo_r, r) : r;
        o.camo_until = f.end_ms, o.camo_field = f.id;
        if (f.def->veil_haste > 0) o.st.add(StatusKind::Haste, std::min<std::int64_t>(f.end_ms, now_ms + 250), lol_buff(owner, f.def->veil_haste), owner->id);
    }
}

// ---------------------------------------------------------------- traps
void World::trap_limit(const Unit& owner, const SkillDef& d) {
    if (!d.trap_limit) return;
    for (;;) {
        int n = 0;
        Unit* old_u = nullptr;
        Effect* old_e = nullptr;
        std::int64_t oldest = kForever;
        for (Unit& s : units)
            if (s.alive && s.master == owner.id && s.summon_def == &d && s.summon_def->summon_ai == 2 && ++n && s.expire_ms < oldest) oldest = s.expire_ms, old_u = &s, old_e = nullptr;
        for (Effect& e : fx)
            if (!e.dead && e.trap && e.owner == owner.id && e.def == &d && ++n && e.end_ms < oldest) oldest = e.end_ms, old_e = &e, old_u = nullptr;
        if (n < d.trap_limit) return;
        if (old_u) old_u->alive = false, old_u->hp = 0, old_u->respawn_ms = now_ms;
        if (old_e) old_e->dead = true;
        if (!old_u && !old_e) return;
    }
}

// ---------------------------------------------------------------- wards (skills with `ward`, ward items, trinkets, sight spots)
void World::place_ward(Unit& owner, std::int32_t x, std::int32_t y, WardId w, std::int32_t sight, std::int32_t true_sight, std::int32_t life_ms,
                       std::int32_t limit, bool team_limit) {
    const WardDef& wd = ward_def(w);
    // a player's wards of one group: one more replaces the oldest [W] ([U-695] or the team's of this kind: the Dota-like dota.ward_limit)
    const std::int32_t most = limit >= 0 ? limit : wd.limit;
    const auto counts = [&](const Unit& o) {
        return o.alive && o.ward_id && (team_limit ? o.team == owner.team && o.ward_id == std::uint8_t(int(w) + 1) : o.master == owner.id && ward_def_of(o.ward_id)->group == wd.group);
    };
    if ((wd.group || team_limit) && most > 0) {
        for (;;) {
            int n = 0;
            Unit* oldest = nullptr;
            for (std::vector<Unit>* list : {&units, &units_pending_})
                for (Unit& o : *list)
                    if (counts(o) && ++n && (!oldest || o.ward_born < oldest->ward_born)) oldest = &o;
            if (n < most || !oldest) break;
            oldest->alive = false, oldest->hp = 0, oldest->respawn_ms = now_ms;  // (no reward)
        }
    }
    Unit m;
    m.kind = UnitKind::Minion, m.team = owner.team, m.mtype = MinionType::Melee;
    m.master = owner.id, m.ward = true, m.ward_id = std::uint8_t(int(w) + 1), m.ward_born = now_ms, m.ward_seen_ms = now_ms;
    const std::int64_t life = life_ms >= 0 ? life_ms
                            : wd.life_lv18_ms > 0 ? wd.life_ms + std::int64_t(wd.life_lv18_ms - wd.life_ms) * (std::clamp(average_level(), 1, 18) - 1) / 17
                                                  : wd.life_ms;
    m.expire_ms = life > 0 ? now_ms + life : kForever;
    m.x = std::clamp(x, 0, kMapUnits - 1) * kSub, m.y = std::clamp(y, 0, kMapUnits - 1) * kSub;
    m.body = &kMinionBody, m.name = wd.look == 1 ? "Sentry Ward" : "Ward";  // (its model by the name: ward / sentry_ward)
    m.stats.health.base = wd.hits ? wd.hits * 100 : wd.hp * 100, m.stats.model_size = -5'000;
    m.hp = m.stats.health.total();
    m.attack_range = 0, m.as100 = 0, m.bounty = wd.bounty;
    m.sight = wd.burst_r > 0 ? wd.burst_r : sight >= 0 ? sight : wd.sight;
    if (const std::int32_t ts = true_sight >= 0 ? true_sight : wd.true_sight; ts > 0)
        m.tsight = ts, m.tsight_until = kForever, m.tsight_sees = wd.sees, m.tsight_disables = wd.disables;
    m.auto_attack = false;
    if (wd.spot_only) m.untargetable_until = kForever, m.collide = 0;
    if (!wd.spot_only) place_toward(m, owner.ux(), owner.uy());
    if (owner.loadout.league.era==3) ward_runes::placed(*this,owner,m);
    if (wd.stealth && wd.arm_ms > 0) m.arm_until = now_ms + wd.arm_ms;  // seen while it arms, then hidden (true sight shows it)
    else if (wd.stealth) m.st.add(StatusKind::Invisible, m.expire_ms, 0, owner.id);
    units_pending_.push_back(std::move(m));
    uses.wards += owner.kind == UnitKind::Champion && !wd.spot_only;  // [U-695]
}

void World::ward_killed(Unit* k, Unit& w) {
    const WardDef* wd = ward_def_of(w.ward_id);
    if (k && k->master && k->kind != UnitKind::Champion) k = find(k->master);  // a summon's kill is its master's
    if (!wd || !k || k->kind != UnitKind::Champion || k->team == w.team) return;
    ward_runes::killed(*this,*k,w);
    reward(*k, w, w.bounty, wd->xp);
    if (Unit* r = find(w.revealed_by); r && r != k && r->kind == UnitKind::Champion && r->team == k->team) reward(*r, w, w.bounty, 0);  // its revealer too [W]
    if (allows(Mech::VisionScore)) {  // denied: its remaining life (a ward that stays: 1.5 min) [VS]
        k->vision_ms += w.expire_ms >= kForever / 2 ? 90'000 : std::max<std::int64_t>(0, w.expire_ms - now_ms);
        if (Unit* o = find(w.master); o && o->kind == UnitKind::Champion && w.ward_credit_ms < 20'000) o->vision_ms += 20'000 - w.ward_credit_ms;  // at least 0.33
    }
}

// ---------------------------------------------------------------- every tick
void World::step_stealth() {
    const std::int64_t tick_ms = std::max<std::int64_t>(1, 1'000 / cfg.tick_hz);
    const bool slow = tick % std::max<std::uint32_t>(1, cfg.tick_hz / 8) == 0;  // 8 times a second
    if (tick == 1) {  // [U-693] what every champion starts with in this era (a trinket, Explorer's ward)
        const std::uint8_t era = era_bit(ward_era());
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion && !u.master && !mode_start_items(u) && allows(Mech::Wards))  // ([U-699] or the mode's own)
                for (std::size_t i = 0; i < kItems.size(); ++i)
                    if (const ItemDef& d = kItems[i]; (d.group != ItemGroup::Special || u.innate() != Innate::Effigy) && (d.start_with & era) && (!d.section || allowed().any_section(d.section)) &&
                                                       (d.mech >= std::uint8_t(Mech::Count) || allows(Mech(d.mech)))) {
                        const int slot = bag_slot(u.items, d);
                        if (slot >= 0) put_in_bag(u, slot, std::int16_t(i), d.charges);
                    }
    }
    for (Unit& u : units) {
        if (u.stealth_pending && (!u.alive || now_ms >= u.stealth_start)) {
            const auto* pending = u.stealth_pending;
            u.stealth_pending = nullptr;
            if (u.alive && std::ranges::find(u.skill, pending) != u.skill.end()) stealth_from(u, *pending, u.stealth_duration);
        }
        if (u.kind == UnitKind::Champion) trinket_step(u);  // trinket charges come back (dead too; lol_vision.cpp)
        if (!u.alive) continue;
        if (slow && (u.ward_id==1+int(WardId::Poro) || u.loadout.league.era==3)) ward_runes::observe(*this,u);
        // ---- a ward / a trap: arming, its sight, regeneration, a Farsight-like end
        if (u.arm_until && now_ms >= u.arm_until) {
            u.arm_until = 0;
            if (const WardDef* wd = ward_def_of(u.ward_id); !wd || wd->stealth) u.st.add(StatusKind::Invisible, u.expire_ms, 0, u.master);
        }
        if (const WardDef* wd = ward_def_of(u.ward_id)) {
            if (wd->burst_r > 0 && now_ms >= u.ward_born + wd->burst_ms && u.sight == wd->burst_r && u.expire_ms > now_ms + wd->spot_die_ms) u.sight = wd->sight;
            if (wd->regen_ms > 0 && u.hp < u.stats.health.total() && now_ms - u.last_hurt_ms >= wd->regen_wait_ms &&
                (now_ms - u.last_hurt_ms - wd->regen_wait_ms) % wd->regen_ms < tick_ms)
                u.hp = std::min(u.stats.health.total(), u.hp + 100);  // 1 hit back [CW]
            if (wd->spot_r > 0 && slow && u.expire_ms > now_ms + wd->spot_die_ms)  // it sees an enemy champion: wider, then it is gone [FA]
                for (const Unit& o : units)
                    if (o.alive && o.team != u.team && o.kind == UnitKind::Champion && visible_to(u.team, o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= sq(u.sight)) {
                        u.sight = wd->spot_r, u.expire_ms = now_ms + wd->spot_die_ms;
                        break;
                    }
            continue;
        }
        if (u.kind != UnitKind::Champion) continue;
        // ---- a skill's stealth: what ends it, and hiding again (a passive by itself; a cast one within its window)
        if (u.st.has(StatusKind::Taunt) || u.st.has(StatusKind::Frenzy)) reveal(u);  // forced to attack [S]
        const SkillDef* s = u.stealth_def;
        if (!s)
            for (std::size_t sl = 0; sl < u.skill.size() && !s; ++sl)
                if (const SkillDef* d = u.skill[sl]; d && d->stealth && d->kind == SkillKind::Passive && !u.st.has(StatusKind::Break)) s = d, u.stealth_def = d, u.stealth_end = 0, u.stealth_ready_ms = now_ms + d->stealth_wait_ms;
        if (!s) continue;
        if (u.stealth_end && now_ms >= u.stealth_end) {
            u.stealth_def = nullptr, u.stealth_end = 0;
            continue;
        }
        const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
        const bool bush = Grid::in_bounds(cx, cy) && grid.at(cx, cy).bush() == Bush::Alive;
        if ((s->stealth_rules & kStealthStill) && ((now_ms - u.last_move_ms < 150 && !bush) || u.st.has(StatusKind::Airborne))) reveal(u);  // walking out of a bush, thrown up [S]
        if (s->kind == SkillKind::Passive && (u.casting || u.windup_end_ms)) u.stealth_ready_ms = std::max(u.stealth_ready_ms, now_ms + s->stealth_wait_ms);
        if (!stealthed(u) && now_ms >= u.stealth_ready_ms && (s->stealth_wait_ms > 0 || s->kind == SkillKind::Passive) && !u.riding)
            stealth_from(u, *s, u.stealth_end ? std::int32_t(u.stealth_end - now_ms) : 0);
    }
    for (const Effect& e : fx)  // ally camouflage fields (Cloak of Mist)
        if (!e.dead && e.def && e.def->veil && e.kind == FxKind::Field) veil_step(e);
    if (!slow) return;
    // ---- disabling: a control ward's / a sweeper's true sight shows hidden enemy wards (and traps) and switches them off [CW][OL]
    for (const Unit& src : units) {
        if (!src.alive || src.tsight_until <= now_ms || !src.tsight_disables || src.disabled_until > now_ms) continue;
        const WardDef* sw = ward_def_of(src.ward_id);
        const std::int64_t r = true_sight_of(src);
        const Unit* who = src.kind == UnitKind::Champion ? &src : find(src.master);
        for (Unit& o : units) {
            if (!o.alive || o.team == src.team || o.team == Team::Neutral || dist2(o.ux(), o.uy(), src.ux(), src.uy()) > r * r || !in_sight(src.team, o)) continue;
            const std::uint8_t what = hidden_as(o);
            const WardDef* ow = ward_def_of(o.ward_id);
            const bool ward = what == kSeeWards && ow && ow->stealth && !ow->spot_only, trap = what == kSeeTraps && sw && sw->disables_traps;
            if (!(sees_of(src) & what) || (!ward && !trap)) continue;
            o.disabled_until = now_ms + kWardDisableLingerMs;
            o.st.add(StatusKind::Revealed, now_ms + kWardDisableLingerMs, 0, src.id);
            if (who && who->kind == UnitKind::Champion) o.revealed_by = who->id;
        }
    }
    // ---- [U-688] the vision score: ward life given (League section) [VS]: nothing in the own base, half near an older allied ward or
    // after 90 s without seeing an enemy champion
    if (!allows(Mech::VisionScore) || tick % std::max<std::uint32_t>(1, cfg.tick_hz) != 0) return;
    for (Unit& w : units) {
        const WardDef* wd = ward_def_of(w.ward_id);
        if (!w.alive || !wd || wd->spot_only) continue;
        Unit* o = find(w.master);
        if (!o || o->kind != UnitKind::Champion) continue;
        for (const Unit& e : units)
            if (e.alive && e.team != w.team && e.kind == UnitKind::Champion && visible_to(w.team, e) && dist2(e.ux(), e.uy(), w.ux(), w.uy()) <= sq(w.sight)) w.ward_seen_ms = now_ms;
        int pct = in_base(w) || w.disabled_until > now_ms ? 0 : 100;
        for (const Unit& v : units)
            if (pct && &v != &w && v.alive && v.ward_id && v.team == w.team && v.ward_born < w.ward_born && dist2(v.ux(), v.uy(), w.ux(), w.uy()) <= 600LL * 600) pct /= 2;
        if (now_ms - w.ward_seen_ms > 90'000) pct /= 2;
        o->vision_ms += 10 * pct, w.ward_credit_ms += 10 * pct;  // (1 s × pct %)
    }
}

}  // namespace em
