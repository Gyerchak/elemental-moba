// [U-407] Travel companions (replace the recall; the old channel stays behind MatchConfig::classic_recall).
// The chosen animal leaves the own fountain at kCompanionSpeed, runs to the champion (following them), then carries
// them home at the same speed; the rider cannot act but can be hit and killed.
// [U-491] While it comes the champion moves and acts freely; calling again CANCELS it. Every call starts a 3 min
// cooldown (cancelled or not). [U-495] After death it fetches the BODY (+50 % speed, no cooldown); home = respawn.
#include <algorithm>
#include <format>

#include "game/world.hpp"
#include "game/loadout/ward_runes.hpp"

namespace em {

void World::call_companion(Unit& u) {
    if (u.kind != UnitKind::Champion || !u.alive) return;
    for (Companion& c : companions)
        if (c.owner == u.id && !c.revive) {
            if (c.carrying) return refuse(u, "you are already riding home");
            c.owner = 0;  // [U-491] cancelled (the cooldown keeps running)
            add_feed(std::format("{} sends the {} back", u.name, kCompanionNames[std::size_t(u.companion)]));
            std::erase_if(companions, [](const Companion& k) { return k.owner == 0; });
            return;
        }
    if (in_base(u)) return refuse(u, "you are already at home");
    if (now_ms < u.companion_ready_ms) return refuse(u, std::format("companion ready in {} s", (u.companion_ready_ms - now_ms + 999) / 1000));
    const auto [fx_, fy_] = fountain(u.team);
    companions.push_back({u.id, u.companion, fx_, fy_, false});
    obj_recall_used(u);  // [U-689] [sec-epic] (an empowered recall: the companion runs twice as fast)
    u.companion_ready_ms = now_ms + 180'000;  // [U-491] 3 min from the call
    add_feed(std::format("{} calls the {}", u.name, kCompanionNames[std::size_t(u.companion)]));
}

void World::step_companions() {
    for (Companion& c : companions) {
        Unit* u = find(c.owner);
        const std::int64_t fast = u && !c.revive ? 100 * 100 / std::max(10, obj_recall_pct(*u)) : 100;  // [U-689] [sec-epic] an empowered recall
        const std::int64_t step = std::max<std::int64_t>(1, kCompanionSpeed * (c.revive ? 3 : 2) / 2 * fast / 100 / std::int64_t(cfg.tick_hz));  // [U-495] +50 %
        if (!u || (!u->alive && !c.revive)) {  // the rider died: the companion goes home (removed)
            if (u) u->riding = false;
            c.owner = 0;
            continue;
        }
        if (c.carrying) u->riding = true;  // [U-491] only on its back; while it comes the champion is free
        std::int32_t tx = u->ux(), ty = u->uy();
        if (c.carrying) std::tie(tx, ty) = fountain(u->team);
        const std::int64_t d = isqrt(dist2(c.x, c.y, tx, ty));
        if (d <= step) {
            c.x = tx, c.y = ty;
            if (!c.carrying) {  // arrived: the champion climbs on
                c.carrying = true;
                u->riding = true;
                u->order = {};
                u->path.clear();
                u->casting = false;
                u->channel_end_ms = 0;
                u->windup_end_ms = 0;
                u->st.remove(StatusKind::Channel);
                for (Effect& f : fx)  // [U-383] a dash in progress ends: the companion carries now
                    if (f.owner == u->id && f.dash) f.dead = true;
            } else {  // home
                u->riding = false;
                u->x = tx * kSub, u->y = ty * kSub;
                if (c.revive) respawn(*u);  // [U-495] the body is home: back to life at the fountain
                else place_on_walkable(*u);
                c.owner = 0;
            }
            continue;
        }
        c.x += std::int32_t((tx - c.x) * step / d);
        c.y += std::int32_t((ty - c.y) * step / d);
        if (c.carrying) u->x = c.x * kSub, u->y = c.y * kSub, u->moving = true;
    }
    std::erase_if(companions, [](const Companion& c) { return c.owner == 0; });
}

}  // namespace em

