// [U-407] Travel companions (replace the recall; the old channel stays behind MatchConfig::classic_recall).
// The chosen animal leaves the own fountain at kCompanionSpeed, runs to the champion (following them), then carries
// them home at the same speed; the rider cannot act but can be hit and killed.
// [U-491] While it comes the champion moves and acts freely; calling again CANCELS it. Every call starts a 3 min
// cooldown (cancelled or not). [U-495] After death it fetches the BODY (+50 % speed, no cooldown); home = respawn.
#include <algorithm>
#include <format>

#include "game/world.hpp"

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
    u.companion_ready_ms = now_ms + 180'000;  // [U-491] 3 min from the call
    add_feed(std::format("{} calls the {}", u.name, kCompanionNames[std::size_t(u.companion)]));
}

void World::step_companions() {
    for (Companion& c : companions) {
        const std::int64_t step = std::max<std::int64_t>(1, kCompanionSpeed * (c.revive ? 3 : 2) / 2 / std::int64_t(cfg.tick_hz));  // [U-495] +50 %
        Unit* u = find(c.owner);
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
    for (int i = 0; i < d.summon; ++i) {
        if (d.ward && allows(Mech::Wards)) {  // [U-614] wards: still, hidden, they see (dota.cpp)
            place_ward(u, x + 50 * i, y, d.radius, d.true_sight, ms);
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
            m.champ = u.champ, m.body = u.body, m.name = u.name, m.level = u.level;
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
        place_on_walkable(m);
        units_pending_.push_back(std::move(m));
    }
}

// a summon: vanishes with its time or its master; attacks what the master attacks, else the nearest enemy near the master
void World::step_summon(Unit& s) {
    const Unit* m = find(s.master);
    if (!m || !m->alive || now_ms >= s.expire_ms) {
        s.alive = false, s.hp = 0, s.respawn_ms = now_ms;  // (gone at once, no reward)
        return;
    }
    if (s.ward) return void(s.order = {});  // [U-614] a ward only stands and sees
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

}  // namespace em
