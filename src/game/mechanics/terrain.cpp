// Terrain bending at runtime: walls [U-18][U-24][U-44], elevation [U-45], burning [U-14],
// melting [U-15][U-16], lava → stone [X-56], steam fog [X-57]. Every change → cell_changes (network).
#include <cmath>
#include "core/wall_rules.hpp"
#include <algorithm>
#include <format>

#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/mechanics/element_rules.hpp"
#include "core/surface_rules.hpp"
#include "game/world.hpp"

namespace em {

void prepare_match_grid(Grid& g) {
    for (const PlaceKind k : {PlaceKind::Swamp, PlaceKind::Volcano})  // [U-638] the map's swamps and volcanoes (objects: own maps too)
        for (const MapPlace& p : map_places(k)) stamp_place(g, p);
    if (cur_map().exact_terrain) return;  // [U-518] an own map: exactly as painted
    auto clear_disc = [&](CellPt c, int r, Surface s, bool force_surface) {
        for (int y = c.second - r; y <= c.second + r; ++y)
            for (int x = c.first - r; x <= c.first + r; ++x) {
                if (!Grid::in_bounds(x, y) || (x - c.first) * (x - c.first) + (y - c.second) * (y - c.second) > r * r) continue;
                Cell& cell = g.at(x, y);
                cell.set_tree(Tree::None);
                cell.set_bush(Bush::None);
                cell.set_vision_fog(SenseBlock::None);
                cell.set_skill_fog(SenseBlock::None);
                if (force_surface || cell.surface() == Surface::DeepWater || cell.surface() == Surface::Stone) cell.set_surface(s);
                cell.set_walk(Walk::Walk);
                cell.set_wall(Wall::None);  // [U-359] map rocks are walls now
                cell.set_elevation(0);  // [U-346] no rock hill inside a camp
            }
    };
    for (CellPt c : cur_map().camps) {
        clear_disc(c, 7, Surface::Land, false);
        clear_disc(opposite_camp(c), 7, Surface::Land, false);
    }
    for (CellPt c : cur_map().aggro_camps) {  // [X-97]
        clear_disc(c, 8, Surface::Land, false);
        clear_disc(opposite_camp(c), 8, Surface::Land, false);
    }
    if (cur_map().spirit_island.first >= 0) clear_disc(cur_map().spirit_island, 30, Surface::Land, true);  // [X-86]
    if (allows(Mech::SecretShop))  // [U-678] a secret shop (solid now) stands in its own clearing: no trees through its walls
        for (const CellPt c : cur_map().secret_shops) {
            clear_disc(c, 9, Surface::Land, false);
            clear_disc(mirror(c), 9, Surface::Land, false);
        }
    // [U-690] (sec-smite) the Smite section's places stand in their own clearings (only while their Mech is on: the server and the clients
    // decide it from the same map, version and rule set)
    if (allows(Mech::SmiteCamps) || allows(Mech::SmiteObjectives) || allows(Mech::SoloObjective))
        for (const MonsterSpot& s : cur_map().smite_spots)
            for (int k = 0; k < (s.mirrored ? 2 : 1); ++k) clear_disc(k ? mirror(s.cell) : s.cell, 6, Surface::Land, false);
    if (allows(Mech::BreakableProps))
        for (const auto& [c, kind] : cur_map().props) clear_disc(c, 2, Surface::Land, false), clear_disc(mirror(c), 2, Surface::Land, false);
    if (allows(Mech::MoonPhases) || allows(Mech::SmiteModes))
        for (const CellPt c : cur_map().smite_sites) clear_disc(c, 8, Surface::Land, false);
    if (allows(Mech::SmiteTeleporters))
        for (const CellPt c : cur_map().teleporters) clear_disc(c, 3, Surface::Land, false), clear_disc(mirror(c), 3, Surface::Land, false);
    for (CellPt c : cur_map().buff_camps) {  // [U-366]
        clear_disc(c, 7, Surface::Land, false);
        clear_disc(opposite_camp(c), 7, Surface::Land, false);
    }
    // [U-364] epic islands in the sea + a shallow ford across the sea to each (wade, no swimming)
    for (const EpicSpot& e : cur_map().epics) {
        const CellPt c = e.cell;
        if (cur_map().epic_islands)
            for (int t = -48; t <= 48; t += 2) clear_disc({c.first + t, c.second - t}, 3, Surface::Water, true);
        clear_disc(c, cur_map().epic_islands ? 11 : 10, cur_map().epic_islands ? Surface::Land : Surface::Stone, true);  // [U-420] its pit
    }
    // [U-349] water fountains in both bases: a pond next to every inhibitor (towards the base) and one by the shrine,
    // so waterbenders have a source at home
    const auto& map = cur_map();
    auto pond = [&](CellPt inhib, CellPt base) {
        const int dx = base.first - inhib.first, dy = base.second - inhib.second;
        const double len = std::max(1.0, std::hypot(double(dx), double(dy)));
        clear_disc({inhib.first + int(dx / len * 7), inhib.second + int(dy / len * 7)}, 3, Surface::Water, true);
    };
    for (std::size_t i = 0; i < map.lane_structs.size(); ++i) {
        pond(map.lane_structs[i].inhib, map.base);
        pond(map.away.lane(map.lane_structs, i).inhib, mirror(map.base));
    }
    const CellPt away = map.away.core(map.nexus);
    clear_disc({map.nexus.first - 8, map.nexus.second + 9}, 3, Surface::Water, true);
    clear_disc({away.first + 8, away.second - 9}, 3, Surface::Water, true);
    for (int k = 0; k < 2 && cur_map().portal.first >= 0; ++k) {  // portals: keep the pole centre open [X-54]
        const CellPt p = k ? mirror(cur_map().portal) : cur_map().portal;
        clear_disc(p, 6, Surface::Glacier, true);
    }
}

namespace {
void remember(std::vector<CellTimer>& timers, int x, int y, std::uint32_t raw, std::int64_t at, CellTimerKind k, std::uint32_t maker = 0) {
    for (CellTimer& t : timers)
        if (t.x == x && t.y == y) {  // keep the ORIGINAL cell, extend the time
            t.at_ms = std::max(t.at_ms, at);
            if (k == CellTimerKind::LavaToStone) t.kind = k, t.maker = maker;  // ([U-658] the newest lava's maker)
            return;
        }
    timers.push_back({std::int16_t(x), std::int16_t(y), raw, at, k, false, maker});
}
// [U-679] a tree's next stage: its cell's timer (it keeps the ORIGINAL cell: the whole tree comes back when it ends) gets this kind
// and time (not the later one: a fire put out grows back sooner than it would burn)
void tree_timer(std::vector<CellTimer>& timers, int x, int y, std::uint32_t raw, std::int64_t at, CellTimerKind k) {
    for (CellTimer& t : timers)
        if (t.x == x && t.y == y) {
            t.at_ms = at, t.kind = k;
            return;
        }
    timers.push_back({std::int16_t(x), std::int16_t(y), raw, at, k, false, 0});
}
std::int64_t tree_ms(RuleKey k) { return rule_value(k) / 100; }  // [U-679] (the rule values are in hundredths: ms × 100)
// [U-741] of tree_regrow_ms: the young tree's part (the end of it)
std::int64_t young_ms() { return tree_ms(RuleKey::TreeRegrowMs) * elements::kTreeYoungPct / 100; }
const CellTimer* timer_at(const std::vector<CellTimer>& timers, int x, int y) {
    for (const CellTimer& t : timers)
        if (t.x == x && t.y == y) return &t;
    return nullptr;
}
}  // namespace

void World::raise_wall(std::int32_t x, std::int32_t y, Dir along, std::int32_t length, Wall kind, std::int32_t life_ms,
                       Team by_team, bool earthbending, const WallSpec& ws) {
    // [U-380] n segments of 100 units side by side (at least one), centred on x / y
    const int n = std::max(1, (length + kWallSegLen / 2) / kWallSegLen);
    for (int i = 0; i < n; ++i) {
        const std::int32_t off = (2 * i - (n - 1)) * kWallSegLen / 2;
        raise_segment(x + rot_x(along, off, 0), y + rot_y(along, off, 0), along, kind, life_ms, by_team, earthbending, ws);
    }
}

// [U-402] a drawn wall, [U-614] a wall along the walked path: a segment centre every 100 units of the path
void World::raise_along(const Unit& u, const std::vector<std::pair<std::int32_t, std::int32_t>>& pts, std::int64_t length, std::int64_t reach,
                        Wall kind, std::int32_t life, bool earthbending, const WallSpec& ws) {
    std::int64_t left = length, carry = kWallSegLen / 2;
    for (std::size_t i = 1; i < pts.size() && left > 0; ++i) {
        const auto [ax, ay] = pts[i - 1];
        const auto [bx, by] = pts[i];
        const std::int64_t len = isqrt(dist2(ax, ay, bx, by));
        if (len == 0) continue;
        const Dir along = dir_of(std::int64_t(bx) - ax, std::int64_t(by) - ay);
        std::int64_t at = carry;
        for (; at <= len && left > 0; at += kWallSegLen) {
            const std::int32_t cx = ax + std::int32_t((bx - ax) * at / len), cy = ay + std::int32_t((by - ay) * at / len);
            if (reach <= 0 || dist2(cx, cy, u.ux(), u.uy()) <= reach * reach)  // only within reach
                raise_segment(cx, cy, along, kind, life, u.team, earthbending, ws);
            left -= kWallSegLen;
        }
        carry = at - len;  // how far into the next piece of the path the next centre lies
    }
}

void World::raise_ring(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms, Team by_team, Wall kind,
                       const WallSpec& ws) {
    // [U-380] a ring of segments, each along the tangent; as many as fit on the circle (at least 4)
    const int n = std::max(4, int((2 * 314 * std::int64_t(radius) / 100 + kWallSegLen / 2) / kWallSegLen));
    for (int i = 0; i < n; ++i) {
        const Dir r = kDirs[std::size_t(i * 64 / n) % 64];
        raise_segment(x + r.x * radius / kOne, y + r.y * radius / kOne, Dir{-r.y, r.x}, kind, life_ms, by_team, true, ws);
    }
}

void World::raise_segment(std::int32_t x, std::int32_t y, Dir along, Wall kind, std::int32_t life_ms, Team by_team, bool earthbending,
                          const WallSpec& ws) {
    struct TeamMark {  // [U-436] the cells changed here show at once on by_team's map
        Team& t;
        ~TeamMark() { t = Team::Neutral; }
    } mark{cell_team_};
    cell_team_ = by_team;
    const Dir side{-along.y, along.x};
    std::vector<std::uint32_t> cells;
    const int half_t = std::max(8, ws.thick / 2);
    for (std::int32_t s = -kWallSegLen / 2; s <= kWallSegLen / 2; s += 8)
        for (std::int32_t t = -half_t; t <= half_t; t += 8) {
            const std::int32_t ux = x + rot_x(along, s, 0) + side.x * t / kOne, uy = y + rot_y(along, s, 0) + side.y * t / kOne;
            if (ux < 0 || uy < 0) continue;  // [U-383]
            const int cx = ux / kCellUnits, cy = uy / kCellUnits;
            if (!Grid::in_bounds(cx, cy) || protected_cell(cx, cy)) continue;
            // [U-383] a cell some other timer owns (a burned tree regrowing, frozen water…) is skipped: its timer would
            // decide when the wall falls
            if (std::ranges::any_of(cell_timers, [&](const CellTimer& tm) { return tm.x == cx && tm.y == cy; })) continue;
            const std::uint32_t key = std::uint32_t(cy) * kGridSize + std::uint32_t(cx);
            if (std::ranges::find(cells, key) != cells.end()) continue;
            const Cell c = grid.at(cx, cy);
            if (c.surface() == Surface::DeepWater && kind != Wall::Ice) continue;
            if (c.wall() != Wall::None) continue;  // never on top of another wall
            cells.push_back(key);
        }
    if (cells.empty()) return;
    const std::uint32_t id = next_seg_++;
    WallSeg& seg = segs[id];
    seg = {ws.hp, ws.hp, cells, now_ms + life_ms, x, y, along, std::int16_t(ws.thick), std::uint8_t(ws.level), std::uint8_t(kind), by_team};
    // [U-380] who stands on it: a unit whose whole body fits on the segment is LIFTED on top (the cells it stands on
    // become walkable at the raised level); everybody else is pushed out of it as before
    bool lifted = false;
    for (const Unit& o : units) {
        if (!o.alive || o.flying() || o.is_structure() || o.kind == UnitKind::Inhibitor) continue;
        const Shape body = hitbox(o);
        bool touches_seg = false, fits = true;
        for (int i = 0; i < body.n; ++i)
            for (int k = -1; k < 64; k += 8) {
                const Circle& c = body.c[i];
                const std::int32_t px = k < 0 ? c.x : c.x + kDirs[k].x * (c.r - 1) / kOne;
                const std::int32_t py = k < 0 ? c.y : c.y + kDirs[k].y * (c.r - 1) / kOne;
                const std::uint32_t key = std::uint32_t(py / kCellUnits) * kGridSize + std::uint32_t(px / kCellUnits);
                const bool in = std::ranges::find(cells, key) != cells.end();
                touches_seg |= in;
                fits &= in;
            }
        if (touches_seg && fits) lifted = true;
    }
    for (const std::uint32_t key : cells) {
        const int cx = int(key % kGridSize), cy = int(key / kGridSize);
        Cell c = grid.at(cx, cy);
        remember(cell_timers, cx, cy, c.raw(), now_ms + life_ms, CellTimerKind::Restore);
        c.set_wall(kind);
        c.set_temp_elevation(c.elevation() + ws.level);  // [U-380] 1 or 2 levels high
        c.set_temp_walkable(lifted);                     // somebody stands on it: its top is ground for them
        if (kind == Wall::Stone || kind == Wall::Metal) c.set_vision_fog(SenseBlock::Full);
        c.set_skill_fog(SenseBlock::Full);
        set_cell(cx, cy, c);
        walls[key] = {ws.hp, ws.hp, id};
        if (earthbending) {
            earth_events.push_back({cx, cy});
            earth_event_team.push_back(by_team);
        }
    }
}

void World::raise_pillar(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms, Team by_team) {
    struct TeamMark {  // [U-436] the cells changed here show at once on by_team's map
        Team& t;
        ~TeamMark() { t = Team::Neutral; }
    } mark{cell_team_};
    cell_team_ = by_team;
    const int r = radius / kCellUnits;
    const int ccx = x / kCellUnits, ccy = y / kCellUnits;
    for (int cy = ccy - r; cy <= ccy + r; ++cy)
        for (int cx = ccx - r; cx <= ccx + r; ++cx) {
            if (!Grid::in_bounds(cx, cy) || (cx - ccx) * (cx - ccx) + (cy - ccy) * (cy - ccy) > r * r || protected_cell(cx, cy)) continue;
            // [U-434] never under the caster's own team (the knock-up is for enemies; allies are not lifted / trapped)
            const Circle cell{cx * kCellUnits + kCellUnits / 2, cy * kCellUnits + kCellUnits / 2, kCellUnits / 2};
            if (std::ranges::any_of(units, [&](const Unit& o) { return o.alive && o.team == by_team && !o.is_structure() && touches(hitbox(o), cell); }))
                continue;
            raise_ground(cx, cy, 2, now_ms + life_ms);  // [U-45][U-93] 2 levels: cannot walk up; [U-440] adds to earlier raises
            earth_events.push_back({cx, cy});
            earth_event_team.push_back(by_team);
        }
}

void World::lava_pool(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms, std::uint32_t maker) {
    const int r = std::max(1, radius / kCellUnits);
    const int ccx = x / kCellUnits, ccy = y / kCellUnits;
    for (int cy = ccy - r; cy <= ccy + r; ++cy)
        for (int cx = ccx - r; cx <= ccx + r; ++cx) {
            if (!Grid::in_bounds(cx, cy) || (cx - ccx) * (cx - ccx) + (cy - ccy) * (cy - ccy) > r * r || protected_cell(cx, cy)) continue;
            Cell c = grid.at(cx, cy);
            if (c.surface() == Surface::DeepWater) continue;
            if (c.surface() == Surface::Water) {  // lava on water → steam [X-57]
                steam_cloud(cx * kCellUnits + 16, cy * kCellUnits + 16, 32, 3'000);
                continue;
            }
            if (c.tree_stands() || c.bush() == Bush::Alive) {  // [U-227] lava burns trees too ([U-679] down at once)
                burn_cell(cx, cy, true);
                c = grid.at(cx, cy);
            }
            remember(cell_timers, cx, cy, c.raw(), now_ms + life_ms, CellTimerKind::LavaToStone, maker);
            c.set_surface(Surface::Magma);
            set_cell(cx, cy, c);
        }
}

// [U-658] lava burns everyone on it: the map's own (no cell timer) is nobody's and burns all the same; lava a skill left is its
// maker's, and their own team takes lava_friendly_pct of its burn
LavaCell World::lava_cell(const Unit& u, int cx, int cy) const {
    if (!Grid::in_bounds(cx, cy) || grid.at(cx, cy).surface() != Surface::Magma) return {};
    const auto t = std::ranges::find_if(cell_timers, [&](const CellTimer& c) { return c.x == cx && c.y == cy; });
    LavaCell l{.by = t != cell_timers.end() ? find(t->maker) : nullptr, .pct = 10'000, .left = t != cell_timers.end() && t->kind == CellTimerKind::LavaToStone};
    if (l.by && l.by->team == u.team) l.pct = own_lava_pct(l.by->id);
    return l;
}

void World::steam_cloud(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms) {
    add_cloud(CloudKind::Steam, x, y, radius, life_ms);
}

// [U-241] clouds are their own objects (not cell edits): they block vision like walls for both teams
// [fin-bending] [U-247] snow an airbender can bend within `range` of u: a snow cloud (taken: it is bent away from there, so the
// nearest one goes), else the snow of the ground — glacier, an ice wall, an ice patch (they stay)
std::ptrdiff_t World::find_snow(const Unit& u, std::int32_t range) const {
    std::ptrdiff_t best = -1;
    std::int64_t bd = -1;
    for (std::size_t i = 0; i < clouds.size(); ++i)
        if (const Cloud& c = clouds[i]; c.kind == CloudKind::Snow && c.until_ms > now_ms)
            if (const std::int64_t d = dist2(c.x, c.y, u.ux(), u.uy()); d <= std::int64_t(range + c.radius) * (range + c.radius) && (bd < 0 || d < bd))
                bd = d, best = std::ptrdiff_t(i);
    if (best >= 0) return best;
    const auto ground = std::ptrdiff_t(clouds.size());
    if (std::ranges::any_of(clouds, [&](const Cloud& c) {
            return c.kind == CloudKind::IcePatch && dist2(c.x, c.y, u.ux(), u.uy()) <= std::int64_t(range + c.radius) * (range + c.radius);
        }))
        return ground;
    const int r = range / kCellUnits + 1, cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
    for (int y = cy - r; y <= cy + r; ++y)
        for (int x = cx - r; x <= cx + r; ++x)
            if (Grid::in_bounds(x, y) && (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r)
                if (const Cell c = grid.at(x, y); c.surface() == Surface::Glacier || c.wall() == Wall::Ice) return ground;
    return -1;
}

void World::add_cloud(CloudKind k, std::int32_t x, std::int32_t y, std::int32_t radius, std::int64_t ms) {
    // [U-516] a skill flying over lava or fire adds one every tick: one cloud per spot (they were stacking up to hundreds, and
    // every cloud costs vision work each tick)
    radius = std::max(24, radius);
    for (Cloud& c : clouds)
        if (c.kind == k && dist2(c.x, c.y, x, y) <= std::int64_t(std::min(c.radius, radius)) * std::min(c.radius, radius) / 4) {
            c.radius = std::max(c.radius, radius), c.until_ms = std::max(c.until_ms, now_ms + ms);
            return;
        }
    if (clouds.size() >= 400) clouds.erase(clouds.begin());
    clouds.push_back({x, y, radius, now_ms + ms, k});
}

// [U-225][U-241] lava under water / Heat Draw: the lava stops at once and cools into plain stone ground
void World::cool_lava(std::int32_t x, std::int32_t y, std::int32_t radius) {
    const int r = std::max(1, radius / kCellUnits), ccx = x / kCellUnits, ccy = y / kCellUnits;
    for (CellTimer& t : cell_timers)
        if (t.kind == CellTimerKind::LavaToStone && (t.x - ccx) * (t.x - ccx) + (t.y - ccy) * (t.y - ccy) <= r * r) {
            Cell c(t.raw);
            if (c.surface() != Surface::Water && c.surface() != Surface::DeepWater) c.set_surface(Surface::Stone);
            t.raw = c.raw();
            t.kind = CellTimerKind::Restore;
            t.at_ms = now_ms;  // restore now → stone ground, no wall
        }
}


// [U-188] water (deep or shallow) → walkable glacier ice for a while, then back to water
void World::freeze_water(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms) {
    const int r = std::max(1, radius / kCellUnits);
    const int ccx = x / kCellUnits, ccy = y / kCellUnits;
    for (int cy = ccy - r; cy <= ccy + r; ++cy)
        for (int cx = ccx - r; cx <= ccx + r; ++cx) {
            if (!Grid::in_bounds(cx, cy) || (cx - ccx) * (cx - ccx) + (cy - ccy) * (cy - ccy) > r * r) continue;
            Cell c = grid.at(cx, cy);
            if (c.surface() != Surface::DeepWater && c.surface() != Surface::Water) continue;
            remember(cell_timers, cx, cy, c.raw(), now_ms + life_ms, CellTimerKind::Restore);
            c.set_surface(Surface::Glacier);
            c.set_walk(Walk::Walk);
            c.set_temp_walkable(true);
            set_cell(cx, cy, c);
        }
}

// [U-14] burns now, regrows later (bushes fast). [U-679][U-741] a tree in stages, the same every time (the Interactions page, "Trees
// and fire"): fire touching it, it CATCHES (its leaves still on, embers in its crown) for kTreeCatchMs — water then saves it —, then it
// burns (ignite_tree). Fire on a tree that already catches or burns changes nothing. down: burnt at once (lava). A bush burns at once.
void World::burn_cell(int cx, int cy, bool down) {
    Cell c = grid.at(cx, cy);
    const std::uint32_t orig = c.raw();
    const std::int32_t x = cx * kCellUnits + kCellUnits / 2, y = cy * kCellUnits + kCellUnits / 2;
    const bool bush = c.bush() == Bush::Alive;
    if (bush) {
        c.set_bush(Bush::Burned);
        if (c.tree() != Tree::Alive) c.set_vision_fog(SenseBlock::None);  // (a tree with its leaves still hides it)
    }
    if (down && (c.tree() == Tree::Alive || c.tree_burning())) {  // (with its leaves, or bare after a fire was put out, or burning)
        c.set_tree(Tree::Burned);
        c.set_tree_bare(false);
        c.set_vision_fog(SenseBlock::None);  // (no leaves: it is seen through)
        c.set_skill_fog(SenseBlock::None);
        fire_out(cx, cy);
        add_cloud(CloudKind::Smoke, x, y, 40, elements::kSmokeMs);  // [U-241]
        add_glow(x, y, 140, 95, elements::kTreeFireMs);             // [U-256]
        tree_timer(cell_timers, cx, cy, orig, now_ms + tree_ms(RuleKey::TreeRegrowMs) - young_ms(), CellTimerKind::Sapling);  // (a bush there comes back with the tree)
        set_cell(cx, cy, c);
        return;
    }
    if (!down && c.tree() == Tree::Alive) {
        const CellTimer* t = timer_at(cell_timers, cx, cy);
        if (!t || t->kind != CellTimerKind::Catch) {  // [U-741] it catches
            tree_timer(cell_timers, cx, cy, orig, now_ms + elements::kTreeCatchMs, CellTimerKind::Catch);
            add_cloud(CloudKind::Embers, x, y, kCellUnits / 2, elements::kTreeCatchMs);
        }
        if (bush) set_cell(cx, cy, c);
        return;
    }
    if (!bush) return;
    remember(cell_timers, cx, cy, orig, now_ms + elements::kBushRegrowMs, CellTimerKind::Regrow);
    set_cell(cx, cy, c);
}

// [U-741] the catching ended (or a test): the leaves are gone (it is seen through), the trunk stands and burns tree_burn_ms — flames,
// smoke and a light all that time; water puts it out —, then it falls (BurnDown). The spread: a standing tree between two burning ones
// (in a row or a column) catches; no other spreading (it used to jump to a random neighbour 12 % of the time)
void World::ignite_tree(int cx, int cy) {
    Cell c = grid.at(cx, cy);
    if (c.tree() != Tree::Alive) {  // (broken, burnt or changed meanwhile: a catching that never burns gives the cell back)
        for (CellTimer& t : cell_timers)
            if (t.x == cx && t.y == cy && t.kind == CellTimerKind::Catch) t.kind = CellTimerKind::Regrow, t.at_ms = now_ms;
        return;
    }
    const std::uint32_t orig = c.raw();
    const std::int32_t x = cx * kCellUnits + kCellUnits / 2, y = cy * kCellUnits + kCellUnits / 2;
    const std::int64_t burn = tree_ms(RuleKey::TreeBurnMs);
    c.set_tree(Tree::Burned);
    c.set_tree_bare(true);  // [U-679] burning: bare, standing
    c.set_vision_fog(SenseBlock::None);
    c.set_skill_fog(SenseBlock::None);
    if (c.bush() == Bush::Alive) c.set_bush(Bush::Burned);
    fire_out(cx, cy);  // (its embers)
    add_cloud(CloudKind::Smoke, x, y, 40, burn);  // [U-241]
    add_glow(x, y, 140, 95, burn);                // [U-256] it lights its area while it burns
    tree_timer(cell_timers, cx, cy, orig, now_ms + burn, CellTimerKind::BurnDown);
    set_cell(cx, cy, c);
    for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        const int nx = cx + dx, ny = cy + dy, fx = cx + 2 * dx, fy = cy + 2 * dy;
        if (Grid::in_bounds(fx, fy) && grid.at(nx, ny).tree() == Tree::Alive && grid.at(fx, fy).tree_burning()) burn_cell(nx, ny);
    }
}

// [U-741] a fire on that cell ended (put out, broken, burnt down at once): its light, smoke and embers go with it
void World::fire_out(int cx, int cy) {
    const std::int32_t x = cx * kCellUnits + kCellUnits / 2, y = cy * kCellUnits + kCellUnits / 2;
    std::erase_if(glows, [&](const TimedLight& g) { return g.l.x == x && g.l.y == y; });
    std::erase_if(clouds, [&](const Cloud& cl) { return (cl.kind == CloudKind::Smoke || cl.kind == CloudKind::Embers) && cl.x == x && cl.y == y; });
}

// a tree / bush broken, not burned: the same regrow time, no smoke ([U-657] also cut or eaten by items; [U-679] a burning trunk too)
void World::break_cell(int cx, int cy) {
    const Cell cell = grid.at(cx, cy);
    if (!cell.tree_stands() && cell.bush() != Bush::Alive) return;
    Cell broken = cell;
    broken.set_tree(cell.tree_stands() ? Tree::Destroyed : cell.tree());
    broken.set_tree_bare(false);
    broken.set_bush(cell.bush() == Bush::Alive ? Bush::Burned : cell.bush());
    broken.set_vision_fog(SenseBlock::None);
    broken.set_skill_fog(SenseBlock::None);
    if (cell.tree_stands()) {  // [U-679] ([U-741] a young tree first; a fire on it is out)
        tree_timer(cell_timers, cx, cy, cell.raw(), now_ms + tree_ms(RuleKey::TreeRegrowMs) - young_ms(), CellTimerKind::Sapling);
        fire_out(cx, cy);
    } else {
        remember(cell_timers, cx, cy, cell.raw(), now_ms + tree_ms(RuleKey::TreeRegrowMs), CellTimerKind::Regrow);
    }
    set_cell(cx, cy, broken);
}

// [U-679] water (water, ice, mud) on a burning tree puts the fire out: the bare trunk keeps standing and its leaves grow back after
// tree_leaves_ms (much sooner than a whole tree); a little steam where it hissed out. [U-741] on a catching tree: no fire at all (it
// keeps its leaves; one put out before stays bare as it was)
void World::douse_trees(const Effect& e) {
    if (e.sub != SubElement::Water && e.sub != SubElement::Ice && e.sub != SubElement::Mud) return;
    Shape sh;
    bool have = false, saved = false;
    for (CellTimer& t : cell_timers) {
        if (t.kind != CellTimerKind::BurnDown && t.kind != CellTimerKind::Catch) continue;
        if (!have) sh = shape_of(e), have = true;
        const std::int32_t x = t.x * kCellUnits + kCellUnits / 2, y = t.y * kCellUnits + kCellUnits / 2;
        if (!touches(sh, Circle{x, y, kCellUnits / 2})) continue;
        Cell c = grid.at(t.x, t.y);
        if (t.kind == CellTimerKind::Catch && c.raw() == t.raw) {
            t.at_ms = -1, saved = true;  // (the cell is as it was: its timer goes, below)
        } else if (t.kind == CellTimerKind::Catch) {
            t.kind = CellTimerKind::Regrow;  // (a bush it burnt, or leaves burnt before, grow back as usual)
            t.at_ms = now_ms + (c.tree_bare() ? tree_ms(RuleKey::TreeLeavesMs) : elements::kBushRegrowMs);
        } else {
            c.set_tree(Tree::Alive);  // (still bare)
            set_cell(t.x, t.y, c);
            t.kind = CellTimerKind::Regrow;
            t.at_ms = now_ms + tree_ms(RuleKey::TreeLeavesMs);
        }
        fire_out(t.x, t.y);
        add_cloud(CloudKind::Steam, x, y, 32, 1'200);
    }
    if (saved) std::erase_if(cell_timers, [](const CellTimer& t) { return t.at_ms < 0; });
}

// [U-227][U-244] trees under the skill burn (fire) or break (other destroyers); fire on the ground keeps burning
void World::scorch(const Effect& e, bool patch) {
    douse_trees(e);  // [U-679]
    if (!e.def) return;
    const bool fire = fire_family(e.sub) || e.sub == SubElement::Lava;
    const bool trees = e.def->destroys_trees < 0 ? fire : e.def->destroys_trees > 0;
    const bool ground = e.def->burns_ground < 0
                            ? fire_family(e.sub) && (e.kind == FxKind::Burst || e.kind == FxKind::Field || e.kind == FxKind::Cone)
                            : e.def->burns_ground > 0;
    const Shape sh = shape_of(e);
    if (trees)
        for (int i = 0; i < sh.n; ++i) {
            const Circle& c = sh.c[i];
            const int r = c.r / kCellUnits;
            for (int y = c.y / kCellUnits - r; y <= c.y / kCellUnits + r; ++y)
                for (int x = c.x / kCellUnits - r; x <= c.x / kCellUnits + r; ++x) {
                    if (!Grid::in_bounds(x, y) || !touches(c, Circle{x * kCellUnits + 16, y * kCellUnits + 16, 0})) continue;
                    const Cell cell = grid.at(x, y);
                    if (!cell.tree_stands() && cell.bush() != Bush::Alive) continue;  // ([U-679] a burning trunk breaks too)
                    if (fire) burn_cell(x, y);
                    else break_cell(x, y);
                }
        }
    if (ground && patch && e.kind != FxKind::Field) {  // a small burning patch where it landed
        Effect g;
        g.kind = FxKind::Field;
        g.team = e.team;
        g.owner = e.owner;
        g.sub = SubElement::Fire;
        g.flow = Flow::Fire;
        g.x = e.x;
        g.y = e.y;
        g.radius = std::max(40, e.kind == FxKind::Cone ? e.width / 3 : e.radius * 2 / 3);
        g.damage = elements::kBurningGroundDps / 200;  // per 0.5 s tick, points
        g.tick_ms = 500;
        g.end_ms = now_ms + elements::kBurningGroundMs;
        g.next_tick_ms = now_ms + 500;
        g.light = 128;
        g.src = e.src;
        if (e.kind == FxKind::Cone) {  // the far half of the cone
            g.x = e.x + e.dir.x * (e.length * 2 / 3) / kOne * kSub;
            g.y = e.y + e.dir.y * (e.length * 2 / 3) / kOne * kSub;
        }
        // [U-383] spawned after this tick's effect loop (never moves effects that are in use); it gets its id then. ([fin-bending]
        // The two lines that followed gave a new id to fx.back() — another, living effect — so e.g. a lifted stone lost its owner's
        // track (AbilityRt::boulder) and the client saw that effect vanish and a new one appear.)
        fx_pending_.push_back(g);
    }
}

// [U-356] lava lying on the ground melts the walls around it; ice cools it (its rest time is halved once)
void World::lava_melts_walls() {
    if (now_ms < lava_melt_next_) return;
    lava_melt_next_ = now_ms + elements::kLavaMeltMs;
    constexpr int kDx[] = {1, -1, 0, 0, 0}, kDy[] = {0, 0, 1, -1, 0};
    for (std::size_t i = 0; i < cell_timers.size(); ++i) {
        if (cell_timers[i].kind != CellTimerKind::LavaToStone) continue;
        const int lx = cell_timers[i].x, ly = cell_timers[i].y;
        for (int k = 0; k < 5; ++k) {
            const int cx = lx + kDx[k], cy = ly + kDy[k];
            if (!Grid::in_bounds(cx, cy)) continue;
            const Wall w = grid.at(cx, cy).wall();
            if (w == Wall::None) continue;
            damage_wall(cx, cy, w == Wall::Ice ? elements::kLavaMeltIce : w == Wall::Metal ? elements::kLavaMeltMetal : elements::kLavaMeltStone);
            CellTimer& t = cell_timers[i];  // damage_wall may not grow the list, but keep the reference fresh
            if (w == Wall::Ice && !t.iced) {
                t.iced = true;
                if (t.at_ms > now_ms) t.at_ms = now_ms + (t.at_ms - now_ms) / 2;
            }
        }
    }
}

// [?-41] Stone Push on a raised wall: the whole wall (everything raised together with that piece) slides away from the bender, step by step.
// Stone and metal only. Units are pushed out as by any rising wall; it stops where the ground does not allow it.
// [fin-bending] [U-314] the weight of a wall: the area of every piece raised together with this one (the pieces a push moves)
std::int32_t World::wall_group_weight(std::uint32_t seg) const {
    const auto it = segs.find(seg);
    if (it == segs.end()) return 0;
    std::int64_t area = 0;
    for (const auto& [id, sg] : segs)
        if (sg.until_ms == it->second.until_ms && sg.team == it->second.team && sg.kind == it->second.kind) area += std::int64_t(kWallSegLen) * sg.thick;
    return wall_weight(area);
}

int World::push_wall(Unit& u, std::int32_t tx, std::int32_t ty, std::int32_t range, std::int32_t power) {
    std::uint32_t best = 0;
    std::int64_t bd = 160LL * 160;
    for (const auto& [id, sg] : segs) {
        if (sg.kind != std::uint8_t(Wall::Stone) && sg.kind != std::uint8_t(Wall::Metal)) continue;
        if (dist2(sg.x, sg.y, u.ux(), u.uy()) > std::int64_t(range) * range) continue;
        if (const std::int64_t dd = dist2(sg.x, sg.y, tx, ty); dd < bd || (dd == bd && id < best)) bd = dd, best = id;
    }
    if (!best) return 0;
    if (const std::int32_t wt = wall_group_weight(best); wt > power) {  // [fin-bending] [U-314] a weak skill cannot bend a heavy wall
        refuse(u, std::format("too heavy to bend: wall weight {:.2f}, your bending {:.2f}", wt / 100.0, power / 100.0));
        return 2;
    }
    const WallSeg& first = segs[best];
    WallMove m;
    for (const auto& [id, sg] : segs)
        if (sg.until_ms == first.until_ms && sg.team == first.team && sg.kind == first.kind) m.segs.push_back(id);
    std::ranges::sort(m.segs);
    const Dir away = dir_of(std::int64_t(first.x) - u.ux(), std::int64_t(first.y) - u.uy());
    m.dx = away.x * 40 / kOne, m.dy = away.y * 40 / kOne;
    m.steps = 8, m.next_ms = now_ms;
    wall_moves_.push_back(std::move(m));
    return 1;
}

void World::step_wall_moves() {
    for (WallMove& m : wall_moves_) {
        if (m.next_ms > now_ms || m.steps <= 0) continue;
        m.next_ms = now_ms + 70, --m.steps;
        std::vector<std::uint32_t> moved;
        const std::uint32_t before = next_seg_;
        for (const std::uint32_t id : m.segs) {
            const auto it = segs.find(id);
            if (it == segs.end()) continue;  // (it fell on the way)
            const WallSeg was = it->second;
            cell_public_ = true;
            for (const std::uint32_t k : was.cells) {  // the old place comes back at once
                const int x = int(k % kGridSize), y = int(k / kGridSize);
                walls.erase(k);
                const auto t = std::ranges::find_if(cell_timers, [&](const CellTimer& tm) { return tm.x == x && tm.y == y; });
                if (t != cell_timers.end()) {
                    set_cell(x, y, Cell(t->raw));
                    *t = cell_timers.back();
                    cell_timers.pop_back();
                }
            }
            cell_public_ = false;
            segs.erase(it);
            WallSpec ws;
            ws.hp = was.hp, ws.level = was.level, ws.thick = was.thick;
            raise_segment(was.x + m.dx, was.y + m.dy, was.along, Wall(was.kind), std::int32_t(std::max<std::int64_t>(100, was.until_ms - now_ms)), was.team, false, ws);
        }
        for (std::uint32_t id = before; id < next_seg_; ++id)
            if (segs.contains(id)) moved.push_back(id);
        m.segs = std::move(moved);
    }
    std::erase_if(wall_moves_, [](const WallMove& m) { return m.steps <= 0 || m.segs.empty(); });
}

void World::step_terrain() {
    step_wall_moves();  // [?-41]
    for (Cloud& c : clouds)  // [U-513] a puddle dries into the ground: it leaves mud (on earth; not when it was taken as a source)
        if (c.kind == CloudKind::Puddle && !c.used && c.until_ms <= now_ms) {
            const int cx = c.x / kCellUnits, cy = c.y / kCellUnits;
            if (Grid::in_bounds(cx, cy) && earth_bendable(grid.at(cx, cy).surface()) && grid.at(cx, cy).surface() != Surface::Water)
                c.kind = CloudKind::Mud, c.until_ms = now_ms + elements::kMudMs;
        }
    std::erase_if(clouds, [&](const Cloud& c) { return c.until_ms <= now_ms; });
    lava_melts_walls();
    step_elevation();  // [U-440]
    if (tick % cfg.tick_hz == 0) std::erase_if(segs, [&](const auto& kv) { return kv.second.until_ms + 1'000 < now_ms; });  // [U-380]
    std::vector<Unit*> displaced;  // [cmp-lol] who stands on terrain that came back: moved once after the loop (was: once per cell)
    for (std::size_t i = 0; i < cell_timers.size();) {
        CellTimer& t = cell_timers[i];
        if (t.at_ms > now_ms) {
            ++i;
            continue;
        }
        if (t.kind == CellTimerKind::LavaToStone &&  // [U-356] most lava cools into plain ground
            (std::uint32_t(t.x) * 73'856'093u ^ std::uint32_t(t.y) * 19'349'663u ^ std::uint32_t(now_ms / 1000)) % 100 >= std::uint32_t(elements::kLavaRockPct)) {
            t.kind = CellTimerKind::Restore;
            continue;  // restored by the next pass of this loop
        }
        if (t.kind == CellTimerKind::BurnDown) {  // [U-679] burnt down: a burnt tree everybody walks through; the whole tree grows back later
            Cell c = grid.at(t.x, t.y);
            c.set_tree_bare(false);
            cell_public_ = true;  // (by time, like regrowth)
            set_cell(t.x, t.y, c);
            cell_public_ = false;
            t.kind = CellTimerKind::Sapling;  // [U-741] (a young tree first)
            t.at_ms = now_ms + tree_ms(RuleKey::TreeRegrowMs) - young_ms();
            ++i;
            continue;
        }
        if (t.kind == CellTimerKind::Sapling) {  // [U-741] regrowing: a young tree (walked and seen through), then the whole tree
            Cell c = grid.at(t.x, t.y);
            c.set_tree(Tree::Destroyed);
            c.set_tree_bare(true);
            cell_public_ = true;
            set_cell(t.x, t.y, c);
            cell_public_ = false;
            t.kind = CellTimerKind::Regrow;
            t.at_ms = now_ms + young_ms();
            ++i;
            continue;
        }
        if (t.kind == CellTimerKind::Catch) {  // [U-741] it caught: it burns
            const int x = t.x, y = t.y;
            ++i;
            ignite_tree(x, y);  // (it may add timers: t is not used after it)
            continue;
        }
        if (t.kind == CellTimerKind::LavaToStone) {  // [X-56] cooled lava = a small stone rock for 4 s
            Cell c = grid.at(t.x, t.y);
            c.set_surface(Cell(t.raw).surface());
            c.set_wall(Wall::Stone);
            c.set_vision_fog(SenseBlock::Full);
            set_cell(t.x, t.y, c);
            add_wall_cell(t.x, t.y, Wall::Stone);
            t.kind = CellTimerKind::Restore;
            t.at_ms = now_ms + kStoneWallLifeMs;
            ++i;
            continue;
        }
        cell_public_ = true;  // [U-288] regrowth, walls falling, lava cooling: everybody's map shows it, seen or not
        if (const Cell was = grid.at(t.x, t.y); was.wall() != Wall::None && Cell(t.raw).wall() == Wall::None &&
            std::ranges::none_of(wall_breaks, [&](const WallBreak& b) { return b.x == t.x && b.y == t.y && b.ms == now_ms; }))
            wall_breaks.push_back({t.x, t.y, 0, 0, std::uint8_t(was.wall()), now_ms});  // [U-341] crumbles by time
        set_cell(t.x, t.y, Cell(t.raw));
        cell_public_ = false;
        // [U-439] terrain that comes BACK by itself (a map rock, a tree regrowing): whoever stands there is moved to the
        // closest free spot. (Walls made by skills trap on purpose; they are raised, not restored.)
        if (const Cell back(t.raw); back.wall() != Wall::None || back.tree_stands() || back.walk() == Walk::Blocked) {
            const Circle cell{t.x * kCellUnits + kCellUnits / 2, t.y * kCellUnits + kCellUnits / 2, kCellUnits / 2};
            for (Unit& o : units)
                if (o.alive && !o.flying() && !o.is_structure() && o.kind != UnitKind::Inhibitor && touches(hitbox(o), cell) &&
                    std::ranges::find(displaced, &o) == displaced.end())
                    displaced.push_back(&o);
        }
        t = cell_timers.back();
        cell_timers.pop_back();
    }
    for (Unit* o : displaced) place_on_walkable(*o);
}

}  // namespace em

namespace em {

// ---------------------------------------------------------------- [U-288] walls with HP
void World::add_wall_cell(int cx, int cy, Wall kind) {
    const std::int32_t hp = wall_max_hp(kind);
    if (hp > 0) walls[std::uint32_t(cy) * kGridSize + std::uint32_t(cx)] = {hp, hp};
}

// [U-614] temporary bushes (Ivern W): free, walkable, dry ground in the circle becomes brush for `ms`, then it is as before
void World::grow_bushes(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t ms) {
    const int r = radius / kCellUnits + 1, cx0 = x / kCellUnits, cy0 = y / kCellUnits;
    for (int cy = cy0 - r; cy <= cy0 + r; ++cy)
        for (int cx = cx0 - r; cx <= cx0 + r; ++cx) {
            if (!Grid::in_bounds(cx, cy) || protected_cell(cx, cy) ||
                dist2(cx * kCellUnits + kCellUnits / 2, cy * kCellUnits + kCellUnits / 2, x, y) > std::int64_t(radius) * radius)
                continue;
            Cell c = grid.at(cx, cy);
            if (c.wall() != Wall::None || c.walk() != Walk::Walk || c.tree_stands() || c.bush() == Bush::Alive ||
                c.surface() == Surface::Water || c.surface() == Surface::DeepWater || c.surface() == Surface::Magma)
                continue;
            remember(cell_timers, cx, cy, c.raw(), now_ms + ms, CellTimerKind::Restore);
            c.set_bush(Bush::Alive);
            c.set_vision_fog(SenseBlock::Brush);
            set_cell(cx, cy, c);
        }
}

// [U-614] bushes cut by a hit (an autoattack on a bush, a skill with cuts_bushes): gone, they grow back like burned ones
void World::cut_bushes(std::int32_t x, std::int32_t y, std::int32_t radius) {
    const int r = radius / kCellUnits + 1, cx0 = x / kCellUnits, cy0 = y / kCellUnits;
    for (int cy = cy0 - r; cy <= cy0 + r; ++cy)
        for (int cx = cx0 - r; cx <= cx0 + r; ++cx) {
            if (!Grid::in_bounds(cx, cy) || dist2(cx * kCellUnits + kCellUnits / 2, cy * kCellUnits + kCellUnits / 2, x, y) > std::int64_t(radius + kCellUnits / 2) * (radius + kCellUnits / 2))
                continue;
            Cell c = grid.at(cx, cy);
            if (c.bush() != Bush::Alive) continue;
            remember(cell_timers, cx, cy, c.raw(), now_ms + elements::kBushRegrowMs, CellTimerKind::Regrow);
            c.set_bush(Bush::Burned);
            c.set_vision_fog(SenseBlock::None);
            cell_public_ = true;
            set_cell(cx, cy, c);
            cell_public_ = false;
        }
}

// [U-359] one cell of rock where a thrown rock landed (only on free, walkable ground); a magma rock glows a moment
void World::drop_rock(std::int32_t x, std::int32_t y, bool magma) {
    if (x < 0 || y < 0) return;  // [U-383] (−31 / 32 would be cell 0)
    const int cx = x / kCellUnits, cy = y / kCellUnits;
    if (!Grid::in_bounds(cx, cy) || protected_cell(cx, cy)) return;
    Cell c = grid.at(cx, cy);
    if (c.wall() != Wall::None || c.walk() != Walk::Walk || c.tree_stands() || c.surface() == Surface::Water ||
        c.surface() == Surface::DeepWater || c.surface() == Surface::Magma)
        return;
    const Circle cell{cx * kCellUnits + kCellUnits / 2, cy * kCellUnits + kCellUnits / 2, kCellUnits / 2};
    for (const Unit& o : units)
        if (o.alive && !o.flying() && touches(hitbox(o), cell)) return;  // never on somebody
    remember(cell_timers, cx, cy, c.raw(), now_ms + elements::kThrownRockMs, CellTimerKind::Restore);
    c.set_wall(Wall::Stone);
    c.set_skill_fog(SenseBlock::Full);
    set_cell(cx, cy, c);
    add_wall_cell(cx, cy, Wall::Stone);
    if (magma) add_glow(x, y, 96, 80, 3'000);
}

// [U-440] raised ground in layers: 1 + 1 = 2 where two raises overlap; each layer ends on its own time
void World::raise_ground(int cx, int cy, int amount, std::int64_t until_ms) {
    if (!Grid::in_bounds(cx, cy) || amount == 0) return;
    elev_layers_.push_back({std::int16_t(cx), std::int16_t(cy), std::int8_t(amount), until_ms});
    apply_elevation(cx, cy);
}

void World::apply_elevation(int cx, int cy) {
    Cell c = grid.at(cx, cy);
    if (c.wall() != Wall::None) return;  // a wall segment keeps its own height
    int sum = 0;
    for (const ElevLayer& l : elev_layers_)
        if (l.x == cx && l.y == cy && l.until_ms > now_ms) sum += l.amount;
    if (sum == 0) c.clear_temp_elevation();
    else c.set_temp_elevation(c.elevation() + sum);
    set_cell(cx, cy, c);
}

void World::step_elevation() {
    std::vector<std::pair<int, int>> ended;
    std::erase_if(elev_layers_, [&](const ElevLayer& l) {
        if (l.until_ms > now_ms) return false;
        ended.push_back({l.x, l.y});
        return true;
    });
    cell_public_ = true;  // (ground sinking back by time: every map shows it, like walls falling)
    for (const auto& [x, y] : ended) apply_elevation(x, y);
    cell_public_ = false;
}

bool World::mud_at(std::int32_t x, std::int32_t y) const {
    for (const Cloud& p : clouds)
        if (p.kind == CloudKind::Mud && dist2(p.x, p.y, x, y) <= std::int64_t(p.radius) * p.radius) return true;
    return false;
}

bool World::rock_source_at(std::int32_t x, std::int32_t y) const {
    const int cx = x / kCellUnits, cy = y / kCellUnits;
    // [U-513] earth from mud (fully) and from under shallow water (it keeps its look of shallow water)
    if (x >= 0 && y >= 0 && (mud_at(x, y) || (Grid::in_bounds(cx, cy) && (grid.at(cx, cy).surface() == Surface::Water || grid.at(cx, cy).surface() == Surface::Mud) && grid.at(cx, cy).wall() == Wall::None)))
        return true;
    return x >= 0 && y >= 0 && Grid::in_bounds(cx, cy) && grid.at(cx, cy).wall() == Wall::Stone && !protected_cell(cx, cy) &&
           cx >= 3 && cy >= 3 && cx < kGridSize - 3 && cy < kGridSize - 3;
}

bool World::natural_wall(int cx, int cy) const {
    return std::ranges::none_of(cell_timers, [&](const CellTimer& t) { return t.x == cx && t.y == cy; });
}

void World::damage_wall(int cx, int cy, std::int32_t amount, Dir from) {
    if (!Grid::in_bounds(cx, cy) || amount <= 0) return;
    const Cell c = grid.at(cx, cy);
    if (c.wall() == Wall::None || protected_cell(cx, cy)) return;
    const std::uint32_t key = std::uint32_t(cy) * kGridSize + std::uint32_t(cx);
    auto it = walls.find(key);
    if (it != walls.end() && it->second.seg) {  // [U-380] a segment: shared HP, it falls as a whole
        const auto sg = segs.find(it->second.seg);
        if (sg != segs.end()) {
            WallSeg& seg = sg->second;
            seg.hp -= amount;
            for (const std::uint32_t k : seg.cells)
                if (auto w = walls.find(k); w != walls.end() && w->second.seg == sg->first) w->second.hp = std::max(0, seg.hp);
            if (seg.hp > 0) return;
            for (const std::uint32_t k : seg.cells) {
                const int x = int(k % kGridSize), y = int(k / kGridSize);
                for (CellTimer& t : cell_timers)
                    if (t.x == x && t.y == y) t.at_ms = now_ms;
                if (auto w = walls.find(k); w != walls.end() && w->second.seg == sg->first) walls.erase(w);
                wall_breaks.push_back({std::int16_t(x), std::int16_t(y), std::int16_t(std::int64_t(from.x) * 1000 / kOne),
                                       std::int16_t(std::int64_t(from.y) * 1000 / kOne), std::uint8_t(grid.at(x, y).wall()), now_ms});
            }
            segs.erase(sg);
            return;
        }
    }
    const bool natural = natural_wall(cx, cy);
    if (natural && (cx < 3 || cy < 3 || cx >= kGridSize - 3 || cy >= kGridSize - 3)) return;  // the map border never breaks
    if (it == walls.end()) {
        const std::int32_t hp = wall_max_hp(c.wall()) * (natural ? elements::kNaturalWallHpPct : 100) / 100;
        it = walls.emplace(key, WallCell{hp, hp}).first;
    }
    it->second.hp -= amount;
    if (it->second.hp > 0) return;
    if (natural) {  // [U-360] a map rock breaks into walkable rubble and grows back later
        remember(cell_timers, cx, cy, c.raw(), now_ms + (c.wall() == Wall::Ice ? elements::kNaturalIcebergRegrowMs : elements::kNaturalRockRegrowMs), CellTimerKind::Restore);  // [U-611]
        Cell r = c;
        r.set_wall(Wall::None);
        r.set_walk(Walk::Walk);
        r.set_vision_fog(SenseBlock::None);
        r.set_skill_fog(SenseBlock::None);
        r.set_elevation(std::min<int>(r.elevation(), 1));
        cell_public_ = true;
        set_cell(cx, cy, r);
        cell_public_ = false;
    }
    if (!natural)  // a bent wall falls now: its timer restores the original cell next tick (public)
        for (CellTimer& t : cell_timers)
            if (t.x == cx && t.y == cy) t.at_ms = now_ms;
    walls.erase(key);  // (by key: set_cell above may have erased the entry already — `it` would dangle)
    // [U-341] broken by a hit: the pieces fly the way the hit went
    wall_breaks.push_back({std::int16_t(cx), std::int16_t(cy), std::int16_t(std::int64_t(from.x) * 1000 / kOne),
                           std::int16_t(std::int64_t(from.y) * 1000 / kOne), std::uint8_t(c.wall()), now_ms});
}

void World::hit_wall(Effect& e, const Unit* owner, int cx, int cy) {
    const std::uint32_t key = std::uint32_t(cy) * kGridSize + std::uint32_t(cx);
    if (e.last_wall_cell == key) return;
    e.last_wall_cell = key;
    const Wall w = grid.at(cx, cy).wall();
    std::int64_t pct = wall_effect_pct(w, e.sub);
    if (owner) {  // [U-288] items: against all walls + against this kind
        const Stats& s = owner->stats;
        const std::int32_t kind_bonus = w == Wall::Stone ? s.wall_damage_stone : w == Wall::Ice ? s.wall_damage_ice : s.wall_damage_metal;
        pct = pct * (10'000 + s.wall_damage + kind_bonus) / 10'000;
    }
    if (const HeatLevel* hl = heat_of(e.heat); hl && w == Wall::Ice) pct = pct * hl->melt_pct / 100;  // [U-523] hotter fire melts ice faster
    if (e.def && e.def->wall_hit_pct > 0) pct = pct * e.def->wall_hit_pct / 100;  // [U-614]
    damage_wall(cx, cy, std::int32_t(std::max<std::int64_t>(1, e.damage) * pct / 100), e.dir);
}

int World::draw_from_wall(const Unit& u, SubElement sub) {
    const int ccx = u.ux() / kCellUnits, ccy = u.uy() / kCellUnits;
    int best = -1, bx = 0, by = 0;
    for (int y = ccy - kWallSourceCells; y <= ccy + kWallSourceCells; ++y)
        for (int x = ccx - kWallSourceCells; x <= ccx + kWallSourceCells; ++x) {
            if (!Grid::in_bounds(x, y) || !wall_feeds(grid.at(x, y).wall(), sub)) continue;
            const int d = (x - ccx) * (x - ccx) + (y - ccy) * (y - ccy);
            if (best < 0 || d < best) best = d, bx = x, by = y;
        }
    if (best < 0) return 0;
    damage_wall(bx, by, kWallSourceCost);  // own or enemy wall: it gives its element away
    return kWallSourceBonusPct;
}

// [U-638] the ground as the source: a mud skill by mud (a swamp's, or a patch of mud), a lava skill by lava (a volcano's, or a
// pool) — like a waterbender by a puddle, but the ground never runs out. Returns the bonus %.
int World::draw_from_ground(const Unit& u, SubElement sub) const {
    if (sub != SubElement::Mud && sub != SubElement::Lava) return 0;
    const int r = elements::kGroundSourceCells, ccx = u.ux() / kCellUnits, ccy = u.uy() / kCellUnits;
    const std::int64_t reach = std::int64_t(r) * kCellUnits;
    if (sub == SubElement::Mud)
        for (const Cloud& p : clouds)
            if (p.kind == CloudKind::Mud && dist2(p.x, p.y, u.ux(), u.uy()) <= (reach + p.radius) * (reach + p.radius)) return elements::kGroundSourceBonusPct;
    const Surface want = sub == SubElement::Mud ? Surface::Mud : Surface::Magma;
    for (int y = ccy - r; y <= ccy + r; ++y)
        for (int x = ccx - r; x <= ccx + r; ++x)
            if (Grid::in_bounds(x, y) && (x - ccx) * (x - ccx) + (y - ccy) * (y - ccy) <= r * r && grid.at(x, y).surface() == want)
                return elements::kGroundSourceBonusPct;
    return 0;
}

}  // namespace em

namespace em {

// ---------------------------------------------------------------- [U-293] steam → water / ice on the ground
void World::condense_steam(std::int32_t x, std::int32_t y, std::int32_t radius, const Unit* by, bool as_ice) {
    bool any = false;
    for (Cloud& c : clouds) {
        if (c.kind != CloudKind::Steam) continue;
        if (dist2(c.x, c.y, x, y) > std::int64_t(c.radius + radius) * (c.radius + radius)) continue;
        c.radius -= radius;  // only the steam around the cold condenses; the rest of the cloud stays (smaller)
        if (c.radius < 32) c.until_ms = now_ms;
        any = true;
    }
    if (!any) return;
    // those standing in the condensing steam get wet (the normal time) — not on ice
    if (!as_ice)
        for (Unit& o : units)
            if (o.alive && !o.flying() && !o.is_structure() && dist2(o.ux(), o.uy(), x, y) <= std::int64_t(radius) * radius) {
                const bool wb = o.kind == UnitKind::Champion && champions()[std::size_t(o.champ)].element == Element::Water;
                o.st.add(StatusKind::Wet, now_ms + (wb ? elements::kWetWaterbenderMs : elements::kWetMs), 0, by ? by->id : 0);
            }
    const CloudKind k = as_ice ? CloudKind::IcePatch : CloudKind::Puddle;
    for (Cloud& p : clouds)  // join a patch already there (a projectile makes one every tick)
        if (p.kind == k && dist2(p.x, p.y, x, y) <= std::int64_t(radius) * radius / 4) {
            p.until_ms = now_ms + elements::kPuddleMs;
            return;
        }
    clouds.push_back({x, y, radius + 16, now_ms + elements::kPuddleMs, k});
}

int World::big_water_near(const Unit& u, std::size_t* patch) const {
    const int r = elements::kIceWallSourceCells, ccx = u.ux() / kCellUnits, ccy = u.uy() / kCellUnits;
    bool mud_ground = false;
    for (int y = ccy - r; y <= ccy + r; ++y)
        for (int x = ccx - r; x <= ccx + r; ++x) {
            if (!Grid::in_bounds(x, y)) continue;
            const Cell c = grid.at(x, y);
            const Surface s = c.surface();
            if (s == Surface::Water || s == Surface::DeepWater || s == Surface::Glacier || c.wall() == Wall::Ice) return 1;
            mud_ground |= s == Surface::Mud;
        }
    const std::int64_t reach = std::int64_t(r) * kCellUnits;
    for (std::size_t i = 0; i < clouds.size(); ++i) {
        const Cloud& p = clouds[i];
        if ((p.kind == CloudKind::Puddle || p.kind == CloudKind::IcePatch || p.kind == CloudKind::Mud || p.kind == CloudKind::Snow) &&  // ([U-674] snow is water too)
            p.until_ms > now_ms &&  // [final-sim] (used up this tick: gone — a second bender drew from the same snow cloud / puddle)
            dist2(p.x, p.y, u.ux(), u.uy()) <= (reach + p.radius) * (reach + p.radius)) {
            if (patch) *patch = i;
            return 2;
        }
    }
    if (mud_ground) return 3;  // [U-527] only the mud of the map: half a source, it is not used up
    return in_rain(u.ux(), u.uy()) ? 4 : 0;  // [U-638] rain in a stormy place: a weak source, never used up
}

void World::use_water_source(const Unit& u) {
    std::size_t i = 0;
    if (big_water_near(u, &i) == 2) clouds[i].until_ms = now_ms, clouds[i].used = true;
}

// [U-339][U-340] what kind of water is at this point (game units)
World::WaterSource World::water_source_at(std::int32_t x, std::int32_t y, std::size_t* patch) const {
    if (patch) *patch = clouds.size();  // (not a patch: nothing to use up — the mud of the map is a cell)
    if (x < 0 || y < 0) return WaterSource::None;
    const int cx = x / kCellUnits, cy = y / kCellUnits;
    if (Grid::in_bounds(cx, cy)) {
        const Cell c = grid.at(cx, cy);
        if (c.wall() == Wall::Ice) return WaterSource::IceWall;
        const Surface s = c.surface();
        if (s == Surface::Water || s == Surface::DeepWater || s == Surface::Glacier) return WaterSource::Lasting;
        if (s == Surface::Mud) return WaterSource::Mud;  // [U-527]
    }
    for (std::size_t i = 0; i < clouds.size(); ++i) {
        const Cloud& p = clouds[i];
        if ((p.kind == CloudKind::Puddle || p.kind == CloudKind::IcePatch || p.kind == CloudKind::Mud || p.kind == CloudKind::Snow) &&  // ([U-674])
            p.until_ms > now_ms && dist2(p.x, p.y, x, y) <= std::int64_t(p.radius) * p.radius) {  // ([final-sim] not one used up this tick)
            if (patch) *patch = i;
            return p.kind == CloudKind::Mud ? WaterSource::Mud : WaterSource::Patch;
        }
    }
    return in_rain(x, y) ? WaterSource::Rain : WaterSource::None;  // [U-638]
}

// [U-513][U-638] how much of a source it is, in %: water on the ground 100, mud and rain less
int World::source_pct(WaterSource w) {
    return w == WaterSource::Mud ? elements::kMudWaterPct : w == WaterSource::Rain ? elements::kRainWaterPct : 100;
}

bool World::water_sourced(const Unit& u, const SkillDef& d, std::int32_t sx, std::int32_t sy) const {
    if (sx >= 0 && water_source_at(sx, sy) != WaterSource::None) {
        const std::int64_t reach = std::max<std::int32_t>(d.range, 300) + elements::kSourceReachCells * kCellUnits;
        if (dist2(sx, sy, u.ux(), u.uy()) <= reach * reach) return true;
    }
    return big_water_near(u) != 0;  // standing next to water: bent from there
}

void World::drain_water(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t ms) {
    const int r = std::max(1, radius / kCellUnits), ccx = x / kCellUnits, ccy = y / kCellUnits;
    for (int cy = ccy - r; cy <= ccy + r; ++cy)
        for (int cx = ccx - r; cx <= ccx + r; ++cx) {
            if (!Grid::in_bounds(cx, cy) || (cx - ccx) * (cx - ccx) + (cy - ccy) * (cy - ccy) > r * r || protected_cell(cx, cy)) continue;
            Cell c = grid.at(cx, cy);
            if (c.temp_walkable()) continue;  // frozen / bent already
            if (c.surface() == Surface::Water) c.set_surface(Surface::Land);
            else if (c.surface() == Surface::DeepWater) c.set_surface(Surface::Water), c.set_walk(Walk::Walk);
            else continue;
            remember(cell_timers, cx, cy, grid.at(cx, cy).raw(), now_ms + ms, CellTimerKind::Restore);
            set_cell(cx, cy, c);
        }
}

void World::take_from_source(const Unit& u, std::int32_t sx, std::int32_t sy) {
    (void)u;
    std::size_t i = 0;
    switch (water_source_at(sx, sy, &i)) {
        case WaterSource::Patch: case WaterSource::Mud:
            if (i < clouds.size()) clouds[i].until_ms = now_ms, clouds[i].used = true;  // used up ([U-638] a patch, not the map's mud: i was 0 then)
            break;
        case WaterSource::IceWall: damage_wall(sx / kCellUnits, sy / kCellUnits, elements::kIceWallMeltPerUse); break;  // melts a bit
        default: break;  // rivers / seas / glaciers / rain never run out
    }
}

int World::draw_from_water_source(const Unit& u, SubElement sub) {
    if (u.kind != UnitKind::Champion || champions()[std::size_t(u.champ)].element != Element::Water) return 0;
    if (sub != SubElement::Water && sub != SubElement::Ice) return 0;
    const std::int64_t reach = std::int64_t(elements::kWaterSourceCells) * kCellUnits;
    for (Cloud& p : clouds) {
        if (p.kind != CloudKind::Puddle && p.kind != CloudKind::IcePatch && p.kind != CloudKind::Mud && p.kind != CloudKind::Snow) continue;  // ([U-674])
        if (p.until_ms <= now_ms) continue;  // [final-sim] (used up this tick)
        if (dist2(p.x, p.y, u.ux(), u.uy()) > (reach + p.radius) * (reach + p.radius)) continue;
        p.until_ms = now_ms, p.used = true;  // used up (a puddle or an ice patch alike: [U-674] both are water)
        return p.kind == CloudKind::Mud ? elements::kWaterSourceBonusPct * elements::kMudWaterPct / 100 : elements::kWaterSourceBonusPct;  // [U-513]
    }
    if (in_rain(u.ux(), u.uy())) return elements::kWaterSourceBonusPct * elements::kRainWaterPct / 100;  // [U-638] the rain: a weak source, never used up
    return 0;
}

}  // namespace em
