// [U-407] Travel companions (replace the recall; the old channel stays behind MatchConfig::classic_recall).
// The chosen animal leaves the own fountain at kCompanionSpeed, runs to the champion (following them), then carries
// them home at the same speed; the rider cannot act but can be hit and killed.
// [U-491] While it comes the champion moves and acts freely; calling again CANCELS it. Every call starts a 3 min
// cooldown (cancelled or not). [U-495] After death it fetches the BODY (+50 % speed, no cooldown); home = respawn.
#include <algorithm>
#include <format>

#include "game/world.hpp"
#include "game/mechanics/world_innates.hpp"
#include "game/mobs/monsters.hpp"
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

const Unit* World::directed_decoy(const Unit& caster, const SkillDef& d) const {
    if (!d.decoy_arm_ms || !caster.alive) return nullptr;
    for (const auto& image : units)
        if (image.alive && image.master == caster.id && image.summon_def == &d && image.expire_ms > now_ms)
            return &image;
    return nullptr;
}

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
        if (d.clone && !d.decoy_arm_ms && allows(Mech::UnitControl) && u.kind == UnitKind::Champion) {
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
        if (d.clone && d.decoy_arm_ms) {
            // The point is the destination. A decoy starts on the caster, has no attacks
            // and cannot block projectiles until its short protection window ends.
            m.x = u.x;
            m.y = u.y;
            m.hp = std::min(u.hp, m.stats.health.total());
            m.auto_attack = false;
            m.stats.attack = {};
            m.ghost_until = m.controlled_until = m.expire_ms;
            m.untargetable_until = now_ms + d.decoy_arm_ms;
            if (d.self_cc == StatusKind::Invisible) m.st.add(StatusKind::Invisible, now_ms + d.self_cc_ms, 0, u.id);
            const auto key = slot_of(u, &d);
            const int rank = key < u.ab.size() ? std::max(1, int(u.ab[key].rank)) : 1;
            m.st.add(StatusKind::Haste, now_ms + d.dur_ms, lol_buff(&u, d.cc_val + (rank - 1) * d.cc_val_rank), u.id);
            m.order = {OrderKind::Move, 0, std::clamp(x, 0, kMapUnits - 1), std::clamp(y, 0, kMapUnits - 1)};
            path_to(m, m.order.x, m.order.y);
        } else place_toward(m, u.ux(), u.uy());  // [final-sim]
        m.home_x = m.x, m.home_y = m.y;
        units_pending_.push_back(std::move(m));
    }
}

