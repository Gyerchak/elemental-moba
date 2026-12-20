// [sec-dota] [U-692][U-693] THE DOTA-LIKE MAP (each part behind its Mech of game_rules; every number a dota.* rule, match/dota_rules.hpp):
//   the Ancient Colossus (Roshan-like: a day pit and a night pit, growth per minute, slam, Roar of Retribution, drops by kill number:
//   the Spirit Cloak of Rebirth, Moon Cake, Lotus Shard, Lion Turtle Blessing, Nation Banner), Spirit Idols (Tormentor-like: a still
//   barrier that reflects damage and gives the Avatar Shard), Eyes of Wan Shi Tong (Watchers), Watchtower Camps (Outposts), Spirit Lotus
//   Ponds, the Nation Banner, Spirit Gates (= the map's spirit portals with the Dota-like channel and mana cost), camps on the minute
//   (stacking, pulling, growth, sleeping at night), Spirit Sight (scan), the Nation Shield (backdoor protection), night speed, the old
//   side shops, the old shrine numbers — and ONE teleport for every teleport of the game (D1).
// Map objects are still units (Unit::still: 4 an Eye, 5 a Watchtower Camp, 6 a Lotus Pond, 7 a Nation Banner) drawn by their name's
// model (net::kMobNames): no new packet. Interacting with one = CmdKind::Interact (walk there, channel).
#include <algorithm>
#include <format>
#include <limits>

#include "game/match/dota_rules.hpp"
#include "game/match/layout.hpp"
#include "game/mobs/monsters.hpp"
#include "game/world.hpp"

