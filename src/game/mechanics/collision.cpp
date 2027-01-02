// Collision layers on body borders [U-144..U-146][X-94..X-96]: terrain, trees, walls, structures, units.
#include <algorithm>
#include <cstdlib>
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/match/fountain_cell.hpp"
#include "game/world.hpp"
#include "game/mechanics/body_cache.hpp"

namespace em {

// [U-778] Let both collision scans inline a cache hit for each unit they check.
// A stale measurement still goes through size_pct, including changes within this tick.
std::int32_t World::move_reach(const Unit& u) const {
    if (!detail::size_current(u, tick)) (void)size_pct(u);
    return u.size_move_reach;
}

std::uint8_t World::collide_mask(const Unit& u) const {
    std::uint8_t m = u.collide;
    if (u.flying()) m &= std::uint8_t(~(kCollTerrain | kCollTree | kCollWall));  // [U-51][U-77] fly over terrain
    if (u.ghost_until > now_ms || u.crest_ghost_until > now_ms) m &= std::uint8_t(~kCollUnit);
    if (u.phase_until > now_ms) m &= std::uint8_t(~u.phase_layers);               // [U-614] walking through walls / trees
    if (u.giant && u.tmp_size_until > now_ms) m &= std::uint8_t(~(kCollUnit | kCollTree));  // [avl-b2] [U-719] E7 a giant walks over units and trees
    return m;
}

bool World::protected_cell(int cx, int cy) const {  // fountains + structures can never be bent [X-95]
    for (CellPt f : {cur_map().fountain, away_fountain(cur_map())})
        if ((cx - f.first) * (cx - f.first) + (cy - f.second) * (cy - f.second) < 8 * 8) return true;
    return Grid::in_bounds(cx, cy) && !struct_block.empty() && struct_block[std::size_t(cy) * kGridSize + std::size_t(cx)];
}

void World::make_fixed_bodies() {  // [U-678]
    fixed_bodies_.clear();
    const auto add = [&](std::int32_t x, std::int32_t y, bool secret) {
        FixedBody b{shop_body(x, y, secret), 0};
        for (int i = 0; i < b.s.n; ++i)
            b.reach = std::max<std::int32_t>(b.reach, std::int32_t(isqrt(dist2(b.s.c[i].x, b.s.c[i].y, x, y))) + b.s.c[i].r);
        fixed_bodies_.push_back(b);
    };
    for (const Team t : {Team::FireNation, Team::EarthNation}) {
        const auto [x, y] = shop_point(t);
        add(x, y, false);
    }
    if (allows(Mech::SecretShop))  // (the Dota-like ones: only where they are sold from)
        for (const CellPt c : cur_map().secret_shops)
            for (const CellPt p : {c, mirror(c)}) add(p.first * kCellUnits + kCellUnits / 2, p.second * kCellUnits + kCellUnits / 2, true);
}

bool World::fixed_at(std::int32_t x, std::int32_t y) const {
    for (const FixedBody& b : fixed_bodies_)
        if (dist2(x, y, b.s.c[0].x, b.s.c[0].y) <= std::int64_t(b.reach) * b.reach && contains(b.s, x, y)) return true;
    return false;
}

// a ground body cannot stand on this cell (clearance 0)
bool World::clearance_blocked(int x, int y) const {
    const Cell c = grid.at(x, y);
    // [U-298] deep water is NOT blocked for paths (you swim through it; pathfind makes it cost more)
    const bool swim = c.surface() == Surface::DeepWater && c.walk() == Walk::Blocked;
    if ((c.walk() != Walk::Walk && !swim) || c.tree_stands() || (c.wall() != Wall::None && !c.temp_walkable()) ||  // ([U-679] a burnt tree is walked through)
        c.effective_elevation() != c.elevation() || struct_block[std::size_t(y) * kGridSize + std::size_t(x)])
        return true;
    // [U-357] a step of more than one level (a cliff) blocks like a wall: both sides keep the body away from it
    if (x + 1 >= kGridSize || y + 1 >= kGridSize) return false;
    const int e = c.effective_elevation();
    return std::abs(e - grid.at(x + 1, y).effective_elevation()) > 1 || std::abs(e - grid.at(x, y + 1).effective_elevation()) > 1;
}

// [final-sim] the cells under alive structures and ([U-678]) the shops within x0 … x1, y0 … y1 (cells) are marked in struct_block
void World::stamp_structures(int x0, int y0, int x1, int y1) {
    std::vector<Shape> solid;
    for (const Unit& s : units)
        if (s.alive && (s.is_structure() || s.kind == UnitKind::Inhibitor)) solid.push_back(move_shape(s));  // ([U-712] its walking circle)
    for (const FixedBody& b : fixed_bodies_) solid.push_back(b.s);
    for (const Shape& sh : solid) {
        for (int i = 0; i < sh.n; ++i) {
            const Circle& c = sh.c[i];
            const int r = c.r / kCellUnits + 1;
            for (int y = std::max(y0, c.y / kCellUnits - r); y <= std::min(y1, c.y / kCellUnits + r); ++y)
                for (int x = std::max(x0, c.x / kCellUnits - r); x <= std::min(x1, c.x / kCellUnits + r); ++x)
                    // [U-724] every cell the body touches at all (a circle of 3/4 of a cell covers the whole square): the paths keep clear of
                    // it (with 1/4 the squares missed up to ~16 units of its edge, so lane paths grazed turrets and minions stuck on them)
                    if (Grid::in_bounds(x, y) &&
                        touches(c, Circle{x * kCellUnits + kCellUnits / 2, y * kCellUnits + kCellUnits / 2, kCellUnits * 3 / 4}))
                        struct_block[std::size_t(y) * kGridSize + std::size_t(x)] = 1;
        }
    }
}

// [final-sim] a structure fell or came back: only the cells under it change (it rebuilt the whole map, ~6.5 ms, in late-game fights)
void World::structure_cells_changed(const Unit& s) {
    clearance_dirty = true;
    const Shape sh = move_shape(s);
    for (int i = 0; i < sh.n; ++i) {
        const int r = sh.c[i].r / kCellUnits + 1, cx = sh.c[i].x / kCellUnits, cy = sh.c[i].y / kCellUnits;
        clr_x0_ = std::max(0, std::min(clr_x0_, cx - r)), clr_y0_ = std::max(0, std::min(clr_y0_, cy - r));
        clr_x1_ = std::min(kGridSize - 1, std::max(clr_x1_, cx + r)), clr_y1_ = std::min(kGridSize - 1, std::max(clr_y1_, cy + r));
    }
}

void World::rebuild_collision_maps() {
    constexpr std::size_t N = std::size_t(kGridSize) * kGridSize;
    // [final-sim] only around the changed cells (a 512 × 512 build took ~6.5 ms: ticks of 10-13 ms in fights with ground skills).
    // A cell's clearance (capped at 7) depends only on the cells within 7 of it: the cells within 7 of a change (+1: a cliff is
    // judged with the right and lower neighbour) get their value from a window 7 wider again — the same values as a full build.
    if (!clearance_full_ && clearance.size() == N && struct_block.size() == N && clr_x1_ >= 0) {
        constexpr int kCap = 7;
        const int ox0 = std::max(0, clr_x0_ - 1 - kCap), oy0 = std::max(0, clr_y0_ - 1 - kCap);
        const int ox1 = std::min(kGridSize - 1, clr_x1_ + 1 + kCap), oy1 = std::min(kGridSize - 1, clr_y1_ + 1 + kCap);
        const int wx0 = std::max(0, ox0 - kCap), wy0 = std::max(0, oy0 - kCap);
        const int wx1 = std::min(kGridSize - 1, ox1 + kCap), wy1 = std::min(kGridSize - 1, oy1 + kCap);
        const int ww = wx1 - wx0 + 1, wh = wy1 - wy0 + 1;
        for (int y = clr_y0_; y <= clr_y1_; ++y)  // (the structures there: one may have fallen or come back)
            std::fill_n(struct_block.begin() + std::ptrdiff_t(y) * kGridSize + clr_x0_, clr_x1_ - clr_x0_ + 1, std::uint8_t{0});
        stamp_structures(clr_x0_, clr_y0_, clr_x1_, clr_y1_);
        std::vector<std::uint8_t> d(std::size_t(ww) * std::size_t(wh));
        for (int y = wy0; y <= wy1; ++y)
            for (int x = wx0; x <= wx1; ++x) d[std::size_t(y - wy0) * std::size_t(ww) + std::size_t(x - wx0)] = clearance_blocked(x, y) ? 0 : kCap;
        auto relax = [&](int x, int y, int nx, int ny) {
            if (nx < 0 || ny < 0 || nx >= ww || ny >= wh) return;
            auto& a = d[std::size_t(y) * std::size_t(ww) + std::size_t(x)];
            a = std::min<std::uint8_t>(a, std::uint8_t(d[std::size_t(ny) * std::size_t(ww) + std::size_t(nx)] + 1));
        };
        for (int y = 0; y < wh; ++y)
            for (int x = 0; x < ww; ++x) {
                relax(x, y, x - 1, y); relax(x, y, x, y - 1); relax(x, y, x - 1, y - 1); relax(x, y, x + 1, y - 1);
            }
        for (int y = wh - 1; y >= 0; --y)
            for (int x = ww - 1; x >= 0; --x) {
                relax(x, y, x + 1, y); relax(x, y, x, y + 1); relax(x, y, x + 1, y + 1); relax(x, y, x - 1, y + 1);
            }
        for (int y = oy0; y <= oy1; ++y)
            for (int x = ox0; x <= ox1; ++x)
                clearance[std::size_t(y) * kGridSize + std::size_t(x)] = d[std::size_t(y - wy0) * std::size_t(ww) + std::size_t(x - wx0)];
        clr_x0_ = clr_y0_ = kGridSize, clr_x1_ = clr_y1_ = -1;
        clearance_dirty = false;
        clearance_tick_ = tick;
        return;
    }
    clearance_full_ = false, clr_x0_ = clr_y0_ = kGridSize, clr_x1_ = clr_y1_ = -1;
    struct_block.assign(N, 0);
    stamp_structures(0, 0, kGridSize - 1, kGridSize - 1);
    // Chebyshev distance to the nearest cell a ground body cannot stand on, capped at 7.
    clearance.assign(N, 7);
    for (int y = 0; y < kGridSize; ++y)
        for (int x = 0; x < kGridSize; ++x)
            if (clearance_blocked(x, y)) clearance[std::size_t(y) * kGridSize + std::size_t(x)] = 0;
    auto relax = [&](int x, int y, int nx, int ny) {
        if (!Grid::in_bounds(nx, ny)) return;
        auto& a = clearance[std::size_t(y) * kGridSize + std::size_t(x)];
        a = std::min<std::uint8_t>(a, std::uint8_t(clearance[std::size_t(ny) * kGridSize + std::size_t(nx)] + 1));
    };
    for (int y = 0; y < kGridSize; ++y)
        for (int x = 0; x < kGridSize; ++x) {
            relax(x, y, x - 1, y); relax(x, y, x, y - 1); relax(x, y, x - 1, y - 1); relax(x, y, x + 1, y - 1);
        }
    for (int y = kGridSize - 1; y >= 0; --y)
        for (int x = kGridSize - 1; x >= 0; --x) {
            relax(x, y, x + 1, y); relax(x, y, x, y + 1); relax(x, y, x + 1, y + 1); relax(x, y, x - 1, y + 1);
        }
    clearance_dirty = false;
    clearance_tick_ = tick;  // [U-592]
}

// How many sample points of the body (at a new position) sit on something it collides with.
// Every circle: centre + 8 points on its border [U-130] → part of the body cannot enter a tree / wall.
int World::body_violations(const Unit& u, std::int32_t xs, std::int32_t ys, std::uint8_t drop, bool ground_there, std::uint8_t* what) const {
    const std::uint8_t m = collide_mask(u) & std::uint8_t(~drop);
    const Shape body = move_shape(u, xs / kSub, ys / kSub);  // [U-712] the walking body (the hitbox in ours)
    const int gcx = (ground_there ? xs / kSub : u.ux()) / kCellUnits, gcy = (ground_there ? ys / kSub : u.uy()) / kCellUnits;
    const int ground = Grid::in_bounds(gcx, gcy) ? grid.at(gcx, gcy).effective_elevation() : 0;
    int bad = 0;
    for (int i = 0; i < body.n; ++i) {
        const Circle& c = body.c[i];
        for (int k = -1; k < 64; k += 8) {
            const std::int32_t px = k < 0 ? c.x : c.x + kDirs[k].x * (c.r - 1) / kOne;
            const std::int32_t py = k < 0 ? c.y : c.y + kDirs[k].y * (c.r - 1) / kOne;
            if (px < 0 || py < 0 || px >= kMapUnits || py >= kMapUnits) {
                ++bad;
                continue;
            }
            const Cell cell = grid.at(px / kCellUnits, py / kCellUnits);
            const bool open = cell.temp_walkable();
            const bool wall_top = open && cell.wall() != Wall::None;  // [U-380] the top of a raised wall: a step like any other
            const bool step = (!open || wall_top) && std::abs(cell.effective_elevation() - ground) > 1;
            if ((m & kCollTerrain) && !((drop & kCollWall) && cell.wall() != Wall::None) &&  // [U-618] over a wall: its height too
                ((!open && ((cell.walk() == Walk::Blocked && cell.surface() != Surface::DeepWater) ||  // deep water = swim [U-188]
                            cell.walk() == Walk::FlyOnly)) || step)) {
                ++bad;
                if (what) *what |= step && cell.wall() == Wall::None ? kBlockCliff : kBlockWall;  // [U-758]
            } else if ((m & kCollTree) && cell.tree_stands()) {  // [U-679]
                ++bad;
                if (what) *what |= kBlockTree;
            } else if ((m & kCollWall) && !open && cell.wall() != Wall::None) {
                ++bad;
                if (what) *what |= kBlockWall;
            }
        }
    }
    // structures and other units: exact circle tests
    const std::int64_t reach = move_reach(u);
    // [U-386] stone skills (Heavy Stone's boulder …) are solid like walls: only what passes walls (flying) goes through
    if (m & kCollWall)
        for (const Circle& rc : rock_bodies_) {
            const std::int64_t rr = reach + rc.r;
            if (dist2(xs / kSub, ys / kSub, rc.x, rc.y) > rr * rr) continue;
            Shape rs;
            rs.add(rc);
            const std::int64_t gap = em::edge_gap(body, rs);
            if (gap < 0) bad += 1'000 * std::int32_t(std::min<std::int64_t>(-gap, 999));
            if (gap < 0 && what) *what |= kBlockWall;
        }
    // A landed formation blocks enemy movement only. Test each movement
    // circle against its oriented rectangle, with depth for walking back out.
    if (m & kCollWall)
        for (const auto& wall : fx) {
            if (wall.kind != FxKind::Wave || !wall.visual_only || wall.team == u.team || wall.dead ||
                !wall.def || !wall.def->wave_wall_ms || now_ms >= wall.end_ms) continue;
            const auto broad = reach + wall.radius + wall.width/2;
            if (dist2(xs/kSub,ys/kSub,wall.ux(),wall.uy()) > broad*broad) continue;
            int depth = 0;
            for (int i=0; i<body.n; ++i) {
                const auto& c = body.c[i];
                const std::int64_t x = c.x-wall.ux(), y = c.y-wall.uy();
                const int dx = int(std::abs(x*wall.dir.x+y*wall.dir.y)/kOne) - wall.radius;
                const int dy = int(std::abs(y*wall.dir.x-x*wall.dir.y)/kOne) - wall.width/2;
                const int gap = dx > 0 && dy > 0 ? int(isqrt(std::int64_t(dx)*dx + std::int64_t(dy)*dy)) : std::max(dx,dy);
                depth = std::max(depth, c.r-gap);
            }
            if (depth && what) *what |= kBlockWall;
            bad += 1'000 * std::min(depth,999);
        }
    if (m & kCollStructure)  // [U-678] the shops: like a structure
        for (const FixedBody& fb : fixed_bodies_) {
            const std::int64_t rr = reach + fb.reach;
            if (dist2(xs / kSub, ys / kSub, fb.s.c[0].x, fb.s.c[0].y) > rr * rr) continue;
            if (const std::int64_t gap = em::edge_gap(body, fb.s); gap < 0) {
                bad += 1'000 * std::int32_t(std::min<std::int64_t>(-gap, 999));
                if (what) *what |= kBlockStructure;
            }
        }
    for (const Unit& o : units) {
        if (&o == &u || !o.alive) continue;
        // [final-sim] the cheap distance test first (the status scans below ran for every unit on the map, billions of times a match)
        const std::int64_t rr = reach + move_reach(o);
        const std::int64_t d2 = dist2(xs / kSub, ys / kSub, o.ux(), o.uy());
        if (d2 > rr * rr) continue;
        const bool structure = o.is_structure() || o.kind == UnitKind::Inhibitor;
        if (structure ? !(m & kCollStructure) : !(m & o.collide & kCollUnit)) continue;  // [U-367] both must collide
        if (!structure && (u.flying() || o.flying() || !targetable(o))) continue;
        if (!structure && (o.ride_on || u.ride_on)) continue;  // [avl-b6] [U-719] E5 a passenger sits on its carrier: no body on the ground
        if (!structure && u.pass_cats_until > now_ms && (u.pass_cats & cat_bit(o.category()))) continue;  // [U-618] dashing through this kind
        if (!structure && u.pass_allies_until > now_ms && o.team == u.team) continue;  // [U-758] a deadlock with an ally: through it
        const std::int64_t gap = em::edge_gap(body, move_shape(o));
        // overlap depth; touching is fine. [U-653] for units the depth is how far the centres are inside each other's reach:
        // the deepest pair of body circles is not steady (two bodies of 3 circles side by side can hook into each other: every
        // step got "deeper" somewhere, so neither could move again — minions of a wave, which spawned inside each other with
        // the ×2 sizes, stood stuck at their base turret); this one always gets smaller when they move apart
        if (gap < 0) bad += 1'000 * std::int32_t(std::clamp<std::int64_t>(structure ? -gap : rr - isqrt(d2), 1, 999));
        if (gap < 0 && what) *what |= structure ? kBlockStructure : kBlockUnits;
    }
    return bad;
}

bool World::walkable_at(const Unit& u, std::int32_t xs, std::int32_t ys, std::uint8_t drop) const {
    if (xs < 0 || ys < 0 || xs / kSub >= kMapUnits || ys / kSub >= kMapUnits) return false;
    const int now_bad = body_violations(u, xs, ys, drop);
    if (now_bad == 0) return true;
    // already stuck (wall rose under me, knocked into a tree…): a move out is allowed.
    // Units / structures count by overlap depth (×1000) → never deeper; terrain by sample points → not more.
    const int cur = body_violations(u, u.x, u.y, drop);
    if (cur == 0) return false;
    const int now_deep = now_bad / 1'000, cur_deep = cur / 1'000;
    if (now_deep != cur_deep || cur_deep > 0) return now_deep < cur_deep || (now_deep == cur_deep && now_bad < cur);
    return now_bad <= cur;
}

void World::resolve_overlaps(Unit& u) {
    if (u.is_structure() || u.kind == UnitKind::Inhibitor || u.flying() || !u.alive || u.riding || u.ride_on) return;  // ([avl-b6] E5 a passenger)
    const std::int64_t reach = move_reach(u);  // ([U-712] the walking bodies)
    const Shape me = move_shape(u);
    for (Unit& o : units) {
        if (&o == &u || !o.alive) continue;
        const std::int64_t rr = reach + move_reach(o);  // [final-sim] the cheap distance test first
        if (dist2(u.ux(), u.uy(), o.ux(), o.uy()) > rr * rr) continue;
        const bool structure = o.is_structure() || o.kind == UnitKind::Inhibitor;
        if (structure ? !(collide_mask(u) & kCollStructure) : !(collide_mask(u) & o.collide & kCollUnit)) continue;  // [U-367][U-471]
        if (!structure && (o.flying() || !targetable(o) || !targetable(u))) continue;
        if (!structure && o.ride_on) continue;  // [avl-b6] [U-719] E5 (a passenger pushes nobody)
        if (!structure && u.pass_cats_until > now_ms && (u.pass_cats & cat_bit(o.category()))) continue;  // [U-618]
        if (!structure && u.pass_allies_until > now_ms && o.team == u.team) continue;  // [U-758]
        const std::int64_t gap = em::edge_gap(me, move_shape(o));
        if (gap >= 0) continue;
        Dir d = dir_of(std::int64_t(u.x) - o.x, std::int64_t(u.y) - o.y);
        if (u.x == o.x && u.y == o.y) d = kDirs[u.id % 64];  // same spot (spawn): spread by id
        // structures don't move; two units each take half (at most 3 units per tick → smooth)
        const std::int64_t push = std::min<std::int64_t>(structure ? -gap + 1 : (-gap + 1) / 2 + 1, structure ? 999 : 3);
        // [U-724] out of a structure: straight out, else sliding along its body (45°, 90° to either side): a minion knocked into a
        // turret next to a wall or other units stayed inside it
        for (const int turn : {0, 8, -8, 16, -16}) {
            if (turn && !structure) break;
            const Dir r = kDirs[std::size_t(turn) & 63];
            const std::int64_t rx = (std::int64_t(d.x) * r.x - std::int64_t(d.y) * r.y) / kOne, ry = (std::int64_t(d.x) * r.y + std::int64_t(d.y) * r.x) / kOne;
            const std::int32_t nx = u.x + std::int32_t(rx * push * kSub / kOne), ny = u.y + std::int32_t(ry * push * kSub / kOne);
            if (walkable_at(u, nx, ny) && keeps_dry(u, nx, ny)) {  // ([U-651])
                u.x = nx;
                u.y = ny;
                break;
            }
        }
    }
}

// (each spot is judged by its own ground height: [cmp-lol] it was judged by the height of the cell the unit stood in, so a unit inside a
// rock that came back (lava cooled over a map rock) found no spot at all — 6 240 tries, ~4.6 ms each time, a 60 ms tick)
void World::place_on_walkable(Unit& u) {
    if (body_violations(u, u.x, u.y) == 0) return;
    const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
    for (int r = 1; r < 40; ++r)
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r || !Grid::in_bounds(cx + dx, cy + dy)) continue;
                const std::int32_t nx = ((cx + dx) * kCellUnits + kCellUnits / 2) * kSub;
                const std::int32_t ny = ((cy + dy) * kCellUnits + kCellUnits / 2) * kSub;
                if (body_violations(u, nx, ny, 0, true) == 0) {
                    u.x = nx;
                    u.y = ny;
                    return;
                }
            }
}