// [avl-b3] [U-719] E6 a passive's summons (a companion, e.g. Roku's dragon): by my side while I live; when the last one falls (or its
// summon_ms ends) they come back after the passive's cd_ms. pet_back_ms: −1 they are out, 0 at once, else then
void World::step_pets(Unit& u) {
    const SkillDef* p = u.skill[std::size_t(Slot::P)];
    if (!p || p->kind != SkillKind::Passive || p->summon == 0 || u.kind != UnitKind::Champion) return;
    if (p->proc == 4 && p->clone) return;  // A low-health double only spawns on its trigger.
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
    b.x = s.x, b.y = s.y, b.radius = std::max<std::int32_t>(60, d.radius), b.damage = s.summon_hit, b.physical = b.sub == SubElement::Physical && !(league_combat() && d.arcane);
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

// Passive world interactions. Only units_pending_ grows when adding new actors.
// The existing spawn pass assigns IDs once all live Unit references are gone.
namespace em {
namespace {

bool in_reach(const Unit& a, const Unit& b, int range) {
    return dist2(a.ux(), a.uy(), b.ux(), b.uy()) <= std::int64_t(range) * range;
}

bool can_interact(const World& w, const Unit& u) {
    return u.alive && u.kind == UnitKind::Champion && !u.master && !u.casting && !u.riding && !u.ride_on && !u.carried_by &&
           !u.pulled && !u.attached_to && u.vanish_until <= w.now_ms && u.project_until <= w.now_ms &&
           u.st.can_cast() && !u.st.has(StatusKind::Break) && !u.st.has(StatusKind::Swimming) &&
           u.skill[0] && !w.skill_block_reason(u, *u.skill[0]);
}

bool same_grove(const Unit& a, const Unit& b) {
    if (a.id == b.id) return true;
    if (a.camp_group >= 0) return a.camp_group == b.camp_group;
    return a.camp >= 0 && a.camp == b.camp;
}

Unit world_summon(const Unit& owner, int x, int y, std::int64_t expiry) {
    Unit s;
    s.world_object = owner.innate();
    s.master = owner.id;
    s.team = owner.team;
    s.x = s.home_x = x;
    s.y = s.home_y = y;
    s.expire_ms = expiry;
    s.auto_attack = false;
    s.body = &kMinionBody;
    s.hp = s.stats.health.base = 100;
    s.bounty = s.sight = 0;
    s.collide = 0;
    return s;
}

}  // namespace

bool World::sun_disc_site(const Unit& owner, const Unit& ruin) const {
    if (owner.innate() != Innate::SunDisc || ruin.kind != UnitKind::Turret || ruin.alive ||
        ruin.team == Team::Neutral || !world_innates::disc_tier(ruin.team == owner.team, ruin.tier)) return false;
    const auto occupied = [&](const Unit& s) {
        return s.alive && s.world_object == Innate::SunDisc && s.home_x == ruin.x && s.home_y == ruin.y;
    };
    return !std::ranges::any_of(units, occupied) && !std::ranges::any_of(units_pending_, occupied);
}

bool World::world_innate_command(Unit& u, const Cmd& c) {
    const auto passive = u.innate();
    if (passive == Innate::Grove && u.channel_end_ms && u.order.kind == OrderKind::Attack) {
        if (c.kind == CmdKind::Attack && c.target == u.order.target) return true;
        return world_innates::grove_locked(u.channel_end_ms - now_ms);
    }
    const bool disguise = u.skill[0] && u.skill[0]->disguise_ms && allows(Mech::Disguise);
    if (!disguise && passive != Innate::SunDisc && passive != Innate::Effigy) return false;
    const bool move = passive == Innate::SunDisc && c.kind == CmdKind::Move && (c.item <= 0 || c.item == kMoveAfterSwing);
    const bool trinket = passive == Innate::Effigy && c.kind == CmdKind::UseItem && c.slot == kSpecialSlot;
    if (!move && !trinket && !(c.kind == CmdKind::Cast && c.slot == std::uint8_t(Slot::P))) return false;
    const auto fail = [&](const char* reason) {
        if (!move) refuse(u, reason);
        return !move;  // a move near an unavailable site remains a move
    };
    const SkillDef& d = *u.skill[0];
    if (u.channel_end_ms || !can_interact(*this, u)) return fail("Cannot use this passive now.");
    if (u.ab[0].last_cast_ms == now_ms || (!u.no_cooldowns && u.ab[0].cd_end_ms > now_ms)) return fail("Passive on cooldown.");
    const int x = std::clamp(c.x, 0, kMapUnits - 1), y = std::clamp(c.y, 0, kMapUnits - 1);
    if (disguise) {
        const Unit* ally = find(c.target);
        if (!ally || ally->team != u.team || ally->kind != UnitKind::Champion || ally->master ||
            !ally->alive || ally->champ < 0 || !in_reach(u, *ally, d.range))
            return fail("Select a nearby allied champion or yourself.");
        u.look_all = false;
        u.look_champ = ally == &u ? -1 : ally->champ;
        u.look_until = ally == &u ? 0 : now_ms + d.disguise_ms;
        u.extra_cue_ms[0] = now_ms;
    } else if (passive == Innate::SunDisc) {
        const Unit* site = nullptr;
        for (const Unit& ruin : units)
            if (sun_disc_site(u, ruin) && dist2(x, y, ruin.ux(), ruin.uy()) <= 120LL * 120) {
                site = &ruin;
                break;
            }
        if (!site || !in_reach(u, *site, d.range)) return fail("Choose nearby unoccupied turret ruins outside the enemy base.");
        Unit s = world_summon(u, site->x, site->y, now_ms + d.dur_ms);
        s.name = "Sun Disc";
        s.body = &kTowerBody;
        s.mtype = MinionType::Siege;
        s.stats.range = Range::Ranged;
        s.hp = s.stats.health.base = world_innates::by_level(100'000, 250'000, u.level);
        s.stats.attack.base = world_innates::by_level(13'000, 23'000, u.level) + u.stats.ability_power / 4;
        s.stats.defence.base = s.stats.elemental_defence.base = 6'000;
        s.stats.turn_rate.base = 900;
        s.as100 = 83;
        s.attack_range = 750;
        s.sight = 1'350;
        units_pending_.push_back(std::move(s));
    } else {
        const auto dist = isqrt(dist2(x, y, u.ux(), u.uy()));
        const auto place = [&](int start, int end) {
            return !dist || dist <= d.range ? end : start + int(std::int64_t(end - start) * d.range / dist);
        };
        Unit s = world_summon(u, place(u.ux(), x) * kSub, place(u.uy(), y) * kSub, now_ms + d.dur_ms);
        s.name = u.name;
        s.ward = s.clone = true;
        s.champ = u.champ;
        s.level = u.level;
        s.body = u.body;
        s.face = u.face;
        s.sight = d.radius;
        s.ward_born = now_ms;
        place_toward(s, u.ux(), u.uy());
        s.home_x = s.x, s.home_y = s.y;
        units_pending_.push_back(std::move(s));
        u.effigy_pose = false;
        u.effigy_idle_ms = now_ms;
        u.last_item_ms = now_ms;
    }
    u.ab[0].last_cast_ms = now_ms;
    u.ab[0].cd_end_ms = now_ms + (u.no_cooldowns ? 0 : d.cd_ms);
    reveal(u, 0);
    return true;
}

void World::step_effigy_pose(Unit& u) {
    if (!can_interact(*this, u) || u.moving || u.x != u.prev_x || u.y != u.prev_y || u.channel_end_ms || u.windup_end_ms || u.emote != 255 ||
        u.order.kind != OrderKind::None) u.effigy_idle_ms = now_ms;
    const auto last = std::max({u.effigy_idle_ms, u.last_move_ms, u.last_hurt_ms, u.last_auto_ms, u.last_cc_ms,
                                u.last_item_ms, u.last_heal_ms, last_event_ms(u, Quiet::Casting)});
    u.effigy_pose = now_ms - last >= 2'000;
}

bool World::grove_protects(const Unit* src, const Unit& target) const {
    if (!src || target.kind != UnitKind::Monster || target.team != Team::Neutral) return false;
    if (src->master) src = find(src->master);
    return src && src->innate() == Innate::Grove &&
           (target.mob < 0 || std::size_t(target.mob) >= kMonsters.size() || kMonsters[std::size_t(target.mob)].size != MonsterSize::Epic);
}

void World::tend_grove(Unit& u, Unit& target, bool finishing) {
    using namespace world_innates;
    u.windup_end_ms = 0;
    if (!can_interact(*this, u) || !targetable(target) || !grove_protects(&u, target) || !visible_to(u.team, target))
        return end_target_order(u);
    const int reach = u.skill[0]->range;
    if (!in_reach(u, target, reach)) {
        if (!finishing) chase(u, target, reach - 16);
        return;
    }
    u.path.clear();
    if (target.grove_owner) {
        end_target_order(u);
        if (finishing || target.grove_owner != u.id) return refuse(u, "This camp already has a grove.");
        if (target.grove_ready_ms > now_ms)
            return refuse(u, std::format("Grove ready in {} s.", (target.grove_ready_ms - now_ms + 999) / 1'000));
        return release_grove(u, target);
    }
    const int hp = grove_hp(u.level), mana = grove_mana(u.level);
    if (!can_plant(u.level, u.hp, u.res)) {
        end_target_order(u);
        return refuse(u, "Not enough health or mana to plant a grove.");
    }
    if (!finishing) {
        u.channel_end_ms = now_ms + u.skill[0]->cast_ms;
        u.channel_interrupt = kIntHardCC | kIntMove;
        u.st.add(StatusKind::Channel, u.channel_end_ms, 0, u.id);
        return;
    }
    u.hp -= hp;
    u.res -= mana;
    const auto ready = now_ms + by_level(40'000, 1'000, u.level);
    for (Unit& m : units)
        if (m.alive && same_grove(m, target) && grove_protects(&u, m)) {
            m.grove_owner = u.id;
            m.grove_ready_ms = ready;
        }
}

void World::release_grove(Unit& u, const Unit& target) {
    // Let the regular kill path split camp rewards and schedule the group respawn.
    for (Unit& m : units)
        if (m.alive && m.grove_owner == u.id && same_grove(m, target) && grove_protects(&u, m))
            on_kill(&u, m);
}

void World::world_innate_death(Unit& dead) {
    dead.grove_owner = 0;
    dead.grove_ready_ms = 0;
    if (dead.kind == UnitKind::Monster) {
        for (Unit& owner : units)
            if (owner.channel_end_ms && owner.innate() == Innate::Grove && owner.order.kind == OrderKind::Attack && owner.order.target == dead.id)
                interrupt(owner, kIntMove);
        return;
    }
    if (dead.kind != UnitKind::Champion || dead.master) return;
    dead.effigy_pose = false;
    for (const Unit& owner : units) {
        if (owner.kind != UnitKind::Champion || owner.master || !owner.alive || owner.innate() != Innate::IceThrall ||
            owner.st.has(StatusKind::Break) || !hostile(owner, dead) || !in_reach(owner, dead, owner.skill[0]->range)) continue;
        Unit s = world_summon(owner, dead.x, dead.y, now_ms + owner.skill[0]->dur_ms);
        s.name = "Ice Spirit";
        s.untargetable_until = s.expire_ms + 1'000;
        s.summon_hit = world_innates::shatter(owner.level, owner.stats.ability_power);
        units_pending_.push_back(std::move(s));
    }
}

void World::step_world_object(Unit& s) {
    Unit* owner = find(s.master);
    const auto vanish = [&] { s.alive = false, s.hp = 0, s.respawn_ms = now_ms; };
    if (!owner || owner->team != s.team || owner->innate() != s.world_object) return vanish();
    s.st.expire(now_ms);
    if (s.world_object == Innate::SunDisc) {
        if (now_ms >= s.expire_ms) return vanish();
        const bool linked = owner->alive && in_reach(s, *owner, owner->skill[0]->tether_radius);
        s.stats.defence.base = s.stats.elemental_defence.base = linked ? 6'000 : 0;
        s.x = s.home_x, s.y = s.home_y;
        step_turret(s);
        return;
    }
    if (s.world_object == Innate::Effigy) {
        if (now_ms >= s.expire_ms) return vanish();
        s.x = s.home_x, s.y = s.home_y;
        for (const Unit& foe : units)
            if (foe.alive && foe.kind == UnitKind::Champion && hostile(*owner, foe) && in_reach(s, foe, 400) && visible_to(s.team, foe)) {
                s.face = dir_of(foe.x - s.x, foe.y - s.y);
                s.expire_ms = std::min<std::int64_t>(s.expire_ms, now_ms + 800);
                break;
            }
        return;
    }

    if (now_ms >= s.expire_ms) {
        Effect e;
        e.kind = FxKind::Burst, e.team = s.team, e.owner = owner->id;
        e.x = s.x, e.y = s.y, e.src = owner->stats;
        e.def = owner->skill[0], e.radius = e.def->radius;
        e.damage = s.summon_hit, e.physical = false, e.sub = SubElement::Physical;
        e.arm_ms = now_ms, e.end_ms = now_ms + 300;
        spawn_fx(e);
        return vanish();
    }
    const SkillDef& skill = *owner->skill[0];
    const Unit* chase = nullptr;
    std::int64_t best = 0;
    const bool pulse = now_ms >= s.next_scan_ms;
    if (pulse) s.next_scan_ms = now_ms + 100;
    for (Unit& foe : units) {
        if (!targetable(foe) || !hostile(*owner, foe) || foe.still || foe.ward || foe.is_structure() || foe.kind == UnitKind::Inhibitor) continue;
        const auto d = dist2(s.ux(), s.uy(), foe.ux(), foe.uy());
        if (pulse && d <= std::int64_t(skill.radius) * skill.radius) apply_cc(owner->stats, owner->id, foe, StatusKind::Slow, 200, 25);
        if (d > std::int64_t(skill.range) * skill.range || !visible_to(s.team, foe)) continue;
        const auto score = d + (foe.kind == UnitKind::Champion ? 0 : std::int64_t(skill.range) * skill.range + 1);
        if (!chase || score < best) chase = &foe, best = score;
    }
    s.moving = false;
    if (!chase) return;
    const auto dx = std::int64_t(chase->x) - s.x, dy = std::int64_t(chase->y) - s.y;
    const auto dist = isqrt(dx * dx + dy * dy);
    if (!dist) return;
    const auto speed = world_innates::spirit_speed(now_ms - s.expire_ms + skill.dur_ms);
    const auto step = std::min<std::int64_t>(dist, per_tick(std::int64_t(speed) * kSub / 100, tick, cfg.tick_hz));
    s.face = dir_of(dx, dy);
    s.x += int(dx * step / dist), s.y += int(dy * step / dist);
    s.moving = true;
}

}  // namespace em