namespace em {

namespace {
using K = RuleKey;
std::int32_t R(K k) { return dota_rule(k); }
constexpr std::int64_t sq(std::int64_t v) { return v * v; }
std::pair<std::int32_t, std::int32_t> mid(CellPt c) { return {c.first * kCellUnits + kCellUnits / 2, c.second * kCellUnits + kCellUnits / 2}; }
constexpr std::uint8_t kEye = 4, kCamp = 5, kPond = 6, kBanner = 7;  // Unit::still of the map objects
constexpr std::int64_t kNever = std::numeric_limits<std::int64_t>::max() / 4;
const MonsterDef* mdef(const Unit& u) { return u.mob >= 0 ? &kMonsters[std::size_t(u.mob)] : nullptr; }
bool colossus(const Unit& u) { const MonsterDef* d = mdef(u); return d && d->dota == 1; }
bool idol(const Unit& u) { const MonsterDef* d = mdef(u); return d && d->dota == 2; }
// every spot of a list and its mirror
std::vector<CellPt> both(const std::vector<CellPt>& v) {
    std::vector<CellPt> out;
    for (const CellPt& c : v) out.push_back(c), out.push_back(mirror(c));
    return out;
}
// a still map object of the Dota-like section (like the shrines: a minion-kind unit that never walks, cannot be hit unless said)
Unit map_object(std::uint8_t still, const char* name, Team team, CellPt c) {
    Unit m;
    m.kind = UnitKind::Minion, m.team = team, m.still = still, m.name = name;
    const auto [x, y] = mid(c);
    m.x = m.home_x = x * kSub, m.y = m.home_y = y * kSub;
    m.body = &kMinionBody, m.stats.health.base = 100'000;
    m.hp = m.stats.health.total();
    m.untargetable_until = kNever;
    m.attack_range = 0, m.as100 = 0, m.sight = 0, m.bounty = 0, m.auto_attack = false;
    return m;
}
}  // namespace

// ---------------------------------------------------------------- D1: the one teleport
void World::start_teleport(Unit& u, std::int32_t x, std::int32_t y, std::int64_t ms, std::uint32_t interrupt_bits) {
    u.tp_x = x, u.tp_y = y;  // (−1: the fountain)
    u.order = {OrderKind::Recall};
    u.path.clear();
    u.channel_end_ms = now_ms + std::max<std::int64_t>(1, ms);
    u.channel_interrupt = interrupt_bits;
    u.st.add(StatusKind::Channel, u.channel_end_ms, 0, u.id);
}

void World::teleport_now(Unit& u, std::int32_t x, std::int32_t y) {
    u.x = std::clamp(x, 0, kMapUnits - 1) * kSub, u.y = std::clamp(y, 0, kMapUnits - 1) * kSub;
    place_on_walkable(u);
    u.order = {}, u.path.clear(), u.casting = false, u.channel_end_ms = 0;
}

// ---------------------------------------------------------------- the objects, made once
void World::dota_make_objects() {
    dota_made_ = true;
    const DotaSpots& sp = cur_map().dota;
    const auto add = [&](Unit m) {
        place_on_walkable(m);
        m.home_x = m.x, m.home_y = m.y;
        units_pending_.push_back(std::move(m));
    };
    if (allows(Mech::Watchers) && R(K::DotaWatchers))
        for (const CellPt& c : both(sp.watchers)) add(map_object(kEye, "Eye of Wan Shi Tong", Team::Neutral, c));
    if (allows(Mech::Outposts) && R(K::DotaOutposts))  // (each starts as the team's on whose side it stands)
        for (std::size_t i = 0; i < sp.outposts.size(); ++i)
            for (int side = 0; side < 2; ++side) {
                Unit m = map_object(kCamp, "Watchtower Camp", side == 0 ? Team::FireNation : Team::EarthNation, side == 0 ? sp.outposts[i] : mirror(sp.outposts[i]));
                m.sight = R(K::DotaOutpostTrueSight);  // [U-695] its sight and true sight came and went together (500 until 7.33, none since [F])
                add(std::move(m));
            }
    if (allows(Mech::LotusPools) && R(K::DotaLotusPools))
        for (const CellPt& c : both(sp.lotus_pools)) {
            Unit m = map_object(kPond, "Spirit Lotus Pond", Team::Neutral, c);
            m.res_max = std::max(1, R(K::DotaLotusMax)) * 100, m.still_ready = std::int64_t(R(K::DotaLotusEveryS)) * 1'000;
            add(std::move(m));
        }
    if (allows(Mech::Tormentors) && R(K::DotaTormentors))
        for (const CellPt& c : both(sp.tormentors)) {
            const auto [x, y] = mid(c);
            Unit m = make_monster("Spirit Idol", x * kSub, y * kSub);
            place_on_walkable(m);
            m.home_x = m.x, m.home_y = m.y;
            m.alive = false, m.respawn_ms = std::max<std::int64_t>(1, std::int64_t(R(K::DotaTormentorFirstS)) * 1'000);  // (step_match brings it)
            units_pending_.push_back(std::move(m));
        }
    if (allows(Mech::RoshanPits) && !sp.roshan_pits.empty()) {
        const auto [x, y] = mid(sp.roshan_pits[0]);
        Unit m = make_monster("Ancient Colossus", x * kSub, y * kSub);
        place_on_walkable(m);
        m.home_x = m.x, m.home_y = m.y;
        apply_monster_growth(m);
        m.hp = m.stats.health.total();
        units_pending_.push_back(std::move(m));
    }
}

// a Colossus / Idol (re)appears: its numbers now (apply_monster_growth, jungle.cpp)
void World::dota_monster_stats(Unit& m) {
    const MonsterDef& d = kMonsters[std::size_t(m.mob)];
    if (d.dota == 1) {
        const std::int32_t minutes = std::int32_t(now_ms / 60'000);
        m.stats.health.base = (R(K::DotaRoshanHp) + R(K::DotaRoshanHpMin) * minutes) * 100;
        m.stats.defence.base = dota_armour_to_defence(R(K::DotaRoshanArmour) + R(K::DotaRoshanArmourMin10) * minutes / 10);
        m.stats.magic_resist = 5'500;  // 55 % [M]
        const DotaSpots& sp = cur_map().dota;  // the pit of this time of day
        if (R(K::DotaRoshanPits) >= 2 && sp.roshan_pits.size() >= 2) {
            const auto [x, y] = mid(sp.roshan_pits[sky.is_day ? 0 : 1]);
            m.home_x = m.x = x * kSub, m.home_y = m.y = y * kSub;
            place_on_walkable(m);
            m.home_x = m.x, m.home_y = m.y;
        }
    } else if (d.dota == 2) {
        m.stats.health.base = R(K::DotaTormentorBarrier) * 100 + 100;  // the barrier + its 1 HP
        m.stats.defence.base = dota_armour_to_defence(R(K::DotaTormentorArmour));
        m.stats.magic_resist = R(K::DotaTormentorMres) * 100;
    }
}

// ---------------------------------------------------------------- every tick
void World::step_dota_world() {
    if (!dota_made_) dota_make_objects();
    const bool quarter = tick % std::max<std::uint32_t>(1, cfg.tick_hz / 4) == 0, second = tick % cfg.tick_hz == 0;
    for (Unit& u : units) {
        if (!u.alive) continue;
        // [U-692] The standard heals nearby allies once a second. Overlapping standards do not stack.
        if (second && u.standard_bearer) {
            for (Unit& a : units) {
                if (!a.alive || a.team != u.team || (a.kind != UnitKind::Champion && a.kind != UnitKind::Minion) ||
                    a.still || a.ward || a.hp >= a.stats.health.total() || dist2(u.ux(), u.uy(), a.ux(), a.uy()) > sq(700)) continue;
                if (std::ranges::any_of(units, [&](const Unit& other) {
                        return other.standard_bearer && other.alive && other.id < u.id && other.team == a.team &&
                               dist2(other.ux(), other.uy(), a.ux(), a.uy()) <= sq(700);
                    })) continue;
                heal(a, 300, &u);
            }
        }
        if (colossus(u)) step_colossus(u);
        if (idol(u)) {  // the barrier comes back; The Shining hurts everyone near
            const std::int32_t regen = (R(K::DotaTormentorRegen) + R(K::DotaTormentorRegenGrow) * u.deaths) * 100;
            u.hp = std::min(u.stats.health.total(), u.hp + std::int32_t(per_tick(regen, tick, cfg.tick_hz)));
            if (tick % std::max<std::uint32_t>(1, cfg.tick_hz / 5) == 0 && R(K::DotaTormentorShining) > 0) {
                std::vector<Unit*> near;
                for (Unit& o : units)
                    if (o.alive && o.team != Team::Neutral && !o.still && !o.is_structure() && o.kind != UnitKind::Inhibitor &&
                        dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= sq(R(K::DotaTormentorRange)))
                        near.push_back(&o);
                for (Unit* o : near) deal_damage(&u, *o, std::max(1, R(K::DotaTormentorShining) / 5 / int(near.size())), SubElement::Physical, false, false);
            }
        }
        if (!quarter) continue;
        switch (u.still) {
            case kEye:  // watching ends: it goes back to nobody
                if (u.team != Team::Neutral && u.still_until <= now_ms) u.team = Team::Neutral, u.sight = 0;
                break;
            case kCamp:  // (the old XP and true sight: below, once a period)
                u.stats.true_sight = R(K::DotaOutpostTrueSight);
                break;
            case kPond:  // a lotus grows every period, up to the most it keeps (both teams see it: the resource bar)
                if (now_ms >= u.still_ready && u.still_value < R(K::DotaLotusMax))
                    ++u.still_value, u.still_ready = now_ms + std::int64_t(std::max(1, R(K::DotaLotusEveryS))) * 1'000;
                u.res_max = std::max(1, R(K::DotaLotusMax)) * 100, u.res = u.still_value * 100;
                break;
            case kBanner:
                if (u.still_until <= now_ms) {
                    u.alive = false, u.hp = 0, u.respawn_ms = now_ms + 600;
                    break;
                }
                for (Unit& m : units)  // allied lane minions near it: cannot be hurt (7.36) / more health and damage (7.35)
                    if (m.alive && m.kind == UnitKind::Minion && m.team == u.team && !m.master && !m.still && !m.ward &&
                        dist2(m.ux(), m.uy(), u.ux(), u.uy()) <= sq(R(K::DotaBannerRadius))) {
                        if (R(K::DotaBannerInvuln)) m.st.add(StatusKind::Invulnerable, now_ms + 600, 0, u.id);
                        if (R(K::DotaBannerDmgPct)) add_timed_stat(m, StatKey::Attack, R(K::DotaBannerDmgPct) * 100, true, 600, 1, u.id);
                        if (R(K::DotaBannerHpPct) && !m.st.has_from(StatusKind::Mark, u.id, 1)) {  // (once per minion: its health grows)
                            const std::int32_t more = m.stats.health.total() * R(K::DotaBannerHpPct) / 100;
                            m.stats.health.bonus += more, m.hp += more;
                            m.st.add(StatusKind::Mark, kNever, 1, u.id);
                        }
                    }
                break;
            default: break;
        }
    }
    if (minute_camps()) step_camps();
    if (!second) return;
    if (allows(Mech::Outposts) && R(K::DotaOutpostXpMin) > 0 && now_ms >= outpost_xp_next) {  // the old outposts' XP (7.23 … 7.32)
        if (outpost_xp_next > 0)
            for (int t = 0; t < 2; ++t) {
                const Team team = t ? Team::EarthNation : Team::FireNation;
                if (std::ranges::none_of(units, [&](const Unit& o) { return o.alive && o.still == kCamp && o.team == team; })) continue;
                for (Unit& c : units)
                    if (c.kind == UnitKind::Champion && c.team == team && !c.master) give_xp(c, std::int64_t(R(K::DotaOutpostXpMin)) * (now_ms / 60'000));
            }
        outpost_xp_next = std::max<std::int64_t>(now_ms + 1, std::int64_t(std::max(R(K::DotaOutpostXpEveryS), R(K::DotaOutpostInactiveS))) * 1'000);
        if (outpost_xp_next <= now_ms + 1) outpost_xp_next = now_ms + std::int64_t(std::max(10, R(K::DotaOutpostXpEveryS))) * 1'000;
    }
    for (Unit& s : units) {
        if (!s.alive || !(s.is_structure())) continue;
        if (s.backdoor_lost > 0 && backdoor_protected(s)) {  // the Nation Shield: health lost under it comes back
            const std::int32_t back = std::min(s.backdoor_lost, backdoor_regen() * 100);  // ([U-742] the turret part's or the section's)
            s.hp = std::min(s.stats.health.total(), s.hp + back), s.backdoor_lost -= back;
        }
    }
    // the glyph's refresh (once per team): the first tier 1 turret (7.00 … 7.35) / the first inhibitor (7.36) of the team that fell
    if (const std::int32_t how = R(K::DotaGlyphRefresh); how && feature(kFeatGlyph))
        for (int t = 0; t < 2; ++t)
            if (!glyph_refreshed[std::size_t(t)] && std::ranges::any_of(units, [&](const Unit& o) {
                    return !o.alive && o.team == (t ? Team::EarthNation : Team::FireNation) &&
                           (how == 1 ? o.kind == UnitKind::Turret && o.tier == 1 : o.kind == UnitKind::Inhibitor);
                }))
                glyph_refreshed[std::size_t(t)] = true, glyph_n[std::size_t(t)] = -1;  // (all its charges back)
}

// ---------------------------------------------------------------- the Ancient Colossus
void World::step_colossus(Unit& c) {
    const std::int32_t minutes = std::int32_t(now_ms / 60'000);
    if (tick % cfg.tick_hz == 0) {  // it grows every minute (its health in the same proportion)
        const std::int32_t old_max = c.stats.health.total(), keep_x = c.home_x, keep_y = c.home_y;
        const std::int32_t px = c.x, py = c.y;
        dota_monster_stats(c);
        c.x = px, c.y = py, c.home_x = keep_x, c.home_y = keep_y;  // (the pit move is done below)
        c.hp = std::int32_t(std::int64_t(c.hp) * c.stats.health.total() / std::max(1, old_max));
    }
    // day / night: it walks to the other pit through a spirit passage (faster, through walls and water), throwing units aside
    const DotaSpots& sp = cur_map().dota;
    if (R(K::DotaRoshanPits) >= 2 && sp.roshan_pits.size() >= 2 && !c.aggro) {
        const auto [wx, wy] = mid(sp.roshan_pits[sky.is_day ? 0 : 1]);
        if (dist2(c.home_x / kSub, c.home_y / kSub, wx, wy) > sq(400)) c.home_x = wx * kSub, c.home_y = wy * kSub;
        if (dist2(c.ux(), c.uy(), c.home_x / kSub, c.home_y / kSub) > sq(120)) {
            c.phase_until = now_ms + 200, c.phase_layers = kCollTerrain | kCollTree | kCollWall | kCollUnit;
            move_towards(c, c.home_x, c.home_y, move_speed_sub(c) / 2 + 200 * kSub / std::int32_t(cfg.tick_hz));  // (+200 units / s; step_monster walks too)
            if (tick % (cfg.tick_hz / 2) == 0)
                for (Unit& o : units)
                    if (o.alive && o.team != Team::Neutral && !o.still && !o.is_structure() && dist2(o.ux(), o.uy(), c.ux(), c.uy()) <= sq(160)) {
                        deal_damage(&c, o, 200, SubElement::Physical, false, false);
                        if (o.alive) knock(o, c.ux(), c.uy(), 200, c.id);
                    }
        }
    }
    Unit* t = find(c.aggro);
    if (!t || !t->alive) return;
    // slam: damage and a slow around it
    if (now_ms >= c.still_ready) {
        c.still_ready = now_ms + std::max(500, R(K::DotaRoshanSlamCdMs));
        for (Unit& o : units)
            if (o.alive && o.team != Team::Neutral && !o.still && !o.is_structure() && dist2(o.ux(), o.uy(), c.ux(), c.uy()) <= sq(350)) {
                deal_damage(&c, o, R(K::DotaRoshanSlam) + R(K::DotaRoshanSlamMin) * minutes, SubElement::Physical, false, false);
                if (o.alive) apply_cc(c.stats, c.id, o, StatusKind::Slow, 4'000, 50);  // (50 % for 4 s [F data 7.42])
            }
    }
    // Roar of Retribution: hurt below its threshold by the team that killed it last
    if (R(K::DotaRoar) && colossus_by != Team::Neutral && t->team == colossus_by && now_ms >= c.still_until &&
        std::int64_t(c.hp) * 100 < std::int64_t(c.stats.health.total()) * R(K::DotaRoarHpPct)) {
        c.still_until = now_ms + std::max(1'000, R(K::DotaRoarCdMs));
        for (Unit& o : units)
            if (o.alive && o.team == colossus_by && !o.still && !o.is_structure() && dist2(o.ux(), o.uy(), c.ux(), c.uy()) <= sq(R(K::DotaRoarRadius))) {
                deal_damage(&c, o, R(K::DotaRoarDmg) + R(K::DotaRoarDmgMin) * minutes, SubElement::Physical, false, false);
                o.roar_until = now_ms + R(K::DotaRoarMs);
                if (o.alive && R(K::DotaRoarRadius) <= 600) apply_cc(c.stats, c.id, o, StatusKind::Disarm, 2'000, 0);  // (7.39+: a 2 s disarm [F])
            }
        add_feed("The Ancient Colossus roars in retribution");
    }
}

// ---------------------------------------------------------------- camps on the minute: stacking, growth
void World::step_camps() {
    if (camps.empty() && camp_next_ms == 0) {  // the camps: the map's monsters (not bosses, not objectives) by their home
        for (Unit& u : units) {
            if (u.kind != UnitKind::Monster || u.mob < 0 || mdef(u)->dota || u.camp >= 0) continue;
            std::size_t i = 0;
            while (i < camps.size() && dist2(camps[i].x, camps[i].y, u.home_x / kSub, u.home_y / kSub) > sq(160)) ++i;
            if (i == camps.size()) camps.push_back({u.home_x / kSub, u.home_y / kSub, {}});
            camps[i].mobs.push_back(std::uint8_t(u.mob));
            u.camp = std::int16_t(i);
            u.alive = false, u.respawn_ms = 0, u.hp = 0;  // (the camps come at their first minute)
        }
        camp_next_ms = std::max<std::int64_t>(1, std::int64_t(R(K::DotaCampFirstS)) * 1'000);
    }
    if (now_ms < camp_next_ms) return;
    camp_next_ms = now_ms + std::int64_t(std::max(5, R(K::DotaCampEveryS))) * 1'000;
    const std::int32_t grow_s = R(K::DotaNeutralGrowS);
    const std::int32_t growth = grow_s > 0 ? std::min<std::int32_t>(R(K::DotaNeutralGrowMax), std::int32_t(now_ms / (std::int64_t(grow_s) * 1'000))) : 0;
    const std::int64_t box = sq(R(K::DotaCampBox));
    for (std::size_t i = 0; i < camps.size(); ++i) {
        const Camp& c = camps[i];
        // a unit inside the box (any: champion, ward, minion, the camp's own monsters) stops the spawn
        if (std::ranges::any_of(units, [&](const Unit& o) { return o.alive && !o.still && dist2(o.ux(), o.uy(), c.x, c.y) <= box; })) continue;
        if (std::ranges::any_of(units, [&](const Unit& o) { return o.alive && o.camp == std::int16_t(i); })) ++uses.stacks;  // [U-695] (a stack: some still alive)
        std::uint32_t stacker = 0;  // the camp's monsters away from home, chasing a champion: that one stacked it
        for (const Unit& o : units)
            if (o.alive && o.camp == std::int16_t(i))
                if (const Unit* a = find(o.aggro); a && a->kind == UnitKind::Champion) stacker = a->id;
        if (stacker)
            for (Unit& o : units)
                if (o.alive && o.camp == std::int16_t(i)) o.stacker = stacker;
        std::vector<char> used(units.size(), 0);
        for (const std::uint8_t mob : c.mobs) {
            Unit* re = nullptr;  // a dead one of this camp comes back, else a new one (a stack)
            for (std::size_t k = 0; k < units.size() && !re; ++k)
                if (!units[k].alive && !used[k] && units[k].camp == std::int16_t(i) && units[k].mob == mob) re = &units[k], used[k] = 1;
            Unit fresh;
            if (!re) fresh = make_monster(kMonsters[mob].name, c.x * kSub, c.y * kSub), fresh.camp = std::int16_t(i);
            Unit& m = re ? *re : fresh;
            m.alive = true, m.x = m.home_x = c.x * kSub, m.y = m.home_y = c.y * kSub;
            m.st.clear(), m.order = {}, m.aggro = 0, m.respawn_ms = 0, m.stacker = stacker;
            m.deaths = growth;  // (its growth: health, attack, gold and XP of the monster table, apply_monster_growth)
            m.stats.health.base = kMonsters[mob].hp * (100 + R(K::DotaNeutralGrowPct) * growth) / 100;
            m.stats.attack.base = kMonsters[mob].attack * (100 + R(K::DotaNeutralGrowPct) * growth) / 100;
            m.hp = m.stats.health.total();
            if (!re) units_pending_.push_back(std::move(fresh));
        }
    }
}

bool World::neutral_asleep(const Unit& m) const {
    return m.kind == UnitKind::Monster && !sky.is_day && allows(Mech::NeutralCamps) && R(K::DotaNeutralSleep) && !m.aggro;
}

bool World::minion_pulls(const Unit& minion, const Unit& monster) const {
    if (!allows(Mech::NeutralCamps) || monster.kind != UnitKind::Monster || !monster.alive) return false;
    if (const Unit* a = find(monster.aggro); a && a->team == minion.team) return true;
    const Unit* v = find(monster.last_victim);
    return v && v->team == minion.team && now_ms - monster.last_victim_ms < 2'000;
}

// ---------------------------------------------------------------- interacting with the objects
void World::dota_interact(Unit& u, std::uint32_t target) {
    Unit* o = find(target);
    if (!o || !o->alive || o->still < kEye || o->still > kPond) return refuse(u, "nothing to use there");
    if (dist2(o->ux(), o->uy(), u.ux(), u.uy()) > sq(260)) {  // walk there first
        u.order = {OrderKind::Interact, target, o->ux(), o->uy()};
        path_to(u, o->ux(), o->uy());
        return;
    }
    std::int32_t ms = 0;
    if (o->still == kEye) {
        if (!allows(Mech::Watchers)) return refuse(u, "nothing to use there");
        if (now_ms < o->still_ready) return refuse(u, std::format("the Eye opens again in {} s", (o->still_ready - now_ms + 999) / 1000));
        if (o->team == u.team) return refuse(u, "your team already watches through this Eye");
        ms = R(K::DotaWatcherChannelMs);
    } else if (o->still == kCamp) {
        if (!allows(Mech::Outposts)) return refuse(u, "nothing to use there");
        if (o->team == u.team) return refuse(u, "your team holds this camp");
        if (const std::int64_t from = std::int64_t(R(K::DotaOutpostInactiveS)) * 1'000; now_ms < from)
            return refuse(u, std::format("the camp can be taken from {}:{:02}", from / 60'000, from / 1'000 % 60));
        ms = R(K::DotaOutpostChannelMs);
        int allies = 0;  // (faster with more allies channelling there)
        for (const Unit& a : units) allies += a.alive && a.id != u.id && a.team == u.team && a.interact_on == o->id;
        ms /= 1 + allies;
    } else {
        if (!allows(Mech::LotusPools)) return refuse(u, "nothing to use there");
        if (o->still_value <= 0) return refuse(u, "no lotus in the pond yet");
        ms = R(K::DotaLotusChannelMs);
    }
    u.order = {OrderKind::Interact, target, o->ux(), o->uy()};
    u.interact_on = target;
    u.path.clear();
    u.channel_end_ms = now_ms + std::max(100, ms);
    u.channel_interrupt = kIntRecall;
    u.st.add(StatusKind::Channel, u.channel_end_ms, 0, u.id);
}

void World::dota_interact_done(Unit& u) {
    Unit* o = find(std::exchange(u.interact_on, 0));
    if (!o || !o->alive || !u.alive) return;
    ++uses.map_objects;  // [U-695]
    if (o->still == kEye) {
        if (o->team == Team::Neutral) {  // it watches for my team
            o->team = u.team, o->sight = R(K::DotaWatcherSight), o->still_until = now_ms + std::int64_t(R(K::DotaWatcherS)) * 1'000;
            add_feed(std::format("{} opens an Eye of Wan Shi Tong", u.name));
        } else {  // the enemy's: closed, back later
            o->team = Team::Neutral, o->sight = 0, o->still_ready = now_ms + std::int64_t(R(K::DotaWatcherRespawnS)) * 1'000;
            add_feed(std::format("{} closes an enemy Eye of Wan Shi Tong", u.name));
        }
    } else if (o->still == kCamp) {
        o->team = u.team;
        add_feed(std::format("{} takes a Watchtower Camp", u.name));
    } else if (o->still == kPond && o->still_value > 0) {
        --o->still_value;
        give_lotus(u);
        if (o->still_value > 0) dota_interact(u, o->id);  // (the next one: the channel goes on)
    }
}

// a Spirit Lotus into the bag; 3 make a Great one, 2 Great ones a Greater one (Dota's Healing Lotus)
void World::give_lotus(Unit& u) {
    static const int lotus[3] = {item_index("Spirit Lotus (Dota)"), item_index("Great Spirit Lotus (Dota)"), item_index("Greater Spirit Lotus (Dota)")};
    const auto add = [&](int item) {
        if (item < 0 || stack_charges(u, item)) return;
        if (const int s = bag_slot(u.items, kItems[std::size_t(item)]); s >= 0) put_in_bag(u, s, std::int16_t(item), 1);
        else drop_pickup(0, std::int16_t(item), 1, u.ux(), u.uy());
    };
    add(lotus[0]);
    for (int k = 0; k < 2; ++k)
        for (std::size_t s = 0; s < u.items.size(); ++s)
            if (u.items[s] == lotus[k] && lotus[k] >= 0 && u.item_charges[s] >= (k == 0 ? 3 : 2)) {
                u.item_charges[s] -= std::uint8_t(k == 0 ? 3 : 2);
                if (!u.item_charges[s]) put_in_bag(u, int(s), -1, 0);
                add(lotus[k + 1]);
            }
}

// ---------------------------------------------------------------- team charges (Spirit Sight, the glyph): n ready (−1: not counted yet =
// full); `ready` = when the next one comes back. true = one used now
bool World::use_charge(std::int8_t& n, std::int64_t& ready, std::int32_t most, std::int64_t every_ms) {
    most = std::max(1, most);
    if (n < 0) n = std::int8_t(most), ready = 0;
    while (n < most && ready > 0 && now_ms >= ready) ++n, ready = n < most ? ready + every_ms : 0;
    if (n <= 0) return false;
    if (n-- == most) ready = now_ms + every_ms;  // (a full stack starts its clock now)
    return true;
}

// ---------------------------------------------------------------- Spirit Sight (scan)
void World::dota_scan(Unit& u, std::int32_t x, std::int32_t y) {
    if (!allows(Mech::Scan)) return refuse(u, "Spirit Sight is off in this match");
    const std::size_t t = team_slot(u.team);
    if (!use_charge(scan_n[t], scan_ready[t], R(K::DotaScanCharges), std::int64_t(R(K::DotaScanCdS)) * 1'000))  // (2 charges since 7.34)
        return refuse(u, std::format("Spirit Sight ready in {} s", (scan_ready[t] - now_ms + 999) / 1000));
    scan_x[t] = std::clamp(x, 0, kMapUnits - 1), scan_y[t] = std::clamp(y, 0, kMapUnits - 1);
    scan_until[t] = now_ms + R(K::DotaScanMs);
}

bool World::scan_found(Team team) const {
    const std::size_t t = team_slot(team);
    if (team == Team::Neutral || scan_until[t] <= now_ms) return false;
    const std::int64_t r = sq(R(K::DotaScanRadius));
    for (const Unit& o : units) {
        if (!o.alive || o.kind != UnitKind::Champion || o.team == team || o.master || dist2(o.ux(), o.uy(), scan_x[t], scan_y[t]) > r) continue;
        if (!R(K::DotaScanPit) && std::ranges::any_of(cur_map().dota.roshan_pits, [&](CellPt p) { const auto [px, py] = mid(p); return dist2(o.ux(), o.uy(), px, py) <= sq(600); }))
            continue;  // (before 7.20 the Colossus pit hid them)
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- the Nation Shield (backdoor protection)
// [U-742] the turret part's backdoor protection (turret.backdoor_pct > 0: League-like, Dota-like, Smite-like numbers by version, in every
// rule set) takes the Dota-like section's place (and the Smite-like one's, smite_rules.cpp)
bool World::backdoor_protected(const Unit& s) const {
    if (!s.is_structure()) return false;
    if (rule_value(K::TurretBackdoorPct) > 0) {
        if (s.kind == UnitKind::Turret ? s.tier < rule_value(K::TurretBackdoorTier) / 100 : !rule_value(K::TurretBackdoorBuildings)) return false;
        return !enemy_minion_near(s, rule_value(K::TurretBackdoorRange) / 100);
    }
    if (!allows(Mech::BackdoorProtection) || (s.kind == UnitKind::Turret && s.tier == 1)) return false;  // (tier 1 turrets have none)
    return !enemy_minion_near(s, R(K::DotaBackdoorRange));
}
std::int32_t World::backdoor_cut_pct() const {
    const std::int32_t part = rule_value(K::TurretBackdoorPct) / 100;
    return part > 0 ? part : R(K::DotaBackdoorPct);
}
std::int32_t World::backdoor_regen() const { return rule_value(K::TurretBackdoorPct) > 0 ? rule_value(K::TurretBackdoorRegen) / 100 : R(K::DotaBackdoorRegen); }

// [merge] the backdoor test of both sections (sec-dota's Nation Shield, sec-smite's backdoor protection): an enemy lane minion within
// r of the structure (summoned or dominated units do not count)
bool World::enemy_minion_near(const Unit& s, std::int64_t r) const {
    for (const Unit& m : units)
        if (m.alive && m.kind == UnitKind::Minion && !m.master && !m.still && !m.ward && m.team != s.team && m.team != Team::Neutral &&
            dist2(m.ux(), m.uy(), s.ux(), s.uy()) <= r * r)
            return true;
    return false;
}

// ---------------------------------------------------------------- damage taken (apply_hit → dota_item_hurt): the section's rules
std::int32_t World::dota_hurt(Unit& dst, Unit* src, std::int32_t hund, bool physical) {
    if (hund <= 0) return hund;
    if (dmg_type_ == 0 && blocks_effect(dst, Block::PhysicalDamage)) {  // no physical damage, more magic damage ([U-695] D10)
        if (physical) return 0;
        hund = std::int32_t(std::int64_t(hund) * (100 + R(K::DotaEtherealMagicPct)) / 100);
    }
    if (dst.roar_until > now_ms) hund = hund * (100 + R(K::DotaRoarAmpPct)) / 100;
    if (dst.rune_dr_until > now_ms && dst.st.has(StatusKind::Invisible)) hund = hund * (100 - dst.rune_dr) / 100;
    if (backdoor_protected(dst)) {
        hund = hund * (100 - backdoor_cut_pct()) / 100;
        dst.backdoor_lost += hund;
    }
    if (dst.kind == UnitKind::Turret && R(K::DotaTowerHeroArmour)) {  // the old turrets: armour for every enemy champion near
        int n = 0;
        for (const Unit& c : units) n += c.alive && c.kind == UnitKind::Champion && c.team != dst.team && dist2(c.ux(), c.uy(), dst.ux(), dst.uy()) <= sq(1'200);
        if (n) hund = std::int32_t(mitigate(hund, dota_armour_to_defence(R(K::DotaTowerHeroArmour) * n)));
    }
    const Unit* from = src && src->master ? find(src->master) : src;
    const bool champ = from && from->kind == UnitKind::Champion;
    if (dst.still == kBanner)  // the banner breaks after a number of hits (melee champions count twice, others a quarter)
        hund = champ ? (from->stats.range == Range::Melee ? 200 : 100) : 25;
    if (dst.courier_of && allows(Mech::CourierLevels) && R(K::DotaCourierHits))  // dies to 1 melee / 2 ranged champion hits, 6 others
        hund = dst.stats.health.total() / (champ ? (from->stats.range == Range::Melee ? 1 : 2) : 6) + 1;
    static bool reflecting = false;
    if (idol(dst) && src && !reflecting) {  // a Spirit Idol: a part of the damage goes back, split among the champions near
        std::vector<Unit*> near;
        for (Unit& c : units)
            if (c.alive && c.kind == UnitKind::Champion && dist2(c.ux(), c.uy(), dst.ux(), dst.uy()) <= sq(R(K::DotaTormentorRange))) near.push_back(&c);
        if (!near.empty()) {
            const std::int64_t back = std::int64_t(hund) * (R(K::DotaTormentorReflectPct) + R(K::DotaTormentorReflectGrow) * dst.deaths) / 100 / std::int64_t(near.size());
            reflecting = true;
            for (Unit* c : near) deal_damage(&dst, *c, std::int32_t(std::max<std::int64_t>(1, back * (c->clone ? 2 : 1) / 100)), SubElement::Physical, false, false);
            reflecting = false;
        }
    }
    return hund;
}

// [U-742] the camps come on the minute while their spot is empty (stacking): the Dota-like section's, or the spawns part's version
// (spawns.minute_camps, with the dota.camp_* numbers)
bool World::minute_camps() const { return allows(Mech::NeutralCamps) || rule_value(K::SpawnMinuteCamps) > 0; }

// ---------------------------------------------------------------- a monster died (on_kill)
void World::dota_monster_died(Unit* killer, Unit& dead, Team kt) {
    Unit* kc = killer && killer->kind == UnitKind::Champion ? killer : nullptr;
    if (dead.camp >= 0 && minute_camps()) {
        dead.respawn_ms = 0;  // (the camp brings it back on its minute)
        if (Unit* s = find(dead.stacker); s && s->kind == UnitKind::Champion && s != kc && s->team == kt && kc) {
            const MonsterDef& d = kMonsters[std::size_t(dead.mob)];
            reward(*s, dead, (d.gold + d.gold_growth * std::max(0, dead.deaths - 1)) * R(K::DotaStackGoldPct) / 100, 0);
        }
        // Spirit Stones (Madstone, 7.38): a camp cleared gives its killer 2 and a random ally 1 [F PN 7.38]
        if (kc && R(K::DotaNeutralEra) == 3 && allows(Mech::NeutralItems) && feature(kFeatNeutralItems) &&  // ([U-695] like every neutral item)
            std::ranges::none_of(units, [&](const Unit& o) { return o.alive && o.camp == dead.camp && &o != &dead; })) {
            kc->stones = std::int16_t(kc->stones + 2);
            std::vector<Unit*> allies;
            for (Unit& o : units)
                if (o.kind == UnitKind::Champion && o.team == kc->team && &o != kc && !o.master) allies.push_back(&o);
            if (!allies.empty()) ++allies[random() % allies.size()]->stones;
        }
    }
    if (idol(dead)) {
        ++uses.idols;  // [U-695]
        dead.respawn_ms = now_ms + std::int64_t(R(K::DotaTormentorRespawnS)) * 1'000;
        if (kt == Team::Neutral) return;
        Unit* low = nullptr;  // the Avatar Shard for the poorest ally without one; all have it: gold and XP each
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion && c.team == kt && !c.master && !c.shard && (!low || net_worth(c) < net_worth(*low))) low = &c;
        if (low && allows(Mech::Shard)) {
            low->shard = true;
            recompute_stats(*low);
            add_feed(std::format("The Spirit Idol gives {} the Avatar Shard", low->name));
        } else {
            for (Unit& c : units)
                if (c.kind == UnitKind::Champion && c.team == kt && !c.master) reward(c, dead, R(K::DotaTormentorGold), R(K::DotaTormentorXp));
        }
    }
    if (colossus(dead)) {
        const std::int32_t lo = R(K::DotaRoshanRespawnMinS), hi = std::max(lo, R(K::DotaRoshanRespawnMaxS));
        dead.respawn_ms = now_ms + (std::int64_t(lo) + std::int64_t(random() % std::uint32_t(hi - lo + 1))) * 1'000;
        ++colossus_kills, ++uses.colossus;  // ([U-695] uses)
        if (kt != Team::Neutral) colossus_by = kt;
        // the drops by kill number and by the pit it died in (the day pit = the Fire side's) [F 7.07 / 7.33 / 7.35]
        const bool day = cur_map().dota.roshan_pits.empty() ||
                         dist2(dead.ux(), dead.uy(), mid(cur_map().dota.roshan_pits[0]).first, mid(cur_map().dota.roshan_pits[0]).second) <= sq(1'200);
        const int n = colossus_kills, set = R(K::DotaRoshanDrops);
        std::vector<std::string_view> drop{"Spirit Cloak of Rebirth (Dota)"};
        if (set <= 3 && n >= 2) drop.push_back("Moon Cake (Dota)");
        if (set == 2 && n >= 3) drop.push_back("Lotus Shard (Dota)");
        if (set == 3 && n >= 3) drop.push_back(day ? "Lion Turtle Blessing (Dota)" : "Lotus Shard (Dota)");
        if (set == 4 && n == 2) drop.push_back(day ? "Moon Cake (Dota)" : "Nation Banner (Dota)");
        if (set == 4 && n >= 3) drop.push_back(day ? "Lotus Shard (Dota)" : "Lion Turtle Blessing (Dota)");
        // [U-695] 7.37: the 2nd kill always a banner, then a Lotus Shard and a moon cake (day) / the blessing (night) [S patch notes];
        // 7.38c on: no blessing any more [S 7.38c notes] — the 2nd kill a banner (day) / a moon cake (night), then a Lotus Shard [S]
        if (set == 5 && n == 2) drop.push_back("Nation Banner (Dota)");
        if (set == 5 && n >= 3) drop.push_back("Lotus Shard (Dota)"), drop.push_back(day ? "Moon Cake (Dota)" : "Lion Turtle Blessing (Dota)");
        if (set == 6 && n == 2) drop.push_back(day ? "Nation Banner (Dota)" : "Moon Cake (Dota)");
        if (set == 6 && n >= 3) drop.push_back("Lotus Shard (Dota)");
        int k = 0;
        for (const std::string_view name : drop)
            if (const int it = item_index(name); it >= 0) {
                drop_pickup(0, std::int16_t(it), kItems[std::size_t(it)].charges, dead.ux() + 40 * (k % 3) - 40, dead.uy() + 40 * (k / 3));
                ++k;
            }
        add_feed(std::format("The Ancient Colossus falls ({}. time)", n));
    }
}

// ---------------------------------------------------------------- the Nation Banner (a drop of the Colossus)
void World::plant_banner(Unit& u, std::int32_t x, std::int32_t y) {
    if (const std::int64_t d = isqrt(dist2(x, y, u.ux(), u.uy())); d > 1'200)  // (cast range 1 200)
        x = u.ux() + std::int32_t((x - u.ux()) * 1'200 / d), y = u.uy() + std::int32_t((y - u.uy()) * 1'200 / d);
    Unit m = map_object(kBanner, "Nation Banner", u.team, {x / kCellUnits, y / kCellUnits});
    m.x = x * kSub, m.y = y * kSub;
    m.stats.health.base = std::max(1, R(K::DotaBannerHits)) * 100;
    m.hp = m.stats.health.total();
    m.untargetable_until = 0, m.sight = 600, m.bounty = R(K::DotaBannerBounty);
    m.still_until = now_ms + std::int64_t(R(K::DotaBannerS)) * 1'000;
    place_on_walkable(m);
    m.home_x = m.x, m.home_y = m.y;
    units_pending_.push_back(std::move(m));
    add_feed(std::format("{} plants the Nation Banner", u.name));
}

// ---------------------------------------------------------------- night speed, side shops
std::int32_t World::night_speed(const Unit& u) const {
    if (sky.is_day || !allows(Mech::NightHaste) || u.still || u.is_structure()) return 0;
    const std::int64_t fought = std::max(u.hit_by_champ_ms, u.last_victim_ms);
    if (now_ms - fought < R(K::DotaNightBreakMs)) return 0;
    return R(K::DotaNightMs) + (u.kind == UnitKind::Champion ? R(K::DotaNightHeroMs) : 0);
}

// [U-695] caster vision [S5 Liquipedia Vision]: an attack on an enemy unit (or a unit-target spell at it) within 1 800 shows that unit's team
// 150 around the attacker for 2 s, seen or not — it is what shows a high-ground attacker (the core-elev Dota-like elevation hides it).
// The same "bared" sight as the League attack reveal (senses.cpp), with its own radius. true = the Dota-like rule decided
bool World::dota_caster_vision(Unit& u, const Unit& target) {
    if (!allowed().any_section(kSecDota) || R(K::DotaCasterVisionR) <= 0) return false;
    // (structures and lane minions are seen anyway: no extra sight for them, the vision rays stay few)
    if (u.is_structure() || (u.kind == UnitKind::Minion && !u.master) || target.team == u.team || target.team == Team::Neutral) return true;
    if (dist2(u.ux(), u.uy(), target.ux(), target.uy()) > sq(R(K::DotaCasterVisionRange))) return true;
    const std::size_t t = team_slot(target.team);  // ([U-695] any of up to 8 teams)
    u.bared_until[t] = std::max(u.bared_until[t], now_ms + R(K::DotaCasterVisionMs));
    u.bared_r[t] = std::int16_t(std::min(R(K::DotaCasterVisionR), 2'000));
    return true;
}

bool World::in_side_shop(const Unit& u) const {
    if (!R(K::DotaSideShops) || !allows(Mech::SecretShop)) return false;
    for (const CellPt& c : both(cur_map().dota.side_shops))
        if (const auto [x, y] = mid(c); dist2(u.ux(), u.uy(), x, y) <= sq(kSecretShopRange)) return true;
    return false;
}

// ---------------------------------------------------------------- [U-695] the bots' Dota-like habits (bots.cpp step_bot asks every think)
// dead: buy back into a fight (from 15 min, with gold left over); alive ([U-732] talents: bot_talents at the level-up): the courier with the stash, the glyph for a falling
// turret; with no enemy champion near: runes, neutral items for its team and the Colossus' drops, an Eye to open, an enemy Watchtower
// Camp, a lotus when hurt, and a camp to stack at :53 of its minute. true = it acted (step_bot stops there)
bool World::dota_bot(Unit& u) {
    const std::size_t t = team_slot(u.team);
    const auto enemy_near = [&](std::int32_t x, std::int32_t y, std::int64_t r) {
        return std::ranges::any_of(units, [&](const Unit& e) {
            return e.alive && e.kind == UnitKind::Champion && e.team != u.team && e.team != Team::Neutral && dist2(e.ux(), e.uy(), x, y) <= sq(r) &&
                   visible_to(u.team, e);  // [U-752] buyback, glyph and interactions use team sight
        });
    };
    if (!u.alive) {
        if (!feature(kFeatBuyback) || now_ms < u.buyback_ready_ms || now_ms < 15 * 60'000 || u.respawn_ms - now_ms < 20'000 || u.gold < buyback_cost(u) + 200)
            return false;
        bool fight = false;  // an ally champion or an own structure with enemy champions at it
        for (const Unit& a : units)
            fight |= a.alive && a.team == u.team && (a.kind == UnitKind::Champion || a.is_structure()) && enemy_near(a.ux(), a.uy(), 1'200);
        if (!fight) return false;
        command(u.id, {.kind = CmdKind::Buyback});
        return true;
    }
    if (u.offer[0] >= 0) command(u.id, {.kind = CmdKind::NeutralPick, .slot = std::uint8_t(u.id % 2 && u.offer[1] >= 0 ? 1 : 0)});  // a neutral item offered
    if (feature(kFeatCourier) && !in_shop(u) && std::ranges::any_of(u.stash, [](std::int16_t i) { return i >= 0; }))
        for (const Courier& c : couriers)
            if ((c.owner == u.id || (team_courier() && find(c.owner) && find(c.owner)->team == u.team)) && c.state == 0 && c.dead_until <= now_ms) {
                command(u.id, {.kind = CmdKind::Courier, .slot = 0});
                break;
            }
    if (feature(kFeatGlyph) && now_ms >= glyph_until[t] && (glyph_n[t] != 0 || (glyph_ready[t] > 0 && now_ms >= glyph_ready[t])))
        for (const Unit& s : units)
            if (s.alive && s.team == u.team && (s.kind == UnitKind::Turret || s.kind == UnitKind::Nexus) && s.hp * 100 < s.stats.health.total() * 30 &&
                enemy_near(s.ux(), s.uy(), 900)) {
                command(u.id, {.kind = CmdKind::Glyph});
                break;
            }
    if (u.casting || u.riding || enemy_near(u.ux(), u.uy(), 1'100)) return false;
    if (u.order.kind == OrderKind::Interact || (u.channel_end_ms && u.interact_on)) return true;  // (walking to / channelling at an object)
    // ---- things on the ground: a rune near, a neutral item of my team, the Colossus' drops
    const Pickup* best = nullptr;
    for (const Pickup& p : pickups) {
        const Unit* by = find(p.owner);
        const bool want = p.kind == 2 ? allows(Mech::Runes)
                        : p.kind == 1 ? feature(kFeatNeutralItems) && (!by || by->team == u.team) &&
                                            (u.neutral < 0 || neutral_items()[std::size_t(u.neutral)].tier < neutral_items()[std::size_t(p.what)].tier)
                        : p.kind == 0 && p.what >= 0 && kItems[std::size_t(p.what)].section & kItemSecDota && kItems[std::size_t(p.what)].dropped;
        if (want && p.id != u.botm.skip_pick && dist2(p.x, p.y, u.ux(), u.uy()) <= sq(p.kind == 2 ? 1'600 : 1'200) && (!best || dist2(p.x, p.y, u.ux(), u.uy()) < dist2(best->x, best->y, u.ux(), u.uy())))
            best = &p;
    }
    if (best && u.pick_id == best->id && u.order.kind != OrderKind::Move) {
        u.pick_id = 0, u.botm.skip_pick = best->id;  // (the walk ended and it is still there: out of reach, leave it)
    } else if (best) {
        if (u.pick_id != best->id) command(u.id, {.kind = CmdKind::PickUp, .target = best->id});
        return true;
    }
    // ---- a map object on the way: an Eye to open, an enemy camp to take, a lotus when hurt
    for (const Unit& o : units) {
        if (!o.alive || o.still < kEye || o.still > kPond || dist2(o.ux(), o.uy(), u.ux(), u.uy()) > sq(900)) continue;
        if (o.id == u.botm.skip_obj && now_ms < u.botm.skip_until) continue;  // (tried lately: reached or not, not again for a minute)
        const bool want = o.still == kEye ? allows(Mech::Watchers) && o.team != u.team && now_ms >= o.still_ready
                        : o.still == kCamp ? allows(Mech::Outposts) && o.team != u.team && now_ms >= std::int64_t(R(K::DotaOutpostInactiveS)) * 1'000
                                           : allows(Mech::LotusPools) && o.still_value > 0 && u.hp * 100 < u.stats.health.total() * 70;
        if (!want) continue;
        u.botm.skip_obj = o.id, u.botm.skip_until = now_ms + 60'000;
        command(u.id, {.kind = CmdKind::Interact, .target = o.id});
        return true;
    }
    // ---- stacking: at :53 of its minute a free bot near a full camp hits it once, from :56 walks off so the box is empty at :00
    if (!allows(Mech::NeutralCamps) || camps.empty() || u.hp * 100 < u.stats.health.total() * 50 || u.botm.goal != 0) return false;
    const std::int64_t left = camp_next_ms - now_ms;
    if (left > 7'000 || left <= 0) return false;
    for (std::size_t i = 0; i < camps.size(); ++i) {
        const Camp& c = camps[i];
        if (dist2(c.x, c.y, u.ux(), u.uy()) > sq(1'300)) continue;
        const Unit* m = nullptr;
        for (const Unit& o : units)
            if (o.alive && o.camp == std::int16_t(i)) m = &o;
        if (!m) continue;
        if (left > 4'000) {
            if (!m->aggro && (u.order.kind != OrderKind::Attack || u.order.target != m->id)) command(u.id, {.kind = CmdKind::Attack, .target = m->id});
            if (!m->aggro) return true;
        }
        const auto [fx, fy] = fountain(u.team);  // off toward home, out of the box
        const std::int64_t d = std::max<std::int64_t>(1, isqrt(dist2(fx, fy, c.x, c.y)));
        const std::int32_t tx = std::int32_t(c.x + (fx - c.x) * 1'100 / d), ty = std::int32_t(c.y + (fy - c.y) * 1'100 / d);
        if (u.order.kind != OrderKind::Move || dist2(u.order.x, u.order.y, tx, ty) > sq(120)) command(u.id, {.kind = CmdKind::Move, .x = tx, .y = ty});
        return true;
    }
    return false;
}

}  // namespace em
