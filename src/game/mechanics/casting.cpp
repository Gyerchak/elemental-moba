// Casting [U-42][U-53][U-106] and what every SkillKind does in the world [U-109][U-131].
#include "core/wall_rules.hpp"
#include <algorithm>
#include <format>
#include <limits>
#include "game/match/layout.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/world.hpp"
#include "game/mechanics/held_attack.hpp"
#include "game/mechanics/cc_canister.hpp"
#include "game/mechanics/growth.hpp"
#include "game/mechanics/possession.hpp"
#include "game/loadout/insight.hpp"
#include "game/loadout/domination.hpp"
#include "game/loadout/sorcery.hpp"
#include "game/loadout/resolve.hpp"
#include "game/loadout/inspiration.hpp"

namespace em {

namespace {
// A passive echo replays the original basic spell through the part scheduler.
// There is no separate part definition, charge spend, cooldown or second proc.
constexpr std::uint8_t kEchoBasic = 255;
bool echoes_basic(const SkillDef& passive, std::size_t slot) {
    return passive.proc == kProcOnCast && passive.empower_skills && passive.delay_ms > 0 &&
           slot >= std::size_t(Slot::Q) && slot <= std::size_t(Slot::E) && ((passive.empower_slots >> slot) & 1);
}

// A unit-centered hostile burst needs a live primary target at release.
// Leaps and throws have their own landing and range rules.
constexpr bool locked_burst(const SkillDef& d) {
    return d.targeted && d.kind == SkillKind::Burst && target_side_of(d) == 0 &&
           !d.leap_ms && !targeted_flip(d);
}
static_assert([] {
    SkillDef d;
    d.kind = SkillKind::Burst;
    if (locked_burst(d)) return false;
    d.targeted = true;
    if (!locked_burst(d)) return false;
    d.ally = true;
    if (locked_burst(d)) return false;
    d.ally = false;
    d.leap_ms = 250;
    return !locked_burst(d);
}());

// [U-579] a combination is cast on the key of its last skill: while it is cast, that key holds the combined skill
struct ComboOnKey {
    Unit& u;
    std::size_t s;
    const SkillDef* keep;
    const SkillDef* put;
    ComboOnKey(Unit& un, std::uint8_t slot, const SkillDef* combo)
        : u(un), s(std::min<std::size_t>(slot, un.skill.size() - 1)), keep(un.skill[s]), put(combo ? combo : keep) {
        u.skill[s] = put;
    }
    ~ComboOnKey() {
        if (u.skill[s] == put) u.skill[s] = keep;
        else if (u.steal_slot == s && u.steal_keep == put) u.steal_keep = keep;  // [U-614] the cast stole a skill onto its own key: it stays
    }
    ComboOnKey(const ComboOnKey&) = delete;
    ComboOnKey& operator=(const ComboOnKey&) = delete;
};
}  // namespace

const SkillDef* World::combo_def(const Unit& u, std::uint8_t combo) const {
    if (combo == 0 || u.kind != UnitKind::Champion || combo > champions()[std::size_t(u.champ)].combos.size()) return nullptr;
    const SkillDef& d = champions()[std::size_t(u.champ)].combos[combo - 1].skill;
    return d.kind == SkillKind::None ? nullptr : &d;
}

// [U-579] remembers this key press; returns 1 + the combination it completes (its keys pressed within its window, in its
// order unless any order is allowed), 0 = none. A completed combination starts the count again.
std::uint8_t World::combo_pressed(Unit& u, std::uint8_t slot) {
    if (u.kind != UnitKind::Champion || !allows(Mech::Combos)) return 0;  // ([U-591])
    const auto earlier = u.presses;
    u.presses = {{{slot, now_ms}, earlier[0]}};
    const ChampionDef& cd = champions()[std::size_t(u.champ)];
    for (std::size_t ci = 0; ci < cd.combos.size(); ++ci) {
        const ChampionDef::Combo& k = cd.combos[ci];
        const int n = int(std::ranges::count_if(k.keys, [](std::uint8_t x) { return x != 0; }));
        if (k.meets() || k.skill.kind == SkillKind::None || n < 2 || k.keys[std::size_t(n - 1)] == 0) continue;  // ([U-640] a meet rule is no key combination)
        // the last n presses, oldest first: earlier ones (if pressed within the window), then this one
        std::array<std::uint8_t, 3> seq{};
        bool fresh = true;
        for (int j = 0; j < n - 1; ++j) {
            const auto [key, ms] = earlier[std::size_t(n - 2 - j)];
            fresh = fresh && key != 0 && now_ms - ms <= k.window_ms;
            seq[std::size_t(j)] = key;
        }
        seq[std::size_t(n - 1)] = slot;
        if (!fresh) continue;
        bool match = true;
        for (int j = 0; j < n; ++j)
            match = match && (k.any_order ? std::ranges::count(seq.begin(), seq.begin() + n, k.keys[std::size_t(j)]) == 1 : seq[std::size_t(j)] == k.keys[std::size_t(j)]);
        if (!match) continue;
        u.presses = {};
        return std::uint8_t(ci + 1);
    }
    return 0;
}

std::size_t World::slot_of(const Unit& u, const SkillDef* d) const {
    std::size_t own = u.skill.size();
    for (std::size_t sl = 0; sl < u.skill.size(); ++sl)
        if (u.skill[sl] == d || (u.combo_cast == d && u.combo_slot == sl)) own = sl;
    return own;
}

bool World::steering(const Unit& u, const SkillDef* d) const {
    return d && u.steer_until > now_ms && u.steer_slot < u.skill.size() &&
           (u.skill[u.steer_slot] == d || (u.combo_cast == d && u.combo_slot == u.steer_slot));
}

// [U-621] pct % of the cooldown still left + ms come off this key (a charge skill: its next charge comes that much sooner)
void World::refund_cooldown(Unit& u, std::size_t sl, std::int32_t pct, std::int32_t ms, std::int32_t floor_ms) {
    if (sl >= u.ab.size()) return;
    AbilityRt& a = u.ab[sl];
    for (std::int64_t* t : {&a.cd_end_ms, &a.charge_next_ms}) {
        const std::int64_t remaining = *t - now_ms;
        if (remaining <= floor_ms) continue;
        const std::int64_t refund = remaining * std::clamp(pct, 0, 100) / 100 + std::max(0, ms);
        *t -= std::min(remaining - floor_ms, refund);
    }
}

void World::cd_reset(Unit& u, const SkillDef& d, std::size_t own_slot, std::size_t exclude_slot) {
    for (std::size_t sl = 0; sl < u.ab.size(); ++sl)
        if (sl != exclude_slot && (d.cd_reset_slots ? ((d.cd_reset_slots >> sl) & 1) != 0 : sl == own_slot))
            refund_cooldown(u, sl, d.cd_reset_pct, d.cd_reset_ms, d.cd_reset_floor_ms);
}

// [U-621] the skill d of `owner` hit `target` (an enemy): does its reset come? ([U-602] "the target carries a status" is a
// condition row {Status → CdReset}, effects.cpp)
void World::skill_hit_resets(Unit& owner, const SkillDef& d, const Unit& target) {
    if (!d.cd_reset_if || target.team == owner.team) return;
    const std::size_t own = slot_of(owner, &d);
    if (own >= owner.skill.size()) return;
    const bool champ = target.kind == UnitKind::Champion;
    bool pass = false;
    switch (d.cd_reset_if) {
        case 1: pass = true; break;
        case 2: pass = champ; break;
        case 3: pass = !target.alive; break;
        case 4: pass = champ && !target.alive; break;
        case 6:  // a takedown: killed now, or later by anyone (on_kill) within the window
            pass = champ && !target.alive;
            if (champ && target.alive) owner.ab[own].reset_on = target.id, owner.ab[own].reset_until = now_ms + d.cd_reset_window_ms;
            break;
        default: break;
    }
    if (pass) cd_reset(owner, d, own);
}

// [U-640] the unique outcomes of combined abilities found this tick: each is cast by its champion where the skills met, aimed
// the way the moving skill went, on the key of that champion's skill (its rank; no cost, no cooldown)
void World::cast_mix_outcomes() {
    const std::vector<MixOut> outs = std::move(mix_outs_);
    mix_outs_.clear();
    for (const MixOut& m : outs) {
        Unit* u = find(m.owner);
        if (!u || !u->alive || !m.def) continue;
        const ComboOnKey on_key(*u, m.slot, m.def);
        const std::int32_t len = std::max(1, m.def->range);
        const std::size_t first = fx.size();
        cast_at_ = true, cast_at_x_ = m.x, cast_at_y_ = m.y;
        cast_skill(*u, Slot(on_key.s), m.x + std::int32_t(std::int64_t(m.dir.x) * len / kOne), m.y + std::int32_t(std::int64_t(m.dir.y) * len / kOne), 0);
        cast_at_ = false;
        for (std::size_t k = first; k < fx.size(); ++k) fx[k].mix_out = true;
    }
}

// [U-734] the parts of the skill on key s (ChampionDef parts with part_key s + 1) wait for their time; deterministic: in their order
void World::queue_parts(Unit& u, Slot s) {
    if (u.kind != UnitKind::Champion || u.champ < 0) return;
    // A collected active releases its passive volley only after success.
    const auto& loan = u.lent[std::size_t(s)];
    if (loan.on && loan.keep && loan.keep->kind == SkillKind::Passive && loan.keep->grant_ms) return;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    for (std::size_t i = 0; i < c.parts.size(); ++i)
        if (c.parts[i].kind != SkillKind::None && c.parts[i].part_from != 2 && c.parts[i].part_key == std::uint8_t(s) + 1 &&
            !(c.parts[i].part_follow_target && u.skill[std::size_t(s)] && u.skill[std::size_t(s)]->impact_field))
        {
            // Complete the caster's simultaneous teleport before their first
            // field pulse. Leave every other scheduled part on its own clock.
            const auto& part=c.parts[i];
            const auto* main=u.skill[std::size_t(s)];
            if (main && main->kind==SkillKind::Field && main->follow && !part.part_at_ms &&
                !part.part_from && part.kind==SkillKind::Blink && part.teleport) {
                const ComboOnKey on_key(u,std::uint8_t(s),&part);
                cast_skill(u,Slot(on_key.s),u.cast.x,u.cast.y,u.cast.target);
                continue;
            }
            // Timed direct strikes inside a host use one release and one
            // schedule. Absolute offsets avoid accumulating tick rounding.
            const int repeats = main && main->enter && main->vanish_ms && part.direct_hit &&
                                part.part_follow_target && part.mark && part.tick_ms > 0 ? main->bounce : 0;
            for (int n = 0; n <= repeats; ++n)
                part_casts_.push_back({.owner = u.id, .target = u.cast.target, .part = std::uint8_t(i), .slot = std::uint8_t(s),
                                       .at_ms = now_ms + part.part_at_ms + n * part.tick_ms,
                                       .x = u.cast.x, .y = u.cast.y, .from_x = u.ux(), .from_y = u.uy()});
        }
}

// [U-734] the parts whose time came are cast on their key (its rank; no cost, no cooldown), like a combination's outcome
void World::cast_parts() {
    if (part_casts_.empty()) return;
    std::vector<PartCast> due;
    std::erase_if(part_casts_, [&](const PartCast& p) { return p.at_ms <= now_ms && (due.push_back(p), true); });
    for (const PartCast& p : due) {
        Unit* u = find(p.owner);
        if (!u || !u->alive || u->kind != UnitKind::Champion || u->champ < 0) continue;
        if (p.part == kEchoBasic) {
            const SkillDef* passive = u->skill[0];
            if (!passive || !echoes_basic(*passive, p.slot) || !u->skill[p.slot] || u->lent[p.slot].on ||
                u->killed_ms >= p.at_ms - passive->delay_ms) continue;
            const auto last = u->ab[p.slot].last_cast_ms;
            cast_skill(*u, Slot(p.slot), p.x, p.y, p.target);
            u->ab[p.slot].last_cast_ms = last;
            continue;
        }
        const SkillDef& def = champions()[std::size_t(u->champ)].parts[p.part];
        // Acquire targets at arrival, even when a short dash finishes early.
        if ((def.part_targets || def.part_after_dash) && std::ranges::any_of(fx, [&](const Effect& f) {
                return !f.dead && f.dash && f.owner == p.owner && f.def == u->skill[p.slot];
            })) {
            part_casts_.push_back(p);
            continue;
        }
        const auto* main = u->skill[p.slot];
        if (main && main->enter && main->bounce && main->vanish_ms && def.direct_hit && def.part_follow_target && def.mark) {
            const auto* anchor = find(p.target);
            const auto start = u->ab[p.slot].last_cast_ms;
            if (!anchor || !anchor->alive || u->vanish_host != p.target || u->vanish_def != main ||
                p.at_ms < start + def.part_at_ms) continue;
            const Unit* chosen = anchor;
            if (p.at_ms > start + def.part_at_ms) {
                // Prefer a new enemy, then the oldest mark. Equal distance
                // ties use unit ID, independent of the order of the roster.
                chosen = nullptr;
                std::int64_t best_mark = 0, best_distance = 0;
                for (const auto& t : units) {
                    if (t.team == u->team || !t.alive || t.ward || t.is_structure() || !targetable(t) ||
                        !visible_to(u->team,t) || !can_target(*u,def,t) || (def.hits && !(def.hits & cat_bit(t.category())))) continue;
                    const auto distance = dist2(anchor->ux(),anchor->uy(),t.ux(),t.uy());
                    if (distance > std::int64_t(def.range) * def.range) continue;
                    std::int64_t marked = 0;
                    for (int i = 0; i < t.st.size(); ++i) {
                        const auto& m = t.st[i];
                        if (m.kind == StatusKind::Mark && m.value == def.mark && m.source == u->id)
                            marked = std::max(marked,m.until_ms);
                    }
                    if (!chosen || marked < best_mark || (marked == best_mark &&
                        (distance < best_distance || (distance == best_distance && t.id < chosen->id)))) {
                        chosen = &t;
                        best_mark = marked;
                        best_distance = distance;
                    }
                }
            }
            if (chosen && targetable(*chosen) && chosen->team != u->team) {
                const ComboOnKey on_key(*u, p.slot, &def);
                cast_skill(*u, Slot(on_key.s), chosen->ux(), chosen->uy(), chosen->id);
            }
            continue;
        }
        const ComboOnKey on_key(*u, p.slot, &def);
        std::int32_t tx = p.x, ty = p.y;
        // from the aimed point: what is placed (a blast, a field, a wall, a pillar) lands ON it; what travels (a bolt, a wave,
        // a cone …) starts there and goes on along the aim (as far again)
        const bool placed = def.kind == SkillKind::Burst || def.kind == SkillKind::Field || def.kind == SkillKind::Wall || def.kind == SkillKind::Pillar;
        if (def.part_follow_target && p.target) {
            if (const Unit* locked = find(p.target)) {
                tx=locked->ux(); ty=locked->uy();
                if (placed) cast_at_=true, cast_at_x_=tx, cast_at_y_=ty;
            } else continue;
        } else if (def.part_from == 2 || def.part_from == 3) {
            // Advance the origin with the shooter while preserving the original aim.
            tx = u->ux() + (p.x - p.from_x);
            ty = u->uy() + (p.y - p.from_y);
        } else if (def.part_from == 1 && placed) {
            cast_at_ = true, cast_at_x_ = p.x, cast_at_y_ = p.y;
        } else if (def.part_from == 1) {
            cast_at_ = true, cast_at_x_ = p.x, cast_at_y_ = p.y;
            tx = p.x + (p.x - p.from_x), ty = p.y + (p.y - p.from_y);
            if (tx == p.x && ty == p.y) tx += std::int32_t(std::int64_t(u->face.x) * std::max(1, def.range) / kOne), ty += std::int32_t(std::int64_t(u->face.y) * std::max(1, def.range) / kOne);
        }
        cast_skill(*u, Slot(on_key.s), tx, ty, def.part_targets && !def.part_after_dash ? 0 : p.target);
        cast_at_ = false;
    }
}

void World::start_cast(Unit& u, const Order& o) {
    const ComboOnKey on_key(u, o.slot, combo_def(u, o.combo));  // [U-579]
    const Slot s = Slot(o.slot);
    if (!can_cast_now(u, s, nullptr, o.sx, o.sy)) return;
    if (active_volley(u,*u.skill[o.slot])) {
        std::erase_if(volleys,[&](const Volley& v) { return v.projectile.owner==u.id && v.slot==s; });
        prepare_extra_shot(u);
        return;
    }
    // The second press only closes the existing field. Keep the original
    // cost and cooldown, and settle the hit on the next effect step.
    if (const Effect* field = active_recovery(u,*u.skill[o.slot])) {
        fx[std::size_t(field - fx.data())].discharge = true;
        return;
    }
    // A stance toggle is independent of the swing already winding up.
    // In particular it must not cancel the hit that consumes the counter.
    if (u.terrain_blade() && s == Slot::W && blade_terrain(o.x, o.y, 100) == Unit::Edge::None)
        return refuse(u, "Target a wall, brush or river");
    if (s == Slot::W && !o.combo && u.duelist_era() && u.duelist_era() < 813) {
        duel_cast(u, s);
        auto& rt = u.ab[o.slot];
        rt.cd_end_ms = now_ms + 500;
        rt.last_cast_ms = now_ms;
        return;
    }
    if (u.innate() == Innate::MartialPoise) growth::begin_poise_cast(u);
    u.casting = true;
    u.cast = o;
    u.poise_until = 0;
    const SkillDef* started = u.skill[o.slot];
    if (!started || !started->keep_windup || u.order.kind != OrderKind::Attack || u.order.target != u.windup_target)
        u.windup_end_ms = 0;
    u.cast_end_ms = now_ms + cast_time(u, s);  // [U-726] (the wind-up the clients see times the same)
    if (const SkillDef* d = u.skill[o.slot]; d && d->charge_up_ms > 0) u.charge_from_ms = now_ms;  // [U-614] charge-up: held until let go (or full)
    if (started && started->ally_mobility_shield == 2 && o.target)
        grant_mobility_shield(u, *started, s, o.target);
    if (u.cast_end_ms <= now_ms) finish_cast(u);
}

// [U-654] every skill that acts at or towards the aimed point has a range for it: projectiles, waves, cones, dashes, blinks,
// tornadoes, lights, blasts, fields, heals, walls, pillars, moved water, lifted stones, ally shields. None: self skills,
// skills aimed where I face, targeted ones (they follow their target [U-628]), held charge-ups (the aim follows the cursor),
// skills that start from a chosen source / my ball / my walked path, the push of a raised stone, recasts that act elsewhere.
std::int64_t World::aim_range(Unit& u, const Order& o) {
    const ComboOnKey on_key(u, o.slot, combo_def(u, o.combo));  // [U-579]
    const Slot s = Slot(std::min<int>(o.slot, int(Slot::Count) - 1));
    const SkillDef* d = u.delivery(std::size_t(s));
    if (!d || d->targeted || d->aim == Aim::Facing || d->charge_up_ms > 0 || (d->ball & 2) || d->path_use || u.vanish_until > now_ms ||
        lol_recast_ready(u, *d) || d->follow)  // ([fin-kits] a field that goes with me: a beam from me)
        return 0;
    const AbilityRt& a = u.ab[std::size_t(s)];
    // the cast it will be: a multicast's next stage (as can_cast_now / finish_cast count it)
    const bool recast = d->casts > 1 && a.mc.casts_used > 0 && a.mc.casts_used < d->casts && now_ms <= a.mc.window_end_ms;
    if (recast && (d->pop_recast || d->recall_marks)) return 0;  // [fin-kits] the recast sets off what is already out there
    const SkillDef::CastStage* st = d->casts > 1 ? &d->stages[recast ? std::min<std::size_t>(a.mc.casts_used, d->stages.size() - 1) : 0] : nullptr;
    if (st && st->kind == SkillKind::None) st = nullptr;
    switch (st ? st->kind : d->kind) {
        case SkillKind::Bolt: case SkillKind::Wave: case SkillKind::Cone:
            if (o.sx >= 0) return 0;  // thrown from the chosen source (water, a rock): the range counts from there
            break;
        case SkillKind::Dash: case SkillKind::Blink: case SkillKind::Tornado: case SkillKind::Lantern: case SkillKind::Burst: case SkillKind::Field:
        case SkillKind::Heal: case SkillKind::Wall: case SkillKind::Pillar: case SkillKind::MoveWater: break;
        case SkillKind::Boulder:
            if (d->lift_beside || (d->casts > 1 && std::ranges::any_of(fx, [&](const Effect& f) { return f.id == a.boulder && !f.dead; }))) return 0;
            break;
        case SkillKind::Shield:
            if (!d->ally) return 0;
            break;
        default: return 0;
    }
    const std::int64_t range = resolved(u, s).range;
    return st && st->range ? st->range * range / std::max(1, d->range) : range;  // (as cast_skill: keeps the scaling of items / sky)
}

// [U-581][U-654] the player's switch "walk into range first" (bits = Cmd::item): a cast aimed out of its range walks there
// first; step_units casts it once the point is in range (or the path ends)
bool World::walk_into_range(Unit& u, std::int16_t bits, const Order& o) {
    if (bits <= 0 || !(bits & kCastWalkIn)) return false;
    const std::int64_t range = aim_range(u, o);
    if (range <= 0 || dist2(u.ux(), u.uy(), o.x, o.y) <= range * range) return false;
    u.order = o;
    u.order.target = 0;  // (a point cast: step_units tells it from a followed target this way)
    path_to(u, o.x, o.y);
    return true;
}

bool World::cast_order(Unit& u, const Order& o) {
    if (!u.casting || (o.slot == std::uint8_t(Slot::W) && !o.combo && u.duelist_era() && u.duelist_era() < 813)) {
        start_cast(u, o);
        return true;
    }
    const SkillDef* d = o.combo ? combo_def(u, o.combo) : u.skill[std::min<std::size_t>(o.slot, u.skill.size() - 1)];
    if (!d || !d->free_cast) return false;
    // [U-456] a skill that may be cast DURING another cast (e.g. a dash inside a swing): the other cast goes on
    const Order keep = u.cast;
    const auto body = u.possession_until, keep_charge = u.charge_from_ms;
    const std::int64_t keep_end = u.cast_end_ms, keep_windup = u.windup_end_ms;
    const std::uint8_t keep_stage = u.cast_stage;
    start_cast(u, o);
    if (u.casting) finish_cast(u);  // (free casts are instant)
    if (body && !u.possession_until) {
        // An instant exit also invalidates a suspended cast on a temporary key.
        if (possession::temporary_key(keep.slot)) return true;
        u.charge_from_ms = keep_charge;
    }
    u.cast = keep, u.cast_end_ms = keep_end, u.windup_end_ms = keep_windup, u.cast_stage = keep_stage, u.casting = true;
    return true;
}

void World::finish_cast(Unit& u) {
    u.casting = false;
    const ComboOnKey on_key(u, u.cast.slot, combo_def(u, u.cast.combo));  // [U-579]
    const Slot s = Slot(u.cast.slot);
    if (!can_cast_now(u, s, nullptr, u.cast.sx, u.cast.sy)) return;
    const SkillDef& d = *u.skill[std::size_t(s)];
    if (u.vanish_until > now_ms && u.vanish_def == &d) return come_out(u, u.cast.x, u.cast.y);  // [U-614] the recast: out there
    if (u.project_until > now_ms && u.project_def == &d) return end_projection(u, false);       // [avl-b2] E1 the recast: wake up
    if (lol_recast(u, d)) return;  // [U-594][U-614] League: spit out who I devoured, pick the card shown (no cost, no cooldown)
    AbilityRt& a = u.ab[std::size_t(s)];
    ResolvedAbility r = resolved(u, s);
    if (const auto* basic = u.delivery(std::size_t(s)); basic != &d && basic->targeted) {
        const auto* t = find(u.cast.target);
        if (!t || !t->alive || !targetable(*t) || !can_target(u, *basic, *t) ||
            (basic->hits && !(basic->hits & cat_bit(t->category())))) return;
        const int side = target_side_of(*basic);
        if (t->team == u.team ? !(side == 1 || (side == 3 && t == &u) ||
                                 (side == 2 && allows(Mech::AllyTargets) && t != &u))
                              : side == 1 || side == 3) return;
        u.cast.x = t->ux();
        u.cast.y = t->uy();
    }
    if (d.ally_mobility_shield || d.ally_hit_charges || d.ball_defence || (d.bailout_ms && d.revive == 3)) {
        const Unit* ally = find(u.cast.target);
        if (!ally || !ally->alive || ally->team != u.team || ally->kind != UnitKind::Champion) return;
        u.cast.x = ally->ux();
        u.cast.y = ally->uy();
    }
    if (d.direct_hit || (d.beam_length && d.targeted)) {
        const auto* t=find(u.cast.target);
        if (!t || !t->alive || !targetable(*t) || !can_target(u,d,*t)) return;
        u.cast.x=t->ux(); u.cast.y=t->uy();
    }
    if (u.cast.target && league_combat() && locked_burst(d)) {
        const Unit* victim = find(u.cast.target);
        if (!victim || !targetable(*victim) || victim->team == u.team) return;
        u.cast.x = victim->ux(), u.cast.y = victim->uy();
    }
    if (pursuit_dash(d)) {
        const Unit* victim = find(u.cast.target);
        if (!victim || victim->team == u.team || !targetable(*victim) || !can_target(u, d, *victim) ||
            (d.hits && !(d.hits & cat_bit(victim->category())))) return;
        u.cast.x = victim->ux(), u.cast.y = victim->uy();
    }
    if (targeted_flip(d)) {
        const Unit* t = find(u.cast.target);
        if (!t || !targetable(*t) || t->team == u.team || t->is_structure() || t->ward ||
            (d.hits && !(d.hits & cat_bit(t->category()))) || !can_target(u, d, *t) || edge_gap(u, *t) > r.range) return;
        u.cast.x = t->ux(), u.cast.y = t->uy();
    }
    if (u.cast.combo) u.combo_cast = &d, u.combo_slot = u.cast.slot;  // [U-579]
    // [U-339] water as numbers: from a source = no carried water; the Avatar pays from its small pool
    const bool water_free = water_skill(d) && water_sourced(u, d, u.cast.sx, u.cast.sy);
    const int src_pct = water_free ? water_source_pct(u, u.cast.sx, u.cast.sy) : 100;  // [U-513] half a source: half the water is still paid ([U-638] rain: more)
    if (water_free && u.stats.resource == ResourceKind::Water) r.cost = r.cost * (100 - src_pct) / 100;
    if (!u.casts && !later_cast_free(d,a,now_ms) && (d.hp_cost || d.hp_cost_rank || d.hp_cost_current_pct || d.hp_cost_max_pct || d.hp_cost_ad)) {
        const int pct = u.mantle && mode_on(MB::Ascension) ? 0 : mode_on(MB::Aura) ? mode_rules()[MK::AuraHealthCostPct] : 100;
        u.hp -= health_payment(d, a.rank, u.hp, u.stats.health.total(), u.stats.attack.total(), pct);
    }
    if (water_skill(d) && u.water_max > 0 && !water_free) u.water = std::max(0, u.water - elements::kAvatarWaterCost);
    if (src_pct < 100 && u.water_max > 0) u.water = std::max(0, u.water - elements::kAvatarWaterCost * (100 - src_pct) / 100);
    // pay [U-60..U-64]; comet = free fuel [U-138]
    const bool free_fuel = u.stats.resource == ResourceKind::Fuel && unlimited_fuel(sky_for(u));  // ([avl-b4] [U-719] E9 my own comet too)
    const std::int32_t cost = std::int32_t(r.cost * 100);
    u.rage_boost = false;
    if (u.stats.resource == ResourceKind::Rage) {  // [U-268] full rage cost paid → this skill +20 % damage
        if (cost > 0 && u.res >= cost) {
            u.res -= cost;
            u.rage_boost = true;
        }
    } else if (!free_fuel) {
        const std::int32_t from_fuel = std::min(u.res, cost);
        u.res -= from_fuel;
        if (u.stats.resource == ResourceKind::Fuel && cost > from_fuel)  // [U-268] life pays the rest
            u.hp = std::max(1, u.hp - (cost - from_fuel) * kLifePerFuel);
    }
    // cooldown + multicast [U-106]
    if (d.casts > 1) {
        const MulticastDef md{.max_casts = std::uint8_t(d.casts), .recast_window_ms = std::uint16_t(d.recast_ms)};
        if (a.mc.casts_used > 0 && now_ms > a.mc.window_end_ms) a.mc = {};
        const auto first_end = a.mc.window_end_ms;
        a.mc.try_cast(md, now_ms);
        if (d.fixed_recast_gap_ms && a.mc.casts_used > 1) a.mc.window_end_ms = first_end;
        u.cast_stage = std::uint8_t(std::max(0, int(a.mc.casts_used) - 1));  // [U-456] (before the reset below)
        a.cd_end_ms = multicast_deadline(d, a.mc, now_ms, a.cd_end_ms, r.cooldown_ms);
        if (a.mc.casts_used >= d.casts) a.mc = {};
    } else if (d.charges > 0) {  // [U-433] one charge used; empty → wait for the next charge
        if (a.charges_used == 0) a.charge_next_ms = d.charge_ms > 0 ? now_ms + duel_recharge(u, std::size_t(s), d) : std::numeric_limits<std::int64_t>::max() / 2;
        const int stock = skill_charges(d,a.rank);
        a.charges_used = std::uint8_t(std::min<int>(a.charges_used + 1, stock));
        const auto gap = u.duelist_era() == 813 && s == Slot::E ? r.cooldown_ms : d.charge_gap_ms;
        a.cd_end_ms = a.charges_used < stock ? now_ms + gap : a.charge_next_ms;
    } else {
        a.cd_end_ms = now_ms + r.cooldown_ms;
        u.cast_stage = 0;
    }
    if (const int era = u.duelist_era(); era && !u.cast.combo && s >= Slot::Q && s <= Slot::R) {
        duel_cast(u, s);
    }
    // [U-279] Elemental Cycle: this skill gets the bonus if the cycle was complete; then count its element
    const bool cycle_bonus = u.cycle_ready && d.kind != SkillKind::AvatarState;
    if (cycle_bonus) u.cycle_ready = false;
    u.cycle_boost = cycle_bonus;
    // Resolve the original source before the cast can replace its own kit.
    // The alternate cooldown and current form can already be different by
    // the time a client sees this completion.
    if (!u.cast.combo && u.kind == UnitKind::Champion && s >= Slot::Q && s <= Slot::R &&
        u.champ >= 0 && std::size_t(u.champ) < champions().size()) {
        const auto& cd = champions()[std::size_t(u.champ)];
        const std::size_t key = std::size_t(s) - std::size_t(Slot::Q);
        u.audio_release_ms = now_ms;
        u.audio_source = 0;
        if (&d == &cd.form[key]) u.audio_source = std::uint8_t(26 + key);
        else if (&d == &cd.evolved[key]) u.audio_source = std::uint8_t(14 + key);
        else for (std::size_t i = 2*key; i < 2*key + 2 && i < cd.evolved_more.size(); ++i)
            if (&d == &cd.evolved_more[i]) u.audio_source = std::uint8_t(18 + i);
    }
    skill_boost(u, std::size_t(s));  // [U-614] (kit.cpp)
    if (!dota_on_cast(u, d, s, u.cast.x, u.cast.y, u.cast.target)) {
        if (s >= Slot::Q && s <= Slot::E && !u.cast.combo && u.copies_basic() &&
            !d.part_key && !d.summoner && !d.borrow && !d.ultimate &&
            !u.lent[std::size_t(s)].on && u.steal_slot != std::uint8_t(s))
            u.last_basic = std::uint8_t(s);
        cast_skill(u, s, u.cast.x, u.cast.y, u.cast.target);
        // Both payment and the released effect use the previous stack count.
        if (d.cast_stack.limit && u.alive && !u.cast.combo && u.skill[std::size_t(s)] == &d)
            a.cast_stacks.released(d.cast_stack, now_ms);
    }
    if (d.cd_reset_if == kCdResetOnCast) cd_reset(u, d, std::size_t(s));
    if (growth::has_star_basics(u) && s == Slot::Q && growth::flight_rank(*this, u.id))
        a.cd_end_ms = now_ms;
    if (u.innate() == Innate::MartialPoise && s == Slot::Q && !u.cast.combo &&
        growth::queued_move(u))
        u.poise_until = now_ms + 1;  // only the move already queued during this cast
    if (u.kind == UnitKind::Champion && s >= Slot::Q && s <= Slot::R && !d.summoner && !u.cast.combo) {
        const SkillDef* passive = u.skill[std::size_t(Slot::P)];
        if (passive && passive->charge_cast_slot == std::uint8_t(s) && !u.st.has(StatusKind::Break)) {
            u.travel_charge = std::min(100, u.travel_charge + passive->charge_per_cast);
            if (u.travel_charge == 100) u.travel_remainder = 0;
        }
        if (passive && passive->proc == kProcOnCast) {
            if (passive->empower_skills && passive->delay_ms > 0) {
                const auto slot = std::uint8_t(s);
                if (echoes_basic(*passive, slot) && !u.lent[slot].on && !u.st.has(StatusKind::Break)) {
                    // Spawn and respawn start at full stacks. Only the listed keys count.
                    if (u.hit_count_ms == 0 || u.hit_count_ms <= u.killed_ms)
                        u.hit_count = std::max(0, int(passive->proc_every) - 1);
                    if (count_hit(u, nullptr, 0)) {
                        u.extra_cue_ms[0] = now_ms;
                        part_casts_.push_back({.owner = u.id, .target = u.cast.target, .part = kEchoBasic, .slot = slot,
                                               .at_ms = now_ms + passive->delay_ms, .x = u.cast.x, .y = u.cast.y});
                    }
                }
            } else if (now_ms < u.proc_ready_ms && passive->cd_reset_if == kCdResetOnCast &&
                !u.st.has(StatusKind::Break) && cond_refuses(u, *passive, false).empty())
                cd_reset(u, *passive, std::size_t(Slot::P), std::size_t(s));
            else
                passive_proc(u, nullptr, kProcOnCast);
        }
    }
    if (!u.cast.combo && (d.casts <= 1 || u.cast_stage == 0 || d.parts_on_recast)) {
        queue_parts(u,s);

    }  // [U-734] its parts (a multicast: its first cast)
    if (const SkillDef* p = u.skill[std::size_t(Slot::P)]; p && p->kind == SkillKind::Passive && p->drop_ms > 0 && !canister::equipped(p) && s != Slot::P && allows(Mech::GroundDrops))
        drop_thing(*p, u.team, u.id, u.x, u.y, u.face, p->sub, u.stats);  // [avl-b4] [U-719] a passive's thing (drop_ms) at every cast (Agam's kachoris)
    u.boost_pct = u.boost_size = 0;
    if (u.kind == UnitKind::Champion) own_gain(u, champions()[std::size_t(u.champ)].own.per_cast);  // [U-614] the own bar fills by casting
    if (d.lock_ms > 0)  // [U-347] the others wait
        for (std::size_t sl = 0; sl < u.ab.size() && sl < u.skill.size(); ++sl)
            if (sl != std::size_t(s) && (d.lock_slots == 0 || (d.lock_slots >> sl) & 1))
                u.ab[sl].cd_end_ms = std::max(u.ab[sl].cd_end_ms, now_ms + d.lock_ms);
    if (water_free && u.cast.sx >= 0) take_from_source(u, u.cast.sx, u.cast.sy);  // [U-339]
    {  // [U-434] shaping the ground holds the bender in place a moment
        const bool shapes = d.kind == SkillKind::Pillar || d.kind == SkillKind::Wall || d.kind == SkillKind::Boulder || d.kind == SkillKind::StonePush;
        const int root = d.self_root_ms >= 0 ? d.self_root_ms : shapes ? 300 : 0;
        if (root > 0) u.st.add(StatusKind::Root, now_ms + root, 0, u.id);
    }
    u.cycle_boost = false;
    if (has_passive(u, PassiveId::ElementalCycle) && !cycle_bonus) {
        const Element el = base_element(d.sub);
        if (el != Element::None) u.cycle_mask |= std::uint8_t(1u << int(el));
        if (u.cycle_mask == 0b1111) {
            u.cycle_mask = 0;
            u.cycle_ready = true;
        }
    }
    // [U-241] a waterbender casting waterbending pulls the water out of themselves at once
    if (base_element(d.sub) == Element::Water && u.kind == UnitKind::Champion && champions()[std::size_t(u.champ)].element == Element::Water)
        dry(u);
    // keystones that trigger on any skill [U-177]
    if (keystone_on(u, KeystoneId::Tailwind)) {  // ([U-614] not under Break)
        u.st.add(StatusKind::Haste, now_ms + 1'500, lol_buff(&u, 20), u.id);  // [U-484]
        keystone_used(u, 1);
    }
    if (keystone_on(u, KeystoneId::ChiRush)) u.chirush_until = now_ms + 3'000;
    lol_finished(u, std::size_t(s), d);  // [U-614] a borrowed one-cast skill goes back
    if (u.possession_until && s == Slot::R && !u.cast.combo) finish_possession(u);
    mode_cast(u, d, s);                  // [U-691] [sec-modes] charms that act on a cast
    if (d.summoner && u.inspiration_state.swapped_slot==int(s)) inspiration::finish_swap(u,int(s),now_ms);
    if (u.steal_slot == std::size_t(s) && u.steal_once && u.skill[std::size_t(s)] == &d) u.steal_until = std::max<std::int64_t>(1, now_ms);  // [U-614] one cast: back at the next tick (dota.cpp)
}

void World::cast_skill(Unit& u, Slot slot, std::int32_t tx, std::int32_t ty, std::uint32_t target, bool copied) {
    const SkillDef& d = *u.skill[std::size_t(slot)];
    const auto& loan = u.lent[std::size_t(slot)];
    if (loan.on && loan.item >= 0 && d.kind == SkillKind::Redirect && !u.cast.combo) {
        if (!lol_use_active(u, loan.item, tx, ty, target)) u.ab[std::size_t(slot)].cd_end_ms = now_ms;
        return;
    }
    if (targeted_flip(d) && !target) return;  // scripted casts cannot turn a grab into an area attack
    if (u.loadout.league.era >= 2) sorcery::cast(*this, u, d);
    if (u.loadout.league.era >= 2) resolve_path::cast(*this, u, d, target);
    if (!d.summoner && slot>=Slot::Q && slot<Slot::F && u.loadout.league.era==2) insight::cast(u,now_ms);
    if (d.summoner && cast_summoner(u, d, slot, tx, ty, target)) return;  // [fin-sections] [U-575] League-like summoner spells (world.cpp)
    if (d.ally_mobility_shield) {
        if (d.ally_mobility_shield != 2) grant_mobility_shield(u, d, slot, target);
        if (d.ally_mobility_shield == 3) {
            if (target == u.id) {
                if (!d.part_key) u.ab[std::size_t(slot)].last_cast_ms = now_ms;
                return;
            }
            grant_mobility_shield(u,d,slot,u.id);
        }
    } else if (d.targeted && target && ally_cast(u, d, target)) {
        if (!d.part_key) u.ab[std::size_t(slot)].last_cast_ms = now_ms;
        return;
    }
    int follow_damage = 0;
    ResolvedAbility r = resolved(u, slot, copied, &follow_damage);
    // [fin-kits] ScaleBy::Waited: a later cast of a multicast waited since the cast before, a held charge-up since it started
    auto& last_cast = u.ab[std::size_t(slot)].last_cast_ms;
    // A scheduled part has its own effect or extra cue. Releasing it must
    // not restart the parent's animation or postpone its next recast.
    const std::int64_t prev_cast = d.part_key ? last_cast : std::exchange(last_cast, now_ms);
    if (u.innate() == Innate::Arsenal && !d.part_key && !u.cast.combo && arsenal_cast(u, slot, tx, ty, r)) return;
    const std::int64_t wait_from = d.charge_up_ms > 0 && u.charge_from_ms > 0 ? u.charge_from_ms
                                 : d.casts > 1 && u.cast_stage > 0 && prev_cast >= 0 ? std::max<std::int64_t>(1, prev_cast) : 0;
    if (d.pop_recast && d.casts > 1 && u.cast_stage > 0) {  // [fin-kits] the recast: what this skill left out there goes off now
        pop_my_skill(u, d);
        return;
    }
    if (d.puppet && d.casts > 1 && u.cast_stage > 0) return puppets_cast(u, tx, ty);  // [avl-b2] [U-719] E3 the recast: my puppets cast
    // [U-456] a multicast whose casts differ: this cast's own shape / size / damage
    SkillKind kind = d.kind;
    if (const SkillDef::CastStage* st = cast_stage_of(d, u.cast_stage)) kind = st->kind, r.damage = r.damage * st->dmg_pct / 100;
    if (u.boost_pct || u.boost_size) r.damage = r.damage * (100 + u.boost_pct) / 100;  // [U-614] an empowered cast (skill_boost): stronger and bigger
    cast_sized(u, d, u.cast_stage, r);  // [U-726] the same dimensions as the wind-up
    const std::int64_t charged = World::charged(u, d);  // [U-614] a charge-up skill: how full (0 … 1 000) — range and damage grow with it
    if (d.charge_up_ms > 0 && u.charge_from_ms > 0) {
        r.damage = r.damage * (100'000 + (d.charge_dmg_pct - 100) * charged) / 100'000;
        u.charge_from_ms = 0;
    }
    if (d.path_use == 2 && d.path_ms > 0)  // [U-614] back to where I was path_ms ago; the skill then acts there
        if (const auto back = walked_path(u, d.path_ms); back.size() > 1) {
            u.x = back.front().first * kSub, u.y = back.front().second * kSub;
            place_on_walkable(u);
            u.order = {}, u.path.clear();
            tx = u.ux(), ty = u.uy();
        }
    // [U-340] source first: a water skill bent from a chosen source starts there, +25 % range
    const bool from_source = !cast_at_ && water_skill(d) && u.cast.sx >= 0 && u.cast.slot == std::uint8_t(slot) &&
                             water_source_at(u.cast.sx, u.cast.sy) != WaterSource::None && water_sourced(u, d, u.cast.sx, u.cast.sy);
    // [U-378] rock bending (lift a rock, then throw it): an earth bolt / wave picks up a chosen rock and throws IT
    const bool from_rock = !cast_at_ && !from_source && d.sub == SubElement::Earth && source_first(d) && u.cast.sx >= 0 &&
                           u.cast.slot == std::uint8_t(slot) && rock_source_at(u.cast.sx, u.cast.sy) &&
                           dist2(u.cast.sx, u.cast.sy, u.ux(), u.uy()) <=
                               std::int64_t(d.range + elements::kSourceReachCells * kCellUnits) * (d.range + elements::kSourceReachCells * kCellUnits);
    const bool starts_at_source = (from_source && (d.kind == SkillKind::Bolt || d.kind == SkillKind::Wave || d.kind == SkillKind::Cone)) || from_rock;
    const int src_pct = from_source ? source_pct(water_source_at(u.cast.sx, u.cast.sy)) : 100;  // [U-513] mud: half ([U-638] rain: less)
    if (from_source || from_rock) r.range = r.range * (100 + (elements::kSourceRangePct - 100) * src_pct / 100) / 100;
    // [U-614] cast from my ball; [U-640] a combined ability's outcome: from where the skills met
    const Effect* ball = cast_at_ ? nullptr : d.ball & 2 ? ball_of(u.id) : nullptr;
    const bool from_point = ball || cast_at_;
    const std::int32_t bx = cast_at_ ? cast_at_x_ : ball ? ball->ux() : 0, by = cast_at_ ? cast_at_y_ : ball ? ball->uy() : 0;
    std::int32_t ox = starts_at_source ? u.cast.sx : from_point ? bx : u.ux(), oy = starts_at_source ? u.cast.sy : from_point ? by : u.uy();
    if (from_rock) {  // the rock leaves its place (the whole segment / rock breaks) and flies from just beyond it
        const Dir rd = dir_of(std::int64_t(tx) - ox, std::int64_t(ty) - oy);
        damage_wall(ox / kCellUnits, oy / kCellUnits, 1'000'000, rd);
        ox += rd.x * 48 / kOne, oy += rd.y * 48 / kOne;
    }
    // [fin-bending] [U-674] water drawn out of an ice wall leaves it on the target's side, like a thrown rock. (It started inside the
    // wall, broke on it at once and nothing flew: the cooldown was spent and the wall destroyed.)
    if (starts_at_source && from_source && water_source_at(ox, oy) == WaterSource::IceWall) {
        const Dir rd = dir_of(std::int64_t(tx) - ox, std::int64_t(ty) - oy);
        for (int k = 0; k < 8 && Grid::in_bounds(ox / kCellUnits, oy / kCellUnits) && grid.at(ox / kCellUnits, oy / kCellUnits).wall() == Wall::Ice; ++k)
            ox += rd.x * 16 / kOne, oy += rd.y * 16 / kOne;
        ox += rd.x * 24 / kOne, oy += rd.y * 24 / kOne;
    }
    // [U-264] sky events (planetary alignment) stretch durations; damage-over-time has its own %
    const bool dot_skill = d.kind == SkillKind::Field && d.dmg > 0;
    const std::int32_t rk = std::max<std::int32_t>(1, u.ab[std::size_t(slot)].rank) - 1;  // [U-470] ranks above 1
    const std::int32_t cc_ms = d.cc_ms + d.cc_ms_rank * rk;
    const std::int32_t cc_val = slot == Slot::W && u.duelist_era() >= 1317 ? 25 + (5 * rk + 1) / 2 : d.cc_val + d.cc_val_rank * rk;
    const std::int32_t dur_ms = std::int32_t(std::int64_t(d.dur_ms + d.dur_ms_rank * rk) * (dot_skill ? r.dot_pct : r.dur_pct) / 100);
    reveal(u, kStealthKeepCasts);  // [U-478] casting ends invisibility ([sec-vision] unless the stealth keeps through casts)
    if (d.targeted && target)       // [sec-vision] [U-688] League: a targeted skill from fog / a bush shows the caster 2 s
        if (const Unit* tu = find(target)) attack_reveal(u, *tu);
    if (d.aa_reset && u.attack_ready_ms > now_ms) domination::reset(*this, u);
    if (d.aa_reset) u.attack_ready_ms = std::min(u.attack_ready_ms, now_ms);  // [U-465]
    if (d.dispel && allows(Mech::Dispel)) dota_dispel(u, d.dispel >= 2, true);  // [U-476] the caster is cleaned ([U-591])
    if (d.self_cc == StatusKind::Frenzy) u.frenzy_on = target ? target : u.order.kind == OrderKind::Attack ? u.order.target : 0;  // [U-614] the chosen one
    if (d.self_cc != StatusKind::Count && d.self_cc_ms > 0)  // [U-614] what the caster gets (immunity, spell shield, less damage …)
        apply_cc(u.stats, u.id, u, d.self_cc, d.self_cc_ms, status_value(d.self_cc, d.self_cc_val, d.cc_groups), d.sub, status_rule(d));  // ([U-242][U-739])
    for (std::size_t i = 0; i < d.stat_changes.size(); ++i) {
        const auto& c = d.stat_changes[i];
        if (c.key == StatKey::Count || c.how != 1) continue;
        if (u.cast_stage && held_attack::matches(d) && c.key == StatKey::AttackSpeed) continue;
        const int value = c.value + rk * (i == 0 ? d.self_stat1_rank : d.self_stat2_rank);
        const int ms = c.ms + (i == 0 ? rk * d.self_stat1_ms_rank : 0);
        add_timed_stat(u, c.key, value, c.pct, ms, c.stacks, u.id, status_rule(d));
    }
    // [U-602] the cast-time condition rows: another skill instead, another kind this time, a dash to the thing that passes
    // ([U-622] e.g. to the nearest enemy with my mark), more copies. Skill / Kind first: they decide what the rest acts on.
    roll_pick_ = dota_roll_row(d);  // [U-614] Dota-like random effects: the one "random" row of this cast (dota.cpp)
    std::uint8_t cond_on = 0;  // rows that passed at this cast
    int copies = 0;
    std::uint32_t throw_on = 0;    // [fin-kits] CondDo::Throw: the unit …
    std::int32_t throw_dist = 0;   // … and how far at most
    bool dash_to = false;
    std::int32_t dash_x = tx, dash_y = ty;
    for (int round = 0; round < 2; ++round)
        for (std::size_t i = 0; i < d.conds.size(); ++i) {
            const SkillDef::Cond& c = d.conds[i];
            const CondDo then = CondDo(c.then);
            if (!c.what || !cond_on_cast(then) || (then == CondDo::Skill || then == CondDo::Kind) != (round == 0)) continue;
            std::int32_t wx = tx, wy = ty;
            std::uint32_t who = 0;
            const bool protect = d.mark_recast_protection && u.cast_stage > 0 && then == CondDo::DashTo &&
                                 CondIf(c.what) == CondIf::Mark && !c.negate;
            if (!cast_cond(c, u, tx, ty, r.range, protect ? 0 : target, &wx, &wy, &who, protect)) continue;
            if (then == CondDo::Throw && who && !throw_on) throw_on = who, throw_dist = c.amount > 0 ? c.amount : 500;  // [fin-kits]
            cond_on = std::uint8_t(cond_on | (1u << i));
            if (then == CondDo::Skill && cond_depth_ == 0 && c.amount > 0 && std::size_t(c.amount) < u.skill.size()) {
                const SkillDef* other = u.skill[std::size_t(c.amount)];
                if (other && other != &d && other->kind != SkillKind::None && other->kind != SkillKind::Passive) {
                    const ComboOnKey instead(u, std::uint8_t(slot), other);  // on this key: its rank, its cooldown
                    ++cond_depth_;
                    cast_skill(u, slot, tx, ty, target);
                    --cond_depth_;
                    return;
                }
            }
            if (then == CondDo::Kind && c.amount > 0 && c.amount <= int(SkillKind::MoveWater)) kind = SkillKind(c.amount);
            if (then == CondDo::DashTo && !dash_to) dash_to = true, dash_x = wx, dash_y = wy;
            if (then == CondDo::Copies) copies += std::max(0, c.amount);
        }
    if (d.mark_recast_protection && u.cast_stage > 0 && kind == SkillKind::Dash && !dash_to) return;
    if (dash_to && (kind == SkillKind::Dash || kind == SkillKind::Blink)) tx = dash_x, ty = dash_y;  // ([U-614] a teleport to it too)
    const bool copy_basic = slot == Slot::R && u.copies_basic();
    if (copy_basic && (cond_depth_ || u.delivery(std::size_t(slot)) == &d || !allows(Mech::BorrowedSkills))) return;
    if ((d.borrow == 3 || d.borrow == 4) && cond_depth_ == 0 && allows(Mech::BorrowedSkills))  // [U-614] mimic: my last skill again, on this key
        if (const SkillDef* last = copy_basic ? u.delivery(std::size_t(slot)) : d.borrow == 4 ? seen_skill(u, d) : u.last_cast;  // ([avl-b4] [U-719] 4: the last one I saw another champion cast)
            last && last != &d && last->kind != SkillKind::None && last->kind != SkillKind::Passive && !last->ultimate) {
            const ComboOnKey again(u, std::uint8_t(slot), last);
            const std::int16_t keep = u.boost_pct;
            if (d.borrow_pct > 0) u.boost_pct = std::int16_t((100 + keep) * d.borrow_pct / 100 - 100);  // [avl-b4] [U-719] its strength
            ++cond_depth_;
            cast_skill(u, slot, tx, ty, target, copy_basic);
            --cond_depth_;
            u.boost_pct = keep;
            return;
        }
    if (d.auto_mode && u.kind == UnitKind::Champion) {  // [U-614] another autoattack mode (for a while, or for good)
        const int n = std::max<int>(1, champions()[std::size_t(u.champ)].modes);
        if (d.auto_mode_ms > 0) {
            if (!u.auto_mode_until) u.auto_mode_back = u.auto_mode;
            u.auto_mode_until = now_ms + d.auto_mode_ms;
        } else {
            u.auto_mode_until = 0;
        }
        set_auto_mode(u, d.auto_mode == 1 ? (u.auto_mode + 1) % n : d.auto_mode - 2);
    }
    if (d.echo_pop)  // [U-614] cast again: my marks of this skill go off now
        for (Echo& ec : echoes_)
            if (ec.src == u.id && ec.def == &d) ec.until = std::min(ec.until, now_ms);
    if (d.true_sight > 0)  // [U-614] detection ([sec-vision] what it shows)
        u.tsight = d.true_sight, u.tsight_until = now_ms + std::max(500, d.true_sight_ms), u.tsight_sees = d.true_sight_sees, u.tsight_disables = false;
    if (d.stealth && d.kind != SkillKind::Passive) {
        const int duration = (d.stealth_ms > 0 ? d.stealth_ms : dur_ms > 0 ? dur_ms : 3'000) + rk * d.stealth_growth_ms;
        if (d.stealth_delay_ms) {
            u.stealth_pending = &d;
            u.stealth_start = now_ms + d.stealth_delay_ms;
            u.stealth_duration = duration;
        } else stealth_from(u, d, duration);
    }
    const bool thrown = u.cast_stage && held_attack::matches(d);
    if (thrown) {
        if (u.emp_def != &d || !u.emp_hits || now_ms >= u.emp_until) return;
        u.emp_hits = 0;
        held_attack::synchronize(*this,u,d,std::size_t(slot));
    } else if (d.empower_hits) empower_autos(u, d);
    if (d.ally_mobility_shield) r.damage = 0;
    if (!thrown && d.empower_skill && d.empower_hits && league_combat()) r.damage = 0;  // Defer this payload until a basic attack lands.
    if (d.empower_skills) u.esk_n = d.empower_skills, u.esk_def = &d, u.esk_until = now_ms + (d.empower_skill_ms > 0 ? d.empower_skill_ms : 8'000);  // … skills
    if (d.elem_all >= 2) u.elem_all_until = now_ms + std::max(dur_ms, 1'000), u.elem_all_def = &d;  // [avl-b3] [U-719] E10 all elements at once
    // [U-184] aim: at the cursor (normal) or where the champion faces
    if (d.aim == Aim::Facing) {
        const std::int64_t len = std::max<std::int64_t>(1, isqrt(dist2(tx, ty, ox, oy)));
        tx = ox + std::int32_t(u.face.x * len / kOne);
        ty = oy + std::int32_t(u.face.y * len / kOne);
    }
    const Dir dir = snap_dir((tx == ox && ty == oy) ? u.face : dir_of(std::int64_t(tx) - ox, std::int64_t(ty) - oy), d.base_dirs);  // [U-614]
    if (d.turns_caster && !cast_at_) u.face = dir;
    if (d.self_cc == StatusKind::Guard) u.guard_dir = dir;  // [U-614] the guarded side: where it aims
    const std::int64_t dist = isqrt(dist2(tx, ty, ox, oy));
    if (d.base_dirs) tx = ox + std::int32_t(std::int64_t(dir.x) * dist / kOne), ty = oy + std::int32_t(std::int64_t(dir.y) * dist / kOne);  // the point too
    // point casts are clamped to range
    std::int32_t px = tx, py = ty;
    if (r.range > 0 && dist > r.range && !targeted_flip(d)) {
        px = ox + std::int32_t(std::int64_t(dir.x) * r.range / kOne);
        py = oy + std::int32_t(std::int64_t(dir.y) * r.range / kOne);
    }
    if (r.range == 0) {
        px = from_point ? bx : u.ux();
        py = from_point ? by : u.uy();
    }
    // [U-602] OverGround rows: decided with a passed cast row of the same condition; a skill that stays where it lands: on
    // my marked ground there. Speed / Size of rows passed now work from the start.
    const bool moving = kind == SkillKind::Bolt || kind == SkillKind::Wave || kind == SkillKind::Tornado || kind == SkillKind::Dash || kind == SkillKind::Lantern;
    for (std::size_t i = 0; i < d.conds.size(); ++i) {
        const SkillDef::Cond& c = d.conds[i];
        if (CondIf(c.what) != CondIf::OverGround || ((cond_on >> i) & 1)) continue;
        bool pass = !moving && (my_ground(u, c.value, px, py) != nullptr) != c.negate;
        for (std::size_t j = 0; j < d.conds.size(); ++j)
            pass = pass || (((cond_on >> j) & 1) && d.conds[j].what == c.what && d.conds[j].value == c.value && d.conds[j].negate == c.negate);
        if (!pass) continue;
        cond_on = std::uint8_t(cond_on | (1u << i));
        const std::int64_t pct = 100 + std::max(-90, c.amount);
        if (CondDo(c.then) == CondDo::Speed) r.speed = r.speed * pct / 100, r.range = r.range * pct / 100;
        if (CondDo(c.then) == CondDo::Size) r.width = r.width * pct / 100, r.radius = r.radius * pct / 100;
    }
    Effect e;
    e.team = u.team;
    e.owner = u.id;
    e.def = &d;
    e.copied = copied;
    e.follow_damage = follow_damage;
    if (u.innate() == Innate::Arsenal && slot == Slot::Q && !d.part_key && !u.cast.combo)
        e.attack_bonus.weapon = Arsenal::Rifle;
    e.rank_steps = std::uint8_t(rk);
    if (growth::has_star_basics(u) && !u.cast.combo && !d.part_key && growth::dust_skill(slot, kind) &&
        (slot != Slot::R || u.innate() == Innate::Stardust)) {
        e.dust.slot = slot;
        if (!u.st.has(StatusKind::Break)) e.dust.stacks = u.stardust;
    }
    if (targeted_flip(d)) e.target = target;
    e.geo = std::uint8_t(d.geo), e.inner = d.inner;  // [U-461][U-462] the shape rule + the sweet spot
    e.heat = d.heat, e.sweet_heat = d.sweet_heat;    // [U-523]
    e.sweet_zone = std::uint8_t(d.sweet_zone), e.sweet_size = std::uint8_t(d.sweet_size);
    e.cond_on = cond_on;  // [U-602]
    e.wait_from_ms = wait_from;  // [fin-kits]
    // Stages 4..7 inherit the base visual but can have their own sound.
    if (d.casts > 1 && u.cast_stage < 7) e.stage = std::uint8_t(u.cast_stage + 1);
    if (d.casts > 1 && u.cast_stage < d.stages.size() && d.stages[u.cast_stage].kind != SkillKind::None) {
        const SkillDef::CastStage& st = d.stages[u.cast_stage];
        e.sweet = st.sweet_pct;  // [U-456]
        if (st.geo != Geo::Auto) e.geo = std::uint8_t(st.geo);
        if (st.inner >= 0) e.inner = st.inner;
        if (st.sweet_zone != SweetZone::Auto) e.sweet_zone = std::uint8_t(st.sweet_zone);
        if (st.sweet_size > 0) e.sweet_size = std::uint8_t(st.sweet_size);
    }
    if (Geo(e.geo) != Geo::Arc && Geo(e.geo) != Geo::Ring) e.inner = 0;
    e.sub = skill_sub(u, d);  // [U-264]
    e.flow = flow_of(e.sub);
    e.x = starts_at_source || from_point ? ox * kSub : u.x;
    e.y = starts_at_source || from_point ? oy * kSub : u.y;
    e.dir = dir;
    e.damage = std::int32_t(r.damage * (u.rage_boost ? 100 + kRageBoostPct : 100) / 100 * (u.cycle_boost ? 140 : 100) / 100);  // [U-268][U-279]
    if (e.damage > 0) e.damage = e.damage * (100 + draw_from_wall(u, e.sub)) / 100;  // [U-288] a wall nearby as the source
    if (e.damage > 0) e.damage = e.damage * (100 + draw_from_ground(u, e.sub)) / 100;  // [U-638] mud by mud, lava by lava
    if (from_rock) e.damage = e.damage * (100 + elements::kRockSourceBonusPct) / 100;  // [U-378]
    // [U-340] the chosen source; [U-293] else a puddle / ice patch close by. [U-674] water or ice alike: the skill keeps its own element
    if (from_source && champions()[std::size_t(u.champ)].element == Element::Water)
        e.damage = e.damage * (100 + elements::kWaterSourceBonusPct * src_pct / 100) / 100;
    else if (const int wb = draw_from_water_source(u, e.sub); wb > 0)
        e.damage = e.damage * (100 + wb) / 100;
    // the effect an element brings to a skill without crowd control of its own: a taken ground element, [avl-b3] [U-719] a copied one
    // and the E10 versions in other elements (air: a push)
    struct GroundFx { SubElement sub; StatusKind cc; std::int32_t ms, val, dmg_pct, knock; };
    static constexpr GroundFx kElemFx[] = {{SubElement::Water, StatusKind::Slow, 1'500, 30, 100, 0}, {SubElement::Ice, StatusKind::IceRoot, 800, 0, 100, 0},  // ([U-59])
                                           {SubElement::Wood, StatusKind::PlantRoot, 800, 0, 100, 0},     {SubElement::Mud, StatusKind::Slow, 2'000, 45, 100, 0},
                                           {SubElement::Fire, StatusKind::Burn, 2'000, 1'500, 100, 0}, {SubElement::Lava, StatusKind::Burn, 3'000, 2'000, 100, 0},
                                           {SubElement::Earth, StatusKind::Count, 0, 0, 120, 0},     {SubElement::Metal, StatusKind::Count, 0, 0, 115, 0},
                                           {SubElement::Air, StatusKind::Count, 0, 0, 100, 90}};
    const auto elem_fx = [](SubElement s) -> const GroundFx* {
        for (const GroundFx& f : kElemFx)
            if (f.sub == s) return &f;
        return nullptr;
    };
    const GroundFx* ground_fx = nullptr;
    const bool hits_kind = kind == SkillKind::Bolt || kind == SkillKind::Wave || kind == SkillKind::Burst || kind == SkillKind::Field ||
                           kind == SkillKind::Cone || kind == SkillKind::Dash || kind == SkillKind::Tornado;
    if (d.ground_elem) {  // [U-614] the element of the ground at the aimed point (or the one I keep)
        std::optional<SubElement> g = ground_element(px, py, d.needs_range);
        if (g && d.ground_elem_ms > 0) u.taken_sub = std::uint8_t(*g), u.taken_until = now_ms + d.ground_elem_ms, u.taken_next = false;
        if (!g && u.taken_sub != 255 && u.taken_until > now_ms) g = SubElement(u.taken_sub);
        if (g) e.sub = *g, e.flow = flow_of(e.sub), ground_fx = elem_fx(e.sub);
    } else if (u.taken_next && hits_kind) {  // [avl-b3] [U-719] E10 element copy: the element a skill that hit me gave my next cast
        if (u.taken_sub != 255 && u.taken_until > now_ms) e.sub = SubElement(u.taken_sub), e.flow = flow_of(e.sub), ground_fx = elem_fx(e.sub);
        u.taken_next = false;
    }
    e.physical = e.sub == SubElement::Physical && !(league_combat() && d.arcane);
    e.cc = d.charge_cc_full && charged < 1'000 ? StatusKind::Count : d.cc;  // [U-614]
    e.cc_ms = d.cc == StatusKind::Burn ? std::int32_t(std::int64_t(cc_ms) * r.dot_pct / 100) : cc_ms;  // [U-264]
    e.cc_val = status_value(d.cc, cc_val, d.cc_groups);  // [U-614]
    if (d.casts > 1 && u.cast_stage < d.stages.size() && d.stages[u.cast_stage].cc != StatusKind::Count) {  // [U-719] E4: this cast's own
        const SkillDef::CastStage& st = d.stages[u.cast_stage];                                              // crowd control
        e.cc = st.cc, e.cc_ms = st.cc_ms > 0 ? st.cc_ms : cc_ms, e.cc_val = status_value(st.cc, cc_val, d.cc_groups);
    }
    if (d.puppet && e.cc == StatusKind::Bloodbound) e.cc_val = d.puppet;  // [avl-b2] [U-719] E3 a hold that makes puppets (at most this many)
    e.knock = d.knock + d.knock_rank * rk;
    dota_roll(d, e.damage, e.cc_ms);  // [U-614] Dota-like random damage (dota.cpp)
    e.roll_pick = roll_pick_;
    // [avl-b3] [U-719] E10 several elements at once (SkillDef elem_all): this cast is one of `versions`, each weaker (the others: after the switch)
    const SkillDef* all_elems = u.elem_all_until > now_ms ? u.elem_all_def : nullptr;
    const int versions = all_elems && (kind == SkillKind::Bolt || kind == SkillKind::Wave || kind == SkillKind::Burst || kind == SkillKind::Cone)
                             ? std::clamp<int>(all_elems->elem_all, 1, 4) : 1;
    if (versions > 1) e.damage = e.damage * (all_elems->elem_all_pct > 0 ? all_elems->elem_all_pct : 40) / 100;
    if (ground_fx) {  // [U-614] the ground's element brings its effect (when the skill has no crowd control of its own)
        e.damage = e.damage * ground_fx->dmg_pct / 100;
        if (d.cc == StatusKind::Count) e.cc = ground_fx->cc, e.cc_ms = ground_fx->ms, e.cc_val = ground_fx->val;
        if (e.knock == 0) e.knock = ground_fx->knock;  // ([avl-b3] air pushes)
    }
    e.pierce = d.pierce;
    e.group = d.group;
    e.ally = d.ally;
    e.src = u.stats;
    e.tick_ms = d.tick_ms;
    e.light = std::int32_t(r.light_radius);
    if (const HeatLevel* hl = heat_of(d.heat)) {  // [U-523] temperature: strength, speed, burn, light
        e.damage = e.damage * hl->dmg_pct / 100;
        r.speed = r.speed * hl->speed_pct / 100;
        if (e.cc == StatusKind::Burn) e.cc_val = e.cc_val * hl->burn_pct / 100;
        e.light = e.light * hl->light_pct / 100;
    }
    if (e.light > 0) e.light_until = 0;  // set when the effect ends
    // A thrust redirected to a planted anchor sweeps only the dash path.
    if (kind == SkillKind::Dash && d.kind == SkillKind::Cone && d.geo == Geo::Line)
        e.geo = std::uint8_t(Geo::Auto);
    if (e.geo != std::uint8_t(Geo::Auto)) e.width = std::int32_t(r.width), e.length = std::int32_t(r.range);  // [U-462][U-510] a chosen shape uses its own numbers at every kind
    const std::int32_t speed_sub = std::int32_t(std::max<std::int64_t>(1, r.speed) * kSub / cfg.tick_hz);
    if (d.phase_ms > 0) {  // [U-614] walk through terrain for a while
        u.phase_until = now_ms + d.phase_ms;
        u.phase_layers = d.dash_terrain >= 0 ? dash_passes_terrain(d) : std::uint8_t(kCollTerrain | kCollTree | kCollWall);
    }
    if (d.barrier) {  // [U-614] a walkable wall: held in front of me, or standing where cast
        Effect b = e;
        b.kind = FxKind::Barrier, b.vx = b.vy = 0, b.travel_left = 0, b.damage = 0, b.cc = StatusKind::Count, b.knock = 0;
        // ([U-720] a chosen Rect keeps the skill's depth: a 40-deep row of 12 circles across 700 had gaps a bolt flew through)
        b.width = std::int32_t(std::max<std::int64_t>(100, r.width)), b.radius = Geo(b.geo) == Geo::Rect ? std::int32_t(std::max<std::int64_t>(20, r.radius)) : 20;
        // A circular projectile screen moves with its field. Ordinary front walls retain their depth.
        if (d.barrier == 1 && d.follow && Geo(b.geo) == Geo::Circle && r.radius > 0) b.radius = std::int32_t(r.radius);
        b.end_ms = now_ms + std::max(dur_ms, 500);
        if (d.barrier == 2) b.x = px * kSub, b.y = py * kSub;
        else step_barrier(b);
        spawn_fx(b);
        if (kind == SkillKind::Wall) return;
    }
    if (d.ball & (1 | 4)) {  // [U-614] move my ball to the point, or onto an ally
        Effect* b = ball_of(u.id);
        if (!b) {
            Effect nb = e;
            nb.kind = FxKind::Orb, nb.vx = nb.vy = 0, nb.travel_left = 0, nb.damage = 0, nb.cc = StatusKind::Count, nb.knock = 0, nb.light = 0;
            nb.x = u.x, nb.y = u.y, nb.radius = 26, nb.end_ms = std::numeric_limits<std::int64_t>::max() / 2;
            b = &spawn_fx(nb);
        }
        b->def = &d, b->sub = e.sub, b->flow = e.flow, b->target = 0, b->gx = px * kSub, b->gy = py * kSub;
        b->gspeed = std::int32_t(std::max<std::int64_t>(600, r.speed) * kSub / cfg.tick_hz);
        if (d.ball & 4) {  // the ally nearest the point, within range (myself if none)
            const Unit* best = &u;
            std::int64_t bd = dist2(u.ux(), u.uy(), px, py);
            for (const Unit& o : units)
                if (o.alive && o.team == u.team && o.kind == UnitKind::Champion && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(r.range) * r.range + 1)
                    if (const std::int64_t dd = dist2(o.ux(), o.uy(), px, py); dd < bd) bd = dd, best = &o;
            const Unit* selected = d.ball_defence ? find(target) : nullptr;
            b->target = selected && selected->alive && selected->team == u.team ? selected->id : best->id;
        }
        sync_orb_guard(*b, &u);
    }
    if (d.vanish_ms > 0 && !start_vanish(u, d, px, py, target, std::int32_t(r.range), e.damage)) {  // [U-614] gone (or into a unit)
        refuse(u, std::format("{}: nobody to enter there", d.name));
        u.ab[std::size_t(slot)].cd_end_ms = now_ms + 1'000;
        return;
    }
    if (u.terrain_blade() && slot >= Slot::Q && slot <= Slot::R && !u.cast.combo) {
        blade_cast(u, slot, e, px, py, target);
        return;
    }
    if (!lol_cast(u, d, slot, px, py, target, std::int32_t(r.range), dur_ms, e.damage)) return;  // [U-594][U-614] League (lol.cpp)
    const std::int32_t from_x = u.ux(), from_y = u.uy();  // [U-614] (a team teleport)
    if (d.summon > 0 && d.summon_ms > 0) {  // [U-614] own minions (spirits, animals) or clones
        summon(u, d, r.range > 0 ? px : u.ux(), r.range > 0 ? py : u.uy(), std::int32_t(std::int64_t(d.summon_ms) * r.dur_pct / 100));
        for (Unit& m : units_pending_)  // [fin-kits] what a trap / striker summon hits with
            if (m.master == u.id && m.summon_def == &d && !m.summon_hit) m.summon_hit = e.damage;
    }
    // [fin-kits] a throw (condition row), my standing summons sent to the point, my things on the ground called back
    if (Unit* o = throw_on ? find(throw_on) : nullptr; o && o->alive && o->team != u.team) throw_unit(u, *o, e, tx, ty, throw_dist);
    if (d.summon_move || d.recall_drops) {
        Effect b = e;
        b.width = std::int32_t(r.width);
        if (d.summon_move) summons_move(u, b, px, py, r.speed);
        if (d.recall_drops) recall_drops(u, b, r.speed);
    }
    if (d.trail_ms > 0) {  // [U-614] a trail: pieces of this skill's field on my way for dur_ms (a Field skill is only the trail)
        Effect p = e;
        p.kind = FxKind::Field, p.vx = p.vy = 0, p.travel_left = 0;
        p.radius = std::int32_t(std::max<std::int64_t>(24, r.radius > 0 ? r.radius : r.width / 2));
        trails_.push_back({u.id, now_ms + std::max(dur_ms, 500), d.trail_ms, p});
        if (kind == SkillKind::Field) return;
    }
    legends_cast(u, d, px, py, dur_ms);  // [avl-b2] [U-719] E1 projection, E2 giving bending back, E7 giant form (legends.cpp)
    if (kind == SkillKind::Dash || kind == SkillKind::Blink) passive_proc(u, nullptr, 9);  // [avl-b5] [U-719] a passive on my dash
    const auto haste = [&] { u.st.add(StatusKind::Haste, now_ms + dur_ms, lol_buff(&u, cc_val), u.id, status_rule(d)); };  // the speed of hastes, flights, forms ([U-739])
    // [U-828] A secondary shield, form change or teleport can succeed
    // without an effect tied to the part. Keep the parent slot independent.
    const auto part_cue = [&] {
        if (!d.part_key || u.kind != UnitKind::Champion || u.champ < 0 ||
            std::size_t(u.champ) >= champions().size()) return;
        const auto& parts = champions()[std::size_t(u.champ)].parts;
        for (std::size_t i = 0; i < parts.size() && i+1 < u.extra_cue_ms.size(); ++i)
            if (&parts[i] == &d) u.extra_cue_ms[i+1] = now_ms;
    };
    const int flight_ms = d.lob_ms ? d.lob_ms : d.lob_speed ?
        int((isqrt(dist2(ox,oy,px,py))*1000 + d.lob_speed-1)/d.lob_speed) : 0;
    if (!d.fuse_attach && flight_ms && (kind==SkillKind::Burst || kind==SkillKind::Field)) {
        // The airborne object is visual only. The stationary effect below
        // arms at the same deadline, regardless of creatures crossed in flight.
        Effect lob=e;
        lob.kind=FxKind::Bolt;
        lob.geo=std::uint8_t(Geo::Circle);
        lob.visual_only=true;
        lob.damage=0;
        lob.radius=std::clamp(int(r.width/2),24,125);
        lob.landing_x=px*kSub; lob.landing_y=py*kSub;
        lob.vx=lob.landing_x-lob.x; lob.vy=lob.landing_y-lob.y;
        lob.end_ms=now_ms+flight_ms;
        lob.arm_ms=now_ms;
        spawn_fx(lob);
    }
    if (d.recoil_distance && (kind==SkillKind::Bolt || kind==SkillKind::Wave || kind==SkillKind::Cone)) {
        const int distance=d.recoil_distance;
        pull_toward(u,u.ux()-int(std::int64_t(dir.x)*(distance+1)/kOne),
                      u.uy()-int(std::int64_t(dir.y)*(distance+1)/kOne),
                      distance,0,d.recoil_speed?d.recoil_speed:1500,u.id);
    }
    switch (kind) {
        case SkillKind::Bolt:
        case SkillKind::Wave: {
            const CastShape cs = cast_shape(kind, r.range, r.width, r.radius);  // [U-720]
            e.kind = cs.kind, e.radius = cs.radius, e.width = cs.width;
            if (e.kind == FxKind::Wave && Geo(e.geo) == Geo::Rect && r.radius > 0) {
                // Rectangular fronts specify lateral span and half-depth independently.
                e.radius = std::int32_t(r.radius);
                if (d.shield_pass) e.ally = true;
            }
            e.vx = std::int32_t(std::int64_t(dir.x) * speed_sub / kOne);
            e.vy = std::int32_t(std::int64_t(dir.y) * speed_sub / kOne);
            e.travel_left = std::int32_t(r.range * kSub);
            if (kind == SkillKind::Wave && d.wave_behind) {
                // Clip only the rear extension at a map edge. The endpoint stays fixed.
                std::int64_t back = d.wave_behind * kSub;
                auto clip = [&](int pos, int axis) {
                    if (axis) back = std::min(back, std::int64_t(axis > 0 ? pos : kMapUnits*kSub-1-pos)*kOne/std::abs(axis));
                };
                clip(e.x,dir.x);
                clip(e.y,dir.y);
                e.x -= int(dir.x*back/kOne);
                e.y -= int(dir.y*back/kOne);
                e.travel_left += int(back);
                e.arm_ms = now_ms + d.delay_ms;
            }
            if (league_combat() && kind == SkillKind::Bolt && d.targeted && !d.ally && target) {
                e.target = target;
                e.travel_left = 2 * kMapUnits * kSub;
                e.pierce = false;
            }
            e.end_ms = now_ms + 10'000;
            if (d.recall_marks && d.mark && u.cast_stage > 0) {
                // Snapshot every origin before the first hit. Overlapping bolts
                // can kill another marked target or spawn new units.
                std::vector<std::pair<int, int>> origins;
                for (auto& o : units)
                    if (o.team != u.team && o.alive && o.st.consume(StatusKind::Mark, u.id, d.mark) && targetable(o))
                        origins.emplace_back(o.x, o.y);
                for (const auto& [x, y] : origins) {
                    Effect back = e;
                    back.back = true;
                    back.born_ms = now_ms;
                    back.x = x;
                    back.y = y;
                    back.dir = dir_of(std::int64_t(u.x)-x, std::int64_t(u.y)-y);
                    const int speed = d.return_speed > 0 ? d.return_speed * kSub / cfg.tick_hz : speed_sub;
                    back.vx = std::int32_t(std::int64_t(back.dir.x) * speed / kOne);
                    back.vy = std::int32_t(std::int64_t(back.dir.y) * speed / kOne);
                    back.travel_left = std::int32_t(isqrt(dist2(u.x,u.y,x,y)));
                    back.target = 0;
                    back.pierce = true;
                    effect_hits(back);
                    if (back.travel_left > 0) spawn_fx(back);
                }
                break;
            }
            if (d.direct_hit && d.targeted) {
                if (const auto* locked = find(target); locked && locked->alive && locked->team != u.team && targetable(*locked)) {
                    e.target=target;
                    e.kind=FxKind::Bolt;
                    e.x=locked->x; e.y=locked->y;
                    e.geo=std::uint8_t(Geo::Circle);
                    e.travel_left=0;
                    e.vx=e.vy=0;
                    e.pierce=false;
                    if (d.part_follow_target && d.mark && d.part_key) {
                        // The slash identifies only the locked victim. Its
                        // artwork must not damage any neighbouring units.
                        Effect sign=e;
                        sign.kind=FxKind::Burst;
                        sign.target=0;
                        sign.radius=body_reach(*locked->body,size_pct(*locked));
                        sign.visual_only=true;
                        sign.damage=0;
                        sign.arm_ms=now_ms;
                        sign.end_ms=now_ms+std::max(1,d.dur_ms);
                        spawn_fx(sign);
                    }
                    effect_hits(e);
                }
                break;
            }
            if (d.volley_rounds) {
                int rounds = d.volley_rounds + rk*d.volley_per_rank;
                if (d.volley_crit) rounds += int(std::int64_t(rounds) * std::clamp(u.stats.crit_chance,0,12500) / 10000);
                rounds=std::clamp(rounds,1,128);
                e.volley_shot=true;
                e.pierce=false;
                e.kind=FxKind::Bolt;
                e.geo=std::uint8_t(Geo::Circle);
                volleys.push_back({e,now_ms,now_ms+std::max(1,dur_ms),1,rounds,slot});
                spawn_fx(e);
                break;
            }
            if (d.part_key && d.part_targets && league_combat()) {
                copies = 0;
                // Select visible enemies in order of distance. Break distance ties by unit ID.
                std::vector<std::pair<std::int64_t, std::uint32_t>> nearby;
                for (const Unit& t : units) {
                    if (t.team == u.team || t.ward || t.is_structure() || !targetable(t) || (d.part_after_dash && t.id==target)) continue;
                    const auto d2 = dist2(ox, oy, t.ux(), t.uy());
                    if (d2 <= r.range * r.range && visible_to(u.team, t) && can_target(u, d, t))
                        nearby.emplace_back(d2, t.id);
                }
                std::ranges::sort(nearby);
                e.travel_left = 2 * kMapUnits * kSub;
                e.pierce = false;
                if (nearby.empty()) break;
                const auto shots = d.part_round_robin ? d.part_targets : std::min<std::size_t>(nearby.size(), d.part_targets);
                for (std::size_t i = 0; i < shots; ++i) {
                    if (i == nearby.size()) e.damage = std::int32_t(std::int64_t(e.damage) * d.part_round_robin / 100);
                    e.target = nearby[i % nearby.size()].second;
                    spawn_fx(e);
                }
                break;
            }
            if (d.control == 1 && d.draw_speed) {  // [U-686] drawn: its head follows the mouse's way from now (World::follow_drawn)
                u.steer_path.clear();
                e.end_ms += drawn_ms(d);
                e.draw_step = speed_sub;
            }
            // Collision-sensitive missiles must traverse the first segment too.
            if (u.cast_lag_ms && !(d.impact_radius || d.shield_pass || d.hit_limit || d.wave_behind)) {  // [X-03] what the player saw left this long ago: it starts that far along, not through a wall
                const std::int32_t ticks = std::int32_t(cfg.tick_hz) * u.cast_lag_ms / 1'000;
                for (std::int32_t t = 0; t < ticks && e.travel_left > 0; ++t) {
                    const int nx = (e.x + e.vx) / kSub / kCellUnits, ny = (e.y + e.vy) / kSub / kCellUnits;
                    if (!Grid::in_bounds(nx, ny) || grid.at(nx, ny).wall() != Wall::None) break;
                    e.x += e.vx, e.y += e.vy, e.travel_left -= std::max(1, std::abs(e.vx) + std::abs(e.vy));
                }
            }
            if (d.companion_shot && kind == SkillKind::Bolt && !d.targeted) {
                // Both projectiles aim at the selected point from their own
                // origins. A transferred companion may be on either team.
                Effect second = e;
                const auto* host = u.companion_until > now_ms ? find(u.companion_host) : nullptr;
                if (host && host->alive && host != &u) {
                    second.x = host->x;
                    second.y = host->y;
                } else {
                    second.x -= std::int32_t(std::int64_t(dir.y)*60*kSub/kOne);
                    second.y += std::int32_t(std::int64_t(dir.x)*60*kSub/kOne);
                }
                const auto dx = std::int64_t(tx)*kSub - second.x;
                const auto dy = std::int64_t(ty)*kSub - second.y;
                second.dir = dx || dy ? dir_of(dx,dy) : e.dir;
                second.vx = std::int32_t(std::int64_t(second.dir.x)*speed_sub/kOne);
                second.vy = std::int32_t(std::int64_t(second.dir.y)*speed_sub/kOne);
                spawn_fx(second);
            }
            spawn_fx(e);
            break;
        }
        case SkillKind::Dash: {  // the effect drags its owner [U-51] fire jets / charges
            domination::mobility(*this, u);
            const CastShape cs = cast_shape(kind, r.range, r.width, r.radius);  // [U-720]
            e.kind = cs.kind;
            e.dash = true;
            e.radius = cs.radius;
            e.vx = std::int32_t(std::int64_t(dir.x) * speed_sub / kOne);
            e.vy = std::int32_t(std::int64_t(dir.y) * speed_sub / kOne);
            e.travel_left = std::int32_t(std::min<std::int64_t>(r.range, dist == 0 ? r.range : std::max<std::int64_t>(dist, 120)) * kSub);
            if (d.dash_target_only && d.targeted) e.target = target;
            if (pursuit_dash(d)) {
                e.travel_left = std::int32_t(r.range * kSub);
                e.draw_step = speed_sub;  // turning must not lose speed to repeated integer normalisation
            }
            if (d.dash_landing && r.radius > 0) {
                e.travel_left = std::int32_t(std::min<std::int64_t>(r.range, dist) * kSub);
                e.landing_x = px * kSub;
                e.landing_y = py * kSub;
                e.landing_radius = std::int32_t(r.radius);
            }
            e.pierce = true;
            e.end_ms = now_ms + 3'000;
            if (e.dust.slot == Slot::W)
                e.end_ms = now_ms + std::int64_t(e.travel_left) * 2'000 / std::max(1, speed_sub) / cfg.tick_hz + 500;
            if (d.sub == SubElement::Fire) u.st.add(StatusKind::Flying, now_ms + 600, 0, u.id);  // jets lift you
            if (d.burrow) {  // [U-50] under the ground for the whole way (the moving dust still shows where)
                const std::int64_t ms = std::int64_t(e.travel_left) * 1'000 / kSub / std::max<std::int64_t>(1, r.speed) + 60;
                u.untargetable_until = std::max(u.untargetable_until, now_ms + ms);
                u.st.add(StatusKind::Invisible, now_ms + ms, 0, u.id);
                u.ghost_until = now_ms + ms;
            }
            const auto dash_id = spawn_fx(e).id;
            if (d.snapback_ms && e.landing_radius && !d.part_key && !u.cast.combo) {
                std::erase_if(return_pads, [&](const auto& p) { return p.owner == u.id && p.key == slot; });
                return_pads.push_back({u.id, next_id++, dash_id, slot, &d, u.x, u.y, now_ms + d.snapback_ms, 0, copied});
            }
            break;
        }
        case SkillKind::Burst: {
            if (d.fuse_attach) {
                e.kind = FxKind::Bolt;
                e.geo = std::uint8_t(Geo::Circle);
                e.width = int(r.width);
                e.radius = std::max(1,e.width/2);
                e.landing_radius = int(r.radius);
                e.landing_x = px*kSub;
                e.landing_y = py*kSub;
                e.vx = e.landing_x - e.x;
                e.vy = e.landing_y - e.y;
                e.arm_ms = now_ms;
                e.end_ms = now_ms + std::max(1,flight_ms);
                spawn_fx(e);
                break;
            }
            const CastShape cs = cast_shape(kind, r.range, r.width, r.radius);  // [U-720]
            e.kind = cs.kind;
            if (!from_caster(cs.kind, Geo(e.geo))) e.x = px * kSub, e.y = py * kSub;
            e.radius = cs.radius;
            e.arm_ms = now_ms + flight_ms + d.delay_ms;
            e.end_ms = e.arm_ms + (d.area_entry_ms ? d.area_entry_ms : 300);
            if (d.leap_ms > 0) kit_leap(u, d, px, py);  // [sec-roles] [U-614] I fly there; the burst is the slam (kit.cpp)
            if (d.trap_ms > 0 && allows(Mech::Traps)) {  // [U-614] it waits for an enemy (step_effects arms it) ([U-591])
                trap_limit(u, d);  // [sec-vision] at its limit the oldest goes
                e.trap = true;
                e.arm_ms = std::numeric_limits<std::int64_t>::max() / 2;
                e.end_ms = now_ms + flight_ms + d.trap_ms;
            }
            if (d.bush_ms > 0 && allows(Mech::Bushes)) grow_bushes(px, py, e.radius, d.bush_ms);  // [U-614] ([U-591])
            if (const std::ptrdiff_t sn = d.snow_bend ? find_snow(u, std::max<std::int32_t>(d.needs_range, 32)) : -1; sn >= 0) {  // [fin-bending] [U-247]
                if (std::size_t(sn) < clouds.size()) clouds.erase(clouds.begin() + sn);  // the snow cloud is bent away from where it was …
                add_cloud(CloudKind::Snow, px, py, e.radius, d.delay_ms + dur_ms);   // … and lands at the point
            }
            spawn_fx(e);
            for (int b = 1, step = int(std::max<std::int64_t>(160, isqrt(dist2(px, py, ox, oy)))); b <= d.bounce && !e.trap; ++b) {  // [fin-kits] it bounces on
                step = std::max(40, step / 2);
                e.x += std::int32_t(std::int64_t(dir.x) * step / kOne) * kSub, e.y += std::int32_t(std::int64_t(dir.y) * step / kOne) * kSub;
                e.arm_ms += 300, e.end_ms += 300;
                spawn_fx(e);
            }
            break;
        }
        case SkillKind::Field:
        case SkillKind::Heal: {
            const CastShape cs = cast_shape(kind, r.range, r.width, r.radius);  // [U-720]
            e.kind = cs.kind;
            if (!from_caster(cs.kind, Geo(e.geo))) e.x = px * kSub, e.y = py * kSub;
            e.radius = cs.radius;
            std::int32_t dur = kind == SkillKind::Heal ? 450 : dur_ms;
            if (has_passive(u, PassiveId::Molten) && d.sub == SubElement::Lava) dur += 1'000;
            e.arm_ms = now_ms + flight_ms + (flight_ms || d.no_dash || d.ground_root_ms || (league_combat() && kind == SkillKind::Field) ? d.delay_ms : 0);
            e.end_ms = e.arm_ms + dur;
            e.next_tick_ms = e.arm_ms;
            // The silence check uses live overlap even between damage pulses.
            // A timed copy here would incorrectly persist after leaving.
            if (e.kind == FxKind::Field && d.field_silence && !e.ally && e.cc == StatusKind::Silence)
                e.cc = StatusKind::Count;
            // A continuous slow must refresh before expiry, even when a server tick straddles the interval.
            if (d.no_dash && d.delay_ms && e.cc == StatusKind::Slow && e.cc_ms == e.tick_ms && !e.damage)
                e.tick_ms = std::max(1, e.tick_ms / 2);
            Effect& f = spawn_fx(e);
            if (d.sub == SubElement::Lava) lava_pool(px, py, f.radius, dur, u.id);  // [X-56]
            if (kind == SkillKind::Field) scorch(f);                        // [U-227][U-244]
            if (d.bush_ms > 0 && allows(Mech::Bushes)) grow_bushes(px, py, f.radius, d.bush_ms);   // [U-614] ([U-591])
            if (d.cc == StatusKind::Blind)  // smoke / ash / mist / sand: a cloud that blocks vision [U-241]
                add_cloud(d.sub == SubElement::Steam ? CloudKind::Steam : base_element(d.sub) == Element::Earth ? CloudKind::Sand : CloudKind::Smoke,
                          px, py, f.radius, dur);
            if (kind == SkillKind::Heal) {
                std::int32_t amount = std::int32_t(r.damage * 100);
                if (has_passive(u, PassiveId::Tide)) amount = amount * 130 / 100;
                const Shape sh = shape_of(f);
                const Poly pl = script_poly(script_of(f));
                for (Unit& o : units)
                    if (o.alive && o.team == u.team && o.kind == UnitKind::Champion &&
                        (geo_is_poly(Geo(f.geo)) ? touches(pl, hitbox(o)) : touches(sh, hitbox(o)))) {
                        const std::int32_t heal_here = sorcery::support(*this, u, o, d, amount + std::int32_t(pct_hp_part(d, o)));  // [U-313] + % of the ally's health
                        u.stat_healing += std::max(0, std::min(heal_here, o.stats.health.total() - o.hp)) / 100;
                        heal(o, heal_here, &u);  // [U-484] my heal power
                        if (d.dispel && allows(Mech::Dispel)) dota_dispel(o, d.dispel >= 2, true);  // [fin-kits] a heal that cleanses the allies it reaches
                    }
            }
            break;
        }
        case SkillKind::Cone: {
            const CastShape cs = cast_shape(kind, r.range, r.width, r.radius);  // [U-720]
            e.kind = cs.kind;
            e.length = d.beam_length > 0 ? d.beam_length : cs.length;
            e.width = cs.width;
            if (!from_caster(cs.kind, Geo(e.geo))) e.radius = cs.radius;
            e.end_ms = now_ms + (d.nkeys && dur_ms > 0 ? dur_ms : 250);  // [U-510] a cone with keys lasts as long as it is set to
            Effect& f = spawn_fx(e);
            effect_hits(f);
            scorch(f);  // [U-227][U-244]
            break;
        }
        case SkillKind::Wall: {
            if (d.sub == SubElement::Ice && !from_source) use_water_source(u);  // [U-294] a puddle / ice patch used as the source is gone
            // [U-380] the wall standard: segments of 100, 33 / 66 / 99 thick, 1 / 2 levels, HP per segment (+ per rank)
            const int rank = std::max<int>(1, u.ab[std::size_t(slot)].rank);
            const bool metal = wall_kind_of(d.sub) == Wall::Metal;  // [U-388] small, strong
            const WallSpec ws{.thick = (d.wall_thick ? std::clamp<int>(d.wall_thick, 1, 3) : metal || d.control == 2 ? 1 : 2) * kWallThickStep,  // drawn: thin [U-436]
                              .level = d.wall_level ? std::clamp<int>(d.wall_level, 1, 2) : 2,
                              .hp = (d.wall_hp ? d.wall_hp : d.sub == SubElement::Ice ? kIceWallSegHp : metal ? kMetalSegHp : kWallSegHp) +
                                    d.wall_hp_rank * (rank - 1)};
            const std::int32_t wall_len = d.wall_segs ? d.wall_segs * kWallSegLen : metal ? kWallSegLen : std::int32_t(r.width);
            const std::int32_t life = metal ? dur_ms * kMetalWallLifePct / 100 : dur_ms;
            const auto first_segment = next_seg_;
            if (d.control == 2 && u.draw_pts.size() >= 2 && u.draw_slot == std::uint8_t(slot)) {  // [U-402] the drawn path
                raise_along(u, u.draw_pts, r.width, r.range + 50, wall_kind_of(d.sub), life, base_element(d.sub) == Element::Earth, ws);
                u.draw_pts.clear();
            } else if (d.path_use == 1 && d.path_ms > 0) {  // [U-614] along the path I walked (up to its width long)
                raise_along(u, walked_path(u, d.path_ms), r.width, 0, wall_kind_of(d.sub), life, base_element(d.sub) == Element::Earth, ws);
            } else if (Geo(d.geo) == Geo::Custom && d.npoly >= 4) {  // [avl-b5] [U-719] a sculpted wall: its own shape (SkillDef poly:
                // forward,side corners in % of the radius, or of half the width), turned to the aim, the corners joined in order
                // (repeat the first corner to close it)
                const std::int64_t rad = std::max<std::int64_t>(60, r.radius > 0 ? r.radius : r.width / 2);
                std::vector<std::pair<std::int32_t, std::int32_t>> pts;
                for (int k = 0; k + 1 < d.npoly; k += 2) {
                    const auto fwd = std::int32_t(d.poly[std::size_t(k)] * rad / 100), side = std::int32_t(d.poly[std::size_t(k) + 1] * rad / 100);
                    pts.push_back({px + rot_x(dir, fwd, side), py + rot_y(dir, fwd, side)});
                }
                raise_along(u, pts, std::int64_t(1) << 40, 0, wall_kind_of(d.sub), life, base_element(d.sub) == Element::Earth, ws);
            } else if (d.radius > 0) {  // ring [Iron Prison]
                raise_ring(px, py, std::int32_t(r.radius), life, u.team, wall_kind_of(d.sub), ws);
                // A terrain-only follow-up must not trigger an extra spell hit over the landing burst.
                if (league_combat() && d.part_key && d.part_from == 1 && !e.damage && e.cc == StatusKind::Count && !e.knock) {
                    part_cue();
                    break;
                }
                e.kind = FxKind::Burst;
                e.x = px * kSub;
                e.y = py * kSub;
                e.radius = std::int32_t(r.radius) - 20;
                e.arm_ms = now_ms;
                e.end_ms = now_ms + 200;
                spawn_fx(e);
            } else {
                const Dir along{-dir.y, dir.x};
                raise_wall(px, py, along, wall_len, wall_kind_of(d.sub), life, u.team, base_element(d.sub) == Element::Earth, ws);
            }
            if (d.control == 2)
                for (auto sid = first_segment; sid < next_seg_; ++sid)
                    if (auto seg = segs.find(sid); seg != segs.end()) seg->second.drawn = true;
            break;
        }
        case SkillKind::Pillar: {  // [U-45]
            if (d.dent) {  // [U-352] a dent: the same as a raised rock, the other way; the middle is the deepest
                const int rc = std::int32_t(std::max<std::int64_t>(r.radius, r.width / 2)) / kCellUnits, ccx = px / kCellUnits, ccy = py / kCellUnits;
                const bool rect = Geo(e.geo) == Geo::Rect;  // [avl-b3] [U-719] a long chasm: the dent follows its hitbox (2 × radius along the aim × width)
                const std::int64_t half = std::max<std::int64_t>(kCellUnits, r.width / 2);
                cell_team_ = u.team;
                for (int yy = ccy - rc; yy <= ccy + rc; ++yy)
                    for (int xx = ccx - rc; xx <= ccx + rc; ++xx) {
                        const int d2 = (xx - ccx) * (xx - ccx) + (yy - ccy) * (yy - ccy);
                        if ((!rect && d2 > rc * rc) || !Grid::in_bounds(xx, yy) || protected_cell(xx, yy)) continue;
                        int depth = d.dent >= 2 && d2 * 4 <= rc * rc * 3 ? 2 : 1;
                        if (rect) {
                            const std::int64_t ax = std::int64_t(xx - ccx) * kCellUnits, ay = std::int64_t(yy - ccy) * kCellUnits;
                            const std::int64_t along = std::abs(ax * dir.x + ay * dir.y) / kOne, across = std::abs(ay * dir.x - ax * dir.y) / kOne;
                            if (along > r.radius || across > half) continue;
                            depth = d.dent >= 2 && across * 4 <= half * 3 && along * 8 <= r.radius * 7 ? 2 : 1;
                        }
                        raise_ground(xx, yy, -depth, now_ms + dur_ms);
                    }
                cell_team_ = Team::Neutral;
            } else {
                raise_pillar(px, py, std::int32_t(r.radius), dur_ms, u.team);
            }
            e.kind = FxKind::Burst;
            e.x = px * kSub;
            e.y = py * kSub;
            e.radius = std::int32_t(r.radius);
            e.arm_ms = now_ms + 150;
            e.end_ms = now_ms + 450;
            spawn_fx(e);
            break;
        }
        case SkillKind::Tornado: {
            const CastShape cs = cast_shape(kind, r.range, r.width, r.radius);  // [U-720]
            e.kind = cs.kind;
            e.radius = cs.radius;
            e.vx = std::int32_t(std::int64_t(dir.x) * speed_sub / kOne);
            e.vy = std::int32_t(std::int64_t(dir.y) * speed_sub / kOne);
            e.travel_left = std::int32_t(r.range * kSub);
            e.end_ms = now_ms + dur_ms;
            e.next_tick_ms = now_ms;
            e.pierce = true;
            spawn_fx(e);
            break;
        }
        case SkillKind::Shield: {
            part_cue();
            auto give = [&](Unit& o) {
                if (d.bailout_ms && d.revive == 3) {
                    if (!allows(Mech::Bailout)) return;
                    Effect rune{};
                    rune.kind = FxKind::Burst;
                    rune.owner = u.id;
                    rune.target = o.id;
                    rune.def = &d;
                    rune.team = u.team;
                    rune.visual_only = true;
                    rune.x = o.x;
                    rune.y = o.y;
                    rune.radius = 90;
                    rune.recoverable = int(std::clamp<std::int64_t>(r.damage, 1, 1'000'000) * 100);
                    rune.arm_ms = now_ms;
                    rune.end_ms = o.bailout_until = now_ms + std::max(dur_ms, 500);
                    spawn_fx(rune);
                    return;
                }
                if (d.ally_hit_charges) {
                    const int rank = std::max(1, int(u.ab[std::size_t(slot)].rank));
                    const int slow = d.cc_val + (rank - 1) * d.cc_val_rank +
                                     int(std::int64_t(std::max(0,u.stats.ability_power)) * d.ally_hit_slow_ap / 10'000);
                    o.ally_strike = {u.id, now_ms + dur_ms, std::int32_t(std::clamp<std::int64_t>(r.damage, 0, 1'000'000)),
                                     std::clamp(slow, 0, 100), d.cc_ms, d.ally_hit_charges};
                    return;
                }
                const std::int32_t sh = lol_given_shield(&u, sorcery::support(*this, u, o, d, std::int32_t(r.damage * 100)), &o);  // [U-484]
                if (sh > 0) o.st.add(StatusKind::Shield, now_ms + dur_ms, sh, u.id, status_rule(d));  // ([U-614] 0: only the buff below, e.g. invulnerable on an ally; [U-739])
                if (d.bailout_ms > 0 && allows(Mech::Bailout)) o.bailout_until = now_ms + std::max(dur_ms, 500);  // [U-614] saved from death
                if (d.gold_give && &o != &u) give_gold(u, o, d);  // [U-614]
                o.shield_sub = std::uint8_t(d.sub);  // shown on the HP bar [U-155]
                if (d.cc != StatusKind::Count && cc_group(d.cc) == 0)  // [U-614] a buff in the cc slot goes with the shield
                    apply_cc(u.stats, u.id, o, d.cc, cc_ms, status_value(d.cc, cc_val, d.cc_groups), d.sub, status_rule(d));
                if (&o != &u)  // [avl-b5] [U-719] an ally shield's "hit" stat changes go to the allies it shields (Hakoda's charge)
                    for (const SkillDef::StatChange& c : d.stat_changes)
                        if (c.key != StatKey::Count && c.how == 0) add_timed_stat(o, c.key, c.value, c.pct, c.ms, c.stacks, u.id, status_rule(d));
                u.stat_shielding += sh / 100;
            };
            if (d.ally_hit_charges || d.ball_defence || (d.bailout_ms && d.revive == 3)) {
                if (Unit* ally = find(target); ally && ally->alive && ally->team == u.team && ally->kind == UnitKind::Champion)
                    give(*ally);
            } else if (!d.ally) give(u);
            else if (r.radius > 0) {  // [U-508] allies inside the aimed circle (the 7 ally shields used to reach only the caster)
                for (Unit& o : units)
                    if (o.alive && o.team == u.team && o.kind == UnitKind::Champion && dist2(o.ux(), o.uy(), px, py) <= r.radius * r.radius) give(o);
            } else {  // the ally nearest the aimed point, within range; nobody there = myself
                Unit* best = &u;
                std::int64_t bd = dist2(u.ux(), u.uy(), px, py);
                for (Unit& o : units)
                    if (o.alive && o.team == u.team && o.kind == UnitKind::Champion && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= r.range * r.range)
                        if (const std::int64_t dd = dist2(o.ux(), o.uy(), px, py); dd < bd) bd = dd, best = &o;
                give(*best);
            }
            if (d.size_bonus) {  // [U-129] armour makes the model (and hitbox) bigger
                u.tmp_size = d.size_bonus;
                u.tmp_size_until = now_ms + dur_ms;
                recompute_stats(u);
            }
            break;
        }
        case SkillKind::Haste:
            // [U-744] An explicit self haste was applied above. Its speed and
            // duration are independent of the status on empowered attacks.
            if (!held_attack::matches(d) && (d.self_cc != StatusKind::Haste || d.self_cc_ms <= 0)) haste();
            break;
        case SkillKind::Blink: {
            part_cue();
            domination::mobility(*this, u);
            if (!d.teleport) {  // [U-229] no dash teleports for now: a very fast dash instead
                e.kind = FxKind::Bolt;
                e.radius = 20;
                const std::int32_t fast = 4'000 * kSub / std::int32_t(cfg.tick_hz);
                e.vx = dir.x * fast / kOne;
                e.vy = dir.y * fast / kOne;
                e.travel_left = std::int32_t(std::min<std::int64_t>(dist, r.range) * kSub);
                e.pierce = true;
                e.damage = 0;
                e.end_ms = now_ms + 1'000;
                static constexpr SkillDef kFastDash{.name = "fast dash", .kind = SkillKind::Dash};
                e.def = &kFastDash;
                e.dash = true;
                spawn_fx(e);
                break;
            }
            const std::int32_t step = std::int32_t(std::min<std::int64_t>(dist, r.range));  // real teleport
            for (std::int32_t s = step; s >= 0; s -= 16) {
                const std::int32_t nx = (u.ux() + dir.x * s / kOne) * kSub, ny = (u.uy() + dir.y * s / kOne) * kSub;
                if (nx >= 0 && ny >= 0 && nx / kSub < kMapUnits && ny / kSub < kMapUnits && body_violations(u, nx, ny) == 0) {  // whole body must fit [X-94]
                    u.x = nx;
                    u.y = ny;
                    break;
                }
            }
            u.order = {};
            break;
        }
        case SkillKind::Lantern: {  // [U-118][X-62]
            const CastShape cs = cast_shape(kind, r.range, r.width, r.radius);  // [U-720]
            e.kind = cs.kind;
            e.radius = cs.radius;
            e.vx = std::int32_t(std::int64_t(dir.x) * speed_sub / kOne);
            e.vy = std::int32_t(std::int64_t(dir.y) * speed_sub / kOne);
            e.travel_left = std::int32_t(std::min<std::int64_t>(dist, r.range) * kSub);
            e.end_ms = now_ms + r.light_ms;
            e.damage = 0;
            spawn_fx(e);
            break;
        }
        case SkillKind::WindSense: u.wind_sense_until = now_ms + kWindSenseMs; break;  // [U-141]
        case SkillKind::Flight:  // [U-51][U-77][U-224]
            u.st.add(StatusKind::Flying, now_ms + dur_ms, 0, u.id);
            u.lifted_by = kAirSelf;
            // Sky Ascension: the farther you aim, the higher you fly (40 … reach_height); Updraft: 120
            u.fly_height = d.reach_height > 0 ? std::int32_t(40 + (d.reach_height - 40) * std::min<std::int64_t>(dist, std::max(1, d.range)) /
                                                                  std::max(1, d.range))
                                              : 120;
            haste();
            break;
        case SkillKind::MagicStance:  // [U-264]
            u.magic_until = now_ms + dur_ms;
            u.magic_sub = std::uint8_t(d.sub);
            break;
        case SkillKind::AvatarState:  // [U-279] fly + power + size + speed
            u.avatar_until = now_ms + dur_ms;
            u.st.add(StatusKind::Flying, now_ms + dur_ms, 0, u.id);
            u.lifted_by = kAirSelf;
            u.fly_height = 120;
            haste();
            add_feed(std::format("{} enters the Avatar State!", u.name));
            break;
        case SkillKind::SelfFreeze:  // [U-143] frozen self: untouchable, no heat
            u.st.add(StatusKind::Frozen, now_ms + dur_ms, 0, u.id);
            u.untargetable_until = now_ms + dur_ms;
            u.order = {};
            break;
        case SkillKind::Bloodbend: {  // [U-78] targeted, full moon only
            Unit* t = find(target);
            if (t && t->alive && t->team != u.team) apply_cc(u.stats, u.id, *t, StatusKind::Bloodbound, cc_ms, d.puppet, d.sub, status_rule(d));  // ([avl-b2] E3 a puppet)
            break;
        }
        case SkillKind::Boulder: {  // [U-27] cast 1 = raise, cast 2 = push
            AbilityRt& a = u.ab[std::size_t(slot)];
            Effect* rock = nullptr;
            for (Effect& f : fx)
                if (f.id == a.boulder && !f.dead) rock = &f;
            if (!rock || d.casts <= 1) {  // [U-406] a one-cast lift only raises (others push it)
                if (rock) rock->dead = true;  // [U-383] one lifted stone per caster and skill (no stacking)
                if (d.lift_beside) {
                    px = u.ux() + std::int32_t(std::int64_t(dir.x) * (body_reach(*u.body, size_pct(u)) + r.width / 2 + 8) / kOne);
                    py = u.uy() + std::int32_t(std::int64_t(dir.y) * (body_reach(*u.body, size_pct(u)) + r.width / 2 + 8) / kOne);
                }
                const CastShape cs = cast_shape(kind, r.range, r.width, r.radius);  // [U-720]
                e.kind = cs.kind;
                e.x = px * kSub;
                e.y = py * kSub;
                e.radius = cs.radius;
                e.end_ms = now_ms + d.recast_ms;
                e.travel_left = std::int32_t(r.range * kSub);
                a.boulder = spawn_fx(e).id;
                earth_events.push_back({px / kCellUnits, py / kCellUnits});
                earth_event_team.push_back(u.team);
            } else {
                const Effect rest = *rock;  // (copy: spawn_fx below may move the vector)
                const Dir pd = dir_of(std::int64_t(tx) - rock->ux(), std::int64_t(ty) - rock->uy());
                rock->dir = pd;
                rock->vx = std::int32_t(std::int64_t(pd.x) * speed_sub / kOne);
                rock->vy = std::int32_t(std::int64_t(pd.y) * speed_sub / kOne);
                rock->end_ms = now_ms + 5'000;
                if (d.casts > 2 && a.mc.casts_used > 0 && a.mc.casts_used < d.casts) {
                    a.boulder = spawn_fx(rest).id;  // [U-383] more shots left: the next stone is ready where this one was
                } else {
                    a.boulder = 0;
                    a.mc = {};
                }
            }
            break;
        }
        case SkillKind::WaterSpout:  // [U-189] ride the water (only over water, ends on land)
            if (!on_any_water(u)) {
                refuse(u, "Water Spout needs water under you");
                u.ab[std::size_t(slot)].cd_end_ms = now_ms + 1'000;
                break;
            }
            u.st.remove(StatusKind::Swimming);
            u.st.add(StatusKind::WaterRide, now_ms + dur_ms, 0, u.id);
            haste();
            break;
        case SkillKind::StonePush: {  // [U-406] push a lifted stone: the chosen one, else the nearest within range
            Effect* rock = nullptr;
            std::int64_t best = -1;
            const bool chosen = u.cast.sx >= 0 && u.cast.slot == std::uint8_t(slot);
            for (Effect& f : fx) {
                if (f.dead || f.kind != FxKind::Boulder || f.vx != 0 || f.vy != 0) continue;
                const std::int64_t to_me = dist2(f.ux(), f.uy(), u.ux(), u.uy());
                if (to_me > std::int64_t(d.range) * d.range) continue;
                const std::int64_t d2 = chosen ? dist2(f.ux(), f.uy(), u.cast.sx, u.cast.sy) : to_me;
                if (chosen && d2 > 120LL * 120) continue;
                if (best < 0 || d2 < best) best = d2, rock = &f;
            }
            const int pushed = rock ? 0 : push_wall(u, tx, ty, std::int32_t(d.range), bend_power(u, d));  // [?-41] no stone, but a whole wall: it slides away
            if (pushed == 1) break;
            if (pushed == 2) {  // [fin-bending] [U-314] too heavy (push_wall said so)
                u.ab[std::size_t(slot)].cd_end_ms = now_ms + 1'000;
                break;
            }
            if (!rock) {
                refuse(u, std::format("{}: no lifted stone or wall in reach", d.name));
                u.ab[std::size_t(slot)].cd_end_ms = now_ms + 1'000;
                break;
            }
            // the stone flies with THIS skill (its damage, its cc, its owner); the old resting one is gone
            const Dir pd = dir_of(std::int64_t(tx) - rock->ux(), std::int64_t(ty) - rock->uy());
            e.kind = FxKind::Boulder;
            e.x = rock->x, e.y = rock->y;
            e.radius = rock->radius;
            e.dir = pd;
            e.vx = std::int32_t(std::int64_t(pd.x) * speed_sub / kOne);
            e.vy = std::int32_t(std::int64_t(pd.y) * speed_sub / kOne);
            e.travel_left = std::int32_t(r.range * kSub);
            e.end_ms = now_ms + 5'000;
            rock->dead = true;
            spawn_fx(e);  // (rock may dangle after this push_back — not used any more)
            break;
        }
        case SkillKind::Transform:  // [U-456] the form: attack %, healing %, speed, size for dur_ms
            part_cue();
            u.transform_until = now_ms + dur_ms;
            if (slot == Slot::R && u.duelist_era() >= 813) u.ghost_until = std::max(u.ghost_until, u.transform_until);
            u.transform_attack_pct = std::int16_t(lol_buff(&u, d.buff_attack_pct));  // [U-484] buff power
            u.transform_heal_pct = std::int16_t(lol_buff(&u, d.buff_heal_pct));
            if (cc_val > 0) haste();
            if (d.size_bonus > 0) u.tmp_size = d.size_bonus, u.tmp_size_until = now_ms + dur_ms;
            if (u.kind == UnitKind::Champion) {  // [U-614] the second form's skills: for dur_ms, or (0 ms) a switch there and back
                u.form_until = dur_ms > 0 ? now_ms + dur_ms : 0;
                const auto deadline = u.ab[std::size_t(slot)].cd_end_ms;
                set_form(u, dur_ms > 0 || !u.form_on);
                // Two directions of the same stance switch use one R timer.
                // All other skills retain their separate form cooldowns.
                const auto* reverse = u.skill[std::size_t(slot)];
                if (league_combat() && !d.part_key && slot == Slot::R && !dur_ms && reverse && reverse != &d &&
                    reverse->kind == SkillKind::Transform && !reverse->dur_ms && reverse->cd_ms == d.cd_ms)
                    u.ab[std::size_t(slot)].cd_end_ms = deadline;
            }
            recompute_stats(u);
            if (league_combat() && d.dmg > 0 && r.radius > 0 && !dur_ms && d.cc == StatusKind::Airborne) {
                // A damaging emergence uses normal area contact, including
                // resistances and spell shields. Resolve control only once.
                e.kind = FxKind::Burst;
                e.x = u.x;
                e.y = u.y;
                e.radius = std::int32_t(r.radius);
                e.arm_ms = now_ms;
                e.end_ms = now_ms + 300;
                spawn_fx(e);
                break;
            }
            if (d.cc != StatusKind::Count && r.radius > 0)  // [U-472] the form's entrance: crowd control around (e.g. fear minions away)
                for (Unit& o : units)
                    if (o.alive && o.team != u.team && !o.is_structure() && (!d.hits || (d.hits & cat_bit(o.category()))) &&
                        dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= r.radius * r.radius)
                        apply_cc(u.stats, u.id, o, d.cc, cc_ms, cc_val, d.sub, status_rule(d));
            break;
        case SkillKind::MoveWater: {  // [U-398] the water is MOVED: taken from the source, laid down at the target
            const std::int32_t rad = std::int32_t(std::max<std::int64_t>(48, r.radius));
            const std::int32_t life = dur_ms > 0 ? dur_ms : std::int32_t(elements::kPuddleMs);
            std::size_t pi = 0;
            switch (from_source ? water_source_at(u.cast.sx, u.cast.sy, &pi) : WaterSource::None) {
                case WaterSource::Patch: case WaterSource::Mud:  // the puddle moves ([U-638] the map's mud is no patch)
                    if (pi < clouds.size()) clouds[pi].until_ms = now_ms, clouds[pi].used = true;
                    break;
                case WaterSource::Lasting: drain_water(u.cast.sx, u.cast.sy, rad, life); break;              // the river gives it
                case WaterSource::IceWall: damage_wall(u.cast.sx / kCellUnits, u.cast.sy / kCellUnits, rad); break;  // melted off
                default: break;  // from carried water (paid as the skill's cost)
            }
            add_cloud(d.sub == SubElement::Ice ? CloudKind::IcePatch : CloudKind::Puddle, px, py, rad, life);  // ([U-674] what the skill makes of it)
            if (d.dmg > 0 || d.cc != StatusKind::Count || d.knock > 0) {  // the wave of water lands: a hit there
                e.kind = FxKind::Burst;
                e.x = px * kSub;
                e.y = py * kSub;
                e.radius = rad;
                e.arm_ms = now_ms + d.delay_ms;
                e.end_ms = e.arm_ms + 300;
                spawn_fx(e);
            }
            break;
        }
        case SkillKind::IcePath:
            if (fire_family(d.sub)) {  // [U-225] Heat Draw: pull the heat out of lava → stone ground, fuel back
                cool_lava(u.ux(), u.uy(), std::int32_t(r.radius));
                if (u.res_max > 0) u.res = std::min(u.res_max, u.res + elements::kHeatDrawFuel);
                // [U-292] … and out of steam: the cloud falls as water on the ground. Everybody inside it at that
                // moment becomes wet (the normal time); nothing else happens to them.
                for (Cloud& c : clouds)  // [U-293] … and ice patches melt into water
                    if (c.kind == CloudKind::IcePatch && dist2(c.x, c.y, u.ux(), u.uy()) <= std::int64_t(c.radius + r.radius) * (c.radius + r.radius))
                        c.kind = CloudKind::Puddle;
                for (Cloud& c : clouds) {
                    if (c.kind != CloudKind::Steam) continue;
                    if (dist2(c.x, c.y, u.ux(), u.uy()) > std::int64_t(c.radius + r.radius) * (c.radius + r.radius)) continue;
                    for (Unit& o : units)
                        if (o.alive && !o.flying() && !o.is_structure() && dist2(o.ux(), o.uy(), c.x, c.y) <= std::int64_t(c.radius) * c.radius) {
                            const bool wb = o.kind == UnitKind::Champion && champions()[std::size_t(o.champ)].element == Element::Water;
                            o.st.add(StatusKind::Wet, now_ms + (wb ? elements::kWetWaterbenderMs : elements::kWetMs), 0, u.id);
                        }
                    c.kind = CloudKind::Puddle;
                    c.until_ms = now_ms + elements::kPuddleMs;
                }
            } else {  // [U-188][U-189] freeze the water around me
                if (d.surf) u.surf_until = now_ms + dur_ms;  // [U-556] and ride
                freeze_water(u.ux(), u.uy(), std::int32_t(r.radius), dur_ms);
            }
            break;
        case SkillKind::Redirect:  // [U-185] open the window; incoming lightning goes where the cursor was
            u.st.add(StatusKind::Redirect, now_ms + dur_ms, 0, u.id);
            u.redirect_x = tx;
            u.redirect_y = ty;
            // [U-751] lightning: a miss costs only 1 s after the window; a catch sets the skill's own cooldown (effects.cpp)
            if (d.sub == SubElement::Lightning && d.charges == 0 && d.casts <= 1)
                u.ab[std::size_t(slot)].cd_end_ms = now_ms + dur_ms + elements::kRedirectMissCdMs;
            break;
        case SkillKind::Passive:
        case SkillKind::None: break;
    }
    // [U-602] more copies of what was just thrown: projectiles fan out (≈ 11° apart), blasts land around the first one.
    // [avl-b3] [U-719] E10 the first ones are the versions in the other elements (cones fan out too and hit at once)
    // Volley parts consume the conditional copies of a successful shot.
    // Each part supplies a first offset and cadence. Merge the schedules
    // in time order, changing cadence when a later part takes over.
    if (copies > 0 && !d.part_key && !u.cast.combo && u.kind == UnitKind::Champion && u.champ >= 0 &&
        (kind == SkillKind::Bolt || kind == SkillKind::Wave) && !fx.empty() && fx.back().owner == u.id && fx.back().def == &d) {
        const auto& parts = champions()[std::size_t(u.champ)].parts;
        std::size_t active = parts.size();
        std::int64_t next = 0;
        for (int shot = 0; shot < std::min(copies, 8); ++shot) {
            const auto previous = active;
            for (std::size_t i = 0; i < parts.size(); ++i) {
                const SkillDef& part = parts[i];
                if (part.part_from != 2 || part.part_key != std::uint8_t(slot) + 1 || part.kind == SkillKind::None) continue;
                if (previous != parts.size() && part.part_at_ms <= parts[previous].part_at_ms) continue;
                if (active == parts.size() || part.part_at_ms < next ||
                    (part.part_at_ms == next && active == previous)) active = i, next = part.part_at_ms;
            }
            if (active == parts.size()) break;
            part_casts_.push_back({.owner = u.id, .part = std::uint8_t(active), .slot = std::uint8_t(slot),
                                   .at_ms = now_ms + next, .x = ox + dir.x, .y = oy + dir.y, .from_x = ox, .from_y = oy});
            next += std::max(1, parts[active].tick_ms);
        }
        if (active != parts.size()) copies = 0;
    }
    const int extra = std::min(copies + versions - 1, 8);
    if (extra > 0 && !fx.empty() && fx.back().owner == u.id && fx.back().def == &d &&
        (kind == SkillKind::Bolt || kind == SkillKind::Wave || kind == SkillKind::Burst || (kind == SkillKind::Cone && versions > 1))) {
        const Effect first = fx.back();
        const std::int32_t sp = std::int32_t(isqrt(std::int64_t(first.vx) * first.vx + std::int64_t(first.vy) * first.vy));
        static constexpr SubElement kCycle[] = {SubElement::Fire, SubElement::Air, SubElement::Water, SubElement::Earth};  // the Avatar cycle
        const Element be = base_element(first.sub);
        const int own = be == Element::Fire ? 0 : be == Element::Air ? 1 : be == Element::Water ? 2 : be == Element::Earth ? 3 : -1;  // (none: Fire first)
        for (int k = 1; k <= extra; ++k) {
            Effect c = first;
            if (kind == SkillKind::Burst) {
                const Dir at = kDirs[std::size_t(k * 64 / extra + 8) & 63];
                c.x = first.x + std::int32_t(std::int64_t(at.x) * first.radius / kOne * kSub), c.y = first.y + std::int32_t(std::int64_t(at.y) * first.radius / kOne * kSub);
            } else {
                const Dir t = kDirs[std::size_t((k + 1) / 2 * (k % 2 ? 2 : -2) + 64) & 63];
                c.dir = Dir{std::int32_t((std::int64_t(first.dir.x) * t.x - std::int64_t(first.dir.y) * t.y) / kOne),
                            std::int32_t((std::int64_t(first.dir.x) * t.y + std::int64_t(first.dir.y) * t.x) / kOne)};
                c.vx = std::int32_t(std::int64_t(c.dir.x) * sp / kOne), c.vy = std::int32_t(std::int64_t(c.dir.y) * sp / kOne);
            }
            if (k < versions) {  // a version in the next element of the cycle, with that element's effect
                c.sub = kCycle[std::size_t((own + k + 4) % 4)], c.flow = flow_of(c.sub), c.physical = false;
                const GroundFx* f = elem_fx(c.sub);
                c.damage = c.damage * f->dmg_pct / (ground_fx ? ground_fx->dmg_pct : 100);
                if (d.cc == StatusKind::Count) c.cc = f->cc, c.cc_ms = f->ms, c.cc_val = f->val;
                if (d.knock + d.knock_rank * rk == 0) c.knock = f->knock;
            }
            Effect& s = spawn_fx(c);
            if (kind == SkillKind::Cone) effect_hits(s);
        }
    }
    lol_after_cast(u, d, from_x, from_y);  // [U-614] a team teleport follows me
    // [U-603] marked ground: where it lands (point skills) or where I stand
    if (d.ground_mark && d.ground_ms > 0) {
        const bool at_point = lands_at_point(d);
        leave_ground_mark(u, d, at_point ? px : u.ux(), at_point ? py : u.uy(), d.ground_radius ? d.ground_radius : r.radius > 0 ? std::int32_t(r.radius) : 150,
                          u.ab[std::size_t(slot)].rank, std::int32_t(r.dur_pct));
    }
}

}  // namespace em
