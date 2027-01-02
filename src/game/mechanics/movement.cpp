// Movement: orders, walking with turn rate [U-74][X-88], paths [X-09], channels [X-54][X-87], respawn.
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include "game/match/dota_rules.hpp"
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/mechanics/pathfind.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/world.hpp"
#include "game/mechanics/cc_canister.hpp"
#include "game/mechanics/growth.hpp"
#include "game/loadout/insight.hpp"
#include "game/loadout/domination.hpp"
#include "game/loadout/sorcery.hpp"
#include "game/loadout/resolve.hpp"
#include "game/loadout/classic_hooks.hpp"
#include "game/loadout/reforged.hpp"

namespace em {

std::int32_t World::move_speed_sub(const Unit& u) const {
    // [U-219] move speed = (base + flat bonus) × (100 % + bonus %) × statuses (slows / hastes / swimming)
    std::int64_t ms100 = u.stats.move_speed.total();
    if (u.item_state[kBootsSlot] && u.items[kBootsSlot] >= 0 && u.phase_until > now_ms &&
        u.phase_until == u.item_stack[kBootsSlot].next_ms && kItems[std::size_t(u.items[kBootsSlot])].league_id == 223005) {
        const int x = Grid::to_cell(u.ux()), y = Grid::to_cell(u.uy());
        if (Grid::in_bounds(x, y)) {
            const Cell cell = grid.at(x, y);
            if (!cell.temp_walkable() && (cell.wall() != Wall::None || cell.walk() == Walk::FlyOnly ||
                (cell.walk() == Walk::Blocked && cell.surface() != Surface::DeepWater))) ms100 += 30'000;
        }
    }
    const auto* passive = u.kind == UnitKind::Champion && !u.st.has(StatusKind::Break)
                              ? u.skill[std::size_t(Slot::P)] : nullptr;
    if (passive && passive->proc_speed_decay_ms && u.passive_speed_until > now_ms) {
        const int speed = passive->proc_speed + SkillDef::level_gain(passive->proc_speed_growth, u.level);
        ms100 += (u.passive_speed_until - now_ms) * speed * 100 / passive->proc_speed_decay_ms;
    }
    if (u.st.has(StatusKind::Polymorph)) ms100 = std::max<std::int64_t>(10'000, ms100 - 6'000);  // [U-484] LoL polymorph: −60 base speed
    ms100 = ms100 * (10'000 + u.stats.move_speed_pct) / 10'000;
    if (passive && passive->innate == Innate::RockSurf)
        ms100 += ms100 * u.rock_surf.charge_ms * growth::surf_pct(u.level) / 100'000;
    ms100 = ms100 * u.st.move_speed_pct() / 100;
    if (passive && passive->speed_amp_pct && ms100 > u.stats.move_speed.base) {
        const int pct = passive->speed_amp_pct + SkillDef::level_gain(passive->speed_amp_growth, u.level);
        ms100 += (ms100 - u.stats.move_speed.base) * pct / 100;
    }
    if (passive && passive->tower_haste_pct && passive->radius > 0) {
        for (const Unit& tower : units) {
            if (!tower.alive || tower.team != u.team || tower.kind != UnitKind::Turret) continue;
            if (dist2(u.ux(), u.uy(), tower.ux(), tower.uy()) > std::int64_t(passive->radius) * passive->radius) continue;
            ms100 += ms100 * passive->tower_haste_pct / 100;
            break;
        }
    }
    if (const std::int32_t hg = homeguard_pct(u); hg > 0) ms100 = ms100 * (10'000 + hg) / 10'000;  // [U-742] the homeguard, the Deathguard
    if (u.inspiration_state.predator_until > now_ms) ms100 = ms100 * 145 / 100;
    if (u.loadout.league.era >= 2) ms100 = sorcery::speed(*this, u, ms100);
    if (u.surf_until > now_ms) ms100 = ms100 * 165 / 100;  // [U-556] on your own ice
    if (const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;  // [U-527] the mud of a swamp
        Grid::in_bounds(cx, cy) && grid.at(cx, cy).surface() == Surface::Mud && !u.flying() && !u.st.has(StatusKind::WaterRide))
        ms100 = ms100 * (100 - elements::kMudGroundSlowPct) / 100;
    if (u.st.has(StatusKind::Hex)) ms100 = std::min<std::int64_t>(ms100, 14'000);  // [U-476] a critter crawls
    ms100 += std::int64_t(night_speed(u)) * 100;  // [sec-dota] [U-692] faster at night (7.33; dota_world.cpp)
    if (u.casting && u.cast.slot < std::uint8_t(Slot::Count)) {
        const SkillDef* d = u.cast.combo ? combo_def(u, u.cast.combo) : u.skill[u.cast.slot];  // [U-579]
        if (d && d->move == CastMove::Slowed) ms100 /= 2;  // [U-53]
    }
    return std::int32_t(ms100 * kSub / 100 / cfg.tick_hz);
}

// [U-74] Turn at most `turn_rate` per tick; Q14 small-angle rotation (cos ≈ 1 − a²/2, sin ≈ a − a³/6).
// [U-715] the turn system (turn.system): League-like and Smite-like units face at once (no turn rate); Dota-like ones turn at Dota's
// rates (a champion's own: recompute_stats; lane creeps 0.5, neutrals 0.9, Roshan and towers 1.0 radians a 0.03 s)
void World::turn_towards(Unit& u, Dir want) {
    if (turn_sys_ == StatSystem::League || turn_sys_ == StatSystem::Smite) {
        u.face = want;
        return;
    }
    const std::int32_t rate = turn_sys_ != StatSystem::Dota || u.kind == UnitKind::Champion ? u.stats.turn_rate.total()
                              : dota_turn_rate(u.kind == UnitKind::Minion ? 50 : u.kind == UnitKind::Monster ? 90 : 100);
    const std::int64_t a = 102'944LL * rate / (100LL * cfg.tick_hz);  // Q14 radians per tick
    const std::int64_t c = kOne - a * a / (2 * kOne);
    const std::int64_t sn = a - a * a / kOne * a / (6 * kOne);
    const std::int64_t dot = (std::int64_t(u.face.x) * want.x + std::int64_t(u.face.y) * want.y) / kOne;
    if (dot >= c) {
        u.face = want;
        return;
    }
    const std::int64_t cross = std::int64_t(u.face.x) * want.y - std::int64_t(u.face.y) * want.x;
    const std::int64_t s = cross >= 0 ? sn : -sn;
    const std::int64_t nx = (u.face.x * c - u.face.y * s) / kOne;
    const std::int64_t ny = (u.face.x * s + u.face.y * c) / kOne;
    u.face = dir_of(nx, ny);
}

// [U-724] a minion that chases a target out of its reach walks to a FREE place around the target, at about half its reach from the
// target's edge: the way from the target to the minion first, then 22.5° steps to either side (up to 90°) — so a wave at a turret
// spreads round it instead of queueing behind the first minions (they stood there, out of reach, for the whole fight). The place is
// chosen again every 400 ms (it moves with the target); none free: straight at it, as before.
void World::chase_step(Unit& u, const Unit& t) {
    if (sidestep(u, t.x, t.y)) return;
    const std::int32_t ring = reach_of(t) + reach_of(u) + u.attack_range / 2;
    auto spot = [&](int d) { return std::pair{t.ux() + kDirs[std::size_t(d) & 63].x * ring / kOne, t.uy() + kDirs[std::size_t(d) & 63].y * ring / kOne}; };
    if (now_ms >= u.slot_ms) {
        u.slot_ms = now_ms + 400;
        const std::int64_t dx = std::int64_t(u.ux()) - t.ux(), dy = std::int64_t(u.uy()) - t.uy();
        int base = 0;
        std::int64_t best = INT64_MIN;
        for (int i = 0; i < 64; ++i)
            if (const std::int64_t d = dx * kDirs[i].x + dy * kDirs[i].y; d > best) best = d, base = i;
        const std::int64_t mine = move_reach(u);
        auto free_at = [&](std::int32_t px, std::int32_t py) {
            for (const Unit& o : units) {
                if (&o == &u || &o == &t || !o.alive || o.flying() || o.ride_on || o.is_structure() || !(collide_mask(u) & o.collide & kCollUnit)) continue;  // ([avl-b6] E5)
                const std::int64_t rr = mine + move_reach(o);
                if (dist2(px, py, o.ux(), o.uy()) < rr * rr) return false;
            }
            return walkable_at(u, px * kSub, py * kSub);
        };
        u.slot_dir = std::uint8_t(base);
        for (const int off : {0, 4, -4, 8, -8, 12, -12, 16, -16})
            if (const auto [px, py] = spot(base + off); free_at(px, py)) {
                u.slot_dir = std::uint8_t((base + off) & 63);
                break;
            }
    }
    const auto [px, py] = spot(u.slot_dir);
    if (!way_clear(u, std::clamp(px, 0, kMapUnits - 1), std::clamp(py, 0, kMapUnits - 1), t.ux(), t.uy())) return chase(u, t, ring);  // [U-758] a wall between: a path
    u.path.clear(), u.path_i = 0;
    move_towards(u, std::clamp(px, 0, kMapUnits - 1) * kSub, std::clamp(py, 0, kMapUnits - 1) * kSub, move_speed_sub(u));
}

// [U-724] a minion blocked for a quarter of a second by other bodies (a column behind a minion that stopped to fight, wedged between two
// touching allies: every slide of move_towards ran into one of them) steps aside for 0.4 s: the first way, 45° … 135° off its own to
// either side, where a body fits two body widths away; then it walks on as before
bool World::sidestep(Unit& u, std::int32_t tx, std::int32_t ty) {
    auto go = [&] {
        const Dir d = kDirs[u.side_dir & 63];
        move_towards(u, std::clamp(u.ux() + d.x * 64 / kOne, 0, kMapUnits - 1) * kSub, std::clamp(u.uy() + d.y * 64 / kOne, 0, kMapUnits - 1) * kSub, move_speed_sub(u));
    };
    if (now_ms < u.side_until) return go(), true;
    if (u.stuck_ms <= 250 && (u.walk_tick + 1 < tick || now_ms - u.way_ms <= 400)) return false;  // ([U-758] or walking with no headway: it slid to and fro)
    const std::int64_t dx = std::int64_t(tx) - u.x, dy = std::int64_t(ty) - u.y;
    int base = 0;
    std::int64_t best = INT64_MIN;
    for (int i = 0; i < 64; ++i)
        if (const std::int64_t d = dx / kSub * kDirs[i].x + dy / kSub * kDirs[i].y; d > best) best = d, base = i;
    const std::int64_t mine = move_reach(u);
    for (const int off : {8, -8, 12, -12, 16, -16, 20, -20, 24, -24}) {
        const Dir d = kDirs[std::size_t(base + off) & 63];
        const std::int32_t px = u.ux() + std::int32_t(d.x * 2 * mine / kOne), py = u.uy() + std::int32_t(d.y * 2 * mine / kOne);
        bool free = px >= 0 && py >= 0 && px < kMapUnits && py < kMapUnits;
        for (const Unit& o : units) {
            if (!free) break;
            if (&o == &u || !o.alive || o.flying() || o.ride_on || o.is_structure() || !(collide_mask(u) & o.collide & kCollUnit)) continue;  // ([avl-b6] E5)
            const std::int64_t rr = mine + move_reach(o);
            free = dist2(px, py, o.ux(), o.uy()) >= rr * rr;
        }
        // A free endpoint can lie beyond a projecting corner. Check the
        // intervening ground from the actual sub-cell position before
        // committing to this direction for 400 ms. Units can move meanwhile.
        if (!free || !walkable_at(u, px * kSub, py * kSub) || !keeps_dry(u, px * kSub, py * kSub)) continue;
        for (std::int64_t along = 2; along < 2 * mine; along += kCellUnits / 4) {
            const auto x = u.x + std::int32_t(d.x * along * kSub / kOne);
            const auto y = u.y + std::int32_t(d.y * along * kSub / kOne);
            if (!walkable_at(u, x, y, kCollUnit) || !keeps_dry(u, x, y)) {
                free = false;
                break;
            }
        }
        if (free) {
            u.side_dir = std::uint8_t((base + off) & 63), u.side_until = now_ms + 400;
            go();
            return true;
        }
    }
    return false;
}

// [U-715] Dota-like units act only when facing within 11.5° of the way (cos 11.5° = 0.98: the Dota 2 blog, 2015); ours within 60°
std::int64_t World::face_min() const { return turn_sys_ == StatSystem::Dota ? 16'055 : kOne / 2; }

// [U-651] a minion never goes from dry ground into water (shallow or deep): not walking, not after a target, not pushed
bool World::keeps_dry(const Unit& u, std::int32_t xs, std::int32_t ys) const {
    if (u.kind != UnitKind::Minion) return true;
    const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits, nx = xs / kSub / kCellUnits, ny = ys / kSub / kCellUnits;
    return !Grid::in_bounds(cx, cy) || !Grid::in_bounds(nx, ny) || is_water(grid.at(cx, cy).surface()) || !is_water(grid.at(nx, ny).surface());
}

void World::move_towards(Unit& u, std::int32_t tx, std::int32_t ty, std::int32_t speed) {
    const std::int64_t dx = std::int64_t(tx) - u.x, dy = std::int64_t(ty) - u.y;
    const std::int64_t d = isqrt(dx * dx + dy * dy);
    if (d == 0 || speed <= 0) return;
    if (u.loadout.league.era>=2) speed=insight::approach(*this,u,tx,ty,speed);
    const Dir want = dir_of(dx, dy);
    // [U-758] headway: a walk that starts now, or that got kHeadwayUnits on, counts again from here (World::no_headway)
    if ((u.walk_tick != tick && u.walk_tick + 1 != tick) || dist2(u.ux(), u.uy(), u.way_x, u.way_y) > std::int64_t(kHeadwayUnits) * kHeadwayUnits)
        u.way_x = u.ux(), u.way_y = u.uy(), u.way_ms = now_ms;
    u.walk_tick = tick, u.walk_dir = want;  // ([U-758] the stuck measure too)
    // [U-758] held fast for long (two allies walking into each other in a narrow place, a column wedged in a gap: they stood there for the
    // rest of the match): it walks through its allies' bodies for a moment
    if (u.stuck_ms > 1'000 || now_ms - u.way_ms > 1'500) u.pass_allies_until = now_ms + 400;
    turn_towards(u, want);
    // [U-74] must face roughly the way (within 60°; [U-715] Dota-like 11.5°) before walking
    if ((std::int64_t(u.face.x) * want.x + std::int64_t(u.face.y) * want.y) / kOne < face_min()) return;
    const std::int64_t step = std::min<std::int64_t>(speed, d);
    const std::int32_t nx = u.x + std::int32_t(dx * step / d), ny = u.y + std::int32_t(dy * step / d);
    auto ok = [&](std::int32_t x, std::int32_t y) { return walkable_at(u, x, y) && keeps_dry(u, x, y); };  // [U-651]
    bool moved = false;
    if (ok(nx, ny)) {
        u.x = nx;
        u.y = ny;
        moved = true;
    } else {
        // [X-94] slide along what is in the way. [U-758] the smallest turn off the way that is free (22.5° steps, up to 90°), on the side
        // it slid to last time first: the body glides along a wall or round a body (it pushed into a wall corner on the axis steps, and
        // the ±45° tries swapped sides from tick to tick: it shook in place)
        for (int a = 4; a <= 16 && !moved; a += 4)
            for (const int side : {int(u.slide_side), -int(u.slide_side)}) {
                const Dir r = kDirs[std::size_t(64 + side * a) & 63];
                const std::int64_t rx = (std::int64_t(want.x) * r.x - std::int64_t(want.y) * r.y) / kOne;
                const std::int64_t ry = (std::int64_t(want.x) * r.y + std::int64_t(want.y) * r.x) / kOne;
                const std::int32_t sx = u.x + std::int32_t(rx * step / kOne), sy = u.y + std::int32_t(ry * step / kOne);
                if (ok(sx, sy)) {
                    u.x = sx, u.y = sy, moved = true;
                    u.slide_side = std::int8_t(side);
                    break;
                }
            }
    }
    if (moved) {
        u.moving = true;
        u.last_move_ms = now_ms;
        u.walk_phase += std::int32_t(step * 1024 / (90 * kSub));  // one step cycle per 90 units
        u.stuck_ms = 0;
    } else {
        u.stuck_ms += 1'000 / cfg.tick_hz;
    }
}

// [U-758] the stuck measure (sim tool): after the units' step, who wanted to walk but has not got kStuckSpan away from where it was
// kStuckMs ago; what holds it is looked for one step ahead on its way (the walking body there: walls, trees, cliffs, structures, units;
// a minion's dry ground)
void World::measure_stuck() {
    for (Unit& u : units) {
        const std::size_t who = u.kind == UnitKind::Champion ? 0 : u.kind == UnitKind::Monster || u.kind == UnitKind::Boss ? 2
                                : u.kind == UnitKind::Minion && !u.master && !u.still && !u.ward && !u.clone ? 1 : 3;
        const bool wants = u.alive && u.walk_tick == tick && !u.is_structure() && u.kind != UnitKind::Inhibitor;
        stuck.walking[who] += wants;
        if (!wants || u.head_ms == 0 || dist2(u.ux(), u.uy(), u.head_x, u.head_y) > std::int64_t(kStuckSpan) * kStuckSpan) {
            u.head_x = u.ux(), u.head_y = u.uy(), u.head_ms = now_ms;
            continue;
        }
        if (now_ms - u.head_ms <= kStuckMs) continue;
        if (std::int64_t((tick - 1) * 1'000 / cfg.tick_hz) - u.head_ms <= kStuckMs) ++stuck.spells[who];  // (it passed kStuckMs this tick)
        stuck.longest_ms[who] = std::max(stuck.longest_ms[who], now_ms - u.head_ms);
        std::uint8_t what = 0;
        const std::int32_t ax = u.x + u.walk_dir.x * 16 / kOne * kSub, ay = u.y + u.walk_dir.y * 16 / kOne * kSub;
        (void)body_violations(u, ax, ay, 0, false, &what);
        const StuckWhy why = what & kBlockStructure ? StuckWhy::Structure : what & kBlockUnits ? StuckWhy::Units : what & kBlockTree ? StuckWhy::Tree
                             : what & kBlockCliff ? StuckWhy::Cliff : what & kBlockWall ? StuckWhy::Wall
                             : !keeps_dry(u, ax, ay) ? StuckWhy::Water : StuckWhy::Nothing;
        ++stuck.ticks[who][std::size_t(why)];
        ++stuck.where[std::uint32_t(u.uy() / kCellUnits / 8 * 64 + u.ux() / kCellUnits / 8)][std::size_t(why)];
    }
}

// [U-629] how many cells a body may reach past its own for the path search (the clearance map counts up to 7; it was 3: bodies
// ×3 then took passes they could not fit through)
constexpr int kMaxBodyCells = 6;

// [U-582] champions walk around the bodies of units they cannot walk through, like around walls (a unit that may pass
// through units — a ghost dash, no unit collision — does not). Only units near me count: far ones move on before I am there.
// The unit I walk to (its body holds the goal: an attack, a click on it) is never in the way.
bool World::body_in_my_way(const Unit& u, const Unit& o, std::int32_t gx, std::int32_t gy) const {
    constexpr std::int64_t kNear = 900;
    if (&o == &u || !o.alive || o.is_structure() || o.kind == UnitKind::Inhibitor || o.flying() || o.ride_on || !targetable(o)) return false;  // (structures: in the clearance map; [avl-b6] E5 a passenger)
    if (!(collide_mask(u) & o.collide & kCollUnit) || dist2(o.ux(), o.uy(), u.ux(), u.uy()) > kNear * kNear) return false;
    const std::int64_t rr = move_reach(o) + move_reach(u);
    return dist2(o.ux(), o.uy(), gx, gy) > rr * rr;
}

// Only enemy formations currently standing need to enter this unit's path search.
static bool formation_blocks(const Effect& wall, Team team, std::int64_t now) {
    return wall.kind == FxKind::Wave && wall.visual_only && wall.team != team && !wall.dead &&
           wall.def && wall.def->wave_wall_ms && now < wall.end_ms;
}

// [U-582] those bodies stamped into the clearance map for one search (cell → 0, around it → the distance, like walls);
// `undo` holds the old values to put back
void World::stamp_bodies(const Unit& u, std::int32_t gx, std::int32_t gy, std::vector<std::pair<std::uint32_t, std::uint8_t>>& undo) {
    if (u.kind != UnitKind::Champion || u.flying() || !(collide_mask(u) & kCollUnit)) return;
    for (const Unit& o : units) {
        if (!body_in_my_way(u, o, gx, gy)) continue;
        const int cx = o.ux() / kCellUnits, cy = o.uy() / kCellUnits, rb = int(move_reach(o) / kCellUnits);
        for (int y = cy - rb - 4; y <= cy + rb + 4; ++y)
            for (int x = cx - rb - 4; x <= cx + rb + 4; ++x) {
                if (!Grid::in_bounds(x, y)) continue;
                const int v = std::max(0, std::max(std::abs(x - cx), std::abs(y - cy)) - rb);
                const std::uint32_t i = std::uint32_t(y) * kGridSize + std::uint32_t(x);
                if (clearance[i] <= v) continue;
                undo.push_back({i, clearance[i]});
                clearance[i] = std::uint8_t(v);
            }
    }
}

int World::body_cells(const Unit& u) const { return std::min(kMaxBodyCells, int((move_reach(u) + kCellUnits / 2) / kCellUnits)); }

// [U-357] the straight way keeps the whole body clear (clearance > the body's cells, from my cell); [U-582] a champion's also no body it
// walks round (body_in_my_way of the walk to gx, gy: the path went round it)
bool World::way_clear(const Unit& u, std::int32_t x, std::int32_t y, std::int32_t gx, std::int32_t gy) const {
    if (u.flying()) return true;
    if (clearance.empty()) return false;
    const int nx = std::clamp(x / kCellUnits, 0, kGridSize - 1), ny = std::clamp(y / kCellUnits, 0, kGridSize - 1);
    if (!line_walkable(grid, u.ux() / kCellUnits, u.uy() / kCellUnits, nx, ny, clearance.data(), body_cells(u), u.kind == UnitKind::Minion)) return false;  // ([U-651])
    // Path smoothing must not cut back across a wall that A* routed around.
    if (collide_mask(u) & kCollWall)
        for (const auto& wall : fx) {
            if (!formation_blocks(wall,u.team,now_ms)) continue;
            const auto poly = script_poly(script_of(wall));
            const int dx = x-u.ux(), dy = y-u.uy();
            const int n = 1 + std::max(std::abs(dx),std::abs(dy))/(kCellUnits/2);
            const int radius = move_reach(u);
            for (int i=1; i<=n; ++i)
                if (touches(poly,Circle{u.ux()+dx*i/n,u.uy()+dy*i/n,radius})) return false;
        }
    if (u.kind != UnitKind::Champion) return true;
    const std::int64_t ax = u.ux(), ay = u.uy(), bx = x, by = y;
    const std::int64_t len2 = std::max<std::int64_t>(1, (bx - ax) * (bx - ax) + (by - ay) * (by - ay));
    for (const Unit& o : units) {
        if (!body_in_my_way(u, o, gx, gy)) continue;
        const std::int64_t t = std::clamp<std::int64_t>(((o.ux() - ax) * (bx - ax) + (o.uy() - ay) * (by - ay)) * 1'024 / len2, 0, 1'024);
        const std::int64_t px = ax + (bx - ax) * t / 1'024, py = ay + (by - ay) * t / 1'024;
        const std::int64_t rr = move_reach(o) + move_reach(u);
        if (dist2(std::int32_t(px), std::int32_t(py), o.ux(), o.uy()) < rr * rr) return false;
    }
    return true;
}

void World::path_to(Unit& u, std::int32_t tx, std::int32_t ty) {
    u.path_pending = false;
    u.path.clear();
    u.path_i = 0;
    const int sx = u.ux() / kCellUnits, sy = u.uy() / kCellUnits;
    int gx = std::clamp(tx / kCellUnits, 0, kGridSize - 1), gy = std::clamp(ty / kCellUnits, 0, kGridSize - 1);
    // [U-592] at most one build a tick: skills changing the ground between the units' searches rebuilt the whole map (~7 ms)
    // again for each search (50 ms ticks in fights); a map one tick old is fine (walking itself still tests the real ground)
    if (clearance.empty() || (clearance_dirty && clearance_tick_ != tick)) rebuild_collision_maps();
    // [X-94] the body must fit: k = cells the body reaches past its own cell
    const int k = body_cells(u);
    // [U-582] the bodies in my way, for this search only (put back when it ends; a search that finds no way around
    // them tries once more without them)
    struct Unstamp {
        std::vector<std::uint8_t>& clr;
        std::vector<std::pair<std::uint32_t, std::uint8_t>> undo;
        void put_back() {
            for (auto it = undo.rbegin(); it != undo.rend(); ++it) clr[it->first] = it->second;
            undo.clear();
        }
        ~Unstamp() { put_back(); }
    } bodies{clearance, {}};
    // Stamp enemy formations before resolving a blocked destination. Keep
    // these stamps through the fallback search that ignores moving bodies.
    Unstamp walls{clearance,{}};
    if (collide_mask(u) & kCollWall)
        for (const auto& wall : fx) {
            if (!formation_blocks(wall,u.team,now_ms)) continue;
            const auto poly = script_poly(script_of(wall));
            const int radius = move_reach(u)+kCellUnits/2;
            const int extent = wall.width/2+wall.radius+radius;
            const int x0 = std::max(0,(wall.ux()-extent)/kCellUnits);
            const int x1 = std::min(kGridSize-1,(wall.ux()+extent)/kCellUnits);
            const int y0 = std::max(0,(wall.uy()-extent)/kCellUnits);
            const int y1 = std::min(kGridSize-1,(wall.uy()+extent)/kCellUnits);
            for (int y=y0; y<=y1; ++y)
                for (int x=x0; x<=x1; ++x) {
                    const auto i = std::uint32_t(y*kGridSize+x);
                    if (!clearance[i] || !touches(poly,Circle{x*kCellUnits+kCellUnits/2,y*kCellUnits+kCellUnits/2,radius})) continue;
                    walls.undo.push_back({i,clearance[i]});
                    clearance[i] = 0;
                }
        }
    // [U-287] a goal the body cannot stand on (trees, a wall, a structure) → the nearest cell where it fits.
    // Without this the search had to explore the whole reachable map before giving up (30–40 ms spikes).
    auto fits = [&](int x, int y) { return Grid::in_bounds(x, y) && clearance[std::size_t(y) * kGridSize + std::size_t(x)] > k; };
    if (!u.flying() && !fits(gx, gy) && grid.at(gx, gy).surface() != Surface::DeepWater)
        for (int r = 1; r <= 12; ++r) {  // ([U-678] 12: a click on the middle of a solid shop finds its edge)
            int best = -1, bx = gx, by = gy;
            for (int y = gy - r; y <= gy + r; ++y)
                for (int x = gx - r; x <= gx + r; ++x) {
                    if (std::max(std::abs(x - gx), std::abs(y - gy)) != r || !fits(x, y)) continue;
                    const int d = (x - sx) * (x - sx) + (y - sy) * (y - sy);  // of the ring: the side towards me
                    if (best < 0 || d < best) best = d, bx = x, by = y;
                }
            if (best >= 0) {
                gx = bx, gy = by;
                break;
            }
        }
    // [U-758] A broad body can still be wedged after a clearance retry. Exclude first
    // steps that hit fixed terrain from its actual position, even on a diagonal.
    // These stamps are temporary and share the fallback for a search with no exit.
    if (u.walk_tick + 1 >= tick && u.stuck_ms > 1'500 && no_headway(u) && !u.flying() && u.phase_until <= now_ms) {
        for (int y = sy - 1; y <= sy + 1; ++y)
            for (int x = sx - 1; x <= sx + 1; ++x) {
                if ((x == sx && y == sy) || !Grid::in_bounds(x, y)) continue;
                const auto i = std::uint32_t(y * kGridSize + x);
                if (!clearance[i]) continue;
                const auto nx = (x * kCellUnits + kCellUnits / 2) * kSub, ny = (y * kCellUnits + kCellUnits / 2) * kSub;
                if (walkable_at(u, nx, ny, kCollUnit) && walkable_at(u, (u.x + nx) / 2, (u.y + ny) / 2, kCollUnit)) continue;
                bodies.undo.push_back({i, clearance[i]});
                clearance[i] = 0;
            }
    }
    stamp_bodies(u, tx, ty, bodies.undo);
    const bool dry = u.kind == UnitKind::Minion;  // [U-651] minions never take a way through water
    if (u.flying() || u.phase_until > now_ms || (sx == gx && sy == gy) || line_walkable(grid, sx, sy, gx, gy, clearance.data(), k, dry)) {  // ([U-614] phasing: straight)
        u.path.push_back({std::int16_t(gx), std::int16_t(gy)});
    } else if (path_budget_ <= 2'000) {
        // [U-287] too many searches this tick: walk straight for now, the real path comes next tick
        u.path.push_back({std::int16_t(gx), std::int16_t(gy)});
        u.repath_ms = now_ms - 10'000;  // (minions ask again by their timer …)
        u.path_pending = true;          // (… everybody else in follow_path, next tick)
        return;
    } else {
        // [U-287] two tries at most: the whole body, then the thinnest (was: every size from k down to 0).
        // Each search may explore only what is left of this tick's budget; a search that runs out returns the
        // best part of the way (towards the goal) and the unit asks again later.
        int used = 0;
        const int body_r = int(move_reach(u));  // [U-394] thin passes the body fits through
        // [U-758] Repeating the tight-start shortcut against a wall or a tree can leave
        // the first waypoint unreachable indefinitely. Ignore idle time and moving allies.
        std::uint8_t blocked = 0;
        if (u.walk_tick + 1 >= tick && no_headway(u))
            (void)body_violations(u, u.x + u.walk_dir.x * 16 / kOne * kSub, u.y + u.walk_dir.y * 16 / kOne * kSub, 0, false, &blocked);
        const bool retry = (blocked & (kBlockWall | kBlockTree | kBlockCliff | kBlockStructure)) != 0;
        bool ok = find_path(grid, sx, sy, gx, gy, u.path, std::min(60'000, path_budget_), clearance.data(), k, &used, body_r, dry, retry);
        path_budget_ -= used;
        if (!ok && !bodies.undo.empty() && path_budget_ > 2'000) {  // [U-582] no way around the bodies: as if they were not there
            bodies.put_back();
            ok = find_path(grid, sx, sy, gx, gy, u.path, std::min(60'000, path_budget_), clearance.data(), k, &used, body_r, dry, retry);
            path_budget_ -= used;
        }
        // [U-758] no way for the whole body: the best part of the way (as near as it gets). (A second try one size thinner
        // [U-357] found only the passes the body does not fit through — the first try takes every one it fits, by the exact circle
        // test — and led it into them: units stuck in a wall.)
        // [U-188] the goal is in the sea: walk to the shore, then swim straight to it
        if (!ok && grid.at(gx, gy).surface() == Surface::DeepWater) u.path.push_back({std::int16_t(gx), std::int16_t(gy)});
        if (!u.path.empty()) u.path_i = 1;
    }
    u.repath_ms = now_ms;
}

void World::follow_path(Unit& u, std::int32_t speed) {
    if (u.path_pending && path_budget_ > 0 && !u.path.empty()) {  // [U-287] the search that did not fit last tick
        u.path_pending = false;
        const auto [px, py] = u.path.back();
        path_to(u, px * kCellUnits + kCellUnits / 2, py * kCellUnits + kCellUnits / 2);
    }
    if (u.path_i >= u.path.size()) {
        if (u.order.kind == OrderKind::Move && !next_waypoint(u)) u.order = {};
        return;
    }
    // [U-357] look ahead: skip waypoints while the straight line to a later one keeps the whole body clear
    // (clearance ≥ the body's reach) → smooth paths, no zig-zag along walls; at most 6 checks per tick.
    if (!u.flying() && u.path.size() > u.path_i + 1) {
        const std::int32_t gx = u.path.back().first * kCellUnits + kCellUnits / 2, gy = u.path.back().second * kCellUnits + kCellUnits / 2;
        for (int n = 0; n < 6 && u.path_i + 1 < u.path.size(); ++n) {
            const auto [nx, ny] = u.path[u.path_i + 1];
            if (!way_clear(u, nx * kCellUnits + kCellUnits / 2, ny * kCellUnits + kCellUnits / 2, gx, gy)) break;
            ++u.path_i;
        }
    }
    const auto [cx, cy] = u.path[u.path_i];
    const bool last = u.path_i + 1 == u.path.size();
    std::int32_t tx = (cx * kCellUnits + kCellUnits / 2) * kSub, ty = (cy * kCellUnits + kCellUnits / 2) * kSub;
    // the last step walks to the clicked point itself — [U-758] only when the way ends in its cell: a point the body cannot stand on
    // (path_to moved the goal to the nearest cell where it fits: beside a turret, a wall) or a way that ends short of it ends in the
    // middle of its last cell (bots pushed into their own turret for the rest of a move)
    if (last && (u.order.kind == OrderKind::Move || u.order.kind == OrderKind::AttackMove) &&
        std::pair{int(cx), int(cy)} == std::pair{std::clamp(u.order.x, 0, kMapUnits - 1) / kCellUnits, std::clamp(u.order.y, 0, kMapUnits - 1) / kCellUnits}) {
        tx = std::clamp(u.order.x, 0, kMapUnits - 1) * kSub;
        ty = std::clamp(u.order.y, 0, kMapUnits - 1) * kSub;
    }
    move_towards(u, tx, ty, speed > 0 ? speed : move_speed_sub(u));
    if (dist2(u.x / kSub, u.y / kSub, tx / kSub, ty / kSub) <= 8 * 8) ++u.path_i;
    // wall appeared → new path [X-09]; [U-758] also a walk that gets no headway (it slid to and fro along something)
    if ((u.stuck_ms > 250 || no_headway(u)) && now_ms - u.repath_ms > 400) {
        const std::int32_t gx = last ? tx / kSub : (u.path.back().first * kCellUnits + 16);
        const std::int32_t gy = last ? ty / kSub : (u.path.back().second * kCellUnits + 16);
        path_to(u, gx, gy);
    }
}

// [U-758] walking to a unit out of reach, like League's champions: they walk the shortest way until the target is in reach, then act.
// Straight at it (re-aimed every tick: nothing to search) while the way to where I would stand (`reach` from its centre) keeps my body
// clear; else on a path, searched again only when the target has left the path's end by a quarter of the way left (2 cells at least)
// or the walk gets no headway; at a path's end with no wall cell between us, the last steps straight. Never straight into a wall.
void World::chase(Unit& u, const Unit& t, std::int64_t reach) {
    const std::int64_t dx = std::int64_t(u.ux()) - t.ux(), dy = std::int64_t(u.uy()) - t.uy(), d = isqrt(dx * dx + dy * dy);
    const std::int64_t stand = std::min(d, std::max<std::int64_t>(0, reach));
    const std::int32_t sx = t.ux() + std::int32_t(d ? dx * stand / d : 0), sy = t.uy() + std::int32_t(d ? dy * stand / d : 0);
    if (u.phase_until > now_ms || way_clear(u, sx, sy, t.ux(), t.uy())) {  // ([U-614] phasing: straight; the clearance may be a few ticks old)
        u.path.clear(), u.path_i = 0, u.path_pending = false;
        move_towards(u, t.x, t.y, move_speed_sub(u));
        return;
    }
    const int ux_ = u.ux() / kCellUnits, uy_ = u.uy() / kCellUnits, tx = t.ux() / kCellUnits, ty = t.uy() / kCellUnits;
    bool again = u.path_i >= u.path.size() || no_headway(u);
    if (!again) {
        const auto [gx, gy] = u.path.back();
        again = std::max(std::abs(gx - tx), std::abs(gy - ty)) > std::max(2, std::max(std::abs(ux_ - tx), std::abs(uy_ - ty)) / 4);
    }
    if (again && now_ms - u.repath_ms > 250) path_to(u, t.ux(), t.uy());
    if (u.path_i < u.path.size()) {
        follow_path(u);
    } else if (line_walkable(grid, ux_, uy_, tx, ty, clearance.data(), 0, u.kind == UnitKind::Minion)) {
        move_towards(u, t.x, t.y, move_speed_sub(u));
    } else {  // no way on now: it waits (a blocked walk: a minion picks another target, the stuck measure counts it)
        u.walk_tick = tick, u.walk_dir = dir_of(std::int64_t(t.x) - u.x, std::int64_t(t.y) - u.y);
        u.stuck_ms += 1'000 / cfg.tick_hz;
    }
}

// [U-758] walking to a point on a path (a monster going home: it walked straight into the trees between, for good)
void World::walk_path_to(Unit& u, std::int32_t x, std::int32_t y, std::int32_t speed) {
    const int cx = std::clamp(x / kCellUnits, 0, kGridSize - 1), cy = std::clamp(y / kCellUnits, 0, kGridSize - 1);
    const bool off = u.path.empty() || std::max(std::abs(u.path.back().first - cx), std::abs(u.path.back().second - cy)) > 1;
    if ((off || u.path_i >= u.path.size()) && now_ms - u.repath_ms > 250) path_to(u, x, y);
    if (u.path_i < u.path.size()) follow_path(u, speed);
}

// [U-333] the plan is only followed while its first point is the Move being walked (any other order that took over ends it)
bool World::next_waypoint(Unit& u) {
    if (u.waypoints.empty() || u.waypoints.front() != std::pair{u.order.x, u.order.y}) return u.waypoints.clear(), false;
    u.waypoints.erase(u.waypoints.begin());
    if (u.waypoints.empty()) return false;
    const auto [x, y] = u.waypoints.front();
    u.order = {OrderKind::Move, 0, x, y};
    path_to(u, x, y);
    return true;
}

void World::tick_ignite(Unit& u) {
    auto& dot = u.ignite;
    if (!dot.left || !u.alive) return;
    if (Unit* src = find(dot.source); src && src->team != Team::Neutral && !stealthed(u))
        u.shown_until[team_slot(src->team)] = std::max(u.shown_until[team_slot(src->team)], now_ms + 50);
    if (now_ms < dot.next) return;
    const auto tag = dmg_tag_;
    const auto type = dmg_type_;
    dot.next += 1'000;
    --dot.left;
    dmg_type_ = 1;
    dmg_tag_ = {DmgFrom::Burn};
    last_pre_ = last_pre_pen_ = dot.per_tick / 100;
    apply_hit(find(dot.source), u, dot.per_tick, SubElement::Physical, false, false);
    dmg_tag_ = tag;
    dmg_type_ = type;
}

void World::step_units() {
    const std::int32_t tick_ms = std::int32_t(1'000 / cfg.tick_hz);
    rock_bodies_.clear();  // [U-386]
    for (const Effect& f : fx)
        if (!f.dead && (f.kind == FxKind::Boulder || (f.kind == FxKind::Dropped && f.def && f.def->drop_solid && now_ms >= f.arm_ms))) rock_bodies_.push_back({f.ux(), f.uy(), f.radius});  // [U-599] a solid thing too
    prof_unit_ms = 0, prof_unit = 0;
    // [final-sim] profile: which unit's step was the slowest (a 7 ms "units" tick is one unit's path search, death or placement)
    struct UnitTimer {
        World& w;
        std::uint32_t id;
        std::chrono::steady_clock::time_point t0;
        UnitTimer(World& w_, std::uint32_t id_) : w(w_), id(id_), t0(w_.profile ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{}) {}
        ~UnitTimer() {
            if (!w.profile) return;
            if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); ms > w.prof_unit_ms)
                w.prof_unit_ms = ms, w.prof_unit = id;
        }
    };
    for (std::size_t i = 0; i < units.size(); ++i) {
        const UnitTimer timer(*this, units[i].id);
        if (units[i].loadout.league.era >= 2) domination::tick(*this, units[i]);
        if (units[i].loadout.league.era >= 2) reforged::tick(*this, units[i]);
        if (units[i].loadout.league.era >= 2) sorcery::tick(*this, units[i]);
        if (units[i].loadout.league.era >= 2) resolve_path::tick(*this, units[i]);
        if (units[i].loadout.league.era >= 2) insight::tick(*this,units[i]);
        if (units[i].loadout.league.era == 1 || units[i].classic_state.bleed_at) classic510::tick(*this, units[i]);
        Unit& u = units[i];
        if (!u.alive) {
            if (u.kind == UnitKind::Champion && now_ms >= u.respawn_ms && u.revive_mode) {  // [U-614] revived
                const std::uint8_t mode = u.revive_mode;
                const std::int32_t x = u.revive_x, y = u.revive_y, hp = u.revive_hp;
                respawn(u);
                if (mode == 2) u.x = x * kSub, u.y = y * kSub, place_on_walkable(u);
                u.hp = std::max(1, std::int32_t(std::int64_t(u.stats.health.total()) * hp / 100));
                continue;
            }
            if (u.kind == UnitKind::Champion && now_ms >= u.respawn_ms) {
                // [U-495] the death timer is over: the companion fetches the body and brings it home (then respawn)
                if (classic_recall()) respawn(u);
                else if (!std::ranges::any_of(companions, [&](const Companion& c) { return c.owner == u.id; })) {
                    const auto [fx_, fy_] = fountain(u.team);
                    companions.push_back({u.id, u.companion, fx_, fy_, false, true});
                }
            }
            continue;
        }
        if (u.world_object != Innate::None) {
            step_world_object(u);
            continue;
        }
        if (u.kind == UnitKind::Champion) record_path(u);  // [U-614]
        if (u.item_state[kBootsSlot] && u.items[kBootsSlot] >= 0 && kItems[std::size_t(u.items[kBootsSlot])].league_id == 223005) {
            const auto deadline = u.item_stack[kBootsSlot].next_ms;
            if (deadline != u.phase_until || now_ms >= deadline) u.item_state[kBootsSlot] = 0;
            else if (std::max(u.last_auto_ms, last_event_ms(u, Quiet::Casting)) > deadline - 6'000) {
                u.item_state[kBootsSlot] = 0;
                u.phase_until = 0;
                place_on_walkable(u);
            }
        }
        if (u.phase_until && u.phase_until <= now_ms) u.phase_until = 0, place_on_walkable(u);  // [U-614] out of the wall
        {  // [U-52] ice: what stops walking slides on for a moment (glaciers, ice patches; not in the air)
            const int icx = u.ux() / kCellUnits, icy = u.uy() / kCellUnits;
            if (u.surf_until > now_ms && u.moving && !u.flying() && dist2(u.ux(), u.uy(), u.surf_x, u.surf_y) > 70LL * 70) {  // [U-556] the road of ice
                u.surf_x = u.ux(), u.surf_y = u.uy();
                add_cloud(CloudKind::IcePatch, u.surf_x, u.surf_y, 62, 3'500);
                freeze_water(u.surf_x, u.surf_y, 96, 3'500);
            }
            bool on_ice = u.surf_until > now_ms || !u.is_structure() && u.kind != UnitKind::Inhibitor && !u.flying() && Grid::in_bounds(icx, icy) && grid.at(icx, icy).surface() == Surface::Glacier;
            if (!on_ice && !u.is_structure())
                for (const Cloud& p : clouds)
                    if (p.kind == CloudKind::IcePatch && dist2(u.ux(), u.uy(), p.x, p.y) <= std::int64_t(p.radius) * p.radius) on_ice = !u.flying();
            if (!on_ice) {
                u.slide_x = u.slide_y = 0;
            } else if (u.moving) {
                u.slide_x = u.x - u.prev_x, u.slide_y = u.y - u.prev_y;
            } else if ((u.slide_x || u.slide_y) && u.st.can_move() && !u.riding) {
                const std::int32_t nx = u.x + u.slide_x, ny = u.y + u.slide_y;
                if (walkable_at(u, nx, ny)) u.x = nx, u.y = ny;
                else u.slide_x = u.slide_y = 0;
                u.slide_x = u.slide_x * elements::kIceSlideKeep / 64, u.slide_y = u.slide_y * elements::kIceSlideKeep / 64;
            }
            if (const auto* p = u.skill[std::size_t(Slot::P)]; u.kind == UnitKind::Champion && p &&
                (u.x != u.prev_x || u.y != u.prev_y) && !u.st.has(StatusKind::Break)) {
                if (p->travel_charge_units && u.travel_charge < 100) {
                    const auto step = std::int64_t(p->travel_charge_units) * kSub;
                    u.travel_remainder += isqrt(dist2(u.x, u.y, u.prev_x, u.prev_y));
                    u.travel_charge = std::min(100, u.travel_charge + int(u.travel_remainder / step));
                    u.travel_remainder = u.travel_charge == 100 ? 0 : u.travel_remainder % step;
                }
                if (p->pass_champion_ms && p->radius > 0) {
                    auto& timers = u.proximity_cooldowns;
                    std::erase_if(timers, [&](const auto& timer) { return timer.second <= now_ms; });
                    for (const Unit& other : units) {
                        if (&other == &u || !other.alive || other.master || other.kind != UnitKind::Champion ||
                            dist2(u.ux(), u.uy(), other.ux(), other.uy()) > std::int64_t(p->radius) * p->radius) continue;
                        if (std::ranges::any_of(timers, [&](const auto& timer) { return timer.first == other.id; })) continue;
                        timers.emplace_back(other.id, now_ms + p->pass_champion_ms);
                        const auto& c = p->stat_changes[0];
                        if (c.key == StatKey::MoveSpeed && c.how == 1) add_timed_stat(u, c.key, c.value, c.pct, c.ms, c.stacks, u.id, status_rule(*p));
                    }
                }
            }
            u.prev_x = u.x, u.prev_y = u.y;
        }
        u.moving = false;
        if (const std::int32_t b = u.st.take_broken(); b > 0)  // [U-612] what a shield-breaking debuff took from new shields
            if (Unit* s = find(u.st.source_of(StatusKind::ShieldBreak))) lol_credit_cut(*s, 3, b);
        u.st.expire(now_ms);
        if (u.innate() == Innate::RockSurf) {
            if (u.st.has(StatusKind::Break) || now_ms - std::max(u.last_hurt_ms, u.last_victim_ms) < 2'000)
                u.rock_surf = {};
            else
                growth::sample(u.rock_surf, now_ms, growth::near_terrain(grid, u.ux(), u.uy()));
        }
        if (u.terrain_blade()) blade_step(u);
        if (u.ignite.left) {
            tick_ignite(u);
            if (!u.alive || u.hp <= 0) continue;
        }
        if (!u.learned_dots.empty()) {
            tick_learned_dots(u);
            if (!u.alive || u.hp <= 0) continue;
        }
        for (int i = 0; i < u.st.size(); ++i)  // [U-740] crowd control from another unit is on (not been cc'd for a time)
            if (is_cc(u.st[i].kind) && u.st[i].source != u.id) {
                u.last_cc_ms = now_ms;
                break;
            }
        if (u.kind == UnitKind::Champion) {  // [U-740] items whose stats count only while quiet: they come and go
            std::uint16_t q = 0;
            for (std::size_t sl = 0; sl < u.items.size(); ++sl)
                if (const std::int16_t it = u.items[sl]; it >= 0)
                    if (const ItemDef& d = kItems[std::size_t(it)]; d.quiet_ms > 0 && quiet_for(u, Quiet(d.quiet_event), d.quiet_ms, now_ms))
                        q |= std::uint16_t(1u << sl);
            if (q != u.quiet_items) u.quiet_items = q, recompute_stats(u);
        }
        if (u.tmp_size_until && u.tmp_size_until <= now_ms) {
            u.tmp_size_until = 0;
            recompute_stats(u);
        }
        if (u.transform_until && u.transform_until <= now_ms) {  // [U-456] the form ends
            u.transform_until = 0;
            recompute_stats(u);
        }
        if (u.kind == UnitKind::Champion) {  // [U-763] a passive's proc_ready_range: on while its proc is ready (its cooldown passed, not broken)
            const SkillDef* p = u.skill[std::size_t(Slot::P)];
            if (const bool reach = p && p->proc && p->proc_ready_range > 0 && now_ms >= u.proc_ready_ms && !u.st.has(StatusKind::Break); reach != u.proc_reach)
                u.proc_reach = reach, recompute_stats(u);
        }
        if (!u.tstats.empty()) step_timed_stats(u);  // [U-614]
        if (u.kind == UnitKind::Champion) items_step(u);  // [U-656][U-657] a potion's heal, item stacks per time (economy.cpp)
        if (u.lotus_until && u.lotus_until <= now_ms) {
            u.lotus_until = 0;
            recompute_stats(u);
        }
        homeguard_step(u);  // [U-742] the homeguard part (fountains.cpp)
        regen(u);
        if (u.kind == UnitKind::Champion)  // [U-433] charges come back one by one
            for (std::size_t sl = 0; sl < u.skill.size(); ++sl) {
                AbilityRt& a = u.ab[sl];
                const SkillDef* d = u.skill[sl];
                if (!d || d->charges == 0 || a.charges_used == 0 || now_ms < a.charge_next_ms) continue;
                --a.charges_used;
                a.charge_next_ms = a.charges_used > 0 ? now_ms + duel_recharge(u, sl, *d) : 0;
                if (a.cd_end_ms > now_ms + d->charge_gap_ms) a.cd_end_ms = now_ms + d->charge_gap_ms;  // a charge is ready again
            }
        resolve_overlaps(u);  // [X-94]
        // [U-188][U-189] water: riding needs water under you; otherwise deep water = swimming
        if (u.st.has(StatusKind::WaterRide) && !on_any_water(u)) u.st.remove(StatusKind::WaterRide);
        if (!league_combat() && !u.is_structure() && u.kind != UnitKind::Inhibitor && !elevated(u) && on_deep_water(u))
        {
            u.st.add(StatusKind::Swimming, now_ms + 150, 0, u.id);
            const bool waterbender = u.kind == UnitKind::Champion && champions()[std::size_t(u.champ)].element == Element::Water;
            u.st.add(StatusKind::Wet, now_ms + (waterbender ? 1'000 : 5'000), 0, u.id);  // [U-241] element_rules.hpp
        }
        else
            u.st.remove(StatusKind::Swimming);
        // [U-292] standing in shallow water or on a puddle (water on the ground, the body not under water):
        // wet only while there (it keeps being refreshed; a longer wet from a hit is kept)
        if (!league_combat() && !u.is_structure() && u.kind != UnitKind::Inhibitor && !u.flying() && !u.st.has(StatusKind::Swimming) && on_ground_water(u))
            u.st.add(StatusKind::Wet, now_ms + elements::kWetWhileOnWaterMs, 0, u.id);
        // [U-293] an ice patch is slippery: slower while on it
        if (!u.is_structure() && u.kind != UnitKind::Inhibitor && !u.flying())
            for (const Cloud& p : clouds)
                if (p.kind == CloudKind::IcePatch && dist2(u.ux(), u.uy(), p.x, p.y) <= std::int64_t(p.radius) * p.radius) {
                    u.st.add(StatusKind::Slow, now_ms + elements::kWetWhileOnWaterMs, elements::kIcePatchSlowPct, 0);
                    break;
                }
        // [U-638] the lava of the map (a volcano's) burns who walks in it, every half second: nobody's, everyone the same.
        // [U-658] lava a skill left (a blast's pool, a combination's) burns the same, as its maker's (their own team: ×
        // lava_friendly_pct); under a lava field the field burns instead
        if (!u.is_structure() && u.kind != UnitKind::Inhibitor && !u.flying() && tick % std::max<std::uint32_t>(1, cfg.tick_hz / 2) == 0)
            if (const LavaCell l = lava_cell(u, u.ux() / kCellUnits, u.uy() / kCellUnits);
                l.pct > 0 && std::ranges::none_of(fx, [&](const Effect& f) {
                    return !f.dead && f.kind == FxKind::Field && f.sub == SubElement::Lava && touches(shape_of(f), hitbox(u));
                })) {
                static const Stats kNature{};
                apply_cc(l.by ? l.by->stats : kNature, l.by ? l.by->id : 0, u, StatusKind::Burn, 1'000,
                         std::int32_t(std::int64_t(u.stats.health.total()) * elements::kLavaGroundBurnPct / 100 * l.pct / 10'000), SubElement::Lava);
            }
        // [U-36] burn: damage per second from every burn source. [U-254] gathered and dealt every 0.5 s through
        // apply_hit → shields absorb it, it shows as a number, counts in the statistics and the death recap.
        // [U-658] a burn of my own team's source is own / allied lava (nobody's kill); an enemy's burn takes the credit before it
        const auto own_burn = [&](std::uint32_t src) { const Unit* b = find(src); return b && b->team == u.team; };
        bool foe_burn = false;
        for (int k = 0; k < u.st.size(); ++k) {
            const Status& s = u.st[k];
            if (s.kind == StatusKind::Burn) {
                u.burn_acc += per_tick(s.value, tick, cfg.tick_hz);
                const bool own = own_burn(s.source);
                if (!own || !foe_burn) u.burn_src = s.source;
                foe_burn |= !own;
            }
        }
        if (u.burn_acc > 0 && (now_ms - u.burn_flush_ms >= 500 || !u.st.has(StatusKind::Burn))) {
            const std::int32_t d = std::int32_t(std::min<std::int64_t>(u.burn_acc, 2'000'000'000));
            u.burn_acc = 0;
            u.burn_flush_ms = now_ms;
            const DmgTag saved = dmg_tag_;
            dmg_tag_ = {DmgFrom::Burn};
            own_lava_ = own_burn(u.burn_src);
            apply_hit(find(u.burn_src), u, std::int32_t(post_mitigation(own_lava_ ? nullptr : find(u.burn_src), u, d, true)), SubElement::Fire, false, false);  // [U-764]
            own_lava_ = false;
            dmg_tag_ = saved;
            if (!u.alive) continue;
        }
        step_dots(u);  // [fin-bending] [U-59][U-614] frostbite and bleeding (combat.cpp)
        if (!u.alive) continue;
        if (u.hp <= 0) {
            Unit* k = find(u.last_hitter);
            on_kill(k, u);
            continue;
        }
        // A fixed pit's own step handles the attack. Generic orders would run it again during the web windup.
        if (u.obj == 1 + int(ObjKind::Vilemaw) && ek(EpicKey::VilemawPitRange)) {
            step_monster(u);
            continue;
        }
        // [U-78] bloodbound: dragged towards the bloodbender
        if (u.st.has(StatusKind::Bloodbound)) {
            for (int k = 0; k < u.st.size(); ++k)
                if (u.st[k].kind == StatusKind::Bloodbound && u.st[k].value == 0)  // ([avl-b2] E3 a puppet walks where it is told: puppet_step)
                    if (const Unit* b = find(u.st[k].source); b && b->alive) {
                        const std::int64_t dx = b->x - u.x, dy = b->y - u.y;
                        const std::int64_t d = isqrt(dx * dx + dy * dy);
                        if (d > 200 * kSub) {
                            const std::int32_t sp = 120 * kSub / std::int32_t(cfg.tick_hz);
                            const std::int32_t nx = u.x + std::int32_t(dx * sp / d), ny = u.y + std::int32_t(dy * sp / d);
                            if (walkable_at(u, nx, ny)) {
                                u.x = nx;
                                u.y = ny;
                            }
                        }
                    }
        }
        lol_step_sleep(u);  // [U-524]
        if (step_pull(u)) continue;  // [U-524] thrown or pulled: only that happens
        if (step_carried(u)) continue;  // [U-614]
        if (step_vanished(u)) continue;  // [U-614]
        if (!u.st.driven())  // [U-472][U-524] a feared, charmed … unit only does that (below)
        switch (u.kind) {
            case UnitKind::Minion: u.still ? step_still(u) : u.master ? step_summon(u) : step_minion(u); break;  // [U-614] ([fin-sections] still objects)
            case UnitKind::Turret:
            case UnitKind::Nexus: step_turret(u); break;
            case UnitKind::Inhibitor: if (allows(Mech::SmiteStructures)) step_turret(u); break;  // [U-690] (sec-smite) the phoenix shoots
            case UnitKind::Monster:
            case UnitKind::Boss: step_monster(u); break;
            default: break;
        }
        if (u.is_structure() || u.kind == UnitKind::Inhibitor) continue;
        if (u.take_at) continue;
        if (u.riding) continue;  // [U-407] the companion moves the rider

        // channels
        if (u.channel_end_ms) {
            if (u.channel_end_ms <= now_ms) {
                u.channel_end_ms = 0;
                if (u.order.kind == OrderKind::Attack && u.innate() == Innate::Grove) {
                    if (Unit* t = find(u.order.target)) tend_grove(u, *t, true);
                } else if (u.order.kind == OrderKind::Recall) {
                    const auto [fx_, fy_] = fountain(u.team);
                    if (u.tp_x >= 0) teleport_now(u, u.tp_x, u.tp_y), lol_gate_arrival(u);  // [U-657] a teleport item: to its building / ally ([sec-dota] D1; [sec-roles] the Ridge Guard's arrival shield)
                    else u.x = fx_ * kSub, u.y = fy_ * kSub;
                    u.tp_x = u.tp_y = -1;
                } else if (u.order.kind == OrderKind::Interact) {  // [sec-dota] [U-692] a map object's channel (dota_world.cpp)
                    dota_interact_done(u);
                    if (u.channel_end_ms) continue;  // (the next lotus: the channel goes on)
                }
                u.order = {};
            }
            continue;
        }
        // dashing: the Dash effect moves the unit
        bool dashing = false;
        for (const Effect& e : fx) dashing |= !e.dead && e.dash && e.owner == u.id;
        if (dashing) continue;

        if (u.casting) {
            const SkillDef* d = u.cast.combo ? combo_def(u, u.cast.combo) : u.skill[u.cast.slot];  // [U-579]
            const Dir want = dir_of(std::int64_t(u.cast.x) - u.ux(), std::int64_t(u.cast.y) - u.uy());
            const bool turns = !d || d->turns_caster;  // [U-184] some skills cast without turning
            if (turns && (u.cast.x != u.ux() || u.cast.y != u.uy())) turn_towards(u, want);
            // ([avl-b5] a cast aimed at my own feet has no way to turn: it is faced at once; it waited forever before)
            const bool here = u.cast.x == u.ux() && u.cast.y == u.uy();
            const bool facing = !turns || here || (std::int64_t(u.face.x) * want.x + std::int64_t(u.face.y) * want.y) / kOne >= face_min();  // ([U-715])
            if (!facing) u.cast_end_ms += tick_ms;  // [U-74] turn first, then the cast time runs
            if (d && d->charge_up_ms > 0 && u.charge_from_ms > 0) {  // [U-614] charge-up: the aim follows the cursor; letting go casts it
                if (steering(u, d)) u.cast.x = u.steer_x, u.cast.y = u.steer_y;
                else if (now_ms - u.charge_from_ms >= 250) u.cast_end_ms = std::min(u.cast_end_ms, now_ms);
            }
            if (!u.st.can_cast() || (d && skill_block_reason(u, *d))) u.casting = false, u.charge_from_ms = 0;  // [U-474]
            else if (now_ms >= u.cast_end_ms) finish_cast(u);
            if (d && d->move == CastMove::Rooted && u.casting) continue;  // [U-53]
        }
        // [U-580] the cast is over (or broken): the queued skill now; [U-765] a move queued during the windup waits for the hit (also the
        // tick it is due: update_attack below lands it; a swing held up past that, e.g. muted, lets the move go)
        const bool swing_due = u.windup_end_ms != 0 && now_ms <= u.windup_end_ms + tick_ms && u.order.kind == OrderKind::Attack;
        if (u.has_queued && !u.casting && !(u.queued.kind == CmdKind::Move && swing_due)) {
            u.has_queued = false;
            const Cmd q = u.queued;
            command(u.id, q);
            if (u.casting && u.skill[u.cast.slot] && u.skill[u.cast.slot]->move == CastMove::Rooted) continue;
        }
        if (puppet_step(u)) continue;  // [avl-b2] [U-719] E3 a puppet walks and strikes for its bloodbender (legends.cpp)
        if (driven_step(u)) continue;  // [U-472][U-604][U-606] taunted, feared, panicking, charmed: only that
        // Tie the channel lock to the beam's lifetime. Cancelling it cannot leave
        // a self root behind, or inadvertently clear an enemy's root.
        if (growth::has_star_basics(u) && growth::channeling(*this, u.id)) continue;
        if (!u.st.can_move()) {
            u.windup_end_ms = std::min<std::int64_t>(u.windup_end_ms, 0);
            continue;
        }
        if (u.kind != UnitKind::Champion && !(u.controlled_until > now_ms && u.mobile_summon())) {
            if (u.order.kind == OrderKind::Attack) update_attack(u);
            continue;
        }
        // [U-581][U-654] walking into range of the order's point (to the end of the path at most): true = there
        const auto reached = [&](std::int64_t range) {
            if (dist2(u.ux(), u.uy(), u.order.x, u.order.y) <= range * range || u.path_i >= u.path.size()) return true;
            follow_path(u);
            return false;
        };
        switch (u.order.kind) {
            case OrderKind::Move:
                follow_path(u);
                if (u.champ >= 0 && champions()[std::size_t(u.champ)].autos.move_while_attacking) attack_on_the_move(u);
                break;
            case OrderKind::UseItem:  // [U-654] an item active aimed out of its range: used once there
                if (reached(item_range(u, u.order.slot))) {
                    const Order o = u.order;
                    u.order = {}, u.path.clear();
                    use_item(u, o.slot, o.x, o.y, o.target);
                }
                break;
            case OrderKind::Interact:  // [sec-dota] [U-692] walking to a map object: there, it starts its channel
                if (const Unit* o = find(u.order.target); !o || !o->alive) u.order = {}, u.path.clear();
                else if (dist2(u.ux(), u.uy(), o->ux(), o->uy()) <= 250LL * 250) {
                    dota_interact(u, o->id);
                    if (!u.channel_end_ms) u.order = {}, u.path.clear();  // [U-695] refused there: the order ends (it stood there for good)
                } else if (u.path_i >= u.path.size() && !u.path.empty()) {  // [U-695] the way ended out of reach: no getting nearer
                    refuse(u, "you can't get near enough to use that");
                    u.order = {}, u.path.clear();
                }
                else if (u.path_i >= u.path.size()) path_to(u, o->ux(), o->uy());
                else follow_path(u);
                break;
            case OrderKind::Attack: update_attack(u); break;
            case OrderKind::AttackWall: update_attack_wall(u); break;  // [U-393]
            case OrderKind::AttackMove: {
                // nearest visible enemy within 600 → attack it. slot bit 1 = champions only [X-98];
                // bit 2 = nearest to the CLICKED point instead of to me [U-303] (an option in Controls);
                // [U-765] bit 4 (League-like attack-move): nearest the clicked point within 600 of it, none there: the nearest to me
                std::uint32_t best = 0, near_me = 0;
                std::int64_t bd = 600LL * 600, bm = 600LL * 600;
                const bool champs_only = (u.order.slot & 1) != 0, to_cursor = (u.order.slot & (2 | kAmoveCursorFirst)) != 0;
                const bool then_me = (u.order.slot & kAmoveCursorFirst) != 0;
                for (const Unit& o : units)
                    if (o.alive && o.team != u.team && (o.team != Team::Neutral || !champs_only) && !grove_protects(&u, o) && targetable(o) && vulnerable(o) &&  // [U-542] "anything": neutral monsters too
                        (!champs_only || o.kind == UnitKind::Champion) && visible_to(u.team, o)) {
                        const std::int64_t d = to_cursor ? dist2(o.ux(), o.uy(), u.order.x, u.order.y) : dist2(o.ux(), o.uy(), u.ux(), u.uy());
                        if (d < bd) {
                            bd = d;
                            best = o.id;
                        }
                        if (const std::int64_t m = dist2(o.ux(), o.uy(), u.ux(), u.uy()); then_me && m < bm) bm = m, near_me = o.id;
                    }
                if (!best) best = near_me;
                if (best) {
                    const Order am = u.order;  // [U-628] it follows this target, then goes on with the attack-move
                    u.order = {OrderKind::Attack, best};
                    u.order.from_amove = true, u.order.mx = am.x, u.order.my = am.y, u.order.mslot = am.slot;
                    update_attack(u);
                } else {
                    follow_path(u);
                }
                break;
            }
            case OrderKind::Cast: {  // targeted skill: walk into range, then cast
                if (u.order.target == 0) {  // [U-581][U-654] a skill aimed at a point: walk into range of it, then cast (after a running cast)
                    if (reached(aim_range(u, u.order))) {
                        const Order o = u.order;
                        u.order = {};
                        u.path.clear();
                        if (!cast_order(u, o)) u.order = o;
                    }
                    break;
                }
                Unit* t = find(u.order.target);
                const SkillDef* od = u.order.slot < u.skill.size() ? u.delivery(u.order.slot) : nullptr;
                if (!od) t = nullptr;
                if (!follow_target(u, t, t && t->alive && can_target(u, *od, *t))) break;  // [U-431] seen, or sensed; [U-628] out of sight: its last spot
                const ResolvedAbility r = resolved(u, Slot(u.order.slot));
                if ((targeted_flip(*od) ? edge_gap(u, *t) : target_gap(u, *t)) <= r.range) {  // ([U-712] League-like: centre to centre)
                    if (cast_order(u, {OrderKind::Cast, t->id, t->ux(), t->uy(), u.order.slot})) u.order = {};  // ([U-654] after a running cast)
                } else {  // [U-628] walk round walls and bodies to it, not in a straight line into a wall ([U-758] chase)
                    chase(u, *t, hitbox_sys_ == StatSystem::League ? r.range : r.range + reach_of(u) + reach_of(*t));
                }
                break;
            }
            case OrderKind::None: {
                // [X-99] auto-acquire: an idle champion hits the closest enemy already in attack range
                if (!u.auto_attack || u.casting) break;
                std::uint32_t best = 0;
                std::int64_t bd = INT64_MAX;
                for (const Unit& o : units)
                    if (o.alive && o.team != u.team && o.team != Team::Neutral && targetable(o) && vulnerable(o) &&
                        visible_to(u.team, o)) {
                        const std::int64_t g = edge_gap(u, o);
                        if (g <= u.attack_range && g < bd) {
                            bd = g;
                            best = o.id;
                        }
                    }
                if (best) {
                    u.order = {OrderKind::Attack, best};
                    u.auto_acquired = true;
                    update_attack(u);
                }
                break;
            }
            default: break;
        }
    }
}

// [U-604][U-606] "driven" crowd control: the unit cannot act, its feet are not its own. Returns true when one holds it
// (its normal step is skipped). Core: Taunt, Fear, Panic (StatusKind::Terrify); League section: Charm (lol.cpp).
//   Taunt:  walks to the one who taunted it and attacks it
//   Fear:   runs away in an ALMOST STRAIGHT line — the way is chosen when the fear starts (away from the one who scared
//           it), walls make it slide along them (before, it re-aimed at the scarer every tick and curved round him)
//   Panic:  runs away too, but in a zig-zag: 50° to one side, then the other, every 0.4 s
//   Charm:  walks to the one who charmed it
bool World::driven_step(Unit& u) {
    const bool fleeing = u.st.has(StatusKind::Fear) || u.st.has(StatusKind::Terrify);
    if (!fleeing) u.flee = {0, 0};
    if (!u.st.driven() || u.is_structure()) return false;
    u.casting = false;
    const bool held = u.st.has(StatusKind::Stun) || u.st.has(StatusKind::Airborne) || u.st.rooted() || u.st.has(StatusKind::Frozen) ||  // ([U-59] any root)
                      u.st.has(StatusKind::Bloodbound) || u.st.has(StatusKind::Sleep);
    if (u.st.has(StatusKind::Taunt) && !fleeing && !u.st.has(StatusKind::Charm)) {
        Unit* src = find(u.st.source_of(StatusKind::Taunt));
        if (src && src->alive && !held) {
            u.order = {OrderKind::Attack, src->id};
            update_attack(u);
        }
        return true;
    }
    if (u.st.has(StatusKind::Frenzy) && !fleeing && !u.st.has(StatusKind::Charm)) {  // [U-614] frenzy: attack, nothing else
        const std::int32_t how = u.st.value(StatusKind::Frenzy);  // 1 champions first, 2 the chosen one first, [U-614] 4 berserk: its own allies too (League)
        const bool berserk = (how & 4) && allows(Mech::Berserk);
        Unit* t = how & 2 ? find(u.frenzy_on) : nullptr;
        if (!t || !t->alive || !targetable(*t) || !visible_to(u.team, *t)) {  // the closest one it sees (within its sight)
            t = nullptr;
            std::int64_t best = std::int64_t(u.sight) * u.sight + 1;
            bool champ = false;
            for (Unit& o : units) {
                if (!o.alive || o.id == u.id || (o.team == u.team && !berserk) || o.team == Team::Neutral || !targetable(o) || !vulnerable(o) ||
                    (o.team != u.team && !visible_to(u.team, o)))
                    continue;
                const bool oc = o.kind == UnitKind::Champion;
                const std::int64_t dd = dist2(o.ux(), o.uy(), u.ux(), u.uy());
                if (dd > std::int64_t(u.sight) * u.sight || ((how & 1) && champ && !oc)) continue;
                if (dd < best || ((how & 1) && oc && !champ)) best = dd, t = &o, champ = oc;
            }
        }
        if (!t) {  // nobody to attack: the frenzy is over
            u.st.remove(StatusKind::Frenzy);
            return false;
        }
        if (!held) {
            u.order = {OrderKind::Attack, t->id};
            update_attack(u);
        }
        return true;
    }
    u.windup_end_ms = std::min<std::int64_t>(u.windup_end_ms, 0);
    if (held) return true;
    const std::int32_t sp = move_speed_sub(u);
    if (fleeing) {
        if (u.flee.x == 0 && u.flee.y == 0) {  // it starts: away from the one who scared it (else the way it faces)
            const Unit* src = find(u.st.source_of(u.st.has(StatusKind::Fear) ? StatusKind::Fear : StatusKind::Terrify));
            u.flee = src && (src->x != u.x || src->y != u.y) ? dir_of(std::int64_t(u.x) - src->x, std::int64_t(u.y) - src->y) : u.face;
        }
        Dir d = u.flee;
        if (!u.st.has(StatusKind::Fear)) {  // panic: zig-zag round the way away
            const Dir t = kDirs[std::size_t((now_ms / 400) % 2 == 0 ? 9 : 64 - 9)];
            d = Dir{std::int32_t((std::int64_t(u.flee.x) * t.x - std::int64_t(u.flee.y) * t.y) / kOne),
                    std::int32_t((std::int64_t(u.flee.x) * t.y + std::int64_t(u.flee.y) * t.x) / kOne)};
        }
        move_towards(u, u.x + d.x * 200 / kOne * kSub, u.y + d.y * 200 / kOne * kSub, sp);
    } else if (u.st.has(StatusKind::Charm)) {
        lol_charm_step(u, sp);
    }
    return true;
}

// Delayed adhesive fields use the same contact test for the slow, grounding and landing root.
bool World::grounding_field(const Effect& e, const Unit& u, std::uint8_t moves) const {
    if (e.dead || e.kind != FxKind::Field || !e.def || now_ms < e.arm_ms || now_ms >= e.end_ms) return false;
    // A landing-only field can root the victim of a throw without blocking
    // normal blinks or dashes across it. A zero mask asks about landing.
    if (moves ? !(e.def->no_dash & moves) : !e.def->ground_root_ms && !e.def->no_dash) return false;
    if (e.team == u.team && !(e.def->no_dash & kNoDashAllies)) return false;
    if (e.def->delay_ms > 0) {
        if (e.def->hits && !(e.def->hits & cat_bit(u.category()))) return false;
        const bool inside = geo_is_poly(Geo(e.geo)) ? touches(script_poly(script_of(e)), hitbox(u)) : touches(shape_of(e), hitbox(u));
        return inside && area_hits(e, u);
    }
    // [U-614] Preserve the original footprint of instant fields.
    const std::int64_t r = e.radius + body_reach(*u.body, size_pct(u)) / 2;
    return dist2(u.ux(), u.uy(), e.ux(), e.uy()) <= r * r;
}

bool World::grounded(const Unit& u, std::uint8_t moves) const {
    for (const Effect& e : fx)
        if (grounding_field(e, u, moves)) return true;
    return false;
}

// [U-614] the walked path: a point every kPathStepMs, the last kPathKeepMs kept
void World::record_path(Unit& u) {
    if (!u.walked.empty() && now_ms - u.walked.back().ms < kPathStepMs) return;
    if (!u.walked.empty() && now_ms - u.walked.front().ms > kPathKeepMs) u.walked.erase(u.walked.begin());
    u.walked.push_back({u.ux(), u.uy(), now_ms});
}

std::vector<std::pair<std::int32_t, std::int32_t>> World::walked_path(const Unit& u, std::int32_t ms) const {
    std::vector<std::pair<std::int32_t, std::int32_t>> out;
    for (const Unit::PathPt& p : u.walked) {
        if (now_ms - p.ms > ms) continue;
        if (!out.empty() && dist2(out.back().first, out.back().second, p.x, p.y) > 400LL * 400) out.clear();  // a teleport: the path starts again
        out.push_back({p.x, p.y});
    }
    if (!out.empty() && dist2(out.back().first, out.back().second, u.ux(), u.uy()) > 400LL * 400) out.clear();
    out.push_back({u.ux(), u.uy()});
    return out;
}

// [U-614] trails: a piece of the field each time the owner has moved two thirds of its radius
void World::step_trails() {
    std::erase_if(trails_, [&](TrailRun& t) {
        const Unit* o = find(t.owner);
        if (!o || !o->alive || now_ms >= t.until) return true;
        const std::int64_t gap = std::max(16, t.proto.radius * 2 / 3);
        if (!t.first && dist2(o->ux(), o->uy(), t.lx, t.ly) < gap * gap) return false;
        t.first = false, t.lx = o->ux(), t.ly = o->uy();
        Effect p = t.proto;
        p.x = o->x, p.y = o->y, p.end_ms = now_ms + t.piece_ms, p.next_tick_ms = now_ms;
        fx_pending_.push_back(p);
        return false;
    });
}

// [U-524] thrown or pulled: straight there, fast; a wall or the end of the way stops it; then what was waiting (a pin's CC)
void World::start_pull(Unit& u, std::int32_t to_x, std::int32_t to_y, std::int32_t speed) {
    if (u.is_structure() || u.kind == UnitKind::Boss || !u.alive) return;
    interrupt(u, kIntKnock);
    for (Effect& f : fx)
        if (f.owner == u.id && f.dash) f.dead = true;
    u.casting = false, u.order = {}, u.path.clear(), u.windup_end_ms = 0;
    u.flip_end = 0;
    u.pulled = true, u.pull_over = 0, u.pend_wall = false;
    u.pull_x = to_x, u.pull_y = to_y;
    u.pull_step = std::max(1, speed) * kSub / std::int32_t(cfg.tick_hz);
}

// [U-614] a stat change for a time. The same source, stat and sign again: one more stack (up to max_stacks) and the time
// starts again. Champions: recompute_stats takes them in the stat order; other units get the amount added now.
// [U-739] the stacking rule (the same stat change of the same source / of another): the usual (table kStackStat / kStackAura) is
// "add" for both — the same source one more stack, another source its own change. A stronger one under refresh / extend / strongest
// replaces the change; refresh / extend keep the stronger one and renew its time
void World::add_timed_stat(Unit& u, StatKey key, std::int32_t value, bool pct, std::int32_t ms, std::uint8_t max_stacks, std::uint32_t source,
                           StackRule rule, int kind) {
    if (key == StatKey::Count || value == 0 || ms <= 0 || !u.alive || u.is_structure()) return;
    const StackRule r = stack_over(rule, stack_over(u.st.own(), stack_of(kind)));
    if (r.by == kStackByThing) source = 0x8000'0000u | r.tag;  // one source = the skill / item, whoever put it
    if (r.max) max_stacks = r.max;
    const auto same = [&](const Unit::TimedStat& t) { return t.key == key && t.pct == pct && (t.value < 0) == (value < 0); };
    const auto drop = [&](auto at) {
        if (u.kind != UnitKind::Champion) add_stat(u.stats, at->key, -at->applied);
        return u.tstats.erase(at);
    };
    auto it = std::ranges::find_if(u.tstats, [&](const Unit::TimedStat& t) { return t.source == source && same(t); });
    std::int64_t until = now_ms + ms;
    if (const auto at = it != u.tstats.end() ? it : std::ranges::find_if(u.tstats, same); at != u.tstats.end()) {
        const bool own = at == it;
        const Stack how = own ? r.same : r.other;
        const bool stronger = std::abs(value) > std::abs(at->value);
        if (how == Stack::Never || how == Stack::First) return;
        if (how == Stack::Add && r.combine != Combine::Add && r.combine != Combine::Usual) {
            // [U-242] the values multiply / diminish: one change of the combined value (a debuff: its size combines, the sign stays:
            // −50 % and −50 % diminishing = −75 %)
            const std::int64_t one = pct ? 10'000 : 100, sign = value < 0 ? -1 : 1;
            value = std::int32_t(sign * combine_values(r.combine, std::abs(std::int64_t(at->value) * at->stacks), std::abs(value), one));
            drop(at);
            max_stacks = 1, it = u.tstats.end();
        } else if (how == Stack::Newest) {  // every change it meets goes (all of mine, or all of the others')
            for (auto i = u.tstats.begin(); i != u.tstats.end();) i = same(*i) && (i->source == source) == own ? drop(i) : std::next(i);
            it = u.tstats.end();
        } else if (how != Stack::Add) {  // refresh / extend / strongest
            if (how == Stack::Extend) until = std::max(at->until, now_ms) + ms;
            if (!stronger) {  // the stronger one stays (strongest: only an equal one renews its time)
                if (how != Stack::Strongest) at->until = until;
                else if (std::abs(value) == std::abs(at->value)) at->until = std::max(at->until, until);
                return;
            }
            drop(at);
            it = u.tstats.end();
        }
    }
    const bool more = it == u.tstats.end() || it->stacks < std::max<std::uint8_t>(1, max_stacks);
    if (it == u.tstats.end()) it = u.tstats.insert(u.tstats.end(), {key, value, pct, 0, 0, source, 0});
    it->until = until;
    if (!more) return;
    ++it->stacks;
    if (u.kind == UnitKind::Champion) {
        recompute_stats(u);
    } else {
        const std::int32_t amount = pct ? std::int32_t(stat_value(u.stats, key) * value / 10'000) : value;
        add_stat(u.stats, key, amount);
        it->applied += amount;
    }
}

void World::step_timed_stats(Unit& u) {
    bool gone = false;
    for (auto& mod : u.tstats) {
        if (!mod.slow_ratio) continue;
        int slow = 0;
        for (int i = 0; i < u.st.size(); ++i) {
            const auto& s = u.st[i];
            if (s.source == mod.source && s.kind == StatusKind::Slow && s.slow_interval && s.until_ms > now_ms)
                slow = std::max(slow, s.value);
        }
        if (!slow) mod.until = now_ms;
        const int updated = -slow * mod.slow_ratio;
        if (mod.value != updated) mod.value = updated, gone = true;
    }
    std::erase_if(u.tstats, [&](const Unit::TimedStat& t) {
        if (t.until > now_ms && u.alive) return false;
        if (u.kind != UnitKind::Champion) add_stat(u.stats, t.key, -t.applied);
        return gone = true;
    });
    if (gone && u.kind == UnitKind::Champion) recompute_stats(u);
}

// [U-600] the general pull (chains, pulling skills — SkillDef pull_to —, grapples that pull a unit): up to `dist` units
// toward (x, y), `stop` units short of it (the bodies touch), smoothly at `speed`. Airborne on the way like a grapple: a
// displacement (no tenacity; debuff immune units, structures and bosses do not move).
void World::pull_toward(Unit& dst, std::int32_t x, std::int32_t y, std::int32_t dist, std::int32_t stop, std::int32_t speed, std::uint32_t src_id) {
    if (dist <= 0 || !dst.alive || dst.is_structure() || dst.kind == UnitKind::Boss) return;
    if (dst.st.immune_to(kCcDisplace) && src_id != dst.id) return;
    const std::int64_t go = std::min<std::int64_t>(isqrt(dist2(dst.ux(), dst.uy(), x, y)) - stop, dist);
    if (go <= 0 || canister::intercept(*this, dst, src_id, kCcDisplace)) return;
    const Dir d = dir_of(std::int64_t(x) - dst.ux(), std::int64_t(y) - dst.uy());
    const std::int32_t ms = std::int32_t(go * 1'000 / std::max<std::int32_t>(1, speed) + 60);
    start_pull(dst, dst.x + std::int32_t(d.x * go / kOne) * kSub, dst.y + std::int32_t(d.y * go / kOne) * kSub, speed);
    dst.st.add(StatusKind::Airborne, now_ms + ms, 0, src_id);
    note_displaced(dst, src_id, ms);
}

// [U-614] a flip: thrown over `by` to the other side, landing `dist` behind it (the first free spot from there back toward
// it); airborne on the way, over units and terrain (a displacement like a pull)
void World::flip_over(Unit& dst, const Unit& by, std::int32_t dist, std::int32_t speed, std::uint32_t src_id, int duration, int root_ms) {
    if (dist <= 0 || !dst.alive || dst.is_structure() || dst.kind == UnitKind::Boss) return;
    if (dst.st.immune_to(kCcDisplace) && src_id != dst.id) return;
    if (canister::intercept(*this, dst, src_id, kCcDisplace)) return;
    Dir d = dir_of(std::int64_t(by.ux()) - dst.ux(), std::int64_t(by.uy()) - dst.uy());
    if (d.x == 0 && d.y == 0) d = by.face;
    if (duration > 0) {
        for (int travel = dist; travel > 0; travel -= 16) {
            const auto tx = dst.x + std::int32_t(std::int64_t(d.x) * travel * kSub / kOne);
            const auto ty = dst.y + std::int32_t(std::int64_t(d.y) * travel * kSub / kOne);
            if (!walkable_at(dst, tx, ty)) continue;
            start_pull(dst, tx, ty, speed);
            dst.pend_cc = StatusKind::Count, dst.pend_dmg = 0;
            dst.flip_x = dst.x, dst.flip_y = dst.y, dst.flip_source = src_id;
            dst.flip_ms = duration, dst.flip_end = now_ms + duration, dst.flip_root_ms = root_ms;
            dst.pull_over = kCollTerrain | kCollTree | kCollWall | kCollUnit;
            dst.st.add(StatusKind::Airborne, dst.flip_end, 0, src_id);
            note_displaced(dst, src_id, duration);
            return;
        }
        return;
    }
    std::int32_t s = dist;
    for (; s > 0; s -= 16)
        if (walkable_at(dst, (by.ux() + std::int32_t(std::int64_t(d.x) * s / kOne)) * kSub, (by.uy() + std::int32_t(std::int64_t(d.y) * s / kOne)) * kSub)) break;
    const std::int32_t tx = by.ux() + std::int32_t(std::int64_t(d.x) * s / kOne), ty = by.uy() + std::int32_t(std::int64_t(d.y) * s / kOne);
    const std::int32_t ms = std::int32_t(isqrt(dist2(dst.ux(), dst.uy(), tx, ty)) * 1'000 / std::max<std::int32_t>(1, speed) + 60);
    start_pull(dst, tx * kSub, ty * kSub, speed);
    dst.pull_over = kCollTerrain | kCollTree | kCollWall | kCollUnit;
    dst.st.add(StatusKind::Airborne, now_ms + ms, 0, src_id);
    note_displaced(dst, src_id, ms);
}

// [U-614] vanish: gone for a while (or inside a unit); out where the last move click was (or the recast), within reach
bool World::start_vanish(Unit& u, const SkillDef& d, std::int32_t px, std::int32_t py, std::uint32_t target, std::int32_t range, std::int32_t dmg) {
    Unit* host = nullptr;
    if (d.enter) {
        const auto ok = [&](const Unit& o) {
            return o.alive && o.id != u.id && !o.is_structure() && o.kind != UnitKind::Inhibitor && targetable(o) &&
                   ((o.team != u.team && (d.enter & 1) && visible_to(u.team, o)) || (o.team == u.team && (d.enter & 2)));
        };
        if (Unit* t = find(target); t && ok(*t)) host = t;
        std::int64_t best = 160LL * 160;
        for (Unit& o : units)
            if (!host && ok(o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(range + 100) * (range + 100))
                if (const std::int64_t dd = dist2(o.ux(), o.uy(), px, py); dd < best) best = dd, host = &o;
        if (!host) return false;
    }
    u.vanish_until = now_ms + d.vanish_ms, u.vanish_def = &d, u.vanish_host = host ? host->id : 0, u.vanish_dmg = host && host->team != u.team ? dmg : 0;
    u.vanish_x = u.ux(), u.vanish_y = u.uy();
    u.untargetable_until = std::max(u.untargetable_until, u.vanish_until);
    u.st.add(StatusKind::Invisible, u.vanish_until, 0, u.id);  // (my team sees me faded)
    u.casting = false, u.order = {}, u.path.clear();
    return true;
}

bool World::step_vanished(Unit& u) {
    if (u.vanish_until <= 0) return false;
    if (u.casting && now_ms >= u.cast_end_ms) finish_cast(u);  // (the recast that brings me out)
    if (u.vanish_until <= 0) return true;
    const Unit* host = u.vanish_host ? find(u.vanish_host) : nullptr;
    if (host && host->alive) u.x = host->x, u.y = host->y;  // carried inside it
    u.ghost_until = now_ms + 100;
    if (now_ms >= u.vanish_until || (u.vanish_host && (!host || !host->alive)))
        come_out(u, u.order.kind == OrderKind::Move ? u.order.x : u.ux(), u.order.kind == OrderKind::Move ? u.order.y : u.uy());
    return true;
}

void World::come_out(Unit& u, std::int32_t x, std::int32_t y) {
    const SkillDef* d = u.vanish_def;
    Unit* host = u.vanish_host ? find(u.vanish_host) : nullptr;
    if (d && d->enter && d->bounce) {
        // A cast owns its marks. A reset followed by an immediate second
        // cast must not inherit reduced damage from the first sequence.
        if (u.kind == UnitKind::Champion && u.champ >= 0)
            for (const auto& part : champions()[std::size_t(u.champ)].parts)
                if (part.mark && part.part_follow_target && part.direct_hit && part.part_key &&
                    part.part_key <= u.skill.size() && u.skill[part.part_key - 1] == d)
                    for (auto& target : units) target.st.consume(StatusKind::Mark, u.id, part.mark);
        // A move order chooses the exit side, never a free teleport.
        // Losing the host returns the caster to the original cast point.
        if (!host || !host->alive) {
            host = nullptr;
            x = u.vanish_x;
            y = u.vanish_y;
        } else {
            const bool aimed = u.order.kind == OrderKind::Move;
            const auto dx = (aimed ? x : u.vanish_x) - host->ux();
            const auto dy = (aimed ? y : u.vanish_y) - host->uy();
            const Dir dir = dx || dy ? dir_of(dx,dy) : u.face;
            const int reach = std::min<int>(d->vanish_range,body_reach(*u.body,size_pct(u)) + body_reach(*host->body,size_pct(*host)));
            x = host->ux() + int(std::int64_t(dir.x) * reach / kOne);
            y = host->uy() + int(std::int64_t(dir.y) * reach / kOne);
        }
    }
    const std::int32_t cx = host ? host->ux() : u.vanish_x, cy = host ? host->uy() : u.vanish_y;
    const std::int64_t reach = d ? d->vanish_range : 0, dd = isqrt(dist2(x, y, cx, cy));
    if (dd > reach) x = cx + std::int32_t((x - cx) * reach / dd), y = cy + std::int32_t((y - cy) * reach / dd);
    u.vanish_until = 0, u.vanish_host = 0, u.untargetable_until = now_ms;
    u.st.remove(StatusKind::Invisible);
    u.x = std::clamp(x, 0, kMapUnits - 1) * kSub, u.y = std::clamp(y, 0, kMapUnits - 1) * kSub;
    place_on_walkable(u);
    u.order = {}, u.path.clear();
    if (host && host->alive && host->team != u.team && u.vanish_dmg > 0 && d) {  // bursting out of an enemy
        dmg_tag_ = {DmgFrom::Skill};
        deal_damage(&u, *host, u.vanish_dmg, d->sub, d->sub == SubElement::Physical && !(league_combat() && d->arcane), false);
        dmg_tag_ = {};
        wall_flash(*host, d->sub);
    }
}

// [U-614] dying with a revive ready (a learned skill or passive with `revive`, then an item): it comes back after its time
bool World::try_revive(Unit& dead) {
    if (dota_aegis(dead)) return true;           // [U-614] an extra life from a boss (dota.cpp)
    if (dead.broken) return false;               // [U-614] Break (as it was before the death): a revive is a passive (skills and items)
    // Mode 3 prevents death in kit_rise. Falling through here means its prerequisites failed.
    for (std::size_t sl = 0; sl < dead.skill.size(); ++sl)
        if (const SkillDef* d = dead.skill[sl]; d && (d->revive == 1 || d->revive == 2) && (dead.ab[sl].rank > 0 || sl == std::size_t(Slot::P)) && dead.ab[sl].cd_end_ms <= now_ms) {
            dead.revive_mode = d->revive, dead.revive_hp = d->revive_hp_pct, dead.respawn_ms = now_ms + d->revive_ms;
            dead.ab[sl].cd_end_ms = now_ms + d->cd_ms;
            dead.revive_x = dead.ux(), dead.revive_y = dead.uy();
            return true;
        }
    for (std::size_t sl = 0; sl < dead.items.size(); ++sl)
        if (dead.items[sl] >= 0)
            if (const ItemDef& it = kItems[std::size_t(dead.items[sl])]; it.revive && dead.item_cd_ms[sl] <= now_ms) {
                dead.revive_mode = std::uint8_t(std::clamp(it.revive, 1, 2)), dead.revive_hp = std::int16_t(std::clamp(it.revive_hp_pct, 1, 100)), dead.respawn_ms = now_ms + it.revive_ms;
                dead.item_cd_ms[sl] = now_ms + it.revive_cd_ms;
                dead.revive_x = dead.ux(), dead.revive_y = dead.uy();
                return true;
            }
    return false;
}

// [U-614] the element the ground gives at (x, y): the nearest thing within range that has one (clouds first: puddles, ice, mud)
std::optional<SubElement> World::ground_element(std::int32_t x, std::int32_t y, std::int32_t range) const {
    range = std::max(range, 32);
    for (const Cloud& c : clouds)
        if (dist2(c.x, c.y, x, y) <= std::int64_t(range + c.radius) * (range + c.radius)) {
            if (c.kind == CloudKind::Puddle) return SubElement::Water;
            if (c.kind == CloudKind::IcePatch) return SubElement::Ice;
            if (c.kind == CloudKind::Mud) return SubElement::Mud;
        }
    if (std::ranges::any_of(glows, [&](const TimedLight& g) { return dist2(g.l.x, g.l.y, x, y) <= std::int64_t(range) * range; })) return SubElement::Fire;
    const int r = range / kCellUnits + 1, cx = x / kCellUnits, cy = y / kCellUnits;
    std::optional<SubElement> best;
    int bd = 1 << 30;
    for (int yy = cy - r; yy <= cy + r; ++yy)
        for (int xx = cx - r; xx <= cx + r; ++xx) {
            const int dd = (xx - cx) * (xx - cx) + (yy - cy) * (yy - cy);
            if (!Grid::in_bounds(xx, yy) || dd > r * r || dd >= bd) continue;
            const Cell c = grid.at(xx, yy);
            std::optional<SubElement> s;
            if (c.wall() == Wall::Ice || c.surface() == Surface::Glacier) s = SubElement::Ice;
            else if (c.wall() == Wall::Metal || c.surface() == Surface::Metal) s = SubElement::Metal;
            else if (c.wall() == Wall::Stone || c.surface() == Surface::Stone) s = SubElement::Earth;
            else if (c.surface() == Surface::Magma) s = SubElement::Lava;
            else if (c.surface() == Surface::Water || c.surface() == Surface::DeepWater) s = SubElement::Water;
            else if (c.surface() == Surface::Mud) s = SubElement::Mud;
            else if (c.tree() == Tree::Alive) s = SubElement::Wood;
            if (s) best = s, bd = dd;
        }
    return best;
}

// [U-614] carried along beside `by` (held: cannot act; no tenacity, like a pull)
void World::carry(Unit& dst, const Unit& by, std::int32_t ms) {
    if (!dst.alive || dst.is_structure() || dst.kind == UnitKind::Boss || dst.st.immune_to(kCcDisplace) || dst.pulled) return;
    interrupt(dst, kIntKnock);
    dst.casting = false, dst.order = {}, dst.path.clear();
    dst.carried_by = by.id, dst.carry_until = now_ms + ms;
    dst.st.add(StatusKind::Stun, dst.carry_until, 0, by.id);
    note_displaced(dst, by.id, ms);
}

bool World::step_carried(Unit& u) {
    if (!u.carried_by) return false;
    const Unit* by = find(u.carried_by);
    if (!by || !by->alive || now_ms >= u.carry_until || !by->st.can_move()) {  // the carrier fell or was stopped: let go
        u.carried_by = 0;
        place_on_walkable(u);
        return false;
    }
    const std::int64_t reach = move_reach(*by) + move_reach(u);  // ([U-761] the walking bodies touch)
    u.x = by->x + std::int32_t(std::int64_t(by->face.x) * reach / kOne) * kSub, u.y = by->y + std::int32_t(std::int64_t(by->face.y) * reach / kOne) * kSub;
    u.ghost_until = now_ms + 100;
    u.moving = by->moving;
    return true;
}

// [U-614] a kick: the unit (or its body) flies along the skill's way; what it passes is hit and knocked up
void World::kick_unit(Unit& dst, const Effect& e, std::int32_t dist) {
    if (dst.is_structure() || dst.kind == UnitKind::Boss || kicked(dst.id)) return;
    if (dst.alive && dst.st.immune_to(kCcDisplace)) return;
    const std::int32_t speed = std::max<std::int32_t>(100, e.def->grapple_speed);
    const std::int32_t far = dist > 0 ? dist : e.def->kick;  // [fin-kits] a throw: its own distance
    Dir d = e.dir;
    if (const Unit* o = find(e.owner); o && (o->x != dst.x || o->y != dst.y) && e.kind != FxKind::Bolt && e.kind != FxKind::Wave && !e.def->base_dirs)
        d = dir_of(std::int64_t(dst.x) - o->x, std::int64_t(dst.y) - o->y);  // a strike: away from me
    Kick k{dst.id, e.owner, e.team, e.def, d.x * speed / kOne * kSub / std::int32_t(cfg.tick_hz), d.y * speed / kOne * kSub / std::int32_t(cfg.tick_hz),
           far * kSub, e.damage * e.def->kick_pct / 100, e.sub, {dst.id}};
    if (dst.alive) {
        const std::int32_t ms = far * 1'000 / speed + 60;
        start_pull(dst, dst.x + std::int32_t(std::int64_t(d.x) * far / kOne) * kSub, dst.y + std::int32_t(std::int64_t(d.y) * far / kOne) * kSub, speed);
        dst.pull_over = kCollUnit;  // through the units it knocks up
        dst.st.add(StatusKind::Airborne, now_ms + ms, 0, e.owner);
        note_displaced(dst, e.owner, ms);
    }
    kicks_.push_back(std::move(k));
}

void World::step_kicks() {
    std::erase_if(kicks_, [&](Kick& k) {
        Unit* u = find(k.unit);
        if (!u) return true;
        if (!u->alive) {  // a body: moved here (dead units do not step); a wall stops it
            if (k.left <= 0) return true;
            const std::int32_t nx = u->x + k.vx, ny = u->y + k.vy, cx = nx / kSub / kCellUnits, cy = ny / kSub / kCellUnits;
            if (!Grid::in_bounds(cx, cy) || grid.at(cx, cy).wall() != Wall::None || grid.at(cx, cy).tree_stands()) return true;
            u->x = nx, u->y = ny;
            k.left -= std::max(1, std::abs(k.vx) + std::abs(k.vy));
        } else if (!u->pulled) {
            return true;  // landed (or a wall stopped it)
        } else {  // (what is left of the way, if it dies on it: the body flies on)
            k.left = std::int32_t(isqrt(std::int64_t(u->pull_x - u->x) * (u->pull_x - u->x) + std::int64_t(u->pull_y - u->y) * (u->pull_y - u->y)));
        }
        const Unit* src = find(k.src);
        for (Unit& o : units) {  // the units it passes
            if (!o.alive || o.team == k.team || o.is_structure() || std::ranges::find(k.hit, o.id) != k.hit.end()) continue;
            const std::int64_t r = body_reach(*o.body, size_pct(o)) + body_reach(*u->body, size_pct(*u));
            if (dist2(o.ux(), o.uy(), u->ux(), u->uy()) > r * r) continue;
            k.hit.push_back(o.id);
            dmg_tag_ = {DmgFrom::Skill};
            if (k.dmg > 0) deal_damage(find(k.src), o, k.dmg, k.sub, k.sub == SubElement::Physical, false);
            dmg_tag_ = {};
            if (o.alive && src) apply_cc(src->stats, k.src, o, StatusKind::Airborne, k.def->kick_up_ms, 0, k.sub);
        }
        return false;
    });
}

bool World::step_pull(Unit& u) {
    if (!u.pulled) return false;
    if (u.flip_end) {
        u.x = flip_coordinate(u.flip_x, u.pull_x, now_ms, u.flip_end, u.flip_ms);
        u.y = flip_coordinate(u.flip_y, u.pull_y, now_ms, u.flip_end, u.flip_ms);
        u.moving = true;
        if (now_ms < u.flip_end) return true;
        u.pulled = false, u.pull_over = 0, u.flip_end = 0;
        if (!walkable_at(u, u.x, u.y)) place_on_walkable(u);
        if (u.flip_root_ms > 0)
            for (const Effect& f : fx) {
                if (f.owner != u.flip_source || !grounding_field(f, u, 0)) continue;
                apply_cc(f.src, f.owner, u, StatusKind::Root, u.flip_root_ms, 0, f.sub);
                break;
            }
        return true;
    }
    const std::int64_t dx = u.pull_x - u.x, dy = u.pull_y - u.y, d = isqrt(dx * dx + dy * dy);
    bool done = d <= u.pull_step, walled = false;
    if (!done) {
        const std::int32_t nx = u.x + std::int32_t(dx * u.pull_step / d), ny = u.y + std::int32_t(dy * u.pull_step / d);
        if (walkable_at(u, nx, ny, u.pull_over)) u.x = nx, u.y = ny, u.moving = true;
        else done = true, walled = !walkable_at(u, nx, ny, std::uint8_t(u.pull_over | kCollUnit));  // the wall itself: it stops right there
    }
    if (done) {
        u.pulled = false, u.pull_over = 0;
        const bool wall_only = u.pend_wall;
        u.pend_wall = false;
        if (u.pend_cc != StatusKind::Count && (walled || !wall_only)) {  // ([U-614] a wall slam only when a wall stopped it)
            const StatusKind k = u.pend_cc;
            u.pend_cc = StatusKind::Count;
            Unit* s = find(u.pend_src);
            if (s) apply_cc(s->stats, u.pend_src, u, k, u.pend_ms, u.pend_val, SubElement(u.pend_sub));
            if (u.pend_dmg > 0) deal_damage(s, u, u.pend_dmg, SubElement(u.pend_sub), SubElement(u.pend_sub) == SubElement::Physical, false);
            wall_flash(u, SubElement(u.pend_sub));
        }
        u.pend_cc = StatusKind::Count, u.pend_dmg = 0;
    }
    return true;
}

void World::wall_flash(const Unit& u, SubElement sub) {
    Effect flash;  // the hit on the wall
    flash.kind = FxKind::Burst, flash.team = u.team == Team::FireNation ? Team::EarthNation : Team::FireNation;
    flash.sub = sub, flash.flow = flow_of(flash.sub);
    flash.x = u.x, flash.y = u.y, flash.radius = 70, flash.arm_ms = now_ms, flash.end_ms = now_ms + 250;
    fx_pending_.push_back(flash);
}

// [U-614] a wall slam (SkillDef wall_cc / wall_cc_ms / wall_dmg_pct): at once (a push a wall stopped), or armed on a pull
// (only a wall that stops it counts) or on a pin [U-524] (it is thrown into its wall; no wall_cc: the skill's cc, else Stun)
void World::wall_stop(Unit& dst, const Effect& e, bool now, bool pin) {
    const StatusKind k = e.def->wall_cc != StatusKind::Count ? e.def->wall_cc : !pin ? StatusKind::Count : e.cc != StatusKind::Count ? e.cc : StatusKind::Stun;
    if (k == StatusKind::Count && e.def->wall_dmg_pct <= 0) return;
    const std::int32_t dmg = e.damage * e.def->wall_dmg_pct / 100;
    if (!now) {
        dst.pend_cc = k != StatusKind::Count ? k : StatusKind::Stun, dst.pend_ms = k != StatusKind::Count ? e.def->wall_cc_ms : 0;
        dst.pend_val = e.cc_val, dst.pend_src = e.owner, dst.pend_sub = std::uint8_t(e.sub), dst.pend_wall = !pin, dst.pend_dmg = dmg;
        return;
    }
    Unit* src = find(e.owner);
    if (k != StatusKind::Count) apply_cc(e.src, e.owner, dst, k, e.def->wall_cc_ms, e.cc_val, e.sub);
    if (dmg > 0) deal_damage(src, dst, dmg, e.sub, e.physical, false, &e.src);
    wall_flash(dst, e.sub);
}

// [U-524] a pin: into the nearest wall within reach (the direction of the skill first): displaced + airborne on the way, then
// the wall slam ([U-614] wall_stop)
bool World::pin_to_wall(const Effect& e, Unit& o) {
    if (o.is_structure() || o.kind == UnitKind::Boss || o.st.immune_to(kCcDisplace)) return false;  // (cannot be thrown: no airborne either)
    const std::int32_t reach = e.def->pin_range;
    std::int64_t best = -1;
    std::int32_t bx = 0, by = 0;
    for (int a = 0; a < 64; a += 2) {
        const Dir d = kDirs[std::size_t(a)];
        const std::int64_t along = (std::int64_t(d.x) * e.dir.x + std::int64_t(d.y) * e.dir.y) / kOne;  // behind the target as seen from the skill
        for (std::int32_t r = 16; r <= reach; r += 16) {
            const std::int32_t x = o.ux() + std::int32_t(std::int64_t(d.x) * r / kOne), y = o.uy() + std::int32_t(std::int64_t(d.y) * r / kOne);
            const int cx = x / kCellUnits, cy = y / kCellUnits;
            if (!Grid::in_bounds(cx, cy)) break;
            const Cell c = grid.at(cx, cy);
            if (c.wall() == Wall::None || c.temp_walkable()) continue;
            const std::int64_t score = std::int64_t(r) * kOne * 2 - along * reach;  // near first, the way it was hit first
            if (best < 0 || score < best) best = score, bx = x, by = y;
            break;
        }
    }
    if (best < 0) return false;
    const std::int32_t speed = 2'000;
    const std::int64_t ms = isqrt(dist2(o.ux(), o.uy(), bx, by)) * 1'000 / speed + 60;
    start_pull(o, bx * kSub, by * kSub, speed);
    o.st.add(StatusKind::Airborne, now_ms + ms, 0, e.owner);
    wall_stop(o, e, false, true);
    return true;
}

// [U-524] a grapple caught something: 1 pulls me there, 2 pulls the unit to me, 3 both meet in the middle
void World::grapple_hit(Effect& e, Unit* unit, std::int32_t x, std::int32_t y) {
    Unit* owner = find(e.owner);
    if (!owner || !owner->alive || !e.def) return;
    const int mode = e.def->grapple;
    const std::int32_t speed = e.def->grapple_speed;
    const std::int64_t ms = isqrt(dist2(owner->ux(), owner->uy(), x, y)) * 1'000 / std::max<std::int32_t>(1, speed) + 80;
    // a structure, a boss or a debuff immune unit does not move: "pull it to me" does nothing, "meet halfway" pulls only me (like a wall)
    if (unit && (unit->is_structure() || unit->kind == UnitKind::Boss || unit->st.immune_to(kCcDisplace))) {
        if (mode == 2) return;
        if (mode == 3) unit = nullptr;
    }
    if (mode == 1 || (mode == 3 && !unit)) {
        owner->ghost_until = now_ms + ms;
        start_pull(*owner, x * kSub, y * kSub, speed);
    } else if (mode == 2 && unit) {  // [U-600] the general pull, all the way (the bodies touch)
        pull_toward(*unit, owner->ux(), owner->uy(), 1'000'000, move_reach(*owner) + move_reach(*unit), speed, e.owner);  // ([U-761] the walking bodies)
    } else if (mode == 3 && unit) {
        const std::int32_t mx = (owner->x + unit->x) / 2, my = (owner->y + unit->y) / 2;
        owner->ghost_until = now_ms + ms / 2;
        start_pull(*owner, mx, my, speed);
        start_pull(*unit, mx, my, speed);
    } else {
        return;
    }
    Tether line;  // the arm of water, the cable: only seen
    line.src = owner->id, line.dst = unit ? unit->id : owner->id;
    line.ax = x, line.ay = y, line.until_ms = now_ms + ms, line.def = e.def, line.sub = e.sub, line.to_anchor = true;
    tethers.push_back(line);
}

void World::respawn(Unit& u) {
    const auto [fx_, fy_] = fountain(u.team);
    u.alive = true;
    u.x = fx_ * kSub;
    u.y = fy_ * kSub;
    u.st.clear();
    u.order = {};
    u.path.clear();
    u.casting = false;
    u.has_queued = false;  // [U-580]
    // [U-383] nothing of the last life carries over
    u.riding = false, u.steer_until = 0, u.draw_pts.clear(), u.steer_path.clear(), u.channel_end_ms = 0, u.windup_end_ms = 0;  // ([U-686])
    u.untargetable_until = 0, u.flask_revive = 0, u.emote = 255;
    u.pulled = false, u.sleep_at = 0, u.pend_cc = StatusKind::Count;  // [U-524]
    u.walked.clear(), u.emp_hits = 0, u.emp_def = nullptr, u.carried_by = 0, u.phase_until = 0, u.vanish_until = 0, u.revive_mode = 0;  // [U-614]
    // [U-508] … also the forms and windows that kept running while dead
    u.ignite = {};
    u.hit_stacks.clear();
    u.stealth_pending = nullptr;
    u.proximity_cooldowns.clear();
    u.travel_charge = 100;
    u.travel_remainder = 0;
    u.learned_dots.clear();
    u.blade = {};
    u.learned_hits = {}, u.learned_on = {}, u.learned_time = {};
    u.burn_acc = 0, u.transform_until = 0, u.tmp_size_until = 0, u.lotus_until = 0, u.flask_until = 0, u.magic_until = 0, u.chirush_until = 0;
    recompute_stats(u);
    u.hp = u.stats.health.total();
    u.res = u.stats.resource == ResourceKind::Rage ? 0 : u.res_max;  // [U-268] rage starts empty
    u.duel = {};
    u.flip_end = 0;
    u.respawn_guard = false;
    dota_respawn_guard(u, true);  // [U-695] Dota-like: an enemy in my base: unhurt until I act (dota_economy.cpp)
    u.x += std::int32_t(kDirs[u.id % 64].x * 40 / kOne * kSub);  // spread around the fountain
    u.y += std::int32_t(kDirs[u.id % 64].y * 40 / kOne * kSub);
    place_on_walkable(u);
    if (u.loadout.league.era == 1) classic510::spawn(*this, u, false);
    mode_respawned(u);  // [U-691] [sec-modes] the shop opens again (shop.buy 1), channels end
    homeguard_respawn(u);  // [U-742] the Deathguard (fountains.cpp)
}

}  // namespace em
