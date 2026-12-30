// Minions [X-08][U-12][U-13]: waves and lane behaviour.
#include <algorithm>
#include <array>
#include <format>
#include "game/match/layout.hpp"
#include "game/match/dota_rules.hpp"
#include "game/mobs/hitbox_systems.hpp"  // [U-724]
#include "game/mobs/rules.hpp"
#include "game/world.hpp"
#include "game/match/maps.hpp"

namespace em {

namespace {
constexpr std::int32_t cell_mid(int c) { return (c * kCellUnits + kCellUnits / 2) * kSub; }

// Only wave members take these rules. Other minion-kind units include wards,
// capture-point guards and summoned creatures with their own attack logic.
void configure_wave_member(Unit& m) {
    using K = RuleKey;
    struct Keys { K rate, contact, acquire; };
    static constexpr Keys keys[] = {
        {K::MinionMeleeRate, K::MinionMeleeContact, K::MinionMeleeAcquire},
        {K::MinionRangedRate, K::MinionRangedContact, K::MinionRangedAcquire},
        {K::MinionSiegeRate, K::MinionSiegeContact, K::MinionSiegeAcquire},
        {K::MinionSuperRate, K::MinionSuperContact, K::MinionSuperAcquire},
    };
    const auto role = keys[std::size_t(m.mtype)];
    if (const auto speed = rule_value(K::MinionMoveSpeed); speed > 0) m.stats.move_speed.base = speed;
    if (const auto rate = rule_value(role.rate) / 100; rate > 0) {
        m.wave_rate_milli = std::uint16_t(std::max(200, rate));
        m.as100 = (m.wave_rate_milli + 5) / 10;
    }
    m.wave_contact_bp = std::uint16_t(rule_value(role.contact) / 100);
    m.wave_acquire = std::uint16_t(rule_value(role.acquire) / 100);
}

int acquire_range(const Unit& u) {
    return u.wave_acquire ? u.wave_acquire : rule_value(RuleKey::MinionAcquire) / 100;
}

// A structure can already be in reach although its centre is outside
// the scan. Use the same edge test while approaching and while scanning.
constexpr bool structure_in_reach(std::int64_t gap, int attack, std::int64_t scan) {
    return scan > 0 && gap <= attack && gap <= scan;
}

static_assert([] {
    constexpr auto caster = kCircleSizes[0][std::size_t(BodyClass::RangedMinion)].hit;
    constexpr auto core = kCircleSizes[0][std::size_t(BodyClass::Nexus)].hit;
    constexpr int attack = kMinionRanges[0][std::size_t(MinionType::Ranged)];
    constexpr int distance = caster + core + attack;
    constexpr auto gap = edge_gap(Circle{0, 0, caster}, Circle{distance, 0, core});
    return distance > rules::kMinion.drop_range && structure_in_reach(gap, attack, 650) &&
           !structure_in_reach(gap + 1, attack, 650) && !structure_in_reach(gap, attack, 500) &&
           structure_in_reach(500, attack, 500) && !structure_in_reach(0, attack, 0);
}());

// Each side leaves along its own end of the lane. Scale before normalising
// to keep adjacent diagonal cells accurate under integer square root.
constexpr Dir lane_heading(const auto& lane, int step) {
    const auto first = step > 0 ? lane.front() : lane.back();
    for (int i = step > 0 ? 1 : int(lane.size()) - 2; i >= 0 && i < int(lane.size()); i += step) {
        const auto next = lane[std::size_t(i)];
        if (next != first) return dir_of(cell_mid(next.first) - cell_mid(first.first), cell_mid(next.second) - cell_mid(first.second));
    }
    return {step * kOne, 0};
}

// One role per rank. Centre short ranks (including a lone siege unit)
// and space consecutive ranks by the sum of their walking radii.
constexpr void form_wave(std::size_t count, auto role, auto radius, auto place) {
    int depth = 0, previous = 0;
    for (std::size_t i = 0; i < count;) {
        std::size_t end = i + 1;
        int r = radius(i);
        while (end < count && end - i < 3 && role(end) == role(i)) {
            r = std::max(r, radius(end));
            ++end;
        }
        if (i) depth += previous + r + 4;
        else if (end < count) depth = -(2 * r + 4);
        for (std::size_t j = i; j < end; ++j)
            place(j, -depth, (2 * int(j - i) + 1 - int(end - i)) * (r + 2));
        previous = r;
        i = end;
    }
}

// A short or repeated waypoint consumes no simulation tick. After combat
// skip points that were overtaken and invalidate the old path in the caller.
constexpr int lane_target(const auto& lane, int wp, int step, int x, int y) {
    const auto valid = [&](int i) { return i >= 0 && i < int(lane.size()); };
    const auto distance = [&](int i) {
        const auto [cx, cy] = lane[std::size_t(i)];
        return dist2(x, y, cell_mid(cx) / kSub, cell_mid(cy) / kSub);
    };
    constexpr std::int64_t reach = rules::kMinion.waypoint_reached;
    while (valid(wp)) {
        const auto d = distance(wp);
        if (d >= reach * reach && (!valid(wp + step) || distance(wp + step) >= d)) break;
        wp += step;
    }
    return wp;
}

static_assert([] {
    constexpr CellPt route[] = {{1, 1}, {1, 1}, {2, 1}, {10, 1}, {10, 12}};
    constexpr auto lane = std::to_array(route);
    if (lane_heading(lane, 1).x != kOne || lane_heading(lane, -1).y != -kOne) return false;
    if (lane_target(lane, 1, 1, 48, 48) != 3 || lane_target(lane, 3, -1, 48, 48) != -1 ||
        lane_target(lane, 1, 1, 336, 240) != 4 || lane_target(lane, 3, 1, 48, 48) != 3) return false;
    constexpr auto diagonal = std::array<CellPt, 2>{{{10, 10}, {11, 11}}};
    const Dir a = lane_heading(diagonal, 1), b = lane_heading(diagonal, -1);
    if (a.x != a.y || a.x <= 0 || a.x != -b.x || a.y != -b.y || a.x > 11590) return false;
    constexpr int roles[] = {0, 0, 0, 2, 1, 1};
    std::array<CellPt, 6> slots{};
    form_wave(slots.size(), [&](auto i) { return roles[i]; }, [&](auto i) { return roles[i] == 2 ? 56 : 36; },
              [&](auto i, int fwd, int side) { slots[i] = {fwd, side}; });
    return slots == std::array<CellPt, 6>{{{76, -76}, {76, 0}, {76, 76}, {-20, 0}, {-116, -38}, {-116, 38}}};
}());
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
            if (path.size() < 2) continue;
            const auto first_unit = units.size();
            const Dir heading = lane_heading(path, side == 0 ? 1 : -1);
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
                m.face = heading;
                if (k == 0) brawler_n = 0;
                if (m.mtype == MinionType::Melee) mode_brawler(m, brawler_n);  // [U-691] [sec-modes] hired brawlers take melee places
                if (m.mtype == types[k]) configure_wave_member(m);
                if (standard && m.mtype == MinionType::Melee) {
                    standard = false;
                    m.standard_bearer = true;
                    m.name = "Standard Bearer";
                    m.stats.elemental_defence.base = 6'667;  // 40% mitigation under the ordinary defence curve
                }
                mode_minion_spawned(m);                                          // [sec-modes] the Crest of Wrath
                spawn_unit(std::move(m));
            }
            // Only spawn_unit knows the final walking bodies (system, brawler, creator tweaks).
            const auto member = [&](std::size_t i) -> Unit& { return units[first_unit + i]; };
            const auto spacing = [&](std::size_t i) {
                const Unit& u = member(i);
                // Core collision boxes can be deliberately smaller than the visible body.
                return std::max(move_reach(u), u.move_body ? 8 : reach_of(u));
            };
            form_wave(types.size(), [&](auto i) { return member(i).mtype; }, spacing,
                      [&](auto i, int fwd, int lateral) {
                          member(i).x = cell_mid(start.first) + rot_x(heading, fwd * kSub, lateral * kSub);
                          member(i).y = cell_mid(start.second) + rot_y(heading, fwd * kSub, lateral * kSub);
                      });
            for (std::size_t i = 0; i < types.size(); ++i) place_on_walkable(member(i));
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
    // Damage records include buildings. A siege hit is not a call for
    // help from an allied minion.
    if (now_ms - enemy.last_victim_ms < help_ms)
        if (const Unit* v = find(enemy.last_victim); v && v->alive && v->team == me.team &&
            (v->kind == UnitKind::Champion || v->kind == UnitKind::Minion) && dist2(v->ux(), v->uy(), me.ux(), me.uy()) < help_r * help_r) {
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
    // A chase path and its choice of flank belong to one target. Keep them
    // across scans, but never follow them back to the lane after a fight.
    const auto reset_route = [&] {
        u.path.clear();
        u.path_i = 0;
        u.path_pending = false;
        u.slot_ms = u.side_until = 0;
    };
    const auto attack = [&](std::uint32_t id) {
        if (u.order.kind != OrderKind::Attack || u.order.target != id) {
            reset_route();
            u.order = {OrderKind::Attack, id};
        }
        update_attack(u);
        if (u.order.kind != OrderKind::Attack) reset_route();  // lost between scans
    };
    if (u.aggro && mode_on(MB::Match) && mode_rules()[MK::MinionFocus]) {
        const Unit* attacker = find(u.aggro);
        const std::int64_t r = rule_value(RuleKey::MinionHelpRange) / 100;
        if (now_ms < u.aggro_until && attacker && attacker->team != u.team && targetable(*attacker) &&
            dist2(u.ux(), u.uy(), attacker->ux(), attacker->uy()) < r * r && visible_to(u.team, *attacker)) {
            return attack(attacker->id);
        }
        u.aggro = 0;
        reset_route();
        u.order = {};
        u.next_scan_ms = now_ms;
    }

    // 1. choose a target 4× per second; switch only for a strictly more important one [U-194]
    if (now_ms >= u.next_scan_ms) {
        u.next_scan_ms = now_ms + R.retarget_ms;
        // Mobile units keep the centre test. The Crest grants its full reach.
        const auto in_reach = [&](const Unit& target, std::int64_t radius) {
            if (u.crest_until > now_ms) return edge_gap(u, target) <= u.attack_range;
            return target.is_structure() && structure_in_reach(edge_gap(u, target), u.attack_range, radius);
        };
        Unit* cur = u.order.kind == OrderKind::Attack ? find(u.order.target) : nullptr;
        if (cur && (!targetable(*cur) || !visible_to(u.team, *cur) || !vulnerable(*cur))) cur = nullptr;
        if (cur && !committed_swing(u, *cur)) {
            const bool too_far = dist2(cur->ux(), cur->uy(), u.ux(), u.uy()) > std::int64_t(R.drop_range) * R.drop_range && !in_reach(*cur, R.drop_range);
            const bool stuck = (u.stuck_ms > 750 || now_ms - u.way_ms > 1'000) && edge_gap(u, *cur) > u.attack_range;  // [U-724][U-758]
            if (too_far || stuck) cur = nullptr;
        }
        int best_pr = cur ? minion_rank(u, *cur) : int(rules::MinionPriority::None);
        if (best_pr == int(rules::MinionPriority::None)) cur = nullptr;
        std::int64_t best_d = cur ? dist2(cur->ux(), cur->uy(), u.ux(), u.uy()) : INT64_MAX;
        std::uint32_t best = cur ? cur->id : 0;
        const std::int64_t acquire = acquire_range(u);
        for (const Unit& o : units) {
            if (!o.alive || o.team == u.team || (o.team == Team::Neutral && !minion_pulls(u, o)) || !targetable(o)) continue;  // ([sec-dota] pulling)
            const std::int64_t d = dist2(o.ux(), o.uy(), u.ux(), u.uy());
            if ((d > acquire * acquire && !in_reach(o, acquire)) || !visible_to(u.team, o) || !vulnerable(o)) continue;
            const int pr = minion_rank(u, o);
            if (pr == int(rules::MinionPriority::None)) continue;
            if (pr < best_pr || (pr == best_pr && !cur && d < best_d)) {
                best_pr = pr;
                best_d = d;
                best = o.id;
            }
        }
        if (best) return attack(best);
        if (u.order.kind == OrderKind::Attack) reset_route();
        u.order = {};
    }
    if (u.order.kind == OrderKind::Attack) return attack(u.order.target);

    u.windup_end_ms = 0;
    // 2. walk the lane on the shortest path around turrets / walls [U-196]
    if (u.cap_point) return mode_minion(u);  // [U-691] [sec-modes] a capture point's minion walks to its point
    const int next = lane_target(lane, u.lane_wp, fire ? 1 : -1, u.ux(), u.uy());
    if (next != u.lane_wp) {
        u.lane_wp = next;
        u.path.clear();
    }
    std::int32_t tx, ty;
    if (next >= 0 && next < int(lane.size())) {
        const CellPt wp = lane[std::size_t(next)];
        tx = cell_mid(wp.first), ty = cell_mid(wp.second);
    } else {
        // A lane ends at the opposing wave spawn. Its core can be well
        // outside acquisition range. Walk to the next surviving defence,
        // keeping ordinary vision, targeting, collision and attack checks.
        if (lane.empty() || (fire ? next != int(lane.size()) : next != -1) ||
            (!fire && u.team != Team::EarthNation)) return;
        const Team enemy = fire ? Team::EarthNation : Team::FireNation;
        const Unit* goal = nullptr;
        int tier = 7;
        std::int64_t nearest = INT64_MAX;
        for (const Unit& s : units) {
            if (s.team != enemy || !s.alive || !s.is_structure()) continue;
            const bool guard = s.kind == UnitKind::Turret && s.tier == 4;
            if (s.kind != UnitKind::Nexus && !guard && s.lane != u.lane) continue;
            const int rank = s.kind == UnitKind::Nexus ? 6 : guard ? 5 : s.kind == UnitKind::Inhibitor ? 4 : s.tier;
            const auto distance = dist2(s.ux(), s.uy(), u.ux(), u.uy());
            if (rank < tier || (rank == tier && distance < nearest)) {
                goal = &s;
                tier = rank;
                nearest = distance;
            }
        }
        if (!goal) return;
        const std::int64_t scan = acquire_range(u);
        if (!scan || structure_in_reach(edge_gap(u, *goal), u.attack_range, scan)) return;
        tx = goal->x, ty = goal->y;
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