// [final-sim] a thing made at an aimed point (a deployable, a summon, a ward): where it does not fit (a wall, a structure, a tree), it
// comes back toward the one who made it, 32 units at a time, before the ring search (place_on_walkable from inside a wall checked up to
// ~6 000 places: one 16-19 ms tick in every Smite-like bot match)
void World::place_toward(Unit& u, std::int32_t from_x, std::int32_t from_y) {
    for (int k = 0; k < 24 && body_violations(u, u.x, u.y) > 0; ++k) {
        const std::int64_t dx = std::int64_t(from_x) - u.ux(), dy = std::int64_t(from_y) - u.uy(), d = isqrt(dx * dx + dy * dy);
        if (d <= 32) {
            u.x = from_x * kSub, u.y = from_y * kSub;
            break;
        }
        u.x += std::int32_t(dx * 32 / d) * kSub, u.y += std::int32_t(dy * 32 / d) * kSub;
    }
    place_on_walkable(u);
}

// [U-299] minions of the same team that overlap push each other apart a little every tick (30 % of the overlap,
// only onto walkable ground) → they spread into a group instead of walking into one another. Not a hard block:
// a minion never gets stuck behind another one.
void World::separate_minions() {
    std::vector<Unit*> ms;
    std::vector<std::int64_t> reach;  // [U-592] each body's reach once (was: twice for every pair, the size rules looked up each time)
    for (Unit& u : units)
        if (u.alive && u.kind == UnitKind::Minion && !u.still && u.world_object == Innate::None) ms.push_back(&u), reach.push_back(move_reach(u));  // ([fin-sections] still objects stay put)
    for (std::size_t i = 0; i < ms.size(); ++i)
        for (std::size_t j = i + 1; j < ms.size(); ++j) {
            Unit& a = *ms[i];
            Unit& b = *ms[j];
            if (a.team != b.team) continue;
            const std::int64_t ra = reach[i], rb = reach[j];
            const std::int64_t dx = b.x - a.x, dy = b.y - a.y, want = (ra + rb) * kSub;
            if (std::abs(dx) >= want || std::abs(dy) >= want) continue;
            const std::int64_t d2 = dx * dx + dy * dy;
            if (d2 >= want * want) continue;
            const std::int64_t d = std::max<std::int64_t>(1, isqrt(d2));
            const std::int64_t push = (want - d) * 3 / 10 / 2;  // each one moves half of 30 % of the overlap
            const std::int32_t px = d2 == 0 ? std::int32_t(push) : std::int32_t(dx * push / d), py = d2 == 0 ? 0 : std::int32_t(dy * push / d);
            if (walkable_at(a, a.x - px, a.y - py) && keeps_dry(a, a.x - px, a.y - py)) a.x -= px, a.y -= py;  // ([U-651])
            if (walkable_at(b, b.x + px, b.y + py) && keeps_dry(b, b.x + px, b.y + py)) b.x += px, b.y += py;
        }
}

}  // namespace em