namespace em {

// [U-614] summons: own minions (spirits, animals) or clones of the caster, beside the point, made after the units step
void World::summon(Unit& u, const SkillDef& d, std::int32_t x, std::int32_t y, std::int32_t ms) {
    if (d.summon_ai == 2) trap_limit(u, d);  // [sec-vision] [U-688] a trap skill at its limit: the oldest goes
    for (int i = 0; i < d.summon; ++i) {
        if (d.ward && allows(Mech::Wards)) {  // [U-614] wards: still, hidden, they see ([sec-vision] stealth.cpp: a watcher, or a sentry with true sight)
            place_ward(u, x + 50 * i, y, d.true_sight > 0 ? WardId::Sentry : WardId::Watcher, d.radius, d.true_sight, ms);
            continue;
        }
        Unit m;
        m.kind = UnitKind::Minion;
        m.team = u.team;
        m.mtype = MinionType::Melee;
        m.master = u.id, m.expire_ms = now_ms + ms, m.clone = d.clone;
        const Dir off = kDirs[std::size_t((i * 64 / std::max<int>(1, d.summon) + 8) & 63)];
        m.x = std::clamp(x + off.x * 60 / kOne, 0, kMapUnits - 1) * kSub, m.y = std::clamp(y + off.y * 60 / kOne, 0, kMapUnits - 1) * kSub;
        m.face = u.face;
        if (d.clone) {  // a copy: my picture, name, level, range
            m.champ = u.champ, m.body = u.body, m.name = u.name, m.level = u.level, m.collision_pct = u.collision_pct;  // ([U-761])
            m.attack_range = u.attack_range, m.as100 = u.as100, m.stats.range = u.stats.range;
        } else {
            m.body = &kMinionBody;
            m.name = d.summon_look > 0 && d.summon_look < std::size(kMobNameList) ? kMobNameList[d.summon_look] : "Spirit";
            m.attack_range = 40, m.as100 = 100, m.stats.range = Range::Melee;
        }
        m.stats.health.base = d.summon_hp > 0 ? d.summon_hp * 100 : std::int32_t(std::int64_t(u.stats.health.total()) * d.summon_pct / 100);
        m.stats.attack.base = d.summon_atk > 0 ? d.summon_atk * 100 : std::int32_t(std::int64_t(u.stats.attack.total()) * d.summon_pct / 100);
        m.stats.defence.base = u.stats.defence.total() * d.summon_pct / 100;
        m.stats.move_speed.base = std::max<std::int32_t>(32'500, std::int32_t(u.stats.move_speed.total()));
        m.stats.turn_rate.base = 900;
        m.hp = m.stats.health.total();
        m.sight = 800, m.bounty = 0;
        m.summon_def = &d;  // [fin-kits] how it acts (summon_ai)
        if (d.clone && allows(Mech::UnitControl) && u.kind == UnitKind::Champion) {
            // A double is still a summon for rewards, stats and expiry. Its casts own
            // their cooldown and resource state. Never copy a summon-producing spell.
            m.stats.resource = u.stats.resource;
            m.stats.elemental_power = u.stats.elemental_power;
            m.stats.ability_power = u.stats.ability_power;
            m.res = u.res, m.res_max = u.res_max, m.water = u.water, m.water_max = u.water_max;
            m.q_pick = u.q_pick, m.f_pick = u.f_pick, m.g_pick = u.g_pick;
            for (std::size_t sl = 0; sl < m.skill.size(); ++sl) {
                const auto* skill = u.skill[sl];
                if (!skill || skill == &d || skill->summon || skill->clone || skill->kind == SkillKind::Passive) continue;
                m.skill[sl] = skill;
                m.ab[sl].rank = u.ab[sl].rank;
            }
        }
        if (d.summon_ai <= 1 && d.summon_reach > 150) m.attack_range = d.summon_reach, m.stats.range = Range::Ranged;  // a shooter ([avl-b3] a follower too)
        if (d.summon_ai == 2 && d.trap_arm_ms > 0) m.arm_until = now_ms + d.trap_arm_ms;     // [sec-vision] seen while it arms
        else if (d.summon_ai == 2) m.st.add(StatusKind::Invisible, m.expire_ms, 0, u.id);  // a hidden trap
        if (d.summon_ai == 2 && d.trap_hits) m.stats.health.base = d.trap_hits * 100;      // [sec-vision] killed by champions' autoattacks
        place_toward(m, u.ux(), u.uy());  // [final-sim]
        m.home_x = m.x, m.home_y = m.y;
        units_pending_.push_back(std::move(m));
    }
}

// [avl-b3] [U-719] E6 a passive's summons (a companion, e.g. Roku's dragon): by my side while I live; when the last one falls (or its
// summon_ms ends) they come back after the passive's cd_ms. pet_back_ms: −1 they are out, 0 at once, else then
void World::step_pets(Unit& u) {
    const SkillDef* p = u.skill[std::size_t(Slot::P)];
    if (!p || p->kind != SkillKind::Passive || p->summon == 0 || u.kind != UnitKind::Champion) return;
    if (!u.alive) return void(u.pet_back_ms = 0);  // (they went with me; after the respawn at once)
    const auto mine = [&](const Unit& m) { return m.alive && m.master == u.id && m.summon_def == p; };
    if (std::ranges::any_of(units, mine) || std::ranges::any_of(units_pending_, mine)) return void(u.pet_back_ms = -1);
    if (u.pet_back_ms < 0) u.pet_back_ms = now_ms + p->cd_ms;  // the last one fell just now
    if (now_ms < u.pet_back_ms || u.st.has(StatusKind::Break)) return;
    summon(u, *p, u.ux(), u.uy(), p->summon_ms > 0 ? p->summon_ms : 3'600'000);
    u.pet_back_ms = -1;
}

// a summon: vanishes with its time or its master; attacks what the master attacks, else the nearest enemy near the master
void World::step_summon(Unit& s) {
    Unit* m = find(s.master);
    // ([sec-vision] [U-688] wards and League-like traps stay when their master dies)
    if (!m || (!m->alive && !s.ward && !(s.summon_def && s.summon_def->trap_hits)) || now_ms >= s.expire_ms) {
        if (m && s.alive && s.ward && now_ms>=s.expire_ms && m->loadout.league.era==2)
            ward_runes::expired(*this,*m,s);
        s.alive = false, s.hp = 0, s.respawn_ms = now_ms;  // (gone at once, no reward)
        return;
    }
    if (s.ward || s.spirit_body) return void(s.order = {});  // [U-614] a ward only stands and sees ([avl-b2] E1 a left body only sits)
    if (s.controlled_until > now_ms && s.mobile_summon()) return;
    if (s.summon_def && s.summon_def->summon_ai) return step_summon_ai(s, *m, *s.summon_def);  // [fin-kits]
    constexpr std::int64_t kLeash = 900;
    if (now_ms >= s.next_scan_ms) {
        s.next_scan_ms = now_ms + 250;
        const Unit* t = m->order.kind == OrderKind::Attack ? find(m->order.target) : nullptr;
        if (!t || !t->alive || t->team == s.team || !targetable(*t)) {
            t = nullptr;
            std::int64_t best = 500LL * 500;
            for (const Unit& o : units)
                if (o.alive && o.team != s.team && o.team != Team::Neutral && targetable(o) && vulnerable(o) && visible_to(s.team, o) &&
                    dist2(o.ux(), o.uy(), m->ux(), m->uy()) <= kLeash * kLeash)
                    if (const std::int64_t dd = dist2(o.ux(), o.uy(), s.ux(), s.uy()); dd < best) best = dd, t = &o;
        }
        s.order = t ? Order{OrderKind::Attack, t->id} : Order{};
    }
    if (s.order.kind == OrderKind::Attack) {
        const Unit* t = find(s.order.target);
        if (t && dist2(t->ux(), t->uy(), m->ux(), m->uy()) <= kLeash * kLeash) return;  // (the units step attacks it)
        s.order = {};
    }
    if (dist2(s.ux(), s.uy(), m->ux(), m->uy()) > 160LL * 160) move_towards(s, m->x, m->y, move_speed_sub(s));  // follow
}

// [fin-kits] [U-614] summons that do not follow me (SkillDef summon_ai): 1 guards its spot (Azir-like soldiers, turrets), 2 a hidden trap
// that rushes the first enemy close and bursts (Maokai-like saplings), 3 a striker that slams a line now and then (Illaoi-like tentacles)
namespace {
// the burst / slam a summon makes: its master's, with the summoning skill's damage (at the cast) and crowd control
Effect summon_blow(const World& w, const Unit& s, const Unit& m, const SkillDef& d) {
    Effect b;
    b.kind = FxKind::Burst, b.team = s.team, b.owner = m.id, b.def = &d, b.sub = w.skill_sub(m, d), b.flow = flow_of(b.sub);
    b.x = s.x, b.y = s.y, b.radius = std::max<std::int32_t>(60, d.radius), b.damage = s.summon_hit, b.physical = b.sub == SubElement::Physical;
    b.cc = d.cc, b.cc_ms = d.cc_ms, b.cc_val = status_value(d.cc, d.cc_val, d.cc_groups), b.src = m.stats;
    b.arm_ms = w.now_ms, b.end_ms = w.now_ms + 300;
    return b;
}
}  // namespace

void World::step_summon_ai(Unit& s, const Unit& m, const SkillDef& d) {
    auto foe = [&](const Unit& o) { return o.alive && o.team != s.team && o.team != Team::Neutral && !o.is_structure() && targetable(o) && visible_to(s.team, o); };
    auto nearest = [&](std::int64_t reach) {  // champions first
        const Unit* best = nullptr;
        std::int64_t bd = 0;
        for (const Unit& o : units)
            if (foe(o) && vulnerable(o) && edge_gap(s, o) <= reach)
                if (const std::int64_t k = dist2(o.ux(), o.uy(), s.ux(), s.uy()) + (o.kind == UnitKind::Champion ? 0 : 4 * reach * reach); !best || k < bd) best = &o, bd = k;
        return best;
    };
    if (d.summon_ai == 1) {  // it guards its spot: what my master attacks within its reach, else the nearest enemy in it
        if (now_ms >= s.next_scan_ms) {
            s.next_scan_ms = now_ms + 250;
            const Unit* t = m.order.kind == OrderKind::Attack ? find(m.order.target) : nullptr;
            if (!t || !foe(*t) || edge_gap(s, *t) > s.attack_range) t = nearest(s.attack_range);
            s.order = t ? Order{OrderKind::Attack, t->id} : Order{};
        }
        if (const Unit* t = s.order.kind == OrderKind::Attack ? find(s.order.target) : nullptr; !t || !foe(*t) || edge_gap(s, *t) > s.attack_range)
            s.order = {};
        if (s.order.kind != OrderKind::Attack && !s.pulled && dist2(s.ux(), s.uy(), s.home_x / kSub, s.home_y / kSub) > 24LL * 24)
            move_towards(s, s.home_x, s.home_y, move_speed_sub(s));  // (back to its spot)
        return;
    }
    s.order = {};
    if (d.summon_ai == 2) {  // a trap: an enemy within reach makes it rush there; it bursts on touching it (or after 1.5 s)
        if (s.arm_until > now_ms || s.disabled_until > now_ms) return;  // [sec-vision] still arming, or disabled
        const Unit* t = s.summon_on ? find(s.summon_on) : nullptr;
        if (!t || !foe(*t)) {
            t = nearest(d.summon_reach > 0 ? d.summon_reach : 300);
            if (!t) return;
            s.summon_on = t->id, s.summon_next_ms = now_ms + 1'500;
            s.st.remove(StatusKind::Invisible);  // (seen as it rushes)
        }
        if (edge_gap(s, *t) <= 30 || now_ms >= s.summon_next_ms) {
            spawn_fx(summon_blow(*this, s, m, d));
            s.alive = false, s.hp = 0, s.respawn_ms = now_ms;  // (spent)
            return;
        }
        move_towards(s, t->x, t->y, move_speed_sub(s) * 2);
        return;
    }
    if (d.summon_ai == 3 && now_ms >= s.summon_next_ms) {  // a striker: a line slam toward the nearest enemy in reach, after a warning
        const std::int64_t reach = d.summon_reach > 0 ? d.summon_reach : 600;
        const Unit* t = nearest(reach);
        if (!t) return void(s.summon_next_ms = now_ms + 250);
        s.summon_next_ms = now_ms + std::max(500, d.summon_every_ms > 0 ? d.summon_every_ms : 3'000);
        Effect b = summon_blow(*this, s, m, d);
        b.dir = s.face = dir_of(std::int64_t(t->x) - s.x, std::int64_t(t->y) - s.y);
        b.geo = std::uint8_t(Geo::Rect), b.radius = std::int32_t(reach / 2), b.width = std::max(60, d.width);  // (2 × radius long, width wide)
        b.x = s.x + std::int32_t(b.dir.x * reach / 2 / kOne) * kSub, b.y = s.y + std::int32_t(b.dir.y * reach / 2 / kOne) * kSub;
        b.arm_ms = now_ms + 600, b.end_ms = b.arm_ms + 300;
        spawn_fx(b);
    }
}

// [fin-kits] my standing summons (summon_ai 1) fly to the point side by side, each as the skill (a pierce bolt), hitting on the way
void World::summons_move(Unit& u, const Effect& proto, std::int32_t x, std::int32_t y, std::int64_t speed) {
    const std::int32_t sp = std::int32_t(std::max<std::int64_t>(600, speed));
    int i = 0;
    for (Unit& s : units) {
        if (!s.alive || s.master != u.id || !s.summon_def || s.summon_def->summon_ai != 1) continue;
        const Dir off = kDirs[std::size_t((i * 21) & 63)];
        const std::int32_t gx = std::clamp(x + (i ? off.x * 80 / kOne : 0), 0, kMapUnits - 1), gy = std::clamp(y + (i ? off.y * 80 / kOne : 0), 0, kMapUnits - 1);
        ++i;
        if (const std::int64_t d = isqrt(dist2(gx, gy, s.ux(), s.uy())); d > 40) {
            Effect b = proto;
            b.kind = FxKind::Bolt, b.pierce = true, b.x = s.x, b.y = s.y;
            b.dir = dir_of(std::int64_t(gx) - s.ux(), std::int64_t(gy) - s.uy());
            b.vx = b.dir.x * (sp * kSub / std::int32_t(cfg.tick_hz)) / kOne, b.vy = b.dir.y * (sp * kSub / std::int32_t(cfg.tick_hz)) / kOne;
            b.radius = std::max(16, proto.width / 2), b.travel_left = std::int32_t(d * kSub), b.end_ms = now_ms + 5'000;
            spawn_fx(b);
            start_pull(s, gx * kSub, gy * kSub, sp);
        }
        s.home_x = gx * kSub, s.home_y = gy * kSub, s.order = {};
    }
}

}  // namespace em
