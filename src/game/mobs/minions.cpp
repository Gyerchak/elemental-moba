// Minions [X-08][U-12][U-13]: waves and lane behaviour.
#include <algorithm>
#include <format>
#include "game/match/layout.hpp"
#include "game/match/dota_rules.hpp"
#include "game/mobs/hitbox_systems.hpp"  // [U-724]
#include "game/mobs/rules.hpp"
#include "game/world.hpp"
#include "game/match/maps.hpp"

namespace em {

namespace {
std::int32_t cell_mid(int c) { return (c * kCellUnits + kCellUnits / 2) * kSub; }
}  // namespace

void World::spawn_wave() {
    const std::uint32_t first_id = next_id;  // [U-690] (sec-smite)
    ++wave_no;
    // [U-692] The standard replaces one ordinary melee minion per lane without adding bodies.
    const int every = allows(Mech::DotaEconomy) ? dota_rule(RuleKey::DotaStandardEvery) : 0;
    const int first = dota_rule(RuleKey::DotaStandardFirst);
    const bool standards = every > 0 && wave_no >= first && (wave_no - first) % every == 0;
    if (wave_no == 1) announce(AnnounceKind::MinionsSpawned, 0, 0, Team::Neutral);  // [U-263]
    for (int side = 0; side < 2; ++side) {
        const Team t = side == 0 ? Team::FireNation : Team::EarthNation;
        // [U-742] every enemy inhibitor down: the minions part's super minions of every lane (minion.super_all)
        bool all_down = false;
        for (const Unit& o : units)
            if (o.kind == UnitKind::Inhibitor && o.team != t) {
                all_down = !o.alive;
                if (o.alive) break;
            }
        for (int lane = 0; lane < lane_count(); ++lane) {  // [U-420] the map's lanes
            // super minions when the enemy inhibitor of this lane is down
            bool super = false;
            for (const Unit& o : units)
                if (o.kind == UnitKind::Inhibitor && o.team != t && o.lane == lane && !o.alive) super = true;
            const MinionWaves& mw = cur_map().minions;  // [U-420] the map's wave ([U-742] or the minions part's: minion.*)
            const int supers = super ? rule_value(all_down ? RuleKey::MinionSuperAll : RuleKey::MinionSuper) / 100 : 0;
            const int melee = rule_value(RuleKey::MinionMelee) > 0 ? rule_value(RuleKey::MinionMelee) / 100 : mw.melee;
            const int ranged = rule_value(RuleKey::MinionRanged) > 0 ? rule_value(RuleKey::MinionRanged) / 100 : mw.ranged;
            std::vector<MinionType> types(std::size_t(melee), MinionType::Melee);
            if (siege_wave(wave_no) && !(supers > 0 && rule_value(RuleKey::MinionSuperReplaces) > 0)) types.push_back(MinionType::Siege);
            for (int k = 0; k < supers; ++k) types.push_back(MinionType::Super);
            for (int k = 0; k < ranged; ++k) types.push_back(MinionType::Ranged);
            const auto& path = lane_path(lane);
            const CellPt start = side == 0 ? path.front() : path.back();
            bool standard = standards;
            int brawler_n = 0;  // [sec-modes]
            for (std::size_t k = 0; k < types.size(); ++k) {
                Unit m;
                m.kind = UnitKind::Minion;
                m.team = t;
                m.mtype = types[k];
                m.lane = std::uint8_t(lane);
                m.body = &kMinionBody;
                m.name = "Minion";
                // [U-653] apart by their body size (was 20 units: with the ×2 sizes a wave spawned inside each other)
                const std::int32_t gap = std::max<std::int32_t>(20, 2 * body_reach(kMinionBody, size_pct(m)) + 4);
                m.x = cell_mid(start.first) + (std::int32_t(k % 3) - 1) * gap * kSub;
                m.y = cell_mid(start.second) + (std::int32_t(k / 3) - 1) * gap * kSub;
                const std::int32_t grow = std::int32_t(std::min<std::int64_t>(now_ms / 60'000, 60));  // +2 %/min [X-08]
                static constexpr std::int32_t kHp[] = {47'700, 29'600, 90'000, 150'000};
                static constexpr std::int32_t kAtk[] = {1'200, 2'300, 4'000, 9'000};
                static constexpr std::int32_t kRange[] = {40, 470, 300, 50};
                m.stats.health.base = kHp[std::size_t(m.mtype)] * (100 + 2 * grow) / 100;
                m.stats.attack.base = kAtk[std::size_t(m.mtype)] * (100 + grow) / 100;
                m.stats.move_speed.base = 32'500;
                m.stats.turn_rate.base = 600;
                m.stats.range = kRange[std::size_t(m.mtype)] > 100 ? Range::Ranged : Range::Melee;
                m.hp = m.stats.health.total();
                m.attack_range = hitbox_sys_ == StatSystem::Core ? kRange[std::size_t(m.mtype)]  // [U-724] with a system's circles: its ranges
                                                                 : kMinionRanges[std::size_t(hitbox_sys_) - 1][std::size_t(m.mtype)];
                m.as100 = m.mtype == MinionType::Ranged ? 67 : 125;
                m.sight = rules::kSightMinion;
                m.lane_wp = side == 0 ? 1 : int(path.size()) - 2;
                m.face = dir_of(side == 0 ? 1 : -1, side == 0 ? -1 : 1);
                if (k == 0) brawler_n = 0;
                if (m.mtype == MinionType::Melee) mode_brawler(m, brawler_n);  // [U-691] [sec-modes] hired brawlers take melee places
                if (standard && m.mtype == MinionType::Melee) {
                    standard = false;
                    m.standard_bearer = true;
                    m.name = "Standard Bearer";
                    m.stats.elemental_defence.base = 6'667;  // 40% mitigation under the ordinary defence curve
                }
                mode_minion_spawned(m);                                          // [sec-modes] the Crest of Wrath
                place_on_walkable(spawn_unit(std::move(m)));  // [U-653] (not inside a wall, nor inside the last wave still there)
            }
        }
    }
    smite_wave_spawned(first_id);  // [U-690] (sec-smite) boosted waves, siege beasts, golems
}

// [U-742] does wave n bring a siege minion: every minion.siege_every (else the map's) from wave minion.first_siege; every
// minion.siege2_every from minion.siege2_s; every wave from minion.siege_all_s
bool World::siege_wave(int n) const {
    using K = RuleKey;
    const auto at = [this](K k) { const std::int64_t s = rule_value(k) / 100; return s > 0 && now_ms >= s * 1'000; };
    if (at(K::MinionSiegeAllS)) return true;
    if (const int e2 = rule_value(K::MinionSiege2Every) / 100; e2 > 0 && at(K::MinionSiege2S)) return n % e2 == 0;
    const int every = rule_value(K::MinionSiegeEvery) > 0 ? rule_value(K::MinionSiegeEvery) / 100 : cur_map().minions.siege_every;
    const int first = rule_value(K::MinionFirstSiege) > 0 ? rule_value(K::MinionFirstSiege) / 100 : every;
    return every > 0 && n >= first && (n - first) % every == 0;
}

// LoL-2016-style target choice [U-194]: see MinionPriority in mobs/rules.hpp.
rules::MinionPriority World::minion_priority(const Unit& me, const Unit& enemy) const {
    using P = rules::MinionPriority;
    const std::int64_t help_ms = rule_value(RuleKey::MinionHelpMs) / 100, help_r = rule_value(RuleKey::MinionHelpRange) / 100;  // [U-742]
    const bool focus = enemy.kind == UnitKind::Champion && mode_on(MB::Match) && mode_rules()[MK::MinionFocus];
    if (focus && me.aggro == enemy.id && me.aggro_until > now_ms) return P::ChampionHittingAllyChampion;
    if (enemy.is_structure() || enemy.kind == UnitKind::Inhibitor) {
        // a turret that is hitting one of my allied minions near me
        if (enemy.kind == UnitKind::Turret && now_ms - enemy.last_victim_ms < help_ms)
            if (const Unit* v = find(enemy.last_victim); v && v->team == me.team && v->kind == UnitKind::Minion &&
                                                         dist2(v->ux(), v->uy(), me.ux(), me.uy()) < help_r * help_r)
                return P::TurretHittingAllyMinion;
        return P::Structure;
    }
    if (now_ms - enemy.last_victim_ms < help_ms)
        if (const Unit* v = find(enemy.last_victim); v && v->alive && v->team == me.team && dist2(v->ux(), v->uy(), me.ux(), me.uy()) < help_r * help_r) {
            const bool victim_champ = v->kind == UnitKind::Champion;
            if (focus && victim_champ) return P::ClosestChampion;  // only direct attacks raise a call, never incidental area damage
            if (enemy.kind == UnitKind::Champion) return victim_champ ? P::ChampionHittingAllyChampion : P::ChampionHittingAllyMinion;
            if (enemy.kind == UnitKind::Minion) return victim_champ ? P::MinionHittingAllyChampion : P::MinionHittingAllyMinion;
        }
    if (enemy.kind == UnitKind::Monster && minion_pulls(me, enemy)) return P::ClosestMinion;  // [sec-dota] [U-692] a pulled camp fights my lane
    return enemy.kind == UnitKind::Minion ? P::ClosestMinion : enemy.kind == UnitKind::Champion ? P::ClosestChampion : P::None;
}

// [U-742] the minions part's target order (minion.priority; lower = first): 0 the 7-step list as it is, 1 League V26.10 (a champion
// hitting an allied minion is no step of its own), 2 Dota-like (a hero hitting a hero first, then the closest unit, buildings last), 3
// Smite-like (a god hitting a god first, then buildings, minions, gods)
int World::minion_rank(const Unit& me, const Unit& enemy) const {
    using P = rules::MinionPriority;
    const P p = minion_priority(me, enemy);
    if (p == P::None) return int(P::None);
    const bool building = p == P::Structure || p == P::TurretHittingAllyMinion;
    switch (rule_value(RuleKey::MinionPriority) / 100) {
        case 1: return int(p == P::ChampionHittingAllyMinion ? P::ClosestChampion : p);
        case 2: return p == P::ChampionHittingAllyChampion ? 1 : building ? 8 : 6;
        case 3: return p == P::ChampionHittingAllyChampion ? 1 : building ? 2 : enemy.kind == UnitKind::Champion ? 4 : 3;
        default: return int(p);
    }
}

void World::step_minion(Unit& u) {
    if (u.obj && obj_unit_step(u)) return;  // [U-689] [sec-epic] Shade Mites, the Spirit Charger
    unit_cast_skills(u);  // [U-546]
    const auto& R = rules::kMinion;
    const auto& lane = lane_path(u.lane);
    const bool fire = u.team == Team::FireNation;
    if (u.aggro && mode_on(MB::Match) && mode_rules()[MK::MinionFocus]) {
        const Unit* attacker = find(u.aggro);
        const std::int64_t r = rule_value(RuleKey::MinionHelpRange) / 100;
        if (now_ms < u.aggro_until && attacker && attacker->team != u.team && targetable(*attacker) &&
            dist2(u.ux(), u.uy(), attacker->ux(), attacker->uy()) < r * r && visible_to(u.team, *attacker)) {
            if (u.order.kind != OrderKind::Attack || u.order.target != attacker->id) {
                u.path.clear();
                u.order = {OrderKind::Attack, attacker->id};
            }
            update_attack(u);
            return;
        }
        u.aggro = 0;
        u.order = {};
        u.next_scan_ms = now_ms;
    }

    // 1. choose a target 4× per second; switch only for a strictly more important one [U-194]
    if (now_ms >= u.next_scan_ms) {
        u.next_scan_ms = now_ms + R.retarget_ms;
        const auto in_crest_range = [&](const Unit& target) {
            return u.crest_until > now_ms && edge_gap(u, target) <= u.attack_range;
        };
        Unit* cur = u.order.kind == OrderKind::Attack ? find(u.order.target) : nullptr;
        if (cur && (!targetable(*cur) || !visible_to(u.team, *cur))) cur = nullptr;
        if (cur && !committed_swing(u, *cur)) {
            const bool too_far = dist2(cur->ux(), cur->uy(), u.ux(), u.uy()) > std::int64_t(R.drop_range) * R.drop_range && !in_crest_range(*cur);
            const bool stuck = (u.stuck_ms > 750 || now_ms - u.way_ms > 1'000) && edge_gap(u, *cur) > u.attack_range;  // [U-724][U-758]
            if (too_far || stuck) cur = nullptr;
        }
        int best_pr = cur ? minion_rank(u, *cur) : int(rules::MinionPriority::None);
        std::int64_t best_d = cur ? dist2(cur->ux(), cur->uy(), u.ux(), u.uy()) : INT64_MAX;
        std::uint32_t best = cur ? cur->id : 0;
        const std::int64_t acquire = rule_value(RuleKey::MinionAcquire) / 100;  // [U-742] the minions part's reach
        for (const Unit& o : units) {
            if (!o.alive || o.team == u.team || (o.team == Team::Neutral && !minion_pulls(u, o)) || !targetable(o) || !vulnerable(o)) continue;  // ([sec-dota] pulling)
            const std::int64_t d = dist2(o.ux(), o.uy(), u.ux(), u.uy());
            if ((d > acquire * acquire && !in_crest_range(o)) || !visible_to(u.team, o)) continue;
            const int pr = minion_rank(u, o);
            if (pr < best_pr || (pr == best_pr && !cur && d < best_d)) {
                best_pr = pr;
                best_d = d;
                best = o.id;
            }
        }
        u.order = best ? Order{OrderKind::Attack, best} : Order{};
        if (best) u.path.clear();  // after the fight: a fresh path back to the lane
    }
    if (u.order.kind == OrderKind::Attack) {
        update_attack(u);
        return;
    }

    u.windup_end_ms = 0;
    // 2. walk the lane on the shortest path around turrets / walls [U-196]
    if (u.cap_point) return mode_minion(u);  // [U-691] [sec-modes] a capture point's minion walks to its point
    if (u.lane_wp < 0 || u.lane_wp >= int(lane.size())) return;
    // never walk back to a lane point behind me: if the next one is closer, take it
    const int step = fire ? 1 : -1;
    for (int k = u.lane_wp + step; k >= 0 && k < int(lane.size()); k += step) {
        const CellPt a = lane[std::size_t(u.lane_wp)], b = lane[std::size_t(k)];
        if (dist2(u.ux(), u.uy(), cell_mid(b.first) / kSub, cell_mid(b.second) / kSub) <
            dist2(u.ux(), u.uy(), cell_mid(a.first) / kSub, cell_mid(a.second) / kSub))
            u.lane_wp = k;
        else
            break;
    }
    const CellPt wp = lane[std::size_t(u.lane_wp)];
    const std::int32_t tx = cell_mid(wp.first), ty = cell_mid(wp.second);
    if (dist2(u.ux(), u.uy(), tx / kSub, ty / kSub) < std::int64_t(R.waypoint_reached) * R.waypoint_reached) {
        u.lane_wp += step;
        u.path.clear();
        return;
    }
    if (sidestep(u, tx, ty)) return;  // [U-724] round a column that stopped
    if (u.path_i >= u.path.size() || now_ms - u.repath_ms > R.repath_ms) path_to(u, tx / kSub, ty / kSub);
    follow_path(u);

    // 3. [U-12][U-13] blocked by bending: earth minions clear the way at 1.5 s, fire minions blow it up at 2.5 s
    // [U-383] only a WALL ahead counts (with unit collision a minion often waits behind other units)
    const bool wall_ahead = [&] {
        for (int d = 1; d <= 2; ++d) {
            const int ax = (u.ux() + u.face.x * d * kCellUnits / kOne) / kCellUnits, ay = (u.uy() + u.face.y * d * kCellUnits / kOne) / kCellUnits;
            if (Grid::in_bounds(ax, ay) && (grid.at(ax, ay).wall() != Wall::None || grid.at(ax, ay).has_temp_elevation())) return true;
        }
        return false;
    }();
    if (u.stuck_ms > 0 && wall_ahead) u.blocked_ms += 1'000 / cfg.tick_hz;
    else u.blocked_ms = std::max<std::int64_t>(0, u.blocked_ms - 1'000 / cfg.tick_hz);
    if (u.blocked_ms >= (fire ? 2'500 : 1'500)) {
        u.blocked_ms = 0;
        const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
        bool cleared = false;
        for (CellTimer& t : cell_timers)
            if (std::abs(t.x - cx) <= 4 && std::abs(t.y - cy) <= 4 && (grid.at(t.x, t.y).wall() != Wall::None ||
                                                                          grid.at(t.x, t.y).has_temp_elevation())) {
                t.at_ms = now_ms;
                cleared = true;
            }
        if (!cleared) {  // not a bent wall (a structure, other units): just take a new path
            path_to(u, tx / kSub, ty / kSub);
            return;
        }
        if (fire)  // explosives hurt enemies close by
            for (Unit& o : units)
                if (o.alive && o.team != u.team && o.team != Team::Neutral && !o.is_structure() &&
                    dist2(o.ux(), o.uy(), u.ux(), u.uy()) < 160LL * 160)
                    deal_damage(&u, o, 60, SubElement::Combustion, false, false);
        add_feed(fire ? "Fire minions blew up a wall" : "Earth minions cleared a wall");
    }
}

}  // namespace em
